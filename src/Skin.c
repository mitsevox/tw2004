// Skin.c: a character's skinned model. SKN_Create makes a skin from its file (headers byte-swapped
// once in the file, the model and description copied, byte-swapped and their offsets made
// pointers); SKN_AllocRenderData and SKN_FreeRenderData give and take back what posing and drawing
// it needs (single view keeps only the viewed golfer's body skin loaded). SKN_BuildMatrices builds
// its matrices from the character model's. Also here: the animation blend of morph weights
// (SKN_BlendMorphWeights).

#include "game_types.h"
#include "engine.h"
#include "camera.h"
#include "lighting.h"
#include "dynobj.h"
#include "charstate.h"
#include "endian.h"
#include "platform.h"
#include "ball.h"
#include "terrain.h"
#include "shaderdata.h"
#include "game.h"
#include "shaderdata.h"
#include "unsorted/cull.h"

// A buffer SKN_Shutdown frees; nothing allocates it (SKN_Init_Empty is empty).
s32 gSkinFrameBufferSize;       // only ever cleared (by SKN_Shutdown)
s32 gSkinFrameBufferUsed;       // cleared every frame before the characters are posed
void* gpSkinFrameBuffer;

// Blends two SKABLENDFORMAT_MORPHS poses' morph weights into pOut, fWeight of the way from pA to pB
// (an animation blend node): in each of the three blocks, each of the 20 morphs set in either pose
// is blended and set in pOut (one set in only one pose blends with the other's value as it stands);
// then both inputs' bits are cleared.
void SKN_BlendMorphWeights(SkelPose1* pA, SkelPose1* pB, SkelPose1* pOut, f32 fWeight) {
    u32 aBits[4];   // only 20 bits are used; the size is not known
    int i;
    int j;
    SkelPoseBlock* pBlockA;
    SkelPoseBlock* pBlockB;
    SkelPoseBlock* pBlockOut;

    for (i = 0; i < SKELPOSE_NUM_BLOCKS; i++) {
        pBlockA = &pA->aBlocks[i];
        pBlockB = &pB->aBlocks[i];
        pBlockOut = &pOut->aBlocks[i];
        BitArray_MergeArrayWithOr(pBlockA->aBits, pBlockB->aBits, aBits, SKELPOSE_NUM_MORPHS);
        BitArray_CopyArray(aBits, pBlockOut->aBits, SKELPOSE_NUM_MORPHS);
        for (j = 0; j < SKELPOSE_NUM_MORPHS; j++) {
            if (BitArray_TestBit(aBits, j)) {
                pBlockOut->aMorphWeights[j] = fWeight * (pBlockB->aMorphWeights[j] -
                                                         pBlockA->aMorphWeights[j]) +
                                              pBlockA->aMorphWeights[j];
            }
        }
        BitArray_ClearArray(pBlockA->aBits, SKELPOSE_NUM_MORPHS);
        BitArray_ClearArray(pBlockB->aBits, SKELPOSE_NUM_MORPHS);
    }
}

// Byte-swaps nEntries SkinMatrixList entries, in place.
static void SKN_SwapMatrixLists(SkinMatrixList* pEntries, s32 nEntries) {
    SwapField aFields[5] = { { 4, 4 }, { 4, 4 }, { 2, 2 }, { 2, 2 }, { 4, 2 } };
    void* pSrc;
    void* pDst;
    int i;
    SkinMatrixList* pEntry = pEntries;

    for (i = 0; i < nEntries; i++) {
        pSrc = pDst = pEntry;
        ByteSwap_Records(&pSrc, &pDst, aFields, 5, 1);
        pEntry++;
    }
}

// Byte-swaps each of nEntries SkinMatrixList entries' matrix numbers, in place; pMatrixIndexes must
// already be a pointer.
static void SKN_SwapMatrixIndexes(SkinMatrixList* pEntries, s32 nEntries) {
    u8* pData;
    u8* pSrc;
    int i;

    for (i = 0; i < nEntries; i++) {
        pData = (u8*)pEntries->pMatrixIndexes;
        pSrc = pData;
        BYTESWAP_SWAPDATA(&pSrc, pData, pEntries->nMatrices * 4, 4);
        pEntries++;
    }
}

// Byte-swaps nEntries SkinMatrixBlend entries, in place.
static void SKN_SwapMatrixBlends(SkinMatrixBlend* pEntries, s32 nEntries) {
    SwapField aFields[3] = { { 2, 2 }, { 6, 2 }, { 12, 4 } };
    void* pSrc;
    void* pDst;
    int i;
    SkinMatrixBlend* pEntry = pEntries;

    for (i = 0; i < nEntries; i++) {
        pSrc = pDst = pEntry;
        ByteSwap_Records(&pSrc, &pDst, aFields, 3, 1);
        pEntry++;
    }
}

