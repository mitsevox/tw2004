// GoGrass.c: the grass around the camera in a single view. Each frame it picks the cells of the hole's grass
// grid that are near and in view, has the grass shader object build their blades in buffers, and draws them,
// colored by a picture of the ground taken from above (the top texture).

#include "game_types.h"
#include "platform.h"
#include "grassshader.h"
#include "golfer.h"
#include "endian.h"
#include "gx.h"
#include "charstate.h"
#include "shaderdata.h"

// fake match: the aligned attributes here and on gGrassCellMesh make gaps the types alone do not
static GrassManager gGrassMgr __attribute__((aligned(8)));
static GXTexObj gGrassTopTexObj;
static UObjMesh gGrassCellMesh __attribute__((aligned(32)));
static UObjMeshInfo gGrassCellMeshInfo;    // holds a grid cell's bounding sphere, to test if it is in view

static GrassManager* gpGrassMgr = &gGrassMgr;

static s32   gbGrassFrameSkipped;  // the first update after the hole's load has been skipped
static void* gpGrassTopTexPixels;  // gGrassTopTexObj's

static void Grass_UpdateTopTexture(void);
static void Grass_BuildVisibleList(void);
static void Grass_DrawTopTextureDebug(void);
static void Grass_BeginDraw(void);
static void Grass_EndDraw(void);
static void Grass_DrawBuffers(void);
static void Grass_PlaceCell(int nX, int nZ, int eClip, f32 fDistanceSquared);
static f32 Grass_Fmod(f32 x, f32 y);
static void LLMath_Add3(const f32* src1, const f32* src2, f32* dest);
static Sphere* Grass_GetObjBoundingSphere(UObjMesh* pObj);
static void Grass_DestroyTopCamera(void);
static void Grass_CopyTopTexture(void);
static void GrassRender_vBuildAndUploadOneTimeData(void);
static void Grass_QueueRelease(GrassBuffer* pBuffer);
static void Grass_LoadNetworkData(TNetwork* netPtr);
static void Grass_CreateTopCamera(void);
static void Grass_AimTopCamera(void);
static s32 Grass_AllocBuffers(void);
static void Grass_LoadStreamFile(TStreamData* pObject);
static int  Grass_CompareFarthestFirst(GrassBuffer** ppA, GrassBuffer** ppB);
static void Grass_AddFreeBuffer(GrassBuffer* pBuffer);
static GrassBuffer* Grass_TakeFreeBuffer(s32 nVerts);
static void Grass_ReleaseQueued(void);
static void Grass_FreeBuffers(void);

