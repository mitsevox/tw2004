// GameMode8.c: speed golf, the code of game modes 6 (two players at match play), 7 (two players for
// points) and 8 (alone against the clock). After each shot the golfer runs to the ball under the player's
// control; the setups of modes 6 and 7 are in GameMode6.c and GameMode7.c.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "pad.h"
#include "game/save.h"
#include "game/earnings.h"
#include "frontend/fe.h"
#include "unsorted/cull.h"
#include "core/gameaudio.h"

// A course's limits for mode 8's prize (SpeedGolf_GetWinner): a round whose seconds plus 3 a stroke come
// under nLimit5000 wins 5000, and so on.
typedef struct SGCourse {
    s32 nLimit1000;             // 0x0
    s32 nLimit2500;             // 0x4
    s32 nLimit5000;             // 0x8
} SGCourse;

// What one of mode 7's events does.
typedef struct SGEvent {
    u64 uFlags;                 // 0x0  added to the player's uSGEventFlags
    s32 nPoints;                // 0x8  taken from the other player; a penalty is negative
    u8  unkC[4];
} SGEvent;

// What mode 7 gives points for (SpeedGolf_TradeEventPoints). A player who holes out first plays the hole
// again from the tee until the other is done: that is the replay.
typedef enum SGEventID {
    SGEVENT_FIRST_SHOT = 0,             // the hole's first shot, by whichever player hits first
    SGEVENT_LONGEST_DRIVE = 1,          // the longer first drive, on a par 4 or 5
    SGEVENT_HOLED_FIRST = 2,            // holed out while the other still plays the hole
    SGEVENT_GREEN_FIRST = 3,            // the first ball on the green
    SGEVENT_OUT_OF_BOUNDS = 4,
    SGEVENT_WATER = 5,
    SGEVENT_SAND = 6,
    SGEVENT_NEARER_PIN = 7,             // both on the green in regulation or under: the ball nearer the pin,
                                        // though a replay can get it without being measured
    SGEVENT_PAR = 8,
    SGEVENT_BIRDIE = 9,
    SGEVENT_EAGLE = 10,
    SGEVENT_ALBATROSS = 11,
    SGEVENT_HOLE_IN_ONE_PAR3 = 12,
    SGEVENT_HOLE_IN_ONE = 13,           // on a par 4 or 5
    SGEVENT_SECOND_HOLE_IN_ONE = 14,    // on the same hole, besides the points for the hole in one
    SGEVENT_UNUSED_15 = 15,             // nothing gives this one, the next or UNUSED_36
    SGEVENT_UNUSED_16 = 16,
    SGEVENT_LONG_PUTT = 17,             // holed; this and the next three are never given, as
    SGEVENT_LONG_SHOT = 18,             // SpeedGolf_GroundDistance always answers 0
    SGEVENT_LONGER_SHOT = 19,
    SGEVENT_LONG_APPROACH = 20,         // a long shot that stops by the pin
    SGEVENT_GREEN_IN_REGULATION = 21,
    SGEVENT_GREEN_UNDER_REGULATION = 22,
    SGEVENT_RECOVERY = 23,              // par or better after sand or water
    SGEVENT_REPLAY_LONGEST_DRIVE = 24,  // the replay's drive beats the other's, the longest so far
    SGEVENT_REPLAY_LONGER_DRIVE = 25,   // the replay's drive beats the player's own
    SGEVENT_REPLAY_NEARER_PIN = 26,     // the replay's ball is nearer the pin than the other's, the nearest
    SGEVENT_REPLAY_NEARER_OWN = 27,     // the replay's ball is nearer the pin than the player's own
    SGEVENT_REPLAY_GREEN = 28,          // the replay reaches the green
    SGEVENT_REPLAY_HOLED = 29,          // the replay is holed while the other still plays the hole
    SGEVENT_REPLAY_OUT_OF_BOUNDS = 30,  // this and the next two are never given: they wait for
    SGEVENT_REPLAY_WATER = 31,          // PLAYER_SG_REPLAY_HOLED, which ends the player's hole
    SGEVENT_REPLAY_SAND = 32,
    SGEVENT_THREE_WINS = 33,            // the third hole won in a row
    SGEVENT_MORE_WINS = 34,             // a fourth or later one
    SGEVENT_ENDED_LOSSES = 35,          // a hole won after three or more lost in a row
    SGEVENT_UNUSED_36 = 36,
    SGEVENT_FEWER_STROKES = 37,         // fewer strokes on the hole than the other
    SGEVENT_REPLAY_FIRST_SHOT = 38,     // the replay's first shot
    SGEVENT_BACK_TO_TEE = 39,           // what INPUT_BACK_TO_TEE costs
    SGEVENT_GAME_LOST = 40,             // the player's points ran out
    SGEVENT_GAME_WON = 41,              // the other's points ran out
    SGEVENT_NUM = 42
} SGEventID;
#define SGEVENT_NUM_COMMENTS 37     // the events before this one have a commentary line

// Where the ball is from the runner's heading, for the HUD's arrow (SpeedGolf_ShowBallDirection).
typedef enum SGBallDirection {
    SGBALLDIR_AHEAD = 0,                // also sent when the run is not on
    SGBALLDIR_LEFT = 1,
    SGBALLDIR_BEHIND = 2,
    SGBALLDIR_RIGHT = 3
} SGBallDirection;

// The HUD's tips during the run (SpeedGolf_ShowRunTip), named for when each comes up.
typedef enum SGRunTip {
    SGRUNTIP_NONE = 0,
    SGRUNTIP_STANDING = 1,              // the runner stands still
    SGRUNTIP_FIRST_HOLE = 2,            // the runner first moves on the round's first hole
    SGRUNTIP_SECOND_HOLE = 3            // and on its second
} SGRunTip;

// How a player did on a hole of mode 7: who gained more points on it (SpeedGolf_HoleOverInit).
typedef enum SGHoleResult {
    SGHOLE_HALVED = 0,
    SGHOLE_WON = 1,
    SGHOLE_LOST = 2
} SGHoleResult;

#define SGPOINTS_PER_SECOND 5       // mode 7: what a player who has holed out takes from one still playing

// An event's bit in Player.uSGEventFlags.
#define SGEVENT_FLAG(nEvent) ((u64)1 << (nEvent))
// The events that go to the longest drive so far, to the ball nearest the pin so far, and to a green in
// regulation or under.
#define SGEVENT_DRIVE_FLAGS (SGEVENT_FLAG(SGEVENT_LONGEST_DRIVE) \
                             | SGEVENT_FLAG(SGEVENT_REPLAY_LONGEST_DRIVE) \
                             | SGEVENT_FLAG(SGEVENT_REPLAY_LONGER_DRIVE))
#define SGEVENT_PIN_FLAGS   (SGEVENT_FLAG(SGEVENT_NEARER_PIN) \
                             | SGEVENT_FLAG(SGEVENT_REPLAY_NEARER_PIN) \
                             | SGEVENT_FLAG(SGEVENT_REPLAY_NEARER_OWN))
#define SGEVENT_GREEN_FLAGS (SGEVENT_FLAG(SGEVENT_GREEN_IN_REGULATION) \
                             | SGEVENT_FLAG(SGEVENT_GREEN_UNDER_REGULATION))

SGEvent gSpeedGolfEvents[SGEVENT_NUM] = {
    {SGEVENT_FLAG(SGEVENT_FIRST_SHOT), 50},
    {SGEVENT_FLAG(SGEVENT_LONGEST_DRIVE), 100},
    {SGEVENT_FLAG(SGEVENT_HOLED_FIRST), 150},
    {SGEVENT_FLAG(SGEVENT_GREEN_FIRST), 150},
    {SGEVENT_FLAG(SGEVENT_OUT_OF_BOUNDS), -50},
    {SGEVENT_FLAG(SGEVENT_WATER), -75},
    {SGEVENT_FLAG(SGEVENT_SAND), -25},
    {SGEVENT_FLAG(SGEVENT_NEARER_PIN), 50},
    {SGEVENT_FLAG(SGEVENT_PAR), 100},
    {SGEVENT_FLAG(SGEVENT_BIRDIE), 200},
    {SGEVENT_FLAG(SGEVENT_EAGLE), 500},
    {SGEVENT_FLAG(SGEVENT_ALBATROSS), 2000},
    {SGEVENT_FLAG(SGEVENT_HOLE_IN_ONE_PAR3), 2000},
    {SGEVENT_FLAG(SGEVENT_HOLE_IN_ONE), 15000},
    {SGEVENT_FLAG(SGEVENT_SECOND_HOLE_IN_ONE), 6000},
    {SGEVENT_FLAG(SGEVENT_UNUSED_15), 200},
    {SGEVENT_FLAG(SGEVENT_UNUSED_16), 500},
    {SGEVENT_FLAG(SGEVENT_LONG_PUTT), 250},
    {SGEVENT_FLAG(SGEVENT_LONG_SHOT), 1000},
    {SGEVENT_FLAG(SGEVENT_LONGER_SHOT), 5000},
    {SGEVENT_FLAG(SGEVENT_LONG_APPROACH), 500},
    {SGEVENT_FLAG(SGEVENT_GREEN_IN_REGULATION), 150},
    {SGEVENT_FLAG(SGEVENT_GREEN_UNDER_REGULATION), 250},
    {SGEVENT_FLAG(SGEVENT_RECOVERY), 250},
    {SGEVENT_FLAG(SGEVENT_REPLAY_LONGEST_DRIVE), 250},
    {SGEVENT_FLAG(SGEVENT_REPLAY_LONGER_DRIVE), 250},
    {SGEVENT_FLAG(SGEVENT_REPLAY_NEARER_PIN), 250},
    {SGEVENT_FLAG(SGEVENT_REPLAY_NEARER_OWN), 100},
    {SGEVENT_FLAG(SGEVENT_REPLAY_GREEN), 200},
    {SGEVENT_FLAG(SGEVENT_REPLAY_HOLED), 250},
    {SGEVENT_FLAG(SGEVENT_REPLAY_OUT_OF_BOUNDS), -100},
    {SGEVENT_FLAG(SGEVENT_REPLAY_WATER), -150},
    {SGEVENT_FLAG(SGEVENT_REPLAY_SAND), -50},
    {SGEVENT_FLAG(SGEVENT_THREE_WINS), 100},
    {SGEVENT_FLAG(SGEVENT_MORE_WINS), 250},
    {SGEVENT_FLAG(SGEVENT_ENDED_LOSSES), 150},
    {SGEVENT_FLAG(SGEVENT_UNUSED_36), 500},
    {SGEVENT_FLAG(SGEVENT_FEWER_STROKES), 100},
    {SGEVENT_FLAG(SGEVENT_REPLAY_FIRST_SHOT), 50},
    {SGEVENT_FLAG(SGEVENT_BACK_TO_TEE), -50},
    {SGEVENT_FLAG(SGEVENT_GAME_LOST), 0},
    {SGEVENT_FLAG(SGEVENT_GAME_WON), 0},
};
// Each event's commentary line, 0xFFFF for none. Those from SGEVENT_NUM_COMMENTS on are never played.
u16 gSpeedGolfEventComments[44] = {
    0x0000, 0x0001, 0x0010, 0x0009, 0x000A, 0x0018, 0x0003, 0x0002, 0x001E, 0x0004, 0x001D,
    0x0019, 0x000E, 0x0011, 0x000E, 0x000C, 0x000F, 0x001A, 0x000B, 0x0013, 0x001B, 0x0005,
    0x0012, 0x000C, 0x0006, 0x001C, 0x000D, 0x0014, 0x0015, 0x0020, 0x0017, 0x0018, 0x0003,
    0x0021, 0x0007, 0x0008, 0x001F, 0xFFFF, 0x0016, 0x0024, 0x0022, 0x0023, 0x0025, 0x0026,
};
// By course (gpGame->nCurCourse).
SGCourse gSpeedGolfPrizeScores[21] = {
    {750, 675, 600}, {800, 725, 650}, {725, 650, 575}, {800, 725, 650}, {750, 675, 600},
    {800, 725, 650}, {725, 650, 575}, {750, 675, 600}, {750, 675, 600}, {750, 675, 600},
    {750, 675, 600}, {750, 675, 600}, {750, 675, 600}, {750, 675, 600}, {750, 675, 600},
    {750, 675, 600}, {750, 675, 600}, {750, 675, 600}, {750, 675, 600}, {750, 675, 600},
    {750, 675, 600},
};
s32 gSpeedGolfUnused;           // zeroed by modes 6 and 7's setup, read nowhere
s32 gSpeedGolfEventLogCount;    // the next gSpeedGolfEventLog entry; the UI reads those before it
s32 gSpeedGolfHoleWinEvents;    // how many times SGEVENT_FEWER_STROKES was given; read nowhere
u8  gSpeedGolfSecondHoleTip;    // the round's second hole: PLAYER_SG_RUN_TIP3
// The round's first hole: PLAYER_SG_RUN_TIP1 and 2. Modes 7 and 8 set it as a round starts
// (GameMode7.c), and the end of the hole passes it on to gSpeedGolfSecondHoleTip.
u8  gSpeedGolfFirstHoleTips;
// Mode 7 lets one golfer a frame go back to the shot state: the first clears this until the next frame. The
// other goes on with the run, to wherever the ball now is (PLAYER_SG_SHOT_PUT_OFF).
u8  gSpeedGolfCanSwitchToShot;
// The run's pace (fRunPace): a button press adds gSpeedGolfPaceBoost; it falls by gSpeedGolfPaceDecay
// a frame, or gSpeedGolfPaceIdleDecay once the button has not been pressed for
// gSpeedGolfPaceIdleTime seconds; it stays within gSpeedGolfPaceMin..gSpeedGolfPaceMax.
f32 gSpeedGolfPaceBoost = 0.13f;
f32 gSpeedGolfPaceDecay = 0.012f;
f32 gSpeedGolfPaceMin = 0.65f;
f32 gSpeedGolfPaceMax = 1.85f;
f32 gSpeedGolfPaceIdleDecay = 0.065f;
f32 gSpeedGolfPaceIdleTime = 0.25f;

// The events given on the hole, for the UI's list. After the last entry it starts again from the first.
SGLog gSpeedGolfEventLog[100];

