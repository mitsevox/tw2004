// gomainloop.c: the game's main loop: starting up and shutting down every system, the frame update
// and the render passes. gSession.nGameType picks the loop's work: the start-up screens, the front
// end or a round (GAME_MODE_e).

#include "game.h"
#include "dynobj.h"
#include "psmgr.h"
#include "lighting.h"
#include "shadow.h"
#include "comiccam.h"
#include "breakline.h"
#include "greengrid.h"
#include "grassshader.h"
#include "uiObject.h"
#include "sitdev.h"
#include "trax.h"
#include "core/startup.h"
#include "core/memcard.h"
#include "core/gbacable.h"
#include "core/goaram.h"
#include "core/audcontainers.h"
#include "core/audtrack.h"
#include "core/gameaudio.h"
#include "core/easb.h"
#include "game/frontend.h"
#include "game/modes/ladder.h"
#include "frontend/fe.h"
#include "lldyntex.h"
#include "llpict.h"
#include "llvideo.h"
#include "ustream.h"
#include "charstate.h"
#include "shaderdata.h"
#include "glows.h"
#include "unsorted/cull.h"

// The render context for what covers the whole screen, whatever views are open, and its three parts:
// made when a game type starts, released when it ends (the start-up screens leave the camera).
static CA_SCamera*      gpGOCamera;
static FB_SFrameBuffer* gpGOFrameBuffer;
static VM_SViewport*    gpGOViewport;
static RC_SRenderCtx*   gpGORenderCtx;

static u8 gbGOFEFrameDrawn;     // the front end has drawn a frame: its interface is drawn from the
                                // second one on

static s32 gGOViewDrawOrder[VIEWCONTROLLER_NUM_VIEWS] = {0, 1, 2, 3};

static void GO_vSwapAllBuffers(void);
static void GO_vInitModules(void);
static void GO_vCloseModules(void);
static void GO_vSetGenericViewStates(int iViewID_p);
static void GO_vSetGenericFrameStates(void);
static u8   GO_vSwitchGameMode(void);
static u8   GO_drawCharacterInViewPortTest(int viewport);
static void GO_vRenderInGame(void);
static void GO_vRenderStartup(void);
static void GO_vRenderFE(void);
static void GO_SetUIDrawDepth(f32 fDepth);
static u8   HoleLoader_IsHoleQueued(void);
static void GO_SwapAllBuffers_Empty(int nField);
static void GO_InitModules_Empty(void);
static void GO_CloseModules_Empty(void);
static void GO_ClearCurrentRenderCtxScreen(u32 uFlags);
static void GO_ApplyCurrentRenderCtx(void);
static void GO_InitGameType_Empty(int bFrontEnd);
static void GO_CloseGameType_Empty(int bFrontEnd);
static void GO_CreateScreenCopy(s32 nWidth, s32 nHeight, s32 nUnreadBytesPerPixel, s32 nPixelFormat);
static void GO_DestroyScreenCopy(void);
static void GO_SendCloseIGMessage(void);
static void GO_RunFrameEndHooks(void);
static void GO_RunFrameEndHook(s32 nType);
static void GO_RunViewEndHooks(void);
static void GO_RunViewEndHook(s32 nType);
static void GO_RunViewResumeHook(s32 nType);
static void GO_RunViewSuspendHook(s32 nType);
static void GO_RunViewStartHooks(void);
static void GO_RunViewStartHook(s32 nType);
static void GO_RunFrameStartHooks(void);
static void GO_RunFrameStartHook(s32 nType);
static void GO_RunFrameEndHooks_Empty(void);
static void GO_RunViewEndHooks_Empty(void);
static void GO_RunViewResumeHooks_Empty(void);
static void GO_RunViewSuspendHooks_Empty(void);
static void GO_RunViewStartHooks_Empty(void);
static void GO_RunFrameStartHooks_Empty(void);
static u8   Weather_IsLastHoleOfSpell(void);
static void GO_UpdateSunFlareAfterFrame(void);

// How hard it rains: 0.25 to 1 when picked at random, up to 1.5 in the middle of a long spell of
// changing weather, or the amount a challenge or a replay forces (only meaningful while
// Weather_IsRaining).
f32 Weather_GetRainStrength(void) {
    return gpWeatherMgr->fStrength;
}

// What has to keep running inside a loop that waits (for the memory card, or for an animation to
// stream in): the sound, the link to a Game Boy Advance unless it was never started, found none or has
// failed, and the reset button, whose press is kept.
void GO_vMinimalMainLoop(void) {
    Gaud_Cycle();
    if (Gba_GetState() != GBALINK_NOT_STARTED && Gba_GetState() != GBALINK_FAILED
        && Gba_GetState() != GBALINK_NOT_FOUND) {
        Gba_PollLink();
    }
    if (!gbResetButtonPressed) {
        gbResetButtonPressed = OSGetResetButtonState();
    }
    Displ_WaitFrameEmpty();
}

// Each frame's start: tells the systems that could keep a buffer for each video field which field the
// frame is for. None does: two of the calls are empty, and what the characters' stores is never read.
static void GO_vSwapAllBuffers(void) {
    GO_SwapAllBuffers_Empty(gDispFrameCount & 1);
    RenderView_SetField_Empty(gDispFrameCount & 1);
    if (gSession.nGameType != GAMESTATE_STARTUP) {
        CharacterRender_SetCurrentBuffer(gDispFrameCount & 1);
    }
}

// Streams in the globals, with every system up just for that, for a boot that skips the start-up
// screens (they stream the globals in themselves). Nothing asks for such a boot, so it never runs.
void GO_vLoadGlobals(void) {
    GO_vInitModules();
    StreamManagerGlobals_RegisterStreamClients();
    StreamManagerGlobals_StreamFiles();
    StreamManagerGlobals_UnregisterStreamClients();
    GO_vCloseModules();
}

