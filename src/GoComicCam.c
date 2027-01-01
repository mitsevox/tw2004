// GoComicCam.c: the comic-book camera, a special swing camera that shows the shot in panels on
// screen, one after another (the state at gpComicCam, comiccam.h). The golf cameras' 3-screen
// camera (mode 20: GolfCamera_Init3ScreenCamera, GolfCamera_Process3ScreenCamera) starts and runs
// it. Layout 0 (the 3-screen mode) is three panels side by side, layout 1 (the 9-screen rapid mode)
// a 3x3 grid filled in a random order.

#include "golfer.h"
#include "comiccam.h"
#include "core/gameaudio.h"

static void ComicCam_ModeSpecificUpdate(ComicPanel* pPanel, VM_SViewport* pRect, int nPlayer, f32 fFrameTime);
static u8   ComicCam_IsFrameOver(ComicPanel* pPanel, int nPlayer);
static void ComicCam_PerformTransition(ComicPanel* pPanel, View* pView, f32 fFrameTime);
static void ComicCam_PerformFadeOuts(ComicPanel* pPanel, VM_SViewport* pRect, f32 fFrameTime);
static void ComicCam_SetViewportToSize(VM_SViewport* pRect, f32 fTop, f32 fLeft, f32 fWidth, f32 fHeight);
static void ComicCam_Init3ScreenMode(void);
static void ComicCam_Init9ScreenRapidMode(void);
static u8   ComicCam_IsComicCamOver(VM_SViewport* pRect, int nPlayer);
static void ComicCam_CheckForCameraSwitch(View* pView, int nPlayer);

// The comic camera's state (ComicCam), allocated by ComicCam_InitComicCam and freed by
// ComicCam_CloseComicCam.
ComicCam* gpComicCam;

// Allocate the comic camera's state (gpComicCam) when a round's systems start (GO_vInitIG).
void ComicCam_InitComicCam(void) {
    gpComicCam = Circular_MemAllocFunc(sizeof(ComicCam), MEMTYPE_LOW, 0, "GoComicCam.c", 91);
}

// Free the comic camera's state (gpComicCam) when the round's systems shut down (gomainloop.c).
void ComicCam_CloseComicCam(void) {
    Circular_MemFreeFunc(gpComicCam);
}

// Start the comic camera for nPlayer's view (GolfCamera_Init3ScreenCamera) with layout nKind (0:
// three panels, 1: the 3x3 grid): clear the panels' fade timers, lay the panels out and cut to the
// layout's first shot (kind 0x28 or 0x2B) unless it would hide the golfer.
void ComicCam_StartComicCam(int nKind, View* pView, int nPlayer) {
    f32* pCam = CameraController_GetCameraOrigin(pView);
    f32* pSub = CameraController_GetCameraLookPoint(pView);
    int i;
    int nShot;
    CamShot* pShot;

    for (i = 0; i < 10; i++) {
        gpComicCam->aFadeTimesLeft[i] = gpComicCam->aFadeTimes[i] = -1.0f;
    }
    switch (nKind) {
    case 0:
        ComicCam_Init3ScreenMode();
        nShot = CAMSTATE_COMIC_3SCREEN;
        break;
    case 1:
        ComicCam_Init9ScreenRapidMode();
        nShot = CAMSTATE_COMIC_9SCREEN;
        break;
    }
    gpComicCam->bScreenFrozen = 0;
    gpComicCam->nBackdropFrames = 0;
    gpComicCam->nKind = nKind;
    gpComicCam->bDone = 0;
    gpComicCam->nPlayer = nPlayer;
    pShot = DynamicCam_ChooseScript(nPlayer, nShot, pView->script.pShot);
    if (pShot != NULL && !CameraScript_WillGolferBeOccludedInThisView(nPlayer, pShot, &pView->script)) {
        CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT, 0.0f,
                                       100.0f, CAMEVENT_NONE, 0.0f);
    }
}