static u8    SpeedGolf_HoleFinished(int PlayerID, u8 predict);
static u8    SpeedGolf_GameFinished(u8 predict);
static void  SpeedGolf_EndHole(void);
static s32   SpeedGolf_GetHoleTimeScore(int nPlayer, int nHole);
static void  SpeedGolf_ResetRunDelay(int nPlayer);
static void  SpeedGolf_CountdownInit(int nPlayer);
static void  SpeedGolf_CountdownUpdate(int nPlayer);
static void  SpeedGolf_CountdownExit(int nPlayer);
static void  SpeedGolf_RunInit(int nPlayer);
static void  SpeedGolfPoints_ScoreHoledShotLength(int nPlayer, int nOther);
static f32   SpeedGolf_GroundDistance(f32* pA, f32* pB);
static void  SpeedGolf_RunUpdate(int nPlayer);
static void  SpeedGolf_RunExit(int nPlayer);
static void  SpeedGolf_UpdatePlayers(void);
static void  SpeedGolf_HoleOverInit(int nPlayer);
static void  SpeedGolf_HoleOverUpdate(int nPlayer);
static void  SpeedGolf_HoleOverExit(int nPlayer);
static void  SpeedGolf_ShowPoints(s32 nSlot, s32 nPoints, s32 bReset);
static void  SpeedGolf_SendHoleStarted(s32 nSlot, u8 bStarted);
static void  SpeedGolf_ShowReady(void);
static void  SpeedGolf_ShowStopBallPrompt(s32 nSlot, s32 bShow);
static void  SpeedGolf_ShowRunTip(s32 nSlot, s32 nTip);
static void  SpeedGolf_ShowBallDirection(s32 nSlot, s32 nDir);
static void  SpeedGolf_ShowGo(void);
static void  SpeedGolf_ShowEvent(s32 nSlot, s32 nEvent, s32 nPoints);
static void  SpeedGolf_ShowPointsGain(s32 nSlot, s32 nPoints);
static void  SpeedGolf_StartComment(s32 nLine, s32 a);
static void  SpeedGolf_Vec4Sub(f32* pA, f32* pB, f32* pOut);

// Mode 8's setup: one player, no stroke limit, gimmes, mulligans, flyovers or GameBreakers.
void SpeedGolf_Init(void) {
    gpGame->pfnInit = SpeedGolf_Init;
    gpGame->pfnShutdown = SpeedGolf_Shutdown;
    gpGame->pfnStartGamePreData = SpeedGolf_StartGamePreData;
    gpGame->pfnSetupNextGolfer = SpeedGolf_SetupNextGolfer;
    gpGame->pfnGetHonors = SpeedGolf_GetHonors;
    gpGame->pfnHoleFinished = SpeedGolf_HoleFinished;
    gpGame->pfnGameFinished = SpeedGolf_GameFinished;
    gpGame->pfnGoToPlayoff = SpeedGolf_GoToPlayoff;
    gpGame->pfnEndHole = SpeedGolf_EndHole;
    gpGame->pfnEndGame = SpeedGolf_EndGame;
    gpGame->pfnLoadHole = SpeedGolf_LoadHole;
    gpGame->pfnUpdate = SpeedGolf_Update;
    gpGame->pfnRenderBallTarget = SpeedGolf_RenderBallTarget;
    gpGame->pfnCheckControllerPulled = SpeedGolf_CheckControllerPulled;
    gpGame->pfnSetTimer = SpeedGolf_SetHoleTime;
    gpGame->bBallHitToggleUI = 0;
    gpGame->bStrokeLimit = 0;
    gpGame->bPayRoundGoals = 0;
    gpGame->bCharacterPreshotReset = 0;
    gpGame->bGimmesAllowed = 0;
    gpGame->bAllowHoleRestart = 0;
    gpGame->bDoFlyBy = 0;
    gpGame->bDoMidholeFlyBy = 0;
    gpGame->bAllowCaddieTips = 0;
    gpGame->bAllow3ShotCam = 0;
    gpGame->bAllowGameBreakers = 0;
    gpGame->bAllowSpeedSlowButtons = 0;
    gpGame->bAllowEnvironmentSounds = 0;
    gpGame->nPreShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nPostShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMinGolfers = 1;
    gpGame->nMaxGolfers = 1;
    gpGame->nCurrentRound = 0;
    gpGame->nScoringType = GM_SCORING_HOLES_WON;
    gSession.nSplitScreen = gbSplitScreen;
    Session_SetNumberOfPlayers(1);
}

// Modes 6, 7 and 8 end: the normal ball flight is back in GS_SIMULATE, and speed golf's own states are
// empty.
void SpeedGolf_Shutdown(void) {
    sGolferStateEngineTable[GS_SIMULATE].pfnEnter = STATEFUNC_SimulateInit;
    sGolferStateEngineTable[GS_SIMULATE].pfnUpdate = STATEFUNC_SimulateUpdate;
    sGolferStateEngineTable[GS_SIMULATE].pfnExit = STATEFUNC_SimulateExit;
    sGolferStateEngineTable[GS_SPEED_GOLF_RUN].pfnEnter = NULL;
    sGolferStateEngineTable[GS_SPEED_GOLF_RUN].pfnUpdate = NULL;
    sGolferStateEngineTable[GS_SPEED_GOLF_RUN].pfnExit = NULL;
    sGolferStateEngineTable[GS_SPEED_GOLF_COUNTDOWN].pfnEnter = NULL;
    sGolferStateEngineTable[GS_SPEED_GOLF_COUNTDOWN].pfnUpdate = NULL;
    sGolferStateEngineTable[GS_SPEED_GOLF_COUNTDOWN].pfnExit = NULL;
    sGolferStateEngineTable[GS_SPEED_GOLF_HOLE_OVER].pfnEnter = NULL;
    sGolferStateEngineTable[GS_SPEED_GOLF_HOLE_OVER].pfnUpdate = NULL;
    sGolferStateEngineTable[GS_SPEED_GOLF_HOLE_OVER].pfnExit = NULL;
}

// A round of modes 6, 7 or 8 starts: after the swing the golfer runs to the ball (GS_SIMULATE), and a
// countdown opens each hole. The same run also goes in GS_SPEED_GOLF_RUN, which no golfer is put in.
void SpeedGolf_SetGolferStates(void) {
    sGolferStateEngineTable[GS_SIMULATE].pfnEnter = SpeedGolf_RunInit;
    sGolferStateEngineTable[GS_SIMULATE].pfnUpdate = SpeedGolf_RunUpdate;
    sGolferStateEngineTable[GS_SIMULATE].pfnExit = SpeedGolf_RunExit;
    sGolferStateEngineTable[GS_SPEED_GOLF_RUN].pfnEnter = SpeedGolf_RunInit;
    sGolferStateEngineTable[GS_SPEED_GOLF_RUN].pfnUpdate = SpeedGolf_RunUpdate;
    sGolferStateEngineTable[GS_SPEED_GOLF_RUN].pfnExit = SpeedGolf_RunExit;
    sGolferStateEngineTable[GS_SPEED_GOLF_COUNTDOWN].pfnEnter = SpeedGolf_CountdownInit;
    sGolferStateEngineTable[GS_SPEED_GOLF_COUNTDOWN].pfnUpdate = SpeedGolf_CountdownUpdate;
    sGolferStateEngineTable[GS_SPEED_GOLF_COUNTDOWN].pfnExit = SpeedGolf_CountdownExit;
    sGolferStateEngineTable[GS_SPEED_GOLF_HOLE_OVER].pfnEnter = SpeedGolf_HoleOverInit;
    sGolferStateEngineTable[GS_SPEED_GOLF_HOLE_OVER].pfnUpdate = SpeedGolf_HoleOverUpdate;
    sGolferStateEngineTable[GS_SPEED_GOLF_HOLE_OVER].pfnExit = SpeedGolf_HoleOverExit;
}

// Every golfer waits: those who have holed out go on waiting, and any other sets up a shot, unless the
// message after the last one still shows.
void SpeedGolf_SetupNextGolfer(void) {
    int i;
    s8 nState;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        nState = GOLFERSTATE_GetCurrentState(i);
        if (nState < GS_PRE_SHOT || (nState > GS_SIMULATE && !GUI_IsPostShotUIAnimating(i))) {
            if (!PLR_HoledOut(i)) {
                GOLFERSTATE_Set(GS_PRE_SHOT, i);
            } else {
                GOLFERSTATE_Set(GS_WAIT, i);
            }
        }
        PLAYER(i)->uSGFlags &= ~PLAYER_SG_RUNNING;
    }
}

// The golfers all play at once, so it is nobody's turn.
s32 SpeedGolf_GetHonors(int ignore) {
    return PLAYER_NONE;
}

// Mode 6: the first ball in the cup ends the hole.
u8 SpeedGolfMatch_HoleFinished(int PlayerID, u8 predict) {
    if (PLR_HoledOut(0) || PLR_HoledOut(1)) {
        return 1;
    }
    return 0;
}

// Mode 6: the hole goes to the player who holed out, and is halved when both have. modepoints marks a hole
// won, in player 0's list whoever won it.
void SpeedGolfMatch_EndHole(void) {
    if (!PLR_HoledOut(0) || !PLR_HoledOut(1)) {
        if (PLR_HoledOut(0)) {
            gPlayers[0].modepoints[GM_GetCurrentHoleIndex()] = 1;
            gPlayers[0].matchwins++;
            return;
        }
        if (PLR_HoledOut(1)) {
            gPlayers[0].modepoints[GM_GetCurrentHoleIndex()] = 1;
            gPlayers[1].matchwins++;
        }
    }
}

// Mode 6: the match is over when a player is further ahead than there are holes left, or, after the last
// hole, unless the two are level: then it goes to a playoff. The first playoff hole that somebody wins
// decides it. The only caller passes predict 0.
u8 SpeedGolfMatch_GameFinished(u8 predict) {
    int nLeft;
    int nHole;
    if (gpGame->bInPlayoff) {
        if (gPlayers[0].matchwins != gPlayers[1].matchwins) {
            return 1;
        }
        if (!predict) {
            GM_Pick_PlayOffHole();
        }
    } else {
        nLeft = 0;
        for (nHole = GM_GetCurrentHoleIndex() + 1; nHole < 18; nHole++) {
            if (gpGame->bHoleSelected[nHole]) {
                nLeft++;
            }
        }
        if (nLeft == 0) {
            return !SpeedGolfMatch_GoToPlayoff(predict);
        }
        if (gPlayers[1].matchwins + nLeft < gPlayers[0].matchwins ||
            gPlayers[0].matchwins + nLeft < gPlayers[1].matchwins) {
            return 1;
        }
    }
    return 0;
}

// Mode 6: after a full round a human with an active profile who beat a CPU golfer is paid, by the golfer and
// the margin in holes (GM_Earnings_GetStrokeWinnings). Any other match pays nothing.
void SpeedGolfMatch_EndGame(void) {
    int nPrize;
    int nWinner;
    int nLoser;
    int nMargin;
    int nMoney;
    int nProfile;
    if (GM_FullRoundOfGolf()) {
        if (gPlayers[0].matchwins > gPlayers[1].matchwins) {
            nMargin = gPlayers[0].matchwins - gPlayers[1].matchwins;
            nWinner = 0;
            nLoser = 1;
        } else {
            nMargin = gPlayers[1].matchwins - gPlayers[0].matchwins;
            nWinner = 1;
            nLoser = 0;
        }
        nMoney = GM_Earnings_GetStrokeWinnings(nWinner, nLoser, nMargin, &nPrize);
        if (!PLR_IsAIPlayer(nWinner)) {
            nProfile = gPlayers[nWinner].PlayerID;
            if (gpSaveData[nProfile].bActive) {
                if (nPrize) {
                    GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_MATCH_PLAY, nPrize, nProfile);
                }
                GM_Earnings_AwardMoney(nWinner, nMoney, NULL);
                gPlayers[nWinner].money.specialsMoneyThisCourse += nMoney;
            }
        }
    }
}

// Mode 6: starts a playoff, and answers 1, when the last hole leaves the players level. The strokes and the
// marks of holes won start again for it, but not matchwins. The only caller passes predict 0.
u8 SpeedGolfMatch_GoToPlayoff(u8 predict) {
    int nHole;
    int i;
    for (nHole = GM_GetCurrentHoleIndex() + 1; nHole < 18; nHole++) {
        if (gpGame->bHoleSelected[nHole]) {
            return 0;
        }
    }
    if (gPlayers[0].matchwins == gPlayers[1].matchwins) {
        if (predict) {
            return 1;
        }
        gpGame->bPlayoffFullRound = 1;
        for (nHole = 0; nHole < 18; nHole++) {
            if (!gpGame->bHoleSelected[nHole]) {
                gpGame->bPlayoffFullRound = 0;
            }
        }
        GM_Pick_PlayOffHole();
        for (i = 0; i < gNumPlayersSetUp; i++) {
            for (nHole = 0; nHole < 18; nHole++) {
                PLAYER(i)->strokes[nHole] = 0;
                PLAYER(i)->modepoints[nHole] = 0;
            }
        }
        gpGame->bInPlayoff = 1;
        GUI_GolfersTiedUIMessage();
        return 1;
    }
    return 0;
}

// Mode 7: whether both players have finished the hole. The shot setup and the run ask it in the other speed
// golf modes too, where it is always 0.
u8 SpeedGolfPoints_HoleFinished(int PlayerID, u8 predict) {
    if ((gPlayers[0].uSGFlags & PLAYER_SG_FINISHED) && (gPlayers[1].uSGFlags & PLAYER_SG_FINISHED)) {
        return 1;
    }
    return 0;
}

// Mode 7: the game is over when a player's points have run out, or after the last hole.
u8 SpeedGolfPoints_GameFinished(u8 predict) {
    int nHole;
    if ((gPlayers[0].uSGFlags & PLAYER_SG_GAME_OVER) || (gPlayers[1].uSGFlags & PLAYER_SG_GAME_OVER)) {
        return 1;
    }
    for (nHole = GM_GetCurrentHoleIndex() + 1; nHole < 18; nHole++) {
        if (gpGame->bHoleSelected[nHole]) {
            return 0;
        }
    }
    return 1;
}

// Mode 8: the hole is over once holed, or out of time. The time the hole took comes from the HUD
// (SpeedGolf_SetHoleTime); a hole without one gets the seconds since the last GM_Update, 0 while the round
// runs.
static u8 SpeedGolf_HoleFinished(int PlayerID, u8 predict) {
    if (gPlayers[0].timetaken[GM_GetCurrentHoleIndex()] == 0 && PLR_HoledOut(0)) {
        gPlayers[0].timetaken[GM_GetCurrentHoleIndex()] = GM_GetElapsedHoleTime();
    }
    if (PLR_HoledOut(0) || (gPlayers[0].uSGFlags & PLAYER_SG_TIME_OUT)) {
        return 1;
    }
    return 0;
}

