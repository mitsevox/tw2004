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
#define REAL_BALL_RADIUS 0.84f        // a real ball's, in inches: the one that turns spin into speed
#define BALL_MASS        1.62f        // in ounces
#define BALL_INERTIA     (0.4f * BALL_MASS * REAL_BALL_RADIUS * REAL_BALL_RADIUS)   // a solid ball's
#define SLIDE_STOP_MASS  (BALL_MASS * 2.0f / 7.0f)   // x a slide's speed: the blow that leaves it rolling
#define AIR_FORCE_SCALE  0.000474568689f   // x a coefficient x speed squared: drag's or lift's acceleration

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
// every step); a shot, a drop and a new ball set both to the ball's own position.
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

static void Physics_ForceBallInHole(Ball* pBall);
static void Physics_OutOfBounds(Ball* pBall, u8 sendEvent);
static u8   Physics_GetShotTableAndSurfaceID(int whichShot, int whichClub, u8 getBounceTable,
                                             const f32** shotEstimateTablePtr, s32* surfaceID);
static f32  Physics_GetFeetAngle_RightLeft(Ball* pBall, f32 shotAngle, f32* surfaceNormal);
static f32  Physics_GetFeetAngle_ForwardBackward(Ball* pBall, f32 shotAngle, f32* surfaceNormal);
static u8   Physics_GetShotData(Ball* pBall, int clubID, int shotTypeID, f32 shotPowerPercent, f32 shotAngle,
                                int stanceID, f32* clubFaceDirection, f32* strokeDirection,
                                f32* linearVelocity, f32* angularVelocity);
static void Physics_BallFlying(Ball* pBall, f32 deltaTime);
static void Physics_BallRollingandSlipping(Ball* pBall, f32 deltaTime);
static f32  Physics_HandleCollision(Ball* pBall, f32* surfaceNormal, TGD_MaterialInfo* pSurfaceInfo);
static u8   Physics_CheckObjectCollisions(Ball* pBall, f32 deltaTime);
static void Physics_SetLie(Ball* pBall, const TGD_MaterialInfo* pSurfaceInfo);
static u8   Physics_ProcessCollision(Ball* pBall, f32* pHit, f32* pNormal, const TGD_MaterialInfo* pSurface,
                                     TGD_ObjectInstanceInfo* pObj, f32* pFrac, f32 fTicks);
static u8   Physics_CheckAnimalHit(Ball* pBall, DynObj* pObj, f32* pHit, f32* pNormal);
static u8   Physics_CheckDynObjCollisions(Ball* pBall, f32 fTicks);
static void Physics_FixBallHeight(Ball* pBall, u8 bSettle, f32 fTicks);
static void Physics_StopBall(Ball* pBall);
static u8   Physics_CheckTerrainCollisions(Ball* pBall, f32 fTicks);
static f32  Physics_GetDistanceToCup(f32* pPos);
static void Physics_ApplySuperSucka(Ball* pBall, f32 fDt);
static void Physics_BallRolling(Ball* pBall, f32 fTicks);
static f32  Physics_GetBallAltitude(Ball* pBall);
static void Physics_QuickSimulate(Ball* pBall, f32 fTicks);
static void Physics_TimedSimulation_local(Ball* pBall, f32 fSeconds, f32 fTick);
static f32  Ball_RotatePairSecond(f32 a, f32 b, f32 fSin, f32 fCos);
static f32  Ball_RotatePairFirst(f32 a, f32 b, f32 fSin, f32 fCos);
static void Ball_SinCos(f32 fAngle, f32* pSin, f32* pCos);
static void Ball_Vec3Add(f32* pA, f32* pB, f32* pOut);
static void Ball_Vec3Sub(f32* pA, f32* pB, f32* pOut);
static void Ball_Vec3DotMul(f32* pA, f32* pB, f32* pOut);
static void Ball_Vec3Negate(f32* pA, f32* pOut);

// Whether a height from the ground lookups means there is no ground (TER_NO_GROUND).
static inline u8 Physics_IsNoGround(f32 fHeight) {
    return fHeight < -60000.0f;
}

static inline f32 Physics_Clamp(f32 fValue, f32 fMin, f32 fMax) {
    if (fValue < fMin) return fMin;
    if (fValue > fMax) return fMax;
    return fValue;
}

// The hole's pin
#define PIN(pBall) (&(pBall)->pCourse->pin[Game_CurrentPinSet()].x)

// What a ball hit. A player's ball fires 0x25 for part of a tree, then 0x26 for the flagstick, 0x24 for an
// object or 0x23 for the ground; a look-ahead ball (Player.estimatedBall) fires 0x49 for its player on its
// first hit.
#define BALL_LANDING_EVENTS(pBall, pSurface, pObj)                                                 \
    if ((pBall)->nPlayer >= 0) {                                                                   \
        if ((pSurface)->flags & MATERIAL_TREE) {                                                   \
            EVENT_Trigger((pBall)->nPlayer, 0x25, (pBall), !gbSimulating);                         \
        }                                                                                          \
        if (MaterialTypes_getMaterialID(pSurface) == SURFACE_FLAGSTICK) {                          \
            EVENT_Trigger((pBall)->nPlayer, 0x26, (pBall), !gbSimulating);                         \
        } else if (pObj) {                                                                         \
            EVENT_Trigger((pBall)->nPlayer, 0x24, (pBall), !gbSimulating);                         \
        } else {                                                                                   \
            EVENT_Trigger((pBall)->nPlayer, 0x23, (pBall), !gbSimulating);                         \
        }                                                                                          \
    } else if ((pBall)->nCollideCount == 0) {                                                      \
        int nOwner;                                                                                \
        for (nOwner = 0; nOwner < NUM_PLAYER_SLOTS; nOwner++) {                                    \
            if ((pBall) == &PLAYER(nOwner)->estimatedBall) break;                                  \
        }                                                                                          \
        EVENT_Trigger(nOwner, 0x49, (pBall), 1);                                                   \
    }

// The ball drops in: puts it in the cup, 3 in below the pin, and stops it.
static void Physics_ForceBallInHole(Ball* pBall) {
    vec4flt_Copy3(PIN(pBall), pBall->vPos);
    pBall->vPos[0] += INCHES(0.5f);
    pBall->vPos[1] -= INCHES(3.0f);
    pBall->vPos[2] += INCHES(0.5f);
    pBall->bHoled = 1;
    Physics_StopBall(pBall);
}

