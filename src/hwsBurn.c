// hwsBurn.c: "burns" a skin's description: makes a new one, in a single block, with only what the chosen
// look needs. The caller says which variants, options and morph targets stay (SkinBurn.c does, for a
// golfer's body); the burn marks what those use, then copies it with every entry renumbered.

#include "engine.h"
#include "charstate.h"

static void HwsBurn_MarkGeom(HwsBurn* pBurn, int nGeom);
static SkinDesc* HwsBurn_BuildDesc(HwsBurn* pBurn);

// Starts a burn of pDesc, set to keep every variant and option of each part (-1) and every morph target;
// the functions below narrow that down. HwsBurn_Burn then makes the burnt description.
HwsBurn* HwsBurn_Create(SkinDesc* pDesc) {
    HwsBurn* pBurn = Circular_MemAllocFunc(sizeof(HwsBurn), MEMTYPE_HIGH, 16, "hwsBurn.c", 46);
    int i;
    int nBytes;

    memset(pBurn, 0, sizeof(HwsBurn));
    pBurn->pDesc = pDesc;
    pBurn->nParts = pDesc->nParts;
    pBurn->nMorphs = SkinMorph_GetNumTargets(pDesc);
    pBurn->nChannels = pDesc->nChannels;
    pBurn->nGeoms = pDesc->nGeoms;
    pBurn->nChannelIndexes = pDesc->nChannelIndexes;
    pBurn->nMaterials = pDesc->nMaterials;
    pBurn->nSetOptions = pDesc->nSetOptions;
    if (pBurn->nParts != 0) {
        pBurn->aVariants = Circular_MemAllocFunc(pBurn->nParts * sizeof(s32), MEMTYPE_HIGH, 16, "hwsBurn.c",
                                                 61);
        memset(pBurn->aVariants, 0, pBurn->nParts * sizeof(s32));
        pBurn->aOptions = Circular_MemAllocFunc(pBurn->nParts * sizeof(s32), MEMTYPE_HIGH, 16, "hwsBurn.c",
                                                64);
        for (i = 0; i < pBurn->nParts; i++) {
            pBurn->aOptions[i] = -1;
            pBurn->aVariants[i] = -1;
        }
    }
    if (pBurn->nMorphs != 0) {
        pBurn->aDroppedMorphs = Circular_MemAllocFunc(pBurn->nMorphs * sizeof(s32), MEMTYPE_HIGH, 16,
                                                      "hwsBurn.c", 76);
        memset(pBurn->aDroppedMorphs, 0, pBurn->nMorphs * sizeof(s32));
    }
    if (pBurn->nChannels != 0) {
        pBurn->aKeptChannelBits = Circular_MemAllocFunc((pBurn->nChannels + 31) / 32 * sizeof(u32),
                                                        MEMTYPE_HIGH, 16, "hwsBurn.c", 83);
        BitArray_ClearArray(pBurn->aKeptChannelBits, pBurn->nChannels);
        pBurn->aKeptChannels = Circular_MemAllocFunc(pBurn->nChannels * sizeof(s32), MEMTYPE_HIGH, 16,
                                                     "hwsBurn.c", 87);
        pBurn->aNewChannelNumbers = Circular_MemAllocFunc(pBurn->nChannels * sizeof(s32), MEMTYPE_HIGH, 16,
                                                          "hwsBurn.c", 88);
    }
    if (pBurn->nGeoms != 0) {
        nBytes = (pBurn->nGeoms + 31) / 32 * sizeof(u32);
        pBurn->aUsedGeomBits = Circular_MemAllocFunc(nBytes, MEMTYPE_HIGH, 16, "hwsBurn.c", 94);
        pBurn->aKeptGeomBits = Circular_MemAllocFunc(nBytes, MEMTYPE_HIGH, 16, "hwsBurn.c", 95);
        BitArray_ClearArray(pBurn->aUsedGeomBits, pBurn->nGeoms);
        BitArray_ClearArray(pBurn->aKeptGeomBits, pBurn->nGeoms);
        pBurn->aKeptGeoms = Circular_MemAllocFunc(pBurn->nGeoms * sizeof(s32), MEMTYPE_HIGH, 16, "hwsBurn.c",
                                                  100);
        pBurn->aNewGeomNumbers = Circular_MemAllocFunc(pBurn->nGeoms * sizeof(s32), MEMTYPE_HIGH, 16,
                                                       "hwsBurn.c", 101);
    }
    if (pBurn->nChannelIndexes != 0) {
        pBurn->aKeptChannelIndexBits = Circular_MemAllocFunc((pBurn->nChannelIndexes + 31) / 32 * sizeof(u32),
                                                             MEMTYPE_HIGH, 16, "hwsBurn.c", 107);
        BitArray_ClearArray(pBurn->aKeptChannelIndexBits, pBurn->nChannelIndexes);
        pBurn->aKeptChannelIndexes = Circular_MemAllocFunc(pBurn->nChannelIndexes * sizeof(s32),
                                                           MEMTYPE_HIGH, 16, "hwsBurn.c", 111);
        pBurn->aNewChannelIndexNumbers = Circular_MemAllocFunc(pBurn->nChannelIndexes * sizeof(s32),
                                                               MEMTYPE_HIGH, 16, "hwsBurn.c", 112);
    }
    if (pBurn->nMaterials != 0) {
        pBurn->aMaterialEntries = Circular_MemAllocFunc(pBurn->nMaterials * sizeof(SkinMaterialEntry),
                                                        MEMTYPE_HIGH, 16, "hwsBurn.c", 120);
    }
    if (pBurn->nSetOptions != 0) {
        pBurn->aKeptSetOptionBits = Circular_MemAllocFunc((pBurn->nSetOptions + 31) / 32 * sizeof(u32),
                                                          MEMTYPE_HIGH, 16, "hwsBurn.c", 127);
        BitArray_ClearArray(pBurn->aKeptSetOptionBits, pBurn->nSetOptions);
        pBurn->aKeptSetOptions = Circular_MemAllocFunc(pBurn->nSetOptions * sizeof(s32), MEMTYPE_HIGH, 16,
                                                       "hwsBurn.c", 131);
        pBurn->aNewSetOptionNumbers = Circular_MemAllocFunc(pBurn->nSetOptions * sizeof(s32), MEMTYPE_HIGH,
                                                            16, "hwsBurn.c", 132);
    }
    return pBurn;
}