// Mode 8: the game is over after the last hole.
static u8 SpeedGolf_GameFinished(u8 predict) {
    int nHole;
    for (nHole = GM_GetCurrentHoleIndex() + 1; nHole < 18; nHole++) {
        if (gpGame->bHoleSelected[nHole]) {
            return 0;
        }
    }
    return 1;
}

// Modes 7 and 8 have no playoff.
u8 SpeedGolf_GoToPlayoff(u8 predict) {
    return 0;
}

// Mode 8: every hole counts as won, one that ran out of time too. Its setup scores by holes, so the strokes
// case, whose results go nowhere, is never reached.
static void SpeedGolf_EndHole(void) {
    if (gpGame->nScoringType == GM_SCORING_STROKES) {
        SpeedGolf_GetHoleTimeScore(0, GM_GetCurrentHoleIndex());
        if (gNumPlayersSetUp > 1) {
            SpeedGolf_GetHoleTimeScore(1, GM_GetCurrentHoleIndex());
        }
    } else if (gpGame->nScoringType == GM_SCORING_HOLES_WON) {
        if (PLR_HoledOut(0)) {
            gPlayers[0].modepoints[GM_GetCurrentHoleIndex()] = 1;
            gPlayers[0].matchwins++;
        }
        if (PLR_HoledOut(1)) {
            gPlayers[1].modepoints[GM_GetCurrentHoleIndex()] = 1;
            gPlayers[1].matchwins++;
        }
    }
}

// Mode 7: keeps both players' points as they stand after the hole. What a hole gained or lost is the
// difference from the hole before.
void SpeedGolfPoints_EndHole(void) {
    gPlayers[0].nSGHoleScore[GM_GetCurrentHoleIndex()] = gPlayers[0].nSGPoints;
    gPlayers[1].nSGHoleScore[GM_GetCurrentHoleIndex()] = gPlayers[1].nSGPoints;
}

// The end of modes 7 and 8. Mode 7, scored by strokes, always counts as a game won in the player's EA
// Sports Bio, since two play it; the time totals go nowhere. Mode 8 does nothing here.
void SpeedGolf_EndGame(void) {
    if (gpGame->nScoringType == GM_SCORING_STROKES) {
        SpeedGolf_GetTotalTimeScore(0);
        if (gNumPlayersSetUp > 1) {
            SpeedGolf_GetTotalTimeScore(1);
        }
        if (gNumPlayersSetUp == 1) {
            if (gPlayers[0].nSGPoints > 0) {
                EASBio_SetCurrentGameWon(1);
            }
        } else {
            EASBio_SetCurrentGameWon(1);
        }
    }
}

// A hole's seconds plus 30 a stroke. The scorecard and mode 8's prize count 3 a stroke instead.
static s32 SpeedGolf_GetHoleTimeScore(int nPlayer, int nHole) {
    return gPlayers[nPlayer].timetaken[nHole] + gPlayers[nPlayer].strokes[nHole] * 30;
}

s32 SpeedGolf_GetTotalTimeScore(int nPlayer) {
    int nHole;
    s32 nTotal = 0;
    for (nHole = 0; nHole < 18; nHole++) {
        nTotal += SpeedGolf_GetHoleTimeScore(nPlayer, nHole);
    }
    return nTotal;
}

// A frame of the wait between the shot and the run: 1 while it lasts, 0 on the frame the run starts, -1 on
// every frame after that.
static s32 SpeedGolf_TickRunDelay(int nPlayer) {
    if (gPlayers[nPlayer].nRunDelay != -1) {
        gPlayers[nPlayer].nRunDelay--;
    }
    if (gPlayers[nPlayer].nRunDelay <= 0) {
        return gPlayers[nPlayer].nRunDelay;
    }
    return 1;
}

static void SpeedGolf_ResetRunDelay(int nPlayer) {
    gPlayers[nPlayer].nRunDelay = 59;
}

// A hole starts in modes 6, 7 and 8: every golfer goes into the countdown.
void SpeedGolf_StartHole(void) {
    int i;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        PLAYER(i)->uSGFlags = 0;
        PLAYER(i)->uSGEventFlags = 0;
        Character_AlignShotWithTarget(i, 1, 1);
        CharacterState_SetSKAState(PLAYER(i)->pCharacterAnim, CHARANIM_PRESHOT);
        Emotion_UpdatePlayerEmotion(i);
        GOLFERSTATE_Set(GS_SPEED_GOLF_COUNTDOWN, i);
    }
}

// The countdown before a hole begins (GS_SPEED_GOLF_COUNTDOWN), 74 frames: the golfer stands over the ball
// with the first shot planned, and the HUD shows "ready". The event list starts again.
static void SpeedGolf_CountdownInit(int nPlayer) {
    int nView;
    int i;
    if (nPlayer == 0) {
        gPlayers[nPlayer].nUISlot = GUI_VIEW_PLAYER1;
    } else {
        gPlayers[nPlayer].nUISlot = GUI_VIEW_PLAYER2;
    }
    SpeedGolf_ShowBallDirection(gPlayers[nPlayer].nUISlot, SGBALLDIR_AHEAD);
    SpeedGolf_ShowRunTip(gPlayers[nPlayer].nUISlot, SGRUNTIP_NONE);
    SpeedGolf_ShowStopBallPrompt(gPlayers[nPlayer].nUISlot, 0);
    gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_HOLE_OVER;
    if (gSpeedGolfFirstHoleTips) {
        gPlayers[nPlayer].uSGFlags |= PLAYER_SG_RUN_TIP1 | PLAYER_SG_RUN_TIP2;
    } else if (gSpeedGolfSecondHoleTip) {
        gPlayers[nPlayer].uSGFlags |= PLAYER_SG_RUN_TIP3;
    }
    GM_MovePlayerToBall(nPlayer);
    AIBrain_InitialSetup(nPlayer, 1);
    for (i = 0; i < 2; i++) {
        ViewController_SetActivePlayerNumber(gPlayers[nPlayer].viewControllerID[i], nPlayer);
    }
    Character_PrepareForRendering(nPlayer);
    Character_AlignShotWithTarget(nPlayer, 1, 1);
    CharacterState_ResetSKAState(gPlayers[nPlayer].pCharacterAnim);
    CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_ADDRESS);
    Emotion_UpdatePlayerEmotion(nPlayer);
    CameraController_ResetCameraState(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]));
    nView = gPlayers[nPlayer].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SWING, nPlayer, nView);
    gPlayers[nPlayer].nSGTimer = 74;
    gPlayers[nPlayer].uSGFlags |= PLAYER_SG_COUNTDOWN;
    SpeedGolf_ShowReady();
    GameModeSkillZoneTimed_SetHudClock(SPEED_GOLF_CLOCK_READY);
    if (gPlayers[nPlayer].nUISlot == GUI_VIEW_PLAYER1) {
        GUI_ShowTogglePlayer1UI(1);
    } else {
        GUI_ShowTogglePlayer2UI(1);
    }
    SpeedGolf_SendHoleStarted(gPlayers[nPlayer].nUISlot, 1);
    GUI_UpdateSplitScreenShot(gPlayers[nPlayer].nUISlot, 1);
    GUI_ToggleTargetInfo(gPlayers[nPlayer].nUISlot, 0);
    gPlayers[nPlayer].uSGFlags &= ~(PLAYER_SG_SHOT_PUT_OFF | PLAYER_SG_RUNNING);
    SpeedGolf_ShowPoints(gPlayers[nPlayer].nUISlot, gPlayers[nPlayer].nSGPoints, 1);
    gSpeedGolfEventLogCount = 0;
}

// A frame of the countdown. At the end every golfer can play; the HUD's clock and "go", the commentary and
// the events are for both players at once, so player 0 alone sends them.
static void SpeedGolf_CountdownUpdate(int nPlayer) {
    gPlayers[nPlayer].nSGTimer--;
    if (gPlayers[nPlayer].nSGTimer == 59 && nPlayer == 0) {
        SpeedGolf_StartComment(0x27, COMMENT_PLAY_NOW);
    }
    if (gPlayers[nPlayer].nSGTimer <= 0) {
        if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_COUNTDOWN) {
            if (nPlayer == 0) {
                SpeedGolf_ShowGo();
                GameModeSkillZoneTimed_SetHudClock(SPEED_GOLF_CLOCK_GO);
                SpeedGolf_StartComment(0x26, COMMENT_PLAY_NOW);
                EVENT_Trigger(nPlayer, kEventID_SpeedgolfGo, 0, 0);
            }
            gPlayers[nPlayer].nSGTimer = 44;
            gPlayers[nPlayer].uSGFlags ^= PLAYER_SG_COUNTDOWN | PLAYER_SG_GO;
            GOLFERSTATE_Set(GS_SHOT_SETUP, nPlayer);
            GUI_ToggleTargetInfo(gPlayers[nPlayer].nUISlot, 1);
        }
    } else if (nPlayer == 0) {
        if (!(gPlayers[nPlayer].uSGFlags & PLAYER_SG_READY_SENT)) {
            gPlayers[nPlayer].uSGFlags |= PLAYER_SG_READY_SENT;
            EVENT_Trigger(nPlayer, kEventID_SpeedgolfReady, 0, 0);
        }
    }
}

static void SpeedGolf_CountdownExit(int nPlayer) {
}

// Mode 7, every frame of the swing state: forgets the countdown once its "go" has had 44 of them.
void SpeedGolfPoints_ClearStartFlags(int nPlayer) {
    gPlayers[nPlayer].nSGTimer--;
    if (gPlayers[nPlayer].nSGTimer <= 0 && (gPlayers[nPlayer].uSGFlags & PLAYER_SG_GO)) {
        gPlayers[nPlayer].uSGFlags &= ~(PLAYER_SG_COUNTDOWN | PLAYER_SG_GO);
    }
}

// Speed golf's GS_SIMULATE begins, as the ball leaves: the run starts 59 frames later.
static void SpeedGolf_RunInit(int nPlayer) {
    Player* pPlayer = &gPlayers[nPlayer];
    Mem_cpy(&pPlayer->estimatedBall, &pPlayer->ball, sizeof(Ball));
    pPlayer->estimatedBall.nPlayer = -1;
    Emotion_PostBallEvent(nPlayer, BALLEMOTIONEVENT_HIT);
    Emotion_ResetSuspenseMeter(nPlayer);
    SpeedGolf_ResetRunDelay(nPlayer);
    gPlayers[nPlayer].nUnreadRunStartLie = gPlayers[nPlayer].ball.nLie;
}

static void SpeedGolf_PlayEventComment(int nEvent) {
    u16 nLine = gSpeedGolfEventComments[nEvent];
    if (nEvent >= SGEVENT_NUM_COMMENTS || nLine == 0xFFFF) {
        return;
    }
    SpeedGolf_StartComment(nLine, COMMENT_PLAY_IF_IDLE);
}

