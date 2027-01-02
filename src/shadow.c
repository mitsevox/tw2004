// shadow.c: the shadows of the golfers and of the course's skeletal objects, such as the flag. Each is
// flattened onto the ground away from the sun and drawn from above into a 256 x 256 texture, by a render
// camera of its own; the texture is then laid over the ground.

#include "golfer.h"
#include "ball.h"
#include "shadow.h"
#include "unsorted/cull.h"
#include "charstate.h"

static void Shadow_SetPaletteIntensity(u8 nIntensity);
static void Shadow_SetTextureSize(int nWidth, int nHeight);
static void Shadow_DrawFlat(f32* pCenter, f32 (*pQuad)[4], f32 fHalfX, f32 fHalfZ);
static void Shadow_CopyToTexture(void);
static void Shadow_ClearDrawArea(void);
static void LLMath_Add(const f32* src1, const f32* src2, f32* dest);
static void CA_vSetCameraWorldToViewMatrix(CA_SCamera* pLens, f32 (*mWorldToView)[4]);

SH_SShadowMgr gShadow;

SH_SShadowMgr* gpShadow = &gShadow;
f32 gShadowMeshLift = 0.01f;
f32 gShadowFlatLift = 0.08f;

f32* gpShadowPositions;
u8* gpShadowColors;
f32* gpShadowTexCoords;
u16* gpShadowIndices;
DynRenderDrawIn* gpShadowStrips;
s32 gShadowMostVerts;
s32 gShadowMostStrips;

// Puts the texture's pixels in the screen copy's buffer, which has room for them.
static void Shadow_InitImage(void) {
    SH_SShadowMgr* pShadow = gpShadow;

    GXGetTexBufferSize(SHADOW_TEXTURE_SIZE, SHADOW_TEXTURE_SIZE, GX_TF_C8, 0, 0);    // the result is not used
    pShadow->pImage = GxUtil_GetScreenCopyPixels();
}

static void Shadow_ShutdownImage_Empty(void) {
}

// Fills the palette: entry 0 clear, every other one nIntensity. The texture reads it as two-byte colors
// (GX_TL_RGB5A3), so only the first half, and takes the shadow's alpha from bits 4 to 6 of nIntensity.
static void Shadow_SetPaletteIntensity(u8 nIntensity) {
    SH_SShadowMgr* pShadow = gpShadow;
    int nValue = nIntensity;
    int i;

    for (i = 0; i < SHADOW_NUM_COLORS; i++) {
        if (i != 0) {
            pShadow->palette.aEntries[i].aBytes[0] = nValue;
            pShadow->palette.aEntries[i].aBytes[1] = nValue;
            pShadow->palette.aEntries[i].aBytes[2] = nValue;
            pShadow->palette.aEntries[i].aBytes[3] = nValue;
        } else {
            pShadow->palette.aEntries[i].aBytes[0] = 0;
            pShadow->palette.aEntries[i].aBytes[1] = 0;
            pShadow->palette.aEntries[i].aBytes[2] = 0;
            pShadow->palette.aEntries[i].aBytes[3] = 0;
        }
    }
}

static void Shadow_InitPalette(u8 bDark) {
    int nIntensity = 0x20;

    if (bDark) {
        nIntensity = 0x30;
    }
    Shadow_SetPaletteIntensity(nIntensity);
}

static void Shadow_ShutdownPalette_Empty(void) {
}

// Copies the alpha of what was drawn into the shadow's texture, where it picks the palette's entry.
static void Shadow_CopyToTexture(void) {
    SH_SShadowMgr* pShadow = gpShadow;

    GXSetTexCopySrc(0, 0, SHADOW_TEXTURE_SIZE, SHADOW_TEXTURE_SIZE);
    GXSetTexCopyDst(SHADOW_TEXTURE_SIZE, SHADOW_TEXTURE_SIZE, GX_CTF_A8, 0);
    GXCopyTex(pShadow->pImage, 0);
    GXPixModeSync();
}

static void Shadow_SetTextureSize(int nWidth, int nHeight) {
    SH_SShadowMgr* pShadow = gpShadow;

    pShadow->nWidth = nWidth;
    pShadow->nHeight = nHeight;
}

static f32 Shadow_OrderConstants(f32 x) {   // fake match: never called, puts 1.0f first in the constants
    return x + 1.0f;
}

