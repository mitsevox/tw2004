// GoGrass.c: the grass manager, the tufts of
// grass drawn near the camera. It loads the hole's grass file (the 'gras' stream chunk: a grid of
// 2.5 x 2.5 cells over the hole, each cell pointing at a record of grass rows) and keeps 16 vertex
// buffers of built grass. Each frame, per view (gomainloop, one full-screen view only), before the
// hole is drawn: the grid cells around the point ahead of the camera that are in view get a buffer,
// built by the grass shader object (GoShaderObject_Grass_Gc.c, SD_TYPE_GRASS) and sorted farthest
// first, and the terrain's grass is rendered from above into a 256 x 256 texture (Ter_RenderGrass)
// that colours the blades. After the hole is drawn the buffers are drawn with the shader's
// parameters (sway, fade with distance). HwsRender_IsGrassAllowed turns the grass off in split
// screen and with four players (three on Torrey Pines' 12th hole).

#include "game_types.h"
#include "platform.h"
#include "grassshader.h"
#include "golfer.h"
#include "endian.h"
#include "gx.h"
#include "charstate.h"
#include "shaderdata.h"

// fake match: EA's .bss has 4 zero bytes before gGrassMgr and 0x10 after gGrassCellMeshInfo's 0x90
// (gGrassCellMesh on a 32-byte boundary), which these types alone do not make; the aligned
// attributes stand in for them (a larger EA type, or objects no code uses).
GrassManager gGrassMgr __attribute__((aligned(8)));    // the grass manager
GXTexObj gGrassTopTexObj;                                // the top texture (Grass_CreateTopTexture)
UObjMesh gGrassCellMesh __attribute__((aligned(32)));   // culls each grid cell's bounding sphere
UObjMeshInfo gGrassCellMeshInfo;                         // gGrassCellMesh's info (the sphere)

GrassManager* gpGrassMgr = &gGrassMgr;

s32   gbGrassFrameSkipped;  // set once Grass_UpdateView has skipped the first frame after load
void* gpGrassTopTexBuf;     // the 256 x 256 top texture's pixels (Grass_CreateTopTexture)

static void Grass_RenderTopTexture(void);
static void Grass_BuildVisibleList(void);
static void Grass_DrawTopTextureDebug(void);
static void Grass_BeginRender(void);
static void Grass_EndRender(void);
static void Grass_DrawBuffers(void);
static void Grass_PlaceCell(int nX, int nZ, int nCull, f32 f);
static f32 Grass_Fmod(f32 fX, f32 fM);
static void Grass_Vec3Add(f32* pA, f32* pB, f32* pOut);
static Sphere* Grass_GetObjBoundingSphere(UObjMesh* pObj);
static void Grass_ReleaseTopCamera(void);
static void Grass_CopyTopTexture(void);
static void GrassRender_vBuildAndUploadOneTimeData(void);
static void Grass_QueueRelease(GrassBuffer* pBuffer);
static void Grass_LoadNetworkData(TNetwork* netPtr);
static void Grass_CreateTopCamera(void);
static void Grass_AimTopCamera(void);
static s32 Grass_AllocBuffers(void);
static void Grass_LoadStreamFile(TStreamData* pObject);
static int  Grass_CompareFarthestFirst(f32** ppA, f32** ppB);
static void Grass_AddFreeBuffer(GrassBuffer* pBuffer);
static GrassBuffer* Grass_TakeFreeBuffer(s32 nSize);
static void Grass_ReleaseQueued(void);
static void Grass_FreeBuffers(void);

// The grass's draw data: the blade textures, picked by nTexture
// (GrassRender_vBuildAndUploadOneTimeData)
char gGrassTextureNames[4][8] = {"akgras1", "akgras2", "akgras3", "akgras4"};
// the top texture's background colour (Grass_RenderTopTexture)
f32 gGrassTopClearColor[4] = {0.21f, 0.31f, 0.1f, 1.0f};
// the full-view quad's corners, its positions and texture coordinates (Grass_RenderTopTexture)
f32 gGrassTopQuad[8] = {0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
// Grass_DrawTopTextureDebug's colour, the quad's positions and its texture coordinates
f32 gGrassDebugColor[4] = {0.5f, 0.5f, 0.5f, 0.5f};
f32 gGrassDebugQuadPos[8] = {0.5f, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f, 1.0f};
f32 gGrassDebugQuadUV[8] = {0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};

// fake match: stands in for a function the original linker stripped. The file's pool starts with
// 1.0f, before the 4.9f Grass_InitModule uses first; its body is unknown.
static f32 GoGrass_StrippedFn(f32 x) {
    return x + 1.0f;
}

// The grass's start, once per round (gomainloop's round set-up): Grass_LoadNetworkData is registered
// for NETWORK_TYPE_GRASS, the manager's settings get their defaults (sway, fade, grid, the eight row
// offsets in aRowOffsets), its 256 x 256 texture is set up, and gbGrassFrameSkipped is cleared.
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

// Empty: the round's shutdown (GO_vCloseIG) calls it, the partner of
// Grass_InitModule.
void Grass_CloseModule(void) {
}

// The hole's grass goes (hole unload, beside Ter_UnloadHole): when a grass file is loaded, the
// buffers in use are queued and released, the file's stream memory, the buffers and the top camera
// are freed and gbGrassFrameSkipped cleared. The network chunk count is reset either way.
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
        Grass_ReleaseTopCamera();
        gbGrassFrameSkipped = 0;
    }
    gpGrassMgr->nNetworks = 0;
}

