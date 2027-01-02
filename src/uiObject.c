// uiObject.c: the 3D objects the in-round UI draws for Swing.c: the power-boost display (a quad
// grown by the boost level and a ring per level) and the spin display (a model tilted and rolled by
// the spin asked for), drawn by UI_Obj_RenderBoostUI through a camera of its own.

#include "game_types.h"
#include "engine.h"
#include "camera.h"
#include "dynobj.h"
#include "lighting.h"
#include "uiobject.h"
#include "game.h"
#include "golfer.h"
#include "charstate.h"

f32        gUIObjLookAtTarget[4] = {0.0f, 0.0f, 0.0f, 0.0f};   // where the display's camera looks

UIObjSettings gUIObjSettings[2];        // per view: the display's place, tilt, scale and roll
f32        gUIObjBoostRingSize[8];      // per boost level: its ring's size now
LI_SLightingEnvironment gUIObjLights;   // the spin model's one ambient light

TObject*   gpUIObjModel;                // the spin model (TEO_SPIN_BALL)
CA_SCamera*   gpUIObjLens;              // the display's own camera
TX_STextureGroupTexture* gpUIObjBaseTexture;  // } "toball": the base quad
TX_STextureGroupTexture* gpUIObjBoostTexture; // } "toball" again: the quad grown by the boost level
TX_STextureGroupTexture* gpUIObjRingTexture;  // "ring": the boost rings
TX_STextureGroup* gpUIObjTexBank;             // the bank of the three textures
f32        gUIObjLightRed;              // the light's red (0: nothing writes it)

static void UI_Obj_InitForRender(void);
static void UI_Obj_SetCurrentRenderCtxLens(CA_SCamera* pLens);
static void UI_Obj_DrawSpinModel(void);
static void UI_Obj_DrawMesh(UObjMesh* pMesh);

f32 gUIObjLightGreen = 0.05f;           // the light's green
f32 gUIObjLightBlue = 0.476f;           // the light's blue
f32 gUIObjAlpha = 0.19f;                // the spin model's constant alpha (times 255)

// fake match: stands in for a function the original linker stripped. Its constant, 1.0f,
// is still in the file; its body is unknown.
static f32 uiobject_StrippedFn(f32 x) {
    return x + 1.0f;
}

// Set the power-boost and spin display up (drawn by UI_Obj_RenderBoostUI for Swing.c): both views'
// settings (position, scale, tilt and roll; object 0 also the rings' sizes), the spin model
// (UI_Obj_InitForRender), the display's own camera, the "toball" and "ring" textures and one
// ambient light. GO_vInitIG calls it as a round is set up.
void UI_Obj_InitModule(void) {
    u64 uName;
    int i;

    gpUIObjModel = NULL;
    gUIObjSettings[0].aBoostRingSettings[0] = 1.35f;
    gUIObjSettings[0].aBoostRingSettings[1] = 0.74f;
    gUIObjSettings[0].aBoostRingSettings[2] = 0.03f;
    gUIObjSettings[0].aBoostRingSettings[3] = 0.0f;
    UI_Obj_InitForRender();
    gpUIObjLens = CA_spCreateCamera();
    CA_vSetDefaultCamera(gpUIObjLens);
    for (i = 0; i < 2; i++) {
        gUIObjSettings[i].aPlacementSettings[0] = -0.345f;
        gUIObjSettings[i].aPlacementSettings[1] = -0.23f;
        gUIObjSettings[i].aPlacementSettings[2] = -3.13f;
        gUIObjSettings[i].aPlacementSettings[3] = 0.0f;
        gUIObjSettings[i].aPlacementSettings[4] = 0.0f;
        gUIObjSettings[i].aPlacementSettings[5] = 0.0f;
        gUIObjSettings[i].aPlacementSettings[6] = 0.00168f;
        gUIObjSettings[i].aPlacementSettings[7] = 0.02f;
        gUIObjSettings[i].aPlacementSettings[8] = 0.02f;
        gUIObjSettings[i].aPlacementSettings[9] = 0.0f;
    }
    uName = FEtm_PackName("toball");
    TG_iFindTextureGroupAndTexture(uName, &gpUIObjTexBank, &gpUIObjBaseTexture);
    uName = FEtm_PackName("toball");
    TG_iFindTextureGroupAndTexture(uName, &gpUIObjTexBank, &gpUIObjBoostTexture);
    uName = FEtm_PackName("ring");
    TG_iFindTextureGroupAndTexture(uName, &gpUIObjTexBank, &gpUIObjRingTexture);
    LI_vInitGeneralLighting(&gUIObjLights, 1);
    gUIObjLights.apLights[0]->nType = LI_TYPE_AMBIENT;
    gUIObjLights.apLights[0]->u.ambient.fIntensity = 1.0f;
    gUIObjLights.apLights[0]->u.ambient.fScale = 1.0f;
}