// Called when a hole starts, with 1800, or 3600 in split screen.
void SKN_Init_Empty(int n) {
}

// Frees gpSkinFrameBuffer, when set, and clears it and its two counts.
void SKN_Shutdown(void) {
    if (gpSkinFrameBuffer != NULL) {
        Circular_MemFreeFunc(gpSkinFrameBuffer);
    }
    gpSkinFrameBuffer = NULL;
    gSkinFrameBufferSize = 0;
    gSkinFrameBufferUsed = 0;
}

// Clears gSkinFrameBufferUsed; called each frame before the characters are posed.
void SKN_BeginFrame(void) {
    gSkinFrameBufferUsed = 0;
}

// Makes a model copied from its file usable, once (SKINMODEL_FIXED_UP marks it done): its offsets
// become pointers, its matrix lists and matrix blends are byte-swapped. A model that is not version
// 4 is cleared to an empty version 4 one instead.
static void SKN_FixupModel(SkinModel* pModel) {
    int i;

    if (pModel->uFlags & SKINMODEL_FIXED_UP) {
        return;
    }
    if (pModel->nVersion != SKINMODEL_VERSION) {
        memset(pModel, 0, sizeof(SkinModel));
        pModel->nVersion = SKINMODEL_VERSION;
        pModel->nUnread1 = 0;
        pModel->nUnread2 = pModel->nUnread3 = pModel->nUnread4 = pModel->nUnread5 = -1;
        pModel->nUnread6 = pModel->nUnread7 = -1;
        pModel->nUnread8 = pModel->nUnread9 = -1;
        pModel->uFlags = SKINMODEL_FIXED_UP;
        return;
    }
    if (pModel->pPoses != NULL) {
        pModel->pPoses = (BonePose*)((u8*)pModel + (uptr)pModel->pPoses);
    }
    if (pModel->pUnreadRecord != NULL) {
        pModel->pUnreadRecord = (SkinBlock*)((u8*)pModel + (uptr)pModel->pUnreadRecord);
    }
    if (pModel->pUnreadRecords != NULL) {
        pModel->pUnreadRecords = (SkinBlock*)((u8*)pModel + (uptr)pModel->pUnreadRecords);
    }
    if (pModel->pMatrixLists != NULL) {
        pModel->pMatrixLists = (SkinMatrixList*)((u8*)pModel + (uptr)pModel->pMatrixLists);
    }
    if (pModel->pDesc != NULL) {
        pModel->pDesc = (SkinDesc*)((u8*)pModel + (uptr)pModel->pDesc);
    }
    if (pModel->pMatrixBlends != NULL) {
        pModel->pMatrixBlends = (SkinMatrixBlend*)((u8*)pModel + (uptr)pModel->pMatrixBlends);
    }
    SKN_SwapMatrixLists(pModel->pMatrixLists, pModel->nMatrixLists);
    SKN_SwapMatrixBlends(pModel->pMatrixBlends, pModel->nMatrices);
    for (i = 0; i < pModel->nMatrixLists; i++) {
        if (pModel->pMatrixLists[i].pMatrixIndexes != NULL) {
            pModel->pMatrixLists[i].pMatrixIndexes = (s32*)((u8*)pModel
                                                            + (uptr)pModel->pMatrixLists[i].pMatrixIndexes);
        }
        SKN_SwapMatrixIndexes(pModel->pMatrixLists, pModel->nMatrixLists);
    }
    pModel->uFlags |= SKINMODEL_FIXED_UP;
}

