// GoShaderObjectCommon_MorphAnimManager_Gc.c: the manager of the shader objects' morph
// animations, which move some of a model's vertices along an offset each.

#include "morphanim.h"
#include "character.h"
#include "charstate.h"
#include "golfer.h"

static MorphAnimMgr* gpMorphAnimMgr;

// The most vertices of one object that can be recorded.
#define MORPHANIM_MAX_VERTS 1000

static void MorphAnim_Add(MorphAnim* pAnim);
static void MorphAnim_Remove(MorphAnim* pAnim);

void MorphAnim_Init(void) {
    gpMorphAnimMgr = Circular_MemAllocFunc(sizeof(MorphAnimMgr), MEMTYPE_LOW, 32,
                                           "GoShaderObjectCommon_MorphAnimManager_Gc.c", 85);
    Mem_set(gpMorphAnimMgr, 0, sizeof(MorphAnimMgr));
}

void MorphAnim_Shutdown(void) {
    Circular_MemFreeFunc(gpMorphAnimMgr);
    gpMorphAnimMgr = NULL;
}

// Before an object's display list is built: make room for every vertex it may record. Nothing when
// this hole has no morph animations.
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
        pAnim->pBasePos = Circular_MemAllocFunc(MORPHANIM_MAX_VERTS * 12, MEMTYPE_HIGH, 32,
                                                "GoShaderObjectCommon_MorphAnimManager_Gc.c", 129);
        pAnim->pOffsets = Circular_MemAllocFunc(MORPHANIM_MAX_VERTS * 3, MEMTYPE_HIGH, 32,
                                                "GoShaderObjectCommon_MorphAnimManager_Gc.c", 131);
    }
}

// Record vertex nVert's morph offset pDelta (three s8s) and its position, unless the offset is zero
// or the vertex is recorded already.
void MorphAnim_RecordVertex(MorphAnim* pAnim, u16 nVert, s8* pDelta) {
    int i;
    if (!HwsRender_IsMorphAnimAllowed()) return;
    if (pAnim == NULL) return;
    if (pDelta[0] == 0 && pDelta[1] == 0 && pDelta[2] == 0) return;
    for (i = 0; i < pAnim->nVerts; i++) {
        if (nVert == pAnim->pVertIndices[i]) return;
    }
    pAnim->pVertIndices[i] = nVert;
    pAnim->pOffsets[i * 3] = pDelta[0];
    pAnim->pOffsets[i * 3 + 1] = pDelta[1];
    pAnim->pOffsets[i * 3 + 2] = pDelta[2];
    pAnim->pBasePos[i * 3] = pAnim->pPositions[nVert * 3];
    pAnim->pBasePos[i * 3 + 1] = pAnim->pPositions[nVert * 3 + 1];
    pAnim->pBasePos[i * 3 + 2] = pAnim->pPositions[nVert * 3 + 2];
    pAnim->nVerts++;
}

// Once the display list is built: move the recorded vertices into buffers of their exact size and
// add the animation to the manager (none when no vertex morphs).
void MorphAnim_StopRecording(MorphAnim* pAnim) {
    u16* pVertIndices = pAnim->pVertIndices;
    f32* pBasePos = pAnim->pBasePos;
    s8* pOffsets = pAnim->pOffsets;
    if (!HwsRender_IsMorphAnimAllowed()) return;
    if (pAnim->nVerts != 0) {
        pAnim->pVertIndices = Circular_MemAllocFunc(pAnim->nVerts * sizeof(u16), MEMTYPE_LOW, 32,
                                                    "GoShaderObjectCommon_MorphAnimManager_Gc.c", 206);
        pAnim->pBasePos = Circular_MemAllocFunc(pAnim->nVerts * 12, MEMTYPE_LOW, 32,
                                                "GoShaderObjectCommon_MorphAnimManager_Gc.c", 208);
        pAnim->pOffsets = Circular_MemAllocFunc(pAnim->nVerts * 3, MEMTYPE_LOW, 32,
                                                "GoShaderObjectCommon_MorphAnimManager_Gc.c", 210);
        Mem_cpy(pAnim->pVertIndices, pVertIndices, pAnim->nVerts * sizeof(u16));
        Mem_cpy(pAnim->pBasePos, pBasePos, pAnim->nVerts * 12);
        Mem_cpy(pAnim->pOffsets, pOffsets, pAnim->nVerts * 3);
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
    pAnim->nIndex = gpMorphAnimMgr->nCount;
    gpMorphAnimMgr->nVerts += pAnim->nVerts;
    gpMorphAnimMgr->aLastUpdateFrames[gpMorphAnimMgr->nCount] = 0;
    gpMorphAnimMgr->nCount++;
}

static void MorphAnim_Remove(MorphAnim* pAnim) {
    gpMorphAnimMgr->nCount--;
    gpMorphAnimMgr->nVerts -= pAnim->nVerts;
}

// Free an animation's data.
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
    return gpMorphAnimMgr->nCount;
}

u32 MorphAnim_GetLastUpdateFrame(u8 nIndex) {
    return gpMorphAnimMgr->aLastUpdateFrames[nIndex];
}

// Move each recorded vertex to its position plus its morph offset scaled by
// fScale * fWeight, and note that the animation was brought up to date this frame.
void MorphAnim_Update(MorphAnim* pAnim, f32 fWeight) {
    int i = pAnim->nVerts - 1;
    f32 fScale = (1.0f / 127.0f) * (pAnim->fScale * fWeight);
    u16* pVert = pAnim->pVertIndices + i;
    f32* pX = pAnim->pPositions;
    f32* pBase = pAnim->pBasePos + i * 3 + 2;
    s8* pDelta = pAnim->pOffsets + i * 3 + 2;
    f32* pY = pX + 1;
    f32* pZ = pX + 2;

    for (; i >= 0; i--) {
        u16 nVert = *pVert;
        int n = nVert * 3;
        pZ[n] = pDelta[0] * fScale + pBase[0];
        pY[n] = pDelta[-1] * fScale + pBase[-1];
        pX[n] = pDelta[-2] * fScale + pBase[-2];
        pVert--;
        pDelta -= 3;
        pBase -= 3;
    }
    gpMorphAnimMgr->aLastUpdateFrames[pAnim->nIndex] = gSession.nFrameCount;
}

void SKA_FreeClip(Clip* pClip) {
    if (pClip->pUnreadLoadedAt != NULL) {
        Circular_MemFreeFunc(pClip->pUnreadLoadedAt);
    }
}