char gGrassTextureNames[GRASS_NUM_TEXTURES][8] = {"akgras1", "akgras2", "akgras3", "akgras4"};
f32 gGrassTopClearColor[4] = {0.21f, 0.31f, 0.1f, 1.0f};    // the ground's color where no grass patch is
// A rectangle over the whole view: its top left and bottom right corners, and its texture coordinates.
f32 gGrassTopQuad[8] = {0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
f32 gGrassDebugColor[4] = {0.5f, 0.5f, 0.5f, 0.5f};
f32 gGrassDebugQuadPos[8] = {0.5f, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f, 1.0f};
f32 gGrassDebugQuadUV[8] = {0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};

// fake match: never called, orders the float constants
static f32 Grass_OrderConstants(f32 x) {
    return x + 1.0f;
}

// Sets the grass up for a round: the loader of its networks, and its settings.
void Grass_InitModule(void) {
    gpGrassMgr->pStreamData = NULL;
    gpGrassMgr->nNetworks = 0;
    Network_RegisterLoadNetworkCallback(NETWORK_TYPE_GRASS, Grass_LoadNetworkData);
    gpGrassMgr->bUpdateOn = 1;
    gpGrassMgr->bDrawOn = 1;
    gpGrassMgr->nUnread3 = 1;
    gpGrassMgr->fDrawRadius = 4.9f;
    gpGrassMgr->fUnreadDrawSetting = 128.0f;
    gpGrassMgr->fColorLevel = 128.0f;
    gpGrassMgr->fLookColorLevel = 128.0f;
    gpGrassMgr->fFadeLength = 1.5f;
    gpGrassMgr->fFadeStart = 2.6f;
    gpGrassMgr->nUnread1 = 10;
    gpGrassMgr->fRowOffsetRange = 2.5914f;
    gpGrassMgr->fLastRowOffsetRange = 2.5914f;
    gpGrassMgr->fUnreadCellSizeX = GRASS_CELL_SIZE;
    gpGrassMgr->fUnreadCellSizeZ = GRASS_CELL_SIZE;
    gpGrassMgr->fTopCameraHeight = 500.0f;
    gpGrassMgr->fBladeTexWidth = 0.6f;
    gpGrassMgr->fBladeHeight = 0.13f;
    gpGrassMgr->bDebugTopTexture = 0;
    gpGrassMgr->nTiles = 0;
    gpGrassMgr->nUnread2 = 0;
    gpGrassMgr->nCurrentList = 0;
    gpGrassMgr->fCenterAhead = 0.0f;
    gpGrassMgr->fLookYMax = 0.0f;
    gpGrassMgr->fLookYMin = -0.36f;
    gpGrassMgr->bTopTextureOn = 1;
    gpGrassMgr->fSwayAngle = 0.78f;
    gpGrassMgr->fSwayStepScale = 0.16f;
    gpGrassMgr->fSwayPhase = 0.0f;
    gpGrassMgr->fSwaySpeed = 0.025f;
    gpGrassMgr->fSwayAmplitude = 0.025f;
    gpGrassMgr->nTexture = 0;
    gpGrassMgr->nGridMinX = -500;
    gpGrassMgr->nGridMinZ = -500;
    gpGrassMgr->nGridWidth = 1000;
    gpGrassMgr->nGridLength = 1000;
    gpGrassMgr->aRowOffsets[0] = 1.19f;
    gpGrassMgr->aRowOffsets[1] = 0.168f;
    gpGrassMgr->aRowOffsets[2] = 0.49f;
    gpGrassMgr->aRowOffsets[3] = 0.308f;
    gpGrassMgr->aRowOffsets[4] = 0.981f;
    gpGrassMgr->aRowOffsets[5] = 0.06f;
    gpGrassMgr->aRowOffsets[6] = 0.685f;
    gpGrassMgr->aRowOffsets[7] = 0.272f;
    GxUtil_InitTexture(&gpGrassMgr->unreadTexture, 256, 256, GxUtil_GetScreenCopyPixels(), NULL,
                       GX_TF_RGBA8, GX_TL_IA8, GX_CLAMP, GX_CLAMP);
    gbGrassFrameSkipped = 0;
}

void Grass_CloseModule_Empty(void) {
}

// Frees the hole's grass, when it has any: its buffers, its file and the top camera.
void Grass_DeInitForHole(void) {
    int i;
    if (gpGrassMgr->pStreamData != NULL) {
        DL_vWaitForEndOfDrawing();
        for (i = 0; i < gpGrassMgr->aNumVisibleBuffers[gpGrassMgr->nCurrentList]; i++) {
            Grass_QueueRelease(gpGrassMgr->apVisibleBuffers[gpGrassMgr->nCurrentList][i]);
        }
        Grass_ReleaseQueued();
        Circular_MemFreeFunc(gpGrassMgr->pStreamData);
        gpGrassMgr->pStreamData = NULL;
        Grass_FreeBuffers();
        Grass_DestroyTopCamera();
        gbGrassFrameSkipped = 0;
    }
    gpGrassMgr->nNetworks = 0;
}

// Takes the grass file of a hole that is about to stream in, if the hole may have grass.
void Grass_RegisterStreamClients(void) {
    if (HwsRender_IsGrassAllowed()) {
        Stream_RegisterLoadChunkCallback('gras', Grass_LoadStreamFile);
    }
}

void Grass_UnRegisterStreamClients(void) {
    if (HwsRender_IsGrassAllowed()) {
        Stream_UnregisterLoadChunkCallback('gras');
    }
}

// Takes in a grass network. What counts is the data after its nodes, which is byte-swapped in place; the
// first network's gives the blades' height and texture.
static void Grass_LoadNetworkData(TNetwork* netPtr) {
    u8* pData;
    gpGrassMgr->apNetworks[gpGrassMgr->nNetworks] = netPtr;
    gpGrassMgr->apNetworkData[gpGrassMgr->nNetworks] =
        (GrassNetworkData*)((u8*)netPtr->aNodes + netPtr->nNumNodes * sizeof(TNode));
    pData = (u8*)gpGrassMgr->apNetworkData[gpGrassMgr->nNetworks];
    BYTESWAP_SWAPDATA(&pData, pData, sizeof(GrassNetworkData), sizeof(u32));
    gpGrassMgr->fBladeHeight = gpGrassMgr->apNetworkData[0]->fBladeHeight;
    gpGrassMgr->nTexture = gpGrassMgr->apNetworkData[0]->nTexture;
    gpGrassMgr->nNetworks++;
}

// Takes in the hole's grass file: makes the buffers and the top camera, and finds the grid's cells and the
// tiles in the file. A file of another version has its grid placed by the defaults.
static void Grass_LoadStreamFile(TStreamData* pObject) {
    u8* pCur;
    u8* pRows;
    s32 nRowsSize;
    s32 nCells;
    int i;

    gpGrassMgr->pStreamData = pObject;
    pCur = pObject->pData;
    Grass_AllocBuffers();
    Grass_CreateTopCamera();
    nRowsSize = ((GrassFileBlock*)pCur)->nSize;
    pCur += sizeof(GrassFileBlock);
    pRows = pCur;
    pCur += nRowsSize;
    if (((GrassFileHeader*)pCur)->nVersion == GRASS_FILE_VERSION) {
        gpGrassMgr->nGridMinX = ((GrassFileHeader*)pCur)->nGridMinX;
        gpGrassMgr->nGridMinZ = ((GrassFileHeader*)pCur)->nGridMinZ;
        gpGrassMgr->nGridWidth = ((GrassFileHeader*)pCur)->nGridWidth;
    } else {
        gpGrassMgr->nGridMinX = -500;
        gpGrassMgr->nGridMinZ = -500;
        gpGrassMgr->nGridWidth = 400;
    }
    nCells = ((GrassFileHeader*)pCur)->nCells;
    pCur += sizeof(GrassFileHeader);
    gpGrassMgr->nGridLength = nCells / gpGrassMgr->nGridWidth;
    gpGrassMgr->pCellTiles = (s16*)pCur;
    pCur += nCells * sizeof(s16);
    gpGrassMgr->nTiles = ((GrassFileBlock*)pCur)->nSize;
    gpGrassMgr->pTiles = (GrassTile*)(pCur + sizeof(GrassFileBlock));
    for (i = 0; i < gpGrassMgr->nTiles; i++) {
        gpGrassMgr->pTiles[i].aSetData[0] += (u32)pRows;
        gpGrassMgr->pTiles[i].aSetData[1] += (u32)pRows;
    }
}

// Sorts the visible buffers from the farthest to the nearest, so that the nearer blend over the farther.
static int Grass_CompareFarthestFirst(GrassBuffer** ppA, GrassBuffer** ppB) {
    f32 fA = (*ppA)->fDistanceSquared;
    f32 fB = (*ppB)->fDistanceSquared;

    if (fA < fB) {
        return 1;
    }
    if (fA >= fB) {
        return -1;
    }
    return 0;
}

// Readies the view's grass before the hole is drawn: picks and builds the cells to draw, takes the picture
// of the ground below them, and moves the sway on. Not while the three-screen camera is on, nor the first
// time after the hole's load.
void Grass_UpdateView(void) {
    f32 vSway[4];
    int i;
    f32 fSin;
    f32 fCos;

    if (gpGrassMgr->pStreamData == NULL) {
        return;
    }
    if (!gpGrassMgr->bUpdateOn) {
        return;
    }
    if (!gbGrassFrameSkipped) {
        gbGrassFrameSkipped = 1;
        return;
    }
    if (GolfCamera_bIs3ScreenCamOn()) {
        return;
    }
    if (gpGrassMgr->fRowOffsetRange != gpGrassMgr->fLastRowOffsetRange) {
        for (i = 0; i < GRASS_NUM_ROW_OFFSETS; i++) {
            gpGrassMgr->aRowOffsets[i] = gpGrassMgr->fRowOffsetRange * Misc_RandFuncf(RANDOM_PRESENTATION);
        }
        gpGrassMgr->fLastRowOffsetRange = gpGrassMgr->fRowOffsetRange;
    }
    Grass_ReleaseQueued();
    Grass_BuildVisibleList();
    Grass_AimTopCamera();
    if (gpGrassMgr->bTopTextureOn) {
        Grass_UpdateTopTexture();
    }
    // One wave over the sway offsets, back and forth along the line at fSwayAngle.
    fSin = sinf(gpGrassMgr->fSwayAngle);
    fCos = cosf(gpGrassMgr->fSwayAngle);
    for (i = 0; i < GRASS_NUM_SWAYS; i++) {
        vSway[0] = fCos * gpGrassMgr->fSwayAmplitude *
                   sinf(gpGrassMgr->fSwayPhase + 2.0f * PI * ((f32)i / (f32)GRASS_NUM_SWAYS));
        vSway[1] = 0.0f;
        vSway[2] = fSin * gpGrassMgr->fSwayAmplitude *
                   sinf(gpGrassMgr->fSwayPhase + 2.0f * PI * ((f32)i / (f32)GRASS_NUM_SWAYS));
        vSway[3] = 0.0f;
        LLMath_CopyVec(vSway, gpGrassMgr->aSwayOffsets[i]);
    }
    gpGrassMgr->fSwayStepX = 16.0f * gpGrassMgr->fSwayStepScale * fCos;
    gpGrassMgr->fSwayStepZ = 16.0f * gpGrassMgr->fSwayStepScale * fSin;
    gpGrassMgr->fSwayPhase = gpGrassMgr->fSwayPhase + 60.0f * (gpGrassMgr->fSwaySpeed * gSession.fFrameTime);
    if (gpGrassMgr->fSwayPhase > 2.0f * PI) {
        gpGrassMgr->fSwayPhase = gpGrassMgr->fSwayPhase - 2.0f * PI;
    }
}

// Draws the view's grass, after the hole; not while the three-screen camera is on.
void Grass_Draw(void) {
    if (gpGrassMgr->pStreamData != NULL && gpGrassMgr->bDrawOn && !GolfCamera_bIs3ScreenCamOn()) {
        Grass_BeginDraw();
        Grass_DrawBuffers();
        Grass_EndDraw();
        if (gpGrassMgr->bDebugTopTexture) {
            Grass_DrawTopTextureDebug();
        }
    }
}

// Makes the top camera: 20 x 20 yards of ground, without perspective, on a frame buffer as big as the top
// texture.
static void Grass_CreateTopCamera(void) {
    gpGrassMgr->pLens = CA_spCreateCamera();
    gpGrassMgr->pFrameBuf = FB_spCreateFrameBuffer();
    gpGrassMgr->pViewport = VM_spCreateViewport();
    FB_vSetFrameBuffer(gpGrassMgr->pFrameBuf, 0.0f, 0.0f, GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE,
                       1.0f, 1.0f);
    VM_vSetViewportRect(gpGrassMgr->pViewport, 0.0f, 0.0f, 1.0f, 1.0f);
    VM_vSetViewportRatios(gpGrassMgr->pViewport, 1.0f, 1.0f);
    CA_vSetDefaultCamera(gpGrassMgr->pLens);
    CA_vSetCameraProjectionMode(gpGrassMgr->pLens, CA_PROJECTION_FLAT);
    CA_vSetCameraFlatSize(gpGrassMgr->pLens, 20.0f, 20.0f);
    gpGrassMgr->pCamera =
        RC_spCreateRenderCtx(gpGrassMgr->pLens, gpGrassMgr->pFrameBuf, gpGrassMgr->pViewport);
}

static void Grass_DestroyTopCamera(void) {
    FB_vReleaseFrameBuffer(gpGrassMgr->pFrameBuf);
    CA_vReleaseCamera(gpGrassMgr->pLens);
    VM_vReleaseViewport(gpGrassMgr->pViewport);
    RC_vReleaseRenderCtx(gpGrassMgr->pCamera);
}

// Points the top camera straight down, the corner of its view over the placed cells' least x and z.
static void Grass_AimTopCamera(void) {
    f32 vEye[4];
    f32 vLookPoint[4];
    f32 fX;
    f32 fZ;

    RC_spGetCurrentRenderCtxCamera();
    fX = 0.5f * gpGrassMgr->pLens->fFlatWidth + gpGrassMgr->fMinX;
    fZ = 0.5f * gpGrassMgr->pLens->fFlatHeight + gpGrassMgr->fMinZ;
    vEye[0] = fX;
    vEye[1] = gpGrassMgr->fTopCameraHeight;
    vEye[2] = fZ;
    vEye[3] = 1.0f;
    vLookPoint[0] = fX;
    vLookPoint[1] = gpGrassMgr->fTopCameraHeight - 1.0f;
    vLookPoint[2] = fZ;
    vLookPoint[3] = 1.0f;
    Camera_SetCameraPositionAndTarget(gpGrassMgr->pLens, vEye, vLookPoint);
}

// Makes the top texture, for a hole that may have grass.
void Grass_CreateTopTexture(void) {
    gpGrassTopTexPixels = Circular_MemAllocFunc(
        GXGetTexBufferSize(GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE, GX_TF_RGB565, 0, 0),
        MEMTYPE_LOW, 32, "GoGrass.c", 1311);
    GXInitTexObj(&gGrassTopTexObj, gpGrassTopTexPixels, GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE,
                 GX_TF_RGB565, GX_CLAMP, GX_CLAMP, 0);
}

void Grass_DestroyTopTexture(void) {
    if (gpGrassTopTexPixels != NULL) {
        Circular_MemFreeFunc(gpGrassTopTexPixels);
    }
    gpGrassTopTexPixels = NULL;
}

// Copies the top left corner of the frame being drawn into the top texture.
static void Grass_CopyTopTexture(void) {
    GXSetTexCopySrc(0, 0, GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE);
    GXSetTexCopyDst(GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE, GX_TF_RGB565, 0);
    GXCopyTex(gpGrassTopTexPixels, 0);
    GXPixModeSync();
    GXInvalidateTexAll();
}

// Takes the picture of the ground below the grass: draws the terrain's grass patches through the top camera
// into a corner of the frame, copies that to the top texture, and puts the view's camera and screen back.
static void Grass_UpdateTopTexture(void) {
    u8 bOldManageZUpdate;
    struct RC_SRenderCtx* pViewCamera;

    pViewCamera = RC_spGetCurrentRenderCtx();
    RC_vSetCurrentRenderCtx(gpGrassMgr->pCamera);
    DS_vEnableZBufferUpdate(0);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 128);
    RenderState_SetRenderSurface(RENDERSURFACE_OFFSCREEN, GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE, 0,
                                 DS_WRITE_ALL, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetScissor(0, 0, GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE);
    RenderView_SetScreenSize(GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE, 1.0f, 1.0f);
    RC_ApplyCurrentViewport();
    RenderView_SetFullViewport();
    RC_UpdateCurrentScreenMatrices();
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_SetCameraMatrices();
    RenderState_Flush();
    PR_vSetCurrentUsage(PR_USAGE_2D);
    RenderState_SetDrawFlags(0);
    PR_vSetCurrentColor(gGrassTopClearColor);
    DS_vEnableZBufferUpdate(0);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 128);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, gGrassTopQuad, NULL, gGrassTopQuad, 2);
    bOldManageZUpdate = Ter_SetManageZUpdate(0);
    Ter_DrawGrassGround();
    Ter_SetManageZUpdate(bOldManageZUpdate);
    Grass_CopyTopTexture();
    RC_vSetCurrentRenderCtx(pViewCamera);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RC_UpdateCurrentScreenMatrices();
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetCameraMatrices();
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetScissor(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    RenderView_SetScreenSize(SCREEN_WIDTH, SCREEN_HEIGHT, 1.0f, 1.0f);
    RC_ApplyCurrentViewport();
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 128);
    DS_vEnableZBufferUpdate(1);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_Flush();
}

