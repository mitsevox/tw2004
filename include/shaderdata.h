// shaderdata.h: the static shader objects, the parts of models:
// GoShaderObjectCommon_ShaderObjectsData_Gc.c, which turns an object's drawing commands into the GX
// display list it is drawn from, and the hooks of each static type.

#ifndef SHADERDATA_H
#define SHADERDATA_H

#include "engine.h"
#include "gx.h"
#include "morphanim.h"
#include "obfdata.h"

// A set of a model's vertex arrays (UObjModelRoot.aSets, dynobj.h). A model has four: set 0 is its own,
// and the others, made for meshes with more than one part, have their own copy of the positions.
typedef struct UObjArraySet {
    SD_SContainerData_OBFData arrays;   // 0x00  what the container type's functions see
    s32  nType;                 // 0x30  its container type, or UOBJARRAYSET_NOT_MADE
    UObjSetFuncs* pFuncs;       // 0x34  its type's functions
} UObjArraySet;

#define UOBJARRAYSET_NOT_MADE -1

struct SD_SShaderObjectData_Grass_StaticRenderData;

// What a static shader object keeps for its type.
typedef union SD_UShaderObjectData_Static {
    MorphAnim anim;             // every type but the grass: its display list and morph animation
    struct SD_SShaderObjectData_Grass_StaticRenderData* pGrass; // SD_TYPE_GRASS: its vertices (grassshader.h)
} SD_UShaderObjectData_Static;

// A static shader object: a part of a model's mesh, or one cell of the hole's grass. ObjPart_Init sets it
// up, ObjPart_Draw draws it and ObjPart_Shutdown closes it, each through its type's functions.
typedef struct SD_SShaderObject_Static {
    s32  nType;                 // 0x00  its type (SD_EShaderObjectType)
    SD_UShaderObjectData_Static data;   // 0x04
    UObjArraySet* pSet;         // 0x24  the vertex arrays it draws from; NULL for the grass
    UObjPartFuncs* pFuncs;      // 0x28  its type's functions
} SD_SShaderObject_Static;
LAYOUT_ASSERT(SD_SShaderObject_Static, 0x2C);

// What the parts of a model are made from: their drawing commands and how to read them.
typedef struct SD_SCommonInitShaderObjectData_Static {
    s16  nParts;                // 0x0  how many parts the mesh has; above 1, the list sets no position
                                //      array (MorphAnim.bNoPosArray)
    u8   unk2[2];
    s32  nCmdHalfwords;         // 0x4  the commands' length in u16s
    u16  nFrame;                // 0x8  the SD_SContainerData_OBFData.apPos the list sets, when it sets
                                //      one, and the one a morph rewrites
    u16  uFlags;                // 0xA  UOBJMESH_DRAW_CONSTANT_ALPHA (dynobj.h)
    u16* pCmds;                 // 0xC  the commands (SHADERCMD_*); the finished list is copied over them
} SD_SCommonInitShaderObjectData_Static;

// The drawing commands: a u16 each, followed by its arguments, also u16s.
enum {
    SHADERCMD_PRIMITIVE = 1,    // a primitive (SHADERCMD_PRIM_*), its SD_FORMAT_*, how many vertices
                                // it has, and the vertices
    SHADERCMD_TEXTURE = 2,      // a texture's packed name, the high u16 first
    SHADERCMD_SKIPPED = 3,      // one argument, which nothing uses
    SHADERCMD_BLEND_MODE = 4,   // SHADERCMD_BLEND_*
    SHADERCMD_TEX_ANIM = 5,     // how the texture scrolls: three s16s (ShaderData_ProcessTexAnimCmd)
    SHADERCMD_MORPH = 6,        // the vertices morph: an f32, MorphAnim.fScale
    SHADERCMD_TWO_TEXTURES = 7  // two textures' packed names
};
#define SHADERCMD_TEXTURE_ARGS  4   // how many u16s a texture's name takes
#define SHADERCMD_TEX_ANIM_ARGS 3

// SHADERCMD_PRIMITIVE's primitives.
enum {
    SHADERCMD_PRIM_POINTS = 0,
    SHADERCMD_PRIM_LINE_STRIP = 1,
    SHADERCMD_PRIM_TRIANGLES = 2,
    SHADERCMD_PRIM_TRIANGLE_STRIP = 3
};

// What a SHADERCMD_PRIMITIVE gives for each vertex, in this order: an index in an array for the position,
// normal, texture coordinates (UV) and color (RGBA); for the morph offset (DELTAPOS) three s8s in two u16s.
enum {
    SD_FORMAT_POS_UV_RGBA = 0,
    SD_FORMAT_POS_DELTAPOS_UV_RGBA = 1,
    SD_FORMAT_POS_DELTAPOS_RGBA = 2,
    SD_FORMAT_POS_UV_RGBA_3 = 3,        // read like SD_FORMAT_POS_UV_RGBA
    SD_FORMAT_POS_RGBA = 4,
    SD_FORMAT_NORMAL_POS_UV = 5,
    SD_FORMAT_POS_NORMAL = 6,
    SD_FORMAT_POS = 7,
    SD_FORMAT_POS_UV_RGBA_UV2 = 11      // for two textures
};

// SHADERCMD_BLEND_MODE's modes.
enum {
    SHADERCMD_BLEND_NONE = 0,
    SHADERCMD_BLEND_ALPHA = 1,          // blended by its alpha over what is drawn there
    SHADERCMD_BLEND_REPLACE = 2,        // times its alpha, in place of what is drawn there
    SHADERCMD_BLEND_SUBTRACT = 3        // taken off what is drawn there
};

