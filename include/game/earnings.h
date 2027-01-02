// earnings.h: the prize table (gEarningsTable, 0x22F0 bytes, loaded from the 'ERN ' stream by
// Earnings.c) and the functions of Earnings.c. Multipliers are percentages (100 = x1), but for the
// courses', which are whole factors. Prizes that depend on a golfer are indexed by earnings rating
// (GM_Earnings_RateGolfer, 0..25).

#ifndef GAME_EARNINGS_H
#define GAME_EARNINGS_H

#include "game_types.h"
#include "platform.h"
#include "golfer.h"
#include "game/save.h"
#include "game/modes/ladder.h"

#define NUM_EARNINGS_RATINGS 26  // GM_Earnings_CapRating caps a rating at 25
#define EARNINGS_MAX_MARGIN  5   // the most strokes, points or holes a win's margin is paid for

// Beating a CPU golfer of one rating: in stroke play, Stableford and best ball, and in match play
// (GM_Earnings_GetStrokeWinnings).
typedef struct StrokePrize {
    s32  nBase;                 // 0x0  the prize for a win
    s32  nPerStroke;            // 0x4  and for each stroke, point or hole of the margin
} StrokePrize;

// A skin's value at one rating (GM_Earnings_GetSkinsHoleValue).
typedef struct SkinsValue {
    s32  aValue[4];             // 0x00  holes 1..6, 7..12, 13..17, 18
    s32  nMenuPrize;            // 0x10  the prize the menus show for a skins game
} SkinsValue;

// A ladder event's prize (LadderedMode.c).
typedef struct MatchPrize {
    s32  nBase;                 // 0x0  for the win
    s32  nPerHole;              // 0x4  and for each hole of the margin
    s32  nBio;                  // 0x8  the EA Sports Bio accomplishment the win posts (aBio), -1 none
} MatchPrize;

// An EA Sports Bio accomplishment the game posts (0x48 bytes): a value and its text ("Won The Long
// Drive Challenge Trophy Ball"), handed to EASBio_SetAccomplishment.
typedef struct BioAccomplishment {
    s32  nValue;                // 0x00
    char szName[0x44];          // 0x04
} BioAccomplishment;

#define AWARD_MONEY_PRIZE SAVE_NUM_AWARDS   // a goal's nAward: it pays money, no award
#define NUM_BIO_ACCOMPLISHMENTS 49  // 0xA54..0x181C: GM_Earnings_CheckShotGoals's shot goals start at 0x1860

// A shot goal (0x34 bytes, GM_Earnings_CheckShotGoals): what a shot must show when it stops to earn
// an award, or a money prize (AWARD_MONEY_PRIZE). Laid out as PuttGoal, with more ball tests.
typedef struct ShotGoal {
    s32  nId;                   // 0x00  goals with the same nonzero id compete: the biggest nValue is kept
    u32  uModes;                // 0x04  the game modes it counts in, a bit per mode
    u8   unk08;                 // 0x08
    u8   uPars;                 // 0x09  the hole's pars it counts on: bit 0 par 3, 1 par 4, 2 par 5
    u8   uShotKinds;            // 0x0A  a bit per Player.type
    u8   uLies;                 // 0x0B  a bit per Earnings_GetSurfaceClassBit class of the ground
                                //        the shot left
    f32  fMinInitialPinDistance; // 0x0C  the least GameAnalysis_GetInitialDistanceToPin may return
    u8   uBallLies;             // 0x10  a bit per Earnings_GetLieBit class of the ball's lie
    f32  fMinShotDistance;      // 0x14  the least GameAnalysis_GetCurrentBallFlightDistance (the shot's
                                //       length) may return
    f32  fMaxFinalPinDistance;  // 0x18  the most GameAnalysis_GetCurrentDistanceToPin (the distance from the
                                //       pin) may return, 0 any
    u32  uClubs;                // 0x1C  a bit per Player.club
    u16  uFlags;                // 0x20  more tests, a bit each (GM_Earnings_CheckShotGoals)
    u8   uMults;                // 0x22  the multipliers a prize takes (as PuttGoal.uMults)
    u8   unk23;                 // 0x23
    s32  nValue;                // 0x24  the money prize, else what ranks goals with the same id
    u8   unk28;                 // 0x28
    s8   nAward;                // 0x29  the award it gives (GM_Earnings_AwardThisTrophyBallToUser),
                                //        or AWARD_MONEY_PRIZE
    s8   nPrizeMessage;         // 0x2A  kept with a money prize (gShotPrizeMsgs)
    u8   unk2B;                 // 0x2B
    u8   bEnabled;              // 0x2C
    u8   unk2D[3];              // 0x2D
    s32  nBio;                  // 0x30  the EA Sports Bio accomplishment it posts (aBio), -1 none
} ShotGoal;

