// SkinMorph.c: the morph targets of a skin, such as the golfer's body shape the character sliders
// set (CharSliders.c). A target moves some vertices of some of the skin's channels by offsets; the
// skin keeps a weight per target (Skin.pMorph, SkinMorphState) and, per view, a bit per target
// whose weight changed. Each frame SkinMorph_Update blends a view's changed targets into that
// view's copies of the morphed channels (hwsOverride_Gc.c's override table and memory block), in a
// work area of 16.16 fixed-point vertices. SkinBurn.c blends them in for good
// (SkinMorph_CreateBlended).

#include "game_types.h"
#include "platform.h"
#include "engine.h"
#include "charstate.h"

SkinMorphWork gSkinMorphWork;                        // the one morph work area
SkinMorphWork* gpSkinMorphWork = &gSkinMorphWork;   // what SkinMorph_GetWork hands out

// Unpacks nVerts vertices into the work area in 16.16 fixed point: positions (four s16 each: x, y,
// z and the vertex's matrix bit, SkinVert.nMatrix) and normals (four s8 each).
static void SkinMorph_UnpackVerts(SkinMorphWork* pWork, s16* pPos, s8* pNrm, u32 nVerts) {
    SkinMorphVert* pVert = pWork->aVerts;
    u32 i;

    for (i = 0; i < nVerts; i++) {
        pVert->vPosition[0] = pPos[0] << 16;
        pVert->vPosition[1] = pPos[1] << 16;
        pVert->vPosition[2] = pPos[2] << 16;
        pVert->vPosition[3] = pPos[3] << 16;
        pPos += 4;
        pVert->vNormal[0] = pNrm[0] << 16;
        pVert->vNormal[1] = pNrm[1] << 16;
        pVert->vNormal[2] = pNrm[2] << 16;
        pVert->vNormal[3] = pNrm[3] << 16;
        pNrm += 4;
        pVert++;
    }
}

// Packs the work area's nVerts vertices back out of 16.16 fixed point, in the layout
// SkinMorph_UnpackVerts reads: positions as four s16 each, normals as four s8 each.
static void SkinMorph_PackVerts(SkinMorphWork* pWork, s16* pPos, s8* pNrm, u32 nVerts) {
    SkinMorphVert* pVert = pWork->aVerts;
    u32 i;

    for (i = 0; i < nVerts; i++) {
        pPos[0] = pVert->vPosition[0] >> 16;
        pPos[1] = pVert->vPosition[1] >> 16;
        pPos[2] = pVert->vPosition[2] >> 16;
        pPos[3] = pVert->vPosition[3] >> 16;
        pPos += 4;
        pNrm[0] = pVert->vNormal[0] >> 16;
        pNrm[1] = pVert->vNormal[1] >> 16;
        pNrm[2] = pVert->vNormal[2] >> 16;
        pNrm[3] = pVert->vNormal[3] >> 16;
        pVert++;
        pNrm += 4;
    }
}

// Adds a morph target to the work area's vertices. pTarget holds nVerts position offsets (four s16
// each), then nVerts normal offsets (four s8 each), then the numbers of the nVerts vertices they
// move (s16 each). Each offset's x, y and z are added times fScale (the weight in 16.16 fixed
// point: 65536 is 1.0); the fourth value (the matrix bit) is left alone.
static void SkinMorph_AddTarget(SkinMorphWork* pWork, void* pTarget, u32 nVerts, f32 fScale) {
    s16* pPos = pTarget;
    uptr uNrmSize = nVerts * 4;
    s8* pNrm = (s8*)(pPos + nVerts * 4);
    // fake match: the vertex numbers' address added as integers, size first (EA's add order;
    // pNrm + nVerts * 4 puts the pointer first)
    s16* pIndex = (s16*)(uNrmSize + (uptr)pNrm);
    SkinMorphVert* pVert;
    u32 i;

    for (i = 0; i < nVerts; i++) {
        pVert = &pWork->aVerts[*pIndex];
        pVert->vPosition[0] = pPos[0] * fScale + pVert->vPosition[0];
        pVert->vPosition[1] = pPos[1] * fScale + pVert->vPosition[1];
        pVert->vPosition[2] = pPos[2] * fScale + pVert->vPosition[2];
        pVert->vNormal[0] = pNrm[0] * fScale + pVert->vNormal[0];
        pVert->vNormal[1] = pNrm[1] * fScale + pVert->vNormal[1];
        pVert->vNormal[2] = pNrm[2] * fScale + pVert->vNormal[2];
        pIndex++;
        pPos += 4;
        pNrm += 4;
    }
}

