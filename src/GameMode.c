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
#include "game/modes/pgatour.h"
#include "sitdev.h"

// How long the two camera buttons are held, in frames, before they do more than a tap does.
#define ZOOM_BUTTON_HOLD_FRAMES     6
#define ELEVATOR_BUTTON_HOLD_FRAMES 20

static void  LLMath_Subtract(const f32* src1, const f32* src2, f32* dest);
static void  LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static u8    GM_IsRoundForcedOver(int PlayerID);
static void  GM_EndOfGolferTurn_HoleFinished(int PlayerID);
static void  GM_EndOfGolferTurn_GameFinished(int PlayerID);
static void  GM_HoleFinished_GameNotFinished(int PlayerID);
static u8    GM_CheckForAIConcede(int PlayerID);

static void  GM_CheckBallForUIHints(int PlayerID);

static u8    GM_bIsZoomButtonPressed(int PlayerID);
static u8    GM_bIsElevatorCamButtonPressed(int PlayerID);
static u8    GM_bIsAltSwingButtonPressed(int PlayerID);
static u8    GM_bIsMidholeFlybyButtonPressed(int PlayerID);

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
    GameModeDriverPGATour_FreeStreamMemory_Empty();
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

// The hole is over. After the round's last hole, but not after a playoff hole, the game rules' prizes are
// paid and the round goes into each player's statistics.
static void GM_EndOfGolferTurn_HoleFinished(int PlayerID) {
    int i;
    EVENT_Trigger(PlayerID, kEventID_EndHole, 0, -1);
    gpGame->pfnEndHole();
    if (GM_CurrentlyOnLastHole() && !gpGame->bInPlayoff && !GM_IsRoundForcedOver(PlayerID)) {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            EarningsManager_CheckEndOfGameAwards(i, 0);
            GM_RecordIndividualRoundStats(i);
        }
    }
    if (gpGame->pfnGameFinished(0) || GM_IsRoundForcedOver(PlayerID)) {
        GM_EndOfGolferTurn_GameFinished(PlayerID);
        return;
    }
    GM_HoleFinished_GameNotFinished(PlayerID);
}

// The game is over: the mode settles who has won, and in most modes the game rules decided then are paid.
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
    if (gpGame->bPayGameBonus) {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            EarningsManager_CheckEndOfGameAwards(i, 1);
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
// 0 and says nothing, for GM_PlayerTookShot to pick the ball up. Speed golf for points or against the clock
// gets its 1 without a message.
u8 GM_CheckForBallOOB(int PlayerID) {
    PhysicsBall_t* pBall = &gPlayers[PlayerID].ball;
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
        gPlayers[PlayerID].ball.state = PHYSICS_BALLSTATE_BallDead_e;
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
    case RELATIVESCORE_ALBATROSS: GUI_StartPostShotUI(GUI_POST_SHOT_ALBATROSS, 0.0f, PlayerID); break;
    case RELATIVESCORE_EAGLE: GUI_StartPostShotUI(GUI_POST_SHOT_EAGLE, 0.0f, PlayerID); break;
    case RELATIVESCORE_BIRDIE: GUI_StartPostShotUI(GUI_POST_SHOT_BIRDIE, 0.0f, PlayerID); break;
    case RELATIVESCORE_PAR: GUI_StartPostShotUI(GUI_POST_SHOT_PAR, 0.0f, PlayerID); break;
    case RELATIVESCORE_BOGEY: GUI_StartPostShotUI(GUI_POST_SHOT_BOGEY, 0.0f, PlayerID); break;
    case RELATIVESCORE_DOUBLE_BOGEY: GUI_StartPostShotUI(GUI_POST_SHOT_DOUBLE_BOGEY, 0.0f, PlayerID); break;
    case RELATIVESCORE_TRIPLE_BOGEY: GUI_StartPostShotUI(GUI_POST_SHOT_TRIPLE_BOGEY, 0.0f, PlayerID); break;
    default: GUI_StartPostShotUI(GUI_POST_SHOT_OVER_PAR, diff, PlayerID); break;
    }
}

// Shows how far from where it was played the ball has ended up, measured over the ground. Not every mode
// shows it.
static void GM_ShowYardage(int PlayerID) {
    if (gpGame->bShowYardage) {
        Player* pPlayer = &gPlayers[PlayerID];
        f32     x;
        f32     y;
        x = pPlayer->ball.location[0] - pPlayer->Pos[0];
        y = pPlayer->ball.location[2] - pPlayer->Pos[2];
        GUI_StartPostShotUI(GUI_POST_SHOT_YARDAGE, Math_Sqrt(x * x + y * y), PlayerID);
    }
}

