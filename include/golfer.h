// golfer.h: the golfer record, the player struct and the attribute accessor, shared by the
// CPU golfer's files and Swing.c (the human swing). See docs/game/formats/game-data.md.

#ifndef GOLFER_H
#define GOLFER_H

#include "game_types.h"
#include "engine.h"
#include "physics.h"
#include "camera.h"
#include "character.h"
#include "ball.h"
#include "trax.h"

// ---- attributes -----------------------------------------------------------------------------

enum {
    ATTR_POWER,             // 0
    ATTR_POWER_BOOST,       // 1
    ATTR_AGGRESSION,        // 2   hidden: CPU target choice
    ATTR_BALL_STRIKING,     // 3
    ATTR_DRIVING_ACCURACY,  // 4
    ATTR_APPROACH,          // 5
    ATTR_PUTTING,           // 6
    ATTR_RECOVERY,          // 7
    ATTR_IQ,                // 8   hidden: CPU overconfidence
    ATTR_SPEED,             // 9   hidden: animation
    ATTR_SPIN,              // 10
    ATTR_LUCK,              // 11
    NUM_ATTRS
};

#define ATTR_BASE      0    // PLR_GetStat types: the golfer's own value plus equipment
#define ATTR_MODIFIERS 1    // the per-player modifier only
#define ATTR_TOTAL     2    // both

#define ATTR_DEMO_SETUP 105 // every attribute of every golfer with SESSION_DEMO_SETUP

#define NUM_GOLFERS          34   // records in gGolferTable
#define FIRST_CREATED_GOLFER 30   // table slots 30..33 are the created golfers
// A created golfer's two models (GolferData_t.modelID, TCharacter.nGolferId).
#define CREATED_GOLFER_MODEL_MALE   7
#define CREATED_GOLFER_MODEL_FEMALE 29

// Who controls a player (Player.Controller, GAME_GLOBALS_t.nController).
typedef enum PlayerCtrl_t {
    PLR_CONTROLLER_1a_e = 0,    // the console's four controller ports
    PLR_CONTROLLER_1b_e = 1,
    PLR_CONTROLLER_1c_e = 2,
    PLR_CONTROLLER_1d_e = 3,
    PLR_CONTROLLER_2a_e = 4,
    PLR_CONTROLLER_2b_e = 5,
    PLR_CONTROLLER_2c_e = 6,
    PLR_CONTROLLER_2d_e = 7,
    PLR_CONTROLLER_NUM_LOCAL_CONTROLLERS = 8,
    PLR_CONTROLLER_ONLINE_e = 8,
    PLR_CONTROLLER_AI_e = 9     // the CPU
} PlayerCtrl_t;

// The half of a split screen a player gets (PLR_CreatePlayer).
typedef enum ViewPlacement_t {
    VIEW_PLACEMENT_LEFT = 0,
    VIEW_PLACEMENT_RIGHT = 1
} ViewPlacement_t;

// Bags (GolferData_t.clubAvailable, GAME_GLOBALS_t.uBag): a bit per club (CLUB_).
#define BAG_ALL       ((1 << CLUB_MAX_e) - 1)
#define BAG_STANDARD  0x02A7FC44    // 14 clubs: a driver, the 3-wood, the 2- to 9-irons, the pitching,
                                    // sand and lob wedges, the putter
#define BAG_NO_PUTTER 0x01FFFC7F    // every club but the 5- and 7-woods, the 1-iron and the putter

// A CPU shot's shape, from the authored aim point. The rehearsal compensates each one when it
// fails: the curves by turning the aim 1 or 2 degrees, the trajectories by 5 yards of distance.
// High/low pick gStanceLoft's +5 / -5 degrees (EXPERT_ChooseStance).
typedef enum ShotShape_t {
    AI_SHOT_SHAPE_NORMAL = 0,
    AI_SHOT_SHAPE_FADE = 1,     // swing path x +0.02
    AI_SHOT_SHAPE_DRAW = 2,     // swing path x -0.02
    AI_SHOT_SHAPE_HI = 3,       // STANCE_HIGH: +5 degrees of loft
    AI_SHOT_SHAPE_LOW = 4,      // STANCE_LOW: -5 degrees
    AI_SHOT_SHAPE_SLICE = 5,    // swing path x +0.04
    AI_SHOT_SHAPE_HOOK = 6,     // swing path x -0.04
    AI_SHOT_SHAPE_MAX = 7       // a lesson's "any shape" (Lessons_GetShape)
} ShotShape_t;

// Player.nRehearseState: where the rehearsal of the player's shot is (AIBrain_Think).
typedef enum RehearseState {
    REHEARSE_LAUNCH = 0,        // the next frame hits a ball
    REHEARSE_FLIGHT = 1,        // a ball is on its way
    REHEARSE_RESET = 2,         // the next frame starts afresh
    REHEARSE_FINISH = 3,        // out of time: the next frame takes the best target so far
    REHEARSE_DONE = 4
} RehearseState;

#define NUM_AI_TARGETS       25   // aim points per hole (gAITargets, AI_Core.c)

// Player.BPtargetFlags.
#define BPTARGET_CAN_PLACE   0x1  // the ball can be placed at BPtargetPos (PlaceBall_ResetMomentums)
#define BPTARGET_ON_CUP      0x2  // the target (targetPos) is on the cup (AICore_SetTarget)

// Player.distanceTargetMomentum: this when the aim point was pushed as far as it goes, minus this when as
// near. It stays so until the aim point is pushed the other way or the momentum is cleared.
#define TARGET_MOMENTUM_AT_LIMIT 1000.0f

// A player slot. The save profiles (gpSaveData) are indexed by it.
typedef enum PlayerNumber_t {
    PLR_1_e,
    PLR_2_e,
    PLR_3_e,
    PLR_4_e,
    PLR_MAX_e
} PlayerNumber_t;

#define IABS(v) (((v) ^ ((v) >> 31)) - ((v) >> 31))   // the absolute value of an int

// One club skin's look in a GolferData_t: the variant of its part ("Drivers", "Putters", ...) and
// the options of its three sets ("EA_Driver", "fwd_shaft", "fwd_grip", ...), as name codes.
typedef struct ClubLook {
    u64  uPart;                 // 0x00
    u64  uModel;                // 0x08
    u64  uShaft;                // 0x10
    u64  uGrip;                 // 0x18
} ClubLook;

// One 320-byte row of STATS_GC.BIN as it sits in gGolferTable. The file has a 2-byte header, so
// every field is 2 bytes later than in the file; the game reuses the first byte as the golfer index
// once a row is copied into a player.
typedef struct GolferData_t {
    u8   ID;                    // 0x000
    u8   modelID;               // 0x001  GolferStats_GetStatIndexFromModelID searches on it
    char fname[32];             // 0x002
    char lname[32];             // 0x022
    char nname[32];             // 0x042
    s8   ballID;                // 0x062  the logo on the golfer's ball (gGolfBallLogoTextureNames), copied to
                                //        TCharacterStyle
    s8   earningsRating;        // 0x063  0..25, what beating this golfer pays (Earnings.c)
    u8   unk64[4];              // 0x064
    s8   baseStats[NUM_ATTRS];  // 0x068  the golfer's attributes (ATTR_), before the equipment's
    s8   crapStats[NUM_ATTRS];  // 0x074  a CPU's instead, in the ladder (PLR_GetStat)
    s8   modLevel[NUM_ATTRS];   // 0x080  equipment tiers 0..4, one per attribute
    u8   stance[2];             // 0x08C  unused
    u8   available;             // 0x08E  s8: 1 playable, 0 locked until unlocked (or no created
                                //        golfer), -1 not in the game
    u8   unk8F;                 // 0x08F
    u32  clubAvailable;         // 0x090  bit n set = club n is in the bag
    u8   unk94[4];
    // The golfer's club models as name codes (SKA_PackName) for the character's club skins
    // (Character_SetClubStatesForCharacter). The irons' two skins share one set of options.
    ClubLook aClubs[3];         // 0x098  drivers, fairway woods, putters
    u64  aIronPart[2];          // 0x0F8  the "3Irons" and "7Irons" parts' variants
    u64  uIronModel;            // 0x108  } the irons' "EA_3Iron"/"EA_7Iron", "pwi_shaft" and
    u64  uIronShaft;            // 0x110  } "pwi_grip" options
    u64  uIronGrip;             // 0x118  }
    ClubLook wedges;            // 0x120
} GolferData_t;
LAYOUT_ASSERT(GolferData_t, 0x140);

// Golfer states: the rows of sGolferStateEngineTable (enter, update, exit), kept on a per-player
// stack by GOLFERSTATE_Push/Pop/Switch/Set.
typedef enum GolferState {
    GS_NONE                = 0,
    GS_PRE_SHOT            = 1,     // the pre-shot routine; the ball may be dropped or teed up
    GS_SHOT_SETUP          = 2,     // a CPU thinks here; a human goes straight to GS_SWING
    GS_ZOOM                = 3,     // zoom-to-aim camera
    GS_ELEVATOR            = 4,     // elevator (raised) camera
    GS_GREEN               = 5,     // the green camera; nothing starts it
    GS_GREEN_WATCH_ROLL    = 6,     // the putt preview; nothing starts it
    GS_GREEN_REVERSE_PUTT  = 7,     // reverse-putt camera
    GS_KNEE_CAM            = 8,     // the knee-high camera; nothing starts it
    GS_GREEN_MORPH         = 9,     // the putt-line view; nothing starts it
    GS_SWING               = 10,    // over the ball, and the swing up to the hit
    GS_REPLAY_SWING        = 11,    // the swing shown again up to the hit
    GS_SIMULATE            = 12,    // ball in flight
    GS_IN_THE_HOLE         = 13,
    GS_SHOW_YARDAGE        = 14,    // ball at rest, not holed
    GS_FADE_TO_TAP_IN      = 15,    // only when a gimme is allowed: the rehearsal solves the tap-in
    GS_TAP_IN              = 16,
    GS_FADE_TO_REMOVE_BALL = 17,
    GS_REMOVE_BALL         = 18,    // picking the ball out of the cup
    GS_WAIT                = 19,
    GS_INITIAL_FLY_BY      = 20,    // the hole flyover
    GS_MID_HOLE_FLY_BY     = 21,
    GS_PLACE_BALL          = 22,
    GS_CONCEDED            = 23,
    // Speed golf's own states: their rows are empty until SpeedGolf_SetGolferStates fills them
    // (it also gives GS_SIMULATE the run), and SpeedGolf_Shutdown empties them again.
    GS_SPEED_GOLF_RUN      = 24,    // as speed golf's GS_SIMULATE; no golfer is ever put in it
    GS_SPEED_GOLF_COUNTDOWN = 25,   // the countdown before a hole (SpeedGolf_Countdown*)
    GS_SPEED_GOLF_HOLE_OVER = 26,   // the player's hole is over (SpeedGolf_HoleOver*)
    GS_NUM                 = 27     // table rows
} GolferState;

// The swing's states (SW_sSwingData.state). Nothing sets SW_FOLLOW_SWING or SW_CANCEL_SWING.
typedef enum SW_eSwingState {
    SW_IDLE_SWING       = 0,    // at address
    SW_BACK_SWING       = 1,
    SW_BACK_FIGIT_SWING = 2,    // fidgeting where the backswing has stopped
    SW_DOWN_SWING       = 3,
    SW_FOLLOW_SWING     = 4,
    SW_POST_SWING       = 5,    // the ball has been struck
    SW_CANCEL_SWING     = 6,
    SW_NUM_STATES       = 7
} SW_eSwingState;

// The stick a swing is made with (SW_sSwingData.iStickUsed).
enum {
    SWING_STICK_C    = 0,
    SWING_STICK_MAIN = 1
};

