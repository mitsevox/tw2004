// GoLighting.c: the scene's lights. A pool of 25 lights (lighting.h, LI_SLightingMgr) that light groups
// take their lights from, and the loading of a group into the graphics chip: up to four
// directional lights and an ambient color.

#include "lighting.h"
#include "camera.h"
#include "gx.h"
#include "dynobj.h"
#include "unsorted/cull.h"
#include "character.h"

LI_SLightingMgr gLighting;
LI_SLightingMgr* gpLighting = &gLighting;

static void    fn_8006E460(LI_SLightingEnvironment* pGroup);
static LI_SLight* fn_8006EFB8(void);
static void    fn_8006F080(LI_SLight* pLight);

// fake match: stands in for a function the original linker stripped. The file's pool starts with
// 1.0f, before the white below and the 128.0f and 0.0f LI_vInitModule uses first; its
// body is unknown, this one only reproduces the order.
static f32 GoLighting_StrippedFn(void) {
    return 1.0f;
}

const GXColor lbl_80283904 = {0xFF, 0xFF, 0xFF, 0xFF};    // white

// Makes the pool (every light free), loads no lights, and sets channel 4's ambient and material
// colours to white.
void LI_vInitModule(void) {
    GXColor amb;
    GXColor mat;
    LI_SLight* pLight;
    s32 i;

    gpLighting->nPool = NUM_POOL_LIGHTS;
    gpLighting->pPool = Circular_MemAllocFunc(NUM_POOL_LIGHTS * sizeof(LI_SLight), MEMTYPE_LOW, 0x10,
                                                "GoLighting.c", 0xF8);
    gpLighting->pFirstLight = gpLighting->pPool;
    gpLighting->pUsed = NULL;
    gpLighting->pFree = NULL;
    pLight = gpLighting->pFirstLight;
    for (i = 0; i < NUM_POOL_LIGHTS; i++) {
        pLight->pNext = pLight;
        pLight->pPrev = pLight;
        if (gpLighting->pFree != NULL) {
            pLight->pNext = gpLighting->pFree;
            pLight->pPrev = gpLighting->pFree->pPrev;
            if (gpLighting->pFree->pPrev != NULL) {
                gpLighting->pFree->pPrev->pNext = pLight;
            }
            gpLighting->pFree->pPrev = pLight;
        }
        gpLighting->pFree = pLight;
        pLight++;
    }
    gpLighting->nFree = NUM_POOL_LIGHTS;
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
    fn_8006E7A4(NULL);
    amb = lbl_80283904;
    mat = lbl_80283904;
    GXSetChanAmbColor(4, amb);
    GXSetChanMatColor(4, mat);
}

// Frees the pool.
void LI_vCloseModule(void) {
    if (gpLighting->pPool != NULL) {
        Circular_MemFreeFunc(gpLighting->pPool);
        gpLighting->pPool = NULL;
    }
}

// Scales the loaded colours by the group's vBrightness[0] (white without a group) into
// aScaledDirectionalColors and vScaledAmbient, directional light 0 by vKeyLightColor times
// vBrightness[0] instead; the unused directional lights get vec4flt_Zero's vector.
static void fn_8006E460(LI_SLightingEnvironment* pGroup) {
    f32 vScale[4];
    s32 n;
    f32* pColour = gpLighting->aDirectionalColors[0];
    f32* pOut = gpLighting->aScaledDirectionalColors[0];

    if (pGroup != NULL) {
        vScale[0] = 1.0f;
        vScale[1] = 1.0f;
        vScale[2] = 1.0f;
        vScale[3] = 1.0f;
        Vec3_Scale(pGroup->vBrightness[0], vScale, vScale);
    } else {
        vScale[0] = 1.0f;
        vScale[1] = 1.0f;
        vScale[2] = 1.0f;
        vScale[3] = 1.0f;
    }
    LLMath_MultiplyVec(gpLighting->vAmbient, vScale, gpLighting->vScaledAmbient);
    for (n = gpLighting->nDirectionals; n > 0; n--) {
        LLMath_MultiplyVec(pColour, vScale, pOut);
        pColour += 4;
        pOut += 4;
    }
    vScale[0] = 1.0f;
    vScale[1] = 1.0f;
    vScale[2] = 1.0f;
    vScale[3] = 1.0f;
    if (pGroup != NULL) {
        pGroup->vKeyLightColor[3] = 1.0f;
        LLMath_MultiplyVec(pGroup->vKeyLightColor, vScale, vScale);
        Vec3_Scale(pGroup->vBrightness[0], vScale, vScale);
    }
    LLMath_MultiplyVec(gpLighting->aDirectionalColors[0], vScale, gpLighting->aScaledDirectionalColors[0]);
    for (n = gpLighting->nDirectionals; n < NUM_DIRECTIONAL_LIGHTS; n++) {
        vec4flt_Zero(pOut);
        pOut += 4;
    }
}

