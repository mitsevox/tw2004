// GoBreakLine.c: the putt's break line, drawn on the green from the ball to show how the putt breaks
// (breakline.h). A copy of the ball, hit with the putt's power for the distance, rolls a little each
// frame and lays a textured strip behind it. Also the caddie's putt read (BreakLine_GetCaddyTipInfo).

#include "golfer.h"
#include "game.h"
#include "camera.h"
#include "breakline.h"
#include "charstate.h"

u8 gbBreakLineOn;            // a line was started on this hole (BreakLine_Reset)
BreakLine* gpBreakLine;      // the lines of both views

static void BreakLine_Render(int viewport);
static void LLMath_Add3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Subtract(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);

// fake match: never called, orders the float constants
static f32 BreakLine_OrderConstants(f32 x) {
    return x + 1.0f;
}

// Allocates the lines' state. A line fades from alpha 27 where the ball started to 0 at its end.
void BreakLine_InitModule(void) {
    gpBreakLine = Circular_MemAllocFunc(sizeof(BreakLine), MEMTYPE_LOW, 16, "GoBreakLine.c", 93);
    gpBreakLine->fStartAlpha = 27.0f;
    gpBreakLine->fEndAlpha = 0.0f;
    gpBreakLine->fUnread2 = 20.0f;
    gpBreakLine->fUnread3 = 0.009f;
}

void BreakLine_CloseModule(void) {
    Circular_MemFreeFunc(gpBreakLine);
    gpBreakLine = NULL;
}

// Sets the lines up for a hole: their look, a mesh per view, the texture and the pin. None is on yet.
void BreakLine_InitForHole(void) {
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    int nPin = Game_CurrentPinSet();
    DynRenderSize size;
    u64 uHash;

    gpBreakLine->fSimSeconds = 0.02f;
    gpBreakLine->fSimTick = 4.0f;
    gpBreakLine->nPointsPerTexture = 5;
    gpBreakLine->fUnread1 = 0.01f;
    gpBreakLine->fScrollU = -800.0f;
    gpBreakLine->fScrollV = 0.0f;
    gpBreakLine->fScrollSteps = 100.0f;
    gpBreakLine->fHalfWidth = 0.024f;
    gpBreakLine->vColor[0] = 0x80;
    gpBreakLine->vColor[1] = 0x80;
    gpBreakLine->vColor[2] = 0x80;
    gpBreakLine->vColor[3] = 0x33;
    size.nMaxVerts = gSession.nSplitScreen ? BREAKLINE_SPLIT_VERTS : BREAKLINE_VERTS;
    size.nMaxDraws = 1;
    SD_InitShaderObject(&gpBreakLine->mesh[0], SD_TYPE_PRELIT_UV_ANIMATION, &size);
    if (gSession.nSplitScreen) {
        SD_InitShaderObject(&gpBreakLine->mesh[1], SD_TYPE_PRELIT_UV_ANIMATION, &size);
    }
    uHash = FEtm_PackName("brkline");
    TG_iFindTextureGroupAndTexture(uHash, &gpBreakLine->pBank, &gpBreakLine->pTex);
    LLMath_CopyVec(&pCourse->pin[nPin].x, gpBreakLine->vPin);
    gpBreakLine->bSkip[0] = 1;
    gpBreakLine->nVerts[0] = 0;
    if (gSession.nSplitScreen) {
        gpBreakLine->bSkip[1] = 1;
        gpBreakLine->nVerts[1] = 0;
    }
    gbBreakLineOn = 0;
}

// Frees the meshes and turns the lines off.
void BreakLine_CloseAfterHole(void) {
    SD_FreeShaderObject(&gpBreakLine->mesh[0]);
    if (gSession.nSplitScreen) {
        SD_FreeShaderObject(&gpBreakLine->mesh[1]);
    }
    gbBreakLineOn = 0;
}

// Draws a view's line while its player, a human, stands over a putt aimed within an inch of the pin,
// from less than BREAKLINE_MAX_TARGET_DISTANCE. The first frame after the line is started is skipped.
void BreakLine_Update(int viewport) {
    int PlayerID = ViewController_GetActivePlayerNumber(viewport);
    f32 fDist;

    fDist = LLMath_DistanceBetween3(gpBreakLine->vPin, gPlayers[PlayerID].targetPos);
    fDist *= 36.0f;     // yards to inches
    if (fDist <= 1.0f &&
        gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e && gPlayers[PlayerID].swing.state == SW_IDLE_SWING &&
        gPlayers[PlayerID].targetDistance < BREAKLINE_MAX_TARGET_DISTANCE &&
        !PLR_IsAIPlayer(PlayerID) && gbBreakLineOn) {
        if (!gpBreakLine->bSkip[viewport]) {
            BreakLine_Render(viewport);
            return;
        }
        gpBreakLine->bSkip[viewport] = 0;
    }
}