#define NUM_SHOT_GOALS 15

// A putt goal (0x24 bytes, GM_Earnings_CheckPuttGoals): what a hole must show when the putt drops
// to earn an award, or a money prize (AWARD_MONEY_PRIZE).
typedef struct PuttGoal {
    s32  nId;                   // 0x00  goals with the same nonzero id compete: the biggest nValue is kept
    u32  uModes;                // 0x04  the game modes it counts in, a bit per mode
    u8   unk08;                 // 0x08
    u8   uPars;                 // 0x09  the hole's pars it counts on: bit 0 par 3, 1 par 4, 2 par 5
    u8   uShotKinds;            // 0x0A  a bit per Player.type
    u8   uLies;                 // 0x0B  a bit per Earnings_GetSurfaceClassBit class of the ground
                                //        the shot left
    f32  fMinInitialPinDistance; // 0x0C  the least GameAnalysis_GetInitialDistanceToPin may return
    u32  uClubs;                // 0x10  a bit per Player.club
    u8   uFlags;                // 0x14  more tests, a bit each (GM_Earnings_CheckPuttGoals)
    s8   nMaxPutts;             // 0x15  the most putts on the hole, 0 any
    s8   nScore;                // 0x16  the score on the hole it takes (GM_Earnings_CheckPuttGoals), 0 any
    u8   uMults;                // 0x17  the multipliers a prize takes: bit 0 course, 1 tee, 2 pin set,
                                //        3 TOUR card
    s32  nValue;                // 0x18  the money prize, else what ranks goals with the same id
    s8   nAward;                // 0x1C  the award it gives (GM_Earnings_AwardThisTrophyBallToUser),
                                //        or AWARD_MONEY_PRIZE
    s8   nPrizeMessage;         // 0x1D  kept with a money prize (gPuttPrizeMsgs)
    u8   unk1E;                 // 0x1E
    u8   bEnabled;              // 0x1F
    s32  nBio;                  // 0x20  the EA Sports Bio accomplishment it posts (aBio), -1 none
} PuttGoal;

#define NUM_PUTT_GOALS 18

