// Earnings.c: the money, trophy balls and statistics a player's profile gets from a round. It loads the prize
// table ('ERN '), pays the prizes the modes give, checks the shot, hole and game rules that earn money or a
// trophy ball, and enters a player's results in the record tables.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/earnings.h"
#include "frontend/fe.h"
#include "core/easb.h"
#include "game/modes/pgatour.h"
#include "game/modes/pgatoursim.h"
#include "game/modes/ladder.h"
#include "game/modes/mode22.h"

#define EARNINGS_MAX_RECORD_HITS      10    // places in the record tables one check can list
#define EARNINGS_MAX_RESULTS          10    // money prizes, and trophy balls, one check of the rules can list
#define EARNINGS_MAX_UNLOCKED_COURSES 10    // courses one payout can list as unlocked

EarningsTable gEarningsTable;
// The places in the record tables that the last shot, hole or game check listed (gNumRecordHits of them):
// each one's HSR_RecordTypes_t and its HSR_RecordSetTypes_t.
s32 gShotRecordKinds[EARNINGS_MAX_RECORD_HITS];
s32 gHoleRecordKinds[EARNINGS_MAX_RECORD_HITS];
s32 gGameRecordKinds[EARNINGS_MAX_RECORD_HITS];
s32 gShotRecordResults[EARNINGS_MAX_RECORD_HITS];
s32 gHoleRecordResults[EARNINGS_MAX_RECORD_HITS];
s32 gGameRecordResults[EARNINGS_MAX_RECORD_HITS];
// What the last check of the shot, hole or game rules found. Per money prize (gNumPrizes of them): its
// message, its payout after the multipliers and its base before them. Per trophy ball (gNumAwards of them):
// its award number and the money that comes with it.
s32 gShotPrizeMsgs[EARNINGS_MAX_RESULTS];
s32 gHolePrizeMsgs[EARNINGS_MAX_RESULTS];
s32 gGamePrizeMsgs[EARNINGS_MAX_RESULTS];
s32 gShotPrizes[EARNINGS_MAX_RESULTS];
s32 gHolePrizes[EARNINGS_MAX_RESULTS];
s32 gGamePrizes[EARNINGS_MAX_RESULTS];
s32 gShotPrizeBases[EARNINGS_MAX_RESULTS];
s32 gHolePrizeBases[EARNINGS_MAX_RESULTS];
s32 gGamePrizeBases[EARNINGS_MAX_RESULTS];
s32 gShotAwards[EARNINGS_MAX_RESULTS];
s32 gHoleAwards[EARNINGS_MAX_RESULTS];
s32 gGameAwards[EARNINGS_MAX_RESULTS];
s32 gShotAwardMoney[EARNINGS_MAX_RESULTS];
s32 gHoleAwardMoney[EARNINGS_MAX_RESULTS];
s32 gGameAwardMoney[EARNINGS_MAX_RESULTS];
// The copies of those lists that the prizes are paid from (EarningsManager_CopyCalculatedAwardsToCurrent).
s32 gPayShotPrizeMsgs[EARNINGS_MAX_RESULTS];
s32 gPayHolePrizeMsgs[EARNINGS_MAX_RESULTS];
s32 gPayGamePrizeMsgs[EARNINGS_MAX_RESULTS];
s32 gPayShotPrizes[EARNINGS_MAX_RESULTS];
s32 gPayHolePrizes[EARNINGS_MAX_RESULTS];
s32 gPayGamePrizes[EARNINGS_MAX_RESULTS];
s32 gPayShotAwards[EARNINGS_MAX_RESULTS];
s32 gPayHoleAwards[EARNINGS_MAX_RESULTS];
s32 gPayGameAwards[EARNINGS_MAX_RESULTS];
s32 gPayShotAwardMoney[EARNINGS_MAX_RESULTS];
s32 gPayHoleAwardMoney[EARNINGS_MAX_RESULTS];
s32 gPayGameAwardMoney[EARNINGS_MAX_RESULTS];
CourseMoneyTracking gPayPrizeBreakdowns[EARNINGS_MAX_RESULTS];  // how each copied money prize is made up
s32 gUnlockedCourses[EARNINGS_MAX_UNLOCKED_COURSES];    // the courses a payout unlocked, for their messages
CourseMoneyTracking gPrizeBreakdowns[EARNINGS_MAX_RESULTS];     // how each money prize found is made up

s32 gNumRecordHits;
s32 gNumPrizes;
s32 gNumAwards;
s32 gPayNumPrizes;
s32 gPayNumAwards;

// Each award's number in its message queue (Earnings_GetAwardMessageId).
s32 gAwardMessageIds[SAVE_NUM_AWARDS] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11,
    12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 0,
    10, 3, 11, 12, 5, 13, 6, 14, 4, 15, 8, 16,
    9, 17, 2,
};

// Each finishing place's share of a tournament's purse, from first place on. Together they make up the
// whole purse.
f32 gTournamentPayoutShares[PGA_NUM_PAID_PLACES] = {
    0.18f, 0.108f, 0.068f, 0.048f, 0.04f, 0.036f, 0.0335f, 0.031f, 0.029f, 0.027f,
    0.025f, 0.023f, 0.021f, 0.019f, 0.018f, 0.017f, 0.016f, 0.015f, 0.014f, 0.013f,
    0.012f, 0.0112f, 0.0104f, 0.0096f, 0.0088f, 0.008f, 0.0077f, 0.0074f, 0.0071f, 0.0068f,
    0.0065f, 0.0062f, 0.0059f, 0.00565f, 0.0054f, 0.00515f, 0.0049f, 0.0047f, 0.0045f, 0.0043f,
    0.0041f, 0.0039f, 0.0037f, 0.0035f, 0.0033f, 0.0031f, 0.0029f, 0.00274f, 0.0026f, 0.00252f,
    0.00246f, 0.0024f, 0.00236f, 0.00232f, 0.0023f, 0.00228f, 0.00226f, 0.00224f, 0.00222f, 0.0022f,
    0.00218f, 0.00216f, 0.00214f, 0.00212f, 0.0021f, 0.00208f, 0.00206f, 0.00204f, 0.00202f, 0.002f,
};

static void  EarningsInfo_LoadERNFromStream(TStreamData* pStreamData);
static int   GM_Earnings_CheckUnlockCourses(int userID, u8 queUI);
static int   GM_Earnings_CapRating(int nRating);
static u8    GM_Earnings_IsTrackingTigerTrophy(TrophyBall_t trophy);
static u8    EarningsManager_TestBit(u32 num, int bit);
static u8    GM_Earnings_CheckEagleEveryPar5(int PlayerID, u8 predicted);
static u8    GM_Earnings_CheckWinAllTournaments(int PlayerID, u8 predicted);
static u8    GM_Earnings_CheckFirstTournamentWin(int PlayerID, u8 predicted);
static u8    GM_Earnings_AwardShotBonusToUser(int PlayerID);
static u8    GM_Earnings_AwardThisTrophyBallToUser(int PlayerID, TrophyBall_t trophy);
static int   HighScoreRecords_GetEndOfGameRecord(int PlayerID, int setrecord, u8 predicted,
                                                  u8 firstPlaceOnly);
static s32   Earnings_GetAwardMessageId(s32 trophy);

// Copies what the last check of the rules found to the lists the prizes are paid from.
static void EarningsManager_CopyCalculatedAwardsToCurrent(void) {
    gPayNumPrizes = gNumPrizes;
    gPayNumAwards = gNumAwards;
    memcpy(gPayShotPrizeMsgs, gShotPrizeMsgs, sizeof(gPayShotPrizeMsgs));
    memcpy(gPayHolePrizeMsgs, gHolePrizeMsgs, sizeof(gPayHolePrizeMsgs));
    memcpy(gPayGamePrizeMsgs, gGamePrizeMsgs, sizeof(gPayGamePrizeMsgs));
    memcpy(gPayShotPrizes, gShotPrizes, sizeof(gPayShotPrizes));
    memcpy(gPayHolePrizes, gHolePrizes, sizeof(gPayHolePrizes));
    memcpy(gPayGamePrizes, gGamePrizes, sizeof(gPayGamePrizes));
    memcpy(gPayShotAwards, gShotAwards, sizeof(gPayShotAwards));
    memcpy(gPayHoleAwards, gHoleAwards, sizeof(gPayHoleAwards));
    memcpy(gPayGameAwards, gGameAwards, sizeof(gPayGameAwards));
    memcpy(gPayShotAwardMoney, gShotAwardMoney, sizeof(gPayShotAwardMoney));
    memcpy(gPayHoleAwardMoney, gHoleAwardMoney, sizeof(gPayHoleAwardMoney));
    memcpy(gPayGameAwardMoney, gGameAwardMoney, sizeof(gPayGameAwardMoney));
    memcpy(gPayPrizeBreakdowns, gPrizeBreakdowns, sizeof(gPayPrizeBreakdowns));
}

// The nearest $25.
static s32 roundToNearest25(s32 num) {
    return (s32)((12.5f + (f32)num) / 25.0f) * 25;
}

// Empty.
void GM_Earnings_FreeStreamMemory(void) {
}

void EarningsInfo_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('ERN ', EarningsInfo_LoadERNFromStream);
}

void EarningsInfo_UnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('ERN ');
}

// Loads the prize table.
static void EarningsInfo_LoadERNFromStream(TStreamData* pStreamData) {
    Stream_StreamLoadFixedSize(pStreamData, sizeof(gEarningsTable), &gEarningsTable);
}

// fake match: never called, puts 0.5f before 0.1f among the constants
static f32 Earnings_OrderConstants(f32 x) {
    return x + 0.5f;
}

// A PGA TOUR tournament's prize for finishing place 'place', 0 being the winner, who gets the first prize
// as it is. The other places divide the rest of the purse in the proportions of gTournamentPayoutShares,
// each rounded to $10.
s32 GM_Earnings_TournamentPayout(int purse, int firstPrize, int place) {
    f32 fPrize;
    s32 nRounded;
    s32 result;

    if (place == 0) {
        result = firstPrize;
    } else {
        fPrize = 0.1f * (((1.0f - (f32)firstPrize / (f32)purse) / (1.0f - gTournamentPayoutShares[0])) *
                         ((f32)purse * gTournamentPayoutShares[place]));
        if (fPrize > 0.0f) {
            nRounded = (s32)(0.5f + fPrize);
        } else {
            nRounded = -(s32)(0.5f - fPrize);
        }
        result = nRounded * 10;
    }
    return result;
}

// Pays a human player with an active profile, unless the round allows mulligans, and unlocks the courses
// the profile now has the money for. The money goes into the round's totals (Player.money) by kind when
// tracking gives its breakdown, else into the total alone.
void GM_Earnings_AwardMoney(int winner, int moneyWon, CourseMoneyTracking* tracking) {
    int userID;

    if (winner >= NUM_PLAYER_SLOTS || winner == PHANTOM_SLOT) return;
    if (PLR_IsAIPlayer(winner)) return;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return;
    userID = gPlayers[winner].PlayerID;
    if (userID >= NUM_PLAYER_SLOTS || userID == PHANTOM_SLOT) return;
    if (gpSaveData[userID].bActive != 1) return;
    if (tracking != NULL) {
        gPlayers[winner].money.baseMoneyThisCourse += tracking->baseMoneyThisCourse;
        gPlayers[winner].money.totalMoneyThisCourse += tracking->totalMoneyThisCourse;
        gPlayers[winner].money.totalBonusMoneyThisCourse += tracking->totalBonusMoneyThisCourse;
        gPlayers[winner].money.courseModMoneyThisCourse += tracking->courseModMoneyThisCourse;
        gPlayers[winner].money.pinModMoneyThisCourse += tracking->pinModMoneyThisCourse;
        gPlayers[winner].money.teeModMoneyThisCourse += tracking->teeModMoneyThisCourse;
        gPlayers[winner].money.tourCardMoneyThisCourse += tracking->tourCardMoneyThisCourse;
        gPlayers[winner].money.wagerMoneyThisCourse += tracking->wagerMoneyThisCourse;
        gPlayers[winner].money.sideGamesMoneyThisCourse += tracking->sideGamesMoneyThisCourse;
    } else {
        gPlayers[winner].money.totalMoneyThisCourse += moneyWon;
    }
    gpSaveData[userID].nTotalCash += moneyWon;
    gpSaveData[userID].nCurrentCash += moneyWon;
    gpSaveData[userID].bChanged = 1;
    GM_Earnings_CheckUnlockCourses(userID, 1);
}

// What a human earns for beating a CPU golfer by pointsAhead holes: the prize for the loser's earnings
// rating, which baseearned also gets, and its bonus for each hole. No other result earns anything, nor
// does a round that allows mulligans; baseearned is not set then.
int GM_Earnings_GetStrokeWinnings(int winner, int loser, int pointsAhead, int* baseearned) {
    int loserRanking;

    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    if (PLR_IsAIPlayer(winner) || !PLR_IsAIPlayer(loser)) return 0;
    loserRanking = GM_Earnings_RateGolfer(loser);
    if (pointsAhead > EARNINGS_MAX_MARGIN) {
        pointsAhead = EARNINGS_MAX_MARGIN;
    }
    if (baseearned != NULL) {
        *baseearned = gEarningsTable.aStrokePrize[loserRanking].nBase;
    }
    return gEarningsTable.aStrokePrize[loserRanking].nBase
            + gEarningsTable.aStrokePrize[loserRanking].nPerStroke * pointsAhead;
}

// The same for a team with a human on it that beats a team of two CPU golfers: the average of the prizes for
// those two.
int GM_Earnings_GetStrokeWinningsTeam(int winner, int loser, int pointsAhead, int* baseearned) {
    int loser1;
    int loser2;
    int loser1Ranking;
    int loser2Ranking;
    int baseearned1;
    int baseearned2;
    int earned;

    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    if (PLR_IsAITeam(winner) || !PLR_IsAITeam(loser)) return 0;
    if (loser == 0) {
        loser1 = 0;
        loser2 = 1;
    } else {
        loser1 = 2;
        loser2 = 3;
    }
    loser1Ranking = GM_Earnings_RateGolfer(loser1);
    loser2Ranking = GM_Earnings_RateGolfer(loser2);
    if (pointsAhead > EARNINGS_MAX_MARGIN) {
        pointsAhead = EARNINGS_MAX_MARGIN;
    }
    baseearned1 = gEarningsTable.aStrokePrize[loser1Ranking].nBase;
    baseearned2 = gEarningsTable.aStrokePrize[loser2Ranking].nBase;
    if (baseearned != NULL) {
        *baseearned = (baseearned1 + baseearned2) / 2;
    }
    earned = gEarningsTable.aStrokePrize[loser1Ranking].nBase +
             gEarningsTable.aStrokePrize[loser1Ranking].nPerStroke * pointsAhead;
    earned += gEarningsTable.aStrokePrize[loser2Ranking].nBase +
              gEarningsTable.aStrokePrize[loser2Ranking].nPerStroke * pointsAhead;
    return earned / 2;
}

// What winning the current ladder event by pointsAhead holes earns: its prize, which baseearned also gets,
// and its bonus for each hole. Also posts the event's EA Sports Bio accomplishment, if it has one. winner
// and loser are not read.
int GM_Earnings_GetLadderWinnings(int winner, int loser, int pointsAhead, s32* baseearned) {
    int nEvent;
    int earned;

    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    nEvent = GameMode4_GetCurrentEvent();
    if (pointsAhead > EARNINGS_MAX_MARGIN) {
        pointsAhead = EARNINGS_MAX_MARGIN;
    }
    if (baseearned != NULL) {
        *baseearned = gEarningsTable.aLadderPrize[nEvent].nBase;
    }
    earned = gEarningsTable.aLadderPrize[nEvent].nBase
            + gEarningsTable.aLadderPrize[nEvent].nPerHole * pointsAhead;
    if (gEarningsTable.aLadderPrize[nEvent].nBio != -1) {
        EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aLadderPrize[nEvent].nBio].szName,
                                 gEarningsTable.aBio[gEarningsTable.aLadderPrize[nEvent].nBio].nValue);
    }
    return earned;
}

