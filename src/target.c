// target.c: the marker drawn where a shot is aimed, a human's controls that move the aim point and
// place the ball, and where a ball may be placed or dropped.

#include "game.h"
#include "camera.h"
#include "unsorted/cull.h"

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

static void TARGET_RenderBallTarget(int nPlayer);
static void Target_DrawCenteredText(char* sz, f32 fX, f32 fY);
static void PlaceBall_RenderBallTarget(int nPlayer);
static void PlaceBall_NetworkLoadCallback(TNetwork* netPtr);
static f32  FO_fGetLineHeight(FO_SFont* pFont);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Subtract(const f32* src1, const f32* src2, f32* dest);
static f32  FO_fGetFontHeight(void);
static FO_SFont* FO_spGetCurrentFont(void);

// fake match: stands in for a function the original linker stripped. Its constant, 1.0f,
// is still in the file; its body is unknown.
static f32 target_StrippedFn(f32 x) {
    return x + 1.0f;
}

// Set up when play starts (GO_vInitIG): the loader of the hole's ball-placement network, the
// marker textures ("tball" and "shadow") and the five players' marker settings.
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
// a shot whose swing has not started, the aim marker.
void TARGET_RenderMarker(int nPlayer) {
    s8 nState = GOLFERSTATE_GetCurrentState(nPlayer);

    if (GM_RenderBallTarget(nPlayer)) {
        PlaceBall_RenderBallTarget(nPlayer);
        return;
    }
    if (nState != GS_WAIT && !PLR_IsAIPlayer(nPlayer) && !GUI_IsPauseMenuOpen()
        && !GUI_IsCaddieTipWindowOpen()
        && (nState == GS_SHOT_SETUP || nState == GS_ZOOM || nState == GS_ELEVATOR
            || nState == GS_KNEE_CAM || nState == GS_SWING || nState == GS_GREEN_MORPH)
        && gPlayers[nPlayer].swing.nState == 0) {
        TARGET_RenderBallTarget(nPlayer);
    }
}

