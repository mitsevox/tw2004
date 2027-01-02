// Target.c: the marker drawn where a shot is aimed, the controls that move the aim point, and placing the
// ball: its marker, its controls and where it may go. Speed golf's runner moves as a ball being placed does.

#include "game.h"
#include "camera.h"

// The hole's placement outline (PlaceBall_NetworkLoadCallback) is gpPlaceBallNetwork, NULL when the
// hole has none; its nodes are listed in gPlaceBallNodes.
TPlaceNode gPlaceBallNodes[85];
TargetMarker gTargetMarkers[NUM_PLAYER_SLOTS];
s32 gNumPlaceBallNodes;
TX_STextureGroupTexture* gpTargetBallTex;
TX_STextureGroup* gpTargetBallTexBank;
TX_STextureGroupTexture* gpTargetShadowTex;
TX_STextureGroup* gpTargetShadowTexBank;
TNetwork* gpPlaceBallNetwork;

static void TARGET_RenderBallTarget(int PlayerID);
static void Target_DrawCenteredText(char* sz, f32 fX, f32 fY);
static void PlaceBall_RenderBallTarget(int nPlayer);
static void PlaceBall_NetworkLoadCallback(TNetwork* netPtr);
static f32  FO_fGetLineHeight(FO_SFont* pFont);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Subtract(const f32* src1, const f32* src2, f32* dest);
static f32  FO_fGetFontHeight(void);
static FO_SFont* FO_spGetCurrentFont(void);

static f32 Target_StrippedFn(f32 x) {   // fake match: never called, puts 1.0f first among the constants
    return x + 1.0f;
}

// Set up when play starts: the loader of the hole's placement outline, the marker textures ("tball" and
// "shadow") and every player's marker settings.
void TARGET_Init(void) {
    u64 textureID;
    int i;

    Network_RegisterLoadNetworkCallback(NETWORK_TYPE_PLACE_BALL, PlaceBall_NetworkLoadCallback);
    gpPlaceBallNetwork = NULL;
    textureID = FEtm_PackName("tball");
    TG_iFindTextureGroupAndTexture(textureID, &gpTargetBallTexBank, &gpTargetBallTex);
    textureID = FEtm_PackName("shadow");
    TG_iFindTextureGroupAndTexture(textureID, &gpTargetShadowTexBank, &gpTargetShadowTex);
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gTargetMarkers[i].fBobSpeed = 0.01f;
        gTargetMarkers[i].fBob = 0.0f;
        gTargetMarkers[i].fPulseStep = 0.04f;
        gTargetMarkers[i].fPulse = 0.5f;
        gTargetMarkers[i].nPulsePhase = 0;
        gTargetMarkers[i].fDrop = -0.6f;
        gTargetMarkers[i].fBobRange = 0.3f;
        gTargetMarkers[i].fShadowSize = 0.5f;
        gTargetMarkers[i].fShadowRaise = 0.2f;
        gTargetMarkers[i].fSize = 0.2f;
    }
}

// Each frame: while the ball is being placed, the placement marker; otherwise, for a human lining up
// a shot whose swing has not started, the aim marker. Nothing of the aim while the pause menu or the
// caddie's tip is open.
void TARGET_RenderMarker(int PlayerID) {
    s8 currentState = GOLFERSTATE_GetCurrentState(PlayerID);

    if (GM_RenderBallTarget(PlayerID)) {
        PlaceBall_RenderBallTarget(PlayerID);
        return;
    }
    if (currentState != GS_WAIT && !PLR_IsAIPlayer(PlayerID) && !GUI_IsPauseMenuOpen()
        && !GUI_IsCaddieTipWindowOpen()
        && (currentState == GS_SHOT_SETUP || currentState == GS_ZOOM || currentState == GS_ELEVATOR
            || currentState == GS_KNEE_CAM || currentState == GS_SWING || currentState == GS_GREEN_MORPH)
        && gPlayers[PlayerID].swing.nState == SW_IDLE_SWING) {
        TARGET_RenderBallTarget(PlayerID);
    }
}