void HwsBurn_Destroy(HwsBurn* pBurn) {
    if (pBurn->aVariants != NULL) {
        Circular_MemFreeFunc(pBurn->aVariants);
    }
    if (pBurn->aOptions != NULL) {
        Circular_MemFreeFunc(pBurn->aOptions);
    }
    if (pBurn->aDroppedMorphs != NULL) {
        Circular_MemFreeFunc(pBurn->aDroppedMorphs);
    }
    if (pBurn->aKeptChannelBits != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptChannelBits);
    }
    if (pBurn->aKeptChannels != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptChannels);
    }
    if (pBurn->aNewChannelNumbers != NULL) {
        Circular_MemFreeFunc(pBurn->aNewChannelNumbers);
    }
    if (pBurn->aUsedGeomBits != NULL) {
        Circular_MemFreeFunc(pBurn->aUsedGeomBits);
    }
    if (pBurn->aKeptGeomBits != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptGeomBits);
    }
    if (pBurn->aKeptGeoms != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptGeoms);
    }
    if (pBurn->aNewGeomNumbers != NULL) {
        Circular_MemFreeFunc(pBurn->aNewGeomNumbers);
    }
    if (pBurn->aKeptChannelIndexBits != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptChannelIndexBits);
    }
    if (pBurn->aKeptChannelIndexes != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptChannelIndexes);
    }
    if (pBurn->aNewChannelIndexNumbers != NULL) {
        Circular_MemFreeFunc(pBurn->aNewChannelIndexNumbers);
    }
    if (pBurn->aMaterialEntries != NULL) {
        Circular_MemFreeFunc(pBurn->aMaterialEntries);
    }
    if (pBurn->aKeptSetOptionBits != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptSetOptionBits);
    }
    if (pBurn->aKeptSetOptions != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptSetOptions);
    }
    if (pBurn->aNewSetOptionNumbers != NULL) {
        Circular_MemFreeFunc(pBurn->aNewSetOptionNumbers);
    }
    Circular_MemFreeFunc(pBurn);
}

// Sets a callback that can change the burn's copy of each material entry before it goes into the burnt
// description; it is handed pSkin too.
void HwsBurn_SetMaterialCallback(HwsBurn* pBurn, void (*pfnCallback)(Skin* pSkin, SkinMaterialEntry* pEntry),
                                 Skin* pSkin) {
    pBurn->pfnMaterialCallback = pfnCallback;
    pBurn->pSkin = pSkin;
}

// Keeps only variant nVariant of the part; -1 keeps them all.
void HwsBurn_SetPartVariant(HwsBurn* pBurn, int nPart, s32 nVariant) {
    pBurn->aVariants[nPart] = nVariant;
}

// Keeps only option nOption of the part's variants; -1 keeps them all.
void HwsBurn_SetPartOption(HwsBurn* pBurn, int nPart, s32 nOption) {
    pBurn->aOptions[nPart] = nOption;
}