// Draws the aim marker at the target, each frame while a human lines up a shot: a sign turned to
// face the camera, bigger the further the camera is, over its shadow. For any shot but a putt or a
// chip (fPulseStep set) it is drawn three times, stacked, in three shades that keep changing
// places. Also passes the target's screen position, its height above the ball and the shot's share
// of the club's range to the HUD.
static void TARGET_RenderBallTarget(int nPlayer) {
    f32   aMarker[4][4];
    f32   aShadow[4][4];
    f32   aMarkerQuad[4][3];
    f32   aUV[16] = {0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f,
                     0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    f32   aShadowQuad[4][3];
    f32   aY2[4];
    f32   aY1[4];
    f32   aY0[4];
    f32   vFaint[4] = {1.0f, 1.0f, 1.0f, 0.125f};
    f32   vSolid[4] = {1.0f, 1.0f, 1.0f, 0.5f};
    f32   vLight[4] = {1.0f, 1.0f, 1.0f, 0.175f};
    f32   vText[4] = {0.5f, 0.5f, 0.5f, 0.5f};
    f32   vUp[4] = {0.0f, 0.0f, 1.0f, 0.0f};
    f32   vCross[4];
    f32   vPos[4];
    f32   vDir[4];
    f32   fX;
    f32   fX1;
    f32   fX2;
    f32   fY;
    f32   fCos;
    f32   fDot;
    f32   fCamDist;
    f32   fRise;
    f32   fSin;
    f32   fShare;
    f32   fDist;
    f32   fTilt;
    f32   fBob;
    f32   fScale;
    f32   fStep;
    f32   fShadow;
    f32*  pCamPos;
    f32*  pLook;
    View* pView;
    struct RC_SRenderCtx* pCamera;
    int   nX;
    int   nY;
    int   nFrame;
    int   i;
    u8    bOnScreen;

    pCamera = ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0]);
    aMarkerQuad[0][0] = 2.0f * gTargetMarkers[nPlayer].fSize;
    aMarkerQuad[0][1] = 2.0f * gTargetMarkers[nPlayer].fSize
            / ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0])->vViewScale[1];
    aMarkerQuad[0][2] = -gTargetMarkers[nPlayer].fSize;
    aMarkerQuad[1][0] = 2.0f * gTargetMarkers[nPlayer].fSize;
    aMarkerQuad[1][1] = 2.0f * gTargetMarkers[nPlayer].fSize
            / ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0])->vViewScale[1];
    aMarkerQuad[1][2] = gTargetMarkers[nPlayer].fSize;
    aMarkerQuad[2][0] = 0.0f;
    aMarkerQuad[2][1] = 0.0f;
    aMarkerQuad[2][2] = -gTargetMarkers[nPlayer].fSize;
    aMarkerQuad[3][0] = 0.0f;
    aMarkerQuad[3][1] = 0.0f;
    aMarkerQuad[3][2] = gTargetMarkers[nPlayer].fSize;
    fDist = gPlayers[nPlayer].bounceDistance;
    fShadow = gTargetMarkers[nPlayer].fShadowSize;
    aShadowQuad[0][0] = fShadow;
    aShadowQuad[0][1] = 0.0f;
    aShadowQuad[0][2] = -fShadow;
    aShadowQuad[1][0] = fShadow;
    aShadowQuad[1][1] = 0.0f;
    aShadowQuad[1][2] = fShadow;
    aShadowQuad[2][0] = -fShadow;
    aShadowQuad[2][1] = 0.0f;
    aShadowQuad[2][2] = -fShadow;
    aShadowQuad[3][0] = -fShadow;
    aShadowQuad[3][1] = 0.0f;
    aShadowQuad[3][2] = fShadow;
    LLMath_CopyVec(gPlayers[nPlayer].bouncePos, vPos);
    if (gPlayers[nPlayer].BPtargetFlags & BPTARGET_ON_CUP) {
        aShadowQuad[0][1] -= 1.0f / 9.0f;
        aShadowQuad[1][1] -= 1.0f / 9.0f;
        aShadowQuad[2][1] -= 1.0f / 9.0f;
        aShadowQuad[3][1] -= 1.0f / 9.0f;
    }

    pView = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    pCamPos = CameraController_GetCameraOrigin(pView);
    pLook = CameraController_GetCameraLookPoint(pView);
    fCamDist = LLMath_DistanceBetween3(pCamPos, vPos);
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

    // the HUD: where the target is on screen, how far above or below the ball, and the share of
    // the club's range (1..100)
    FO_vSetCurrentTextMode(0);
    FO_vSetCurrentColorRGB(vText);
    RC_vComputeRenderCtxWorldToPrimitiveCoordinate(pCamera, vPos, &fX, &fY, NULL);
    RC_vCoordPrimitiveToFrame(pCamera, &fX, &fY);
    fRise = vPos[1] - gPlayers[nPlayer].Pos[1];
    fShare = 100.0f * (gPlayers[nPlayer].targetDistance
                       / EXPERT_PlrClubDistance(nPlayer, gPlayers[nPlayer].type,
                                                gPlayers[nPlayer].club));
    if (fShare < 1.0f) {
        fShare = 1.0f;
    }
    if (fShare > 100.0f) {
        fShare = 100.0f;
    }
    if (gPlayers[nPlayer].type != SHOT_TYPE_PUTT_e) {
        if (fDist < 1.0f) {
            fDist = 1.0f;
        } else if (3.0f * fDist < 1.0f) {   // never true after the test above
            fDist = 1.0f / 3.0f;
        }
    }
    fCamDist /= 300.0f;
    if (fRise > -0.015f && fRise < 0.015f) {
        fTilt = 0.0f;
        fStep = fTilt;
    } else {
        fTilt = 3.0f * fRise;
        fStep = 36.0f * fRise;
    }
    GUI_UpdateTargetInfo(fDist, fTilt, fStep, fShare, nPlayer);

    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x7F);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetBankTexture(gpTargetBallTexBank, gpTargetBallTex);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    RenderState_Flush();
    PR_vSetCurrentUsage(PR_USAGE_3D);
    fScale = 8.0f * fCamDist + 1.0f;
    for (i = 0; i < 4; i++) {
        aMarker[i][2] = fScale * (fCos * aMarkerQuad[i][0]) + fScale * (fSin * aMarkerQuad[i][2]);
        aMarker[i][0] = fScale * (-fSin * aMarkerQuad[i][0]) + fScale * (fCos * aMarkerQuad[i][2]);
        aMarker[i][1] = fScale * aMarkerQuad[i][1];
    }
    for (i = 0; i < 4; i++) {
        aMarker[i][0] = vPos[0] + aMarker[i][0];
        aMarker[i][1] = vPos[1] + aMarker[i][1] - fScale * gTargetMarkers[nPlayer].fDrop;
        aMarker[i][2] = vPos[2] + aMarker[i][2];
        aMarker[i][3] = 1.0f;
        aShadow[i][0] = vPos[0] + aShadowQuad[i][0];
        aShadow[i][1] = vPos[1] + aShadowQuad[i][1] + gTargetMarkers[nPlayer].fShadowRaise;
        aShadow[i][2] = vPos[2] + aShadowQuad[i][2];
        aShadow[i][3] = 1.0f;
    }
    bOnScreen = RC_vComputeRenderCtxWorldToPrimitiveCoordinate(pCamera, aMarker[0], &fX1, &fY, NULL);
    RC_vCoordPrimitiveToFrame(pCamera, &fX1, &fY);
    bOnScreen &= RC_vComputeRenderCtxWorldToPrimitiveCoordinate(pCamera, aMarker[1], &fX2, &fY, NULL);
    RC_vCoordPrimitiveToFrame(pCamera, &fX2, &fY);
    fX = 0.5f * (fX1 + fX2);

    if (0.0f != gTargetMarkers[nPlayer].fPulseStep) {
        gTargetMarkers[nPlayer].fPulse -= gTargetMarkers[i].fPulseStep;
        if (gTargetMarkers[nPlayer].fPulse < 0.125f) {
            gTargetMarkers[nPlayer].nPulsePhase++;
            if (gTargetMarkers[nPlayer].nPulsePhase > 2) {
                gTargetMarkers[nPlayer].nPulsePhase = 0;
            }
            gTargetMarkers[nPlayer].fPulse = 0.5f;
        }
        nFrame = gTargetMarkers[nPlayer].nPulsePhase;
        if (nFrame == 0) {
            for (i = 0; i < 4; i++) {
                aY2[i] = aMarker[i][1];
                aY1[i] = aY2[i] - 0.5f * (fScale * gTargetMarkers[nPlayer].fBobRange);
                aY0[i] = aY1[i] - 0.5f * (fScale * gTargetMarkers[nPlayer].fBobRange);
            }
        }
        if (nFrame == 1) {
            for (i = 0; i < 4; i++) {
                aY1[i] = aMarker[i][1];
                aY2[i] = aY1[i] - 0.5f * (fScale * gTargetMarkers[nPlayer].fBobRange);
                aY0[i] = aY2[i] - 0.5f * (fScale * gTargetMarkers[nPlayer].fBobRange);
            }
        }
        if (nFrame == 2) {
            for (i = 0; i < 4; i++) {
                aY1[i] = aMarker[i][1];
                aY0[i] = aY1[i] - 0.5f * (fScale * gTargetMarkers[nPlayer].fBobRange);
                aY2[i] = aY0[i] - 0.5f * (fScale * gTargetMarkers[nPlayer].fBobRange);
            }
        }
        for (i = 0; i < 4; i++) {
            aMarker[i][1] = aY0[i];
        }
        if (bOnScreen && gPlayers[nPlayer].targetedSurfaceID != -1) {
            PR_vSetCurrentColor(vFaint);
            PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, aMarker[0], NULL, aUV, 4);
            for (i = 0; i < 4; i++) {
                aMarker[i][1] = aY1[i];
            }
            PR_vSetCurrentColor(vLight);
            PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, aMarker[0], NULL, aUV, 4);
            for (i = 0; i < 4; i++) {
                aMarker[i][1] = aY2[i];
            }
            PR_vSetCurrentColor(vSolid);
            PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, aMarker[0], NULL, aUV, 4);
        }
    } else {
        fBob = fScale * gTargetMarkers[nPlayer].fBobRange;
        aMarker[0][1] -= fBob;
        aMarker[1][1] -= fBob;
        aMarker[2][1] -= fBob;
        aMarker[3][1] -= fBob;
        if (bOnScreen && gPlayers[nPlayer].targetedSurfaceID != -1) {
            PR_vSetCurrentColor(vSolid);
            PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, aMarker[0], NULL, aUV, 4);
        }
    }
    if (bOnScreen && gPlayers[nPlayer].targetedSurfaceID != -1) {
        RenderState_SetBankTexture(gpTargetShadowTexBank, gpTargetShadowTex);
        RenderState_Flush();
        PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, aShadow[0], NULL, aUV, 4);
    }
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    RenderState_Flush();

    nX = SCREEN_WIDTH * fX;
    nY = 416.0f * fY;
    if (nY > 285) {
        nY = 285;
    }
    if (bOnScreen != gTargetMarkers[nPlayer].bOnScreen) {
        GUI_ToggleTargetInfo(gPlayers[nPlayer].nUISlot, bOnScreen);
        gTargetMarkers[nPlayer].bOnScreen = bOnScreen;
    }
    GUI_MoveTargetInfo(nX, nY, nPlayer);
}

