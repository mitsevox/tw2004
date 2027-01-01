// target.c (TW06's target.c, golf/ai/target.c): the aim marker drawn at the target, a human's
// aim-point and ball-placement controls, and where a ball may be placed or dropped (TW06's
// PlaceBall_* functions). The machine-style code near the end is the sweep's.

#include "game.h"
#include "camera.h"
#include "unsorted/cull.h"

// .bss / .sbss: defined in reverse address order
TPlaceNode gPlaceBallNodes[85];
TargetMarker lbl_801D5BF0[5];
s32 gNumPlaceBallNodes;
TexEntry* lbl_80281E40;
TexBank* lbl_80281E3C;
TexEntry* lbl_80281E38;
TexBank* lbl_80281E34;
TNetwork* lbl_80281E30;

void TARGET_Init(void);
void fn_80067CD4(int nPlayer);
void TARGET_RenderBallTarget(int nPlayer);
void TARGET_ResetMomentums(int nPlayer);
void fn_800690C0(int nPlayer);
void fn_80069104(int nPlayer);
void fn_80069148(int nPlayer);
void fn_800691B0(int nPlayer);
void PlaceBall_ResetMomentums(int nPlayer);
void fn_80069A84(int nPlayer);
void fn_80069AFC(int nPlayer);
void fn_80069B74(int nPlayer);
void fn_80069BEC(int nPlayer);
void PlaceBall_RenderBallTarget(int nPlayer);
void fn_8006A7A8(TNetwork* netPtr);
void fn_8006A8B0(void);
void fn_8006A964(f32* pA, f32* pB, f32* pOut);
void fn_8006A988(f32* pA, f32* pB, f32* pOut);
f32  fn_8006A9FC(void);
LLFont* fn_8006AA3C(void);

// fake match: stands in for a function the original linker stripped. The file's pool starts with
// 1.0f (0x80283778), before the 0.01f TARGET_Init uses first; its body is unknown.
static f32 target_StrippedFn(f32 x) {
    return x + 1.0f;
}

// Set up when play starts (GO_vInitIG): the loader of the hole's ball-placement network, the
// marker textures ("tball" and "shadow") and the five players' marker settings.
void TARGET_Init(void) {
    u64 textureID;
    int i;

    Network_RegisterLoadNetworkCallback(NETWORK_TYPE_PLACE_BALL, fn_8006A7A8);
    lbl_80281E30 = NULL;
    textureID = FEtm_PackName("tball");
    TG_iFindTextureGroupAndTexture(textureID, &lbl_80281E3C, &lbl_80281E40);
    textureID = FEtm_PackName("shadow");
    TG_iFindTextureGroupAndTexture(textureID, &lbl_80281E34, &lbl_80281E38);
    for (i = 0; i < 5; i++) {
        lbl_801D5BF0[i].f0 = 0.01f;
        lbl_801D5BF0[i].f4 = 0.0f;
        lbl_801D5BF0[i].f8 = 0.04f;
        lbl_801D5BF0[i].fC = 0.5f;
        lbl_801D5BF0[i].n10 = 0;
        lbl_801D5BF0[i].f14 = -0.6f;
        lbl_801D5BF0[i].f18 = 0.3f;
        lbl_801D5BF0[i].f1C = 0.5f;
        lbl_801D5BF0[i].f20 = 0.2f;
        lbl_801D5BF0[i].f24 = 0.2f;
    }
}

f32  Camera_GetLensFovScale(CamLens* pLens);      // char.c: the lens's fB0
void GUI_ClubSelected(void);

// Each frame: while the ball is being placed, the placement cursor; otherwise, for a human
// lining up a shot (states 2..4, 8..10) before the swing starts, the aim marker.
void fn_80067CD4(int nPlayer) {
    // fake match: the state is kept as returned and narrowed at each test (the states fit an s8);
    // states 2..4 are one unsigned range test
    int nState = GOLFERSTATE_GetCurrentState(nPlayer);

    if (GM_RenderBallTarget(nPlayer)) {
        PlaceBall_RenderBallTarget(nPlayer);
        return;
    }
    if ((s8)nState != GS_WAIT && !Player_IsCPU(nPlayer) && !GUI_IsPauseMenuOpen()
        && !GUI_IsCaddieTipWindowOpen()
        && ((u8)(nState - GS_SHOT_SETUP) <= GS_ELEVATOR - GS_SHOT_SETUP || (s8)nState == GS_KNEE_CAM
            || (s8)nState == GS_SWING || (s8)nState == GS_GREEN_MORPH)
        && gPlayers[nPlayer].swing.nState == 0) {
        TARGET_RenderBallTarget(nPlayer);
    }
}

void GUI_MoveTargetInfo(int a, int b, int nPlayer);                       // GameMessages.c
void GUI_UpdateTargetInfo(int nPlayer, f32 a, f32 b, f32 c, f32 d);          // GameMessages.c

