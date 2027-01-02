// Earnings.c: the money, trophy balls, records and statistics the save profiles keep. It loads the prize
// table ('ERN '), works out and pays each mode's prizes, checks the shot, putt and hole goals that earn
// money or a trophy ball, and offers a player's results to the record tables.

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
#define EARNINGS_MAX_RESULTS          10    // money prizes, and trophy balls, one goal check can list
#define EARNINGS_MAX_UNLOCKED_COURSES 10    // courses one payout can list as unlocked

EarningsTable gEarningsTable;
// The places in the record tables that the last shot, hole or round check listed (gNumRecordHits of them):
// each one's HighScoreRecord and its RecordPlace.
s32 gShotRecordKinds[EARNINGS_MAX_RECORD_HITS];
s32 gPuttRecordKinds[EARNINGS_MAX_RECORD_HITS];
s32 gRoundRecordKinds[EARNINGS_MAX_RECORD_HITS];
s32 gShotRecordResults[EARNINGS_MAX_RECORD_HITS];
s32 gPuttRecordResults[EARNINGS_MAX_RECORD_HITS];
s32 gRoundRecordResults[EARNINGS_MAX_RECORD_HITS];
// What the last shot, putt or hole goal check found. Per money prize (gNumPrizes of them): its message, its
// payout after the multipliers and its base before them. Per trophy ball (gNumAwards of them): its award
// number and the money that comes with it.
s32 gShotPrizeMsgs[EARNINGS_MAX_RESULTS];
s32 gPuttPrizeMsgs[EARNINGS_MAX_RESULTS];
s32 gHolePrizeMsgs[EARNINGS_MAX_RESULTS];
s32 gShotPrizes[EARNINGS_MAX_RESULTS];
s32 gPuttPrizes[EARNINGS_MAX_RESULTS];
s32 gHolePrizes[EARNINGS_MAX_RESULTS];
s32 gShotPrizeBases[EARNINGS_MAX_RESULTS];
s32 gPuttPrizeBases[EARNINGS_MAX_RESULTS];
s32 gHolePrizeBases[EARNINGS_MAX_RESULTS];
s32 gShotAwards[EARNINGS_MAX_RESULTS];
s32 gPuttAwards[EARNINGS_MAX_RESULTS];
s32 gHoleAwards[EARNINGS_MAX_RESULTS];
s32 gShotAwardMoney[EARNINGS_MAX_RESULTS];
s32 gPuttAwardMoney[EARNINGS_MAX_RESULTS];
s32 gHoleAwardMoney[EARNINGS_MAX_RESULTS];
// The copies of those lists that the prizes are paid from (EarningsManager_CopyCalculatedAwardsToCurrent).
s32 gPayShotPrizeMsgs[EARNINGS_MAX_RESULTS];
s32 gPayPuttPrizeMsgs[EARNINGS_MAX_RESULTS];
s32 gPayHolePrizeMsgs[EARNINGS_MAX_RESULTS];
s32 gPayShotPrizes[EARNINGS_MAX_RESULTS];
s32 gPayPuttPrizes[EARNINGS_MAX_RESULTS];
s32 gPayHolePrizes[EARNINGS_MAX_RESULTS];
s32 gPayShotAwards[EARNINGS_MAX_RESULTS];
s32 gPayPuttAwards[EARNINGS_MAX_RESULTS];
s32 gPayHoleAwards[EARNINGS_MAX_RESULTS];
s32 gPayShotAwardMoney[EARNINGS_MAX_RESULTS];
s32 gPayPuttAwardMoney[EARNINGS_MAX_RESULTS];
s32 gPayHoleAwardMoney[EARNINGS_MAX_RESULTS];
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
static u8    GM_Earnings_IsTrackingTigerTrophy(int trophy);
static u8    EarningsManager_TestBit(u32 num, int bit);
static u8    GM_Earnings_CheckEagleEveryPar5(int PlayerID, u8 predicted);
static u8    GM_Earnings_CheckWinAllTournaments(int nPlayer, u8 bPreview);
static u8    GM_Earnings_CheckFirstTournamentWin(int nPlayer, u8 bPreview);
static u8    GM_Earnings_AwardShotBonusToUser(int nPlayer);
static u8    GM_Earnings_AwardThisTrophyBallToUser(int nPlayer, int nAward);
static int   HighScoreRecords_GetEndOfGameRecord(int nPlayer, int bSave, u8 bCountStroke, u8 bAll);
static s32   Earnings_GetAwardMessageId(s32 i);

// Copies what the last goal check found to the lists the prizes are paid from.
static void EarningsManager_CopyCalculatedAwardsToCurrent(void) {
    gPayNumPrizes = gNumPrizes;
    gPayNumAwards = gNumAwards;
    memcpy(gPayShotPrizeMsgs, gShotPrizeMsgs, sizeof(gPayShotPrizeMsgs));
    memcpy(gPayPuttPrizeMsgs, gPuttPrizeMsgs, sizeof(gPayPuttPrizeMsgs));
    memcpy(gPayHolePrizeMsgs, gHolePrizeMsgs, sizeof(gPayHolePrizeMsgs));
    memcpy(gPayShotPrizes, gShotPrizes, sizeof(gPayShotPrizes));
    memcpy(gPayPuttPrizes, gPuttPrizes, sizeof(gPayPuttPrizes));
    memcpy(gPayHolePrizes, gHolePrizes, sizeof(gPayHolePrizes));
    memcpy(gPayShotAwards, gShotAwards, sizeof(gPayShotAwards));
    memcpy(gPayPuttAwards, gPuttAwards, sizeof(gPayPuttAwards));
    memcpy(gPayHoleAwards, gHoleAwards, sizeof(gPayHoleAwards));
    memcpy(gPayShotAwardMoney, gShotAwardMoney, sizeof(gPayShotAwardMoney));
    memcpy(gPayPuttAwardMoney, gPuttAwardMoney, sizeof(gPayPuttAwardMoney));
    memcpy(gPayHoleAwardMoney, gHoleAwardMoney, sizeof(gPayHoleAwardMoney));
    memcpy(gPayPrizeBreakdowns, gPrizeBreakdowns, sizeof(gPayPrizeBreakdowns));
}

