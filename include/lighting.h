// lighting.h: the light-fog environments of GoLightFogEnv.c and the lights of GoLighting.c they are
// built from. There are four environments, each a fog and a group of lights; one is current, and
// the renderer lights and fogs the scene with it.

#ifndef LIGHTING_H
#define LIGHTING_H

#include "engine.h"
#include "terrain.h"
#include "fog.h"

// The light-fog environments (LF_SLightFogEnvMgr.aEnvironments). The course's lights and fog fill the
// first three when a hole loads (Ter_CourseLoadCallback).
#define LF_ENV_CHARACTERS   0
#define LF_ENV_OBJECTS      1   // the dynamic objects and the balls
#define LF_ENV_TERRAIN      2
#define LF_ENV_DEFAULT      3   // the default lights and fog: characters drawn with SKIN_DRAW_LIGHT_SET_3
#define LF_NUM_ENVIRONMENTS 4

// A light-fog environment's lights (LightGroup.apLights): four directional lights, then the ambient
// light.
typedef enum LI_ELightIndex {
    LI_LIGHT_KEY = 0,
    LI_LIGHT_FILL_LEFT = 1,
    LI_LIGHT_FILL_RIGHT = 2,
    LI_LIGHT_BOUNCE = 3,
    LI_LIGHT_AMBIENT = 4,
    LI_NUM_LIGHTS = 5
} LI_ELightIndex;

// The kinds of light: GoLight.nType, and TGD_LightDesc.nType in the course data.
typedef enum LI_ELightType {
    LI_TYPE_NONE = 0,           // just taken from the pool
    LI_TYPE_AMBIENT = 1,
    LI_TYPE_DIRECTIONAL = 2
} LI_ELightType;

struct TGD_LightingData;
struct TGD_FoggingData;
struct Ball;

// A light (GoLighting.c's object, 0x3C bytes; a pool of 25 in GoLighting). What follows nType
// depends on it.
typedef struct GoLight {
    struct GoLight* pNext;      // 0x00  } a ring: the pool's free or used lights
    struct GoLight* pPrev;      // 0x04  }
    s32  nType;                 // 0x08  LI_TYPE_*
    union {
        struct {
            f32  fScale;        // 0x0C  always set to 1
            f32  fIntensity;    // 0x10  the color is multiplied by both
            f32  vColor[4];     // 0x14  red, green, blue (0..1)
        } ambient;
        struct {
            f32  fIntensity;    // 0x0C  the color is multiplied by it
            f32  fUnread1;      // 0x10
            f32  fUnread2;      // 0x14
            f32  fUnread3;      // 0x18
            f32  vColor[4];     // 0x1C  red, green, blue (0..1)
            f32  vDirection[4]; // 0x2C  toward the light
        } directional;
    } u;
} GoLight;

// A group of lights lit together (GoLighting.c, 0x38 bytes): LI_vInitGeneralLighting takes its
// lights from the pool, fn_8006E7A4 loads them.
typedef struct LightGroup {
    GoLight* apLights[LI_NUM_LIGHTS];   // 0x00  LI_LIGHT_* in a light-fog environment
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
    LF_SLightFogEnvironment aEnvironments[LF_NUM_ENVIRONMENTS]; // 0x000  LF_ENV_*
    LF_SLightFogEnvironment* pCur;  // 0x230
    u8   unk234[4];
} LF_SLightFogEnvMgr;
LAYOUT_ASSERT(LF_SLightFogEnvMgr, 0x238);

// How a character is lit on one course: an entry of Character.pCourseLights, read from the CHR
// object by Character_CreateFromMem. LF_vSetLightModifiers hands it to the current environment.
typedef struct LightParams {
    f32  vKeyLightColor[3];     // 0x00  -> LightGroup.vKeyLightColor
    f32  fUnread;               // 0x0C  1 when loaded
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

struct TObjectS;

// GoLighting.c
void LI_vInitGeneralLighting(LightGroup* pGroup, s32 nLights); // take the group's lights from the pool
void LI_FreeGroupLights(LightGroup* pGroup);        // and give them back
void fn_8006EDC0(LightGroup* pGroup);               // the default lights
void fn_8006E7A4(LightGroup* pGroup);               // load the group's lights
void fn_8006EADC(struct TObjectS* pObj);            // give GX the loaded lights, in the object's space
void fn_8006ED70(void);                             // lighting off
void LI_InitLightFogEnvironment_Empty(struct LF_SLightFogEnvironment* pEnv);
void LI_FreeLightFogEnvironment_Empty(struct LF_SLightFogEnvironment* pEnv);
void LI_vInitModule(void);
void LI_vCloseModule(void);
void LI_InitModules_Empty(void);
void LI_CloseModules_Empty(void);

// Skin.c
void LF_LoadCurrentLights(void);
void LF_SetCurrentBrightness(f32 fBrightness);  // what the current environment's light colors are scaled by
void LI_SetObjectLights(struct TObjectS* pObj); // loads the lights in pObj's space (NULL: world space)
void LI_ResetLights(void);                      // lighting off after a lit draw

// GoTerrain.c
LF_SLightFogEnvironment* LF_spGetCurrentLightFogEnvironment(void);
void LF_vSetCurrentLightFogEnvironment(s32 iLightFogEnvironment_p); // LF_ENV_*
void LF_ResetCurrentFogSettings(void); // the default fog for the current environment
void LF_UseCurrentFogSettings(void);
void LF_UpdateFog(void);

// GoLightFogEnv.c
void LF_vInitModule(void);
void LF_vCloseModule(void);
void LF_vSetLightingEnvironment(struct TGD_LightingData* xpLightingData_p);
void LF_vSetDynamicLightModifiers(void);
void LF_vSetLightModifiers(LightParams* pParams);
void LF_SetFoggingEnvironment(struct TGD_FoggingData* pFogging);

// ---- goballfx.c's ball marker: a quad drawn on the ground under the ball ("marker" texture) ----

extern u8    gbBallMarkerRestartBuffer; // set by BFX_StartFrame; BFX_vRender passes it on and clears it
extern TexBank*  gpBallMarkerBank; // the "marker" texture's bank (BFX_vInit)
extern TexEntry* gpBallMarkerTex; // and the texture
extern ShaderObject gBallMarkerMesh; // the marker's mesh object (Skin.c's SD_InitShaderObject sets it up)
extern u8    gBallMarkerPlayerColors[6][4]; // each player's marker colour (the last two are 0)
extern f32   gBallMarkerTexCoords[5][8]; // per player: the marker's texture coordinates
extern u8    gBallMarkerVertColors[5][16]; // per player: its vertex colours
extern f32   gBallMarkerVerts[5][12]; // per player: its four corners

void BFX_vInit(void);
void BFX_StartFrame(void);
void BFX_vRender(struct Ball* pBall, int nPlayer);
void BFX_vClose(void);

#endif
