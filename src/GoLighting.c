// GoLighting.c: the scene's lights. Lighting environments (a group of lights each, lighting.h) take
// their lights from a pool of 25; one environment at a time is loaded, as up to four directional
// lights and an ambient color, and handed to the graphics chip before something lit is drawn.

#include "lighting.h"
#include "camera.h"
#include "gx.h"
#include "dynobj.h"
#include "unsorted/cull.h"
#include "character.h"

LI_SLightingMgr gLighting;
LI_SLightingMgr* gpLighting = &gLighting;

static void LI_vBuildColoredColorMatrix(LI_SLightingEnvironment* spLightingEnvironment_p);
static LI_SLight* LI_AllocLight(void);
static void LI_FreeLight(LI_SLight* spLight);

static f32 LI_OrderConstants(void) {   // fake match: never called, puts 1.0f first in the constants
    return 1.0f;
}

static const GXColor gLightingWhite = {0xFF, 0xFF, 0xFF, 0xFF};

// Makes the pool (every light free), loads no lights, and sets the graphics chip's ambient and
// material colors to white.
void LI_vInitModule(void) {
    GXColor ambient;
    GXColor material;
    LI_SLight* spLight;
    s32 i;

    gpLighting->nUnreadNumLights = LI_NUM_POOL_LIGHTS;
    gpLighting->pPool = Circular_MemAllocFunc(LI_NUM_POOL_LIGHTS * sizeof(LI_SLight), MEMTYPE_LOW, 16,
                                              "GoLighting.c", 248);
    gpLighting->pFirstLight = gpLighting->pPool;
    gpLighting->pUsed = NULL;
    gpLighting->pFree = NULL;
    spLight = gpLighting->pFirstLight;
    for (i = 0; i < LI_NUM_POOL_LIGHTS; i++) {
        spLight->pNext = spLight;
        spLight->pPrev = spLight;
        if (gpLighting->pFree != NULL) {
            spLight->pNext = gpLighting->pFree;
            spLight->pPrev = gpLighting->pFree->pPrev;
            if (gpLighting->pFree->pPrev != NULL) {
                gpLighting->pFree->pPrev->pNext = spLight;
            }
            gpLighting->pFree->pPrev = spLight;
        }
        gpLighting->pFree = spLight;
        spLight++;
    }
    gpLighting->nFree = LI_NUM_POOL_LIGHTS;
    gpLighting->nUsed = 0;
    gpLighting->vAmbient[3] = 128.0f;
    gpLighting->vUnread1[0] = 0.0f;
    gpLighting->vUnread1[1] = 0.0f;
    gpLighting->vUnread1[2] = 0.0f;
    gpLighting->aScaledDirectionalColors[0][3] = 0.0f;
    gpLighting->aScaledDirectionalColors[1][3] = 0.0f;
    gpLighting->aScaledDirectionalColors[2][3] = 0.0f;
    gpLighting->aScaledDirectionalColors[3][3] = 0.0f;
    vec4flt_Zero(gpLighting->vUnread2);
    LI_vUseLightingEnvironment(NULL);
    ambient = gLightingWhite;
    material = gLightingWhite;
    GXSetChanAmbColor(GX_COLOR0A0, ambient);
    GXSetChanMatColor(GX_COLOR0A0, material);
}

void LI_vCloseModule(void) {
    if (gpLighting->pPool != NULL) {
        Circular_MemFreeFunc(gpLighting->pPool);
        gpLighting->pPool = NULL;
    }
}

