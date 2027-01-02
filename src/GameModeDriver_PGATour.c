// GameModeDriver_PGATour.c: the PGA TOUR career (GM_PgaTour_mode): ten seasons of up to 31 tournaments
// (gPgaData), kept in save profile 0 (SeasonInfo). The player plays each round against a simulated field
// (PGATourSimulation.c); tournaments skipped on the calendar are simulated.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/earnings.h"
#include "game/modes/pgatour.h"
#include "game/modes/pgatoursim.h"
#include "game/frontend.h"

// The player's options from before a tour round. Shutdown puts back the weather and the wind, but not the
// green speed.
s32 gPgaSavedWeather = WEATHER_OPTION_MODE_CLEAR;
s32 gPgaSavedGreenSpeed = GREEN_SPEED_MEDIUM;

PGA_Master gPgaData;
PgaTour_WinInfo gPgaWinInfo;
GM_Pga_StatCounts gPgaRoundStats;   // the player's statistics for the round being played

s32 gPgaPlayoffHole;            // the last playoff hole chosen, 15 to 17; 16 before the first
u8  gbPgaTourRoundActive;       // from a tour round's start until the mode shuts down
s32 gPgaSavedWind;              // another of the options from before a tour round

static void GameModeDriverPGATour_LoadPGAcFromStream(TStreamData* pStreamData);
static void GameModeDriverPGATour_LoadPGAtFromStream(TStreamData* pStreamData);
static void GameModeDriverPGATour_LoadPGApFromStream(TStreamData* pStreamData);
static void GameModeDriverPGATour_Locale_PgaTourMode_LoadPGAnFromStream(TStreamData* pStreamData);
static void GameModeDriverPGATour_Shutdown(void);
static void GameModeDriverPGATour_StartGamePreData(void);
static void GameModeDriverPGATour_EndGame(void);
static u8   GameModeDriverPGATour_IsPuttForLead(int playerID);
static u8   GameModeDriverPGATour_IsPuttForWin(int playerID);
static s32  GameModeDriverPGATour_GetCurrentLead(int playerID);
static s32  GameModeDriverPGATour_GetPotentialLead(int playerID);
static s32  GameModeDriverPGATour_GetPotentialHoleResult(int playerID);
static void GameModeDriverPGATour_EndTournament(PlayerNumber_t userID);
static void GameModeDriverPGATour_SimCurrentTournament(PlayerNumber_t userID, u8 simUser);
static void GameModeDriverPGATour_PostHoleLoadInit(void);
static void GameModeDriverPGATour_EndHole(void);
static u8   GameModeDriverPGATour_GameFinished(u8 bPredict);
static u8   GameModeDriverPGATour_GoToPlayoff(u8 bPredict);
static s32  GameModeDriverPGATour_GetEventOnOrAfter(s32 eventID);
static s32  GameModeDriverPGATour_GetNEventsWon(void);

// The mode's setup: one player, no mulligans, and stroke play's rules for the turns and the end of a hole.
// nNumRoundsToPlay is the tournament's once a round is about to start.
void GameModeDriverPGATour_Init(void) {
    gpGame->pfnInit = GameModeDriverPGATour_Init;
    gpGame->pfnShutdown = GameModeDriverPGATour_Shutdown;
    gpGame->pfnLoadHole = GameModeDriverPGATour_PostHoleLoadInit;
    gpGame->pfnSetupNextGolfer = GameModeStroke_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeStroke_GetHonors;
    gpGame->pfnHoleFinished = GameModeStroke_HoleFinished;
    gpGame->pfnGameFinished = GameModeDriverPGATour_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeDriverPGATour_GoToPlayoff;
    gpGame->pfnStartGamePreData = GameModeDriverPGATour_StartGamePreData;
    gpGame->pfnEndHole = GameModeDriverPGATour_EndHole;
    gpGame->pfnEndGame = GameModeDriverPGATour_EndGame;
    gpGame->pfnIsPuttForLead = GameModeDriverPGATour_IsPuttForLead;
    gpGame->pfnIsPuttForWin = GameModeDriverPGATour_IsPuttForWin;
    gpGame->pfnGetCurrentLead = GameModeDriverPGATour_GetCurrentLead;
    gpGame->pfnGetPotentialLead = GameModeDriverPGATour_GetPotentialLead;
    gpGame->pfnGetPotentialHoleResult = GameModeDriverPGATour_GetPotentialHoleResult;
    gpGame->bDefaultScorecard = 0;
    gpGame->nScoringType = GM_SCORING_STROKES;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gpGame->nCurrentRound = 0;
    gpGame->nNumRoundsToPlay = 1;
    gSession.nSplitScreen = 0;
}

// As a round is torn down (GM_DeInitModule).
void GameModeDriverPGATour_FreeStreamMemory_Empty(void) {
}

// Has the stream loader hand over the tour's data.
void GameModeDriverPGATour_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('PGAc', GameModeDriverPGATour_LoadPGAcFromStream);
    Stream_RegisterLoadChunkCallback('PGAt', GameModeDriverPGATour_LoadPGAtFromStream);
    Stream_RegisterLoadChunkCallback('PGAp', GameModeDriverPGATour_LoadPGApFromStream);
    Stream_RegisterLoadChunkCallback('PGAn', GameModeDriverPGATour_Locale_PgaTourMode_LoadPGAnFromStream);
}

void GameModeDriverPGATour_UnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('PGAc');
    Stream_UnregisterLoadChunkCallback('PGAt');
    Stream_UnregisterLoadChunkCallback('PGAp');
    Stream_UnregisterLoadChunkCallback('PGAn');
}

// The season's tournaments.
static void GameModeDriverPGATour_LoadPGAcFromStream(TStreamData* pStreamData) {
    Stream_StreamLoadFixedSize(pStreamData, sizeof(gPgaData.calendar), gPgaData.calendar);
}

// The tournaments' formats: rounds, courses, tees, pins and greens.
static void GameModeDriverPGATour_LoadPGAtFromStream(TStreamData* pStreamData) {
    Stream_StreamLoadFixedSize(pStreamData, sizeof(gPgaData.tournaments), gPgaData.tournaments);
}

// The sponsorships on offer.
static void GameModeDriverPGATour_LoadPGApFromStream(TStreamData* pStreamData) {
    Stream_StreamLoadFixedSize(pStreamData, sizeof(gPgaData.sponsorships), gPgaData.sponsorships);
}