// The aim marker's settings for the coming shot: small, still and close to the ground for putts and
// chips, bigger and pulsing for everything else.
void TARGET_SetupTarget(int nPlayer) {
    if (gPlayers[nPlayer].type == SHOT_TYPE_PUTT_e || gPlayers[nPlayer].type == SHOT_TYPE_CHIP_e) {
        gTargetMarkers[nPlayer].fBobSpeed = 0.0f;
        gTargetMarkers[nPlayer].fBob = 0.0f;
        gTargetMarkers[nPlayer].fPulseStep = 0.0f;
        gTargetMarkers[nPlayer].fPulse = 0.0f;
        gTargetMarkers[nPlayer].nPulsePhase = 0;
        gTargetMarkers[nPlayer].fDrop = -0.11f;
        gTargetMarkers[nPlayer].fBobRange = 0.0f;
        gTargetMarkers[nPlayer].fShadowSize = 0.036f;
        gTargetMarkers[nPlayer].fShadowRaise = 0.004f;
        gTargetMarkers[nPlayer].fSize = 0.1f;
        return;
    }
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

// Stops the aim point: its turn (rotationTargetMomentum) and move (distanceTargetMomentum) back to 0.
void TARGET_ResetMomentums(int nPlayer) {
    gPlayers[nPlayer].rotationTargetMomentum = 0.0f;
    gPlayers[nPlayer].distanceTargetMomentum = 0.0f;
}

// Moves a human's aim point, each frame. Its turn (rotationTargetMomentum, -1..1) swings it about
// the ball: a degree a tick at full turn, half that on a putt, slower the further the camera is
// from the ball. Its move (distanceTargetMomentum, -1..1) takes it nearer or further along the aim,
// picking the club again (not for a chip) and the power. A move past the shot's range (closer than
// 0.3 yards on a putt or chip, 5 on any other shot; further than 180 feet on a putt, 30 yards on a
// chip, else the longest usable club) is undone, and the move is parked at -1000 or 1000 so that it
// stops there. Returns 1 when either was non-zero (an undone move too).
u8 TARGET_UpdateMomentums(int nPlayer) {
    f32  fZoom;
    f32  fSin;
    f32  vToCamera[4];
    f32  fDZ;
    int  nClub;
    f32  fCameraDist;
    f32  fDX;
    f32  fAimDist;
    f32  vSaved[4];
    f32  fCos;
    f32  fTurn;
    u8   bInRange;
    u8   bMoved;
    f32  fMin;
    f32  vDir[4];
    f32  fStep;

    fStep = 0.5f;
    bInRange = 0;
    bMoved = 0;
    vec4flt_Copy3(gPlayers[nPlayer].targetPos, vSaved);
    fZoom = Camera_GetLensFovScale(
            RC_spGetRenderCtxCamera(ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])));

    // the turn eases off towards 0
    if (gPlayers[nPlayer].rotationTargetMomentum < 0.0f) {
        gPlayers[nPlayer].rotationTargetMomentum += 0.05f;
        if (gPlayers[nPlayer].rotationTargetMomentum > 0.0f) {
            gPlayers[nPlayer].rotationTargetMomentum = 0.0f;
        }
    } else if (gPlayers[nPlayer].rotationTargetMomentum > 0.0f) {
        gPlayers[nPlayer].rotationTargetMomentum -= 0.05f;
        if (gPlayers[nPlayer].rotationTargetMomentum < 0.0f) {
            gPlayers[nPlayer].rotationTargetMomentum = 0.0f;
        }
    }
    if (0.0f != gPlayers[nPlayer].rotationTargetMomentum) {
        bMoved = 1;
        fTurn = PI / 180.0f * gPlayers[nPlayer].rotationTargetMomentum;
        if (gPlayers[nPlayer].type == SHOT_TYPE_PUTT_e) {
            fTurn = PI / 360.0f * gPlayers[nPlayer].rotationTargetMomentum;
        }
        LLMath_Subtract3(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0])->vOrigin,
                    gPlayers[nPlayer].Pos, vToCamera);
        vToCamera[1] = 0.0f;
        fCameraDist = 0.05f * (f32)Math_Sqrt(LLMath_LengthSquared3(vToCamera));
        if (fCameraDist > 1.0f) {
            fTurn /= fCameraDist;
        }
        fTurn *= fZoom;
        gPlayers[nPlayer].direction += 60.0f * fTurn * gSession.fFrameTime;
        if (gPlayers[nPlayer].direction < -PI) {
            gPlayers[nPlayer].direction += 2.0f * PI;
        } else if (gPlayers[nPlayer].direction > PI) {
            gPlayers[nPlayer].direction -= 2.0f * PI;
        }
        fSin = sinf(gPlayers[nPlayer].direction);
        fCos = cosf(gPlayers[nPlayer].direction);
        fDX = -fSin * gPlayers[nPlayer].targetDistance;
        fDZ = fCos * gPlayers[nPlayer].targetDistance;
        gPlayers[nPlayer].targetPos[0] = fDX + gPlayers[nPlayer].Pos[0];
        gPlayers[nPlayer].targetPos[2] = fDZ + gPlayers[nPlayer].Pos[2];
        AICore_SetTarget(nPlayer, gPlayers[nPlayer].targetPos);
        LLMath_CopyVec(gPlayers[nPlayer].targetPos, gPlayers[nPlayer].originalTargetPos);
        Character_AlignShotWithTarget(nPlayer, 0, 1);
        GUI_UpdateShotUIData();
        GUI_UpdateWindUIData();
    }

    vec4flt_Copy3(gPlayers[nPlayer].targetPos, vSaved);
    if (1000.0f == fabsf(gPlayers[nPlayer].distanceTargetMomentum)) {
        return bMoved;
    }
    // the push eases off towards 0
    if (gPlayers[nPlayer].distanceTargetMomentum < 0.0f) {
        gPlayers[nPlayer].distanceTargetMomentum += 3.0f * gSession.fFrameTime;
        if (gPlayers[nPlayer].distanceTargetMomentum > 0.0f) {
            gPlayers[nPlayer].distanceTargetMomentum = 0.0f;
        }
    } else if (gPlayers[nPlayer].distanceTargetMomentum > 0.0f) {
        gPlayers[nPlayer].distanceTargetMomentum -= 3.0f * gSession.fFrameTime;
        if (gPlayers[nPlayer].distanceTargetMomentum < 0.0f) {
            gPlayers[nPlayer].distanceTargetMomentum = 0.0f;
        }
    }
    if (0.0f != gPlayers[nPlayer].distanceTargetMomentum) {
        if (gPlayers[nPlayer].type == SHOT_TYPE_PUTT_e
            || gPlayers[nPlayer].type == SHOT_TYPE_CHIP_e) {
            fStep = 0.2f;
            fMin = 0.3f;
        } else {
            fMin = 5.0f;
        }
        bMoved = 1;
        fStep *= gSession.fFrameTime * (60.0f * gPlayers[nPlayer].distanceTargetMomentum);
        fSin = sinf(gPlayers[nPlayer].direction);
        fCos = cosf(gPlayers[nPlayer].direction);
        fDX = fStep * -fSin;
        fDZ = fStep * fCos;
        gPlayers[nPlayer].targetPos[0] += fDX;
        gPlayers[nPlayer].targetPos[2] += fDZ;
        LLMath_Subtract3(gPlayers[nPlayer].targetPos, gPlayers[nPlayer].Pos, vDir);
        vDir[1] = 0.0f;
        fAimDist = Math_Sqrt(LLMath_LengthSquared3(vDir));
        if (gPlayers[nPlayer].distanceTargetMomentum < 0.0f && fAimDist >= fMin) {
            bInRange = 1;
        } else if (gPlayers[nPlayer].distanceTargetMomentum > 0.0f
                   && ((gPlayers[nPlayer].type == SHOT_TYPE_PUTT_e
                        && 3.0f * gPlayers[nPlayer].targetDistance < 180.0f)
                       || (gPlayers[nPlayer].type == SHOT_TYPE_CHIP_e
                           && gPlayers[nPlayer].targetDistance < 30.0f)
                       || (gPlayers[nPlayer].type != SHOT_TYPE_PUTT_e
                           && gPlayers[nPlayer].type != SHOT_TYPE_CHIP_e
                           && gPlayers[nPlayer].targetDistance
                                  < EXPERT_PlrClubDistance(nPlayer, gPlayers[nPlayer].type,
                                                           EXPERT_FindAnyClub(
                                                               nPlayer, gPlayers[nPlayer].type))))) {
            bInRange = 1;
        }
        if (bInRange) {
            AICore_SetTarget(nPlayer, gPlayers[nPlayer].targetPos);
            fSin = sinf(gPlayers[nPlayer].direction);
            fCos = cosf(gPlayers[nPlayer].direction);
            fDX = -fSin * gPlayers[nPlayer].targetDistance;
            fDZ = fCos * gPlayers[nPlayer].targetDistance;
            gPlayers[nPlayer].targetPos[0] = fDX + gPlayers[nPlayer].Pos[0];
            gPlayers[nPlayer].targetPos[2] = fDZ + gPlayers[nPlayer].Pos[2];
            AICore_SetTarget(nPlayer, gPlayers[nPlayer].targetPos);
            LLMath_CopyVec(gPlayers[nPlayer].targetPos, gPlayers[nPlayer].originalTargetPos);
            if (gPlayers[nPlayer].type != SHOT_TYPE_CHIP_e) {
                nClub = gPlayers[nPlayer].club;
                gPlayers[nPlayer].club = EXPERT_ChooseClub(nPlayer, gPlayers[nPlayer].type,
                                                            gPlayers[nPlayer].targetDistance, 1);
                if (nClub != gPlayers[nPlayer].club) {
                    GUI_ClubSelected();
                }
            }
            gPlayers[nPlayer].strength = EXPERT_ChooseStrength(nPlayer);
            Character_SelectGameClub(gPlayers[nPlayer].pCharacterAnim, gPlayers[nPlayer].club);
            Character_SelectGameShotType(gPlayers[nPlayer].pCharacterAnim, gPlayers[nPlayer].type);
            Character_AlignShotWithTarget(nPlayer, 0, 1);
            GUI_UpdateShotUIData();
            GUI_UpdateWindUIData();
        } else {
            if (gPlayers[nPlayer].distanceTargetMomentum < 0.0f) {
                gPlayers[nPlayer].distanceTargetMomentum = -1000.0f;
            } else {
                gPlayers[nPlayer].distanceTargetMomentum = 1000.0f;
            }
            vec4flt_Copy3(vSaved, gPlayers[nPlayer].targetPos);
        }
    }
    return bMoved;
}

