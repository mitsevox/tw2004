// GoGreenGrid.c: the grid drawn over the putting green, or around a target on the green, fringe or cup,
// to show its slopes. It is laid out for the player's target, the ground's height is looked up under a
// few of its points a frame, and its lines carry a texture that runs downhill.

#include "game_types.h"
#include "game.h"
#include "golfer.h"
#include "ball.h"
#include "camera.h"
#include "physics.h"
#include "terrain.h"
#include "unsorted/cull.h"
#include "greengrid.h"
#include "charstate.h"

static void LLMath_Subtract(const f32* src1, const f32* src2, f32* dest);
static void GR_BuildGridRenderData(s32 viewport);
static u8   GR_ShouldDrawGrid(int PlayerID);
static u8   GR_PlayerIsTargetingGreen(int PlayerID);

GreenGrid gGreenGrid;
GreenGrid* gpGreenGrid = &gGreenGrid;
TX_STextureGroup*  gpGreenGridTexBank;   // } the "gridpt" texture
TX_STextureGroupTexture* gpGreenGridTex;       // }

// fake match: never called, orders the float constants
static f32 GR_OrderConstants(f32 x) {
    return x + 1.0f;
}

// Sets the grid up for a round: each view's mesh and buffers, the cells' size and the lines' look.
void GR_vInit(void) {
    DynRenderSize size;
    int i;
    int nViews;
    int nRows;

    if (gSession.nSplitScreen) {
        nViews = GREENGRID_NUM_VIEWS;
        size.nMaxVerts = GREENGRID_SPLIT_MAX_VERTS;
        nRows = GREENGRID_SPLIT_MAX_ROWS;
    } else {
        nViews = 1;
        size.nMaxVerts = GREENGRID_MAX_VERTS;
        nRows = GREENGRID_MAX_ROWS;
    }
    size.nMaxDraws = 1;
    for (i = 0; i < nViews; i++) {
        SD_InitShaderObject(&gpGreenGrid->mesh[i], SD_TYPE_PRELIT_TEXTURED_LINE, &size);
        gpGreenGrid->pVerts[i] = Circular_MemAllocFunc(size.nMaxVerts * 12, MEMTYPE_LOW, 16,
                                                       "GoGreenGrid.c", 94);
        gpGreenGrid->pUVs[i] = Circular_MemAllocFunc(size.nMaxVerts * 8, MEMTYPE_LOW, 16,
                                                     "GoGreenGrid.c", 99);
        gpGreenGrid->pColors[i] = Circular_MemAllocFunc(size.nMaxVerts * 4, MEMTYPE_LOW, 16,
                                                        "GoGreenGrid.c", 104);
        gpGreenGrid->pIndices[i] = Circular_MemAllocFunc(size.nMaxVerts * 2, MEMTYPE_LOW, 16,
                                                         "GoGreenGrid.c", 109);
        gpGreenGrid->pHeights[i] = Circular_MemAllocFunc(nRows * (GREENGRID_COLUMNS * 4), MEMTYPE_LOW, 16,
                                                         "GoGreenGrid.c", 114);
        gpGreenGrid->vTarget[i][0] = 0.0f;
        gpGreenGrid->vTarget[i][1] = 0.0f;
        gpGreenGrid->vTarget[i][2] = 0.0f;
        gpGreenGrid->vTarget[i][3] = 1.0f;
        gpGreenGrid->nRows[i] = nRows;
    }
    gpGreenGrid->fCellWidth = 1.0f;
    gpGreenGrid->fCellLength = 1.0f;
    gpGreenGrid->fCellTextureLength = 1.0f;
    gpGreenGrid->fScrollSpeed = 0.125f;
    gpGreenGrid->bTextured = 1;
    gpGreenGrid->vColor[0] = 0x80;
    gpGreenGrid->vColor[1] = 0x80;
    gpGreenGrid->vColor[2] = 0x40;
    gpGreenGrid->vColor[3] = 0x41;
    gpGreenGrid->nColumns = GREENGRID_COLUMNS;
    TG_iFindTextureGroupAndTexture(FEtm_PackName("gridpt"), &gpGreenGridTexBank, &gpGreenGridTex);
}

void GR_vInitForHole(void) {
}

