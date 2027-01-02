// Physics.c: the ball's physics. What a strike gives the ball (club, shot kind, power, lie), then its
// flight, bounce and roll in ticks of 1/60 s, the cup, the drop and the course's speed settings. A ball's
// position is in yards, its velocity in inches a tick and its spin in radians a tick.

#include "golfer.h"
#include "physics.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "dynobj.h"
#include "psmgr.h"

#define INCHES(x) ((x) / 36.0f)                  // inches to yards
#define FEET(x)   ((x) / 3.0f)                   // feet to yards
#define MPH(x)    ((x) * (1760.0f / 3600.0f))    // miles per hour to yards per second
#define MPH_TO_INCHES_A_TICK(x) ((x) / (60.0f * 60.0f) * 1760.0f * 3.0f * 12.0f / 60.0f)

#define BALL_RADIUS INCHES(0.924f)    // 1.1 x a real ball's (gRealBallRadiusInches)
#define TEE_HEIGHT  INCHES(1.0f)
#define REAL_BALL_RADIUS 0.84f        // a real ball's, in inches: the one that turns spin into speed
#define REAL_BALL_RADIUS_SQUARED 0.7056f
#define BALL_MASS        1.62f        // in ounces
#define BALL_INERTIA     (0.4f * BALL_MASS * REAL_BALL_RADIUS_SQUARED)   // a solid ball's
#define SLIDE_STOP_MASS  (BALL_MASS * 2.0f / 7.0f)   // x a slide's speed: the blow that leaves it rolling
#define AIR_FORCE_SCALE  0.000474568689f   // x a coefficient x speed squared: drag's or lift's acceleration
#define BARELY_MOVING    (BALL_GRAVITY / 600.0f)   // keeps a velocity from reaching 0 or turning round

#define SHOT_NUM_POWERS 11            // powers in a club's row of a distance table: 0.1 to 1.1
#define PUTT_NUM_POWERS 23            // powers in the putt table: 0 to 1.1

// Per shot kind (ShotType_t): what its strike, loft and spin differ by from the club's own.
const f32 gShotTypeSpeedScale[SHOT_TYPES_MAX_e] = {
    1.0f, 1.148f, 0.5f, 0.58f, 1.15f, 0.4f, 0.85f, 0.4f
};
const f32 gShotTypeLoft[SHOT_TYPES_MAX_e] = {
    0.0f, 0.0f, DEG(-4.0f), DEG(10.0f), DEG(-6.0f), DEG(17.0f), DEG(4.0f), DEG(26.0f)
};
const f32 gShotTypeSpinScale[SHOT_TYPES_MAX_e] = {
    1.0f, 1.0f, 1.0f, 1.0f, 1.5f, 0.01f, 1.0f, 1.0f
};

// Per stance (ShotStance_t): the degrees added to the loft.
const f32 gStanceLoft[STANCE_NUM_STANCES] = {
    DEG(-5.0f), 0.0f, DEG(5.0f)
};

// Per club: how hard it strikes the ball (Physics_CalcClubImpact).
const f32 gClubSpeed[CLUB_MAX_e] = {
    0.5049f, 0.4977f, 0.4927f, 0.4902f, 0.4873f, 0.4845f, 0.449f, 0.415f, 0.392f,  // drivers 1-6, 3/5/7 wood
    0.37f, 0.356f, 0.342f, 0.329f, 0.319f, 0.312f, 0.308f, 0.303f, 0.301f,         // irons 1-9
    0.311f, 0.3343f, 0.3297f, 0.3284f, 0.324f, 0.3302f, 0.337f,                    // PW AW GW SW LBW LW HLW
    0.0471f                                                                        // putter
};

// Per club: its loft.
const f32 gClubLoft[CLUB_MAX_e] = {
    DEG(6.0f),    // driver 1
    DEG(7.0f),    // driver 2
    DEG(8.0f),    // driver 3
    DEG(9.0f),    // driver 4
    DEG(9.5f),    // driver 5
    DEG(10.0f),   // driver 6
    DEG(9.75f),   // 3 wood
    DEG(11.5f),   // 5 wood
    DEG(15.0f),   // 7 wood
    DEG(16.25f),  // 1 iron
    DEG(17.84f),  // 2 iron
    DEG(19.46f),  // 3 iron
    DEG(21.3f),   // 4 iron
    DEG(23.3f),   // 5 iron
    DEG(25.9f),   // 6 iron
    DEG(28.7f),   // 7 iron
    DEG(31.75f),  // 8 iron
    DEG(34.75f),  // 9 iron
    DEG(39.25f),  // pitching wedge
    DEG(44.75f),  // approach wedge
    DEG(48.5f),   // gap wedge
    DEG(52.0f),   // sand wedge
    DEG(54.0f),   // low-bounce wedge
    DEG(57.0f),   // lob wedge
    DEG(60.0f),   // high lob wedge
    0.0f          // putter
};

// Per club: its step down the bag from the drivers, for what changes with the club's length.
const s32 gClubStep[CLUB_MAX_e] = {
    0, 0, 0, 0, 0, 0, 1, 2, 3,     // drivers 1-6, 3/5/7 wood
    4, 5, 6, 7, 8, 9, 10, 11, 12,  // irons 1-9
    13, 13, 13, 14, 14, 15, 15,    // PW AW GW SW LBW LW HLW
    0                              // putter
};

// Per club: its loft and how hard it strikes the ball in a chip. Only the 5 iron to the wedges chip.
const f32 gChipLoft[CLUB_MAX_e] = {
    0.0f,         // driver 1
    0.0f,         // driver 2
    0.0f,         // driver 3
    0.0f,         // driver 4
    0.0f,         // driver 5
    0.0f,         // driver 6
    0.0f,         // 3 wood
    0.0f,         // 5 wood
    0.0f,         // 7 wood
    0.0f,         // 1 iron
    0.0f,         // 2 iron
    0.0f,         // 3 iron
    0.0f,         // 4 iron
    DEG(28.91f),  // 5 iron
    DEG(31.83f),  // 6 iron
    DEG(34.76f),  // 7 iron
    DEG(38.42f),  // 8 iron
    DEG(43.18f),  // 9 iron
    DEG(45.99f),  // pitching wedge
    DEG(46.16f),  // approach wedge
    DEG(46.22f),  // gap wedge
    DEG(50.34f),  // sand wedge
    DEG(50.34f),  // low-bounce wedge
    DEG(50.51f),  // lob wedge
    DEG(50.57f),  // high lob wedge
    0.0f          // putter
};
const f32 gChipSpeed[CLUB_MAX_e] = {
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,            // drivers 1-6, 3/5/7 wood
    0.0f, 0.0f, 0.0f, 0.0f, 0.169f, 0.175f, 0.182f, 0.193f, 0.211f,  // irons 1-9
    0.224f, 0.225f, 0.225f, 0.247f, 0.247f, 0.248f, 0.248f,          // PW AW GW SW LBW LW HLW
    0.0f                                                             // putter
};

// Per club: the share of the strike along the face that spins the ball.
const f32 gClubSpin[CLUB_MAX_e] = {
    0.87f, 0.87f, 0.87f, 0.87f, 0.87f, 0.87f, 0.85f, 0.825f, 0.8f,  // drivers 1-6, 3/5/7 wood
    0.84f, 0.76f, 0.69f, 0.63f, 0.58f, 0.54f, 0.5f, 0.46f, 0.43f,   // irons 1-9
    0.36f, 0.31f, 0.25f, 0.21f, 0.2f, 0.15f, 0.11f,                 // PW AW GW SW LBW LW HLW
    0.0f                                                            // putter
};

// How far a putt rolls, in yards, at power 0, 0.05 ... 1.1 on dry turf, and the scale for each wetness
// of the turf (gTurfSetting).
const f32 gPuttDistances[PUTT_NUM_POWERS] = {
    0.0f, 0.11f, 0.43f, 0.97f, 1.73f, 2.71f, 3.91f, 5.32f, 6.96f, 8.81f, 10.88f, 13.09f,
    15.59f, 18.3f, 21.24f, 24.39f, 27.77f, 31.35f, 35.16f, 39.19f, 43.43f, 47.75f, 52.42f
};
const f32 gPuttDistanceScale[TURF_NUM_SETTINGS] = {
    0.606f, 0.65f, 1.0f, 1.3f, 1.82f
};

// How far each club but the putter sends the ball, bounce and roll included, in yards, at power 0.1, 0.2
// ... 1.1: one table per shot kind (Physics_GetShotTableAndSurfaceID).
const f32 gDriveDistances[CLUB_PUTTER_e][SHOT_NUM_POWERS] = {
    {15.1f, 46.1f, 78.9f, 112.2f, 147.3f, 184.1f, 220.9f, 254.3f, 283.7f, 309.7f, 333.5f},  // driver 1
    {14.8f, 45.6f, 78.7f, 112.7f, 148.6f, 186.0f, 221.8f, 254.6f, 282.7f, 307.8f, 331.4f},  // driver 2
    {14.6f, 45.3f, 78.7f, 113.1f, 149.7f, 187.5f, 222.8f, 254.0f, 281.1f, 305.9f, 329.5f},  // driver 3
    {14.4f, 45.3f, 79.0f, 114.3f, 151.6f, 189.3f, 223.5f, 253.5f, 279.6f, 304.1f, 327.7f},  // driver 4
    {14.3f, 45.0f, 78.7f, 114.3f, 151.6f, 188.8f, 222.7f, 251.9f, 277.9f, 302.1f, 325.8f},  // driver 5
    {14.2f, 44.6f, 78.4f, 114.2f, 151.4f, 188.5f, 221.8f, 250.3f, 276.0f, 299.8f, 324.3f},  // driver 6
    {12.4f, 39.8f, 70.7f, 103.2f, 137.0f, 171.9f, 204.8f, 233.9f, 259.7f, 282.9f, 305.0f},  // 3 wood
    {10.7f, 35.5f, 63.9f, 94.6f, 126.3f, 158.5f, 189.3f, 216.9f, 241.1f, 263.2f, 283.9f},  // 5 wood
    {9.6f, 32.1f, 59.4f, 88.6f, 119.0f, 149.0f, 177.0f, 201.7f, 223.4f, 243.7f, 263.2f},  // 7 wood
    {8.5f, 29.0f, 54.5f, 81.9f, 110.4f, 138.9f, 165.4f, 188.8f, 209.3f, 228.5f, 246.3f},  // 1 iron
    {7.9f, 26.9f, 51.2f, 77.2f, 104.4f, 131.4f, 157.0f, 179.7f, 200.1f, 218.6f, 236.1f},  // 2 iron
    {7.3f, 24.7f, 47.6f, 72.4f, 98.2f, 123.8f, 148.3f, 170.4f, 190.2f, 208.4f, 225.6f},  // 3 iron
    {6.7f, 22.6f, 44.2f, 67.5f, 92.0f, 116.3f, 139.6f, 161.0f, 180.2f, 198.1f, 214.9f},  // 4 iron
    {6.1f, 20.8f, 41.0f, 63.3f, 86.5f, 109.7f, 131.9f, 152.5f, 171.3f, 188.6f, 204.6f},  // 5 iron
    {5.7f, 19.2f, 38.1f, 59.2f, 81.2f, 103.1f, 124.2f, 144.0f, 161.9f, 178.8f, 193.9f},  // 6 iron
    {5.2f, 17.8f, 35.4f, 55.5f, 76.4f, 97.3f, 117.2f, 135.8f, 153.3f, 169.5f, 183.8f},  // 7 iron
    {4.8f, 16.2f, 32.2f, 50.9f, 70.4f, 90.0f, 108.9f, 126.6f, 143.3f, 158.4f, 172.0f},  // 8 iron
    {4.3f, 14.6f, 29.5f, 46.9f, 65.2f, 83.7f, 101.3f, 118.3f, 134.4f, 148.7f, 161.5f},  // 9 iron
    {4.0f, 13.5f, 27.3f, 43.4f, 60.7f, 78.1f, 95.0f, 111.4f, 126.4f, 140.0f, 151.8f},  // pitching wedge
    {3.6f, 12.5f, 25.4f, 40.5f, 56.6f, 72.9f, 89.2f, 104.1f, 117.9f, 130.1f, 139.8f},  // approach wedge
    {2.9f, 10.4f, 21.3f, 34.3f, 48.6f, 63.3f, 78.5f, 92.9f, 106.9f, 120.0f, 131.6f},  // gap wedge
    {2.4f, 8.7f, 17.7f, 29.3f, 41.8f, 55.2f, 69.3f, 83.0f, 96.5f, 109.9f, 122.4f},  // sand wedge
    {2.1f, 7.6f, 15.6f, 25.9f, 37.2f, 49.5f, 62.0f, 75.1f, 87.6f, 100.1f, 111.8f},  // low-bounce wedge
    {1.8f, 6.5f, 13.6f, 22.7f, 32.9f, 43.8f, 55.3f, 67.1f, 78.8f, 90.0f, 100.9f},  // lob wedge
    {1.5f, 5.6f, 11.7f, 19.3f, 28.5f, 38.4f, 48.6f, 59.1f, 69.9f, 80.1f, 90.0f}    // high lob wedge
};

// Only the 5 iron to the wedges chip.
const f32 gChipDistances[CLUB_PUTTER_e][SHOT_NUM_POWERS] = {
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // driver 1
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // driver 2
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // driver 3
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // driver 4
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // driver 5
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // driver 6
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // 3 wood
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // 5 wood
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // 7 wood
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // 1 iron
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // 2 iron
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // 3 iron
    {-0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f, -0.0f},  // 4 iron
    {0.8f, 3.1f, 6.2f, 8.5f, 10.9f, 14.2f, 17.3f, 21.1f, 25.3f, 29.7f, 34.3f},  // 5 iron
    {0.8f, 3.0f, 6.0f, 8.4f, 11.1f, 14.1f, 17.6f, 21.3f, 25.4f, 29.7f, 34.4f},  // 6 iron
    {0.8f, 2.9f, 6.3f, 8.7f, 11.0f, 14.3f, 17.3f, 21.5f, 25.5f, 29.8f, 34.3f},  // 7 iron
    {0.7f, 2.8f, 6.0f, 8.7f, 11.1f, 13.9f, 17.6f, 21.3f, 25.7f, 29.8f, 34.2f},  // 8 iron
    {0.7f, 2.7f, 5.7f, 8.4f, 11.1f, 14.1f, 17.6f, 21.7f, 25.6f, 29.8f, 34.3f},  // 9 iron
    {0.7f, 2.6f, 5.5f, 8.6f, 11.3f, 14.2f, 17.7f, 21.4f, 25.8f, 29.7f, 34.5f},  // pitching wedge
    {0.7f, 2.6f, 5.5f, 8.6f, 11.2f, 14.1f, 17.7f, 21.5f, 25.8f, 29.8f, 34.5f},  // approach wedge
    {0.7f, 2.6f, 5.5f, 8.5f, 11.3f, 14.1f, 17.7f, 21.4f, 25.8f, 29.7f, 34.5f},  // gap wedge
    {0.7f, 2.5f, 5.2f, 7.9f, 11.2f, 14.4f, 17.4f, 21.4f, 25.4f, 29.8f, 34.0f},  // sand wedge
    {0.7f, 2.5f, 5.2f, 8.0f, 11.2f, 14.4f, 17.4f, 21.4f, 25.4f, 29.8f, 34.0f},  // low-bounce wedge
    {0.6f, 2.4f, 5.1f, 7.9f, 11.2f, 14.4f, 17.4f, 21.4f, 25.4f, 29.9f, 34.0f},  // lob wedge
    {0.6f, 2.4f, 5.1f, 7.9f, 11.1f, 14.4f, 17.4f, 21.4f, 25.3f, 29.8f, 34.1f}   // high lob wedge
};

const f32 gPitchDistances[CLUB_PUTTER_e][SHOT_NUM_POWERS] = {
    {4.5f, 15.2f, 30.7f, 48.2f, 66.6f, 85.9f, 105.6f, 125.4f, 144.8f, 163.0f, 179.7f},  // driver 1
    {4.3f, 14.7f, 29.7f, 47.1f, 65.1f, 84.0f, 103.4f, 122.7f, 141.6f, 159.3f, 175.5f},  // driver 2
    {4.3f, 14.4f, 29.0f, 45.9f, 63.9f, 82.5f, 101.6f, 120.6f, 139.0f, 156.2f, 171.9f},  // driver 3
    {4.2f, 14.1f, 28.6f, 45.3f, 63.1f, 81.5f, 100.5f, 119.1f, 137.2f, 153.9f, 169.1f},  // driver 4
    {4.1f, 13.9f, 28.1f, 44.7f, 62.4f, 80.6f, 99.3f, 117.7f, 135.6f, 152.1f, 167.1f},  // driver 5
    {4.0f, 13.5f, 27.7f, 44.1f, 61.6f, 79.7f, 98.2f, 116.5f, 133.9f, 150.2f, 164.9f},  // driver 6
    {3.6f, 11.9f, 24.4f, 39.3f, 55.3f, 71.8f, 88.8f, 106.0f, 122.9f, 138.8f, 153.8f},  // 3 wood
    {3.1f, 10.1f, 20.8f, 34.0f, 48.3f, 63.2f, 78.6f, 94.2f, 109.7f, 124.5f, 138.6f},  // 5 wood
    {2.6f, 8.7f, 17.9f, 29.3f, 42.2f, 55.7f, 69.8f, 83.8f, 97.8f, 111.4f, 124.1f},  // 7 wood
    {2.2f, 7.7f, 15.9f, 26.1f, 37.7f, 50.2f, 63.0f, 76.0f, 89.1f, 101.6f, 113.7f},  // 1 iron
    {2.0f, 7.0f, 14.2f, 23.6f, 34.4f, 46.1f, 58.1f, 70.3f, 82.6f, 94.5f, 106.2f},  // 2 iron
    {1.8f, 6.3f, 12.8f, 21.3f, 31.2f, 41.8f, 53.2f, 64.6f, 76.0f, 87.4f, 98.6f},  // 3 iron
    {1.6f, 5.7f, 11.5f, 19.2f, 28.0f, 37.8f, 48.2f, 58.8f, 69.5f, 80.3f, 90.9f},  // 4 iron
    {1.4f, 5.1f, 10.3f, 17.3f, 25.3f, 34.3f, 43.8f, 53.7f, 63.8f, 73.9f, 83.8f},  // 5 iron
    {1.2f, 4.6f, 9.2f, 15.3f, 22.7f, 30.8f, 39.5f, 48.7f, 58.0f, 67.3f, 76.5f},  // 6 iron
    {1.1f, 4.1f, 8.4f, 13.7f, 20.5f, 27.8f, 35.7f, 44.0f, 52.6f, 61.3f, 69.8f},  // 7 iron
    {0.9f, 3.5f, 7.3f, 12.1f, 17.9f, 24.5f, 31.5f, 39.0f, 46.8f, 54.6f, 62.6f},  // 8 iron
    {0.8f, 3.0f, 6.4f, 10.6f, 15.6f, 21.7f, 28.0f, 34.7f, 41.7f, 48.9f, 56.1f},  // 9 iron
    {1.0f, 3.8f, 8.1f, 13.5f, 20.0f, 27.2f, 34.8f, 42.8f, 51.0f, 59.2f, 67.5f},  // pitching wedge
    {0.7f, 2.6f, 5.6f, 9.5f, 14.2f, 19.3f, 25.4f, 31.5f, 37.9f, 44.4f, 50.9f},  // approach wedge
    {0.5f, 2.1f, 4.4f, 7.5f, 11.3f, 15.5f, 20.2f, 25.7f, 31.2f, 36.9f, 42.6f},  // gap wedge
    {0.4f, 1.6f, 3.4f, 5.8f, 8.8f, 12.3f, 16.1f, 20.2f, 25.1f, 29.9f, 34.9f},  // sand wedge
    {0.2f, 0.9f, 2.0f, 3.4f, 5.1f, 7.2f, 9.5f, 12.1f, 15.0f, 18.0f, 21.2f},  // low-bounce wedge
    {0.2f, 0.7f, 1.5f, 2.6f, 4.0f, 5.7f, 7.6f, 9.6f, 11.9f, 14.3f, 17.1f},  // lob wedge
    {0.1f, 0.5f, 1.2f, 2.1f, 3.1f, 4.4f, 5.9f, 7.5f, 9.3f, 11.3f, 13.3f}  // high lob wedge
};

