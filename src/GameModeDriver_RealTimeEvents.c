// GameModeDriver_RealTimeEvents.c: game mode 24, the real-time events. Each is held on set dates by the
// console's clock and plays a challenge through the Play Now mode (mode 5). Any medal wins the event's
// money and its award. Also what the calendar screens and the trophy room show of the events.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/earnings.h"
#include "game/modes/rte.h"

// The player's weather and wind options, put back after the event.
s32 gRTESavedWeather = WEATHER_OPTION_MODE_CLEAR;
void (*gpfnRTEChallengeShutdown)(void);     // } the challenge's own shutdown and end of game
void (*gpfnRTEChallengeEndGame)(void);      // }
s32 gRTESelectedDay;                    // the selected event's day, from 1
s32 gRTESelectedEvent;
u8  gbRTEEventRunning;
s32 gRTESavedWind;
RTEData gRTEs;

static void  GameModeDriverRTE_Locale_LoadRTEcFromStream(TStreamData* pStreamData);
static void  GameModeDriverRTE_LoadRTEsFromStream(TStreamData* pStreamData);
static void  GameModeDriverRTE_Locale_LoadRTEnFromStream(TStreamData* pStreamData);
static void  GameModeDriverRTE_Shutdown(void);
static s32   GM_RealtimeMode_GetNEventsWon(void);
static void  GameModeDriverRTE_EndGame(void);
static u8    GameModeDriverRTE_GetEventByDateMDY(s32 month, s32 day, s32 year, s32* rEventID, s32* rDayNum);
static s32   GameModeDriverRTE_GetEventDays(s32 eventID);
static void  GM_RealtimeMode_SelectEvent(s32 eventID, s32 dayNum);
static s32   GameModeDriverRTE_GetYearIndex(void);

// Mode 24's callbacks and rules, until the event starts and its challenge brings its own.
void GameModeDriverRTE_Init(void) {
    gpGame->pfnInit = GameModeDriverRTE_Init;
    gpGame->pfnShutdown = GameModeDriverRTE_Shutdown;
    gpGame->pfnSetupNextGolfer = GameModeMatch_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeMatch_GetHonors;
    gpGame->pfnHoleFinished = GameModeMatch_HoleFinished;
    gpGame->pfnGameFinished = GameModeMatch_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeMatch_GoToPlayoff;
    gpGame->pfnEndHole = GameModeMatch_EndHole;
    gpGame->pfnEndGame = GameModeDriverRTE_EndGame;
    gpGame->nScoringType = GM_SCORING_HOLES_WON;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gpGame->nCurrentRound = 0;
    gSession.nSplitScreen = 0;
}

void GameModeDriverRTE_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('RTEc', GameModeDriverRTE_Locale_LoadRTEcFromStream);
    Stream_RegisterLoadChunkCallback('RTEs', GameModeDriverRTE_LoadRTEsFromStream);
    Stream_RegisterLoadChunkCallback('RTEn', GameModeDriverRTE_Locale_LoadRTEnFromStream);
}

void GameModeDriverRTE_UnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('RTEc');
    Stream_UnregisterLoadChunkCallback('RTEs');
    Stream_UnregisterLoadChunkCallback('RTEn');
}

static void GameModeDriverRTE_Locale_LoadRTEcFromStream(TStreamData* pStreamData) {
    Stream_StreamLoadFixedSize(pStreamData, sizeof(gRTEs.aEvents), gRTEs.aEvents);
}

static void GameModeDriverRTE_LoadRTEsFromStream(TStreamData* pStreamData) {
    Stream_StreamLoadFixedSize(pStreamData, sizeof(gRTEs.aChallenges), gRTEs.aChallenges);
}

static void GameModeDriverRTE_Locale_LoadRTEnFromStream(TStreamData* pStreamData) {
    void* pStrTable;
    u32 datasize = Stream_StreamLoadVariableSize(pStreamData, &pStrTable);
    if (datasize) {
        gRTEs.pNames = Mem_AllocFunc(datasize, 0x10, 1);
        Mem_cpy(gRTEs.pNames, pStrTable, datasize);
        Circular_MemFreeFunc(pStreamData);
    }
}