// Draws the aim marker at the target: a sign that leans back from the camera, bigger the further the
// camera is, over its shadow. With fPulseStep set (any shot but a putt or a chip) it is drawn three times,
// stacked, and the brightest of the three steps down the stack over and over. Not drawn with no ground under
// the target. Also passes the HUD the target's distance, its height above the ball, the shot's share of the
// club's range and the target's place on the screen.
static void TARGET_RenderBallTarget(int PlayerID) {
    f32   ballVerts[4][4];
    f32   shadowVerts[4][4];
    f32   ballVertexData[4][3];
    f32   ballUVs[4][4] = {{0.0f, 0.0f, 1.0f, 1.0f}, {1.0f, 0.0f, 1.0f, 1.0f},
                           {0.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};
    f32   shadowVertData[4][3];
    f32   pulseVert[4];
    f32   trans1Vert[4];
    f32   trans2Vert[4];
    f32   transballColor[4] = {1.0f, 1.0f, 1.0f, 0.125f};
    f32   fullballColor[4] = {1.0f, 1.0f, 1.0f, 0.5f};
    f32   pulseColor[4] = {1.0f, 1.0f, 1.0f, 0.175f};
    f32   textColor[4] = {0.5f, 0.5f, 0.5f, 0.5f};
    f32   straightVec[4] = {0.0f, 0.0f, 1.0f, 0.0f};
    f32   crossP[4];
    f32   targetPos[4];
    f32   camToLook[4];
    f32   textX;
    f32   textX1;
    f32   textX2;
    f32   textY;
    f32   cosp;
    f32   dotP;
    f32   camDist;
    f32   targetHeight;
    f32   sinp;
    f32   powerpercent;
    f32   targetDistance;
    f32   targetFeet;
    f32   fBob;
    f32   targetScale;
    f32   targetInches;
    f32   fShadowSize;
    f32*  camPos;
    f32*  camLook;
    View* currCamera;
    struct RC_SRenderCtx* spRenderCtx;
    int   target_xpos;
    int   target_ypos;
    int   nPulsePhase;
    int   i;
    u8    bDraw;

    spRenderCtx = ViewController_GetRenderContext(gPlayers[PlayerID].viewControllerID[0]);
    ballVertexData[0][0] = 2.0f * gTargetMarkers[PlayerID].fSize;
    ballVertexData[0][1] = 2.0f * gTargetMarkers[PlayerID].fSize
            / ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0])->vViewScale[1];
    ballVertexData[0][2] = -gTargetMarkers[PlayerID].fSize;
    ballVertexData[1][0] = 2.0f * gTargetMarkers[PlayerID].fSize;
    ballVertexData[1][1] = 2.0f * gTargetMarkers[PlayerID].fSize
            / ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0])->vViewScale[1];
    ballVertexData[1][2] = gTargetMarkers[PlayerID].fSize;
    ballVertexData[2][0] = 0.0f;
    ballVertexData[2][1] = 0.0f;
    ballVertexData[2][2] = -gTargetMarkers[PlayerID].fSize;
    ballVertexData[3][0] = 0.0f;
    ballVertexData[3][1] = 0.0f;
    ballVertexData[3][2] = gTargetMarkers[PlayerID].fSize;
    targetDistance = gPlayers[PlayerID].bounceDistance;
    fShadowSize = gTargetMarkers[PlayerID].fShadowSize;
    shadowVertData[0][0] = fShadowSize;
    shadowVertData[0][1] = 0.0f;
    shadowVertData[0][2] = -fShadowSize;
    shadowVertData[1][0] = fShadowSize;
    shadowVertData[1][1] = 0.0f;
    shadowVertData[1][2] = fShadowSize;
    shadowVertData[2][0] = -fShadowSize;
    shadowVertData[2][1] = 0.0f;
    shadowVertData[2][2] = -fShadowSize;
    shadowVertData[3][0] = -fShadowSize;
    shadowVertData[3][1] = 0.0f;
    shadowVertData[3][2] = fShadowSize;
    LLMath_CopyVec(gPlayers[PlayerID].bouncePos, targetPos);
    if (gPlayers[PlayerID].BPtargetFlags & BPTARGET_ON_CUP) {
        shadowVertData[0][1] -= 1.0f / 9.0f;
        shadowVertData[1][1] -= 1.0f / 9.0f;
        shadowVertData[2][1] -= 1.0f / 9.0f;
        shadowVertData[3][1] -= 1.0f / 9.0f;
    }

    currCamera = ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    camPos = CameraController_GetCameraOrigin(currCamera);
    camLook = CameraController_GetCameraLookPoint(currCamera);
    camDist = LLMath_DistanceBetween3(camPos, targetPos);
    LLMath_Subtract3(camLook, camPos, camToLook);
    camToLook[1] = 0.0f;
    if (0.0f == camToLook[0] && 0.0f == camToLook[2]) {
        return;
    }
    LLMath_Normalize3(camToLook, camToLook);
    dotP = LLMath_DotProduct3(straightVec, camToLook);
    vec4flt_CrossProduct(camToLook, straightVec, crossP);
    cosp = (dotP < -1.0f) ? -1.0f : ((dotP > 1.0f) ? 1.0f : dotP);
    sinp = Math_Sqrt(1.0f - cosp * cosp);
    if (crossP[1] < 0.0f) {
        sinp = -sinp;
    }

    // the HUD's readout: the distance, how far above or below the ball (feet, and the same in inches), and
    // the share of the club's range (1..100)
    FO_vSetCurrentTextMode(0);
    FO_vSetCurrentColorRGB(textColor);
    RC_vComputeRenderCtxWorldToPrimitiveCoordinate(spRenderCtx, targetPos, &textX, &textY, NULL);
    RC_vCoordPrimitiveToFrame(spRenderCtx, &textX, &textY);
    targetHeight = targetPos[1] - gPlayers[PlayerID].Pos[1];
    powerpercent = 100.0f * (gPlayers[PlayerID].targetDistance
                             / EXPERT_PlrClubDistance(PlayerID, gPlayers[PlayerID].type,
                                                      gPlayers[PlayerID].club));
    if (powerpercent < 1.0f) {
        powerpercent = 1.0f;
    }
    if (powerpercent > 100.0f) {
        powerpercent = 100.0f;
    }
    if (gPlayers[PlayerID].type != SHOT_TYPE_PUTT_e) {
        if (targetDistance < 1.0f) {
            targetDistance = 1.0f;
        } else if (3.0f * targetDistance < 1.0f) {   // never true after the test above
            targetDistance = 1.0f / 3.0f;
        }
    }
    camDist /= 300.0f;
    if (targetHeight > -0.015f && targetHeight < 0.015f) {
        targetFeet = 0.0f;
        targetInches = targetFeet;
    } else {
        targetFeet = 3.0f * targetHeight;
        targetInches = 36.0f * targetHeight;
    }
    GUI_UpdateTargetInfo(targetDistance, targetFeet, targetInches, powerpercent, PlayerID);

    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x7F);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetBankTexture(gpTargetBallTexBank, gpTargetBallTex);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    RenderState_Flush();
    PR_vSetCurrentUsage(PR_USAGE_3D);
    targetScale = 8.0f * camDist + 1.0f;
    for (i = 0; i < 4; i++) {
        ballVerts[i][2] = targetScale * (cosp * ballVertexData[i][0])
                          + targetScale * (sinp * ballVertexData[i][2]);
        ballVerts[i][0] = targetScale * (-sinp * ballVertexData[i][0])
                          + targetScale * (cosp * ballVertexData[i][2]);
        ballVerts[i][1] = targetScale * ballVertexData[i][1];
    }
    for (i = 0; i < 4; i++) {
        ballVerts[i][0] = targetPos[0] + ballVerts[i][0];
        ballVerts[i][1] = targetPos[1] + ballVerts[i][1] - targetScale * gTargetMarkers[PlayerID].fDrop;
        ballVerts[i][2] = targetPos[2] + ballVerts[i][2];
        ballVerts[i][3] = 1.0f;
        shadowVerts[i][0] = targetPos[0] + shadowVertData[i][0];
        shadowVerts[i][1] = targetPos[1] + shadowVertData[i][1] + gTargetMarkers[PlayerID].fShadowRaise;
        shadowVerts[i][2] = targetPos[2] + shadowVertData[i][2];
        shadowVerts[i][3] = 1.0f;
    }
    bDraw = RC_vComputeRenderCtxWorldToPrimitiveCoordinate(spRenderCtx, ballVerts[0], &textX1, &textY, NULL);
    RC_vCoordPrimitiveToFrame(spRenderCtx, &textX1, &textY);
    bDraw &= RC_vComputeRenderCtxWorldToPrimitiveCoordinate(spRenderCtx, ballVerts[1], &textX2, &textY, NULL);
    RC_vCoordPrimitiveToFrame(spRenderCtx, &textX2, &textY);
    textX = 0.5f * (textX1 + textX2);

    if (0.0f != gTargetMarkers[PlayerID].fPulseStep) {
        gTargetMarkers[PlayerID].fPulse -= gTargetMarkers[i].fPulseStep;
        if (gTargetMarkers[PlayerID].fPulse < 0.125f) {
            gTargetMarkers[PlayerID].nPulsePhase++;
            if (gTargetMarkers[PlayerID].nPulsePhase > 2) {
                gTargetMarkers[PlayerID].nPulsePhase = 0;
            }
            gTargetMarkers[PlayerID].fPulse = 0.5f;
        }
        nPulsePhase = gTargetMarkers[PlayerID].nPulsePhase;
        if (nPulsePhase == 0) {
            for (i = 0; i < 4; i++) {
                pulseVert[i] = ballVerts[i][1];
                trans1Vert[i] = pulseVert[i] - 0.5f * (targetScale * gTargetMarkers[PlayerID].fBobRange);
                trans2Vert[i] = trans1Vert[i] - 0.5f * (targetScale * gTargetMarkers[PlayerID].fBobRange);
            }
        }
        if (nPulsePhase == 1) {
            for (i = 0; i < 4; i++) {
                trans1Vert[i] = ballVerts[i][1];
                pulseVert[i] = trans1Vert[i] - 0.5f * (targetScale * gTargetMarkers[PlayerID].fBobRange);
                trans2Vert[i] = pulseVert[i] - 0.5f * (targetScale * gTargetMarkers[PlayerID].fBobRange);
            }
        }
        if (nPulsePhase == 2) {
            for (i = 0; i < 4; i++) {
                trans1Vert[i] = ballVerts[i][1];
                trans2Vert[i] = trans1Vert[i] - 0.5f * (targetScale * gTargetMarkers[PlayerID].fBobRange);
                pulseVert[i] = trans2Vert[i] - 0.5f * (targetScale * gTargetMarkers[PlayerID].fBobRange);
            }
        }
        for (i = 0; i < 4; i++) {
            ballVerts[i][1] = trans2Vert[i];
        }
        if (bDraw && gPlayers[PlayerID].targetedSurfaceID != -1) {
            PR_vSetCurrentColor(transballColor);
            PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, ballVerts[0], NULL, ballUVs[0], 4);
            for (i = 0; i < 4; i++) {
                ballVerts[i][1] = trans1Vert[i];
            }
            PR_vSetCurrentColor(pulseColor);
            PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, ballVerts[0], NULL, ballUVs[0], 4);
            for (i = 0; i < 4; i++) {
                ballVerts[i][1] = pulseVert[i];
            }
            PR_vSetCurrentColor(fullballColor);
            PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, ballVerts[0], NULL, ballUVs[0], 4);
        }
    } else {
        fBob = targetScale * gTargetMarkers[PlayerID].fBobRange;
        ballVerts[0][1] -= fBob;
        ballVerts[1][1] -= fBob;
        ballVerts[2][1] -= fBob;
        ballVerts[3][1] -= fBob;
        if (bDraw && gPlayers[PlayerID].targetedSurfaceID != -1) {
            PR_vSetCurrentColor(fullballColor);
            PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, ballVerts[0], NULL, ballUVs[0], 4);
        }
    }
    if (bDraw && gPlayers[PlayerID].targetedSurfaceID != -1) {
        RenderState_SetBankTexture(gpTargetShadowTexBank, gpTargetShadowTex);
        RenderState_Flush();
        PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, shadowVerts[0], NULL, ballUVs[0], 4);
    }
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    RenderState_Flush();

    // the readout follows the marker across the screen (512 by 416), but no lower than 285
    target_xpos = SCREEN_WIDTH * textX;
    target_ypos = 416.0f * textY;
    if (target_ypos > 285) {
        target_ypos = 285;
    }
    if (bDraw != gTargetMarkers[PlayerID].bOnScreen) {
        GUI_ToggleTargetInfo(gPlayers[PlayerID].nUISlot, bDraw);
        gTargetMarkers[PlayerID].bOnScreen = bDraw;
    }
    GUI_MoveTargetInfo(target_xpos, target_ypos, PlayerID);
}

