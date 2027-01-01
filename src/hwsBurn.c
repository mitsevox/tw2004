// hwsBurn.c: the renderer's side of burning a golfer's skin (SkinBurn.c's SkinBurn_BurnSkin drives
// it). A burn (HwsBurn_Create) is told which variant and option each part keeps, which morph targets
// to drop and which blended channels replace the description's; HwsBurn_Burn then marks everything
// those choices use (the Mark steps) and HwsBurn_BuildDesc copies only that into one new skin
// description in a single block, every table renumbered, so the chosen look is baked into fixed render
// data.

#include "engine.h"
#include "charstate.h"

static void  HwsBurn_MarkEntry(HwsBurn* pBurn, int n);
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
    pBurn->nMorphTargets = SkinMorph_GetNumTargets(pDesc);
    pBurn->nMeshes = pDesc->nMeshes;
    pBurn->nEntries = pDesc->nDrawEntries;
    pBurn->nMeshRefs = pDesc->nMeshRefs;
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
    if (pBurn->nMorphTargets != 0) {
        pBurn->aDropTarget = Circular_MemAllocFunc(pBurn->nMorphTargets * 4,
                                                   MEMTYPE_HIGH, 16, "hwsBurn.c", 76);
        memset(pBurn->aDropTarget, 0, pBurn->nMorphTargets * 4);
    }
    if (pBurn->nMeshes != 0) {
        pBurn->aKeptMeshBits = Circular_MemAllocFunc((pBurn->nMeshes + 31) / 32 * 4,
                                                     MEMTYPE_HIGH, 16, "hwsBurn.c", 83);
        BitArray_ClearArray(pBurn->aKeptMeshBits, pBurn->nMeshes);
        pBurn->aKeptMeshes = Circular_MemAllocFunc(pBurn->nMeshes * 4, MEMTYPE_HIGH, 16, "hwsBurn.c", 87);
        pBurn->aNewMesh = Circular_MemAllocFunc(pBurn->nMeshes * 4, MEMTYPE_HIGH, 16,
                                                          "hwsBurn.c", 88);
    }
    if (pBurn->nEntries != 0) {
        nBytes = (pBurn->nEntries + 31) / 32 * 4;
        pBurn->aDrawnEntryBits = Circular_MemAllocFunc(nBytes, MEMTYPE_HIGH, 16, "hwsBurn.c", 94);
        pBurn->aKeptEntryBits = Circular_MemAllocFunc(nBytes, MEMTYPE_HIGH, 16, "hwsBurn.c", 95);
        BitArray_ClearArray(pBurn->aDrawnEntryBits, pBurn->nEntries);
        BitArray_ClearArray(pBurn->aKeptEntryBits, pBurn->nEntries);
        pBurn->aKeptEntries = Circular_MemAllocFunc(pBurn->nEntries * 4, MEMTYPE_HIGH, 16, "hwsBurn.c", 100);
        pBurn->aNewEntry = Circular_MemAllocFunc(pBurn->nEntries * 4, MEMTYPE_HIGH, 16, "hwsBurn.c", 101);
    }
    if (pBurn->nMeshRefs != 0) {
        pBurn->aKeptMeshRefBits = Circular_MemAllocFunc((pBurn->nMeshRefs + 31) / 32 * 4,
                                                        MEMTYPE_HIGH, 16, "hwsBurn.c", 107);
        BitArray_ClearArray(pBurn->aKeptMeshRefBits, pBurn->nMeshRefs);
        pBurn->aKeptMeshRefs = Circular_MemAllocFunc(pBurn->nMeshRefs * 4,
                                                     MEMTYPE_HIGH, 16, "hwsBurn.c", 111);
        pBurn->aNewMeshRef = Circular_MemAllocFunc(pBurn->nMeshRefs * 4, MEMTYPE_HIGH, 16, "hwsBurn.c", 112);
    }
    if (pBurn->nMaterials != 0) {
        pBurn->pMaterialEntries = Circular_MemAllocFunc(pBurn->nMaterials * sizeof(SkinMaterialEntry),
                                                        MEMTYPE_HIGH, 16, "hwsBurn.c", 120);
    }
    if (pBurn->nSetOptions != 0) {
        pBurn->aKeptSetOptionBits = Circular_MemAllocFunc((pBurn->nSetOptions + 31) / 32 * 4,
                                                          MEMTYPE_HIGH, 16, "hwsBurn.c", 127);
        BitArray_ClearArray(pBurn->aKeptSetOptionBits, pBurn->nSetOptions);
        pBurn->aKeptSetOptions = Circular_MemAllocFunc(pBurn->nSetOptions * 4,
                                                       MEMTYPE_HIGH, 16, "hwsBurn.c", 131);
        pBurn->aNewSetOption = Circular_MemAllocFunc(pBurn->nSetOptions * 4,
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
    if (pBurn->aDropTarget != NULL) {
        Circular_MemFreeFunc(pBurn->aDropTarget);
    }
    if (pBurn->aKeptMeshBits != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptMeshBits);
    }
    if (pBurn->aKeptMeshes != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptMeshes);
    }
    if (pBurn->aNewMesh != NULL) {
        Circular_MemFreeFunc(pBurn->aNewMesh);
    }
    if (pBurn->aDrawnEntryBits != NULL) {
        Circular_MemFreeFunc(pBurn->aDrawnEntryBits);
    }
    if (pBurn->aKeptEntryBits != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptEntryBits);
    }
    if (pBurn->aKeptEntries != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptEntries);
    }
    if (pBurn->aNewEntry != NULL) {
        Circular_MemFreeFunc(pBurn->aNewEntry);
    }
    if (pBurn->aKeptMeshRefBits != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptMeshRefBits);
    }
    if (pBurn->aKeptMeshRefs != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptMeshRefs);
    }
    if (pBurn->aNewMeshRef != NULL) {
        Circular_MemFreeFunc(pBurn->aNewMeshRef);
    }
    if (pBurn->pMaterialEntries != NULL) {
        Circular_MemFreeFunc(pBurn->pMaterialEntries);
    }
    if (pBurn->aKeptSetOptionBits != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptSetOptionBits);
    }
    if (pBurn->aKeptSetOptions != NULL) {
        Circular_MemFreeFunc(pBurn->aKeptSetOptions);
    }
    if (pBurn->aNewSetOption != NULL) {
        Circular_MemFreeFunc(pBurn->aNewSetOption);
    }
    Circular_MemFreeFunc(pBurn);
}