static void GameModeDriverRTE_Shutdown(void) {
    if (gpfnRTEChallengeShutdown) {
        gpfnRTEChallengeShutdown();
    }
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gSession.options.nWeather = gRTESavedWeather;
    gSession.options.nWind = gRTESavedWind;
    gbRTEEventRunning = 0;
}

// Starts the selected event's challenge, or starts it over.
void GameModeDriverRTE_StartEvent(void) {
    gRTESavedWeather = gSession.options.nWeather;
    gRTESavedWind = gSession.options.nWind;
    gSession.options.nWeather = WEATHER_OPTION_MODE_CLEAR;
    gSession.options.nWind = WIND_CALM;
    gbRTEEventRunning = 1;
    if (gRTEs.aEvents[gRTESelectedEvent].bOff == 0) {
        if (gRTEs.aEvents[gRTESelectedEvent].nChallenge != 0) {
            gSession.nNumPlayers = 1;
            GM_SetModeType(GM_PlayNow_mode);
            PlayNow_SetChallengeList(gRTEs.aChallenges, RTE_NUM_CHALLENGES);
            PlayNow_SelectChallenge(gRTEs.aEvents[gRTESelectedEvent].nChallenge - 1);
            PlayNow_StartChallenge();
            gpfnRTEChallengeShutdown = gpGame->pfnShutdown;
            gpfnRTEChallengeEndGame = gpGame->pfnEndGame;
            gpGame->pfnShutdown = GameModeDriverRTE_Shutdown;
            gpGame->pfnEndGame = GameModeDriverRTE_EndGame;
        }
    }
}

// An event can be several challenges in a row: starts the next one.
void GameModeDriverRTE_StartNextChallenge(void) {
    PlayNow_StartChallenge();
    gpfnRTEChallengeShutdown = gpGame->pfnShutdown;
    gpfnRTEChallengeEndGame = gpGame->pfnEndGame;
    gpGame->pfnShutdown = GameModeDriverRTE_Shutdown;
    gpGame->pfnEndGame = GameModeDriverRTE_EndGame;
}

u8 GM_Currently_RealtimeMode(void) {
    return gbRTEEventRunning;
}

// How many events' awards the first profile has won.
static s32 GM_RealtimeMode_GetNEventsWon(void) {
    PlayerNumber_t nPlayer = PLR_1_e;
    SaveProfile* pProfile = &gpSaveData[nPlayer];
    s32 numWon = 0;
    s32 i;
    for (i = 0; i < SAVE_NUM_RTE_AWARDS; i++) {
        if (pProfile->aRTEAward[i].bWon == 1) {
            numWon++;
        }
    }
    return numWon;
}

// What the game says about a win: a message for the player's first, one for certain events, and otherwise
// one of four at random.
static void GameModeDriverRTE_QueueWinMessages(void) {
    u8 bFirst = 0;
    u8 bSaid;
    if (!GM_RealtimeMode_GetNEventsWon()) {
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0, 0, 0);
        bFirst = 1;
    }
    bSaid = 1;
    switch (gRTESelectedEvent) {
    case 0:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0xD, 0, 0);
        break;
    case 2:
    case 6:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0xE, 0, 0);
        break;
    case 7:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0xF, 0, 0);
        break;
    case 18:
    case 14:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0x10, 0, 0);
        break;
    case 22:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0x11, 0, 0);
        break;
    case 31:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0x12, 0, 0);
        break;
    case 65:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0x13, 0, 0);
        break;
    case 85:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0x14, 0, 0);
        break;
    case 93:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0x15, 0, 0);
        break;
    case 109:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0x16, 0, 0);
        break;
    case 110:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0x17, 0, 0);
        break;
    case 111:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0x18, 0, 0);
        break;
    case 86:
    case 23:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 0x19, 0, 0);
        break;
    case 24:
    case 30:
        GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 5, 0, 0);
        break;
    default:
        bSaid = 0;
        break;
    }
    if (!bFirst && !bSaid) {
        switch (Misc_RandFunc(RANDOM_GAME) & 3) {
        case 0:
            GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 2, 0, 0);
            return;
        case 1:
            GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 3, 0, 0);
            return;
        case 2:
            GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 4, 0, 0);
            return;
        default:
            GUI_QueUIMessageMessage(GUI_QUEUE_EVENT_WON, 7, 0, 0);
            break;
        }
    }
}

