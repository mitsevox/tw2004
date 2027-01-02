// GoShaderObject_Grass_Gc.c: the grass shader object (SD_TYPE_GRASS), one per cell of the hole's grass.
// Each holds rows of upright grass that follow the ground, along x and along z, made when its cell
// comes into view. GoGrass.c chooses the cells and how each is drawn.

#include "grassshader.h"
#include "camera.h"
#include "gx.h"
#include "ball.h"
#include "charstate.h"

// The type's data, then what SD_vSetGrassParamsOnce keeps for SD_vShaderObject_Grass_Static_Render.
SD_SShaderTypeData_Grass_Static gSDGrassTypeData;
f32 gSDGrassTopTexGen[2][4];    // the top texture's s, t = [0][0..1] + x, z * [1][0..1]
f32 gSDGrassFade[2][4];         // the fade = [0][3] + distance * [1][3], held to 0..1
f32 gSDGrassRowOffsets[GRASS_NUM_ROW_OFFSETS];  // added to the blade texture's s, by nRowOffset
f32 gSDGrassUnreadSwayStep[4];  // the sway step along x, 1/16, along z, 16: never read
f32 gSDGrassSwayOffsets[GRASS_NUM_SWAYS][4];    // how far the upper vertices lean, taken in turn

SD_SShaderTypeData_Grass_Static* gpSDGrassTypeData = &gSDGrassTypeData;

static void GrassPacket_vAddVerts(GrassWord* pVerts, int nVerts);
static s32 GrassPacket_iEndPacket(void);
static void GrassPacket_ClipPointAt(f32* pA, f32* pB, f32* pOut, int bAlongZ, f32 fAt);
static void GrassPacket_vFlushRow(void);
static void GrassPacket_vAddVert(f32* pPos, int bContinue);
static void GrassPacket_GetRowPoint(f32 (*aVerts)[3], u8* aFlags, f32* pOut, u16 nIndex, u8 nStep,
                                    u8* pSwitch, int bAlongZ, f32 fAt);
static void GrassPacket_vBeginPacket(GrassWord** ppStart);
static GrassWord* GrassPacket_pGetNextAvailableVertSlot(void);
static void GrassPacket_vSetNewRow(void);
static void GrassPacket_vSetBuffer(GrassWord* pBuffer, int nVerts);
static void GrassShader_GXEnd(void);
static void GrassShader_GXTexCoord2f32(f32 s, f32 t);
static void GrassShader_GXColor4u8(s32 r, s32 g, s32 b, s32 a);
static void GrassShader_GXPosition3f32(f32 x, f32 y, f32 z);

static f32 GrassShader_OrderConstants(f32 x) {   // fake match: never called, puts 1.0 first in the constants
    return x + 1.0f;
}

// The grass type starts: a pool for 32 objects' render data.
void SD_vShaderObject_Grass_Type_Init(void) {
    gpSDGrassTypeData->pPool = CreateMemPool(32, sizeof(SD_SShaderObjectData_Grass_StaticRenderData),
                                             MEMTYPE_LOW, 16);
}

void SD_vShaderObject_Grass_Type_Close(void) {
    DeleteMemPool(gpSDGrassTypeData->pPool);
}

// Which cell is drawn next, and how (a SD_SShaderTypeParameters_Grass): Grass_DrawBuffers sets it before each
// one, for SD_vShaderObject_Grass_Static_Render.
void SD_vShaderObject_Grass_Type_SetParameters(void* pParams) {
    gpSDGrassTypeData->pParams = pParams;
}