// Draws a view's line, if the break line option is on. While the line's ball rolls, the line grows by a
// point first: the ball is stepped, a pair of vertices is laid across its path, and the line's alpha is
// faded again from its start to its new end. kEventID_BreaklinePassedCup goes out once, when the ball
// first gets no nearer the pin or stops, and kEventID_BreaklineDone when it stops or is at the pin.
static void BreakLine_Render(int viewport) {
    f32 idVec[4] = {0.0f, 0.0f, 1.0f, 0.0f};
    int PlayerID = ViewController_GetActivePlayerNumber(viewport);
    SD_SShaderObjectRefreshData_PrelitUVAnimation_Dynamic uvFill;
    u16 aIndex[BREAKLINE_VERTS];
    s32 nFrame;
    f32 dirVec[4];
    f32 ballVec[4];
    f32 cupDist;
    f32 angle;
    f32 sinp;
    f32 cosp;
    f32 fAlpha;
    f32 zVal;
    f32 xVal;
    int i;

    if (gSession.options.aOptionFlags[OPTION_BREAK_LINE]) {
        LLMath_DistanceBetween3(gpBreakLine->vPin, gPlayers[PlayerID].targetPos);
        RenderState_SetCameraMatrices();
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        DS_vEnableZBufferUpdate(0);
        RenderState_SetBankTexture(gpBreakLine->pBank, gpBreakLine->pTex);
        RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_FOG | DS_DRAW_BLENDED);
        RenderState_SetClipMode(GX_CLIP_ENABLE);
        RenderState_Flush();
        cupDist = LLMath_DistanceBetween3(gpBreakLine->ball[viewport].location, gpBreakLine->vPin);
        if (gpBreakLine->bGrowing[viewport]) {
            if ((gpBreakLine->ball[viewport].state == PHYSICS_BALLSTATE_BallFlying_e ||
                 gpBreakLine->ball[viewport].state == PHYSICS_BALLSTATE_BallRollingAndSlipping_e ||
                 gpBreakLine->ball[viewport].state == PHYSICS_BALLSTATE_BallPureRolling_e) &&
                cupDist > 0.001f) {
                Physics_SetSimulating(1);
                Physics_TimedSimulation(&gpBreakLine->ball[viewport], gpBreakLine->fSimSeconds,
                                        gpBreakLine->fSimTick);
                Physics_SetSimulating(0);
                cupDist = LLMath_SquareDistanceBetween3(gpBreakLine->ball[viewport].location,
                                    &gpBreakLine->ball[viewport].pTerrainData->pin[Game_CurrentPinSet()].x);
                if (cupDist < gpBreakLine->fClosestDistanceSquared[viewport]) {
                    gpBreakLine->fClosestDistanceSquared[viewport] = cupDist;
                    LLMath_CopyVec(gpBreakLine->ball[viewport].location,
                                   gpBreakLine->vClosestPoint[viewport]);
                } else if (!gpBreakLine->bPassedCup[viewport]) {
                    EVENT_Trigger(PlayerID, kEventID_BreaklinePassedCup,
                                  gpBreakLine->ball[viewport].lastLocation, 0);
                    gpBreakLine->bPassedCup[viewport] = 1;
                }
                // The ball's direction on the ground, as an angle about y from the z axis.
                LLMath_Subtract(gpBreakLine->ball[viewport].location,
                                gpBreakLine->ball[viewport].lastLocation, ballVec);
                ballVec[1] = 0.0f;
                if (ballVec[0] != 0.0f || ballVec[1] != 0.0f) {
                    LLMath_Normalize3(ballVec, ballVec);
                }
                angle = acosf(LLMath_DotProduct3(ballVec, idVec));
                LLMath_CrossProduct3W0(ballVec, idVec, dirVec);
                angle = angle * (dirVec[1] < 0.0f ? -1.0f : 1.0f);
                sinp = sinf(angle);
                cosp = cosf(angle);
                // Turn the new pair of vertices to that direction and move them to the ball.
                for (i = gpBreakLine->nVerts[viewport]; i <= gpBreakLine->nVerts[viewport] + 1; i++) {
                    xVal = gpBreakLine->aVerts[viewport][i][0];
                    zVal = xVal * cosp + gpBreakLine->aVerts[viewport][i][2] * sinp;
                    gpBreakLine->aVerts[viewport][i][0] = xVal * -sinp
                            + gpBreakLine->aVerts[viewport][i][2] * cosp;
                    gpBreakLine->aVerts[viewport][i][2] = zVal;
                }
                LLMath_Add3(gpBreakLine->aVerts[viewport][gpBreakLine->nVerts[viewport]],
                            gpBreakLine->ball[viewport].location,
                            gpBreakLine->aVerts[viewport][gpBreakLine->nVerts[viewport]]);
                LLMath_Add3(gpBreakLine->aVerts[viewport][gpBreakLine->nVerts[viewport] + 1],
                            gpBreakLine->ball[viewport].location,
                            gpBreakLine->aVerts[viewport][gpBreakLine->nVerts[viewport] + 1]);
                fAlpha = gpBreakLine->fStartAlpha;
                if (fAlpha < 0.0f) {
                    fAlpha = 0.0f;
                }
                if (gpBreakLine->nVerts[viewport] != 0) {
                    for (i = 0; i <= gpBreakLine->nVerts[viewport]; i += 2) {
                        gpBreakLine->aColors[viewport][i][3] = fAlpha - (f32)i *
                            ((fAlpha - gpBreakLine->fEndAlpha) / (f32)gpBreakLine->nVerts[viewport]);
                        gpBreakLine->aColors[viewport][i + 1][3] = fAlpha - (f32)i *
                            ((fAlpha - gpBreakLine->fEndAlpha) / (f32)gpBreakLine->nVerts[viewport]);
                    }
                }
                gpBreakLine->nVerts[viewport] += 2;
                gpBreakLine->nTexturePoint[viewport]++;
                if (gpBreakLine->nTexturePoint[viewport] == gpBreakLine->nPointsPerTexture + 1) {
                    vec4flt_Copy3(gpBreakLine->aVerts[viewport][gpBreakLine->nVerts[viewport] - 2],
                                  gpBreakLine->aVerts[viewport][gpBreakLine->nVerts[viewport]]);
                    vec4flt_Copy3(gpBreakLine->aVerts[viewport][gpBreakLine->nVerts[viewport] - 1],
                                  gpBreakLine->aVerts[viewport][gpBreakLine->nVerts[viewport] + 1]);
                    gpBreakLine->nVerts[viewport] += 2;
                }
                if (gpBreakLine->nTexturePoint[viewport] > gpBreakLine->nPointsPerTexture) {
                    gpBreakLine->nTexturePoint[viewport] = 1;
                }
                if ((!gSession.nSplitScreen && gpBreakLine->nVerts[viewport] + 2 >= BREAKLINE_VERTS) ||
                    (gSession.nSplitScreen && gpBreakLine->nVerts[viewport] + 2) >= BREAKLINE_SPLIT_VERTS) {
                    gpBreakLine->bGrowing[viewport] = 0;
                }
            } else {
                EVENT_Trigger(PlayerID, kEventID_BreaklineDone, gpBreakLine->ball[viewport].location, 0);
                gpBreakLine->bGrowing[viewport] = 0;
                if (!gpBreakLine->bPassedCup[viewport]) {
                    EVENT_Trigger(PlayerID, kEventID_BreaklinePassedCup, gpBreakLine->ball[viewport].location,
                                  0);
                    gpBreakLine->bPassedCup[viewport] = 1;
                }
            }
        }
        if (gpBreakLine->nVerts[viewport] > 2) {
            for (i = 0; i < gpBreakLine->nVerts[viewport]; i++) {
                aIndex[i] = i;
            }
            uvFill.fill.nCount = gpBreakLine->nVerts[viewport];
            uvFill.fill.nVerts = gpBreakLine->nVerts[viewport];
            uvFill.fill.pDraws = NULL;
            uvFill.fill.pIndices = aIndex;
            uvFill.fill.pPos = gpBreakLine->aVerts[viewport][0];
            uvFill.fill.pColor = gpBreakLine->aColors[viewport][0];
            uvFill.fill.pTexCoord = gpBreakLine->aUVs[viewport][0];
            uvFill.anim.fSpeedU = gpBreakLine->fScrollU;
            uvFill.anim.fSpeedV = gpBreakLine->fScrollV;
            uvFill.anim.fSteps = gpBreakLine->fScrollSteps;
            uvFill.anim.fStepSize = 1.0f / gpBreakLine->fScrollSteps;
            nFrame = gSession.nFrameCount;
            SD_SetShaderTypeParameters(SD_TYPE_PRELIT_UV_ANIMATION, &nFrame);
            SD_FillShaderObject(&gpBreakLine->mesh[viewport], &uvFill, 1);
            SD_DrawShaderObject(&gpBreakLine->mesh[viewport]);
        }
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
        DS_vEnableZBufferUpdate(1);
        RenderState_Flush();
    }
}

