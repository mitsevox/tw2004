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
typedef struct t_CASH_StrokeEarnings {
    s32  nBase;                 // 0x0  the prize for a win
    s32  nPerStroke;            // 0x4  and for each stroke, point or hole of the margin
} t_CASH_StrokeEarnings;

// A skin's value at one rating (GM_Earnings_GetSkinsHoleValue).
typedef struct t_CASH_SkinsEarnings {
    s32  aValue[4];             // 0x00  holes 1..6, 7..12, 13..17, 18
    s32  nMenuPrize;            // 0x10  the prize the menus show for a skins game
} t_CASH_SkinsEarnings;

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

#define AWARD_MONEY_PRIZE SAVE_NUM_AWARDS   // a rule's nAward: it pays money, no award
#define NUM_BIO_ACCOMPLISHMENTS 49  // 0xA54..0x181C: the shot rules start at 0x1860

// The kinds of ground a bonus rule can ask for: bits of its uLies and uBallLies.
typedef enum t_BonusShot_Lies {
    BONUSLIE_TEE = 0,
    BONUSLIE_FAIRWAY,           // the fringe too, for a ball's lie
    BONUSLIE_ROUGH,
    BONUSLIE_SAND,
    BONUSLIE_GREEN,
    BONUSLIE_INCUP,             // only for a ball's lie
    BONUSLIE_OTHER              // for a ball's lie: cart path, water and out of bounds
} t_BonusShot_Lies;

// The hole's pars a bonus rule counts on: bits of its uPars.
typedef enum t_Bonus_Pars {
    BONUSPAR_3 = 0,
    BONUSPAR_4,
    BONUSPAR_5
} t_Bonus_Pars;

// The multipliers a bonus rule's money takes: bits of its uMults.
typedef enum t_Bonus_Modifiers {
    BONUSMULT_COURSE = 0,
    BONUSMULT_TEE,
    BONUSMULT_PINSET,
    BONUSMULT_TOURCARD
} t_Bonus_Modifiers;

// What else a shot rule asks of the shot: bits of t_Earnings_BonusShot_Rule.uFlags.
typedef enum t_BonusShot_Factors {
    BONUSSHOT_UNDER_GIR = 0,    // makes the green in less than regulation
    BONUSSHOT_GIR,              // makes the green in regulation
    BONUSSHOT_FAIRWAY_DRIVE,    // a drive onto the fairway or the green, or in
    BONUSSHOT_GREEN_NOT_MADE,   // the player had not made the green yet
    BONUSSHOT_HIT_OBSTACLE,
    BONUSSHOT_HIT_FLAG,
    BONUSSHOT_FIRST_STROKE,     // the hole's first stroke
    BONUSSHOT_ALL_GREENS,       // all 18 greens in regulation
    BONUSSHOT_ALL_FAIRWAYS      // every par 4 and par 5's fairway, of at least 10
} t_BonusShot_Factors;

// What else a hole rule asks of the hole: bits of t_Earnings_BonusHole_Rule.uFlags.
enum {
    BONUSHOLE_UNDER_GIR = 0,    // as the shot rules' bits
    BONUSHOLE_GIR,
    BONUSHOLE_FAIRWAY_DRIVE,
    BONUSHOLE_HIT_HAZARD = 4,   // sand or water on the way
    BONUSHOLE_HIT_FLAG,
    BONUSHOLE_SECOND_HOLE_IN_ONE    // a hole in one, and not the round's first
};

// The score on the hole a hole rule asks for (t_Earnings_BonusHole_Rule.nScore).
enum {
    BONUSSCORE_TRIPLE_BOGEY_OR_BETTER = 2,
    BONUSSCORE_DOUBLE_BOGEY,
    BONUSSCORE_BOGEY,
    BONUSSCORE_PAR_OR_BETTER,
    BONUSSCORE_BIRDIE,
    BONUSSCORE_EAGLE,           // } neither a hole in one
    BONUSSCORE_ALBATROSS,       // }
    BONUSSCORE_HOLE_IN_ONE
};

// What a game rule can ask beside its counts (t_Earnings_BonusGame_Rule.nKind).
enum {
    BONUSKIND_EAGLE_EVERY_PAR5 = 1,
    BONUSKIND_WIN_ALL_TOURNAMENTS,
    BONUSKIND_NEVER,            // no round earns it
    BONUSKIND_FIRST_TOURNAMENT_WIN,
    BONUSKIND_NO_BOGEYS,        // no hole over par
    BONUSKIND_UNDER_PAR         // the round under the course's par
};