// A frame of the comic camera for nPlayer's view: draw the panels, and when the current one has run
// its course move on to the next. Returns 1 when the camera is finished.
u8 ComicCam_UpdateComicCam(View* pView, int nPlayer, f32 fFrameTime) {
    f32 aColour[4] = { 0.0f, 0.0f, 0.0f, 0.5f };
    VM_SViewport* pRect;
    ComicPanel* pPanel = &gpComicCam->aPanel[gpComicCam->nPanel];

    pRect = RC_spGetRenderCtxViewport(ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0]));
    if (gSession.nPaused != 0) {
        gpComicCam->nBackdropFrames = -2;
    }
    if (gpComicCam->nBackdropFrames < 2) {
        ComicCam_SetViewportToSize(pRect, 0.0f, 0.0f, 1.0f, 1.0f);
        PostFx_AddTintToFullScreenNow(aColour);
        if (gSession.nPaused == 0) {
            ComicCam_SetViewportToSize(pRect, pPanel->fTop, pPanel->fLeft, pPanel->fWidth, pPanel->fHeight);
        }
        gpComicCam->nBackdropFrames = gpComicCam->nBackdropFrames + 1;
    }
    if (gpComicCam->bScreenFrozen && gSession.nPaused == 0) {
        gpComicCam->nFrozenFrames++;
        ComicCam_PerformFadeOuts(pPanel, pRect, fFrameTime);
        if (gpComicCam->nFrozenFrames > 2) {
            gpComicCam->bScreenFrozen = 0;
            ComicCam_SetViewportToSize(pRect, pPanel->fTop, pPanel->fLeft, pPanel->fWidth, pPanel->fHeight);
            ComicCam_CheckForCameraSwitch(pView, nPlayer);
        }
    } else if (gpComicCam->bScreenFrozen && gSession.nPaused != 0) {
        gpComicCam->nFrozenFrames = -2;
    }
    if (!gpComicCam->bScreenFrozen) {
        ComicCam_ModeSpecificUpdate(pPanel, pRect, nPlayer, fFrameTime);
        ComicCam_PerformTransition(pPanel, pView, fFrameTime);
        ComicCam_PerformFadeOuts(pPanel, pRect, fFrameTime);
        gpComicCam->fTime = gpComicCam->fTime + fFrameTime;
        if (ComicCam_IsFrameOver(pPanel, nPlayer)) {
            gpComicCam->aFadeTimes[gpComicCam->nPanel] = pPanel->fFadeTime;
            gpComicCam->aFadeTimesLeft[gpComicCam->nPanel] = pPanel->fFadeTime;
            if (pPanel->nNext >= 0) {
                gpComicCam->bScreenFrozen = 1;
                gpComicCam->nPanel = pPanel->nNext;
                gpComicCam->fTime = 0.0f;
                gpComicCam->nFrozenFrames = 0;
                gpComicCam->nShown = gpComicCam->nShown + 1;
            } else {
                gpComicCam->bDone = 1;
            }
        }
        if (ComicCam_IsComicCamOver(pRect, nPlayer)) {
            return 1;
        }
    }
    return 0;
}

// Layout 1's ending: once the last panel is reached, grow it a little each frame until it fills the
// screen: its shorter side (both when square), from the centre when centred, else away from the
// nearer screen edge. nPlayer is not used.
static void ComicCam_ModeSpecificUpdate(ComicPanel* pPanel, VM_SViewport* pRect, int nPlayer,
                                        f32 fFrameTime) {
    f32 fX;
    f32 fY;
    f32 fHeight;
    f32 fWidth;
    f32 fFrames;
    f32 fRight;
    f32 fBottom;
    u8 bGrowX;
    u8 bGrowY;

    fFrames = FRAME_RATE * fFrameTime;
    switch (gpComicCam->nKind) {
    case 0:
        break;
    case 1:
        if ((pPanel->nNext == -1 ||
             (gpComicCam->nShown >= gpComicCam->nPanels - 1 && 0.0f == gpComicCam->fTime)) &&
            fFrameTime > 0.0f) {
            pPanel->nNext = -1;
            fX = pRect->fLeft;
            fWidth = pRect->fWidth;
            fHeight = pRect->fHeight;
            fY = pRect->fTop;
            fRight = 1.0f - (fX + fWidth);
            fBottom = 1.0f - (fY + fHeight);
            if (fabsf(fWidth - fHeight) < 0.001f) {
                bGrowY = 1;
                bGrowX = 1;
            } else if (fWidth < fHeight) {
                bGrowX = 1;
                bGrowY = 0;
            } else {
                bGrowX = 0;
                bGrowY = 1;
            }
            if (bGrowX) {
                if (fabsf(fX - fRight) < 0.001f) {
                    fWidth += 0.1f * fFrames;
                    fX -= 0.05f * fFrames;
                } else if (fX < fRight) {
                    fWidth += 0.05f * fFrames;
                } else {
                    fWidth += 0.05f * fFrames;
                    fX -= 0.05f * fFrames;
                }
            }
            if (bGrowY) {
                if (fabsf(fY - fBottom) < 0.001f) {
                    fHeight += 0.1f * fFrames;
                    fY -= 0.05f * fFrames;
                } else if (fY < fBottom) {
                    fHeight += 0.05f * fFrames;
                } else {
                    fY -= 0.05f * fFrames;
                    fHeight += 0.05f * fFrames;
                }
            }
            fX = fX < 0.0f ? 0.0f : (fX > 1.0f ? 1.0f : fX);
            fY = fY < 0.0f ? 0.0f : (fY > 1.0f ? 1.0f : fY);
            fHeight = fHeight < 0.0f ? 0.0f : (fHeight > 1.0f - fY ? 1.0f - fY : fHeight);
            fWidth = fWidth < 0.0f ? 0.0f : (fWidth > 1.0f - fX ? 1.0f - fX : fWidth);
            ComicCam_SetViewportToSize(pRect, fY, fX, fWidth, fHeight);
        }
        break;
    }
}