// Shows the top texture in the top right quarter of the screen, for debugging; never called in play, since
// bDebugTopTexture is never set.
static void Grass_DrawTopTextureDebug(void) {
    PR_vSetCurrentUsage(PR_USAGE_2D);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED);
    PR_vSetCurrentColor(gGrassDebugColor);
    DS_vEnableZBufferUpdate(0);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 128);
    GXLoadTexObj(&gGrassTopTexObj, GX_TEXMAP0);
    GXSetNumTexGens(1);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GXSetNumTevStages(1);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, gGrassDebugQuadPos, NULL, gGrassDebugQuadUV, 2);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 128);
    RenderState_Flush();
}

static void Grass_BeginDraw(void) {
    RC_UpdateCurrentScreenMatrices();
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetClipMode(GX_CLIP_ENABLE);
    RenderState_SetCameraMatrices();
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 128);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    RenderState_Flush();
    GrassRender_vBuildAndUploadOneTimeData();
}

// Sets up how the grass is drawn and hands the shader object what all cells share. A pixel's color is the
// ground's from the top texture plus the blades' texture's; its opacity is twice the blades'
// texture's times the vertex's. Runs each time the grass is drawn.
static void GrassRender_vBuildAndUploadOneTimeData(void) {
    u64 uHash = FEtm_PackName(gGrassTextureNames[gpGrassMgr->nTexture]);
    f32 fMinX;
    f32 fMinZ;

    TG_iFindTextureGroupAndTexture(uHash, &gpGrassMgr->pBank, &gpGrassMgr->pTex);
    ShaderData_SetTexture(gpGrassMgr->pBank, gpGrassMgr->pTex, 1);
    GXLoadTexObj(&gGrassTopTexObj, GX_TEXMAP2);
    GXSetNumTexGens(2);
    GXSetNumTevStages(3);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD1, GX_TEXMAP2, GX_COLOR0A0);
    GXSetTevOrder(GX_TEVSTAGE1, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GXSetTevOrder(GX_TEVSTAGE2, GX_TEXCOORD0, GX_TEXMAP1, GX_COLOR0A0);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_ONE, GX_CC_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_KONST, GX_CA_KONST, GX_CA_ZERO);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
    GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_TEXC, GX_CC_ONE, GX_CC_CPREV);
    GXSetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
    GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_KONST, GX_CA_KONST, GX_CA_ZERO);
    GXSetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
    GXSetTevColorIn(GX_TEVSTAGE2, GX_CC_ZERO, GX_CC_CPREV, GX_CC_ONE, GX_CC_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE2, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
    GXSetTevAlphaIn(GX_TEVSTAGE2, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
    GXSetTevAlphaOp(GX_TEVSTAGE2, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
    fMinX = gpGrassMgr->pLens->mViewToWorld[3][0] - 0.5f * gpGrassMgr->pLens->fFlatWidth;
    fMinZ = gpGrassMgr->pLens->mViewToWorld[3][2] - 0.5f * gpGrassMgr->pLens->fFlatHeight;
    gpGrassMgr->aTopTexGen[0][0] = 1.0f + fMinX / gpGrassMgr->pLens->fFlatWidth;
    gpGrassMgr->aTopTexGen[0][1] = 1.0f + fMinZ / gpGrassMgr->pLens->fFlatHeight;
    gpGrassMgr->aTopTexGen[0][2] = 1.0f;
    gpGrassMgr->aTopTexGen[0][3] = 1.0f;
    gpGrassMgr->aTopTexGen[1][0] = -1.0f / gpGrassMgr->pLens->fFlatWidth;
    gpGrassMgr->aTopTexGen[1][1] = -1.0f / gpGrassMgr->pLens->fFlatHeight;
    gpGrassMgr->aTopTexGen[1][2] = 0.0f;
    gpGrassMgr->aTopTexGen[1][3] = 0.0f;
    gpGrassMgr->aFade[0][0] = 0.0f;
    gpGrassMgr->aFade[0][1] = 0.0f;
    gpGrassMgr->aFade[0][2] = 0.0f;
    gpGrassMgr->aFade[0][3] = 1.0f + gpGrassMgr->fFadeStart;
    gpGrassMgr->aFade[1][0] = 1.0f;
    gpGrassMgr->aFade[1][1] = 1.0f;
    gpGrassMgr->aFade[1][2] = 1.0f;
    gpGrassMgr->aFade[1][3] = -1.0f / gpGrassMgr->fFadeLength;
    gpGrassMgr->vUnreadLookColor[0] = gpGrassMgr->fLookColorLevel * gpGrassMgr->fLookYFraction / 255.0f;
    gpGrassMgr->vUnreadLookColor[1] = gpGrassMgr->fLookColorLevel * gpGrassMgr->fLookYFraction / 255.0f;
    gpGrassMgr->vUnreadLookColor[2] = gpGrassMgr->fLookColorLevel * gpGrassMgr->fLookYFraction / 255.0f;
    gpGrassMgr->vUnreadLookColor[3] = 0.5f;
    gpGrassMgr->vUnreadColor[0] = gpGrassMgr->fColorLevel / 255.0f;
    gpGrassMgr->vUnreadColor[1] = gpGrassMgr->fColorLevel / 255.0f;
    gpGrassMgr->vUnreadColor[2] = gpGrassMgr->fColorLevel / 255.0f;
    gpGrassMgr->vUnreadColor[3] = 0.5f;
    SD_vSetGrassParamsOnce(gpGrassMgr->vUnreadColor, gpGrassMgr->vUnreadLookColor, gpGrassMgr->aTopTexGen,
                           gpGrassMgr->aRowOffsets, gpGrassMgr->aFade, gpGrassMgr->aSwayOffsets,
                           gpGrassMgr->fSwayStepX, gpGrassMgr->fSwayStepZ);
    RenderState_Flush();
}

static void Grass_EndDraw(void) {
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 128);
    DS_vEnableZBufferUpdate(1);
    RenderState_Flush();
}

// Draws the visible cells in two passes: all their rows along x, then all along z. A pass is the more opaque
// the squarer its rows are to the camera, and draws them in the order that puts the far rows first.
static void Grass_DrawBuffers(void) {
    f32 vLook[4];
    s32 nSet;
    int i;
    GrassBuffer* pBuffer;
    s32 nBuffers;
    CA_SCamera* pLens = RC_spGetCurrentRenderCtxCamera();

    nBuffers = gpGrassMgr->aNumVisibleBuffers[gpGrassMgr->nCurrentList];
    LLMath_CopyVec(pLens->mViewToWorld[2], vLook);
    vLook[1] = 0.0f;
    if (vLook[0] != 0.0f || vLook[1] != 0.0f || vLook[2] != 0.0f) {
        LLMath_Normalize3(vLook, vLook);
    }
    if (vLook[2] < 0.0f) {
        gpGrassMgr->params.aSetRuns[0] = 0;
    } else {
        gpGrassMgr->params.aSetRuns[0] = 1;
    }
    if (vLook[0] < 0.0f) {
        gpGrassMgr->params.aSetRuns[1] = 0;
    } else {
        gpGrassMgr->params.aSetRuns[1] = 1;
    }
    gpGrassMgr->params.aSetAlphas[0] = fabs(vLook[2]);
    gpGrassMgr->params.aSetAlphas[1] = fabs(vLook[0]);
    gpGrassMgr->params.aOriginAndTexWidth[2] = gpGrassMgr->fBladeTexWidth;
    gpGrassMgr->params.fUnread = gpGrassMgr->fUnreadDrawSetting;
    gpGrassMgr->params.fBladeHeight = gpGrassMgr->fBladeHeight;
    for (nSet = 0; nSet < GRASS_NUM_SETS; nSet++) {
        for (i = 0; i < nBuffers; i++) {
            pBuffer = gpGrassMgr->apVisibleBuffers[gpGrassMgr->nCurrentList][i];
            gpGrassMgr->params.aOriginAndTexWidth[0] = pBuffer->fX;
            gpGrassMgr->params.aOriginAndTexWidth[1] = pBuffer->fZ;
            gpGrassMgr->params.nSet = nSet;
            SD_SetShaderTypeParameters(SD_TYPE_GRASS, &gpGrassMgr->params);
            ObjPart_Draw(&pBuffer->part);
        }
    }
}

// Puts the grass of grid cell (nX, nZ) in the list of cells to draw. The buffer it had in the last list is
// used again, else a free one is filled; with none free the cell goes without grass.
static void Grass_PlaceCell(int nX, int nZ, int eClip, f32 fDistanceSquared) {
    SD_SInitShaderObjectData_Grass desc;
    int i;
    u8 bFound;
    GrassBuffer* pOld;
    f32 fX;
    f32 fZ;
    GrassBuffer* pBuffer;
    s32 nList;
    int nTile;

    nTile = gpGrassMgr->pCellTiles[nX + nZ * gpGrassMgr->nGridWidth];
    fX = GRASS_CELL_SIZE * (f32)nX + (f32)gpGrassMgr->nGridMinX;
    fZ = GRASS_CELL_SIZE * (f32)nZ + (f32)gpGrassMgr->nGridMinZ;
    nList = gpGrassMgr->nCurrentList;
    bFound = 0;
    for (i = 0; i < gpGrassMgr->aNumVisibleBuffers[1 - nList] && !bFound; i++) {
        pOld = gpGrassMgr->apVisibleBuffers[1 - nList][i];
        if (fX == pOld->fX && fZ == pOld->fZ) {
            pBuffer = pOld;
            bFound = 1;
        }
    }
    if (!bFound) {
        // Each row is stored twice, in the two drawing orders, with 0x580 bytes to spare.
        pBuffer = Grass_TakeFreeBuffer((gpGrassMgr->pTiles[nTile].nVerts * (GRASS_NUM_RUNS * GRASS_VERT_SIZE)
                                        + 0x580) / GRASS_VERT_SIZE);
        if (pBuffer == NULL) {
            return;
        }
        pBuffer->fX = fX;
        pBuffer->fZ = fZ;
        pBuffer->pTile = &gpGrassMgr->pTiles[nTile];
        desc.pTile = pBuffer->pTile;
        desc.pVerts = pBuffer->pVerts;
        desc.nVerts = pBuffer->nVerts;
        desc.fX = pBuffer->fX;
        desc.fZ = pBuffer->fZ;
        desc.fBladeHeight = gpGrassMgr->fBladeHeight;
        ObjPart_Init(&pBuffer->part, NULL, SD_TYPE_GRASS, &desc);
    }
    pBuffer->bPlaced = 1;
    pBuffer->fDistanceSquared = fDistanceSquared;
    pBuffer->nPlacedKind = 1;
    if (pBuffer->nPlacedKind == 1) {
        gpGrassMgr->nUnreadPlaced++;
    } else {
        gpGrassMgr->nUnreadPlacedOther++;
    }
    gpGrassMgr->apVisibleBuffers[nList][gpGrassMgr->aNumVisibleBuffers[nList]] = pBuffer;
    gpGrassMgr->aNumVisibleBuffers[nList]++;
    if (pBuffer->fX < gpGrassMgr->fMinX) {
        gpGrassMgr->fMinX = pBuffer->fX;
    }
    if (pBuffer->fX > gpGrassMgr->fMaxX) {
        gpGrassMgr->fMaxX = pBuffer->fX;
    }
    if (pBuffer->fZ < gpGrassMgr->fMinZ) {
        gpGrassMgr->fMinZ = pBuffer->fZ;
    }
    if (pBuffer->fZ > gpGrassMgr->fMaxZ) {
        gpGrassMgr->fMaxZ = pBuffer->fZ;
    }
}

// Starts a new list of the cells to draw: those with grass around the camera that are in view, farthest
// first. The buffers of the last list that are not in the new one are queued to be freed.
static void Grass_BuildVisibleList(void) {
    f32 vFlat[4];
    f32 vLook[4];
    f32 vAhead[4];
    f32 vPos[4];
    f32 vCenter[4];
    f32 vSphere[4];
    int nX;
    int nZ;
    Sphere* pSphere;
    int eClip;
    CA_SCamera* pLens;
    GrassTile* pTile;
    s32 nOldList;
    int nRadius;
    int nCellX;
    int nCellZ;
    int i;
    f32 fX;
    f32 fZ;
    f32 fCellX;

    pLens = RC_spGetCurrentRenderCtxCamera();
    gpGrassMgr->nCurrentList = 1 - gpGrassMgr->nCurrentList;
    gpGrassMgr->aNumVisibleBuffers[gpGrassMgr->nCurrentList] = 0;
    nOldList = 1 - gpGrassMgr->nCurrentList;
    gpGrassMgr->fMinX = 10000.0f;
    gpGrassMgr->fMaxX = -10000.0f;
    gpGrassMgr->fMinZ = 10000.0f;
    gpGrassMgr->fMaxZ = -10000.0f;
    for (i = 0; i < gpGrassMgr->aNumVisibleBuffers[nOldList]; i++) {
        gpGrassMgr->apVisibleBuffers[nOldList][i]->bPlaced = 0;
    }
    gpGrassMgr->nUnreadPlaced = 0;
    gpGrassMgr->nUnreadPlacedOther = 0;
    nRadius = 1.0f + gpGrassMgr->fDrawRadius / GRASS_CELL_SIZE;
    vec4flt_Copy3(pLens->mViewToWorld[2], vLook);
    vec4flt_Copy3(vLook, vFlat);
    if (vLook[0] != 0.0f || vLook[1] != 0.0f || vLook[2] != 0.0f) {
        LLMath_Normalize3(vLook, vLook);
    }
    gpGrassMgr->fLookYFraction =
        (vLook[1] - gpGrassMgr->fLookYMin) / (gpGrassMgr->fLookYMax - gpGrassMgr->fLookYMin);
    if (gpGrassMgr->fLookYFraction < 0.0f) {
        gpGrassMgr->fLookYFraction = 0.0f;
    }
    if (gpGrassMgr->fLookYFraction > 1.0f) {
        gpGrassMgr->fLookYFraction = 1.0f;
    }
    vFlat[1] = 0.0f;
    if (vFlat[0] != 0.0f || vFlat[1] != 0.0f || vFlat[2] != 0.0f) {
        LLMath_Normalize3(vFlat, vFlat);
    }
    LLMath_CopyVec(pLens->mViewToWorld[3], vPos);
    LLMath_Scale(gpGrassMgr->fCenterAhead, vFlat, vAhead);
    LLMath_Add3(vAhead, vPos, vCenter);
    if (vCenter[0] < 0.0f) {
        fX = vCenter[0] - (GRASS_CELL_SIZE - (f32)fabs(Grass_Fmod(vCenter[0], GRASS_CELL_SIZE)));
    } else {
        fX = vCenter[0] - (f32)fabs(Grass_Fmod(vCenter[0], GRASS_CELL_SIZE));
    }
    if (vCenter[2] < 0.0f) {
        fZ = vCenter[2] - (GRASS_CELL_SIZE - (f32)fabs(Grass_Fmod(vCenter[2], GRASS_CELL_SIZE)));
    } else {
        fZ = vCenter[2] - (f32)fabs(Grass_Fmod(vCenter[2], GRASS_CELL_SIZE));
    }
    nCellX = (fX - (f32)gpGrassMgr->nGridMinX) / GRASS_CELL_SIZE;
    nCellZ = (fZ - (f32)gpGrassMgr->nGridMinZ) / GRASS_CELL_SIZE;
    gGrassCellMesh.pInfo = &gGrassCellMeshInfo;
    pSphere = Grass_GetObjBoundingSphere(&gGrassCellMesh);
    for (nX = nCellX - nRadius; nX <= nCellX + nRadius; nX++) {
        fCellX = GRASS_CELL_SIZE * (f32)nX;
        for (nZ = nCellZ - nRadius; nZ <= nCellZ + nRadius; nZ++) {
            if (nX < 0 || nX >= gpGrassMgr->nGridWidth || nZ < 0 || nZ >= gpGrassMgr->nGridLength) {
                continue;
            }
            if (gpGrassMgr->pCellTiles[nX + nZ * gpGrassMgr->nGridWidth] == GRASS_NO_TILE) {
                continue;
            }
            pTile = &gpGrassMgr->pTiles[gpGrassMgr->pCellTiles[nX + nZ * gpGrassMgr->nGridWidth]];
            // The sphere around the cell's grass; 3.125 is half a cell squared, along x and along z.
            pSphere->radius = Math_Sqrt(
                3.125f + (0.5f * (pTile->fMaxHeight + gpGrassMgr->fBladeHeight - pTile->fMinHeight)) *
                             (0.5f * (pTile->fMaxHeight + gpGrassMgr->fBladeHeight - pTile->fMinHeight)));
            pSphere->x = GRASS_CELL_SIZE / 2.0f + ((f32)gpGrassMgr->nGridMinX + fCellX);
            pSphere->y = 0.5f * (gpGrassMgr->fBladeHeight + (pTile->fMinHeight + pTile->fMaxHeight));
            pSphere->z = GRASS_CELL_SIZE / 2.0f + (GRASS_CELL_SIZE * (f32)nZ + (f32)gpGrassMgr->nGridMinZ);
            eClip = LLObj_ClipObject(&gGrassCellMesh, RC_spGetCurrentRenderCtx(),
                                CLIP_TO_VIEW, ViewController_GetCameraControl(
                                        gTerRenderer.iCurrentViewContext)->vViewScale[1]);
            if (eClip == CLIP_OUT_OF_VIEW) {
                continue;
            }
            vec4flt_Copy3(&pSphere->x, vSphere);
            Grass_PlaceCell(nX, nZ, eClip, LLMath_SquareDistanceBetween3(vSphere, vPos));
        }
    }
    qsort(gpGrassMgr->apVisibleBuffers[gpGrassMgr->nCurrentList],
          gpGrassMgr->aNumVisibleBuffers[gpGrassMgr->nCurrentList], sizeof(GrassBuffer*),
          (s32 (*)(const void*, const void*))Grass_CompareFarthestFirst);
    for (i = 0; i < gpGrassMgr->aNumVisibleBuffers[nOldList]; i++) {
        if (!gpGrassMgr->apVisibleBuffers[nOldList][i]->bPlaced) {
            Grass_QueueRelease(gpGrassMgr->apVisibleBuffers[nOldList][i]);
        }
    }
}

static void Grass_AddFreeBuffer(GrassBuffer* pBuffer) {
    int i;
    for (i = 0; i < GRASS_NUM_BUFFERS; i++) {
        if (gpGrassMgr->apFreeBuffers[i] == NULL) {
            gpGrassMgr->apFreeBuffers[i] = pBuffer;
            gpGrassMgr->nFreeBuffers++;
            return;
        }
    }
}

static void Grass_QueueRelease(GrassBuffer* pBuffer) {
    gpGrassMgr->apReleaseQueue[gpGrassMgr->nReleaseQueued] = pBuffer;
    gpGrassMgr->nReleaseQueued++;
}

// The smallest free buffer with room for nVerts vertices, no longer free; NULL when there is none.
static GrassBuffer* Grass_TakeFreeBuffer(s32 nVerts) {
    int i;
    int nBest = -1;
    GrassBuffer* pBest = NULL;
    GrassBuffer* pBuffer;

    if (gpGrassMgr->nFreeBuffers == 0) {
        return NULL;
    }
    for (i = 0; i < GRASS_NUM_BUFFERS; i++) {
        pBuffer = gpGrassMgr->apFreeBuffers[i];
        if (pBuffer != NULL && pBuffer->nVerts >= nVerts
            && (pBest == NULL || pBuffer->nVerts < pBest->nVerts)) {
            nBest = i;
            pBest = pBuffer;
        }
    }
    if (pBest != NULL) {
        gpGrassMgr->nFreeBuffers--;
        gpGrassMgr->apFreeBuffers[nBest] = NULL;
        return pBest;
    }
    return NULL;
}

// Frees the buffers queued for it.
static void Grass_ReleaseQueued(void) {
    while (gpGrassMgr->nReleaseQueued) {
        ObjPart_Shutdown(&gpGrassMgr->apReleaseQueue[gpGrassMgr->nReleaseQueued - 1]->part);
        Grass_AddFreeBuffer(gpGrassMgr->apReleaseQueue[gpGrassMgr->nReleaseQueued - 1]);
        gpGrassMgr->nReleaseQueued--;
    }
}

// Makes the grass buffers, all free. The answer, the bytes they take, is not used.
static s32 Grass_AllocBuffers(void) {
    s32 nBytes;
    s32 nVerts;
    s32 nSize;
    int i;

    gpGrassMgr->nReleaseQueued = 0;
    gpGrassMgr->nFreeBuffers = GRASS_NUM_BUFFERS;
    gpGrassMgr->nBuffers = GRASS_NUM_BUFFERS;
    gpGrassMgr->aNumVisibleBuffers[0] = 0;
    gpGrassMgr->aNumVisibleBuffers[1] = 0;
    gpGrassMgr->pBuffers = Circular_MemAllocFunc(GRASS_NUM_BUFFERS * sizeof(GrassBuffer), MEMTYPE_LOW, 16,
                                                 "GoGrass.c", 3707);
    gpGrassMgr->apVisibleBuffers[0] = Circular_MemAllocFunc(GRASS_NUM_BUFFERS * sizeof(GrassBuffer*),
                                                            MEMTYPE_LOW, 16, "GoGrass.c", 3709);
    gpGrassMgr->apVisibleBuffers[1] = Circular_MemAllocFunc(GRASS_NUM_BUFFERS * sizeof(GrassBuffer*),
                                                            MEMTYPE_LOW, 16, "GoGrass.c", 3711);
    gpGrassMgr->apReleaseQueue = Circular_MemAllocFunc(GRASS_NUM_BUFFERS * sizeof(GrassBuffer*), MEMTYPE_LOW,
                                                       16, "GoGrass.c", 3714);
    gpGrassMgr->apFreeBuffers = Circular_MemAllocFunc(GRASS_NUM_BUFFERS * sizeof(GrassBuffer*), MEMTYPE_LOW,
                                                      16, "GoGrass.c", 3716);
    nBytes = GRASS_NUM_BUFFERS * sizeof(GrassBuffer) + 4 * (GRASS_NUM_BUFFERS * sizeof(GrassBuffer*));
    for (i = 0; i < gpGrassMgr->nBuffers; i++) {
        if (i < GRASS_NUM_LARGE_BUFFERS) {
            nVerts = GRASS_LARGE_BUFFER_VERTS;
        } else {
            nVerts = GRASS_BUFFER_VERTS;
        }
        nSize = nVerts * GRASS_VERT_SIZE;
        gpGrassMgr->pBuffers[i].pVerts = Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 16, "GoGrass.c", 3729);
        nBytes += nSize;
        gpGrassMgr->pBuffers[i].nVerts = nVerts;
    }
    for (i = 0; i < gpGrassMgr->nBuffers; i++) {
        gpGrassMgr->apFreeBuffers[i] = &gpGrassMgr->pBuffers[i];
    }
    return nBytes;
}

static void Grass_FreeBuffers(void) {
    int i;
    for (i = 0; i < gpGrassMgr->nBuffers; i++) {
        Circular_MemFreeFunc(gpGrassMgr->pBuffers[i].pVerts);
    }
    Circular_MemFreeFunc(gpGrassMgr->apVisibleBuffers[0]);
    Circular_MemFreeFunc(gpGrassMgr->apVisibleBuffers[1]);
    Circular_MemFreeFunc(gpGrassMgr->pBuffers);
    Circular_MemFreeFunc(gpGrassMgr->apFreeBuffers);
    Circular_MemFreeFunc(gpGrassMgr->apReleaseQueue);
}

// Whether the hole has grass.
u8 Grass_IsLoaded(void) {
    return gpGrassMgr->pStreamData != NULL;
}

static f32 Grass_Fmod(f32 x, f32 y) {
    return fmod(x, y);
}

static asm void LLMath_Add3(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}

static Sphere* Grass_GetObjBoundingSphere(UObjMesh* pObj) {
    return (Sphere*)pObj->pInfo->vCenter;
}
