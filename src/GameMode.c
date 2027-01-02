// GameMode.c: the round's flow: the start of each hole, the end of a turn, a hole and the game, what a
// shot costs, mulligans, drops and concessions, the golfer's animations before and after a shot, the
// buttons while aiming, the ball's flight frame by frame, and how complete a save profile is.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "breakline.h"
#include "greengrid.h"
#include "game/save.h"
#include "game/earnings.h"
#include "game/modes/pgatoursim.h"
#include "sitdev.h"

static void  LLMath_Subtract(const f32* src1, const f32* src2, f32* dest);
static void  LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static u8    GM_IsRoundForcedOver(int PlayerID);
static void  GM_EndOfGolferTurn_HoleFinished(int PlayerID);
static void  GM_EndOfGolferTurn_GameFinished(int PlayerID);
static void  GM_HoleFinished_GameNotFinished(int PlayerID);
static u8    GM_CheckForAIConcede(int PlayerID);

static void  GM_CheckBallForUIHints(int PlayerID);

static u8    GM_bIsZoomButtonPressed(int nPlayer);
static u8    GM_bIsElevatorCamButtonPressed(int nPlayer);
static u8    GM_bIsAltSwingButtonPressed(int nPlayer);
static u8    GM_bIsMidholeFlybyButtonPressed(int nPlayer);

// fake match: never called, puts 1.0f first among the file's float constants.
static f32 GM_OrderConstants(f32 x) {
    return x + 1.0f;
}

// Once, as the game starts.
void GM_vInitModuleONCE(void) {
    gbSplitScreen = 0;
    gCurrentPlayer = 0;
}

void GM_vCloseModuleONCE(void) {
}

// A round starts, before its data is loaded. When a Play Now challenge is already running, it has cleared
// the last round's scores and chosen its holes itself (PlayNow_StartChallenge).
void GM_InitModule_PreDataStream(void) {
    if (PlayNow_IsChallengeRunning() == 0) {
        GM_ClearDataForNewGame();
        GM_InitializeCurrentHoleToFirstSelected();
    }
    gpGame->pfnStartGamePreData();
    GM_SetNeedToBuildPlayoffHoleList(1);
}

// The round that is starting has its data loaded and its players made.
void GM_InitModule_PostDataStream(void) {
    gpGame->pfnStartGamePostData();
}

// The round is over: shuts down the mode and stops the controllers' vibration (GUI_DeInit). The last four
// calls are of empty functions.
void GM_DeInitModule(void) {
    gpGame->pfnShutdown();
    GUI_DeInit();
    GameModeDriverPGATour_FreeStreamMemory();
    PlayNow_DeInit_Empty();
    GM_Earnings_FreeStreamMemory();
    GM_CourseInfo_DeInit();
}

// Moves the round on to its next hole and has it loaded; 0 when there is none. Where players get one
// mulligan per nine, they have it back for the back nine.
int GM_GotoNextSelectedHole(void) {
    int i;
    for (i = gpGame->nCurHole + 1; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            if (GM_GetMulligans() == GM_MULLIGANS_ONE_PER_NINE && gpGame->nCurHole < 9 && i >= 9) {
                GM_ClearMulliganCounters();
            }
            GM_SetCurrentHole(i);
            HoleLoader_QueueNextHole();
            return 1;
        }
    }
    return 0;
}

// A hole starts, once it is loaded. Views 2 and 3, which are never used, are turned off.
void GM_InitForHole(void) {
    int i;
    PlayerNumber_t j;
    ViewController_TurnOnViewController(2, 0);
    ViewController_TurnOnViewController(3, 0);
    GM_InitBallsToTee();
    Wind_InitForHole();
    gpGame->pfnLoadHole();
    GameEffects_ResetGameEffectSettings();
    GUI_Init();
    HoleContest_InitForHole();
    if (gpGame->bDoFlyBy) {
        GM_FlyByMode_Init();
    }
    for (i = 0; i < gNumPlayersSetUp; i++) {
        GM_ClearHoleBonusStats(i);
    }
    gpGame->bNextHoleSet = 0;
    gCurrentPlayer = gpGame->pfnGetHonors(PLAYER_NONE);
    EVENT_Trigger(EVENT_NO_PLAYER, kEventID_BeginHole, 0, -1);
    for (j = 0; j < NUM_PLAYER_SLOTS; j++) {
        gpGame->nFlybyButtonCounter[j] = 0;
        gpGame->nAltCameraCounter[j] = 0;
        gPlayers[j].usedMulliganThisHole = 0;
        gPlayers[j].shotLimitExceeded = 0;
    }
}

// The golfer's turn is over. Unless that finishes the hole, the golfer waits for the next turn, but in
// speed golf plays straight on until holed out. In the modes where they can, a CPU player may give the
// hole up instead.
void GM_EndOfGolferTurn(int PlayerID) {
    u8 playerWait;
    AICore_ReleasePhantom();
    gpGame->pfnEndGolferTurn(PlayerID);
    Character_Sleep(gPlayers[PlayerID].pCharacterAnim);
    EVENT_Trigger(PlayerID, kEventID_EndTurn, 0, -1);
    GUI_HideAllHelpTips();
    if (gpGame->pfnHoleFinished(PlayerID, 0) || GM_IsRoundForcedOver(PlayerID)) {
        GM_EndOfGolferTurn_HoleFinished(PlayerID);
        return;
    }
    playerWait = 0;
    if (GM_IsSpeedGolfMode()) {
        if (PLR_HoledOut(PlayerID)) {
            playerWait = 1;
        }
    } else if (GM_GetModeType() == GM_LongDriveRace_mode) {
        playerWait = 1;
    } else if (gpGame->bAIConcedes) {
        if (GM_CheckForAIConcede(PlayerID)) {
            GM_GolferConcede_Hole(PlayerID);
        } else {
            playerWait = 1;
        }
    } else {
        playerWait = 1;
    }
    if (playerWait) {
        GOLFERSTATE_Set(GS_WAIT, PlayerID);
    }
}

// The hole is over. After the round's last hole, but not after a playoff hole, the round's goals are paid
// and the round goes into each player's statistics.
static void GM_EndOfGolferTurn_HoleFinished(int PlayerID) {
    int i;
    EVENT_Trigger(PlayerID, kEventID_EndHole, 0, -1);
    gpGame->pfnEndHole();
    if (GM_CurrentlyOnLastHole() && !gpGame->bInPlayoff && !GM_IsRoundForcedOver(PlayerID)) {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            GM_Earnings_PayRoundGoals(i, 0);
            GM_RecordIndividualRoundStats(i);
        }
    }
    if (gpGame->pfnGameFinished(0) || GM_IsRoundForcedOver(PlayerID)) {
        GM_EndOfGolferTurn_GameFinished(PlayerID);
        return;
    }
    GM_HoleFinished_GameNotFinished(PlayerID);
}

// The game is over: the mode settles who has won, and in most modes the goals decided at the end are paid.
// A mode with scorecards then shows its last one, and closing it ends the round. The demo, or a round that
// is already ending, ends without one.
static void GM_EndOfGolferTurn_GameFinished(int PlayerID) {
    int i;
    int nView;
    EVENT_Trigger(PlayerID, kEventID_EndGame, 0, -1);
    gpGame->bUnreadGameFinished = 1;
    EASBio_SetCurrentGameWon(0);
    gpGame->pfnEndGame();
    if (EASBio_IsCurrentGameWon() && gSession.bDemo == 0) {
        EASBio_IncrementGamesWon(1);
    }
    if (gpGame->bPayRoundGoals) {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            GM_Earnings_PayRoundGoals(i, 1);
        }
    }
    if (gSession.bEndLoop == 0 && gSession.bDemo == 0) {
        if (gpGame->bDisplayScorecard) {
            if (!gpGame->bDefaultScorecard || PlayNow_IsChallengeRunning()) {
                GUI_EndOfGameScorecard(1);
            } else {
                GUI_EndOfGameScorecard(0);
            }
        }
        GOLFERSTATE_Set(GS_WAIT, PlayerID);
        nView = gPlayers[PlayerID].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SCORE_CARD, PlayerID,
                                      nView);
        return;
    }
    gSession.bEndLoop = 1;
}

// The hole is over and another follows: shows the scorecard, unless the mode has none or one is up.
static void GM_HoleFinished_GameNotFinished(int PlayerID) {
    int nView;
    gpGame->pfnEndTurnEndHoleNotGame(PlayerID);
    if (gpGame->bDisplayScorecard && !GUI_ScoreCardUp()) {
        if (!gpGame->bDefaultScorecard || PlayNow_IsChallengeRunning()) {
            GUI_BetweenHolesScorecard(1);
        } else {
            GUI_BetweenHolesScorecard(0);
        }
    }
    GOLFERSTATE_Set(GS_WAIT, PlayerID);
    nView = gPlayers[PlayerID].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SCORE_CARD, PlayerID,
                                   nView);
    GUI_HideAllToggleUI();
}

