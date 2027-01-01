// hwsRender_Gc.c: the GameCube skin renderer: a buffer for skinned vertices, sized for one or two
// views, the state (gHwsRenderState) the skin drawing reads, the drawing of a skin description's
// draw entries, and iterators over their meshes.

#include "engine.h"
#include "charstate.h"
#include "golfer.h"
#include "game.h"
#include "gx.h"
#include "core/startup.h"
#include "unsorted/cull.h"
#include "shaderdata.h"
#include "grassshader.h"

static void HwsRender_DrawStrip(SkinMeshRefs* pRefs);
static void HwsRender_SetMeshRefs(SkinMesh* pMesh, SkinMeshRefs* pRefs, u16 nFirstIndex, u16 nIndices);
static void HwsRender_SetMeshDataRefs(SkinMesh* pMesh, void* pData, SkinMeshRefs* pRefs, u16 nFirstIndex,
                                      u16 nIndices);
static SkinMeshRefs* HwsRender_GetMeshRefs(void);
static void HwsRender_GXEnd_Empty(void);
static void HwsRender_GXTexCoord1x16(s32 nIndex);
static void HwsRender_GXNormal1x16(s32 nIndex);
static void HwsRender_GXPosition1x16(s32 nIndex);
static void SkinMeshIter_Next(SkinIter* pIter);
static void SkinEntryIter_Next(SkinIter* pIter);
static void SkinOptionMeshIter_Next(SkinIter* pIter);
static void SkinIter_Init(SkinIter* pIter, void (**ppfnNext)(SkinIter* pIter));
static void SkinIter_Shutdown_Empty(SkinIter* pIter);

// The size in bytes of the skinned vertices' buffer, for one view and for two.
#define HWSRENDER_VERT_BUFFER_SIZE        0x30C00
#define HWSRENDER_SPLIT_VERT_BUFFER_SIZE  0x5DC00

// A skinned vertex there: a position of three floats and a normal of three s8.
#define HWSRENDER_POSITION_SIZE  12
#define HWSRENDER_NORMAL_SIZE    3

// Where a 16-bit index goes to GX after GXBegin.
#define HWSRENDER_GX_FIFO (*(volatile u16*)0xCC008000)

// The step functions of the three iterators (SkinMeshIter_Init, SkinEntryIter_Init,
// SkinOptionMeshIter_Init).
void (*gSkinMeshIterFuncs[1])(SkinIter* pIter) = { SkinMeshIter_Next };
void (*gSkinEntryIterFuncs[1])(SkinIter* pIter) = { SkinEntryIter_Next };
void (*gSkinOptionMeshIterFuncs[2])(SkinIter* pIter) = { SkinOptionMeshIter_Next, NULL };

// The skinned vertices' buffer, filled from the start again when it is full.
void* gpSkinCurrentVerts;       // the vertices last written
u32 gSkinVertBufferSize;
int gbSkinVertsPending;         // the next strip's vertices are still to be skinned
u32 gSkinVertBufferUsed;        // the next free offset in it
void* gpSkinVertBuffer;

f32 gHwsTexMatrix[3][4];        // the texture matrix of a textured pass (HwsRender_DrawEntry)
HwsRenderState gHwsRenderState;

