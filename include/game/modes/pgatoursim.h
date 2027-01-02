// pgatoursim.h: the PGA TOUR simulation (PGATourSimulation.c): the season statistics kept for every
// tour golfer.

#ifndef GAME_MODES_PGATOURSIM_H
#define GAME_MODES_PGATOURSIM_H

#include "game/save.h"     // the tour golfers, GM_Pga_StatCounts, PgaTourSim_Entrant_MC_t

// The tour statistics, in the order of every per-statistic table. The first
// GM_PGA_STAT_SIMPLE_COUNT are worked out from one golfer's counts; the rest add up places in others.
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
#define PGA_NUM_HISTORICAL_STATS 19     // GM_PGA_STAT_DRIVING .. GM_PGA_STAT_PAR5PERFORMANCE
typedef struct GM_Pga_HistoricalStats_t {
    char name[0x18];            // 0x00
    f32  stat[PGA_NUM_HISTORICAL_STATS];    // 0x18  per GM_Pga_StatTypes_t: the pro's historical value
    u32  careerWinnings;        // 0x64  before the game's first season
} GM_Pga_HistoricalStats_t;
LAYOUT_ASSERT(GM_Pga_HistoricalStats_t, 0x68);
extern GM_Pga_HistoricalStats_t gPgaPros[PGA_NUM_PROS];

// An entrant of the tournament being played, in memory (0x50 bytes; GetEntrantNonMCPtr).
typedef struct PgaTourSim_Entrant_NonMC_t {
    s32  nCurrentHole;          // 0x00
    s32  nHoleStrokes[18];      // 0x04
    s32  bInPlayoff;            // 0x4C
} PgaTourSim_Entrant_NonMC_t;
LAYOUT_ASSERT(PgaTourSim_Entrant_NonMC_t, 0x50);
extern PgaTourSim_Entrant_NonMC_t gPgaEntrants[PGA_MAX_ENTRANTS];

// The entrants in score order (0x400 bytes), rebuilt when the scores change.
#define PGA_SCORE_CUT       0x7FFFFFFF          // a cut entrant's score in the sorts: the worst
#define PGA_SCORE_WINNER    (-0x7FFFFFFF - 1)   // the winner's: the best
typedef struct PgaTourSim_TournamentScores_t {
    s32  aEntrants[PGA_MAX_ENTRANTS];   // 0x000  the entrant in each row
    s32  aRanks[PGA_MAX_ENTRANTS];      // 0x200  each entrant's place
} PgaTourSim_TournamentScores_t;
LAYOUT_ASSERT(PgaTourSim_TournamentScores_t, 0x400);
extern PgaTourSim_TournamentScores_t gPgaScoreRanking;

// One golfer's value of a statistic, and as text (0x14 bytes).
typedef struct PgaTourSim_SeasonStatValue_t {
    f32  fValue;                // 0x00
    char szValue[0x10];         // 0x04  GM_PgaTourSim_GetStatValString's text
} PgaTourSim_SeasonStatValue_t;

// One statistic's ranking of every tour golfer (0x1324 bytes; one per statistic).
typedef struct PgaTourSim_SeasonStats_t {
    s32  aGolfers[PGA_NUM_GOLFERS];         // 0x000  the golfer in each row
    s32  aRanks[PGA_NUM_GOLFERS];           // 0x2BC  each golfer's place
    PgaTourSim_SeasonStatValue_t aValues[PGA_NUM_GOLFERS];  // 0x578  each golfer's value
} PgaTourSim_SeasonStats_t;
LAYOUT_ASSERT(PgaTourSim_SeasonStats_t, 0x1324);
extern PgaTourSim_SeasonStats_t gPgaStatRankings[GM_PGA_STAT_COUNT];

// What the statistic sort comparisons read (they get only two golfer ids): the statistic being
// ranked and the player whose profile holds the counts. nStat is GM_PGA_STAT_NONE outside a sort.
typedef struct GM_Pga_StatSortData {
    GM_Pga_StatTypes_t nStat;   // 0x0
    PlayerNumber_t nPlayer;     // 0x4
} GM_Pga_StatSortData;
extern GM_Pga_StatSortData gPgaStatSort;

// What the score sort comparisons read.
typedef struct GM_Pga_ScoreSortData {
    PlayerNumber_t nPlayer;     // whose profile
} GM_Pga_ScoreSortData;
extern GM_Pga_ScoreSortData gPgaScoreSort;
typedef u8 (*CalcStat)(GM_Pga_StatCounts* pStatCounts, f32* pVal);
// Per simple statistic: the Calc function that works it out from a golfer's counts.
extern CalcStat gPgaSimpleStatCalcs[GM_PGA_STAT_SIMPLE_COUNT];
// Per statistic: its sort comparison, StatRankDecreasing (higher is better) or StatRankIncreasing (lower).
extern s32 (*gPgaStatCompares[GM_PGA_STAT_COUNT])(const void* arg1, const void* arg2);
// Per statistic: whether the statistics screen shows tournaments or rounds played beside it.
extern GM_Pga_StatView gPgaStatViews[GM_PGA_STAT_COUNT];
extern s32 gPgaStatDecimals[32];  // per statistic: the decimal places GM_PgaTourSim_GetStatValString prints
extern u8  gbStatsDirty;          // the statistics need working out again
extern u8  gbScoresDirty;         // the score ranking needs sorting again
extern u8  gbPgaUserQuit;
extern s32 gPgaUserPlayoffScore;  // the player's playoff strokes (GM_PgaTourSim_SetUserEntrantHoleStrokes)

