// rte.h: the real-time events of game mode 24 (GameModeDriverRTE.c): a calendar of dated entries,
// each starting one of the challenges (challenge.h) on its date.

#ifndef GAME_MODES_RTE_H
#define GAME_MODES_RTE_H

#include "game/modes/challenge.h"

// One calendar event (0x30 bytes).
typedef struct RTEvent {
    s32 nName;                  // 0x00  offset into the names block
    s32 nDesc;                  // 0x04  the same for its description
    s32 bOff;                   // 0x08  nonzero: not playable
    s32 nChallenge;             // 0x0C  1-based, in aChallenge
    s32 nId;                    // 0x10  the event's id (its award in the save profile)
    s32 nIcon;                  // 0x14  its icon on the calendar and in the trophy room
    u8  unk18[4];
    u16 aDate[10];              // 0x1C  the start date per season (from 2003; 0 = not held)
} RTEvent;

// The calendar's data, loaded from the 'RTE' stream objects.
typedef struct RTEData {
    RTEvent   aEvent[118];      // 0x0000  'RTEc'
    Challenge aChallenge[111];  // 0x1620  'RTEs'
    char*     pNames;           // 0x4DA0  'RTEn'
    u8        unk4DA4[4];
} RTEData;
extern RTEData gRTEs;

// GameModeDriverRTE.c, as the career calendar (FE_Calendar.c) uses it
u8   GameModeDriverRTE_GetEventByDate(u16 nDate, s32* pId, s32* pRound);
s32  GM_RealtimeMode_SelectEventToday(void);
RTEvent* GameModeDriverRTE_GetCalData(s32 i);
RTEvent* GM_RealtimeMode_GetEventInfoByDate(u16 nDate);
char* GameModeDriverRTE_GetName(s32 i);
char* GameModeDriverRTE_GetDescription(s32 i);
s32  GameModeDriverRTE_UI_GetEventIconIndexOnCal(s32 i);
// Always 0: the calendar shows today's event as not yet played.
u8   GM_RealtimeMode_TodaysEventCompleted(void);

// GameModeDriverRTE.c, as the calendar's event details (FE_CalendarPopups.c) use it
s32  GameModeDriverRTE_GetPurse(s32 i);
u16  GM_RealtimeMode_GetStartDate(s32 i);
s32  GameModeDriverRTE_GetNextEvent(void);
s32  GM_RealtimeMode_GetIconIDByTrophyGroup(s32 nId);
void GM_RealtimeMode_GetNameByTrophyGroup(s32 nId, char* pDst);
s32  GM_RealtimeMode_GetTrophyID(s32 i);
u8   GameModeDriverRTE_IsEventComplete(s32 nProfile, s32 i);
void GameModeDriverRTE_RegisterStreamClients(void);
void GameModeDriverRTE_UnregisterStreamClients(void);
s32  GM_RealtimeMode_GetSelectedEvent(s32* pRound);

#endif