// Builds the skin's matrices for this frame; nothing without its render data. The first
// SkinModel.nBones, one per bone, are the character model's, from nFirst on, each taken nSkip
// further along there (not copied when the skin uses the model's own). Each later one that the
// chosen channels use (its bit in aMatrixBits, SkinPart_UpdateMarks) is a weighted sum of up to three
// others (SkinModel.pMatrixBlends). nView, the character's, is not used.
void SKN_BuildMatrices(Skin* pSkin, TSkeleton* pCharModel, int nSkip, int nFirst, int nView) {
    int j;
    SkinMatrixBlend* pEntry;
    s32 nMatrices;
    f32 (*pDst)[4];
    f32 (*pSrc)[4];
    f32 fWeight;
    int nBones;
    int i;
    int k;
    f32 (*aMtx)[4][4];

    if (pSkin->pModel == NULL) {
        return;
    }
    nMatrices = pSkin->pModel->nMatrices;
    if (!(pSkin->uFlags & SKIN_HAS_RENDER_DATA)) {
        return;
    }
    SkinPart_UpdateMarks(pSkin);
    if (pSkin->pSkinMatrices != pCharModel->pSkinMatrices) {
        Mem_cpy(pSkin->pSkinMatrices[nFirst], pCharModel->pSkinMatrices[nFirst + nSkip],
                (pSkin->pModel->nBones - nFirst) * sizeof(*pSkin->pSkinMatrices));
    }
    aMtx = pSkin->pSkinMatrices;
    for (i = pSkin->pModel->nBones; i < nMatrices; i++) {
        if (BitArray_TestBit(pSkin->aMatrixBits, i)) {
            pEntry = &pSkin->pModel->pMatrixBlends[i];
            nBones = pEntry->nBones;
            memset(aMtx[i], 0, sizeof(aMtx[i]));
            for (j = 0; j < nBones; j++) {
                pDst = aMtx[i];
                fWeight = pEntry->aWeights[j];
                for (k = 0, pSrc = aMtx[pEntry->aBones[j]]; k < 4; k++) {
                    LLMath_AddScale(pDst[k], pSrc[k], fWeight, pDst[k]);
                }
            }
        }
    }
}

// Makes each matrix channel the skin draws (its bit in aMatrixListBits) stand for the skin's matrices, in
// its override table nView; nothing without the table or render data.
void SKN_SetChannelMatrices(Skin* pSkin, int nView) {
    int i;
    s32 nEntries;
    HwsOverrideTable* pTable;

    if (pSkin->apOverride[nView] != NULL && (pSkin->uFlags & SKIN_HAS_RENDER_DATA)) {
        pTable = pSkin->apOverride[nView];
        nEntries = pSkin->pModel->nMatrixLists;
        for (i = 0; i < nEntries; i++) {
            if (BitArray_TestBit(pSkin->aMatrixListBits, i)) {
                HwsOverrideTable_SetChannel(pTable, pSkin->pModel->pMatrixLists[i].nChannel,
                                            pSkin->pSkinMatrices);
            }
        }
    }
}

// Byte-swaps a model file's header (the 0x140-byte SkinModel), in place.
static void SKN_SwapModelHeader(SkinModel* pModel) {
    SwapField aFields[26] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 2, 2 },
                              { 2, 2 }, { 2, 2 }, { 2, 2 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 8, 1 }, { 224, 4 } };
    void* pSrc;
    void* pDst;

    pDst = pSrc = pModel;
    ByteSwap_Records(&pSrc, &pDst, aFields, 26, 1);
}

// Byte-swaps a skin description's header (the 0x120-byte SkinDesc), in place.
static void SKN_SwapDescHeader(SkinDesc* pDesc) {
    SwapField aFields[48] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 100, 4 } };
    void* pSrc;
    void* pDst;

    pDst = pSrc = pDesc;
    ByteSwap_Records(&pSrc, &pDst, aFields, 48, 1);
}

// fake match: written in place, &pDesc->pChannels[nChannel] gives the caller other registers.
static inline SkinChannel* SkinDesc_GetChannel(SkinDesc* pDesc, int nChannel) {
    return &pDesc->pChannels[nChannel];
}