// Takes nLights lights from the pool for the group.
void LI_vInitGeneralLighting(LI_SLightingEnvironment* pGroup, s32 nLights) {
    s32 n = nLights;
    LI_SLight** ppLight = pGroup->apLights;

    pGroup->nLights = nLights;
    for (; n > 0; n--) {
        *ppLight = fn_8006EFB8();
        ppLight++;
    }
    pGroup->vKeyLightColor[0] = 1.0f;
    pGroup->vKeyLightColor[1] = 1.0f;
    pGroup->vKeyLightColor[2] = 1.0f;
    pGroup->vKeyLightColor[3] = 1.0f;
    pGroup->vBrightness[0] = 1.0f;
    pGroup->vBrightness[1] = 1.0f;
    pGroup->vBrightness[2] = 1.0f;
    pGroup->vBrightness[3] = 1.0f;
}

// Gives the group's lights back to the pool.
void LI_FreeGroupLights(LI_SLightingEnvironment* pGroup) {
    s32 n;
    LI_SLight** ppLight = pGroup->apLights;

    for (n = pGroup->nLights; n > 0; n--) {
        fn_8006F080(*ppLight);
        ppLight++;
    }
}

// Builds pMtx from three rotations: by fA (in the x-z plane) times fB (y-z), then fC (x-y).
static void LI_vEulerAnglesRYP(f32 (*pMtx)[4], f32 fA, f32 fB, f32 fC) {
    f32 mA[4][4];
    f32 mB[4][4];
    f32 mC[4][4];

    LLMath_IdentifyMat(mA);
    LLMath_IdentifyMat(mB);
    LLMath_IdentifyMat(mC);
    mA[2][0] = sinf(fA);
    mA[2][2] = cosf(fA);
    mB[1][2] = sinf(fB);
    mB[1][1] = cosf(fB);
    mC[0][1] = sinf(fC);
    mC[0][0] = cosf(fC);
    mA[0][2] = -mA[2][0];
    mA[0][0] = mA[2][2];
    mB[2][1] = -mB[1][2];
    mB[2][2] = mB[1][1];
    mC[1][0] = -mC[0][1];
    mC[1][1] = mC[0][0];
    LLMath_mat44fltMultiplyList33(mA, mB, pMtx, 3);
    LLMath_mat44fltMultiplyList33(mC, pMtx, pMtx, 3);
}