// A hole goal (0x2C bytes, GM_Earnings_CheckHoleGoals): what the round must show when a hole is
// finished to earn an award, or a money prize (AWARD_MONEY_PRIZE). The counts are minimums, 0 for any.
typedef struct HoleGoal {
    s32  nId;                   // 0x00  goals with the same nonzero id compete: the biggest nValue is kept
    u32  uModes;                // 0x04  the game modes it counts in, a bit per mode
    s8   bEachHole;             // 0x08  checked after each hole (else only when the round is over)
    s8   aToPar[5];             // 0x09  holes finished at par, -1, -2 and -3 or better, and in one
                                //       (GameAnalysis_CountTotalHoleScores)
    s8   aRun[5];               // 0x0E  the same as runs of holes in a row
                                //       (GameAnalysis_CountStreakHoleScores)
    s8   nFairways;             // 0x13  holes counted by GameAnalysis_CountTotalFairways (at most the
                                //       course's GM_CurrentCourseTotalPar4andPar5Holes)
    s8   nGreensHit;            // 0x14  holes counted by GameAnalysis_CountTotalGIRs
    s8   nFairwayRun;           // 0x15  the run GameAnalysis_CountStreakFairways finds
    s8   nGreenRun;             // 0x16  the run GameAnalysis_CountStreakGIRs finds
    s8   nPutts;                // 0x17  the least putts over the round (GameAnalysis_CountTotalPutts), 0 any
    s8   nMaxStrokes;           // 0x18  the most strokes over the round (GM_GetPlayerRoundStrokes)
    u8   bMidRound;             // 0x19  counts on every hole; clear, only at the end (the full round's 18th
                                //       hole, or after the round)
    u8   unk1A;                 // 0x1A
    s8   nKind;                 // 0x1B  a whole-round test: 1 GM_Earnings_CheckEagleEveryPar5,
                                //       2 GM_Earnings_CheckWinAllTournaments, 3 never,
                                //       4 GM_Earnings_CheckFirstTournamentWin, 5 no hole over par,
                                //       6 under the course's par
    u8   uMults;                // 0x1C  the multipliers a prize takes (as PuttGoal.uMults)
    u8   unk1D[3];              // 0x1D
    s32  nValue;                // 0x20  the money prize, else what ranks goals with the same id
    s8   nAward;                // 0x24  the award it gives (GM_Earnings_AwardThisTrophyBallToUser),
                                //        or AWARD_MONEY_PRIZE
    s8   nPrizeMessage;         // 0x25  kept with a money prize (gHolePrizeMsgs)
    u8   unk26;                 // 0x26
    u8   bEnabled;              // 0x27
    s32  nBio;                  // 0x28  the EA Sports Bio accomplishment it posts (aBio), -1 none
} HoleGoal;

#define NUM_HOLE_GOALS 29
#define NUM_MINI_PRIZES 20
#define MINI_PRIZE_ALL_TARGETS 999      // MiniPrize.nId: the row with the prizes for hitting every target

// A row of the mini-game table (0x1C bytes): what landing on a surface is worth in the target
// games (modes 12, 13, 15, 16, 17). One row holds the prizes for hitting every target instead.
typedef struct MiniPrize {
    s32  nId;                   // 0x00  a surface (SURFACE_*), or MINI_PRIZE_ALL_TARGETS
    s32  nTimedPoints;          // 0x04  points in modes 12 and 13
    s32  nTargetPoints;         // 0x08  points in mode 16
    s32  nTargetToTargetPoints; // 0x0C  points in mode 17
    s32  nHorsePoints;          // 0x10  points in mode 15
    s32  nTimeOrMeter;          // 0x14  seconds in mode 13, bonus-meter points in mode 12
    s32  nBallsOrMultiplier;    // 0x18  balls in mode 17, the shot multiplier in mode 12
} MiniPrize;

// What unlocks a course (8 bytes): the money it takes, and the EA Sports Bio accomplishment
// ("Unlocked A Course") posted with it.
typedef struct CoursePrice {
    s32  nPrice;                // 0x0  the profile's money (SaveProfile.nTotalCash) that unlocks it
    s32  nBio;                  // 0x4  aBio index, -1 none
} CoursePrice;

// The prices' rows are the course numbers, but for the last ones. Row 22 unlocks nothing.
#define NUM_COURSE_PRICES            24
#define COURSE_PRICE_TIGERS_DREAM_18 21
#define COURSE_PRICE_SLOT_21         23     // course slot 21 (COURSE_NA)

// The payout multipliers are one table of 29 (EarningsTable.aMult; GameUICommands.c's GM_vGetWrapupData
// indexes it across the groups). Where each group starts:
#define EARN_MULT_COURSE 0      // 16: the course multiplier (x1..x4) per course, in the order of
                                //     GM_Earnings_GetCourseModifier
