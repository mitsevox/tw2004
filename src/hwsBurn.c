// hwsBurn.c: the renderer's side of burning a golfer's skin (SkinBurn.c's SkinBurn_BurnSkin drives
// it). A burn (HwsBurn_Create) is told which variant and option each part keeps, which morph targets
// to drop and which blended channels replace the description's; HwsBurn_Burn then marks everything
// those choices use (the Mark steps) and HwsBurn_BuildDesc copies only that into one new skin
// description in a single block, every table renumbered, so the chosen look is baked into fixed render
// data.

#include "engine.h"
#include "charstate.h"

static void  HwsBurn_MarkGeom(HwsBurn* pBurn, int n);
static SkinDesc* HwsBurn_BuildDesc(HwsBurn* pBurn);

// Makes a burn of pDesc in static memory: each table and bit array sized from the description, the
// bit arrays clear, no morph target dropped, and no part's variant or option chosen yet (-1: every
// one stays). The caller then makes its choices (HwsBurn_SetPartVariant, HwsBurn_SetPartOption,
// HwsBurn_DropMorphTarget, HwsBurn_SetOverrideTable), gets the burnt description from HwsBurn_Burn
// and frees the burn with HwsBurn_Destroy.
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
        pBurn->aVariant = Circular_MemAllocFunc(pBurn->nParts * 4, MEMTYPE_HIGH, 16, "hwsBurn.c", 61);
        memset(pBurn->aVariant, 0, pBurn->nParts * 4);
        pBurn->aOption = Circular_MemAllocFunc(pBurn->nParts * 4, MEMTYPE_HIGH, 16, "hwsBurn.c", 64);
        for (i = 0; i < pBurn->nParts; i++) {
            pBurn->aOption[i] = -1;
            pBurn->aVariant[i] = -1;
        }
    }
    if (pBurn->nMorphs != 0) {
        pBurn->aDroppedMorphs = Circular_MemAllocFunc(pBurn->nMorphs * 4,
                                                      MEMTYPE_HIGH, 16, "hwsBurn.c", 76);
        memset(pBurn->aDroppedMorphs, 0, pBurn->nMorphs * 4);
    }
    if (pBurn->nChannels != 0) {
        pBurn->aKeptChannelBits = Circular_MemAllocFunc((pBurn->nChannels + 31) / 32 * 4,
                                                        MEMTYPE_HIGH, 16, "hwsBurn.c", 83);
        BitArray_ClearArray(pBurn->aKeptChannelBits, pBurn->nChannels);
        pBurn->aKeptChannels = Circular_MemAllocFunc(pBurn->nChannels * 4, MEMTYPE_HIGH, 16, "hwsBurn.c", 87);
        pBurn->aNewChannelNumbers = Circular_MemAllocFunc(pBurn->nChannels * 4, MEMTYPE_HIGH, 16,
                                                          "hwsBurn.c", 88);
    }
    if (pBurn->nGeoms != 0) {
        nBytes = (pBurn->nGeoms + 31) / 32 * 4;
        pBurn->aUsedGeomBits = Circular_MemAllocFunc(nBytes, MEMTYPE_HIGH, 16, "hwsBurn.c", 94);
        pBurn->aKeptGeomBits = Circular_MemAllocFunc(nBytes, MEMTYPE_HIGH, 16, "hwsBurn.c", 95);
        BitArray_ClearArray(pBurn->aUsedGeomBits, pBurn->nGeoms);
        BitArray_ClearArray(pBurn->aKeptGeomBits, pBurn->nGeoms);
        pBurn->aKeptGeoms = Circular_MemAllocFunc(pBurn->nGeoms * 4, MEMTYPE_HIGH, 16, "hwsBurn.c", 100);
        pBurn->aNewGeomNumbers = Circular_MemAllocFunc(pBurn->nGeoms * 4, MEMTYPE_HIGH, 16, "hwsBurn.c", 101);
    }
    if (pBurn->nChannelIndexes != 0) {
        pBurn->aKeptChannelIndexBits = Circular_MemAllocFunc((pBurn->nChannelIndexes + 31) / 32 * 4,
                                                             MEMTYPE_HIGH, 16, "hwsBurn.c", 107);
        BitArray_ClearArray(pBurn->aKeptChannelIndexBits, pBurn->nChannelIndexes);
        pBurn->aKeptChannelIndexes = Circular_MemAllocFunc(pBurn->nChannelIndexes * 4,
                                                           MEMTYPE_HIGH, 16, "hwsBurn.c", 111);
        pBurn->aNewChannelIndexNumbers = Circular_MemAllocFunc(pBurn->nChannelIndexes * 4,
                                                                MEMTYPE_HIGH, 16, "hwsBurn.c", 112);
    }
    if (pBurn->nMaterials != 0) {
        pBurn->aMaterialEntries = Circular_MemAllocFunc(pBurn->nMaterials * sizeof(SkinMaterialEntry),
                                                        MEMTYPE_HIGH, 16, "hwsBurn.c", 120);
    }
    if (pBurn->nSetOptions != 0) {
        pBurn->aKeptSetOptionBits = Circular_MemAllocFunc((pBurn->nSetOptions + 31) / 32 * 4,
                                                          MEMTYPE_HIGH, 16, "hwsBurn.c", 127);
        BitArray_ClearArray(pBurn->aKeptSetOptionBits, pBurn->nSetOptions);
        pBurn->aKeptSetOptions = Circular_MemAllocFunc(pBurn->nSetOptions * 4,
                                                       MEMTYPE_HIGH, 16, "hwsBurn.c", 131);
        pBurn->aNewSetOptionNumbers = Circular_MemAllocFunc(pBurn->nSetOptions * 4,
                                                            MEMTYPE_HIGH, 16, "hwsBurn.c", 132);
    }
    return pBurn;
}