// Works out the colors the lights are drawn with: the loaded ones times the environment's brightness
// (aColorModifiers[0]), and the first directional light's times its key light color as well. Without an
// environment they stay as loaded. The directional lights not in use become black.
static void LI_vBuildColoredColorMatrix(LI_SLightingEnvironment* spLightingEnvironment_p) {
    f32 xModifiedGeneralColorationColor[4];
    s32 iLight;
    f32* xpColorMatrixVec = gpLighting->aDirectionalColors[0];
    f32* xpColoredColorMatrixVec = gpLighting->aScaledDirectionalColors[0];

    if (spLightingEnvironment_p != NULL) {
        xModifiedGeneralColorationColor[0] = 1.0f;
        xModifiedGeneralColorationColor[1] = 1.0f;
        xModifiedGeneralColorationColor[2] = 1.0f;
        xModifiedGeneralColorationColor[3] = 1.0f;
        LLMath_Scale3(spLightingEnvironment_p->aColorModifiers[0], xModifiedGeneralColorationColor,
                      xModifiedGeneralColorationColor);
    } else {
        xModifiedGeneralColorationColor[0] = 1.0f;
        xModifiedGeneralColorationColor[1] = 1.0f;
        xModifiedGeneralColorationColor[2] = 1.0f;
        xModifiedGeneralColorationColor[3] = 1.0f;
    }
    LLMath_MultiplyVec(gpLighting->vAmbient, xModifiedGeneralColorationColor, gpLighting->vScaledAmbient);
    for (iLight = gpLighting->nDirectionals; iLight > 0; iLight--) {
        LLMath_MultiplyVec(xpColorMatrixVec, xModifiedGeneralColorationColor, xpColoredColorMatrixVec);
        xpColorMatrixVec += 4;
        xpColoredColorMatrixVec += 4;
    }
    xModifiedGeneralColorationColor[0] = 1.0f;
    xModifiedGeneralColorationColor[1] = 1.0f;
    xModifiedGeneralColorationColor[2] = 1.0f;
    xModifiedGeneralColorationColor[3] = 1.0f;
    if (spLightingEnvironment_p != NULL) {
        spLightingEnvironment_p->vKeyLightColor[3] = 1.0f;
        LLMath_MultiplyVec(spLightingEnvironment_p->vKeyLightColor, xModifiedGeneralColorationColor,
                           xModifiedGeneralColorationColor);
        LLMath_Scale3(spLightingEnvironment_p->aColorModifiers[0], xModifiedGeneralColorationColor,
                      xModifiedGeneralColorationColor);
    }
    LLMath_MultiplyVec(gpLighting->aDirectionalColors[0], xModifiedGeneralColorationColor,
                       gpLighting->aScaledDirectionalColors[0]);
    for (iLight = gpLighting->nDirectionals; iLight < LI_MAX_DIRECTIONAL_LIGHTS; iLight++) {
        vec4flt_Zero(xpColoredColorMatrixVec);
        xpColoredColorMatrixVec += 4;
    }
}

// Takes iNumLights lights from the pool for the environment, at full brightness.
void LI_vInitGeneralLighting(LI_SLightingEnvironment* spLightingEnvironment_p, s32 iNumLights) {
    s32 i = iNumLights;
    LI_SLight** ppLight = spLightingEnvironment_p->apLights;

    spLightingEnvironment_p->nLights = iNumLights;
    for (; i > 0; i--) {
        *ppLight = LI_AllocLight();
        ppLight++;
    }
    spLightingEnvironment_p->vKeyLightColor[0] = 1.0f;
    spLightingEnvironment_p->vKeyLightColor[1] = 1.0f;
    spLightingEnvironment_p->vKeyLightColor[2] = 1.0f;
    spLightingEnvironment_p->vKeyLightColor[3] = 1.0f;
    spLightingEnvironment_p->aColorModifiers[0] = 1.0f;
    spLightingEnvironment_p->aColorModifiers[1] = 1.0f;
    spLightingEnvironment_p->aColorModifiers[2] = 1.0f;
    spLightingEnvironment_p->aColorModifiers[3] = 1.0f;
}

// Gives the environment's lights back to the pool.
void LI_FreeGroupLights(LI_SLightingEnvironment* spLightingEnvironment_p) {
    s32 i;
    LI_SLight** ppLight = spLightingEnvironment_p->apLights;

    for (i = spLightingEnvironment_p->nLights; i > 0; i--) {
        LI_FreeLight(*ppLight);
        ppLight++;
    }
}

// Builds the rotation M from a yaw (y, about the y axis), a pitch (p, about x) and a roll (r, about z),
// in radians.
static void LI_vEulerAnglesRYP(f32 y, f32 p, f32 r, f32 (*M)[4]) {
    f32 matY[4][4];
    f32 matP[4][4];
    f32 matR[4][4];

    LLMath_IdentifyMat(matY);
    LLMath_IdentifyMat(matP);
    LLMath_IdentifyMat(matR);
    matY[2][0] = sinf(y);
    matY[2][2] = cosf(y);
    matP[1][2] = sinf(p);
    matP[1][1] = cosf(p);
    matR[0][1] = sinf(r);
    matR[0][0] = cosf(r);
    matY[0][2] = -matY[2][0];
    matY[0][0] = matY[2][2];
    matP[2][1] = -matP[1][2];
    matP[2][2] = matP[1][1];
    matR[1][0] = -matR[0][1];
    matR[1][1] = matR[0][0];
    LLMath_mat44fltMultiplyList33(matY, matP, M, 3);
    LLMath_mat44fltMultiplyList33(matR, M, M, 3);
}

