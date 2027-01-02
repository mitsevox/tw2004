// GoComicCam.c: the comic-book camera, a special swing camera that shows the swing in panels on
// screen, one after another (gpComicCam): three side by side, or a 3x3 grid filled in a random
// order. The golf cameras start it and run it (GolfCamera_Init3ScreenCamera).

#include "golfer.h"
#include "comiccam.h"
#include "core/gameaudio.h"

sComicCamMgr* gpComicCam;  // the comic camera's state (ComicCam_InitComicCam)

static void ComicCam_ModeSpecificUpdate(sComicCamFrame* curFrame, VM_SViewport* pViewport, int ePlayerID,
                                        f32 fTimeStep);
static u8   ComicCam_IsFrameOver(sComicCamFrame* curFrame, int ePlayerID);
static void ComicCam_PerformTransition(sComicCamFrame* curFrame, CameraController_t* pCameraController,
                                       f32 fTimeStep);
static void ComicCam_PerformFadeOuts(sComicCamFrame* curFrame, VM_SViewport* pViewport, f32 fTimeStep);
static void ComicCam_SetViewportToSize(VM_SViewport* pViewport, f32 fTop, f32 fLeft, f32 fWidth,
                                       f32 fHeight);
static void ComicCam_Init3ScreenMode(void);
static void ComicCam_Init9ScreenRapidMode(void);
static u8   ComicCam_IsComicCamOver(VM_SViewport* viewport_p, int ePlayerID);
static void ComicCam_CheckForCameraSwitch(CameraController_t* pCameraController, int ePlayerID);

// Allocates the comic camera's state when a round's systems start (GO_vInitIG).
void ComicCam_InitComicCam(void) {
    gpComicCam = Circular_MemAllocFunc(sizeof(sComicCamMgr), MEMTYPE_LOW, 0, "GoComicCam.c", 91);
}

// Frees the comic camera's state when the round's systems shut down (gomainloop.c).
void ComicCam_CloseComicCam(void) {
    Circular_MemFreeFunc(gpComicCam);
}

