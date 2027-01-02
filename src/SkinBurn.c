// SkinBurn.c: "burns" a golfer's body skin down to the look chosen for it: hwsBurn.c makes a description
// with only what the look needs, and this file shrinks the skin's model to match, dropping the matrices
// nothing uses any more, renumbering the rest and packing it all into one block.

#include "game_types.h"
#include "platform.h"
#include "engine.h"
#include "charstate.h"

static s32* gpBurnNewMatrixNumbers;     // while matrices are dropped: each one's new number, -1 dropped

// Drops the matrix lists of the channels the burn dropped, and gives the others their channel's number
// in the burnt description.
static void SkinBurn_RenumberMatrixLists(Skin* pSkin, HwsBurn* pBurn) {
    SkinMatrixList* aLists;
    SkinMatrixList* pSrc;
    SkinMatrixList* pDst;
    s32 i;
    s32 nCount;
    s32 nKept;
    s32 nNew;

    nKept = 0;
    i = 0;
    aLists = pSkin->pModel->pMatrixLists;
    nCount = pSkin->pModel->nMatrixLists;
    pSrc = aLists;
    pDst = aLists;
    for (; i < nCount; i++) {
        nNew = pBurn->aNewChannelNumbers[pSrc->nChannel];
        if (nNew != -1) {
            if (pSrc != pDst) {
                memcpy(pDst, pSrc, sizeof(SkinMatrixList));
            }
            pDst->nChannel = nNew;
            pDst++;
            nKept++;
        }
        pSrc++;
    }
    pSkin->pModel->nMatrixLists = nKept;
}

// Gives each of a channel's vertices its matrix's new number.
static void SkinBurn_RenumberChannelMatrices(Skin* pSkin, SkinChannel* pChannel) {
    SkinVert* pVert = pChannel->pData;
    s32 i;

    for (i = 0; i < pChannel->nItems; i++) {
        pVert->nMatrix = gpBurnNewMatrixNumbers[pVert->nMatrix];
        pVert++;
    }
}

// Gives the vertices of every geom an option shows their matrices' new numbers.
static void SkinBurn_RenumberOptionMatrices(Skin* pSkin, s32 nOption) {
    SkinIterArgs args;
    SkinOptionIter iterBuf;
    SkinIter* pIter;
    SkinChannel* pChannel;

    args.pDesc = pSkin->pModel->pDesc;
    args.nEntry = nOption;
    pIter = SkinOptionChannelIter_Init(&iterBuf, &args);
    while (SkinIter_IsValid(pIter)) {
        pChannel = SkinIter_GetChannel(pIter);
        if ((pChannel->uFlags & SKINCHANNEL_VERTICES) && (pChannel->uFlags & SKINCHANNEL_POSITIONS)) {
            SkinBurn_RenumberChannelMatrices(pSkin, pChannel);
        }
        SkinIter_Next(pIter);
    }
    SkinOptionChannelIter_Shutdown(pIter);
}