// Sets how dark the shadows are: fStrength 0..1 gives a palette intensity of 5 to 32.
void Shadow_SetStrength(f32 fStrength) {
    Shadow_SetPaletteIntensity((int)(fStrength * 27.0f) + 5);
}

// Sets the shadows up for a round: the mesh's arrays, the render camera, the texture and its palette,
// and the mesh objects. The one caller passes bDark 0.
void Shadow_Init(u8 bDark) {
    SH_SShadowMgr* pShadow = gpShadow;
    int i;
    DynRenderSize size;

    Shadow_InitImage();
    gpShadowPositions = Circular_MemAllocFunc(SHADOW_NUM_VERTS * sizeof(f32[3]), MEMTYPE_LOW, 16,
                                              "shadow.c", 180);
    gpShadowColors = Circular_MemAllocFunc(SHADOW_NUM_VERTS * sizeof(u8[4]), MEMTYPE_LOW, 16,
                                           "shadow.c", 181);
    gpShadowTexCoords = Circular_MemAllocFunc(SHADOW_NUM_VERTS * sizeof(f32[2]), MEMTYPE_LOW, 16,
                                              "shadow.c", 182);
    gpShadowIndices = Circular_MemAllocFunc(SHADOW_NUM_VERTS * sizeof(u16), MEMTYPE_LOW, 16, "shadow.c", 183);
    gpShadowStrips = Circular_MemAllocFunc(SHADOW_NUM_STRIPS * sizeof(DynRenderDrawIn), MEMTYPE_LOW, 16,
                                           "shadow.c", 184);
    pShadow->pLens = CA_spCreateCamera();
    pShadow->pRect = VM_spCreateViewport();
    pShadow->pFrameBuf = FB_spCreateFrameBuffer();
    FB_vSetFrameBuffer(pShadow->pFrameBuf, 0.0f, 0.0f, SHADOW_TEXTURE_SIZE, SHADOW_TEXTURE_SIZE, 1.0f, 1.0f);
    VM_vSetViewportRect(pShadow->pRect, 0.0f, 0.0f, 1.0f, 1.0f);
    VM_vSetViewportRatios(pShadow->pRect, 1.0f, 1.0f);
    pShadow->pCamera = RC_spCreateRenderCtx(pShadow->pLens, pShadow->pFrameBuf, pShadow->pRect);
    Shadow_SetTextureSize(SHADOW_TEXTURE_SIZE, SHADOW_TEXTURE_SIZE);
    Shadow_InitTexture();
    Shadow_InitPalette(bDark);
    Shadow_StartFrame();
    pShadow->fUnread1 = 30.0f;
    pShadow->fUnread2 = 0.0f;
    pShadow->nUnread1 = 0;
    pShadow->fUnread3 = 0.0f;
    pShadow->nUnread2 = 1;
    size.nMaxVerts = SHADOW_NUM_VERTS;
    size.nMaxDraws = SHADOW_NUM_STRIPS;
    for (i = 0; i < SHADOW_NUM_MESHES; i++) {
        SD_InitShaderObject(&pShadow->aMeshes[i], SD_TYPE_PRELIT_TEXTURED, &size);
    }
}

void Shadow_InitTexture(void) {
    GxUtil_InitTexture(&gpShadow->tex, gpShadow->nWidth, gpShadow->nHeight, gpShadow->pImage,
                       &gpShadow->palette, GX_TF_C8, GX_TL_RGB5A3, GX_CLAMP, GX_CLAMP);
}

void Shadow_StartFrame(void) {
    gpShadow->nUnread3 = 0;
}

// Frees what Shadow_Init made.
void Shadow_Shutdown(void) {
    SH_SShadowMgr* pShadow = gpShadow;
    int i;

    for (i = 0; i < SHADOW_NUM_MESHES; i++) {
        SD_FreeShaderObject(&pShadow->aMeshes[i]);
    }
    if (pShadow->pFrameBuf != NULL) {
        FB_vReleaseFrameBuffer(pShadow->pFrameBuf);
        pShadow->pFrameBuf = NULL;
    }
    if (pShadow->pCamera != NULL) {
        RC_vReleaseRenderCtx(pShadow->pCamera);
        pShadow->pCamera = NULL;
    }
    if (pShadow->pRect != NULL) {
        VM_vReleaseViewport(pShadow->pRect);
        pShadow->pRect = NULL;
    }
    if (pShadow->pLens != NULL) {
        CA_vReleaseCamera(pShadow->pLens);
        pShadow->pLens = NULL;
    }
    Shadow_ShutdownPalette_Empty();
    Circular_MemFreeFunc(gpShadowPositions);
    Circular_MemFreeFunc(gpShadowColors);
    Circular_MemFreeFunc(gpShadowTexCoords);
    Circular_MemFreeFunc(gpShadowIndices);
    Circular_MemFreeFunc(gpShadowStrips);
    Shadow_ShutdownImage_Empty();
}