// The point where a view's rolling ball came nearest the cup, so far; where it starts until it moves.
void BreakLine_GetClosestPointToCupPos(int viewport, f32* location) {
    LLMath_CopyVec(gpBreakLine->vClosestPoint[viewport], location);
}

static inline Player* BreakLine_GetPlayer(int viewport) {
    return &gPlayers[ViewController_GetActivePlayerNumber(viewport)];
}

// Starts a view's line over, if its player has a putt with the target nearer than
// BREAKLINE_MAX_TARGET_DISTANCE: lays out its vertices, still unturned and at the origin, their colors
// and texture coordinates, and hits the copy of the ball, silently.
void BreakLine_Reset(int viewport) {
    Player* pPlayer;
    f32 fPower;
    int i;
    int iUVCounter = 0;

    pPlayer = BreakLine_GetPlayer(viewport);
    if (pPlayer->type == SHOT_TYPE_PUTT_e && pPlayer->targetDistance < BREAKLINE_MAX_TARGET_DISTANCE
        && pPlayer->targetDistance > 0.0f) {
        gpBreakLine->bGrowing[viewport] = 1;
        gpBreakLine->bSkip[viewport] = 1;
        gpBreakLine->nVerts[viewport] = 0;
        gbBreakLineOn = 1;
        Mem_cpy(&gpBreakLine->ball[viewport], &pPlayer->ball, sizeof(PhysicsBall_t));
        LLMath_CopyVec(gpBreakLine->ball[viewport].location, gpBreakLine->vClosestPoint[viewport]);
        gpBreakLine->fClosestDistanceSquared[viewport] = 1000000.0f;
        gpBreakLine->bPassedCup[viewport] = 0;
        fPower = Physics_EstimatePuttPower(pPlayer->targetDistance);
        gpBreakLine->nTexturePoint[viewport] = 0;
        for (i = 0; i < BREAKLINE_POINTS; i++) {
            gpBreakLine->aVerts[viewport][i * 2][0] = 0.0f;
            gpBreakLine->aVerts[viewport][i * 2][1] = 0.0f;
            gpBreakLine->aVerts[viewport][i * 2][2] = gpBreakLine->fHalfWidth;
            gpBreakLine->aVerts[viewport][i * 2 + 1][0] = 0.0f;
            gpBreakLine->aVerts[viewport][i * 2 + 1][1] = 0.0f;
            gpBreakLine->aVerts[viewport][i * 2 + 1][2] = -gpBreakLine->fHalfWidth;
            gpBreakLine->aColors[viewport][i * 2][0] = gpBreakLine->vColor[0];
            gpBreakLine->aColors[viewport][i * 2][1] = gpBreakLine->vColor[1];
            gpBreakLine->aColors[viewport][i * 2][2] = gpBreakLine->vColor[2];
            gpBreakLine->aColors[viewport][i * 2][3] = gpBreakLine->vColor[3];
            gpBreakLine->aColors[viewport][i * 2 + 1][0] = gpBreakLine->vColor[0];
            gpBreakLine->aColors[viewport][i * 2 + 1][1] = gpBreakLine->vColor[1];
            gpBreakLine->aColors[viewport][i * 2 + 1][2] = gpBreakLine->vColor[2];
            gpBreakLine->aColors[viewport][i * 2 + 1][3] = gpBreakLine->vColor[3];
            gpBreakLine->aUVs[viewport][i * 2][0] = (f32)iUVCounter / (f32)gpBreakLine->nPointsPerTexture;
            gpBreakLine->aUVs[viewport][i * 2][1] = 0.0f;
            gpBreakLine->aUVs[viewport][i * 2 + 1][0] = (f32)iUVCounter / (f32)gpBreakLine->nPointsPerTexture;
            gpBreakLine->aUVs[viewport][i * 2 + 1][1] = 1.0f;
            iUVCounter++;
            if (iUVCounter > gpBreakLine->nPointsPerTexture) {
                iUVCounter = 0;
            }
        }
        Physics_SetSimulating(1);
        gpBreakLine->ball[viewport].state = PHYSICS_BALLSTATE_BallDead_e;
        Physics_ShotImpact(&gpBreakLine->ball[viewport], pPlayer->club, pPlayer->type, STANCE_NORMAL,
                           fPower, pPlayer->direction, pPlayer->clubDirection, pPlayer->strokeDirection);
        Physics_SetSimulating(0);
    }
}