// The nearest $25. Below zero it can come out $25 too high, as the cast rounds toward zero.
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
static f32 Earnings_StrippedFn(f32 x) {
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
void GM_Earnings_AwardDoubleMoney(int nPlayer, int nMoney) {
    CourseMoneyTracking moneyTracking;
    s32 nPaid;

    if (GM_GetMulligans() == GM_MULLIGANS_NONE) {
        nPaid = nMoney * 2;
        Mem_set(&moneyTracking, 0, sizeof(moneyTracking));
        moneyTracking.totalMoneyThisCourse = nPaid;
        moneyTracking.wagerMoneyThisCourse = nPaid;
        GM_Earnings_AwardMoney(nPlayer, nPaid, &moneyTracking);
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
// with an active profile, a new record is announced and the shot goals the shot meets are paid. A round that
// allows mulligans gets none of this.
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
static u8 GM_Earnings_IsTrackingTigerTrophy(int trophy) {
    int result;

    result = 0;
    if (trophy >= SAVE_NUM_GAME_AWARDS && trophy <= SAVE_NUM_AWARDS - 1) {
        result = 1;
    }
    return result;
}

// The ball is in the hole. For a human with an active profile, a record putt is announced, then the putt
// goals are paid and, except in a playoff, the hole goals that are checked after each hole. A round that
// allows mulligans gets none of this.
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
        nPlace = gPuttRecordResults[i];
        if (nPlace == RECORD_PLACE_COURSE_BEST || nPlace == RECORD_PLACE_ALL_TIME_BEST) {
            GUI_QueUIMessageMessage(GUI_QUEUE_RECORD, gPuttRecordKinds[i], nPlace, userID);
        }
    }
    EarningsManager_GetEndOfHoleBonus(PlayerID, 0);
    EarningsManager_CopyCalculatedAwardsToCurrent();
    for (i = 0; i < gPayNumPrizes; i++) {
        if (gPayPuttPrizes[i] != 0) {
            GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, gPayPuttPrizeMsgs[i], gPayPuttPrizes[i], userID);
            GM_Earnings_AwardMoney(PlayerID, gPayPuttPrizes[i], &gPayPrizeBreakdowns[i]);
        }
    }
    for (i = 0; i < gPayNumAwards; i++) {
        if (GM_Earnings_AwardTrophyBall(PlayerID, gPayPuttAwards[i])) {
            if (GM_Earnings_IsTrackingTigerTrophy(gPayPuttAwards[i])) {
                GUI_QueUIMessageMessage(GUI_QUEUE_TOUR_AWARD, Earnings_GetAwardMessageId(gPayPuttAwards[i]),
                                        0, userID);
            } else {
                GUI_QueUIMessageMessage(GUI_QUEUE_TROPHY, Earnings_GetAwardMessageId(gPayPuttAwards[i]),
                                        gPayPuttAwardMoney[i], userID);
            }
            GM_Earnings_AwardMoney(PlayerID, gPayPuttAwardMoney[i], NULL);
            gPlayers[PlayerID].money.trophyBallMoneyThisCourse += gPayPuttAwardMoney[i];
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
        if (gPayHolePrizes[i] != 0) {
            GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, gPayHolePrizeMsgs[i], gPayHolePrizes[i], userID);
            GM_Earnings_AwardMoney(PlayerID, gPayHolePrizes[i], &gPayPrizeBreakdowns[i]);
        }
    }
    for (i = 0; i < gPayNumAwards; i++) {
        if (GM_Earnings_AwardTrophyBall(PlayerID, gHoleAwards[i])) {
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
}

// The round's last hole is over, or with bGameIsOver the game is. For a human with an active profile, the
// end of the last hole announces the round's records and pays the hole goals that are checked after each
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
            nPlace = gRoundRecordResults[i];
            if (nPlace == RECORD_PLACE_COURSE_BEST || nPlace == RECORD_PLACE_ALL_TIME_BEST) {
                GUI_QueUIMessageMessage(GUI_QUEUE_RECORD, gRoundRecordKinds[i], nPlace, userID);
            }
        }
    }
    EarningsManager_GetEndOfGameBonus(PlayerID, 0, bGameIsOver);
    EarningsManager_CopyCalculatedAwardsToCurrent();
    for (i = 0; i < gPayNumPrizes; i++) {
        if (gHolePrizes[i] != 0) {
            GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, gHolePrizeMsgs[i], gHolePrizes[i], userID);
            GM_Earnings_AwardMoney(PlayerID, gHolePrizes[i], &gPayPrizeBreakdowns[i]);
        }
    }
    for (i = 0; i < gPayNumAwards; i++) {
        if (GM_Earnings_AwardTrophyBall(PlayerID, gHoleAwards[i])) {
            if (GM_Earnings_IsTrackingTigerTrophy(gPayHoleAwards[i])) {
                GUI_QueUIMessageMessage(GUI_QUEUE_TOUR_AWARD, Earnings_GetAwardMessageId(gPayHoleAwards[i]),
                                        0, userID);
            } else {
                GUI_QueUIMessageMessage(GUI_QUEUE_TROPHY, Earnings_GetAwardMessageId(gPayHoleAwards[i]),
                                        gPayHoleAwardMoney[i], userID);
            }
            GM_Earnings_AwardMoney(PlayerID, gHoleAwardMoney[i], NULL);
            gPlayers[PlayerID].money.trophyBallMoneyThisCourse += gHoleAwardMoney[i];
        }
    }
    fProgress = GM_GetGameProgress(&gpSaveData[userID]);
    if (fProgress >= 100.0f) {
        tourCard = 6;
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
void EarningsManager_GetEndOfShotBonus(int PlayerID, Ball* ball, u8 predicted) {
    u8 replaceBonus;
    u8 ignoreBonus;
    int i;
    int j;
    int newBonusIndex;
    int newTrophyIndex;
    int shotBonusID[EARNINGS_MAX_RESULTS];
    int trophyID[EARNINGS_MAX_RESULTS];
    Ball tempBall;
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
        Mem_cpy(&tempBall, &gPlayers[PlayerID].ball, sizeof(Ball));
        Mem_cpy(&gPlayers[PlayerID].ball, ball, sizeof(Ball));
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

    for (i = 0; i < NUM_SHOT_GOALS; i++) {
        if (!gEarningsTable.aShotGoal[i].bEnabled) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uModes, GM_GetModeType())) continue;
        if (PlayNow_IsChallengeRunning() && !GameMode4_IsEventRunning()
            && !EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uModes, GM_PlayNow_mode)) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uPars, BONUSPAR_3)
            && GM_GetCurrentHolePar() == 3) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uPars, BONUSPAR_4)
            && GM_GetCurrentHolePar() == 4) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uPars, BONUSPAR_5)
            && GM_GetCurrentHolePar() == 5) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uLies,
                                     EarningsManager_ConvertLieTerrainID(
                                             GameAnalysis_GetInitialStartingLie(PlayerID)))) continue;
        if (gEarningsTable.aShotGoal[i].fMinInitialPinDistance
            > GameAnalysis_GetInitialDistanceToPin(PlayerID)) continue;
        if (!noballtesting && !EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uBallLies,
                                     EarningsManager_ConvertLieType(gPlayers[PlayerID].ball.nLie))) continue;
        if (!noballtesting && gEarningsTable.aShotGoal[i].fMinShotDistance
            > GameAnalysis_GetCurrentBallFlightDistance(PlayerID)) continue;
        if (!noballtesting && gEarningsTable.aShotGoal[i].fMaxFinalPinDistance &&
            gEarningsTable.aShotGoal[i].fMaxFinalPinDistance
                    < GameAnalysis_GetCurrentDistanceToPin(PlayerID)) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uShotKinds,
                                     gPlayers[PlayerID].type)) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uClubs, gPlayers[PlayerID].club)) continue;
        if (EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uFlags, BONUSSHOT_UNDER_GIR)
            && !GameAnalysis_CurrentShotGIR(PlayerID, 1, predicted)) continue;
        if (EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uFlags, BONUSSHOT_GIR)
            && !GameAnalysis_CurrentShotGIR(PlayerID, 0, predicted)) continue;
        if (!noballtesting
            && EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uFlags, BONUSSHOT_FAIRWAY_DRIVE)
            && !GameAnalysis_GetFairwayDrive(PlayerID)) continue;
        if (EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uFlags, BONUSSHOT_GREEN_NOT_MADE)
            && gPlayers[PlayerID].madeittogreen) continue;
        if (!noballtesting
            && EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uFlags, BONUSSHOT_HIT_OBSTACLE)
            && !gPlayers[PlayerID].hitObstacle) continue;
        if (!noballtesting && EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uFlags, BONUSSHOT_HIT_FLAG)
            && !gPlayers[PlayerID].hitFlag) continue;
        if (EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uFlags, BONUSSHOT_FIRST_STROKE) &&
            predictionScoreMod + 1 != gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()]) continue;
        if (EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uFlags, BONUSSHOT_ALL_GREENS)
            && GameAnalysis_CountTotalGIRs(PlayerID, 0) < predictionScoreMod + 18) continue;
        if (EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uFlags, BONUSSHOT_ALL_FAIRWAYS)) {
            par45count = GM_CurrentCourseTotalPar4andPar5Holes();
            if (par45count < 10) continue;
            if (par45count + predictionScoreMod > GameAnalysis_CountTotalFairways(PlayerID)) continue;
        }
        if (gEarningsTable.aShotGoal[i].nAward >= SAVE_NUM_GAME_AWARDS &&
            gEarningsTable.aShotGoal[i].nAward <= SAVE_NUM_AWARDS - 1 &&
            (predicted
             || !Earnings_IsTourAwardEarned(PlayerID, gEarningsTable.aShotGoal[i].nAward))) continue;
        if (gEarningsTable.aShotGoal[i].nAward == AWARD_FULL_PROGRESS &&
            GM_GetGameProgress(&gpSaveData[PlayerID]) < 100.0f) continue;

        if (gEarningsTable.aShotGoal[i].nAward != AWARD_MONEY_PRIZE) {
            if (!GM_Earnings_AwardThisTrophyBallToUser(PlayerID,
                                                       gEarningsTable.aShotGoal[i].nAward)) continue;
            replaceBonus = 0;
            ignoreBonus = 0;
            newTrophyIndex = gNumAwards;
            if (gEarningsTable.aShotGoal[i].nId != 0) {
                for (j = 0; j < gNumAwards; j++) {
                    if (gEarningsTable.aShotGoal[i].nId == trophyID[j]) {
                        if (gEarningsTable.aShotGoal[i].nValue > gShotAwardMoney[j]) {
                            newTrophyIndex = j;
                            replaceBonus = 1;
                        } else {
                            ignoreBonus = 1;
                        }
                    }
                }
            }
            if (ignoreBonus) continue;
            gShotAwards[newTrophyIndex] = gEarningsTable.aShotGoal[i].nAward;
            gShotAwardMoney[newTrophyIndex] = gEarningsTable.aShotGoal[i].nValue;
            trophyID[newTrophyIndex] = gEarningsTable.aShotGoal[i].nId;
            if (!replaceBonus) {
                gNumAwards++;
            }
            if (!predicted && gEarningsTable.aShotGoal[i].nBio != -1) {
                EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aShotGoal[i].nBio].szName,
                                         gEarningsTable.aBio[gEarningsTable.aShotGoal[i].nBio].nValue);
            }
        } else {
            nValue = gEarningsTable.aShotGoal[i].nValue;
            if (nValue == 0) continue;
            replaceBonus = 0;
            ignoreBonus = 0;
            newBonusIndex = gNumPrizes;
            if (gEarningsTable.aShotGoal[i].nId != 0) {
                for (j = 0; j < gNumPrizes; j++) {
                    if (gEarningsTable.aShotGoal[i].nId == shotBonusID[j]) {
                        if (gEarningsTable.aShotGoal[i].nValue > gShotPrizeBases[j]) {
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
            shotBonusID[newBonusIndex] = gEarningsTable.aShotGoal[i].nId;
            gShotPrizes[newBonusIndex] = GM_Earnings_ComputeBonusModifiers(
                    gShotPrizeBases[newBonusIndex], PlayerID,
                    EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uMults, BONUSMULT_COURSE),
                    EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uMults, BONUSMULT_TEE),
                    EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uMults, BONUSMULT_PINSET),
                    &gPrizeBreakdowns[newBonusIndex]);
            if (EarningsManager_TestBit(gEarningsTable.aShotGoal[i].uMults, BONUSMULT_TOURCARD)) {
                gShotPrizes[newBonusIndex] = GM_Earnings_ComputeTOURCardModifiers(
                        gShotPrizes[newBonusIndex], PlayerID, &gPrizeBreakdowns[newBonusIndex]);
            }
            gShotPrizeMsgs[newBonusIndex] = gEarningsTable.aShotGoal[i].nPrizeMessage;
            if (!replaceBonus) {
                gNumPrizes++;
            }
            if (!predicted && gEarningsTable.aShotGoal[i].nBio != -1) {
                EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aShotGoal[i].nBio].szName,
                                         gEarningsTable.aBio[gEarningsTable.aShotGoal[i].nBio].nValue);
            }
        }
    }

    if (ball != NULL) {
        Mem_cpy(&gPlayers[PlayerID].ball, &tempBall, sizeof(Ball));
    }
}

// Whether the given bit of num is set.
static u8 EarningsManager_TestBit(u32 num, int bit) {
    return (num & (1 << bit)) != 0;
}

// Finds what the hole just finished earns under the hole rules: awards in gPuttAwards, money in
// gPuttPrizes. With predicted it asks what the hole would earn if this shot went in: the stroke and putt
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

    for (i = 0; i < NUM_PUTT_GOALS; i++) {
        if (!gEarningsTable.aPuttGoal[i].bEnabled) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uModes, GM_GetModeType())) continue;
        if (PlayNow_IsChallengeRunning() && !GameMode4_IsEventRunning()
            && !EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uModes, GM_PlayNow_mode)) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uPars, BONUSPAR_3)
            && GM_GetCurrentHolePar() == 3) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uPars, BONUSPAR_4)
            && GM_GetCurrentHolePar() == 4) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uPars, BONUSPAR_5)
            && GM_GetCurrentHolePar() == 5) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uLies,
                                     EarningsManager_ConvertLieTerrainID(
                                             GameAnalysis_GetInitialStartingLie(PlayerID)))) continue;
        if (gEarningsTable.aPuttGoal[i].fMinInitialPinDistance
            > GameAnalysis_GetInitialDistanceToPin(PlayerID)) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uShotKinds,
                                     gPlayers[PlayerID].type)) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uClubs, gPlayers[PlayerID].club)) continue;
        if (EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uFlags, BONUSHOLE_UNDER_GIR)
            && !GameAnalysis_CurrentShotGIR(PlayerID, 1, 0)) continue;
        if (EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uFlags, BONUSHOLE_GIR)
            && !GameAnalysis_CurrentShotGIR(PlayerID, 0, 0)) continue;
        if (!predicted
            && EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uFlags, BONUSHOLE_FAIRWAY_DRIVE)
            && !GameAnalysis_GetFairwayDrive(PlayerID)) continue;
        if (EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uFlags, BONUSHOLE_HIT_HAZARD) &&
            !gPlayers[PlayerID].hitSandThisHole && !gPlayers[PlayerID].hitWaterThisHole) continue;
        if (!predicted && EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uFlags, BONUSHOLE_HIT_FLAG)
            && !gPlayers[PlayerID].hitFlag) continue;
        if (gEarningsTable.aPuttGoal[i].nMaxPutts != 0 &&
            gEarningsTable.aPuttGoal[i].nMaxPutts
                    < gPlayers[PlayerID].putts[GM_GetCurrentHoleIndex()]) continue;
        if (gEarningsTable.aPuttGoal[i].nScore == BONUSSCORE_TRIPLE_BOGEY_OR_BETTER &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] > GM_GetCurrentHolePar() + 3) continue;
        if (gEarningsTable.aPuttGoal[i].nScore == BONUSSCORE_DOUBLE_BOGEY &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] != GM_GetCurrentHolePar() + 2) continue;
        if (gEarningsTable.aPuttGoal[i].nScore == BONUSSCORE_BOGEY &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] != GM_GetCurrentHolePar() + 1) continue;
        if (gEarningsTable.aPuttGoal[i].nScore == BONUSSCORE_PAR_OR_BETTER &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] > GM_GetCurrentHolePar()) continue;
        if (gEarningsTable.aPuttGoal[i].nScore == BONUSSCORE_BIRDIE &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] != GM_GetCurrentHolePar() - 1) continue;
        if (gEarningsTable.aPuttGoal[i].nScore == BONUSSCORE_EAGLE &&
            (gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] == 1 ||
             gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] != GM_GetCurrentHolePar() - 2)) continue;
        if (gEarningsTable.aPuttGoal[i].nScore == BONUSSCORE_ALBATROSS &&
            (gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] == 1 ||
             gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] != GM_GetCurrentHolePar() - 3)) continue;
        if (gEarningsTable.aPuttGoal[i].nScore == BONUSSCORE_HOLE_IN_ONE &&
            gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] > 1) continue;
        if (EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uFlags, BONUSHOLE_SECOND_HOLE_IN_ONE) &&
            (gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] > 1
             || GameAnalysis_CountTotalHoleScores(PlayerID, RELATIVESCORE_HOLE_IN_ONE) < 2)) continue;
        if (gEarningsTable.aPuttGoal[i].nAward >= SAVE_NUM_GAME_AWARDS &&
            gEarningsTable.aPuttGoal[i].nAward <= SAVE_NUM_AWARDS - 1 &&
            (predicted
             || !Earnings_IsTourAwardEarned(PlayerID, gEarningsTable.aPuttGoal[i].nAward))) continue;
        if (gEarningsTable.aPuttGoal[i].nAward == AWARD_FULL_PROGRESS &&
            GM_GetGameProgress(&gpSaveData[PlayerID]) < 100.0f) continue;

        if (gEarningsTable.aPuttGoal[i].nAward != AWARD_MONEY_PRIZE) {
            if (!GM_Earnings_AwardThisTrophyBallToUser(PlayerID,
                                                       gEarningsTable.aPuttGoal[i].nAward)) continue;
            replaceBonus = 0;
            ignoreBonus = 0;
            newTrophyIndex = gNumAwards;
            if (gEarningsTable.aPuttGoal[i].nId != 0) {
                for (j = 0; j < gNumAwards; j++) {
                    if (gEarningsTable.aPuttGoal[i].nId == trophyID[j]) {
                        if (gEarningsTable.aPuttGoal[i].nValue > gPuttAwardMoney[j]) {
                            newTrophyIndex = j;
                            replaceBonus = 1;
                        } else {
                            ignoreBonus = 1;
                        }
                    }
                }
            }
            if (ignoreBonus) continue;
            gPuttAwards[newTrophyIndex] = gEarningsTable.aPuttGoal[i].nAward;
            gPuttAwardMoney[newTrophyIndex] = gEarningsTable.aPuttGoal[i].nValue;
            trophyID[newTrophyIndex] = gEarningsTable.aPuttGoal[i].nId;
            if (!replaceBonus) {
                gNumAwards++;
            }
            if (!predicted && gEarningsTable.aPuttGoal[i].nBio != -1) {
                EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aPuttGoal[i].nBio].szName,
                                         gEarningsTable.aBio[gEarningsTable.aPuttGoal[i].nBio].nValue);
            }
        } else {
            nValue = gEarningsTable.aPuttGoal[i].nValue;
            if (nValue == 0) continue;
            replaceBonus = 0;
            ignoreBonus = 0;
            newBonusIndex = gNumPrizes;
            if (gEarningsTable.aPuttGoal[i].nId != 0) {
                for (j = 0; j < gNumPrizes; j++) {
                    if (gEarningsTable.aPuttGoal[i].nId == holeBonusID[j]) {
                        if (gEarningsTable.aPuttGoal[i].nValue > gPuttPrizeBases[j]) {
                            newBonusIndex = j;
                            replaceBonus = 1;
                        } else {
                            ignoreBonus = 1;
                        }
                    }
                }
            }
            if (ignoreBonus) continue;
            gPuttPrizeBases[newBonusIndex] = gEarningsTable.aPuttGoal[i].nValue;
            holeBonusID[newBonusIndex] = gEarningsTable.aPuttGoal[i].nId;
            gPuttPrizes[newBonusIndex] = GM_Earnings_ComputeBonusModifiers(
                    gPuttPrizeBases[newBonusIndex], PlayerID,
                    EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uMults, BONUSMULT_COURSE),
                    EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uMults, BONUSMULT_TEE),
                    EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uMults, BONUSMULT_PINSET),
                    &gPrizeBreakdowns[newBonusIndex]);
            if (EarningsManager_TestBit(gEarningsTable.aPuttGoal[i].uMults, BONUSMULT_TOURCARD)) {
                gPuttPrizes[newBonusIndex] = GM_Earnings_ComputeTOURCardModifiers(
                        gPuttPrizes[newBonusIndex], PlayerID, &gPrizeBreakdowns[newBonusIndex]);
            }
            gPuttPrizeMsgs[newBonusIndex] = gEarningsTable.aPuttGoal[i].nPrizeMessage;
            if (!replaceBonus) {
                gNumPrizes++;
            }
            if (!predicted && gEarningsTable.aPuttGoal[i].nBio != -1) {
                EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aPuttGoal[i].nBio].szName,
                                         gEarningsTable.aBio[gEarningsTable.aPuttGoal[i].nBio].nValue);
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