// The aim marker at the target, each frame while a human lines up a shot: a sign turned to face
// the camera, bigger the further the camera is, and its shadow; with f8 set it is drawn three
// times, stacked, in three shades that change places each time fC (from 0.5, less f8 a frame)
// drops below 0.125. Passes the target's screen position, its height above the ball and the
// shot's share of the club's range to the HUD (GameMessages.c).
void TARGET_RenderBallTarget(int nPlayer) {
    f32   aMarker[4][4];
    f32   aShadow[4][4];
    f32   aMarkerQuad[4][3];
    f32   aUV[16] = {0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f,
                     0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    f32   aShadowQuad[4][3];
    f32   aY2[4];
    f32   aY1[4];
    f32   aY0[4];
    f32   aFaint[4] = {1.0f, 1.0f, 1.0f, 0.125f};
    f32   aSolid[4] = {1.0f, 1.0f, 1.0f, 0.5f};
    f32   aLight[4] = {1.0f, 1.0f, 1.0f, 0.175f};
    f32   aText[4] = {0.5f, 0.5f, 0.5f, 0.5f};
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
    void* pCamera;
    int   nX;
    int   nY;
    int   nFrame;
    int   i;
    u8    bOnScreen;

    pCamera = ViewController_GetRenderContext(gPlayers[nPlayer].nView[0]);
    aMarkerQuad[0][0] = 2.0f * lbl_801D5BF0[nPlayer].f24;
    aMarkerQuad[0][1] = 2.0f * lbl_801D5BF0[nPlayer].f24
            / ViewController_GetCameraControl(gPlayers[nPlayer].nView[0])->vViewScale[1];
    aMarkerQuad[0][2] = -lbl_801D5BF0[nPlayer].f24;
    aMarkerQuad[1][0] = 2.0f * lbl_801D5BF0[nPlayer].f24;
    aMarkerQuad[1][1] = 2.0f * lbl_801D5BF0[nPlayer].f24
            / ViewController_GetCameraControl(gPlayers[nPlayer].nView[0])->vViewScale[1];
    aMarkerQuad[1][2] = lbl_801D5BF0[nPlayer].f24;
    aMarkerQuad[2][0] = 0.0f;
    aMarkerQuad[2][1] = 0.0f;
    aMarkerQuad[2][2] = -lbl_801D5BF0[nPlayer].f24;
    aMarkerQuad[3][0] = 0.0f;
    aMarkerQuad[3][1] = 0.0f;
    aMarkerQuad[3][2] = lbl_801D5BF0[nPlayer].f24;
    fDist = gPlayers[nPlayer].fDistance2;
    fShadow = lbl_801D5BF0[nPlayer].f1C;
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
    LLMath_CopyVec(gPlayers[nPlayer].vTargetCopy, vPos);
    if (gPlayers[nPlayer].uTargetFlags & 2) {
        aShadowQuad[0][1] -= 1.0f / 9.0f;
        aShadowQuad[1][1] -= 1.0f / 9.0f;
        aShadowQuad[2][1] -= 1.0f / 9.0f;
        aShadowQuad[3][1] -= 1.0f / 9.0f;
    }

    pView = ViewController_GetCameraControl(gPlayers[nPlayer].nView[0]);
    pCamPos = CameraController_GetCameraOrigin(pView);
    pLook = CameraController_GetCameraLookPoint(pView);
    fCamDist = LLMath_DistanceBetween3(pCamPos, vPos);
    fn_8006A964(pLook, pCamPos, vDir);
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
    fn_80012C84_SetFlags(0);
    fn_8006A9AC(aText);
    RC_vComputeRenderCtxWorldToPrimitiveCoordinate(pCamera, vPos, &fX, &fY, NULL);
    fn_8006A8D4(pCamera, &fX, &fY);
    fRise = vPos[1] - gPlayers[nPlayer].vBall[1];
    fShare = 100.0f * (gPlayers[nPlayer].fDistance
                       / AI_MaxDistance(nPlayer, gPlayers[nPlayer].nShotKind, gPlayers[nPlayer].nClub));
    if (fShare < 1.0f) {
        fShare = 1.0f;
    }
    if (fShare > 100.0f) {
        fShare = 100.0f;
    }
    if (gPlayers[nPlayer].nShotKind != 0) {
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
    GUI_UpdateTargetInfo(nPlayer, fDist, fTilt, fStep, fShare);

    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x7F);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetBlendFactors(4, 5);
    RenderState_SetBankTexture(lbl_80281E3C, lbl_80281E40);
    RenderState_SetDrawFlags(0x50);
    RenderState_Flush();
    RenderView_SetUseCurrentMatrices(1);
    fScale = 8.0f * fCamDist + 1.0f;
    for (i = 0; i < 4; i++) {
        aMarker[i][2] = fScale * (fCos * aMarkerQuad[i][0]) + fScale * (fSin * aMarkerQuad[i][2]);
        aMarker[i][0] = fScale * (-fSin * aMarkerQuad[i][0]) + fScale * (fCos * aMarkerQuad[i][2]);
        aMarker[i][1] = fScale * aMarkerQuad[i][1];
    }
    for (i = 0; i < 4; i++) {
        aMarker[i][0] = vPos[0] + aMarker[i][0];
        aMarker[i][1] = vPos[1] + aMarker[i][1] - fScale * lbl_801D5BF0[nPlayer].f14;
        aMarker[i][2] = vPos[2] + aMarker[i][2];
        aMarker[i][3] = 1.0f;
        aShadow[i][0] = vPos[0] + aShadowQuad[i][0];
        aShadow[i][1] = vPos[1] + aShadowQuad[i][1] + lbl_801D5BF0[nPlayer].f20;
        aShadow[i][2] = vPos[2] + aShadowQuad[i][2];
        aShadow[i][3] = 1.0f;
    }
    bOnScreen = RC_vComputeRenderCtxWorldToPrimitiveCoordinate(pCamera, aMarker[0], &fX1, &fY, NULL);
    fn_8006A8D4(pCamera, &fX1, &fY);
    bOnScreen &= RC_vComputeRenderCtxWorldToPrimitiveCoordinate(pCamera, aMarker[1], &fX2, &fY, NULL);
    fn_8006A8D4(pCamera, &fX2, &fY);
    fX = 0.5f * (fX1 + fX2);

    if (0.0f != lbl_801D5BF0[nPlayer].f8) {
        // EA bug: steps by marker i's f8, i being 4 after the loop above, not the player's
        lbl_801D5BF0[nPlayer].fC -= lbl_801D5BF0[i].f8;
        if (lbl_801D5BF0[nPlayer].fC < 0.125f) {
            lbl_801D5BF0[nPlayer].n10++;
            if (lbl_801D5BF0[nPlayer].n10 > 2) {
                lbl_801D5BF0[nPlayer].n10 = 0;
            }
            lbl_801D5BF0[nPlayer].fC = 0.5f;
        }
        nFrame = lbl_801D5BF0[nPlayer].n10;
        if (nFrame == 0) {
            for (i = 0; i < 4; i++) {
                aY2[i] = aMarker[i][1];
                aY1[i] = aY2[i] - 0.5f * (fScale * lbl_801D5BF0[nPlayer].f18);
                aY0[i] = aY1[i] - 0.5f * (fScale * lbl_801D5BF0[nPlayer].f18);
            }
        }
        if (nFrame == 1) {
            for (i = 0; i < 4; i++) {
                aY1[i] = aMarker[i][1];
                aY2[i] = aY1[i] - 0.5f * (fScale * lbl_801D5BF0[nPlayer].f18);
                aY0[i] = aY2[i] - 0.5f * (fScale * lbl_801D5BF0[nPlayer].f18);
            }
        }
        if (nFrame == 2) {
            for (i = 0; i < 4; i++) {
                aY1[i] = aMarker[i][1];
                aY0[i] = aY1[i] - 0.5f * (fScale * lbl_801D5BF0[nPlayer].f18);
                aY2[i] = aY0[i] - 0.5f * (fScale * lbl_801D5BF0[nPlayer].f18);
            }
        }
        for (i = 0; i < 4; i++) {
            aMarker[i][1] = aY0[i];
        }
        if (bOnScreen && gPlayers[nPlayer].nSurface != -1) {
            RenderView_SetColor(aFaint);
            RenderView_DrawPrimitive(0x98, aMarker[0], NULL, aUV, 4);
            for (i = 0; i < 4; i++) {
                aMarker[i][1] = aY1[i];
            }
            RenderView_SetColor(aLight);
            RenderView_DrawPrimitive(0x98, aMarker[0], NULL, aUV, 4);
            for (i = 0; i < 4; i++) {
                aMarker[i][1] = aY2[i];
            }
            RenderView_SetColor(aSolid);
            RenderView_DrawPrimitive(0x98, aMarker[0], NULL, aUV, 4);
        }
    } else {
        fBob = fScale * lbl_801D5BF0[nPlayer].f18;
        aMarker[0][1] -= fBob;
        aMarker[1][1] -= fBob;
        aMarker[2][1] -= fBob;
        aMarker[3][1] -= fBob;
        if (bOnScreen && gPlayers[nPlayer].nSurface != -1) {
            RenderView_SetColor(aSolid);
            RenderView_DrawPrimitive(0x98, aMarker[0], NULL, aUV, 4);
        }
    }
    if (bOnScreen && gPlayers[nPlayer].nSurface != -1) {
        RenderState_SetBankTexture(lbl_80281E34, lbl_80281E38);
        RenderState_Flush();
        RenderView_DrawPrimitive(0x98, aShadow[0], NULL, aUV, 4);
    }
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    RenderState_Flush();

    nX = 512.0f * fX;
    nY = 416.0f * fY;
    if (nY > 285) {
        nY = 285;
    }
    if (bOnScreen != lbl_801D5BF0[nPlayer].b28) {
        fn_80062C80(gPlayers[nPlayer].nUISlot, bOnScreen);
        lbl_801D5BF0[nPlayer].b28 = bOnScreen;
    }
    GUI_MoveTargetInfo(nX, nY, nPlayer);
}

// The marker's settings for the coming shot: one set for putts and shot kind 2, another for
// everything else.
void TARGET_SetupTarget(int nPlayer) {
    if (gPlayers[nPlayer].nShotKind == 0 || gPlayers[nPlayer].nShotKind == 2) {
        lbl_801D5BF0[nPlayer].f0 = 0.0f;
        lbl_801D5BF0[nPlayer].f4 = 0.0f;
        lbl_801D5BF0[nPlayer].f8 = 0.0f;
        lbl_801D5BF0[nPlayer].fC = 0.0f;
        lbl_801D5BF0[nPlayer].n10 = 0;
        lbl_801D5BF0[nPlayer].f14 = -0.11f;
        lbl_801D5BF0[nPlayer].f18 = 0.0f;
        lbl_801D5BF0[nPlayer].f1C = 0.036f;
        lbl_801D5BF0[nPlayer].f20 = 0.004f;
        lbl_801D5BF0[nPlayer].f24 = 0.1f;
        return;
    }
    lbl_801D5BF0[nPlayer].f0 = 0.01f;
    lbl_801D5BF0[nPlayer].f4 = 0.0f;
    lbl_801D5BF0[nPlayer].f8 = 0.04f;
    lbl_801D5BF0[nPlayer].fC = 0.5f;
    lbl_801D5BF0[nPlayer].n10 = 0;
    lbl_801D5BF0[nPlayer].f14 = -0.6f;
    lbl_801D5BF0[nPlayer].f18 = 0.3f;
    lbl_801D5BF0[nPlayer].f1C = 0.5f;
    lbl_801D5BF0[nPlayer].f20 = 0.2f;
    lbl_801D5BF0[nPlayer].f24 = 0.2f;
}

// Stops the aim point: its turn and move inputs (rotationTargetMomentum, distanceTargetMomentum) back to 0.
void TARGET_ResetMomentums(int nPlayer) {
    gPlayers[nPlayer].rotationTargetMomentum = 0.0f;
    gPlayers[nPlayer].distanceTargetMomentum = 0.0f;
}

// A human moving the aim point with the stick: rotationTargetMomentum turns it about the ball (a degree a
// tick at
// full stick, half that on a putt; slower the further the camera is from the ball), distanceTargetMomentum
// moves
// it nearer or further along the aim, re-picking the club (not on shot kind 2) and the power. A
// move past the shot's range (closer than 0.3 or 5, further than 180 feet on a putt, 30 on shot
// kind 2, else the longest usable club) is undone and distanceTargetMomentum parked at -1000 or 1000, where
// later
// calls skip it. Returns 1 when either input was non-zero (an undone move too).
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
    Vec3Copy(gPlayers[nPlayer].vTarget, vSaved);
    fZoom = Camera_GetLensFovScale(
            Camera_GetLens(ViewController_GetRenderContext(gPlayers[nPlayer].nView[0])));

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
        if (gPlayers[nPlayer].nShotKind == 0) {
            fTurn = PI / 360.0f * gPlayers[nPlayer].rotationTargetMomentum;
        }
        fn_8006A964(ViewController_GetCameraControl(gPlayers[nPlayer].nView[0])->vOrigin,
                    gPlayers[nPlayer].vBall, vToCamera);
        vToCamera[1] = 0.0f;
        fCameraDist = 0.05f * (f32)Math_Sqrt(LLMath_LengthSquared3(vToCamera));
        if (fCameraDist > 1.0f) {
            fTurn /= fCameraDist;
        }
        fTurn *= fZoom;
        gPlayers[nPlayer].fAim += 60.0f * fTurn * gSession.fFrameTime;
        if (gPlayers[nPlayer].fAim < -PI) {
            gPlayers[nPlayer].fAim += 2.0f * PI;
        } else if (gPlayers[nPlayer].fAim > PI) {
            gPlayers[nPlayer].fAim -= 2.0f * PI;
        }
        fSin = sinf(gPlayers[nPlayer].fAim);
        fCos = cosf(gPlayers[nPlayer].fAim);
        fDX = -fSin * gPlayers[nPlayer].fDistance;
        fDZ = fCos * gPlayers[nPlayer].fDistance;
        gPlayers[nPlayer].vTarget[0] = fDX + gPlayers[nPlayer].vBall[0];
        gPlayers[nPlayer].vTarget[2] = fDZ + gPlayers[nPlayer].vBall[2];
        fn_8002BDEC_SetTarget(nPlayer, gPlayers[nPlayer].vTarget);
        LLMath_CopyVec(gPlayers[nPlayer].vTarget, gPlayers[nPlayer].vTarget2);
        Character_AlignShotWithTarget(nPlayer, 0, 1);
        fn_80062C38();
        fn_8006A8B0();
    }

    Vec3Copy(gPlayers[nPlayer].vTarget, vSaved);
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
        if (gPlayers[nPlayer].nShotKind == 0 || gPlayers[nPlayer].nShotKind == 2) {
            fStep = 0.2f;
            fMin = 0.3f;
        } else {
            fMin = 5.0f;
        }
        bMoved = 1;
        fStep *= gSession.fFrameTime * (60.0f * gPlayers[nPlayer].distanceTargetMomentum);
        fSin = sinf(gPlayers[nPlayer].fAim);
        fCos = cosf(gPlayers[nPlayer].fAim);
        fDX = fStep * -fSin;
        fDZ = fStep * fCos;
        gPlayers[nPlayer].vTarget[0] += fDX;
        gPlayers[nPlayer].vTarget[2] += fDZ;
        fn_8006A964(gPlayers[nPlayer].vTarget, gPlayers[nPlayer].vBall, vDir);
        vDir[1] = 0.0f;
        fAimDist = Math_Sqrt(LLMath_LengthSquared3(vDir));
        if (gPlayers[nPlayer].distanceTargetMomentum < 0.0f && fAimDist >= fMin) {
            bInRange = 1;
        } else if (gPlayers[nPlayer].distanceTargetMomentum > 0.0f
                   && ((gPlayers[nPlayer].nShotKind == 0 && 3.0f * gPlayers[nPlayer].fDistance < 180.0f)
                       || (gPlayers[nPlayer].nShotKind == 2 && gPlayers[nPlayer].fDistance < 30.0f)
                       || (gPlayers[nPlayer].nShotKind != 0 && gPlayers[nPlayer].nShotKind != 2
                           && gPlayers[nPlayer].fDistance
                                  < AI_MaxDistance(nPlayer, gPlayers[nPlayer].nShotKind,
                                                   AI_FirstUsableClub(nPlayer,
                                                                      gPlayers[nPlayer].nShotKind))))) {
            bInRange = 1;
        }
        if (bInRange) {
            fn_8002BDEC_SetTarget(nPlayer, gPlayers[nPlayer].vTarget);
            fSin = sinf(gPlayers[nPlayer].fAim);
            fCos = cosf(gPlayers[nPlayer].fAim);
            fDX = -fSin * gPlayers[nPlayer].fDistance;
            fDZ = fCos * gPlayers[nPlayer].fDistance;
            gPlayers[nPlayer].vTarget[0] = fDX + gPlayers[nPlayer].vBall[0];
            gPlayers[nPlayer].vTarget[2] = fDZ + gPlayers[nPlayer].vBall[2];
            fn_8002BDEC_SetTarget(nPlayer, gPlayers[nPlayer].vTarget);
            LLMath_CopyVec(gPlayers[nPlayer].vTarget, gPlayers[nPlayer].vTarget2);
            if (gPlayers[nPlayer].nShotKind != 2) {
                nClub = gPlayers[nPlayer].nClub;
                gPlayers[nPlayer].nClub = AI_ClubForShot(nPlayer, gPlayers[nPlayer].nShotKind, 1,
                                                         gPlayers[nPlayer].fDistance);
                if (nClub != gPlayers[nPlayer].nClub) {
                    GUI_ClubSelected();
                }
            }
            gPlayers[nPlayer].fPower = AI_PowerForTarget(nPlayer);
            Character_SelectGameClub(gPlayers[nPlayer].pChar, gPlayers[nPlayer].nClub);
            Character_SelectGameShotType(gPlayers[nPlayer].pChar, gPlayers[nPlayer].nShotKind);
            Character_AlignShotWithTarget(nPlayer, 0, 1);
            fn_80062C38();
            fn_8006A8B0();
        } else {
            if (gPlayers[nPlayer].distanceTargetMomentum < 0.0f) {
                gPlayers[nPlayer].distanceTargetMomentum = -1000.0f;
            } else {
                gPlayers[nPlayer].distanceTargetMomentum = 1000.0f;
            }
            Vec3Copy(vSaved, gPlayers[nPlayer].vTarget);
        }
    }
    return bMoved;
}