// The tournaments' names, copied to memory of their own.
static void GameModeDriverPGATour_Locale_PgaTourMode_LoadPGAnFromStream(TStreamData* pStreamData) {
    void* pStrTable;
    u32 datasize = Stream_StreamLoadVariableSize(pStreamData, &pStrTable);
    if (datasize) {
        gPgaData.pStrTable = Mem_AllocFunc(datasize, 0x10, 1);
        Mem_cpy(gPgaData.pStrTable, pStrTable, datasize);
        Circular_MemFreeFunc(pStreamData);
    }
}

// The tour round is over: the player gets back the weather and wind options it replaced.
static void GameModeDriverPGATour_Shutdown(void) {
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gSession.options.nWeather = gPgaSavedWeather;
    gSession.options.nWind = gPgaSavedWind;
    gbPgaTourRoundActive = 0;
}

// A round starts: how many rounds the tournament has, which clearing the last game's data has just put back
// to 1 (GM_ClearDataForNewGame).
static void GameModeDriverPGATour_StartGamePreData(void) {
    s32 tour_num = gPgaData.calendar[gpSaveData->tour.nEvent].tournament - 1;
    gpGame->nNumRoundsToPlay = gPgaData.tournaments[tour_num].nRounds;
}

// Sets up the course for the current round of a tournament with this format: which course, and its tees,
// pins and green speed.
static void GameModeDriverPGATour_SetTournament(s32 tournament) {
    PlayerNumber_t userID = PLR_1_e;
    Tournament_events_t* pEvent = &gPgaData.tournaments[tournament];
    PlayerNumber_t i;
    int h;
    s32 nTeeSet;
    nTeeSet = pEvent->nTeeSet;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gSession.nTeeSet[i] = nTeeSet;
    }
    pEvent->nTeeSet = nTeeSet;
    GM_SetCurrentCourse(gPgaData.tournaments[tournament].round[gpGame->nCurrentRound].nCourse);
    gSession.nPinSet = gPgaData.tournaments[tournament].round[gpSaveData[userID].tour.nRound].pinPosition - 1;
    for (h = 0; h < 18; h++) {
        gpGame->nPinSet[h] =
            gPgaData.tournaments[tournament].round[gpSaveData[userID].tour.nRound].pinPosition - 1;
    }
    gPgaSavedGreenSpeed = gSession.options.nGreenSpeed;
    gSession.options.nGreenSpeed =
        (u8)gPgaData.tournaments[tournament].round[gpSaveData[userID].tour.nRound].nGreenSpeed;
    Physics_SetGreenSpeedByType(gSession.options.nGreenSpeed);
}

// Sets up the next round of the current tournament from the menus: clear weather, no wind, the course, the
// field's scores for the round (GM_PgaTourSim_SimRound) and the player's empty round statistics.
void GameModeDriverPGATour_PrepareForTeeOff(void) {
    PlayerNumber_t userID = PLR_1_e;
    s32 selectedEvent = gpSaveData[userID].tour.nEvent;
    GM_Pga_StatCounts* pStatCounts = &gPgaRoundStats;
    s32 tour_num;
    gPgaSavedWeather = gSession.options.nWeather;
    gPgaSavedWind = gSession.options.nWind;
    gSession.options.nWeather = WEATHER_OPTION_MODE_CLEAR;
    gSession.options.nWind = WIND_CALM;
    gbPgaTourRoundActive = 1;
    gPgaPlayoffHole = 16;
    gPgaWinInfo.placed = 0;
    if (gPgaData.calendar[selectedEvent].tournament) {
        gSession.nNumPlayers = 1;
        gpGame->nCurrentRound = gpSaveData[userID].tour.nRound;
        tour_num = gPgaData.calendar[selectedEvent].tournament - 1;
        gpGame->nNumRoundsToPlay = gPgaData.tournaments[tour_num].nRounds;
        GameModeDriverPGATour_SetTournament(gPgaData.calendar[selectedEvent].tournament - 1);
        GM_PgaTourSim_SetUserQuit(0, 0);
        GM_PgaTourSim_SimRound(0, &gpSaveData[userID].tour.aEvents[gpSaveData[userID].tour.nEvent],
                    gpSaveData[userID].tour.nRound,
                    gPgaData.tournaments[tour_num].aFieldLowScore[GameModeDriverPGATour_GetCurrentBracket(0)],
                    PGATOURSIM_SIMROUND_USER_ENTERED | PGATOURSIM_SIMROUND_USER_TEES_OFF);
        Mem_set(pStatCounts, 0, sizeof(*pStatCounts));
        pStatCounts->nRounds++;
        if (gpSaveData[userID].tour.nRound == 0) {
            pStatCounts->nEvents++;
        }
        GM_SelectHoleSet(GM_HOLES_ALL);
    }
}

// Whether a PGA TOUR round is being played.
u8 GM_Currently_PgaTourMode(void) {
    return gbPgaTourRoundActive;
}

// A round has been played to its end, playoff included. The second round of a tournament of four rounds
// makes the cut, and the last round ends the tournament. The season moves on only in the menus
// (GameModeDriverPGATour_CheckAdvanceTournament).
static void GameModeDriverPGATour_EndGame(void) {
    PlayerNumber_t userID = PLR_1_e;
    if (gpSaveData[userID].tour.nRound == 0) {
        SeasonInfo* pTourData = &gpSaveData[userID].tour;
        pTourData->nEventsStarted++;
    }
    if (GameModeDriverPGATour_GetRounds(gpSaveData[userID].tour.nEvent) >= PGA_MAX_ROUNDS &&
        gpSaveData[userID].tour.nRound == 1) {
        GM_PgaTourSim_CutBadGolfers(0);
        if (GM_PgaTourSim_GetWasCutFromEntrantID(0, PGA_USER_ENTRANT)) {
            PGATourSeason_EventData* pEventData =
                &gpSaveData[userID].tour.aEvents[gpSaveData[userID].tour.nEvent];
            pEventData->nUserRankType = GM_PGA_RANKTYPE_CUT;
        }
    }
    gpSaveData[userID].tour.aEvents[gpSaveData[userID].tour.nEvent].nUserScore
            = GM_PgaTourSim_GetTotalScoreFromEntrantID(0, PGA_USER_ENTRANT, 1);
    if (gpSaveData[userID].tour.nRound + 1 >=
        GameModeDriverPGATour_GetRounds(gpSaveData[userID].tour.nEvent)) {
        GameModeDriverPGATour_EndTournament(0);
    }
}

