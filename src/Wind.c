// Wind.c: the wind of the ball's flight, a direction (one of eight, gWindDirs) and a speed, set for
// each hole by Wind_InitForHole.

#include "ball.h"
#include "game.h"
#include "golfer.h"
#include "engine.h"
#include "game/modes/ladder.h"

f32 gWindDirs[8][4] = {                          // unit vectors, 45 degrees apart
    {0.0f, 0.0f, 1.0f, 0.0f},
    {-0.7071067f, 0.0f, 0.7071067f, 0.0f},
    {-1.0f, 0.0f, 0.0f, 0.0f},
    {-0.7071067f, 0.0f, -0.7071067f, 0.0f},
    {0.0f, 0.0f, -1.0f, 0.0f},
    {0.7071067f, 0.0f, -0.7071067f, 0.0f},
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.7071067f, 0.0f, 0.7071067f, 0.0f},
};

s32 gWindDir;                             // 0..7, a row of gWindDirs
f32 gWindSpeed;

// Wind module init, called by the main loop's module init: empty.
void Wind_vInitModule(void) {
}

// Wind module close, called by the main loop's module close: empty.
void Wind_vCloseModule(void) {
}

// The wind's speed, and (when pOut is not NULL) its velocity: the direction's unit vector times the
// speed.
f32 Wind_GetPhysicsWindVelocity(f32* pOut) {
    if (pOut != NULL) {
        f32 v[4];
        LLMath_Scale(gWindSpeed, gWindDirs[gWindDir], v);
        LLMath_CopyVec(v, pOut);
    }
    return gWindSpeed;
}

int Wind_GetPhysicsDirection(void) {
    return gWindDir;
}

f32 Wind_GetPhysicsSpeed(void) {
    return gWindSpeed;
}

// Sets the wind: direction nDir (0..7, gWindDirs) and speed fSpeed (0 or less is stored as 0.1),
// then turns the course's flag to it (Ter_UpdateFlagForWind).
void Wind_SetPhysicsWind(int nDir, f32 fSpeed) {
    gWindDir   = nDir;
    gWindSpeed = fSpeed;
    if (fSpeed <= 0.0f) {
        gWindSpeed = 0.1f;
    }
    Ter_UpdateFlagForWind();
}

// The hole's wind: the one authored in the course table; none when the wind is off; or, when the
// hole has none authored (direction 0 and speed 0), one rolled from the wind setting
// (gSession.options.nWind, a WIND_e). On Royal Birkdale and St Andrews (courses 6 and 15) the setting is
// raised to WIND_MODERATE (from a lower one) or WIND_STRONG, except on the ladder's (mode 4) first event
// (GameMode4_GetCurrentEvent 0). Speed by setting: 0..6, 2..12, 5..20 or 12..31; direction one of
// eight at random.
void Wind_InitForHole(void) {
    int n      = GM_GetCurrentHolePrevailingWindDir();
    f32 fSpeed = GM_GetCurrentHolePrevailingWindSpeed();
    if (gpGame->bNoWind) {
        fSpeed = 0.0f;
        n      = 0;
    } else if (n == 0 && 0.0f == fSpeed) {
        n = gSession.options.nWind;
        switch (Game_GetCourse()) {
        case 6:
        case 15:
            if (GM_GetModeType() != GM_Laddered_mode || GameMode4_GetCurrentEvent() > 0) {
                if (n < WIND_MODERATE) {
                    n = WIND_MODERATE;
                } else {
                    n = WIND_STRONG;
                }
            }
            break;
        }
        switch (n) {
        case WIND_CALM:
            fSpeed = Misc_RandFunc(RANDOM_GAME) % 7;
            break;
        case WIND_LIGHT:
            fSpeed = 2.0f + Misc_RandFunc(RANDOM_GAME) % 11;
            break;
        case WIND_MODERATE:
            fSpeed = 5.0f + Misc_RandFunc(RANDOM_GAME) % 16;
            break;
        case WIND_STRONG:
            fSpeed = 12.0f + Misc_RandFunc(RANDOM_GAME) % 20;
            break;
        }
        n = Misc_RandFunc(RANDOM_GAME) % 8;
    }
    Wind_SetPhysicsWind(n, fSpeed);
}

// The wind's direction as a unit vector.
void Wind_GetDirection(f32* pOut) {
    LLMath_CopyVec(gWindDirs[gWindDir], pOut);
}