#define SWING_MAX_POWER_BOOST   8
#define SWING_MAX_SPIN_BOOST    20
#define SWING_NUM_STICK_SAMPLES 25
#define SWING_MAX_TRAIL_POINTS  25

// Where the club was at one moment: a point of the trail drawn behind it.
typedef struct SW_sBonePathPt {
    f32  xClubPos[4];           // 0x00  the club head
    f32  xHandPos[4];           // 0x10  the grip
} SW_sBonePathPt;
LAYOUT_ASSERT(SW_sBonePathPt, 0x20);

// A player's swing. Stick positions are 0..255, INPUT_STICK_CENTER the center: X grows to the right, Y as
// the stick is pulled back.
typedef struct SW_sSwingData {
    SW_eSwingState state;       // 0x000
    f32  time_swingTop;         // 0x004  } when the animation reaches the top of the backswing, its
    f32  time_swingStart;       // 0x008  }   start and the ball
    f32  time_ballHit;          // 0x00C  }
    f32  fClubOffScale;         // 0x010  how far the club is twisted, easing toward fClubOffTargetScale
    f32  fClubOffTargetScale;   // 0x014  the twist the stick asks for, -0.5..0.5
    s32  backSwingX;            // 0x018  } the stick at the top of the backswing
    s32  backSwingY;            // 0x01C  }
    s32  followThroughX;        // 0x020  } the stick in the downswing, its last reading far enough
    s32  followThroughY;        // 0x024  }   forward (SW_vStateDownSwing)
    s32  mishitX;               // 0x028  } the same, not read
    s32  mishitY;               // 0x02C  }
    u8   unk30[0x3C - 0x30];    // 0x030
    f32  fMishitAngle;          // 0x03C  the stick's miss after forgiveness, added to the aim
    f32  fShotPower;            // 0x040  SW_vCalculateShotPower's result
    f32  fHookSlice;            // 0x044  a copy of the clubface's x (clubDirection[0]); not read
    f32  fNonPowerAttribAffectedShotPower; // 0x048  the boosted power minus the error
    f32  fControllerSliceAngle; // 0x04C  the backswing's sideways angle, radians (0 on a putt)
    SW_sBonePathPt xPrevClubInfo[SWING_MAX_TRAIL_POINTS];   // 0x050  the trail, newest point first
    s32  iNumInBlurQueue;       // 0x370  how many of them are in use
    u8   bUIInit;               // 0x374  cleared for a replay, never read
    u8   bDrawBoostUI;          // 0x375  the boost display is on (SW_vSetDisplayBoostUI)
    u8   unk376[2];
    s32  iCalibrateX;           // 0x378  } the center of the stick used, as the swing started
    s32  iCalibrateY;           // 0x37C  }
    s32  iCalibrateLeftX;       // 0x380  } the main stick's center, always INPUT_STICK_CENTER
    s32  iCalibrateLeftY;       // 0x384  }
    s32  iCalibrateRightX;      // 0x388  } the C stick's, the same
    s32  iCalibrateRightY;      // 0x38C  }
    s32  iStickUsed;            // 0x390  SWING_STICK_*
    s32  xCtrlListX[SWING_NUM_STICK_SAMPLES];   // 0x394  } the stick over the backswing's last frames, a
    s32  xCtrlListY[SWING_NUM_STICK_SAMPLES];   // 0x3F8  }   ring
    s32  iCurrentCtrlListIndex; // 0x45C  where the next sample goes
    s32  iVibrateCount;         // 0x460  what is left of the rumble; SW_UpdateVibration counts it down
    u8   bVibrating;            // 0x464
    u8   unk465[0x470 - 0x465]; // 0x465
    f32  fFigitPauseTime;       // 0x470  } the animation's time and the stick's Y as the fidget began
    s32  iFigitControllerPauseVal; // 0x474  }
    f32  fFigitTargetTime;      // 0x478  the animation time the fidget is swaying to
    f32  fFigitWaitToIdleReturn; // 0x47C  seconds the stick has been let go; past 0.1 the swing is called off
    f32  fFigitTimeElapsed;     // 0x480  seconds of fidgeting
    f32  fBlueColor;            // 0x484  } the trail's color: blue when the stick is left of center,
    f32  fRedColor;             // 0x488  }   red and green (yellow) when right
    f32  fGreenColor;           // 0x48C  }
    f32  fAlpha;                // 0x490  }
    s32  iPowerBoost;           // 0x494  power boost level pressed, up to SWING_MAX_POWER_BOOST
    f32  fPowerBoostDieTime;    // 0x498  seconds until the boost is lost, counted down after the backswing
                                //        turns back or a fidget ends; 0: it is safe
    u8   unk49C[0x604 - 0x49C]; // 0x49C
    f32  fTimeSinceContact;     // 0x604  only set to 0
    f32  fSpinAmount;           // 0x608  unused
    u8   bSpun;                 // 0x60C  } only set to 0
    u8   bSpinning;             // 0x60D  }
    u8   unk60E[2];
    s32  iSpinBoost;            // 0x610  how much spin was asked for, up to SWING_MAX_SPIN_BOOST
    s32  iSpinCtrlX;            // 0x614  } the stick as the spin was asked for
    s32  iSpinCtrlY;            // 0x618  }
    f32  fForwardSpin;          // 0x61C  } the spin asked for: a human's from the spin stick (Y, sign
    f32  fSideSpin;             // 0x620  }   flipped, and X), a CPU's from its distance and aim errors
                                //            (ai_brain.c)
    u8   bCanSpin;              // 0x624  a human has struck the ball (not in a replay) and may put spin
                                //        on it
    u8   unk625[3];
    f32  fTargetTurnAngle;      // 0x628  } only set to 0
    f32  fCurrentTurnAngle;     // 0x62C  }
} SW_sSwingData;
LAYOUT_ASSERT(SW_sSwingData, 0x630);

// Money by kind (0x40 bytes): how a payout was made up (Earnings.c fills it in), and a player's
// totals (Player.money), which GM_Earnings_AwardMoney adds it to field by field.
typedef struct CourseMoneyTracking {
    s32  totalBonusMoneyThisCourse; // 0x00  the payouts that came with a breakdown
    s32  tournMoneyThisCourse;  // 0x04  a PGA TOUR tournament's prize money (GameModeDriver_PGATour.c)
    s32  trophyBallMoneyThisCourse; // 0x08  money paid with trophy balls
    s32  worldTourPurseMoneyThisCourse; // 0x0C  a ladder event's prize (LadderedMode.c)
    s32  marginBonusMoneyThisCourse; // 0x10  a ladder event's bonus per hole won by; a match win sets
                                     //       it to totalMoneyThisCourse minus the match prize
    s32  matchPlayMoneyThisCourse; // 0x14  the match modes add their prize (or money) to it
    s32  skinsMoneyThisCourse;  // 0x18  the money of the skins won (GameMode_Skins.c)
    s32  specialsMoneyThisCourse; // 0x1C  speed golf money won (GameMode8.c)
    s32  baseMoneyThisCourse;   // 0x20  the payouts before the multipliers, rounded to $25
    s32  totalMoneyThisCourse;  // 0x24  every payout (GM_Earnings_AwardMoney)
    s32  courseModMoneyThisCourse; // 0x28  what the course multiplier added
    s32  pinModMoneyThisCourse; // 0x2C  what the multiplier for the hole's pin set added
    s32  teeModMoneyThisCourse; // 0x30  what the tee multiplier added
    s32  tourCardMoneyThisCourse; // 0x34  what the TOUR card level added
    s32  sideGamesMoneyThisCourse; // 0x38  the hole contests' prizes (GameHoleContests.c)
    s32  wagerMoneyThisCourse;  // 0x3C  what GM_Earnings_AwardDoubleMoney paid
} CourseMoneyTracking;

#define MAX_SHOT_SURFACES 20            // scoring landings kept for one shot
#define SKILLZONE_MAX_TARGETS 40        // targets on a hole of a target game

// Bits of Player.uSGFlags. FINISHED to WAS_IN_WATER, and GAME_OVER to ENDED_LOSSES, are speed golf for
// points (mode 7); its replay is the hole played again from the tee by a player who has holed out first.
#define PLAYER_SG_RUNNING   0x1         // the golfer is running to the ball, in first person
#define PLAYER_SG_COUNTDOWN 0x2         // the countdown before the hole is on
#define PLAYER_SG_GO        0x4         // the countdown is over; nothing reads it but to clear it
#define PLAYER_SG_FINISHED  0x8         // holed out, or the hole ended without that
#define PLAYER_SG_REPLAY_HOLED  0x10
#define PLAYER_SG_DRIVE_MEASURED 0x20   // Player.fDriveLength is set
#define PLAYER_SG_REACHED_GREEN 0x40
#define PLAYER_SG_REPLAY_REACHED_GREEN 0x80
#define PLAYER_SG_TAKING_POINTS 0x100   // points pass to this player until the other has finished too
#define PLAYER_SG_HOLE_IN_ONE   0x200
#define PLAYER_SG_WAS_IN_SAND   0x400   // } cleared when the ball is holed
#define PLAYER_SG_WAS_IN_WATER  0x800   // }
#define PLAYER_SG_READY_SENT    0x1000  // kEventID_SpeedgolfReady is out
#define PLAYER_SG_GAME_OVER     0x2000
#define PLAYER_SG_GAME_ENDING   0x4000  // somebody's points ran out; GAME_OVER once that has been shown
#define PLAYER_SG_LOST          0x8000  // } who by that, until the event for it is given
#define PLAYER_SG_WON           0x10000 // }
#define PLAYER_SG_THREE_WINS    0x20000 // } the run of holes that the one just over made or ended, until its
#define PLAYER_SG_MORE_WINS     0x40000 // } event is given
#define PLAYER_SG_ENDED_LOSSES  0x80000 // }
#define PLAYER_SG_SHOT_PUT_OFF  0x100000    // the golfer could not go back to the shot state, as the other
                                            // player did in the same frame; looked at after the next shot
#define PLAYER_SG_RUN_TIP1      0x200000    // } the run's tips still to show: for standing still and for
#define PLAYER_SG_RUN_TIP2      0x400000    // } moving on the first hole, and for moving on the second
#define PLAYER_SG_RUN_TIP3      0x800000    // }
#define PLAYER_SG_RUN_TIP_TIMED 0x1000000   // a tip for moving is up, for Player.nSGTimer frames
#define PLAYER_SG_HOLE_OVER 0x2000000   // the hole is over for the player (mode 7 only)
#define PLAYER_SG_TIME_OUT  0x4000000   // the hole's time ran out before the shot; mode 13 sets it too
#define PLAYER_SG_GAME_DECIDED  (PLAYER_SG_GAME_ENDING | PLAYER_SG_GAME_OVER)

#define PLAYER_SG_START_POINTS 3000     // Player.nSGPoints as a round starts

// Player.roundEventFlag.
#define ROUNDEVENT_DROVE_GREEN 0x1  // drove the green of a par 4 or longer
#define ROUNDEVENT_HIT_WATER   0x2

#define PLAYER_NUM_ROUND_SCORES 4       // Player.roundscore
#define PLAYER_NUM_VIEWS        2       // Player.viewControllerID

#define GM_STROKE_LIMIT   10            // the strokes after which a player picks the ball up
#define HOLE_NOT_FINISHED 999           // the strokes or putts of a hole conceded or not played to the end
#define HOLE_PUTTS_NOT_COUNTED 10       // a hole with this many putts or more (HOLE_NOT_FINISHED) is left out
                                        // of the putting statistics