// Once, as the game boots.
void GO_vOpenONCE(void) {
    Circular_InitBuffer();
    PLR_OpenONCE_Empty();
    FE_vOpenONCE();
    CA_vInitOnce();
    Physics_InitOnce();
    UserManager_OpenOnce();
    STATEMAIN_OpenONCE();
    GOLFERSTATE_OpenONCE();
    GM_vInitModuleONCE();
    MC_OpenONCE();
    FE_LogoDesign_OpenOnce();
    EASBio_InitOnce();
    Circular_CloseBuffer();
}

// Once, if the game were left; nothing leaves it, so this never runs.
void GO_vCloseONCE(void) {
    GM_vCloseModuleONCE();
    STATEMAIN_CloseONCE();
    GOLFERSTATE_CloseONCE();
    CA_vCloseOnce();
    UserManager_CloseOnce();
    PLR_CloseONCE_Empty();
    FE_LogoDesign_CloseOnce();
}

// Starts the systems every game type needs; the session gets a new random seed.
static void GO_vInitModules(void) {
    u32 uSeed;

    REPLAY_Init();
    Circular_InitBuffer();
    AudMem_InitModule();
    LLObj_InitModule();
    Resources_InitModule();
    Stream_InitModule();
    GoARAM_InitModule();
    TX_vInitModule();
    GO_InitModules_Empty();
    PR_vInitModule();
    FO_vInitModule();
    DS_vInitModule();
    FB_vInitModule();
    SD_Init();
    VM_vInitModule();
    RC_vInitModule();
    TG_vInitModule();
    TI_vInitModule();
    Legacy_Character_InitModule();
    Session_Init();
    uSeed = Misc_CreateRandomSeed();
    gSession.nSeed = uSeed;
    Misc_InitModule(uSeed);
    Wind_vInitModule();
    Object_InitStateList();
    DynObj_InitModule_Empty();
    Kernel_InitModules_Empty();
    LI_vInitModule();
    LI_InitModules_Empty();
    LF_vInitModule();
    DynObj_InitModule();
    Network_InitModule();
    Pict_InitModule();
    LLVideo_InitModule();
}

// Ends the sound session, if there is one, and shuts down the systems GO_vInitModules started that
// need it.
static void GO_vCloseModules(void) {
    Aud_ExitSession(AUD_SUBSESSION_ALL);
    Network_CloseModule();
    DynObj_CloseModule();
    LF_vCloseModule();
    LI_CloseModules_Empty();
    LI_vCloseModule();
    Kernel_CloseModules_Empty();
    Object_ShutdownStateList();
    DynObj_CloseModule_Empty();
    Wind_vCloseModule();
    Misc_CloseModule();
    Legacy_Character_CloseModule();
    TI_vCloseModule();
    TG_vCloseModule();
    RC_vCloseModule();
    VM_vCloseModule();
    FB_vCloseModule();
    DS_vCloseModule();
    FO_vCloseModule();
    PR_vCloseModule();
    GO_CloseModules_Empty();
    TX_vCloseModule();
    GoARAM_CloseModule();
    Stream_CloseModule();
    Resources_CloseModule();
    SD_Shutdown();
    LLObj_CloseModule_Empty();
    Pict_CloseModule();
    AudMem_CloseModule();
    Circular_CloseBuffer();
}

// Gets a view ready to be drawn: its render context becomes the current one and its depth is
// cleared. In a round, views 0 and 1 also clear the color and alpha, except while the comic camera is
// on: its other panels keep their last pictures.
static void GO_vSetGenericViewStates(int iViewID_p) {
    ViewController_SetCurrentViewController(iViewID_p);
    RC_vSetCurrentRenderCtx(ViewController_GetRenderContext(iViewID_p));
    GO_ApplyCurrentRenderCtx();
    RC_ApplyCurrentViewport();
    if (iViewID_p < VIEWCONTROLLER_NUM_COURSE_VIEWS && !(u8)CameraController_bDontClearFrameBuffer()
        && gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
        GO_ClearCurrentRenderCtxScreen(RC_CLEAR_KEEP_DEPTH_WRITE | RC_CLEAR_WRITE_COLOR);
        return;
    }
    GO_ClearCurrentRenderCtxScreen(RC_CLEAR_KEEP_DEPTH_WRITE);
}

// The renderer's state before anything of a frame is drawn: the whole 512 x 448 screen, depth
// writes on, color but not alpha written, and a blue-gray fog at the default distance.
static void GO_vSetGenericFrameStates(void) {
    f32 fRed = 100.0f;
    f32 fGreen = 100.0f;
    f32 fBlue = 128.0f;

    DS_vEnableZBufferUpdate(1);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetFogStart(FG_FOG_START(FG_DEFAULT_DISTANCE));
    RenderState_SetFogEnd(FG_FOG_END(FG_DEFAULT_DISTANCE));
    RenderState_SetFogColor(fRed, fGreen, fBlue);
    RenderState_Flush();
}

