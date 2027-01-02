// morphanim.h: GoShaderObjectCommon_MorphAnimManager_Gc.c, the manager of the shader objects' morph
// animations.

#ifndef MORPHANIM_H
#define MORPHANIM_H

#include "engine.h"

// A morph animation, which also holds its shader object's display list (SD_UShaderObjectData_Static,
// shaderdata.h, built by ShaderData_BuildDisplayList). It moves some vertices of the object along an offset
// each.
typedef struct MorphAnim {
    u32  nListSize;             // 0x00  the display list's size in bytes
    void* pList;                // 0x04  the display list
    u8   bNoPosArray;           // 0x08  1: the object's mesh has more than one part, each with its own
                                //       positions, so the list the parts share sets no position
                                //       array and the object's render sets it
    u8   nIndex;                // 0x09  its slot in the manager
    u16  nVerts;                // 0x0A  how many vertices morph; 0: no morph data
    f32  fScale;                // 0x0C  how far an offset of 127 moves a vertex at weight 1
    u16* pVertIndices;          // 0x10  } each morphed vertex's number, its position before the morph
    f32* pBasePos;              // 0x14  } (three f32s) and its offset (three s8s)
    s8*  pOffsets;              // 0x18  }
    f32* pPositions;            // 0x1C  the object's position array, which the morph rewrites
} MorphAnim;

#define MORPHANIM_MAX_ANIMS 600

// The manager.
typedef struct MorphAnimManager {
    s32  nAnims;                // 0x000
    s32  nUnreadVerts;          // 0x004  the animations' morphed vertices together
    u32  aLastUpdateFrames[MORPHANIM_MAX_ANIMS]; // 0x008  per animation: the frame (gSession.nFrameCount) it
                                //        was last brought up to date in
} MorphAnimManager;
LAYOUT_ASSERT(MorphAnimManager, 0x968);

void MorphAnim_Init(void);
void MorphAnim_Shutdown(void);
s32  MorphAnim_GetCount(void);
u32  MorphAnim_GetLastUpdateFrame(u8 nIndex);
void MorphAnim_Free(MorphAnim* pAnim);
// Around the building of an object's display list, which records each vertex's offset.
void MorphAnim_StartRecording(MorphAnim* pAnim);
void MorphAnim_RecordVertex(MorphAnim* pAnim, u16 nVert, s8* pOffset);
void MorphAnim_StopRecording(MorphAnim* pAnim);
void MorphAnim_Update(MorphAnim* pAnim, f32 fWeight);

#endif