// Any medal wins the event, and pays what the best medal is worth.
static void GameModeDriverRTE_EndGame(void) {
    s32 nReward;
    gpfnRTEChallengeEndGame();
    if (PlayNow_GetMedal() != CHALLENGE_MEDAL_NONE) {
        nReward = gRTEs.aChallenges[gRTEs.aEvents[gRTESelectedEvent].nChallenge - 1]
            .aMedals[CHALLENGE_MEDAL_GOLD].nReward;
        GM_Earnings_AwardMoney(0, nReward, NULL);
        GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_GOLD_MEDAL, nReward, 0);
        GameModeDriverRTE_QueueWinMessages();
        GM_Earnings_GiveAwardToUser(0, &gpSaveData->aRTEAward[gRTEs.aEvents[gRTESelectedEvent].nTrophyGroup]);
    }
}

static void GameModeDriverRTE_GetCurrentDate(s32* pMonth, s32* pDay, s32* pYear) {
    s32 month;
    s32 day;
    s32 year;
    s32 hour;
    s32 minute;
    s32 second;
    s32 millisecond;
    RTClock_GetCurrentTime(&month, &day, &year, &hour, &minute, &second, &millisecond);
    *pMonth = month;
    *pDay = day;
    *pYear = year;
}

// Finds the event held on a date, and which of its days that is, from 1. Returns whether there is one;
// without one, the event is -1 and the day 0.
u8 GameModeDriverRTE_GetEventByDate(u16 date, s32* rEventID, s32* rDayNum) {
    s32 month;
    s32 day;
    s32 year;
    s32 i;
    s32 dayDelta;
    s32 yearIndex;
    u8 found;
    CalDate_GetMDY(&date, &month, &day, &year);
    found = 0;
    yearIndex = year - RTE_FIRST_YEAR;
    for (i = 0; i < RTE_NUM_EVENTS; i++) {
        if (gRTEs.aEvents[i].aDates[yearIndex] != 0) {
            dayDelta = date - gRTEs.aEvents[i].aDates[yearIndex];
            if (dayDelta >= 0 && dayDelta < GameModeDriverRTE_GetEventDays(i)) {
                *rEventID = i;
                found = 1;
                *rDayNum = dayDelta + 1;
                break;
            }
        }
    }
    if (!found) {
        *rEventID = -1;
        *rDayNum = 0;
    }
    return found;
}

static u8 GameModeDriverRTE_GetEventByDateMDY(s32 month, s32 day, s32 year, s32* rEventID, s32* rDayNum) {
    u16 date;
    CalDate_SetMDY(&date, month, day, year);
    return GameModeDriverRTE_GetEventByDate(date, rEventID, rDayNum);
}

// How many days an event lasts.
static s32 GameModeDriverRTE_GetEventDays(s32 eventID) {
    return 1;
}

s32 GM_RealtimeMode_GetSelectedEvent(s32* pDayNum) {
    *pDayNum = gRTESelectedDay;
    return gRTESelectedEvent;
}

static void GM_RealtimeMode_SelectEvent(s32 eventID, s32 dayNum) {
    gRTESelectedDay = dayNum;
    gRTESelectedEvent = eventID;
}

// Selects today's event. Returns whether there is one.
s32 GM_RealtimeMode_SelectEventToday(void) {
    s32 month;
    s32 day;
    s32 year;
    s32 eventID;
    s32 dayNum;
    GameModeDriverRTE_GetCurrentDate(&month, &day, &year);
    if (GameModeDriverRTE_GetEventByDateMDY(month, day, year, &eventID, &dayNum)) {
        GM_RealtimeMode_SelectEvent(eventID, dayNum);
        return 1;
    }
    return 0;
}

CalendarEntry_t* GameModeDriverRTE_GetCalData(s32 nEventNum) {
    return &gRTEs.aEvents[nEventNum];
}

CalendarEntry_t* GM_RealtimeMode_GetEventInfoByDate(u16 date) {
    s32 eventID;
    s32 eventDayNum;
    if (GameModeDriverRTE_GetEventByDate(date, &eventID, &eventDayNum)) {
        return GameModeDriverRTE_GetCalData(eventID);
    }
    return NULL;
}

char* GameModeDriverRTE_GetName(s32 eventID) {
    return gRTEs.pNames + gRTEs.aEvents[eventID].nName;
}