// Whether the next stroke takes the lead if it holes the ball: level with the best opponent or behind on
// the finished holes, and ahead once this one is counted. In a playoff, whether it beats the best
// opponent's score on the hole.
static u8 GameModeDriverPGATour_IsPuttForLead(int playerID) {
    int result;
    if (gpGame->bInPlayoff) {
        return gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()] + 1 <
               GM_PgaTourSim_GetBestOpponentPlayoffHoleScore(playerID, GM_GetCurrentHoleIndex());
    }
    result = 0;
    if (GM_GetGolferRelativeCumulativeScore(playerID, 0)
        >= GM_PgaTourSim_GetBestOpponentRelativeScore(playerID, 1) &&
        GM_GetGolferRelativeCumulativeScore(playerID, 1) + 1
                < GM_PgaTourSim_GetBestOpponentRelativeScore(playerID, 1)) {
        result = 1;
    }
    return result;
}

// Whether the next stroke wins the tournament if it holes the ball: on the last hole of the last round,
// when it finishes ahead of everyone; in a playoff, when it beats the best opponent's score on the hole.
static u8 GameModeDriverPGATour_IsPuttForWin(int playerID) {
    s32 nRounds;
    if (gpGame->bInPlayoff) {
        return GameModeDriverPGATour_IsPuttForLead(playerID);
    }
    nRounds = GameModeDriverPGATour_GetRounds(gpSaveData[playerID].tour.nEvent);
    return GM_GetNumHolesRemainingInRound() == 1 && gpSaveData[playerID].tour.nRound + 1 >= nRounds &&
           GM_GetGolferRelativeCumulativeScore(playerID, 1) + 1
                   < GM_PgaTourSim_GetBestOpponentRelativeScore(playerID, 1);
}

// The player's lead over the best opponent in strokes, negative when behind. It goes by the player's
// finished holes; in a playoff, by the strokes so far on the hole being played.
static s32 GameModeDriverPGATour_GetCurrentLead(int playerID) {
    if (gpGame->bInPlayoff) {
        return GM_PgaTourSim_GetBestOpponentPlayoffHoleScore(playerID, GM_GetCurrentHoleIndex())
                - gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()];
    }
    return GM_PgaTourSim_GetBestOpponentRelativeScore(playerID, 1)
            - GM_GetGolferRelativeCumulativeScore(playerID, 0);
}

// What the player's lead becomes if the next stroke holes the ball.
static s32 GameModeDriverPGATour_GetPotentialLead(int playerID) {
    if (gpGame->bInPlayoff) {
        return GM_PgaTourSim_GetBestOpponentPlayoffHoleScore(playerID, GM_GetCurrentHoleIndex()) -
               (gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()] + 1);
    }
    return GM_PgaTourSim_GetBestOpponentRelativeScore(playerID, 1)
            - (GM_GetGolferRelativeCumulativeScore(playerID, 1) + 1);
}

// The tour does not play for single holes, so it never says how one ends.
static s32 GameModeDriverPGATour_GetPotentialHoleResult(int playerID) {
    return kGolferHoleResultUnknown;
}

// The player's prize from the tournament just played, for the check shown after it (GameUICommands.c).
PgaTour_WinInfo* GameModeDriverPGATour_GetWinInfo(void) {
    return &gPgaWinInfo;
}

// Queues the movies for a tournament the player has won; nothing ever shows them. There is one for the first
// tour win, one each for tournaments 8 and 9, and one of four at random for a major, or another once
// tour.aEvents has three major wins up to this one. This win is not in it yet, but one in the same
// major last season still is.
static void GameModeDriverPGATour_PlayEndOfGameMovies(void) {
    PlayerNumber_t userID = PLR_1_e;
    GM_PgaTour_EventSlot_t* pEventInfo =
        GameModeDriverPGATour_GetEventInfo(gpSaveData[userID].tour.nEvent);
    int i;
    int numMajors;
    if (gPgaWinInfo.placed == 1) {
        if (GameModeDriverPGATour_GetNEventsWon() == 0) {
            GUI_QueUIMessageMessage(GUI_QUEUE_MOVIE, 31, 0, 0);
        }
        if (pEventInfo->isAMajor) {
            numMajors = 0;
            for (i = 0; i <= gpSaveData[userID].tour.nEvent; i++) {
                if (gPgaData.calendar[i].isAMajor && gpSaveData[userID].tour.aEvents[i].nUserRank == 1) {
                    numMajors++;
                }
            }
            if (numMajors >= 3) {
                GUI_QueUIMessageMessage(GUI_QUEUE_MOVIE, 8, 0, 0);
            } else {
                GUI_QueUIMessageMessage(GUI_QUEUE_MOVIE, (Misc_RandFunc(RANDOM_PRESENTATION) & 3) + 27, 0, 0);
            }
        } else if (gpSaveData[userID].tour.nEvent == 9) {
            GUI_QueUIMessageMessage(GUI_QUEUE_MOVIE, 9, 0, 0);
        } else if (gpSaveData[userID].tour.nEvent == 8) {
            GUI_QueUIMessageMessage(GUI_QUEUE_MOVIE, 10, 0, 0);
        }
    }
}

// The player has played a tournament to its end: settles the winner and pays the player's prize money. The
// first win of each tournament is kept in the profile for the trophy room.
static void GameModeDriverPGATour_EndTournament(PlayerNumber_t userID) {
    s32 currBracket = GameModeDriverPGATour_GetCurrentBracket(userID);
    GM_PgaTour_EventSlot_t* pEventInfo =
        GameModeDriverPGATour_GetEventInfo(gpSaveData[userID].tour.nEvent);
    s32 winnings;
    GM_PgaTourSim_SimTournamentWinner(userID);
    if (GM_PgaTourSim_GetScoreRankFromEntrantID(userID, PGA_USER_ENTRANT) == 1) {
        GameModeDriverPGATour_PlayEndOfGameMovies();
        if (GM_Earnings_GiveAwardToUser(
                userID, &gpSaveData[userID].aTourWins[gpSaveData[userID].tour.nEvent].award)) {
            gpSaveData[userID].aTourWins[gpSaveData[userID].tour.nEvent].nScore
                    = GM_PgaTourSim_GetTotalScoreFromEntrantID(userID, PGA_USER_ENTRANT, 1);
            gpSaveData[userID].aTourWins[gpSaveData[userID].tour.nEvent].nPrizeThousands
                    = pEventInfo->winningsBracket[currBracket].firstWinnings;
        }
    }
    winnings = GM_PgaTourSim_GetLeaderboardWinningsFromEntrantID(userID, PGA_USER_ENTRANT);
    if (winnings) {
        GM_Earnings_AwardMoney(0, winnings, NULL);
        gPlayers[userID].money.tournMoneyThisCourse += winnings;
    }
}

