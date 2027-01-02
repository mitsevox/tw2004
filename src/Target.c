// Target.c: the marker drawn where a shot is aimed, the controls that move the aim point, and placing the
// ball: its marker, its controls and where it may go. Speed golf's runner moves as a ball being placed does.

#include "game.h"
#include "camera.h"

// The hole's placement outline (PlaceBall_NetworkLoadCallback) is gpPlaceBallNetwork, NULL when the
// hole has none. Its nodes are listed in gPlaceBallNodes and counted, but nothing reads either.
TPlaceNode gPlaceBallNodes[PLACEBALL_MAX_NODES];
TargetMarker gTargetMarkers[NUM_PLAYER_SLOTS];
s32 gNumPlaceBallNodes;
TX_STextureGroupTexture* gpTargetBallTex;
TX_STextureGroup* gpTargetBallTexBank;
TX_STextureGroupTexture* gpTargetShadowTex;
TX_STextureGroup* gpTargetShadowTexBank;
TNetwork* gpPlaceBallNetwork;

static void TARGET_RenderBallTarget(int PlayerID);
static void Target_DrawCenteredText(char* sz, f32 fX, f32 fY);
static void PlaceBall_RenderBallTarget(int PlayerID);
static void PlaceBall_NetworkLoadCallback(TNetwork* netPtr);
static f32  FO_fGetLineHeight(FO_SFont* pFont);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Subtract(const f32* src1, const f32* src2, f32* dest);
static f32  FO_fGetFontHeight(void);
static FO_SFont* FO_spGetCurrentFont(void);

static f32 TARGET_OrderConstants(f32 x) {   // fake match: never called, puts 1.0f first among the constants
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
        && gPlayers[PlayerID].swing.state == SW_IDLE_SWING) {
        TARGET_RenderBallTarget(PlayerID);
    }
}

