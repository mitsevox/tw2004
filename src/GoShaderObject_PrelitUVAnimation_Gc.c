// GoShaderObject_PrelitUVAnimation_Gc.c: the hooks of SD_TYPE_PRELIT_UV_ANIMATION, whose texture scrolls,
// and of the shadow mask and specular mapping types; and the shader object system: its start, shutdown and
// per-frame update, and the tables of every type's hooks.

#include "game_types.h"
#include "engine.h"
#include "golfer.h"
#include "gx.h"
#include "shaderdata.h"
#include "obfdata.h"
#include "terrain.h"
#include "rain.h"
#include "glows.h"
#include "grassshader.h"

static SD_SGlobalParameters gSDGlobalParameters;
static SD_SGlobalParameters* gpSDGlobalParameters = &gSDGlobalParameters;

static u8 gSDShaderObjectTypeAlwaysInit[SD_NUM_TYPES];

static void SD_vShaderObject_PrelitUVAnimation_Type_SetParameters(u32* pnFrame);
static void SD_vShaderObject_PrelitUVAnimation_Static_Init(SD_SShaderObject_Static* pObj,
                                                           SD_SCommonInitShaderObjectData_Static* pInit);
static void SD_vShaderObject_PrelitUVAnimation_Static_Close(SD_SShaderObject_Static* pObj);
static void SD_vShaderObject_PrelitUVAnimation_Static_Render(SD_SShaderObject_Static* pObj);
static void SD_vShaderObject_PrelitUVAnimation_Dynamic_Init(PrelitUVObject* pObj, const DynRenderSize* pSize);
static void SD_vShaderObject_PrelitUVAnimation_Dynamic_Close(PrelitUVObject* pObj);
static void SD_vShaderObject_PrelitUVAnimation_Dynamic_Render(PrelitUVObject* pObj);
static void SD_vShaderObject_PrelitUVAnimation_Dynamic_Refresh(
    PrelitUVObject* pObj, SD_SShaderObjectRefreshData_PrelitUVAnimation_Dynamic* pFill, u8 bRestart);
static void SD_vShaderObject_ShadowMask_Type_SetParameters(void* pParams);
static void SD_vShaderObject_ShadowMask_Static_Init(SD_SShaderObject_Static* pObj,
                                                    SD_SCommonInitShaderObjectData_Static* pInit);
static void SD_vShaderObject_ShadowMask_Static_Close(SD_SShaderObject_Static* pObj);
static void SD_vShaderObject_ShadowMask_Static_Render(SD_SShaderObject_Static* pObj);
static void SD_vShaderObject_SpecularMapping_Type_SetParameters(void* pParams);
static void SD_vShaderObject_SpecularMapping_Static_Init(SD_SShaderObject_Static* pObj,
                                                         SD_SCommonInitShaderObjectData_Static* pInit);
static void SD_vShaderObject_SpecularMapping_Static_Close(SD_SShaderObject_Static* pObj);
static void SD_vShaderObject_SpecularMapping_Static_Render(SD_SShaderObject_Static* pObj);
static void SD_InitCommon(void);
static void SD_ShutdownCommon(void);
static void SD_InitContainerTypes(void);
static void SD_ShutdownContainerTypes(void);
static void SD_InitContainers(void);
static void SD_ShutdownContainers(void);
static void SD_InitContainerType(int nType);
static void SD_ShutdownContainerType(int nType);
static void SD_InitGlobalParameters(void);
static void SD_ShutdownGlobalParameters_Empty(void);
static SD_SGlobalParameters* SD_GetGlobalParameters(void);
static void SD_UpdateGlobalParameters(void);
static void SD_Init_Empty(void);
static void SD_Shutdown_Empty(void);
static void SD_InitShaderObjectTypes(void);
static void SD_ShutdownShaderObjectTypes(void);
static void SD_InitShaderObjects(void);
static void SD_ShutdownShaderObjects(void);
static void SD_InitShaderObjectType(int nType);
static void SD_ShutdownShaderObjectType(int nType);

// Move every texture animation to the frame count.
static void SD_vShaderObject_PrelitUVAnimation_Type_SetParameters(u32* pnFrame) {
    TexAnim_Update(*pnFrame);
}

// Build the object's display list from pInit's commands.
static void SD_vShaderObject_PrelitUVAnimation_Static_Init(SD_SShaderObject_Static* pObj,
                                                           SD_SCommonInitShaderObjectData_Static* pInit) {
    ShaderData_BuildDisplayList(&pObj->pSet->arrays, pObj->nType, &pObj->data.anim, pInit);
}

