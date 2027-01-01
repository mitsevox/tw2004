// hwsOverride_Gc.c: what lets one skin draw channels (vertices, matrices) other than its description's:
// a table with a pointer per channel that can be replaced, and a block of memory the replacements'
// data can be cut from.

#include "engine.h"
#include "platform.h"
#include "charstate.h"

// The bytes all of the description's replaceable channels (SKINCHANNEL_OVERRIDE) take together.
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

// A memory block with room for nSize bytes, or with 0 for all of the description's replaceable
// channels; NULL when it has none.
static HwsMemBlock* HwsMemBlock_Create(SkinDesc* pDesc, s32 nSize, TTypeAcces nMemType) {
    HwsMemBlock* pBlock;

    if (nSize == 0) {
        nSize = HwsMemBlock_CalcSize(pDesc);
    }
    if (nSize == 0) {
        return NULL;
    }
    pBlock = Circular_MemAllocFunc(nSize + sizeof(HwsMemBlock), nMemType, 16, "hwsOverride_Gc.c", 60);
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

// Cuts the next nSize bytes from the block; NULL when it has fewer left.
static void* HwsMemBlock_Alloc(HwsMemBlock* pBlock, s32 nSize) {
    s32 nUsed = pBlock->nUsed;
    void* pData = NULL;
    s32 nEnd = nUsed + nSize;

    if (nEnd <= pBlock->nSize) {
        pData = pBlock->pData + nUsed;
        pBlock->nUsed = nEnd;
    }
    return pData;
}

static s32 HwsOverrideTable_GetNumChannels(SkinDesc* pDesc) {
    return pDesc->nOverrideChannels;
}

// An override table for the description's first nChannels channels, or with 0 for all up to its last
// replaceable one, with every entry empty; NULL when it has none.
static HwsOverrideTable* HwsOverrideTable_Create(SkinDesc* pDesc, s32 nChannels, TTypeAcces nMemType) {
    HwsOverrideTable* pTable;
    s32 nEntries = nChannels;

    if (nEntries == 0) {
        nEntries = HwsOverrideTable_GetNumChannels(pDesc);
    }
    if (nEntries == 0) {
        return NULL;
    }
    pTable = Circular_MemAllocFunc(nEntries * 4 + sizeof(HwsOverrideTable), nMemType, 16,
                                   "hwsOverride_Gc.c", 129);
    pTable->nChannels = nEntries;
    pTable->pDesc = pDesc;
    pTable->apChannelData = (void**)(pTable + 1);
    memset(pTable->apChannelData, 0, nEntries * sizeof(void*));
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

// Replaces a channel's data with memory from the block, as big as the channel's own and not filled
// in, and gives its address; with bKeep, a channel already replaced keeps what it has. NULL without a
// block or for a channel the table doesn't reach. A block without room leaves the channel not
// replaced (NULL).
void* HwsOverrideTable_AllocChannel(HwsMemBlock* pBlock, HwsOverrideTable* pTable, int nChannel, u8 bKeep) {
    void* pData;

    if (pBlock == NULL || nChannel >= pTable->nChannels) {
        return NULL;
    }
    if (bKeep && pTable->apChannelData[nChannel] != NULL) {
        return pTable->apChannelData[nChannel];
    }
    pData = HwsMemBlock_Alloc(pBlock, pTable->pDesc->pChannels[nChannel].nSize);
    pTable->apChannelData[nChannel] = pData;
    return pData;
}

// Replaces a channel's data with pData; nothing for a channel the table doesn't reach.
void HwsOverrideTable_SetChannel(HwsOverrideTable* pTable, int nChannel, void* pData) {
    if (nChannel < pTable->nChannels) {
        pTable->apChannelData[nChannel] = pData;
    }
}
