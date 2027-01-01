// hwsRender_Gc.c (EA's name, from its asserts): the GameCube skin renderer: a buffer for skinned
// vertices sized for one or two views, the state (gHwsRenderState) the skin drawing reads, the
// drawing of a skin description's entries and iterators over their channels.

#include "engine.h"
#include "charstate.h"
#include "golfer.h"
#include "game.h"
#include "gx.h"
#include "core/startup.h"
#include "unsorted/cull.h"

void SKN_InitModule(int n);                // Skin.c
void fn_80037DD8(void);   // GoPostFx.c
void Grass_CreateTopTexture(void);
void fn_80112B34(void);                 // hwsOverride_Gc.c
void fn_80112DD8(s32 nEntry);
void fn_801132C4(SkinChannelRefs* pRefs);
void fn_8011368C(SkinChannel* pMesh, SkinChannelRefs* pOut, u16 n0, u16 n2);
void fn_801136C4(SkinChannel* pMesh, void* pData, SkinChannelRefs* pOut, u16 n0, u16 n2);
SkinChannelRefs* fn_80113764(void);
void fn_800738DC(TexBank* pBank, TexEntry* pTex, u8 bFirst);  // GoShaderObjectCommon
void fn_80113BCC(SkinIter* pIter);
void fn_80113C70(SkinIter* pIter);
void fn_80113D28(SkinIter* pIter);

// The step functions of the three iterators (fn_80113910, fn_80113A9C, fn_80113B34).
void (*lbl_802817E8[1])(SkinIter* pIter) = { fn_80113BCC };
void (*lbl_802817EC[1])(SkinIter* pIter) = { fn_80113C70 };
void (*lbl_802817F0[2])(SkinIter* pIter) = { fn_80113D28, NULL };

void* lbl_802824F0;                     // the vertices fn_801132C4 last wrote
u32 lbl_802824EC;                       // the buffer's size
int lbl_802824E8;                       // set: fn_801132C4 skins the next channel's vertices again
u32 lbl_802824E4;                       // the next free offset in it (fn_801132C4)
void* lbl_802824E0;                     // the skinned-vertex buffer (fn_80112C64)

// .bss, reverse address order
f32 gHwsTexMtx[3][4];
HwsRenderState gHwsRenderState;

// Whether the grass is on (GoGrass.c; fn_80112D20 makes its texture only then): one view, at most
// three players (two on course 14's hole 11).
u8 fn_80112B80(void) {
    int nHole = Game_GetCurHoleNum();

    if (Game_GetCourse() == 14 && nHole == 11 && gSession.nNumPlayers > 2) {
        return 0;
    }
    if (gSession.nNumPlayers > 3) {
        return 0;
    }
    if (gSession.nSplitScreen) {
        return 0;
    }
    return 1;
}

// The same limit for course 14's hole 11 alone: at most three players.
u8 fn_80112C04(void) {
    int nHole = Game_GetCurHoleNum();

    if (Game_GetCourse() == 14 && nHole == 11 && gSession.nNumPlayers > 3) {
        return 0;
    }
    return 1;
}

// Allocate the skinned-vertex buffer: bigger for split screen.
void fn_80112C64(int bSplit) {
    if (bSplit == 0) {
        lbl_802824E0 = Circular_MemAllocFunc(0x30C00, MEMTYPE_LOW, 32, "hwsRender_Gc.c", 266);
        lbl_802824EC = 0x30C00;
    } else {
        lbl_802824E0 = Circular_MemAllocFunc(0x5DC00, MEMTYPE_LOW, 32, "hwsRender_Gc.c", 271);
        lbl_802824EC = 0x5DC00;
    }
}

// ---- sweep code (not yet cleaned up) ----

void fn_80112CEC(void);
void SKN_CloseModule(void);
void fn_80112DA0(void);

void fn_80112CEC(void) {
    if (lbl_802824E0 != NULL) {
        Circular_MemFreeFunc(lbl_802824E0);
        lbl_802824E0 = NULL;
    }
}

// ---- end of sweep code ----

void fn_80112D20(void) {
    if (gSession.nSplitScreen) {
        fn_80112C64(1);
    } else {
        fn_80112C64(0);
    }
    if (fn_80112B80()) {
        Grass_CreateTopTexture();
    }
    fn_80037DD8();
    if (gSession.nSplitScreen) {
        SKN_InitModule(3600);
        return;
    }
    SKN_InitModule(1800);
}

