// uiProcessInterface.c: runs the UI of start-up, the menus and a round on EA's UI Studio library. It opens
// a UI set and closes it, runs and draws it each frame, reads the controllers for it, passes its commands to
// the part of the game that is running and fades the screen out when it is left.

#include "golfer.h"
#include "game.h"
#include "game/frontend.h"
#include "frontend/fe.h"
#include "camera.h"
#include "frontend/uistudio.h"
#include "pad.h"
#include "trax.h"

// What UI_OpenInterface gives the studio room for.
#define UI_MAX_SCREENS 10
#define UI_MAX_RATE_FNCS 256
#define UI_MAX_MODALS 2
#define UI_STACK_SIZE 2048          // words
#define UI_RATE_STACK_SIZE 128      // words
#define UI_MS_PER_TICK 16           // a frame

FrontEnd* gpFrontEnd;               // the open UI, NULL when none
static u8 gbUIClosed;               // the UI has shut down after its exit fade
static u8 gbUIRunning;              // the UI is run and drawn: set as it opens, cleared only when its exit
                                    // fade closes it, in start-up and the menus; stays 1 after a round
u8 gbUICloseRequested;              // the exit fade is black: UI_UpdateInterface closes the UI
u8 gbUnreadPausedWithoutScoreCard;  // the scorecard was not up when the game was paused

UIDelayedHint gUIDelayedHint;       // a value a command hands back to the UI as a hint a few frames later
UIState gUIState;                   // the UI's controller input, exit fade and picture table

// Per controller: how many frames the spin button has been held in play (UI_ReadControllers).
static s32 gUIButtonHeldFrames[PLR_CONTROLLER_NUM_LOCAL_CONTROLLERS] = {0};
// The UI event each controller button sends when it is pressed.
static UIButtonEvent gUIButtonEvents[UI_NUM_BUTTON_EVENTS] = {
    {PAD_BUTTON_START, 0x0}, {PAD_BUTTON_Y, 0x6}, {PAD_BUTTON_A, 0x7}, {PAD_BUTTON_UP, 0x2},
    {PAD_BUTTON_DOWN, 0x3}, {PAD_BUTTON_LEFT, 0x4}, {PAD_BUTTON_RIGHT, 0x5}, {PAD_BUTTON_B, 0x8},
    {PAD_BUTTON_X, 0x9}, {PAD_TRIGGER_L, 0xA}, {PAD_TRIGGER_Z, 0xC}, {0, 0xE}, {PAD_TRIGGER_R, 0xB},
    {PAD_TRIGGER_Z, 0xD}, {0, 0xF}, {0, 0x1}
};
// The menu golfer's bHidden, put aside while the chosen mode has too few controllers (-1: none).
static s8 gSavedCrAPHidden = -1;

static void UI_CloseInterface(FrontEnd* pFE);
static void UI_ResolveFileEntries(FrontEnd* pFE);
static TX_STextureGroupTexture* UI_FindTexture(TX_STextureGroup* pBank, u64 uHash);
static void UI_SetTextLineSpacing(f32 fSpacing);
static void ReportUISError(u8 bAssert, const char* szFile, s32 iLine, const char* szError);
static void UI_ScreenDrawDebug(u16 Group, u16 Screen, const char* szText);
static void UI_BlankProcess1(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn);
static void UI_BlankProcess2(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn);
static void UI_BlankProcess3(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn);
static void UI_BlankProcess4(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn);
static void UI_BlankProcess5(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn);
static void UI_BlankProcess6(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn);

// Whether the UI has shut down after its exit fade: the menus' main loop stops on it.
u8 UI_IsClosed(void) {
    return gbUIClosed;
}

// Adds uBase to nCount offsets, nStride words apart, which turns them into pointers.
static void UI_RelocateOffsets(u32* pOffsets, uptr uBase, int nStride, u32 nCount) {
    u32 i;

    for (i = 0; i < nCount; i++) {
        *pOffsets += uBase;
        pOffsets += nStride;
    }
}

// The UI file's tables of colors, textures and pictures.
static inline UIFileTable** UI_GetFileTables(UIFile* pFile) {
    return pFile->pTables->apTables;
}