// Whether a CPU player gives up the hole: after three penalties in a row, or when it is still off the
// green, more than 3 strokes behind a player on it. Only the players before it in the list are compared.
static u8 GM_CheckForAIConcede(int PlayerID) {
    u8  concede = 0;
    PlayerNumber_t i;
    if (PLR_IsAIPlayer(PlayerID)) {
        if (gPlayers[PlayerID].ball.lie != LIE_INCUP_e) {
            if (gPlayers[PlayerID].OBCount > 2) {
                concede = 1;
            } else {
                for (i = 0; i < gSession.nNumPlayers; i++) {
                    if (i == PlayerID) break;
                    if (gPlayers[i].ball.lie == LIE_GREEN_e &&
                        gPlayers[PlayerID].ball.lie != LIE_GREEN_e &&
                        gPlayers[PlayerID].strokes[gpGame->nCurHole] >
                            gPlayers[i].strokes[gpGame->nCurHole] + 3) {
                        concede = 1;
                    }
                }
            }
        }
    }
    return concede;
}

// The ball has just been struck.
void GM_BallHit(int PlayerID) {
    gPlayers[PlayerID].lastShotOB = 0;
    GameMsg_SendInt(GAMEMSG_BALL_HIT, PlayerID);
    if (gpGame->bBallHitToggleUI) {
        GUI_ToggleUI(PlayerID, 0);
    }
}

// Counts a stroke, and a putt if it was one. In the PGA TOUR the leaderboard gets the new count.
void GM_PlayerAddStroke(int PlayerID) {
    gPlayers[PlayerID].strokes[gpGame->nCurHole]++;
    if (gPlayers[PlayerID].club == CLUB_PUTTER_e) {
        gPlayers[PlayerID].putts[gpGame->nCurHole]++;
    }
    if (GM_Currently_PgaTourMode()) {
        GM_PgaTourSim_SetUserEntrantHoleStrokes(PlayerID, gPlayers[PlayerID].strokes[gpGame->nCurHole]);
    }
}

// Stops a ball that is out of bounds or where it can't be played from, and adds the penalty stroke, if the
// place costs one. Returns 1 for a penalty and tells the player of it, but at the stroke limit it returns
// 0 and says nothing, and GM_PlayerTookShot picks the ball up. Speed golf for points or against the clock
// gets its 1 without a message.
u8 GM_CheckForBallOOB(int PlayerID) {
    PhysicsBall_t*        pBall = &gPlayers[PlayerID].ball;
    u8           outOfBounds = GM_IsBallOOB(PlayerID, pBall);
    const TGD_MaterialInfo* pSurfaceInfo =
        Ter_GetSupportingWorldMaterial(gPlayers[PlayerID].ball.pTerrainData, pBall->location);
    u8           unplayableLie;

    if (pSurfaceInfo == NULL) {
        outOfBounds = 1;
        unplayableLie = 0;
    } else if ((pSurfaceInfo->flags & MATERIAL_BALL_CAN_LIE)
               && !Ter_PointInFreeDropNetwork(pBall->location)) {
        unplayableLie = 0;
    } else {
        unplayableLie = 1;
    }
    gPlayers[PlayerID].lastShotOB = 0;
    if (outOfBounds || unplayableLie) {
        gPlayers[PlayerID].ball.state = 0;
        if (outOfBounds || (unplayableLie && (pSurfaceInfo->flags & MATERIAL_PENALTY))) {
            gPlayers[PlayerID].lastShotOB = 1;
            gPlayers[PlayerID].OBCount++;
            gPlayers[PlayerID].strokes[gpGame->nCurHole]++;
            if (gPlayers[PlayerID].club == CLUB_PUTTER_e) {
                gPlayers[PlayerID].putts[gpGame->nCurHole]++;
            }
            if (GM_Currently_PgaTourMode()) {
                GM_PgaTourSim_SetUserEntrantHoleStrokes(PlayerID,
                                                        gPlayers[PlayerID].strokes[gpGame->nCurHole]);
            }
            if (GM_GetModeType() == GM_SpeedGolf_mode || GM_GetModeType() == GM_SpeedGolfPoints_mode) {
                return 1;
            }
            if (gpGame->bStrokeLimit && gPlayers[PlayerID].strokes[gpGame->nCurHole] >= GM_STROKE_LIMIT) {
                if (GM_Currently_PgaTourMode()) {
                    GM_PgaTourSim_SetUserEntrantHoleStrokes(PlayerID, GM_STROKE_LIMIT);
                }
                return 0;
            }
            if (pSurfaceInfo != NULL &&
                (pSurfaceInfo->lieID == SURFCLASS_WATER_e ||
                 pSurfaceInfo->lieID == SURFCLASS_WATER_OOB_e)) {
                GUI_StartPostShotUI(GUI_POST_SHOT_WATER, 0.0f, PlayerID);
            } else {
                GUI_StartPostShotUI(GUI_POST_SHOT_OUT_OF_BOUNDS, 0.0f, PlayerID);
            }
            CameraController_PostEvent(
                    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                    CAMEVENT_OUT_OF_BOUNDS, PlayerID);
            return 1;
        }
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMEVENT_OUT_OF_BOUNDS,
                                   PlayerID);
        return 0;
    }
    gPlayers[PlayerID].OBCount = 0;
    return 0;
}

// Shows the player's score for the hole, as the ball is holed.
static void GM_CheckBallForUIHints(int PlayerID) {
    int diff;
    if (gPlayers[PlayerID].strokes[gpGame->nCurHole] == 1) {
        GUI_StartPostShotUI(GUI_POST_SHOT_HOLE_IN_ONE, 0.0f, PlayerID);
        return;
    }
    diff = gPlayers[PlayerID].strokes[gpGame->nCurHole] - GM_GetCurrentHolePar();
    switch (diff) {
    case -3: GUI_StartPostShotUI(GUI_POST_SHOT_ALBATROSS, 0.0f, PlayerID); break;
    case -2: GUI_StartPostShotUI(GUI_POST_SHOT_EAGLE, 0.0f, PlayerID); break;
    case -1: GUI_StartPostShotUI(GUI_POST_SHOT_BIRDIE, 0.0f, PlayerID); break;
    case 0:  GUI_StartPostShotUI(GUI_POST_SHOT_PAR, 0.0f, PlayerID); break;
    case 1:  GUI_StartPostShotUI(GUI_POST_SHOT_BOGEY, 0.0f, PlayerID); break;
    case 2:  GUI_StartPostShotUI(GUI_POST_SHOT_DOUBLE_BOGEY, 0.0f, PlayerID); break;
    case 3:  GUI_StartPostShotUI(GUI_POST_SHOT_TRIPLE_BOGEY, 0.0f, PlayerID); break;
    default: GUI_StartPostShotUI(GUI_POST_SHOT_OVER_PAR, diff, PlayerID); break;
    }
}

// Shows how far from where it was played the ball has ended up, measured over the ground. Not every mode
// shows it.
static void GM_ShowYardage(int PlayerID) {
    if (gpGame->bShowYardage) {
        Player* p = &gPlayers[PlayerID];
        f32     x;
        f32     y;
        x = p->ball.location[0] - p->Pos[0];
        y = p->ball.location[2] - p->Pos[2];
        GUI_StartPostShotUI(GUI_POST_SHOT_YARDAGE, Math_Sqrt(x * x + y * y), PlayerID);
    }
}

// Moves a ball that has come to rest against an object, or beside ground it can't be played from, to a
// place near by where it can, or back to where the shot was played from. The long-drive modes and the
// target games leave it where it is.
void GM_BumpBallForObstructions(int PlayerID) {
    f32 dropPosition[4];
    if (gpGame->bBumpObstructions) {
        if (gPlayers[PlayerID].ball.lie != LIE_TEE_e) {
            if (Ter_CheckObjectAndHazardObstruction(gPlayers[PlayerID].ball.location, 1.5f, 0, 1, 2.0f, 1,
                                                    0.577f)) {
                if (Ter_SearchForDropLocation(PlayerID, 0, 0, dropPosition)) {
                    Physics_DropBall(&gPlayers[PlayerID].ball, dropPosition);
                    return;
                }
                Physics_DropBall(&gPlayers[PlayerID].ball, gPlayers[PlayerID].PreShotBallPos);
                if (gPlayers[PlayerID].TeePosn[0] == gPlayers[PlayerID].Pos[0] &&
                    gPlayers[PlayerID].TeePosn[2] == gPlayers[PlayerID].Pos[2]) {
                    Physics_InitBall(&gPlayers[PlayerID].ball, gPlayers[PlayerID].PreShotBallPos, PlayerID);
                }
            }
        }
    }
}