// The aim marker's settings for the coming shot: small, still and close to the ground for putts and
// chips, bigger and pulsing for everything else.
void TARGET_SetupTarget(int PlayerID) {
    if (gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e || gPlayers[PlayerID].type == SHOT_TYPE_CHIP_e) {
        gTargetMarkers[PlayerID].fBobSpeed = 0.0f;
        gTargetMarkers[PlayerID].fBob = 0.0f;
        gTargetMarkers[PlayerID].fPulseStep = 0.0f;
        gTargetMarkers[PlayerID].fPulse = 0.0f;
        gTargetMarkers[PlayerID].nPulsePhase = 0;
        gTargetMarkers[PlayerID].fDrop = -0.11f;
        gTargetMarkers[PlayerID].fBobRange = 0.0f;
        gTargetMarkers[PlayerID].fShadowSize = 0.036f;
        gTargetMarkers[PlayerID].fShadowRaise = 0.004f;
        gTargetMarkers[PlayerID].fSize = 0.1f;
        return;
    }
    gTargetMarkers[PlayerID].fBobSpeed = 0.01f;
    gTargetMarkers[PlayerID].fBob = 0.0f;
    gTargetMarkers[PlayerID].fPulseStep = 0.04f;
    gTargetMarkers[PlayerID].fPulse = 0.5f;
    gTargetMarkers[PlayerID].nPulsePhase = 0;
    gTargetMarkers[PlayerID].fDrop = -0.6f;
    gTargetMarkers[PlayerID].fBobRange = 0.3f;
    gTargetMarkers[PlayerID].fShadowSize = 0.5f;
    gTargetMarkers[PlayerID].fShadowRaise = 0.2f;
    gTargetMarkers[PlayerID].fSize = 0.2f;
}

// Stops the aim point, both its turn and its move.
void TARGET_ResetMomentums(int PlayerID) {
    gPlayers[PlayerID].rotationTargetMomentum = 0.0f;
    gPlayers[PlayerID].distanceTargetMomentum = 0.0f;
}

// Moves the aim point, each frame. Its turn (rotationTargetMomentum, -1..1) swings it about the ball: 60
// degrees a second at full turn, half that on a putt, less through a zoomed-in lens or with the camera over
// 20 yards from the ball. Its move (distanceTargetMomentum, -1..1) takes it nearer or further along the aim,
// and the power and (not for a chip) the club are picked again. A move that would bring it closer than 0.3
// yards on a putt or chip, 5 on any other shot, is undone; so is one away from the ball once the target is at
// the far limit: 180 feet on a putt, 30 yards on a chip, else the reach of the longest usable club. The move
// then stays at its limit (TARGET_MOMENTUM_AT_LIMIT). Returns 1 when the aim turned or was pushed, an undone
// push too.
u8 TARGET_UpdateMomentums(int PlayerID) {
    f32  speedMultiplier;
    f32  sinp;
    f32  playerToCam[4];
    f32  fDZ;
    int  previousClub;
    f32  playerToCamDist;
    f32  fDX;
    f32  playerToAimDist;
    f32  origPos[4];
    f32  cosp;
    f32  rotateAmount;
    u8   updateDistance;
    u8   changed;
    f32  minTargetDistance;
    f32  playerToAim[4];
    f32  targetMoveAmnt;

    targetMoveAmnt = 0.5f;
    updateDistance = 0;
    changed = 0;
    vec4flt_Copy3(gPlayers[PlayerID].targetPos, origPos);
    speedMultiplier = Camera_GetLensFovScale(
            RC_spGetRenderCtxCamera(ViewController_GetRenderContext(gPlayers[PlayerID].viewControllerID[0])));

    // the turn eases off towards 0
    if (gPlayers[PlayerID].rotationTargetMomentum < 0.0f) {
        gPlayers[PlayerID].rotationTargetMomentum += 0.05f;
        if (gPlayers[PlayerID].rotationTargetMomentum > 0.0f) {
            gPlayers[PlayerID].rotationTargetMomentum = 0.0f;
        }
    } else if (gPlayers[PlayerID].rotationTargetMomentum > 0.0f) {
        gPlayers[PlayerID].rotationTargetMomentum -= 0.05f;
        if (gPlayers[PlayerID].rotationTargetMomentum < 0.0f) {
            gPlayers[PlayerID].rotationTargetMomentum = 0.0f;
        }
    }
    if (0.0f != gPlayers[PlayerID].rotationTargetMomentum) {
        changed = 1;
        rotateAmount = PI / 180.0f * gPlayers[PlayerID].rotationTargetMomentum;
        if (gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e) {
            rotateAmount = PI / 360.0f * gPlayers[PlayerID].rotationTargetMomentum;
        }
        LLMath_Subtract3(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0])->vOrigin,
                         gPlayers[PlayerID].Pos, playerToCam);
        playerToCam[1] = 0.0f;
        playerToCamDist = 0.05f * (f32)Math_Sqrt(LLMath_LengthSquared3(playerToCam));
        if (playerToCamDist > 1.0f) {
            rotateAmount /= playerToCamDist;
        }
        rotateAmount *= speedMultiplier;
        gPlayers[PlayerID].direction += 60.0f * rotateAmount * gSession.fFrameTime;
        if (gPlayers[PlayerID].direction < -PI) {
            gPlayers[PlayerID].direction += 2.0f * PI;
        } else if (gPlayers[PlayerID].direction > PI) {
            gPlayers[PlayerID].direction -= 2.0f * PI;
        }
        sinp = sinf(gPlayers[PlayerID].direction);
        cosp = cosf(gPlayers[PlayerID].direction);
        fDX = -sinp * gPlayers[PlayerID].targetDistance;
        fDZ = cosp * gPlayers[PlayerID].targetDistance;
        gPlayers[PlayerID].targetPos[0] = fDX + gPlayers[PlayerID].Pos[0];
        gPlayers[PlayerID].targetPos[2] = fDZ + gPlayers[PlayerID].Pos[2];
        AICore_SetTarget(PlayerID, gPlayers[PlayerID].targetPos);
        LLMath_CopyVec(gPlayers[PlayerID].targetPos, gPlayers[PlayerID].originalTargetPos);
        Character_AlignShotWithTarget(PlayerID, 0, 1);
        GUI_UpdateShotUIData();
        GUI_UpdateWindUIData();
    }

    vec4flt_Copy3(gPlayers[PlayerID].targetPos, origPos);
    if (TARGET_MOMENTUM_AT_LIMIT == fabsf(gPlayers[PlayerID].distanceTargetMomentum)) {
        return changed;
    }
    // the push eases off towards 0
    if (gPlayers[PlayerID].distanceTargetMomentum < 0.0f) {
        gPlayers[PlayerID].distanceTargetMomentum += 3.0f * gSession.fFrameTime;
        if (gPlayers[PlayerID].distanceTargetMomentum > 0.0f) {
            gPlayers[PlayerID].distanceTargetMomentum = 0.0f;
        }
    } else if (gPlayers[PlayerID].distanceTargetMomentum > 0.0f) {
        gPlayers[PlayerID].distanceTargetMomentum -= 3.0f * gSession.fFrameTime;
        if (gPlayers[PlayerID].distanceTargetMomentum < 0.0f) {
            gPlayers[PlayerID].distanceTargetMomentum = 0.0f;
        }
    }
    if (0.0f != gPlayers[PlayerID].distanceTargetMomentum) {
        if (gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e
            || gPlayers[PlayerID].type == SHOT_TYPE_CHIP_e) {
            targetMoveAmnt = 0.2f;
            minTargetDistance = 0.3f;
        } else {
            minTargetDistance = 5.0f;
        }
        changed = 1;
        targetMoveAmnt *= gSession.fFrameTime * (60.0f * gPlayers[PlayerID].distanceTargetMomentum);
        sinp = sinf(gPlayers[PlayerID].direction);
        cosp = cosf(gPlayers[PlayerID].direction);
        fDX = targetMoveAmnt * -sinp;
        fDZ = targetMoveAmnt * cosp;
        gPlayers[PlayerID].targetPos[0] += fDX;
        gPlayers[PlayerID].targetPos[2] += fDZ;
        LLMath_Subtract3(gPlayers[PlayerID].targetPos, gPlayers[PlayerID].Pos, playerToAim);
        playerToAim[1] = 0.0f;
        playerToAimDist = Math_Sqrt(LLMath_LengthSquared3(playerToAim));
        if (gPlayers[PlayerID].distanceTargetMomentum < 0.0f && playerToAimDist >= minTargetDistance) {
            updateDistance = 1;
        } else if (gPlayers[PlayerID].distanceTargetMomentum > 0.0f
                   && ((gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e
                        && 3.0f * gPlayers[PlayerID].targetDistance < 180.0f)
                       || (gPlayers[PlayerID].type == SHOT_TYPE_CHIP_e
                           && gPlayers[PlayerID].targetDistance < 30.0f)
                       || (gPlayers[PlayerID].type != SHOT_TYPE_PUTT_e
                           && gPlayers[PlayerID].type != SHOT_TYPE_CHIP_e
                           && gPlayers[PlayerID].targetDistance
                                  < EXPERT_PlrClubDistance(PlayerID, gPlayers[PlayerID].type,
                                                           EXPERT_FindAnyClub(
                                                               PlayerID, gPlayers[PlayerID].type))))) {
            updateDistance = 1;
        }
        if (updateDistance) {
            AICore_SetTarget(PlayerID, gPlayers[PlayerID].targetPos);
            sinp = sinf(gPlayers[PlayerID].direction);
            cosp = cosf(gPlayers[PlayerID].direction);
            fDX = -sinp * gPlayers[PlayerID].targetDistance;
            fDZ = cosp * gPlayers[PlayerID].targetDistance;
            gPlayers[PlayerID].targetPos[0] = fDX + gPlayers[PlayerID].Pos[0];
            gPlayers[PlayerID].targetPos[2] = fDZ + gPlayers[PlayerID].Pos[2];
            AICore_SetTarget(PlayerID, gPlayers[PlayerID].targetPos);
            LLMath_CopyVec(gPlayers[PlayerID].targetPos, gPlayers[PlayerID].originalTargetPos);
            if (gPlayers[PlayerID].type != SHOT_TYPE_CHIP_e) {
                previousClub = gPlayers[PlayerID].club;
                gPlayers[PlayerID].club = EXPERT_ChooseClub(PlayerID, gPlayers[PlayerID].type,
                                                            gPlayers[PlayerID].targetDistance, 1);
                if (previousClub != gPlayers[PlayerID].club) {
                    GUI_ClubSelected();
                }
            }
            gPlayers[PlayerID].strength = EXPERT_ChooseStrength(PlayerID);
            Character_SelectGameClub(gPlayers[PlayerID].pCharacterAnim, gPlayers[PlayerID].club);
            Character_SelectGameShotType(gPlayers[PlayerID].pCharacterAnim, gPlayers[PlayerID].type);
            Character_AlignShotWithTarget(PlayerID, 0, 1);
            GUI_UpdateShotUIData();
            GUI_UpdateWindUIData();
        } else {
            if (gPlayers[PlayerID].distanceTargetMomentum < 0.0f) {
                gPlayers[PlayerID].distanceTargetMomentum = -TARGET_MOMENTUM_AT_LIMIT;
            } else {
                gPlayers[PlayerID].distanceTargetMomentum = TARGET_MOMENTUM_AT_LIMIT;
            }
            vec4flt_Copy3(origPos, gPlayers[PlayerID].targetPos);
        }
    }
    return changed;
}

