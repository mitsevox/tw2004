// GoLightFogEnv.c: the light-fog environments. Each pairs a fog with a group of lights; one is
// current, and the scene is lit and fogged with it. When a hole loads, its lighting and fog data
// fill the current environment.

#include "lighting.h"
#include "camera.h"
#include "ball.h"

LF_SLightFogEnvMgr  gLightFogEnvMgr;
LF_SLightFogEnvMgr* gpLightFogEnvMgr = &gLightFogEnvMgr;

static void LF_vInitLightFogEnvironment(LF_SLightFogEnvironment* pEnv);
static void LF_vFreeLightFogEnvironment(LF_SLightFogEnvironment* pEnv);
static f32 LF_fComputeAngleBetweenLightAndCamera(s32 nLight, CamLens* pLens);
static f32 LF_fComputeAngleToLight(GoLight* pLight, CamLens* pLens);

void LF_vInitModule(void) {
    int i;
    LF_SLightFogEnvironment* pEnv = gpLightFogEnvMgr->aSet;
    for (i = 0; i < NUM_LIGHT_SETS; i++) {
        LF_vInitLightFogEnvironment(pEnv);
        pEnv++;
    }
    LF_vSetCurrentLightFogEnvironment(0);
    LF_LoadCurrentLights();
    LF_UseCurrentFogSettings();
}

void LF_vCloseModule(void) {
    int i;
    LF_SLightFogEnvironment* pEnv = gpLightFogEnvMgr->aSet;
    for (i = 0; i < NUM_LIGHT_SETS; i++) {
        LF_vFreeLightFogEnvironment(pEnv);
        pEnv++;
    }
}

// Lights the current environment from the hole's light descriptions: light 4 takes the first
// directional light, and lights 0-3 the point lights in order, stepping over the directional one.
// Every colour is halved.
void LF_vSetLightingEnvironment(TGD_LightingData* pLighting) {
    LF_SLightFogEnvironment* pEnv;
    GoLight* pLight;
    TGD_LightDesc* pDesc;
    TGD_LightDesc* pDir;
    u8 bAddOne;
    int i;

    pEnv = LF_spGetCurrentLightFogEnvironment();
    for (i = 0; i < 5; i++) {
        pDir = &pLighting->aLight[i];
        if (pDir->nType == 1) break;
    }
    pLight = pEnv->group.apLight[4];
    pLight->nType = 1;
    LLMath_Scale(0.5f, pDir->vColor, pLight->u.ambient.vColor);
    pLight->u.ambient.fIntensity = 1.0f;
    pLight->u.ambient.fScale = 1.0f;

    bAddOne = 0;
    if (pLighting->aLight[0].nType == 1) {
        bAddOne = 1;
    }
    pDesc = bAddOne ? &pLighting->aLight[1] : &pLighting->aLight[0];
    pLight = pEnv->group.apLight[0];
    pLight->nType = 2;
    LLMath_Scale(0.5f, pDesc->vColor, pLight->u.directional.vColor);
    LLMath_CopyVec(pDesc->vDirection, pLight->u.directional.vDirection);
    pLight->u.directional.fIntensity = 1.0f;
    pLight->u.directional.fUnread1 = 1.0f;
    pLight->u.directional.fUnread2 = 1.0f;
    pLight->u.directional.fUnread3 = 1.0f;

    bAddOne = 0;
    for (i = 0; i < 2; i++) {
        if (pLighting->aLight[i].nType == 1) {
            bAddOne = 1;
        }
    }
    pDesc = bAddOne ? &pLighting->aLight[2] : &pLighting->aLight[1];
    pLight = pEnv->group.apLight[1];
    pLight->nType = 2;
    LLMath_Scale(0.5f, pDesc->vColor, pLight->u.directional.vColor);
    LLMath_CopyVec(pDesc->vDirection, pLight->u.directional.vDirection);
    pLight->u.directional.fIntensity = 1.0f;
    pLight->u.directional.fUnread1 = 1.0f;
    pLight->u.directional.fUnread2 = 1.0f;
    pLight->u.directional.fUnread3 = 1.0f;

    bAddOne = 0;
    for (i = 0; i < 3; i++) {
        if (pLighting->aLight[i].nType == 1) {
            bAddOne = 1;
        }
    }
    pDesc = bAddOne ? &pLighting->aLight[3] : &pLighting->aLight[2];
    pLight = pEnv->group.apLight[2];
    pLight->nType = 2;
    LLMath_Scale(0.5f, pDesc->vColor, pLight->u.directional.vColor);
    LLMath_CopyVec(pDesc->vDirection, pLight->u.directional.vDirection);
    pLight->u.directional.fIntensity = 1.0f;
    pLight->u.directional.fUnread1 = 1.0f;
    pLight->u.directional.fUnread2 = 1.0f;
    pLight->u.directional.fUnread3 = 1.0f;

    pLight = pEnv->group.apLight[3];
    pLight->nType = 2;
    LLMath_Scale(0.5f, pLighting->aLight[3].vColor, pLight->u.directional.vColor);
    LLMath_CopyVec(pLighting->aLight[3].vDirection, pLight->u.directional.vDirection);
    pLight->u.directional.fIntensity = 1.0f;
    pLight->u.directional.fUnread1 = 1.0f;
    pLight->u.directional.fUnread2 = 1.0f;
    pLight->u.directional.fUnread3 = 1.0f;
}