// Starts the front end.
void GO_vInitFE(void) {
    int nView;

    GO_vInitModules();
    GO_CreateScreenCopy(SCREENCOPY_FE_WIDTH, SCREENCOPY_FE_HEIGHT, 4, RENDERSURFACE_FORMAT_32BIT);
    GxUtil_InitAlphaMask();
    MC_Init();
    UI_vInitModule();
    FE_CrAP_InitModule();
    DynTex_InitModule(DYNTEX_FE_READ_BUFFER_SIZE);
    gpGOCamera = CA_spCreateCamera();
    CameraTuning_Init();
    CameraController_Init();
    DynamicCam_Init();
    gpGOFrameBuffer = FB_spCreateFrameBuffer();
    gpGOViewport = VM_spCreateViewport();
    gpGORenderCtx = RC_spCreateRenderCtx(gpGOCamera, gpGOFrameBuffer, gpGOViewport);
    RC_vSetCurrentRenderCtx(gpGORenderCtx);
    TI_vResetCounter(TI_COUNTER_FRONTEND);
    TI_vStartCounter(TI_COUNTER_FRONTEND);
    Aud_InitSession(AUD_SESSION_FRONT_END, AUD_SUBSESSION_ALL, 1, 0);
    FEtm_InitFETextureMgr();
    EASBio_InitFE();
    FE_vInitModule();
    StreamManagerFrontend_RegisterStreamClients();
    Character_InitFE();
    FEObj_InitModule();
    StreamManagerFrontend_StreamFiles();
    StreamManagerFrontend_UnregisterStreamClients();
    // making a player opens view 0, which the menus are drawn in
    PLR_CreatePlayer(PLR_1_e, GOLFER_WOODS_e, PLR_CONTROLLER_1a_e, 0, VIEW_PLACEMENT_LEFT);
    nView = gPlayers[0].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_FRONT_END, 0, nView);
    STATEMAIN_Set(MAINSTATE_FRONTEND);
    GOLFERSTATE_Set(GS_NONE, 0);
    Gaud_InitFE();
    FEObj_InitForRender();
    PostFx_Init();
    FE_LogoDesign_InitModule();
    GO_InitGameType_Empty(1);
}

// Shuts the front end down.
void GO_vCloseFE(void) {
    GO_CloseGameType_Empty(1);
    RC_vReleaseRenderCtx(gpGORenderCtx);
    FE_LogoDesign_CloseModule();
    FE_CharMgrClose();
    FE_vCloseModule();
    VM_vReleaseViewport(gpGOViewport);
    FB_vReleaseFrameBuffer(gpGOFrameBuffer);
    CA_vReleaseCamera(gpGOCamera);
    CameraController_DeInit();
    DynamicCam_DeInit();
    CameraTuning_Close();
    Character_CloseFE();
    Character_FreeFEGolfers();
    PLR_DeleteAll();
    TI_sStopCounter(TI_COUNTER_FRONTEND);
    FE_CrAP_CloseModule();
    DynTex_CloseModule();
    UI_vCloseModule();
    FEtm_CloseFETextureMgr();
    EASBio_ShutdownFE();
    ViewController_Delete(0);
    MC_DeInit();
    PostFx_DeInit();
    FEObj_CloseModule();
    GameMode4_CloseFE_Empty();
    Aud_ExitSession(AUD_SUBSESSION_PART);
    GxUtil_ShutdownAlphaMask_Empty();
    GO_DestroyScreenCopy();
    GO_vCloseModules();
}

// Starts a round.
void GO_vInitIG(void) {
    GO_vInitModules();
    GO_CreateScreenCopy(SCREENCOPY_IG_WIDTH, SCREENCOPY_IG_HEIGHT, 2, RENDERSURFACE_FORMAT_16BIT);
    GxUtil_InitAlphaMask();
    DynTex_InitModule(DYNTEX_IG_READ_BUFFER_SIZE);
    Shadow_Init(0);
    UI_vInitModule();
    Session_SetCharacterStyle();
    Character_InitIG();
    Physics_InitModule();
    gpGOCamera = CA_spCreateCamera();
    gpGOFrameBuffer = FB_spCreateFrameBuffer();
    gpGOViewport = VM_spCreateViewport();
    gpGORenderCtx = RC_spCreateRenderCtx(gpGOCamera, gpGOFrameBuffer, gpGOViewport);
    RC_vSetCurrentRenderCtx(gpGORenderCtx);
    Ter_vInitModule();
    Ter_Init();
    Aud_InitSession(AUD_SESSION_ROUND, AUD_SUBSESSION_ALL, (gSession.nSplitScreen != 0) + 1, 0);
    Weather_Init();
    StreamManagerIngame_RegisterStreamClients();
    IG_InitGameMessages();
    STATEMAIN_Set(MAINSTATE_INGAME);
    GM_InitModule_PreDataStream();
    SitDev_vInitModule();
    CameraTuning_Init();
    CameraController_Init();
    DynamicCam_Init();
    StaticCam_Init();
    ComicCam_InitComicCam();
    Kernel_InitModule();
    GO_InitGameType_Empty(0);
    StreamManagerIngame_SetupFileStream();
    UI_LoadLoadingBarTexture();
    StreamManagerIngame_StreamFiles();
    StreamManagerIngame_UnregisterStreamClients();
    DF_Init();
    TARGET_Init();
    AI_TargetsInit();
    UI_Obj_InitModule();
    ViewController_ResetAll();
    PLR_CreateAll();
    GM_InitModule_PostDataStream();
    Character_PostInit();
    if (!gSession.nSplitScreen) {
        GLW_vInitModule(1);
    } else {
        GLW_vInitModule(2);
    }
    BreakLine_InitModule();
    BFX_vInit();
    BallGlow_Init();
    PsMgr_Init();
    FstPart_Init();
    MC_Init();
    BS_vInit();
    GR_vInit();
    HoleLoader_QueueNextHole();
    UI_OpenInterface("ingame");
    GO_SetUIDrawDepth(1.0f);
    SW_vInitModule();
    REPLAY_InitModule();
    GameEffects_InitGameEffectSettings();
    PsBallFx_InitModule();
    Grass_InitModule();
    TI_vResetCounter(TI_COUNTER_GAME);
    TI_vStartCounter(TI_COUNTER_GAME);
    if (gSession.nExitMode == EXITMODE_PLAY_NOW) {
        GM_SetModeType(GM_PlayNow_mode);
        PlayNow_StartChallenge();
        gSession.nExitMode = EXITMODE_NORMAL;
    }
    GM_SetupDefaultProfile();
    GUI_ClearControllersPulled();
    EXPERT_Init();
    DynChain_InitIG_Empty();
    EVENT_InitForGame();
}

