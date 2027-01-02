// GameEffects.c: the game's time rate (half, double and super slow motion), the GameBreaker and the
// heartbeat's rumble. A GameBreaker is the dramatic moment of a shot: letterbox bars, a wider view and
// cameras of its own.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "comiccam.h"
#include "game/earnings.h"
#include "sitdev.h"

#define GB_OPEN_TIME              0.8f          // seconds the letterbox takes to open, and to close
#define GB_FOV_CHANGE             0.34906587f   // 20 degrees
#define GB_CROWD_REACTION_SUCCESS 3             // for Gaud_InitCrowdReactionSound
#define HEARTBEAT_RUMBLE_FRAMES   5
#define HEARTBEAT_MAX_RUMBLES     40            // in one GameBreaker

GameEffects gGameEffects;

static void  GameEffects_RenderPredictedGB(void);
static void  GameEffects_RenderScriptedGB(void);
static void  GameEffects_DrawLetterBoxes(f32 height);
static void  GameEffects_SendMessage50(void);
static void  GameEffects_ClearSingleStep_Empty(void);
static u8    GameEffects_IsSingleStepPending(void);
static u8    GameEffects_IsFixedTimeStepOn(void);
static u8    GM_IsPuttForLead(int PlayerID);
static u8    GameEffects_StartOfSlowMoFrame(void);
static u8    GameEffects_IsHalfTimeOn(void);
static void  LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);

// Starts a scripted GameBreaker. Both callers have already checked that none is up, so the test always
// passes.
static inline void GameEffects_StartScriptedGB(int playerID, int triggerType) {
    if (!gGameEffects.bGameBreaker || gGameEffects.bClosing || gGameEffects.nGBType != GB_SCRIPTED) {
        gGameEffects.bClosing = 0;
        gGameEffects.bGameBreaker = 1;
        gGameEffects.fGBTime = 0.0f;
        gGameEffects.fPreHitTime = 0.0f;
        gGameEffects.bBallHit = 0;
        gGameEffects.nGBType = GB_SCRIPTED;
        gGameEffects.nPlayer = playerID;
        gGameEffects.bPaused = 0;
        gGameEffects.uTriggers = 1 << triggerType;
        gGameEffects.nHeartbeats = 0;
        EVENT_Trigger(playerID, kEventID_ScriptedGameBreakerStarted, 0, -1);
    }
}

void GameEffects_InitGameEffectSettings(void) {
    gGameEffects.bDoubleTime = 0;
    gGameEffects.bHalfTime = 0;
    gGameEffects.bSlowMo = 0;
    gGameEffects.bSpeedyTime = 0;
    gGameEffects.nSlowFrames = 0;
    gGameEffects.bGameBreaker = 0;
    gGameEffects.bBallHit = 0;
    gGameEffects.bPaused = 0;
    gGameEffects.bRumble = 0;
    gGameEffects.nHeartbeats = 0;
    gGameEffects.fUITimeFactor = 1.0f;
}

// Every effect off, with a GameBreaker that is still up cut short, and no controller left vibrating.
void GameEffects_ResetGameEffectSettings(void) {
    int i;
    GameEffects_ResetGameEffectTimeSettings();
    gGameEffects.bPaused = 0;
    gGameEffects.bRumble = 0;
    if (gGameEffects.bGameBreaker) {
        if (gGameEffects.nGBType == GB_SCRIPTED) {
            EVENT_Trigger(gGameEffects.nPlayer, kEventID_ScriptedGameBreakerEnd, 0, -1);
        } else {
            EVENT_Trigger(gGameEffects.nPlayer, kEventID_PredictedGameBreakerEnd, 0, -1);
        }
        GameEffects_SendMessage50();
    }
    gGameEffects.bGameBreaker = 0;
    gGameEffects.bSpinWindowDone = 0;
    gGameEffects.bBallHit = 0;
    gGameEffects.bPostGBLine = 0;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (PLR_IsLocalHumanController(gSession.nController[i])) {
            Input_vStopVibration(gSession.nController[i]);
        }
    }
}

void GameEffects_ResetGameEffectTimeSettings(void) {
    gGameEffects.bDoubleTime = 0;
    gGameEffects.bHalfTime = 0;
    gGameEffects.bSlowMo = 0;
    gGameEffects.bSpeedyTime = 0;
    gGameEffects.nSlowFrames = 0;
}

