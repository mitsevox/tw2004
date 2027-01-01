// GoShaderObject_Glows_Gc.c: the glows' shapes (a display list per ring or star, built when the
// type starts) and the hooks of SD_TYPE_GLOWS, which draw a list of glows.

#include "glows.h"
#include "gx.h"
#include "core/startup.h"
#include "unsorted/cull.h"
#include "shaderdata.h"

static GlowStripList gGlowStrips;

// The matrices a strip's vertices move with: one scales to radius0, the other to radius1.
#define GLOW_MTX_RADIUS0 GX_PNMTX0
#define GLOW_MTX_RADIUS1 GX_PNMTX1

static void _AddVertexPair(f32* v);
static GlowStripT* _StartGlowStrip(int glowDefIndex, int nbVertices);
static void _EndGlowStrip(GlowStripT* pStrip);
static void _CreateRing(int glowIndex, int nbSegments);
static void _CreateStarSmooth(int glowIndex, int nbDoubleBranches);
static void _CreateGlowStrips(void);
static void _RenderGlow(TGlowDef* pGD, const f32* centerInCameraRef);
static void _RenderGlows(TGlowRenderList* pGlowList, f32 (*pMtx)[4], int iNoZtest);
static void Glows_GXColor4u8(u8 r, u8 g, u8 b, u8 a);
static void Glows_GXPosition3f32(f32 x, f32 y, f32 z);
static void Glows_GXMatrixIndex1u8(u8 nMtx);

// Two vertices at v, the glow's two edges: the one at radius1 in white, which _RenderGlows turns
// into rgba1, and the one at radius0 in transparent black, which becomes rgba0.
static void _AddVertexPair(f32* v) {
    Glows_GXMatrixIndex1u8(GLOW_MTX_RADIUS1);
    Glows_GXPosition3f32(v[0], v[1], v[2]);
    Glows_GXColor4u8(255, 255, 255, 255);
    Glows_GXMatrixIndex1u8(GLOW_MTX_RADIUS0);
    Glows_GXPosition3f32(v[0], v[1], v[2]);
    Glows_GXColor4u8(0, 0, 0, 0);
}

// Starts shape glowDefIndex's display list, with room for nbVertices vertices of 32 bytes and 1 KB more.
static GlowStripT* _StartGlowStrip(int glowDefIndex, int nbVertices) {
    u32 uSize;
    void* pList;

    uSize = ((nbVertices * 32 + 31) & ~31) + 0x400;
    pList = Circular_MemAllocFunc(uSize, MEMTYPE_HIGH, 32, "GoShaderObject_Glows_Gc.c", 134);
    DCInvalidateRange(pList, uSize);
    GXBeginDisplayList(pList, uSize);
    GXResetWriteGatherPipe();
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_PNMTXIDX, GX_DIRECT);
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GXInvalidateVtxCache();
    gGlowStrips.aStrips[glowDefIndex].pList = pList;
    return &gGlowStrips.aStrips[glowDefIndex];
}

// Ends pStrip's display list and keeps a copy of just its size.
static void _EndGlowStrip(GlowStripT* pStrip) {
    void* pCopy;
    u32 uSize;

    uSize = GXEndDisplayList();
    pCopy = Circular_MemAllocFunc(uSize, MEMTYPE_LOW, 32, "GoShaderObject_Glows_Gc.c", 159);
    Mem_cpy(pCopy, pStrip->pList, uSize);
    DCFlushRange(pCopy, uSize);
    Circular_MemFreeFunc(pStrip->pList);
    pStrip->pList = pCopy;
    pStrip->nSize = uSize;
    gGlowStrips.nCount++;
}

// Shape glowIndex as a ring of nbSegments sides around the unit circle: a strip with two vertices at
// each point (_AddVertexPair), starting and ending at (1, 0, 0).
static void _CreateRing(int glowIndex, int nbSegments) {
    int nVerts;
    GlowStripT* pStrip;
    int i;
    f32 angle;
    f32 v[4];                                   // the fourth is not used
    f32 vFirst[4];

    nVerts = (nbSegments + 1) * 2;
    pStrip = _StartGlowStrip(glowIndex, nVerts);
    GxUtil_Begin(GX_TRIANGLESTRIP, GX_VTXFMT4, nVerts);
    vFirst[0] = 1.0f;
    vFirst[1] = 0.0f;
    vFirst[2] = 0.0f;
    _AddVertexPair(vFirst);
    for (i = 1; i < nbSegments; i++) {
        angle = (2.0f * PI) * ((f32)i / (f32)nbSegments);
        v[0] = cosf(angle);
        v[1] = sinf(angle);
        v[2] = 0.0f;
        _AddVertexPair(v);
    }
    _AddVertexPair(vFirst);
    GxUtil_End();
    _EndGlowStrip(pStrip);
}