// Writes a finished tournament into the season's record: its champion and the player's result. Scores go in
// to par. Then the season moves on to the next tournament it holds, or to -1 after the last.
static void GameModeDriverPGATour_AdvanceEvent(PlayerNumber_t userID) {
    PGATourSeason_EventData* pEvent = &gpSaveData[userID].tour.aEvents[gpSaveData[userID].tour.nEvent];
    s32 iWinnerEntry = GM_PgaTourSim_GetEntrantIDFromScoreRow(userID, 0);
    s32 golferID = GM_PgaTourSim_GetGolferIDFromEntrantID(userID, iWinnerEntry);
    strcpy(pEvent->szChampName, GM_PgaTourSim_GetNameFromGolferID(userID, golferID));
    pEvent->nChampScore = GM_PgaTourSim_GetRelativeScoreFromEntrantID(userID, iWinnerEntry, 1);
    if (GM_PgaTourSim_IsEntrantUser(userID, PGA_USER_ENTRANT)) {
        if (GM_PgaTourSim_GetWasCutFromEntrantID(userID, PGA_USER_ENTRANT)) {
            pEvent->nUserRank = 0;
            pEvent->nUserScore = 0;
            pEvent->nUserRankType = GM_PGA_RANKTYPE_CUT;
        } else {
            pEvent->nUserRank = GM_PgaTourSim_GetScoreRankFromEntrantID(userID, PGA_USER_ENTRANT);
            pEvent->nUserScore = GM_PgaTourSim_GetRelativeScoreFromEntrantID(userID, PGA_USER_ENTRANT, 1);
            pEvent->nUserRankType = GM_PGA_RANKTYPE_PLACED;
        }
    } else {
        pEvent->nUserRank = 0;
        pEvent->nUserScore = 0;
        pEvent->nUserRankType = GM_PGA_RANKTYPE_DID_NOT_PLAY;
    }
    gpSaveData[userID].tour.nRound = 0;
    gpSaveData[userID].tour.nEvent =
        GameModeDriverPGATour_GetEventOnOrAfter(gpSaveData[userID].tour.nEvent + 1);
}

// Adds the round's statistics to the player's for the season. The round's winnings, wins and Player of the
// Year points are always 0: PGATourSimulation.c adds those to the season's itself.
static void GameModeDriverPGATour_CommitUserRoundStatCounts(PlayerNumber_t userID) {
    GM_Pga_StatCounts* pSrcStatCounts = &gPgaRoundStats;
    GM_Pga_StatCounts* pDstStatCounts = &gpSaveData[userID].tour.aStats[PGA_USER_GOLFER];
    pDstStatCounts->nEvents += pSrcStatCounts->nEvents;
    pDstStatCounts->nRounds += pSrcStatCounts->nRounds;
    pDstStatCounts->longestDrive = pDstStatCounts->longestDrive <= pSrcStatCounts->longestDrive
                  ? pSrcStatCounts->longestDrive : pDstStatCounts->longestDrive;
    pDstStatCounts->nDrives += pSrcStatCounts->nDrives;
    pDstStatCounts->totalDriveDistance += pSrcStatCounts->totalDriveDistance;
    pDstStatCounts->longestPutt = pDstStatCounts->longestPutt <= pSrcStatCounts->longestPutt
                  ? pSrcStatCounts->longestPutt : pDstStatCounts->longestPutt;
    pDstStatCounts->nFairwaysHit += pSrcStatCounts->nFairwaysHit;
    pDstStatCounts->nFairwaysPossible += pSrcStatCounts->nFairwaysPossible;
    pDstStatCounts->nGreensHit += pSrcStatCounts->nGreensHit;
    pDstStatCounts->nHoles += pSrcStatCounts->nHoles;
    pDstStatCounts->nPutts += pSrcStatCounts->nPutts;
    pDstStatCounts->nGIRPutts += pSrcStatCounts->nGIRPutts;
    pDstStatCounts->nBunkerSaves += pSrcStatCounts->nBunkerSaves;
    pDstStatCounts->nBunkers += pSrcStatCounts->nBunkers;
    pDstStatCounts->nNonGIRPars += pSrcStatCounts->nNonGIRPars;
    pDstStatCounts->nBirdiesAfterBogey += pSrcStatCounts->nBirdiesAfterBogey;
    pDstStatCounts->nBogeysOrWorse += pSrcStatCounts->nBogeysOrWorse;
    pDstStatCounts->nEagles += pSrcStatCounts->nEagles;
    pDstStatCounts->nBirdies += pSrcStatCounts->nBirdies;
    pDstStatCounts->nPar3Birdies += pSrcStatCounts->nPar3Birdies;
    pDstStatCounts->nPar3Holes += pSrcStatCounts->nPar3Holes;
    pDstStatCounts->nPar4Birdies += pSrcStatCounts->nPar4Birdies;
    pDstStatCounts->nPar4Holes += pSrcStatCounts->nPar4Holes;
    pDstStatCounts->nPar5Birdies += pSrcStatCounts->nPar5Birdies;
    pDstStatCounts->nPar5Holes += pSrcStatCounts->nPar5Holes;
    pDstStatCounts->nGIRBirdies += pSrcStatCounts->nGIRBirdies;
    pDstStatCounts->nStrokes += pSrcStatCounts->nStrokes;
    pDstStatCounts->nPar3Strokes += pSrcStatCounts->nPar3Strokes;
    pDstStatCounts->nPar4Strokes += pSrcStatCounts->nPar4Strokes;
    pDstStatCounts->nPar5Strokes += pSrcStatCounts->nPar5Strokes;
    pDstStatCounts->seasonWinnings += pSrcStatCounts->seasonWinnings;
    pDstStatCounts->monthlyWinnings += pSrcStatCounts->monthlyWinnings;
    pDstStatCounts->nSeasonWins += pSrcStatCounts->nSeasonWins;
    pDstStatCounts->playerOfYearPoints += pSrcStatCounts->playerOfYearPoints;
    pDstStatCounts->careerWinnings += pSrcStatCounts->careerWinnings;
    pDstStatCounts->nCareerWins += pSrcStatCounts->nCareerWins;
}

// Back in the menus after a tour round: saves the round and moves the tournament on, or the season once it
// is over. A player who missed the cut has the rest of it simulated. A round the player quit is thrown away
// and has to be played again; a first round also gets a new field.
void GameModeDriverPGATour_CheckAdvanceTournament(PlayerNumber_t userID) {
    if (GM_PgaTourSim_DidUserQuit(userID)) {
        GM_PgaTourSim_ResetHoleScores(userID);
        if (gpSaveData[userID].tour.nRound == 0) {
            GM_PgaTourSim_ResetTournament(userID);
        }
    } else {
        GameModeDriverPGATour_CommitUserRoundStatCounts(userID);
        GM_PgaTourSim_SimStats(userID);
        GM_PgaTourSim_CommitRoundScores(userID);
        GM_PgaTourSim_ResetHoleScores(userID);
        gpSaveData[userID].tour.nRound++;
        if (GM_PgaTourSim_GetWasCutFromEntrantID(userID, PGA_USER_ENTRANT)) {
            GameModeDriverPGATour_SimCurrentTournament(userID, 0);
        }
        if (gpSaveData[userID].tour.nRound >=
            GameModeDriverPGATour_GetRounds(gpSaveData[userID].tour.nEvent)) {
            GameModeDriverPGATour_AdvanceEvent(userID);
        }
    }
}