// The time a frame counts for in the game: the real time rounded to whole 60 Hz ticks (0 to 3, a longer frame
// counts as 1), then sped up or slowed down by whatever effect is on.
f32 GameEffects_AdjustTimeRate(f32 fFrameTime) {
    u8 bComicCam;
    f32 fTicks = 1.0f;
    f32 fBest = 10000.0f;
    int i;
    f32 d;
    if (GameEffects_IsFixedTimeStepOn() && 0.0f != fFrameTime) {
        fFrameTime = FRAME_TIME;
    }
    if (GOLFERSTATE_IsFrozen()) {
        fFrameTime = 0.0f;
    }
    if (GameEffects_IsSingleStepPending()) {
        if (0.0f != fFrameTime) {
            fFrameTime = FRAME_TIME;
        }
        GameEffects_ClearSingleStep_Empty();
    }
    if (GolfCamera_bIs3ScreenFreezeOn()) {
        return 0.0f;
    }
    for (i = 0; i < 5; i++) {
        d = fabsf(i / FRAME_RATE - fFrameTime);
        if (d < fBest) {
            fBest = d;
        } else if (i > 0) {
            fTicks = i - 1;
            break;
        }
    }
    bComicCam = GolfCamera_bIs3ScreenCamOn();
    if (bComicCam) {
        if (!ComicCam_HasBallBeenHit()) {
            fTicks *= 0.75f;
        }
    } else if (gGameEffects.bSpeedyTime) {
        fTicks *= 2.0f;
        gGameEffects.fSpeedyTime -= fFrameTime;
        if (gGameEffects.fSpeedyTime < 0.0f) {
            gGameEffects.bSpeedyTime = 0;
        }
    } else {
        if (gGameEffects.bDoubleTime) {
            fTicks *= 2.0f;
        }
        if (gGameEffects.bHalfTime) {
            fTicks *= 0.5f;
            gGameEffects.nSlowFrames++;
        }
    }
    if (gGameEffects.bSlowMo) {
        return FRAME_TIME * fTicks * gGameEffects.fSlowMo;
    }
    return FRAME_TIME * fTicks;
}

// How many physics steps the ball takes this frame: none while time stands still, one or more in flight, and
// in half time one only on the frames that count. The long-drive race runs the ball at double speed.
int GameEffects_BallUpdatesThisFrame(int playerID) {
    if (gSession.nGameType == GAMESTATE_FE_RUN || GolfCamera_IsScriptMatrixModeOn()) {
        return 1;
    }
    if (0.0f == gSession.fFrameTime) {
        return 0;
    }
    if ((s8)GOLFERSTATE_GetCurrentState(playerID) != GS_SIMULATE) {
        return 1;
    }
    if (GameEffects_IsHalfTimeOn() && gSession.fFrameTime < FRAME_TIME) {
        return GameEffects_StartOfSlowMoFrame() != 0;
    }
    if (GM_GetModeType() == GM_LongDriveRace_mode) {
        if (gSession.fFrameTime <= FRAME_TIME) {
            return 2;
        }
        return 0.5f + 2.0f * gSession.fFrameTime / FRAME_TIME;
    }
    if (gSession.fFrameTime <= FRAME_TIME) {
        return 1;
    }
    return 0.5f + gSession.fFrameTime / FRAME_TIME;
}

// The situation scripts ask for a GameBreaker on the shot about to be played, for a GameBreakerTrigger_e.
void GameEffects_ScriptedGameBreakerTrigger(int playerID, int triggerType) {
    if (((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED))
        || gSession.bReplay || gSession.nSplitScreen || gSession.bDemo || !gpGame->bAllowGameBreakers) {
        return;
    }
    if (gGameEffects.bGameBreaker != 1 && !PLR_IsAIPlayer(playerID)) {
        if (triggerType == GB_TRIGGER_LOW_ROUND) {
            if (GM_GetPlayerRoundStrokes(playerID) + 1
                >= gSession.aCourseRecord[Game_GetCourse()].aRecord[RECORD_LOW_ROUND][0].nValue) {
                return;
            }
        } else if (triggerType == GB_TRIGGER_LONGEST_PUTT
                   && !(3.0f * gPlayers[playerID].distanceToPin
                        > gSession.aCourseRecord[Game_GetCourse()].aRecord[RECORD_LONGEST_PUTT][0].nValue)) {
            return;
        }
        GameEffects_StartScriptedGB(playerID, triggerType);
    }
}

