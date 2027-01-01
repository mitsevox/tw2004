// pgatoursim.h: the PGA TOUR simulation (PGATourSimulation.c): the season statistics kept for every
// tour golfer.

#ifndef GAME_MODES_PGATOURSIM_H
#define GAME_MODES_PGATOURSIM_H

#include "game/save.h"     // the tour golfers, PgaStatCounts, PgaEntrantMC

// The tour statistics, in the order of every per-statistic table. The first 28 are worked out from
// one golfer's counts; the last three add up rankings in the others.
typedef enum GM_Pga_StatTypes_t {
    GM_PGA_STAT_NONE = -1,
    GM_PGA_STAT_DRIVING = 0,
    GM_PGA_STAT_FAIRWAYS = 1,
    GM_PGA_STAT_GIR = 2,
    GM_PGA_STAT_PUTTSPERROUND = 3,
    GM_PGA_STAT_PUTTING = 4,
    GM_PGA_STAT_SAVES = 5,
    GM_PGA_STAT_SCRAMBLING = 6,
    GM_PGA_STAT_BOUNCEBACK = 7,
    GM_PGA_STAT_HOLESPEREAGLE = 8,
    GM_PGA_STAT_BIRDIESPERROUND = 9,
    GM_PGA_STAT_PAR3BIRDS = 10,
    GM_PGA_STAT_PAR4BIRDS = 11,
    GM_PGA_STAT_PAR5BIRDS = 12,
    GM_PGA_STAT_BIRDIECONVERSION = 13,
    GM_PGA_STAT_SCORING = 14,
    GM_PGA_STAT_PARBREAKERS = 15,
    GM_PGA_STAT_PAR3PERFORMANCE = 16,
    GM_PGA_STAT_PAR4PERFORMANCE = 17,
    GM_PGA_STAT_PAR5PERFORMANCE = 18,
    GM_PGA_STAT_LONGESTDRIVE = 19,
    GM_PGA_STAT_LONGESTPUTT = 20,
    GM_PGA_STAT_TOTAL_EAGLES = 21,
    GM_PGA_STAT_TOTAL_BIRDIES = 22,
    GM_PGA_STAT_CONSECUTIVE_CUTS = 23,
    GM_PGA_STAT_SEASON_WINNINGS = 24,
    GM_PGA_STAT_CAREER_WINNINGS = 25,
    GM_PGA_STAT_ROUNDS = 26,
    GM_PGA_STAT_PLAYER_OF_YEAR_POINTS = 27,
    GM_PGA_STAT_SIMPLE_COUNT = 28,
    GM_PGA_STAT_ALLAROUND = 28,
    GM_PGA_STAT_TOTALDRIVING = 29,
    GM_PGA_STAT_COMPLEX1_COUNT = 30,
    GM_PGA_STAT_BALLSTRIKING = 30,
    GM_PGA_STAT_COUNT = 31
} GM_Pga_StatTypes_t;

// What the statistics screen shows in a statistic's played column: tournaments or rounds.
typedef enum GM_Pga_StatView {
    GM_PGA_STATVIEW_EVENTS = 0,
    GM_PGA_STATVIEW_ROUNDS = 1
} GM_Pga_StatView;

// A tour pro (0x68 bytes): the 'PGST' stream object's data.
typedef struct PgaPro {
    char szName[0x18];          // 0x00  (GM_PgaTourSim_GetNameFromGolferID)
    // The pro's season form, which the simulated holes follow (GM_PgaTourSim_SimEntrantStatsOnHole):
    f32  fDriveAvg;             // 0x18  driving distance (a drive: this plus 30 x a normal random number)
    f32  fFairwayPct;           // 0x1C  fairways hit, percent
    f32  fGIRPct;               // 0x20  greens in regulation, percent
    f32  fPuttAvg;              // 0x24  putts per round (per hole: this / 18)
    u8   unk28[4];
    f32  fSandSavePct;          // 0x2C  sand saves, percent
    u8   unk30[0x50 - 0x30];
    f32  fHistoricalRank;       // 0x50  lowest first gets the best target score
                                //       (HistoricalScoreRankCompareIncreasing)
    u8   unk54[4];
    f32  fPar3Avg;              // 0x58  scoring average on par 3s (GM_PgaTourSim_SimEntrantScoresOnHole)
    f32  fPar4Avg;              // 0x5C  on par 4s
    f32  fPar5Avg;              // 0x60  on par 5s
    s32  nCareerWinnings;       // 0x64  before the game's first season
} PgaPro;
LAYOUT_ASSERT(PgaPro, 0x68);
extern PgaPro gPgaPros[PGA_NUM_PROS];