// The 'gras' stream chunk gets its loader (Grass_LoadStreamFile), only when HwsRender_IsGrassAllowed says the
// grass is on (one view, at most three players).
void Grass_RegisterStreamClients(void) {
    if (HwsRender_IsGrassAllowed() != 0) {
        Stream_RegisterLoadChunkCallback('gras', Grass_LoadStreamFile);
    }
}

// The partner of Grass_RegisterStreamClients: the 'gras' loader is removed, under the same
// HwsRender_IsGrassAllowed test.
void Grass_UnRegisterStreamClients(void) {
    if (HwsRender_IsGrassAllowed() != 0) {
        Stream_UnregisterLoadChunkCallback(0x67726173);
    }
}

// The grass network's loader (registered by Grass_InitModule): the network and its data (after its
// last node) are kept in the next of the apNetworks/apNetworkData slots and the data byte-swapped in
// place. The first chunk's data gives fBladeHeight (the blade height) and nTexture (which akgras
// texture).
static void Grass_LoadNetworkData(TNetwork* netPtr) {
    u8* pData;
    gpGrassMgr->apNetworks[gpGrassMgr->nNetworks] = netPtr;
    gpGrassMgr->apNetworkData[gpGrassMgr->nNetworks] =
        (GrassChunkData*)((u8*)netPtr->aNodes + netPtr->nNumNodes * sizeof(TNode));
    pData = (u8*)gpGrassMgr->apNetworkData[gpGrassMgr->nNetworks];
    BYTESWAP_SWAPDATA(&pData, pData, 8, 4);
    gpGrassMgr->fBladeHeight = gpGrassMgr->apNetworkData[0]->fBladeHeight;
    gpGrassMgr->nTexture = gpGrassMgr->apNetworkData[0]->nTexture;
    gpGrassMgr->nNetworks = gpGrassMgr->nNetworks + 1;
}

// The 'gras' stream handler: the hole's grass file is loaded. Its header gives the grid (defaults
// when its version is not 100); the records' two offsets become addresses.
static void Grass_LoadStreamFile(TStreamData* pObject) {
    u8* pCur;
    u8* pBase;
    s32 nSkip;
    s32 n;
    int i;

    gpGrassMgr->pStreamData = pObject;
    pCur = pObject->pData;
    Grass_AllocBuffers();
    Grass_CreateTopCamera();
    nSkip = *(s32*)pCur;
    pCur += 0x10;
    pBase = pCur;
    pCur += nSkip;
    if (((GrassFileHeader*)pCur)->uVersion == 100) {
        gpGrassMgr->nGridMinX = ((GrassFileHeader*)pCur)->nGridMinX;
        gpGrassMgr->nGridMinZ = ((GrassFileHeader*)pCur)->nGridMinZ;
        gpGrassMgr->nGridWidth = ((GrassFileHeader*)pCur)->nGridWidth;
    } else {
        gpGrassMgr->nGridMinX = -500;
        gpGrassMgr->nGridMinZ = -500;
        gpGrassMgr->nGridWidth = 400;
    }
    n = ((GrassFileHeader*)pCur)->nCells;
    pCur += sizeof(GrassFileHeader);
    gpGrassMgr->nGridLength = n / gpGrassMgr->nGridWidth;
    gpGrassMgr->pCellTiles = (s16*)pCur;
    pCur += n * 2;
    gpGrassMgr->nTiles = *(s32*)pCur;
    gpGrassMgr->pTiles = (GrassTile*)(pCur + 0x10);
    // the file's offsets are made into addresses in place
    for (i = 0; i < gpGrassMgr->nTiles; i++) {
        gpGrassMgr->pTiles[i].aSetData[0] += (u32)pBase;
        gpGrassMgr->pTiles[i].aSetData[1] += (u32)pBase;
    }
}