// A player in the current round (human or CPU). 0xEF8 bytes.
typedef struct Player {
    s32  PlayerID;              // 0x000
    s32  unk4;                  // 0x004
    GolferData_t data;          // 0x008
    s8   modStats[NUM_ATTRS];   // 0x148  modifiers on top of the record
    // The player's scores and round statistics.
    s32  strokes[18];           // 0x154  strokes taken per hole
    s32  putts[18];             // 0x19C  putts per hole (GM_PlayerAddStroke)
    s32  modepoints[18];        // 0x1E4  per hole, the mode's points (match play and Skins: 1 = hole
                                //        won, by a team on its first player)
    s32  skinwin[18];           // 0x22C  skins: the money won per hole
    s32  skinwins;              // 0x274  skins: their sum, paid at the end
    s32  matchwins;             // 0x278  match play: holes won (a team's on its first player);
                                //        Skins: how many skins
    s32  roundscore[PLAYER_NUM_ROUND_SCORES];   // 0x27C  a tour event's rounds; nothing sets it but to 0
    u8   playercut;             // 0x28C  the player missed the cut; nothing sets it but to 0
    u8   unk28D[3];
    s32  timetaken[18];         // 0x290  per hole; mode 13 keeps the time the player has left here, in frames
    s32  playoffrelscore;       // 0x2D8  the score to par over the playoff
                                //        (GM_GetGolferRelativeCumulativeScore); nothing sets it but to 0
    s32  longestdrive;          // 0x2DC  the round's longest drive, in yards
                                //        (GM_RecordIndividualShotStats)
    s32  longestputt;           // 0x2E0  the round's longest holed putt, in feet
    u8   fairways[18];          // 0x2E4  per hole: the drive of a par 4 or 5 found the fairway (or
                                //        the green, or the hole)
    u8   gir[18];               // 0x2F6  per hole: a green in regulation (on it in par - 2 strokes
                                //        or fewer)
    s32  roundEventFlag;        // 0x308  ROUNDEVENT_*, this round (GM_RecordBonusShotStats)
    u8   hitObstacle;           // 0x30C  the shot hit a course object (kEventID_CollisionObject)
    u8   hitFlag;               // 0x30D  the shot hit the flagstick (kEventID_CollisionPin)
    u8   hitWaterThisShot;      // 0x30E  the ball touched water on this shot (PsBallFx.c)
    u8   hitSandThisShot;       // 0x30F  the ball touched a bunker (SURFCLASS_SAND_e, PsBallFx.c)
    u8   hitSandThisHole;       // 0x310  set from hitSandThisShot after a shot
                                //        (GM_RecordBonusShotStats), cleared by GM_ClearHoleBonusStats;
                                //        the tour's bunker stats
    u8   hitWaterThisHole;      // 0x311  set after a shot with hitWaterThisShot (GM_RecordBonusShotStats)
    u8   madeittogreen;         // 0x312  set when a shot finished on the green or in the hole
                                //        (GM_RecordBonusShotStats)
    u8   unk313;
    CourseMoneyTracking money;  // 0x314  the round's money by kind (GM_Earnings_AwardMoney)
    // The shot being set up.
    s32  club;                  // 0x354
    s32  preferredClub[SHOT_TYPES_MAX_e]; // 0x358  the club for each shot kind: AIBrain_SetupShot's pick,
                                //        then the player's (EVENT_NextClub, EVENT_PrevClub)
    f32  direction;             // 0x378  aim angle, radians
    f32  strength;              // 0x37C  0..1 (up to 1.5)
    s32  type;                  // 0x380  SHOT_TYPE_ (physics.h): 0 putt, 1 drive, 2 chip, 3 pitch,
                                //        4 punch, 5 flop
    s32  stance;                // 0x384  ShotStance_t, from EXPERT_ChooseStance
    f32  clubDirection[4];      // 0x388  the clubface direction at impact
    f32  strokeDirection[4];    // 0x398  the swing path direction, which carries the shot's shape
                                //        (both handed to Physics_ShotImpact)
    s32  shape;                 // 0x3A8  ShotShape_t: what the aim point (or a lesson) asks the CPU to
                                //        play
    u8   perfect;               // 0x3AC  no error / no forgiveness when set
    u8   unk3AD[3];
    s32  savedShotType;         // 0x3B0  the shot kind last planned (AIBrain_SetupShot) or stepped to
                                //        (NextShotType, event.c, which leaves out putt to pitch
                                //        and the steps near the green); only replays copy it
    f32  Pos[4];                // 0x3B4
    f32  PreShotBallPos[4];     // 0x3C4  where the ball lay before the shot
                                //        (GM_BumpBallForObstructions drops it back here)
    SW_sSwingData swing;        // 0x3D4
    u8   tcsInitialized;        // 0xA04  the swing has been set up (SW_vInitSwing); cleared as the
                                //        swing state ends
    u8   unkA05[3];
    s32  Controller;            // 0xA08  PlayerCtrl_t
    s32  viewControllerID[PLAYER_NUM_VIEWS];   // 0xA0C  the views (ViewController_t) the player uses
    f32  targetPos[4];          // 0xA14
    f32  bouncePos[4];          // 0xA24  where the shot is planned to come down: targetPos as last
                                //        set (AICore_SetTarget); drawn as the target marker
    f32  originalTargetPos[4];  // 0xA34  the aim point as chosen; a CPU's is not moved when the
                                //        shot is fitted to its club, and its misses are measured
                                //        from it (ai_brain.c)
    f32  TeePosn[4];            // 0xA44  the player's tee on the current hole: the hole's tee of the
                                //        player's tee set (GM_InitBallsToTee; speed golf's re-tees)
    f32  targetDistance;        // 0xA54  to the target
    f32  bounceDistance;        // 0xA58  to bouncePos
    f32  rotationTargetMomentum; // 0xA5C  turns the aim left or right, -1..1, built up while the D-pad
                                 //        is held (Target.c)
    f32  distanceTargetMomentum; // 0xA60  moves the aim target nearer or farther, -1..1;
                                 //        plus or minus TARGET_MOMENTUM_AT_LIMIT at a limit
    f32  distanceToPin;         // 0xA64  yards from where the shot starts to the pin
    s32  targetedSurfaceID;     // 0xA68  surface type under the target, -1 none, SURFACE_GREEN on
                                //        the cup
    f32  BPtargetPos[4];        // 0xA6C  the placement point: where the ball would be placed
                                //        (GS_PLACE_BALL); speed golf: where the runner is
    // The ball placement point (GS_PLACE_BALL; speed golf's runner): stick and D-pad inputs,
    // -1..1, eased back to 0 by 0.05 a frame (PlaceBall_UpdateMomentums), and its heading.
    f32  BProtationTargetMomentum; // 0xA7C  turns the heading
    f32  BPXdistanceTargetMomentum; // 0xA80  moves the point sideways
    f32  BPZdistanceTargetMomentum; // 0xA84  moves it forward
    f32  BProtation;            // 0xA88  radians (speed golf: the run's heading)
    f32  BProtationX;           // 0xA8C  speed golf: the C stick's y, -1..1, which tilts the run's camera
                                //        (SpeedGolf_ReadSticks)
    PhysicsBall_t ball;         // 0xA90  the player's ball
    f32  ballRot[4];            // 0xB4C  a quaternion, identity at setup
    PhysicsBall_t estimatedBall; // 0xB5C  a copy of the ball: as it lay before the shot, then the
                                //        look-ahead copy launched with it (STATEFUNC_SimulateInit)
    TCharacter* pCharacterAnim;  // 0xC18  the golfer on screen
    f32  timer;                 // 0xC1C  seconds a CPU has spent in GS_SHOT_SETUP
    f32  delayTime;             // 0xC20  seconds in the swing state without a button or a swing; starts again
                                //        at 10
    s32  driveDist;             // 0xC24  added to GM_Pga_StatCounts.totalDriveDistance at the end of a hole
                                //        (GameModeDriverPGATour_EndHole)
    u8   mulligan;              // 0xC28  the one mulligan of a one-per-player mode is used
                                //        (GM_PlayerTakeMulligan)
    u8   lastShotOB;            // 0xC29  the last shot cost a penalty stroke (GM_CheckForBallOOB;
                                //        cleared at the next hit); quarters a CPU's overconfidence
    s8   OBCount;               // 0xC2A  penalty strokes in a row: a CPU gets 25 attribute points
                                //        each (ai_brain.c) and concedes after three
    u8   tapInCheat;            // 0xC2B  the gimme's tap-in was worked out by the end of the fade to it
    u8   tapInFound;            // 0xC2C  the gimme's tap-in rehearsal (GS_FADE_TO_TAP_IN) has settled;
                                //        while a ball moves: whether the golfer reacts early is decided
                                //        (GM_SimulateBallMovement)
    u8   shotLimitExceeded;     // 0xC2D  the stroke limit holed the ball; no mulligan then
    u8   usedMulligan;          // 0xC2E  a mulligan was taken (GM_PlayerTakeMulligan), until the
                                //        next swing state (STATEFUNC_SwingInit)
    u8   usedMulliganThisHole;  // 0xC2F  a mulligan was taken on this hole
    s32  nRehearseState;        // 0xC30  RehearseState
    u8   unkC34[4];
    s32  nRunDelay;             // 0xC38  speed golf: frames left before the player may run, -1 when over
                                //        (SpeedGolf_TickRunDelay)
    s32  uSGFlags;              // 0xC3C  speed golf: PLAYER_SG_*
    s32  nUnreadRunStartLie;    // 0xC40  speed golf: the ball's lie as the shot's GS_SIMULATE starts
    s32  nSGPoints;             // 0xC44  speed golf mode 7: PLAYER_SG_START_POINTS at first; 0 loses
                                //        (the winner gets the points of both)
    u64  uSGEventFlags;         // 0xC48  speed golf: the events given on the hole (SGEVENT_FLAG), less
                                //        the bests since beaten by the other's replay
    f32  fDriveLength;          // 0xC50  speed golf: the tee shot's length from the tee (TeePosn),
                                //        then the replay's longer drive
    s32  nSGTimer;              // 0xC54  speed golf: a frame countdown (the start, the run to the ball, the
                                //        end of a hole)
    s32  nUISlot;               // 0xC58  the HUD view in the messages a round sends its UI; speed golf sets
                                //        GUI_VIEW_PLAYER1 or GUI_VIEW_PLAYER2
    s32  nSGPointsTimer;        // 0xC5C  speed golf: frames until the next 5 points pass to this player, who
                                //        has holed out, from the other, who has not
    s32  nSGHoleOutStrokes;     // 0xC60  speed golf: strokes when the player holed out
    s32  nSGGreenStrokes;       // 0xC64  speed golf: strokes when the ball reached the green
    f32  fSGPinDistance;        // 0xC68  speed golf: the ball's distance from gpGame->pPinPos then
    s32  nSGHoleScore[18];      // 0xC6C  speed golf, per hole: mode 7 the points after it, modes 6
                                //        and 8 seconds plus 3 a stroke (SpeedGolf_SetHoleTime)
    f32  fRunPace;              // 0xCB4  speed golf: the run's pace; a human's goes up with each press of
                                //        INPUT_RUN_PACE and falls on the other frames
    s32  nRunPaceIdleFrames;    // 0xCB8  speed golf: frames since that button was last pressed
    f32  vMoveStep[3];          // 0xCBC  the placement point's or the runner's last push in yards: [0]
                                //        sideways, [2] forward (PlaceBall_UpdateMomentums); the first-person
                                //        camera's step is three times its length
    u8   unkCC8[0xCD0 - 0xCC8];
    // Mode 12 and the target games (modes 13..17, GameMode_SkillZoneBase.c)
    s32  collisionCount;        // 0xCD0  how many surfaces this shot has scored on (modes 12, 13 and 14)
    s32  collision[MAX_SHOT_SURFACES];  // 0xCD4  and which: rows of gSurfaceTypes
    s32  nBonusMeter;           // 0xD24  mode 12: a bonus meter, 0..100
    s32  nHolePoints[18];       // 0xD28  mode 12: the points per hole (the shots' currentshotcash)
    s32  holeCollisions[18];    // 0xD70  scoring landings per hole; modes 16 and 17 count only those paid
                                //        the prize for hitting every target
    s32  currentshotcash;       // 0xDB8  mode 12: this shot's points (points x hits x multiplier)
    s32  shotmultiplier;        // 0xDBC  the shot's multiplier: 2, 3 or 5 by chance in modes
                                //        13 and 16, else 1; in mode 12 the best the shot has
                                //        landed on, from the prize table
    s32  ballsHit;              // 0xDC0  shots taken (modes 13, 14 and 15), or balls left (modes 16 and 17)
    s32  bonusBallsHit;         // 0xDC4  shots taken with a multiplier (modes 13 and 16)
    s32  ballsEarned;           // 0xDC8  mode 17: extra balls earned
    s32  targetsHit;            // 0xDCC  cleared for a hole, never read
    s32  totalTargetsHit;       // 0xDD0  target hits (not counted in mode 14)
    s32  bonusTimeEarned;       // 0xDD4  mode 13: time added, in frames
    s32  totalMoney;            // 0xDD8  the score, in money, never below 0; a challenge medal can ask for
                                //        so much (PlayNowMode.c)
    s32  longestDrive;          // 0xDDC  modes 13 and 16: the longest drive
    s32  bullsEyes;             // 0xDE0  hits on a target's center that counted
                                //        (SURFACE_TARGET*_BULLSEYE; never in mode 15)
    s32  greensHit[SKILLZONE_MAX_TARGETS];  // 0xDE4  hits per target
    s8   currentCup;            // 0xE84  the target the player aims at (GameModeSkillZoneBase_SetCup)
    u8   unkE85[3];
    s32  horseLetters;          // 0xE88  mode 15 (HORSE): out at SKILLZONEHORSE_NUM_LETTERS
    s32  bestStreak;            // 0xE8C  the longest run of target hits
    s32  currentStreak;         // 0xE90  the current run
    s32  targetsStolen;         // 0xE94  mode 14: targets taken from the other player
    s32  lastbonuscounter;      // 0xE98  shots in a row without a multiplier
    s8   currentGreenIndex;     // 0xE9C  mode 17: the next target to hit, in order
    s8   timerOut;              // 0xE9D  mode 13: the time ran out with a shot under way
    s8   allTargetsHit;         // 0xE9E  the prize for hitting every target has been paid
    u8   unkE9F;
    // The long-drive modes (22 and 26). A drive's LongDriveKind (game/modes/longdrive.h) says whether it
    // is a fair one and what it scores.
    s32  nDrivesTaken;          // 0xEA0  every drive
    s32  nFairDrives;           // 0xEA4  the fair ones
    s32  nBestDrive;            // 0xEA8  the longest fair drive
    f32  vUnreadBestDrivePos[3]; // 0xEAC  where its ball ended
    u8   unkEB8[0xEBC - 0xEB8];
    s32  nDriveScore;           // 0xEBC  the points (never below 0)
    s32  nAverageDrive;         // 0xEC0  nFairDriveTotal / nFairDrives
    s32  nFairDriveTotal;       // 0xEC4  the fair drives' lengths added up
    s32  nUnreadFairwayDrives;  // 0xEC8  drives of kind LONGDRIVE_FAIRWAY
    s32  nBonusDrives;          // 0xECC  LONGDRIVE_BONUS
    s32  nUnreadRoughDrives;    // 0xED0  LONGDRIVE_ROUGH
    s32  nSandDrives;           // 0xED4  LONGDRIVE_SAND
    s32  nWaterDrives;          // 0xED8  LONGDRIVE_WATER
    s32  nPenaltyDrives;        // 0xEDC  LONGDRIVE_PENALTY
    u8   shotClockExpired;      // 0xEE0  the shot clock of an online game ran out (GM_PlayerTookShot);
                                //        nothing sets it
    u8   unkEE1[3];
    s32  shotClockExpiredCount; // 0xEE4  2 or 3 picks a message after a shot (GM_PlayerTookShot); nothing
                                //        sets it
    u32  replayFlags;           // 0xEE8  REPLAYFLAG_*: about the shot in play; a replay repeats the
                                //        reactions they record
    f32  timedReactionDist;     // 0xEEC  distance to the pin when the early reaction started
                                //        (GM_SimulateBallMovement)
    u32  BPtargetFlags;         // 0xEF0  BPTARGET_CAN_PLACE, BPTARGET_ON_CUP
    u8   unkEF4[0xEF8 - 0xEF4];
} Player;
LAYOUT_ASSERT(Player, 0xEF8);

