// GoRenderCtx_Gc.c: the render contexts (RC_SRenderCtx): a camera's lens, a frame buffer and the part
// of it to draw into, with the matrices and clipping values worked out from them; then the color and
// quad helpers of the 2D view.

#include "game_types.h"
#include "engine.h"
#include "unsorted/cull.h"

static void RC_vUpdateRenderCtxScreenMatricesAndInfo(RC_SRenderCtx* spRenderCtx_p);
static void RC_OnRenderCtxScreenUpdated_Empty(RC_SRenderCtx* spRenderCtx_p);
static void RC_StoreRenderCtxTransformationMatrix(RC_SRenderCtx* spRenderCtx_p, f32 (*xTransMatrix_p)[4]);
static void RC_vSetRenderCtxViewport(RC_SRenderCtx* spRenderCtx_p, VM_SViewport* spViewport_p);
static void RC_SetDefaultRenderCtx(RC_SRenderCtx* spRenderCtx_p);
static void RenderState_SetClipZFromRenderCtx(RC_SRenderCtx* pRenderCtx);
static f32  VM_GetViewportHeightRatio(VM_SViewport* spViewport_p);
static f32  VM_GetViewportWidthRatio(VM_SViewport* spViewport_p);
static f32  VM_fGetViewportOneOverHeightRatio(VM_SViewport* spViewport_p);
static f32  VM_fGetViewportOneOverWidthRatio(VM_SViewport* spViewport_p);
static f32  FB_fGetFrameBufferOneOverHeightRatio(FB_SFrameBuffer* spFrameBuffer_p);
static f32  VM_fGetFrameBufferHeightOverWidth(FB_SFrameBuffer* spFrameBuffer_p);
static f32  FB_fGetFrameBufferOneOverWidthRatio(FB_SFrameBuffer* spFrameBuffer_p);
static f32  CA_fGetCameraNearZ(CA_SCamera* spCamera_p);

// The focal length, in pixels, of a view 640 pixels wide with a 60-degree field of view. A lens's near
// clip distance is given for this one; a longer lens moves it away in proportion.
#define NORMAL_FOCAL_LENGTH 554.256f

#define ONE_OVER_LN_2 1.442695f

RC_SRenderCtx* gpCurrentRenderCtx;

RC_SRenderCtx** gppCurrentRenderCtx = &gpCurrentRenderCtx;

void RC_vInitModule(void) {
    RC_vSetCurrentRenderCtx(NULL);
}

void RC_vCloseModule(void) {
}

// Makes a render context with no model matrix and the default clear color, its screen matrices worked
// out.
RC_SRenderCtx* RC_spCreateRenderCtx(CA_SCamera* spCamera_p, FB_SFrameBuffer* spFrameBuffer_p,
                                    VM_SViewport* spViewport_p) {
    RC_SRenderCtx* spRenderCtx;

    spRenderCtx = Circular_MemAllocFunc(sizeof(RC_SRenderCtx), MEMTYPE_LOW, 16, "GoRenderCtx_Gc.c", 96);
    RC_vSetRenderCtxCamera(spRenderCtx, spCamera_p);
    RC_vSetRenderCtxFrameBuffer(spRenderCtx, spFrameBuffer_p);
    RC_vSetRenderCtxViewport(spRenderCtx, spViewport_p);
    RC_SetDefaultRenderCtx(spRenderCtx);
    RC_UpdateRenderCtxScreen(spRenderCtx);
    return spRenderCtx;
}

static f32 RC_OrderConstants(f32 x) {   // fake match: never called, orders the float constants
    if (x < 0.5f) {
        x = 0.0f;
    }
    if (x < 16773216.0f) {
        x = 1.0f;
    }
    if (x < 448.0f) {
        x = 512.0f;
    }
    return x;
}

void RC_vReleaseRenderCtx(RC_SRenderCtx* spRenderCtx_p) {
    Circular_MemFreeFunc(spRenderCtx_p);
}