#define EARN_MULT_TEE    16     // 3: the tee percentage, as [2 - nTeeSet] (tee set 3 pays as 1)
#define EARN_MULT_PINSET 19     // 4: the percentage for the hole's pin set (gpGame->nPinSet) 0..3
#define EARN_MULT_TOUR   23     // 6: the TOUR card percentage per level 1..6 (level 0 pays as 1)
#define EARN_NUM_MULTS   29

// A row of the first table (12 bytes): a range of values and what it maps to. A menu message
// (GM_vLookUpEarningsRange) looks a value up: the first row with nMin - 1 <= value <= nMax gives nResult.
typedef struct EarningsRange {
    s32  nMin;                  // 0x0
    s32  nMax;                  // 0x4
    s32  nResult;               // 0x8
} EarningsRange;

#define NUM_EARNINGS_RANGES 23

typedef struct EarningsTable {
    EarningsRange aRange[NUM_EARNINGS_RANGES];      // 0x000
    CoursePrice aCoursePrice[NUM_COURSE_PRICES];     // 0x114  per course (SaveProfile.aCourseUnlocked)
    StrokePrize aStrokePrize[NUM_EARNINGS_RATINGS];  // 0x1D4  per rating of the beaten golfer
    SkinsValue aSkins[NUM_EARNINGS_RATINGS];         // 0x2A4  per best rating in the game
    u8   unk4AC[0x5E4 - 0x4AC];
    MatchPrize aLadderPrize[LADDER_NUM_EVENTS];     // 0x5E4  per ladder event
    MiniPrize aMini[NUM_MINI_PRIZES]; // 0x710
    s32  aMult[EARN_NUM_MULTS]; // 0x940  the payout multipliers, one table (EARN_MULT_...)
    s32  aAwardPrizes[12];      // 0x9B4  the prize money of awards (trophy balls) 0..11; only the menus read
                                //        it
    s32  nAllMedalsPrize;       // 0x9E4  paid with AWARD_ALL_MEDALS (PlayNowMode.c)
    u8   unk9E8[0x9F0 - 0x9E8];
    s32  nLadderDone;           // 0x9F0  paid when the last ladder event is won
    u8   unk9F4[0xA24 - 0x9F4];
    s32  nSpecialChallengePrize; // 0xA24  paid with AWARD_SPECIAL_CHALLENGE (PlayNowMode.c)
    u8   unkA28[0xA54 - 0xA28];
    BioAccomplishment aBio[NUM_BIO_ACCOMPLISHMENTS];    // 0xA54
    u8   unk181C[0x1860 - 0x181C];
    ShotGoal aShotGoal[NUM_SHOT_GOALS];                 // 0x1860
    PuttGoal aPuttGoal[NUM_PUTT_GOALS];                 // 0x1B6C
    HoleGoal aHoleGoal[NUM_HOLE_GOALS];                 // 0x1DF4
} EarningsTable;
LAYOUT_ASSERT(EarningsTable, 0x22F0);

extern EarningsTable gEarningsTable;

// Earnings.c
void GM_Earnings_FreeStreamMemory(void);
void EarningsInfo_RegisterStreamClients(void);
void EarningsInfo_UnRegisterStreamClients(void);
s32  GM_Earnings_TournamentPayout(int purse, int firstPrize, int place);   // place counts from 0
void GM_Earnings_AwardMoney(int winner, int moneyWon, CourseMoneyTracking* tracking);   // NULL: none
// What the winner earns. baseearned gets the prize without the bonus for the margin.
int  GM_Earnings_GetStrokeWinnings(int winner, int loser, int pointsAhead, int* baseearned);
int  GM_Earnings_GetStrokeWinningsTeam(int winner, int loser, int pointsAhead, int* baseearned);
int  GM_Earnings_GetLadderWinnings(int winner, int loser, int pointsAhead, s32* baseearned);
void GM_Earnings_AwardDoubleMoney(int nPlayer, int nMoney);
int  GM_GetHighestRatedGolfer(void);                // the highest earnings rating among the players
int  GM_Earnings_RateGolfer(int PlayerID);
int  GM_GetGolferMoneyRating(int golfer);
s32  GM_Earnings_GetSkinsHoleValue(int CPUGolferLevel, int holeNum);   // for an earnings rating
void EarningsManager_CheckShotAwards(int PlayerID);
void EarningsManager_CheckEndOfHoleAwards(int PlayerID);
void EarningsManager_CheckEndOfGameAwards(int PlayerID, u8 bGameIsOver);
void GM_Earnings_CheckShotGoals(int nPlayer, Ball* pBall, u8 bPreview);
void GM_Earnings_CheckPuttGoals(int nPlayer, u8 bPreview);
void GM_Earnings_CheckHoleGoals(int nPlayer, u8 bPreview, u8 bRoundOver);
s32  GM_Earnings_ComputeBonusModifiers(s32 nPoints, int nPlayer, u8 bCourse, u8 bTee, u8 bHole,
                                       CourseMoneyTracking* pMoney);