// The D-pad is held left: the aim point's turn builds up towards -1.
void Target_RotateLeft(int PlayerID) {
    gPlayers[PlayerID].rotationTargetMomentum -= 4.5f * gSession.fFrameTime;
    if (gPlayers[PlayerID].rotationTargetMomentum < -1.0f) {
        gPlayers[PlayerID].rotationTargetMomentum = -1.0f;
    }
}

// The D-pad is held right: the aim point's turn builds up towards 1.
void Target_RotateRight(int PlayerID) {
    gPlayers[PlayerID].rotationTargetMomentum += 4.5f * gSession.fFrameTime;
    if (gPlayers[PlayerID].rotationTargetMomentum > 1.0f) {
        gPlayers[PlayerID].rotationTargetMomentum = 1.0f;
    }
}

// The D-pad is held up: the aim point's move builds up towards 1, unless it is stopped at the far limit.
void Target_MoveForward(int PlayerID) {
    if (TARGET_MOMENTUM_AT_LIMIT == gPlayers[PlayerID].distanceTargetMomentum) return;
    if (-TARGET_MOMENTUM_AT_LIMIT == gPlayers[PlayerID].distanceTargetMomentum) {
        gPlayers[PlayerID].distanceTargetMomentum = 0.0f;
    }
    gPlayers[PlayerID].distanceTargetMomentum += 4.5f * gSession.fFrameTime;
    if (gPlayers[PlayerID].distanceTargetMomentum > 1.0f) {
        gPlayers[PlayerID].distanceTargetMomentum = 1.0f;
    }
}

// The D-pad is held down: the aim point's move builds up towards -1, unless it is stopped at the near
// limit.
void Target_MoveBack(int PlayerID) {
    if (-TARGET_MOMENTUM_AT_LIMIT == gPlayers[PlayerID].distanceTargetMomentum) return;
    if (TARGET_MOMENTUM_AT_LIMIT == gPlayers[PlayerID].distanceTargetMomentum) {
        gPlayers[PlayerID].distanceTargetMomentum = 0.0f;
    }
    gPlayers[PlayerID].distanceTargetMomentum -= 4.5f * gSession.fFrameTime;
    if (gPlayers[PlayerID].distanceTargetMomentum < -1.0f) {
        gPlayers[PlayerID].distanceTargetMomentum = -1.0f;
    }
}

// Whether a ball may be placed at vec: in bounds, not in a free-drop area, on ground that takes a ball
// (not water or the cup) and slopes less than 30 degrees. Anywhere like that on the tee box or the green
// will do. Elsewhere no hazard or steep step may be near it, nor, off the fairway and sand, an object.
static u8 PlaceBall_IsValidDropLocation(f32* vec) {
    const TGD_MaterialInfo* pSurfaceInfo;
    f32          normal[4];

    Ter_GetSupportingGroundData(Ter_GetTGD(), vec, &pSurfaceInfo, normal);
    if (Ter_PointInOOBNetwork(vec) && !Ter_PointInFreeDropNetwork(vec) && pSurfaceInfo != NULL
        && (pSurfaceInfo->flags & MATERIAL_BALL_CAN_LIE) && pSurfaceInfo->lieID != SURFCLASS_WATER_e
        && pSurfaceInfo->lieID != SURFCLASS_WATER_OOB_e && pSurfaceInfo->lieID != SURFCLASS_CUP_e
        && fabsf(normal[1]) > 0.86603f) {
        if (pSurfaceInfo->lieID == SURFCLASS_TEE_e || Ter_IsValidDropSurface(pSurfaceInfo - gSurfaceTypes)
            || !Ter_CheckObjectAndHazardObstruction(vec, 1.5f, 0, 1, 2.0f, 1, 0.577f)) {
            return 1;
        }
    }
    return 0;
}