const f32 gPunchDistances[CLUB_PUTTER_e][SHOT_NUM_POWERS] = {
    {14.4f, 42.7f, 70.3f, 94.6f, 116.7f, 136.8f, 155.7f, 173.8f, 192.0f, 210.1f, 230.4f},  // driver 1
    {14.2f, 42.5f, 70.7f, 96.1f, 120.2f, 144.2f, 169.4f, 197.8f, 228.2f, 258.6f, 286.6f},  // driver 2
    {14.1f, 42.5f, 71.5f, 98.4f, 124.8f, 152.3f, 182.8f, 215.7f, 248.0f, 278.0f, 304.8f},  // driver 3
    {14.1f, 42.8f, 72.5f, 100.9f, 129.9f, 161.2f, 195.4f, 230.3f, 262.5f, 291.6f, 317.2f},  // driver 4
    {14.0f, 42.8f, 72.7f, 101.8f, 131.8f, 164.4f, 199.7f, 235.1f, 266.9f, 295.2f, 320.7f},  // driver 5
    {14.0f, 42.7f, 72.7f, 102.7f, 133.6f, 167.5f, 203.7f, 238.5f, 270.3f, 297.9f, 322.6f},  // driver 6
    {11.6f, 36.7f, 63.1f, 88.9f, 114.3f, 140.7f, 169.2f, 200.0f, 230.8f, 260.0f, 286.4f},  // 3 wood
    {9.6f, 31.7f, 56.0f, 80.5f, 104.5f, 129.2f, 155.9f, 184.5f, 213.5f, 241.4f, 267.2f},  // 5 wood
    {8.4f, 28.2f, 51.3f, 75.6f, 100.2f, 126.2f, 153.5f, 182.0f, 209.7f, 235.0f, 257.6f},  // 7 wood
    {7.1f, 24.3f, 45.4f, 67.4f, 89.9f, 113.3f, 138.2f, 164.3f, 190.5f, 214.9f, 237.2f},  // 1 iron
    {6.3f, 21.4f, 40.9f, 61.4f, 82.4f, 104.0f, 126.8f, 150.8f, 174.9f, 198.5f, 220.4f},  // 2 iron
    {5.5f, 18.6f, 36.3f, 55.0f, 74.6f, 94.8f, 115.6f, 137.1f, 159.3f, 181.4f, 202.4f},  // 3 iron
    {4.7f, 16.0f, 32.0f, 49.2f, 67.0f, 85.8f, 104.7f, 124.5f, 144.7f, 165.1f, 184.8f},  // 4 iron
    {4.1f, 13.9f, 28.1f, 44.0f, 60.4f, 77.7f, 95.4f, 113.5f, 132.1f, 150.8f, 169.2f},  // 5 iron
    {3.6f, 12.0f, 24.7f, 39.5f, 54.9f, 70.7f, 87.3f, 104.2f, 121.5f, 138.8f, 156.0f},  // 6 iron
    {3.2f, 10.6f, 21.9f, 35.5f, 49.9f, 64.8f, 80.3f, 96.0f, 112.2f, 128.4f, 144.5f},  // 7 iron
    {2.8f, 9.2f, 19.0f, 31.0f, 44.2f, 58.0f, 72.1f, 86.7f, 101.5f, 116.5f, 131.1f},  // 8 iron
    {2.4f, 8.0f, 16.6f, 27.4f, 39.5f, 52.2f, 65.2f, 78.6f, 92.3f, 106.2f, 119.8f},  // 9 iron
    {2.3f, 7.7f, 15.9f, 26.2f, 37.9f, 50.4f, 63.2f, 76.3f, 89.6f, 102.9f, 116.0f},  // pitching wedge
    {2.5f, 8.7f, 17.8f, 29.2f, 42.0f, 55.6f, 69.5f, 83.6f, 97.5f, 111.0f, 124.3f},  // approach wedge
    {2.2f, 7.7f, 15.8f, 25.8f, 37.4f, 49.8f, 62.6f, 75.5f, 88.5f, 101.3f, 113.7f},  // gap wedge
    {1.8f, 6.5f, 13.1f, 21.9f, 31.7f, 42.6f, 54.0f, 65.7f, 77.4f, 89.0f, 100.4f},  // sand wedge
    {1.6f, 5.9f, 11.9f, 19.8f, 28.9f, 38.8f, 49.4f, 60.4f, 71.4f, 82.2f, 93.1f},  // low-bounce wedge
    {1.4f, 5.3f, 10.7f, 17.9f, 26.2f, 35.2f, 45.0f, 55.1f, 65.4f, 75.8f, 86.2f},  // lob wedge
    {1.3f, 5.0f, 10.3f, 16.9f, 25.2f, 34.0f, 43.4f, 53.2f, 63.3f, 73.5f, 83.6f}  // high lob wedge
};

const f32 gFlopDistances[CLUB_PUTTER_e][SHOT_NUM_POWERS] = {
    {1.3f, 4.6f, 9.3f, 15.5f, 22.7f, 30.8f, 39.4f, 48.1f, 56.8f, 65.7f, 74.3f},  // driver 1
    {1.3f, 4.6f, 9.3f, 15.6f, 22.8f, 30.9f, 39.5f, 48.3f, 57.1f, 65.9f, 74.7f},  // driver 2
    {1.3f, 4.7f, 9.4f, 15.7f, 22.9f, 31.0f, 39.6f, 48.5f, 57.3f, 66.1f, 74.9f},  // driver 3
    {1.3f, 4.7f, 9.4f, 15.7f, 23.0f, 31.1f, 39.7f, 48.5f, 57.5f, 66.4f, 75.1f},  // driver 4
    {1.3f, 4.7f, 9.4f, 15.8f, 23.0f, 31.2f, 39.7f, 48.5f, 57.6f, 66.4f, 75.2f},  // driver 5
    {1.3f, 4.7f, 9.5f, 15.8f, 23.0f, 31.2f, 39.8f, 48.6f, 57.6f, 66.5f, 75.3f},  // driver 6
    {1.3f, 4.7f, 9.5f, 15.8f, 23.0f, 31.2f, 39.7f, 48.6f, 57.6f, 66.5f, 75.3f},  // 3 wood
    {1.3f, 4.7f, 9.5f, 15.8f, 23.1f, 31.1f, 39.8f, 48.7f, 57.6f, 66.5f, 75.4f},  // 5 wood
    {1.2f, 4.6f, 9.5f, 15.5f, 23.0f, 30.9f, 39.5f, 48.4f, 57.3f, 66.3f, 75.2f},  // 7 wood
    {1.2f, 4.6f, 9.4f, 15.4f, 22.9f, 30.8f, 39.3f, 48.1f, 57.1f, 66.0f, 74.9f},  // 1 iron
    {1.2f, 4.5f, 9.3f, 15.3f, 22.7f, 30.6f, 39.0f, 47.7f, 56.6f, 65.5f, 74.4f},  // 2 iron
    {1.2f, 4.5f, 9.2f, 15.2f, 22.5f, 30.3f, 38.6f, 47.2f, 56.1f, 65.0f, 73.8f},  // 3 iron
    {1.2f, 4.4f, 9.1f, 14.9f, 22.1f, 29.8f, 38.1f, 46.7f, 55.4f, 64.2f, 73.1f},  // 4 iron
    {1.1f, 4.3f, 8.9f, 14.6f, 21.7f, 29.3f, 37.4f, 45.9f, 54.5f, 63.3f, 72.2f},  // 5 iron
    {1.1f, 4.1f, 8.6f, 14.3f, 21.3f, 28.9f, 37.2f, 46.0f, 55.0f, 64.4f, 74.0f},  // 6 iron
    {1.0f, 3.9f, 8.2f, 13.7f, 20.4f, 27.7f, 35.8f, 44.3f, 53.1f, 62.2f, 71.9f},  // 7 iron
    {1.0f, 3.6f, 7.6f, 12.8f, 18.9f, 26.2f, 33.9f, 42.0f, 50.6f, 59.4f, 68.6f},  // 8 iron
    {0.9f, 3.3f, 7.0f, 11.9f, 17.7f, 24.6f, 31.8f, 39.6f, 47.8f, 56.3f, 65.1f},  // 9 iron
    {0.8f, 2.9f, 6.1f, 10.4f, 15.7f, 21.5f, 28.4f, 35.5f, 43.0f, 50.9f, 59.1f},  // pitching wedge
    {0.6f, 2.4f, 5.0f, 8.7f, 13.0f, 18.2f, 23.9f, 30.1f, 36.7f, 43.6f, 50.6f},  // approach wedge
    {0.5f, 2.0f, 4.3f, 7.4f, 11.3f, 15.8f, 20.8f, 26.3f, 32.1f, 38.2f, 44.5f},  // gap wedge
    {0.4f, 1.7f, 3.6f, 6.3f, 9.6f, 13.5f, 17.9f, 22.6f, 27.7f, 33.2f, 38.8f},  // sand wedge
    {0.4f, 1.5f, 3.3f, 5.7f, 8.7f, 12.2f, 16.2f, 20.5f, 25.3f, 30.2f, 35.3f},  // low-bounce wedge
    {0.3f, 1.2f, 2.8f, 4.8f, 7.4f, 10.3f, 13.8f, 17.5f, 21.5f, 25.7f, 30.1f},  // lob wedge
    {0.3f, 1.0f, 2.3f, 3.9f, 6.1f, 8.6f, 11.4f, 14.5f, 17.9f, 21.4f, 25.0f}  // high lob wedge
};

const f32 gUnused1Distances[CLUB_PUTTER_e][SHOT_NUM_POWERS] = {
    {3.6f, 12.1f, 24.8f, 39.3f, 54.2f, 69.8f, 85.8f, 102.1f, 118.7f, 135.8f, 153.3f},  // driver 1
    {3.7f, 12.1f, 24.8f, 39.3f, 54.5f, 70.1f, 86.5f, 103.1f, 120.1f, 137.4f, 154.5f},  // driver 2
    {3.6f, 12.0f, 24.7f, 39.4f, 54.7f, 70.5f, 86.9f, 103.9f, 121.2f, 138.3f, 155.7f},  // driver 3
    {3.6f, 12.0f, 24.7f, 39.4f, 54.8f, 70.7f, 87.3f, 104.3f, 121.6f, 139.1f, 156.4f},  // driver 4
    {3.6f, 12.0f, 24.6f, 39.4f, 54.8f, 70.8f, 87.4f, 104.5f, 121.9f, 139.3f, 156.5f},  // driver 5
    {3.6f, 12.0f, 24.6f, 39.3f, 54.8f, 70.9f, 87.6f, 104.7f, 122.2f, 139.6f, 156.4f},  // driver 6
    {3.6f, 12.0f, 24.6f, 39.4f, 54.8f, 70.9f, 87.6f, 104.6f, 122.0f, 139.4f, 156.2f},  // 3 wood
    {3.6f, 11.9f, 24.4f, 39.1f, 54.7f, 70.9f, 87.7f, 104.8f, 122.1f, 139.2f, 155.7f},  // 5 wood
    {3.5f, 11.5f, 23.7f, 38.2f, 53.9f, 70.0f, 86.7f, 103.7f, 120.4f, 136.7f, 151.8f},  // 7 wood
    {3.4f, 11.4f, 23.4f, 37.8f, 53.3f, 69.5f, 86.0f, 102.7f, 119.2f, 134.9f, 149.6f},  // 1 iron
    {3.3f, 11.2f, 23.0f, 37.1f, 52.5f, 68.5f, 84.8f, 101.3f, 117.4f, 132.7f, 147.2f},  // 2 iron
    {3.3f, 10.9f, 22.4f, 36.3f, 51.6f, 67.3f, 83.4f, 99.5f, 115.2f, 130.4f, 144.4f},  // 3 iron
    {3.2f, 10.6f, 21.7f, 35.4f, 50.2f, 65.8f, 81.5f, 97.2f, 112.7f, 127.3f, 141.1f},  // 4 iron
    {3.1f, 10.2f, 21.0f, 34.1f, 48.7f, 63.7f, 79.1f, 94.5f, 109.4f, 123.7f, 137.0f},  // 5 iron
    {2.9f, 9.7f, 19.9f, 32.4f, 46.3f, 60.9f, 75.7f, 90.4f, 104.8f, 118.4f, 131.3f},  // 6 iron
    {2.6f, 9.1f, 18.6f, 30.3f, 43.5f, 57.3f, 71.5f, 85.5f, 99.2f, 112.1f, 124.7f},  // 7 iron
    {2.4f, 8.4f, 17.2f, 28.0f, 40.1f, 53.2f, 66.6f, 79.7f, 92.6f, 105.1f, 116.9f},  // 8 iron
    {2.1f, 7.6f, 15.5f, 25.6f, 36.9f, 48.9f, 61.3f, 73.8f, 85.9f, 97.9f, 109.4f},  // 9 iron
    {1.8f, 6.5f, 13.2f, 21.9f, 31.8f, 42.4f, 53.5f, 64.7f, 75.9f, 86.6f, 97.5f},  // pitching wedge
    {1.3f, 5.0f, 10.5f, 17.2f, 25.6f, 34.3f, 43.7f, 53.3f, 62.9f, 72.6f, 81.7f},  // approach wedge
    {1.1f, 4.1f, 8.7f, 14.4f, 21.5f, 29.1f, 37.3f, 45.8f, 54.6f, 63.4f, 72.4f},  // gap wedge
    {0.9f, 3.3f, 7.1f, 11.9f, 17.6f, 24.4f, 31.5f, 39.0f, 46.8f, 54.9f, 62.9f},  // sand wedge
    {0.8f, 2.9f, 6.2f, 10.6f, 15.7f, 21.4f, 28.2f, 35.0f, 42.2f, 49.6f, 56.9f},  // low-bounce wedge
    {0.6f, 2.4f, 5.1f, 8.6f, 12.9f, 17.8f, 23.5f, 29.3f, 35.5f, 41.8f, 48.4f},  // lob wedge
    {0.5f, 1.9f, 4.1f, 7.0f, 10.4f, 14.5f, 18.9f, 23.8f, 29.3f, 34.7f, 40.3f}  // high lob wedge
};

const f32 gUnused2Distances[CLUB_PUTTER_e][SHOT_NUM_POWERS] = {
    {1.5f, 5.4f, 11.0f, 18.4f, 26.8f, 36.3f, 46.2f, 56.4f, 66.7f, 76.8f, 86.4f},  // driver 1
    {1.4f, 5.3f, 10.7f, 18.0f, 26.2f, 35.3f, 45.1f, 55.1f, 65.1f, 75.0f, 84.4f},  // driver 2
    {1.4f, 5.1f, 10.5f, 17.5f, 25.5f, 34.4f, 44.0f, 53.7f, 63.5f, 73.1f, 82.3f},  // driver 3
    {1.3f, 5.0f, 10.2f, 17.0f, 24.8f, 33.5f, 42.7f, 52.3f, 61.8f, 71.2f, 80.4f},  // driver 4
    {1.3f, 5.0f, 10.0f, 16.7f, 24.5f, 33.0f, 42.2f, 51.5f, 61.0f, 70.3f, 79.2f},  // driver 5
    {1.3f, 4.9f, 9.9f, 16.3f, 24.2f, 32.6f, 41.6f, 50.9f, 60.2f, 69.3f, 78.3f},  // driver 6
    {1.3f, 4.9f, 9.9f, 16.6f, 24.3f, 32.8f, 41.9f, 51.2f, 60.6f, 69.9f, 78.9f},  // 3 wood
    {1.2f, 4.6f, 9.5f, 15.5f, 23.1f, 31.2f, 39.9f, 48.8f, 57.8f, 66.7f, 75.3f},  // 5 wood
    {1.1f, 4.1f, 8.4f, 13.9f, 20.6f, 27.9f, 35.7f, 43.8f, 52.0f, 60.2f, 68.1f},  // 7 wood
    {1.0f, 3.9f, 8.0f, 13.2f, 19.8f, 26.7f, 34.2f, 42.0f, 49.8f, 57.5f, 65.1f},  // 1 iron
    {0.9f, 3.6f, 7.5f, 12.5f, 18.6f, 25.2f, 32.4f, 39.8f, 47.3f, 54.9f, 62.2f},  // 2 iron
    {0.9f, 3.3f, 7.0f, 11.7f, 17.2f, 23.7f, 30.4f, 37.6f, 44.8f, 52.1f, 59.1f},  // 3 iron
    {0.8f, 3.0f, 6.5f, 10.8f, 15.9f, 22.0f, 28.3f, 35.0f, 41.8f, 48.7f, 55.6f},  // 4 iron
    {0.7f, 2.8f, 5.9f, 9.9f, 14.6f, 20.2f, 26.0f, 32.3f, 38.6f, 45.1f, 51.6f},  // 5 iron
    {0.6f, 2.4f, 5.1f, 8.7f, 12.8f, 17.6f, 23.1f, 28.6f, 34.5f, 40.4f, 46.2f},  // 6 iron
    {0.5f, 2.0f, 4.3f, 7.4f, 11.1f, 15.2f, 19.7f, 24.9f, 30.1f, 35.4f, 40.7f},  // 7 iron
    {0.4f, 1.7f, 3.6f, 6.1f, 9.2f, 12.7f, 16.6f, 20.8f, 25.5f, 30.2f, 34.9f},  // 8 iron
    {0.4f, 1.3f, 2.9f, 5.0f, 7.5f, 10.4f, 13.7f, 17.3f, 21.0f, 25.3f, 29.4f},  // 9 iron
    {0.2f, 0.9f, 2.1f, 3.6f, 5.4f, 7.6f, 10.0f, 12.6f, 15.4f, 18.6f, 21.7f},  // pitching wedge
    {0.2f, 0.6f, 1.3f, 2.2f, 3.4f, 4.8f, 6.3f, 8.1f, 10.0f, 12.0f, 14.2f},  // approach wedge
    {0.1f, 0.4f, 0.9f, 1.6f, 2.4f, 3.4f, 4.5f, 5.8f, 7.2f, 8.7f, 10.2f},  // gap wedge
    {0.1f, 0.3f, 0.6f, 1.1f, 1.7f, 2.4f, 3.2f, 4.1f, 5.1f, 6.2f, 7.4f},  // sand wedge
    {0.1f, 0.2f, 0.5f, 0.9f, 1.4f, 1.9f, 2.6f, 3.4f, 4.2f, 5.1f, 6.0f},  // low-bounce wedge
    {0.1f, 0.2f, 0.5f, 0.9f, 1.4f, 1.9f, 2.6f, 3.4f, 4.2f, 5.1f, 6.0f},  // lob wedge
    {0.1f, 0.2f, 0.5f, 0.9f, 1.4f, 1.9f, 2.6f, 3.4f, 4.2f, 5.1f, 6.0f}   // high lob wedge
};

// How fast each course setting makes the ground. The turf's wetness (gTurfSetting) counts on the green,
// the fringe and the fairway; the others each on their own surface class, and the green speed also on the
// backspin and side spin the player puts in, at the first bounce on any solid surface
// (Physics_ProcessCollision). Most formulas use 2 - the scale, so that faster ground has less friction.
const f32 gTurfSpeedScale[TURF_NUM_SETTINGS] = {
    0.6f, 0.8f, 1.0f, 1.2f, 1.4f
};
const f32 gGreenSpeedScale[GREEN_SPEED_NUM] = {
    1.0f, 1.1f, 1.2f
};
const f32 gFairwaySpeedScale[FAIRWAY_SPEED_NUM] = {
    1.0f, 1.1f, 1.2f
};
const f32 gRoughSpeedScale[ROUGH_LENGTH_NUM] = {
    1.3f, 1.0f, 0.7f
};

// The course settings, each an entry of its table above
s32 gTurfSetting = TURF_DRY;              // TURF_*: how wet the turf is
s32 gRoughSetting = ROUGH_LENGTH_MEDIUM;  // a ROUGH_LENGTHS_e

// Per player: where a ball out of play can be dropped (GoTerrainCollision.c, GameMode8.c). The last spot
// Ter_CheckForDropLocation calls a preferred lie, and the last it calls acceptable (Physics_Simulate,
// every step). A shot and a drop set both to the ball's own position, a new ball to the point its tee is
// put at (Physics_InitBall).
f32 gBallPreferredLieSpot[4][4];
f32 gBallDropSpot[4][4];

// The heights of the ground just below and just above the ball (Ter_GetEnclosingGroundHeight), kept for
// the rest of a tick
u8  gbBallGroundHeightsValid;
f32 gBallSupportingGroundHeight;
f32 gBallCoveringGroundHeight;

s32 gFairwaySetting;                      // a FAIRWAY_SPEEDS_e
s32 gGreenSpeedSetting;                   // a GREEN_SPEEDS_e
u8  gbNoRandomRolls;                      // the lie, tree and bounce rolls come out 0 (the lessons)
u8  gbSimFullCup;                         // a simulated ball gets the cup pull and the extra gravity near
                                          // the cup, as a real one does
u8  gbSimulating;                         // the ball being moved is a rehearsal (Physics_SetSimulating)

static void Physics_ForceBallInHole(PhysicsBall_t* pBall);
static void Physics_OutOfBounds(PhysicsBall_t* pBall, u8 sendEvent);
static u8   Physics_GetShotTableAndSurfaceID(int whichShot, int whichClub, u8 getBounceTable,
                                             const f32** shotEstimateTablePtr, s32* surfaceID);