// The target games' own GameBreakers, as a swing starts: for the last target the player needs, or in HORSE
// when nobody else is still in.
void GameEffects_TargetGameBreakerTrigger(int nPlayer) {
    u8 bStart = 0;
    int nTrigger;
    int i;
    int nStillIn;
    int nTarget;
    if (!gSession.bReplay && !gSession.nSplitScreen && !gSession.bDemo) {
        switch (Game_GetCourse()) {
        case COURSE_SKILLZ:
            break;
        default:
            return;
        }
        if (gGameEffects.bGameBreaker != 1) {
            if (GM_GetModeType() == GM_SkillZoneCapture_mode) {
                if (GameModeSkillZoneCapture_GetTotalTargetsHit(nPlayer)
                    == SKILLZONECAPTURE_TARGETS_TO_WIN - 1) {
                    bStart = 1;
                    nTrigger = GB_TRIGGER_LAST_CAPTURE;
                }
            } else if (GM_GetModeType() == GM_SkillZoneHorse_mode) {
                nStillIn = 0;
                for (i = 0; i < gNumPlayersSetUp; i++) {
                    if (i != nPlayer && gPlayers[i].horseLetters < SKILLZONEHORSE_NUM_LETTERS) {
                        nStillIn++;
                    }
                }
                if (nStillIn == 0) {
                    bStart = 1;
                    nTrigger = GB_TRIGGER_LAST_IN_HORSE;
                }
            } else if (GM_GetModeType() == GM_SkillZoneTargetToTarget_mode) {
                if (GameModeSkillZoneBase_CountGreensHit(nPlayer) == SKILLZONE_MAX_TARGETS - 1) {
                    bStart = 1;
                    nTrigger = GB_TRIGGER_LAST_TARGET;
                }
            } else if ((GM_GetModeType() == GM_SkillZoneTarget_mode
                        || GM_GetModeType() == GM_SkillZoneTarget_mode)
                       && GameModeSkillZoneBase_CountGreensHit(nPlayer) == SKILLZONE_MAX_TARGETS - 1) {
                nTarget = GameModeSkillZoneBase_GetGreenTargetted(nPlayer);
                if (gPlayers[nPlayer].greensHit[nTarget] == 0) {
                    bStart = 1;
                    nTrigger = GB_TRIGGER_LAST_TARGET;
                }
            }
            if (bStart) {
                GameEffects_StartScriptedGB(nPlayer, nTrigger);
            }
        }
    }
}

// The ball is hit with a GameBreaker up: its letterbox starts, and a camera sequence of its own, except on
// the target games' course.
void GameEffects_ScriptedGameBreakerBallHitTrigger(int playerID) {
    int startLie;
    f32 shotDist;
    CameraController_t* pCameraController;
    if ((!(gSession.uFlags & SESSION_DEMO_SETUP) || !(gSession.uFlags & SESSION_DEMO_STAGED))
        && gGameEffects.bGameBreaker) {
        if (Game_GetCourse() == COURSE_SKILLZ) {
            gGameEffects.bBallHit = 1;
            return;
        }
        startLie = gPlayers[playerID].ball.lie;
        shotDist = EXPERT_PlrClubDistance(playerID, gPlayers[playerID].type, gPlayers[playerID].club);
        shotDist *= Physics_GetLiePowerPercentage(&gPlayers[playerID].ball);
        shotDist *= SW_vGetShotPower(playerID);
        GameEffects_SetHalfTime(0, playerID);
        GameEffects_SetDoubleTime(0, playerID);
        pCameraController = ViewController_GetCameraControl(gPlayers[playerID].viewControllerID[0]);
        pCameraController->pSequence = DynamicCam_ChooseSequence(playerID, startLie, SURFCLASS_GREEN_e,
                                                                 CAMSTATE_GAMEBREAKER_HIT, 1, shotDist);
        gGameEffects.bBallHit = 1;
        if (gGameEffects.fPreHitTime > GB_OPEN_TIME) {
            gGameEffects.fPreHitTime = GB_OPEN_TIME;
        }
    }
}