// Sets the channel data to copy in place of the description's own; NULL for none.
void HwsBurn_SetOverrideTable(HwsBurn* pBurn, HwsOverrideTable* pTable) {
    pBurn->pOverride = pTable;
}

void HwsBurn_DropMorphTarget(HwsBurn* pBurn, int nMorph) {
    pBurn->aDroppedMorphs[nMorph] = 1;
}

// Starts an iterator over the channels of geom nGeom of pDesc, built in the caller's pIter and pArgs.
static inline SkinIter* HwsBurn_StartChannelIter(SkinChannelIter* pIter, SkinIterArgs* pArgs,
                                                 SkinDesc* pDesc, int nGeom) {
    pArgs->pDesc = pDesc;
    pArgs->nEntry = nGeom;
    return SkinChannelIter_Init(pIter, pArgs);
}

// Marks a geom and what it uses: its channels and its entries in SkinDesc.pChannelIndexes. Of its morph
// targets, the ones that stay are marked the same way; a dropped one before the last of those keeps its
// place in the row, but not its channels.
static void HwsBurn_MarkGeom(HwsBurn* pBurn, int nGeom) {
    SkinIterArgs args;
    SkinChannelIter iterBuf;
    SkinIter* pIter;
    SkinGeom* pGeom;
    SkinPassList* pPasses;
    s32 nCount;
    int nListedMorphs;
    int i;
    int j;

    BitArray_SetBit(pBurn->aUsedGeomBits, nGeom);
    BitArray_SetBit(pBurn->aKeptGeomBits, nGeom);
    pIter = HwsBurn_StartChannelIter(&iterBuf, &args, pBurn->pDesc, nGeom);
    while (SkinIter_IsValid(pIter)) {
        BitArray_SetBit(pBurn->aKeptChannelBits, SkinIter_GetIndex(pIter));
        SkinIter_Next(pIter);
    }
    SkinChannelIter_Shutdown(pIter);

    pGeom = &pBurn->pDesc->pGeoms[nGeom];
    if (pGeom->uFlags & SKINGEOM_MORPHED) {
        nListedMorphs = 0;
        for (j = 0; j < pGeom->nMorphs; j++) {
            if (pBurn->aDroppedMorphs[pGeom->nFirstMorph + j] == 0) {
                HwsBurn_MarkGeom(pBurn, pGeom->nFirstMorphGeom + j);
                nListedMorphs = j + 1;
            }
        }
        for (j = 0; j < nListedMorphs; j++) {
            BitArray_SetBit(pBurn->aKeptGeomBits, pGeom->nFirstMorphGeom + j);
        }
    }

    nCount = 1;
    if (pGeom->nPassList >= 0) {
        pPasses = &pBurn->pDesc->pPassLists[pGeom->nPassList];
        nCount = 0;
        for (i = 0; pPasses->nPasses > i; i++) {
            nCount += pPasses->aPasses[i].nChannels;
        }
    }
    for (i = 0; i < nCount; i++) {
        BitArray_SetBit(pBurn->aKeptChannelIndexBits, pGeom->nFirstChannelIndex + i);
    }
}

// Marks the geoms an option shows, and what they use.
static void HwsBurn_MarkOption(HwsBurn* pBurn, int nOption) {
    SkinIterArgs args;
    SkinOptionIter iterBuf;
    SkinIter* pIter;
    int nGeom;

    args.pDesc = pBurn->pDesc;
    args.nEntry = nOption;
    for (pIter = SkinGeomIter_Init(&iterBuf, &args); SkinIter_IsValid(pIter); SkinIter_Next(pIter)) {
        nGeom = SkinIter_GetIndex(pIter);
        HwsBurn_MarkGeom(pBurn, nGeom);
    }
    SkinGeomIter_Shutdown(pIter);
}