// Drops the model's matrices that no option's vertices use; the first ones, as many as it has bones,
// always stay. The kept ones move to the front and every option's vertices get their new numbers. Each
// matrix list, and its channel, then covers the matrices in order, no more of them than are kept.
static void SkinBurn_DropUnusedMatrices(Skin* pSkin) {
    SkinModel* pModel;
    u32* aUsedBits;
    s32* aKept;
    s32* aNewNumbers;
    s32 nKept;
    s32 nMatrices;
    s32 nLists;
    s32 i;
    s32* pKept;
    s32* pNewNumber;
    u32* aSkinBits;
    s32 n;
    s32 j;
    s32 k;
    SkinMatrixList* pList;

    pModel = pSkin->pModel;
    nMatrices = pModel->nMatrices;
    nLists = pModel->nMatrixLists;
    if (nMatrices == 0) {
        return;
    }
    aUsedBits = Circular_MemAllocFunc((nMatrices + 31) / 32 * sizeof(u32), MEMTYPE_HIGH, 16,
                                      "SkinBurn.c", 205);
    BitArray_ClearArray(aUsedBits, nMatrices);
    aKept = Circular_MemAllocFunc(nMatrices * sizeof(s32), MEMTYPE_HIGH, 16, "SkinBurn.c", 209);
    aNewNumbers = Circular_MemAllocFunc(nMatrices * sizeof(s32), MEMTYPE_HIGH, 16, "SkinBurn.c", 210);
    memset(aKept, -1, nMatrices * sizeof(s32));
    memset(aNewNumbers, -1, nMatrices * sizeof(s32));

    n = pModel->nBones;
    if (n > pModel->nMatrices) {
        n = pModel->nMatrices;
    }
    for (i = 0; i < n; i++) {
        BitArray_SetBit(aUsedBits, i);
    }

    // SkinPart_MarkAllOptions marks the skin's own bits, so these stand in for them.
    aSkinBits = pSkin->aMatrixBits;
    pSkin->aMatrixBits = aUsedBits;
    SkinPart_MarkAllOptions(pSkin);
    pSkin->aMatrixBits = aSkinBits;

    pKept = aKept;
    pNewNumber = aNewNumbers;
    nKept = 0;
    gpBurnNewMatrixNumbers = aNewNumbers;
    for (j = 0; j < nMatrices; j++) {
        if (BitArray_TestBit(aUsedBits, j)) {
            *pKept++ = j;
            *pNewNumber = nKept++;
        }
        pNewNumber++;
    }

    for (j = 0; j < nKept; j++) {
        if (j != aKept[j]) {
            memcpy(&pModel->pMatrixBlends[j], &pModel->pMatrixBlends[aKept[j]], sizeof(SkinMatrixBlend));
        }
    }

    for (i = 0; i < pModel->pDesc->nOptions; i++) {
        SkinBurn_RenumberOptionMatrices(pSkin, i);
    }

    // Takes the matrix lists' channels to be the description's first ones, in the same order.
    for (k = 0; k < nLists; k++) {
        pList = &pModel->pMatrixLists[k];
        if (nKept < pList->nMatrices) {
            pList->nMatrices = nKept;
        }
        n = pList->nMatrices;
        for (j = 0; j < n; j++) {
            pList->pMatrixIndexes[j] = j;
        }
        pSkin->pModel->pDesc->pChannels[k].nItems = n;
        pSkin->pModel->pDesc->pChannels[k].nSize = n * sizeof(f32[4][4]);
    }

    pModel->nMatrices = nKept;
    Circular_MemFreeFunc(aUsedBits);
    Circular_MemFreeFunc(aKept);
    Circular_MemFreeFunc(aNewNumbers);
}

// The bytes nCount items of nSize bytes take, rounded up to nAlign (a power of two); 0 when there is
// no array (pData is NULL).
static s32 SkinBurn_GetAlignedSize(const void* pData, s32 nCount, s32 nSize, s32 nAlign) {
    s32 nBytes = 0;

    if (pData != NULL) {
        nBytes = (nCount * nSize + (nAlign - 1)) & ~(nAlign - 1);
    }
    return nBytes;
}

// Copies nSize bytes of pSrc to pBase + *pOffset and moves *pOffset past them, rounded up to
// nAlign. Gives where the copy went; NULL, with nothing done, when pSrc is NULL.
static void* SkinBurn_CopyAligned(u8* pBase, s32* pOffset, const void* pSrc, s32 nSize, s32 nAlign) {
    void* pDst = NULL;

    if (pSrc != NULL) {
        pDst = pBase + *pOffset;
        memcpy(pDst, pSrc, nSize);
        *pOffset += nSize;
        *pOffset = (*pOffset + (nAlign - 1)) & ~(nAlign - 1);
    }
    return pDst;
}