// Pays twice nMoney and counts it as won in a wager. A ladder event's bonus is paid this way.
void GM_Earnings_AwardDoubleMoney(int PlayerID, int nMoney) {
    CourseMoneyTracking moneyTracking;
    s32 nPaid;

    if (GM_GetMulligans() == GM_MULLIGANS_NONE) {
        nPaid = nMoney * 2;
        Mem_set(&moneyTracking, 0, sizeof(moneyTracking));
        moneyTracking.totalMoneyThisCourse = nPaid;
        moneyTracking.wagerMoneyThisCourse = nPaid;
        GM_Earnings_AwardMoney(PlayerID, nPaid, &moneyTracking);
    }
}

// Unlocks each course whose price the profile's total winnings have reached, and queues a message for it.
// Penguin Falls unlocks without one. queUI turns off the messages for courses 0 to 20 alone, but its one
// caller leaves them on. The result, which nothing reads, is how many of those courses have a message.
static int GM_Earnings_CheckUnlockCourses(int userID, u8 queUI) {
    int i;
    int numUnlocks;

    numUnlocks = 0;
    for (i = 0; i < NUM_COURSE_DATA; i++) {
        if (gpSaveData[userID].nTotalCash >= gEarningsTable.aCoursePrice[i].nPrice
            && !UserInfo_IsCourseUnlocked(userID, i)) {
            UserInfo_UnlockCourse(userID, i);
            if (i != COURSE_PENGUIN_FALLS) {
                gUnlockedCourses[numUnlocks] = i;
                numUnlocks++;
                if (gEarningsTable.aCoursePrice[i].nBio != -1) {
                    EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aCoursePrice[i].nBio].szName,
                                             gEarningsTable.aBio[gEarningsTable.aCoursePrice[i].nBio].nValue);
                }
            }
        }
    }
    if (gpSaveData[userID].nTotalCash >= gEarningsTable.aCoursePrice[COURSE_PRICE_TIGERS_DREAM_18].nPrice
        && !UserInfo_IsTigersDream18Unlocked(userID)) {
        UserInfo_UnlockTigersDream18(userID);
        GUI_QueUIMessageMessage(GUI_QUEUE_UNLOCK, GUI_UNLOCK_COURSE_SLOT, GUI_COURSE_SLOT_TIGERS_DREAM_18,
                                userID);
        if (gEarningsTable.aCoursePrice[COURSE_PRICE_TIGERS_DREAM_18].nBio != -1) {
            EASBio_SetAccomplishment(
                    gEarningsTable.aBio[gEarningsTable.aCoursePrice[COURSE_PRICE_TIGERS_DREAM_18].nBio]
                            .szName,
                    gEarningsTable.aBio[gEarningsTable.aCoursePrice[COURSE_PRICE_TIGERS_DREAM_18].nBio]
                            .nValue);
        }
    }
    if (gpSaveData[userID].nTotalCash >= gEarningsTable.aCoursePrice[COURSE_PRICE_SLOT_21].nPrice
        && !UserInfo_IsCourseSlot21Unlocked(userID)) {
        UserInfo_UnlockCourseSlot21(userID);
        GUI_QueUIMessageMessage(GUI_QUEUE_UNLOCK, GUI_UNLOCK_COURSE_SLOT, GUI_COURSE_SLOT_21, userID);
        if (gEarningsTable.aCoursePrice[COURSE_PRICE_SLOT_21].nBio != -1) {
            EASBio_SetAccomplishment(
                    gEarningsTable.aBio[gEarningsTable.aCoursePrice[COURSE_PRICE_SLOT_21].nBio].szName,
                    gEarningsTable.aBio[gEarningsTable.aCoursePrice[COURSE_PRICE_SLOT_21].nBio].nValue);
        }
    }
    if (queUI) {
        for (i = 0; i < numUnlocks; i++) {
            GUI_QueUIMessageMessage(GUI_QUEUE_UNLOCK, gUnlockedCourses[i], 0, (PlayerNumber_t)userID);
        }
    }
    return numUnlocks;
}

// The highest earnings rating among the players.
int GM_GetHighestRatedGolfer(void) {
    int i;
    int highest;
    int rating;

    highest = 0;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        rating = GM_Earnings_RateGolfer(i);
        if (rating > highest) {
            highest = rating;
        }
    }
    return highest;
}

// The player's earnings rating, which picks a row of the prize tables. A CPU golfer's is its own; a human's
// is the number of ladder events the profile has won.
int GM_Earnings_RateGolfer(int PlayerID) {
    int nEventsWon;

    nEventsWon = UserInfo_GetNumLadderEventsWon(gPlayers[PlayerID].PlayerID);
    if (PLR_IsAIPlayer(PlayerID)) {
        return gPlayers[PlayerID].data.earningsRating;
    }
    return GM_Earnings_CapRating(nEventsWon);
}

// Keeps a rating within the prize tables. Ladder wins, which are all it is given, can't pass the last row.
static int GM_Earnings_CapRating(int nRating) {
    int nCapped;

    nCapped = NUM_EARNINGS_RATINGS - 1;
    if (nRating <= NUM_EARNINGS_RATINGS - 1) {
        nCapped = nRating;
    }
    return nCapped;
}

// A golfer's earnings rating, for the menus. Any created golfer's is the number of ladder events that
// player 0's profile has won.
int GM_GetGolferMoneyRating(int golfer) {
    int nEventsWon;

    nEventsWon = GameMode4_GetNumEventsWon();
    if (golfer >= FIRST_CREATED_GOLFER) {
        return GM_Earnings_CapRating(nEventsWon);
    }
    return gGolferTable[golfer].earningsRating;
}

// What winning a hole is worth in Skins. holeNum counts from 0; the 18th hole has a value of its own.
s32 GM_Earnings_GetSkinsHoleValue(int CPUGolferLevel, int holeNum) {
    if (holeNum < 6) return gEarningsTable.aSkins[CPUGolferLevel].aValue[0];
    if (holeNum < 12) return gEarningsTable.aSkins[CPUGolferLevel].aValue[1];
    if (holeNum < 17) return gEarningsTable.aSkins[CPUGolferLevel].aValue[2];
    return gEarningsTable.aSkins[CPUGolferLevel].aValue[3];
}

// A shot has come to rest in bounds. The mode's own check comes first, whoever played it. Then, for a human
// with an active profile, a new record is announced and what the shot earns under the shot rules is paid. A
// round that allows mulligans gets none of this.
void EarningsManager_CheckShotAwards(int PlayerID) {
    int userID;
    int i;
    int nPlace;

    if (GM_GetModeType() == GM_Replay_mode) return;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return;
    gpGame->pfnCheckShotAwards(PlayerID);
    userID = gPlayers[PlayerID].PlayerID;
    if (gpSaveData[userID].bActive == 0) return;
    if (PLR_IsAIPlayer(PlayerID)) return;
    HighScoreRecords_GetEndOfShotRecord(PlayerID, &gPlayers[PlayerID].ball, 1, 0, 0);
    for (i = 0; i < gNumRecordHits; i++) {
        nPlace = gShotRecordResults[i];
        if (nPlace == RECORD_PLACE_COURSE_BEST || nPlace == RECORD_PLACE_ALL_TIME_BEST) {
            GUI_QueUIMessageMessage(GUI_QUEUE_RECORD, gShotRecordKinds[i], nPlace, userID);
        }
    }
    EarningsManager_GetEndOfShotBonus(PlayerID, &gPlayers[PlayerID].ball, 0);
    EarningsManager_CopyCalculatedAwardsToCurrent();
    for (i = 0; i < gPayNumPrizes; i++) {
        if (gPayShotPrizes[i] != 0) {
            GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, gPayShotPrizeMsgs[i], gPayShotPrizes[i], userID);
            GM_Earnings_AwardMoney(PlayerID, gPayShotPrizes[i], &gPayPrizeBreakdowns[i]);
        }
    }
    for (i = 0; i < gPayNumAwards; i++) {
        if (GM_Earnings_AwardTrophyBall(PlayerID, gPayShotAwards[i])) {
            if (GM_Earnings_IsTrackingTigerTrophy(gPayShotAwards[i])) {
                GUI_QueUIMessageMessage(GUI_QUEUE_TOUR_AWARD, Earnings_GetAwardMessageId(gPayShotAwards[i]),
                                        0, userID);
            } else {
                GUI_QueUIMessageMessage(GUI_QUEUE_TROPHY, Earnings_GetAwardMessageId(gPayShotAwards[i]),
                                        gPayShotAwardMoney[i], userID);
            }
            GM_Earnings_AwardMoney(PlayerID, gPayShotAwardMoney[i], NULL);
            gPlayers[PlayerID].money.trophyBallMoneyThisCourse += gPayShotAwardMoney[i];
        }
    }
}

// Whether the trophy ball is one of the PGA TOUR and career awards, which have a message queue of their own.
static u8 GM_Earnings_IsTrackingTigerTrophy(TrophyBall_t trophy) {
    int result;

    result = 0;
    if (trophy >= SAVE_NUM_GAME_AWARDS && trophy <= SAVE_NUM_AWARDS - 1) {
        result = 1;
    }
    return result;
}

// The ball is in the hole. For a human with an active profile, a record putt is announced, then the
// hole rules are checked and paid and, except in a playoff, the game rules that are checked after each hole.
// A round that allows mulligans gets none of this.
void EarningsManager_CheckEndOfHoleAwards(int PlayerID) {
    int userID;
    int nPlace;
    int i;

    if (GM_GetModeType() == GM_Replay_mode) return;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return;
    userID = gPlayers[PlayerID].PlayerID;
    if (gpSaveData[userID].bActive == 0) return;
    if (PLR_IsAIPlayer(PlayerID)) return;
    HighScoreRecords_GetEndOfHoleRecord(PlayerID, &gPlayers[PlayerID].ball, 1, 0, 0);
    for (i = 0; i < gNumRecordHits; i++) {
        nPlace = gHoleRecordResults[i];
        if (nPlace == RECORD_PLACE_COURSE_BEST || nPlace == RECORD_PLACE_ALL_TIME_BEST) {
            GUI_QueUIMessageMessage(GUI_QUEUE_RECORD, gHoleRecordKinds[i], nPlace, userID);
        }
    }
    EarningsManager_GetEndOfHoleBonus(PlayerID, 0);
    EarningsManager_CopyCalculatedAwardsToCurrent();
    for (i = 0; i < gPayNumPrizes; i++) {
        if (gPayHolePrizes[i] != 0) {
            GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, gPayHolePrizeMsgs[i], gPayHolePrizes[i], userID);
            GM_Earnings_AwardMoney(PlayerID, gPayHolePrizes[i], &gPayPrizeBreakdowns[i]);
        }
    }
    for (i = 0; i < gPayNumAwards; i++) {
        if (GM_Earnings_AwardTrophyBall(PlayerID, gPayHoleAwards[i])) {
            if (GM_Earnings_IsTrackingTigerTrophy(gPayHoleAwards[i])) {
                GUI_QueUIMessageMessage(GUI_QUEUE_TOUR_AWARD, Earnings_GetAwardMessageId(gPayHoleAwards[i]),
                                        0, userID);
            } else {
                GUI_QueUIMessageMessage(GUI_QUEUE_TROPHY, Earnings_GetAwardMessageId(gPayHoleAwards[i]),
                                        gPayHoleAwardMoney[i], userID);
            }
            GM_Earnings_AwardMoney(PlayerID, gPayHoleAwardMoney[i], NULL);
            gPlayers[PlayerID].money.trophyBallMoneyThisCourse += gPayHoleAwardMoney[i];
        }
    }
    if (!gpGame->bInPlayoff) {
        EarningsManager_GetEndOfGameBonus(PlayerID, 0, 0);
    } else {
        gNumPrizes = 0;
        gNumAwards = 0;
    }
    EarningsManager_CopyCalculatedAwardsToCurrent();
    for (i = 0; i < gPayNumPrizes; i++) {
        if (gPayGamePrizes[i] != 0) {
            GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, gPayGamePrizeMsgs[i], gPayGamePrizes[i], userID);
            GM_Earnings_AwardMoney(PlayerID, gPayGamePrizes[i], &gPayPrizeBreakdowns[i]);
        }
    }
    for (i = 0; i < gPayNumAwards; i++) {
        if (GM_Earnings_AwardTrophyBall(PlayerID, gGameAwards[i])) {
            if (GM_Earnings_IsTrackingTigerTrophy(gPayGameAwards[i])) {
                GUI_QueUIMessageMessage(GUI_QUEUE_TOUR_AWARD, Earnings_GetAwardMessageId(gPayGameAwards[i]),
                                        0, userID);
            } else {
                GUI_QueUIMessageMessage(GUI_QUEUE_TROPHY, Earnings_GetAwardMessageId(gPayGameAwards[i]),
                                        gPayGameAwardMoney[i], userID);
            }
            GM_Earnings_AwardMoney(PlayerID, gPayGameAwardMoney[i], NULL);
            gPlayers[PlayerID].money.trophyBallMoneyThisCourse += gPayGameAwardMoney[i];
        }
    }
}

// The round's last hole is over, or with bGameIsOver the game is. For a human with an active profile, the
// end of the last hole announces the round's records and pays the game rules that are checked after each
// hole; the end of the game pays the others. Either can raise the profile's TOUR card. Speed golf and a
// round that allows mulligans get none of this.
void EarningsManager_CheckEndOfGameAwards(int PlayerID, u8 bGameIsOver) {
    int userID;
    int tourCard;
    int nPlace;
    int i;
    f32 fProgress;

    tourCard = 0;
    if (GM_IsSpeedGolfMode()) return;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return;
    userID = gPlayers[PlayerID].PlayerID;
    if (gpSaveData[userID].bActive == 0) return;
    if (PLR_IsAIPlayer(PlayerID)) return;
    if (!bGameIsOver) {
        HighScoreRecords_GetEndOfGameRecord(PlayerID, 1, 0, 0);
        for (i = 0; i < gNumRecordHits; i++) {
            nPlace = gGameRecordResults[i];
            if (nPlace == RECORD_PLACE_COURSE_BEST || nPlace == RECORD_PLACE_ALL_TIME_BEST) {
                GUI_QueUIMessageMessage(GUI_QUEUE_RECORD, gGameRecordKinds[i], nPlace, userID);
            }
        }
    }
    EarningsManager_GetEndOfGameBonus(PlayerID, 0, bGameIsOver);
    EarningsManager_CopyCalculatedAwardsToCurrent();
    for (i = 0; i < gPayNumPrizes; i++) {
        if (gGamePrizes[i] != 0) {
            GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, gGamePrizeMsgs[i], gGamePrizes[i], userID);
            GM_Earnings_AwardMoney(PlayerID, gGamePrizes[i], &gPayPrizeBreakdowns[i]);
        }
    }
    for (i = 0; i < gPayNumAwards; i++) {
        if (GM_Earnings_AwardTrophyBall(PlayerID, gGameAwards[i])) {
            if (GM_Earnings_IsTrackingTigerTrophy(gPayGameAwards[i])) {
                GUI_QueUIMessageMessage(GUI_QUEUE_TOUR_AWARD, Earnings_GetAwardMessageId(gPayGameAwards[i]),
                                        0, userID);
            } else {
                GUI_QueUIMessageMessage(GUI_QUEUE_TROPHY, Earnings_GetAwardMessageId(gPayGameAwards[i]),
                                        gPayGameAwardMoney[i], userID);
            }
            GM_Earnings_AwardMoney(PlayerID, gGameAwardMoney[i], NULL);
            gPlayers[PlayerID].money.trophyBallMoneyThisCourse += gGameAwardMoney[i];
        }
    }
    fProgress = GM_GetGameProgress(&gpSaveData[userID]);
    if (fProgress >= 100.0f) {
        tourCard = SAVE_TOP_TOUR_CARD_LEVEL;
    } else if (fProgress >= 60.0f) {
        tourCard = 5;
    } else if (fProgress >= 30.0f) {
        tourCard = 4;
    } else if (fProgress >= 15.0f) {
        tourCard = 3;
    } else if (fProgress >= 7.5f) {
        tourCard = 2;
    }
    if (gpSaveData[userID].nTourCardLevel < tourCard) {
        gpSaveData[userID].nTourCardLevel = tourCard;
        GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_TOUR_CARD + gpSaveData[userID].nTourCardLevel,
                                0, userID);
    }
}