// ---- sweep code (not yet cleaned up) ----

void fn_80112DA0(void) {
    fn_80112CEC();
    if (fn_80112B80() != 0) {
        Grass_FreeTopTexture();
    }
    fn_80037F80();
    SKN_CloseModule();
}

// ---- end of sweep code ----

// Draw SkinDesc.pGeoms entry nEntry: a pass per material of its SkinPassList, each in nDraws draws of
// its channels (each draw's index ranges follow the last's). A pass without a texture uses the vertex
// colour alone; a textured pass after the first is drawn only for a texture that goes with the next
// one (TexEntry.uFlags bit 0) or kind 9 (else the drawing stops), blended over the first and with its
// material's texture scale and offset. A channel the override table replaces is drawn from the table's
// data.
void fn_80112DD8(s32 nEntry) {
    int j;
    SkinDesc* pDesc;
    SkinGeom* pEntry;
    s32* pMaterials;
    SkinChannelRefs* pRefs;
    s16* pCount;
    TexEntry* pTex;
    f32* pUV;
    s32* pMesh;
    SkinPassList* pPasses;
    s16* pFirst;
    s32 nOverrides;
    void** apOverride;
    int nPasses;
    int nMeshes;
    int nDraw;
    int nDraws;
    int nPass;
    int nMesh;
    int i;
    s16 anFirst[16];            // the size is not known
    f32 mScale[3][4];
    f32 mTrans[3][4];
    HwsRenderState* pState = &gHwsRenderState;

    if (nEntry < 0) {
        return;
    }
    pDesc = pState->pDesc;
    pEntry = &pDesc->pGeoms[nEntry];
    pMaterials = &pDesc->pMaterialIndexes[pEntry->nFirstMaterialIndex];
    pPasses = &pDesc->pPassLists[pEntry->nPassList];
    pFirst = &pDesc->pDrawStarts[pEntry->nFirstDrawStart];
    nDraws = pEntry->nDraws;
    nPasses = pPasses->nPasses;
    nOverrides = (pState->pOverride != NULL) ? pState->pOverride->nChannels : 0;
    apOverride = (pState->pOverride != NULL) ? pState->pOverride->apChannelData : NULL;

    for (nPass = 0; nPass < nPasses; nPass++) {
        nMeshes = pPasses->aPasses[0].nChannels;
        for (i = 0; i < nMeshes; i++) {
            anFirst[i] = pFirst[i];
        }
        if (pDesc->pMaterials == NULL) {
            return;
        }
        pTex = pDesc->pMaterials[pMaterials[nPass]].pTex;
        if (pTex == NULL) {
            // No texture: the vertex colour alone.
            GXSetNumTexGens(0);
            GXSetNumTevStages(1);
            GXSetTevOrder(0, 0xFF, 0xFF, 4);
            GXSetTevColorIn(0, 15, 15, 15, 10);
            GXSetTevColorOp(0, 0, 0, 0, 1, 0);
            GXSetTevAlphaIn(0, 7, 7, 7, 5);
            GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
        } else if (nPass <= 0 || (pTex->uFlags & 1) || pTex->nFormat == 9) {
            fn_800738DC(pDesc->pMaterials[pMaterials[nPass]].pBank, pTex, 1);
            GXSetBlendMode(0, 0, 0, 0);
            if ((pTex->uFlags & 1) || nPass > 0) {
                GXSetTevColorIn(1, 15, 15, 15, 0);
                GXSetTevColorOp(1, 0, 0, 0, 1, 0);
                GXSetTevAlphaIn(1, 7, 7, 7, 4);
                GXSetTevAlphaOp(1, 0, 0, 1, 1, 0);
                GXSetBlendMode(1, 4, 5, 0);
                GXSetAlphaCompare(7, 0, 0, 7, 0x7F);
                GXSetZCompLoc(1);
            }
            pUV = pDesc->pMaterials[pMaterials[nPass]].uvScaleOffset.aScalesAndOffsets;
            PSMTXIdentity(gHwsTexMtx);
            if (nPass > 0) {
                PSMTXScale(mScale, pUV[0], pUV[1], 1.0f);
                PSMTXTrans(mTrans, pUV[2], pUV[3], 1.0f);
            } else {
                PSMTXScale(mScale, 1.0f, 1.0f, 1.0f);
                PSMTXTrans(mTrans, 0.0f, 0.0f, 0.0f);
            }
            PSMTXConcat(mTrans, mScale, gHwsTexMtx);
            GXLoadTexMtxImm(gHwsTexMtx, 30, 1);
            GXSetTexCoordGen2(0, 1, 4, 30, 0, 125);
        } else {
            return;
        }

        lbl_802824E8 = 1;
        pCount = &pDesc->pDrawCounts[pEntry->nFirstDrawCount];
        for (nDraw = 0; nDraw < nDraws; nDraw++) {
            pRefs = fn_80113764();
            pRefs->fPosScale = pDesc->fPosScale;
            pMesh = &pDesc->pChannelIndexes[pEntry->nFirstChannelIndex];
            for (j = 0; j < nMeshes; j++) {
                nMesh = *pMesh++;
                if (nMesh >= 0) {
                    if (nMesh < nOverrides && apOverride[nMesh] != NULL) {
                        fn_801136C4(&pDesc->pChannels[nMesh], apOverride[nMesh], pRefs, anFirst[j], *pCount);
                    } else {
                        fn_8011368C(&pDesc->pChannels[nMesh], pRefs, anFirst[j], *pCount);
                    }
                }
                anFirst[j] += *pCount;
                pCount++;
            }
            fn_801132C4(pRefs);
        }
    }
}