// What a shot must show when it stops to earn an award, or a money prize (AWARD_MONEY_PRIZE). Laid out as
// t_Earnings_BonusHole_Rule, with more ball tests. 0x34 bytes.
typedef struct t_Earnings_BonusShot_Rule {
    s32  nId;                   // 0x00  rules with the same nonzero id compete: the biggest nValue is kept
    u32  uModes;                // 0x04  the game modes it counts in, a bit per mode
    u8   unk08;                 // 0x08
    u8   uPars;                 // 0x09  the hole's pars it counts on, a bit each (BONUSPAR_3...)
    u8   uShotKinds;            // 0x0A  a bit per Player.type
    u8   uLies;                 // 0x0B  the ground the shot was played from, a bit each (t_BonusShot_Lies)
    f32  fMinInitialPinDistance; // 0x0C  the least GameAnalysis_GetInitialDistanceToPin may return
    u8   uBallLies;             // 0x10  the ball's lie, a bit each (t_BonusShot_Lies)
    f32  fMinShotDistance;      // 0x14  the least GameAnalysis_GetCurrentBallFlightDistance (the shot's
                                //       length) may return
    f32  fMaxFinalPinDistance;  // 0x18  the most GameAnalysis_GetCurrentDistanceToPin (the distance from the
                                //       pin) may return, 0 any
    u32  uClubs;                // 0x1C  a bit per Player.club
    u16  uFlags;                // 0x20  more tests, a bit each (BONUSSHOT_UNDER_GIR...)
    u8   uMults;                // 0x22  the multipliers a prize takes, a bit each (BONUSMULT_COURSE...)
    u8   unk23;                 // 0x23
    s32  nValue;                // 0x24  the money prize, else what ranks rules with the same id
    u8   unk28;                 // 0x28
    s8   nAward;                // 0x29  the award it gives (GM_Earnings_AwardThisTrophyBallToUser),
                                //        or AWARD_MONEY_PRIZE
    s8   nPrizeMessage;         // 0x2A  kept with a money prize (gShotPrizeMsgs)
    u8   unk2B;                 // 0x2B
    u8   bEnabled;              // 0x2C
    u8   unk2D[3];              // 0x2D
    s32  nBio;                  // 0x30  the EA Sports Bio accomplishment it posts (aBio), -1 none
} t_Earnings_BonusShot_Rule;

#define NUM_SHOT_RULES 15

// What a finished hole must show to earn an award, or a money prize (AWARD_MONEY_PRIZE). 0x24 bytes.
typedef struct t_Earnings_BonusHole_Rule {
    s32  nId;                   // 0x00  rules with the same nonzero id compete: the biggest nValue is kept
    u32  uModes;                // 0x04  the game modes it counts in, a bit per mode
    u8   unk08;                 // 0x08
    u8   uPars;                 // 0x09  the hole's pars it counts on, a bit each (BONUSPAR_3...)
    u8   uShotKinds;            // 0x0A  a bit per Player.type
    u8   uLies;                 // 0x0B  the ground the shot was played from, a bit each (t_BonusShot_Lies)
    f32  fMinInitialPinDistance; // 0x0C  the least GameAnalysis_GetInitialDistanceToPin may return
    u32  uClubs;                // 0x10  a bit per Player.club
    u8   uFlags;                // 0x14  more tests, a bit each (BONUSHOLE_UNDER_GIR...)
    s8   nMaxPutts;             // 0x15  the most putts on the hole, 0 any
    s8   nScore;                // 0x16  the score on the hole (BONUSSCORE_BIRDIE...), 0 any
    u8   uMults;                // 0x17  the multipliers a prize takes, a bit each (BONUSMULT_COURSE...)
    s32  nValue;                // 0x18  the money prize, else what ranks rules with the same id
    s8   nAward;                // 0x1C  the award it gives (GM_Earnings_AwardThisTrophyBallToUser),
                                //        or AWARD_MONEY_PRIZE
    s8   nPrizeMessage;         // 0x1D  kept with a money prize (gHolePrizeMsgs)
    u8   unk1E;                 // 0x1E
    u8   bEnabled;              // 0x1F
    s32  nBio;                  // 0x20  the EA Sports Bio accomplishment it posts (aBio), -1 none
} t_Earnings_BonusHole_Rule;

#define NUM_HOLE_RULES 18