char* GameModeDriverRTE_GetDescription(s32 eventID) {
    return gRTEs.pNames + gRTEs.aEvents[eventID].nDescription;
}

s32 GameModeDriverRTE_GetPurse(s32 eventID) {
    return gRTEs.aChallenges[gRTEs.aEvents[eventID].nChallenge - 1].aMedals[CHALLENGE_MEDAL_GOLD].nReward;
}

// This year's index into CalendarEntry_t.aDates; outside the calendar's years, the first year's.
static s32 GameModeDriverRTE_GetYearIndex(void) {
    s32 year;
    s32 nUnused;
    s32 bInCalendar;
    s32 yearIndex;
    RTClock_GetCurrentTime(&nUnused, &nUnused, &year, &nUnused, &nUnused, &nUnused, &nUnused);
    yearIndex = year - RTE_FIRST_YEAR;
    bInCalendar = 0;
    if (yearIndex >= 0 && yearIndex < RTE_NUM_YEARS) {
        bInCalendar = 1;
    }
    return bInCalendar ? yearIndex : 0;
}

// The event's date this year, 0 when it is not held.
u16 GM_RealtimeMode_GetStartDate(s32 eventID) {
    CalendarEntry_t* pEntry = GameModeDriverRTE_GetCalData(eventID);
    if (pEntry == NULL) {
        return CALENDARDATE_INVALID;
    }
    return pEntry->aDates[GameModeDriverRTE_GetYearIndex()];
}

s32 GameModeDriverRTE_UI_GetEventIconIndexOnCal(s32 eventID) {
    return GameModeDriverRTE_GetCalData(eventID)->nIcon;
}

u8 GM_RealtimeMode_TodaysEventCompleted(void) {
    return 0;
}

// The next event this year, today's included; -1 when none is left or the calendar lacks the year.
s32 GameModeDriverRTE_GetNextEvent(void) {
    s32 result;
    s32 month;
    s32 day;
    s32 year;
    u16 date;
    s32 yearIndex;
    s32 dayDelta = -1;
    s32 i;
    s32 currDayDelta;
    u8 bFound;
    GameModeDriverRTE_GetCurrentDate(&month, &day, &year);
    yearIndex = year - RTE_FIRST_YEAR;
    CalDate_SetMDY(&date, month, day, year);
    if (yearIndex >= 0 && yearIndex < RTE_NUM_YEARS) {
        bFound = 0;
        for (i = 0; i < RTE_NUM_EVENTS; i++) {
            if (gRTEs.aEvents[i].aDates[yearIndex] != 0) {
                currDayDelta = gRTEs.aEvents[i].aDates[yearIndex] - date;
                if (currDayDelta >= 0 && (dayDelta == -1 || currDayDelta < dayDelta)) {
                    result = i;
                    dayDelta = currDayDelta;
                    bFound = 1;
                }
            }
        }
        if (!bFound) {
            result = -1;
        }
    } else {
        result = -1;
    }
    return result;
}

// The icon of the first event that gives the award, 0 if none does.
s32 GM_RealtimeMode_GetIconIDByTrophyGroup(s32 trophyGroupID) {
    s32 i;
    for (i = 0; i < RTE_NUM_EVENTS; i++) {
        if (trophyGroupID == gRTEs.aEvents[i].nTrophyGroup) {
            return gRTEs.aEvents[i].nIcon;
        }
    }
    return 0;
}

// The name of the last event that gives the award; name is left alone if none does.
void GM_RealtimeMode_GetNameByTrophyGroup(s32 trophyGroupID, char* name) {
    s32 i;
    for (i = 0; i < RTE_NUM_EVENTS; i++) {
        if (trophyGroupID == gRTEs.aEvents[i].nTrophyGroup) {
            strcpy(name, gRTEs.pNames + gRTEs.aEvents[i].nName);
        }
    }
}

// The award the event gives: its index in the profile's aRTEAward.
s32 GM_RealtimeMode_GetTrophyID(s32 eventID) {
    return gRTEs.aEvents[eventID].nTrophyGroup;
}

// Whether the profile has the event's award.
u8 GameModeDriverRTE_IsEventComplete(s32 userID, s32 eventID) {
    SaveProfile* pProfile = &gpSaveData[userID];
    return pProfile->aRTEAward[gRTEs.aEvents[eventID].nTrophyGroup].bWon;
}