// Hands the render context's viewport and clip distances to the renderer.
void RC_ApplyRenderCtxToRenderState(RC_SRenderCtx* spRenderCtx_p) {
    RenderState_SetViewport(spRenderCtx_p);
    RenderState_Flush();
    RenderState_SetClipZFromRenderCtx(spRenderCtx_p);
}

// Clears the whole screen by drawing a rectangle over it: the color and alpha to the render
// context's clear color with RC_CLEAR_WRITE_COLOR, the depth with RC_CLEAR_KEEP_DEPTH_WRITE. Then
// leaves the renderer writing color only, with the usual depth test.
void RC_ClearRenderCtxScreen(RC_SRenderCtx* spRenderCtx_p, u32 uFlags) {
    f32 aCorners[2][4];

    PR_vSetCurrentUsage(PR_USAGE_2D);
    RenderState_SetDrawFlags(0);
    if (!(uFlags & RC_CLEAR_KEEP_DEPTH_WRITE)) {
        DS_vEnableZBufferUpdate(0);
    }
    if (!(uFlags & RC_CLEAR_WRITE_COLOR)) {
        RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                     DS_WRITE_NOTHING, RENDERSURFACE_FORMAT_32BIT);
    } else {
        RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                     DS_WRITE_ALL, RENDERSURFACE_FORMAT_32BIT);
    }
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_Flush();
    PR_vFillVerticesWith2DRect(aCorners[0], NULL, 0.0f, 0.0f, 1.0f, 1.0f);
    aCorners[0][2] = 0.0f;
    aCorners[1][2] = 0.0f;
    PR_vSetCurrentColor(spRenderCtx_p->vClearColor);
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aCorners[0], NULL, NULL, 2);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_Flush();
}

