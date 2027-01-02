// GoShaderObject_Rain_Gc.c: the rain shader object: falling streaks around the camera and
// splashes on the ground.

#include "game_types.h"
#include "engine.h"
#include "rain.h"
#include "gx.h"
#include "camera.h"
#include "terrain.h"
#include "ball.h"
#include "unsorted/cull.h"
#include "core/startup.h"

static SD_SRainBufferManager gRainBufferMgr;
static SD_SRainBufferManager* gpRainBufferMgr = &gRainBufferMgr;

static void Rain_CreateDropList(RainDropList* pDropList, int nDrops);
static void Rain_GXColor1x8(u8 nIndex);
static void Rain_GXPosition3f32(f32 x, f32 y, f32 z);
static void Rain_GXTexCoord2f32(f32 s, f32 t);
static void Rain_GXColor4u8(u8 r, u8 g, u8 b, u8 a);
static void Rain_LLMathNegate(const f32* src, f32* dest);

void SD_vShaderObject_Rain_Type_Init(void) {
    gpRainBufferMgr->nView = 0;
    gpRainBufferMgr->nFrame = 0;
    gpRainBufferMgr->fZoneRadius = Math_Sqrtf(RAIN_ZONE_WIDTH * RAIN_ZONE_WIDTH +
                                              RAIN_ZONE_HEIGHT * RAIN_ZONE_HEIGHT +
                                              RAIN_ZONE_WIDTH * RAIN_ZONE_WIDTH);
    gpRainBufferMgr->pSplashBank = NULL;
    gpRainBufferMgr->pSplashTex = NULL;
}

static f32 Rain_OrderConstants(void) {      // fake match: never called, orders the float constants
    return 0.0f;
}

void SD_vShaderObject_Rain_Type_Close(void) {
}

void SD_vShaderObject_Rain_Type_BeginFrame(void) {
}

void SD_vShaderObject_Rain_Type_EndFrame(void) {
    gpRainBufferMgr->nView = 0;
    gpRainBufferMgr->nFrame = 1 - gpRainBufferMgr->nFrame;
}

void SD_vShaderObject_Rain_Type_BeginView(void) {
    gpRainBufferMgr->nView = (gpRainBufferMgr->nView + 1) % RAIN_NUM_VIEWS;
}

void SD_vShaderObject_Rain_Type_EndView(void) {
}

// Build a zone's display list of nDrops streaks: each a line from a random point in the zone to 0.2
// to 0.3 below it, colored from the zone's two colors.
static void Rain_CreateDropList(RainDropList* pDropList, int nDrops) {
    u32 uSize;
    void* pBuf;
    f32 fX;
    f32 fY;
    f32 fZ;
    int i;

    uSize = ((nDrops * 32 + 31) & ~31) + 0x400;
    pBuf = Circular_MemAllocFunc(uSize, MEMTYPE_HIGH, 32, "GoShaderObject_Rain_Gc.c", 218);
    DCInvalidateRange(pBuf, uSize);
    GXBeginDisplayList(pBuf, uSize);
    GXResetWriteGatherPipe();
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxDesc(GX_VA_CLR0, GX_INDEX8);
    GXInvalidateVtxCache();
    GxUtil_Begin(GX_LINES, GX_VTXFMT4, nDrops * 2);
    for (i = 0; i < nDrops; i++) {
        fX = RAIN_ZONE_WIDTH * Misc_RandFuncf(RANDOM_PRESENTATION) - RAIN_ZONE_WIDTH / 2.0f;
        fY = RAIN_ZONE_HEIGHT * Misc_RandFuncf(RANDOM_PRESENTATION) - RAIN_ZONE_HEIGHT / 2.0f;
        fZ = RAIN_ZONE_WIDTH * Misc_RandFuncf(RANDOM_PRESENTATION) - RAIN_ZONE_WIDTH / 2.0f;
        Rain_GXPosition3f32(fX, fY, fZ);
        Rain_GXColor1x8(0);
        Rain_GXPosition3f32(fX, (fY - 0.2f) - 0.1f * Misc_RandFuncf(RANDOM_PRESENTATION), fZ);
        Rain_GXColor1x8(1);
    }
    GxUtil_End();
    uSize = GXEndDisplayList();
    pDropList->pList = Circular_MemAllocFunc(uSize, MEMTYPE_LOW, 32, "GoShaderObject_Rain_Gc.c", 251);
    Mem_cpy(pDropList->pList, pBuf, uSize);
    DCFlushRange(pBuf, uSize);
    Circular_MemFreeFunc(pBuf);
    pDropList->uSize = uSize;
}