// Loads a group (or none): the ambient light becomes the ambient color (63.75 gray without
// one), the directional lights fill the directional slots in order; the slots left over are cleared.
void fn_8006E7A4(LI_SLightingEnvironment* pGroup) {
    LI_SLight** ppLight;
    LI_SLight* pLight;
    s32 n;
    s32 i;
    u8 bAmbient = 0;

    gpLighting->nDirectionals = 0;
    if (pGroup != NULL) {
        n = pGroup->nLights;
        ppLight = pGroup->apLights;
        for (; n > 0; n--) {
            pLight = *ppLight++;
            switch (pLight->nType) {
            case LI_TYPE_NONE:
                break;
            case LI_TYPE_AMBIENT:
                bAmbient = 1;
                gpLighting->vAmbient[0] =
                    255.0f * (pLight->u.ambient.fScale
                              * (pLight->u.ambient.vColor[0] * pLight->u.ambient.fIntensity));
                gpLighting->vAmbient[1] =
                    255.0f * (pLight->u.ambient.fScale
                              * (pLight->u.ambient.vColor[1] * pLight->u.ambient.fIntensity));
                gpLighting->vAmbient[2] =
                    255.0f * (pLight->u.ambient.fScale
                              * (pLight->u.ambient.vColor[2] * pLight->u.ambient.fIntensity));
                break;
            case LI_TYPE_DIRECTIONAL:
                gpLighting->aDirectionalColors[gpLighting->nDirectionals][0] =
                    255.0f * (pLight->u.directional.vColor[0] * pLight->u.directional.fIntensity);
                gpLighting->aDirectionalColors[gpLighting->nDirectionals][1] =
                    255.0f * (pLight->u.directional.vColor[1] * pLight->u.directional.fIntensity);
                gpLighting->aDirectionalColors[gpLighting->nDirectionals][2] =
                    255.0f * (pLight->u.directional.vColor[2] * pLight->u.directional.fIntensity);
                gpLighting->aUnreadDirectionX[gpLighting->nDirectionals]
                        = pLight->u.directional.vDirection[0];
                gpLighting->aUnreadDirectionY[gpLighting->nDirectionals]
                        = pLight->u.directional.vDirection[1];
                gpLighting->aUnreadDirectionZ[gpLighting->nDirectionals]
                        = pLight->u.directional.vDirection[2];
                Vec3Copy(pLight->u.directional.vDirection,
                         gpLighting->aDirections[gpLighting->nDirectionals]);
                gpLighting->nDirectionals++;
                break;
            }
        }
    }
    if (!bAmbient) {
        gpLighting->vAmbient[0] = 63.75f;
        gpLighting->vAmbient[1] = 63.75f;
        gpLighting->vAmbient[2] = 63.75f;
    }
    for (i = gpLighting->nDirectionals; i < NUM_DIRECTIONAL_LIGHTS; i++) {
        gpLighting->aUnreadDirectionX[i] = 0.0f;
        gpLighting->aUnreadDirectionY[i] = 0.0f;
        gpLighting->aUnreadDirectionZ[i] = 0.0f;
        gpLighting->aDirectionalColors[i][0] = 0.0f;
        gpLighting->aDirectionalColors[i][1] = 0.0f;
        gpLighting->aDirectionalColors[i][2] = 0.0f;
    }
    fn_8006E460(pGroup);
}

// Loads the lights for drawing pObj (or, without one, in world space): the ambient colour on channel
// 4, then each directional light: its direction, turned into pObj's space and through the camera's
// view, as a position 999999 times as far out with x and z negated, and lit on channel 0.
void fn_8006EADC(TObject* pObj) {
    Camera* pCamera = RC_spGetCurrentRenderCtx();
    GXColor colour;
    f32 vPos[4];
    f32 mInv[4][4];
    f32 aPos[3][NUM_DIRECTIONAL_LIGHTS];   // the lights' directions, x, y and z
    GXLightObj light;
    f32 (*pPoint)[4];
    u32 uMask = 0;
    int i;

    colour.a = 0x80;
    colour.r = gpLighting->vScaledAmbient[0];
    colour.g = gpLighting->vScaledAmbient[1];
    colour.b = gpLighting->vScaledAmbient[2];
    GXSetChanAmbColor(4, colour);
    if (pObj == NULL) {
        pPoint = gpLighting->aDirections;
        for (i = 0; i < gpLighting->nDirectionals; i++) {
            uMask |= 1 << i;
            LLMath_mat44fltMultiply33(pCamera->mModelToView, *pPoint, vPos);
            aPos[0][i] = vPos[0];
            aPos[1][i] = vPos[1];
            aPos[2][i] = vPos[2];
            pPoint++;
        }
    } else {
        LLMath_InvertNormalized(pObj->mRotation, mInv);
        pPoint = gpLighting->aDirections;
        for (i = 0; i < gpLighting->nDirectionals; i++) {
            uMask |= 1 << i;
            LLMath_mat44fltMultiply33(mInv, *pPoint, vPos);
            LLMath_mat44fltMultiply33(pCamera->mModelToView, vPos, vPos);
            aPos[0][i] = vPos[0];
            aPos[1][i] = vPos[1];
            aPos[2][i] = vPos[2];
            pPoint++;
        }
    }
    for (i = 0; i < gpLighting->nDirectionals; i++) {
        // red, green and blue all come from the red channel: the directional lights come out gray
        colour.r = gpLighting->aScaledDirectionalColors[i][0];
        colour.g = gpLighting->aScaledDirectionalColors[i][0];
        colour.b = gpLighting->aScaledDirectionalColors[i][0];
        GXInitLightPos(&light, -999999.0f * aPos[0][i], 999999.0f * aPos[1][i],
                       -999999.0f * aPos[2][i]);
        GXInitLightColor(&light, colour);
        GXLoadLightObjImm(&light, 1 << i);
    }
    GXSetChanCtrl(0, 1, 0, 0, uMask, 2, 2);
    GXSetChanCtrl(2, 0, 0, 0, 0, 0, 2);
}