// Shuts a round down.
void GO_vCloseIG(void) {
    RC_vReleaseRenderCtx(gpGORenderCtx);
    VM_vReleaseViewport(gpGOViewport);
    FB_vReleaseFrameBuffer(gpGOFrameBuffer);
    CA_vReleaseCamera(gpGOCamera);
    UI_FreeLoadingBarTexture();
    Grass_CloseModule_Empty();
    PsBallFx_CloseModule();
    BFX_vClose();
    BreakLine_CloseModule();
    if (TI_bCounterIsRunning(TI_COUNTER_GAME)) {
        TI_sStopCounter(TI_COUNTER_GAME);
    }
    SitDev_vCloseModule();
    GO_CloseGameType_Empty(0);
    PLR_DeleteAll();
    GR_vClose();
    BS_vClose();
    MC_DeInit();
    if (gSession.nSplitScreen) {
        ViewController_Delete(0);
        ViewController_Delete(1);
    } else {
        ViewController_Delete(0);
        ViewController_Delete(2);
    }
    UI_Obj_CloseModule();
    FstPart_Shutdown();
    PsMgr_Shutdown_Empty();
    Physics_CloseModule();
    BallGlow_Shutdown_Empty();
    GLW_vCloseModule();
    GO_SendCloseIGMessage();
    Shadow_Shutdown();
    REPLAY_CloseModule();
    SW_vCloseModule();
    UI_vCloseModule();
    Character_CloseIG();
    TG_vFreeAllTextureGroups();
    Kernel_CloseModule();
    ComicCam_CloseComicCam();
    CameraController_DeInit();
    DynamicCam_DeInit();
    StaticCam_DeInit();
    CameraTuning_Close();
    GM_DeInitModule();
    Weather_Shutdown_Empty();
    Ter_vCloseModule();
    DynTex_CloseModule();
    gSession.nSplitScreen = 0;
    GxUtil_ShutdownAlphaMask_Empty();
    GO_DestroyScreenCopy();
    GO_vCloseModules();
    DEMO_Restore();
}

// Starts the start-up screens.
void GO_vInitStartup(void) {
    int nView;

    GO_vInitModules();
    MC_Init();
    UI_vInitModule();
    gpGOCamera = CA_spCreateCamera();
    gpGOFrameBuffer = FB_spCreateFrameBuffer();
    gpGOViewport = VM_spCreateViewport();
    gpGORenderCtx = RC_spCreateRenderCtx(gpGOCamera, gpGOFrameBuffer, gpGOViewport);
    RC_vSetCurrentRenderCtx(gpGORenderCtx);
    Startup_InitGameMessages();
    StreamManagerStartup_RegisterStreamClients();
    StreamManagerStartup_StreamFiles();
    StreamManagerStartup_UnregisterStreamClients();
    PLR_CreatePlayer(PLR_1_e, GOLFER_WOODS_e, PLR_CONTROLLER_1a_e, 0, VIEW_PLACEMENT_LEFT);
    GO_CreateScreenCopy(0, 0, 0, RENDERSURFACE_FORMAT_16BIT);
    PostFx_Init();
    nView = gPlayers[0].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_STILL, 0, nView);
    FE_LogoDesign_InitModule();
    DiscCheck_LoadFileLists();
}

// Shuts the start-up screens down.
void GO_vCloseStartup(void) {
    UI_vCloseModule();
    FE_LogoDesign_CloseModule();
    RC_vReleaseRenderCtx(gpGORenderCtx);
    VM_vReleaseViewport(gpGOViewport);
    FB_vReleaseFrameBuffer(gpGOFrameBuffer);
    ViewController_Delete(0);
    MC_DeInit();
    PostFx_DeInit();
    GO_DestroyScreenCopy();
    GO_vCloseModules();
}

// Whether the main loop ends now, so that the next game type can start. Every game type's loop ends once
// the console is to be reset (EXITMODE_RESET). A round also ends when its end was asked for (bEndLoop) or
// another hole is queued, and the demo round (bDemo) at any button. The menus also end when the interface
// has closed. The start-up screens also end when that was asked for, and the screen is darkened first.
// Nothing turns on the E3 demo set-up (SESSION_DEMO_SETUP), in which a round would end after two minutes
// as well, started over by any button in a player's round.
static u8 GO_vSwitchGameMode(void) {
    u8 return_value = 0;

    if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE
        && (gSession.bEndLoop || gSession.nExitMode == EXITMODE_RESET)) {
        return_value = 1;
        gSession.bEndLoop = 0;
    } else if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE && HoleLoader_IsHoleQueued()) {
        return_value = 1;
    } else if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE && !gSession.bDemo
               && (gSession.uFlags & SESSION_DEMO_SETUP)) {
        if (Input_AnyPadPressed(0)) {
            DEMO_ResetE3DemoTiming();
        }
        if (DEMO_IsE3DemoTimedOut()) {
            return_value = 1;
        }
    } else if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE && gSession.bDemo) {
        if (Input_AnyPadPressed(0)) {
            return_value = 1;
        }
        if ((gSession.uFlags & SESSION_DEMO_SETUP) && DEMO_IsE3DemoTimedOut()) {
            return_value = 1;
        }
    } else if (gSession.nGameType == GAMESTATE_FE_RUN) {
        if (gSession.nExitMode == EXITMODE_RESET) {
            return_value = 1;
        }
        if (UI_IsClosed()) {
            return_value = 1;
        }
    } else if (gSession.nGameType == GAMESTATE_STARTUP
               && (gSession.bEndLoop || gSession.nExitMode == EXITMODE_RESET)) {
        ScreenClear_DarkenScreen(1);
        return_value = 1;
        gSession.bEndLoop = 0;
    }
    return return_value;
}