// An entrant of the tournament being played, in memory (0x50 bytes; GetEntrantNonMCPtr).
typedef struct PgaEntrant {
    s32  nCurrentHole;          // 0x00
    s32  aHoleStrokes[18];      // 0x04
    s32  bInPlayoff;            // 0x4C
} PgaEntrant;
LAYOUT_ASSERT(PgaEntrant, 0x50);
extern PgaEntrant gPgaEntrants[PGA_MAX_ENTRANTS];

// The entrants in score order (0x400 bytes), rebuilt when the scores change.
#define PGA_SCORE_CUT       0x7FFFFFFF          // a cut entrant's score in the sorts: the worst
#define PGA_SCORE_WINNER    (-0x7FFFFFFF - 1)   // the winner's: the best
typedef struct PgaScoreRanking {
    s32  aEntrant[PGA_MAX_ENTRANTS];    // 0x000  the entrant in each row
    s32  aRank[PGA_MAX_ENTRANTS];       // 0x200  each entrant's place
} PgaScoreRanking;
LAYOUT_ASSERT(PgaScoreRanking, 0x400);
extern PgaScoreRanking gPgaScoreRanking;

// One golfer's value of a statistic, and as text (0x14 bytes).
typedef struct PgaStatValue {
    f32  fValue;                // 0x00
    char szValue[0x10];         // 0x04  GM_PgaTourSim_GetStatValString's text
} PgaStatValue;

// One statistic's ranking of every tour golfer (0x1324 bytes; one per statistic).
typedef struct PgaStatRanking {
    s32  aGolfer[PGA_NUM_GOLFERS];          // 0x000  the golfer in each row
    s32  aRank[PGA_NUM_GOLFERS];            // 0x2BC  each golfer's place
    PgaStatValue aValue[PGA_NUM_GOLFERS];   // 0x578  each golfer's value
} PgaStatRanking;
LAYOUT_ASSERT(PgaStatRanking, 0x1324);
extern PgaStatRanking gPgaStatRankings[GM_PGA_STAT_COUNT];

// What the statistic sort comparisons read (they get only two golfer ids): the statistic being
// ranked and the player whose profile holds the counts. nStat is GM_PGA_STAT_NONE outside a sort.
typedef struct PgaStatSort {
    s32  nStat;                 // 0x0
    s32  nPlayer;               // 0x4
} PgaStatSort;
extern PgaStatSort gPgaStatSort;

// What the score sort comparisons read.
typedef struct PgaScoreSort {
    int nPlayer;    // whose profile
} PgaScoreSort;
extern PgaScoreSort gPgaScoreSort;
// Per simple statistic: the Calc function that works it out from a golfer's counts.
extern u8 (*gPgaSimpleStatCalcs[GM_PGA_STAT_SIMPLE_COUNT])(PgaStatCounts* pCounts, f32* pfValue);
// Per statistic: its sort comparison, StatRankDecreasing (higher is better) or StatRankIncreasing (lower).
extern s32 (*gPgaStatCompares[GM_PGA_STAT_COUNT])(const void* pA, const void* pB);
// Per statistic: whether the statistics screen shows tournaments or rounds played beside it.
extern GM_Pga_StatView gPgaStatViews[GM_PGA_STAT_COUNT];
extern s32 gPgaStatDecimals[32];  // per statistic: the decimal places GM_PgaTourSim_GetStatValString prints
extern u8  gbStatsDirty;          // the statistics need working out again
extern u8  gbScoresDirty;         // the score ranking needs sorting again
extern u8  gbPgaUserQuit;
extern s32 gPgaUserPlayoffScore;  // the player's playoff strokes (GM_PgaTourSim_SetUserEntrantHoleStrokes)