// ---- sweep code (not yet cleaned up) ----

void fn_80113840(void);
void fn_80113844(void);
void fn_8011387C(void);
void fn_8011389C(void);
void fn_801138D8(HwsOverrideTable* pTable);
void fn_801138E8(void);
void fn_801138EC(s32 p0);
void fn_801138F8(s32 p0);
void fn_80113904(s32 p0);
void fn_80113B14(SkinIter* pIter);
void fn_80113E54(SkinIter* pIter, void (**ppfnNext)(SkinIter* pIter));
void fn_80113E5C(SkinIter* pIter);

// ---- end of sweep code ----

// Draw a channel's triangle strip. When lbl_802824E8 is set (it is then cleared), its vertices are
// first skinned into the next slice of the lbl_802824E0 ring buffer (positions as floats, normals as
// bytes) and set up as GX's vertex arrays.
void fn_801132C4(SkinChannelRefs* pRefs) {
    Vec4 vNormalIn;
    Vec4 vPosIn;
    Vec4 vPosOut;
    Vec4 vNormalOut;
    s16* pPos;
    s8* pNormal;
    f32* pPosOut;
    s8* pNormalOut;
    f32 (*pMatrix)[4];
    u16 nMatrix;
    u32 i;
    f32 (*pMatrices)[4][4];
    u32 uSize;
    f32* pPosBuf;
    s8* pNormalBuf;
    int n;
    uptr uNormal;
    s32 n10;
    s16* pVerts;
    void* pBuf;
    void* pTexCoords;
    u16* pIndices;
    u16 nIndex;

    if (lbl_802824E8 != 0) {
        lbl_802824E8 = 0;
        // Room for n10 positions (12 bytes) and normals (3 bytes), in whole 32-byte blocks.
        uSize = pRefs->nVerts * 15;
        uSize += 32 - (uSize & 31);
        if (lbl_802824E4 + uSize >= lbl_802824EC) {
            lbl_802824E4 = 0;
        }
        pBuf = (u8*)lbl_802824E0 + lbl_802824E4;
        lbl_802824E4 += uSize;
        pPosBuf = pBuf;
        lbl_802824F0 = pBuf;
        pPosOut = pBuf;
        n10 = pRefs->nVerts;
        pVerts = pRefs->pVerts;
        pMatrices = pRefs->pMatrices;
        pPos = pVerts;
        // fake match: the normals' address (pVerts + n10 * 4 s16s) built as an integer gives EA's
        // code
        uNormal = (uptr)pVerts;
        uNormal += n10 * 8;
        pNormal = (s8*)uNormal;
        pNormalBuf = (s8*)pBuf + n10 * 12;
        pNormalOut = pNormalBuf;
        for (i = 0; i < pRefs->nVerts; pPos += 4, pNormal += 4, i++) {
            // Each position is x, y, z and the index of its matrix.
            nMatrix = pPos[3];
            vPosIn.x = pPos[0] / 16384.0f;
            vPosIn.y = pPos[1] / 16384.0f;
            vPosIn.z = pPos[2] / 16384.0f;
            vPosIn.w = 1.0f;
            vPosIn.x *= pRefs->fPosScale;
            vPosIn.y *= pRefs->fPosScale;
            vPosIn.z *= pRefs->fPosScale;
            vNormalIn.x = pNormal[0] / 64.0f;
            vNormalIn.y = pNormal[1] / 64.0f;
            vNormalIn.z = pNormal[2] / 64.0f;
            vNormalIn.w = 1.0f;
            pMatrix = pMatrices[nMatrix];
            LLMath_mat44fltMultiply(pMatrix, &vPosIn, &vPosOut);
            LLMath_mat44fltMultiply33(pMatrix, &vNormalIn.x, &vNormalOut.x);
            pPosOut[0] = vPosOut.x;
            pPosOut[1] = vPosOut.y;
            pPosOut[2] = vPosOut.z;
            pPosOut += 3;
            pNormalOut[0] = 64.0f * vNormalOut.x;
            pNormalOut[1] = 64.0f * vNormalOut.y;
            pNormalOut[2] = 64.0f * vNormalOut.z;
            pNormalOut += 3;
        }
        DCFlushRange(lbl_802824F0, uSize);
        pTexCoords = pRefs->pTexCoords;
        GXInvalidateVtxCache();
        GXSetVtxAttrFmt(1, GX_VA_POS, 1, 4, 0); // positions: xyz floats
        GXSetVtxAttrFmt(1, 10, 0, 1, 6);        // normals: s8, 6 fraction bits
        GXSetVtxAttrFmt(1, 13, 1, 3, 12);       // texture coordinates: s16 pairs, 12 fraction bits
        GXSetArray(GX_VA_POS, pPosBuf, 12);
        GXSetArray(10, pNormalBuf, 3);
        GXSetArray(13, pTexCoords, 4);
        GXClearVtxDesc();
        GXSetVtxDesc(GX_VA_POS, 3);             // all three by 16-bit index
        GXSetVtxDesc(10, 3);
        GXSetVtxDesc(13, 3);
    }
    pIndices = pRefs->pIndexes;
    GXBegin(0x98, 1, pRefs->nIndexes);                // a triangle strip
    for (n = 0; n < pRefs->nIndexes; n++) {
        nIndex = pIndices[n + pRefs->nFirstIndex];
        fn_80113904(nIndex);
        fn_801138F8(nIndex);
        fn_801138EC(nIndex);
    }
    fn_801138E8();
}