// Makes a cell's grass: two sets of ten rows, the first set's running along x and the second's along z. A
// row has a vertex where it crosses each edge of the ground's triangles, so the grass follows the ground.
// The tile lists, for each row, only the edges it crosses that the row before did not, and those it no longer
// does; the added ones are merged in, in order along the row. The grass stops and starts again at the edges
// the ground's flags mark, except a row's first. A set is stored twice, its rows in order and in reverse, so
// that the far rows can be drawn first from either side.
void SD_vShaderObject_Grass_Static_Init(SD_SShaderObject_Static* pObject,
                                        SD_SInitShaderObjectData_Grass* pDesc) {
    int nSet;
    u16* pAdded;
    u16* pEdge;
    u16* pPrevEdge;
    u16* pAddedEnd;
    u8* pStep;
    u8* pPrevStep;
    u8 bInGrass;    // while 0, each vertex starts a new strip: only the last of them, where the grass
                    // starts again, gets more vertices and is drawn
    u32 nEdges;
    s32 nAddedBit;
    u8 uAddedStep;
    u8 bRowStart;
    u32* pBits;
    f32 (*pVerts)[3] = Ter_GetTGD()->pVerts;
    u8* pTriFlags = Ter_GetTGD()->pTriFlags;
    s32 nRow;
    s32 i;
    u16* pRemoved;
    u16* pRemovedEnd;
    s32 nAdded;
    s32 nRemoved;
    s32 nPrevRow;
    s32 nThisRow;
    s32 nPrevEdges;
    s32 nRemovedBit;
    s32 nBitBase;
    SD_SShaderObjectData_Grass_StaticRenderData* pRender = AllocPoolMem(gpSDGrassTypeData->pPool);
    s32 nBits;
    u16* pTileData;
    u32 uCounts;
    s32 nAxis;
    u8 uRemovedStep;
    u8 bAddedSwitch;
    u8 bPrevSwitch;
    f32 fLo;
    f32 fHi;
    f32 fAt;
    f32 vAdded[3];
    f32 vPrev[3];
    f32 vClipped[3];
    GrassWord* pFirst;
    GrassWord* pLast;

    pObject->data.pGrass = pRender;
    gpSDGrassTypeData->fUnreadBladeHeight = pDesc->fBladeHeight;
    GrassPacket_vSetBuffer(pDesc->pVerts, pDesc->nVerts);
    for (nSet = 0; nSet < GRASS_NUM_SETS; nSet++) {
        // the set's data: a bit count, then (word-aligned) the steps' bits, then the rows
        pTileData = (u16*)pDesc->pTile->aSetData[nSet];
        nBits = *pTileData++;
        while ((uptr)pTileData & 3) {
            pTileData++;
        }
        pBits = (u32*)pTileData;
        pTileData += 2 * (nBits % 32 ? nBits / 32 + 1 : nBits / 32);
        nEdges = 0;
        nPrevRow = 0;
        nThisRow = 1;
        nBitBase = 0;
        if (nSet == 0) {
            nAxis = 0;
            fLo = pDesc->fX;
            fHi = GRASS_CELL_SIZE + pDesc->fX;
        } else {
            nAxis = 2;
            fLo = pDesc->fZ;
            fHi = GRASS_CELL_SIZE + pDesc->fZ;
        }
        GrassPacket_vBeginPacket(&pRender->apVerts[nSet][0]);
        for (nRow = 0; nRow < GRASS_NUM_ROWS; nRow++) {
            gpSDGrassTypeData->nRowOffset = nRow % GRASS_NUM_ROW_OFFSETS;
            GrassPacket_vSetNewRow();
            gpSDGrassTypeData->aRows[nRow].pStart = GrassPacket_pGetNextAvailableVertSlot();
            if (nSet == 0) {
                fAt = GRASS_CELL_SIZE * ((f32)nRow / (f32)GRASS_NUM_ROWS) + pDesc->fZ;
            } else {
                fAt = GRASS_CELL_SIZE * ((f32)nRow / (f32)GRASS_NUM_ROWS) + pDesc->fX;
            }

            // the row's data: a halfword with two counts (edges added in its high byte, edges removed in
            // its low byte), then both lists, each edge as its first vertex's index
            nPrevRow = 1 - nPrevRow;
            uCounts = *pTileData;
            nThisRow = 1 - nThisRow;
            pEdge = gpSDGrassTypeData->aRowEdges[nThisRow];
            nAddedBit = nBitBase;
            pAdded = pTileData + 1;
            nPrevEdges = nEdges;
            pPrevEdge = gpSDGrassTypeData->aRowEdges[nPrevRow];
            pStep = gpSDGrassTypeData->aRowSteps[nThisRow];
            pPrevStep = gpSDGrassTypeData->aRowSteps[nPrevRow];
            nEdges = 0;
            nAdded = (uCounts >> 8) & 0xFF;
            pAddedEnd = pAdded + nAdded;
            nRemoved = uCounts & 0xFF;
            nRemovedBit = nBitBase + nAdded;
            pRemoved = pAddedEnd;
            pRemovedEnd = pAddedEnd + nRemoved;
            uAddedStep = BitArray_TestBit(pBits, nAddedBit);
            uRemovedStep = BitArray_TestBit(pBits, nRemovedBit);
            bInGrass = 1;
            bRowStart = 1;
            if (pAdded != pAddedEnd) {
                GrassPacket_GetRowPoint(pVerts, pTriFlags, vAdded, *pAdded, uAddedStep, &bAddedSwitch,
                                        nSet, fAt);
            }
            for (i = 0; i < nPrevEdges; i++) {
                if (pRemoved != pRemovedEnd && *pPrevEdge == *pRemoved && *pPrevStep == uRemovedStep) {
                    // this row no longer crosses the edge
                    nRemovedBit++;
                    pRemoved++;
                    uRemovedStep = BitArray_TestBit(pBits, nRemovedBit);
                } else {
                    GrassPacket_GetRowPoint(pVerts, pTriFlags, vPrev, *pPrevEdge, *pPrevStep, &bPrevSwitch,
                                            nSet, fAt);
                    while (pAdded != pAddedEnd && vAdded[nAxis] <= vPrev[nAxis]) {
                        if (vAdded[nAxis] == vPrev[nAxis]) {
                            if (*pAdded > *pPrevEdge) {
                                break;
                            }
                            if (*pAdded == *pPrevEdge && uAddedStep > *pPrevStep) {
                                break;
                            }
                        }
                        *pEdge++ = *pAdded;
                        *pStep++ = uAddedStep;
                        GrassPacket_vAddVert(vAdded, bInGrass);
                        if (bAddedSwitch && !bRowStart) {
                            bInGrass = !bInGrass;
                        }
                        if (bRowStart) {
                            bRowStart = 0;
                        }
                        pAdded++;
                        nEdges++;
                        nAddedBit++;
                        if (pAdded != pAddedEnd) {
                            uAddedStep = BitArray_TestBit(pBits, nAddedBit);
                            GrassPacket_GetRowPoint(pVerts, pTriFlags, vAdded, *pAdded, uAddedStep,
                                                    &bAddedSwitch, nSet, fAt);
                        }
                    }
                    GrassPacket_vAddVert(vPrev, bInGrass);
                    if (bPrevSwitch && !bRowStart) {
                        bInGrass = !bInGrass;
                    }
                    if (bRowStart) {
                        bRowStart = 0;
                    }
                    nEdges++;
                    *pEdge++ = *pPrevEdge;
                    *pStep++ = *pPrevStep;
                }
                pPrevEdge++;
                pPrevStep++;
            }
            while (pAdded != pAddedEnd) {
                *pEdge++ = *pAdded;
                *pStep++ = uAddedStep;
                GrassPacket_vAddVert(vAdded, bInGrass);
                if (bAddedSwitch && !bRowStart) {
                    bInGrass = !bInGrass;
                }
                if (bRowStart) {
                    bRowStart = 0;
                }
                pAdded++;
                nEdges++;
                nAddedBit++;
                if (pAdded != pAddedEnd) {
                    uAddedStep = BitArray_TestBit(pBits, nAddedBit);
                    GrassPacket_GetRowPoint(pVerts, pTriFlags, vAdded, *pAdded, uAddedStep, &bAddedSwitch,
                                            nSet, fAt);
                }
            }
            pTileData = pRemovedEnd;
            nBitBase += nAdded + nRemoved;
            GrassPacket_vFlushRow();
            gpSDGrassTypeData->aRows[nRow].nVerts =
                ((uptr)GrassPacket_pGetNextAvailableVertSlot() -
                 (uptr)gpSDGrassTypeData->aRows[nRow].pStart) / GRASS_VERT_SIZE;

            // the row's ends are clipped to the cell
            if (nEdges >= 2) {
                pFirst = gpSDGrassTypeData->aRows[nRow].pStart;
                pLast = GrassPacket_pGetNextAvailableVertSlot();
                if (pFirst[nAxis].f < fLo) {
                    GrassPacket_ClipPointAt(&pFirst[0].f, &pFirst[GRASSVERT_NUM_WORDS].f, vClipped, nSet,
                                            fLo);
                    LLMath_CopyVec3(vClipped, &pFirst[0].f);
                }
                if (pLast[nAxis - GRASSVERT_NUM_WORDS].f > fHi) {
                    GrassPacket_ClipPointAt(&pLast[-2 * GRASSVERT_NUM_WORDS].f,
                                            &pLast[-GRASSVERT_NUM_WORDS].f, vClipped, nSet, fHi);
                    LLMath_CopyVec3(vClipped, &pLast[-GRASSVERT_NUM_WORDS].f);
                    // a last strip of just these two vertices becomes two of one, which are not drawn
                    if (pLast[GRASSVERT_INFO - 2 * GRASSVERT_NUM_WORDS].info.bStripStart != 0 &&
                        pLast[GRASSVERT_INFO - GRASSVERT_NUM_WORDS].info.bStripStart == 0) {
                        pLast[GRASSVERT_INFO - 2 * GRASSVERT_NUM_WORDS].info.nStripVerts = 1;
                        pLast[GRASSVERT_INFO - GRASSVERT_NUM_WORDS].info.nStripVerts = 1;
                    }
                }
            }
        }
        pRender->anVerts[nSet][0] = GrassPacket_iEndPacket();

        // the second run: the rows in reverse order
        GrassPacket_vBeginPacket(&pRender->apVerts[nSet][1]);
        for (i = 0; i < GRASS_NUM_ROWS; i++) {
            GrassPacket_vAddVerts(gpSDGrassTypeData->aRows[GRASS_NUM_ROWS - 1 - i].pStart,
                                  gpSDGrassTypeData->aRows[GRASS_NUM_ROWS - 1 - i].nVerts);
        }
        pRender->anVerts[nSet][1] = GrassPacket_iEndPacket();
    }
}