// Works out everything that depends on the lens, the viewport and the frame buffer: the focal length,
// the clip distances, the slopes of the view's sides for culling, and the projection matrices.
static void RC_vUpdateRenderCtxScreenMatricesAndInfo(RC_SRenderCtx* spRenderCtx_p) {
    CA_SCamera* spCamera;
    VM_SViewport* spViewport;
    FB_SFrameBuffer* spFrameBuffer;
    f32 fAspectRatio;
    f32 mFlat[4][4];
    f32 mDepth[4][4];
    f32 xTmpSrcPoint[4];
    f32 xTmpNormPoint[4];

    spCamera = spRenderCtx_p->pLens;
    spViewport = spRenderCtx_p->pViewport;
    spFrameBuffer = spRenderCtx_p->pFrameBuffer;
    spRenderCtx_p->fTanHalfFov = Math_Tan(CA_fGetCameraFieldOfView(spCamera) * 0.5f);
    spRenderCtx_p->fOneOverTanHalfFov = 1.0f / spRenderCtx_p->fTanHalfFov;
    FB_fGetFrameBufferHeight(spFrameBuffer);
    FB_fGetFrameBufferWidth(spFrameBuffer);
    spRenderCtx_p->fFocalLength = spRenderCtx_p->fOneOverTanHalfFov
            * (VM_fGetViewportWidth(spViewport) * FB_fGetFrameBufferWidth(spFrameBuffer) * 0.5f);
    spRenderCtx_p->nUnread = 0;
    spRenderCtx_p->fUnreadZoomLog2 =
            -(logf(spRenderCtx_p->fFocalLength * (1.0f / NORMAL_FOCAL_LENGTH)) * ONE_OVER_LN_2);
    spRenderCtx_p->fUnreadCenterX = VM_fGetViewportLeft(spViewport) + VM_fGetViewportWidth(spViewport) * 0.5f;
    spRenderCtx_p->fUnreadCenterY =
            1.0f - (VM_fGetViewportTop(spViewport) + VM_fGetViewportHeight(spViewport) * 0.5f);
    spRenderCtx_p->fNearZ =
            spRenderCtx_p->fFocalLength * (CA_fGetCameraNearZ(spCamera) / NORMAL_FOCAL_LENGTH);
    spRenderCtx_p->fFarZ = CA_fGetCameraFarZ(spCamera);

    // How far the view reaches across and down at distance 1, for the screen's and the frame buffer's
    // shape.
    spRenderCtx_p->fTanHalfViewX = spRenderCtx_p->fTanHalfFov * VM_fGetViewportOneOverWidthRatio(spViewport)
            * FB_fGetFrameBufferOneOverWidthRatio(spFrameBuffer);
    spRenderCtx_p->fTanHalfViewY = VM_fGetFrameBufferHeightOverWidth(spFrameBuffer)
            * (VM_fGetViewportHeightOverWidth(spViewport)
               * (spRenderCtx_p->fTanHalfFov * VM_fGetViewportOneOverHeightRatio(spViewport)
                  * FB_fGetFrameBufferOneOverHeightRatio(spFrameBuffer)));

    // The sine and cosine of the angles to the view's sides, then to the sides of a view twice as wide.
    xTmpSrcPoint[0] = 1.0f;
    xTmpSrcPoint[1] = spRenderCtx_p->fTanHalfViewX;
    xTmpSrcPoint[2] = 0.0f;
    LLMath_Normalize3(xTmpSrcPoint, xTmpNormPoint);
    spRenderCtx_p->fSinHalfViewX = xTmpNormPoint[1];
    spRenderCtx_p->fCosHalfViewX = xTmpNormPoint[0];
    xTmpSrcPoint[0] = 1.0f;
    xTmpSrcPoint[1] = spRenderCtx_p->fTanHalfViewY;
    xTmpSrcPoint[2] = 0.0f;
    LLMath_Normalize3(xTmpSrcPoint, xTmpNormPoint);
    spRenderCtx_p->fSinHalfViewY = xTmpNormPoint[1];
    spRenderCtx_p->fCosHalfViewY = xTmpNormPoint[0];
    xTmpSrcPoint[0] = 1.0f;
    xTmpSrcPoint[1] = spRenderCtx_p->fTanHalfViewX * 2.0f;
    xTmpSrcPoint[2] = 0.0f;
    LLMath_Normalize3(xTmpSrcPoint, xTmpNormPoint);
    spRenderCtx_p->fSinWideViewX = xTmpNormPoint[1];
    spRenderCtx_p->fCosWideViewX = xTmpNormPoint[0];
    xTmpSrcPoint[0] = 1.0f;
    xTmpSrcPoint[1] = spRenderCtx_p->fTanHalfViewY * 2.0f;
    xTmpSrcPoint[2] = 0.0f;
    LLMath_Normalize3(xTmpSrcPoint, xTmpNormPoint);
    spRenderCtx_p->fSinWideViewY = xTmpNormPoint[1];
    spRenderCtx_p->fCosWideViewY = xTmpNormPoint[0];

    if (CA_GetCameraProjectionMode(spCamera) == CA_PROJECTION_PERSPECTIVE) {
        fAspectRatio =
                spViewport->fWidth * (1.0f / VM_GetViewportHeightRatio(spViewport)) / spViewport->fHeight;
        Mtx_Perspective(spRenderCtx_p->mViewToScreen, spRenderCtx_p->fOneOverTanHalfFov,
                        1.0f / VM_GetViewportWidthRatio(spViewport), fAspectRatio, spRenderCtx_p->fNearZ,
                        spRenderCtx_p->fFarZ);
    } else {
        Mtx_OrthoScale(mFlat, spCamera->fFlatWidth, spCamera->fFlatHeight);
        fAspectRatio =
                spViewport->fWidth * (1.0f / VM_GetViewportHeightRatio(spViewport)) / spViewport->fHeight;
        Mtx_PerspectiveDepthOverNear(mDepth, 1.0f / VM_GetViewportWidthRatio(spViewport), fAspectRatio,
                                     spRenderCtx_p->fNearZ, spRenderCtx_p->fFarZ);
        LLMath_mat44fltMultiplyList(mDepth, mFlat, spRenderCtx_p->mViewToScreen, 4);
    }
    LLMath_Transpose44(spRenderCtx_p->mViewToScreen, spRenderCtx_p->mViewToScreenTransposed);
    LLMath_mat44fltMultiplyList(spRenderCtx_p->mViewToScreen, spCamera->mWorldToView,
                                spRenderCtx_p->mWorldToScreen, 4);
}