static f32  Physics_GetFeetAngle_RightLeft(PhysicsBall_t* pBall, f32 shotAngle, f32* surfaceNormal);
static f32  Physics_GetFeetAngle_ForwardBackward(PhysicsBall_t* pBall, f32 shotAngle, f32* surfaceNormal);
static u8   Physics_GetShotData(PhysicsBall_t* pBall, int clubID, int shotTypeID, int stanceID,
                                f32 shotPowerPercent, f32 shotAngle, f32* clubFaceDirection,
                                f32* strokeDirection, f32* linearVelocity, f32* angularVelocity);
static void Physics_BallFlying(PhysicsBall_t* pBall, f32 deltaTime);
static void Physics_BallRollingandSlipping(PhysicsBall_t* pBall, f32 deltaTime);
static f32  Physics_HandleCollision(PhysicsBall_t* pBall, f32* surfaceNormal, TGD_MaterialInfo* pSurfaceInfo);
static u8   Physics_CheckObjectCollisions(PhysicsBall_t* pBall, f32 deltaTime);
static void Physics_SetLie(PhysicsBall_t* pBall, const TGD_MaterialInfo* pSurfaceInfo);
static u8   Physics_ProcessCollision(PhysicsBall_t* pBall, f32 deltaTime, f32* collisionLocation,
                                     f32* surfaceNormal, const TGD_MaterialInfo* pSurfaceInfo,
                                     TGD_ObjectInstanceInfo* pSurfaceObject, f32* percentBeforeBounce);
static u8   Physics_CheckAnimalHit(PhysicsBall_t* pBall, DynObj* pObj, f32* pHit, f32* pNormal);
static u8   Physics_CheckDynObjCollisions(PhysicsBall_t* pBall, f32 deltaTime);
static void Physics_FixBallHeight(PhysicsBall_t* pBall, f32 deltaTime, u8 ballStopped);
static void Physics_StopBall(PhysicsBall_t* pBall);
static u8   Physics_CheckTerrainCollisions(PhysicsBall_t* pBall, f32 deltaTime);
static f32  Physics_GetDistanceToCup(f32* pPos);
static void Physics_ApplySuperSucka(PhysicsBall_t* pBall, f32 deltaTime);
static void Physics_BallRolling(PhysicsBall_t* pBall, f32 deltaTime);
static f32  Physics_GetBallAltitude(PhysicsBall_t* pBall);
static void Physics_QuickSimulate(PhysicsBall_t* pBall, f32 deltaTime);
static void Physics_TimedSimulation_local(PhysicsBall_t* pBall, f32 totalTime, f32 timeInterval);
static f32  Rotate2(f32 x, f32 y, f32 sinAngle, f32 cosAngle);
static f32  Rotate1(f32 x, f32 y, f32 sinAngle, f32 cosAngle);
static void mySinCos(f32 angle, f32* theSin, f32* theCos);
static void LLMath_Add3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_DotMul3(const f32* A, const f32* B, f32* dest);
static void LLMath_Negate3(const f32* src, f32* dest);

// Whether a height from the ground lookups means there is no ground (TER_NO_GROUND).
static inline u8 Physics_IsNoGround(f32 fHeight) {
    return fHeight < TER_MIN_GROUND_HEIGHT;
}

static inline f32 Physics_Clamp(f32 fValue, f32 fMin, f32 fMax) {
    if (fValue < fMin) return fMin;
    if (fValue > fMax) return fMax;
    return fValue;
}

// The hole's pin
#define PIN(pBall) (&(pBall)->pTerrainData->pin[Game_CurrentPinSet()].x)

// The events for what a ball hit. A player's ball fires one for part of a tree, then the one for the
// flagstick, an object or the ground; a look-ahead ball (Player.estimatedBall) fires
// kEventID_EstimatedBallFirstBounce for its player on its first hit.
#define BALL_LANDING_EVENTS(pBall, pSurface, pObj)                                                       \
    if ((pBall)->playerID >= 0) {                                                                        \
        if ((pSurface)->flags & MATERIAL_TREE) {                                                         \
            EVENT_Trigger((pBall)->playerID, kEventID_CollisionTree, (pBall), !gbSimulating);            \
        }                                                                                                \
        if (MaterialTypes_getMaterialID(pSurface) == SURFACE_FLAGSTICK) {                                \
            EVENT_Trigger((pBall)->playerID, kEventID_CollisionPin, (pBall), !gbSimulating);             \
        } else if (pObj) {                                                                               \
            EVENT_Trigger((pBall)->playerID, kEventID_CollisionObject, (pBall), !gbSimulating);          \
        } else {                                                                                         \
            EVENT_Trigger((pBall)->playerID, kEventID_Collision, (pBall), !gbSimulating);                \
        }                                                                                                \
    } else if ((pBall)->collideCount == 0) {                                                             \
        int nOwner;                                                                                      \
        for (nOwner = 0; nOwner < NUM_PLAYER_SLOTS; nOwner++) {                                          \
            if ((pBall) == &PLAYER(nOwner)->estimatedBall) break;                                        \
        }                                                                                                \
        EVENT_Trigger(nOwner, kEventID_EstimatedBallFirstBounce, (pBall), 1);                            \
    }

// The ball drops in: puts it in the cup, 3 in below the pin, and stops it.
static void Physics_ForceBallInHole(PhysicsBall_t* pBall) {
    vec4flt_Copy3(PIN(pBall), pBall->location);
    pBall->location[0] += INCHES(0.5f);
    pBall->location[1] -= INCHES(3.0f);
    pBall->location[2] += INCHES(0.5f);
    pBall->bHoled = 1;
    Physics_StopBall(pBall);
}

// Takes the ball out of play (out of bounds, in water, or no ground to lie on). With sendEvent a player's
// ball fires kEventID_OutOfBounds. On the cup or its bevel the ball is holed instead.
static void Physics_OutOfBounds(PhysicsBall_t* pBall, u8 sendEvent) {
    if (pBall->surfaceID == SURFACE_CUP_BEVEL || pBall->surfaceID == SURFACE_CUP) {
        Physics_ForceBallInHole(pBall);
        return;
    }
    pBall->state = PHYSICS_BALLSTATE_BallOutOfBounds_e;
    pBall->lie   = LIE_OUT_OF_BOUNDS_e;
    if (sendEvent && pBall->playerID >= 0) {
        EVENT_Trigger(pBall->playerID, kEventID_OutOfBounds, pBall, !gbSimulating);
    }
}

// On while a ball is moved as a rehearsal or a look-ahead: a player's ball then fires its events with 0, not
// 1, the lie and the bounces are not random, and there is no cup pull unless Physics_SetSimFullCup is on.
void Physics_SetSimulating(u8 bOn) {
    gbSimulating = bOn;
}

// Gives a simulated ball the cup pull and the extra gravity near the cup that a real one gets: on for the
// look-ahead ball (GameMode.c) and while the CPU works out a tap-in (stateFunc.c).
void Physics_SetSimFullCup(u8 bOn) {
    gbSimFullCup = bOn;
}

// The power for a putt to roll targetDistance yards: the putt table scaled for the turf's wetness,
// interpolated. The green speed setting does not count. 1.1 for a distance beyond the table.
f32 Physics_EstimatePuttPower(f32 targetDistance) {
    int i;
    f32 weatherFactor = gPuttDistanceScale[gTurfSetting];
    f32 targetPower;
    for (i = 1; i < PUTT_NUM_POWERS; i++) {
        f32 maxDistance = weatherFactor * gPuttDistances[i];
        if (targetDistance <= maxDistance) {
            f32 minDistance = weatherFactor * gPuttDistances[i - 1];
            f32 fFraction = (targetDistance - minDistance) / (maxDistance - minDistance);
            targetPower = 0.05f * (i - 1);
            targetPower = 0.05f * fFraction + targetPower;
            return targetPower;
        }
    }
    targetPower = 1.1f;
    return targetPower;
}

static f32 Physics_OrderConstants1(f32 fValue) {   // fake match: never called, orders the float constants
    fValue = (fValue + 2.0f) * 0.5f + 20.0f;
    if (fValue < 0.1f) return 1.0f;
    return 0.0f;
}

// A club's row of the distance table for a shot kind, and in *surfaceID (unless NULL) the surface the
// table was measured on. 0 for a putt or the putter, which have no row. getBounceTable is not read.
static u8 Physics_GetShotTableAndSurfaceID(int whichShot, int whichClub, u8 getBounceTable,
                                           const f32** shotEstimateTablePtr, s32* surfaceID) {
    if (whichClub < 0 || whichClub >= CLUB_PUTTER_e) return 0;
    switch (whichShot) {
    case SHOT_TYPE_DRIVE_e:
        *shotEstimateTablePtr = gDriveDistances[whichClub];
        if (surfaceID != NULL) {
            *surfaceID = SURFACE_TEE;
        }
        break;
    case SHOT_TYPE_CHIP_e:
        *shotEstimateTablePtr = gChipDistances[whichClub];
        if (surfaceID != NULL) {
            *surfaceID = SURFACE_FAIRWAY;
        }
        break;
    case SHOT_TYPE_PITCH_e:
        *shotEstimateTablePtr = gPitchDistances[whichClub];
        if (surfaceID != NULL) {
            *surfaceID = SURFACE_TEE;
        }
        break;
    case SHOT_TYPE_PUNCH_e:
        *shotEstimateTablePtr = gPunchDistances[whichClub];
        if (surfaceID != NULL) {
            *surfaceID = SURFACE_TEE;
        }
        break;
    case SHOT_TYPE_FLOP_e:
        *shotEstimateTablePtr = gFlopDistances[whichClub];
        if (surfaceID != NULL) {
            *surfaceID = SURFACE_TEE;
        }
        break;
    case SHOT_TYPE_UNUSED1_e:
        *shotEstimateTablePtr = gUnused1Distances[whichClub];
        if (surfaceID != NULL) {
            *surfaceID = SURFACE_TEE;
        }
        break;
    case SHOT_TYPE_UNUSED2_e:
        *shotEstimateTablePtr = gUnused2Distances[whichClub];
        if (surfaceID != NULL) {
            *surfaceID = SURFACE_TEE;
        }
        break;
    default:
        return 0;
    }
    return 1;
}

// How far a club sends the ball at full power with a shot kind, bounce and roll included, in yards; 1 for a
// putt or the putter.
f32 Physics_EstimateShotDistance100(int whichShot, int whichClub) {
    const f32* shotEstimateTable;
    if (Physics_GetShotTableAndSurfaceID(whichShot, whichClub, 0, &shotEstimateTable, NULL)) {
        return shotEstimateTable[9];    // power 1.0
    }
    return 1.0f;
}

// The power for a shot to go targetDistance yards, roll included: the distance table's, interpolated, plus
// what the surface under the ball takes from the speed beyond what the table's own surface does (the
// fairway counts where there is no ground). 1.1 for a distance beyond the table, 1 for a putt or the
// putter, 0 without a ball.
f32 Physics_EstimateShotPower(PhysicsBall_t* pBall, f32 targetDistance, int whichShot, int whichClub) {
    s32          surfaceID;
    const TGD_MaterialInfo* pSurfaceInfo;
    const f32*   shotEstimateTable;
    f32          surfaceNormal[4];
    f32          tableAdjustedImpactScale, adjustedImpactScale, fFraction, targetPower;
    int          i;
    if (pBall == NULL) return 0.0f;
    if (!Physics_GetShotTableAndSurfaceID(whichShot, whichClub, 0, &shotEstimateTable, &surfaceID)) {
        return 1.0f;
    }
    tableAdjustedImpactScale = gSurfaceTypes[surfaceID].impactV;
    if (Physics_IsNoGround(Ter_GetSupportingGroundData(pBall->pTerrainData, pBall->location, &pSurfaceInfo,
                                                       surfaceNormal))
        || 0.375f != pSurfaceInfo->precession) {
        pSurfaceInfo = &gSurfaceTypes[SURFACE_FAIRWAY];
    }
    adjustedImpactScale = tableAdjustedImpactScale - pSurfaceInfo->impactV;
    for (i = 1; i < SHOT_NUM_POWERS + 1; i++) {
        if (targetDistance <= shotEstimateTable[i]) {
            f32 minDistance = shotEstimateTable[i - 1];
            f32 maxDistance = shotEstimateTable[i];
            fFraction = (targetDistance - minDistance) / (maxDistance - minDistance);
            targetPower = 0.1f * i;
            targetPower = 0.1f * fFraction + targetPower;
            targetPower += adjustedImpactScale;
            return targetPower;
        }
    }
    targetPower = 1.1f;
    return targetPower;
}

// The share of a shot's speed the ball's lie leaves it: the surface's impactV plus the lie's random
// quality. 1 without a ball or a surface.
f32 Physics_GetLiePowerPercentage(PhysicsBall_t* pBall) {
    if (pBall != NULL && pBall->surfaceID >= 0) {
        return pBall->lieModifier + gSurfaceTypes[pBall->surfaceID].impactV;
    }
    return 1.0f;
}

// The slope of the ground across the aim, in radians: negative when it rises to the right, no steeper
// than 44 degrees. pBall is not read.
static f32 Physics_GetFeetAngle_RightLeft(PhysicsBall_t* pBall, f32 shotAngle, f32* surfaceNormal) {
    f32 tempNormal[4];
    f32 tempSin, tempCos;
    f32 feetAngle;
    f32 epsilon;
    vec4flt_Copy3(surfaceNormal, tempNormal);
    mySinCos(shotAngle, &tempSin, &tempCos);
    RotateXY(&tempNormal[2], &tempNormal[0], tempSin, tempCos);
    epsilon = 0.000001f;
    if (tempNormal[1] < epsilon && tempNormal[1] > -epsilon) {
        if (tempNormal[0] < 0.0f) {
            feetAngle = DEG(-90.0f);
        } else {
            feetAngle = DEG(90.0f);
        }
    } else {
        feetAngle = -atan2f(tempNormal[0], tempNormal[1]);
    }
    if (feetAngle < DEG(-44.0f)) return DEG(-44.0f);
    if (feetAngle > DEG(44.0f)) return DEG(44.0f);
    return feetAngle;
}

// The slope of the ground along the aim, in radians: positive uphill, no steeper than 44 degrees. pBall
// is not read.
static f32 Physics_GetFeetAngle_ForwardBackward(PhysicsBall_t* pBall, f32 shotAngle, f32* surfaceNormal) {
    f32 tempNormal[4];
    f32 tempSin, tempCos;
    f32 feetAngle;
    f32 epsilon;
    vec4flt_Copy3(surfaceNormal, tempNormal);
    mySinCos(shotAngle, &tempSin, &tempCos);
    RotateXY(&tempNormal[2], &tempNormal[0], tempSin, tempCos);
    epsilon = 0.000001f;
    if (tempNormal[1] < epsilon && tempNormal[1] > -epsilon) {
        if (tempNormal[0] < 0.0f) {
            feetAngle = DEG(-90.0f);
        } else {
            feetAngle = DEG(90.0f);
        }
    } else {
        feetAngle = -atan2f(tempNormal[2], tempNormal[1]);
    }
    if (feetAngle < DEG(-44.0f)) return DEG(-44.0f);
    if (feetAngle > DEG(44.0f)) return DEG(44.0f);
    return feetAngle;
}

// How hard a club strikes the ball with a shot kind at full power, before the kind's own scale
// (gShotTypeSpeedScale). A punch takes off 0.01 for every step down the bag.
static inline void Physics_CalcClubImpact(int clubID, int shotTypeID, f32* clubImpact) {
    switch (shotTypeID) {
    case SHOT_TYPE_CHIP_e:
        *clubImpact = gChipSpeed[clubID];
        return;
    case SHOT_TYPE_FLOP_e:
        *clubImpact = 0.38f;
        return;
    case SHOT_TYPE_UNUSED1_e:
        *clubImpact = 0.3f;
        return;
    case SHOT_TYPE_UNUSED2_e:
        *clubImpact = 0.47f;
        return;
    case SHOT_TYPE_PITCH_e:
        switch (clubID) {
        case CLUB_PITCHINGWEDGE_e:
            *clubImpact = 0.386f;
            return;
        case CLUB_APPROACHWEDGE_e:
            *clubImpact = 0.373f;
            return;
        case CLUB_GAPWEDGE_e:
            *clubImpact = 0.372f;
            return;
        case CLUB_SANDWEDGE_e:
            *clubImpact = 0.37f;
            return;
        case CLUB_LOWBOUNCEWEDGE_e:
            *clubImpact = 0.299f;
            return;
        case CLUB_LOBWEDGE_e:
            *clubImpact = 0.299f;
            return;
        case CLUB_HIGHLOBWEDGE_e:
            *clubImpact = 0.299f;
            return;
        }
        // any other club pitches as hard as in a full swing
    default:
        *clubImpact = gClubSpeed[clubID];
        if (shotTypeID == SHOT_TYPE_PUNCH_e) {
            *clubImpact -= 0.01f * gClubStep[clubID];
        }
    }
}