// The qsort order of Grass_BuildVisibleList: by each GrassBuffer's squared distance from the
// camera (fDistanceSquared), the farthest first, so the grass draws back to front. Equal gives -1.
static int Grass_CompareFarthestFirst(f32** ppA, f32** ppB) {
    f32 fA = (*ppA)[2];
    f32 fB = (*ppB)[2];
    if (fA < fB) {
        return 1;
    }
    if (fA >= fB) {
        return -1;
    }
    return 0;
}

// The grass's per-view update, before the hole is drawn (gomainloop, one full-screen view only; never
// while the three-screen camera is on, and not on the first frame after load): new random row offsets
// when fRowOffsetRange changed, the queued buffers released, the visible list rebuilt
// (Grass_BuildVisibleList), the top camera aimed and, when bTopTextureOn is set, the top texture
// rendered; then the 16 sway offsets around the circle and the sway phase fSwayPhase moved on by
// fSwaySpeed per 60th of a second.
void Grass_UpdateView(void) {
    f32 vPoint[4];
    int i;
    f32 fSin;
    f32 fCos;

    if (gpGrassMgr->pStreamData == NULL) {
        return;
    }
    if (gpGrassMgr->bUpdateOn == 0) {
        return;
    }
    if (gbGrassFrameSkipped == 0) {
        gbGrassFrameSkipped = 1;
        return;
    }
    if (((int (*)(void))GolfCamera_bIs3ScreenCamOn)() != 0) {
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
    if (gpGrassMgr->bTopTextureOn != 0) {
        Grass_RenderTopTexture();
    }
    fSin = sinf(gpGrassMgr->fSwayAngle);
    fCos = cosf(gpGrassMgr->fSwayAngle);
    for (i = 0; i < GRASS_NUM_SWAYS; i++) {
        vPoint[0] = fCos * gpGrassMgr->fSwayAmplitude *
                    sinf(gpGrassMgr->fSwayPhase + 2.0f * PI * ((f32)i / (f32)GRASS_NUM_SWAYS));
        vPoint[1] = 0.0f;
        vPoint[2] = fSin * gpGrassMgr->fSwayAmplitude *
                    sinf(gpGrassMgr->fSwayPhase + 2.0f * PI * ((f32)i / (f32)GRASS_NUM_SWAYS));
        vPoint[3] = 0.0f;
        LLMath_CopyVec(vPoint, gpGrassMgr->aSwayOffsets[i]);
    }
    gpGrassMgr->fSwayStepX = 16.0f * gpGrassMgr->fSwayStepScale * fCos;
    gpGrassMgr->fSwayStepZ = 16.0f * gpGrassMgr->fSwayStepScale * fSin;
    gpGrassMgr->fSwayPhase = gpGrassMgr->fSwayPhase + 60.0f * (gpGrassMgr->fSwaySpeed * gSession.fFrameTime);
    if (gpGrassMgr->fSwayPhase > 2.0f * PI) {
        gpGrassMgr->fSwayPhase = gpGrassMgr->fSwayPhase - 2.0f * PI;
    }
}

// Draws the grass after the hole (gomainloop, one full-screen view, not with the three-screen camera):
// render states and shader parameters (Grass_BeginRender), the buffers (Grass_DrawBuffers), states
// back (Grass_EndRender), and the top texture's debug view when bDebugTopTexture is set (never).
void Grass_Render(void) {
    if (gpGrassMgr->pStreamData != NULL && gpGrassMgr->bDrawOn != 0 &&
        ((int (*)(void))GolfCamera_bIs3ScreenCamOn)() == 0) {
        Grass_BeginRender();
        Grass_DrawBuffers();
        Grass_EndRender();
        if (gpGrassMgr->bDebugTopTexture != 0) {
            Grass_DrawTopTextureDebug();
        }
    }
}

// The grass's overhead camera (at load, Grass_LoadStreamFile): a flat 20 x 20 lens drawing into a
// 256 x 256 frame buffer, for the top texture.
static void Grass_CreateTopCamera(void) {
    gpGrassMgr->pLens = CA_spCreateCamera();
    gpGrassMgr->pFrameBuf = FB_spCreateFrameBuffer();
    gpGrassMgr->pRect = VM_spCreateViewport();
    FB_vSetFrameBuffer(gpGrassMgr->pFrameBuf, 0.0f, 0.0f, GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE,
                       1.0f, 1.0f);
    VM_vSetViewportRect(gpGrassMgr->pRect, 0.0f, 0.0f, 1.0f, 1.0f);
    VM_vSetViewportRatios(gpGrassMgr->pRect, 1.0f, 1.0f);
    CA_vSetDefaultCamera(gpGrassMgr->pLens);
    CA_vSetCameraProjectionMode(gpGrassMgr->pLens, CA_PROJECTION_FLAT);
    CA_vSetCameraFlatSize(gpGrassMgr->pLens, 20.0f, 20.0f);
    gpGrassMgr->pCamera =
        RC_spCreateRenderCtx(gpGrassMgr->pLens, gpGrassMgr->pFrameBuf, gpGrassMgr->pRect);
}

// The partner of Grass_CreateTopCamera: its frame buffer, lens, viewport and render context are
// released.
static void Grass_ReleaseTopCamera(void) {
    FB_vReleaseFrameBuffer(gpGrassMgr->pFrameBuf);
    CA_vReleaseCamera(gpGrassMgr->pLens);
    VM_vReleaseViewport(gpGrassMgr->pRect);
    RC_vReleaseRenderCtx(gpGrassMgr->pCamera);
}

// Points the overhead lens straight down from height fTopCameraHeight (500) at the visible grass: over
// the list's minimum x, z corner plus half the lens's view size.
static void Grass_AimTopCamera(void) {
    f32 aEye[4];
    f32 aAt[4];
    f32 fX;
    f32 fZ;

    Camera_GetCurrentLens();
    fX = 0.5f * gpGrassMgr->pLens->fFlatWidth + gpGrassMgr->fMinX;
    fZ = 0.5f * gpGrassMgr->pLens->fFlatHeight + gpGrassMgr->fMinZ;
    aEye[0] = fX;
    aEye[1] = gpGrassMgr->fTopCameraHeight;
    aEye[2] = fZ;
    aEye[3] = 1.0f;
    aAt[0] = fX;
    aAt[1] = gpGrassMgr->fTopCameraHeight - 1.0f;
    aAt[2] = fZ;
    aAt[3] = 1.0f;
    Camera_SetCameraPositionAndTarget(gpGrassMgr->pLens, aEye, aAt);
}

// The grass's 256 x 256 top texture: its buffer (allocated here) and texture
// object. HwsRender_InitHole calls it when the grass is on.
void Grass_CreateTopTexture(void) {
    gpGrassTopTexBuf = Circular_MemAllocFunc(
        GXGetTexBufferSize(GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE, 4, 0, 0), MEMTYPE_LOW, 32,
        "GoGrass.c", 1311);
    GXInitTexObj(&gGrassTopTexObj, gpGrassTopTexBuf, GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE, 4, 0, 0,
                 0);
}

// The partner of Grass_CreateTopTexture (HwsRender_ShutdownHole): the buffer is freed if there is one.
void Grass_FreeTopTexture(void) {
    if (gpGrassTopTexBuf != NULL) {
        Circular_MemFreeFunc(gpGrassTopTexBuf);
    }
    gpGrassTopTexBuf = NULL;
}

// The embedded frame buffer's 256 x 256 corner is copied into the top texture and the texture cache
// invalidated.
static void Grass_CopyTopTexture(void) {
    GXSetTexCopySrc(0, 0, GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE);
    GXSetTexCopyDst(GRASS_TOP_TEXTURE_SIZE, GRASS_TOP_TEXTURE_SIZE, 4, 0);
    GXCopyTex(gpGrassTopTexBuf, 0);
    GXPixModeSync();
    GXInvalidateTexAll();
}

// Renders the top texture: with the overhead camera current, a 256 x 256 viewport is filled with
// gGrassTopClearColor, the terrain's grass drawn from above (Ter_RenderGrass) and copied out
// (Grass_CopyTopTexture); then the previous camera and the full 512 x 448 screen come back.
// Grass_BeginRender loads the texture as the blades' ground colour.
static void Grass_RenderTopTexture(void) {
    u8 bOld;
    struct RC_SRenderCtx* pCamera;

    pCamera = RC_spGetCurrentRenderCtx();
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
    bOld = Ter_SetManageZUpdate(0);
    Ter_RenderGrass();
    Ter_SetManageZUpdate(bOld);
    Grass_CopyTopTexture();
    RC_vSetCurrentRenderCtx(pCamera);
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

// A debug view: the top texture drawn on a screen rectangle at half brightness. Grass_Render calls
// it only when bDebugTopTexture is set, which nothing does.
static void Grass_DrawTopTextureDebug(void) {
    PR_vSetCurrentUsage(PR_USAGE_2D);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED);
    PR_vSetCurrentColor(gGrassDebugColor);
    DS_vEnableZBufferUpdate(0);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 128);
    GXLoadTexObj(&gGrassTopTexObj, 0);
    GXSetNumTexGens(1);
    GXSetTevOrder(0, 0, 0, 4);
    GXSetNumTevStages(1);
    GXSetTevColorIn(0, 15, 8, 10, 15);
    GXSetTevColorOp(0, 0, 0, 1, 1, 0);
    GXSetTevAlphaIn(0, 7, 4, 5, 7);
    GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, gGrassDebugQuadPos, NULL, gGrassDebugQuadUV, 2);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 128);
    RenderState_Flush();
}