// PGATourSimulation.c functions other files call.
void  PGATourSimulation_OpenONCE(void);
void  PGATourSimulation_CloseONCE(void);
void  GM_PgaTourSim_ClearAllSeasons(TourSeason* pTour);
void  GM_PgaTourSim_ClearSeason(TourSeason* pTour);
void  GM_PgaTourSim_SimRound(int nPlayer, SeasonEvent* pEvent, int nRound, int n, int uFlags);
void  GM_PgaTourSim_ResetTournament(int nPlayer);
void  GM_PgaTourSim_CutBadGolfers(int nPlayer);
void  GM_PgaTourSim_CutEntrant(int nPlayer, int nEntrant);
void  GM_PgaTourSim_CommitRoundScores(int nPlayer);
u8    GM_PgaTourSim_DidUserQuit(s32 nPlayer);
void  GM_PgaTourSim_SetUserQuit(int nPlayer, u8 b);
void  GM_PgaTourSim_ResetHoleScores(int nPlayer);
void  GM_PgaTourSim_SimTournamentWinner(int nPlayer);
s32   GM_PgaTourSim_GetNumEntrants(int nPlayer);
s32   GM_PgaTourSim_GetNumFirstPlaceEntrants(int nPlayer);
char* GM_PgaTourSim_GetNameFromGolferID(int nPlayer, int nGolfer);
u8    GM_PgaTourSim_IsEntrantUser(int nPlayer, int nEntrant);
s32   GM_PgaTourSim_GetScoreRankFromEntrantID(int nPlayer, int nEntrant);
s32   GM_PgaTourSim_GetGolferIDFromEntrantID(int nPlayer, int nEntrant);
s32   GM_PgaTourSim_GetTotalScoreFromEntrantID(int nPlayer, int nEntrant, u8 b);
// The entrant's score to par so far
int   GM_PgaTourSim_GetRelativeScoreFromEntrantID(int nPlayer, int nEntrant, u8 b);
s32   GM_PgaTourSim_GetBestOpponentRelativeScore(int nPlayer, u8 b);
s32   GM_PgaTourSim_GetRoundScoreFromEntrantID(int nPlayer, int nEntrant, int nRound);
u8    GM_PgaTourSim_GetWasCutFromEntrantID(int nPlayer, int nEntrant);
s32   GM_PgaTourSim_GetEntrantIDFromScoreRow(int nPlayer, int nRow);
// Another entrant holds the same place (a tie)
u8    GM_PgaTourSim_IsEntrantTied(int nPlayer, int nEntrant);
void  GM_PgaTourSim_SetUserEntrantHoleStrokes(int nPlayer, int nStrokes);
void  GM_PgaTourSim_AdvancePlayer(int nPlayer, int nHole);
void  GM_PgaTourSim_AdvanceField(int nPlayer);
s32   GM_PgaTourSim_GetCurrentHoleFromEntrantID(int nPlayer, int nEntrant);
s32   GM_PgaTourSim_GetLeaderboardWinningsFromEntrantID(int nPlayer, int nEntrant);
void  GM_PgaTourSim_SimStats(int nPlayer);
void  GM_PgaTourSim_InitPlayoff(int nPlayer);
s32   GM_PgaTourSim_GetNumPlayoffEntrants(int nPlayer);
u8    GM_PgaTourSim_EntrantIsInPlayoff(int nPlayer, int nEntrant);
void  GM_PgaTourSim_UpdatePlayoffs(int nPlayer, int nHole);
s32   GM_PgaTourSim_GetBestOpponentPlayoffHoleScore(int nPlayer, int nHole);
void  GM_PgaTourSim_SetStatsDirty(u8 bDirty);
void  GM_PgaTourSim_SetScoresDirty(u8 bDirty);
void  GM_PgaTourSim_GetStatValString(GM_Pga_StatTypes_t nStat, f32 fValue, char* szOut);
s32   GM_PgaTourSim_GetStatRankFromGolferID(int nPlayer, int nGolfer, GM_Pga_StatTypes_t nStat);
f32   GM_PgaTourSim_GetStatValueFromGolferID(int nPlayer, int nGolfer, GM_Pga_StatTypes_t nStat);
// No golfer beats its value
u8    GM_PgaTourSim_IsLeaderForStat(int nPlayer, int nGolfer, GM_Pga_StatTypes_t nStat);
s32   GM_PgaTourSim_GetGolferIDFromStatRow(int nPlayer, GM_Pga_StatTypes_t nStat, int nRow);
GM_Pga_StatView GM_PgaTourSim_GetStatView(GM_Pga_StatTypes_t nStat);
s32   GM_PgaTourSim_GetNEventsFromGolferID(int nPlayer, int nGolfer);  // the golfer's tournaments this season
s32   GM_PgaTourSim_GetNRoundsFromGolferID(int nPlayer, int nGolfer);  // the golfer's rounds this season