// Close the object and forget every texture animation: every object's, not only this one's.
static void SD_vShaderObject_PrelitUVAnimation_Static_Close(SD_SShaderObject_Static* pObj) {
    ShaderData_CloseDisplayList(&pObj->data.anim);
    TexAnim_RemoveAll();
}

// Draw the object's display list, first pointing GX at its first frame's positions when the list sets no
// position array. The shadow mask and specular mapping types do the same.
static void SD_vShaderObject_PrelitUVAnimation_Static_Render(SD_SShaderObject_Static* pObj) {
    if (pObj->data.anim.bNoPosArray != 0) {
        GXSetArray(GX_VA_POS, pObj->pSet->arrays.apPos[0], 12);
    }
    SD_CallDisplayList(pObj->data.anim.pList, pObj->data.anim.nListSize);
}

// Make the object's buffer (at the given sizes, or 50 vertices and one draw) and its texture
// matrix, unmoved.
static void SD_vShaderObject_PrelitUVAnimation_Dynamic_Init(PrelitUVObject* pObj,
                                                            const DynRenderSize* pSize) {
    if (pSize != NULL) {
        pObj->data.pBuf = DynRenderBuffer_Create(pSize->nMaxVerts, pSize->nMaxDraws);
    } else {
        pObj->data.pBuf = DynRenderBuffer_Create(50, 1);
    }
    pObj->data.pMtx = Circular_MemAllocFunc(2 * 4 * sizeof(f32), MEMTYPE_LOW, 32,
                                       "GoShaderObject_PrelitUVAnimation_Gc.c", 172);
    pObj->data.pMtx[0][0] = 1.0f;
    pObj->data.pMtx[0][1] = 0.0f;
    pObj->data.pMtx[0][2] = 0.0f;
    pObj->data.pMtx[0][3] = 0.0f;
    pObj->data.pMtx[1][0] = 0.0f;
    pObj->data.pMtx[1][1] = 1.0f;
    pObj->data.pMtx[1][2] = 0.0f;
    pObj->data.pMtx[1][3] = 0.0f;
}

// Free the object's texture matrix and buffer.
static void SD_vShaderObject_PrelitUVAnimation_Dynamic_Close(PrelitUVObject* pObj) {
    Circular_MemFreeFunc(pObj->data.pMtx);
    DynRenderBuffer_Destroy(pObj->data.pBuf);
}

// Draw each draw in the object's buffer as one primitive of its kind, the texture coordinates through its
// matrix.
static void SD_vShaderObject_PrelitUVAnimation_Dynamic_Render(PrelitUVObject* pObj) {
    u32 nDraws;
    DynRenderDraw* pDraw;
    u32 i;
    DynRenderDrawList* pList;

    GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX9, 0, GX_PTIDENTITY);
    GXLoadTexMtxImm(pObj->data.pMtx, GX_TEXMTX9, GX_MTX2x4);
    i = 0;
    pList = pObj->data.pBuf->pDraws;
    nDraws = pList->nDraws;
    pDraw = pList->aDraws;
    for (; i < nDraws; i++) {
        u32 nStart = pDraw->nStart;
        u32 nCount = pDraw->nCount;
        int nPrim = pDraw->nPrim;
        pDraw++;
        DynRenderBuffer_Draw(pObj->data.pBuf, nStart, nCount, nPrim);
    }
    GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, 0, GX_PTIDENTITY);
}

