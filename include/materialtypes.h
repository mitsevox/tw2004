// materialtypes.h: the course's ground surfaces (MaterialTypes.c): the surface table gSurfaceTypes, its
// rows' fields and flags, and the rows the code knows by number. ball.h includes this file.

#ifndef MATERIALTYPES_H
#define MATERIALTYPES_H

#include "game_types.h"
#include "platform.h"

// TGD_MaterialInfo.lieID: the kind of ground a surface is. Physics_SetLie makes the ball's lie
// (Lie_t) from it and DynamicCam_MaterialToCameraLie the camera's. Classes 13 and 14 (one row of
// the data each) have no name: no code tests them.
typedef enum SurfaceClass_t {
    SURFCLASS_NONE_e = 0,           // no surface found (what callers use then)
    SURFCLASS_TEE_e = 1,            // the tee box: a fairway lie; the camera's tee under a teed ball
    SURFCLASS_FAIRWAY_e = 2,
    SURFCLASS_GREEN_e = 3,
    SURFCLASS_FRINGE_e = 4,
    SURFCLASS_ROUGH_e = 5,          // a random rough lie, high or not
    SURFCLASS_SAND_e = 6,           // a bunker: a random sand lie, and the ball takes that lie's row
    SURFCLASS_WATER_e = 7,          // water hazard: speed golf drops the ball beside it
    SURFCLASS_CARTPATH_e = 8,
    SURFCLASS_OFF_LIMITS_e = 9,     // ground the camera keeps off as it does SURFCLASS_OTHER_e
                                    // (CamScript_PlayableSurface); a LIE_MISC_e lie. 46 of its 48
                                    // rows lack MATERIAL_BALL_CAN_LIE and have MATERIAL_PENALTY, so
                                    // GM_CheckForBallOOB takes the ball off with a penalty stroke;
                                    // row 132 has neither flag and takes it off without one;
                                    // SURFACE_CAMERA_PASSES has MATERIAL_BALL_CAN_LIE
    SURFCLASS_OTHER_e = 10,         // any other ground a ball may stop on (LIE_MISC_e); no drops on
                                    // it, the camera keeps off it, and the cameras assume it when
                                    // the look-ahead ball found no surface
    SURFCLASS_THICK_ROUGH_e = 11,   // thick rough, or by luck a plain rough lie
    SURFCLASS_CUP_e = 12,           // the cup: a ball on it is holed
    SURFCLASS_HIDES_BALL_e = 15,    // a ball out of bounds on it is not drawn, as in water
                                    // (DynObj_bDrawBall), and the placement cursor crosses it at
                                    // water's pace; a LIE_MISC_e lie. No row has it
    SURFCLASS_WATER_OOB_e = 16,     // water: a water lie, but speed golf replaces the ball as out
                                    // of bounds instead of dropping it beside
    SURFCLASS_TREE_e = 17,          // a tree: a random bounce off it
    SURFCLASS_CUP_GREEN_e = 18,     // green at the cup: a green lie, and a ball sunk below the pin's
                                    // foot on it drops in
    SURFCLASS_NOT_PLAYABLE_e = 19,  // ground off the playable course; the camera's out of bounds
    SURFCLASS_SAND_KEEPS_ROW_e = 20, // sand whose ball gets a random sand lie but keeps its row
    SURFCLASS_ROUGH_OWN_LIE_e = 21  // what the situation scripts see for SURFACE_ROUGH_OWN_LIE
                                    // (SitDevStateVector.c). No row has it
} SurfaceClass_t;

// The effects a ball plays (PsBallFx_PlayEffect): on a surface it hits, on one it is hit from, and in
// the target games.
typedef enum CollisionEffect_t {
    PSBALLFX_NONE = 0,
    PSBALLFX_SAND_SPRAY = 1,
    PSBALLFX_ROUGH_SPRAY = 2,
    PSBALLFX_WATER_SPLASH = 3,
    PSBALLFX_SAND_SPLASH = 4,
    PSBALLFX_DARK_SAND_SPLASH = 5,      // unused
    PSBALLFX_DUST_SPLASH = 6,
    PSBALLFX_DARK_SAND_SPRAY = 7,       // unused
    PSBALLFX_BULLSEYE = 8,              // the fireworks; also for hitting a bonus object
    PSBALLFX_BONUS_X2 = 9,
    PSBALLFX_BONUS_X3 = 10,
    PSBALLFX_BONUS_X4 = 11,
    PSBALLFX_BONUS_X5 = 12,
    PSBALLFX_TALL_ROUGH_SPRAY = 13,     // unused
    PSBALLFX_NUM_EFFECTS = 14
} CollisionEffect_t;

