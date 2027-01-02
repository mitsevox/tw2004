// GoFog.c: the distance fog. A fog has a color and distance for four directions a quarter turn
// apart; the two either side of the camera's heading are blended into the fog drawn with, so the
// haze can change color and depth as the camera turns.

#include "game_types.h"
#include "engine.h"
#include "camera.h"
#include "fog.h"

FG_SFogEnvironment* gpFogEnvironment = &gFogEnvironment;

FG_SFogEnvironment gFogEnvironment;

static asm void LLMath_Interpolate(register f32* A, register f32* B, register f32 s, register f32* dest);

// Blends the fog for the camera's heading: the heading (plus the fog's rotation) picks the two
// directions either side of it, and the fog color and distance are mixed between them. The color
// comes out 0..255 for the renderer.
void FG_BlendFogForCamera(void) {
    FG_SFogEnvironment* pFog = gpFogEnvironment;
    CA_SCamera* pLens = RC_spGetCurrentRenderCtxCamera();
    f32 fX;
    f32 fZ;
    f32 fLengthSquared;
    f32 fScale;
    f32 fCos;
    f32 fSin;
    f32 fAngle;
    f32* pFrom;
    f32* pTo;
    f32 fFraction;

    fZ = pLens->mViewToWorld[2][2];
    fX = pLens->mViewToWorld[2][0];
    fLengthSquared = fX * fX + fZ * fZ;
    fScale = (fLengthSquared == 0.0f) ? 0.0f : 1.0f / sqrtf(fLengthSquared);
    fX *= fScale;
    fZ *= fScale;
    fCos = (fX < -1.0f) ? -1.0f : (fX > 1.0f) ? 1.0f : fX;
    fSin = (fZ < -1.0f) ? -1.0f : (fZ > 1.0f) ? 1.0f : fZ;
    if (fSin > 0.0f) {
        fAngle = acosf(fCos);
    } else {
        fAngle = TWOPI - acosf(fCos);
    }
    fAngle += pFog->fRotation;
    if (fAngle >= TWOPI) {
        fAngle -= TWOPI;
    }
    if (fAngle < 0.0f) {
        fAngle += TWOPI;
    }
    if (fAngle >= 0.0f && fAngle < PI / 2) {
        pFrom = pFog->aDirections[0];
        pTo = pFog->aDirections[1];
        fFraction = fAngle * (2.0f / PI);
    } else if (fAngle >= PI / 2 && fAngle < PI) {
        pFrom = pFog->aDirections[1];
        pTo = pFog->aDirections[2];
        fFraction = (fAngle - PI / 2) * (2.0f / PI);
    } else if (fAngle >= PI && fAngle < 1.5f * PI) {
        pFrom = pFog->aDirections[2];
        pTo = pFog->aDirections[3];
        fFraction = (fAngle - PI) * (2.0f / PI);
    } else {
        pFrom = pFog->aDirections[3];
        pTo = pFog->aDirections[0];
        fFraction = (fAngle - 1.5f * PI) * (2.0f / PI);
    }
    LLMath_Interpolate(pFrom, pTo, fFraction, pFog->vCurrent);
    LLMath_Scale3(255.0f, pFog->vCurrent, pFog->vCurrent);
}

// The default fog: the same gray and distance in every direction, no rotation.
void FG_SetDefaultFog(FG_SFogEnvironment* pFog) {
    f32 vColor[4];

    FG_SetFogRotation(pFog, 0.0f);
    vColor[0] = 0.38f;
    vColor[1] = 0.41f;
    vColor[2] = 0.41f;
    vColor[3] = 0.0f;
    FG_SetFogDirection(pFog, 0, vColor, FG_DEFAULT_DISTANCE);
    FG_SetFogDirection(pFog, 1, vColor, FG_DEFAULT_DISTANCE);
    FG_SetFogDirection(pFog, 2, vColor, FG_DEFAULT_DISTANCE);
    FG_SetFogDirection(pFog, 3, vColor, FG_DEFAULT_DISTANCE);
}

// Blends four floats from A to B by s (0: A, 1: B) into dest.
static asm void LLMath_Interpolate(register f32* A, register f32* B, register f32 s, register f32* dest) {
    nofralloc
    fmr      f4, s
    psq_l    f0, 0(A), 0, 0
    psq_l    f1, 8(A), 0, 0
    psq_l    f2, 0(B), 0, 0
    psq_l    f3, 8(B), 0, 0
    ps_sub   f2, f2, f0
    ps_sub   f3, f3, f1
    ps_madds0 f2, f2, f4, f0
    ps_madds0 f3, f3, f4, f1
    psq_st   f2, 0(dest), 0, 0
    psq_st   f3, 8(dest), 0, 0
    blr
}

// Sets one direction's color and distance and returns them (a color, then the distance).
f32* FG_SetFogDirection(FG_SFogEnvironment* pFog, int nDirection, f32* pColor, f32 fDistance) {
    f32* pDst = pFog->aDirections[nDirection];

    pDst[0] = pColor[0];
    pDst[1] = pColor[1];
    pDst[2] = pColor[2];
    pDst[3] = pColor[3];
    pDst[3] = fDistance;
    return pDst;
}

void FG_SetFogRotation(FG_SFogEnvironment* pFog, f32 fRotation) {
    pFog->fRotation = fRotation;
}