// Hand the object's buffer one frame's draws, indices and vertices (bRestart: in place of what it holds), and
// scroll its matrix to the texture animation clock as TexAnim_Update does an animation's. With no draw list
// the nCount indices are one triangle strip; with one, the index count is the end of the furthest draw.
static void SD_vShaderObject_PrelitUVAnimation_Dynamic_Refresh(
    PrelitUVObject* pObj, SD_SShaderObjectRefreshData_PrelitUVAnimation_Dynamic* pFill, u8 bRestart) {
    f32 fTime;
    f32 fScrollU;
    f32 fScrollV;
    f32 fStepU;
    f32 fStepV;
    f32 fSteps;
    u16 nIndices;
    u16 i;

    DynRenderBuffer_AddDraws(pObj->data.pBuf, pFill->fill.pDraws, pFill->fill.nCount,
                             DYNRENDER_PRIM_TRIANGLE_STRIP, bRestart);
    fTime = TexAnim_GetTime();
    fScrollU = pFill->anim.fSpeedU * fTime;
    fScrollV = pFill->anim.fSpeedV * fTime;
    fStepU = fScrollU - (s32)fScrollU;
    fStepV = fScrollV - (s32)fScrollV;
    fSteps = pFill->anim.fSteps;
    fStepU = fStepU * fSteps;
    fStepV = fStepV * fSteps;
    pObj->data.pMtx[0][3] = (s32)fStepU * pFill->anim.fStepSize;
    pObj->data.pMtx[1][3] = (s32)fStepV * pFill->anim.fStepSize;
    if (pFill->fill.pDraws == NULL) {
        DynRenderBuffer_AddIndices(pObj->data.pBuf, pFill->fill.pIndices, pFill->fill.nCount, bRestart);
    } else {
        nIndices = 0;
        for (i = 0; i < pFill->fill.nCount; i++) {
            if (pFill->fill.pDraws[i].nStart + pFill->fill.pDraws[i].nCount > nIndices) {
                nIndices = pFill->fill.pDraws[i].nStart + pFill->fill.pDraws[i].nCount;
            }
        }
        DynRenderBuffer_AddIndices(pObj->data.pBuf, pFill->fill.pIndices, nIndices, bRestart);
    }
    DynRenderBuffer_AddVertices(pObj->data.pBuf, pFill->fill.pPos, pFill->fill.pColor, pFill->fill.pTexCoord,
                                pFill->fill.nVerts, bRestart);
}

// Does nothing: the shadow mask takes no parameters. The color CharRend.c hands it is not used.
static void SD_vShaderObject_ShadowMask_Type_SetParameters(void* pParams) {
}

static void SD_vShaderObject_ShadowMask_Static_Init(SD_SShaderObject_Static* pObj,
                                                    SD_SCommonInitShaderObjectData_Static* pInit) {
    ShaderData_BuildDisplayList(&pObj->pSet->arrays, pObj->nType, &pObj->data.anim, pInit);
}

static void SD_vShaderObject_ShadowMask_Static_Close(SD_SShaderObject_Static* pObj) {
    ShaderData_CloseDisplayList(&pObj->data.anim);
}

static void SD_vShaderObject_ShadowMask_Static_Render(SD_SShaderObject_Static* pObj) {
    if (pObj->data.anim.bNoPosArray != 0) {
        GXSetArray(GX_VA_POS, pObj->pSet->arrays.apPos[0], 12);
    }
    SD_CallDisplayList(pObj->data.anim.pList, pObj->data.anim.nListSize);
}

// Does nothing: specular mapping takes no parameters.
static void SD_vShaderObject_SpecularMapping_Type_SetParameters(void* pParams) {
}

static void SD_vShaderObject_SpecularMapping_Static_Init(SD_SShaderObject_Static* pObj,
                                                         SD_SCommonInitShaderObjectData_Static* pInit) {
    ShaderData_BuildDisplayList(&pObj->pSet->arrays, pObj->nType, &pObj->data.anim, pInit);
}

static void SD_vShaderObject_SpecularMapping_Static_Close(SD_SShaderObject_Static* pObj) {
    ShaderData_CloseDisplayList(&pObj->data.anim);
}

static void SD_vShaderObject_SpecularMapping_Static_Render(SD_SShaderObject_Static* pObj) {
    if (pObj->data.anim.bNoPosArray != 0) {
        GXSetArray(GX_VA_POS, pObj->pSet->arrays.apPos[0], 12);
    }
    SD_CallDisplayList(pObj->data.anim.pList, pObj->data.anim.nListSize);
}

// Starts what the types share: a vertex format, and the texture and morph animation managers.
static void SD_InitCommon(void) {
    SD_InitVertexFormat();
    TexAnim_Init();
    MorphAnim_Init();
}

static void SD_ShutdownCommon(void) {
    MorphAnim_Shutdown();
    TexAnim_Shutdown();
    SD_ShutdownVertexFormat_Empty();
}

static void SD_InitContainerTypes(void) {
    SD_InitContainerType(SD_CONTAINER_OBFDATA);
}

static void SD_ShutdownContainerTypes(void) {
    SD_ShutdownContainerType(SD_CONTAINER_OBFDATA);
}

static void SD_InitContainers(void) {
    SD_InitContainerTypes();
}

static void SD_ShutdownContainers(void) {
    SD_ShutdownContainerTypes();
}

