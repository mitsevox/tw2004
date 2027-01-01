// PsMgr.c: the weather's particle effects (include/psmgr.h). Of the kinds weather.c asks for only the
// rain is made: starting it also relights the hole for it. The file also keeps the names of the
// textures the particle emitters use.

#include "psmgr.h"
#include "golfer.h"
#include "lighting.h"
#include "rain.h"

static void PsMgr_ScaleHoleLights(f32 fAmbient, f32 fDirectional);
static void PsMgr_LoadTextureNamesCallback(TStreamData* pObject);

void* gPsMgrEffects[PS_NUM_KINDS];
char gPsMgrTextureNames[PS_MAX_TEXTURES][PS_TEXTURE_NAME_SIZE];

PsMgrState* gpPsMgrState = &gPsMgrState;

PsMgrState gPsMgrState;

// Relights the hole for the rain. Scales the color of its ambient lights by fAmbient and of its
// directional lights by fDirectional, and lights the characters (the golfers, and others such as the
// flag) with the result; the terrain gets the hole's rain fog, if it has one.
static void PsMgr_ScaleHoleLights(f32 fAmbient, f32 fDirectional) {
    int i;

    for (i = 0; i < Ter_GetTGD()->lights.nLights; i++) {
        if (Ter_GetTGD()->lights.aLights[i].nType == LI_TYPE_AMBIENT) {
            LLMath_Scale(fAmbient, Ter_GetTGD()->lights.aLights[i].vColor,
                         Ter_GetTGD()->lights.aLights[i].vColor);
        } else if (Ter_GetTGD()->lights.aLights[i].nType == LI_TYPE_DIRECTIONAL) {
            LLMath_Scale(fDirectional, Ter_GetTGD()->lights.aLights[i].vColor,
                         Ter_GetTGD()->lights.aLights[i].vColor);
        }
    }
    LF_vSetCurrentLightFogEnvironment(LF_ENV_CHARACTERS);
    LF_vSetLightingEnvironment(&Ter_GetTGD()->lights);
    LF_SetFoggingEnvironment(Ter_GetTGD()->pFog);
    if (Ter_GetTGD()->pRainFog != NULL) {
        LF_vSetCurrentLightFogEnvironment(LF_ENV_TERRAIN);
        LF_SetFoggingEnvironment(Ter_GetTGD()->pRainFog);
        LF_UseCurrentFogSettings();
        LF_UpdateFog();
    }
}

void PsMgr_Init(void) {
    int i;

    gpPsMgrState->nFrameToggle = 0;
    for (i = 0; i < PS_NUM_KINDS; i++) {
        gPsMgrEffects[i] = NULL;
    }
}

void PsMgr_Shutdown_Empty(void) {
}

void PsMgr_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('sfxd', PsMgr_LoadTextureNamesCallback);
}

void PsMgr_UnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('sfxd');
}

// Takes the particle textures' names from an 'sfxd' object, a text of "= name" entries that ends at
// the first '}'. A name's place in the text is the texture's number.
static void PsMgr_LoadTextureNamesCallback(TStreamData* pObject) {
    char* pEnd;
    char* pText;
    int i;
    char szName[16];

    pText = (char*)pObject->pData;
    pEnd = strchr(pText, '}');
    pText = strchr(pText + 1, '=');
    i = 0;
    while (pText != NULL && pText < pEnd) {
        pText++;
        sscanf(pText, "%s", szName);
        pText += strlen(szName);
        pText = strchr(pText, '=');
        strcpy(gPsMgrTextureNames[i], szName);
        i++;
    }
    Circular_MemFreeFunc(pObject);
}

// fake match: never called, puts 1.0f before 0.9f in the file's constants
static f32 PsMgr_OrderConstants(f32 x) {
    return x + 1.0f;
}

s32 PsMgr_StartEffect(s32 nKind, f32* pStrength, s32 nUnused) {
    f32 fStrength;

    switch (nKind) {
    case PS_KIND_RAIN_1:
        if (nUnused) {          // fake match: a test with no effect, keeps this case apart from default
            break;
        }
        break;
    case PS_KIND_RAIN:
        gPsMgrEffects[PS_KIND_RAIN] = Circular_MemAllocFunc(sizeof(RainObject), MEMTYPE_LOW, 32,
                                                            "PsMgr.c", 530);
        if (pStrength != NULL) {
            fStrength = *pStrength;
        } else {
            fStrength = 0.9f;
        }
        SD_vShaderObject_Rain_Dynamic_Init(gPsMgrEffects[PS_KIND_RAIN], &fStrength);
        PsMgr_ScaleHoleLights(1.0f + 0.55f * fStrength, 0.45f + 0.55f * fStrength);
        break;
    }
    return 0;
}

void PsMgr_StopEffect(s32 nKind) {
    switch (nKind) {
    case PS_KIND_RAIN_1:
        return;
    case PS_KIND_RAIN:
        if (gPsMgrEffects[nKind] != NULL) {
            SD_vShaderObject_Rain_Dynamic_Close(gPsMgrEffects[nKind]);
            Circular_MemFreeFunc(gPsMgrEffects[nKind]);
            gPsMgrEffects[nKind] = NULL;
        }
        break;
    }
}

void PsMgr_StartFrame(void) {
    gpPsMgrState->nFrameToggle = 1 - gpPsMgrState->nFrameToggle;
}

void PsMgr_Update(int nView) {
    f32 fFrameTime;

    if (gPsMgrEffects[PS_KIND_RAIN] != NULL) {
        fFrameTime = gSession.fFrameTime;
        SD_vShaderObject_Rain_Dynamic_Refresh(gPsMgrEffects[PS_KIND_RAIN], &fFrameTime, 0);
    }
}

void PsMgr_Draw(int nView) {
    if (gPsMgrEffects[PS_KIND_RAIN] != NULL) {
        SD_vShaderObject_Rain_Dynamic_Render(gPsMgrEffects[PS_KIND_RAIN]);
    }
}