// Starts the comic camera for ePlayerID's view: no panel is fading, the panels are laid out for eMode,
// and the view cuts to a random shot for the first one unless it would hide the golfer.
void ComicCam_StartComicCam(eComicCamModes eMode, CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    f32* pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    int i;
    int eStartCamera;
    CameraChainLink* pLink;

    for (i = 0; i < COMICCAM_MAX_PANELS; i++) {
        gpComicCam->aFadeTimesLeft[i] = gpComicCam->aFadeTimes[i] = -1.0f;
    }
    switch (eMode) {
    case COMICCAM_3SCREEN:
        ComicCam_Init3ScreenMode();
        eStartCamera = CAMSTATE_COMIC_3SCREEN;
        break;
    case COMICCAM_9SCREEN_RAPID:
        ComicCam_Init9ScreenRapidMode();
        eStartCamera = CAMSTATE_COMIC_9SCREEN;
        break;
    }
    gpComicCam->bScreenFrozen = 0;
    gpComicCam->nBackdropFrames = 0;
    gpComicCam->nMode = eMode;
    gpComicCam->bDone = 0;
    gpComicCam->nPlayer = ePlayerID;
    pLink = DynamicCam_ChooseScript(ePlayerID, eStartCamera, pCameraController->script.pShot);
    if (pLink != NULL &&
        !CameraScript_WillGolferBeOccludedInThisView(ePlayerID, pLink, &pCameraController->script)) {
        CameraScript_InterpToNewScript(&pCameraController->script, pLink, ePlayerID, pCameraOrigin,
                                       pCameraLookPoint, CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
    }
}

// Runs a frame of the comic camera for ePlayerID's view; returns 1 when the camera is finished. The
// view draws into the current panel only, and the frame buffer is not cleared while the camera is on
// (CameraController_bDontClearFrameBuffer), so the other panels keep their last pictures. The whole
// screen behind the panels is darkened on the first frames, on every paused frame and on the first
// frames after a pause; during a pause the view has the whole screen. When a panel's turn is
// over the screen freezes for three frames, and then the next panel takes over.
u8 ComicCam_UpdateComicCam(CameraController_t* pCameraController, int ePlayerID, f32 fTimeStep) {
    f32 blackColor[4] = { 0.0f, 0.0f, 0.0f, 0.5f };
    VM_SViewport* viewport_p;
    sComicCamFrame* curFrame = &gpComicCam->aPanels[gpComicCam->nPanel];

    viewport_p = RC_spGetRenderCtxViewport(
        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0]));
    if (gSession.nPaused != 0) {
        gpComicCam->nBackdropFrames = -2;
    }
    if (gpComicCam->nBackdropFrames < 2) {
        ComicCam_SetViewportToSize(viewport_p, 0.0f, 0.0f, 1.0f, 1.0f);
        PostFx_AddTintToFullScreenNow(blackColor);
        if (gSession.nPaused == 0) {
            ComicCam_SetViewportToSize(viewport_p, curFrame->fTop, curFrame->fLeft, curFrame->fWidth,
                                       curFrame->fHeight);
        }
        gpComicCam->nBackdropFrames = gpComicCam->nBackdropFrames + 1;
    }
    if (gpComicCam->bScreenFrozen && gSession.nPaused == 0) {
        gpComicCam->nFrozenFrames++;
        ComicCam_PerformFadeOuts(curFrame, viewport_p, fTimeStep);
        if (gpComicCam->nFrozenFrames > 2) {
            gpComicCam->bScreenFrozen = 0;
            ComicCam_SetViewportToSize(viewport_p, curFrame->fTop, curFrame->fLeft, curFrame->fWidth,
                                       curFrame->fHeight);
            ComicCam_CheckForCameraSwitch(pCameraController, ePlayerID);
        }
    } else if (gpComicCam->bScreenFrozen && gSession.nPaused != 0) {
        gpComicCam->nFrozenFrames = -2;
    }
    if (!gpComicCam->bScreenFrozen) {
        ComicCam_ModeSpecificUpdate(curFrame, viewport_p, ePlayerID, fTimeStep);
        ComicCam_PerformTransition(curFrame, pCameraController, fTimeStep);
        ComicCam_PerformFadeOuts(curFrame, viewport_p, fTimeStep);
        gpComicCam->fTime = gpComicCam->fTime + fTimeStep;
        if (ComicCam_IsFrameOver(curFrame, ePlayerID)) {
            gpComicCam->aFadeTimes[gpComicCam->nPanel] = curFrame->fFadeTime;
            gpComicCam->aFadeTimesLeft[gpComicCam->nPanel] = curFrame->fFadeTime;
            if (curFrame->nNext >= 0) {
                gpComicCam->bScreenFrozen = 1;
                gpComicCam->nPanel = curFrame->nNext;
                gpComicCam->fTime = 0.0f;
                gpComicCam->nFrozenFrames = 0;
                gpComicCam->nPanelChanges = gpComicCam->nPanelChanges + 1;
            } else {
                gpComicCam->bDone = 1;
            }
        }
        if (ComicCam_IsComicCamOver(viewport_p, ePlayerID)) {
            return 1;
        }
    }
    return 0;
}