// The kind of ground the surface the shot was played from counts as in the bonus rules' uLies.
static t_BonusShot_Lies EarningsManager_ConvertLieTerrainID(u32 terrainID) {
    if (terrainID == SURFCLASS_TEE_e) return BONUSLIE_TEE;
    if (terrainID == SURFCLASS_FAIRWAY_e) return BONUSLIE_FAIRWAY;
    if (terrainID == SURFCLASS_ROUGH_e) return BONUSLIE_ROUGH;
    if (terrainID == SURFCLASS_SAND_e) return BONUSLIE_SAND;
    if (terrainID == SURFCLASS_GREEN_e) return BONUSLIE_GREEN;
    return BONUSLIE_OTHER;
}

// The kind of ground the ball's lie counts as in the shot rules' uBallLies.
static t_BonusShot_Lies EarningsManager_ConvertLieType(Lie_t terrainType) {
    if (terrainType == LIE_TEE_e) return BONUSLIE_TEE;
    if (terrainType == LIE_FAIRWAY_e || terrainType == LIE_FAIRWAY_TIGHT_e
        || terrainType == LIE_FRINGE_e) return BONUSLIE_FAIRWAY;
    if (terrainType == LIE_ROUGH_HIGH_e || terrainType == LIE_ROUGH_e || terrainType == LIE_THICK_ROUGH_e
        || terrainType == LIE_ICE_e || terrainType == LIE_SNOW_e || terrainType == LIE_MISC_e) {
        return BONUSLIE_ROUGH;
    }
    if (terrainType == LIE_SAND_HIGH_e || terrainType == LIE_SAND_MEDIUM_e
        || terrainType == LIE_SAND_DEEP_e) return BONUSLIE_SAND;
    if (terrainType == LIE_GREEN_e) return BONUSLIE_GREEN;
    if (terrainType == LIE_INCUP_e) return BONUSLIE_INCUP;
    return BONUSLIE_OTHER;
}

// Finds what the shot just played earns under the shot rules: awards in gShotAwards, money in gShotPrizes.
// Given a ball, the rules are tested on it in place of the player's own. With predicted the shot isn't
// counted yet, so it takes one stroke less; the PGA TOUR and career awards are left out and nothing is
// posted to the EA Sports Bio. Predicted without a ball, where the ball goes isn't asked.
void EarningsManager_GetEndOfShotBonus(int PlayerID, PhysicsBall_t* ball, u8 predicted) {
    u8 replaceBonus;
    u8 ignoreBonus;
    int i;
    int j;
    int newBonusIndex;
    int newTrophyIndex;
    int shotBonusID[EARNINGS_MAX_RESULTS];
    int trophyID[EARNINGS_MAX_RESULTS];
    PhysicsBall_t tempBall;
    s32 predictionScoreMod;
    u8 noballtesting;
    s32 nValue;
    int par45count;

    gNumPrizes = 0;
    gNumAwards = 0;
    if (gSession.uFlags & SESSION_DEMO_SETUP) return;
    if (PLR_IsAIPlayer(PlayerID)) return;
    if (!GM_Earnings_AwardShotBonusToUser(PlayerID)) return;
    if (Lessons_IsRunning()) return;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return;

    if (ball != NULL) {
        Mem_cpy(&tempBall, &gPlayers[PlayerID].ball, sizeof(PhysicsBall_t));
        Mem_cpy(&gPlayers[PlayerID].ball, ball, sizeof(PhysicsBall_t));
    }
    predictionScoreMod = predicted ? -1 : 0;
    if (predicted) {
        if (ball == NULL) {
            noballtesting = 1;
        } else {
            noballtesting = 0;
        }
    } else {
        noballtesting = 0;
    }

    for (i = 0; i < NUM_SHOT_RULES; i++) {
        if (!gEarningsTable.aShotRule[i].bEnabled) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotRule[i].uModes, GM_GetModeType())) continue;
        if (PlayNow_IsChallengeRunning() && !GameMode4_IsEventRunning()
            && !EarningsManager_TestBit(gEarningsTable.aShotRule[i].uModes, GM_PlayNow_mode)) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotRule[i].uPars, BONUSPAR_3)
            && GM_GetCurrentHolePar() == 3) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotRule[i].uPars, BONUSPAR_4)
            && GM_GetCurrentHolePar() == 4) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotRule[i].uPars, BONUSPAR_5)
            && GM_GetCurrentHolePar() == 5) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotRule[i].uLies,
                                     EarningsManager_ConvertLieTerrainID(
                                             GameAnalysis_GetInitialStartingLie(PlayerID)))) continue;
        if (gEarningsTable.aShotRule[i].fMinInitialPinDistance
            > GameAnalysis_GetInitialDistanceToPin(PlayerID)) continue;
        if (!noballtesting && !EarningsManager_TestBit(gEarningsTable.aShotRule[i].uBallLies,
                                     EarningsManager_ConvertLieType(gPlayers[PlayerID].ball.lie))) continue;
        if (!noballtesting && gEarningsTable.aShotRule[i].fMinShotDistance
            > GameAnalysis_GetCurrentBallFlightDistance(PlayerID)) continue;
        if (!noballtesting && gEarningsTable.aShotRule[i].fMaxFinalPinDistance &&
            gEarningsTable.aShotRule[i].fMaxFinalPinDistance
                    < GameAnalysis_GetCurrentDistanceToPin(PlayerID)) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotRule[i].uShotKinds,
                                     gPlayers[PlayerID].type)) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotRule[i].uClubs, gPlayers[PlayerID].club)) continue;
        if (EarningsManager_TestBit(gEarningsTable.aShotRule[i].uFlags, BONUSSHOT_UNDER_GIR)
            && !GameAnalysis_CurrentShotGIR(PlayerID, 1, predicted)) continue;
        if (EarningsManager_TestBit(gEarningsTable.aShotRule[i].uFlags, BONUSSHOT_GIR)
            && !GameAnalysis_CurrentShotGIR(PlayerID, 0, predicted)) continue;
        if (!noballtesting
            && EarningsManager_TestBit(gEarningsTable.aShotRule[i].uFlags, BONUSSHOT_FAIRWAY_DRIVE)
            && !GameAnalysis_GetFairwayDrive(PlayerID)) continue;
        if (EarningsManager_TestBit(gEarningsTable.aShotRule[i].uFlags, BONUSSHOT_GREEN_NOT_MADE)
            && gPlayers[PlayerID].madeittogreen) continue;
        if (!noballtesting
            && EarningsManager_TestBit(gEarningsTable.aShotRule[i].uFlags, BONUSSHOT_HIT_OBSTACLE)
            && !gPlayers[PlayerID].hitObstacle) continue;
        if (!noballtesting && EarningsManager_TestBit(gEarningsTable.aShotRule[i].uFlags, BONUSSHOT_HIT_FLAG)
            && !gPlayers[PlayerID].hitFlag) continue;
        if (EarningsManager_TestBit(gEarningsTable.aShotRule[i].uFlags, BONUSSHOT_FIRST_STROKE) &&
            predictionScoreMod + 1 != gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]) continue;
        if (EarningsManager_TestBit(gEarningsTable.aShotRule[i].uFlags, BONUSSHOT_ALL_GREENS)
            && GameAnalysis_CountTotalGIRs(PlayerID, 0) < predictionScoreMod + 18) continue;
        if (EarningsManager_TestBit(gEarningsTable.aShotRule[i].uFlags, BONUSSHOT_ALL_FAIRWAYS)) {
            par45count = GM_CurrentCourseTotalPar4andPar5Holes();
            if (par45count < 10) continue;
            if (par45count + predictionScoreMod > GameAnalysis_CountTotalFairways(PlayerID)) continue;
        }
        if (gEarningsTable.aShotRule[i].nAward >= SAVE_NUM_GAME_AWARDS &&
            gEarningsTable.aShotRule[i].nAward <= SAVE_NUM_AWARDS - 1 &&
            (predicted
             || !EarningsManager_CheckTrackingTigerStats(PlayerID,
                                                         gEarningsTable.aShotRule[i].nAward))) continue;
        if (gEarningsTable.aShotRule[i].nAward == AWARD_FULL_PROGRESS &&
            GM_GetGameProgress(&gpSaveData[PlayerID]) < 100.0f) continue;

        if (gEarningsTable.aShotRule[i].nAward != AWARD_MONEY_PRIZE) {
            if (!GM_Earnings_AwardThisTrophyBallToUser(PlayerID,
                                                       gEarningsTable.aShotRule[i].nAward)) continue;
            replaceBonus = 0;
            ignoreBonus = 0;
            newTrophyIndex = gNumAwards;
            if (gEarningsTable.aShotRule[i].nId != 0) {
                for (j = 0; j < gNumAwards; j++) {
                    if (gEarningsTable.aShotRule[i].nId == trophyID[j]) {
                        if (gEarningsTable.aShotRule[i].nValue > gShotAwardMoney[j]) {
                            newTrophyIndex = j;
                            replaceBonus = 1;
                        } else {
                            ignoreBonus = 1;
                        }
                    }
                }
            }
            if (ignoreBonus) continue;
            gShotAwards[newTrophyIndex] = gEarningsTable.aShotRule[i].nAward;
            gShotAwardMoney[newTrophyIndex] = gEarningsTable.aShotRule[i].nValue;
            trophyID[newTrophyIndex] = gEarningsTable.aShotRule[i].nId;
            if (!replaceBonus) {
                gNumAwards++;
            }
            if (!predicted && gEarningsTable.aShotRule[i].nBio != -1) {
                EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aShotRule[i].nBio].szName,
                                         gEarningsTable.aBio[gEarningsTable.aShotRule[i].nBio].nValue);
            }
        } else {
            nValue = gEarningsTable.aShotRule[i].nValue;
            if (nValue == 0) continue;
            replaceBonus = 0;
            ignoreBonus = 0;
            newBonusIndex = gNumPrizes;
            if (gEarningsTable.aShotRule[i].nId != 0) {
                for (j = 0; j < gNumPrizes; j++) {
                    if (gEarningsTable.aShotRule[i].nId == shotBonusID[j]) {
                        if (gEarningsTable.aShotRule[i].nValue > gShotPrizeBases[j]) {
                            newBonusIndex = j;
                            replaceBonus = 1;
                        } else {
                            ignoreBonus = 1;
                        }
                    }
                }
            }
            if (ignoreBonus) continue;
            gShotPrizeBases[newBonusIndex] = nValue;
            shotBonusID[newBonusIndex] = gEarningsTable.aShotRule[i].nId;
            gShotPrizes[newBonusIndex] = GM_Earnings_ComputeBonusModifiers(
                    gShotPrizeBases[newBonusIndex], PlayerID,
                    EarningsManager_TestBit(gEarningsTable.aShotRule[i].uMults, BONUSMULT_COURSE),
                    EarningsManager_TestBit(gEarningsTable.aShotRule[i].uMults, BONUSMULT_TEE),
                    EarningsManager_TestBit(gEarningsTable.aShotRule[i].uMults, BONUSMULT_PINSET),
                    &gPrizeBreakdowns[newBonusIndex]);
            if (EarningsManager_TestBit(gEarningsTable.aShotRule[i].uMults, BONUSMULT_TOURCARD)) {
                gShotPrizes[newBonusIndex] = GM_Earnings_ComputeTOURCardModifiers(
                        gShotPrizes[newBonusIndex], PlayerID, &gPrizeBreakdowns[newBonusIndex]);
            }
            gShotPrizeMsgs[newBonusIndex] = gEarningsTable.aShotRule[i].nPrizeMessage;
            if (!replaceBonus) {
                gNumPrizes++;
            }
            if (!predicted && gEarningsTable.aShotRule[i].nBio != -1) {
                EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aShotRule[i].nBio].szName,
                                         gEarningsTable.aBio[gEarningsTable.aShotRule[i].nBio].nValue);
            }
        }
    }

    if (ball != NULL) {
        Mem_cpy(&gPlayers[PlayerID].ball, &tempBall, sizeof(PhysicsBall_t));
    }
}

// Whether the given bit of num is set.
static u8 EarningsManager_TestBit(u32 num, int bit) {
    return (num & (1 << bit)) != 0;
}