// Notes the player's place and share of the purse as it is split, for the check
// (GameModeDriverPGATour_GetWinInfo). The money itself is paid by GameModeDriverPGATour_EndTournament.
void GameModeDriverPGATour_AwardMoney(PlayerNumber_t userID, s32 cash) {
    gPgaWinInfo.placed = 1;
    gPgaWinInfo.position = GM_PgaTourSim_GetScoreRankFromEntrantID(userID, PGA_USER_ENTRANT);
    gPgaWinInfo.winnings = cash;
}

// The prize bracket, 0 to 9: it goes up with the share of the tour's tournaments that the player has won at
// least once. Purses and the field's scores go by it. userID is not read.
s32 GameModeDriverPGATour_GetCurrentBracket(PlayerNumber_t userID) {
    s32 bracket = GameModeDriverPGATour_GetNEventsWon() * PGA_NUM_BRACKETS / PGA_NUM_TOURNAMENTS;
    return bracket > PGA_NUM_BRACKETS - 1 ? PGA_NUM_BRACKETS - 1 : bracket;
}

// Plays the rest of the current tournament for the field and settles its winner, when the player has missed
// the cut or skips ahead on the calendar. With simUser the player's rounds would be simulated too; both
// callers pass 0.
static void GameModeDriverPGATour_SimCurrentTournament(PlayerNumber_t userID, u8 simUser) {
    s32 nRounds = GameModeDriverPGATour_GetRounds(gpSaveData[userID].tour.nEvent);
    GM_PgaTour_EventSlot_t* pEventInfo =
        GameModeDriverPGATour_GetEventInfo(gpSaveData[userID].tour.nEvent);
    s32 simRoundFlags;
    s32 tour_num;
    while (gpSaveData[userID].tour.nRound < nRounds) {
        if (pEventInfo->tournament) {
            GM_SetCurrentCourse(gPgaData.tournaments[pEventInfo->tournament - 1]
                                    .round[gpSaveData[userID].tour.nRound].nCourse);
            simRoundFlags = 0;
            tour_num = gPgaData.calendar[gpSaveData[userID].tour.nEvent].tournament - 1;
            if (simUser) {
                simRoundFlags = PGATOURSIM_SIMROUND_USER_ENTERED | PGATOURSIM_SIMROUND_SIM_USER;
            }
            GM_PgaTourSim_SimRound(userID,
                        &gpSaveData[userID].tour.aEvents[gpSaveData[userID].tour.nEvent],
                        gpSaveData[userID].tour.nRound,
                        gPgaData.tournaments[tour_num]
                            .aFieldLowScore[GameModeDriverPGATour_GetCurrentBracket(userID)],
                        simRoundFlags);
        }
        gpSaveData[userID].tour.nRound++;
    }
    GM_PgaTourSim_InitPlayoff(userID);
    GM_PgaTourSim_SimTournamentWinner(userID);
}

// A hole starts: the field moves on round the course.
static void GameModeDriverPGATour_PostHoleLoadInit(void) {
    GM_PgaTourSim_AdvanceField(0);
}

// The player has finished a hole: counts it in the round's statistics and moves the player on to the next on
// the leaderboard. A playoff hole does neither. An eagle counts as a birdie too, and a hole with more than
// HOLE_PUTTS_NOT_COUNTED putts as one with none: the stroke limit leaves HOLE_NOT_FINISHED there.
// The last hole also settles the run of rounds not over par (tour.nParRoundStreak). Only the strokes of the
// first 17 holes are compared with the par of all 18, as the player has not moved on from the 18th yet.
static void GameModeDriverPGATour_EndHole(void) {
    PlayerNumber_t userID;
    GM_Pga_StatCounts* pStatCounts;
    Player* pPlayer;
    int hole;
    int par;
    int strokes;
    int putts;
    u8 gotBirdie;
    int prevHole;
    s32 roundScore;
    if (gpGame->bInPlayoff) {
        return;
    }
    pStatCounts = &gPgaRoundStats;
    userID = PLR_1_e;
    pPlayer = &gPlayers[0];
    hole = GM_GetCurrentHoleIndex();
    par = GM_GetCurrentHolePar();
    strokes = gPlayers[0].strokes[hole];
    putts = gPlayers[0].putts[hole];
    gotBirdie = strokes < par;
    if (putts > HOLE_PUTTS_NOT_COUNTED) {
        putts = 0;
    }
    pStatCounts->nHoles++;
    pStatCounts->nStrokes += (u16)strokes;
    if (pPlayer->hitSandThisHole) {
        pStatCounts->nBunkers++;
        if (strokes <= par) {
            pStatCounts->nBunkerSaves++;
        }
    }
    if (par >= 4) {
        pStatCounts->nFairwaysPossible++;
        if (pPlayer->fairways[hole]) {
            pStatCounts->nFairwaysHit++;
        }
    }
    if (pPlayer->gir[hole]) {
        pStatCounts->nGreensHit++;
        pStatCounts->nGIRPutts += (u16)putts;
        if (gotBirdie) {
            pStatCounts->nGIRBirdies++;
        }
    } else if (strokes <= par) {
        pStatCounts->nNonGIRPars++;
    }
    pStatCounts->nPutts += (u16)putts;
    if (gotBirdie) {
        if (strokes < par - 1) {
            pStatCounts->nEagles++;
        }
        pStatCounts->nBirdies++;
    } else if (strokes > par) {
        pStatCounts->nBogeysOrWorse++;
    }
    switch (par) {
    case 3:
        pStatCounts->nPar3Holes++;
        pStatCounts->nPar3Strokes += (u16)strokes;
        if (gotBirdie) {
            pStatCounts->nPar3Birdies++;
        }
        break;
    case 4:
        pStatCounts->nPar4Holes++;
        pStatCounts->nPar4Strokes += (u16)strokes;
        if (gotBirdie) {
            pStatCounts->nPar4Birdies++;
        }
        break;
    case 5:
        pStatCounts->nPar5Holes++;
        pStatCounts->nPar5Strokes += (u16)strokes;
        if (gotBirdie) {
            pStatCounts->nPar5Birdies++;
        }
        break;
    }
    if (hole >= 1 && gotBirdie) {
        prevHole = hole - 1;
        if (pPlayer->strokes[prevHole] > GM_GetHoleIndexPar(prevHole)) {
            pStatCounts->nBirdiesAfterBogey++;
        }
    }
    if (GM_GetHoleIndexCountsForDrivingStat(hole)) {
        pStatCounts->nDrives++;
        pStatCounts->totalDriveDistance += pPlayer->driveDist;
    }
    pStatCounts->longestDrive = pStatCounts->longestDrive <= (u16)pPlayer->longestdrive
                  ? (u16)pPlayer->longestdrive : pStatCounts->longestDrive;
    pStatCounts->longestPutt = pStatCounts->longestPutt <= (u16)pPlayer->longestputt
                  ? (u16)pPlayer->longestputt : pStatCounts->longestPutt;
    if (hole == 17) {
        roundScore = GM_PgaTourSim_GetRoundScoreFromEntrantID(0, PGA_USER_ENTRANT,
                                                              gpSaveData[userID].tour.nRound);
        if (roundScore <= GM_GetCurrentCourseTotalPar(gSession.nTeeSet[0])) {
            gpSaveData[userID].tour.nParRoundStreak++;
        } else {
            gpSaveData[userID].tour.nParRoundStreak = 0;
        }
    }
    GM_PgaTourSim_AdvancePlayer(0, hole + 1);
}