// Copies nVerts finished vertices into the packet.
static void GrassPacket_vAddVerts(GrassWord* pVerts, int nVerts) {
    Mem_cpy(gpSDGrassTypeData->pCur, pVerts, nVerts * GRASS_VERT_SIZE);
    gpSDGrassTypeData->pCur += nVerts * GRASSVERT_NUM_WORDS;
}

// Ends the packet. Returns its number of vertices.
static s32 GrassPacket_iEndPacket(void) {
    return (gpSDGrassTypeData->pCur - gpSDGrassTypeData->pBase) / GRASSVERT_NUM_WORDS;
}

// The point on the segment pA-pB at fAt along x (bAlongZ clear) or along z: y is interpolated, the
// other axis taken from pA. A segment with no length there gives pA itself.
static void GrassPacket_ClipPointAt(f32* pA, f32* pB, f32* pOut, int bAlongZ, f32 fAt) {
    f32 fFrom;
    f32 fTo;
    f32 fT;
    if (!bAlongZ) {
        fFrom = pA[0];
        fTo = pB[0];
        if (fFrom == fTo) {
            LLMath_CopyVec3(pA, pOut);
            return;
        }
        pOut[0] = fAt;
        fT = (fAt - fFrom) / (fTo - fFrom);
        pOut[1] = fT * (pB[1] - pA[1]) + pA[1];
        pOut[2] = pA[2];
    } else {
        fFrom = pA[2];
        fTo = pB[2];
        if (fFrom == fTo) {
            LLMath_CopyVec3(pA, pOut);
            return;
        }
        pOut[0] = pA[0];
        fT = (fAt - fFrom) / (fTo - fFrom);
        pOut[1] = fT * (pB[1] - pA[1]) + pA[1];
        pOut[2] = fAt;
    }
}