// fn_801136C4 with the channel's own data.
void fn_8011368C(SkinChannel* pMesh, SkinChannelRefs* pOut, u16 n0, u16 n2) {
    fn_801136C4(pMesh, pMesh->pData, pOut, n0, n2);
}

// Point pOut at pData by the channel's flags (nothing for an empty channel).
void fn_801136C4(SkinChannel* pMesh, void* pData, SkinChannelRefs* pOut, u16 n0, u16 n2) {
    if (pMesh->nItems == 0) {
        return;
    }
    if (pMesh->uFlags & 1) {
        if (pMesh->uFlags & 0x10) {
            pOut->nVerts = pMesh->nItems;
            pOut->pVerts = pData;
            if (pMesh->uFlags & 0x40) {
                // The texture coordinates follow the nVerts positions (8 bytes each) and
                // nVerts normals (4 bytes each), in the channel's own data.
                pOut->pTexCoords = (u8*)pMesh->pData + (pOut->nVerts * 4 + pOut->nVerts * 8);
                pOut->nUnreadTexCoords = pMesh->nItems;
            }
        } else if (pMesh->uFlags & 0x40) {
            pOut->nUnreadTexCoords = pMesh->nItems;
            pOut->pTexCoords = pMesh->pData;
        }
    } else if (pMesh->uFlags & 2) {
        pOut->nFirstIndex = n0;
        pOut->nIndexes = n2;
        pOut->pIndexes = pData;
    } else if (pMesh->uFlags & 0x200000) {
        pOut->nUnreadMatrices = pMesh->nItems;
        pOut->pMatrices = pData;
    }
}

// ---- sweep code (not yet cleaned up) ----

SkinChannelRefs* fn_80113764(void) {
    return gHwsRenderState.draw.pRefs;
}

// ---- end of sweep code ----

