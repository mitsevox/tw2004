// GoLightFogEnv.c: the light-fog environments (LF_ENV_*): a fog and a group of lights each, for the
// characters, the objects and the terrain. One is current at a time; the setters here fill it from
// the hole's lighting and fog data or from a character's own light settings.

#include "lighting.h"
#include "camera.h"
#include "ball.h"

LF_SLightFogEnvMgr  gLightFogEnvMgr;
LF_SLightFogEnvMgr* gpLightFogEnvMgr = &gLightFogEnvMgr;

static void LF_vInitLightFogEnvironment(LF_SLightFogEnvironment* spLightFogEnvironment_p);
static void LF_vFreeLightFogEnvironment(LF_SLightFogEnvironment* spLightFogEnvironment_p);
static f32 LF_fComputeAngleBetweenLightAndCamera(s32 eLightIndex_p, CA_SCamera* spCamera_p);
static f32 LI_fComputeAngleBetweenLightAndCamera(LI_SLight* spLight_p, CA_SCamera* spCamera_p);

void LF_vInitModule(void) {
    int iLightFogEnvironment;
    LF_SLightFogEnvironment* spLightFogEnvironment = gpLightFogEnvMgr->aEnvironments;

    for (iLightFogEnvironment = 0; iLightFogEnvironment < LF_NUM_ENVIRONMENTS; iLightFogEnvironment++) {
        LF_vInitLightFogEnvironment(spLightFogEnvironment);
        spLightFogEnvironment++;
    }
    LF_vSetCurrentLightFogEnvironment(LF_ENV_CHARACTERS);
    LF_vApplyLightingEnvironment();
    LF_UseCurrentFogSettings();
}

void LF_vCloseModule(void) {
    int iLightFogEnvironment;
    LF_SLightFogEnvironment* spLightFogEnvironment = gpLightFogEnvMgr->aEnvironments;

    for (iLightFogEnvironment = 0; iLightFogEnvironment < LF_NUM_ENVIRONMENTS; iLightFogEnvironment++) {
        LF_vFreeLightFogEnvironment(spLightFogEnvironment);
        spLightFogEnvironment++;
    }
}

// Lights the current environment from the hole's light descriptions, at half their color. The
// ambient light takes the first ambient description (the fifth description when none is ambient);
// the key and fill lights take the first three in order, stepping over an ambient one; the bounce
// light always takes the fourth description.
void LF_vSetLightingEnvironment(TGD_LightingData* xpLightingData_p) {
    LF_SLightFogEnvironment* spLightFogEnvironment;
    LI_SLight* spLight;
    TGD_LightDesc* xpLightDesc;
    TGD_LightDesc* pAmbientDesc;
    u8 bAddOne;
    int i;

    spLightFogEnvironment = LF_spGetCurrentLightFogEnvironment();
    for (i = 0; i < TGD_NUM_LIGHTS; i++) {
        pAmbientDesc = &xpLightingData_p->aLights[i];
        if (pAmbientDesc->nType == LI_TYPE_AMBIENT) break;
    }
    spLight = spLightFogEnvironment->group.apLights[LI_LIGHT_AMBIENT];
    spLight->nType = LI_TYPE_AMBIENT;
    LLMath_Scale(0.5f, pAmbientDesc->vColor, spLight->u.ambient.vColor);
    spLight->u.ambient.fIntensity = 1.0f;
    spLight->u.ambient.fScale = 1.0f;

    bAddOne = 0;
    if (xpLightingData_p->aLights[0].nType == LI_TYPE_AMBIENT) {
        bAddOne = 1;
    }
    xpLightDesc = bAddOne ? &xpLightingData_p->aLights[1] : &xpLightingData_p->aLights[0];
    spLight = spLightFogEnvironment->group.apLights[LI_LIGHT_KEY];
    spLight->nType = LI_TYPE_DIRECTIONAL;
    LLMath_Scale(0.5f, xpLightDesc->vColor, spLight->u.directional.vColor);
    LLMath_CopyVec(xpLightDesc->vDirection, spLight->u.directional.vDirection);
    spLight->u.directional.fIntensity = 1.0f;
    spLight->u.directional.fUnread1 = 1.0f;
    spLight->u.directional.fUnread2 = 1.0f;
    spLight->u.directional.fUnread3 = 1.0f;

    bAddOne = 0;
    for (i = 0; i < 2; i++) {
        if (xpLightingData_p->aLights[i].nType == LI_TYPE_AMBIENT) {
            bAddOne = 1;
        }
    }
    xpLightDesc = bAddOne ? &xpLightingData_p->aLights[2] : &xpLightingData_p->aLights[1];
    spLight = spLightFogEnvironment->group.apLights[LI_LIGHT_FILL_LEFT];
    spLight->nType = LI_TYPE_DIRECTIONAL;
    LLMath_Scale(0.5f, xpLightDesc->vColor, spLight->u.directional.vColor);
    LLMath_CopyVec(xpLightDesc->vDirection, spLight->u.directional.vDirection);
    spLight->u.directional.fIntensity = 1.0f;
    spLight->u.directional.fUnread1 = 1.0f;
    spLight->u.directional.fUnread2 = 1.0f;
    spLight->u.directional.fUnread3 = 1.0f;

    bAddOne = 0;
    for (i = 0; i < 3; i++) {
        if (xpLightingData_p->aLights[i].nType == LI_TYPE_AMBIENT) {
            bAddOne = 1;
        }
    }
    xpLightDesc = bAddOne ? &xpLightingData_p->aLights[3] : &xpLightingData_p->aLights[2];
    spLight = spLightFogEnvironment->group.apLights[LI_LIGHT_FILL_RIGHT];
    spLight->nType = LI_TYPE_DIRECTIONAL;
    LLMath_Scale(0.5f, xpLightDesc->vColor, spLight->u.directional.vColor);
    LLMath_CopyVec(xpLightDesc->vDirection, spLight->u.directional.vDirection);
    spLight->u.directional.fIntensity = 1.0f;
    spLight->u.directional.fUnread1 = 1.0f;
    spLight->u.directional.fUnread2 = 1.0f;
    spLight->u.directional.fUnread3 = 1.0f;

    spLight = spLightFogEnvironment->group.apLights[LI_LIGHT_BOUNCE];
    spLight->nType = LI_TYPE_DIRECTIONAL;
    LLMath_Scale(0.5f, xpLightingData_p->aLights[3].vColor, spLight->u.directional.vColor);
    LLMath_CopyVec(xpLightingData_p->aLights[3].vDirection, spLight->u.directional.vDirection);
    spLight->u.directional.fIntensity = 1.0f;
    spLight->u.directional.fUnread1 = 1.0f;
    spLight->u.directional.fUnread2 = 1.0f;
    spLight->u.directional.fUnread3 = 1.0f;
}