// Finds what the round so far earns under the game rules: awards in gHoleAwards, money in gHolePrizes.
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

    for (i = 0; i < NUM_HOLE_GOALS; i++) {
        if (gEarningsTable.aHoleGoal[i].bEachHole && bGameIsOver) continue;
        if (!gEarningsTable.aHoleGoal[i].bEachHole && !bGameIsOver) continue;
        if (!gEarningsTable.aHoleGoal[i].bEnabled) continue;
        if (!EarningsManager_TestBit(gEarningsTable.aHoleGoal[i].uModes, GM_GetModeType())) continue;
        if (PlayNow_IsChallengeRunning() && !GameMode4_IsEventRunning()
            && !EarningsManager_TestBit(gEarningsTable.aHoleGoal[i].uModes, GM_PlayNow_mode)) continue;
        if (!gEarningsTable.aHoleGoal[i].bMidRound && isMidRound) continue;
        if (gEarningsTable.aHoleGoal[i].aToPar[0] != 0 &&
            gEarningsTable.aHoleGoal[i].aToPar[0]
                    > GameAnalysis_CountTotalHoleScores(PlayerID, 0)) continue;
        if (gEarningsTable.aHoleGoal[i].aToPar[1] != 0 &&
            gEarningsTable.aHoleGoal[i].aToPar[1]
                    > GameAnalysis_CountTotalHoleScores(PlayerID, -1)) continue;
        if (gEarningsTable.aHoleGoal[i].aToPar[2] != 0 &&
            gEarningsTable.aHoleGoal[i].aToPar[2]
                    > GameAnalysis_CountTotalHoleScores(PlayerID, -2)) continue;
        if (gEarningsTable.aHoleGoal[i].aToPar[3] != 0 &&
            gEarningsTable.aHoleGoal[i].aToPar[3]
                    > GameAnalysis_CountTotalHoleScores(PlayerID, -3)) continue;
        if (gEarningsTable.aHoleGoal[i].aToPar[4] != 0 &&
            gEarningsTable.aHoleGoal[i].aToPar[4]
                    > GameAnalysis_CountTotalHoleScores(PlayerID, RELATIVESCORE_HOLE_IN_ONE)) continue;
        if (gEarningsTable.aHoleGoal[i].aRun[0] != 0 &&
            gEarningsTable.aHoleGoal[i].aRun[0] > GameAnalysis_CountStreakHoleScores(PlayerID, 0)) continue;
        if (gEarningsTable.aHoleGoal[i].aRun[1] != 0 &&
            gEarningsTable.aHoleGoal[i].aRun[1] > GameAnalysis_CountStreakHoleScores(PlayerID, -1)) continue;
        if (gEarningsTable.aHoleGoal[i].aRun[2] != 0 &&
            gEarningsTable.aHoleGoal[i].aRun[2] > GameAnalysis_CountStreakHoleScores(PlayerID, -2)) continue;
        if (gEarningsTable.aHoleGoal[i].aRun[3] != 0 &&
            gEarningsTable.aHoleGoal[i].aRun[3] > GameAnalysis_CountStreakHoleScores(PlayerID, -3)) continue;
        if (gEarningsTable.aHoleGoal[i].aRun[4] != 0 &&
            gEarningsTable.aHoleGoal[i].aRun[4]
                    > GameAnalysis_CountStreakHoleScores(PlayerID, RELATIVESCORE_HOLE_IN_ONE)) continue;
        if (gEarningsTable.aHoleGoal[i].nFairways != 0) {
            fairwaysHit = gEarningsTable.aHoleGoal[i].nFairways;
            par45count = GM_CurrentCourseTotalPar4andPar5Holes();
            if (par45count < 10) continue;
            if (fairwaysHit > par45count) {
                fairwaysHit = par45count;
            }
            if (fairwaysHit > GameAnalysis_CountTotalFairways(PlayerID)) continue;
        }
        if (gEarningsTable.aHoleGoal[i].nGreensHit != 0 &&
            gEarningsTable.aHoleGoal[i].nGreensHit > GameAnalysis_CountTotalGIRs(PlayerID, 0)) continue;
        if (gEarningsTable.aHoleGoal[i].nFairwayRun != 0 &&
            gEarningsTable.aHoleGoal[i].nFairwayRun > GameAnalysis_CountStreakFairways(PlayerID)) continue;
        if (gEarningsTable.aHoleGoal[i].nGreenRun != 0 &&
            gEarningsTable.aHoleGoal[i].nGreenRun > GameAnalysis_CountStreakGIRs(PlayerID)) continue;
        if (gEarningsTable.aHoleGoal[i].nPutts != 0 &&
            gEarningsTable.aHoleGoal[i].nPutts > GameAnalysis_CountTotalPutts(PlayerID)) continue;
        if (gEarningsTable.aHoleGoal[i].nMaxStrokes != 0 &&
            gEarningsTable.aHoleGoal[i].nMaxStrokes < GM_GetPlayerRoundStrokes(PlayerID)) continue;
        if (gEarningsTable.aHoleGoal[i].nKind != 0) {
            if (gEarningsTable.aHoleGoal[i].nKind == BONUSKIND_EAGLE_EVERY_PAR5
                && !GM_Earnings_CheckEagleEveryPar5(PlayerID, predicted)) continue;
            if (gEarningsTable.aHoleGoal[i].nKind == BONUSKIND_WIN_ALL_TOURNAMENTS
                && !GM_Earnings_CheckWinAllTournaments(PlayerID, predicted)) continue;
            if (gEarningsTable.aHoleGoal[i].nKind == BONUSKIND_NEVER) continue;
            if (gEarningsTable.aHoleGoal[i].nKind == BONUSKIND_FIRST_TOURNAMENT_WIN
                && !GM_Earnings_CheckFirstTournamentWin(PlayerID, predicted)) continue;
            if (gEarningsTable.aHoleGoal[i].nKind == BONUSKIND_NO_BOGEYS
                && GameAnalysis_CountBogeysOrWorse(PlayerID) != 0) continue;
            if (gEarningsTable.aHoleGoal[i].nKind == BONUSKIND_UNDER_PAR
                && GM_GetCurrentCourseTotalPar(0) <= GM_GetPlayerRoundStrokes(PlayerID)) continue;
        }
        if (gEarningsTable.aHoleGoal[i].nAward >= SAVE_NUM_GAME_AWARDS &&
            gEarningsTable.aHoleGoal[i].nAward <= SAVE_NUM_AWARDS - 1 &&
            (predicted
             || !Earnings_IsTourAwardEarned(PlayerID, gEarningsTable.aHoleGoal[i].nAward))) continue;
        if (gEarningsTable.aHoleGoal[i].nAward == AWARD_FULL_PROGRESS &&
            GM_GetGameProgress(&gpSaveData[PlayerID]) < 100.0f) continue;

        if (gEarningsTable.aHoleGoal[i].nAward != AWARD_MONEY_PRIZE) {
            if (!GM_Earnings_AwardThisTrophyBallToUser(PlayerID,
                                                       gEarningsTable.aHoleGoal[i].nAward)) continue;
            replaceBonus = 0;
            ignoreBonus = 0;
            newTrophyIndex = gNumAwards;
            if (gEarningsTable.aHoleGoal[i].nId != 0) {
                for (j = 0; j < gNumAwards; j++) {
                    if (gEarningsTable.aHoleGoal[i].nId == trophyID[j]) {
                        if (gEarningsTable.aHoleGoal[i].nValue > gHoleAwardMoney[j]) {
                            newTrophyIndex = j;
                            replaceBonus = 1;
                        } else {
                            ignoreBonus = 1;
                        }
                    }
                }
            }
            if (ignoreBonus) continue;
            gHoleAwards[newTrophyIndex] = gEarningsTable.aHoleGoal[i].nAward;
            gHoleAwardMoney[newTrophyIndex] = gEarningsTable.aHoleGoal[i].nValue;
            trophyID[newTrophyIndex] = gEarningsTable.aHoleGoal[i].nId;
            if (!replaceBonus) {
                gNumAwards++;
            }
            if (!predicted && gEarningsTable.aHoleGoal[i].nBio != -1) {
                EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aHoleGoal[i].nBio].szName,
                                         gEarningsTable.aBio[gEarningsTable.aHoleGoal[i].nBio].nValue);
            }
        } else {
            nValue = gEarningsTable.aHoleGoal[i].nValue;
            if (nValue == 0) continue;
            replaceBonus = 0;
            ignoreBonus = 0;
            newBonusIndex = gNumPrizes;
            if (gEarningsTable.aHoleGoal[i].nId != 0) {
                for (j = 0; j < gNumPrizes; j++) {
                    if (gEarningsTable.aHoleGoal[i].nId == gameBonusID[j]) {
                        if (gEarningsTable.aHoleGoal[i].nValue > gHolePrizeBases[j]) {
                            newBonusIndex = j;
                            replaceBonus = 1;
                        } else {
                            ignoreBonus = 1;
                        }
                    }
                }
            }
            if (ignoreBonus) continue;
            gHolePrizeBases[newBonusIndex] = nValue;
            gameBonusID[newBonusIndex] = gEarningsTable.aHoleGoal[i].nId;
            gHolePrizes[newBonusIndex] = GM_Earnings_ComputeBonusModifiers(
                    gHolePrizeBases[newBonusIndex], PlayerID,
                    EarningsManager_TestBit(gEarningsTable.aHoleGoal[i].uMults, BONUSMULT_COURSE),
                    EarningsManager_TestBit(gEarningsTable.aHoleGoal[i].uMults, BONUSMULT_TEE),
                    EarningsManager_TestBit(gEarningsTable.aHoleGoal[i].uMults, BONUSMULT_PINSET),
                    &gPrizeBreakdowns[newBonusIndex]);
            if (EarningsManager_TestBit(gEarningsTable.aHoleGoal[i].uMults, BONUSMULT_TOURCARD)) {
                gHolePrizes[newBonusIndex] = GM_Earnings_ComputeTOURCardModifiers(
                        gHolePrizes[newBonusIndex], PlayerID, &gPrizeBreakdowns[newBonusIndex]);
            }
            gHolePrizeMsgs[newBonusIndex] = gEarningsTable.aHoleGoal[i].nPrizeMessage;
            if (!replaceBonus) {
                gNumPrizes++;
            }
            if (!predicted && gEarningsTable.aHoleGoal[i].nBio != -1) {
                EASBio_SetAccomplishment(gEarningsTable.aBio[gEarningsTable.aHoleGoal[i].nBio].szName,
                                         gEarningsTable.aBio[gEarningsTable.aHoleGoal[i].nBio].nValue);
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

// Whole-round test 2 of the hole goals: without bPreview, whether the profile has won all 31 PGA
// TOUR tournaments; with it, whether this is the PGA TOUR (game mode 23) with 30 won and holing
// this ball would win (GameAnalysis_IsPuttForWin).
static u8 GM_Earnings_CheckWinAllTournaments(int nPlayer, u8 bPreview) {
    SaveProfile* pProfile;
    int i;
    int n;
    u8 bAll;
    PlayerNumber_t nProfile;

    nProfile = gPlayers[nPlayer].PlayerID;
    if (gpSaveData[nProfile].bActive == 0) return 0;
    pProfile = &gpSaveData[nProfile];
    if (!bPreview) {
        bAll = 1;
        for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
            if (!pProfile->aTourWins[i].award.bWon) {
                bAll = 0;
            }
        }
        return bAll;
    }
    n = 0;
    for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
        if (pProfile->aTourWins[i].award.bWon) {
            n++;
        }
    }
    if (GM_GetModeType() == GM_PgaTour_mode && n == PGA_NUM_TOURNAMENTS - 1 &&
        GameAnalysis_IsPuttForWin(nPlayer)) {
        return 1;
    }
    return 0;
}

