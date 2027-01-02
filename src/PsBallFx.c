// PsBallFx.c: the ball's particle effects, one emitter per view, and the sand trail (PsBallFxState
// in include/psmgr.h).

#include "psmgr.h"
#include "game.h"
#include "golfer.h"
#include "dynobj.h"
#include "camera.h"
#include "terrain.h"
#include "charstate.h"

static void fn_800A34C0(int nTrail, Ball* pBall, f32* pDir);     // below

PsBallFxEmit gPsBallFxEffectEmitters[14][5] = {
    { {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
    { {0, 0.0f}, {14, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
    { {1, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
    { {3, 0.0f}, {2, 3.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
    { {6, 3.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
    { {8, 3.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
    { {7, 3.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
    { {4, 0.0f}, {5, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
    { {20, 0.0f}, {21, 0.0f}, {22, 0.0f}, {23, 0.0f}, {24, 0.0f} },
    { {16, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
    { {17, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
    { {18, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
    { {19, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
    { {13, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f}, {-1, 0.0f} },
};

// The emitters' settings, a line for each group of fields: name, lifetime, spin and size; bursts, speed and
// radius; angles and reservoir; flags; counts, spread and texture; position and wind; acceleration, the
// color's change and its least; its most and its start; fade-in, drag and growth.
ParticleParams gPsBallFxEmitterParams[25] = {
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

f32 gPsBallFxSandColors[21][2][4] = {
    { {90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f} },
    { {90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f} },
    { {90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f} },
    { {30.0f, 25.0f, 20.0f, 128.0f}, {30.0f, 25.0f, 20.0f, 64.0f} },
    { {85.0f, 80.0f, 80.0f, 128.0f}, {75.0f, 70.0f, 70.0f, 64.0f} },
    { {106.0f, 90.0f, 63.0f, 128.0f}, {130.0f, 120.0f, 100.0f, 64.0f} },
    { {90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f} },
    { {180.0f, 100.0f, 80.0f, 128.0f}, {100.0f, 85.0f, 70.0f, 64.0f} },
    { {174.0f, 161.0f, 141.0f, 128.0f}, {183.0f, 189.0f, 164.0f, 64.0f} },
    { {90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f} },
    { {90.0f, 90.0f, 90.0f, 128.0f}, {70.0f, 70.0f, 70.0f, 64.0f} },
    { {90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f} },
    { {90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f} },
    { {90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f} },
    { {90.0f, 90.0f, 90.0f, 128.0f}, {70.0f, 70.0f, 70.0f, 64.0f} },
    { {90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f} },
    { {148.0f, 131.0f, 101.0f, 128.0f}, {150.0f, 140.0f, 110.0f, 64.0f} },
    { {63.0f, 65.0f, 50.0f, 128.0f}, {73.0f, 74.0f, 63.0f, 64.0f} },
    { {130.0f, 50.0f, 40.0f, 128.0f}, {150.0f, 65.0f, 55.0f, 64.0f} },
    { {90.0f, 80.0f, 60.0f, 128.0f}, {120.0f, 110.0f, 90.0f, 64.0f} },
    { {143.0f, 126.0f, 97.0f, 128.0f}, {168.0f, 154.0f, 128.0f, 64.0f} },
};

f32 gPsBallFxWallabyCreekSandColors[2][4]
        = { {131.0f, 125.0f, 111.0f, 128.0f}, {176.0f, 173.0f, 160.0f, 64.0f} };

PsBallFxState gPsBallFxState;
PsBallFxState* gpPsBallFxState = &gPsBallFxState;
u32 gAudFrameCount;

// Set up the mesh and its buffers (50 quads; the second buffer gets each quad's texture corners),
// clear the emitters and find the "sandtrl" texture.
void PsBallFx_InitModule(void) {
    DynRenderSize size;
    int i;
    int j;
    u64 uHash;

    size.nMaxVerts = 400;
    size.nMaxDraws = 2;
    // one pass: the arrays have one entry
    for (j = 0; j < 1; j++) {
        SD_InitShaderObject(&gpPsBallFxState->mesh[j], SD_TYPE_PRELIT_TEXTURED, &size);
        gpPsBallFxState->apTexCoords[j] = Circular_MemAllocFunc(0x640, MEMTYPE_LOW, 16, "PsBallFx.c", 1435);
        gpPsBallFxState->apColors[j] = Circular_MemAllocFunc(0x320, MEMTYPE_LOW, 16, "PsBallFx.c", 1440);
        gpPsBallFxState->apPositions[j] = Circular_MemAllocFunc(0x960, MEMTYPE_LOW, 16, "PsBallFx.c", 1445);
        gpPsBallFxState->apIndices[j] = Circular_MemAllocFunc(0x4B0, MEMTYPE_LOW, 16, "PsBallFx.c", 1450);
        for (i = 0; i < 50; i++) {
            gpPsBallFxState->apTexCoords[j][i * 8 + 0] = 0.0f;
            gpPsBallFxState->apTexCoords[j][i * 8 + 1] = 0.0f;
            gpPsBallFxState->apTexCoords[j][i * 8 + 2] = 1.0f;
            gpPsBallFxState->apTexCoords[j][i * 8 + 3] = 0.0f;
            gpPsBallFxState->apTexCoords[j][i * 8 + 4] = 0.0f;
            gpPsBallFxState->apTexCoords[j][i * 8 + 5] = 1.0f;
            gpPsBallFxState->apTexCoords[j][i * 8 + 6] = 1.0f;
            gpPsBallFxState->apTexCoords[j][i * 8 + 7] = 1.0f;
        }
    }
    gpPsBallFxState->pBallTrailEmitter[0] = NULL;
    gpPsBallFxState->pBallTrailEmitter[1] = NULL;
    gpPsBallFxState->pGrassSprinkleEmitter[0] = NULL;
    gpPsBallFxState->pGrassSprinkleEmitter[1] = NULL;
    uHash = FEtm_PackName("sandtrl");
    TG_iFindTextureGroupAndTexture(uHash, &gpPsBallFxState->pBank, &gpPsBallFxState->pTex);
}

void PsBallFx_CloseModule(void) {
    SD_FreeShaderObject(&gpPsBallFxState->mesh[0]);
    Circular_MemFreeFunc(gpPsBallFxState->apPositions[0]);
    Circular_MemFreeFunc(gpPsBallFxState->apTexCoords[0]);
    Circular_MemFreeFunc(gpPsBallFxState->apColors[0]);
    Circular_MemFreeFunc(gpPsBallFxState->apIndices[0]);
}

// Clear the sand trail's state and give emitters 0, 6 and 14 the current course's vectors (on
// course 18, gPsBallFxWallabyCreekSandColors's when Game_GetCurHoleNum is 0, 1, 2 or 17).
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
    if (Game_GetCourse() == 18
        && (Game_GetCurHoleNum() == 0 || Game_GetCurHoleNum() == 1 || Game_GetCurHoleNum() == 2 ||
                                   Game_GetCurHoleNum() == 17)) {
        LLMath_CopyVec(gPsBallFxWallabyCreekSandColors[0], gPsBallFxEmitterParams[0].vStartColor);
        LLMath_CopyVec(gPsBallFxWallabyCreekSandColors[1], gPsBallFxEmitterParams[14].vStartColor);
        LLMath_CopyVec(gPsBallFxWallabyCreekSandColors[1], gPsBallFxEmitterParams[6].vStartColor);
    } else {
        LLMath_CopyVec(gPsBallFxSandColors[Game_GetCourse()][0], gPsBallFxEmitterParams[0].vStartColor);
        LLMath_CopyVec(gPsBallFxSandColors[Game_GetCourse()][1], gPsBallFxEmitterParams[14].vStartColor);
        LLMath_CopyVec(gPsBallFxSandColors[Game_GetCourse()][1], gPsBallFxEmitterParams[6].vStartColor);
    }
}

// Start the effects of emitters 9 and 10 at nPlayer's ball (only with a club up to 8).
void fn_800A2FFC(int nPlayer, int bOn) {
    f32 vPos[4];
    ParticleParams* pDef;
    PsEmitter* pEmitter;
    int nView;

    if (!bOn || gPlayers[nPlayer].club > 8) {
        return;
    }
    LLMath_CopyVec(gPlayers[nPlayer].ball.vPos, vPos);
    Vec3Copy(vPos, gPsBallFxEmitterParams[9].vPos);
    pEmitter = FstPart_CreateEmitter(&gPsBallFxEmitterParams[9]);
    if (pEmitter != NULL) {
        FstPart_AddEmitter(pEmitter);
    }
    pDef = &gPsBallFxEmitterParams[10];
    Vec3Copy(vPos, pDef->vPos);
    nView = gPlayers[nPlayer].viewControllerID[0];
    gpPsBallFxState->pBallTrailEmitter[nView] = FstPart_CreateEmitter(pDef);
    if (gpPsBallFxState->pBallTrailEmitter[nView] != NULL) {
        FstPart_AddEmitter(gpPsBallFxState->pBallTrailEmitter[nView]);
    }
}

// Starts the emitters of a ball effect (a row of gPsBallFxEffectEmitters) at the ball, each only
// when fValue reaches its minimum. They face the way the ball is moving (bFlight), or the way the
// player is aiming.
void PsBallFx_PlayEffect(int nKind, Ball* pBall, int nPlayer, u8 bFlight, f32 fValue) {
    ParticleParams* pDef;
    int i;
    PsEmitter* pEmitter;

    for (i = 0; i < 5; i++) {
        if (gPsBallFxEffectEmitters[nKind][i].nDef != -1 && fValue
            >= gPsBallFxEffectEmitters[nKind][i].fMin) {
            pDef = &gPsBallFxEmitterParams[gPsBallFxEffectEmitters[nKind][i].nDef];
            Vec3Copy(pBall->vPos, pDef->vPos);
            if (bFlight) {
                pDef->fYaw = -atan2f(-gPlayers[nPlayer].ball.vVel[0], gPlayers[nPlayer].ball.vVel[2]);
            } else {
                pDef->fYaw = -gPlayers[nPlayer].direction;
            }
            pEmitter = FstPart_CreateEmitter(pDef);
            if (pEmitter != NULL) {
                FstPart_AddEmitter(pEmitter);
            }
        }
    }
}

// Nothing for club 25. Otherwise the swing effect of the surface under the ball, on some lies and
// surfaces (a club above 8, a full swing or a punch) the player's 'TEO ' objects at the ball, and
// DynObj_TeeStruck on lie 0.
void fn_800A31E0(Ball* pBall, int nPlayer) {
    f32 vPos[4];
    f32 vNormal[4];
    const TGD_MaterialInfo* pSurface;
    int nLie;

    if (gPlayers[nPlayer].club == 25) {
        return;
    }
    vPos[0] = pBall->vPos[0];
    vPos[1] = pBall->vPos[1];
    vPos[2] = pBall->vPos[2];
    vPos[3] = 1.0f;
    if (TER_NO_GROUND != Ter_GetSupportingGroundData(Ter_GetTGD(), vPos, &pSurface, vNormal)) {
        if (0.375f != pSurface->precession) {
            return;
        }
        PsBallFx_PlayEffect(pSurface->uiSwingEffectID, pBall, nPlayer, 0, 0.0f);
    }
    nLie = gPlayers[nPlayer].ball.nLie;
    if ((nLie == 1 || (u32)(nLie - 2) <= 2 || nLie == 0) && pSurface != NULL &&
        (pSurface->lieID == SURFCLASS_TEE_e || pSurface->lieID == SURFCLASS_FAIRWAY_e
            || pSurface->lieID == SURFCLASS_ROUGH_e ||
         pSurface->lieID == SURFCLASS_THICK_ROUGH_e) &&
        gPlayers[nPlayer].club > 8 &&
        (gPlayers[nPlayer].type == SHOT_TYPE_DRIVE_e
         || gPlayers[nPlayer].type == SHOT_TYPE_PUNCH_e)) {
        DynObj_ShotDivotHoleAdd(pBall->vPos, nPlayer);
        DynObj_DivotAdd(pBall->vPos, nPlayer);
    }
    if (gPlayers[nPlayer].ball.nLie == 0) {
        DynObj_TeeStruck(nPlayer);
    }
}

// The ball hit something: when it was a surface (Ball.pHitSurface), the surface's collision effect and
// the game mode's, with the ball's speed into the ground as the value, and the trail; then
// DynObj_PitchMarkAdd.
void fn_800A3348(Ball* pBall, int nPlayer) {
    f32 vPos[4];
    f32 vNormal[4];
    const TGD_MaterialInfo* pGround;
    const TGD_MaterialInfo* pSurface;
    f32 fDot;

    vPos[0] = pBall->vPos[0];
    pSurface = gPlayers[nPlayer].ball.pHitSurface;
    vPos[1] = pBall->vPos[1];
    vPos[2] = pBall->vPos[2];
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
        fDot = LLMath_DotProduct3(gPlayers[nPlayer].ball.vVel, vNormal);
        if (fDot < 0.0f) {
            fDot *= -1.0f;
        }
        PsBallFx_PlayEffect(pSurface->uiCollisionEffectID, pBall, nPlayer, 1, fDot);
        PsBallFx_PlayEffect(gpGame->pfnTriggerSplash(nPlayer), pBall, nPlayer, 1, fDot);
        PsBallFx_TriggerTrail(pBall, nPlayer);
    }
    DynObj_PitchMarkAdd(pBall->vPos, nPlayer);
}

// Extend sand trail nTrail to the ball once it has moved on (squared distance 0.001): a pair of
// vertices 0.01 either side of the ball across pDir, in a ring of 200, and a strip of indices to them
// in a ring of 600. A pair far from the last one (squared 0.1) or a turn of more than 90 degrees first
// gets two indices that break the strip. Once the ring is full, the indices that used the pair being
// overwritten are dropped from the front.
static void fn_800A34C0(int nTrail, Ball* pBall, f32* pDir) {
    s32 nVert;
    s32 nIndex;
    s32 nCur;
    s32 nPrev;
    s32 nUsed;
    s32 nOldest;
    f32 fGap;
    f32 fDot;

    nVert = gpPsBallFxState->aNextVerts[nTrail];
    nIndex = gpPsBallFxState->aNextIndices[nTrail];
    nUsed = gpPsBallFxState->aVertCounts[nTrail];
    if (LLMath_SquareDistanceBetween3(pBall->vPos, gpPsBallFxState->aLastPositions[nTrail]) < 0.001f) {
        return;
    }
    Vec3Copy(pBall->vPos, gpPsBallFxState->aLastPositions[nTrail]);
    if (nVert + 2 <= 200) {
        nCur = nVert;
        nPrev = (nVert != 0) ? nVert - 2 : 198;
        nVert += 2;
    } else {
        nCur = 0;
        nPrev = 198;
        nVert = 2;
    }
    gpPsBallFxState->apPositions[nTrail][nCur * 3 + 0] = pBall->vPos[0] - 0.01f * pDir[2];
    gpPsBallFxState->apPositions[nTrail][nCur * 3 + 1] = pBall->vPos[1];
    gpPsBallFxState->apPositions[nTrail][nCur * 3 + 2] = pBall->vPos[2] + 0.01f * pDir[0];
    gpPsBallFxState->apPositions[nTrail][nCur * 3 + 3] = pBall->vPos[0] + 0.01f * pDir[2];
    gpPsBallFxState->apPositions[nTrail][nCur * 3 + 4] = pBall->vPos[1];
    gpPsBallFxState->apPositions[nTrail][nCur * 3 + 5] = pBall->vPos[2] - 0.01f * pDir[0];
    gpPsBallFxState->apColors[nTrail][nCur * 4 + 0] = 5;
    gpPsBallFxState->apColors[nTrail][nCur * 4 + 1] = 5;
    gpPsBallFxState->apColors[nTrail][nCur * 4 + 2] = 5;
    gpPsBallFxState->apColors[nTrail][nCur * 4 + 3] = 0;
    gpPsBallFxState->apColors[nTrail][nCur * 4 + 4] = 5;
    gpPsBallFxState->apColors[nTrail][nCur * 4 + 5] = 5;
    gpPsBallFxState->apColors[nTrail][nCur * 4 + 6] = 5;
    gpPsBallFxState->apColors[nTrail][nCur * 4 + 7] = 0;
    if (nUsed >= 2) {
        fGap = LLMath_SquareDistanceBetween3(&gpPsBallFxState->apPositions[nTrail][nCur * 3],
                                             &gpPsBallFxState->apPositions[nTrail][nPrev * 3]);
    } else {
        fGap = 0.0f;
    }
    if (fGap <= 0.1f) {
        fDot = LLMath_DotProduct3(pDir, gpPsBallFxState->aLastDirections[nTrail]);
    } else {
        fDot = 1.0f;
    }
    Vec3Copy(pDir, gpPsBallFxState->aLastDirections[nTrail]);
    if (fGap > 0.1f || fDot < 0.0f) {
        if (nIndex + 2 <= 600) {
            gpPsBallFxState->apIndices[nTrail][nIndex] = nPrev + 1;
            gpPsBallFxState->apIndices[nTrail][nIndex + 1] = nCur;
            nIndex += 2;
        } else {
            nIndex = 4;
            gpPsBallFxState->apIndices[nTrail][0] = gpPsBallFxState->apIndices[nTrail][598];
            gpPsBallFxState->apIndices[nTrail][1] = gpPsBallFxState->apIndices[nTrail][599];
            gpPsBallFxState->apIndices[nTrail][2] = gpPsBallFxState->apIndices[nTrail][599];
            gpPsBallFxState->apIndices[nTrail][3] = nCur;
        }
    }
    if (nIndex + 2 <= 600) {
        gpPsBallFxState->apIndices[nTrail][nIndex] = nCur;
        gpPsBallFxState->apIndices[nTrail][nIndex + 1] = nCur + 1;
        nIndex += 2;
    } else {
        nIndex = 2;     // four indices are written, and the next pair goes over the last two
        gpPsBallFxState->apIndices[nTrail][0] = gpPsBallFxState->apIndices[nTrail][598];
        gpPsBallFxState->apIndices[nTrail][1] = gpPsBallFxState->apIndices[nTrail][599];
        gpPsBallFxState->apIndices[nTrail][2] = nCur;
        gpPsBallFxState->apIndices[nTrail][3] = nCur + 1;
    }
    gpPsBallFxState->aNextIndices[nTrail] = nIndex;
    gpPsBallFxState->aNextVerts[nTrail] = nVert;
    gpPsBallFxState->aVertCounts[nTrail] += 2;
    if (gpPsBallFxState->aVertCounts[nTrail] > 200) {
        gpPsBallFxState->aVertCounts[nTrail] = 200;
        nOldest = gpPsBallFxState->aOldestVerts[nTrail];
        gpPsBallFxState->aOldestVerts[nTrail] = nOldest + 2;
        if (gpPsBallFxState->aOldestVerts[nTrail] >= 200) {
            gpPsBallFxState->aOldestVerts[nTrail] = 0;
        }
        while (nOldest == gpPsBallFxState->apIndices[nTrail][gpPsBallFxState->aFirstIndices[nTrail]] ||
               nOldest == gpPsBallFxState->apIndices[nTrail][gpPsBallFxState->aFirstIndices[nTrail] + 1] ||
               nOldest + 1 == gpPsBallFxState->apIndices[nTrail][gpPsBallFxState->aFirstIndices[nTrail]] ||
               nOldest + 1
                       == gpPsBallFxState->apIndices[nTrail][gpPsBallFxState->aFirstIndices[nTrail] + 1]) {
            gpPsBallFxState->aFirstIndices[nTrail] += 2;
            if (gpPsBallFxState->aFirstIndices[nTrail] >= 600) {
                gpPsBallFxState->aFirstIndices[nTrail] = 0;
            }
        }
    }
}

// A trail behind a ball moving over sand (SURFCLASS_SAND_e), along its flat direction; not in
// split screen.
void PsBallFx_TriggerTrail(Ball* pBall, int nPlayer) {
    f32 vPos[4];
    f32 vNormal[4];
    f32 vDir[4];
    const TGD_MaterialInfo* pSurface;

    if (gSession.nSplitScreen) {
        return;
    }
    vPos[0] = pBall->vPos[0];
    vPos[1] = pBall->vPos[1];
    vPos[2] = pBall->vPos[2];
    vPos[3] = 1.0f;
    if (TER_NO_GROUND == Ter_GetSupportingGroundData(Ter_GetTGD(), vPos, &pSurface, vNormal) ||
        0.375f != pSurface->precession || (int)pSurface->lieID != SURFCLASS_SAND_e) {
        return;
    }
    LLMath_CopyVec(gPlayers[nPlayer].ball.vVel, vDir);
    vDir[1] = 0.0f;
    if (vDir[0] != 0.0f || vDir[2] != 0.0f) {
        LLMath_Normalize3(vDir, vDir);
        fn_800A34C0(0, pBall, vDir);
    }
}

// Keep each view's emitter from fn_800A2FFC at the ball of the player that view follows, then draw the
// sand trail: the indices from aFirstIndices up to aNextIndices in the ring of 600 (two draws when
// they wrap), once it has more than two vertices.
void PsBallFx_Draw(void) {
    DynRenderDrawIn aDraws[2];
    DynRenderFill fill;
    PsEmitter* pEmitter;
    s32 nEnd;
    s32 nFirst;
    DynRenderDrawIn* pDraw;

    pEmitter = gpPsBallFxState->pBallTrailEmitter[0];
    if (pEmitter != NULL && (pEmitter->params.uFlags & PARTICLEPARAMS_MOVES)) {
        LLMath_CopyVec(gPlayers[ViewController_GetActivePlayerNumber(0)].ball.vPos, pEmitter->params.vPos);
        LLMath_CopyVec(gPlayers[ViewController_GetActivePlayerNumber(0)].ball.vPos,
                       gpPsBallFxState->pBallTrailEmitter[0]->mToWorld[3]);
    }
    pEmitter = gpPsBallFxState->pBallTrailEmitter[1];
    if (pEmitter != NULL && (pEmitter->params.uFlags & PARTICLEPARAMS_MOVES)) {
        LLMath_CopyVec(gPlayers[ViewController_GetActivePlayerNumber(1)].ball.vPos, pEmitter->params.vPos);
        LLMath_CopyVec(gPlayers[ViewController_GetActivePlayerNumber(1)].ball.vPos,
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
            pDraw[0].nCount = 600 - nFirst;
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
        SD_FillShaderObject(&gpPsBallFxState->mesh[0], &fill, 1);
        SD_DrawShaderObject(&gpPsBallFxState->mesh[0]);
    }
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    RenderState_Flush();
}

// Start emitter 15 at pPos for nPlayer's view, drifting with a tenth of the wind.
void fn_800A3CB0(f32* pPos, int nPlayer) {
    f32 vWind[4];
    int nView = gPlayers[nPlayer].viewControllerID[0];

    Wind_GetPhysicsWindVelocity(vWind);
    LLMath_Scale(0.1f, vWind, vWind);
    Vec3Copy(pPos, gPsBallFxEmitterParams[15].vPos);
    Vec3Copy(vWind, gPsBallFxEmitterParams[15].vWindVelocity);
    gpPsBallFxState->pGrassSprinkleEmitter[nView] = FstPart_CreateEmitter(&gPsBallFxEmitterParams[15]);
    if (gpPsBallFxState->pGrassSprinkleEmitter[nView] != NULL) {
        FstPart_AddEmitter(gpPsBallFxState->pGrassSprinkleEmitter[nView]);
    }
}

// Move the emitter of nPlayer's view to pPos.
void fn_800A3D6C(f32* pPos, int nPlayer) {
    int nView = gPlayers[nPlayer].viewControllerID[0];
    if (gpPsBallFxState->pGrassSprinkleEmitter[nView] != NULL
        && (gpPsBallFxState->pGrassSprinkleEmitter[nView]->params.uFlags & PARTICLEPARAMS_MOVES)) {
        LLMath_CopyVec(pPos, gpPsBallFxState->pGrassSprinkleEmitter[nView]->params.vPos);
        LLMath_CopyVec(pPos, gpPsBallFxState->pGrassSprinkleEmitter[nView]->mToWorld[3]);
    }
}

void fn_800A3DF4(int nPlayer) {
    PsEmitter* pEmitter = gpPsBallFxState->pGrassSprinkleEmitter[gPlayers[nPlayer].viewControllerID[0]];
    if (pEmitter != NULL && (pEmitter->params.uFlags & PARTICLEPARAMS_MOVES)) {
        pEmitter->nEmitted = 1000000;
    }
}