// Marks what variant nVariant of the description, one of part nPart's, uses: the part's chosen option, or
// all its options when none is chosen; and the option it sets on each other part it is linked to, in that
// part's chosen variant, or in all of them when none is chosen.
static void HwsBurn_MarkVariant(HwsBurn* pBurn, int nPart, int nVariant) {
    int i;
    SkinLink* pLink;
    SkinVariant* pLinkedVariant;
    s32 nOption;
    s32 nFirst;
    int nLinkedPart;
    s32 nFirstLink;

    nOption = pBurn->aOptions[nPart];
    nFirst = pBurn->pDesc->pVariants[nVariant].nFirstOption;
    for (i = 0; i < pBurn->pDesc->pVariants[nVariant].nOptions; i++) {
        if (nOption == -1 || nOption == i) {
            HwsBurn_MarkOption(pBurn, nFirst + i);
        }
    }
    nFirstLink = pBurn->pDesc->pVariants[nVariant].nFirstLink;
    for (i = 0; i < pBurn->pDesc->pVariants[nVariant].nLinks; i++) {
        pLink = &pBurn->pDesc->pLinks[nFirstLink + i];
        nLinkedPart = SkinPart_FindDescPart(pBurn->pDesc, pLink->uPart);
        if (nLinkedPart != -1) {
            int j;
            s32 nFirstVariant;
            s32 nChosen;

            nOption = pLink->nOption;
            nChosen = pBurn->aVariants[nLinkedPart];
            nFirstVariant = pBurn->pDesc->pParts[nLinkedPart].nFirstVariant;
            for (j = 0; j < pBurn->pDesc->pParts[nLinkedPart].nVariants; j++) {
                if ((nChosen == -1 || nChosen == j) && nOption >= 0) {
                    pLinkedVariant = &pBurn->pDesc->pVariants[nFirstVariant + j];
                    if (nOption < pLinkedVariant->nOptions) {
                        HwsBurn_MarkOption(pBurn, pLinkedVariant->nFirstOption + nOption);
                    }
                }
            }
        }
    }
}

// The bytes nCount items of nSize bytes take, rounded up to nAlign (a power of two); 0 when there is
// no array (pData is NULL).
static s32 HwsBurn_GetAlignedSize(void* pData, s32 nCount, s32 nSize, s32 nAlign) {
    s32 nBytes = 0;

    if (pData != NULL) {
        nBytes = nCount * nSize;
        nBytes = nAlign + nBytes;
        nBytes = (nBytes - 1) & ~(nAlign - 1);
    }
    return nBytes;
}

// Copies nSize bytes of pSrc to pBase + *pOffset and moves *pOffset past them, rounded up to
// nAlign. Gives where the copy went; NULL, with nothing done, when pSrc is NULL.
static void* HwsBurn_CopyAligned(u8* pBase, s32* pOffset, void* pSrc, s32 nSize, s32 nAlign) {
    void* pDst = NULL;
    s32 nEnd;

    if (pSrc != NULL) {
        pDst = pBase + *pOffset;
        memcpy(pDst, pSrc, nSize);
        *pOffset += nSize;
        nEnd = nAlign + *pOffset;
        nEnd = (nEnd - 1) & ~(nAlign - 1);
        *pOffset = nEnd;
    }
    return pDst;
}

// Lists the geoms that stay and gives each its new number. Gives 0: the geoms themselves are counted by
// HwsBurn_BuildDesc, and they have no data of their own. nAlign is not used.
static s32 HwsBurn_ListGeoms(HwsBurn* pBurn, s32 nAlign) {
    int i;
    int nGeoms = pBurn->pDesc->nGeoms;
    int nKept = 0;

    for (i = 0; i < nGeoms; i++) {
        if (BitArray_TestBit(pBurn->aKeptGeomBits, i)) {
            pBurn->aKeptGeoms[nKept] = i;
            pBurn->aNewGeomNumbers[i] = nKept;
            nKept++;
        }
    }
    pBurn->nKeptGeoms = nKept;
    return 0;
}

// Copies the geoms that stay, with the new numbers of their channel indexes and morph targets. One kept
// only for its place has nothing to draw. Gives NULL when none stay.
static SkinGeom* HwsBurn_CopyGeoms(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    int nKept;
    SkinDesc* pDesc;
    SkinGeom* aGeoms;
    SkinGeom* pGeom;
    s32 nGeom;
    int j;
    int nMorphs;
    int i;
    s32 nEnd;

    if (pBurn->nKeptGeoms == 0) {
        return NULL;
    }
    nKept = pBurn->nKeptGeoms;
    aGeoms = (SkinGeom*)(pBase + *pOffset);
    pDesc = pBurn->pDesc;
    for (i = 0; i < nKept; i++) {
        nGeom = pBurn->aKeptGeoms[i];
        pGeom = HwsBurn_CopyAligned(pBase, pOffset, &pDesc->pGeoms[nGeom], sizeof(SkinGeom), 1);
        if (!BitArray_TestBit(pBurn->aUsedGeomBits, nGeom)) {
            pGeom->nDraws = 0;
            pGeom->nFirstChannelIndex = 0;
            pGeom->uFlags &= ~SKINGEOM_MORPHED;
        } else {
            pGeom->nFirstChannelIndex = pBurn->aNewChannelIndexNumbers[pGeom->nFirstChannelIndex];
        }
        if (pGeom->uFlags & SKINGEOM_MORPHED) {
            nMorphs = pGeom->nMorphs;
            for (j = 0; j < nMorphs; j++) {
                if (!BitArray_TestBit(pBurn->aKeptGeomBits, pGeom->nFirstMorphGeom + j)) {
                    break;
                }
            }
            pGeom->nMorphs = j;
            pGeom->nFirstMorphGeom = pBurn->aNewGeomNumbers[pGeom->nFirstMorphGeom];
        }
        if (pGeom->uFlags & SKINGEOM_LINKED) {
            pGeom->nFirstMorphGeom = pBurn->aNewGeomNumbers[pGeom->nFirstMorphGeom];
        }
    }
    nEnd = nAlign + *pOffset;
    nEnd = (nEnd - 1) & ~(nAlign - 1);
    *pOffset = nEnd;
    return aGeoms;
}