// Finds what the hole just finished earns under the hole rules: awards in gHoleAwards, money in
// gHolePrizes. With predicted it asks what the hole would earn if this shot went in: the stroke and putt
// are counted for the tests, and the PGA TOUR and career awards and the EA Sports Bio are left out.
void EarningsManager_GetEndOfHoleBonus(int PlayerID, u8 predicted) {
    u8 replaceBonus;
    u8 ignoreBonus;
    int i;
    s32 nValue;
    int j;
    int newBonusIndex;
    int newTrophyIndex;
    int holeBonusID[EARNINGS_MAX_RESULTS];
    int trophyID[EARNINGS_MAX_RESULTS];

    gNumPrizes = 0;
    gNumAwards = 0;
    if (gSession.uFlags & SESSION_DEMO_SETUP) return;
    if (PLR_IsAIPlayer(PlayerID)) return;
    if (!GM_Earnings_AwardShotBonusToUser(PlayerID)) return;
    if (PlayNow_IsChallengeRunning() && !GameMode4_IsEventRunning()) return;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return;

    // The holes still to come must not count as played. They go back to 0 at the end.
    for (i = GM_GetCurrentHoleIndex() + 1; i < 18; i++) {
        gPlayers[PlayerID].strokes[i] = HOLE_NOT_FINISHED;
        gPlayers[PlayerID].putts[i] = HOLE_NOT_FINISHED;
    }
    if (predicted) {
        gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]++;
        gPlayers[PlayerID].putts[GM_GetCurrentHoleIndex()]++;
    }

    for (i = 0; i < NUM_HOLE_RULES; i++) {
        if (!gEarningsTable.aHoleRule[i].bEnabled) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uModes, GM_GetModeType())) continue;
        if (PlayNow_IsChallengeRunning() && !GameMode4_IsEventRunning()
            && !EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uModes, GM_PlayNow_mode)) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uPars, BONUSPAR_3)
            && GM_GetCurrentHolePar() == 3) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uPars, BONUSPAR_4)
            && GM_GetCurrentHolePar() == 4) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uPars, BONUSPAR_5)
            && GM_GetCurrentHolePar() == 5) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uLies,
                                     EarningsManager_ConvertLieTerrainID(
                                             GameAnalysis_GetInitialStartingLie(PlayerID)))) continue;
        if (gEarningsTable.aHoleRule[i].fMinInitialPinDistance
            > GameAnalysis_GetInitialDistanceToPin(PlayerID)) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uShotKinds,
                                     gPlayers[PlayerID].type)) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uClubs, gPlayers[PlayerID].club)) continue;
        if (EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uFlags, BONUSHOLE_UNDER_GIR)
            && !GameAnalysis_CurrentShotGIR(PlayerID, 1, 0)) continue;
        if (EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uFlags, BONUSHOLE_GIR)
            && !GameAnalysis_CurrentShotGIR(PlayerID, 0, 0)) continue;
        if (!predicted
            && EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uFlags, BONUSHOLE_FAIRWAY_DRIVE)
            && !GameAnalysis_GetFairwayDrive(PlayerID)) continue;
        if (EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uFlags, BONUSHOLE_HIT_HAZARD) &&
            !gPlayers[PlayerID].hitSandThisHole && !gPlayers[PlayerID].hitWaterThisHole) continue;
        if (!predicted && EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uFlags, BONUSHOLE_HIT_FLAG)
            && !gPlayers[PlayerID].hitFlag) continue;
        if (gEarningsTable.aHoleRule[i].nMaxPutts != 0 &&
            gEarningsTable.aHoleRule[i].nMaxPutts
                    < gPlayers[PlayerID].putts[GM_GetCurrentHoleIndex()]) continue;
        if (gEarningsTable.aHoleRule[i].nScore == BONUSSCORE_TRIPLE_BOGEY_OR_BETTER &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] > GM_GetCurrentHolePar() + 3) continue;
        if (gEarningsTable.aHoleRule[i].nScore == BONUSSCORE_DOUBLE_BOGEY &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] != GM_GetCurrentHolePar() + 2) continue;
        if (gEarningsTable.aHoleRule[i].nScore == BONUSSCORE_BOGEY &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] != GM_GetCurrentHolePar() + 1) continue;
        if (gEarningsTable.aHoleRule[i].nScore == BONUSSCORE_PAR_OR_BETTER &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] > GM_GetCurrentHolePar()) continue;
        if (gEarningsTable.aHoleRule[i].nScore == BONUSSCORE_BIRDIE &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] != GM_GetCurrentHolePar() - 1) continue;
        if (gEarningsTable.aHoleRule[i].nScore == BONUSSCORE_EAGLE &&
            (gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] == 1 ||
             gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] != GM_GetCurrentHolePar() - 2)) continue;
        if (gEarningsTable.aHoleRule[i].nScore == BONUSSCORE_ALBATROSS &&
            (gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] == 1 ||
             gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] != GM_GetCurrentHolePar() - 3)) continue;
        if (gEarningsTable.aHoleRule[i].nScore == BONUSSCORE_HOLE_IN_ONE &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] > 1) continue;
        if (EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uFlags, BONUSHOLE_SECOND_HOLE_IN_ONE) &&
            (gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] > 1
             || GameAnalysis_CountTotalHoleScores(PlayerID, RELATIVESCORE_HOLE_IN_ONE) < 2)) continue;
        if (gEarningsTable.aHoleRule[i].nAward >= SAVE_NUM_GAME_AWARDS &&
            gEarningsTable.aHoleRule[i].nAward <= SAVE_NUM_AWARDS - 1 &&
            (predicted
             || !EarningsManager_CheckTrackingTigerStats(PlayerID,
                                                         gEarningsTable.aHoleRule[i].nAward))) continue;
        if (gEarningsTable.aHoleRule[i].nAward == AWARD_FULL_PROGRESS &&
            GM_GetGameProgress(&gpSaveData[PlayerID]) < 100.0f) continue;

        if (gEarningsTable.aHoleRule[i].nAward != AWARD_MONEY_PRIZE) {
            if (!GM_Earnings_AwardThisTrophyBallToUser(PlayerID,
                                                       gEarningsTable.aHoleRule[i].nAward)) continue;
            replaceBonus = 0;
            ignoreBonus = 0;
            newTrophyIndex = gNumAwards;
            if (gEarningsTable.aHoleRule[i].nId != 0) {
                for (j = 0; j < gNumAwards; j++) {
                    if (gEarningsTable.aHoleRule[i].nId == trophyID[j]) {
                        if (gEarningsTable.aHoleRule[i].nValue > gHoleAwardMoney[j]) {
                            newTrophyIndex = j;
                            replaceBonus = 1;
                        } else {
                            ignoreBonus = 1;
                        }
                    }
                }
            }
            if (ignoreBonus) continue;
            gHoleAwards[newTrophyIndex] = gEarningsTable.aHoleRule[i].nAward;
            gHoleAwardMoney[newTrophyIndex] = gEarningsTable.aHoleRule[i].nValue;
            trophyID[newTrophyIndex] = gEarningsTable.aHoleRule[i].nId;
            if (!replaceBonus) {
                gNumAwards++;
            }
            if (!predicted && gEarningsTable.aHoleRule[i].nBio != -1) {
                EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aHoleRule[i].nBio].szName,
                                         gEarningsTable.aBio[gEarningsTable.aHoleRule[i].nBio].nValue);
            }
        } else {
            nValue = gEarningsTable.aHoleRule[i].nValue;
            if (nValue == 0) continue;
            replaceBonus = 0;
            ignoreBonus = 0;
            newBonusIndex = gNumPrizes;
            if (gEarningsTable.aHoleRule[i].nId != 0) {
                for (j = 0; j < gNumPrizes; j++) {
                    if (gEarningsTable.aHoleRule[i].nId == holeBonusID[j]) {
                        if (gEarningsTable.aHoleRule[i].nValue > gHolePrizeBases[j]) {
                            newBonusIndex = j;
                            replaceBonus = 1;
                        } else {
                            ignoreBonus = 1;
                        }
                    }
                }
            }
            if (ignoreBonus) continue;
            gHolePrizeBases[newBonusIndex] = gEarningsTable.aHoleRule[i].nValue;
            holeBonusID[newBonusIndex] = gEarningsTable.aHoleRule[i].nId;
            gHolePrizes[newBonusIndex] = GM_Earnings_ComputeBonusModifiers(
                    gHolePrizeBases[newBonusIndex], PlayerID,
                    EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uMults, BONUSMULT_COURSE),
                    EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uMults, BONUSMULT_TEE),
                    EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uMults, BONUSMULT_PINSET),
                    &gPrizeBreakdowns[newBonusIndex]);
            if (EarningsManager_TestBit(gEarningsTable.aHoleRule[i].uMults, BONUSMULT_TOURCARD)) {
                gHolePrizes[newBonusIndex] = GM_Earnings_ComputeTOURCardModifiers(
                        gHolePrizes[newBonusIndex], PlayerID, &gPrizeBreakdowns[newBonusIndex]);
            }
            gHolePrizeMsgs[newBonusIndex] = gEarningsTable.aHoleRule[i].nPrizeMessage;
            if (!replaceBonus) {
                gNumPrizes++;
            }
            if (!predicted && gEarningsTable.aHoleRule[i].nBio != -1) {
                EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aHoleRule[i].nBio].szName,
                                         gEarningsTable.aBio[gEarningsTable.aHoleRule[i].nBio].nValue);
            }
        }
    }

    for (i = GM_GetCurrentHoleIndex() + 1; i < 18; i++) {
        gPlayers[PlayerID].strokes[i] = 0;
        gPlayers[PlayerID].putts[i] = 0;
    }
    if (predicted) {
        gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]--;
        gPlayers[PlayerID].putts[GM_GetCurrentHoleIndex()]--;
    }
}

// Finds what the round so far earns under the game rules: awards in gGameAwards, money in gGamePrizes.
// After a hole only the rules with bEachHole are tested, once the game is over only the others.
// predicted is as in EarningsManager_GetEndOfHoleBonus.
void EarningsManager_GetEndOfGameBonus(int PlayerID, u8 predicted, u8 bGameIsOver) {
    u8 replaceBonus;
    u8 ignoreBonus;
    u8 isMidRound;
    int i;
    s32 nValue;
    int j;
    int newBonusIndex;
    int newTrophyIndex;
    int gameBonusID[EARNINGS_MAX_RESULTS];
    int trophyID[EARNINGS_MAX_RESULTS];
    int fairwaysHit;
    int par45count;

    gNumPrizes = 0;
    gNumAwards = 0;
    if (gSession.uFlags & SESSION_DEMO_SETUP) return;
    if (!GM_Earnings_AwardShotBonusToUser(PlayerID)) return;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return;

    // The holes still to come must not count as played. They go back to 0 at the end.
    for (i = GM_GetCurrentHoleIndex() + 1; i < 18; i++) {
        gPlayers[PlayerID].strokes[i] = HOLE_NOT_FINISHED;
        gPlayers[PlayerID].putts[i] = HOLE_NOT_FINISHED;
    }
    if (predicted) {
        gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]++;
        gPlayers[PlayerID].putts[GM_GetCurrentHoleIndex()]++;
    }
    isMidRound = !bGameIsOver && (!GM_FullRoundOfGolf() || GM_GetCurrentHoleIndex() != 17);

    for (i = 0; i < NUM_GAME_RULES; i++) {
        if (gEarningsTable.aGameRule[i].bEachHole && bGameIsOver) continue;
        if (!gEarningsTable.aGameRule[i].bEachHole && !bGameIsOver) continue;
        if (!gEarningsTable.aGameRule[i].bEnabled) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aGameRule[i].uModes, GM_GetModeType())) continue;
        if (PlayNow_IsChallengeRunning() && !GameMode4_IsEventRunning()
            && !EarningsManager_TestBit(gEarningsTable.aGameRule[i].uModes, GM_PlayNow_mode)) continue;
        if (!gEarningsTable.aGameRule[i].bMidRound && isMidRound) continue;
        if (gEarningsTable.aGameRule[i].aToPar[0] != 0 &&
            gEarningsTable.aGameRule[i].aToPar[0]
                    > GameAnalysis_CountTotalHoleScores(PlayerID, RELATIVESCORE_PAR)) continue;
        if (gEarningsTable.aGameRule[i].aToPar[1] != 0 &&
            gEarningsTable.aGameRule[i].aToPar[1]
                    > GameAnalysis_CountTotalHoleScores(PlayerID, RELATIVESCORE_BIRDIE)) continue;
        if (gEarningsTable.aGameRule[i].aToPar[2] != 0 &&
            gEarningsTable.aGameRule[i].aToPar[2]
                    > GameAnalysis_CountTotalHoleScores(PlayerID, RELATIVESCORE_EAGLE)) continue;
        if (gEarningsTable.aGameRule[i].aToPar[3] != 0 &&
            gEarningsTable.aGameRule[i].aToPar[3]
                    > GameAnalysis_CountTotalHoleScores(PlayerID, RELATIVESCORE_ALBATROSS)) continue;
        if (gEarningsTable.aGameRule[i].aToPar[4] != 0 &&
            gEarningsTable.aGameRule[i].aToPar[4]
                    > GameAnalysis_CountTotalHoleScores(PlayerID, RELATIVESCORE_HOLE_IN_ONE)) continue;
        if (gEarningsTable.aGameRule[i].aRun[0] != 0 &&
            gEarningsTable.aGameRule[i].aRun[0]
                    > GameAnalysis_CountStreakHoleScores(PlayerID, RELATIVESCORE_PAR)) continue;
        if (gEarningsTable.aGameRule[i].aRun[1] != 0 &&
            gEarningsTable.aGameRule[i].aRun[1]
                    > GameAnalysis_CountStreakHoleScores(PlayerID, RELATIVESCORE_BIRDIE)) continue;
        if (gEarningsTable.aGameRule[i].aRun[2] != 0 &&
            gEarningsTable.aGameRule[i].aRun[2]
                    > GameAnalysis_CountStreakHoleScores(PlayerID, RELATIVESCORE_EAGLE)) continue;
        if (gEarningsTable.aGameRule[i].aRun[3] != 0 &&
            gEarningsTable.aGameRule[i].aRun[3]
                    > GameAnalysis_CountStreakHoleScores(PlayerID, RELATIVESCORE_ALBATROSS)) continue;
        if (gEarningsTable.aGameRule[i].aRun[4] != 0 &&
            gEarningsTable.aGameRule[i].aRun[4]
                    > GameAnalysis_CountStreakHoleScores(PlayerID, RELATIVESCORE_HOLE_IN_ONE)) continue;
        if (gEarningsTable.aGameRule[i].nFairways != 0) {
            fairwaysHit = gEarningsTable.aGameRule[i].nFairways;
            par45count = GM_CurrentCourseTotalPar4andPar5Holes();
            if (par45count < 10) continue;
            if (fairwaysHit > par45count) {
                fairwaysHit = par45count;
            }
            if (fairwaysHit > GameAnalysis_CountTotalFairways(PlayerID)) continue;
        }
        if (gEarningsTable.aGameRule[i].nGreensHit != 0 &&
            gEarningsTable.aGameRule[i].nGreensHit > GameAnalysis_CountTotalGIRs(PlayerID, 0)) continue;
        if (gEarningsTable.aGameRule[i].nFairwayRun != 0 &&
            gEarningsTable.aGameRule[i].nFairwayRun > GameAnalysis_CountStreakFairways(PlayerID)) continue;
        if (gEarningsTable.aGameRule[i].nGreenRun != 0 &&
            gEarningsTable.aGameRule[i].nGreenRun > GameAnalysis_CountStreakGIRs(PlayerID)) continue;
        if (gEarningsTable.aGameRule[i].nPutts != 0 &&
            gEarningsTable.aGameRule[i].nPutts > GameAnalysis_CountTotalPutts(PlayerID)) continue;
        if (gEarningsTable.aGameRule[i].nMaxStrokes != 0 &&
            gEarningsTable.aGameRule[i].nMaxStrokes < GM_GetPlayerRoundStrokes(PlayerID)) continue;
        if (gEarningsTable.aGameRule[i].nKind != 0) {
            if (gEarningsTable.aGameRule[i].nKind == BONUSKIND_EAGLE_EVERY_PAR5
                && !GM_Earnings_CheckEagleEveryPar5(PlayerID, predicted)) continue;
            if (gEarningsTable.aGameRule[i].nKind == BONUSKIND_WIN_ALL_TOURNAMENTS
                && !GM_Earnings_CheckWinAllTournaments(PlayerID, predicted)) continue;
            if (gEarningsTable.aGameRule[i].nKind == BONUSKIND_NEVER) continue;
            if (gEarningsTable.aGameRule[i].nKind == BONUSKIND_FIRST_TOURNAMENT_WIN
                && !GM_Earnings_CheckFirstTournamentWin(PlayerID, predicted)) continue;
            if (gEarningsTable.aGameRule[i].nKind == BONUSKIND_NO_BOGEYS
                && GameAnalysis_CountBogeysOrWorse(PlayerID) != 0) continue;
            if (gEarningsTable.aGameRule[i].nKind == BONUSKIND_UNDER_PAR
                && GM_GetCurrentCourseTotalPar(0) <= GM_GetPlayerRoundStrokes(PlayerID)) continue;
        }
        if (gEarningsTable.aGameRule[i].nAward >= SAVE_NUM_GAME_AWARDS &&
            gEarningsTable.aGameRule[i].nAward <= SAVE_NUM_AWARDS - 1 &&
            (predicted
             || !EarningsManager_CheckTrackingTigerStats(PlayerID,
                                                         gEarningsTable.aGameRule[i].nAward))) continue;
        if (gEarningsTable.aGameRule[i].nAward == AWARD_FULL_PROGRESS &&
            GM_GetGameProgress(&gpSaveData[PlayerID]) < 100.0f) continue;

        if (gEarningsTable.aGameRule[i].nAward != AWARD_MONEY_PRIZE) {
            if (!GM_Earnings_AwardThisTrophyBallToUser(PlayerID,
                                                       gEarningsTable.aGameRule[i].nAward)) continue;
            replaceBonus = 0;
            ignoreBonus = 0;
            newTrophyIndex = gNumAwards;
            if (gEarningsTable.aGameRule[i].nId != 0) {
                for (j = 0; j < gNumAwards; j++) {
                    if (gEarningsTable.aGameRule[i].nId == trophyID[j]) {
                        if (gEarningsTable.aGameRule[i].nValue > gGameAwardMoney[j]) {
                            newTrophyIndex = j;
                            replaceBonus = 1;
                        } else {
                            ignoreBonus = 1;
                        }
                    }
                }
            }
            if (ignoreBonus) continue;
            gGameAwards[newTrophyIndex] = gEarningsTable.aGameRule[i].nAward;
            gGameAwardMoney[newTrophyIndex] = gEarningsTable.aGameRule[i].nValue;
            trophyID[newTrophyIndex] = gEarningsTable.aGameRule[i].nId;
            if (!replaceBonus) {
                gNumAwards++;
            }
            if (!predicted && gEarningsTable.aGameRule[i].nBio != -1) {
                EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aGameRule[i].nBio].szName,
                                         gEarningsTable.aBio[gEarningsTable.aGameRule[i].nBio].nValue);
            }
        } else {
            nValue = gEarningsTable.aGameRule[i].nValue;
            if (nValue == 0) continue;
            replaceBonus = 0;
            ignoreBonus = 0;
            newBonusIndex = gNumPrizes;
            if (gEarningsTable.aGameRule[i].nId != 0) {
                for (j = 0; j < gNumPrizes; j++) {
                    if (gEarningsTable.aGameRule[i].nId == gameBonusID[j]) {
                        if (gEarningsTable.aGameRule[i].nValue > gGamePrizeBases[j]) {
                            newBonusIndex = j;
                            replaceBonus = 1;
                        } else {
                            ignoreBonus = 1;
                        }
                    }
                }
            }
            if (ignoreBonus) continue;
            gGamePrizeBases[newBonusIndex] = nValue;
            gameBonusID[newBonusIndex] = gEarningsTable.aGameRule[i].nId;
            gGamePrizes[newBonusIndex] = GM_Earnings_ComputeBonusModifiers(
                    gGamePrizeBases[newBonusIndex], PlayerID,
                    EarningsManager_TestBit(gEarningsTable.aGameRule[i].uMults, BONUSMULT_COURSE),
                    EarningsManager_TestBit(gEarningsTable.aGameRule[i].uMults, BONUSMULT_TEE),
                    EarningsManager_TestBit(gEarningsTable.aGameRule[i].uMults, BONUSMULT_PINSET),
                    &gPrizeBreakdowns[newBonusIndex]);
            if (EarningsManager_TestBit(gEarningsTable.aGameRule[i].uMults, BONUSMULT_TOURCARD)) {
                gGamePrizes[newBonusIndex] = GM_Earnings_ComputeTOURCardModifiers(
                        gGamePrizes[newBonusIndex], PlayerID, &gPrizeBreakdowns[newBonusIndex]);
            }
            gGamePrizeMsgs[newBonusIndex] = gEarningsTable.aGameRule[i].nPrizeMessage;
            if (!replaceBonus) {
                gNumPrizes++;
            }
            if (!predicted && gEarningsTable.aGameRule[i].nBio != -1) {
                EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aGameRule[i].nBio].szName,
                                         gEarningsTable.aBio[gEarningsTable.aGameRule[i].nBio].nValue);
            }
        }
    }

    for (i = GM_GetCurrentHoleIndex() + 1; i < 18; i++) {
        gPlayers[PlayerID].strokes[i] = 0;
        gPlayers[PlayerID].putts[i] = 0;
    }
    if (predicted) {
        gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]--;
        gPlayers[PlayerID].putts[GM_GetCurrentHoleIndex()]--;
    }
}

