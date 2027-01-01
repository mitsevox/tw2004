// weather.c: the hole's weather. Each hole it is picked from the weather option and the course's
// odds, and starts the rain, the wet turf and the windy-day effect.

#include "game.h"
#include "ball.h"
#include "shadow.h"
#include "psmgr.h"
#include "shaderdata.h"
#include "core/startup.h"

static WE_sWeatherMgr gWeatherMgr;
WE_sWeatherMgr* gpWeatherMgr = &gWeatherMgr;

// Per course: the odds of each of the weather's first bits (1 << n), clear and rain; the other
// three are never picked.
static CourseWeather gCourseWeather[NUM_COURSE_DATA][5] = {
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.88f, 5, 8}, {0.12f, 3, 5}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.92f, 5, 8}, {0.08f, 3, 7}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.88f, 5, 8}, {0.12f, 3, 5}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.85f, 4, 8}, {0.15f, 3, 6}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.82f, 3, 7}, {0.18f, 3, 7}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.82f, 3, 7}, {0.18f, 3, 7}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
    {{0.9f, 5, 8}, {0.1f, 5, 10}, {0.0f, 0, 0}, {0.0f, 0, 0}, {0.0f, 0, 0}},
};

static void Weather_ApplyFlags(void);
static void Weather_SeedPicked_Empty(u32 uSeed);
static void Weather_SeedSkipped_Empty(void);
static u8 Weather_IsSeedSkipped(void);

// A new round starts: no weather yet.
void Weather_Init(void) {
    gpWeatherMgr->uFlags = 0;
    gpWeatherMgr->uLastHoleFlags = 0;
    gpWeatherMgr->bNewRound = 1;
    gpWeatherMgr->nSpellHole = 0;
    gpWeatherMgr->nSpellLength = 0;
    gpWeatherMgr->nSpellKind = 0;
    gpWeatherMgr->bForceRain = 0;
}

void Weather_Shutdown_Empty(void) {
}

// Picks the hole's weather and starts it. Split screen is always clear. A wind over 6 mph makes
// courses 0, 1 and 2 and Royal Birkdale windy as well, unless the wind option is calm. Rain that a
// game mode forced comes first, then the weather option; course 4's 18th hole takes no weather from
// it. How hard it rains is random, or while the weather changes over several holes builds up to the
// middle of the spell and dies down again.
void Weather_StartForHole(void) {
    u32 uSeed;

    if (gSession.nSplitScreen || (gSession.uFlags & SESSION_DEMO_SETUP)) {
        gpWeatherMgr->uFlags |= WEATHER_CLEAR;
    } else {
        if (Wind_GetPhysicsWindVelocity(NULL) > 6.0f && gSession.options.nWind != WIND_CALM) {
            if (Game_GetCourse() == 0 || Game_GetCourse() == 1 || Game_GetCourse() == 2 ||
                Game_GetCourse() == COURSE_ROYAL_BIRKDALE) {
                gpWeatherMgr->uFlags |= WEATHER_WINDY;
            }
        }
        if (gpWeatherMgr->bForceRain) {
            gpWeatherMgr->uFlags |= WEATHER_RAIN;
        } else if (Game_GetCourse() != 4 || Game_GetCurHoleNum() != 17) {
            switch (gSession.options.nWeather) {
            case WEATHER_OPTION_CLEAR:
            case WEATHER_OPTION_MODE_CLEAR:
                gpWeatherMgr->uFlags |= WEATHER_CLEAR;
                break;
            case WEATHER_OPTION_CHANGING: {
                f32 fSum;
                f32 fRoll;
                int i;

                if (gpWeatherMgr->nSpellHole >= gpWeatherMgr->nSpellLength || gpWeatherMgr->bNewRound) {
                    fSum = 0.0f;
                    fRoll = Misc_RandFuncf(RANDOM_PRESENTATION);
                    gpWeatherMgr->nSpellKind = 0;
                    for (i = 0; fRoll > fSum; i++) {
                        fSum += gCourseWeather[Game_GetCourse()][i].fShare;
                        if (fRoll <= fSum) {
                            gpWeatherMgr->uFlags |= 1 << i;
                            gpWeatherMgr->nSpellKind = i;
                            break;
                        }
                    }
                    gpWeatherMgr->nSpellLength =
                        Misc_RandFuncf(RANDOM_PRESENTATION) *
                            (f32)(gCourseWeather[Game_GetCourse()][i].nMaxHoles -
                                  gCourseWeather[Game_GetCourse()][i].nMinHoles) +
                        (f32)gCourseWeather[Game_GetCourse()][i].nMinHoles;
                    gpWeatherMgr->bNewRound = 0;
                    gpWeatherMgr->nSpellHole = 1;
                    gpWeatherMgr->fStrength = 0.3f;
                } else {
                    gpWeatherMgr->nSpellHole++;
                    gpWeatherMgr->uFlags |= 1 << gpWeatherMgr->nSpellKind;
                    if (gpWeatherMgr->nSpellLength % 2 == 0) {
                        if (gpWeatherMgr->nSpellHole <= gpWeatherMgr->nSpellLength / 2) {
                            gpWeatherMgr->fStrength += 0.3f;
                        } else if (gpWeatherMgr->nSpellHole != gpWeatherMgr->nSpellLength / 2 + 1) {
                            gpWeatherMgr->fStrength -= 0.3f;
                        }
                    } else if (gpWeatherMgr->nSpellHole <= gpWeatherMgr->nSpellLength / 2 + 1) {
                        gpWeatherMgr->fStrength += 0.3f;
                    } else {
                        gpWeatherMgr->fStrength -= 0.3f;
                    }
                }
                break;
            }
            case WEATHER_OPTION_RANDOM: {
                f32 fSum;
                f32 fRoll;
                int i;

                fSum = 0.0f;
                fRoll = Misc_RandFuncf(RANDOM_PRESENTATION);
                for (i = 0; fRoll > fSum; i++) {
                    fSum += gCourseWeather[Game_GetCourse()][i].fShare;
                    if (fRoll <= fSum) {
                        gpWeatherMgr->uFlags |= 1 << i;
                        gpWeatherMgr->nSpellKind = i;
                        break;
                    }
                }
                gpWeatherMgr->fStrength = 0.75f * Misc_RandFuncf(RANDOM_PRESENTATION) + 0.25f;
                break;
            }
            case WEATHER_OPTION_RAIN:
                gpWeatherMgr->uFlags |= WEATHER_RAIN;
                gpWeatherMgr->fStrength = 0.75f * Misc_RandFuncf(RANDOM_PRESENTATION) + 0.25f;
                break;
            case 5:
            case 6:
                break;
            }
            gpWeatherMgr->bNewRound = 0;
        }
    }
    if (Weather_IsSeedSkipped()) {
        Weather_SeedSkipped_Empty();
    } else {
        uSeed = Misc_RandFunc(RANDOM_PRESENTATION);
        Misc_SetSeedFunc(RANDOM_PRESENTATION, uSeed);
        Weather_SeedPicked_Empty(uSeed);
    }
    Weather_ApplyFlags();
}

