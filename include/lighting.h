// lighting.h: the light-fog environments of GoLightFogEnv.c and the lights of GoLighting.c they are
// built from. There are four environments, each a fog and a group of lights; one is current, and
// the renderer lights and fogs the scene with it.

#ifndef LIGHTING_H
#define LIGHTING_H

#include "engine.h"
#include "terrain.h"
#include "fog.h"

#define NUM_LIGHT_SETS      4
#define NUM_SET_LIGHTS      5   // four directional lights, then the ambient light

// A light (GoLighting.c's object, 0x3C bytes; a pool of 25 in GoLighting). What follows nType
// depends on it.
typedef struct GoLight {
    struct GoLight* pNext;      // 0x00  } a ring: the pool's free or used lights
    struct GoLight* pPrev;      // 0x04  }
    s32  nType;                 // 0x08  1: ambient, 2: directional; 0 when just taken from the pool
    union {
        struct {
            f32  fScale;        // 0x0C  always set to 1
            f32  fIntensity;    // 0x10  the color is multiplied by both
            f32  vColor[4];     // 0x14  half the course light's colour
        } ambient;
        struct {
            f32  fIntensity;    // 0x0C  the color is multiplied by it
            f32  fUnread1;      // 0x10
            f32  fUnread2;      // 0x14
            f32  fUnread3;      // 0x18
            f32  vColor[4];     // 0x1C  half the course light's colour
            f32  vDirection[4]; // 0x2C  the course light's direction
        } directional;
    } u;
} GoLight;

// A group of lights lit together (GoLighting.c, 0x38 bytes): fn_8006E5A8 takes its lights from
// the pool, fn_8006E7A4 loads them.
typedef struct LightGroup {
    GoLight* apLight[NUM_SET_LIGHTS];   // 0x00  [4] is the ambient light in a light-fog environment
    s32  nLights;               // 0x14
    f32  vBrightness[4];        // 0x18  [0] scales every light's color (fn_8006E460); the rest are not read
    f32  vKeyLightColor[4];     // 0x28  the first directional light's color is multiplied by it
                                //       (LightParams.vKeyLightColor)
} LightGroup;
LAYOUT_ASSERT(LightGroup, 0x38);

// A light-fog environment: a fog and the lights lit with it.
typedef struct LF_SLightFogEnvironment {
    FG_SFogEnvironment fog;     // 0x00  copied to the renderer's fog when the environment is used
    LightGroup group;           // 0x54
} LF_SLightFogEnvironment;
LAYOUT_ASSERT(LF_SLightFogEnvironment, 0x8C);

// Every light-fog environment and the current one.
typedef struct LF_SLightFogEnvMgr {
    LF_SLightFogEnvironment aSet[NUM_LIGHT_SETS];   // 0x000
    LF_SLightFogEnvironment* pCur;  // 0x230
    u8   unk234[4];
} LF_SLightFogEnvMgr;
LAYOUT_ASSERT(LF_SLightFogEnvMgr, 0x238);

// Settings for the current light set (0x30 bytes; FEgolferanim.c and Skin.c pass one, LF_vSetLightModifiers).
typedef struct LightParams {
    f32  vKeyLightColor[3];     // 0x00  -> LightGroup.vKeyLightColor
    u8   unkC[0x10 - 0xC];
    f32  fAmbientIntensity;     // 0x10  -> the ambient light's fIntensity
    f32  fBounceIntensity;      // 0x14  -> directional light 3's fIntensity
    f32  fFillRightIntensity;   // 0x18  -> directional light 2's fIntensity
    f32  fFillLeftIntensity;    // 0x1C  -> directional light 1's fIntensity
    f32  fKeyIntensity;         // 0x20  -> directional light 0's fIntensity
    f32  fUnreadKeySetting;     // 0x24  -> directional light 0's fUnread1 and fUnread2
    u8   unk28[0x30 - 0x28];
} LightParams;
LAYOUT_ASSERT(LightParams, 0x30);

extern LF_SLightFogEnvMgr* gpLightFogEnvMgr;    // gLightFogEnvMgr
extern LF_SLightFogEnvMgr gLightFogEnvMgr;