// Clears the alpha of the corner of the frame the shadow is drawn in.
static void Shadow_ClearDrawArea(void) {
    f32 aVerts[8];
    f32 vColor[4];

    RenderView_SetScreenSize(gpShadow->nWidth, gpShadow->nHeight, 1.0f, 1.0f);
    RenderView_SetFullViewport();
    RenderView_UpdateViewport();
    PR_vSetCurrentUsage(PR_USAGE_2D);
    RenderState_SetDrawFlags(0);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    RenderState_Flush();
    vColor[0] = 0.0f;
    vColor[1] = 0.0f;
    vColor[2] = 0.0f;
    vColor[3] = 0.0f;
    PR_vFillVerticesWith2DRect(aVerts, NULL, 0.0f, 0.0f, 1.0f, 1.0f);
    aVerts[2] = 0.0f;
    aVerts[6] = 0.0f;
    PR_vSetCurrentColor(vColor);
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aVerts, NULL, NULL, 2);
}

static f32 Shadow_OrderConstants2(f32 x) {  // fake match: never called, puts 0.5f before 1000000.0f
    return x + 0.5f;
}

// Draws a character's shadow into the shadow texture. The corners of its box are projected from the sun
// (gSession.vSunPos) onto the level of the ground under it, to find the rectangle the shadow covers
// (vCenter, fHalfX, fHalfZ); then its "shadow" parts are drawn flattened the same way, as seen from
// above with that rectangle filling the texture. No caller sets bFlat, which puts the ground at height 0.
void Shadow_DrawCharacterIntoTexture(TCharacter* pChar, int nMesh, u8 bFlat) {
    f32         mToGround[4][4];
    f32         mFromAbove[4][4];
    f32         mWorldToView[4][4];
    f32         vLeftAnkle[4];
    f32         vRightAnkle[4];
    f32         vPos[4];
    f32         vCenter[4];
    f32         vCorner[4];
    f32         vOnGround[4];
    f32         fGroundBelow;
    f32         fGroundAbove;
    SH_SShadowMgr* pShadow = gpShadow;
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
    RC_vSetCurrentRenderCtx(pShadow->pCamera);
    fMinX = 1000000.0f;
    fMaxX = -1000000.0f;
    fMinZ = fMinX;
    fMaxZ = fMaxX;
    // where it stands: between a golfer's feet; an object's one position, whatever bone is asked for
    if (Character_IsHuman(pChar)) {
        Character_GetBonePos(pChar, SKEL_BONE_LANKL, vLeftAnkle);
        Character_GetBonePos(pChar, SKEL_BONE_RANKL, vRightAnkle);
        LLMath_Add(vLeftAnkle, vRightAnkle, vPos);
        LLMath_Scale(0.5f, vPos, vPos);
    } else {
        Character_GetBonePos(pChar, SKEL_BONE_ORIGIN, vPos);
    }
    // the ground there: just above that point when it is within 0.25, else just below, else the lowest
    if (bFlat) {
        fGround = 0.0f;
    } else {
        pCourse = Ter_GetTGD();
        if (pCourse != NULL) {
            Ter_GetEnclosingGroundHeight(pCourse, vPos, &fGroundBelow, &fGroundAbove);
            fGround = fGroundAbove;
            if (fGround == TER_NO_GROUND || fGround > vPos[1] + 0.25f) {
                fGround = fGroundBelow;
                if (fGround == TER_NO_GROUND) {
                    fGround = Ter_GetLowestGroundHeight(pCourse, vPos);
                }
            }
            vPos[1] = fGround;
        }
    }
    // from the sun onto the plane y = fGround
    mToGround[0][0] = gSession.vSunPos[1] - fGround;
    mToGround[0][1] = 0.0f;
    mToGround[0][2] = 0.0f;
    mToGround[0][3] = 0.0f;
    mToGround[1][0] = -gSession.vSunPos[0];
    mToGround[1][1] = -fGround;
    mToGround[1][2] = -gSession.vSunPos[2];
    mToGround[1][3] = -1.0f;
    mToGround[2][0] = 0.0f;
    mToGround[2][1] = 0.0f;
    mToGround[2][2] = gSession.vSunPos[1] - fGround;
    mToGround[2][3] = 0.0f;
    mToGround[3][0] = gSession.vSunPos[0] * fGround;
    mToGround[3][1] = gSession.vSunPos[1] * fGround;
    mToGround[3][2] = gSession.vSunPos[2] * fGround;
    mToGround[3][3] = gSession.vSunPos[1];
    // the bounds of the corners of its box on the ground
    for (i = 0, fX = pChar->vMin[0]; i < 2; i++, fX = pChar->vMax[0]) {
        for (j = 0, fY = pChar->vMin[1]; j < 2; j++, fY = pChar->vMax[1]) {
            for (k = 0, fZ = pChar->vMin[2]; k < 2; k++, fZ = pChar->vMax[2]) {
                vCorner[0] = fX;
                vCorner[1] = fY;
                vCorner[2] = fZ;
                vCorner[3] = 1.0f;
                LLMath_mat44fltMultiply(mToGround, (Vec4*)vCorner, (Vec4*)vOnGround);
                LLMath_Scale(1.0f / vOnGround[3], vOnGround, vOnGround);
                if (vOnGround[0] > fMaxX) {
                    fMaxX = vOnGround[0];
                }
                if (vOnGround[2] > fMaxZ) {
                    fMaxZ = vOnGround[2];
                }
                if (vOnGround[0] < fMinX) {
                    fMinX = vOnGround[0];
                }
                if (vOnGround[2] < fMinZ) {
                    fMinZ = vOnGround[2];
                }
            }
        }
    }
    vCenter[0] = 0.5f * fMinX + 0.5f * fMaxX;
    vCenter[1] = fGround;
    vCenter[2] = 0.5f * fMinZ + 0.5f * fMaxZ;
    vCenter[3] = 1.0f;
    fHalfX = fMaxX - vCenter[0];
    fHalfZ = fMaxZ - vCenter[2];
    LLMath_CopyVec(vCenter, pShadow->vCenter);
    pShadow->fHalfX = fHalfX;
    pShadow->fHalfZ = fHalfZ;
    // the shadow camera: the rectangle seen from above, scaled to fill the texture
    LLMath_IdentifyMat(mFromAbove);
    mFromAbove[0][0] = 1.0f / fHalfX;
    mFromAbove[2][2] = 0.0f;
    mFromAbove[1][1] = 0.0f;
    mFromAbove[2][2] = 0.0f;
    mFromAbove[2][1] = 1.0f / fHalfZ;
    mFromAbove[3][0] = -vCenter[0] / fHalfX;
    mFromAbove[3][1] = -vCenter[2] / fHalfZ;
    mFromAbove[3][2] = 1.0f / Math_Tan(0.5f * pShadow->pLens->fFov);
    LLMath_mat44fltMultiplyList(mFromAbove, mToGround, mWorldToView, 4);
    CA_vSetCameraWorldToViewMatrix(RC_spGetCurrentRenderCtxCamera(), mWorldToView);
    RC_UpdateCurrentScreenMatrices();
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, pShadow->nWidth, pShadow->nHeight, 0, DS_WRITE_ALPHA,
                                 RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_SetCameraMatrices();
    RenderState_SetDrawFlags(0);
    DS_vEnableZBufferUpdate(0);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetScissor(0, 0, pShadow->nWidth, pShadow->nHeight);
    Shadow_ClearDrawArea();
    RenderState_SetScissor(1, 1, pShadow->nWidth - 1, pShadow->nHeight - 1);
    RenderState_Flush();
    CharacterRender_RenderSetup(SKIN_DRAW_SHADOW);
    CharacterRender_Render(pChar, SKIN_DRAW_SHADOW);
    Shadow_CopyToTexture();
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

// Draws the shadow flat, where the menus' golfer stands (gpCrAPState's mModel): the rectangle pQuad (four
// corners around pCenter, 2*fHalfX by 2*fHalfZ), lifted by gShadowFlatLift, with the shadow texture across
// it. pCenter is moved to the corner with the highest x and z. Never runs, as no caller sets bFlat.
static void Shadow_DrawFlat(f32* pCenter, f32 (*pQuad)[4], f32 fHalfX, f32 fHalfZ) {
    u16           aIndices[4] = {0, 1, 2, 3};
    u32           aColors[4];
    DynRenderFill fill;
    f32           aUVs[4][2];
    f32           aPositions[4][3];
    SH_SShadowMgr* pShadow = gpShadow;
    f32           fScaleX;
    f32           fScaleZ;
    f32*          pUV;
    u32*          pColor;
    f32*          pPos;
    int           i;

    pCenter[0] += fHalfX;
    pCenter[2] += fHalfZ;
    fScaleX = 1.0f / (2.0f * fHalfX);
    fScaleZ = 1.0f / (2.0f * fHalfZ);
    pPos = aPositions[0];
    pColor = aColors;
    pUV = aUVs[0];
    for (i = 0; i < 4; i++, pPos += 3, pUV += 2, pColor++) {
        pPos[0] = pQuad[i][0];
        pPos[1] = gShadowFlatLift + pQuad[i][1];
        pPos[2] = pQuad[i][2];
        pPos[3] = 1.0f;     // one past the vertex; the next vertex overwrites it
        pUV[0] = fScaleX * (pCenter[0] - pPos[0]);
        pUV[1] = fScaleZ * (pCenter[2] - pPos[2]);
        *pColor = 0x80000000;
    }
    RC_vSetCurrentRenderCtxTransformationMatrix(gpCrAPState->mModel);
    RC_UpdateCurrentScreenMatrices();
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_FOG | DS_DRAW_BLENDED);
    RenderState_SetTexture(&pShadow->tex);
    RenderState_SetCameraMatrices();
    RenderState_SetClipMode(GX_CLIP_ENABLE);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_Flush();
    fill.nCount = 4;
    fill.nVerts = 4;
    fill.pDraws = NULL;
    fill.pIndices = aIndices;
    fill.pPos = aPositions[0];
    fill.pColor = aColors;
    fill.pTexCoord = aUVs[0];
    SD_FillShaderObject(&pShadow->aMeshes[SHADOW_MESH_GOLFERS], &fill, 1);
    SD_DrawShaderObject(&pShadow->aMeshes[SHADOW_MESH_GOLFERS]);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_GEQUAL);
    DS_vEnableZBufferUpdate(1);
}