// Draws the aim marker at the target: a sign that leans back from the camera, bigger the further the
// camera is, over its shadow. With fPulseStep set (any shot but a putt or a chip) it is drawn three times,
// stacked, and the brightest of the three steps down the stack over and over. Not drawn with no ground under
// the target, or when it is behind the camera. Also passes the HUD the target's distance, its height above
// the ball, the shot's share of the club's range and the target's place on the screen.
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
    CameraController_t* currCamera;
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
    LLMath_CrossProduct3W0(camToLook, straightVec, crossP);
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

    // the readout follows the marker across the screen: its y is out of 416 where the screen is 448 high,
    // so it sits a little higher than the marker, and it goes no lower than 285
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
    speedMultiplier = CA_fGetCameraFieldOfViewRatio(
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
        playerSurface = Ter_GetSupportingWorldMaterial(gPlayers[PlayerID].ball.pTerrainData,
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
// This and the next three do nothing while nRunDelay is -1, as it is during speed golf's run: the D-pad does
// not move the runner. They test for a push at its limit as the aim point's do, but the placement point's
// pushes never are.
void PlaceBall_MoveForward(int PlayerID) {
    if (gPlayers[PlayerID].nRunDelay == -1) return;
    if (TARGET_MOMENTUM_AT_LIMIT == gPlayers[PlayerID].BPZdistanceTargetMomentum) return;
    if (-TARGET_MOMENTUM_AT_LIMIT == gPlayers[PlayerID].BPZdistanceTargetMomentum) {
        gPlayers[PlayerID].BPZdistanceTargetMomentum = 0.0f;
    }
    gPlayers[PlayerID].BPZdistanceTargetMomentum += 4.5f * gSession.fFrameTime;
    if (gPlayers[PlayerID].BPZdistanceTargetMomentum > 1.0f) {
        gPlayers[PlayerID].BPZdistanceTargetMomentum = 1.0f;
    }
}

// The D-pad is held down: the placement point's forward push builds up towards -1.
void PlaceBall_MoveBack(int PlayerID) {
    if (gPlayers[PlayerID].nRunDelay == -1) return;
    if (-TARGET_MOMENTUM_AT_LIMIT == gPlayers[PlayerID].BPZdistanceTargetMomentum) return;
    if (TARGET_MOMENTUM_AT_LIMIT == gPlayers[PlayerID].BPZdistanceTargetMomentum) {
        gPlayers[PlayerID].BPZdistanceTargetMomentum = 0.0f;
    }
    gPlayers[PlayerID].BPZdistanceTargetMomentum -= 4.5f * gSession.fFrameTime;
    if (gPlayers[PlayerID].BPZdistanceTargetMomentum < -1.0f) {
        gPlayers[PlayerID].BPZdistanceTargetMomentum = -1.0f;
    }
}

// The D-pad is held left: the placement point's sideways push (BPXdistanceTargetMomentum) builds up
// towards 1.
void PlaceBall_MoveLeft(int PlayerID) {
    if (gPlayers[PlayerID].nRunDelay == -1) return;
    if (TARGET_MOMENTUM_AT_LIMIT == gPlayers[PlayerID].BPXdistanceTargetMomentum) return;
    if (-TARGET_MOMENTUM_AT_LIMIT == gPlayers[PlayerID].BPXdistanceTargetMomentum) {
        gPlayers[PlayerID].BPXdistanceTargetMomentum = 0.0f;
    }
    gPlayers[PlayerID].BPXdistanceTargetMomentum += 4.5f * gSession.fFrameTime;
    if (gPlayers[PlayerID].BPXdistanceTargetMomentum > 1.0f) {
        gPlayers[PlayerID].BPXdistanceTargetMomentum = 1.0f;
    }
}

// The D-pad is held right: the placement point's sideways push builds up towards -1.
void PlaceBall_MoveRight(int PlayerID) {
    if (gPlayers[PlayerID].nRunDelay == -1) return;
    if (-TARGET_MOMENTUM_AT_LIMIT == gPlayers[PlayerID].BPXdistanceTargetMomentum) return;
    if (TARGET_MOMENTUM_AT_LIMIT == gPlayers[PlayerID].BPXdistanceTargetMomentum) {
        gPlayers[PlayerID].BPXdistanceTargetMomentum = 0.0f;
    }
    gPlayers[PlayerID].BPXdistanceTargetMomentum -= 4.5f * gSession.fFrameTime;
    if (gPlayers[PlayerID].BPXdistanceTargetMomentum < -1.0f) {
        gPlayers[PlayerID].BPXdistanceTargetMomentum = -1.0f;
    }
}

// Draws sz centered on (fX, fY), in fractions of the screen.
static void Target_DrawCenteredText(char* sz, f32 fX, f32 fY) {
    fX -= FO_fGetStringSize(sz) / 2.0f;
    fY -= FO_fGetFontHeight() / 2.0f;
    FO_vAddStringToDisplayList(fX, fY, sz);
}

// The placement marker's colors (RGBA): the distances beside it where the ball can go and where it
// can't, and the marker itself.
f32 gPlaceBallTextColor[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
f32 gPlaceBallBadTextColor[4] = { 0.5f, 0.15f, 0.15f, 0.5f };
f32 gPlaceBallMarkerColor[4] = { 0.4f, 0.4f, 0.4f, 0.5f };

// Draws the placement marker, each frame while the ball is being placed (not while paused): the bobbing
// marker and its shadow at the placement point, the marker kept inside the camera's view, and the distances
// to the tee and the hole, in another color when the spot is out of bounds or the ball can't be placed there.
// It also has a marker without distances for a mode whose pfnRenderBallTarget answers yes, but none does.
static void PlaceBall_RenderBallTarget(int PlayerID) {
    char  szText[128];
    f32   ballVerts[4][4];
    f32   shadowVerts[4][4];
    f32   ballVertexData[4][3];
    f32   ballUVs[4][4] = {{0.0f, 0.0f, 1.0f, 1.0f}, {1.0f, 0.0f, 1.0f, 1.0f},
                           {0.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};
    f32   shadowVertData[4][3];
    f32   camToLook[4];
    f32   camToTarget[4];
    f32   straightVec[4] = {0.0f, 0.0f, 1.0f, 0.0f};
    f32   crossP[4];
    f32   targetPos[4];
    f32   teePos[4];
    f32   holePos[4];
    f32   ballPos[4];
    f32   textX;
    f32   textY;
    f32   adjustedTargetHeight;
    f32   vertFieldOfView;
    f32   horizFieldOfView;
    f32   minViewableY;
    f32   maxViewableY;
    f32   lXpX;
    f32   lZpZ;
    f32   cosFov;
    f32   a;
    f32   b;
    f32   c;
    f32   a2;
    f32   x1;
    f32   x2;
    f32   sqrtb24ac;
    f32   sinp;
    f32   cosp;
    f32   teeDistance;
    f32   holeDistance;
    f32   ballDistance;
    f32   dotP;
    CameraController_t* currCamera;
    f32*  camPos;
    f32*  camLook;
    struct RC_SRenderCtx* spRenderCtx;
    int   i;
    u8    ballInBounds;
    u8    renderBall;

    renderBall = 0;
    spRenderCtx = ViewController_GetRenderContext(gPlayers[PlayerID].viewControllerID[0]);
    ballVertexData[0][0] = 0.0f;
    ballVertexData[0][1] = gTargetMarkers[PlayerID].fSize;
    ballVertexData[0][2] = -gTargetMarkers[PlayerID].fSize;
    ballVertexData[1][0] = 0.0f;
    ballVertexData[1][1] = gTargetMarkers[PlayerID].fSize;
    ballVertexData[1][2] = gTargetMarkers[PlayerID].fSize;
    ballVertexData[2][0] = 0.0f;
    ballVertexData[2][1] = -gTargetMarkers[PlayerID].fSize;
    ballVertexData[2][2] = -gTargetMarkers[PlayerID].fSize;
    ballVertexData[3][0] = 0.0f;
    ballVertexData[3][1] = -gTargetMarkers[PlayerID].fSize;
    ballVertexData[3][2] = gTargetMarkers[PlayerID].fSize;
    shadowVertData[0][0] = gTargetMarkers[PlayerID].fShadowSize;
    shadowVertData[0][1] = 0.0f;
    shadowVertData[0][2] = -gTargetMarkers[PlayerID].fShadowSize;
    shadowVertData[1][0] = gTargetMarkers[PlayerID].fShadowSize;
    shadowVertData[1][1] = 0.0f;
    shadowVertData[1][2] = gTargetMarkers[PlayerID].fShadowSize;
    shadowVertData[2][0] = -gTargetMarkers[PlayerID].fShadowSize;
    shadowVertData[2][1] = 0.0f;
    shadowVertData[2][2] = -gTargetMarkers[PlayerID].fShadowSize;
    shadowVertData[3][0] = -gTargetMarkers[PlayerID].fShadowSize;
    shadowVertData[3][1] = 0.0f;
    shadowVertData[3][2] = gTargetMarkers[PlayerID].fShadowSize;
    if (gSession.nPaused != 0) {
        return;
    }
    if (gpGame->pfnRenderBallTarget(PlayerID)) {
        if (!(gPlayers[PlayerID].uSGFlags & PLAYER_SG_RUNNING) || gSession.nPaused != 0) {
            return;
        }
        renderBall = 1;
    }

    LLMath_CopyVec(gPlayers[PlayerID].BPtargetPos, targetPos);
    if (renderBall) {
        LLMath_Subtract(targetPos, gPlayers[PlayerID].ball.location, ballPos);
        ballDistance = Math_Sqrt(ballPos[0] * ballPos[0] + ballPos[2] * ballPos[2]);
    } else {
        LLMath_Subtract(targetPos, gPlayers[PlayerID].TeePosn, teePos);
        teeDistance = Math_Sqrt(teePos[0] * teePos[0] + teePos[2] * teePos[2]);
    }
    LLMath_Subtract(targetPos, gpGame->pPinPos, holePos);
    holeDistance = Math_Sqrt(holePos[0] * holePos[0] + holePos[2] * holePos[2]);
    ballInBounds = Ter_PointInOOBNetwork(targetPos);

    // the marker faces the camera: turned about y by the camera's heading
    currCamera = ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    camPos = CameraController_GetCameraOrigin(currCamera);
    camLook = CameraController_GetCameraLookPoint(currCamera);
    LLMath_DistanceBetween3(camPos, targetPos);
    LLMath_Subtract3(camLook, camPos, camToLook);
    camToLook[1] = 0.0f;
    if (0.0f == camToLook[0] && 0.0f == camToLook[2]) {
        return;
    }
    LLMath_Normalize3(camToLook, camToLook);
    dotP = LLMath_DotProduct3(straightVec, camToLook);
    LLMath_CrossProduct3W0(camToLook, straightVec, crossP);
    cosp = (dotP < -1.0f) ? -1.0f : ((dotP > 1.0f) ? 1.0f : dotP);
    sinp = Math_Sqrt(1.0f - cosp * cosp);
    if (crossP[1] < 0.0f) {
        sinp = -sinp;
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
        ballVerts[i][2] = cosp * ballVertexData[i][0] + sinp * ballVertexData[i][2];
        ballVerts[i][0] = -sinp * ballVertexData[i][0] + cosp * ballVertexData[i][2];
        ballVerts[i][1] = ballVertexData[i][1];
    }

    // the marker's height: kept where the camera can see it, a degree inside the top and bottom of its view
    horizFieldOfView = CA_fGetCameraFieldOfView(RC_spGetCurrentRenderCtxCamera());
    vertFieldOfView = 0.75f * horizFieldOfView
                      * VM_fGetViewportHeightOverWidth(RC_spGetCurrentRenderCtxViewport());
    LLMath_Subtract3(currCamera->vLookPoint, currCamera->vOrigin, camToLook);
    if (0.0f != camToLook[0] || 0.0f != camToLook[1] || 0.0f != camToLook[2]) {
        LLMath_Normalize3(camToLook, camToLook);
    }
    LLMath_Subtract3(targetPos, currCamera->vOrigin, camToTarget);
    lXpX = camToLook[0] * camToTarget[0];
    lZpZ = camToLook[2] * camToTarget[2];
    cosFov = cosf(vertFieldOfView / 2.0f - PI / 180.0f);
    a = cosFov * cosFov - camToLook[1] * camToLook[1];
    b = -(2.0f * lXpX * camToLook[1]) - 2.0f * lZpZ * camToLook[1];
    c = camToTarget[0] * (camToTarget[0] * (cosFov * cosFov))
        + camToTarget[2] * (camToTarget[2] * (cosFov * cosFov))
        - lXpX * lXpX - lZpZ * lZpZ - 2.0f * lXpX * lZpZ;
    sqrtb24ac = b * b - 4.0f * a * c;
    if (sqrtb24ac < 0.0f) {
        a2 = 0.0f;
    } else {
        sqrtb24ac = Math_Sqrt(sqrtb24ac);
        a2 = 2.0f * a;
    }
    if (0.0f != a2) {
        x1 = (-b + sqrtb24ac) / a2;
        x2 = (-b - sqrtb24ac) / a2;
        if (x1 < x2) {
            minViewableY = x1;
            maxViewableY = x2;
        } else {
            minViewableY = x2;
            maxViewableY = x1;
        }
    } else {
        minViewableY = -1000000.0f;
        maxViewableY = 1000000.0f;
    }
    minViewableY += camPos[1];
    maxViewableY += camPos[1];
    if (targetPos[1] < minViewableY) {
        adjustedTargetHeight = minViewableY;
    } else if (targetPos[1] > maxViewableY - gTargetMarkers[PlayerID].fBobRange) {
        adjustedTargetHeight = maxViewableY - gTargetMarkers[PlayerID].fBobRange;
    } else {
        adjustedTargetHeight = targetPos[1];
    }
    for (i = 0; i < 4; i++) {
        ballVerts[i][0] = targetPos[0] + ballVerts[i][0];
        ballVerts[i][1] = adjustedTargetHeight + ballVerts[i][1] - gTargetMarkers[PlayerID].fDrop;
        ballVerts[i][2] = targetPos[2] + ballVerts[i][2];
        ballVerts[i][3] = 1.0f;
        shadowVerts[i][0] = targetPos[0] + shadowVertData[i][0];
        shadowVerts[i][1] = targetPos[1] + shadowVertData[i][1] + gTargetMarkers[PlayerID].fShadowRaise;
        shadowVerts[i][2] = targetPos[2] + shadowVertData[i][2];
        shadowVerts[i][3] = 1.0f;
    }

    // the bob: the marker sinks and rises again; its shadow shrinks as it sinks
    if (0.0f != gTargetMarkers[PlayerID].fBobSpeed) {
        for (i = 0; i < 4; i++) {
            ballVerts[i][1] -= gTargetMarkers[PlayerID].fBob;
        }
        gTargetMarkers[PlayerID].fBob += gTargetMarkers[PlayerID].fBobSpeed;
        if (gTargetMarkers[PlayerID].fBob > gTargetMarkers[PlayerID].fBobRange
            || gTargetMarkers[PlayerID].fBob < 0.0f) {
            gTargetMarkers[PlayerID].fBobSpeed = -gTargetMarkers[PlayerID].fBobSpeed;
        }
        gTargetMarkers[PlayerID].fShadowSize = 0.07f * -gTargetMarkers[PlayerID].fBobSpeed
                                              + gTargetMarkers[PlayerID].fShadowSize;
    }
    PR_vSetCurrentColor(gPlaceBallMarkerColor);
    PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, ballVerts[0], NULL, ballUVs[0], 4);
    RenderState_SetBankTexture(gpTargetShadowTexBank, gpTargetShadowTex);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, shadowVerts[0], NULL, ballUVs[0], 4);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    PR_vSetCurrentColor(gPlaceBallTextColor);
    RenderState_Flush();

    if (!renderBall) {
        // the distances: two lines of text, the upper one three line heights above the placement point,
        // kept off the screen's top and bottom edges
        FO_vSetCurrentTextMode(0);
        if (ballInBounds && (gPlayers[PlayerID].BPtargetFlags & BPTARGET_CAN_PLACE)) {
            FO_vSetCurrentColorRGB(gPlaceBallTextColor);
        } else {
            FO_vSetCurrentColorRGB(gPlaceBallBadTextColor);
        }
        RC_vComputeRenderCtxWorldToPrimitiveCoordinate(spRenderCtx, targetPos, &textX, &textY, NULL);
        RC_vCoordPrimitiveToFrame(spRenderCtx, &textX, &textY);
        textY -= 3.0f * FO_fGetFontHeight();
        if (textY < 3.0f * FO_fGetFontHeight()) {
            textY = 3.0f * FO_fGetFontHeight();
        } else if (textY > 1.0f - 3.0f * FO_fGetFontHeight()) {
            textY = 1.0f - 3.0f * FO_fGetFontHeight();
        }
        if (renderBall) {   // never true inside the test above
            sprintf(szText, "Ball %0.0fyds", ballDistance);
        } else {
            sprintf(szText, "Tee %0.0fyds", teeDistance);
        }
        Target_DrawCenteredText(szText, textX, textY);
        textY += FO_fGetFontHeight();
        sprintf(szText, "Hole %0.0fyds", holeDistance);
        Target_DrawCenteredText(szText, textX, textY);
    }
}

// Sets up placing the ball, and speed golf's run: the placement point's heading (BProtation) faces the pin
// (speed golf then turns it to the ball), and the marker gets its usual settings.
void PlaceBall_SetupTarget(int PlayerID) {
    f32 viewVec[4];

    LLMath_Subtract(gPlayers[PlayerID].BPtargetPos, gpGame->pPinPos, viewVec);
    viewVec[1] = 0.0f;
    LLMath_Normalize(viewVec, viewVec);
    gPlayers[PlayerID].BProtation = atan2f(viewVec[2], viewVec[0]) - PI / 2.0f;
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

// The loader of the hole's placement outline (NETWORK_TYPE_PLACE_BALL). Each node is listed in
// gPlaceBallNodes, and any of its links that names the node itself is cleared.
static void PlaceBall_NetworkLoadCallback(TNetwork* netPtr) {
    int i;
    int j;
    TNode* nodePtr;

    gpPlaceBallNetwork = netPtr;
    nodePtr = netPtr->aNodes;
    gNumPlaceBallNodes = 0;
    for (i = 0; i < netPtr->nNumNodes; i++) {
        gPlaceBallNodes[i].pUnreadNode = nodePtr;
        for (j = 0; j < NUM_NODE_LINKS; j++) {
            if (nodePtr->aLinks[j] == i) {
                nodePtr->aLinks[j] = -1;
            }
        }
        gNumPlaceBallNodes++;
        nodePtr++;
    }
}

// Before a hole loads: no placement outline until its own is read.
void PlaceBall_ResetPBNetwork(void) {
    gpPlaceBallNetwork = NULL;
}

// A font's line height, as a fraction of the screen's.
static f32 FO_fGetLineHeight(FO_SFont* pFont) {
    return pFont->fLineHeight;
}

// Tells the HUD that the wind it shows needs updating.
void GUI_UpdateWindUIData(void) {
    GameMsg_Send(GAMEMSG_UPDATE_WIND);
}

// Turns a point given as fractions of the render context's view (0..1) into fractions of the whole frame.
void RC_vCoordPrimitiveToFrame(struct RC_SRenderCtx* spRenderCtx_p, f32* x, f32* y) {
    VM_SViewport* pViewport = RC_spGetRenderCtxViewport(spRenderCtx_p);

    *x = VM_fGetViewportLeft(pViewport) + *x * VM_fGetViewportWidth(pViewport);
    *y = VM_fGetViewportTop(pViewport) + *y * VM_fGetViewportHeight(pViewport);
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

// The next strings are drawn in this color (RGBA).
void FO_vSetCurrentColorRGB(const f32* xColorVector_p) {
    FO_spGetCurrentPacket()->nColor = FO_COLOR_CUSTOM;
    FO_PackColor(xColorVector_p, (u8*)&FO_spGetCurrentPacket()->color);
}

// The current font's line height, scaled as the text is drawn.
static f32 FO_fGetFontHeight(void) {
    return FO_fGetLineHeight(FO_spGetCurrentFont()) * FO_spGetCurrentPacket()->fHeightScale;
}

// The font the current text settings draw with.
static FO_SFont* FO_spGetCurrentFont(void) {
    return gpUFontState->apFonts[FO_spGetCurrentPacket()->nFont];
}