// Whether the putt about to be played is big enough for a GameBreaker: for an eagle or better, a record, the
// lead or the win, a twelfth birdie of the round or a second eagle in a row.
u8 GameEffects_IsScriptedGameBreaker(int playerID) {
    u8 isGameBreaker = 0;
    int par;
    int strokes;
    TGD_TerrainInfo* pTerrainData;
    const TGD_MaterialInfo* aimLie;
    f32 distanceToPin;
    pTerrainData = Ter_GetTGD();
    if (!pTerrainData) {
        return 0;
    }
    if (!gpGame->bAllowGameBreakers) {
        return 0;
    }
    par = GM_GetCurrentHolePar();
    strokes = gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()] + 1;
    aimLie = Ter_GetSupportingGroundMaterial(pTerrainData, gPlayers[playerID].originalTargetPos);
    distanceToPin = GameAnalysis_GetCurrentDistanceToPin(playerID);
    if (!aimLie) {
        return 0;
    }
    if (gPlayers[playerID].ball.lie == LIE_GREEN_e && par - strokes >= 2) {
        isGameBreaker = 1;
    } else if (gPlayers[playerID].ball.lie == LIE_GREEN_e
               && HighScoreRecords_CheckRecord(RECORD_LONGEST_PUTT, distanceToPin, 0,
                                               gpSaveData[playerID].szName, playerID)) {
        isGameBreaker = 1;
    } else if (gPlayers[playerID].ball.lie == LIE_GREEN_e && GM_IsPuttForLead(playerID)) {
        isGameBreaker = 1;
    } else if (gPlayers[playerID].ball.lie == LIE_GREEN_e && GM_IsPuttForWin(playerID)) {
        isGameBreaker = 1;
    } else if (gPlayers[playerID].ball.lie == LIE_GREEN_e
               && GameAnalysis_NumBirdiesSoFarThisRound(playerID, 0, 0) == 11
               && GameAnalysis_IsPuttFor(playerID) < RELATIVESCORE_PAR) {
        isGameBreaker = 1;
    } else if (gPlayers[playerID].ball.lie == LIE_GREEN_e
               && GameAnalysis_CurrentEagleStreak(playerID, 0) == 1
               && GameAnalysis_IsPuttFor(playerID) < RELATIVESCORE_BIRDIE) {
        isGameBreaker = 1;
    }
    return isGameBreaker;
}

// The situation scripts ask for a GameBreaker on a ball in flight. It has to have some way to go to where it
// will end up.
void GameEffects_InFlightGameBreakerTrigger(int playerID) {
    int endLie;
    int startLie;
    CameraController_t* pCameraController;
    CameraSequence_t* pCameraSeq;
    CameraChainLink* newLink;
    f32 shotDistance;
    f32 actualDistanceLeft;
    f32 interpTime;
    f32 interpSpeed;
    int interpType;
    int timeTrigger;
    f32 timeTriggerTime;
    f32 startToEnd[4];
    f32 actualBallToEnd[4];
    if (((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED))
        || gSession.bReplay || gSession.nSplitScreen || gSession.bDemo || !gpGame->bAllowGameBreakers) {
        return;
    }
    if (!(gPlayers[playerID].replayFlags & REPLAYFLAG_TAP_IN) && !PLR_IsAIPlayer(playerID)
        && gGameEffects.bGameBreaker != 1) {
        LLMath_Subtract3(gPlayers[playerID].ball.location, gPlayers[playerID].estimatedBall.location,
                         actualBallToEnd);
        actualBallToEnd[1] = 0.0f;
        actualDistanceLeft = Math_Sqrt(LLMath_LengthSquared3(actualBallToEnd));
        if (gPlayers[playerID].club == CLUB_PUTTER_e) {
            if (actualDistanceLeft < 1.0f) {
                return;
            }
        } else if (gPlayers[playerID].type == SHOT_TYPE_DRIVE_e) {
            if (actualDistanceLeft < 10.0f) {
                return;
            }
        } else if (actualDistanceLeft < 5.0f) {
            return;
        }
        if (!gPlayers[playerID].hitFlag && Ter_GetTGD()) {
            LLMath_Subtract3(gPlayers[playerID].ball.initialShotPosition,
                             gPlayers[playerID].estimatedBall.location, startToEnd);
            startToEnd[1] = 0.0f;
            shotDistance = Math_Sqrt(LLMath_LengthSquared3(startToEnd));
            startLie = gPlayers[playerID].ball.lie;
            if (gPlayers[playerID].estimatedBall.surfaceID >= 0) {
                endLie = gSurfaceTypes[gPlayers[playerID].estimatedBall.surfaceID].lieID;
            } else {
                endLie = SURFCLASS_OTHER_e;
            }
            gGameEffects.bClosing = 0;
            gGameEffects.bGameBreaker = 1;
            gGameEffects.fGBTime = 0.0f;
            gGameEffects.fPreHitTime = 0.0f;
            gGameEffects.nGBType = GB_PREDICTED;
            gGameEffects.nPlayer = playerID;
            gGameEffects.bPaused = 0;
            gGameEffects.nHeartbeats = 0;
            GameEffects_SetHalfTime(0, playerID);
            GameEffects_SetDoubleTime(0, playerID);
            pCameraController = ViewController_GetCameraControl(gPlayers[playerID].viewControllerID[0]);
            pCameraSeq = DynamicCam_ChooseSequence(playerID, startLie, endLie, CAMSTATE_GAMEBREAKER_FLIGHT, 1,
                                                   shotDistance);
            newLink = DynamicCam_ChooseScriptInSequence(pCameraSeq, CAMEVENT_FLIGHT_START, &interpType,
                                                        &interpTime, &interpSpeed, &timeTrigger,
                                                        &timeTriggerTime, playerID);
            if (newLink != NULL && pCameraController->script.pShot != newLink
                && pCameraController->script.pNextShot != newLink
                && !CamScript_SkipLookBackCam(&pCameraController->script, newLink, playerID)) {
                if (interpType == CAMINTERP_CUT && CamScript_DoesScriptTrackGolfer(newLink)) {
                    if (gPlayers[playerID].type != SHOT_TYPE_PUTT_e
                        && CharacterState_GetCurrentSKAState(gPlayers[playerID].pCharacterAnim)
                               != CHARANIM_REACTION) {
                        CharacterState_SetSKAState(gPlayers[playerID].pCharacterAnim, CHARANIM_WATCH_BALL);
                        if (0.0f == interpTime) {
                            interpTime = FRAME_TIME;
                        }
                    }
                }
                pCameraController->pSequence = pCameraSeq;
                pCameraController->script.nRequestedEvent = CAMEVENT_FLIGHT_START;
                pCameraController->script.nHandledEvent = CAMEVENT_NONE;
            }
            EVENT_Trigger(playerID, kEventID_PredictedGameBreakerStarted, 0, -1);
        }
    }
}