// Swaps the work area's current target (pCurTarget, the one SkinMorph_AddCurrentTarget adds) and
// next target (pNextTarget, the one SkinMorph_SetNextTarget sets).
static void SkinMorph_SwapTargets(SkinMorphWork* pWork) {
    void* p = pWork->pCurTarget;

    pWork->pCurTarget = pWork->pNextTarget;
    pWork->pNextTarget = p;
}

// Makes a target channel's data (its pData) the work area's next target; gives how many vertices it
// moves (its nItems).
static s32 SkinMorph_SetNextTarget(SkinMorphWork* pWork, SkinChannel* pChannel) {
    s32 nVerts = pChannel->nItems;

    pWork->pNextTarget = pChannel->pData;
    return nVerts;
}

// Unpacks a morphed channel into the work area (SkinMorph_UnpackVerts): its nItems vertices (SkinVert,
// 8 bytes each) and the normals stored after them.
static void SkinMorph_LoadChannel(SkinMorphWork* pWork, SkinChannel* pChannel) {
    s32 nVerts = pChannel->nItems;
    SkinVert* aVerts = pChannel->pData;

    pWork->nVerts = nVerts;
    SkinMorph_UnpackVerts(pWork, (s16*)aVerts, (s8*)(aVerts + nVerts), nVerts);
}

// Packs the work area's vertices (SkinMorph_PackVerts) into pDst: nVerts vertices of 8 bytes, then
// their normals.
static void SkinMorph_StoreChannel(SkinMorphWork* pWork, u8* pDst) {
    u32 nVerts = pWork->nVerts;

    SkinMorph_PackVerts(pWork, (s16*)pDst, (s8*)(pDst + (nVerts << 3)), nVerts);  // 8 bytes a vertex
}

// Adds the work area's current target (pCurTarget), which moves nVerts vertices, at weight fWeight:
// SkinMorph_AddTarget's scale is fWeight in 16.16 fixed point, rounded to a whole number (fWeight *
// 65536 + 0.5).
static void SkinMorph_AddCurrentTarget(SkinMorphWork* pWork, s32 nVerts, f32 fWeight) {
    SkinMorph_AddTarget(pWork, pWork->pCurTarget, nVerts, (s32)(65536.0f * fWeight + 0.5f));
}

// The morph work area (there is one, gpSkinMorphWork), with its description and weights cleared:
// the caller sets them, the override table and the memory block before blending.
static SkinMorphWork* SkinMorph_GetWork(void) {
    SkinMorphWork* pWork = gpSkinMorphWork;

    pWork->pDesc = NULL;
    pWork->aWeights = NULL;
    pWork->nMorphs = 0;
    return pWork;
}

static void SkinMorph_SetWorkDesc(SkinMorphWork* pWork, SkinDesc* pDesc) {
    pWork->pDesc = pDesc;
}

static void SkinMorph_SetWorkWeights(SkinMorphWork* pWork, f32* afWeights, s32 nMorphs) {
    pWork->aWeights = afWeights;
    pWork->nMorphs = nMorphs;
}

static void SkinMorph_SetWorkOverrideTable(SkinMorphWork* pWork, HwsOverrideTable* pTable) {
    pWork->pTable = pTable;
}

static void SkinMorph_SetWorkMemBlock(SkinMorphWork* pWork, HwsMemBlock* pBlock) {
    pWork->pBlock = pBlock;
}

// Picks the target channels to add to morphed channel nSet of entry pEntry (SkinDesc.pGeoms): of
// each of the entry's morph targets (weights from its nFirstMorph on, at most as many as the work
// area has) with a weight other than 0, its channel nSet, if it has one. Fills apTargets and
// aTargetWeights; gives how many.
static s32 SkinMorph_PickTargets(SkinMorphWork* pWork, SkinGeom* pEntry, int nSet) {
    s32 i;
    s32 nPicked = 0;
    s32 nFirst;
    SkinGeom* pTarget;
    SkinChannel* aChannels;
    s32* aIndexes;
    s32 nCount;
    SkinDesc* pDesc;
    s32 nChannel;
    f32 fWeight;
    s32 nLeft;

    nFirst = pEntry->nFirstMorph;
    pDesc = pWork->pDesc;
    aChannels = pDesc->pChannels;
    aIndexes = pDesc->pChannelIndexes;
    pTarget = &pDesc->pGeoms[pEntry->nFirstMorphGeom];
    nLeft = pWork->nMorphs - nFirst;
    nCount = pEntry->nMorphs;
    if (nCount > nLeft) {
        nCount = nLeft;
    }
    for (i = 0; i < nCount; i++, pTarget++) {
        if (nSet < pTarget->nDraws) {
            fWeight = pWork->aWeights[nFirst + i];
            if (fWeight != 0.0f) {
                nChannel = aIndexes[pTarget->nFirstChannelIndex + nSet];
                if (nChannel >= 0) {
                    pWork->apTargets[nPicked] = &aChannels[nChannel];
                    pWork->aTargetWeights[nPicked] = fWeight;
                    nPicked++;
                }
            }
        }
    }
    return nPicked;
}