// Free the spin model, the display's camera and its light (gomainloop.c GO_vCloseIG, as a round
// shuts down).
void UI_Obj_CloseModule(void) {
    if (gpUIObjModel != NULL) {
        Object_Free(gpUIObjModel);
    }
    gpUIObjModel = NULL;
    CA_vReleaseCamera(gpUIObjLens);
    LI_FreeGroupLights(&gUIObjLights);
}

// Make the spin display's model from its 'TEO ' object, unless it is made already.
// A 'TEO ' object's uHandlerData holds its model (DynObj_LoadTeoModel keeps it there).
static void UI_Obj_InitForRender(void) {
    if (gpUIObjModel == NULL) {
        gpUIObjModel = Object_Create((UObjModel*)Resources_Get('TEO ', TEO_SPIN_BALL)->uHandlerData);
    }
}

// Put all eight boost rings (gUIObjBoostRingSize) back to their start size (object 0's
// aBoostRingSettings[3]) so they grow afresh; Swing.c calls it on a boost, when the boosts are cleared
// and when a swing is set up. nPlayer is unused.
void UI_Obj_ResetBoostRings(int nPlayer) {
    gUIObjBoostRingSize[0] = gUIObjSettings[0].aBoostRingSettings[3];
    gUIObjBoostRingSize[1] = gUIObjSettings[0].aBoostRingSettings[3];
    gUIObjBoostRingSize[2] = gUIObjSettings[0].aBoostRingSettings[3];
    gUIObjBoostRingSize[3] = gUIObjSettings[0].aBoostRingSettings[3];
    gUIObjBoostRingSize[4] = gUIObjSettings[0].aBoostRingSettings[3];
    gUIObjBoostRingSize[5] = gUIObjSettings[0].aBoostRingSettings[3];
    gUIObjBoostRingSize[6] = gUIObjSettings[0].aBoostRingSettings[3];
    gUIObjBoostRingSize[7] = gUIObjSettings[0].aBoostRingSettings[3];
}