// Moves a ball that has come to rest close to an object, on or beside ground it can't be played from, or
// where the ground around it is too steep, to a place near by where it can be played, or back to where the
// shot was played from. The long-drive modes and the target games leave it where it is.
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
        EarningsManager_CheckShotAwards(PlayerID);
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
            EarningsManager_CheckEndOfHoleAwards(PlayerID);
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

// Whether the camera may turn to the crowd after the shot: its cheer has 5 seconds or more to go. The other
// test always passes then, as the whole crowd cheers.
u8 GM_ShowPostShotCrowdFlyby(void) {
    if (Ter_fCurrentCrowdCheerLength() >= 5.0f && Ter_fCurrentCrowdCheerIntensity() >= 0.5f) {
        return 1;
    }
    return 0;
}

// Starts the hole's opening flyover, in the view of the player who plays first.
void GM_FlyByMode_Init(void) {
    int honor = gpGame->pfnGetHonors(PLAYER_NONE);
    GOLFERSTATE_Push(GS_INITIAL_FLY_BY, honor);
    ViewController_SetActivePlayerNumber(gPlayers[honor].viewControllerID[0], honor);
}

// Every frame while a hole is played. The messages waiting to be shown come before the next golfer's turn,
// which starts by itself in most modes, once every golfer waits and no scorecard is up.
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

// Plays the current hole again from the tee, in the modes that allow it.
void GM_RestartHole(void) {
    PlayerNumber_t i;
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
            CharacterState_ResetSKAState(gPlayers[i].pCharacterAnim);
            CharacterState_ResetMorphState(gPlayers[i].pCharacterAnim, 1);
        }
        GameMsg_SetPending(GAMEMSG_PENDING_HOLE_RESTARTED);
    }
}

f32 GM_GetGolferDistanceToPin(int PlayerID) {
    return GameAnalysis_GetCurrentDistanceToPin(PlayerID);
}

// Puts a ball that cost a penalty back in play. If it touched water it is dropped near by; otherwise, or
// where there is no place for it, it goes back to where the shot was played from, on its tee if that was the
// tee. No caller brings a ball that lies in bounds and cost no penalty, so that test never passes.
void GM_ReplaceOOBBall(int PlayerID) {
    f32 dropPosition[4];
    if ((gPlayers[PlayerID].hitWaterThisShot ||
         (Ter_PointInOOBNetwork(gPlayers[PlayerID].ball.location) && !gPlayers[PlayerID].lastShotOB)) &&
        Ter_SearchForDropLocation(PlayerID, 1, 1, dropPosition)) {
        Physics_DropBall(&gPlayers[PlayerID].ball, dropPosition);
        return;
    }
    Physics_DropBall(&gPlayers[PlayerID].ball, gPlayers[PlayerID].PreShotBallPos);
    if (gPlayers[PlayerID].TeePosn[0] == gPlayers[PlayerID].Pos[0] &&
        gPlayers[PlayerID].TeePosn[2] == gPlayers[PlayerID].Pos[2]) {
        Physics_InitBall(&gPlayers[PlayerID].ball, gPlayers[PlayerID].PreShotBallPos, PlayerID);
    }
}

// Drops a ball that went into water near by or, where there is no place for it, puts it back where the shot
// was played from, on its tee if that was the tee.
void GM_ReplaceLateralHazardBall(int PlayerID) {
    f32 dropPosition[4];
    if (Ter_SearchForDropLocation(PlayerID, 1, 1, dropPosition)) {
        Physics_DropBall(&gPlayers[PlayerID].ball, dropPosition);
        return;
    }
    Physics_DropBall(&gPlayers[PlayerID].ball, gPlayers[PlayerID].PreShotBallPos);
    if (gPlayers[PlayerID].TeePosn[0] == gPlayers[PlayerID].Pos[0] &&
        gPlayers[PlayerID].TeePosn[2] == gPlayers[PlayerID].Pos[2]) {
        Physics_InitBall(&gPlayers[PlayerID].ball, gPlayers[PlayerID].PreShotBallPos, PlayerID);
    }
}

// The player gives the hole up. When that leaves one player on it, the last ball counts as holed too, except
// in Stableford.
void GM_GolferConcede_Hole(int PlayerID) {
    PlayerNumber_t i;
    int numStillPlaying;
    GUI_ToggleUI(PlayerID, 0);
    gPlayers[PlayerID].ball.lie = LIE_INCUP_e;
    gPlayers[PlayerID].strokes[gpGame->nCurHole] = HOLE_NOT_FINISHED;
    gPlayers[PlayerID].putts[gpGame->nCurHole] = HOLE_NOT_FINISHED;
    gPlayers[PlayerID].ball.state = PHYSICS_BALLSTATE_BallDead_e;
    if (GM_GetModeType() != GM_Stableford_mode) {
        numStillPlaying = 0;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (gPlayers[i].ball.lie != LIE_INCUP_e) {
                numStillPlaying++;
            }
        }
        if (numStillPlaying == 1) {
            for (i = 0; i < gNumPlayersSetUp; i++) {
                if (i != PlayerID) {
                    gPlayers[i].ball.lie = LIE_INCUP_e;
                    gPlayers[i].ball.state = PHYSICS_BALLSTATE_BallDead_e;
                }
            }
        }
    }
    GameMsg_SetPending(GAMEMSG_PENDING_CONCEDED);
    GameMsg_SetPendingValue(PlayerID);
    GUI_FlagPostShotRequest();
    GOLFERSTATE_Switch(GS_CONCEDED, PlayerID);
}