// The grid's ending: from the start of its last panel, grows the view a little each frame until it
// fills the screen. It grows the shorter side (both when square), from the center when centered, else
// away from the nearer screen edge. ePlayerID is not used.
static void ComicCam_ModeSpecificUpdate(sComicCamFrame* curFrame, VM_SViewport* pViewport, int ePlayerID,
                                        f32 fTimeStep) {
    f32 fLeft;
    f32 fTop;
    f32 fHeight;
    f32 fWidth;
    f32 fTimeMultiplier;
    f32 fRight;
    f32 fBottom;
    u8 bMakeWider;
    u8 bMakeTaller;

    fTimeMultiplier = FRAME_RATE * fTimeStep;
    switch (gpComicCam->nMode) {
    case COMICCAM_3SCREEN:
        break;
    case COMICCAM_9SCREEN_RAPID:
        if ((curFrame->nNext == COMICCAM_LAST_PANEL ||
             (gpComicCam->nPanelChanges >= gpComicCam->nPanelsToShow - 1 && 0.0f == gpComicCam->fTime)) &&
            fTimeStep > 0.0f) {
            curFrame->nNext = COMICCAM_LAST_PANEL;
            fLeft = pViewport->fLeft;
            fWidth = pViewport->fWidth;
            fHeight = pViewport->fHeight;
            fTop = pViewport->fTop;
            fRight = 1.0f - (fLeft + fWidth);
            fBottom = 1.0f - (fTop + fHeight);
            if (fabsf(fWidth - fHeight) < 0.001f) {
                bMakeTaller = 1;
                bMakeWider = 1;
            } else if (fWidth < fHeight) {
                bMakeWider = 1;
                bMakeTaller = 0;
            } else {
                bMakeWider = 0;
                bMakeTaller = 1;
            }
            if (bMakeWider) {
                if (fabsf(fLeft - fRight) < 0.001f) {
                    fWidth += 0.1f * fTimeMultiplier;
                    fLeft -= 0.05f * fTimeMultiplier;
                } else if (fLeft < fRight) {
                    fWidth += 0.05f * fTimeMultiplier;
                } else {
                    fWidth += 0.05f * fTimeMultiplier;
                    fLeft -= 0.05f * fTimeMultiplier;
                }
            }
            if (bMakeTaller) {
                if (fabsf(fTop - fBottom) < 0.001f) {
                    fHeight += 0.1f * fTimeMultiplier;
                    fTop -= 0.05f * fTimeMultiplier;
                } else if (fTop < fBottom) {
                    fHeight += 0.05f * fTimeMultiplier;
                } else {
                    fTop -= 0.05f * fTimeMultiplier;
                    fHeight += 0.05f * fTimeMultiplier;
                }
            }
            fLeft = fLeft < 0.0f ? 0.0f : (fLeft > 1.0f ? 1.0f : fLeft);
            fTop = fTop < 0.0f ? 0.0f : (fTop > 1.0f ? 1.0f : fTop);
            fHeight = fHeight < 0.0f ? 0.0f : (fHeight > 1.0f - fTop ? 1.0f - fTop : fHeight);
            fWidth = fWidth < 0.0f ? 0.0f : (fWidth > 1.0f - fLeft ? 1.0f - fLeft : fWidth);
            ComicCam_SetViewportToSize(pViewport, fTop, fLeft, fWidth, fHeight);
        }
        break;
    }
}

// Is the panel's turn over (sComicCamFrame.nEndEvent)?
static u8 ComicCam_IsFrameOver(sComicCamFrame* curFrame, int ePlayerID) {
    switch (curFrame->nEndEvent) {
    case COMICCAM_EVENT_SWING_TOP:
        if (Character_GetTagTime(gPlayers[ePlayerID].pCharacterAnim, SKATAG_SWING_TOP) <
            gPlayers[ePlayerID].pCharacterAnim->anim.fTime) {
            return 1;
        }
        return 0;
    case COMICCAM_EVENT_BALL_HIT:
        if (Character_GetTagTime(gPlayers[ePlayerID].pCharacterAnim, SKATAG_BALL_HIT) <
            gPlayers[ePlayerID].pCharacterAnim->anim.fTime) {
            return 1;
        }
        return 0;
    case COMICCAM_EVENT_TIME_UP:
        return gpComicCam->fTime >= curFrame->fEndTime;
    default:
        return 0;
    }
}

// Empty: ComicCam_UpdateComicCam calls it for the current panel each frame the screen is not frozen.
static void ComicCam_PerformTransition(sComicCamFrame* curFrame, CameraController_t* pCameraController,
                                       f32 fTimeStep) {
}

// Darkens the panels whose turn is over, for their fFadeTime: a black tint over the picture each frame,
// from clear at first to half opaque. A fade does not run out while the screen is frozen. Then gives
// the view its rectangle back. curFrame is not used.
static void ComicCam_PerformFadeOuts(sComicCamFrame* curFrame, VM_SViewport* pViewport, f32 fTimeStep) {
    f32 blackColor[4] = { 0.0f, 0.0f, 0.0f, 0.5f };
    f32 fTop;
    f32 fLeft;
    f32 fHeight;
    f32 fWidth;
    int i;

    fLeft = pViewport->fLeft;
    fTop = pViewport->fTop;
    fHeight = pViewport->fHeight;
    fWidth = pViewport->fWidth;
    for (i = 0; i < COMICCAM_MAX_PANELS; i++) {
        if (gpComicCam->aFadeTimesLeft[i] > 0.0f) {
            ComicCam_SetViewportToSize(pViewport, gpComicCam->aPanels[i].fTop, gpComicCam->aPanels[i].fLeft,
                                       gpComicCam->aPanels[i].fWidth, gpComicCam->aPanels[i].fHeight);
            blackColor[3] = 0.5f * (1.0f - gpComicCam->aFadeTimesLeft[i] / gpComicCam->aFadeTimes[i]);
            blackColor[3] = blackColor[3] < 0.0f ? 0.0f : (blackColor[3] > 0.5f ? 0.5f : blackColor[3]);
            gpComicCam->aFadeTimesLeft[i] = gpComicCam->aFadeTimesLeft[i] - fTimeStep;
            PostFx_AddTintToFullScreenNow(blackColor);
            if (gpComicCam->bScreenFrozen && gpComicCam->aFadeTimesLeft[i] <= 0.0f) {
                gpComicCam->aFadeTimesLeft[i] += fTimeStep;
            }
        }
    }
    ComicCam_SetViewportToSize(pViewport, fTop, fLeft, fWidth, fHeight);
}

