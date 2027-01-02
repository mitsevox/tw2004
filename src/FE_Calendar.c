// FE_Calendar.c: the front end's calendar: what its three drivers (the online tournaments, the PGA TOUR
// season and the real-time events; CALENDAR_DRIVER_*) show and play for a day, as the gCalendar* tables
// CalendarScreen.c calls, and the month shown, laid out on a grid of day cells (CalendarState).

#include "golfer.h"
#include "game.h"
#include "game/save.h"
#include "game/modes/pgatour.h"
#include "game/modes/rte.h"
#include "game/modes/pgatoursim.h"
#include "frontend/fe.h"

static void* Online_GetEventInfoByDate(CalendarDate date);
static void  Online_Init(void);
static u8    Online_AtEarliest(void);
static u8    Online_AtLatest(void);
static s32   Online_FillCell(char* dayCellText, CalendarDate date, s32* cellColor, s32* cellState);
static void  Online_GetLine(int lineIndex, char* lineText);
static void  Online_GetBottomLine(CalendarDate date, int lineIndex, char* lineText);
static s32   Online_GetPopupType(CalendarDate date);
static void  Online_GetPopupRow(int row, char* title, char* text);
static CalendarDate Online_GetCurrentDay(void);
static char* Online_GetEventName(CalendarDate date);
static void  Online_Play(void);
static u8    Online_IsSimulationNecessary(void);
static void  PGATour_Init(void);
static u8    PGATour_AtEarliest(void);
static u8    PGATour_AtLatest(void);
static void  PGATour_GetLine(int lineIndex, char* lineText);
static void  PGATour_GetBottomLine(CalendarDate date, int lineIndex, char* lineText);
static s32   PGATour_FillCell(char* dayCellText, CalendarDate date, s32* cellColor, s32* cellState);
static s32   PGATour_GetPopupType(CalendarDate date);
static void  PGATour_GetPopupRow(int row, char* title, char* text);
static CalendarDate PGATour_GetCurrentDay(void);
static char* PGATour_GetEventName(CalendarDate date);
static void  PGATour_Play(void);
static u8    PGATour_IsSimulationNecessary(void);
static void  RealTime_Init(void);
static u8    RealTime_AtEarliest(void);
static u8    RealTime_AtLatest(void);
static s32   RealTime_FillCell(char* dayCellText, CalendarDate date, s32* cellColor, s32* cellState);
static void  RealTime_GetLine(int lineIndex, char* lineText);
static void  RealTime_GetBottomLine(CalendarDate date, int lineIndex, char* lineText);
static s32   RealTime_GetPopupType(CalendarDate date);
static void  RealTime_GetPopupRow(int row, char* title, char* text);
static CalendarDate RealTime_GetCurrentDay(void);
static char* RealTime_GetEventName(CalendarDate date);
static void  RealTime_Play(void);
static u8    RealTime_IsSimulationNecessary(void);

u8 (*gCalendarAtEarliest[CALENDAR_NUM_DRIVERS])(void) = {
    Online_AtEarliest, PGATour_AtEarliest, RealTime_AtEarliest
};
u8 (*gCalendarAtLatest[CALENDAR_NUM_DRIVERS])(void) = {
    Online_AtLatest, PGATour_AtLatest, RealTime_AtLatest
};
s32 (*gCalendarFillCell[CALENDAR_NUM_DRIVERS])(char* dayCellText, CalendarDate date, s32* cellColor,
                                               s32* cellState) = {
    Online_FillCell, PGATour_FillCell, RealTime_FillCell
};
void (*gCalendarGetLine[CALENDAR_NUM_DRIVERS])(int lineIndex, char* lineText) = {
    Online_GetLine, PGATour_GetLine, RealTime_GetLine
};
void (*gCalendarGetBottomLine[CALENDAR_NUM_DRIVERS])(CalendarDate date, int lineIndex, char* lineText) = {
    Online_GetBottomLine, PGATour_GetBottomLine, RealTime_GetBottomLine
};
s32 (*gCalendarGetPopupType[CALENDAR_NUM_DRIVERS])(CalendarDate date) = {
    Online_GetPopupType, PGATour_GetPopupType, RealTime_GetPopupType
};
void (*gCalendarGetPopupRow[CALENDAR_NUM_DRIVERS])(int row, char* title, char* text) = {
    Online_GetPopupRow, PGATour_GetPopupRow, RealTime_GetPopupRow
};
CalendarDate (*gCalendarGetCurrentDay[CALENDAR_NUM_DRIVERS])(void) = {
    Online_GetCurrentDay, PGATour_GetCurrentDay, RealTime_GetCurrentDay
};
void (*gCalendarInit[CALENDAR_NUM_DRIVERS])(void) = { Online_Init, PGATour_Init, RealTime_Init };
char* (*gCalendarGetEventName[CALENDAR_NUM_DRIVERS])(CalendarDate date) = {
    Online_GetEventName, PGATour_GetEventName, RealTime_GetEventName
};
void* (*gCalendarGetEventInfoByDate[CALENDAR_NUM_DRIVERS])(CalendarDate date) = {
    Online_GetEventInfoByDate,
    (void* (*)(CalendarDate))GM_PgaTourMode_GetEventInfoByDate,
    (void* (*)(CalendarDate))GM_RealtimeMode_GetEventInfoByDate
};
void (*gCalendarPlay[CALENDAR_NUM_DRIVERS])(void) = { Online_Play, PGATour_Play, RealTime_Play };
u8 (*gCalendarIsSimulationNecessary[CALENDAR_NUM_DRIVERS])(void) = {
    Online_IsSimulationNecessary, PGATour_IsSimulationNecessary, RealTime_IsSimulationNecessary
};