// Set up a rain object: its streaks' display list, its cleared zones and splashes, and the splash
// texture. pStrength is not read: every rain looks the same.
void SD_vShaderObject_Rain_Dynamic_Init(RainObject* pRain, f32* pStrength) {
    SD_SShaderObjectData_Rain_DynamicS* pData = &pRain->data;
    u64 uSplash;
    int i;

    Rain_CreateDropList(&pData->dropList, RAIN_NUM_STREAKS);
    for (i = 0; i < RAIN_NUM_VIEWS * RAIN_NUM_FRAMES; i++) {
        pData->apZones[i] = Circular_MemAllocFunc(RAIN_NUM_ZONES * sizeof(SD_SRainZoneS), MEMTYPE_LOW, 32,
                                                  "GoShaderObject_Rain_Gc.c", 280);
        memset(pData->apZones[i], 0, RAIN_NUM_ZONES * sizeof(SD_SRainZoneS));
    }
    for (i = 0; i < RAIN_NUM_VIEWS; i++) {
        pData->apSplashes[i] = Circular_MemAllocFunc(RAIN_NUM_SPLASHES * sizeof(SD_SRainSplashS),
                                                     MEMTYPE_LOW, 32, "GoShaderObject_Rain_Gc.c", 292);
        memset(pData->apSplashes[i], 0, RAIN_NUM_SPLASHES * sizeof(SD_SRainSplashS));
    }
    uSplash = FEtm_PackName("splash");
    TG_iFindTextureGroupAndTexture(uSplash, &gpRainBufferMgr->pSplashBank, &gpRainBufferMgr->pSplashTex);
}

void SD_vShaderObject_Rain_Dynamic_Close(RainObject* pRain) {
    SD_SShaderObjectData_Rain_DynamicS* pData = &pRain->data;
    int i;

    Circular_MemFreeFunc(pData->dropList.pList);
    for (i = 0; i < RAIN_NUM_VIEWS * RAIN_NUM_FRAMES; i++) {
        Circular_MemFreeFunc(pData->apZones[i]);
    }
    for (i = 0; i < RAIN_NUM_VIEWS; i++) {
        Circular_MemFreeFunc(pData->apSplashes[i]);
    }
}

