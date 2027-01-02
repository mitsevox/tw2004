// shadow.c: the golfer's shadow, drawn into a 256x256 palette texture with its own render camera (the
// state at gpShadow, shadow.h), then copied out of the frame buffer.

#include "golfer.h"
#include "ball.h"
#include "shadow.h"
#include "unsorted/cull.h"
#include "charstate.h"

static void fn_800B2360(u8 nIntensity);
static void fn_800B24D0(int nWidth, int nHeight);
static void fn_800B2DB0(f32* pCentre, f32 (*pQuad)[4], f32 fHalfX, f32 fHalfZ);
static void fn_800B2470(void);
static void fn_800B281C(void);
static void fn_800B3460(f32* pA, f32* pB, f32* pOut);
static void fn_800B3484(CA_SCamera* pLens, f32 (*pMtx)[4]);

Shadow gShadow;

Shadow* gpShadow = &gShadow;
f32 gShadowMeshLift = 0.01f;
f32 gShadowFlatLift = 0.08f;

f32* gpShadowPositions;
u8* gpShadowColors;
f32* gpShadowTexCoords;
u16* gpShadowIndices;
DynRenderDrawIn* gpShadowStrips;
s32 gShadowMostVerts;
s32 gShadowMostStrips;

// Where the frame buffer is copied to: the screen copy's buffer.
static void fn_800B2314(void) {
    Shadow* p = gpShadow;

    GXGetTexBufferSize(256, 256, 9, 0, 0);
    p->pImage = GxUtil_GetScreenCopyPixels();
}

static void fn_800B235C(void) {
}

// The palette: entry 0 clear, every other entry nIntensity.
static void fn_800B2360(u8 nIntensity) {
    Shadow* p = gpShadow;
    u32 uValue = nIntensity;   // fake match: a wider copy gives the original's clrlwi on entry
    int i;

    for (i = 0; i < 256; i++) {
        if (i != 0) {
            p->aLut[i][0] = uValue;
            p->aLut[i][1] = uValue;
            p->aLut[i][2] = uValue;
            p->aLut[i][3] = uValue;
        } else {
            p->aLut[i][0] = 0;
            p->aLut[i][1] = 0;
            p->aLut[i][2] = 0;
            p->aLut[i][3] = 0;
        }
    }
}

static void fn_800B2438(u8 bHigh) {
    int nIntensity = 0x20;

    if (bHigh) {
        nIntensity = 0x30;
    }
    fn_800B2360(nIntensity);
}

static void fn_800B246C(void) {
}

// Copy what was drawn into the shadow's texture.
static void fn_800B2470(void) {
    Shadow* p = gpShadow;

    GXSetTexCopySrc(0, 0, 256, 256);
    GXSetTexCopyDst(256, 256, GX_CTF_A8, 0);
    GXCopyTex(p->pImage, 0);
    GXPixModeSync();
}

static void fn_800B24D0(int nWidth, int nHeight) {
    Shadow* p = gpShadow;

    p->nWidth = nWidth;
    p->nHeight = nHeight;
}

// fake match: stands in for a function the original linker stripped. The file's pool starts with
// 1.0f, before the 27.0f Shadow_SetStrength uses first; its body is unknown.
static f32 shadow_StrippedFn(f32 x) {
    return x + 1.0f;
}

void Shadow_SetStrength(f32 f) {
    fn_800B2360((int)(f * 27.0f) + 5);
}

