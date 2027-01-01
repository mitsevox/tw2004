// SkinBurn.c: "burns" the golfer's body skin once a look is chosen (SkinPart_BurnBodySkin,
// SkinBurn_BurnSkin). hwsBurn.c builds a description holding only the chosen variants and options,
// with the dropped morph targets blended in at their weights (SkinMorph_CreateBlended); this file
// then drops what the skin's model no longer uses, renumbers what is left and packs it into one
// allocation. The first function, the start-up check for the disc's signature file, has nothing to
// do with skins.
#include "game_types.h"
#include "platform.h"
#include "engine.h"
#include "charstate.h"

s32* gBurnNewMtxBits;   // while SkinBurn_DropUnusedMatrices runs: per old Skin.aMatrixBits bit, its
                        // new number (-1 dropped); SkinBurn_RenumberChannelMatrices reads it

static s32   SkinBurn_GetAlignedSize(const void* p, s32 nCount, s32 nSize, s32 nAlign);
static void* SkinBurn_CopyAligned(u8* pBase, s32* pOffset, const void* pSrc, s32 nSize, s32 nAlign);
static void* SkinBurn_TakeAligned(u8* pBase, s32* pOffset, s32 nSize, s32 nAlign);

char gSignatureDir[8] = "";      // the folder the signature file is looked for in

// Checks at start-up (GoEntry.c) that the signature file Signat.sig is on the disc, in the folder
// gSignatureDir names; without it the game stops on purpose.
void SkinBurn_CheckSignatureFile(void) {
    char szPath[256];
    int hFile;

    sprintf(szPath, "%sSignat.sig", gSignatureDir);
    hFile = File_Open(szPath);
    if (hFile < 0) {
        // stops the game on purpose: a write to address 0
        *(volatile s32*)0 = 0;
    }
    File_Close(hFile);
}