// Ends the row: the first vertex of its last strip gets the strip's number of vertices.
static void GrassPacket_vFlushRow(void) {
    GrassWord* pCur = gpSDGrassTypeData->pCur;
    if (pCur != gpSDGrassTypeData->pBase) {
        GrassWord* pStrip = gpSDGrassTypeData->pStrip;
        pStrip[GRASSVERT_INFO].info.nStripVerts = (pCur - pStrip) / GRASSVERT_NUM_WORDS;
    }
}

// Adds a vertex at pPos: to the strip being built, or as the first of a new one.
static void GrassPacket_vAddVert(f32* pPos, int bContinue) {
    GrassWord* pVert = gpSDGrassTypeData->pCur;
    if (!bContinue) {
        gpSDGrassTypeData->pStrip[GRASSVERT_INFO].info.nStripVerts =
            (gpSDGrassTypeData->pCur - gpSDGrassTypeData->pStrip) / GRASSVERT_NUM_WORDS;
        gpSDGrassTypeData->pStrip = gpSDGrassTypeData->pCur;
        pVert[GRASSVERT_INFO].info.nStripVerts = 0;
    }
    pVert[0].f = pPos[0];
    pVert[1].f = pPos[1];
    pVert[2].f = pPos[2];
    pVert[GRASSVERT_INFO].info.nRowOffset = gpSDGrassTypeData->nRowOffset;
    pVert[GRASSVERT_INFO].info.nUnread = 1;
    pVert[GRASSVERT_INFO].info.bStripStart = !bContinue;
    gpSDGrassTypeData->pCur += GRASSVERT_NUM_WORDS;
}