// The strike: works out the ball's velocity and spin. clubFaceDirection is the way the face points and
// strokeDirection the way the club moves, both as if aiming along z; shotAngle turns the result to the
// aim. Returns 0, and no shot, when there is no ground under the ball.
// - A putt, or any shot with the putter, leaves along the stroke, flat on the ground and without spin.
// - Otherwise the face is tilted back by the club's loft, and the stroke splits into the part square to
//   the face, which drives the ball, and the part along it: a tenth of that moves the ball too, and the
//   rest spins it.
// - Uphill the shot is slower and the stroke tilts up with the slope; downhill changes nothing. A flop's
//   stroke goes up 42 degrees more. A sidehill lie tilts the face sideways, which sends the ball and its
//   spin off line, but not for the phantom or a shot marked perfect.
// - The lie sets how much of the speed and spin is left. Clubs further down the bag lose less speed to
//   it, and a chip from rough a tenth more.
static u8 Physics_GetShotData(PhysicsBall_t* pBall, int clubID, int shotTypeID, int stanceID,
                              f32 shotPowerPercent, f32 shotAngle, f32* clubFaceDirection,
                              f32* strokeDirection, f32* linearVelocity, f32* angularVelocity) {
    f32          surfaceNormal[4];
    f32          ClubStroke[4];
    f32          ClubFace[4];
    f32          Vn[4];
    f32          Vt[4];
    f32          Vf[4];
    f32          sinHeading, cosHeading;
    f32          fSinLoft, fCosLoft;
    f32          fSinUphill, fCosUphill;
    f32          sideHillSin, sideHillCos;
    const TGD_MaterialInfo* pSurfaceInfo;
    f32          shotVelocity, fUphillAngle, sideHillAngle, fMaxAngle, fLoft, adjustedImpactScale;
    f32          adjustedImpactSpinScale;
    int          nLie;

    if (Physics_IsNoGround(Ter_GetSupportingGroundData(pBall->pTerrainData, pBall->location, &pSurfaceInfo,
                                                       surfaceNormal))) {
        return 0;
    }
    if (0.375f != pSurfaceInfo->precession) {
        pSurfaceInfo = &gSurfaceTypes[SURFACE_FAIRWAY];
    }
    Physics_CalcClubImpact(clubID, shotTypeID, &shotVelocity);
    shotVelocity *= gShotTypeSpeedScale[shotTypeID];
    shotVelocity = shotPowerPercent * (8.333333f * shotVelocity);
    mySinCos(shotAngle, &sinHeading, &cosHeading);
    if (shotTypeID == SHOT_TYPE_PUTT_e || clubID == CLUB_PUTTER_e) {
        shotVelocity *= 7.2f;
        LLMath_Scale3(shotVelocity, strokeDirection, ClubStroke);
        RotateXY(&ClubStroke[0], &ClubStroke[2], sinHeading, cosHeading);
        LLMath_Normalize3(surfaceNormal, surfaceNormal);
        LLMath_AddScale3(ClubStroke, surfaceNormal, -LLMath_DotProduct3(ClubStroke, surfaceNormal),
                         linearVelocity);
        LLMath_Scale3(1.8f, linearVelocity, linearVelocity);
        angularVelocity[0] = 0.0f;
        angularVelocity[1] = 0.0f;
        angularVelocity[2] = 0.0f;
    } else {
        shotVelocity *= 12.833333f;
        vec4flt_Copy3(strokeDirection, ClubStroke);
        fUphillAngle = Physics_GetFeetAngle_ForwardBackward(pBall, shotAngle, surfaceNormal);
        if (fUphillAngle > 0.0f) {
            // the speed falls to nothing at this angle
            if (shotTypeID == SHOT_TYPE_PITCH_e) {
                fMaxAngle = 40.0f * fabsf(fUphillAngle) + (75.0f - 1.8f * gClubStep[clubID]);
            } else {
                fMaxAngle = 40.0f * fabsf(fUphillAngle) + (125.0f - 1.8f * gClubStep[clubID]);
            }
            fMaxAngle = DEG(1.0f) * fMaxAngle;
            shotVelocity *= (1.0f / fMaxAngle) * (fMaxAngle - fUphillAngle);
            mySinCos(fUphillAngle, &fSinUphill, &fCosUphill);
            RotateXY(&ClubStroke[2], &ClubStroke[1], fSinUphill, fCosUphill);
        }
        LLMath_Scale3(shotVelocity, ClubStroke, ClubStroke);
        if (shotTypeID == SHOT_TYPE_FLOP_e) {
            mySinCos(DEG(42.0f), &fSinLoft, &fCosLoft);
            RotateXY(&ClubStroke[2], &ClubStroke[1], fSinLoft, fCosLoft);
        }
        if (shotTypeID == SHOT_TYPE_CHIP_e) {
            fLoft = gChipLoft[clubID];
        } else {
            fLoft = gClubLoft[clubID];
        }
        fLoft += gShotTypeLoft[shotTypeID];
        if (shotTypeID == SHOT_TYPE_PUNCH_e) {
            fLoft -= DEG(0.8f) * gClubStep[clubID];
        }
        fLoft += gStanceLoft[stanceID];
        mySinCos(Physics_Clamp(fLoft, 0.0f, DEG(80.0f)), &fSinLoft, &fCosLoft);
        vec4flt_Copy3(clubFaceDirection, ClubFace);
        ClubFace[3] = 0.0f;
        RotateXY(&ClubFace[2], &ClubFace[1], fSinLoft, fCosLoft);
        if (pBall->playerID == PHANTOM_SLOT
            || (pBall->playerID >= 0 && pBall->playerID <= 3 && gPlayers[pBall->playerID].perfect)) {
            sideHillAngle = 0.0f;
        } else {
            sideHillAngle = Physics_GetFeetAngle_RightLeft(pBall, shotAngle, surfaceNormal);
            if (sideHillAngle) {
                if (sideHillAngle < DEG(-45.0f)) {
                    sideHillAngle = DEG(-45.0f);
                } else if (sideHillAngle > DEG(45.0f)) {
                    sideHillAngle = DEG(45.0f);
                }
                mySinCos(0.2f * sideHillAngle, &sideHillSin, &sideHillCos);
                RotateXY(&ClubFace[0], &ClubFace[1], sideHillSin, sideHillCos);
            }
        }
        LLMath_DotMul3(ClubStroke, ClubFace, Vn);
        LLMath_Subtract3(ClubStroke, Vn, Vt);
        LLMath_Scale3(1.0f - 0.9f, Vt, Vf);
        nLie = pBall->lie;
        switch (nLie) {
        case LIE_SAND_HIGH_e:
            adjustedImpactScale = 0.8f;
            adjustedImpactSpinScale = 0.9f;
            break;
        case LIE_SAND_MEDIUM_e:
            adjustedImpactScale = 0.7f;
            adjustedImpactSpinScale = 0.8f;
            break;
        case LIE_SAND_DEEP_e:
            adjustedImpactScale = 0.6f;
            adjustedImpactSpinScale = 0.7f;
            break;
        case LIE_ROUGH_HIGH_e:
            adjustedImpactScale = 0.9f;
            adjustedImpactSpinScale = 0.7f;
            break;
        case LIE_ROUGH_e:
            adjustedImpactScale = 0.8f;
            adjustedImpactSpinScale = 0.7f;
            break;
        default:
            adjustedImpactScale = pSurfaceInfo->impactV;
            adjustedImpactSpinScale = pSurfaceInfo->impactSpin;
            break;
        }
        adjustedImpactScale += pBall->lieModifier;
        adjustedImpactScale = 0.0125f * (1.0f - adjustedImpactScale) * gClubStep[clubID]
                              + adjustedImpactScale;
        if (shotTypeID == SHOT_TYPE_CHIP_e
            && (nLie == LIE_ROUGH_HIGH_e || nLie == LIE_ROUGH_e || nLie == LIE_THICK_ROUGH_e)) {
            adjustedImpactScale -= 0.1f;
        }
        LLMath_Add3(Vn, Vf, Vn);
        LLMath_Scale3(adjustedImpactScale, Vn, linearVelocity);
        adjustedImpactScale = gClubSpin[clubID] * gShotTypeSpinScale[shotTypeID];
        adjustedImpactScale *= 0.85f;
        adjustedImpactSpinScale = 1.1904762f * (adjustedImpactScale * adjustedImpactSpinScale);
        LLMath_Subtract3(Vt, Vf, Vt);
        if (sideHillAngle) {
            mySinCos(0.9f * sideHillAngle, &sideHillSin, &sideHillCos);
            RotateXY(&ClubFace[0], &ClubFace[1], sideHillSin, sideHillCos);
        }
        LLMath_CrossProduct3W0(Vt, ClubFace, angularVelocity);
        LLMath_Scale3(adjustedImpactSpinScale, angularVelocity, angularVelocity);
        RotateXY(&linearVelocity[0], &linearVelocity[2], sinHeading, cosHeading);
        RotateXY(&angularVelocity[0], &angularVelocity[2], sinHeading, cosHeading);
    }
    return 1;
}

// Throws the ball from a point along a direction at a speed given in miles per hour: it is in the air,
// with no spin, and counts as having landed already.
void Physics_ThrowBall(PhysicsBall_t* pBall, f32 speed, f32* direction, f32* initialLocation) {
    pBall->state = PHYSICS_BALLSTATE_BallFlying_e;
    LLMath_CopyVec(initialLocation, pBall->initialShotPosition);
    LLMath_CopyVec(initialLocation, pBall->location);
    LLMath_CopyVec(initialLocation, pBall->lastLocation);
    LLMath_Scale3(MPH(speed), direction, pBall->linearVelocity);
    pBall->angularVelocity[0] = 0.0f;
    pBall->angularVelocity[1] = 0.0f;
    pBall->angularVelocity[2] = 0.0f;
    pBall->angularVelocity[3] = 0.0f;
    pBall->fTicksWithoutGround = 0.0f;
    pBall->lastDistFromInitShotPos = 0.0f;
    pBall->timeSinceLastCheck = 0.0f;
    pBall->forwardSpinOverride = 0.0f;
    pBall->sideSpinOverride = 0.0f;
    pBall->solidCollideCount = 0;
    pBall->collideCount = 0;
    pBall->bGotFirstSandPos = 0;
    pBall->bLanded = 1;
    pBall->bSpinApplied = 1;
    pBall->bHitTopArc = 1;
}

// Strikes the ball: Physics_GetShotData turns the club, the kind of shot, the power, the aim, the stance
// and the two directions of the swing into its velocity and spin (when it cannot, the ball is out of
// bounds). A putt, or any shot with the putter, starts on the ground, skidding; the others start in the
// air. Players 0 to 3 get the spot as the last one where their ball could be dropped.
void Physics_ShotImpact(PhysicsBall_t* pBall, int clubID, int shotTypeID, int stanceID, f32 shotPowerPercent,
                        f32 shotAngle, f32* clubFaceDirection, f32* strokeDirection) {
    LLMath_CopyVec(pBall->location, pBall->initialShotPosition);
    pBall->fTicksWithoutGround = 0.0f;
    pBall->lastDistFromInitShotPos = 0.0f;
    pBall->timeSinceLastCheck = 0.0f;
    pBall->forwardSpinOverride = 0.0f;
    pBall->sideSpinOverride = 0.0f;
    pBall->solidCollideCount = 0;
    pBall->collideCount = 0;
    pBall->bGotFirstSandPos = 0;
    if (!Physics_GetShotData(pBall, clubID, shotTypeID, stanceID, shotPowerPercent, shotAngle,
                             clubFaceDirection, strokeDirection, pBall->linearVelocity,
                             pBall->angularVelocity)) {
        Physics_OutOfBounds(pBall, 1);
        return;
    }
    if (shotTypeID == SHOT_TYPE_PUTT_e || clubID == CLUB_PUTTER_e) {
        pBall->bLanded = 1;
        pBall->bSpinApplied = 1;
        pBall->bHitTopArc = 1;
        pBall->state = PHYSICS_BALLSTATE_BallRollingAndSlipping_e;
    } else {
        pBall->bLanded = 0;
        pBall->bSpinApplied = 0;
        pBall->bHitTopArc = 0;
        pBall->state = PHYSICS_BALLSTATE_BallFlying_e;
    }
    pBall->lieModifier = 0.0f;
    if (pBall->playerID >= 0 && pBall->playerID <= 3) {
        vec4flt_Copy3(pBall->location, gBallDropSpot[pBall->playerID]);
        vec4flt_Copy3(pBall->location, gBallPreferredLieSpot[pBall->playerID]);
    }
    if (pBall->playerID >= 0) {
        EVENT_Trigger(pBall->playerID, kEventID_HitBall, pBall, !gbSimulating);
    }
}

// Keeps the spin the player puts in during the flight, each way -1 to 1 (anything outside is ignored),
// for the first bounce (Physics_ProcessCollision).
void Physics_SetSpin(PhysicsBall_t* pBall, f32 sideSpin, f32 forwardSpin) {
    if (sideSpin < -1.0f || sideSpin > 1.0f || forwardSpin < -1.0f || forwardSpin > 1.0f) return;
    if (pBall == NULL) return;
    pBall->sideSpinOverride = 15.0f * sideSpin;
    pBall->forwardSpinOverride = 15.0f * forwardSpin;
}

// A drag or lift coefficient, from the ball's spin and its speed through the air: a fit with the constant
// fBase, and what the spin, the spin and speed together, and the speed add to it.
static inline f32 Physics_CalcAirCoefficient(f32 fBase, f32 fPerSpin, f32 fPerSpinSpeed, f32 fPerSpeed,
                                             f32 fSpin, f32 fSpeed) {
    return fBase + (fSpin * (fPerSpin + fPerSpinSpeed * fSpeed) + fPerSpeed * fSpeed);
}

// One tick in the air. The ball meets the air at its velocity less 0.65 of the wind (a CPU player's wind
// is held to 15 mph on each axis; below 25 ft it fades, to a quarter at the ground). Drag slows it, lift
// pushes it across its spin axis and its path, and gravity pulls it down: three times as hard close above
// the cup, so that it drops in, except in a rehearsal that leaves the cup out (Physics_SetSimFullCup).
// The spin fades by 0.3% a tick, faster against the wind.
static void Physics_BallFlying(PhysicsBall_t* pBall, f32 deltaTime) {
    f32 tWind[4];
    f32 Ve[4];   // the velocity through the air
    f32 Ad[4];   // drag's acceleration
    f32 Ld[4];   // the direction of the lift
    f32 Al[4];   // the lift's acceleration, then the whole of it
    f32 cupPosition[4];
    f32 drag, fSpeed2, fSpin, fSpeed, lift, fLen, fInto, fExtra, ballAltitude, fK, fX, fZ;

    Wind_GetPhysicsWindVelocity(tWind);
    if (PLR_IsAIPlayer(pBall->playerID)) {
        tWind[0] = Physics_Clamp(tWind[0], -15.0f, 15.0f);
        tWind[1] = Physics_Clamp(tWind[1], -15.0f, 15.0f);
        tWind[2] = Physics_Clamp(tWind[2], -15.0f, 15.0f);
    }
    if (pBall->altitude < FEET(25.0f)) {
        ballAltitude = pBall->altitude;
        if (ballAltitude < 0.0f) {
            ballAltitude = 0.0f;
        }
        LLMath_Scale3(0.75f * (ballAltitude / FEET(25.0f)) + 0.25f, tWind, tWind);
    }
    LLMath_AddScale3(pBall->linearVelocity, tWind, -MPH_TO_INCHES_A_TICK(0.65f), Ve);
    fSpeed2 = LLMath_LengthSquared3(Ve);
    fSpeed  = Math_Sqrt(fSpeed2);
    fSpin   = Math_Sqrt(LLMath_LengthSquared3(pBall->angularVelocity));
    if (fSpeed != 0.0f) {
        drag = -(fSpeed2 * (AIR_FORCE_SCALE
                            * Physics_CalcAirCoefficient(0.225790471f, 0.0168940704f, -0.000348685688f,
                                                         0.000780952396f, fSpin, fSpeed))
                 / fSpeed);
    } else {
        drag = 0.0f;
    }
    LLMath_Scale3(drag, Ve, Ad);
    lift = fSpeed2 * (AIR_FORCE_SCALE
                      * Physics_CalcAirCoefficient(0.0847342834f, 0.0407094695f, -0.000628289126f,
                                                   -0.000201047602f, fSpin, fSpeed));
    LLMath_CrossProduct3W0(pBall->angularVelocity, Ve, Ld);
    fLen = Math_Sqrt(LLMath_LengthSquared3(Ld));
    LLMath_Scale3(fLen != 0.0f ? lift / fLen : 0.0f, Ld, Al);
    LLMath_Add3(Ad, Al, Al);
    Al[1] -= BALL_GRAVITY;
    if (!gbSimulating || gbSimFullCup) {
        LLMath_CopyVec(PIN(pBall), cupPosition);
        cupPosition[1] += BALL_RADIUS;
        if (LLMath_DistanceBetween3(cupPosition, pBall->location) < INCHES(2.25f)) {
            Al[1] -= 2.0f * BALL_GRAVITY;
        }
    }
    LLMath_AddScale3(pBall->linearVelocity, Al, deltaTime, pBall->linearVelocity);
    if (!pBall->bHitTopArc && pBall->playerID >= 0 && pBall->linearVelocity[1] < 0.0f
        && pBall->linearVelocity[1] - deltaTime * Al[1] >= 0.0f) {
        pBall->bHitTopArc = 1;
        EVENT_Trigger(pBall->playerID, kEventID_TopOfArc, pBall, !gbSimulating);
    }
    fInto = tWind[0] * pBall->linearVelocity[0] + tWind[2] * pBall->linearVelocity[2];
    if (fInto < 0.0f) {
        fK = deltaTime * fInto / LLMath_LengthSquared3(pBall->linearVelocity);
        fX = fK * pBall->linearVelocity[0];
        fZ = fK * pBall->linearVelocity[2];
        fExtra = 0.3f * (f32)Math_Sqrt(fX * fX + fZ * fZ);
    } else {
        fExtra = 0.0f;
    }
    LLMath_Scale3(1.0f - deltaTime * (0.003f * (1.0f + fExtra)), pBall->angularVelocity,
                  pBall->angularVelocity);
}

// The player a ball belongs to, PHANTOM_SLOT for a ball with none.
static inline int Physics_GetBallOwner(PhysicsBall_t* pBall) {
    if (pBall->playerID >= 0) return pBall->playerID;
    return PHANTOM_SLOT;
}

// The ground under a rolling ball: its surface and its normal. With no ground below, ground up to about an
// inch above the ball counts. With none above either, a ball GM_IsBallOOB does not call out of bounds
// coasts on for up to two ticks as on flat ground (SURFACE_NO_GROUND). Otherwise it is out of bounds, and
// the answer is 0.
static u8 Physics_GetSurfaceInfo(PhysicsBall_t* pBall, const TGD_MaterialInfo** ppSurfaceInfo,
                                 f32* pSurfaceNormal) {
    const TGD_MaterialInfo* pSurfaceInfo;
    const TGD_MaterialInfo* pSurfaceInfo2;
    f32          surfaceNormal[4];
    f32          surfaceNormal2[4];
    f32          fAbove;
    int          nPlayer;
    Ter_GetEnclosingGroundData(pBall->pTerrainData, pBall->location, &gBallSupportingGroundHeight,
                               &pSurfaceInfo,
                               surfaceNormal, &gBallCoveringGroundHeight, &pSurfaceInfo2, surfaceNormal2);
    gbBallGroundHeightsValid = 1;
    if (Physics_IsNoGround(gBallSupportingGroundHeight)) {
        if (!Physics_IsNoGround(gBallCoveringGroundHeight)) {
            fAbove = gBallCoveringGroundHeight - pBall->location[1];
        }
        if (Physics_IsNoGround(gBallCoveringGroundHeight) || fAbove > 0.028f) {
            nPlayer = Physics_GetBallOwner(pBall);
            if (Physics_IsNoGround(gBallCoveringGroundHeight) && pBall->fTicksWithoutGround < 2.0f
                && !GM_IsBallOOB(nPlayer, pBall)) {
                if (pBall->surfaceID < 0 || pBall->surfaceID < NUM_SURFACE_TYPES) {
                    pBall->surfaceID = SURFACE_NO_GROUND;
                }
                pSurfaceInfo = &gSurfaceTypes[pBall->surfaceID];
                gBallSupportingGroundHeight = pBall->lastLocation[1] - BALL_RADIUS - INCHES(0.05f);
                pBall->fTicksWithoutGround += 1.0f;
                surfaceNormal[0] = 0.0f;
                surfaceNormal[1] = 1.0f;
                surfaceNormal[2] = 0.0f;
                surfaceNormal[3] = 0.0f;
                goto check;  // fake match: an if/else that skips the reset below compiles differently
            }
            Physics_OutOfBounds(pBall, 1);
            return 0;
        }
        pSurfaceInfo = pSurfaceInfo2;
        vec4flt_Copy3(surfaceNormal2, surfaceNormal);
    }
    pBall->fTicksWithoutGround = 0.0f;
check:
    if (0.375f != pSurfaceInfo->precession) {   // every row of gSurfaceTypes has 0.375: not one of them
        pSurfaceInfo = &gSurfaceTypes[SURFACE_FAIRWAY];
    }
    *ppSurfaceInfo = pSurfaceInfo;
    vec4flt_Copy3(surfaceNormal, pSurfaceNormal);
    return 1;
}

// One tick of a skid: a putt just struck, whose spin has not caught up with its speed. The ball follows the
// ground at its speed, a share of gravity (less where the surface's kinetic is high) pulls it down the
// slope, and friction spins it forward but does not slow it. Once its spin would roll it as fast as it
// moves, it rolls.
static void Physics_BallRollingandSlipping(PhysicsBall_t* pBall, f32 deltaTime) {
    f32          surfaceNormal[4];
    f32          Ac[4];   // gravity's acceleration along the ground
    f32          T[4];    // the velocity without its part into the ground
    f32          Nt[4];   // the direction of travel along the ground
    f32          Aa[4];   // the spin that friction adds
    const TGD_MaterialInfo* pSurfaceInfo;
    f32          fPull, fDot, fFriction;
    if (!Physics_GetSurfaceInfo(pBall, &pSurfaceInfo, surfaceNormal)) return;
    pBall->surfaceID = MaterialTypes_getMaterialID(pSurfaceInfo);
    LLMath_Normalize3(surfaceNormal, surfaceNormal);
    fPull = 1.0f - pSurfaceInfo->kinetic;
    if (pSurfaceInfo->lieID == SURFCLASS_GREEN_e) {
        fPull *= 2.0f - gGreenSpeedScale[gGreenSpeedSetting];
    }
    if (pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e) {
        fPull *= 2.0f - gFairwaySpeedScale[gFairwaySetting];
    }
    if (pSurfaceInfo->lieID == SURFCLASS_ROUGH_e) {
        fPull *= 2.0f - gRoughSpeedScale[gRoughSetting];
    }
    if (pSurfaceInfo->lieID == SURFCLASS_GREEN_e || pSurfaceInfo->lieID == SURFCLASS_FRINGE_e
        || pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e) {
        fPull *= 2.0f - gTurfSpeedScale[gTurfSetting];
    }
    fDot = -BALL_GRAVITY * surfaceNormal[1];
    Ac[0] = -(fPull * (surfaceNormal[0] * fDot));
    Ac[1] = fPull * (-BALL_GRAVITY - surfaceNormal[1] * fDot);
    Ac[2] = -(fPull * (surfaceNormal[2] * fDot));
    LLMath_AddScale3(pBall->linearVelocity, surfaceNormal,
                     -LLMath_DotProduct3(pBall->linearVelocity, surfaceNormal), T);
    LLMath_Normalize3(T, Nt);
    LLMath_Scale3(Math_Sqrt(LLMath_LengthSquared3(pBall->linearVelocity)), Nt, pBall->linearVelocity);
    fFriction = 1.5f * (pSurfaceInfo->transKinetic * (-BALL_GRAVITY * surfaceNormal[1]));
    if (pSurfaceInfo->lieID == SURFCLASS_GREEN_e) {
        fFriction *= 2.0f - gGreenSpeedScale[gGreenSpeedSetting];
    }
    if (pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e) {
        fFriction *= 2.0f - gFairwaySpeedScale[gFairwaySetting];
    }
    if (pSurfaceInfo->lieID == SURFCLASS_ROUGH_e) {
        fFriction *= 2.0f - gRoughSpeedScale[gRoughSetting];
    }
    if (pSurfaceInfo->lieID == SURFCLASS_GREEN_e || pSurfaceInfo->lieID == SURFCLASS_FRINGE_e
        || pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e) {
        fFriction *= 2.0f - gTurfSpeedScale[gTurfSetting];
    }
    fFriction = (2.5f / REAL_BALL_RADIUS) * fFriction;   // the spin it gives a solid ball
    LLMath_CrossProduct3W0(Nt, surfaceNormal, Aa);
    LLMath_Scale3(fFriction, Aa, Aa);
    LLMath_AddScale3(pBall->linearVelocity, Ac, deltaTime, pBall->linearVelocity);
    LLMath_AddScale3(pBall->angularVelocity, Aa, deltaTime, pBall->angularVelocity);
    deltaTime = Math_Sqrt(LLMath_LengthSquared3(pBall->linearVelocity));   // the tick is done: now the speed
    if (REAL_BALL_RADIUS * (f32)Math_Sqrt(LLMath_LengthSquared3(pBall->angularVelocity)) >= deltaTime) {
        pBall->state = PHYSICS_BALLSTATE_BallPureRolling_e;
    }
    if (pBall->playerID >= 0) {
        PsBallFx_TriggerTrail(pBall, pBall->playerID);
    }
}

