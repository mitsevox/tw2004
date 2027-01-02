// hwsRender_Gc.c: the GameCube skin renderer. It draws the options a skin's parts show, moving each
// geom's vertices by their matrices into a buffer and drawing them as triangle strips; and it has the
// iterators that go over a skin description's geoms and channels.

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
                                     u16 nIndexes);
static void HwsRender_SetChannelDataRefs(SkinChannel* pChannel, void* pData, SkinChannelRefs* pRefs,
                                         u16 nFirstIndex, u16 nIndexes);
static SkinChannelRefs* HwsRender_GetChannelRefs(void);
static void HwsRender_GXEnd_Empty(void);
static void HwsRender_GXTexCoord1x16(s32 nIndex);
static void HwsRender_GXNormal1x16(s32 nIndex);
static void HwsRender_GXPosition1x16(s32 nIndex);
static void SkinChannelIter_Next(SkinIter* pBase);
static void SkinGeomIter_Next(SkinIter* pBase);
static void SkinOptionChannelIter_Next(SkinIter* pBase);
static void SkinIter_Init(SkinIter* pIter, void (**ppfnNext)(SkinIter* pIter));
static void SkinIter_Shutdown_Empty(SkinIter* pIter);

// The two sizes in bytes of the skinned vertices' buffer.
#define HWSRENDER_VERT_BUFFER_SIZE        0x30C00
#define HWSRENDER_LARGE_VERT_BUFFER_SIZE  0x5DC00

// A skinned vertex there: a position of three floats and a normal of three s8.
#define HWSRENDER_POSITION_SIZE  12
#define HWSRENDER_NORMAL_SIZE    3

// The most channels a draw can use.
#define HWSRENDER_MAX_CHANNELS  16

// Where a 16-bit index goes to GX after GXBegin.
#define HWSRENDER_GX_FIFO (*(volatile u16*)0xCC008000)

// The step functions of the three iterators (SkinChannelIter_Init, SkinGeomIter_Init,
// SkinOptionChannelIter_Init).
void (*gSkinChannelIterFuncs[1])(SkinIter* pIter) = { SkinChannelIter_Next };
void (*gSkinGeomIterFuncs[1])(SkinIter* pIter) = { SkinGeomIter_Next };
void (*gSkinOptionChannelIterFuncs[1])(SkinIter* pIter) = { SkinOptionChannelIter_Next };

// The skinned vertices' buffer, filled from the start again when the next ones don't fit.
void* gpSkinCurrentVerts;       // the vertices last written
u32 gSkinVertBufferSize;
int gbSkinVertsPending;         // the next strip's vertices are still to be skinned
u32 gSkinVertBufferUsed;        // the next free offset in it
void* gpSkinVertBuffer;

f32 gHwsTexMtx[3][4];           // the texture matrix of the textured pass being drawn
HwsRenderState gHwsRenderState; // what the skin drawing reads

// Selects the first set of channel pointers and clears its strip (nFirstIndex and nIndexes); its
// other fields keep what they had.
static void HwsRender_ResetDrawState(void) {
    HwsDrawState* pDraw = &gHwsRenderState.draw;

    memset(pDraw, 0, 4);
    pDraw->pRefs = &pDraw->aRefs[0];
    pDraw->pOtherRefs = &pDraw->aRefs[1];
}

