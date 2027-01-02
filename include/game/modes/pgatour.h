// pgatour.h: the PGA TOUR season (GM_PgaTour_mode, GameModeDriver_PGATour.c): the tournaments and their
// formats, loaded from the 'PGA' stream objects. The player's season is in the save profile (save.h,
// SeasonInfo).

#ifndef GAME_MODES_PGATOUR_H
#define GAME_MODES_PGATOUR_H

#include "game.h"

#define PGA_NUM_SEASONS     10      // the seasons of a career
#define PGA_FIRST_YEAR      2004    // the year of the first
#define PGA_NUM_BRACKETS    10      // the prize brackets (GameModeDriverPGATour_GetCurrentBracket)

// A tournament's money in one prize bracket, in thousands of dollars.
typedef struct GM_PgaTour_Winnings_t {
    s16  purseWinnings;         // 0x0  the whole purse
    s16  firstWinnings;         // 0x2  the winner's share of it
} GM_PgaTour_Winnings_t;

// One tournament of the season.
typedef struct GM_PgaTour_EventSlot_t {
    s32  nameIdx;               // 0x00  offset in PGA_Master.pStrTable
    s32  tournament;            // 0x04  its format: an entry of PGA_Master.tournaments plus 1 (0: none, and
                                //       one round)
    u8   unk8[4];
    s32  isAMajor;              // 0x0C  its winner gets 3 more Player of the Year points
    s32  textureID;             // 0x10  its icon
    char champName[0x10];       // 0x14  } the champion before the career plays it, and the winning score
    s32  champScore;            // 0x24  }
    GM_PgaTour_Winnings_t winningsBracket[PGA_NUM_BRACKETS];    // 0x28
    CalendarDate startDate[PGA_NUM_SEASONS];    // 0x50  its first day each season (0: not held)
} GM_PgaTour_EventSlot_t;
LAYOUT_ASSERT(GM_PgaTour_EventSlot_t, 0x64);

// One round of a tournament's format.
typedef struct Tournament_round_t {
    s32  nCourse;               // 0x0  a GM_CourseType_t
    s32  pinPosition;           // 0x4  the pin position every hole uses, plus 1
    s32  nGreenSpeed;           // 0x8  the greens' speed, a GREEN_SPEEDS_e
} Tournament_round_t;
LAYOUT_ASSERT(Tournament_round_t, 0xC);

// A tournament's format.
typedef struct Tournament_events_t {
    s32  nRounds;               // 0x00
    Tournament_round_t round[PGA_MAX_ROUNDS];   // 0x04
    s32  nTeeSet;               // 0x34  the tees played from in every round
    u8   unk38[8];
    s16  aFieldLowScore[PGA_NUM_BRACKETS];  // 0x40  per prize bracket: the lowest four-round score, to
                                //       par, the simulated field aims at (GM_PgaTourSim_SimRound)
} Tournament_events_t;
LAYOUT_ASSERT(Tournament_events_t, 0x54);

// What a sponsorship slot (SponsorSlot) is signed for.
typedef struct GM_PgaTour_SponsorshipSlot_t {
    s32  gameCompletion;        // 0x0  the game progress it is offered from (GM_GetGameProgress)
    s32  startCashBonus;        // 0x4  paid when it is signed
    s32  cashBonusPerRound;     // 0x8  the cash bonus of each of the sponsor's items worn
} GM_PgaTour_SponsorshipSlot_t;
LAYOUT_ASSERT(GM_PgaTour_SponsorshipSlot_t, 0xC);

// The tour's data.
typedef struct PGA_Master {
    GM_PgaTour_EventSlot_t calendar[PGA_NUM_TOURNAMENTS];   // 0x0000  'PGAc'
    Tournament_events_t tournaments[PGA_NUM_TOURNAMENTS];   // 0x0C1C  'PGAt'
    u8         unk1648[0x6FC8 - 0x1648];
    GM_PgaTour_SponsorshipSlot_t sponsorships[PGA_NUM_SPONSORSHIPS];    // 0x6FC8  'PGAp'
    char*      pStrTable;       // 0x704C  'PGAn': the tournaments' names
    u8         unk7050[4];
} PGA_Master;
LAYOUT_ASSERT(PGA_Master, 0x7054);

