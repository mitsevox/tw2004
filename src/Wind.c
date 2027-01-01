// Wind.c: the wind that blows on the ball and on everything else that moves with it: one of eight
// directions and a speed in mph, set for each hole from the course's own wind or at random.

#include "ball.h"
#include "game.h"
#include "golfer.h"
#include "engine.h"
#include "game/modes/ladder.h"

#define WIND_NUM_DIRECTIONS 8

f32 gWindDirections[WIND_NUM_DIRECTIONS][4] = {     // unit vectors, 45 degrees apart
    {0.0f, 0.0f, 1.0f, 0.0f},
    {-0.7071067f, 0.0f, 0.7071067f, 0.0f},
    {-1.0f, 0.0f, 0.0f, 0.0f},
    {-0.7071067f, 0.0f, -0.7071067f, 0.0f},
    {0.0f, 0.0f, -1.0f, 0.0f},
    {0.7071067f, 0.0f, -0.7071067f, 0.0f},
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.7071067f, 0.0f, 0.7071067f, 0.0f},
};

s32 gWindDirection;                 // a row of gWindDirections
f32 gWindSpeed;                     // in mph, never 0 once a hole's wind is set

// Called as the program starts.
void Wind_vInitModule(void) {
}

// Called as the program shuts down.
void Wind_vCloseModule(void) {
}

// Returns the wind's speed and, when windVector is not NULL, stores the wind's velocity in it.
f32 Wind_GetPhysicsWindVelocity(f32* windVector) {
    if (windVector != NULL) {
        f32 vec[4];
        LLMath_Scale(gWindSpeed, gWindDirections[gWindDirection], vec);
        LLMath_CopyVec(vec, windVector);
    }
    return gWindSpeed;
}

int Wind_GetPhysicsDirection(void) {
    return gWindDirection;
}

f32 Wind_GetPhysicsSpeed(void) {
    return gWindSpeed;
}

// Sets the wind and turns the flag at the pin to it. A speed of 0 or less is stored as 0.1 mph, so the
// wind's velocity always has a direction.
void Wind_SetPhysicsWind(f32 velocity, int direction) {
    gWindDirection = direction;
    gWindSpeed = velocity;
    if (velocity <= 0.0f) {
        gWindSpeed = 0.1f;
    }
    Ter_UpdateFlagForWind();
}

// Sets the hole's wind as the hole starts. A mode can turn the wind off; otherwise a hole with a wind
// of its own in the course table has that one, and the rest roll a direction and a speed from the wind
// option. Royal Birkdale and St Andrews are windier: calm and light count as moderate there, and
// moderate as strong, except in the ladder's first event.
void Wind_InitForHole(void) {
    int direction = GM_GetCurrentHolePrevailingWindDir();
    f32 speed = GM_GetCurrentHolePrevailingWindSpeed();

    if (gpGame->bNoWind) {
        speed = 0.0f;
        direction = 0;
    } else if (direction == 0 && 0.0f == speed) {
        WIND_e windCategory = gSession.options.nWind;

        switch (Game_GetCourse()) {
        case COURSE_ROYAL_BIRKDALE:
        case COURSE_SAINTANDREWS:
            if (GM_GetModeType() != GM_Laddered_mode || GameMode4_GetCurrentEvent() > 0) {
                if (windCategory < WIND_OPTION_MODERATE) {
                    windCategory = WIND_OPTION_MODERATE;
                } else {
                    windCategory = WIND_OPTION_STRONG;
                }
            }
            break;
        }
        switch (windCategory) {
        case WIND_OPTION_CALM:
            speed = Misc_RandFunc(RANDOM_GAME) % 7;
            break;
        case WIND_OPTION_LIGHT:
            speed = 2.0f + Misc_RandFunc(RANDOM_GAME) % 11;
            break;
        case WIND_OPTION_MODERATE:
            speed = 5.0f + Misc_RandFunc(RANDOM_GAME) % 16;
            break;
        case WIND_OPTION_STRONG:
            speed = 12.0f + Misc_RandFunc(RANDOM_GAME) % 20;
            break;
        }
        direction = Misc_RandFunc(RANDOM_GAME) % WIND_NUM_DIRECTIONS;
    }
    Wind_SetPhysicsWind(speed, direction);
}

// The wind's direction as a unit vector.
void Wind_GetDirection(f32* dir) {
    LLMath_CopyVec(gWindDirections[gWindDirection], dir);
}