// Puts the placement point at targetPos's x and z, just above the ground there; with no ground there its
// height stays as it was.
void PlaceBall_Set(int PlayerID, f32* targetPos) {
    f32 tempf;

    gPlayers[PlayerID].BPtargetPos[0] = targetPos[0];
    gPlayers[PlayerID].BPtargetPos[2] = targetPos[2];
    tempf = CamScript_GuessBestPlayableHeight(gPlayers[PlayerID].BPtargetPos, NULL);
    if (TER_NO_GROUND != tempf) {
        gPlayers[PlayerID].BPtargetPos[1] = 0.001f + tempf;
    }
}

// As placing the ball starts: stops the aim point and flags whether the ball can be placed at BPtargetPos,
// which is still the point as the last placing left it: PlaceBall_Set moves it to the ball afterwards.
void PlaceBall_ResetMomentums(int PlayerID) {
    gPlayers[PlayerID].rotationTargetMomentum = 0.0f;
    gPlayers[PlayerID].distanceTargetMomentum = 0.0f;
    if (PlaceBall_IsValidDropLocation(gPlayers[PlayerID].BPtargetPos)) {
        gPlayers[PlayerID].BPtargetFlags |= BPTARGET_CAN_PLACE;
    } else {
        gPlayers[PlayerID].BPtargetFlags &= ~BPTARGET_CAN_PLACE;
    }
}

// Whether a point (x, z) is where the ball may be placed: inside the hole's placement outline or one of its
// in-bounds outlines. With no in-bounds outline loaded, only the placement outline counts; with neither,
// every point is in.
u8 PlaceBall_CheckInBounds(f32* vec) {
    if (gpPlaceBallNetwork != NULL) {
        if (wn_PnPoly(vec, gpPlaceBallNetwork, gpPlaceBallNetwork->nNumNodes)) {
            return 1;
        }
        if (Ter_iNumOOBNetworksLoaded() > 0) {
            return Ter_PointInOOBNetwork(vec);
        }
        return 0;
    }
    return Ter_PointInOOBNetwork(vec);
}

// The hole's placement outline, NULL when it has none.
TNetwork* PlaceBall_GetPlaceBallNetwork(void) {
    return gpPlaceBallNetwork;
}

// Moves the placement point, or speed golf's runner, each frame. Its push (BPXdistanceTargetMomentum
// sideways, BPZdistanceTargetMomentum forward, -1..1) is scaled by tappaScale and by the surface under it:
// slow in sand, rough and water, fast on a cart path, no difference in practice mode.
// BProtationTargetMomentum turns the heading, 120 degrees a second at full turn. All three ease off by
// 0.05 a frame. A step that leaves the outlines (PlaceBall_CheckInBounds) is tried again turned 15, 30 .. 90
// degrees either way; one that stays inside is taken and ends the forward push, and with none the point
// stays where it is and all three stop. Then flags whether the ball can be placed there. Returns 0 only
// when it was stopped.
u8 PlaceBall_UpdateMomentums(int PlayerID, f32 tappaScale) {
    const TGD_MaterialInfo* playerSurface;
    f32          vec[3];
    f32          frameRateScale;
    f32          targetMoveAmnt;
    f32          terrainSpeedFactor;
    f32          fMoveZ;
    f32          fMoveX;
    f32          fStartX;
    f32          fStartZ;
    f32          sinp;
    f32          cosp;
    f32          rotateAmount;
    f32          angleMod;
    f32          angle;
    u8           changed;

    if (GM_GetModeType() != GM_Practice_mode) {
        playerSurface = Ter_GetSupportingWorldMaterial(gPlayers[PlayerID].ball.pCourse,
                                                       gPlayers[PlayerID].BPtargetPos);
        switch (playerSurface != NULL ? playerSurface->lieID : SURFCLASS_NONE_e) {
        case SURFCLASS_TEE_e:
        case SURFCLASS_FAIRWAY_e:
        case SURFCLASS_GREEN_e:
        case SURFCLASS_FRINGE_e:
            terrainSpeedFactor = 1.0f;
            break;
        case SURFCLASS_ROUGH_e:
        case SURFCLASS_SAND_KEEPS_ROW_e:
            terrainSpeedFactor = 0.85f;
            break;
        case SURFCLASS_THICK_ROUGH_e:
            terrainSpeedFactor = 0.7f;
            break;
        case SURFCLASS_SAND_e:
            terrainSpeedFactor = 0.5f;
            break;
        case SURFCLASS_WATER_e:
        case SURFCLASS_HIDES_BALL_e:
        case SURFCLASS_WATER_OOB_e:
            terrainSpeedFactor = 0.5f;
            break;
        case SURFCLASS_CARTPATH_e:
            terrainSpeedFactor = 1.2f;
            break;
        case SURFCLASS_NOT_PLAYABLE_e:
            if (playerSurface->rolling <= 0.9f) {
                terrainSpeedFactor = 1.0f;
            } else if (playerSurface->rolling <= 1.0f) {
                terrainSpeedFactor = 0.85f;
            } else {
                terrainSpeedFactor = 0.5f;
            }
            break;
        default:
            terrainSpeedFactor = 1.0f;
            break;
        }
    } else {
        terrainSpeedFactor = 1.0f;
    }

    // the frame's length, about 1 at full speed
    frameRateScale = FRAME_RATE / 60.0f;
    frameRateScale *= FRAME_RATE * gSession.fFrameTime;
    targetMoveAmnt = -0.5f;
    targetMoveAmnt *= frameRateScale;
    targetMoveAmnt *= tappaScale;
    targetMoveAmnt *= terrainSpeedFactor;

    if (gPlayers[PlayerID].BPXdistanceTargetMomentum < 0.0f) {
        gPlayers[PlayerID].BPXdistanceTargetMomentum += 0.05f;
        if (gPlayers[PlayerID].BPXdistanceTargetMomentum > 0.0f) {
            gPlayers[PlayerID].BPXdistanceTargetMomentum = 0.0f;
        }
    } else if (gPlayers[PlayerID].BPXdistanceTargetMomentum > 0.0f) {
        gPlayers[PlayerID].BPXdistanceTargetMomentum -= 0.05f;
        if (gPlayers[PlayerID].BPXdistanceTargetMomentum < 0.0f) {
            gPlayers[PlayerID].BPXdistanceTargetMomentum = 0.0f;
        }
    }
    fMoveX = targetMoveAmnt * gPlayers[PlayerID].BPXdistanceTargetMomentum;
    gPlayers[PlayerID].vMoveStep[0] = fMoveX;

    if (gPlayers[PlayerID].BPZdistanceTargetMomentum < 0.0f) {
        gPlayers[PlayerID].BPZdistanceTargetMomentum += 0.05f;
        if (gPlayers[PlayerID].BPZdistanceTargetMomentum > 0.0f) {
            gPlayers[PlayerID].BPZdistanceTargetMomentum = 0.0f;
        }
    } else if (gPlayers[PlayerID].BPZdistanceTargetMomentum > 0.0f) {
        gPlayers[PlayerID].BPZdistanceTargetMomentum -= 0.05f;
        if (gPlayers[PlayerID].BPZdistanceTargetMomentum < 0.0f) {
            gPlayers[PlayerID].BPZdistanceTargetMomentum = 0.0f;
        }
    }
    fMoveZ = targetMoveAmnt * gPlayers[PlayerID].BPZdistanceTargetMomentum;
    changed = 1;
    gPlayers[PlayerID].vMoveStep[2] = fMoveZ;

    if (gPlayers[PlayerID].BProtationTargetMomentum < 0.0f) {
        gPlayers[PlayerID].BProtationTargetMomentum += 0.05f;
        if (gPlayers[PlayerID].BProtationTargetMomentum > 0.0f) {
            gPlayers[PlayerID].BProtationTargetMomentum = 0.0f;
        }
    } else if (gPlayers[PlayerID].BProtationTargetMomentum > 0.0f) {
        gPlayers[PlayerID].BProtationTargetMomentum -= 0.05f;
        if (gPlayers[PlayerID].BProtationTargetMomentum < 0.0f) {
            gPlayers[PlayerID].BProtationTargetMomentum = 0.0f;
        }
    }
    if (0.0f != gPlayers[PlayerID].BProtationTargetMomentum) {
        rotateAmount = 2.0f * (frameRateScale * (PI / 180.0f * gPlayers[PlayerID].BProtationTargetMomentum));
        gPlayers[PlayerID].BProtation += rotateAmount;
        if (gPlayers[PlayerID].BProtation < -PI) {
            gPlayers[PlayerID].BProtation += 2.0f * PI;
        } else if (gPlayers[PlayerID].BProtation > PI) {
            gPlayers[PlayerID].BProtation -= 2.0f * PI;
        }
        changed = 1;
    }

    if (changed) {
        angle = gPlayers[PlayerID].BProtation;
        sinp = sinf(angle);
        cosp = cosf(angle);
        fStartX = gPlayers[PlayerID].BPtargetPos[0];
        fStartZ = gPlayers[PlayerID].BPtargetPos[2];
        vec[0] = fMoveZ * -sinp + fStartX + fMoveX * cosp;
        vec[2] = fMoveZ * cosp + fStartZ + fMoveX * sinp;
        if (PlaceBall_CheckInBounds(vec)) {
        setTarget:
            gPlayers[PlayerID].BPtargetPos[0] = vec[0];
            gPlayers[PlayerID].BPtargetPos[2] = vec[2];
            PlaceBall_Set(PlayerID, gPlayers[PlayerID].BPtargetPos);
        } else {
            for (angleMod = 15.0f; angleMod <= 90.0f; angleMod += 15.0f) {
                rotateAmount = PI / 180.0f * angleMod;
                angle = rotateAmount + gPlayers[PlayerID].BProtation;
                if (angle > PI) {
                    angle -= 2.0f * PI;
                }
                sinp = sinf(angle);
                cosp = cosf(angle);
                vec[0] = fMoveZ * -sinp + fStartX + fMoveX * cosp;
                vec[2] = fMoveZ * cosp + fStartZ + fMoveX * sinp;
                if (PlaceBall_CheckInBounds(vec)) {
                    gPlayers[PlayerID].BPZdistanceTargetMomentum = 0.0f;
                    goto setTarget;
                }
                angle = gPlayers[PlayerID].BProtation - rotateAmount;
                if (angle < -PI) {
                    angle += 2.0f * PI;
                }
                sinp = sinf(angle);
                cosp = cosf(angle);
                vec[0] = fMoveZ * -sinp + fStartX + fMoveX * cosp;
                vec[2] = fMoveZ * cosp + fStartZ + fMoveX * sinp;
                if (PlaceBall_CheckInBounds(vec)) {
                    gPlayers[PlayerID].BPZdistanceTargetMomentum = 0.0f;
                    goto setTarget;
                }
            }
            changed = 0;
            gPlayers[PlayerID].BPXdistanceTargetMomentum = 0.0f;
            gPlayers[PlayerID].BPZdistanceTargetMomentum = 0.0f;
            gPlayers[PlayerID].BProtationTargetMomentum = 0.0f;
        }
    }
    if (PlaceBall_IsValidDropLocation(gPlayers[PlayerID].BPtargetPos)) {
        gPlayers[PlayerID].BPtargetFlags |= BPTARGET_CAN_PLACE;
    } else {
        gPlayers[PlayerID].BPtargetFlags &= ~BPTARGET_CAN_PLACE;
    }
    return changed;
}