// Whether the grass is drawn with this many players: one view, at most three players (two on course
// 14's hole 11).
u8 HwsRender_IsGrassAllowed(void) {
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

// Whether morph animations play with this many players: at most three on course 14's hole 11.
u8 HwsRender_IsMorphAnimAllowed(void) {
    int nHole = Game_GetCurHoleNum();

    if (Game_GetCourse() == 14 && nHole == 11 && gSession.nNumPlayers > 3) {
        return 0;
    }
    return 1;
}

// Allocates the skinned vertices' buffer: bigger for split screen.
void HwsRender_AllocVertexBuffer(int bSplitScreen) {
    if (!bSplitScreen) {
        gpSkinVertBuffer = Circular_MemAllocFunc(HWSRENDER_VERT_BUFFER_SIZE, MEMTYPE_LOW, 32,
                                                 "hwsRender_Gc.c", 266);
        gSkinVertBufferSize = HWSRENDER_VERT_BUFFER_SIZE;
    } else {
        gpSkinVertBuffer = Circular_MemAllocFunc(HWSRENDER_SPLIT_VERT_BUFFER_SIZE, MEMTYPE_LOW, 32,
                                                 "hwsRender_Gc.c", 271);
        gSkinVertBufferSize = HWSRENDER_SPLIT_VERT_BUFFER_SIZE;
    }
}

void HwsRender_FreeVertexBuffer(void) {
    if (gpSkinVertBuffer != NULL) {
        Circular_MemFreeFunc(gpSkinVertBuffer);
        gpSkinVertBuffer = NULL;
    }
}

// Sets up what drawing a hole's characters and grass needs (GoEntry.c, as the hole starts).
void HwsRender_InitHole(void) {
    if (gSession.nSplitScreen) {
        HwsRender_AllocVertexBuffer(1);
    } else {
        HwsRender_AllocVertexBuffer(0);
    }
    if (HwsRender_IsGrassAllowed()) {
        Grass_CreateTopTexture();
    }
    PostFx_Init();
    if (gSession.nSplitScreen) {
        SKN_Init_Empty(3600);
        return;
    }
    SKN_Init_Empty(1800);
}

// Gives it back at the hole's end.
void HwsRender_ShutdownHole(void) {
    HwsRender_FreeVertexBuffer();
    if (HwsRender_IsGrassAllowed()) {
        Grass_FreeTopTexture();
    }
    PostFx_DeInit();
    SKN_Shutdown();
}

// Draws the description's draw entry nEntry (negative: nothing): its passes, a material each, of
// nDraws strips each (every strip's index ranges follow the last's). A pass without a texture uses
// the vertex color alone; a textured pass after the first is drawn only for a texture that goes
// with the next one (TEXENTRY_PAIRED) or an 8-bit palette one (else the drawing stops), blended
// over the first and with its material's texture scale and offset. A mesh the override table
// replaces is drawn from the table's data.
static void HwsRender_DrawEntry(s32 nEntry) {
    int j;
    SkinDesc* pDesc;
    SkinDrawEntry* pEntry;
    s32* pMaterials;
    SkinMeshRefs* pRefs;
    s16* pCount;
    TexEntry* pTex;
    SkinUVScaleOffset* pUV;
    s32* pMeshRef;
    SkinPassSet* pPasses;
    s16* pFirstIndexes;
    s32 nOverrides;
    void** apOverride;
    int nPasses;
    int nMeshes;
    int nDraw;
    int nDraws;
    int nPass;
    int nMesh;
    int i;
    s16 aNextIndexes[16];       // per mesh of the pass: where its next strip's indices start
    f32 mScale[3][4];
    f32 mTrans[3][4];
    HwsRenderState* pState = &gHwsRenderState;

    if (nEntry < 0) {
        return;
    }
    pDesc = pState->pDesc;
    pEntry = &pDesc->pDrawEntries[nEntry];
    pMaterials = &pDesc->pMaterialRefs[pEntry->nFirstMaterialRef];
    pPasses = &pDesc->pPassSets[pEntry->nPassSet];
    pFirstIndexes = &pDesc->pFirstIndexes[pEntry->nFirstIndexStart];
    nDraws = pEntry->nDraws;
    nPasses = pPasses->nPasses;
    nOverrides = (pState->pOverride != NULL) ? pState->pOverride->nMeshes : 0;
    apOverride = (pState->pOverride != NULL) ? pState->pOverride->apMesh : NULL;

    for (nPass = 0; nPass < nPasses; nPass++) {
        nMeshes = pPasses->aPasses[0].nMeshes;
        for (i = 0; i < nMeshes; i++) {
            aNextIndexes[i] = pFirstIndexes[i];
        }
        if (pDesc->pMaterials == NULL) {
            return;
        }
        pTex = pDesc->pMaterials[pMaterials[nPass]].pTex;
        if (pTex == NULL) {
            // The vertex color alone, its alpha doubled.
            GXSetNumTexGens(0);
            GXSetNumTevStages(1);
            GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
            GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
            GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
        } else if (nPass <= 0 || (pTex->uFlags & TEXENTRY_PAIRED) || pTex->nFormat == GX_TF_C8) {
            fn_800738DC(pDesc->pMaterials[pMaterials[nPass]].pBank, pTex, 1);
            GXSetBlendMode(GX_BM_NONE, GX_BL_ZERO, GX_BL_ZERO, GX_LO_CLEAR);
            if ((pTex->uFlags & TEXENTRY_PAIRED) || nPass > 0) {
                // The texture's doubled alpha blends it over what is drawn.
                GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_CPREV);
                GXSetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
                GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA);
                GXSetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
                GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 127);
                GXSetZCompLoc(1);
            }
            pUV = &pDesc->pMaterials[pMaterials[nPass]].uvScaleOffset;
            PSMTXIdentity(gHwsTexMatrix);
            if (nPass > 0) {
                PSMTXScale(mScale, pUV->aScale[0], pUV->aScale[1], 1.0f);
                PSMTXTrans(mTrans, pUV->aOffset[0], pUV->aOffset[1], 1.0f);
            } else {
                PSMTXScale(mScale, 1.0f, 1.0f, 1.0f);
                PSMTXTrans(mTrans, 0.0f, 0.0f, 0.0f);
            }
            PSMTXConcat(mTrans, mScale, gHwsTexMatrix);
            GXLoadTexMtxImm(gHwsTexMatrix, GX_TEXMTX0, GX_MTX2x4);
            GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX0, 0, GX_PTIDENTITY);
        } else {
            return;
        }

        gbSkinVertsPending = 1;
        pCount = &pDesc->pIndexCounts[pEntry->nFirstIndexCount];
        for (nDraw = 0; nDraw < nDraws; nDraw++) {
            pRefs = HwsRender_GetMeshRefs();
            pRefs->fPositionScale = pDesc->fPositionScale;
            pMeshRef = &pDesc->pMeshRefs[pEntry->nFirstMeshRef];
            for (j = 0; j < nMeshes; j++) {
                nMesh = *pMeshRef++;
                if (nMesh >= 0) {
                    if (nMesh < nOverrides && apOverride[nMesh] != NULL) {
                        HwsRender_SetMeshDataRefs(&pDesc->pMeshes[nMesh], apOverride[nMesh], pRefs,
                                                  aNextIndexes[j], *pCount);
                    } else {
                        HwsRender_SetMeshRefs(&pDesc->pMeshes[nMesh], pRefs, aNextIndexes[j], *pCount);
                    }
                }
                aNextIndexes[j] += *pCount;
                pCount++;
            }
            HwsRender_DrawStrip(pRefs);
        }
    }
}