// Frees what GR_vInit made, as the round closes.
void GR_vClose(void) {
    int nViews = gSession.nSplitScreen ? GREENGRID_NUM_VIEWS : 1;
    int i;

    for (i = 0; i < nViews; i++) {
        SD_FreeShaderObject(&gpGreenGrid->mesh[i]);
        Circular_MemFreeFunc(gpGreenGrid->pVerts[i]);
        Circular_MemFreeFunc(gpGreenGrid->pUVs[i]);
        Circular_MemFreeFunc(gpGreenGrid->pColors[i]);
        Circular_MemFreeFunc(gpGreenGrid->pIndices[i]);
        Circular_MemFreeFunc(gpGreenGrid->pHeights[i]);
    }
}

// Lays a view's grid out for its player's target and forgets the heights looked up so far. With the
// putter the grid starts half a cell behind the ball and runs towards the target for 2 yards more than
// the distance to the pin; with another club it is a square around the target.
void GR_ResetGreenGrid(s32 viewport) {
    f32 vToPin[4];
    f32 fSideX;
    f32 fSideZ;
    f32 fHalfWidth;
    f32 fBack;
    f32 fTargetDistance;
    f32 fLength;

    if (!GR_ShouldDrawGrid(ViewController_GetActivePlayerNumber(viewport))) {
        return;
    }
    LLMath_CopyVec(PLAYER(ViewController_GetActivePlayerNumber(viewport))->targetPos,
                   gpGreenGrid->vTarget[viewport]);
    gpGreenGrid->nPointsDone[viewport] = 0;
    LLMath_Subtract(PLAYER(ViewController_GetActivePlayerNumber(viewport))->targetPos,
                    PLAYER(ViewController_GetActivePlayerNumber(viewport))->ball.location,
                    gpGreenGrid->vDirection[viewport]);
    gpGreenGrid->vDirection[viewport][1] = 0.0f;
    fTargetDistance = (f32)Math_Sqrt(LLMath_LengthSquared3(gpGreenGrid->vDirection[viewport]));
    LLMath_Normalize3(gpGreenGrid->vDirection[viewport], gpGreenGrid->vDirection[viewport]);
    if (PLAYER(ViewController_GetActivePlayerNumber(viewport))->club == CLUB_PUTTER_e) {
        LLMath_Subtract(&Ter_GetTGD()->pin[Game_CurrentPinSet()].x,
                        PLAYER(ViewController_GetActivePlayerNumber(viewport))->ball.location, vToPin);
        vToPin[1] = 0.0f;
        fLength = 2.0f + (f32)Math_Sqrt(LLMath_LengthSquared3(vToPin));
        gpGreenGrid->nRows[viewport] = 2.0f * fLength;
        if (gSession.nSplitScreen && gpGreenGrid->nRows[viewport] > GREENGRID_SPLIT_MAX_ROWS) {
            gpGreenGrid->nRows[viewport] = GREENGRID_SPLIT_MAX_ROWS;
        } else if (!gSession.nSplitScreen && gpGreenGrid->nRows[viewport] > GREENGRID_MAX_ROWS) {
            gpGreenGrid->nRows[viewport] = GREENGRID_MAX_ROWS;
        }
        gpGreenGrid->fCellLength = fLength / (gpGreenGrid->nRows[viewport] - 1);
        fHalfWidth = (gpGreenGrid->nColumns / 2) * gpGreenGrid->fCellWidth - gpGreenGrid->fCellWidth / 2.0f;
        fBack = gpGreenGrid->fCellLength / 2.0f + fTargetDistance;
    } else {
        gpGreenGrid->nRows[viewport] = gpGreenGrid->nColumns;
        gpGreenGrid->fCellLength = gpGreenGrid->fCellWidth;
        fHalfWidth = (gpGreenGrid->nColumns / 2) * gpGreenGrid->fCellWidth - gpGreenGrid->fCellWidth / 2.0f;
        fBack = (gpGreenGrid->nRows[viewport] / 2) * gpGreenGrid->fCellLength
                - gpGreenGrid->fCellLength / 2.0f;
    }
    // From the target back along the grid, then half its width to the side.
    fSideZ = gpGreenGrid->vDirection[viewport][0];
    fSideX = -gpGreenGrid->vDirection[viewport][2];
    gpGreenGrid->vCorner[viewport][0] = fHalfWidth * fSideX
        + (PLAYER(ViewController_GetActivePlayerNumber(viewport))->targetPos[0]
           - fBack * gpGreenGrid->vDirection[viewport][0]);
    gpGreenGrid->vCorner[viewport][2] = fHalfWidth * fSideZ
        + (PLAYER(ViewController_GetActivePlayerNumber(viewport))->targetPos[2]
           - fBack * gpGreenGrid->vDirection[viewport][2]);
}