// The ball has come to rest: counts the stroke and any penalty, pays what the shot has earned, and shows
// how it went. A player at the stroke limit picks the ball up, which scores one over the limit, or just
// the limit in the PGA TOUR. The shot clock's branch never runs, as there are no online games.
void GM_PlayerTookShot(int PlayerID) {
    u8 ballOOB;
    if (GM_CanPlayerTakeMulligan(PlayerID) && !(gPlayers[PlayerID].replayFlags & REPLAYFLAG_TAP_IN)) {
        GUI_ToggleMulligan(1);
    }
    if (!PLR_IsAIPlayer(PlayerID) && gSession.nSplitScreen == 0 && gpGame->bAllowReplays
        && gReplayData.bShotSaved) {
        GUI_ToggleReplay(1);
    }
    GM_PlayerAddStroke(PlayerID);
    ballOOB = GM_CheckForBallOOB(PlayerID);
    if (!ballOOB) {
        GM_RecordIndividualShotStats(PlayerID);
        GM_Earnings_PayShotGoals(PlayerID);
    }
    HoleContest_PlayerTookShot(PlayerID);
    if (HoleContest_IsReadyToDecide()) {
        HoleContest_PayWinner();
        if (HoleContest_IsLongestDriveHole()) {
            GUI_QueUIMessageMessage(GUI_QUEUE_RECORD, GUI_RECORD_LONGEST_DRIVE_CONTEST, 0, 0);
        }
        if (HoleContest_IsClosestToPinHole()) {
            GUI_QueUIMessageMessage(GUI_QUEUE_RECORD, GUI_RECORD_CLOSEST_TO_PIN_CONTEST, 0, 0);
        }
    }
    if (!ballOOB) {
        if (GM_CheckForBallInHole(PlayerID)) {
            GM_RecordIndividualHoleStats(PlayerID);
            GM_Earnings_PayHoledGoals(PlayerID);
            GM_CheckBallForUIHints(PlayerID);
            gpGame->pfnHoledOut(PlayerID);
        } else {
            if (GM_IsShotOverLimit(PlayerID, gPlayers[PlayerID].strokes[gpGame->nCurHole])) {
                gPlayers[PlayerID].ball.lie = LIE_INCUP_e;
                gPlayers[PlayerID].shotLimitExceeded = 1;
                if (GM_Currently_PgaTourMode()) {
                    gPlayers[PlayerID].strokes[gpGame->nCurHole] = GM_STROKE_LIMIT;
                } else {
                    gPlayers[PlayerID].strokes[gpGame->nCurHole] = GM_STROKE_LIMIT + 1;
                }
                gPlayers[PlayerID].putts[gpGame->nCurHole] = HOLE_NOT_FINISHED;
                GM_RecordIndividualHoleStats(PlayerID);
                GUI_StartPostShotUI(GUI_POST_SHOT_STROKE_LIMIT, 0.0f, PlayerID);
                gpGame->pfnHoledOut(PlayerID);
                gpGame->pfnShotOverLimit(PlayerID);
            } else if (OnlineGolf_bIsOnlineGame() && gPlayers[PlayerID].shotClockExpired) {
                int nExpired = gPlayers[PlayerID].shotClockExpiredCount;
                if (nExpired == 3) {
                    GUI_StartPostShotUI(GUI_POST_SHOT_SHOT_CLOCK3, nExpired, PlayerID);
                    if (PlayerID == 0) {
                        gPlayers[1].modepoints[GM_GetCurrentHoleIndex()] = 1;
                        gPlayers[1].matchwins++;
                    } else {
                        gPlayers[0].modepoints[GM_GetCurrentHoleIndex()] = 1;
                        gPlayers[0].matchwins++;
                    }
                } else if (nExpired == 2) {
                    GUI_StartPostShotUI(GUI_POST_SHOT_SHOT_CLOCK2, nExpired, PlayerID);
                } else {
                    GUI_StartPostShotUI(GUI_POST_SHOT_SHOT_CLOCK1, nExpired, PlayerID);
                }
            } else {
                GM_ShowYardage(PlayerID);
            }
        }
    } else {
        gpGame->pfnBallOOB(PlayerID);
    }
    GM_RecordBonusShotStats(PlayerID);
}

// Takes the last shot back, and the golfer plays it again; 0 when that isn't allowed. The flagstick is
// put back unless every player who shares the view is on the green, on the fringe or holed out.
u8 GM_PlayerTakeMulligan(int PlayerID) {
    int i;
    if (GM_GetMulligans() == GM_MULLIGANS_NONE) {
        return 0;
    }
    if ((s8)GOLFERSTATE_GetCurrentState(PlayerID) == GS_CONCEDED) {
        return 0;
    }
    if (GUI_IsAwardUIAnimating()) {
        return 0;
    }
    if (GM_GetMulligans() == GM_MULLIGANS_ONE_PER_NINE) {
        if (gPlayers[PlayerID].mulligan) {
            return 0;
        }
        gPlayers[PlayerID].mulligan = 1;
    }
    SitDev_OnMulligan();
    GUI_HideAllHelpTips();
    Ter_StopCrowdCheerAnimation(1);
    Gaud_StopComment();
    REPLAY_Restore(PlayerID);
    gPlayers[PlayerID].usedMulligan = 1;
    gPlayers[PlayerID].usedMulliganThisHole = 1;
    gpGame->pfnMulligan(PlayerID);
    if (gSession.bReplay) {
        REPLAY_Stop();
    }
    GolfCamera_SetSkipFancyPreshotCams(
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), 1);
    CharacterState_ResetSKAState(gPlayers[PlayerID].pCharacterAnim);
    CharacterState_ResetMorphState(gPlayers[PlayerID].pCharacterAnim, 1);
    GOLFERSTATE_Switch(GS_SWING, PlayerID);
    GUI_ToggleUI(PlayerID, 1);
    ViewController_GetIndexedViewController(gPlayers[PlayerID].viewControllerID[0])->bFlagOut = 1;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (gPlayers[i].playercut == 0 &&
            gPlayers[i].viewControllerID[0] == gPlayers[PlayerID].viewControllerID[0] &&
            gPlayers[i].ball.lie != LIE_FRINGE_e && gPlayers[i].ball.lie != LIE_GREEN_e &&
            gPlayers[i].ball.lie != LIE_INCUP_e) {
            ViewController_GetIndexedViewController(gPlayers[PlayerID].viewControllerID[0])->bFlagOut = 0;
        }
    }
    return 1;
}

// Whether the golfer plays an animation before the shot. Never within 40 yards of the tee on Wallaby
// Creek's 11th. With GM_ANIMS_SOME tee shots always have one, woods from elsewhere never, and other shots
// mostly, unless something is in the way. The staged demo has one off the tee alone.
int GM_DoPreshotAnimation(int index) {
    f32 vFromTee[4];
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) {
        return gPlayers[index].ball.lie == LIE_TEE_e;
    }
    if (gpGame->nPreShotAnimationsMode == GM_ANIMS_OFF) {
        return 0;
    }
    if (Game_GetCourse() == COURSE_WALLABY_CREEK && Game_GetCurHoleNum() == 10) {
        LLMath_Subtract(gPlayers[index].Pos, &Ter_GetTGD()->tee[gSession.nTeeSet[index]].x, vFromTee);
        vFromTee[1] = 0.0f;
        if ((f32)Math_Sqrt(LLMath_LengthSquared3(vFromTee)) < 40.0f) {
            return 0;
        }
    }
    if (gpGame->nPreShotAnimationsMode == GM_ANIMS_ON) {
        return 1;
    }
    if (gPlayers[index].ball.lie == LIE_TEE_e) {
        return 1;
    }
    if (gPlayers[index].ball.lie != LIE_TEE_e && gPlayers[index].club < CLUB_1IRON_e) {
        return 0;
    }
    if (Ter_CheckObjectAndHazardObstruction(gPlayers[index].ball.location, gpCamTuning->fBallObstructionDist,
                                            0, 1, 4.0f, 1, 0.577f)) {
        return 0;
    }
    return (Misc_RandFunc(RANDOM_PRESENTATION) % 100) < 85;
}