// Turns a pair of the velocity's axes, and the same pair of the spin's, back by an angle.
static inline void Physics_TurnBack(f32* pVelA, f32* pVelB, f32* pSpinA, f32* pSpinB, f32 fAngle) {
    f32 fSin = sinf(-fAngle);
    f32 fCos = cosf(-fAngle);
    RotateXY(pVelA, pVelB, fSin, fCos);
    RotateXY(pSpinA, pSpinB, fSin, fCos);
}

// The ball hits a surface: gives it its velocity and spin after the bounce, and sets it rolling when
// little of the bounce is left. surfaceNormal comes back bent toward the ball by how far it sank in.
// The bounce is worked out with the bent normal turned straight up and the ball's slide at the point of
// contact turned onto z, then turned back. A negative restitution marks the parts of trees that a ball
// flies through, slowed. Returns the square of the speed into the surface.
static f32 Physics_HandleCollision(PhysicsBall_t* pBall, f32* surfaceNormal, TGD_MaterialInfo* pSurfaceInfo) {
    f32 bTemp[4];   // from the normal to the way back along the path; then the bent normal, turned
    f32 R[4];       // from the ball's center to the point of contact
    f32 Vc[4];      // the ball's velocity at that point
    f32 Vt[4];      // its part along the surface: the slide
    f32 Nt[4];      // the slide's direction
    f32 Pnt[4];     // the blow the ball gives; it takes the opposite
    f32 fRimX;
    f32 fRimZ;
    f32 fBent;
    f32 bankAngle;
    f32 fGroundSpeed;
    f32 soilFactor;
    f32 VMag;
    f32 NvMag;
    f32 surfaceFriction;
    f32 sinBankAngle;
    f32 fSlideZ;
    f32 PtMag;
    f32 sinPitch;
    f32 cosBankAngle;
    f32 fImpactSqr;
    f32 cosPitch;
    f32 sinHeading;
    f32 cosHeading;
    f32 restitution;
    f32 pitchAngle;
    f32 headingAngle;
    f32 fLuck;
    f32 fFast;
    f32 fBounce;
    f32 grip;
    f32 fGrip;
    f32 fScale;
    f32 fKeep;
    f32 fCheck;
    f32 fRimSpeed;
    u8  upsideDownCollison;

    // Water takes three quarters of the spin. Elsewhere the spin about the level axes is held to what
    // rolls the ball at 10 mph, or at its ground speed when that is 18 mph or more.
    pBall->collideCount++;
    if (pSurfaceInfo->lieID == SURFCLASS_WATER_e || pSurfaceInfo->lieID == SURFCLASS_WATER_OOB_e) {
        LLMath_Scale3(0.25f, pBall->angularVelocity, pBall->angularVelocity);
    } else {
        fRimX = REAL_BALL_RADIUS * pBall->angularVelocity[0];
        fRimZ = REAL_BALL_RADIUS * pBall->angularVelocity[2];
        fRimX = fRimX * fRimX;
        fRimZ = fRimZ * fRimZ;
        fRimSpeed = Math_Sqrt(fRimX + fRimZ);
        fGroundSpeed = Math_Sqrt(pBall->linearVelocity[0] * pBall->linearVelocity[0]
                                 + pBall->linearVelocity[2] * pBall->linearVelocity[2]);
        if (fGroundSpeed < MPH_TO_INCHES_A_TICK(18.0f)) {
            if (fRimSpeed > MPH_TO_INCHES_A_TICK(10.0f)) {
                LLMath_Scale3(MPH_TO_INCHES_A_TICK(10.0f) / fRimSpeed, pBall->angularVelocity,
                              pBall->angularVelocity);
            }
        } else if (fRimSpeed > fGroundSpeed) {
            LLMath_Scale3(fGroundSpeed / fRimSpeed, pBall->angularVelocity, pBall->angularVelocity);
        }
    }

    // A surface facing down: everything is turned over, and back at the end.
    upsideDownCollison = 0;
    if (surfaceNormal[1] < 0.0f) {
        LLMath_Negate3(surfaceNormal, surfaceNormal);
        LLMath_Negate3(pBall->linearVelocity, pBall->linearVelocity);
        LLMath_Negate3(pBall->angularVelocity, pBall->angularVelocity);
        upsideDownCollison = 1;
    }

    // Bend the normal toward the ball: more for a fast ball, soft ground (a low terminalVy, wet turf) and
    // a high surfaceFriction, which counts less in the rough. Past a full bend it points straight back.
    VMag  = Math_Sqrt(LLMath_LengthSquared3(pBall->linearVelocity));
    NvMag = LLMath_DotProduct3(pBall->linearVelocity, surfaceNormal);
    fImpactSqr = (surfaceNormal[0] * NvMag) * (surfaceNormal[0] * NvMag)
                 + (surfaceNormal[1] * NvMag) * (surfaceNormal[1] * NvMag)
                 + (surfaceNormal[2] * NvMag) * (surfaceNormal[2] * NvMag);
    LLMath_AddScale3(surfaceNormal, pBall->linearVelocity, 1.0f / VMag, bTemp);
    LLMath_Negate3(bTemp, bTemp);
    soilFactor = fabsf(NvMag) / pSurfaceInfo->terminalVy;
    if (pSurfaceInfo->lieID == SURFCLASS_GREEN_e) {
        soilFactor *= 2.0f - gGreenSpeedScale[gGreenSpeedSetting];
    }
    if (pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e) {
        soilFactor *= 2.0f - gFairwaySpeedScale[gFairwaySetting];
    }
    if (pSurfaceInfo->lieID == SURFCLASS_ROUGH_e) {
        soilFactor *= 2.0f - gRoughSpeedScale[gRoughSetting];
    }
    if (pSurfaceInfo->lieID == SURFCLASS_GREEN_e || pSurfaceInfo->lieID == SURFCLASS_FRINGE_e
        || pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e) {
        soilFactor *= 2.0f - (1.4f * (gTurfSpeedScale[gTurfSetting] - 1.0f) + 1.0f);
    }
    surfaceFriction = pSurfaceInfo->surfaceFriction;
    if (pSurfaceInfo->lieID == SURFCLASS_ROUGH_e) {
        surfaceFriction *= 0.667f;
    }
    if (pSurfaceInfo->lieID == SURFCLASS_THICK_ROUGH_e) {
        surfaceFriction *= 0.5f;
    }
    soilFactor += surfaceFriction;
    fBent = Math_Sqrt(LLMath_LengthSquared3(bTemp));
    if (fBent < soilFactor) {
        LLMath_Negate3(pBall->linearVelocity, surfaceNormal);
    } else if (fBent != 0.0f) {
        LLMath_AddScale3(surfaceNormal, bTemp, soilFactor / fBent, surfaceNormal);
    }
    LLMath_Normalize3(surfaceNormal, surfaceNormal);

    // The slide at the point of contact.
    LLMath_Scale3(-REAL_BALL_RADIUS, surfaceNormal, R);
    LLMath_CrossProduct3W0(pBall->angularVelocity, R, Vc);
    LLMath_Add3(Vc, pBall->linearVelocity, Vc);
    LLMath_AddScale3(Vc, surfaceNormal, -LLMath_DotProduct3(Vc, surfaceNormal), Vt);
    if (LLMath_LengthSquared3(Vt) != 0.0f) {
        LLMath_Normalize3(Vt, Nt);
    } else {
        vec4flt_Copy3(surfaceNormal, Nt);
    }

    // Turn the normal upright (bank, then pitch), then the slide onto z (heading). From here to the
    // heading, the slide's direction is NvMag (x), surfaceFriction (y) and fSlideZ.
    bankAngle    = atan2f(surfaceNormal[0], surfaceNormal[1]);
    sinBankAngle = sinf(bankAngle);
    cosBankAngle = cosf(bankAngle);
    bTemp[0] = Rotate1(surfaceNormal[0], surfaceNormal[1], sinBankAngle, cosBankAngle);
    bTemp[1] = Rotate2(surfaceNormal[1], surfaceNormal[0], sinBankAngle, cosBankAngle);
    bTemp[2] = surfaceNormal[2];
    NvMag           = Rotate1(Nt[0], Nt[1], sinBankAngle, cosBankAngle);
    surfaceFriction = Rotate2(Nt[1], Nt[0], sinBankAngle, cosBankAngle);
    fSlideZ         = Nt[2];
    RotateXY(&pBall->linearVelocity[0], &pBall->linearVelocity[1], sinBankAngle, cosBankAngle);
    RotateXY(&pBall->angularVelocity[0], &pBall->angularVelocity[1], sinBankAngle, cosBankAngle);
    pitchAngle = -atan2f(bTemp[2], bTemp[1]);
    sinPitch = sinf(pitchAngle);
    cosPitch = cosf(pitchAngle);
    surfaceFriction = Rotate1(surfaceFriction, fSlideZ, sinPitch, cosPitch);
    fSlideZ         = Rotate2(fSlideZ, surfaceFriction, sinPitch, cosPitch);
    RotateXY(&pBall->linearVelocity[1], &pBall->linearVelocity[2], sinPitch, cosPitch);
    RotateXY(&pBall->angularVelocity[1], &pBall->angularVelocity[2], sinPitch, cosPitch);
    headingAngle = atan2f(NvMag, fSlideZ);
    sinHeading = sinf(headingAngle);
    cosHeading = cosf(headingAngle);
    RotateXY(&pBall->linearVelocity[0], &pBall->linearVelocity[2], sinHeading, cosHeading);
    RotateXY(&pBall->angularVelocity[0], &pBall->angularVelocity[2], sinHeading, cosHeading);

    // How much of the speed into the surface comes back. In a tree (not in a rehearsal or for a perfect
    // shot) a random part moves the restitution by up to 0.75 of what it has above -1, where the ball would
    // go straight through, and LUCK moves it that way; at The Predator it starts halfway there.
    Pnt[0] = SLIDE_STOP_MASS * (REAL_BALL_RADIUS * pBall->angularVelocity[2] + pBall->linearVelocity[0]);
    restitution = pSurfaceInfo->restitution;
    if (restitution > 0.5f && restitution < 1.0f) {
        restitution = 0.5f;
    }
    if (restitution < 0.0f) {
        if (!(gbSimulating || gbNoRandomRolls || pBall->playerID == PHANTOM_SLOT ||
              (pBall->playerID >= 0 && pBall->playerID <= 3 && gPlayers[pBall->playerID].perfect))) {
            fLuck = 1.0f - 2.0f * Misc_RandFuncf(RANDOM_GAME);
            fLuck -= 0.005f * PLR_GetStat(&gPlayers[pBall->playerID], ATTR_LUCK, ATTR_TOTAL);
            if (fLuck < -1.0f) {
                fLuck = -1.0f;
            }
            if (Game_GetCourse() == COURSE_THE_PREDATOR) {
                restitution -= 0.5f * (1.0f + restitution);
            }
            restitution = (0.75f * (1.0f + restitution)) * fLuck + restitution;
        }
    } else {
        pBall->solidCollideCount++;
    }

    // Solid ground gives less back to a ball faster than 30 mph. Turf and light rough also give less to
    // one slower than their terminalVy, and wet turf less to any. A ball under 5 mph goes through a tree.
    if (VMag > MPH_TO_INCHES_A_TICK(30.0f) && restitution >= 0.0f) {
        fFast = 1.0f - 1.2f * ((VMag - MPH_TO_INCHES_A_TICK(30.0f)) / pSurfaceInfo->terminalVy);
    } else {
        fFast = 1.0f;
    }
    fBounce = 0.035f + (restitution * fFast + 1.0f);
    if (restitution >= 0.0f) {
        if (pSurfaceInfo->lieID == SURFCLASS_FRINGE_e || pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e
            || pSurfaceInfo->lieID == SURFCLASS_GREEN_e || pSurfaceInfo->lieID == SURFCLASS_ROUGH_e) {
            if (pSurfaceInfo->terminalVy <= 80.0f && VMag < pSurfaceInfo->terminalVy) {
                fBounce -= ((0.15f * restitution) * (pSurfaceInfo->terminalVy - VMag))
                           / pSurfaceInfo->terminalVy;
            }
            if (pSurfaceInfo->lieID == SURFCLASS_GREEN_e || pSurfaceInfo->lieID == SURFCLASS_FRINGE_e
                || pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e) {
                fBounce *= 0.11f * (gTurfSpeedScale[gTurfSetting] - 1.0f) + 1.0f;
            }
        }
    } else if (pBall->speed < MPH(5.0f)) {
        fBounce = 0.0f;
    }
    Pnt[1] = BALL_MASS * (fBounce * pBall->linearVelocity[1]);

    // The blow along the surface is what would end the slide, held to what the surface's grip allows.
    Pnt[2] = SLIDE_STOP_MASS * (pBall->linearVelocity[2] - REAL_BALL_RADIUS * pBall->angularVelocity[0]);
    PtMag = Math_Sqrt(Pnt[0] * Pnt[0] + Pnt[2] * Pnt[2]);
    grip = pSurfaceInfo->grip * fabsf(Pnt[1]);
    grip *= 0.3f;
    if (pSurfaceInfo->lieID == SURFCLASS_FRINGE_e || pSurfaceInfo->lieID == SURFCLASS_GREEN_e
        || pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e) {
        grip *= gTurfSpeedScale[gTurfSetting];
    }
    if (grip < PtMag && PtMag != 0.0f) {
        fGrip = pSurfaceInfo->grip;
        fGrip *= 0.3f;
        if (pSurfaceInfo->lieID == SURFCLASS_GREEN_e || pSurfaceInfo->lieID == SURFCLASS_FRINGE_e
            || pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e) {
            fGrip *= gTurfSpeedScale[gTurfSetting];
        }
        fScale = fabsf(fGrip * Pnt[1] / PtMag);
        Pnt[0] *= fScale;
        Pnt[2] *= fScale;
    }
    LLMath_AddScale3(pBall->linearVelocity, Pnt, -1.0f / BALL_MASS, pBall->linearVelocity);
    if (restitution >= 0.0f) {
        pBall->angularVelocity[0] =
            (2.5f / REAL_BALL_RADIUS / BALL_MASS) * Pnt[2] + pBall->angularVelocity[0];
        pBall->angularVelocity[2] =
            (2.5f / REAL_BALL_RADIUS / BALL_MASS) * Pnt[0] + pBall->angularVelocity[2];
    } else {
        LLMath_Scale3(1.0f + restitution, pBall->angularVelocity, pBall->angularVelocity);
    }
    if (pSurfaceInfo->lieID == SURFCLASS_ROUGH_e || pSurfaceInfo->lieID == SURFCLASS_THICK_ROUGH_e) {
        if (pSurfaceInfo->lieID == SURFCLASS_ROUGH_e) {
            fKeep = 0.8f;
        } else {
            fKeep = 0.6f;
        }
        LLMath_Scale3(fKeep, pBall->linearVelocity, pBall->linearVelocity);
        LLMath_Scale3(fKeep, pBall->angularVelocity, pBall->angularVelocity);
    }

    // Little bounce left: the ball rolls. On turf that is not soaked, more than 63 yd from where it was
    // hit and within its first five solid bounces, its backspin checks it or draws it back; a tenth as
    // much when the player put spin in or it has no backspin.
    if (pSurfaceInfo != NULL && pSurfaceInfo->restitution >= 0.0f
        && pBall->linearVelocity[1] < MPH_TO_INCHES_A_TICK(2.3f)
        && (f32)Math_Sqrt(pBall->linearVelocity[0] * pBall->linearVelocity[0]
                          + pBall->linearVelocity[2] * pBall->linearVelocity[2])
               < MPH_TO_INCHES_A_TICK(6.5f)) {
        if (pBall->solidCollideCount < 6
            && (pSurfaceInfo->lieID == SURFCLASS_FRINGE_e || pSurfaceInfo->lieID == SURFCLASS_GREEN_e
                || pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e)
            && gTurfSpeedScale[gTurfSetting] > 0.7f
            && (f32)Math_Sqrt((pBall->location[0] - pBall->initialShotPosition[0])
                              * (pBall->location[0] - pBall->initialShotPosition[0])
                              + (pBall->location[2] - pBall->initialShotPosition[2])
                                  * (pBall->location[2] - pBall->initialShotPosition[2]))
                   > 63.0f) {
            fCheck = (40.0f / 3.0f) * (0.3f * pSurfaceInfo->grip);
            if (pBall->sideSpinOverride || pBall->forwardSpinOverride) {
                fCheck *= 0.1f;
            } else if (-REAL_BALL_RADIUS * (pBall->linearVelocity[0] * pBall->angularVelocity[2])
                           + -REAL_BALL_RADIUS * (pBall->linearVelocity[2] * -pBall->angularVelocity[0])
                               >= 0.0f) {
                fCheck *= 0.1f;
            }
            pBall->linearVelocity[0] =
                pBall->linearVelocity[0] - fCheck * (-REAL_BALL_RADIUS * -pBall->angularVelocity[2]);
            pBall->linearVelocity[2] =
                pBall->linearVelocity[2] - fCheck * (-REAL_BALL_RADIUS * pBall->angularVelocity[0]);
        }
        if (pBall->state != PHYSICS_BALLSTATE_BallPureRolling_e) {
            pBall->state   = PHYSICS_BALLSTATE_BallPureRolling_e;
            pBall->surfaceID = MaterialTypes_getMaterialID(pSurfaceInfo);
        }
    }

    Physics_TurnBack(&pBall->linearVelocity[0], &pBall->linearVelocity[2], &pBall->angularVelocity[0],
                     &pBall->angularVelocity[2], headingAngle);
    Physics_TurnBack(&pBall->linearVelocity[1], &pBall->linearVelocity[2], &pBall->angularVelocity[1],
                     &pBall->angularVelocity[2], pitchAngle);
    Physics_TurnBack(&pBall->linearVelocity[0], &pBall->linearVelocity[1], &pBall->angularVelocity[0],
                     &pBall->angularVelocity[1], bankAngle);

    // Turf takes up to 35% of the rise, the more the slower the ball came in.
    if (pSurfaceInfo != NULL && pSurfaceInfo->restitution >= 0.0f
        && (pSurfaceInfo->lieID == SURFCLASS_FRINGE_e || pSurfaceInfo->lieID == SURFCLASS_GREEN_e
            || pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e)
        && pSurfaceInfo->terminalVy <= 80.0f && VMag < pSurfaceInfo->terminalVy) {
        pBall->linearVelocity[1] *= 1.0f
            - 0.35f * ((pSurfaceInfo->terminalVy - VMag) / pSurfaceInfo->terminalVy);
    }
    if (upsideDownCollison) {
        LLMath_Negate3(surfaceNormal, surfaceNormal);
        LLMath_Negate3(pBall->linearVelocity, pBall->linearVelocity);
        LLMath_Negate3(pBall->angularVelocity, pBall->angularVelocity);
    }
    return fImpactSqr;
}