// Shape glowIndex as a star of nbDoubleBranches thin two-pointed diamonds crossed at the center,
// each turned a further pi / nbDoubleBranches: a strip per diamond, through five points a quarter
// turn apart, alternately on the unit circle and at 1/32 of it.
static void _CreateStarSmooth(int glowIndex, int nbDoubleBranches) {
    GlowStripT* pStrip;
    int i;
    int j;
    f32 scale;
    f32 angle;
    f32 angleBase;
    f32 v[4];                                   // the fourth is not used

    pStrip = _StartGlowStrip(glowIndex, nbDoubleBranches * 14);
    for (i = 0; i < nbDoubleBranches; i++) {
        angleBase = PI / (f32)nbDoubleBranches * (f32)i + PI / 2.0f;
        GxUtil_Begin(GX_TRIANGLESTRIP, GX_VTXFMT4, 10);
        for (j = 0; j <= 4; j++) {
            angle = PI / 2.0f * (f32)j + angleBase;
            if (j & 1) {
                scale = 0.03125f;
            } else {
                scale = 1.0f;
            }
            v[0] = scale * cosf(angle);
            v[1] = scale * sinf(angle);
            v[2] = 0.0f;
            _AddVertexPair(v);
        }
        GxUtil_End();
    }
    _EndGlowStrip(pStrip);
}

static void _CreateGlowStrips(void) {
    _CreateRing(GLOW_RING_3, 3);
    _CreateRing(GLOW_RING_4, 4);
    _CreateRing(GLOW_RING_5, 5);
    _CreateRing(GLOW_RING_6, 6);
    _CreateRing(GLOW_RING_8, 8);
    _CreateRing(GLOW_RING_10, 10);
    _CreateRing(GLOW_RING_16, 16);
    _CreateRing(GLOW_RING_24, 24);
    _CreateRing(GLOW_RING_32, 32);
    _CreateStarSmooth(GLOW_STAR_1, 1);
    _CreateStarSmooth(GLOW_STAR_2, 2);
    _CreateStarSmooth(GLOW_STAR_3, 3);
    _CreateStarSmooth(GLOW_STAR_4, 4);
}

// Draws a queued glow with its center at centerInCameraRef, in the camera's space: its shape's display
// list, one edge scaled to each radius by a matrix of its own, both turned by its roll.
static void _RenderGlow(TGlowDef* pGD, const f32* centerInCameraRef) {
    f32 sinR;
    f32 cosR;
    f32 fRadius1;
    f32 fRadius0;
    f32 x;
    f32 y;
    f32 z;
    f32 mRadius0[3][4];
    f32 mRadius1[3][4];
    GXColor color;

    if (!(pGD->glowType & GLOW_NOT_DRAWN)) {
        if (0.0f != pGD->roll) {
            sinR = sinf(pGD->roll);
            cosR = cosf(pGD->roll);
        } else {
            sinR = 0.0f;
            cosR = 1.0f;
        }
        fRadius0 = pGD->radius0;
        fRadius1 = pGD->radius1;
        x = -centerInCameraRef[0];
        y = centerInCameraRef[1];
        z = -centerInCameraRef[2];
        mRadius0[0][0] = -fRadius0 * cosR;
        mRadius0[0][1] = fRadius0 * sinR;
        mRadius0[0][2] = 0.0f;
        mRadius0[0][3] = x;
        mRadius0[1][0] = fRadius0 * sinR;
        mRadius0[1][1] = fRadius0 * cosR;
        mRadius0[1][2] = 0.0f;
        mRadius0[1][3] = y;
        mRadius0[2][0] = 0.0f;
        mRadius0[2][1] = 0.0f;
        mRadius0[2][2] = -1.0f;
        mRadius0[2][3] = z;
        mRadius1[0][0] = -fRadius1 * cosR;
        mRadius1[0][1] = fRadius1 * sinR;
        mRadius1[0][2] = 0.0f;
        mRadius1[0][3] = x;
        mRadius1[1][0] = fRadius1 * sinR;
        mRadius1[1][1] = fRadius1 * cosR;
        mRadius1[1][2] = 0.0f;
        mRadius1[1][3] = y;
        mRadius1[2][0] = 0.0f;
        mRadius1[2][1] = 0.0f;
        mRadius1[2][2] = -1.0f;
        mRadius1[2][3] = z;
        GXLoadPosMtxImm(mRadius0, GLOW_MTX_RADIUS0);
        GXLoadPosMtxImm(mRadius1, GLOW_MTX_RADIUS1);
        color.r = pGD->rgba0;
        color.g = pGD->rgba0 >> 8;
        color.b = pGD->rgba0 >> 16;
        color.a = pGD->rgba0 >> 24;
        GXSetTevColor(GX_TEVREG0, color);
        color.r = pGD->rgba1;
        color.g = pGD->rgba1 >> 8;
        color.b = pGD->rgba1 >> 16;
        color.a = pGD->rgba1 >> 24;
        GXSetTevColor(GX_TEVREG1, color);
        if (pGD->noZtest) {
            GXSetZMode(0, GX_ALWAYS, 0);
        } else {
            GXSetZMode(1, GX_LEQUAL, 1);
        }
        SD_CallDisplayList(gGlowStrips.aStrips[pGD->glowType].pList,
                           gGlowStrips.aStrips[pGD->glowType].nSize);
    }
}

