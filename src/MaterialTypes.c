// MaterialTypes.c: the course's surfaces: how a ball launches from, bounces off, skids and rolls on each
// kind of ground, with its sounds and effects, and the size of a real golf ball.

#include "materialtypes.h"

const TGD_MaterialInfo gSurfaceTypes[NUM_SURFACE_TYPES] = {
    // 0
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 16, MATERIAL_UNUSED_8, 6, 0, 0},
    // 1
    {1.0f, 0.0f, 1.0f, 0.69f, 0.72f, 0.7f, 0.7f, 0.375f, 0.1f, 500.0f, 0.0f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 2
    {1.0f, 0.0f, 1.0f, 0.72f, 0.72f, 0.7f, 0.7f, 0.375f, 0.1f, 500.0f, 0.0f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 0},
    // 3
    {1.0f, 0.0f, 1.0f, 0.7f, 0.72f, 0.7f, 0.7f, 0.375f, 0.1f, 500.0f, 0.0f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 0},
    // 4
    {1.0f, 0.0f, 1.0f, 0.7f, 0.72f, 0.7f, 0.7f, 0.375f, 0.1f, 500.0f, 0.1f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 0},
    // 5
    {1.0f, 0.0f, 1.0f, 0.2f, 0.65f, 0.7f, 0.7f, 0.375f, 0.15f, 350.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 6
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 16, MATERIAL_UNUSED_8 | MATERIAL_NO_SHADOW_1, 6, 0, 0},
    // 7
    {0.85f, 0.0f, 1.0f, 0.19f, 0.35f, 0.65f, 0.65f, 0.375f, 0.05f, 150.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 0, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 8
    {0.85f, 0.0f, 1.0f, 0.18f, 0.35f, 0.65f, 0.65f, 0.375f, 0.05f, 150.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 0, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 9
    {1.0f, 0.0f, 1.0f, 0.25f, 0.4f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_OFF_LIMITS_e, 0, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 10
    {1.0f, 0.0f, 1.0f, 0.19f, 0.35f, 0.65f, 0.65f, 0.375f, 0.05f, 150.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 0, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 11
    {0.85f, 0.0f, 1.0f, 0.19f, 0.35f, 0.65f, 0.65f, 0.375f, 0.05f, 150.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 0, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 12
    {0.9f, 0.0f, 0.9f, 0.1f, 0.35f, 0.7f, 0.7f, 0.375f, 0.1f, 100.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 0, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 13: SURFACE_OBJECT
    {1.0f, 0.0f, 1.0f, 0.2f, 0.65f, 0.7f, 0.7f, 0.375f, 0.15f, 350.0f, 0.2f,
     SURFCLASS_OTHER_e, 0, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 14: SURFACE_FAIRWAY
    {0.99f, 0.01f, 0.95f, 0.068f, 0.25f, 0.7f, 0.7f, 0.375f, 0.3f, 60.0f, 0.22f,
     SURFCLASS_FAIRWAY_e, 14, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 15
    {0.99f, 0.01f, 0.95f, 0.069f, 0.25f, 0.675f, 0.7f, 0.375f, 0.25f, 52.0f, 0.21f,
     SURFCLASS_FRINGE_e, 12, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 16: SURFACE_GREEN
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 17
    {1.0f, 0.0f, 1.0f, 0.074f, 0.25f, 0.675f, 0.7f, 0.375f, 0.25f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 10, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 18
    {0.75f, 0.0f, 0.75f, 0.69f, 0.65f, 0.65f, 0.65f, 0.375f, 0.1f, 100.0f, 0.0f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 0},
    // 19
    {1.0f, 0.0f, 1.0f, 0.2f, 0.65f, 0.7f, 0.7f, 0.375f, 0.15f, 350.0f, 0.0f,
     SURFCLASS_OFF_LIMITS_e, 0, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 20
    {0.4f, 0.02f, 0.4f, 0.69f, 0.7f, 0.7f, 0.7f, 0.375f, 0.1f, 500.0f, 0.0f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 0},
    // 21
    {0.75f, 0.02f, 0.75f, 0.69f, 0.65f, 0.65f, 0.65f, 0.375f, 0.1f, 100.0f, 0.0f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 0},
    // 22
    {1.0f, 0.0f, 1.0f, 0.3f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 23
    {1.0f, 0.0f, 1.0f, 0.3f, 0.85f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 0, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 24
    {0.8f, 0.0f, 1.0f, 0.23f, 0.6f, 0.68f, 0.68f, 0.375f, 0.1f, 400.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 0, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 25
    {0.7f, 0.05f, 0.6f, 0.034f, 0.1f, 0.75f, 0.75f, 0.375f, 2.5f, 26.0f, 0.4f,
     SURFCLASS_THICK_ROUGH_e, 7, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 2},
    // 26: SURFACE_THICK_ROUGH
    {0.72f, 0.08f, 0.7f, 0.06f, 0.15f, 0.725f, 0.725f, 0.375f, 0.9f, 40.0f, 0.3f,
     SURFCLASS_THICK_ROUGH_e, 8, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 2},
    // 27: SURFACE_ROUGH_HIGH
    {0.9f, 0.03f, 0.7f, 0.064f, 0.15f, 0.725f, 0.725f, 0.375f, 0.9f, 40.0f, 0.3f,
     SURFCLASS_ROUGH_e, 8, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 2},
    // 28: SURFACE_ROUGH
    {0.8f, 0.05f, 0.7f, 0.062f, 0.15f, 0.725f, 0.725f, 0.375f, 0.9f, 40.0f, 0.3f,
     SURFCLASS_ROUGH_e, 8, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 2},
    // 29
    {0.6f, 0.05f, 0.6f, 0.035f, 0.1f, 0.75f, 0.75f, 0.375f, 2.5f, 26.0f, 0.4f,
     SURFCLASS_THICK_ROUGH_e, 7, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 2},
    // 30
    {0.8f, 0.03f, 0.6f, 0.037f, 0.1f, 0.75f, 0.75f, 0.375f, 2.5f, 26.0f, 0.4f,
     SURFCLASS_THICK_ROUGH_e, 8, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 2},
    // 31
    {0.7f, 0.04f, 0.6f, 0.036f, 0.1f, 0.75f, 0.75f, 0.375f, 2.5f, 26.0f, 0.4f,
     SURFCLASS_THICK_ROUGH_e, 8, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 2},
    // 32
    {0.5f, 0.05f, 0.8f, 0.008f, 0.05f, 0.6f, 0.6f, 0.375f, 1.8f, 5.0f, 0.2f,
     SURFCLASS_SAND_e, 17, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 4, 0, 1},
    // 33
    {0.3f, 0.05f, 0.5f, 0.008f, 0.05f, 0.6f, 0.6f, 0.375f, 1.8f, 5.0f, 0.3f,
     SURFCLASS_SAND_e, 18, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 4, 0, 1},
    // 34: SURFACE_SAND_DEEP
    {0.6f, 0.05f, 0.7f, 0.008f, 0.05f, 0.6f, 0.6f, 0.375f, 1.1f, 5.0f, 0.3f,
     SURFCLASS_SAND_e, 17, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 4, 0, 1},
    // 35: SURFACE_SAND_HIGH
    {0.8f, 0.03f, 0.9f, 0.008f, 0.05f, 0.6f, 0.6f, 0.375f, 1.0f, 5.0f, 0.3f,
     SURFCLASS_SAND_e, 19, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 4, 0, 1},
    // 36: SURFACE_SAND_MEDIUM
    {0.7f, 0.04f, 0.8f, 0.008f, 0.05f, 0.6f, 0.6f, 0.375f, 1.0f, 5.0f, 0.3f,
     SURFCLASS_SAND_e, 17, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 4, 0, 1},
    // 37
    {0.9f, 0.0f, 1.0f, 0.3f, 0.35f, 0.7f, 0.7f, 0.375f, 0.1f, 100.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 38
    {0.9f, 0.0f, 1.0f, 0.3f, 0.35f, 0.7f, 0.7f, 0.375f, 0.1f, 100.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 39
    {0.9f, 0.0f, 1.0f, 0.2f, 0.35f, 0.7f, 0.7f, 0.375f, 0.1f, 100.0f, 0.0f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 40
    {0.9f, 0.0f, 1.0f, 0.1f, 0.35f, 0.7f, 0.7f, 0.375f, 0.1f, 100.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 41: SURFACE_WATER_1
    {0.3f, 0.0f, 0.3f, 0.001f, 0.125f, 0.7f, 0.7f, 0.375f, 10.0f, 60.0f, 0.35f,
     SURFCLASS_WATER_e, MATERIAL_SOUND_WATER, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 3, 0, 0},
    // 42
    {1.0f, 0.0f, 1.0f, 0.3f, 0.77f, 0.7f, 0.7f, 0.375f, 0.1f, 350.0f, 0.0f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 43
    {1.0f, 0.0f, 1.0f, 0.2f, 0.65f, 0.7f, 0.7f, 0.375f, 0.15f, 350.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 44
    {1.0f, 0.0f, 1.0f, 0.2f, 0.65f, 0.7f, 0.7f, 0.375f, 0.15f, 350.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 45: SURFACE_TEE
    {1.0f, 0.0f, 1.0f, 0.07f, 0.25f, 0.675f, 0.7f, 0.375f, 0.25f, 36.0f, 0.2f,
     SURFCLASS_TEE_e, 9, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 46
    {1.0f, 0.0f, 1.0f, 0.69f, 0.65f, 0.7f, 0.7f, 0.375f, 0.15f, 350.0f, 0.0f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 6, 0, 0},
    // 47: SURFACE_WATER_2
    {0.3f, 0.0f, 0.3f, 0.001f, 0.15f, 0.7f, 0.7f, 0.375f, 10.0f, 60.0f, 0.35f,
     SURFCLASS_WATER_e, MATERIAL_SOUND_WATER, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 3, 0, 0},
    // 48
    {0.85f, 0.0f, 1.0f, 0.19f, 0.35f, 0.65f, 0.65f, 0.375f, 0.05f, 150.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 28, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 49
    {0.85f, 0.0f, 1.0f, 0.19f, 0.35f, 0.65f, 0.65f, 0.375f, 0.05f, 150.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 28, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 50
    {0.85f, 0.0f, 1.0f, 0.19f, 0.35f, 0.65f, 0.65f, 0.375f, 0.05f, 150.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 28, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 51
    {0.65f, 0.03f, 0.65f, 0.04f, 0.35f, 0.75f, 0.75f, 0.375f, 1.3f, 23.0f, 0.3f,
     SURFCLASS_OTHER_e, 0, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 52
    {0.6f, 0.05f, 0.6f, 0.01f, 0.1f, 0.7f, 0.7f, 0.375f, 2.0f, 14.0f, 0.3f,
     SURFCLASS_OTHER_e, 5, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 53
    {0.4f, 0.05f, 0.4f, 0.02f, 0.1f, 0.7f, 0.7f, 0.375f, 3.0f, 15.0f, 0.5f,
     SURFCLASS_OFF_LIMITS_e, 0, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 54
    {0.4f, 0.05f, 0.4f, 0.69f, 0.7f, 0.7f, 0.7f, 0.375f, 0.1f, 500.0f, 0.0f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 0},
    // 55
    {0.75f, 0.02f, 0.75f, 0.69f, 0.65f, 0.65f, 0.65f, 0.375f, 0.1f, 100.0f, 0.0f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 0},
    // 56
    {0.9f, 0.0f, 1.0f, 0.29f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 57
    {0.9f, 0.0f, 1.0f, 0.29f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 58
    {0.4f, 0.05f, 0.4f, 0.02f, 0.1f, 0.7f, 0.7f, 0.375f, 3.0f, 15.0f, 0.4f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 59
    {1.0f, 0.0f, 1.0f, 0.25f, 0.7f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OTHER_e, 29, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 60
    {0.9f, 0.0f, 1.0f, 0.1f, 0.35f, 0.7f, 0.7f, 0.375f, 0.1f, 100.0f, 0.1f,
     SURFCLASS_OTHER_e, 24, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 61
    {0.9f, 0.0f, 1.0f, 0.1f, 0.35f, 0.7f, 0.7f, 0.375f, 0.1f, 100.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 24, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 62
    {0.9f, 0.0f, 1.0f, 0.1f, 0.3f, 0.7f, 0.7f, 0.375f, 0.1f, 100.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 63
    {0.4f, 0.05f, 0.4f, 0.69f, 0.5f, 0.7f, 0.7f, 0.375f, 0.1f, 500.0f, 0.0f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 0},
    // 64
    {0.5f, 0.04f, 0.9f, 0.008f, 0.05f, 0.6f, 0.6f, 0.375f, 1.8f, 5.0f, 0.3f,
     SURFCLASS_SAND_e, 17, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 4, 0, 1},
    // 65
    {0.5f, 0.03f, 0.9f, 0.008f, 0.05f, 0.6f, 0.6f, 0.375f, 1.8f, 5.0f, 0.3f,
     SURFCLASS_SAND_e, 19, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 4, 0, 1},
    // 66
    {0.5f, 0.05f, 0.9f, 0.008f, 0.05f, 0.6f, 0.6f, 0.375f, 1.8f, 5.0f, 0.3f,
     SURFCLASS_SAND_e, 18, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 4, 0, 1},
    // 67
    {1.0f, 0.0f, 1.0f, 0.15f, 0.75f, 0.8f, 0.8f, 0.375f, 0.15f, 80.0f, 0.1f,
     SURFCLASS_OTHER_e, 18, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 0},
    // 68
    {1.0f, 0.0f, 1.0f, 0.2f, 0.7f, 0.7f, 0.7f, 0.375f, 0.1f, 500.0f, 0.2f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 69
    {0.6f, 0.05f, 1.0f, 0.01f, 0.4f, 0.7f, 0.7f, 0.375f, 1.0f, 14.0f, 0.3f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 70
    {1.0f, 0.0f, 1.0f, 0.7f, 0.72f, 0.7f, 0.7f, 0.375f, 0.1f, 500.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 16, MATERIAL_UNUSED_8, 6, 0, 0},
    // 71
    {0.55f, 0.0f, 1.05f, 0.05f, 0.5f, 0.6f, 0.6f, 0.375f, 0.25f, 75.0f, 0.2f,
     SURFCLASS_OTHER_e, 10, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 72
    {0.4f, 0.0f, 0.4f, 0.2f, 0.7f, 0.7f, 0.7f, 0.375f, 0.1f, 500.0f, 0.2f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 0},
    // 73
    {0.6f, 0.05f, 1.0f, 0.01f, 0.4f, 0.7f, 0.7f, 0.375f, 2.0f, 14.0f, 0.3f,
     SURFCLASS_OFF_LIMITS_e, 0, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 74
    {1.0f, 0.0f, 1.0f, 0.3f, 0.85f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 75
    {1.0f, 0.0f, 1.0f, 0.25f, 0.4f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 76
    {0.3f, 0.0f, 1.0f, 0.007f, 0.1f, 0.7f, 0.7f, 0.375f, 3.5f, 1.0f, 0.2f,
     SURFCLASS_WATER_e, MATERIAL_SOUND_WATER, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 77
    {0.7f, 0.0f, 0.6f, 0.03f, 0.1f, 0.75f, 0.75f, 0.375f, 2.5f, 26.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 24, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 78
    {0.65f, 0.03f, 0.65f, 0.1f, 0.35f, 0.75f, 0.75f, 0.375f, 1.3f, 23.0f, 0.3f,
     SURFCLASS_OTHER_e, 0, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 79
    {0.75f, 0.0f, 0.75f, 0.75f, 0.65f, 0.65f, 0.65f, 0.375f, 0.1f, 100.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 24, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 80
    {1.0f, 0.0f, 1.0f, 0.7f, 0.65f, 0.7f, 0.7f, 0.375f, 0.15f, 350.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 15, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 6, 0, 0},
    // 81
    {1.0f, 0.0f, 1.0f, 0.2f, 0.65f, 0.7f, 0.7f, 0.375f, 0.15f, 350.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 20, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 82
    {0.9f, 0.0f, 1.0f, 0.1f, 0.35f, 0.7f, 0.7f, 0.375f, 0.1f, 100.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 24, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 83
    {0.9f, 0.0f, 1.0f, 0.1f, 0.35f, 0.7f, 0.7f, 0.375f, 0.1f, 100.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 24, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 84
    {0.85f, 0.0f, 1.0f, 0.19f, 0.35f, 0.65f, 0.65f, 0.375f, 0.05f, 150.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 85
    {1.0f, 0.0f, 1.0f, 0.25f, 0.4f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 29, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 86
    {1.0f, 0.0f, 1.0f, 0.2f, 0.65f, 0.7f, 0.7f, 0.375f, 0.15f, 350.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 87
    {0.8f, 0.0f, 1.0f, 0.23f, 0.6f, 0.68f, 0.68f, 0.375f, 0.1f, 400.0f, 0.2f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 88
    {0.85f, 0.0f, 1.0f, 0.19f, 0.35f, 0.65f, 0.65f, 0.375f, 0.05f, 150.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 89
    {0.65f, 0.05f, 0.65f, 0.04f, 0.35f, 0.75f, 0.75f, 0.375f, 1.3f, 23.0f, 0.3f,
     SURFCLASS_OTHER_e, 8, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 90: SURFACE_FLAGSTICK
    {1.0f, 0.0f, 1.0f, 0.1f, 0.4f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 23, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 4, 0},
    // 91
    {1.0f, 0.0f, 1.0f, 0.2f, 0.65f, 0.7f, 0.7f, 0.375f, 0.15f, 350.0f, 0.2f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 92
    {0.85f, 0.02f, 1.0f, 0.19f, 0.35f, 0.65f, 0.65f, 0.375f, 0.05f, 150.0f, 0.2f,
     SURFCLASS_OTHER_e, 24, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 93
    {0.7f, 0.03f, 0.6f, 0.03f, 0.1f, 0.75f, 0.75f, 0.375f, 2.5f, 26.0f, 0.4f,
     SURFCLASS_OTHER_e, 7, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 94
    {1.0f, 0.0f, 1.0f, 0.3f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OTHER_e, 15, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 95
    {0.9f, 0.0f, 1.0f, 0.2f, 0.2f, 0.7f, 0.7f, 0.375f, 0.1f, 150.0f, 0.0f,
     SURFCLASS_OFF_LIMITS_e, 21, MATERIAL_PENALTY | MATERIAL_UNUSED_8 | MATERIAL_TREE, 0, 0, 0},
    // 96
    {0.6f, 0.0f, 1.0f, -0.85f, 0.5f, 0.7f, 0.7f, 0.375f, 2.0f, 14.0f, 0.3f,
     SURFCLASS_OFF_LIMITS_e, 22, MATERIAL_PENALTY | MATERIAL_UNUSED_8 | MATERIAL_TREE, 0, 0, 0},
    // 97
    {0.6f, 0.0f, 1.0f, -0.95f, 0.5f, 0.7f, 0.7f, 0.375f, 2.0f, 100.0f, 0.3f,
     SURFCLASS_OFF_LIMITS_e, 22, MATERIAL_PENALTY | MATERIAL_UNUSED_8 | MATERIAL_TREE, 0, 0, 0},
    // 98: SURFACE_CUP
    {0.9f, 0.0f, 0.7f, 0.06f, 0.15f, 0.725f, 0.725f, 0.375f, 0.9f, 40.0f, 0.3f,
     SURFCLASS_CUP_e, 0, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8 | MATERIAL_NO_SHADOW, 0, 0, 0},
    // 99
    {0.6f, 0.0f, 1.0f, 0.03f, 0.5f, 0.7f, 0.7f, 0.375f, 2.0f, 14.0f, 0.3f,
     SURFCLASS_OFF_LIMITS_e, 19, MATERIAL_PENALTY | MATERIAL_UNUSED_8 | MATERIAL_TREE, 0, 0, 0},
    // 100
    {0.99f, 0.0f, 0.99f, 0.72f, 0.9f, 0.95f, 0.95f, 0.375f, 0.06f, 150.0f, 0.0f,
     13, 0, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 0},
    // 101
    {0.4f, 0.05f, 0.5f, 0.008f, 0.05f, 0.6f, 0.6f, 0.375f, 1.8f, 5.0f, 0.3f,
     14, 0, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 102
    {0.3f, 0.0f, 0.3f, 0.001f, 0.01f, 0.7f, 0.7f, 0.375f, 10.0f, 0.01f, 0.3f,
     SURFCLASS_WATER_e, MATERIAL_SOUND_WATER, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 103
    {0.4f, 0.0f, 0.4f, 0.69f, 0.7f, 0.7f, 0.7f, 0.375f, 0.1f, 500.0f, 0.0f,
     SURFCLASS_TREE_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 104: SURFACE_WATER_OOB
    {0.3f, 0.0f, 0.3f, 0.001f, 0.125f, 0.7f, 0.7f, 0.375f, 10.0f, 60.0f, 0.35f,
     SURFCLASS_WATER_OOB_e, MATERIAL_SOUND_WATER, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 3, 0, 0},
    // 105: SURFACE_CUP_BEVEL
    {0.9f, 0.0f, 0.7f, 0.06f, 0.7f, 0.725f, 0.725f, 0.375f, 0.05f, 40.0f, 0.3f,
     SURFCLASS_CUP_GREEN_e, 0, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8 | MATERIAL_NO_SHADOW_1, 0, 0, 0},
    // 106
    {0.75f, 0.0f, 0.75f, 0.69f, 0.65f, 0.65f, 0.65f, 0.375f, 0.1f, 100.0f, 0.0f,
     SURFCLASS_NOT_PLAYABLE_e, 16, MATERIAL_UNUSED_8, 6, 0, 0},
    // 107
    {0.92f, 0.0f, 0.7f, 0.064f, 0.15f, 0.725f, 0.725f, 0.375f, 0.9f, 40.0f, 0.3f,
     SURFCLASS_NOT_PLAYABLE_e, 8, MATERIAL_UNUSED_8, 0, 0, 2},
    // 108: SURFACE_OUT_OF_BOUNDS
    {0.3f, 0.0f, 0.3f, 0.001f, 0.01f, 0.7f, 0.7f, 0.375f, 10.0f, 0.01f, 0.2f,
     SURFCLASS_NOT_PLAYABLE_e, 0, MATERIAL_PENALTY | MATERIAL_UNUSED_8, 0, 0, 0},
    // 109: SURFACE_NO_GROUND
    {0.75f, 0.0f, 0.75f, 0.69f, 0.65f, 0.65f, 0.65f, 0.375f, 0.05f, 100.0f, 0.0f,
     SURFCLASS_OTHER_e, 0, MATERIAL_UNUSED_8, 0, 0, 0},
    // 110
    {1.0f, 0.0f, 1.0f, 0.25f, 0.7f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OTHER_e, 30, MATERIAL_UNUSED_8, 0, 0, 0},
    // 111
    {1.0f, 0.0f, 1.0f, 0.25f, 0.7f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OTHER_e, 31, MATERIAL_UNUSED_8, 0, 0, 0},
    // 112
    {1.0f, 0.0f, 1.0f, 0.25f, 0.7f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OTHER_e, 32, MATERIAL_UNUSED_8, 0, 0, 0},
    // 113
    {0.5f, 0.05f, 0.8f, 0.008f, 0.05f, 0.6f, 0.6f, 0.375f, 1.8f, 5.0f, 0.2f,
     SURFCLASS_SAND_e, 33, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 4, 0, 1},
    // 114
    {1.0f, 0.0f, 1.0f, 0.25f, 0.7f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OTHER_e, 34, MATERIAL_UNUSED_8, 0, 0, 0},
    // 115
    {1.0f, 0.0f, 1.0f, 0.25f, 0.7f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OTHER_e, 35, MATERIAL_UNUSED_8, 0, 0, 0},
    // 116
    {1.0f, 0.0f, 1.0f, 0.25f, 0.7f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OTHER_e, 36, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 117
    {1.0f, 0.0f, 1.0f, 0.25f, 0.7f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OTHER_e, 37, MATERIAL_UNUSED_8, 0, 0, 0},
    // 118
    {1.0f, 0.0f, 1.0f, 0.25f, 0.7f, 0.65f, 0.65f, 0.375f, 0.07f, 600.0f, 0.1f,
     SURFCLASS_OTHER_e, 38, MATERIAL_UNUSED_8, 0, 0, 0},
    // 119
    {0.99f, 0.01f, 0.95f, 0.068f, 0.25f, 0.7f, 0.7f, 0.375f, 0.3f, 60.0f, 0.22f,
     SURFCLASS_OTHER_e, 39, MATERIAL_UNUSED_8, 0, 0, 0},
    // 120
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 121
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 122
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 16, MATERIAL_UNUSED_8, 0, 0, 0},
    // 123
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 16, MATERIAL_UNUSED_8, 0, 0, 0},
    // 124
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 16, MATERIAL_UNUSED_8, 0, 0, 0},
    // 125
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 31, MATERIAL_UNUSED_8, 0, 0, 0},
    // 126
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 31, MATERIAL_UNUSED_8, 0, 0, 0},
    // 127
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 40, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 128
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 41, MATERIAL_UNUSED_8, 0, 0, 0},
    // 129
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 16, MATERIAL_UNUSED_8, 0, 0, 0},
    // 130
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 131
    {1.0f, 0.0f, 1.0f, 0.69f, 0.8f, 0.9f, 0.9f, 0.375f, 0.07f, 600.0f, 0.0f,
     SURFCLASS_CARTPATH_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 132
    {0.9f, 0.0f, 0.9f, 0.1f, 0.35f, 0.7f, 0.7f, 0.375f, 0.1f, 100.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 21, MATERIAL_UNUSED_8, 0, 0, 0},
    // 133: SURFACE_TARGET3_BULLSEYE
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 134: SURFACE_TARGET3_RING_1
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 135: SURFACE_TARGET3_RING_2
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 136: SURFACE_TARGET4_BULLSEYE
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 137: SURFACE_TARGET4_RING_1
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 138: SURFACE_TARGET4_RING_2
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 139: SURFACE_TARGET4_RING_3
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 140: SURFACE_TARGET5_BULLSEYE
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 141: SURFACE_TARGET5_RING_1
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 142: SURFACE_TARGET5_RING_2
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 143: SURFACE_TARGET5_RING_3
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 144: SURFACE_TARGET5_RING_4
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 145: SURFACE_ROUGH_KEEPS_ROW
    {0.92f, 0.03f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_ROUGH_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 146: SURFACE_SAND_KEEPS_ROW
    {0.9f, 0.0f, 0.7f, 0.064f, 0.15f, 0.725f, 0.725f, 0.375f, 0.9f, 40.0f, 0.3f,
     SURFCLASS_SAND_KEEPS_ROW_e, 18, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 6, 0, 1},
    // 147
    {0.4f, 0.02f, 0.4f, 0.69f, 0.7f, 0.7f, 0.7f, 0.375f, 0.1f, 500.0f, 0.0f,
     SURFCLASS_OTHER_e, 16, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8 | MATERIAL_NO_SHADOW_1, 6, 0, 0},
    // 148
    {1.0f, 0.0f, 1.0f, 0.69f, 0.65f, 0.7f, 0.7f, 0.375f, 0.15f, 350.0f, 0.0f,
     SURFCLASS_OFF_LIMITS_e, 16, MATERIAL_PENALTY | MATERIAL_UNUSED_8 | MATERIAL_NO_SHADOW_1, 6, 0, 0},
    // 149: SURFACE_CAMERA_PASSES
    {0.85f, 0.0f, 1.0f, 0.19f, 0.35f, 0.65f, 0.65f, 0.375f, 0.05f, 150.0f, 0.1f,
     SURFCLASS_OFF_LIMITS_e, 0,
     MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_4 | MATERIAL_UNUSED_8 | MATERIAL_COLLIDES_AS_OBJECT,
     0, 3, 0},
    // 150
    {0.99f, 0.01f, 0.95f, 0.068f, 0.25f, 0.7f, 0.7f, 0.375f, 0.3f, 60.0f, 0.22f,
     SURFCLASS_ROUGH_e, 14, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 151: SURFACE_ROUGH_OWN_LIE
    {0.8f, 0.05f, 0.7f, 0.062f, 0.15f, 0.725f, 0.725f, 0.375f, 0.9f, 40.0f, 0.3f,
     SURFCLASS_ROUGH_e, 8, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 152
    {0.7f, 0.04f, 0.8f, 0.008f, 0.05f, 0.6f, 0.6f, 0.375f, 1.0f, 5.0f, 0.3f,
     SURFCLASS_CARTPATH_e, 17, MATERIAL_UNUSED_8, 4, 0, 0},
    // 153
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 154
    {1.0f, 0.0f, 0.975f, 0.07f, 0.25f, 0.7f, 0.7f, 0.375f, 0.2f, 48.0f, 0.2f,
     SURFCLASS_GREEN_e, 11, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
    // 155: SURFACE_FAIRWAY_BONUS
    {0.99f, 0.01f, 0.95f, 0.068f, 0.25f, 0.7f, 0.7f, 0.375f, 0.3f, 60.0f, 0.22f,
     SURFCLASS_FAIRWAY_e, 14, MATERIAL_BALL_CAN_LIE | MATERIAL_UNUSED_8, 0, 0, 0},
};

const f32 gRealBallRadiusInches = 0.84f;
const f32 gRealBallRadiusInchesSquared = 0.7056f;

// The surface's number, its row in gSurfaceTypes; -1 for NULL or a pointer outside the table.
s32 MaterialTypes_getMaterialID(const TGD_MaterialInfo* material) {
    s32 nMaterialID;

    if (material == NULL) return -1;
    nMaterialID = ((const u8*)material - (const u8*)gSurfaceTypes) / sizeof(TGD_MaterialInfo);
    if (nMaterialID < 0 || nMaterialID >= NUM_SURFACE_TYPES) return -1;
    return nMaterialID;
}
