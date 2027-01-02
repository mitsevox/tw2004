// Demo.c: the demo round. DEMO_Start puts two CPU golfers on the next of four set-ups when the menus
// start the demo, and DEMO_Restore puts the session back after it. The rest is the E3 show demo
// (SESSION_DEMO_SETUP, which no code sets): its own set-ups, and the two-minute count that ends a demo
// round, or a player's round left that long without a button press.

#include "golfer.h"
#include "game.h"
#include "engine.h"

#define DEMO_NUM_SETUPS         4
#define DEMO_E3_TIME_LIMIT      120.0f      // seconds

// Each set-up's course, hole (from 0) and two golfers.
static const s32 gDemoCourses[DEMO_NUM_SETUPS] = {
    COURSE_BETHPAGE_BLACK,
    COURSE_EMERALD_DRAGON,
    COURSE_KAPALUA_PLANTATION,
    COURSE_SAINTANDREWS,
};
static const s32 gDemoHoles[DEMO_NUM_SETUPS] = {17, 17, 17, 17};
static const s32 gDemoFirstGolfers[DEMO_NUM_SETUPS] = {GOLFER_WOODS_e, 12, 9, GOLFER_SUPERTIGER_e};
static const s32 gDemoSecondGolfers[DEMO_NUM_SETUPS] = {4, 15, 27, 7};

static GAME_GLOBALS_t gDemoSavedSession;   // the session as it was before DEMO_Start changed it
static f32 gDemoSeconds;            // seconds of play counted since the last reset
static u8  gbDemoTimedOut;          // that reached DEMO_E3_TIME_LIMIT
static s32 gDemoNextSetup;          // the set-up the next DEMO_Start uses

// Saves the session and sets up the demo: two CPU golfers at stroke play in clear weather, on the
// set-up's hole. When the set-up's course is not on the disc in the drive, the round goes to the next
// course of the list (wrapping) that is. With SESSION_DEMO_SETUP it is one CPU golfer instead, and each
// set-up has a golfer, course and hole of its own for it, with no disc check of that course.
// The pin position chosen here does not last: the round's start sets every hole's from
// gSession.nPinSet (GM_ClearDataForNewGame).
void DEMO_Start(void) {
    int nSetup;

    Mem_cpy(&gDemoSavedSession, &gSession, sizeof(GAME_GLOBALS_t));
    gSession.bDemo = 1;
    gSession.nSplitScreen = 0;
    gSession.bEndLoop = 0;
    gSession.bReplay = 0;
    gSession.nPaused = 0;
    gSession.nNumPlayers = 2;
    GM_SetModeType(GM_Stroke_mode);
    gSession.nController[0] = PLR_CONTROLLER_AI_e;
    gSession.nGolfer[0] = gDemoFirstGolfers[gDemoNextSetup];
    gSession.nTeeSet[0] = 2;
    gSession.aCharacterStyles[0].nShirt = 0;
    gSession.nController[1] = PLR_CONTROLLER_AI_e;
    gSession.nGolfer[1] = gDemoSecondGolfers[gDemoNextSetup];
    gSession.nTeeSet[1] = 2;
    gSession.aCharacterStyles[0].nShirt = 0;
    gSession.options.nWeather = WEATHER_OPTION_CLEAR;
    GM_SetCurrentCourse(gDemoCourses[gDemoNextSetup]);
    GM_SelectHoleSet(HOLESELECT_NONE);
    GM_SelectSingleHole(gDemoHoles[gDemoNextSetup]);
    nSetup = gDemoNextSetup;
    while (!DiscCheck_IsCourseOnDisc()) {
        GM_SetCurrentCourse(gDemoCourses[nSetup++]);
        if (nSetup == DEMO_NUM_SETUPS) {
            nSetup = 0;
        }
    }
    gpGame->nPinSet[GM_GetCurrentHoleIndex()] = 0;
    if (gSession.uFlags & SESSION_DEMO_SETUP) {
        gSession.nNumPlayers = 1;
        gSession.nController[0] = PLR_CONTROLLER_AI_e;
        gSession.nTeeSet[0] = 2;
        gSession.aCharacterStyles[0].nShirt = 0;
        switch (gDemoNextSetup) {
        case 0:
        case 1:
            gSession.nGolfer[0] = GOLFER_SUPERTIGER_e;
            break;
        case 2:
            gSession.nGolfer[0] = 7;
            break;
        case 3:
            gSession.nGolfer[0] = 29;
            break;
        default:
            gSession.nGolfer[0] = GOLFER_SUPERTIGER_e;
            break;
        }
        GM_SelectHoleSet(HOLESELECT_NONE);
        switch (gDemoNextSetup) {
        case 0:
            GM_SetCurrentCourse(COURSE_PINEHURST_NO_2);
            GM_SelectSingleHole(0);
            break;
        case 1:
            GM_SetCurrentCourse(COURSE_KAPALUA_PLANTATION);
            GM_SelectSingleHole(17);
            break;
        case 2:
            GM_SetCurrentCourse(COURSE_EMERALD_DRAGON);
            GM_SelectSingleHole(1);
            break;
        case 3:
            GM_SetCurrentCourse(COURSE_WALLABY_CREEK);
            GM_SelectSingleHole(17);
            break;
        }
        gpGame->nPinSet[GM_GetCurrentHoleIndex()] = Misc_RandFunc(RANDOM_GAME) & 3;
    }
    gDemoNextSetup++;
    gDemoNextSetup &= DEMO_NUM_SETUPS - 1;
}

// Starts the two minutes over: as a demo hole begins, at a button press in a player's round, and as the
// ball is hit in the long-drive race.
void DEMO_ResetE3DemoTiming(void) {
    gbDemoTimedOut = 0;
    gDemoSeconds = 0.0f;
}

// Adds the frame's time to the count and answers whether the two minutes are up (never in an online
// game, where the time does not count).
u8 DEMO_IsE3DemoTimedOut(void) {
    if (OnlineGolf_bIsOnlineGame()) {
        return 0;
    }
    gDemoSeconds += gSession.fFrameTime;
    if (gDemoSeconds >= DEMO_E3_TIME_LIMIT) {
        gbDemoTimedOut = 1;
        return 1;
    }
    return 0;
}

// Whether the round just played ran out of time, so that GoEntry.c starts the next demo round.
u8 DEMO_EnterE3AttractMode(void) {
    return gbDemoTimedOut;
}

// After a demo round, puts the session back as DEMO_Start found it, all but the count of rounds started.
void DEMO_Restore(void) {
    int saveGameCount;

    if (gSession.bDemo != 0) {
        saveGameCount = gSession.nRoundsStarted;
        Mem_cpy(&gSession, &gDemoSavedSession, sizeof(GAME_GLOBALS_t));
        gSession.nRoundsStarted = saveGameCount;
    }
}