// Whether a player has a grid: never in the skill zone games; with the putter, when the putting grid
// option is on; with another club, when the target is on or by the green.
static u8 GR_ShouldDrawGrid(int PlayerID) {
    if (GM_Currently_SkillZoneMode()) {
        return 0;
    }
    if (gPlayers[PlayerID].club == CLUB_PUTTER_e) {
        return gSession.options.bPuttingGrid;
    }
    return GR_PlayerIsTargetingGreen(PlayerID);
}

// Whether a player's target is on the green, the fringe or the cup.
static u8 GR_PlayerIsTargetingGreen(int PlayerID) {
    int bOnGreen = 0;
    int s;

    s = gPlayers[PlayerID].targetedSurfaceID;
    if ((s >= 0 && gSurfaceTypes[s].lieID == SURFCLASS_GREEN_e)
        || gSurfaceTypes[s].lieID == SURFCLASS_FRINGE_e
        || gSurfaceTypes[s].lieID == SURFCLASS_CUP_e
        || gSurfaceTypes[s].lieID == SURFCLASS_CUP_GREEN_e) {
        bOnGreen = 1;
    }
    return bOnGreen;
}

// Looks up the ground's height under the next few points of a view's grid, after laying the grid out
// again if the player's target has moved. A point in the cup is raised by 4 inches (1/9 yard).
void GR_UpdateGreenGrid(s32 viewport) {
    int point;
    int row;
    int col;
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    f32 fTestPoint[4];
    f32 vNormal[4];
    const TGD_MaterialInfo* pSurface;
    int numLookups = 0;
    f32 s;
    f32 t;
    f32 nx;
    f32 ny;

    if (!GR_ShouldDrawGrid(ViewController_GetActivePlayerNumber(viewport))) {
        return;
    }
    if (gpGreenGrid->vTarget[viewport][0]
                != PLAYER(ViewController_GetActivePlayerNumber(viewport))->targetPos[0]
        || gpGreenGrid->vTarget[viewport][1]
                != PLAYER(ViewController_GetActivePlayerNumber(viewport))->targetPos[1]
        || gpGreenGrid->vTarget[viewport][2]
                != PLAYER(ViewController_GetActivePlayerNumber(viewport))->targetPos[2]) {
        GR_ResetGreenGrid(viewport);
    }
    nx = gpGreenGrid->vDirection[viewport][0];
    ny = gpGreenGrid->vDirection[viewport][2];
    while ((point = gpGreenGrid->nPointsDone[viewport]) < gpGreenGrid->nColumns * gpGreenGrid->nRows[viewport]
           && numLookups < GREENGRID_POINTS_PER_FRAME) {
        row = point / gpGreenGrid->nColumns;
        col = point % gpGreenGrid->nColumns;
        s = col * gpGreenGrid->fCellWidth;
        t = row * gpGreenGrid->fCellLength;
        fTestPoint[0] = s * ny + (t * nx + gpGreenGrid->vCorner[viewport][0]);
        fTestPoint[1] = 2.0f + PLAYER(ViewController_GetActivePlayerNumber(viewport))->targetPos[1];
        fTestPoint[2] = (t * ny + gpGreenGrid->vCorner[viewport][2]) - s * nx;
        fTestPoint[3] = 1.0f;
        gpGreenGrid->pHeights[viewport][point] =
            Ter_GetSupportingGroundData(pCourse, fTestPoint, &pSurface, vNormal);
        if (pSurface != NULL && pSurface->lieID == SURFCLASS_CUP_e) {
            gpGreenGrid->pHeights[viewport][point] += 1.0f / 9.0f;
        }
        numLookups++;
        gpGreenGrid->nPointsDone[viewport]++;
    }
}