// Player.replayFlags, cleared as a swing starts (STATEFUNC_SwingInit).
#define REPLAYFLAG_REPLAYING      0x1   // the shot is being replayed (REPLAY_Play)
#define REPLAYFLAG_REMOVE_BALL    0x2   // the golfer took the ball out of the cup after it
#define REPLAYFLAG_EARLY_REACTION 0x4   // the golfer reacted before the ball stopped, at timedReactionDist
#define REPLAYFLAG_TAP_IN         0x8   // the shot is a tap-in the game plays for the player

// A record: the value and who holds it (gSession.aAllTimeRecords, aSkillZoneRecords, aLongDriveRecords).
typedef struct GLOBAL_RECORD_t {
    s32  nValue;                // 0x00
    char szName[16];            // 0x04
} GLOBAL_RECORD_t;

// The sizes of the session's arrays.
#define NUM_SHIRTS       4      // TCharacterStyle.nShirt
#define NUM_STYLE_NAMES  6      // TCharacterStyle.aUnreadNames
#define NUM_MUSIC_ROWS   4      // the lists of EA Trax tracks, MUSIC_ROW_*

// The music's rows, the lists of EA Trax tracks the options switch on and off (GAME_OPTIONS_t.aRowsOn),
// by what is being played (SetStreamingContext).
enum {
    MUSIC_ROW_FRONT_END = 0,
    MUSIC_ROW_STANDARD = 1,     // stroke, match, skins, practice, Stableford and the team modes
    MUSIC_ROW_ARCADE = 2,       // speed golf, stroke play on points, the target games, long drive, battle
    MUSIC_ROW_OTHER = 3         // the rest: the PGA TOUR season, the ladder, the lessons, ...
};

#define PIN_SET_NONE (-1)       // GAME_GLOBALS_t.nPinSet: none chosen, every hole uses position 0

// Golfers the code picks by name: their places in gGolferTable.
typedef enum Golfer_t {
    GOLFER_WOODS_e = 0,
    GOLFER_SUPERTIGER_e = 1
} Golfer_t;

// The wind option (Wind_InitForHole rolls each hole's wind from it); the speeds are in mph.
typedef enum WIND_e {
    WIND_CALM = 0,              // speed 0..6
    WIND_LIGHT = 1,             // 2..12
    WIND_MODERATE = 2,          // 5..20
    WIND_STRONG = 3             // 12..31
} WIND_e;

// The green speed option: the faster, the less a ball on the green is slowed.
typedef enum GREEN_SPEEDS_e {
    GREEN_SPEED_SLOW = 0,
    GREEN_SPEED_MEDIUM = 1,
    GREEN_SPEED_FAST = 2,
    GREEN_SPEED_NUM
} GREEN_SPEEDS_e;

// The fairway speed option: the same for a ball on the fairway.
typedef enum FAIRWAY_SPEEDS_e {
    FAIRWAY_SPEED_SLOW = 0,
    FAIRWAY_SPEED_MEDIUM = 1,
    FAIRWAY_SPEED_FAST = 2,
    FAIRWAY_SPEED_NUM
} FAIRWAY_SPEEDS_e;

// The rough option: the longer, the more a ball in the rough is slowed.
typedef enum ROUGH_LENGTHS_e {
    ROUGH_LENGTH_SHORT = 0,
    ROUGH_LENGTH_MEDIUM = 1,
    ROUGH_LENGTH_LONG = 2,
    ROUGH_LENGTH_NUM
} ROUGH_LENGTHS_e;

// GAME_OPTIONS_t.aOptionFlags: on/off options, all on by default.
typedef enum OptionFlags {
    OPTION_CADDIE_TIPS = 0,             // CaddieTips.c
    OPTION_PUTTING_TIP = 1,
    OPTION_BREAK_LINE = 2,              // the putt's break line (GoBreakLine.c)
    OPTION_MENU_ONLY_3 = 3,             // only the menus set and read it
    OPTION_MENU_ONLY_4 = 4,             // the same, and the round's menu reads it
    OPTION_MENU_ONLY_5 = 5,             // only the menus set and read it
    OPTION_NO_WINDY_TEE_PRESHOT = 6,    // while off, a male golfer on the tee plays IGSKA_TEE_PRESHOT
                                        // when the wind option is above calm (char_state.c)
    OPTION_SWING_TRAIL = 7,             // the club's trail during the swing (Swing.c)
    OPTION_NUM_FLAGS
} OptionFlags;

// The game options (GAME_GLOBALS_t.options, 0x88 bytes). The levels are 0..5 from the menus; the mixer
// gets 0.2 x the level.
typedef struct GAME_OPTIONS_t {
    s8   nSfxVolume;            // 0x00  Gaud_SetSfxLevel
    s8   nMusicVolume;          // 0x01  Gaud_SetMusicLevel
    s8   nMenuOnlyLevel;        // 0x02  only the menus set and read it (messages 242, 254)
    s8   nUnreadLevel;          // 0x03  set to 1
    s8   nCommentaryVolume;     // 0x04  Gaud_SetCommentLevel; 4 while the lessons run
    u8   bGimmes;               // 0x05  the Gimmes option, default on
    u8   bSkipCameras;          // 0x06  camera states end at once
    u8   bVibration;            // 0x07  set on every controller whenever the options are set or
                                //       loaded (Session_SetVibration)
    u8   bMenuOnlyOption1;      // 0x08  } default on; only the menus set and read them
    u8   bMenuOnlyOption2;      // 0x09  } (messages 55, 58), the first also in the round's menu
    u8   unkA[2];
    s32  nWeather;              // 0x0C  a WEATHER_e (game.h)
    s32  nWind;                 // 0x10  a WIND_e
    s32  nMenuOnlyChoice;       // 0x14  0..2; only the menus set and read it (messages 231, 243)
    s32  nGreenSpeed;           // 0x18  a GREEN_SPEEDS_e, applied by Physics_SetGreenSpeedByType
    s32  nRough;                // 0x1C  a ROUGH_LENGTHS_e, applied by Physics_SetRoughLengthByType
    s32  nFairwaySpeed;         // 0x20  a FAIRWAY_SPEEDS_e, applied by Physics_SetFairwaySpeedByType;
                                //       the defaults leave it alone
    u8   aOptionFlags[OPTION_NUM_FLAGS];    // 0x24  by OptionFlags
    u8   bBoostEnabled;         // 0x2C
    u8   bSpinEnabled;          // 0x2D
    u8   aTracksOn[NUM_MUSIC_ROWS][TRAX_NUM_TRACKS];   // 0x2E  the track is played in the row
                                //       (StartBackgroundMusic; front-end messages 310, 311)
    u8   aRowsOn[NUM_MUSIC_ROWS];   // 0x7A  the row is on (SetStreamingContext picks
                                //       the row by game mode)
    u8   bEATraxOption;         // 0x7E  } only the EA Trax menu messages set and read them
    u8   unk7F;
    s32  nEATraxOption;         // 0x80  } (GM_vSetEATraxOptions)
    u8   bPuttingGrid;          // 0x84  the green grid shows with the putter (GoGreenGrid.c); the
                                //       lessons turn it on for LESSON_PUTT..LESSON_SLICE
} GAME_OPTIONS_t;
LAYOUT_ASSERT(GAME_OPTIONS_t, 0x88);

