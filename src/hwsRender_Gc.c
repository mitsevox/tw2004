// hwsRender_Gc.c: the GameCube skin renderer: a buffer for skinned vertices, sized for one or two
// views, the state (gHwsRenderState) the skin drawing reads, the drawing of a skin description's
// geoms, and iterators over their channels.

#include "engine.h"
#include "charstate.h"
#include "golfer.h"
#include "game.h"
#include "gx.h"
#include "core/startup.h"
#include "unsorted/cull.h"
#include "shaderdata.h"
#include "grassshader.h"

static void HwsRender_DrawStrip(SkinChannelRefs* pRefs);
static void HwsRender_SetChannelRefs(SkinChannel* pChannel, SkinChannelRefs* pRefs, u16 nFirstIndex,
                                     u16 nIndices);
static void HwsRender_SetChannelDataRefs(SkinChannel* pChannel, void* pData, SkinChannelRefs* pRefs,
                                         u16 nFirstIndex, u16 nIndices);
static SkinChannelRefs* HwsRender_GetChannelRefs(void);
static void HwsRender_GXEnd_Empty(void);
static void HwsRender_GXTexCoord1x16(s32 nIndex);
static void HwsRender_GXNormal1x16(s32 nIndex);
static void HwsRender_GXPosition1x16(s32 nIndex);
static void SkinChannelIter_Next(SkinIter* pIter);
static void SkinGeomIter_Next(SkinIter* pIter);
static void SkinOptionChannelIter_Next(SkinIter* pIter);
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

// The step functions of the three iterators (SkinChannelIter_Init, SkinGeomIter_Init,
// SkinOptionChannelIter_Init).
void (*gSkinChannelIterFuncs[1])(SkinIter* pIter) = { SkinChannelIter_Next };
void (*gSkinGeomIterFuncs[1])(SkinIter* pIter) = { SkinGeomIter_Next };
void (*gSkinOptionChannelIterFuncs[2])(SkinIter* pIter) = { SkinOptionChannelIter_Next, NULL };

// The skinned vertices' buffer, filled from the start again when it is full.
void* gpSkinCurrentVerts;       // the vertices last written
u32 gSkinVertBufferSize;
int gbSkinVertsPending;         // the next strip's vertices are still to be skinned
u32 gSkinVertBufferUsed;        // the next free offset in it
void* gpSkinVertBuffer;

f32 gHwsTexMtx[3][4];        // the texture matrix of a textured pass (HwsRender_DrawGeom)
HwsRenderState gHwsRenderState;

// Points the drawing state at its first set of channel pointers and clears the strip in it.
static void HwsRender_ResetDrawState(void) {
    HwsDrawState* pDraw = &gHwsRenderState.draw;

    memset(pDraw, 0, 4);        // aRefs[0].nFirstIndex and nIndexes
    pDraw->pRefs = &pDraw->aRefs[0];
    pDraw->pOtherRefs = &pDraw->aRefs[1];
}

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