// Loads an environment's lights, or none (NULL). Without an ambient light the ambient color is a dark
// gray.
void LI_vUseLightingEnvironment(LI_SLightingEnvironment* spLightingEnvironment_p) {
    LI_SLight** ppLight;
    LI_SLight* spLight;
    s32 i;
    s32 iLight;
    u8 boAmbientFound = 0;

    gpLighting->nDirectionals = 0;
    if (spLightingEnvironment_p != NULL) {
        i = spLightingEnvironment_p->nLights;
        ppLight = spLightingEnvironment_p->apLights;
        for (; i > 0; i--) {
            spLight = *ppLight++;
            switch (spLight->nType) {
            case LI_TYPE_NONE:
                break;
            case LI_TYPE_AMBIENT:
                boAmbientFound = 1;
                gpLighting->vAmbient[0] =
                    255.0f * (spLight->u.ambient.fScale
                              * (spLight->u.ambient.vColor[0] * spLight->u.ambient.fIntensity));
                gpLighting->vAmbient[1] =
                    255.0f * (spLight->u.ambient.fScale
                              * (spLight->u.ambient.vColor[1] * spLight->u.ambient.fIntensity));
                gpLighting->vAmbient[2] =
                    255.0f * (spLight->u.ambient.fScale
                              * (spLight->u.ambient.vColor[2] * spLight->u.ambient.fIntensity));
                break;
            case LI_TYPE_DIRECTIONAL:
                gpLighting->aDirectionalColors[gpLighting->nDirectionals][0] =
                    255.0f * (spLight->u.directional.vColor[0] * spLight->u.directional.fIntensity);
                gpLighting->aDirectionalColors[gpLighting->nDirectionals][1] =
                    255.0f * (spLight->u.directional.vColor[1] * spLight->u.directional.fIntensity);
                gpLighting->aDirectionalColors[gpLighting->nDirectionals][2] =
                    255.0f * (spLight->u.directional.vColor[2] * spLight->u.directional.fIntensity);
                gpLighting->aUnreadDirectionX[gpLighting->nDirectionals] =
                    spLight->u.directional.vDirection[0];
                gpLighting->aUnreadDirectionY[gpLighting->nDirectionals] =
                    spLight->u.directional.vDirection[1];
                gpLighting->aUnreadDirectionZ[gpLighting->nDirectionals] =
                    spLight->u.directional.vDirection[2];
                vec4flt_Copy3(spLight->u.directional.vDirection,
                              gpLighting->aDirections[gpLighting->nDirectionals]);
                gpLighting->nDirectionals++;
                break;
            }
        }
    }
    if (!boAmbientFound) {
        gpLighting->vAmbient[0] = 63.75f;
        gpLighting->vAmbient[1] = 63.75f;
        gpLighting->vAmbient[2] = 63.75f;
    }
    for (iLight = gpLighting->nDirectionals; iLight < LI_MAX_DIRECTIONAL_LIGHTS; iLight++) {
        gpLighting->aUnreadDirectionX[iLight] = 0.0f;
        gpLighting->aUnreadDirectionY[iLight] = 0.0f;
        gpLighting->aUnreadDirectionZ[iLight] = 0.0f;
        gpLighting->aDirectionalColors[iLight][0] = 0.0f;
        gpLighting->aDirectionalColors[iLight][1] = 0.0f;
        gpLighting->aDirectionalColors[iLight][2] = 0.0f;
    }
    LI_vBuildColoredColorMatrix(spLightingEnvironment_p);
}