// Whole-round test 4 of the hole goals: without bPreview, whether the profile has won any PGA TOUR
// tournament; with it, whether this is the PGA TOUR (game mode 23) and holing this ball would win
// (GameAnalysis_IsPuttForWin).
static u8 GM_Earnings_CheckFirstTournamentWin(int nPlayer, u8 bPreview) {
    SaveProfile* pProfile;
    int i;
    u8 bAny;
    PlayerNumber_t nProfile;

    nProfile = gPlayers[nPlayer].PlayerID;
    if (gpSaveData[nProfile].bActive == 0) return 0;
    pProfile = &gpSaveData[nProfile];
    if (!bPreview) {
        bAny = 0;
        for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
            if (pProfile->aTourWins[i].award.bWon) {
                bAny = 1;
            }
        }
        return bAny;
    }
    if (GM_GetModeType() == GM_PgaTour_mode && GameAnalysis_IsPuttForWin(nPlayer)) return 1;
    return 0;
}

// Scales a money prize: nPoints rounded to $25, plus a bonus for each multiplier its flags switch on:
// bCourse the course's (GM_Earnings_GetCourseModifier), bTee the tees the player plays
// (gSession.nTeeSet 0..2 reads aMult[EARN_MULT_TEE + 2 - set], set 3 counts as x1), bHole the hole's
// pin set (gpGame->nPinSet, aMult[EARN_MULT_PINSET + set]); the table's multipliers are percentages.
// Each bonus (the base times the multiplier, less the base) is rounded to $25 by itself; the total is
// at least 0 and rounded to $25 again. pMoney, when given, gets the breakdown: the total
// (totalBonusMoneyThisCourse and totalMoneyThisCourse), the base, and the course, pin
// (pinModMoneyThisCourse) and tee bonuses. 0 with mulligans.
s32 GM_Earnings_ComputeBonusModifiers(s32 nPoints, int nPlayer, u8 bCourse, u8 bTee, u8 bHole,
                                       CourseMoneyTracking* pMoney) {
    f32 fCourseBonus;           // fake match: whole dollars kept as floats and added as floats, as
    f32 fTeeBonus;              // the original does (s32 locals with float casts: 87%)
    f32 fHoleBonus;
    f32 fCourse;
    f32 fTee;
    f32 fHole;
    s32 nBase;
    s32 nTotal;

    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    fTee = 1.0f;
    fHole = fTee;
    fCourse = GM_Earnings_GetCourseModifier();
    switch (gSession.nTeeSet[nPlayer]) {
    case 0:
        fTee = (f32)gEarningsTable.aMult[EARN_MULT_TEE +2] / 100.0f;
        break;
    case 1:
        fTee = (f32)gEarningsTable.aMult[EARN_MULT_TEE +1] / 100.0f;
        break;
    case 2:
        fTee = (f32)gEarningsTable.aMult[EARN_MULT_TEE +0] / 100.0f;
        break;
    case 3:
        fTee = 1.0f;
        break;
    }
    switch (gpGame->nPinSet[GM_GetCurrentHoleIndex()]) {
    case 0:
        fHole = (f32)gEarningsTable.aMult[EARN_MULT_PINSET +0] / 100.0f;
        break;
    case 1:
        fHole = (f32)gEarningsTable.aMult[EARN_MULT_PINSET +1] / 100.0f;
        break;
    case 2:
        fHole = (f32)gEarningsTable.aMult[EARN_MULT_PINSET +2] / 100.0f;
        break;
    case 3:
        fHole = (f32)gEarningsTable.aMult[EARN_MULT_PINSET +3] / 100.0f;
        break;
    }
    nBase = roundToNearest25(nPoints);
    if (bCourse) {
        fCourse = (f32)nBase * fCourse - (f32)nBase;
    } else {
        fCourse = 0.0f;
    }
    if (bTee) {
        fTee = (f32)nBase * fTee - (f32)nBase;
    } else {
        fTee = 0.0f;
    }
    if (bHole) {
        fHole = (f32)nBase * fHole - (f32)nBase;
    } else {
        fHole = 0.0f;
    }
    fCourseBonus = roundToNearest25((s32)fCourse);
    fTeeBonus = roundToNearest25((s32)fTee);
    fHoleBonus = roundToNearest25((s32)fHole);
    nTotal = (s32)((f32)nBase + (fHoleBonus + (fCourseBonus + fTeeBonus)));
    if (nTotal < 0) {
        nTotal = 0;
    }
    nTotal = (s32)((12.5f + (f32)nTotal) / 25.0f) * 25;
    if (pMoney != NULL) {
        pMoney->totalMoneyThisCourse = nTotal;
        pMoney->baseMoneyThisCourse = nBase;
        pMoney->totalBonusMoneyThisCourse = nTotal;
        pMoney->courseModMoneyThisCourse = (s32)fCourseBonus;
        pMoney->pinModMoneyThisCourse = (s32)fHoleBonus;
        pMoney->teeModMoneyThisCourse = (s32)fTeeBonus;
    }
    return nTotal;
}

// The current course's payout multiplier from the prize table (EARN_MULT_COURSE), a whole number
// (x1..x4); 1 for a course the table does not list. COURSE_SKILLZ has three, picked by
// Game_GetCurHoleNum (0..2). GM_Earnings_ComputeBonusModifiers and a menu message (GameUICommands.c
// GM_vGetWrapupData) read it.
f32 GM_Earnings_GetCourseModifier(void) {
    f32 fMult;

    fMult = 1.0f;
    switch (gpGame->nCurCourse) {
    case COURSE_PEBBLE:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +0];
        break;
    case COURSE_SAWGRASS:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +1];
        break;
    case COURSE_PRINCEVILLE:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +2];
        break;
    case COURSE_ROYAL_BIRKDALE:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +3];
        break;
    case COURSE_SPYGLASS_HILL:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +4];
        break;
    case COURSE_POPPY_HILLS:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +5];
        break;
    case COURSE_SCOTTSDALE:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +6];
        break;
    case COURSE_SAINTANDREWS:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +7];
        break;
    case COURSE_TORREY_PINES:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +8];
        break;
    case COURSE_BLACK_ROCK_COVE:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +9];
        break;
    case COURSE_THE_HIGHLANDS:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +10];
        break;
    case COURSE_THE_PREDATOR:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +11];
        break;
    case COURSE_TIGERS_DREAM_18:
        fMult = gEarningsTable.aMult[EARN_MULT_COURSE +12];
        break;
    case COURSE_SKILLZ:
        if (Game_GetCurHoleNum() == 0) {
            fMult = gEarningsTable.aMult[EARN_MULT_COURSE +13];
        }
        if (Game_GetCurHoleNum() == 1) {
            fMult = gEarningsTable.aMult[EARN_MULT_COURSE +14];
        }
        if (Game_GetCurHoleNum() == 2) {
            fMult = gEarningsTable.aMult[EARN_MULT_COURSE +15];
        }
        break;
    }
    return fMult;
}

// nReward scaled by the TOUR card percentage of the player's profile level (EARN_MULT_TOUR: levels 0
// and 1 take the first; no active profile pays x1), rounded to $25. With pMoney the total goes in its
// totalBonusMoneyThisCourse and totalMoneyThisCourse and the extra in tourCardMoneyThisCourse. 0 with
// mulligans on (GM_GetMulligans).
int GM_Earnings_ComputeTOURCardModifiers(int nReward, int nPlayer, CourseMoneyTracking* pMoney) {
    f32 fMult;
    s32 nTotal;

    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    fMult = 1.0f;
    if (gpSaveData[gPlayers[nPlayer].PlayerID].bActive != 0) {
        switch (gpSaveData[gPlayers[nPlayer].PlayerID].nTourCardLevel) {
        case 0:
        case 1:
            fMult = (f32)gEarningsTable.aMult[EARN_MULT_TOUR +0] / 100.0f;
            break;
        case 2:
            fMult = (f32)gEarningsTable.aMult[EARN_MULT_TOUR +1] / 100.0f;
            break;
        case 3:
            fMult = (f32)gEarningsTable.aMult[EARN_MULT_TOUR +2] / 100.0f;
            break;
        case 4:
            fMult = (f32)gEarningsTable.aMult[EARN_MULT_TOUR +3] / 100.0f;
            break;
        case 5:
            fMult = (f32)gEarningsTable.aMult[EARN_MULT_TOUR +4] / 100.0f;
            break;
        case 6:
            fMult = (f32)gEarningsTable.aMult[EARN_MULT_TOUR +5] / 100.0f;
            break;
        }
    }
    nTotal = (s32)((f32)nReward * fMult);
    nTotal = (s32)((12.5f + (f32)nTotal) / 25.0f) * 25;
    if (pMoney != NULL) {
        pMoney->totalMoneyThisCourse = nTotal;
        pMoney->totalBonusMoneyThisCourse = nTotal;
        pMoney->tourCardMoneyThisCourse = nTotal - nReward;
    }
    return nTotal;
}

// Whether the player can earn goal bonuses: a human player with an active profile, with mulligans
// off. The shot, putt and hole goal checks (EarningsManager_GetEndOfShotBonus,
// EarningsManager_GetEndOfHoleBonus, EarningsManager_GetEndOfGameBonus) stop without it.
static u8 GM_Earnings_AwardShotBonusToUser(int nPlayer) {
    if (PLR_IsAIPlayer(nPlayer)) return 0;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    if (gpSaveData[gPlayers[nPlayer].PlayerID].bActive != 1) return 0;
    return 1;
}

// Give the player award nAward (a trophy ball) if they can still win it
// (GM_Earnings_AwardThisTrophyBallToUser): it is marked won with today's date and the profile flagged
// as changed (bChanged). Awards 0, 6, 9, 3 and 13 also keep the shot's replay (gReplayData, when one
// was recorded: bShotSaved) in the profile's aReplay slots 0..4. Returns 1 when it was given; 0 with
// mulligans on or without an active profile.
u8 GM_Earnings_AwardTrophyBall(int nPlayer, int nAward) {
    PlayerNumber_t nProfile;
    int nSlot;

    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    if (GM_Earnings_AwardThisTrophyBallToUser(nPlayer, nAward)) {
        nProfile = gPlayers[nPlayer].PlayerID;
        if (gpSaveData[nProfile].bActive != 1) return 0;
        GM_Earnings_GiveAwardToUser(nPlayer, &gpSaveData[nProfile].aAward[nAward]);
        gpSaveData[nProfile].bChanged = 1;
        nSlot = 5;
        if (nAward == 0) {
            nSlot = 0;
        } else if (nAward == 6) {
            nSlot = 1;
        } else if (nAward == 9) {
            nSlot = 2;
        } else if (nAward == 3) {
            nSlot = 3;
        } else if (nAward == 13) {
            nSlot = 4;
        }
        if (nSlot != 5 && gReplayData.bShotSaved) {
            Mem_cpy(&gpSaveData[nProfile].aReplay[nSlot], &gReplayData, sizeof(gpSaveData->aReplay[0]));
        }
        return 1;
    }
    return 0;
}

