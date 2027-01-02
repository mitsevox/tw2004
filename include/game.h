// game.h: the round and the game modes: the current hole, the golfer states, and the game manager
// and game-mode code that more than one file calls. Players and golfers are in golfer.h, the ball
// in ball.h.

#ifndef GAME_H
#define GAME_H

#include "golfer.h"
#include "ball.h"
#include "game/save.h"          // SaveProfile, SaveRecords (ReplayBuffer)
#include "holeloader.h"

// ---- the round -------------------------------------------------------------------------------

extern s32 gCurrentPlayer;              // the player whose turn it is
extern u8  gSplitScreen;                // the split-screen choice (GM_SetSplitScreen); modes 6, 7, 8,
                                        // 22 and 26 put it back as they start

extern REPLAY_MOMENT_t gReplayData;     // the shot to replay or take back

#define NUM_COURSES 30
extern char* gCourseNames[NUM_COURSES]; // each course's name ("Pebble Beach", ...), by course number;
                                        // the menus show it (a replay's, a bio's course)

// What REPLAY_Save saves before a shot besides gReplayData, put back when the shot is replayed or
// taken back.
typedef struct ReplayBuffer {
    SaveProfile profile;        // 0x00000  the player's save profile
    SaveRecords records;        // 0x10600  the session's record tables
    // The display queues' counts (gNumRecordMessages and so on, below).
    s32  nNumRecordMessages;    // 0x1522C
    s32  nNumPrizeMessages;     // 0x15230
    s32  nNumTrophyMessages;    // 0x15234
    s32  nNumUnlockMessages;    // 0x15238
    s32  nNumGolferUnlockMessages;  // 0x1523C
    s32  nNumMovieMessages;     // 0x15240
    s32  nNumTourAwardMessages; // 0x15244
    s32  nNumMedalMessages;     // 0x15248
    s32  nNumQueue8Messages;    // 0x1524C
    s32  nNumQueue9Messages;    // 0x15250
    s32  nNumEventWonMessages;  // 0x15254
    s32  nNumLadderMessages;    // 0x15258
    u8   bUnreadRecording;      // 0x1525C  set when the stick starts a live shot's backswing,
                                //          cleared as the flight ends
    u8   unk1525D[3];
} ReplayBuffer;
LAYOUT_ASSERT(ReplayBuffer, 0x15260);

extern ReplayBuffer* gpReplayBuffer;

extern u8    gbResetButtonPressed;              // the reset button was pressed (OSGetResetButtonState)

// gomainloop.c
void GO_vOpenONCE(void);                // the once-only start-up of the systems that have one
void GO_vCloseONCE(void);
void GO_vLoadGlobals(void);             // stream the globals in on their own
void GO_vInitStartup(void);
void GO_vCloseStartup(void);
void GO_vInitFE(void);
void GO_vCloseFE(void);
void GO_vInitIG(void);
void GO_vCloseIG(void);
void GO_vRunMainLoop(void);
void GO_vMinimalMainLoop(void);         // what has to keep running inside a loop that waits
void GO_DrawGameTypeFrame(void);        // the frame of the current game type
void GO_RunViewResumeHooks(void);
void GO_RunViewSuspendHooks(void);
f32  Weather_GetRainStrength(void);     // how hard it rains; can pass 1

// Replay.c
void REPLAY_InitModule(void);
void REPLAY_CloseModule(void);
void REPLAY_Init(void);
void REPLAY_Save(int nPlayer);
void REPLAY_ResetController(int nPlayer, int controller);
void REPLAY_SaveSpin(int nPlayer, f32 forwardSpin, f32 sideSpin);
void REPLAY_GetSpin(int nPlayer, f32* forwardSpin, f32* sideSpin);
void REPLAY_Play(int nPlayer);
void REPLAY_Stop(void);
void REPLAY_Restore(int nPlayer);
void REPLAY_RecordStart(void);
void REPLAY_RecordStop(void);

void MA_vMain(s32 iArgc_p, char** chppArgv_p);  // GoEntry.c: the outer loop (main's arguments, unread)
void Signature_CheckFile(void);                 // GoSignature.c: waits for the disc's signature file
int  Game_GetCourse(void);
int  GM_GetCurrentHoleIndex(void);      // 0..17 in the round (ai_brain.c)
int  Game_CurrentPinSet(void);          // the current hole's pin position, 0..3 (AI_Core.c)

// ---- the golfer state engine (StateGolfer.c) ----------------------------------------------------
// Each player has a stack of golfer states (GolferState); the top one is the player's current
// state, and its update runs every frame.

// A row of sGolferStateEngineTable: a golfer state's callbacks, each given the player.
typedef struct GolferStateFunctionList_t {
    void (*pfnEnter)(int nPlayer);  // 0x00
    void (*pfnUpdate)(int nPlayer); // 0x04
    void (*pfnExit)(int nPlayer);   // 0x08
} GolferStateFunctionList_t;
LAYOUT_ASSERT(GolferStateFunctionList_t, 0xC);

// One row per golfer state (stateFunc.c); speed golf puts its own callbacks in rows 12 and 24..26
// while it runs (SpeedGolf_SetGolferStates) and takes them out after.
extern GolferStateFunctionList_t sGolferStateEngineTable[GS_NUM];

#define GOLFERSTATE_NUM_STACKS  5   // gGolferStacks: one per player slot
#define GOLFERSTATE_STACK_SIZE  5   // states one stack holds (GOLFERSTATE_Push does not check)

// One player's golfer state stack.
typedef struct GolferStack {
    s8   aStates[GOLFERSTATE_STACK_SIZE];   // 0x00  GolferState ids, bottom first
    s8   nTop;                              // 0x05  index of the current state, -1 when empty
} GolferStack;
LAYOUT_ASSERT(GolferStack, 0x6);

void        GOLFERSTATE_OpenONCE(void);
void        GOLFERSTATE_Update(void);
void        GOLFERSTATE_CloseONCE(void);
void        GOLFERSTATE_Kill(int PlayerID);
void        GOLFERSTATE_Push(s8 newState, int PlayerID);
void        GOLFERSTATE_Pop(int PlayerID);
void        GOLFERSTATE_Set(s8 newState, int PlayerID);
void        GOLFERSTATE_Switch(s8 newState, int PlayerID);
s8   GOLFERSTATE_GetCurrentState(int PlayerID);     // a GolferState, or -1 when the stack is empty
s8          GOLFERSTATE_GetPreviousState(int PlayerID);    // a GolferState, or -1
u8          GOLFERSTATE_IsFrozen(void);

// ---- the main state machine (statemain.c) -------------------------------------------------------
// One current state for the whole game, front end or in-game: no player argument and no stack.

// A row of gMainStateTable: a main state's callbacks.
typedef struct MainStateFunctionList_t {
    void (*pfnEnter)(void);     // 0x00
    void (*pfnUpdate)(void);    // 0x04
    void (*pfnExit)(void);      // 0x08
} MainStateFunctionList_t;
LAYOUT_ASSERT(MainStateFunctionList_t, 0xC);

// Main states, the rows of gMainStateTable.
enum {
    MAINSTATE_FRONTEND = 0,     // set as the front end starts (GO_vInitFE); no callbacks
    MAINSTATE_INGAME   = 1,     // set as a round starts (GO_vInitIG); its update runs the golfer states
    MAINSTATE_NUM      = 2      // table rows
};

extern MainStateFunctionList_t gMainStateTable[MAINSTATE_NUM];  // stateFunc.c

void STATEMAIN_OpenONCE(void);
void STATEMAIN_Update(void);
void STATEMAIN_CloseONCE(void);
void STATEMAIN_Set(s8 nState);          // MAINSTATE_*

u8   SW_vUpdateSwing(int nPlayer);          // the per-frame swing poll: the ball was struck
void SW_vInitSwing(int nPlayer);          // reset the player's swing
f32  SW_vGetShotPower(int nPlayer);          // the swing's shot power
void STATEFUNC_SimulateInit(int nPlayer);
void STATEFUNC_SimulateUpdate(int nPlayer);
void STATEFUNC_SimulateExit(int nPlayer);
void fn_80062B70(void);
void fn_80062B74(int nPlayer);
void fn_80062B78(int nPlayer);
void GUI_UpdateShotUIData(void);
void GUI_UpdateLieUIData(void);
void GUI_ToggleTargetInfo(int screen, u8 show);   // a player's target info (their nUISlot)
void fn_80062CB0(int a, u8 b);
void GUI_ShowReplayLogo(u8 show);
void GUI_HidePostShotUI(int PlayerID);
void GameMsg_Send2Ints(int nMsg, int nValue1, int nValue2);
void GameMsg_SendInt(int nMsg, int nValue);
void fn_80062B84(int a);

// The hole's weather (weather.c): a flag for each kind (0x8 is not used).
#define WEATHER_CLEAR  0x1
#define WEATHER_RAIN   0x2
#define WEATHER_UNUSED 0x4      // cleared with the others, never set
#define WEATHER_WINDY  0x10     // only weather.c tests it, and the effect it asks for is not made
#define WEATHER_NUM_KINDS 5

// The weather option (options.nWeather). The menu sets CLEAR, CHANGING or RAIN.
typedef enum WEATHER_e {
    WEATHER_OPTION_CLEAR = 0,
    WEATHER_OPTION_RANDOM = 1,      // picked anew each hole, by the course's odds
    WEATHER_OPTION_CHANGING = 2,    // picked by the course's odds and kept for several holes
    WEATHER_OPTION_RAIN = 3,
    WEATHER_OPTION_MODE_CLEAR = 4,  // clear, set by game modes while they run
    WEATHER_OPTION_UNUSED_5 = 5,    // } nothing sets these; they would pick no weather
    WEATHER_OPTION_UNUSED_6 = 6     // }
} WEATHER_e;

typedef struct WE_sWeatherMgr {
    u32 uFlags;                 // 0x00  WEATHER_*
    u32 uLastHoleFlags;         // 0x04  the last hole's uFlags
    s32 nSpellKind;             // 0x08  the picked weather: its flag is 1 << nSpellKind
    s32 nSpellLength;           // 0x0C  } changing weather: how many holes it lasts, and which of them
    s32 nSpellHole;             // 0x10  } this is, from 1
    u8  bNewRound;              // 0x14  no weather picked since the round began
    u8  unk15[3];
    f32 fStrength;              // 0x18  how hard it rains; Weather_ApplyFlags keeps it to
                                //       0.1..1 for the rain it starts
    u8  bForceRain;             // 0x1C  the next hole is rainy at fStrength (PlayNow_ForceWeather)
} WE_sWeatherMgr;
LAYOUT_ASSERT(WE_sWeatherMgr, 0x20);
extern WE_sWeatherMgr* gpWeatherMgr;