// The player's prize from the tournament just played.
typedef struct PgaTour_WinInfo {
    u8   placed;                // 0x0  the player was paid
    u8   unk1[3];
    s32  position;              // 0x4  } the place and the money, good only while placed is set
    s32  winnings;              // 0x8  }
} PgaTour_WinInfo;
LAYOUT_ASSERT(PgaTour_WinInfo, 0xC);

// GameModeDriver_PGATour.c
void GameModeDriverPGATour_Init(void);
void GameModeDriverPGATour_FreeStreamMemory_Empty(void);
void GameModeDriverPGATour_RegisterStreamClients(void);
void GameModeDriverPGATour_UnregisterStreamClients(void);
void GameModeDriverPGATour_PrepareForTeeOff(void);
u8   GM_Currently_PgaTourMode(void);
PgaTour_WinInfo* GameModeDriverPGATour_GetWinInfo(void);
void GameModeDriverPGATour_CheckAdvanceTournament(PlayerNumber_t userID);
void GameModeDriverPGATour_AwardMoney(PlayerNumber_t userID, s32 cash);
s32  GameModeDriverPGATour_GetCurrentBracket(PlayerNumber_t userID);
s32  GM_PgaTourMode_GetNEvents(void);
u8   GameModeDriverPGATour_GetEventByDate(CalendarDate date, s32* pEventID, s32* pRound);
s32  GameModeDriverPGATour_GetSelectedEvent(s32* pRound);
s32  GameModeDriverPGATour_GetNextEvent(void);                  // -1: the season is over after this one
s32  GameModeDriverPGATour_GetFinalEventOfSeason(void);
void GameModeDriverPGATour_SkipToEvent(s32 eventID);
GM_PgaTour_EventSlot_t* GameModeDriverPGATour_GetEventInfo(s32 eventID);
s32  GameModeDriverPGATour_GetRounds(s32 eventID);
s32  GameModeDriverPGATour_AdvanceSeason(void);                 // 0 after the last season
s32  GameModeDriverPGATour_GetCurrentSeasonYear(void);
GM_PgaTour_EventSlot_t* GM_PgaTourMode_GetEventInfoByDate(CalendarDate date);
s32  GameModeDriverPGATour_GetPurseForBracket(s32 eventID, s32 bracket);
s32  GameModeDriverPGATour_GetFirstPrizeForBracket(s32 eventID, s32 bracket);
CalendarDate GameModeDriverPGATour_GetStartDate(s32 eventID);
CalendarDate GameModeDriverPGATour_GetEndDate(s32 eventID);
char* GameModeDriverPGATour_GetName(s32 eventID);
s32  GameModeDriverPGATour_GetCurrentEventID(void);
s32  GameModeDriverPGATour_GetTextureID(s32 eventID);
char* GameModeDriverPGATour_GetInitialChampName(s32 eventID);
s32  GameModeDriverPGATour_GetInitialChampScore(s32 eventID);
s32  GameModeDriverPGATour_GetCourses(GM_PgaTour_EventSlot_t* eventInfo, s32* courses);
void GameModeDriverPGATour_GetPurseString(s32 eventID, char* purse);
void GameModeDriverPGATour_GetCurrentEventLeader(char* leaderName);
int  GameModeDriverPGATour_GetCurrentLeaderScore(void);
void GameModeDriverPGATour_GetWinnerEarningsString(s32 eventID, char* earnings);
int  GameModeDriverPGATour_GetUserScore(s32 eventID);           // eventID is not read
void GameModeDriverPGATour_GetUserFinishString(s32 eventID, char* finish);
void GameModeDriverPGATour_GetChamp(s32 eventID, char* champ);
s32  GameModeDriverPGATour_GetChampScore(s32 eventID);
s32  GameModeDriverPGATour_GetSponsorshipGameCompletion(s32 iSlot);
s32  GameModeDriverPGATour_GetSponsorshipStartCashBonus(s32 iSlot);
s32  GameModeDriverPGATour_GetSponsorshipCashBonusPerRound(s32 iSlot);
s32  GameModeDriverPGATour_DisplayEndOfHoleMessage(char* message);
s32  GameModeDriverPGATour_GetUsersCurrentEventID(PlayerNumber_t userID);

#endif