// A player's style: shirt, glove and ball (GAME_GLOBALS_t.aCharacterStyles, 0x40 bytes each).
typedef struct TCharacterStyle {
    s8   nShirt;                // 0x00  0..3: the shirt worn, "shirt<n>" (none for 0;
                                //       Character_SetClubsAndClothes); stepped on for another
                                //       player on the same golfer (GameMode5, the menus)
    u8   nUnread;               // 0x01  cleared by Session_OpenONCE and the golfer setup
    s8   nGlove;                // 0x02  the glove worn, "glove<n>" (none for 0 or less): a created
                                //       golfer's SaveProfile.nGolferGlove, else 0
    u8   unk3[5];
    u64  aUnreadNames[NUM_STYLE_NAMES]; // 0x08  names, each packed into 64 bits (SKA_PackName)
    u8   nBallLogo;             // 0x38  the logo on the golfer's ball (a row of gGolfBallLogoTextureNames,
                                //       0xFF none; read as s8): the golfer record's, or the created golfer's
    u8   nUnreadBallType;       // 0x39  0..3, from the SPIN attribute for a pro
    u8   unk3A[6];
} TCharacterStyle;
LAYOUT_ASSERT(TCharacterStyle, 0x40);

// The kinds of record (HighScoreRecords_CheckRecord). The first RECORD_NUM_COURSE_KINDS are kept per
// course and for all time.
typedef enum HSR_RecordTypes_t {
    RECORD_LOW_ROUND = 0,       // strokes
    RECORD_LONGEST_DRIVE = 1,   // yards
    RECORD_LONGEST_PUTT = 2,    // feet
    RECORD_GREENS = 3,          // greens hit in regulation
    RECORD_FEWEST_PUTTS = 4,
    RECORD_FAIRWAYS = 5,        // fairways hit
    RECORD_EAGLES = 6,
    RECORD_BIRDIES = 7,
    RECORD_SKILLZONE = 8,       // a target game's money
    RECORD_LONG_DRIVE = 9       // a long-drive contest's score
} HSR_RecordTypes_t;

// The sizes of the record tables (GAME_RECORDS_t in game/save.h and the session's).
#define RECORD_NUM_COURSE_KINDS     8   // the kinds kept per course and for all time
#define RECORD_NUM_PLACES           5   // the places kept of each record, the best first
#define RECORD_NUM_SKILLZONE_HOLES  3
#define RECORD_NUM_SKILLZONE_TYPES  3   // one per target game (HSR_SkillzoneRecord_t)
#define RECORD_NUM_LONG_DRIVE_HOLES 5
#define RECORD_NUM_LONG_DRIVE_TYPES 2   // one per LONGDRIVE_VARIANT_*

// Which target game a hole's RECORD_SKILLZONE table is for (gSession.aSkillZoneRecords's second index).
typedef enum HSR_SkillzoneRecord_t {
    SZ_RECORDS_TARGET = 0,              // GM_SkillZoneTarget_mode
    SZ_RECORDS_TARGET_TO_TARGET = 1,    // GM_SkillZoneTargetToTarget_mode
    SZ_RECORDS_TIMED = 2,               // GM_SkillZoneTimed_mode
    SZ_RECORDS_NONE = 3                 // any other mode
} HSR_SkillzoneRecord_t;

// The place a result takes in the record tables (HighScoreRecords_CheckRecord). A target game's or a
// long-drive contest's own table counts as the course's.
typedef enum HSR_RecordSetTypes_t {
    RECORD_PLACE_NONE = 0,
    RECORD_PLACE_COURSE_TOP_5 = 1,
    RECORD_PLACE_COURSE_BEST = 2,
    RECORD_PLACE_ALL_TIME_TOP_5 = 3,
    RECORD_PLACE_ALL_TIME_BEST = 4
} HSR_RecordSetTypes_t;

// A course's records (the 'rcrd' stream block, RECORDS_LoadFromStream): the top 5 of each kind, as in the
// all-time records (aAllTimeRecords).
typedef struct CourseRecord {
    GLOBAL_RECORD_t aRecord[RECORD_NUM_COURSE_KINDS][RECORD_NUM_PLACES];  // 0x000
} CourseRecord;
LAYOUT_ASSERT(CourseRecord, 0x320);

#define NUM_COURSE_RECORDS 21   // 0xF00..0x50A0 of the session

// The game's outer state (GAME_GLOBALS_t.nGameType): GoEntry.c's loop runs one step for it and moves it
// on. Not the round's game mode (gpGame->nMode, GM_ModeType_t).
typedef enum GAME_MODE_e {
    GAMESTATE_BOOT = 0,         // decides what follows the boot
    GAMESTATE_STARTUP = 1,      // the start-up screens
    GAMESTATE_FE_RUN = 3,       // the front end (the menus)
    GAMESTATE_IG_SETUP = 4,     // starts a round (GO_vInitIG)
    GAMESTATE_IG_LOAD_HOLE = 5, // loads a hole
    GAMESTATE_IG_PLAY_HOLE = 6, // plays it (the frame loop)
    GAMESTATE_IG_EXIT_HOLE = 7, // after the frame loop: the next hole, or the round's end
    GAMESTATE_IG_SHUTDOWN = 8,  // shuts the round down
    GAMESTATE_ERROR = 9,        // an error: the loop only prints a message; no code sets it
    GAMESTATE_FE_SETUP = 10,    // starts the front end (GO_vInitFE)
    GAMESTATE_RESET = 12,       // resets the console
    GAMESTATE_QUIT = 13         // leaves the loop; no code sets it
} GAME_MODE_e;

// How the main loop is left (GAME_GLOBALS_t.nExitMode), which decides the next game state.
typedef enum ExitMode {
    EXITMODE_NORMAL = 0,        // on to the next state
    EXITMODE_RESET = 2,         // reset the console
    EXITMODE_PLAY_NOW = 3       // from a round into a Play Now challenge; no code sets it
} ExitMode;

// GAME_GLOBALS_t.uFlags bits. SESSION_DEMO_SETUP is the E3 show demo: play stops after two minutes without a
// button press (a demo round: after two minutes, or at any button), and a round that ran out of time is
// followed by a demo round (DEMO_Start, with one CPU golfer).
// Set up, it also makes the one player a CPU, gives everyone 105 in every attribute and clear weather, and
// it takes away the earnings and the caddie's tips. No code sets any of the bits.
#define SESSION_START_IN_ROUND    0x1     // the boot goes straight into a round, past the menus
#define SESSION_ALT_ATTRIBUTES    0x2     // CPU pros use their crapStats ratings in every mode
#define SESSION_NO_LOADING_SCREEN 0x4     // no loading screen; the boot goes into a round as well
#define SESSION_UNREAD            0x40    // cleared at the boot and never tested
#define SESSION_FULL_BAGS         0x200   // every club in every bag
#define SESSION_SKIP_STARTUP      0x400   // no start-up screens
#define SESSION_QUIT_WAIT         0x1000  // leaving the game stops the menus' audio and waits for the
                                          // textures being loaded
#define SESSION_DEMO_SETUP        0x4000
#define SESSION_DEMO_STAGED       0x8000  // with SESSION_DEMO_SETUP, a staged demo: every hole is Pebble
                                          // Beach's 18th and the clubface is always square
#define SESSION_DUMMY_PROFILE     0x20000 // the boot gives player 0 a profile named "Dummy"

// GAME_GLOBALS_t.nPaused.
#define SESSION_PAUSED                1     // the pause menu, or a menu that uses it
#define SESSION_PAUSED_FOR_CONTROLLER 2     // until every pulled controller is back; nothing sets it

typedef struct GAME_GLOBALS_t {
    u32  uFlags;                // 0x000  SESSION_
    s32  nGameType;             // 0x004  the game's outer state (GAME_MODE_e)
    u8   bDemo;                 // 0x008  the game the menus start is the demo (set by
                                //        FE_MessageTable.c GM_vStartDemo; DEMO_Start runs as the
                                //        menus fade out): no GameBreakers, hole contests, EASBio
                                //        wins or end-of-game scorecard
    u8   unk9[3];
    s32  nExitMode;             // 0x00C  how the main loop was left (ExitMode)
    u8   nSplitScreen;          // 0x010  0 single view, else split screen (2 = side by side); no
                                //        luck, no phantom
    u8   bLowDetail;            // 0x011  split screen on a low-detail hole: no shadows or grass, and objects
                                //        are not sorted (gomainloop.c)
    u8   bEndLoop;              // 0x012  ends the main loop of a round (game type 6) or the
                                //        start-up (1): GO_vSwitchGameMode (gomainloop.c) checks and clears
                                //        it; set at the end of a game, by the end-of-round screen,
                                //        a replay, the lessons and the fade to black
    u8   bReplay;               // 0x013  a saved replay is playing: no luck swap, no spin, instant launch
    s32  nPaused;               // 0x014  0 running, else SESSION_PAUSED*; 3 is tested too, but nothing
                                //        sets it
    f32  fFrameTime;            // 0x018  seconds per frame
    f32  fSecondTimer;          // 0x01C  adds up frame times to raise an event each second (gomainloop.c)
    s32  nFrameCount16ths;      // 0x020  nFrameCount in sixteenths of a frame
    s32  nFrameCount;           // 0x024  frames counted
    s32  nRoundsStarted;        // 0x028  one more each time a round is set up
    s32  nNumPlayers;           // 0x02C
    s32  nController[NUM_PLAYER_SLOTS]; // 0x030  per player
    s32  nGolfer[NUM_PLAYER_SLOTS]; // 0x044  golfer index per player
    s32  nTeeSet[NUM_PLAYER_SLOTS]; // 0x058
    u32  uBag[NUM_PLAYER_SLOTS];    // 0x06C  per player, 0 = the record's own
    u8   unk80[0xD28 - 0x80];
    u8   bClothesUpdateIG[NUM_PLAYER_SLOTS];  // 0xD28  } the golfer is to be dressed again,
    u8   bClothesUpdateFE[NUM_PLAYER_SLOTS];  // 0xD2D  } in a round or on the menus (char.c)
    u8   unkD32[0xD38 - 0xD32];
    TCharacterStyle aCharacterStyles[NUM_PLAYER_SLOTS];  // 0x0D38
    GAME_OPTIONS_t options;     // 0x0E78
    CourseRecord aCourseRecord[NUM_COURSE_RECORDS];    // 0x0F00  per course
    GLOBAL_RECORD_t aAllTimeRecords[RECORD_NUM_COURSE_KINDS][RECORD_NUM_PLACES];    // 0x50A0
    // 0x53C0: the target games' (modes 16, 17 and 13), per hole
    GLOBAL_RECORD_t aSkillZoneRecords[RECORD_NUM_SKILLZONE_HOLES][RECORD_NUM_SKILLZONE_TYPES]
                                     [RECORD_NUM_PLACES];
    // 0x5744: the long-drive contests', per hole (GameMode22_GetHoleRecordIndex) and variant
    GLOBAL_RECORD_t aLongDriveRecords[RECORD_NUM_LONG_DRIVE_HOLES][RECORD_NUM_LONG_DRIVE_TYPES]
                                     [RECORD_NUM_PLACES];
    u32  nSeed;                 // 0x5B2C
    char* szHoleFileOverride;   // 0x5B30  while bHoleFileOverride is set: the file
                                //         StreamManagerHole_StreamFiles streams for every hole instead
                                //         of data/<course>/<hole>/hole.hog
    s32  bHoleFileOverride;     // 0x5B34  no code sets it
    s8   nPinSet;               // 0x5B38  the pin position every hole uses (0..3 or PIN_SET_NONE), copied to
                                //         gpGame->nPinSet[] at the start of a round
    u8   bStrokeLimit;          // 0x5B39  the stroke-limit option (GM_IsShotOverLimit), on by default
    u8   unk5B3A[2];
    f32  vSunPos[4];            // 0x5B3C  the position of the light shadows are cast from (shadow.c,
                                //         GoBallShadow.c); set per hole by Ter_CourseLoadCallback; the
                                //         fourth is 1 and not read
    u8   unk5B4C[0x5BD0 - 0x5B4C];
} GAME_GLOBALS_t;
LAYOUT_ASSERT(GAME_GLOBALS_t, 0x5BD0);