// Whether the round is over, after each hole. The last round goes on with playoff holes for as long as the
// player is tied for the lead.
static u8 GameModeDriverPGATour_GameFinished(u8 bPredict) {
    s32 i;
    if (gpGame->bInPlayoff) {
        GM_PgaTourSim_UpdatePlayoffs(0, GM_GetCurrentHoleIndex());
        return GameModeDriverPGATour_GoToPlayoff(bPredict) == 0;
    }
    for (i = GM_GetCurrentHoleIndex() + 1; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            return 0;
        }
    }
    if (gpGame->nCurrentRound + 1 >= gpGame->nNumRoundsToPlay) {
        GM_PgaTourSim_InitPlayoff(0);
        return GameModeDriverPGATour_GoToPlayoff(bPredict) == 0;
    }
    return 1;
}

// Starts the next playoff hole if the player is still tied with someone for the lead; 0 if not. The holes
// are the 18th, then the 16th, 17th and 18th over and over; the scorecard is cleared for each. bPredict is
// not read.
static u8 GameModeDriverPGATour_GoToPlayoff(u8 bPredict) {
    u8 playoff = 0;
    s32 i;
    int j;
    if (GM_PgaTourSim_GetNumPlayoffEntrants(0) > 1 && GM_PgaTourSim_EntrantIsInPlayoff(0, PGA_USER_ENTRANT)) {
        playoff = 1;
    }
    if (playoff) {
        gpGame->bPlayoffFullRound = 1;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            for (j = 0; j < 18; j++) {
                PLAYER(i)->strokes[j] = 0;
                PLAYER(i)->modepoints[j] = 0;
            }
        }
        gPgaPlayoffHole++;
        if (gPgaPlayoffHole > 17) {
            gPgaPlayoffHole = 15;
        }
        GM_SelectHoleSet(GM_HOLES_NONE);
        GM_SelectSingleHole(gPgaPlayoffHole);
        gpGame->bInPlayoff = 1;
        GUI_GolfersTiedUIMessage();
    }
    return playoff;
}

// How many tournaments the tour has. A season does not have to hold them all.
s32 GM_PgaTourMode_GetNEvents(void) {
    return PGA_NUM_TOURNAMENTS;
}

// Finds the tournament held on a date, in any season of the career, and which of its rounds that day is
// (one a day, from 0). With none, *pEventID is -1 and *pRound 0.
u8 GameModeDriverPGATour_GetEventByDate(CalendarDate date, s32* pEventID, s32* pRound) {
    s32 month;
    s32 day;
    s32 i;
    s32 dayDelta;
    s32 year;
    s32 yearIndex;
    u8 found;
    CalDate_GetMDY(&date, &month, &day, &year);
    found = 0;
    yearIndex = year - PGA_FIRST_YEAR;
    if (yearIndex >= 0 && yearIndex < PGA_NUM_SEASONS) {
        for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
            dayDelta = date - gPgaData.calendar[i].startDate[yearIndex];
            if (dayDelta >= 0 && dayDelta < GameModeDriverPGATour_GetRounds(i)) {
                *pEventID = i;
                found = 1;
                *pRound = dayDelta;
                break;
            }
        }
    }
    if (!found) {
        *pEventID = -1;
        *pRound = 0;
    }
    return found;
}

// The career's current tournament, -1 once the season is over, and its next round to play (from 0).
s32 GameModeDriverPGATour_GetSelectedEvent(s32* pRound) {
    PlayerNumber_t userID = PLR_1_e;
    *pRound = gpSaveData[userID].tour.nRound;
    return gpSaveData[userID].tour.nEvent;
}

// The tournament after the current one this season, or -1 if the current one is the last.
s32 GameModeDriverPGATour_GetNextEvent(void) {
    PlayerNumber_t userID = PLR_1_e;
    return GameModeDriverPGATour_GetEventOnOrAfter(gpSaveData[userID].tour.nEvent + 1);
}

// The last tournament held this season. The search starts at tournament 1, so 0 is also the answer when
// it finds none.
s32 GameModeDriverPGATour_GetFinalEventOfSeason(void) {
    s32 eventID = 0;
    s32 nextEventID = GameModeDriverPGATour_GetEventOnOrAfter(1);
    while (nextEventID != -1) {
        eventID = nextEventID;
        nextEventID = GameModeDriverPGATour_GetEventOnOrAfter(nextEventID + 1);
    }
    return eventID;
}

// The player has picked a tournament to play on the calendar. When it is a later one, those before it are
// played out by the field alone, and one the player has already played a round of goes down as a missed cut.
void GameModeDriverPGATour_SkipToEvent(s32 eventID) {
    PlayerNumber_t userID = PLR_1_e;
    if (eventID != gpSaveData[userID].tour.nEvent && gpSaveData[userID].tour.nRound > 0) {
        GM_PgaTourSim_CutEntrant(0, PGA_USER_ENTRANT);
    }
    while (gpSaveData[userID].tour.nEvent < eventID) {
        GameModeDriverPGATour_SimCurrentTournament(0, 0);
        GameModeDriverPGATour_AdvanceEvent(0);
    }
}

