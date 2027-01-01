// LLPrims_Gc.c: draws primitives, for the menus, the shot's target and screen effects: in a 2D view
// whose positions run from 0 to 1 across and down a viewport of the screen, or with the matrices the
// renderer already has.

#include "engine.h"
#include "camera.h"
#include "unsorted/cull.h"
#include "gx.h"

// The vertices of the strip PR_vDrawQuad makes of a rectangle.
#define PR_SPRITE_CONVERSION_VERTS 4

static void PR_vDrawQuad(f32* xpVertices_p, f32* xpColors_p, f32* xpUVs_p, int iNumberOfVertices_p);
static void RenderView_ResetMatrices(void);
static void RenderView_SendVertex(f32* pVert);
static void RenderView_SendVertexColor(f32* pVert, f32* pColor);
static void RenderView_SendVertexUV(f32* pVert, f32* pUV);
static void RenderView_SendVertexColorUV(f32* pVert, f32* pColor, f32* pUV);
static void RenderView_NegateRow(f32* pSrc, f32* pDst);
static void RenderView_SetGXViewport(const f32* pViewport);
static void RenderView_GXColor4u8(u8 r, u8 g, u8 b, u8 a);
static void RenderView_GXPosition3f32(f32 x, f32 y, f32 z);
static void RenderView_GXTexCoord2f32(f32 s, f32 t);

ViewState gRenderView;

ViewState* gpRenderView = &gRenderView;

// Starts the view as the whole 512 x 448 screen, unscaled.
void PR_vInitModule(void) {
    RenderView_SetScale(1.0f, 1.0f);
    RenderView_SetUseCurrentMatrices(0);
    RenderView_SetDefaultColor();
    gpRenderView->fScaleX = 1.0f;
    gpRenderView->fScaleY = 1.0f;
    RenderView_SetViewport(0.0f, 0.0f, 1.0f, 1.0f);
    RenderView_SetScreenSize(SCREEN_WIDTH, SCREEN_HEIGHT, 1.0f, 1.0f);
    RenderView_ResetMatrices();
}

// Resets the view's matrices: positions 0 to 1 fill the viewport, and a z of 1 lands one step of the
// depth buffer short of its far end.
static void RenderView_ResetMatrices(void) {
    int nDepthSteps;

    C_MTXOrtho(gpRenderView->mProjection, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f);
    PSMTXIdentity(gpRenderView->mView);
    nDepthSteps = 1 << Displ_GetDepthBits();
    gpRenderView->mView[2][2] = -((f32)nDepthSteps - 1.0f) / (f32)nDepthSteps;
}

void PR_vCloseModule(void) {
}

void RenderView_SetField_Empty(int nField) {
}

void RenderView_FrameStart_Empty(void) {
}

// Draws PR_RECTANGLES: each pair of vertices is two opposite corners of a rectangle, drawn as a strip
// of four. The other two corners take their x from one vertex and the rest from the other, color
// included.
static void PR_vDrawQuad(f32* xpVertices_p, f32* xpColors_p, f32* xpUVs_p, int iNumberOfVertices_p) {
    f32 xSpriteVerts[PR_SPRITE_CONVERSION_VERTS][4];
    f32 xSpriteColors[PR_SPRITE_CONVERSION_VERTS][4];
    f32 xSpriteUVs[PR_SPRITE_CONVERSION_VERTS][4];
    f32* pSpriteUVs;
    int i;
    f32* pSpriteColors;
    f32 fRectLeft_p;
    f32 fRectRight_p;

    for (i = 0; i < iNumberOfVertices_p - 1; i += 2) {
        fRectLeft_p = xpVertices_p[i * 4];
        fRectRight_p = xpVertices_p[i * 4 + 4];
        LLMath_CopyVec(&xpVertices_p[i * 4], xSpriteVerts[0]);
        LLMath_CopyVec(&xpVertices_p[i * 4], xSpriteVerts[1]);
        xSpriteVerts[1][0] = fRectRight_p;
        LLMath_CopyVec(&xpVertices_p[(i + 1) * 4], xSpriteVerts[2]);
        xSpriteVerts[2][0] = fRectLeft_p;
        LLMath_CopyVec(&xpVertices_p[(i + 1) * 4], xSpriteVerts[3]);
        if (xpColors_p != NULL) {
            LLMath_CopyVec(&xpColors_p[i * 4], xSpriteColors[0]);
            LLMath_CopyVec(&xpColors_p[i * 4], xSpriteColors[1]);
            LLMath_CopyVec(&xpColors_p[(i + 1) * 4], xSpriteColors[2]);
            LLMath_CopyVec(&xpColors_p[(i + 1) * 4], xSpriteColors[3]);
            pSpriteColors = xSpriteColors[0];
        } else {
            pSpriteColors = NULL;
        }
        if (xpUVs_p != NULL) {
            fRectLeft_p = xpUVs_p[i * 4];
            fRectRight_p = xpUVs_p[i * 4 + 4];
            LLMath_CopyVec(&xpUVs_p[i * 4], xSpriteUVs[0]);
            LLMath_CopyVec(&xpUVs_p[i * 4], xSpriteUVs[1]);
            xSpriteUVs[1][0] = fRectRight_p;
            LLMath_CopyVec(&xpUVs_p[(i + 1) * 4], xSpriteUVs[2]);
            xSpriteUVs[2][0] = fRectLeft_p;
            LLMath_CopyVec(&xpUVs_p[(i + 1) * 4], xSpriteUVs[3]);
            pSpriteUVs = xSpriteUVs[0];
        } else {
            pSpriteUVs = NULL;
        }
        PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, xSpriteVerts[0], pSpriteColors, pSpriteUVs,
                                  PR_SPRITE_CONVERSION_VERTS);
    }
}