// Builds a view's lines from the heights, as one strip: the lines across the grid, then the lines along
// it. Each point gives two vertices, one for the cell before it and one for the cell after, and a cell
// with a clear vertex at either end is not seen: that hides the steps from one line's end to the next
// line's start. A point with no ground under it is left out. The texture runs downhill, faster the more
// a cell falls.
static void GR_BuildGridRenderData(s32 viewport) {
    int point;
    int row;
    int col;
    int nEnd;
    int i;
    int j;
    int bInGap;
    int nGapEnd;
    f32 s;
    f32 t;
    f32 fV;
    f32 nx;
    f32 ny;
    f32 cx;
    f32 cy;
    f32 fHeight;
    f32 fPrevHeight;
    f32 fU;
    f32 fMargin;
    f32 fPeriod;

    gpGreenGrid->nVerts = 0;
    fPrevHeight = 0.0f;
    gpGreenGrid->nIndices = 0;
    bInGap = 0;
    nGapEnd = -1;
    nx = gpGreenGrid->vDirection[viewport][0];
    ny = gpGreenGrid->vDirection[viewport][2];
    cx = gpGreenGrid->vCorner[viewport][0];
    cy = gpGreenGrid->vCorner[viewport][2];
    for (point = 0; point < gpGreenGrid->nColumns * gpGreenGrid->nRows[viewport]; point++) {
        row = point / gpGreenGrid->nColumns;
        col = point % gpGreenGrid->nColumns;
        s = col * gpGreenGrid->fCellWidth;
        t = row * gpGreenGrid->fCellLength;
        fHeight = gpGreenGrid->pHeights[viewport][col + row * gpGreenGrid->nColumns];
        // Which of the point's two vertices is a line's end: the first, the second or neither.
        if (col == 0) {
            nEnd = 0;
        } else if (col == gpGreenGrid->nColumns - 1) {
            nEnd = 1;
        } else {
            nEnd = -1;
        }
        if (TER_NO_GROUND == fHeight) {
            if (!bInGap) {
                nGapEnd = nEnd;
                bInGap = 1;
            }
        } else {
            if (bInGap) {
                nEnd = nGapEnd;
                bInGap = 0;
            }
            for (j = 0; j < 2; j++) {
                gpGreenGrid->pVerts[viewport][gpGreenGrid->nVerts * 3 + 0] = s * ny + (t * nx + cx);
                gpGreenGrid->pVerts[viewport][gpGreenGrid->nVerts * 3 + 1] = 0.01f + fHeight;
                gpGreenGrid->pVerts[viewport][gpGreenGrid->nVerts * 3 + 2] = (t * ny + cy) - s * nx;
                gpGreenGrid->pColors[viewport][gpGreenGrid->nVerts * 4 + 0] = gpGreenGrid->vColor[0];
                gpGreenGrid->pColors[viewport][gpGreenGrid->nVerts * 4 + 1] = gpGreenGrid->vColor[1];
                gpGreenGrid->pColors[viewport][gpGreenGrid->nVerts * 4 + 2] = gpGreenGrid->vColor[2];
                gpGreenGrid->pColors[viewport][gpGreenGrid->nVerts * 4 + 3] =
                    (j == nEnd) ? 0 : (u8)gpGreenGrid->vColor[3];
                if (j == 0 && gpGreenGrid->nVerts > 0) {
                    fU = (u32)gSession.nFrameCount * gpGreenGrid->fScrollSpeed * (fPrevHeight - fHeight);
                    fU = fU - Math_Floor(fU);
                    gpGreenGrid->pUVs[viewport][gpGreenGrid->nVerts * 2 + 0] = fU;
                    gpGreenGrid->pUVs[viewport][gpGreenGrid->nVerts * 2 + 1] = 0.75f;
                    gpGreenGrid->pUVs[viewport][gpGreenGrid->nVerts * 2 - 2] =
                        fU + gpGreenGrid->fCellTextureLength;
                    gpGreenGrid->pUVs[viewport][gpGreenGrid->nVerts * 2 - 1] = 0.75f;
                }
                gpGreenGrid->pIndices[viewport][gpGreenGrid->nIndices] = gpGreenGrid->nVerts;
                gpGreenGrid->nIndices++;
                gpGreenGrid->nVerts++;
            }
            fPrevHeight = fHeight;
        }
    }
    bInGap = 0;
    nGapEnd = -1;
    for (point = 0; point < gpGreenGrid->nColumns * gpGreenGrid->nRows[viewport]; point++) {
        row = point % gpGreenGrid->nRows[viewport];
        col = point / gpGreenGrid->nRows[viewport];
        s = col * gpGreenGrid->fCellWidth;
        t = row * gpGreenGrid->fCellLength;
        fHeight = gpGreenGrid->pHeights[viewport][col + row * gpGreenGrid->nColumns];
        if (row == 0) {
            nEnd = 0;
        } else if (row == gpGreenGrid->nRows[viewport] - 1) {
            nEnd = 1;
        } else {
            nEnd = -1;
        }
        if (TER_NO_GROUND == fHeight) {
            if (!bInGap) {
                nGapEnd = nEnd;
                bInGap = 1;
            }
        } else {
            if (bInGap) {
                nEnd = nGapEnd;
                bInGap = 0;
            }
            for (j = 0; j < 2; j++) {
                gpGreenGrid->pVerts[viewport][gpGreenGrid->nVerts * 3 + 0] = s * ny + (t * nx + cx);
                gpGreenGrid->pVerts[viewport][gpGreenGrid->nVerts * 3 + 1] = 0.01f + fHeight;
                gpGreenGrid->pVerts[viewport][gpGreenGrid->nVerts * 3 + 2] = (t * ny + cy) - s * nx;
                gpGreenGrid->pColors[viewport][gpGreenGrid->nVerts * 4 + 0] = gpGreenGrid->vColor[0];
                gpGreenGrid->pColors[viewport][gpGreenGrid->nVerts * 4 + 1] = gpGreenGrid->vColor[1];
                gpGreenGrid->pColors[viewport][gpGreenGrid->nVerts * 4 + 2] = gpGreenGrid->vColor[2];
                gpGreenGrid->pColors[viewport][gpGreenGrid->nVerts * 4 + 3] =
                    (j == nEnd) ? 0 : (u8)gpGreenGrid->vColor[3];
                if (j == 0 && gpGreenGrid->nVerts > 0) {
                    fU = (u32)gSession.nFrameCount * gpGreenGrid->fScrollSpeed * (fPrevHeight - fHeight);
                    if ((s8)GOLFERSTATE_GetCurrentState(ViewController_GetActivePlayerNumber(viewport))
                        == GS_ZOOM) {
                        fV = 0.75f;
                        fMargin = 0.0625f;
                    } else {
                        fV = 0.25f;
                        fMargin = 0.1875f;
                    }
                    // A cell shorter than it is wide takes a shorter piece of the texture, and its
                    // scrolling starts over each time it has moved by that piece and fMargin.
                    if (gpGreenGrid->fCellWidth > gpGreenGrid->fCellLength) {
                        fPeriod = gpGreenGrid->fCellTextureLength
                                * (gpGreenGrid->fCellLength / gpGreenGrid->fCellWidth) + fMargin;
                        fU = fU - fPeriod * (int)(fU / fPeriod);
                        if (fU < 0.0f) {
                            fU += fPeriod;
                        }
                        fU = fU + ((1.0f + fMargin) - fPeriod);
                    } else {
                        fU = fU - Math_Floor(fU);
                    }
                    gpGreenGrid->pUVs[viewport][gpGreenGrid->nVerts * 2 + 0] = fU;
                    gpGreenGrid->pUVs[viewport][gpGreenGrid->nVerts * 2 + 1] = fV;
                    gpGreenGrid->pUVs[viewport][gpGreenGrid->nVerts * 2 - 2] =
                        gpGreenGrid->fCellTextureLength
                        * (gpGreenGrid->fCellLength / gpGreenGrid->fCellWidth) + fU;
                    gpGreenGrid->pUVs[viewport][gpGreenGrid->nVerts * 2 - 1] = fV;
                }
                gpGreenGrid->pIndices[viewport][gpGreenGrid->nIndices] = gpGreenGrid->nVerts;
                gpGreenGrid->nIndices++;
                gpGreenGrid->nVerts++;
            }
            fPrevHeight = fHeight;
        }
    }
    gpGreenGrid->pColors[viewport][3] = 0;
    gpGreenGrid->pColors[viewport][gpGreenGrid->nVerts * 4 - 1] = 0;
    for (i = 1; i < gpGreenGrid->nVerts - 1; i += 2) {
        if (gpGreenGrid->pColors[viewport][i * 4 + 3] == 0
            || gpGreenGrid->pColors[viewport][i * 4 + 7] == 0) {
            gpGreenGrid->pColors[viewport][i * 4 + 3] = 0;
            gpGreenGrid->pColors[viewport][i * 4 + 7] = 0;
        }
    }
}

