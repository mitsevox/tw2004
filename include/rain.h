// rain.h: GoShaderObject_Rain_Gc.c, the rain shader object: falling streaks around the camera
// and splashes on the ground. PsMgr.c starts, draws and stops it.

#ifndef RAIN_H
#define RAIN_H

#include "engine.h"

// The rain fills zones of this size, stacked 3 x 2 x 3 around the camera: every zone draws the same
// streaks.
#define RAIN_ZONE_WIDTH  35.0f  // along x and z
#define RAIN_ZONE_HEIGHT 25.0f

#define RAIN_NUM_STREAKS  900   // in a zone
#define RAIN_NUM_ZONES    18
#define RAIN_NUM_SPLASHES 25

#define RAIN_NUM_VIEWS    2     // views with zones and splashes of their own
#define RAIN_NUM_FRAMES   2     // zone buffers a view has

// What the rain objects share.
typedef struct SD_SRainBufferManager {
    s32       nView;            // 0x00  which view's zones and splashes are current: steps at each view
    s32       nFrame;           // 0x04  which of a view's two zone buffers: swaps each frame
    f32       fZoneRadius;      // 0x08  a sphere of this radius covers a zone from any point in it
    TX_STextureGroup* pSplashBank;       // 0x0C  } the "splash" texture
    TX_STextureGroupTexture* pSplashTex; // 0x10  }
} SD_SRainBufferManager;
LAYOUT_ASSERT(SD_SRainBufferManager, 0x14);

// A zone's streaks, a display list (Rain_CreateDropList).
typedef struct RainDropList {
    u32   uSize;                // 0x0  in bytes
    void* pList;                // 0x4
} RainDropList;

typedef struct SD_SRainZoneS {
    f32 vPos[3];                // 0x00  its center, from the camera along the world's axes
    u8  aColors[2][4];          // 0x0C  a streak's color at its top and its bottom; the zone is drawn
                                //       when either has any alpha
    f32 fFallen;                // 0x14  how far the streaks have fallen, up to a zone's height
} SD_SRainZoneS;
LAYOUT_ASSERT(SD_SRainZoneS, 0x18);

typedef struct SD_SRainSplashS {
    f32 aCorners[3][3];         // 0x00  a triangle on the ground
    f32 fAlpha;                 // 0x24  grows from 0.05 to 0.7; drawn at half this
} SD_SRainSplashS;
LAYOUT_ASSERT(SD_SRainSplashS, 0x28);

typedef struct SD_SShaderObjectData_Rain_DynamicS {
    RainDropList dropList;      // 0x00
    SD_SRainZoneS* apZones[RAIN_NUM_VIEWS * RAIN_NUM_FRAMES]; // 0x08  [view * RAIN_NUM_FRAMES +
                                //       frame], RAIN_NUM_ZONES each
    SD_SRainSplashS* apSplashes[RAIN_NUM_VIEWS]; // 0x18  [view], RAIN_NUM_SPLASHES each
} SD_SShaderObjectData_Rain_DynamicS;

// The rain shader object as its type's hooks see it.
typedef struct RainObject {
    s32  nType;                 // 0x00
    SD_SShaderObjectData_Rain_DynamicS data;    // 0x04
    ShaderObjectHooks* pHooks;  // 0x24
} RainObject;
LAYOUT_ASSERT(RainObject, 0x28);

// SD_TYPE_RAIN's hooks.
void SD_vShaderObject_Rain_Type_Init(void);
void SD_vShaderObject_Rain_Type_Close(void);
void SD_vShaderObject_Rain_Type_BeginFrame(void);
void SD_vShaderObject_Rain_Type_EndFrame(void);
void SD_vShaderObject_Rain_Type_BeginView(void);
void SD_vShaderObject_Rain_Type_EndView(void);
void SD_vShaderObject_Rain_Dynamic_Init(RainObject* pRain, f32* pStrength);
void SD_vShaderObject_Rain_Dynamic_Close(RainObject* pRain);
void SD_vShaderObject_Rain_Dynamic_Render(RainObject* pRain);
// pTime: the seconds since the last frame.
void SD_vShaderObject_Rain_Dynamic_Refresh(RainObject* pRain, f32* pTime, int nUnused);

#endif