// The shot is over: the letterbox starts to close, and the commentary line and crowd reaction kept for it
// play, by whether a scripted GameBreaker came off. A predicted one always does. playerID is not read.
void GameEffects_EndGameBreaker(int playerID) {
    if (gGameEffects.bGameBreaker) {
        gGameEffects.bClosing = 1;
        if (gGameEffects.fGBTime > GB_OPEN_TIME) {
            gGameEffects.fGBTime = GB_OPEN_TIME;
        }
        switch (gGameEffects.nGBType) {
        case GB_PREDICTED:
            EVENT_Trigger(gGameEffects.nPlayer, kEventID_PredictedGameBreakerEnd, 0, -1);
            if (gGameEffects.bPostGBLine) {
                Gaud_StartRegularComment(gGameEffects.nPostGBLine, COMMENT_PLAY_NEXT);
                gGameEffects.bPostGBLine = 0;
            }
            Gaud_InitCrowdReactionSound(GB_CROWD_REACTION_SUCCESS, CROWD_REACSIT_STOP_FOLLOWING);
            return;
        case GB_SCRIPTED:
            EVENT_Trigger(gGameEffects.nPlayer, kEventID_ScriptedGameBreakerEnd, 0, -1);
            if (GameEffects_ScriptedGBDidIt(&gPlayers[gGameEffects.nPlayer].ball, gGameEffects.nPlayer, 0)) {
                if (gGameEffects.bPostGBLine) {
                    Gaud_StartRegularComment(gGameEffects.nPostGBLine, COMMENT_PLAY_NEXT);
                    gGameEffects.bPostGBLine = 0;
                }
                Gaud_InitCrowdReactionSound(GB_CROWD_REACTION_SUCCESS, CROWD_REACSIT_STOP_FOLLOWING);
            } else {
                if (gGameEffects.bPostGBNegLine) {
                    Gaud_StartRegularComment(gGameEffects.nPostGBNegLine, COMMENT_PLAY_NEXT);
                }
                Gaud_InitCrowdReactionSound(gGameEffects.nPostGBCrowdLevel, CROWD_REACSIT_STOP_FOLLOWING);
                gGameEffects.bPostGBCrowdLevel = 0;
            }
            gGameEffects.bPostGBNegLine = 0;
            break;
        }
    }
}

void GameEffects_RenderGameBreakerEffects(void) {
    if (gGameEffects.bGameBreaker && gSession.nPaused == 0 && !gGameEffects.bPaused) {
        switch (gGameEffects.nGBType) {
        case GB_PREDICTED:
            GameEffects_RenderPredictedGB();
            return;
        case GB_SCRIPTED:
            GameEffects_RenderScriptedGB();
            break;
        }
    }
}