// Lights what is drawn next with the loaded lights, for a model drawn in pObj's space (NULL: in world
// space). The chip only has point lights, so each directional light goes very far out along its
// direction, which is turned into camera space first.
void LI_SetGXObjectLights(TObject* pObj) {
    RC_SRenderCtx* pRenderCtx = RC_spGetCurrentRenderCtx();
    GXColor color;
    f32 vDirection[4];
    f32 mWorldToObject[4][4];
    f32 aViewDirections[3][LI_MAX_DIRECTIONAL_LIGHTS];  // every light's x, then every y, then every z
    GXLightObj light;
    f32 (*pDirection)[4];
    u32 uLightMask = 0;
    int iLight;

    color.a = 0x80;
    color.r = gpLighting->vScaledAmbient[0];
    color.g = gpLighting->vScaledAmbient[1];
    color.b = gpLighting->vScaledAmbient[2];
    GXSetChanAmbColor(GX_COLOR0A0, color);
    if (pObj == NULL) {
        pDirection = gpLighting->aDirections;
        for (iLight = 0; iLight < gpLighting->nDirectionals; iLight++) {
            uLightMask |= GX_LIGHT0 << iLight;
            LLMath_mat44fltMultiply33(pRenderCtx->mModelToView, *pDirection, vDirection);
            aViewDirections[0][iLight] = vDirection[0];
            aViewDirections[1][iLight] = vDirection[1];
            aViewDirections[2][iLight] = vDirection[2];
            pDirection++;
        }
    } else {
        LLMath_InvertNormalized(pObj->mRotation, mWorldToObject);
        pDirection = gpLighting->aDirections;
        for (iLight = 0; iLight < gpLighting->nDirectionals; iLight++) {
            uLightMask |= GX_LIGHT0 << iLight;
            LLMath_mat44fltMultiply33(mWorldToObject, *pDirection, vDirection);
            LLMath_mat44fltMultiply33(pRenderCtx->mModelToView, vDirection, vDirection);
            aViewDirections[0][iLight] = vDirection[0];
            aViewDirections[1][iLight] = vDirection[1];
            aViewDirections[2][iLight] = vDirection[2];
            pDirection++;
        }
    }
    for (iLight = 0; iLight < gpLighting->nDirectionals; iLight++) {
        // The light's red is its green and blue too: every directional light shines gray.
        color.r = gpLighting->aScaledDirectionalColors[iLight][0];
        color.g = gpLighting->aScaledDirectionalColors[iLight][0];
        color.b = gpLighting->aScaledDirectionalColors[iLight][0];
        GXInitLightPos(&light, -999999.0f * aViewDirections[0][iLight],
                       999999.0f * aViewDirections[1][iLight], -999999.0f * aViewDirections[2][iLight]);
        GXInitLightColor(&light, color);
        GXLoadLightObjImm(&light, GX_LIGHT0 << iLight);
    }
    GXSetChanCtrl(GX_COLOR0, 1, GX_SRC_REG, GX_SRC_REG, uLightMask, GX_DF_CLAMP, GX_AF_NONE);
    GXSetChanCtrl(GX_ALPHA0, 0, GX_SRC_REG, GX_SRC_REG, 0, GX_DF_NONE, GX_AF_NONE);
}

// Lighting off: what is drawn next takes its vertices' own colors.
void LI_ResetGXLights(void) {
    GXColor gray = {0x80, 0x80, 0x80, 0x80};

    GXSetChanAmbColor(GX_COLOR0A0, gray);
    GXSetChanCtrl(GX_COLOR0A0, 0, GX_SRC_REG, GX_SRC_VTX, 0, GX_DF_CLAMP, GX_AF_NONE);
}

// Aims a directional light, by turning +z through a yaw and a pitch in degrees, and sets its
// intensity.
static inline void LI_InitDirectionalLightYPR(LI_SLight* spLight, f32 yaw, f32 pitch, f32 intensity) {
    f32 xLight2World[4][4];
    f32 xSrcVec[4];

    xSrcVec[0] = 0.0f;
    xSrcVec[1] = 0.0f;
    xSrcVec[2] = 1.0f;
    LI_vEulerAnglesRYP(yaw / 180.0f * PI, pitch / 180.0f * PI, 0.0f, xLight2World);
    LLMath_mat44fltMultiply33(xLight2World, xSrcVec, spLight->u.directional.vDirection);
    spLight->u.directional.fIntensity = intensity;
    spLight->u.directional.fUnread1 = 1.0f;
    spLight->u.directional.fUnread2 = 1.0f;
    spLight->u.directional.fUnread3 = 1.0f;
}