// fn_80112DD8 on each SkinDesc.pGeomIndexes entry of option nOption of variant nVariant of part nPart
// of the description being drawn (nothing when the part or variant does not exist).
void fn_80113774(int nPart, int nVariant, int nOption) {
    SkinDesc* pDesc = gHwsRenderState.pDesc;
    int i;
    int nIndex;
    s32 nCount;
    s32 nFirst;

    if (nPart >= pDesc->nParts || nVariant >= pDesc->pParts[nPart].nVariants) {
        return;
    }
    nIndex = nOption + pDesc->pVariants[nVariant + pDesc->pParts[nPart].nFirst].nFirstOption;
    nCount = pDesc->pOptions[nIndex].nGeoms;
    nFirst = pDesc->pOptions[nIndex].nFirstGeomIndex;
    for (i = 0; i < nCount; i++) {
        fn_80112DD8(gHwsRenderState.pDesc->pGeomIndexes[nFirst + i]);
    }
}

// ---- sweep code (not yet cleaned up) ----

void fn_80113840(void) {
}

// ---- end of sweep code ----

// Clear the renderer's state.
void fn_80113844(void) {
    gHwsRenderState.pDesc = NULL;
    gHwsRenderState.nUnread1 = 0;
    gHwsRenderState.pOverride = NULL;
    gHwsRenderState.nUnread2 = 0;
    fn_80112B34();
}

// ---- sweep code (not yet cleaned up) ----

void fn_8011387C(void) {
    fn_80113844();
}

void fn_8011389C(void) {
    fn_80113840();
    gHwsRenderState.draw.nUnread = 0;
}

// ---- end of sweep code ----

void fn_801138CC(SkinDesc* pDesc) {
    gHwsRenderState.pDesc = pDesc;
}

// ---- sweep code (not yet cleaned up) ----

// Make pTable the current channel overrides.
void fn_801138D8(HwsOverrideTable* pTable) {
    gHwsRenderState.pOverride = pTable;
}

void fn_801138E8(void) {
}

void fn_801138EC(s32 p0) {
    *(volatile u16*)0xCC008000 = p0;
}

void fn_801138F8(s32 p0) {
    *(volatile u16*)0xCC008000 = p0;
}

void fn_80113904(s32 p0) {
    *(volatile u16*)0xCC008000 = p0;
}

// ---- end of sweep code ----

// An iterator in pBuf over the SkinDesc.pChannels channels of pArgs's SkinDesc.pGeoms entry (first step
// taken). It takes as many steps as the nChannels of the entry's SkinPassList add up to.
SkinIter* fn_80113910(u8* pBuf, SkinIterArgs* pArgs) {
    SkinChannelIter* pIter = (SkinChannelIter*)pBuf;
    SkinPassList* p28;
    s32 nCount;
    s32 i;

    fn_80113E54(&pIter->iter, lbl_802817E8);
    pIter->pDesc = pArgs->pDesc;
    pIter->pEntry = &pIter->pDesc->pGeoms[pArgs->nEntry];
    if (pIter->pEntry->nPassList >= 0) {
        p28 = &pIter->pDesc->pPassLists[pIter->pEntry->nPassList];
        nCount = 0;
        for (i = 0; i < p28->nPasses; i++) {
            nCount += p28->aPasses[i].nChannels;
        }
    } else {
        nCount = 1;
    }
    pIter->nCount = nCount;
    pIter->nStep = -1;
    SkinIter_Next(&pIter->iter);
    return &pIter->iter;
}

// ---- sweep code (not yet cleaned up) ----

void fn_80113A7C(SkinIter* pIter) {
    fn_80113E5C(pIter);
}

// ---- end of sweep code ----

// An iterator in pBuf over the SkinDesc.pGeoms entries (by SkinDesc.pGeomIndexes) of pArgs's
// SkinDesc.pOptions entry (first step taken).
SkinIter* fn_80113A9C(u8* pBuf, SkinIterArgs* pArgs) {
    SkinDescIter* pIter;

    fn_80113E54((SkinIter*)pBuf, lbl_802817EC);
    pIter = (SkinDescIter*)pBuf;
    pIter->pDesc = pArgs->pDesc;
    pIter->pEntry = &pArgs->pDesc->pOptions[pArgs->nEntry];
    pIter->pSub = NULL;
    pIter->nStep = -1;
    SkinIter_Next(&pIter->iter);
    return &pIter->iter;
}