// Half time comes on as the ball nears where it will end up.
static void GameEffects_RenderPredictedGB(void) {
    f32 letterBoxHeight;
    f32 distToBall;
    f32 distToBallVec[3];
    GameEffects* pGE;
    if (gGameEffects.fGBTime < GB_OPEN_TIME) {
        letterBoxHeight = GB_LETTERBOX_HEIGHT * (gGameEffects.fGBTime / GB_OPEN_TIME);
    } else {
        letterBoxHeight = GB_LETTERBOX_HEIGHT;
    }
    pGE = &gGameEffects;       // fake match: makes the compiler read nPlayer again
    LLMath_Subtract3(gPlayers[pGE->nPlayer].ball.location, gPlayers[pGE->nPlayer].estimatedBall.location,
                     distToBallVec);
    distToBallVec[1] = 0.0f;
    distToBall = Math_Sqrt(LLMath_LengthSquared3(distToBallVec));
    if (!PLR_IsAIPlayer(gGameEffects.nPlayer)) {
        if (gPlayers[gGameEffects.nPlayer].type == SHOT_TYPE_PUTT_e) {
            if (distToBall < 2.0f && !gGameEffects.bClosing) {
                GameEffects_SetHalfTime(1, gGameEffects.nPlayer);
            } else {
                GameEffects_SetHalfTime(0, pGE->nPlayer);
            }
        } else if (distToBall < 4.0f && !gGameEffects.bClosing) {
            GameEffects_SetHalfTime(1, pGE->nPlayer);
        } else {
            GameEffects_SetHalfTime(0, pGE->nPlayer);
        }
    } else {
        GameEffects_SetHalfTime(0, pGE->nPlayer);
    }
    GameEffects_DrawLetterBoxes(letterBoxHeight);
    if (gGameEffects.bClosing) {
        gGameEffects.fGBTime -= gSession.fFrameTime;
        if (gGameEffects.fGBTime < 0.0f) {
            gGameEffects.bGameBreaker = 0;
            GameEffects_SetHalfTime(0, pGE->nPlayer);
        }
    } else {
        gGameEffects.fGBTime += gSession.fFrameTime;
    }
}

// The letterbox only comes once the ball is hit.
static void GameEffects_RenderScriptedGB(void) {
    f32 letterBoxHeight;
    if (gGameEffects.bBallHit) {
        gGameEffects.fPreHitTime -= gSession.fFrameTime;
    } else {
        gGameEffects.fPreHitTime += gSession.fFrameTime;
    }
    if (gGameEffects.bBallHit) {
        if (gGameEffects.fGBTime < GB_OPEN_TIME) {
            letterBoxHeight = GB_LETTERBOX_HEIGHT * (gGameEffects.fGBTime / GB_OPEN_TIME);
        } else {
            letterBoxHeight = GB_LETTERBOX_HEIGHT;
        }
        GameEffects_DrawLetterBoxes(letterBoxHeight);
        if (gGameEffects.bClosing) {
            gGameEffects.fGBTime -= gSession.fFrameTime;
            if (gGameEffects.fGBTime < 0.0f) {
                gGameEffects.bGameBreaker = 0;
            }
        } else {
            gGameEffects.fGBTime += gSession.fFrameTime;
        }
    }
}

// Two half-transparent black bars, height a fraction of the screen.
static void GameEffects_DrawLetterBoxes(f32 height) {
    f32 boxVerts[2][4];
    f32 boxUVs[2][4];
    f32 color[4];
    PR_vSetCurrentUsage(PR_USAGE_2D);
    DS_vEnableZBufferUpdate(0);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    RenderState_SetDrawFlags(0);
    RenderState_Flush();
    color[0] = 0.0f;
    color[1] = 0.0f;
    color[2] = 0.0f;
    color[3] = 0.5f;
    PR_vFillVerticesWith2DRect(boxVerts[0], boxUVs[0], 0.0f, 0.0f, 1.0f, height);
    PR_vSetCurrentColor(color);
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, boxVerts[0], NULL, boxUVs[0], 2);
    PR_vFillVerticesWith2DRect(boxVerts[0], boxUVs[0], 0.0f, 1.0f - height, 1.0f, 1.0f);
    PR_vSetCurrentColor(color);
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, boxVerts[0], NULL, boxUVs[0], 2);
    DS_vEnableZBufferUpdate(1);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_Flush();
}

// What the GameBreaker adds to the cameras' field of view.
f32 GameEffects_FieldOfViewChange(void) {
    if (!gGameEffects.bGameBreaker) {
        return 0.0f;
    }
    if (gSession.nPaused != 0) {
        return 0.0f;
    }
    if (gGameEffects.bPaused) {
        return 0.0f;
    }
    if (gGameEffects.nGBType == GB_PREDICTED) {
        if (gGameEffects.fGBTime < GB_OPEN_TIME) {
            return GB_FOV_CHANGE * (gGameEffects.fGBTime / GB_OPEN_TIME);
        }
        return GB_FOV_CHANGE;
    }
    if (gGameEffects.nGBType == GB_SCRIPTED) {
        if (gGameEffects.fGBTime < GB_OPEN_TIME) {
            return GB_FOV_CHANGE * (gGameEffects.fGBTime / GB_OPEN_TIME);
        }
        return GB_FOV_CHANGE;
    }
    return 0.0f;
}