// What a ball on the ground ran into in the last tick: within 10 ft of the pin only the flagstick is
// tested, farther away the course's objects and the ground that collides like one
// (MATERIAL_COLLIDES_AS_OBJECT). On a hit it bounces (Physics_HandleCollision), from the hit point unless
// it flies through, and the answer is 1. More than 600 yd from where it was hit it is out of bounds.
static u8 Physics_CheckObjectCollisions(PhysicsBall_t* pBall, f32 deltaTime) {
    f32          collisionLocation[4];
    f32          surfaceNormal[4];
    f32          oldLocation[4];
    f32          newLocation[4];
    TGD_ObjectInstanceInfo* pSurfaceObject;
    const TGD_MaterialInfo* pSurfaceInfo;
    if (pBall->pTerrainData == NULL) return 0;
    vec4flt_Copy3(pBall->lastLocation, oldLocation);
    oldLocation[1] -= BALL_RADIUS;
    vec4flt_Copy3(pBall->location, newLocation);
    newLocation[1] -= BALL_RADIUS;
    if (LLMath_SquareDistanceBetween3(newLocation, pBall->initialShotPosition) > 600.0f * 600.0f) {
        Physics_OutOfBounds(pBall, 1);
        return 0;
    }
    if (pBall->surfaceID < 0 || pBall->surfaceID >= NUM_SURFACE_TYPES) return 0;
    pSurfaceInfo = &gSurfaceTypes[pBall->surfaceID];
    if (LLMath_SquareDistanceBetween3(PIN(pBall), pBall->location) > FEET(10.0f) * FEET(10.0f)) {
        if (!Ter_CheckForObjectCollision(pBall->pTerrainData, oldLocation, newLocation, collisionLocation,
                                         surfaceNormal, &pSurfaceInfo, &pSurfaceObject)) {
            return 0;
        }
    } else {
        if (!Ter_CheckForPinCollision(pBall->pTerrainData, pBall->playerID, oldLocation, newLocation,
                                      collisionLocation, surfaceNormal, &pSurfaceInfo, &pSurfaceObject)) {
            return 0;
        }
    }
    if (pSurfaceInfo == NULL) return 0;
    if (0.375f != pSurfaceInfo->precession) {   // not a row of gSurfaceTypes
        pSurfaceInfo = &gSurfaceTypes[SURFACE_FAIRWAY];
    }
    LLMath_Normalize3(surfaceNormal, surfaceNormal);
    if (pSurfaceInfo->restitution >= 0.0f) {
        vec4flt_Copy3(collisionLocation, pBall->location);
        pBall->location[1] += BALL_RADIUS + INCHES(0.05f);
    }
    pBall->pLastCollisionSurface = pSurfaceInfo;
    pBall->pLastCollisionObject = pSurfaceObject;
    BALL_LANDING_EVENTS(pBall, pSurfaceInfo, pSurfaceObject);
    Physics_HandleCollision(pBall, surfaceNormal, (TGD_MaterialInfo*)pSurfaceInfo);
    if (pSurfaceInfo->restitution >= 0.0f) {
        vec4flt_Copy3(pBall->location, pBall->lastLocation);
        LLMath_AddScale3(pBall->location, pBall->linearVelocity, INCHES(1.0f / 3000.0f), pBall->location);
    }
    return 1;
}

// Gives a stopped ball its lie, from the class of the surface under it. In the rough and in sand chance
// and LUCK (0 to 110, players 0 to 3 only) decide how good it is, and pick the surface to go with it:
// - rough: sitting up (never at Royal Birkdale) or not, even odds before LUCK; thick rough sometimes
//   counts as rough;
// - sand: sitting up, lower or deep. A ball that landed hard in sand and stopped within 6 in of that spot
//   on every axis starts lower, or deep if it landed harder still; any other starts sitting up, with a
//   small chance of deep.
// SURFACE_ROUGH_KEEPS_ROW and SURFACE_SAND_KEEPS_ROW stay as they are; the first has one lie.
// It also gets a random quality, either way from 0 by up to the surface's impactV_Modifier, less with LUCK.
// A rehearsal, and a game without random rolls, rolls 0 every time.
static void Physics_SetLie(PhysicsBall_t* pBall, const TGD_MaterialInfo* pSurfaceInfo) {
    const TGD_MaterialInfo* pLie;
    u32          luckRating;
    u32          randValue;
    int          tempLuckRating;
    f32          buryModifier;
    u32          posNeg;
    pBall->surfaceID = MaterialTypes_getMaterialID(pSurfaceInfo);
    luckRating = 0;
    if (pBall->playerID >= 0 && pBall->playerID <= 3) {
        tempLuckRating = PLR_GetStat(&gPlayers[pBall->playerID], ATTR_LUCK, ATTR_TOTAL);
        if (tempLuckRating < 0) {
            luckRating = 0;
        } else {
            luckRating = tempLuckRating > 110 ? 110 : tempLuckRating;
        }
    }
    switch (pSurfaceInfo->lieID) {
    case SURFCLASS_TEE_e:
    case SURFCLASS_FAIRWAY_e:
        pBall->lie = LIE_FAIRWAY_e;
        break;
    case SURFCLASS_GREEN_e:
    case SURFCLASS_CUP_GREEN_e:
        pBall->lie = LIE_GREEN_e;
        break;
    case SURFCLASS_FRINGE_e:
        pBall->lie = LIE_FRINGE_e;
        break;
    case SURFCLASS_ROUGH_e:
        if (pBall->surfaceID == SURFACE_ROUGH_KEEPS_ROW) {
            pBall->lie = LIE_ROUGH_e;
            break;
        }
        if (gbSimulating || gbNoRandomRolls) {
            randValue = 0;
        } else {
            randValue = Misc_RandFunc(RANDOM_GAME);
        }
    rough:
        if ((randValue & 127) < luckRating / 2) {
            randValue = 0;
        }
        switch (randValue & 1) {
        case 0:
            if (gpGame != NULL && Game_GetCourse() != COURSE_ROYAL_BIRKDALE) {
                pBall->lie     = LIE_ROUGH_HIGH_e;
                pBall->surfaceID = SURFACE_ROUGH_HIGH;
                break;
            }
        default:
            pBall->lie     = LIE_ROUGH_e;
            pBall->surfaceID = SURFACE_ROUGH;
            break;
        }
        break;
    case SURFCLASS_THICK_ROUGH_e:
        if (gbSimulating || gbNoRandomRolls) {
            randValue = 0;
        } else {
            randValue = Misc_RandFunc(RANDOM_GAME);
        }
        if ((randValue & 127) < luckRating / 4 + 16) {
            randValue >>= 8;
            goto rough;  // fake match: the original shares the rough's code; no helper gives it
        }
        pBall->lie     = LIE_THICK_ROUGH_e;
        pBall->surfaceID = SURFACE_THICK_ROUGH;
        break;
    case SURFCLASS_SAND_e:
    case SURFCLASS_SAND_KEEPS_ROW_e:
        if (gbSimulating || gbNoRandomRolls) {
            randValue = 0;
        } else {
            randValue = Misc_RandFunc(RANDOM_GAME);
        }
        if (!pBall->bGotFirstSandPos
            || fabsf(pBall->location[0] - pBall->firstSandPosition[0]) >= INCHES(6.0f)
            || fabsf(pBall->location[1] - pBall->firstSandPosition[1]) >= INCHES(6.0f)
            || fabsf(pBall->location[2] - pBall->firstSandPosition[2]) >= INCHES(6.0f)
            || pBall->firstSandVMag < 5.0f) {
            if ((randValue & 127) < 16 - luckRating / 16) {
                randValue >>= 8;
                goto deep;   // fake match: the original shares each sand lie's code; no helper gives it
            }
        high:
            pBall->lie     = LIE_SAND_HIGH_e;
            pBall->surfaceID = SURFACE_SAND_HIGH;
        } else if (pBall->firstSandVMag < 6.0f) {
        medium:
            if ((randValue & 127) < luckRating / 4) {
                goto high;   // fake match: as above
            }
            pBall->lie     = LIE_SAND_MEDIUM_e;
            pBall->surfaceID = SURFACE_SAND_MEDIUM;
        } else {
        deep:
            if ((randValue & 127) < luckRating / 4 + 16) {
                randValue >>= 8;
                goto medium;   // fake match: as above
            }
            pBall->lie     = LIE_SAND_DEEP_e;
            pBall->surfaceID = SURFACE_SAND_DEEP;
        }
        if (pSurfaceInfo->lieID == SURFCLASS_SAND_KEEPS_ROW_e) {
            pBall->surfaceID = SURFACE_SAND_KEEPS_ROW;
        }
        break;
    case SURFCLASS_WATER_e:
    case SURFCLASS_WATER_OOB_e:
        pBall->lie = LIE_WATER_e;
        break;
    case SURFCLASS_CARTPATH_e:
        pBall->lie = LIE_CARTPATH_e;
        break;
    case SURFCLASS_CUP_e:
        pBall->bHoled = 1;
        if (pBall->lie != LIE_INCUP_e) {
            pBall->lie = LIE_INCUP_e;
            if (pBall->playerID >= 0) {
                EVENT_Trigger(pBall->playerID, kEventID_InHole, pBall, !gbSimulating);
            }
        }
        break;
    default:
        pBall->lie = LIE_MISC_e;
        break;
    }
    pBall->lieAngle = 0;
    pBall->lieModifier = 0.0f;
    if (pBall->surfaceID >= 0 && pBall->surfaceID < NUM_SURFACE_TYPES) {
        pLie = &gSurfaceTypes[pBall->surfaceID];
        if (pLie->impactV_Modifier) {
            if (gbSimulating || gbNoRandomRolls) {
                buryModifier = 0.0f;
                posNeg = 0;
            } else {
                posNeg = Misc_RandFunc(RANDOM_GAME);
                buryModifier = Misc_RandFuncf(RANDOM_GAME) - 0.5f * (0.01f * luckRating);
                if (buryModifier < 0.0f) {
                    buryModifier = 0.0f;
                }
                buryModifier *= pLie->impactV_Modifier;
            }
            if (posNeg & 1) {
                buryModifier = -buryModifier;
            }
            pBall->lieModifier = buryModifier;
        }
    }
}

// What share of the spin the player put in counts: all of it on the first solid bounce, the only one that
// uses it (Physics_ProcessCollision).
static inline f32 Physics_GetSpinShare(PhysicsBall_t* pBall) {
    return (f32)(1 - pBall->solidCollideCount);
}

// The ball has hit a surface, or a dynamic object (SURFACE_OBJECT): puts it at the hit point and gets it
// ready for the bounce (Physics_HandleCollision). percentBeforeBounce gets the share of the tick it took to
// get there (0.97 at most), and a falling ball loses the gravity of the rest of the tick. The solid part of a
// tree (SURFCLASS_TREE_e) tilts the normal by 12 to 19 degrees each way at random, which makes the bounce
// unpredictable. For a player's ball, the first solid bounce also turns what spin the player put in into the
// ball's spin. Returns 0 when the surface is SURFACE_OUT_OF_BOUNDS.
static u8 Physics_ProcessCollision(PhysicsBall_t* pBall, f32 deltaTime, f32* collisionLocation,
                                   f32* surfaceNormal, const TGD_MaterialInfo* pSurfaceInfo,
                                   TGD_ObjectInstanceInfo* pSurfaceObject, f32* percentBeforeBounce) {
    f32 newW[4];
    f32 sinAngle, cosAngle;
    s32 tempRand;
    int rand1, rand2;
    f32 totalDistance, distanceBeforeBounce, fForward, tempSpin, shotAngle, shotSin, shotCos;
    if (pSurfaceInfo->lieID == SURFCLASS_TREE_e) {
        if (gbSimulating || gbNoRandomRolls || pBall->playerID == PHANTOM_SLOT ||
            (pBall->playerID >= 0 && pBall->playerID <= 3 && gPlayers[pBall->playerID].perfect)) {
            tempRand = 0;
        } else {
            tempRand = Misc_RandFunc(RANDOM_GAME);
        }
        rand1 = (tempRand & 7) + 12;
        if (tempRand & 31) {
            rand1 = -rand1;
        }
        tempRand >>= 8;
        rand2 = (tempRand & 7) + 12;
        if (tempRand & 31) {
            rand2 = -rand2;
        }
        LLMath_Normalize3(surfaceNormal, surfaceNormal);
        mySinCos(DEG(1.0f) * rand1, &sinAngle, &cosAngle);
        RotateXY(&surfaceNormal[0], &surfaceNormal[1], sinAngle, cosAngle);
        mySinCos(DEG(1.0f) * rand2, &sinAngle, &cosAngle);
        RotateXY(&surfaceNormal[2], &surfaceNormal[1], sinAngle, cosAngle);
    }
    LLMath_Normalize3(surfaceNormal, surfaceNormal);
    collisionLocation[1] += BALL_RADIUS;
    if (surfaceNormal[1] > 0.0f) {
        collisionLocation[1] += INCHES(0.05f);
    }
    totalDistance = LLMath_DistanceBetween3(pBall->lastLocation, pBall->location);
    distanceBeforeBounce = LLMath_DistanceBetween3(pBall->lastLocation, collisionLocation);
    if (totalDistance <= INCHES(0.001f)) {
        totalDistance = INCHES(0.001f);
    }
    if (totalDistance < distanceBeforeBounce) {
        totalDistance = INCHES(0.001f) + distanceBeforeBounce;
    }
    if (totalDistance != 0.0f) {
        *percentBeforeBounce = distanceBeforeBounce / totalDistance;
        if (*percentBeforeBounce > 0.97f) {
            *percentBeforeBounce = 0.97f;
        }
    } else {
        *percentBeforeBounce = 0.97f;
    }
    vec4flt_Copy3(collisionLocation, pBall->location);
    if (pSurfaceInfo->restitution >= 0.0f) {
        LLMath_AddScale3(pBall->location, pBall->linearVelocity, -INCHES(1.0f / 3000.0f), pBall->location);
    }
    if (pSurfaceInfo->lieID == SURFCLASS_NOT_PLAYABLE_e
        && pSurfaceInfo == &gSurfaceTypes[SURFACE_OUT_OF_BOUNDS]) {
        Physics_OutOfBounds(pBall, 1);
        return 0;
    }
    if (surfaceNormal[1] >= 0.0f && pBall->linearVelocity[1] < 0.0f) {
        pBall->linearVelocity[1] += (1.05f - *percentBeforeBounce) * (BALL_GRAVITY * deltaTime);
        if (pBall->linearVelocity[1] >= 0.0f) {
            pBall->linearVelocity[1] = -BARELY_MOVING;
        }
    }
    pBall->pLastCollisionSurface = pSurfaceInfo;
    pBall->pLastCollisionObject  = pSurfaceObject;
    if (pSurfaceInfo->restitution >= 0.0f && !pBall->bLanded && pBall->playerID >= 0
        && pBall->state == PHYSICS_BALLSTATE_BallFlying_e) {
        if (!pBall->bLanded) {
            pBall->bLanded = 1;
            EVENT_Trigger(pBall->playerID, kEventID_FirstBounce, pBall, !gbSimulating);
        }
        // Faster greens take more off backspin and sidespin.
        if (pBall->sideSpinOverride != 0.0f || pBall->forwardSpinOverride != 0.0f) {
            fForward = pBall->forwardSpinOverride;
            if (fForward < 0.0f) {
                fForward *= 1.9f - gGreenSpeedScale[gGreenSpeedSetting];
            }
            newW[0] = fForward * Physics_GetSpinShare(pBall);
            newW[1] = 0.0f;
            tempSpin = pBall->sideSpinOverride;
            tempSpin *= 1.95f - gGreenSpeedScale[gGreenSpeedSetting];
            newW[2] = tempSpin * Physics_GetSpinShare(pBall);
            shotAngle = -atan2f(pBall->linearVelocity[0], pBall->linearVelocity[2]);
            shotSin = sinf(shotAngle);
            shotCos = cosf(shotAngle);
            RotateXY(&newW[0], &newW[2], shotSin, shotCos);
            vec4flt_Copy3(newW, pBall->angularVelocity);
        }
        pBall->bSpinApplied = 1;
        EVENT_Trigger(pBall->playerID, kEventID_LastBounceForSpinna, pBall, !gbSimulating);
    }
    return 1;
}

// Whether the ball really hit the object DynObj_FindBallHit found: always, unless it is an animal
// (DYNOBJ_TYPE_ANIMAL). An animal is missed while it still spins, when its bounding sphere's radius is
// under 1 in, when the ball is more than 8 in from its center along z, and when the level distance
// from pHit to the ball, squared, is not under the radius squared plus 2 ft squared.
// For a hit animal it sets the hit point and normal (Physics_ProcessCollision moves the ball to that
// point): the ball's own x and y, and along z 8 in from the center on the side away from the ball, the
// normal pointing along z to the ball's side. A real ball also sets the animal spinning, faster the
// further off center and the harder it hit: three turns a second at its edge at 60 mph.
static u8 Physics_CheckAnimalHit(PhysicsBall_t* pBall, DynObj* pObj, f32* pHit, f32* pNormal) {
    DynObjAnimal* pAnimal = (DynObjAnimal*)pObj;
    f32 vCenter[4];
    f32 fRadius;
    f32 fDZ, fDist2, fSpin;
    if (pAnimal->base.nType != DYNOBJ_TYPE_ANIMAL) return 1;
    if (0.0f != pAnimal->fSpinSpeed) return 0;
    fDist2 = (pHit[0] - pBall->location[0]) * (pHit[0] - pBall->location[0])
             + (pHit[2] - pBall->location[2]) * (pHit[2] - pBall->location[2]);
    DynObj_GetBoundingSphere(&pAnimal->base, vCenter, &fRadius);
    if (fRadius < INCHES(1.0f) || fDist2 >= fRadius * fRadius + FEET(2.0f) * FEET(2.0f)) return 0;
    fDZ = vCenter[2] - pBall->location[2];
    if (fabsf(fDZ) > INCHES(8.0f)) return 0;
    pNormal[1] = 0.0f;
    pNormal[0] = 0.0f;
    if (fDZ <= 0.0f) {
        pNormal[2] = 1.0f;
        pHit[2]    = vCenter[2] - INCHES(8.0f);
    } else {
        pNormal[2] = -1.0f;
        pHit[2]    = INCHES(8.0f) + vCenter[2];
    }
    pHit[0] = pBall->location[0];
    pHit[1] = pBall->location[1];
    if (!gbSimulating) {
        fSpin = 3.0f * TWOPI;
        fSpin = fSpin * ((vCenter[0] - pBall->location[0]) / fRadius);
        fSpin = fSpin * (pBall->speed / MPH(60.0f));
        pAnimal->fSpinSpeed = -fSpin;
    }
    return 1;
}

// Whether the ball hit a dynamic object this tick, such as an animal (DynObj_FindBallHit,
// Physics_CheckAnimalHit). On a hit it bounces as off SURFACE_OBJECT.
static u8 Physics_CheckDynObjCollisions(PhysicsBall_t* pBall, f32 deltaTime) {
    f32          collisionLocation[4];
    f32          surfaceNormal[4];
    f32          oldLocation[4];
    f32          newLocation[4];
    DynObj*      pObj;
    f32          percentBeforeBounce;
    const TGD_MaterialInfo* pSurfaceInfo;
    vec4flt_Copy3(pBall->lastLocation, oldLocation);
    oldLocation[1] -= BALL_RADIUS;
    vec4flt_Copy3(pBall->location, newLocation);
    newLocation[1] -= BALL_RADIUS;
    if (!DynObj_FindBallHit(pBall->playerID, newLocation, oldLocation, collisionLocation, surfaceNormal,
                            &pObj)) {
        return 0;
    }
    if (!Physics_CheckAnimalHit(pBall, pObj, collisionLocation, surfaceNormal)) return 0;
    pSurfaceInfo = &gSurfaceTypes[SURFACE_OBJECT];
    if (!Physics_ProcessCollision(pBall, deltaTime, collisionLocation, surfaceNormal, pSurfaceInfo, NULL,
                                  &percentBeforeBounce)) {
        return 0;
    }
    if (pBall->playerID >= 0) {
        pBall->pLastCollisionActor = pObj;
        EVENT_Trigger(pBall->playerID, kEventID_CollisionActor, pBall, !gbSimulating);
    }
    Physics_HandleCollision(pBall, surfaceNormal, (TGD_MaterialInfo*)pSurfaceInfo);
    return 1;
}

// Sits a ball that is not in the air on the ground. The heights are those Physics_GetSurfaceInfo found in
// this tick, before the ball moved; when they leave it more than a real ball's width up, ground above it
// (to 2.52 in, not in the cup) will do, else they are looked up again where it is now. If it is still that
// far up, it is in the air. A rolling ball that runs into something (Physics_CheckObjectCollisions) is in
// the air too; neither goes for one that is stopping (ballStopped). With no ground at all it is out of
// bounds.
static void Physics_FixBallHeight(PhysicsBall_t* pBall, f32 deltaTime, u8 ballStopped) {
    u8  didSafetyCheck;
    f32 groundHeight;
    if (pBall->bHoled || pBall->state == PHYSICS_BALLSTATE_BallFlying_e) return;
    didSafetyCheck = 0;
    for (;;) {
        if (!gbBallGroundHeightsValid) {
            Ter_GetEnclosingGroundHeight(pBall->pTerrainData, pBall->location, &gBallSupportingGroundHeight,
                                         &gBallCoveringGroundHeight);
        }
        groundHeight = gBallSupportingGroundHeight;
        if (Physics_IsNoGround(groundHeight)) {
            groundHeight = gBallCoveringGroundHeight;
            if (Physics_IsNoGround(groundHeight)) {
                Physics_OutOfBounds(pBall, 1);
                return;
            }
        }
        if (!ballStopped && Physics_CheckObjectCollisions(pBall, deltaTime)) {
            pBall->state = PHYSICS_BALLSTATE_BallFlying_e;
            return;
        }
        if (pBall->location[1] - groundHeight > INCHES(2.0f * REAL_BALL_RADIUS)) {
            if (pBall->surfaceID != SURFACE_CUP && !Physics_IsNoGround(gBallCoveringGroundHeight)
                && gBallCoveringGroundHeight - pBall->location[1] <= 0.07f) {
                groundHeight = gBallCoveringGroundHeight;
            } else if (!didSafetyCheck) {
                didSafetyCheck = 1;
                gbBallGroundHeightsValid = 0;
                continue;
            } else if (!ballStopped) {
                pBall->state = PHYSICS_BALLSTATE_BallFlying_e;
                return;
            }
        }
        break;
    }
    pBall->location[1] = INCHES(0.05f) + (BALL_RADIUS + groundHeight);
}