// Set the shadow up: its buffers, its render camera and texture, its mesh objects.
void Shadow_Init(u8 bHigh) {
    Shadow* p = gpShadow;
    int i;
    s32 aDesc[2];

    fn_800B2314();
    gpShadowPositions = Circular_MemAllocFunc(0x6000, MEMTYPE_LOW, 16, "shadow.c", 180);
    gpShadowColors = Circular_MemAllocFunc(0x2000, MEMTYPE_LOW, 16, "shadow.c", 181);
    gpShadowTexCoords = Circular_MemAllocFunc(0x4000, MEMTYPE_LOW, 16, "shadow.c", 182);
    gpShadowIndices = Circular_MemAllocFunc(0x1000, MEMTYPE_LOW, 16, "shadow.c", 183);
    gpShadowStrips = Circular_MemAllocFunc(0x1000, MEMTYPE_LOW, 16, "shadow.c", 184);
    p->pLens = CA_spCreateCamera();
    p->pRect = VM_spCreateViewport();
    p->pFrameBuf = FB_spCreateFrameBuffer();
    FB_vSetFrameBuffer(p->pFrameBuf, 0.0f, 0.0f, 256.0f, 256.0f, 1.0f, 1.0f);
    VM_vSetViewportRect(p->pRect, 0.0f, 0.0f, 1.0f, 1.0f);
    VM_vSetViewportRatios(p->pRect, 1.0f, 1.0f);
    p->pCamera = RC_spCreateRenderCtx(p->pLens, p->pFrameBuf, p->pRect);
    fn_800B24D0(256, 256);
    Shadow_InitTexture();
    fn_800B2438(bHigh);
    Shadow_StartFrame();
    p->fUnread1 = 30.0f;
    p->fUnread2 = 0.0f;
    p->nUnread1 = 0;
    p->fUnread3 = 0.0f;
    p->nUnread2 = 1;
    aDesc[0] = SHADOW_NUM_VERTS;
    aDesc[1] = SHADOW_NUM_STRIPS;
    for (i = 0; i < 2; i++) {
        SD_InitShaderObject(&p->aMesh[i], SD_TYPE_PRELIT_TEXTURED, aDesc);
    }
}

void Shadow_InitTexture(void) {
    GxUtil_InitTexture(&gpShadow->tex, gpShadow->nWidth, gpShadow->nHeight, gpShadow->pImage,
                       gpShadow->aLut, GX_TF_C8, GX_TL_RGB5A3, GX_CLAMP, GX_CLAMP);
}

void Shadow_StartFrame(void) {
    gpShadow->nUnread3 = 0;
}

// Shut the shadow down: the mesh objects, the render camera, the buffers.
void Shadow_Shutdown(void) {
    Shadow* p = gpShadow;
    int i;

    for (i = 0; i < 2; i++) {
        SD_FreeShaderObject(&p->aMesh[i]);
    }
    if (p->pFrameBuf != NULL) {
        FB_vReleaseFrameBuffer(p->pFrameBuf);
        p->pFrameBuf = NULL;
    }
    if (p->pCamera != NULL) {
        RC_vReleaseRenderCtx(p->pCamera);
        p->pCamera = NULL;
    }
    if (p->pRect != NULL) {
        VM_vReleaseViewport(p->pRect);
        p->pRect = NULL;
    }
    if (p->pLens != NULL) {
        CA_vReleaseCamera(p->pLens);
        p->pLens = NULL;
    }
    fn_800B246C();
    Circular_MemFreeFunc(gpShadowPositions);
    Circular_MemFreeFunc(gpShadowColors);
    Circular_MemFreeFunc(gpShadowTexCoords);
    Circular_MemFreeFunc(gpShadowIndices);
    Circular_MemFreeFunc(gpShadowStrips);
    fn_800B235C();
}

// Clear the texture's area to black with a full-screen quad.
static void fn_800B281C(void) {
    f32 aXY[8];
    f32 aColour[4];

    RenderView_SetScreenSize(gpShadow->nWidth, gpShadow->nHeight, 1.0f, 1.0f);
    RenderView_SetFullViewport();
    RenderView_UpdateViewport();
    PR_vSetCurrentUsage(PR_USAGE_2D);
    RenderState_SetDrawFlags(0);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    RenderState_Flush();
    aColour[0] = 0.0f;
    aColour[1] = 0.0f;
    aColour[2] = 0.0f;
    aColour[3] = 0.0f;
    PR_vFillVerticesWith2DRect(aXY, NULL, 0.0f, 0.0f, 1.0f, 1.0f);
    aXY[2] = 0.0f;
    aXY[6] = 0.0f;
    PR_vSetCurrentColor(aColour);
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aXY, NULL, NULL, 2);
}