static void SD_InitContainerType(int nType) {
    if (gSDContainerInterfaces[nType].pfnTypeInit != NULL) {
        gSDContainerInterfaces[nType].pfnTypeInit();
    }
}

static void SD_ShutdownContainerType(int nType) {
    if (gSDContainerInterfaces[nType].pfnTypeClose != NULL) {
        gSDContainerInterfaces[nType].pfnTypeClose();
    }
}

static void SD_InitGlobalParameters(void) {
    SD_SGlobalParameters* pParams = SD_GetGlobalParameters();

    pParams->nUnreadVideoFrame = 0;
}

static void SD_ShutdownGlobalParameters_Empty(void) {
}

static SD_SGlobalParameters* SD_GetGlobalParameters(void) {
    return gpSDGlobalParameters;
}

void SD_Init(void) {
    SD_PreInit_Empty();
    SD_InitCommon();
    SD_Init_Empty();
    SD_InitContainers();
    SD_InitShaderObjects();
    SD_InitGlobalParameters();
}

void SD_Shutdown(void) {
    SD_ShutdownGlobalParameters_Empty();
    SD_ShutdownShaderObjects();
    SD_ShutdownContainers();
    SD_Shutdown_Empty();
    SD_ShutdownCommon();
    SD_PostShutdown_Empty();
}

void SD_Update(void) {
    SD_UpdateGlobalParameters();
}

static void SD_UpdateGlobalParameters(void) {
    SD_SGlobalParameters* pParams = SD_GetGlobalParameters();

    pParams->nUnreadVideoFrame = gDispFrameCount;
}

static void SD_Init_Empty(void) {
}

static void SD_Shutdown_Empty(void) {
}

// Starts the shader object types: all of them for a round of golf, else only those
// gSDShaderObjectTypeAlwaysInit marks.
static void SD_InitShaderObjectTypes(void) {
    GAME_GLOBALS_t* pSession = &gSession;
    u8* pbAlways = gSDShaderObjectTypeAlwaysInit;
    int i;

    for (i = 0; i < SD_NUM_TYPES; i++) {
        if ((pSession->nGameType >= GAMESTATE_IG_SETUP && pSession->nGameType <= GAMESTATE_IG_SHUTDOWN)
            || pbAlways[i] != 0) {
            SD_InitShaderObjectType(i);
        }
    }
}

// Shuts down the types SD_InitShaderObjectTypes started.
static void SD_ShutdownShaderObjectTypes(void) {
    GAME_GLOBALS_t* pSession = &gSession;
    u8* pbAlways = gSDShaderObjectTypeAlwaysInit;
    int i;

    for (i = 0; i < SD_NUM_TYPES; i++) {
        if ((pSession->nGameType >= GAMESTATE_IG_SETUP && pSession->nGameType <= GAMESTATE_IG_SHUTDOWN)
            || pbAlways[i] != 0) {
            SD_ShutdownShaderObjectType(i);
        }
    }
}

static void SD_InitShaderObjects(void) {
    SD_InitShaderObjectTypes();
}

static void SD_ShutdownShaderObjects(void) {
    SD_ShutdownShaderObjectTypes();
}

static void SD_InitShaderObjectType(int nType) {
    if (gSDShaderObjectInterfaces[nType].pfnTypeInit != NULL) {
        gSDShaderObjectInterfaces[nType].pfnTypeInit();
    }
}

static void SD_ShutdownShaderObjectType(int nType) {
    if (gSDShaderObjectInterfaces[nType].pfnTypeClose != NULL) {
        gSDShaderObjectInterfaces[nType].pfnTypeClose();
    }
}

SD_SContainerInterface gSDContainerInterfaces[SD_NUM_CONTAINER_TYPES] = {
    {
        SD_vContainer_OBFData_Type_Init, SD_vContainer_OBFData_Type_Close,
        {
            (ContainerInitFn)SD_vContainer_OBFData_Init,
            (ContainerCloseFn)SD_vContainer_OBFData_Close,
        },
    },
};