// How often a course has a kind of weather, and for how many holes changing weather keeps it: a
// random number from nMinHoles to nMaxHoles, rounded down.
typedef struct CourseWeather {
    f32 fShare;                 // 0x0  of the picks, 0..1
    s32 nMinHoles;              // 0x4
    s32 nMaxHoles;              // 0x8
} CourseWeather;
LAYOUT_ASSERT(CourseWeather, 0xC);

u8   Weather_IsRaining(void);           // whether the hole's weather has WEATHER_RAIN

// ---- the course table (CourseInfo.c) ---------------------------------------------------------

#define NUM_COURSE_DATA 21              // courses in the 'CRI ' table (course numbers 0..20)
#define NUM_COMPILATION_COURSES 7       // rows of the 'CMPS' table (CompilationCourseType_t)

// One hole of the course table (0x38 bytes).
typedef struct HoleData {
    s32  nPar;                  // 0x00
    s32  nHandicap;             // 0x04  the hole's handicap, its stroke index (the scorecard shows it
                                //       as the hole's rating)
    s32  nYardsTee3;            // 0x08  the hole's length in yards from each of the four tees, tee 3
    s32  nYardsTee2;            // 0x0C  down to tee 0
    s32  nYardsTee1;            // 0x10
    s32  nYardsTee0;            // 0x14
    s32  nWindDir;              // 0x18  the hole's own wind direction, 0..7 (gWindDirections); when it and
                                //       fWindSpeed are both 0 the hole has none and one is rolled
    u8   unk1C[0x2C - 0x1C];
    f32  fWindSpeed;            // 0x2C  the hole's own wind speed, in mph
    u8   unk30[4];
    u8   bSplitScreenLowDetail; // 0x34  drawn with less detail when two views share the screen
    u8   bDrivingSideGame;      // 0x35  can hold the longest-drive contest
    u8   unk36;
    u8   bCountsForDrivingStat; // 0x37  its drive counts for the PGA Tour's driving-distance stat
} HoleData;
LAYOUT_ASSERT(HoleData, 0x38);

// One course of the table (0x430 bytes), read from the disc's 'CRI ' chunk.
typedef struct CourseData {
    HoleData aHoles[18];        // 0x000
    struct {
        u8   unk0[4];
        s32  nPar;              // +0x4  the course's par from this tee set
        u8   unk8[8];
    } aTeeSets[4];              // 0x3F0
} CourseData;
LAYOUT_ASSERT(CourseData, 0x430);

// The rows of the compilation table: the rounds whose holes come from other courses.
typedef enum CompilationCourseType_t {
    COMPILATION_TIGERS_DREAM_18 = 0,    // course COURSE_TIGERS_DREAM_18
    COMPILATION_1 = 1,                  // COURSE_COMPILATION_1 .. COURSE_COMPILATION_6
    COMPILATION_2 = 2,
    COMPILATION_3 = 3,
    COMPILATION_4 = 4,
    COMPILATION_5 = 5,
    COMPILATION_6 = 6
} CompilationCourseType_t;

// One hole of a compilation course: the course it comes from and its number there (1-based).
typedef struct GM_CompilationCourseHole_t {
    u8   nCourse;
    u8   nHole;
} GM_CompilationCourseHole_t;

// A compilation course (0x24 bytes), one row of the 'CMPS' chunk: its 18 holes.
typedef struct GM_CompilationCourseData_t {
    GM_CompilationCourseHole_t aHoles[18];
} GM_CompilationCourseData_t;
LAYOUT_ASSERT(GM_CompilationCourseData_t, 0x24);

extern GM_CompilationCourseData_t gCompilationCourses[NUM_COMPILATION_COURSES];
extern CourseData gCourseInfo[NUM_COURSE_DATA];

void GM_CourseInfo_DeInit(void);
void GM_CourseInfo_RegisterStreamClients(void);
void GM_CourseInfo_UnRegisterStreamClients(void);
int  GM_GetHolePar(int course, int hole);           // hole (0-based) of a course of the table
int  GM_GetHoleIndexPar(int holeindex);             // the round's hole 0..17
int  GM_GetCurrentHolePar(void);
s32  GM_GetHoleIndexHandicap(int holeindex);
s32  GM_GetHoleIndexTeeDistance(int holeindex, int tee);
s32  GM_GetCurrentHoleTeeDistance(int tee);
int  GM_GetCurrentHolePrevailingWindDir(void);
f32  GM_GetCurrentHolePrevailingWindSpeed(void);
s32  GM_GetCurrentCourseTotalYardage(int tee);      // the round's 18 holes
s32  GM_GetCurrentCourseFront9Yardage(int tee);
s32  GM_GetCurrentCourseBack9Yardage(int tee);
s32  GM_GetCurrentCourseFront9Par(void);
s32  GM_GetCurrentCourseBack9Par(void);
s32  GM_GetTotalPar(int course, int tee);           // a course's par from a tee set
s32  GM_GetCurrentCourseTotalPar(s32 tee);          // the round's 18 holes; tee is not read
u8   GM_GetCurrentHoleSplitScreenLowDetail(void);
u8   GM_GetHoleIndexDrivingSideGame(int holeindex);
u8   GM_GetHoleIndexCountsForDrivingStat(int holeindex);
int  GM_CourseInfo_GetCompilationCourse(int compilationCourse, int holeIndex);
int  GM_CourseInfo_GetCompilationHole(int compilationCourse, int holeIndex);  // 1-based
int  GM_CurrentCourseTotalParXHoles(int par);       // how many of the round's 18 holes have that par
int  GM_CurrentCourseTotalPar4andPar5Holes(void);

// ---- the game manager ------------------------------------------------------------------------

// AnalysisUtilities.c: what a player's round and this shot come to
extern u8  gbTestingHoleEnd;    // the mode is asked whether the hole would be over if this ball dropped
// The next five are the defaults of gpGame's callbacks.
u8   GameAnalysis_IsPuttForLead(int playerID);
u8   GameAnalysis_IsPuttForWin(int playerID);
s32  GameAnalysis_GetCurrentEventLead(int playerID);
s32  GameAnalysis_GetPotentialEventLead(int playerID);
s32  GameAnalysis_GetPotentialHoleResult(int playerID);              // a GM_HoleResult_t

u8   GameAnalysis_IsPredictedBallRecord(int playerID);
u8   GameAnalysis_IsPredictedBallTrophy(int playerID);
u32  GameAnalysis_IsShotForRecord(int playerID);                     // a bit per HighScoreRecord
u32  GameAnalysis_IsShotForTrophyBall(int playerID);                 // a bit per trophy ball
int  GameAnalysis_GetPotentailRoundParScore(int playerID);
f32  GameAnalysis_GetCurrentDistanceToPin(PlayerNumber_t playerID);  // in yards
f32  GameAnalysis_GetInitialDistanceToPin(int playerID);             // from where the shot started
f32  GameAnalysis_GetEstimatedDistanceToPin(int playerID);           // from Player.estimatedBall
int  GameAnalysis_GetEstimatedLie(int playerID);                     // a SurfaceClass_t or -1
f32  GameAnalysis_GetCurrentBallFlightDistance(int playerID);        // the shot so far, in yards
int  GameAnalysis_NumBirdiesSoFarThisRound(int playerID, u8 includeCurrentHole, u8 onlyCompletedHoles);
int  GameAnalysis_NumEaglesSoFarThisRound(int playerID, u8 includeCurrentHole, u8 onlyCompletedHoles);
int  GameAnalysis_CurrentBirdieStreak(int playerID, u8 includeCurrentHole);
int  GameAnalysis_CurrentEagleStreak(int playerID, u8 includeCurrentHole);
f32  GameAnalysis_GetPuttBreakAngle(int PlayerID);                   // in radians
int  GameAnalysis_IsPuttFor(int playerID);
u8   GameAnalysis_LastHoleWasTied(void);
u32  GameAnalysis_GetInitialStartingLie(int PlayerID);               // a SurfaceClass_t
u8   GameAnalysis_CurrentShotGIR(int PlayerID, u8 underGIR, u8 predicted);
u8   GameAnalysis_GetFairwayDrive(int PlayerID);
#define RELATIVESCORE_HOLE_IN_ONE (-5)  // as relativeScore below: counts only holes in one, since no
                                        // score is 5 under par
int  GameAnalysis_CountTotalHoleScores(int PlayerID, int relativeScore);
int  GameAnalysis_CountBogeysOrWorse(int PlayerID);
int  GameAnalysis_CountStreakHoleScores(int PlayerID, int relativeScore);
int  GameAnalysis_CountTotalFairways(int PlayerID);
int  GameAnalysis_CountStreakFairways(int PlayerID);
int  GameAnalysis_CountTotalGIRs(int PlayerID, u8 onlyCompletedHoles);
int  GameAnalysis_CountStreakGIRs(int PlayerID);
int  GameAnalysis_CountTotalPutts(int PlayerID);
int  GameAnalysis_vGetPlayerWindDirection(int PlayerID);             // a SitDev_WindDirections_t
int  GameAnalysis_GetSidehillLie(int PlayerID);                      // in degrees

s32  GM_GetNumHolesInRound(void);                 // GameUICommands.c
int  GM_GetGolferRelativeCurrentScore(int nPlayer, u8 bCurrent);        // GameRound.c
// SitDevStateVector.c: what the game mode answers the situation scripts with
s32  GM_GetPotentialHoleResult(int PlayerID);   // gpGame->pfnGetPotentialHoleResult's answer
s32  GM_GetCurrentEventLead(int PlayerID);      // gpGame->pfnGetCurrentLead's answer
u8   GM_IsPlayoff(void);                        // gpGame->bInPlayoff
// Calendar.c: a date is its day number, 1 January 1900 being day 1.
typedef u16 CalendarDate;
#define CALENDARDATE_INVALID 0xFFFF   // the date of a tournament or event that does not exist
u8   IsLeapYear(u32 year);
s32  CalDate_GetDay(CalendarDate date);            // its day of the month, 1..31
u32  CalDate_GetMonth(CalendarDate date);          // its month, 1..12
void CalDate_SetMDY(CalendarDate* pDate, s32 month, s32 day, u32 year);   // make a date
void CalDate_GetMDY(CalendarDate* pDate, s32* pMonth, s32* pDay, s32* pYear);
void CalDate_AddDays(CalendarDate* pDate, s32 days);     // move a date on by days
s32  CalDate_GetDayOfWeek(CalendarDate* pDate);          // its weekday, 1 Sunday .. 7 Saturday
s32  DaysInMonth(u32 month, u32 year);                   // the days in a month
void CalDate_GetPrevMonth(s32 curMonth, s32 curYear, s32* prevMonth, s32* prevYear);  // the month before
void CalDate_GetNextMonth(s32 curMonth, s32 curYear, s32* nextMonth, s32* nextYear);  // the month after
void CalDate_ToString(CalendarDate date, char* s);       // a date as "month/day/year"
void CalDate_ToStringMD(CalendarDate date, char* s);     // a date as "month/day"
CalendarDate CalDate_GetToday(void);                     // today's date from the console clock
s32  GM_Earnings_TournamentPayout(int nTotal, int n, int nRow);  // Earnings.c: the prize for a finishing row
void GM_Earnings_AwardMoney(int nPlayer, int nMoney, CourseMoneyTracking* pMoney);   // pMoney may be NULL
int  GM_Earnings_GetStrokeWinnings(int nWinner, int nLoser, int nMargin, int* pPrize);
int  GM_Earnings_GetStrokeWinningsTeam(int nWinner, int nLoser, int nMargin, int* pPrize);
int  GM_Earnings_RateGolfer(int nPlayer);          // the player's earnings rating, 0..25
s32  GM_Earnings_ComputeBonusModifiers(s32 nPoints, int nPlayer, u8 bCourse, u8 bTee, u8 bHole,
                                       CourseMoneyTracking* pMoney);