// The GameBreaker adds nothing to the depth of field.
f32 GameEffects_DepthOfFieldChange(f32 curDOF) {
    return 0.0f;
}

// Whether the camera's landing estimate may simulate the ball ahead: always for a putt, else only once the
// player can no longer put spin on the ball.
u8 GameEffects_SimulateBall(int playerID) {
    if (gPlayers[playerID].type == SHOT_TYPE_PUTT_e) {
        return 1;
    }
    return gGameEffects.bSpinWindowDone;
}

// The player can no longer put spin on the ball, so the predicted ball starts over from the real one.
void GameEffects_SpinWindowDone(int playerID) {
    Player* pPlayer = &gPlayers[playerID];
    if (!gSession.bReplay || pPlayer->estimatedBall.state != PHYSICS_BALLSTATE_BallDead_e) {
        Mem_cpy(&pPlayer->estimatedBall, &pPlayer->ball, sizeof(PhysicsBall_t));
        pPlayer->estimatedBall.playerID = -1;
    }
    gGameEffects.bSpinWindowDone = 1;
}

u8 GameEffects_IsSlowDownSwingOn(int playerID) {
    return gGameEffects.bSlowMo;
}

// Runs the game at amount times its speed, for the heartbeat and shutter cameras and the replay's swing.
void GameEffects_SetSuperSlowMo(u8 on, f32 amount, int ePlayerID) {
    if (on) {
        if (!gGameEffects.bSlowMo) {
            if (amount < 1.0f) {
                EVENT_Trigger(ePlayerID, kEventID_SlowMotionStart, gPlayers[ePlayerID].Pos, -1);
            } else {
                EVENT_Trigger(ePlayerID, kEventID_FastMotionStart, gPlayers[ePlayerID].Pos, -1);
            }
            gGameEffects.bSlowMo = on;
        }
        gGameEffects.fSlowMo = amount;
        gGameEffects.bHalfTime = 0;
        gGameEffects.bDoubleTime = 0;
        return;
    }
    if (gGameEffects.bSlowMo) {
        gGameEffects.bSlowMo = on;
        if (gGameEffects.fSlowMo < 1.0f) {
            EVENT_Trigger(ePlayerID, kEventID_SlowMotionEnd, gPlayers[ePlayerID].Pos, -1);
            return;
        }
        EVENT_Trigger(ePlayerID, kEventID_FastMotionEnd, gPlayers[ePlayerID].Pos, -1);
    }
}

// Stops the heartbeat's rumble once it has run its few frames.
void GameEffects_UpdateGameEffects(int PlayerID) {
    int controllerNumber = gPlayers[PlayerID].Controller;
    if (gGameEffects.bRumble) {
        if (++gGameEffects.nRumbleFrames == HEARTBEAT_RUMBLE_FRAMES) {
            gGameEffects.bRumble = 0;
            if (PLR_IsLocalHumanController(controllerNumber)) {
                Input_vVibrateWave(controllerNumber, 0);
            }
        }
    }
}

// One beat of the heartbeat sound.
void GameEffects_VibrateControllerForHeartbeat(int PlayerID) {
    int controllerNumber;
    if (gGameEffects.nHeartbeats < HEARTBEAT_MAX_RUMBLES) {
        gGameEffects.nHeartbeats++;
        controllerNumber = gPlayers[PlayerID].Controller;
        if (!gGameEffects.bRumble) {
            if (PLR_IsLocalHumanController(controllerNumber)) {
                Input_vVibrateWave(controllerNumber, 0xFF);
            }
            gGameEffects.bRumble = 1;
            gGameEffects.nRumbleFrames = 0;
        }
    }
}

// Whether the GameBreaker keeps other commentary quiet. A scripted one does once its letterbox is open, and
// while it closes only if it came off.
u8 GameEffects_SkipOtherCommentary(void) {
    if (!gGameEffects.bGameBreaker) {
        return 0;
    }
    if (gGameEffects.nGBType == GB_PREDICTED) {
        return 1;
    }
    if (gGameEffects.bClosing) {
        return GameEffects_ScriptedGBDidIt(&gPlayers[gGameEffects.nPlayer].ball, gGameEffects.nPlayer, 0);
    }
    return gGameEffects.fGBTime >= GB_OPEN_TIME;
}