// Whether the golfer a view follows is drawn in it: in practice, unless the ball is being placed; in
// the other modes, not while the game is paused, nor in two of the speed golf modes while the golfer runs
// to the ball (the view is first person), nor, in the one played for points, once the hole is over for
// that player.
static u8 GO_drawCharacterInViewPortTest(int viewport) {
    int PlayerID = ViewController_GetActivePlayerNumber(viewport);

    if (GM_GetModeType() == GM_Practice_mode) {
        return (s8)GOLFERSTATE_GetCurrentState(PlayerID) != GS_PLACE_BALL;
    }
    if (gSession.nPaused) {
        return 0;
    }
    if ((GM_GetModeType() == GM_SpeedGolfPoints_mode || GM_GetModeType() == GM_SpeedGolf_mode)
        && ((gPlayers[PlayerID].nSGFlags & PLAYER_SG_RUNNING)
            || (gPlayers[PlayerID].nSGFlags & PLAYER_SG_HOLE_OVER))) {
        return 0;
    }
    return 1;
}

// A round's frame: everything that moves is updated, then each open view is drawn, then what covers
// the whole screen. Views 0 and 1 are the players' and show the course. Views 2 and 3 would show the
// golfers without it, but they are never drawn: GM_InitForHole turns them off before each hole, and
// nothing turns them back on.
static void GO_vRenderInGame(void) {
    int j;
    s32 viewport;
    int currentState;
    int playerNum;

    GO_RunFrameStartHooks();
    PsMgr_StartFrame();
    if (gSession.nSplitScreen && ViewController_IsActive(0) && ViewController_IsActive(1)
        && GM_GetCurrentHoleSplitScreenLowDetail()) {
        gSession.bLowDetail = 1;
    } else {
        gSession.bLowDetail = 0;
    }
    BFX_StartFrame();
    Character_UpdateAll(gSession.fFrameTime);
    Ter_AnimateObjects();
    DynObj_UpdateDynamicObjects();
    FstPart_UpdateAll(gSession.fFrameTime);
    Shadow_StartFrame();
    for (j = 0; j < VIEWCONTROLLER_NUM_VIEWS; j++) {
        viewport = gGOViewDrawOrder[j];
        if (!ViewController_IsActive(viewport)) continue;
        currentState = GOLFERSTATE_GetCurrentState(ViewController_GetActivePlayerNumber(viewport));
        GO_RunViewStartHooks();
        GO_vSetGenericViewStates(viewport);
        ViewController_Update(viewport);
        if (viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS) {
            PsMgr_Update(viewport);
            if (!gSession.nSplitScreen && !gSession.bLowDetail
                && viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS) {
                Grass_UpdateView();
            }
            Ter_DrawHoleView(viewport);
            if (currentState != GS_GREEN_MORPH) {
                GR_UpdateGreenGrid(viewport);
                GR_DrawGreenGrid(viewport);
            }
            if (currentState != GS_GREEN_MORPH) {
                BreakLine_Update(viewport);
            }
            DynObj_RenderDynamicObjects(viewport);
            if (currentState != GS_GREEN_MORPH) {
                DynObj_RenderBalls(viewport);
            }
            FstPart_DrawAll(ViewController_GetRenderContext(viewport));
            PsBallFx_Draw();
            GO_RunViewSuspendHooks();
            DF_DrawIfOn(ViewController_GetActivePlayerNumber(viewport));
            if (GM_GetModeType() == GM_SpeedGolfPoints_mode || GM_GetModeType() == GM_SpeedGolf_mode) {
                if ((u8)SpeedGolf_IsRunning(ViewController_GetActivePlayerNumber(viewport))) {
                    BallGlow_Update(ViewController_GetActivePlayerNumber(viewport));
                    BallGlow_Draw(ViewController_GetActivePlayerNumber(viewport));
                }
            }
        }
        // a view that does not draw its golfer hides the golfer until the characters and their shadows are
        // drawn
        if (!GO_drawCharacterInViewPortTest(viewport) || currentState == GS_GREEN_MORPH) {
            gPlayers[ViewController_GetActivePlayerNumber(viewport)].pCharacterAnim->uCharFlags |=
                CHARACTER_HIDDEN;
        }
        for (playerNum = 0; playerNum < gSession.nNumPlayers; playerNum++) {
            Character_ClipTest(gPlayers[playerNum].pCharacterAnim, playerNum);
        }
        SkeletalObject_ClipTestAll();
        if (viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS) {
            SW_vUIUpdateIK(ViewController_GetActivePlayerNumber(viewport));
        }
        GO_RunViewResumeHooks();
        Character_PreRenderAll();
        CharacterRender_DrawBoneLines(viewport);
        // The shadow of the golfer the view follows is drawn into the shadow texture here, and laid on the
        // ground once the characters are drawn, when it is in view, unless the golfer is hidden or not drawn
        // or the view's camera leaves the golfer out. Character_ClipTest puts every other golfer out of view.
        if (!gSession.bLowDetail && viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS) {
            for (playerNum = 0; playerNum < gSession.nNumPlayers; playerNum++) {
                Character_ClipTest(gPlayers[playerNum].pCharacterAnim, playerNum);
                if (Character_GetShadowClipResult(gPlayers[playerNum].pCharacterAnim) != CLIP_OUT_OF_VIEW
                    && playerNum != CameraController_GetClippedShadow()
                    && !(gPlayers[playerNum].pCharacterAnim->uCharFlags & CHARACTER_NOT_DRAWN)
                    && !(gPlayers[playerNum].pCharacterAnim->uCharFlags & CHARACTER_HIDDEN)) {
                    Shadow_DrawCharacterIntoTexture(gPlayers[playerNum].pCharacterAnim,
                                                    SHADOW_MESH_GOLFERS, 0);
                }
            }
        }
        if (viewport >= VIEWCONTROLLER_NUM_COURSE_VIEWS) {
            Character_RenderAll(SKIN_DRAW_LIGHT_SET_3);
        } else {
            Character_RenderAll(0);
        }
        if (!gSession.bLowDetail && viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS) {
            for (playerNum = 0; playerNum < gSession.nNumPlayers; playerNum++) {
                Character_ClipTest(gPlayers[playerNum].pCharacterAnim, playerNum);
                if (Character_GetShadowClipResult(gPlayers[playerNum].pCharacterAnim) != CLIP_OUT_OF_VIEW
                    && playerNum != CameraController_GetClippedShadow()
                    && !(gPlayers[playerNum].pCharacterAnim->uCharFlags & CHARACTER_NOT_DRAWN)
                    && !(gPlayers[playerNum].pCharacterAnim->uCharFlags & CHARACTER_HIDDEN)) {
                    Shadow_DrawOnGround(gPlayers[playerNum].pCharacterAnim, SHADOW_MESH_GOLFERS, 0);
                }
            }
            if (!gSession.nSplitScreen) {
                SkeletalObject_RenderShadowsAll();
            }
        }
        GO_RunViewSuspendHooks();
        PsMgr_Draw(viewport);
        GO_RunViewResumeHooks();
        if (viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS) {
            SW_vUIUpdateBlurBuffer(ViewController_GetActivePlayerNumber(viewport));
            SW_vUIRender3D(ViewController_GetActivePlayerNumber(viewport));
        }
        if (!GO_drawCharacterInViewPortTest(viewport) || currentState == GS_GREEN_MORPH) {
            gPlayers[ViewController_GetActivePlayerNumber(viewport)].pCharacterAnim->uCharFlags &=
                ~CHARACTER_HIDDEN;
        }
        if (!gSession.nSplitScreen && !gSession.bLowDetail && viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS) {
            Grass_Draw();
        }
        PostFx_DrawScreenDimming(viewport);
        if (viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS) {
            Ter_AddPostDrawTerrainToDisplayList();
        }
        if (viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS) {
            Ter_AddNearbyObjectsToDisplayList();
        }
        GO_RunViewSuspendHooks();
        if (viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS) {
            TARGET_RenderMarker(ViewController_GetActivePlayerNumber(viewport));
        }
        GO_RunViewResumeHooks();
        // The glows are updated and drawn when it is dry, and in the rain on the last hole of its spell. None
        // shows: nothing draws the sun's flare, and nothing adds to the other glows.
        if (viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS
            && (!Weather_IsRaining() || (Weather_IsRaining() && Weather_IsLastHoleOfSpell()))) {
            GLW_vUpdateGlows(viewport);
            GLW_vRenderGlows(viewport);
        }
        GO_RunViewSuspendHooks();
        if (viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS) {
            Weather_IsRaining();
        }
        GO_RunViewResumeHooks();
        if (viewport < VIEWCONTROLLER_NUM_COURSE_VIEWS) {
            SW_vUIRender2D(ViewController_GetActivePlayerNumber(viewport));
        }
        GO_RunViewEndHooks();
    }
    RC_vSetCurrentRenderCtx(gpGORenderCtx);
    GO_ApplyCurrentRenderCtx();
    RC_ApplyCurrentViewport();
    PostFx_SetUpViewsForBlurring();
    if (gSession.nSplitScreen && ViewController_IsActive(0) && ViewController_IsActive(1)) {
        PostFx_DrawSplitScreenLine();
    }
    UI_DrawInterface(1);
    FO_vAddAllToDisplayList();
    GameEffects_UpdateGameEffects(ViewController_GetActivePlayerNumber(0));
    GameEffects_RenderGameBreakerEffects();
    PostFx_RestoreViewsForBlurring();
    UI_ExitFade();
    PostFx_DrawPostFx();
    UI_UpdateInterface(1);
    UI_EATraxDraw();
    GO_RunFrameEndHooks();
}