// Sets the callback the burn runs with pSkin on each material entry (SkinDesc.pMaterialEntries) it copies
// (SkinBurn_BurnSkin passes SkinBurn_BakeMaterialEntry).
void HwsBurn_SetMaterialCallback(HwsBurn* pBurn, void (*pfn)(Skin* pSkin, SkinMaterialEntry* pEntry),
                                 Skin* pSkin) {
    pBurn->pfnMaterial = pfn;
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

// Sets the channel table whose channels are copied in place of the description's (SkinBurn_BurnSkin
// passes the morph-blended channels from SkinMorph_CreateBlended); NULL: none.
void HwsBurn_SetOverrideTable(HwsBurn* pBurn, HwsOverrideTable* pOverride) {
    pBurn->pOverride = pOverride;
}

// Drops morph target n from the burn: its entry is not marked, so its channels are not kept
// (SkinBurn_BurnSkin drops the targets it blends into the channels).
void HwsBurn_DropMorphTarget(HwsBurn* pBurn, int n) {
    pBurn->aDropTarget[n] = 1;
}

// An iterator in pIter over the meshes of pArgs's SkinDesc.pDrawEntries entry.
static inline SkinIter* SkinMeshIter_Begin(SkinMeshIter* pIter, SkinIterArgs* pArgs) {
    return SkinMeshIter_Init((u8*)pIter, pArgs);
}

// Marks what SkinDesc.pDrawEntries entry n uses: the entry itself (aDrawnEntryBits: its meshes
// stay; aKeptEntryBits: it stays), each mesh its iterator walks (aKeptMeshBits), and its
// SkinDesc.pMeshRefs entries from nFirstMeshRef (aKeptMeshRefBits: as many as its
// SkinDesc.pPassSets entry's pairs add up to, one without one). With morph targets, each target the
// burn keeps (aDropTarget clear) is marked the same way, and every target up to the last kept one
// stays listed (aKeptEntryBits).
static void HwsBurn_MarkEntry(HwsBurn* pBurn, int n) {
    SkinIterArgs args;
    SkinMeshIter iterBuf;
    SkinIter* pIter;
    SkinDrawEntry* pEntry;
    SkinPassSet* p28;
    s32 nCount;
    int nLast;
    int i;
    int j;

    BitArray_SetBit(pBurn->aDrawnEntryBits, n);
    BitArray_SetBit(pBurn->aKeptEntryBits, n);
    args.pDesc = pBurn->pDesc;
    args.nEntry = n;
    pIter = SkinMeshIter_Begin(&iterBuf, &args);
    while (SkinIter_IsValid(pIter)) {
        BitArray_SetBit(pBurn->aKeptMeshBits, SkinIter_GetIndex(pIter));
        SkinIter_Next(pIter);
    }
    SkinMeshIter_Shutdown(pIter);

    pEntry = &pBurn->pDesc->pDrawEntries[n];
    if (pEntry->uFlags & SKINDRAW_MORPHED) {
        nLast = 0;
        for (j = 0; j < pEntry->nTargets; j++) {
            if (pBurn->aDropTarget[pEntry->nFirstWeight + j] == 0) {
                HwsBurn_MarkEntry(pBurn, pEntry->nFirstTarget + j);
                nLast = j + 1;
            }
        }
        for (j = 0; j < nLast; j++) {
            BitArray_SetBit(pBurn->aKeptEntryBits, pEntry->nFirstTarget + j);
        }
    }

    nCount = 1;
    if (pEntry->nPassSet >= 0) {
        p28 = &pBurn->pDesc->pPassSets[pEntry->nPassSet];
        nCount = 0;
        for (i = 0; p28->nPasses > i; i++) {
            nCount += p28->aPasses[i].nMeshes;
        }
    }
    for (i = 0; i < nCount; i++) {
        BitArray_SetBit(pBurn->aKeptMeshRefBits, pEntry->nFirstMeshRef + i);
    }
}

// Marks what option n (a SkinDesc.pOptions entry) uses: HwsBurn_MarkEntry on each
// SkinDesc.pDrawEntries entry it lists.
static void HwsBurn_MarkOption(HwsBurn* pBurn, int n) {
    SkinIterArgs args;
    u8 aBuf[0x48];
    SkinIter* pIter;
    int nMesh;

    args.pDesc = pBurn->pDesc;
    args.nEntry = n;
    for (pIter = SkinEntryIter_Init(aBuf, &args); SkinIter_IsValid(pIter); SkinIter_Next(pIter)) {
        nMesh = SkinIter_GetIndex(pIter);
        HwsBurn_MarkEntry(pBurn, nMesh);
    }
    SkinEntryIter_Shutdown(pIter);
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

// Lists the SkinDesc.pDrawEntries entries the burn keeps (aKeptEntryBits) in order (aKeptEntries,
// nKeptEntries of them) and gives each its new number (aNewEntry). Adds no bytes (returns 0:
// HwsBurn_BuildDesc sizes the entries itself); nAlign is unused.
static s32 HwsBurn_ListEntries(HwsBurn* pBurn, s32 nAlign) {
    int i;
    int nBits = pBurn->pDesc->nDrawEntries;
    int n = 0;

    for (i = 0; i < nBits; i++) {
        if (BitArray_TestBit(pBurn->aKeptEntryBits, i)) {
            pBurn->aKeptEntries[n] = i;
            pBurn->aNewEntry[i] = n;
            n++;
        }
    }
    pBurn->nKeptEntries = n;
    return 0;
}

// Copies the kept SkinDesc.pDrawEntries entries (HwsBurn_ListEntries) to pBase + *pOffset,
// renumbered for the burn: an entry whose meshes are not kept (aDrawnEntryBits clear) loses them
// (nFirstMeshRef, nDraws and its morph flag cleared), else nFirstMeshRef moves to its new
// SkinDesc.pMeshRefs number; a morph entry (SKINDRAW_MORPHED) keeps its targets up to the first one
// not kept. nFirstTarget moves to its entry's new number (aNewEntry) with SKINDRAW_MORPHED, and
// again with SKINDRAW_LINKED. NULL when none are kept.
static SkinDrawEntry* HwsBurn_CopyEntries(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    int n;
    SkinDesc* pDesc;
    SkinDrawEntry* aOut;
    SkinDrawEntry* pOut;
    s32 nEntry;
    int j;
    int nMorphs;
    int i;
    s32 nEnd;

    if (pBurn->nKeptEntries == 0) {
        return NULL;
    }
    n = pBurn->nKeptEntries;
    aOut = (SkinDrawEntry*)(pBase + *pOffset);
    pDesc = pBurn->pDesc;
    for (i = 0; i < n; i++) {
        nEntry = pBurn->aKeptEntries[i];
        pOut = HwsBurn_CopyAligned(pBase, pOffset, &pDesc->pDrawEntries[nEntry], sizeof(SkinDrawEntry), 1);
        if (!BitArray_TestBit(pBurn->aDrawnEntryBits, nEntry)) {
            pOut->nDraws = 0;
            pOut->nFirstMeshRef = 0;
            pOut->uFlags &= ~SKINDRAW_MORPHED;
        } else {
            pOut->nFirstMeshRef = pBurn->aNewMeshRef[pOut->nFirstMeshRef];
        }
        if (pOut->uFlags & SKINDRAW_MORPHED) {
            nMorphs = pOut->nTargets;
            for (j = 0; j < nMorphs; j++) {
                if (!BitArray_TestBit(pBurn->aKeptEntryBits, pOut->nFirstTarget + j)) {
                    break;
                }
            }
            pOut->nTargets = j;
            pOut->nFirstTarget = pBurn->aNewEntry[pOut->nFirstTarget];
        }
        if (pOut->uFlags & SKINDRAW_LINKED) {
            pOut->nFirstTarget = pBurn->aNewEntry[pOut->nFirstTarget];
        }
    }
    nEnd = nAlign + *pOffset;
    nEnd = (nEnd - 1) & ~(nAlign - 1);
    *pOffset = nEnd;
    return aOut;
}

// Lists the meshes the burn keeps (aKeptMeshBits, one per SkinDesc.pMeshes mesh) in order
// (aKeptMeshes, nKeptMeshes of them) and gives each its new number (aNewMesh). Gives the bytes
// their data takes, each rounded up to nAlign (SKINMESH_OWN_DATA meshes left out).
static s32 HwsBurn_ListMeshes(HwsBurn* pBurn, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int i;
    int nBits = pDesc->nMeshes;
    int n;
    s32 nBytes;

    nBytes = 0;
    n = 0;

    for (i = 0; i < nBits; i++) {
        if (BitArray_TestBit(pBurn->aKeptMeshBits, i)) {
            pBurn->aKeptMeshes[n] = i;
            pBurn->aNewMesh[i] = n;
            n++;
            if (!(pDesc->pMeshes[i].uFlags & SKINMESH_OWN_DATA)) {
                nBytes += HwsBurn_AlignedSize(pDesc->pMeshes[i].pData, pDesc->pMeshes[i].nSize, 1,
                                              nAlign);
            }
        }
    }
    pBurn->nKeptMeshes = n;
    return nBytes;
}

// Copies the kept channels (HwsBurn_ListMeshes) to pBase + *pOffset, then each one's data after them:
// the override table's when it has that channel (the blended one), else the description's. NULL when
// none are kept.
static SkinMesh* HwsBurn_CopyMeshes(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    SkinMesh* aOut;
    void* pSrc;
    s32 nMesh;
    int i;
    int n = pBurn->nKeptMeshes;
    s32 nEnd;

    if (n == 0) {
        return NULL;
    }
    aOut = (SkinMesh*)(pBase + *pOffset);
    *pOffset += n * sizeof(SkinMesh);
    nEnd = nAlign + *pOffset;
    nEnd = (nEnd - 1) & ~(nAlign - 1);
    *pOffset = nEnd;
    for (i = 0; i < n; i++) {
        nMesh = pBurn->aKeptMeshes[i];
        memcpy(&aOut[i], &pDesc->pMeshes[nMesh], sizeof(SkinMesh));
        if (aOut[i].pData != NULL) {
            if (pBurn->pOverride != NULL && nMesh < pBurn->pOverride->nMeshes &&
                pBurn->pOverride->apMesh[nMesh] != NULL) {
                pSrc = pBurn->pOverride->apMesh[nMesh];
            } else {
                pSrc = pDesc->pMeshes[nMesh].pData;
            }
            aOut[i].pData = HwsBurn_CopyAligned(pBase, pOffset, pSrc, pDesc->pMeshes[nMesh].nSize, nAlign);
        }
    }
    return aOut;
}

// The bytes the blocks of all the SkinDesc.pPassSets entries take, each rounded up to nAlign (the burn
// keeps every pass set).
static s32 HwsBurn_SizePassSetData(HwsBurn* pBurn, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int i;
    int n = pDesc->nPassSets;
    s32 nBytes = 0;

    for (i = 0; i < n; i++) {
        nBytes += HwsBurn_AlignedSize(pDesc->pPassSets[i].pData, pDesc->pPassSets[i].nDataSize,
                                      1, nAlign);
    }
    return nBytes;
}

// Copies all the SkinDesc.pPassSets entries to pBase + *pOffset, then each entry's block (pData,
// nDataSize bytes) after them, the copies pointing at the copied blocks.
static SkinPassSet* HwsBurn_CopyPassSets(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int i;
    int n = pDesc->nPassSets;
    SkinPassSet* aCopy = HwsBurn_CopyAligned(pBase, pOffset, pDesc->pPassSets, n * sizeof(SkinPassSet),
                                             nAlign);

    for (i = 0; i < n; i++) {
        aCopy[i].pData = HwsBurn_CopyAligned(pBase, pOffset, pDesc->pPassSets[i].pData,
                                             pDesc->pPassSets[i].nDataSize, nAlign);
    }
    return aCopy;
}

// Lists the SkinDesc.pMeshRefs entries (mesh numbers) the burn keeps (aKeptMeshRefBits) in order
// (aKeptMeshRefs, nKeptMeshRefs of them) and gives each its new number (aNewMeshRef). Adds no bytes
// (returns 0); nAlign is unused.
static s32 HwsBurn_ListMeshRefs(HwsBurn* pBurn, s32 nAlign) {
    int i;
    int nBits = pBurn->pDesc->nMeshRefs;
    int n = 0;

    for (i = 0; i < nBits; i++) {
        if (BitArray_TestBit(pBurn->aKeptMeshRefBits, i)) {
            pBurn->aKeptMeshRefs[n] = i;
            pBurn->aNewMeshRef[i] = n;
            n++;
        }
    }
    pBurn->nKeptMeshRefs = n;
    return 0;
}

// Copies the kept SkinDesc.pMeshRefs entries (HwsBurn_ListMeshRefs) to pBase + *pOffset, each mesh
// number moved to the mesh's new number (aNewMesh; -1, none, stays -1). NULL when none are kept.
static s32* HwsBurn_CopyMeshRefs(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int n = pBurn->nKeptMeshRefs;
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
        v = pBurn->aKeptMeshRefs[i];
        v = pDesc->pMeshRefs[v];
        if (v != -1) {
            v = pBurn->aNewMesh[v];
        }
        aOut[i] = v;
    }
    return aOut;
}

// Copies SkinDesc.pEntryRefs (the SkinDesc.pDrawEntries entries each option lists) to pBase +
// *pOffset, each entry moved to its new number (aNewEntry; an entry the burn dropped becomes -1).
static s32* HwsBurn_CopyOptionEntries(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    SkinDesc* pDesc = pBurn->pDesc;
    int n = pDesc->nEntryRefs;
    s32* aCopy = HwsBurn_CopyAligned(pBase, pOffset, pDesc->pEntryRefs, n * 4, nAlign);
    int i;

    for (i = 0; i < n; i++) {
        if (aCopy[i] >= 0) {
            aCopy[i] = pBurn->aNewEntry[aCopy[i]];
        }
    }
    return aCopy;
}

// Copies the description's material entries (SkinDesc.pMaterialEntries) into the burn's and runs
// the burn's callback (HwsBurn_SetMaterialCallback) with its skin on each.
static void HwsBurn_PrepareMaterials(HwsBurn* pBurn) {
    int i;
    int n = pBurn->nMaterials;

    memcpy(pBurn->pMaterialEntries, pBurn->pDesc->pMaterialEntries, n * sizeof(SkinMaterialEntry));
    for (i = 0; i < n; i++) {
        if (pBurn->pfnMaterial != NULL) {
            pBurn->pfnMaterial(pBurn->pSkin, &pBurn->pMaterialEntries[i]);
        }
    }
}

// Marks the set options (SkinDesc.pSetOptions entries) the material entries use (nSetOption, in
// aKeptSetOptionBits), lists them in order (aKeptSetOptions, nKeptSetOptions of them) and gives
// each its new number (aNewSetOption). Adds no bytes (returns 0); nAlign is unused.
static s32 HwsBurn_ListSetOptions(HwsBurn* pBurn, s32 nAlign) {
    int i;
    int nEntries = pBurn->nMaterials;
    int nBits = pBurn->nSetOptions;
    int n;

    BitArray_ClearArray(pBurn->aKeptSetOptionBits, pBurn->nSetOptions);
    for (i = 0; i < nEntries; i++) {
        if (pBurn->pMaterialEntries[i].nSetOption >= 0 && pBurn->pMaterialEntries[i].nSetOption < nBits) {
            BitArray_SetBit(pBurn->aKeptSetOptionBits, pBurn->pMaterialEntries[i].nSetOption);
        }
    }
    n = 0;
    for (i = 0; i < nBits; i++) {
        if (BitArray_TestBit(pBurn->aKeptSetOptionBits, i)) {
            pBurn->aKeptSetOptions[n] = i;
            pBurn->aNewSetOption[i] = n;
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

// Moves each material entry's set option (nSetOption) to its new number (aNewSetOption), then
// copies the entries (as the callback left them) to pBase + *pOffset.
static SkinMaterialEntry* HwsBurn_CopyMaterials(HwsBurn* pBurn, u8* pBase, s32* pOffset, s32 nAlign) {
    int i;
    int n = pBurn->nMaterials;

    for (i = 0; i < n; i++) {
        if (pBurn->pMaterialEntries[i].nSetOption >= 0) {
            pBurn->pMaterialEntries[i].nSetOption =
                pBurn->aNewSetOption[pBurn->pMaterialEntries[i].nSetOption];
        }
    }
    return HwsBurn_CopyAligned(pBase, pOffset, pBurn->pMaterialEntries,
                               pBurn->nMaterials * sizeof(SkinMaterialEntry), nAlign);
}

// Builds the burnt description from what the Mark steps marked, in one static-memory block: the
// material entries go through the callback, each table is listed and sized, then the description
// and each table it keeps are copied into the block, renumbered for the burn. The set tables pSets,
// pSetVariants and pTexIds are dropped (the callback has baked the chosen sets into the material
// entries). An entry left with no morph targets loses its morph flag, and its meshes that have both
// SKINMESH_OVERRIDE and SKINMESH_POSITIONS lose SKINMESH_OVERRIDE; nOverrideMeshes ends after the
// last mesh still flagged SKINMESH_OVERRIDE.
static SkinDesc* HwsBurn_BuildDesc(HwsBurn* pBurn) {
    SkinMeshIter iterBuf;
    SkinIterArgs args;
    SkinDesc* pDesc;
    s32 nOffset;
    int i;
    SkinIter* pIter;
    SkinMesh* pMesh;
    SkinDrawEntry* pEntry;
    SkinDesc* pOut;
    u8* pBlock;
    s32 nBytes;
    int j;
    int nLast;

    pDesc = pBurn->pDesc;
    HwsBurn_PrepareMaterials(pBurn);
    memset(pBurn->aKeptMeshes, -1, pBurn->nMeshes * 4);
    memset(pBurn->aNewMesh, -1, pBurn->nMeshes * 4);
    memset(pBurn->aKeptEntries, -1, pBurn->nEntries * 4);
    memset(pBurn->aNewEntry, -1, pBurn->nEntries * 4);
    memset(pBurn->aKeptMeshRefs, -1, pBurn->nMeshRefs * 4);
    memset(pBurn->aNewMeshRef, -1, pBurn->nMeshRefs * 4);
    memset(pBurn->aKeptSetOptions, -1, pBurn->nSetOptions * 4);
    memset(pBurn->aNewSetOption, -1, pBurn->nSetOptions * 4);

    // The size of the block.
    nBytes = HwsBurn_SizePassSetData(pBurn, 16);
    nBytes += HwsBurn_ListEntries(pBurn, 16);
    nBytes += HwsBurn_ListMeshes(pBurn, 16);
    nBytes += HwsBurn_ListMeshRefs(pBurn, 16);
    nBytes += HwsBurn_ListSetOptions(pBurn, 16);
    // HwsBurn_AlignedSize only tests its pointer for NULL.
    nBytes += HwsBurn_AlignedSize(&pDesc, 1, sizeof(SkinDesc), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pMaterialEntries, pBurn->nMaterials, sizeof(SkinMaterialEntry), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pMaterialRefs, pDesc->nMaterialRefs, 4, 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pPassSets, pDesc->nPassSets, sizeof(SkinPassSet), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pDrawEntries, pBurn->nKeptEntries, sizeof(SkinDrawEntry), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pMeshes, pBurn->nKeptMeshes, sizeof(SkinMesh), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pMeshRefs, pBurn->nKeptMeshRefs, 4, 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pParts, pDesc->nParts, sizeof(SkinPartDef), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pVariants, pDesc->nVariants, sizeof(SkinVariant), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pOptions, pDesc->nOptions, sizeof(SkinOption), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pLinks, pDesc->nLinks, sizeof(SkinLink), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pEntryRefs, pDesc->nEntryRefs, 4, 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pSetOptions, pBurn->nKeptSetOptions, sizeof(SkinSetOption), 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pBlocks, pDesc->nBlocks, 0x50, 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pFirstIndexes, pDesc->nFirstIndexes, 2, 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pIndexCounts, pDesc->nIndexCounts, 2, 16);
    nBytes += HwsBurn_AlignedSize(pDesc->pUVs, pDesc->nUVs, sizeof(SkinUVScaleOffset), 16);

    // The copy.
    pBlock = Circular_MemAllocFunc(nBytes, MEMTYPE_LOW, 16, "hwsBurn.c", 979);
    nOffset = 0;
    pOut = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc, sizeof(SkinDesc), 16);
    pOut->nSize = nBytes;
    pOut->nMeshes = pBurn->nKeptMeshes;
    pOut->nDrawEntries = pBurn->nKeptEntries;
    pOut->nMeshRefs = pBurn->nKeptMeshRefs;
    pOut->nSets = 0;
    pOut->nSetVariants = 0;
    pOut->nTexIds = 0;
    pOut->pSets = NULL;
    pOut->pSetVariants = NULL;
    pOut->pTexIds = NULL;
    pOut->pPassSets = HwsBurn_CopyPassSets(pBurn, pBlock, &nOffset, 16);
    pOut->pDrawEntries = HwsBurn_CopyEntries(pBurn, pBlock, &nOffset, 16);
    pOut->pMeshes = HwsBurn_CopyMeshes(pBurn, pBlock, &nOffset, 16);
    pOut->pMeshRefs = HwsBurn_CopyMeshRefs(pBurn, pBlock, &nOffset, 16);
    pOut->pEntryRefs = HwsBurn_CopyOptionEntries(pBurn, pBlock, &nOffset, 16);
    pOut->pMaterialEntries = HwsBurn_CopyMaterials(pBurn, pBlock, &nOffset, 16);
    pOut->pSetOptions = HwsBurn_CopySetOptions(pBurn, pBlock, &nOffset, 16);
    pOut->pMaterialRefs = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pMaterialRefs,
                                              pDesc->nMaterialRefs * 4, 16);
    pOut->pParts = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pParts, pDesc->nParts * sizeof(SkinPartDef),
                                       16);
    pOut->pVariants =
        HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pVariants, pDesc->nVariants * sizeof(SkinVariant), 16);
    pOut->pOptions = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pOptions,
                                         pDesc->nOptions * sizeof(SkinOption), 16);
    pOut->pLinks = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pLinks, pDesc->nLinks * sizeof(SkinLink), 16);
    pOut->pBlocks = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pBlocks, pDesc->nBlocks * 0x50, 16);
    pOut->pFirstIndexes = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pFirstIndexes,
                                              pDesc->nFirstIndexes * 2, 16);
    pOut->pIndexCounts = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pIndexCounts, pDesc->nIndexCounts * 2,
                                             16);
    pOut->pUVs = HwsBurn_CopyAligned(pBlock, &nOffset, pDesc->pUVs, pDesc->nUVs * sizeof(SkinUVScaleOffset),
                                     16);

    // Entries that kept no morph targets.
    for (i = 0; i < pOut->nDrawEntries; i++) {
        pEntry = &pOut->pDrawEntries[i];
        if ((pEntry->uFlags & SKINDRAW_MORPHED) && pEntry->nTargets == 0) {
            pEntry->uFlags &= ~SKINDRAW_MORPHED;
            args.pDesc = pOut;
            args.nEntry = i;
            pIter = SkinMeshIter_Init((u8*)&iterBuf, &args);
            while (SkinIter_IsValid(pIter)) {
                pMesh = SkinIter_GetMesh(pIter);
                if ((pMesh->uFlags & SKINMESH_OVERRIDE) && (pMesh->uFlags & SKINMESH_POSITIONS)) {
                    pMesh->uFlags &= ~SKINMESH_OVERRIDE;
                }
                SkinIter_Next(pIter);
            }
        }
    }
    nLast = 0;
    for (j = 0; j < pOut->nMeshes; j++) {
        if (pOut->pMeshes[j].uFlags & SKINMESH_OVERRIDE) {
            nLast = j + 1;
        }
    }
    pOut->nOverrideMeshes = nLast;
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