// Mode 7: gives player nPlayer an event (SGEVENT_*), whose points come from the other player, or go to them
// for a penalty. A player left with none loses the game: the other gets the points of both, and the hole is
// over for the two of them (GS_SPEED_GOLF_HOLE_OVER). Once the game is decided only SGEVENT_GAME_LOST and
// SGEVENT_GAME_WON count. The HUD, the event list and the commentary follow, but not for a penalty that
// loses the game.
static void SpeedGolf_TradeEventPoints(int nPlayer, int nEvent) {
    int nOther;
    s32 nPoints;
    if ((!(gPlayers[nPlayer].uSGFlags & PLAYER_SG_GAME_DECIDED) || nEvent == SGEVENT_GAME_LOST ||
         nEvent == SGEVENT_GAME_WON) &&
        nEvent <= SGEVENT_NUM) {
        if (nEvent == SGEVENT_FEWER_STROKES) {
            gSpeedGolfHoleWinEvents++;
        }
        if (nEvent == SGEVENT_BACK_TO_TEE) {
            GUI_ToggleTargetInfo(gPlayers[nPlayer].nUISlot, 1);
        }
        nOther = nPlayer ? 0 : 1;
        nPoints = gSpeedGolfEvents[nEvent].nPoints;
        gPlayers[nPlayer].uSGEventFlags |= gSpeedGolfEvents[nEvent].uFlags;
        gPlayers[nPlayer].nSGPoints += nPoints;
        if (gPlayers[nPlayer].nSGPoints <= 0 && !(gPlayers[nPlayer].uSGFlags & PLAYER_SG_GAME_OVER) &&
            !(gPlayers[nPlayer].uSGFlags & PLAYER_SG_LOST)) {
            gPlayers[nPlayer].nSGPoints = 0;
            gPlayers[nOther].nSGPoints = 2 * PLAYER_SG_START_POINTS;
            gPlayers[nPlayer].uSGFlags |= PLAYER_SG_GAME_ENDING | PLAYER_SG_LOST;
            gPlayers[nOther].uSGFlags |= PLAYER_SG_WON | PLAYER_SG_GAME_ENDING;
            if ((s8)GOLFERSTATE_GetCurrentState(nOther) != GS_SPEED_GOLF_HOLE_OVER) {
                GOLFERSTATE_Set(GS_SPEED_GOLF_HOLE_OVER, (u8)nOther);
            }
            if ((s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_SPEED_GOLF_HOLE_OVER) {
                GOLFERSTATE_Set(GS_SPEED_GOLF_HOLE_OVER, (u8)nPlayer);
            }
        } else {
            SpeedGolf_ShowPoints(gPlayers[nPlayer].nUISlot, gPlayers[nPlayer].nSGPoints, 0);
            SpeedGolf_ShowEvent(gPlayers[nPlayer].nUISlot, nEvent, nPoints);
            gSpeedGolfEventLog[gSpeedGolfEventLogCount].nEvent = nEvent;
            gSpeedGolfEventLog[gSpeedGolfEventLogCount].nPlayer = nPlayer;
            if (++gSpeedGolfEventLogCount >= 100) {
                gSpeedGolfEventLogCount = 0;
            }
            SpeedGolf_PlayEventComment(nEvent);
            if (nPoints != 0) {
                gPlayers[nOther].nSGPoints -= nPoints;
                SpeedGolf_ShowPoints(gPlayers[nOther].nUISlot, gPlayers[nOther].nSGPoints, 0);
                if (gPlayers[nOther].nSGPoints <= 0) {
                    if (!(gPlayers[nOther].uSGFlags & PLAYER_SG_GAME_DECIDED) &&
                        !(gPlayers[nOther].uSGFlags & PLAYER_SG_LOST)) {
                        gPlayers[nOther].nSGPoints = 0;
                        gPlayers[nPlayer].nSGPoints = 2 * PLAYER_SG_START_POINTS;
                        gPlayers[nOther].uSGFlags |= PLAYER_SG_GAME_ENDING | PLAYER_SG_LOST;
                        gPlayers[nPlayer].uSGFlags |= PLAYER_SG_WON | PLAYER_SG_GAME_ENDING;
                        if ((s8)GOLFERSTATE_GetCurrentState(nOther) != GS_SPEED_GOLF_HOLE_OVER) {
                            GOLFERSTATE_Set(GS_SPEED_GOLF_HOLE_OVER, (u8)nOther);
                        }
                        if ((s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_SPEED_GOLF_HOLE_OVER) {
                            GOLFERSTATE_Set(GS_SPEED_GOLF_HOLE_OVER, (u8)nPlayer);
                        }
                    }
                }
            }
        }
    }
}

// The ball has stopped or gone out of bounds: counts the stroke. Returns 1 when the ball is played where it
// is. One given a penalty (GM_CheckForBallOOB) is dropped or put back, and the golfer plays it at once; in
// mode 7 it costs points too, and the golfer has to run to it when the other player went back to the shot
// state in the same frame.
// In mode 7 the first drive of a hole to stay in play is measured, as is a replay's; the longest on a par 4
// or 5 earns points. A PLAYER_SG_SHOT_PUT_OFF left over from before the shot sends the golfer straight to
// the ball, with nothing counted.
static u8 SpeedGolf_OnBallAtRest(int nPlayer) {
    int nOther;
    f32 fDist;
    const TGD_MaterialInfo* pSurf;
    int nStrokes;
    int nOtherStrokes;
    f32 fX;
    f32 fZ;
    f32 fDeltaX;
    f32 fDeltaZ;
    if (gSpeedGolfCanSwitchToShot && (gPlayers[nPlayer].uSGFlags & PLAYER_SG_SHOT_PUT_OFF)) {
        gSpeedGolfCanSwitchToShot = 0;
        gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_SHOT_PUT_OFF;
        GOLFERSTATE_Switch(GS_PRE_SHOT, nPlayer);
        return 0;
    }
    if (GM_GetModeType() != GM_SpeedGolfPoints_mode) {
        GM_PlayerAddStroke(nPlayer);
        if (GM_CheckForBallOOB(nPlayer)) {
            pSurf = Ter_GetSupportingWorldMaterial(gPlayers[nPlayer].ball.pCourse,
                                                   gPlayers[nPlayer].ball.vPos);
            if (pSurf != NULL && pSurf->lieID == SURFCLASS_WATER_e) {
                GM_ReplaceLateralHazardBall(nPlayer);
                gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_RUNNING;
            } else {
                gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_RUNNING;
                GM_ReplaceOOBBall(nPlayer);
            }
            SpeedGolf_ShowBallDirection(gPlayers[nPlayer].nUISlot, SGBALLDIR_AHEAD);
            SpeedGolf_ShowRunTip(gPlayers[nPlayer].nUISlot, SGRUNTIP_NONE);
            SpeedGolf_ShowStopBallPrompt(gPlayers[nPlayer].nUISlot, 0);
            GOLFERSTATE_Switch(GS_PRE_SHOT, nPlayer);
            return 0;
        }
        return 1;
    }
    nOther = nPlayer ? 0 : 1;
    GM_PlayerAddStroke(nPlayer);
    nStrokes = gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()];
    nOtherStrokes = gPlayers[nOther].strokes[GM_GetCurrentHoleIndex()];
    if (GM_CheckForBallOOB(nPlayer)) {
        pSurf = Ter_GetSupportingWorldMaterial(gPlayers[nPlayer].ball.pCourse, gPlayers[nPlayer].ball.vPos);
        if (pSurf != NULL && pSurf->lieID == SURFCLASS_WATER_e) {
            if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_REPLAY_HOLED) {
                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_REPLAY_WATER);
            } else {
                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_WATER);
            }
            GM_ReplaceLateralHazardBall(nPlayer);
            gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_RUNNING;
            gPlayers[nPlayer].uSGFlags |= PLAYER_SG_WAS_IN_WATER;
        } else {
            if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_REPLAY_HOLED) {
                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_REPLAY_OUT_OF_BOUNDS);
            } else {
                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_OUT_OF_BOUNDS);
            }
            gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_RUNNING;
            GM_ReplaceOOBBall(nPlayer);
        }
        SpeedGolf_ShowBallDirection(gPlayers[nPlayer].nUISlot, SGBALLDIR_AHEAD);
        SpeedGolf_ShowRunTip(gPlayers[nPlayer].nUISlot, SGRUNTIP_NONE);
        SpeedGolf_ShowStopBallPrompt(gPlayers[nPlayer].nUISlot, 0);
        if (gSpeedGolfCanSwitchToShot) {
            GOLFERSTATE_Switch(GS_PRE_SHOT, nPlayer);
            gSpeedGolfCanSwitchToShot = 0;
        } else {
            gPlayers[nPlayer].uSGFlags |= PLAYER_SG_SHOT_PUT_OFF;
        }
        return 0;
    }
    fX = gPlayers[nPlayer].Pos[0];
    fZ = gPlayers[nPlayer].Pos[2];
    if (fX == gPlayers[nPlayer].TeePosn[0] && fZ == gPlayers[nPlayer].TeePosn[2]) {
        fDeltaX = gPlayers[nPlayer].ball.vPos[0] - fX;
        fDeltaZ = gPlayers[nPlayer].ball.vPos[2] - fZ;
        fDist = Math_Sqrt(fDeltaX * fDeltaX + fDeltaZ * fDeltaZ);
        if (!(gPlayers[nPlayer].uSGFlags & PLAYER_SG_DRIVE_MEASURED)) {
            gPlayers[nPlayer].fDriveLength = fDist;
            gPlayers[nPlayer].uSGFlags |= PLAYER_SG_DRIVE_MEASURED;
            if (gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] == 1) {
                if ((gPlayers[nOther].uSGFlags & PLAYER_SG_DRIVE_MEASURED) && GM_GetCurrentHolePar() > 3) {
                    if (gPlayers[nPlayer].fDriveLength > gPlayers[nOther].fDriveLength) {
                        SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_LONGEST_DRIVE);
                    } else if (gPlayers[nPlayer].fDriveLength < gPlayers[nOther].fDriveLength) {
                        SpeedGolf_TradeEventPoints(nOther, SGEVENT_LONGEST_DRIVE);
                    }
                }
            }
        } else if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_FINISHED) {
            if (gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] == gPlayers[nPlayer].nSGHoleOutStrokes
                + 1 &&
                GM_GetCurrentHolePar() > 3) {
                if (gPlayers[nOther].uSGEventFlags & SGEVENT_DRIVE_FLAGS) {
                    if (fDist > gPlayers[nOther].fDriveLength) {
                        gPlayers[nOther].uSGEventFlags &= ~SGEVENT_DRIVE_FLAGS;
                        SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_REPLAY_LONGEST_DRIVE);
                        gPlayers[nPlayer].fDriveLength = fDist;
                    }
                } else if (fDist > gPlayers[nPlayer].fDriveLength) {
                    SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_REPLAY_LONGER_DRIVE);
                    gPlayers[nPlayer].fDriveLength = fDist;
                }
            }
        }
    }
    return 1;
}

// Mode 7: the events of holing out in nStrokes (on a replay, its own strokes). A hole in one earns both its
// own event and, when the player already had one on this hole, SGEVENT_SECOND_HOLE_IN_ONE. Par or better
// after sand, or after a drop out of water, is a recovery besides.
static void SpeedGolfPoints_ScoreHoleResult(int nPlayer, int nStrokes) {
    int nPar;
    int nUnder;
    nPar = GM_GetCurrentHolePar();
    nUnder = nPar - nStrokes;
    if (nUnder >= 0 && (gPlayers[nPlayer].uSGFlags & (PLAYER_SG_WAS_IN_SAND | PLAYER_SG_WAS_IN_WATER))) {
        SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_RECOVERY);
    }
    gPlayers[nPlayer].uSGFlags &= ~(PLAYER_SG_WAS_IN_SAND | PLAYER_SG_WAS_IN_WATER);
    if (nStrokes == 1) {
        if (nPar == 3) {
            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_HOLE_IN_ONE_PAR3);
        } else {
            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_HOLE_IN_ONE);
        }
        if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_HOLE_IN_ONE) {
            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_SECOND_HOLE_IN_ONE);
        } else {
            gPlayers[nPlayer].uSGFlags |= PLAYER_SG_HOLE_IN_ONE;
        }
    } else if (nUnder >= 0) {
        switch (nUnder) {
        case 0:
            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_PAR);
            break;
        case 1:
            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_BIRDIE);
            break;
        case 2:
            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_EAGLE);
            break;
        case 3:
            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_ALBATROSS);
            break;
        }
    }
}

// Mode 7: meant to give an event for a long holed shot: a putt of 20 feet or more, or any other shot of 10
// yards or more, with a bigger one from 60. SpeedGolf_GroundDistance answers 0, so none is ever given.
static void SpeedGolfPoints_ScoreHoledShotLength(int nPlayer, int nOther) {
    f32 fDist = SpeedGolf_GroundDistance(gPlayers[nPlayer].PreShotBallPos, gPlayers[nPlayer].ball.vPos);
    if (gPlayers[nPlayer].club == CLUB_PUTTER_e) {
        if (fDist >= 20.0f / 3.0f) {
            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_LONG_PUTT);
        }
    } else if (fDist >= 10.0f) {
        if (fDist >= 60.0f) {
            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_LONGER_SHOT);
        } else {
            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_LONG_SHOT);
        }
    }
}

// Meant as the distance from pA to pB on the ground (x and z), but pB is taken from itself: always 0.
static f32 SpeedGolf_GroundDistance(f32* pA, f32* pB) {
    f32 vDelta[4];
    SpeedGolf_Vec4Sub(pB, pB, vDelta);
    return Math_Sqrt(vDelta[0] * vDelta[0] + vDelta[2] * vDelta[2]);
}

// A human's sticks during the run, each -1..1 with the middle quarter dead: the main stick moves the runner
// (the placement point), the C stick turns the run's heading and tilts the camera.
static void SpeedGolf_ReadSticks(int nPlayer) {
    Controller_StickInfo* pStickInfo = Input_sGetStickInfo(gPlayers[nPlayer].Controller);
    if (pStickInfo) {
        if (pStickInfo->nStickY < 96.0f) {
            gPlayers[nPlayer].BPZdistanceTargetMomentum = (96.0f - pStickInfo->nStickY) / 96.0f;
        } else if (pStickInfo->nStickY > 160.0f) {
            gPlayers[nPlayer].BPZdistanceTargetMomentum = (160.0f - pStickInfo->nStickY) / 96.0f;
        } else {
            gPlayers[nPlayer].BPZdistanceTargetMomentum = 0.0f;
        }
        if (pStickInfo->nStickX < 96.0f) {
            gPlayers[nPlayer].BPXdistanceTargetMomentum = (96.0f - pStickInfo->nStickX) / 96.0f;
        } else if (pStickInfo->nStickX > 160.0f) {
            gPlayers[nPlayer].BPXdistanceTargetMomentum = (160.0f - pStickInfo->nStickX) / 96.0f;
        } else {
            gPlayers[nPlayer].BPXdistanceTargetMomentum = 0.0f;
        }
        if (pStickInfo->nSubStickX < 96.0f) {
            gPlayers[nPlayer].BProtationTargetMomentum = -((96.0f - pStickInfo->nSubStickX) / 96.0f);
        } else if (pStickInfo->nSubStickX > 160.0f) {
            gPlayers[nPlayer].BProtationTargetMomentum = -((160.0f - pStickInfo->nSubStickX) / 96.0f);
        } else {
            gPlayers[nPlayer].BProtationTargetMomentum = 0.0f;
        }
        if (pStickInfo->nSubStickY < 96.0f) {
            gPlayers[nPlayer].BProtationX = -(96.0f - pStickInfo->nSubStickY) / 96.0f;
        } else if (pStickInfo->nSubStickY > 160.0f) {
            gPlayers[nPlayer].BProtationX = -(160.0f - pStickInfo->nSubStickY) / 96.0f;
        } else {
            gPlayers[nPlayer].BProtationX = 0.0f;
        }
    }
}