// Puts the golfer where the ball is, to play the next shot from there, and on the ground: the ground just
// above, unless that is more than 0.25 yards up, or else the ground below.
void GM_MovePlayerToBall(int PlayerID) {
    f32 fSupportingGroundHeight;
    f32 fCoveringGroundHeight;
    TGD_TerrainInfo* pTID;
    f32 h;
    vec4flt_Copy3(gPlayers[PlayerID].ball.location, gPlayers[PlayerID].Pos);
    LLMath_CopyVec(gPlayers[PlayerID].ball.location, gPlayers[PlayerID].PreShotBallPos);
    pTID = Ter_GetTGD();
    if (pTID) {
        Ter_GetEnclosingGroundHeight(pTID, gPlayers[PlayerID].Pos, &fSupportingGroundHeight,
                                     &fCoveringGroundHeight);
        h = fCoveringGroundHeight;
        if (TER_NO_GROUND == h || h > 0.25f + gPlayers[PlayerID].Pos[1]) {
            h = fSupportingGroundHeight;
            if (TER_NO_GROUND == fSupportingGroundHeight) {
                h = gPlayers[PlayerID].Pos[1];
            }
        }
        gPlayers[PlayerID].Pos[1] = h;
    }
}

// The buttons of a human player who is setting up a shot: the club, the kind of shot, the aim and the
// cameras. In the long-drive modes the club and the kind of shot can't be changed, and in the target games
// the swing camera's button picks the next target instead. The GS_GREEN_MORPH test always passes: nothing
// starts that state.
void GM_CheckForShotChanges(int PlayerID) {
    u8 changed = 0;
    if (PLR_IsAIPlayer(PlayerID)) {
        return;
    }
    if ((s8)GOLFERSTATE_GetCurrentState(PlayerID) != GS_GREEN_MORPH) {
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_NEXT_CLUB, 0)) {
            if (GM_GetModeType() == GM_LongDriveRace_mode || GM_GetModeType() == GM_LongDrive_mode) return;
            EVENT_Trigger(PlayerID, kEventID_NextClub, 0, -1);
            GUI_ToggleUI(PlayerID, 1);
            changed = 1;
        } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_PREV_CLUB, 0)) {
            if (GM_GetModeType() == GM_LongDriveRace_mode || GM_GetModeType() == GM_LongDrive_mode) return;
            EVENT_Trigger(PlayerID, kEventID_PrevClub, 0, -1);
            GUI_ToggleUI(PlayerID, 1);
            changed = 1;
        } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_SHOT_TYPE, 0)) {
            if (GM_GetModeType() == GM_LongDriveRace_mode || GM_GetModeType() == GM_LongDrive_mode) return;
            EVENT_Trigger(PlayerID, kEventID_NextShotType, 0, -1);
            GUI_ToggleUI(PlayerID, 1);
            changed = 1;
        }
        if (GM_bIsZoomButtonPressed(PlayerID)) {
            GOLFERSTATE_Push(GS_ZOOM, PlayerID);
        } else if (!gpGame->bTargetCycling && GM_bIsElevatorCamButtonPressed(PlayerID)) {
            GOLFERSTATE_Push(GS_ELEVATOR, PlayerID);
        } else if (gpGame->bTargetCycling
                   && (Input_ReadControlPad(gPlayers[PlayerID].Controller)
                       & Input_uiMap(INPUT_ALT_SWING_CAM, 0))) {
            if (gpGame->pfnPickTarget(PlayerID)) {
                AI_DefaultTarget(PlayerID);
                AIBrain_SetupShot(PlayerID, 1);
                BreakLine_Reset(gPlayers[PlayerID].viewControllerID[0]);
                GR_ResetGreenGrid(gPlayers[PlayerID].viewControllerID[0]);
                Character_AlignShotWithTarget(PlayerID, 1, 1);
                CharacterState_ResetSKAState(gPlayers[PlayerID].pCharacterAnim);
                CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_ADDRESS);
                TARGET_SetupTarget(PlayerID);
                GUI_UpdateShotUIData();
                GUI_ToggleUI(PlayerID, 1);
            }
        } else if (!gpGame->bTargetCycling && GM_bIsAltSwingButtonPressed(PlayerID)) {
            GolfCamera_vSwitchToNextAlternateSwingCamera(
                    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), PlayerID);
        } else if (GM_bIsMidholeFlybyButtonPressed(PlayerID)) {
            if (gSession.options.bSkipCameras) return;
            if (OnlineGolf_bIsOnlineGame()) return;
            GOLFERSTATE_Push(GS_MID_HOLE_FLY_BY, PlayerID);
        }
    }
    if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_LEFT, 1)) {
        EVENT_Trigger(PlayerID, kEventID_RotateLeft, 0, -1);
        changed = 1;
    } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_RIGHT, 1)) {
        EVENT_Trigger(PlayerID, kEventID_RotateRight, 0, -1);
        changed = 1;
    }
    if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_FORWARD, 1)) {
        EVENT_Trigger(PlayerID, kEventID_MoveTargetForward, 0, -1);
        changed = 1;
    } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_BACK, 1)) {
        EVENT_Trigger(PlayerID, kEventID_MoveTargetBack, 0, -1);
        changed = 1;
    }
    if (TARGET_UpdateMomentums(PlayerID)) {
        changed = 1;
    }
    if (changed) {
        Emotion_UpdatePlayerEmotion(PlayerID);
    }
}