// Lists the channels that stay and gives each its new number. Gives the bytes their data takes; a channel
// that owns its data (SKINCHANNEL_OWN_DATA) is not counted.
static s32 HwsBurn_ListChannels(HwsBurn* pBurn, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int i;
    int nChannels = pDesc->nChannels;
    int nKept;
    s32 nBytes;

    nBytes = 0;
    nKept = 0;

    for (i = 0; i < nChannels; i++) {
        if (BitArray_TestBit(pBurn->aKeptChannelBits, i)) {
            pBurn->aKeptChannels[nKept] = i;
            pBurn->aNewChannelNumbers[i] = nKept;
            nKept++;
            if (!(pDesc->pChannels[i].uFlags & SKINCHANNEL_OWN_DATA)) {
                nBytes += HwsBurn_GetAlignedSize(pDesc->pChannels[i].pData, pDesc->pChannels[i].nSize, 1,
                                                 nAlign);
            }
        }
    }
    pBurn->nKeptChannels = nKept;
    return nBytes;
}

// Copies the channels that stay, then the data of each: the override table's when it replaces the channel,
// else the description's. Gives NULL when none stay.
static SkinChannel* HwsBurn_CopyChannels(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    SkinChannel* aChannels;
    void* pSrc;
    s32 nChannel;
    int i;
    int nKept = pBurn->nKeptChannels;
    s32 nEnd;

    if (nKept == 0) {
        return NULL;
    }
    aChannels = (SkinChannel*)(pBase + *pOffset);
    *pOffset += nKept * sizeof(SkinChannel);
    nEnd = nAlign + *pOffset;
    nEnd = (nEnd - 1) & ~(nAlign - 1);
    *pOffset = nEnd;
    for (i = 0; i < nKept; i++) {
        nChannel = pBurn->aKeptChannels[i];
        memcpy(&aChannels[i], &pDesc->pChannels[nChannel], sizeof(SkinChannel));
        if (aChannels[i].pData != NULL) {
            if (pBurn->pOverride != NULL && nChannel < pBurn->pOverride->nChannels &&
                pBurn->pOverride->apChannelData[nChannel] != NULL) {
                pSrc = pBurn->pOverride->apChannelData[nChannel];
            } else {
                pSrc = pDesc->pChannels[nChannel].pData;
            }
            aChannels[i].pData = HwsBurn_CopyAligned(pBase, pOffset, pSrc, pDesc->pChannels[nChannel].nSize,
                                                     nAlign);
        }
    }
    return aChannels;
}

// The bytes the pass lists' extra data takes. Every pass list stays.
static s32 HwsBurn_CalcPassListDataSize(HwsBurn* pBurn, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int i;
    int nPassLists = pDesc->nPassLists;
    s32 nBytes = 0;

    for (i = 0; i < nPassLists; i++) {
        nBytes += HwsBurn_GetAlignedSize(pDesc->pPassLists[i].pExtraData,
                                         pDesc->pPassLists[i].nExtraDataSize, 1, nAlign);
    }
    return nBytes;
}

// Copies the pass lists, then the extra data of each.
static SkinPassList* HwsBurn_CopyPassLists(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int i;
    int nPassLists = pDesc->nPassLists;
    SkinPassList* aPassLists = HwsBurn_CopyAligned(pBase, pOffset, pDesc->pPassLists,
                                                   nPassLists * sizeof(SkinPassList), nAlign);

    for (i = 0; i < nPassLists; i++) {
        aPassLists[i].pExtraData = HwsBurn_CopyAligned(pBase, pOffset, pDesc->pPassLists[i].pExtraData,
                                                       pDesc->pPassLists[i].nExtraDataSize, nAlign);
    }
    return aPassLists;
}

