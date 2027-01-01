// GoEntry.c: the game's outer loop. MA_vMain steps gSession.nGameType from start-up through the
// front end, the rounds and back, until the game is left or the console is reset.

#include "game.h"
#include "golfer.h"
#include "frontend/fe.h"
#include "game/frontend.h"
#include "charstate.h"
#include "core/gameaudio.h"
#include "game/modes/mode26.h"
#include "pad.h"

static u8   fn_80008820(void);
static void fn_8000882C(void);

// The game's outer loop: each pass runs the current game type's step and moves nGameType on to
// the next, until type 13 (leave) or type 12 (reset the console).
void MA_vMain(s32 iArgc_p, char** chppArgv_p) {
    u8 bQuit;

    bQuit = 0;
    fn_8006C720();
    SkinBurn_CheckSignatureFile();
    do {
        switch (gSession.nGameType) {
        case GAMESTATE_BOOT:
            if (gSession.uFlags & 0x400) {
                fn_8006C6F0();
                if (gSession.uFlags & 5) {
                    gSession.nGameType = GAMESTATE_IG_SETUP;
                } else {
                    gSession.nGameType = GAMESTATE_FE_SETUP;
                }
            } else if (gSession.uFlags & 5) {
                fn_8006C6F0();
                gSession.nGameType = GAMESTATE_IG_SETUP;
            } else {
                fn_8006CEFC();
                gSession.nGameType = GAMESTATE_STARTUP;
            }
            if (gSession.uFlags & 0x20000) {
                SaveProfile_SetupDummy();
            }
            break;
        case GAMESTATE_STARTUP:
            UI_OpenInterface("startup");
            fn_8006D8E8();
            fn_8006CFC8();
            if (gSession.nExitMode == 0) {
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
            UI_OnFrontEndStart();
            if (gFEState.bFirstTime) {
                FE_PlayIntroMovies();
            }
            Gaud_StartFEMusic(gFEState.bFirstTime);
            UI_OpenInterface("frontend");
            fn_8006D8E8();
            if (gSession.nExitMode == 0 && gSession.nGameType != GAMESTATE_QUIT) {
                FE_StreamStopAllStreaming();
                if (gSession.uFlags & 0x4000) {
                    GameMode26_StartEvent();
                }
                FEtm_StreamLoadScreen();
                UI_ShowLoadingScreen();
            }
            fn_8006CB2C();
            if (gSession.nGameType == GAMESTATE_QUIT) {
                bQuit = 1;
            } else if (gSession.nExitMode == 0) {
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
            // one listener per view
            Aud_InitSession(Game_GetCourse() + 1, 1, gSession.nSplitScreen ? 2 : 1, 0);
            if (!GM_OnFirstSelectedHole()) {
                fn_8000882C();
                Character_ReloadSacFiles();
            }
            HoleLoader_vLoadQueuedHole();
            Gaud_InitHole();
            fn_80112D20();
            gSession.nGameType = GAMESTATE_IG_PLAY_HOLE;
            break;
        case GAMESTATE_IG_PLAY_HOLE:
            if ((gSession.uFlags & 0x4000) && gSession.bDemo) {
                fn_8009A16C();
            }
            fn_8006D8E8();
            if (gSession.nGameType == GAMESTATE_QUIT) {
                bQuit = 1;
            } else {
                gSession.nGameType = GAMESTATE_IG_EXIT_HOLE;
            }
            break;
        case GAMESTATE_IG_EXIT_HOLE:
            fn_80112DA0();
            Gaud_ExitHole();
            Character_ExitHole();
            HoleLoader_CloseCurrentHole();
            Luck_TightenOdds();
            if (fn_80008820() && gSession.nExitMode == 0) {
                gSession.nGameType = GAMESTATE_IG_LOAD_HOLE;
            } else {
                gSession.nGameType = GAMESTATE_IG_SHUTDOWN;
            }
            if (gSession.nExitMode == 0 || gSession.nExitMode == 3) {
                if ((gSession.uFlags & 0x4000) && gSession.bDemo) {
                    UI_ShowDemoLoadingScreen();
                } else {
                    UI_ShowLoadingScreen();
                }
            }
            CharacterSkin_PostExitHole();
            CharacterTex_WaitEndOfTextureLoader();
            Aud_ExitSession(1);
            break;
        case GAMESTATE_IG_SHUTDOWN:
            fn_8006CDC4();
            if (gSession.nExitMode == 0) {
                gSession.nGameType = GAMESTATE_FE_SETUP;
            } else if (gSession.nExitMode == 3) {
                gSession.nGameType = GAMESTATE_IG_SETUP;
            } else {
                gSession.nGameType = GAMESTATE_RESET;
            }
            if ((gSession.uFlags & 0x4000) && fn_8009A1EC()) {
                DEMO_Start();
                gSession.nGameType = GAMESTATE_IG_SETUP;
            }
            break;
        case GAMESTATE_RESET:
            // Reset: wait for the display to finish, black the screen for two frames,
            // recalibrate all four pads and restart (nExitMode 2: a hot reset to the menu).
            fn_800070DC();
            fn_800072E8();
            while (!fn_80007320()) {
            }
            GXDrawDone();
            VISetPostRetraceCallback(NULL);
            VISetBlack(1);
            VIFlush();
            VIWaitForRetrace();
            VISetBlack(1);
            VIFlush();
            VIWaitForRetrace();
            PADRecalibrate(0x80000000);
            PADRecalibrate(0x40000000);
            PADRecalibrate(0x20000000);
            PADRecalibrate(0x10000000);
            if (gSession.nExitMode == 2) {
                OSResetSystem(1, 0, 1);
                return;
            }
            OSResetSystem(0, 1, 0);
            return;
        case GAMESTATE_QUIT:
            bQuit = 1;
            break;
        case GAMESTATE_ERROR:
            printf("%s (%ld), We hit an erroroneous mode!\n", "GoEntry.c", 814L);
            break;
        default:
            printf("%s (%ld), Unknown mode.\n", "GoEntry.c", 818L);
            break;
        }
        DL_vWaitForEndOfDrawing();
    } while (!bQuit);
    fn_8006C770();
}

// A hole load is queued (HoleLoader_QueueNextHole): the loop loads another hole.
static u8 fn_80008820(void) {
    return gpHoleLoader->bHoleQueued;
}

static void fn_8000882C(void) {
}

int Game_GetCourse(void) {
    return gpGame->nCurCourse;
}