// GameState.nScoringType: how the round is scored (set by each mode's setup; GM_GetScoringType).
typedef enum GM_ScoringType_t {
    GM_SCORING_STROKES = 0,
    GM_SCORING_HOLES_WON = 1,           // match play
    GM_SCORING_SKINS = 2,
    GM_SCORING_STABLEFORD = 3
} GM_ScoringType_t;

// How a hole ends for a player if the ball drops now (gpGame->pfnGetPotentialHoleResult).
typedef enum GM_HoleResult_t {
    kGolferLosesHole = 0,
    kGolferTiesHole = 1,
    kGolferWinsHole = 2,
    kGolferHoleResultUnknown = 3    // playing alone, the mode would not end the hole yet, or the
                                    // PGA TOUR, which never says
} GM_HoleResult_t;

// GameState.nMulligans: the mode's mulligan rule (GM_GetMulligans; GM_PlayerTakeMulligan,
// GM_CanPlayerTakeMulligan).
typedef enum GM_MulliganType_t {
    GM_MULLIGANS_NONE = 0,
    GM_MULLIGANS_ANY = 1,               // any number
    GM_MULLIGANS_ONE_PER_NINE = 2       // one per player per nine (GM_ClearMulliganCounters at the turn)
} GM_MulliganType_t;

// The sets of holes a round can be (GM_SelectHoleSet).
typedef enum GM_HoleSelectType_t {
    GM_HOLES_NONE = 0,                  // the caller then selects its own (GM_SelectSingleHole)
    GM_HOLES_ALL = 1,
    GM_HOLES_FRONT_NINE = 2,
    GM_HOLES_BACK_NINE = 3,
    GM_HOLES_PAR5S = 4,
    GM_HOLES_PAR4S = 5,
    GM_HOLES_PAR3S = 6,
    GM_HOLES_ALL_ALT = 7                // all 18 too, but PlayNow_GetHolesLeft counts none for it
} GM_HoleSelectType_t;

// GameState.nPreShotAnimationsMode and nPostShotAnimationsMode: whether the golfer plays his
// animations before the shot (GM_DoPreshotAnimation) and his reaction after it
// (GM_IsValidPostShotGameType, which only asks for GM_ANIMS_OFF).
typedef enum GM_AllowAnimationsTypes_t {
    GM_ANIMS_OFF = 0,
    GM_ANIMS_ON = 1,
    GM_ANIMS_SOME = 2                   // pre-shot: always off the tee; elsewhere never with a wood,
                                        // or near an object or hazard, else 85% of the time
} GM_AllowAnimationsTypes_t;

// The game modes: GameState.nMode, what GM_GetModeType answers and GM_SetModeType sets up.
typedef enum GM_ModeType_t {
    GM_Stroke_mode = 0,
    GM_Match_mode = 1,
    GM_Skins_mode = 2,
    GM_OnlineTour_mode = 3,             // GM_SetModeType has no setup for it
    GM_Laddered_mode = 4,               // the ladder's matches (LadderedMode.c)
    GM_PlayNow_mode = 5,                // the Play Now challenges
    GM_SpeedGolfMatch_mode = 6,         // two-player speed golf, match play
    GM_SpeedGolfPoints_mode = 7,        // two-player speed golf on event points
    GM_SpeedGolf_mode = 8,              // speed golf, alone against the clock
    GM_Practice_mode = 9,
    GM_Replay_mode = 10,
    GM_Lessons_mode = 11,
    GM_StrokePoints_mode = 12,          // stroke play with points for the surfaces landed on
    GM_SkillZoneTimed_mode = 13,        // the target games, one hole each: 13 to 17
    GM_SkillZoneCapture_mode = 14,
    GM_SkillZoneHorse_mode = 15,
    GM_SkillZoneTarget_mode = 16,
    GM_SkillZoneTargetToTarget_mode = 17,
    GM_Stableford_mode = 18,
    GM_BestBall_mode = 19,
    GM_FourBall_mode = 20,
    GM_AlternateShot_mode = 21,
    GM_LongDrive_mode = 22,             // the long-drive contest
    GM_PgaTour_mode = 23,               // the PGA TOUR season
    GM_Realtime_mode = 24,              // the real-time events on the calendar
    GM_Battle_mode = 25,
    GM_LongDriveRace_mode = 26          // the two-player long-drive race
} GM_ModeType_t;