// Where a row crosses an edge of the ground: from vertex nIndex to the next one in its strip (nStep 0) or to
// the one after that (nStep 1). The row is at z = fAt, or at x = fAt if it runs along z. *pSwitch: whether
// the grass stops or starts at the edge.
static void GrassPacket_GetRowPoint(f32 (*aVerts)[3], u8* aFlags, f32* pOut, u16 nIndex, u8 nStep,
                                    u8* pSwitch, int bAlongZ, f32 fAt) {
    u16 nOther = 1 + nIndex + nStep;
    f32 fT;
    f32 fLen;

    if (!bAlongZ) {
        fLen = aVerts[nOther][2] - aVerts[nIndex][2];
        if (0.0f == fLen) {
            fT = 0.0f;
        } else {
            fT = (fAt - aVerts[nIndex][2]) / fLen;
        }
        pOut[0] = fT * (aVerts[nOther][0] - aVerts[nIndex][0]) + aVerts[nIndex][0];
        pOut[1] = fT * (aVerts[nOther][1] - aVerts[nIndex][1]) + aVerts[nIndex][1];
        pOut[2] = fAt;
        if (nStep == 0) {
            *pSwitch = aFlags[nIndex] & TER_TRI_GRASS_TO_NEXT;
        } else {
            *pSwitch = aFlags[nIndex] & TER_TRI_GRASS_TO_SECOND;
        }
    } else {
        fLen = aVerts[nOther][0] - aVerts[nIndex][0];
        if (0.0f == fLen) {
            fT = 0.0f;
        } else {
            fT = (fAt - aVerts[nIndex][0]) / fLen;
        }
        pOut[0] = fAt;
        pOut[2] = fT * (aVerts[nOther][2] - aVerts[nIndex][2]) + aVerts[nIndex][2];
        pOut[1] = fT * (aVerts[nOther][1] - aVerts[nIndex][1]) + aVerts[nIndex][1];
        if (nStep == 0) {
            *pSwitch = aFlags[nIndex] & TER_TRI_GRASS_TO_NEXT;
        } else {
            *pSwitch = aFlags[nIndex] & TER_TRI_GRASS_TO_SECOND;
        }
    }
}

static GrassWord* GrassPacket_pGetNextAvailableVertSlot(void) {
    return gpSDGrassTypeData->pCur;
}

// Starts a new row, and its first strip, at the next free vertex.
static void GrassPacket_vSetNewRow(void) {
    GrassWord* pCur = gpSDGrassTypeData->pCur;
    gpSDGrassTypeData->pStrip = pCur;
    gpSDGrassTypeData->pUnreadRowStart = pCur;
}

// Starts a packet at the next 64-byte boundary; *ppStart gets its first vertex.
static void GrassPacket_vBeginPacket(GrassWord** ppStart) {
    while ((u32)gpSDGrassTypeData->pCur & 0x3F) {
        gpSDGrassTypeData->pCur++;
    }
    *ppStart = gpSDGrassTypeData->pCur;
    gpSDGrassTypeData->pCur[GRASSVERT_INFO].info.nStripVerts = 0;
    gpSDGrassTypeData->pBase = gpSDGrassTypeData->pCur;
}

// The packets are built into pBuffer, which holds nVerts vertices.
static void GrassPacket_vSetBuffer(GrassWord* pBuffer, int nVerts) {
    gpSDGrassTypeData->pCur = pBuffer;
    gpSDGrassTypeData->pBase = pBuffer;
    gpSDGrassTypeData->pUnreadEnd = gpSDGrassTypeData->pBase + nVerts * GRASSVERT_NUM_WORDS;
}