// Blends the morph targets of entry nEntry (SkinDesc.pGeoms; one with morph targets,
// SKINGEOM_MORPHED) into its morphed channels. Each of its channels with SKINCHANNEL_MORPHED gets
// its override memory (the work area's table and block; kept from before) filled with its own
// vertices plus every picked target (SkinMorph_PickTargets) times its weight, or a plain copy of
// them when no target has a weight.
static void SkinMorph_BlendEntry(SkinMorphWork* pWork, int nEntry) {
    SkinDesc* pDesc = pWork->pDesc;
    SkinIterArgs args;
    u8 aBuf[0x20];      // the iterator's buffer
    SkinIter* pIter;
    SkinGeom* pEntry;
    SkinChannel* pChannel;
    s32 nSet;
    s32 nPicked;
    u8* pDst;
    s32 i;
    s32 nVerts;
    s32 nNext;

    if (pDesc == NULL || nEntry < 0 || nEntry >= pDesc->nGeoms) {
        return;
    }
    pEntry = &pDesc->pGeoms[nEntry];
    if (!(pEntry->uFlags & SKINGEOM_MORPHED)) {
        return;
    }
    args.pDesc = pDesc;
    args.nEntry = nEntry;
    pIter = SkinChannelIter_Init(aBuf, &args);
    nSet = 0;
    while (SkinIter_IsValid(pIter)) {
        pChannel = SkinIter_GetChannel(pIter);
        if ((pChannel->uFlags & SKINCHANNEL_MORPHED) == SKINCHANNEL_MORPHED) {
            nPicked = SkinMorph_PickTargets(pWork, pEntry, nSet);
            nSet++;
            pDst = HwsOverrideTable_AllocChannel(pWork->pBlock, pWork->pTable, SkinIter_GetIndex(pIter), 1);
            if (pDst != NULL) {
                if (nPicked == 0) {
                    memcpy(pDst, pChannel->pData, pChannel->nSize);
                } else {
                    SkinMorph_LoadChannel(pWork, pChannel);
                    nVerts = SkinMorph_SetNextTarget(pWork, pWork->apTargets[0]);
                    for (i = 1; i < nPicked; i++) {
                        SkinMorph_SwapTargets(pWork);
                        nNext = SkinMorph_SetNextTarget(pWork, pWork->apTargets[i]);
                        SkinMorph_AddCurrentTarget(pWork, nVerts, pWork->aTargetWeights[i - 1]);
                        nVerts = nNext;
                    }
                    SkinMorph_SwapTargets(pWork);
                    SkinMorph_AddCurrentTarget(pWork, nVerts, pWork->aTargetWeights[i - 1]);
                    SkinMorph_StoreChannel(pWork, pDst);
                }
            }
        }
        SkinIter_Next(pIter);
    }
}

// Does nothing: called with the work area when a blend is done (pWork is unused).
static void SkinMorph_EndWork(SkinMorphWork* pWork) {
}

// How many morph target weights a skin description uses: the highest nFirstMorph + nMorphs (its
// first target's number plus its count) of its SkinDesc.pGeoms entries that have morph
// targets and channels; 0: none.
s32 SkinMorph_GetNumTargets(SkinDesc* pDesc) {
    SkinGeom* pEntry;
    s32 nMax;
    s32 i;

    nMax = 0;
    for (i = 0; i < pDesc->nGeoms; i++) {
        pEntry = &pDesc->pGeoms[i];
        if ((pEntry->uFlags & SKINGEOM_MORPHED) && pEntry->nDraws > 0 &&
            pEntry->nFirstMorph + pEntry->nMorphs > nMax) {
            nMax = pEntry->nFirstMorph + pEntry->nMorphs;
        }
    }
    return nMax;
}