int  GM_Earnings_ComputeTOURCardModifiers(int nReward, int nPlayer, CourseMoneyTracking* pMoney);
s32  Earnings_CheckShotAwards(int nPlayer, Ball* pBall, u8 b);   // one of GameEffects' GameBreaker checks
s32  Earnings_CheckPuttAwards(int nPlayer, Ball* pBall, u8 b);   // the same through
                                                                 // GM_Earnings_CheckPuttGoals (pBall unused)
u8   HighScoreRecords_CheckRecordGameSetting(int nKind);    // Earnings.c: whether records of a kind count now
void GM_Earnings_CheckShotGoals(int nPlayer, Ball* pBall, u8 bPreview);   // Earnings.c: the shot's check
void GM_Earnings_CheckPuttGoals(int nPlayer, u8 bPreview);                // the putt's
void GM_Earnings_CheckHoleGoals(int nPlayer, u8 bPreview, u8 bRoundOver); // the hole's
void GM_Earnings_PayRoundGoals(int nPlayer, u8 bRoundOver);               // the round's payout
s32  Earnings_GetNumAwards(void);                 // gNumAwards: the entries in the three lists below
s32  Earnings_GetShotAwardId(s32 i);                // gShotAwards[i]
s32  Earnings_GetPuttAwardId(s32 i);                // gPuttAwards[i]
s32  Earnings_GetHoleAwardId(s32 i);                // gHoleAwards[i]
int  HighScoreRecords_GetEndOfShotRecord(int nPlayer, Ball* pBall, int a, u8 bCountStroke, u8 bAll);
// The putt record check.
int  HighScoreRecords_GetEndOfHoleRecord(int nPlayer, Ball* pBall, int a, u8 bCountStroke, u8 bAll);
s32  GM_GetScoringType(void);                 // GameUICommands.c
s32  GM_GetNumHolesRemainingInRound(void);                 // GameUICommands.c: the round's holes left, the
                                                           // current one included
void IG_InitGameMessages(void);
u8   OnlineGolf_bIsOnlineGame(void);

// GameHoleContests.c: the longest drive, closest to the pin and hole in one contests

// HoleContest_GetWinnerShotKind's answers. In-game message 150 hands them to the UI.
enum {
    HOLECONTEST_SHOT_OTHER    = 0,
    HOLECONTEST_SHOT_HOLED    = 1,
    HOLECONTEST_SHOT_NEAR_PIN = 2,  // within a foot
};

u8    HoleContest_IsLongestDriveHole(void);
u8    HoleContest_IsClosestToPinHole(void);
u8    HoleContest_IsHoleInOneHole(void);
u8    HoleContest_IsCurrentPlayerOnTee(void);
u8    HoleContest_IsReadyToDecide(void);
void  HoleContest_InitForHole(void);
void  HoleContest_PlayerTookShot(int nPlayer);
void  HoleContest_PayWinner(void);
char* HoleContest_GetPlaceName(int nPlace);         // nPlace counts from 0
s32   HoleContest_GetPlaceDistance(int nPlace);     // yards or feet, by the contest; -1: no result
u8    HoleContest_IsWonThisRound(void);
s32   HoleContest_HasBeenWon(void);
s32   HoleContest_GetWinnerShotKind(void);          // HOLECONTEST_SHOT_*

// GameEffects.c: slow motion, the GameBreaker (letterbox), the heartbeat rumble.

#define GB_LETTERBOX_HEIGHT 0.15f   // of an open letterbox's bars, as a fraction of the screen

// How the GameBreaker that is up started (GameEffects.nGBType).
typedef enum GameBreakerType_e {
    GB_SCRIPTED = 0,            // before the shot, by a situation script or a target game
    GB_PREDICTED = 1            // while the ball flies, by a situation script
} GameBreakerType_e;

// What a scripted GameBreaker is for. Each has an entry on the special HUD (GUI_SPUD_GAMEBREAKER); the
// situation scripts can name others.
typedef enum GameBreakerTrigger_e {
    GB_TRIGGER_LOW_ROUND = 12,      // the course's lowest round
    GB_TRIGGER_PAR5_IN_TWO = 14,    // the green of a par 5 in two
    GB_TRIGGER_LONGEST_PUTT = 15,   // the course's longest putt
    GB_TRIGGER_LAST_CAPTURE = 17,   // the last target a player needs in the capture game
    GB_TRIGGER_LAST_IN_HORSE = 22,  // everyone else is out
    GB_TRIGGER_LAST_TARGET = 23,    // the last target to hit
    NUM_GB_TRIGGERS = 24
} GameBreakerTrigger_e;

typedef struct GameEffects {
    u8   bSlowMo;               // 0x00  super slow motion is on
    u8   unk1[3];
    f32  fSlowMo;               // 0x04  its rate (below 1 slows down)
    u8   unk8;
    u8   bSpeedyTime;           // 0x09  double speed for fSpeedyTime seconds (nothing sets it)
    u8   unkA[2];
    f32  fSpeedyTime;           // 0x0C
    u8   bDoubleTime;           // 0x10  the game runs at double speed
    u8   bHalfTime;             // 0x11  the game runs at half speed
    u8   bGameBreaker;          // 0x12  a GameBreaker is up
    u8   unk13;
    s32  nGBType;               // 0x14  a GameBreakerType_e
    u8   bClosing;              // 0x18  the letterbox is closing
    u8   bBallHit;              // 0x19  a scripted GameBreaker's ball has been hit
    u8   unk1A[2];
    f32  fGBTime;               // 0x1C  seconds the letterbox has been opening (or left closing)
    u8   unk20[4];
    f32  fPreHitTime;           // 0x24  seconds a scripted GameBreaker waited for the hit, running down after
                                //       it; nothing else reads it
    s32  nSlowFrames;           // 0x28  frames of half time so far
    s32  nSlowFrameInterval;    // 0x2C  the ball moves on every so many of them (2)
    s32  nPlayer;               // 0x30  whose shot
    u8   unk34[8];
    u8   bSpinWindowDone;       // 0x3C  the player can no longer put spin on the ball
    u8   unk3D[3];
    s32  nRumbleFrames;         // 0x40
    u8   bRumble;               // 0x44  a heartbeat's rumble is on
    u8   nHeartbeats;           // 0x45  heartbeats counted in this GameBreaker
    u8   bPaused;               // 0x46
    u8   bPostGBNegLine;        // 0x47  nPostGBNegLine is kept
    u16  nPostGBNegLine;        // 0x48  the commentary line for a scripted GameBreaker that fails
    u8   bPostGBLine;           // 0x4A  nPostGBLine is kept
    u8   unk4B;
    u16  nPostGBLine;           // 0x4C  the commentary line for a GameBreaker that comes off
    u8   bPostGBCrowdLevel;     // 0x4E  nPostGBCrowdLevel is kept (never read)
    u8   nPostGBCrowdLevel;     // 0x4F  the crowd reaction for a scripted GameBreaker that fails
    u32  uTriggers;             // 0x50  a bit for what a scripted GameBreaker is for (GameBreakerTrigger_e)
    f32  fUITimeFactor;         // 0x54  the UI sets it (GM_vSetUITimeFactor); never read
} GameEffects;
LAYOUT_ASSERT(GameEffects, 0x58);

extern GameEffects gGameEffects;

void GameEffects_InitGameEffectSettings(void);
void GameEffects_ResetGameEffectSettings(void);
void GameEffects_ResetGameEffectTimeSettings(void);
f32  GameEffects_AdjustTimeRate(f32 fFrameTime);
int  GameEffects_BallUpdatesThisFrame(int playerID);
void GameEffects_ScriptedGameBreakerTrigger(int playerID, int triggerType);
void GameEffects_TargetGameBreakerTrigger(int nPlayer);
void GameEffects_ScriptedGameBreakerBallHitTrigger(int playerID);
u8   GameEffects_IsScriptedGameBreaker(int playerID);
void GameEffects_InFlightGameBreakerTrigger(int playerID);
void GameEffects_EndGameBreaker(int playerID);
void GameEffects_RenderGameBreakerEffects(void);
f32  GameEffects_FieldOfViewChange(void);
f32  GameEffects_DepthOfFieldChange(f32 curDOF);
u8   GameEffects_SimulateBall(int playerID);
void GameEffects_SpinWindowDone(int playerID);
u8   GameEffects_IsSlowDownSwingOn(int playerID);
void GameEffects_SetSuperSlowMo(u8 on, f32 amount, int ePlayerID);
void GameEffects_UpdateGameEffects(int PlayerID);
void GameEffects_VibrateControllerForHeartbeat(int PlayerID);
u8   GameEffects_SkipOtherCommentary(void);
u8   GameEffects_ScriptedGBDidIt(Ball* ball, int ePlayerID, u8 predicted);
void GameEffects_Pause(u8 pauseOn);
f32  GameEffects_GetLetterboxHeight(void);
u8   GameEffects_IsLetterboxOn(void);               // GoDynamicCam.c
u8   GameEffects_IsScriptedMomentOn(void);          // emotion.c: a scripted GameBreaker is up