CalendarState_t CalendarState;

static void GetRankText(int rank, char* rankStr);
static void Calendar_GetEventNameLine(CalendarDate date, char* lineText);
static u8   IsAMonthAhead(u32 month1, u32 month2);
static u8   IsAMonthBehind(u32 month1, u32 month2);

// ---- the online tournaments: stubs, no day has an event ---------------------------------------

static void* Online_GetEventInfoByDate(CalendarDate date) {
    return NULL;
}

static void Online_Init(void) {
}

static u8 Online_AtEarliest(void) {
    return 0;
}

static u8 Online_AtLatest(void) {
    return 0;
}

static s32 Online_FillCell(char* dayCellText, CalendarDate date, s32* cellColor, s32* cellState) {
    return -1;
}

static void Online_GetLine(int lineIndex, char* lineText) {
}

static void Online_GetBottomLine(CalendarDate date, int lineIndex, char* lineText) {
}

static s32 Online_GetPopupType(CalendarDate date) {
    return CALENDAR_POPUP_NONE;
}

static void Online_GetPopupRow(int row, char* title, char* text) {
}

static CalendarDate Online_GetCurrentDay(void) {
    return CalDate_GetToday();
}

static char* Online_GetEventName(CalendarDate date) {
    return "";
}

static void Online_Play(void) {
}

static u8 Online_IsSimulationNecessary(void) {
    return 0;
}

// ---- the PGA TOUR season ----------------------------------------------------------------------

static void PGATour_Init(void) {
}

// The calendar runs from January to December of today's year.
static u8 PGATour_AtEarliest(void) {
    s32 month;
    s32 day;
    s32 year;

    CalDate_GetMDY(&CalendarState.nToday, &month, &day, &year);
    return CalendarState.nMonth == 1 && CalendarState.nYear == year;
}

static u8 PGATour_AtLatest(void) {
    s32 month;
    s32 day;
    s32 year;

    CalDate_GetMDY(&CalendarState.nToday, &month, &day, &year);
    return CalendarState.nMonth == 12 && CalendarState.nYear == year;
}

// Line 1 is today's tournament and round, line 2 empty.
static void PGATour_GetLine(int lineIndex, char* lineText) {
    switch (lineIndex) {
    case 1:
        if (CalendarState.bSeasonOver) {
            strcpy(lineText, "Season Complete");
            return;
        }
        Calendar_GetEventNameLine(CalendarState.nToday, lineText);
        return;
    case 2:
        lineText[0] = 0;
        return;
    }
}

// The selected day's tournament and the round played that day.
static void PGATour_GetBottomLine(CalendarDate date, int lineIndex, char* lineText) {
    char* eventName = gCalendarGetEventName[CalendarState.nDriver](date);
    s32 eventID;
    s32 eventDayNum;

    GameModeDriverPGATour_GetEventByDate(date, &eventID, &eventDayNum);
    if (eventName[0] == 0) {
        strcpy(lineText, "No Event Scheduled");
        return;
    }
    sprintf(lineText, "Event: %s, Round %d", eventName, eventDayNum + 1);
}