// Turns the UI file's offsets into pointers: its screen list and table list, each screen's name and data,
// the tables and their entries. An entry's own fields are done later (UI_FindColorTable,
// UI_ResolveFileEntries).
static void UI_RelocateFile(FrontEnd* pFE) {
    u32 i;
    uptr uBase = (uptr)pFE->pFile;

    pFE->pFile->pScreens = (UIFilePairs*)((uptr)pFE->pFile->pScreens + uBase);
    pFE->pFile->pTables = (UIFileTables*)((uptr)pFE->pFile->pTables + uBase);
    UI_RelocateOffsets((u32*)pFE->pFile->pScreens->aPairs, uBase, 1, pFE->pFile->pScreens->nCount * 2);
    UI_RelocateOffsets((u32*)UI_GetFileTables(pFE->pFile), uBase, 1, pFE->pFile->pTables->nCount);
    for (i = 0; i < pFE->pFile->pTables->nCount; i++) {
        UI_RelocateOffsets((u32*)pFE->pFile->pTables->apTables[i]->apEntries, uBase, 1,
                           pFE->pFile->pTables->apTables[i]->nCount);
    }
}

// The studio's message callback (UISMessageFncT): runs a command of a screen's script with the command's
// arguments and the place for its answer. Start-up, the menus and a round have a table of commands each;
// in any other game state the command is dropped.
static void UI_RunGameMessage(s32 MessageID, s32 idxGrp, s32 idxScreen, u32 nParam, void* pParam,
                              void* pReturn) {
    if (gSession.nGameType == GAMESTATE_STARTUP) {
        Startup_RunGameMessage(MessageID, pParam, pReturn);
    }
    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        FE_RunGameMessage(MessageID, pParam, pReturn);
    } else if (gSession.nGameType >= GAMESTATE_IG_SETUP && gSession.nGameType <= GAMESTATE_IG_SHUTDOWN) {
        IG_RunGameMessage(MessageID, pParam, pReturn);
    }
}

// The studio's load callback (UISResLoadFncT): the data of screen number Screen of the UI file, or NULL past
// its last. Group is ignored.
static void* UI_ResLoad(u16 Group, u16 Screen) {
    UIFilePair* pPair;

    if (Screen >= gpFrontEnd->pFile->pScreens->nCount) {
        return NULL;
    }
    pPair = &gpFrontEnd->pFile->pScreens->aPairs[Screen];
    return pPair->pScreenData;
}

// The studio's unload callback (UISResUnloadFncT): nothing to do, as the screens' data stays in the UI file.
static void UI_ResUnload(u16 Group, u16 Screen, void* pData) {
}

static f32 UI_OrderConstants(f32 x) {   // fake match: never called, orders the float constants
    return x + 1.0f;
}

// Draws the UI, once a frame while it is open: alpha blended, without writing depth, in the UI's 512 x 448
// coordinates and with word-wrapped lines set a little closer. Then it counts the frames a delayed hint
// (gUIDelayedHint) has waited and sends it when they are up: hint 0x23 in the menus, 0x24 in a round.
void UI_DrawInterface(s32 nTicks) {
    s32 aArgs[1];

    if (gbUIRunning) {
        PR_vSetCurrentUsage(PR_USAGE_2D);
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
        DS_vEnableZBufferUpdate(0);
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 1);
        RenderState_Flush();
        if (gbUIFirstMenuDraw && gSession.nGameType == GAMESTATE_FE_RUN) {
            UI_ClearFirstMenuDraw();
        }
        PR_vSetCurrentColor(NULL);
        RenderView_SetScale(1.0f / SCREEN_WIDTH, 1.0f / SCREEN_HEIGHT);
        FO_vSetCurrentAddMode(FO_ADD_AT_ONCE);
        FO_SetWordWrap(1);
        UI_SetTextLineSpacing(0.85f);
        if (gpFrontEnd != NULL) {
            UISDrawObjects(gpFrontEnd->pHandler, nTicks);
        }
        UI_SetTextLineSpacing(1.0f);
        FO_SetWordWrap(0);
        RenderView_SetScale(1.0f, 1.0f);
        DS_vEnableZBufferUpdate(1);
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
        DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
        RenderState_Flush();
        if (gUIDelayedHint.nFrames <= 2 && gUIDelayedHint.nFrames >= 0) {
            gUIDelayedHint.nFrames++;
        } else if (gUIDelayedHint.nFrames > 2) {
            gUIDelayedHint.nFrames = -1;
            Mem_set(aArgs, 0, sizeof(aArgs));
            aArgs[0] = gUIDelayedHint.nValue;
            if (gSession.nGameType == GAMESTATE_FE_RUN) {
                UISProcessHint(gpFrontEnd->pHandler, 0x23, 1, aArgs);
            }
            if (gSession.nGameType >= GAMESTATE_IG_SETUP && gSession.nGameType <= GAMESTATE_IG_SHUTDOWN) {
                UISProcessHint(gpFrontEnd->pHandler, 0x24, 1, aArgs);
            }
        }
        FO_vSetDefaultStates();
    }
}