// Gives the view the rectangle (fractions of the screen) and brings the current render context and the
// render state up to date with it.
static void ComicCam_SetViewportToSize(VM_SViewport* pViewport, f32 fTop, f32 fLeft, f32 fWidth,
                                       f32 fHeight) {
    VM_vSetViewportRect(pViewport, fLeft, fTop, fWidth, fHeight);
    RC_UpdateCurrentScreenMatrices();
    RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_SetCameraMatrices();
    RenderState_Flush();
}

// Lays out three tall panels side by side: the first is shown until the top of the backswing, the
// second until the ball is hit, the third for a second. None of them darkens. Plays the first one's sound.
static void ComicCam_Init3ScreenMode(void) {
    gpComicCam->aPanels[0].fTop = 0.15f;
    gpComicCam->aPanels[0].fLeft = 0.03f;
    gpComicCam->aPanels[0].fWidth = 0.28f;
    gpComicCam->aPanels[0].fHeight = 0.7f;
    gpComicCam->aPanels[0].nEndEvent = COMICCAM_EVENT_SWING_TOP;
    gpComicCam->aPanels[0].fUnread = 0.5f;
    gpComicCam->aPanels[0].nUnread = 0;
    gpComicCam->aPanels[0].nNext = 1;
    gpComicCam->aPanels[0].fFadeTime = -1.0f;
    gpComicCam->aPanels[1].fTop = 0.15f;
    gpComicCam->aPanels[1].fLeft = 0.36f;
    gpComicCam->aPanels[1].fWidth = 0.28f;
    gpComicCam->aPanels[1].fHeight = 0.7f;
    gpComicCam->aPanels[1].fUnread = 0.1f;
    gpComicCam->aPanels[1].nEndEvent = COMICCAM_EVENT_BALL_HIT;
    gpComicCam->aPanels[1].nUnread = 0;
    gpComicCam->aPanels[1].nNext = 2;
    gpComicCam->aPanels[1].fFadeTime = -1.0f;
    gpComicCam->aPanels[2].fTop = 0.15f;
    gpComicCam->aPanels[2].fLeft = 0.69f;
    gpComicCam->aPanels[2].fWidth = 0.28f;
    gpComicCam->aPanels[2].fHeight = 0.7f;
    gpComicCam->aPanels[2].nEndEvent = COMICCAM_EVENT_TIME_UP;
    gpComicCam->aPanels[2].fEndTime = 1.0f;
    gpComicCam->aPanels[2].fUnread = 0.2f;
    gpComicCam->aPanels[2].nUnread = 0;
    gpComicCam->aPanels[2].nNext = COMICCAM_LAST_PANEL;
    gpComicCam->aPanels[2].fFadeTime = -1.0f;
    gpComicCam->nPanel = 0;
    gpComicCam->fTime = 0.0f;
    gpComicCam->nPanelChanges = 0;
    gpComicCam->nPanelsToShow = 3;
    Gaud_UpdtSpecialShot(0, 0);
}