// The D-pad is held up: the placement point's forward push (BPZdistanceTargetMomentum) builds up towards 1.
// This and the next three do nothing while nRunDelay is -1.
void PlaceBall_MoveForward(int nPlayer) {
    if (gPlayers[nPlayer].nRunDelay == -1) return;
    if (TARGET_MOMENTUM_AT_LIMIT == gPlayers[nPlayer].BPZdistanceTargetMomentum) return;
    if (-TARGET_MOMENTUM_AT_LIMIT == gPlayers[nPlayer].BPZdistanceTargetMomentum) {
        gPlayers[nPlayer].BPZdistanceTargetMomentum = 0.0f;
    }
    gPlayers[nPlayer].BPZdistanceTargetMomentum += 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].BPZdistanceTargetMomentum > 1.0f) {
        gPlayers[nPlayer].BPZdistanceTargetMomentum = 1.0f;
    }
}

// The D-pad is held down: the placement point's forward push builds up towards -1.
void PlaceBall_MoveBack(int nPlayer) {
    if (gPlayers[nPlayer].nRunDelay == -1) return;
    if (-TARGET_MOMENTUM_AT_LIMIT == gPlayers[nPlayer].BPZdistanceTargetMomentum) return;
    if (TARGET_MOMENTUM_AT_LIMIT == gPlayers[nPlayer].BPZdistanceTargetMomentum) {
        gPlayers[nPlayer].BPZdistanceTargetMomentum = 0.0f;
    }
    gPlayers[nPlayer].BPZdistanceTargetMomentum -= 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].BPZdistanceTargetMomentum < -1.0f) {
        gPlayers[nPlayer].BPZdistanceTargetMomentum = -1.0f;
    }
}

// The D-pad is held left: the placement point's sideways push (BPXdistanceTargetMomentum) builds up
// towards 1.
void PlaceBall_MoveLeft(int nPlayer) {
    if (gPlayers[nPlayer].nRunDelay == -1) return;
    if (TARGET_MOMENTUM_AT_LIMIT == gPlayers[nPlayer].BPXdistanceTargetMomentum) return;
    if (-TARGET_MOMENTUM_AT_LIMIT == gPlayers[nPlayer].BPXdistanceTargetMomentum) {
        gPlayers[nPlayer].BPXdistanceTargetMomentum = 0.0f;
    }
    gPlayers[nPlayer].BPXdistanceTargetMomentum += 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].BPXdistanceTargetMomentum > 1.0f) {
        gPlayers[nPlayer].BPXdistanceTargetMomentum = 1.0f;
    }
}

// The D-pad is held right: the placement point's sideways push builds up towards -1.
void PlaceBall_MoveRight(int nPlayer) {
    if (gPlayers[nPlayer].nRunDelay == -1) return;
    if (-TARGET_MOMENTUM_AT_LIMIT == gPlayers[nPlayer].BPXdistanceTargetMomentum) return;
    if (TARGET_MOMENTUM_AT_LIMIT == gPlayers[nPlayer].BPXdistanceTargetMomentum) {
        gPlayers[nPlayer].BPXdistanceTargetMomentum = 0.0f;
    }
    gPlayers[nPlayer].BPXdistanceTargetMomentum -= 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].BPXdistanceTargetMomentum < -1.0f) {
        gPlayers[nPlayer].BPXdistanceTargetMomentum = -1.0f;
    }
}

// Draws sz centered on (fX, fY).
static void Target_DrawCenteredText(char* sz, f32 fX, f32 fY) {
    fX -= FO_fGetStringSize(sz) / 2.0f;
    fY -= FO_fGetFontHeight() / 2.0f;
    FO_vAddStringToDisplayList(fX, fY, sz);
}

