// PsBallFx.c: what a struck ball throws up (sand, grass, water, dust), the trail it leaves in a bunker,
// the special shot's trail, the target games' fireworks, and the grass a golfer drops to test the wind.

#include "psmgr.h"
#include "game.h"
#include "golfer.h"
#include "dynobj.h"
#include "camera.h"
#include "terrain.h"
#include "charstate.h"

// Each ball effect's emitters.
static PsBallFxEmit gPsBallFxEffectEmitters[PSBALLFX_NUM_EFFECTS][PSBALLFX_MAX_EFFECT_EMITTERS] = {
    // PSBALLFX_NONE
    {{BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
    // PSBALLFX_SAND_SPRAY
    {{BALLEMITTER_SAND_SPRAY, 0.0f}, {BALLEMITTER_SAND_SPRAY_2, 0.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
    // PSBALLFX_ROUGH_SPRAY
    {{BALLEMITTER_GRASS_SPRAY, 0.0f}, {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
    // PSBALLFX_WATER_SPLASH
    {{BALLEMITTER_WATER_2, 0.0f}, {BALLEMITTER_WATER_1, 3.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
    // PSBALLFX_SAND_SPLASH
    {{BALLEMITTER_SAND_SPLASH, 3.0f}, {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
    // PSBALLFX_DARK_SAND_SPLASH
    {{BALLEMITTER_DARK_SAND_SPLASH, 3.0f}, {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
    // PSBALLFX_DUST_SPLASH
    {{BALLEMITTER_DUST, 3.0f}, {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
    // PSBALLFX_DARK_SAND_SPRAY
    {{BALLEMITTER_DARK_SAND_SPRAY, 0.0f}, {BALLEMITTER_DARK_SAND_SPRAY_2, 0.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
    // PSBALLFX_BULLSEYE
    {{BALLEMITTER_FIREWORKS_1, 0.0f}, {BALLEMITTER_FIREWORKS_2, 0.0f}, {BALLEMITTER_FIREWORKS_3, 0.0f},
     {BALLEMITTER_FIREWORKS_4, 0.0f}, {BALLEMITTER_FIREWORKS_5, 0.0f}},
    // PSBALLFX_BONUS_X2
    {{BALLEMITTER_BONUS_X2, 0.0f}, {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
    // PSBALLFX_BONUS_X3
    {{BALLEMITTER_BONUS_X3, 0.0f}, {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
    // PSBALLFX_BONUS_X4
    {{BALLEMITTER_BONUS_X4, 0.0f}, {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
    // PSBALLFX_BONUS_X5
    {{BALLEMITTER_BONUS_X5, 0.0f}, {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
    // PSBALLFX_TALL_ROUGH_SPRAY
    {{BALLEMITTER_BIG_GRASS_SPRAY, 0.0f}, {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f},
     {BALLEMITTER_NONE, 0.0f}, {BALLEMITTER_NONE, 0.0f}},
};

// The emitters' settings, a line for each group of fields: name, lifetime, spin and size; bursts, speed and
// radius; angles and reservoir; flags; counts, spread and texture; position and wind; acceleration, the
// color's change and its least; its most and its start; fade-in, drag and growth.
static ParticleParams gPsBallFxEmitterParams[BALLEMITTER_NUM] = {
    // BALLEMITTER_SAND_SPRAY
    {
        'rpss', 1.5f, {0, 0, 0, 0}, 0.5f, 0.02f, 0.05f,
        0.017f, 0.0f, 0.02f, 10.0f, 2.0f, 10.0f, 0.0f, 0.01f,
        0.0f, 0.125f, 0.0f, 0.75f, 0.0f, 0.0f, 0.0f, 19,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL,
        8, 128, {0.0f, 0.0f, 0.0f}, 9, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {327.886f, 4.574f, -121.354f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -8.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -16.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {90.0f, 80.0f, 60.0f, 128.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 1.5f, 1.0f, 0.25f, 0.0f
    },
    // BALLEMITTER_GRASS_SPRAY
    {
        'rpsg', 1.5f, {0, 0, 0, 0}, 10.0f, 0.01f, 0.05f,
        1.0f, 0.0f, 0.2f, 10.0f, 5.0f, 7.0f, 0.0f, 0.05f,
        0.0f, 0.3f, 0.0f, 0.75f, 0.0f, 0.0f, 0.0f, 14,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL,
        30, 128, {0.0f, 0.0f, 0.0f}, 15, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {39.397f, 2.635f, -55.573f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -8.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {75.0f, 75.0f, 75.0f, 128.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 2.0f, 0.15f, 0.0f, 0.0f
    },
    // BALLEMITTER_WATER_1
    {
        '1taw', 0.5f, {0, 0, 0, 0}, 1.571f, 0.02f, 0.0f,
        1.0f, 0.0f, 0.1f, 10.0f, 1.0f, 3.0f, 0.0f, 0.0f,
        0.0f, 0.4f, -1.817f, 0.0f, 0.0f, 0.0f, 0.0f, 18,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD_ROUND
            | PARTICLEPARAMS_SPREAD_FILL,
        3, 128, {0.0f, 0.0f, 0.0f}, 2, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {-102.005f, -5.617f, -32.437f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -10.6f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {128.0f, 128.0f, 128.0f, 128.0f}, {32.0f, 32.0f, 32.0f, 128.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 0.3f, 5.0f, 0.0f, 0.0f
    },
    // BALLEMITTER_WATER_2
    {
        '2taw', 4.0f, {0, 0, 0, 0}, 1.571f, 0.02f, 0.0f,
        0.3f, 0.0f, 0.0f, 10.0f, 0.5f, 0.0f, 0.0f, 0.0f,
        1.571f, 0.0f, -1.817f, 0.0f, 0.0f, 0.0f, 0.0f, 112,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD_ROUND
            | PARTICLEPARAMS_SPREAD_FILL,
        34, 128, {0.0f, 0.0f, 0.0f}, 2, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {-102.005f, -5.617f, -32.437f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {128.0f, 128.0f, 128.0f, 128.0f}, {32.0f, 32.0f, 32.0f, 128.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 0.3f, 5.0f, 0.0f, 0.0f
    },
    // BALLEMITTER_DARK_SAND_SPRAY
    {
        'pssd', 1.5f, {0, 0, 0, 0}, 0.5f, 0.02f, 0.05f,
        0.017f, 0.0f, 0.02f, 10.0f, 2.0f, 10.0f, 0.0f, 0.01f,
        0.0f, 0.125f, 0.0f, 0.75f, 0.0f, 0.0f, 0.0f, 19,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL,
        8, 128, {0.0f, 0.0f, 0.0f}, 9, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {327.886f, 4.574f, -121.354f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -8.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -16.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {30.0f, 30.0f, 30.0f, 128.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 1.5f, 1.0f, 0.25f, 0.0f
    },
    // BALLEMITTER_DARK_SAND_SPRAY_2
    {
        '2psd', 2.25f, {0, 0, 0, 0}, 0.0f, 0.05f, 0.02f,
        0.05f, 0.1f, 0.02f, 10.0f, 2.0f, 12.0f, 0.0f, 0.0f,
        0.0f, 0.175f, 0.0f, 0.75f, 0.0f, 0.0f, 0.0f, 1,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL,
        12, 128, {0.0f, 0.0f, 0.0f}, 8, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {34.186f, 1.731f, -24.351f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -8.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -8.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {30.0f, 30.0f, 30.0f, 64.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 3.0f, 2.5f, 0.7f, 0.0f
    },
    // BALLEMITTER_SAND_SPLASH
    {
        'lpss', 2.25f, {0, 0, 0, 0}, 0.0f, 0.05f, 0.02f,
        0.05f, 0.1f, 0.02f, 10.0f, 1.0f, 4.0f, 0.0f, 0.0f,
        0.0f, 0.175f, 0.0f, 0.75f, 0.0f, 0.0f, 0.0f, 1,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL,
        8, 128, {0.0f, 0.0f, 0.0f}, 8, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {34.186f, 1.731f, -24.351f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -8.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -8.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {120.0f, 110.0f, 90.0f, 64.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 3.0f, 1.5f, 0.4f, 0.0f
    },
    // BALLEMITTER_DUST
    {
        'tsud', 0.5f, {0, 0, 0, 0}, 2.0f, 0.05f, 0.0f,
        0.025f, 0.0f, 0.0f, 10.0f, 0.0f, 0.1f, 0.0f, 0.01f,
        0.0f, 1.57f, -1.291f, 0.4f, 0.0f, 0.0f, 0.0f, 19,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL,
        20, 128, {0.0f, 0.0f, 0.0f}, 1, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {316.924f, 7.71f, -151.519f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {192.0f, 192.0f, 192.0f, 16.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 0.3f, 5.0f, 0.1f, 0.0f
    },
    // BALLEMITTER_DARK_SAND_SPLASH
    {
        'lpsd', 2.25f, {0, 0, 0, 0}, 0.0f, 0.05f, 0.02f,
        0.05f, 0.1f, 0.02f, 10.0f, 1.0f, 4.0f, 0.0f, 0.0f,
        0.0f, 0.175f, 0.0f, 0.75f, 0.0f, 0.0f, 0.0f, 1,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL,
        8, 128, {0.0f, 0.0f, 0.0f}, 8, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {34.186f, 1.731f, -24.351f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -8.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -8.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {30.0f, 30.0f, 30.0f, 64.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 3.0f, 1.5f, 0.4f, 0.0f
    },
    // BALLEMITTER_EXPLOSION_1
    {
        '1pxe', 0.8f, {0, 0, 0, 0}, 0.0f, 0.03f, 0.0f,
        0.15f, 0.0f, 0.01f, 10.0f, 1.0f, 0.0f, 0.0f, 0.0f,
        1.4f, 0.0f, 0.0f, 0.0f, 0.0f, 20.0f, 20.0f, 128,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD_ROUND
            | PARTICLEPARAMS_SPREAD_FILL | PARTICLEPARAMS_UNREAD_8000 | PARTICLEPARAMS_MOVES
            | PARTICLEPARAMS_NOT_IN_SPLIT_SCREEN,
        100, 128, {0.0f, 0.0f, 0.0f}, 19, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {34.158f, 1.73f, -24.334f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, -32.0f}, {0.0f, -64.0f, 0.0f, -256.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {128.0f, 128.0f, 128.0f, 128.0f}, {128.0f, 64.0f, 64.0f, 128.0f},
        0.0f, 128.0f, 0.0f, 2.0f, 1.0f, 0.2f, 0.03f, 0.0f
    },
    // BALLEMITTER_BALL_TRAIL
    {
        '2ltb', 0.5f, {0, 0, 0, 0}, 4.0f, 0.1f, 0.0f,
        0.017f, 0.0f, 0.5f, 10.0f, 0.0f, 0.2f, 0.0f, 0.0f,
        0.0f, 3.14f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 29,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL
            | PARTICLEPARAMS_MOVES,
        1, 128, {0.0f, 0.0f, 0.0f}, 1, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {316.924f, 7.71f, -151.519f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -255.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {92.0f, 92.0f, 92.0f, 128.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 0.3f, 5.0f, 0.5f, 0.0f
    },
    // BALLEMITTER_EXPLOSION_2
    {
        '2pxe', 0.5f, {0, 0, 0, 0}, 0.2f, 0.0f, 0.2f,
        1.0f, 0.0f, 0.05f, 10.0f, 2.0f, 3.0f, 0.0f, 0.0f,
        0.0f, 1.57f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 15,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD_ROUND
            | PARTICLEPARAMS_SPREAD_FILL | PARTICLEPARAMS_UNREAD_8000 | PARTICLEPARAMS_START_FULL,
        5, 128, {0.0f, 0.0f, 0.0f}, 9, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {316.924f, 7.71f, -151.519f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, -32.0f}, {-200.0f, -1200.0f, -1600.0f, -500.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {255.0f, 255.0f, 200.0f, 128.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 6.0f, 0.2f, 0.0f, 0.0f
    },
    // BALLEMITTER_EXPLOSION_3
    {
        '3pxe', 0.3f, {0, 0, 0, 0}, 0.2f, 0.0f, 0.0f,
        1.0f, 0.0f, 0.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 6,
        PARTICLEPARAMS_RANDOM_ANGLE | PARTICLEPARAMS_RANDOM_SPIN | PARTICLEPARAMS_RANDOM_SIZE
            | PARTICLEPARAMS_RANDOM_SPEED | PARTICLEPARAMS_EVEN_RADIUS | PARTICLEPARAMS_BLEND_ADD
            | PARTICLEPARAMS_UNREAD_8000,
        6, 128, {0.0f, 0.0f, 0.0f}, 5, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {316.924f, 7.71f, -151.519f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, -32.0f}, {-64.0f, -128.0f, -255.0f, -255.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {128.0f, 110.0f, 100.0f, 32.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 0.3f, 0.5f, 4.0f, 0.0f
    },
    // BALLEMITTER_BIG_GRASS_SPRAY
    {
        'psgb', 1.5f, {0, 0, 0, 0}, 6.0f, 0.01f, 0.1f,
        1.0f, 0.0f, 0.2f, 10.0f, 5.0f, 7.0f, 0.0f, 0.05f,
        0.0f, 0.3f, 0.0f, 0.75f, 0.0f, 0.0f, 0.0f, 14,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL,
        20, 128, {0.0f, 0.0f, 0.0f}, 15, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {39.397f, 2.635f, -55.573f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -8.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {75.0f, 75.0f, 75.0f, 128.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 2.0f, 0.15f, 0.0f, 0.0f
    },
    // BALLEMITTER_SAND_SPRAY_2
    {
        '2pss', 2.25f, {0, 0, 0, 0}, 0.0f, 0.05f, 0.02f,
        0.05f, 0.1f, 0.02f, 10.0f, 2.0f, 12.0f, 0.0f, 0.0f,
        0.0f, 0.175f, 0.0f, 0.75f, 0.0f, 0.0f, 0.0f, 1,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL,
        12, 128, {0.0f, 0.0f, 0.0f}, 8, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {34.186f, 1.731f, -24.351f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -8.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -8.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {120.0f, 110.0f, 90.0f, 64.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 3.0f, 2.5f, 0.7f, 0.0f
    },
    // BALLEMITTER_GRASS_SPRINKLE
    {
        'lerg', 4.0f, {0, 0, 0, 0}, 3.0f, 0.01f, 0.05f,
        1.0f, 0.0f, 1.0f, 10.0f, 0.1f, 1.0f, 0.0f, 0.05f,
        0.0f, 0.3f, 0.0f, 0.75f, 0.0f, 0.0f, 0.0f, 20,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL
            | PARTICLEPARAMS_MOVES,
        1, 128, {0.0f, 0.0f, 0.0f}, 15, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {39.397f, 2.635f, -55.573f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -7.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f}, {75.0f, 75.0f, 75.0f, 128.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 2.0f, 0.1f, 0.0f, 0.0f
    },
    // BALLEMITTER_BONUS_X2
    {
        '2nob', 1.5f, {0, 0, 0, 0}, 0.0f, 0.5f, 0.0f,
        2.0f, 0.0f, 0.02f, 10.0f, 2.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.3f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2,
        PARTICLEPARAMS_RANDOM_SPIN | PARTICLEPARAMS_RANDOM_SIZE | PARTICLEPARAMS_RANDOM_SPEED
            | PARTICLEPARAMS_EVEN_RADIUS | PARTICLEPARAMS_RANDOM_RADIUS | PARTICLEPARAMS_RANDOM_DISPERSION
            | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL
            | PARTICLEPARAMS_UNREAD_8000 | PARTICLEPARAMS_MOVES | PARTICLEPARAMS_NOT_IN_SPLIT_SCREEN,
        1, 16, {0.0f, 0.0f, 0.0f}, 16, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {2.0f, -3.0f, -169.0f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 4.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -110.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {128.0f, 128.0f, 128.0f, 128.0f}, {128.0f, 128.0f, 128.0f, 128.0f},
        0.5f, 128.0f, 0.0f, 2.0f, 2.0f, 3.0f, 1.0f, 0.0f
    },
    // BALLEMITTER_BONUS_X3
    {
        '3nob', 1.5f, {0, 0, 0, 0}, 0.0f, 0.5f, 0.0f,
        2.0f, 0.0f, 0.02f, 10.0f, 2.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.3f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2,
        PARTICLEPARAMS_RANDOM_SPIN | PARTICLEPARAMS_RANDOM_SIZE | PARTICLEPARAMS_RANDOM_SPEED
            | PARTICLEPARAMS_EVEN_RADIUS | PARTICLEPARAMS_RANDOM_RADIUS | PARTICLEPARAMS_RANDOM_DISPERSION
            | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL
            | PARTICLEPARAMS_UNREAD_8000 | PARTICLEPARAMS_MOVES | PARTICLEPARAMS_NOT_IN_SPLIT_SCREEN,
        1, 16, {0.0f, 0.0f, 0.0f}, 17, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {1.0f, -3.0f, -163.0f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 4.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -110.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {128.0f, 128.0f, 128.0f, 128.0f}, {128.0f, 128.0f, 128.0f, 128.0f},
        0.5f, 128.0f, 0.0f, 2.0f, 2.0f, 3.0f, 1.0f, 0.0f
    },
    // BALLEMITTER_BONUS_X4
    {
        '4nob', 1.5f, {0, 0, 0, 0}, 0.0f, 0.5f, 0.0f,
        2.0f, 0.0f, 0.02f, 10.0f, 2.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.3f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2,
        PARTICLEPARAMS_RANDOM_SPIN | PARTICLEPARAMS_RANDOM_SIZE | PARTICLEPARAMS_RANDOM_SPEED
            | PARTICLEPARAMS_EVEN_RADIUS | PARTICLEPARAMS_RANDOM_RADIUS | PARTICLEPARAMS_RANDOM_DISPERSION
            | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL
            | PARTICLEPARAMS_UNREAD_8000 | PARTICLEPARAMS_MOVES | PARTICLEPARAMS_NOT_IN_SPLIT_SCREEN,
        1, 16, {0.0f, 0.0f, 0.0f}, 18, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {1.0f, -3.0f, -157.0f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 4.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -110.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {128.0f, 128.0f, 128.0f, 128.0f}, {128.0f, 128.0f, 128.0f, 128.0f},
        0.5f, 128.0f, 0.0f, 2.0f, 2.0f, 3.0f, 1.0f, 0.0f
    },
    // BALLEMITTER_BONUS_X5
    {
        '5nob', 1.5f, {0, 0, 0, 0}, 0.0f, 0.5f, 0.0f,
        2.0f, 0.0f, 0.02f, 10.0f, 2.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.3f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2,
        PARTICLEPARAMS_RANDOM_SPIN | PARTICLEPARAMS_RANDOM_SIZE | PARTICLEPARAMS_RANDOM_SPEED
            | PARTICLEPARAMS_EVEN_RADIUS | PARTICLEPARAMS_RANDOM_RADIUS | PARTICLEPARAMS_RANDOM_DISPERSION
            | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD_ROUND | PARTICLEPARAMS_SPREAD_FILL
            | PARTICLEPARAMS_UNREAD_8000 | PARTICLEPARAMS_MOVES | PARTICLEPARAMS_NOT_IN_SPLIT_SCREEN,
        1, 16, {0.0f, 0.0f, 0.0f}, 18, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {1.0f, -3.0f, -157.0f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 4.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -110.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {128.0f, 128.0f, 128.0f, 128.0f}, {128.0f, 128.0f, 128.0f, 128.0f},
        0.5f, 128.0f, 0.0f, 2.0f, 2.0f, 3.0f, 1.0f, 0.0f
    },
    // BALLEMITTER_FIREWORKS_1
    {
        '1wrf', 2.0f, {0, 0, 0, 0}, 1.0f, 0.01f, 0.03f,
        0.05f, 0.0f, 0.01f, 10.0f, 10.0f, 5.0f, 0.0f, 0.0f,
        0.1f, 0.2f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 60,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD_ROUND
            | PARTICLEPARAMS_SPREAD_FILL | PARTICLEPARAMS_UNREAD_8000 | PARTICLEPARAMS_MOVES
            | PARTICLEPARAMS_NOT_IN_SPLIT_SCREEN,
        3, 247, {0.0f, 0.0f, 0.0f}, 9, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {-2.0f, -2.0f, -177.0f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -8.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -64.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {128.0f, 128.0f, 128.0f, 128.0f}, {120.0f, 120.0f, 120.0f, 127.0f},
        0.5f, 128.0f, 0.0f, 2.0f, 2.0f, 4.0f, 0.5f, 0.0f
    },
    // BALLEMITTER_FIREWORKS_2
    {
        '2wrf', 3.0f, {0, 0, 0, 0}, 1.0f, 0.01f, 0.03f,
        1.0f, 0.0f, 0.01f, 10.0f, 15.0f, 0.0f, 0.0f, 0.0f,
        0.1f, 0.2f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 10,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD_ROUND
            | PARTICLEPARAMS_SPREAD_FILL | PARTICLEPARAMS_UNREAD_8000 | PARTICLEPARAMS_MOVES
            | PARTICLEPARAMS_NOT_IN_SPLIT_SCREEN,
        5, 41, {0.0f, 0.0f, 0.0f}, 9, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {-2.0f, -2.0f, -177.0f, 1.0f}, 0, 0.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -8.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -64.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {128.0f, 128.0f, 128.0f, 128.0f}, {255.0f, 0.0f, 0.0f, 255.0f},
        0.5f, 128.0f, 0.0f, 2.0f, 2.0f, 4.0f, 0.5f, 0.0f
    },
    // BALLEMITTER_FIREWORKS_3
    {
        '3wrf', 3.0f, {0, 0, 0, 0}, 1.0f, 0.01f, 0.03f,
        1.0f, 0.0f, 0.01f, 10.0f, 15.0f, 0.0f, 0.0f, 0.0f,
        0.1f, 0.2f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 10,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD_ROUND
            | PARTICLEPARAMS_SPREAD_FILL | PARTICLEPARAMS_UNREAD_8000 | PARTICLEPARAMS_MOVES
            | PARTICLEPARAMS_NOT_IN_SPLIT_SCREEN,
        5, 41, {0.0f, 0.0f, 0.0f}, 9, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {-2.0f, -2.0f, -177.0f, 1.0f}, 0, 1.0f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -8.0f, 0.0f, -32.0f}, {0.0f, 0.0f, 0.0f, -64.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {128.0f, 128.0f, 128.0f, 128.0f}, {50.0f, 50.0f, 255.0f, 255.0f},
        0.5f, 128.0f, 0.0f, 2.0f, 2.0f, 4.0f, 0.5f, 0.0f
    },
    // BALLEMITTER_FIREWORKS_4
    {
        '4wrf', 1.0f, {0, 0, 0, 0}, 1.0f, 0.02f, 0.07f,
        0.3f, 0.0f, 0.01f, 10.0f, 10.0f, 5.0f, 0.0f, 0.0f,
        0.1f, 0.3f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 20,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD_ROUND
            | PARTICLEPARAMS_SPREAD_FILL | PARTICLEPARAMS_UNREAD_8000 | PARTICLEPARAMS_MOVES
            | PARTICLEPARAMS_NOT_IN_SPLIT_SCREEN,
        6, 49, {0.0f, 0.0f, 0.0f}, 19, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {-2.0f, -2.0f, -177.0f, 1.0f}, 0, 0.5f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, -8.0f, 0.0f, -32.0f}, {-10.0f, -64.0f, -96.0f, -32.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {128.0f, 128.0f, 128.0f, 128.0f}, {128.0f, 128.0f, 128.0f, 127.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 1.0f, 1.0f, 0.07f, 0.0f
    },
    // BALLEMITTER_FIREWORKS_5
    {
        '5wrf', 2.0f, {0, 0, 0, 0}, 0.0f, 0.01f, 0.2f,
        0.017f, 0.0f, 0.01f, 10.0f, 0.0f, 0.0f, 2.0f, 0.0f,
        360.0f, 0.0f, 0.0f, 1.57f, 0.0f, 0.0f, 0.0f, 60,
        PARTICLEPARAMS_RANDOM_ALL | PARTICLEPARAMS_BLEND_ADD | PARTICLEPARAMS_SPREAD
            | PARTICLEPARAMS_SPREAD_FILL | PARTICLEPARAMS_UNREAD_8000 | PARTICLEPARAMS_MOVES
            | PARTICLEPARAMS_NOT_IN_SPLIT_SCREEN,
        1, 243, {1.2f, 1.0f, 1.2f}, 19, 0, {0.0f, 1.0f, 0.0f, 1.0f},
        {-2.0f, 2.0f, -177.0f, 1.0f}, 0, 0.5f, {0, 0, 0, 0, 0, 0, 0, 0}, {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, -32.0f}, {-10.0f, -64.0f, -96.0f, -500.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
        {128.0f, 128.0f, 128.0f, 128.0f}, {128.0f, 128.0f, 128.0f, 127.0f},
        0.01f, 128.0f, 0.0f, 2.0f, 1.0f, 5.0f, 3.0f, 0.0f
    },
};

// The color of each course's sand in the emitters: the spray's, then the splash's (and the second spray's).
static f32 gPsBallFxSandColors[NUM_COURSE_DATA][2][4] = {
    {{90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f}},
    {{90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f}},
    {{90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f}},
    {{30.0f, 25.0f, 20.0f, 128.0f}, {30.0f, 25.0f, 20.0f, 64.0f}},
    {{85.0f, 80.0f, 80.0f, 128.0f}, {75.0f, 70.0f, 70.0f, 64.0f}},
    {{106.0f, 90.0f, 63.0f, 128.0f}, {130.0f, 120.0f, 100.0f, 64.0f}},
    {{90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f}},
    {{180.0f, 100.0f, 80.0f, 128.0f}, {100.0f, 85.0f, 70.0f, 64.0f}},
    {{174.0f, 161.0f, 141.0f, 128.0f}, {183.0f, 189.0f, 164.0f, 64.0f}},
    {{90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f}},
    {{90.0f, 90.0f, 90.0f, 128.0f}, {70.0f, 70.0f, 70.0f, 64.0f}},
    {{90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f}},
    {{90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f}},
    {{90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f}},
    {{90.0f, 90.0f, 90.0f, 128.0f}, {70.0f, 70.0f, 70.0f, 64.0f}},
    {{90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f}},
    {{148.0f, 131.0f, 101.0f, 128.0f}, {150.0f, 140.0f, 110.0f, 64.0f}},
    {{63.0f, 65.0f, 50.0f, 128.0f}, {73.0f, 74.0f, 63.0f, 64.0f}},
    {{130.0f, 50.0f, 40.0f, 128.0f}, {150.0f, 65.0f, 55.0f, 64.0f}},
    {{90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f}},
    {{143.0f, 126.0f, 97.0f, 128.0f}, {168.0f, 154.0f, 128.0f, 64.0f}},
};

// The same for the holes of Wallaby Creek that have sand of another color.
static f32 gPsBallFxWallabyCreekSandColors[2][4] = {
    {131.0f, 125.0f, 111.0f, 128.0f}, {176.0f, 173.0f, 160.0f, 64.0f}
};

static PsBallFxState gPsBallFxState;
static PsBallFxState* gpPsBallFxState = &gPsBallFxState;

// Makes the sand trail's shader object and its arrays, gives each of its quads the whole texture, and finds
// the texture, "sandtrl".
void PsBallFx_InitModule(void) {
    DynRenderSize size;
    int i;
    int nTrail;
    u64 uHash;

    size.nMaxVerts = 2 * PSBALLFX_MAX_TRAIL_VERTS;  // the buffer gets 1.6 indices for each
    size.nMaxDraws = 2;
    for (nTrail = 0; nTrail < PSBALLFX_NUM_TRAILS; nTrail++) {
        SD_InitShaderObject(&gpPsBallFxState->aTrails[nTrail], SD_TYPE_PRELIT_TEXTURED, &size);
        gpPsBallFxState->apTexCoords[nTrail] = Circular_MemAllocFunc(
            PSBALLFX_MAX_TRAIL_VERTS * (2 * sizeof(f32)), MEMTYPE_LOW, 16, "PsBallFx.c", 1435);
        gpPsBallFxState->apColors[nTrail] = Circular_MemAllocFunc(
            PSBALLFX_MAX_TRAIL_VERTS * (4 * sizeof(u8)), MEMTYPE_LOW, 16, "PsBallFx.c", 1440);
        gpPsBallFxState->apPositions[nTrail] = Circular_MemAllocFunc(
            PSBALLFX_MAX_TRAIL_VERTS * (3 * sizeof(f32)), MEMTYPE_LOW, 16, "PsBallFx.c", 1445);
        gpPsBallFxState->apIndices[nTrail] = Circular_MemAllocFunc(
            PSBALLFX_MAX_TRAIL_INDICES * sizeof(u16), MEMTYPE_LOW, 16, "PsBallFx.c", 1450);
        for (i = 0; i < PSBALLFX_MAX_TRAIL_VERTS / 4; i++) {
            gpPsBallFxState->apTexCoords[nTrail][i * 8 + 0] = 0.0f;
            gpPsBallFxState->apTexCoords[nTrail][i * 8 + 1] = 0.0f;
            gpPsBallFxState->apTexCoords[nTrail][i * 8 + 2] = 1.0f;
            gpPsBallFxState->apTexCoords[nTrail][i * 8 + 3] = 0.0f;
            gpPsBallFxState->apTexCoords[nTrail][i * 8 + 4] = 0.0f;
            gpPsBallFxState->apTexCoords[nTrail][i * 8 + 5] = 1.0f;
            gpPsBallFxState->apTexCoords[nTrail][i * 8 + 6] = 1.0f;
            gpPsBallFxState->apTexCoords[nTrail][i * 8 + 7] = 1.0f;
        }
    }
    gpPsBallFxState->pBallTrailEmitter[0] = NULL;
    gpPsBallFxState->pBallTrailEmitter[1] = NULL;
    gpPsBallFxState->pGrassSprinkleEmitter[0] = NULL;
    gpPsBallFxState->pGrassSprinkleEmitter[1] = NULL;
    uHash = FEtm_PackName("sandtrl");
    TG_iFindTextureGroupAndTexture(uHash, &gpPsBallFxState->pBank, &gpPsBallFxState->pTex);
}

// Frees what PsBallFx_InitModule made.
void PsBallFx_CloseModule(void) {
    SD_FreeShaderObject(&gpPsBallFxState->aTrails[0]);
    Circular_MemFreeFunc(gpPsBallFxState->apPositions[0]);
    Circular_MemFreeFunc(gpPsBallFxState->apTexCoords[0]);
    Circular_MemFreeFunc(gpPsBallFxState->apColors[0]);
    Circular_MemFreeFunc(gpPsBallFxState->apIndices[0]);
}

// Gets ready for a hole: no sand trail yet, and sand emitters in the color of the course's sand. Wallaby
// Creek's first three holes and its last have a color of their own.
void PsBallFx_InitForHole(void) {
    int i;

    gpPsBallFxState->aOldestVerts[0] = 0;
    gpPsBallFxState->aFirstIndices[0] = 0;
    gpPsBallFxState->aNextVerts[0] = 0;
    gpPsBallFxState->aNextIndices[0] = 0;
    gpPsBallFxState->aVertCounts[0] = 0;
    for (i = 0; i < 4; i++) {
        gpPsBallFxState->aLastPositions[0][i] = 0.0f;
    }
    for (i = 0; i < 4; i++) {
        gpPsBallFxState->aLastDirections[0][i] = 0.0f;
    }
    if (Game_GetCourse() == COURSE_WALLABY_CREEK
        && (Game_GetCurHoleNum() == 0 || Game_GetCurHoleNum() == 1 || Game_GetCurHoleNum() == 2
            || Game_GetCurHoleNum() == 17)) {
        LLMath_CopyVec(gPsBallFxWallabyCreekSandColors[0],
                       gPsBallFxEmitterParams[BALLEMITTER_SAND_SPRAY].vStartColor);
        LLMath_CopyVec(gPsBallFxWallabyCreekSandColors[1],
                       gPsBallFxEmitterParams[BALLEMITTER_SAND_SPRAY_2].vStartColor);
        LLMath_CopyVec(gPsBallFxWallabyCreekSandColors[1],
                       gPsBallFxEmitterParams[BALLEMITTER_SAND_SPLASH].vStartColor);
    } else {
        LLMath_CopyVec(gPsBallFxSandColors[Game_GetCourse()][0],
                       gPsBallFxEmitterParams[BALLEMITTER_SAND_SPRAY].vStartColor);
        LLMath_CopyVec(gPsBallFxSandColors[Game_GetCourse()][1],
                       gPsBallFxEmitterParams[BALLEMITTER_SAND_SPRAY_2].vStartColor);
        LLMath_CopyVec(gPsBallFxSandColors[Game_GetCourse()][1],
                       gPsBallFxEmitterParams[BALLEMITTER_SAND_SPLASH].vStartColor);
    }
}

// The end of a special swing with a driver or a wood: an explosion at the ball, and a trail that follows it
// (PsBallFx_Draw). Nothing when bOn is 0.
void PsBallFx_StartSpecialShotTrail(int nPlayer, int bOn) {
    f32 vPos[4];
    ParticleParams* pParams;
    PsEmitter* pEmitter;
    int nView;

    if (!bOn || gPlayers[nPlayer].club > CLUB_7WOOD_e) {
        return;
    }
    LLMath_CopyVec(gPlayers[nPlayer].ball.location, vPos);
    vec4flt_Copy3(vPos, gPsBallFxEmitterParams[BALLEMITTER_EXPLOSION_1].vPos);
    pEmitter = FstPart_CreateEmitter(&gPsBallFxEmitterParams[BALLEMITTER_EXPLOSION_1]);
    if (pEmitter != NULL) {
        FstPart_AddEmitter(pEmitter);
    }
    pParams = &gPsBallFxEmitterParams[BALLEMITTER_BALL_TRAIL];
    vec4flt_Copy3(vPos, pParams->vPos);
    nView = gPlayers[nPlayer].viewControllerID[0];
    gpPsBallFxState->pBallTrailEmitter[nView] = FstPart_CreateEmitter(pParams);
    if (gpPsBallFxState->pBallTrailEmitter[nView] != NULL) {
        FstPart_AddEmitter(gpPsBallFxState->pBallTrailEmitter[nView]);
    }
}

// Plays a ball effect at the ball: starts each of its emitters that fStrength is enough for. They face the
// way the ball is moving (bFaceVelocity), or the way the player is aiming.
void PsBallFx_PlayEffect(int nEffect, PhysicsBall_t* pBall, int nPlayer, u8 bFaceVelocity, f32 fStrength) {
    ParticleParams* pParams;
    int i;
    PsEmitter* pEmitter;

    for (i = 0; i < PSBALLFX_MAX_EFFECT_EMITTERS; i++) {
        if (gPsBallFxEffectEmitters[nEffect][i].nEmitter != BALLEMITTER_NONE
            && fStrength >= gPsBallFxEffectEmitters[nEffect][i].fMinStrength) {
            pParams = &gPsBallFxEmitterParams[gPsBallFxEffectEmitters[nEffect][i].nEmitter];
            vec4flt_Copy3(pBall->location, pParams->vPos);
            if (bFaceVelocity) {
                pParams->fYaw = -atan2f(-gPlayers[nPlayer].ball.linearVelocity[0],
                                        gPlayers[nPlayer].ball.linearVelocity[2]);
            } else {
                pParams->fYaw = -gPlayers[nPlayer].direction;
            }
            pEmitter = FstPart_CreateEmitter(pParams);
            if (pEmitter != NULL) {
                FstPart_AddEmitter(pEmitter);
            }
        }
    }
}

// The player hits the ball, with any club but the putter: the spray of sand or grass of the surface it lay
// on. A full swing or a punch with an iron or a wedge, off the tee, the fairway or the rough, also cuts a
// divot, and a ball on its tee sends the tee flying.
void PsBallFx_HitBall(PhysicsBall_t* pBall, int nPlayer) {
    f32 vPos[4];
    f32 vNormal[4];
    const TGD_MaterialInfo* pSurface;

    if (gPlayers[nPlayer].club == CLUB_PUTTER_e) {
        return;
    }
    vPos[0] = pBall->location[0];
    vPos[1] = pBall->location[1];
    vPos[2] = pBall->location[2];
    vPos[3] = 1.0f;
    if (TER_NO_GROUND != Ter_GetSupportingGroundData(Ter_GetTGD(), vPos, &pSurface, vNormal)) {
        if (0.375f != pSurface->precession) {
            return;
        }
        PsBallFx_PlayEffect(pSurface->uiSwingEffectID, pBall, nPlayer, 0, 0.0f);
    }
    if ((gPlayers[nPlayer].ball.lie == LIE_FAIRWAY_e || gPlayers[nPlayer].ball.lie == LIE_FAIRWAY_TIGHT_e
         || gPlayers[nPlayer].ball.lie == LIE_ROUGH_HIGH_e || gPlayers[nPlayer].ball.lie == LIE_ROUGH_e
         || gPlayers[nPlayer].ball.lie == LIE_TEE_e)
        && pSurface != NULL
        && (pSurface->lieID == SURFCLASS_TEE_e || pSurface->lieID == SURFCLASS_FAIRWAY_e
            || pSurface->lieID == SURFCLASS_ROUGH_e || pSurface->lieID == SURFCLASS_THICK_ROUGH_e)
        && gPlayers[nPlayer].club > CLUB_7WOOD_e
        && (gPlayers[nPlayer].type == SHOT_TYPE_DRIVE_e || gPlayers[nPlayer].type == SHOT_TYPE_PUNCH_e)) {
        DynObj_ShotDivotHoleAdd(pBall->location, nPlayer);
        DynObj_DivotAdd(pBall->location, nPlayer);
    }
    if (gPlayers[nPlayer].ball.lie == LIE_TEE_e) {
        DynObj_TeeStruck(nPlayer);
    }
}

// The ball has hit something. On a surface: notes the sand or water it touched on this shot, plays the
// surface's effect and the game mode's, as strong as the ball's speed into the ground, and extends the sand
// trail. Then the ball's pitch mark.
void PsBallFx_BallCollision(PhysicsBall_t* pBall, int nPlayer) {
    f32 vPos[4];
    f32 vNormal[4];
    const TGD_MaterialInfo* pGround;
    const TGD_MaterialInfo* pSurface;
    f32 fImpactSpeed;

    vPos[0] = pBall->location[0];
    pSurface = gPlayers[nPlayer].ball.pLastCollisionSurface;
    vPos[1] = pBall->location[1];
    vPos[2] = pBall->location[2];
    vPos[3] = 1.0f;
    if (pSurface != NULL) {
        if (0.375f != pSurface->precession) {
            return;
        }
        if (pSurface->lieID == SURFCLASS_SAND_e) {
            gPlayers[nPlayer].hitSandThisShot = 1;
        }
        if (pSurface->lieID == SURFCLASS_WATER_e || pSurface->lieID == SURFCLASS_WATER_OOB_e) {
            gPlayers[nPlayer].hitWaterThisShot = 1;
        }
        Ter_GetSupportingWorldData(Ter_GetTGD(), vPos, &pGround, vNormal);
        fImpactSpeed = LLMath_DotProduct3(gPlayers[nPlayer].ball.linearVelocity, vNormal);
        if (fImpactSpeed < 0.0f) {
            fImpactSpeed *= -1.0f;
        }
        PsBallFx_PlayEffect(pSurface->uiCollisionEffectID, pBall, nPlayer, 1, fImpactSpeed);
        PsBallFx_PlayEffect(gpGame->pfnTriggerSplash(nPlayer), pBall, nPlayer, 1, fImpactSpeed);
        PsBallFx_TriggerTrail(pBall, nPlayer);
    }
    DynObj_PitchMarkAdd(pBall->location, nPlayer);
}

// Extends a sand trail to the ball once it has moved on: a pair of vertices across its direction, and their
// two indices on the end of the trail's triangle strip. Far from the last pair, or after a turn of more than
// 90 degrees, two more indices come first, which break the strip. Once all the vertices are in use each new
// pair takes the place of the oldest, whose indices are dropped from the strip's start.
static void PsBallFx_ExtendSandTrail(int nTrail, PhysicsBall_t* pBall, f32* pDir) {
    s32 nNextVert;
    s32 nNextIndex;
    s32 nVert;
    s32 nLastVert;
    s32 nVerts;
    s32 nOldest;
    f32 fGap;
    f32 fTurn;                      // the cosine of the turn

    nNextVert = gpPsBallFxState->aNextVerts[nTrail];
    nNextIndex = gpPsBallFxState->aNextIndices[nTrail];
    nVerts = gpPsBallFxState->aVertCounts[nTrail];
    if (LLMath_SquareDistanceBetween3(pBall->location, gpPsBallFxState->aLastPositions[nTrail]) < 0.001f) {
        return;
    }
    vec4flt_Copy3(pBall->location, gpPsBallFxState->aLastPositions[nTrail]);
    if (nNextVert + 2 <= PSBALLFX_MAX_TRAIL_VERTS) {
        nVert = nNextVert;
        nLastVert = (nNextVert != 0) ? nNextVert - 2 : PSBALLFX_MAX_TRAIL_VERTS - 2;
        nNextVert += 2;
    } else {
        nVert = 0;
        nLastVert = PSBALLFX_MAX_TRAIL_VERTS - 2;
        nNextVert = 2;
    }
    gpPsBallFxState->apPositions[nTrail][nVert * 3 + 0] = pBall->location[0] - 0.01f * pDir[2];
    gpPsBallFxState->apPositions[nTrail][nVert * 3 + 1] = pBall->location[1];
    gpPsBallFxState->apPositions[nTrail][nVert * 3 + 2] = pBall->location[2] + 0.01f * pDir[0];
    gpPsBallFxState->apPositions[nTrail][nVert * 3 + 3] = pBall->location[0] + 0.01f * pDir[2];
    gpPsBallFxState->apPositions[nTrail][nVert * 3 + 4] = pBall->location[1];
    gpPsBallFxState->apPositions[nTrail][nVert * 3 + 5] = pBall->location[2] - 0.01f * pDir[0];
    gpPsBallFxState->apColors[nTrail][nVert * 4 + 0] = 5;
    gpPsBallFxState->apColors[nTrail][nVert * 4 + 1] = 5;
    gpPsBallFxState->apColors[nTrail][nVert * 4 + 2] = 5;
    gpPsBallFxState->apColors[nTrail][nVert * 4 + 3] = 0;
    gpPsBallFxState->apColors[nTrail][nVert * 4 + 4] = 5;
    gpPsBallFxState->apColors[nTrail][nVert * 4 + 5] = 5;
    gpPsBallFxState->apColors[nTrail][nVert * 4 + 6] = 5;
    gpPsBallFxState->apColors[nTrail][nVert * 4 + 7] = 0;
    if (nVerts >= 2) {
        fGap = LLMath_SquareDistanceBetween3(&gpPsBallFxState->apPositions[nTrail][nVert * 3],
                                             &gpPsBallFxState->apPositions[nTrail][nLastVert * 3]);
    } else {
        fGap = 0.0f;
    }
    if (fGap <= 0.1f) {
        fTurn = LLMath_DotProduct3(pDir, gpPsBallFxState->aLastDirections[nTrail]);
    } else {
        fTurn = 1.0f;
    }
    vec4flt_Copy3(pDir, gpPsBallFxState->aLastDirections[nTrail]);
    if (fGap > 0.1f || fTurn < 0.0f) {
        if (nNextIndex + 2 <= PSBALLFX_MAX_TRAIL_INDICES) {
            gpPsBallFxState->apIndices[nTrail][nNextIndex] = nLastVert + 1;
            gpPsBallFxState->apIndices[nTrail][nNextIndex + 1] = nVert;
            nNextIndex += 2;
        } else {
            nNextIndex = 4;
            gpPsBallFxState->apIndices[nTrail][0]
                = gpPsBallFxState->apIndices[nTrail][PSBALLFX_MAX_TRAIL_INDICES - 2];
            gpPsBallFxState->apIndices[nTrail][1]
                = gpPsBallFxState->apIndices[nTrail][PSBALLFX_MAX_TRAIL_INDICES - 1];
            gpPsBallFxState->apIndices[nTrail][2]
                = gpPsBallFxState->apIndices[nTrail][PSBALLFX_MAX_TRAIL_INDICES - 1];
            gpPsBallFxState->apIndices[nTrail][3] = nVert;
        }
    }
    if (nNextIndex + 2 <= PSBALLFX_MAX_TRAIL_INDICES) {
        gpPsBallFxState->apIndices[nTrail][nNextIndex] = nVert;
        gpPsBallFxState->apIndices[nTrail][nNextIndex + 1] = nVert + 1;
        nNextIndex += 2;
    } else {
        nNextIndex = 2;     // four indices are written, and the next pair goes over the last two
        gpPsBallFxState->apIndices[nTrail][0]
            = gpPsBallFxState->apIndices[nTrail][PSBALLFX_MAX_TRAIL_INDICES - 2];
        gpPsBallFxState->apIndices[nTrail][1]
            = gpPsBallFxState->apIndices[nTrail][PSBALLFX_MAX_TRAIL_INDICES - 1];
        gpPsBallFxState->apIndices[nTrail][2] = nVert;
        gpPsBallFxState->apIndices[nTrail][3] = nVert + 1;
    }
    gpPsBallFxState->aNextIndices[nTrail] = nNextIndex;
    gpPsBallFxState->aNextVerts[nTrail] = nNextVert;
    gpPsBallFxState->aVertCounts[nTrail] += 2;
    if (gpPsBallFxState->aVertCounts[nTrail] > PSBALLFX_MAX_TRAIL_VERTS) {
        gpPsBallFxState->aVertCounts[nTrail] = PSBALLFX_MAX_TRAIL_VERTS;
        nOldest = gpPsBallFxState->aOldestVerts[nTrail];
        gpPsBallFxState->aOldestVerts[nTrail] = nOldest + 2;
        if (gpPsBallFxState->aOldestVerts[nTrail] >= PSBALLFX_MAX_TRAIL_VERTS) {
            gpPsBallFxState->aOldestVerts[nTrail] = 0;
        }
        while (nOldest == gpPsBallFxState->apIndices[nTrail][gpPsBallFxState->aFirstIndices[nTrail]]
               || nOldest == gpPsBallFxState->apIndices[nTrail][gpPsBallFxState->aFirstIndices[nTrail] + 1]
               || nOldest + 1 == gpPsBallFxState->apIndices[nTrail][gpPsBallFxState->aFirstIndices[nTrail]]
               || nOldest + 1
                      == gpPsBallFxState->apIndices[nTrail][gpPsBallFxState->aFirstIndices[nTrail] + 1]) {
            gpPsBallFxState->aFirstIndices[nTrail] += 2;
            if (gpPsBallFxState->aFirstIndices[nTrail] >= PSBALLFX_MAX_TRAIL_INDICES) {
                gpPsBallFxState->aFirstIndices[nTrail] = 0;
            }
        }
    }
}

// Extends the sand trail behind a ball that is moving over a bunker. Split screen has no trail.
void PsBallFx_TriggerTrail(PhysicsBall_t* pBall, int nPlayer) {
    f32 vPos[4];
    f32 vNormal[4];
    f32 vDir[4];
    const TGD_MaterialInfo* pSurface;

    if (gSession.nSplitScreen) {
        return;
    }
    vPos[0] = pBall->location[0];
    vPos[1] = pBall->location[1];
    vPos[2] = pBall->location[2];
    vPos[3] = 1.0f;
    if (TER_NO_GROUND == Ter_GetSupportingGroundData(Ter_GetTGD(), vPos, &pSurface, vNormal)
        || 0.375f != pSurface->precession || (SurfaceClass_t)pSurface->lieID != SURFCLASS_SAND_e) {
        return;
    }
    LLMath_CopyVec(gPlayers[nPlayer].ball.linearVelocity, vDir);
    vDir[1] = 0.0f;
    if (vDir[0] != 0.0f || vDir[2] != 0.0f) {
        LLMath_Normalize3(vDir, vDir);
        PsBallFx_ExtendSandTrail(0, pBall, vDir);
    }
}

// Keeps each view's special shot trail at the ball of the player the view is on, and draws the sand trail,
// which darkens the sand: in two draws when its indices run past the end of their ring.
void PsBallFx_Draw(void) {
    DynRenderDrawIn aDraws[2];
    DynRenderFill fill;
    PsEmitter* pEmitter;
    s32 nEnd;
    s32 nFirst;
    DynRenderDrawIn* pDraw;

    pEmitter = gpPsBallFxState->pBallTrailEmitter[0];
    if (pEmitter != NULL && (pEmitter->params.uFlags & PARTICLEPARAMS_MOVES)) {
        LLMath_CopyVec(gPlayers[ViewController_GetActivePlayerNumber(0)].ball.location,
                       pEmitter->params.vPos);
        LLMath_CopyVec(gPlayers[ViewController_GetActivePlayerNumber(0)].ball.location,
                       gpPsBallFxState->pBallTrailEmitter[0]->mToWorld[3]);
    }
    pEmitter = gpPsBallFxState->pBallTrailEmitter[1];
    if (pEmitter != NULL && (pEmitter->params.uFlags & PARTICLEPARAMS_MOVES)) {
        LLMath_CopyVec(gPlayers[ViewController_GetActivePlayerNumber(1)].ball.location,
                       pEmitter->params.vPos);
        LLMath_CopyVec(gPlayers[ViewController_GetActivePlayerNumber(1)].ball.location,
                       gpPsBallFxState->pBallTrailEmitter[1]->mToWorld[3]);
    }
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_FOG | DS_DRAW_BLENDED);
    RC_UpdateCurrentScreenMatrices();
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RC_vSetCurrentRenderCtxTransformationMatrix(0);
    RenderState_SetCameraMatrices();
    RenderState_SetClipMode(GX_CLIP_ENABLE);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_SetBlendFactors(GX_BL_ONE, GX_BL_ONE);
    RenderState_Flush();
    if (gpPsBallFxState->aVertCounts[0] > 2) {
        RenderState_SetBankTexture(gpPsBallFxState->pBank, gpPsBallFxState->pTex);
        RenderState_Flush();
        nFirst = gpPsBallFxState->aFirstIndices[0];
        nEnd = gpPsBallFxState->aNextIndices[0];
        pDraw = aDraws;
        if (nFirst < nEnd) {
            fill.nCount = 1;
            pDraw[0].nPrim = DYNRENDER_PRIM_TRIANGLE_STRIP;
            pDraw[0].nStart = nFirst;
            pDraw[0].nCount = nEnd - nFirst;
        } else {
            fill.nCount = 2;
            pDraw[0].nPrim = DYNRENDER_PRIM_TRIANGLE_STRIP;
            pDraw[0].nStart = nFirst;
            pDraw[0].nCount = PSBALLFX_MAX_TRAIL_INDICES - nFirst;
            pDraw[1].nPrim = DYNRENDER_PRIM_TRIANGLE_STRIP;
            pDraw[1].nStart = 0;
            pDraw[1].nCount = nEnd;
        }
        fill.pDraws = aDraws;
        fill.nVerts = gpPsBallFxState->aVertCounts[0];
        fill.pIndices = gpPsBallFxState->apIndices[0];
        fill.pPos = gpPsBallFxState->apPositions[0];
        fill.pColor = gpPsBallFxState->apColors[0];
        fill.pTexCoord = gpPsBallFxState->apTexCoords[0];
        SD_FillShaderObject(&gpPsBallFxState->aTrails[0], &fill, 1);
        SD_DrawShaderObject(&gpPsBallFxState->aTrails[0]);
    }
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    RenderState_Flush();
}

// The golfer starts to let a pinch of grass fall from pPos, the hand, to see where the wind takes it.
void PsBallFx_StartGrassSprinkle(f32* pPos, int nPlayer) {
    f32 vWind[4];
    int nView = gPlayers[nPlayer].viewControllerID[0];

    Wind_GetPhysicsWindVelocity(vWind);
    LLMath_Scale(0.1f, vWind, vWind);
    vec4flt_Copy3(pPos, gPsBallFxEmitterParams[BALLEMITTER_GRASS_SPRINKLE].vPos);
    vec4flt_Copy3(vWind, gPsBallFxEmitterParams[BALLEMITTER_GRASS_SPRINKLE].vWindVelocity);
    gpPsBallFxState->pGrassSprinkleEmitter[nView]
        = FstPart_CreateEmitter(&gPsBallFxEmitterParams[BALLEMITTER_GRASS_SPRINKLE]);
    if (gpPsBallFxState->pGrassSprinkleEmitter[nView] != NULL) {
        FstPart_AddEmitter(gpPsBallFxState->pGrassSprinkleEmitter[nView]);
    }
}

// Keeps the falling grass coming from the golfer's hand, at pPos.
void PsBallFx_MoveGrassSprinkle(f32* pPos, int nPlayer) {
    int nView = gPlayers[nPlayer].viewControllerID[0];

    if (gpPsBallFxState->pGrassSprinkleEmitter[nView] != NULL
        && (gpPsBallFxState->pGrassSprinkleEmitter[nView]->params.uFlags & PARTICLEPARAMS_MOVES)) {
        LLMath_CopyVec(pPos, gpPsBallFxState->pGrassSprinkleEmitter[nView]->params.vPos);
        LLMath_CopyVec(pPos, gpPsBallFxState->pGrassSprinkleEmitter[nView]->mToWorld[3]);
    }
}

// The golfer's hand is empty: no more grass comes, and what is in the air falls.
void PsBallFx_StopGrassSprinkle(int nPlayer) {
    PsEmitter* pEmitter = gpPsBallFxState->pGrassSprinkleEmitter[gPlayers[nPlayer].viewControllerID[0]];

    if (pEmitter != NULL && (pEmitter->params.uFlags & PARTICLEPARAMS_MOVES)) {
        pEmitter->nEmitted = 1000000;   // as if its reservoir were used up
    }
}
