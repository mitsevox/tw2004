// GoEntry.c: the game's outer loop. MA_vMain steps gSession.nGameType from start-up through the
// front end, the rounds and back, until the console is reset.

#include "game.h"
#include "golfer.h"
#include "frontend/fe.h"
#include "game/frontend.h"
#include "charstate.h"
#include "core/audtrack.h"
#include "core/gameaudio.h"
#include "game/modes/mode26.h"
#include "pad.h"

static u8   HoleLoader_IsHoleQueued(void);
static void MA_OnLoadLaterHole_Empty(void);

// The game's outer loop: each pass runs the current game type's step and moves nGameType on to the
// next. It ends by resetting the console (GAMESTATE_RESET); no code sets GAMESTATE_QUIT, which would
// leave it.
void MA_vMain(s32 iArgc_p, char** chppArgv_p) {
    u8 bQuitMain;

    bQuitMain = 0;
    GO_vOpenONCE();
    Signature_CheckFile();
    do {
        switch (gSession.nGameType) {
        case GAMESTATE_BOOT:
            if (gSession.uFlags & SESSION_SKIP_STARTUP) {
                GO_vLoadGlobals();
                if (gSession.uFlags & (SESSION_START_IN_ROUND | SESSION_NO_LOADING_SCREEN)) {
                    gSession.nGameType = GAMESTATE_IG_SETUP;
                } else {
                    gSession.nGameType = GAMESTATE_FE_SETUP;
                }
            } else if (gSession.uFlags & (SESSION_START_IN_ROUND | SESSION_NO_LOADING_SCREEN)) {
                GO_vLoadGlobals();
                gSession.nGameType = GAMESTATE_IG_SETUP;
            } else {
                GO_vInitStartup();
                gSession.nGameType = GAMESTATE_STARTUP;
            }
            if (gSession.uFlags & SESSION_DUMMY_PROFILE) {
                UserInfo_CreateDummyUserInfo();
            }
            break;
        case GAMESTATE_STARTUP:
            UI_OpenInterface("startup");
            GO_vRunMainLoop();
            GO_vCloseStartup();
            if (gSession.nExitMode == EXITMODE_NORMAL) {
                gSession.nGameType = GAMESTATE_FE_SETUP;
            } else {
                gSession.nGameType = GAMESTATE_RESET;
            }
            break;
        case GAMESTATE_FE_SETUP:
            GO_vInitFE();
            gSession.nGameType = GAMESTATE_FE_RUN;
            break;
        case GAMESTATE_FE_RUN:
            UI_OnFrontEndStart_Empty();
            if (gFEState.bFirstTime) {
                FE_PlayIntroMovies();
            }
            Gaud_StartFEMusic(gFEState.bFirstTime);
            UI_OpenInterface("frontend");
            GO_vRunMainLoop();
            if (gSession.nExitMode == EXITMODE_NORMAL && gSession.nGameType != GAMESTATE_QUIT) {
                FE_StreamStopAllStreaming();
                if (gSession.uFlags & SESSION_DEMO_SETUP) {
                    GameMode26_StartEvent();
                }
                FEtm_StreamLoadScreen();
                UI_ShowLoadingScreen();
            }
            GO_vCloseFE();
            if (gSession.nGameType == GAMESTATE_QUIT) {
                bQuitMain = 1;
            } else if (gSession.nExitMode == EXITMODE_NORMAL) {
                gSession.nGameType = GAMESTATE_IG_SETUP;
            } else {
                gSession.nGameType = GAMESTATE_RESET;
            }
            break;
        case GAMESTATE_IG_SETUP:
            gSession.nRoundsStarted++;
            GO_vInitIG();
            gSession.nGameType = GAMESTATE_IG_LOAD_HOLE;
            break;
        case GAMESTATE_IG_LOAD_HOLE:
            AI_TargetsClear();
            UI_InitLoadingBar();
            // a hole's sound session is its course + 1, with a second listener in split screen
            Aud_InitSession(AUD_SESSION_COURSE(Game_GetCourse()), AUD_SUBSESSION_PART,
                            gSession.nSplitScreen ? 2 : 1, 0);
            if (!GM_OnFirstSelectedHole()) {
                MA_OnLoadLaterHole_Empty();
                Character_ReloadSacFiles();
            }
            HoleLoader_vLoadQueuedHole();
            Gaud_InitHole();
            HwsRender_InitHole();
            gSession.nGameType = GAMESTATE_IG_PLAY_HOLE;
            break;
        case GAMESTATE_IG_PLAY_HOLE:
            if ((gSession.uFlags & SESSION_DEMO_SETUP) && gSession.bDemo) {
                DEMO_ResetE3DemoTiming();
            }
            GO_vRunMainLoop();
            if (gSession.nGameType == GAMESTATE_QUIT) {
                bQuitMain = 1;
            } else {
                gSession.nGameType = GAMESTATE_IG_EXIT_HOLE;
            }
            break;
        case GAMESTATE_IG_EXIT_HOLE:
            HwsRender_ShutdownHole();
            Gaud_ExitHole();
            Character_ExitHole();
            HoleLoader_CloseCurrentHole();
            EXPERT_UpdateBlingBling();
            if (HoleLoader_IsHoleQueued() && gSession.nExitMode == EXITMODE_NORMAL) {
                gSession.nGameType = GAMESTATE_IG_LOAD_HOLE;
            } else {
                gSession.nGameType = GAMESTATE_IG_SHUTDOWN;
            }
            if (gSession.nExitMode == EXITMODE_NORMAL || gSession.nExitMode == EXITMODE_PLAY_NOW) {
                if ((gSession.uFlags & SESSION_DEMO_SETUP) && gSession.bDemo) {
                    UI_ShowDemoLoadingScreen();
                } else {
                    UI_ShowLoadingScreen();
                }
            }
            CharacterSkin_PostExitHole();
            CharacterTex_WaitEndOfTextureLoader();
            Aud_ExitSession(AUD_SUBSESSION_PART);
            break;
        case GAMESTATE_IG_SHUTDOWN:
            GO_vCloseIG();
            if (gSession.nExitMode == EXITMODE_NORMAL) {
                gSession.nGameType = GAMESTATE_FE_SETUP;
            } else if (gSession.nExitMode == EXITMODE_PLAY_NOW) {
                gSession.nGameType = GAMESTATE_IG_SETUP;
            } else {
                gSession.nGameType = GAMESTATE_RESET;
            }
            if ((gSession.uFlags & SESSION_DEMO_SETUP) && DEMO_EnterE3AttractMode()) {
                DEMO_Start();
                gSession.nGameType = GAMESTATE_IG_SETUP;
            }
            break;
        case GAMESTATE_RESET:
            // Waits for the drawing to finish, blanks the screen, has all four pads find their stick
            // centers again and resets the console to its own menu. Only EXITMODE_RESET leads here, so
            // the restart of the game at the end is never reached.
            Displ_WaitForBreakPoint();
            Displ_StopDiscAndAudio();
            while (!Displ_IsDiscAndAudioStopped()) {
            }
            GXDrawDone();
            VISetPostRetraceCallback(NULL);
            VISetBlack(1);
            VIFlush();
            VIWaitForRetrace();
            VISetBlack(1);
            VIFlush();
            VIWaitForRetrace();
            PADRecalibrate(PAD_CHAN0_BIT);
            PADRecalibrate(PAD_CHAN1_BIT);
            PADRecalibrate(PAD_CHAN2_BIT);
            PADRecalibrate(PAD_CHAN3_BIT);
            if (gSession.nExitMode == EXITMODE_RESET) {
                OSResetSystem(OS_RESET_HOTRESET, 0, 1);
                return;
            }
            OSResetSystem(OS_RESET_RESTART, 1, 0);
            return;
        case GAMESTATE_QUIT:
            bQuitMain = 1;
            break;
        case GAMESTATE_ERROR:
            printf("%s (%ld), We hit an erroroneous mode!\n", "GoEntry.c", 814L);
            break;
        default:
            printf("%s (%ld), Unknown mode.\n", "GoEntry.c", 818L);
            break;
        }
        DL_vWaitForEndOfDrawing();
    } while (!bQuitMain);
    GO_vCloseONCE();
}

// Whether a hole is waiting to be loaded (HoleLoader_QueueNextHole asks for it).
static u8 HoleLoader_IsHoleQueued(void) {
    return gpHoleLoader->bHoleQueued;
}

static void MA_OnLoadLaterHole_Empty(void) {
}

// The course of the current hole.
int Game_GetCourse(void) {
    return gpGame->nCurCourse;
}