// Whether the player's profile has an eagle on every par 5 but Penguin Falls's. With predicted, whether
// the strokes on this hole would make its eagle the last one missing.
static u8 GM_Earnings_CheckEagleEveryPar5(int PlayerID, u8 predicted) {
    int userID;
    u8 par5eagles;
    int i;
    int totalPar5Eagles;
    int missing;

    userID = gPlayers[PlayerID].PlayerID;
    if (!gpSaveData[userID].bActive) return 0;
    if (!predicted) {
        par5eagles = 1;
        for (i = 0; i < SAVE_NUM_FIRST_PAR5S; i++) {
            if (!UserInfo_GetPar5EagleStat(&gpSaveData[userID], PAR5STAT_EAGLED, i)) {
                par5eagles = 0;
            }
        }
        return par5eagles;
    }
    if (GM_GetHolePar(Game_GetCourse(), Game_GetCurHoleNum()) == 5 &&
        gPlayers[PlayerID].strokes[Game_GetCurHoleNum()]
                <= GM_GetHolePar(gpGame->nCurCourse, Game_GetCurHoleNum()) - 2) {
        totalPar5Eagles = 0;
        for (i = 0; i < SAVE_NUM_FIRST_PAR5S; i++) {
            if (UserInfo_GetPar5EagleStat(&gpSaveData[PlayerID], PAR5STAT_EAGLED, i)) {
                totalPar5Eagles++;
            }
        }
        if (totalPar5Eagles == SAVE_NUM_FIRST_PAR5S - 1) {
            missing = -1;
            switch (Game_GetCourse()) {
            case COURSE_PEBBLE:
                switch (Game_GetCurHoleNum() + 1) {
                case 2: missing = 0; break;
                case 6: missing = 1; break;
                case 14: missing = 2; break;
                case 18: missing = 3; break;
                }
                break;
            case COURSE_PRINCEVILLE:
                switch (Game_GetCurHoleNum() + 1) {
                case 2: missing = 4; break;
                case 4: missing = 5; break;
                case 10: missing = 6; break;
                case 15: missing = 7; break;
                }
                break;
            case COURSE_SAWGRASS:
                switch (Game_GetCurHoleNum() + 1) {
                case 2: missing = 8; break;
                case 9: missing = 9; break;
                case 11: missing = 10; break;
                case 16: missing = 11; break;
                }
                break;
            case COURSE_BLACK_ROCK_COVE:
                switch (Game_GetCurHoleNum() + 1) {
                case 2: missing = 12; break;
                case 9: missing = 13; break;
                case 13: missing = 14; break;
                case 18: missing = 15; break;
                }
                break;
            case COURSE_ROYAL_BIRKDALE:
                switch (Game_GetCurHoleNum() + 1) {
                case 6: missing = 16; break;
                case 15: missing = 17; break;
                case 17: missing = 18; break;
                }
                break;
            case COURSE_THE_HIGHLANDS:
                switch (Game_GetCurHoleNum() + 1) {
                case 2: missing = 19; break;
                case 6: missing = 20; break;
                case 11: missing = 21; break;
                case 18: missing = 22; break;
                }
                break;
            case COURSE_THE_PREDATOR:
                switch (Game_GetCurHoleNum() + 1) {
                case 4: missing = 23; break;
                case 6: missing = 24; break;
                case 12: missing = 25; break;
                case 16: missing = 26; break;
                }
                break;
            case COURSE_POPPY_HILLS:
                switch (Game_GetCurHoleNum() + 1) {
                case 4: missing = 31; break;
                case 9: missing = 32; break;
                case 10: missing = 33; break;
                case 12: missing = 34; break;
                case 18: missing = 35; break;
                }
                break;
            case COURSE_SCOTTSDALE:
                switch (Game_GetCurHoleNum() + 1) {
                case 3: missing = 36; break;
                case 13: missing = 37; break;
                case 15: missing = 38; break;
                }
                break;
            case COURSE_SAINTANDREWS:
                switch (Game_GetCurHoleNum() + 1) {
                case 5: missing = 39; break;
                case 14: missing = 40; break;
                }
                break;
            case COURSE_TORREY_PINES:
                switch (Game_GetCurHoleNum() + 1) {
                case 6: missing = 41; break;
                case 9: missing = 42; break;
                case 13: missing = 43; break;
                case 18: missing = 44; break;
                }
                break;
            case COURSE_SAHALEE:
                switch (Game_GetCurHoleNum() + 1) {
                case 2: missing = 45; break;
                case 6: missing = 46; break;
                case 11: missing = 47; break;
                }
                break;
            case COURSE_JAPAN:
                switch (Game_GetCurHoleNum() + 1) {
                case 1: missing = 48; break;
                case 6: missing = 49; break;
                case 7: missing = 50; break;
                case 11: missing = 51; break;
                case 15: missing = 52; break;
                }
                break;
            case COURSE_WALLABY_CREEK:
                switch (Game_GetCurHoleNum() + 1) {
                case 5: missing = 53; break;
                case 8: missing = 54; break;
                case 13: missing = 55; break;
                case 18: missing = 56; break;
                }
                break;
            case COURSE_KAPALUA:
                switch (Game_GetCurHoleNum() + 1) {
                case 5: missing = 57; break;
                case 9: missing = 58; break;
                case 15: missing = 59; break;
                case 18: missing = 60; break;
                }
                break;
            case COURSE_PINEHURST:
                switch (Game_GetCurHoleNum() + 1) {
                case 4: missing = 61; break;
                case 10: missing = 62; break;
                case 16: missing = 63; break;
                }
                break;
            case COURSE_BETHPAGE_BLACK:
                switch (Game_GetCurHoleNum() + 1) {
                case 4: missing = 64; break;
                case 7: missing = 65; break;
                case 13: missing = 66; break;
                }
                break;
            case COURSE_BAY_HILL:
                switch (Game_GetCurHoleNum() + 1) {
                case 4: missing = 67; break;
                case 6: missing = 68; break;
                case 12: missing = 69; break;
                case 16: missing = 70; break;
                }
                break;
            case COURSE_PENGUIN_FALLS:
                switch (Game_GetCurHoleNum() + 1) {
                case 1: missing = 71; break;
                case 7: missing = 72; break;
                case 10: missing = 73; break;
                case 18: missing = 74; break;
                }
                break;
            }
            if (missing >= 0 && !UserInfo_GetPar5EagleStat(&gpSaveData[PlayerID], PAR5STAT_EAGLED, missing)) {
                return 1;
            }
        }
    }
    return 0;
}

// Whether the player's profile has won every PGA TOUR tournament. With predicted the answer is always no: a
// putt is only ever one for the win in a round with other players, and the PGA TOUR's has none.
static u8 GM_Earnings_CheckWinAllTournaments(int PlayerID, u8 predicted) {
    SaveProfile* pProfile;
    int i;
    int tourncount;
    u8 finished;
    PlayerNumber_t userID;

    userID = gPlayers[PlayerID].PlayerID;
    if (!gpSaveData[userID].bActive) return 0;
    pProfile = &gpSaveData[userID];
    if (!predicted) {
        finished = 1;
        for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
            if (!pProfile->aTourWins[i].award.bWon) {
                finished = 0;
            }
        }
        return finished;
    }
    tourncount = 0;
    for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
        if (pProfile->aTourWins[i].award.bWon) {
            tourncount++;
        }
    }
    if (GM_GetModeType() == GM_PgaTour_mode && tourncount == PGA_NUM_TOURNAMENTS - 1 &&
        GameAnalysis_IsPuttForWin(PlayerID)) {
        return 1;
    }
    return 0;
}

// Whether the player's profile has won a PGA TOUR tournament. With predicted the answer is always no, as in
// GM_Earnings_CheckWinAllTournaments.
static u8 GM_Earnings_CheckFirstTournamentWin(int PlayerID, u8 predicted) {
    SaveProfile* pProfile;
    int i;
    u8 finished;
    PlayerNumber_t userID;

    userID = gPlayers[PlayerID].PlayerID;
    if (!gpSaveData[userID].bActive) return 0;
    pProfile = &gpSaveData[userID];
    if (!predicted) {
        finished = 0;
        for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
            if (pProfile->aTourWins[i].award.bWon) {
                finished = 1;
            }
        }
        return finished;
    }
    if (GM_GetModeType() == GM_PgaTour_mode && GameAnalysis_IsPuttForWin(PlayerID)) return 1;
    return 0;
}

// A prize with the bonuses asked for: for the course, the player's tee set and the hole's pin set. The
// prize, each bonus and the total are rounded to $25. Given a tracking, it gets how the total is made up.
// 0 when the round allows mulligans.
s32 GM_Earnings_ComputeBonusModifiers(s32 bonus, int PlayerID, u8 course, u8 tee, u8 pin,
                                       CourseMoneyTracking* tracking) {
    s32 modBonus;
    f32 courseMod;
    f32 teeMod;
    f32 pinMod;
    f32 courseBonus;
    f32 teeBonus;
    f32 pinBonus;
    s32 total;

    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    teeMod = 1.0f;
    pinMod = teeMod;
    courseMod = GM_Earnings_GetCourseModifier();
    switch (gSession.nTeeSet[PlayerID]) {
    case 0:
        teeMod = (f32)gEarningsTable.aMult[EARN_MULT_TEE + 2] / 100.0f;
        break;
    case 1:
        teeMod = (f32)gEarningsTable.aMult[EARN_MULT_TEE + 1] / 100.0f;
        break;
    case 2:
        teeMod = (f32)gEarningsTable.aMult[EARN_MULT_TEE + 0] / 100.0f;
        break;
    case 3:
        teeMod = 1.0f;
        break;
    }
    switch (gpGame->nPinSet[GM_GetCurrentHoleIndex()]) {
    case 0:
        pinMod = (f32)gEarningsTable.aMult[EARN_MULT_PINSET + 0] / 100.0f;
        break;
    case 1:
        pinMod = (f32)gEarningsTable.aMult[EARN_MULT_PINSET + 1] / 100.0f;
        break;
    case 2:
        pinMod = (f32)gEarningsTable.aMult[EARN_MULT_PINSET + 2] / 100.0f;
        break;
    case 3:
        pinMod = (f32)gEarningsTable.aMult[EARN_MULT_PINSET + 3] / 100.0f;
        break;
    }
    modBonus = roundToNearest25(bonus);
    if (course) {
        courseBonus = (f32)modBonus * courseMod - (f32)modBonus;
    } else {
        courseBonus = 0.0f;
    }
    if (tee) {
        teeBonus = (f32)modBonus * teeMod - (f32)modBonus;
    } else {
        teeBonus = 0.0f;
    }
    if (pin) {
        pinBonus = (f32)modBonus * pinMod - (f32)modBonus;
    } else {
        pinBonus = 0.0f;
    }
    courseBonus = roundToNearest25((s32)courseBonus);
    teeBonus = roundToNearest25((s32)teeBonus);
    pinBonus = roundToNearest25((s32)pinBonus);
    total = modBonus + (courseBonus + teeBonus + pinBonus);
    if (total < 0) {
        total = 0;
    }
    total = (s32)((12.5f + (f32)total) / 25.0f) * 25;
    if (tracking != NULL) {
        tracking->totalMoneyThisCourse = total;
        tracking->baseMoneyThisCourse = modBonus;
        tracking->totalBonusMoneyThisCourse = total;
        tracking->courseModMoneyThisCourse = (s32)courseBonus;
        tracking->pinModMoneyThisCourse = (s32)pinBonus;
        tracking->teeModMoneyThisCourse = (s32)teeBonus;
    }
    return total;
}

// What the course multiplies a prize by: 1 for a course without a multiplier. COURSE_SKILLZ has one for
// each of its three holes.
f32 GM_Earnings_GetCourseModifier(void) {
    f32 courseMod;

    courseMod = 1.0f;
    switch (gpGame->nCurCourse) {
    case COURSE_PEBBLE:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 0];
        break;
    case COURSE_SAWGRASS:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 1];
        break;
    case COURSE_PRINCEVILLE:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 2];
        break;
    case COURSE_ROYAL_BIRKDALE:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 3];
        break;
    case COURSE_SPYGLASS_HILL:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 4];
        break;
    case COURSE_POPPY_HILLS:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 5];
        break;
    case COURSE_SCOTTSDALE:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 6];
        break;
    case COURSE_SAINTANDREWS:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 7];
        break;
    case COURSE_TORREY_PINES:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 8];
        break;
    case COURSE_BLACK_ROCK_COVE:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 9];
        break;
    case COURSE_THE_HIGHLANDS:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 10];
        break;
    case COURSE_THE_PREDATOR:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 11];
        break;
    case COURSE_TIGERS_DREAM_18:
        courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 12];
        break;
    case COURSE_SKILLZ:
        if (Game_GetCurHoleNum() == 0) {
            courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 13];
        }
        if (Game_GetCurHoleNum() == 1) {
            courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 14];
        }
        if (Game_GetCurHoleNum() == 2) {
            courseMod = gEarningsTable.aMult[EARN_MULT_COURSE + 15];
        }
        break;
    }
    return courseMod;
}

// A prize with the bonus for the TOUR card in the player's profile, rounded to $25. Given a tracking, it
// gets the total and the bonus. 0 when the round allows mulligans.
int GM_Earnings_ComputeTOURCardModifiers(int bonus, int PlayerID, CourseMoneyTracking* tracking) {
    f32 tourMod;
    s32 modBonus;

    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    tourMod = 1.0f;
    if (gpSaveData[gPlayers[PlayerID].PlayerID].bActive) {
        switch (gpSaveData[gPlayers[PlayerID].PlayerID].nTourCardLevel) {
        case 0:
        case 1:
            tourMod = (f32)gEarningsTable.aMult[EARN_MULT_TOUR + 0] / 100.0f;
            break;
        case 2:
            tourMod = (f32)gEarningsTable.aMult[EARN_MULT_TOUR + 1] / 100.0f;
            break;
        case 3:
            tourMod = (f32)gEarningsTable.aMult[EARN_MULT_TOUR + 2] / 100.0f;
            break;
        case 4:
            tourMod = (f32)gEarningsTable.aMult[EARN_MULT_TOUR + 3] / 100.0f;
            break;
        case 5:
            tourMod = (f32)gEarningsTable.aMult[EARN_MULT_TOUR + 4] / 100.0f;
            break;
        case 6:
            tourMod = (f32)gEarningsTable.aMult[EARN_MULT_TOUR + 5] / 100.0f;
            break;
        }
    }
    modBonus = (s32)((f32)bonus * tourMod);
    modBonus = (s32)((12.5f + (f32)modBonus) / 25.0f) * 25;
    if (tracking != NULL) {
        tracking->totalMoneyThisCourse = modBonus;
        tracking->totalBonusMoneyThisCourse = modBonus;
        tracking->tourCardMoneyThisCourse = modBonus - bonus;
    }
    return modBonus;
}