// Every frame once the ball is holed or the hole conceded, until the turn ends. While the messages about the
// shot are up any button moves them on, and on an unsplit screen a human player can take a mulligan or watch
// the replay, where that is allowed. Once they are done the view fades to half black and the turn ends.
void GM_DoPostShotInHoleUI(int PlayerID) {
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    f32   vFadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    if ((gPlayers[PlayerID].replayFlags & REPLAYFLAG_TAP_IN) &&
        CameraController_IsFadeOutDone(pCameraController)) {
        GM_EndOfGolferTurn(PlayerID);
        GUI_HidePostShotUI(PlayerID);
        return;
    }
    if (GUI_CheckMessageQue()) {
        return;
    }
    if (!GUI_IsPostShotUIAnimating(PlayerID)) {
        if (CameraController_IsFadeOutDone(pCameraController)) {
            GM_EndOfGolferTurn(PlayerID);
            return;
        }
        if (CameraController_IsFadeOn(pCameraController)) {
            return;
        }
        STATEFUNC_OnPostShotUIDone_Empty(PlayerID);
        STATEFUNC_OnPostShotUIDone2_Empty(PlayerID);
        STATEFUNC_OnPostShotUIDone3_Empty();
        CameraController_FadeOut(pCameraController, gpCamTuning->fFadeTime, vFadeColor);
        return;
    }
    if (PLR_IsHumanPlayer(PlayerID) && gSession.nSplitScreen == 0) {
        if (gSession.bReplay == 0
            && (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_MULLIGAN, 0)) &&
            !(gPlayers[PlayerID].replayFlags & REPLAYFLAG_TAP_IN)) {
            if (GM_PlayerTakeMulligan(PlayerID)) {
                GUI_HidePostShotUI(PlayerID);
            }
            return;
        }
        if (gReplayData.bShotSaved
            && (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_REPLAY, 0)) &&
            gpGame->bAllowReplays && (s8)GOLFERSTATE_GetCurrentState(PlayerID) != GS_CONCEDED
                    && !GUI_IsAwardUIAnimating() &&
            !(gPlayers[PlayerID].pCharacterAnim->uCharFlags & CHARACTER_NOT_DRAWN)) {
            GUI_HidePostShotUI(PlayerID);
            REPLAY_Play(PlayerID);
            GOLFERSTATE_Switch(GS_REPLAY_SWING, PlayerID);
            return;
        }
        if ((Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ANY, 0))
            && !OnlineGolf_bIsOnlineGame()) {
            GUI_AdvancePostShotUI(PlayerID);
        }
    } else if (PLR_IsHumanPlayer(PlayerID)) {
        if (!OnlineGolf_bIsOnlineGame()
            && (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ANY, 0))) {
            GUI_AdvancePostShotUI(PlayerID);
        }
    } else if (PLR_IsAIPlayer(PlayerID) && !OnlineGolf_bIsOnlineGame()
               && Input_AnyPadPressed(Input_uiMap(INPUT_ANY, 0))) {
        GUI_AdvancePostShotUI(PlayerID);
    }
}