// The aim point's turn input (rotationTargetMomentum) ramps towards -1 (4.5 x the frame time a call).
void fn_800690C0(int nPlayer) {
    gPlayers[nPlayer].rotationTargetMomentum -= 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].rotationTargetMomentum < -1.0f) {
        gPlayers[nPlayer].rotationTargetMomentum = -1.0f;
    }
}

// The aim point's turn input (rotationTargetMomentum) ramps towards 1 (4.5 x the frame time a call).
void fn_80069104(int nPlayer) {
    gPlayers[nPlayer].rotationTargetMomentum += 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].rotationTargetMomentum > 1.0f) {
        gPlayers[nPlayer].rotationTargetMomentum = 1.0f;
    }
}

// The aim point's move input (distanceTargetMomentum) ramps towards 1 (4.5 x the frame time a call). 1000
// holds
// it; -1000 is reset to 0 first.
void fn_80069148(int nPlayer) {
    if (1000.0f == gPlayers[nPlayer].distanceTargetMomentum) return;
    if (-1000.0f == gPlayers[nPlayer].distanceTargetMomentum) {
        gPlayers[nPlayer].distanceTargetMomentum = 0.0f;
    }
    gPlayers[nPlayer].distanceTargetMomentum += 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].distanceTargetMomentum > 1.0f) {
        gPlayers[nPlayer].distanceTargetMomentum = 1.0f;
    }
}