// Draws the shadow texture onto the ground, over the rectangle the last
// Shadow_DrawCharacterIntoTexture found; nothing when that is more than 20 long or wide. The ground strips
// under the rectangle become mesh nMesh (SHADOW_MESH_*), each vertex lifted by gShadowMeshLift, with the
// texture across the rectangle. With bFlat, which no caller sets, Shadow_DrawFlat draws it instead.
void Shadow_DrawOnGround(TCharacter* pChar, int nMesh, u8 bFlat) {
    TGD_PolygonReference aGroundStrips[SHADOW_NUM_STRIPS];
    f32           aQuad[4][4];
    DynRenderFill fill;
    f32           vCenter[4];
    SH_SShadowMgr* pShadow = gpShadow;
    f32           fHalfX = pShadow->fHalfX;
    f32           fHalfZ = pShadow->fHalfZ;
    TGD_TerrainInfo*   pCourse;
    f32           fScaleX;
    f32           fScaleZ;
    f32           fMaxX;
    f32           fMaxZ;
    f32           fFromMaxX;
    f32           fFromMaxZ;
    int           nGroundStrips;
    int           nVert;
    int           nStripVerts;
    int           i;
    TGD_PolygonReference*   pStrip;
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
    LLMath_CopyVec(pShadow->vCenter, vCenter);
    aQuad[0][0] += vCenter[0];
    aQuad[1][0] += vCenter[0];
    aQuad[2][0] += vCenter[0];
    aQuad[3][0] += vCenter[0];
    aQuad[0][1] += vCenter[1];
    aQuad[1][1] += vCenter[1];
    aQuad[2][1] += vCenter[1];
    aQuad[3][1] += vCenter[1];
    aQuad[0][2] += vCenter[2];
    aQuad[1][2] += vCenter[2];
    aQuad[2][2] += vCenter[2];
    aQuad[3][2] += vCenter[2];
    if (bFlat) {
        Shadow_DrawFlat(vCenter, aQuad, fHalfX, fHalfZ);
        return;
    }
    pCourse = Ter_GetTGD();
    if (pCourse == NULL) {
        return;
    }
    nGroundStrips = Ter_GetGroundPolyList(pCourse, aQuad[0], aQuad[1], aQuad[2], aQuad[3], aGroundStrips,
                                          SHADOW_NUM_STRIPS, MATERIAL_NO_SHADOW);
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
    RenderState_SetTexture(&pShadow->tex);
    RenderState_Flush();

    fScaleX = 1.0f / (2.0f * fHalfX);
    fScaleZ = 1.0f / (2.0f * fHalfZ);
    fMaxX = vCenter[0] + fHalfX;
    fMaxZ = vCenter[2] + fHalfZ;
    nVerts = 0;
    nStrips = 0;
    for (i = 0; i < nGroundStrips; i++) {
        pStrip = &aGroundStrips[i];
        nStripVerts = pStrip->nTris + 2;
        if (nVerts + nStripVerts > SHADOW_NUM_VERTS || nStrips >= SHADOW_NUM_STRIPS) {
            continue;
        }
        for (j = 0; j < nStripVerts; j++) {
            nVert = nVerts + j;
            pVert = pCourse->pVerts[(pStrip->nVertexHi << 16) + pStrip->nVertex] + j * 3;
            gpShadowPositions[nVert * 3 + 0] = pVert[0];
            gpShadowPositions[nVert * 3 + 1] = pVert[1] + gShadowMeshLift;
            gpShadowPositions[nVert * 3 + 2] = pVert[2];
            fFromMaxX = fMaxX - pVert[0];
            fFromMaxZ = fMaxZ - pVert[2];
            gpShadowColors[nVert * 4 + 0] = 0;
            gpShadowColors[nVert * 4 + 1] = 0;
            gpShadowColors[nVert * 4 + 2] = 0;
            gpShadowColors[nVert * 4 + 3] = 0x80;
            gpShadowTexCoords[nVert * 2 + 0] = fFromMaxX * fScaleX;
            gpShadowTexCoords[nVert * 2 + 1] = fFromMaxZ * fScaleZ;
            gpShadowIndices[nVert] = nVert;
        }
        gpShadowStrips[nStrips].nPrim = DYNRENDER_PRIM_TRIANGLE_STRIP;
        gpShadowStrips[nStrips].nStart = nVerts;
        gpShadowStrips[nStrips].nCount = nStripVerts;
        nStrips++;
        nVerts += nStripVerts;
    }
    if (nStrips > gShadowMostStrips) {
        gShadowMostStrips = nStrips;
    }
    if (nVerts > gShadowMostVerts) {
        gShadowMostVerts = nVerts;
    }
    fill.nCount = nStrips;
    fill.nVerts = nVerts;
    fill.pDraws = gpShadowStrips;
    fill.pIndices = gpShadowIndices;
    fill.pPos = gpShadowPositions;
    fill.pColor = gpShadowColors;
    fill.pTexCoord = gpShadowTexCoords;
    SD_FillShaderObject(&pShadow->aMeshes[nMesh], &fill, 1);
    SD_DrawShaderObject(&pShadow->aMeshes[nMesh]);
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

// dest becomes src2 + src1 (x, y, z and w).
static asm void LLMath_Add(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 0, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 0, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 0, 0
    blr
}

// Sets the lens's world-to-view matrix and its inverse, unscaled. NULL, which the one caller never
// passes, gives the identity.
static void CA_vSetCameraWorldToViewMatrix(CA_SCamera* pLens, f32 (*mWorldToView)[4]) {
    if (mWorldToView == NULL) {
        LLMath_IdentifyMat(pLens->mViewToWorld);
        LLMath_IdentifyMat(pLens->mWorldToView);
    } else {
        LLMath_CopyMat44(mWorldToView, pLens->mWorldToView);
        LLMath_InvertNormalized(mWorldToView, pLens->mViewToWorld);
    }
    CA_vSetDefaultScalingVectors(pLens);
}