// Whether the golfer takes the ball out of the cup in an animation. Never in a mode without reactions, in
// the staged demo or for a ball picked up at the stroke limit, but otherwise always after a gimme. Any other
// ball must be played from the green within 5 yards of the pin, by a golfer who isn't reacting yet, and if
// the best reaction is due it must have won: then one time in four, or one in ten at two or more under par.
// A replay does as the shot did.
int GM_ChooseRemoveBallState(int PlayerID) {
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) {
        return 0;
    }
    if (!GM_IsValidPostShotGameType()) {
        return 0;
    }
    if (gPlayers[PlayerID].shotLimitExceeded) {
        return 0;
    }
    if (Emotion_GetPredictedEmotionAnimationType(PlayerID) == POSTSHOTANIM_BEST) {
        gPlayers[PlayerID].strokes[gpGame->nCurHole]--;
        if (!gpGame->pfnIsPuttForWin(PlayerID)) {
            gPlayers[PlayerID].strokes[gpGame->nCurHole]++;
            if (gPlayers[PlayerID].tapInCheat) {
                Emotion_SetAnimationType(PlayerID, POSTSHOTANIM_VERY_GOOD);
                return 1;
            }
            return 0;
        }
        gPlayers[PlayerID].strokes[gpGame->nCurHole]++;
    }
    if (gPlayers[PlayerID].tapInCheat) {
        return 1;
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) == CHARANIM_REACTION) {
        return 0;
    }
    if (gPlayers[PlayerID].distanceToPin > 5.0f) {
        return 0;
    }
    if (gPlayers[PlayerID].ball.initialSurfaceID < 0 ||
        gPlayers[PlayerID].ball.initialSurfaceID >= NUM_SURFACE_TYPES ||
        gSurfaceTypes[gPlayers[PlayerID].ball.initialSurfaceID].lieID != SURFCLASS_GREEN_e) {
        return 0;
    }
    if (gPlayers[PlayerID].replayFlags & REPLAYFLAG_REPLAYING) {
        return (gPlayers[PlayerID].replayFlags & REPLAYFLAG_REMOVE_BALL) != 0;
    }
    if (GM_GetCurrentHolePar() - gPlayers[PlayerID].strokes[gpGame->nCurHole] > 1) {
        if (Misc_RandFunc(RANDOM_PRESENTATION) % 10 == 0) {
            return 1;
        }
    } else if (!(Misc_RandFunc(RANDOM_PRESENTATION) & 3)) {
        return 1;
    }
    return 0;
}