// fake match: stands in for code the original linker stripped. The pool has 0.5f
// here, before the 1000000.0f Shadow_DrawGolferIntoTexture uses first; its body is unknown.
static f32 shadow_StrippedFn2(f32 x) {
    return x + 0.5f;
}

// Draw the golfer into the shadow texture. The golfer's box is projected onto the ground along the
// light (gSession.vSunPos) to find the square the shadow covers (vCenter,
// fHalfX, fHalfZ); the shadow camera then looks down on that square and the golfer is drawn in it.
void Shadow_DrawGolferIntoTexture(Character* pChar, int nView, u8 bFlat) {
    f32         aLight[4][4];
    f32         aView[4][4];
    f32         aMtx[4][4];
    f32         vA[4];
    f32         vB[4];
    f32         vPos[4];
    f32         vCentre[4];
    f32         vCorner[4];
    f32         vOut[4];
    f32         fLow;
    f32         fHigh;
    Shadow*     p = gpShadow;
    struct RC_SRenderCtx* pOldCamera;
    TGD_TerrainInfo* pCourse;
    f32         fMinX;
    f32         fMinZ;
    f32         fMaxX;
    f32         fMaxZ;
    f32         fGround;
    f32         fX;
    f32         fY;
    f32         fZ;
    f32         fHalfX;
    f32         fHalfZ;
    int         i;
    int         j;
    int         k;

    pOldCamera = RC_spGetCurrentRenderCtx();
    RC_vSetCurrentRenderCtx(p->pCamera);
    fMinX = 1000000.0f;
    fMaxX = -1000000.0f;
    fMinZ = fMinX;
    fMaxZ = fMaxX;
    // the point the shadow is centred on: between two bones, or the golfer's root
    if (Character_IsGolfer(pChar)) {
        Character_GetBonePos(pChar, 0x47, vA);
        Character_GetBonePos(pChar, 0x39, vB);
        fn_800B3460(vA, vB, vPos);
        LLMath_Scale(0.5f, vPos, vPos);
    } else {
        Character_GetBonePos(pChar, 0, vPos);
    }
    // the ground under it: the higher surface unless there is none or it is above the golfer
    if (bFlat) {
        fGround = 0.0f;
    } else {
        pCourse = Ter_GetTGD();
        if (pCourse != NULL) {
            Ter_GetEnclosingGroundHeight(pCourse, vPos, &fLow, &fHigh);
            fGround = fHigh;
            if (fGround == -65536.125f || fGround > vPos[1] + 0.25f) {
                fGround = fLow;
                if (fGround == -65536.125f) {
                    fGround = Ter_GetLowestGroundHeight(pCourse, vPos);
                }
            }
            vPos[1] = fGround;
        }
    }
    // project along the light onto the plane y = fGround
    aLight[0][0] = gSession.vSunPos[1] - fGround;
    aLight[0][1] = 0.0f;
    aLight[0][2] = 0.0f;
    aLight[0][3] = 0.0f;
    aLight[1][0] = -gSession.vSunPos[0];
    aLight[1][1] = -fGround;
    aLight[1][2] = -gSession.vSunPos[2];
    aLight[1][3] = -1.0f;
    aLight[2][0] = 0.0f;
    aLight[2][1] = 0.0f;
    aLight[2][2] = gSession.vSunPos[1] - fGround;
    aLight[2][3] = 0.0f;
    aLight[3][0] = gSession.vSunPos[0] * fGround;
    aLight[3][1] = gSession.vSunPos[1] * fGround;
    aLight[3][2] = gSession.vSunPos[2] * fGround;
    aLight[3][3] = gSession.vSunPos[1];
    // the bounds of the golfer's box corners on the ground
    for (i = 0, fX = pChar->vMin[0]; i < 2; i++, fX = pChar->vMax[0]) {
        for (j = 0, fY = pChar->vMin[1]; j < 2; j++, fY = pChar->vMax[1]) {
            for (k = 0, fZ = pChar->vMin[2]; k < 2; k++, fZ = pChar->vMax[2]) {
                vCorner[0] = fX;
                vCorner[1] = fY;
                vCorner[2] = fZ;
                vCorner[3] = 1.0f;
                LLMath_mat44fltMultiply(aLight, (Vec4*)vCorner, (Vec4*)vOut);
                LLMath_Scale(1.0f / vOut[3], vOut, vOut);
                if (vOut[0] > fMaxX) {
                    fMaxX = vOut[0];
                }
                if (vOut[2] > fMaxZ) {
                    fMaxZ = vOut[2];
                }
                if (vOut[0] < fMinX) {
                    fMinX = vOut[0];
                }
                if (vOut[2] < fMinZ) {
                    fMinZ = vOut[2];
                }
            }
        }
    }
    vCentre[0] = 0.5f * fMinX + 0.5f * fMaxX;
    vCentre[1] = fGround;
    vCentre[2] = 0.5f * fMinZ + 0.5f * fMaxZ;
    vCentre[3] = 1.0f;
    fHalfX = fMaxX - vCentre[0];
    fHalfZ = fMaxZ - vCentre[2];
    LLMath_CopyVec(vCentre, p->vCenter);
    p->fHalfX = fHalfX;
    p->fHalfZ = fHalfZ;
    // the shadow camera: the square seen from above, scaled to fill the texture
    LLMath_IdentifyMat(aView);
    aView[0][0] = 1.0f / fHalfX;
    aView[2][2] = 0.0f;
    aView[1][1] = 0.0f;
    aView[2][2] = 0.0f;
    aView[2][1] = 1.0f / fHalfZ;
    aView[3][0] = -vCentre[0] / fHalfX;
    aView[3][1] = -vCentre[2] / fHalfZ;
    aView[3][2] = 1.0f / Math_Tan(0.5f * p->pLens->fFov);
    LLMath_mat44fltMultiplyList(aView, aLight, aMtx, 4);
    fn_800B3484(Camera_GetCurrentLens(), aMtx);
    RC_UpdateCurrentScreenMatrices();
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, p->nWidth, p->nHeight, 0, DS_WRITE_ALPHA,
                                 RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_SetCameraMatrices();
    RenderState_SetDrawFlags(0);
    DS_vEnableZBufferUpdate(0);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetScissor(0, 0, p->nWidth, p->nHeight);
    fn_800B281C();
    RenderState_SetScissor(1, 1, p->nWidth - 1, p->nHeight - 1);
    RenderState_Flush();
    CharacterRender_RenderSetup(2);
    SKN_DrawCharacter(pChar, 2);
    fn_800B2470();
    RenderView_SetScreenSize(SCREEN_WIDTH, SCREEN_HEIGHT, 1.0f, 1.0f);
    DS_vEnableZBufferUpdate(1);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetScissor(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    RC_vSetCurrentRenderCtx(pOldCamera);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_Flush();
}

// The flat shadow: the square pQuad (four corners around pCentre, 2*fHalfX by 2*fHalfZ) as one
// strip, lifted by gShadowFlatLift and mapped onto the whole shadow texture. pCentre is moved to the
// square's far corner.
static void fn_800B2DB0(f32* pCentre, f32 (*pQuad)[4], f32 fHalfX, f32 fHalfZ) {
    u16           aIndex[4] = {0, 1, 2, 3};
    u32           aColour[4];
    DynRenderFill desc;
    f32           aUV[4][2];
    f32           aPos[4][3];
    Shadow*       p = gpShadow;
    f32           fScaleX;
    f32           fScaleZ;
    f32*          pUV;
    u32*          pColour;
    f32*          pPos;
    int           i;

    pCentre[0] += fHalfX;
    pCentre[2] += fHalfZ;
    fScaleX = 1.0f / (2.0f * fHalfX);
    fScaleZ = 1.0f / (2.0f * fHalfZ);
    pPos = aPos[0];
    pColour = aColour;
    pUV = aUV[0];
    for (i = 0; i < 4; i++, pPos += 3, pUV += 2, pColour++) {
        pPos[0] = pQuad[i][0];
        pPos[1] = gShadowFlatLift + pQuad[i][1];
        pPos[2] = pQuad[i][2];
        // a fourth coordinate, one past the vertex (the next vertex overwrites it)
        pPos[3] = 1.0f;
        pUV[0] = fScaleX * (pCentre[0] - pPos[0]);
        pUV[1] = fScaleZ * (pCentre[2] - pPos[2]);
        *pColour = 0x80000000;
    }
    RC_vSetCurrentRenderCtxTransformationMatrix(gpCrAPState->mModel);
    RC_UpdateCurrentScreenMatrices();
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_FOG | DS_DRAW_BLENDED);
    RenderState_SetTexture(&p->tex);
    RenderState_SetCameraMatrices();
    RenderState_SetClipMode(GX_CLIP_ENABLE);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_Flush();
    desc.nCount = 4;
    desc.nVerts = 4;
    desc.pDraws = NULL;
    desc.pIndices = aIndex;
    desc.pPos = aPos[0];
    desc.pColor = aColour;
    desc.pTexCoord = aUV[0];
    SD_FillShaderObject(&p->aMesh[0], &desc, 1);
    SD_DrawShaderObject(&p->aMesh[0]);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_GEQUAL);
    DS_vEnableZBufferUpdate(1);
}