// What the round must show, after a hole or when it is over, to earn an award, or a money prize
// (AWARD_MONEY_PRIZE). The counts are minimums, 0 for any. 0x2C bytes.
typedef struct t_Earnings_BonusGame_Rule {
    s32  nId;                   // 0x00  rules with the same nonzero id compete: the biggest nValue is kept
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
    s8   nKind;                 // 0x1B  one more test (BONUSKIND_EAGLE_EVERY_PAR5...), 0 none
    u8   uMults;                // 0x1C  the multipliers a prize takes, a bit each (BONUSMULT_COURSE...)
    u8   unk1D[3];              // 0x1D
    s32  nValue;                // 0x20  the money prize, else what ranks rules with the same id
    s8   nAward;                // 0x24  the award it gives (GM_Earnings_AwardThisTrophyBallToUser),
                                //        or AWARD_MONEY_PRIZE
    s8   nPrizeMessage;         // 0x25  kept with a money prize (gGamePrizeMsgs)
    u8   unk26;                 // 0x26
    u8   bEnabled;              // 0x27
    s32  nBio;                  // 0x28  the EA Sports Bio accomplishment it posts (aBio), -1 none
} t_Earnings_BonusGame_Rule;

#define NUM_GAME_RULES 29
#define NUM_MINI_PRIZES 20
#define MINI_PRIZE_ALL_TARGETS 999      // an nId below: the row with the prizes for hitting every target

// A row of the mini-game table (0x1C bytes): what landing on a surface is worth in the target games and in
// stroke play for points. One row holds the prizes for hitting every target instead.
typedef struct t_CASH_MiniGameEarnings {
    s32  nId;                   // 0x00  a surface (SURFACE_*), or MINI_PRIZE_ALL_TARGETS
    s32  nTimedPoints;          // 0x04  points in GM_StrokePoints_mode and GM_SkillZoneTimed_mode
    s32  nTargetPoints;         // 0x08  points in GM_SkillZoneTarget_mode
    s32  nTargetToTargetPoints; // 0x0C  points in GM_SkillZoneTargetToTarget_mode
    s32  nHorsePoints;          // 0x10  points in GM_SkillZoneHorse_mode
    s32  nTimeOrMeter;          // 0x14  seconds in GM_SkillZoneTimed_mode, bonus-meter points in
                                //       GM_StrokePoints_mode
    s32  nBallsOrMultiplier;    // 0x18  balls in GM_SkillZoneTargetToTarget_mode, the shot multiplier in
                                //       GM_StrokePoints_mode
} t_CASH_MiniGameEarnings;

// What unlocks a course (8 bytes): the money it takes, and the EA Sports Bio accomplishment
// ("Unlocked A Course") posted with it.
typedef struct t_CASH_CourseUnlockCost {
    s32  nPrice;                // 0x0  the profile's money (SaveProfile.nTotalCash) that unlocks it;
                                //      0 = unlocked at the first payout
    s32  nBio;                  // 0x4  aBio index, -1 none
} t_CASH_CourseUnlockCost;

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
    t_CASH_CourseUnlockCost aCoursePrice[NUM_COURSE_PRICES];    // 0x114  per course (COURSE_PRICE_*)
    t_CASH_StrokeEarnings aStrokePrize[NUM_EARNINGS_RATINGS];   // 0x1D4  per rating of the beaten golfer
    t_CASH_SkinsEarnings aSkins[NUM_EARNINGS_RATINGS];          // 0x2A4  per best rating in the game
    u8   unk4AC[0x5E4 - 0x4AC];
    MatchPrize aLadderPrize[LADDER_NUM_EVENTS];     // 0x5E4  per ladder event
    t_CASH_MiniGameEarnings aMini[NUM_MINI_PRIZES]; // 0x710
    s32  aMult[EARN_NUM_MULTS]; // 0x940  the payout multipliers, one table (EARN_MULT_...)
    s32  aAwardPrizes[12];      // 0x9B4  the prize money of awards (trophy balls) 0..11; only the menus read
                                //        it
    s32  nAllMedalsPrize;       // 0x9E4  paid with AWARD_ALL_MEDALS (PlayNowMode.c)
    u8   unk9E8[0x9F0 - 0x9E8];
    s32  nLadderDone;           // 0x9F0  paid with AWARD_WORLD_FINAL (LadderedMode.c)
    u8   unk9F4[0xA24 - 0x9F4];
    s32  nSpecialChallengePrize; // 0xA24  paid with AWARD_SPECIAL_CHALLENGE (PlayNowMode.c)
    u8   unkA28[0xA54 - 0xA28];
    BioAccomplishment aBio[NUM_BIO_ACCOMPLISHMENTS];    // 0xA54
    u8   unk181C[0x1860 - 0x181C];
    t_Earnings_BonusShot_Rule aShotRule[NUM_SHOT_RULES];    // 0x1860
    t_Earnings_BonusHole_Rule aHoleRule[NUM_HOLE_RULES];    // 0x1B6C
    t_Earnings_BonusGame_Rule aGameRule[NUM_GAME_RULES];    // 0x1DF4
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
void GM_Earnings_AwardDoubleMoney(int PlayerID, int nMoney);
int  GM_GetHighestRatedGolfer(void);                // the highest earnings rating among the players
int  GM_Earnings_RateGolfer(int PlayerID);
int  GM_GetGolferMoneyRating(int golfer);
s32  GM_Earnings_GetSkinsHoleValue(int CPUGolferLevel, int holeNum);   // for an earnings rating
void EarningsManager_CheckShotAwards(int PlayerID);
void EarningsManager_CheckEndOfHoleAwards(int PlayerID);
void EarningsManager_CheckEndOfGameAwards(int PlayerID, u8 bGameIsOver);
void EarningsManager_GetEndOfShotBonus(int PlayerID, Ball* ball, u8 predicted);
void EarningsManager_GetEndOfHoleBonus(int PlayerID, u8 predicted);
void EarningsManager_GetEndOfGameBonus(int PlayerID, u8 predicted, u8 bGameIsOver);
s32  GM_Earnings_ComputeBonusModifiers(s32 bonus, int PlayerID, u8 course, u8 tee, u8 pin,
                                       CourseMoneyTracking* tracking);