// The D-pad is held left: the aim point's turn builds up towards -1.
void Target_RotateLeft(int nPlayer) {
    gPlayers[nPlayer].rotationTargetMomentum -= 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].rotationTargetMomentum < -1.0f) {
        gPlayers[nPlayer].rotationTargetMomentum = -1.0f;
    }
}

// The D-pad is held right: the aim point's turn builds up towards 1.
void Target_RotateRight(int nPlayer) {
    gPlayers[nPlayer].rotationTargetMomentum += 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].rotationTargetMomentum > 1.0f) {
        gPlayers[nPlayer].rotationTargetMomentum = 1.0f;
    }
}

// The D-pad is held up: the aim point's move builds up towards 1, unless it is parked at the
// far end of the range (1000).
void Target_MoveForward(int nPlayer) {
    if (1000.0f == gPlayers[nPlayer].distanceTargetMomentum) return;
    if (-1000.0f == gPlayers[nPlayer].distanceTargetMomentum) {
        gPlayers[nPlayer].distanceTargetMomentum = 0.0f;
    }
    gPlayers[nPlayer].distanceTargetMomentum += 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].distanceTargetMomentum > 1.0f) {
        gPlayers[nPlayer].distanceTargetMomentum = 1.0f;
    }
}

// The D-pad is held down: the aim point's move builds up towards -1, unless it is parked at the near
// end of the range (-1000).
void Target_MoveBack(int nPlayer) {
    if (-1000.0f == gPlayers[nPlayer].distanceTargetMomentum) return;
    if (1000.0f == gPlayers[nPlayer].distanceTargetMomentum) {
        gPlayers[nPlayer].distanceTargetMomentum = 0.0f;
    }
    gPlayers[nPlayer].distanceTargetMomentum -= 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].distanceTargetMomentum < -1.0f) {
        gPlayers[nPlayer].distanceTargetMomentum = -1.0f;
    }
}