// A frame of a human's run, until both players are done with the hole in mode 7: the sticks, the tips and
// the pace. The D-pad's events do nothing here, as PlaceBall_MoveLeft and the others ignore it during a run.
// The tip for standing still comes up at once as the run starts on the round's first hole, if the runner
// does, and then after 179 frames without the stick; moving takes it down. The first and second hole have
// one more each, up for 239 frames once the runner moves.
// Each press of INPUT_RUN_PACE raises the pace; on any other frame it falls, faster in mode 7 once the
// button has been let be for gSpeedGolfPaceIdleTime: nRunPaceIdleFrames only counts there.
static void SpeedGolf_UpdateHumanRun(int nPlayer) {
    f32 fStep;
    if (!SpeedGolfPoints_HoleFinished(nPlayer, 1)) {
        SpeedGolf_ReadSticks(nPlayer);
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_PLACE_BALL_LEFT, 1)) {
            EVENT_Trigger(nPlayer, kEventID_PlaceBallRotateLeft, 0, -1);
        } else if (Input_ReadControlPad(gPlayers[nPlayer].Controller)
                   & Input_uiMap(INPUT_PLACE_BALL_RIGHT, 1)) {
            EVENT_Trigger(nPlayer, kEventID_PlaceBallRotateRight, 0, -1);
        }
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_PLACE_BALL_FORWARD, 1)) {
            EVENT_Trigger(nPlayer, kEventID_PlaceBallMoveTargetForward, 0, -1);
        } else if (Input_ReadControlPad(gPlayers[nPlayer].Controller)
                   & Input_uiMap(INPUT_PLACE_BALL_BACK, 1)) {
            EVENT_Trigger(nPlayer, kEventID_PlaceBallMoveTargetBack, 0, -1);
        }
        if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_RUN_TIP1) {
            gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_RUN_TIP1;
            if (gPlayers[nPlayer].BPXdistanceTargetMomentum != 0.0f
                || gPlayers[nPlayer].BPZdistanceTargetMomentum != 0.0f) {
                gPlayers[nPlayer].nSGTimer = 179;
            } else {
                SpeedGolf_ShowRunTip(gPlayers[nPlayer].nUISlot, SGRUNTIP_STANDING);
            }
        } else if (gPlayers[nPlayer].uSGFlags & (PLAYER_SG_RUN_TIP2 | PLAYER_SG_RUN_TIP3)) {
            if (gPlayers[nPlayer].BPXdistanceTargetMomentum != 0.0f
                || gPlayers[nPlayer].BPZdistanceTargetMomentum != 0.0f) {
                if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_RUN_TIP2) {
                    SpeedGolf_ShowRunTip(gPlayers[nPlayer].nUISlot, SGRUNTIP_FIRST_HOLE);
                    gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_RUN_TIP2;
                } else {
                    SpeedGolf_ShowRunTip(gPlayers[nPlayer].nUISlot, SGRUNTIP_SECOND_HOLE);
                    gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_RUN_TIP3;
                }
                gPlayers[nPlayer].uSGFlags |= PLAYER_SG_RUN_TIP_TIMED;
                gPlayers[nPlayer].nSGTimer = 239;
            }
        } else if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_RUN_TIP_TIMED) {
            gPlayers[nPlayer].nSGTimer--;
            if (gPlayers[nPlayer].nSGTimer == 0) {
                SpeedGolf_ShowRunTip(gPlayers[nPlayer].nUISlot, SGRUNTIP_NONE);
                gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_RUN_TIP_TIMED;
            }
        } else if (gPlayers[nPlayer].BPXdistanceTargetMomentum != 0.0f
                   || gPlayers[nPlayer].BPZdistanceTargetMomentum != 0.0f) {
            gPlayers[nPlayer].nSGTimer = 179;
            SpeedGolf_ShowRunTip(gPlayers[nPlayer].nUISlot, SGRUNTIP_NONE);
        } else {
            gPlayers[nPlayer].nSGTimer--;
            if (gPlayers[nPlayer].nSGTimer == 0) {
                SpeedGolf_ShowRunTip(gPlayers[nPlayer].nUISlot, SGRUNTIP_STANDING);
            }
        }
        fStep = FRAME_RATE / 60.0f * (FRAME_RATE * gSession.fFrameTime);
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_RUN_PACE, 0)) {
            gPlayers[nPlayer].fRunPace += gSpeedGolfPaceBoost;
            gPlayers[nPlayer].nRunPaceIdleFrames = 0;
        } else if (gPlayers[nPlayer].nRunPaceIdleFrames > (s32)(FRAME_RATE * gSpeedGolfPaceIdleTime)) {
            gPlayers[nPlayer].fRunPace -= gSpeedGolfPaceIdleDecay * fStep;
        } else {
            gPlayers[nPlayer].fRunPace -= gSpeedGolfPaceDecay * fStep;
        }
    }
}

// A frame of a CPU golfer's run: it steers for the ball by pushing sideways, and turns the heading too when
// the ball is more than a degree off it. It pushes forward less the further off the ball is, a quarter of
// that from 45 degrees, and eases off both pushes within 5.6 yards of the ball. An error between 1 and 15
// degrees counts as three times as much. The pace is pumped up to a level set by the golfer's speed
// attribute: at 100, half way from gSpeedGolfPaceMin to gSpeedGolfPaceMax.
static void SpeedGolf_UpdateCpuRun(Player* pPlayer) {
    f32 vToBall[4];
    f32 fAngle;
    f32 fDistSq;
    f32 fAngleOff;
    f32 fScale;
    f32 fPaceMin;
    SpeedGolf_Vec4Sub(pPlayer->ball.vPos, pPlayer->BPtargetPos, vToBall);
    fDistSq = vToBall[0] * vToBall[0] + vToBall[2] * vToBall[2];
    LLMath_Normalize3(vToBall, vToBall);
    fAngle = pPlayer->BProtation - atan2f(vToBall[2], vToBall[0]) - PI / 2.0f;
    while (fAngle < -PI) {
        fAngle += TWOPI;
    }
    while (fAngle > PI) {
        fAngle -= TWOPI;
    }
    fAngleOff = fabsf(fAngle);
    if (fAngleOff > DEG(1.0f) && fAngleOff < DEG(15.0f)) {
        fAngleOff *= 3.0f;
        fAngle *= 3.0f;
    }
    fScale = (PI - fAngleOff) / PI;
    pPlayer->BPZdistanceTargetMomentum = fScale;
    if (fAngleOff >= PI / 4.0f) {
        pPlayer->BPZdistanceTargetMomentum *= 0.25f;
    }
    pPlayer->BPXdistanceTargetMomentum = (1.0f / PI) * fAngle;
    if (fDistSq < 31.25f) {
        pPlayer->BPZdistanceTargetMomentum *= fDistSq / 31.25f;
        pPlayer->BPXdistanceTargetMomentum *= fDistSq / 31.25f;
    }
    if (fAngleOff > DEG(2.0f)) {
        pPlayer->BPZdistanceTargetMomentum *= fScale;
        pPlayer->BPXdistanceTargetMomentum *= fScale;
        pPlayer->BProtationTargetMomentum = (1.0f / PI) * -fAngle;
    } else {
        pPlayer->BProtationTargetMomentum = 0.0f;
    }
    fPaceMin = gSpeedGolfPaceMin;
    if (pPlayer->fRunPace < (gSpeedGolfPaceMax - fPaceMin) *
                            (0.5f * (0.01f * PLR_GetStat(pPlayer, ATTR_SPEED, ATTR_TOTAL))) + fPaceMin) {
        pPlayer->fRunPace += gSpeedGolfPaceBoost;
    }
}