// Lists the channel indexes (SkinDesc.pChannelIndexes) that stay and gives each its new number. Gives 0,
// as HwsBurn_ListGeoms does. nAlign is not used.
static s32 HwsBurn_ListChannelIndexes(HwsBurn* pBurn, s32 nAlign) {
    int i;
    int nChannelIndexes = pBurn->pDesc->nChannelIndexes;
    int nKept = 0;

    for (i = 0; i < nChannelIndexes; i++) {
        if (BitArray_TestBit(pBurn->aKeptChannelIndexBits, i)) {
            pBurn->aKeptChannelIndexes[nKept] = i;
            pBurn->aNewChannelIndexNumbers[i] = nKept;
            nKept++;
        }
    }
    pBurn->nKeptChannelIndexes = nKept;
    return 0;
}

// Copies the channel indexes that stay, with the channels' new numbers; an empty one (-1) stays empty.
// Gives NULL when none stay.
static s32* HwsBurn_CopyChannelIndexes(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int nKept = pBurn->nKeptChannelIndexes;
    s32* aChannelIndexes;
    s32 nChannel;
    int i;
    s32 nEnd;

    if (nKept == 0) {
        return NULL;
    }
    aChannelIndexes = (s32*)(pBase + *pOffset);
    *pOffset += nKept * sizeof(s32);
    nEnd = nAlign + *pOffset;
    nEnd = (nEnd - 1) & ~(nAlign - 1);
    *pOffset = nEnd;
    for (i = 0; i < nKept; i++) {
        nChannel = pBurn->aKeptChannelIndexes[i];
        nChannel = pDesc->pChannelIndexes[nChannel];
        if (nChannel != -1) {
            nChannel = pBurn->aNewChannelNumbers[nChannel];
        }
        aChannelIndexes[i] = nChannel;
    }
    return aChannelIndexes;
}

// Copies the options' lists of geoms, with the geoms' new numbers; a geom that was dropped leaves -1.
static s32* HwsBurn_CopyGeomIndexes(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int nGeomIndexes = pDesc->nGeomIndexes;
    s32* aGeomIndexes = HwsBurn_CopyAligned(pBase, pOffset, pDesc->pGeomIndexes, nGeomIndexes * sizeof(s32),
                                            nAlign);
    int i;

    for (i = 0; i < nGeomIndexes; i++) {
        if (aGeomIndexes[i] >= 0) {
            aGeomIndexes[i] = pBurn->aNewGeomNumbers[aGeomIndexes[i]];
        }
    }
    return aGeomIndexes;
}

// Copies the material entries into the burn and runs the callback, if there is one, on each copy.
static void HwsBurn_PrepareMaterials(HwsBurn* pBurn) {
    int i;
    int nMaterials = pBurn->nMaterials;

    memcpy(pBurn->aMaterialEntries, pBurn->pDesc->pMaterialEntries, nMaterials * sizeof(SkinMaterialEntry));
    for (i = 0; i < nMaterials; i++) {
        if (pBurn->pfnMaterialCallback != NULL) {
            pBurn->pfnMaterialCallback(pBurn->pSkin, &pBurn->aMaterialEntries[i]);
        }
    }
}

// Lists the set options the material entries use and gives each its new number. Gives 0, as
// HwsBurn_ListGeoms does. nAlign is not used.
static s32 HwsBurn_ListSetOptions(HwsBurn* pBurn, s32 nAlign) {
    int i;
    int nMaterials = pBurn->nMaterials;
    int nSetOptions = pBurn->nSetOptions;
    int nKept;

    BitArray_ClearArray(pBurn->aKeptSetOptionBits, pBurn->nSetOptions);
    for (i = 0; i < nMaterials; i++) {
        if (pBurn->aMaterialEntries[i].nSetOption >= 0 &&
            pBurn->aMaterialEntries[i].nSetOption < nSetOptions) {
            BitArray_SetBit(pBurn->aKeptSetOptionBits, pBurn->aMaterialEntries[i].nSetOption);
        }
    }
    nKept = 0;
    for (i = 0; i < nSetOptions; i++) {
        if (BitArray_TestBit(pBurn->aKeptSetOptionBits, i)) {
            pBurn->aKeptSetOptions[nKept] = i;
            pBurn->aNewSetOptionNumbers[i] = nKept;
            nKept++;
        }
    }
    pBurn->nKeptSetOptions = nKept;
    return 0;
}

// Copies the set options that stay.
static SkinSetOption* HwsBurn_CopySetOptions(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    SkinSetOption* aSetOptions;
    int i;
    int nKept = pBurn->nKeptSetOptions;
    s32 nEnd;

    aSetOptions = (SkinSetOption*)(pBase + *pOffset);
    *pOffset += nKept * sizeof(SkinSetOption);
    nEnd = *pOffset;
    nEnd += nAlign - 1;
    *pOffset = nEnd & ~(nAlign - 1);
    for (i = 0; i < nKept; i++) {
        memcpy(&aSetOptions[i], &pDesc->pSetOptions[pBurn->aKeptSetOptions[i]], sizeof(SkinSetOption));
    }
    return aSetOptions;
}