// Rebuilds the matrices from the model to the view and to the screen, after the model matrix or the
// lens changed.
void RC_vUpdateRenderCtxTransformationMatrices(RC_SRenderCtx* spRenderCtx_p) {
    if (spRenderCtx_p->bIdentityModel) {
        LLMath_CopyMat44(spRenderCtx_p->pLens->mWorldToView, spRenderCtx_p->mModelToView);
        LLMath_CopyMat44(spRenderCtx_p->mWorldToScreen, spRenderCtx_p->mModelToScreen);
    } else {
        LLMath_mat44fltMultiplyList(spRenderCtx_p->pLens->mWorldToView, spRenderCtx_p->mModelToWorld,
                                    spRenderCtx_p->mModelToView, 4);
        LLMath_mat44fltMultiplyList(spRenderCtx_p->mWorldToScreen, spRenderCtx_p->mModelToWorld,
                                    spRenderCtx_p->mModelToScreen, 4);
    }
    LLMath_Transpose44(spRenderCtx_p->mModelToView, spRenderCtx_p->mModelToViewTransposed);
}

static void RC_OnRenderCtxScreenUpdated_Empty(RC_SRenderCtx* spRenderCtx_p) {
}

void RC_vSetCurrentRenderCtx(RC_SRenderCtx* spCurrentRenderCtx_p) {
    *gppCurrentRenderCtx = spCurrentRenderCtx_p;
}

// Rebuilds the render context's screen values and matrices after its lens, viewport or frame buffer
// changed.
void RC_UpdateRenderCtxScreen(RC_SRenderCtx* spRenderCtx_p) {
    RC_vUpdateRenderCtxScreenMatricesAndInfo(spRenderCtx_p);
    RC_OnRenderCtxScreenUpdated_Empty(spRenderCtx_p);
}

// Draws from now on with the model matrix xTransMatrix_p (NULL: the identity).
void RC_vSetRenderCtxTransformationMatrix(RC_SRenderCtx* spRenderCtx_p, f32 (*xTransMatrix_p)[4]) {
    RC_StoreRenderCtxTransformationMatrix(spRenderCtx_p, xTransMatrix_p);
    RC_vUpdateRenderCtxTransformationMatrices(spRenderCtx_p);
}

static void RC_StoreRenderCtxTransformationMatrix(RC_SRenderCtx* spRenderCtx_p, f32 (*xTransMatrix_p)[4]) {
    if (xTransMatrix_p == NULL) {
        LLMath_IdentifyMat(spRenderCtx_p->mModelToWorld);
        spRenderCtx_p->bIdentityModel = 1;
        return;
    }
    LLMath_CopyMat44(xTransMatrix_p, spRenderCtx_p->mModelToWorld);
    spRenderCtx_p->bIdentityModel = 0;
}

static void RC_vSetRenderCtxViewport(RC_SRenderCtx* spRenderCtx_p, VM_SViewport* spViewport_p) {
    spRenderCtx_p->pViewport = spViewport_p;
}

void RC_vSetRenderCtxFrameBuffer(RC_SRenderCtx* spRenderCtx_p, FB_SFrameBuffer* spFrameBuffer_p) {
    spRenderCtx_p->pFrameBuffer = spFrameBuffer_p;
}

void RC_vSetRenderCtxCamera(RC_SRenderCtx* spRenderCtx_p, CA_SCamera* spCamera_p) {
    spRenderCtx_p->pLens = spCamera_p;
}

FB_SFrameBuffer* RC_spGetRenderCtxFrameBuffer(RC_SRenderCtx* spRenderCtx_p) {
    return spRenderCtx_p->pFrameBuffer;
}

// No model matrix, and a dark blue clear color.
static void RC_SetDefaultRenderCtx(RC_SRenderCtx* spRenderCtx_p) {
    RC_vSetRenderCtxTransformationMatrix(spRenderCtx_p, NULL);
    spRenderCtx_p->vClearColor[0] = 0.0f;
    spRenderCtx_p->vClearColor[1] = 0.0f;
    spRenderCtx_p->vClearColor[2] = 0.5f;
    spRenderCtx_p->vClearColor[3] = 0.0f;
    spRenderCtx_p->fUnread1 = 1.0f;
    spRenderCtx_p->fUnread2 = 16773216.0f;
}