// Lets a controller's buttons reach the UI, or not.
void UI_SetControllerEnabled(s32 nController, s32 bEnabled) {
    gUIState.aPadsEnabled[nController] = bEnabled;
}

// Reads the controllers for the UI, once a frame. The main stick works as the D-pad in start-up, the menus
// and the pause menu. In a round that is not paused the rest is skipped while a fade covers a player's view,
// except under the heartbeat camera.
//
// A held direction counts as pressed, and is pressed again every 9 frames for as long as the controller's
// buttons stay the same. In the menus, speed golf on points (unless a CPU player is in) and the long drive
// race need two controllers. With fewer, hint 0x34 tells the UI so each frame, the buttons are blocked and
// the menu golfer is hidden. With enough, and in other modes with any, hint 0x2D is sent each frame instead.
//
// A button pressed on an enabled controller sends the UI its event, unless the buttons are blocked, the
// screen is fading out or a movie is queued. In the menus hint 0x22 says that any button is held. In play,
// the spin button held over 10 frames sends the UI a message of its own (GUI_SendButtonHeld).
static void UI_ReadControllers(void) {
    f32 fOne;
    s32 aArgs[1];
    u32 aButtons[PLR_CONTROLLER_NUM_LOCAL_CONTROLLERS];
    u32 aPressed[PLR_CONTROLLER_NUM_LOCAL_CONTROLLERS];
    View* pView;
    int i;
    int j;
    int k;
    UIButtonEvent* pEvent;
    u32* pPressed;
    u32* pButtons;

    fOne = 1.0f;
    if (gSession.nGameType == GAMESTATE_FE_RUN || gSession.nGameType == GAMESTATE_STARTUP ||
        (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE && GUI_IsPauseMenuOpen())) {
        Input_vEmulateDPad(1);
    } else {
        Input_vEmulateDPad(0);
    }
    if (gSession.nGameType >= GAMESTATE_IG_SETUP && gSession.nGameType <= GAMESTATE_IG_SHUTDOWN
        && gSession.nPaused == 0) {
        for (i = 0; i < gSession.nNumPlayers; i++) {
            pView = ViewController_GetCameraControl(gPlayers[i].viewControllerID[0]);
            if ((CameraController_IsFadeOn(pView) || pView->script.nFade == CAMFADE_HOLD)
                && pView->nCurCamera != CAMMODE_HEART_BEAT) {
                return;
            }
        }
    }
    // fake match: nNumPluggedIn is cleared through the two array pointers, one a copy of the other
    pPressed = (u32*)&gUIState.nNumPluggedIn;
    pButtons = (u32*)(void*)pPressed;
    *pButtons = 0;
    Mem_set(aArgs, 0, sizeof(aArgs));
    pButtons = aButtons;
    pPressed = aPressed;
    for (i = 0; i < INPUT_NUM_PADS; i++) {
        if (Input_bDoesPadExist(i)) {
            gUIState.aPadsPluggedIn[i] = 1;
            gUIState.nUnreadFramesNoPad = 0;
            gUIState.nNumPluggedIn++;
        } else {
            gUIState.aPadsPluggedIn[i] = 0;
        }
        if (gUIState.aPadsPluggedIn[i]) {
            pButtons[i] = Input_ReadControlPad(i);
            if (pButtons[i] & PAD_BUTTON_DOWN << 16) {
                pButtons[i] |= PAD_BUTTON_DOWN;
            }
            if (pButtons[i] & PAD_BUTTON_UP << 16) {
                pButtons[i] |= PAD_BUTTON_UP;
            }
            if (pButtons[i] & PAD_BUTTON_RIGHT << 16) {
                pButtons[i] |= PAD_BUTTON_RIGHT;
            }
            if (pButtons[i] & PAD_BUTTON_LEFT << 16) {
                pButtons[i] |= PAD_BUTTON_LEFT;
            }
            if (gUIState.aLastButtons[i] != pButtons[i]) {
                gUIState.aHeldFrames[i] = 0;
            } else if (gUIState.aHeldFrames[i] > 8) {
                gUIState.aHeldFrames[i] = 0;
                gUIState.aLastButtons[i] = 0;
            }
            gUIState.aHeldFrames[i]++;
            pPressed[i] = pButtons[i] & ~gUIState.aLastButtons[i];
            gUIState.aLastButtons[i] = pButtons[i];
        }
        gUIState.aUnreadPadsPluggedIn[i] = gUIState.aPadsPluggedIn[i];
    }
    if (gUIState.nNumPluggedIn == 0) {
        gUIState.nUnreadFramesNoPad++;
    }
    if (gUIState.nNumPluggedIn > 0 && gSession.nGameType == GAMESTATE_FE_RUN &&
        ((GM_GetModeType() != GM_SpeedGolfPoints_mode && GM_GetModeType() != GM_LongDriveRace_mode)
         || gUIState.nNumPluggedIn >= 2 ||
         gFEState.aCPU[0] || gFEState.aCPU[1])) {
        if (gSavedCrAPHidden != -1) {
            gpCrAPState->bHidden = gSavedCrAPHidden;
            gSavedCrAPHidden = -1;
        }
        gUIState.bHideMenuGolfer = 0;
        UISProcessHint(gpFrontEnd->pHandler, 0x2D, 1, aArgs);
        gUIState.bButtonsBlocked = 0;
    }
    if (((GM_GetModeType() == GM_SpeedGolfPoints_mode && !gFEState.aCPU[0] && !gFEState.aCPU[1]) ||
         GM_GetModeType() == GM_LongDriveRace_mode) &&
        gUIState.nNumPluggedIn < 2 && gSession.nGameType == GAMESTATE_FE_RUN) {
        if (gSavedCrAPHidden == -1) {
            gSavedCrAPHidden = gpCrAPState->bHidden;
        }
        UISProcessHint(gpFrontEnd->pHandler, 0x34, 1, aArgs);
        gUIState.bButtonsBlocked = 1;
        gUIState.bHideMenuGolfer = 1;
    }
    aArgs[0] = 0;
    if (gUIState.bFadeToBlack == 0 && FE_movieIsQueueEmpty() && gUIState.bButtonsBlocked == 0) {
        for (k = 0; k < INPUT_NUM_PADS; k++) {
            if (gUIState.aPadsPluggedIn[k] && gUIState.aPadsEnabled[k]) {
                if (gSession.nGameType != GAMESTATE_IG_PLAY_HOLE
                    || (gSession.nPaused != SESSION_PAUSED_FOR_CONTROLLER && gSession.nPaused != 3)) {
                    pEvent = gUIButtonEvents;
                    for (j = 0; j < UI_NUM_BUTTON_EVENTS; j++) {
                        if (pEvent->uMask & pPressed[k]) {
                            UISProcessEvent(gpFrontEnd->pHandler, k, pEvent->nEvent, 1, &fOne, 0);
                        }
                        pEvent++;
                    }
                    if (pButtons[k] != 0 && gSession.nGameType == GAMESTATE_FE_RUN) {
                        UISProcessHint(gpFrontEnd->pHandler, 0x22, 1, aArgs);
                    }
                }
                if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
                    GUI_OnControllerPresent(k);
                }
                if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
                    if (Input_ReadControlPad(k) & Input_uiMap(INPUT_SPIN, 1)) {
                        gUIButtonHeldFrames[k]++;
                    } else {
                        gUIButtonHeldFrames[k] = 0;
                    }
                }
                if (gUIButtonHeldFrames[k] > 10) {
                    GUI_SendButtonHeld(k);
                    gUIButtonHeldFrames[k] = 0;
                }
            }
        }
    }
}

