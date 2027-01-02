// fog.h: the distance fog of GoFog.c. A fog has a color and distance for each of four directions a
// quarter turn apart; the two either side of the camera's heading are blended into the fog drawn
// with.

#ifndef FOG_H
#define FOG_H

#include "game_types.h"
#include "platform.h"

#define FG_NUM_DIRECTIONS 4
#define FG_DEFAULT_DISTANCE 125.0f

// Where the renderer's fog starts and where it is full, for a fog distance.
#define FG_FOG_START(fDistance) (0.375f * (fDistance))
#define FG_FOG_END(fDistance)   (4.15f * (10.0f + (fDistance)))

// A fog environment. Each direction is a color (red, green and blue, 0..1), then the fog distance.
typedef struct FG_SFogEnvironment {
    f32  aDirections[FG_NUM_DIRECTIONS][4];  // 0x00  a quarter turn apart: +x, +z, -x, -z when
                                             //       fRotation is 0
    f32  fRotation;             // 0x40  radians added to the camera's heading before blending
    f32  vCurrent[4];           // 0x44  the blend for the camera: color 0..255, then the distance
} FG_SFogEnvironment;
LAYOUT_ASSERT(FG_SFogEnvironment, 0x54);

extern FG_SFogEnvironment* gpFogEnvironment;   // the fog drawn with: gFogEnvironment
extern FG_SFogEnvironment gFogEnvironment;

void FG_BlendFogForCamera(void);
void FG_SetDefaultFog(FG_SFogEnvironment* pFog);
f32* FG_SetFogDirection(FG_SFogEnvironment* pFog, int nDirection, f32* pColor, f32 fDistance);
void FG_SetFogRotation(FG_SFogEnvironment* pFog, f32 fRotation);

#endif
