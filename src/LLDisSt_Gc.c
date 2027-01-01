// LLDisSt_Gc.c: the display state. The DS_ and RenderState_ setters fill gRenderState, and
// RenderState_Apply sends what changed to the GPU before something is drawn. Also the pool of
// display lists UObject3D.c records such changes into.

#include "engine.h"
#include "camera.h"
#include "gx.h"
#include "llpict.h"
#include "unsorted/cull.h"

static void BufferPool_FreeAll(void);
static void RenderState_SetTexCoordGen(int nCoord, int nFunc, int nSrc, int nMtx);
static void RenderState_SetKColorAlpha(u8 nAlpha);

RenderState gRenderState;
BufferPool  gBufferPool;

BufferPool* gpBufferPool = &gBufferPool;

static void BufferPool_FreeAll(void) {
    BufferPoolBlock* pBlock;
    s32 i;

    gpBufferPool->nNext = 0;
    gpBufferPool->nUnreadCount = 0;
    pBlock = gpBufferPool->aBlocks;
    for (i = 0; i < BUFFERPOOL_NUM_BLOCKS; i++) {
        pBlock->nSize = 0;
        pBlock++;
    }
}

// The first free block, for UObject3D.c to record a display list into. It counts as used once its
// size is set.
BufferPoolBlock* BufferPool_GetFreeBlock(void) {
    BufferPoolBlock* pBlock;

    pBlock = &gpBufferPool->aBlocks[gpBufferPool->nNext];
    for (;;) {
        if (pBlock->nSize == 0) {
            break;
        }
        pBlock++;
        gpBufferPool->nNext++;
    }
    gpBufferPool->nUnreadCount++;
    return pBlock;
}

// Sets the depth and alpha tests, blending, fog, draw flags, clip mode and matrices to their
// starting values, with no bank texture and nothing marked as changed, and frees the display list
// pool.
void DS_vInitModule(void) {
    RenderState* const pState = &gRenderState;

    // fake match: mProjection, uChanged and uFlags go through the global, the rest through pState
    pState->eDepthCompare = DS_COMPARE_LEQUAL;
    pState->bDepthWrite = 1;
    pState->eAlphaCompare = DS_COMPARE_GEQUAL;
    pState->nAlphaRef = 100;
    pState->bAlphaTest = 0;
    pState->nBlendSrc = GX_BL_SRCALPHA;
    pState->nBlendDst = GX_BL_INVSRCALPHA;
    pState->nBlendMode = GX_BM_BLEND;
    pState->nConstantAlpha = 0xFF;
    pState->bConstantAlpha = 0;
    pState->uDrawFlags = DS_DRAW_TEXTURED | DS_DRAW_FOG | DS_DRAW_BLENDED;
    pState->nClipMode = GX_CLIP_ENABLE;
    pState->nFogType = GX_FOG_LIN;
    pState->fFogStart = 100.0f;
    pState->fFogEnd = 2048.0f;
    *(u32*)&pState->fogColor = 0xFFFFFFFF;
    LLMath_IdentifyMat(pState->mView);
    LLMath_IdentifyMat(gRenderState.mProjection);
    pState->pTexBank = NULL;
    pState->pTexEntry = NULL;
    gRenderState.uChanged = 0;
    gRenderState.uFlags = 0;
    GXSetCurrentMtx(GX_PNMTX0);
    BufferPool_FreeAll();
}

void DS_vCloseModule(void) {
}