// Sets aside nSize bytes at pBase + *pOffset, moving *pOffset past them, rounded up to nAlign. Gives
// where they start; NULL, with nothing done, when nSize is 0.
static void* SkinBurn_TakeAligned(u8* pBase, s32* pOffset, s32 nSize, s32 nAlign) {
    void* pTaken = NULL;

    if (nSize != 0) {
        pTaken = pBase + *pOffset;
        *pOffset += nSize;
        *pOffset = (*pOffset + (nAlign - 1)) & ~(nAlign - 1);
    }
    return pTaken;
}

// Packs the skin's model and its arrays into one new block and frees the old model. The matrix lists'
// numbers go in one after the other at the end.
static void SkinBurn_PackModel(Skin* pSkin) {
    SkinModel* pOld;
    s32 nOffset;
    s32 nSize;
    s32 nIndexes;
    s32 i;
    u8* pBase;
    SkinModel* pNew;
    s32* aIndexes;
    SkinMatrixList* pList;
    s32 j;
    s32 n;
    s32 nLists;
    s32 nFirst;

    pOld = pSkin->pModel;
    // &pOld only stands for data that is always there.
    nSize = SkinBurn_GetAlignedSize(&pOld, 1, sizeof(SkinModel), 16);
    nSize += SkinBurn_GetAlignedSize(pOld->pPoses, pOld->nBones, sizeof(BonePose), 16);
    nSize += SkinBurn_GetAlignedSize(pOld->pUnreadRecord, 1, sizeof(SkinBlock), 16);
    nSize += SkinBurn_GetAlignedSize(pOld->pUnreadRecords, pOld->nUnreadRecords, sizeof(SkinBlock), 16);
    nSize += SkinBurn_GetAlignedSize(pOld->pMatrixBlends, pOld->nMatrices, sizeof(SkinMatrixBlend), 16);
    nSize += SkinBurn_GetAlignedSize(pOld->pMatrixLists, pOld->nMatrixLists, sizeof(SkinMatrixList), 16);
    nIndexes = 0;
    nLists = pOld->nMatrixLists;
    for (i = 0; i < nLists; i++) {
        nIndexes += pOld->pMatrixLists[i].nMatrices;
    }
    nSize += SkinBurn_GetAlignedSize(&pOld, nIndexes, sizeof(s32), 16);

    pBase = Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 16, "SkinBurn.c", 434);
    nOffset = 0;
    pNew = SkinBurn_CopyAligned(pBase, &nOffset, pOld, sizeof(SkinModel), 16);
    pNew->nSize = nSize;
    pNew->pPoses = SkinBurn_CopyAligned(pBase, &nOffset, pOld->pPoses, pOld->nBones * sizeof(BonePose), 16);
    pNew->pUnreadRecord = SkinBurn_CopyAligned(pBase, &nOffset, pOld->pUnreadRecord, sizeof(SkinBlock), 16);
    pNew->pUnreadRecords = SkinBurn_CopyAligned(pBase, &nOffset, pOld->pUnreadRecords,
                                                pOld->nUnreadRecords * sizeof(SkinBlock), 16);
    pNew->pMatrixBlends = SkinBurn_CopyAligned(pBase, &nOffset, pOld->pMatrixBlends,
                                               pOld->nMatrices * sizeof(SkinMatrixBlend), 16);
    pNew->pMatrixLists = SkinBurn_CopyAligned(pBase, &nOffset, pOld->pMatrixLists,
                                              pOld->nMatrixLists * sizeof(SkinMatrixList), 16);
    aIndexes = SkinBurn_TakeAligned(pBase, &nOffset, nIndexes * sizeof(s32), 16);

    nFirst = 0;
    nLists = pNew->nMatrixLists;
    for (i = 0; i < nLists; i++) {
        pList = &pNew->pMatrixLists[i];
        n = pList->nMatrices;
        for (j = 0; j < n; j++) {
            aIndexes[j + nFirst] = pList->pMatrixIndexes[j];
        }
        pList->pMatrixIndexes = &aIndexes[nFirst];
        nFirst += pList->nMatrices;
    }
    pSkin->pModel = pNew;
    Circular_MemFreeFunc(pOld);
}