// Draw the golfer's shadow texture onto the ground: a square 2*fHalfX by 2*fHalfZ around vCenter. When
// bFlat is set fn_800B2DB0 draws it as a flat quad; otherwise the ground strips under the square
// become a mesh, each vertex lifted by gShadowMeshLift, mapped onto the texture across the square.
void Shadow_DrawOnGround(Character* pChar, int nView, u8 bFlat) {
    TGD_PolygonReference aList[SHADOW_NUM_STRIPS];
    f32           aQuad[4][4];
    DynRenderFill desc;
    f32           vCentre[4];
    Shadow*       p = gpShadow;
    f32           fHalfX = p->fHalfX;
    f32           fHalfZ = p->fHalfZ;
    TGD_TerrainInfo*   pCourse;
    f32           fScaleX;
    f32           fScaleZ;
    f32           fRight;
    f32           fFar;
    f32           fU;
    f32           fV;
    int           nList;
    int           n;
    int           nCount;
    int           i;
    TGD_PolygonReference*   pRef;
    int           j;
    int           nVerts;
    int           nStrips;
    f32*          pVert;

    if (fHalfX > 10.0f || fHalfZ > 10.0f) {
        return;
    }
    aQuad[0][0] = -fHalfX;
    aQuad[0][1] = 0.0f;
    aQuad[0][2] = -fHalfZ;
    aQuad[0][3] = 1.0f;
    aQuad[1][0] = -fHalfX;
    aQuad[1][1] = 0.0f;
    aQuad[1][2] = fHalfZ;
    aQuad[1][3] = 1.0f;
    aQuad[2][0] = fHalfX;
    aQuad[2][1] = 0.0f;
    aQuad[2][2] = -fHalfZ;
    aQuad[2][3] = 1.0f;
    aQuad[3][0] = fHalfX;
    aQuad[3][1] = 0.0f;
    aQuad[3][2] = fHalfZ;
    aQuad[3][3] = 1.0f;
    LLMath_CopyVec(p->vCenter, vCentre);
    aQuad[0][0] += vCentre[0];
    aQuad[1][0] += vCentre[0];
    aQuad[2][0] += vCentre[0];
    aQuad[3][0] += vCentre[0];
    aQuad[0][1] += vCentre[1];
    aQuad[1][1] += vCentre[1];
    aQuad[2][1] += vCentre[1];
    aQuad[3][1] += vCentre[1];
    aQuad[0][2] += vCentre[2];
    aQuad[1][2] += vCentre[2];
    aQuad[2][2] += vCentre[2];
    aQuad[3][2] += vCentre[2];
    if (bFlat) {
        fn_800B2DB0(vCentre, aQuad, fHalfX, fHalfZ);
        return;
    }
    pCourse = Ter_GetTGD();
    if (pCourse == NULL) {
        return;
    }
    nList = Ter_GetGroundPolyList(pCourse, aQuad[0], aQuad[1], aQuad[2], aQuad[3], aList, SHADOW_NUM_STRIPS,
                                  MATERIAL_NO_SHADOW);
    RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
    RC_vUpdateCurrentRenderCtxTransformationMatrices();
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_FOG | DS_DRAW_BLENDED);
    RenderState_SetCameraMatrices();
    RenderState_SetClipMode(GX_CLIP_ENABLE);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetTexture(&p->tex);
    RenderState_Flush();

    fScaleX = 1.0f / (2.0f * fHalfX);
    fScaleZ = 1.0f / (2.0f * fHalfZ);
    fRight = vCentre[0] + fHalfX;
    fFar = vCentre[2] + fHalfZ;
    nVerts = 0;
    nStrips = 0;
    for (i = 0; i < nList; i++) {
        pRef = &aList[i];
        nCount = pRef->nTris + 2;
        if (nVerts + nCount > SHADOW_NUM_VERTS || nStrips >= SHADOW_NUM_STRIPS) {
            continue;
        }
        for (j = 0; j < nCount; j++) {
            n = nVerts + j;
            pVert = pCourse->pVerts[(pRef->nVertexHi << 16) + pRef->nVertex] + j * 3;
            gpShadowPositions[n * 3 + 0] = pVert[0];
            gpShadowPositions[n * 3 + 1] = pVert[1] + gShadowMeshLift;
            gpShadowPositions[n * 3 + 2] = pVert[2];
            fU = fRight - pVert[0];
            fV = fFar - pVert[2];
            gpShadowColors[n * 4 + 0] = 0;
            gpShadowColors[n * 4 + 1] = 0;
            gpShadowColors[n * 4 + 2] = 0;
            gpShadowColors[n * 4 + 3] = 0x80;
            gpShadowTexCoords[n * 2 + 0] = fU * fScaleX;
            gpShadowTexCoords[n * 2 + 1] = fV * fScaleZ;
            gpShadowIndices[n] = n;
        }
        gpShadowStrips[nStrips].nPrim = DYNRENDER_PRIM_TRIANGLE_STRIP;
        gpShadowStrips[nStrips].nStart = nVerts;
        gpShadowStrips[nStrips].nCount = nCount;
        nStrips++;
        nVerts += nCount;
    }
    if (nStrips > gShadowMostStrips) {
        gShadowMostStrips = nStrips;
    }
    if (nVerts > gShadowMostVerts) {
        gShadowMostVerts = nVerts;
    }
    desc.nCount = nStrips;
    desc.nVerts = nVerts;
    desc.pDraws = gpShadowStrips;
    desc.pIndices = gpShadowIndices;
    desc.pPos = gpShadowPositions;
    desc.pColor = gpShadowColors;
    desc.pTexCoord = gpShadowTexCoords;
    SD_FillShaderObject(&p->aMesh[nView], &desc, 1);
    SD_DrawShaderObject(&p->aMesh[nView]);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_ALL, RENDERSURFACE_FORMAT_32BIT);
    RenderState_Flush();
}

// Sets a viewport's width and height ratios (the screen's shape) and works out its derived values.
void VM_vSetViewportRatios(VM_SViewport* pViewport, f32 fWidthRatio, f32 fHeightRatio) {
    pViewport->fWidthRatio = fWidthRatio;
    pViewport->fHeightRatio = fHeightRatio;
    VM_vUpdateInternalViewportRectData(pViewport);
}

// Four floats: pOut gets pA plus pB.
static asm void fn_800B3460(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 0, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 0, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 0, 0
    blr
}

// Give a lens its world-to-camera matrix pMtx (mWorldToView) and the inverse (mViewToWorld); NULL
// resets both to the identity.
static void fn_800B3484(CA_SCamera* pLens, f32 (*pMtx)[4]) {
    if (pMtx == NULL) {
        LLMath_IdentifyMat(pLens->mViewToWorld);
        LLMath_IdentifyMat(pLens->mWorldToView);
    } else {
        LLMath_CopyMat44(pMtx, pLens->mWorldToView);
        LLMath_InvertNormalized(pMtx, pLens->mViewToWorld);
    }
    CA_vSetDefaultScalingVectors(pLens);
}