// The aim point's move input (distanceTargetMomentum) ramps towards -1 (4.5 x the frame time a call). -1000
// holds
// it; 1000 is reset to 0 first.
void fn_800691B0(int nPlayer) {
    if (-1000.0f == gPlayers[nPlayer].distanceTargetMomentum) return;
    if (1000.0f == gPlayers[nPlayer].distanceTargetMomentum) {
        gPlayers[nPlayer].distanceTargetMomentum = 0.0f;
    }
    gPlayers[nPlayer].distanceTargetMomentum -= 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].distanceTargetMomentum < -1.0f) {
        gPlayers[nPlayer].distanceTargetMomentum = -1.0f;
    }
}

// Whether a ball may be placed at pPos: in bounds, not in a free-drop area, on ground that takes
// a ball (not SURFCLASS_WATER_e, SURFCLASS_WATER_OOB_e or SURFCLASS_CUP_e) and flat enough (the
// normal's y above cos 30); then the tee box always, else a valid drop surface or a spot with no
// object or hazard near it.
u8 PlaceBall_IsValidDropLocation(f32* pPos) {
    TGD_MaterialInfo* pSurface;
    f32          vNormal[4];

    Ter_GetSupportingGroundData(Ter_GetTGD(), pPos, &pSurface, vNormal);
    if (Ter_PointInOOBNetwork(pPos) && !Ter_PointInFreeDropNetwork(pPos) && pSurface != NULL
        && (pSurface->uFlags & MATERIAL_BALL_CAN_LIE) && pSurface->nClass != SURFCLASS_WATER_e
        && pSurface->nClass != SURFCLASS_WATER_OOB_e && pSurface->nClass != SURFCLASS_CUP_e
        && fabsf(vNormal[1]) > 0.86603f) {
        if (pSurface->nClass == SURFCLASS_TEE_e || Ter_IsValidDropSurface(pSurface - gSurfaceTypes)
            || !Ter_CheckObjectAndHazardObstruction(pPos, 1.5f, 0, 1, 2.0f, 1, 0.577f)) {
            return 1;
        }
    }
    return 0;
}

