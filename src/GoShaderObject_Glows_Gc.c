// GoShaderObject_Glows_Gc.c: the glows' shapes (a display list per ring or star, built when the
// type starts) and the drawing of the queued glows.

#include "glows.h"
#include "gx.h"
#include "core/startup.h"
#include "unsorted/cull.h"
#include "terrain.h"
#include "shaderdata.h"

TGlowRenderList gGlowLists[NUM_GLOW_LISTS];
static ShaderObject gGlowShaderObject;
static GlowStripListT gGlowStrips;
TGlowRenderList* gpCurrentGlowList;

// The matrices a strip's vertices move with: one scales to radius0, the other to radius1.
#define GLOW_MTX_RADIUS0 GX_PNMTX0
#define GLOW_MTX_RADIUS1 GX_PNMTX1

static void _AddVertexPair(f32* pPos);
static GlowStripT* _StartGlowStrip(int nGlow, int nVerts);
static void _EndGlowStrip(GlowStripT* pStrip);
static void _CreateRing(int glowIndex, int nbSegments);
static void _CreateStarSmooth(int glowIndex, int nbDoubleBranches);
static void _CreateGlowStrips(void);
static void _RenderGlow(TGlowDef* pGlow, const f32* pPos);
static void _RenderGlows(TGlowRenderList* pList, f32 (*pMtx)[4], int bOnTop);
static void Glows_GXColor4u8(u8 r, u8 g, u8 b, u8 a);
static void Glows_GXPosition3f32(f32 x, f32 y, f32 z);
static void Glows_GXMatrixIndex1u8(u8 nMtx);

// Two vertices at pPos, the glow's two edges: the one at radius1 in white, which _RenderGlows turns
// into rgba1, and the one at radius0 in transparent black, which becomes rgba0.
static void _AddVertexPair(f32* pPos) {
    Glows_GXMatrixIndex1u8(GLOW_MTX_RADIUS1);
    Glows_GXPosition3f32(pPos[0], pPos[1], pPos[2]);
    Glows_GXColor4u8(255, 255, 255, 255);
    Glows_GXMatrixIndex1u8(GLOW_MTX_RADIUS0);
    Glows_GXPosition3f32(pPos[0], pPos[1], pPos[2]);
    Glows_GXColor4u8(0, 0, 0, 0);
}

// Starts glow nGlow's display list, with room for nVerts vertices of 32 bytes and 1 KB more.
static GlowStripT* _StartGlowStrip(int nGlow, int nVerts) {
    u32 uSize;
    void* pList;

    uSize = ((nVerts * 32 + 31) & ~31) + 0x400;
    pList = Circular_MemAllocFunc(uSize, MEMTYPE_HIGH, 32, "GoShaderObject_Glows_Gc.c", 134);
    DCInvalidateRange(pList, uSize);
    GXBeginDisplayList(pList, uSize);
    GXResetWriteGatherPipe();
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_PNMTXIDX, GX_DIRECT);
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GXInvalidateVtxCache();
    gGlowStrips.aStrips[nGlow].pList = pList;
    return &gGlowStrips.aStrips[nGlow];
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

// Glow glowIndex as a ring of nbSegments sides around the unit circle: a strip with two vertices at
// each point (_AddVertexPair), starting and ending at (1, 0, 0).
static void _CreateRing(int glowIndex, int nbSegments) {
    int nVerts;
    GlowStripT* pStrip;
    int i;
    f32 fAngle;
    f32 vRim[4];                                // the fourth is not used
    f32 vStart[4];

    nVerts = (nbSegments + 1) * 2;
    pStrip = _StartGlowStrip(glowIndex, nVerts);
    GxUtil_Begin(GX_TRIANGLESTRIP, GX_VTXFMT4, nVerts);
    vStart[0] = 1.0f;
    vStart[1] = 0.0f;
    vStart[2] = 0.0f;
    _AddVertexPair(vStart);
    for (i = 1; i < nbSegments; i++) {
        fAngle = (2.0f * PI) * ((f32)i / (f32)nbSegments);
        vRim[0] = cosf(fAngle);
        vRim[1] = sinf(fAngle);
        vRim[2] = 0.0f;
        _AddVertexPair(vRim);
    }
    _AddVertexPair(vStart);
    GxUtil_End();
    _EndGlowStrip(pStrip);
}