// ---- fe_stats.c: the tour statistics screen ----

// How a statistic's value is printed.
typedef enum StatsUnits_t {
    UNITS_NONE = 0,
    UNITS_MONEY = 1,
    UNITS_YARDS = 2,
    UNITS_PERCENT = 3
} StatsUnits_t;

// The screen's rows, one per category.
typedef enum StatsCategory {
    FE_STATS_SEASON_MONEY = 0,
    FE_STATS_CAREER_MONEY = 1,
    FE_STATS_ALL_AROUND = 2,
    FE_STATS_ROUNDS = 3,
    FE_STATS_SCORING = 4,
    FE_STATS_TOTAL_DRIVING = 5,
    FE_STATS_LONGEST_DRIVE = 6,
    FE_STATS_DRIVING_DISTANCE = 7,
    FE_STATS_DRIVING_ACCURACY = 8,
    FE_STATS_BALL_STRIKING = 9,
    FE_STATS_GIR = 10,
    FE_STATS_PUTTS_PER_ROUND = 11,
    FE_STATS_PUTTING = 12,
    FE_STATS_SAND_SAVES = 13,
    FE_STATS_SCRAMBLING = 14,
    FE_STATS_BOUNCE_BACK = 15,
    FE_STATS_CONSECUTIVE_CUTS = 16,
    FE_STATS_TOTAL_EAGLES = 17,
    FE_STATS_HOLES_PER_EAGLE = 18,
    FE_STATS_TOTAL_BIRDIES = 19,
    FE_STATS_BIRDIE_AVERAGE = 20,
    FE_STATS_PAR3_BIRDIES = 21,
    FE_STATS_PAR4_BIRDIES = 22,
    FE_STATS_PAR5_BIRDIES = 23,
    FE_STATS_BIRDIE_CONVERSION = 24,
    FE_STATS_PAR_BREAKERS = 25,
    FE_STATS_PAR3_PERFORMANCE = 26,
    FE_STATS_PAR4_PERFORMANCE = 27,
    FE_STATS_PAR5_PERFORMANCE = 28,
    FE_STATS_NUM_CATEGORIES = 29
} StatsCategory;

#define FE_STATS_USER_ROW (-1)          // the leader board row that asks for the player's own line

extern char* gStatsCategoryTitles[FE_STATS_NUM_CATEGORIES];                 // per category: its title
extern GM_Pga_StatTypes_t gStatsCategoryStats[FE_STATS_NUM_CATEGORIES];     // per category: its statistic
extern StatsUnits_t gStatsCategoryUnits[FE_STATS_NUM_CATEGORIES];           // per category: its value's units
extern s32 gStatsActiveCategory;        // the category the leader board shows (StatsCategory)

#endif