// Whether the golfer reacts to the shot. Never within 40 yards of the tee on Wallaby Creek's 11th, nor from
// a tee while still in the animation that watches the ball, nor when the animation would end somewhere
// the golfer can't stand: out of bounds, in water, on ground a ball can't lie on, or more than 0.2 yards down
// a slope steeper than one in ten. After a gimme only the best reaction is shown. During a GameBreaker there
// always is one, and in a replay when the golfer has a clip for it. Otherwise it is a matter of chance, but
// the two best reactions are certain.
int GM_ShowPostShotAnimation(int index) {
    f32          endOfAnimPos[4];
    f32          supportingNormal[4];
    f32          coveringNormal[4];
    f32          startToEnd[4];
    f32          vFromTee[4];
    const TGD_MaterialInfo* pSupportingSurfaceInfo;
    const TGD_MaterialInfo* pCoveringSurfaceInfo;
    f32          fSupportingTerrainHeight;
    f32          fCoveringTerrainHeight;
    int          type;
    TGD_TerrainInfo* pTerrainData;
    const TGD_MaterialInfo* pSurface;
    f32          fHeight;
    f32          startToEndLength;
    f32          slope;
    f32          startToEndHeight;

    type = Emotion_GetPredictedEmotionAnimationType(index);
    if (!GM_IsValidPostShotGameType()) {
        return 0;
    }
    if (Game_GetCourse() == COURSE_WALLABY_CREEK && Game_GetCurHoleNum() == 10) {
        LLMath_Subtract(gPlayers[index].Pos, &Ter_GetTGD()->tee[gSession.nTeeSet[index]].x, vFromTee);
        vFromTee[1] = 0.0f;
        if ((f32)Math_Sqrt(LLMath_LengthSquared3(vFromTee)) < 40.0f) {
            return 0;
        }
    }
    if (gPlayers[index].pCharacterAnim->nGroup == IGSKA_WATCH_BALL &&
        gPlayers[index].ball.initialSurfaceID == SURFACE_TEE) {
        return 0;
    }
    pTerrainData = Ter_GetTGD();
    if (pTerrainData) {
        Character_GetEndOfAnimationPosition(gPlayers[index].pCharacterAnim, endOfAnimPos);
        Ter_GetEnclosingGroundData(pTerrainData, endOfAnimPos, &fSupportingTerrainHeight,
                                   &pSupportingSurfaceInfo, supportingNormal, &fCoveringTerrainHeight,
                                   &pCoveringSurfaceInfo, coveringNormal);
        if (TER_NO_GROUND == fSupportingTerrainHeight && TER_NO_GROUND == fCoveringTerrainHeight) {
            return 0;
        }
        if (TER_NO_GROUND == fSupportingTerrainHeight) {
            fHeight = fCoveringTerrainHeight;
            pSurface = pCoveringSurfaceInfo;
        } else if (TER_NO_GROUND == fCoveringTerrainHeight) {
            fHeight = fSupportingTerrainHeight;
            pSurface = pSupportingSurfaceInfo;
        } else {
            if (fabsf(fSupportingTerrainHeight - gPlayers[index].Pos[1]) <
                fabsf(fCoveringTerrainHeight - gPlayers[index].Pos[1])) {
                fHeight = fSupportingTerrainHeight;
                pSurface = pSupportingSurfaceInfo;
            } else {
                fHeight = fCoveringTerrainHeight;
                pSurface = pCoveringSurfaceInfo;
            }
        }
        LLMath_Subtract3(endOfAnimPos, gPlayers[index].Pos, startToEnd);
        startToEnd[1] = 0.0f;
        startToEndLength = Math_Sqrt(LLMath_LengthSquared3(startToEnd));
        startToEndHeight = gPlayers[index].Pos[1] - fHeight;
        if (0.0f != startToEndLength) {
            slope = startToEndHeight / startToEndLength;
        } else {
            slope = 0.0f;
        }
        if (!Ter_PointInOOBNetwork(endOfAnimPos) ||
            (pSurface != NULL && !(pSurface->flags & MATERIAL_BALL_CAN_LIE)) ||
            pSurface->lieID == SURFCLASS_WATER_e || pSurface->lieID == SURFCLASS_WATER_OOB_e ||
            (fabsf(slope) > 0.1f && startToEndHeight > 0.2f)) {
            return 0;
        }
    }
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) {
        if (gPlayers[index].ball.lie == LIE_INCUP_e
            || gPlayers[index].ball.initialSurfaceID == SURFACE_GREEN || type == POSTSHOTANIM_BEST
            || type == POSTSHOTANIM_VERY_GOOD) {
            return 1;
        }
        return 0;
    }
    if (gPlayers[index].tapInCheat) {
        return type == POSTSHOTANIM_BEST;
    }
    if (GameEffects_IsGameBreakerOn()) {
        return 1;
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[index].pCharacterAnim) == CHARANIM_REACTION
        || CharacterState_GetTargetSKAState(gPlayers[index].pCharacterAnim) == CHARANIM_REACTION) {
        return 1;
    }
    if (gPlayers[index].replayFlags & REPLAYFLAG_REPLAYING) {
        return gPlayers[index].pCharacterAnim->pReactionClip != NULL;
    }
    if (gPlayers[index].type == SHOT_TYPE_PUTT_e) {
        switch (type) {
        case POSTSHOTANIM_GOOD: return Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 80;
        case POSTSHOTANIM_VERY_GOOD: return Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 100;
        case POSTSHOTANIM_BEST: return 1;
        case POSTSHOTANIM_BAD: return Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 70;
        case POSTSHOTANIM_VERY_BAD: return Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 90;
        default: return Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 50;
        }
    } else {
        switch (Emotion_GetPredictedEmotionAnimationType(index)) {
        case POSTSHOTANIM_GOOD: return Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 35;
        case POSTSHOTANIM_VERY_GOOD: return Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 100;
        case POSTSHOTANIM_BEST: return 1;
        case POSTSHOTANIM_BAD: return Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 70;
        case POSTSHOTANIM_VERY_BAD: return Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 90;
        default: return Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 50;
        }
    }
}

// Whether the post-shot camera cuts to the crowd flyby: the crowd's cheer has at least 5 seconds to go
// and was for at least half of the crowd.
u8 GM_ShowPostShotCrowdFlyby(void) {
    if (Ter_fCurrentCrowdCheerLength() >= 5.0f && Ter_fCurrentCrowdCheerIntensity() >= 0.5f) {
        return 1;
    }
    return 0;
}

// Starts the hole's flyover: the mode's first player (pfnGetHonors, nobody left out) is pushed
// into the flyover state (GS_INITIAL_FLY_BY) and becomes the active player of their view.
void GM_FlyByMode_Init(void) {
    int n = gpGame->pfnGetHonors(PLAYER_NONE);
    GOLFERSTATE_Push(GS_INITIAL_FLY_BY, n);
    ViewController_SetActivePlayerNumber(gPlayers[n].viewControllerID[0], n);
}

// Every frame of a round (game type 6): the mode's pfnUpdate; then queued UI messages are shown
// when one is waiting or the pause menu is open with flag GUI_IsEndGameUiShowing set, else, when
// the mode says so (bAutoSetupNextGolfer) and no scorecard is up, the next golfer is set up once
// everyone waits (GM_SetupGolfer_IfAllWaiting). The frame count is kept in nLastUpdateFrame.
void GM_Update(void) {
    if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
        gpGame->pfnUpdate();
        if ((GUI_IsEndGameUiShowing() && GUI_IsPauseMenuOpen()) || GUI_GetUIMessageQued()) {
            GUI_CheckMessageQue();
        } else if (gpGame->bAutoSetupNextGolfer && !GUI_ScoreCardUp()) {
            GM_SetupGolfer_IfAllWaiting();
        }
        gpGame->nLastUpdateFrame = gSession.nFrameCount;
    }
}

// Restarts the current hole, when the mode allows it (bAllowHoleRestart): all five players' records
// of the hole cleared, the balls to the tee, the mode's pfnRestartHole, the flyover again when the
// mode has one (bDoFlyBy), the frame count in nLastUpdateFrame, the HUD re-initialised, effects and
// cameras reset, each golfer's animation and green morph reset, and message helper a pending
// GAMEMSG_PENDING_HOLE_RESTARTED.
void GM_RestartHole(void) {
    int i;
    if (gpGame->bAllowHoleRestart) {
        for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
            GM_ClearPlayerHoleData(i, gpGame->nCurHole);
        }
        GM_InitBallsToTee();
        gpGame->pfnRestartHole();
        if (gpGame->bDoFlyBy) {
            GM_FlyByMode_Init();
        }
        gpGame->nLastUpdateFrame = gSession.nFrameCount;
        GUI_HideAllToggleUI();
        GUI_Init();
        GameEffects_ResetGameEffectSettings();
        GolfCamera_RestartHole();
        for (i = 0; i < gSession.nNumPlayers; i++) {
            CharacterState_ResetSKAState(PLAYER(i)->pCharacterAnim);
            CharacterState_ResetMorphState(PLAYER(i)->pCharacterAnim, 1);
        }
        GameMsg_SetPending(GAMEMSG_PENDING_HOLE_RESTARTED);
    }
}