static void RenderState_SetClipZFromRenderCtx(RC_SRenderCtx* pRenderCtx) {
    gRenderState.fNearZ = RC_fGetRenderCtxNearZClip(pRenderCtx);
    gRenderState.fFarZ = RC_fGetRenderCtxFarZClip(pRenderCtx);
}

// Hands the renderer the render context's viewport, in the frame buffer's units, and the same area in
// screen pixels to clip drawing to.
void RenderState_SetViewport(RC_SRenderCtx* pRenderCtx) {
    VM_SViewport* pViewport;
    FB_SFrameBuffer* pFrameBuffer;

    pViewport = RC_spGetRenderCtxViewport(pRenderCtx);
    pFrameBuffer = RC_spGetRenderCtxFrameBuffer(pRenderCtx);
    gRenderState.fViewportLeft = FB_fGetFrameBufferOffsetX(pFrameBuffer)
            + VM_fGetViewportLeft(pViewport) * FB_fGetFrameBufferWidth(pFrameBuffer);
    gRenderState.fViewportTop = FB_fGetFrameBufferOffsetY(pFrameBuffer)
            + VM_fGetViewportTop(pViewport) * FB_fGetFrameBufferHeight(pFrameBuffer);
    gRenderState.fViewportWidth = VM_fGetViewportWidth(pViewport) * FB_fGetFrameBufferWidth(pFrameBuffer);
    gRenderState.fViewportHeight = VM_fGetViewportHeight(pViewport) * FB_fGetFrameBufferHeight(pFrameBuffer);
    gRenderState.fViewportNear = 0.0f;
    gRenderState.fViewportFar = 1.0f;
    gRenderState.uChanged |= DS_CHANGED_VIEWPORT;
    gRenderState.nScissorLeft = VM_fGetViewportLeft(pViewport) * (f32)SCREEN_WIDTH;
    gRenderState.nScissorRight =
            (int)((VM_fGetViewportLeft(pViewport) + VM_fGetViewportWidth(pViewport)) * (f32)SCREEN_WIDTH) - 1;
    gRenderState.nScissorTop = VM_fGetViewportTop(pViewport) * (f32)SCREEN_HEIGHT;
    gRenderState.nScissorBottom =
            (int)((VM_fGetViewportTop(pViewport) + VM_fGetViewportHeight(pViewport)) * (f32)SCREEN_HEIGHT)
            - 1;
    gRenderState.uChanged |= DS_CHANGED_SCISSOR;
}

// Selects render surface nSurface, and what drawing writes, at the next RenderState_Apply.
void RenderState_SetRenderSurface(int nSurface, int nWidth, int nHeight, int nField, int uWrites,
                                  int nPixelFormat) {
    gRenderState.nSurface = nSurface;
    gRenderState.nSurfaceWidth = nWidth;
    gRenderState.nSurfaceHeight = nHeight;
    gRenderState.nSurfaceField = nField;
    gRenderState.uSurfaceWrites = uWrites;
    gRenderState.nSurfacePixelFormat = nPixelFormat;
    gRenderState.uChanged |= DS_CHANGED_SURFACE;
}

void RenderState_SetDrawFlags(int uFlags) {
    gRenderState.uDrawFlags = uFlags;
    gRenderState.uChanged |= DS_CHANGED_DRAW_FLAGS;
}

static f32 VM_GetViewportHeightRatio(VM_SViewport* spViewport_p) {
    return spViewport_p->fHeightRatio;
}

static f32 VM_GetViewportWidthRatio(VM_SViewport* spViewport_p) {
    return spViewport_p->fWidthRatio;
}

static f32 VM_fGetViewportOneOverHeightRatio(VM_SViewport* spViewport_p) {
    return spViewport_p->fOneOverHeightRatio;
}