// Run the shot goal check (EarningsManager_GetEndOfShotBonus) on pBall, bPreview passed on, and return how
// many awards it listed (Earnings_GetNumAwards). AnalysisUtilities and GameEffects ask it whether a shot
// earns a trophy ball.
s32 Earnings_CheckShotAwards(int nPlayer, Ball* pBall, u8 b) {
    EarningsManager_GetEndOfShotBonus(nPlayer, pBall, b);
    return Earnings_GetNumAwards();
}

// The same for the putt goals (EarningsManager_GetEndOfHoleBonus), which read the player's own ball: pBall
// is not used.
s32 Earnings_CheckPuttAwards(int nPlayer, Ball* pBall, u8 b) {
    EarningsManager_GetEndOfHoleBonus(nPlayer, b);
    return Earnings_GetNumAwards();
}

// Whether the player can still win award nAward (0..38): a human player with an active profile who
// has not won it; never with mulligans on, nor for AWARD_MONEY_PRIZE.
static u8 GM_Earnings_AwardThisTrophyBallToUser(int nPlayer, int nAward) {
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    if (nAward == AWARD_MONEY_PRIZE) return 0;
    if (PLR_IsAIPlayer(nPlayer)) return 0;
    if (gpSaveData[gPlayers[nPlayer].PlayerID].bActive != 1) return 0;
    return gpSaveData[gPlayers[nPlayer].PlayerID].aAward[nAward].bWon != 1;
}

// Mark pAward won with today's date (CalDate_GetToday). Returns 1 when it was not won before; 0,
// with nothing changed, for a CPU player, a player without an active profile or with mulligans on.
u8 GM_Earnings_GiveAwardToUser(PlayerNumber_t nPlayer, Award* pAward) {
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    if (PLR_IsAIPlayer(nPlayer)) return 0;
    if (gpSaveData[gPlayers[nPlayer].PlayerID].bActive != 1) return 0;
    if (pAward->bWon) return 0;
    pAward->bWon = 1;
    pAward->nDate = CalDate_GetToday();
    return 1;
}

// The three record checks below share this start: nothing in some modes and states, or for a CPU
// player or one without a profile; the record holder's name is the profile's, or "User <n>" when the
// front end has no profile loaded in that slot.

// The end-of-shot record check: a shot on a par 4 or 5 that left the tee box and stayed in
// bounds is offered to record kind 1, its length in yards, while
// HighScoreRecords_CheckRecordGameSetting(1) allows it. a writes a place in. With bAll only a new best
// (HighScoreRecords_CheckRecord gives 2 or 4) is listed, else any place; a hit goes into
// gShotRecordResults (the result) and gShotRecordKinds (kind 1).
// bCountStroke counts the shot on the hole while it checks. Returns how many were
// listed (gNumRecordHits): 0 in game modes 12, 22 and 26 and the skill-zone modes, in "Random 18",
// with mulligans on, in the demo set-up (SESSION_DEMO_SETUP), for a CPU player or one without a
// profile, or for a ball off the course (no pCourse).
int HighScoreRecords_GetEndOfShotRecord(int nPlayer, Ball* pBall, int a, u8 bCountStroke, u8 bAll) {
    char szName[32];
    int nProfile;
    f32 fDist;
    f32 fDx;
    f32 fDz;
    int nPar;
    u32 nClass;
    int nResult;

    gNumRecordHits = 0;
    if (gSession.uFlags & SESSION_DEMO_SETUP) return 0;
    if (PLR_IsAIPlayer(nPlayer)) return 0;
    if (GM_GetModeType() == GM_StrokePoints_mode || GM_Currently_SkillZoneMode() || GM_GetModeType()
        == GM_LongDrive_mode || GM_GetModeType()
        == GM_LongDriveRace_mode) return 0;
    if (gpGame->bRandom18) return 0;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    nProfile = gPlayers[nPlayer].PlayerID;
    if (gpSaveData[nProfile].bActive == 0) return 0;
    if (gFEState.aLoaded[nProfile] == 0) {
        sprintf(szName, "User %d", nProfile + 1);
    } else {
        strcpy(szName, gpSaveData[nProfile].szName);
    }
    if (bCountStroke) {
        gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()]++;
    }
    fDx = pBall->vPos[0] - gPlayers[nPlayer].Pos[0];
    fDz = pBall->vPos[2] - gPlayers[nPlayer].Pos[2];
    fDist = Math_Sqrt(fDx * fDx + fDz * fDz);
    if (pBall->pCourse == NULL) {
        if (bCountStroke) {
            gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()]--;
        }
        return 0;
    }
    nPar = GM_GetCurrentHolePar();
    nClass = gSurfaceTypes[pBall->nStartSurface].lieID;
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_LONGEST_DRIVE) && (nPar == 4 || nPar == 5)
        && nClass == SURFCLASS_TEE_e && !GM_IsBallOOB(nPlayer, pBall)) {
        nResult = HighScoreRecords_CheckRecord(RECORD_LONGEST_DRIVE, (s32)fDist, a, szName, nPlayer);
        if ((bAll && (nResult == RECORD_PLACE_COURSE_BEST || nResult == RECORD_PLACE_ALL_TIME_BEST))
            || (!bAll && nResult != RECORD_PLACE_NONE)) {
            gShotRecordResults[gNumRecordHits] = nResult;
            gShotRecordKinds[gNumRecordHits] = RECORD_LONGEST_DRIVE;
            gNumRecordHits++;
        }
    }
    if (bCountStroke) {
        gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()]--;
    }
    return gNumRecordHits;
}

// The end-of-hole record check, made when the ball drops: a putt (the putter, club 25) is offered
// to record kind 2, its length in feet (3 x the yards from where it was struck), while
// HighScoreRecords_CheckRecordGameSetting(2) allows it. Parameters, exclusions and result as
// HighScoreRecords_GetEndOfShotRecord (without its par, ground and bounds tests); a hit goes into
// gPuttRecordResults and gPuttRecordKinds (kind 2).
int HighScoreRecords_GetEndOfHoleRecord(int nPlayer, Ball* pBall, int a, u8 bCountStroke, u8 bAll) {
    char szName[32];
    int nProfile;
    f32 fDist;
    f32 fDx;
    f32 fDz;
    int nResult;

    gNumRecordHits = 0;
    if (gSession.uFlags & SESSION_DEMO_SETUP) return 0;
    if (PLR_IsAIPlayer(nPlayer)) return 0;
    if (GM_GetModeType() == GM_StrokePoints_mode || GM_Currently_SkillZoneMode() || GM_GetModeType()
        == GM_LongDrive_mode || GM_GetModeType()
        == GM_LongDriveRace_mode) return 0;
    if (gpGame->bRandom18) return 0;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    nProfile = gPlayers[nPlayer].PlayerID;
    if (gpSaveData[nProfile].bActive == 0) return 0;
    if (gFEState.aLoaded[nProfile] == 0) {
        sprintf(szName, "User %d", nProfile + 1);
    } else {
        strcpy(szName, gpSaveData[nProfile].szName);
    }
    if (bCountStroke) {
        gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()]++;
    }
    fDx = pBall->vPos[0] - gPlayers[nPlayer].Pos[0];
    fDz = pBall->vPos[2] - gPlayers[nPlayer].Pos[2];
    fDist = Math_Sqrt(fDx * fDx + fDz * fDz);
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_LONGEST_PUTT) && gPlayers[nPlayer].club == 25) {
        nResult = HighScoreRecords_CheckRecord(RECORD_LONGEST_PUTT, (s32)(3.0f * fDist), a, szName, nPlayer);
        if ((bAll && (nResult == RECORD_PLACE_COURSE_BEST || nResult == RECORD_PLACE_ALL_TIME_BEST))
            || (!bAll && nResult != RECORD_PLACE_NONE)) {
            gPuttRecordResults[gNumRecordHits] = nResult;
            gPuttRecordKinds[gNumRecordHits] = RECORD_LONGEST_PUTT;
            gNumRecordHits++;
        }
    }
    if (bCountStroke) {
        gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()]--;
    }
    return gNumRecordHits;
}

// The end-of-round record checks (after the last hole, EarningsManager_CheckEndOfGameAwards). In
// game mode 22 (the long-drive contest) only record kind 9 (Player.nDriveScore); in the skill-zone
// modes only kind 8 (Player.totalMoney). Otherwise, outside "Random 18": the round's strokes (kind 0), its
// greens in regulation (3, GameAnalysis_CountTotalGIRs), fairways hit (5,
// GameAnalysis_CountTotalFairways), birdies or better (7), eagles or better (6) and putts (4). Each
// kind only while HighScoreRecords_CheckRecordGameSetting allows it. bSave writes a place in; with
// bAll only a new best (2 or 4) is listed, else any place; a hit goes into gRoundRecordResults (the
// result) and gRoundRecordKinds (the kind). bCountStroke counts the hole one stroke more while it
// checks. Returns how many were listed (gNumRecordHits): 0 in game mode 12, with mulligans on, in
// the demo set-up (SESSION_DEMO_SETUP), for a CPU player or one without a profile.
static int HighScoreRecords_GetEndOfGameRecord(int nPlayer, int bSave, u8 bCountStroke, u8 bAll) {
    char szName[32];
    int nProfile;
    int nResult;
    int nValue;
    int i;
    int nEagles;
    int nPutts;

    gNumRecordHits = 0;
    if (gSession.uFlags & SESSION_DEMO_SETUP) return 0;
    if (PLR_IsAIPlayer(nPlayer)) return 0;
    if (GM_GetModeType() == GM_StrokePoints_mode) return 0;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    nProfile = gPlayers[nPlayer].PlayerID;
    if (gpSaveData[nProfile].bActive == 0) return 0;
    if (gFEState.aLoaded[nProfile] == 0) {
        sprintf(szName, "User %d", nProfile + 1);
    } else {
        strcpy(szName, gpSaveData[nProfile].szName);
    }
    if (GM_GetModeType() == GM_LongDrive_mode) {
        if (HighScoreRecords_CheckRecordGameSetting(RECORD_LONG_DRIVE)) {
            nResult = HighScoreRecords_CheckRecord(RECORD_LONG_DRIVE, gPlayers[nPlayer].nDriveScore, bSave,
                                                   szName, nPlayer);
            if ((bAll && (nResult == RECORD_PLACE_COURSE_BEST || nResult == RECORD_PLACE_ALL_TIME_BEST))
                || (!bAll && nResult != RECORD_PLACE_NONE)) {
                gRoundRecordResults[gNumRecordHits] = nResult;
                gRoundRecordKinds[gNumRecordHits] = RECORD_LONG_DRIVE;
                gNumRecordHits++;
            }
        }
        return gNumRecordHits;
    }
    if (GM_Currently_SkillZoneMode()) {
        if (HighScoreRecords_CheckRecordGameSetting(RECORD_SKILLZONE)) {
            nResult = HighScoreRecords_CheckRecord(RECORD_SKILLZONE, gPlayers[nPlayer].totalMoney, bSave,
                                                   szName, nPlayer);
            if ((bAll && (nResult == RECORD_PLACE_COURSE_BEST || nResult == RECORD_PLACE_ALL_TIME_BEST))
                || (!bAll && nResult != RECORD_PLACE_NONE)) {
                gRoundRecordResults[gNumRecordHits] = nResult;
                gRoundRecordKinds[gNumRecordHits] = RECORD_SKILLZONE;
                gNumRecordHits++;
            }
        }
        return gNumRecordHits;
    }
    if (gpGame->bRandom18) return 0;
    if (bCountStroke) {
        gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()]++;
    }
    nValue = GM_GetPlayerRoundStrokes(nPlayer);
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_LOW_ROUND)) {
        nResult = HighScoreRecords_CheckRecord(RECORD_LOW_ROUND, nValue, bSave, szName, nPlayer);
        if ((bAll && (nResult == RECORD_PLACE_COURSE_BEST || nResult == RECORD_PLACE_ALL_TIME_BEST))
            || (!bAll && nResult != RECORD_PLACE_NONE)) {
            gRoundRecordResults[gNumRecordHits] = nResult;
            gRoundRecordKinds[gNumRecordHits] = RECORD_LOW_ROUND;
            gNumRecordHits++;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_GREENS)) {
        nResult = HighScoreRecords_CheckRecord(RECORD_GREENS, GameAnalysis_CountTotalGIRs(nPlayer, 0), bSave,
                                               szName, nPlayer);
        if ((bAll && (nResult == RECORD_PLACE_COURSE_BEST || nResult == RECORD_PLACE_ALL_TIME_BEST))
            || (!bAll && nResult != RECORD_PLACE_NONE)) {
            gRoundRecordResults[gNumRecordHits] = nResult;
            gRoundRecordKinds[gNumRecordHits] = RECORD_GREENS;
            gNumRecordHits++;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_FAIRWAYS)) {
        nResult = HighScoreRecords_CheckRecord(RECORD_FAIRWAYS, GameAnalysis_CountTotalFairways(nPlayer),
                                               bSave, szName, nPlayer);
        if ((bAll && (nResult == RECORD_PLACE_COURSE_BEST || nResult == RECORD_PLACE_ALL_TIME_BEST))
            || (!bAll && nResult != RECORD_PLACE_NONE)) {
            gRoundRecordResults[gNumRecordHits] = nResult;
            gRoundRecordKinds[gNumRecordHits] = RECORD_FAIRWAYS;
            gNumRecordHits++;
        }
    }
    nValue = 0;
    for (i = 0; i < 18; i++) {
        if (gPlayers[nPlayer].strokes[i] <= GM_GetHoleIndexPar(i) - 1) {
            nValue++;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_BIRDIES)) {
        nResult = HighScoreRecords_CheckRecord(RECORD_BIRDIES, nValue, bSave, szName, nPlayer);
        if ((bAll && (nResult == RECORD_PLACE_COURSE_BEST || nResult == RECORD_PLACE_ALL_TIME_BEST))
            || (!bAll && nResult != RECORD_PLACE_NONE)) {
            gRoundRecordResults[gNumRecordHits] = nResult;
            gRoundRecordKinds[gNumRecordHits] = RECORD_BIRDIES;
            gNumRecordHits++;
        }
    }
    nEagles = 0;
    for (i = 0; i < 18; i++) {
        if (gPlayers[nPlayer].strokes[i] < GM_GetHoleIndexPar(i) - 1) {
            nEagles++;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_EAGLES)) {
        nResult = HighScoreRecords_CheckRecord(RECORD_EAGLES, nEagles, bSave, szName, nPlayer);
        if ((bAll && (nResult == RECORD_PLACE_COURSE_BEST || nResult == RECORD_PLACE_ALL_TIME_BEST))
            || (!bAll && nResult != RECORD_PLACE_NONE)) {
            gRoundRecordResults[gNumRecordHits] = nResult;
            gRoundRecordKinds[gNumRecordHits] = RECORD_EAGLES;
            gNumRecordHits++;
        }
    }
    nPutts = 0;
    for (i = 0; i < 18; i++) {
        nPutts += gPlayers[nPlayer].putts[i];
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_FEWEST_PUTTS)) {
        nResult = HighScoreRecords_CheckRecord(RECORD_FEWEST_PUTTS, nPutts, bSave, szName, nPlayer);
        if ((bAll && (nResult == RECORD_PLACE_COURSE_BEST || nResult == RECORD_PLACE_ALL_TIME_BEST))
            || (!bAll && nResult != RECORD_PLACE_NONE)) {
            gRoundRecordResults[gNumRecordHits] = nResult;
            gRoundRecordKinds[gNumRecordHits] = RECORD_FEWEST_PUTTS;
            gNumRecordHits++;
        }
    }
    if (bCountStroke) {
        gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()]--;
    }
    return gNumRecordHits;
}