// Shrinks the skin's model to what its burnt description uses.
static void SkinBurn_BurnModel(Skin* pSkin, HwsBurn* pBurn) {
    SkinBurn_RenumberMatrixLists(pSkin, pBurn);
    SkinBurn_DropUnusedMatrices(pSkin);
    SkinBurn_PackModel(pSkin);
}

// Gives a material entry the texture, and the texture scale and offset, of the sets chosen for the skin,
// and makes that final: the burnt entry no longer looks them up. The burn calls it on each entry.
static void SkinBurn_BakeMaterialEntryCallback(Skin* pSkin, SkinMaterialEntry* pEntry) {
    SkinPart_ApplySetsToMaterialEntry(pSkin, pEntry, NULL, NULL, SKINCHOICE_DRAWN);
    pEntry->uFlags &= ~SKINMATERIALENTRY_UV_FROM_SETS;
    pEntry->nUVTransforms = 0;
}

// Burns the skin down to its current look. Each part keeps only its chosen option, and only its chosen
// variant unless aAllVariantParts lists the part. The morph targets aKeptMorphs lists stay, set to
// weight 0; the others are blended into the skin's vertices at their current weights and dropped. Both
// lists end with -1.
void SkinBurn_BurnSkin(Skin* pSkin, s32* aAllVariantParts, s32* aKeptMorphs) {
    HwsBurn* pBurn;
    s32 nCount;
    s32 i;
    s32 j;
    SkinDesc* pOldDesc;
    SkinDesc* pNewDesc;
    HwsMemBlock* pBlock;
    HwsOverrideTable* pTable;

    if (pSkin->pModel == NULL || pSkin->pModel->pDesc == NULL) return;

    pBurn = HwsBurn_Create(pSkin->pModel->pDesc);
    HwsBurn_SetMaterialCallback(pBurn, SkinBurn_BakeMaterialEntryCallback, pSkin);
    nCount = SkinPart_GetNumParts(pSkin);
    for (i = 0; i < nCount; i++) {
        for (j = 0; aAllVariantParts[j] >= 0; j++) {
            if (i == aAllVariantParts[j]) break;
        }
        if (aAllVariantParts[j] < 0) {
            HwsBurn_SetPartVariant(pBurn, i, SkinPart_GetPartVariant(pSkin, i, SKINCHOICE_DRAWN));
        }
        HwsBurn_SetPartOption(pBurn, i, SkinPart_GetPartOption(pSkin, i, SKINCHOICE_DRAWN));
    }

    nCount = SkinMorph_GetNumTargets(pSkin->pModel->pDesc);
    for (i = 0; i < nCount; i++) {
        for (j = 0; aKeptMorphs[j] >= 0; j++) {
            if (i == aKeptMorphs[j]) break;
        }
        if (aKeptMorphs[j] < 0) {
            HwsBurn_DropMorphTarget(pBurn, i);
        } else {
            SkinMorph_SetTargetWeight(pSkin, i, 0.0f);
        }
    }

    SkinMorph_CreateBlended(pSkin, &pBlock, &pTable);
    HwsBurn_SetOverrideTable(pBurn, pTable);
    pNewDesc = HwsBurn_Burn(pBurn);
    pOldDesc = pSkin->pModel->pDesc;
    pSkin->pModel->pDesc = pNewDesc;
    Circular_MemFreeFunc(pOldDesc);
    SkinBurn_BurnModel(pSkin, pBurn);
    HwsBurn_Destroy(pBurn);
    SkinMorph_FreeBlended(pSkin, pBlock, pTable);
    if (pSkin->apOverride[0] != NULL) {
        pSkin->apOverride[0]->pDesc = pNewDesc;
    }
}