// Copies the burn's material entries, with the new numbers of their set options.
static SkinMaterialEntry* HwsBurn_CopyMaterials(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    int i;
    int nMaterials = pBurn->nMaterials;

    for (i = 0; i < nMaterials; i++) {
        if (pBurn->aMaterialEntries[i].nSetOption >= 0) {
            pBurn->aMaterialEntries[i].nSetOption =
                pBurn->aNewSetOptionNumbers[pBurn->aMaterialEntries[i].nSetOption];
        }
    }
    return HwsBurn_CopyAligned(pBase, pOffset, pBurn->aMaterialEntries,
                               pBurn->nMaterials * sizeof(SkinMaterialEntry), nAlign);
}

// Builds the burnt description, in one block, from what is marked. It has no sets: the material callback
// has to have put what they chose into the material entries. It shares the old one's materials. A geom
// that kept no morph target is no longer a morphed one, and its channels with positions can no longer be
// replaced.
static SkinDesc* HwsBurn_BuildDesc(HwsBurn* pBurn) {
    SkinChannelIter iterBuf;
    SkinIterArgs args;
    SkinDesc* pDesc;
    s32 nOffset;
    int i;
    SkinIter* pIter;
    SkinChannel* pChannel;
    SkinGeom* pGeom;
    SkinDesc* pNewDesc;
    u8* pBlock;
    s32 nBytes;
    int j;
    int nOverrideChannels;

    pDesc = pBurn->pDesc;
    HwsBurn_PrepareMaterials(pBurn);
    memset(pBurn->aKeptChannels, -1, pBurn->nChannels * sizeof(s32));
    memset(pBurn->aNewChannelNumbers, -1, pBurn->nChannels * sizeof(s32));
    memset(pBurn->aKeptGeoms, -1, pBurn->nGeoms * sizeof(s32));
    memset(pBurn->aNewGeomNumbers, -1, pBurn->nGeoms * sizeof(s32));
    memset(pBurn->aKeptChannelIndexes, -1, pBurn->nChannelIndexes * sizeof(s32));
    memset(pBurn->aNewChannelIndexNumbers, -1, pBurn->nChannelIndexes * sizeof(s32));
    memset(pBurn->aKeptSetOptions, -1, pBurn->nSetOptions * sizeof(s32));
    memset(pBurn->aNewSetOptionNumbers, -1, pBurn->nSetOptions * sizeof(s32));

    // The size of the block.
    nBytes = HwsBurn_CalcPassListDataSize(pBurn, 16);
    nBytes += HwsBurn_ListGeoms(pBurn, 16);
    nBytes += HwsBurn_ListChannels(pBurn, 16);
    nBytes += HwsBurn_ListChannelIndexes(pBurn, 16);
    nBytes += HwsBurn_ListSetOptions(pBurn, 16);
    // &pDesc only stands for data that is always there.
    nBytes += HwsBurn_GetAlignedSize(&pDesc, 1, sizeof(SkinDesc), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pMaterialEntries, pBurn->nMaterials, sizeof(SkinMaterialEntry),
                                     16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pMaterialIndexes, pDesc->nMaterialIndexes, sizeof(s32), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pPassLists, pDesc->nPassLists, sizeof(SkinPassList), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pGeoms, pBurn->nKeptGeoms, sizeof(SkinGeom), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pChannels, pBurn->nKeptChannels, sizeof(SkinChannel), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pChannelIndexes, pBurn->nKeptChannelIndexes, sizeof(s32), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pParts, pDesc->nParts, sizeof(SkinPartDef), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pVariants, pDesc->nVariants, sizeof(SkinVariant), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pOptions, pDesc->nOptions, sizeof(SkinOption), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pLinks, pDesc->nLinks, sizeof(SkinLink), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pGeomIndexes, pDesc->nGeomIndexes, sizeof(s32), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pSetOptions, pBurn->nKeptSetOptions, sizeof(SkinSetOption), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pUnreadRecords, pDesc->nUnreadRecords, sizeof(SkinBlock), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pDrawStarts, pDesc->nDrawStarts, sizeof(s16), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pDrawCounts, pDesc->nDrawCounts, sizeof(s16), 16);
    nBytes += HwsBurn_GetAlignedSize(pDesc->pUVTransforms, pDesc->nUVTransforms, sizeof(SkinUVTransform),
                                     16);

    // The copy.
    pBlock = Circular_MemAllocFunc(nBytes, MEMTYPE_LOW, 16, "hwsBurn.c", 979);
    nOffset = 0;
    pNewDesc = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc, sizeof(SkinDesc), 16);
    pNewDesc->nSize = nBytes;
    pNewDesc->nChannels = pBurn->nKeptChannels;
    pNewDesc->nGeoms = pBurn->nKeptGeoms;
    pNewDesc->nChannelIndexes = pBurn->nKeptChannelIndexes;
    pNewDesc->nSets = 0;
    pNewDesc->nSetVariants = 0;
    pNewDesc->nUnreadSetTexIds = 0;
    pNewDesc->pSets = NULL;
    pNewDesc->pSetVariants = NULL;
    pNewDesc->pSetTexIds = NULL;
    pNewDesc->pPassLists = HwsBurn_CopyPassLists(pBurn, pBlock, &nOffset, 16);
    pNewDesc->pGeoms = HwsBurn_CopyGeoms(pBurn, pBlock, &nOffset, 16);
    pNewDesc->pChannels = HwsBurn_CopyChannels(pBurn, pBlock, &nOffset, 16);
    pNewDesc->pChannelIndexes = HwsBurn_CopyChannelIndexes(pBurn, pBlock, &nOffset, 16);
    pNewDesc->pGeomIndexes = HwsBurn_CopyGeomIndexes(pBurn, pBlock, &nOffset, 16);
    pNewDesc->pMaterialEntries = HwsBurn_CopyMaterials(pBurn, pBlock, &nOffset, 16);
    pNewDesc->pSetOptions = HwsBurn_CopySetOptions(pBurn, pBlock, &nOffset, 16);
    pNewDesc->pMaterialIndexes = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pMaterialIndexes,
                                                     pDesc->nMaterialIndexes * sizeof(s32), 16);
    pNewDesc->pParts = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pParts,
                                           pDesc->nParts * sizeof(SkinPartDef), 16);
    pNewDesc->pVariants =
        HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pVariants, pDesc->nVariants * sizeof(SkinVariant), 16);
    pNewDesc->pOptions = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pOptions,
                                             pDesc->nOptions * sizeof(SkinOption), 16);
    pNewDesc->pLinks = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pLinks, pDesc->nLinks * sizeof(SkinLink),
                                           16);
    pNewDesc->pUnreadRecords = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pUnreadRecords,
                                                   pDesc->nUnreadRecords * sizeof(SkinBlock), 16);
    pNewDesc->pDrawStarts = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pDrawStarts,
                                                pDesc->nDrawStarts * sizeof(s16), 16);
    pNewDesc->pDrawCounts = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pDrawCounts,
                                                pDesc->nDrawCounts * sizeof(s16), 16);
    pNewDesc->pUVTransforms = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pUVTransforms,
                                                  pDesc->nUVTransforms * sizeof(SkinUVTransform), 16);

    // Geoms that kept no morph targets.
    for (i = 0; i < pNewDesc->nGeoms; i++) {
        pGeom = &pNewDesc->pGeoms[i];
        if ((pGeom->uFlags & SKINGEOM_MORPHED) && pGeom->nMorphs == 0) {
            pGeom->uFlags &= ~SKINGEOM_MORPHED;
            args.pDesc = pNewDesc;
            args.nEntry = i;
            pIter = SkinChannelIter_Init(&iterBuf, &args);
            while (SkinIter_IsValid(pIter)) {
                pChannel = SkinIter_GetChannel(pIter);
                if ((pChannel->uFlags & SKINCHANNEL_OVERRIDE) &&
                    (pChannel->uFlags & SKINCHANNEL_POSITIONS)) {
                    pChannel->uFlags &= ~SKINCHANNEL_OVERRIDE;
                }
                SkinIter_Next(pIter);
            }
        }
    }
    nOverrideChannels = 0;
    for (j = 0; j < pNewDesc->nChannels; j++) {
        if (pNewDesc->pChannels[j].uFlags & SKINCHANNEL_OVERRIDE) {
            nOverrideChannels = j + 1;
        }
    }
    pNewDesc->nOverrideChannels = nOverrideChannels;
    return pNewDesc;
}

// Makes the burnt description from the choices made so far. The old one is left as it is.
SkinDesc* HwsBurn_Burn(HwsBurn* pBurn) {
    SkinDesc* pDesc = pBurn->pDesc;
    s32 nChosen;
    int i;
    int j;

    for (i = 0; i < pBurn->nParts; i++) {
        nChosen = pBurn->aVariants[i];
        for (j = 0; j < pDesc->pParts[i].nVariants; j++) {
            if (nChosen == -1 || j == nChosen) {
                HwsBurn_MarkVariant(pBurn, i, j + pDesc->pParts[i].nFirstVariant);
            }
        }
    }
    return HwsBurn_BuildDesc(pBurn);
}