// Whether nValue and szName are already among the top five of course k's record kind i
// (MC_MergeRecords asks before merging a memory card's records in). Never for a round whose holes
// are not one course's 1..18 (gpGame->bCustomRound).
u8 HighScoreRecords_RecordExist(int i, int nValue, const char* szName, int k) {
    GLOBAL_RECORD_t* pRec;
    int j;

    if (gpGame->bCustomRound) return 0;
    for (j = 0; j < 5; j++) {
        pRec = &gSession.aCourseRecord[k].aRecord[i][j];
        if (pRec->nValue == nValue && strcmp(pRec->szName, szName) == 0) {
            return 1;
        }
    }
    for (j = 0; j < 5; j++) {
        pRec = &gSession.aCourseRecord[k].aRecord[i][j];
        if (pRec->nValue == nValue && strcmp(pRec->szName, szName) == 0) {
            return 1;
        }
    }
    return 0;
}

// The same for the skill-zone records: type i of aSkillZoneRecords[k] (the indexes
// HighScoreRecords_CheckRecord gives kind 8).
u8 HighScoreRecords_SkillZoneRecordExist(int i, int nValue, const char* szName, int k) {
    GLOBAL_RECORD_t* pRec;
    int j;

    for (j = 0; j < 5; j++) {
        pRec = &gSession.aSkillZoneRecords[k][i][j];
        if (pRec->nValue == nValue && strcmp(pRec->szName, szName) == 0) {
            return 1;
        }
    }
    return 0;
}

// The same for the long-drive contest's records: type i of aLongDriveRecords[k] (the indexes
// HighScoreRecords_CheckRecord gives kind 9).
u8 HighScoreRecords_LongDriveRecordExist(int i, int nValue, const char* szName, int k) {
    GLOBAL_RECORD_t* pRec;
    int j;

    for (j = 0; j < 5; j++) {
        pRec = &gSession.aLongDriveRecords[k][i][j];
        if (pRec->nValue == nValue && strcmp(pRec->szName, szName) == 0) {
            return 1;
        }
    }
    return 0;
}

// Whether nValue equals or beats nRecord for record kind nKind: kinds 0 (the round's strokes) and 4
// (its putts) go low, the others (1..3, 5..9) high; 0 for any other kind.
static u8 HighScoreRecords_IsEqualOrBetter(int nKind, int nValue, int nRecord) {
    switch (nKind) {
    case RECORD_LOW_ROUND:
    case RECORD_FEWEST_PUTTS:
        return nValue <= nRecord;
    case RECORD_LONGEST_DRIVE:
    case RECORD_LONGEST_PUTT:
    case RECORD_GREENS:
    case RECORD_FAIRWAYS:
    case RECORD_EAGLES:
    case RECORD_BIRDIES:
    case RECORD_SKILLZONE:
    case RECORD_LONG_DRIVE:
        return nRecord <= nValue;
    }
    return 0;
}

// The skill-zone record table (aSkillZoneRecords's second index) of game mode n: 16 gives 0, 17 1, 13
// 2; any other mode 3 (none).
static s32 HighScoreRecords_GetSkillZoneRecordType(s32 n) {
    switch (n) {
    case GM_SkillZoneTarget_mode:
        return 0;
    case GM_SkillZoneTargetToTarget_mode:
        return 1;
    case GM_SkillZoneTimed_mode:
        return 2;
    default:
        return 3;
    }
}

// The long-drive record table (aLongDriveRecords's second index) of the long-drive contest's setting n
// (GameMode22_GetVariant): the variants as they are, anything else 2 (none).
static s32 Earnings_GetLongDriveRecordType(s32 n) {
    switch (n) {
    case LONGDRIVE_VARIANT_TOTAL:
        return LONGDRIVE_VARIANT_TOTAL;
    case LONGDRIVE_VARIANT_BEST:
        return LONGDRIVE_VARIANT_BEST;
    default:
        return 2;
    }
}

// Offer nValue and szName to record kind nKind: kinds 0..7 go to the current course's records
// (gSession.aCourseRecord) and then the all-time ones (aAllTimeRecords), kind 8 to the skill-zone
// table of the game mode (aSkillZoneRecords, by Game_GetCurHoleNum), kind 9 and up to the long-drive
// table (aLongDriveRecords). Returns 1 for a place in the course's (or aSkillZoneRecords's,
// aLongDriveRecords's) top five, 2 for its best, 3 and 4 the same for aAllTimeRecords (tested last, so
// it wins); 0 for none, and always 0 for a round whose holes are not one course's 1..18
// (gpGame->bCustomRound). With bSave the entry is written in (the ones below move down) and the
// player's profile is flagged as changed (bChanged); nPlayer 5 (MC.c) is no player. szName goes to
// sprintf as the format.
int HighScoreRecords_CheckRecord(int nKind, int nValue, int bSave, const char* szName, int nPlayer) {
    int nResult;
    int nPos;
    int n;
    GLOBAL_RECORD_t* pFrom;
    GLOBAL_RECORD_t* pTo;
    GLOBAL_RECORD_t* pLast;
    GLOBAL_RECORD_t* pRec;
    int j;
    PlayerNumber_t nProfile;

    nResult = RECORD_PLACE_NONE;
    if (gpGame->bCustomRound) return 0;
    if (nKind < RECORD_SKILLZONE) {
        pLast = &gSession.aCourseRecord[Game_GetCourse()].aRecord[nKind][4];
        if (HighScoreRecords_IsEqualOrBetter(nKind, nValue, pLast->nValue)) {
            nResult = RECORD_PLACE_COURSE_TOP_5;
            nPos = 4;
            for (j = 3; j >= 0; j--) {
                pRec = &gSession.aCourseRecord[Game_GetCourse()].aRecord[nKind][j];
                if (HighScoreRecords_IsEqualOrBetter(nKind, nValue, pRec->nValue)) {
                    nPos = j;
                }
            }
            if (nPos == 0) {
                nResult = RECORD_PLACE_COURSE_BEST;
            }
            if ((u8)bSave) {
                for (j = 4; j > nPos; j--) {
                    pFrom = &gSession.aCourseRecord[Game_GetCourse()].aRecord[nKind][j - 1];
                    pTo = &gSession.aCourseRecord[Game_GetCourse()].aRecord[nKind][j];
                    pTo->nValue = pFrom->nValue;
                    sprintf(pTo->szName, pFrom->szName);
                }
                pTo = &gSession.aCourseRecord[Game_GetCourse()].aRecord[nKind][nPos];
                pTo->nValue = nValue;
                sprintf(pTo->szName, szName);
            }
        }
        pLast = &gSession.aAllTimeRecords[nKind][4];
        if (HighScoreRecords_IsEqualOrBetter(nKind, nValue, pLast->nValue)) {
            nResult = RECORD_PLACE_ALL_TIME_TOP_5;
            nPos = 4;
            for (j = 3; j >= 0; j--) {
                pRec = &gSession.aAllTimeRecords[nKind][j];
                if (HighScoreRecords_IsEqualOrBetter(nKind, nValue, pRec->nValue)) {
                    nPos = j;
                }
            }
            if (nPos == 0) {
                nResult = RECORD_PLACE_ALL_TIME_BEST;
            }
            if ((u8)bSave) {
                for (j = 4; j > nPos; j--) {
                    pFrom = &gSession.aAllTimeRecords[nKind][j - 1];
                    pTo = &gSession.aAllTimeRecords[nKind][j];
                    pTo->nValue = pFrom->nValue;
                    sprintf(pTo->szName, pFrom->szName);
                }
                pTo = &gSession.aAllTimeRecords[nKind][nPos];
                pTo->nValue = nValue;
                sprintf(pTo->szName, szName);
            }
        }
    } else if (nKind == RECORD_SKILLZONE) {
        n = HighScoreRecords_GetSkillZoneRecordType(GM_GetModeType());
        if (n != 3) {
            pLast = &gSession.aSkillZoneRecords[Game_GetCurHoleNum()][n][4];
            if (HighScoreRecords_IsEqualOrBetter(nKind, nValue, pLast->nValue)) {
                nResult = RECORD_PLACE_COURSE_TOP_5;
                nPos = 4;
                for (j = 3; j >= 0; j--) {
                    pRec = &gSession.aSkillZoneRecords[Game_GetCurHoleNum()][n][j];
                    if (HighScoreRecords_IsEqualOrBetter(nKind, nValue, pRec->nValue)) {
                        nPos = j;
                    }
                }
                if (nPos == 0) {
                    nResult = RECORD_PLACE_COURSE_BEST;
                }
                if ((u8)bSave) {
                    for (j = 4; j > nPos; j--) {
                        pFrom = &gSession.aSkillZoneRecords[Game_GetCurHoleNum()][n][j - 1];
                        pTo = &gSession.aSkillZoneRecords[Game_GetCurHoleNum()][n][j];
                        pTo->nValue = pFrom->nValue;
                        sprintf(pTo->szName, pFrom->szName);
                    }
                    pTo = &gSession.aSkillZoneRecords[Game_GetCurHoleNum()][n][nPos];
                    pTo->nValue = nValue;
                    sprintf(pTo->szName, szName);
                }
            }
        }
    } else {
        n = Earnings_GetLongDriveRecordType(GameMode22_GetVariant());
        if (n != 2) {
            pLast = &gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(Game_GetCurHoleNum())][n][4];
            if (HighScoreRecords_IsEqualOrBetter(nKind, nValue, pLast->nValue)) {
                nResult = RECORD_PLACE_COURSE_TOP_5;
                nPos = 4;
                for (j = 3; j >= 0; j--) {
                    pRec = &gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                            Game_GetCurHoleNum())][n][j];
                    if (HighScoreRecords_IsEqualOrBetter(nKind, nValue, pRec->nValue)) {
                        nPos = j;
                    }
                }
                if (nPos == 0) {
                    nResult = RECORD_PLACE_COURSE_BEST;
                }
                if ((u8)bSave) {
                    for (j = 4; j > nPos; j--) {
                        pFrom = &gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                                Game_GetCurHoleNum())][n][j - 1];
                        pTo = &gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                                Game_GetCurHoleNum())][n][j];
                        pTo->nValue = pFrom->nValue;
                        sprintf(pTo->szName, pFrom->szName);
                    }
                    pTo = &gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                            Game_GetCurHoleNum())][n][nPos];
                    pTo->nValue = nValue;
                    sprintf(pTo->szName, szName);
                }
            }
        }
    }
    if (nPlayer != PLAYER_NONE) {
        nProfile = gPlayers[nPlayer].PlayerID;
        if (nResult != RECORD_PLACE_NONE && (u8)bSave) {
            if (gpSaveData[nProfile].bActive) {
                gpSaveData[nProfile].bChanged = 1;
            }
        }
    }
    return nResult;
}