// A row of gSurfaceTypes (0x44 bytes): how a ball behaves on one kind of ground.
typedef struct TGD_MaterialInfo {
    f32  impactV;               // 0x00  launch: share of the speed kept; + the ball's fLieModifier
                                //       (Physics_GetLiePowerPercentage)
    f32  impactV_Modifier;      // 0x04  lie: size of the random lie quality (Physics_SetLie)
    f32  impactSpin;            // 0x08  launch: spin factor
    f32  restitution;           // 0x0C  bounce restitution. Below 0 (rows 96 and 97, parts of trees): a
                                //       random one, swayed by ATTR_LUCK, when the ball's rolls are random
                                //       (Physics_HandleCollision); Ter_CheckForSolidWorldCollision
                                //       ignores the surface
    f32  grip;                  // 0x10  bounce: friction at the contact
    f32  kinetic;               // 0x14  skid: 1 - this scales the slope pull
    f32  transKinetic;          // 0x18  skid: friction building roll spin
    f32  precession;            // 0x1C  roll: how strongly a side slope turns the ball. Every row has
                                //       0.375, so the tests for a surface without it never find one
    f32  rolling;               // 0x20  roll: friction
    f32  terminalVy;            // 0x24  bounce: the landing speed that bends the normal fully
                                //       (the lower, the softer the ground)
    f32  surfaceFriction;       // 0x28  bounce: how far the normal bends at any landing speed
    u32  lieID;                 // 0x2C  surface class (SurfaceClass_t), not a Lie_t
    u32  soundID;               // 0x30  the landing sound (Gaud_BallBounce)
    u32  flags;                 // 0x34  MATERIAL_*
    u32  uiCollisionEffectID;   // 0x38  the effect where a ball lands (CollisionEffect_t)
    u32  uiSwingSoundID;        // 0x3C  0, or 1 + the landing sound on hole 3 of Skillz instead of soundID
    u32  uiSwingEffectID;       // 0x40  the effect where a ball is hit from (CollisionEffect_t)
} TGD_MaterialInfo;
LAYOUT_ASSERT(TGD_MaterialInfo, 0x44);

// TGD_MaterialInfo.flags
#define MATERIAL_BALL_CAN_LIE       0x01    // a ball may lie or be dropped here (without it
                                            // GM_CheckForBallOOB takes the ball out)
#define MATERIAL_PENALTY            0x02    // taking the ball out costs a stroke
#define MATERIAL_UNUSED_4           0x04    // one row has it, nothing tests it
#define MATERIAL_UNUSED_8           0x08    // every row has it, nothing tests it
#define MATERIAL_TREE               0x10    // part of a tree: a landing fires EVENT_CollisionTree
#define MATERIAL_NO_SHADOW_1        0x20    // } either keeps the golfer's shadow off the surface; only
#define MATERIAL_NO_SHADOW_2        0x40    // } the cup has the second
#define MATERIAL_NO_SHADOW          (MATERIAL_NO_SHADOW_1 | MATERIAL_NO_SHADOW_2)
#define MATERIAL_COLLIDES_AS_OBJECT 0x80    // ground that Ter_CheckForObjectCollision tests with the
                                            // course objects, so a ball on the ground runs into it
                                            // (Physics_CheckObjectCollisions); only row 149 has it

#define MATERIAL_SOUND_WATER 4  // TGD_MaterialInfo.soundID of all water: always played at full volume

#define NUM_SURFACE_TYPES 156   // rows in gSurfaceTypes