// The start-up screens' frame.
static void GO_vRenderStartup(void) {
    if (ViewController_IsActive(0)) {
        GO_vSetGenericViewStates(0);
        UI_DrawInterface(1);
    }
    FO_vAddAllToDisplayList();
    UI_UpdateInterface(1);
    UI_ExitFade();
    PostFx_DrawPostFx();
}

// The front end's frame. The menu golfer ends up over the interface. On the screens that show the golfers in
// turn, the golfer is first drawn before the interface, copied into a texture and cleared off the screen
// again, and the copy is laid over the interface; on the others the golfer is drawn straight over it.
static void GO_vRenderFE(void) {
    u8 bRenderGolfer;

    GO_RunFrameStartHooks();
    GO_RunViewStartHooks();
    PsMgr_StartFrame();
    FE_StreamUpdateState();
    if (ViewController_IsActive(0)) {
        GO_vSetGenericViewStates(0);
        bRenderGolfer = FE_IsGolferRenderAllowed();
        if (bRenderGolfer) {
            FE_vUpdateGolferAll();
            FE_SetupCamera();
            FE_vRenderGolferAllPhase1();
        }
        if (gbGOFEFrameDrawn) {
            UI_DrawInterface(1);
        }
        if (bRenderGolfer) {
            FE_vRenderGolferAllPhase2();
        }
    }
    FO_vAddAllToDisplayList();
    UI_EATraxDraw();
    UI_ExitFade();
    UI_UpdateInterface(1);
    PostFx_DrawPostFx();
    FE_movieFade();
    GO_RunViewEndHooks();
    GO_RunFrameEndHooks();
    Gba_UpdateLinkState();
}