// GameMode.c
int  GM_GotoNextSelectedHole(void);
void GM_EndOfGolferTurn(int nPlayer);
void GM_BallHit(int nPlayer);
void GM_PlayerAddStroke(int nPlayer);
u8   GM_CheckForBallOOB(int nPlayer);
void GM_BumpBallForObstructions(int nPlayer);
void GM_PlayerTookShot(int nPlayer);
u8   GM_PlayerTakeMulligan(int nPlayer);
int  GM_DoPreshotAnimation(int nPlayer);
int  GM_ShowPostShotAnimation(int nPlayer);
u8   GM_ShowPostShotCrowdFlyby(void);
void GM_FlyByMode_Init(void);
void GM_ReplaceOOBBall(int nPlayer);
void GM_ReplaceLateralHazardBall(int nPlayer);
void GM_MovePlayerToBall(int nPlayer);
void GM_CheckForShotChanges(int nPlayer);
void GM_DoPostShotInHoleUI(int nPlayer);
int  GM_ChooseRemoveBallState(int nPlayer);
void GM_SimulateBallMovement(int nPlayer);
void GM_SetNeedToBuildPlayoffHoleList(u8 v);
void GUI_ToggleReplay(int a);
void GUI_ToggleMulligan(int a);

// GameRound.c
void GM_Vec4Sub(f32* pA, f32* pB, f32* pOut);
void GM_Vec3Sub(f32* pA, f32* pB, f32* pOut);
void GM_SetModeType(int nMode);            // set up game mode nMode: defaults, then the mode's own setup
void GM_ClearPlayerHoleData(int nPlayer, int nHole);
void GM_ClearDataForNewGame(void);
void GM_SelectHoleSet(int nPreset);          // a hole-selection preset for the round
void GM_SelectSingleHole(int nHole);
void GM_InitializeCurrentHoleToFirstSelected(void);
void GM_SetCurrentHole(int nHole);            // make a hole of the round the current one
void GM_SetCurrentCourse(int nCourse);
u8   GM_OnFirstSelectedHole(void);                 // the current hole is the round's first
int  Game_GetMulliganRule(void);
int  GM_GetPlayerRoundScore(int nPlayer);          // the player's total for the round
int  GM_GetPlayerRoundStrokes(int nPlayer);          // the player's total strokes
int  GM_GetGolferRelativeCumulativeScore(int nPlayer, u8 bCurrent);
u8   GM_FullRoundOfGolf(void);                 // whether the round plays every hole
u8   GM_CurrentlyOnLastHole(void);                 // no selected hole is left after the current one
int  GM_ConvertCourseAndHoleToPar5EagleIndex(int nCourse, int nHole);         // a course and hole to its
                                                                              // marked-hole index, or -1
u8   GM_IsShotOverLimit(int nPlayer, int nStrokes);
u8   GM_CanPlayerTakeMulligan(int nPlayer);
void GM_ClearMulliganCounters(void);
char* GM_GetCourseName(void);                // the course's folder name ("01_Peb")
char* GameManager_GetHoleName(int nHole);   // "HOLE_01".."HOLE_18"
u8   GM_IsValidPostShotGameType(void);
int  GM_GetElapsedHoleTime(void);
u8   Gimme_Allowed(int nPlayer);
s32  GM_GetHonors(void);                 // the first player to play (the mode's choice after nobody)
s32  GM_GetSecondHonors(void);                 // the player after that one
void GM_InitBallsToTee(void);
void GM_SetupGolfer_IfAllWaiting(void);
u8   GM_IsBallOOB(int nPlayer, Ball* pBall);   // out of bounds
void GM_Pick_PlayOffHole(void);                 // a random hole from the selection
u8   GM_CheckForBallInHole(int nPlayer);
u8   GM_RenderBallTarget(int nPlayer);          // placing the ball (state 22), or the mode says so
u8   GM_Currently_SkillZoneMode(void);
u8   GM_IsSpeedGolfMode(void);                 // modes 6, 7 and 8
void GUI_SendMessage31(void);
int  GM_GetNextSelectedHole(void);
int  GM_GetPlayerRoundScoreThroughHole(int nPlayer, int nHoles);
u8   GM_UserHasEagledHole(int nSlot, int a, int b);
int  GM_GetPar5EagleDate(int nSlot, int a, int b);
int  GM_GetMinPlayersForMode(int nMode);
void GM_SetSplitScreenForMode(void);
void GM_SetupDefaultProfile(void);
void GM_BuildRandom18(void);

// GameUI.c

// The HUD's views.
#define GUI_VIEW_FULL_SCREEN 1
#define GUI_VIEW_PLAYER1     2      // split screen
#define GUI_VIEW_PLAYER2     3

// What the HUD says when a shot or hole is over (GUI_StartPostShotUI).
typedef enum GUI_PostShotMessage {
    GUI_POST_SHOT_YARDAGE = 1,              // how far the ball went
    GUI_POST_SHOT_OUT_OF_BOUNDS = 2,
    GUI_POST_SHOT_STROKE_LIMIT = 3,         // the ball is picked up
    GUI_POST_SHOT_HOLE_IN_ONE = 4,
    GUI_POST_SHOT_ALBATROSS = 5,
    GUI_POST_SHOT_EAGLE = 6,
    GUI_POST_SHOT_BIRDIE = 7,
    GUI_POST_SHOT_PAR = 8,
    GUI_POST_SHOT_BOGEY = 9,
    GUI_POST_SHOT_DOUBLE_BOGEY = 10,
    GUI_POST_SHOT_TRIPLE_BOGEY = 11,
    GUI_POST_SHOT_OVER_PAR = 12,            // any other score, as strokes over par
    GUI_POST_SHOT_WATER = 13,
    GUI_POST_SHOT_GOLFERS_TIED = 14,
    GUI_POST_SHOT_CONCEDED = 15,
    GUI_POST_SHOT_QUEUED_MESSAGES = 16,     // queued messages wait and no display is up
    GUI_POST_SHOT_SHOT_CLOCK1 = 17,         // online: the shot clock ran out on the player, once
    GUI_POST_SHOT_SHOT_CLOCK2 = 18,         // ...twice
    GUI_POST_SHOT_SHOT_CLOCK3 = 19          // ...three times, which loses the hole
} GUI_PostShotMessage;

// The queues of messages the HUD shows one at a time (GUI_QueUIMessageMessage).
typedef enum GUI_MessageQue_t {
    GUI_QUEUE_PRIZE = 0,            // prize money: a GUI_PRIZE_* or a goal's own message, the amount
    GUI_QUEUE_RECORD = 1,           // a record (2 the course's best, 4 the all-time best) or a hole
                                    // contest's result
    GUI_QUEUE_TROPHY = 2,           // a trophy ball, its money
    GUI_QUEUE_UNLOCK = 3,           // a course or another reward
    GUI_QUEUE_GOLFER_UNLOCK = 4,    // the golfer
    GUI_QUEUE_MOVIE = 5,            // movies for a tour win or a region's final; never shown
    GUI_QUEUE_TOUR_AWARD = 6,       // a PGA TOUR award
    GUI_QUEUE_MEDAL = 7,            // a Play Now challenge's medal
    GUI_QUEUE8 = 8,                 // never used
    GUI_QUEUE9 = 9,                 // never used
    GUI_QUEUE_EVENT_WON = 10,       // a real-time event is won
    GUI_QUEUE_LADDER = 11           // a region's final is won
} GUI_MessageQue_t;

// GUI_QUEUE_PRIZE's messages for what a mode pays. The goals' own are in the earnings table.
#define GUI_PRIZE_TOUR_CARD      99     // plus the TOUR card level reached
#define GUI_PRIZE_STROKE_PLAY    106
#define GUI_PRIZE_MATCH_PLAY     107    // the other head-to-head modes too
#define GUI_PRIZE_SKINS          108
#define GUI_PRIZE_LADDER         110
#define GUI_PRIZE_GOLD_MEDAL     111    // a real-time event too
#define GUI_PRIZE_SILVER_MEDAL   112
#define GUI_PRIZE_BRONZE_MEDAL   113
#define GUI_PRIZE_SURFACE_POINTS 115    // the hole's points, in the mode that pays for surfaces hit
#define GUI_PRIZE_HOLE_IN_ONE    116
#define GUI_PRIZE_STABLEFORD     117
#define GUI_PRIZE_BEST_BALL      118

// GUI_QUEUE_RECORD's messages from here up are the hole contests' results, below it records.
#define GUI_RECORD_LONGEST_DRIVE_CONTEST  10
#define GUI_RECORD_CLOSEST_TO_PIN_CONTEST 11

// GAMEMSG_SCORECARD's first value.
typedef enum GUI_ScoreCardType_t {
    GUI_SCORECARD_END_OF_HOLE = 1,
    GUI_SCORECARD_END_OF_GAME = 2
} GUI_ScoreCardType_t;

// The contest a hole's intro is about.
typedef enum GUI_HoleContest {
    GUI_HOLE_CONTEST_LONGEST_DRIVE = 0,
    GUI_HOLE_CONTEST_CLOSEST_TO_PIN = 1,
    GUI_HOLE_CONTEST_HOLE_IN_ONE = 2
} GUI_HoleContest;

void GUI_Init(void);
void GUI_DeInit(void);
void GUI_ShowToggleFullScreenUI(u8 show);
void GUI_ShowTogglePlayer1UI(u8 show);
void GUI_ShowTogglePlayer2UI(u8 show);
void GUI_ToggleUI(int PlayerID, u8 show);
void GUI_HideAllToggleUI(void);
u8   GUI_UIVisible(int PlayerID);
void GUI_OpenPauseMenu(void);
void GUI_SetEndOfGamePending(void);
void GUI_PauseMenuClosed(void);
u8   GUI_IsPauseMenuOpen(void);
void GUI_StartPostShotUI(int type, f32 yardage, int PlayerID);
void GUI_FlagPostShotRequest(void);
void GUI_AdvancePostShotUI(int PlayerID);
void GUI_HideAllHelpTips(void);
void GUI_PostShotUIStart(int nDisplay);
u8   GUI_IsPostShotUIAnimating(int PlayerID);
void GUI_PostShotUIFinished(int nDisplay);
u8   GUI_IsPausedOrPostShotUIAnimating(int nPlayer);
void GUI_QueUIMessageMessage(GUI_MessageQue_t messageType, int param1, int param2, int param3);
void GUI_GolfersTiedUIMessage(void);
u8   GUI_GetUIMessageQued(void);
u8   GUI_CheckMessageQue(void);
u8   GUI_ScoreCardUp(void);
void GUI_BetweenHolesScorecard(u8 bModeCard);
void GUI_SetEndOfHolePending(void);
void GUI_EndOfGameScorecard(u8 bModeCard);
void GUI_SendButtonHeld(int nController);