// The caddie's putt read for a view's player, in feet: how far past (+) or short (-) of the cup the
// point to aim at is along the line from the ball to the cup, and how far to the side of that line,
// its sign saying which side. Both are 0 in split screen and where the line or the angle to it can't be
// worked out, -999 when there is no tip (yet) and 999 when the caddie gave up.
void BreakLine_GetCaddyTipInfo(int viewport, f32* pForwardBack, f32* pRightLeft) {
    int PlayerID = ViewController_GetActivePlayerNumber(viewport);
    int nPin = Game_CurrentPinSet();
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    s8 nTip;
    f32 perfectLoc[4];
    f32 cupLoc[4];
    f32 cupLocNoY[4];
    f32 ballLocNoY[4];
    f32 perfectLocNoY[4];
    f32 cupVec[4];
    f32 perfectVec[4];
    f32 crossProd[4];
    f32 ballToCupDist;
    f32 ballToPerfectDist;
    f32 dotProd;
    f32 fbDist;
    f32 lrDist;
    f32 fSign;

    if (gSession.nSplitScreen) {
        *pForwardBack = 0.0f;
        *pRightLeft = 0.0f;
        return;
    }
    nTip = AICore_PhantomPuttMe(PlayerID, perfectLoc);
    if (nTip == CADDIE_AIM_NONE) {
        *pForwardBack = -999.0f;
        *pRightLeft = -999.0f;
        return;
    }
    if (nTip == CADDIE_AIM_GAVE_UP) {
        *pForwardBack = 999.0f;
        *pRightLeft = 999.0f;
        return;
    }
    // Flatten the three points onto the ground (y = 0).
    LLMath_CopyVec(&pCourse->pin[nPin].x, cupLoc);
    LLMath_CopyVec(cupLoc, cupLocNoY);
    cupLocNoY[1] = 0.0f;
    LLMath_CopyVec(gPlayers[PlayerID].Pos, ballLocNoY);
    ballLocNoY[1] = 0.0f;
    LLMath_CopyVec(perfectLoc, perfectLocNoY);
    perfectLocNoY[1] = 0.0f;
    if (perfectLocNoY[0] == cupLocNoY[0] && perfectLocNoY[2] == cupLocNoY[2]) {
        *pForwardBack = 0.0f;
        *pRightLeft = 0.0f;
        return;
    }
    ballToCupDist = LLMath_DistanceBetween3(cupLocNoY, ballLocNoY);
    if (fabs(ballToCupDist) < 0.001f) {
        *pForwardBack = 0.0f;
        *pRightLeft = 0.0f;
        return;
    }
    if (perfectLocNoY[0] == ballLocNoY[0] && perfectLocNoY[2] == ballLocNoY[2]) {
        *pForwardBack = 0.0f;
        *pRightLeft = 0.0f;
        return;
    }
    ballToPerfectDist = LLMath_DistanceBetween3(perfectLocNoY, ballLocNoY);
    if (fabs(ballToPerfectDist) < 0.001f) {
        *pForwardBack = 0.0f;
        *pRightLeft = 0.0f;
        return;
    }
    if (ballLocNoY[0] == cupLocNoY[0] && ballLocNoY[2] == cupLocNoY[2]) {
        *pForwardBack = 0.0f;
        *pRightLeft = 0.0f;
        return;
    }
    LLMath_Subtract3(cupLocNoY, ballLocNoY, cupVec);
    LLMath_Normalize3(cupVec, cupVec);
    LLMath_Subtract3(perfectLocNoY, ballLocNoY, perfectVec);
    LLMath_Normalize3(perfectVec, perfectVec);
    dotProd = LLMath_DotProduct3(cupVec, perfectVec);
    if (0.0f == dotProd) {
        *pForwardBack = 0.0f;
        *pRightLeft = 0.0f;
        return;
    }
    fbDist = dotProd * ballToPerfectDist;
    lrDist = ballToPerfectDist * sinf(acosf(dotProd));
    LLMath_CrossProduct3W0(cupVec, perfectVec, crossProd);
    fbDist = fbDist - ballToCupDist;
    if (crossProd[1] < 0.0f) {
        fSign = 1.0f;
    } else {
        fSign = -1.0f;
    }
    lrDist = lrDist * fSign;
    *pForwardBack = 3.0f * fbDist;
    *pRightLeft = 3.0f * lrDist;
}

// src1 plus src2 into dest (x, y and z)
static asm void LLMath_Add3(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}

// src1 minus src2 into dest (four floats)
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

// src1 minus src2 into dest (x, y and z)
static asm void LLMath_Subtract3(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}