// Renumbers each SkinModel.pMatrixLists entry's channel (nChannel) to its number in the burnt description
// (HwsBurn.aNewChannelNumbers) and packs the kept entries to the front, dropping those the burn dropped (-1).
// SkinModel.nMatrixLists becomes the count kept.
static void SkinBurn_RenumberMatrixLists(Skin* pSkin, HwsBurn* pBurn) {
    SkinMatrixList* pEntries;
    SkinMatrixList* pSrc;
    SkinMatrixList* pDst;
    s32 i;
    s32 nCount;
    s32 nKept;
    s32 nNew;

    nKept = 0;
    i = 0;
    pEntries = pSkin->pModel->pMatrixLists;
    nCount = pSkin->pModel->nMatrixLists;
    pSrc = pEntries;
    pDst = pEntries;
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

// Renumbers the matrix of each vertex of a channel (SkinVert.nMatrix) with gBurnNewMtxBits (pSkin
// is unused).
static void SkinBurn_RenumberChannelMatrices(Skin* pSkin, SkinChannel* pChannel) {
    SkinVert* pBit = pChannel->pData;
    s32 i;

    for (i = 0; i < pChannel->nItems; i++) {
        pBit->nMatrix = gBurnNewMtxBits[pBit->nMatrix];
        pBit++;
    }
}

// Renumbers the matrix bits (SkinBurn_RenumberChannelMatrices) of the channels of option n (SkinDesc.pOptions
// entry) that have SKINCHANNEL_VERTICES and SKINCHANNEL_POSITIONS.
static void SkinBurn_RenumberOptionBits(Skin* pSkin, s32 n) {
    SkinIterArgs args;
    u8 aBuf[0x48];      // the iterator's buffer
    SkinIter* pIter;
    SkinChannel* pChannel;

    args.pDesc = pSkin->pModel->pDesc;
    args.nEntry = n;
    pIter = SkinOptionChannelIter_Init(aBuf, &args);
    while (SkinIter_IsValid(pIter)) {
        pChannel = SkinIter_GetChannel(pIter);
        if ((pChannel->uFlags & SKINCHANNEL_VERTICES) && (pChannel->uFlags & SKINCHANNEL_POSITIONS)) {
            SkinBurn_RenumberChannelMatrices(pSkin, pChannel);
        }
        SkinIter_Next(pIter);
    }
    SkinOptionChannelIter_Shutdown(pIter);
}

// Drops the blended matrices no option uses (SkinModel.pMatrixBlends, one per bit of Skin.aMatrixBits).
// It keeps the first SkinModel.nBones and those SkinPart_MarkAllOptions marks (marked into a
// scratch bit array put in place of Skin.aMatrixBits), packs them to the front,
// numbered 0, 1, 2..., and renumbers the bits of every option's channels to match (gBurnNewMtxBits:
// each old bit's new number, -1 dropped). Then each SkinModel.pMatrixLists entry's list is cut
// to the kept count at most and numbered 0, 1, 2..., and the SkinDesc.pChannels channel of the same
// index gets that count and a size of 64 bytes each. SkinModel.nMatrices becomes the count
// kept.
static void SkinBurn_DropUnusedMatrices(Skin* pSkin) {
    SkinModel* pModel;
    u32* aBits;
    s32* aOld;
    s32* aNew;
    s32 nKept;
    s32 nBits;
    s32 nEntries;
    s32 i;
    s32* pOld;
    s32* pNew;
    u32* pSaved;
    s32 n;
    s32 j;
    s32 k;
    SkinMatrixList* pEntry;

    pModel = pSkin->pModel;
    nBits = pModel->nMatrices;
    nEntries = pModel->nMatrixLists;
    if (nBits == 0) {
        return;
    }
    aBits = Circular_MemAllocFunc((nBits + 31) / 32 * sizeof(u32), MEMTYPE_HIGH, 16, "SkinBurn.c", 205);
    BitArray_ClearArray(aBits, nBits);
    aOld = Circular_MemAllocFunc(nBits * sizeof(s32), MEMTYPE_HIGH, 16, "SkinBurn.c", 209);
    aNew = Circular_MemAllocFunc(nBits * sizeof(s32), MEMTYPE_HIGH, 16, "SkinBurn.c", 210);
    memset(aOld, -1, nBits * sizeof(s32));
    memset(aNew, -1, nBits * sizeof(s32));

    // The first nBones bits always stay.
    n = pModel->nBones;
    if (n > pModel->nMatrices) {
        n = pModel->nMatrices;
    }
    for (i = 0; i < n; i++) {
        BitArray_SetBit(aBits, i);
    }

    // Mark the bits the options use, in aBits instead of the skin's own array.
    pSaved = pSkin->aMatrixBits;
    pSkin->aMatrixBits = aBits;
    SkinPart_MarkAllOptions(pSkin);
    pSkin->aMatrixBits = pSaved;

    pOld = aOld;
    pNew = aNew;
    nKept = 0;
    gBurnNewMtxBits = aNew;
    for (j = 0; j < nBits; j++) {
        if (BitArray_TestBit(aBits, j)) {
            *pOld++ = j;
            *pNew = nKept++;
        }
        pNew++;
    }

    for (j = 0; j < nKept; j++) {
        if (j != aOld[j]) {
            memcpy(&pModel->pMatrixBlends[j], &pModel->pMatrixBlends[aOld[j]], sizeof(SkinMatrixBlend));
        }
    }

    for (i = 0; i < pModel->pDesc->nOptions; i++) {
        SkinBurn_RenumberOptionBits(pSkin, i);
    }

    // n is reused for each entry's count, and this loop has its own counter.
    for (k = 0; k < nEntries; k++) {
        pEntry = &pModel->pMatrixLists[k];
        if (nKept < pEntry->nMatrices) {
            pEntry->nMatrices = nKept;
        }
        n = pEntry->nMatrices;
        for (j = 0; j < n; j++) {
            pEntry->pMatrixIndexes[j] = j;
        }
        pSkin->pModel->pDesc->pChannels[k].nItems = n;
        pSkin->pModel->pDesc->pChannels[k].nSize = n << 6;
    }

    pModel->nMatrices = nKept;
    Circular_MemFreeFunc(aBits);
    Circular_MemFreeFunc(aOld);
    Circular_MemFreeFunc(aNew);
}

// The bytes nCount items of nSize take, rounded up to nAlign (a power of two); 0 when there is no
// array (p is NULL).
static s32 SkinBurn_GetAlignedSize(const void* p, s32 nCount, s32 nSize, s32 nAlign) {
    s32 n = 0;

    if (p != NULL) {
        n = (nCount * nSize + (nAlign - 1)) & ~(nAlign - 1);
    }
    return n;
}

// Copies nSize bytes of pSrc to pBase + *pOffset and moves *pOffset past them, rounded up to
// nAlign. Gives where the copy went (NULL, and nothing done, when pSrc is NULL).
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

// Takes nSize bytes at pBase + *pOffset without copying anything, moving *pOffset past them rounded
// up to nAlign; gives where they start (NULL, and nothing done, when nSize is 0).
static void* SkinBurn_TakeAligned(u8* pBase, s32* pOffset, s32 nSize, s32 nAlign) {
    void* p = NULL;

    if (nSize != 0) {
        p = pBase + *pOffset;
        *pOffset += nSize;
        *pOffset = (*pOffset + (nAlign - 1)) & ~(nAlign - 1);
    }
    return p;
}

// Packs the skin's model and its arrays (the poses, the blocks, the blended matrices, the matrix
// lists, each 16-byte aligned) into one allocation, which becomes Skin.pModel (its nSize: the
// allocation's size), and frees the old model. The matrix lists' numbers go into one shared
// block at the end.
static void SkinBurn_PackModel(Skin* pSkin) {
    SkinModel* pOld;
    s32 nOffset;
    s32 nSize;
    s32 nIndexes;
    s32 i;
    u8* pBase;
    SkinModel* pNew;
    s32* aIndexes;
    SkinMatrixList* pEntry;
    s32 j;
    s32 n;
    s32 nEntries;
    s32 nFirst;

    pOld = pSkin->pModel;
    // &pOld is never NULL, so the model always counts
    nSize = SkinBurn_GetAlignedSize(&pOld, 1, sizeof(SkinModel), 16);
    nSize += SkinBurn_GetAlignedSize(pOld->pPoses, pOld->nBones, 0x20, 16);
    nSize += SkinBurn_GetAlignedSize(pOld->pUnreadRecord, 1, 0x50, 16);
    nSize += SkinBurn_GetAlignedSize(pOld->pUnreadRecords, pOld->nUnreadRecords, 0x50, 16);
    nSize += SkinBurn_GetAlignedSize(pOld->pMatrixBlends, pOld->nMatrices, sizeof(SkinMatrixBlend), 16);
    nSize += SkinBurn_GetAlignedSize(pOld->pMatrixLists, pOld->nMatrixLists, sizeof(SkinMatrixList), 16);
    nIndexes = 0;
    nEntries = pOld->nMatrixLists;
    for (i = 0; i < nEntries; i++) {
        nIndexes += pOld->pMatrixLists[i].nMatrices;
    }
    nSize += SkinBurn_GetAlignedSize(&pOld, nIndexes, sizeof(s32), 16);

    pBase = Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 16, "SkinBurn.c", 434);
    nOffset = 0;
    pNew = SkinBurn_CopyAligned(pBase, &nOffset, pOld, sizeof(SkinModel), 16);
    pNew->nSize = nSize;
    pNew->pPoses = SkinBurn_CopyAligned(pBase, &nOffset, pOld->pPoses, pOld->nBones * 0x20, 16);
    pNew->pUnreadRecord = SkinBurn_CopyAligned(pBase, &nOffset, pOld->pUnreadRecord, 0x50, 16);
    pNew->pUnreadRecords = SkinBurn_CopyAligned(pBase, &nOffset, pOld->pUnreadRecords,
                                                pOld->nUnreadRecords * 0x50, 16);
    pNew->pMatrixBlends = SkinBurn_CopyAligned(pBase, &nOffset, pOld->pMatrixBlends,
                                               pOld->nMatrices * sizeof(SkinMatrixBlend), 16);
    pNew->pMatrixLists = SkinBurn_CopyAligned(pBase, &nOffset, pOld->pMatrixLists,
                                              pOld->nMatrixLists * sizeof(SkinMatrixList), 16);
    aIndexes = SkinBurn_TakeAligned(pBase, &nOffset, nIndexes * sizeof(s32), 16);

    nFirst = 0;
    nEntries = pNew->nMatrixLists;
    for (i = 0; i < nEntries; i++) {
        pEntry = &pNew->pMatrixLists[i];
        n = pEntry->nMatrices;
        for (j = 0; j < n; j++) {
            aIndexes[j + nFirst] = pEntry->pMatrixIndexes[j];
        }
        pEntry->pMatrixIndexes = &aIndexes[nFirst];
        nFirst += pEntry->nMatrices;
    }
    pSkin->pModel = pNew;
    Circular_MemFreeFunc(pOld);
}