// Clear the player's per-shot bonus flags (hitObstacle..hitSandThisShot), before each shot (the
// place-ball and pre-shot states).
void GM_ClearShotBonusStats(int nPlayer) {
    gPlayers[nPlayer].hitObstacle = 0;
    gPlayers[nPlayer].hitFlag = 0;
    gPlayers[nPlayer].hitSandThisShot = 0;
    gPlayers[nPlayer].hitWaterThisShot = 0;
}

// Clear the flags GM_RecordBonusShotStats keeps over a hole (hitSandThisHole..madeittogreen), when a
// hole starts (GM_InitForHole).
void GM_ClearHoleBonusStats(int nPlayer) {
    gPlayers[nPlayer].hitSandThisHole = 0;
    gPlayers[nPlayer].hitWaterThisHole = 0;
    gPlayers[nPlayer].madeittogreen = 0;
}

// Clear the player's money breakdown (Player.money) for a new game (GM_ClearDataForNewGame).
void GM_ClearGameBonusStats(int nPlayer) {
    gPlayers[nPlayer].money.totalBonusMoneyThisCourse = 0;
    gPlayers[nPlayer].money.tournMoneyThisCourse = 0;
    gPlayers[nPlayer].money.trophyBallMoneyThisCourse = 0;
    gPlayers[nPlayer].money.worldTourPurseMoneyThisCourse = 0;
    gPlayers[nPlayer].money.marginBonusMoneyThisCourse = 0;
    gPlayers[nPlayer].money.matchPlayMoneyThisCourse = 0;
    gPlayers[nPlayer].money.skinsMoneyThisCourse = 0;
    gPlayers[nPlayer].money.specialsMoneyThisCourse = 0;
    gPlayers[nPlayer].money.baseMoneyThisCourse = 0;
    gPlayers[nPlayer].money.courseModMoneyThisCourse = 0;
    gPlayers[nPlayer].money.pinModMoneyThisCourse = 0;
    gPlayers[nPlayer].money.teeModMoneyThisCourse = 0;
    gPlayers[nPlayer].money.tourCardMoneyThisCourse = 0;
    gPlayers[nPlayer].money.sideGamesMoneyThisCourse = 0;
    gPlayers[nPlayer].money.wagerMoneyThisCourse = 0;
    gPlayers[nPlayer].money.totalMoneyThisCourse = 0;
}

// Whether records of kind nKind count in this game: never in game modes 9 and 11 or with mulligans
// on. Kinds 0..9 also need no challenge running (PlayNow_IsChallengeRunning): the round's kinds (0,
// 3..7) a full round (GM_FullRoundOfGolf) of stroke scoring (GM_GetScoringType 0), the drive and the putt
// (1, 2) nothing more, kind 8 a skill-zone mode, kind 9 game mode 22 (the long-drive contest). Any
// other kind counts.
u8 HighScoreRecords_CheckRecordGameSetting(int nKind) {
    if (GM_GetModeType() == GM_Practice_mode || GM_GetModeType() == GM_Lessons_mode) return 0;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    switch (nKind) {
    case RECORD_LOW_ROUND:
        if (PlayNow_IsChallengeRunning() || !GM_FullRoundOfGolf() || GM_GetScoringType()) return 0;
        return 1;
    case RECORD_LONGEST_DRIVE:
        if (PlayNow_IsChallengeRunning()) return 0;
        return 1;
    case RECORD_LONGEST_PUTT:
        if (PlayNow_IsChallengeRunning()) return 0;
        return 1;
    case RECORD_GREENS:
        if (PlayNow_IsChallengeRunning() || !GM_FullRoundOfGolf() || GM_GetScoringType()) return 0;
        return 1;
    case RECORD_FEWEST_PUTTS:
        if (PlayNow_IsChallengeRunning() || !GM_FullRoundOfGolf() || GM_GetScoringType()) return 0;
        return 1;
    case RECORD_FAIRWAYS:
        if (PlayNow_IsChallengeRunning() || !GM_FullRoundOfGolf() || GM_GetScoringType()) return 0;
        return 1;
    case RECORD_EAGLES:
        if (PlayNow_IsChallengeRunning() || !GM_FullRoundOfGolf() || GM_GetScoringType()) return 0;
        return 1;
    case RECORD_BIRDIES:
        if (PlayNow_IsChallengeRunning() || !GM_FullRoundOfGolf() || GM_GetScoringType()) return 0;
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

// After a shot that stayed in bounds (GM_PlayerTookShot), when gpGame->bRecordShotStats allows it and
// mulligans are off: the shot's statistics. A drive (the first stroke of a par 4 or 5, off the tee
// box) can be the round's longest (Player.longestdrive) and the profile's (nLongestDrive), in yards,
// and is counted in the profile (nDrives drives, nDriveDistance their yards). The first stroke's
// length goes in driveDist; fairways marks a fairway hit (that first stroke on a par 4 or 5
// finished on the fairway, the green or in the hole), gir a green in regulation (on the green
// or in the hole, not on the green, in par - 2 strokes or fewer). A holed putt (club 25) can be the
// round's and the profile's longest (both nLongestPutt): 3 x Player.distanceToPin, in feet.
void GM_RecordIndividualShotStats(int nPlayer) {
    u32 nClass;
    Ball* pBall;
    int nPar;
    f32 fDist;
    f32 fDx;
    f32 fDz;
    int nLie;
    int nStrokes;
    int nProfile;
    const TGD_MaterialInfo* pSurface;
    int nPutt;

    if (!gpGame->bRecordShotStats) return;
    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return;
    pBall = &gPlayers[nPlayer].ball;
    nPar = GM_GetCurrentHolePar();
    nClass = gSurfaceTypes[pBall->nStartSurface].lieID;
    fDx = pBall->vPos[0] - gPlayers[nPlayer].Pos[0];
    fDz = pBall->vPos[2] - gPlayers[nPlayer].Pos[2];
    fDist = Math_Sqrt(fDx * fDx + fDz * fDz);
    nLie = pBall->nLie;
    nStrokes = gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()];
    pSurface = Ter_GetSupportingWorldMaterial(pBall->pCourse, gPlayers[nPlayer].Pos);
    nProfile = gPlayers[nPlayer].PlayerID;
    if ((nPar == 4 || nPar == 5) && nStrokes == 1 && nClass == SURFCLASS_TEE_e) {
        if (fDist > gPlayers[nPlayer].longestdrive) {
            gPlayers[nPlayer].longestdrive = fDist;
        }
        if (gpSaveData[nProfile].bActive && fDist > gpSaveData[nProfile].nLongestDrive) {
            gpSaveData[nProfile].nLongestDrive = fDist;
            gpSaveData[nProfile].bChanged = 1;
        }
    }
    if (nStrokes == 1) {
        gPlayers[nPlayer].driveDist = fDist;
    }
    if ((nPar == 4 || nPar == 5) && nStrokes == 1 &&
        (nLie == LIE_FAIRWAY_e || nLie == LIE_GREEN_e || nLie == LIE_INCUP_e)) {
        gPlayers[nPlayer].fairways[GM_GetCurrentHoleIndex()] = 1;
    }
    if (pSurface != NULL && pSurface->lieID != SURFCLASS_GREEN_e
        && (nLie == LIE_GREEN_e || nLie == LIE_INCUP_e) &&
        nStrokes <= nPar - 2) {
        gPlayers[nPlayer].gir[GM_GetCurrentHoleIndex()] = 1;
    }
    if (gpSaveData[nProfile].bActive && (nPar == 4 || nPar == 5) && nStrokes == 1
        && nClass == SURFCLASS_TEE_e) {
        gpSaveData[nProfile].nDrives++;
        gpSaveData[nProfile].nDriveDistance += (s32)fDist;
        gpSaveData[nProfile].bChanged = 1;
    }
    if (GM_CheckForBallInHole(nPlayer) && gPlayers[nPlayer].club == 25) {
        nPutt = 3.0f * gPlayers[nPlayer].distanceToPin;
        if (nPutt > gPlayers[nPlayer].longestputt) {
            gPlayers[nPlayer].longestputt = nPutt;
        }
        if (gpSaveData[nProfile].bActive && nPutt > gpSaveData[nProfile].nLongestPutt) {
            gpSaveData[nProfile].nLongestPutt = nPutt;
        }
    }
}

// After every shot (GM_PlayerTookShot calls it last), unless mulligans are on: the shot's bonus flags
// carry into the hole's. hitSandThisShot sets hitSandThisHole; hitWaterThisShot sets hitWaterThisHole
// and ROUNDEVENT_HIT_WATER; a ball on the green or in the hole sets madeittogreen, and
// ROUNDEVENT_DROVE_GREEN when that happened on the hole's first stroke of a par 4 or more.
void GM_RecordBonusShotStats(int nPlayer) {
    int nLie;
    int nStrokes;
    int nPar;

    if (GM_GetMulligans() == GM_MULLIGANS_NONE) {
        nLie = gPlayers[nPlayer].ball.nLie;
        if (gPlayers[nPlayer].hitSandThisShot) {
            gPlayers[nPlayer].hitSandThisHole = 1;
        }
        if (gPlayers[nPlayer].hitWaterThisShot) {
            gPlayers[nPlayer].hitWaterThisHole = 1;
            gPlayers[nPlayer].roundEventFlag |= ROUNDEVENT_HIT_WATER;
        }
        if (nLie == LIE_GREEN_e || nLie == LIE_INCUP_e) {
            gPlayers[nPlayer].madeittogreen = 1;
        }
        nStrokes = gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()];
        nPar = GM_GetCurrentHolePar();
        if (nStrokes == 1 && nPar >= 4 && gPlayers[nPlayer].madeittogreen) {
            gPlayers[nPlayer].roundEventFlag |= ROUNDEVENT_DROVE_GREEN;
        }
    }
}