// Byte-swaps a skin description's arrays (its header is SKN_SwapDescHeader's), in place, and turns
// the offsets of its pass lists' and channels' data into pointers. Version 8 descriptions of minor
// version 0 have the old layout of pMaterialEntries (SkinOldMaterialEntry) and are converted to
// minor version 1.
static void SKN_SwapDesc(SkinDesc* pDesc) {
    SwapField aMaterialEntryFields[10] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 2, 2 }, { 2, 2 },
                                           { 4, 4 }, { 4, 4 }, { 8, 4 }, { 8, 4 } };
    SwapField aOldMaterialEntryFields[9] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                                             { 4, 4 }, { 8, 4 }, { 8, 4 } };
    SwapField aMaterialFields[3] = { { 4, 4 }, { 4, 4 }, { 16, 4 } };
    SwapField aPassListFields[5] = { { 4, 4 }, { 4, 4 }, { 8, 1 }, { 4, 4 }, { 4, 4 } };
    SwapField aChannelFields[4] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aGeomFields[12] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aPartFields[3] = { { 8, -8 }, { 4, 4 }, { 4, 4 } };
    SwapField aVariantFields[5] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aSetFields[5] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aSetVariantFields[4] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aSetOptionFields[5] = { { 8, -8 }, { 12, 4 }, { 12, 4 }, { 12, 4 }, { 4, 4 } };
    SwapField aLinkFields[2] = { { 8, -8 }, { 4, 4 } };
    SwapField aBlockFields[3] = { { 64, 4 }, { 12, 4 }, { 4, 4 } };
    SwapField aUVFields[2] = { { 8, 4 }, { 8, 4 } };
    SkinOldMaterialEntry old;
    SkinMaterialEntry* pEntry;
    SkinChannel* pChannel;
    u8* pData;
    int i;
    int j;
    u8* p;
    void* pSrc;
    void* pDst;
    s32 n;

    if (pDesc->nVersion > SKINDESC_VERSION
        || (pDesc->nVersion == SKINDESC_VERSION && pDesc->nMinorVersion == SKINDESC_MINOR_VERSION)) {
        // fake match: this walk alone uses p and j, every other one pData and i.
        p = (u8*)pDesc->pMaterialEntries;
        for (j = 0; j < pDesc->nMaterials; j++) {
            pSrc = pDst = p;
            ByteSwap_Records(&pSrc, &pDst, aMaterialEntryFields, 10, 1);
            p += sizeof(SkinMaterialEntry);
        }
    } else if (pDesc->nVersion == SKINDESC_VERSION && pDesc->nMinorVersion == 0) {
        pData = (u8*)pDesc->pMaterialEntries;
        if (pData != NULL) {
            for (i = 0; i < pDesc->nMaterials; i++) {
                pSrc = pDst = pData;
                ByteSwap_Records(&pSrc, &pDst, aOldMaterialEntryFields, 9, 1);
                pData += sizeof(SkinMaterialEntry);
            }
            for (i = 0; i < pDesc->nMaterials; i++) {
                pEntry = &pDesc->pMaterialEntries[i];
                memcpy(&old, pEntry, sizeof(SkinOldMaterialEntry));
                pEntry->uId = old.uId;
                pEntry->uFlags = old.uFlags;
                pEntry->uUnread1 = old.uUnread1;
                pEntry->uUnread2 = old.uUnread2;
                pEntry->nUnread3 = old.nUnread3;
                pEntry->nUVTransforms = old.nUVTransforms;
                pEntry->nSetOption = -1;
                pEntry->nFirstUVTransform = old.nFirstUVTransform;
                pEntry->uvScaleOffset = old.uvScaleOffset;
            }
            pDesc->nMinorVersion = SKINDESC_MINOR_VERSION;
        }
    }

    pData = (u8*)pDesc->pMaterials;
    if (pData != NULL) {
        for (i = 0; i < pDesc->nMaterials; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aMaterialFields, 3, 1);
            pData += sizeof(SkinMaterial);
        }
    }

    pData = (u8*)pDesc->pMaterialIndexes;
    if (pData != NULL && pDesc->nMaterialIndexes != 0) {
        pSrc = pDst = pData;
        BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nMaterialIndexes * 4, 4);
    }

    pData = (u8*)pDesc->pPassLists;
    if (pData != NULL && pDesc->nPassLists != 0) {
        for (i = 0; i < pDesc->nPassLists; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aPassListFields, 5, 1);
            pData += sizeof(SkinPassList);
        }
        for (i = 0; i < pDesc->nPassLists; i++) {
            if (pDesc->pPassLists[i].pExtraData != NULL) {
                pDesc->pPassLists[i].pExtraData = (u8*)pDesc + (uptr)pDesc->pPassLists[i].pExtraData;
            }
        }
    }

    pData = (u8*)pDesc->pChannels;
    if (pData != NULL && pDesc->nChannels != 0) {
        for (i = 0; i < pDesc->nChannels; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aChannelFields, 4, 1);
            pData += sizeof(SkinChannel);
        }
    }

    // Each channel's data: its layout depends on the channel's flags.
    for (i = 0; i < pDesc->nChannels; i++) {
        if (pDesc->pChannels[i].pData != NULL) {
            pDesc->pChannels[i].pData = (SkinVert*)((u8*)pDesc + (uptr)pDesc->pChannels[i].pData);
        }
        pChannel = SkinDesc_GetChannel(pDesc, i);
        pData = (u8*)pChannel->pData;
        n = pChannel->nItems;
        if (pData == NULL) {
            pChannel->pData = NULL;
        } else if (pChannel->uFlags & (SKINCHANNEL_POSITIONS | 0x20)) {
            pSrc = pDst = pData;
            // fake match: (n * 4) << 1 is n * 8, the positions' size.
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, (n * 4) << 1, 2);
            pData += (n * 4) << 1;
            pSrc = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 4, 1);
            pData += n * 4;
            if (pChannel->uFlags & SKINCHANNEL_VERTEX_NUMBERS) {
                pSrc = pData;
                BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 2, 2);
            } else if (pChannel->uFlags & SKINCHANNEL_TEXCOORDS) {
                pSrc = pData;
                // fake match: n * sizeof(u32) for n * 4.
                BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * sizeof(u32), 2);
            }
        } else if (pChannel->uFlags & SKINCHANNEL_TEXCOORDS) {
            pSrc = pDst = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 4, 2);
        } else if (pChannel->uFlags & (SKINCHANNEL_VERTEX_NUMBERS | 0x808)) {
            pSrc = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 2, 2);
        } else if (pChannel->uFlags & (SKINCHANNEL_MATRICES | SKINCHANNEL_OVERRIDE | 4)) {
            pSrc = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * sizeof(f32[4][4]), 4);
        } else if (pChannel->uFlags & SKINCHANNEL_INDICES) {
            pSrc = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 2, 2);
        }
    }

    pData = (u8*)pDesc->pChannelIndexes;
    if (pData != NULL && pDesc->nChannelIndexes != 0) {
        pSrc = pDst = pData;
        BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nChannelIndexes * 4, 4);
    }

    pData = (u8*)pDesc->pGeoms;
    for (i = 0; i < pDesc->nGeoms; i++) {
        pSrc = pDst = pData;
        ByteSwap_Records(&pSrc, &pDst, aGeomFields, 12, 1);
        pData += sizeof(SkinGeom);
    }

    pData = (u8*)pDesc->pParts;
    if (pData != NULL && pDesc->nParts != 0) {
        for (i = 0; i < pDesc->nParts; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aPartFields, 3, 1);
            pData += sizeof(SkinPartDef);
        }
    }

    pData = (u8*)pDesc->pVariants;
    if (pData != NULL && pDesc->nVariants != 0) {
        for (i = 0; i < pDesc->nVariants; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aVariantFields, 5, 1);
            pData += sizeof(SkinVariant);
        }
    }

    pData = (u8*)pDesc->pOptions;
    if (pData != NULL) {
        if (pDesc->nOptions != 0 && pData != NULL && pDesc->nOptions != 0) {
            pSrc = pDst = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nOptions * sizeof(SkinOption), 4);
        }
    }

    pData = (u8*)pDesc->pLinks;
    if (pData != NULL && pDesc->nLinks != 0) {
        for (i = 0; i < pDesc->nLinks; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aLinkFields, 2, 1);
            pData += sizeof(SkinLink);
        }
    }

    pData = (u8*)pDesc->pGeomIndexes;
    if (pData != NULL && pDesc->nGeomIndexes != 0) {
        pSrc = pDst = pData;
        BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nGeomIndexes * 4, 4);
    }

    pData = (u8*)pDesc->pSets;
    if (pData != NULL && pDesc->nSets != 0) {
        for (i = 0; i < pDesc->nSets; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aSetFields, 5, 1);
            pData += sizeof(SkinSet);
        }
    }

    pData = (u8*)pDesc->pSetVariants;
    if (pData != NULL && pDesc->nSetVariants != 0) {
        for (i = 0; i < pDesc->nSetVariants; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aSetVariantFields, 4, 1);
            pData += sizeof(SkinSetVariant);
        }
    }

    pData = (u8*)pDesc->pSetOptions;
    if (pData != NULL && pDesc->nSetOptions != 0) {
        for (i = 0; i < pDesc->nSetOptions; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aSetOptionFields, 5, 1);
            pData += sizeof(SkinSetOption);
        }
    }

    pData = (u8*)pDesc->pUnreadRecords;
    if (pData != NULL && pDesc->nUnreadRecords != 0) {
        for (i = 0; i < pDesc->nUnreadRecords; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aBlockFields, 3, 1);
            pData += sizeof(SkinBlock);
        }
    }

    pData = (u8*)pDesc->pDrawStarts;
    if (pData != NULL && pDesc->nDrawStarts != 0) {
        pSrc = pDst = pData;
        BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nDrawStarts * 2, 2);
    }

    pData = (u8*)pDesc->pDrawCounts;
    if (pData != NULL && pDesc->nDrawCounts != 0) {
        pSrc = pDst = pData;
        BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nDrawCounts * 2, 2);
    }

    pData = (u8*)pDesc->pUVTransforms;
    if (pData != NULL && pDesc->nUVTransforms != 0) {
        for (i = 0; i < pDesc->nUVTransforms; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aUVFields, 2, 1);
            pData += sizeof(SkinUVTransform);
        }
    }
}