// GoLighting.c's state (gLighting, 0x150 bytes, reached through gpLighting): the pool of
// lights, and the colors and directions of the group last loaded (fn_8006E7A4), up to four directional lights
// and an ambient color.
#define NUM_POOL_LIGHTS  25
#define NUM_DIRECTIONAL_LIGHTS 4
typedef struct GoLighting {
    GoLight* pFirstLight;       // 0x000  where the free ring is built from
    GoLight* pUsed;             // 0x004  } the rings of taken and free lights
    GoLight* pFree;             // 0x008  }
    GoLight* pPool;             // 0x00C  the pool (NUM_POOL_LIGHTS lights)
    s32  nPool;                 // 0x010
    s32  nUsed;                 // 0x014
    s32  nFree;                 // 0x018
    f32  vUnread1[3];           // 0x01C  0, 0, 0
    u8   unk28[4];
    f32  aDirectionalColors[NUM_DIRECTIONAL_LIGHTS][4]; // 0x02C  0..255
    f32  vAmbient[4];           // 0x06C  0..255 (from the group's ambient light)
    f32  aScaledDirectionalColors[NUM_DIRECTIONAL_LIGHTS][4]; // 0x07C  those times the group's brightness:
                                                              //        what GX is given
    f32  vScaledAmbient[4];     // 0x0BC  vAmbient times the group's brightness
    f32  aUnreadDirectionX[NUM_DIRECTIONAL_LIGHTS]; // 0x0CC  } aDirections again, by axis
    f32  aUnreadDirectionY[NUM_DIRECTIONAL_LIGHTS]; // 0x0DC  }
    f32  aUnreadDirectionZ[NUM_DIRECTIONAL_LIGHTS]; // 0x0EC  }
    f32  vUnread2[4];           // 0x0FC  set by vec4flt_Zero
    f32  aDirections[NUM_DIRECTIONAL_LIGHTS][4]; // 0x10C  toward each light
    s32  nDirectionals;         // 0x14C  how many directional lights are loaded
} GoLighting;
LAYOUT_ASSERT(GoLighting, 0x150);
extern GoLighting* gpLighting;

// GoLighting.c
void fn_8006E5A8(LightGroup* pGroup, s32 nLights);  // take the group's lights from the pool
void fn_8006E62C(LightGroup* pGroup);               // and give them back
void fn_8006EDC0(LightGroup* pGroup);               // the default lights
void fn_8006F144(struct LF_SLightFogEnvironment* pEnv);
void fn_8006F148(struct LF_SLightFogEnvironment* pEnv);
void fn_8006E2A4(void);
void fn_8006E424(void);
void fn_8006E7A4(LightGroup* pGroup);
void fn_8006ED70(void);
void fn_8006F14C(void);
void fn_8006F150(void);

struct TObjectS;

void fn_8006EADC(struct TObjectS* pObj);         // loads the lights for drawing pObj, in its space

// Skin.c
void LF_LoadCurrentLights(void);
void LF_SetCurrentBrightness(f32 f);            // what the current set's light colours are scaled by
void LI_SetObjectLights(struct TObjectS* pObj); // loads the lights in pObj's space (NULL: world space)
void LI_ResetLights(void);                      // lighting off after a lit draw

LF_SLightFogEnvironment* LF_spGetCurrentLightFogEnvironment(void);
void LF_vSetCurrentLightFogEnvironment(s32 nSet);
void LF_ResetCurrentFogSettings(void); // reset the current set's terrain colours to the defaults
void LF_UseCurrentFogSettings(void);
void LF_UpdateFog(void);

void LF_vInitModule(void);
void LF_vCloseModule(void);
void LF_vSetLightingEnvironment(struct TGD_LightingData* pLighting);
void LF_vSetDynamicLightModifiers(void);
void LF_vSetLightModifiers(LightParams* pParams);
void LF_vSetFoggingEnvironment(struct TGD_FoggingData* pFogging);
void LF_vInitLightFogEnvironment(LF_SLightFogEnvironment* pEnv);
void LF_vFreeLightFogEnvironment(LF_SLightFogEnvironment* pEnv);
f32  LF_fComputeAngleBetweenLightAndCamera(s32 nLight, struct CamLens* pLens);
f32  LF_fComputeAngleToLight(GoLight* pLight, struct CamLens* pLens);

// ---- goballfx.c's ball marker: a quad drawn on the ground under the ball ("marker" texture) ----

extern u8    gbBallMarkerRestartBuffer; // set by fn_80093AD4; BFX_vRender passes it on and clears it
extern TexBank*  gpBallMarkerBank; // the "marker" texture's bank (BFX_vInit)
extern TexEntry* gpBallMarkerTex; // and the texture
extern ShaderObject gBallMarkerMesh; // the marker's mesh object (Skin.c's SD_InitShaderObject sets it up)
extern u8    gBallMarkerPlayerColors[6][4]; // each player's marker colour (the last two are 0)
extern f32   gBallMarkerTexCoords[5][8]; // per player: the marker's texture coordinates
extern u8    gBallMarkerVertColors[5][16]; // per player: its vertex colours
extern f32   gBallMarkerVerts[5][12]; // per player: its four corners

void BFX_vInit(void);
void fn_80093AD4(void);
void BFX_vRender(struct Ball* pBall, int nPlayer);
void fn_80093D14(void);

#endif