// Moves the ball on by a frame. On an unsplit screen the look-ahead ball, which finds out how the shot will
// end, moves on too, for what the ball's own steps leave of 0.83 milliseconds. In the modes with reactions
// the ball may wait for a camera that looks away from it, and when one of the early reactions is due the
// golfer can start it 2 to 5.5 yards from the pin: half the time if the ball will drop for par or better,
// always if it will miss by less than 0.2 yards. A replay starts it at the distance the shot did.
void GM_SimulateBallMovement(int PlayerID) {
    int numEstimates = 0;
    u64 startOfPhysicsTime;
    int physicsTimes;
    int i;
    f32 millisecondsLeft;
    f32 fMilliseconds;
    u8 isPredictedAnimationState;
    u8 postShotAnimsAllowed;
    f32 distToPin;
    int type;

    startOfPhysicsTime = TI_sReadCounter(TI_COUNTER_REALTIME);
    physicsTimes = GameEffects_BallUpdatesThisFrame(PlayerID);
    if (gpGame->nPostShotAnimationsMode != GM_ANIMS_OFF
        && GolfCamera_IsBallFlightPaused(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                         PlayerID)) {
        physicsTimes = 0;
    }
    for (i = 0; i < physicsTimes; i++) {
        Physics_Simulate(&gPlayers[PlayerID].ball, BALL_STEP_SIMU_TICKS);
    }
    fMilliseconds = 1000.0f * TI_fConvertTimeDifToSeconds(TI_sReadCounter(TI_COUNTER_REALTIME),
                                                          startOfPhysicsTime);
    millisecondsLeft = 0.83f - fMilliseconds;
    if (OnlineGolf_bIsOnlineGame()) {
        millisecondsLeft = 0.83f;
    }
    if (gSession.nSplitScreen == 0 && gSession.fFrameTime > 0.0f) {
        Physics_SetSimulating(1);
        Physics_SetSimFullCup(1);
        while (gPlayers[PlayerID].estimatedBall.state != PHYSICS_BALLSTATE_BallWaiting_e &&
               gPlayers[PlayerID].estimatedBall.state != PHYSICS_BALLSTATE_BallOutOfBounds_e &&
               gPlayers[PlayerID].estimatedBall.state != PHYSICS_BALLSTATE_BallDead_e &&
               millisecondsLeft > 0.1f) {
            startOfPhysicsTime = TI_sReadCounter(TI_COUNTER_REALTIME);
            Physics_Simulate(&gPlayers[PlayerID].estimatedBall, BALL_STEP_SIMU_TICKS);
            fMilliseconds = 1000.0f * TI_fConvertTimeDifToSeconds(TI_sReadCounter(TI_COUNTER_REALTIME),
                                                                  startOfPhysicsTime);
            numEstimates++;
            millisecondsLeft -= fMilliseconds;
            if (OnlineGolf_bIsOnlineGame()) {
                if (numEstimates < 2) {
                    millisecondsLeft = 0.83f;
                } else {
                    millisecondsLeft = 0.0f;
                }
            }
            if (gPlayers[PlayerID].estimatedBall.state == PHYSICS_BALLSTATE_BallWaiting_e ||
                gPlayers[PlayerID].estimatedBall.state == PHYSICS_BALLSTATE_BallOutOfBounds_e ||
                gPlayers[PlayerID].estimatedBall.state == PHYSICS_BALLSTATE_BallDead_e) {
                if (!(gPlayers[PlayerID].replayFlags & REPLAYFLAG_TAP_IN)) {
                    EVENT_Trigger(PlayerID, kEventID_BallPredictionDone, 0, -1);
                    Emotion_PostShotUpdate(PlayerID, 1);
                }
                break;
            }
        }
        Physics_SetSimFullCup(0);
        Physics_SetSimulating(0);
        if (SitDev_PredictedEmotionAvailable(PlayerID)) {
            type = Emotion_GetPredictedEmotionAnimationType(PlayerID);
            isPredictedAnimationState = type == POSTSHOTANIM_EARLY_GOOD || type == POSTSHOTANIM_EARLY_BAD;
            postShotAnimsAllowed = GM_IsValidPostShotGameType();
            distToPin = GameAnalysis_GetCurrentDistanceToPin(PlayerID);
            if (postShotAnimsAllowed) {
                if (gPlayers[PlayerID].replayFlags & REPLAYFLAG_REPLAYING) {
                    if ((gPlayers[PlayerID].replayFlags & REPLAYFLAG_EARLY_REACTION) &&
                        distToPin < gPlayers[PlayerID].timedReactionDist) {
                        CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_REACTION);
                    }
                } else if (isPredictedAnimationState) {
                    if (!gPlayers[PlayerID].tapInFound && distToPin < 5.5f && distToPin > 2.0f &&
                        distToPin - gPlayers[PlayerID].ball.closestToCupThisShot < 0.3f) {
                        if (gPlayers[PlayerID].estimatedBall.lie == LIE_INCUP_e &&
                            GameAnalysis_IsPuttFor(PlayerID) <= RELATIVESCORE_PAR) {
                            if (Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 50) {
                                gPlayers[PlayerID].replayFlags |= REPLAYFLAG_EARLY_REACTION;
                                gPlayers[PlayerID].timedReactionDist = distToPin;
                                CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim,
                                                           CHARANIM_REACTION);
                            }
                        } else if (gPlayers[PlayerID].estimatedBall.lie != LIE_INCUP_e &&
                                   gPlayers[PlayerID].estimatedBall.closestToCupThisShot < 0.2f) {
                            gPlayers[PlayerID].replayFlags |= REPLAYFLAG_EARLY_REACTION;
                            gPlayers[PlayerID].timedReactionDist = distToPin;
                            CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_REACTION);
                        }
                        gPlayers[PlayerID].tapInFound = 1;
                    }
                }
            }
        }
    }
}

// Meant to notice a controller that has been pulled out, in the modes and at the times that allow it, but
// GUI_DetectControllerPull is empty.
void GM_CheckControllerPulled(void) {
    if (gpGame->pfnCheckControllerPulled()) {
        if (!CameraController_IsFadeOn(ViewController_GetCameraControl(gPlayers[0].viewControllerID[0]))) {
            GUI_DetectControllerPull();
        }
    }
}

// Takes the holes of the round from a custom round in a save profile.
void GM_SetupCustomHoleSelection(void) {
    int i;
    for (i = 0; i < 18; i++) {
        gpGame->nHoleNum[i] = gpSaveData[gpGame->nSaveSlot].aSavedRound[gpGame->nCustomRound].nHoleNum[i];
        gpGame->nHoleCourse[i] = gpSaveData[gpGame->nSaveSlot].aSavedRound[gpGame->nCustomRound].nCourse[i];
    }
}

// Whether the player has tapped the zoom button, which starts the mid-hole flyover: let it go before the
// zoom camera came on, but not within the first frame. GM_bIsZoomButtonPressed counts the frames.
static u8 GM_bIsMidholeFlybyButtonPressed(int PlayerID) {
    if (!gpGame->bDoMidholeFlyBy) {
        return 0;
    }
    if ((Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ZOOM_CAM, 0)) ||
        (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ZOOM_CAM, 1))) {
        return 0;
    }
    if (gpGame->nFlybyButtonCounter[PlayerID] <= 1) {
        gpGame->nFlybyButtonCounter[PlayerID] = 0;
        return 0;
    }
    if (gpGame->nFlybyButtonCounter[PlayerID] < ZOOM_BUTTON_HOLD_FRAMES) {
        gpGame->nFlybyButtonCounter[PlayerID] = 0;
        return 1;
    }
    return 0;
}

