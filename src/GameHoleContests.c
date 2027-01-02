// GameHoleContests.c: the prizes on single holes of a round: the longest drive, closest to the pin and, now
// and then, $100,000 for a hole in one. For the first two each player's tee shot is ranked into a table the
// UI shows.

#include "golfer.h"
#include "game.h"
#include "game/save.h"
#include "frontend/fe.h"

#define HOLECONTEST_PRIZE             2500      // for the longest drive or closest to the pin
#define HOLECONTEST_HOLE_IN_ONE_PRIZE 100000
#define HOLECONTEST_NO_RESULT         (-1)      // no tee shot that counts yet

// The holes the contests are on (0..17), -1 for a contest the round doesn't have.
s32  gHoleContestLongestDriveHole = -1;
s32  gHoleContestClosestToPinHole = -1;
s32  gHoleContestHoleInOneHole = -1;

// Per player: the drive's length in yards, or the distance from the pin in feet.
f32  gHoleContestPlayerResult[NUM_PLAYER_SLOTS];

// The result table, by place. A place past the last player has no name and distance 0.
s32  gHoleContestPlaceDistance[NUM_PLAYER_SLOTS];
char gHoleContestPlaceName[NUM_PLAYER_SLOTS][14];

s32  gbHoleContestEverWon;              // like gbHoleContestWon, but never cleared
PlayerNumber_t gHoleContestWinner;      // first place so far, or PLAYER_NONE
u8   gbHoleContestDecided;              // everyone has teed off on this hole's contest
u8   gbHoleContestWon;                  // since the contests were drawn: a contest had a first place, or
                                        // the hole in one was made

static u8   HoleContest_RoundHasContests(void);
static void HoleContest_DrawHoles(void);
static void HoleContest_RankResults(void);

static void HoleContest_InitForRound(void) {
    gHoleContestLongestDriveHole = -1;
    gHoleContestClosestToPinHole = -1;
    gHoleContestHoleInOneHole = -1;
    gbHoleContestWon = 0;
    gbHoleContestDecided = 0;
    if (HoleContest_RoundHasContests()) {
        HoleContest_DrawHoles();
    }
}

// Contests are for two or more players in a full round of stroke play, match play or skins, with no
// mulligans allowed.
static u8 HoleContest_RoundHasContests(void) {
    if (gpGame->nMulligans != GM_MULLIGANS_NONE) return 0;
    if (gSession.nNumPlayers == 1) return 0;
    if (!GM_FullRoundOfGolf()) return 0;
    if (gSession.bDemo) return 0;
    if (PlayNow_IsChallengeRunning()) return 0;
    if (PlayNow_GetCalendarFlag()) return 0;
    if (GM_GetModeType() == GM_Stroke_mode || GM_GetModeType() == GM_Match_mode
        || GM_GetModeType() == GM_Skins_mode) {
        return 1;
    }
    return 0;
}

// Draws the holes at random: a par 4 or 5 that suits the longest drive, a par 3 for closest to the pin and,
// in one round out of five, another par 3 for the hole in one.
static void HoleContest_DrawHoles(void) {
    u8 bFound;
    int i;

    bFound = 0;
    for (i = 0; i < 18; i++) {
        if (GM_GetHoleIndexPar(i) > 3 && GM_GetHoleIndexDrivingSideGame(i)) {
            bFound = 1;
        }
    }
    if (bFound) {
        gHoleContestLongestDriveHole = Misc_RandFunc(RANDOM_GAME) % 18;
        while (GM_GetHoleIndexPar(gHoleContestLongestDriveHole) == 3
               || !GM_GetHoleIndexDrivingSideGame(gHoleContestLongestDriveHole)) {
            gHoleContestLongestDriveHole = Misc_RandFunc(RANDOM_GAME) % 18;
        }
    } else {
        gHoleContestLongestDriveHole = -1;
    }

    bFound = 0;
    for (i = 0; i < 18; i++) {
        if (GM_GetHoleIndexPar(i) == 3) {
            bFound = 1;
        }
    }
    if (bFound) {
        gHoleContestClosestToPinHole = Misc_RandFunc(RANDOM_GAME) % 18;
        while (GM_GetHoleIndexPar(gHoleContestClosestToPinHole) > 3) {
            gHoleContestClosestToPinHole = Misc_RandFunc(RANDOM_GAME) % 18;
        }
    } else {
        gHoleContestClosestToPinHole = -1;
    }

    if ((int)(Misc_RandFunc(RANDOM_GAME) % 100) < 20) {
        bFound = 0;
        for (i = 0; i < 18; i++) {
            if (GM_GetHoleIndexPar(i) == 3 && i != gHoleContestClosestToPinHole) {
                bFound = 1;
            }
        }
        if (bFound) {
            gHoleContestHoleInOneHole = Misc_RandFunc(RANDOM_GAME) % 18;
            while (GM_GetHoleIndexPar(gHoleContestHoleInOneHole) > 3
                   || gHoleContestHoleInOneHole == gHoleContestClosestToPinHole) {
                gHoleContestHoleInOneHole = Misc_RandFunc(RANDOM_GAME) % 18;
            }
        } else {
            gHoleContestHoleInOneHole = -1;
        }
    }
}