// GM_PgaTourSim_SimRound's flags. The tour passes none of them, or USER_ENTERED and USER_TEES_OFF together.
typedef enum PgaTourSim_SimRound_Flags_t {
    PGATOURSIM_SIMROUND_USER_ENTERED = 0x1,     // the player is in the field (read in a first round)
    PGATOURSIM_SIMROUND_SIM_USER = 0x2,         // the player's holes are simulated too
    PGATOURSIM_SIMROUND_USER_TEES_OFF = 0x4     // the player is about to play the round
} PgaTourSim_SimRound_Flags_t;

// PGATourSimulation.c functions other files call.
void  PGATourSimulation_OpenONCE(void);
void  PGATourSimulation_CloseONCE(void);
void  GM_PgaTourSim_ClearAllSeasons(SeasonInfo* pSeason);
void  GM_PgaTourSim_ClearSeason(SeasonInfo* pSeason);
void  GM_PgaTourSim_SimRound(PlayerNumber_t userID, PGATourSeason_EventData* pEventInfo, int round,
                             int lowRoundScore, PgaTourSim_SimRound_Flags_t flags);
void  GM_PgaTourSim_ResetTournament(PlayerNumber_t userID);
void  GM_PgaTourSim_CutBadGolfers(PlayerNumber_t userID);
void  GM_PgaTourSim_CutEntrant(PlayerNumber_t userID, int entrantID);
void  GM_PgaTourSim_CommitRoundScores(PlayerNumber_t userID);
u8    GM_PgaTourSim_DidUserQuit(PlayerNumber_t userID);
void  GM_PgaTourSim_SetUserQuit(PlayerNumber_t userID, u8 userQuit);
void  GM_PgaTourSim_ResetHoleScores(PlayerNumber_t userID);
void  GM_PgaTourSim_SimTournamentWinner(PlayerNumber_t userID);
s32   GM_PgaTourSim_GetNumEntrants(PlayerNumber_t userID);
s32   GM_PgaTourSim_GetNumFirstPlaceEntrants(PlayerNumber_t userID);
void  GM_PgaTourSim_GetStatValString(GM_Pga_StatTypes_t statType, f32 val, char* valstr);
char* GM_PgaTourSim_GetNameFromGolferID(PlayerNumber_t userID, int golferID);
s32   GM_PgaTourSim_GetStatRankFromGolferID(PlayerNumber_t userID, int golferID, GM_Pga_StatTypes_t stat);
f32   GM_PgaTourSim_GetStatValueFromGolferID(PlayerNumber_t userID, int golferID, GM_Pga_StatTypes_t stat);
s32   GM_PgaTourSim_GetGolferIDFromStatRow(PlayerNumber_t userID, GM_Pga_StatTypes_t stat, int row);
u8    GM_PgaTourSim_IsLeaderForStat(PlayerNumber_t userID, int golferID, GM_Pga_StatTypes_t stat);
GM_Pga_StatView GM_PgaTourSim_GetStatView(GM_Pga_StatTypes_t stat);
s32   GM_PgaTourSim_GetNEventsFromGolferID(PlayerNumber_t userID, int golferID);
s32   GM_PgaTourSim_GetNRoundsFromGolferID(PlayerNumber_t userID, int golferID);
u8    GM_PgaTourSim_IsEntrantUser(PlayerNumber_t userID, int entrantID);
s32   GM_PgaTourSim_GetScoreRankFromEntrantID(PlayerNumber_t userID, int entrantID);
s32   GM_PgaTourSim_GetGolferIDFromEntrantID(PlayerNumber_t userID, int entrantID);
s32   GM_PgaTourSim_GetTotalScoreFromEntrantID(PlayerNumber_t userID, int entrantID, u8 includeCurrHole);
int   GM_PgaTourSim_GetRelativeScoreFromEntrantID(PlayerNumber_t userID, int entrantID, u8 includeCurrHole);
s32   GM_PgaTourSim_GetBestOpponentRelativeScore(PlayerNumber_t userID, u8 includeCurrHole);
s32   GM_PgaTourSim_GetRoundScoreFromEntrantID(PlayerNumber_t userID, int entrantID, int round);
u8    GM_PgaTourSim_GetWasCutFromEntrantID(PlayerNumber_t userID, int entrantID);
s32   GM_PgaTourSim_GetEntrantIDFromScoreRow(PlayerNumber_t userID, int row);
u8    GM_PgaTourSim_IsEntrantTied(PlayerNumber_t userID, int entrantID);
void  GM_PgaTourSim_SetUserEntrantHoleStrokes(PlayerNumber_t playerID, int strokes);
void  GM_PgaTourSim_AdvancePlayer(PlayerNumber_t userID, int holeNum);
void  GM_PgaTourSim_AdvanceField(PlayerNumber_t userID);
s32   GM_PgaTourSim_GetCurrentHoleFromEntrantID(PlayerNumber_t userID, int entrantID);
s32   GM_PgaTourSim_GetLeaderboardWinningsFromEntrantID(PlayerNumber_t userID, int entrantID);
void  GM_PgaTourSim_SimStats(PlayerNumber_t userID);
void  GM_PgaTourSim_InitPlayoff(PlayerNumber_t userID);
s32   GM_PgaTourSim_GetNumPlayoffEntrants(PlayerNumber_t userID);
u8    GM_PgaTourSim_EntrantIsInPlayoff(PlayerNumber_t userID, int entrantID);
void  GM_PgaTourSim_UpdatePlayoffs(PlayerNumber_t userID, int holeNum);
s32   GM_PgaTourSim_GetBestOpponentPlayoffHoleScore(PlayerNumber_t userID, int holeNum);
void  GM_PgaTourSim_SetStatsDirty(u8 val);
void  GM_PgaTourSim_SetScoresDirty(u8 val);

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
