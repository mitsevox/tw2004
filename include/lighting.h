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

// A light-fog environment's lights (LI_SLightingEnvironment.apLights): four directional lights, then
// the ambient light.
typedef enum LI_ELightIndex {
    LI_LIGHT_KEY = 0,
    LI_LIGHT_FILL_LEFT = 1,
    LI_LIGHT_FILL_RIGHT = 2,
    LI_LIGHT_BOUNCE = 3,
    LI_LIGHT_AMBIENT = 4,
    LI_NUM_LIGHTS = 5
} LI_ELightIndex;

// The kinds of light: LI_SLight.nType, and TGD_LightDesc.nType in the course data.
typedef enum LI_ELightType {
    LI_TYPE_NONE = 0,           // just taken from the pool
    LI_TYPE_AMBIENT = 1,
    LI_TYPE_DIRECTIONAL = 2
} LI_ELightType;

struct TGD_LightingData;
struct TGD_FoggingData;

// A light's settings, by its nType.
typedef struct LI_SAmbientLight {
    f32  fScale;                // 0x00  always set to 1
    f32  fIntensity;            // 0x04  the color is multiplied by both
    f32  vColor[4];             // 0x08  red, green, blue (0..1)
} LI_SAmbientLight;

typedef struct LI_SDirectionalLight {
    f32  fIntensity;            // 0x00  the color is multiplied by it
    f32  fUnread1;              // 0x04
    f32  fUnread2;              // 0x08
    f32  fUnread3;              // 0x0C
    f32  vColor[4];             // 0x10  red, green, blue (0..1)
    f32  vDirection[4];         // 0x20  toward the light
} LI_SDirectionalLight;

// A light, from GoLighting.c's pool.
typedef struct LI_SLight {
    struct LI_SLight* pNext;    // 0x00  } a ring: the pool's free or used lights
    struct LI_SLight* pPrev;    // 0x04  }
    s32  nType;                 // 0x08  LI_TYPE_*
    union {
        LI_SAmbientLight ambient;
        LI_SDirectionalLight directional;
    } u;                        // 0x0C
} LI_SLight;
LAYOUT_ASSERT(LI_SLight, 0x3C);

// A group of lights lit together: LI_vInitGeneralLighting takes them from the pool,
// LI_vUseLightingEnvironment loads them.
typedef struct LI_SLightingEnvironment {
    LI_SLight* apLights[LI_NUM_LIGHTS]; // 0x00  LI_LIGHT_* in a light-fog environment
    s32  nLights;               // 0x14
    f32  aColorModifiers[4];    // 0x18  [0] scales every light's color; the rest are not read
    f32  vKeyLightColor[4];     // 0x28  the first directional light's color is multiplied by it
                                //       (LightParams.vKeyLightColor)
} LI_SLightingEnvironment;
LAYOUT_ASSERT(LI_SLightingEnvironment, 0x38);

// A light-fog environment: a fog and the lights lit with it.
typedef struct LF_SLightFogEnvironment {
    FG_SFogEnvironment fog;     // 0x00  copied to the renderer's fog when the environment is used
    LI_SLightingEnvironment group; // 0x54
} LF_SLightFogEnvironment;
LAYOUT_ASSERT(LF_SLightFogEnvironment, 0x8C);

// Every light-fog environment and the current one.
typedef struct LF_SLightFogEnvMgr {
    LF_SLightFogEnvironment aEnvironments[LF_NUM_ENVIRONMENTS]; // 0x000  LF_ENV_*
    LF_SLightFogEnvironment* pCur;  // 0x230
    u8   unk234[4];
} LF_SLightFogEnvMgr;
LAYOUT_ASSERT(LF_SLightFogEnvMgr, 0x238);