// Runs the UI, once a frame while it is open: its queued events first, then the controllers. Once the exit
// fade is black (gbUICloseRequested) it closes the UI instead of reading them.
void UI_UpdateInterface(u32 nTicks) {
    if (gbUIRunning) {
        if (gpFrontEnd != NULL) {
            UISIdleProcess(gpFrontEnd->pHandler, nTicks);
        }
        if (gbUICloseRequested) {
            UI_CloseInterface(gpFrontEnd);
            gbUICloseRequested = 0;
            gbUIRunning = 0;
            gbUIClosed = 1;
        } else if (gpFrontEnd != NULL) {
            UI_ReadControllers();
        }
    }
}

// Finds the UI file's color table, the last table whose first entry is a color, for the UI's elements to
// pick colors from, and turns its entries' offsets into pointers. NULL when the file has none.
static void UI_FindColorTable(FrontEnd* pFE) {
    uptr uBase = (uptr)pFE->pFile;
    UIFileTable* pTable;
    u8 bFound = 0;
    int nTables;
    int i;

    nTables = pFE->pFile->pTables->nCount;
    for (i = 0; i < nTables; i++) {
        pTable = pFE->pFile->pTables->apTables[i];
        if ((u32)pTable->nCount != 0 && pTable->apEntries[0]->uFlags == UIFILEENTRY_COLOR) {
            pFE->pColorTable = pTable;
            bFound = 1;
        }
    }
    if (bFound) {
        for (i = 0; i < pFE->pColorTable->nCount; i++) {
            pFE->pColorTable->apEntries[i]->pColor =
                    (u8*)((uptr)pFE->pColorTable->apEntries[i]->pColor + uBase);
        }
    } else {
        pFE->pColorTable = NULL;
    }
}