// Whether the player has held the zoom button long enough for the zoom camera. Counts the frames it is held.
static u8 GM_bIsZoomButtonPressed(int PlayerID) {
    if ((Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ZOOM_CAM, 0))
        && gpGame->nFlybyButtonCounter[PlayerID] == 0) {
        gpGame->nFlybyButtonCounter[PlayerID]++;
    } else if (gpGame->nFlybyButtonCounter[PlayerID] > 0) {
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ZOOM_CAM, 1)) {
            gpGame->nFlybyButtonCounter[PlayerID] += (int)(FRAME_RATE * gSession.fFrameTime + 0.5f);
            if (gpGame->nFlybyButtonCounter[PlayerID] >= ZOOM_BUTTON_HOLD_FRAMES) {
                gpGame->nFlybyButtonCounter[PlayerID] = 0;
                return 1;
            }
            return 0;
        }
        return 0;
    }
    return 0;
}

// Whether the player has tapped the swing camera button, which goes to the next swing camera: let it go
// before the elevator camera came on, but not within the first frame. GM_bIsElevatorCamButtonPressed counts
// the frames.
static u8 GM_bIsAltSwingButtonPressed(int PlayerID) {
    if ((Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ALT_SWING_CAM, 0)) ||
        (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ALT_SWING_CAM, 1))) {
        return 0;
    }
    if (gpGame->nAltCameraCounter[PlayerID] <= 1) {
        gpGame->nAltCameraCounter[PlayerID] = 0;
        return 0;
    }
    if (gpGame->nAltCameraCounter[PlayerID] < ELEVATOR_BUTTON_HOLD_FRAMES) {
        gpGame->nAltCameraCounter[PlayerID] = 0;
        return 1;
    }
    return 0;
}

// Whether the player has held the swing camera button long enough for the elevator camera. Counts the frames
// it is held.
static u8 GM_bIsElevatorCamButtonPressed(int PlayerID) {
    if ((Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ALT_SWING_CAM, 0))
        && gpGame->nAltCameraCounter[PlayerID] == 0) {
        gpGame->nAltCameraCounter[PlayerID]++;
    } else if (gpGame->nAltCameraCounter[PlayerID] > 0) {
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ALT_SWING_CAM, 1)) {
            gpGame->nAltCameraCounter[PlayerID] += (int)(FRAME_RATE * gSession.fFrameTime + 0.5f);
            if (gpGame->nAltCameraCounter[PlayerID] >= ELEVATOR_BUTTON_HOLD_FRAMES) {
                gpGame->nAltCameraCounter[PlayerID] = 0;
                return 1;
            }
            return 0;
        }
        return 0;
    }
    return 0;
}

// Whether a value reaches a record: the same test, made three times.
#define RECORD_AT_LEAST(a, b) ((a) >= (b) && (a) >= (b) && (a) >= (b))

// How many kinds of record the profile's golfer holds, found by name: the 8 all-time records, where a tie for
// the best counts, the 3 target games' and the 2 long-drive contests'. In the target games and the contests
// a place in any hole's table counts if it is at least as good as the best in one of the first three tables
// (the 7th, 8th and 6th holes' for the contests, GameMode22_GetHoleRecordIndex).
int GM_vGetAllTimeRecordsHeld(SaveProfile* pProfile) {
    int numRecords = 0;
    int j, i, nHole, nRecordHole;
    for (i = 0; i < RECORD_NUM_COURSE_KINDS; i++) {
        for (j = 0; j < RECORD_NUM_PLACES; j++) {
            if (strcmp(gSession.aAllTimeRecords[i][j].szName, pProfile->szName) == 0 &&
                gSession.aAllTimeRecords[i][j].nValue == gSession.aAllTimeRecords[i][0].nValue) {
                numRecords++;
                break;
            }
        }
    }
    for (i = 0; i < RECORD_NUM_SKILLZONE_TYPES; i++) {
        for (nHole = 0; nHole < RECORD_NUM_SKILLZONE_HOLES; nHole++) {
            for (j = 0; j < RECORD_NUM_PLACES; j++) {
                if (strcmp(gSession.aSkillZoneRecords[nHole][i][j].szName, pProfile->szName) == 0) {
                    for (nRecordHole = 0; nRecordHole < RECORD_NUM_SKILLZONE_HOLES; nRecordHole++) {
                        if (RECORD_AT_LEAST(gSession.aSkillZoneRecords[nHole][i][j].nValue,
                                            gSession.aSkillZoneRecords[nRecordHole][i][0].nValue)) {
                            numRecords++;
                            goto nextTargetGame;
                        }
                    }
                }
            }
        }
    nextTargetGame:;
    }
    for (i = 0; i < RECORD_NUM_LONG_DRIVE_TYPES; i++) {
        for (nHole = 0; nHole < RECORD_NUM_LONG_DRIVE_HOLES; nHole++) {
            for (j = 0; j < RECORD_NUM_PLACES; j++) {
                if (strcmp(gSession.aLongDriveRecords[nHole][i][j].szName, pProfile->szName) == 0) {
                    for (nRecordHole = 0; nRecordHole < RECORD_NUM_SKILLZONE_HOLES; nRecordHole++) {
                        if (RECORD_AT_LEAST(gSession.aLongDriveRecords[nHole][i][j].nValue,
                                            gSession.aLongDriveRecords[nRecordHole][i][0].nValue)) {
                            numRecords++;
                            goto nextLongDriveContest;
                        }
                    }
                }
            }
        }
    nextLongDriveContest:;
    }
    return numRecords;
}