// Draws a view's grid once every point's height is known, while its player, a human, aims the shot or
// stands over the ball with the swing not begun, and no pause menu or caddie tip is open.
void GR_DrawGreenGrid(s32 viewport) {
    DynRenderDrawIn draw;
    DynRenderFill fill;
    CA_SCamera* pLens;
    f32 fFarZ;
    int PlayerID;
    s8 currentState;

    if (!GR_ShouldDrawGrid(ViewController_GetActivePlayerNumber(viewport))) {
        return;
    }
    PlayerID = ViewController_GetActivePlayerNumber(viewport);
    currentState = GOLFERSTATE_GetCurrentState(PlayerID);
    if (currentState == GS_WAIT) {
        return;
    }
    if (PLR_IsAIPlayer(PlayerID)) {
        return;
    }
    if (GUI_IsPauseMenuOpen()) {
        return;
    }
    if (GUI_IsCaddieTipWindowOpen()) {
        return;
    }
    if (currentState == GS_SHOT_SETUP || currentState == GS_ZOOM || currentState == GS_ELEVATOR
        || currentState == GS_SWING || currentState == GS_GREEN_REVERSE_PUTT || currentState == GS_KNEE_CAM
        || currentState == GS_GREEN_MORPH) {
        switch (gPlayers[PlayerID].swing.state) {
        case SW_IDLE_SWING:
            break;
        default:
            return;
        }
        if (gpGreenGrid->nPointsDone[viewport] != gpGreenGrid->nColumns * gpGreenGrid->nRows[viewport]) {
            return;
        }
        GR_BuildGridRenderData(viewport);
        RenderState_SetCameraMatrices();
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        DS_vEnableZBufferUpdate(0);
        RenderState_SetBankTexture(gpGreenGridTexBank, gpGreenGridTex);
        if (gpGreenGrid->bTextured) {
            RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_FOG | DS_DRAW_BLENDED);
        } else {
            RenderState_SetDrawFlags(DS_DRAW_FOG | DS_DRAW_BLENDED);
        }
        RenderState_SetClipMode(GX_CLIP_ENABLE);
        // The grid's matrices are made with the far clip distance pushed out.
        pLens = (*gppCurrentRenderCtx)->pLens;
        fFarZ = CA_fGetCameraFarZ(pLens);
        CA_vSetCameraFarZ(pLens, 500.0f + fFarZ);
        RC_UpdateCurrentScreenMatrices();
        RC_vUpdateCurrentRenderCtxTransformationMatrices();
        RenderState_SetCameraMatrices();
        RenderState_SetCameraMatrices();
        RenderState_SetCameraMatrices();
        CA_vSetCameraFarZ(pLens, fFarZ);
        RenderState_Flush();
        draw.nPrim = DYNRENDER_PRIM_LINE_STRIP;
        draw.nStart = 0;
        draw.nCount = gpGreenGrid->nIndices;
        fill.nCount = 1;
        fill.nVerts = gpGreenGrid->nVerts;
        fill.pDraws = &draw;
        fill.pIndices = gpGreenGrid->pIndices[viewport];
        fill.pPos = gpGreenGrid->pVerts[viewport];
        fill.pColor = gpGreenGrid->pColors[viewport];
        fill.pTexCoord = gpGreenGrid->pUVs[viewport];
        SD_FillShaderObject(&gpGreenGrid->mesh[viewport], &fill, 1);
        SD_DrawShaderObject(&gpGreenGrid->mesh[viewport]);
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
        DS_vEnableZBufferUpdate(1);
        RenderState_Flush();
    }
}

static asm void LLMath_Subtract(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 0, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 0, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 0, 0
    blr
}