void LF_vSetDynamicLightModifiers(void) {
    LF_spGetCurrentLightFogEnvironment();
    LF_fComputeAngleBetweenLightAndCamera(0, Camera_GetCurrentLens());
}

void LF_vSetLightModifiers(LightParams* pParams) {
    LF_SLightFogEnvironment* pEnv;
    GoLight* pLight;
    pEnv = LF_spGetCurrentLightFogEnvironment();
    Vec3Copy(pParams->vKeyLightColor, pEnv->group.vKeyLightColor);
    pLight = pEnv->group.apLight[4];
    pLight->u.ambient.fIntensity = pParams->fAmbientIntensity;
    pLight = pEnv->group.apLight[0];
    pLight->u.directional.fIntensity = pParams->fKeyIntensity;
    pLight->u.directional.fUnread1 = pParams->fUnreadKeySetting;
    pLight->u.directional.fUnread2 = pParams->fUnreadKeySetting;
    pLight = pEnv->group.apLight[1];
    pLight->u.directional.fIntensity = pParams->fFillLeftIntensity;
    pLight->u.directional.fUnread1 = 1.0f;
    pLight->u.directional.fUnread2 = 1.0f;
    pLight = pEnv->group.apLight[2];
    pLight->u.directional.fIntensity = pParams->fFillRightIntensity;
    pLight->u.directional.fUnread1 = 1.0f;
    pLight->u.directional.fUnread2 = 1.0f;
    pLight = pEnv->group.apLight[3];
    pLight->u.directional.fIntensity = pParams->fBounceIntensity;
    pLight->u.directional.fUnread1 = 1.0f;
    pLight->u.directional.fUnread2 = 1.0f;
}

void LF_vSetFoggingEnvironment(TGD_FoggingData* pFogging) {
    LF_SLightFogEnvironment* pEnv;
    pEnv = LF_spGetCurrentLightFogEnvironment();
    FG_vSetFogRotation(&pEnv->fog, pFogging->fRotation);
    FG_spSetFogDirection(&pEnv->fog, 0, pFogging->aDirection[0].vColour, pFogging->aDirection[0].fDistance);
    FG_spSetFogDirection(&pEnv->fog, 1, pFogging->aDirection[1].vColour, pFogging->aDirection[1].fDistance);
    FG_spSetFogDirection(&pEnv->fog, 2, pFogging->aDirection[2].vColour, pFogging->aDirection[2].fDistance);
    FG_spSetFogDirection(&pEnv->fog, 3, pFogging->aDirection[3].vColour, pFogging->aDirection[3].fDistance);
}

static void LF_vInitLightFogEnvironment(LF_SLightFogEnvironment* pEnv) {
    fn_8006E5A8(&pEnv->group, NUM_SET_LIGHTS);
    fn_8006F144(pEnv);
}

static void LF_vFreeLightFogEnvironment(LF_SLightFogEnvironment* pEnv) {
    fn_8006E62C(&pEnv->group);
    fn_8006F148(pEnv);
}

static f32 LF_fComputeAngleBetweenLightAndCamera(s32 nLight, CamLens* pLens) {
    return LF_fComputeAngleToLight(LF_spGetCurrentLightFogEnvironment()->group.apLight[nLight], pLens);
}

static f32 LF_fComputeAngleToLight(GoLight* pLight, CamLens* pLens) {
    return acosf(LLMath_DotProduct3(pLens->mViewToWorld[2], pLight->u.directional.vDirection));
}