// A finishing place as text ("1st", "2nd"...), its ending picked by the last digit; empty for 0.
static void GetRankText(int rank, char* rankStr) {
    if (rank == 0) {
        rankStr[0] = 0;
        return;
    }
    switch (rank % 10) {
    case 1:
        sprintf(rankStr, "%dst", rank);
        return;
    case 2:
        sprintf(rankStr, "%dnd", rank);
        return;
    case 3:
        sprintf(rankStr, "%drd", rank);
        return;
    default:
        sprintf(rankStr, "%dth", rank);
        return;
    }
}

// A day cell. Today's says START or CONTINUE, and yesterday's shows the player's place in the current
// tournament. A tournament's icon goes on its last day.
static s32 PGATour_FillCell(char* dayCellText, CalendarDate date, s32* cellColor, s32* cellState) {
    s32 eventID;
    s32 eventDayNum;
    s32 curEventDayNum;
    s32 dummy;
    u8 onCurrentTournament;

    GameModeDriverPGATour_GetSelectedEvent(&curEventDayNum);
    if (GameModeDriverPGATour_GetEventByDate(date, &eventID, &eventDayNum)) {
        onCurrentTournament = eventID == GameModeDriverPGATour_GetSelectedEvent(&dummy);
        GameModeDriverPGATour_GetEventInfo(eventID);
        if (date == CalendarState.nToday) {
            if (CalendarState.bSeasonOver) {
                strcpy(dayCellText, "");
                *cellState = CALENDAR_CELLSTATE_OTHER_DAY;
            } else if (curEventDayNum == 0) {
                strcpy(dayCellText, "\nSTART");
                *cellState = CALENDAR_CELLSTATE_START;
            } else {
                strcpy(dayCellText, "\nCONTINUE");
                *cellState = CALENDAR_CELLSTATE_CONTINUE;
            }
        } else if (eventDayNum == 0 && onCurrentTournament == 0 && date > CalendarState.nToday) {
            *cellState = CALENDAR_CELLSTATE_UPCOMING;
            strcpy(dayCellText, "");
        } else {
            *cellState = CALENDAR_CELLSTATE_OTHER_DAY;
            strcpy(dayCellText, "");
        }
        if (date == CalendarState.nToday - 1 && onCurrentTournament) {
            GetRankText(GM_PgaTourSim_GetScoreRankFromEntrantID(FE_GetCurrUserID(), PGA_USER_ENTRANT),
                        dayCellText);
        }
        if (onCurrentTournament) {
            *cellColor = CALENDAR_CELLCOLOR_CURRENT_EVENT;
        } else if (FE_GetCurrentProfile()->aTourWins[eventID].award.bWon &&
                   (date < CalendarState.nToday ||
                    (CalendarState.bSeasonOver && date == CalendarState.nToday))) {
            *cellColor = CALENDAR_CELLCOLOR_WON_EVENT;
        } else if (date < CalendarState.nToday ||
                   (CalendarState.bSeasonOver && date == CalendarState.nToday)) {
            *cellColor = CALENDAR_CELLCOLOR_PAST_EVENT;
        } else {
            *cellColor = CALENDAR_CELLCOLOR_UPCOMING_EVENT;
        }
        if (eventDayNum == GameModeDriverPGATour_GetRounds(eventID) - 1) {
            return GameModeDriverPGATour_GetTextureID(eventID);
        }
        return -1;
    }
    *cellState = CALENDAR_CELLSTATE_NO_EVENT;
    dayCellText[0] = 0;
    return -1;
}

// Compares the start of the selected day's tournament (cursor) with that of today's (next).
static s32 PGATour_GetPopupType(CalendarDate date) {
    s32 cursorEventID;
    s32 currentEventID;
    s32 currentDayNum;
    s32 cursorDayNum;
    CalendarDate next;
    CalendarDate cursor;

    GameModeDriverPGATour_GetEventByDate(CalendarState.nToday, &currentEventID, &currentDayNum);
    GameModeDriverPGATour_GetEventByDate(date, &cursorEventID, &cursorDayNum);
    next = GameModeDriverPGATour_GetStartDate(currentEventID);
    cursor = GameModeDriverPGATour_GetStartDate(cursorEventID);
    if (GameModeDriverPGATour_GetUsersCurrentEventID(PLR_1_e) == -1) {
        return CALENDAR_POPUP_PGA_RESULTS;
    }
    if (cursor < next) {
        return CALENDAR_POPUP_PGA_RESULTS;
    }
    if (cursor == next) {
        return currentDayNum == 0 ? CALENDAR_POPUP_PGA_NEXT_EVENT : CALENDAR_POPUP_PGA_IN_PROGRESS;
    }
    return CALENDAR_POPUP_PGA_UPCOMING;
}

