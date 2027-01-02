// PGATourSimulation.c: the simulated field of the PGA TOUR career (GameModeDriverPGATour.c): the entrants,
// their scores hole by hole, the cut, playoffs, prizes and the player's awards, and every tour golfer's
// season statistics and rankings. What a save keeps of it is in the profile's SeasonInfo.

#include "engine.h"
#include "game.h"
#include "game/save.h"
#include "game/earnings.h"
#include "game/modes/pgatoursim.h"
#include "game/modes/pgatour.h"

static PgaTourSim_Entrant_MC_t* GetEntrantMCPtr(PlayerNumber_t userID, int entrantID);
static PgaTourSim_Entrant_NonMC_t* GetEntrantNonMCPtr(int entrantID);
static void PGATourSimulation_LoadPGSTFromStream(TStreamData* pObject);
static void GM_PgaTourSim_PassEntrant(PlayerNumber_t userID, int entrantID);
static void CommitEntrantRoundScore(PlayerNumber_t userID, int entrantID);
static void GM_PgaTourSim_CheckEndOfTournamentAward(PlayerNumber_t userID, u8 bUserEntered, u8 bUserWon);
static void GM_PgaTourSim_SelectEntrants(PgaTourSim_Entrant_MC_t* pEntrants, s16* pNEntrants, u8 userEntered);
static s32  IntCompareIncreasing(const void* arg1, const void* arg2);
static s32  HistoricalScoreRankCompareIncreasing(const void* arg1, const void* arg2);
static void GM_PgaTourSim_DetermineTargetScores(PlayerNumber_t userID, int lowRoundScore);
static s32  GetLastHoleToScore(PlayerNumber_t userID, int entrantID, u8 includeCurrHole);
static s32  CalculateCutRow(PlayerNumber_t userID);
static s32  FindFirstCutEntrantIndex(PlayerNumber_t userID);
static void GM_PgaTourSim_SimEntrantScoresOnHole(PlayerNumber_t userID, int round, int entrantID,
                                                 int holeNum);