// Sends the GPU every group of gRenderState that changed, then sets up the texture of the next draw.
// While draws go through the copied screen's alpha (GxUtil_IsAlphaMaskOn), the first stage reads it
// and the draw's own stages come after.
void RenderState_Apply(void) {
    f32 mNormal[3][4];
    Camera* pRenderCtx;
    int nStage;
    // the constants that turn a movie's YUV into RGB
    static const GXColorS10 yuvOffset = {-90, 0, -114, 135};
    static const GXColor yuvColor0 = {0x00, 0x00, 0xE2, 0x58};
    static const GXColor yuvColor1 = {0xB3, 0x00, 0x00, 0xB6};
    static const GXColor yuvColor2 = {0xFF, 0x00, 0xFF, 0x00};

    nStage = 0;
    if (gRenderState.uChanged != 0) {
        if ((gRenderState.uChanged & DS_CHANGED_ZBUFFER_MODE)
            || (gRenderState.uChanged & DS_CHANGED_ZBUFFER_UPDATE)) {
            GXSetZMode(gRenderState.eDepthCompare != DS_COMPARE_ALWAYS, gRenderState.eDepthCompare,
                       gRenderState.bDepthWrite);
        }
        if (gRenderState.uChanged & DS_CHANGED_BLEND) {
            if (gRenderState.nBlendSrc == GX_BL_ONE) {
                gRenderState.nBlendMode = GX_BM_SUBTRACT;
            }
            GXSetBlendMode(gRenderState.nBlendMode, gRenderState.nBlendSrc, gRenderState.nBlendDst,
                           GX_LO_CLEAR);
        }
        if (gRenderState.uChanged & DS_CHANGED_CONSTANT_ALPHA) {
            RenderState_SetConstantAlphaActive(gRenderState.bConstantAlpha);
            if (gRenderState.bConstantAlpha != 0) {
                RenderState_SetKColorAlpha(gRenderState.nConstantAlpha);
            } else {
                RenderState_SetKColorAlpha(0xFF);
            }
        }
        // With the alpha test on, depth is tested after texturing, so that the pixels the test drops
        // leave no depth.
        if (gRenderState.uChanged & DS_CHANGED_ALPHA_TEST_MODE) {
            if (gRenderState.bAlphaTest == 0) {
                GXSetZCompLoc(1);
                GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
            } else {
                GXSetZCompLoc(0);
                GXSetAlphaCompare(gRenderState.eAlphaCompare, gRenderState.nAlphaRef, GX_AOP_AND,
                                  GX_ALWAYS, 0);
            }
        }
        if (gRenderState.uChanged & DS_CHANGED_DRAW_FLAGS) {
            // Untextured: one stage of the vertex color.
            if (!(gRenderState.uDrawFlags & DS_DRAW_TEXTURED)) {
                if (GxUtil_IsAlphaMaskOn()) {
                    GXSetNumTexGens(1);
                    GXSetNumTevStages(2);
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevOrder(GX_TEVSTAGE1, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
                    GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
                    GXSetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_APREV, GX_CA_RASA, GX_CA_ZERO);
                    GXSetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                } else {
                    GXSetNumTexGens(0);
                    GXSetNumTevStages(1);
                    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
                    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
                    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA);
                    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                }
            }
            gRenderState.uChanged |= DS_CHANGED_FOG;
            if (!(gRenderState.uDrawFlags & DS_DRAW_BLENDED)) {
                gRenderState.nBlendMode = GX_BM_NONE;
                GXSetBlendMode(GX_BM_NONE, gRenderState.nBlendSrc, gRenderState.nBlendDst, GX_LO_CLEAR);
            } else if (gRenderState.nBlendMode == GX_BM_NONE ||
                       (gRenderState.nBlendMode == GX_BM_SUBTRACT && gRenderState.nBlendSrc != GX_BL_ONE)) {
                gRenderState.nBlendMode = GX_BM_BLEND;
                GXSetBlendMode(GX_BM_BLEND, gRenderState.nBlendSrc, gRenderState.nBlendDst, GX_LO_CLEAR);
            }
        }
        if (gRenderState.uChanged & DS_CHANGED_CLIP_MODE) {
            GXSetClipMode(gRenderState.nClipMode);
        }
        if (gRenderState.uChanged & DS_CHANGED_FOG) {
            GXSetFog((gRenderState.uDrawFlags & DS_DRAW_FOG) ? gRenderState.nFogType : GX_FOG_NONE,
                     gRenderState.fFogStart, gRenderState.fFogEnd, gRenderState.fNearZ,
                     gRenderState.fFarZ, gRenderState.fogColor);
        }
        if (gRenderState.uChanged & DS_CHANGED_MATRICES) {
            pRenderCtx = RC_spGetCurrentRenderCtx();
            GXLoadPosMtxImm(gRenderState.mView, GX_PNMTX0);
            PSMTXInvXpose(gRenderState.mView, mNormal);
            GXLoadNrmMtxImm(mNormal, GX_PNMTX0);
            if (CA_GetCameraType(pRenderCtx->pLens) == CA_PROJECTION_PERSPECTIVE) {
                GXSetProjection(gRenderState.mProjection, GX_PERSPECTIVE);
            } else {
                GXSetProjection(gRenderState.mProjection, GX_ORTHOGRAPHIC);
            }
        }
        if (gRenderState.uChanged & DS_CHANGED_SCISSOR) {
            GXSetScissor(gRenderState.nScissorLeft, gRenderState.nScissorTop,
                         gRenderState.nScissorRight - gRenderState.nScissorLeft + 1,
                         gRenderState.nScissorBottom - gRenderState.nScissorTop + 1);
        }
        if (gRenderState.uChanged & DS_CHANGED_VIEWPORT) {
            GXSetViewport(gRenderState.fViewportLeft, gRenderState.fViewportTop,
                          gRenderState.fViewportWidth, gRenderState.fViewportHeight,
                          gRenderState.fViewportNear, gRenderState.fViewportFar);
        }
        if (gRenderState.uChanged & DS_CHANGED_SURFACE) {
            RenderSurface_Select(gRenderState.nSurface, gRenderState.nSurfaceWidth,
                                 gRenderState.nSurfaceHeight, gRenderState.nSurfaceField,
                                 gRenderState.uSurfaceWrites, gRenderState.nSurfacePixelFormat);
        }
        gRenderState.uChanged = 0;
    }

    if (gRenderState.uFlags != 0) {
        if ((gRenderState.uFlags & DS_TEXTURE_BANK) && (gRenderState.uDrawFlags & DS_DRAW_TEXTURED)) {
            TX_vSetupTexture(gRenderState.pTexBank, gRenderState.pTexEntry);
        }
        if (gRenderState.uFlags & DS_TEXTURE_SINGLE) {
            if (GxUtil_IsAlphaMaskOn()) {
                nStage = 1;
                GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
            }
            GXSetNumTexGens(1);
            GXSetTevOrder(nStage, GX_TEXCOORD0, nStage, GX_COLOR0A0);
            if (GxUtil_IsAlphaMaskOn()) {
                if (*gpConstantAlphaActive != 0) {
                    GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_APREV, GX_CA_ZERO);
                    GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                } else {
                    GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_APREV, GX_CA_ZERO);
                    GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                }
            } else if (*gpConstantAlphaActive != 0) {
                GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_ZERO);
                GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
            } else {
                GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
                GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
            }
            if (gRenderState.pTexture->bPalette) {
                GXLoadTlut(&gRenderState.pTexture->tlut, nStage);
            }
            GXLoadTexObj(&gRenderState.pTexture->tex, nStage);
            GXSetNumTevStages(nStage + 1);
        }
        // A movie's picture: four stages turn its Y, U and V planes into RGB.
        if ((gRenderState.uFlags & DS_TEXTURE_PICTURE) && gRenderState.pPicture != NULL) {
            if (GxUtil_IsAlphaMaskOn()) {
                nStage++;
                GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
            }
            GXLoadTexObj(&gRenderState.pPicture->aTex[0], GX_TEXMAP0);
            GXLoadTexObj(&gRenderState.pPicture->aTex[2], GX_TEXMAP1);
            GXLoadTexObj(&gRenderState.pPicture->aTex[1], GX_TEXMAP2);
            GXSetNumTexGens(nStage + 2);
            RenderState_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
            RenderState_SetTexCoordGen(GX_TEXCOORD1, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
            GXSetNumTevStages(nStage + 4);
            GXSetTevOrder(nStage, GX_TEXCOORD1, GX_TEXMAP2, GX_COLOR_NULL);
            GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_KONST, GX_CC_C0);
            GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 0, GX_TEVPREV);
            GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_A0);
            GXSetTevAlphaOp(nStage, GX_TEV_SUB, GX_TB_ZERO, GX_CS_SCALE_1, 0, GX_TEVPREV);
            GXSetTevKColorSel(nStage, GX_TEV_KCSEL_K0);
            GXSetTevKAlphaSel(nStage, GX_TEV_KASEL_K0_A);
            GXSetTevSwapMode(nStage, GX_TEV_SWAP0, GX_TEV_SWAP0);
            GXSetTevOrder(nStage + 1, GX_TEXCOORD1, GX_TEXMAP1, GX_COLOR_NULL);
            GXSetTevColorIn(nStage + 1, GX_CC_ZERO, GX_CC_TEXC, GX_CC_KONST, GX_CC_CPREV);
            GXSetTevColorOp(nStage + 1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 0, GX_TEVPREV);
            GXSetTevAlphaIn(nStage + 1, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_APREV);
            GXSetTevAlphaOp(nStage + 1, GX_TEV_SUB, GX_TB_ZERO, GX_CS_SCALE_1, 0, GX_TEVPREV);
            GXSetTevKColorSel(nStage + 1, GX_TEV_KCSEL_K1);
            GXSetTevKAlphaSel(nStage + 1, GX_TEV_KASEL_K1_A);
            GXSetTevSwapMode(nStage + 1, GX_TEV_SWAP0, GX_TEV_SWAP0);
            GXSetTevOrder(nStage + 2, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR_NULL);
            GXSetTevColorIn(nStage + 2, GX_CC_ZERO, GX_CC_TEXC, GX_CC_ONE, GX_CC_CPREV);
            GXSetTevColorOp(nStage + 2, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
            GXSetTevAlphaIn(nStage + 2, GX_CA_TEXA, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
            GXSetTevAlphaOp(nStage + 2, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
            GXSetTevSwapMode(nStage + 2, GX_TEV_SWAP0, GX_TEV_SWAP0);
            GXSetTevOrder(nStage + 3, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR_NULL);
            GXSetTevColorIn(nStage + 3, GX_CC_APREV, GX_CC_CPREV, GX_CC_KONST, GX_CC_ZERO);
            GXSetTevColorOp(nStage + 3, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
            GXSetTevAlphaIn(nStage + 3, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_KONST);
            GXSetTevAlphaOp(nStage + 3, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
            GXSetTevSwapMode(nStage + 3, GX_TEV_SWAP0, GX_TEV_SWAP0);
            GXSetTevKColorSel(nStage + 3, GX_TEV_KCSEL_K2);
            GXSetTevColorS10(GX_TEVREG0, yuvOffset);
            GXSetTevKColor(GX_KCOLOR0, yuvColor0);
            GXSetTevKColor(GX_KCOLOR1, yuvColor1);
            GXSetTevKColor(GX_KCOLOR2, yuvColor2);
            GXSetTevSwapModeTable(GX_TEV_SWAP0, GX_CH_RED, GX_CH_GREEN, GX_CH_BLUE, GX_CH_ALPHA);
        }
        gRenderState.uFlags = 0;
    }
}

// As the SDK's GXSetTexCoordGen: texture coordinate nCoord comes from nSrc through function nFunc
// and matrix nMtx.
static void RenderState_SetTexCoordGen(int nCoord, int nFunc, int nSrc, int nMtx) {
    GXSetTexCoordGen2(nCoord, nFunc, nSrc, nMtx, 0, GX_PTIDENTITY);
}

void* RC_spGetCurrentRenderCtx(void) {
    return *gppCurrentRenderCtx;
}

// Sets the alpha of the constant color the stages take a draw's alpha from.
static void RenderState_SetKColorAlpha(u8 nAlpha) {
    GXColor color;

    color.a = nAlpha;
    GXSetTevKColor(GX_KCOLOR0, color);
}

// Tells every later stage set-up whether to take its alpha from the constant color or the vertex.
void RenderState_SetConstantAlphaActive(u8 bActive) {
    *gpConstantAlphaActive = bActive;
}