// Finds what the UI file's entries name. A texture is looked for in its texture bank, except in the menus,
// which have banks of their own (gFEtmBanks). A picture is looked for in the picture list, when that is
// loaded; the entry it is found for starts with no decoded picture.
static void UI_ResolveFileEntries(FrontEnd* pFE) {
    u32 k;
    UIFileTable* pTable;
    UIFileEntry* pEntry;
    u64 uHash;
    char* szName;
    int nBank;
    u32 i;
    u32 j;

    for (i = 0; i < pFE->pFile->pTables->nCount; i++) {
        pTable = pFE->pFile->pTables->apTables[i];
        for (j = 0; j < pTable->nCount; j++) {
            pEntry = pTable->apEntries[j];
            szName = pEntry->szName;
            if (pEntry->uFlags == UIFILEENTRY_TEXTURE) {
                if (gSession.nGameType != GAMESTATE_FE_RUN) {
                    uHash = FEtm_PackName(szName);
                    nBank = UI_GetTextureBankIndex(szName);
                    if (nBank != -1) {
                        pEntry->pResource = UI_FindTexture(gpFrontEnd->pTextureBanks->apTextureBanks[nBank],
                                                           uHash);
                    }
                }
            } else if (pEntry->uFlags == UIFILEENTRY_PICTURE && pFE->pPictureList != NULL) {
                gUIState.nPictureTable = i;
                for (k = 0; k < pFE->pPictureList->nCount; k++) {
                    if (strcmp(pEntry->szName, pFE->pPictureList->apPictures[k]->szName) == 0) {
                        pEntry->pResource = pFE->pPictureList->apPictures[k];
                        pEntry->pPict = NULL;
                        break;
                    }
                }
            }
        }
    }
}

