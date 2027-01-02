// CalendarScreen.c: the front end's career calendar screen. Its message handlers fill the month grid,
// the lines around it and the day-details popup, move between months and play the selected day, each
// through the current driver's functions (the gCalendar* tables, by CalendarState.nDriver). The last
// four handlers are not the calendar's: a square root, a cheat code and a Play Now flag.

#include "engine.h"
#include "game.h"
#include "game/frontend.h"
#include "game/modes/rte.h"
#include "frontend/fe.h"

// FE message 468: day cell pArgs[0] of the month grid: its day number into the text pArgs[1], and
// what the driver shows on that day: text into pArgs[2], icon (-1 none) into *pArgs[3], color
// (CALENDAR_CELLCOLOR_*) into *pArgs[4] and button (CALENDAR_CELLSTATE_*) into *pArgs[5]. A day of
// the month before or after the one shown always has its own color.
void Calendar_FillCell(MsgArg* pArgs, MsgArg* pResult) {
    char* szDay = ((MsgString*)pArgs[1].p)->pStr;
    char* szText = ((MsgString*)pArgs[2].p)->pStr;
    s32* pIcon = (s32*)pArgs[3].p;
    s32* pCellColor = (s32*)pArgs[4].p;
    s32* pCellState = (s32*)pArgs[5].p;
    u16 nDate = GetDateFromCellIndex(pArgs[0].i);

    sprintf(szDay, "%d", CalDate_GetDay(nDate));
    *pCellColor = CALENDAR_CELLCOLOR_NO_EVENT;
    *pIcon = gCalendarFillCell[CalendarState.nDriver](szText, nDate, pCellColor, pCellState);
    if (CalendarState.nMonth != CalDate_GetMonth(nDate)) {
        *pCellColor = CALENDAR_CELLCOLOR_OTHER_MONTH;
    }
}

// FE message 469: the driver's header line pArgs[0] (1 or 2) into the text pArgs[1]: today's event
// and, for the real-time events, the date and time.
void Calendar_GetLine(MsgArg* pArgs, MsgArg* pResult) {
    gCalendarGetLine[CalendarState.nDriver](pArgs[0].i, ((MsgString*)pArgs[1].p)->pStr);
}

// FE message 483: line pArgs[1] under the grid about day cell pArgs[0] into the text pArgs[2]: 1 the
// date, 2 the driver's line about that day's event. Other lines leave the text as it is.
void Calendar_GetBottomLine(MsgArg* pArgs, MsgArg* pResult) {
    s32 nMonth;
    s32 nDay;
    s32 nYear;
    u16 nDate;
    int nLine = pArgs[1].i;
    char* szLine = ((MsgString*)pArgs[2].p)->pStr;

    nDate = GetDateFromCellIndex(pArgs[0].i);
    CalDate_GetMDY(&nDate, &nMonth, &nDay, &nYear);
    switch (nLine) {
    case 1:
        sprintf(szLine, "Selected Day: %d/%d/%d", nMonth, nDay, nYear);
        return;
    case 2:
        gCalendarGetBottomLine[CalendarState.nDriver](nDate, nLine, szLine);
        return;
    }
}

// FE message 484: the month (1..12) and year the calendar shows into *pArgs[0] and *pArgs[1].
void Calendar_GetMonthShown(MsgArg* pArgs, MsgArg* pResult) {
    s32* pMonth = (s32*)pArgs[0].p;
    s32* pYear = (s32*)pArgs[1].p;

    *pMonth = CalendarState.nMonth;
    *pYear = CalendarState.nYear;
}

// FE message 485: shows the month before, unless the calendar is at the driver's earliest month.
void Calendar_PrevMonth(MsgArg* pArgs, MsgArg* pResult) {
    if (!gCalendarAtEarliest[CalendarState.nDriver]()) {
        if (CalendarState.nMonth == 1) {
            CalendarState.nMonth = 12;
            CalendarState.nYear--;
        } else {
            CalendarState.nMonth--;
        }
    }
    UpdateCalendarState();
}

// FE message 486: shows the month after, unless the calendar is at the driver's latest month.
void Calendar_NextMonth(MsgArg* pArgs, MsgArg* pResult) {
    if (!gCalendarAtLatest[CalendarState.nDriver]()) {
        if (CalendarState.nMonth == 12) {
            CalendarState.nMonth = 1;
            CalendarState.nYear++;
        } else {
            CalendarState.nMonth++;
        }
    }
    UpdateCalendarState();
}