// Puts the placement point over pPos, on the ground if there is any there.
void PlaceBall_Set(int nPlayer, f32* pPos) {
    f32 fHeight;

    gPlayers[nPlayer].vPlacement[0] = pPos[0];
    gPlayers[nPlayer].vPlacement[2] = pPos[2];
    fHeight = CamScript_GuessBestPlayableHeight(gPlayers[nPlayer].vPlacement, NULL);
    if (TER_NO_GROUND != fHeight) {
        gPlayers[nPlayer].vPlacement[1] = 0.001f + fHeight;
    }
}

// Zeroes the aim inputs (rotationTargetMomentum, distanceTargetMomentum) and flags whether the ball can be
// placed at vPlacement.
void PlaceBall_ResetMomentums(int nPlayer) {
    gPlayers[nPlayer].rotationTargetMomentum = 0.0f;
    gPlayers[nPlayer].distanceTargetMomentum = 0.0f;
    if (PlaceBall_IsValidDropLocation(gPlayers[nPlayer].vPlacement)) {
        gPlayers[nPlayer].uTargetFlags |= 1;
    } else {
        gPlayers[nPlayer].uTargetFlags &= ~1;
    }
}

// Inside the hole's placement outline, or, with none loaded, the in-bounds outlines; with an
// outline, a point outside it still counts when some in-bounds outline holds it.
u8 PlaceBall_CheckInBounds(f32* pPos) {
    if (lbl_80281E30 != NULL) {
        if (wn_PnPoly(pPos, lbl_80281E30, lbl_80281E30->nNumNodes)) {
            return 1;
        }
        if (Ter_iNumOOBNetworksLoaded() > 0) {
            return Ter_PointInOOBNetwork(pPos);
        }
        return 0;
    }
    return Ter_PointInOOBNetwork(pPos);
}

TNetwork* PlaceBall_GetPlaceBallNetwork(void) {
    return lbl_80281E30;
}

