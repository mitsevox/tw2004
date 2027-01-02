// physics.h: the ball physics' enumerations: lies, the ball's states, clubs, shot kinds and
// mishits.
#ifndef PHYSICS_H
#define PHYSICS_H

// PhysicsBall_t->lie. A ball out of play in water gets LIE_OUT_OF_BOUNDS_e too (Physics_OutOfBounds).
typedef enum Lie_t {
    LIE_TEE_e = 0,
    LIE_FAIRWAY_e = 1,
    LIE_FAIRWAY_TIGHT_e = 2,
    LIE_ROUGH_HIGH_e = 3,
    LIE_ROUGH_e = 4,
    LIE_THICK_ROUGH_e = 5,
    LIE_SAND_HIGH_e = 6,
    LIE_SAND_MEDIUM_e = 7,
    LIE_SAND_DEEP_e = 8,
    LIE_GREEN_e = 9,
    LIE_FRINGE_e = 10,
    LIE_CARTPATH_e = 11,
    LIE_INCUP_e = 12,
    LIE_WATER_e = 13,
    LIE_ICE_e = 14,
    LIE_SNOW_e = 15,
    LIE_OUT_OF_BOUNDS_e = 16,
    LIE_MISC_e = 17,
    LIE_MAX_e = 18
} Lie_t;

// PhysicsBall_t->state. PHYSICS_BALLSTATE_BallOutOfBounds_e is also where water leaves the ball.
typedef enum physicsBallState_t {
    PHYSICS_BALLSTATE_BallDead_e = 0,
    PHYSICS_BALLSTATE_BallWaiting_e = 1,
    PHYSICS_BALLSTATE_BallFlying_e = 2,
    PHYSICS_BALLSTATE_BallRollingAndSlipping_e = 3,
    PHYSICS_BALLSTATE_BallPureRolling_e = 4,
    PHYSICS_BALLSTATE_BallOutOfBounds_e = 5,
    PHYSICS_BALLSTATE_BallScripted_e = 6
} physicsBallState_t;

// Player.club: 0..24 the bag, 25 the putter (CLUB_MAX_e clubs in all).
typedef enum Club_t {
    CLUB_DRIVER1_e = 0, CLUB_DRIVER2_e, CLUB_DRIVER3_e, CLUB_DRIVER4_e, CLUB_DRIVER5_e, CLUB_DRIVER6_e,
    CLUB_3WOOD_e, CLUB_5WOOD_e, CLUB_7WOOD_e,
    CLUB_1IRON_e, CLUB_2IRON_e, CLUB_3IRON_e, CLUB_4IRON_e, CLUB_5IRON_e, CLUB_6IRON_e, CLUB_7IRON_e,
    CLUB_8IRON_e, CLUB_9IRON_e,
    CLUB_PITCHINGWEDGE_e, CLUB_APPROACHWEDGE_e, CLUB_GAPWEDGE_e, CLUB_SANDWEDGE_e,
    CLUB_LOWBOUNCEWEDGE_e, CLUB_LOBWEDGE_e, CLUB_HIGHLOBWEDGE_e,
    CLUB_PUTTER_e = 25,
    CLUB_MAX_e = 26
} Club_t;

// Player.type. SHOT_TYPE_DRIVE_e is every full swing, not only the driver. Nothing picks the last
// two, full swings as well (AIBrain_SetupShot only works out a club for them).
typedef enum ShotType_t {
    SHOT_TYPE_PUTT_e = 0,
    SHOT_TYPE_DRIVE_e = 1,
    SHOT_TYPE_CHIP_e = 2,
    SHOT_TYPE_PITCH_e = 3,
    SHOT_TYPE_PUNCH_e = 4,
    SHOT_TYPE_FLOP_e = 5,
    SHOT_TYPE_UNUSED1_e = 6,
    SHOT_TYPE_UNUSED2_e = 7,
    SHOT_TYPES_MAX_e = 8
} ShotType_t;

// Player.stance: the trajectory of the shot (gStanceLoft, Physics.c, has each one's extra loft).
typedef enum ShotStance_t {
    STANCE_LOW = 0,
    STANCE_NORMAL = 1,
    STANCE_HIGH = 2,
    STANCE_NUM_STANCES
} ShotStance_t;

typedef enum PhysicsMishitType {
    PMT_NONE = 0,
    PMT_CHILI_DIP = 1,
    PMT_BLADED = 2,
    PMT_SHANK = 3,
    PMT_DUCK_HOOK = 4,
    PMT_TOPPED = 5
} PhysicsMishitType;

#endif