// Works out the angle between the key light and the camera's view, and does nothing with it.
void LF_vSetDynamicLightModifiers(void) {
    LF_spGetCurrentLightFogEnvironment();
    LF_fComputeAngleBetweenLightAndCamera(LI_LIGHT_KEY, RC_spGetCurrentRenderCtxCamera());
}

// Gives the current environment's lights a character's settings: each light's intensity, and the
// color the key light is tinted with.
void LF_vSetLightModifiers(LightParams* pParams) {
    LF_SLightFogEnvironment* spLightFogEnvironment;
    LI_SLight* spLight;

    spLightFogEnvironment = LF_spGetCurrentLightFogEnvironment();
    vec4flt_Copy3(pParams->vKeyLightColor, spLightFogEnvironment->group.vKeyLightColor);
    spLight = spLightFogEnvironment->group.apLights[LI_LIGHT_AMBIENT];
    spLight->u.ambient.fIntensity = pParams->fAmbientIntensity;
    spLight = spLightFogEnvironment->group.apLights[LI_LIGHT_KEY];
    spLight->u.directional.fIntensity = pParams->fKeyIntensity;
    spLight->u.directional.fUnread1 = pParams->fUnreadKeySetting;
    spLight->u.directional.fUnread2 = pParams->fUnreadKeySetting;
    spLight = spLightFogEnvironment->group.apLights[LI_LIGHT_FILL_LEFT];
    spLight->u.directional.fIntensity = pParams->fFillLeftIntensity;
    spLight->u.directional.fUnread1 = 1.0f;
    spLight->u.directional.fUnread2 = 1.0f;
    spLight = spLightFogEnvironment->group.apLights[LI_LIGHT_FILL_RIGHT];
    spLight->u.directional.fIntensity = pParams->fFillRightIntensity;
    spLight->u.directional.fUnread1 = 1.0f;
    spLight->u.directional.fUnread2 = 1.0f;
    spLight = spLightFogEnvironment->group.apLights[LI_LIGHT_BOUNCE];
    spLight->u.directional.fIntensity = pParams->fBounceIntensity;
    spLight->u.directional.fUnread1 = 1.0f;
    spLight->u.directional.fUnread2 = 1.0f;
}

// Gives the current environment the hole's fog.
void LF_SetFoggingEnvironment(TGD_FoggingData* pFogging) {
    LF_SLightFogEnvironment* spLightFogEnvironment;

    spLightFogEnvironment = LF_spGetCurrentLightFogEnvironment();
    FG_SetFogRotation(&spLightFogEnvironment->fog, pFogging->fRotation);
    FG_SetFogDirection(&spLightFogEnvironment->fog, 0, pFogging->aDirections[0].vColor,
                       pFogging->aDirections[0].fDistance);
    FG_SetFogDirection(&spLightFogEnvironment->fog, 1, pFogging->aDirections[1].vColor,
                       pFogging->aDirections[1].fDistance);
    FG_SetFogDirection(&spLightFogEnvironment->fog, 2, pFogging->aDirections[2].vColor,
                       pFogging->aDirections[2].fDistance);
    FG_SetFogDirection(&spLightFogEnvironment->fog, 3, pFogging->aDirections[3].vColor,
                       pFogging->aDirections[3].fDistance);
}

static void LF_vInitLightFogEnvironment(LF_SLightFogEnvironment* spLightFogEnvironment_p) {
    LI_vInitGeneralLighting(&spLightFogEnvironment_p->group, LI_NUM_LIGHTS);
    LI_InitLightFogEnvironment_Empty(spLightFogEnvironment_p);
}

static void LF_vFreeLightFogEnvironment(LF_SLightFogEnvironment* spLightFogEnvironment_p) {
    LI_FreeGroupLights(&spLightFogEnvironment_p->group);
    LI_FreeLightFogEnvironment_Empty(spLightFogEnvironment_p);
}

static f32 LF_fComputeAngleBetweenLightAndCamera(s32 eLightIndex_p, CA_SCamera* spCamera_p) {
    return LI_fComputeAngleBetweenLightAndCamera(
            LF_spGetCurrentLightFogEnvironment()->group.apLights[eLightIndex_p], spCamera_p);
}

// The angle between the camera's view direction and the direction toward a directional light, in
// radians.
static f32 LI_fComputeAngleBetweenLightAndCamera(LI_SLight* spLight_p, CA_SCamera* spCamera_p) {
    return acosf(LLMath_DotProduct3(spCamera_p->mViewToWorld[2], spLight_p->u.directional.vDirection));
}