// What GUI_ShowCaddieTipWindow shows.
#define CADDIETIP_FULL  1       // the full tip in its window, which holds the swing until it closes
#define CADDIETIP_SHORT 2       // a short version
// The first text of each CaddieTip: the full tip's, and its first short version's. The other short
// versions are the numbers up to the next tip's.
typedef enum CaddieTip_StringIndex_t {
    CADDIETIP_TEXT_GENERAL_WIND = 0,
    CADDIETIP_TEXT_INTO_WIND = 2,
    CADDIETIP_TEXT_WITH_WIND = 6,
    CADDIETIP_TEXT_PENALTY_LIE = 8,
    CADDIETIP_TEXT_ROUGH_LIE = 11,
    CADDIETIP_TEXT_SAND_LIE = 13,
    CADDIETIP_TEXT_DOWNHILL_LIE = 15,
    CADDIETIP_TEXT_UPHILL_LIE = 17,
    CADDIETIP_TEXT_WEATHER = 19,
    CADDIETIP_TEXT_LONG_TEE_SHOT = 22,
    CADDIETIP_TEXT_MEDIUM_TEE_SHOT = 25,
    CADDIETIP_TEXT_SPIN_SHOT = 26,
    CADDIETIP_TEXT_TEE_SPIN_SHOT = 28,
    CADDIETIP_TEXT_DISABLED = 29,
    CADDIETIP_TEXT_FLOP_SHOT = 30
} CaddieTip_StringIndex_t;
void GUI_ShowCaddieTipWindow(u8 show, int textID);
void GUI_ShowChallengeIntro(int nGroup);
void GUI_ShowRealtimeEventIntro(int nGroup);
void GUI_ShowHoleContestIntro(int nContest);
void GUI_CaddieTipWindowIsOpen(void);
u8   GUI_IsCaddieTipWindowOpen(void);
void GUI_CaddieTipWindowClosed(void);
u8   GUI_IsEndGameUiShowing(void);
void GUI_MoveTargetInfo(int x, int y, int PlayerID);
void GUI_UpdateTargetInfo(f32 yardage, f32 elevfeet, f32 elevinches, f32 powerpercent, int PlayerID);
void GUI_ShowLessonText(int nText);
void GUI_DetectControllerPull(void);
void GUI_OnControllerPresent(int nController);
void GUI_ClearControllersPulled(void);
u8   GUI_AreTrophysOrRecordsQueued(void);
void GUI_SetMessageQueHeld(u8 bHeld);
void GUI_StartAwardUI(void);
u8   GUI_IsAwardUIAnimating(void);
void GUI_ScorecardForced(void);
void GUI_EnableKeyPop(u8 bOn);
void GameMsg_Send3Ints(int nMsg, int nValue1, int nValue2, int nValue3);

// A queued message. What the values mean depends on the queue.
typedef struct GUI_MessageQueueElement {
    s32  nMessage;              // 0x0  which message
    s32  nValue;                // 0x4  the money, which record was beaten or the like
    s32  nProfile;              // 0x8  the save profile it is for
} GUI_MessageQueueElement;

#define GUI_MAX_QUEUED_MESSAGES 10      // per queue

// How many messages each queue holds (saved and put back around a replay).
extern s32 gNumRecordMessages;
extern s32 gNumPrizeMessages;
extern s32 gNumTrophyMessages;
extern s32 gNumUnlockMessages;
extern s32 gNumGolferUnlockMessages;
extern s32 gNumMovieMessages;
extern s32 gNumTourAwardMessages;
extern s32 gNumMedalMessages;
extern s32 gNumQueue8Messages;
extern s32 gNumQueue9Messages;
extern s32 gNumEventWonMessages;
extern s32 gNumLadderMessages;

// GameMessages.c: the messages a round sends its UI. The menus' UI numbers its messages separately.
typedef enum GameMessage {
    GAMEMSG_HIDE_HUD = 1,                   // the HUD view: 1 one screen, 2 and 3 the split screens
    GAMEMSG_SHOW_HUD = 2,                   // the HUD view
    GAMEMSG_CLOSE_IN_GAME = 3,              // the round's systems are shutting down
    GAMEMSG_UPDATE_GOLFER = 4,
    GAMEMSG_POST_SHOT = 5,                  // a GUI_PostShotMessage, a float, the player counted from 1
    GAMEMSG_UPDATE_COURSE = 6,
    GAMEMSG_UPDATE_SHOT = 7,
    GAMEMSG_UPDATE_LIE = 8,
    GAMEMSG_HIDE_POST_SHOT = 9,             // the player counted from 1
    GAMEMSG_PRIZE = 10,                     // this to GAMEMSG_TROPHY: a queued message's three values
    GAMEMSG_RECORD = 11,
    GAMEMSG_UNLOCK = 12,
    GAMEMSG_TROPHY = 13,
    GAMEMSG_SCORECARD = 14,                 // a GUI_ScoreCardType_t, whether it is the mode's own card
    GAMEMSG_LESSON_SWING_HINT = 15,         // shown or not, the hint
    GAMEMSG_SPEED_GOLF_COUNTDOWN = 16,      // 1 ready, 2 go
    GAMEMSG_TIMER = 17,                     // the clock of the timed modes
    GAMEMSG_SPEED_GOLF_POINTS = 21,
    GAMEMSG_SPEED_GOLF_POINTS_GAIN = 22,
    GAMEMSG_SPEED_GOLF_EVENT = 23,
    GAMEMSG_MOVE_TARGET_INFO = 24,          // x, y, the HUD view (0, 2 or 3)
    GAMEMSG_UPDATE_TARGET_INFO = 25,
    GAMEMSG_GOLFER_UNLOCK = 27,             // a queued message's three values
    GAMEMSG_TOGGLE_MULLIGAN = 29,           // this, REPLAY and TAPIN: a button prompt shown or not
    GAMEMSG_TOGGLE_TARGET_INFO = 30,        // Player.nUISlot, shown or not
    GAMEMSG_UPDATE_WIND = 32,
    GAMEMSG_SPECIAL_HUD = 33,               // a GUI_SpecialHudStats_t
    GAMEMSG_CADDIE_TIP = 34,                // CADDIETIP_*, a CaddieTip_StringIndex_t
    GAMEMSG_REPLAY_LOGO = 35,               // shown or not
    GAMEMSG_SPEED_GOLF_BALL_DIRECTION = 37,
    GAMEMSG_LESSON_HIGHLIGHT = 38,          // a HUD item, highlighted or not
    GAMEMSG_PAUSE_MENU_CLOSED = 39,
    GAMEMSG_LESSON_ASK_CONTINUE = 40,
    GAMEMSG_SPEED_GOLF_RUN_TIP = 41,
    GAMEMSG_ADVANCE_POST_SHOT = 42,         // the player counted from 1
    GAMEMSG_LESSON_HINT_PHASE = 43,
    GAMEMSG_SPEED_GOLF_STOP_BALL = 44,
    GAMEMSG_TOGGLE_REPLAY = 46,
    GAMEMSG_TOGGLE_TAPIN = 47,
    GAMEMSG_CHALLENGE_INTRO = 48,           // the challenge's group
    GAMEMSG_PAUSE_MENU_OPENED = 49,
    GAMEMSG_SKILLZONE_POINTS = 51,          // the points, x, y, a surface or SKILLZONE_TEXT_*, a count
    GAMEMSG_SKILLZONE_METER = 52,           // what a shot adds to the bonus meter or the time, x, y
    GAMEMSG_SKILLZONE_MULTIPLIER = 53,      // the multiplier, x, y
    GAMEMSG_SWING_UNDER_WAY = 54,
    GAMEMSG_SHOT_CLOCK = 55,                // frames, -1 off
    GAMEMSG_HORSE_LETTERS = 56,
    GAMEMSG_HOLE_CONTEST_INTRO = 57,        // a GUI_HoleContest
    GAMEMSG_CLUB_SELECTED = 58,
    GAMEMSG_BUTTON_HELD = 59,               // the controller
    GAMEMSG_LESSON_TEXT = 60,               // the text, -1 for none
    GAMEMSG_HOLE_RESTARTED = 61,
    GAMEMSG_LONG_DRIVE_SCORE = 66,
    GAMEMSG_LONGEST_DRIVE = 76,             // the new longest drive's length, the player
    GAMEMSG_DRIVE_LENGTH = 77,              // the player (0 in mode 22), the drive's length so far
    GAMEMSG_BALL_HIT = 78,                  // the player
    GAMEMSG_LONG_DRIVE_VARIANT = 89,
    GAMEMSG_LONG_DRIVES_LEFT = 90,          // a string
    GAMEMSG_TOUR_AWARD = 91,                // this to GAMEMSG_LADDER: a queued message's three values
    GAMEMSG_MEDAL = 92,
    GAMEMSG_QUEUE8 = 93,
    GAMEMSG_QUEUE9 = 94,
    GAMEMSG_EVENT_WON = 95,
    GAMEMSG_LADDER = 96,
    GAMEMSG_REALTIME_EVENT_INTRO = 97,      // the challenge's group
    GAMEMSG_ZOOM_CAMERA = 98,               // on or off, the player
    GAMEMSG_ZOOM_CAMERA_DONE = 103          // the player
} GameMessage;

// For the senders' uFloats: value i is a float, not an int.
#define GAMEMSG_FLOAT(i) (1 << (i))

// Messages held for the UI's next update (GameMsg_SetPending). Three send the value
// GameMsg_SetPendingValue keeps.
#define GAMEMSG_PENDING_CONCEDED          0x1   // value: the player
#define GAMEMSG_PENDING_HOLE_RESTARTED    0x2
#define GAMEMSG_PENDING_PAUSE_MENU_OPENED 0x4
#define GAMEMSG_PENDING_PAUSE_MENU_CLOSED 0x8
#define GAMEMSG_PENDING_ZOOM_CAMERA_OFF   0x10  // value: the player
#define GAMEMSG_PENDING_SPECIAL_HUD       0x20  // value: a GUI_SpecialHudStats_t
void GameMsg_SetPending(int uBits);
void GameMsg_SetPendingValue(int nValue);
void GameMsg_Send(int nMsg);
void GameMsg_Send1(int nMsg, u32 uFloats, void* pValue1);
void GameMsg_Send2(int nMsg, u32 uFloats, void* pValue1, void* pValue2);
void GameMsg_Send3(int nMsg, u32 uFloats, void* pValue1, void* pValue2, void* pValue3);
void GameMsg_Send5(int nMsg, u32 uFloats, void* pValue1, void* pValue2, void* pValue3, void* pValue4,
                   void* pValue5);
void GameMsg_SendString(int nMsg, char* szText);
u8   GUI_IsFadingToBlack(void);
void GUI_UpdateLongDriveScore(int nPanel, int nScore, int nLength, int nKind, int nValue5, int nValue7,
                              int nPoints, f32 fValue6);
void GUI_SendLongDriveVariant(int nVariant);
void GUI_SendLongDriveText(char* szText);
void GameMsg_ClearPending(void);
void GameMsg_SendPendingMenus(void);
void GameMsg_SendPending(void);