f32 VM_fGetViewportHeightOverWidth(VM_SViewport* spViewport_p) {
    return spViewport_p->fHeightOverWidth;
}

static f32 VM_fGetViewportOneOverWidthRatio(VM_SViewport* spViewport_p) {
    return spViewport_p->fOneOverWidthRatio;
}

f32 FB_fGetFrameBufferHeight(FB_SFrameBuffer* spFrameBuffer_p) {
    return spFrameBuffer_p->fHeight;
}

f32 FB_fGetFrameBufferOffsetY(FB_SFrameBuffer* spFrameBuffer_p) {
    return spFrameBuffer_p->fOffsetY;
}

f32 FB_fGetFrameBufferWidth(FB_SFrameBuffer* spFrameBuffer_p) {
    return spFrameBuffer_p->fWidth;
}

f32 FB_fGetFrameBufferOffsetX(FB_SFrameBuffer* spFrameBuffer_p) {
    return spFrameBuffer_p->fOffsetX;
}

static f32 FB_fGetFrameBufferOneOverHeightRatio(FB_SFrameBuffer* spFrameBuffer_p) {
    return spFrameBuffer_p->fOneOverHeightRatio;
}

static f32 VM_fGetFrameBufferHeightOverWidth(FB_SFrameBuffer* spFrameBuffer_p) {
    return spFrameBuffer_p->fHeightOverWidth;
}

static f32 FB_fGetFrameBufferOneOverWidthRatio(FB_SFrameBuffer* spFrameBuffer_p) {
    return spFrameBuffer_p->fOneOverWidthRatio;
}

// The color of primitives drawn without one of their own from now on (r, g, b, a); NULL: the default
// gray.
void PR_vSetCurrentColor(const f32* xColor_p) {
    if (xColor_p == NULL) {
        PR_vSetDefaultCurrentColor();
        return;
    }
    LLMath_CopyVec(xColor_p, gpRenderView->vColor);
}

void PR_vSetDefaultCurrentColor(void) {
    gpRenderView->vColor[0] = 0.5f;
    gpRenderView->vColor[1] = 0.5f;
    gpRenderView->vColor[2] = 0.5f;
    gpRenderView->vColor[3] = 1.0f;
}

// Fills a rectangle's two corners and their texture coordinates, the whole texture across it: four
// floats a vertex, as the view draws them. Either may be NULL.
void PR_vFillVerticesWith2DRect(f32* xpVertices_p, f32* xpUVs_p, f32 fRectLeft_p, f32 fRectTop_p,
                                f32 fRectRight_p, f32 fRectBottom_p) {
    if (xpVertices_p != NULL) {
        xpVertices_p[0] = fRectLeft_p;
        xpVertices_p[1] = fRectTop_p;
        xpVertices_p[2] = 0.0f;
        xpVertices_p[3] = 1.0f;
        xpVertices_p[4] = fRectRight_p;
        xpVertices_p[5] = fRectBottom_p;
        xpVertices_p[6] = 0.0f;
        xpVertices_p[7] = 1.0f;
    }
    if (xpUVs_p != NULL) {
        xpUVs_p[0] = 0.0f;
        xpUVs_p[1] = 0.0f;
        xpUVs_p[2] = 0.0f;
        xpUVs_p[3] = 1.0f;
        xpUVs_p[4] = 1.0f;
        xpUVs_p[5] = 1.0f;
        xpUVs_p[6] = 0.0f;
        xpUVs_p[7] = 1.0f;
    }
}

void PR_vSetCurrentUsage(PR_EUsage eUsage_p) {
    gpRenderView->nUsage = eUsage_p;
}

f32 CA_fGetCameraFarZ(CA_SCamera* spCamera_p) {
    return spCamera_p->fFarZ;
}

static f32 CA_fGetCameraNearZ(CA_SCamera* spCamera_p) {
    return spCamera_p->fNearZ;
}

f32 CA_fGetCameraFieldOfView(CA_SCamera* spCamera_p) {
    return spCamera_p->fFov;
}

f32 Math_Tan(f32 x) {
    f32 fTan;

    fTan = tan(x);
    return fTan;
}