// Which of the UI's texture banks holds the texture of that name. Names that start with "tu" are the
// lessons': bank 1 while a lesson runs, none (-1) otherwise. Every other name, and every name in start-up, is
// in bank 0.
int UI_GetTextureBankIndex(const char* szName) {
    if (gSession.nGameType == GAMESTATE_STARTUP) return 0;
    if (szName[0] == 't' && szName[1] == 'u') {
        if (Lessons_IsRunning()) return 1;
        return -1;
    }
    return 0;
}

// Opens the UI set szSet ("startup", "frontend" or "ingame") from what uiLoadFile.c has loaded: makes the UI
// file ready, sets up the studio with the UI's plugins and the game's callbacks, hands it the file's
// "GlobalScript" screen if there is one, and loads and activates screen 0. Start-up's screen 0 is given two
// zero arguments; the menus' golfer textures are set up too.
FrontEnd* UI_OpenInterface(char* szSet) {
    s32 aArgs[2];
    int i;

    gbUICloseRequested = 0;
    gbUIRunning = 1;
    gbUIClosed = 0;
    UI_SetInterfaceName(szSet);
    gpFrontEnd = Circular_MemAllocFunc(sizeof(FrontEnd), MEMTYPE_LOW, 16, "uiProcessInterface.c", 904);
    gpFrontEnd->fDrawDepth = 0.0f;
    gpFrontEnd->pFile = UI_GetFileData(szSet);
    gpFrontEnd->pTextureBanks = UI_GetTextureBanks(szSet);
    gpFrontEnd->pPictureList = UI_GetPictureList(szSet);
    gpFrontEnd->pFonts = UI_GetFonts(szSet);
    UITransform_Init();
    gUIState.aPadsAssigned[0] = 0;
    gUIState.aPadsAssigned[1] = 0;
    gUIState.aPadsAssigned[2] = 0;
    gUIState.aPadsAssigned[3] = 0;
    gUIState.bFadeToBlack = 0;
    gUIState.fFade = 0.0f;
    gUIDelayedHint.nValue = 0;
    gUIDelayedHint.nFrames = -1;
    UI_RelocateFile(gpFrontEnd);
    UI_ResolveFileEntries(gpFrontEnd);
    UI_FindColorTable(gpFrontEnd);
    gpFrontEnd->pHandler = Circular_MemAllocFunc(
            UISGetMemSize(UI_MAX_SCREENS, UI_NUM_PLUGINS, UI_MAX_RATE_FNCS, UI_MAX_MODALS, UI_STACK_SIZE,
                          UI_RATE_STACK_SIZE),
            MEMTYPE_LOW, 16, "uiProcessInterface.c", 943);
    UISInit(gpFrontEnd->pHandler, UI_MAX_SCREENS, UI_NUM_PLUGINS, UI_MAX_RATE_FNCS, UI_MAX_MODALS,
            UI_STACK_SIZE, UI_RATE_STACK_SIZE, UI_MS_PER_TICK);
    UISRegisterPluginFnc(gpFrontEnd->pHandler, UI_PLUGIN_POLYGON, UIPoly_ProcessMessage);
    UISRegisterPluginFnc(gpFrontEnd->pHandler, UI_PLUGIN_BLANK_1, UI_BlankProcess1);
    UISRegisterPluginFnc(gpFrontEnd->pHandler, UI_PLUGIN_BLANK_2, UI_BlankProcess2);
    UISRegisterPluginFnc(gpFrontEnd->pHandler, UI_PLUGIN_BLANK_3, UI_BlankProcess3);
    UISRegisterPluginFnc(gpFrontEnd->pHandler, UI_PLUGIN_BLANK_4, UI_BlankProcess4);
    UISRegisterPluginFnc(gpFrontEnd->pHandler, UI_PLUGIN_BLANK_5, UI_BlankProcess5);
    UISRegisterPluginFnc(gpFrontEnd->pHandler, UI_PLUGIN_BLANK_6, UI_BlankProcess6);
    UISRegisterPluginFnc(gpFrontEnd->pHandler, UI_PLUGIN_TEXT, UIText_ProcessMessage);
    UISRegisterPluginFnc(gpFrontEnd->pHandler, UI_PLUGIN_ARC, UIArc_ProcessMessage);
    UISRegisterResourceFncs(gpFrontEnd->pHandler, UI_ResLoad, UI_ResUnload);
    UISRegisterTransformFncs(gpFrontEnd->pHandler, UITransform_ProcessActionCallback);
    UISRegisterMessageFnc(gpFrontEnd->pHandler, UI_RunGameMessage);
    for (i = 0; i < (s32)gpFrontEnd->pFile->pScreens->nCount; i++) {
        if (strcmp(gpFrontEnd->pFile->pScreens->aPairs[i].szName, "GlobalScript") == 0) {
            UISSetGlobalScript(gpFrontEnd->pHandler, gpFrontEnd->pFile->pScreens->aPairs[i].pScreenData);
            break;
        }
    }
    if (gSession.nGameType != GAMESTATE_STARTUP) {
        UISLoadScreen(gpFrontEnd->pHandler, 0, 0, 0, NULL);
    } else {
        aArgs[0] = 0;
        aArgs[1] = 0;
        UISLoadScreen(gpFrontEnd->pHandler, 0, 0, 2, aArgs);
    }
    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        FE_InitGolferTextures();
    }
    UISSetScreenActive(gpFrontEnd->pHandler, 0, 0);
    UISRegisterScreenDrawDebugFnc(gpFrontEnd->pHandler, UI_ScreenDrawDebug);
    UISRegisterRuntimeErrorFnc(ReportUISError);
    return gpFrontEnd;
}