f32  GM_Earnings_GetCourseModifier(void);
int  GM_Earnings_ComputeTOURCardModifiers(int nReward, int nPlayer, CourseMoneyTracking* pMoney);
u8   GM_Earnings_AwardTrophyBall(int nPlayer, int nAward);   // gives the award unless the player has it
s32  Earnings_CheckShotAwards(int nPlayer, Ball* pBall, u8 b);
s32  Earnings_CheckPuttAwards(int nPlayer, Ball* pBall, u8 b);   // pBall is not used
u8   GM_Earnings_GiveAwardToUser(PlayerNumber_t nPlayer, Award* pAward);    // 1 if it was not won before
int  HighScoreRecords_GetEndOfShotRecord(int nPlayer, Ball* pBall, int a, u8 bCountStroke, u8 bAll);
int  HighScoreRecords_GetEndOfHoleRecord(int nPlayer, Ball* pBall, int a, u8 bCountStroke, u8 bAll);
// Whether nValue and szName are already among the top five of a record: kind i of course k's
// records, or table i of aSkillZoneRecords[k] / aLongDriveRecords[k] (HighScoreRecords_GetSkillZoneRecordType
// and Earnings_GetLongDriveRecordType give the table). MC.c tests the u8 result.
u8   HighScoreRecords_RecordExist(int i, int nValue, const char* szName, int k);
u8   HighScoreRecords_SkillZoneRecordExist(int i, int nValue, const char* szName, int k);
u8   HighScoreRecords_LongDriveRecordExist(int i, int nValue, const char* szName, int k);
// Offer nValue and szName to record kind nKind of the table that the game mode and
// gpGame->nCurHoleNum pick (MC.c sets both to reach aSkillZoneRecords and aLongDriveRecords, and
// passes nPlayer PLAYER_NONE). Returns a RecordPlace.
int  HighScoreRecords_CheckRecord(int nKind, int nValue, int bSave, const char* szName, int nPlayer);
void GM_ClearShotBonusStats(int nPlayer);  // clear the player's flags hitObstacle..hitSandThisShot
void GM_ClearHoleBonusStats(int nPlayer);  // clear GM_RecordBonusShotStats's flags (hitSandThisHole..
                                           // madeittogreen)
void GM_ClearGameBonusStats(int nPlayer);  // clear the player's money breakdown for the round
u8   HighScoreRecords_CheckRecordGameSetting(int nKind);    // whether records of a kind count now
void GM_RecordIndividualShotStats(int nPlayer);
void GM_RecordBonusShotStats(int nPlayer);
void GM_RecordIndividualHoleStats(int nPlayer);
void GM_RecordIndividualRoundStats(int nPlayer);
s32  Earnings_GetNumAwards(void);                   // how many awards the last goal check listed
s32  Earnings_GetShotAwardId(s32 i);
s32  Earnings_GetPuttAwardId(s32 i);
s32  Earnings_GetHoleAwardId(s32 i);
u8   Earnings_IsTourAwardEarned(int nPlayer, int nAward);

#endif