// Draw a rain object: the streaks' display list once at each zone in view, then the splashes.
void SD_vShaderObject_Rain_Dynamic_Render(RainObject* pRain) {
    int i;
    Vec4 vPos;
    f32 mPos[4][4];
    f32 mView[4][4];
    RC_SRenderCtx* pCamera;
    int nView;
    SD_SShaderObjectData_Rain_DynamicS* pData;
    int j;
    int k;
    int nFrame;
    SD_SRainSplashS* pSplash;
    int nAlpha;
    SD_SRainZoneS* pZone;

    pCamera = RC_spGetCurrentRenderCtx();
    pData = &pRain->data;
    nView = gpRainBufferMgr->nView;
    nFrame = gpRainBufferMgr->nFrame;
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetDrawFlags(DS_DRAW_BLENDED);
    DS_vSetAlphaTestMode(0, DS_COMPARE_ALWAYS, 0);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_SetBankTexture(NULL, NULL);
    RenderState_Flush();
    LLMath_CopyMat44(pCamera->mModelToView, mView);
    mView[3][0] = mView[3][1] = mView[3][2] = 0.0f;
    LLMath_CopyMat44(RC_spGetCurrentRenderCtx()->mModelToViewTransposed, mPos);
    Rain_LLMathNegate(mPos[0], mPos[0]);
    Rain_LLMathNegate(mPos[2], mPos[2]);
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 2; j++) {
            for (k = 0; k < 3; k++) {
                pZone = &pData->apZones[nView * RAIN_NUM_FRAMES + nFrame][i * 6 + j * 3 + k];
                if (pZone->aColors[0][3] != 0 || pZone->aColors[1][3] != 0) {
                    GXSetArray(GX_VA_CLR0, pZone->aColors, 4);
                    vPos.x = pZone->vPos[0];
                    vPos.y = pZone->vPos[1];
                    vPos.z = pZone->vPos[2];
                    vPos.w = 1.0f;
                    LLMath_mat44fltMultiply(mView, &vPos, &vPos);
                    mPos[0][3] = -vPos.x;
                    mPos[1][3] = vPos.y;
                    mPos[2][3] = -vPos.z;
                    GXLoadPosMtxImm(mPos, GX_PNMTX0);
                    SD_CallDisplayList(pData->dropList.pList, pData->dropList.uSize);
                }
            }
        }
    }

    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    RenderState_SetBankTexture(gpRainBufferMgr->pSplashBank, gpRainBufferMgr->pSplashTex);
    RenderState_Flush();
    LLMath_CopyMat44(RC_spGetCurrentRenderCtx()->mModelToViewTransposed, mPos);
    Rain_LLMathNegate(mPos[0], mPos[0]);
    Rain_LLMathNegate(mPos[2], mPos[2]);
    GXLoadPosMtxImm(mPos, GX_PNMTX0);
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GXInvalidateVtxCache();
    GxUtil_Begin(GX_TRIANGLES, GX_VTXFMT4, RAIN_NUM_SPLASHES * 3);
    for (i = 0; i < RAIN_NUM_SPLASHES; i++) {
        nAlpha = 128.0f * pData->apSplashes[nView][i].fAlpha;
        pSplash = &pData->apSplashes[nView][i];
        Rain_GXPosition3f32(pSplash->aCorners[0][0], pSplash->aCorners[0][1], pSplash->aCorners[0][2]);
        Rain_GXColor4u8(0x80, 0x80, 0x80, nAlpha & 0xFF);
        Rain_GXTexCoord2f32(0.0f, 0.0f);
        Rain_GXPosition3f32(pSplash->aCorners[1][0], pSplash->aCorners[1][1], pSplash->aCorners[1][2]);
        Rain_GXColor4u8(0x80, 0x80, 0x80, nAlpha & 0xFF);
        Rain_GXTexCoord2f32(0.0f, 1.0f);
        Rain_GXPosition3f32(pSplash->aCorners[2][0], pSplash->aCorners[2][1], pSplash->aCorners[2][2]);
        Rain_GXColor4u8(0x80, 0x80, 0x80, nAlpha & 0xFF);
        Rain_GXTexCoord2f32(1.0f, 0.0f);
    }
    GxUtil_End();
}