// Whether the player can earn bonuses: a human with an active profile, in a round without mulligans.
static u8 GM_Earnings_AwardShotBonusToUser(int PlayerID) {
    if (PLR_IsAIPlayer(PlayerID)) return 0;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    if (gpSaveData[gPlayers[PlayerID].PlayerID].bActive != 1) return 0;
    return 1;
}

// Gives the winner a trophy ball their profile does not have yet, and answers whether it did. Five of the
// balls keep the shot's replay too, if one was recorded: the rules of the 'ERN ' data decide what they are
// given for.
u8 GM_Earnings_AwardTrophyBall(int winner, TrophyBall_t ball) {
    PlayerNumber_t userID;
    int saveReplayIndex;

    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    if (GM_Earnings_AwardThisTrophyBallToUser(winner, ball)) {
        userID = gPlayers[winner].PlayerID;
        if (gpSaveData[userID].bActive != 1) return 0;
        GM_Earnings_GiveAwardToUser(winner, &gpSaveData[userID].aAward[ball]);
        gpSaveData[userID].bChanged = 1;
        saveReplayIndex = SAVE_NUM_TROPHY_REPLAYS;
        if (ball == 0) {
            saveReplayIndex = 0;
        } else if (ball == 6) {
            saveReplayIndex = 1;
        } else if (ball == 9) {
            saveReplayIndex = 2;
        } else if (ball == 3) {
            saveReplayIndex = 3;
        } else if (ball == 13) {
            saveReplayIndex = 4;
        }
        if (saveReplayIndex != SAVE_NUM_TROPHY_REPLAYS && gReplayData.bShotSaved) {
            Mem_cpy(&gpSaveData[userID].aReplay[saveReplayIndex], &gReplayData,
                    sizeof(gpSaveData->aReplay[0]));
        }
        return 1;
    }
    return 0;
}

// How many trophy balls the shot earns under the shot rules, its ball being where ball is.
s32 EarningsManager_GetEndOfShotTrophyBall(int PlayerID, PhysicsBall_t* ball, u8 predicted) {
    EarningsManager_GetEndOfShotBonus(PlayerID, ball, predicted);
    return EarningsManager_GetNumTrophies();
}

// How many trophy balls the hole earns under the hole rules. ball is not used.
s32 EarningsManager_GetEndOfHoleTrophyBall(int PlayerID, PhysicsBall_t* ball, u8 predicted) {
    EarningsManager_GetEndOfHoleBonus(PlayerID, predicted);
    return EarningsManager_GetNumTrophies();
}

// Whether the player can still win a trophy ball: a human with an active profile that does not have it, in a
// round without mulligans.
static u8 GM_Earnings_AwardThisTrophyBallToUser(int PlayerID, TrophyBall_t trophy) {
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    if (trophy == AWARD_MONEY_PRIZE) return 0;
    if (PLR_IsAIPlayer(PlayerID)) return 0;
    if (gpSaveData[gPlayers[PlayerID].PlayerID].bActive != 1) return 0;
    return gpSaveData[gPlayers[PlayerID].PlayerID].aAward[trophy].bWon != 1;
}

// Marks an award in the player's profile as won today, and answers whether it was new. It does nothing for a
// CPU player, without an active profile or in a round with mulligans.
u8 GM_Earnings_GiveAwardToUser(PlayerNumber_t PlayerID, Award* pAward) {
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    if (PLR_IsAIPlayer(PlayerID)) return 0;
    if (gpSaveData[gPlayers[PlayerID].PlayerID].bActive != 1) return 0;
    if (pAward->bWon) return 0;
    pAward->bWon = 1;
    pAward->nDate = CalDate_GetToday();
    return 1;
}

// Offers a shot to the longest drive records, if it was played off the tee box of a par 4 or 5 and stayed in
// bounds: with setrecord it is entered in them. Lists the place it takes in gShotRecordResults and answers
// how many it listed. With firstPlaceOnly only a new best is listed.
int HighScoreRecords_GetEndOfShotRecord(int PlayerID, PhysicsBall_t* ball, int setrecord, u8 predicted,
                                        u8 firstPlaceOnly) {
    char userName[32];
    int userID;
    f32 hitDist;
    f32 x;
    f32 y;
    int par;
    u32 initialLie;
    int recordset;

    gNumRecordHits = 0;
    if (gSession.uFlags & SESSION_DEMO_SETUP) return 0;
    if (PLR_IsAIPlayer(PlayerID)) return 0;
    if (GM_GetModeType() == GM_StrokePoints_mode || GM_Currently_SkillZoneMode()
        || GM_GetModeType() == GM_LongDrive_mode || GM_GetModeType() == GM_LongDriveRace_mode) return 0;
    if (gpGame->bRandom18) return 0;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    userID = gPlayers[PlayerID].PlayerID;
    if (!gpSaveData[userID].bActive) return 0;
    if (!gFEState.bLoaded[userID]) {
        sprintf(userName, "User %d", userID + 1);
    } else {
        strcpy(userName, gpSaveData[userID].szName);
    }
    if (predicted) {
        gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]++;
    }
    x = ball->location[0] - gPlayers[PlayerID].Pos[0];
    y = ball->location[2] - gPlayers[PlayerID].Pos[2];
    hitDist = Math_Sqrt(x * x + y * y);
    if (ball->pTerrainData == NULL) {
        if (predicted) {
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]--;
        }
        return 0;
    }
    par = GM_GetCurrentHolePar();
    initialLie = gSurfaceTypes[ball->initialSurfaceID].lieID;
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_LONGEST_DRIVE) && (par == 4 || par == 5)
        && initialLie == SURFCLASS_TEE_e && !GM_IsBallOOB(PlayerID, ball)) {
        recordset = HighScoreRecords_CheckRecord(RECORD_LONGEST_DRIVE, (s32)hitDist,
                                                 setrecord, userName, PlayerID);
        if ((firstPlaceOnly
             && (recordset == RECORD_PLACE_COURSE_BEST || recordset == RECORD_PLACE_ALL_TIME_BEST))
            || (!firstPlaceOnly && recordset != RECORD_PLACE_NONE)) {
            gShotRecordResults[gNumRecordHits] = recordset;
            gShotRecordKinds[gNumRecordHits] = RECORD_LONGEST_DRIVE;
            gNumRecordHits++;
        }
    }
    if (predicted) {
        gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]--;
    }
    return gNumRecordHits;
}

// Offers a putt to the longest putt records as HighScoreRecords_GetEndOfShotRecord does a drive, listing its
// place in gHoleRecordResults.
int HighScoreRecords_GetEndOfHoleRecord(int PlayerID, PhysicsBall_t* ball, int setrecord, u8 predicted,
                                        u8 firstPlaceOnly) {
    char userName[32];
    int userID;
    f32 hitDist;
    f32 x;
    f32 y;
    int recordset;

    gNumRecordHits = 0;
    if (gSession.uFlags & SESSION_DEMO_SETUP) return 0;
    if (PLR_IsAIPlayer(PlayerID)) return 0;
    if (GM_GetModeType() == GM_StrokePoints_mode || GM_Currently_SkillZoneMode()
        || GM_GetModeType() == GM_LongDrive_mode || GM_GetModeType() == GM_LongDriveRace_mode) return 0;
    if (gpGame->bRandom18) return 0;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    userID = gPlayers[PlayerID].PlayerID;
    if (!gpSaveData[userID].bActive) return 0;
    if (!gFEState.bLoaded[userID]) {
        sprintf(userName, "User %d", userID + 1);
    } else {
        strcpy(userName, gpSaveData[userID].szName);
    }
    if (predicted) {
        gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]++;
    }
    x = ball->location[0] - gPlayers[PlayerID].Pos[0];
    y = ball->location[2] - gPlayers[PlayerID].Pos[2];
    hitDist = Math_Sqrt(x * x + y * y);
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_LONGEST_PUTT)
        && gPlayers[PlayerID].club == CLUB_PUTTER_e) {
        recordset = HighScoreRecords_CheckRecord(RECORD_LONGEST_PUTT, (s32)(3.0f * hitDist),    // in feet
                                                 setrecord, userName, PlayerID);
        if ((firstPlaceOnly
             && (recordset == RECORD_PLACE_COURSE_BEST || recordset == RECORD_PLACE_ALL_TIME_BEST))
            || (!firstPlaceOnly && recordset != RECORD_PLACE_NONE)) {
            gHoleRecordResults[gNumRecordHits] = recordset;
            gHoleRecordKinds[gNumRecordHits] = RECORD_LONGEST_PUTT;
            gNumRecordHits++;
        }
    }
    if (predicted) {
        gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]--;
    }
    return gNumRecordHits;
}

// Offers the finished round to the records, listing the places it takes in gGameRecordResults: a long-drive
// contest and a target game to their own, a full round scored by strokes to the strokes, greens, fairways,
// birdies, eagles and putts, unless it is Random 18 or played in GM_StrokePoints_mode. Parameters and answer
// as HighScoreRecords_GetEndOfShotRecord.
static int HighScoreRecords_GetEndOfGameRecord(int PlayerID, int setrecord, u8 predicted,
                                               u8 firstPlaceOnly) {
    char userName[32];
    int userID;
    int recordset;
    int totalscore;
    int totalbirdies;
    int j;
    int totaleagles;
    int totalputts;

    gNumRecordHits = 0;
    if (gSession.uFlags & SESSION_DEMO_SETUP) return 0;
    if (PLR_IsAIPlayer(PlayerID)) return 0;
    if (GM_GetModeType() == GM_StrokePoints_mode) return 0;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    userID = gPlayers[PlayerID].PlayerID;
    if (!gpSaveData[userID].bActive) return 0;
    if (!gFEState.bLoaded[userID]) {
        sprintf(userName, "User %d", userID + 1);
    } else {
        strcpy(userName, gpSaveData[userID].szName);
    }
    if (GM_GetModeType() == GM_LongDrive_mode) {
        if (HighScoreRecords_CheckRecordGameSetting(RECORD_LONG_DRIVE)) {
            recordset = HighScoreRecords_CheckRecord(RECORD_LONG_DRIVE, gPlayers[PlayerID].nDriveScore,
                                                     setrecord, userName, PlayerID);
            if ((firstPlaceOnly
                 && (recordset == RECORD_PLACE_COURSE_BEST || recordset == RECORD_PLACE_ALL_TIME_BEST))
                || (!firstPlaceOnly && recordset != RECORD_PLACE_NONE)) {
                gGameRecordResults[gNumRecordHits] = recordset;
                gGameRecordKinds[gNumRecordHits] = RECORD_LONG_DRIVE;
                gNumRecordHits++;
            }
        }
        return gNumRecordHits;
    }
    if (GM_Currently_SkillZoneMode()) {
        if (HighScoreRecords_CheckRecordGameSetting(RECORD_SKILLZONE)) {
            recordset = HighScoreRecords_CheckRecord(RECORD_SKILLZONE, gPlayers[PlayerID].totalMoney,
                                                     setrecord, userName, PlayerID);
            if ((firstPlaceOnly
                 && (recordset == RECORD_PLACE_COURSE_BEST || recordset == RECORD_PLACE_ALL_TIME_BEST))
                || (!firstPlaceOnly && recordset != RECORD_PLACE_NONE)) {
                gGameRecordResults[gNumRecordHits] = recordset;
                gGameRecordKinds[gNumRecordHits] = RECORD_SKILLZONE;
                gNumRecordHits++;
            }
        }
        return gNumRecordHits;
    }
    if (gpGame->bRandom18) return 0;
    if (predicted) {
        gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]++;
    }
    totalscore = GM_GetPlayerRoundStrokes(PlayerID);
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_LOW_ROUND)) {
        recordset = HighScoreRecords_CheckRecord(RECORD_LOW_ROUND, totalscore, setrecord, userName, PlayerID);
        if ((firstPlaceOnly
             && (recordset == RECORD_PLACE_COURSE_BEST || recordset == RECORD_PLACE_ALL_TIME_BEST))
            || (!firstPlaceOnly && recordset != RECORD_PLACE_NONE)) {
            gGameRecordResults[gNumRecordHits] = recordset;
            gGameRecordKinds[gNumRecordHits] = RECORD_LOW_ROUND;
            gNumRecordHits++;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_GREENS)) {
        recordset = HighScoreRecords_CheckRecord(RECORD_GREENS, GameAnalysis_CountTotalGIRs(PlayerID, 0),
                                                 setrecord, userName, PlayerID);
        if ((firstPlaceOnly
             && (recordset == RECORD_PLACE_COURSE_BEST || recordset == RECORD_PLACE_ALL_TIME_BEST))
            || (!firstPlaceOnly && recordset != RECORD_PLACE_NONE)) {
            gGameRecordResults[gNumRecordHits] = recordset;
            gGameRecordKinds[gNumRecordHits] = RECORD_GREENS;
            gNumRecordHits++;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_FAIRWAYS)) {
        recordset = HighScoreRecords_CheckRecord(RECORD_FAIRWAYS, GameAnalysis_CountTotalFairways(PlayerID),
                                                 setrecord, userName, PlayerID);
        if ((firstPlaceOnly
             && (recordset == RECORD_PLACE_COURSE_BEST || recordset == RECORD_PLACE_ALL_TIME_BEST))
            || (!firstPlaceOnly && recordset != RECORD_PLACE_NONE)) {
            gGameRecordResults[gNumRecordHits] = recordset;
            gGameRecordKinds[gNumRecordHits] = RECORD_FAIRWAYS;
            gNumRecordHits++;
        }
    }
    totalbirdies = 0;
    for (j = 0; j < 18; j++) {
        if (gPlayers[PlayerID].strokes[j] <= GM_GetHoleIndexPar(j) - 1) {
            totalbirdies++;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_BIRDIES)) {
        recordset = HighScoreRecords_CheckRecord(RECORD_BIRDIES, totalbirdies, setrecord, userName, PlayerID);
        if ((firstPlaceOnly
             && (recordset == RECORD_PLACE_COURSE_BEST || recordset == RECORD_PLACE_ALL_TIME_BEST))
            || (!firstPlaceOnly && recordset != RECORD_PLACE_NONE)) {
            gGameRecordResults[gNumRecordHits] = recordset;
            gGameRecordKinds[gNumRecordHits] = RECORD_BIRDIES;
            gNumRecordHits++;
        }
    }
    totaleagles = 0;
    for (j = 0; j < 18; j++) {
        if (gPlayers[PlayerID].strokes[j] < GM_GetHoleIndexPar(j) - 1) {
            totaleagles++;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_EAGLES)) {
        recordset = HighScoreRecords_CheckRecord(RECORD_EAGLES, totaleagles, setrecord, userName, PlayerID);
        if ((firstPlaceOnly
             && (recordset == RECORD_PLACE_COURSE_BEST || recordset == RECORD_PLACE_ALL_TIME_BEST))
            || (!firstPlaceOnly && recordset != RECORD_PLACE_NONE)) {
            gGameRecordResults[gNumRecordHits] = recordset;
            gGameRecordKinds[gNumRecordHits] = RECORD_EAGLES;
            gNumRecordHits++;
        }
    }
    totalputts = 0;
    for (j = 0; j < 18; j++) {
        totalputts += gPlayers[PlayerID].putts[j];
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_FEWEST_PUTTS)) {
        recordset = HighScoreRecords_CheckRecord(RECORD_FEWEST_PUTTS, totalputts,
                                                 setrecord, userName, PlayerID);
        if ((firstPlaceOnly
             && (recordset == RECORD_PLACE_COURSE_BEST || recordset == RECORD_PLACE_ALL_TIME_BEST))
            || (!firstPlaceOnly && recordset != RECORD_PLACE_NONE)) {
            gGameRecordResults[gNumRecordHits] = recordset;
            gGameRecordKinds[gNumRecordHits] = RECORD_FEWEST_PUTTS;
            gNumRecordHits++;
        }
    }
    if (predicted) {
        gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]--;
    }
    return gNumRecordHits;
}