// A frame of speed golf's GS_SIMULATE: the ball flies and comes to rest, where its stroke is counted and
// mode 7's points are given, while the golfer, once SpeedGolf_TickRunDelay's wait is over, runs to it in
// first person. Within 5 yards of the ball at rest the golfer plays the next shot; within 5 yards of a
// moving ball a human can stop it where it could last be dropped, with INPUT_DROP_BALL.
static void SpeedGolf_RunUpdate(int nPlayer) {
    Player* pPlayer = &gPlayers[nPlayer];
    int nOther = nPlayer ? 0 : 1;
    f32 vStart[4];
    f32 vToBall[4];
    f32 vToPin[4];
    int nStrokes;
    int nPar;
    int nDiff;
    int nView;
    int nDir;
    TGD_TerrainInfo* pHole;
    f32 fDist;
    f32 fRunnerDist;
    f32 fAngle;
    f32 fAheadLeft;
    f32 fAheadRight;
    Ball* pBall;
    f32* pTarget;
    if (GM_GetModeType() == GM_SpeedGolfPoints_mode) {
        if (!(gPlayers[nPlayer].uSGEventFlags & SGEVENT_FLAG(SGEVENT_FIRST_SHOT)) &&
            !(gPlayers[nOther].uSGEventFlags & SGEVENT_FLAG(SGEVENT_FIRST_SHOT))) {
            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_FIRST_SHOT);
        }
        if (pPlayer->TeePosn[0] == pPlayer->ball.vPos[0] && pPlayer->TeePosn[2] == pPlayer->ball.vPos[2] &&
            (pPlayer->uSGFlags & PLAYER_SG_FINISHED)) {
            if (gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] == gPlayers[nPlayer].nSGHoleOutStrokes &&
                !(gPlayers[nPlayer].uSGEventFlags & SGEVENT_FLAG(SGEVENT_REPLAY_FIRST_SHOT))) {
                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_REPLAY_FIRST_SHOT);
            }
        }
    }
    GM_SimulateBallMovement(nPlayer);
    if (gPlayers[nPlayer].ball.nState == PHYSICS_BALLSTATE_BallDead_e) {
    } else if (gPlayers[nPlayer].ball.nState == PHYSICS_BALLSTATE_BallWaiting_e ||
               gPlayers[nPlayer].ball.nState == PHYSICS_BALLSTATE_BallOutOfBounds_e) {
        if (!SpeedGolf_OnBallAtRest(nPlayer)) {
            if (GM_GetModeType() == GM_SpeedGolfPoints_mode &&
                (s8)GOLFERSTATE_GetCurrentState(nOther) == GS_SPEED_GOLF_HOLE_OVER) {
                GOLFERSTATE_Set(GS_SPEED_GOLF_HOLE_OVER, (u8)nPlayer);
            }
            return;
        }
        nStrokes = gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()];
        if (gPlayers[nPlayer].ball.nLie == LIE_INCUP_e) {
            if (GM_GetModeType() == GM_SpeedGolfPoints_mode) {
                SpeedGolfPoints_ScoreHoledShotLength(nPlayer, nOther);
                nStrokes = gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()];
                if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_FINISHED) {
                    // the replay, which ends the hole for both players
                    gPlayers[nPlayer].uSGFlags |= PLAYER_SG_REPLAY_HOLED;
                    if (!(gPlayers[nOther].uSGFlags & PLAYER_SG_FINISHED)) {
                        SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_REPLAY_HOLED);
                    }
                    SpeedGolfPoints_ScoreHoleResult(nPlayer, nStrokes - gPlayers[nPlayer].nSGHoleOutStrokes);
                } else {
                    gPlayers[nPlayer].uSGFlags |= PLAYER_SG_FINISHED;
                    gPlayers[nPlayer].nSGPointsTimer = 59;
                    gPlayers[nPlayer].uSGFlags |= PLAYER_SG_TAKING_POINTS;
                    gPlayers[nPlayer].nSGHoleOutStrokes = nStrokes;
                    SpeedGolfPoints_ScoreHoleResult(nPlayer, nStrokes);
                    if (gPlayers[nOther].uSGFlags & PLAYER_SG_FINISHED) {
                        if (nStrokes < gPlayers[nOther].nSGHoleOutStrokes) {
                            if (!(gPlayers[nPlayer].uSGEventFlags & SGEVENT_FLAG(SGEVENT_FEWER_STROKES))) {
                                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_FEWER_STROKES);
                            }
                        } else if (nStrokes > gPlayers[nOther].nSGHoleOutStrokes) {
                            if (!(gPlayers[nOther].uSGEventFlags & SGEVENT_FLAG(SGEVENT_FEWER_STROKES))) {
                                SpeedGolf_TradeEventPoints(nOther, SGEVENT_FEWER_STROKES);
                            }
                        }
                    } else if (nStrokes <= gPlayers[nOther].strokes[GM_GetCurrentHoleIndex()]) {
                        if (!(gPlayers[nPlayer].uSGEventFlags & SGEVENT_FLAG(SGEVENT_FEWER_STROKES))) {
                            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_FEWER_STROKES);
                        }
                    }
                }
                if ((gPlayers[nOther].uSGFlags & PLAYER_SG_FINISHED) ||
                    (gPlayers[nPlayer].uSGFlags & PLAYER_SG_REPLAY_HOLED)) {
                    GOLFERSTATE_Set(GS_SPEED_GOLF_HOLE_OVER, (u8)nPlayer);
                    // a ball still moving comes to rest first
                    if (gPlayers[nOther].ball.nState != PHYSICS_BALLSTATE_BallFlying_e &&
                        gPlayers[nOther].ball.nState != PHYSICS_BALLSTATE_BallRollingAndSlipping_e &&
                        gPlayers[nOther].ball.nState != PHYSICS_BALLSTATE_BallPureRolling_e) {
                        GOLFERSTATE_Set(GS_SPEED_GOLF_HOLE_OVER, (u8)nOther);
                    }
                    return;
                }
                if (!(gPlayers[nPlayer].uSGEventFlags & SGEVENT_FLAG(SGEVENT_HOLED_FIRST))) {
                    SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_HOLED_FIRST);
                }
                // back to the tee for the replay
                pHole = Ter_GetTGD();
                Physics_InitBall(&pPlayer->ball, &pHole->tee[gSession.nTeeSet[nPlayer]].x, nPlayer);
                LLMath_CopyVec(&pHole->tee[gSession.nTeeSet[nPlayer]].x, pPlayer->Pos);
                LLMath_CopyVec(&pHole->tee[gSession.nTeeSet[nPlayer]].x, pPlayer->TeePosn);
                gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_RUNNING;
                if (gSpeedGolfCanSwitchToShot) {
                    GOLFERSTATE_Switch(GS_PRE_SHOT, nPlayer);
                    gSpeedGolfCanSwitchToShot = 0;
                } else {
                    gPlayers[nPlayer].uSGFlags |= PLAYER_SG_SHOT_PUT_OFF;
                }
            } else {
                GameModeSkillZoneTimed_SetHudClock(SPEED_GOLF_CLOCK_DONE);
                PlayNow_RequestTimer(nPlayer);
                GOLFERSTATE_Switch(GS_IN_THE_HOLE, nPlayer);
                if (gSpeedGolfFirstHoleTips) {
                    gSpeedGolfFirstHoleTips = 0;
                    gSpeedGolfSecondHoleTip = 1;
                } else {
                    gSpeedGolfSecondHoleTip = 0;
                }
            }
        } else {
            // this player will need more strokes than the other did
            if (!(gPlayers[nPlayer].uSGFlags & PLAYER_SG_FINISHED) &&
                (gPlayers[nOther].uSGFlags & PLAYER_SG_FINISHED)) {
                if (nStrokes >= gPlayers[nOther].nSGHoleOutStrokes
                    && !(gPlayers[nOther].uSGEventFlags & SGEVENT_FLAG(SGEVENT_FEWER_STROKES))) {
                    SpeedGolf_TradeEventPoints(nOther, SGEVENT_FEWER_STROKES);
                }
            }
            pBall = &pPlayer->ball;
            if (!Ter_PointInOOBNetwork(pBall->vPos)) {
                gPlayers[nPlayer].ball.nState = PHYSICS_BALLSTATE_BallOutOfBounds_e;
            }
            // only in mode 6, where SpeedGolf_OnBallAtRest lets such a ball through at the stroke limit
            if (gPlayers[nPlayer].ball.nState == PHYSICS_BALLSTATE_BallOutOfBounds_e) {
                GM_ReplaceOOBBall(nPlayer);
                if (gSpeedGolfCanSwitchToShot) {
                    GOLFERSTATE_Switch(GS_PRE_SHOT, nPlayer);
                    gSpeedGolfCanSwitchToShot = 0;
                } else {
                    gPlayers[nPlayer].uSGFlags |= PLAYER_SG_SHOT_PUT_OFF;
                }
            } else {
                gPlayers[nPlayer].ball.nState = PHYSICS_BALLSTATE_BallDead_e;
                Mem_cpy(&pPlayer->estimatedBall, pBall, sizeof(Ball));
                nPar = GM_GetCurrentHolePar();
                if (gPlayers[nPlayer].ball.nLie == LIE_GREEN_e) {
                    if (GM_GetModeType() == GM_SpeedGolfPoints_mode) {
                        fDist = SpeedGolf_GroundDistance(pPlayer->PreShotBallPos, pBall->vPos);
                        // never given: both distances are 0 (SpeedGolf_GroundDistance)
                        if (SpeedGolf_GroundDistance(pBall->vPos, gpGame->pPinPos) <= 1.0f &&
                            fDist >= 20.0f) {
                            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_LONG_APPROACH);
                        }
                        if (!(gPlayers[nPlayer].uSGFlags & PLAYER_SG_REACHED_GREEN)) {
                            gPlayers[nPlayer].uSGFlags |= PLAYER_SG_REACHED_GREEN;
                            gPlayers[nPlayer].nSGGreenStrokes =
                                    gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()];
                            if (!(gPlayers[nOther].uSGFlags & PLAYER_SG_REACHED_GREEN)) {
                                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_GREEN_FIRST);
                            }
                            SpeedGolf_Vec4Sub(pPlayer->ball.vPos, gpGame->pPinPos, vToPin);
                            pPlayer->fSGPinDistance =
                                    Math_Sqrt(vToPin[0] * vToPin[0] + vToPin[2] * vToPin[2]);
                            nDiff = nPar - 2 - gPlayers[nPlayer].nSGGreenStrokes;
                            if (nDiff == 0) {
                                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_GREEN_IN_REGULATION);
                            } else if (nDiff > 0) {
                                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_GREEN_UNDER_REGULATION);
                            }
                            if ((gPlayers[nOther].uSGEventFlags & SGEVENT_GREEN_FLAGS) && nDiff >= 0) {
                                if (gPlayers[nOther].fSGPinDistance > gPlayers[nPlayer].fSGPinDistance) {
                                    SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_NEARER_PIN);
                                } else if (gPlayers[nOther].fSGPinDistance
                                           < gPlayers[nPlayer].fSGPinDistance) {
                                    SpeedGolf_TradeEventPoints(nOther, SGEVENT_NEARER_PIN);
                                }
                            }
                        } else if ((gPlayers[nPlayer].uSGFlags & PLAYER_SG_FINISHED) &&
                                   !(gPlayers[nPlayer].uSGFlags & PLAYER_SG_REPLAY_REACHED_GREEN)) {
                            gPlayers[nPlayer].uSGFlags |= PLAYER_SG_REPLAY_REACHED_GREEN;
                            SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_REPLAY_GREEN);
                            nDiff = nPar - 2 - (gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] -
                                                gPlayers[nPlayer].nSGHoleOutStrokes);
                            if (nDiff == 0) {
                                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_GREEN_IN_REGULATION);
                            } else if (nDiff > 0) {
                                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_GREEN_UNDER_REGULATION);
                            }
                            if ((gPlayers[nOther].uSGEventFlags & SGEVENT_GREEN_FLAGS) && nDiff >= 0) {
                                SpeedGolf_Vec4Sub(pPlayer->ball.vPos, gpGame->pPinPos, vToPin);
                                fDist = Math_Sqrt(vToPin[0] * vToPin[0] + vToPin[2] * vToPin[2]);
                                if (gPlayers[nPlayer].uSGEventFlags & SGEVENT_PIN_FLAGS) {
                                    if (fDist < gPlayers[nPlayer].fSGPinDistance) {
                                        SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_REPLAY_NEARER_OWN);
                                        gPlayers[nPlayer].fSGPinDistance = fDist;
                                    }
                                } else if (gPlayers[nOther].uSGEventFlags & SGEVENT_PIN_FLAGS) {
                                    if (fDist < gPlayers[nOther].fSGPinDistance) {
                                        SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_REPLAY_NEARER_PIN);
                                        gPlayers[nPlayer].fSGPinDistance = fDist;
                                        gPlayers[nOther].uSGEventFlags &= ~SGEVENT_PIN_FLAGS;
                                    }
                                } else {
                                    SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_NEARER_PIN);
                                    gPlayers[nPlayer].fSGPinDistance = fDist;
                                }
                            }
                        }
                    }
                } else if (GM_GetModeType() == GM_SpeedGolfPoints_mode &&
                           (gPlayers[nPlayer].ball.nLie == LIE_SAND_HIGH_e ||
                            gPlayers[nPlayer].ball.nLie == LIE_SAND_MEDIUM_e ||
                            gPlayers[nPlayer].ball.nLie == LIE_SAND_DEEP_e)) {
                    if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_REPLAY_HOLED) {
                        SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_REPLAY_SAND);
                    } else {
                        SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_SAND);
                    }
                    gPlayers[nPlayer].uSGFlags |= PLAYER_SG_WAS_IN_SAND;
                }
            }
        }
        if (GM_GetModeType() == GM_SpeedGolfPoints_mode &&
            (s8)GOLFERSTATE_GetCurrentState(nOther) == GS_SPEED_GOLF_HOLE_OVER) {
            if ((s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_SPEED_GOLF_HOLE_OVER) {
                GOLFERSTATE_Set(GS_SPEED_GOLF_HOLE_OVER, (u8)nPlayer);
            }
            return;
        }
    } else {
        SW_vUpdateSwing(nPlayer);
    }
    switch (SpeedGolf_TickRunDelay(nPlayer)) {
    case 1:
        break;
    case 0:
        // the run starts from where the shot was played, facing the ball
        LLMath_CopyVec(pPlayer->Pos, vStart);
        PlaceBall_Set(nPlayer, vStart);
        PlaceBall_SetupTarget(nPlayer);
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SPEED_GOLF_RUN,
                                       nPlayer, nView);
        gPlayers[nPlayer].uSGFlags |= PLAYER_SG_RUNNING;
        GUI_ToggleTargetInfo(gPlayers[nPlayer].nUISlot, 0);
        gPlayers[nPlayer].fRunPace = gSpeedGolfPaceMin;
        if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_RUN_TIP1) {
            gPlayers[nPlayer].nSGTimer = 59;
        } else {
            gPlayers[nPlayer].nSGTimer = 179;
        }
        SpeedGolf_Vec4Sub(pPlayer->ball.vPos, pPlayer->BPtargetPos, vToBall);
        LLMath_Normalize(vToBall, vToBall);
        gPlayers[nPlayer].BProtation = PI / 2.0f + atan2f(vToBall[2], vToBall[0]);
        break;
    case -1:
        if (PLR_IsAIPlayer(nPlayer)) {
            SpeedGolf_UpdateCpuRun(pPlayer);
        } else {
            SpeedGolf_UpdateHumanRun(nPlayer);
        }
        if (gPlayers[nPlayer].fRunPace < gSpeedGolfPaceMin) {
            gPlayers[nPlayer].fRunPace = gSpeedGolfPaceMin;
        }
        if (gPlayers[nPlayer].fRunPace > gSpeedGolfPaceMax) {
            gPlayers[nPlayer].fRunPace = gSpeedGolfPaceMax;
        }
        fDist = gPlayers[nPlayer].fRunPace;
        fDist *= 0.01f * PLR_GetStat(pPlayer, ATTR_SPEED, ATTR_TOTAL);
        PlaceBall_UpdateMomentums(nPlayer, fDist);
        pBall = &pPlayer->ball;
        pTarget = pPlayer->BPtargetPos;
        SpeedGolf_Vec4Sub(pBall->vPos, pTarget, vToBall);
        LLMath_Normalize(vToBall, vToBall);
        fAngle = gPlayers[nPlayer].BProtation - atan2f(vToBall[2], vToBall[0]) - PI / 2.0f;
        fAngle *= 180.0f / PI;
        if (gPlayers[nPlayer].nUISlot == GUI_VIEW_PLAYER1) {
            fAheadLeft = 40.0f;
            fAheadRight = 330.0f;
        } else {
            fAheadLeft = 30.0f;
            fAheadRight = 340.0f;
        }
        while (fAngle < 0.0f) {
            fAngle += 360.0f;
        }
        while (fAngle > 360.0f) {
            fAngle -= 360.0f;
        }
        if (fAngle <= fAheadLeft || fAngle >= fAheadRight) {
            nDir = SGBALLDIR_AHEAD;
        } else if (fAngle > fAheadLeft && fAngle < 135.0f) {
            nDir = SGBALLDIR_LEFT;
        } else if (fAngle < fAheadRight && fAngle > 225.0f) {
            nDir = SGBALLDIR_RIGHT;
        } else {
            nDir = SGBALLDIR_BEHIND;
        }
        SpeedGolf_ShowBallDirection(gPlayers[nPlayer].nUISlot, nDir);
        SpeedGolf_Vec4Sub(pBall->vPos, pTarget, vToBall);
        fRunnerDist = Math_Sqrt(vToBall[0] * vToBall[0] + vToBall[2] * vToBall[2]);
        // from the runner or the camera, whichever is nearer
        SpeedGolf_Vec4Sub(pBall->vPos,
                          RC_spGetRenderCtxCamera(
                                  ViewController_GetIndexedViewController(
                                          gPlayers[nPlayer].viewControllerID[0])
                                          ->pRenderContext)->mViewToWorld[3],
                          vToBall);
        fDist = MIN(fRunnerDist, (f32)Math_Sqrt(vToBall[0] * vToBall[0] + vToBall[2] * vToBall[2]));
        if (gPlayers[nPlayer].ball.nState == PHYSICS_BALLSTATE_BallDead_e) {
            if (fDist < 5.0f) {
                LLMath_CopyVec(pBall->vPos, pPlayer->Pos);
                gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_RUNNING;
                GUI_ToggleTargetInfo(gPlayers[nPlayer].nUISlot, 1);
                SpeedGolf_ShowBallDirection(gPlayers[nPlayer].nUISlot, SGBALLDIR_AHEAD);
                SpeedGolf_ShowRunTip(gPlayers[nPlayer].nUISlot, SGRUNTIP_NONE);
                SpeedGolf_ShowStopBallPrompt(gPlayers[nPlayer].nUISlot, 0);
                if (gSpeedGolfCanSwitchToShot || GM_GetModeType() != GM_SpeedGolfPoints_mode) {
                    GOLFERSTATE_Switch(GS_PRE_SHOT, nPlayer);
                    gSpeedGolfCanSwitchToShot = 0;
                } else {
                    gPlayers[nPlayer].uSGFlags |= PLAYER_SG_SHOT_PUT_OFF;
                }
            }
        } else if (fDist < 5.0f) {
            if (!PLR_IsAIPlayer(nPlayer)) {
                if (Input_ReadControlPad(gPlayers[nPlayer].Controller)
                    & Input_uiMap(INPUT_DROP_BALL, 0)) {
                    if (gPlayers[nPlayer].ball.nState != PHYSICS_BALLSTATE_BallWaiting_e) {
                        Physics_DropBall(pBall, gBallDropSpot[nPlayer]);
                        gPlayers[nPlayer].ball.nState = PHYSICS_BALLSTATE_BallWaiting_e;
                    }
                } else {
                    SpeedGolf_ShowStopBallPrompt(gPlayers[nPlayer].nUISlot, 1);
                }
            }
        } else {
            SpeedGolf_ShowStopBallPrompt(gPlayers[nPlayer].nUISlot, 0);
        }
        break;
    }
}

// Speed golf's GS_SIMULATE ends: the camera stays where it is.
static void SpeedGolf_RunExit(int nPlayer) {
    int nView = gPlayers[nPlayer].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_STILL, nPlayer, nView);
}

// Whether the player's pad has Start, X and Y all down; 0 for a player without a pad, such as a CPU golfer.
u8 SpeedGolf_IsStartXYHeld(int nPlayer) {
    int bDown;
    if ((PlayerCtrl_t)gPlayers[nPlayer].Controller >= PLR_CONTROLLER_NUM_LOCAL_CONTROLLERS) {
        return 0;
    }
    bDown = (Input_ReadControlPad(gPlayers[nPlayer].Controller) & PAD_BUTTON_START
             || Input_ReadControlPad(gPlayers[nPlayer].Controller) & PAD_BUTTON_START << 16) &&
            (Input_ReadControlPad(gPlayers[nPlayer].Controller) & PAD_BUTTON_X ||
             Input_ReadControlPad(gPlayers[nPlayer].Controller) & PAD_BUTTON_X << 16) &&
            (Input_ReadControlPad(gPlayers[nPlayer].Controller) & PAD_BUTTON_Y ||
             Input_ReadControlPad(gPlayers[nPlayer].Controller) & PAD_BUTTON_Y << 16);
    return bDown;
}