// Move the rain on. The zones sit on a grid around the camera; as it moves along the ground the grid wraps
// with it, so the streaks stay put in the world. They fall, and the zones out of view are hidden. Each splash
// fades in, then starts again at a random spot on the ground near the camera, tilted to the slope.
void SD_vShaderObject_Rain_Dynamic_Refresh(RainObject* pRain, f32* pTime, int nUnused) {
    Vec4 vCenter;
    Vec4 vPos;                  // also the ground's normal at a splash
    Sphere sphere;
    f32 mView[4][4];
    RC_SRenderCtx* pCamera;
    int i;
    CA_SCamera* pLens;
    SD_SRainSplashS* pSplash;
    int nFrame;
    int j;
    int k;
    int nView;
    SD_SRainZoneS* pZone;
    SD_SShaderObjectData_Rain_DynamicS* pData;
    f32 fAlpha;
    f32 fHalfZone;
    f32 fY;
    f32 fX;
    f32 fFade;
    f32 fSize;

    pCamera = RC_spGetCurrentRenderCtx();
    pLens = Camera_GetCurrentLens();
    pData = &pRain->data;
    nView = gpRainBufferMgr->nView;
    nFrame = gpRainBufferMgr->nFrame;
    sphere.radius = gpRainBufferMgr->fZoneRadius;
    vCenter.x = -pCamera->pLens->mViewToWorld[3][0];
    vCenter.y = pCamera->pLens->mViewToWorld[3][1];
    vCenter.z = -pCamera->pLens->mViewToWorld[3][2];
    vCenter.w = 1.0f;
    fHalfZone = (vCenter.x >= 0.0f) ? RAIN_ZONE_WIDTH / 2.0f : -(RAIN_ZONE_WIDTH / 2.0f);
    vCenter.x = vCenter.x - RAIN_ZONE_WIDTH * (int)(vCenter.x / RAIN_ZONE_WIDTH) - fHalfZone;
    vCenter.y = 0.0f;
    fHalfZone = (vCenter.z >= 0.0f) ? RAIN_ZONE_WIDTH / 2.0f : -(RAIN_ZONE_WIDTH / 2.0f);
    vCenter.z = vCenter.z - RAIN_ZONE_WIDTH * (int)(vCenter.z / RAIN_ZONE_WIDTH) - fHalfZone;
    LLMath_CopyMat44(pCamera->mModelToView, mView);
    mView[3][0] = mView[3][1] = mView[3][2] = 0.0f;
    for (i = 0; i < 3; i++) {
        fX = RAIN_ZONE_WIDTH * (i - 1);
        for (j = 0; j < 2; j++) {
            fY = RAIN_ZONE_HEIGHT * j;
            for (k = 0; k < 3; k++) {
                pZone = &pData->apZones[nView * RAIN_NUM_FRAMES + nFrame][i * 6 + j * 3 + k];
                pZone->fFallen = 40.0f * *pTime + pZone->fFallen;
                if (pZone->fFallen >= RAIN_ZONE_HEIGHT) {
                    pZone->fFallen -= RAIN_ZONE_HEIGHT;
                }
                pZone->vPos[0] = vCenter.x + fX;
                pZone->vPos[1] = (vCenter.y + fY) - pZone->fFallen;
                pZone->vPos[2] = RAIN_ZONE_WIDTH * (k - 1) + vCenter.z;
                vPos.x = pZone->vPos[0];
                vPos.y = pZone->vPos[1];
                vPos.z = pZone->vPos[2];
                vPos.w = 1.0f;
                LLMath_mat44fltMultiply(mView, &vPos, &vPos);
                sphere.x = vPos.x;
                sphere.y = vPos.y;
                sphere.z = vPos.z;
                if (LLObj_ClipSphere(&sphere, pCamera, CLIP_TO_VIEW) == CLIP_OUT_OF_VIEW) {
                    pZone->aColors[0][3] = 0;
                    pZone->aColors[1][3] = 0;
                } else {
                    pZone->aColors[0][0] = 0xAF;
                    pZone->aColors[0][1] = 0xAF;
                    pZone->aColors[0][2] = 0xD7;
                    pZone->aColors[0][3] = 5;
                    pZone->aColors[1][0] = 0x5F;
                    pZone->aColors[1][1] = 0x63;
                    pZone->aColors[1][2] = 0x7D;
                    if (i != 1 || k != 1) {
                        fFade = 2.0f * (sphere.z - 28.0f);
                        pZone->aColors[1][3] = 64.0f - ((fFade < 0.0f) ? 0.0f
                                                                        : ((fFade > 59.0f) ? 59.0f : fFade));
                    } else {
                        pZone->aColors[1][3] = 0x37;  // the column of zones the camera is in
                    }
                }
            }
        }
    }

    for (i = 0; i < RAIN_NUM_SPLASHES; i++) {
        fAlpha = pData->apSplashes[nView][i].fAlpha;
        if (fAlpha >= 0.05f && fAlpha < 0.7f) {
            pData->apSplashes[nView][i].fAlpha = 5.0f * *pTime + fAlpha;
            continue;
        }
        pSplash = &pData->apSplashes[nView][i];
        if (fAlpha <= 0.0f) {
            pData->apSplashes[nView][i].fAlpha = 0.9f * (0.65f * Misc_RandFuncf(RANDOM_PRESENTATION)) + 0.05f;
        } else {
            pSplash->fAlpha = 0.05f;
        }
        fSize = 0.05f * Misc_RandFuncf(RANDOM_PRESENTATION) + 0.05f;
        vCenter.x = (20.0f * Misc_RandFuncf(RANDOM_PRESENTATION) + pLens->mViewToWorld[3][0]) - 10.0f;
        vCenter.y = pLens->mViewToWorld[3][1];
        vCenter.z = (20.0f * Misc_RandFuncf(RANDOM_PRESENTATION) + pLens->mViewToWorld[3][2]) - 10.0f;
        vCenter.y = 0.1f + Ter_GetHighestGroundHeight(Ter_GetTGD(), &vCenter.x);
        Ter_GetSupportingGroundNormal(Ter_GetTGD(), &vCenter.x, &vPos.x);
        LLMath_CopyVec3(&vCenter.x, pSplash->aCorners[0]);
        pSplash->aCorners[1][0] = pSplash->aCorners[0][0] + fSize;
        pSplash->aCorners[1][2] = pSplash->aCorners[0][2];
        pSplash->aCorners[2][0] = pSplash->aCorners[0][0];
        pSplash->aCorners[2][2] = pSplash->aCorners[0][2] + fSize;
        if (0.0f != vPos.y) {
            // the corners' heights on the ground's plane through the first
            pSplash->aCorners[1][1] = (-vPos.x * (pSplash->aCorners[1][0] - pSplash->aCorners[0][0]) -
                                       vPos.z * (pSplash->aCorners[1][2] - pSplash->aCorners[0][2]) +
                                       vPos.y * pSplash->aCorners[0][1]) / vPos.y;
            pSplash->aCorners[2][1] = (-vPos.x * (pSplash->aCorners[2][0] - pSplash->aCorners[0][0]) -
                                       vPos.z * (pSplash->aCorners[2][2] - pSplash->aCorners[0][2]) +
                                       vPos.y * pSplash->aCorners[0][1]) / vPos.y;
        } else {
            pSplash->aCorners[1][1] = pSplash->aCorners[2][1] = 0.0f;
        }
    }
}

