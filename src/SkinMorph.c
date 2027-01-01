// SkinMorph.c: a skin's morph targets, which reshape a golfer: each moves some of the skin's vertices
// by offsets, scaled by a weight the body sliders or the animation set. Geoms whose targets' weights
// changed are blended again, into the skin's own copies of their vertices.

#include "game_types.h"
#include "platform.h"
#include "engine.h"
#include "charstate.h"

SkinMorphWork gSkinMorphWork;                       // the area the vertices are blended in
SkinMorphWork* gpSkinMorphWork = &gSkinMorphWork;

// Unpacks nVerts vertices into the work area in 16.16 fixed point: positions (four s16 each: x, y, z
// and the number of the vertex's matrix) and normals (four s8 each).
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

// Packs the work area's first nVerts vertices back into the layout SkinMorph_UnpackVerts reads.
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
// move (s16 each). Each offset's x, y and z are added times fScale, the target's weight times 65536;
// its fourth value is not used.
static void SkinMorph_AddTarget(SkinMorphWork* pWork, void* pTarget, u32 nVerts, f32 fScale) {
    s16* pPos = pTarget;
    int nNormalsSize = nVerts * 4;
    s8* pNrm = (s8*)(pPos + nVerts * 4);
    s16* pIndex = (s16*)(nNormalsSize + (int)pNrm);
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

// Makes the work area's next target the current one, and the current the next.
static void SkinMorph_SwapTargets(SkinMorphWork* pWork) {
    void* pOldTarget = pWork->pCurTarget;

    pWork->pCurTarget = pWork->pNextTarget;
    pWork->pNextTarget = pOldTarget;
}

// Makes a target's channel the work area's next target; gives how many vertices it moves.
static s32 SkinMorph_SetNextTarget(SkinMorphWork* pWork, SkinChannel* pChannel) {
    s32 nVerts = pChannel->nItems;

    pWork->pNextTarget = pChannel->pData;
    return nVerts;
}

// Unpacks a channel's vertices, positions then normals, into the work area.
static void SkinMorph_LoadChannel(SkinMorphWork* pWork, SkinChannel* pChannel) {
    s32 nVerts = pChannel->nItems;
    SkinVert* aVerts = pChannel->pData;

    pWork->nVerts = nVerts;
    SkinMorph_UnpackVerts(pWork, (s16*)aVerts, (s8*)(aVerts + nVerts), nVerts);
}

// Packs the work area's vertices into aDst as a channel stores them: positions, then normals.
static void SkinMorph_StoreChannel(SkinMorphWork* pWork, SkinVert* aDst) {
    u32 nVerts = pWork->nVerts;

    SkinMorph_PackVerts(pWork, (s16*)aDst, (s8*)(aDst + nVerts), nVerts);
}

// Adds the work area's current target, which moves nVerts vertices, at weight fWeight.
static void SkinMorph_AddCurrentTarget(SkinMorphWork* pWork, s32 nVerts, f32 fWeight) {
    SkinMorph_AddTarget(pWork, pWork->pCurTarget, nVerts, (s32)(65536.0f * fWeight + 0.5f));
}

// The work area, with no description or weights: the caller sets them, and where the blended channels
// go, before blending.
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

static void SkinMorph_SetWorkWeights(SkinMorphWork* pWork, f32* aWeights, s32 nMorphs) {
    pWork->aWeights = aWeights;
    pWork->nMorphs = nMorphs;
}

static void SkinMorph_SetWorkOverrideTable(SkinMorphWork* pWork, HwsOverrideTable* pTable) {
    pWork->pTable = pTable;
}

static void SkinMorph_SetWorkMemBlock(SkinMorphWork* pWork, HwsMemBlock* pBlock) {
    pWork->pBlock = pBlock;
}

// Picks what to add to a geom's morphed channel, number nMorphedChannel of them: each of the
// geom's targets with a weight other than 0 adds its channel of the same number, if it has one. Lists
// them in the work area with their weights; gives how many.
static s32 SkinMorph_PickTargets(SkinMorphWork* pWork, SkinGeom* pGeom, int nMorphedChannel) {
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

    nFirst = pGeom->nFirstMorph;
    pDesc = pWork->pDesc;
    aChannels = pDesc->pChannels;
    aIndexes = pDesc->pChannelIndexes;
    pTarget = &pDesc->pGeoms[pGeom->nFirstMorphGeom];
    nLeft = pWork->nMorphs - nFirst;
    nCount = pGeom->nMorphs;
    if (nCount > nLeft) {
        nCount = nLeft;
    }
    for (i = 0; i < nCount; i++, pTarget++) {
        if (nMorphedChannel < pTarget->nDraws) {
            fWeight = pWork->aWeights[nFirst + i];
            if (fWeight != 0.0f) {
                nChannel = aIndexes[pTarget->nFirstChannelIndex + nMorphedChannel];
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

// Blends a geom's morph targets into its morphed channels (SKINCHANNEL_MORPHED): each is replaced, in
// the work area's override table, by its own vertices plus each target's offsets times its weight.
// Nothing for a geom without morph targets.
static void SkinMorph_BlendGeom(SkinMorphWork* pWork, int nGeom) {
    SkinDesc* pDesc = pWork->pDesc;
    SkinIterArgs args;
    SkinChannelIter iterBuf;
    SkinIter* pIter;
    SkinGeom* pGeom;
    SkinChannel* pChannel;
    s32 nMorphedChannel;
    s32 nPicked;
    SkinVert* aDst;
    s32 i;
    s32 nVerts;
    s32 nNext;

    if (pDesc == NULL || nGeom < 0 || nGeom >= pDesc->nGeoms) {
        return;
    }
    pGeom = &pDesc->pGeoms[nGeom];
    if (!(pGeom->uFlags & SKINGEOM_MORPHED)) {
        return;
    }
    args.pDesc = pDesc;
    args.nEntry = nGeom;
    pIter = SkinChannelIter_Init(&iterBuf, &args);
    nMorphedChannel = 0;
    while (SkinIter_IsValid(pIter)) {
        pChannel = SkinIter_GetChannel(pIter);
        if ((pChannel->uFlags & SKINCHANNEL_MORPHED) == SKINCHANNEL_MORPHED) {
            nPicked = SkinMorph_PickTargets(pWork, pGeom, nMorphedChannel);
            nMorphedChannel++;
            aDst = HwsOverrideTable_AllocChannel(pWork->pBlock, pWork->pTable, SkinIter_GetIndex(pIter), 1);
            if (aDst != NULL) {
                if (nPicked == 0) {
                    memcpy(aDst, pChannel->pData, pChannel->nSize);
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
                    SkinMorph_StoreChannel(pWork, aDst);
                }
            }
        }
        SkinIter_Next(pIter);
    }
}

// Called with the work area when a skin's blend is done.
static void SkinMorph_EndWork_Empty(SkinMorphWork* pWork) {
}

// How many morph targets a skin description has: one more than the highest target number its drawn
// geoms use, 0 for none.
s32 SkinMorph_GetNumTargets(SkinDesc* pDesc) {
    SkinGeom* pGeom;
    s32 nMax;
    s32 i;

    nMax = 0;
    for (i = 0; i < pDesc->nGeoms; i++) {
        pGeom = &pDesc->pGeoms[i];
        if ((pGeom->uFlags & SKINGEOM_MORPHED) && pGeom->nDraws > 0 &&
            pGeom->nFirstMorph + pGeom->nMorphs > nMax) {
            nMax = pGeom->nFirstMorph + pGeom->nMorphs;
        }
    }
    return nMax;
}

// Whether a geom needs blending for the view: one of its morph targets changed since the view's last
// blend and moves at least one vertex.
static u8 SkinMorph_GeomNeedsBlend(Skin* pSkin, int nView, int nGeom) {
    SkinDesc* pDesc;
    SkinGeom* pGeom;
    SkinMorphState* pMorphState;
    s32 i;
    s32 nFirst;
    s32 nCount;
    SkinGeom* pTarget;
    s32 j;
    s32 nChannel;

    pMorphState = pSkin->pMorph;
    pDesc = pSkin->pModel->pDesc;
    pGeom = &pDesc->pGeoms[nGeom];
    if (!(pGeom->uFlags & SKINGEOM_MORPHED)) {
        return 0;
    }
    nFirst = pGeom->nFirstMorph;
    nCount = pGeom->nMorphs;
    for (i = 0; i < nCount; i++) {
        if (BitArray_TestBit(pMorphState->aChanged[nView], nFirst + i)) {
            pTarget = &pDesc->pGeoms[pGeom->nFirstMorphGeom + i];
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

// Gives the skin its morph state if its description has morph targets: every weight 0, none changed.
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

// Sets a morph target's weight; a new value marks it changed for both views. Nothing for a target the
// skin doesn't have.
void SkinMorph_SetTargetWeight(Skin* pSkin, s32 iTarget, f32 fWeight) {
    SkinMorphState* pMorphState = pSkin->pMorph;

    if (pMorphState == NULL || iTarget < 0 || iTarget >= pMorphState->nMorphs) {
        return;
    }
    if (fWeight != pMorphState->aWeights[iTarget]) {
        pMorphState->aWeights[iTarget] = fWeight;
        BitArray_SetBit(pMorphState->aChanged[0], iTarget);
        BitArray_SetBit(pMorphState->aChanged[1], iTarget);
    }
}

// Blends the geoms whose morph targets changed for the view into the view's copies of their channels,
// then marks every target unchanged for it.
void SkinMorph_Update(Skin* pSkin, int nView) {
    SkinMorphWork* pWork;
    s32 i;
    s32 nGeoms;

    if (pSkin->pMorph == NULL) {
        return;
    }
    pWork = SkinMorph_GetWork();
    SkinMorph_SetWorkDesc(pWork, pSkin->pModel->pDesc);
    SkinMorph_SetWorkWeights(pWork, pSkin->pMorph->aWeights, pSkin->pMorph->nMorphs);
    SkinMorph_SetWorkOverrideTable(pWork, pSkin->apOverride[nView]);
    SkinMorph_SetWorkMemBlock(pWork, pSkin->apMemBlock[nView]);
    nGeoms = pSkin->pModel->pDesc->nGeoms;
    for (i = 0; i < nGeoms; i++) {
        if (SkinMorph_GeomNeedsBlend(pSkin, nView, i)) {
            SkinMorph_BlendGeom(pWork, i);
        }
    }
    SkinMorph_EndWork_Empty(pWork);
    BitArray_ClearArray(pSkin->pMorph->aChanged[nView], pSkin->pMorph->nMorphs);
}

// Blends every morph target, at its current weight, into new copies of the skin's morphed channels,
// for SkinBurn_BurnSkin to make part of the skin. Gives their override table and memory block, to be
// freed with SkinMorph_FreeBlended; NULL for both when there is nothing to blend.
void SkinMorph_CreateBlended(Skin* pSkin, HwsMemBlock** ppBlock, HwsOverrideTable** ppTable) {
    HwsMemBlock* pBlock;
    HwsOverrideTable* pTable;
    SkinMorphWork* pWork;
    SkinDesc* pDesc;
    s32 i;
    s32 nGeoms;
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
    nGeoms = pDesc->nGeoms;
    for (i = 0; i < nGeoms; i++) {
        SkinMorph_BlendGeom(pWork, i);
    }
    SkinMorph_EndWork_Empty(pWork);
    *ppBlock = pBlock;
    *ppTable = pTable;
}

// Frees what SkinMorph_CreateBlended made.
void SkinMorph_FreeBlended(Skin* pSkin, HwsMemBlock* pBlock, HwsOverrideTable* pTable) {
    if (pBlock != NULL) {
        HwsMemBlock_Destroy(pBlock);
    }
    if (pTable != NULL) {
        HwsOverrideTable_Destroy(pTable);
    }
}

// Frees the skin's morph state, if it has one.
void SkinMorph_Destroy(Skin* pSkin) {
    if (pSkin->pMorph != NULL) {
        Circular_MemFreeFunc(pSkin->pMorph->aWeights);
        Circular_MemFreeFunc(pSkin->pMorph->aChanged[0]);
        Circular_MemFreeFunc(pSkin->pMorph->aChanged[1]);
        Circular_MemFreeFunc(pSkin->pMorph);
        pSkin->pMorph = NULL;
    }
}

// The bytes blended copies of all the skin's morphed channels take; 0 without a skin or description.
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

// Marks every morph target changed for both views, so each view's next SkinMorph_Update blends them all.
void SkinMorph_UpdateAllTargets(Skin* pSkin) {
    if (pSkin == NULL || pSkin->pMorph == NULL) {
        return;
    }
    BitArray_FillArray(pSkin->pMorph->aChanged[0], pSkin->pMorph->nMorphs);
    BitArray_FillArray(pSkin->pMorph->aChanged[1], pSkin->pMorph->nMorphs);
}
