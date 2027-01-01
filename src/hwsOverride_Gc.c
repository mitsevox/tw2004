// hwsOverride_Gc.c: per-channel overrides of a skin's channels on the GameCube renderer: a table with a
// pointer per channel of a SkinDesc, filled from a block of memory sized for the channels that take one
// (flag 0x100000). Skin.c and SkinMorph.c use them.

#include "engine.h"
#include "platform.h"
#include "charstate.h"

static s32 fn_80112964(SkinDesc* pDesc);

// The memory the channels of pDesc with flag 0x100000 need together.
static s32 fn_80112804(SkinDesc* pDesc) {
    s32 nSize = 0;
    int i;

    for (i = 0; i < pDesc->nOverrideChannels; i++) {
        if (pDesc->pChannels[i].uFlags & 0x100000) {
            nSize += pDesc->pChannels[i].nSize;
        }
    }
    return nSize;
}

// A memory block of nSize bytes (0: what pDesc's overridden channels need).
static HwsMemBlock* fn_80112848(SkinDesc* pDesc, s32 nSize, int nMode) {
    HwsMemBlock* pBlock;

    if (nSize == 0) {
        nSize = fn_80112804(pDesc);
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

HwsMemBlock* fn_801128C8(SkinDesc* pDesc, s32 nSize) {
    return fn_80112848(pDesc, nSize, MEMTYPE_LOW);
}

HwsMemBlock* fn_801128EC(SkinDesc* pDesc, s32 nSize) {
    return fn_80112848(pDesc, nSize, MEMTYPE_HIGH);
}

void fn_80112910(HwsMemBlock* pBlock) {
    if (pBlock != NULL) {
        Circular_MemFreeFunc(pBlock);
    }
}

// The next nSize bytes of the block, or NULL when it has no more.
static void* fn_80112938(HwsMemBlock* pBlock, s32 nSize) {
    s32 nUsed = pBlock->nUsed;
    void* p = NULL;
    s32 nEnd = nUsed + nSize;

    if (nEnd <= pBlock->nSize) {
        p = pBlock->pData + nUsed;
        pBlock->nUsed = nEnd;
    }
    return p;
}

static s32 fn_80112964(SkinDesc* pDesc) {
    return pDesc->nOverrideChannels;
}

// An override table for nChannels channels (0: all of pDesc's), every entry empty.
static HwsOverrideTable* fn_8011296C(SkinDesc* pDesc, s32 nMeshes, int nMode) {
    HwsOverrideTable* pTable;
    s32 n = nMeshes;

    if (n == 0) {
        n = fn_80112964(pDesc);
    }
    if (n == 0) {
        return NULL;
    }
    pTable = Circular_MemAllocFunc(n * 4 + sizeof(HwsOverrideTable), nMode, 16, "hwsOverride_Gc.c", 129);
    pTable->nChannels = n;
    pTable->pDesc = pDesc;
    pTable->apChannelData = (void**)(pTable + 1);
    memset(pTable->apChannelData, 0, n * sizeof(void*));
    return pTable;
}

HwsOverrideTable* fn_80112A10(SkinDesc* pDesc, s32 nMeshes) {
    return fn_8011296C(pDesc, nMeshes, MEMTYPE_LOW);
}

HwsOverrideTable* fn_80112A34(SkinDesc* pDesc, s32 nMeshes) {
    return fn_8011296C(pDesc, nMeshes, MEMTYPE_HIGH);
}

void fn_80112A58(HwsOverrideTable* pTable) {
    if (pTable != NULL) {
        Circular_MemFreeFunc(pTable);
    }
}

// Channel i's override: its memory from pBlock (kept from before when bKeep is set).
void* fn_80112A80(HwsMemBlock* pBlock, HwsOverrideTable* pTable, int i, u8 bKeep) {
    void* p;

    if (pBlock == NULL || i >= pTable->nChannels) {
        return NULL;
    }
    if (bKeep && pTable->apChannelData[i] != NULL) {
        return pTable->apChannelData[i];
    }
    p = fn_80112938(pBlock, pTable->pDesc->pChannels[i].nSize);
    pTable->apChannelData[i] = p;
    return p;
}

void fn_80112B18(HwsOverrideTable* pTable, int i, void* p) {
    if (i < pTable->nChannels) {
        pTable->apChannelData[i] = p;
    }
}

void fn_80112B34(void) {
    HwsDrawState* p = &gHwsRenderState.draw;

    memset(p, 0, 4);
    p->pRefs = &p->refs;
    p->pUnread = p->aUnread;
}