// The placement marker's colors (RGBA): the distances under it where the ball can go and where it
// can't, and the marker itself.
f32 gPlaceBallTextColor[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
f32 gPlaceBallBadTextColor[4] = { 0.5f, 0.15f, 0.15f, 0.5f };
f32 gPlaceBallMarkerColor[4] = { 0.4f, 0.4f, 0.4f, 0.5f };

// Draws the placement marker, each frame while the ball is being placed (not while paused): the
// bobbing marker and its shadow at the placement point, the marker kept inside the camera's view, and
// below it the distances to the tee and the hole, in another color when the spot is out of bounds or
// not a valid drop. When the mode's pfnRenderBallTarget says so, only the marker is drawn, and only
// while the golfer runs to the ball (PLAYER_SG_RUNNING).
static void PlaceBall_RenderBallTarget(int nPlayer) {
    char  szText[128];
    f32   aMarker[4][4];
    f32   aShadow[4][4];
    f32   aMarkerQuad[4][3];
    f32   aUV[16] = {0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f,
                     0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    f32   aShadowQuad[4][3];
    f32   vDir[4];
    f32   vRel[4];
    f32   vUp[4] = {0.0f, 0.0f, 1.0f, 0.0f};
    f32   vCross[4];
    f32   vPos[4];
    f32   vTeeDir[4];
    f32   vHoleDir[4];
    f32   vBallDir[4];
    f32   fX;
    f32   fY;
    f32   fHeight;
    f32   fHalfFov;
    f32   fLow;
    f32   fHigh;
    f32   fDotX;
    f32   fDotZ;
    f32   fCos2;
    f32   fA;
    f32   fB;
    f32   fC;
    f32   fDenom;
    f32   fOld;
    f32   fDisc;
    f32   fSin;
    f32   fCos;
    f32   fTeeDist;
    f32   fHoleDist;
    f32   fBallDist;
    f32   fDot;
    View* pView;
    f32*  pCamPos;
    f32*  pLook;
    struct RC_SRenderCtx* pCamera;
    int   i;
    u8    bInBounds;
    u8    bBall;

    bBall = 0;
    pCamera = ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0]);
    aMarkerQuad[0][0] = 0.0f;
    aMarkerQuad[0][1] = gTargetMarkers[nPlayer].fSize;
    aMarkerQuad[0][2] = -gTargetMarkers[nPlayer].fSize;
    aMarkerQuad[1][0] = 0.0f;
    aMarkerQuad[1][1] = gTargetMarkers[nPlayer].fSize;
    aMarkerQuad[1][2] = gTargetMarkers[nPlayer].fSize;
    aMarkerQuad[2][0] = 0.0f;
    aMarkerQuad[2][1] = -gTargetMarkers[nPlayer].fSize;
    aMarkerQuad[2][2] = -gTargetMarkers[nPlayer].fSize;
    aMarkerQuad[3][0] = 0.0f;
    aMarkerQuad[3][1] = -gTargetMarkers[nPlayer].fSize;
    aMarkerQuad[3][2] = gTargetMarkers[nPlayer].fSize;
    aShadowQuad[0][0] = gTargetMarkers[nPlayer].fShadowSize;
    aShadowQuad[0][1] = 0.0f;
    aShadowQuad[0][2] = -gTargetMarkers[nPlayer].fShadowSize;
    aShadowQuad[1][0] = gTargetMarkers[nPlayer].fShadowSize;
    aShadowQuad[1][1] = 0.0f;
    aShadowQuad[1][2] = gTargetMarkers[nPlayer].fShadowSize;
    aShadowQuad[2][0] = -gTargetMarkers[nPlayer].fShadowSize;
    aShadowQuad[2][1] = 0.0f;
    aShadowQuad[2][2] = -gTargetMarkers[nPlayer].fShadowSize;
    aShadowQuad[3][0] = -gTargetMarkers[nPlayer].fShadowSize;
    aShadowQuad[3][1] = 0.0f;
    aShadowQuad[3][2] = gTargetMarkers[nPlayer].fShadowSize;
    if (gSession.nPaused != 0) {
        return;
    }
    if (gpGame->pfnRenderBallTarget(nPlayer)) {
        if (!(gPlayers[nPlayer].nSGFlags & PLAYER_SG_RUNNING) || gSession.nPaused != 0) {
            return;
        }
        bBall = 1;
    }

    LLMath_CopyVec(gPlayers[nPlayer].BPtargetPos, vPos);
    if (bBall) {
        LLMath_Subtract(vPos, gPlayers[nPlayer].ball.vPos, vBallDir);
        fBallDist = Math_Sqrt(vBallDir[0] * vBallDir[0] + vBallDir[2] * vBallDir[2]);
    } else {
        LLMath_Subtract(vPos, gPlayers[nPlayer].TeePosn, vTeeDir);
        fTeeDist = Math_Sqrt(vTeeDir[0] * vTeeDir[0] + vTeeDir[2] * vTeeDir[2]);
    }
    LLMath_Subtract(vPos, gpGame->pPinPos, vHoleDir);
    fHoleDist = Math_Sqrt(vHoleDir[0] * vHoleDir[0] + vHoleDir[2] * vHoleDir[2]);
    bInBounds = Ter_PointInOOBNetwork(vPos);

    // the marker faces the camera: turned about y by the camera's heading
    pView = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    pCamPos = CameraController_GetCameraOrigin(pView);
    pLook = CameraController_GetCameraLookPoint(pView);
    LLMath_DistanceBetween3(pCamPos, vPos);
    LLMath_Subtract3(pLook, pCamPos, vDir);
    vDir[1] = 0.0f;
    if (0.0f == vDir[0] && 0.0f == vDir[2]) {
        return;
    }
    LLMath_Normalize3(vDir, vDir);
    fDot = LLMath_DotProduct3(vUp, vDir);
    vec4flt_CrossProduct(vDir, vUp, vCross);
    fCos = (fDot < -1.0f) ? -1.0f : ((fDot > 1.0f) ? 1.0f : fDot);
    fSin = Math_Sqrt(1.0f - fCos * fCos);
    if (vCross[1] < 0.0f) {
        fSin = -fSin;
    }
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x7F);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetBankTexture(gpTargetBallTexBank, gpTargetBallTex);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    DS_vEnableZBufferUpdate(0);
    RenderState_Flush();
    PR_vSetCurrentUsage(PR_USAGE_3D);
    for (i = 0; i < 4; i++) {
        aMarker[i][2] = fCos * aMarkerQuad[i][0] + fSin * aMarkerQuad[i][2];
        aMarker[i][0] = -fSin * aMarkerQuad[i][0] + fCos * aMarkerQuad[i][2];
        aMarker[i][1] = aMarkerQuad[i][1];
    }

    // the marker's height: kept where the camera can see it (within 3/4 of its field of view)
    fHalfFov = CA_fGetCameraFieldOfView(Camera_GetCurrentLens());
    fHalfFov = 0.75f * fHalfFov * VM_fGetViewportHeightOverWidth(RC_spGetCurrentRenderCtxViewport());
    LLMath_Subtract3(pView->vLookPoint, pView->vOrigin, vDir);
    if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
        LLMath_Normalize3(vDir, vDir);
    }
    LLMath_Subtract3(vPos, pView->vOrigin, vRel);
    fDotX = vDir[0] * vRel[0];
    fDotZ = vDir[2] * vRel[2];
    fCos2 = cosf(fHalfFov / 2.0f - PI / 180.0f);
    fA = fCos2 * fCos2 - vDir[1] * vDir[1];
    fB = -(2.0f * fDotX * vDir[1]) - 2.0f * fDotZ * vDir[1];
    fC = vRel[0] * (vRel[0] * (fCos2 * fCos2)) + vRel[2] * (vRel[2] * (fCos2 * fCos2))
       - fDotX * fDotX - fDotZ * fDotZ - 2.0f * fDotX * fDotZ;
    fDisc = fB * fB - 4.0f * fA * fC;
    if (fDisc < 0.0f) {
        fDenom = 0.0f;
    } else {
        fDisc = Math_Sqrt(fDisc);
        fDenom = 2.0f * fA;
    }
    if (0.0f != fDenom) {
        fHigh = (-fB + fDisc) / fDenom;
        fOld = (-fB - fDisc) / fDenom;
        if (fHigh < fOld) {
            fLow = fHigh;
            fHigh = fOld;
        } else {
            fLow = fOld;
        }
    } else {
        fLow = -1000000.0f;
        fHigh = 1000000.0f;
    }
    fLow += pCamPos[1];
    fHigh += pCamPos[1];
    if (vPos[1] < fLow) {
        fHeight = fLow;
    } else if (vPos[1] > fHigh - gTargetMarkers[nPlayer].fBobRange) {
        fHeight = fHigh - gTargetMarkers[nPlayer].fBobRange;
    } else {
        fHeight = vPos[1];
    }
    for (i = 0; i < 4; i++) {
        aMarker[i][0] = vPos[0] + aMarker[i][0];
        aMarker[i][1] = fHeight + aMarker[i][1] - gTargetMarkers[nPlayer].fDrop;
        aMarker[i][2] = vPos[2] + aMarker[i][2];
        aMarker[i][3] = 1.0f;
        aShadow[i][0] = vPos[0] + aShadowQuad[i][0];
        aShadow[i][1] = vPos[1] + aShadowQuad[i][1] + gTargetMarkers[nPlayer].fShadowRaise;
        aShadow[i][2] = vPos[2] + aShadowQuad[i][2];
        aShadow[i][3] = 1.0f;
    }

    // the bob: the marker sinks and rises again; its shadow shrinks as it sinks
    if (0.0f != gTargetMarkers[nPlayer].fBobSpeed) {
        for (i = 0; i < 4; i++) {
            aMarker[i][1] -= gTargetMarkers[nPlayer].fBob;
        }
        gTargetMarkers[nPlayer].fBob += gTargetMarkers[nPlayer].fBobSpeed;
        if (gTargetMarkers[nPlayer].fBob > gTargetMarkers[nPlayer].fBobRange
            || gTargetMarkers[nPlayer].fBob < 0.0f) {
            gTargetMarkers[nPlayer].fBobSpeed = -gTargetMarkers[nPlayer].fBobSpeed;
        }
        gTargetMarkers[nPlayer].fShadowSize = 0.07f * -gTargetMarkers[nPlayer].fBobSpeed
                                              + gTargetMarkers[nPlayer].fShadowSize;
    }
    PR_vSetCurrentColor(gPlaceBallMarkerColor);
    PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, aMarker[0], NULL, aUV, 4);
    RenderState_SetBankTexture(gpTargetShadowTexBank, gpTargetShadowTex);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, aShadow[0], NULL, aUV, 4);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    PR_vSetCurrentColor(gPlaceBallTextColor);
    RenderState_Flush();

    if (!bBall) {
        // the distances, under the marker and kept on screen
        FO_vSetCurrentTextMode(0);
        if (bInBounds && (gPlayers[nPlayer].BPtargetFlags & BPTARGET_CAN_PLACE)) {
            FO_vSetCurrentColorRGB(gPlaceBallTextColor);
        } else {
            FO_vSetCurrentColorRGB(gPlaceBallBadTextColor);
        }
        RC_vComputeRenderCtxWorldToPrimitiveCoordinate(pCamera, vPos, &fX, &fY, NULL);
        RC_vCoordPrimitiveToFrame(pCamera, &fX, &fY);
        fY -= 3.0f * FO_fGetFontHeight();
        if (fY < 3.0f * FO_fGetFontHeight()) {
            fY = 3.0f * FO_fGetFontHeight();
        } else if (fY > 1.0f - 3.0f * FO_fGetFontHeight()) {
            fY = 1.0f - 3.0f * FO_fGetFontHeight();
        }
        if (bBall) {
            sprintf(szText, "Ball %0.0fyds", fBallDist);
        } else {
            sprintf(szText, "Tee %0.0fyds", fTeeDist);
        }
        Target_DrawCenteredText(szText, fX, fY);
        fY += FO_fGetFontHeight();
        sprintf(szText, "Hole %0.0fyds", fHoleDist);
        Target_DrawCenteredText(szText, fX, fY);
    }
}