// Gives a light-fog environment's lights the default settings: a dim ambient light and four
// directional ones.
void LI_vInitLightingEnvironment(LI_SLightingEnvironment* pLightingEnvironment) {
    LI_SLight* spLight;

    pLightingEnvironment->vKeyLightColor[0] = 1.0f;
    pLightingEnvironment->vKeyLightColor[1] = 1.0f;
    pLightingEnvironment->vKeyLightColor[2] = 1.0f;

    spLight = pLightingEnvironment->apLights[LI_LIGHT_AMBIENT];
    spLight->nType = LI_TYPE_AMBIENT;
    spLight->u.ambient.vColor[0] = 0.075f;
    spLight->u.ambient.vColor[1] = 0.075f;
    spLight->u.ambient.vColor[2] = 0.075f;
    spLight->u.ambient.fIntensity = 0.8f;
    spLight->u.ambient.fScale = 1.0f;

    spLight = pLightingEnvironment->apLights[LI_LIGHT_KEY];
    spLight->nType = LI_TYPE_DIRECTIONAL;
    spLight->u.directional.vColor[0] = 0.5f;
    spLight->u.directional.vColor[1] = 0.49f;
    spLight->u.directional.vColor[2] = 0.4f;
    LI_InitDirectionalLightYPR(spLight, 175.0f, -17.0f, 1.0f);

    spLight = pLightingEnvironment->apLights[LI_LIGHT_FILL_LEFT];
    spLight->nType = LI_TYPE_DIRECTIONAL;
    spLight->u.directional.vColor[0] = 0.5f;
    spLight->u.directional.vColor[1] = 0.5f;
    spLight->u.directional.vColor[2] = 0.5f;
    LI_InitDirectionalLightYPR(spLight, 63.0f, -5.0f, 0.5f);

    spLight = pLightingEnvironment->apLights[LI_LIGHT_FILL_RIGHT];
    spLight->nType = LI_TYPE_DIRECTIONAL;
    spLight->u.directional.vColor[0] = 0.5f;
    spLight->u.directional.vColor[1] = 0.5f;
    spLight->u.directional.vColor[2] = 0.5f;
    LI_InitDirectionalLightYPR(spLight, -71.0f, -30.0f, 0.58f);

    spLight = pLightingEnvironment->apLights[LI_LIGHT_BOUNCE];
    spLight->nType = LI_TYPE_DIRECTIONAL;
    spLight->u.directional.vColor[0] = 0.5f;
    spLight->u.directional.vColor[1] = 0.5f;
    spLight->u.directional.vColor[2] = 0.5f;
    LI_InitDirectionalLightYPR(spLight, -5.0f, 90.0f, 0.4f);
}

// Takes a light, of no type yet, from the pool.
static LI_SLight* LI_AllocLight(void) {
    LI_SLight* spLight = gpLighting->pFree;

    if (spLight == spLight->pNext) {
        gpLighting->pFree = NULL;
    } else {
        if (spLight == gpLighting->pFree) {
            gpLighting->pFree = spLight->pNext;
        }
        spLight->pPrev->pNext = spLight->pNext;
        spLight->pNext->pPrev = spLight->pPrev;
        spLight->pPrev = spLight;
        spLight->pNext = spLight;
    }
    gpLighting->nFree--;
    if (gpLighting->pUsed != NULL) {
        spLight->pNext = gpLighting->pUsed;
        spLight->pPrev = gpLighting->pUsed->pPrev;
        if (gpLighting->pUsed->pPrev != NULL) {
            gpLighting->pUsed->pPrev->pNext = spLight;
        }
        gpLighting->pUsed->pPrev = spLight;
    }
    gpLighting->pUsed = spLight;
    gpLighting->nUsed++;
    spLight->nType = LI_TYPE_NONE;
    return spLight;
}

// Gives a light back to the pool.
static void LI_FreeLight(LI_SLight* spLight) {
    if (spLight == spLight->pNext) {
        gpLighting->pUsed = NULL;
    } else {
        if (spLight == gpLighting->pUsed) {
            gpLighting->pUsed = spLight->pNext;
        }
        spLight->pPrev->pNext = spLight->pNext;
        spLight->pNext->pPrev = spLight->pPrev;
        spLight->pPrev = spLight;
        spLight->pNext = spLight;
    }
    gpLighting->nUsed--;
    if (gpLighting->pFree != NULL) {
        spLight->pNext = gpLighting->pFree;
        spLight->pPrev = gpLighting->pFree->pPrev;
        if (gpLighting->pFree->pPrev != NULL) {
            gpLighting->pFree->pPrev->pNext = spLight;
        }
        gpLighting->pFree->pPrev = spLight;
    }
    gpLighting->pFree = spLight;
    gpLighting->nFree++;
}

void LI_InitLightFogEnvironment_Empty(LF_SLightFogEnvironment* spLightFogEnvironment_p) {
}

void LI_FreeLightFogEnvironment_Empty(LF_SLightFogEnvironment* spLightFogEnvironment_p) {
}

void LI_InitModules_Empty(void) {
}

void LI_CloseModules_Empty(void) {
}