// Byte-swaps the model's bone poses.
static void SKN_SwapBonePoses(BonePose* pBones, s32 nBones) {
    u8* pSrc;

    pSrc = (u8*)pBones;
    BYTESWAP_SWAPDATA(&pSrc, (u8*)pBones, nBones * sizeof(BonePose), 4);
}

// Gives a skin what posing and drawing it needs (SKIN_HAS_RENDER_DATA marks a skin that has it); 0
// when it already had it, else 1: its matrices, the aMatrixBits and aMatrixListBits bit arrays, cleared,
// and with a description the first of its morph memories and override tables. Its choices and all
// its morph targets are marked changed. bInitParts: also call SkinPart_InitSkin_Empty.
s32 SKN_AllocRenderData(Skin* pSkin, u8 bInitParts) {
    SkinModel* pModel;
    SkinDesc* pDesc;
    s32 nSize;

    if (pSkin->uFlags & SKIN_HAS_RENDER_DATA) {
        return 0;
    }
    pModel = pSkin->pModel;
    pDesc = pModel->pDesc;
    pSkin->pSkinMatrices = Circular_MemAllocFunc(pModel->nMatrices * sizeof(*pSkin->pSkinMatrices),
                                                 MEMTYPE_LOW, 0x80,
                                            "Skin.c", 0x500);
    pSkin->aMatrixBits = Circular_MemAllocFunc((pModel->nMatrices + 31) / 32 * 4, MEMTYPE_LOW, 0,
                                                "Skin.c", 0x50C);
    pSkin->aMatrixListBits = Circular_MemAllocFunc((pModel->nMatrixLists + 31) / 32 * 4, MEMTYPE_LOW, 0,
                                              "Skin.c", 0x50D);
    BitArray_ClearArray(pSkin->aMatrixBits, pModel->nMatrices);
    BitArray_ClearArray(pSkin->aMatrixListBits, pModel->nMatrixLists);
    if (pDesc != NULL) {
        SkinPart_GetMaxOptionsSize(pSkin);
        nSize = SkinMorph_GetBlendSize(pSkin);
        if (nSize != 0) {
            pSkin->apMemBlock[0] = HwsMemBlock_CreateLow(pModel->pDesc, nSize);
        }
        pSkin->apOverride[0] = HwsOverrideTable_CreateLow(pModel->pDesc, 0);
        pSkin->uFlags = SKIN_CHOICES_CHANGED;
        if (bInitParts) {
            SkinPart_InitSkin_Empty(pSkin);
        }
    }
    SkinMorph_UpdateAllTargets(pSkin);
    pSkin->uFlags |= SKIN_HAS_RENDER_DATA;
    return 1;
}