// ---- the game modes --------------------------------------------------------------------------

// Each mode's setup, called by GM_SetModeType.
void GameModeAlternateShot_Init(void);                 // mode 21 (GameMode_AlternateShot.c)
void GameModeBattle_Init(void);                 // mode 25 (GameMode_Battle.c)
void GameModeBestBall_Init(void);                 // mode 19 (GameMode_BestBall.c)
void GameModeFourBall_Init(void);                 // mode 20 (GameMode_FourBall.c)
void GameModeMatch_Init(void);                 // mode 1 (GameMode_Match.c)
void PlayNow_Init(void);                 // mode 5
void GameModePractice_Init(void);                 // mode 9
void GameModeDriverRTE_Init(void);                 // mode 24
void GameModeReplay_Init(void);                 // mode 10
void GameModeSkillZoneCapture_Init(void);                 // mode 14
void GameModeSkillZoneHorse_Init(void);                 // mode 15
void GameModeSkillZoneTarget_Init(void);                 // mode 16
void GameModeSkillZoneTargetToTarget_Init(void);                 // mode 17
void GameModeSkillZoneTimed_Init(void);                 // mode 13
void GameModeSkins_Init(void);                 // mode 2 (GameMode_Skins.c)
void SpeedGolfMatch_Init(void);                 // mode 6
void SpeedGolfPoints_Init(void);                 // mode 7
void SpeedGolf_Init(void);                 // mode 8
void GameModeStableford_Init(void);                 // mode 18 (GameMode_Stableford.c)
void GameMode12_Init(void);                 // mode 12 (GameMode12.c)
void GameModeStroke_Init(void);                 // mode 0 (GameMode_Stroke.c)
void Lessons_Init(void);                 // mode 11 (GameMode11.c)
void GameMode4_Init(void);                 // mode 4 (LadderedMode.c)

// GameMode_Battle.c
int  GameModeBattle_NumRemovableClubsLeft(int plrID);
u8   GameModeBattle_RemoveClub(int plrID, int club);
void GameModeBattle_AddClub(int plrID, int club);
s32  GameModeBattle_GetNumberStartingClubs(int plrID);
u8   GameModeBattle_CanAddClub(int plrID, int club);
s32  GameModeBattle_GetClubLostOnLastHole(int plrID);
u8   GameModeBattle_ShowEndOfHole_ClubAddRemove_UI(void);
s32  GameModeBattle_GetHoleWinner(void);

// GameMode12.c
s32  GameMode12_GetShotMultiplier(int nPlayer);
s32  GameMode12_GetBonusMeter(int nPlayer);
s32  GameMode12_GetHolePoints(int nPlayer);
s32  GameMode12_GetRoundPoints(int nPlayer);
s32  GameMode12_GetNumScoredSurfaces(int nPlayer);
s32  GameMode12_GetScoredSurface(int nPlayer, int nEntry);
s32  GameMode12_GetScoredSurfaceHits(int nPlayer, int nEntry);
void GameMode12_ListScoredSurfaces(int nPlayer);

int  GM_BestBallMode_GetTeamHoleScore(int PlayerID, int holeNum);   // GameMode_BestBall.c
int  GM_BestBallMode_GetTeamRelativeScore(int PlayerID, u8 bIncludeCurrentHole);

// GameMode_Match.c: match play; the ladder's matches, Battle and the real-time events reuse it
void GameModeMatch_SetupNextGolfer(void);
s32  GameModeMatch_GetHonors(int ignore);
u8   GameModeMatch_HoleFinished(int PlayerID, u8 predict);
u8   GameModeMatch_GameFinished(u8 predict);
u8   GameModeMatch_GoToPlayoff(u8 predict);
void GameModeMatch_EndHole(void);

// PlayNowMode.c
s32  PlayNow_GetCurrentGroup(void);
int  PlayNow_GetGroupFirstChallenge(int nGroup);
void PlayNow_DeInit(void);
void PlayNow_SelectChallenge(s32 nChallenge);
void PlayNow_StartChallenge(void);
u8   PlayNow_IsChallengeRunning(void);
int  PlayNow_GetMedal(void);
void PlayNow_OnPause(void);
u8   PlayNow_IsIntroPending(void);
void PlayNow_ClearIntroPending(void);
void PlayNow_SetCalendarFlag(u8 bOn);
u8   PlayNow_GetCalendarFlag(void);
void PlayNow_ForceWeather(f32 fAmount);
void PlayNow_SendMessage18(s32 nPlayer);
void PlayNow_RegisterStreamClients(void);
void PlayNow_UnregisterStreamClients(void);

void GameModePractice_ReadPlaceBallSticks(int nPlayer);          // GameMode_Practice.c
void GameModePractice_FinishHole(void);
void GameModeDriverPGATour_FreeStreamMemory(void);                 // GameModeDriverPGATour.c
u8   GM_Currently_PgaTourMode(void);                 // GameModeDriverPGATour.c
void GameModeDriverRTE_StartEvent(void);                 // GameModeDriver_RealTimeEvents.c
void GameModeDriverRTE_StartNextChallenge(void);                 // GameModeDriver_RealTimeEvents.c
u8   GM_Currently_RealtimeMode(void);                 // GameModeDriver_RealTimeEvents.c

// FE_Calendar.c: the front end's calendar. It shows one month as a grid of day cells, and the events
// of its current driver.
#define CALENDAR_NUM_CELLS 35   // five weeks, Sunday first
typedef struct CalendarState_t {
    CalendarDate nToday;        // 0x00  the driver's current day; once the PGA TOUR season is over, the
                                //       last day of its last tournament
    CalendarDate nSelected;     // 0x02  the day selected (Calendar_SelectCell)
    s32  nMonth;                // 0x04  the month shown, 1..12
    u32  nYear;                 // 0x08  and its year
    u32  nFirstCell;            // 0x0C  the cell of the month's first day
    u32  nEndCell;              // 0x10  the cell after its last day (can be past the grid's end)
    u32  nPrevMonthDays;        // 0x14  the days in the month before
    s32  nDriver;               // 0x18  whose events it shows (CALENDAR_DRIVER_*)
    s32  nPopupType;            // 0x1C  which panel the day's details show (CALENDAR_POPUP_*;
                                //       Calendar_SelectCell)
    u8   bSeasonOver;           // 0x20  the PGA TOUR season has no event left
    u8   unk21[0x28 - 0x21];
} CalendarState_t;
LAYOUT_ASSERT(CalendarState_t, 0x28);

// CalendarState_t.nDriver: whose events the calendar shows.
enum {
    CALENDAR_DRIVER_ONLINE = 0,             // the online tournaments: stubs, no day has an event
    CALENDAR_DRIVER_PGATOUR = 1,            // the PGA TOUR season
    CALENDAR_DRIVER_REALTIME = 2,           // the real-time events
    CALENDAR_NUM_DRIVERS
};

// The color of a day cell (Calendar_FillCell). Only the PGA TOUR driver sets the last four.
enum {
    CALENDAR_CELLCOLOR_NO_EVENT = 0,        // no event, or not the PGA TOUR calendar
    CALENDAR_CELLCOLOR_OTHER_MONTH = 1,     // a day of the month before or after the one shown
    CALENDAR_CELLCOLOR_PAST_EVENT = 2,      // a past tournament
    CALENDAR_CELLCOLOR_UPCOMING_EVENT = 3,  // a tournament to come
    CALENDAR_CELLCOLOR_CURRENT_EVENT = 4,   // the player's current tournament
    CALENDAR_CELLCOLOR_WON_EVENT = 5        // a past tournament the player has won, in any season
};

// The button of a day cell (Calendar_FillCell). Only the PGA TOUR driver sets it.
enum {
    CALENDAR_CELLSTATE_NO_EVENT = 0,        // no tournament that day
    CALENDAR_CELLSTATE_START = 1,           // today, the first round of the current tournament
    CALENDAR_CELLSTATE_CONTINUE = 2,        // today, a later round
    CALENDAR_CELLSTATE_UPCOMING = 3,        // the first day of a tournament after the current one
    CALENDAR_CELLSTATE_OTHER_DAY = 4        // any other day of a tournament
};

// CalendarState_t.nPopupType: the day-details panel, each with its rows in FE_CalendarPopups.c.
enum {
    CALENDAR_POPUP_NONE = -1,               // the day has no event
    CALENDAR_POPUP_PGA_IN_PROGRESS = 0,     // the tournament of nToday, which is past its first round
    CALENDAR_POPUP_PGA_RESULTS = 1,         // an earlier one, or any while player 1 has no tournament
    CALENDAR_POPUP_PGA_UPCOMING = 2,        // a later tournament
    CALENDAR_POPUP_PGA_NEXT_EVENT = 3,      // the tournament of nToday, which is its first round
    CALENDAR_POPUP_RTE_TODAY = 4,           // the real-time event of nToday
    CALENDAR_POPUP_RTE_RESULTS = 5,         // a real-time event on a past day
    CALENDAR_POPUP_RTE_UPCOMING = 6         // a real-time event on a later day
};

extern CalendarState_t CalendarState;

// What each driver does for the calendar, by CalendarState_t.nDriver.
// Whether the month shown is the driver's first, or its last: the calendar can't move past it.
extern u8 (*gCalendarAtEarliest[CALENDAR_NUM_DRIVERS])(void);
extern u8 (*gCalendarAtLatest[CALENDAR_NUM_DRIVERS])(void);
// A day cell: its text, color (CALENDAR_CELLCOLOR_*) and button (CALENDAR_CELLSTATE_*); returns its
// icon (-1 none).
extern s32 (*gCalendarFillCell[CALENDAR_NUM_DRIVERS])(char* dayCellText, CalendarDate date, s32* cellColor,
                                                      s32* cellState);
// A header line (1 or 2), and a bottom line about the selected day.
extern void (*gCalendarGetLine[CALENDAR_NUM_DRIVERS])(int lineIndex, char* lineText);
extern void (*gCalendarGetBottomLine[CALENDAR_NUM_DRIVERS])(CalendarDate date, int lineIndex, char* lineText);
// The day-details popup for a day's event (CALENDAR_POPUP_*), and a row (from 1) of the one shown.
extern s32 (*gCalendarGetPopupType[CALENDAR_NUM_DRIVERS])(CalendarDate date);
extern void (*gCalendarGetPopupRow[CALENDAR_NUM_DRIVERS])(int row, char* title, char* text);
extern CalendarDate (*gCalendarGetCurrentDay[CALENDAR_NUM_DRIVERS])(void);
extern void (*gCalendarInit[CALENDAR_NUM_DRIVERS])(void);       // the calendar switches to the driver
extern char* (*gCalendarGetEventName[CALENDAR_NUM_DRIVERS])(CalendarDate date);     // "": no event
extern void* (*gCalendarGetEventInfoByDate[CALENDAR_NUM_DRIVERS])(CalendarDate date);   // NULL: no event
// The play button: picks the golfer, the game mode and the event to play.
extern void (*gCalendarPlay[CALENDAR_NUM_DRIVERS])(void);
// Whether events before the selected day's have to be played out first.
extern u8 (*gCalendarIsSimulationNecessary[CALENDAR_NUM_DRIVERS])(void);