// Each frame while the ball is being placed: fMomentumX and fMomentumZ (the cursor's push, -1..1)
// ease off by 0.05 and move the placement point, scaled by fSpeed and by the ground's surface class
// under it (0.5 to 1.2; 1 in game mode 9); fMomentumTurn turns the heading fPlaceHeading. A spot
// outside the placement outline is retried turned 15, 30 .. 90 degrees either way; with none
// inside, the cursor stops. Then flags whether the ball can be placed there. Returns 0 only when
// the cursor was stopped.
u8 PlaceBall_UpdateMomentums(int nPlayer, f32 fSpeed) {
    TGD_MaterialInfo* pSurface;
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
                                                  gPlayers[nPlayer].vPlacement);
        switch (pSurface != NULL ? pSurface->nClass : SURFCLASS_NONE_e) {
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
            if (pSurface->fRollingFriction <= 0.9f) {
                fGround = 1.0f;
            } else if (pSurface->fRollingFriction <= 1.0f) {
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

    // port: NTSC rate; the frame's length in ticks
    fTicks = 59.94f / 60.0f;
    fTicks *= 59.94f * gSession.fFrameTime;    // port: NTSC rate
    // fake match: the tick and step products written as *= steps, one multiply per statement,
    // give EA's multiply order and registers (in one expression they do not)
    fStep = -0.5f;
    fStep *= fTicks;
    fStep *= fSpeed;
    fStep *= fGround;

    if (gPlayers[nPlayer].fMomentumX < 0.0f) {
        gPlayers[nPlayer].fMomentumX += 0.05f;
        if (gPlayers[nPlayer].fMomentumX > 0.0f) {
            gPlayers[nPlayer].fMomentumX = 0.0f;
        }
    } else if (gPlayers[nPlayer].fMomentumX > 0.0f) {
        gPlayers[nPlayer].fMomentumX -= 0.05f;
        if (gPlayers[nPlayer].fMomentumX < 0.0f) {
            gPlayers[nPlayer].fMomentumX = 0.0f;
        }
    }
    fX = fStep * gPlayers[nPlayer].fMomentumX;
    gPlayers[nPlayer].vMoveStep[0] = fX;

    if (gPlayers[nPlayer].fMomentumZ < 0.0f) {
        gPlayers[nPlayer].fMomentumZ += 0.05f;
        if (gPlayers[nPlayer].fMomentumZ > 0.0f) {
            gPlayers[nPlayer].fMomentumZ = 0.0f;
        }
    } else if (gPlayers[nPlayer].fMomentumZ > 0.0f) {
        gPlayers[nPlayer].fMomentumZ -= 0.05f;
        if (gPlayers[nPlayer].fMomentumZ < 0.0f) {
            gPlayers[nPlayer].fMomentumZ = 0.0f;
        }
    }
    fZ = fStep * gPlayers[nPlayer].fMomentumZ;
    bMoved = 1;
    gPlayers[nPlayer].vMoveStep[2] = fZ;

    if (gPlayers[nPlayer].fMomentumTurn < 0.0f) {
        gPlayers[nPlayer].fMomentumTurn += 0.05f;
        if (gPlayers[nPlayer].fMomentumTurn > 0.0f) {
            gPlayers[nPlayer].fMomentumTurn = 0.0f;
        }
    } else if (gPlayers[nPlayer].fMomentumTurn > 0.0f) {
        gPlayers[nPlayer].fMomentumTurn -= 0.05f;
        if (gPlayers[nPlayer].fMomentumTurn < 0.0f) {
            gPlayers[nPlayer].fMomentumTurn = 0.0f;
        }
    }
    if (0.0f != gPlayers[nPlayer].fMomentumTurn) {
        fTurn = 2.0f * (fTicks * (PI / 180.0f * gPlayers[nPlayer].fMomentumTurn));
        gPlayers[nPlayer].fPlaceHeading += fTurn;
        if (gPlayers[nPlayer].fPlaceHeading < -PI) {
            gPlayers[nPlayer].fPlaceHeading += 2.0f * PI;
        } else if (gPlayers[nPlayer].fPlaceHeading > PI) {
            gPlayers[nPlayer].fPlaceHeading -= 2.0f * PI;
        }
        bMoved = 1;
    }

    if (bMoved) {
        fHeading = gPlayers[nPlayer].fPlaceHeading;
        fSin = sinf(fHeading);
        fCos = cosf(fHeading);
        fBaseX = gPlayers[nPlayer].vPlacement[0];
        fBaseZ = gPlayers[nPlayer].vPlacement[2];
        vPos[0] = fZ * -fSin + fBaseX + fX * fCos;
        vPos[2] = fZ * fCos + fBaseZ + fX * fSin;
        if (PlaceBall_CheckInBounds(vPos)) {
        place:
            gPlayers[nPlayer].vPlacement[0] = vPos[0];
            gPlayers[nPlayer].vPlacement[2] = vPos[2];
            PlaceBall_Set(nPlayer, gPlayers[nPlayer].vPlacement);
        } else {
            // outside: try the step turned further and further either way
            for (fAngle = 15.0f; fAngle <= 90.0f; fAngle += 15.0f) {
                fTurn = PI / 180.0f * fAngle;
                fHeading = fTurn + gPlayers[nPlayer].fPlaceHeading;
                if (fHeading > PI) {
                    fHeading -= 2.0f * PI;
                }
                fSin = sinf(fHeading);
                fCos = cosf(fHeading);
                vPos[0] = fZ * -fSin + fBaseX + fX * fCos;
                vPos[2] = fZ * fCos + fBaseZ + fX * fSin;
                if (PlaceBall_CheckInBounds(vPos)) {
                    gPlayers[nPlayer].fMomentumZ = 0.0f;
                    goto place;  // fake match: the original has one copy of the placing code
                }
                fHeading = gPlayers[nPlayer].fPlaceHeading - fTurn;
                if (fHeading < -PI) {
                    fHeading += 2.0f * PI;
                }
                fSin = sinf(fHeading);
                fCos = cosf(fHeading);
                vPos[0] = fZ * -fSin + fBaseX + fX * fCos;
                vPos[2] = fZ * fCos + fBaseZ + fX * fSin;
                if (PlaceBall_CheckInBounds(vPos)) {
                    gPlayers[nPlayer].fMomentumZ = 0.0f;
                    goto place;  // fake match: as above
                }
            }
            bMoved = 0;
            gPlayers[nPlayer].fMomentumX = 0.0f;
            gPlayers[nPlayer].fMomentumZ = 0.0f;
            gPlayers[nPlayer].fMomentumTurn = 0.0f;
        }
    }
    if (PlaceBall_IsValidDropLocation(gPlayers[nPlayer].vPlacement)) {
        gPlayers[nPlayer].uTargetFlags |= 1;
    } else {
        gPlayers[nPlayer].uTargetFlags &= ~1;
    }
    return bMoved;
}

// fMomentumZ (with nRunDelay set): as fn_80069148.
void fn_80069A84(int nPlayer) {
    if (gPlayers[nPlayer].nRunDelay == -1) return;
    if (1000.0f == gPlayers[nPlayer].fMomentumZ) return;
    if (-1000.0f == gPlayers[nPlayer].fMomentumZ) {
        gPlayers[nPlayer].fMomentumZ = 0.0f;
    }
    gPlayers[nPlayer].fMomentumZ += 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].fMomentumZ > 1.0f) {
        gPlayers[nPlayer].fMomentumZ = 1.0f;
    }
}

// fMomentumZ (with nRunDelay set): as fn_800691B0.
void fn_80069AFC(int nPlayer) {
    if (gPlayers[nPlayer].nRunDelay == -1) return;
    if (-1000.0f == gPlayers[nPlayer].fMomentumZ) return;
    if (1000.0f == gPlayers[nPlayer].fMomentumZ) {
        gPlayers[nPlayer].fMomentumZ = 0.0f;
    }
    gPlayers[nPlayer].fMomentumZ -= 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].fMomentumZ < -1.0f) {
        gPlayers[nPlayer].fMomentumZ = -1.0f;
    }
}

// fMomentumX (with nRunDelay set): as fn_80069148.
void fn_80069B74(int nPlayer) {
    if (gPlayers[nPlayer].nRunDelay == -1) return;
    if (1000.0f == gPlayers[nPlayer].fMomentumX) return;
    if (-1000.0f == gPlayers[nPlayer].fMomentumX) {
        gPlayers[nPlayer].fMomentumX = 0.0f;
    }
    gPlayers[nPlayer].fMomentumX += 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].fMomentumX > 1.0f) {
        gPlayers[nPlayer].fMomentumX = 1.0f;
    }
}

// fMomentumX (with nRunDelay set): as fn_800691B0.
void fn_80069BEC(int nPlayer) {
    if (gPlayers[nPlayer].nRunDelay == -1) return;
    if (-1000.0f == gPlayers[nPlayer].fMomentumX) return;
    if (1000.0f == gPlayers[nPlayer].fMomentumX) {
        gPlayers[nPlayer].fMomentumX = 0.0f;
    }
    gPlayers[nPlayer].fMomentumX -= 4.5f * gSession.fFrameTime;
    if (gPlayers[nPlayer].fMomentumX < -1.0f) {
        gPlayers[nPlayer].fMomentumX = -1.0f;
    }
}

// Draw sz centred on (fX, fY).
void fn_80069C64(char* sz, f32 fX, f32 fY) {
    fX -= fn_80012C30(sz) / 2.0f;
    fY -= fn_8006A9FC() / 2.0f;
    UFont_DrawString(sz, fX, fY);
}