// Whether a ball may be placed at pPos: in bounds, not in a free-drop area, on ground that takes a
// ball (not water or the cup) and slopes less than 30 degrees; then the tee box always, else a valid
// drop surface or a spot with no object or hazard near it.
static u8 PlaceBall_IsValidDropLocation(f32* pPos) {
    const TGD_MaterialInfo* pSurface;
    f32          vNormal[4];

    Ter_GetSupportingGroundData(Ter_GetTGD(), pPos, &pSurface, vNormal);
    if (Ter_PointInOOBNetwork(pPos) && !Ter_PointInFreeDropNetwork(pPos) && pSurface != NULL
        && (pSurface->flags & MATERIAL_BALL_CAN_LIE) && pSurface->lieID != SURFCLASS_WATER_e
        && pSurface->lieID != SURFCLASS_WATER_OOB_e && pSurface->lieID != SURFCLASS_CUP_e
        && fabsf(vNormal[1]) > 0.86603f) {
        if (pSurface->lieID == SURFCLASS_TEE_e || Ter_IsValidDropSurface(pSurface - gSurfaceTypes)
            || !Ter_CheckObjectAndHazardObstruction(pPos, 1.5f, 0, 1, 2.0f, 1, 0.577f)) {
            return 1;
        }
    }
    return 0;
}

