// TibExt.c: the game's side of EA's libraries (the EA Sports Bio, the shared file library): memory from
// the game's heaps, and the real-time clock.

#include "engine.h"
#include "game.h"
#include "core/easb.h"
#include "Common/SharedFileIO.h"

void* TibExtMemAlloc(u32 uID, u32 uSize, u32 uAlign) {
    return Circular_MemAllocFunc(uSize, Circular_GetCurrentMemType(), uAlign, "TibExt.c", 42);
}

void TibExtMemFree(u32 uID, void* pMem, u32 uSize, u32 uAlign) {
    Circular_MemFreeFunc(pMem);
}

// The libraries' assert handler: does nothing.
void TibExtDebugBreak(const char* strFile, u32 uLine, const char* strValue, const char* strComment) {
}

// The console's clock in seconds since 1970-01-01.
EASTimeT TibExtCurrentTimeGet(void) {
    s32 month;
    s32 day;
    s32 year;
    s32 hour;
    s32 minute;
    s32 second;
    s32 milli;
    CalendarDate date1970;
    CalendarDate dateToday;
    int numDays;
    int numSeconds;

    RTClock_GetCurrentTime(&month, &day, &year, &hour, &minute, &second, &milli);
    // day 0 of month 0: the day before 1 January 1970
    CalDate_SetMDY(&date1970, 0, 0, 1970);
    CalDate_SetMDY(&dateToday, month, day, year);
    numDays = dateToday - date1970 - 1;
    numSeconds = 86400 * numDays;
    numSeconds += minute * 60 + hour * 3600 + second;
    return numSeconds;
}