// How complete the profile is, in points. One for each ladder event and PGA TOUR tournament won; half a point
// for a TOUR card, each challenge group with a medal, each of the trophy balls that aren't the PGA TOUR's
// or a career's, each par 5 eagled, and each golfer and course unlocked that is locked to begin with. The
// bonus points are added.
f32 GM_GetGameProgress(SaveProfile* pProfile) {
    f32 fRet = 0.0f;
    int i;
    for (i = 0; i < LADDER_NUM_EVENTS; i++) {
        if (pProfile->aLadderAward[i].bWon) {
            fRet += 1.0f;
        }
    }
    if (pProfile->nTourCardLevel >= 1) {
        fRet += 0.5f;
    }
    for (i = 0; i < SAVE_NUM_CHALLENGE_GROUPS; i++) {
        if (pProfile->aMedal[i] != CHALLENGE_MEDAL_NONE) {
            fRet += 0.5f;
        }
    }
    for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
        if (pProfile->aTourWins[i].award.bWon) {
            fRet += 1.0f;
        }
    }
    for (i = 0; i < SAVE_NUM_GAME_AWARDS; i++) {
        if (pProfile->aAward[i].bWon == 1) {
            fRet += 0.5f;
        }
    }
    for (i = 0; i < SAVE_NUM_PAR5S; i++) {
        if (UserInfo_GetPar5EagleStat(pProfile, PAR5STAT_EAGLED, i)) {
            fRet += 0.5f;
        }
    }
    for (i = 0; i < NUM_START_LOCKED_GOLFERS; i++) {
        if (pProfile->aGolferUnlocked[gStartLockedGolfers[i]]) {
            fRet += 0.5f;
        }
    }
    for (i = 0; i < NUM_START_LOCKED_COURSES; i++) {
        if (pProfile->aCourseUnlocked[gStartLockedCourses[i]]) {
            fRet += 0.5f;
        }
    }
    return fRet + GM_GetBonusProgress(pProfile);
}

// The bonus points of how complete the profile is. One for each real-time event won; half a point for each
// of the other trophy balls, each of the PGA TOUR's awards and each record held.
f32 GM_GetBonusProgress(SaveProfile* pProfile) {
    f32 totalProgress = 0.0f;
    int i;
    for (i = 0; i < SAVE_NUM_RTE_AWARDS; i++) {
        if (pProfile->aRTEAward[i].bWon) {
            totalProgress += 1.0f;
        }
    }
    for (i = SAVE_NUM_GAME_AWARDS; i < SAVE_NUM_AWARDS; i++) {
        if (pProfile->aAward[i].bWon) {
            totalProgress += 0.5f;
        }
    }
    for (i = 0; i < TOURAWARD_ROOKIE_OF_YEAR; i++) {
        if (pProfile->aTourAward[i].bWon) {
            totalProgress += 0.5f;
        }
    }
    for (i = TOURAWARD_ROOKIE_OF_YEAR; i < NUM_TOUR_AWARDS; i++) {
        if (pProfile->aTourAward[i].bWon) {
            totalProgress += 0.5f;
        }
    }
    totalProgress += 0.5f * GM_vGetAllTimeRecordsHeld(pProfile);
    return totalProgress;
}

// Whether the next playoff has to choose its holes first.
void GM_SetNeedToBuildPlayoffHoleList(u8 needToBuild) {
    gpGame->bNeedToBuildPlayoffHoleList = needToBuild;
}

// Whether the round has to end at once, whatever the mode says. It never does.
static u8 GM_IsRoundForcedOver(int PlayerID) {
    return 0;
}

// Shows or hides the replay button's prompt.
void GUI_ToggleReplay(int bOn) {
    GameMsg_SendInt(GAMEMSG_TOGGLE_REPLAY, (u8)bOn);
}

// Shows or hides the mulligan button's prompt.
void GUI_ToggleMulligan(int bOn) {
    GameMsg_SendInt(GAMEMSG_TOGGLE_MULLIGAN, (u8)bOn);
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