// Row 1 is blank and row 2 the tournament's first and last days; the popup shown fills the rest.
static void PGATour_GetPopupRow(int row, char* title, char* text) {
    s32 eventID;
    s32 dayNum;
    char startDateStr[11];
    char endDateStr[11];
    CalendarDate startDate;
    CalendarDate endDate;

    switch (row) {
    case 1:
        title[0] = 0;
        text[0] = 0;
        return;
    case 2:
        GameModeDriverPGATour_GetEventByDate(CalendarState.nSelected, &eventID, &dayNum);
        startDate = GameModeDriverPGATour_GetStartDate(eventID);
        endDate = GameModeDriverPGATour_GetEndDate(eventID);
        CalDate_ToString(startDate, startDateStr);
        CalDate_ToString(endDate, endDateStr);
        strcpy(title, "Dates:");
        sprintf(text, "%s - %s", startDateStr, endDateStr);
        return;
    default:
        switch (CalendarState.nPopupType) {
        case CALENDAR_POPUP_PGA_IN_PROGRESS:
            PGATourPopup_GetRow_EventInProgress(row, title, text);
            return;
        case CALENDAR_POPUP_PGA_RESULTS:
            PGATourPopup_GetRow_EventResults(row, title, text);
            return;
        case CALENDAR_POPUP_PGA_UPCOMING:
            PGATourPopup_GetRow_EventUpcoming(row, title, text);
            return;
        case CALENDAR_POPUP_PGA_NEXT_EVENT:
            PGATourPopup_GetRow_EventNextEvent(row, title, text);
            return;
        }
        break;
    }
}

// The day of the current tournament's next round; CALENDARDATE_INVALID once the season is over.
static CalendarDate PGATour_GetCurrentDay(void) {
    s32 dayNum;
    CalendarDate date;

    date = GameModeDriverPGATour_GetStartDate(GameModeDriverPGATour_GetSelectedEvent(&dayNum));
    CalDate_AddDays(&date, dayNum);
    return date;
}

static char* PGATour_GetEventName(CalendarDate date) {
    s32 eventID;
    s32 dayNum;

    if (GameModeDriverPGATour_GetEventByDate(date, &eventID, &dayNum)) {
        return GameModeDriverPGATour_GetName(eventID);
    }
    return "";
}

// Plays the selected day's tournament with the created golfer; the tournaments before it are played
// out without the player.
static void PGATour_Play(void) {
    s32 eventID;
    s32 dayNum;

    Session_SetGolfer(FIRST_CREATED_GOLFER, PLR_1_e);
    GM_SetModeType(GM_PgaTour_mode);
    GameModeDriverPGATour_GetEventByDate(CalendarState.nSelected, &eventID, &dayNum);
    GameModeDriverPGATour_SkipToEvent(eventID);
}

// Whether the selected day's tournament is not the player's current one.
static u8 PGATour_IsSimulationNecessary(void) {
    s32 eventID;
    s32 selEventID;
    s32 dayNum;

    selEventID = GameModeDriverPGATour_GetSelectedEvent(&dayNum);
    GameModeDriverPGATour_GetEventByDate(CalendarState.nSelected, &eventID, &dayNum);
    return selEventID != eventID;
}

// ---- the real-time events ---------------------------------------------------------------------

static void RealTime_Init(void) {
}

// The calendar runs from January of this year to January of the next.
static u8 RealTime_AtEarliest(void) {
    s32 month;
    s32 day;
    s32 year;

    CalDate_GetMDY(&CalendarState.nToday, &month, &day, &year);
    return CalendarState.nMonth == 1 && CalendarState.nYear == year;
}

static u8 RealTime_AtLatest(void) {
    s32 month;
    s32 day;
    s32 year;

    CalDate_GetMDY(&CalendarState.nToday, &month, &day, &year);
    return CalendarState.nMonth == 1 && CalendarState.nYear == year + 1;
}