// Has the panel run its course? By the panel's end condition nEndKind: 0 once the golfer passes animation
// tag 1 (the top of the backswing), 1 once past tag 2 (the ball hit), 2 once the panel's time fEndTime is
// up.
static u8 ComicCam_IsFrameOver(ComicPanel* pPanel, int nPlayer) {
    u8 bBefore;

    switch (pPanel->nEndKind) {
    case 0:
        bBefore = !(Character_GetTagTime(gPlayers[nPlayer].pCharacterAnim, 1)
                    < gPlayers[nPlayer].pCharacterAnim->fAnimTime);
        if (!bBefore) {
            return 1;
        }
        return 0;
    case 1:
        bBefore = !(Character_GetTagTime(gPlayers[nPlayer].pCharacterAnim, 2)
                    < gPlayers[nPlayer].pCharacterAnim->fAnimTime);
        if (!bBefore) {
            return 1;
        }
        return 0;
    case 2:
        return gpComicCam->fTime >= pPanel->fEndTime;
    default:
        return 0;
    }
}

// Empty; ComicCam_UpdateComicCam calls it each frame for the current panel.
static void ComicCam_PerformTransition(ComicPanel* pPanel, View* pView, f32 fFrameTime) {
}

// Draw the panels still showing, each darkened as its time runs out, then put the render camera's
// rectangle pRect back. pPanel is not used.
static void ComicCam_PerformFadeOuts(ComicPanel* pPanel, VM_SViewport* pRect, f32 fFrameTime) {
    f32 aColour[4] = { 0.0f, 0.0f, 0.0f, 0.5f };
    f32 fY;
    f32 fX;
    f32 fHeight;
    f32 fWidth;
    int i;

    fX = pRect->fLeft;
    fY = pRect->fTop;
    fHeight = pRect->fHeight;
    fWidth = pRect->fWidth;
    for (i = 0; i < 10; i++) {
        if (gpComicCam->aFadeTimesLeft[i] > 0.0f) {
            ComicCam_SetViewportToSize(pRect, gpComicCam->aPanel[i].fTop, gpComicCam->aPanel[i].fLeft,
                        gpComicCam->aPanel[i].fWidth, gpComicCam->aPanel[i].fHeight);
            aColour[3] = 0.5f * (1.0f - gpComicCam->aFadeTimesLeft[i] / gpComicCam->aFadeTimes[i]);
            aColour[3] = aColour[3] < 0.0f ? 0.0f : (aColour[3] > 0.5f ? 0.5f : aColour[3]);
            gpComicCam->aFadeTimesLeft[i] = gpComicCam->aFadeTimesLeft[i] - fFrameTime;
            PostFx_AddTintToFullScreenNow(aColour);
            if (gpComicCam->bScreenFrozen && gpComicCam->aFadeTimesLeft[i] <= 0.0f) {
                gpComicCam->aFadeTimesLeft[i] += fFrameTime;
            }
        }
    }
    ComicCam_SetViewportToSize(pRect, fY, fX, fWidth, fHeight);
}