// The game state gpGame points at: the current game mode's rules, its data and callbacks.
typedef struct GameState {
    s32  nMode;                 // 0x000  a GM_ModeType_t
    s32  nScoringType;          // 0x004  GM_ScoringType_t
    s32  nMulligans;            // 0x008  GM_MulliganType_t
    s32  nMaxGolfers;           // 0x00C  the most players the mode is played with (4 in the team
                                //        modes, 1 in the solo ones); set by every mode, read nowhere
    s32  nMinGolfers;           // 0x010  the fewest (4 in the team modes, 2 in the two-player ones);
                                //        set by every mode, read nowhere
    s32  nCurCourse;            // 0x014  the course of the current hole
    s32  nHoleCourse[18];       // 0x018  the round's 18 holes: which course each comes from
    s32  nCurHoleNum;           // 0x060  the current hole's number on its course
    s32  nCurHole;              // 0x064  0..17 in the round
    s32  nHoleNum[18];          // 0x068  and which hole of that course (a custom round mixes courses)
    u8   bHoleSelected[18];     // 0x0B0  holes this round plays (GM_GotoNextSelectedHole)
    u8   bHoleSaved[18];        // 0x0C2  a copy of the selection: the playoff hole pool (GM_Pick_PlayOffHole)
    u8   bInPlayoff;            // 0x0D4  a playoff is being played (the tied modes' playoff starts)
    u8   bPlayoffFullRound;     // 0x0D5  the round before the playoff played all 18 holes
                                //        (GM_FullRoundOfGolf answers it during the playoff)
    u8   unkD6[2];
    s32  nPlayoffHoles;         // 0x0D8  playoff holes started
    s32  nCurrentRound;         // 0x0DC  the tour event's current round, from 0 (GameModeDriver_PGATour.c)
    s32  nNumRoundsToPlay;      // 0x0E0  the event's round count (1 outside a tour event)
    s32  nPinSet[18];           // 0x0E4  per hole: which of its four pin positions (TGD_TerrainInfo.pin)
                                //        is used
    s32  nLastUpdateFrame;      // 0x12C  gSession.nFrameCount at the last GM_Update or hole restart
    f32* pPinPos;               // 0x130  the current hole's pin (GoTerrainCollision.c sets it);
                                //        speed golf measures the ball's distance to it
    u8   bNextHoleSet;          // 0x134  the next hole is already chosen (PlayNowMode.c): GUI_PauseMenuClosed
                                //        loads it instead of stepping on; cleared at the start of a hole
    u8   bNeedToBuildPlayoffHoleList; // 0x135
    // The holes are not one course's 1..18 when any of these four is set (GM_SetCurrentCourse):
    u8   bCustomRound;          // 0x136  a custom round (nSaveSlot, nCustomRound)
    u8   bRandom18;             // 0x137  "Random 18" (COURSE_RANDOM_18, GM_BuildRandom18)
    u8   bDream18;              // 0x138  "Dream 18" (COURSE_TIGERS_DREAM_18, GM_BuildDream18)
    u8   nCompilation;          // 0x139  a compilation course, COMPILATION_1 .. COMPILATION_6
                                //        (GM_BuildCompilationCourse); 0 none
    u8   unk13A[2];
    s32  nSaveSlot;             // 0x13C  the save slot (0x10600 bytes each) of a custom round
    s32  nCustomRound;          // 0x140  the custom round in it (0x70 bytes each)
    s32  nFlybyButtonCounter[NUM_PLAYER_SLOTS]; // 0x144  per player: flyover button hold in frames,
                                //        cleared at the start of a hole
    s32  nAltCameraCounter[NUM_PLAYER_SLOTS]; // 0x158  per player: the same for the alternate-camera button
    u8   bHoleCompleted[NUM_PLAYER_SLOTS][18]; // 0x16C  per player and hole, cleared with the hole's score
    u8   unk1C6[0x1C8 - 0x1C6];
    // The mode's callbacks (0x1C8..0x26C). GM_SetModeType sets them all to defaults (mostly empty
    // stubs), then the mode's own setup replaces the ones it needs.
    void (*pfnInit)(void);      // 0x1C8  the mode's setup
    void (*pfnShutdown)(void);  // 0x1CC  the mode ends
    void (*pfnSetupNextGolfer)(void);   // 0x1D0  the next turn: whose shot it is, once every golfer
                                //        waits (GM_SetupGolfer_IfAllWaiting)
    s32  (*pfnGetHonors)(int ignore);   // 0x1D4  who plays next, leaving out player ignore
                                //        (PLAYER_NONE: nobody left out, or nobody to play)
    u8   (*pfnHoleFinished)(int PlayerID, u8 predict);  // 0x1D8  the hole is over; predict 1 only
                                //        asks (GM_CanPlayerTapIn)
    u8   (*pfnGameFinished)(u8 predict);    // 0x1DC  the game is over
    u8   (*pfnGoToPlayoff)(u8 predict);     // 0x1E0  whether a playoff starts; nothing in the game
                                //        calls the slot
    void (*pfnLoadHole)(void);  // 0x1E4  a hole starts (GM_InitForHole)
    void (*pfnEndHole)(void);   // 0x1E8  hole finished
    void (*pfnStartGamePreData)(void);  // 0x1EC  a round starts, before the course data and cameras
                                //        (GM_InitModule_PreDataStream)
    void (*pfnStartGamePostData)(void); // 0x1F0  a round starts, after the players are set up
                                //        (GM_InitModule_PostDataStream)
    void (*pfnEndGame)(void);   // 0x1F4  game finished
    u8   (*pfnIsPuttForLead)(int nPlayer);  // 0x1F8  holing this ball takes the lead
                                //        (GM_IsPuttForLead)
    u8   (*pfnIsPuttForWin)(int nPlayer);   // 0x1FC  holing this ball wins; asked before the
                                //        special ball pick-up
    s32  (*pfnGetCurrentLead)(int nPlayer); // 0x200  strokes, holes or skins ahead of the
                                //        best of the others, negative when behind
    s32  (*pfnGetPotentialLead)(int nPlayer);   // 0x204  the same if this putt drops
    s32  (*pfnGetPotentialHoleResult)(int nPlayer); // 0x208  how the hole ends if this ball
                                //        drops: a GM_HoleResult_t
    void (*pfnPreShotInit)(int nPlayer);    // 0x20C  the pre-shot state starts
                                //        (STATEFUNC_PreShotInit)
    void (*pfnEndTurnEndHoleNotGame)(int nPlayer);  // 0x210  the hole is over, the game is not
                                //        (GM_HoleFinished_GameNotFinished)
    void (*pfnScorecardClosed)(void);   // 0x214  the end-of-hole scorecard was closed
                                //        (GUI_PauseMenuClosed)
    void (*pfnHoledOut)(int nPlayer);   // 0x218  the ball was holed, or picked up at the stroke
                                //        limit (GM_PlayerTookShot); no mode sets it
    void (*pfnShotOverLimit)(int nPlayer);  // 0x21C  the stroke limit was reached
                                //        (GM_PlayerTookShot)
    void (*pfnUpdate)(void);    // 0x220  every frame of a round (GM_Update, game type 6)
    void (*pfnRestartHole)(void);   // 0x224  the hole restarts (GM_RestartHole)
    void (*pfnSwingUpdate)(int nPlayer);    // 0x228  every frame of the swing state
                                //        (STATEFUNC_SwingUpdate)
    void (*pfnResetShot)(int nPlayer);  // 0x22C  INPUT_RESET_SHOT, after any re-plan
                                //        (STATEFUNC_SwingUpdate, STATEFUNC_GreenMorphUpdate)
    u8   (*pfnRenderBallTarget)(int nPlayer);   // 0x230  nonzero: the ball target is drawn as in
                                //        the place-ball state (GM_RenderBallTarget)
    u8   (*pfnCheckControllerPulled)(void);    // 0x234  nonzero: an unplugged controller may be
                                //        checked for this frame (GM_CheckControllerPulled)
    u8   (*pfnOKToShoot)(int nPlayer);  // 0x238  nonzero (the default): the pre-shot state may
                                //        go on to the shot setup (STATEFUNC_PreShotUpdate)
    void (*pfnBallCollision)(int nPlayer);  // 0x23C  the ball in play hit something (event.c,
                                //        kEventID_Collision to kEventID_CollisionPin)
    s32  (*pfnTriggerSplash)(int nPlayer);  // 0x240  the ball touched a surface: returns an
                                //        effect to play too (CollisionEffect_t)
    void (*pfnCheckShotAwards)(int nPlayer);    // 0x244  a shot is over, in bounds
                                //        (EarningsManager_CheckShotAwards)
    void (*pfnEndGolferTurn)(int nPlayer); // 0x248  end of a golfer's turn
    void (*pfnInitialFlyByDone)(int nPlayer);   // 0x24C  the hole's opening flyover ended
                                //        (STATEFUNC_InitialFlyByExit)
    void (*pfnBallOOB)(int nPlayer);    // 0x250  the ball went out of bounds
    void (*pfnMulligan)(int nPlayer);   // 0x254  a mulligan was taken
    u8   (*pfnPickTarget)(int nPlayer); // 0x258  the re-plan button: the target modes pick the next
                                //        target; nonzero lets the re-plan run
    void (*pfnSetTimer)(int nPlayer, int nTime);    // 0x25C  the HUD hands back its clock's time, in frames
    void (*pfnHitBall)(int nPlayer);    // 0x260  the ball was hit (EVENT_HitBall)
    u8   (*pfnPickPrevTarget)(int nPlayer); // 0x264  "aim at the pin?" for a re-plan; the target
                                //        modes pick the previous target
    void (*pfnCollisionActor)(int PlayerID, int actorID);   // 0x268  the ball hit the world object
                                //        with this actor id (event.c)
    s32  (*pfnGreenType)(int PlayerID, int nGreenIndex);    // 0x26C  a target's TargetType, which
                                //        picks the models it is drawn with (GoDynObj.c)
    u8   bShowYardage;          // 0x270  show how far each shot went
    u8   bBallHitToggleUI;      // 0x271  the HUD is hidden when the ball is hit
    u8   bStrokeLimit;          // 0x272  a hole ends at GM_STROKE_LIMIT strokes
    u8   bPayGameBonus;         // 0x273  the end of the game pays the game rules (Earnings.c)
                                //        (EarningsManager_CheckEndOfGameAwards)
    u8   bDefaultScorecard;     // 0x274  scorecards are the standard ones, not the mode's own (GameMode.c)
    u8   bDisplayScorecard;     // 0x275  the mode shows scorecards, between holes and at the end (GameMode.c)
    u8   bAIPreshotSetup;       // 0x276  the game plans each shot (STATEFUNC_PreShotInit) and sets
                                //        up its aim marker (STATEFUNC_ShotSetupInit)
    u8   bCharacterPreshotReset; // 0x277  the golfer is reset before the shot (stateFunc.c)
    u8   bGimmesAllowed;        // 0x278  this mode allows gimmes
    u8   bAllowHoleRestart;     // 0x279  the hole may be restarted (GM_RestartHole)
    u8   bAIConcedes;           // 0x27A  a CPU may concede the hole (GM_CheckForAIConcede)
    u8   bRecordShotStats;      // 0x27B  } a shot, a hole and a game count in the profile's
    u8   bRecordHoleStats;      // 0x27C  } statistics (Earnings.c)
    u8   bRecordGameStats;      // 0x27D  }
    u8   bAutoSetupNextGolfer;  // 0x27E  GM_Update starts the next turn by itself, unless a scorecard is up
    u8   bDoFlyBy;              // 0x27F  the flyover plays as a hole starts or restarts
    u8   bDoMidholeFlyBy;       // 0x280  the mid-hole flyover button works
                                //        (GM_bIsMidholeFlybyButtonPressed)
    u8   bAllowCaddieTips;      // 0x281  a human's swing may open with a caddie tip, or a hole
                                //        contest's intro (STATEFUNC_SwingInit)
    u8   bHideUIOnSwing;        // 0x282  the HUD is hidden as the swing starts
    u8   bAllow3ShotCam;        // 0x283  a hit may go to the swing's slow-motion replay
                                //        (STATEFUNC_SwingUpdate)
    u8   bAllowShotReset;       // 0x284  the re-plan button works
    u8   bAllowGameBreakers;    // 0x285  the mode allows GameBreakers (GameEffects.c)
    u8   bAllowSpeedSlowButtons;    // 0x286  buttons speed up or slow down the ball's flight
                                //        (GameEffects_SetDoubleTime, GameEffects_SetHalfTime)
    u8   bAllowReplays;         // 0x287  in-flight replays are allowed
    u8   bAllowEnvironmentSounds;   // 0x288  the course's wind, trees, rain and ambience sound
                                //        (GameAudio.c)
    u8   bAllowCameraCollision; // 0x289  the camera keeps clear of the scenery (GoCamCont.c)
    u8   bAllowSpecialSwings;   // 0x28A  GolfCamera_ChooseSpecialSwing may pick a special swing camera
    u8   bNoWind;               // 0x28B  wind off
    u8   bBumpObstructions;     // 0x28C  move a ball resting against an obstruction
    u8   bTargetCycling;        // 0x28D  the re-plan button steps through the targets
    u8   bUnreadGameFinished;   // 0x28E  set when the game finishes
    u8   unk28F;
    s32  nPreShotAnimationsMode;    // 0x290  GM_AllowAnimationsTypes_t: the golfer's pre-shot
                                //        animation (GM_DoPreshotAnimation); not GM_ANIMS_OFF: the shot
                                //        setup starts CHARANIM_STAND, and a CPU's uses
                                //        CAMMODE_SHOT_SETUP
                                //        (STATEFUNC_ShotSetupInit)
    s32  nPostShotAnimationsMode;   // 0x294  GM_AllowAnimationsTypes_t: the golfer's reaction after
                                //        the shot (GM_IsValidPostShotGameType); not GM_ANIMS_OFF: the
                                //        ball's flight may wait for the camera (GM_SimulateBallMovement)
} GameState;
LAYOUT_ASSERT(GameState, 0x298);

// Who an aim point is for, as the hole's AI target network has it, one after the last node for each
// node. AITarget has the same values signed.
typedef struct AITargetRules {
    u8   nTeeSet;               // 0x0
    u8   nPinSet;               // 0x1
    u8   nSkill;                // 0x2
    u8   nAggression;           // 0x3
    u8   bPriority;             // 0x4
    u8   nShape;                // 0x5
    u8   nPower;                // 0x6
    u8   unk7;
} AITargetRules;
LAYOUT_ASSERT(AITargetRules, 8);

// An aim point (gAITargets, AI_Core.c): a spot on the hole a golfer may aim at. Its node's links are
// the points that a golfer whose ball is nearest to this one chooses from. nSkill, nAggression and
// nPower are the least a CPU golfer needs of an attribute, or, negative, the most it may have.
typedef struct AITarget {
    TNode* pNode;               // 0x0
    u8   bEnabled;              // 0x4  always set
    s8   nTeeSet;               // 0x5  the tee set it is for, -1 = any
    s8   nPinSet;               // 0x6  the pin position it is for, -1 = any
    s8   nSkill;                // 0x7  the attribute the shot depends on
    s8   nAggression;           // 0x8
    s8   bPriority;             // 0x9  taken when nothing else qualifies, and by humans
    s8   nShape;                // 0xA  ShotShape_t: the shape of the shot to it
    s8   nPower;                // 0xB
} AITarget;
LAYOUT_ASSERT(AITarget, 0xC);

// How a player's aim marker (or, while the ball is being placed, the placement marker) is drawn:
// the "tball" texture standing at the spot, over a shadow. Sizes are in yards. TARGET_Init,
// TARGET_SetupTarget and PlaceBall_SetupTarget fill it; for putts and chips TARGET_SetupTarget makes the
// marker smaller and still.
typedef struct TargetMarker {
    f32  fBobSpeed;             // 0x00  how far the placement marker moves each frame; 0: it is still
    f32  fBob;                  // 0x04  how far it is below its top now (0..fBobRange)
    f32  fPulseStep;            // 0x08  how fast the aim marker's three copies change shades; 0: one copy
    f32  fPulse;                // 0x0C  counts down from 0.5; below 0.125 the shades change places
    s32  nPulsePhase;           // 0x10  where the brightest copy is: top, middle, bottom (0..2)
    f32  fDrop;                 // 0x14  how far the marker is lowered (negative: raised)
    f32  fBobRange;             // 0x18  the bob's height; the three copies are half of it apart
    f32  fShadowSize;           // 0x1C  half the shadow's width
    f32  fShadowRaise;          // 0x20  how far the shadow is above the ground
    f32  fSize;                 // 0x24  half the marker's width
    u8   bOnScreen;             // 0x28  the aim marker was in front of the camera at the last
                                //       frame's check; the HUD's readout shows with it
    u8   unk29[3];
} TargetMarker;
LAYOUT_ASSERT(TargetMarker, 0x2C);

extern TargetMarker gTargetMarkers[NUM_PLAYER_SLOTS]; // per player
extern TNetwork*    gpPlaceBallNetwork;         // the outline the ball must be placed inside, NULL when
                                                // the hole has none
extern TX_STextureGroup* gpTargetShadowTexBank;    // } the "shadow" texture
extern TX_STextureGroupTexture* gpTargetShadowTex; // }
extern TX_STextureGroup* gpTargetBallTexBank;      // } the "tball" texture, the marker's
extern TX_STextureGroupTexture* gpTargetBallTex;   // }
extern f32          gPlaceBallTextColor[4];     // RGBA: the distances' color where the ball can go
extern f32          gPlaceBallBadTextColor[4];  // RGBA: and where it can't
extern f32          gPlaceBallMarkerColor[4];   // RGBA: the placement marker's color

// What the golfer feels about the shot (EmotionStruct_t.nEmotionType).
typedef enum PlayerEmotionType_e {
    EMOTION_GOOD = 0,
    EMOTION_BAD = 1,
    EMOTION_PRE_SHOT = 2,       // from setting up the shot to the swing
    EMOTION_UNUSED = 3,         // never set
    EMOTION_NEUTRAL = 4
} PlayerEmotionType_e;

// How strongly (EmotionStruct_t.nEmotionStrength).
typedef enum PlayerEmotionStrength_e {
    EMOTIONSTRENGTH_LOWEST = 0,
    EMOTIONSTRENGTH_LOW = 1,
    EMOTIONSTRENGTH_HIGH = 2,
    EMOTIONSTRENGTH_HIGHEST = 3
} PlayerEmotionStrength_e;