// Closes a cell's grass: its render data goes back to the pool.
void SD_vShaderObject_Grass_Static_Close(SD_SShaderObject_Static* pObject) {
    ReturnPoolMem(gpSDGrassTypeData->pPool, pObject->data.pGrass);
}

// Keeps the parameters that are the same for every cell: see the globals above. Despite the name, GoGrass.c
// calls it each time the grass is drawn. Nothing reads the two colors or the sway step.
void SD_vSetGrassParamsOnce(f32* pUnreadColor, f32* pUnreadLookColor, f32 (*aTopTexGen)[4], f32* aRowOffsets,
                            f32 (*aFade)[4], f32 (*aSwayOffsets)[4], f32 fSwayStepX, f32 fSwayStepZ) {
    int i;
    for (i = 0; i < 2; i++) {
        LLMath_CopyVec(aTopTexGen[i], gSDGrassTopTexGen[i]);
    }
    for (i = 0; i < 2; i++) {
        LLMath_CopyVec(aFade[i], gSDGrassFade[i]);
    }
    for (i = 0; i < GRASS_NUM_ROW_OFFSETS; i++) {
        gSDGrassRowOffsets[i] = aRowOffsets[i];
    }
    gSDGrassUnreadSwayStep[0] = fSwayStepX;
    gSDGrassUnreadSwayStep[1] = 1.0f / (f32)GRASS_NUM_SWAYS;
    gSDGrassUnreadSwayStep[2] = fSwayStepZ;
    gSDGrassUnreadSwayStep[3] = (f32)GRASS_NUM_SWAYS;
    for (i = 0; i < GRASS_NUM_SWAYS; i++) {
        LLMath_CopyVec(aSwayOffsets[i], gSDGrassSwayOffsets[i]);
    }
}