// Set the render camera's screen rectangle pRect and bring the camera up to date.
static void ComicCam_SetViewportToSize(VM_SViewport* pRect, f32 fTop, f32 fLeft, f32 fWidth, f32 fHeight) {
    VM_vSetViewportRect(pRect, fLeft, fTop, fWidth, fHeight);
    RC_UpdateCurrentScreenMatrices();
    RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_SetCameraMatrices();
    RenderState_Flush();
}

// Layout 0: three tall panels side by side, ended by the golfer's animation tag 1, tag 2 and then
// one second; 3 panels in all. Tells the special-shot audio (Gaud_UpdtSpecialShot) column 0.
static void ComicCam_Init3ScreenMode(void) {
    gpComicCam->aPanel[0].fTop = 0.15f;
    gpComicCam->aPanel[0].fLeft = 0.03f;
    gpComicCam->aPanel[0].fWidth = 0.28f;
    gpComicCam->aPanel[0].fHeight = 0.7f;
    gpComicCam->aPanel[0].nEndKind = 0;
    gpComicCam->aPanel[0].fUnread = 0.5f;
    gpComicCam->aPanel[0].nUnread = 0;
    gpComicCam->aPanel[0].nNext = 1;
    gpComicCam->aPanel[0].fFadeTime = -1.0f;
    gpComicCam->aPanel[1].fTop = 0.15f;
    gpComicCam->aPanel[1].fLeft = 0.36f;
    gpComicCam->aPanel[1].fWidth = 0.28f;
    gpComicCam->aPanel[1].fHeight = 0.7f;
    gpComicCam->aPanel[1].fUnread = 0.1f;
    gpComicCam->aPanel[1].nEndKind = 1;
    gpComicCam->aPanel[1].nUnread = 0;
    gpComicCam->aPanel[1].nNext = 2;
    gpComicCam->aPanel[1].fFadeTime = -1.0f;
    gpComicCam->aPanel[2].fTop = 0.15f;
    gpComicCam->aPanel[2].fLeft = 0.69f;
    gpComicCam->aPanel[2].fWidth = 0.28f;
    gpComicCam->aPanel[2].fHeight = 0.7f;
    gpComicCam->aPanel[2].nEndKind = 2;
    gpComicCam->aPanel[2].fEndTime = 1.0f;
    gpComicCam->aPanel[2].fUnread = 0.2f;
    gpComicCam->aPanel[2].nUnread = 0;
    gpComicCam->aPanel[2].nNext = -1;
    gpComicCam->aPanel[2].fFadeTime = -1.0f;
    gpComicCam->nPanel = 0;
    gpComicCam->fTime = 0.0f;
    gpComicCam->nShown = 0;
    gpComicCam->nPanels = 3;
    Gaud_UpdtSpecialShot(0, 0);
}