// A day cell: the event's icon, no text.
static s32 RealTime_FillCell(char* dayCellText, CalendarDate date, s32* cellColor, s32* cellState) {
    s32 eventID;
    s32 eventDayNum;

    if (GameModeDriverRTE_GetEventByDate(date, &eventID, &eventDayNum)) {
        GameModeDriverRTE_GetCalData(eventID);
        dayCellText[0] = 0;
        return GameModeDriverRTE_UI_GetEventIconIndexOnCal(eventID);
    }
    dayCellText[0] = 0;
    return -1;
}

// Line 1 is the clock's date and time, line 2 today's event.
static void RealTime_GetLine(int lineIndex, char* lineText) {
    char dayTimeStr[32];

    switch (lineIndex) {
    case 1:
        RTClock_GetDateTimeString(dayTimeStr);
        sprintf(lineText, "Today: %s", dayTimeStr);
        return;
    case 2:
        Calendar_GetEventNameLine(CalendarState.nToday, lineText);
        return;
    }
}

static void RealTime_GetBottomLine(CalendarDate date, int lineIndex, char* lineText) {
    Calendar_GetEventNameLine(date, lineText);
}

// A completed event of today would show its results, but GM_RealtimeMode_TodaysEventCompleted always
// answers 0.
static s32 RealTime_GetPopupType(CalendarDate date) {
    if (date < CalendarState.nToday) {
        return CALENDAR_POPUP_RTE_RESULTS;
    }
    if (date == CalendarState.nToday) {
        if (GM_RealtimeMode_TodaysEventCompleted()) {
            return CALENDAR_POPUP_RTE_RESULTS;
        }
        return CALENDAR_POPUP_RTE_TODAY;
    }
    return CALENDAR_POPUP_RTE_UPCOMING;
}

// Row 1 is the selected day's date and row 2 blank; the popup shown fills the rest.
static void RealTime_GetPopupRow(int row, char* title, char* text) {
    char date[11];

    switch (row) {
    case 1:
        CalDate_ToString(CalendarState.nSelected, date);
        strcpy(title, "Date:");
        strcpy(text, date);
        return;
    case 2:
        title[0] = 0;
        text[0] = 0;
        return;
    default:
        switch (CalendarState.nPopupType) {
        case CALENDAR_POPUP_RTE_TODAY:
            RealtimePopup_GetRow_TodaysEvent(row, title, text);
            return;
        case CALENDAR_POPUP_RTE_RESULTS:
            RealtimePopup_GetRow_EventResults(row, title, text);
            return;
        case CALENDAR_POPUP_RTE_UPCOMING:
            RealtimePopup_GetRow_EventUpcoming(row, title, text);
            return;
        }
        break;
    }
}

static CalendarDate RealTime_GetCurrentDay(void) {
    return CalDate_GetToday();
}

static char* RealTime_GetEventName(CalendarDate date) {
    s32 eventID;
    s32 dayNum;

    if (GameModeDriverRTE_GetEventByDate(date, &eventID, &dayNum)) {
        return GameModeDriverRTE_GetName(eventID);
    }
    return "";
}

// Plays today's event, whichever day is selected, with the created golfer.
static void RealTime_Play(void) {
    Session_SetGolfer(FIRST_CREATED_GOLFER, PLR_1_e);
    GM_SetModeType(GM_Realtime_mode);
    GM_RealtimeMode_SelectEventToday();
}

static u8 RealTime_IsSimulationNecessary(void) {
    return 0;
}

// ---- the calendar -----------------------------------------------------------------------------

// Opens the calendar on the month of the driver's current day, or on the month after when that day
// falls past the end of the grid (in December it stays).
void ResetCalendarState(void) {
    CalendarDate date;
    s32 month;
    s32 day;
    s32 year;

    CalendarState.bSeasonOver = 0;
    date = gCalendarGetCurrentDay[CalendarState.nDriver]();
    if (date == CALENDARDATE_INVALID) {
        date = GameModeDriverPGATour_GetEndDate(GameModeDriverPGATour_GetFinalEventOfSeason());
        CalendarState.bSeasonOver = 1;
    }
    CalendarState.nToday = date;
    CalDate_GetMDY(&CalendarState.nToday, &month, &day, &year);
    CalendarState.nMonth = month;
    CalendarState.nYear = year;
    UpdateCalendarState();
    if (CalendarState.nFirstCell + day > CALENDAR_NUM_CELLS && CalendarState.nMonth != 12) {
        CalendarState.nMonth++;
        UpdateCalendarState();
    }
}