// Draws vertices as one primitive. Unless the view draws with the current matrices, its own viewport
// and matrices are used for the draw; then the old viewport is put back, and the current camera's
// matrices.
void PR_vAddPrimsToDisplayList(int ePrim_p, f32* xpVertices_p, f32* xpColors_p, f32* xpUVs_p,
                               int iNumberOfVertices_p) {
    f32 aProjection[7];
    f32 aViewport[6];
    ViewState* pView = gpRenderView;
    int i;

    if (ePrim_p == PR_RECTANGLES) {
        PR_vDrawQuad(xpVertices_p, xpColors_p, xpUVs_p, iNumberOfVertices_p);
        return;
    }
    if (!pView->bUseCurrentMatrices) {
        GXGetProjectionv(aProjection);
        GXGetViewportv(aViewport);
        GXSetViewport(pView->nLeft, pView->nTop, pView->nWidth, pView->nHeight, 0.0f, 1.0f);
        GXSetProjection(pView->mProjection, GX_ORTHOGRAPHIC);
        GXLoadPosMtxImm(pView->mView, GX_PNMTX0);
        GXSetCurrentMtx(GX_PNMTX0);
    }
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    if (xpUVs_p != NULL) {
        GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    }
    GXSetVtxAttrFmt(GX_VTXFMT7, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetVtxAttrFmt(GX_VTXFMT7, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    if (xpUVs_p != NULL) {
        GXSetVtxAttrFmt(GX_VTXFMT7, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    }
    GxUtil_Begin(ePrim_p, GX_VTXFMT7, iNumberOfVertices_p);
    if (xpUVs_p != NULL) {
        if (xpColors_p != NULL) {
            for (i = 0; i < iNumberOfVertices_p; i++) {
                RenderView_SendVertexColorUV(&xpVertices_p[i * 4], &xpColors_p[i * 4], &xpUVs_p[i * 4]);
            }
        } else {
            for (i = 0; i < iNumberOfVertices_p; i++) {
                RenderView_SendVertexUV(&xpVertices_p[i * 4], &xpUVs_p[i * 4]);
            }
        }
    } else if (xpColors_p != NULL) {
        for (i = 0; i < iNumberOfVertices_p; i++) {
            RenderView_SendVertexColor(&xpVertices_p[i * 4], &xpColors_p[i * 4]);
        }
    } else {
        for (i = 0; i < iNumberOfVertices_p; i++) {
            RenderView_SendVertex(&xpVertices_p[i * 4]);
        }
    }
    GxUtil_End();
    if (!pView->bUseCurrentMatrices) {
        GXSetProjectionv(aProjection);
        RenderView_SetGXViewport(aViewport);
        RenderState_SetCameraMatrices();
        RenderState_Flush();
    }
}

// Sends a vertex to the GPU, in the view's color.
static void RenderView_SendVertex(f32* pVert) {
    RenderView_GXPosition3f32(pVert[0], pVert[1], pVert[2]);
    RenderView_GXColor4u8(255.0f * gpRenderView->vColor[0], 255.0f * gpRenderView->vColor[1],
                          255.0f * gpRenderView->vColor[2], 255.0f * gpRenderView->vColor[3]);
}

// Sends a vertex with its own color (0..1 per channel).
static void RenderView_SendVertexColor(f32* pVert, f32* pColor) {
    RenderView_GXPosition3f32(pVert[0], pVert[1], pVert[2]);
    RenderView_GXColor4u8(255.0f * pColor[0], 255.0f * pColor[1], 255.0f * pColor[2], 255.0f * pColor[3]);
}

// Sends a textured vertex, in the view's color.
static void RenderView_SendVertexUV(f32* pVert, f32* pUV) {
    RenderView_GXPosition3f32(pVert[0], pVert[1], pVert[2]);
    RenderView_GXColor4u8(255.0f * gpRenderView->vColor[0], 255.0f * gpRenderView->vColor[1],
                          255.0f * gpRenderView->vColor[2], 255.0f * gpRenderView->vColor[3]);
    RenderView_GXTexCoord2f32(pUV[0], pUV[1]);
}

// Sends a textured vertex with its own color.
static void RenderView_SendVertexColorUV(f32* pVert, f32* pColor, f32* pUV) {
    RenderView_GXPosition3f32(pVert[0], pVert[1], pVert[2]);
    RenderView_GXColor4u8(255.0f * pColor[0], 255.0f * pColor[1], 255.0f * pColor[2], 255.0f * pColor[3]);
    RenderView_GXTexCoord2f32(pUV[0], pUV[1]);
}

void RenderView_SetFullViewport(void) {
    RenderView_SetViewport(0.0f, 0.0f, 1.0f, 1.0f);
}

void RenderView_SetViewport(f32 fLeft, f32 fTop, f32 fWidth, f32 fHeight) {
    ViewState* pView = gpRenderView;

    pView->fLeft = fLeft;
    pView->fTop = fTop;
    pView->fWidth = fWidth;
    pView->fHeight = fHeight;
    RenderView_UpdateViewport();
}

// Works out the viewport in pixels from its share of the screen, and puts the scale in the matrices.
void RenderView_UpdateViewport(void) {
    ViewState* pView = gpRenderView;

    pView->nLeft = pView->fLeft * pView->nScreenWidth;
    pView->nTop = pView->fTop * pView->nScreenHeight;
    pView->nWidth = pView->fWidth * pView->nScreenWidth;
    pView->nHeight = pView->fHeight * pView->nScreenHeight;
    pView->mView[0][0] = pView->fScaleX;
    pView->mView[1][1] = pView->fScaleY;
    LLMath_IdentifyMat(pView->mUnreadViewport);
    pView->mUnreadViewport[3][0] += pView->nLeft;
    pView->mUnreadViewport[3][1] += pView->nTop;
    pView->mUnreadViewport[0][0] = pView->nWidth * pView->fScaleX;
    pView->mUnreadViewport[1][1] = pView->nHeight * pView->fScaleY;
    pView->mUnreadViewport[2][2] = 0.0f;
}

void RenderView_SetScreenSize(int nWidth, int nHeight, f32 fUnreadX, f32 fUnreadY) {
    ViewState* pView = gpRenderView;

    pView->nScreenWidth = nWidth;
    pView->nScreenHeight = nHeight;
    pView->fUnreadX = fUnreadX;
    pView->fUnreadY = fUnreadY;
}

// Scales what is drawn from now on: with 1/512 and 1/448, positions are in pixels.
void RenderView_SetScale(f32 fX, f32 fY) {
    gpRenderView->fScaleX = fX;
    gpRenderView->fScaleY = fY;
    RenderView_UpdateViewport();
}

// Gives the renderer the current camera's matrices, with the view's x and z turned round.
void RenderState_SetCameraMatrices(void) {
    LLMath_CopyMat44(((Camera*)RC_spGetCurrentRenderCtx())->mModelToViewTransposed, gRenderState.mView);
    LLMath_CopyMat44(((Camera*)RC_spGetCurrentRenderCtx())->mViewToScreenTransposed,
                     gRenderState.mProjection);
    RenderView_NegateRow(gRenderState.mView[0], gRenderState.mView[0]);
    RenderView_NegateRow(gRenderState.mView[2], gRenderState.mView[2]);
    gRenderState.uChanged |= DS_CHANGED_MATRICES;
}

// Negates a matrix row, two floats at a time.
static asm void RenderView_NegateRow(register f32* pSrc, register f32* pDst) {
    nofralloc
    psq_l  f0, 0(pSrc), 0, 0
    psq_l  f1, 8(pSrc), 0, 0
    ps_neg f0, f0
    ps_neg f1, f1
    psq_st f0, 0(pDst), 0, 0
    psq_st f1, 8(pDst), 0, 0
    blr
}

// Sets GX's viewport from the six values GXGetViewportv gives.
static void RenderView_SetGXViewport(const f32* pViewport) {
    GXSetViewport(pViewport[0], pViewport[1], pViewport[2], pViewport[3], pViewport[4], pViewport[5]);
}

// A vertex's color, position and texture coordinates, sent straight to the GPU's command queue.
static void RenderView_GXColor4u8(u8 r, u8 g, u8 b, u8 a) {
    GXWGFifo.u8 = r;
    GXWGFifo.u8 = g;
    GXWGFifo.u8 = b;
    GXWGFifo.u8 = a;
}

static void RenderView_GXPosition3f32(f32 x, f32 y, f32 z) {
    GXWGFifo.f32 = x;
    GXWGFifo.f32 = y;
    GXWGFifo.f32 = z;
}

static void RenderView_GXTexCoord2f32(f32 s, f32 t) {
    GXWGFifo.f32 = s;
    GXWGFifo.f32 = t;
}