// Shuts the UI down and frees it, with the fonts, pictures, textures and UI file it was opened with. When
// start-up ends normally its movies and legal screen play first. Leaving the menus brings the picture list
// back from ARAM and frees it.
static void UI_CloseInterface(FrontEnd* pFE) {
    int i;

    UI_FreeAllEntryPictures();
    if (gSession.nGameType == GAMESTATE_STARTUP && gSession.nExitMode == EXITMODE_NORMAL) {
        UI_PlayStartUpMovies();
    } else if (gSession.nGameType == GAMESTATE_FE_RUN) {
        for (i = 0; i < FETM_NUM_BANKS; i++) {
            if (gUITxf2BankMarkOnExit[i] != 0) {
                gUITxf2BankState[i].bUnreadMarkedOnExit = 1;
                gUITxf2BankState[i].bUnread = 0;
            }
        }
        gbUIFirstMenuDraw = 1;
        UI_ClearFirstMenuDraw();
        UI_RestoreMenuPictures();
        UI_FreeMenuPictures();
    }
    UISShutdown(gpFrontEnd->pHandler);
    UI_FreeFonts(pFE->pFonts);
    UI_FreePictureList(pFE->pPictureList);
    UI_FreeTextureBanks(pFE->pTextureBanks);
    UI_FreeFileData(pFE->pFile);
    Circular_MemFreeFunc(gpFrontEnd->pHandler);
    Circular_MemFreeFunc(gpFrontEnd);
    gpFrontEnd = NULL;
}

// Starts the UI module, as start-up, the menus or a round is set up: no UI file loaded, all four
// controllers enabled and given to no player, no song shown and no message waiting.
void UI_vInitModule(void) {
    s32 i;

    UIText_SetFontDrawAtOnce();
    UI_ResetLoadedFiles();
    gUIState.nUnreadFramesNoPad = 0;
    gUIState.nNumPluggedIn = 0;
    gUIState.bHideMenuGolfer = 0;
    gUIState.bButtonsBlocked = 0;
    for (i = 0; i < INPUT_NUM_PADS; i++) {
        gUIState.aHeldFrames[i] = 0;
        gUIState.aPadsAssigned[i] = 0;
        gUIState.aPadsEnabled[i] = 1;
    }
    gUIState.bUnread = 0;
    UI_EATraxReset();
    GameMsg_ClearPending();
}

// Sends the messages waiting for the UI, once a frame: the menus have their own set.
void UI_SendPendingMessages(void) {
    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        GameMsg_SendPendingMenus();
    } else {
        GameMsg_SendPending();
    }
}

// Ends the UI module, as start-up, the menus or a round shut down. Closes the UI if it is still open.
void UI_vCloseModule(void) {
    if (gpFrontEnd != NULL) {
        UI_CloseInterface(gpFrontEnd);
    }
    UITransform_Shutdown();
    UIText_SetFontDrawQueued();
    UI_EATraxFreeLogo();
}