// With the calendar screen's Play Now flag on, the 18th always is, except in a playoff.
u8 HoleContest_IsLongestDriveHole(void) {
    if (PlayNow_GetCalendarFlag() && GM_GetCurrentHoleIndex() == 17 && !gpGame->bInPlayoff) {
        return 1;
    }
    return gHoleContestLongestDriveHole == GM_GetCurrentHoleIndex();
}

// With the calendar screen's Play Now flag on, the 17th always is, except in a playoff.
u8 HoleContest_IsClosestToPinHole(void) {
    if (PlayNow_GetCalendarFlag() && GM_GetCurrentHoleIndex() == 16 && !gpGame->bInPlayoff) {
        return 1;
    }
    return gHoleContestClosestToPinHole == GM_GetCurrentHoleIndex();
}

u8 HoleContest_IsHoleInOneHole(void) {
    return GM_GetCurrentHoleIndex() == gHoleContestHoleInOneHole;
}

u8 HoleContest_IsCurrentPlayerOnTee(void) {
    return gPlayers[gCurrentPlayer].strokes[GM_GetCurrentHoleIndex()] == 0;
}

// Whether every player has teed off on a longest drive or closest to the pin hole that is not decided yet.
u8 HoleContest_IsReadyToDecide(void) {
    int i;
    u8 bDone;

    if (!HoleContest_IsLongestDriveHole() && !HoleContest_IsClosestToPinHole()) return 0;
    if (gbHoleContestDecided) return 0;
    bDone = 1;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] == 0) {
            bDone = 0;
        }
    }
    return bDone;
}

static f32 HoleContest_OrderConstants(f32 x) {   // fake match: never called, pools 1.0f before -1.0f
    return x + 1.0f;
}

// Each hole starts with no results; the round's first hole also draws the contests.
void HoleContest_InitForHole(void) {
    PlayerNumber_t i;
    int j;

    for (i = 0; i < gNumPlayersSetUp; i++) {
        gHoleContestPlayerResult[i] = HOLECONTEST_NO_RESULT;
    }
    for (j = 0; j < NUM_PLAYER_SLOTS; j++) {
        strcpy(gHoleContestPlaceName[j], "");
        gHoleContestPlaceDistance[j] = 0;
    }
    gbHoleContestDecided = 0;
    gHoleContestWinner = PLAYER_NONE;
    if (GM_OnFirstSelectedHole()) {
        HoleContest_InitForRound();
    }
}

// Enters a tee shot in the hole's contest. A drive counts when it ends on the fairway, on the green or in
// the hole; closest to the pin needs the green or the hole. The hole in one pays at once.
void HoleContest_PlayerTookShot(int nPlayer) {
    CourseMoneyTracking money;
    s32 nProfile;

    if (HoleContest_IsLongestDriveHole()) {
        if (gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] == 1 &&
            GameAnalysis_GetFairwayDrive(nPlayer) && !gPlayers[nPlayer].usedMulliganThisHole) {
            gHoleContestPlayerResult[nPlayer] = GameAnalysis_GetCurrentBallFlightDistance(nPlayer);
        }
        HoleContest_RankResults();
    }
    if (HoleContest_IsClosestToPinHole()) {
        if (gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] == 1 &&
            gPlayers[nPlayer].ball.nLie == LIE_GREEN_e && !gPlayers[nPlayer].usedMulliganThisHole) {
            gHoleContestPlayerResult[nPlayer] = 3.0f * GameAnalysis_GetCurrentDistanceToPin(nPlayer);
        }
        if (gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] == 1 &&
            gPlayers[nPlayer].ball.nLie == LIE_INCUP_e && !gPlayers[nPlayer].usedMulliganThisHole) {
            gHoleContestPlayerResult[nPlayer] = 0.0f;
        }
        HoleContest_RankResults();
    }
    if (HoleContest_IsHoleInOneHole()) {
        if (gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] == 1 && GM_CheckForBallInHole(nPlayer) &&
            !gPlayers[nPlayer].usedMulliganThisHole) {
            gbHoleContestWon = 1;
            gbHoleContestEverWon = 1;
            Mem_set(&money, 0, sizeof(money));
            money.totalMoneyThisCourse = HOLECONTEST_HOLE_IN_ONE_PRIZE;
            money.totalBonusMoneyThisCourse = HOLECONTEST_HOLE_IN_ONE_PRIZE;
            money.sideGamesMoneyThisCourse = HOLECONTEST_HOLE_IN_ONE_PRIZE;
            GM_Earnings_AwardMoney(nPlayer, HOLECONTEST_HOLE_IN_ONE_PRIZE, &money);
            nProfile = gPlayers[nPlayer].PlayerID;
            if (gpSaveData[nProfile].bActive) {
                GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_HOLE_IN_ONE,
                                        HOLECONTEST_HOLE_IN_ONE_PRIZE, nProfile);
            }
        }
    }
}