// ---- sweep code (not yet cleaned up) ----

void fn_80113B14(SkinIter* pIter) {
    fn_80113E5C(pIter);
}

// ---- end of sweep code ----

// The same with fn_80113D28 as its step: it goes over every channel of those entries.
SkinIter* fn_80113B34(u8* pBuf, SkinIterArgs* pArgs) {
    SkinDescIter* pIter;

    fn_80113E54((SkinIter*)pBuf, lbl_802817F0);
    pIter = (SkinDescIter*)pBuf;
    pIter->pDesc = pArgs->pDesc;
    pIter->pEntry = &pArgs->pDesc->pOptions[pArgs->nEntry];
    pIter->pSub = NULL;
    pIter->nStep = -1;
    SkinIter_Next(&pIter->iter);
    return &pIter->iter;
}

// ---- sweep code (not yet cleaned up) ----

void fn_80113BAC(SkinIter* pIter) {
    fn_80113E5C(pIter);
}

// ---- end of sweep code ----

// fn_80113910's step: the next of the entry's SkinDesc.pChannelIndexes entries that has a channel.
void fn_80113BCC(SkinIter* pIter) {
    SkinChannelIter* p = (pIter->ppfnNext == lbl_802817E8) ? (SkinChannelIter*)pIter : NULL;

    do {
        p->nStep++;
        p->iter.bValid = p->nStep < p->nCount;
        if (!p->iter.bValid) {
            return;
        }
        p->iter.nCur = p->pDesc->pChannelIndexes[p->pEntry->nFirstChannelIndex + p->nStep];
        if (p->iter.nCur >= 0) {
            p->iter.pCur = &p->pDesc->pChannels[p->iter.nCur];
        }
    } while (p->iter.nCur < 0);
}

// fn_80113A9C's step: the next of the entry's SkinDesc.pGeomIndexes entries that is not -1. Its pCur
// is a SkinDesc.pGeoms entry, not a channel (the callers know which iterator they made).
void fn_80113C70(SkinIter* pIter) {
    SkinDescIter* p = (pIter->ppfnNext == lbl_802817EC) ? (SkinDescIter*)pIter : NULL;

    do {
        p->nStep++;
        p->iter.bValid = p->nStep < p->pEntry->nGeoms;
        if (p->iter.bValid) {
            p->iter.nCur = p->pDesc->pGeomIndexes[p->pEntry->nFirstGeomIndex + p->nStep];
            p->iter.pCur = (SkinChannel*)&p->pDesc->pGeoms[p->iter.nCur];
            if (p->iter.nCur >= 0) {
                return;
            }
        }
    } while (p->iter.bValid && p->iter.nCur < 0);
}

// fn_80113B34's step: the next channel of the current entry's iterator, else of the next entry's
// SkinDesc.pGeoms entry that has any.
void fn_80113D28(SkinIter* pIter) {
    SkinDescIter* p = (pIter->ppfnNext == lbl_802817F0) ? (SkinDescIter*)pIter : NULL;
    SkinIterArgs args;

    if (p->pSub != NULL) {
        SkinIter_Next(p->pSub);
        if (!SkinIter_IsValid(p->pSub)) {
            fn_80113A7C(p->pSub);
            p->pSub = NULL;
        }
    }
    while (p->pSub == NULL) {
        p->nStep++;
        if (p->nStep >= p->pEntry->nGeoms) {
            break;
        }
        args.pDesc = p->pDesc;
        args.nEntry = p->pDesc->pGeomIndexes[p->pEntry->nFirstGeomIndex + p->nStep];
        if (args.nEntry >= 0) {
            p->pSub = fn_80113910((u8*)&p->sub, &args);
            if (!SkinIter_IsValid(p->pSub)) {
                fn_80113A7C(p->pSub);
                p->pSub = NULL;
            }
        }
    }
    p->iter.bValid = p->pSub != NULL;
    if (p->pSub != NULL) {
        p->iter.pCur = SkinIter_GetMesh(p->pSub);
        p->iter.nCur = SkinIter_GetIndex(p->pSub);
    }
}

// ---- sweep code (not yet cleaned up) ----

void fn_80113E54(SkinIter* pIter, void (**ppfnNext)(SkinIter* pIter)) {
    pIter->ppfnNext = ppfnNext;
}

void fn_80113E5C(SkinIter* pIter) {
}

// ---- end of sweep code ----
