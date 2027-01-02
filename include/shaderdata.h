// shaderdata.h: the static shader objects, model parts drawn from a GX display list:
// GoShaderObjectCommon_ShaderObjectsData_Gc.c, which turns an object's drawing commands into its
// display list, and the hooks of each static type.

#ifndef SHADERDATA_H
#define SHADERDATA_H

#include "engine.h"
#include "gx.h"
#include "morphanim.h"
#include "obfdata.h"

// A shader object's drawing commands: u16s, each command a code and its arguments
// (ShaderData_BuildDisplayList).
typedef struct ShaderCmds {
    s16  nParts;                // 0x0  how many parts the object's mesh has; above 1, the list sets no
                                //      position array (MorphAnim.bNoPosArray)
    u8   unk2[2];
    u32  nWords;                // 0x4  the commands' length in u16s
    u16  nFrame;                // 0x8  the SD_SContainerData_OBFData.apPos the list sets, when it sets
                                //      one, and the one a morph rewrites
    u16  uFlags;                // 0xA  bit 0: RenderState_SetConstantAlphaActive(1) while the list is built
    u16* pCmds;                 // 0xC  the commands; the finished list is copied over them
} ShaderCmds;

// Build pAnim's display list from pCmds; eType is the object's type (SD_EShaderObjectType).
void ShaderData_BuildDisplayList(SD_SContainerData_OBFData* pArrays, int eType, MorphAnim* pAnim,
                                 ShaderCmds* pCmds);

// A static shader object: drawn from a display list.
typedef struct StaticShaderObject {
    s32  eType;                 // 0x00  its type (SD_EShaderObjectType)
    MorphAnim anim;             // 0x04  its display list and morph animation
    SD_SContainerData_OBFData* pArrays; // 0x24  its vertex arrays
} StaticShaderObject;

void ShaderData_CloseDisplayList(MorphAnim* pAnim);
void ShaderData_SetTexture(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex, u8 bFirst);

struct TerWaveData;

// GoShaderObjectContainer_OBFData_Gc.c: SD_TYPE_PRELIT_TEXTURED's static hooks.
void SD_vShaderObject_PrelitTextured_Static_Init(StaticShaderObject* pObj, ShaderCmds* pCmds);
void SD_vShaderObject_PrelitTextured_Static_Close(StaticShaderObject* pObj);
void SD_vShaderObject_PrelitTextured_Static_Render(StaticShaderObject* pObj);

// GoShaderObjectCommon_DynamicRenderingBuffer_Gc.c: the static hooks of SD_TYPE_BUMP_MAPPING...
void SD_vShaderObject_BumpMapping_Type_SetParameters(void* pParams);
void SD_vShaderObject_BumpMapping_Static_Init(StaticShaderObject* pObj, ShaderCmds* pCmds);
void SD_vShaderObject_BumpMapping_Static_Close(StaticShaderObject* pObj);
void SD_vShaderObject_BumpMapping_Static_Render(StaticShaderObject* pObj);

// ...SD_TYPE_LAMBERT_TEXTURED...
void SD_vShaderObject_LambertTextured_Static_Init(StaticShaderObject* pObj, ShaderCmds* pCmds);
void SD_vShaderObject_LambertTextured_Static_Close(StaticShaderObject* pObj);
void SD_vShaderObject_LambertTextured_Static_Render(StaticShaderObject* pObj);

// ...SD_TYPE_PRELIT_NON_TEXTURED...
void SD_vShaderObject_PrelitNonTextured_Static_Init(StaticShaderObject* pObj, ShaderCmds* pCmds);
void SD_vShaderObject_PrelitNonTextured_Static_Close(StaticShaderObject* pObj);
void SD_vShaderObject_PrelitNonTextured_Static_Render(StaticShaderObject* pObj);

// ...and SD_TYPE_PRELIT_NON_TEXTURED_MORPH.
void SD_vShaderObject_PrelitNonTexturedMorph_Type_SetParameters(f32* pfWeight);
void SD_vShaderObject_PrelitNonTexturedMorph_Static_Init(StaticShaderObject* pObj, ShaderCmds* pCmds);
void SD_vShaderObject_PrelitNonTexturedMorph_Static_Close(StaticShaderObject* pObj);
void SD_vShaderObject_PrelitNonTexturedMorph_Static_Render(StaticShaderObject* pObj);

// GoShaderObject_PrelitRGBAUVAnimation_Gc.c: SD_TYPE_PRELIT_RGBA_UV_ANIMATION's hooks.
void SD_vShaderObject_PrelitRGBAUVAnimation_Type_SetParameters(struct TerWaveData* pWave);
void SD_vShaderObject_PrelitRGBAUVAnimation_Static_Init(StaticShaderObject* pObj, ShaderCmds* pCmds);
void SD_vShaderObject_PrelitRGBAUVAnimation_Static_Close(StaticShaderObject* pObj);
void SD_vShaderObject_PrelitRGBAUVAnimation_Static_Render(StaticShaderObject* pObj);

// GoShaderObject_PrelitTexturedMorph_Gc.c: SD_TYPE_PRELIT_TEXTURED_MORPH's hooks.
void SD_vShaderObject_PrelitTexturedMorph_Type_SetParameters(f32* pfWeight);
void SD_vShaderObject_PrelitTexturedMorph_Static_Init(StaticShaderObject* pObj, ShaderCmds* pCmds);
void SD_vShaderObject_PrelitTexturedMorph_Static_Close(StaticShaderObject* pObj);
void SD_vShaderObject_PrelitTexturedMorph_Static_Render(StaticShaderObject* pObj);

// GoShaderObject_PrelitUVAnimation_Gc.c: the shader object system's start, shutdown and per-frame
// update.
void SD_Init(void);
void SD_Shutdown(void);
void SD_Update(void);

// weather.c: the first step of the system's start and the last of its shutdown, both empty.
void SD_PreInit_Empty(void);
void SD_PostShutdown_Empty(void);

// MC_Gc.c: sets up the vertex format the dynamic objects draw with (GX_VTXFMT2), and its empty
// shutdown.
void SD_InitVertexFormat(void);
void SD_ShutdownVertexFormat_Empty(void);

// What every type's objects are drawn with.
typedef struct SD_SGlobalParameters {
    s32 nUnreadVideoFrame;      // a copy of gDispFrameCount
} SD_SGlobalParameters;

// Each type's hooks take its own object and data types, so the tables cast them to the field's.
typedef void (*ContainerInitFn)(struct UObjArraySet*, void*);
typedef void (*ContainerCloseFn)(struct UObjArraySet*);
typedef void (*SetParametersFn)(void*);
typedef void (*StaticInitFn)(struct UObjMeshPart*, void*);
typedef void (*StaticCloseFn)(struct UObjMeshPart*);
typedef void (*StaticRenderFn)(struct UObjMeshPart*);
typedef void (*DynamicInitFn)(ShaderObject*, const void*);
typedef void (*DynamicCloseFn)(ShaderObject*);
typedef void (*DynamicRenderFn)(ShaderObject*);
typedef void (*DynamicRefreshFn)(ShaderObject*, const void*, int);

#endif