void ResetCalendarState(void);
void UpdateCalendarState(void);
CalendarDate GetDateFromCellIndex(u32 gridCellIndex);
s32  GetCellIndexFromDate(CalendarDate date);

// GameMode_SkillZoneBase.c: what the target games (modes 13..17) share

#define SKILLZONE_MAX_TARGET_HITS         4     // modes 13 and 16: how often a target scores
#define SKILLZONETARGET_NUM_BALLS         20    // mode 16: the balls a player starts with
#define SKILLZONETARGETTOTARGET_NUM_BALLS 5     // mode 17: the same
#define SKILLZONECAPTURE_TARGETS_TO_WIN   5     // mode 14: the targets a player must hold
#define SKILLZONEHORSE_NUM_LETTERS        5     // mode 15: this many put a player out
#define SKILLZONETIMED_START_TIME         5400  // mode 13: a player's time at the start, 90 s in frames
#define SKILLZONETIMED_TICKING_TIME       600   // mode 13: the last 10 s, when the clock ticks
#define SKILLZONE_SHOT_CLOCK              900   // modes 14 and 15: where a turn's clock starts

// Which part of a target a surface is (GameModeSkillZoneBase_GetBullsEyeColor).
typedef enum SZ_BullsEyeColors_t {
    SKILLZONE_RING_BULLSEYE = 0,
    SKILLZONE_RING_1 = 1,
    SKILLZONE_RING_2 = 2,
    SKILLZONE_RING_3 = 3,
    SKILLZONE_RING_4 = 4,
    SKILLZONE_RING_NONE = 5     // not a target
} SZ_BullsEyeColors_t;

// How a target stands for a player (GameManager_t.pfnGreenType), which picks the models it is drawn with.
typedef enum TargetType {
    TARGETTYPE_OPEN = 0,        // none of the others
    TARGETTYPE_CLOSED = 1,      // drawn without an overlay. Modes 13 and 16: it scores no more; mode 14:
                                // locked by a bullseye; mode 15: not the leader's target (it still pays, but
                                // costs a letter); mode 17: not the player's next one
    TARGETTYPE_PLAYER_0 = 2,    // } mode 14: the player who holds it
    TARGETTYPE_PLAYER_1 = 3     // }
} TargetType;

// What GAMEMSG_SKILLZONE_POINTS says a shot scored: a surface (SURFACE_*), or one of these.
enum {
    SKILLZONE_TEXT_CLOSED_OUT = 200,    // a target that pays no more
    SKILLZONE_TEXT_NEW_TARGET = 201,    // mode 13: a target not hit before
    SKILLZONE_TEXT_ALL_TARGETS = 202,   // the prize for hitting every target
    SKILLZONE_TEXT_SHORT_DRIVE = 203,   // a drive shorter than the player's longest
    SKILLZONE_TEXT_NOT_CLOSER = 204,    // mode 14: the target is held with a ring as close or closer
    SKILLZONE_TEXT_LOCKED = 205,        // mode 14: the target is held with a bullseye
    SKILLZONE_TEXT_MISSED = 206,        // mode 15: off the targets, past the drive line, or too far
                                        // out on the right one
    SKILLZONE_TEXT_LEAD_TAKEN = 207,    // mode 15: a closer ring than the leader's
    SKILLZONE_TEXT_WRONG_TARGET = 208,  // modes 15 and 17: not the target the player had to hit
    SKILLZONE_TEXT_SHOT_CLOCK_OUT = 209,    // modes 14 and 15
    SKILLZONE_TEXT_BULLSEYE_CLAIM = 210,    // mode 14: a target claimed with a bullseye
    SKILLZONE_TEXT_CLAIMED = 211,       // mode 14: one claimed without, but not stolen
    SKILLZONE_TEXT_STOLEN = 212,        // mode 14: one taken from the other player
    SKILLZONE_TEXT_BULLSEYE_STEAL = 213,    // mode 14: one taken with a bullseye
    SKILLZONE_TEXT_LONG_DRIVE = 214     // past the drive line
};

extern f32 gSkillZoneCups[SKILLZONE_MAX_TARGETS][4];    // the targets' positions (w = 1)
extern s8  gSkillZoneNumCups;
int  GameModeSkillZoneBase_GetCupCount(void);
void GameModeSkillZoneBase_GetCupPosition(int iGreenIndex, f32* xPosition);
void GameModeSkillZoneBase_AddCup(f32 x, f32 y, f32 z);
void GameModeSkillZoneBase_SortCupsByDistanceFromTee(void);
void GameModeSkillZoneBase_SetCup(int PlayerID, s8 cupID);
void GameModeSkillZoneBase_SetCup_AlignGolfer(int PlayerID, s8 cupID);
u8   GameModeSkillZoneBase_PickPrevTarget(int PlayerID);
u8   GameModeSkillZoneBase_PickTarget(int PlayerID);
s8   GameModeSkillZoneBase_GetGreenIndexHit(int PlayerID);
int  GameModeSkillZoneBase_GetGreenTargetted(int PlayerID);
SZ_BullsEyeColors_t GameModeSkillZoneBase_GetBullsEyeColor(s32 surfaceID);
void GameModeSkillZoneBase_ClearPerHoleData(void);
void GameModeSkillZoneBase_ClearPerShotData(void);
s32  GameModeSkillZoneBase_CountGreensHit(int PlayerID);
void GameModeSkillZoneBase_SetupBonusBall(int PlayerID);
s32  GameModeSkillZoneBase_GetHitAllTargetsBonus(void);
void GameModeSkillZoneBase_StartComment(s32 commentID);
void GameModeSkillZoneBase_PostShotAwards1_Empty(int nPlayer);
void GameModeSkillZoneBase_PostShotAwards2_Empty(int nPlayer);
s32  GameModeSkillZoneBase_ScaleTargetPoints(s32 nPoints, int nTarget);
u8   GameModeSkillZoneBase_IsLongDrive(int nPlayer, f32 fLength);
s32  GameModeSkillZoneBase_GetBonusIndex(s32 nActorId);
void GameModeSkillZoneBase_PlayComment(s32 commentID, TCommentPlayMode mode);
void GameModeSkillZoneBase_TimerOut(void);
void GameModeSkillZoneBase_ShotClockOut(void);
s32  GameModeSkillZoneBase_GetShotEarned(s32 PlayerID);
s32  GameModeSkillZoneBase_GetTimeEarned(s32 PlayerID);
s32  GameModeSkillZoneBase_GetDriveMultiplier(s32 PlayerID);
s32  GameModeSkillZoneBase_GetExtraBallsEarned(s32 PlayerID);
// The modes' own getters behind the dispatchers GameModeSkillZoneBase_GetShotEarned ..
// GameModeSkillZoneBase_GetExtraBallsEarned, which pass their argument on; the getters ignore it
// (not GameModeSkillZoneCapture_GetTotalTargetsHit: it is called directly, per player).
int  GameModeSkillZoneCapture_GetTotalTargetsHit(int PlayerID);        // GameMode_SkillZoneCapture.c
s32  GameModeSkillZoneCapture_GetShotEarned(s32 PlayerID);             // GameMode_SkillZoneCapture.c
s32  GameModeSkillZoneTarget_GetShotEarned(s32 PlayerID);              // GameMode_SkillZoneTarget.c
s32  GameModeSkillZoneTarget_GetDriveMultiplier(s32 PlayerID);         // GameMode_SkillZoneTarget.c
s32  GameModeSkillZoneTargetToTarget_GetShotEarned(s32 PlayerID);      // GameMode_SkillZoneTargetToTarget.c
s32  GameModeSkillZoneTargetToTarget_GetExtraBallsEarned(s32 PlayerID); // GameMode_SkillZoneTargetToTarget.c
s32  GameModeSkillZoneTimed_GetShotEarned(s32 PlayerID);               // GameMode_SkillZoneTimed.c
s32  GameModeSkillZoneTimed_GetTimeEarned(s32 PlayerID);               // GameMode_SkillZoneTimed.c
s32  GameModeSkillZoneTimed_GetDriveMultiplier(s32 PlayerID);          // GameMode_SkillZoneTimed.c

void GameModeSkillZoneCapture_ShotClockOut(void);                    // GameMode_SkillZoneCapture.c
void GameMsg_Send5Ints(int nMsg, s32 nA, s32 nB, s32 nC, s32 nD, s32 nE);    // GameMode_SkillZoneCapture.c
void GameModeSkillZoneCapture_SetShotClock(s32 nClock);              // GameMode_SkillZoneCapture.c
s32  GameModeSkillZoneCapture_GetTargettedRingOwner(int PlayerID);
s32  GameModeSkillZoneCapture_GetTargettedCapturedRing(int PlayerID);
s32  GameModeSkillZoneCapture_GetRingOwnerFromIndex(int greenIndex);
s32  GameModeSkillZoneCapture_GetCapturedRingFromIndex(int greenIndex);
s32  GameModeSkillZoneCapture_GetMadeMoneyFromIndex(int greenIndex);
void GameModeSkillZoneHorse_ShotClockOut(void);                      // GameMode_SkillZoneHorse.c
s8   GameModeSkillZoneHorse_GetCurrentLeaderRing(void);
s32  GameModeSkillZoneHorse_GetLastShotExceeded(void);
void GameModeSkillZoneTimed_TimerOut(void);                          // GameMode_SkillZoneTimed.c
void GameModeSkillZoneTimed_SetHudClock(s32 nTime);                  // GameMode_SkillZoneTimed.c
void GameModeSkillZoneTimed_TenSecWarning(void);
s32  GameModeSkins_CurrentHoleValue(void);                 // GameMode_Skins.c: the money at stake
s32  SpeedGolf_GetFirstSelectedHole(void);             // GameMode_Skins.c: the first selected hole (-1: none)
s32  SpeedGolf_GetNextSelectedHole(int nHole);            // the next selected hole after nHole (-1: none)
s32  SpeedGolf_GetPrevSelectedHole(int nHole);            // the selected hole before nHole (-1: none)
s32  GameModeSkins_CurrentHoleNumberSkins(void);          // the skins at stake

// GameMode7.c
void SpeedGolf_LoadHole(void);
void SpeedGolf_StartGamePreData(void);