// The main loop, until GO_vSwitchGameMode says to stop. It would also stop if the game were being left,
// but no code sets GAMESTATE_QUIT.
// A frame's time starts as how far the game's counter moved since the last frame, at most four frames (a
// negative reading counts as four). GameEffects_AdjustTimeRate rounds that to whole frames (past
// three and a half, to one) and speeds it up or slows it down, and a camera that freezes time makes it 0.
// The counter stands still while the game is paused, and only runs in a round: in the front end and the
// start-up screens the time is 0.
void GO_vRunMainLoop(void) {
    u64 uLast = TI_sReadCounter(TI_COUNTER_GAME);
    u64 uNow;

    TI_sReadCounter(TI_COUNTER_REALTIME);
    while (!GO_vSwitchGameMode()) {
        DiscCheck_StartPendingChange();
        DiscError_WaitForDrive();
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            Character_ResetTimeScalesOnCombo();
        }
        GO_vSwapAllBuffers();
        Displ_FrameStart();
        uNow = TI_sReadCounter(TI_COUNTER_GAME);
        gSession.fFrameTime = TI_fConvertTimeDifToSeconds(uNow, uLast);
        if (gSession.fFrameTime > 4.0f * FRAME_TIME || gSession.fFrameTime < 0.0f) {
            gSession.fFrameTime = 4.0f * FRAME_TIME;
        }
        TI_sReadCounter(TI_COUNTER_REALTIME);
        Input_vUpdate();
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            GM_CheckControllerPulled();
        }
        UI_SendPendingMessages();
        gSession.fFrameTime = GameEffects_AdjustTimeRate(gSession.fFrameTime);
        if (gSession.nGameType != GAMESTATE_STARTUP && GolfCamera_IsFreezeTimeActive()) {
            gSession.fFrameTime = 0.0f;
        }
        if (gSession.nGameType != GAMESTATE_STARTUP) {
            gSession.nFrameCount16ths += (u32)(16.0f * (FRAME_RATE * gSession.fFrameTime));  // in 1/16 frames
            uLast = uNow;
            gSession.nFrameCount = (u32)gSession.nFrameCount16ths >> 4;
            gSession.fSecondTimer += gSession.fFrameTime;
            if (gSession.fSecondTimer >= 1.0f) {
                EVENT_Trigger(EVENT_NO_PLAYER, kEventID_Idle, NULL, -1);
                gSession.fSecondTimer = 0.0f;
            }
        }
        LLObj_StartFrame_Empty();
        Gaud_Cycle();
        if (gSession.nGameType != GAMESTATE_STARTUP) {
            CharacterSkin_Update();
        }
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            CharacterTex_TextureLoader();
        }
        if (gSession.nGameType == GAMESTATE_STARTUP) {
            Startup_Update_Empty();
        } else {
            STATEMAIN_Update();
        }
        if (gSession.nGameType != GAMESTATE_STARTUP) {
            GM_Update();
        }
        AnimStream_Update();
        RC_vSetCurrentRenderCtx(gpGORenderCtx);
        SD_Update();
        GO_vSetGenericFrameStates();
        GO_ApplyCurrentRenderCtx();
        RC_ApplyCurrentViewport();
        if (gSession.nGameType != GAMESTATE_FE_RUN) {
            gbGOFEFrameDrawn = 0;
        }
        switch (gSession.nGameType) {
        case GAMESTATE_FE_RUN:
            GO_vRenderFE();
            EASBio_UpdateFE();
            gbGOFEFrameDrawn = 1;
            break;
        case GAMESTATE_IG_PLAY_HOLE:
            GO_vRenderInGame();
            SitDev_ThrowBallHitDelayedEvent();
            SitDev_ProcessEventQueue();
            break;
        case GAMESTATE_STARTUP:
            GO_vRenderStartup();
            break;
        }
        DL_vWaitForEndOfDrawing();
        Displ_FrameEnd();
        if (gSession.nGameType != GAMESTATE_STARTUP) {
            if (gSession.nGameType != GAMESTATE_FE_RUN) {
                Character_UpdateClothesIG();
            } else {
                Character_UpdateClothesFE();
                FE_vFreeUnusedCharacters();
                FE_LogoDesign_UploadCustomLogo();
            }
        }
        UI_FreeMarkedEntryPictures();
        Pict_AfterDestroy_Empty();
        Displ_EndFrameEmpty();
        Gaud_Monitor();
        if (!gSession.nSplitScreen && gSession.nGameType != GAMESTATE_STARTUP) {
            GO_UpdateSunFlareAfterFrame();
        }
        LLObj_EndFrame_Empty();
        if (gSession.nGameType == GAMESTATE_QUIT) {
            if (gSession.uFlags & SESSION_QUIT_WAIT) {
                Gaud_ExitFE();
                DynTex_WaitEndOfTextureLoad();
            }
            return;
        }
    }
}

// Draws one frame of the current game type, for the loop that waits while the disc is changed. The menus
// do not wait there, so the front end's frame is never drawn from here.
void GO_DrawGameTypeFrame(void) {
    if (gSession.nGameType == GAMESTATE_STARTUP) {
        GO_vRenderStartup();
        return;
    }
    if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
        GO_vRenderInGame();
        return;
    }
    GO_vRenderFE();
}

// Sets the depth the interface's polygons and arcs are drawn at, when there is an interface.
static void GO_SetUIDrawDepth(f32 fDepth) {
    if (gpFrontEnd != NULL) {
        gpFrontEnd->fDrawDepth = fDepth;
    }
}

static u8 HoleLoader_IsHoleQueued(void) {
    return gpHoleLoader->bHoleQueued;
}

static void GO_SwapAllBuffers_Empty(int nField) {
}

static void GO_InitModules_Empty(void) {
}

static void GO_CloseModules_Empty(void) {
}

static void GO_ClearCurrentRenderCtxScreen(u32 uFlags) {
    RC_ClearRenderCtxScreen(*gppCurrentRenderCtx, uFlags);
}

static void GO_ApplyCurrentRenderCtx(void) {
    RC_ApplyRenderCtxToRenderState(*gppCurrentRenderCtx);
}

static void GO_InitGameType_Empty(int bFrontEnd) {
}

static void GO_CloseGameType_Empty(int bFrontEnd) {
}