// Starts what the hole's weather flags ask for: the shadows at full strength when it is clear; the
// rain, and turf that is wetter the harder it rains; the windy-day effect.
static void Weather_ApplyFlags(void) {
    f32 fAmount;

    if (gpWeatherMgr->uFlags & WEATHER_CLEAR) {
        Shadow_SetStrength(1.0f);
    }
    if (gpWeatherMgr->uFlags & WEATHER_RAIN) {
        fAmount = gpWeatherMgr->fStrength < 0.1f
                      ? 0.1f
                      : (gpWeatherMgr->fStrength > 1.0f ? 1.0f : gpWeatherMgr->fStrength);
        PsMgr_StartEffect(PS_KIND_RAIN, &fAmount, 2);
        PsMgr_StartEffect(PS_KIND_RAIN_2, NULL, 2);
        PsMgr_StartEffect(PS_KIND_RAIN_1, NULL, 2);
        if (gpWeatherMgr->fStrength < 0.5f) {
            Physics_SetWetScaleByType(1);
        } else {
            Physics_SetWetScaleByType(0);
        }
    }
    if (gpWeatherMgr->uFlags & WEATHER_WINDY) {
        PsMgr_StartEffect(PS_KIND_WIND, NULL, 2);
    }
}

// Ends the hole's weather, after keeping its flags for the next hole to compare with.
void Weather_StopForHole(void) {
    gpWeatherMgr->bForceRain = 0;
    gpWeatherMgr->uLastHoleFlags = gpWeatherMgr->uFlags;
    if (gpWeatherMgr->uFlags & WEATHER_CLEAR) {
        gpWeatherMgr->uFlags &= ~WEATHER_CLEAR;
    }
    if (gpWeatherMgr->uFlags & WEATHER_RAIN) {
        PsMgr_StopEffect(PS_KIND_RAIN);
        PsMgr_StopEffect(PS_KIND_RAIN_2);
        PsMgr_StopEffect(PS_KIND_RAIN_1);
        Physics_SetWetScaleByType(2);
        gpWeatherMgr->uFlags &= ~WEATHER_RAIN;
    }
    if (gpWeatherMgr->uFlags & WEATHER_UNUSED) {
        gpWeatherMgr->uFlags &= ~WEATHER_UNUSED;
    }
    if (gpWeatherMgr->uFlags & WEATHER_WINDY) {
        PsMgr_StopEffect(PS_KIND_WIND);
        gpWeatherMgr->uFlags &= ~WEATHER_WINDY;
    }
}

static void Weather_SeedPicked_Empty(u32 uSeed) {
}

static void Weather_SeedSkipped_Empty(void) {
}

static u8 Weather_IsSeedSkipped(void) {
    return 0;
}

void SD_PreInit_Empty(void) {
}

void SD_PostShutdown_Empty(void) {
}