// Build pAnim's display list from pInit's commands; nType is the object's type (SD_EShaderObjectType).
void ShaderData_BuildDisplayList(SD_SContainerData_OBFData* pArrays, int nType, MorphAnim* pAnim,
                                 SD_SCommonInitShaderObjectData_Static* pInit);
void ShaderData_CloseDisplayList(MorphAnim* pAnim);
void ShaderData_SetTexture(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex, u8 bFirst);

struct TerWaveData;

// GoShaderObjectContainer_OBFData_Gc.c: SD_TYPE_PRELIT_TEXTURED's static hooks.
void SD_vShaderObject_PrelitTextured_Static_Init(SD_SShaderObject_Static* pObj,
                                                 SD_SCommonInitShaderObjectData_Static* pInit);
void SD_vShaderObject_PrelitTextured_Static_Close(SD_SShaderObject_Static* pObj);
void SD_vShaderObject_PrelitTextured_Static_Render(SD_SShaderObject_Static* pObj);

// GoShaderObjectCommon_DynamicRenderingBuffer_Gc.c: the static hooks of SD_TYPE_BUMP_MAPPING...
void SD_vShaderObject_BumpMapping_Type_SetParameters(void* pParams);
void SD_vShaderObject_BumpMapping_Static_Init(SD_SShaderObject_Static* pObj,
                                              SD_SCommonInitShaderObjectData_Static* pInit);
void SD_vShaderObject_BumpMapping_Static_Close(SD_SShaderObject_Static* pObj);
void SD_vShaderObject_BumpMapping_Static_Render(SD_SShaderObject_Static* pObj);

// ...SD_TYPE_LAMBERT_TEXTURED...
void SD_vShaderObject_LambertTextured_Static_Init(SD_SShaderObject_Static* pObj,
                                                  SD_SCommonInitShaderObjectData_Static* pInit);
void SD_vShaderObject_LambertTextured_Static_Close(SD_SShaderObject_Static* pObj);
void SD_vShaderObject_LambertTextured_Static_Render(SD_SShaderObject_Static* pObj);

// ...SD_TYPE_PRELIT_NON_TEXTURED...
void SD_vShaderObject_PrelitNonTextured_Static_Init(SD_SShaderObject_Static* pObj,
                                                    SD_SCommonInitShaderObjectData_Static* pInit);
void SD_vShaderObject_PrelitNonTextured_Static_Close(SD_SShaderObject_Static* pObj);
void SD_vShaderObject_PrelitNonTextured_Static_Render(SD_SShaderObject_Static* pObj);

// ...and SD_TYPE_PRELIT_NON_TEXTURED_MORPH.
void SD_vShaderObject_PrelitNonTexturedMorph_Type_SetParameters(f32* pfWeight);
void SD_vShaderObject_PrelitNonTexturedMorph_Static_Init(SD_SShaderObject_Static* pObj,
                                                         SD_SCommonInitShaderObjectData_Static* pInit);
void SD_vShaderObject_PrelitNonTexturedMorph_Static_Close(SD_SShaderObject_Static* pObj);
void SD_vShaderObject_PrelitNonTexturedMorph_Static_Render(SD_SShaderObject_Static* pObj);

// GoShaderObject_PrelitRGBAUVAnimation_Gc.c: SD_TYPE_PRELIT_RGBA_UV_ANIMATION's hooks.
void SD_vShaderObject_PrelitRGBAUVAnimation_Type_SetParameters(struct TerWaveData* pWave);
void SD_vShaderObject_PrelitRGBAUVAnimation_Static_Init(SD_SShaderObject_Static* pObj,
                                                        SD_SCommonInitShaderObjectData_Static* pInit);
void SD_vShaderObject_PrelitRGBAUVAnimation_Static_Close(SD_SShaderObject_Static* pObj);
void SD_vShaderObject_PrelitRGBAUVAnimation_Static_Render(SD_SShaderObject_Static* pObj);

// GoShaderObject_PrelitTexturedMorph_Gc.c: SD_TYPE_PRELIT_TEXTURED_MORPH's hooks.
void SD_vShaderObject_PrelitTexturedMorph_Type_SetParameters(f32* pfWeight);
void SD_vShaderObject_PrelitTexturedMorph_Static_Init(SD_SShaderObject_Static* pObj,
                                                      SD_SCommonInitShaderObjectData_Static* pInit);
void SD_vShaderObject_PrelitTexturedMorph_Static_Close(SD_SShaderObject_Static* pObj);
void SD_vShaderObject_PrelitTexturedMorph_Static_Render(SD_SShaderObject_Static* pObj);

// GoShaderObject_PrelitUVAnimation_Gc.c: the shader object system's start, shutdown and per-frame
// update.
void SD_Init(void);
void SD_Shutdown(void);
void SD_Update(void);

// weather.c: the first step of the system's start and the last of its shutdown, both empty.
void SD_PreInit_Empty(void);
void SD_PostShutdown_Empty(void);

// GoShaderObjectCommon_RenderingMethod_Gc.c: sets up the vertex format the dynamic objects draw with
// (GX_VTXFMT2), and its empty shutdown.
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
typedef void (*StaticInitFn)(SD_SShaderObject_Static*, void*);
typedef void (*DynamicInitFn)(ShaderObject*, const void*);
typedef void (*DynamicCloseFn)(ShaderObject*);
typedef void (*DynamicRenderFn)(ShaderObject*);
typedef void (*DynamicRefreshFn)(ShaderObject*, const void*, int);

#endif