// Draws one of a cell's two sets, every strip as a band of grass standing on the ground: each vertex twice,
// at the ground and then raised and leaning with the sway. The grass fades out with its distance from the
// camera; the distance is worked out at three corners of the cell only.
void SD_vShaderObject_Grass_Static_Render(SD_SShaderObject_Static* pObject) {
    SD_SShaderObjectData_Grass_StaticRenderData* pData = pObject->data.pGrass;
    SD_SShaderTypeParameters_Grass* pParams = gpSDGrassTypeData->pParams;
    s32 nSet = pParams->nSet;
    s32 nRun = pParams->aSetRuns[nSet];
    int nDone;
    int bTop;
    f32 vEye[4];
    f32 vAt[4];
    f32 fCornerDist;
    f32 fBladeS;
    f32 fStart;
    f32 fTopS;
    f32 fTopT;
    f32 fRepeatsPerUnit;
    f32 fDistPerX;
    f32 fDistPerZ;
    f32 fBladeT;
    f32 fFade;
    int nAxis;
    s32 nVerts = pData->anVerts[nSet][nRun];
    int nSway;
    int nStripVerts;
    GrassWord* pVert = pData->apVerts[nSet][nRun];
    int nVert;
    u8 nAlpha;

    if (nVerts <= 0) {
        return;
    }
    GXInvalidateVtxCache();
    GXSetVtxAttrFmt(GX_VTXFMT3, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetVtxAttrFmt(GX_VTXFMT3, GX_VA_TEX0, GX_TEX_ST, GX_F32, 9);
    GXSetVtxAttrFmt(GX_VTXFMT3, GX_VA_TEX1, GX_TEX_ST, GX_F32, 9);
    GXSetVtxAttrFmt(GX_VTXFMT3, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GXSetVtxDesc(GX_VA_TEX1, GX_DIRECT);

    // How fast the camera distance changes along x and along z, by comparing the cell's corners.
    LLMath_CopyVec(RC_spGetCurrentRenderCtxCamera()->mViewToWorld[3], vEye);
    vAt[0] = pParams->aOriginAndTexWidth[0];
    vAt[1] = pVert[1].f;
    vAt[2] = pParams->aOriginAndTexWidth[1];
    fCornerDist = LLMath_DistanceBetween3(vEye, vAt);
    vAt[0] = GRASS_CELL_SIZE + pParams->aOriginAndTexWidth[0];
    fDistPerX = LLMath_DistanceBetween3(vEye, vAt) - fCornerDist;
    vAt[0] = pParams->aOriginAndTexWidth[0];
    vAt[2] = GRASS_CELL_SIZE + pParams->aOriginAndTexWidth[1];
    fDistPerZ = LLMath_DistanceBetween3(vEye, vAt) - fCornerDist;
    fDistPerX /= GRASS_CELL_SIZE;
    fDistPerZ /= GRASS_CELL_SIZE;

    nAxis = (nSet == 0) ? 0 : 2;
    fStart = pParams->aOriginAndTexWidth[nAxis];
    fRepeatsPerUnit = 1.0f / pParams->aOriginAndTexWidth[2];
    nSway = 0;
    nDone = 0;
    while (nDone < nVerts) {
        nStripVerts = pVert[GRASSVERT_INFO].info.nStripVerts;
        if (nStripVerts < 2) {
            // Too short to draw (one vertex): skipped.
            for (nVert = nStripVerts; nVert > 0; nVert--) {
                pVert += GRASSVERT_NUM_WORDS;
                nDone++;
            }
            continue;
        }
        GXBegin(GX_TRIANGLESTRIP, GX_VTXFMT3, nStripVerts * 2);
        for (nVert = 0; nVert < nStripVerts; nVert++, nDone++) {
            fFade = fCornerDist + (fDistPerX * (pVert[0].f - pParams->aOriginAndTexWidth[0]) +
                                   fDistPerZ * (pVert[2].f - pParams->aOriginAndTexWidth[1]));
            fFade = fFade * gSDGrassFade[1][3] + gSDGrassFade[0][3];
            if (fFade < 0.0f) {
                fFade = 0.0f;
            }
            if (fFade > 1.0f) {
                fFade = 1.0f;
            }
            fBladeS = fRepeatsPerUnit *
                      ((pVert[nAxis].f - fStart) + gSDGrassRowOffsets[pVert[GRASSVERT_INFO].info.nRowOffset]);
            nAlpha = 255.0f * pParams->aSetAlphas[nSet] * fFade;
            fTopS = pVert[0].f * gSDGrassTopTexGen[1][0] + gSDGrassTopTexGen[0][0];
            fTopT = pVert[2].f * gSDGrassTopTexGen[1][1] + gSDGrassTopTexGen[0][1];
            for (bTop = 0; bTop < 2; bTop++) {
                if (bTop == 1) {
                    GrassShader_GXPosition3f32(pVert[0].f + gSDGrassSwayOffsets[nSway][0],
                                               pVert[1].f + pParams->fBladeHeight,
                                               pVert[2].f + gSDGrassSwayOffsets[nSway][2]);
                    fBladeT = 0.025f;
                    nSway = (nSway + 1) & (GRASS_NUM_SWAYS - 1);
                } else {
                    GrassShader_GXPosition3f32(pVert[0].f, pVert[1].f, pVert[2].f);
                    fBladeT = 1.0f;
                }
                GrassShader_GXColor4u8(0x80, 0x80, 0x80, nAlpha);
                GrassShader_GXTexCoord2f32(fBladeS, fBladeT);
                GrassShader_GXTexCoord2f32(fTopS, fTopT);
            }
            pVert += GRASSVERT_NUM_WORDS;
        }
        GrassShader_GXEnd();
    }
}

// The SDK's GXEnd, GXTexCoord2f32, GXColor4u8 and GXPosition3f32 inlines compiled out of line: each
// writes one part of a vertex, and GXEnd does nothing.
static void GrassShader_GXEnd(void) {
}

static void GrassShader_GXTexCoord2f32(f32 s, f32 t) {
    GXWGFifo.f32 = s;
    GXWGFifo.f32 = t;
}

static void GrassShader_GXColor4u8(s32 r, s32 g, s32 b, s32 a) {
    GXWGFifo.u8 = r;
    GXWGFifo.u8 = g;
    GXWGFifo.u8 = b;
    GXWGFifo.u8 = a;
}

static void GrassShader_GXPosition3f32(f32 x, f32 y, f32 z) {
    GXWGFifo.f32 = x;
    GXWGFifo.f32 = y;
    GXWGFifo.f32 = z;
}