// Draw the power-boost and spin display of view nObj (Swing.c SW_vUIRender2D calls it): the depth
// under its corner of the screen is cleared; then, through the display's own camera, the base quad,
// the same quad grown by the player's power-boost level in that level's colour, and a ring per
// level that grows every frame and fades out between its fade size and its largest. With spin asked
// for (nSpinBoost), the spin model is drawn tilted toward the spin and rolling faster the more is
// asked. The display rises with the GameBreaker letterbox. The view is put back afterwards.
void UI_Obj_RenderBoostUI(int nObj) {
    f32 mRoll[4][4];
    f32 mTilt[4][4];
    f32 mRot[4][4];
    f32 mScale[4][4];
    f32 mSave0[4][4];
    f32 mSave40[4][4];
    f32 mSave80[4][4];
    f32 aXYZ[4][4];
    f32 vPos[4];
    f32 aDir[4];
    f32 aUp[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    f32 aBase[4] = {0.5f, 0.5f, 0.5f, 0.25f};
    f32 aColour[4] = {0.5f, 0.5f, 0.5f, 0.25f};
    f32 aBlack[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 aEye[4] = {0.0f, 0.0f, -100.0f, 0.0f};
    f32 aQuad[4][3] = {
        {-0.03f, 0.03f, 0.0f},
        {0.03f, 0.03f, 0.0f},
        {-0.03f, -0.03f, 0.0f},
        {0.03f, -0.03f, 0.0f},
    };
    f32 aUV[4][4] = {
        {1.0f, 0.0f, 1.0f, 1.0f},
        {0.0f, 0.0f, 1.0f, 1.0f},
        {1.0f, 1.0f, 1.0f, 1.0f},
        {0.0f, 1.0f, 1.0f, 1.0f},
    };
    f32 aRect[2][4];
    CA_SCamera* pLens;
    f32 fSpinY;
    f32 fSpinX;
    f32 fY;
    f32 fBoost;
    f32 fMax;
    f32 fFade;
    f32 fDot;
    f32 fSinRoll;
    f32 fCosRoll;
    f32 fSinTilt;
    f32 fCosTilt;
    int nPlayer;
    int i;
    int j;

    nPlayer = ViewController_GetActivePlayerNumber(nObj);
    // the object rises with the GameBreaker letterbox
    if (gGameEffects.bGameBreaker == 0) {
        fY = -0.23f;
    } else {
        fY = (0.23f - 0.17f) * (GameEffects_GetLetterboxHeight() / GB_LETTERBOX_HEIGHT) + -0.23f;
    }
    gUIObjSettings[nObj].aPlacementSettings[1] = fY;
    vPos[0] = gUIObjSettings[nObj].aPlacementSettings[0];
    vPos[1] = gUIObjSettings[nObj].aPlacementSettings[1];
    vPos[2] = gUIObjSettings[nObj].aPlacementSettings[2];
    vPos[3] = 1.0f;
    aRect[0][0] = 0.5f;
    aRect[0][1] = 0.5f;
    aRect[0][2] = 1.0f;
    aRect[0][3] = 1.0f;
    aRect[1][0] = 1.0f;
    aRect[1][1] = 1.0f;
    aRect[1][2] = 1.0f;
    aRect[1][3] = 1.0f;

    // clear the depth under the object's corner of the screen
    PR_vSetCurrentUsage(PR_USAGE_2D);
    PR_vSetCurrentColor(aBlack);
    RC_ApplyCurrentViewport();
    RenderState_SetDrawFlags(0);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_NOTHING, RENDERSURFACE_FORMAT_32BIT);
    RenderState_Flush();
    GXSetZMode(1, 7, 1);
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aRect[0], NULL, NULL, 2);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_Flush();

    // the object's own lens
    pLens = Camera_GetCurrentLens();
    CA_vSetDefaultCamera(gpUIObjLens);
    Camera_SetCameraPositionAndTarget(gpUIObjLens, aEye, gUIObjLookAtTarget);
    CA_vSetCameraFieldOfView(gpUIObjLens, 0.00879646f);
    UI_Obj_SetCurrentRenderCtxLens(gpUIObjLens);
    RC_UpdateCurrentScreenMatrices();
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_SetCameraMatrices();

    fBoost = (f32)gPlayers[nPlayer].swing.nPowerBoost / 8.0f;
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    DS_vEnableZBufferUpdate(1);
    PR_vSetCurrentUsage(PR_USAGE_3D);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GREATER, 1);

    // the base quad
    RenderState_SetBankTexture(gpUIObjTexBank, gpUIObjBaseTexture);
    RenderState_Flush();
    for (i = 0; i < 4; i++) {
        aXYZ[i][0] = aQuad[i][0] + gUIObjSettings[nObj].aPlacementSettings[0];
        aXYZ[i][1] = aQuad[i][1] + gUIObjSettings[nObj].aPlacementSettings[1];
        aXYZ[i][2] = aQuad[i][2] + gUIObjSettings[nObj].aPlacementSettings[2];
        aXYZ[i][3] = 1.0f;
    }
    PR_vSetCurrentColor(aBase);
    PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, aXYZ[0], NULL, aUV[0], 4);

    // the same, grown by the boost level, in the level's colour
    for (i = 0; i < 4; i++) {
        aXYZ[i][0] = fBoost * aQuad[i][0] + gUIObjSettings[nObj].aPlacementSettings[0];
        aXYZ[i][1] = fBoost * aQuad[i][1] + gUIObjSettings[nObj].aPlacementSettings[1];
        aXYZ[i][2] = fBoost * aQuad[i][2] + gUIObjSettings[nObj].aPlacementSettings[2];
        aXYZ[i][3] = 1.0f;
    }
    RenderState_SetBankTexture(gpUIObjTexBank, gpUIObjBoostTexture);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    if (gPlayers[nPlayer].swing.nPowerBoost > 0) {
        vec4flt_Copy3(gBoostLevelColours[gPlayers[nPlayer].swing.nPowerBoost - 1], aColour);
    }
    PR_vSetCurrentColor(aColour);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, aXYZ[0], NULL, aUV[0], 4);

    // a ring per level: each grows until it passes the largest size, fading out on the way
    RenderState_SetBankTexture(gpUIObjTexBank, gpUIObjRingTexture);
    RenderState_Flush();
    fMax = gUIObjSettings[0].aBoostRingSettings[0];
    fFade = gUIObjSettings[0].aBoostRingSettings[1];
    for (i = 0; i < gPlayers[nPlayer].swing.nPowerBoost; i++) {
        if (!(gUIObjBoostRingSize[i] > fMax)) {
            for (j = 0; j < 4; j++) {
                aXYZ[j][0] = aQuad[j][0] * gUIObjBoostRingSize[i]
                        + gUIObjSettings[nObj].aPlacementSettings[0];
                aXYZ[j][1] = aQuad[j][1] * gUIObjBoostRingSize[i]
                        + gUIObjSettings[nObj].aPlacementSettings[1];
                aXYZ[j][2] = aQuad[j][2] * gUIObjBoostRingSize[i]
                        + gUIObjSettings[nObj].aPlacementSettings[2];
                aXYZ[j][3] = 1.0f;
            }
            if (gUIObjBoostRingSize[i] < fFade) {
                aColour[0] = gBoostLevelColours[i][0];
                aColour[1] = gBoostLevelColours[i][1];
                aColour[2] = gBoostLevelColours[i][2];
                aColour[3] = 1.0f;
            } else {
                aColour[0] = gBoostLevelColours[i][0];
                aColour[1] = gBoostLevelColours[i][1];
                aColour[2] = gBoostLevelColours[i][2];
                aColour[3] = 1.0f - (gUIObjBoostRingSize[i] - fFade) / (fMax - fFade);
            }
            PR_vSetCurrentColor(aColour);
            PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, aXYZ[0], NULL, aUV[0], 4);
            gUIObjBoostRingSize[i] += gUIObjSettings[0].aBoostRingSettings[2];
        }
    }

    // the model: tilted toward the spin asked for, rolling faster the more is asked
    if (gPlayers[nPlayer].swing.nSpinBoost > 0) {
        SW_vGetCurrentSpin(nPlayer, &fSpinY, &fSpinX);
        if (fSpinY != 0.0f || fSpinX != 0.0f) {
            aDir[0] = fSpinX;
            aDir[1] = fSpinY;
            aDir[2] = 0.0f;
            aDir[3] = 1.0f;
            LLMath_Normalize3(aDir, aDir);
            fDot = (LLMath_DotProduct3(aUp, aDir) < -1.0f) ? -1.0f
                 : ((LLMath_DotProduct3(aUp, aDir) > 1.0f) ? 1.0f : LLMath_DotProduct3(aUp, aDir));
            gUIObjSettings[nObj].aPlacementSettings[5] = acosf(fDot);
            if (fSpinY < 0.0f) {
                gUIObjSettings[nObj].aPlacementSettings[5] = -gUIObjSettings[nObj].aPlacementSettings[5];
            }
            LLMath_IdentifyMat(mRot);
            LLMath_IdentifyMat(mRoll);
            LLMath_IdentifyMat(mTilt);
            LLMath_IdentifyMat(mScale);
            mScale[0][0] = gUIObjSettings[nObj].aPlacementSettings[6];
            mScale[1][1] = gUIObjSettings[nObj].aPlacementSettings[6];
            mScale[2][2] = gUIObjSettings[nObj].aPlacementSettings[6];
            fSinRoll = sinf(gUIObjSettings[nObj].aPlacementSettings[9]);
            fCosRoll = cosf(gUIObjSettings[nObj].aPlacementSettings[9]);
            fSinTilt = sinf(gUIObjSettings[nObj].aPlacementSettings[5]);
            fCosTilt = cosf(gUIObjSettings[nObj].aPlacementSettings[5]);
            if (fSpinX < 0.0f && fSpinY < 0.0f) {
                gUIObjSettings[nObj].aPlacementSettings[9] += (fabsf(fSpinX)
                        > fabsf(fSpinY)) ? fabsf(fSpinX) : fabsf(fSpinY);
            } else {
                gUIObjSettings[nObj].aPlacementSettings[9] += (fabsf(fSpinX)
                        > fabsf(fSpinY)) ? fabsf(fSpinX) : fabsf(fSpinY);
            }
            if (gUIObjSettings[nObj].aPlacementSettings[9] > 2.0f * PI) {
                gUIObjSettings[nObj].aPlacementSettings[9] = 0.0f;
            } else if (gUIObjSettings[nObj].aPlacementSettings[9] < 0.0f) {
                gUIObjSettings[nObj].aPlacementSettings[9] = 2.0f * PI;
            }
            mRoll[1][1] = fCosRoll;
            mRoll[1][2] = fSinRoll;
            mRoll[2][1] = -fSinRoll;
            mRoll[2][2] = fCosRoll;
            mTilt[0][0] = fCosTilt;
            mTilt[0][1] = fSinTilt;
            mTilt[1][0] = -fSinTilt;
            mTilt[1][1] = fCosTilt;
            LLMath_mat44fltMultiplyList33(mTilt, mRoll, mRot, 3);

            // draw it with the rotation, scale and position, then put its matrices back
            LLMath_CopyMat44(gpUIObjModel->mRotation, mSave0);
            LLMath_CopyMat44(gpUIObjModel->mScale, mSave40);
            LLMath_CopyMat44(gpUIObjModel->mObjToWorld, mSave80);
            LLMath_mat44fltMultiplyList33(mRot, gpUIObjModel->mRotation, gpUIObjModel->mRotation, 3);
            LLMath_mat44fltMultiplyList33(mScale, gpUIObjModel->mScale, gpUIObjModel->mScale, 3);
            Object_UpdateO2WComposed33(gpUIObjModel);
            LLMath_CopyVec(vPos, gpUIObjModel->mObjToWorld[3]);
            gpUIObjModel->mObjToWorld[3][3] = 1.0f;
            UI_Obj_DrawSpinModel();
            LLMath_CopyMat44(mSave0, gpUIObjModel->mScale);
            LLMath_CopyMat44(mSave40, gpUIObjModel->mRotation);
            LLMath_CopyMat44(mSave80, gpUIObjModel->mObjToWorld);
        }
    }

    // the view as it was
    RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
    UI_Obj_SetCurrentRenderCtxLens(pLens);
    RenderState_SetCameraMatrices();
    RC_UpdateCurrentScreenMatrices();
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetConstantAlphaOn(0);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_Flush();
}