// Whether a result is already among the best of a course's records, under the same name. Not in a
// custom round.
u8 HighScoreRecords_RecordExist(int recordType, int recordData, const char* username, int courseID) {
    GLOBAL_RECORD_t* pRec;
    int place;

    if (gpGame->bCustomRound) return 0;
    for (place = 0; place < RECORD_NUM_PLACES; place++) {
        pRec = &gSession.aCourseRecord[courseID].aRecord[recordType][place];
        if (pRec->nValue == recordData && strcmp(pRec->szName, username) == 0) {
            return 1;
        }
    }
    for (place = 0; place < RECORD_NUM_PLACES; place++) {
        pRec = &gSession.aCourseRecord[courseID].aRecord[recordType][place];
        if (pRec->nValue == recordData && strcmp(pRec->szName, username) == 0) {
            return 1;
        }
    }
    return 0;
}

// Whether a result is already among the best of a target game's records on a hole, under the same name.
// recordType is an HSR_SkillzoneRecord_t.
u8 HighScoreRecords_SkillZoneRecordExist(int recordType, int recordData, const char* username, int hole) {
    GLOBAL_RECORD_t* pRec;
    int place;

    for (place = 0; place < RECORD_NUM_PLACES; place++) {
        pRec = &gSession.aSkillZoneRecords[hole][recordType][place];
        if (pRec->nValue == recordData && strcmp(pRec->szName, username) == 0) {
            return 1;
        }
    }
    return 0;
}

// Whether a result is already among the best of a long-drive contest's records on a hole, under the same
// name. recordType is a LongDriveVariant.
u8 HighScoreRecords_LongDriveRecordExist(int recordType, int recordData, const char* username, int hole) {
    GLOBAL_RECORD_t* pRec;
    int place;

    for (place = 0; place < RECORD_NUM_PLACES; place++) {
        pRec = &gSession.aLongDriveRecords[hole][recordType][place];
        if (pRec->nValue == recordData && strcmp(pRec->szName, username) == 0) {
            return 1;
        }
    }
    return 0;
}

// Whether a result is at least as good as a record. Of strokes and putts the fewer are the better.
static u8 HighScoreRecords_IsEqualOrBetter(int recordType, int newRecord, int oldRecord) {
    switch (recordType) {
    case RECORD_LOW_ROUND:
    case RECORD_FEWEST_PUTTS:
        return newRecord <= oldRecord;
    case RECORD_LONGEST_DRIVE:
    case RECORD_LONGEST_PUTT:
    case RECORD_GREENS:
    case RECORD_FAIRWAYS:
    case RECORD_EAGLES:
    case RECORD_BIRDIES:
    case RECORD_SKILLZONE:
    case RECORD_LONG_DRIVE:
        return oldRecord <= newRecord;
    }
    return 0;
}

// Which of a target game hole's record tables are the game mode's, SZ_RECORDS_NONE if it has none.
static HSR_SkillzoneRecord_t HighScoreRecords_GetSkillZoneRecordType(s32 mode) {
    switch (mode) {
    case GM_SkillZoneTarget_mode:
        return SZ_RECORDS_TARGET;
    case GM_SkillZoneTargetToTarget_mode:
        return SZ_RECORDS_TARGET_TO_TARGET;
    case GM_SkillZoneTimed_mode:
        return SZ_RECORDS_TIMED;
    default:
        return SZ_RECORDS_NONE;
    }
}

// Which of a hole's long-drive record tables (aLongDriveRecords's second index) the contest's variant uses:
// RECORD_NUM_LONG_DRIVE_TYPES if none.
static s32 Earnings_GetLongDriveRecordType(s32 nVariant) {
    switch (nVariant) {
    case LONGDRIVE_VARIANT_TOTAL:
        return LONGDRIVE_VARIANT_TOTAL;
    case LONGDRIVE_VARIANT_BEST:
        return LONGDRIVE_VARIANT_BEST;
    default:
        return RECORD_NUM_LONG_DRIVE_TYPES;
    }
}

// Offers a result to the records of its type: the current course's and then the all-time ones, but for a
// target game or a long-drive contest the current hole's alone. Answers the place it takes, the all-time one
// if it takes both, and none in a custom round. With setrecord it is entered there under username.
int HighScoreRecords_CheckRecord(int recordType, int recordData, int setrecord, const char* username,
                                 int PlayerID) {
    int recordSet;
    int nPlace;
    int nTable;
    int j;
    GLOBAL_RECORD_t* lastRecord;
    GLOBAL_RECORD_t* newRecord;
    GLOBAL_RECORD_t* loopRecord0;
    GLOBAL_RECORD_t* loopRecord1;
    PlayerNumber_t userID;

    recordSet = RECORD_PLACE_NONE;
    if (gpGame->bCustomRound) return RECORD_PLACE_NONE;
    if (recordType < RECORD_SKILLZONE) {
        lastRecord = &gSession.aCourseRecord[Game_GetCourse()].aRecord[recordType][RECORD_NUM_PLACES - 1];
        if (HighScoreRecords_IsEqualOrBetter(recordType, recordData, lastRecord->nValue)) {
            recordSet = RECORD_PLACE_COURSE_TOP_5;
            nPlace = RECORD_NUM_PLACES - 1;
            for (j = RECORD_NUM_PLACES - 2; j >= 0; j--) {
                loopRecord0 = &gSession.aCourseRecord[Game_GetCourse()].aRecord[recordType][j];
                if (HighScoreRecords_IsEqualOrBetter(recordType, recordData, loopRecord0->nValue)) {
                    nPlace = j;
                }
            }
            if (nPlace == 0) {
                recordSet = RECORD_PLACE_COURSE_BEST;
            }
            if ((u8)setrecord) {
                for (j = RECORD_NUM_PLACES - 1; j > nPlace; j--) {
                    loopRecord0 = &gSession.aCourseRecord[Game_GetCourse()].aRecord[recordType][j - 1];
                    loopRecord1 = &gSession.aCourseRecord[Game_GetCourse()].aRecord[recordType][j];
                    loopRecord1->nValue = loopRecord0->nValue;
                    sprintf(loopRecord1->szName, loopRecord0->szName);
                }
                newRecord = &gSession.aCourseRecord[Game_GetCourse()].aRecord[recordType][nPlace];
                newRecord->nValue = recordData;
                sprintf(newRecord->szName, username);
            }
        }
        lastRecord = &gSession.aAllTimeRecords[recordType][RECORD_NUM_PLACES - 1];
        if (HighScoreRecords_IsEqualOrBetter(recordType, recordData, lastRecord->nValue)) {
            recordSet = RECORD_PLACE_ALL_TIME_TOP_5;
            nPlace = RECORD_NUM_PLACES - 1;
            for (j = RECORD_NUM_PLACES - 2; j >= 0; j--) {
                loopRecord0 = &gSession.aAllTimeRecords[recordType][j];
                if (HighScoreRecords_IsEqualOrBetter(recordType, recordData, loopRecord0->nValue)) {
                    nPlace = j;
                }
            }
            if (nPlace == 0) {
                recordSet = RECORD_PLACE_ALL_TIME_BEST;
            }
            if ((u8)setrecord) {
                for (j = RECORD_NUM_PLACES - 1; j > nPlace; j--) {
                    loopRecord0 = &gSession.aAllTimeRecords[recordType][j - 1];
                    loopRecord1 = &gSession.aAllTimeRecords[recordType][j];
                    loopRecord1->nValue = loopRecord0->nValue;
                    sprintf(loopRecord1->szName, loopRecord0->szName);
                }
                newRecord = &gSession.aAllTimeRecords[recordType][nPlace];
                newRecord->nValue = recordData;
                sprintf(newRecord->szName, username);
            }
        }
    } else if (recordType == RECORD_SKILLZONE) {
        nTable = HighScoreRecords_GetSkillZoneRecordType(GM_GetModeType());
        if (nTable != SZ_RECORDS_NONE) {
            lastRecord = &gSession.aSkillZoneRecords[Game_GetCurHoleNum()][nTable][RECORD_NUM_PLACES - 1];
            if (HighScoreRecords_IsEqualOrBetter(recordType, recordData, lastRecord->nValue)) {
                recordSet = RECORD_PLACE_COURSE_TOP_5;
                nPlace = RECORD_NUM_PLACES - 1;
                for (j = RECORD_NUM_PLACES - 2; j >= 0; j--) {
                    loopRecord0 = &gSession.aSkillZoneRecords[Game_GetCurHoleNum()][nTable][j];
                    if (HighScoreRecords_IsEqualOrBetter(recordType, recordData, loopRecord0->nValue)) {
                        nPlace = j;
                    }
                }
                if (nPlace == 0) {
                    recordSet = RECORD_PLACE_COURSE_BEST;
                }
                if ((u8)setrecord) {
                    for (j = RECORD_NUM_PLACES - 1; j > nPlace; j--) {
                        loopRecord0 = &gSession.aSkillZoneRecords[Game_GetCurHoleNum()][nTable][j - 1];
                        loopRecord1 = &gSession.aSkillZoneRecords[Game_GetCurHoleNum()][nTable][j];
                        loopRecord1->nValue = loopRecord0->nValue;
                        sprintf(loopRecord1->szName, loopRecord0->szName);
                    }
                    newRecord = &gSession.aSkillZoneRecords[Game_GetCurHoleNum()][nTable][nPlace];
                    newRecord->nValue = recordData;
                    sprintf(newRecord->szName, username);
                }
            }
        }
    } else {
        nTable = Earnings_GetLongDriveRecordType(GameMode22_GetVariant());
        if (nTable != RECORD_NUM_LONG_DRIVE_TYPES) {
            lastRecord = &gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                    Game_GetCurHoleNum())][nTable][RECORD_NUM_PLACES - 1];
            if (HighScoreRecords_IsEqualOrBetter(recordType, recordData, lastRecord->nValue)) {
                recordSet = RECORD_PLACE_COURSE_TOP_5;
                nPlace = RECORD_NUM_PLACES - 1;
                for (j = RECORD_NUM_PLACES - 2; j >= 0; j--) {
                    loopRecord0 = &gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                            Game_GetCurHoleNum())][nTable][j];
                    if (HighScoreRecords_IsEqualOrBetter(recordType, recordData, loopRecord0->nValue)) {
                        nPlace = j;
                    }
                }
                if (nPlace == 0) {
                    recordSet = RECORD_PLACE_COURSE_BEST;
                }
                if ((u8)setrecord) {
                    for (j = RECORD_NUM_PLACES - 1; j > nPlace; j--) {
                        loopRecord0 = &gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                                Game_GetCurHoleNum())][nTable][j - 1];
                        loopRecord1 = &gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                                Game_GetCurHoleNum())][nTable][j];
                        loopRecord1->nValue = loopRecord0->nValue;
                        sprintf(loopRecord1->szName, loopRecord0->szName);
                    }
                    newRecord = &gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                            Game_GetCurHoleNum())][nTable][nPlace];
                    newRecord->nValue = recordData;
                    sprintf(newRecord->szName, username);
                }
            }
        }
    }
    if (PlayerID != PLAYER_NONE) {
        userID = gPlayers[PlayerID].PlayerID;
        if (recordSet != RECORD_PLACE_NONE && (u8)setrecord) {
            if (gpSaveData[userID].bActive) {
                gpSaveData[userID].bChanged = 1;
            }
        }
    }
    return recordSet;
}

// A shot is being set up: forgets what the last one hit.
void GM_ClearShotBonusStats(int PlayerID) {
    gPlayers[PlayerID].hitObstacle = 0;
    gPlayers[PlayerID].hitFlag = 0;
    gPlayers[PlayerID].hitSandThisShot = 0;
    gPlayers[PlayerID].hitWaterThisShot = 0;
}

// A hole starts: forgets what the shots of the last one hit.
void GM_ClearHoleBonusStats(int PlayerID) {
    gPlayers[PlayerID].hitSandThisHole = 0;
    gPlayers[PlayerID].hitWaterThisHole = 0;
    gPlayers[PlayerID].madeittogreen = 0;
}

// A round starts: clears the money the player has won in it, by kind.
void GM_ClearGameBonusStats(int PlayerID) {
    gPlayers[PlayerID].money.totalBonusMoneyThisCourse = 0;
    gPlayers[PlayerID].money.tournMoneyThisCourse = 0;
    gPlayers[PlayerID].money.trophyBallMoneyThisCourse = 0;
    gPlayers[PlayerID].money.worldTourPurseMoneyThisCourse = 0;
    gPlayers[PlayerID].money.marginBonusMoneyThisCourse = 0;
    gPlayers[PlayerID].money.matchPlayMoneyThisCourse = 0;
    gPlayers[PlayerID].money.skinsMoneyThisCourse = 0;
    gPlayers[PlayerID].money.specialsMoneyThisCourse = 0;
    gPlayers[PlayerID].money.baseMoneyThisCourse = 0;
    gPlayers[PlayerID].money.courseModMoneyThisCourse = 0;
    gPlayers[PlayerID].money.pinModMoneyThisCourse = 0;
    gPlayers[PlayerID].money.teeModMoneyThisCourse = 0;
    gPlayers[PlayerID].money.tourCardMoneyThisCourse = 0;
    gPlayers[PlayerID].money.sideGamesMoneyThisCourse = 0;
    gPlayers[PlayerID].money.wagerMoneyThisCourse = 0;
    gPlayers[PlayerID].money.totalMoneyThisCourse = 0;
}

// Whether the game being played can set a record of this type: never practice, the lessons, a Play Now
// challenge or a game with mulligans. A round's records need a full round of stroke scoring, and a target
// game's and the long-drive contest's are set in those modes alone.
u8 HighScoreRecords_CheckRecordGameSetting(int recordType) {
    if (GM_GetModeType() == GM_Practice_mode || GM_GetModeType() == GM_Lessons_mode) return 0;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    switch (recordType) {
    case RECORD_LOW_ROUND:
        if (PlayNow_IsChallengeRunning() || !GM_FullRoundOfGolf()
            || GM_GetScoringType() != GM_SCORING_STROKES) return 0;
        return 1;
    case RECORD_LONGEST_DRIVE:
        if (PlayNow_IsChallengeRunning()) return 0;
        return 1;
    case RECORD_LONGEST_PUTT:
        if (PlayNow_IsChallengeRunning()) return 0;
        return 1;
    case RECORD_GREENS:
        if (PlayNow_IsChallengeRunning() || !GM_FullRoundOfGolf()
            || GM_GetScoringType() != GM_SCORING_STROKES) return 0;
        return 1;
    case RECORD_FEWEST_PUTTS:
        if (PlayNow_IsChallengeRunning() || !GM_FullRoundOfGolf()
            || GM_GetScoringType() != GM_SCORING_STROKES) return 0;
        return 1;
    case RECORD_FAIRWAYS:
        if (PlayNow_IsChallengeRunning() || !GM_FullRoundOfGolf()
            || GM_GetScoringType() != GM_SCORING_STROKES) return 0;
        return 1;
    case RECORD_EAGLES:
        if (PlayNow_IsChallengeRunning() || !GM_FullRoundOfGolf()
            || GM_GetScoringType() != GM_SCORING_STROKES) return 0;
        return 1;
    case RECORD_BIRDIES:
        if (PlayNow_IsChallengeRunning() || !GM_FullRoundOfGolf()
            || GM_GetScoringType() != GM_SCORING_STROKES) return 0;
        return 1;
    case RECORD_SKILLZONE:
        if (PlayNow_IsChallengeRunning() || !GM_Currently_SkillZoneMode()) return 0;
        return 1;
    case RECORD_LONG_DRIVE:
        if (PlayNow_IsChallengeRunning() || GM_GetModeType() != GM_LongDrive_mode) return 0;
        return 1;
    }
    return 1;
}