f32  GM_Earnings_GetCourseModifier(void);
int  GM_Earnings_ComputeTOURCardModifiers(int bonus, int PlayerID, CourseMoneyTracking* tracking);
u8   GM_Earnings_AwardTrophyBall(int winner, TrophyBall_t ball);    // whether the winner did not have it yet
s32  EarningsManager_GetEndOfShotTrophyBall(int PlayerID, Ball* ball, u8 predicted);
s32  EarningsManager_GetEndOfHoleTrophyBall(int PlayerID, Ball* ball, u8 predicted);    // ball is not used
u8   GM_Earnings_GiveAwardToUser(PlayerNumber_t PlayerID, Award* pAward);   // whether it was not won before
// How many places in the records the ball takes. With setrecord they are entered.
int  HighScoreRecords_GetEndOfShotRecord(int PlayerID, Ball* ball, int setrecord, u8 predicted,
                                         u8 firstPlaceOnly);
int  HighScoreRecords_GetEndOfHoleRecord(int PlayerID, Ball* ball, int setrecord, u8 predicted,
                                         u8 firstPlaceOnly);
// Whether the records already hold a result under the same name.
u8   HighScoreRecords_RecordExist(int recordType, int recordData, const char* username, int courseID);
u8   HighScoreRecords_SkillZoneRecordExist(int recordType, int recordData, const char* username, int hole);
u8   HighScoreRecords_LongDriveRecordExist(int recordType, int recordData, const char* username, int hole);
// Answers an HSR_RecordSetTypes_t.
int  HighScoreRecords_CheckRecord(int recordType, int recordData, int setrecord, const char* username,
                                  int PlayerID);
void GM_ClearShotBonusStats(int PlayerID);
void GM_ClearHoleBonusStats(int PlayerID);
void GM_ClearGameBonusStats(int PlayerID);          // the money won in the round
u8   HighScoreRecords_CheckRecordGameSetting(int recordType);   // whether the game can set one
void GM_RecordIndividualShotStats(int PlayerID);
void GM_RecordBonusShotStats(int PlayerID);
void GM_RecordIndividualHoleStats(int PlayerID);
void GM_RecordIndividualRoundStats(int PlayerID);
s32  EarningsManager_GetNumTrophies(void);          // how many trophy balls the last check found
s32  EarningsManager_GetShotTrophyIndex(s32 i);
s32  EarningsManager_GetHoleTrophyIndex(s32 i);
s32  EarningsManager_GetGameTrophyIndex(s32 i);
u8   EarningsManager_CheckTrackingTigerStats(int PlayerID, TrophyBall_t trophy);

#endif