// The player's ball's distance from the pin (GameAnalysis_GetCurrentDistanceToPin's).
f32 GM_GetGolferDistanceToPin(int nPlayer) {
    return GameAnalysis_GetCurrentDistanceToPin(nPlayer);
}

// A ball that must be dropped (hitWaterThisShot), or one in bounds (Ter_PointInOOBNetwork) after a
// shot with no penalty, is dropped at a legal point nearby when there is one. Otherwise (out of
// bounds, or after a penalty) it goes back where it was before the shot (PreShotBallPos) and, when
// TeePosn matches Pos in x and z, is set up there again (Physics_InitBall).
void GM_ReplaceOOBBall(int nPlayer) {
    f32   v[4];
    f32*  pPre;
    PhysicsBall_t* pBall;
    if ((gPlayers[nPlayer].hitWaterThisShot ||
         (Ter_PointInOOBNetwork(gPlayers[nPlayer].ball.location) && !gPlayers[nPlayer].lastShotOB)) &&
        Ter_SearchForDropLocation(nPlayer, 1, 1, v)) {
        Physics_DropBall(&gPlayers[nPlayer].ball, v);
        return;
    }
    pBall = &gPlayers[nPlayer].ball;
    pPre  = gPlayers[nPlayer].PreShotBallPos;
    Physics_DropBall(pBall, pPre);
    if (gPlayers[nPlayer].TeePosn[0] == gPlayers[nPlayer].Pos[0] &&
        gPlayers[nPlayer].TeePosn[2] == gPlayers[nPlayer].Pos[2]) {
        Physics_InitBall(pBall, pPre, nPlayer);
    }
}

// A ball in a lateral water hazard (GameMode8 calls it when the penalty was water, surface class
// 7): dropped at a legal point nearby when there is one, otherwise put back where it was before the
// shot and, when TeePosn matches Pos in x and z, set up there again. GM_ReplaceOOBBall without its
// in-bounds test.
void GM_ReplaceLateralHazardBall(int nPlayer) {
    f32   v[4];
    f32*  pPre;
    PhysicsBall_t* pBall;
    if (Ter_SearchForDropLocation(nPlayer, 1, 1, v)) {
        Physics_DropBall(&gPlayers[nPlayer].ball, v);
        return;
    }
    pBall = &gPlayers[nPlayer].ball;
    pPre  = gPlayers[nPlayer].PreShotBallPos;
    Physics_DropBall(pBall, pPre);
    if (gPlayers[nPlayer].TeePosn[0] == gPlayers[nPlayer].Pos[0] &&
        gPlayers[nPlayer].TeePosn[2] == gPlayers[nPlayer].Pos[2]) {
        Physics_InitBall(pBall, pPre, nPlayer);
    }
}

// The player concedes the hole: HUD off, lie holed, HOLE_NOT_FINISHED strokes and putts, the ball stopped.
// Outside mode 18, when that leaves exactly one golfer on the hole, every other player is marked
// holed too (the last one finishes without putting out). Then the message helpers, the post-shot
// display request and the Conceded state.
void GM_GolferConcede_Hole(int nPlayer) {
    Player* p;
    int     i;
    int     nPlayers;
    int     n;
    GUI_ToggleUI(nPlayer, 0);
    p = &gPlayers[nPlayer];
    gPlayers[nPlayer].ball.lie = LIE_INCUP_e;
    gPlayers[nPlayer].strokes[gpGame->nCurHole] = HOLE_NOT_FINISHED;
    p->putts[gpGame->nCurHole] = HOLE_NOT_FINISHED;
    gPlayers[nPlayer].ball.state = 0;
    if (GM_GetModeType() != GM_Stableford_mode) {
        nPlayers = gNumPlayersSetUp;
        n = 0;
        for (i = 0; i < nPlayers; i++) {
            if (PLAYER(i)->ball.lie != LIE_INCUP_e) {
                n++;
            }
        }
        if (n == 1) {
            for (i = 0; i < nPlayers; i++) {
                if (i != nPlayer) {
                    PLAYER(i)->ball.lie = LIE_INCUP_e;
                    PLAYER(i)->ball.state = PHYSICS_BALLSTATE_BallDead_e;
                }
            }
        }
    }
    GameMsg_SetPending(GAMEMSG_PENDING_CONCEDED);
    GameMsg_SetPendingValue(nPlayer);
    GUI_FlagPostShotRequest();
    GOLFERSTATE_Switch(GS_CONCEDED, nPlayer);
}

// The player walks to the ball: its position (Pos) becomes the ball's, the pre-shot position
// (PreShotBallPos) is saved, and the height comes from the ground there: the upper surface unless there
// is none or it is more than 0.25 above the ball, then the lower one, and when neither exists the
// height is kept.
void GM_MovePlayerToBall(int nPlayer) {
    f32         fLow;
    f32         fHigh;
    TGD_TerrainInfo* pCourse;
    f32         f;
    vec4flt_Copy3(gPlayers[nPlayer].ball.location, gPlayers[nPlayer].Pos);
    LLMath_CopyVec(gPlayers[nPlayer].ball.location, gPlayers[nPlayer].PreShotBallPos);
    pCourse = Ter_GetTGD();
    if (pCourse) {
        Ter_GetEnclosingGroundHeight(pCourse, gPlayers[nPlayer].Pos, &fLow, &fHigh);
        f = fHigh;
        if (-65536.125f == f || f > 0.25f + gPlayers[nPlayer].Pos[1]) {
            f = fLow;
            if (-65536.125f == fLow) {
                f = gPlayers[nPlayer].Pos[1];
            }
        }
        gPlayers[nPlayer].Pos[1] = f;
    }
}

// A human's buttons while setting up a shot. Outside the green morph: the club and shot-type buttons
// fire their events and show the HUD (in modes 22 and 26 they end the check); then the zoom camera,
// the elevator camera (modes without bTargetCycling) or, with bTargetCycling, INPUT_ALT_SWING_CAM
// as the re-plan button when the mode allows it (pfnPickTarget: a fresh default target and shot),
// the next alternate swing camera, or the mid-hole flyover (unless cameras are skipped). The aim buttons held
// fire their events; any of that, or the target's momentum moving, updates the golfer's emotion.
void GM_CheckForShotChanges(int nPlayer) {
    u8 bChanged = 0;
    if (PLR_IsAIPlayer(nPlayer)) {
        return;
    }
    if ((s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_GREEN_MORPH) {
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_NEXT_CLUB, 0)) {
            if (GM_GetModeType() == GM_LongDriveRace_mode || GM_GetModeType() == GM_LongDrive_mode) return;
            EVENT_Trigger(nPlayer, kEventID_NextClub, 0, -1);
            GUI_ToggleUI(nPlayer, 1);
            bChanged = 1;
        } else if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_PREV_CLUB, 0)) {
            if (GM_GetModeType() == GM_LongDriveRace_mode || GM_GetModeType() == GM_LongDrive_mode) return;
            EVENT_Trigger(nPlayer, kEventID_PrevClub, 0, -1);
            GUI_ToggleUI(nPlayer, 1);
            bChanged = 1;
        } else if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_SHOT_TYPE, 0)) {
            if (GM_GetModeType() == GM_LongDriveRace_mode || GM_GetModeType() == GM_LongDrive_mode) return;
            EVENT_Trigger(nPlayer, kEventID_NextShotType, 0, -1);
            GUI_ToggleUI(nPlayer, 1);
            bChanged = 1;
        }
        if (GM_bIsZoomButtonPressed(nPlayer)) {
            GOLFERSTATE_Push(GS_ZOOM, nPlayer);
        } else if (!gpGame->bTargetCycling && GM_bIsElevatorCamButtonPressed(nPlayer)) {
            GOLFERSTATE_Push(GS_ELEVATOR, nPlayer);
        } else if (gpGame->bTargetCycling
                   && (Input_ReadControlPad(gPlayers[nPlayer].Controller)
                       & Input_uiMap(INPUT_ALT_SWING_CAM, 0))) {
            if (gpGame->pfnPickTarget(nPlayer)) {
                AI_DefaultTarget(nPlayer);
                AIBrain_SetupShot(nPlayer, 1);
                BreakLine_Reset(gPlayers[nPlayer].viewControllerID[0]);
                GR_ResetGreenGrid(gPlayers[nPlayer].viewControllerID[0]);
                Character_AlignShotWithTarget(nPlayer, 1, 1);
                CharacterState_ResetSKAState(gPlayers[nPlayer].pCharacterAnim);
                CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_ADDRESS);
                TARGET_SetupTarget(nPlayer);
                GUI_UpdateShotUIData();
                GUI_ToggleUI(nPlayer, 1);
            }
        } else if (!gpGame->bTargetCycling && GM_bIsAltSwingButtonPressed(nPlayer)) {
            GolfCamera_vSwitchToNextAlternateSwingCamera(
                    ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]), nPlayer);
        } else if (GM_bIsMidholeFlybyButtonPressed(nPlayer)) {
            if (gSession.options.bSkipCameras) return;
            if (OnlineGolf_bIsOnlineGame()) return;
            GOLFERSTATE_Push(GS_MID_HOLE_FLY_BY, nPlayer);
        }
    }
    if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_LEFT, 1)) {
        EVENT_Trigger(nPlayer, kEventID_RotateLeft, 0, -1);
        bChanged = 1;
    } else if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_RIGHT, 1)) {
        EVENT_Trigger(nPlayer, kEventID_RotateRight, 0, -1);
        bChanged = 1;
    }
    if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_FORWARD, 1)) {
        EVENT_Trigger(nPlayer, kEventID_MoveTargetForward, 0, -1);
        bChanged = 1;
    } else if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_BACK, 1)) {
        EVENT_Trigger(nPlayer, kEventID_MoveTargetBack, 0, -1);
        bChanged = 1;
    }
    if (TARGET_UpdateMomentums(nPlayer)) {
        bChanged = 1;
    }
    if (bChanged) {
        Emotion_UpdatePlayerEmotion(nPlayer);
    }
}