// Whether the hole has grass: only in a single view, with at most three players, or two on Torrey
// Pines' 12th hole.
u8 HwsRender_IsGrassAllowed(void) {
    int nHole = Game_GetCurHoleNum();

    if (Game_GetCourse() == COURSE_TORREY_PINES && nHole == 11 && gSession.nNumPlayers > 2) {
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

// Whether model parts' morph animations play: always, but on Torrey Pines' 12th hole only with at most
// three players.
u8 HwsRender_IsMorphAnimAllowed(void) {
    int nHole = Game_GetCurHoleNum();

    if (Game_GetCourse() == COURSE_TORREY_PINES && nHole == 11 && gSession.nNumPlayers > 3) {
        return 0;
    }
    return 1;
}

// Allocates the skinned vertices' buffer: the large one for split screen and the front end.
void HwsRender_AllocVertexBuffer(int bLarge) {
    if (!bLarge) {
        gpSkinVertBuffer = Circular_MemAllocFunc(HWSRENDER_VERT_BUFFER_SIZE, MEMTYPE_LOW, 32,
                                                 "hwsRender_Gc.c", 266);
        gSkinVertBufferSize = HWSRENDER_VERT_BUFFER_SIZE;
    } else {
        gpSkinVertBuffer = Circular_MemAllocFunc(HWSRENDER_LARGE_VERT_BUFFER_SIZE, MEMTYPE_LOW, 32,
                                                 "hwsRender_Gc.c", 271);
        gSkinVertBufferSize = HWSRENDER_LARGE_VERT_BUFFER_SIZE;
    }
}

void HwsRender_FreeVertexBuffer(void) {
    if (gpSkinVertBuffer != NULL) {
        Circular_MemFreeFunc(gpSkinVertBuffer);
        gpSkinVertBuffer = NULL;
    }
}

// Before a hole is played: allocates the skinned vertices' buffer and, when the hole has grass, the
// grass's top texture, and sets up the screen effects.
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

// Frees the buffers at the hole's end. The round may already be on its next hole, which is then the one
// that decides whether the grass's top texture goes.
void HwsRender_ShutdownHole(void) {
    HwsRender_FreeVertexBuffer();
    if (HwsRender_IsGrassAllowed()) {
        Grass_DestroyTopTexture();
    }
    PostFx_DeInit();
    SKN_Shutdown();
}

// Draws geom nGeom of the description, or nothing when it is negative. Each pass draws all the geom's
// strips with a material of its own; a strip's indices start where the last one's end. Textured passes
// after the first take their material's texture scale and offset, and one whose texture is neither paired
// nor palettized ends the drawing. Channels the override table replaces use its data.
static void HwsRender_DrawGeom(s32 nGeom) {
    int j;
    SkinDesc* pDesc;
    SkinGeom* pGeom;
    s32* pMaterialIndexes;
    SkinChannelRefs* pRefs;
    s16* pCount;
    TX_STextureGroupTexture* pTex;
    SkinUVTransform* pUV;
    s32* pChannelIndex;
    SkinPassList* pPasses;
    s16* pFirstIndexes;
    s32 nOverrides;
    void** apOverrides;
    int nPasses;
    int nChannels;
    int nDraw;
    int nDraws;
    int nPass;
    int nChannel;
    int i;
    s16 aNextIndexes[HWSRENDER_MAX_CHANNELS];   // per channel: where the next strip's indices start
    f32 mScale[3][4];
    f32 mTrans[3][4];
    HwsRenderState* pState = &gHwsRenderState;

    if (nGeom < 0) {
        return;
    }
    pDesc = pState->pDesc;
    pGeom = &pDesc->pGeoms[nGeom];
    pMaterialIndexes = &pDesc->pMaterialIndexes[pGeom->nFirstMaterialIndex];
    pPasses = &pDesc->pPassLists[pGeom->nPassList];
    pFirstIndexes = &pDesc->pDrawStarts[pGeom->nFirstDrawStart];
    nDraws = pGeom->nDraws;
    nPasses = pPasses->nPasses;
    nOverrides = (pState->pOverride != NULL) ? pState->pOverride->nChannels : 0;
    apOverrides = (pState->pOverride != NULL) ? pState->pOverride->apChannelData : NULL;

    for (nPass = 0; nPass < nPasses; nPass++) {
        nChannels = pPasses->aPasses[0].nChannels;
        for (i = 0; i < nChannels; i++) {
            aNextIndexes[i] = pFirstIndexes[i];
        }
        if (pDesc->pMaterials == NULL) {
            return;
        }
        pTex = pDesc->pMaterials[pMaterialIndexes[nPass]].pTex;
        if (pTex == NULL) {
            // The vertex color alone, its alpha doubled.
            GXSetNumTexGens(0);
            GXSetNumTevStages(1);
            GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
            GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
            GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
        } else if (nPass <= 0 || (pTex->uFlags & TX_TEXTURE_PAIRED) || pTex->nFormat == GX_TF_C8) {
            ShaderData_SetTexture(pDesc->pMaterials[pMaterialIndexes[nPass]].pBank, pTex, 1);
            GXSetBlendMode(GX_BM_NONE, GX_BL_ZERO, GX_BL_ZERO, GX_LO_CLEAR);
            if ((pTex->uFlags & TX_TEXTURE_PAIRED) || nPass > 0) {
                // Blended by its alpha over what is already drawn.
                GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_CPREV);
                GXSetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
                GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA);
                GXSetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
                GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 127);
                GXSetZCompLoc(1);
            }
            pUV = &pDesc->pMaterials[pMaterialIndexes[nPass]].uvScaleOffset;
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
        pCount = &pDesc->pDrawCounts[pGeom->nFirstDrawCount];
        for (nDraw = 0; nDraw < nDraws; nDraw++) {
            pRefs = HwsRender_GetChannelRefs();
            pRefs->fPosScale = pDesc->fPosScale;
            pChannelIndex = &pDesc->pChannelIndexes[pGeom->nFirstChannelIndex];
            for (j = 0; j < nChannels; j++) {
                nChannel = *pChannelIndex++;
                if (nChannel >= 0) {
                    if (nChannel < nOverrides && apOverrides[nChannel] != NULL) {
                        HwsRender_SetChannelDataRefs(&pDesc->pChannels[nChannel], apOverrides[nChannel],
                                                     pRefs, aNextIndexes[j], *pCount);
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

// Where a channel's vertices have their normals: after the nVerts positions.
static inline s8* HwsRender_GetNormals(SkinVert* pVerts, s32 nVerts) {
    return (s8*)(pVerts + nVerts);
}

// Draws a triangle strip. The first strip of a pass (gbSkinVertsPending) first moves the geom's
// vertices by their matrices into the next free part of the buffer, positions then normals, and makes
// them GX's vertex arrays; the pass's other strips draw from the same arrays.
static void HwsRender_DrawStrip(SkinChannelRefs* pRefs) {
    Vec4 vNormalIn;
    Vec4 vPositionIn;
    Vec4 vPositionOut;
    Vec4 vNormalOut;
    SkinVert* pPosition;
    s8* pNormal;
    f32* pPositionOut;
    s8* pNormalOut;
    f32 (*pMatrix)[4];
    u16 nMatrix;
    u32 i;
    f32 (*pMatrices)[4][4];
    u32 nBytes;
    f32* pPositions;
    s8* pNormals;
    int n;
    void* pBuffer;
    void* pTexCoords;
    u16* pIndexes;
    u16 nIndex;

    if (gbSkinVertsPending) {
        gbSkinVertsPending = 0;
        // In whole 32-byte blocks.
        nBytes = pRefs->nVerts * (HWSRENDER_POSITION_SIZE + HWSRENDER_NORMAL_SIZE);
        nBytes += 32 - (nBytes & 31);
        if (gSkinVertBufferUsed + nBytes >= gSkinVertBufferSize) {
            gSkinVertBufferUsed = 0;
        }
        pBuffer = (u8*)gpSkinVertBuffer + gSkinVertBufferUsed;
        gSkinVertBufferUsed += nBytes;
        pPositions = pBuffer;
        gpSkinCurrentVerts = pBuffer;
        pPositionOut = pBuffer;
        pMatrices = pRefs->pMatrices;
        pPosition = pRefs->pVerts;
        pNormal = HwsRender_GetNormals(pRefs->pVerts, pRefs->nVerts);
        pNormals = (s8*)pBuffer + pRefs->nVerts * HWSRENDER_POSITION_SIZE;
        pNormalOut = pNormals;
        for (i = 0; i < pRefs->nVerts; pPosition++, pNormal += 4, i++) {
            nMatrix = pPosition->nMatrix;
            vPositionIn.x = pPosition->vPosition[0] / 16384.0f;
            vPositionIn.y = pPosition->vPosition[1] / 16384.0f;
            vPositionIn.z = pPosition->vPosition[2] / 16384.0f;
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
        DCFlushRange(gpSkinCurrentVerts, nBytes);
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
    pIndexes = pRefs->pIndexes;
    GXBegin(GX_TRIANGLESTRIP, GX_VTXFMT1, pRefs->nIndexes);
    for (n = 0; n < pRefs->nIndexes; n++) {
        nIndex = pIndexes[n + pRefs->nFirstIndex];
        HwsRender_GXPosition1x16(nIndex);
        HwsRender_GXNormal1x16(nIndex);
        HwsRender_GXTexCoord1x16(nIndex);
    }
    HwsRender_GXEnd_Empty();
}

// HwsRender_SetChannelDataRefs with the channel's own data.
static void HwsRender_SetChannelRefs(SkinChannel* pChannel, SkinChannelRefs* pRefs, u16 nFirstIndex,
                                     u16 nIndexes) {
    HwsRender_SetChannelDataRefs(pChannel, pChannel->pData, pRefs, nFirstIndex, nIndexes);
}

// Points pRefs at a channel's data pData: its vertices, its indices or its matrices, as its flags say. A
// channel of indices also sets the strip: nIndexes of them from nFirstIndex on. An empty channel changes
// nothing.
static void HwsRender_SetChannelDataRefs(SkinChannel* pChannel, void* pData, SkinChannelRefs* pRefs,
                                         u16 nFirstIndex, u16 nIndexes) {
    if (pChannel->nItems == 0) {
        return;
    }
    if (pChannel->uFlags & SKINCHANNEL_VERTICES) {
        if (pChannel->uFlags & SKINCHANNEL_POSITIONS) {
            pRefs->nVerts = pChannel->nItems;
            pRefs->pVerts = pData;
            if (pChannel->uFlags & SKINCHANNEL_TEXCOORDS) {
                // Always the channel's own, after its positions and its normals (four s8 each).
                pRefs->pTexCoords = (u8*)pChannel->pData
                                    + (pRefs->nVerts * 4 + pRefs->nVerts * sizeof(SkinVert));
                pRefs->nUnreadTexCoords = pChannel->nItems;
            }
        } else if (pChannel->uFlags & SKINCHANNEL_TEXCOORDS) {
            pRefs->nUnreadTexCoords = pChannel->nItems;
            pRefs->pTexCoords = pChannel->pData;
        }
    } else if (pChannel->uFlags & SKINCHANNEL_INDICES) {
        pRefs->nFirstIndex = nFirstIndex;
        pRefs->nIndexes = nIndexes;
        pRefs->pIndexes = pData;
    } else if (pChannel->uFlags & SKINCHANNEL_MATRICES) {
        pRefs->nUnreadMatrices = pChannel->nItems;
        pRefs->pMatrices = pData;
    }
}

static SkinChannelRefs* HwsRender_GetChannelRefs(void) {
    return gHwsRenderState.draw.pRefs;
}

// Draws the geoms of a part's option: option nOption of its variant nVariant. Nothing when the
// description doesn't have the part or the variant.
void HwsRender_DrawOption(int nPart, int nVariant, int nOption) {
    SkinDesc* pDesc = gHwsRenderState.pDesc;
    int i;
    int nOptionIndex;
    s32 nCount;
    s32 nFirst;

    if (nPart >= pDesc->nParts || nVariant >= pDesc->pParts[nPart].nVariants) {
        return;
    }
    nOptionIndex = nOption + pDesc->pVariants[nVariant + pDesc->pParts[nPart].nFirstVariant].nFirstOption;
    nCount = pDesc->pOptions[nOptionIndex].nGeoms;
    nFirst = pDesc->pOptions[nOptionIndex].nFirstGeomIndex;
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

// Starts drawing a skin, with no description or override table set yet.
void HwsRender_Begin(int nUnused) {
    HwsRender_ResetState();
}

void HwsRender_End(void) {
    HwsRender_End_Empty();
    gHwsRenderState.draw.nUnread = 0;
}

// Sets the description HwsRender_DrawOption draws from.
void HwsRender_SetDesc(SkinDesc* pDesc) {
    gHwsRenderState.pDesc = pDesc;
}

// Sets the table of data its channels are drawn with in place of their own; NULL for none.
void HwsRender_SetOverrideTable(HwsOverrideTable* pTable) {
    gHwsRenderState.pOverride = pTable;
}

// Called after a strip's last vertex.
static void HwsRender_GXEnd_Empty(void) {
}

// Each sends one part of a vertex to GX, as its index in the part's array.
static void HwsRender_GXTexCoord1x16(s32 nIndex) {
    HWSRENDER_GX_FIFO = nIndex;
}

static void HwsRender_GXNormal1x16(s32 nIndex) {
    HWSRENDER_GX_FIFO = nIndex;
}

static void HwsRender_GXPosition1x16(s32 nIndex) {
    HWSRENDER_GX_FIFO = nIndex;
}

// Starts an iterator over a geom's channels, at the first one, in the caller's buffer pBuf. The geom
// lists as many channels as its passes have together, or one when it has no pass list.
SkinIter* SkinChannelIter_Init(void* pBuf, SkinIterArgs* pArgs) {
    SkinChannelIter* pIter = pBuf;
    SkinPassList* pPasses;
    s32 nCount;
    s32 i;

    SkinIter_Init(&pIter->iter, gSkinChannelIterFuncs);
    pIter->pDesc = pArgs->pDesc;
    pIter->pGeom = &pIter->pDesc->pGeoms[pArgs->nEntry];
    if (pIter->pGeom->nPassList >= 0) {
        pPasses = &pIter->pDesc->pPassLists[pIter->pGeom->nPassList];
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

// Starts an iterator over an option's geoms, at the first one, in pBuf.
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

// Starts an iterator over the channels of all an option's geoms, at the first one, in pBuf.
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

// Steps to the geom's next channel, past the empty entries (-1).
static void SkinChannelIter_Next(SkinIter* pBase) {
    SkinChannelIter* pIter = (pBase->ppfnNext == gSkinChannelIterFuncs) ? (SkinChannelIter*)pBase : NULL;

    do {
        pIter->nStep++;
        pIter->iter.bValid = pIter->nStep < pIter->nCount;
        if (!pIter->iter.bValid) {
            return;
        }
        pIter->iter.nCur = pIter->pDesc->pChannelIndexes[pIter->pGeom->nFirstChannelIndex + pIter->nStep];
        if (pIter->iter.nCur >= 0) {
            pIter->iter.pCur = &pIter->pDesc->pChannels[pIter->iter.nCur];
        }
    } while (pIter->iter.nCur < 0);
}

// Steps to the option's next geom, past the empty entries (-1).
static void SkinGeomIter_Next(SkinIter* pBase) {
    SkinOptionIter* pIter = (pBase->ppfnNext == gSkinGeomIterFuncs) ? (SkinOptionIter*)pBase : NULL;

    do {
        pIter->nStep++;
        pIter->iter.bValid = pIter->nStep < pIter->pOption->nGeoms;
        if (pIter->iter.bValid) {
            pIter->iter.nCur = pIter->pDesc->pGeomIndexes[pIter->pOption->nFirstGeomIndex + pIter->nStep];
            pIter->iter.pCur = &pIter->pDesc->pGeoms[pIter->iter.nCur];
            if (pIter->iter.nCur >= 0) {
                return;
            }
        }
    } while (pIter->iter.bValid && pIter->iter.nCur < 0);
}

// Steps to the current geom's next channel or, past its last, to the first channel of the option's next
// geom that has any.
static void SkinOptionChannelIter_Next(SkinIter* pBase) {
    SkinOptionIter* pIter = (pBase->ppfnNext == gSkinOptionChannelIterFuncs) ? (SkinOptionIter*)pBase : NULL;
    SkinIterArgs args;

    if (pIter->pChannelIter != NULL) {
        SkinIter_Next(pIter->pChannelIter);
        if (!SkinIter_IsValid(pIter->pChannelIter)) {
            SkinChannelIter_Shutdown(pIter->pChannelIter);
            pIter->pChannelIter = NULL;
        }
    }
    while (pIter->pChannelIter == NULL) {
        pIter->nStep++;
        if (pIter->nStep >= pIter->pOption->nGeoms) {
            break;
        }
        args.pDesc = pIter->pDesc;
        args.nEntry = pIter->pDesc->pGeomIndexes[pIter->pOption->nFirstGeomIndex + pIter->nStep];
        if (args.nEntry >= 0) {
            pIter->pChannelIter = SkinChannelIter_Init(&pIter->channelIter, &args);
            if (!SkinIter_IsValid(pIter->pChannelIter)) {
                SkinChannelIter_Shutdown(pIter->pChannelIter);
                pIter->pChannelIter = NULL;
            }
        }
    }
    pIter->iter.bValid = pIter->pChannelIter != NULL;
    if (pIter->pChannelIter != NULL) {
        pIter->iter.pCur = SkinIter_GetChannel(pIter->pChannelIter);
        pIter->iter.nCur = SkinIter_GetIndex(pIter->pChannelIter);
    }
}

static void SkinIter_Init(SkinIter* pIter, void (**ppfnNext)(SkinIter* pIter)) {
    pIter->ppfnNext = ppfnNext;
}

static void SkinIter_Shutdown_Empty(SkinIter* pIter) {
}