// The surfaces the code knows by number (rows of gSurfaceTypes).
enum {
    SURFACE_OBJECT = 13,            // given to a ball that hits a world object (DynObj_FindBallHit)
    SURFACE_FAIRWAY = 14,           // also the ground the chip distances were measured on
    SURFACE_GREEN = 16,             // one of the greens' rows; what a target on the cup counts as
    SURFACE_THICK_ROUGH = 26,       // } the rows Physics_SetLie gives a ball in rough and sand, one
    SURFACE_ROUGH_HIGH = 27,        // } for each lie it can roll there (Lie_t)
    SURFACE_ROUGH = 28,             // }
    SURFACE_SAND_DEEP = 34,         // }
    SURFACE_SAND_HIGH = 35,         // }
    SURFACE_SAND_MEDIUM = 36,       // }
    SURFACE_WATER_1 = 41,           // water that a fast, flat ball skips off, as SURFACE_WATER_2 and
                                    // SURFACE_WATER_OOB
    SURFACE_TEE = 45,               // where a new ball starts; the ground every shot kind's distances
                                    // but the chips' were measured on
    SURFACE_WATER_2 = 47,           // costs points in the long-drive contests, as SURFACE_WATER_OOB
    SURFACE_FLAGSTICK = 90,         // what Ter_CheckForPinCollision gives a ball that hits the stick:
                                    // it fires EVENT_CollisionPin, and a ball in the air loses its
                                    // spin (Physics_CheckTerrainCollisions)
    SURFACE_CUP = 98,               // SURFCLASS_CUP_e's row: a ball that would go out of play on it is
                                    // holed instead, as on SURFACE_CUP_BEVEL
    SURFACE_WATER_OOB = 104,
    SURFACE_CUP_BEVEL = 105,        // SURFCLASS_CUP_GREEN_e's row: the rim of the cup
    SURFACE_OUT_OF_BOUNDS = 108,    // a ball that hits it is out of bounds
    SURFACE_NO_GROUND = 109,        // given to a rolling ball that has no ground under it
    SURFACE_TARGET3_BULLSEYE = 133, // the targets of the target games, of three, four and five rings
    SURFACE_TARGET3_RING_1 = 134,   // (GameModeSkillZoneBase_GetBullsEyeColor)
    SURFACE_TARGET3_RING_2 = 135,
    SURFACE_TARGET4_BULLSEYE = 136,
    SURFACE_TARGET4_RING_1 = 137,
    SURFACE_TARGET4_RING_2 = 138,
    SURFACE_TARGET4_RING_3 = 139,
    SURFACE_TARGET5_BULLSEYE = 140,
    SURFACE_TARGET5_RING_1 = 141,
    SURFACE_TARGET5_RING_2 = 142,
    SURFACE_TARGET5_RING_3 = 143,
    SURFACE_TARGET5_RING_4 = 144,
    SURFACE_TARGET_FIRST = SURFACE_TARGET3_BULLSEYE,
    SURFACE_TARGET_LAST = SURFACE_TARGET5_RING_4,
    SURFACE_ROUGH_KEEPS_ROW = 145,  // rough that is always LIE_ROUGH_e, with no roll
    SURFACE_SAND_KEEPS_ROW = 146,   // the one row of SURFCLASS_SAND_KEEPS_ROW_e
    SURFACE_CAMERA_PASSES = 149,    // CamScript_GuessBestPlayableHeight passes over it when there are other
                                    // layers of ground; on hole 3 of Skillz, and only there, the
                                    // camera's path may go through it
    SURFACE_ROUGH_OWN_LIE = 151,    // rough that the situation scripts and the HUD give a lie of its own
    SURFACE_FAIRWAY_BONUS = 155     // a long-drive contest's drive that ends on it scores 20% more
};

// ---- MaterialTypes.c ------------------------------------------------------------------------

extern const TGD_MaterialInfo gSurfaceTypes[NUM_SURFACE_TYPES];  // every kind of ground
extern const f32 gRealBallRadiusInches;         // 0.84: a real golf ball's
extern const f32 gRealBallRadiusInchesSquared;  // 0.7056

s32 MaterialTypes_getMaterialID(const TGD_MaterialInfo* material);   // a surface's row, or -1

#endif