// FE message 487: the grid cell worked out for the career's current day (GetCellIndexFromDate).
void Calendar_GetTodayCell(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GetCellIndexFromDate(CalendarState.nToday);
}

// FE message 488: switches the calendar to driver pArgs[0] (CALENDAR_DRIVER_*) and opens it on that
// driver's current day.
void Calendar_SetDriver(MsgArg* pArgs, MsgArg* pResult) {
    s32 nDriver = pArgs[0].i;

    CalendarState.nDriver = nDriver;
    gCalendarInit[nDriver]();
    ResetCalendarState();
}

// FE message 496: selects day cell pArgs[0] and answers which day-details popup its event shows
// (CALENDAR_POPUP_*; CALENDAR_POPUP_NONE on a day without one).
void Calendar_SelectCell(MsgArg* pArgs, MsgArg* pResult) {
    u16 nDate = GetDateFromCellIndex(pArgs[0].i);
    s32 nPopupType;

    CalendarState.nSelected = nDate;
    if (gCalendarGetEventInfoByDate[CalendarState.nDriver](nDate)) {
        nPopupType = gCalendarGetPopupType[CalendarState.nDriver](nDate);
    } else {
        nPopupType = CALENDAR_POPUP_NONE;
    }
    CalendarState.nPopupType = nPopupType;
    pResult->i = nPopupType;
}

// FE message 497: row pArgs[0] of the day-details popup into the texts pArgs[1] (title) and
// pArgs[2]: row 0 names the selected day's event, the driver fills every other row.
void Calendar_GetPopupRow(MsgArg* pArgs, MsgArg* pResult) {
    int nRow = pArgs[0].i;
    char* szTitle = ((MsgString*)pArgs[1].p)->pStr;
    char* szText = ((MsgString*)pArgs[2].p)->pStr;

    switch (nRow) {
    case 0:
        strcpy(szTitle, "Event:");
        strcpy(szText, gCalendarGetEventName[CalendarState.nDriver](CalendarState.nSelected));
        break;
    default:
        gCalendarGetPopupRow[CalendarState.nDriver](nRow, szTitle, szText);
        break;
    }
}

// FE message 511: does nothing.
void GM_vFEMessage511_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// FE message 519: the calendar's play button: sets up the driver's game mode and event.
void Calendar_Play(MsgArg* pArgs, MsgArg* pResult) {
    gCalendarPlay[CalendarState.nDriver]();
}

// FE message 549: whether events before the selected day must be simulated before it can be played.
void Calendar_IsSimulationNecessary(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gCalendarIsSimulationNecessary[CalendarState.nDriver]();
}

// FE message 708: the description of the selected day's real-time event into the text pArgs[0] while
// the day-details popup is the one for today's event, else a single space.
void Calendar_GetRTEDescription(MsgArg* pArgs, MsgArg* pResult) {
    s32 nEvent;
    s32 nDay;
    char* szDescription = ((MsgString*)pArgs[0].p)->pStr;

    switch (CalendarState.nPopupType) {
    case CALENDAR_POPUP_RTE_TODAY:
        GameModeDriverRTE_GetEventByDate(CalendarState.nSelected, &nEvent, &nDay);
        strcpy(szDescription, GameModeDriverRTE_GetDescription(nEvent));
        break;
    default:
        strcpy(szDescription, " ");
        break;
    }
}

// FE message 568: the square root of the float pArgs[0], as a float.
void FE_Sqrt(MsgArg* pArgs, MsgArg* pResult) {
    pResult->f = Math_Sqrt(pArgs[0].f);
}

// FE message 693: whether the cheat code "SHERWOOD TARGET" has been entered.
void FE_IsSherwoodTargetEntered(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = PasswordManager_IsPasswordEntered(PASSWORD_SHERWOOD_TARGET);
}

// FE message 694: sets the Play Now flag that changes the round's loading screen, hole contests and
// medals (PlayNow_GetCalendarFlag) to pArgs[0].
void FE_SetPlayNowCalendarFlag(MsgArg* pArgs, MsgArg* pResult) {
    PlayNow_SetCalendarFlag(pArgs[0].i);
}

// FE message 695: that flag.
void FE_GetPlayNowCalendarFlag(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = PlayNow_GetCalendarFlag();
}
