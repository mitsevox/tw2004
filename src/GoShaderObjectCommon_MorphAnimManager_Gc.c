// GoShaderObjectCommon_MorphAnimManager_Gc.c: the manager of the shader objects' morph animations,
// which reshape model parts as they are drawn. Each animation moves some of a part's vertices, along
// an offset of their own, by a weight that changes from frame to frame.

#include "morphanim.h"
#include "charstate.h"
#include "golfer.h"

static MorphAnimManager* gpMorphAnimManager;

// The most vertices of one object that can be recorded.
#define MORPHANIM_MAX_VERTS 1000

static void MorphAnim_Add(MorphAnim* pAnim);
static void MorphAnim_Remove(MorphAnim* pAnim);

void MorphAnim_Init(void) {
    gpMorphAnimManager = Circular_MemAllocFunc(sizeof(MorphAnimManager), MEMTYPE_LOW, 32,
                                               "GoShaderObjectCommon_MorphAnimManager_Gc.c", 85);
    Mem_set(gpMorphAnimManager, 0, sizeof(MorphAnimManager));
}

void MorphAnim_Shutdown(void) {
    Circular_MemFreeFunc(gpMorphAnimManager);
    gpMorphAnimManager = NULL;
}

// Before an object's drawing commands are read: make room for the most vertices that can be recorded.
void MorphAnim_StartRecording(MorphAnim* pAnim) {
    if (HwsRender_IsMorphAnimAllowed()) {
        pAnim->fScale = 0.0f;
        pAnim->nVerts = 0;
        pAnim->pVertIndices = NULL;
        pAnim->pBasePos = NULL;
        pAnim->pOffsets = NULL;
        pAnim->pPositions = NULL;
        pAnim->pVertIndices = Circular_MemAllocFunc(MORPHANIM_MAX_VERTS * sizeof(u16), MEMTYPE_HIGH, 32,
                                                    "GoShaderObjectCommon_MorphAnimManager_Gc.c", 127);
        pAnim->pBasePos = Circular_MemAllocFunc(MORPHANIM_MAX_VERTS * (3 * sizeof(f32)), MEMTYPE_HIGH, 32,
                                                "GoShaderObjectCommon_MorphAnimManager_Gc.c", 129);
        pAnim->pOffsets = Circular_MemAllocFunc(MORPHANIM_MAX_VERTS * (3 * sizeof(s8)), MEMTYPE_HIGH, 32,
                                                "GoShaderObjectCommon_MorphAnimManager_Gc.c", 131);
    }
}

// Record vertex nVert's morph offset (three s8s) and its position. A vertex is recorded once, however
// many primitives share it, and not at all when its offset is zero. pAnim is NULL while the object's
// commands have not asked for a morph.
void MorphAnim_RecordVertex(MorphAnim* pAnim, u16 nVert, s8* pOffset) {
    int i;
    if (!HwsRender_IsMorphAnimAllowed()) return;
    if (pAnim == NULL) return;
    if (pOffset[0] == 0 && pOffset[1] == 0 && pOffset[2] == 0) return;
    for (i = 0; i < pAnim->nVerts; i++) {
        if (nVert == pAnim->pVertIndices[i]) return;
    }
    pAnim->pVertIndices[i] = nVert;
    pAnim->pOffsets[i * 3] = pOffset[0];
    pAnim->pOffsets[i * 3 + 1] = pOffset[1];
    pAnim->pOffsets[i * 3 + 2] = pOffset[2];
    pAnim->pBasePos[i * 3] = pAnim->pPositions[nVert * 3];
    pAnim->pBasePos[i * 3 + 1] = pAnim->pPositions[nVert * 3 + 1];
    pAnim->pBasePos[i * 3 + 2] = pAnim->pPositions[nVert * 3 + 2];
    pAnim->nVerts++;
}