// Frees what SKN_AllocRenderData gave the skin, after waiting for the GPU to finish drawing; 0 when
// it had none, else 1. With a description, also the unused memory block and the data the
// description's channels own (SKN_FreeDescChannelData).
s32 SKN_FreeRenderData(Skin* pSkin) {
    SkinModel* pModel;

    if (!(pSkin->uFlags & SKIN_HAS_RENDER_DATA)) {
        return 0;
    }
    DL_vWaitForEndOfDrawing();
    pModel = pSkin->pModel;
    if (pModel != NULL && pModel->pDesc != NULL) {
        HwsMemBlock_Destroy(pSkin->pUnusedMemBlock);
        pSkin->pUnusedMemBlock = NULL;
        HwsMemBlock_Destroy(pSkin->apMemBlock[0]);
        pSkin->apMemBlock[0] = NULL;
        HwsOverrideTable_Destroy(pSkin->apOverride[0]);
        pSkin->apOverride[0] = NULL;
        SKN_FreeDescChannelData(pSkin->pModel->pDesc);
    }
    SkinPart_ShutdownSkin_Empty(pSkin);
    if (pSkin->pSkinMatrices != NULL) {
        Circular_MemFreeFunc(pSkin->pSkinMatrices);
    }
    pSkin->pSkinMatrices = NULL;
    if (pSkin->aMatrixBits != NULL) {
        Circular_MemFreeFunc(pSkin->aMatrixBits);
    }
    pSkin->aMatrixBits = NULL;
    if (pSkin->aMatrixListBits != NULL) {
        Circular_MemFreeFunc(pSkin->aMatrixListBits);
    }
    pSkin->aMatrixListBits = NULL;
    pSkin->uFlags &= ~SKIN_HAS_RENDER_DATA;
    return 1;
}