// Whether the shot earned its scripted GameBreaker: in the cup, on the green of a par 5 in two, a trophy ball
// or a record. With predicted, ball is where the shot is expected to end.
u8 GameEffects_ScriptedGBDidIt(PhysicsBall_t* ball, int ePlayerID, u8 predicted) {
    u8 par5in2;
    int trophyBall;
    int recordBall;
    int numStrokes;
    if (ball->lie != LIE_GREEN_e || !(gGameEffects.uTriggers & (1 << GB_TRIGGER_PAR5_IN_TWO))) {
        par5in2 = 0;
    } else if (GM_GetCurrentHolePar() != 5) {
        par5in2 = 0;
    } else if (predicted && gPlayers[ePlayerID].strokes[GM_GetCurrentHoleIndex()] != 1) {
        par5in2 = 0;
    } else if (!predicted && gPlayers[ePlayerID].strokes[GM_GetCurrentHoleIndex()] != 2) {
        par5in2 = 0;
    } else {
        par5in2 = 1;
    }
    trophyBall = EarningsManager_GetEndOfShotTrophyBall(ePlayerID, ball, predicted);
    recordBall = HighScoreRecords_GetEndOfShotRecord(ePlayerID, ball, 0, predicted, 1);
    if (!predicted) {
        if (recordBall == 0 && trophyBall == 0) {
            recordBall = GUI_AreTrophysOrRecordsQueued();
        }
        numStrokes = gPlayers[ePlayerID].strokes[GM_GetCurrentHoleIndex()];
    } else {
        numStrokes = gPlayers[ePlayerID].strokes[GM_GetCurrentHoleIndex()] + 1;
    }
    if ((ball->lie == LIE_INCUP_e && !GM_IsShotOverLimit(ePlayerID, numStrokes - 1)) || par5in2
        || recordBall || trophyBall) {
        return 1;
    }
    return 0;
}

// Pauses a GameBreaker, or resumes one that is paused. pauseOn is not read.
void GameEffects_Pause(u8 pauseOn) {
    if (gGameEffects.bGameBreaker) {
        if (gGameEffects.bPaused) {
            gGameEffects.bPaused = 0;
            if (gGameEffects.nGBType == GB_SCRIPTED) {
                EVENT_Trigger(gGameEffects.nPlayer, kEventID_ScriptedGameBreakerStarted, 0, -1);
                return;
            }
            EVENT_Trigger(gGameEffects.nPlayer, kEventID_PredictedGameBreakerStarted, 0, -1);
            return;
        }
        gGameEffects.bPaused = 1;
        if (gGameEffects.nGBType == GB_SCRIPTED) {
            EVENT_Trigger(gGameEffects.nPlayer, kEventID_ScriptedGameBreakerEnd, 0, -1);
            return;
        }
        EVENT_Trigger(gGameEffects.nPlayer, kEventID_PredictedGameBreakerEnd, 0, -1);
    }
}

f32 GameEffects_GetLetterboxHeight(void) {
    if (gGameEffects.bGameBreaker) {
        if (gGameEffects.fGBTime < GB_OPEN_TIME) {
            return GB_LETTERBOX_HEIGHT * (gGameEffects.fGBTime / GB_OPEN_TIME);
        }
        return GB_LETTERBOX_HEIGHT;
    }
    return 0.0f;
}

static void GameEffects_SendMessage50(void) {
    GameMsg_Send(50);
}

static void GameEffects_ClearSingleStep_Empty(void) {
}

// Whether to run the game for one tick of 1/60 second. Never.
static u8 GameEffects_IsSingleStepPending(void) {
    return 0;
}

// Whether every frame counts as one tick of 1/60 second. Never.
static u8 GameEffects_IsFixedTimeStepOn(void) {
    return 0;
}

// Whether holing this putt would take the lead: the mode decides.
static u8 GM_IsPuttForLead(int PlayerID) {
    return gpGame->pfnIsPuttForLead(PlayerID);
}

// Whether the ball moves on this frame of half time: only every nSlowFrameInterval-th one.
static u8 GameEffects_StartOfSlowMoFrame(void) {
    if (gGameEffects.nSlowFrameInterval == 0) {
        return 1;
    }
    return (gGameEffects.nSlowFrames % gGameEffects.nSlowFrameInterval) == 0;
}

static u8 GameEffects_IsHalfTimeOn(void) {
    return gGameEffects.bHalfTime;
}

static asm void LLMath_Subtract3(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}
