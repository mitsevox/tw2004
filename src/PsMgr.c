// PsMgr.c: the manager of the weather particle effects (include/psmgr.h). Only kind 0, the rain, is
// made on the GameCube: PsMgr_StartEffect creates it and rescales the hole's light colours to match
// (ambient x 1 + 0.55 s, directional x 0.45 + 0.55 s: brighter at the default 0.9), PsMgr_Update and
// PsMgr_Draw run and draw it.

#include "psmgr.h"
#include "golfer.h"
#include "lighting.h"
#include "rain.h"

static void fn_800A27FC(f32 fAmbient, f32 fDirectional);
static void fn_800A29B4(TStreamData* pObject);

void* gPsMgrEffects[PS_NUM_KINDS];
char gPsMgrTextureNames[20][9];

PsMgrState* gpPsMgrState = &gPsMgrState;

PsMgrState gPsMgrState;

// Scales the color of the hole's ambient lights by fAmbient and of its directional lights by fDirectional,
// then hands the lights and fog to LF_ENV_CHARACTERS again, and the hole's rain fog, when it has one, to
// LF_ENV_TERRAIN.
static void fn_800A27FC(f32 fAmbient, f32 fDirectional) {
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

// Has the stream loader hand 'sfxd' objects to this file's handler.
void PsMgr_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('sfxd', fn_800A29B4);
}

// Stops the stream loader handing 'sfxd' objects to this file's handler.
void PsMgr_UnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('sfxd');
}

// The 'sfxd' stream handler: each word (sscanf %s) after an '=' before the first '}' of its text
// goes into gPsMgrTextureNames in turn.
static void fn_800A29B4(TStreamData* pObject) {
    char* pEnd;
    char* p;
    int i;
    char szName[16];

    p = (char*)pObject->pData;
    pEnd = strchr(p, '}');
    p = strchr(p + 1, '=');
    i = 0;
    while (p != NULL && p < pEnd) {
        p++;
        sscanf(p, "%s", szName);
        p += strlen(szName);
        p = strchr(p, '=');
        strcpy(gPsMgrTextureNames[i], szName);
        i++;
    }
    Circular_MemFreeFunc(pObject);
}

// fake match: stands in for a function the original linker stripped. The file's pool has 1.0 before
// PsMgr_StartEffect's 0.9; its body is unknown, this one only reproduces the order.
static f32 PsMgr_StrippedFn(f32 x) {
    return x + 1.0f;
}

s32 PsMgr_StartEffect(s32 nKind, f32* pArg, s32 n3) {
    f32 fStrength;
    switch (nKind) {
    case PS_KIND_RAIN_1:
        if (n3) {                       // fake match: prevents MWCC from collapsing this case into default
            break;
        }
        break;
    case PS_KIND_RAIN:
        gPsMgrEffects[PS_KIND_RAIN] = Circular_MemAllocFunc(0x28, MEMTYPE_LOW, 32, "PsMgr.c",
                                                       530);    // the rain object
        if (pArg != NULL) {
            fStrength = *pArg;
        } else {
            fStrength = 0.9f;
        }
        SD_vShaderObject_Rain_Dynamic_Init(gPsMgrEffects[PS_KIND_RAIN], &fStrength);
        fn_800A27FC(1.0f + 0.55f * fStrength, 0.45f + 0.55f * fStrength);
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