// Glow glowIndex as a star of nbDoubleBranches thin two-pointed diamonds crossed at the center,
// each turned a further pi / nbDoubleBranches: a strip per diamond, through five points a quarter
// turn apart, alternately on the unit circle and at 1/32 of it.
static void _CreateStarSmooth(int glowIndex, int nbDoubleBranches) {
    GlowStripT* pStrip;
    int i;
    int j;
    f32 fRadius;
    f32 fAngle;
    f32 fBase;
    f32 vPoint[4];                              // the fourth is not used

    pStrip = _StartGlowStrip(glowIndex, nbDoubleBranches * 14);
    for (i = 0; i < nbDoubleBranches; i++) {
        fBase = PI / (f32)nbDoubleBranches * (f32)i + PI / 2.0f;
        GxUtil_Begin(GX_TRIANGLESTRIP, GX_VTXFMT4, 10);
        for (j = 0; j <= 4; j++) {
            fAngle = PI / 2.0f * (f32)j + fBase;
            if (j & 1) {
                fRadius = 0.03125f;
            } else {
                fRadius = 1.0f;
            }
            vPoint[0] = fRadius * cosf(fAngle);
            vPoint[1] = fRadius * sinf(fAngle);
            vPoint[2] = 0.0f;
            _AddVertexPair(vPoint);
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

// Draws a queued glow at pPos (in view space): its shape's display list, one edge scaled to each
// radius by a matrix of its own, both turned by its roll.
static void _RenderGlow(TGlowDef* pGlow, const f32* pPos) {
    f32 fSin;
    f32 fCos;
    f32 fRadius1;
    f32 fRadius0;
    f32 x;
    f32 y;
    f32 z;
    f32 mRadius0[3][4];
    f32 mRadius1[3][4];
    GXColor color;

    if (!(pGlow->glowType & GLOW_NOT_DRAWN)) {
        if (0.0f != pGlow->roll) {
            fSin = sinf(pGlow->roll);
            fCos = cosf(pGlow->roll);
        } else {
            fSin = 0.0f;
            fCos = 1.0f;
        }
        fRadius0 = pGlow->radius0;
        fRadius1 = pGlow->radius1;
        x = -pPos[0];
        y = pPos[1];
        z = -pPos[2];
        mRadius0[0][0] = -fRadius0 * fCos;
        mRadius0[0][1] = fRadius0 * fSin;
        mRadius0[0][2] = 0.0f;
        mRadius0[0][3] = x;
        mRadius0[1][0] = fRadius0 * fSin;
        mRadius0[1][1] = fRadius0 * fCos;
        mRadius0[1][2] = 0.0f;
        mRadius0[1][3] = y;
        mRadius0[2][0] = 0.0f;
        mRadius0[2][1] = 0.0f;
        mRadius0[2][2] = -1.0f;
        mRadius0[2][3] = z;
        mRadius1[0][0] = -fRadius1 * fCos;
        mRadius1[0][1] = fRadius1 * fSin;
        mRadius1[0][2] = 0.0f;
        mRadius1[0][3] = x;
        mRadius1[1][0] = fRadius1 * fSin;
        mRadius1[1][1] = fRadius1 * fCos;
        mRadius1[1][2] = 0.0f;
        mRadius1[1][3] = y;
        mRadius1[2][0] = 0.0f;
        mRadius1[2][1] = 0.0f;
        mRadius1[2][2] = -1.0f;
        mRadius1[2][3] = z;
        GXLoadPosMtxImm(mRadius0, GLOW_MTX_RADIUS0);
        GXLoadPosMtxImm(mRadius1, GLOW_MTX_RADIUS1);
        color.r = pGlow->rgba0;
        color.g = pGlow->rgba0 >> 8;
        color.b = pGlow->rgba0 >> 16;
        color.a = pGlow->rgba0 >> 24;
        GXSetTevColor(GX_TEVREG0, color);
        color.r = pGlow->rgba1;
        color.g = pGlow->rgba1 >> 8;
        color.b = pGlow->rgba1 >> 16;
        color.a = pGlow->rgba1 >> 24;
        GXSetTevColor(GX_TEVREG1, color);
        if (pGlow->noZtest) {
            GXSetZMode(0, GX_ALWAYS, 0);
        } else {
            GXSetZMode(1, GX_LEQUAL, 1);
        }
        SD_CallDisplayList(gGlowStrips.aStrips[pGlow->glowType].pList,
                           gGlowStrips.aStrips[pGlow->glowType].nSize);
    }
}

// Draws pList's glows whose noZtest is bOnTop and which pMtx, the world-to-camera matrix, puts in
// front of the camera. Each vertex's color runs from rgba0 (black) to rgba1 (white).
static void _RenderGlows(TGlowRenderList* pList, f32 (*pMtx)[4], int bOnTop) {
    TGlowDef* pGlow;
    int i;
    Vec4 v;

    RC_spGetCurrentRenderCtx();
    GXSetClipMode(GX_CLIP_ENABLE);
    GXSetChanCtrl(GX_COLOR0A0, 0, GX_SRC_REG, GX_SRC_VTX, 0, GX_DF_NONE, GX_AF_NONE);
    GXSetNumTevStages(1);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_C0, GX_CC_C1, GX_CC_RASC, GX_CC_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_A0, GX_CA_A1, GX_CA_RASA, GX_CA_ZERO);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
    pGlow = pList->aGlows;
    for (i = 0; i < pList->nCount; i++) {
        if (!(pGlow->noZtest ^ bOnTop)) {
            v.x = pGlow->center[0];
            v.y = pGlow->center[1];
            v.z = pGlow->center[2];
            v.w = 1.0f;
            LLMath_mat44fltMultiply(pMtx, &v, &v);
            if (v.z > 0.0f) {
                _RenderGlow(pGlow, &v.x);
            }
        }
        pGlow++;
    }
}

void GlowsRenderData_InitModule(void) {
    s32 i;

    gGlowStrips.nCount = 0;
    for (i = 0; i < NUM_GLOWS; i++) {
        gGlowStrips.aStrips[i].pList = NULL;
    }
    _CreateGlowStrips();
}

// Frees the shapes' display lists. The pointers are left as they were.
void GlowsRenderData_CloseModule(void) {
    int i;

    for (i = 0; i < NUM_GLOWS; i++) {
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

// The SDK's GXColor4u8, GXPosition3f32 and GXMatrixIndex1u8 inlines compiled out of line: each
// writes one part of a vertex.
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

void ColGlow_InitModule(void) {
    SD_InitShaderObject(&gGlowShaderObject, SD_TYPE_GLOWS, NULL);
    gpCurrentGlowList = NULL;
}

void ColGlow_CloseModule(void) {
    SD_FreeShaderObject(&gGlowShaderObject);
}

// Draws the queued glows in two passes, the depth-tested ones and then those over everything,
// and puts the camera's identity model matrix back.
void ColGlow_RenderAllGlowInCurrentList(void) {
    GlowDrawDesc desc;
    Camera* pCamera = RC_spGetCurrentRenderCtx();
    CA_SCamera* pLens = RC_spGetRenderCtxCamera(pCamera);
    f32 (*pMtx)[4];

    if (gpCurrentGlowList != NULL && gpCurrentGlowList->nCount > 0) {
        pMtx = pLens->mWorldToView;
        RC_vSetRenderCtxTransformationMatrix(pCamera, pLens->mViewToWorld);
        RenderState_SetViewport(RC_spGetCurrentRenderCtx());
        RenderState_SetCameraMatrices();
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_ONE);
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        DS_vEnableZBufferUpdate(0);
        RenderState_SetDrawFlags(DS_DRAW_BLENDED);
        DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
        RenderState_Flush();
        desc.pList = gpCurrentGlowList;
        desc.bZTest = 1;
        desc.pMtx = pMtx;
        SD_FillShaderObject(&gGlowShaderObject, &desc, 1);
        SD_DrawShaderObject(&gGlowShaderObject);
        DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
        RenderState_Flush();
        desc.pList = gpCurrentGlowList;
        desc.bZTest = 0;
        desc.pMtx = pMtx;
        SD_FillShaderObject(&gGlowShaderObject, &desc, 1);
        SD_DrawShaderObject(&gGlowShaderObject);
        RC_vSetRenderCtxTransformationMatrix(pCamera, NULL);
        RenderState_SetViewport(RC_spGetCurrentRenderCtx());
        DS_vEnableZBufferUpdate(1);
        DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
        RenderState_Flush();
    }
}