// The golfer's reaction to a shot. The situation scripts can ask for any of them; the code itself only
// picks VERY_GOOD, BEST, VERY_BAD and NEUTRAL.
typedef enum PlayerEmotionPostShotAnimationType_e {
    POSTSHOTANIM_GOOD = 0,
    POSTSHOTANIM_VERY_GOOD = 1,
    POSTSHOTANIM_BEST = 2,      // a winning ball in the cup, a GameBreaker
    POSTSHOTANIM_BAD = 3,
    POSTSHOTANIM_VERY_BAD = 4,  // out of bounds, the stroke limit
    POSTSHOTANIM_NEUTRAL = 5,
    POSTSHOTANIM_BAD_2 = 6,
    POSTSHOTANIM_BAD_3 = 7,
    POSTSHOTANIM_EARLY_GOOD = 8,    // } these can start while the ball still moves near the pin
    POSTSHOTANIM_EARLY_BAD = 9,     // } (GM_SimulateBallMovement)
    POSTSHOTANIM_NUM_TYPES = 10
} PlayerEmotionPostShotAnimationType_e;

// What the ball did last (Emotion_PostBallEvent).
typedef enum BallEmotionEvent_e {
    BALLEMOTIONEVENT_HIT = 0,
    BALLEMOTIONEVENT_COLLISION = 1,
    BALLEMOTIONEVENT_FIRST_BOUNCE = 2,
    BALLEMOTIONEVENT_TOP_OF_ARC = 3,
    BALLEMOTIONEVENT_IN_HOLE = 4,
    BALLEMOTIONEVENT_SWING_START = 5    // no ball event yet
} BallEmotionEvent_e;

#define SUSPENSE_NUM_CIRCLES 4  // the circles around the pin a rolling ball is rated by

// How a player feels about the shot, the reaction to it, and the rolling ball's
// suspense meter.
typedef struct EmotionStruct_t {
    s32  nEmotionType;          // 0x00  PlayerEmotionType_e
    s32  nEmotionStrength;      // 0x04  PlayerEmotionStrength_e
    s32  nAnimationType;        // 0x08  PlayerEmotionPostShotAnimationType_e
    s32  nPredictedType;        // 0x0C  } the same three as predicted while the ball still moves;
    s32  nPredictedStrength;    // 0x10  } Emotion_SetAnimationType copies the real ones here. The
    s32  nPredictedAnimationType; // 0x14  } golfer plays this reaction
    s32  nBallEvent;            // 0x18  BallEmotionEvent_e
    u8   bSuspenseActive;       // 0x1C  a ball is rolling near the pin: the suspense meter runs
    u8   bBallOffLine;          // 0x1D  it no longer heads for the pin, which stops the meter
    u8   bSuspenseChanged;      // 0x1E  nSuspenseCircle has changed and has not been read since
    u8   bTopOfArcBuildup;      // 0x1F  the crowd's build-up for a ball in flight near the pin has begun
    s32  nSuspenseCircle;       // 0x20  the smallest circle around the pin it has reached, 0 the
                                //       nearest; -1 none yet
} EmotionStruct_t;
LAYOUT_ASSERT(EmotionStruct_t, 0x24);

extern EmotionStruct_t gPlayerEmotions[NUM_PLAYER_SLOTS];   // per player

// emotion.c
int  Emotion_GetEmotionType(int ePlayerID);
int  Emotion_GetEmotionStrength(int ePlayerID);
int  Emotion_GetPredictedEmotionAnimationType(int ePlayerID);   // the reaction the golfer plays
void Emotion_SetAnimationType(int ePlayerID, int type);
void Emotion_SetPredictedAnimationType(int ePlayerID, int type);
void Emotion_PostBallEvent(int ePlayerID, int event);           // one of BallEmotionEvent_e
void Emotion_UpdatePlayerEmotion(int ePlayerID);
void Emotion_PostShotUpdate(int ePlayerID, u8 predicted);       // predicted: for the look-ahead ball
void Emotion_ResetSuspenseMeter(int ePlayerID);
u8   Emotion_GetSuspenseMeter(int ePlayerID, s32* pLevel);      // pLevel: 0..3, 3 the nearest; -1 none
void Emotion_UpdateSuspenseMeter(int ePlayerID);

extern GolferData_t gGolferTable[NUM_GOLFERS];   // STATS_GC.BIN as loaded
extern GolferData_t gCurGolferRecord;   // never filled; GolferStats_PostLoad
extern Player       gPlayers[NUM_PLAYER_SLOTS];
extern u8           gNumPlayersSetUp;   // the players set up for the round

// Player i by byte offset.
#define PLAYER(i) ((Player*)((u8*)gPlayers + (i) * sizeof(Player)))
// The size of a Player's fields from first up to next.
#define PLAYER_SPAN_SIZE(first, next) ((u32)&((Player*)0)->next - (u32)&((Player*)0)->first)
#define PLAYER_NONE 5       // nobody, where a player number is expected (gpGame->pfnGetHonors)

extern GAME_GLOBALS_t gSession;
extern GameState*   gpGame;

GM_ModeType_t GM_GetModeType(void);    // FETextureMgr.c: gpGame->nMode
int  GolferStats_GetStatIndexFromModelID(int modelID); // the gGolferTable row with that modelID, -1 none
int  Game_GetCurHoleNum(void);
f32  SW_GetSpinScale(s8 nSpin);         // how much spin SPIN allows: 0.15 at 0 .. 1.0 at 110 (Swing.c)
f32  SW_vGetNonPowerAttributeAffectedShotPower(int PlayerID);      // Swing.c
void SW_KillVibration(int PlayerID);      // stops the pad rumble (Swing.c)
void SW_vClearBoosts(int PlayerID);  // Swing.c

u8   EXPERT_ClubAvailable(int nPlayer, int club, int type);
int  EXPERT_FindAnyClub(int nPlayer, int type);
f32  EXPERT_PlrClubDistance(int nPlayer, int type, int club);
int  EXPERT_ChooseShotType(int nPlayer, f32 distance);
int  EXPERT_ChooseClub(int nPlayer, int type, f32 distance, u8 longest);
f32  EXPERT_ChooseStrength(int nPlayer);
s8   AI_FindNearestTarget(f32* pPos, f32* pOut);
void AI_DefaultTarget(int nPlayer);
void AI_NudgeAim(int nPlayer, f32 fAngle);
void AI_NudgeDistance(int nPlayer, f32 fYards);
int  EXPERT_AccuracyType(int nPlayer, int club, int lie, int type);
u8   EXPERT_Perfect(int nPlayer);
void EXPERT_Init(void);
void EXPERT_ResetBlingBling(int nPlayer);
void EXPERT_UpdateBlingBling(void);
// AICore_PhantomPuttMe's results.
#define CADDIE_AIM_NONE    0            // no aim point, or not worked out yet
#define CADDIE_AIM_READY   1            // it is in vec
#define CADDIE_AIM_GAVE_UP 2
s8   AICore_PhantomPuttMe(int PlayerID, f32* vec);
u8   PLR_IsAIPlayer(int PlayerID);
u8   PLR_IsAIController(int controller);
u8   PLR_IsLocalHumanPlayer(int PlayerID);
u8   PLR_IsLocalHumanController(int controller);
u8   PLR_IsOnlinePlayer(int PlayerID);
u8   PLR_OnTee(int PlayerID);
u8   PLR_HoledOut(int PlayerID);
u8   PLR_IsHumanTeam(int teamID);       // team 0 is players 0 and 1, team 1 players 2 and 3
void AICore_SetTarget(int nPlayer, f32* target);
u8   EXPERT_IsPointOnGreen(int nPlayer, f32 distance);
u8   AIBrain_Think(int nPlayer, f32* pOutDist2, u8 bHalfSpeed, f32 fToleranceSq);
void AIBrain_ScrewItUp(int nPlayer);
u8   EXPERT_IsChipShotAvailable(int nPlayer);
void EXPERT_AdjustTargetForClub(int nPlayer);
void AIBrain_InitialSetup(int nPlayer, u8 updateAnimation);
void AIBrain_SetupShot(int nPlayer, u8 updateAnimation);
void AIBrain_HandleCollision(void);
int  EXPERT_ChooseStance(int nPlayer);
void EXPERT_SetClubDirection(int nPlayer, f32* normal);
void EXPERT_SetStrokeDirection(int nPlayer, f32* normal);
f32  EXPERT_Aim(int nPlayer);
void EXPERT_ClubUp(int nPlayer, s32* club, int howMany);
void EXPERT_ClubDown(int nPlayer, s32* club, int howMany);
void AI_ChooseTarget(int nPlayer);
void AI_TargetsInit(void);
void AI_TargetsClear(void);
void AI_InitForHole(void);
f32  EXPERT_StrengthMultiplier(int nPlayer);
void EXPERT_SetAIStrokeDirection(int nPlayer, f32* vec);
void EXPERT_ResetTargetToTargetLocation(int nPlayer);
void AICore_CreatePhantom(int PlayerID);
void AICore_ReleasePhantom(void);
void AICore_PhantomThink(int PlayerID);
void AICore_PhantomImpartKnowledge(int PlayerID);
void AICore_PhantomGiveItToMeNow(int PlayerID);
s8   PLR_GetStat(Player* pPlayer, int stat, int type);
u8   PLR_IsHumanController(int controller);
f32  SW_vGetHookSlice(int PlayerID);         // Swing.c
f32  SW_vGetMishitAngle(int PlayerID);         // Swing.c
int  SW_fGetBoostMagnitude(int iPlayerID);        // Swing.c
int  SW_fGetSpinMagnitude(int iPlayerID);        // Swing.c
void SW_vInitModule(void);
void SW_vCloseModule(void);
void SW_UpdateVibration(int PlayerID);
void SW_vUIBlurReset(int PlayerID);
void SW_vUIUpdateBlurBuffer(int PlayerID);
void SW_vUIUpdateIK(int PlayerID);
void SW_vSetDisplayBoostUI(int PlayerID, int bDisplay);
void SW_vUIRender2D(int PlayerID);
void SW_vUIRender3D(int PlayerID);
void SW_vImpact(int PlayerID);
void SW_vGetCurrentSpin(int PlayerID, f32* fpSide, f32* fpForward);
void SW_vCloseSpinWindow(int PlayerID);
f32  Vec4_LengthSqClamped(f32* pV);
u8   PLR_HoledOutNotConceded(int PlayerID);
u8   PLR_IsAITeam(int teamID);
u8   PLR_IsHumanPlayer(int PlayerID);
u8   PLR_AddClub(int PlayerID, int club);
u8   PLR_RemoveClub(int PlayerID, int club);
u8   PLR_HasClub(int PlayerID, int club);
int  PLR_CountClubs(int PlayerID);
void GolferStats_RegisterStreamClients(void);
void GolferStats_UnRegisterStreamClients(void);
void PLR_OpenONCE_Empty(void);
void PLR_CloseONCE_Empty(void);
void PLR_CreateAll(void);
void PLR_CreatePlayer(int plrID, int who, int Controller, u32 clubSelection, int where);
void PLR_DeleteAll(void);

// globals.c: the session
void Session_RegisterStreamClients(void);   // the courses' records ('rcrd')
void Session_UnRegisterStreamClients(void);
void Session_SetVibration(GAME_OPTIONS_t* options, u8 val);    // set the option and every controller
void Session_SetDefaultOptions(GAME_OPTIONS_t* options);
void Session_OpenONCE(void);                // a fresh session, at the boot
void Session_SetCharacterStyle(void);       // the players' styles from their golfers
void Session_Init(void);                    // start the real-time counter
void Session_SetNumberOfPlayers(int numPlayers);
void Session_SetGolfer(int nGolfer, int nPlayer);

#endif