// Every frame after a holed ball (and a conceded one) until the turn ends. After a tap-in the turn
// ends once the view has faded out (colour fade held, state 4). While a UI message is queued
// nothing else happens. With no post-shot display holding the player: faded out ends the turn; not
// fading starts a fade to half black. While one holds, a human (PLR_IsHumanPlayer) on one screen
// may take a mulligan (INPUT_MULLIGAN; not in a replay or after a tap-in) or watch the replay
// (INPUT_REPLAY, when one was recorded, the mode allows it, the hole was not conceded and the UI flag
// GUI_IsAwardUIAnimating reads is clear), and any button moves the display on (in split screen too);
// for a CPU, any button on any pad does.
void GM_DoPostShotInHoleUI(int nPlayer) {
    CameraController_t* pView = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    f32   vOffset[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    if ((gPlayers[nPlayer].replayFlags & REPLAYFLAG_TAP_IN) && CameraController_IsFadeOutDone(pView)) {
        GM_EndOfGolferTurn(nPlayer);
        GUI_HidePostShotUI(nPlayer);
        return;
    }
    if (GUI_CheckMessageQue()) {
        return;
    }
    if (!GUI_IsPostShotUIAnimating(nPlayer)) {
        if (CameraController_IsFadeOutDone(pView)) {
            GM_EndOfGolferTurn(nPlayer);
            return;
        }
        if (CameraController_IsFadeOn(pView)) {
            return;
        }
        fn_80062B78(nPlayer);
        fn_80062B74(nPlayer);
        fn_80062B70();
        CameraController_FadeOut(pView, gpCamTuning->fFadeTime, vOffset);
        return;
    }
    if (PLR_IsHumanPlayer(nPlayer) && gSession.nSplitScreen == 0) {
        if (gSession.bReplay == 0
            && (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_MULLIGAN, 0)) &&
            !(gPlayers[nPlayer].replayFlags & REPLAYFLAG_TAP_IN)) {
            if (GM_PlayerTakeMulligan(nPlayer)) {
                GUI_HidePostShotUI(nPlayer);
            }
            return;
        }
        if (gReplayData.bShotSaved
            && (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_REPLAY, 0)) &&
            gpGame->bAllowReplays && (s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_CONCEDED
                    && !GUI_IsAwardUIAnimating() &&
            !(gPlayers[nPlayer].pCharacterAnim->uCharFlags & CHARACTER_NOT_DRAWN)) {
            GUI_HidePostShotUI(nPlayer);
            REPLAY_Play(nPlayer);
            GOLFERSTATE_Switch(GS_REPLAY_SWING, nPlayer);
            return;
        }
        if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ANY, 0))
            && !OnlineGolf_bIsOnlineGame()) {
            GUI_AdvancePostShotUI(nPlayer);
        }
    } else if (PLR_IsHumanPlayer(nPlayer)) {
        if (!OnlineGolf_bIsOnlineGame()
            && (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ANY, 0))) {
            GUI_AdvancePostShotUI(nPlayer);
        }
    } else if (PLR_IsAIPlayer(nPlayer) && !OnlineGolf_bIsOnlineGame()
               && Input_AnyPadPressed(Input_uiMap(INPUT_ANY, 0))) {
        GUI_AdvancePostShotUI(nPlayer);
    }
}

// Whether the golfer takes the ball out of the cup with the special animation. Never in the demo of
// Pebble Beach's 18th (SESSION_DEMO_STAGED), when GM_IsValidPostShotGameType says no, or for a
// ball picked up at the stroke limit (shotLimitExceeded). For POSTSHOTANIM_BEST the mode is asked first
// (pfnIsPuttForWin, with the stroke taken back); when it says no, only a solved tap-in (tapInCheat)
// goes on (yes, after Emotion_SetAnimationType records the shot again). Then yes with tapInCheat;
// no while animation 9 plays, beyond 5 (distanceToPin) or when the ball did not start on the green;
// a replay does what the shot did the first time (REPLAYFLAG_REMOVE_BALL); otherwise one time in 10
// two or more under par, else one in 4.
int GM_ChooseRemoveBallState(int nPlayer) {
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) {
        return 0;
    }
    if (!GM_IsValidPostShotGameType()) {
        return 0;
    }
    if (gPlayers[nPlayer].shotLimitExceeded) {
        return 0;
    }
    if (Emotion_GetPredictedEmotionAnimationType(nPlayer) == POSTSHOTANIM_BEST) {
        gPlayers[nPlayer].strokes[gpGame->nCurHole]--;
        if (!gpGame->pfnIsPuttForWin(nPlayer)) {
            gPlayers[nPlayer].strokes[gpGame->nCurHole]++;
            if (gPlayers[nPlayer].tapInCheat) {
                Emotion_SetAnimationType(nPlayer, POSTSHOTANIM_VERY_GOOD);
                return 1;
            }
            return 0;
        }
        gPlayers[nPlayer].strokes[gpGame->nCurHole]++;
    }
    if (gPlayers[nPlayer].tapInCheat) {
        return 1;
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_REACTION) {
        return 0;
    }
    if (gPlayers[nPlayer].distanceToPin > 5.0f) {
        return 0;
    }
    if (gPlayers[nPlayer].ball.initialSurfaceID < 0 ||
        gPlayers[nPlayer].ball.initialSurfaceID >= NUM_SURFACE_TYPES ||
        gSurfaceTypes[gPlayers[nPlayer].ball.initialSurfaceID].lieID != SURFCLASS_GREEN_e) {
        return 0;
    }
    if (gPlayers[nPlayer].replayFlags & REPLAYFLAG_REPLAYING) {
        return (gPlayers[nPlayer].replayFlags & REPLAYFLAG_REMOVE_BALL) != 0;
    }
    if (GM_GetCurrentHolePar() - gPlayers[nPlayer].strokes[gpGame->nCurHole] > 1) {
        if (Misc_RandFunc(RANDOM_PRESENTATION) % 10 == 0) {
            return 1;
        }
    } else if (!(Misc_RandFunc(RANDOM_PRESENTATION) & 3)) {
        return 1;
    }
    return 0;
}