// Draws a triangle strip. When gbSkinVertsPending is set (it is then cleared), its vertices are
// first skinned into the next slice of the buffer (positions as floats, normals as bytes) and set
// up as GX's vertex arrays.
static void HwsRender_DrawStrip(SkinMeshRefs* pRefs) {
    Vec4 vNormalIn;
    Vec4 vPositionIn;
    Vec4 vPositionOut;
    Vec4 vNormalOut;
    s16* pPosition;
    s8* pNormal;
    f32* pPositionOut;
    s8* pNormalOut;
    f32 (*pMatrix)[4];
    u16 nMatrix;
    u32 i;
    f32 (*pMatrices)[4][4];
    u32 uSize;
    f32* pPositions;
    s8* pNormals;
    int n;
    uptr uNormal;
    s32 nVerts;
    s16* pVerts;
    void* pBuffer;
    void* pTexCoords;
    u16* pIndices;
    u16 nIndex;

    if (gbSkinVertsPending) {
        gbSkinVertsPending = 0;
        // In whole 32-byte blocks.
        uSize = pRefs->nVerts * (HWSRENDER_POSITION_SIZE + HWSRENDER_NORMAL_SIZE);
        uSize += 32 - (uSize & 31);
        if (gSkinVertBufferUsed + uSize >= gSkinVertBufferSize) {
            gSkinVertBufferUsed = 0;
        }
        pBuffer = (u8*)gpSkinVertBuffer + gSkinVertBufferUsed;
        gSkinVertBufferUsed += uSize;
        pPositions = pBuffer;
        gpSkinCurrentVerts = pBuffer;
        pPositionOut = pBuffer;
        nVerts = pRefs->nVerts;
        pVerts = (s16*)pRefs->pVerts;
        pMatrices = pRefs->pMatrices;
        pPosition = pVerts;
        // fake match: the address of the normals, which follow the positions, is built as an integer.
        uNormal = (uptr)pVerts;
        uNormal += nVerts * sizeof(SkinVert);
        pNormal = (s8*)uNormal;
        pNormals = (s8*)pBuffer + nVerts * HWSRENDER_POSITION_SIZE;
        pNormalOut = pNormals;
        for (i = 0; i < pRefs->nVerts; pPosition += 4, pNormal += 4, i++) {
            // Each position is x, y, z and the index of its matrix.
            nMatrix = pPosition[3];
            vPositionIn.x = pPosition[0] / 16384.0f;
            vPositionIn.y = pPosition[1] / 16384.0f;
            vPositionIn.z = pPosition[2] / 16384.0f;
            vPositionIn.w = 1.0f;
            vPositionIn.x *= pRefs->fPositionScale;
            vPositionIn.y *= pRefs->fPositionScale;
            vPositionIn.z *= pRefs->fPositionScale;
            vNormalIn.x = pNormal[0] / 64.0f;
            vNormalIn.y = pNormal[1] / 64.0f;
            vNormalIn.z = pNormal[2] / 64.0f;
            vNormalIn.w = 1.0f;
            pMatrix = pMatrices[nMatrix];
            LLMath_mat44fltMultiply(pMatrix, &vPositionIn, &vPositionOut);
            LLMath_mat44fltMultiply33(pMatrix, &vNormalIn.x, &vNormalOut.x);
            pPositionOut[0] = vPositionOut.x;
            pPositionOut[1] = vPositionOut.y;
            pPositionOut[2] = vPositionOut.z;
            pPositionOut += 3;
            pNormalOut[0] = 64.0f * vNormalOut.x;
            pNormalOut[1] = 64.0f * vNormalOut.y;
            pNormalOut[2] = 64.0f * vNormalOut.z;
            pNormalOut += 3;
        }
        DCFlushRange(gpSkinCurrentVerts, uSize);
        pTexCoords = pRefs->pTexCoords;
        GXInvalidateVtxCache();
        GXSetVtxAttrFmt(GX_VTXFMT1, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
        GXSetVtxAttrFmt(GX_VTXFMT1, GX_VA_NRM, GX_NRM_XYZ, GX_S8, 6);
        GXSetVtxAttrFmt(GX_VTXFMT1, GX_VA_TEX0, GX_TEX_ST, GX_S16, 12);
        GXSetArray(GX_VA_POS, pPositions, HWSRENDER_POSITION_SIZE);
        GXSetArray(GX_VA_NRM, pNormals, HWSRENDER_NORMAL_SIZE);
        GXSetArray(GX_VA_TEX0, pTexCoords, 2 * sizeof(s16));
        GXClearVtxDesc();
        GXSetVtxDesc(GX_VA_POS, GX_INDEX16);
        GXSetVtxDesc(GX_VA_NRM, GX_INDEX16);
        GXSetVtxDesc(GX_VA_TEX0, GX_INDEX16);
    }
    pIndices = pRefs->pIndices;
    GXBegin(GX_TRIANGLESTRIP, GX_VTXFMT1, pRefs->nIndices);
    for (n = 0; n < pRefs->nIndices; n++) {
        nIndex = pIndices[n + pRefs->nFirstIndex];
        HwsRender_GXPosition1x16(nIndex);
        HwsRender_GXNormal1x16(nIndex);
        HwsRender_GXTexCoord1x16(nIndex);
    }
    HwsRender_GXEnd_Empty();
}

// HwsRender_SetMeshDataRefs with the mesh's own data.
static void HwsRender_SetMeshRefs(SkinMesh* pMesh, SkinMeshRefs* pRefs, u16 nFirstIndex, u16 nIndices) {
    HwsRender_SetMeshDataRefs(pMesh, pMesh->pData, pRefs, nFirstIndex, nIndices);
}

// Points the part of pRefs that the mesh's flags pick at pData (nothing for an empty mesh); for a
// mesh of indices, the strip is the nIndices from nFirstIndex on.
static void HwsRender_SetMeshDataRefs(SkinMesh* pMesh, void* pData, SkinMeshRefs* pRefs, u16 nFirstIndex,
                                      u16 nIndices) {
    if (pMesh->nCount == 0) {
        return;
    }
    if (pMesh->uFlags & SKINMESH_VERTICES) {
        if (pMesh->uFlags & SKINMESH_POSITIONS) {
            pRefs->nVerts = pMesh->nCount;
            pRefs->pVerts = pData;
            if (pMesh->uFlags & SKINMESH_TEXCOORDS) {
                // The texture coordinates follow the positions (8 bytes each) and the normals
                // (4 bytes each), in the mesh's own data.
                pRefs->pTexCoords = (u8*)pMesh->pData + (pRefs->nVerts * 4 + pRefs->nVerts * 8);
                pRefs->nTexCoords = pMesh->nCount;
            }
        } else if (pMesh->uFlags & SKINMESH_TEXCOORDS) {
            pRefs->nTexCoords = pMesh->nCount;
            pRefs->pTexCoords = pMesh->pData;
        }
    } else if (pMesh->uFlags & SKINMESH_INDICES) {
        pRefs->nFirstIndex = nFirstIndex;
        pRefs->nIndices = nIndices;
        pRefs->pIndices = pData;
    } else if (pMesh->uFlags & SKINMESH_MATRICES) {
        pRefs->nMatrices = pMesh->nCount;
        pRefs->pMatrices = pData;
    }
}

static SkinMeshRefs* HwsRender_GetMeshRefs(void) {
    return gHwsRenderState.meshes.pRefs;
}

// Draws option nOption of variant nVariant of part nPart of the description being drawn (nothing
// when the part or variant does not exist).
void HwsRender_DrawOption(int nPart, int nVariant, int nOption) {
    SkinDesc* pDesc = gHwsRenderState.pDesc;
    int i;
    int nIndex;
    s32 nCount;
    s32 nFirst;

    if (nPart >= pDesc->nParts || nVariant >= pDesc->pParts[nPart].nVariants) {
        return;
    }
    nIndex = nOption + pDesc->pVariants[nVariant + pDesc->pParts[nPart].nFirst].nFirstOption;
    nCount = pDesc->pOptions[nIndex].nEntries;
    nFirst = pDesc->pOptions[nIndex].nFirstEntry;
    for (i = 0; i < nCount; i++) {
        HwsRender_DrawEntry(gHwsRenderState.pDesc->pEntryRefs[nFirst + i]);
    }
}

static void HwsRender_End_Empty(void) {
}

static void HwsRender_ResetState(void) {
    gHwsRenderState.pDesc = NULL;
    gHwsRenderState.nUnread1 = 0;
    gHwsRenderState.pOverride = NULL;
    gHwsRenderState.nUnread2 = 0;
    HwsMeshState_Reset();
}

// Starts drawing a skin. nUnused: the one caller passes 0x400.
void HwsRender_Begin(int nUnused) {
    HwsRender_ResetState();
}

void HwsRender_End(void) {
    HwsRender_End_Empty();
    gHwsRenderState.meshes.nUnread = 0;
}

// The description HwsRender_DrawOption draws from.
void HwsRender_SetDesc(SkinDesc* pDesc) {
    gHwsRenderState.pDesc = pDesc;
}

// The data its meshes are drawn with instead of their own.
void HwsRender_SetOverrideTable(HwsOverrideTable* pTable) {
    gHwsRenderState.pOverride = pTable;
}

// Called after a strip's last vertex.
static void HwsRender_GXEnd_Empty(void) {
}

// A vertex's texture coordinates, normal and position, each by its index in its array.
static void HwsRender_GXTexCoord1x16(s32 nIndex) {
    HWSRENDER_GX_FIFO = nIndex;
}

static void HwsRender_GXNormal1x16(s32 nIndex) {
    HWSRENDER_GX_FIFO = nIndex;
}

static void HwsRender_GXPosition1x16(s32 nIndex) {
    HWSRENDER_GX_FIFO = nIndex;
}

// An iterator in pBuf over the meshes of pArgs's draw entry, at the first. It takes as many steps
// as the entry's passes have meshes.
SkinIter* SkinMeshIter_Init(void* pBuf, SkinIterArgs* pArgs) {
    SkinMeshIter* pIter = pBuf;
    SkinPassSet* pPasses;
    s32 nCount;
    s32 i;

    SkinIter_Init(&pIter->iter, gSkinMeshIterFuncs);
    pIter->pDesc = pArgs->pDesc;
    pIter->pEntry = &pIter->pDesc->pDrawEntries[pArgs->nEntry];
    if (pIter->pEntry->nPassSet >= 0) {
        pPasses = &pIter->pDesc->pPassSets[pIter->pEntry->nPassSet];
        nCount = 0;
        for (i = 0; i < pPasses->nPasses; i++) {
            nCount += pPasses->aPasses[i].nMeshes;
        }
    } else {
        nCount = 1;
    }
    pIter->nCount = nCount;
    pIter->nStep = -1;
    SkinIter_Next(&pIter->iter);
    return &pIter->iter;
}

void SkinMeshIter_Shutdown(SkinIter* pIter) {
    SkinIter_Shutdown_Empty(pIter);
}

// An iterator in pBuf over the draw entries of pArgs's option, at the first.
SkinIter* SkinEntryIter_Init(void* pBuf, SkinIterArgs* pArgs) {
    SkinOptionIter* pIter;

    SkinIter_Init(pBuf, gSkinEntryIterFuncs);
    pIter = pBuf;
    pIter->pDesc = pArgs->pDesc;
    pIter->pOption = &pArgs->pDesc->pOptions[pArgs->nEntry];
    pIter->pMeshIter = NULL;
    pIter->nStep = -1;
    SkinIter_Next(&pIter->iter);
    return &pIter->iter;
}

void SkinEntryIter_Shutdown(SkinIter* pIter) {
    SkinIter_Shutdown_Empty(pIter);
}

// An iterator in pBuf over every mesh of those draw entries.
SkinIter* SkinOptionMeshIter_Init(void* pBuf, SkinIterArgs* pArgs) {
    SkinOptionIter* pIter;

    SkinIter_Init(pBuf, gSkinOptionMeshIterFuncs);
    pIter = pBuf;
    pIter->pDesc = pArgs->pDesc;
    pIter->pOption = &pArgs->pDesc->pOptions[pArgs->nEntry];
    pIter->pMeshIter = NULL;
    pIter->nStep = -1;
    SkinIter_Next(&pIter->iter);
    return &pIter->iter;
}

void SkinOptionMeshIter_Shutdown(SkinIter* pIter) {
    SkinIter_Shutdown_Empty(pIter);
}

// Steps to the draw entry's next mesh, past the empty places (-1).
static void SkinMeshIter_Next(SkinIter* pIter) {
    SkinMeshIter* p = (pIter->ppfnNext == gSkinMeshIterFuncs) ? (SkinMeshIter*)pIter : NULL;

    do {
        p->nStep++;
        p->iter.bValid = p->nStep < p->nCount;
        if (!p->iter.bValid) {
            return;
        }
        p->iter.nCur = p->pDesc->pMeshRefs[p->pEntry->nFirstMeshRef + p->nStep];
        if (p->iter.nCur >= 0) {
            p->iter.pCur = &p->pDesc->pMeshes[p->iter.nCur];
        }
    } while (p->iter.nCur < 0);
}

// Steps to the option's next draw entry, past the empty places (-1). pCur is that entry, not a mesh
// (the callers know which iterator they made).
static void SkinEntryIter_Next(SkinIter* pIter) {
    SkinOptionIter* p = (pIter->ppfnNext == gSkinEntryIterFuncs) ? (SkinOptionIter*)pIter : NULL;

    do {
        p->nStep++;
        p->iter.bValid = p->nStep < p->pOption->nEntries;
        if (p->iter.bValid) {
            p->iter.nCur = p->pDesc->pEntryRefs[p->pOption->nFirstEntry + p->nStep];
            p->iter.pCur = (SkinMesh*)&p->pDesc->pDrawEntries[p->iter.nCur];
            if (p->iter.nCur >= 0) {
                return;
            }
        }
    } while (p->iter.bValid && p->iter.nCur < 0);
}

// Steps to the current draw entry's next mesh, else to the first of the option's next entry that
// has any.
static void SkinOptionMeshIter_Next(SkinIter* pIter) {
    SkinOptionIter* p = (pIter->ppfnNext == gSkinOptionMeshIterFuncs) ? (SkinOptionIter*)pIter : NULL;
    SkinIterArgs args;

    if (p->pMeshIter != NULL) {
        SkinIter_Next(p->pMeshIter);
        if (!SkinIter_IsValid(p->pMeshIter)) {
            SkinMeshIter_Shutdown(p->pMeshIter);
            p->pMeshIter = NULL;
        }
    }
    while (p->pMeshIter == NULL) {
        p->nStep++;
        if (p->nStep >= p->pOption->nEntries) {
            break;
        }
        args.pDesc = p->pDesc;
        args.nEntry = p->pDesc->pEntryRefs[p->pOption->nFirstEntry + p->nStep];
        if (args.nEntry >= 0) {
            p->pMeshIter = SkinMeshIter_Init(&p->meshIter, &args);
            if (!SkinIter_IsValid(p->pMeshIter)) {
                SkinMeshIter_Shutdown(p->pMeshIter);
                p->pMeshIter = NULL;
            }
        }
    }
    p->iter.bValid = p->pMeshIter != NULL;
    if (p->pMeshIter != NULL) {
        p->iter.pCur = SkinIter_GetMesh(p->pMeshIter);
        p->iter.nCur = SkinIter_GetIndex(p->pMeshIter);
    }
}

static void SkinIter_Init(SkinIter* pIter, void (**ppfnNext)(SkinIter* pIter)) {
    pIter->ppfnNext = ppfnNext;
}

static void SkinIter_Shutdown_Empty(SkinIter* pIter) {
}