// Makes a skin from its file (pData: a SkinModel; version 4 carries a SkinDesc at pDesc's offset).
// The file's headers are byte-swapped in place the first time (SKINMODEL_SWAPPED marks it). The
// model and its description are copied into memory of their own (bHighMem: MEMTYPE_HIGH instead of
// MEMTYPE_LOW) and made usable; the pose starts at the model's bone poses; the skin gets its part
// choices, morph state and render data (SKN_AllocRenderData). A choice changes all its copies
// meanwhile (SkinPart_SetChangeAllCopies).
Skin* SKN_Create(u8* pData, u8 bHighMem) {
    SkinModel* pModel;
    Skin* pSkin;
    SkinDesc* pDesc;
    BonePose* pBones;
    s32 nDescSize;
    s32 nSize;
    u8 bSwap;
    int i;
    u8 bOldChangeAll;

    bOldChangeAll = SkinPart_GetChangeAllCopies();
    SkinPart_SetChangeAllCopies(1);
    pSkin = Circular_MemAllocFunc(sizeof(Skin), MEMTYPE_LOW, 0x80, "Skin.c", 0x5C4);
    memset(pSkin, 0, sizeof(Skin));
    pModel = (SkinModel*)pData;     // the file's model, then the copy
    if ((pModel->uFlags & SKINMODEL_SWAPPED) != SKINMODEL_SWAPPED) {
        SKN_SwapModelHeader((SkinModel*)pData);
        bSwap = 1;
        ((SkinModel*)pData)->uFlags |= SKINMODEL_SWAPPED;
    } else {
        bSwap = 0;
    }
    if (pModel->nVersion == SKINMODEL_VERSION) {
        pDesc = pModel->pDesc;
        if (pDesc != NULL) {
            pDesc = (SkinDesc*)((u8*)pModel + (uptr)pDesc);
        }
        if (bSwap) {
            SKN_SwapDescHeader(pDesc);
        }
        nDescSize = (pDesc != NULL) ? pDesc->nSize : 0;
        nSize = pModel->nSize - nDescSize;
    } else {
        nSize = sizeof(SkinModel);
        nDescSize = 0;
    }
    if (bHighMem) {
        pSkin->pModel = Circular_MemAllocFunc(nSize, MEMTYPE_HIGH, 0x80, "Skin.c", 0x5EF);
    } else {
        pSkin->pModel = Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 0x80, "Skin.c", 0x5F3);
    }
    memcpy(pSkin->pModel, pModel, nSize);
    pModel = pSkin->pModel;
    SKN_FixupModel(pModel);
    pModel->nSize = nSize;
    if (nDescSize != 0) {
        if (bHighMem) {
            pModel->pDesc = Circular_MemAllocFunc(nDescSize, MEMTYPE_HIGH, 0x80, "Skin.c", 0x604);
        } else {
            pModel->pDesc = Circular_MemAllocFunc(nDescSize, MEMTYPE_LOW, 0x80, "Skin.c", 0x608);
        }
        memcpy(pModel->pDesc, pDesc, nDescSize);
        SkinPart_FixupDesc(pModel->pDesc);
        SKN_SwapDesc(pModel->pDesc);
    } else {
        pModel->pDesc = NULL;
    }
    pDesc = pModel->pDesc;
    pSkin->bFootPoints = 0;
    pBones = pModel->pPoses;
    SKN_SwapBonePoses(pBones, pModel->nBones);
    BitArray_FillArray(pSkin->pose.aRotBits, SKEL_MAX_BONES);
    BitArray_FillArray(pSkin->pose.aPosBits, SKEL_MAX_BONES);
    BitArray_FillArray(pSkin->pose.aPosBlendBits, SKEL_MAX_BONES);
    BitArray_FillArray(pSkin->pose.aRotBlendBits, SKEL_MAX_BONES);
    for (i = 0; i < pModel->nBones; i++) {
        Quat_Copy(pBones[i].qRot, pSkin->pose.aBones[i].qRot);
        Quat_Copy(pBones[i].vPos, pSkin->pose.aBones[i].vPos);
    }
    pSkin->pWorld2Bone = Circular_MemAllocFunc(pModel->nBones * sizeof(*pSkin->pWorld2Bone), MEMTYPE_LOW,
                                               0x80, "Skin.c", 0x62A);
    if (pDesc != NULL) {
        HwsMaterial_Create(pDesc);
    }
    SkinPart_AllocChoices(pSkin);
    SkinMorph_Create(pSkin);
    SkinPart_SetChangeAllCopies(bOldChangeAll);
    SKN_AllocRenderData(pSkin, 0);
    return pSkin;
}

ScreenCopy gScreenCopy;
ScreenCopy* gpScreenCopy = &gScreenCopy;

// The pose block morph that drives the skin's morph target 0: morphs from here on drive targets 0,
// 1, 2... (SKN_ApplyPoseMorphWeights).
#define SKELPOSE_FIRST_SKIN_MORPH  5