// Every unpaused frame of modes 7 and 8. INPUT_BACK_TO_TEE puts a human's ball back on the tee to play the
// hole again from there, its strokes still counted, while the ball lies off the tee, in bounds and not in
// the cup. In mode 8 that is free, whatever the golfer is doing. In mode 7 it costs the points of
// SGEVENT_BACK_TO_TEE, which the player must have to spare, and is not taken while the golfer sets up, aims
// or swings. Holding Start, X and Y blocks it.
// Mode 7 also passes points, every 60 frames, from a player still on the hole to one who has holed out, and
// stops all this once a player has run out of them.
static void SpeedGolf_UpdatePlayers(void) {
    PlayerNumber_t PlayerID;
    PlayerNumber_t nOther;
    int i;
    TGD_TerrainInfo* pHole;
    if (gSession.nPaused == 0) {
        if (GM_GetModeType() == GM_SpeedGolfPoints_mode) {
            PlayerID = PLR_1_e;
            nOther = PLR_2_e;
            if ((gPlayers[PlayerID].uSGFlags & PLAYER_SG_GAME_DECIDED) ||
                (gPlayers[nOther].uSGFlags & PLAYER_SG_GAME_DECIDED)) {
                return;
            }
            for (i = 0; i < 2; i++) {
                int nPlayer = PlayerID;
                if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_TAKING_POINTS) {
                    if (!(gPlayers[nOther].uSGFlags & PLAYER_SG_FINISHED)) {
                        gPlayers[nPlayer].nSGPointsTimer--;
                        if (gPlayers[nPlayer].nSGPointsTimer == 0) {
                            gPlayers[nPlayer].nSGPoints += SGPOINTS_PER_SECOND;
                            SpeedGolf_ShowPoints(gPlayers[nPlayer].nUISlot, gPlayers[nPlayer].nSGPoints, 0);
                            SpeedGolf_ShowPointsGain(gPlayers[nPlayer].nUISlot, SGPOINTS_PER_SECOND);
                            gPlayers[nOther].nSGPoints -= SGPOINTS_PER_SECOND;
                            SpeedGolf_ShowPoints(gPlayers[nOther].nUISlot, gPlayers[nOther].nSGPoints, 0);
                            gPlayers[nPlayer].nSGPointsTimer = 59;
                            if (gPlayers[nOther].nSGPoints <= 0 &&
                                !(gPlayers[nOther].uSGFlags & PLAYER_SG_GAME_DECIDED) &&
                                !(gPlayers[nOther].uSGFlags & PLAYER_SG_LOST)) {
                                gPlayers[nOther].nSGPoints = 0;
                                gPlayers[nPlayer].nSGPoints = 2 * PLAYER_SG_START_POINTS;
                                gPlayers[nOther].uSGFlags |= PLAYER_SG_GAME_ENDING | PLAYER_SG_LOST;
                                gPlayers[nPlayer].uSGFlags |= PLAYER_SG_WON | PLAYER_SG_GAME_ENDING;
                                GOLFERSTATE_Set(GS_SPEED_GOLF_HOLE_OVER, (u8)nOther);
                                GOLFERSTATE_Set(GS_SPEED_GOLF_HOLE_OVER, (u8)nPlayer);
                                return;
                            }
                        }
                    }
                }
                gPlayers[nPlayer].nRunPaceIdleFrames++;
                if (!PLR_IsAIPlayer(nPlayer) && !SpeedGolfPoints_HoleFinished(nPlayer, 1) &&
                    gSpeedGolfEvents[SGEVENT_BACK_TO_TEE].nPoints + gPlayers[nPlayer].nSGPoints > 0) {
                    if ((Input_ReadControlPad(gPlayers[nPlayer].Controller)
                         & Input_uiMap(INPUT_BACK_TO_TEE, 0)) &&
                        !SpeedGolf_IsStartXYHeld(nPlayer) &&
                        ((s8)GOLFERSTATE_GetCurrentState(nPlayer) == GS_SPEED_GOLF_RUN ||
                         (gPlayers[nPlayer].ball.nLie != LIE_TEE_e &&
                          gPlayers[nPlayer].ball.nLie != LIE_INCUP_e &&
                          gPlayers[nPlayer].ball.nLie != LIE_OUT_OF_BOUNDS_e &&
                          (s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_SHOT_SETUP &&
                          (s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_ELEVATOR &&
                          (s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_ZOOM &&
                          (s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_KNEE_CAM &&
                          (s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_SWING))) {
                        SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_BACK_TO_TEE);
                        pHole = Ter_GetTGD();
                        Physics_InitBall(&gPlayers[nPlayer].ball,
                                         &pHole->tee[gSession.nTeeSet[nPlayer]].x, nPlayer);
                        LLMath_CopyVec(&pHole->tee[gSession.nTeeSet[nPlayer]].x, gPlayers[nPlayer].Pos);
                        LLMath_CopyVec(&pHole->tee[gSession.nTeeSet[nPlayer]].x, gPlayers[nPlayer].TeePosn);
                        gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_RUNNING;
                        SpeedGolf_ShowBallDirection(gPlayers[nPlayer].nUISlot, SGBALLDIR_AHEAD);
                        SpeedGolf_ShowRunTip(gPlayers[nPlayer].nUISlot, SGRUNTIP_NONE);
                        SpeedGolf_ShowStopBallPrompt(gPlayers[nPlayer].nUISlot, 0);
                        GOLFERSTATE_Switch(GS_PRE_SHOT, nPlayer);
                        gSpeedGolfCanSwitchToShot = 0;
                    }
                }
                nOther = PLR_1_e;
                PlayerID = PLR_2_e;
            }
        } else if (GM_GetModeType() == GM_SpeedGolf_mode) {
            PlayerID = PLR_1_e;
            if ((Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_BACK_TO_TEE, 0))
                && !SpeedGolf_IsStartXYHeld(PlayerID) &&
                ((s8)GOLFERSTATE_GetCurrentState(PlayerID) == GS_SPEED_GOLF_RUN ||
                 (gPlayers[PlayerID].ball.nLie != LIE_TEE_e && gPlayers[PlayerID].ball.nLie != LIE_INCUP_e &&
                  gPlayers[PlayerID].ball.nLie != LIE_OUT_OF_BOUNDS_e))) {
                pHole = Ter_GetTGD();
                Physics_InitBall(&gPlayers[PlayerID].ball, &pHole->tee[gSession.nTeeSet[PlayerID]].x,
                                 PlayerID);
                LLMath_CopyVec(&pHole->tee[gSession.nTeeSet[PlayerID]].x, gPlayers[PlayerID].Pos);
                LLMath_CopyVec(&pHole->tee[gSession.nTeeSet[PlayerID]].x, gPlayers[PlayerID].TeePosn);
                gPlayers[PlayerID].uSGFlags &= ~PLAYER_SG_RUNNING;
                SpeedGolf_ShowBallDirection(gPlayers[PlayerID].nUISlot, SGBALLDIR_AHEAD);
                SpeedGolf_ShowRunTip(gPlayers[PlayerID].nUISlot, SGRUNTIP_NONE);
                SpeedGolf_ShowStopBallPrompt(gPlayers[PlayerID].nUISlot, 0);
                GOLFERSTATE_Switch(GS_PRE_SHOT, PlayerID);
            }
        }
        gSpeedGolfCanSwitchToShot = 1;
    }
}

// The player's hole is over (GS_SPEED_GOLF_HOLE_OVER begins; mode 7 alone uses it): the run's HUD goes, and
// the turn will end after 239 frames, once no commentary plays. From the round's second hole on, every hole
// so far is judged by who gained more points on it, and a run of wins, or a win after losses, earns an event
// and 119 frames more.
static void SpeedGolf_HoleOverInit(int nPlayer) {
    int aResult[18];
    int nCurHole;
    s32 nOther;
    int nHole;
    int nGain;
    int nOtherGain;
    int nWon;
    int nLost;
    nCurHole = GM_GetCurrentHoleIndex();
    nOther = nPlayer ? 0 : 1;
    // the tips are for both players, so player 0 alone moves them on
    if (nPlayer == 0) {
        if (gSpeedGolfFirstHoleTips) {
            gSpeedGolfFirstHoleTips = 0;
            gSpeedGolfSecondHoleTip = 1;
        } else {
            gSpeedGolfSecondHoleTip = 0;
        }
    }
    gPlayers[nPlayer].nSGTimer = 134;
    gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_RUNNING;
    SpeedGolf_ShowBallDirection(gPlayers[nPlayer].nUISlot, SGBALLDIR_AHEAD);
    SpeedGolf_ShowRunTip(gPlayers[nPlayer].nUISlot, SGRUNTIP_NONE);
    SpeedGolf_ShowStopBallPrompt(gPlayers[nPlayer].nUISlot, 0);
    SpeedGolf_ShowPoints(gPlayers[nPlayer].nUISlot, gPlayers[nPlayer].nSGPoints, 1);
    if (GM_GetModeType() == GM_SpeedGolfPoints_mode) {
        gPlayers[nPlayer].uSGFlags |= PLAYER_SG_HOLE_OVER;
        gPlayers[nPlayer].nSGTimer = 239;
        if (nCurHole != SpeedGolf_GetFirstSelectedHole()) {
            for (nHole = SpeedGolf_GetFirstSelectedHole(); nHole != -1;
                 nHole = SpeedGolf_GetNextSelectedHole(nHole)) {
                if (nHole == SpeedGolf_GetFirstSelectedHole()) {
                    nGain = gPlayers[nPlayer].nSGHoleScore[nHole] - PLAYER_SG_START_POINTS;
                    nOtherGain = gPlayers[nOther].nSGHoleScore[nHole] - PLAYER_SG_START_POINTS;
                } else if (nHole == nCurHole) {
                    nGain = gPlayers[nPlayer].nSGPoints
                            - gPlayers[nPlayer].nSGHoleScore[SpeedGolf_GetPrevSelectedHole(nHole)];
                    nOtherGain = gPlayers[nOther].nSGPoints
                            - gPlayers[nOther].nSGHoleScore[SpeedGolf_GetPrevSelectedHole(nHole)];
                } else {
                    nGain = gPlayers[nPlayer].nSGHoleScore[nHole]
                            - gPlayers[nPlayer].nSGHoleScore[SpeedGolf_GetPrevSelectedHole(nHole)];
                    nOtherGain = gPlayers[nOther].nSGHoleScore[nHole]
                            - gPlayers[nOther].nSGHoleScore[SpeedGolf_GetPrevSelectedHole(nHole)];
                }
                if (nGain > nOtherGain) {
                    aResult[nHole] = SGHOLE_WON;
                } else if (nGain == nOtherGain) {
                    aResult[nHole] = SGHOLE_HALVED;
                } else {
                    aResult[nHole] = SGHOLE_LOST;
                }
            }
            nWon = 0;
            for (nHole = nCurHole; nHole != -1; nHole = SpeedGolf_GetPrevSelectedHole(nHole)) {
                if (aResult[nHole] != SGHOLE_WON) break;
                nWon++;
            }
            if (nWon > 3) {
                gPlayers[nPlayer].uSGFlags |= PLAYER_SG_MORE_WINS;
            } else if (nWon == 3) {
                gPlayers[nPlayer].uSGFlags |= PLAYER_SG_THREE_WINS;
            } else if (nWon == 1) {
                if (nCurHole != 0) {
                    nLost = 0;
                    for (nHole = SpeedGolf_GetPrevSelectedHole(nCurHole); nHole != -1;
                         nHole = SpeedGolf_GetPrevSelectedHole(nHole)) {
                        if (aResult[nHole] != SGHOLE_LOST) break;
                        nLost++;
                    }
                }
                if (nLost > 2) {
                    gPlayers[nPlayer].uSGFlags |= PLAYER_SG_ENDED_LOSSES;
                }
            }
            if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_THREE_WINS) {
                gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_THREE_WINS;
                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_THREE_WINS);
                gPlayers[nPlayer].nSGTimer += 119;
            } else if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_MORE_WINS) {
                gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_MORE_WINS;
                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_MORE_WINS);
                gPlayers[nPlayer].nSGTimer += 119;
            } else if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_ENDED_LOSSES) {
                gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_ENDED_LOSSES;
                SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_ENDED_LOSSES);
                gPlayers[nPlayer].nSGTimer += 119;
            }
        }
    }
}

// Golfer state 26, update: a player whose points ran out (PLAYER_SG_LOST) gets SGEVENT_GAME_LOST, one who
// knocked the other out (PLAYER_SG_WON) SGEVENT_GAME_WON, each adding 119 frames to the wait. When the wait
// (nSGTimer) is over and no commentary line plays, PLAYER_SG_GAME_ENDING becomes PLAYER_SG_GAME_OVER
// (SpeedGolfPoints_GameFinished), the player has finished the hole and the turn ends (GM_EndOfGolferTurn);
// if the other player is not in state 26 and their ball is at rest, both are marked finished and the turn
// is ended again.
static void SpeedGolf_HoleOverUpdate(int nPlayer) {
    int nOther;
    if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_LOST) {
        SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_GAME_LOST);
        gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_LOST;
        gPlayers[nPlayer].nSGTimer += 119;
    } else if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_WON) {
        SpeedGolf_TradeEventPoints(nPlayer, SGEVENT_GAME_WON);
        gPlayers[nPlayer].uSGFlags &= ~PLAYER_SG_WON;
        gPlayers[nPlayer].nSGTimer += 119;
    }
    if (gPlayers[nPlayer].nSGTimer-- <= 0 && !Gaud_GetCommentStatus()) {
        if (gPlayers[nPlayer].uSGFlags & PLAYER_SG_GAME_ENDING) {
            gPlayers[nPlayer].uSGFlags ^= PLAYER_SG_GAME_DECIDED;
        }
        gPlayers[nPlayer].uSGFlags |= PLAYER_SG_FINISHED;
        GM_EndOfGolferTurn(nPlayer);
        nOther = nPlayer ? 0 : 1;
        if ((s8)GOLFERSTATE_GetCurrentState(nOther) != GS_SPEED_GOLF_HOLE_OVER
            && gPlayers[nOther].ball.nState == 0) {
            gPlayers[nOther].uSGFlags |= PLAYER_SG_FINISHED;
            gPlayers[nPlayer].uSGFlags |= PLAYER_SG_FINISHED;
            GM_EndOfGolferTurn(nPlayer);
        }
    }
}

// Golfer state 26 (the hole is over), exit: empty.
static void SpeedGolf_HoleOverExit(int nPlayer) {
}

// Whether the golfer is running to the ball (PLAYER_SG_RUNNING), in modes 7 and 8 only (0 in mode 6
// and every other mode). The main loop asks it.
s32 SpeedGolf_IsRunning(int nPlayer) {
    if (GM_GetModeType() == GM_SpeedGolfPoints_mode || GM_GetModeType() == GM_SpeedGolf_mode) {
        return gPlayers[nPlayer].uSGFlags & PLAYER_SG_RUNNING;
    }
    return 0;
}