// Fills the result table, best first, with the players who have no result after the rest. A CPU golfer goes
// by nickname, or by last name when it has none; a human by profile name, or "User n" with no profile
// loaded.
static void HoleContest_RankResults(void) {
    s32 nPlayerPlace[NUM_PLAYER_SLOTS];     // -1 until the player is in the table
    char szName[32];
    int nPlace;
    PlayerNumber_t nBest;
    f32 fBest;
    PlayerNumber_t i;
    int j;
    s32 nProfile;

    if (HoleContest_IsHoleInOneHole()) return;
    gHoleContestWinner = PLAYER_NONE;
    nPlace = 0;
    for (j = 0; j < NUM_PLAYER_SLOTS; j++) {
        nPlayerPlace[j] = -1;
    }
    for (j = 0; j < NUM_PLAYER_SLOTS; j++) {
        strcpy(gHoleContestPlaceName[j], "");
        gHoleContestPlaceDistance[j] = 0;
    }
    if (HoleContest_IsLongestDriveHole()) {
        for (j = 0; j < gNumPlayersSetUp; j++) {
            fBest = 0.0f;
            nBest = PLAYER_NONE;
            for (i = 0; i < gNumPlayersSetUp; i++) {
                if (nPlayerPlace[i] == -1 && gHoleContestPlayerResult[i] != HOLECONTEST_NO_RESULT
                    && gHoleContestPlayerResult[i] > fBest) {
                    nBest = i;
                    fBest = gHoleContestPlayerResult[i];
                }
            }
            if (nBest != PLAYER_NONE) {
                if (PLR_IsAIPlayer(nBest)) {
                    if (strcmp(gPlayers[nBest].data.nname, "NA") != 0) {
                        strcpy(gHoleContestPlaceName[nPlace], gPlayers[nBest].data.nname);
                    } else {
                        strcpy(gHoleContestPlaceName[nPlace], gPlayers[nBest].data.lname);
                    }
                } else {
                    nProfile = gPlayers[nBest].PlayerID;
                    if (gFEState.aLoaded[nProfile] == 0) {
                        sprintf(szName, "User %d", nBest + 1);
                        strcpy(gHoleContestPlaceName[nPlace], szName);
                    } else {
                        strcpy(gHoleContestPlaceName[nPlace], gpSaveData[nProfile].szName);
                    }
                }
                nPlayerPlace[nBest] = nPlace;
                gHoleContestPlaceDistance[nPlace] = fBest;
                if (nPlace == 0) {
                    gHoleContestWinner = nBest;
                }
                nPlace++;
            }
        }
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (gHoleContestPlayerResult[i] == HOLECONTEST_NO_RESULT) {
                if (PLR_IsAIPlayer(i)) {
                    if (strcmp(gPlayers[i].data.nname, "NA") != 0) {
                        strcpy(gHoleContestPlaceName[nPlace], gPlayers[i].data.nname);
                    } else {
                        strcpy(gHoleContestPlaceName[nPlace], gPlayers[i].data.lname);
                    }
                } else {
                    nProfile = gPlayers[i].PlayerID;
                    if (gFEState.aLoaded[nProfile] == 0) {
                        sprintf(szName, "User %d", i + 1);
                        strcpy(gHoleContestPlaceName[nPlace], szName);
                    } else {
                        strcpy(gHoleContestPlaceName[nPlace], gpSaveData[nProfile].szName);
                    }
                }
                gHoleContestPlaceDistance[nPlace] = HOLECONTEST_NO_RESULT;
                nPlayerPlace[i] = nPlace;
                nPlace++;
            }
        }
    }
    if (HoleContest_IsClosestToPinHole()) {
        for (j = 0; j < gNumPlayersSetUp; j++) {
            fBest = 9999.0f;
            nBest = PLAYER_NONE;
            for (i = 0; i < gNumPlayersSetUp; i++) {
                if (nPlayerPlace[i] == -1 && gHoleContestPlayerResult[i] != HOLECONTEST_NO_RESULT
                    && gHoleContestPlayerResult[i] < fBest) {
                    nBest = i;
                    fBest = gHoleContestPlayerResult[i];
                }
            }
            if (nBest != PLAYER_NONE) {
                if (PLR_IsAIPlayer(nBest)) {
                    if (strcmp(gPlayers[nBest].data.nname, "NA") != 0) {
                        strcpy(gHoleContestPlaceName[nPlace], gPlayers[nBest].data.nname);
                    } else {
                        strcpy(gHoleContestPlaceName[nPlace], gPlayers[nBest].data.lname);
                    }
                } else {
                    nProfile = gPlayers[nBest].PlayerID;
                    if (gFEState.aLoaded[nProfile] == 0) {
                        sprintf(szName, "User %d", nBest + 1);
                        strcpy(gHoleContestPlaceName[nPlace], szName);
                    } else {
                        strcpy(gHoleContestPlaceName[nPlace], gpSaveData[nProfile].szName);
                    }
                }
                nPlayerPlace[nBest] = nPlace;
                gHoleContestPlaceDistance[nPlace] = fBest;
                if (nPlace == 0) {
                    gHoleContestWinner = nBest;
                }
                nPlace++;
            }
        }
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (gHoleContestPlayerResult[i] == HOLECONTEST_NO_RESULT) {
                if (PLR_IsAIPlayer(i)) {
                    if (strcmp(gPlayers[i].data.nname, "NA") != 0) {
                        strcpy(gHoleContestPlaceName[nPlace], gPlayers[i].data.nname);
                    } else {
                        strcpy(gHoleContestPlaceName[nPlace], gPlayers[i].data.lname);
                    }
                } else {
                    nProfile = gPlayers[i].PlayerID;
                    if (gFEState.aLoaded[nProfile] == 0) {
                        sprintf(szName, "User %d", i + 1);
                        strcpy(gHoleContestPlaceName[nPlace], szName);
                    } else {
                        strcpy(gHoleContestPlaceName[nPlace], gpSaveData[nProfile].szName);
                    }
                }
                gHoleContestPlaceDistance[nPlace] = HOLECONTEST_NO_RESULT;
                nPlace++;
            }
        }
    }
    if (gHoleContestWinner != PLAYER_NONE) {
        gbHoleContestWon = 1;
        gbHoleContestEverWon = 1;
    }
}