// Draw the spin display's model: its light in the display's colour (gUIObjLightRed,
// gUIObjLightGreen, gUIObjLightBlue), constant alpha 255 times gUIObjAlpha, the model's own matrix
// (mObjToWorld) as the transform, then the mesh of its first level of detail (UI_Obj_DrawMesh).
static void UI_Obj_DrawSpinModel(void) {
    gUIObjLights.apLights[0]->u.ambient.vColor[0] = gUIObjLightRed;
    gUIObjLights.apLights[0]->u.ambient.vColor[1] = gUIObjLightGreen;
    gUIObjLights.apLights[0]->u.ambient.vColor[2] = gUIObjLightBlue;
    gUIObjLights.apLights[0]->u.ambient.vColor[3] = 0.0f;
    LI_vApplyLightingEnvironment(&gUIObjLights);
    LI_SetGXObjectLights(gpUIObjModel);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetConstantAlphaOn(1);
    RenderState_SetConstantAlpha(255.0f * gUIObjAlpha);
    RenderState_Flush();
    RC_vSetCurrentRenderCtxTransformationMatrix(gpUIObjModel->mObjToWorld);
    RC_vUpdateCurrentRenderCtxTransformationMatrices();
    RenderState_SetCameraMatrices();
    RenderState_SetClipMode(GX_CLIP_DISABLE);
    RenderState_Flush();
    UI_Obj_DrawMesh(gpUIObjModel->pModel->apLod[0]);
    LI_ResetGXLights();
}

// Make pLens the current render context's lens (GoRenderCtx_Gc.c RC_vSetRenderCtxCamera).
static void UI_Obj_SetCurrentRenderCtxLens(CA_SCamera* pLens) {
    RC_vSetRenderCtxCamera(*gppCurrentRenderCtx, pLens);
}

// Draw the mesh's current part, if it is used (UObject.c's Object_DrawMesh again).
static void UI_Obj_DrawMesh(UObjMesh* pMesh) {
    if (pMesh->abPartUsed[pMesh->nDrawPart] != 0) {
        ObjPart_Draw(&pMesh->pParts[pMesh->nDrawPart]);
    }
}
