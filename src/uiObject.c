// uiObject.c: the display in the lower right of a player's view that shows the power boost and the spin of a
// shot: a flat ball that swells, rings that spread from it, and a 3D model that rolls the way of the spin.

#include "game_types.h"
#include "engine.h"
#include "camera.h"
#include "dynobj.h"
#include "lighting.h"
#include "uiObject.h"
#include "game.h"
#include "golfer.h"
#include "charstate.h"

f32 gUIObjLookAtTarget[4] = {0.0f, 0.0f, 0.0f, 0.0f};   // where the display's camera looks

UIObjSettings gUIObjSettings[UIOBJ_NUM_VIEWS];
f32 gUIObjBoostRingSizes[SWING_MAX_POWER_BOOST];        // a ring for each level of power boost
LI_SLightingEnvironment gUIObjLights;                   // the spin model's one light, an ambient one

TObject* gpUIObjModel;                                  // the spin model
CA_SCamera* gpUIObjCamera;                              // the display's own
TX_STextureGroupTexture* gpUIObjBaseTexture;
TX_STextureGroupTexture* gpUIObjBoostTexture;
TX_STextureGroupTexture* gpUIObjRingTexture;
TX_STextureGroup* gpUIObjTexBank;                       // the three textures' bank
f32 gUIObjLightRed;                                     // stays 0

f32 gUIObjLightGreen = 0.05f;
f32 gUIObjLightBlue = 0.476f;
f32 gUIObjAlpha = 0.19f;                                // the spin model's, as a fraction of 255

static void UI_Obj_InitForRender(void);
static void UI_Obj_SetCurrentRenderCtxCamera(CA_SCamera* pCamera);
static void UI_Obj_DrawSpinModel(void);
static void UI_Obj_DrawMesh(UObjMesh* pMesh);

static f32 UI_Obj_OrderConstants(f32 x) {   // fake match: never called, orders the float constants
    return x + 1.0f;
}