// Each frame of a shot: the ball's physics steps for this frame (GameEffects_BallUpdatesThisFrame;
// none when the mode has post-shot animations and the ball is behind the camera), then on one
// screen the look-ahead copy (estimatedBall) runs on within a budget of 0.83 ms minus what the real
// ball took, until it comes to rest (kEventID_BallPredictionDone and its outcome recorded). Then, when
// SitDev_PredictedEmotionAvailable allows and the mode has post-shot reactions: a replay of a shot
// the golfer reacted to early (REPLAYFLAG_EARLY_REACTION) starts animation 9 once the ball is nearer the
// pin than it was then (timedReactionDist); otherwise, for the two early reactions, once per shot when
// the ball is 2 to 5.5 from the pin and near the closest it got, a look-ahead holed at par or better
// starts it half the time and a look-ahead miss that came within 0.2 always does.
void GM_SimulateBallMovement(int nPlayer) {
    int nSteps = 0;
    u64 t0;
    int nUpdates;
    int i;
    f32 fBudget;
    f32 fMs;
    u8  bReact;
    u8  bOn;
    f32 fDist;
    int nResult;

    t0 = TI_sReadCounter(TI_COUNTER_REALTIME);
    nUpdates = GameEffects_BallUpdatesThisFrame(nPlayer);
    if (gpGame->nPostShotAnimationsMode != GM_ANIMS_OFF
        && GolfCamera_IsBallFlightPaused(
                ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                         nPlayer)) {
        nUpdates = 0;
    }
    for (i = 0; i < nUpdates; i++) {
        Physics_Simulate(&gPlayers[nPlayer].ball, BALL_STEP_SIMU_TICKS);
    }
    fMs = 1000.0f * TI_fConvertTimeDifToSeconds(TI_sReadCounter(TI_COUNTER_REALTIME), t0);
    fBudget = 0.83f - fMs;
    if (OnlineGolf_bIsOnlineGame()) {
        fBudget = 0.83f;
    }
    if (gSession.nSplitScreen == 0 && gSession.fFrameTime > 0.0f) {
        Physics_SetSimulating(1);
        Physics_SetSimFullCup(1);
        while (gPlayers[nPlayer].estimatedBall.state != PHYSICS_BALLSTATE_BallWaiting_e
            && gPlayers[nPlayer].estimatedBall.state != PHYSICS_BALLSTATE_BallOutOfBounds_e
            && gPlayers[nPlayer].estimatedBall.state != PHYSICS_BALLSTATE_BallDead_e && fBudget > 0.1f) {
            t0 = TI_sReadCounter(TI_COUNTER_REALTIME);
            Physics_Simulate(&gPlayers[nPlayer].estimatedBall, BALL_STEP_SIMU_TICKS);
            fMs = 1000.0f * TI_fConvertTimeDifToSeconds(TI_sReadCounter(TI_COUNTER_REALTIME), t0);
            nSteps++;
            fBudget -= fMs;
            if (OnlineGolf_bIsOnlineGame()) {
                if (nSteps < 2) {
                    fBudget = 0.83f;
                } else {
                    fBudget = 0.0f;
                }
            }
            if (gPlayers[nPlayer].estimatedBall.state == PHYSICS_BALLSTATE_BallWaiting_e
                || gPlayers[nPlayer].estimatedBall.state == PHYSICS_BALLSTATE_BallOutOfBounds_e
                || gPlayers[nPlayer].estimatedBall.state == PHYSICS_BALLSTATE_BallDead_e) {
                if (!(gPlayers[nPlayer].replayFlags & REPLAYFLAG_TAP_IN)) {
                    EVENT_Trigger(nPlayer, kEventID_BallPredictionDone, 0, -1);
                    Emotion_PostShotUpdate(nPlayer, 1);
                }
                break;
            }
        }
        Physics_SetSimFullCup(0);
        Physics_SetSimulating(0);
        if (SitDev_PredictedEmotionAvailable(nPlayer)) {
            nResult = Emotion_GetPredictedEmotionAnimationType(nPlayer);
            bReact  = nResult == POSTSHOTANIM_EARLY_GOOD || nResult == POSTSHOTANIM_EARLY_BAD;
            bOn     = GM_IsValidPostShotGameType();
            fDist   = GameAnalysis_GetCurrentDistanceToPin(nPlayer);
            if (bOn) {
                if (gPlayers[nPlayer].replayFlags & REPLAYFLAG_REPLAYING) {
                    if ((gPlayers[nPlayer].replayFlags & REPLAYFLAG_EARLY_REACTION) &&
                        fDist < gPlayers[nPlayer].timedReactionDist) {
                        CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_REACTION);
                    }
                } else if (bReact) {
                    if (!gPlayers[nPlayer].tapInFound && fDist < 5.5f && fDist > 2.0f &&
                        fDist - gPlayers[nPlayer].ball.closestToCupThisShot < 0.3f) {
                        if (gPlayers[nPlayer].estimatedBall.lie == LIE_INCUP_e &&
                            GameAnalysis_IsPuttFor(nPlayer) <= 0) {
                            if (Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 50) {
                                gPlayers[nPlayer].replayFlags |= REPLAYFLAG_EARLY_REACTION;
                                gPlayers[nPlayer].timedReactionDist = fDist;
                                CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim,
                                                           CHARANIM_REACTION);
                            }
                        } else if (gPlayers[nPlayer].estimatedBall.lie != LIE_INCUP_e &&
                                   gPlayers[nPlayer].estimatedBall.closestToCupThisShot < 0.2f) {
                            gPlayers[nPlayer].replayFlags |= REPLAYFLAG_EARLY_REACTION;
                            gPlayers[nPlayer].timedReactionDist = fDist;
                            CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_REACTION);
                        }
                        gPlayers[nPlayer].tapInFound = 1;
                    }
                }
            }
        }
    }
}

// Every frame of a round (gomainloop): when the mode's pfnCheckControllerPulled allows it (by
// default always; speed golf only late in the countdown or while player 0's view is not fading) and
// player 0's view is not fading, calls GUI_DetectControllerPull, which is empty: a pulled controller is
// never noticed.
void GM_CheckControllerPulled(void) {
    if (gpGame->pfnCheckControllerPulled()) {
        if (!CameraController_IsFadeOn(ViewController_GetCameraControl(gPlayers[0].viewControllerID[0]))) {
            GUI_DetectControllerPull();
        }
    }
}

// Loads a saved custom round into the round's hole list: the hole and course of each of the 18
// holes from save profile nSaveSlot, custom round nCustomRound.
void GM_SetupCustomHoleSelection(void) {
    int       i;
    SaveProfile* pSave;
    for (i = 0; i < 18; i++) {
        pSave = gpSaveData;
        gpGame->nHoleNum[i] = pSave[gpGame->nSaveSlot].aSavedRound[gpGame->nCustomRound].nHoleNum[i];
        gpGame->nHoleCourse[i] = gpSaveData[gpGame->nSaveSlot].aSavedRound[gpGame->nCustomRound].nCourse[i];
    }
}

// Whether INPUT_ZOOM_CAM was tapped: released after 2 to 5 frames of holding (the count is kept by
// GM_bIsZoomButtonPressed), which asks for the mid-hole flyover; only when the mode has one
// (bDoMidholeFlyBy). A tap resets the count.
static u8 GM_bIsMidholeFlybyButtonPressed(int nPlayer) {
    if (!gpGame->bDoMidholeFlyBy) {
        return 0;
    }
    if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ZOOM_CAM, 0)) ||
        (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ZOOM_CAM, 1))) {
        return 0;
    }
    if (gpGame->nFlybyButtonCounter[nPlayer] <= 1) {
        gpGame->nFlybyButtonCounter[nPlayer] = 0;
        return 0;
    }
    if (gpGame->nFlybyButtonCounter[nPlayer] < 6) {
        gpGame->nFlybyButtonCounter[nPlayer] = 0;
        return 1;
    }
    return 0;
}

// Whether INPUT_ZOOM_CAM has been held for the zoom camera: a press starts the player's count
// (nFlybyButtonCounter), each frame it stays held adds the frames that passed (FRAME_RATE a second,
// rounded), and at 6 the count resets and the answer is yes.
static u8 GM_bIsZoomButtonPressed(int nPlayer) {
    if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ZOOM_CAM, 0))
        && gpGame->nFlybyButtonCounter[nPlayer] == 0) {
        gpGame->nFlybyButtonCounter[nPlayer]++;
    } else if (gpGame->nFlybyButtonCounter[nPlayer] > 0) {
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ZOOM_CAM, 1)) {
            gpGame->nFlybyButtonCounter[nPlayer] += (int)(FRAME_RATE * gSession.fFrameTime + 0.5f);
            if (gpGame->nFlybyButtonCounter[nPlayer] >= 6) {
                gpGame->nFlybyButtonCounter[nPlayer] = 0;
                return 1;
            }
            return 0;
        }
        return 0;
    }
    return 0;
}