// The grass's render states: the camera's matrices, no clipping, no alpha test, no z writes, draw
// flags 80; then its texture stages and shader parameters (GrassRender_vBuildAndUploadOneTimeData).
static void Grass_BeginRender(void) {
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

// Sets up the grass's three texture stages (its blade texture by nTexture, akgras1..4, and the top
// texture) and works out the shader parameters from the overhead lens and the settings: the top
// texture's coordinates from x and z (aTopTexGen), the fade with distance (aFade: 1 + fFadeStart -
// distance / fFadeLength), the colours, then hands them to SD_vSetGrassParamsOnce. Called every time
// the grass is drawn (Grass_BeginRender), despite its name.
static void GrassRender_vBuildAndUploadOneTimeData(void) {
    u64 uHash = FEtm_PackName(gGrassTextureNames[gpGrassMgr->nTexture]);
    f32 fX;
    f32 fZ;

    TG_iFindTextureGroupAndTexture(uHash, &gpGrassMgr->pBank, &gpGrassMgr->pTex);
    ShaderData_SetTexture(gpGrassMgr->pBank, gpGrassMgr->pTex, 1);
    GXLoadTexObj(&gGrassTopTexObj, 2);
    GXSetNumTexGens(2);
    GXSetNumTevStages(3);
    GXSetTevOrder(0, 1, 2, 4);
    GXSetTevOrder(1, 0, 0, 4);
    GXSetTevOrder(GX_TEVSTAGE2, 0, 1, 4);
    GXSetTevColorIn(0, 15, 8, 12, 15);
    GXSetTevColorOp(0, 0, 0, 0, 1, 0);
    GXSetTevAlphaIn(0, 7, 6, 6, 7);
    GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
    GXSetTevColorIn(1, 15, 8, 12, 0);
    GXSetTevColorOp(1, 0, 0, 0, 1, 0);
    GXSetTevAlphaIn(1, 7, 6, 6, 7);
    GXSetTevAlphaOp(1, 0, 0, 1, 1, 0);
    GXSetTevColorIn(GX_TEVSTAGE2, 15, 0, 12, 15);
    GXSetTevColorOp(GX_TEVSTAGE2, 0, 0, 0, 1, 0);
    GXSetTevAlphaIn(GX_TEVSTAGE2, 7, 4, 5, 7);
    GXSetTevAlphaOp(GX_TEVSTAGE2, 0, 0, 1, 1, 0);
    fX = gpGrassMgr->pLens->mViewToWorld[3][0] - 0.5f * gpGrassMgr->pLens->fFlatWidth;
    fZ = gpGrassMgr->pLens->mViewToWorld[3][2] - 0.5f * gpGrassMgr->pLens->fFlatHeight;
    gpGrassMgr->aTopTexGen[0][0] = 1.0f + fX / gpGrassMgr->pLens->fFlatWidth;
    gpGrassMgr->aTopTexGen[0][1] = 1.0f + fZ / gpGrassMgr->pLens->fFlatHeight;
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

static void Grass_EndRender(void) {
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 128);
    DS_vEnableZBufferUpdate(1);
    RenderState_Flush();
}

// Draws the visible buffers in two passes, one per set of rows (nSet): the camera's direction,
// flattened and normalised, picks each set's vertex run (aSetRuns) and opacity (aSetAlphas); each
// buffer's x, z goes to the grass shader (SD_SetShaderTypeParameters, the SD_SShaderTypeParameters_Grass
// at fUnreadDrawParam), then the buffer is drawn.
static void Grass_DrawBuffers(void) {
    f32 vDir[4];
    s32 nPass;
    int i;
    GrassBuffer* pBuffer;
    s32 nBuffers;
    CA_SCamera* pLens = Camera_GetCurrentLens();

    nBuffers = gpGrassMgr->aNumVisibleBuffers[gpGrassMgr->nCurrentList];
    LLMath_CopyVec(pLens->mViewToWorld[2], vDir);
    vDir[1] = 0.0f;
    if (vDir[0] != 0.0f || vDir[1] != 0.0f || vDir[2] != 0.0f) {
        LLMath_Normalize3(vDir, vDir);
    }
    if (vDir[2] < 0.0f) {
        gpGrassMgr->nDrawSet0Run = 0;
    } else {
        gpGrassMgr->nDrawSet0Run = 1;
    }
    if (vDir[0] < 0.0f) {
        gpGrassMgr->nDrawSet1Run = 0;
    } else {
        gpGrassMgr->nDrawSet1Run = 1;
    }
    gpGrassMgr->fDrawSet0Alpha = fabs(vDir[2]);
    gpGrassMgr->fDrawSet1Alpha = fabs(vDir[0]);
    gpGrassMgr->fDrawTexWidth = gpGrassMgr->fBladeTexWidth;
    gpGrassMgr->fUnreadDrawParam = gpGrassMgr->fUnreadDrawSetting;
    gpGrassMgr->fDrawBladeHeight = gpGrassMgr->fBladeHeight;
    for (nPass = 0; nPass < GRASS_NUM_SETS; nPass++) {
        for (i = 0; i < nBuffers; i++) {
            pBuffer = gpGrassMgr->apVisibleBuffers[gpGrassMgr->nCurrentList][i];
            gpGrassMgr->fDrawX = pBuffer->fX;
            gpGrassMgr->fDrawZ = pBuffer->fZ;
            gpGrassMgr->nDrawSet = nPass;
            SD_SetShaderTypeParameters(SD_TYPE_GRASS, &gpGrassMgr->fUnreadDrawParam);
            ObjPart_Draw(&pBuffer->object);
        }
    }
}

// Places the grass of grid cell (nX, nZ) in the list being built, fDist its squared camera
// distance: the buffer already made for that spot in the other list is reused, else a free one is
// taken (Grass_TakeFreeBuffer) and built from the cell's file record (SD_TYPE_GRASS,
// SD_vShaderObject_Grass_Static_Init). The list's bounds grow to take it in. nCull (the cell's
// LLObj_ClipObject result) is not used.
static void Grass_PlaceCell(int nX, int nZ, int nCull, f32 f) {
    SD_SInitShaderObjectData_Grass desc;
    int i;
    u8 bFound;
    GrassBuffer* pOld;
    f32 fX;
    f32 fZ;
    GrassBuffer* pBuffer;
    s32 nCur;
    int nTile;

    nTile = gpGrassMgr->pCellTiles[nX + nZ * gpGrassMgr->nGridWidth];
    fX = GRASS_CELL_SIZE * (f32)nX + (f32)gpGrassMgr->nGridMinX;
    fZ = GRASS_CELL_SIZE * (f32)nZ + (f32)gpGrassMgr->nGridMinZ;
    nCur = gpGrassMgr->nCurrentList;
    bFound = 0;
    for (i = 0; i < gpGrassMgr->aNumVisibleBuffers[1 - nCur] && !bFound; i++) {
        pOld = gpGrassMgr->apVisibleBuffers[1 - nCur][i];
        if (fX == pOld->fX && fZ == pOld->fZ) {
            pBuffer = pOld;
            bFound = 1;
        }
    }
    if (!bFound) {
        pBuffer = Grass_TakeFreeBuffer((gpGrassMgr->pTiles[nTile].nVerts * GRASS_NUM_RUNS * GRASSVERT_SIZE
                                        + 0x580) / GRASSVERT_SIZE);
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
        ObjPart_Init(&pBuffer->object, NULL, SD_TYPE_GRASS, &desc);
    }
    pBuffer->bPlaced = 1;
    pBuffer->fDistanceSquared = f;
    pBuffer->nPlacedKind = 1;
    if (pBuffer->nPlacedKind == 1) {
        gpGrassMgr->nUnreadPlaced++;
    } else {
        gpGrassMgr->nUnreadPlacedOther++;
    }
    gpGrassMgr->apVisibleBuffers[nCur][gpGrassMgr->aNumVisibleBuffers[nCur]] = pBuffer;
    gpGrassMgr->aNumVisibleBuffers[nCur]++;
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

// Builds the other list of grass buffers for this frame: every grid cell within fDrawRadius of the
// point fCenterAhead ahead of the camera (snapped to the 2.5 grid) whose bounding sphere is in view
// gets placed (Grass_PlaceCell), the list is sorted farthest first, and the old list's unplaced
// buffers are queued for release. Also sets fLookYFraction, the camera's downward tilt between
// fLookYMin and fLookYMax as 0..1.
static void Grass_BuildVisibleList(void) {
    f32 vFlat[4];
    f32 vLook[4];
    f32 vAhead[4];
    f32 vPos[4];
    f32 vCentre[4];
    f32 vSphere[4];
    int nX;
    int nZ;
    Sphere* pSphere;
    int nCull;
    CA_SCamera* pLens;
    GrassTile* pTile;
    s32 nOther;
    int nRadius;
    int nCellX;
    int nCellZ;
    int i;
    f32 fX;
    f32 fZ;
    f32 fCellX;

    pLens = Camera_GetCurrentLens();
    gpGrassMgr->nCurrentList = 1 - gpGrassMgr->nCurrentList;
    gpGrassMgr->aNumVisibleBuffers[gpGrassMgr->nCurrentList] = 0;
    nOther = 1 - gpGrassMgr->nCurrentList;
    gpGrassMgr->fMinX = 10000.0f;
    gpGrassMgr->fMaxX = -10000.0f;
    gpGrassMgr->fMinZ = 10000.0f;
    gpGrassMgr->fMaxZ = -10000.0f;
    for (i = 0; i < gpGrassMgr->aNumVisibleBuffers[nOther]; i++) {
        gpGrassMgr->apVisibleBuffers[nOther][i]->bPlaced = 0;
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
    Grass_Vec3Add(vAhead, vPos, vCentre);
    if (vCentre[0] < 0.0f) {
        fX = vCentre[0] - (GRASS_CELL_SIZE - (f32)fabs(Grass_Fmod(vCentre[0], GRASS_CELL_SIZE)));
    } else {
        fX = vCentre[0] - (f32)fabs(Grass_Fmod(vCentre[0], GRASS_CELL_SIZE));
    }
    if (vCentre[2] < 0.0f) {
        fZ = vCentre[2] - (GRASS_CELL_SIZE - (f32)fabs(Grass_Fmod(vCentre[2], GRASS_CELL_SIZE)));
    } else {
        fZ = vCentre[2] - (f32)fabs(Grass_Fmod(vCentre[2], GRASS_CELL_SIZE));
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
            if (gpGrassMgr->pCellTiles[nX + nZ * gpGrassMgr->nGridWidth] == -1) {
                continue;
            }
            pTile = &gpGrassMgr->pTiles[gpGrassMgr->pCellTiles[nX + nZ * gpGrassMgr->nGridWidth]];
            // the cell's sphere: its centre, and the radius over half its height and the
            // 1.25 x 1.25 half cell
            pSphere->radius = Math_Sqrt(
                3.125f + (0.5f * (pTile->fMaxHeight + gpGrassMgr->fBladeHeight - pTile->fMinHeight)) *
                             (0.5f * (pTile->fMaxHeight + gpGrassMgr->fBladeHeight - pTile->fMinHeight)));
            pSphere->x = 1.25f + ((f32)gpGrassMgr->nGridMinX + fCellX);
            pSphere->y = 0.5f * (gpGrassMgr->fBladeHeight + (pTile->fMinHeight + pTile->fMaxHeight));
            pSphere->z = 1.25f + (GRASS_CELL_SIZE * (f32)nZ + (f32)gpGrassMgr->nGridMinZ);
            nCull = LLObj_ClipObject(&gGrassCellMesh, RC_spGetCurrentRenderCtx(),
                                CLIP_TO_VIEW, ViewController_GetCameraControl(
                                        gTerRenderer.iCurrentViewContext)->vViewScale[1]);
            if (nCull == CLIP_OUT_OF_VIEW) {
                continue;
            }
            vec4flt_Copy3(&pSphere->x, vSphere);
            Grass_PlaceCell(nX, nZ, nCull, LLMath_SquareDistanceBetween3(vSphere, vPos));
        }
    }
    qsort(gpGrassMgr->apVisibleBuffers[gpGrassMgr->nCurrentList],
          gpGrassMgr->aNumVisibleBuffers[gpGrassMgr->nCurrentList], 4,
          (s32 (*)(const void*, const void*))Grass_CompareFarthestFirst);
    for (i = 0; i < gpGrassMgr->aNumVisibleBuffers[nOther]; i++) {
        if (gpGrassMgr->apVisibleBuffers[nOther][i]->bPlaced == 0) {
            Grass_QueueRelease(gpGrassMgr->apVisibleBuffers[nOther][i]);
        }
    }
}

// Puts pBuffer in the first empty one of the 16 free slots (apFreeBuffers).
static void Grass_AddFreeBuffer(GrassBuffer* pBuffer) {
    int i;
    for (i = 0; i < 16; i++) {
        if (gpGrassMgr->apFreeBuffers[i] == NULL) {
            gpGrassMgr->apFreeBuffers[i] = pBuffer;
            gpGrassMgr->nFreeBuffers = gpGrassMgr->nFreeBuffers + 1;
            return;
        }
    }
}

// Pushes pBuffer on the apReleaseQueue stack.
static void Grass_QueueRelease(GrassBuffer* pBuffer) {
    gpGrassMgr->apReleaseQueue[gpGrassMgr->nReleaseQueued] = pBuffer;
    gpGrassMgr->nReleaseQueued = gpGrassMgr->nReleaseQueued + 1;
}

// Takes the smallest free buffer holding at least nSize vertices out of the free slots (NULL if
// there is none).
static GrassBuffer* Grass_TakeFreeBuffer(s32 nSize) {
    int i;
    int nBest = -1;
    GrassBuffer* pBest = NULL;
    GrassBuffer* pBuffer;

    if (gpGrassMgr->nFreeBuffers == 0) {
        return NULL;
    }
    for (i = 0; i < 16; i++) {
        pBuffer = gpGrassMgr->apFreeBuffers[i];
        if (pBuffer != NULL && pBuffer->nVerts >= nSize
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

// Empties the release queue: each buffer's shader object is closed (ObjPart_Shutdown) and the buffer
// goes back to the free slots.
static void Grass_ReleaseQueued(void) {
    while (gpGrassMgr->nReleaseQueued != 0) {
        ObjPart_Shutdown(&gpGrassMgr->apReleaseQueue[gpGrassMgr->nReleaseQueued - 1]->object);
        Grass_AddFreeBuffer(gpGrassMgr->apReleaseQueue[gpGrassMgr->nReleaseQueued - 1]);
        gpGrassMgr->nReleaseQueued = gpGrassMgr->nReleaseQueued - 1;
    }
}

// Makes the 16 grass buffers and their lists, all free: the first four hold 600 vertices, the rest
// 450. Returns the bytes allocated.
static s32 Grass_AllocBuffers(void) {
    s32 nBytes;
    s32 nVerts;
    s32 nSize;
    int i;

    gpGrassMgr->nReleaseQueued = 0;
    gpGrassMgr->nFreeBuffers = 16;
    gpGrassMgr->nBuffers = 16;
    gpGrassMgr->aNumVisibleBuffers[0] = 0;
    gpGrassMgr->aNumVisibleBuffers[1] = 0;
    gpGrassMgr->pBuffers = Circular_MemAllocFunc(16 * sizeof(GrassBuffer), MEMTYPE_LOW, 16, "GoGrass.c",
                                                 3707);
    gpGrassMgr->apVisibleBuffers[0] = Circular_MemAllocFunc(16 * sizeof(GrassBuffer*), MEMTYPE_LOW, 16,
                                                "GoGrass.c", 3709);
    gpGrassMgr->apVisibleBuffers[1] = Circular_MemAllocFunc(16 * sizeof(GrassBuffer*), MEMTYPE_LOW, 16,
                                                "GoGrass.c", 3711);
    gpGrassMgr->apReleaseQueue = Circular_MemAllocFunc(16 * sizeof(GrassBuffer*), MEMTYPE_LOW, 16,
                                                       "GoGrass.c", 3714);
    gpGrassMgr->apFreeBuffers = Circular_MemAllocFunc(16 * sizeof(GrassBuffer*), MEMTYPE_LOW, 16,
                                                      "GoGrass.c", 3716);
    nBytes = 16 * sizeof(GrassBuffer) + 4 * (16 * sizeof(GrassBuffer*));
    for (i = 0; i < gpGrassMgr->nBuffers; i++) {
        if (i < 4) {
            nVerts = 600;
        } else {
            nVerts = 450;
        }
        nSize = nVerts * GRASSVERT_SIZE;
        gpGrassMgr->pBuffers[i].pVerts = Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 16, "GoGrass.c", 3729);
        nBytes += nSize;
        gpGrassMgr->pBuffers[i].nVerts = nVerts;
    }
    for (i = 0; i < gpGrassMgr->nBuffers; i++) {
        gpGrassMgr->apFreeBuffers[i] = &gpGrassMgr->pBuffers[i];
    }
    return nBytes;
}

// The partner of Grass_AllocBuffers: each buffer's vertices, then the lists and the buffers.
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

// Whether the hole has its grass file loaded (GoGolfCam asks, for the lie-based camera height).
u8 Grass_IsLoaded(void) {
    return gpGrassMgr->pStreamData != NULL;
}

// fmod for floats: the remainder of fX / fM.
static f32 Grass_Fmod(f32 fX, f32 fM) {
    return fmod(fX, fM);
}

// Adds the three floats of pA and pB into pOut, with paired singles.
static asm void Grass_Vec3Add(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 1, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 1, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 1, 0
    blr
}

// The object's bounding sphere.
static Sphere* Grass_GetObjBoundingSphere(UObjMesh* pObj) {
    return (Sphere*)pObj->pInfo->vCenter;
}