// Lays out a 3x3 grid of small panels, shown in one of four orders picked at random. Each is shown for
// three frames of game time and then darkens for two seconds, but the last one stays clear: once its
// time is up its fade restarts every frame. Half the time the grid is run through twice. Plays the
// first one's sound.
static void ComicCam_Init9ScreenRapidMode(void) {
    // for each square of the grid, left to right and top to bottom, its place in the order shown
    s32 frameOrders[4][COMICCAM_NUM_GRID_PANELS] = {
        { 3, 2, 6, 0, 8, 7, 4, 1, 5 },
        { 7, 3, 1, 0, 8, 2, 6, 5, 4 },
        { 1, 0, 4, 6, 8, 5, 3, 2, 7 },
        { 0, 1, 2, 7, 8, 3, 6, 5, 4 },
    };
    int whichFrameOrder = Misc_RandFunc(RANDOM_PRESENTATION) & 3;

    gpComicCam->aPanels[frameOrders[whichFrameOrder][0]].fTop = 0.03f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][0]].fLeft = 0.03f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][0]].fWidth = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][0]].fHeight = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][0]].nEndEvent = COMICCAM_EVENT_TIME_UP;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][0]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][0]].nUnread = 1;
    gpComicCam->aPanels[0].nNext = 1;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][0]].fFadeTime = 2.0f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][1]].fTop = 0.03f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][1]].fLeft = 0.36f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][1]].fWidth = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][1]].fHeight = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][1]].nEndEvent = COMICCAM_EVENT_TIME_UP;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][1]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][1]].nUnread = 1;
    gpComicCam->aPanels[1].nNext = 2;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][1]].fFadeTime = 2.0f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][2]].fTop = 0.03f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][2]].fLeft = 0.69f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][2]].fWidth = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][2]].fHeight = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][2]].nEndEvent = COMICCAM_EVENT_TIME_UP;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][2]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][2]].nUnread = 1;
    gpComicCam->aPanels[2].nNext = 3;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][2]].fFadeTime = 2.0f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][3]].fTop = 0.36f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][3]].fLeft = 0.03f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][3]].fWidth = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][3]].fHeight = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][3]].nEndEvent = COMICCAM_EVENT_TIME_UP;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][3]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][3]].nUnread = 1;
    gpComicCam->aPanels[3].nNext = 4;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][3]].fFadeTime = 2.0f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][4]].fTop = 0.36f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][4]].fLeft = 0.36f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][4]].fWidth = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][4]].fHeight = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][4]].nEndEvent = COMICCAM_EVENT_TIME_UP;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][4]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][4]].nUnread = 1;
    gpComicCam->aPanels[4].nNext = 5;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][4]].fFadeTime = 2.0f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][5]].fTop = 0.36f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][5]].fLeft = 0.69f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][5]].fWidth = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][5]].fHeight = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][5]].nEndEvent = COMICCAM_EVENT_TIME_UP;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][5]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][5]].nUnread = 1;
    gpComicCam->aPanels[5].nNext = 6;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][5]].fFadeTime = 2.0f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][6]].fTop = 0.69f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][6]].fLeft = 0.03f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][6]].fWidth = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][6]].fHeight = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][6]].nEndEvent = COMICCAM_EVENT_TIME_UP;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][6]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][6]].nUnread = 1;
    gpComicCam->aPanels[6].nNext = 7;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][6]].fFadeTime = 2.0f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][7]].fTop = 0.69f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][7]].fLeft = 0.36f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][7]].fWidth = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][7]].fHeight = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][7]].nEndEvent = COMICCAM_EVENT_TIME_UP;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][7]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][7]].nUnread = 1;
    gpComicCam->aPanels[7].nNext = 8;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][7]].fFadeTime = 2.0f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][8]].fTop = 0.69f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][8]].fLeft = 0.69f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][8]].fWidth = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][8]].fHeight = 0.28f;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][8]].nEndEvent = COMICCAM_EVENT_TIME_UP;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][8]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][8]].nUnread = 1;
    gpComicCam->aPanels[8].nNext = 0;
    gpComicCam->aPanels[frameOrders[whichFrameOrder][8]].fFadeTime = 2.0f;
    gpComicCam->nPanel = 0;
    gpComicCam->fTime = 0.0f;
    gpComicCam->nPanelChanges = 0;
    if (!(Misc_RandFunc(RANDOM_PRESENTATION) & 1)) {
        gpComicCam->nPanelsToShow = 2 * COMICCAM_NUM_GRID_PANELS;
    } else {
        gpComicCam->nPanelsToShow = COMICCAM_NUM_GRID_PANELS;
    }
    Gaud_UpdtSpecialShot(0, (int)(gpComicCam->aPanels[0].fLeft * 3.0f));
}