// The ball has stopped: in the cup, or on the ground, where it gets the lie of the surface under it
// (Physics_SetLie). With no surface under it, it is out of bounds.
static void Physics_StopBall(PhysicsBall_t* pBall) {
    const TGD_MaterialInfo* pSurfaceInfo;
    if (pBall->bHoled) {
        pBall->state    = PHYSICS_BALLSTATE_BallWaiting_e;
        pBall->lie      = LIE_INCUP_e;
        pBall->lieAngle = 0;
        if (pBall->playerID >= 0) {
            EVENT_Trigger(pBall->playerID, kEventID_InHole, pBall, !gbSimulating);
            EVENT_Trigger(pBall->playerID, kEventID_BallStop, pBall, !gbSimulating);
        }
        return;
    }
    Physics_FixBallHeight(pBall, 0.0f, 1);
    pSurfaceInfo = Ter_GetSupportingWorldMaterial(pBall->pTerrainData, pBall->location);
    if (pSurfaceInfo == NULL) {
        Physics_OutOfBounds(pBall, 1);
        return;
    }
    if (0.375f != pSurfaceInfo->precession) {   // not a row of gSurfaceTypes
        pSurfaceInfo = &gSurfaceTypes[SURFACE_FAIRWAY];
    }
    pBall->state = PHYSICS_BALLSTATE_BallWaiting_e;
    Physics_SetLie(pBall, pSurfaceInfo);
    if (pBall->playerID >= 0) {
        EVENT_Trigger(pBall->playerID, kEventID_BallStop, pBall, !gbSimulating);
    }
}

// Whether a ball in the air hit the ground, an object or the flagstick this tick. On a hit it bounces
// (Physics_ProcessCollision, Physics_HandleCollision), drops into the cup, or flies on for the rest of the
// tick. In water it is out of bounds, unless it comes in fast and flat enough to skip. Returns 1 when it is
// still in play after a hit, or in the cup. More than 600 yd from where it was hit it is out of bounds.
static u8 Physics_CheckTerrainCollisions(PhysicsBall_t* pBall, f32 deltaTime) {
    f32          collisionLocation[4];
    f32          surfaceNormal[4];
    f32          oldLocation[4];
    f32          newLocation[4];
    f32          percentBeforeBounce;
    const TGD_MaterialInfo* pSurfaceInfo;
    TGD_ObjectInstanceInfo* pSurfaceObject;
    u8           uDrawKick;
    int          surfaceID;
    f32          NvMagSqr, velocity2D;
    if (pBall->pTerrainData == NULL) return 0;
    vec4flt_Copy3(pBall->lastLocation, oldLocation);
    oldLocation[1] -= BALL_RADIUS;
    vec4flt_Copy3(pBall->location, newLocation);
    newLocation[1] -= BALL_RADIUS;
    if (LLMath_SquareDistanceBetween3(newLocation, pBall->initialShotPosition) > 600.0f * 600.0f) {
        Physics_OutOfBounds(pBall, 1);
        return 0;
    }
    if (!Ter_CheckForWorldCollision(pBall->pTerrainData, pBall->playerID, oldLocation, newLocation,
                                    collisionLocation, surfaceNormal, &pSurfaceInfo, &pSurfaceObject,
                                    &uDrawKick)) {
        return 0;
    }
    if (pSurfaceInfo == NULL) return 0;
    if (0.375f != pSurfaceInfo->precession) {   // not a row of gSurfaceTypes
        pSurfaceInfo = &gSurfaceTypes[SURFACE_FAIRWAY];
    }
    // leaves it passes untouched: their kick bits (TER_TRI_KICK_MASK) are 1 at most
    if ((pSurfaceInfo->flags & MATERIAL_TREE) && pSurfaceInfo->restitution < 0.0f && uDrawKick <= 1) {
        return 0;
    }
    if (!Physics_ProcessCollision(pBall, deltaTime, collisionLocation, surfaceNormal, pSurfaceInfo,
                                  pSurfaceObject, &percentBeforeBounce)) {
        return 0;
    }
    BALL_LANDING_EVENTS(pBall, pSurfaceInfo, pSurfaceObject);
    surfaceID = MaterialTypes_getMaterialID(pSurfaceInfo);
    if (surfaceID == SURFACE_FLAGSTICK) {
        pBall->angularVelocity[0] = 0.0f;
        pBall->angularVelocity[1] = 0.0f;
        pBall->angularVelocity[2] = 0.0f;
    }
    NvMagSqr = Physics_HandleCollision(pBall, surfaceNormal, (TGD_MaterialInfo*)pSurfaceInfo);
    if (pSurfaceInfo->lieID == SURFCLASS_SAND_e && !pBall->bGotFirstSandPos) {
        pBall->bGotFirstSandPos = 1;
        pBall->firstSandVMag = Math_Sqrt(NvMagSqr);
        vec4flt_Copy3(pBall->location, pBall->firstSandPosition);
    }
    if (pSurfaceInfo->lieID == SURFCLASS_CUP_e || pSurfaceInfo->lieID == SURFCLASS_CUP_GREEN_e
        || (surfaceID == SURFACE_FLAGSTICK && LLMath_DistanceBetween3(pBall->location, PIN(pBall)) < 2.0f)) {
        if (pBall->pTerrainData->pin[Game_CurrentPinSet()].y - pBall->location[1] > INCHES(2.5f)) {
            Physics_ForceBallInHole(pBall);
            return 1;
        }
    }
    if (pBall->state == PHYSICS_BALLSTATE_BallPureRolling_e) {
        if (pSurfaceInfo->lieID == SURFCLASS_CUP_e) {
            pBall->bHoled = 1;
            Physics_StopBall(pBall);
            return 1;
        }
        pBall->linearVelocity[1] = MPH_TO_INCHES_A_TICK(0.1f);
    }

    // The rest of the tick, as far as the next solid thing in its way.
    vec4flt_Copy3(pBall->location, oldLocation);
    oldLocation[1] -= BALL_RADIUS;
    vec4flt_Copy3(oldLocation, newLocation);
    if (surfaceNormal[1] >= 0.0f && pBall->linearVelocity[1] > 0.0f) {
        pBall->linearVelocity[1] -= (1.05f - percentBeforeBounce) * (BALL_GRAVITY * deltaTime);
        if (pBall->linearVelocity[1] <= 0.0f) {
            pBall->linearVelocity[1] = BARELY_MOVING;
        }
    }
    LLMath_AddScale3(newLocation, pBall->linearVelocity,
                     INCHES((deltaTime - 0.05f) * (1.0f - percentBeforeBounce)), newLocation);
    if (Ter_CheckForSolidWorldCollision(pBall->pTerrainData, pBall->playerID, oldLocation, newLocation,
                                        collisionLocation, surfaceNormal, &pSurfaceInfo, &pSurfaceObject)) {
        vec4flt_Copy3(pBall->location, pBall->lastLocation);
        LLMath_AddScale3(pBall->location, pBall->linearVelocity, INCHES(1.0f / 3000.0f), pBall->location);
    } else {
        oldLocation[1] += BALL_RADIUS;
        vec4flt_Copy3(oldLocation, pBall->lastLocation);
        newLocation[1] += BALL_RADIUS;
        vec4flt_Copy3(newLocation, pBall->location);
    }

    // A ball skips off some water: it must bounce up faster than 10 mph, and go along the water faster than
    // 20 mph and 1.71 times as fast as it goes up.
    if (pSurfaceInfo->lieID == SURFCLASS_WATER_e || pSurfaceInfo->lieID == SURFCLASS_WATER_OOB_e) {
        surfaceID = MaterialTypes_getMaterialID(pSurfaceInfo);
        if ((surfaceID == SURFACE_WATER_2 || surfaceID == SURFACE_WATER_1 || surfaceID == SURFACE_WATER_OOB)
            && pBall->linearVelocity[1] > MPH_TO_INCHES_A_TICK(10.0f)) {
            velocity2D = Math_Sqrt(pBall->linearVelocity[0] * pBall->linearVelocity[0]
                                   + pBall->linearVelocity[2] * pBall->linearVelocity[2]);
            if (velocity2D > 1.71f * pBall->linearVelocity[1] && velocity2D > MPH_TO_INCHES_A_TICK(20.0f)) {
                pBall->linearVelocity[1] *= 0.25f;
                return 1;
            }
        }
        Physics_OutOfBounds(pBall, 1);
        return 0;
    }
    return 1;
}

// The distance from a point to the hole's pin, in yards; 1000 with no hole loaded.
static f32 Physics_GetDistanceToCup(f32* pPos) {
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    if (pCourse != NULL) {
        return LLMath_DistanceBetween3(pPos, &pCourse->pin[Game_CurrentPinSet()].x);
    }
    return 1000.0f;
}

// A shot starts where the ball lies: notes the surface and the place, and its distance to the pin as the
// closest so far.
void Physics_InitShotData(PhysicsBall_t* pBall) {
    pBall->initialSurfaceID = pBall->surfaceID;
    LLMath_CopyVec(pBall->location, pBall->initialShotPosition);
    pBall->closestToCupThisShot = Physics_GetDistanceToCup(pBall->location);
}

// The pull of the cup on a rolling ball within 5.5 in of the pin, for a shot from 6 in or more. It ends once
// the ball has come as far from where it was hit as 1.5 in short of the cup. A ball heading within 30 degrees
// of the cup, or within 3.5 in of it whatever its heading, is drawn toward it, but not sped up along an axis
// on which it already moves faster than 1 mph. Within 2.25 in there is no pull; there a ball faster than
// 0.75 mph and off line loses speed, up to 67% at the edge: the lip.
static void Physics_ApplySuperSucka(PhysicsBall_t* pBall, f32 deltaTime) {
    f32 cupPosition[3];
    f32 distance;
    f32 fStartDist, fAngle, fK, fPull;

    distance = LLMath_DistanceBetween3(PIN(pBall), pBall->location);
    if (distance >= INCHES(5.5f)) return;
    LLMath_CopyVec(PIN(pBall), cupPosition);
    cupPosition[1] += BALL_RADIUS;
    fStartDist = LLMath_DistanceBetween3(pBall->initialShotPosition, cupPosition);
    if (fStartDist < INCHES(6.0f)) return;
    if (LLMath_DistanceBetween3(pBall->initialShotPosition, pBall->location)
        > fStartDist - INCHES(1.5f)) return;

    fAngle = atan2f(pBall->location[0] - pBall->lastLocation[0], pBall->location[2] - pBall->lastLocation[2]);
    fAngle = fabsf(fAngle - atan2f(cupPosition[0] - pBall->location[0], cupPosition[2] - pBall->location[2]));
    while (fAngle > PI) {
        fAngle -= PI;
    }
    if (distance < INCHES(2.25f)) {
        if (fAngle > DEG(30.0f) && pBall->speed > MPH(0.75f)) {
            f32 fSlow = 1.0f - 16.0f * (0.67f * distance);   // x 16: 1 at 2.25 in
            pBall->linearVelocity[0] *= fSlow;
            pBall->linearVelocity[2] *= fSlow;
        }
        return;
    }
    if (fAngle < DEG(30.0f) || distance < INCHES(3.5f)) {
        fK    = (BALL_GRAVITY * 4.25f) * deltaTime;
        fPull = fK * (cupPosition[0] - pBall->location[0]);
        if ((pBall->linearVelocity[0] < 0.0f && fPull < 0.0f)
            || (pBall->linearVelocity[0] > 0.0f && fPull > 0.0f)) {
            if (fabsf(pBall->linearVelocity[0]) > MPH_TO_INCHES_A_TICK(1.0f)) {
                fPull = 0.0f;
            }
        }
        pBall->linearVelocity[0] += fPull;
        fPull = fK * (cupPosition[2] - pBall->location[2]);
        if ((pBall->linearVelocity[2] < 0.0f && fPull < 0.0f)
            || (pBall->linearVelocity[2] > 0.0f && fPull > 0.0f)) {
            if (fabsf(pBall->linearVelocity[2]) > MPH_TO_INCHES_A_TICK(1.0f)) {
                fPull = 0.0f;
            }
        }
        pBall->linearVelocity[2] += fPull;
    }
}

// One tick of a rolling ball. Low enough in the cup, it is holed. Otherwise it follows the ground at its
// speed; a side slope turns its path as it would a gyroscope (precession), a slow ball more than a fast one;
// gravity speeds or slows it along its path; the cup pulls it, except in a rehearsal that leaves the cup out
// (Physics_SetSimFullCup); and friction slows it, by the surface and the course's settings, until it stops.
static void Physics_BallRolling(PhysicsBall_t* pBall, f32 deltaTime) {
    f32          surfaceNormal[4];
    f32          Ac[4];            // gravity's acceleration along the path
    f32          T[4];             // the velocity without its part into the ground
    f32          R[4];             // from the ball's center to the ground
    f32          Nt[4];            // the direction of travel along the ground
    f32          precession[4];    // the axis the path turns about
    const TGD_MaterialInfo* pSurfaceInfo;
    f32          sinAngle, cosAngle;
    f32          x, y;
    f32          precessionMag, fFriction, torqueX, torqueZ, fTorque, fMomentum, z, pitchAngle, bankAngle;
    f32          fAlong, fTurf, rollingFriction;
    u8           precessionNegFlag;
    if (!Physics_GetSurfaceInfo(pBall, &pSurfaceInfo, surfaceNormal)) return;
    pBall->surfaceID = MaterialTypes_getMaterialID(pSurfaceInfo);
    if (pSurfaceInfo->lieID == SURFCLASS_CUP_e || pSurfaceInfo->lieID == SURFCLASS_CUP_GREEN_e
        || (pBall->surfaceID == SURFACE_FLAGSTICK
            && LLMath_DistanceBetween3(pBall->location, PIN(pBall)) < 2.0f)) {
        if (pBall->pTerrainData->pin[Game_CurrentPinSet()].y - pBall->location[1] > INCHES(2.0f)) {
            Physics_ForceBallInHole(pBall);
            return;
        }
    }
    LLMath_Normalize3(surfaceNormal, surfaceNormal);
    LLMath_AddScale3(pBall->linearVelocity, surfaceNormal,
                     -LLMath_DotProduct3(pBall->linearVelocity, surfaceNormal), T);
    LLMath_Normalize3(T, Nt);
    LLMath_Scale3(Math_Sqrt(LLMath_LengthSquared3(pBall->linearVelocity)), Nt, pBall->linearVelocity);

    // The torque of the ball's weight about the point it rolls on, its part along the path, and how far
    // that turns the spin, and the path with it, in a tick. The turn is made once, whatever deltaTime is.
    LLMath_Scale3(-REAL_BALL_RADIUS, surfaceNormal, R);
    torqueX = -(BALL_MASS * BALL_GRAVITY) * R[2];
    torqueZ = (BALL_MASS * BALL_GRAVITY) * R[0];
    fTorque = Math_Sqrt(torqueX * torqueX + torqueZ * torqueZ);
    if (fTorque != 0.0f) {
        fAlong = fabsf(torqueX * Nt[0] + torqueZ * Nt[2]) / fTorque;
        torqueZ *= fAlong;
        torqueX *= fAlong;
        fTorque = pSurfaceInfo->precession * (f32)Math_Sqrt(torqueX * torqueX + torqueZ * torqueZ);
        if (pSurfaceInfo->lieID == SURFCLASS_GREEN_e) {
            fTorque *= 0.6f;
        }
        LLMath_CrossProduct3W0(pBall->linearVelocity, R, pBall->angularVelocity);
        LLMath_Scale3(1.0f / REAL_BALL_RADIUS_SQUARED, pBall->angularVelocity, pBall->angularVelocity);
        fMomentum = BALL_INERTIA * (f32)Math_Sqrt(LLMath_LengthSquared3(pBall->angularVelocity));
        precessionMag = 0.0f;
        if (precessionMag != fMomentum) {
            precessionMag = fTorque / fMomentum;
        }
        precession[0] = pBall->angularVelocity[1] * torqueZ;
        precession[1] = pBall->angularVelocity[2] * torqueX - pBall->angularVelocity[0] * torqueZ;
        precession[2] = -(pBall->angularVelocity[1] * torqueX);
        precession[3] = 1.0f;
        if (precession[1] < 0.0f) {
            LLMath_Negate3(precession, precession);
            precessionNegFlag = 1;
        } else {
            precessionNegFlag = 0;
        }

        // Turn the axis upright (bank, then pitch), turn the velocity about it, and turn back.
        bankAngle = atan2f(precession[0], precession[1]);
        mySinCos(bankAngle, &sinAngle, &cosAngle);
        x = precession[0];
        z = precession[2];
        y = precession[1];
        RotateXY(&x, &y, sinAngle, cosAngle);
        RotateXY(&pBall->linearVelocity[0], &pBall->linearVelocity[1], sinAngle, cosAngle);
        pitchAngle = -atan2f(z, y);
        mySinCos(pitchAngle, &sinAngle, &cosAngle);
        RotateXY(&pBall->linearVelocity[1], &pBall->linearVelocity[2], sinAngle, cosAngle);
        if (!precessionNegFlag) {
            precessionMag = -precessionMag;
        }
        mySinCos(precessionMag, &sinAngle, &cosAngle);
        RotateXY(&pBall->linearVelocity[0], &pBall->linearVelocity[2], sinAngle, cosAngle);
        mySinCos(-pitchAngle, &sinAngle, &cosAngle);
        RotateXY(&pBall->linearVelocity[1], &pBall->linearVelocity[2], sinAngle, cosAngle);
        mySinCos(-bankAngle, &sinAngle, &cosAngle);
        RotateXY(&pBall->linearVelocity[0], &pBall->linearVelocity[1], sinAngle, cosAngle);
    }

    // Gravity along the path: 5/7 of it moves a ball that rolls, the rest spins it.
    LLMath_Scale3(-((5.0f / 7.0f) * (BALL_GRAVITY * Nt[1])), Nt, Ac);
    LLMath_AddScale3(pBall->linearVelocity, Ac, deltaTime, pBall->linearVelocity);
    if (!gbSimulating || gbSimFullCup) {
        Physics_ApplySuperSucka(pBall, deltaTime);
    }

    // Friction: less than half as strong on a slope over 30 degrees.
    rollingFriction = pSurfaceInfo->rolling;
    if (surfaceNormal[1] < 0.866f) {
        rollingFriction *= 0.5f * surfaceNormal[1];
        if (rollingFriction > 0.14f) {
            rollingFriction = 0.14f;
        }
    }
    fFriction = surfaceNormal[1] * (0.07655f * rollingFriction);
    if (pSurfaceInfo->lieID == SURFCLASS_GREEN_e) {
        fFriction *= 0.575f;
    }
    if (pSurfaceInfo->lieID == SURFCLASS_GREEN_e || pSurfaceInfo->lieID == SURFCLASS_FRINGE_e
        || pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e) {
        fTurf = gTurfSpeedScale[gTurfSetting];
        if (fTurf > 1.0f) {
            fFriction *= 2.0f - (1.16f * (fTurf - 1.0f) + 1.0f);
        } else if (fTurf < 1.0f) {
            fFriction *= 0.55f * -fTurf + 2.0f;
        } else {
            fFriction *= 2.0f - fTurf;
        }
    }
    if (pSurfaceInfo->lieID == SURFCLASS_GREEN_e) {
        fFriction *= 2.0f - gGreenSpeedScale[gGreenSpeedSetting];
    }
    if (pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e) {
        fFriction *= 2.0f - gFairwaySpeedScale[gFairwaySetting];
    }
    if (pSurfaceInfo->lieID == SURFCLASS_ROUGH_e) {
        fFriction *= 2.0f - gRoughSpeedScale[gRoughSetting];
    }
    fFriction *= deltaTime;
    if ((f32)Math_Sqrt(LLMath_LengthSquared3(pBall->linearVelocity)) < fFriction) {
        Physics_StopBall(pBall);
        return;
    }
    y = pBall->linearVelocity[1];   // what it was before friction
    fFriction = -fFriction;
    LLMath_AddScale3(pBall->linearVelocity, Nt, fFriction, pBall->linearVelocity);
    if (pBall->surfaceID == SURFACE_CUP) {
        pBall->linearVelocity[1] = 0.9f * y;
    }

    // The spin of a ball that rolls at this speed.
    pBall->angularVelocity[0] = (-1.0f / REAL_BALL_RADIUS_SQUARED) * (pBall->linearVelocity[2] * R[1]);
    pBall->angularVelocity[1] = 0.0f;
    pBall->angularVelocity[2] = (1.0f / REAL_BALL_RADIUS_SQUARED) * (pBall->linearVelocity[0] * R[1]);
    if (pBall->playerID >= 0) {
        PsBallFx_TriggerTrail(pBall, pBall->playerID);
    }
}