// Free a burn and its tables.
void HwsBurn_Destroy(HwsBurn* pBurn) {
    if (pBurn->aVariant != NULL) {
        Circular_MemFreeFunc(pBurn->aVariant);
    }
    if (pBurn->aOption != NULL) {
        Circular_MemFreeFunc(pBurn->aOption);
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

// Sets the callback the burn runs with pSkin on each material entry (SkinDesc.pMaterialEntries) it copies
// (SkinBurn_BurnSkin passes SkinBurn_BakeMaterialEntryCallback).
void HwsBurn_SetMaterialCallback(HwsBurn* pBurn, void (*pfn)(Skin* pSkin, SkinMaterialEntry* pEntry),
                                 Skin* pSkin) {
    pBurn->pfnMaterialCallback = pfn;
    pBurn->pSkin = pSkin;
}

// Keeps only variant nVariant (counted within the part) of part nPart; left at -1, every variant of
// the part stays.
void HwsBurn_SetPartVariant(HwsBurn* pBurn, int nPart, s32 nVariant) {
    pBurn->aVariant[nPart] = nVariant;
}

// Keeps only option nOption of part nPart's variants; left at -1, every option stays.
void HwsBurn_SetPartOption(HwsBurn* pBurn, int nPart, s32 nOption) {
    pBurn->aOption[nPart] = nOption;
}

// Sets the override table whose channels are copied in place of the description's (SkinBurn_BurnSkin
// passes the morph-blended channels from SkinMorph_CreateBlended); NULL: none.
void HwsBurn_SetOverrideTable(HwsBurn* pBurn, HwsOverrideTable* pOverride) {
    pBurn->pOverride = pOverride;
}

// Drops morph target n from the burn: its entry is not marked, so its channels are not kept
// (SkinBurn_BurnSkin drops the targets it blends into the channels).
void HwsBurn_DropMorphTarget(HwsBurn* pBurn, int n) {
    pBurn->aDroppedMorphs[n] = 1;
}

// An iterator in pIter over the channels of pArgs's SkinDesc.pGeoms entry.
static inline SkinIter* SkinChannelIter_Begin(SkinChannelIter* pIter, SkinIterArgs* pArgs) {
    return SkinChannelIter_Init((u8*)pIter, pArgs);
}

// Marks what SkinDesc.pGeoms entry n uses: the entry itself (aUsedGeomBits: its channels stay;
// aKeptGeomBits: it stays), each channel its iterator walks (aKeptChannelBits), and its
// SkinDesc.pChannelIndexes entries from nFirstChannelIndex (aKeptChannelIndexBits: as many as its
// SkinDesc.pPassLists entry's channel counts add up to, 1 without a pass list). With morph targets,
// each target the burn keeps (aDroppedMorphs clear) is marked the same way, and every target up to
// the last kept one stays listed (aKeptGeomBits).
static void HwsBurn_MarkGeom(HwsBurn* pBurn, int n) {
    SkinIterArgs args;
    SkinChannelIter iterBuf;
    SkinIter* pIter;
    SkinGeom* pEntry;
    SkinPassList* p28;
    s32 nCount;
    int nLast;
    int i;
    int j;

    BitArray_SetBit(pBurn->aUsedGeomBits, n);
    BitArray_SetBit(pBurn->aKeptGeomBits, n);
    args.pDesc = pBurn->pDesc;
    args.nEntry = n;
    pIter = SkinChannelIter_Begin(&iterBuf, &args);
    while (SkinIter_IsValid(pIter)) {
        BitArray_SetBit(pBurn->aKeptChannelBits, SkinIter_GetIndex(pIter));
        SkinIter_Next(pIter);
    }
    SkinChannelIter_Shutdown(pIter);

    pEntry = &pBurn->pDesc->pGeoms[n];
    if (pEntry->uFlags & SKINGEOM_MORPHED) {
        nLast = 0;
        for (j = 0; j < pEntry->nMorphs; j++) {
            if (pBurn->aDroppedMorphs[pEntry->nFirstMorph + j] == 0) {
                HwsBurn_MarkGeom(pBurn, pEntry->nFirstMorphGeom + j);
                nLast = j + 1;
            }
        }
        for (j = 0; j < nLast; j++) {
            BitArray_SetBit(pBurn->aKeptGeomBits, pEntry->nFirstMorphGeom + j);
        }
    }

    nCount = 1;
    if (pEntry->nPassList >= 0) {
        p28 = &pBurn->pDesc->pPassLists[pEntry->nPassList];
        nCount = 0;
        for (i = 0; p28->nPasses > i; i++) {
            nCount += p28->aPasses[i].nChannels;
        }
    }
    for (i = 0; i < nCount; i++) {
        BitArray_SetBit(pBurn->aKeptChannelIndexBits, pEntry->nFirstChannelIndex + i);
    }
}

// Marks what option n (a SkinDesc.pOptions entry) uses: HwsBurn_MarkGeom on each
// SkinDesc.pGeoms entry it lists.
static void HwsBurn_MarkOption(HwsBurn* pBurn, int n) {
    SkinIterArgs args;
    u8 aBuf[0x48];
    SkinIter* pIter;
    int nGeom;

    args.pDesc = pBurn->pDesc;
    args.nEntry = n;
    for (pIter = SkinGeomIter_Init(aBuf, &args); SkinIter_IsValid(pIter); SkinIter_Next(pIter)) {
        nGeom = SkinIter_GetIndex(pIter);
        HwsBurn_MarkGeom(pBurn, nGeom);
    }
    SkinGeomIter_Shutdown(pIter);
}

// Marks what variant nVariant (a SkinDesc.pVariants number) of part nPart uses: its chosen option
// (every option when none is chosen), and for each of its links to a part the description has, that
// option of the linked part's chosen variant (of every variant when none is chosen), where the
// variant has it.
static void HwsBurn_MarkVariant(HwsBurn* pBurn, int nPart, int nVariant) {
    int i;
    SkinLink* pLink;
    SkinVariant* pOther;
    s32 nOption;
    s32 nFirst;
    int nLinked;
    s32 nFirstLink;

    nOption = pBurn->aOption[nPart];
    nFirst = pBurn->pDesc->pVariants[nVariant].nFirstOption;
    for (i = 0; i < pBurn->pDesc->pVariants[nVariant].nOptions; i++) {
        if (nOption == -1 || nOption == i) {
            HwsBurn_MarkOption(pBurn, nFirst + i);
        }
    }
    nFirstLink = pBurn->pDesc->pVariants[nVariant].nFirstLink;
    for (i = 0; i < pBurn->pDesc->pVariants[nVariant].nLinks; i++) {
        pLink = &pBurn->pDesc->pLinks[nFirstLink + i];
        nLinked = SkinPart_FindDescPart(pBurn->pDesc, pLink->uPart);
        if (nLinked != -1) {
            int j;
            s32 nFirstVariant;
            s32 nChosen;

            nOption = pLink->nOption;
            nChosen = pBurn->aVariant[nLinked];
            nFirstVariant = pBurn->pDesc->pParts[nLinked].nFirst;
            for (j = 0; j < pBurn->pDesc->pParts[nLinked].nVariants; j++) {
                if ((nChosen == -1 || nChosen == j) && nOption >= 0) {
                    pOther = &pBurn->pDesc->pVariants[nFirstVariant + j];
                    if (nOption < pOther->nOptions) {
                        HwsBurn_MarkOption(pBurn, pOther->nFirstOption + nOption);
                    }
                }
            }
        }
    }
}

// The bytes nCount items of nSize take, rounded up to nAlign (a power of two); 0 when p is NULL
// (the table is absent).
static s32 HwsBurn_AlignedSize(void* p, s32 nCount, s32 nSize, s32 nAlign) {
    s32 n = 0;

    if (p != NULL) {
        n = nCount * nSize;
        n = nAlign + n;
        n = (n - 1) & ~(nAlign - 1);
    }
    return n;
}

// Copy nSize bytes of pSrc to pBase + *pOffset and move *pOffset past them, rounded up to nAlign.
// Gives where they went (NULL without pSrc).
static void* HwsBurn_CopyAligned(u8* pBase, s32* pOffset, void* pSrc, s32 nSize, s32 nAlign) {
    void* pDst = NULL;
    s32 n;

    if (pSrc != NULL) {
        pDst = pBase + *pOffset;
        memcpy(pDst, pSrc, nSize);
        *pOffset += nSize;
        n = nAlign + *pOffset;
        n = (n - 1) & ~(nAlign - 1);
        *pOffset = n;
    }
    return pDst;
}

// Lists the SkinDesc.pGeoms entries the burn keeps (aKeptGeomBits) in order (aKeptGeoms,
// nKeptGeoms of them) and gives each its new number (aNewGeomNumbers). Adds no bytes (returns 0:
// HwsBurn_BuildDesc sizes the entries itself); nAlign is unused.
static s32 HwsBurn_ListGeoms(HwsBurn* pBurn, s32 nAlign) {
    int i;
    int nBits = pBurn->pDesc->nGeoms;
    int n = 0;

    for (i = 0; i < nBits; i++) {
        if (BitArray_TestBit(pBurn->aKeptGeomBits, i)) {
            pBurn->aKeptGeoms[n] = i;
            pBurn->aNewGeomNumbers[i] = n;
            n++;
        }
    }
    pBurn->nKeptGeoms = n;
    return 0;
}

// Copies the kept SkinDesc.pGeoms entries (HwsBurn_ListGeoms) to pBase + *pOffset,
// renumbered for the burn: an entry whose channels are not kept (aUsedGeomBits clear) loses them
// (nFirstChannelIndex, nDraws and its morph flag cleared), else nFirstChannelIndex moves to its new
// SkinDesc.pChannelIndexes number; a morph entry (SKINGEOM_MORPHED) keeps its targets up to the first one
// not kept. nFirstMorphGeom moves to its entry's new number (aNewGeomNumbers) with SKINGEOM_MORPHED, and
// again with SKINGEOM_LINKED. NULL when none are kept.
static SkinGeom* HwsBurn_CopyGeoms(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    int n;
    SkinDesc* pDesc;
    SkinGeom* aOut;
    SkinGeom* pOut;
    s32 nEntry;
    int j;
    int nMorphs;
    int i;
    s32 nEnd;

    if (pBurn->nKeptGeoms == 0) {
        return NULL;
    }
    n = pBurn->nKeptGeoms;
    aOut = (SkinGeom*)(pBase + *pOffset);
    pDesc = pBurn->pDesc;
    for (i = 0; i < n; i++) {
        nEntry = pBurn->aKeptGeoms[i];
        pOut = HwsBurn_CopyAligned(pBase, pOffset, &pDesc->pGeoms[nEntry], sizeof(SkinGeom), 1);
        if (!BitArray_TestBit(pBurn->aUsedGeomBits, nEntry)) {
            pOut->nDraws = 0;
            pOut->nFirstChannelIndex = 0;
            pOut->uFlags &= ~SKINGEOM_MORPHED;
        } else {
            pOut->nFirstChannelIndex = pBurn->aNewChannelIndexNumbers[pOut->nFirstChannelIndex];
        }
        if (pOut->uFlags & SKINGEOM_MORPHED) {
            nMorphs = pOut->nMorphs;
            for (j = 0; j < nMorphs; j++) {
                if (!BitArray_TestBit(pBurn->aKeptGeomBits, pOut->nFirstMorphGeom + j)) {
                    break;
                }
            }
            pOut->nMorphs = j;
            pOut->nFirstMorphGeom = pBurn->aNewGeomNumbers[pOut->nFirstMorphGeom];
        }
        if (pOut->uFlags & SKINGEOM_LINKED) {
            pOut->nFirstMorphGeom = pBurn->aNewGeomNumbers[pOut->nFirstMorphGeom];
        }
    }
    nEnd = nAlign + *pOffset;
    nEnd = (nEnd - 1) & ~(nAlign - 1);
    *pOffset = nEnd;
    return aOut;
}

// Lists the channels the burn keeps (aKeptChannelBits, one per SkinDesc.pChannels channel) in order
// (aKeptChannels, nKeptChannels of them) and gives each its new number (aNewChannelNumbers). Gives the bytes
// their data takes, each rounded up to nAlign (SKINCHANNEL_OWN_DATA channels left out).
static s32 HwsBurn_ListChannels(HwsBurn* pBurn, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int i;
    int nBits = pDesc->nChannels;
    int n;
    s32 nBytes;

    nBytes = 0;
    n = 0;

    for (i = 0; i < nBits; i++) {
        if (BitArray_TestBit(pBurn->aKeptChannelBits, i)) {
            pBurn->aKeptChannels[n] = i;
            pBurn->aNewChannelNumbers[i] = n;
            n++;
            if (!(pDesc->pChannels[i].uFlags & SKINCHANNEL_OWN_DATA)) {
                nBytes += HwsBurn_AlignedSize(pDesc->pChannels[i].pData, pDesc->pChannels[i].nSize, 1,
                                              nAlign);
            }
        }
    }
    pBurn->nKeptChannels = n;
    return nBytes;
}

// Copies the kept channels (HwsBurn_ListChannels) to pBase + *pOffset, then each one's data after them:
// the override table's when it has that channel (the blended one), else the description's. NULL when
// none are kept.
static SkinChannel* HwsBurn_CopyChannels(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    SkinChannel* aOut;
    void* pSrc;
    s32 nChannel;
    int i;
    int n = pBurn->nKeptChannels;
    s32 nEnd;

    if (n == 0) {
        return NULL;
    }
    aOut = (SkinChannel*)(pBase + *pOffset);
    *pOffset += n * sizeof(SkinChannel);
    nEnd = nAlign + *pOffset;
    nEnd = (nEnd - 1) & ~(nAlign - 1);
    *pOffset = nEnd;
    for (i = 0; i < n; i++) {
        nChannel = pBurn->aKeptChannels[i];
        memcpy(&aOut[i], &pDesc->pChannels[nChannel], sizeof(SkinChannel));
        if (aOut[i].pData != NULL) {
            if (pBurn->pOverride != NULL && nChannel < pBurn->pOverride->nChannels &&
                pBurn->pOverride->apChannelData[nChannel] != NULL) {
                pSrc = pBurn->pOverride->apChannelData[nChannel];
            } else {
                pSrc = pDesc->pChannels[nChannel].pData;
            }
            aOut[i].pData = HwsBurn_CopyAligned(pBase, pOffset, pSrc,
                                                pDesc->pChannels[nChannel].nSize, nAlign);
        }
    }
    return aOut;
}

// The bytes the blocks of all the SkinDesc.pPassLists entries take, each rounded up to nAlign (the burn
// keeps every pass list).
static s32 HwsBurn_SizePassListData(HwsBurn* pBurn, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int i;
    int n = pDesc->nPassLists;
    s32 nBytes = 0;

    for (i = 0; i < n; i++) {
        nBytes += HwsBurn_AlignedSize(pDesc->pPassLists[i].pExtraData, pDesc->pPassLists[i].nExtraDataSize,
                                      1, nAlign);
    }
    return nBytes;
}

// Copies all the SkinDesc.pPassLists entries to pBase + *pOffset, then each entry's block (pExtraData,
// nExtraDataSize bytes) after them, the copies pointing at the copied blocks.
static SkinPassList* HwsBurn_CopyPassLists(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int i;
    int n = pDesc->nPassLists;
    SkinPassList* aCopy = HwsBurn_CopyAligned(pBase, pOffset, pDesc->pPassLists, n * sizeof(SkinPassList),
                                              nAlign);

    for (i = 0; i < n; i++) {
        aCopy[i].pExtraData = HwsBurn_CopyAligned(pBase, pOffset, pDesc->pPassLists[i].pExtraData,
                                                  pDesc->pPassLists[i].nExtraDataSize, nAlign);
    }
    return aCopy;
}

// Lists the SkinDesc.pChannelIndexes entries (channel numbers) the burn keeps
// (aKeptChannelIndexBits) in order (aKeptChannelIndexes, nKeptChannelIndexes of them) and gives
// each its new number (aNewChannelIndexNumbers). Adds no bytes (returns 0); nAlign is unused.
static s32 HwsBurn_ListChannelIndexes(HwsBurn* pBurn, s32 nAlign) {
    int i;
    int nBits = pBurn->pDesc->nChannelIndexes;
    int n = 0;

    for (i = 0; i < nBits; i++) {
        if (BitArray_TestBit(pBurn->aKeptChannelIndexBits, i)) {
            pBurn->aKeptChannelIndexes[n] = i;
            pBurn->aNewChannelIndexNumbers[i] = n;
            n++;
        }
    }
    pBurn->nKeptChannelIndexes = n;
    return 0;
}

// Copies the kept SkinDesc.pChannelIndexes entries (HwsBurn_ListChannelIndexes) to pBase +
// *pOffset, each channel number moved to the channel's new number (aNewChannelNumbers; -1, none,
// stays -1). NULL when none are kept.
static s32* HwsBurn_CopyChannelIndexes(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int n = pBurn->nKeptChannelIndexes;
    s32* aOut;
    s32 v;
    int i;
    s32 nEnd;

    if (n == 0) {
        return NULL;
    }
    aOut = (s32*)(pBase + *pOffset);
    *pOffset += n * 4;
    nEnd = nAlign + *pOffset;
    nEnd = (nEnd - 1) & ~(nAlign - 1);
    *pOffset = nEnd;
    for (i = 0; i < n; i++) {
        v = pBurn->aKeptChannelIndexes[i];
        v = pDesc->pChannelIndexes[v];
        if (v != -1) {
            v = pBurn->aNewChannelNumbers[v];
        }
        aOut[i] = v;
    }
    return aOut;
}

// Copies SkinDesc.pGeomIndexes (the SkinDesc.pGeoms entries each option lists) to pBase +
// *pOffset, each entry moved to its new number (aNewGeomNumbers; an entry the burn dropped becomes -1).
static s32* HwsBurn_CopyGeomIndexes(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int n = pDesc->nGeomIndexes;
    s32* aCopy = HwsBurn_CopyAligned(pBase, pOffset, pDesc->pGeomIndexes, n * 4, nAlign);
    int i;

    for (i = 0; i < n; i++) {
        if (aCopy[i] >= 0) {
            aCopy[i] = pBurn->aNewGeomNumbers[aCopy[i]];
        }
    }
    return aCopy;
}

// Copies the description's material entries (SkinDesc.pMaterialEntries) into the burn's and runs
// the burn's callback (HwsBurn_SetMaterialCallback) with its skin on each.
static void HwsBurn_PrepareMaterials(HwsBurn* pBurn) {
    int i;
    int n = pBurn->nMaterials;

    memcpy(pBurn->aMaterialEntries, pBurn->pDesc->pMaterialEntries, n * sizeof(SkinMaterialEntry));
    for (i = 0; i < n; i++) {
        if (pBurn->pfnMaterialCallback != NULL) {
            pBurn->pfnMaterialCallback(pBurn->pSkin, &pBurn->aMaterialEntries[i]);
        }
    }
}

// Marks the set options (SkinDesc.pSetOptions entries) the material entries use (nSetOption, in
// aKeptSetOptionBits), lists them in order (aKeptSetOptions, nKeptSetOptions of them) and gives
// each its new number (aNewSetOptionNumbers). Adds no bytes (returns 0); nAlign is unused.
static s32 HwsBurn_ListSetOptions(HwsBurn* pBurn, s32 nAlign) {
    int i;
    int nEntries = pBurn->nMaterials;
    int nBits = pBurn->nSetOptions;
    int n;

    BitArray_ClearArray(pBurn->aKeptSetOptionBits, pBurn->nSetOptions);
    for (i = 0; i < nEntries; i++) {
        if (pBurn->aMaterialEntries[i].nSetOption >= 0 && pBurn->aMaterialEntries[i].nSetOption < nBits) {
            BitArray_SetBit(pBurn->aKeptSetOptionBits, pBurn->aMaterialEntries[i].nSetOption);
        }
    }
    n = 0;
    for (i = 0; i < nBits; i++) {
        if (BitArray_TestBit(pBurn->aKeptSetOptionBits, i)) {
            pBurn->aKeptSetOptions[n] = i;
            pBurn->aNewSetOptionNumbers[i] = n;
            n++;
        }
    }
    pBurn->nKeptSetOptions = n;
    return 0;
}

// Copies the set options the material entries use (HwsBurn_ListSetOptions) to pBase + *pOffset.
static SkinSetOption* HwsBurn_CopySetOptions(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    SkinSetOption* aOut;
    int i;
    int n = pBurn->nKeptSetOptions;
    s32 nEnd;

    aOut = (SkinSetOption*)(pBase + *pOffset);
    *pOffset += n * sizeof(SkinSetOption);
    nEnd = *pOffset;
    nEnd += nAlign - 1;
    *pOffset = nEnd & ~(nAlign - 1);
    for (i = 0; i < n; i++) {
        memcpy(&aOut[i], &pDesc->pSetOptions[pBurn->aKeptSetOptions[i]], sizeof(SkinSetOption));
    }
    return aOut;
}

// Moves each material entry's set option (nSetOption) to its new number (aNewSetOptionNumbers), then
// copies the entries (as the callback left them) to pBase + *pOffset.
static SkinMaterialEntry* HwsBurn_CopyMaterials(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    int i;
    int n = pBurn->nMaterials;

    for (i = 0; i < n; i++) {
        if (pBurn->aMaterialEntries[i].nSetOption >= 0) {
            pBurn->aMaterialEntries[i].nSetOption =
                pBurn->aNewSetOptionNumbers[pBurn->aMaterialEntries[i].nSetOption];
        }
    }
    return HwsBurn_CopyAligned(pBase, pOffset, pBurn->aMaterialEntries,
                               pBurn->nMaterials * sizeof(SkinMaterialEntry), nAlign);
}

// Builds the burnt description from what the Mark steps marked, in one static-memory block: the
// material entries go through the callback, each table is listed and sized, then the description
// and each table it keeps are copied into the block, renumbered for the burn. The set tables pSets,
// pSetVariants and pSetTexIds are dropped (the callback has baked the chosen sets into the material
// entries). A geom left with no morph targets loses its morph flag, and its channels that have both
// SKINCHANNEL_OVERRIDE and SKINCHANNEL_POSITIONS lose SKINCHANNEL_OVERRIDE; nOverrideChannels ends after the
// last channel still flagged SKINCHANNEL_OVERRIDE.
static SkinDesc* HwsBurn_BuildDesc(HwsBurn* pBurn) {
    SkinChannelIter iterBuf;
    SkinIterArgs args;
    SkinDesc* pDesc;
    s32 nOffset;
    int i;
    SkinIter* pIter;
    SkinChannel* pChannel;
    SkinGeom* pEntry;
    SkinDesc* pOut;
    u8* pBlock;
    s32 nBytes;
    int j;
    int nLast;

    pDesc = pBurn->pDesc;
    HwsBurn_PrepareMaterials(pBurn);
    memset(pBurn->aKeptChannels, -1, pBurn->nChannels * 4);
    memset(pBurn->aNewChannelNumbers, -1, pBurn->nChannels * 4);
    memset(pBurn->aKeptGeoms, -1, pBurn->nGeoms * 4);
    memset(pBurn->aNewGeomNumbers, -1, pBurn->nGeoms * 4);
    memset(pBurn->aKeptChannelIndexes, -1, pBurn->nChannelIndexes * 4);
    memset(pBurn->aNewChannelIndexNumbers, -1, pBurn->nChannelIndexes * 4);
    memset(pBurn->aKeptSetOptions, -1, pBurn->nSetOptions * 4);
    memset(pBurn->aNewSetOptionNumbers, -1, pBurn->nSetOptions * 4);

    // The size of the block.
    nBytes = HwsBurn_SizePassListData(pBurn, 16);
    nBytes += HwsBurn_ListGeoms(pBurn, 16);
    nBytes += HwsBurn_ListChannels(pBurn, 16);
    nBytes += HwsBurn_ListChannelIndexes(pBurn, 16);
    nBytes += HwsBurn_ListSetOptions(pBurn, 16);
    // HwsBurn_AlignedSize only tests its pointer for NULL.
    nBytes += HwsBurn_AlignedSize(&pDesc, 1, sizeof(SkinDesc), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pMaterialEntries, pBurn->nMaterials, sizeof(SkinMaterialEntry), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pMaterialIndexes, pDesc->nMaterialIndexes, 4, 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pPassLists, pDesc->nPassLists, sizeof(SkinPassList), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pGeoms, pBurn->nKeptGeoms, sizeof(SkinGeom), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pChannels, pBurn->nKeptChannels, sizeof(SkinChannel), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pChannelIndexes, pBurn->nKeptChannelIndexes, 4, 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pParts, pDesc->nParts, sizeof(SkinPartDef), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pVariants, pDesc->nVariants, sizeof(SkinVariant), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pOptions, pDesc->nOptions, sizeof(SkinOption), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pLinks, pDesc->nLinks, sizeof(SkinLink), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pGeomIndexes, pDesc->nGeomIndexes, 4, 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pSetOptions, pBurn->nKeptSetOptions, sizeof(SkinSetOption), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pUnreadRecords, pDesc->nUnreadRecords, 0x50, 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pDrawStarts, pDesc->nDrawStarts, 2, 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pDrawCounts, pDesc->nDrawCounts, 2, 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pUVTransforms, pDesc->nUVTransforms, sizeof(SkinUVTransform), 16);

    // The copy.
    pBlock = Circular_MemAllocFunc(nBytes, MEMTYPE_LOW, 16, "hwsBurn.c", 979);
    nOffset = 0;
    pOut = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc, sizeof(SkinDesc), 16);
    pOut->nSize = nBytes;
    pOut->nChannels = pBurn->nKeptChannels;
    pOut->nGeoms = pBurn->nKeptGeoms;
    pOut->nChannelIndexes = pBurn->nKeptChannelIndexes;
    pOut->nSets = 0;
    pOut->nSetVariants = 0;
    pOut->nUnreadSetTexIds = 0;
    pOut->pSets = NULL;
    pOut->pSetVariants = NULL;
    pOut->pSetTexIds = NULL;
    pOut->pPassLists = HwsBurn_CopyPassLists(pBurn, pBlock, &nOffset, 16);
    pOut->pGeoms = HwsBurn_CopyGeoms(pBurn, pBlock, &nOffset, 16);
    pOut->pChannels = HwsBurn_CopyChannels(pBurn, pBlock, &nOffset, 16);
    pOut->pChannelIndexes = HwsBurn_CopyChannelIndexes(pBurn, pBlock, &nOffset, 16);
    pOut->pGeomIndexes = HwsBurn_CopyGeomIndexes(pBurn, pBlock, &nOffset, 16);
    pOut->pMaterialEntries = HwsBurn_CopyMaterials(pBurn, pBlock, &nOffset, 16);
    pOut->pSetOptions = HwsBurn_CopySetOptions(pBurn, pBlock, &nOffset, 16);
    pOut->pMaterialIndexes = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pMaterialIndexes,
                                                 pDesc->nMaterialIndexes * 4, 16);
    pOut->pParts = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pParts, pDesc->nParts * sizeof(SkinPartDef),
                                       16);
    pOut->pVariants =
        HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pVariants, pDesc->nVariants * sizeof(SkinVariant), 16);
    pOut->pOptions = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pOptions,
                                         pDesc->nOptions * sizeof(SkinOption), 16);
    pOut->pLinks = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pLinks, pDesc->nLinks * sizeof(SkinLink), 16);
    pOut->pUnreadRecords = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pUnreadRecords,
                                               pDesc->nUnreadRecords * 0x50, 16);
    pOut->pDrawStarts = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pDrawStarts, pDesc->nDrawStarts * 2,
                                          16);
    pOut->pDrawCounts = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pDrawCounts, pDesc->nDrawCounts * 2,
                                          16);
    pOut->pUVTransforms = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pUVTransforms,
                                            pDesc->nUVTransforms * sizeof(SkinUVTransform), 16);

    // Geoms that kept no morph targets.
    for (i = 0; i < pOut->nGeoms; i++) {
        pEntry = &pOut->pGeoms[i];
        if ((pEntry->uFlags & SKINGEOM_MORPHED) && pEntry->nMorphs == 0) {
            pEntry->uFlags &= ~SKINGEOM_MORPHED;
            args.pDesc = pOut;
            args.nEntry = i;
            pIter = SkinChannelIter_Init((u8*)&iterBuf, &args);
            while (SkinIter_IsValid(pIter)) {
                pChannel = SkinIter_GetChannel(pIter);
                if ((pChannel->uFlags & SKINCHANNEL_OVERRIDE) && (pChannel->uFlags & SKINCHANNEL_POSITIONS)) {
                    pChannel->uFlags &= ~SKINCHANNEL_OVERRIDE;
                }
                SkinIter_Next(pIter);
            }
        }
    }
    nLast = 0;
    for (j = 0; j < pOut->nChannels; j++) {
        if (pOut->pChannels[j].uFlags & SKINCHANNEL_OVERRIDE) {
            nLast = j + 1;
        }
    }
    pOut->nOverrideChannels = nLast;
    return pOut;
}

// Burns the description: marks what each part's chosen variant uses (every variant of a part with
// none chosen), then builds and returns the burnt description (HwsBurn_BuildDesc).
SkinDesc* HwsBurn_Burn(HwsBurn* pBurn) {
    SkinDesc* pDesc = pBurn->pDesc;
    s32 nChosen;
    int i;
    int j;

    for (i = 0; i < pBurn->nParts; i++) {
        nChosen = pBurn->aVariant[i];
        for (j = 0; j < pDesc->pParts[i].nVariants; j++) {
            if (nChosen == -1 || j == nChosen) {
                HwsBurn_MarkVariant(pBurn, i, j + pDesc->pParts[i].nFirst);
            }
        }
    }
    return HwsBurn_BuildDesc(pBurn);
}