f32 lbl_801887CC[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
f32 lbl_801887DC[4] = { 0.5f, 0.15f, 0.15f, 0.5f };
f32 lbl_801887EC[4] = { 0.4f, 0.4f, 0.4f, 0.5f };

// Each frame while the ball is being placed (not while paused): the bobbing marker ball and its
// shadow at the placement point, the marker kept inside the camera's view, and below it the
// distances to the tee and the hole, in another colour when the spot is out of bounds or not a
// valid drop. When the mode's pfnRenderBallTarget says so, only the marker is drawn, and only with
// nSGFlags's bit 0 set.
void PlaceBall_RenderBallTarget(int nPlayer) {
    char  szText[128];          // size unknown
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
    void* pCamera;
    int   i;
    u8    bInBounds;
    u8    bBall;

    bBall = 0;
    pCamera = ViewController_GetRenderContext(gPlayers[nPlayer].nView[0]);
    aMarkerQuad[0][0] = 0.0f;
    aMarkerQuad[0][1] = lbl_801D5BF0[nPlayer].f24;
    aMarkerQuad[0][2] = -lbl_801D5BF0[nPlayer].f24;
    aMarkerQuad[1][0] = 0.0f;
    aMarkerQuad[1][1] = lbl_801D5BF0[nPlayer].f24;
    aMarkerQuad[1][2] = lbl_801D5BF0[nPlayer].f24;
    aMarkerQuad[2][0] = 0.0f;
    aMarkerQuad[2][1] = -lbl_801D5BF0[nPlayer].f24;
    aMarkerQuad[2][2] = -lbl_801D5BF0[nPlayer].f24;
    aMarkerQuad[3][0] = 0.0f;
    aMarkerQuad[3][1] = -lbl_801D5BF0[nPlayer].f24;
    aMarkerQuad[3][2] = lbl_801D5BF0[nPlayer].f24;
    aShadowQuad[0][0] = lbl_801D5BF0[nPlayer].f1C;
    aShadowQuad[0][1] = 0.0f;
    aShadowQuad[0][2] = -lbl_801D5BF0[nPlayer].f1C;
    aShadowQuad[1][0] = lbl_801D5BF0[nPlayer].f1C;
    aShadowQuad[1][1] = 0.0f;
    aShadowQuad[1][2] = lbl_801D5BF0[nPlayer].f1C;
    aShadowQuad[2][0] = -lbl_801D5BF0[nPlayer].f1C;
    aShadowQuad[2][1] = 0.0f;
    aShadowQuad[2][2] = -lbl_801D5BF0[nPlayer].f1C;
    aShadowQuad[3][0] = -lbl_801D5BF0[nPlayer].f1C;
    aShadowQuad[3][1] = 0.0f;
    aShadowQuad[3][2] = lbl_801D5BF0[nPlayer].f1C;
    if (gSession.nPaused != 0) {
        return;
    }
    if (gpGame->pfnRenderBallTarget(nPlayer)) {
        if (!(gPlayers[nPlayer].nSGFlags & 1) || gSession.nPaused != 0) {
            return;
        }
        bBall = 1;
    }

    LLMath_CopyVec(gPlayers[nPlayer].vPlacement, vPos);
    if (bBall) {
        fn_8006A988(vPos, gPlayers[nPlayer].ball.vPos, vBallDir);
        fBallDist = Math_Sqrt(vBallDir[0] * vBallDir[0] + vBallDir[2] * vBallDir[2]);
    } else {
        fn_8006A988(vPos, gPlayers[nPlayer].vTeePos, vTeeDir);
        fTeeDist = Math_Sqrt(vTeeDir[0] * vTeeDir[0] + vTeeDir[2] * vTeeDir[2]);
    }
    fn_8006A988(vPos, gpGame->pPinPos, vHoleDir);
    fHoleDist = Math_Sqrt(vHoleDir[0] * vHoleDir[0] + vHoleDir[2] * vHoleDir[2]);
    bInBounds = Ter_PointInOOBNetwork(vPos);

    // the marker faces the camera: turned about y by the camera's heading
    pView = ViewController_GetCameraControl(gPlayers[nPlayer].nView[0]);
    pCamPos = CameraController_GetCameraOrigin(pView);
    pLook = CameraController_GetCameraLookPoint(pView);
    LLMath_DistanceBetween3(pCamPos, vPos);
    fn_8006A964(pLook, pCamPos, vDir);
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
    RenderState_SetBlendFactors(4, 5);
    RenderState_SetBankTexture(lbl_80281E3C, lbl_80281E40);
    RenderState_SetDrawFlags(0x50);
    DS_vEnableZBufferUpdate(0);
    RenderState_Flush();
    RenderView_SetUseCurrentMatrices(1);
    for (i = 0; i < 4; i++) {
        aMarker[i][2] = fCos * aMarkerQuad[i][0] + fSin * aMarkerQuad[i][2];
        aMarker[i][0] = -fSin * aMarkerQuad[i][0] + fCos * aMarkerQuad[i][2];
        aMarker[i][1] = aMarkerQuad[i][1];
    }

    // the marker's height: kept where the camera can see it (within 3/4 of its field of view)
    fHalfFov = CA_fGetCameraFieldOfView(Camera_GetCurrentLens());
    fHalfFov = 0.75f * fHalfFov * VM_fGetViewportHeightOverWidth(RC_spGetCurrentRenderCtxViewport());
    fn_8006A964(pView->vLookPoint, pView->vOrigin, vDir);
    if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
        LLMath_Normalize3(vDir, vDir);
    }
    fn_8006A964(vPos, pView->vOrigin, vRel);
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
    } else if (vPos[1] > fHigh - lbl_801D5BF0[nPlayer].f18) {
        fHeight = fHigh - lbl_801D5BF0[nPlayer].f18;
    } else {
        fHeight = vPos[1];
    }
    for (i = 0; i < 4; i++) {
        aMarker[i][0] = vPos[0] + aMarker[i][0];
        aMarker[i][1] = fHeight + aMarker[i][1] - lbl_801D5BF0[nPlayer].f14;
        aMarker[i][2] = vPos[2] + aMarker[i][2];
        aMarker[i][3] = 1.0f;
        aShadow[i][0] = vPos[0] + aShadowQuad[i][0];
        aShadow[i][1] = vPos[1] + aShadowQuad[i][1] + lbl_801D5BF0[nPlayer].f20;
        aShadow[i][2] = vPos[2] + aShadowQuad[i][2];
        aShadow[i][3] = 1.0f;
    }

    // the bob: the marker sinks by f4 (0 to f18, f0 a frame); its shadow grows as it rises
    if (0.0f != lbl_801D5BF0[nPlayer].f0) {
        for (i = 0; i < 4; i++) {
            aMarker[i][1] -= lbl_801D5BF0[nPlayer].f4;
        }
        lbl_801D5BF0[nPlayer].f4 += lbl_801D5BF0[nPlayer].f0;
        if (lbl_801D5BF0[nPlayer].f4 > lbl_801D5BF0[nPlayer].f18 || lbl_801D5BF0[nPlayer].f4 < 0.0f) {
            lbl_801D5BF0[nPlayer].f0 = -lbl_801D5BF0[nPlayer].f0;
        }
        lbl_801D5BF0[nPlayer].f1C = 0.07f * -lbl_801D5BF0[nPlayer].f0 + lbl_801D5BF0[nPlayer].f1C;
    }
    RenderView_SetColor(lbl_801887EC);
    RenderView_DrawPrimitive(0x98, aMarker[0], NULL, aUV, 4);
    RenderState_SetBankTexture(lbl_80281E34, lbl_80281E38);
    RenderState_Flush();
    RenderView_DrawPrimitive(0x98, aShadow[0], NULL, aUV, 4);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    RenderView_SetColor(lbl_801887CC);
    RenderState_Flush();

    if (!bBall) {
        // the distances, under the marker and kept on screen
        fn_80012C84_SetFlags(0);
        if (bInBounds && (gPlayers[nPlayer].uTargetFlags & 1)) {
            fn_8006A9AC(lbl_801887CC);
        } else {
            fn_8006A9AC(lbl_801887DC);
        }
        RC_vComputeRenderCtxWorldToPrimitiveCoordinate(pCamera, vPos, &fX, &fY, NULL);
        fn_8006A8D4(pCamera, &fX, &fY);
        fY -= 3.0f * fn_8006A9FC();
        if (fY < 3.0f * fn_8006A9FC()) {
            fY = 3.0f * fn_8006A9FC();
        } else if (fY > 1.0f - 3.0f * fn_8006A9FC()) {
            fY = 1.0f - 3.0f * fn_8006A9FC();
        }
        if (bBall) {
            sprintf(szText, "Ball %0.0fyds", fBallDist);
        } else {
            sprintf(szText, "Tee %0.0fyds", fTeeDist);
        }
        fn_80069C64(szText, fX, fY);
        fY += fn_8006A9FC();
        sprintf(szText, "Hole %0.0fyds", fHoleDist);
        fn_80069C64(szText, fX, fY);
    }
}