// A tournament's data; NULL for -1 or past the last one.
GM_PgaTour_EventSlot_t* GameModeDriverPGATour_GetEventInfo(s32 eventID) {
    if (eventID != -1 && eventID < PGA_NUM_TOURNAMENTS) {
        return &gPgaData.calendar[eventID];
    }
    return NULL;
}

// A tournament's number of rounds; one without a format has one.
s32 GameModeDriverPGATour_GetRounds(s32 eventID) {
    if (gPgaData.calendar[eventID].tournament) {
        return gPgaData.tournaments[gPgaData.calendar[eventID].tournament - 1].nRounds;
    }
    return 1;
}

// Starts the next season at its first tournament, with every golfer's season statistics cleared. Returns 0
// when the career's last season is over, but its caller does not look.
s32 GameModeDriverPGATour_AdvanceSeason(void) {
    PlayerNumber_t userID = PLR_1_e;
    gpSaveData[userID].tour.nSeason++;
    if (gpSaveData[userID].tour.nSeason >= PGA_NUM_SEASONS) {
        gpSaveData[userID].tour.nSeason = PGA_NUM_SEASONS;
        gpSaveData[userID].tour.nEvent = 0;
        return 0;
    }
    gpSaveData[userID].tour.nEvent = GameModeDriverPGATour_GetEventOnOrAfter(0);
    GM_PgaTourSim_ClearSeason(&gpSaveData[userID].tour);
    return 1;
}

// The career's season, from 0.
static s32 GameModeDriverPGATour_GetCurrentSeason(void) {
    PlayerNumber_t userID = PLR_1_e;
    return gpSaveData[userID].tour.nSeason;
}

s32 GameModeDriverPGATour_GetCurrentSeasonYear(void) {
    return GameModeDriverPGATour_GetCurrentSeason() + PGA_FIRST_YEAR;
}

// The first tournament from eventID on that is held this season, or -1 if none is left.
static s32 GameModeDriverPGATour_GetEventOnOrAfter(s32 eventID) {
    PlayerNumber_t userID = PLR_1_e;
    s32 result;
    u8 done = 0;
    while (!done) {
        GM_PgaTour_EventSlot_t* pEventInfo = GameModeDriverPGATour_GetEventInfo(eventID);
        if (pEventInfo != NULL) {
            if (pEventInfo->startDate[gpSaveData[userID].tour.nSeason] != 0) {
                result = eventID;
                done = 1;
            }
        } else {
            result = -1;
            done = 1;
        }
        eventID++;
    }
    return result;
}

// The tournament held on a date, or NULL. The calendar asks it whether a day has an event.
GM_PgaTour_EventSlot_t* GM_PgaTourMode_GetEventInfoByDate(CalendarDate date) {
    s32 eventID;
    s32 eventDayNum;
    if (GameModeDriverPGATour_GetEventByDate(date, &eventID, &eventDayNum)) {
        return GameModeDriverPGATour_GetEventInfo(eventID);
    }
    return NULL;
}

// A tournament's whole purse in a prize bracket, in dollars.
s32 GameModeDriverPGATour_GetPurseForBracket(s32 eventID, s32 bracket) {
    GM_PgaTour_EventSlot_t* pEventInfo = GameModeDriverPGATour_GetEventInfo(eventID);
    return pEventInfo->winningsBracket[bracket].purseWinnings * 1000;
}

// The winner's share of it, in dollars.
s32 GameModeDriverPGATour_GetFirstPrizeForBracket(s32 eventID, s32 bracket) {
    GM_PgaTour_EventSlot_t* pEventInfo = GameModeDriverPGATour_GetEventInfo(eventID);
    return pEventInfo->winningsBracket[bracket].firstWinnings * 1000;
}

// A tournament's first day this season, 0 if it is not held; CALENDARDATE_INVALID without a tournament.
CalendarDate GameModeDriverPGATour_GetStartDate(s32 eventID) {
    GM_PgaTour_EventSlot_t* eventInfo = GameModeDriverPGATour_GetEventInfo(eventID);
    if (eventInfo == NULL) {
        return CALENDARDATE_INVALID;
    }
    return eventInfo->startDate[GameModeDriverPGATour_GetCurrentSeason()];
}

// Its last day, for a tournament held this season; CALENDARDATE_INVALID without a tournament.
CalendarDate GameModeDriverPGATour_GetEndDate(s32 eventID) {
    CalendarDate date;
    GM_PgaTour_EventSlot_t* eventInfo = GameModeDriverPGATour_GetEventInfo(eventID);
    if (eventInfo == NULL) {
        return CALENDARDATE_INVALID;
    }
    date = eventInfo->startDate[GameModeDriverPGATour_GetCurrentSeason()];
    CalDate_AddDays(&date, GameModeDriverPGATour_GetRounds(eventID) - 1);
    return date;
}

char* GameModeDriverPGATour_GetName(s32 eventID) {
    return gPgaData.pStrTable + gPgaData.calendar[eventID].nameIdx;
}

// The career's current tournament, -1 once the season is over.
s32 GameModeDriverPGATour_GetCurrentEventID(void) {
    PlayerNumber_t userID = PLR_1_e;
    return gpSaveData[userID].tour.nEvent;
}

// A tournament's icon, for the calendar and the trophy room.
s32 GameModeDriverPGATour_GetTextureID(s32 eventID) {
    return GameModeDriverPGATour_GetEventInfo(eventID)->textureID;
}

// A tournament's champion when a career starts.
char* GameModeDriverPGATour_GetInitialChampName(s32 eventID) {
    return gPgaData.calendar[eventID].champName;
}

// That champion's winning score.
s32 GameModeDriverPGATour_GetInitialChampScore(s32 eventID) {
    return gPgaData.calendar[eventID].champScore;
}

// Fills in the course of each round of a tournament and returns how many rounds it has. The format's
// address is never NULL, so it always does.
s32 GameModeDriverPGATour_GetCourses(GM_PgaTour_EventSlot_t* eventInfo, s32* courses) {
    Tournament_events_t* event = &gPgaData.tournaments[eventInfo->tournament - 1];
    s32 nRounds;
    s32 i;
    Tournament_round_t* pRound;
    if (event != NULL) {
        nRounds = event->nRounds;
        pRound = event->round;
        for (i = 0; i < nRounds; i++) {
            courses[i] = pRound[i].nCourse;
        }
        return nRounds;
    }
    return 0;
}