char* HoleContest_GetPlaceName(int nPlace) {
    return gHoleContestPlaceName[nPlace];
}

s32 HoleContest_GetPlaceDistance(int nPlace) {
    return gHoleContestPlaceDistance[nPlace];
}

u8 HoleContest_IsWonThisRound(void) {
    return gbHoleContestWon;
}

s32 HoleContest_HasBeenWon(void) {
    return gbHoleContestEverWon;
}

// Closes the hole's contest and pays its winner, if it has one.
void HoleContest_PayWinner(void) {
    CourseMoneyTracking money;

    gbHoleContestDecided = 1;
    if (gHoleContestWinner == PLAYER_NONE) return;
    if (!gbHoleContestWon) return;
    Mem_set(&money, 0, sizeof(money));
    money.totalMoneyThisCourse = HOLECONTEST_PRIZE;
    money.totalBonusMoneyThisCourse = HOLECONTEST_PRIZE;
    money.sideGamesMoneyThisCourse = HOLECONTEST_PRIZE;
    GM_Earnings_AwardMoney(gHoleContestWinner, HOLECONTEST_PRIZE, &money);
}

// Goes by where the winner's ball is now. A ball in the hole by a gimme counts as near the pin.
s32 HoleContest_GetWinnerShotKind(void) {
    if (gbHoleContestWon) {
        if (gPlayers[gHoleContestWinner].ball.nLie == LIE_INCUP_e
            && !gPlayers[gHoleContestWinner].tapInCheat) {
            return HOLECONTEST_SHOT_HOLED;
        }
        if (3.0f * GameAnalysis_GetCurrentDistanceToPin(gHoleContestWinner) < 1.0f) {
            return HOLECONTEST_SHOT_NEAR_PIN;
        }
    }
    return HOLECONTEST_SHOT_OTHER;
}