// Sets the display up, as a round is set up.
void UI_Obj_InitModule(void) {
    u64 uName;
    int i;

    gpUIObjModel = NULL;
    gUIObjSettings[0].fBoostRingMaxSize = 1.35f;
    gUIObjSettings[0].fBoostRingFadeSize = 0.74f;
    gUIObjSettings[0].fBoostRingGrowth = 0.03f;
    gUIObjSettings[0].fBoostRingStartSize = 0.0f;
    UI_Obj_InitForRender();
    gpUIObjCamera = CA_spCreateCamera();
    CA_vSetDefaultCamera(gpUIObjCamera);
    for (i = 0; i < UIOBJ_NUM_VIEWS; i++) {
        gUIObjSettings[i].vPosition[0] = -0.345f;
        gUIObjSettings[i].vPosition[1] = -0.23f;
        gUIObjSettings[i].vPosition[2] = -3.13f;
        gUIObjSettings[i].fUnread1 = 0.0f;
        gUIObjSettings[i].fUnread2 = 0.0f;
        gUIObjSettings[i].fSpinAngle = 0.0f;
        gUIObjSettings[i].fModelScale = 0.00168f;
        gUIObjSettings[i].fUnread3 = 0.02f;
        gUIObjSettings[i].fUnread4 = 0.02f;
        gUIObjSettings[i].fRoll = 0.0f;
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

// Frees the spin model, the camera and the light, as a round shuts down.
void UI_Obj_CloseModule(void) {
    if (gpUIObjModel != NULL) {
        Object_Free(gpUIObjModel);
    }
    gpUIObjModel = NULL;
    CA_vReleaseCamera(gpUIObjCamera);
    LI_FreeGroupLights(&gUIObjLights);
}

// Makes the spin model from its 'TEO ' object, unless there is one.
static void UI_Obj_InitForRender(void) {
    if (gpUIObjModel == NULL) {
        gpUIObjModel = Object_Create((UObjModel*)Resources_Get('TEO ', TEO_SPIN_BALL)->uHandlerData);
    }
}

// Takes all the boost rings back to their start size, to spread again. They are the same rings in both views.
void UI_Obj_ResetBoostRings(PlayerNumber_t PlayerID) {
    gUIObjBoostRingSizes[0] = gUIObjSettings[0].fBoostRingStartSize;
    gUIObjBoostRingSizes[1] = gUIObjSettings[0].fBoostRingStartSize;
    gUIObjBoostRingSizes[2] = gUIObjSettings[0].fBoostRingStartSize;
    gUIObjBoostRingSizes[3] = gUIObjSettings[0].fBoostRingStartSize;
    gUIObjBoostRingSizes[4] = gUIObjSettings[0].fBoostRingStartSize;
    gUIObjBoostRingSizes[5] = gUIObjSettings[0].fBoostRingStartSize;
    gUIObjBoostRingSizes[6] = gUIObjSettings[0].fBoostRingStartSize;
    gUIObjBoostRingSizes[7] = gUIObjSettings[0].fBoostRingStartSize;
}

// Draws the display in a view, for the player the view follows: the ball; the ball again, sized by the power
// boost and in the color of its level; and a ring for each level, which spreads every frame and has faded out
// by its largest size. With spin, the model is drawn turned the way of the spin and rolling, faster the more
// spin there is. The display rises with the letterbox of a GameBreaker.
void UI_Obj_RenderBoostUI(int viewport) {
    f32 rotMatX[4][4];
    f32 rotMatZ[4][4];
    f32 rotMat[4][4];
    f32 scaleMat[4][4];
    f32 mSavedRotation[4][4];
    f32 mSavedScale[4][4];
    f32 mSavedObjToWorld[4][4];
    f32 ballVerts[4][4];
    f32 objLoc[4];
    f32 dirVec[4];
    f32 idVec[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    f32 ballColorBG[4] = {0.5f, 0.5f, 0.5f, 0.25f};
    f32 ballColorFG[4] = {0.5f, 0.5f, 0.5f, 0.25f};
    f32 xClearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 ui_cameraPosition[4] = {0.0f, 0.0f, -100.0f, 0.0f};
    f32 ballVertData[4][3] = {
        {-0.03f, 0.03f, 0.0f},
        {0.03f, 0.03f, 0.0f},
        {-0.03f, -0.03f, 0.0f},
        {0.03f, -0.03f, 0.0f},
    };
    f32 ballUVs[4][4] = {
        {1.0f, 0.0f, 1.0f, 1.0f},
        {0.0f, 0.0f, 1.0f, 1.0f},
        {1.0f, 1.0f, 1.0f, 1.0f},
        {0.0f, 1.0f, 1.0f, 1.0f},
    };
    f32 xpClearVertices[2][4];
    CA_SCamera* temp_camera;
    f32 spinSpeedSide;
    f32 spinSpeedForward;
    f32 objYLocation;
    f32 fBoostFactor;
    f32 fBoostRingMaxSize;
    f32 fBoostRingMaxSizeNoAlpha;
    f32 fCosAngle;
    f32 fSinx;
    f32 fCosx;
    f32 fSinz;
    f32 fCosz;
    PlayerNumber_t PlayerID;
    int i;
    int j;

    PlayerID = ViewController_GetActivePlayerNumber(viewport);
    if (gGameEffects.bGameBreaker == 0) {
        objYLocation = -0.23f;
    } else {
        objYLocation = (0.23f - 0.17f) * (GameEffects_GetLetterboxHeight() / GB_LETTERBOX_HEIGHT) + -0.23f;
    }
    gUIObjSettings[viewport].vPosition[1] = objYLocation;
    objLoc[0] = gUIObjSettings[viewport].vPosition[0];
    objLoc[1] = gUIObjSettings[viewport].vPosition[1];
    objLoc[2] = gUIObjSettings[viewport].vPosition[2];
    objLoc[3] = 1.0f;
    xpClearVertices[0][0] = 0.5f;
    xpClearVertices[0][1] = 0.5f;
    xpClearVertices[0][2] = 1.0f;
    xpClearVertices[0][3] = 1.0f;
    xpClearVertices[1][0] = 1.0f;
    xpClearVertices[1][1] = 1.0f;
    xpClearVertices[1][2] = 1.0f;
    xpClearVertices[1][3] = 1.0f;

    // clear the depth of the lower right quarter of the view
    PR_vSetCurrentUsage(PR_USAGE_2D);
    PR_vSetCurrentColor(xClearColor);
    RC_ApplyCurrentViewport();
    RenderState_SetDrawFlags(0);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_NOTHING, RENDERSURFACE_FORMAT_32BIT);
    RenderState_Flush();
    GXSetZMode(1, GX_ALWAYS, 1);
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, xpClearVertices[0], NULL, NULL, 2);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_Flush();

    // the display's own camera
    temp_camera = RC_spGetCurrentRenderCtxCamera();
    CA_vSetDefaultCamera(gpUIObjCamera);
    Camera_SetCameraPositionAndTarget(gpUIObjCamera, ui_cameraPosition, gUIObjLookAtTarget);
    CA_vSetCameraFieldOfView(gpUIObjCamera, 0.00879646f);
    UI_Obj_SetCurrentRenderCtxCamera(gpUIObjCamera);
    RC_UpdateCurrentScreenMatrices();
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_SetCameraMatrices();

    fBoostFactor = (f32)gPlayers[PlayerID].swing.iPowerBoost / SWING_MAX_POWER_BOOST;
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    DS_vEnableZBufferUpdate(1);
    PR_vSetCurrentUsage(PR_USAGE_3D);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GREATER, 1);

    // the ball
    RenderState_SetBankTexture(gpUIObjTexBank, gpUIObjBaseTexture);
    RenderState_Flush();
    for (i = 0; i < 4; i++) {
        ballVerts[i][0] = ballVertData[i][0] + gUIObjSettings[viewport].vPosition[0];
        ballVerts[i][1] = ballVertData[i][1] + gUIObjSettings[viewport].vPosition[1];
        ballVerts[i][2] = ballVertData[i][2] + gUIObjSettings[viewport].vPosition[2];
        ballVerts[i][3] = 1.0f;
    }
    PR_vSetCurrentColor(ballColorBG);
    PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, ballVerts[0], NULL, ballUVs[0], 4);

    // the ball again, for the power boost
    for (i = 0; i < 4; i++) {
        ballVerts[i][0] = fBoostFactor * ballVertData[i][0] + gUIObjSettings[viewport].vPosition[0];
        ballVerts[i][1] = fBoostFactor * ballVertData[i][1] + gUIObjSettings[viewport].vPosition[1];
        ballVerts[i][2] = fBoostFactor * ballVertData[i][2] + gUIObjSettings[viewport].vPosition[2];
        ballVerts[i][3] = 1.0f;
    }
    RenderState_SetBankTexture(gpUIObjTexBank, gpUIObjBoostTexture);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    if (gPlayers[PlayerID].swing.iPowerBoost > 0) {
        vec4flt_Copy3(gBoostLevelColors[gPlayers[PlayerID].swing.iPowerBoost - 1], ballColorFG);
    }
    PR_vSetCurrentColor(ballColorFG);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, ballVerts[0], NULL, ballUVs[0], 4);

    // the rings
    RenderState_SetBankTexture(gpUIObjTexBank, gpUIObjRingTexture);
    RenderState_Flush();
    fBoostRingMaxSize = gUIObjSettings[0].fBoostRingMaxSize;
    fBoostRingMaxSizeNoAlpha = gUIObjSettings[0].fBoostRingFadeSize;
    for (i = 0; i < gPlayers[PlayerID].swing.iPowerBoost; i++) {
        if (!(gUIObjBoostRingSizes[i] > fBoostRingMaxSize)) {
            for (j = 0; j < 4; j++) {
                ballVerts[j][0] = ballVertData[j][0] * gUIObjBoostRingSizes[i]
                        + gUIObjSettings[viewport].vPosition[0];
                ballVerts[j][1] = ballVertData[j][1] * gUIObjBoostRingSizes[i]
                        + gUIObjSettings[viewport].vPosition[1];
                ballVerts[j][2] = ballVertData[j][2] * gUIObjBoostRingSizes[i]
                        + gUIObjSettings[viewport].vPosition[2];
                ballVerts[j][3] = 1.0f;
            }
            if (gUIObjBoostRingSizes[i] < fBoostRingMaxSizeNoAlpha) {
                ballColorFG[0] = gBoostLevelColors[i][0];
                ballColorFG[1] = gBoostLevelColors[i][1];
                ballColorFG[2] = gBoostLevelColors[i][2];
                ballColorFG[3] = 1.0f;
            } else {
                ballColorFG[0] = gBoostLevelColors[i][0];
                ballColorFG[1] = gBoostLevelColors[i][1];
                ballColorFG[2] = gBoostLevelColors[i][2];
                ballColorFG[3] = 1.0f - (gUIObjBoostRingSizes[i] - fBoostRingMaxSizeNoAlpha)
                        / (fBoostRingMaxSize - fBoostRingMaxSizeNoAlpha);
            }
            PR_vSetCurrentColor(ballColorFG);
            PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, ballVerts[0], NULL, ballUVs[0], 4);
            gUIObjBoostRingSizes[i] += gUIObjSettings[0].fBoostRingGrowth;
        }
    }

    // the spin
    if (gPlayers[PlayerID].swing.iSpinBoost > 0) {
        SW_vGetCurrentSpin(PlayerID, &spinSpeedSide, &spinSpeedForward);
        if (spinSpeedSide != 0.0f || spinSpeedForward != 0.0f) {
            dirVec[0] = spinSpeedForward;
            dirVec[1] = spinSpeedSide;
            dirVec[2] = 0.0f;
            dirVec[3] = 1.0f;
            LLMath_Normalize3(dirVec, dirVec);
            fCosAngle = (LLMath_DotProduct3(idVec, dirVec) < -1.0f) ? -1.0f
                 : ((LLMath_DotProduct3(idVec, dirVec) > 1.0f) ? 1.0f : LLMath_DotProduct3(idVec, dirVec));
            gUIObjSettings[viewport].fSpinAngle = acosf(fCosAngle);
            if (spinSpeedSide < 0.0f) {
                gUIObjSettings[viewport].fSpinAngle = -gUIObjSettings[viewport].fSpinAngle;
            }
            LLMath_IdentifyMat(rotMat);
            LLMath_IdentifyMat(rotMatX);
            LLMath_IdentifyMat(rotMatZ);
            LLMath_IdentifyMat(scaleMat);
            scaleMat[0][0] = gUIObjSettings[viewport].fModelScale;
            scaleMat[1][1] = gUIObjSettings[viewport].fModelScale;
            scaleMat[2][2] = gUIObjSettings[viewport].fModelScale;
            fSinx = sinf(gUIObjSettings[viewport].fRoll);
            fCosx = cosf(gUIObjSettings[viewport].fRoll);
            fSinz = sinf(gUIObjSettings[viewport].fSpinAngle);
            fCosz = cosf(gUIObjSettings[viewport].fSpinAngle);
            if (spinSpeedForward < 0.0f && spinSpeedSide < 0.0f) {
                gUIObjSettings[viewport].fRoll += (fabsf(spinSpeedForward)
                        > fabsf(spinSpeedSide)) ? fabsf(spinSpeedForward) : fabsf(spinSpeedSide);
            } else {
                gUIObjSettings[viewport].fRoll += (fabsf(spinSpeedForward)
                        > fabsf(spinSpeedSide)) ? fabsf(spinSpeedForward) : fabsf(spinSpeedSide);
            }
            if (gUIObjSettings[viewport].fRoll > 2.0f * PI) {
                gUIObjSettings[viewport].fRoll = 0.0f;
            } else if (gUIObjSettings[viewport].fRoll < 0.0f) {
                gUIObjSettings[viewport].fRoll = 2.0f * PI;
            }
            rotMatX[1][1] = fCosx;
            rotMatX[1][2] = fSinx;
            rotMatX[2][1] = -fSinx;
            rotMatX[2][2] = fCosx;
            rotMatZ[0][0] = fCosz;
            rotMatZ[0][1] = fSinz;
            rotMatZ[1][0] = -fSinz;
            rotMatZ[1][1] = fCosz;
            LLMath_mat44fltMultiplyList33(rotMatZ, rotMatX, rotMat, 3);

            LLMath_CopyMat44(gpUIObjModel->mRotation, mSavedRotation);
            LLMath_CopyMat44(gpUIObjModel->mScale, mSavedScale);
            LLMath_CopyMat44(gpUIObjModel->mObjToWorld, mSavedObjToWorld);
            LLMath_mat44fltMultiplyList33(rotMat, gpUIObjModel->mRotation, gpUIObjModel->mRotation, 3);
            LLMath_mat44fltMultiplyList33(scaleMat, gpUIObjModel->mScale, gpUIObjModel->mScale, 3);
            Object_UpdateO2WComposed33(gpUIObjModel);
            LLMath_CopyVec(objLoc, gpUIObjModel->mObjToWorld[3]);
            gpUIObjModel->mObjToWorld[3][3] = 1.0f;
            UI_Obj_DrawSpinModel();
            LLMath_CopyMat44(mSavedRotation, gpUIObjModel->mScale);
            LLMath_CopyMat44(mSavedScale, gpUIObjModel->mRotation);
            LLMath_CopyMat44(mSavedObjToWorld, gpUIObjModel->mObjToWorld);
        }
    }

    RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
    UI_Obj_SetCurrentRenderCtxCamera(temp_camera);
    RenderState_SetCameraMatrices();
    RC_UpdateCurrentScreenMatrices();
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetConstantAlphaOn(0);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_Flush();
}

// Draws the spin model, see-through and lit a dim blue.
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

static void UI_Obj_SetCurrentRenderCtxCamera(CA_SCamera* pCamera) {
    RC_vSetRenderCtxCamera(*gppCurrentRenderCtx, pCamera);
}

// Draws the mesh's part nDrawPart, when that part is in use.
static void UI_Obj_DrawMesh(UObjMesh* pMesh) {
    if (pMesh->abPartUsed[pMesh->nDrawPart] != 0) {
        ObjPart_Draw(&pMesh->pParts[pMesh->nDrawPart]);
    }
}