// A tournament's purse as text, without the "$": for one before the current tournament, in the prize
// bracket the player had when it was held; otherwise in the player's bracket now. Once the season is over no
// tournament is before the current one (-1), so they all show the bracket now.
void GameModeDriverPGATour_GetPurseString(s32 eventID, char* purse) {
    PlayerNumber_t userID = PLR_1_e;
    PGATourSeason_EventData* pEvent = &gpSaveData[userID].tour.aEvents[eventID];
    s32 bracket;
    if (eventID < GameModeDriverPGATour_GetCurrentEventID()) {
        bracket = pEvent->nUserBracket;
    } else {
        bracket = GameModeDriverPGATour_GetCurrentBracket(userID);
    }
    UI_GetMoneyString(GameModeDriverPGATour_GetPurseForBracket(eventID, bracket), purse);
}

// The leader's name in the tournament under way, or how many golfers are tied for the lead.
void GameModeDriverPGATour_GetCurrentEventLeader(char* leaderName) {
    s32 nFirstPlace = GM_PgaTourSim_GetNumFirstPlaceEntrants(0);
    if (nFirstPlace > 1) {
        sprintf(leaderName, "Tied (%d players)", nFirstPlace);
    } else {
        s32 entrantID = GM_PgaTourSim_GetEntrantIDFromScoreRow(0, 0);
        s32 golferID = GM_PgaTourSim_GetGolferIDFromEntrantID(0, entrantID);
        strcpy(leaderName, GM_PgaTourSim_GetNameFromGolferID(0, golferID));
    }
}

// The leader's score to par over the finished holes.
int GameModeDriverPGATour_GetCurrentLeaderScore(void) {
    s32 entrantID = GM_PgaTourSim_GetEntrantIDFromScoreRow(0, 0);
    return GM_PgaTourSim_GetRelativeScoreFromEntrantID(0, entrantID,
                                                       GM_PgaTourSim_IsEntrantUser(0, entrantID) == 0);
}

// A tournament's first prize as text, without the "$", in the same bracket as its purse
// (GameModeDriverPGATour_GetPurseString).
void GameModeDriverPGATour_GetWinnerEarningsString(s32 eventID, char* earnings) {
    PlayerNumber_t userID = PLR_1_e;
    PGATourSeason_EventData* pEvent = &gpSaveData[userID].tour.aEvents[eventID];
    s32 bracket;
    if (eventID < GameModeDriverPGATour_GetCurrentEventID()) {
        bracket = pEvent->nUserBracket;
    } else {
        bracket = GameModeDriverPGATour_GetCurrentBracket(userID);
    }
    UI_GetMoneyString(GameModeDriverPGATour_GetFirstPrizeForBracket(eventID, bracket), earnings);
}

// The player's score to par over the finished holes of the tournament under way. eventID is not read.
int GameModeDriverPGATour_GetUserScore(s32 eventID) {
    return GM_PgaTourSim_GetRelativeScoreFromEntrantID(
        0, PGA_USER_ENTRANT, GM_PgaTourSim_IsEntrantUser(0, PGA_USER_ENTRANT) == 0);
}

// How the player did in a tournament the last time it was held, as text.
void GameModeDriverPGATour_GetUserFinishString(s32 eventID, char* finish) {
    switch (gpSaveData->tour.aEvents[eventID].nUserRankType) {
    case GM_PGA_RANKTYPE_DID_NOT_PLAY:
        strcpy(finish, "Did Not Play");
        return;
    case GM_PGA_RANKTYPE_CUT:
        strcpy(finish, "Cut");
        return;
    case GM_PGA_RANKTYPE_PLACED:
        sprintf(finish, "%d", gpSaveData->tour.aEvents[eventID].nUserRank);
        return;
    }
}

// The name of a tournament's latest champion: the one a career starts with until it has been held.
void GameModeDriverPGATour_GetChamp(s32 eventID, char* champ) {
    strcpy(champ, gpSaveData->tour.aEvents[eventID].szChampName);
}

// That champion's winning score, to par if it was won during the career.
s32 GameModeDriverPGATour_GetChampScore(s32 eventID) {
    return gpSaveData->tour.aEvents[eventID].nChampScore;
}

// How many different tournaments the player has won over the career.
static s32 GameModeDriverPGATour_GetNEventsWon(void) {
    s32 numWon = 0;
    s32 i;
    for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
        if (gpSaveData->aTourWins[i].award.bWon == 1) {
            numWon++;
        }
    }
    return numWon;
}

// The game progress a sponsorship slot is offered from.
s32 GameModeDriverPGATour_GetSponsorshipGameCompletion(s32 iSlot) {
    return gPgaData.sponsorships[iSlot].gameCompletion;
}

// The cash paid when a sponsorship slot is signed.
s32 GameModeDriverPGATour_GetSponsorshipStartCashBonus(s32 iSlot) {
    return gPgaData.sponsorships[iSlot].startCashBonus;
}

// The cash bonus for each of the slot's sponsor's items the player wears.
s32 GameModeDriverPGATour_GetSponsorshipCashBonusPerRound(s32 iSlot) {
    return gPgaData.sponsorships[iSlot].cashBonusPerRound;
}

// The tour's message after a hole; returns whether there is one. After the second round it says whether the
// player made the cut. Only a tournament of four rounds makes one: in a shorter one it always says yes. With
// a playoff hole to come it gives the score to beat there.
s32 GameModeDriverPGATour_DisplayEndOfHoleMessage(char* message) {
    PlayerNumber_t userID = PLR_1_e;
    if (gpSaveData[userID].tour.nRound == 1
        && GM_PgaTourSim_GetCurrentHoleFromEntrantID(0, PGA_USER_ENTRANT) == 18) {
        if (GM_PgaTourSim_GetWasCutFromEntrantID(0, PGA_USER_ENTRANT)) {
            strcpy(message, "TOURNAMENT CUT\n\nYou did not place in the top 70 after two\n"
                            "rounds. You have been cut from the tournament.");
            return 1;
        }
        strcpy(message, "TOURNAMENT CUT\n\nCongratulations! You placed in the top 70\n"
                        "after two rounds. You made the cut!");
        return 1;
    }
    if (gpGame->bInPlayoff && GM_PgaTourSim_EntrantIsInPlayoff(0, PGA_USER_ENTRANT)
        && GM_PgaTourSim_GetNumPlayoffEntrants(0) > 1) {
        sprintf(message, "TOURNAMENT PLAYOFF\n\nYou're tied for first place. You must beat\n"
                         "your opponent's score of %d on the playoff\nhole to win.",
                GM_PgaTourSim_GetBestOpponentPlayoffHoleScore(0, gPgaPlayoffHole));
        return 1;
    }
    return 0;
}

// A profile's current tournament, -1 once its season is over.
s32 GameModeDriverPGATour_GetUsersCurrentEventID(PlayerNumber_t userID) {
    return gpSaveData[userID].tour.nEvent;
}