SD_SShaderObjectInterface gSDShaderObjectInterfaces[SD_NUM_TYPES] = {
    {   // SD_TYPE_PRELIT_TEXTURED
        NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
        {
            (StaticInitFn)SD_vShaderObject_PrelitTextured_Static_Init,
            SD_vShaderObject_PrelitTextured_Static_Close,
            SD_vShaderObject_PrelitTextured_Static_Render,
        },
        { 0 },
        {
            (DynamicInitFn)SD_vShaderObject_PrelitTextured_Dynamic_Init,
            (DynamicCloseFn)SD_vShaderObject_PrelitTextured_Dynamic_Close,
            (DynamicRenderFn)SD_vShaderObject_PrelitTextured_Dynamic_Render,
            (DynamicRefreshFn)SD_vShaderObject_PrelitTextured_Dynamic_Refresh,
        },
    },
    {   // SD_TYPE_PRELIT_NON_TEXTURED
        NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
        {
            (StaticInitFn)SD_vShaderObject_PrelitNonTextured_Static_Init,
            SD_vShaderObject_PrelitNonTextured_Static_Close,
            SD_vShaderObject_PrelitNonTextured_Static_Render,
        },
    },
    {   // SD_TYPE_PRELIT_TEXTURED_MORPH
        NULL, NULL,
        (SetParametersFn)SD_vShaderObject_PrelitTexturedMorph_Type_SetParameters,
        NULL, NULL, NULL, NULL, NULL, NULL,
        {
            (StaticInitFn)SD_vShaderObject_PrelitTexturedMorph_Static_Init,
            SD_vShaderObject_PrelitTexturedMorph_Static_Close,
            SD_vShaderObject_PrelitTexturedMorph_Static_Render,
        },
    },
    {   // SD_TYPE_PRELIT_NON_TEXTURED_MORPH
        NULL, NULL,
        (SetParametersFn)SD_vShaderObject_PrelitNonTexturedMorph_Type_SetParameters,
        NULL, NULL, NULL, NULL, NULL, NULL,
        {
            (StaticInitFn)SD_vShaderObject_PrelitNonTexturedMorph_Static_Init,
            SD_vShaderObject_PrelitNonTexturedMorph_Static_Close,
            SD_vShaderObject_PrelitNonTexturedMorph_Static_Render,
        },
    },
    {   // SD_TYPE_PRELIT_RGBA_UV_ANIMATION
        NULL, NULL,
        (SetParametersFn)SD_vShaderObject_PrelitRGBAUVAnimation_Type_SetParameters,
        NULL, NULL, NULL, NULL, NULL, NULL,
        {
            (StaticInitFn)SD_vShaderObject_PrelitRGBAUVAnimation_Static_Init,
            SD_vShaderObject_PrelitRGBAUVAnimation_Static_Close,
            SD_vShaderObject_PrelitRGBAUVAnimation_Static_Render,
        },
    },
    {   // SD_TYPE_PRELIT_UV_ANIMATION
        NULL, NULL,
        (SetParametersFn)SD_vShaderObject_PrelitUVAnimation_Type_SetParameters,
        NULL, NULL, NULL, NULL, NULL, NULL,
        {
            (StaticInitFn)SD_vShaderObject_PrelitUVAnimation_Static_Init,
            SD_vShaderObject_PrelitUVAnimation_Static_Close,
            SD_vShaderObject_PrelitUVAnimation_Static_Render,
        },
        { 0 },
        {
            (DynamicInitFn)SD_vShaderObject_PrelitUVAnimation_Dynamic_Init,
            (DynamicCloseFn)SD_vShaderObject_PrelitUVAnimation_Dynamic_Close,
            (DynamicRenderFn)SD_vShaderObject_PrelitUVAnimation_Dynamic_Render,
            (DynamicRefreshFn)SD_vShaderObject_PrelitUVAnimation_Dynamic_Refresh,
        },
    },
    {   // SD_TYPE_SPECULAR_MAPPING
        NULL, NULL,
        (SetParametersFn)SD_vShaderObject_SpecularMapping_Type_SetParameters,
        NULL, NULL, NULL, NULL, NULL, NULL,
        {
            (StaticInitFn)SD_vShaderObject_SpecularMapping_Static_Init,
            SD_vShaderObject_SpecularMapping_Static_Close,
            SD_vShaderObject_SpecularMapping_Static_Render,
        },
    },
    {   // SD_TYPE_BUMP_MAPPING
        NULL, NULL,
        (SetParametersFn)SD_vShaderObject_BumpMapping_Type_SetParameters,
        NULL, NULL, NULL, NULL, NULL, NULL,
        {
            (StaticInitFn)SD_vShaderObject_BumpMapping_Static_Init,
            SD_vShaderObject_BumpMapping_Static_Close,
            SD_vShaderObject_BumpMapping_Static_Render,
        },
    },
    {   // SD_TYPE_LAMBERT_TEXTURED
        NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
        {
            (StaticInitFn)SD_vShaderObject_LambertTextured_Static_Init,
            SD_vShaderObject_LambertTextured_Static_Close,
            SD_vShaderObject_LambertTextured_Static_Render,
        },
    },
    {   // SD_TYPE_PARTICLE
        SD_vShaderObject_Particle_Type_Init, SD_vShaderObject_Particle_Type_Close, NULL,
        SD_vShaderObject_Particle_Type_BeginFrame, SD_vShaderObject_Particle_Type_EndFrame,
        NULL, NULL, NULL, NULL,
        { NULL },
        { 0 },
        {
            (DynamicInitFn)SD_vShaderObject_Particle_Dynamic_Init,
            (DynamicCloseFn)SD_vShaderObject_Particle_Dynamic_Close,
            (DynamicRenderFn)SD_vShaderObject_Particle_Dynamic_Render,
            (DynamicRefreshFn)SD_vShaderObject_Particle_Dynamic_Refresh,
        },
    },
    {   // SD_TYPE_SHADOW_MASK
        NULL, NULL,
        (SetParametersFn)SD_vShaderObject_ShadowMask_Type_SetParameters,
        NULL, NULL, NULL, NULL, NULL, NULL,
        {
            (StaticInitFn)SD_vShaderObject_ShadowMask_Static_Init,
            SD_vShaderObject_ShadowMask_Static_Close,
            SD_vShaderObject_ShadowMask_Static_Render,
        },
    },
    {   // SD_TYPE_GLOWS
        GlowsRenderData_InitModule, GlowsRenderData_CloseModule, NULL, NULL, NULL, NULL, NULL, NULL,
        NULL,
        { NULL },
        { 0 },
        {
            (DynamicInitFn)SD_vShaderObject_Glows_Dynamic_Init,
            (DynamicCloseFn)SD_vShaderObject_Glows_Dynamic_Close,
            (DynamicRenderFn)SD_vShaderObject_Glows_Dynamic_Render,
            (DynamicRefreshFn)SD_vShaderObject_Glows_Dynamic_Refresh,
        },
    },
    {   // SD_TYPE_RAIN
        SD_vShaderObject_Rain_Type_Init, SD_vShaderObject_Rain_Type_Close, NULL,
        SD_vShaderObject_Rain_Type_BeginFrame, SD_vShaderObject_Rain_Type_EndFrame,
        SD_vShaderObject_Rain_Type_BeginView, SD_vShaderObject_Rain_Type_EndView, NULL, NULL,
        { NULL },
        { 0 },
        {
            (DynamicInitFn)SD_vShaderObject_Rain_Dynamic_Init,
            (DynamicCloseFn)SD_vShaderObject_Rain_Dynamic_Close,
            (DynamicRenderFn)SD_vShaderObject_Rain_Dynamic_Render,
            (DynamicRefreshFn)SD_vShaderObject_Rain_Dynamic_Refresh,
        },
    },
    { NULL },          // 13
    { NULL },          // 14
    { NULL },          // 15
    { NULL },          // 16
    {   // SD_TYPE_GRASS
        SD_vShaderObject_Grass_Type_Init, SD_vShaderObject_Grass_Type_Close,
        SD_vShaderObject_Grass_Type_SetParameters, NULL, NULL, NULL, NULL, NULL, NULL,
        {
            (StaticInitFn)SD_vShaderObject_Grass_Static_Init,
            SD_vShaderObject_Grass_Static_Close,
            SD_vShaderObject_Grass_Static_Render,
        },
    },
    { NULL },          // 18
    {   // SD_TYPE_PRELIT_TEXTURED_LINE
        NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
        { NULL },
        { 0 },
        {
            (DynamicInitFn)SD_vShaderObject_PrelitTexturedLine_Dynamic_Init,
            (DynamicCloseFn)SD_vShaderObject_PrelitTexturedLine_Dynamic_Close,
            (DynamicRenderFn)SD_vShaderObject_PrelitTexturedLine_Dynamic_Render,
            (DynamicRefreshFn)SD_vShaderObject_PrelitTexturedLine_Dynamic_Refresh,
        },
    },
};

// The types started outside a round too: all but the particles, glows, rain and grass.
static u8 gSDShaderObjectTypeAlwaysInit[SD_NUM_TYPES] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 0,
    1, 0, 0, 1, 1, 1, 1, 0, 1, 1,
};