// Whether INPUT_ALT_SWING_CAM was tapped: released after 2 to 19 frames of holding (the count
// nAltCameraCounter is kept by GM_bIsElevatorCamButtonPressed), which switches to the next
// alternate swing camera. A tap resets the count.
static u8 GM_bIsAltSwingButtonPressed(int nPlayer) {
    if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ALT_SWING_CAM, 0)) ||
        (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ALT_SWING_CAM, 1))) {
        return 0;
    }
    if (gpGame->nAltCameraCounter[nPlayer] <= 1) {
        gpGame->nAltCameraCounter[nPlayer] = 0;
        return 0;
    }
    if (gpGame->nAltCameraCounter[nPlayer] < 20) {
        gpGame->nAltCameraCounter[nPlayer] = 0;
        return 1;
    }
    return 0;
}

// Whether INPUT_ALT_SWING_CAM has been held for the elevator camera: counted as in GM_bIsZoomButtonPressed
// (in nAltCameraCounter), yes at 20 frames.
static u8 GM_bIsElevatorCamButtonPressed(int nPlayer) {
    if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ALT_SWING_CAM, 0))
        && gpGame->nAltCameraCounter[nPlayer] == 0) {
        gpGame->nAltCameraCounter[nPlayer]++;
    } else if (gpGame->nAltCameraCounter[nPlayer] > 0) {
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ALT_SWING_CAM, 1)) {
            gpGame->nAltCameraCounter[nPlayer] += (int)(FRAME_RATE * gSession.fFrameTime + 0.5f);
            if (gpGame->nAltCameraCounter[nPlayer] >= 20) {
                gpGame->nAltCameraCounter[nPlayer] = 0;
                return 1;
            }
            return 0;
        }
        return 0;
    }
    return 0;
}

// GM_vGetAllTimeRecordsHeld's test that a place's value reaches a record (it compares three times).
#define RECORD_AT_LEAST(a, b) ((a) >= (b) && (a) >= (b) && (a) >= (b))

// How many all-time records the profile's golfer holds, matched by name: in the first table
// (gSession.aAllTimeRecords, 8 records of 5 places) a place with the record's own value; in the
// other two (aSkillZoneRecords, 3 blocks of 3 records; aLongDriveRecords, 5 blocks of 2 records; 5
// places each) a place whose value is at least the record of any of the first three blocks. Each
// record counts once. GM_GetBonusProgress gives half a point for each.
int GM_vGetAllTimeRecordsHeld(SaveProfile* pProfile) {
    int n = 0;
    int j, i, k, b;
    for (i = 0; i < RECORD_NUM_COURSE_KINDS; i++) {
        for (j = 0; j < RECORD_NUM_PLACES; j++) {
            if (strcmp(gSession.aAllTimeRecords[i][j].szName, pProfile->szName) == 0 &&
                gSession.aAllTimeRecords[i][j].nValue == gSession.aAllTimeRecords[i][0].nValue) {
                n++;
                break;
            }
        }
    }
    for (i = 0; i < RECORD_NUM_SKILLZONE_TYPES; i++) {
        for (k = 0; k < RECORD_NUM_SKILLZONE_HOLES; k++) {
            for (j = 0; j < RECORD_NUM_PLACES; j++) {
                if (strcmp(gSession.aSkillZoneRecords[k][i][j].szName, pProfile->szName) == 0) {
                    for (b = 0; b < RECORD_NUM_SKILLZONE_HOLES; b++) {
                        if (RECORD_AT_LEAST(gSession.aSkillZoneRecords[k][i][j].nValue,
                                            gSession.aSkillZoneRecords[b][i][0].nValue)) {
                            n++;
                            // fake match: a goto that leaves all three loops
                            goto nextB;
                        }
                    }
                }
            }
        }
    nextB:;
    }
    for (i = 0; i < RECORD_NUM_LONG_DRIVE_TYPES; i++) {
        for (k = 0; k < RECORD_NUM_LONG_DRIVE_HOLES; k++) {
            for (j = 0; j < RECORD_NUM_PLACES; j++) {
                if (strcmp(gSession.aLongDriveRecords[k][i][j].szName, pProfile->szName) == 0) {
                    for (b = 0; b < RECORD_NUM_SKILLZONE_HOLES; b++) {
                        if (RECORD_AT_LEAST(gSession.aLongDriveRecords[k][i][j].nValue,
                                            gSession.aLongDriveRecords[b][i][0].nValue)) {
                            n++;
                            // fake match: a goto that leaves all three loops
                            goto nextC;
                        }
                    }
                }
            }
        }
    nextC:;
    }
    return n;
}

// The profile's completion score: a point for each ladder event and each PGA TOUR tournament won; half
// a point for a TOUR card, for each challenge group with a medal, each of the first 23 awards, each of
// the 75 par-5 holes eagled (UserInfo_GetPar5EagleStat), and each golfer and course unlocked that a new
// profile lacks (gStartLockedGolfers, gStartLockedCourses); plus the bonus progress below.
f32 GM_GetGameProgress(SaveProfile* pProfile) {
    f32 f = 0.0f;
    int i;
    for (i = 0; i < LADDER_NUM_EVENTS; i++) {
        if (pProfile->aLadderAward[i].bWon) {
            f += 1.0f;
        }
    }
    if (pProfile->nTourCardLevel >= 1) {
        f += 0.5f;
    }
    for (i = 0; i < SAVE_NUM_CHALLENGE_GROUPS; i++) {
        if (pProfile->aMedal[i] != CHALLENGE_MEDAL_NONE) {
            f += 0.5f;
        }
    }
    for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
        if (pProfile->aTourWins[i].award.bWon) {
            f += 1.0f;
        }
    }
    for (i = 0; i < SAVE_NUM_GAME_AWARDS; i++) {
        if (pProfile->aAward[i].bWon == 1) {
            f += 0.5f;
        }
    }
    for (i = 0; i < SAVE_NUM_PAR5S; i++) {
        if (UserInfo_GetPar5EagleStat(pProfile, PAR5STAT_EAGLED, i)) {
            f += 0.5f;
        }
    }
    for (i = 0; i < NUM_START_LOCKED_GOLFERS; i++) {
        if (pProfile->aGolferUnlocked[gStartLockedGolfers[i]]) {
            f += 0.5f;
        }
    }
    for (i = 0; i < NUM_START_LOCKED_COURSES; i++) {
        if (pProfile->aCourseUnlocked[gStartLockedCourses[i]]) {
            f += 0.5f;
        }
    }
    return f + GM_GetBonusProgress(pProfile);
}

// The bonus part of the profile's completion score (GM_GetGameProgress adds it): a point for each
// real-time event won; half a point for each of awards 23..38 won, each of the 16 aTourAward awards
// won and each all-time record held.
f32 GM_GetBonusProgress(SaveProfile* pProfile) {
    f32 f = 0.0f;
    int i;
    for (i = 0; i < SAVE_NUM_RTE_AWARDS; i++) {
        if (pProfile->aRTEAward[i].bWon) {
            f += 1.0f;
        }
    }
    for (i = SAVE_NUM_GAME_AWARDS; i < SAVE_NUM_AWARDS; i++) {
        if (pProfile->aAward[i].bWon) {
            f += 0.5f;
        }
    }
    for (i = 0; i < TOURAWARD_ROOKIE_OF_YEAR; i++) {
        if (pProfile->aTourAward[i].bWon) {
            f += 0.5f;
        }
    }
    for (i = TOURAWARD_ROOKIE_OF_YEAR; i < NUM_TOUR_AWARDS; i++) {
        if (pProfile->aTourAward[i].bWon) {
            f += 0.5f;
        }
    }
    f += 0.5f * GM_vGetAllTimeRecordsHeld(pProfile);
    return f;
}

// Sets whether GM_Pick_PlayOffHole has to build the playoff hole list
// (gpGame->bNeedToBuildPlayoffHoleList): 1 at the start of a game, 0 once the list is built.
void GM_SetNeedToBuildPlayoffHoleList(u8 v) {
    gpGame->bNeedToBuildPlayoffHoleList = v;
}

// Always 0. When set, GM_EndOfGolferTurn treats the hole as finished and
// GM_EndOfGolferTurn_HoleFinished skips the last-hole payouts and ends the game, whatever the mode
// says.
static u8 GM_IsRoundForcedOver(int nPlayer) {
    return 0;
}

// Shows (1) or hides (0) the HUD's replay prompt: UI message 46 with the flag.
void GUI_ToggleReplay(int a) {
    GameMsg_SendInt(GAMEMSG_TOGGLE_REPLAY, (u8)a);
}

// Shows (1) or hides (0) the HUD's mulligan prompt: UI message 29 with the flag.
void GUI_ToggleMulligan(int a) {
    GameMsg_SendInt(GAMEMSG_TOGGLE_MULLIGAN, (u8)a);
}

static asm void LLMath_Subtract(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 0, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 0, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 0, 0
    blr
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