// Channel 4 unlit, with a grey ambient colour.
void fn_8006ED70(void) {
    GXColor grey = {0x80, 0x80, 0x80, 0x80};

    GXSetChanAmbColor(4, grey);
    GXSetChanCtrl(4, 0, 0, 1, 0, 2, 2);
}

// The default lights of a group: a dim ambient light and four directional lights aimed by turning
// (0, 0, 1) through LI_vEulerAnglesRYP's rotations.
void fn_8006EDC0(LI_SLightingEnvironment* pGroup) {
    f32 m0[4][4];
    f32 m1[4][4];
    f32 m2[4][4];
    f32 m3[4][4];
    f32 v0[4];
    f32 v1[4];
    f32 v2[4];
    f32 v3[4];
    LI_SLight* pLight;

    pGroup->vKeyLightColor[0] = 1.0f;
    pGroup->vKeyLightColor[1] = 1.0f;
    pGroup->vKeyLightColor[2] = 1.0f;

    pLight = pGroup->apLights[LI_LIGHT_AMBIENT];
    pLight->nType = LI_TYPE_AMBIENT;
    pLight->u.ambient.vColor[0] = 0.075f;
    pLight->u.ambient.vColor[1] = 0.075f;
    pLight->u.ambient.vColor[2] = 0.075f;
    pLight->u.ambient.fIntensity = 0.8f;
    pLight->u.ambient.fScale = 1.0f;

    pLight = pGroup->apLights[LI_LIGHT_KEY];
    pLight->nType = LI_TYPE_DIRECTIONAL;
    pLight->u.directional.vColor[0] = 0.5f;
    pLight->u.directional.vColor[1] = 0.49f;
    pLight->u.directional.vColor[2] = 0.4f;
    v0[0] = 0.0f;
    v0[1] = 0.0f;
    v0[2] = 1.0f;
    // the angles are degrees / 180 * PI: DEG(x) rounds 175, -17 and -5 one bit differently
    LI_vEulerAnglesRYP(m0, 175.0f / 180.0f * PI, -17.0f / 180.0f * PI, 0.0f);
    LLMath_mat44fltMultiply33(m0, v0, pLight->u.directional.vDirection);
    pLight->u.directional.fIntensity = 1.0f;
    pLight->u.directional.fUnread1 = 1.0f;
    pLight->u.directional.fUnread2 = 1.0f;
    pLight->u.directional.fUnread3 = 1.0f;

    pLight = pGroup->apLights[LI_LIGHT_FILL_LEFT];
    pLight->nType = LI_TYPE_DIRECTIONAL;
    pLight->u.directional.vColor[0] = 0.5f;
    pLight->u.directional.vColor[1] = 0.5f;
    pLight->u.directional.vColor[2] = 0.5f;
    v1[0] = 0.0f;
    v1[1] = 0.0f;
    v1[2] = 1.0f;
    LI_vEulerAnglesRYP(m1, 63.0f / 180.0f * PI, -5.0f / 180.0f * PI, 0.0f);
    LLMath_mat44fltMultiply33(m1, v1, pLight->u.directional.vDirection);
    pLight->u.directional.fIntensity = 0.5f;
    pLight->u.directional.fUnread1 = 1.0f;
    pLight->u.directional.fUnread2 = 1.0f;
    pLight->u.directional.fUnread3 = 1.0f;

    pLight = pGroup->apLights[LI_LIGHT_FILL_RIGHT];
    pLight->nType = LI_TYPE_DIRECTIONAL;
    pLight->u.directional.vColor[0] = 0.5f;
    pLight->u.directional.vColor[1] = 0.5f;
    pLight->u.directional.vColor[2] = 0.5f;
    v2[0] = 0.0f;
    v2[1] = 0.0f;
    v2[2] = 1.0f;
    LI_vEulerAnglesRYP(m2, -71.0f / 180.0f * PI, -30.0f / 180.0f * PI, 0.0f);
    LLMath_mat44fltMultiply33(m2, v2, pLight->u.directional.vDirection);
    pLight->u.directional.fIntensity = 0.58f;
    pLight->u.directional.fUnread1 = 1.0f;
    pLight->u.directional.fUnread2 = 1.0f;
    pLight->u.directional.fUnread3 = 1.0f;

    pLight = pGroup->apLights[LI_LIGHT_BOUNCE];
    pLight->nType = LI_TYPE_DIRECTIONAL;
    pLight->u.directional.vColor[0] = 0.5f;
    pLight->u.directional.vColor[1] = 0.5f;
    pLight->u.directional.vColor[2] = 0.5f;
    v3[0] = 0.0f;
    v3[1] = 0.0f;
    v3[2] = 1.0f;
    LI_vEulerAnglesRYP(m3, -5.0f / 180.0f * PI, 90.0f / 180.0f * PI, 0.0f);
    LLMath_mat44fltMultiply33(m3, v3, pLight->u.directional.vDirection);
    pLight->u.directional.fIntensity = 0.4f;
    pLight->u.directional.fUnread1 = 1.0f;
    pLight->u.directional.fUnread2 = 1.0f;
    pLight->u.directional.fUnread3 = 1.0f;
}