// Brings the skin's model in line with pBurn's burnt description: renumbers and packs its matrix
// lists, drops the matrices no option uses, and packs it into one allocation.
static void SkinBurn_BurnModel(Skin* pSkin, HwsBurn* pBurn) {
    SkinBurn_RenumberMatrixLists(pSkin, pBurn);
    SkinBurn_DropUnusedMatrices(pSkin);
    SkinBurn_PackModel(pSkin);
}

// The callback SkinBurn_BurnSkin hands the burn (hwsBurn.c calls it on each material entry): patches
// the entry for copy 0's chosen sets (SkinPart_ApplySetsToMaterialEntry), then clears
// SKINMATERIALENTRY_UV_FROM_SETS and nUVTransforms, so the burnt entry keeps the texture scale and
// offset it got and no longer looks one up in SkinDesc.pUVTransforms.
static void SkinBurn_BakeMaterialEntry(Skin* pSkin, SkinMaterialEntry* pEntry) {
    SkinPart_ApplySetsToMaterialEntry(pSkin, pEntry, NULL, NULL, 0);
    pEntry->uFlags &= ~SKINMATERIALENTRY_UV_FROM_SETS;
    pEntry->nUVTransforms = 0;
}

// Burns the skin down to its current look (SkinPart_BurnBodySkin). Each part keeps only its current
// option (copy 0), and only its current variant unless aParts lists it (then every variant stays).
// The morph targets aList lists stay, set to weight 0; every other one is blended into the channels
// at its current weight (SkinMorph_CreateBlended) and dropped (HwsBurn.aDroppedMorphs). The burnt
// description replaces the model's (the old one is freed) and the skin's first override table
// points at it; then the model is burnt to match (SkinBurn_BurnModel). aParts and aList end with
// -1.
void SkinBurn_BurnSkin(Skin* pSkin, s32* aParts, s32* aList) {
    HwsBurn* pBurn;
    s32 nCount;
    s32 i;
    s32 j;
    SkinDesc* pOld;
    SkinDesc* pDesc;
    HwsMemBlock* pBlock;
    HwsOverrideTable* pTable;

    if (pSkin->pModel == NULL || pSkin->pModel->pDesc == NULL) return;

    pBurn = HwsBurn_Create(pSkin->pModel->pDesc);
    HwsBurn_SetMaterialCallback(pBurn, SkinBurn_BakeMaterialEntry, pSkin);
    nCount = SkinPart_GetNumParts(pSkin);
    for (i = 0; i < nCount; i++) {
        for (j = 0; aParts[j] >= 0; j++) {
            if (i == aParts[j]) break;
        }
        if (aParts[j] < 0) {
            HwsBurn_SetPartVariant(pBurn, i, SkinPart_GetPartVariant(pSkin, i, 0));
        }
        HwsBurn_SetPartOption(pBurn, i, SkinPart_GetPartOption(pSkin, i, 0));
    }

    nCount = SkinMorph_GetNumTargets(pSkin->pModel->pDesc);
    for (i = 0; i < nCount; i++) {
        for (j = 0; aList[j] >= 0; j++) {
            if (i == aList[j]) break;
        }
        if (aList[j] < 0) {
            HwsBurn_DropMorphTarget(pBurn, i);
        } else {
            SkinMorph_SetTargetWeight(pSkin, i, 0.0f);
        }
    }

    SkinMorph_CreateBlended(pSkin, &pBlock, &pTable);
    HwsBurn_SetOverrideTable(pBurn, pTable);
    pDesc = HwsBurn_Burn(pBurn);
    pOld = pSkin->pModel->pDesc;
    pSkin->pModel->pDesc = pDesc;
    Circular_MemFreeFunc(pOld);
    SkinBurn_BurnModel(pSkin, pBurn);
    HwsBurn_Destroy(pBurn);
    SkinMorph_FreeBlended(pSkin, pBlock, pTable);
    if (pSkin->apOverride[0] != NULL) {
        pSkin->apOverride[0]->pDesc = pDesc;
    }
}