// Makes the screen copy, the buffer the screen is copied into to be used as a texture. A size of 0
// leaves it without a buffer.
static void GO_CreateScreenCopy(s32 nWidth, s32 nHeight, s32 nUnreadBytesPerPixel, s32 nPixelFormat) {
    gpScreenCopy->nWidth = nWidth;
    gpScreenCopy->nHeight = nHeight;
    gpScreenCopy->nUnreadBytesPerPixel = nUnreadBytesPerPixel;
    if (nWidth == 0 && nHeight == 0) {
        gpScreenCopy->nSize = 0;
        gpScreenCopy->pPixels = NULL;
        return;
    }
    RenderSurface_Create(RENDERSURFACE_TYPE_BUFFER, gpScreenCopy->nWidth, gpScreenCopy->nHeight, nPixelFormat,
                         8, RENDERSURFACE_OFFSCREEN);
    gpScreenCopy->nSize = RenderSurface_GetSize(RENDERSURFACE_OFFSCREEN);
    gpScreenCopy->pPixels = gRenderSurfaces[RENDERSURFACE_OFFSCREEN].pBuffer;
}

static void GO_DestroyScreenCopy(void) {
    if (gpScreenCopy->nWidth != 0 && gpScreenCopy->nHeight != 0) {
        RenderSurface_Destroy(RENDERSURFACE_OFFSCREEN);
    }
}

static void GO_SendCloseIGMessage(void) {
    GameMsg_Send(GAMEMSG_CLOSE_IN_GAME);
}

// Each shader type (a row of gSDShaderObjectInterfaces) can have a hook for six points of a frame:
// the frame's start and end, the start and end of each view, and between those the places where the
// drawing of the view breaks off for a pass of another kind (suspend) and goes on after it
// (resume). No type has a suspend or resume hook.
static void GO_RunFrameEndHooks(void) {
    s32 nType;

    GO_RunFrameEndHooks_Empty();
    for (nType = 0; nType < SD_NUM_TYPES; nType++) {
        GO_RunFrameEndHook(nType);
    }
}

static void GO_RunFrameEndHook(s32 nType) {
    if (gSDShaderObjectInterfaces[nType].pfnEndFrame != NULL) {
        gSDShaderObjectInterfaces[nType].pfnEndFrame();
    }
}

static void GO_RunViewEndHooks(void) {
    s32 nType;

    GO_RunViewEndHooks_Empty();
    for (nType = 0; nType < SD_NUM_TYPES; nType++) {
        GO_RunViewEndHook(nType);
    }
}

static void GO_RunViewEndHook(s32 nType) {
    if (gSDShaderObjectInterfaces[nType].pfnEndView != NULL) {
        gSDShaderObjectInterfaces[nType].pfnEndView();
    }
}

void GO_RunViewResumeHooks(void) {
    s32 nType;

    GO_RunViewResumeHooks_Empty();
    for (nType = 0; nType < SD_NUM_TYPES; nType++) {
        GO_RunViewResumeHook(nType);
    }
}

static void GO_RunViewResumeHook(s32 nType) {
    if (gSDShaderObjectInterfaces[nType].pfnResumeView != NULL) {
        gSDShaderObjectInterfaces[nType].pfnResumeView();
    }
}

void GO_RunViewSuspendHooks(void) {
    s32 nType;

    GO_RunViewSuspendHooks_Empty();
    for (nType = 0; nType < SD_NUM_TYPES; nType++) {
        GO_RunViewSuspendHook(nType);
    }
}

static void GO_RunViewSuspendHook(s32 nType) {
    if (gSDShaderObjectInterfaces[nType].pfnSuspendView != NULL) {
        gSDShaderObjectInterfaces[nType].pfnSuspendView();
    }
}

static void GO_RunViewStartHooks(void) {
    s32 nType;

    GO_RunViewStartHooks_Empty();
    for (nType = 0; nType < SD_NUM_TYPES; nType++) {
        GO_RunViewStartHook(nType);
    }
}

static void GO_RunViewStartHook(s32 nType) {
    if (gSDShaderObjectInterfaces[nType].pfnBeginView != NULL) {
        gSDShaderObjectInterfaces[nType].pfnBeginView();
    }
}

static void GO_RunFrameStartHooks(void) {
    s32 nType;

    GO_RunFrameStartHooks_Empty();
    for (nType = 0; nType < SD_NUM_TYPES; nType++) {
        GO_RunFrameStartHook(nType);
    }
}

static void GO_RunFrameStartHook(s32 nType) {
    if (gSDShaderObjectInterfaces[nType].pfnBeginFrame != NULL) {
        gSDShaderObjectInterfaces[nType].pfnBeginFrame();
    }
}

static void GO_RunFrameEndHooks_Empty(void) {
}

static void GO_RunViewEndHooks_Empty(void) {
}

static void GO_RunViewResumeHooks_Empty(void) {
}

static void GO_RunViewSuspendHooks_Empty(void) {
}

static void GO_RunViewStartHooks_Empty(void) {
}

static void GO_RunFrameStartHooks_Empty(void) {
}

// Whether this is the last hole of a spell of weather. With WEATHER_OPTION_CHANGING the weather changes
// during a round: each spell lasts nSpellLength holes, and nSpellHole counts them.
static u8 Weather_IsLastHoleOfSpell(void) {
    int bLast = 0;

    if (gSession.options.nWeather == WEATHER_OPTION_CHANGING &&
        gpWeatherMgr->nSpellHole == gpWeatherMgr->nSpellLength) {
        bLast = 1;
    }
    return bLast;
}

// The sun flare's step after a frame is on screen, in a single view: it does nothing on the GameCube.
static void GO_UpdateSunFlareAfterFrame(void) {
    SF_vDownloadZBufferData();
}

// Seconds from the second time-base reading to the first (40.5 million ticks a second). Only 32 bits of
// the difference are used, so one of more than 53 seconds comes out wrong.
f32 TI_fConvertTimeDifToSeconds(u64 sTimeValue1_p, u64 sTimeValue2_p) {
    return (1.0f / 40500000.0f) * (s32)(sTimeValue1_p - sTimeValue2_p);
}