static s32  TotalEntrantHoleScores(int entrantID);
static void GM_PgaTourSim_SimAdjustEntrantScores(PlayerNumber_t userID, int entrantID, int round);
static void GM_PgaTourSim_SimEntrantStatsOnHole(PlayerNumber_t userID, int round, int entrantID, int holeNum);
static void CalcAllStatsIfDirty(PlayerNumber_t userID);
static void CalcScoreRankings(PlayerNumber_t userID);
static void CalcScoreRankingsForCutEntrants(PlayerNumber_t userID);
static void CalcScoreRankingsIfDirty(PlayerNumber_t userID);
static void CalcRankingsForStat(PlayerNumber_t userID, GM_Pga_StatTypes_t statType);
static void CalcSimplePlayerStats(PlayerNumber_t userID, int golferID);
static void CalcAllSimpleStats(PlayerNumber_t userID);
static void CalcAllSimpleRankings(PlayerNumber_t userID);
static void CalcComplex1PlayerStats(int golferID);
static void CalcAllComplex1Stats(void);
static void CalcAllComplex1Rankings(PlayerNumber_t userID);
static void CalcComplex2PlayerStats(int golferID);
static void CalcAllComplex2Stats(void);
static void CalcAllComplex2Rankings(PlayerNumber_t userID);
static void CalcAllStats(PlayerNumber_t userID);
static u8   CalcDrivingDistance(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   SafeDivide(u32 top, u32 bottom, f32* pVal);
static u8   CalcAccuracy(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   SafeDividePct(u32 top, u32 bottom, f32* pVal);
static u8   CalcGIR(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcPuttsPerRound(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcPuttingAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcSandSave(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcScrambling(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcBounceBack(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcHolesPerEagle(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcBirdieAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcPar3BirdieAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcPar4BirdieAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcPar5BirdieAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcBirdieConversion(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcScoringAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcParBreakers(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcPar3ScoringAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcPar4ScoringAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcPar5ScoringAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcLongestDrive(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcLongestPutt(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcTotalEagles(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcTotalBirdies(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcConsecutiveCuts(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcSeasonWinnings(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcCareerWinnings(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcRounds(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static u8   CalcPlayerOfYearPoints(GM_Pga_StatCounts* pStatCounts, f32* pVal);
static void CalcAllAroundScore(int golferID, f32* pVal);
static void CalcTotalDriving(int golferID, f32* pVal);
static void CalcBallStriking(int golferID, f32* pVal);
static void SplitWinnings(PlayerNumber_t userID, int cash, int splitStart, int splitNWays);
static void GM_PgaTourSim_DistributeWinnings(PlayerNumber_t userID, int purse, int firstPrize);
static s32  StatRankIncreasing(const void* arg1, const void* arg2);
static s32  StatRankDecreasing(const void* arg1, const void* arg2);
static s32  TournamentRankIncreasing(const void* arg1, const void* arg2);
static s32  TournamentRankIncreasingForCutEntrants(const void* arg1, const void* arg2);
static void PlayPGAAwardVideo(int movieIndex, int numRandom);

// The statistic and the player the statistic sort comparisons read, set around each ranking's qsort
// (nStat GM_PGA_STAT_NONE outside one).
GM_Pga_StatSortData gPgaStatSort = { GM_PGA_STAT_NONE, 0 };
// The player whose profile the score sort comparisons read, set around the score order's qsorts.
GM_Pga_ScoreSortData gPgaScoreSort = { 0 };
u8 gbStatsDirty = 1;            // the statistics need working out again (CalcAllStatsIfDirty)
u8 gbScoresDirty = 1;           // the score order needs sorting again (CalcScoreRankingsIfDirty)

GM_Pga_HistoricalStats_t gPgaPros[PGA_NUM_PROS];        // the tour pros ('PGST' stream object)
PgaTourSim_SeasonStats_t gPgaStatRankings[GM_PGA_STAT_COUNT];   // each statistic's values and ranking
PgaTourSim_Entrant_NonMC_t gPgaEntrants[PGA_MAX_ENTRANTS];      // the entrants' holes, not saved
PgaTourSim_TournamentScores_t gPgaScoreRanking;         // the entrants in score order, and places

s32 gPgaUserPlayoffScore;       // the player's strokes on the playoff hole being played
u8  gbPgaUserQuit;              // the player quit the tour round (GM_PgaTourSim_DidUserQuit)

// Per simple statistic: the function that works it out from one golfer's season counts.
CalcStat gPgaSimpleStatCalcs[GM_PGA_STAT_SIMPLE_COUNT] = {
    CalcDrivingDistance, CalcAccuracy, CalcGIR, CalcPuttsPerRound, CalcPuttingAvg, CalcSandSave,
    CalcScrambling, CalcBounceBack, CalcHolesPerEagle, CalcBirdieAvg, CalcPar3BirdieAvg,
    CalcPar4BirdieAvg, CalcPar5BirdieAvg, CalcBirdieConversion, CalcScoringAvg, CalcParBreakers,
    CalcPar3ScoringAvg, CalcPar4ScoringAvg, CalcPar5ScoringAvg, CalcLongestDrive, CalcLongestPutt,
    CalcTotalEagles, CalcTotalBirdies, CalcConsecutiveCuts, CalcSeasonWinnings, CalcCareerWinnings,
    CalcRounds, CalcPlayerOfYearPoints,
};
// Per statistic: its ranking's sort comparison, StatRankDecreasing where higher is better,
// StatRankIncreasing where lower is (GM_PgaTourSim_IsLeaderForStat compares the same way).
s32 (*gPgaStatCompares[GM_PGA_STAT_COUNT])(const void* arg1, const void* arg2) = {
    StatRankDecreasing, StatRankDecreasing, StatRankDecreasing, StatRankIncreasing, StatRankIncreasing,
    StatRankDecreasing, StatRankDecreasing, StatRankDecreasing, StatRankIncreasing, StatRankDecreasing,
    StatRankDecreasing, StatRankDecreasing, StatRankDecreasing, StatRankDecreasing, StatRankIncreasing,
    StatRankDecreasing, StatRankIncreasing, StatRankIncreasing, StatRankIncreasing, StatRankDecreasing,
    StatRankDecreasing, StatRankDecreasing, StatRankDecreasing, StatRankDecreasing, StatRankDecreasing,
    StatRankDecreasing, StatRankDecreasing, StatRankDecreasing, StatRankIncreasing, StatRankIncreasing,
    StatRankIncreasing,
};
// Per statistic: whether the statistics screen's played column shows the golfer's tournaments or
// rounds.
GM_Pga_StatView gPgaStatViews[GM_PGA_STAT_COUNT] = {
    GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS,
    GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS,
    GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS,
    GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS,
    GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS,
    GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_ROUNDS, GM_PGA_STATVIEW_EVENTS,
    GM_PGA_STATVIEW_EVENTS, GM_PGA_STATVIEW_EVENTS, GM_PGA_STATVIEW_EVENTS, GM_PGA_STATVIEW_EVENTS,
    GM_PGA_STATVIEW_EVENTS, GM_PGA_STATVIEW_EVENTS, GM_PGA_STATVIEW_ROUNDS,
};
// Per statistic: the decimal places GM_PgaTourSim_GetStatValString prints (one entry more than
// there are statistics).
s32 gPgaStatDecimals[32] = {
    1, 1, 1, 2, 3, 1, 1, 1, 1, 2, 1, 1, 1, 1, 2, 1, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

// An entrant's record in the player's save profile: its golfer, target score, round scores, cut and
// prize money.
static PgaTourSim_Entrant_MC_t* GetEntrantMCPtr(PlayerNumber_t userID, int entrantID) {
    return &gpSaveData[userID].tour.field.aEntrants[entrantID];
}

// An entrant's record of the round being played, in memory only: its current hole, its strokes on each
// hole and whether it is in the playoff.
static PgaTourSim_Entrant_NonMC_t* GetEntrantNonMCPtr(int entrantID) {
    return &gPgaEntrants[entrantID];
}

// Registers the loader of the 'PGST' stream object, the tour pros.
void PGATourSimulation_OpenONCE(void) {
    Stream_RegisterLoadChunkCallback('PGST', PGATourSimulation_LoadPGSTFromStream);
}

void PGATourSimulation_CloseONCE(void) {
    Stream_UnregisterLoadChunkCallback('PGST');
}

static void PGATourSimulation_LoadPGSTFromStream(TStreamData* pObject) {
    Stream_StreamLoadFixedSize(pObject, sizeof(gPgaPros), gPgaPros);
}

// Starts a profile's PGA TOUR from scratch, when the profile is reset (UserInfo_ResetUserInfo) or a
// created golfer is saved over it (GM_vSaveCreatedPlayerToSlot). The tournaments' champions and the
// pros' career winnings start from the tour's own data; all the rest is zero.
void GM_PgaTourSim_ClearAllSeasons(SeasonInfo* pSeason) {
    int i;

    Mem_set(pSeason, 0, sizeof(*pSeason));
    for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
        strcpy(pSeason->aEvents[i].szChampName, GameModeDriverPGATour_GetInitialChampName(i));
        pSeason->aEvents[i].nChampScore = GameModeDriverPGATour_GetInitialChampScore(i);
    }
    for (i = 0; i < PGA_NUM_PROS; i++) {
        pSeason->aStats[i].careerWinnings = gPgaPros[i].careerWinnings;
    }
}

// For a new season: clears every tour golfer's counts up to the career ones (the cuts made in a row, the
// career winnings and wins), which go on.
void GM_PgaTourSim_ClearSeason(SeasonInfo* pSeason) {
    int i;

    for (i = 0; i < PGA_NUM_GOLFERS; i++) {
        Mem_set(&pSeason->aStats[i], 0,
                (u8*)&pSeason->aStats[0].nCareerStatStart - (u8*)&pSeason->aStats[0]);
    }
}

// Plays a round of a tournament for the field. A tournament's first round also picks the field and its
// target scores; lowRoundScore is the lowest a target can be: a four-round total, to par
// (TourEvent.aFieldLowScore).
// Every entrant who was not cut has all 18 holes simulated at once; the player's are left out (no caller
// passes PGATOURSIM_SIMROUND_SIM_USER).
// When the player is about to play the round (PGATOURSIM_SIMROUND_USER_TEES_OFF), the player starts on the
// first hole and each other entrant on a random one; its strokes on later holes are not counted until
// it gets there, and the round is saved after the player's (GameModeDriverPGATour_CheckAdvanceTournament).
// Otherwise the round is finished here, with the cut if it is the second.
void GM_PgaTourSim_SimRound(PlayerNumber_t userID, PGATourSeason_EventData* pEventInfo, int round,
                            int lowRoundScore, PgaTourSim_SimRound_Flags_t flags) {
    s32 nEntrants;
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC;
    int iHoleNum;
    int iEntrant;

    Mem_set(&gPgaScoreRanking, 0, sizeof(gPgaScoreRanking));
    gbScoresDirty = 1;
    Mem_set(gPgaEntrants, 0, sizeof(gPgaEntrants));
    if (round == 0) {
        pEventInfo->nEventPar = 0;
        pEventInfo->nUserBracket = GameModeDriverPGATour_GetCurrentBracket(userID);
        GM_PgaTourSim_ResetTournament(userID);
        GM_PgaTourSim_SelectEntrants(gpSaveData[userID].tour.field.aEntrants,
                                     &gpSaveData[userID].tour.field.nEntrants,
                                     flags & PGATOURSIM_SIMROUND_USER_ENTERED);
        GM_PgaTourSim_DetermineTargetScores(userID, lowRoundScore);
    }
    pEventInfo->nEventPar += (u16)GM_GetCurrentCourseTotalPar(gSession.nTeeSet[0]);
    nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    for (iEntrant = 0; iEntrant < nEntrants; iEntrant++) {
        if (!GM_PgaTourSim_GetWasCutFromEntrantID(userID, iEntrant)
            && (!GM_PgaTourSim_IsEntrantUser(userID, iEntrant) || (flags & PGATOURSIM_SIMROUND_SIM_USER))) {
            for (iHoleNum = 0; iHoleNum < 18; iHoleNum++) {
                GM_PgaTourSim_SimEntrantScoresOnHole(userID, round, iEntrant, iHoleNum);
            }
            GM_PgaTourSim_SimAdjustEntrantScores(userID, iEntrant, round);
        }
    }
    if (!(flags & PGATOURSIM_SIMROUND_USER_TEES_OFF)) {
        GM_PgaTourSim_SimStats(userID);
    }
    if (!(flags & PGATOURSIM_SIMROUND_USER_TEES_OFF)) {
        for (iEntrant = 0; iEntrant < nEntrants; iEntrant++) {
            GetEntrantNonMCPtr(iEntrant)->nCurrentHole = 18;
        }
        GM_PgaTourSim_CommitRoundScores(userID);
        GM_PgaTourSim_ResetHoleScores(userID);
    }
    if (round == 1 && !(flags & PGATOURSIM_SIMROUND_USER_TEES_OFF)) {
        GM_PgaTourSim_CutBadGolfers(userID);
    }
    if (flags & PGATOURSIM_SIMROUND_USER_TEES_OFF) {
        pEntrant_NonMC = GetEntrantNonMCPtr(PGA_USER_ENTRANT);
        pEntrant_NonMC->nCurrentHole = 0;
        for (iEntrant = 1; iEntrant < nEntrants; iEntrant++) {
            pEntrant_NonMC = GetEntrantNonMCPtr(iEntrant);
            pEntrant_NonMC->nCurrentHole = Misc_RandFunc(RANDOM_GAME) % 18;
        }
    }
}

// Empties the saved field, with no winner yet: as a tournament starts, or when the player quits its
// first round.
void GM_PgaTourSim_ResetTournament(PlayerNumber_t userID) {
    Mem_set(&gpSaveData[userID].tour.field, 0, sizeof(PgaTourSim_Tournament_MC_t));
    gpSaveData[userID].tour.field.nWinner = -1;
}

// Makes the cut after the second round: the entrants above the cut row (CalculateCutRow) in the score
// order play on, the rest are out.
void GM_PgaTourSim_CutBadGolfers(PlayerNumber_t userID) {
    s32 i;
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    s32 cutRow = CalculateCutRow(userID);

    for (i = 0; i < cutRow; i++) {
        GM_PgaTourSim_PassEntrant(userID, gPgaScoreRanking.aEntrants[i]);
    }
    for (i = cutRow; i < nEntrants; i++) {
        GM_PgaTourSim_CutEntrant(userID, gPgaScoreRanking.aEntrants[i]);
    }
}

// An entrant made the cut: one more in a row for its golfer.
static void GM_PgaTourSim_PassEntrant(PlayerNumber_t userID, int entrantID) {
    PgaTourSim_Entrant_MC_t* pEntrant_MC = GetEntrantMCPtr(userID, entrantID);
    GM_Pga_StatCounts* pStatCounts = &gpSaveData[userID].tour.aStats[pEntrant_MC->nGolfer];

    pStatCounts->nConsecutiveCuts++;
}

// An entrant missed the cut, which ends its golfer's run of cuts made. Also how the player leaves a
// tournament given up for a later one (GameModeDriverPGATour_SkipToEvent).
void GM_PgaTourSim_CutEntrant(PlayerNumber_t userID, int entrantID) {
    PgaTourSim_Entrant_MC_t* pEntrant_MC = GetEntrantMCPtr(userID, entrantID);
    GM_Pga_StatCounts* pStatCounts = &gpSaveData[userID].tour.aStats[pEntrant_MC->nGolfer];

    pEntrant_MC->bWasCut = 1;
    pStatCounts->nConsecutiveCuts = 0;
    gbScoresDirty = 1;
}

// Saves an entrant's strokes on the holes it has finished as its score for the current round.
static void CommitEntrantRoundScore(PlayerNumber_t userID, int entrantID) {
    PgaTourSim_Entrant_MC_t* pEntrant_MC = GetEntrantMCPtr(userID, entrantID);
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC = GetEntrantNonMCPtr(entrantID);
    s32 iHoleNum;

    pEntrant_MC->aRoundStrokes[gpSaveData[userID].tour.nRound] = 0;
    for (iHoleNum = 0; iHoleNum < pEntrant_NonMC->nCurrentHole; iHoleNum++) {
        pEntrant_MC->aRoundStrokes[gpSaveData[userID].tour.nRound]
            += (s16)pEntrant_NonMC->nHoleStrokes[iHoleNum];
    }
    gbScoresDirty = 1;
}

// Saves every entrant's score for the current round.
void GM_PgaTourSim_CommitRoundScores(PlayerNumber_t userID) {
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    s32 iEntrant;

    for (iEntrant = 0; iEntrant < nEntrants; iEntrant++) {
        CommitEntrantRoundScore(userID, iEntrant);
    }
}

// Whether the player quit the tour round, which then does not count
// (GameModeDriverPGATour_CheckAdvanceTournament). The flag is not kept per player: userID is not read.
u8 GM_PgaTourSim_DidUserQuit(PlayerNumber_t userID) {
    return gbPgaUserQuit;
}

// Notes that the player quit the round (1, GM_vExitGame), or that a new one starts (0,
// GameModeDriverPGATour_PrepareForTeeOff). userID is not read.
void GM_PgaTourSim_SetUserQuit(PlayerNumber_t userID, u8 userQuit) {
    gbPgaUserQuit = userQuit;
}

// Puts every entrant back on the first tee with no strokes, once a round is saved or thrown away.
void GM_PgaTourSim_ResetHoleScores(PlayerNumber_t userID) {
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    s32 iEntrant;
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC;
    int i;

    for (iEntrant = 0; iEntrant < nEntrants; iEntrant++) {
        pEntrant_NonMC = GetEntrantNonMCPtr(iEntrant);
        pEntrant_NonMC->nCurrentHole = 0;
        for (i = 0; i < 18; i++) {
            pEntrant_NonMC->nHoleStrokes[i] = 0;
        }
    }
    gbScoresDirty = 1;
}

// Ends a tournament. The winner is PGA_USER_ENTRANT (the player, or a pro when the player is not
// in the field) if it is in the playoff, else one of the playoff's entrants at random. The winner's golfer
// gets the win and Player of the Year points (1, and 3 more for a major); then the purse for the player's
// bracket is paid out and the player's awards are given.
void GM_PgaTourSim_SimTournamentWinner(PlayerNumber_t userID) {
    s32 winner;
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    u8 bUserEntered;
    u8 bUserWon;
    s32 nPlayoffEntrants;
    s32 nPick;
    s32 countdown;
    s32 iEntrant;
    PgaTourSim_Entrant_MC_t* pEntrant_MC;
    s32 purse;
    s32 firstPrize;

    CalcScoreRankingsIfDirty(userID);
    bUserEntered = GM_PgaTourSim_IsEntrantUser(userID, PGA_USER_ENTRANT);
    bUserWon = gPgaScoreRanking.aRanks[PGA_USER_ENTRANT] == 1;
    nPlayoffEntrants = GM_PgaTourSim_GetNumPlayoffEntrants(userID);
    if (GM_PgaTourSim_EntrantIsInPlayoff(userID, PGA_USER_ENTRANT)) {
        winner = PGA_USER_ENTRANT;
    } else {
        nPick = Misc_RandFunc(RANDOM_GAME) % nPlayoffEntrants;
        countdown = nPick;
        for (iEntrant = 0; iEntrant < nEntrants; iEntrant++) {
            if (GM_PgaTourSim_EntrantIsInPlayoff(userID, iEntrant)) {
                winner = iEntrant;
                if (countdown-- == 0) {
                    break;
                }
            }
        }
    }
    pEntrant_MC = GetEntrantMCPtr(userID, winner);
    gpSaveData[userID].tour.field.nWinner = winner;
    gbScoresDirty = 1;
    gpSaveData[userID].tour.aStats[pEntrant_MC->nGolfer].nSeasonWins++;
    gpSaveData[userID].tour.aStats[pEntrant_MC->nGolfer].nCareerWins++;
    gpSaveData[userID].tour.aStats[pEntrant_MC->nGolfer].playerOfYearPoints++;
    if (GameModeDriverPGATour_GetEventInfo(gpSaveData[userID].tour.nEvent)->bIsAMajor != 0) {
        gpSaveData[userID].tour.aStats[pEntrant_MC->nGolfer].playerOfYearPoints += 3;
    }
    purse = GameModeDriverPGATour_ComputePurseForBracket(gpSaveData[userID].tour.nEvent,
                                                         GameModeDriverPGATour_GetCurrentBracket(userID));
    firstPrize = GameModeDriverPGATour_ComputeFirstPrizeForBracket(
        gpSaveData[userID].tour.nEvent, GameModeDriverPGATour_GetCurrentBracket(userID));
    GM_PgaTourSim_DistributeWinnings(userID, purse, firstPrize);
    GM_PgaTourSim_CheckEndOfTournamentAward(userID, bUserEntered, bUserWon);
}

// Counts the player's majors and wins in a row after a tournament, and gives the awards it earned (each
// is given once, GM_Earnings_GiveAwardToUser). bUserEntered: the player is in the field. bUserWon:
// PGA_USER_ENTRANT, the player or not, had first place, alone or tied, before the winner was picked.
// After every tournament: the career-money awards, by how many pros have won more than the player. After
// the season's last one: the season's four trophies. After a month's last one: the month's award, unless a
// pro won more than the player in the month; then every golfer's winnings for the month start again.
// PlayPGAAwardVideo is empty, so no movie plays.
static void GM_PgaTourSim_CheckEndOfTournamentAward(PlayerNumber_t userID, u8 bUserEntered, u8 bUserWon) {
    int i;
    s32 golferCount;
    s32 nextEvent;
    SeasonInfo* pSeason = &gpSaveData[userID].tour;
    GM_Pga_StatCounts* pStats = &gpSaveData[userID].tour.aStats[PGA_USER_GOLFER];

    if (bUserWon && GameModeDriverPGATour_GetEventInfo(gpSaveData[userID].tour.nEvent)->bIsAMajor != 0) {
        pSeason->nMajorWins++;
    }
    if (bUserEntered && bUserWon) {
        pSeason->nWinStreak++;
    } else if (bUserEntered && !bUserWon) {
        pSeason->nWinStreak = 0;
    }

    golferCount = 0;
    for (i = 0; i < PGA_NUM_PROS; i++) {
        if (gpSaveData[userID].tour.aStats[i].careerWinnings > pStats->careerWinnings) {
            golferCount++;
        }
    }
    if (golferCount == 0) {
        if (GM_Earnings_GiveAwardToUser(userID,
                                        &gpSaveData[userID].aMoneyListAward[MONEYLISTAWARD_LEADER])) {
            PlayPGAAwardVideo(1, 1);
        }
        GM_Earnings_GiveAwardToUser(userID, &gpSaveData[userID].aMoneyListAward[MONEYLISTAWARD_TOP_5]);
        GM_Earnings_GiveAwardToUser(userID, &gpSaveData[userID].aMoneyListAward[MONEYLISTAWARD_TOP_25]);
    } else if (golferCount <= 4) {
        if (GM_Earnings_GiveAwardToUser(userID,
                                        &gpSaveData[userID].aMoneyListAward[MONEYLISTAWARD_TOP_5])) {
            PlayPGAAwardVideo(3, 1);
        }
        GM_Earnings_GiveAwardToUser(userID, &gpSaveData[userID].aMoneyListAward[MONEYLISTAWARD_TOP_25]);
    } else if (golferCount <= 24) {
        if (GM_Earnings_GiveAwardToUser(userID,
                                        &gpSaveData[userID].aMoneyListAward[MONEYLISTAWARD_TOP_25])) {
            PlayPGAAwardVideo(4, 1);
        }
    }

    nextEvent = GameModeDriverPGATour_GetNextEvent();
    if (nextEvent == -1) {
        // rookie of the year: two wins or more in the career's first season
        if (gpSaveData[userID].tour.nSeason == 0
            && pStats->nSeasonWins > 1
            && GM_Earnings_GiveAwardToUser(userID,
                                           &gpSaveData[userID].aTourAward[TOURAWARD_ROOKIE_OF_YEAR])) {
            PlayPGAAwardVideo(12, 2);
        }
        if (GM_PgaTourSim_IsLeaderForStat(userID, PGA_USER_GOLFER, GM_PGA_STAT_PLAYER_OF_YEAR_POINTS)
            && GM_Earnings_GiveAwardToUser(userID,
                                           &gpSaveData[userID].aTourAward[TOURAWARD_PLAYER_OF_YEAR])) {
            PlayPGAAwardVideo(11, 1);
        }
        if (GM_PgaTourSim_IsLeaderForStat(userID, PGA_USER_GOLFER, GM_PGA_STAT_SEASON_WINNINGS)
            && GM_Earnings_GiveAwardToUser(userID,
                                           &gpSaveData[userID].aTourAward[TOURAWARD_MONEY_LEADER])) {
            if ((Misc_RandFunc(RANDOM_GAME) & 1) == 0) {
                PlayPGAAwardVideo(5, 1);
            } else {
                PlayPGAAwardVideo(2, 1);
            }
        }
        if (pStats->nEvents >= PGA_FULL_SEASON_EVENTS
            && GM_PgaTourSim_IsLeaderForStat(userID, PGA_USER_GOLFER, GM_PGA_STAT_SCORING)
            && GM_Earnings_GiveAwardToUser(userID,
                                           &gpSaveData[userID].aTourAward[TOURAWARD_SCORING_LEADER])) {
            PlayPGAAwardVideo(6, 2);
        }
    }

    if (nextEvent == -1
        || CalDate_GetMonth(GameModeDriverPGATour_GetEndDate(nextEvent))
               != CalDate_GetMonth(GameModeDriverPGATour_GetEndDate(gpSaveData[userID].tour.nEvent))) {
        for (i = 0; i < PGA_NUM_PROS; i++) {
            if (pStats->monthlyWinnings < gpSaveData[userID].tour.aStats[i].monthlyWinnings) {
                break;
            }
        }
        if (i == PGA_NUM_PROS
            && GM_Earnings_GiveAwardToUser(
                userID, &gpSaveData[userID].aTourAward[CalDate_GetMonth(GameModeDriverPGATour_GetEndDate(
                                                           gpSaveData[userID].tour.nEvent)) - 1])) {
            PlayPGAAwardVideo(14, 6);
        }
        for (i = 0; i < PGA_NUM_GOLFERS; i++) {
            gpSaveData[userID].tour.aStats[i].monthlyWinnings = 0;
        }
    }
}

// The size of the saved field, 0 when it is empty.
s32 GM_PgaTourSim_GetNumEntrants(PlayerNumber_t userID) {
    return gpSaveData[userID].tour.field.nEntrants;
}

// How many entrants share first place, by the score order as it was last sorted.
s32 GM_PgaTourSim_GetNumFirstPlaceEntrants(PlayerNumber_t userID) {
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    s32 i;
    s32 entrantID;
    s32 nRank1 = 0;

    for (i = 0; i < nEntrants; i++) {
        entrantID = gPgaScoreRanking.aEntrants[i];
        if (!GM_PgaTourSim_GetWasCutFromEntrantID(userID, entrantID)) {
            if (gPgaScoreRanking.aRanks[entrantID] != 1) {
                break;
            }
            nRank1++;
        }
    }
    return nRank1;
}

// A statistic's value as text, with the statistic's number of decimal places.
void GM_PgaTourSim_GetStatValString(GM_Pga_StatTypes_t statType, f32 val, char* valstr) {
    char fmtstr[8];

    switch (gPgaStatDecimals[statType]) {
    case 0:
        sprintf(valstr, "%.0f", val);
        break;
    case 1:
        sprintf(valstr, "%.1f", val);
        break;
    case 2:
        sprintf(valstr, "%.2f", val);
        break;
    case 3:
        sprintf(valstr, "%.3f", val);
        break;
    default:
        // no statistic has more than 3 decimal places
        sprintf(fmtstr, "%%.%df", gPgaStatDecimals[statType]);
        sprintf(valstr, fmtstr, val);
        break;
    }
}

// Picks a tournament's field at random: PGA_MIN_ENTRANTS pros or more, and under PGA_MAX_ENTRANTS, the
// first replaced by the player when userEntered is set. The rest of the table has no golfer (-1).
static void GM_PgaTourSim_SelectEntrants(PgaTourSim_Entrant_MC_t* pEntrants, s16* pNEntrants,
                                         u8 userEntered) {
    s32 tmpEntrants[PGA_NUM_PROS];
    int iGolfer;
    s32 iSwap;
    s32 swap;

    for (iGolfer = 0; iGolfer < PGA_NUM_PROS; iGolfer++) {
        tmpEntrants[iGolfer] = iGolfer;
    }
    for (iGolfer = 0; iGolfer < PGA_NUM_PROS - 1; iGolfer++) {
        iSwap = iGolfer + Misc_RandFunc(RANDOM_GAME) % (PGA_NUM_PROS - iGolfer);
        if (iSwap != iGolfer) {
            swap = tmpEntrants[iSwap];
            tmpEntrants[iSwap] = tmpEntrants[iGolfer];
            tmpEntrants[iGolfer] = swap;
        }
    }
    *pNEntrants = Misc_RandFunc(RANDOM_GAME) % (PGA_MAX_ENTRANTS - PGA_MIN_ENTRANTS) + PGA_MIN_ENTRANTS;
    if (userEntered) {
        tmpEntrants[PGA_USER_ENTRANT] = PGA_USER_GOLFER;
    }
    for (iGolfer = 0; iGolfer < *pNEntrants; iGolfer++) {
        pEntrants[iGolfer].nGolfer = tmpEntrants[iGolfer];
    }
    for (iGolfer = *pNEntrants; iGolfer < PGA_MAX_ENTRANTS; iGolfer++) {
        pEntrants[iGolfer].nGolfer = -1;
    }
}

// A sort comparison for s32s, smallest first.
static s32 IntCompareIncreasing(const void* arg1, const void* arg2) {
    return *(const s32*)arg1 - *(const s32*)arg2;
}

// A sort comparison for entrants in profile 0's field: the lowest historical scoring average first, the
// player last.
static s32 HistoricalScoreRankCompareIncreasing(const void* arg1, const void* arg2) {
    s32 entrantID1 = *(const s32*)arg2;
    s32 golferID;
    f32 n0;
    f32 n1;

    golferID = GM_PgaTourSim_GetGolferIDFromEntrantID(PLR_1_e, *(const s32*)arg1);
    if (golferID == PGA_USER_GOLFER) {
        n0 = 10000.0f;
    } else {
        n0 = gPgaPros[golferID].stat[GM_PGA_STAT_SCORING];
    }
    golferID = GM_PgaTourSim_GetGolferIDFromEntrantID(PLR_1_e, entrantID1);
    if (golferID == PGA_USER_GOLFER) {
        n1 = 10000.0f;
    } else {
        n1 = gPgaPros[golferID].stat[GM_PGA_STAT_SCORING];
    }
    if (n0 < n1) {
        return -1;
    }
    return n0 > n1;
}

// Gives each entrant the four-round total its simulated rounds aim at. The better a pro's historical scoring
// average, the lower the target, but for a small shuffle: each pro may change places with one a few
// rows down. The targets are normally spread around 18 strokes over the lowest allowed, lowRoundScore over
// par for the four rounds, and none is over 25 above it; the best is no more than 3 above it.
// The player gets the best target, but it is not used: no caller has the player's rounds simulated.
static void GM_PgaTourSim_DetermineTargetScores(PlayerNumber_t userID, int lowRoundScore) {
    s32 rowEntrantTargetOrderMap[PGA_MAX_ENTRANTS];
    s32 targetScores[PGA_MAX_ENTRANTS];
    PgaTourSim_Entrant_MC_t* pEntrant_MC;
    s32 nEntrants;
    s32 roundParScore;
    s32 lowAbsoluteScore;
    s32 score;
    s32 swap;
    s32 i;
    s32 iSwap;

    nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    for (i = 0; i < nEntrants; i++) {
        rowEntrantTargetOrderMap[i] = i;
    }
    for (i = nEntrants; i < PGA_MAX_ENTRANTS; i++) {
        rowEntrantTargetOrderMap[i] = -1;
    }
    qsort(rowEntrantTargetOrderMap, nEntrants, sizeof(rowEntrantTargetOrderMap[0]),
          HistoricalScoreRankCompareIncreasing);
    for (i = 0; i < nEntrants - 1; i++) {
        iSwap = i + (s32)fabsf(3.0f * Misc_RandFuncg(RANDOM_GAME));
        iSwap = (iSwap <= nEntrants - 1) ? iSwap : nEntrants - 1;
        if (iSwap != i && !GM_PgaTourSim_IsEntrantUser(userID, rowEntrantTargetOrderMap[iSwap])) {
            swap = rowEntrantTargetOrderMap[iSwap];
            rowEntrantTargetOrderMap[iSwap] = rowEntrantTargetOrderMap[i];
            rowEntrantTargetOrderMap[i] = swap;
        }
    }
    roundParScore = GM_GetCurrentCourseTotalPar(gSession.nTeeSet[0]) * PGA_MAX_ROUNDS;
    lowAbsoluteScore = roundParScore + lowRoundScore;
    for (i = 0; i < nEntrants; i++) {
        score = 8.0f * Misc_RandFuncg(RANDOM_GAME) + (18.0f + lowAbsoluteScore);
        score = (score <= lowAbsoluteScore) ? lowAbsoluteScore : score;
        targetScores[i] = (score <= lowAbsoluteScore + 25) ? score : lowAbsoluteScore + 25;
    }
    qsort(targetScores, nEntrants, sizeof(targetScores[0]), IntCompareIncreasing);
    if (targetScores[0] > lowAbsoluteScore + 3) {
        targetScores[0] = lowAbsoluteScore + 3;
    }
    for (i = 0; i < nEntrants; i++) {
        pEntrant_MC = GetEntrantMCPtr(userID, rowEntrantTargetOrderMap[i]);
        pEntrant_MC->nTargetScore = targetScores[i];
    }
    if (GM_PgaTourSim_IsEntrantUser(userID, PGA_USER_ENTRANT)) {
        pEntrant_MC = GetEntrantMCPtr(userID, PGA_USER_ENTRANT);
        pEntrant_MC->nTargetScore = targetScores[0];
    }
}

// A tour golfer's name; the player's is the profile's.
char* GM_PgaTourSim_GetNameFromGolferID(PlayerNumber_t userID, int golferID) {
    if (golferID == PGA_USER_GOLFER) {
        return gpSaveData[userID].szName;
    }
    return gPgaPros[golferID].name;
}

// The golfer's place in a statistic's ranking, 1 the best; golfers whose values print the same share it.
s32 GM_PgaTourSim_GetStatRankFromGolferID(PlayerNumber_t userID, int golferID, GM_Pga_StatTypes_t stat) {
    CalcAllStatsIfDirty(userID);
    return gPgaStatRankings[stat].aRanks[golferID];
}

// The golfer's value of a statistic.
f32 GM_PgaTourSim_GetStatValueFromGolferID(PlayerNumber_t userID, int golferID, GM_Pga_StatTypes_t stat) {
    CalcAllStatsIfDirty(userID);
    return gPgaStatRankings[stat].aValues[golferID].fValue;
}

// The golfer in a row of a statistic's ranking, from 0, the leader's.
s32 GM_PgaTourSim_GetGolferIDFromStatRow(PlayerNumber_t userID, GM_Pga_StatTypes_t stat, int row) {
    CalcAllStatsIfDirty(userID);
    return gPgaStatRankings[stat].aGolfers[row];
}

// Whether no other tour golfer has a better value of a statistic (a tie still leads). Where lower is
// better, a golfer with no value yet (0) counts as the best, though the ranking puts such a golfer last.
u8 GM_PgaTourSim_IsLeaderForStat(PlayerNumber_t userID, int golferID, GM_Pga_StatTypes_t stat) {
    f32 val;
    s32 i;

    CalcAllStatsIfDirty(userID);
    val = gPgaStatRankings[stat].aValues[golferID].fValue;
    for (i = 0; i < PGA_NUM_GOLFERS; i++) {
        if (gPgaStatCompares[stat] == StatRankDecreasing) {
            if (i != golferID && gPgaStatRankings[stat].aValues[i].fValue > val) {
                return 0;
            }
        } else {
            if (i != golferID && gPgaStatRankings[stat].aValues[i].fValue < val) {
                return 0;
            }
        }
    }
    return 1;
}

// Whether the statistics screen shows each golfer's tournaments or rounds played beside the statistic.
GM_Pga_StatView GM_PgaTourSim_GetStatView(GM_Pga_StatTypes_t stat) {
    return gPgaStatViews[stat];
}

// The golfer's tournaments started this season.
s32 GM_PgaTourSim_GetNEventsFromGolferID(PlayerNumber_t userID, int golferID) {
    return gpSaveData[userID].tour.aStats[golferID].nEvents;
}

// The golfer's rounds played this season.
s32 GM_PgaTourSim_GetNRoundsFromGolferID(PlayerNumber_t userID, int golferID) {
    return gpSaveData[userID].tour.aStats[golferID].nRounds;
}

// Whether the entrant is the player; PGA_USER_ENTRANT holds a pro when the player is not in the field.
u8 GM_PgaTourSim_IsEntrantUser(PlayerNumber_t userID, int entrantID) {
    PgaTourSim_Entrant_MC_t* pEntrant_MC = GetEntrantMCPtr(userID, entrantID);
    int bUser = 0;

    if (entrantID == PGA_USER_ENTRANT && pEntrant_MC->nGolfer == PGA_USER_GOLFER) {
        bUser = 1;
    }
    return bUser;
}

// The entrant's place in the tournament, 1 the leader's; entrants on the same score share it.
s32 GM_PgaTourSim_GetScoreRankFromEntrantID(PlayerNumber_t userID, int entrantID) {
    CalcScoreRankingsIfDirty(userID);
    return gPgaScoreRanking.aRanks[entrantID];
}

// The entrant's golfer (PGA_USER_GOLFER: the player).
s32 GM_PgaTourSim_GetGolferIDFromEntrantID(PlayerNumber_t userID, int entrantID) {
    return GetEntrantMCPtr(userID, entrantID)->nGolfer;
}

// How many of the entrant's holes this round count in its score, at most 18. For the player that is the
// finished holes, and with includeCurrHole the one being played too; for any other entrant it is the
// finished holes, less the latest one without includeCurrHole.
static s32 GetLastHoleToScore(PlayerNumber_t userID, int entrantID, u8 includeCurrHole) {
    s32 lastHole;
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC = GetEntrantNonMCPtr(entrantID);

    lastHole = pEntrant_NonMC->nCurrentHole;
    if (GM_PgaTourSim_IsEntrantUser(userID, entrantID)) {
        if (includeCurrHole) {
            lastHole++;
        }
    } else if (!includeCurrHole) {
        lastHole--;
    }
    return lastHole <= 18 ? lastHole : 18;
}

// The entrant's strokes in the tournament so far: the rounds played and the holes of the current one that
// count (GetLastHoleToScore). In the menus before a tournament's first round the field is still the last
// tournament's, so all four of its saved rounds count.
s32 GM_PgaTourSim_GetTotalScoreFromEntrantID(PlayerNumber_t userID, int entrantID, u8 includeCurrHole) {
    PgaTourSim_Entrant_MC_t* pEntrant_MC = GetEntrantMCPtr(userID, entrantID);
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC = GetEntrantNonMCPtr(entrantID);
    s32 result = 0;
    s32 lastHole;
    s32 i;

    if (gSession.nGameType == GAMESTATE_FE_RUN && gpSaveData[userID].tour.nRound == 0) {
        for (i = 0; i < PGA_MAX_ROUNDS; i++) {
            result += GM_PgaTourSim_GetRoundScoreFromEntrantID(userID, entrantID, i);
        }
    } else {
        for (i = 0; i < gpSaveData[userID].tour.nRound; i++) {
            result += GM_PgaTourSim_GetRoundScoreFromEntrantID(userID, entrantID, i);
        }
        if (gpSaveData[userID].tour.nRound < PGA_MAX_ROUNDS) {
            lastHole = GetLastHoleToScore(userID, entrantID, includeCurrHole);
            for (i = 0; i < lastHole; i++) {
                result += pEntrant_NonMC->nHoleStrokes[i];
            }
        }
    }
    return result;
}

// The entrant's score to par so far: the strokes GM_PgaTourSim_GetTotalScoreFromEntrantID counts, less the
// par of the same rounds and holes on the tournament's courses. The holes of Tiger's Dream 18 and the
// Compilation courses are other courses' holes, so their pars are looked up there. Once the season is over
// the tournament is its last one. In the menus before a tournament's first round the strokes are the last
// tournament's but the pars the coming one's.
int GM_PgaTourSim_GetRelativeScoreFromEntrantID(PlayerNumber_t userID, int entrantID, u8 includeCurrHole) {
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC;
    s32 courses[PGA_MAX_ROUNDS];
    s32 eventID;
    s32 result;
    s32 lastHole;
    s32 nCourse;
    s32 par;
    s32 i;

    eventID = gpSaveData[userID].tour.nEvent;
    if (eventID == -1) {
        eventID = GameModeDriverPGATour_GetFinalEventOfSeason();
    }
    GameModeDriverPGATour_GetCourses(GameModeDriverPGATour_GetEventInfo(eventID), courses);
    pEntrant_NonMC = GetEntrantNonMCPtr(entrantID);
    result = GM_PgaTourSim_GetTotalScoreFromEntrantID(userID, entrantID, includeCurrHole);
    if (gSession.nGameType == GAMESTATE_FE_RUN && gpSaveData[userID].tour.nRound == 0) {
        for (i = 0; i < PGA_MAX_ROUNDS; i++) {
            result -= GM_GetTotalPar(courses[i], 0);
        }
    } else {
        for (i = 0; i < gpSaveData[userID].tour.nRound; i++) {
            result -= GM_GetTotalPar(courses[i], 0);
        }
        if (gpSaveData[userID].tour.nRound < PGA_MAX_ROUNDS) {
            lastHole = GetLastHoleToScore(userID, entrantID, includeCurrHole);
            for (i = 0; i < lastHole; i++) {
                if (courses[gpSaveData[userID].tour.nRound] == COURSE_TIGERS_DREAM_18) {
                    nCourse = GM_CourseInfo_GetCompilationCourse(COURSE_TIGERS_DREAM_18, i);
                    par = GM_GetHolePar(nCourse,
                                        GM_CourseInfo_GetCompilationHole(COURSE_TIGERS_DREAM_18, i) - 1);
                } else if (courses[gpSaveData[userID].tour.nRound] >= COURSE_COMPILATION_1
                           && courses[gpSaveData[userID].tour.nRound] < NUM_COURSES) {
                    nCourse = GM_CourseInfo_GetCompilationCourse(courses[gpSaveData[userID].tour.nRound], i);
                    par = GM_GetHolePar(nCourse,
                                        GM_CourseInfo_GetCompilationHole(
                                                courses[gpSaveData[userID].tour.nRound], i) - 1);
                } else {
                    par = GM_GetHolePar(courses[gpSaveData[userID].tour.nRound], i);
                }
                result -= par;
            }
        }
    }
    return result;
}

// The best score to par among the player's opponents who have not been cut: what the player has to beat to
// lead or win (GameModeDriverPGATour.c).
s32 GM_PgaTourSim_GetBestOpponentRelativeScore(PlayerNumber_t userID, u8 includeCurrHole) {
    s32 result = 0x7FFFFFFF;
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    s32 iEntrant;

    for (iEntrant = 0; iEntrant < nEntrants; iEntrant++) {
        if (!GM_PgaTourSim_IsEntrantUser(userID, iEntrant)
            && !GM_PgaTourSim_GetWasCutFromEntrantID(userID, iEntrant)) {
            result = result <= GM_PgaTourSim_GetRelativeScoreFromEntrantID(userID, iEntrant, includeCurrHole)
                         ? result
                         : GM_PgaTourSim_GetRelativeScoreFromEntrantID(userID, iEntrant, includeCurrHole);
        }
    }
    return result;
}

// The entrant's strokes in a round: on the holes finished so far if it is the round being played, else
// the round's saved score. In the menus it is always the saved score.
s32 GM_PgaTourSim_GetRoundScoreFromEntrantID(PlayerNumber_t userID, int entrantID, int round) {
    PgaTourSim_Entrant_MC_t* pEntrant_MC = GetEntrantMCPtr(userID, entrantID);
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC = GetEntrantNonMCPtr(entrantID);
    s32 result;
    s32 iHoleNum;

    if (round == gpSaveData[userID].tour.nRound && gSession.nGameType != GAMESTATE_FE_RUN) {
        result = 0;
        for (iHoleNum = 0; iHoleNum < pEntrant_NonMC->nCurrentHole; iHoleNum++) {
            result += (s16)pEntrant_NonMC->nHoleStrokes[iHoleNum];
        }
    } else {
        result = pEntrant_MC->aRoundStrokes[round];
    }
    return result;
}

u8 GM_PgaTourSim_GetWasCutFromEntrantID(PlayerNumber_t userID, int entrantID) {
    PgaTourSim_Entrant_MC_t* pEntrant_MC = GetEntrantMCPtr(userID, entrantID);

    return pEntrant_MC->bWasCut;
}

// The entrant in a row of the score order (row 0 leads).
s32 GM_PgaTourSim_GetEntrantIDFromScoreRow(PlayerNumber_t userID, int row) {
    CalcScoreRankingsIfDirty(userID);
    return gPgaScoreRanking.aEntrants[row];
}

// Whether another entrant shares the entrant's place: the "T" before it on the leaderboards. The entrants
// who were cut all share one place.
u8 GM_PgaTourSim_IsEntrantTied(PlayerNumber_t userID, int entrantID) {
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    s32 rank = GM_PgaTourSim_GetScoreRankFromEntrantID(userID, entrantID);
    s32 iEntrant;

    for (iEntrant = 0; iEntrant < nEntrants; iEntrant++) {
        if (iEntrant != entrantID && gPgaScoreRanking.aRanks[iEntrant] == rank) {
            return 1;
        }
    }
    return 0;
}

// Takes the player's strokes so far on the hole being played, after each stroke and penalty (GameMode.c).
// A playoff hole's are kept apart, so they do not change the score the player was tied on.
void GM_PgaTourSim_SetUserEntrantHoleStrokes(PlayerNumber_t playerID, int strokes) {
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC = GetEntrantNonMCPtr(PGA_USER_ENTRANT);

    if (pEntrant_NonMC->bInPlayoff) {
        gPgaUserPlayoffScore = strokes;
    } else {
        pEntrant_NonMC->nHoleStrokes[pEntrant_NonMC->nCurrentHole] = strokes;
        gbScoresDirty = 1;
    }
}

// Moves the player on to the next hole once one is finished (GameModeDriverPGATour_EndHole), so that the
// finished hole counts in the score order.
void GM_PgaTourSim_AdvancePlayer(PlayerNumber_t userID, int holeNum) {
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC = GetEntrantNonMCPtr(PGA_USER_ENTRANT);

    pEntrant_NonMC->nCurrentHole = holeNum;
    gbScoresDirty = 1;
}

// Moves the field on before each of the player's holes (GameModeDriverPGATour_PostHoleLoadInit): every
// opponent finishes up to two more holes at random, and always stays at least one ahead of the player until
// its 18 are done.
void GM_PgaTourSim_AdvanceField(PlayerNumber_t userID) {
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC;
    PgaTourSim_Entrant_MC_t* pEntrant_MC;
    s32 iEntrant;
    s32 userHole;
    s32 nEntrants;

    nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    pEntrant_NonMC = GetEntrantNonMCPtr(PGA_USER_ENTRANT);
    pEntrant_MC = GetEntrantMCPtr(userID, PGA_USER_ENTRANT);
    userHole = pEntrant_NonMC->nCurrentHole;
    for (iEntrant = 1; iEntrant < nEntrants; iEntrant++) {
        pEntrant_NonMC = GetEntrantNonMCPtr(iEntrant);
        pEntrant_NonMC->nCurrentHole += Misc_RandFunc(RANDOM_GAME) % 3;
        pEntrant_NonMC->nCurrentHole
            = pEntrant_NonMC->nCurrentHole <= userHole + 1 ? userHole + 1 : pEntrant_NonMC->nCurrentHole;
        pEntrant_NonMC->nCurrentHole = 18 < pEntrant_NonMC->nCurrentHole ? 18 : pEntrant_NonMC->nCurrentHole;
    }
    gbScoresDirty = 1;
}

// How many holes of the round the entrant has finished.
s32 GM_PgaTourSim_GetCurrentHoleFromEntrantID(PlayerNumber_t userID, int entrantID) {
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC = GetEntrantNonMCPtr(entrantID);

    return pEntrant_NonMC->nCurrentHole;
}

// The entrant's prize money from the tournament, 0 until the purse is split (SplitWinnings).
s32 GM_PgaTourSim_GetLeaderboardWinningsFromEntrantID(PlayerNumber_t userID, int entrantID) {
    PgaTourSim_Entrant_MC_t* pEntrant_MC = GetEntrantMCPtr(userID, entrantID);

    return pEntrant_MC->nWinnings;
}

// The first row of the score order that misses the cut: PGA_CUT_PLACE and ties play on. With no one placed
// below that it is the last row.
static s32 CalculateCutRow(PlayerNumber_t userID) {
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    s32 result = nEntrants - 1;
    s32 i;
    s32 entrantID;

    CalcScoreRankingsIfDirty(userID);
    for (i = 0; i < nEntrants; i++) {
        entrantID = gPgaScoreRanking.aEntrants[i];
        if (gPgaScoreRanking.aRanks[entrantID] > PGA_CUT_PLACE) {
            result = i;
            break;
        }
    }
    return result;
}

// The first row of the score order with an entrant who was cut, or -1 if no one was.
static s32 FindFirstCutEntrantIndex(PlayerNumber_t userID) {
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    s32 result = -1;
    s32 i;
    s32 entrantID;

    for (i = 0; i < nEntrants; i++) {
        entrantID = gPgaScoreRanking.aEntrants[i];
        if (GM_PgaTourSim_GetWasCutFromEntrantID(userID, entrantID)) {
            result = i;
            break;
        }
    }
    return result;
}

// fake match: never called, puts 0.0 in order among the file's constants
static f32 PGATourSimulation_OrderConstants(f32 x) {
    if (x > 0.0f) return x;
    return 0.0f;
}

// Simulates an entrant's strokes on a hole, 1 to GM_STROKE_LIMIT: the pro's scoring average for the hole's
// par, scaled so that the pro's average round on this course comes to a quarter of the entrant's four-round
// target, plus a normal random spread that grows with the par. The player's own holes are never simulated.
static void GM_PgaTourSim_SimEntrantScoresOnHole(PlayerNumber_t userID, int round, int entrantID,
                                                 int holeNum) {
    PgaTourSim_Entrant_MC_t* pEntrant_MC = GetEntrantMCPtr(userID, entrantID);
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC = GetEntrantNonMCPtr(entrantID);
    GM_Pga_HistoricalStats_t* pPro;
    f32 expectedRoundScore;
    f32 targetRoundScore;
    f32 targetExpectedRatio;
    f32 adjustedPar3Performance;
    f32 adjustedPar4Performance;
    f32 adjustedPar5Performance;
    f32 fStrokes;
    s32 strokes;
    s32 par;

    if (GM_PgaTourSim_IsEntrantUser(userID, entrantID)) {
        pPro = &gPgaPros[0];
    } else {
        pPro = &gPgaPros[pEntrant_MC->nGolfer];
    }
    par = GM_GetHoleIndexPar(holeNum);
    expectedRoundScore
        = pPro->stat[GM_PGA_STAT_PAR3PERFORMANCE] * GM_CurrentCourseTotalParXHoles(3)
        + pPro->stat[GM_PGA_STAT_PAR4PERFORMANCE] * GM_CurrentCourseTotalParXHoles(4)
        + pPro->stat[GM_PGA_STAT_PAR5PERFORMANCE] * GM_CurrentCourseTotalParXHoles(5);
    targetRoundScore = 0.25f * pEntrant_MC->nTargetScore;
    targetExpectedRatio = targetRoundScore / expectedRoundScore;
    adjustedPar3Performance
        = targetExpectedRatio * pPro->stat[GM_PGA_STAT_PAR3PERFORMANCE];
    adjustedPar4Performance
        = targetExpectedRatio * pPro->stat[GM_PGA_STAT_PAR4PERFORMANCE];
    adjustedPar5Performance
        = targetExpectedRatio * pPro->stat[GM_PGA_STAT_PAR5PERFORMANCE];
    switch (par) {
    case 3:
        fStrokes = 0.5f * Misc_RandFuncg(RANDOM_GAME) + adjustedPar3Performance;
        break;
    case 4:
        fStrokes = 0.6f * Misc_RandFuncg(RANDOM_GAME) + adjustedPar4Performance;
        break;
    case 5:
        fStrokes = 0.7f * Misc_RandFuncg(RANDOM_GAME) + adjustedPar5Performance;
        break;
    }
    strokes = (s32)(0.5f + fStrokes);
    strokes = strokes > 1 ? strokes : 1;
    pEntrant_NonMC->nHoleStrokes[holeNum] = strokes > GM_STROKE_LIMIT ? GM_STROKE_LIMIT : strokes;
}

// The entrant's strokes on all 18 holes of the round, finished or not.
static s32 TotalEntrantHoleScores(int entrantID) {
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC = GetEntrantNonMCPtr(entrantID);
    s32 result = 0;
    int i;

    for (i = 0; i < 18; i++) {
        result += pEntrant_NonMC->nHoleStrokes[i];
    }
    return result;
}

// Brings an entrant's simulated round to its target. In the first three rounds that is a quarter of the
// entrant's four-round target, give or take a normal random number of at most 3 strokes; in the last, what
// is left of the four-round target. Strokes come off holes from a random one on, or go on them, until the
// round adds up: a hole in one is made this way only very rarely, a hole of 7 or more only rarely, and no
// hole goes over GM_STROKE_LIMIT.
static void GM_PgaTourSim_SimAdjustEntrantScores(PlayerNumber_t userID, int entrantID, int round) {
    PgaTourSim_Entrant_MC_t* pEntrant_MC = GetEntrantMCPtr(userID, entrantID);
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC = GetEntrantNonMCPtr(entrantID);
    s32 totalStrokes;
    f32 fQuarterTarget;
    f32 fTotalStrokes;

    gbStatsDirty = 1;
    gbScoresDirty = 1;
    if (round < PGA_MAX_ROUNDS - 1) {
        fQuarterTarget = 0.25f * pEntrant_MC->nTargetScore;
        fTotalStrokes = fQuarterTarget + Misc_RandFuncg(RANDOM_GAME);
        fTotalStrokes = fTotalStrokes <= fQuarterTarget - 3.0f ? fQuarterTarget - 3.0f : fTotalStrokes;
        fTotalStrokes = fTotalStrokes <= 3.0f + fQuarterTarget ? fTotalStrokes : 3.0f + fQuarterTarget;
        totalStrokes = (s32)(0.5f + fTotalStrokes);
    } else {
        totalStrokes = pEntrant_MC->nTargetScore
                     - GM_PgaTourSim_GetTotalScoreFromEntrantID(userID, entrantID, 0);
    }
    while (TotalEntrantHoleScores(entrantID) > totalStrokes) {
        s32 holeNum = Misc_RandFunc(RANDOM_GAME) % 18;
        u8 adjusted = 0;

        while (!adjusted) {
            if (pEntrant_NonMC->nHoleStrokes[holeNum] > 1) {
                if (pEntrant_NonMC->nHoleStrokes[holeNum] == 2) {
                    if (Misc_RandFuncf(RANDOM_GAME) < 0.0005f) {
                        adjusted = 1;
                        pEntrant_NonMC->nHoleStrokes[holeNum]--;
                    }
                } else {
                    pEntrant_NonMC->nHoleStrokes[holeNum]--;
                    adjusted = 1;
                }
            }
            holeNum++;
            if (holeNum >= 18) {
                holeNum = 0;
            }
        }
    }
    while (TotalEntrantHoleScores(entrantID) < totalStrokes) {
        s32 holeNum = Misc_RandFunc(RANDOM_GAME) % 18;
        u8 adjusted = 0;

        while (!adjusted) {
            if (pEntrant_NonMC->nHoleStrokes[holeNum] < GM_STROKE_LIMIT) {
                if (pEntrant_NonMC->nHoleStrokes[holeNum] >= 6) {
                    if (Misc_RandFuncf(RANDOM_GAME) < 0.01f) {
                        adjusted = 1;
                        pEntrant_NonMC->nHoleStrokes[holeNum]++;
                    }
                } else {
                    pEntrant_NonMC->nHoleStrokes[holeNum]++;
                    adjusted = 1;
                }
            }
            holeNum++;
            if (holeNum >= 18) {
                holeNum = 0;
            }
        }
    }
}

// Counts a hole of an entrant's round in its golfer's season statistics. Only the strokes were simulated, so
// the green, the drive, the putts, the fairway and any bunker are made up here from the pro's historical
// statistics. The player's own are never made up (GM_PgaTourSim_SimStats).
static void GM_PgaTourSim_SimEntrantStatsOnHole(PlayerNumber_t userID, int round, int entrantID,
                                                int holeNum) {
    PgaTourSim_Entrant_MC_t* pEntrant_MC = GetEntrantMCPtr(userID, entrantID);
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC = GetEntrantNonMCPtr(entrantID);
    GM_Pga_HistoricalStats_t* pPro;
    GM_Pga_StatCounts* pStatCounts = &gpSaveData[userID].tour.aStats[pEntrant_MC->nGolfer];
    s32 par;
    s32 strokes;
    f32 driveDist;
    u16 driveDistInt;
    u16 gir;
    s32 putts;
    u16 fairway;
    u16 bunkerSave;

    gbStatsDirty = 1;
    gbScoresDirty = 1;
    if (pEntrant_MC->nGolfer != PGA_USER_GOLFER) {
        pPro = &gPgaPros[pEntrant_MC->nGolfer];
    } else {
        pPro = &gPgaPros[0];
    }
    par = GM_GetHoleIndexPar(holeNum);
    strokes = pEntrant_NonMC->nHoleStrokes[holeNum];

    pStatCounts->nHoles++;
    if (holeNum == 0) {
        pStatCounts->nRounds++;
        if (round == 0) {
            pStatCounts->nEvents++;
        }
    }
    pStatCounts->nStrokes += (u16)strokes;
    if (strokes < par) {
        if (strokes < par - 1) {
            pStatCounts->nEagles++;
        }
        pStatCounts->nBirdies++;
    } else if (strokes > par) {
        pStatCounts->nBogeysOrWorse++;
    }
    if (holeNum > 0 && strokes < par
        && pEntrant_NonMC->nHoleStrokes[holeNum - 1] > GM_GetHoleIndexPar(holeNum - 1)) {
        pStatCounts->nBirdiesAfterBogey++;
    }
    switch (par) {
    case 3:
        pStatCounts->nPar3Holes++;
        pStatCounts->nPar3Strokes += (u16)strokes;
        if (strokes < par) {
            pStatCounts->nPar3Birdies++;
        }
        break;
    case 4:
        pStatCounts->nPar4Holes++;
        pStatCounts->nPar4Strokes += (u16)strokes;
        if (strokes < par) {
            pStatCounts->nPar4Birdies++;
        }
        break;
    case 5:
        pStatCounts->nPar5Holes++;
        pStatCounts->nPar5Strokes += (u16)strokes;
        if (strokes < par) {
            pStatCounts->nPar5Birdies++;
        }
        break;
    }

    // A green in regulation, as often as the pro hits one.
    gir = 0;
    if (Misc_RandFuncf(RANDOM_GAME) * 100.0f < pPro->stat[GM_PGA_STAT_GIR]) {
        gir = 1;
    }
    pStatCounts->nGreensHit += gir;
    if (strokes < par && gir) {
        pStatCounts->nGIRBirdies++;
    }
    if (strokes <= par && !gir) {
        pStatCounts->nNonGIRPars++;
    }

    // The drive: around the pro's average, no longer than the hole. One over 520 yards loses up to 50.
    driveDist = 30.0f * Misc_RandFuncg(RANDOM_GAME) + pPro->stat[GM_PGA_STAT_DRIVING];
    driveDist = (driveDist > 0.0f) ? driveDist : 0.0f;
    if (driveDist > GM_GetHoleIndexTeeDistance(holeNum, 0)) {
        driveDist = GM_GetHoleIndexTeeDistance(holeNum, 0);
    }
    if (driveDist > 520.0f) {
        driveDist -= 50.0f * Misc_RandFuncf(RANDOM_GAME);
    }
    driveDistInt = driveDist;
    pStatCounts->longestDrive
        = (driveDistInt <= pStatCounts->longestDrive) ? pStatCounts->longestDrive : driveDistInt;
    if (GM_GetHoleIndexCountsForDrivingStat(holeNum)) {
        pStatCounts->nDrives++;
        pStatCounts->totalDriveDistance += driveDistInt;
    }

    // The putts: around the pro's average for a hole, rarely none, and fewer than the strokes.
    putts = 0.5f + (0.3f * Misc_RandFuncg(RANDOM_GAME)
                    + pPro->stat[GM_PGA_STAT_PUTTSPERROUND] / 18.0f);
    if (putts <= 0) {
        if (Misc_RandFuncf(RANDOM_GAME) < 0.05f) {
            putts = 0;
        } else {
            putts = 1;
        }
    }
    putts = (putts <= strokes - 1) ? putts : strokes - 1;
    if (gir) {
        pStatCounts->nGIRPutts += (u16)putts;
    }
    pStatCounts->nPutts += (u16)putts;

    // The fairway of a par 4 or 5, as often as the pro hits one.
    if (par >= 4) {
        fairway = 0;
        if (Misc_RandFuncf(RANDOM_GAME) * 100.0f < pPro->stat[GM_PGA_STAT_FAIRWAYS]) {
            fairway = 1;
        }
        pStatCounts->nFairwaysHit += fairway;
        pStatCounts->nFairwaysPossible++;
    }

    // A bunker on one in ten of the holes not under par, saved as often as the pro saves one.
    if (strokes >= par && Misc_RandFuncf(RANDOM_GAME) < 0.1f) {
        bunkerSave = 0;
        if (Misc_RandFuncf(RANDOM_GAME) * 100.0f < pPro->stat[GM_PGA_STAT_SAVES]) {
            bunkerSave = 1;
        }
        pStatCounts->nBunkerSaves += bunkerSave;
        pStatCounts->nBunkers++;
    }
}

// Counts the current round in the season statistics of every opponent who played it: all of them in the
// first two rounds, then those who made the cut. The player's come from the play itself
// (GameModeDriverPGATour_EndHole).
void GM_PgaTourSim_SimStats(PlayerNumber_t userID) {
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    int iEntrant;
    s32 iHole;

    for (iEntrant = 0; iEntrant < nEntrants; iEntrant++) {
        if (!GM_PgaTourSim_IsEntrantUser(userID, iEntrant)
            && (gpSaveData[userID].tour.nRound <= 1
                || !GM_PgaTourSim_GetWasCutFromEntrantID(userID, iEntrant))) {
            for (iHole = 0; iHole < 18; iHole++) {
                GM_PgaTourSim_SimEntrantStatsOnHole(userID, gpSaveData[userID].tour.nRound, iEntrant, iHole);
            }
        }
    }
}

// Puts every entrant in first place in the playoff, after the last round. With no tie that is the winner
// alone, and no playoff is played.
void GM_PgaTourSim_InitPlayoff(PlayerNumber_t userID) {
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    s32 iEntrant;
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC;

    for (iEntrant = 0; iEntrant < nEntrants; iEntrant++) {
        pEntrant_NonMC = GetEntrantNonMCPtr(iEntrant);
        pEntrant_NonMC->bInPlayoff = GM_PgaTourSim_GetScoreRankFromEntrantID(userID, iEntrant) == 1;
    }
    gPgaUserPlayoffScore = 0;
}

// How many entrants are still in the playoff.
s32 GM_PgaTourSim_GetNumPlayoffEntrants(PlayerNumber_t userID) {
    s32 nEntrants;
    s32 iEntrant;
    s32 result = 0;
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC;

    nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    for (iEntrant = 0; iEntrant < nEntrants; iEntrant++) {
        pEntrant_NonMC = GetEntrantNonMCPtr(iEntrant);
        if (pEntrant_NonMC->bInPlayoff) {
            result++;
        }
    }
    return result;
}

u8 GM_PgaTourSim_EntrantIsInPlayoff(PlayerNumber_t userID, int entrantID) {
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC = GetEntrantNonMCPtr(entrantID);

    return pEntrant_NonMC->bInPlayoff;
}

// Settles a playoff hole. An opponent's strokes on it are the ones it took there in the last round. Each
// opponent who took more than the player drops out, up to the first who took fewer: that one puts the
// player out, and the opponents after it are not checked.
void GM_PgaTourSim_UpdatePlayoffs(PlayerNumber_t userID, int holeNum) {
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    s32 iEntrant;
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC;
    PgaTourSim_Entrant_NonMC_t* pUserEntrant_NonMC;

    for (iEntrant = 1; iEntrant < nEntrants; iEntrant++) {
        pEntrant_NonMC = GetEntrantNonMCPtr(iEntrant);
        if (pEntrant_NonMC->bInPlayoff) {
            if (pEntrant_NonMC->nHoleStrokes[holeNum] < gPgaUserPlayoffScore) {
                pUserEntrant_NonMC = GetEntrantNonMCPtr(PGA_USER_ENTRANT);
                pUserEntrant_NonMC->bInPlayoff = 0;
                return;
            }
            if (pEntrant_NonMC->nHoleStrokes[holeNum] > gPgaUserPlayoffScore) {
                pEntrant_NonMC->bInPlayoff = 0;
            }
        }
    }
}

// The fewest strokes on a playoff hole among the opponents still in the playoff: what the player has to
// beat (GameModeDriverPGATour.c).
s32 GM_PgaTourSim_GetBestOpponentPlayoffHoleScore(PlayerNumber_t userID, int holeNum) {
    s32 iEntrant;
    s32 result = 999;
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    PgaTourSim_Entrant_NonMC_t* pEntrant_NonMC;

    for (iEntrant = 1; iEntrant < nEntrants; iEntrant++) {
        pEntrant_NonMC = GetEntrantNonMCPtr(iEntrant);
        if (pEntrant_NonMC->bInPlayoff) {
            result = result <= pEntrant_NonMC->nHoleStrokes[holeNum] ? result
                                                                     : pEntrant_NonMC->nHoleStrokes[holeNum];
        }
    }
    return result;
}

// Works every statistic and its ranking out again if they are marked as out of date (gbStatsDirty). The
// getters of a statistic's value, row and place all call it first.
static void CalcAllStatsIfDirty(PlayerNumber_t userID) {
    if (gbStatsDirty) {
        CalcAllStats(userID);
        gbStatsDirty = 0;
    }
}

// Puts the field in score order and gives every entrant its place, shared by entrants on the same score.
// Only finished holes count. Everyone who was cut comes last, on one shared place, and a tournament's winner
// comes first, so that after a playoff the winner has first place alone.
static void CalcScoreRankings(PlayerNumber_t userID) {
    s32 i;
    s32 entrantID;
    s32 score;
    s32 lastRank;
    s32 lastScore;
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);

    if (nEntrants == 0) return;
    for (i = 0; i < nEntrants; i++) {
        gPgaScoreRanking.aEntrants[i] = i;
    }
    for (i = nEntrants; i < PGA_MAX_ENTRANTS; i++) {
        gPgaScoreRanking.aEntrants[i] = -1;
    }
    gPgaScoreSort.nPlayer = userID;
    qsort(gPgaScoreRanking.aEntrants, nEntrants, sizeof(gPgaScoreRanking.aEntrants[0]),
          TournamentRankIncreasing);
    gPgaScoreSort.nPlayer = 0;
    lastScore = 0;
    lastRank = 0;
    for (i = 0; i < nEntrants; i++) {
        entrantID = gPgaScoreRanking.aEntrants[i];
        if (GM_PgaTourSim_GetWasCutFromEntrantID(userID, entrantID)) {
            score = PGA_SCORE_CUT;
        } else if (entrantID == gpSaveData[userID].tour.field.nWinner) {
            score = PGA_SCORE_WINNER;
        } else {
            score = GM_PgaTourSim_GetRelativeScoreFromEntrantID(
                userID, entrantID, !GM_PgaTourSim_IsEntrantUser(userID, entrantID));
        }
        if (i == 0 || lastScore != score) {
            lastRank = i + 1;
            lastScore = score;
        }
        gPgaScoreRanking.aRanks[entrantID] = lastRank;
    }
}

// Puts the entrants who were cut, last in the order CalcScoreRankings made, in the order of their own
// scores for the leaderboard. The places are given again the same way, so those entrants still share one.
static void CalcScoreRankingsForCutEntrants(PlayerNumber_t userID) {
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    s32 firstCutEntrantIndex;
    s32 i;
    s32 entrantID;
    s32 score;
    s32 lastRank;
    s32 lastScore;

    if (nEntrants == 0) return;
    gPgaScoreSort.nPlayer = userID;
    firstCutEntrantIndex = FindFirstCutEntrantIndex(userID);
    if (firstCutEntrantIndex != -1) {
        qsort(&gPgaScoreRanking.aEntrants[firstCutEntrantIndex], nEntrants - firstCutEntrantIndex,
              sizeof(gPgaScoreRanking.aEntrants[0]), TournamentRankIncreasingForCutEntrants);
    }
    gPgaScoreSort.nPlayer = 0;
    lastScore = 0;
    lastRank = 0;
    for (i = 0; i < nEntrants; i++) {
        entrantID = gPgaScoreRanking.aEntrants[i];
        if (GM_PgaTourSim_GetWasCutFromEntrantID(userID, entrantID)) {
            score = PGA_SCORE_CUT;
        } else if (entrantID == gpSaveData[userID].tour.field.nWinner) {
            score = PGA_SCORE_WINNER;
        } else {
            score = GM_PgaTourSim_GetRelativeScoreFromEntrantID(
                userID, entrantID, !GM_PgaTourSim_IsEntrantUser(userID, entrantID));
        }
        if (i == 0 || lastScore != score) {
            lastRank = i + 1;
            lastScore = score;
        }
        gPgaScoreRanking.aRanks[entrantID] = lastRank;
    }
}

// Makes the score order and places again if a score has changed.
static void CalcScoreRankingsIfDirty(PlayerNumber_t userID) {
    if (gbScoresDirty) {
        CalcScoreRankings(userID);
        gbScoresDirty = 0;
        CalcScoreRankingsForCutEntrants(userID);
    }
}

// Ranks every tour golfer, the player included, in a statistic, best first. Golfers whose values read the
// same as text share a place.
static void CalcRankingsForStat(PlayerNumber_t userID, GM_Pga_StatTypes_t statType) {
    PgaTourSim_SeasonStats_t* pRanking = &gPgaStatRankings[statType];
    char* szValue;
    s32 nRow;
    s32 golferID;
    s32 lastRank;
    char lastvalstr[16];
    int i;

    for (i = 0; i < PGA_NUM_GOLFERS; i++) {
        pRanking->aGolfers[i] = i;
    }
    gPgaStatSort.nPlayer = userID;
    gPgaStatSort.nStat = statType;
    qsort(pRanking->aGolfers, PGA_NUM_GOLFERS, sizeof(pRanking->aGolfers[0]), gPgaStatCompares[statType]);
    gPgaStatSort.nStat = GM_PGA_STAT_NONE;
    gPgaStatSort.nPlayer = 0;
    sprintf(lastvalstr, "");
    lastRank = 0;
    for (nRow = 0; nRow < PGA_NUM_GOLFERS; nRow++) {
        golferID = pRanking->aGolfers[nRow];
        szValue = pRanking->aValues[golferID].szValue;
        if (strcmp(lastvalstr, szValue) != 0) {
            lastRank = nRow + 1;
            strcpy(lastvalstr, szValue);
        }
        pRanking->aRanks[golferID] = lastRank;
    }
}

// Works out a golfer's simple statistics from the golfer's season counts, each with its text.
static void CalcSimplePlayerStats(PlayerNumber_t userID, int golferID) {
    GM_Pga_StatTypes_t i;
    CalcStat fn;

    for (i = 0; i < GM_PGA_STAT_SIMPLE_COUNT; i++) {
        fn = gPgaSimpleStatCalcs[i];
        fn(&gpSaveData[userID].tour.aStats[golferID], &gPgaStatRankings[i].aValues[golferID].fValue);
        GM_PgaTourSim_GetStatValString(i, gPgaStatRankings[i].aValues[golferID].fValue,
                                       gPgaStatRankings[i].aValues[golferID].szValue);
    }
}

static void CalcAllSimpleStats(PlayerNumber_t userID) {
    s32 i;

    for (i = 0; i < PGA_NUM_GOLFERS; i++) {
        CalcSimplePlayerStats(userID, i);
    }
}

static void CalcAllSimpleRankings(PlayerNumber_t userID) {
    s32 i;

    for (i = 0; i < GM_PGA_STAT_SIMPLE_COUNT; i++) {
        CalcRankingsForStat(userID, i);
    }
}

// Works out a golfer's all-around and total driving statistics, each with its text. They add up the
// golfer's places in simple statistics, so those must be ranked first.
static void CalcComplex1PlayerStats(int golferID) {
    CalcAllAroundScore(golferID, &gPgaStatRankings[GM_PGA_STAT_ALLAROUND].aValues[golferID].fValue);
    CalcTotalDriving(golferID, &gPgaStatRankings[GM_PGA_STAT_TOTALDRIVING].aValues[golferID].fValue);
    GM_PgaTourSim_GetStatValString(GM_PGA_STAT_ALLAROUND,
                                   gPgaStatRankings[GM_PGA_STAT_ALLAROUND].aValues[golferID].fValue,
                                   gPgaStatRankings[GM_PGA_STAT_ALLAROUND].aValues[golferID].szValue);
    GM_PgaTourSim_GetStatValString(GM_PGA_STAT_TOTALDRIVING,
                                   gPgaStatRankings[GM_PGA_STAT_TOTALDRIVING].aValues[golferID].fValue,
                                   gPgaStatRankings[GM_PGA_STAT_TOTALDRIVING].aValues[golferID].szValue);
}

static void CalcAllComplex1Stats(void) {
    s32 i;

    for (i = 0; i < PGA_NUM_GOLFERS; i++) {
        CalcComplex1PlayerStats(i);
    }
}

static void CalcAllComplex1Rankings(PlayerNumber_t userID) {
    s32 i;

    for (i = GM_PGA_STAT_SIMPLE_COUNT; i < GM_PGA_STAT_COMPLEX1_COUNT; i++) {
        CalcRankingsForStat(userID, i);
    }
}

// Works out a golfer's ball striking statistic, with its text. It adds in the golfer's place in total
// driving, so that must be ranked first.
static void CalcComplex2PlayerStats(int golferID) {
    CalcBallStriking(golferID, &gPgaStatRankings[GM_PGA_STAT_BALLSTRIKING].aValues[golferID].fValue);
    GM_PgaTourSim_GetStatValString(GM_PGA_STAT_BALLSTRIKING,
                                   gPgaStatRankings[GM_PGA_STAT_BALLSTRIKING].aValues[golferID].fValue,
                                   gPgaStatRankings[GM_PGA_STAT_BALLSTRIKING].aValues[golferID].szValue);
}

static void CalcAllComplex2Stats(void) {
    s32 i;

    for (i = 0; i < PGA_NUM_GOLFERS; i++) {
        CalcComplex2PlayerStats(i);
    }
}

static void CalcAllComplex2Rankings(PlayerNumber_t userID) {
    CalcRankingsForStat(userID, GM_PGA_STAT_BALLSTRIKING);
}

// Works out and ranks every statistic of every tour golfer. The combined statistics add up places in others,
// so those others are ranked before them.
static void CalcAllStats(PlayerNumber_t userID) {
    CalcAllSimpleStats(userID);
    CalcAllSimpleRankings(userID);
    CalcAllComplex1Stats();
    CalcAllComplex1Rankings(userID);
    CalcAllComplex2Stats();
    CalcAllComplex2Rankings(userID);
}

// Yards per drive: all drives' distance over the number of drives.
static u8 CalcDrivingDistance(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDivide(pStatCounts->totalDriveDistance, pStatCounts->nDrives, pVal);
}

// Divides into *pVal. With nothing to divide by, a golfer with none of the thing counted yet, it gives 0 and
// returns 0.
static u8 SafeDivide(u32 top, u32 bottom, f32* pVal) {
    u8 result;

    if (bottom == 0) {
        *pVal = 0.0f;
        result = 0;
    } else {
        *pVal = (f32)top / (f32)bottom;
        result = 1;
    }
    return result;
}

// Driving accuracy: the percent of fairways hit (the par 4s and 5s).
static u8 CalcAccuracy(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDividePct(pStatCounts->nFairwaysHit, pStatCounts->nFairwaysPossible, pVal);
}

// SafeDivide, as a percentage.
static u8 SafeDividePct(u32 top, u32 bottom, f32* pVal) {
    u8 result;

    if (bottom == 0) {
        *pVal = 0.0f;
        result = 0;
    } else {
        *pVal = 100.0f * ((f32)top / (f32)bottom);
        result = 1;
    }
    return result;
}

// Greens in regulation: the percent of holes on which the green was hit in regulation.
static u8 CalcGIR(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDividePct(pStatCounts->nGreensHit, pStatCounts->nHoles, pVal);
}

// Putts per round.
static u8 CalcPuttsPerRound(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDivide(pStatCounts->nPutts, pStatCounts->nRounds, pVal);
}

// Putting average: putts per green hit in regulation.
static u8 CalcPuttingAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDivide(pStatCounts->nGIRPutts, pStatCounts->nGreensHit, pVal);
}

// Sand saves: the saves as a percent of the holes on which the golfer was in a bunker. The player's save is
// par or better on such a hole; a pro's is made up (GM_PgaTourSim_SimEntrantStatsOnHole).
static u8 CalcSandSave(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDividePct(pStatCounts->nBunkerSaves, pStatCounts->nBunkers, pVal);
}

// Scrambling: of the greens missed in regulation, the percent on which the golfer still made par or better.
static u8 CalcScrambling(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDividePct(pStatCounts->nNonGIRPars, pStatCounts->nHoles - pStatCounts->nGreensHit, pVal);
}

// Bounce back: the birdies or better made on the hole after a bogey or worse, as a percent of the bogeys or
// worse.
static u8 CalcBounceBack(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDividePct(pStatCounts->nBirdiesAfterBogey, pStatCounts->nBogeysOrWorse, pVal);
}

// Holes played per eagle (0 while the golfer has none).
static u8 CalcHolesPerEagle(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDivide(pStatCounts->nHoles, pStatCounts->nEagles, pVal);
}

// Birdie average: birdies or better per round.
static u8 CalcBirdieAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDivide(pStatCounts->nBirdies, pStatCounts->nRounds, pVal);
}

// The percent of the par 3s played that the golfer finished under par.
static u8 CalcPar3BirdieAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDividePct(pStatCounts->nPar3Birdies, pStatCounts->nPar3Holes, pVal);
}

// The percent of the par 4s played that the golfer finished under par.
static u8 CalcPar4BirdieAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDividePct(pStatCounts->nPar4Birdies, pStatCounts->nPar4Holes, pVal);
}

// The percent of the par 5s played that the golfer finished under par.
static u8 CalcPar5BirdieAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDividePct(pStatCounts->nPar5Birdies, pStatCounts->nPar5Holes, pVal);
}

// Birdie conversion: of the greens hit in regulation, the percent on which the golfer made birdie or better.
static u8 CalcBirdieConversion(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDividePct(pStatCounts->nGIRBirdies, pStatCounts->nGreensHit, pVal);
}

// Scoring average: strokes per round.
static u8 CalcScoringAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDivide(pStatCounts->nStrokes, pStatCounts->nRounds, pVal);
}

// Par breakers: birdies plus eagles as a percent of the holes played. nBirdies counts every hole under
// par, eagles included, so each eagle counts twice.
static u8 CalcParBreakers(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDividePct(pStatCounts->nBirdies + pStatCounts->nEagles, pStatCounts->nHoles, pVal);
}

// Par 3 performance: strokes per par 3.
static u8 CalcPar3ScoringAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDivide(pStatCounts->nPar3Strokes, pStatCounts->nPar3Holes, pVal);
}

// Par 4 performance: strokes per par 4.
static u8 CalcPar4ScoringAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDivide(pStatCounts->nPar4Strokes, pStatCounts->nPar4Holes, pVal);
}

// Par 5 performance: strokes per par 5.
static u8 CalcPar5ScoringAvg(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    return SafeDivide(pStatCounts->nPar5Strokes, pStatCounts->nPar5Holes, pVal);
}

static u8 CalcLongestDrive(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    *pVal = pStatCounts->longestDrive;
    return 1;
}

static u8 CalcLongestPutt(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    *pVal = pStatCounts->longestPutt;
    return 1;
}

static u8 CalcTotalEagles(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    *pVal = pStatCounts->nEagles;
    return 1;
}

static u8 CalcTotalBirdies(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    *pVal = pStatCounts->nBirdies;
    return 1;
}

static u8 CalcConsecutiveCuts(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    *pVal = pStatCounts->nConsecutiveCuts;
    return 1;
}

static u8 CalcSeasonWinnings(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    *pVal = pStatCounts->seasonWinnings;
    return 1;
}

static u8 CalcCareerWinnings(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    *pVal = pStatCounts->careerWinnings;
    return 1;
}

static u8 CalcRounds(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    *pVal = pStatCounts->nRounds;
    return 1;
}

static u8 CalcPlayerOfYearPoints(GM_Pga_StatCounts* pStatCounts, f32* pVal) {
    *pVal = pStatCounts->playerOfYearPoints;
    return 1;
}

// The golfer's place in a statistic's ranking. The combined statistics below are sums of these, so in them
// lower is better.
static inline f32 StatRank(GM_Pga_StatTypes_t nStat, int nGolfer) {
    return gPgaStatRankings[nStat].aRanks[nGolfer];
}

static void CalcAllAroundScore(int golferID, f32* pVal) {
    *pVal = StatRank(GM_PGA_STAT_DRIVING, golferID) + StatRank(GM_PGA_STAT_FAIRWAYS, golferID)
          + StatRank(GM_PGA_STAT_GIR, golferID) + StatRank(GM_PGA_STAT_PUTTING, golferID)
          + StatRank(GM_PGA_STAT_SAVES, golferID) + StatRank(GM_PGA_STAT_HOLESPEREAGLE, golferID)
          + StatRank(GM_PGA_STAT_BIRDIESPERROUND, golferID) + StatRank(GM_PGA_STAT_SCORING, golferID);
}

static void CalcTotalDriving(int golferID, f32* pVal) {
    *pVal = StatRank(GM_PGA_STAT_DRIVING, golferID) + StatRank(GM_PGA_STAT_FAIRWAYS, golferID);
}

static void CalcBallStriking(int golferID, f32* pVal) {
    *pVal = StatRank(GM_PGA_STAT_TOTALDRIVING, golferID) + StatRank(GM_PGA_STAT_GIR, golferID);
}

// Pays the prize money of one place: cash, the prizes of the rows it fills, is split evenly between the
// splitNWays entrants who share it, from row splitStart of the score order on. Each share, in whole dollars,
// is added to its golfer's month, season and career winnings. The player's is also kept for the prize
// cheque shown after the tournament (GameModeDriverPGATour_AwardMoney).
static void SplitWinnings(PlayerNumber_t userID, int cash, int splitStart, int splitNWays) {
    int i;
    s32 splitCash;

    if (splitNWays == 0) {
        return;
    }
    splitCash = (f32)cash / (f32)splitNWays;
    for (i = 0; i < splitNWays; i++) {
        int entrantID = gPgaScoreRanking.aEntrants[splitStart + i];
        PgaTourSim_Entrant_MC_t* pEntrant_MC = GetEntrantMCPtr(userID, entrantID);

        pEntrant_MC->nWinnings = splitCash;
        gpSaveData[userID].tour.aStats[GM_PgaTourSim_GetGolferIDFromEntrantID(userID, entrantID)]
            .monthlyWinnings += splitCash;
        gpSaveData[userID].tour.aStats[GM_PgaTourSim_GetGolferIDFromEntrantID(userID, entrantID)]
            .seasonWinnings += splitCash;
        gpSaveData[userID].tour.aStats[GM_PgaTourSim_GetGolferIDFromEntrantID(userID, entrantID)]
            .careerWinnings += splitCash;
        if (GM_PgaTourSim_IsEntrantUser(userID, entrantID)) {
            GameModeDriverPGATour_AwardMoney(userID, splitCash);
        }
    }
}

// Pays out the purse at the tournament's end. Each of the first PGA_NUM_PAID_PLACES rows of the score order
// is worth a prize, and entrants who share a place split the prizes of the rows they fill. The entrants who
// were cut come last and get nothing.
static void GM_PgaTourSim_DistributeWinnings(PlayerNumber_t userID, int purse, int firstPrize) {
    s32 i;
    s32 lastRank = -1;
    s32 cash = 0;
    s32 splitStart = 0;
    s32 splitNWays = 0;
    s32 nEntrants = GM_PgaTourSim_GetNumEntrants(userID);
    s32 entrantID;

    CalcScoreRankingsIfDirty(userID);
    for (i = 0; i < nEntrants; i++) {
        entrantID = gPgaScoreRanking.aEntrants[i];
        if (gPgaScoreRanking.aRanks[entrantID] != lastRank && i < PGA_NUM_PAID_PLACES) {
            SplitWinnings(userID, cash, splitStart, splitNWays);
            lastRank = gPgaScoreRanking.aRanks[entrantID];
            splitStart = i;
            splitNWays = 0;
            cash = 0;
        }
        if (GM_PgaTourSim_GetWasCutFromEntrantID(userID, entrantID)) {
            break;
        }
        if (i < PGA_NUM_PAID_PLACES) {
            cash += GM_Earnings_TournamentPayout(purse, firstPrize, i);
        }
        // an entrant below the paid rows who made the cut is counted into the last paid place
        splitNWays++;
    }
    SplitWinnings(userID, cash, splitStart, splitNWays);
}

// Sorts golfers for a statistic where lower is better. A golfer with no value (0) comes after every golfer
// with one. Golfers whose values read the same as text go by name.
static s32 StatRankIncreasing(const void* arg1, const void* arg2) {
    s32 golferID0 = *(const s32*)arg1;
    s32 golferID1 = *(const s32*)arg2;
    s32 result;
    PlayerNumber_t userID = gPgaStatSort.nPlayer;
    f32 statVal0 = gPgaStatRankings[gPgaStatSort.nStat].aValues[golferID0].fValue;
    f32 statVal1 = gPgaStatRankings[gPgaStatSort.nStat].aValues[golferID1].fValue;

    if (strcmp(gPgaStatRankings[gPgaStatSort.nStat].aValues[golferID0].szValue,
               gPgaStatRankings[gPgaStatSort.nStat].aValues[golferID1].szValue) != 0) {
        if (statVal0 < statVal1) {
            if (0.0f == statVal0) {
                result = 1;
            } else {
                result = -1;
            }
        } else if (statVal0 > statVal1) {
            if (0.0f == statVal1) {
                result = -1;
            } else {
                result = 1;
            }
        }
    } else {
        result = strcmp(GM_PgaTourSim_GetNameFromGolferID(userID, golferID0),
                        GM_PgaTourSim_GetNameFromGolferID(userID, golferID1));
    }
    return result;
}

// Sorts golfers for a statistic where higher is better. Golfers whose values read the same as text go by
// name.
static s32 StatRankDecreasing(const void* arg1, const void* arg2) {
    s32 golferID0 = *(const s32*)arg1;
    s32 golferID1 = *(const s32*)arg2;
    s32 result;
    PlayerNumber_t userID = gPgaStatSort.nPlayer;
    f32 statVal0 = gPgaStatRankings[gPgaStatSort.nStat].aValues[golferID0].fValue;
    f32 statVal1 = gPgaStatRankings[gPgaStatSort.nStat].aValues[golferID1].fValue;

    if (strcmp(gPgaStatRankings[gPgaStatSort.nStat].aValues[golferID0].szValue,
               gPgaStatRankings[gPgaStatSort.nStat].aValues[golferID1].szValue) != 0) {
        if (statVal0 > statVal1) {
            result = -1;
        } else if (statVal0 < statVal1) {
            result = 1;
        }
    } else {
        result = strcmp(GM_PgaTourSim_GetNameFromGolferID(userID, golferID0),
                        GM_PgaTourSim_GetNameFromGolferID(userID, golferID1));
    }
    return result;
}

// Sorts entrants for the score order: the tournament's winner first, then the lowest score to par over the
// holes finished, and those who were cut last. Entrants level on that go by their golfers' names.
static s32 TournamentRankIncreasing(const void* arg1, const void* arg2) {
    PgaTourSim_Entrant_MC_t* pEntrant_MC0;
    PgaTourSim_Entrant_MC_t* pEntrant_MC1;
    int entrantID0;
    int entrantID1;
    s32 relScore0;
    s32 relScore1;
    s32 result;
    PlayerNumber_t userID;

    entrantID0 = *(const s32*)arg1;
    entrantID1 = *(const s32*)arg2;
    userID = gPgaScoreSort.nPlayer;
    pEntrant_MC0 = GetEntrantMCPtr(userID, entrantID0);
    pEntrant_MC1 = GetEntrantMCPtr(userID, entrantID1);
    relScore0 = GM_PgaTourSim_GetRelativeScoreFromEntrantID(
        userID, entrantID0, !GM_PgaTourSim_IsEntrantUser(userID, entrantID0));
    if (GM_PgaTourSim_GetWasCutFromEntrantID(userID, entrantID0)) {
        relScore0 = PGA_SCORE_CUT;
    } else if (entrantID0 == gpSaveData[userID].tour.field.nWinner) {
        relScore0 = PGA_SCORE_WINNER;
    }
    relScore1 = GM_PgaTourSim_GetRelativeScoreFromEntrantID(
        userID, entrantID1, !GM_PgaTourSim_IsEntrantUser(userID, entrantID1));
    if (GM_PgaTourSim_GetWasCutFromEntrantID(userID, entrantID1)) {
        relScore1 = PGA_SCORE_CUT;
    } else if (entrantID1 == gpSaveData[userID].tour.field.nWinner) {
        relScore1 = PGA_SCORE_WINNER;
    }
    if (relScore0 < relScore1) {
        result = -1;
    } else if (relScore0 > relScore1) {
        result = 1;
    } else {
        result = strcmp(GM_PgaTourSim_GetNameFromGolferID(userID, pEntrant_MC0->nGolfer),
                        GM_PgaTourSim_GetNameFromGolferID(userID, pEntrant_MC1->nGolfer));
    }
    return result;
}

// Sorts the entrants who were cut among themselves: the lowest score to par first, then by their golfers'
// names.
static s32 TournamentRankIncreasingForCutEntrants(const void* arg1, const void* arg2) {
    int entrantID0 = *(const s32*)arg1;
    int entrantID1 = *(const s32*)arg2;
    PlayerNumber_t userID = gPgaScoreSort.nPlayer;
    PgaTourSim_Entrant_MC_t* pEntrant_MC0 = GetEntrantMCPtr(userID, entrantID0);
    PgaTourSim_Entrant_MC_t* pEntrant_MC1 = GetEntrantMCPtr(userID, entrantID1);
    s32 relScore0 = GM_PgaTourSim_GetRelativeScoreFromEntrantID(
        userID, entrantID0, !GM_PgaTourSim_IsEntrantUser(userID, entrantID0));
    s32 relScore1 = GM_PgaTourSim_GetRelativeScoreFromEntrantID(
        userID, entrantID1, !GM_PgaTourSim_IsEntrantUser(userID, entrantID1));
    s32 result;

    if (relScore0 < relScore1) {
        result = -1;
    } else if (relScore0 > relScore1) {
        result = 1;
    } else {
        result = strcmp(GM_PgaTourSim_GetNameFromGolferID(userID, pEntrant_MC0->nGolfer),
                        GM_PgaTourSim_GetNameFromGolferID(userID, pEntrant_MC1->nGolfer));
    }
    return result;
}

// Empty: no movie plays for the player's tour awards.
static void PlayPGAAwardVideo(int movieIndex, int numRandom) {
}

// Has every statistic worked out again the next time one is asked for (val 1, the only value passed).
void GM_PgaTourSim_SetStatsDirty(u8 val) {
    gbStatsDirty = val;
}

// Has the score order made again the next time it is asked for (val 1, the only value passed).
void GM_PgaTourSim_SetScoresDirty(u8 val) {
    gbScoresDirty = val;
}