// Whether entry nEntry (SkinDesc.pGeoms) needs blending for view nView: it has morph targets,
// and one that changed since that view last blended moves at least one vertex.
static u8 SkinMorph_EntryNeedsBlend(Skin* pSkin, int nView, int nEntry) {
    SkinDesc* pDesc;
    SkinGeom* pEntry;
    SkinMorphState* pMorphState;
    s32 i;
    s32 nFirst;
    s32 nCount;
    SkinGeom* pTarget;
    s32 j;
    s32 nChannel;

    pMorphState = pSkin->pMorph;
    pDesc = pSkin->pModel->pDesc;
    pEntry = &pDesc->pGeoms[nEntry];
    if (!(pEntry->uFlags & SKINGEOM_MORPHED)) {
        return 0;
    }
    nFirst = pEntry->nFirstMorph;
    nCount = pEntry->nMorphs;
    for (i = 0; i < nCount; i++) {
        if (BitArray_TestBit(pMorphState->aChanged[nView], nFirst + i)) {
            pTarget = &pDesc->pGeoms[pEntry->nFirstMorphGeom + i];
            for (j = 0; j < pTarget->nDraws; j++) {
                nChannel = pDesc->pChannelIndexes[pTarget->nFirstChannelIndex + j];
                if (nChannel >= 0 && pDesc->pChannels[nChannel].nItems > 0) {
                    break;
                }
            }
            if (j != pTarget->nDraws) {
                return 1;
            }
        }
    }
    return 0;
}

// Gives the skin its morph state (Skin.pMorph) when its description has morph targets: every weight
// 0 and no target changed. SKN_Create calls it.
void SkinMorph_Create(Skin* pSkin) {
    SkinMorphState* pMorphState;
    s32 nMorphs;
    s32 nBytes;

    if (pSkin->pModel->pDesc == NULL) {
        return;
    }
    nMorphs = SkinMorph_GetNumTargets(pSkin->pModel->pDesc);
    if (nMorphs == 0) {
        return;
    }
    pMorphState = Circular_MemAllocFunc(sizeof(SkinMorphState), MEMTYPE_LOW, 16, "SkinMorph.c", 91);
    memset(pMorphState, 0, sizeof(SkinMorphState));
    pMorphState->nMorphs = nMorphs;
    nBytes = (nMorphs + 31) / 32 * sizeof(u32);
    pMorphState->aChanged[0] = Circular_MemAllocFunc(nBytes, MEMTYPE_LOW, 16, "SkinMorph.c", 95);
    pMorphState->aChanged[1] = Circular_MemAllocFunc(nBytes, MEMTYPE_LOW, 16, "SkinMorph.c", 96);
    BitArray_ClearArray(pMorphState->aChanged[0], nMorphs);
    BitArray_ClearArray(pMorphState->aChanged[1], nMorphs);
    pMorphState->aWeights = Circular_MemAllocFunc(nMorphs * sizeof(f32), MEMTYPE_LOW, 16,
                                                   "SkinMorph.c", 100);
    memset(pMorphState->aWeights, 0, nMorphs * sizeof(f32));
    pSkin->pMorph = pMorphState;
}

// Sets a morph target's weight. A new value marks the target changed for both views, so
// SkinMorph_Update blends it again; out of range, or no morph state: nothing.
void SkinMorph_SetTargetWeight(Skin* pSkin, int nMorph, f32 fWeight) {
    SkinMorphState* pMorphState = pSkin->pMorph;

    if (pMorphState == NULL || nMorph < 0 || nMorph >= pMorphState->nMorphs) {
        return;
    }
    if (fWeight != pMorphState->aWeights[nMorph]) {
        pMorphState->aWeights[nMorph] = fWeight;
        BitArray_SetBit(pMorphState->aChanged[0], nMorph);
        BitArray_SetBit(pMorphState->aChanged[1], nMorph);
    }
}

// Blends the morph targets that changed for view nView into the skin's morphed channels (that view's
// override table and memory block, Skin.apOverride and apMemBlock), then clears the view's changed
// bits. SKN_PoseCharacter calls it each frame.
void SkinMorph_Update(Skin* pSkin, int nView) {
    SkinMorphWork* pWork;
    s32 i;
    s32 nEntries;

    if (pSkin->pMorph == NULL) {
        return;
    }
    pWork = SkinMorph_GetWork();
    SkinMorph_SetWorkDesc(pWork, pSkin->pModel->pDesc);
    SkinMorph_SetWorkWeights(pWork, pSkin->pMorph->aWeights, pSkin->pMorph->nMorphs);
    SkinMorph_SetWorkOverrideTable(pWork, pSkin->apOverride[nView]);
    SkinMorph_SetWorkMemBlock(pWork, pSkin->apMemBlock[nView]);
    nEntries = pSkin->pModel->pDesc->nGeoms;
    for (i = 0; i < nEntries; i++) {
        if (SkinMorph_EntryNeedsBlend(pSkin, nView, i)) {
            SkinMorph_BlendEntry(pWork, i);
        }
    }
    SkinMorph_EndWork(pWork);
    BitArray_ClearArray(pSkin->pMorph->aChanged[nView], pSkin->pMorph->nMorphs);
}