// The player's hole is over (holed, or picked up at the stroke limit; GM_PlayerTookShot): it is marked
// in gpGame->bHoleCompleted and, when gpGame->bRecordHoleStats allows it, no challenge runs and
// mulligans are off, added to the profile's statistics: fairways (par 4 and 5 holes nFairways, hit
// nFairwaysHit: fairways), greens in regulation (nHoles, hit nGreensHit: gir), putts (holes
// with fewer than 10: nPuttHoles, their putts nPutts) and the score against par (nHolesInOne hole in
// one, nAlbatrosses albatross, nEagles eagle, nBirdies birdie, nPars par, nBogeys bogey, nDoubleBogeys
// worse). An eagle or better on a par 5 is marked, with the date, in the profile's par-5 table
// (bPar5Eagled, nPar5EagleDate). The profile is flagged as changed (bChanged).
void GM_RecordIndividualHoleStats(int nPlayer) {
    int nProfile;
    int nPar;
    int nDiff;
    int nDate;
    int nMarked;
    f32 dx;
    f32 dz;
    s32 nMonth;
    s32 nDay;
    s32 nYear;
    s32 nHour;
    s32 nMinute;
    s32 nSecond;
    s32 nMsec;

    gpGame->bHoleCompleted[nPlayer][GM_GetCurrentHoleIndex()] = 1;
    if (gpGame->bRecordHoleStats) {
        switch (PlayNow_IsChallengeRunning()) {    // fake match: as in GM_RecordIndividualRoundStats
        case 0:
            break;
        default:
            return;
        }
        if (GM_GetMulligans() == GM_MULLIGANS_NONE) {
            f32* pPos = gPlayers[nPlayer].ball.vPos;

            // How far the ball ended from Pos; the result is not used.
            dx = pPos[0] - gPlayers[nPlayer].Pos[0];
            dz = pPos[2] - gPlayers[nPlayer].Pos[2];
            Math_Sqrt(dx * dx + dz * dz);
            nProfile = gPlayers[nPlayer].PlayerID;
            nPar = GM_GetCurrentHolePar();
            if (gpSaveData[nProfile].bActive) {
                gpSaveData[nProfile].bChanged = 1;
            } else {
                return;
            }
            if (nPar == 4 || nPar == 5) {
                if (gPlayers[nPlayer].fairways[GM_GetCurrentHoleIndex()]) {
                    gpSaveData[nProfile].nFairways++;
                    gpSaveData[nProfile].nFairwaysHit++;
                } else {
                    gpSaveData[nProfile].nFairways++;
                }
            }
            if (gPlayers[nPlayer].gir[GM_GetCurrentHoleIndex()]) {
                gpSaveData[nProfile].nHoles++;
                gpSaveData[nProfile].nGreensHit++;
            } else {
                gpSaveData[nProfile].nHoles++;
            }
            if (gPlayers[nPlayer].putts[GM_GetCurrentHoleIndex()] < 10) {
                gpSaveData[nProfile].nPuttHoles++;
                gpSaveData[nProfile].nPutts += gPlayers[nPlayer].putts[GM_GetCurrentHoleIndex()];
            }
            nDiff = gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] - GM_GetCurrentHolePar();
            if (gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] == 1) {
                gpSaveData[nProfile].nHolesInOne++;
            } else if (nDiff == -3) {
                gpSaveData[nProfile].nAlbatrosses++;
            } else if (nDiff == -2) {
                gpSaveData[nProfile].nEagles++;
            } else if (nDiff == -1) {
                gpSaveData[nProfile].nBirdies++;
            } else if (nDiff == 0) {
                gpSaveData[nProfile].nPars++;
            } else if (nDiff == 1) {
                gpSaveData[nProfile].nBogeys++;
            } else if (nDiff > 1) {
                gpSaveData[nProfile].nDoubleBogeys++;
            }
            if (gpSaveData[nProfile].bActive && nPar == 5 &&
                gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] <= 3) {
                nMarked = GM_ConvertCourseAndHoleToPar5EagleIndex(gpGame->nCurCourse, Game_GetCurHoleNum());
                RTClock_GetCurrentTime(&nMonth, &nDay, &nYear, &nHour, &nMinute, &nSecond, &nMsec);
                nDate = FE_DateToInt(nMonth, nDay, nYear);
                if (nMarked != -1) {
                    UserInfo_SetPar5EagleStat(&gpSaveData[nProfile], PAR5STAT_EAGLED, nMarked, 1);
                    UserInfo_SetPar5EagleStat(&gpSaveData[nProfile], PAR5STAT_DATE, nMarked, nDate);
                }
            }
        }
    }
}

// At the end of the round (its last hole, outside a playoff; GM_EndOfGolferTurn_HoleFinished), when
// gpGame->bRecordGameStats allows it, no challenge runs and mulligans are off: a full round is counted
// in the profile (nRounds), and in stroke play (gpGame->nScoringType GM_SCORING_STROKES) also in
// nStrokeRounds, with its strokes added to nStrokeRoundStrokes and kept as the best round (nBestRound)
// when lower. The profile is flagged as changed (bChanged).
void GM_RecordIndividualRoundStats(int nPlayer) {
    PlayerNumber_t nProfile;
    int nStrokes;

    if (gpGame->bRecordGameStats) {
        // fake match: a plain "if (...) return" folds the branch over a branch
        switch (PlayNow_IsChallengeRunning()) {
        case 0:
            break;
        default:
            return;
        }
        if (GM_GetMulligans() == GM_MULLIGANS_NONE) {
            nProfile = gPlayers[nPlayer].PlayerID;
            if (gpSaveData[nProfile].bActive) {
                if (GM_FullRoundOfGolf()) {
                    gpSaveData[nProfile].nRounds++;
                    if (gpGame->nScoringType == GM_SCORING_STROKES) {
                        nStrokes = GM_GetPlayerRoundStrokes(nPlayer);
                        gpSaveData[nProfile].nStrokeRounds++;
                        gpSaveData[nProfile].nStrokeRoundStrokes += nStrokes;
                        if (gpSaveData[nProfile].nBestRound == 0) {
                            gpSaveData[nProfile].nBestRound = nStrokes;
                        } else if (nStrokes < gpSaveData[nProfile].nBestRound) {
                            gpSaveData[nProfile].nBestRound = nStrokes;
                        }
                    }
                }
                gpSaveData[nProfile].bChanged = 1;
            }
        }
    }
}

// How many awards the last shot, putt or hole goal check listed (gNumAwards).
s32 Earnings_GetNumAwards(void) {
    return gNumAwards;
}

// Award i of those the shot goal check listed (gShotAwards).
s32 Earnings_GetShotAwardId(s32 i) {
    return gShotAwards[i];
}

// Award i of those the putt goal check listed (gPuttAwards).
s32 Earnings_GetPuttAwardId(s32 i) {
    return gPuttAwards[i];
}

// Award i of those the hole goal check listed (gHoleAwards).
s32 Earnings_GetHoleAwardId(s32 i) {
    return gHoleAwards[i];
}

// Whether the player has earned PGA TOUR award nAward (23..38; any other gives 0), with mulligans
// off and an active profile. nPlayer indexes gpSaveData directly (not through Player.PlayerID) and is
// passed on as the player too. The season awards need the season over (the last round of the last
// event) and 15 or more events played: 24 a top 25 in every event played, 25 leading 15 of the 28
// tour statistics, 26 leading the par 3, 4 and 5 birdie statistics, 27 over 4.25 birdies a round,
// 30 under par in every event played, 33 a scoring average under 68.17. The others at any time: 23
// more than 18 holes in one (SaveProfile.nHolesInOne), 28 gold in the special Play Now challenge
// (PlayNow_IsSpecialChallenge, PlayNow_GetMedal), 29 leading the career money list, 31 tour.nWinStreak over
// 11, 32 a round under 59 strokes, 34 more than 100 events (nEventsStarted) with over 28% won, 35
// nParRoundStreak over 66, 36 nMajorWins over 18, 37 ten or more wins in a season, 38 more season
// winnings than Tiger Woods's $9,188,321 of 2000.
u8 Earnings_IsTourAwardEarned(int nPlayer, int nAward) {
    SaveProfile* pProfile;
    u8 bSeasonEnd;
    u8 bFullSeason;
    int i;
    int nLeads;
    GM_Pga_StatCounts* pStats;
    SeasonInfo* pTour;

    if (GM_GetMulligans() != GM_MULLIGANS_NONE) return 0;
    pProfile = &gpSaveData[nPlayer];
    if (!pProfile->bActive) return 0;
    pStats = &pProfile->tour.aStats[PGA_USER_GOLFER];
    pTour = &pProfile->tour;
    if ((pProfile->tour.nEvent == -1 || GameModeDriverPGATour_GetNextEvent() == -1) &&
        pProfile->tour.nRound + 1 == GameModeDriverPGATour_GetRounds(pProfile->tour.nEvent)) {
        bSeasonEnd = 1;
    } else {
        bSeasonEnd = 0;
    }
    // fake match: the (int) changes nothing in C, but gives EA's signed compare (srawi; subfc; adde)
    bFullSeason = (int)pStats->nEvents >= PGA_FULL_SEASON_EVENTS;

    switch (nAward) {
    case 23:
        return pProfile->nHolesInOne > 18;
    case 24:
        // Top 25 in every tournament played.
        if (bSeasonEnd && bFullSeason) {
            for (i = 0; i < GM_PgaTourMode_GetNEvents(); i++) {
                if (pProfile->tour.aEvents[i].nUserRankType == GM_PGA_RANKTYPE_DID_NOT_PLAY) continue;
                if (pProfile->tour.aEvents[i].nUserRankType == GM_PGA_RANKTYPE_PLACED &&
                    pProfile->tour.aEvents[i].nUserRank <= 25) continue;
                return 0;
            }
            return 1;
        }
        return 0;
    case 25:
        // Leads the tour in 15 statistics.
        if (bSeasonEnd && bFullSeason) {
            nLeads = 0;
            for (i = 0; i < GM_PGA_STAT_SIMPLE_COUNT; i++) {
                if (GM_PgaTourSim_IsLeaderForStat(nPlayer, PGA_USER_GOLFER, i)) {
                    nLeads++;
                }
            }
            if (nLeads >= 15) return 1;
        }
        return 0;
    case 26:
        if (bSeasonEnd && bFullSeason && GM_PgaTourSim_IsLeaderForStat(nPlayer, PGA_USER_GOLFER, GM_PGA_STAT_PAR3BIRDS) &&
            GM_PgaTourSim_IsLeaderForStat(nPlayer, PGA_USER_GOLFER, GM_PGA_STAT_PAR4BIRDS) &&
            GM_PgaTourSim_IsLeaderForStat(nPlayer, PGA_USER_GOLFER, GM_PGA_STAT_PAR5BIRDS)) {
            return 1;
        }
        return 0;
    case 27:
        if (bSeasonEnd && bFullSeason &&
            GM_PgaTourSim_GetStatValueFromGolferID(nPlayer, PGA_USER_GOLFER,
                                                   GM_PGA_STAT_BIRDIESPERROUND) > 4.25f) {
            return 1;
        }
        return 0;
    case AWARD_SPECIAL_CHALLENGE:
        if (PlayNow_IsSpecialChallenge() && PlayNow_GetMedal() == CHALLENGE_MEDAL_GOLD) return 1;
        return 0;
    case 29:
        return GM_PgaTourSim_IsLeaderForStat(nPlayer, PGA_USER_GOLFER, GM_PGA_STAT_CAREER_WINNINGS) != 0;
    case 30:
        // Under par in every tournament played.
        if (bSeasonEnd && bFullSeason) {
            for (i = 0; i < GM_PgaTourMode_GetNEvents(); i++) {
                if (pProfile->tour.aEvents[i].nUserRankType == GM_PGA_RANKTYPE_DID_NOT_PLAY) continue;
                if (pProfile->tour.aEvents[i].nUserRankType == GM_PGA_RANKTYPE_PLACED &&
                    pProfile->tour.aEvents[i].nUserScore < pProfile->tour.aEvents[i].nEventPar) continue;
                return 0;
            }
            return 1;
        }
        return 0;
    case 31:
        return pTour->nWinStreak > 11;
    case 32:
        return GM_GetPlayerRoundStrokes(nPlayer) < 59;
    case 33:
        if (bSeasonEnd && bFullSeason &&
            GM_PgaTourSim_GetStatValueFromGolferID(nPlayer, PGA_USER_GOLFER, GM_PGA_STAT_SCORING) < 68.17f) {
            return 1;
        }
        return 0;
    case 34:
        if (pTour->nEventsStarted > 100 && (f32)pStats->nCareerWins / (f32)pTour->nEventsStarted > 0.28f) {
            return 1;
        }
        return 0;
    case 35:
        return pTour->nParRoundStreak > 66;
    case 36:
        return pTour->nMajorWins > 18;
    case 37:
        return pStats->nSeasonWins > 9;
    case 38:
        // Tiger Woods's season record, $9,188,321 in 2000.
        return pStats->seasonWinnings > 9188321;
    }
    return 0;
}

// The message index of award i (gAwardMessageIds): awards 0..22 are their own; the PGA TOUR awards
// 23..38 index the tour awards' message list (GUI_QUEUE_TOUR_AWARD).
static s32 Earnings_GetAwardMessageId(s32 i) {
    return gAwardMessageIds[i];
}