// Puts the placement point over pPos, on the ground if there is any there.
void PlaceBall_Set(int nPlayer, f32* pPos) {
    f32 fHeight;

    gPlayers[nPlayer].BPtargetPos[0] = pPos[0];
    gPlayers[nPlayer].BPtargetPos[2] = pPos[2];
    fHeight = CamScript_GuessBestPlayableHeight(gPlayers[nPlayer].BPtargetPos, NULL);
    if (TER_NO_GROUND != fHeight) {
        gPlayers[nPlayer].BPtargetPos[1] = 0.001f + fHeight;
    }
}

// Stops the aim point and flags whether the ball can be placed at BPtargetPos.
void PlaceBall_ResetMomentums(int nPlayer) {
    gPlayers[nPlayer].rotationTargetMomentum = 0.0f;
    gPlayers[nPlayer].distanceTargetMomentum = 0.0f;
    if (PlaceBall_IsValidDropLocation(gPlayers[nPlayer].BPtargetPos)) {
        gPlayers[nPlayer].BPtargetFlags |= BPTARGET_CAN_PLACE;
    } else {
        gPlayers[nPlayer].BPtargetFlags &= ~BPTARGET_CAN_PLACE;
    }
}

// Inside the hole's placement outline, or, with none loaded, the in-bounds outlines; with an
// outline, a point outside it still counts when some in-bounds outline holds it.
u8 PlaceBall_CheckInBounds(f32* pPos) {
    if (gpPlaceBallNetwork != NULL) {
        if (wn_PnPoly(pPos, gpPlaceBallNetwork, gpPlaceBallNetwork->nNumNodes)) {
            return 1;
        }
        if (Ter_iNumOOBNetworksLoaded() > 0) {
            return Ter_PointInOOBNetwork(pPos);
        }
        return 0;
    }
    return Ter_PointInOOBNetwork(pPos);
}

// The hole's placement outline, NULL when it has none.
TNetwork* PlaceBall_GetPlaceBallNetwork(void) {
    return gpPlaceBallNetwork;
}

