// hwsOverride_Gc.c: per-channel overrides of a skin's channels on the GameCube renderer: a table with a
// pointer per channel of a SkinDesc, filled from a block of memory sized for the channels that take one
// (SKINCHANNEL_OVERRIDE). Skin.c and SkinMorph.c use them.

#include "engine.h"
#include "platform.h"
#include "charstate.h"

static s32 HwsOverrideTable_GetNumChannels(SkinDesc* pDesc);

// The memory the channels of pDesc with SKINCHANNEL_OVERRIDE need together.
static s32 HwsMemBlock_CalcSize(SkinDesc* pDesc) {
    s32 nSize = 0;
    int i;

    for (i = 0; i < pDesc->nOverrideChannels; i++) {
        if (pDesc->pChannels[i].uFlags & SKINCHANNEL_OVERRIDE) {
            nSize += pDesc->pChannels[i].nSize;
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

static s32 HwsOverrideTable_GetNumChannels(SkinDesc* pDesc) {
    return pDesc->nOverrideChannels;
}

// An override table for nChannels channels (0: all of pDesc's), every entry empty.
static HwsOverrideTable* HwsOverrideTable_Create(SkinDesc* pDesc, s32 nChannels, int nMode) {
    HwsOverrideTable* pTable;
    s32 n = nChannels;

    if (n == 0) {
        n = HwsOverrideTable_GetNumChannels(pDesc);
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

HwsOverrideTable* HwsOverrideTable_CreateLow(SkinDesc* pDesc, s32 nChannels) {
    return HwsOverrideTable_Create(pDesc, nChannels, MEMTYPE_LOW);
}

HwsOverrideTable* HwsOverrideTable_CreateHigh(SkinDesc* pDesc, s32 nChannels) {
    return HwsOverrideTable_Create(pDesc, nChannels, MEMTYPE_HIGH);
}

void HwsOverrideTable_Destroy(HwsOverrideTable* pTable) {
    if (pTable != NULL) {
        Circular_MemFreeFunc(pTable);
    }
}

// Channel i's override: its memory from pBlock (kept from before when bKeep is set).
void* HwsOverrideTable_AllocChannel(HwsMemBlock* pBlock, HwsOverrideTable* pTable, int i, u8 bKeep) {
    void* p;

    if (pBlock == NULL || i >= pTable->nChannels) {
        return NULL;
    }
    if (bKeep && pTable->apChannelData[i] != NULL) {
        return pTable->apChannelData[i];
    }
    p = HwsMemBlock_Alloc(pBlock, pTable->pDesc->pChannels[i].nSize);
    pTable->apChannelData[i] = p;
    return p;
}

void HwsOverrideTable_SetChannel(HwsOverrideTable* pTable, int i, void* p) {
    if (i < pTable->nChannels) {
        pTable->apChannelData[i] = p;
    }
}

void HwsDrawState_Reset(void) {
    HwsDrawState* p = &gHwsRenderState.draw;

    memset(p, 0, 4);
    p->pRefs = &p->aRefs[0];
    p->pOtherRefs = &p->aRefs[1];
}