// How high a ball in the air is above the ground, 0 for any other; also keeps surfaceID, the surface under
// it, up to date (-1 with no ground there). With no ground under it, a ball within 8 ft of the pin is set
// on the ground above it, and so is one less than a real ball's width below such ground. Any other is
// still in play above the hole's fFloor, and its height is taken from there; lower, it is out of bounds.
static f32 Physics_GetBallAltitude(PhysicsBall_t* pBall) {
    f32          supportingNormal[4];
    f32          coveringNormal[4];
    f32          cupPosition[4];
    f32          groundHeight;
    f32          coveringHeight;
    const TGD_MaterialInfo* pSupportingSurfaceInfo;
    const TGD_MaterialInfo* pCoveringSurfaceInfo;
    if (pBall->state != PHYSICS_BALLSTATE_BallFlying_e) return 0.0f;
    Ter_GetEnclosingGroundData(pBall->pTerrainData, pBall->location, &groundHeight, &pSupportingSurfaceInfo,
                               supportingNormal, &coveringHeight, &pCoveringSurfaceInfo, coveringNormal);
    if (Physics_IsNoGround(groundHeight)) {
        LLMath_CopyVec(PIN(pBall), cupPosition);
        cupPosition[1] += BALL_RADIUS;
        if (LLMath_DistanceBetween3(cupPosition, pBall->location) < FEET(8.0f)) {
            pBall->location[1]  = INCHES(0.05f) + (BALL_RADIUS + coveringHeight);
            pBall->surfaceID = -1;
            return 0.0f;
        }
        if (!Physics_IsNoGround(coveringHeight)
            && coveringHeight - pBall->location[1] < INCHES(2.0f * REAL_BALL_RADIUS)) {
            pBall->location[1] = INCHES(0.05f) + (BALL_RADIUS + coveringHeight);
            groundHeight = coveringHeight;
            pSupportingSurfaceInfo = pCoveringSurfaceInfo;
        } else {
            if (pBall->location[1] > Ter_GetTGD()->fFloor) {
                pBall->surfaceID = -1;
                return pBall->location[1] - Ter_GetTGD()->fFloor;
            }
            Physics_OutOfBounds(pBall, 1);
            return 0.0f;
        }
    }
    pBall->surfaceID = MaterialTypes_getMaterialID(pSupportingSurfaceInfo);
    return pBall->location[1] - groundHeight;
}

// A tick's forces by the ball's state, its step, and what it runs into. A ball whose distance from where it
// was hit has changed by less than 4 in in the last 4 s is stopped. Nothing for a ball that is not moving.
static inline void Physics_MoveBall(PhysicsBall_t* pBall, f32 deltaTime) {
    f32 curDist;
    switch (pBall->state) {
    case PHYSICS_BALLSTATE_BallFlying_e:
        Physics_BallFlying(pBall, deltaTime);
        break;
    case PHYSICS_BALLSTATE_BallRollingAndSlipping_e:
        Physics_BallRollingandSlipping(pBall, deltaTime);
        break;
    case PHYSICS_BALLSTATE_BallPureRolling_e:
        Physics_BallRolling(pBall, deltaTime);
        break;
    default:
        return;
    }
    vec4flt_Copy3(pBall->location, pBall->lastLocation);
    LLMath_AddScale3(pBall->location, pBall->linearVelocity, INCHES(deltaTime), pBall->location);
    if (pBall->state == PHYSICS_BALLSTATE_BallWaiting_e
        || pBall->state == PHYSICS_BALLSTATE_BallOutOfBounds_e) {
        return;
    }
    if (!pBall->bHoled) {
        if (pBall->state != PHYSICS_BALLSTATE_BallFlying_e) {
            Physics_FixBallHeight(pBall, deltaTime, 0);
        } else {
            Physics_CheckTerrainCollisions(pBall, deltaTime);
        }
        Physics_CheckDynObjCollisions(pBall, deltaTime);
    }
    pBall->timeSinceLastCheck += (1.0f / 60.0f) * deltaTime;
    if (pBall->timeSinceLastCheck > 4.0f) {
        curDist = LLMath_DistanceBetween3(pBall->initialShotPosition, pBall->location);
        if (fabsf(curDist - pBall->lastDistFromInitShotPos) < INCHES(4.0f)) {
            Physics_StopBall(pBall);
        } else {
            pBall->lastDistFromInitShotPos = curDist;
            pBall->timeSinceLastCheck = 0.0f;
        }
    }
}

// Moves the ball on by deltaTime ticks (Physics_MoveBall), then brings its speed, its height and the closest
// it has come to the pin up to date.
static void Physics_QuickSimulate(PhysicsBall_t* pBall, f32 deltaTime) {
    f32 temp;
    gbBallGroundHeightsValid = 0;
    Physics_MoveBall(pBall, deltaTime);
    gbBallGroundHeightsValid = 0;
    if (pBall->bHoled || pBall->state == PHYSICS_BALLSTATE_BallWaiting_e
        || pBall->state == PHYSICS_BALLSTATE_BallOutOfBounds_e) {
        pBall->speed = 0.0f;
    } else {
        temp = Math_Sqrt(LLMath_LengthSquared3(pBall->linearVelocity));
        pBall->speed  = 60.0f * INCHES(temp);
        pBall->altitude = Physics_GetBallAltitude(pBall);
        temp = Physics_GetDistanceToCup(pBall->location);
        if (temp < pBall->closestToCupThisShot) {
            pBall->closestToCupThisShot = temp;
        }
    }
}

// Moves a ball in play on by a time in simulation ticks, BALL_STEP_SIMU_TICKS or more in one step. For
// players 0 to 3 it also keeps the last place where the ball could be dropped, and the last with a preferred
// lie (gBallDropSpot, gBallPreferredLieSpot); over a green or the cup only the free-drop areas and the
// bounds are checked for that. Always returns 0.
int Physics_Simulate(PhysicsBall_t* pBall, int simuTicksElapsed) {
    u8 isAcceptable, isPreferred;
    if (simuTicksElapsed < BALL_STEP_SIMU_TICKS) return 0;
    if (pBall->state == PHYSICS_BALLSTATE_BallDead_e || pBall->state == PHYSICS_BALLSTATE_BallWaiting_e
        || pBall->state == PHYSICS_BALLSTATE_BallOutOfBounds_e) {
        return 0;
    }
    Physics_QuickSimulate(pBall, (f32)simuTicksElapsed / (f32)BALL_STEP_SIMU_TICKS);
    if (pBall->playerID >= 0 && pBall->playerID <= 3) {
        if (Ter_IsValidDropSurface(pBall->surfaceID)) {
            Ter_CheckForDropLocation(pBall->pTerrainData, pBall->location, 1, &isAcceptable, &isPreferred,
                                     NULL);
        } else {
            Ter_CheckForDropLocation(pBall->pTerrainData, pBall->location, 0, &isAcceptable, &isPreferred,
                                     NULL);
        }
        if (isAcceptable) {
            vec4flt_Copy3(pBall->location, gBallDropSpot[pBall->playerID]);
        }
        if (isPreferred) {
            vec4flt_Copy3(pBall->location, gBallPreferredLieSpot[pBall->playerID]);
        }
    }
    return 0;
}

// Physics_TimedSimulation's loop.
static void Physics_TimedSimulation_local(PhysicsBall_t* pBall, f32 totalTime, f32 timeInterval) {
    gbSimulating = 1;
    totalTime *= 60.0f;
    do {
        Physics_QuickSimulate(pBall, timeInterval);
        totalTime -= timeInterval;
    } while (totalTime > 0.0f && (pBall->state == PHYSICS_BALLSTATE_BallFlying_e
        || pBall->state == PHYSICS_BALLSTATE_BallRollingAndSlipping_e
        || pBall->state == PHYSICS_BALLSTATE_BallPureRolling_e));
    gbSimulating = 0;
}

// Moves a ball on as a rehearsal (Physics_SetSimulating, off again afterwards) for totalTime seconds in
// steps of timeInterval ticks, at least one, until it stops: for the putt preview (GoBreakLine.c) and the
// CPU's trial shots (ai_brain.c).
void Physics_TimedSimulation(PhysicsBall_t* pBall, f32 totalTime, f32 timeInterval) {
    Physics_TimedSimulation_local(pBall, totalTime, timeInterval);
}

// Places the ball on the ground at a point: the nearest ground below, from 2 in up, else the highest there.
// It gets the lie of the surface, with half the random quality, and the spot is the last where a player's
// ball (players 0 to 3) could be dropped. Returns 0, the ball left as it was, with no ground or surface
// there.
u8 Physics_DropBall(PhysicsBall_t* pBall, f32* where) {
    f32          newLocation[4];
    const TGD_MaterialInfo* pSurfaceInfo;
    f32          groundHeight;
    vec4flt_Copy3(where, newLocation);
    newLocation[1] += INCHES(2.0f);
    groundHeight = Ter_GetSupportingGroundHeight(pBall->pTerrainData, newLocation);
    if (Physics_IsNoGround(groundHeight)) {
        groundHeight = Ter_GetHighestGroundHeight(pBall->pTerrainData, newLocation);
        if (Physics_IsNoGround(groundHeight)) return 0;
    }
    newLocation[1] = INCHES(0.05f) + (BALL_RADIUS + groundHeight);
    pSurfaceInfo = Ter_GetSupportingWorldMaterial(pBall->pTerrainData, newLocation);
    if (pSurfaceInfo == NULL) return 0;
    vec4flt_Copy3(newLocation, pBall->location);
    vec4flt_Copy3(newLocation, pBall->lastLocation);
    pBall->state = PHYSICS_BALLSTATE_BallDead_e;
    pBall->bHoled = 0;
    Physics_SetLie(pBall, pSurfaceInfo);
    pBall->lieModifier = 0.5f * pBall->lieModifier;
    if (pBall->playerID >= 0 && pBall->playerID <= 3) {
        vec4flt_Copy3(pBall->location, gBallDropSpot[pBall->playerID]);
        vec4flt_Copy3(pBall->location, gBallPreferredLieSpot[pBall->playerID]);
    }
    return 1;
}

// Lets the ball fall from a point, or from just above the ground if the point is not above it: in the air,
// without speed or spin. Returns 0, the ball left as it was, with no ground below the point.
u8 Physics_SetBallPosition(PhysicsBall_t* pBall, f32* where) {
    f32 newLocation[4];
    f32 groundHeight;
    vec4flt_Copy3(where, newLocation);
    groundHeight = Ter_GetSupportingGroundHeight(pBall->pTerrainData, newLocation);
    if (Physics_IsNoGround(groundHeight)) return 0;
    if (newLocation[1] <= groundHeight) {
        newLocation[1] = INCHES(0.25f) + groundHeight;
    }
    pBall->altitude = newLocation[1] - groundHeight;
    newLocation[1] += BALL_RADIUS + INCHES(0.05f);
    vec4flt_Copy3(newLocation, pBall->location);
    vec4flt_Copy3(newLocation, pBall->lastLocation);
    pBall->state = PHYSICS_BALLSTATE_BallFlying_e;
    pBall->bHoled = 0;
    pBall->linearVelocity[0] = 0.0f;
    pBall->linearVelocity[1] = 0.0f;
    pBall->linearVelocity[2] = 0.0f;
    pBall->linearVelocity[3] = 0.0f;
    pBall->angularVelocity[0] = 0.0f;
    pBall->angularVelocity[1] = 0.0f;
    pBall->angularVelocity[2] = 0.0f;
    pBall->angularVelocity[3] = 0.0f;
    pBall->speed = 0.0f;
    pBall->solidCollideCount = 0;
    pBall->collideCount = 0;
    pBall->bGotFirstSandPos = 0;
    return 1;
}

// Puts a player's ball on a tee (1 in up) at a point: at rest, on SURFACE_TEE, its collision counts at 0. The
// last shot's start stays until the next shot is set up (Physics_InitShotData), its spin input and sand
// landing until the strike (Physics_ShotImpact). lastLocation and the spots where players 0 to 3 may drop
// their ball are the point itself. Returns 1 with no hole loaded (the ball left at the point, lastLocation
// and the spots not set); otherwise 0.
u8 Physics_InitBall(PhysicsBall_t* pBall, f32* initialPosition, int playerID) {
    f32 groundHeight;
    LLMath_CopyVec(initialPosition, pBall->location);
    pBall->state = PHYSICS_BALLSTATE_BallDead_e;
    pBall->lie = LIE_TEE_e;
    pBall->lieAngle = 0;
    pBall->altitude = 0.0f;
    pBall->lieModifier = 0.0f;
    pBall->initialSurfaceID = SURFACE_TEE;
    pBall->surfaceID = SURFACE_TEE;
    pBall->playerID = playerID;
    pBall->solidCollideCount = 0;
    pBall->collideCount = 0;
    pBall->bHoled = 0;
    pBall->bLanded = 0;
    pBall->bSpinApplied = 0;
    pBall->bHitTopArc = 0;
    pBall->speed = 0.0f;
    pBall->angularVelocity[0] = 0.0f;
    pBall->angularVelocity[1] = 0.0f;
    pBall->angularVelocity[2] = 0.0f;
    pBall->angularVelocity[3] = 0.0f;
    pBall->linearVelocity[0] = 0.0f;
    pBall->linearVelocity[1] = 0.0f;
    pBall->linearVelocity[2] = 0.0f;
    pBall->linearVelocity[3] = 0.0f;
    pBall->pTerrainData = Ter_GetTGD();
    if (pBall->pTerrainData == NULL) return 1;
    pBall->location[1] += BALL_RADIUS + TEE_HEIGHT;
    groundHeight = Ter_GetSupportingGroundHeight(pBall->pTerrainData, pBall->location);
    if (Physics_IsNoGround(groundHeight)) {
        groundHeight = Ter_GetHighestGroundHeight(pBall->pTerrainData, pBall->location);
        if (Physics_IsNoGround(groundHeight)) {
            groundHeight = pBall->location[1];
        }
    }
    pBall->location[1] = TEE_HEIGHT + (BALL_RADIUS + groundHeight);
    LLMath_CopyVec(initialPosition, pBall->lastLocation);
    if (playerID >= 0 && playerID <= 3) {
        LLMath_CopyVec(initialPosition, gBallPreferredLieSpot[playerID]);
        LLMath_CopyVec(initialPosition, gBallDropSpot[playerID]);
    }
    return 0;
}

// Turns the ball's random rolls off (gbNoRandomRolls: lies and bounces come out as in a simulation);
// the lessons (GameMode11.c) set it for their length.
void Physics_SetNoRandomRolls(u8 bOn) {
    gbNoRandomRolls = bOn;
}

// The turf's wetness setting (gTurfSetting; dry for a value that is no TURF_*): the weather code
// (weather.c) sets it for rain, and back to dry when the hole closes.
void Physics_SetWetScaleByType(int whatValue) {
    if (whatValue < TURF_SOAKED || whatValue >= TURF_NUM_SETTINGS) {
        whatValue = TURF_DRY;
    }
    gTurfSetting = whatValue;
}

// The green speed setting (options.nGreenSpeed; slow for a value that is no GREEN_SPEEDS_e). Royal
// Birkdale and St Andrews play fast greens as medium.
void Physics_SetGreenSpeedByType(int whatValue) {
    if (whatValue < GREEN_SPEED_SLOW || whatValue >= GREEN_SPEED_NUM) {
        whatValue = GREEN_SPEED_SLOW;
    }
    switch (Game_GetCourse()) {
    case COURSE_ROYAL_BIRKDALE:
    case COURSE_SAINTANDREWS:
        if (whatValue > GREEN_SPEED_MEDIUM) {
            whatValue--;
        }
        break;
    }
    gGreenSpeedSetting = whatValue;
}

// The green speed setting (a GREEN_SPEEDS_e); a replay saves it (Replay.c).
int Physics_GetGreenSpeedType(void) {
    return gGreenSpeedSetting;
}

// The fairway speed setting (options.nFairwaySpeed; slow for a value that is no FAIRWAY_SPEEDS_e).
void Physics_SetFairwaySpeedByType(int whatValue) {
    if (whatValue < FAIRWAY_SPEED_SLOW || whatValue >= FAIRWAY_SPEED_NUM) {
        whatValue = FAIRWAY_SPEED_SLOW;
    }
    gFairwaySetting = whatValue;
}

// The fairway speed setting (a FAIRWAY_SPEEDS_e); a replay saves it (Replay.c).
int Physics_GetFairwaySpeedType(void) {
    return gFairwaySetting;
}

// The rough setting (options.nRough; medium for a value that is no ROUGH_LENGTHS_e). Royal Birkdale and
// St Andrews play it one longer, up to long.
void Physics_SetRoughLengthByType(int whatValue) {
    if (whatValue < ROUGH_LENGTH_SHORT || whatValue >= ROUGH_LENGTH_NUM) {
        whatValue = ROUGH_LENGTH_MEDIUM;
    }
    switch (Game_GetCourse()) {
    case COURSE_ROYAL_BIRKDALE:
    case COURSE_SAINTANDREWS:
        if (whatValue < ROUGH_LENGTH_LONG) {
            whatValue++;
        }
        break;
    }
    gRoughSetting = whatValue;
}

// The rough setting (a ROUGH_LENGTHS_e); a replay saves it (Replay.c).
int Physics_GetRoughLengthType(void) {
    return gRoughSetting;
}

// Once at start-up: slow greens and fairways, medium rough.
void Physics_InitOnce(void) {
    gGreenSpeedSetting = GREEN_SPEED_SLOW;
    gFairwaySetting = FAIRWAY_SPEED_SLOW;
    gRoughSetting = ROUGH_LENGTH_MEDIUM;
}

// At each round's start: the turf back to dry, the ground-height cache marked stale and the random
// rolls back on.
void Physics_InitModule(void) {
    gTurfSetting = TURF_DRY;
    gbBallGroundHeightsValid = 0;
    gbNoRandomRolls = 0;
}

// Empty; the round's shut-down list (gomainloop.c) calls it.
void Physics_CloseModule(void) {
}

// Turns the pair (*x, *y) by the angle whose sine and cosine are given, from x toward y.
void RotateXY(f32* x, f32* y, f32 sinAngle, f32 cosAngle) {
    f32 tempx = Rotate1(*x, *y, sinAngle, cosAngle);
    *y = Rotate2(*y, *x, sinAngle, cosAngle);
    *x = tempx;
}

// The turned pair's second number, from the pair given the other way round.
static f32 Rotate2(f32 x, f32 y, f32 sinAngle, f32 cosAngle) {
    return x * cosAngle + y * sinAngle;
}

// The turned pair's first number.
static f32 Rotate1(f32 x, f32 y, f32 sinAngle, f32 cosAngle) {
    return x * cosAngle - y * sinAngle;
}

// The sine and cosine of an angle in radians.
static void mySinCos(f32 angle, f32* theSin, f32* theCos) {
    *theSin = sinf(angle);
    *theCos = cosf(angle);
}

// Adds src1 and src2 into dest: x, y and z (dest's w is left as it was).
static asm void LLMath_Add3(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}

// Subtracts src2 from src1 into dest: x, y and z (dest's w is left as it was).
static asm void LLMath_Subtract3(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}

// Scales B by A . B (of x, y and z) into dest, w included: for a B of length 1, the part of A along it.
static asm void LLMath_DotMul3(register const f32* A, register const f32* B, register f32* dest) {
    nofralloc
    psq_l    f0, 0(A), 0, 0
    psq_l    f1, 8(A), 1, 0
    psq_l    f2, 0(B), 0, 0
    psq_l    f3, 8(B), 0, 0
    ps_mul   f0, f0, f2
    ps_mul   f1, f1, f3
    ps_sum1  f1, f0, f1, f0
    ps_sum0  f1, f1, f1, f1
    ps_muls0 f2, f2, f1
    ps_muls0 f3, f3, f1
    psq_st   f2, 0(dest), 0, 0
    psq_st   f3, 8(dest), 0, 0
    blr
}

// Negates the first three floats of src into dest; dest's fourth float is left as it is.
static asm void LLMath_Negate3(register const f32* src, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src), 0, 0
    psq_l  f1, 8(src), 1, 0
    ps_neg f0, f0
    ps_neg f1, f1
    psq_st f0, 0(dest), 0, 0
    psq_st f1, 8(dest), 1, 0
    blr
}