// A shot has come to rest in bounds: keeps its statistics, unless the round allows mulligans. The first shot
// of a par 4 or 5 counts as a drive if it was hit off the tee box. Distances are in yards, but a putt's in
// feet.
void GM_RecordIndividualShotStats(int PlayerID) {
    u32 initialLie;
    PhysicsBall_t* ball;
    int par;
    f32 hitDist;
    f32 x;
    f32 y;
    int ballLie;
    int strokesAfterHit;
    int userID;
    const TGD_MaterialInfo* playerSurface;
    int feetToPin;

    if (!gpGame->bRecordShotStats) return;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return;
    ball = &gPlayers[PlayerID].ball;
    par = GM_GetCurrentHolePar();
    initialLie = gSurfaceTypes[ball->initialSurfaceID].lieID;
    x = ball->location[0] - gPlayers[PlayerID].Pos[0];
    y = ball->location[2] - gPlayers[PlayerID].Pos[2];
    hitDist = Math_Sqrt(x * x + y * y);
    ballLie = ball->lie;
    strokesAfterHit = gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()];
    playerSurface = Ter_GetSupportingWorldMaterial(ball->pTerrainData, gPlayers[PlayerID].Pos);
    userID = gPlayers[PlayerID].PlayerID;
    if ((par == 4 || par == 5) && strokesAfterHit == 1 && initialLie == SURFCLASS_TEE_e) {
        if (hitDist > gPlayers[PlayerID].longestdrive) {
            gPlayers[PlayerID].longestdrive = hitDist;
        }
        if (gpSaveData[userID].bActive && hitDist > gpSaveData[userID].nLongestDrive) {
            gpSaveData[userID].nLongestDrive = hitDist;
            gpSaveData[userID].bChanged = 1;
        }
    }
    if (strokesAfterHit == 1) {
        gPlayers[PlayerID].driveDist = hitDist;
    }
    if ((par == 4 || par == 5) && strokesAfterHit == 1 &&
        (ballLie == LIE_FAIRWAY_e || ballLie == LIE_GREEN_e || ballLie == LIE_INCUP_e)) {
        gPlayers[PlayerID].fairways[GM_GetCurrentHoleIndex()] = 1;
    }
    if (playerSurface != NULL && playerSurface->lieID != SURFCLASS_GREEN_e
        && (ballLie == LIE_GREEN_e || ballLie == LIE_INCUP_e) &&
        strokesAfterHit <= par - 2) {
        gPlayers[PlayerID].gir[GM_GetCurrentHoleIndex()] = 1;
    }
    if (gpSaveData[userID].bActive && (par == 4 || par == 5) && strokesAfterHit == 1
        && initialLie == SURFCLASS_TEE_e) {
        gpSaveData[userID].nDrives++;
        gpSaveData[userID].nDriveDistance += (s32)hitDist;
        gpSaveData[userID].bChanged = 1;
    }
    if (GM_CheckForBallInHole(PlayerID) && gPlayers[PlayerID].club == CLUB_PUTTER_e) {
        feetToPin = 3.0f * gPlayers[PlayerID].distanceToPin;
        if (feetToPin > gPlayers[PlayerID].longestputt) {
            gPlayers[PlayerID].longestputt = feetToPin;
        }
        if (gpSaveData[userID].bActive && feetToPin > gpSaveData[userID].nLongestPutt) {
            gpSaveData[userID].nLongestPutt = feetToPin;
        }
    }
}

// After every shot, unless the round allows mulligans: what the shot hit counts for the whole hole, and
// water or a drive onto the green for the whole round.
void GM_RecordBonusShotStats(int PlayerID) {
    int ballLie;
    int strokesAfterHit;
    int par;

    if (GM_GetMulligans() == GM_MULLIGANS_NONE) {
        ballLie = gPlayers[PlayerID].ball.lie;
        if (gPlayers[PlayerID].hitSandThisShot) {
            gPlayers[PlayerID].hitSandThisHole = 1;
        }
        if (gPlayers[PlayerID].hitWaterThisShot) {
            gPlayers[PlayerID].hitWaterThisHole = 1;
            gPlayers[PlayerID].roundEventFlag |= ROUNDEVENT_HIT_WATER;
        }
        if (ballLie == LIE_GREEN_e || ballLie == LIE_INCUP_e) {
            gPlayers[PlayerID].madeittogreen = 1;
        }
        strokesAfterHit = gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()];
        par = GM_GetCurrentHolePar();
        if (strokesAfterHit == 1 && par >= 4 && gPlayers[PlayerID].madeittogreen) {
            gPlayers[PlayerID].roundEventFlag |= ROUNDEVENT_DROVE_GREEN;
        }
    }
}

// The hole is over for the player, holed out or at the stroke limit: counts it in the profile's statistics,
// unless a Play Now challenge is on or the round allows mulligans. An eagle or better on a par 5 is also
// marked, with the date, in the profile's table of par 5s.
void GM_RecordIndividualHoleStats(int PlayerID) {
    f32 x;
    f32 y;
    f32 hitDist;
    PhysicsBall_t* ball;
    int userID;
    int relScore;
    int par;
    int currDate;
    int par5Index;
    s32 month;
    s32 day;
    s32 year;
    s32 hour;
    s32 minute;
    s32 second;
    s32 millisecond;

    gpGame->bHoleCompleted[PlayerID][GM_GetCurrentHoleIndex()] = 1;
    if (!gpGame->bRecordHoleStats || PlayNow_IsChallengeRunning()) return;
    if (GM_GetMulligans() == GM_MULLIGANS_NONE) {
        ball = &gPlayers[PlayerID].ball;
        x = ball->location[0] - gPlayers[PlayerID].Pos[0];
        y = ball->location[2] - gPlayers[PlayerID].Pos[2];
        hitDist = Math_Sqrt(x * x + y * y);     // not used
        userID = gPlayers[PlayerID].PlayerID;
        par = GM_GetCurrentHolePar();
        if (gpSaveData[userID].bActive) {
            gpSaveData[userID].bChanged = 1;
        } else {
            return;
        }
        if (par == 4 || par == 5) {
            if (gPlayers[PlayerID].fairways[GM_GetCurrentHoleIndex()]) {
                gpSaveData[userID].nFairways++;
                gpSaveData[userID].nFairwaysHit++;
            } else {
                gpSaveData[userID].nFairways++;
            }
        }
        if (gPlayers[PlayerID].gir[GM_GetCurrentHoleIndex()]) {
            gpSaveData[userID].nHoles++;
            gpSaveData[userID].nGreensHit++;
        } else {
            gpSaveData[userID].nHoles++;
        }
        if (gPlayers[PlayerID].putts[GM_GetCurrentHoleIndex()] < HOLE_PUTTS_NOT_COUNTED) {
            gpSaveData[userID].nPuttHoles++;
            gpSaveData[userID].nPutts += gPlayers[PlayerID].putts[GM_GetCurrentHoleIndex()];
        }
        relScore = gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] - GM_GetCurrentHolePar();
        if (gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] == 1) {
            gpSaveData[userID].nHolesInOne++;
        } else if (relScore == RELATIVESCORE_ALBATROSS) {
            gpSaveData[userID].nAlbatrosses++;
        } else if (relScore == RELATIVESCORE_EAGLE) {
            gpSaveData[userID].nEagles++;
        } else if (relScore == RELATIVESCORE_BIRDIE) {
            gpSaveData[userID].nBirdies++;
        } else if (relScore == RELATIVESCORE_PAR) {
            gpSaveData[userID].nPars++;
        } else if (relScore == RELATIVESCORE_BOGEY) {
            gpSaveData[userID].nBogeys++;
        } else if (relScore > RELATIVESCORE_BOGEY) {
            gpSaveData[userID].nDoubleBogeys++;
        }
        if (gpSaveData[userID].bActive && par == 5 &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] <= 3) {
            par5Index = GM_ConvertCourseAndHoleToPar5EagleIndex(gpGame->nCurCourse, Game_GetCurHoleNum());
            RTClock_GetCurrentTime(&month, &day, &year, &hour, &minute, &second, &millisecond);
            currDate = FE_DateToInt(month, day, year);
            if (par5Index != -1) {
                UserInfo_SetPar5EagleStat(&gpSaveData[userID], PAR5STAT_EAGLED, par5Index, 1);
                UserInfo_SetPar5EagleStat(&gpSaveData[userID], PAR5STAT_DATE, par5Index, currDate);
            }
        }
    }
}

// The round's last hole is over: counts a full round in the profile's statistics, and its score if it was
// played for strokes, unless a Play Now challenge is on or the round allows mulligans.
void GM_RecordIndividualRoundStats(int PlayerID) {
    PlayerNumber_t userID;
    int roundScore;

    if (!gpGame->bRecordGameStats || PlayNow_IsChallengeRunning()) return;
    if (GM_GetMulligans() == GM_MULLIGANS_NONE) {
        userID = gPlayers[PlayerID].PlayerID;
        if (gpSaveData[userID].bActive) {
            if (GM_FullRoundOfGolf()) {
                gpSaveData[userID].nRounds++;
                if (gpGame->nScoringType == GM_SCORING_STROKES) {
                    roundScore = GM_GetPlayerRoundStrokes(PlayerID);
                    gpSaveData[userID].nStrokeRounds++;
                    gpSaveData[userID].nStrokeRoundStrokes += roundScore;
                    if (gpSaveData[userID].nBestRound == 0) {
                        gpSaveData[userID].nBestRound = roundScore;
                    } else if (roundScore < gpSaveData[userID].nBestRound) {
                        gpSaveData[userID].nBestRound = roundScore;
                    }
                }
            }
            gpSaveData[userID].bChanged = 1;
        }
    }
}

// How many trophy balls the last check of the shot, hole or game rules found.
s32 EarningsManager_GetNumTrophies(void) {
    return gNumAwards;
}

// The award number of trophy ball i of those the check of the shot rules found.
s32 EarningsManager_GetShotTrophyIndex(s32 i) {
    return gShotAwards[i];
}

// The award number of trophy ball i of those the check of the hole rules found.
s32 EarningsManager_GetHoleTrophyIndex(s32 i) {
    return gHoleAwards[i];
}

// The award number of trophy ball i of those the check of the game rules found.
s32 EarningsManager_GetGameTrophyIndex(s32 i) {
    return gGameAwards[i];
}

// Whether the player has done what a PGA TOUR or career award is for; any other trophy ball gives 0, as does
// a round that allows mulligans. Places, scores, averages and statistics led over a season are looked at only
// in the last round of its last tournament, and only if PGA_FULL_SEASON_EVENTS of them have been started.
u8 EarningsManager_CheckTrackingTigerStats(int PlayerID, TrophyBall_t trophy) {
    SaveProfile* userInfo;
    u8 bLastRoundOfSeason;
    u8 bPlayedEnoughTournaments;
    int i;
    int wonCount;
    GM_Pga_StatCounts* pStats;
    SeasonInfo* pUserStats;

    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    userInfo = &gpSaveData[PlayerID];
    if (!userInfo->bActive) return 0;
    pStats = &userInfo->tour.aStats[PGA_USER_GOLFER];
    pUserStats = &userInfo->tour;
    if ((userInfo->tour.nEvent == -1 || GameModeDriverPGATour_GetNextEvent() == -1) &&
        userInfo->tour.nRound + 1 == GameModeDriverPGATour_GetRounds(userInfo->tour.nEvent)) {
        bLastRoundOfSeason = 1;
    } else {
        bLastRoundOfSeason = 0;
    }
    bPlayedEnoughTournaments = (int)pStats->nEvents >= PGA_FULL_SEASON_EVENTS;

    switch (trophy) {
    case AWARD_HOLES_IN_ONE:
        return userInfo->nHolesInOne > 18;
    case AWARD_SEASON_TOP_25:
        if (bLastRoundOfSeason && bPlayedEnoughTournaments) {
            for (i = 0; i < GM_PgaTourMode_GetNEvents(); i++) {
                if (userInfo->tour.aEvents[i].nUserRankType == GM_PGA_RANKTYPE_DID_NOT_PLAY) continue;
                if (userInfo->tour.aEvents[i].nUserRankType == GM_PGA_RANKTYPE_PLACED &&
                    userInfo->tour.aEvents[i].nUserRank <= 25) continue;
                return 0;
            }
            return 1;
        }
        return 0;
    case AWARD_STAT_LEADER:
        if (bLastRoundOfSeason && bPlayedEnoughTournaments) {
            wonCount = 0;
            for (i = 0; i < GM_PGA_STAT_SIMPLE_COUNT; i++) {
                if (GM_PgaTourSim_IsLeaderForStat(PlayerID, PGA_USER_GOLFER, i)) {
                    wonCount++;
                }
            }
            if (wonCount >= 15) return 1;
        }
        return 0;
    case AWARD_BIRDIE_LEADER:
        if (bLastRoundOfSeason && bPlayedEnoughTournaments &&
            GM_PgaTourSim_IsLeaderForStat(PlayerID, PGA_USER_GOLFER, GM_PGA_STAT_PAR3BIRDS) &&
            GM_PgaTourSim_IsLeaderForStat(PlayerID, PGA_USER_GOLFER, GM_PGA_STAT_PAR4BIRDS) &&
            GM_PgaTourSim_IsLeaderForStat(PlayerID, PGA_USER_GOLFER, GM_PGA_STAT_PAR5BIRDS)) {
            return 1;
        }
        return 0;
    case AWARD_BIRDIE_AVERAGE:
        if (bLastRoundOfSeason && bPlayedEnoughTournaments &&
            GM_PgaTourSim_GetStatValueFromGolferID(PlayerID, PGA_USER_GOLFER,
                                                   GM_PGA_STAT_BIRDIESPERROUND) > 4.25f) {
            return 1;
        }
        return 0;
    case AWARD_SPECIAL_CHALLENGE:
        if (PlayNow_IsSpecialChallenge() && PlayNow_GetMedal() == CHALLENGE_MEDAL_GOLD) return 1;
        return 0;
    case AWARD_CAREER_MONEY_LEADER:
        return GM_PgaTourSim_IsLeaderForStat(PlayerID, PGA_USER_GOLFER, GM_PGA_STAT_CAREER_WINNINGS) != 0;
    case AWARD_SEASON_UNDER_PAR:
        if (bLastRoundOfSeason && bPlayedEnoughTournaments) {
            for (i = 0; i < GM_PgaTourMode_GetNEvents(); i++) {
                if (userInfo->tour.aEvents[i].nUserRankType == GM_PGA_RANKTYPE_DID_NOT_PLAY) continue;
                if (userInfo->tour.aEvents[i].nUserRankType == GM_PGA_RANKTYPE_PLACED &&
                    userInfo->tour.aEvents[i].nUserScore < userInfo->tour.aEvents[i].nEventPar) continue;
                return 0;
            }
            return 1;
        }
        return 0;
    case AWARD_WIN_STREAK:
        return pUserStats->nWinStreak > 11;
    case AWARD_LOW_ROUND:
        return GM_GetPlayerRoundStrokes(PlayerID) < 59;
    case AWARD_SCORING_AVERAGE:
        if (bLastRoundOfSeason && bPlayedEnoughTournaments &&
            GM_PgaTourSim_GetStatValueFromGolferID(PlayerID, PGA_USER_GOLFER, GM_PGA_STAT_SCORING) < 68.17f) {
            return 1;
        }
        return 0;
    case AWARD_WIN_RATE:
        if (pUserStats->nEventsStarted > 100 &&
            (f32)pStats->nCareerWins / (f32)pUserStats->nEventsStarted > 0.28f) {
            return 1;
        }
        return 0;
    case AWARD_PAR_ROUND_STREAK:
        return pUserStats->nParRoundStreak > 66;
    case AWARD_MAJOR_WINS:
        return pUserStats->nMajorWins > 18;
    case AWARD_SEASON_WINS:
        return pStats->nSeasonWins > 9;
    case AWARD_SEASON_WINNINGS:
        return pStats->seasonWinnings > 9188321;    // Tiger Woods's in 2000
    }
    return 0;
}

// The number of a trophy ball's message in its queue: GUI_QUEUE_TOUR_AWARD for the PGA TOUR and career
// awards, GUI_QUEUE_TROPHY for the others.
static s32 Earnings_GetAwardMessageId(s32 trophy) {
    return gAwardMessageIds[trophy];
}