// Blends every morph target, at its current weight, into a new override table and memory block for
// the skin's morphed channels (MEMTYPE_HIGH), and gives both: NULL and NULL without a morph state
// or morphed channels. SkinBurn_BurnSkin burns them into the skin; SkinMorph_FreeBlended frees them.
void SkinMorph_CreateBlended(Skin* pSkin, HwsMemBlock** ppBlock, HwsOverrideTable** ppTable) {
    HwsMemBlock* pBlock;
    HwsOverrideTable* pTable;
    SkinMorphWork* pWork;
    SkinDesc* pDesc;
    s32 i;
    s32 nEntries;
    s32 nSize;

    nSize = SkinMorph_GetBlendSize(pSkin);
    *ppBlock = NULL;
    *ppTable = NULL;
    if (pSkin->pMorph == NULL || nSize == 0) {
        return;
    }
    pTable = HwsOverrideTable_CreateHigh(pSkin->pModel->pDesc, 0);
    pBlock = HwsMemBlock_CreateHigh(pSkin->pModel->pDesc, nSize);
    pDesc = pSkin->pModel->pDesc;
    pWork = SkinMorph_GetWork();
    SkinMorph_SetWorkDesc(pWork, pDesc);
    SkinMorph_SetWorkWeights(pWork, pSkin->pMorph->aWeights, pSkin->pMorph->nMorphs);
    SkinMorph_SetWorkOverrideTable(pWork, pTable);
    SkinMorph_SetWorkMemBlock(pWork, pBlock);
    nEntries = pDesc->nGeoms;
    for (i = 0; i < nEntries; i++) {
        SkinMorph_BlendEntry(pWork, i);
    }
    SkinMorph_EndWork(pWork);
    *ppBlock = pBlock;
    *ppTable = pTable;
}

// Frees the memory block and override table SkinMorph_CreateBlended made; pSkin is unused.
void SkinMorph_FreeBlended(Skin* pSkin, HwsMemBlock* pBlock, HwsOverrideTable* pTable) {
    if (pBlock != NULL) {
        HwsMemBlock_Destroy(pBlock);
    }
    if (pTable != NULL) {
        HwsOverrideTable_Destroy(pTable);
    }
}

// Frees the skin's morph state and its arrays, if it has one.
void SkinMorph_Destroy(Skin* pSkin) {
    if (pSkin->pMorph != NULL) {
        Circular_MemFreeFunc(pSkin->pMorph->aWeights);
        Circular_MemFreeFunc(pSkin->pMorph->aChanged[0]);
        Circular_MemFreeFunc(pSkin->pMorph->aChanged[1]);
        Circular_MemFreeFunc(pSkin->pMorph);
        pSkin->pMorph = NULL;
    }
}

// The bytes the skin's morphed channels take (those with SKINCHANNEL_MORPHED): the size of a
// memory block for their blended copies. 0 without a skin or description.
s32 SkinMorph_GetBlendSize(Skin* pSkin) {
    SkinDesc* pDesc;
    SkinChannel* pChannel;
    s32 nSize;
    s32 i;

    if (pSkin == NULL || (pDesc = pSkin->pModel->pDesc) == NULL) {
        return 0;
    }
    nSize = 0;
    for (i = 0; i < pDesc->nOverrideChannels; i++) {
        pChannel = &pDesc->pChannels[i];
        if ((pChannel->uFlags & SKINCHANNEL_MORPHED) == SKINCHANNEL_MORPHED) {
            nSize += pChannel->nSize;
        }
    }
    return nSize;
}

// Marks every morph target changed for both views, so each view's next SkinMorph_Update blends them
// all.
void SkinMorph_UpdateAllTargets(Skin* pSkin) {
    if (pSkin == NULL || pSkin->pMorph == NULL) {
        return;
    }
    BitArray_FillArray(pSkin->pMorph->aChanged[0], pSkin->pMorph->nMorphs);
    BitArray_FillArray(pSkin->pMorph->aChanged[1], pSkin->pMorph->nMorphs);
}