// How a character is lit on one course: an entry of TCharacter.pCourseLights, read from the CHR
// object by Character_CreateFromMem. LF_vSetLightModifiers hands it to the current environment.
typedef struct LightParams {
    f32  vKeyLightColor[3];     // 0x00  -> LI_SLightingEnvironment.vKeyLightColor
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

// The entries of TCharacter.pCourseLights past the courses' own (GM_CourseType_t, 0 to 20).
#define LIGHTPARAMS_FRONT_END           21
#define LIGHTPARAMS_SKILLZ_HOLE_2       22  // COURSE_SKILLZ's own (CharacterRender_GetLightEntry)
#define LIGHTPARAMS_SKILLZ_HOLE_3       23
#define LIGHTPARAMS_SKILLZ_HOLES_16_18  24

extern LF_SLightFogEnvMgr* gpLightFogEnvMgr;    // gLightFogEnvMgr
extern LF_SLightFogEnvMgr gLightFogEnvMgr;

// GoLighting.c's state: the pool of lights, and the colors and directions of the environment last
// loaded (LI_vUseLightingEnvironment).
#define LI_NUM_POOL_LIGHTS        25
#define LI_MAX_DIRECTIONAL_LIGHTS 4
typedef struct LI_SLightingMgr {
    LI_SLight* pFirstLight;     // 0x000  where the free ring is built from
    LI_SLight* pUsed;           // 0x004  } the rings of taken and free lights
    LI_SLight* pFree;           // 0x008  }
    LI_SLight* pPool;           // 0x00C  the pool (LI_NUM_POOL_LIGHTS lights)
    s32  nUnreadNumLights;      // 0x010
    s32  nUsed;                 // 0x014  } how many lights are in each ring; nothing tests them
    s32  nFree;                 // 0x018  }
    f32  vUnread1[3];           // 0x01C  0, 0, 0
    u8   unk28[4];
    f32  aDirectionalColors[LI_MAX_DIRECTIONAL_LIGHTS][4]; // 0x02C  0..255
    f32  vAmbient[4];           // 0x06C  0..255
    f32  aScaledDirectionalColors[LI_MAX_DIRECTIONAL_LIGHTS][4]; // 0x07C  those times the brightness, the
                                                                 //        first also by the key light color
    f32  vScaledAmbient[4];     // 0x0BC  vAmbient times the brightness
    f32  aUnreadDirectionX[LI_MAX_DIRECTIONAL_LIGHTS]; // 0x0CC  } aDirections again, by axis
    f32  aUnreadDirectionY[LI_MAX_DIRECTIONAL_LIGHTS]; // 0x0DC  }
    f32  aUnreadDirectionZ[LI_MAX_DIRECTIONAL_LIGHTS]; // 0x0EC  }
    f32  vUnread2[4];           // 0x0FC  0, 0, 0, 0
    f32  aDirections[LI_MAX_DIRECTIONAL_LIGHTS][4]; // 0x10C  toward each light
    s32  nDirectionals;         // 0x14C  how many directional lights are loaded
} LI_SLightingMgr;
LAYOUT_ASSERT(LI_SLightingMgr, 0x150);
extern LI_SLightingMgr* gpLighting;

struct TObjectS;

// GoLighting.c
void LI_vInitGeneralLighting(LI_SLightingEnvironment* spLightingEnvironment_p, s32 iNumLights);
void LI_FreeGroupLights(LI_SLightingEnvironment* spLightingEnvironment_p);
void LI_vInitLightingEnvironment(LI_SLightingEnvironment* pLightingEnvironment);    // the default lights
void LI_vUseLightingEnvironment(LI_SLightingEnvironment* spLightingEnvironment_p);  // NULL: no lights
void LI_SetGXObjectLights(struct TObjectS* pObj);   // light a model drawn in pObj's space (NULL: world)
void LI_ResetGXLights(void);                        // lighting off
void LI_InitLightFogEnvironment_Empty(LF_SLightFogEnvironment* spLightFogEnvironment_p);
void LI_FreeLightFogEnvironment_Empty(LF_SLightFogEnvironment* spLightFogEnvironment_p);
void LI_vInitModule(void);
void LI_vCloseModule(void);
void LI_InitModules_Empty(void);
void LI_CloseModules_Empty(void);

// CharRend.c
void LF_vApplyLightingEnvironment(void);        // loads the current environment's lights
void LF_vSetGeneralColorationColorModifier(f32 fColorModifier_p); // the current environment's brightness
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

#endif