// Layout 1: a 3x3 grid of small panels, shown in one of four orders picked at random; each panel
// stays 3 frames. Half the time the grid is run through twice (18 panels).
static void ComicCam_Init9ScreenRapidMode(void) {
    s32 aOrder[4][9] = {
        { 3, 2, 6, 0, 8, 7, 4, 1, 5 },
        { 7, 3, 1, 0, 8, 2, 6, 5, 4 },
        { 1, 0, 4, 6, 8, 5, 3, 2, 7 },
        { 0, 1, 2, 7, 8, 3, 6, 5, 4 },
    };
    int nOrder = Misc_RandFunc(RANDOM_PRESENTATION) & 3;

    gpComicCam->aPanel[aOrder[nOrder][0]].fTop = 0.03f;
    gpComicCam->aPanel[aOrder[nOrder][0]].fLeft = 0.03f;
    gpComicCam->aPanel[aOrder[nOrder][0]].fWidth = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][0]].fHeight = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][0]].nEndKind = 2;
    gpComicCam->aPanel[aOrder[nOrder][0]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanel[aOrder[nOrder][0]].nUnread = 1;
    gpComicCam->aPanel[0].nNext = 1;
    gpComicCam->aPanel[aOrder[nOrder][0]].fFadeTime = 2.0f;
    gpComicCam->aPanel[aOrder[nOrder][1]].fTop = 0.03f;
    gpComicCam->aPanel[aOrder[nOrder][1]].fLeft = 0.36f;
    gpComicCam->aPanel[aOrder[nOrder][1]].fWidth = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][1]].fHeight = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][1]].nEndKind = 2;
    gpComicCam->aPanel[aOrder[nOrder][1]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanel[aOrder[nOrder][1]].nUnread = 1;
    gpComicCam->aPanel[1].nNext = 2;
    gpComicCam->aPanel[aOrder[nOrder][1]].fFadeTime = 2.0f;
    gpComicCam->aPanel[aOrder[nOrder][2]].fTop = 0.03f;
    gpComicCam->aPanel[aOrder[nOrder][2]].fLeft = 0.69f;
    gpComicCam->aPanel[aOrder[nOrder][2]].fWidth = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][2]].fHeight = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][2]].nEndKind = 2;
    gpComicCam->aPanel[aOrder[nOrder][2]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanel[aOrder[nOrder][2]].nUnread = 1;
    gpComicCam->aPanel[2].nNext = 3;
    gpComicCam->aPanel[aOrder[nOrder][2]].fFadeTime = 2.0f;
    gpComicCam->aPanel[aOrder[nOrder][3]].fTop = 0.36f;
    gpComicCam->aPanel[aOrder[nOrder][3]].fLeft = 0.03f;
    gpComicCam->aPanel[aOrder[nOrder][3]].fWidth = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][3]].fHeight = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][3]].nEndKind = 2;
    gpComicCam->aPanel[aOrder[nOrder][3]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanel[aOrder[nOrder][3]].nUnread = 1;
    gpComicCam->aPanel[3].nNext = 4;
    gpComicCam->aPanel[aOrder[nOrder][3]].fFadeTime = 2.0f;
    gpComicCam->aPanel[aOrder[nOrder][4]].fTop = 0.36f;
    gpComicCam->aPanel[aOrder[nOrder][4]].fLeft = 0.36f;
    gpComicCam->aPanel[aOrder[nOrder][4]].fWidth = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][4]].fHeight = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][4]].nEndKind = 2;
    gpComicCam->aPanel[aOrder[nOrder][4]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanel[aOrder[nOrder][4]].nUnread = 1;
    gpComicCam->aPanel[4].nNext = 5;
    gpComicCam->aPanel[aOrder[nOrder][4]].fFadeTime = 2.0f;
    gpComicCam->aPanel[aOrder[nOrder][5]].fTop = 0.36f;
    gpComicCam->aPanel[aOrder[nOrder][5]].fLeft = 0.69f;
    gpComicCam->aPanel[aOrder[nOrder][5]].fWidth = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][5]].fHeight = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][5]].nEndKind = 2;
    gpComicCam->aPanel[aOrder[nOrder][5]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanel[aOrder[nOrder][5]].nUnread = 1;
    gpComicCam->aPanel[5].nNext = 6;
    gpComicCam->aPanel[aOrder[nOrder][5]].fFadeTime = 2.0f;
    gpComicCam->aPanel[aOrder[nOrder][6]].fTop = 0.69f;
    gpComicCam->aPanel[aOrder[nOrder][6]].fLeft = 0.03f;
    gpComicCam->aPanel[aOrder[nOrder][6]].fWidth = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][6]].fHeight = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][6]].nEndKind = 2;
    gpComicCam->aPanel[aOrder[nOrder][6]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanel[aOrder[nOrder][6]].nUnread = 1;
    gpComicCam->aPanel[6].nNext = 7;
    gpComicCam->aPanel[aOrder[nOrder][6]].fFadeTime = 2.0f;
    gpComicCam->aPanel[aOrder[nOrder][7]].fTop = 0.69f;
    gpComicCam->aPanel[aOrder[nOrder][7]].fLeft = 0.36f;
    gpComicCam->aPanel[aOrder[nOrder][7]].fWidth = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][7]].fHeight = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][7]].nEndKind = 2;
    gpComicCam->aPanel[aOrder[nOrder][7]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanel[aOrder[nOrder][7]].nUnread = 1;
    gpComicCam->aPanel[7].nNext = 8;
    gpComicCam->aPanel[aOrder[nOrder][7]].fFadeTime = 2.0f;
    gpComicCam->aPanel[aOrder[nOrder][8]].fTop = 0.69f;
    gpComicCam->aPanel[aOrder[nOrder][8]].fLeft = 0.69f;
    gpComicCam->aPanel[aOrder[nOrder][8]].fWidth = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][8]].fHeight = 0.28f;
    gpComicCam->aPanel[aOrder[nOrder][8]].nEndKind = 2;
    gpComicCam->aPanel[aOrder[nOrder][8]].fEndTime = 3.0f / FRAME_RATE;
    gpComicCam->aPanel[aOrder[nOrder][8]].nUnread = 1;
    gpComicCam->aPanel[8].nNext = 0;
    gpComicCam->aPanel[aOrder[nOrder][8]].fFadeTime = 2.0f;
    gpComicCam->nPanel = 0;
    gpComicCam->fTime = 0.0f;
    gpComicCam->nShown = 0;
    if (!(Misc_RandFunc(RANDOM_PRESENTATION) & 1)) {
        gpComicCam->nPanels = 18;
    } else {
        gpComicCam->nPanels = 9;
    }
    Gaud_UpdtSpecialShot(0, (int)(gpComicCam->aPanel[0].fLeft * 3.0f));
}