// Moves the placement point, each frame while the ball is being placed: BPXdistanceTargetMomentum and
// BPZdistanceTargetMomentum (its push, -1..1) ease off by 0.05 and move it, scaled by fSpeed and by the
// surface under it (slow in sand and rough, fast on a cart path; always 1 in practice);
// BProtationTargetMomentum turns the heading BProtation. A spot outside the placement outline is
// retried turned 15, 30 .. 90 degrees either way; with none inside, it stops. Then flags whether the
// ball can be placed there. Returns 0 only when it was stopped.
u8 PlaceBall_UpdateMomentums(int nPlayer, f32 fSpeed) {
    const TGD_MaterialInfo* pSurface;
    f32          vPos[3];
    f32          fTicks;
    f32          fStep;
    f32          fGround;
    f32          fZ;
    f32          fX;
    f32          fBaseX;
    f32          fBaseZ;
    f32          fSin;
    f32          fCos;
    f32          fTurn;
    f32          fAngle;
    f32          fHeading;
    u8           bMoved;

    if (GM_GetModeType() != GM_Practice_mode) {
        pSurface = Ter_GetSupportingWorldMaterial(gPlayers[nPlayer].ball.pCourse,
                                                  gPlayers[nPlayer].BPtargetPos);
        switch (pSurface != NULL ? pSurface->lieID : SURFCLASS_NONE_e) {
        case SURFCLASS_TEE_e:
        case SURFCLASS_FAIRWAY_e:
        case SURFCLASS_GREEN_e:
        case SURFCLASS_FRINGE_e:
            fGround = 1.0f;
            break;
        case SURFCLASS_ROUGH_e:
        case SURFCLASS_SAND_KEEPS_ROW_e:
            fGround = 0.85f;
            break;
        case SURFCLASS_THICK_ROUGH_e:
            fGround = 0.7f;
            break;
        case SURFCLASS_SAND_e:
            fGround = 0.5f;
            break;
        case SURFCLASS_WATER_e:
        case SURFCLASS_HIDES_BALL_e:
        case SURFCLASS_WATER_OOB_e:
            fGround = 0.5f;
            break;
        case SURFCLASS_CARTPATH_e:
            fGround = 1.2f;
            break;
        case SURFCLASS_NOT_PLAYABLE_e:
            if (pSurface->rolling <= 0.9f) {
                fGround = 1.0f;
            } else if (pSurface->rolling <= 1.0f) {
                fGround = 0.85f;
            } else {
                fGround = 0.5f;
            }
            break;
        default:
            fGround = 1.0f;
            break;
        }
    } else {
        fGround = 1.0f;
    }

    // the frame's length in ticks
    fTicks = 59.94f / 60.0f;
    fTicks *= 59.94f * gSession.fFrameTime;
    fStep = -0.5f;
    fStep *= fTicks;
    fStep *= fSpeed;
    fStep *= fGround;

    if (gPlayers[nPlayer].BPXdistanceTargetMomentum < 0.0f) {
        gPlayers[nPlayer].BPXdistanceTargetMomentum += 0.05f;
        if (gPlayers[nPlayer].BPXdistanceTargetMomentum > 0.0f) {
            gPlayers[nPlayer].BPXdistanceTargetMomentum = 0.0f;
        }
    } else if (gPlayers[nPlayer].BPXdistanceTargetMomentum > 0.0f) {
        gPlayers[nPlayer].BPXdistanceTargetMomentum -= 0.05f;
        if (gPlayers[nPlayer].BPXdistanceTargetMomentum < 0.0f) {
            gPlayers[nPlayer].BPXdistanceTargetMomentum = 0.0f;
        }
    }
    fX = fStep * gPlayers[nPlayer].BPXdistanceTargetMomentum;
    gPlayers[nPlayer].vMoveStep[0] = fX;

    if (gPlayers[nPlayer].BPZdistanceTargetMomentum < 0.0f) {
        gPlayers[nPlayer].BPZdistanceTargetMomentum += 0.05f;
        if (gPlayers[nPlayer].BPZdistanceTargetMomentum > 0.0f) {
            gPlayers[nPlayer].BPZdistanceTargetMomentum = 0.0f;
        }
    } else if (gPlayers[nPlayer].BPZdistanceTargetMomentum > 0.0f) {
        gPlayers[nPlayer].BPZdistanceTargetMomentum -= 0.05f;
        if (gPlayers[nPlayer].BPZdistanceTargetMomentum < 0.0f) {
            gPlayers[nPlayer].BPZdistanceTargetMomentum = 0.0f;
        }
    }
    fZ = fStep * gPlayers[nPlayer].BPZdistanceTargetMomentum;
    bMoved = 1;
    gPlayers[nPlayer].vMoveStep[2] = fZ;

    if (gPlayers[nPlayer].BProtationTargetMomentum < 0.0f) {
        gPlayers[nPlayer].BProtationTargetMomentum += 0.05f;
        if (gPlayers[nPlayer].BProtationTargetMomentum > 0.0f) {
            gPlayers[nPlayer].BProtationTargetMomentum = 0.0f;
        }
    } else if (gPlayers[nPlayer].BProtationTargetMomentum > 0.0f) {
        gPlayers[nPlayer].BProtationTargetMomentum -= 0.05f;
        if (gPlayers[nPlayer].BProtationTargetMomentum < 0.0f) {
            gPlayers[nPlayer].BProtationTargetMomentum = 0.0f;
        }
    }
    if (0.0f != gPlayers[nPlayer].BProtationTargetMomentum) {
        fTurn = 2.0f * (fTicks * (PI / 180.0f * gPlayers[nPlayer].BProtationTargetMomentum));
        gPlayers[nPlayer].BProtation += fTurn;
        if (gPlayers[nPlayer].BProtation < -PI) {
            gPlayers[nPlayer].BProtation += 2.0f * PI;
        } else if (gPlayers[nPlayer].BProtation > PI) {
            gPlayers[nPlayer].BProtation -= 2.0f * PI;
        }
        bMoved = 1;
    }

    if (bMoved) {
        fHeading = gPlayers[nPlayer].BProtation;
        fSin = sinf(fHeading);
        fCos = cosf(fHeading);
        fBaseX = gPlayers[nPlayer].BPtargetPos[0];
        fBaseZ = gPlayers[nPlayer].BPtargetPos[2];
        vPos[0] = fZ * -fSin + fBaseX + fX * fCos;
        vPos[2] = fZ * fCos + fBaseZ + fX * fSin;
        if (PlaceBall_CheckInBounds(vPos)) {
        place:
            gPlayers[nPlayer].BPtargetPos[0] = vPos[0];
            gPlayers[nPlayer].BPtargetPos[2] = vPos[2];
            PlaceBall_Set(nPlayer, gPlayers[nPlayer].BPtargetPos);
        } else {
            // outside: try the step turned further and further either way
            for (fAngle = 15.0f; fAngle <= 90.0f; fAngle += 15.0f) {
                fTurn = PI / 180.0f * fAngle;
                fHeading = fTurn + gPlayers[nPlayer].BProtation;
                if (fHeading > PI) {
                    fHeading -= 2.0f * PI;
                }
                fSin = sinf(fHeading);
                fCos = cosf(fHeading);
                vPos[0] = fZ * -fSin + fBaseX + fX * fCos;
                vPos[2] = fZ * fCos + fBaseZ + fX * fSin;
                if (PlaceBall_CheckInBounds(vPos)) {
                    gPlayers[nPlayer].BPZdistanceTargetMomentum = 0.0f;
                    goto place;  // fake match: the placing code is shared by a jump into it
                }
                fHeading = gPlayers[nPlayer].BProtation - fTurn;
                if (fHeading < -PI) {
                    fHeading += 2.0f * PI;
                }
                fSin = sinf(fHeading);
                fCos = cosf(fHeading);
                vPos[0] = fZ * -fSin + fBaseX + fX * fCos;
                vPos[2] = fZ * fCos + fBaseZ + fX * fSin;
                if (PlaceBall_CheckInBounds(vPos)) {
                    gPlayers[nPlayer].BPZdistanceTargetMomentum = 0.0f;
                    goto place;  // fake match: the same
                }
            }
            bMoved = 0;
            gPlayers[nPlayer].BPXdistanceTargetMomentum = 0.0f;
            gPlayers[nPlayer].BPZdistanceTargetMomentum = 0.0f;
            gPlayers[nPlayer].BProtationTargetMomentum = 0.0f;
        }
    }
    if (PlaceBall_IsValidDropLocation(gPlayers[nPlayer].BPtargetPos)) {
        gPlayers[nPlayer].BPtargetFlags |= BPTARGET_CAN_PLACE;
    } else {
        gPlayers[nPlayer].BPtargetFlags &= ~BPTARGET_CAN_PLACE;
    }
    return bMoved;
}

// The D-pad is held up: the placement point's forward push (BPZdistanceTargetMomentum) builds up towards 1.
// This and the next three do nothing while nRunDelay is -1.
void PlaceBall_MoveForward(int nPlayer) {
    if (gPlayers[nPlayer].nRunDelay == -1) return;
    if (1000.0f == gPlayers[nPlayer].BPZdistanceTargetMomentum) return;
    if (-1000.0f == gPlayers[nPlayer].BPZdistanceTargetMomentum) {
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
    if (-1000.0f == gPlayers[nPlayer].BPZdistanceTargetMomentum) return;
    if (1000.0f == gPlayers[nPlayer].BPZdistanceTargetMomentum) {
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
    if (1000.0f == gPlayers[nPlayer].BPXdistanceTargetMomentum) return;
    if (-1000.0f == gPlayers[nPlayer].BPXdistanceTargetMomentum) {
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
    if (-1000.0f == gPlayers[nPlayer].BPXdistanceTargetMomentum) return;
    if (1000.0f == gPlayers[nPlayer].BPXdistanceTargetMomentum) {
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