// Sets up placing the ball: BProtation, the heading from the pin to the placement point less a
// quarter turn, and the marker's usual settings.
void PlaceBall_SetupTarget(int nPlayer) {
    f32 vDir[4];

    LLMath_Subtract(gPlayers[nPlayer].BPtargetPos, gpGame->pPinPos, vDir);
    vDir[1] = 0.0f;
    LLMath_Normalize(vDir, vDir);
    gPlayers[nPlayer].BProtation = atan2f(vDir[2], vDir[0]) - PI / 2.0f;
    gTargetMarkers[nPlayer].fBobSpeed = 0.01f;
    gTargetMarkers[nPlayer].fBob = 0.0f;
    gTargetMarkers[nPlayer].fPulseStep = 0.04f;
    gTargetMarkers[nPlayer].fPulse = 0.5f;
    gTargetMarkers[nPlayer].nPulsePhase = 0;
    gTargetMarkers[nPlayer].fDrop = -0.6f;
    gTargetMarkers[nPlayer].fBobRange = 0.3f;
    gTargetMarkers[nPlayer].fShadowSize = 0.5f;
    gTargetMarkers[nPlayer].fShadowRaise = 0.2f;
    gTargetMarkers[nPlayer].fSize = 0.2f;
}

// The loader of the hole's placement outline (NETWORK_TYPE_PLACE_BALL). Each node is listed in
// gPlaceBallNodes, and any of its links that names the node itself is cleared.
static void PlaceBall_NetworkLoadCallback(TNetwork* netPtr) {
    int i;
    int j;
    TNode* pNode;

    gpPlaceBallNetwork = netPtr;
    pNode = netPtr->aNodes;
    gNumPlaceBallNodes = 0;
    for (i = 0; i < netPtr->nNumNodes; i++) {
        gPlaceBallNodes[i].pNode = pNode;
        for (j = 0; j < NUM_NODE_LINKS; j++) {
            if (pNode->aLinks[j] == i) {
                pNode->aLinks[j] = -1;
            }
        }
        gNumPlaceBallNodes++;
        pNode++;
    }
}

// Before a hole loads: no placement outline until its own is read.
void PlaceBall_ResetPBNetwork(void) {
    gpPlaceBallNetwork = NULL;
}

static f32 FO_fGetLineHeight(FO_SFont* pFont) {
    return pFont->fLineHeight;
}

// Tells the HUD to read the wind again (game message 32).
void GUI_UpdateWindUIData(void) {
    GameMsg_Send(GAMEMSG_UPDATE_WIND);
}

// A point given as fractions of the camera's view (0..1) into the view's screen rectangle.
void RC_vCoordPrimitiveToFrame(struct RC_SRenderCtx* pCamera, f32* pX, f32* pY) {
    VM_SViewport* pRect = RC_spGetRenderCtxViewport(pCamera);

    *pX = VM_fGetViewportLeft(pRect) + *pX * VM_fGetViewportWidth(pRect);
    *pY = VM_fGetViewportTop(pRect) + *pY * VM_fGetViewportHeight(pRect);
}

// dest = src1 - src2 (x, y and z; dest's w as it was).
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

// dest becomes src1 - src2 (x, y, z and w).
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

// Text is drawn in one color from now on (pColor: RGBA).
void FO_vSetCurrentColorRGB(f32* pColor) {
    FO_spGetCurrentPacket()->nColor = FO_COLOR_CUSTOM;
    FO_PackColor(pColor, (u8*)&FO_spGetCurrentPacket()->color);
}

// The current font's line height, scaled as the text is drawn.
static f32 FO_fGetFontHeight(void) {
    return FO_fGetLineHeight(FO_spGetCurrentFont()) * FO_spGetCurrentPacket()->fHeightScale;
}

// The font the current text settings draw with.
static FO_SFont* FO_spGetCurrentFont(void) {
    return gpUFontState->apFonts[FO_spGetCurrentPacket()->nFont];
}