// Takes a light from the pool (LI_TYPE_NONE).
static LI_SLight* fn_8006EFB8(void) {
    LI_SLight* pLight = gpLighting->pFree;

    if (pLight == pLight->pNext) {
        gpLighting->pFree = NULL;
    } else {
        if (pLight == gpLighting->pFree) {
            gpLighting->pFree = pLight->pNext;
        }
        pLight->pPrev->pNext = pLight->pNext;
        pLight->pNext->pPrev = pLight->pPrev;
        pLight->pPrev = pLight;
        pLight->pNext = pLight;
    }
    gpLighting->nFree--;
    if (gpLighting->pUsed != NULL) {
        pLight->pNext = gpLighting->pUsed;
        pLight->pPrev = gpLighting->pUsed->pPrev;
        if (gpLighting->pUsed->pPrev != NULL) {
            gpLighting->pUsed->pPrev->pNext = pLight;
        }
        gpLighting->pUsed->pPrev = pLight;
    }
    gpLighting->pUsed = pLight;
    gpLighting->nUsed++;
    pLight->nType = LI_TYPE_NONE;
    return pLight;
}

// Gives a light back to the pool.
static void fn_8006F080(LI_SLight* pLight) {
    if (pLight == pLight->pNext) {
        gpLighting->pUsed = NULL;
    } else {
        if (pLight == gpLighting->pUsed) {
            gpLighting->pUsed = pLight->pNext;
        }
        pLight->pPrev->pNext = pLight->pNext;
        pLight->pNext->pPrev = pLight->pPrev;
        pLight->pPrev = pLight;
        pLight->pNext = pLight;
    }
    gpLighting->nUsed--;
    if (gpLighting->pFree != NULL) {
        pLight->pNext = gpLighting->pFree;
        pLight->pPrev = gpLighting->pFree->pPrev;
        if (gpLighting->pFree->pPrev != NULL) {
            gpLighting->pFree->pPrev->pNext = pLight;
        }
        gpLighting->pFree->pPrev = pLight;
    }
    gpLighting->pFree = pLight;
    gpLighting->nFree++;
}

void LI_InitLightFogEnvironment_Empty(LF_SLightFogEnvironment* pSet) {
}

void LI_FreeLightFogEnvironment_Empty(LF_SLightFogEnvironment* pSet) {
}

void LI_InitModules_Empty(void) {
}

void LI_CloseModules_Empty(void) {
}