// Is the comic camera finished? The three panels are once the last one's turn is over; the grid is once
// the ball was hit half a second ago and its last panel has grown to the whole screen.
static u8 ComicCam_IsComicCamOver(VM_SViewport* viewport_p, int ePlayerID) {
    switch (gpComicCam->nMode) {
    case COMICCAM_3SCREEN:
        return gpComicCam->bDone != 0;
    case COMICCAM_9SCREEN_RAPID:
        if (0.5f + Character_GetTagTime(gPlayers[ePlayerID].pCharacterAnim, SKATAG_BALL_HIT) <
            gPlayers[ePlayerID].pCharacterAnim->anim.fTime) {
            if (0.0f == viewport_p->fLeft && 0.0f == viewport_p->fTop && 1.0f == viewport_p->fWidth
                && 1.0f == viewport_p->fHeight) {
                return 1;
            }
            return 0;
        }
        return 0;
    default:
        return 0;
    }
}

// Is the screen frozen between two panels? The game's clock stands still while it is
// (GolfCamera_bIs3ScreenFreezeOn).
u8 ComicCam_IsScreenFrozen(void) {
    return gpComicCam->bScreenFrozen;
}

// Cuts to a random shot for the panel that takes over, unless it would hide the golfer, and plays the
// panel's sound (by its column; 3 for the grid's last panel). Each of the three panels has its own
// shot state; the grid changes shot only when a new run through it starts, to the state after the
// current shot's.
static void ComicCam_CheckForCameraSwitch(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    f32* pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    int nPanel = gpComicCam->nPanel;
    sComicCamFrame* curFrame = &gpComicCam->aPanels[nPanel];
    u8 frameID = (int)(curFrame->fLeft * 3.0f);
    CameraChainLink* pLink;
    int nextCamType;

    switch (gpComicCam->nMode) {
    case COMICCAM_3SCREEN:
        pLink = DynamicCam_ChooseScript(ePlayerID, nPanel + CAMSTATE_COMIC_3SCREEN,
                                        pCameraController->script.pShot);
        if (pLink != NULL &&
            !CameraScript_WillGolferBeOccludedInThisView(ePlayerID, pLink, &pCameraController->script)) {
            CameraScript_InterpToNewScript(&pCameraController->script, pLink, ePlayerID, pCameraOrigin,
                                           pCameraLookPoint, CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE,
                                           0.0f);
        }
        Gaud_UpdtSpecialShot(ePlayerID, frameID);
        return;
    case COMICCAM_9SCREEN_RAPID:
        if (gpComicCam->nPanelChanges % COMICCAM_NUM_GRID_PANELS == 0) {
            pLink = pCameraController->script.pShot;
            if (pLink != NULL) {
                nextCamType = pLink->nStateType + 1;
                if (nextCamType > CAMSTATE_COMIC_9SCREEN_LAST) {
                    nextCamType = CAMSTATE_COMIC_9SCREEN;
                }
                pLink = DynamicCam_ChooseScript(ePlayerID, nextCamType, pLink);
                if (pLink != NULL &&
                    !CameraScript_WillGolferBeOccludedInThisView(ePlayerID, pLink,
                                                                 &pCameraController->script)) {
                    CameraScript_InterpToNewScript(&pCameraController->script, pLink, ePlayerID,
                                                   pCameraOrigin, pCameraLookPoint, CAMINTERP_CUT, 0.0f,
                                                   100.0f, CAMEVENT_NONE, 0.0f);
                }
            }
        }
        if (gpComicCam->nPanelChanges >= gpComicCam->nPanelsToShow - 1 && 0.0f == gpComicCam->fTime) {
            frameID = 3;
        }
        Gaud_UpdtSpecialShot(ePlayerID, frameID);
        return;
    }
}

// Has the comic camera's golfer hit the ball? Until then GameEffects_AdjustTimeRate slows the game to
// three quarters of its speed.
u8 ComicCam_HasBallBeenHit(void) {
    if (Character_GetTagTime(gPlayers[gpComicCam->nPlayer].pCharacterAnim, SKATAG_BALL_HIT) <
        gPlayers[gpComicCam->nPlayer].pCharacterAnim->anim.fTime) {
        return 1;
    }
    return 0;
}