// Once per skin model (SKINMODEL_DEFAULT_POSE): puts its bone poses, each relative to its parent,
// into model space, from bone 1 on, then stores each bone's inverse matrix as its default
// world-to-bone matrix (Skin.pWorld2Bone). A bone's parent is the one pSkeleton's bone of the same
// index has, or, from bone skelOffsetStart on, its bone skelOffset further along (the club skins:
// their bones from SKEL_BONE_IGDRIVER on are that far along in the character's skeleton).
void SKN_InitDefaultPose(Skin* pSkin, TSkeleton* pSkeleton, int skelOffset, int skelOffsetStart) {
    f32 qRot[4];
    f32 vTurned[4];
    f32 mBone[4][4];
    BonePose* pParent;
    int nSkelBone;
    int i;

    if (pSkin->pModel != NULL && !(pSkin->pModel->uFlags & SKINMODEL_DEFAULT_POSE)) {
        pSkin->pModel->uFlags |= SKINMODEL_DEFAULT_POSE;
        for (i = 1; i < pSkin->pModel->nBones; i++) {
            nSkelBone = i;
            if (i >= skelOffsetStart) {
                nSkelBone = i + skelOffset;
            }
            pParent = &pSkin->pModel->pPoses[pSkeleton->pBones[nSkelBone].nParent];
            Quat_RotateVector(pParent->qRot, pSkin->pModel->pPoses[i].vPos, vTurned);
            Quat_Add(pParent->vPos, vTurned, pSkin->pModel->pPoses[i].vPos);
            pSkin->pModel->pPoses[i].vPos[3] = 0.0f;
            Quat_Multiply(pSkin->pModel->pPoses[i].qRot, pParent->qRot, qRot);
            Quat_Copy(qRot, pSkin->pModel->pPoses[i].qRot);
        }
        for (i = 0; i < pSkin->pModel->nBones; i++) {
            Quat_QuatToMatrix(pSkin->pModel->pPoses[i].qRot, mBone);
            Vec4_CopyPoint(pSkin->pModel->pPoses[i].vPos, mBone[3]);
            LLMath_InvertNormalized(mBone, pSkin->pWorld2Bone[i]);
        }
    }
}

// Hands the skin the morph weights set in the first block of a SKABLENDFORMAT_MORPHS pose: each set
// morph from SKELPOSE_FIRST_SKIN_MORPH on becomes the weight of the skin's morph target it drives.
// Then clears all the block's bits. Nothing without a skin.
void SKN_ApplyPoseMorphWeights(Skin* pSkin, TSkeletonState* pPose) {
    SkelPoseBlock* pBlock;
    int i;

    if (pSkin != NULL) {
        pBlock = &((SkelPose1*)pPose)->aBlocks[0];
        for (i = SKELPOSE_FIRST_SKIN_MORPH; i < SKELPOSE_NUM_MORPHS; i++) {
            if (BitArray_TestBit(pBlock->aBits, i)) {
                SkinMorph_SetTargetWeight(pSkin, i - SKELPOSE_FIRST_SKIN_MORPH, pBlock->aMorphWeights[i]);
            }
        }
        BitArray_ClearArray(pBlock->aBits, SKELPOSE_NUM_MORPHS);
    }
}

// Frees a skin: its render data, morph state and part choices, then its model's description (its
// materials first), the model, the default world-to-bone matrices and the skin itself.
void SKN_Free(Skin* pSKN) {
    SkinModel* pModel;

    SKN_FreeRenderData(pSKN);
    SkinMorph_Destroy(pSKN);
    SkinPart_FreeChoices(pSKN);
    pModel = pSKN->pModel;
    if (pModel != NULL) {
        if (pModel->pDesc != NULL) {
            HwsMaterial_Destroy(pModel->pDesc);
            Circular_MemFreeFunc(pSKN->pModel->pDesc);
        }
        Circular_MemFreeFunc(pSKN->pModel);
    }
    if (pSKN->pWorld2Bone != NULL) {
        Circular_MemFreeFunc(pSKN->pWorld2Bone);
    }
    Circular_MemFreeFunc(pSKN);
}

// Frees the data of each of the description's channels that owns it (SKINCHANNEL_OWN_DATA).
void SKN_FreeDescChannelData(SkinDesc* pDesc) {
    int i;

    for (i = 0; i < pDesc->nChannels; i++) {
        if (pDesc->pChannels[i].pData != NULL && (pDesc->pChannels[i].uFlags & SKINCHANNEL_OWN_DATA)) {
            Circular_MemFreeFunc(pDesc->pChannels[i].pData);
        }
    }
}