// fPlaceHeading: the heading from the game's point (gpGame->pPinPos) to the placement point, less a
// quarter turn; and the aim marker's usual settings.
void PlaceBall_SetupTarget(int nPlayer) {
    f32 vDir[4];

    fn_8006A988(gPlayers[nPlayer].vPlacement, gpGame->pPinPos, vDir);
    vDir[1] = 0.0f;
    LLMath_Normalize(vDir, vDir);
    gPlayers[nPlayer].fPlaceHeading = atan2f(vDir[2], vDir[0]) - PI / 2.0f;
    lbl_801D5BF0[nPlayer].f0 = 0.01f;
    lbl_801D5BF0[nPlayer].f4 = 0.0f;
    lbl_801D5BF0[nPlayer].f8 = 0.04f;
    lbl_801D5BF0[nPlayer].fC = 0.5f;
    lbl_801D5BF0[nPlayer].n10 = 0;
    lbl_801D5BF0[nPlayer].f14 = -0.6f;
    lbl_801D5BF0[nPlayer].f18 = 0.3f;
    lbl_801D5BF0[nPlayer].f1C = 0.5f;
    lbl_801D5BF0[nPlayer].f20 = 0.2f;
    lbl_801D5BF0[nPlayer].f24 = 0.2f;
}

// The loader of the hole's ball-placement network (NETWORK_TYPE_PLACE_BALL): the placement
// outline. Each node is listed in gPlaceBallNodes, and any of its links that names the node itself is
// cleared.
void fn_8006A7A8(TNetwork* netPtr) {
    int i;
    int j;
    TNode* pNode;

    lbl_80281E30 = netPtr;
    pNode = netPtr->aNodes;
    gNumPlaceBallNodes = 0;
    for (i = 0; i < netPtr->nNumNodes; i++) {
        gPlaceBallNodes[i].pNode = pNode;
        for (j = 0; j < 10; j++) {
            if (pNode->aLinks[j] == i) {
                pNode->aLinks[j] = -1;
            }
        }
        gNumPlaceBallNodes++;
        pNode++;
    }
}

void fn_8006A89C(void) {
    lbl_80281E30 = NULL;
}

// ---- sweep code (not yet cleaned up) ----

f32 fn_8006A8A8(u8* p);

f32 fn_8006A8A8(u8* p) {
    return *(f32*)(p + 0x0);
}

// ---- end of sweep code ----

void fn_8006A8B0(void) {
    GameMsg_Send(32);
}

// A point given as fractions of the camera's view (0..1) into the view's screen rectangle.
void fn_8006A8D4(void* pCamera, f32* pX, f32* pY) {
    VM_SViewport* pRect = RC_spGetRenderCtxViewport(pCamera);

    *pX = VM_fGetViewportLeft(pRect) + *pX * VM_fGetViewportWidth(pRect);
    *pY = VM_fGetViewportTop(pRect) + *pY * VM_fGetViewportHeight(pRect);
}

// a - b into out (three floats)
#ifdef __MWERKS__
asm void fn_8006A964(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 1, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 1, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 1, 0
    blr
}
#else
// port: untested, the plain-C version for compilers without paired singles.
void fn_8006A964(f32* pA, f32* pB, f32* pOut) {
    pOut[0] = pA[0] - pB[0];
    pOut[1] = pA[1] - pB[1];
    pOut[2] = pA[2] - pB[2];
}
#endif

// a - b into out (four floats)
#ifdef __MWERKS__
asm void fn_8006A988(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 0, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 0, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 0, 0
    blr
}
#else
// port: untested, the plain-C version for compilers without paired singles.
void fn_8006A988(f32* pA, f32* pB, f32* pOut) {
    pOut[0] = pA[0] - pB[0];
    pOut[1] = pA[1] - pB[1];
    pOut[2] = pA[2] - pB[2];
    pOut[3] = pA[3] - pB[3];
}
#endif

// Draw text in one colour (pColor: RGBA).
void fn_8006A9AC(f32* pColor) {
    FO_spGetCurrentPacket()->nA4 = 0x12;
    UFont_PackColor(pColor, (u8*)&FO_spGetCurrentPacket()->u5C);
}

// The current font's line height, scaled as the text is drawn.
f32 fn_8006A9FC(void) {
    return fn_8006A8A8((u8*)fn_8006AA3C()) * FO_spGetCurrentPacket()->f80;
}

// The font the current text settings draw with.
LLFont* fn_8006AA3C(void) {
    return gpUFontState->apFonts[FO_spGetCurrentPacket()->nFont];
}
