// hwsOverride_Gc.c: per-channel overrides of a skin's channels on the GameCube renderer: a table with a
// pointer per channel of a SkinDesc, filled from a block of memory sized for the channels that take one
// (flag 0x100000). Skin.c and SkinMorph.c use them.

#include "engine.h"
#include "platform.h"
#include "charstate.h"

static s32 HwsOverrideTable_GetNumMeshes(SkinDesc* pDesc);

// The memory the channels of pDesc with flag 0x100000 need together.
static s32 HwsMemBlock_CalcSize(SkinDesc* pDesc) {
    s32 nSize = 0;
    int i;

    for (i = 0; i < pDesc->nOverrideMeshes; i++) {
        if (pDesc->pMeshes[i].uFlags & SKINMESH_OVERRIDE) {
            nSize += pDesc->pMeshes[i].nSize;
        }
    }
    return nSize;
}

// A memory block of nSize bytes (0: what pDesc's overridden channels need).
static HwsMemBlock* HwsMemBlock_Create(SkinDesc* pDesc, s32 nSize, int nMode) {
    HwsMemBlock* pBlock;

    if (nSize == 0) {
        nSize = HwsMemBlock_CalcSize(pDesc);
    }
    if (nSize == 0) {
        return NULL;
    }
    pBlock = Circular_MemAllocFunc(nSize + sizeof(HwsMemBlock), nMode, 16, "hwsOverride_Gc.c", 60);
    pBlock->nSize = nSize;
    pBlock->nUsed = 0;
    pBlock->pData = (u8*)(pBlock + 1);
    return pBlock;
}

HwsMemBlock* HwsMemBlock_CreateLow(SkinDesc* pDesc, s32 nSize) {
    return HwsMemBlock_Create(pDesc, nSize, MEMTYPE_LOW);
}

HwsMemBlock* HwsMemBlock_CreateHigh(SkinDesc* pDesc, s32 nSize) {
    return HwsMemBlock_Create(pDesc, nSize, MEMTYPE_HIGH);
}

void HwsMemBlock_Destroy(HwsMemBlock* pBlock) {
    if (pBlock != NULL) {
        Circular_MemFreeFunc(pBlock);
    }
}

// The next nSize bytes of the block, or NULL when it has no more.
static void* HwsMemBlock_Alloc(HwsMemBlock* pBlock, s32 nSize) {
    s32 nUsed = pBlock->nUsed;
    void* p = NULL;
    s32 nEnd = nUsed + nSize;

    if (nEnd <= pBlock->nSize) {
        p = pBlock->pData + nUsed;
        pBlock->nUsed = nEnd;
    }
    return p;
}

static s32 HwsOverrideTable_GetNumMeshes(SkinDesc* pDesc) {
    return pDesc->nOverrideMeshes;
}

// An override table for nMeshes channels (0: all of pDesc's), every entry empty.
static HwsOverrideTable* HwsOverrideTable_Create(SkinDesc* pDesc, s32 nMeshes, int nMode) {
    HwsOverrideTable* pTable;
    s32 n = nMeshes;

    if (n == 0) {
        n = HwsOverrideTable_GetNumMeshes(pDesc);
    }
    if (n == 0) {
        return NULL;
    }
    pTable = Circular_MemAllocFunc(n * 4 + sizeof(HwsOverrideTable), nMode, 16, "hwsOverride_Gc.c", 129);
    pTable->nMeshes = n;
    pTable->pDesc = pDesc;
    pTable->apMesh = (void**)(pTable + 1);
    memset(pTable->apMesh, 0, n * sizeof(void*));
    return pTable;
}

HwsOverrideTable* HwsOverrideTable_CreateLow(SkinDesc* pDesc, s32 nMeshes) {
    return HwsOverrideTable_Create(pDesc, nMeshes, MEMTYPE_LOW);
}

HwsOverrideTable* HwsOverrideTable_CreateHigh(SkinDesc* pDesc, s32 nMeshes) {
    return HwsOverrideTable_Create(pDesc, nMeshes, MEMTYPE_HIGH);
}

void HwsOverrideTable_Destroy(HwsOverrideTable* pTable) {
    if (pTable != NULL) {
        Circular_MemFreeFunc(pTable);
    }
}

// Channel i's override: its memory from pBlock (kept from before when bKeep is set).
void* HwsOverrideTable_AllocMesh(HwsMemBlock* pBlock, HwsOverrideTable* pTable, int i, u8 bKeep) {
    void* p;

    if (pBlock == NULL || i >= pTable->nMeshes) {
        return NULL;
    }
    if (bKeep && pTable->apMesh[i] != NULL) {
        return pTable->apMesh[i];
    }
    p = HwsMemBlock_Alloc(pBlock, pTable->pDesc->pMeshes[i].nSize);
    pTable->apMesh[i] = p;
    return p;
}

void HwsOverrideTable_SetMesh(HwsOverrideTable* pTable, int i, void* p) {
    if (i < pTable->nMeshes) {
        pTable->apMesh[i] = p;
    }
}

void HwsMeshState_Reset(void) {
    HwsMeshState* p = &gHwsRenderState.meshes;

    memset(p, 0, 4);
    p->pRefs = &p->aRefs[0];
    p->pOtherRefs = &p->aRefs[1];
}
