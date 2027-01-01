// rte.h: the real-time events of game mode 24 (GameModeDriverRTE.c): a calendar of dated entries,
// each starting one of the challenges (challenge.h) on its date.

#ifndef GAME_MODES_RTE_H
#define GAME_MODES_RTE_H

#include "game/modes/challenge.h"

#define RTE_NUM_EVENTS     118
#define RTE_NUM_CHALLENGES 111
#define RTE_FIRST_YEAR     2003    // the years the calendar covers
#define RTE_NUM_YEARS      10

// One event of the calendar.
typedef struct CalendarEntry_t {
    s32 nName;                  // 0x00  } offsets in RTEData.pNames
    s32 nDescription;           // 0x04  }
    s32 bOff;                   // 0x08  not playable
    s32 nChallenge;             // 0x0C  the challenge it plays (RTEData.aChallenge) plus 1
    s32 nTrophyGroup;           // 0x10  the award it gives (SaveProfile.aRTEAward)
    s32 nIcon;                  // 0x14  on the calendar and in the trophy room
    u8  unk18[4];
    u16 aDate[RTE_NUM_YEARS];   // 0x1C  its date each year (0: not held)
} CalendarEntry_t;

typedef struct RTEData {
    CalendarEntry_t aEvent[RTE_NUM_EVENTS];     // 0x0000
    Challenge aChallenge[RTE_NUM_CHALLENGES];   // 0x1620
    char*     pNames;           // 0x4DA0  the events' names and descriptions
    u8        unk4DA4[4];
} RTEData;
extern RTEData gRTEs;

// GameModeDriverRTE.c, as the career calendar (FE_Calendar.c) uses it
u8   GameModeDriverRTE_GetEventByDate(u16 date, s32* rEventID, s32* rDayNum);
s32  GM_RealtimeMode_SelectEventToday(void);
CalendarEntry_t* GameModeDriverRTE_GetCalData(s32 nEventNum);
CalendarEntry_t* GM_RealtimeMode_GetEventInfoByDate(u16 date);
char* GameModeDriverRTE_GetName(s32 eventID);
char* GameModeDriverRTE_GetDescription(s32 eventID);
s32  GameModeDriverRTE_UI_GetEventIconIndexOnCal(s32 eventID);
// Always 0: the calendar shows today's event as not yet played.
u8   GM_RealtimeMode_TodaysEventCompleted(void);

// GameModeDriverRTE.c, as the calendar's event details (FE_CalendarPopups.c) use it
s32  GameModeDriverRTE_GetPurse(s32 eventID);
u16  GM_RealtimeMode_GetStartDate(s32 eventID);
s32  GameModeDriverRTE_GetNextEvent(void);
s32  GM_RealtimeMode_GetIconIDByTrophyGroup(s32 trophyGroupID);
void GM_RealtimeMode_GetNameByTrophyGroup(s32 trophyGroupID, char* name);
s32  GM_RealtimeMode_GetTrophyID(s32 eventID);
u8   GameModeDriverRTE_IsEventComplete(s32 userID, s32 eventID);
void GameModeDriverRTE_RegisterStreamClients(void);
void GameModeDriverRTE_UnregisterStreamClients(void);
s32  GM_RealtimeMode_GetSelectedEvent(s32* pDayNum);

#endif