// Draws pGlowList's glows whose noZtest is iNoZtest and which pMtx, the world-to-camera matrix, puts in
// front of the camera. A black vertex becomes rgba0 and a white one rgba1, both with twice the alpha.
static void _RenderGlows(TGlowRenderList* pGlowList, f32 (*pMtx)[4], int iNoZtest) {
    TGlowDef* pGD;
    int i;
    Vec4 centerInCameraRef;

    RC_spGetCurrentRenderCtx();
    GXSetClipMode(GX_CLIP_ENABLE);
    GXSetChanCtrl(GX_COLOR0A0, 0, GX_SRC_REG, GX_SRC_VTX, 0, GX_DF_NONE, GX_AF_NONE);
    GXSetNumTevStages(1);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_C0, GX_CC_C1, GX_CC_RASC, GX_CC_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_A0, GX_CA_A1, GX_CA_RASA, GX_CA_ZERO);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
    pGD = pGlowList->aGlows;
    for (i = 0; i < pGlowList->nCount; i++) {
        if (!(pGD->noZtest ^ iNoZtest)) {
            centerInCameraRef.x = pGD->center[0];
            centerInCameraRef.y = pGD->center[1];
            centerInCameraRef.z = pGD->center[2];
            centerInCameraRef.w = 1.0f;
            LLMath_mat44fltMultiply(pMtx, &centerInCameraRef, &centerInCameraRef);
            if (centerInCameraRef.z > 0.0f) {
                _RenderGlow(pGD, &centerInCameraRef.x);
            }
        }
        pGD++;
    }
}

void GlowsRenderData_InitModule(void) {
    s32 i;

    gGlowStrips.nCount = 0;
    for (i = 0; i < GLOW_NUM_SHAPES; i++) {
        gGlowStrips.aStrips[i].pList = NULL;
    }
    _CreateGlowStrips();
}

// Frees the shapes' display lists. The pointers are left as they were.
void GlowsRenderData_CloseModule(void) {
    int i;

    for (i = 0; i < GLOW_NUM_SHAPES; i++) {
        if (gGlowStrips.aStrips[i].pList != NULL) {
            Circular_MemFreeFunc(gGlowStrips.aStrips[i].pList);
            gGlowStrips.nCount--;
        }
    }
}

void SD_vShaderObject_Glows_Dynamic_Init(GlowObject* pObj, const void* pDesc) {
}

void SD_vShaderObject_Glows_Dynamic_Close(GlowObject* pObj) {
}

void SD_vShaderObject_Glows_Dynamic_Render(GlowObject* pObj) {
    _RenderGlows(pObj->desc.pList, pObj->desc.pMtx, !pObj->desc.bZTest);
}

void SD_vShaderObject_Glows_Dynamic_Refresh(GlowObject* pObj, GlowDrawDesc* pDesc) {
    pObj->desc.pList = pDesc->pList;
    pObj->desc.bZTest = pDesc->bZTest;
    pObj->desc.pMtx = pDesc->pMtx;
}

// The SDK's GXColor4u8, GXPosition3f32 and GXMatrixIndex1u8, compiled out of line: each writes one
// part of a vertex.
static void Glows_GXColor4u8(u8 r, u8 g, u8 b, u8 a) {
    GXWGFifo.u8 = r;
    GXWGFifo.u8 = g;
    GXWGFifo.u8 = b;
    GXWGFifo.u8 = a;
}

static void Glows_GXPosition3f32(f32 x, f32 y, f32 z) {
    GXWGFifo.f32 = x;
    GXWGFifo.f32 = y;
    GXWGFifo.f32 = z;
}

static void Glows_GXMatrixIndex1u8(u8 nMtx) {
    GXWGFifo.u8 = nMtx;
}