// The event on a date as a line of text. The round shown on the PGA TOUR is today's.
static void Calendar_GetEventNameLine(CalendarDate date, char* lineText) {
    char* eventName = gCalendarGetEventName[CalendarState.nDriver](date);
    s32 eventID;
    s32 eventDayNum;

    GameModeDriverPGATour_GetEventByDate(CalendarState.nToday, &eventID, &eventDayNum);
    if (eventName[0] == 0) {
        strcpy(lineText, "No Event Scheduled");
        return;
    }
    if (CalendarState.nDriver == CALENDAR_DRIVER_PGATOUR) {
        sprintf(lineText, "Active Event: %s, Round %d", eventName, eventDayNum + 1);
        return;
    }
    sprintf(lineText, "Event: %s", eventName);
}

// Lays the month shown out on the grid, its first day in the column of its day of the week.
void UpdateCalendarState(void) {
    CalendarDate firstOfMonth;
    s32 prevMonth;
    s32 prevMonthYear;
    u32 daysInMonth;

    daysInMonth = DaysInMonth(CalendarState.nMonth, CalendarState.nYear);
    CalDate_SetMDY(&firstOfMonth, CalendarState.nMonth, 1, CalendarState.nYear);
    CalendarState.nFirstCell = CalDate_GetDayOfWeek(&firstOfMonth);
    CalendarState.nFirstCell = CalendarState.nFirstCell - 1;
    CalendarState.nEndCell = CalendarState.nFirstCell + daysInMonth;
    CalDate_GetPrevMonth(CalendarState.nMonth, CalendarState.nYear, &prevMonth, &prevMonthYear);
    CalendarState.nPrevMonthDays = DaysInMonth(prevMonth, prevMonthYear);
}

// The date in a cell of the grid: the cells around the month shown hold days of the months beside it.
CalendarDate GetDateFromCellIndex(u32 gridCellIndex) {
    CalendarDate date;
    s32 month;
    s32 year;
    u32 day;

    month = 0;
    year = 0;
    if (gridCellIndex < CalendarState.nFirstCell) {
        day = 1 + (CalendarState.nPrevMonthDays - CalendarState.nFirstCell) + gridCellIndex;
        CalDate_GetPrevMonth(CalendarState.nMonth, CalendarState.nYear, &month, &year);
    } else if (gridCellIndex >= CalendarState.nEndCell) {
        day = gridCellIndex - (CalendarState.nEndCell - 1);
        CalDate_GetNextMonth(CalendarState.nMonth, CalendarState.nYear, &month, &year);
    } else {
        day = (gridCellIndex - CalendarState.nFirstCell) + 1;
        month = CalendarState.nMonth;
        year = CalendarState.nYear;
    }
    CalDate_SetMDY(&date, month, day, year);
    return date;
}

// Whether month2 is the month after month1.
static u8 IsAMonthAhead(u32 month1, u32 month2) {
    return month1 + 1 == month2 || (month1 == 12 && month2 == 1);
}

// Whether month2 is the month before month1.
static u8 IsAMonthBehind(u32 month1, u32 month2) {
    return month1 - 1 == month2 || (month1 == 1 && month2 == 12);
}

// The grid cell worked out for a date from its month and day; the year is not compared. -1 when the
// month is not the one shown or a neighbor of it, or a neighbor's day fails the test against the
// grid's edge. The cell can lie past the grid's last one.
s32 GetCellIndexFromDate(CalendarDate date) {
    s32 month;
    s32 day;
    s32 year;
    u32 prevMonthDay;

    prevMonthDay = CalendarState.nPrevMonthDays - CalendarState.nFirstCell;
    CalDate_GetMDY(&date, &month, &day, &year);
    if ((u32)CalendarState.nMonth == month) {
        return day + CalendarState.nFirstCell - 1;
    }
    if (IsAMonthAhead(CalendarState.nMonth, month) && day < CALENDAR_NUM_CELLS - CalendarState.nEndCell) {
        return day + CalendarState.nEndCell - 1;
    }
    if (IsAMonthBehind(CalendarState.nMonth, month) && day > prevMonthDay) {
        return (day - prevMonthDay) - 1;
    }
    return -1;
}