// A hole's score for the scorecard (the UI's command). Mode 8:
// nSGHoleScore (seconds plus 3 a stroke), *pWon 0. Otherwise the points after the hole
// (nSGHoleScore), with *pWon 1 when the player gained points on it (PLAYER_SG_START_POINTS before the
// first selected hole); the current hole counts from nSGPoints once both have finished it, and before
// that returns nSGHoleScore as it stands with *pWon 0. A hole not selected: 0.
s32 SpeedGolf_GetHoleScore(int nPlayer, int nHole, s32* pWon) {
    int nCur = GM_GetCurrentHoleIndex();
    int nGain;
    if (GM_GetModeType() == GM_SpeedGolf_mode) {
        *pWon = 0;
    } else if (nHole == GM_GetCurrentHoleIndex() && !SpeedGolfPoints_HoleFinished(nPlayer, 1)) {
        *pWon = 0;
        return gPlayers[nPlayer].nSGHoleScore[nHole];
    } else if (gpGame->bHoleSelected[nHole]) {
        if (nHole == SpeedGolf_GetFirstSelectedHole()) {
            if (nCur == nHole) {
                nGain = gPlayers[nPlayer].nSGPoints - PLAYER_SG_START_POINTS;
            } else {
                nGain = gPlayers[nPlayer].nSGHoleScore[nHole] - PLAYER_SG_START_POINTS;
            }
        } else if (nHole == nCur) {
            nGain = gPlayers[nPlayer].nSGPoints
                    - gPlayers[nPlayer].nSGHoleScore[SpeedGolf_GetPrevSelectedHole(nHole)];
        } else {
            nGain = gPlayers[nPlayer].nSGHoleScore[nHole]
                    - gPlayers[nPlayer].nSGHoleScore[SpeedGolf_GetPrevSelectedHole(nHole)];
        }
        if (nGain > 0) {
            *pWon = 1;
        } else {
            *pWon = 0;
        }
    } else {
        *pWon = 0;
        return 0;
    }
    return gPlayers[nPlayer].nSGHoleScore[nHole];
}

// The two players' names ("User n" without a loaded profile) and points, for the UI. Returns
// which player gained points on the current hole: 0, 1, or -1 for neither.
s32 SpeedGolfPoints_GetNamesAndPoints(char* szName1, s32* pPoints1, char* szName2, s32* pPoints2) {
    s32 bWon;
    char sz[32];
    int nHole = GM_GetCurrentHoleIndex();
    int nProfile;
    nProfile = gPlayers[0].PlayerID;
    if (!gFEState.aLoaded[nProfile]) {
        sprintf(sz, "User %d", nProfile + 1);
        strcpy(szName1, sz);
    } else {
        strcpy(szName1, gpSaveData[nProfile].szName);
    }
    nProfile = gPlayers[1].PlayerID;
    if (!gFEState.aLoaded[nProfile]) {
        sprintf(sz, "User %d", nProfile + 1);
        strcpy(szName2, sz);
    } else {
        strcpy(szName2, gpSaveData[nProfile].szName);
    }
    *pPoints1 = gPlayers[0].nSGPoints;
    *pPoints2 = gPlayers[1].nSGPoints;
    SpeedGolf_GetHoleScore(0, nHole, &bWon);
    if (bWon) {
        return 0;
    }
    SpeedGolf_GetHoleScore(1, nHole, &bWon);
    return bWon ? 1 : -1;
}

// The pfnSetTimer of modes 6, 7 and 8 (a UI command passes the hole's time in frames): the current
// hole's seconds (nFrames / 60) go into timetaken, and seconds plus 3 a stroke into nSGHoleScore.
void SpeedGolf_SetHoleTime(int nPlayer, int nFrames) {
    int n = nFrames / 60;
    gPlayers[nPlayer].timetaken[GM_GetCurrentHoleIndex()] = n;
    n += gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] * 3;
    gPlayers[nPlayer].nSGHoleScore[GM_GetCurrentHoleIndex()] = n;
}

// The hole's time ran out (the UI's timer-out command; skill zone mode has its
// own): when both golfers are between shots (states 1 to 4 or 10), player 0's hole ends: the ball
// in the cup, PLAYER_SG_TIME_OUT (which SpeedGolf_HoleFinished ends the hole on), the clock stopped
// and its time asked for, and state 13.
void SpeedGolf_TimerOut(void) {
    PlayerNumber_t nPlayer = PLR_1_e;
    if (((s8)GOLFERSTATE_GetCurrentState(nPlayer) == GS_PRE_SHOT ||
         (s8)GOLFERSTATE_GetCurrentState(nPlayer) == GS_SHOT_SETUP ||
         (s8)GOLFERSTATE_GetCurrentState(nPlayer) == GS_ZOOM ||
         (s8)GOLFERSTATE_GetCurrentState(nPlayer) == GS_ELEVATOR ||
         (s8)GOLFERSTATE_GetCurrentState(nPlayer) == GS_SWING) &&
        ((s8)GOLFERSTATE_GetCurrentState(PLR_2_e) == GS_PRE_SHOT ||
         (s8)GOLFERSTATE_GetCurrentState(PLR_2_e) == GS_SHOT_SETUP ||
         (s8)GOLFERSTATE_GetCurrentState(PLR_2_e) == GS_ZOOM ||
         (s8)GOLFERSTATE_GetCurrentState(PLR_2_e) == GS_ELEVATOR ||
         (s8)GOLFERSTATE_GetCurrentState(PLR_2_e) == GS_SWING)) {
        gPlayers[nPlayer].ball.nLie = LIE_INCUP_e;
        gPlayers[nPlayer].uSGFlags |= PLAYER_SG_TIME_OUT;
        GameModeSkillZoneTimed_SetHudClock(SPEED_GOLF_CLOCK_DONE);
        PlayNow_RequestTimer(nPlayer);
        GOLFERSTATE_Switch(GS_IN_THE_HOLE, nPlayer);
    }
}

// The current course's three score limits for mode 8's prize (gSpeedGolfPrizeScores; 750, 675 and
// 600 on the first course): under the third wins 5000, under the second 2500, under the first 1000
// (SpeedGolf_GetWinner). A UI command shows them.
void SpeedGolf_GetPrizeScores(s32* pLimit1000, s32* pLimit2500, s32* pLimit5000) {
    *pLimit1000 = gSpeedGolfPrizeScores[gpGame->nCurCourse].nLimit1000;
    *pLimit2500 = gSpeedGolfPrizeScores[gpGame->nCurCourse].nLimit2500;
    *pLimit5000 = gSpeedGolfPrizeScores[gpGame->nCurCourse].nLimit5000;
}

// A hole on the solo scorecard: its seconds plus 3 per stroke.
static inline s32 SG_Score(s32 nSeconds, s32 nStrokes) {
    return nStrokes * 3 + nSeconds;
}

// The round's winner and prize (the UI's command), paid each time it is asked
// (GM_Earnings_AwardMoney and money.specialsMoneyThisCourse). Only for a full round (else -1 and
// *pMoney 0). Mode 8: player 0's total of time plus 3 a stroke over the selected holes before the
// current one and the current one, under the course's limits (SpeedGolf_GetPrizeScores), wins 5000,
// 2500 or 1000. Two players: whoever is ahead of PLAYER_SG_START_POINTS (by player 0's points) takes
// the margin, 4500 once the other has none left. Returns the winner (-1 for none) and the money in *pMoney.
s32 SpeedGolf_GetWinner(s32* pMoney) {
    s32 nLimit1000;
    s32 nLimit2500;
    s32 nLimit5000;
    int nHole;
    int n;
    int nWinner;
    int h;
    nHole = GM_GetCurrentHoleIndex();
    if (!GM_FullRoundOfGolf()) {
        *pMoney = 0;
        return -1;
    }
    if (GM_GetModeType() == GM_SpeedGolf_mode) {
        n = 0;
        for (h = 0; h < nHole; h++) {
            if (gpGame->bHoleSelected[h]) {
                n += SG_Score(gPlayers[0].timetaken[h], gPlayers[0].strokes[h]);
            }
        }
        n += SG_Score(gPlayers[0].timetaken[GM_GetCurrentHoleIndex()],
                      gPlayers[0].strokes[GM_GetCurrentHoleIndex()]);
        nWinner = 0;
        SpeedGolf_GetPrizeScores(&nLimit1000, &nLimit2500, &nLimit5000);
        if (n < nLimit5000) {
            n = 5000;
        } else if (n < nLimit2500) {
            n = 2500;
        } else if (n < nLimit1000) {
            n = 1000;
        } else {
            n = 0;
            nWinner = -1;
        }
        if (nWinner != -1) {
            GM_Earnings_AwardMoney(nWinner, n, NULL);
            gPlayers[nWinner].money.specialsMoneyThisCourse += n;
        }
    } else {
        n = gPlayers[0].nSGPoints - PLAYER_SG_START_POINTS;
        if (n > 0) {
            nWinner = 0;
        } else if (n < 0) {
            n = -n;
            nWinner = 1;
        } else {
            n = 0;
            nWinner = -1;
        }
        if (nWinner != -1) {
            if (n >= PLAYER_SG_START_POINTS) {
                n = 4500;
            }
            GM_Earnings_AwardMoney(nWinner, n, NULL);
            gPlayers[nWinner].money.specialsMoneyThisCourse += n;
        }
    }
    *pMoney = n;
    return nWinner;
}

// The solo total for the scorecard: nSGHoleScore (seconds plus 3 a stroke, SpeedGolf_SetHoleTime)
// of the selected holes before the current one, plus the current hole's score (SG_Score of its
// seconds and strokes); the current hole's seconds, strokes and score also go out through the
// pointers. szPlayer is not read: it is player 0.
s32 SpeedGolf_GetRoundScore(char* szPlayer, s32* pSeconds, s32* pStrokes, s32* pScore) {
    int nHole;
    int n;
    int h;
    nHole = GM_GetCurrentHoleIndex();
    n = 0;
    for (h = 0; h < nHole; h++) {
        if (gpGame->bHoleSelected[h]) {
            n += gPlayers[0].nSGHoleScore[h];
        }
    }
    *pStrokes = gPlayers[0].strokes[GM_GetCurrentHoleIndex()];
    *pSeconds = gPlayers[0].timetaken[GM_GetCurrentHoleIndex()];
    *pScore = SG_Score(*pSeconds, *pStrokes);
    n += *pScore;
    return n;
}

// The pfnUpdate of modes 7 and 8 (every frame of a round): SpeedGolf_UpdatePlayers.
void SpeedGolf_Update(void) {
    SpeedGolf_UpdatePlayers();
}

// The pfnRenderBallTarget of modes 6, 7 and 8 (GM_RenderBallTarget): the placement target is never
// drawn for the mode's sake.
u8 SpeedGolf_RenderBallTarget(int nPlayer) {
    return 0;
}

// The pfnCheckControllerPulled of modes 6, 7 and 8, which GM_CheckControllerPulled asks: 1 during
// the countdown (PLAYER_SG_COUNTDOWN) once under 71 frames are left, and otherwise unless player 0's
// view is in a colour fade (CameraController_IsFadeOn).
u8 SpeedGolf_CheckControllerPulled(void) {
    if (gPlayers[0].uSGFlags & PLAYER_SG_COUNTDOWN) {
        if (gPlayers[0].nSGTimer < 71) {
            return 1;
        }
    } else if (!CameraController_IsFadeOn(ViewController_GetCameraControl(gPlayers[0].viewControllerID[0]))) {
        return 1;
    }
    return 0;
}

// Game message 21: a player's points on the HUD, with the player's HUD slot (Player.nUISlot), the
// points (nSGPoints) and 1 as a hole starts or ends, 0 for a change.
static void SpeedGolf_ShowPoints(s32 nSlot, s32 nPoints, s32 bReset) {
    GameMsg_Send3Ints(GAMEMSG_SPEED_GOLF_POINTS, nSlot, nPoints, bReset);
}

// Tells a player's HUD (Player.nUISlot) that a hole starts; sent only then, always with 1.
static void SpeedGolf_SendHoleStarted(s32 nSlot, u8 bStarted) {
    GameMsg_Send2Ints(GAMEMSG_SPEED_GOLF_HOLE_STARTED, nSlot, bStarted);
}

// Game message 16 with 1: the countdown's "ready" as a hole starts (SpeedGolf_CountdownInit;
// SpeedGolf_ShowGo sends 2 when it ends).
static void SpeedGolf_ShowReady(void) {
    GameMsg_SendInt(GAMEMSG_SPEED_GOLF_COUNTDOWN, 1);
}

// Game message 44: the prompt to stop the ball (INPUT_DROP_BALL) for a HUD slot (Player.nUISlot): 1
// shows it while the runner is within 5 of a moving ball, 0 hides it.
static void SpeedGolf_ShowStopBallPrompt(s32 nSlot, s32 bShow) {
    GameMsg_Send2Ints(GAMEMSG_SPEED_GOLF_STOP_BALL, nSlot, bShow);
}

// Game message 41: the run's tip for a HUD slot (Player.nUISlot): 0 none, 1 after 179 frames
// without the stick, 2 and 3 the extra tips of the round's first and second hole
// (SpeedGolf_UpdateHumanRun).
static void SpeedGolf_ShowRunTip(s32 nSlot, s32 nTip) {
    GameMsg_Send2Ints(GAMEMSG_SPEED_GOLF_RUN_TIP, nSlot, nTip);
}

// Game message 37: where the ball is from the runner's heading, for a HUD slot (Player.nUISlot): 0
// ahead, 1 and 3 to either side, 2 behind (SpeedGolf_RunUpdate); 0 also when the run is not on.
static void SpeedGolf_ShowBallDirection(s32 nSlot, s32 nDir) {
    GameMsg_Send2Ints(GAMEMSG_SPEED_GOLF_BALL_DIRECTION, nSlot, nDir);
}

// Game message 16 with 2: "go" as the countdown ends (SpeedGolf_CountdownUpdate, with kEventID_SpeedgolfGo).
static void SpeedGolf_ShowGo(void) {
    GameMsg_SendInt(GAMEMSG_SPEED_GOLF_COUNTDOWN, 2);
}

// Game message 23: an event's popup for a HUD slot (Player.nUISlot), with the event (SGEVENT_*) and its
// points (SpeedGolf_TradeEventPoints).
static void SpeedGolf_ShowEvent(s32 nSlot, s32 nEvent, s32 nPoints) {
    GameMsg_Send3Ints(GAMEMSG_SPEED_GOLF_EVENT, nSlot, nEvent, nPoints);
}

// Game message 22: points gained, for a HUD slot (Player.nUISlot): the 5 a second a holed player
// takes from the one still playing (SpeedGolf_UpdatePlayers).
static void SpeedGolf_ShowPointsGain(s32 nSlot, s32 nPoints) {
    GameMsg_Send2Ints(GAMEMSG_SPEED_GOLF_POINTS_GAIN, nSlot, nPoints);
}

// Plays a line of commentary playlist 4 (speed golf's) through Gaud_StartComment: the line and
// Gaud_StartComment's third argument are passed on as given.
static void SpeedGolf_StartComment(s32 nLine, s32 a) {
    Gaud_StartComment(4, nLine, a);
}

// Four floats of pA less pB into pOut.
static asm void SpeedGolf_Vec4Sub(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 0, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 0, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 0, 0
    blr
}