// GameMode8.c (modes 6, 7 and 8 share it)
extern u8  gSpeedGolfFirstHoleTips;
extern s32 gSpeedGolfEventLogCount;              // the next entry of the event log gSpeedGolfEventLog (0..99)

// One entry of the event log: the last 100 events (GameMode8.c writes it, a menu command reads it).
typedef struct SGLog {
    s32 nEvent;
    s32 nPlayer;
} SGLog;
extern SGLog gSpeedGolfEventLog[100];
extern s32 gSpeedGolfUnused;
void SpeedGolf_Shutdown(void);
void SpeedGolf_SetGolferStates(void);
void SpeedGolf_SetupNextGolfer(void);
s32  SpeedGolf_GetHonors(int nPlayer);
u8   SpeedGolfMatch_HoleFinished(int nPlayer, u8 bCheck);
void SpeedGolfMatch_EndHole(void);
u8   SpeedGolfMatch_GameFinished(u8 bCheck);
void SpeedGolfMatch_EndGame(void);
u8   SpeedGolfMatch_GoToPlayoff(u8 bCheck);
u8   SpeedGolfPoints_HoleFinished(int nPlayer, u8 bCheck);
u8   SpeedGolfPoints_GameFinished(u8 bCheck);
u8   SpeedGolf_GoToPlayoff(u8 bCheck);
void SpeedGolfPoints_EndHole(void);
void SpeedGolf_EndGame(void);
void SpeedGolf_StartHole(void);
void SpeedGolfPoints_ClearStartFlags(int nPlayer);
void SpeedGolf_SetHoleTime(int nPlayer, int nFrames);
void SpeedGolf_Update(void);
u8   SpeedGolf_RenderBallTarget(int nPlayer);
u8   SpeedGolf_CheckControllerPulled(void);
s32  SpeedGolf_GetTotalTimeScore(int nPlayer);
u8   SpeedGolf_IsStartXYHeld(int nPlayer);
s32  SpeedGolf_IsRunning(int nPlayer);
s32  SpeedGolf_GetHoleScore(int nPlayer, int nHole, s32* pWon);
s32  SpeedGolfPoints_GetNamesAndPoints(char* szName1, s32* pPoints1, char* szName2, s32* pPoints2);
void SpeedGolf_TimerOut(void);
void SpeedGolf_GetPrizeScores(s32* pLimit1000, s32* pLimit2500, s32* pLimit5000);
s32  SpeedGolf_GetWinner(s32* pMoney);
s32  SpeedGolf_GetRoundScore(char* szPlayer, s32* pSeconds, s32* pStrokes, s32* pScore);

// GameMode_Stroke.c: stroke play (mode 0)
void GameModeStroke_SetupNextGolfer(void);
s32  GameModeStroke_GetHonors(int ignore);
u8   GameModeStroke_HoleFinished(int PlayerID, u8 predict);
u8   GameModeStroke_GameFinished(u8 predict);
u8   GameModeStroke_GoToPlayoff(u8 predict);

// GetHonors' tee-order sort (GameMode_Stroke.c, GameMode_Stableford.c): appends nPlayer to aList
// (*pnCount entries) if their score on hole nHole is nScore.
static inline void GM_AddPlayerIfScore(s32* aList, int* pnCount, int nPlayer, int nHole, s32 nScore) {
    if (gPlayers[nPlayer].strokes[nHole] == nScore) {
        aList[*pnCount] = nPlayer;
        (*pnCount)++;
    }
}

// GameMode11.c: the lessons
typedef enum LessonNumber {
    LESSON_NONE = 0,
    LESSON_TEE_SHOT = 1,        // a long drive to the fairway
    LESSON_PITCH = 2,
    LESSON_FLOP = 3,
    LESSON_PUNCH = 4,
    LESSON_SHORT_SWING = 5,     // a lob wedge with a short backswing
    LESSON_CHIP = 6,
    LESSON_PUTT = 7,
    LESSON_HOOK = 8,
    LESSON_SLICE = 9,
    LESSON_POWER_BOOST = 10,
    LESSON_SPIN = 11,
    LESSON_ALL_DONE = 12
} LessonNumber;
#define LESSON_TEXT_NONE (-1)   // GUI_ShowLessonText: no text
extern s32 gCurrentLesson;      // a LessonNumber
u8   Lessons_IsRunning(void);
void Lessons_StopWaiting(void);
int  Lessons_GetShape(int nPlayer);     // AI_SHOT_SHAPE_MAX: the lesson sets none, or another mode
int  Lessons_GetClub(int nPlayer);      // CLUB_MAX_e: the same
int  Lessons_GetShotKind(void);         // SHOT_TYPES_MAX_e: the same
char* Lessons_GetAnimName(void);
u8   Lessons_IsShortBackswingLesson(void);
void Lessons_RestartLesson(void);
u8   Lessons_UseNeutralPad(void);
u8   Lessons_AllowFlightCamera(void);
u8   Lessons_OnEvent(int nPlayer, int nEvent);  // nonzero: the event's usual work is blocked
void Lessons_ChooseQuit(void);
void Lessons_ChooseContinue(void);
u8   Lessons_IsLucky(int nPlayer);
u8   Lessons_AllowCPUSpin(void);
u8   Lessons_IsLessonAnim(char* szName);
void Lessons_PauseMenuClosed(void);
void Lessons_StartFromMenu(void);

u8   GameMode4_IsEventRunning(void);

// SwapDisc.c: which of the game's two discs is in the drive, and changing discs
#define GAME_DISC_1 0                       // the discs by their DVDDiskID.nDiskNumber
#define GAME_DISC_2 1
void DiscCheck_LoadFileLists(void);         // read which courses and holes each disc holds
void DiscCheck_SetCheckHoleFile(u8 bCheckHoleFile); // DiscCheck_IsCourseOnDisc: look for the hole too
int  DiscCheck_IsCourseOnDisc(void);        // the current course is on the current disc
s32  DiscCheck_IsSecondDisc(void);
void DiscCheck_RequestOtherDisc(void);      // ask for the other disc; outside the front end, wait for it
void DiscCheck_StartPendingChange(void);    // ask for the one the front end requested
int  DiscCheck_IsChangeDone(void);
void DiscCheck_SetOptionsLoaded(u8 bLoaded);    // the options came from a memory card at start-up
int  DiscCheck_AreOptionsLoaded(void);
int  DiscCheck_GetDisc(void);               // GAME_DISC_1 or 2: in the drive, or asked for
DVDCommandBlock* DiscCheck_GetCommandBlock(void);   // of the front end's disc change

// Target.c
void TARGET_Init(void);
void TARGET_RenderMarker(int PlayerID);
void TARGET_SetupTarget(int PlayerID);
void TARGET_ResetMomentums(int PlayerID);
u8   TARGET_UpdateMomentums(int PlayerID);      // 1 when the aim point was turned or pushed
void Target_RotateLeft(int PlayerID);
void Target_RotateRight(int PlayerID);
void Target_MoveForward(int PlayerID);
void Target_MoveBack(int PlayerID);
void PlaceBall_Set(int PlayerID, f32* targetPos);
void PlaceBall_ResetMomentums(int PlayerID);
u8   PlaceBall_UpdateMomentums(int PlayerID, f32 tappaScale);  // 0 when the placement point was stopped
void PlaceBall_MoveForward(int PlayerID);
void PlaceBall_MoveBack(int PlayerID);
void PlaceBall_MoveLeft(int PlayerID);
void PlaceBall_MoveRight(int PlayerID);
void PlaceBall_SetupTarget(int PlayerID);
void PlaceBall_ResetPBNetwork(void);
void GUI_UpdateWindUIData(void);
// weather.c
void Weather_Init(void);
void Weather_Shutdown_Empty(void);
void Weather_StartForHole(void);
void Weather_StopForHole(void);
// Swing.c
void SW_vDeInitForHole(void);
// uiProcessPolygon.c
void UI_InitForHole_Empty(void);
// GameMode.c
void GM_InitForHole(void);
void GM_vInitModuleONCE(void);
void GM_vCloseModuleONCE(void);
void GM_InitModule_PreDataStream(void);
void GM_InitModule_PostDataStream(void);
void GM_DeInitModule(void);
void GM_Update(void);
void GM_RestartHole(void);
f32  GM_GetGolferDistanceToPin(int nPlayer);
void GM_GolferConcede_Hole(int nPlayer);
void GM_CheckControllerPulled(void);
void GM_SetupCustomHoleSelection(void);
int  GM_vGetAllTimeRecordsHeld(SaveProfile* pProfile);
f32  GM_GetBonusProgress(SaveProfile* pProfile);

// Demo.c
void DEMO_Start(void);
void DEMO_ResetE3DemoTiming(void);
u8   DEMO_IsE3DemoTimedOut(void);
u8   DEMO_EnterE3AttractMode(void);
void DEMO_Restore(void);

// CaddieTips.c
void CTIP_ShowCaddieTip(int nPlayer);

// SpudUI.c
// What the HUD's special display can show. The numbers are over the round's holes before the current one,
// except the longest drive and putt, which are the round's so far.
typedef enum GUI_SpecialHudStats_t {
    GUI_SPUD_LONGEST_DRIVE = 0,         // yards
    GUI_SPUD_FAIRWAYS = 1,              // fairways hit, a percentage of all the holes
    GUI_SPUD_GREENS = 2,                // greens in regulation, a percentage
    GUI_SPUD_GIR_PUTTS = 3,             // putts on the greens hit in regulation
    GUI_SPUD_PUTTS_PER_HOLE = 4,
    GUI_SPUD_LONGEST_PUTT = 5,          // feet
    GUI_SPUD_PARS = 6,
    GUI_SPUD_BIRDIES = 7,
    GUI_SPUD_EAGLES = 8,
    GUI_SPUD_ALBATROSSES = 9,
    GUI_SPUD_BOGEYS = 10,
    GUI_SPUD_DOUBLE_BOGEYS = 11,        // or worse; never picked
    GUI_SPUD_PGATOUR = 12,              // only in the PGA TOUR season, with no number from the game
    GUI_SPUD_NO_STAT = 13,              // always 0, so never picked
    GUI_SPUD_NUM_STATS = 14,
    GUI_SPUD_NONE = 14,                 // nothing to show
    GUI_SPUD_GAMEBREAKER = 15           // plus the GameBreaker's reason
} GUI_SpecialHudStats_t;

void GUI_ClearSpecialHUDCounters(void);
void GUI_TriggerSpecialHUD(GUI_SpecialHudStats_t stat);
GUI_SpecialHudStats_t GUI_ChooseARelevantStatForSPUD(void);
f32  GUI_GetSPUDStat(int PlayerID, GUI_SpecialHudStats_t stat);

#endif