// Once the display list is built: move the recorded vertices into buffers of their exact size and
// add the animation to the manager (not when no vertex was recorded).
void MorphAnim_StopRecording(MorphAnim* pAnim) {
    u16* pVertIndices = pAnim->pVertIndices;
    f32* pBasePos = pAnim->pBasePos;
    s8* pOffsets = pAnim->pOffsets;
    if (!HwsRender_IsMorphAnimAllowed()) return;
    if (pAnim->nVerts != 0) {
        pAnim->pVertIndices = Circular_MemAllocFunc(pAnim->nVerts * sizeof(u16), MEMTYPE_LOW, 32,
                                                    "GoShaderObjectCommon_MorphAnimManager_Gc.c", 206);
        pAnim->pBasePos = Circular_MemAllocFunc(pAnim->nVerts * (3 * sizeof(f32)), MEMTYPE_LOW, 32,
                                                "GoShaderObjectCommon_MorphAnimManager_Gc.c", 208);
        pAnim->pOffsets = Circular_MemAllocFunc(pAnim->nVerts * (3 * sizeof(s8)), MEMTYPE_LOW, 32,
                                                "GoShaderObjectCommon_MorphAnimManager_Gc.c", 210);
        Mem_cpy(pAnim->pVertIndices, pVertIndices, pAnim->nVerts * sizeof(u16));
        Mem_cpy(pAnim->pBasePos, pBasePos, pAnim->nVerts * (3 * sizeof(f32)));
        Mem_cpy(pAnim->pOffsets, pOffsets, pAnim->nVerts * (3 * sizeof(s8)));
        MorphAnim_Add(pAnim);
    } else {
        pAnim->pVertIndices = NULL;
        pAnim->pBasePos = NULL;
        pAnim->pOffsets = NULL;
    }
    Circular_MemFreeFunc(pVertIndices);
    Circular_MemFreeFunc(pBasePos);
    Circular_MemFreeFunc(pOffsets);
}

static void MorphAnim_Add(MorphAnim* pAnim) {
    pAnim->nIndex = gpMorphAnimManager->nAnims;
    gpMorphAnimManager->nUnreadVerts += pAnim->nVerts;
    gpMorphAnimManager->aLastUpdateFrames[gpMorphAnimManager->nAnims] = 0;
    gpMorphAnimManager->nAnims++;
}

// Only the counts go down: the other animations keep their indices.
static void MorphAnim_Remove(MorphAnim* pAnim) {
    gpMorphAnimManager->nAnims--;
    gpMorphAnimManager->nUnreadVerts -= pAnim->nVerts;
}

void MorphAnim_Free(MorphAnim* pAnim) {
    if (pAnim->nVerts != 0) {
        Circular_MemFreeFunc(pAnim->pVertIndices);
        Circular_MemFreeFunc(pAnim->pBasePos);
        Circular_MemFreeFunc(pAnim->pOffsets);
        pAnim->pVertIndices = NULL;
        pAnim->pBasePos = NULL;
        pAnim->pOffsets = NULL;
        MorphAnim_Remove(pAnim);
    }
}

s32 MorphAnim_GetCount(void) {
    return gpMorphAnimManager->nAnims;
}

u32 MorphAnim_GetLastUpdateFrame(u8 nIndex) {
    return gpMorphAnimManager->aLastUpdateFrames[nIndex];
}

// Move the object's morphed vertices to where weight fWeight puts them (0: their places before the
// morph), and note the frame it was done in.
void MorphAnim_Update(MorphAnim* pAnim, f32 fWeight) {
    int i = pAnim->nVerts - 1;
    f32 fScale = (1.0f / 127.0f) * (pAnim->fScale * fWeight);
    // the last morphed vertex's number, and the z of its first position and of its offset
    u16* pVertIndex = pAnim->pVertIndices + i;
    f32* pX = pAnim->pPositions;
    f32* pBasePos = pAnim->pBasePos + i * 3 + 2;
    s8* pOffset = pAnim->pOffsets + i * 3 + 2;
    f32* pY = pX + 1;
    f32* pZ = pX + 2;

    for (; i >= 0; i--) {
        u16 nVert = *pVertIndex;
        int nCoord = nVert * 3;
        pZ[nCoord] = pOffset[0] * fScale + pBasePos[0];
        pY[nCoord] = pOffset[-1] * fScale + pBasePos[-1];
        pX[nCoord] = pOffset[-2] * fScale + pBasePos[-2];
        pVertIndex--;
        pOffset -= 3;
        pBasePos -= 3;
    }
    gpMorphAnimManager->aLastUpdateFrames[pAnim->nIndex] = gSession.nFrameCount;
}