// The fade to black when the UI is left, a twentieth darker each frame. Once it is black, start-up and a
// round end their main loop, and start-up and the menus ask for the UI to close. The menus also start the
// demo if that is what they are left for, and call an empty movie function for three of the game modes.
void UI_ExitFade(void) {
    f32 vColor[4];

    if (gUIState.bFadeToBlack == 0) return;
    vColor[0] = 0.0f;
    vColor[1] = 0.0f;
    vColor[2] = 0.0f;
    vColor[3] = gUIState.fFade;
    PostFx_SetFadeAllViews(1, vColor);
    gUIState.fFade += 0.05f;
    if (gUIState.fFade >= 1.0f) {
        gUIState.fFade = 1.0f;
        gSession.nPaused = 0;
        if (gSession.nGameType == GAMESTATE_STARTUP) {
            gbUICloseRequested = 1;
            gSession.bEndLoop = 1;
        } else if (gSession.nGameType == GAMESTATE_FE_RUN) {
            gbUICloseRequested = 1;
            if (gSession.bDemo != 0) {
                DEMO_Start();
            }
            if (GM_GetModeType() == GM_PgaTour_mode) {
                FE_PlayPGATourMovie();
            } else if (GM_GetModeType() == GM_Realtime_mode) {
                FE_PlayRTEMovie();
            } else if (GM_GetModeType() == GM_Laddered_mode) {
                FE_PlayLadderMovie();
            }
        } else {
            gSession.bEndLoop = 1;
        }
    }
}

// Prints an amount of money with a comma every three digits, "1,234,567". The '-' of a negative amount counts
// as a digit, so -123 becomes "-,123".
void UI_GetMoneyString(int money, char* string) {
    char buff[128];
    int nDigit = 1;
    u32 strLen;
    u32 numCommas;
    u32 finLen;
    int i;

    sprintf(string, "%d", money);
    strLen = strlen(string);
    numCommas = strLen / 3;
    if (strLen % 3 == 0) {
        numCommas--;
    }
    finLen = strLen + numCommas;
    buff[finLen] = '\0';
    for (i = finLen - 1; i >= 0; i--) {
        if (nDigit % 4 == 0) {
            buff[i] = ',';
        } else {
            buff[i] = string[strLen - 1];
            strLen--;
        }
        nDigit++;
    }
    sprintf(string, buff);      // used as a format, but it holds only digits, '-' and ','
}

// The studio's runtime-error callback (UISRuntimeErrorFncT): errors are not reported.
static void ReportUISError(u8 bAssert, const char* szFile, s32 iLine, const char* szError) {
}

// The studio's debug-text callback (UISScreenDrawDebugFncT): the text is not shown.
static void UI_ScreenDrawDebug(u16 Group, u16 Screen, const char* szText) {
}

// Finds what the open UI file's entries name again, once the menus' picture list is back from ARAM.
void UI_RefreshFileEntries(void) {
    UI_ResolveFileEntries(gpFrontEnd);
}

// The studio's plugins 1 to 6 (UISPluginFncT) are empty.
static void UI_BlankProcess1(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn) {
}

static void UI_BlankProcess2(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn) {
}

static void UI_BlankProcess3(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn) {
}

static void UI_BlankProcess4(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn) {
}

static void UI_BlankProcess5(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn) {
}

static void UI_BlankProcess6(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn) {
}

// How far apart word-wrapped lines of text are set from now on, in heights of the font.
static void UI_SetTextLineSpacing(f32 fSpacing) {
    FO_SFontPacket* pPacket;
    pPacket = FO_spGetCurrentPacket();
    pPacket->fLineSpacing = fSpacing;
}

// The texture in pBank whose packed name is uHash. A name that is not in the bank gives its first texture.
static TX_STextureGroupTexture* UI_FindTexture(TX_STextureGroup* pBank, u64 uHash) {
    int nTexture = TX_uiFindTextureIndexFromID(pBank, uHash);

    return TX_spGetTextureGroupTextureFromIndex(pBank, nTexture);
}