// Is the comic camera finished? Layout 1: once the golfer is half a second past animation event 2
// and the current panel fills the screen; layout 0: once the last panel has run its course (bDone).
static u8 ComicCam_IsComicCamOver(VM_SViewport* pRect, int nPlayer) {
    switch (gpComicCam->nKind) {
    case 0:
        return gpComicCam->bDone != 0;
    case 1:
        if (0.5f + Character_GetTagTime(gPlayers[nPlayer].pCharacterAnim, 2)
            < gPlayers[nPlayer].pCharacterAnim->fAnimTime) {
            if (0.0f == pRect->fLeft && 0.0f == pRect->fTop && 1.0f == pRect->fWidth
                && 1.0f == pRect->fHeight) {
                return 1;
            }
            return 0;
        }
        return 0;
    default:
        return 0;
    }
}

// Is the comic camera moving on to its next panel (bScreenFrozen)? GolfCamera_bIs3ScreenFreezeOn
// asks.
u8 ComicCam_IsScreenFrozen(void) {
    return gpComicCam->bScreenFrozen;
}

// Move the camera on for the current panel: layout 0 to shot 0x28 + the panel, layout 1 to the next
// of shots 0x2B..0x2D every 9 panels shown. Then hand Gaud_UpdtSpecialShot (GameAudio.c) the panel's column
// (3 for layout 1's last panel).
static void ComicCam_CheckForCameraSwitch(View* pView, int nPlayer) {
    f32* pCam = CameraController_GetCameraOrigin(pView);
    f32* pSub = CameraController_GetCameraLookPoint(pView);
    int nPanel = gpComicCam->nPanel;
    ComicPanel* pPanel = &gpComicCam->aPanel[nPanel];
    u8 nColumn = (int)(pPanel->fLeft * 3.0f);
    CamShot* pShot;
    int nShot;

    switch (gpComicCam->nKind) {
    case 0:
        pShot = DynamicCam_ChooseScript(nPlayer, nPanel + CAMSTATE_COMIC_3SCREEN, pView->script.pShot);
        if (pShot != NULL && !CameraScript_WillGolferBeOccludedInThisView(nPlayer, pShot, &pView->script)) {
            CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT, 0.0f,
                                           100.0f, CAMEVENT_NONE, 0.0f);
        }
        Gaud_UpdtSpecialShot(nPlayer, nColumn);
        return;
    case 1:
        if (gpComicCam->nShown % 9 == 0) {
            pShot = pView->script.pShot;
            if (pShot != NULL) {
                nShot = pShot->nStateType + 1;
                if (nShot > CAMSTATE_COMIC_9SCREEN + 2) {
                    nShot = CAMSTATE_COMIC_9SCREEN;
                }
                pShot = DynamicCam_ChooseScript(nPlayer, nShot, pShot);
                if (pShot != NULL &&
                    !CameraScript_WillGolferBeOccludedInThisView(nPlayer, pShot, &pView->script)) {
                    CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT,
                                                   0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
                }
            }
        }
        if (gpComicCam->nShown >= gpComicCam->nPanels - 1 && 0.0f == gpComicCam->fTime) {
            nColumn = 3;
        }
        Gaud_UpdtSpecialShot(nPlayer, nColumn);
        return;
    }
}

// Has the comic camera's golfer passed animation tag 2 (the ball hit)? GameEffects_AdjustTimeRate
// asks.
u8 ComicCam_HasBallBeenHit(void) {
    u8 bBefore = !(Character_GetTagTime(gPlayers[gpComicCam->nPlayer].pCharacterAnim, 2) <
                   gPlayers[gpComicCam->nPlayer].pCharacterAnim->fAnimTime);

    if (!bBefore) {
        return 1;
    }
    return 0;
}