// Draws the description's geom nEntry (negative: nothing): its passes, a material each, of
// nDraws strips each (every strip's index ranges follow the last's). A pass without a texture uses
// the vertex color alone; a textured pass after the first is drawn only for a texture that goes
// with the next one (TEXENTRY_PAIRED) or an 8-bit palette one (else the drawing stops), blended
// over the first and with its material's texture scale and offset. A channel the override table
// replaces is drawn from the table's data.
static void HwsRender_DrawGeom(s32 nEntry) {
    int j;
    SkinDesc* pDesc;
    SkinGeom* pEntry;
    s32* pMaterials;
    SkinChannelRefs* pRefs;
    s16* pCount;
    TexEntry* pTex;
    SkinUVTransform* pUV;
    s32* pChannelIndex;
    SkinPassList* pPasses;
    s16* pFirstIndexes;
    s32 nOverrides;
    void** apOverride;
    int nPasses;
    int nChannels;
    int nDraw;
    int nDraws;
    int nPass;
    int nChannel;
    int i;
    s16 aNextIndexes[16];       // per channel of the pass: where its next strip's indices start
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
    pFirstIndexes = &pDesc->pDrawStarts[pEntry->nFirstDrawStart];
    nDraws = pEntry->nDraws;
    nPasses = pPasses->nPasses;
    nOverrides = (pState->pOverride != NULL) ? pState->pOverride->nChannels : 0;
    apOverride = (pState->pOverride != NULL) ? pState->pOverride->apChannelData : NULL;

    for (nPass = 0; nPass < nPasses; nPass++) {
        nChannels = pPasses->aPasses[0].nChannels;
        for (i = 0; i < nChannels; i++) {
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
            ShaderData_SetTexture(pDesc->pMaterials[pMaterials[nPass]].pBank, pTex, 1);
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
            PSMTXIdentity(gHwsTexMtx);
            if (nPass > 0) {
                PSMTXScale(mScale, pUV->aScale[0], pUV->aScale[1], 1.0f);
                PSMTXTrans(mTrans, pUV->aOffset[0], pUV->aOffset[1], 1.0f);
            } else {
                PSMTXScale(mScale, 1.0f, 1.0f, 1.0f);
                PSMTXTrans(mTrans, 0.0f, 0.0f, 0.0f);
            }
            PSMTXConcat(mTrans, mScale, gHwsTexMtx);
            GXLoadTexMtxImm(gHwsTexMtx, GX_TEXMTX0, GX_MTX2x4);
            GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX0, 0, GX_PTIDENTITY);
        } else {
            return;
        }

        gbSkinVertsPending = 1;
        pCount = &pDesc->pDrawCounts[pEntry->nFirstDrawCount];
        for (nDraw = 0; nDraw < nDraws; nDraw++) {
            pRefs = HwsRender_GetChannelRefs();
            pRefs->fPosScale = pDesc->fPosScale;
            pChannelIndex = &pDesc->pChannelIndexes[pEntry->nFirstChannelIndex];
            for (j = 0; j < nChannels; j++) {
                nChannel = *pChannelIndex++;
                if (nChannel >= 0) {
                    if (nChannel < nOverrides && apOverride[nChannel] != NULL) {
                        HwsRender_SetChannelDataRefs(&pDesc->pChannels[nChannel], apOverride[nChannel], pRefs,
                                                     aNextIndexes[j], *pCount);
                    } else {
                        HwsRender_SetChannelRefs(&pDesc->pChannels[nChannel], pRefs, aNextIndexes[j],
                                                     *pCount);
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
static void HwsRender_DrawStrip(SkinChannelRefs* pRefs) {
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
            vPositionIn.x *= pRefs->fPosScale;
            vPositionIn.y *= pRefs->fPosScale;
            vPositionIn.z *= pRefs->fPosScale;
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
    pIndices = pRefs->pIndexes;
    GXBegin(GX_TRIANGLESTRIP, GX_VTXFMT1, pRefs->nIndexes);
    for (n = 0; n < pRefs->nIndexes; n++) {
        nIndex = pIndices[n + pRefs->nFirstIndex];
        HwsRender_GXPosition1x16(nIndex);
        HwsRender_GXNormal1x16(nIndex);
        HwsRender_GXTexCoord1x16(nIndex);
    }
    HwsRender_GXEnd_Empty();
}

// HwsRender_SetChannelDataRefs with the channel's own data.
static void HwsRender_SetChannelRefs(SkinChannel* pChannel, SkinChannelRefs* pRefs, u16 nFirstIndex,
                                     u16 nIndices) {
    HwsRender_SetChannelDataRefs(pChannel, pChannel->pData, pRefs, nFirstIndex, nIndices);
}

// Points the part of pRefs that the channel's flags pick at pData (nothing for an empty channel); for a
// channel of indices, the strip is the nIndexes from nFirstIndex on.
static void HwsRender_SetChannelDataRefs(SkinChannel* pChannel, void* pData, SkinChannelRefs* pRefs,
                                         u16 nFirstIndex, u16 nIndices) {
    if (pChannel->nItems == 0) {
        return;
    }
    if (pChannel->uFlags & SKINCHANNEL_VERTICES) {
        if (pChannel->uFlags & SKINCHANNEL_POSITIONS) {
            pRefs->nVerts = pChannel->nItems;
            pRefs->pVerts = pData;
            if (pChannel->uFlags & SKINCHANNEL_TEXCOORDS) {
                // The texture coordinates follow the positions (8 bytes each) and the normals
                // (4 bytes each), in the channel's own data.
                pRefs->pTexCoords = (u8*)pChannel->pData + (pRefs->nVerts * 4 + pRefs->nVerts * 8);
                pRefs->nUnreadTexCoords = pChannel->nItems;
            }
        } else if (pChannel->uFlags & SKINCHANNEL_TEXCOORDS) {
            pRefs->nUnreadTexCoords = pChannel->nItems;
            pRefs->pTexCoords = pChannel->pData;
        }
    } else if (pChannel->uFlags & SKINCHANNEL_INDICES) {
        pRefs->nFirstIndex = nFirstIndex;
        pRefs->nIndexes = nIndices;
        pRefs->pIndexes = pData;
    } else if (pChannel->uFlags & SKINCHANNEL_MATRICES) {
        pRefs->nUnreadMatrices = pChannel->nItems;
        pRefs->pMatrices = pData;
    }
}

static SkinChannelRefs* HwsRender_GetChannelRefs(void) {
    return gHwsRenderState.draw.pRefs;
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
    nCount = pDesc->pOptions[nIndex].nGeoms;
    nFirst = pDesc->pOptions[nIndex].nFirstGeomIndex;
    for (i = 0; i < nCount; i++) {
        HwsRender_DrawGeom(gHwsRenderState.pDesc->pGeomIndexes[nFirst + i]);
    }
}

static void HwsRender_End_Empty(void) {
}

static void HwsRender_ResetState(void) {
    gHwsRenderState.pDesc = NULL;
    gHwsRenderState.nUnread1 = 0;
    gHwsRenderState.pOverride = NULL;
    gHwsRenderState.nUnread2 = 0;
    HwsRender_ResetDrawState();
}

// Starts drawing a skin. nUnused: the one caller passes 0x400.
void HwsRender_Begin(int nUnused) {
    HwsRender_ResetState();
}

void HwsRender_End(void) {
    HwsRender_End_Empty();
    gHwsRenderState.draw.nUnread = 0;
}

// The description HwsRender_DrawOption draws from.
void HwsRender_SetDesc(SkinDesc* pDesc) {
    gHwsRenderState.pDesc = pDesc;
}

// The data its channels are drawn with instead of their own.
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

// An iterator in pBuf over the channels of pArgs's geom, at the first. It takes as many steps
// as the geom's passes have channels.
SkinIter* SkinChannelIter_Init(void* pBuf, SkinIterArgs* pArgs) {
    SkinChannelIter* pIter = pBuf;
    SkinPassList* pPasses;
    s32 nCount;
    s32 i;

    SkinIter_Init(&pIter->iter, gSkinChannelIterFuncs);
    pIter->pDesc = pArgs->pDesc;
    pIter->pEntry = &pIter->pDesc->pGeoms[pArgs->nEntry];
    if (pIter->pEntry->nPassList >= 0) {
        pPasses = &pIter->pDesc->pPassLists[pIter->pEntry->nPassList];
        nCount = 0;
        for (i = 0; i < pPasses->nPasses; i++) {
            nCount += pPasses->aPasses[i].nChannels;
        }
    } else {
        nCount = 1;
    }
    pIter->nCount = nCount;
    pIter->nStep = -1;
    SkinIter_Next(&pIter->iter);
    return &pIter->iter;
}

void SkinChannelIter_Shutdown(SkinIter* pIter) {
    SkinIter_Shutdown_Empty(pIter);
}

// An iterator in pBuf over the geoms of pArgs's option, at the first.
SkinIter* SkinGeomIter_Init(void* pBuf, SkinIterArgs* pArgs) {
    SkinOptionIter* pIter;

    SkinIter_Init(pBuf, gSkinGeomIterFuncs);
    pIter = pBuf;
    pIter->pDesc = pArgs->pDesc;
    pIter->pOption = &pArgs->pDesc->pOptions[pArgs->nEntry];
    pIter->pChannelIter = NULL;
    pIter->nStep = -1;
    SkinIter_Next(&pIter->iter);
    return &pIter->iter;
}

void SkinGeomIter_Shutdown(SkinIter* pIter) {
    SkinIter_Shutdown_Empty(pIter);
}

// An iterator in pBuf over every channel of those geoms.
SkinIter* SkinOptionChannelIter_Init(void* pBuf, SkinIterArgs* pArgs) {
    SkinOptionIter* pIter;

    SkinIter_Init(pBuf, gSkinOptionChannelIterFuncs);
    pIter = pBuf;
    pIter->pDesc = pArgs->pDesc;
    pIter->pOption = &pArgs->pDesc->pOptions[pArgs->nEntry];
    pIter->pChannelIter = NULL;
    pIter->nStep = -1;
    SkinIter_Next(&pIter->iter);
    return &pIter->iter;
}

void SkinOptionChannelIter_Shutdown(SkinIter* pIter) {
    SkinIter_Shutdown_Empty(pIter);
}

// Steps to the geom's next channel, past the empty places (-1).
static void SkinChannelIter_Next(SkinIter* pIter) {
    SkinChannelIter* p = (pIter->ppfnNext == gSkinChannelIterFuncs) ? (SkinChannelIter*)pIter : NULL;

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

// Steps to the option's next geom, past the empty places (-1). pCur is that geom, not a channel
// (the callers know which iterator they made).
static void SkinGeomIter_Next(SkinIter* pIter) {
    SkinOptionIter* p = (pIter->ppfnNext == gSkinGeomIterFuncs) ? (SkinOptionIter*)pIter : NULL;

    do {
        p->nStep++;
        p->iter.bValid = p->nStep < p->pOption->nGeoms;
        if (p->iter.bValid) {
            p->iter.nCur = p->pDesc->pGeomIndexes[p->pOption->nFirstGeomIndex + p->nStep];
            p->iter.pCur = (SkinChannel*)&p->pDesc->pGeoms[p->iter.nCur];
            if (p->iter.nCur >= 0) {
                return;
            }
        }
    } while (p->iter.bValid && p->iter.nCur < 0);
}

// Steps to the current geom's next channel, else to the first of the option's next geom that
// has any.
static void SkinOptionChannelIter_Next(SkinIter* pIter) {
    SkinOptionIter* p = (pIter->ppfnNext == gSkinOptionChannelIterFuncs) ? (SkinOptionIter*)pIter : NULL;
    SkinIterArgs args;

    if (p->pChannelIter != NULL) {
        SkinIter_Next(p->pChannelIter);
        if (!SkinIter_IsValid(p->pChannelIter)) {
            SkinChannelIter_Shutdown(p->pChannelIter);
            p->pChannelIter = NULL;
        }
    }
    while (p->pChannelIter == NULL) {
        p->nStep++;
        if (p->nStep >= p->pOption->nGeoms) {
            break;
        }
        args.pDesc = p->pDesc;
        args.nEntry = p->pDesc->pGeomIndexes[p->pOption->nFirstGeomIndex + p->nStep];
        if (args.nEntry >= 0) {
            p->pChannelIter = SkinChannelIter_Init(&p->channelIter, &args);
            if (!SkinIter_IsValid(p->pChannelIter)) {
                SkinChannelIter_Shutdown(p->pChannelIter);
                p->pChannelIter = NULL;
            }
        }
    }
    p->iter.bValid = p->pChannelIter != NULL;
    if (p->pChannelIter != NULL) {
        p->iter.pCur = SkinIter_GetChannel(p->pChannelIter);
        p->iter.nCur = SkinIter_GetIndex(p->pChannelIter);
    }
}

static void SkinIter_Init(SkinIter* pIter, void (**ppfnNext)(SkinIter* pIter)) {
    pIter->ppfnNext = ppfnNext;
}

static void SkinIter_Shutdown_Empty(SkinIter* pIter) {
}