// The SDK's GXColor1x8, GXPosition3f32, GXTexCoord2f32 and GXColor4u8 inlines compiled out of line:
// each writes one part of a vertex.
static void Rain_GXColor1x8(u8 nIndex) {
    GXWGFifo.u8 = nIndex;
}

static void Rain_GXPosition3f32(f32 x, f32 y, f32 z) {
    GXWGFifo.f32 = x;
    GXWGFifo.f32 = y;
    GXWGFifo.f32 = z;
}

static void Rain_GXTexCoord2f32(f32 s, f32 t) {
    GXWGFifo.f32 = s;
    GXWGFifo.f32 = t;
}

static void Rain_GXColor4u8(u8 r, u8 g, u8 b, u8 a) {
    GXWGFifo.u8 = r;
    GXWGFifo.u8 = g;
    GXWGFifo.u8 = b;
    GXWGFifo.u8 = a;
}

// Negates the four floats at src into dest.
static asm void Rain_LLMathNegate(register const f32* src, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src), 0, 0
    psq_l  f1, 8(src), 0, 0
    ps_neg f0, f0
    ps_neg f1, f1
    psq_st f0, 0(dest), 0, 0
    psq_st f1, 8(dest), 0, 0
    blr
}

void LLMath_CopyVec3(const f32* src, f32* dest) {
    dest[0] = src[0];
    dest[1] = src[1];
    dest[2] = src[2];
}