// Takes the ball out of play (out of bounds, in water, or no ground to lie on). With sendEvent a player's
// ball fires event 0x22. On the cup or its bevel the ball is holed instead.
static void Physics_OutOfBounds(Ball* pBall, u8 sendEvent) {
    if (pBall->nSurface == SURFACE_CUP_BEVEL || pBall->nSurface == SURFACE_CUP) {
        Physics_ForceBallInHole(pBall);
        return;
    }
    pBall->nState = PHYSICS_BALLSTATE_BallOutOfBounds_e;
    pBall->nLie   = LIE_OUT_OF_BOUNDS_e;
    if (sendEvent && pBall->nPlayer >= 0) {
        EVENT_Trigger(pBall->nPlayer, 0x22, pBall, !gbSimulating);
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
f32 Physics_EstimateShotPower(f32 targetDistance, Ball* pBall, int whichShot, int whichClub) {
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
    if (Physics_IsNoGround(Ter_GetSupportingGroundData(pBall->pCourse, pBall->vPos, &pSurfaceInfo,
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
f32 Physics_GetLiePowerPercentage(Ball* pBall) {
    if (pBall != NULL && pBall->nSurface >= 0) {
        return pBall->fLieModifier + gSurfaceTypes[pBall->nSurface].impactV;
    }
    return 1.0f;
}

// The slope of the ground across the aim, in radians: negative when it rises to the right, no steeper
// than 44 degrees. pBall is not read.
static f32 Physics_GetFeetAngle_RightLeft(Ball* pBall, f32 shotAngle, f32* surfaceNormal) {
    f32 tempNormal[4];
    f32 tempSin, tempCos;
    f32 feetAngle;
    f32 epsilon;
    vec4flt_Copy3(surfaceNormal, tempNormal);
    Ball_SinCos(shotAngle, &tempSin, &tempCos);
    Ball_RotatePair(&tempNormal[2], &tempNormal[0], tempSin, tempCos);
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
static f32 Physics_GetFeetAngle_ForwardBackward(Ball* pBall, f32 shotAngle, f32* surfaceNormal) {
    f32 tempNormal[4];
    f32 tempSin, tempCos;
    f32 feetAngle;
    f32 epsilon;
    vec4flt_Copy3(surfaceNormal, tempNormal);
    Ball_SinCos(shotAngle, &tempSin, &tempCos);
    Ball_RotatePair(&tempNormal[2], &tempNormal[0], tempSin, tempCos);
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
static u8 Physics_GetShotData(Ball* pBall, int clubID, int shotTypeID, f32 shotPowerPercent, f32 shotAngle,
                              int stanceID, f32* clubFaceDirection, f32* strokeDirection,
                              f32* linearVelocity, f32* angularVelocity) {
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

    if (Physics_IsNoGround(Ter_GetSupportingGroundData(pBall->pCourse, pBall->vPos, &pSurfaceInfo,
                                                       surfaceNormal))) {
        return 0;
    }
    if (0.375f != pSurfaceInfo->precession) {
        pSurfaceInfo = &gSurfaceTypes[SURFACE_FAIRWAY];
    }
    Physics_CalcClubImpact(clubID, shotTypeID, &shotVelocity);
    shotVelocity *= gShotTypeSpeedScale[shotTypeID];
    shotVelocity = shotPowerPercent * (8.333333f * shotVelocity);
    Ball_SinCos(shotAngle, &sinHeading, &cosHeading);
    if (shotTypeID == SHOT_TYPE_PUTT_e || clubID == CLUB_PUTTER_e) {
        shotVelocity *= 7.2f;
        Vec3_Scale(shotVelocity, strokeDirection, ClubStroke);
        Ball_RotatePair(&ClubStroke[0], &ClubStroke[2], sinHeading, cosHeading);
        LLMath_Normalize3(surfaceNormal, surfaceNormal);
        LLMath_AddScale3(ClubStroke, surfaceNormal, -LLMath_DotProduct3(ClubStroke, surfaceNormal),
                         linearVelocity);
        Vec3_Scale(1.8f, linearVelocity, linearVelocity);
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
            Ball_SinCos(fUphillAngle, &fSinUphill, &fCosUphill);
            Ball_RotatePair(&ClubStroke[2], &ClubStroke[1], fSinUphill, fCosUphill);
        }
        Vec3_Scale(shotVelocity, ClubStroke, ClubStroke);
        if (shotTypeID == SHOT_TYPE_FLOP_e) {
            Ball_SinCos(DEG(42.0f), &fSinLoft, &fCosLoft);
            Ball_RotatePair(&ClubStroke[2], &ClubStroke[1], fSinLoft, fCosLoft);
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
        Ball_SinCos(Physics_Clamp(fLoft, 0.0f, DEG(80.0f)), &fSinLoft, &fCosLoft);
        vec4flt_Copy3(clubFaceDirection, ClubFace);
        ClubFace[3] = 0.0f;
        Ball_RotatePair(&ClubFace[2], &ClubFace[1], fSinLoft, fCosLoft);
        if (pBall->nPlayer == PHANTOM_SLOT
            || (pBall->nPlayer >= 0 && pBall->nPlayer <= 3 && gPlayers[pBall->nPlayer].perfect)) {
            sideHillAngle = 0.0f;
        } else {
            sideHillAngle = Physics_GetFeetAngle_RightLeft(pBall, shotAngle, surfaceNormal);
            if (sideHillAngle) {
                if (sideHillAngle < DEG(-45.0f)) {
                    sideHillAngle = DEG(-45.0f);
                } else if (sideHillAngle > DEG(45.0f)) {
                    sideHillAngle = DEG(45.0f);
                }
                Ball_SinCos(0.2f * sideHillAngle, &sideHillSin, &sideHillCos);
                Ball_RotatePair(&ClubFace[0], &ClubFace[1], sideHillSin, sideHillCos);
            }
        }
        Ball_Vec3DotMul(ClubStroke, ClubFace, Vn);
        Ball_Vec3Sub(ClubStroke, Vn, Vt);
        Vec3_Scale(1.0f - 0.9f, Vt, Vf);
        nLie = pBall->nLie;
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
        adjustedImpactScale += pBall->fLieModifier;
        adjustedImpactScale = 0.0125f * (1.0f - adjustedImpactScale) * gClubStep[clubID]
                              + adjustedImpactScale;
        if (shotTypeID == SHOT_TYPE_CHIP_e
            && (nLie == LIE_ROUGH_HIGH_e || nLie == LIE_ROUGH_e || nLie == LIE_THICK_ROUGH_e)) {
            adjustedImpactScale -= 0.1f;
        }
        Ball_Vec3Add(Vn, Vf, Vn);
        Vec3_Scale(adjustedImpactScale, Vn, linearVelocity);
        adjustedImpactScale = gClubSpin[clubID] * gShotTypeSpinScale[shotTypeID];
        adjustedImpactScale *= 0.85f;
        adjustedImpactSpinScale = 1.1904762f * (adjustedImpactScale * adjustedImpactSpinScale);
        Ball_Vec3Sub(Vt, Vf, Vt);
        if (sideHillAngle) {
            Ball_SinCos(0.9f * sideHillAngle, &sideHillSin, &sideHillCos);
            Ball_RotatePair(&ClubFace[0], &ClubFace[1], sideHillSin, sideHillCos);
        }
        vec4flt_CrossProduct(Vt, ClubFace, angularVelocity);
        Vec3_Scale(adjustedImpactSpinScale, angularVelocity, angularVelocity);
        Ball_RotatePair(&linearVelocity[0], &linearVelocity[2], sinHeading, cosHeading);
        Ball_RotatePair(&angularVelocity[0], &angularVelocity[2], sinHeading, cosHeading);
    }
    return 1;
}

// Throws the ball from a point along a direction at a speed given in miles per hour: it is in the air,
// with no spin, and counts as having landed already.
void Physics_ThrowBall(Ball* pBall, f32* direction, f32 speed, f32* initialLocation) {
    pBall->nState = PHYSICS_BALLSTATE_BallFlying_e;
    LLMath_CopyVec(initialLocation, pBall->vStart);
    LLMath_CopyVec(initialLocation, pBall->vPos);
    LLMath_CopyVec(initialLocation, pBall->vPrev);
    Vec3_Scale(MPH(speed), direction, pBall->vVel);
    pBall->vSpin[0] = 0.0f;
    pBall->vSpin[1] = 0.0f;
    pBall->vSpin[2] = 0.0f;
    pBall->vSpin[3] = 0.0f;
    pBall->fTicksWithoutGround = 0.0f;
    pBall->lastDistFromInitShotPos = 0.0f;
    pBall->timeSinceLastCheck = 0.0f;
    pBall->forwardSpinOverride = 0.0f;
    pBall->sideSpinOverride = 0.0f;
    pBall->solidCollideCount = 0;
    pBall->nCollideCount = 0;
    pBall->bGotFirstSandPos = 0;
    pBall->bLanded = 1;
    pBall->bSpinApplied = 1;
    pBall->bHitTopArc = 1;
}

// Strikes the ball: Physics_GetShotData turns the club, the kind of shot, the power, the aim, the stance
// and the two directions of the swing into its velocity and spin (when it cannot, the ball is out of
// bounds). A putt, or any shot with the putter, starts on the ground, skidding; the others start in the
// air. Players 0 to 3 get the spot as the last one where their ball could be dropped.
void Physics_ShotImpact(Ball* pBall, int clubID, int shotTypeID, f32 shotPowerPercent, f32 shotAngle,
                        int stanceID, f32* clubFaceDirection, f32* strokeDirection) {
    LLMath_CopyVec(pBall->vPos, pBall->vStart);
    pBall->fTicksWithoutGround = 0.0f;
    pBall->lastDistFromInitShotPos = 0.0f;
    pBall->timeSinceLastCheck = 0.0f;
    pBall->forwardSpinOverride = 0.0f;
    pBall->sideSpinOverride = 0.0f;
    pBall->solidCollideCount = 0;
    pBall->nCollideCount = 0;
    pBall->bGotFirstSandPos = 0;
    if (!Physics_GetShotData(pBall, clubID, shotTypeID, shotPowerPercent, shotAngle, stanceID,
                             clubFaceDirection, strokeDirection, pBall->vVel, pBall->vSpin)) {
        Physics_OutOfBounds(pBall, 1);
        return;
    }
    if (shotTypeID == SHOT_TYPE_PUTT_e || clubID == CLUB_PUTTER_e) {
        pBall->bLanded = 1;
        pBall->bSpinApplied = 1;
        pBall->bHitTopArc = 1;
        pBall->nState = PHYSICS_BALLSTATE_BallRollingAndSlipping_e;
    } else {
        pBall->bLanded = 0;
        pBall->bSpinApplied = 0;
        pBall->bHitTopArc = 0;
        pBall->nState = PHYSICS_BALLSTATE_BallFlying_e;
    }
    pBall->fLieModifier = 0.0f;
    if (pBall->nPlayer >= 0 && pBall->nPlayer <= 3) {
        vec4flt_Copy3(pBall->vPos, gBallDropSpot[pBall->nPlayer]);
        vec4flt_Copy3(pBall->vPos, gBallPreferredLieSpot[pBall->nPlayer]);
    }
    if (pBall->nPlayer >= 0) {
        EVENT_Trigger(pBall->nPlayer, 10, pBall, !gbSimulating);
    }
}

// Keeps the spin the player puts in during the flight, each way -1 to 1 (anything outside is ignored),
// for the first bounce (Physics_ProcessCollision).
void Physics_SetSpin(Ball* pBall, f32 sideSpin, f32 forwardSpin) {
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
static void Physics_BallFlying(Ball* pBall, f32 deltaTime) {
    f32 tWind[4];
    f32 Ve[4];   // the velocity through the air
    f32 Ad[4];   // drag's acceleration
    f32 Ld[4];   // the direction of the lift
    f32 Al[4];   // the lift's acceleration, then the whole of it
    f32 cupPosition[4];
    f32 drag, fSpeed2, fSpin, fSpeed, lift, fLen, fInto, fExtra, ballAltitude, fK, fX, fZ;

    Wind_GetPhysicsWindVelocity(tWind);
    if (PLR_IsAIPlayer(pBall->nPlayer)) {
        tWind[0] = Physics_Clamp(tWind[0], -15.0f, 15.0f);
        tWind[1] = Physics_Clamp(tWind[1], -15.0f, 15.0f);
        tWind[2] = Physics_Clamp(tWind[2], -15.0f, 15.0f);
    }
    if (pBall->fHeight < FEET(25.0f)) {
        ballAltitude = pBall->fHeight;
        if (ballAltitude < 0.0f) {
            ballAltitude = 0.0f;
        }
        Vec3_Scale(0.75f * (ballAltitude / FEET(25.0f)) + 0.25f, tWind, tWind);
    }
    LLMath_AddScale3(pBall->vVel, tWind, -MPH_TO_INCHES_A_TICK(0.65f), Ve);
    fSpeed2 = LLMath_LengthSquared3(Ve);
    fSpeed  = Math_Sqrt(fSpeed2);
    fSpin   = Math_Sqrt(LLMath_LengthSquared3(pBall->vSpin));
    if (fSpeed != 0.0f) {
        drag = -(fSpeed2 * (AIR_FORCE_SCALE
                            * Physics_CalcAirCoefficient(0.225790471f, 0.0168940704f, -0.000348685688f,
                                                         0.000780952396f, fSpin, fSpeed))
                 / fSpeed);
    } else {
        drag = 0.0f;
    }
    Vec3_Scale(drag, Ve, Ad);
    lift = fSpeed2 * (AIR_FORCE_SCALE
                      * Physics_CalcAirCoefficient(0.0847342834f, 0.0407094695f, -0.000628289126f,
                                                   -0.000201047602f, fSpin, fSpeed));
    vec4flt_CrossProduct(pBall->vSpin, Ve, Ld);
    fLen = Math_Sqrt(LLMath_LengthSquared3(Ld));
    Vec3_Scale(fLen != 0.0f ? lift / fLen : 0.0f, Ld, Al);
    Ball_Vec3Add(Ad, Al, Al);
    Al[1] -= BALL_GRAVITY;
    if (!gbSimulating || gbSimFullCup) {
        LLMath_CopyVec(PIN(pBall), cupPosition);
        cupPosition[1] += BALL_RADIUS;
        if (LLMath_DistanceBetween3(cupPosition, pBall->vPos) < INCHES(2.25f)) {
            Al[1] -= 2.0f * BALL_GRAVITY;
        }
    }
    LLMath_AddScale3(pBall->vVel, Al, deltaTime, pBall->vVel);
    if (!pBall->bHitTopArc && pBall->nPlayer >= 0 && pBall->vVel[1] < 0.0f
        && pBall->vVel[1] - deltaTime * Al[1] >= 0.0f) {
        pBall->bHitTopArc = 1;
        EVENT_Trigger(pBall->nPlayer, 0x1C, pBall, !gbSimulating);
    }
    fInto = tWind[0] * pBall->vVel[0] + tWind[2] * pBall->vVel[2];
    if (fInto < 0.0f) {
        fK = deltaTime * fInto / LLMath_LengthSquared3(pBall->vVel);
        fX = fK * pBall->vVel[0];
        fZ = fK * pBall->vVel[2];
        fExtra = 0.3f * (f32)Math_Sqrt(fX * fX + fZ * fZ);
    } else {
        fExtra = 0.0f;
    }
    Vec3_Scale(1.0f - deltaTime * (0.003f * (1.0f + fExtra)), pBall->vSpin, pBall->vSpin);
}

// The player a ball belongs to, PHANTOM_SLOT for a ball with none.
static inline int Physics_GetBallOwner(Ball* pBall) {
    if (pBall->nPlayer >= 0) return pBall->nPlayer;
    return PHANTOM_SLOT;
}

// The ground under a rolling ball: its surface and its normal. With no ground below, ground up to about an
// inch above the ball counts. With none above either, a ball GM_IsBallOOB does not call out of bounds
// coasts on for up to two ticks as on flat ground (SURFACE_NO_GROUND). Otherwise it is out of bounds, and
// the answer is 0.
static u8 Physics_GetSurfaceInfo(Ball* pBall, const TGD_MaterialInfo** ppSurfaceInfo, f32* pSurfaceNormal) {
    const TGD_MaterialInfo* pSurfaceInfo;
    const TGD_MaterialInfo* pSurfaceInfo2;
    f32          surfaceNormal[4];
    f32          surfaceNormal2[4];
    f32          fAbove;
    int          nPlayer;
    Ter_GetEnclosingGroundData(pBall->pCourse, pBall->vPos, &gBallSupportingGroundHeight, &pSurfaceInfo,
                               surfaceNormal, &gBallCoveringGroundHeight, &pSurfaceInfo2, surfaceNormal2);
    gbBallGroundHeightsValid = 1;
    if (Physics_IsNoGround(gBallSupportingGroundHeight)) {
        if (!Physics_IsNoGround(gBallCoveringGroundHeight)) {
            fAbove = gBallCoveringGroundHeight - pBall->vPos[1];
        }
        if (Physics_IsNoGround(gBallCoveringGroundHeight) || fAbove > 0.028f) {
            nPlayer = Physics_GetBallOwner(pBall);
            if (Physics_IsNoGround(gBallCoveringGroundHeight) && pBall->fTicksWithoutGround < 2.0f
                && !GM_IsBallOOB(nPlayer, pBall)) {
                if (pBall->nSurface < 0 || pBall->nSurface < NUM_SURFACE_TYPES) {
                    pBall->nSurface = SURFACE_NO_GROUND;
                }
                pSurfaceInfo = &gSurfaceTypes[pBall->nSurface];
                gBallSupportingGroundHeight = pBall->vPrev[1] - BALL_RADIUS - INCHES(0.05f);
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
static void Physics_BallRollingandSlipping(Ball* pBall, f32 deltaTime) {
    f32          surfaceNormal[4];
    f32          Ac[4];   // gravity's acceleration along the ground
    f32          T[4];    // the velocity without its part into the ground
    f32          Nt[4];   // the direction of travel along the ground
    f32          Aa[4];   // the spin that friction adds
    const TGD_MaterialInfo* pSurfaceInfo;
    f32          fPull, fDot, fFriction;
    if (!Physics_GetSurfaceInfo(pBall, &pSurfaceInfo, surfaceNormal)) return;
    pBall->nSurface = MaterialTypes_getMaterialID(pSurfaceInfo);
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
    LLMath_AddScale3(pBall->vVel, surfaceNormal, -LLMath_DotProduct3(pBall->vVel, surfaceNormal), T);
    LLMath_Normalize3(T, Nt);
    Vec3_Scale(Math_Sqrt(LLMath_LengthSquared3(pBall->vVel)), Nt, pBall->vVel);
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
    vec4flt_CrossProduct(Nt, surfaceNormal, Aa);
    Vec3_Scale(fFriction, Aa, Aa);
    LLMath_AddScale3(pBall->vVel, Ac, deltaTime, pBall->vVel);
    LLMath_AddScale3(pBall->vSpin, Aa, deltaTime, pBall->vSpin);
    deltaTime = Math_Sqrt(LLMath_LengthSquared3(pBall->vVel));   // the tick is done: now the speed
    if (REAL_BALL_RADIUS * (f32)Math_Sqrt(LLMath_LengthSquared3(pBall->vSpin)) >= deltaTime) {
        pBall->nState = PHYSICS_BALLSTATE_BallPureRolling_e;
    }
    if (pBall->nPlayer >= 0) {
        PsBallFx_TriggerTrail(pBall, pBall->nPlayer);
    }
}

// Turns a pair of the velocity's axes, and the same pair of the spin's, back by an angle.
static inline void Physics_TurnBack(f32* pVelA, f32* pVelB, f32* pSpinA, f32* pSpinB, f32 fAngle) {
    f32 fSin = sinf(-fAngle);
    f32 fCos = cosf(-fAngle);
    Ball_RotatePair(pVelA, pVelB, fSin, fCos);
    Ball_RotatePair(pSpinA, pSpinB, fSin, fCos);
}

// The ball hits a surface: gives it its velocity and spin after the bounce, and sets it rolling when
// little of the bounce is left. surfaceNormal comes back bent toward the ball by how far it sank in.
// The bounce is worked out with the bent normal turned straight up and the ball's slide at the point of
// contact turned onto z, then turned back. A negative restitution marks the parts of trees that a ball
// flies through, slowed. Returns the square of the speed into the surface.
static f32 Physics_HandleCollision(Ball* pBall, f32* surfaceNormal, TGD_MaterialInfo* pSurfaceInfo) {
    f32 bTemp[4];   // from the normal to the way back along the path; then the bent normal, turned
    f32 R[4];       // from the ball's center to the point of contact
    f32 Vc[4];      // the ball's velocity at that point
    f32 Vt[4];      // its part along the surface: the slide
    f32 Nt[4];      // the slide's direction
    f32 Pnt[4];     // the blow the ball takes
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
    pBall->nCollideCount++;
    if (pSurfaceInfo->lieID == SURFCLASS_WATER_e || pSurfaceInfo->lieID == SURFCLASS_WATER_OOB_e) {
        Vec3_Scale(0.25f, pBall->vSpin, pBall->vSpin);
    } else {
        fRimX = REAL_BALL_RADIUS * pBall->vSpin[0];
        fRimZ = REAL_BALL_RADIUS * pBall->vSpin[2];
        fRimX = fRimX * fRimX;
        fRimZ = fRimZ * fRimZ;
        fRimSpeed = Math_Sqrt(fRimX + fRimZ);
        fGroundSpeed = Math_Sqrt(pBall->vVel[0] * pBall->vVel[0] + pBall->vVel[2] * pBall->vVel[2]);
        if (fGroundSpeed < MPH_TO_INCHES_A_TICK(18.0f)) {
            if (fRimSpeed > MPH_TO_INCHES_A_TICK(10.0f)) {
                Vec3_Scale(MPH_TO_INCHES_A_TICK(10.0f) / fRimSpeed, pBall->vSpin, pBall->vSpin);
            }
        } else if (fRimSpeed > fGroundSpeed) {
            Vec3_Scale(fGroundSpeed / fRimSpeed, pBall->vSpin, pBall->vSpin);
        }
    }

    // A surface facing down: everything is turned over, and back at the end.
    upsideDownCollison = 0;
    if (surfaceNormal[1] < 0.0f) {
        Ball_Vec3Negate(surfaceNormal, surfaceNormal);
        Ball_Vec3Negate(pBall->vVel, pBall->vVel);
        Ball_Vec3Negate(pBall->vSpin, pBall->vSpin);
        upsideDownCollison = 1;
    }

    // Bend the normal toward the ball: more for a fast ball, soft ground (a low terminalVy, wet turf) and
    // a high surfaceFriction, which counts less in the rough. Past a full bend it points straight back.
    VMag  = Math_Sqrt(LLMath_LengthSquared3(pBall->vVel));
    NvMag = LLMath_DotProduct3(pBall->vVel, surfaceNormal);
    fImpactSqr = (surfaceNormal[0] * NvMag) * (surfaceNormal[0] * NvMag)
                 + (surfaceNormal[1] * NvMag) * (surfaceNormal[1] * NvMag)
                 + (surfaceNormal[2] * NvMag) * (surfaceNormal[2] * NvMag);
    LLMath_AddScale3(surfaceNormal, pBall->vVel, 1.0f / VMag, bTemp);
    Ball_Vec3Negate(bTemp, bTemp);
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
        Ball_Vec3Negate(pBall->vVel, surfaceNormal);
    } else if (fBent != 0.0f) {
        LLMath_AddScale3(surfaceNormal, bTemp, soilFactor / fBent, surfaceNormal);
    }
    LLMath_Normalize3(surfaceNormal, surfaceNormal);

    // The slide at the point of contact.
    Vec3_Scale(-REAL_BALL_RADIUS, surfaceNormal, R);
    vec4flt_CrossProduct(pBall->vSpin, R, Vc);
    Ball_Vec3Add(Vc, pBall->vVel, Vc);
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
    bTemp[0] = Ball_RotatePairFirst(surfaceNormal[0], surfaceNormal[1], sinBankAngle, cosBankAngle);
    bTemp[1] = Ball_RotatePairSecond(surfaceNormal[1], surfaceNormal[0], sinBankAngle, cosBankAngle);
    bTemp[2] = surfaceNormal[2];
    NvMag           = Ball_RotatePairFirst(Nt[0], Nt[1], sinBankAngle, cosBankAngle);
    surfaceFriction = Ball_RotatePairSecond(Nt[1], Nt[0], sinBankAngle, cosBankAngle);
    fSlideZ         = Nt[2];
    Ball_RotatePair(&pBall->vVel[0], &pBall->vVel[1], sinBankAngle, cosBankAngle);
    Ball_RotatePair(&pBall->vSpin[0], &pBall->vSpin[1], sinBankAngle, cosBankAngle);
    pitchAngle = -atan2f(bTemp[2], bTemp[1]);
    sinPitch = sinf(pitchAngle);
    cosPitch = cosf(pitchAngle);
    surfaceFriction = Ball_RotatePairFirst(surfaceFriction, fSlideZ, sinPitch, cosPitch);
    fSlideZ         = Ball_RotatePairSecond(fSlideZ, surfaceFriction, sinPitch, cosPitch);
    Ball_RotatePair(&pBall->vVel[1], &pBall->vVel[2], sinPitch, cosPitch);
    Ball_RotatePair(&pBall->vSpin[1], &pBall->vSpin[2], sinPitch, cosPitch);
    headingAngle = atan2f(NvMag, fSlideZ);
    sinHeading = sinf(headingAngle);
    cosHeading = cosf(headingAngle);
    Ball_RotatePair(&pBall->vVel[0], &pBall->vVel[2], sinHeading, cosHeading);
    Ball_RotatePair(&pBall->vSpin[0], &pBall->vSpin[2], sinHeading, cosHeading);

    // How much of the speed into the surface comes back. In a tree (not in a rehearsal or for a perfect
    // shot) a random part moves the restitution by up to 0.75 of what it has above -1, where the ball would
    // go straight through, and LUCK moves it that way; at The Predator it starts halfway there.
    Pnt[0] = SLIDE_STOP_MASS * (REAL_BALL_RADIUS * pBall->vSpin[2] + pBall->vVel[0]);
    restitution = pSurfaceInfo->restitution;
    if (restitution > 0.5f && restitution < 1.0f) {
        restitution = 0.5f;
    }
    if (restitution < 0.0f) {
        if (!(gbSimulating || gbNoRandomRolls || pBall->nPlayer == PHANTOM_SLOT ||
              (pBall->nPlayer >= 0 && pBall->nPlayer <= 3 && gPlayers[pBall->nPlayer].perfect))) {
            fLuck = 1.0f - 2.0f * Misc_RandFuncf(RANDOM_GAME);
            fLuck -= 0.005f * PLR_GetStat(&gPlayers[pBall->nPlayer], ATTR_LUCK, ATTR_TOTAL);
            if (fLuck < -1.0f) {
                fLuck = -1.0f;
            }
            if (Game_GetCourse() == COURSE_PREDATOR) {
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
    } else if (pBall->fSpeed < MPH(5.0f)) {
        fBounce = 0.0f;
    }
    Pnt[1] = BALL_MASS * (fBounce * pBall->vVel[1]);

    // The blow along the surface is what would end the slide, held to what the surface's grip allows.
    Pnt[2] = SLIDE_STOP_MASS * (pBall->vVel[2] - REAL_BALL_RADIUS * pBall->vSpin[0]);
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
    LLMath_AddScale3(pBall->vVel, Pnt, -1.0f / BALL_MASS, pBall->vVel);
    if (restitution >= 0.0f) {
        pBall->vSpin[0] = (REAL_BALL_RADIUS / BALL_INERTIA) * Pnt[2] + pBall->vSpin[0];
        pBall->vSpin[2] = (REAL_BALL_RADIUS / BALL_INERTIA) * Pnt[0] + pBall->vSpin[2];
    } else {
        Vec3_Scale(1.0f + restitution, pBall->vSpin, pBall->vSpin);
    }
    if (pSurfaceInfo->lieID == SURFCLASS_ROUGH_e || pSurfaceInfo->lieID == SURFCLASS_THICK_ROUGH_e) {
        if (pSurfaceInfo->lieID == SURFCLASS_ROUGH_e) {
            fKeep = 0.8f;
        } else {
            fKeep = 0.6f;
        }
        Vec3_Scale(fKeep, pBall->vVel, pBall->vVel);
        Vec3_Scale(fKeep, pBall->vSpin, pBall->vSpin);
    }

    // Little bounce left: the ball rolls. On turf that is not soaked, more than 63 yd from where it was
    // hit and within its first five solid bounces, its backspin checks it or draws it back; a tenth as
    // much when the player put spin in or it has no backspin.
    if (pSurfaceInfo != NULL && pSurfaceInfo->restitution >= 0.0f
        && pBall->vVel[1] < MPH_TO_INCHES_A_TICK(2.3f)
        && (f32)Math_Sqrt(pBall->vVel[0] * pBall->vVel[0] + pBall->vVel[2] * pBall->vVel[2])
               < MPH_TO_INCHES_A_TICK(6.5f)) {
        if (pBall->solidCollideCount < 6
            && (pSurfaceInfo->lieID == SURFCLASS_FRINGE_e || pSurfaceInfo->lieID == SURFCLASS_GREEN_e
                || pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e)
            && gTurfSpeedScale[gTurfSetting] > 0.7f
            && (f32)Math_Sqrt((pBall->vPos[0] - pBall->vStart[0]) * (pBall->vPos[0] - pBall->vStart[0])
                              + (pBall->vPos[2] - pBall->vStart[2]) * (pBall->vPos[2] - pBall->vStart[2]))
                   > 63.0f) {
            fCheck = (40.0f / 3.0f) * (0.3f * pSurfaceInfo->grip);
            if (pBall->sideSpinOverride || pBall->forwardSpinOverride) {
                fCheck *= 0.1f;
            } else if (-REAL_BALL_RADIUS * (pBall->vVel[0] * pBall->vSpin[2])
                           + -REAL_BALL_RADIUS * (pBall->vVel[2] * -pBall->vSpin[0]) >= 0.0f) {
                fCheck *= 0.1f;
            }
            pBall->vVel[0] = pBall->vVel[0] - fCheck * (-REAL_BALL_RADIUS * -pBall->vSpin[2]);
            pBall->vVel[2] = pBall->vVel[2] - fCheck * (-REAL_BALL_RADIUS * pBall->vSpin[0]);
        }
        if (pBall->nState != PHYSICS_BALLSTATE_BallPureRolling_e) {
            pBall->nState   = PHYSICS_BALLSTATE_BallPureRolling_e;
            pBall->nSurface = MaterialTypes_getMaterialID(pSurfaceInfo);
        }
    }

    Physics_TurnBack(&pBall->vVel[0], &pBall->vVel[2], &pBall->vSpin[0], &pBall->vSpin[2], headingAngle);
    Physics_TurnBack(&pBall->vVel[1], &pBall->vVel[2], &pBall->vSpin[1], &pBall->vSpin[2], pitchAngle);
    Physics_TurnBack(&pBall->vVel[0], &pBall->vVel[1], &pBall->vSpin[0], &pBall->vSpin[1], bankAngle);

    // Turf takes up to 35% of the rise, the more the slower the ball came in.
    if (pSurfaceInfo != NULL && pSurfaceInfo->restitution >= 0.0f
        && (pSurfaceInfo->lieID == SURFCLASS_FRINGE_e || pSurfaceInfo->lieID == SURFCLASS_GREEN_e
            || pSurfaceInfo->lieID == SURFCLASS_FAIRWAY_e)
        && pSurfaceInfo->terminalVy <= 80.0f && VMag < pSurfaceInfo->terminalVy) {
        pBall->vVel[1] *= 1.0f - 0.35f * ((pSurfaceInfo->terminalVy - VMag) / pSurfaceInfo->terminalVy);
    }
    if (upsideDownCollison) {
        Ball_Vec3Negate(surfaceNormal, surfaceNormal);
        Ball_Vec3Negate(pBall->vVel, pBall->vVel);
        Ball_Vec3Negate(pBall->vSpin, pBall->vSpin);
    }
    return fImpactSqr;
}

// What a ball on the ground ran into in the last tick: within 10 ft of the pin only the flagstick is
// tested, farther away the course's objects and the ground that collides like one
// (MATERIAL_COLLIDES_AS_OBJECT). On a hit it bounces (Physics_HandleCollision), from the hit point unless
// it flies through, and the answer is 1. More than 600 yd from where it was hit it is out of bounds.
static u8 Physics_CheckObjectCollisions(Ball* pBall, f32 deltaTime) {
    f32          collisionLocation[4];
    f32          surfaceNormal[4];
    f32          oldLocation[4];
    f32          newLocation[4];
    TGD_ObjectInstanceInfo* pSurfaceObject;
    const TGD_MaterialInfo* pSurfaceInfo;
    if (pBall->pCourse == NULL) return 0;
    vec4flt_Copy3(pBall->vPrev, oldLocation);
    oldLocation[1] -= BALL_RADIUS;
    vec4flt_Copy3(pBall->vPos, newLocation);
    newLocation[1] -= BALL_RADIUS;
    if (LLMath_SquareDistanceBetween3(newLocation, pBall->vStart) > 600.0f * 600.0f) {
        Physics_OutOfBounds(pBall, 1);
        return 0;
    }
    if (pBall->nSurface < 0 || pBall->nSurface >= NUM_SURFACE_TYPES) return 0;
    pSurfaceInfo = &gSurfaceTypes[pBall->nSurface];
    if (LLMath_SquareDistanceBetween3(PIN(pBall), pBall->vPos) > FEET(10.0f) * FEET(10.0f)) {
        if (!Ter_CheckForObjectCollision(pBall->pCourse, oldLocation, newLocation, collisionLocation,
                                         surfaceNormal, &pSurfaceInfo, &pSurfaceObject)) {
            return 0;
        }
    } else {
        if (!Ter_CheckForPinCollision(pBall->pCourse, pBall->nPlayer, oldLocation, newLocation,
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
        vec4flt_Copy3(collisionLocation, pBall->vPos);
        pBall->vPos[1] += BALL_RADIUS + INCHES(0.05f);
    }
    pBall->pHitSurface = pSurfaceInfo;
    pBall->pHitObject = pSurfaceObject;
    BALL_LANDING_EVENTS(pBall, pSurfaceInfo, pSurfaceObject);
    Physics_HandleCollision(pBall, surfaceNormal, (TGD_MaterialInfo*)pSurfaceInfo);
    if (pSurfaceInfo->restitution >= 0.0f) {
        vec4flt_Copy3(pBall->vPos, pBall->vPrev);
        LLMath_AddScale3(pBall->vPos, pBall->vVel, INCHES(1.0f / 3000.0f), pBall->vPos);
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
static void Physics_SetLie(Ball* pBall, const TGD_MaterialInfo* pSurfaceInfo) {
    const TGD_MaterialInfo* pLie;
    u32          luckRating;
    u32          randValue;
    int          tempLuckRating;
    f32          buryModifier;
    u32          posNeg;
    pBall->nSurface = MaterialTypes_getMaterialID(pSurfaceInfo);
    luckRating = 0;
    if (pBall->nPlayer >= 0 && pBall->nPlayer <= 3) {
        tempLuckRating = PLR_GetStat(&gPlayers[pBall->nPlayer], ATTR_LUCK, ATTR_TOTAL);
        if (tempLuckRating < 0) {
            luckRating = 0;
        } else {
            luckRating = tempLuckRating > 110 ? 110 : tempLuckRating;
        }
    }
    switch (pSurfaceInfo->lieID) {
    case SURFCLASS_TEE_e:
    case SURFCLASS_FAIRWAY_e:
        pBall->nLie = LIE_FAIRWAY_e;
        break;
    case SURFCLASS_GREEN_e:
    case SURFCLASS_CUP_GREEN_e:
        pBall->nLie = LIE_GREEN_e;
        break;
    case SURFCLASS_FRINGE_e:
        pBall->nLie = LIE_FRINGE_e;
        break;
    case SURFCLASS_ROUGH_e:
        if (pBall->nSurface == SURFACE_ROUGH_KEEPS_ROW) {
            pBall->nLie = LIE_ROUGH_e;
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
                pBall->nLie     = LIE_ROUGH_HIGH_e;
                pBall->nSurface = SURFACE_ROUGH_HIGH;
                break;
            }
        default:
            pBall->nLie     = LIE_ROUGH_e;
            pBall->nSurface = SURFACE_ROUGH;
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
        pBall->nLie     = LIE_THICK_ROUGH_e;
        pBall->nSurface = SURFACE_THICK_ROUGH;
        break;
    case SURFCLASS_SAND_e:
    case SURFCLASS_SAND_KEEPS_ROW_e:
        if (gbSimulating || gbNoRandomRolls) {
            randValue = 0;
        } else {
            randValue = Misc_RandFunc(RANDOM_GAME);
        }
        if (!pBall->bGotFirstSandPos
            || fabsf(pBall->vPos[0] - pBall->firstSandPosition[0]) >= INCHES(6.0f)
            || fabsf(pBall->vPos[1] - pBall->firstSandPosition[1]) >= INCHES(6.0f)
            || fabsf(pBall->vPos[2] - pBall->firstSandPosition[2]) >= INCHES(6.0f)
            || pBall->firstSandVMag < 5.0f) {
            if ((randValue & 127) < 16 - luckRating / 16) {
                randValue >>= 8;
                goto deep;   // fake match: the original shares each sand lie's code; no helper gives it
            }
        high:
            pBall->nLie     = LIE_SAND_HIGH_e;
            pBall->nSurface = SURFACE_SAND_HIGH;
        } else if (pBall->firstSandVMag < 6.0f) {
        medium:
            if ((randValue & 127) < luckRating / 4) {
                goto high;   // fake match: as above
            }
            pBall->nLie     = LIE_SAND_MEDIUM_e;
            pBall->nSurface = SURFACE_SAND_MEDIUM;
        } else {
        deep:
            if ((randValue & 127) < luckRating / 4 + 16) {
                randValue >>= 8;
                goto medium;   // fake match: as above
            }
            pBall->nLie     = LIE_SAND_DEEP_e;
            pBall->nSurface = SURFACE_SAND_DEEP;
        }
        if (pSurfaceInfo->lieID == SURFCLASS_SAND_KEEPS_ROW_e) {
            pBall->nSurface = SURFACE_SAND_KEEPS_ROW;
        }
        break;
    case SURFCLASS_WATER_e:
    case SURFCLASS_WATER_OOB_e:
        pBall->nLie = LIE_WATER_e;
        break;
    case SURFCLASS_CARTPATH_e:
        pBall->nLie = LIE_CARTPATH_e;
        break;
    case SURFCLASS_CUP_e:
        pBall->bHoled = 1;
        if (pBall->nLie != LIE_INCUP_e) {
            pBall->nLie = LIE_INCUP_e;
            if (pBall->nPlayer >= 0) {
                EVENT_Trigger(pBall->nPlayer, 0x21, pBall, !gbSimulating);
            }
        }
        break;
    default:
        pBall->nLie = LIE_MISC_e;
        break;
    }
    pBall->nLieAngle = 0;
    pBall->fLieModifier = 0.0f;
    if (pBall->nSurface >= 0 && pBall->nSurface < NUM_SURFACE_TYPES) {
        pLie = &gSurfaceTypes[pBall->nSurface];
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
            pBall->fLieModifier = buryModifier;
        }
    }
}

// The stick spin's weight, 1 - solidCollideCount.
static inline f32 Ball_SpinKeep(Ball* pBall) {
    return (f32)(1 - pBall->solidCollideCount);
}

// The ball has hit something (a surface, or an object as SURFACE_OBJECT). A tree (SURFCLASS_TREE_e)
// tilts the hit normal by 12..19 degrees on two axes - negative unless the roll's low 5 bits are 0,
// so almost always negative; a sim, gbNoRandomRolls, the phantom or a perfect shot rolls 0 (+12, +12).
// The ball is put at the hit point (backed off along its velocity on a solid surface), a fraction
// of the tick used is returned in *pFrac, a hit on SURFACE_OUT_OF_BOUNDS is a hazard, and gravity
// is given back for the part of the tick not flown. First bounce of a shot in flight: event 0x1D,
// and the spin stick's input becomes the ball's spin (backspin x (1.9 - green setting), side x
// (1.95 - green setting)), turned to the direction of travel; event 0x1F.
static u8 Physics_ProcessCollision(Ball* pBall, f32* pHit, f32* pNormal, const TGD_MaterialInfo* pSurface,
                                   TGD_ObjectInstanceInfo* pObj, f32* pFrac, f32 fTicks) {
    f32 vSpin[4];
    f32 fSin, fCos;
    s32 r;
    int nA, nB;
    f32 fPrev, fNow, fBack, fAngle, fS, fC;
    if (pSurface->lieID == SURFCLASS_TREE_e) {
        if (gbSimulating || gbNoRandomRolls || pBall->nPlayer == PHANTOM_SLOT ||
            (pBall->nPlayer >= 0 && pBall->nPlayer <= 3 && gPlayers[pBall->nPlayer].perfect)) {
            r = 0;
        } else {
            r = Misc_RandFunc(RANDOM_GAME);
        }
        nA = (r & 7) + 12;
        if (r & 31) {
            nA = -nA;
        }
        r >>= 8;
        nB = (r & 7) + 12;
        if (r & 31) {
            nB = -nB;
        }
        LLMath_Normalize3(pNormal, pNormal);
        Ball_SinCos(0.017453292f * nA, &fSin, &fCos);
        Ball_RotatePair(&pNormal[0], &pNormal[1], fSin, fCos);
        Ball_SinCos(0.017453292f * nB, &fSin, &fCos);
        Ball_RotatePair(&pNormal[2], &pNormal[1], fSin, fCos);
    }
    LLMath_Normalize3(pNormal, pNormal);
    pHit[1] += BALL_RADIUS;
    if (pNormal[1] > 0.0f) {
        pHit[1] += 0.0013888889f;
    }
    fPrev = LLMath_DistanceBetween3(pBall->vPrev, pBall->vPos);
    fNow  = LLMath_DistanceBetween3(pBall->vPrev, pHit);
    if (fPrev <= 2.77777799e-05f) {
        fPrev = 2.77777799e-05f;
    }
    if (fPrev < fNow) {
        fPrev = 2.77777799e-05f + fNow;
    }
    if (fPrev != 0.0f) {
        *pFrac = fNow / fPrev;
        if (*pFrac > 0.97f) {
            *pFrac = 0.97f;
        }
    } else {
        *pFrac = 0.97f;
    }
    vec4flt_Copy3(pHit, pBall->vPos);
    if (pSurface->restitution >= 0.0f) {
        LLMath_AddScale3(pBall->vPos, pBall->vVel, -9.25925906e-06f, pBall->vPos);
    }
    if (pSurface->lieID == SURFCLASS_NOT_PLAYABLE_e && pSurface == &gSurfaceTypes[SURFACE_OUT_OF_BOUNDS]) {
        Physics_OutOfBounds(pBall, 1);
        return 0;
    }
    if (pNormal[1] >= 0.0f && pBall->vVel[1] < 0.0f) {
        pBall->vVel[1] += (1.05f - *pFrac) * (BALL_GRAVITY * fTicks);
        if (pBall->vVel[1] >= 0.0f) {
            pBall->vVel[1] = -0.000178616669f;
        }
    }
    pBall->pHitSurface = pSurface;
    pBall->pHitObject  = pObj;
    if (pSurface->restitution >= 0.0f && !pBall->bLanded && pBall->nPlayer >= 0
        && pBall->nState == PHYSICS_BALLSTATE_BallFlying_e) {
        if (!pBall->bLanded) {
            pBall->bLanded = 1;
            EVENT_Trigger(pBall->nPlayer, 0x1D, pBall, !gbSimulating);
        }
        if (pBall->sideSpinOverride != 0.0f || pBall->forwardSpinOverride != 0.0f) {
            fBack = pBall->forwardSpinOverride;
            if (fBack < 0.0f) {
                fBack *= 1.9f - gGreenSpeedScale[gGreenSpeedSetting];
            }
            vSpin[0] = fBack * Ball_SpinKeep(pBall);
            vSpin[1] = 0.0f;
            fPrev = pBall->sideSpinOverride;
            fPrev *= 1.95f - gGreenSpeedScale[gGreenSpeedSetting];
            vSpin[2] = fPrev * Ball_SpinKeep(pBall);
            fAngle = -atan2f(pBall->vVel[0], pBall->vVel[2]);
            fS = sinf(fAngle);
            fC = cosf(fAngle);
            Ball_RotatePair(&vSpin[0], &vSpin[2], fS, fC);
            vec4flt_Copy3(vSpin, pBall->vSpin);
        }
        pBall->bSpinApplied = 1;
        EVENT_Trigger(pBall->nPlayer, 0x1F, pBall, !gbSimulating);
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
// further off center and the harder it hit.
static u8 Physics_CheckAnimalHit(Ball* pBall, DynObj* pObj, f32* pHit, f32* pNormal) {
    DynObjAnimal* pAnimal = (DynObjAnimal*)pObj;
    f32 vCenter[4];
    f32 fRadius;
    f32 fDZ, fDist2;
    if (pAnimal->base.nType != DYNOBJ_TYPE_ANIMAL) return 1;
    if (0.0f != pAnimal->fSpinSpeed) return 0;
    fDist2 = (pHit[0] - pBall->vPos[0]) * (pHit[0] - pBall->vPos[0])
             + (pHit[2] - pBall->vPos[2]) * (pHit[2] - pBall->vPos[2]);
    DynObj_GetBoundingSphere(&pAnimal->base, vCenter, &fRadius);
    if (fRadius < 0.027777778f || fDist2 >= fRadius * fRadius + 0.444444478f) return 0;
    fDZ = vCenter[2] - pBall->vPos[2];
    if (fabsf(fDZ) > 0.222222224f) return 0;
    pNormal[1] = 0.0f;
    pNormal[0] = 0.0f;
    if (fDZ <= 0.0f) {
        pNormal[2] = 1.0f;
        pHit[2]    = vCenter[2] - 0.222222224f;
    } else {
        pNormal[2] = -1.0f;
        pHit[2]    = 0.222222224f + vCenter[2];
    }
    pHit[0] = pBall->vPos[0];
    pHit[1] = pBall->vPos[1];
    if (!gbSimulating) {
        fDZ = 18.849556f;
        fDZ = fDZ * ((vCenter[0] - pBall->vPos[0]) / fRadius);
        fDZ = fDZ * (pBall->fSpeed / 29.333334f);
        pAnimal->fSpinSpeed = -fDZ;
    }
    return 1;
}

// Did the ball hit a dynamic object this tick? DynObj_FindBallHit finds the object the ball is now in
// (the one nearest where it was last tick, if several), Physics_CheckAnimalHit and
// Physics_ProcessCollision decide; then event 0x27 and the bounce off it as SURFACE_OBJECT. Returns 1
// on a hit.
static u8 Physics_CheckDynObjCollisions(Ball* pBall, f32 fTicks) {
    f32          vHit[4];
    f32          vNormal[4];
    f32          vFrom[4];
    f32          vTo[4];
    DynObj*      pObj;
    f32          fFrac;
    const TGD_MaterialInfo* pSurface;
    vec4flt_Copy3(pBall->vPrev, vFrom);
    vFrom[1] -= BALL_RADIUS;
    vec4flt_Copy3(pBall->vPos, vTo);
    vTo[1] -= BALL_RADIUS;
    if (!DynObj_FindBallHit(pBall->nPlayer, vTo, vFrom, vHit, vNormal, &pObj)) return 0;
    if (!Physics_CheckAnimalHit(pBall, pObj, vHit, vNormal)) return 0;
    pSurface = &gSurfaceTypes[SURFACE_OBJECT];
    if (!Physics_ProcessCollision(pBall, vHit, vNormal, pSurface, NULL, &fFrac, fTicks)) return 0;
    if (pBall->nPlayer >= 0) {
        pBall->pHitActor = pObj;
        EVENT_Trigger(pBall->nPlayer, 0x27, pBall, !gbSimulating);
    }
    Physics_HandleCollision(pBall, vNormal, (TGD_MaterialInfo*)pSurface);
    return 1;
}

// Keep a ball that is on the ground on the ground: find the ground under it (no ground at all:
// hazard). Unless settling, Physics_CheckObjectCollisions may throw it back into the air. More than
// 1.68 in above the ground: take the other ground height if it is within 2.5 in, else look again once, else
// (unless settling) it is in the air. Then sit it on the ground.
static void Physics_FixBallHeight(Ball* pBall, u8 bSettle, f32 fTicks) {
    u8  bRetried;
    f32 fGround;
    if (pBall->bHoled || pBall->nState == PHYSICS_BALLSTATE_BallFlying_e) return;
    bRetried = 0;
    for (;;) {
        if (!gbBallGroundHeightsValid) {
            Ter_GetEnclosingGroundHeight(pBall->pCourse, pBall->vPos, &gBallSupportingGroundHeight,
                                         &gBallCoveringGroundHeight);
        }
        fGround = gBallSupportingGroundHeight;
        if (fGround < -60000.0f) {
            fGround = gBallCoveringGroundHeight;
            if (fGround < -60000.0f) {
                Physics_OutOfBounds(pBall, 1);
                return;
            }
        }
        if (!bSettle && Physics_CheckObjectCollisions(pBall, fTicks)) {
            pBall->nState = PHYSICS_BALLSTATE_BallFlying_e;
            return;
        }
        if (pBall->vPos[1] - fGround > 0.0466666669f) {
            if (pBall->nSurface != SURFACE_CUP && !(gBallCoveringGroundHeight < -60000.0f)
                && gBallCoveringGroundHeight - pBall->vPos[1] <= 0.07f) {
                fGround = gBallCoveringGroundHeight;
            } else if (!bRetried) {
                bRetried     = 1;
                gbBallGroundHeightsValid = 0;
                continue;
            } else if (!bSettle) {
                pBall->nState = PHYSICS_BALLSTATE_BallFlying_e;
                return;
            }
        }
        break;
    }
    pBall->vPos[1] = 0.0013888889f + (BALL_RADIUS + fGround);
}

// The ball has stopped. Holed: LIE_INCUP_e, events 0x21 and 0x20. Otherwise it is settled
// (Physics_FixBallHeight) and given the lie of the surface under it or, with no surface at all, it
// is a hazard.
static void Physics_StopBall(Ball* pBall) {
    const TGD_MaterialInfo* pSurface;
    if (pBall->bHoled) {
        pBall->nState    = PHYSICS_BALLSTATE_BallWaiting_e;
        pBall->nLie      = LIE_INCUP_e;
        pBall->nLieAngle = 0;
        if (pBall->nPlayer >= 0) {
            EVENT_Trigger(pBall->nPlayer, 0x21, pBall, !gbSimulating);
            EVENT_Trigger(pBall->nPlayer, 0x20, pBall, !gbSimulating);
        }
        return;
    }
    Physics_FixBallHeight(pBall, 1, 0.0f);
    pSurface = Ter_GetSupportingWorldMaterial(pBall->pCourse, pBall->vPos);
    if (pSurface == NULL) {
        Physics_OutOfBounds(pBall, 1);
        return;
    }
    if (0.375f != pSurface->precession) {
        pSurface = &gSurfaceTypes[SURFACE_FAIRWAY];
    }
    pBall->nState = PHYSICS_BALLSTATE_BallWaiting_e;
    Physics_SetLie(pBall, pSurface);
    if (pBall->nPlayer >= 0) {
        EVENT_Trigger(pBall->nPlayer, 0x20, pBall, !gbSimulating);
    }
}

// A ball in the air meets the ground. Out of bounds (600 yd) is a hazard.
// Ter_CheckForWorldCollision finds the hit; Physics_ProcessCollision handles it; landing events;
// the flagstick (SURFACE_FLAGSTICK) kills spin; the bounce (Physics_HandleCollision) - on
// SURFCLASS_SAND_e the first landing point and impact are kept for the lie. On a cup surface, or
// the flagstick within 2 yd of the pin, more than 2.5 in below the pin: holed. Then the ball flies
// on for the rest of the tick (Ter_CheckForSolidWorldCollision for a second hit). Water:
// SURFACE_WATER_1, SURFACE_WATER_2 and SURFACE_WATER_OOB let a ball that bounces up faster than
// 10 mph and moves on more than 1.71 x that (and over 20 mph) skip, its rise quartered; anything else
// is a hazard.
static u8 Physics_CheckTerrainCollisions(Ball* pBall, f32 fTicks) {
    f32          vHit[4];
    f32          vNormal[4];
    f32          vFrom[4];
    f32          vTo[4];
    f32          fFrac;
    const TGD_MaterialInfo* pSurface;
    TGD_ObjectInstanceInfo* pObj;
    u8           bOut;
    int          nIndex;
    f32          fImpact, fAcross;
    if (pBall->pCourse == NULL) return 0;
    vec4flt_Copy3(pBall->vPrev, vFrom);
    vFrom[1] -= BALL_RADIUS;
    vec4flt_Copy3(pBall->vPos, vTo);
    vTo[1] -= BALL_RADIUS;
    if (LLMath_SquareDistanceBetween3(vTo, pBall->vStart) > 360000.0f) {
        Physics_OutOfBounds(pBall, 1);
        return 0;
    }
    if (!Ter_CheckForWorldCollision(pBall->pCourse, pBall->nPlayer, vFrom, vTo, vHit, vNormal, &pSurface,
                                    &pObj, &bOut)) {
        return 0;
    }
    if (pSurface == NULL) return 0;
    if (0.375f != pSurface->precession) {
        pSurface = &gSurfaceTypes[SURFACE_FAIRWAY];
    }
    if ((pSurface->flags & MATERIAL_TREE) && pSurface->restitution < 0.0f && bOut <= 1) return 0;
    if (!Physics_ProcessCollision(pBall, vHit, vNormal, pSurface, pObj, &fFrac, fTicks)) return 0;
    BALL_LANDING_EVENTS(pBall, pSurface, pObj);
    nIndex = MaterialTypes_getMaterialID(pSurface);
    if (nIndex == SURFACE_FLAGSTICK) {
        pBall->vSpin[0] = 0.0f;
        pBall->vSpin[1] = 0.0f;
        pBall->vSpin[2] = 0.0f;
    }
    fImpact = Physics_HandleCollision(pBall, vNormal, (TGD_MaterialInfo*)pSurface);
    if (pSurface->lieID == SURFCLASS_SAND_e && !pBall->bGotFirstSandPos) {
        pBall->bGotFirstSandPos       = 1;
        pBall->firstSandVMag = Math_Sqrt(fImpact);
        vec4flt_Copy3(pBall->vPos, pBall->firstSandPosition);
    }
    if (pSurface->lieID == SURFCLASS_CUP_e || pSurface->lieID == SURFCLASS_CUP_GREEN_e ||
        (nIndex == SURFACE_FLAGSTICK && LLMath_DistanceBetween3(pBall->vPos, PIN(pBall)) < 2.0f)) {
        if (pBall->pCourse->pin[Game_CurrentPinSet()].y - pBall->vPos[1] > 0.0694444478f) {
            Physics_ForceBallInHole(pBall);
            return 1;
        }
    }
    if (pBall->nState == PHYSICS_BALLSTATE_BallPureRolling_e) {
        if (pSurface->lieID == SURFCLASS_CUP_e) {
            pBall->bHoled = 1;
            Physics_StopBall(pBall);
            return 1;
        }
        pBall->vVel[1] = MPH_TO_INCHES_A_TICK(0.1f);
    }
    vec4flt_Copy3(pBall->vPos, vFrom);
    vFrom[1] -= BALL_RADIUS;
    vec4flt_Copy3(vFrom, vTo);
    if (vNormal[1] >= 0.0f && pBall->vVel[1] > 0.0f) {
        pBall->vVel[1] -= (1.05f - fFrac) * (BALL_GRAVITY * fTicks);
        if (pBall->vVel[1] <= 0.0f) {
            pBall->vVel[1] = 0.000178616669f;
        }
    }
    LLMath_AddScale3(vTo, pBall->vVel, ((fTicks - 0.05f) * (1.0f - fFrac)) / 36.0f, vTo);
    if (Ter_CheckForSolidWorldCollision(pBall->pCourse, pBall->nPlayer, vFrom, vTo, vHit, vNormal, &pSurface,
                                        &pObj)) {
        vec4flt_Copy3(pBall->vPos, pBall->vPrev);
        LLMath_AddScale3(pBall->vPos, pBall->vVel, 9.25925906e-06f, pBall->vPos);
    } else {
        vFrom[1] += BALL_RADIUS;
        vec4flt_Copy3(vFrom, pBall->vPrev);
        vTo[1] += BALL_RADIUS;
        vec4flt_Copy3(vTo, pBall->vPos);
    }
    if (pSurface->lieID == SURFCLASS_WATER_e || pSurface->lieID == SURFCLASS_WATER_OOB_e) {
        nIndex = MaterialTypes_getMaterialID(pSurface);
        if ((nIndex == SURFACE_WATER_2 || nIndex == SURFACE_WATER_1 || nIndex == SURFACE_WATER_OOB)
            && pBall->vVel[1] > MPH_TO_INCHES_A_TICK(10.0f)) {
            fAcross = Math_Sqrt(pBall->vVel[0] * pBall->vVel[0] + pBall->vVel[2] * pBall->vVel[2]);
            if (fAcross > 1.71f * pBall->vVel[1] && fAcross > MPH_TO_INCHES_A_TICK(20.0f)) {
                pBall->vVel[1] *= 0.25f;
                return 1;
            }
        }
        Physics_OutOfBounds(pBall, 1);
        return 0;
    }
    return 1;
}

// Distance from a point to the pin, 1000 when there is no course.
static f32 Physics_GetDistanceToCup(f32* pPos) {
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    if (pCourse != NULL) {
        return LLMath_DistanceBetween3(pPos, &pCourse->pin[Game_CurrentPinSet()].x);
    }
    return 1000.0f;
}

// The shot starts here: remember the surface and the position, and the distance to the pin
// as the closest so far.
void Physics_InitShotData(Ball* pBall) {
    pBall->nStartSurface = pBall->nSurface;
    LLMath_CopyVec(pBall->vPos, pBall->vStart);
    pBall->fClosest = Physics_GetDistanceToCup(pBall->vPos);
}

// The pull toward the cup. Inside 5.5 in of the pin, while the ball is still short of it, a
// ball heading within 30 degrees of the cup (or within 3.5 in whatever its heading) gets
// 0.455 x dt x (pin - ball) added to its velocity - but never on an axis where that would speed
// it up while it already moves faster than 1 mph along that axis. A ball crossing over the cup
// faster than 0.75 mph and off line loses up to 67% of its speed instead: the lip.
static void Physics_ApplySuperSucka(Ball* pBall, f32 fDt) {
    f32 vPin[3];
    f32 fDist;

    fDist = LLMath_DistanceBetween3(PIN(pBall), (f32*)pBall);
    if (fDist >= INCHES(5.5f)) return;
    LLMath_CopyVec(PIN(pBall), vPin);
    vPin[1] += BALL_RADIUS;
    {
        f32 fStartDist = LLMath_DistanceBetween3(pBall->vStart, vPin);
        f32 fAngle, fK, fPull;
        if (fStartDist < INCHES(6.0f)) return;
        if (LLMath_DistanceBetween3(pBall->vStart, (f32*)pBall) > fStartDist - INCHES(1.5f)) return;

        fAngle = atan2f(pBall->vPos[0] - pBall->vPrev[0], pBall->vPos[2] - pBall->vPrev[2]);
        fAngle = fabsf(fAngle - atan2f(vPin[0] - pBall->vPos[0], vPin[2] - pBall->vPos[2]));
        while (fAngle > 3.14159265f) {
            fAngle -= 3.14159265f;
        }
        if (fDist < 0.0625f) {
            if (fAngle > DEG(30.0f) && pBall->fSpeed > MPH(0.75f)) {
                f32 fSlow = 1.0f - 16.0f * (0.67f * fDist);
                pBall->vVel[0] *= fSlow;
                pBall->vVel[2] *= fSlow;
            }
            return;
        }
        if (fAngle < DEG(30.0f) || fDist < INCHES(3.5f)) {
            fK    = (BALL_GRAVITY * 4.25f) * fDt;
            fPull = fK * (vPin[0] - pBall->vPos[0]);
            if ((pBall->vVel[0] < 0.0f && fPull < 0.0f) || (pBall->vVel[0] > 0.0f && fPull > 0.0f)) {
                if (fabsf(pBall->vVel[0]) > MPH_TO_INCHES_A_TICK(1.0f)) {
                    fPull = 0.0f;
                }
            }
            pBall->vVel[0] += fPull;
            fPull = fK * (vPin[2] - pBall->vPos[2]);
            if ((pBall->vVel[2] < 0.0f && fPull < 0.0f) || (pBall->vVel[2] > 0.0f && fPull > 0.0f)) {
                if (fabsf(pBall->vVel[2]) > MPH_TO_INCHES_A_TICK(1.0f)) {
                    fPull = 0.0f;
                }
            }
            pBall->vVel[2] += fPull;
        }
    }
}

// PHYSICS_BALLSTATE_BallPureRolling_e, rolling.
// Holed when on a cup surface (the cup classes, or SURFACE_FLAGSTICK within 2 yd of
// the pin) more than 2 in below the pin. Otherwise the velocity is laid onto the ground plane
// at its speed, then:
// - break: the slope's sideways part (precession, x 0.6 on a green) turns the velocity by
//   slope / (0.457 x spin) a tick about an axis built from the spin and the slope - so a slow
//   ball breaks more;
// - gravity along the direction of travel, x 5/7 (a rolling sphere);
// - the cup pull (real ball; sims only with gbSimFullCup);
// - rolling friction: normal x 0.0766 x rolling (capped on slopes over 30 degrees),
//   x 0.575 on a green, x the course settings, x the tick; when the speed is below it the ball
//   stops;
// - spin set to pure roll.
static void Physics_BallRolling(Ball* pBall, f32 fTicks) {
    f32          vNormal[4];
    f32          vAccel[4];
    f32          vTmp[4];
    f32          vDown[4];
    f32          vDir[4];
    f32          vAxis[4];
    const TGD_MaterialInfo* pSurface;
    f32          fSin, fCos;
    f32          fA, fB;
    f32          fTurn, fZ, fX, fLen, fAngle, fK, fV, fRough;
    u8           bFlip;
    if (!Physics_GetSurfaceInfo(pBall, &pSurface, vNormal)) return;
    pBall->nSurface = MaterialTypes_getMaterialID(pSurface);
    if (pSurface->lieID == SURFCLASS_CUP_e || pSurface->lieID == SURFCLASS_CUP_GREEN_e ||
        (pBall->nSurface == SURFACE_FLAGSTICK && LLMath_DistanceBetween3(pBall->vPos, PIN(pBall)) < 2.0f)) {
        if (pBall->pCourse->pin[Game_CurrentPinSet()].y - pBall->vPos[1] > 0.055555556f) {
            Physics_ForceBallInHole(pBall);
            return;
        }
    }
    LLMath_Normalize3(vNormal, vNormal);
    LLMath_AddScale3(pBall->vVel, vNormal, -LLMath_DotProduct3(pBall->vVel, vNormal), vTmp);
    LLMath_Normalize3(vTmp, vDir);
    Vec3_Scale(Math_Sqrt(LLMath_LengthSquared3(pBall->vVel)), vDir, pBall->vVel);
    Vec3_Scale(-REAL_BALL_RADIUS, vNormal, vDown);
    fZ   = -0.173615396f * vDown[2];
    fX   = 0.173615396f * vDown[0];
    fLen = Math_Sqrt(fZ * fZ + fX * fX);
    if (fLen != 0.0f) {
        fK = fabsf(fZ * vDir[0] + fX * vDir[2]) / fLen;
        fX *= fK;
        fZ *= fK;
        fLen = pSurface->precession * (f32)Math_Sqrt(fZ * fZ + fX * fX);
        if (pSurface->lieID == SURFCLASS_GREEN_e) {
            fLen *= 0.6f;
        }
        vec4flt_CrossProduct(pBall->vVel, vDown, pBall->vSpin);
        Vec3_Scale(1.41723347f, pBall->vSpin, pBall->vSpin);
        fAngle = 0.45722881f * (f32)Math_Sqrt(LLMath_LengthSquared3(pBall->vSpin));
        fTurn = 0.0f;
        if (fTurn != fAngle) {
            fTurn = fLen / fAngle;
        }
        vAxis[0] = pBall->vSpin[1] * fX;
        vAxis[1] = pBall->vSpin[2] * fZ - pBall->vSpin[0] * fX;
        vAxis[2] = -(pBall->vSpin[1] * fZ);
        vAxis[3] = 1.0f;
        if (vAxis[1] < 0.0f) {
            Ball_Vec3Negate(vAxis, vAxis);
            bFlip = 1;
        } else {
            bFlip = 0;
        }
        fX = atan2f(vAxis[0], vAxis[1]);
        Ball_SinCos(fX, &fSin, &fCos);
        fA   = vAxis[0];
        fAngle = vAxis[2];
        fB   = vAxis[1];
        Ball_RotatePair(&fA, &fB, fSin, fCos);
        Ball_RotatePair(&pBall->vVel[0], &pBall->vVel[1], fSin, fCos);
        fAngle = -atan2f(fAngle, fB);
        Ball_SinCos(fAngle, &fSin, &fCos);
        Ball_RotatePair(&pBall->vVel[1], &pBall->vVel[2], fSin, fCos);
        if (!bFlip) {
            fTurn = -fTurn;
        }
        Ball_SinCos(fTurn, &fSin, &fCos);
        Ball_RotatePair(&pBall->vVel[0], &pBall->vVel[2], fSin, fCos);
        Ball_SinCos(-fAngle, &fSin, &fCos);
        Ball_RotatePair(&pBall->vVel[1], &pBall->vVel[2], fSin, fCos);
        Ball_SinCos(-fX, &fSin, &fCos);
        Ball_RotatePair(&pBall->vVel[0], &pBall->vVel[1], fSin, fCos);
    }
    Vec3_Scale(-(0.714285731f * (BALL_GRAVITY * vDir[1])), vDir, vAccel);
    LLMath_AddScale3(pBall->vVel, vAccel, fTicks, pBall->vVel);
    if (!gbSimulating || gbSimFullCup) {
        Physics_ApplySuperSucka(pBall, fTicks);
    }
    fRough = pSurface->rolling;
    if (vNormal[1] < 0.866f) {
        fRough *= 0.5f * vNormal[1];
        if (fRough > 0.14f) {
            fRough = 0.14f;
        }
    }
    fTurn = vNormal[1] * (0.0765499994f * fRough);
    if (pSurface->lieID == SURFCLASS_GREEN_e) {
        fTurn *= 0.575f;
    }
    if (pSurface->lieID == SURFCLASS_GREEN_e || pSurface->lieID == SURFCLASS_FRINGE_e
        || pSurface->lieID == SURFCLASS_FAIRWAY_e) {
        fV = gTurfSpeedScale[gTurfSetting];
        if (fV > 1.0f) {
            fTurn *= 2.0f - (1.16f * (fV - 1.0f) + 1.0f);
        } else if (fV < 1.0f) {
            fTurn *= 0.55f * -fV + 2.0f;
        } else {
            fTurn *= 2.0f - fV;
        }
    }
    if (pSurface->lieID == SURFCLASS_GREEN_e) {
        fTurn *= 2.0f - gGreenSpeedScale[gGreenSpeedSetting];
    }
    if (pSurface->lieID == SURFCLASS_FAIRWAY_e) {
        fTurn *= 2.0f - gFairwaySpeedScale[gFairwaySetting];
    }
    if (pSurface->lieID == SURFCLASS_ROUGH_e) {
        fTurn *= 2.0f - gRoughSpeedScale[gRoughSetting];
    }
    fTurn *= fTicks;
    if ((f32)Math_Sqrt(LLMath_LengthSquared3(pBall->vVel)) < fTurn) {
        Physics_StopBall(pBall);
        return;
    }
    fB = pBall->vVel[1];
    fTurn = -fTurn;
    LLMath_AddScale3(pBall->vVel, vDir, fTurn, pBall->vVel);
    if (pBall->nSurface == SURFACE_CUP) {
        pBall->vVel[1] = 0.9f * fB;
    }
    pBall->vSpin[0] = -1.41723347f * (pBall->vVel[2] * vDown[1]);
    pBall->vSpin[1] = 0.0f;
    pBall->vSpin[2] = 1.41723347f * (pBall->vVel[0] * vDown[1]);
    if (pBall->nPlayer >= 0) {
        PsBallFx_TriggerTrail(pBall, pBall->nPlayer);
    }
}

// The height of a ball in the air above the ground (0 when not in the air). With no ground
// under it: within 8 ft of the pin it is set on the other ground height; if that is less than
// 1.68 in above it, that is the ground; else above the course floor it is still in play
// (surface -1), and below it a hazard.
static f32 Physics_GetBallAltitude(Ball* pBall) {
    f32          vNormal[4];
    f32          vNormal2[4];
    f32          vPin[4];
    f32          fHeight;
    f32          fHeight2;
    const TGD_MaterialInfo* pSurface;
    const TGD_MaterialInfo* pSurface2;
    if (pBall->nState != PHYSICS_BALLSTATE_BallFlying_e) return 0.0f;
    Ter_GetEnclosingGroundData(pBall->pCourse, pBall->vPos, &fHeight, &pSurface, vNormal, &fHeight2,
                               &pSurface2, vNormal2);
    if (fHeight < -60000.0f) {
        LLMath_CopyVec(PIN(pBall), vPin);
        vPin[1] += BALL_RADIUS;
        if (LLMath_DistanceBetween3(vPin, pBall->vPos) < 2.66666675f) {
            pBall->vPos[1]  = 0.0013888889f + (BALL_RADIUS + fHeight2);
            pBall->nSurface = -1;
            return 0.0f;
        }
        if (!(fHeight2 < -60000.0f) && fHeight2 - pBall->vPos[1] < 0.0466666669f) {
            pBall->vPos[1] = 0.0013888889f + (BALL_RADIUS + fHeight2);
            fHeight  = fHeight2;
            pSurface = pSurface2;
        } else {
            if (pBall->vPos[1] > Ter_GetTGD()->fFloor) {
                pBall->nSurface = -1;
                return pBall->vPos[1] - Ter_GetTGD()->fFloor;
            }
            Physics_OutOfBounds(pBall, 1);
            return 0.0f;
        }
    }
    pBall->nSurface = MaterialTypes_getMaterialID(pSurface);
    return pBall->vPos[1] - fHeight;
}

// One tick: the state's step (air, rolling, bouncing), then move by velocity / 36. A ball
// still in play is kept on the ground or collided, checked against objects, and every 4 s
// (0.0167 a tick) it must have moved 4 in, or it stops. Then its speed (x 60 / 36), its height
// and its closest approach to the pin.
static void Physics_QuickSimulate(Ball* pBall, f32 fTicks) {
    f32 fDist;
    gbBallGroundHeightsValid = 0;
    switch (pBall->nState) {
    case PHYSICS_BALLSTATE_BallFlying_e:
        Physics_BallFlying(pBall, fTicks);
        break;
    case PHYSICS_BALLSTATE_BallRollingAndSlipping_e:
        Physics_BallRollingandSlipping(pBall, fTicks);
        break;
    case PHYSICS_BALLSTATE_BallPureRolling_e:
        Physics_BallRolling(pBall, fTicks);
        break;
    default:
        goto done;  // fake match: straight to the speed update (the rest in an if: 88.7%)
    }
    vec4flt_Copy3(pBall->vPos, pBall->vPrev);
    LLMath_AddScale3(pBall->vPos, pBall->vVel, fTicks / 36.0f, pBall->vPos);
    if (pBall->nState != PHYSICS_BALLSTATE_BallWaiting_e
        && pBall->nState != PHYSICS_BALLSTATE_BallOutOfBounds_e) {
        if (!pBall->bHoled) {
            if (pBall->nState != PHYSICS_BALLSTATE_BallFlying_e) {
                Physics_FixBallHeight(pBall, 0, fTicks);
            } else {
                Physics_CheckTerrainCollisions(pBall, fTicks);
            }
            Physics_CheckDynObjCollisions(pBall, fTicks);
        }
        pBall->timeSinceLastCheck += 0.0166666675f * fTicks;
        if (pBall->timeSinceLastCheck > 4.0f) {
            fDist = LLMath_DistanceBetween3(pBall->vStart, pBall->vPos);
            if (fabsf(fDist - pBall->lastDistFromInitShotPos) < 0.111111112f) {
                Physics_StopBall(pBall);
            } else {
                pBall->lastDistFromInitShotPos = fDist;
                pBall->timeSinceLastCheck = 0.0f;
            }
        }
    }
done:
    gbBallGroundHeightsValid = 0;
    if (pBall->bHoled || pBall->nState == PHYSICS_BALLSTATE_BallWaiting_e
        || pBall->nState == PHYSICS_BALLSTATE_BallOutOfBounds_e) {
        pBall->fSpeed = 0.0f;
    } else {
        fDist = Math_Sqrt(LLMath_LengthSquared3(pBall->vVel));
        pBall->fSpeed  = 60.0f * (fDist / 36.0f);
        pBall->fHeight = Physics_GetBallAltitude(pBall);
        fDist = Physics_GetDistanceToCup(pBall->vPos);
        if (fDist < pBall->fClosest) {
            pBall->fClosest = fDist;
        }
    }
}

// Step a ball by nMs milliseconds (at least 20; one tick is 20 ms) unless it is placed, stopped
// or in a hazard. For players 0..3, Ter_CheckForDropLocation may record the position in one of two tables.
int Physics_Simulate(Ball* pBall, int nMs) {
    u8 bA, bB;
    if (nMs < 20) return 0;
    if (pBall->nState == PHYSICS_BALLSTATE_BallDead_e || pBall->nState == PHYSICS_BALLSTATE_BallWaiting_e
        || pBall->nState == PHYSICS_BALLSTATE_BallOutOfBounds_e) {
        return 0;
    }
    Physics_QuickSimulate(pBall, (f32)nMs / 20.0f);
    if (pBall->nPlayer >= 0 && pBall->nPlayer <= 3) {
        if (Ter_IsValidDropSurface(pBall->nSurface)) {
            Ter_CheckForDropLocation(pBall->pCourse, pBall->vPos, 1, &bA, &bB, NULL);
        } else {
            Ter_CheckForDropLocation(pBall->pCourse, pBall->vPos, 0, &bA, &bB, NULL);
        }
        if (bA) {
            vec4flt_Copy3(pBall->vPos, gBallDropSpot[pBall->nPlayer]);
        }
        if (bB) {
            vec4flt_Copy3(pBall->vPos, gBallPreferredLieSpot[pBall->nPlayer]);
        }
    }
    return 0;
}

// Run a ball ahead silently: ticks of fTick for fSeconds x 60 ticks' worth, or until it is no
// longer in the air or rolling.
static void Physics_TimedSimulation_local(Ball* pBall, f32 fSeconds, f32 fTick) {
    gbSimulating = 1;
    fSeconds *= 60.0f;
    do {
        Physics_QuickSimulate(pBall, fTick);
        fSeconds -= fTick;
    } while (fSeconds > 0.0f && (pBall->nState == PHYSICS_BALLSTATE_BallFlying_e
        || pBall->nState == PHYSICS_BALLSTATE_BallRollingAndSlipping_e
        || pBall->nState == PHYSICS_BALLSTATE_BallPureRolling_e));
    gbSimulating = 0;
}

// Run a ball ahead silently for fSeconds in ticks of fTick (Physics_TimedSimulation_local); the
// putt preview (GoBreakLine) and the CPU's planning (ai_brain) use it.
void Physics_TimedSimulation(Ball* pBall, f32 fSeconds, f32 fTick) {
    Physics_TimedSimulation_local(pBall, fSeconds, fTick);
}

// Put the ball on the ground at a point: find the ground under it (from 2 in up), sit the ball
// on it (radius + 0.05 in), placed, with the lie of the surface there and fLieModifier halved.
u8 Physics_DropBall(Ball* pBall, f32* pPos) {
    f32          v[4];
    const TGD_MaterialInfo* pSurface;
    f32          fGround;
    vec4flt_Copy3(pPos, v);
    v[1] += INCHES(2.0f);
    fGround = Ter_GetSupportingGroundHeight(pBall->pCourse, v);
    if (fGround < -60000.0f) {
        fGround = Ter_GetHighestGroundHeight(pBall->pCourse, v);
        if (fGround < -60000.0f) return 0;
    }
    v[1] = 0.0013888889f + (BALL_RADIUS + fGround);
    pSurface = Ter_GetSupportingWorldMaterial(pBall->pCourse, v);
    if (pSurface == NULL) return 0;
    vec4flt_Copy3(v, pBall->vPos);
    vec4flt_Copy3(v, pBall->vPrev);
    pBall->nState = PHYSICS_BALLSTATE_BallDead_e;
    pBall->bHoled = 0;
    Physics_SetLie(pBall, pSurface);
    pBall->fLieModifier = 0.5f * pBall->fLieModifier;
    if (pBall->nPlayer >= 0 && pBall->nPlayer <= 3) {
        vec4flt_Copy3(pBall->vPos, gBallDropSpot[pBall->nPlayer]);
        vec4flt_Copy3(pBall->vPos, gBallPreferredLieSpot[pBall->nPlayer]);
    }
    return 1;
}

// Drop the ball from a point: at least 0.25 in above the ground, its height remembered, and it
// is in the air with no velocity or spin.
u8 Physics_SetBallPosition(Ball* pBall, f32* pPos) {
    f32 v[4];
    f32 fGround;
    vec4flt_Copy3(pPos, v);
    fGround = Ter_GetSupportingGroundHeight(pBall->pCourse, v);
    if (fGround < -60000.0f) return 0;
    if (v[1] <= fGround) {
        v[1] = 0.0069444445f + fGround;
    }
    pBall->fHeight = v[1] - fGround;
    v[1] += 0.027055556f;
    vec4flt_Copy3(v, pBall->vPos);
    vec4flt_Copy3(v, pBall->vPrev);
    pBall->nState  = PHYSICS_BALLSTATE_BallFlying_e;
    pBall->bHoled  = 0;
    pBall->vVel[0] = 0.0f;
    pBall->vVel[1] = 0.0f;
    pBall->vVel[2] = 0.0f;
    pBall->vVel[3]     = 0.0f;
    pBall->vSpin[0] = 0.0f;
    pBall->vSpin[1] = 0.0f;
    pBall->vSpin[2] = 0.0f;
    pBall->vSpin[3]     = 0.0f;
    pBall->fSpeed  = 0.0f;
    pBall->solidCollideCount     = 0;
    pBall->nCollideCount     = 0;
    pBall->bGotFirstSandPos   = 0;
    return 1;
}

// A fresh ball for a player at a point: everything cleared (SURFACE_TEE), the course looked up,
// and the ball set on the ground there (radius + 1 in; the point itself if there is no
// ground). Returns 1 when there is no course.
u8 Physics_InitBall(Ball* pBall, f32* pPos, int nPlayer) {
    f32 fGround;
    LLMath_CopyVec(pPos, pBall->vPos);
    pBall->nState        = PHYSICS_BALLSTATE_BallDead_e;
    pBall->nLie          = LIE_TEE_e;
    pBall->nLieAngle     = 0;
    pBall->fHeight       = 0.0f;
    pBall->fLieModifier  = 0.0f;
    pBall->nStartSurface = SURFACE_TEE;
    pBall->nSurface      = SURFACE_TEE;
    pBall->nPlayer       = nPlayer;
    pBall->solidCollideCount           = 0;
    pBall->nCollideCount           = 0;
    pBall->bHoled        = 0;
    pBall->bLanded       = 0;
    pBall->bSpinApplied  = 0;
    pBall->bHitTopArc           = 0;
    pBall->fSpeed        = 0.0f;
    pBall->vSpin[0]      = 0.0f;
    pBall->vSpin[1]      = 0.0f;
    pBall->vSpin[2]      = 0.0f;
    pBall->vSpin[3]           = 0.0f;
    pBall->vVel[0]       = 0.0f;
    pBall->vVel[1]       = 0.0f;
    pBall->vVel[2]       = 0.0f;
    pBall->vVel[3]           = 0.0f;
    pBall->pCourse = Ter_GetTGD();
    if (pBall->pCourse == NULL) return 1;
    pBall->vPos[1] += 0.053444445f;
    fGround = Ter_GetSupportingGroundHeight(pBall->pCourse, pBall->vPos);
    if (fGround < -60000.0f) {
        fGround = Ter_GetHighestGroundHeight(pBall->pCourse, pBall->vPos);
        if (fGround < -60000.0f) {
            fGround = pBall->vPos[1];
        }
    }
    pBall->vPos[1] = 0.027777778f + (BALL_RADIUS + fGround);
    LLMath_CopyVec(pPos, pBall->vPrev);
    if (nPlayer >= 0 && nPlayer <= 3) {
        LLMath_CopyVec(pPos, gBallPreferredLieSpot[nPlayer]);
        LLMath_CopyVec(pPos, gBallDropSpot[nPlayer]);
    }
    return 0;
}

// Turns the ball's random rolls off (gbNoRandomRolls: lies and bounces come out as in a simulation);
// the lessons (GameMode11.c) set it for their length.
void Physics_SetNoRandomRolls(u8 b) {
    gbNoRandomRolls = b;
}

// The turf's wetness setting (gTurfSetting; dry for a value that is no TURF_*): the weather code
// (weather.c) sets it for rain, and back to dry when the hole closes.
void Physics_SetWetScaleByType(int n) {
    if (n < TURF_SOAKED || n >= TURF_NUM_SETTINGS) {
        n = TURF_DRY;
    }
    gTurfSetting = n;
}

// The green speed setting (options.nGreenSpeed; slow for a value that is no GREEN_SPEEDS_e). Royal
// Birkdale and St Andrews play fast greens as medium.
void Physics_SetGreenSpeedByType(int n) {
    if (n < GREEN_SPEED_SLOW || n >= GREEN_SPEED_NUM) {
        n = GREEN_SPEED_SLOW;
    }
    switch (Game_GetCourse()) {
    case COURSE_ROYAL_BIRKDALE:
    case COURSE_SAINTANDREWS:
        if (n > GREEN_SPEED_MEDIUM) {
            n--;
        }
        break;
    }
    gGreenSpeedSetting = n;
}

// The green speed setting (0..2); a replay saves it (Replay.c).
int Physics_GetGreenSpeedType(void) {
    return gGreenSpeedSetting;
}

// The fairway speed setting (options.nFairwaySpeed; slow for a value that is no FAIRWAY_SPEEDS_e).
void Physics_SetFairwaySpeedByType(int n) {
    if (n < FAIRWAY_SPEED_SLOW || n >= FAIRWAY_SPEED_NUM) {
        n = FAIRWAY_SPEED_SLOW;
    }
    gFairwaySetting = n;
}

// The fairway speed setting (0..2); a replay saves it (Replay.c).
int Physics_GetFairwaySpeedType(void) {
    return gFairwaySetting;
}

// The rough setting (options.nRough; medium for a value that is no ROUGH_LENGTHS_e). Royal Birkdale and
// St Andrews play it one longer, up to long.
void Physics_SetRoughLengthByType(int n) {
    if (n < ROUGH_LENGTH_SHORT || n >= ROUGH_LENGTH_NUM) {
        n = ROUGH_LENGTH_MEDIUM;
    }
    switch (Game_GetCourse()) {
    case COURSE_ROYAL_BIRKDALE:
    case COURSE_SAINTANDREWS:
        if (n < ROUGH_LENGTH_LONG) {
            n++;
        }
        break;
    }
    gRoughSetting = n;
}

// The rough setting (0..2); a replay saves it (Replay.c).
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

// Rotate the pair (*pA, *pB) by the angle whose sine and cosine are given.
void Ball_RotatePair(f32* pA, f32* pB, f32 fSin, f32 fCos) {
    f32 fA = Ball_RotatePairFirst(*pA, *pB, fSin, fCos);
    *pB = Ball_RotatePairSecond(*pB, *pA, fSin, fCos);
    *pA = fA;
}

// a x cos + b x sin: Ball_RotatePair's new second component (called with the pair swapped).
static f32 Ball_RotatePairSecond(f32 a, f32 b, f32 fSin, f32 fCos) {
    return a * fCos + b * fSin;
}

// a x cos - b x sin: Ball_RotatePair's new first component.
static f32 Ball_RotatePairFirst(f32 a, f32 b, f32 fSin, f32 fCos) {
    return a * fCos - b * fSin;
}

// The sine and cosine of an angle in radians.
static void Ball_SinCos(f32 fAngle, f32* pSin, f32* pCos) {
    *pSin = sinf(fAngle);
    *pCos = cosf(fAngle);
}

// b + a into out (three floats)
static asm void Ball_Vec3Add(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 1, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 1, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 1, 0
    blr
}

// a - b into out (three floats)
static asm void Ball_Vec3Sub(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 1, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 1, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 1, 0
    blr
}

// b scaled by a . b into out (b's fourth float included)
static asm void Ball_Vec3DotMul(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l    f0, 0(pA), 0, 0
    psq_l    f1, 8(pA), 1, 0
    psq_l    f2, 0(pB), 0, 0
    psq_l    f3, 8(pB), 0, 0
    ps_mul   f0, f0, f2
    ps_mul   f1, f1, f3
    ps_sum1  f1, f0, f1, f0
    ps_sum0  f1, f1, f1, f1
    ps_muls0 f2, f2, f1
    ps_muls0 f3, f3, f1
    psq_st   f2, 0(pOut), 0, 0
    psq_st   f3, 8(pOut), 0, 0
    blr
}

// -a into out (three floats)
static asm void Ball_Vec3Negate(register f32* pA, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 1, 0
    ps_neg f0, f0
    ps_neg f1, f1
    psq_st f0, 0(pOut), 0, 0
    psq_st f1, 8(pOut), 1, 0
    blr
}
