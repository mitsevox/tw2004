// Swing.c: the stick swing, from the backswing to the spin put on the ball in flight: the swing's states,
// how the stick and the golfer's attributes make the shot's power, face angle, miss and spin, the power
// boost, and the trail drawn behind the club.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "dynobj.h"
#include "charstate.h"
#include "uiObject.h"
#include "unsorted/cull.h"

#define SWING_MAX_TRAIL_VERTS (SWING_MAX_TRAIL_POINTS + 1)   // the grip, then the club head at each point
#define SWING_SHOULDER_FRAMES 4    // the frames each swing update keeps the extra shoulder rotation on
#define SWING_NUM_TRAIL_STEPS 5    // the points added at once when the club head moves far
#define SWING_MAX_VIBRATE_COUNT 30  // the most a miss's rumble is counted down from
#define SWING_FIGIT_SWAY     0.0076f    // animation time: how far the fidget sways to either side, and how
                                        // far inside the backswing's ends the stick's range stays
#define SWING_BOOST_DIE_TIME (1.0f / 12.0f) // seconds from the club turning back to losing the boost
#define SWING_SHORT_PUTT     2.0f       // yards: a putt from nearer is made easier

// Where a stick's dead zone ends, for the swing.
#define SWING_STICK_DEAD_MIN  96
#define SWING_STICK_DEAD_MAX  160

// How far sideways the stick may be and still count as let go, in the fidget.
#define SWING_STICK_LET_GO_MIN  64
#define SWING_STICK_LET_GO_MAX  192

// A stick further than this from its center is all the way out.
#define SWING_STICK_ALL_THE_WAY 93.0f

// The swing module's data (gpSwing): the club trail's textures, meshes and vertex buffers, and the
// tuning values.
typedef struct SW_sSwingMgr {
    TX_STextureGroup* pBank;            // 0x000  the bank of the three textures below
    TX_STextureGroupTexture* pClubBack; // 0x004  "clubback", the backswing's trail
    TX_STextureGroupTexture* pClubDown; // 0x008  "clubdown", the downswing's
    TX_STextureGroupTexture* pUnreadBall;   // 0x00C  "tball"
    u8   unk10[0x44 - 0x10];
    ShaderObject mesh[VIEWCONTROLLER_NUM_COURSE_VIEWS];     // 0x044  the trail, per view
    f32* pTrailVertices[VIEWCONTROLLER_NUM_COURSE_VIEWS];   // 0x094  } its vertices: three floats,
    u8*  pTrailColors[VIEWCONTROLLER_NUM_COURSE_VIEWS];     // 0x09C  }   four bytes (RGBA)
    f32* pTrailTexCoords[VIEWCONTROLLER_NUM_COURSE_VIEWS];  // 0x0A4  }   and two floats each
    f32  fCurveMin;             // 0x0AC  } how far the clubface can turn: the club's place between the
    f32  fCurveMax;             // 0x0B0  }   two is in gClubCurve
    f32  fUnread1;              // 0x0B4
    f32  fKnot1Y;               // 0x0B8  } two points of the curve from the stick's angle (X, a share of a
    f32  fKnot1X;               // 0x0BC  }   quarter turn) to the clubface's (Y, a share of the most that
    f32  fKnot2Y;               // 0x0C0  }   club's can turn) (SW_fCalculateSliceAmount)
    f32  fKnot2X;               // 0x0C4  }
    f32  fTeeBonus;             // 0x0C8  the most power a draw adds to a drive (SW_fPowerAdjustForDraw)
    f32  fUnread2;              // 0x0CC
    s32  nUnread;               // 0x0D0
    f32  fUnreadPutting;        // 0x0D4  } player 0's base attributes
    f32  fUnreadBallStriking;   // 0x0D8  }
    f32  fUnreadApproach;       // 0x0DC  }
    f32  fUnreadRecovery;       // 0x0E0  }
    f32  fUnreadSpin;           // 0x0E4  }
    f32  fUnreadPower;          // 0x0E8  }
    f32  fDownSwingRed;         // 0x0EC  } the downswing trail's color
    f32  fDownSwingGreen;       // 0x0F0  }
    f32  fDownSwingBlue;        // 0x0F4  }
    f32  fDownSwingAlpha;       // 0x0F8  } the most opaque each trail gets
    f32  fBackSwingAlpha;       // 0x0FC  }
    f32  fUnread3;              // 0x100
    f32  fUnread4;              // 0x104
    f32  fUnread5;              // 0x108
    f32  fUnread6;              // 0x10C
    f32  fUnread7;              // 0x110
    f32  fMaxError;             // 0x114  the largest miss, in radians
    f32  fPuttFullPower;        // 0x118  a putt swung with more strength than this counts as a full one
    u8   unk11C[0x128 - 0x11C];
} SW_sSwingMgr;
LAYOUT_ASSERT(SW_sSwingMgr, 0x128);

// The columns of gSwingAttributeTable. A miss smaller than the window is cut down to the scale's share of
// itself; the _POWER ones are for the power a miss costs, the others for the miss itself.
typedef enum SW_eAttributeType {
    SW_ATTRIB_DRIVING_WINDOW = 0,           // the drivers and woods
    SW_ATTRIB_DRIVING_SCALE,
    SW_ATTRIB_LONG_IRON_WINDOW,             // the 1 to 4 irons
    SW_ATTRIB_LONG_IRON_SCALE,
    SW_ATTRIB_MIDDLE_IRON_WINDOW,           // the 5 to 8 irons
    SW_ATTRIB_MIDDLE_IRON_SCALE,
    SW_ATTRIB_SHORT_IRON_WINDOW,            // the 9 iron and the wedges
    SW_ATTRIB_SHORT_IRON_SCALE,
    SW_ATTRIB_DRIVING_POWER_WINDOW,         // full swings and punches, except where recovery counts
    SW_ATTRIB_DRIVING_POWER_SCALE,
    SW_ATTRIB_RECOVERY_WINDOW,              // from sand or rough (not thick rough), and a flop
    SW_ATTRIB_RECOVERY_SCALE,
    SW_ATTRIB_RECOVERY_POWER_WINDOW,
    SW_ATTRIB_RECOVERY_POWER_SCALE,
    SW_ATTRIB_PITCH_WINDOW,
    SW_ATTRIB_PITCH_SCALE,
    SW_ATTRIB_CHIP_WINDOW,
    SW_ATTRIB_CHIP_SCALE,
    SW_ATTRIB_PUTT_WINDOW = 20,
    SW_ATTRIB_PUTT_SCALE,
    SW_ATTRIB_BOOST_FACTOR = 24,            // the power a step of the power boost adds
    SW_ATTRIB_VIBRATION_FACTOR,             // the rumble's count (iVibrateCount) for a miss of a radian
    SW_ATTRIB_SPIN_FACTOR,                  // the share of full spin
    SW_NUM_ATTRIBS
} SW_eAttributeType;

// What a golfer's attribute, stat, is worth in column attrib.
#define SW_ATTRIB_VALUE(attrib, stat)                                                                      \
    ((stat) <= 100                                                                                         \
         ? gSwingAttributeTable[0][attrib] + ((f32)(stat) / 100.0f) *                                      \
               (gSwingAttributeTable[1][attrib] - gSwingAttributeTable[0][attrib])                         \
         : gSwingAttributeTable[1][attrib] + (((f32)(stat) - 100.0f) / 10.0f) *                            \
               (gSwingAttributeTable[2][attrib] - gSwingAttributeTable[1][attrib]))

// The same for a window and its scale together.
#define SW_ATTRIB_WINDOW_AND_SCALE(windowAttrib, scaleAttrib, stat, fWindow, fScale)                       \
    if ((stat) <= 100) {                                                                                   \
        f32 fShare = (f32)(stat) / 100.0f;                                                                 \
        fWindow = gSwingAttributeTable[0][windowAttrib] +                                                  \
                  fShare * (gSwingAttributeTable[1][windowAttrib] - gSwingAttributeTable[0][windowAttrib]);\
        fScale = gSwingAttributeTable[0][scaleAttrib] +                                                    \
                 fShare * (gSwingAttributeTable[1][scaleAttrib] - gSwingAttributeTable[0][scaleAttrib]);   \
    } else {                                                                                               \
        f32 fShare = ((f32)(stat) - 100.0f) / 10.0f;                                                       \
        fWindow = gSwingAttributeTable[1][windowAttrib] +                                                  \
                  fShare * (gSwingAttributeTable[2][windowAttrib] - gSwingAttributeTable[1][windowAttrib]);\
        fScale = gSwingAttributeTable[1][scaleAttrib] +                                                    \
                 fShare * (gSwingAttributeTable[2][scaleAttrib] - gSwingAttributeTable[1][scaleAttrib]);   \
    }

// The swing module's data; always reached through gpSwing.
SW_sSwingMgr gSwingMgr;

// By club, how far its clubface can turn: 0 is gpSwing->fCurveMin, and CLUB_MAX_e would be fCurveMax.
const s32 gClubCurve[CLUB_MAX_e] = {
    0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 16, 16, 16, 17
};

SW_sSwingMgr* gpSwing = &gSwingMgr;

// The steps of power each level of the power boost is worth (SW_ATTRIB_BOOST_FACTOR).
s32 gBoostSteps[SWING_MAX_POWER_BOOST] = {1, 2, 4, 6, 9, 12, 16, 20};

// What a golfer's attributes are worth in the swing, at 0, 100 and 110, by SW_eAttributeType.
// SW_ATTRIB_VALUE fills in between.
f32 gSwingAttributeTable[3][SW_NUM_ATTRIBS] = {
    {0.1f, 0.85f, 0.125f, 0.825f, 0.13f, 0.8f, 0.135f, 0.775f, 0.1f,
     0.9f, 0.1f, 0.85f, 0.1f, 0.85f, 0.1f, 0.85f, 0.1f, 0.85f,
     0.1f, 0.85f, 0.0f, 1.0f, 3.14f, 0.0f, 0.005f, 135.0f, 0.15f},
    {0.415f, 0.18f, 0.42f, 0.175f, 0.425f, 0.17f, 0.43f, 0.165f, 0.435f,
     0.125f, 0.415f, 0.2f, 0.415f, 0.125f, 0.415f, 0.18f, 0.415f, 0.18f,
     0.415f, 0.125f, 0.436f, 0.125f, 3.14f, 0.0f, 0.01f, 35.0f, 0.6f},
    {0.435f, 0.165f, 0.445f, 0.145f, 0.465f, 0.125f, 0.485f, 0.115f, 0.5235f,
     0.1f, 0.5235f, 0.15f, 0.5235f, 0.1f, 0.5235f, 0.1f, 0.5235f, 0.1f,
     0.5235f, 0.1f, 0.5235f, 0.1f, 3.14f, 0.0f, 0.011f, 30.0f, 1.0f},
};

// By shot type, how much the stick's sideways offset turns the clubface. Only the putt's is read.
f32 gPuttXScale[SHOT_TYPES_MAX_e] = {0.03f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f};

// By shot type, how much the stick's sideways travel counts in the miss.
f32 gSwingXScale[SHOT_TYPES_MAX_e] = {0.03f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f};

// By shot type, the seconds a human's backswing takes with the stick held fully back. Only a drive, a
// chip and a pitch use theirs: the rest play the animation at its own speed.
f32 gBackswingTime[SHOT_TYPES_MAX_e] = {0.0f, 0.85f, 0.5f, 0.8f, 0.0f, 0.0f, 0.0f, 0.0f};

// The boost display's color at each level of power boost: gray up to level 3, then redder up to
// level 6. The fourth value is not read.
f32 gBoostLevelColors[SWING_MAX_POWER_BOOST][4] = {
    {0.5f, 0.5f, 0.5f, 0.5f},
    {0.5f, 0.5f, 0.5f, 0.5f},
    {0.5f, 0.5f, 0.5f, 0.5f},
    {0.5f, 0.3f, 0.3f, 0.5f},
    {0.5f, 0.15f, 0.15f, 0.5f},
    {0.5f, 0.0f, 0.0f, 0.5f},
    {0.5f, 0.0f, 0.0f, 0.5f},
    {0.5f, 0.0f, 0.0f, 0.5f},
};

static void  Character_SetUnread1(TCharacter* pChar, f32 fUnread);
static f32   Character_GetBackswing(TCharacter* pChar);
static void  Character_SetUnread2(TCharacter* pChar, f32 fUnread);
static void  Character_SetUnread3(TCharacter* pChar, f32 fUnread);
static void  SW_vGetClubDirection(int PlayerID, f32* vec);
static f32   SW_vCalculateMishitAngle(int PlayerID);
static void  SW_vGetStrokeDirection(int PlayerID, f32* vec);
static f32   Math_Atan(f32 fTan);
static void  SW_vImpactForOnline_Empty(int PlayerID);
static void  LLMath_Subtract(const f32* src1, const f32* src2, f32* dest);
static void  LLMath_Add(const f32* src1, const f32* src2, f32* dest);
static void  SW_vUIInit(int PlayerID);
static Controller_StickInfo* SW_vGetStickInfo(int PlayerID, int joyPad);
static int   SW_vGetStickX(int PlayerID, Controller_StickInfo* info);
static int   SW_vGetStickY(int PlayerID, Controller_StickInfo* info);
static f32   SW_vGetControllerTopOfSwing(SW_sSwingData* pSwingInfo);
static f32   SW_vGetControllerStartOfSwing(SW_sSwingData* pSwingInfo);
static void  SW_vSetSwingStrength(int PlayerID);
static void  SW_vCheckForSwingBoost(int PlayerID);
static void  SW_vUIAdjustClub(TCharacter* pCharacter, SW_sSwingData* pSwingInfo, int offsetX);
static int   GM_GetCurrentLesson(void);
static void  SW_vStateInitBackSwingFigit(int PlayerID);
static f32   SW_vCalculateShotPower(int PlayerID);
static f32   SW_fCalculateSliceAmount(s32* pClub, f32 fAngle);
static f32   SW_fPowerAdjustForDraw(int PlayerID, f32 power);
static f32   SW_fPowerBoostAdjustment(int PlayerID, f32 power);
static void  SW_vUpdateSpinControl(int PlayerID);
static void  SW_vCalculateSpinFactor(int PlayerID);
static void  SW_vAdjustMishitFromAttribute(int PlayerID);
static void  SW_vAdjustVibrationFromAttribute(int PlayerID);
static u8    SW_vStateIdleSwing(int PlayerID);
static u8    SW_vStateBackSwing(int PlayerID);
static u8    SW_vStateBackSwingFigit(int PlayerID);
static u8    SW_vStateDownSwing(int PlayerID);
static u8    SW_vStateThroughSwing(int PlayerID);
static u8    SW_vStatePostSwing(int PlayerID);
static u8    SW_vStateCancelSwing(int PlayerID);

// The swing's states, by SW_eSwingState: each runs a frame, and answers 1 when the ball is struck.
u8 (*gSwingStateFns[SW_NUM_STATES])(int PlayerID) = {
    SW_vStateIdleSwing,    SW_vStateBackSwing, SW_vStateBackSwingFigit, SW_vStateDownSwing,
    SW_vStateThroughSwing, SW_vStatePostSwing, SW_vStateCancelSwing,
};

static f32 Swing_StrippedFn(f32 x) {   // fake match: never called, puts 1.0f first among the constants
    return x + 1.0f;
}

// Sets the swing module up as play starts: the tuning values, the two club-trail meshes with their
// textures and vertex buffers, and each player's boosts and trail color.
void SW_vInitModule(void) {
    DynRenderSize size;
    int i;

    gpSwing->fUnread2 = 40.0f;
    gpSwing->nUnread = 1;
    gpSwing->fUnreadPutting      = PLR_GetStat(&gPlayers[0], ATTR_PUTTING, ATTR_BASE);
    gpSwing->fUnreadBallStriking = PLR_GetStat(&gPlayers[0], ATTR_BALL_STRIKING, ATTR_BASE);
    gpSwing->fUnreadApproach     = PLR_GetStat(&gPlayers[0], ATTR_APPROACH, ATTR_BASE);
    gpSwing->fUnreadRecovery     = PLR_GetStat(&gPlayers[0], ATTR_RECOVERY, ATTR_BASE);
    gpSwing->fUnreadSpin         = PLR_GetStat(&gPlayers[0], ATTR_SPIN, ATTR_BASE);
    gpSwing->fUnreadPower        = PLR_GetStat(&gPlayers[0], ATTR_POWER, ATTR_BASE);
    gpSwing->fDownSwingRed = gpSwing->fDownSwingGreen = gpSwing->fDownSwingBlue = 0.5f;
    gpSwing->fDownSwingAlpha = 0.05f;
    gpSwing->fBackSwingAlpha = 0.5f;
    gpSwing->fUnread4 = 0.00161f;
    gpSwing->fUnread3 = 0.02395f;
    gpSwing->fUnread5 = 0.95f;
    gpSwing->fUnread6 = 0.95f;
    gpSwing->fUnread7 = 0.01f;
    gpSwing->fMaxError = 1.5f;
    gpSwing->fCurveMin = 0.13f;
    gpSwing->fCurveMax = 0.4f;
    gpSwing->fUnread1 = 0.143f;
    gpSwing->fKnot1Y = 0.22f;
    gpSwing->fKnot1X = 0.4f;
    gpSwing->fKnot2Y = 0.22f;
    gpSwing->fKnot2X = 0.6f;
    gpSwing->fTeeBonus = 0.1f;
    gpSwing->fPuttFullPower = 0.75f;
    size.nMaxVerts = SWING_MAX_TRAIL_VERTS;
    size.nMaxDraws = 1;
    SD_InitShaderObject(&gpSwing->mesh[0], SD_TYPE_PRELIT_TEXTURED, &size);
    SD_InitShaderObject(&gpSwing->mesh[1], SD_TYPE_PRELIT_TEXTURED, &size);
    for (i = 0; i < gSession.nNumPlayers; i++) {
        SW_vUIInit(i);
        SW_vClearBoosts(i);
        gPlayers[i].swing.fBlueColor = 0.5f;
        gPlayers[i].swing.fRedColor = 0.5f;
        gPlayers[i].swing.fGreenColor = 0.5f;
        gPlayers[i].swing.fAlpha = 0.0f;
    }
    for (i = 0; i < VIEWCONTROLLER_NUM_COURSE_VIEWS; i++) {
        gpSwing->pTrailVertices[i] = Circular_MemAllocFunc(
            SWING_MAX_TRAIL_VERTS * (3 * sizeof(f32)), MEMTYPE_LOW, 16, "Swing.c", 555);
        gpSwing->pTrailColors[i] = Circular_MemAllocFunc(
            SWING_MAX_TRAIL_VERTS * (4 * sizeof(u8)), MEMTYPE_LOW, 16, "Swing.c", 556);
        gpSwing->pTrailTexCoords[i] = Circular_MemAllocFunc(
            SWING_MAX_TRAIL_VERTS * (2 * sizeof(f32)), MEMTYPE_LOW, 16, "Swing.c", 557);
    }
}

// Frees the trail's meshes and vertex buffers as play ends.
void SW_vCloseModule(void) {
    int i;

    SD_FreeShaderObject(&gpSwing->mesh[0]);
    SD_FreeShaderObject(&gpSwing->mesh[1]);
    for (i = 0; i < VIEWCONTROLLER_NUM_COURSE_VIEWS; i++) {
        Circular_MemFreeFunc(gpSwing->pTrailVertices[i]);
        Circular_MemFreeFunc(gpSwing->pTrailColors[i]);
        Circular_MemFreeFunc(gpSwing->pTrailTexCoords[i]);
    }
}

// Hides every player's boost display as the hole is closed.
void SW_vDeInitForHole(void) {
    int i;

    for (i = 0; i < gSession.nNumPlayers; i++) {
        SW_vSetDisplayBoostUI(i, 0);
    }
}

// The animation time that the stick pulled fully back stands for: just short of the top of the
// backswing.
static f32 SW_vGetControllerTopOfSwing(SW_sSwingData* pSwingInfo) {
    return pSwingInfo->time_swingTop - SWING_FIGIT_SWAY;
}

// The animation time that the centered stick stands for: just after the start of the backswing.
static f32 SW_vGetControllerStartOfSwing(SW_sSwingData* pSwingInfo) {
    return SWING_FIGIT_SWAY + pSwingInfo->time_swingStart;
}

// Both sticks centered. Never used: SW_vGetStickInfo always has a pad's sticks to give.
Controller_StickInfo gNeutralStickInfo = {
    INPUT_STICK_CENTER, INPUT_STICK_CENTER, INPUT_STICK_CENTER, INPUT_STICK_CENTER
};

// The sticks of pad joyPad. An unplugged pad's are already centered (Input_vUpdate). gNeutralStickInfo is
// never given: a pad always has an entry, and Lessons_UseNeutralPad always answers 0.
static Controller_StickInfo* SW_vGetStickInfo(int PlayerID, int joyPad) {
    Controller_StickInfo* info = Input_sGetStickInfo(joyPad);

    if (info == NULL || Lessons_UseNeutralPad()) {
        return &gNeutralStickInfo;
    }
    return info;
}

// How far right the stick the player swings with is, 0..255.
static int SW_vGetStickX(int PlayerID, Controller_StickInfo* info) {
    if (gPlayers[PlayerID].swing.iStickUsed != SWING_STICK_C) {
        return info->nStickX;
    }
    return info->nSubStickX;
}

// How far back the stick the player swings with is pulled, 0..255.
static int SW_vGetStickY(int PlayerID, Controller_StickInfo* info) {
    if (gPlayers[PlayerID].swing.iStickUsed != SWING_STICK_C) {
        return info->nStickY;
    }
    return info->nSubStickY;
}

// Runs one frame of the player's swing. Answers 1 on the frame the ball is struck.
u8 SW_vUpdateSwing(int PlayerID) {
    return gSwingStateFns[gPlayers[PlayerID].swing.state](PlayerID);
}

// Puts the player back at address, ready to swing: no boosts, no spin, no rumble.
void SW_vInitSwing(int PlayerID) {
    gPlayers[PlayerID].swing.state = SW_IDLE_SWING;
    gPlayers[PlayerID].swing.iCalibrateLeftX = gPlayers[PlayerID].swing.iCalibrateLeftY = INPUT_STICK_CENTER;
    gPlayers[PlayerID].swing.iCalibrateRightX = gPlayers[PlayerID].swing.iCalibrateRightY =
        INPUT_STICK_CENTER;
    CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_ADDRESS);
    SW_KillVibration(PlayerID);
    SW_vClearBoosts(PlayerID);
    gPlayers[PlayerID].swing.iSpinCtrlX = INPUT_STICK_CENTER;
    gPlayers[PlayerID].swing.iSpinCtrlY = INPUT_STICK_CENTER;
    gPlayers[PlayerID].swing.fTargetTurnAngle = 0.0f;
    gPlayers[PlayerID].swing.fCurrentTurnAngle = 0.0f;
    gPlayers[PlayerID].swing.fClubOffScale = 0.0f;
    gPlayers[PlayerID].swing.fClubOffTargetScale = 0.0f;
    UI_Obj_ResetBoostRings(PlayerID);
}

// Starts the backswing: its animation, the times in it of the swing's start, top and impact, and a
// clean slate for the stick samples, the boosts and the spin.
static void SW_vStateInitBackSwing(int PlayerID) {
    Player*        pPlayer    = &gPlayers[PlayerID];
    TCharacter*     pCharacter = pPlayer->pCharacterAnim;
    SW_sSwingData* pSwingInfo = &pPlayer->swing;
    int            i;

    pSwingInfo->state = SW_BACK_SWING;
    CharacterState_SetSKAState(pCharacter, CHARANIM_BACKSWING);
    CharacterState_UpdateSKAState(pCharacter);
    pSwingInfo->fClubOffScale = 0.0f;
    pSwingInfo->fClubOffTargetScale = 0.0f;
    pSwingInfo->time_swingStart = Character_GetTagTime(pCharacter, SKATAG_SWING_START);
    pSwingInfo->time_swingTop = Character_GetTagTime(pCharacter, SKATAG_SWING_TOP);
    pSwingInfo->time_ballHit = Character_GetTagTime(pCharacter, SKATAG_BALL_HIT);
    for (i = 0; i < SWING_NUM_STICK_SAMPLES; i++) {
        pSwingInfo->xCtrlListX[i] = pSwingInfo->iCalibrateX;
        pSwingInfo->xCtrlListY[i] = pSwingInfo->iCalibrateY;
    }
    pSwingInfo->iCurrentCtrlListIndex = 0;
    pSwingInfo->fTimeSinceContact = 0.0f;
    pSwingInfo->bSpun = 0;
    pSwingInfo->bSpinning = 0;
    SW_vClearBoosts(PlayerID);
    pSwingInfo->iSpinCtrlX = INPUT_STICK_CENTER;
    pSwingInfo->iSpinCtrlY = INPUT_STICK_CENTER;
    pSwingInfo->fTargetTurnAngle = 0.0f;
    pSwingInfo->fCurrentTurnAngle = 0.0f;
}

// At address, waiting for the swing. A CPU, or the replay mode, starts its backswing at once. A human
// starts one by pulling either stick back out of the dead zone, and swings with that stick (the main
// one when both are pulled).
static u8 SW_vStateIdleSwing(int PlayerID) {
    Player*    pPlayer = &gPlayers[PlayerID];
    int        controllerNumber = pPlayer->Controller;
    TCharacter* pCharacter = pPlayer->pCharacterAnim;
    Controller_StickInfo* info;
    u8         bSubStickBack;
    u8         bStickBack;

    if (PLR_IsAIController(controllerNumber) || GM_GetModeType() == GM_Replay_mode) {
        gPlayers[PlayerID].swing.state = SW_BACK_SWING;
        SW_vStateInitBackSwing(PlayerID);
        pCharacter->anim.uFlags &= ~SKATIME_HELD;
        SW_vUIBlurReset(PlayerID);
        return 0;
    }
    info = SW_vGetStickInfo(PlayerID, controllerNumber);
    bSubStickBack = info->nSubStickY <= 255 && info->nSubStickY > SWING_STICK_DEAD_MAX;
    bStickBack    = info->nStickY <= 255 && info->nStickY > SWING_STICK_DEAD_MAX;
    if (bSubStickBack || bStickBack) {
        if (bStickBack) {
            gPlayers[PlayerID].swing.iCalibrateY = gPlayers[PlayerID].swing.iCalibrateLeftY;
            gPlayers[PlayerID].swing.iCalibrateX = gPlayers[PlayerID].swing.iCalibrateLeftX;
            gPlayers[PlayerID].swing.iStickUsed  = SWING_STICK_MAIN;
        } else {
            gPlayers[PlayerID].swing.iCalibrateY = gPlayers[PlayerID].swing.iCalibrateRightY;
            gPlayers[PlayerID].swing.iCalibrateX = gPlayers[PlayerID].swing.iCalibrateRightX;
            gPlayers[PlayerID].swing.iStickUsed  = SWING_STICK_C;
        }
        EVENT_Trigger(PlayerID, kEventID_BeganBackswing, 0, 0);
        SW_vStateInitBackSwing(PlayerID);
        SW_vUIBlurReset(PlayerID);
        REPLAY_RecordStart();
    } else {
        gPlayers[PlayerID].swing.iCalibrateLeftY  = INPUT_STICK_CENTER;
        gPlayers[PlayerID].swing.iCalibrateLeftX  = INPUT_STICK_CENTER;
        gPlayers[PlayerID].swing.iCalibrateRightY = INPUT_STICK_CENTER;
        gPlayers[PlayerID].swing.iCalibrateRightX = INPUT_STICK_CENTER;
    }
    return 0;
}

// One stick axis with its dead zone read as centered. Below the zone the value runs smoothly down from
// the center; above it, it starts at about 179.
static inline int SW_ApplyStickDeadZone(int nValue) {
    if (nValue > SWING_STICK_DEAD_MAX) {
        return 127 + (nValue - SWING_STICK_DEAD_MIN) * 128 / (255 - SWING_STICK_DEAD_MIN);
    }
    if (nValue < SWING_STICK_DEAD_MIN) {
        return INPUT_STICK_CENTER - (SWING_STICK_DEAD_MIN - nValue) * 127 / SWING_STICK_DEAD_MIN;
    }
    return INPUT_STICK_CENTER;
}

// The backswing. A CPU, or the replay mode, lets the animation run nearly to the top, or about two
// thirds of the way in the short-backswing lesson, and starts down. For a human the animation follows
// the stick, back or forward, the faster the further behind it is: how far the stick is from its center
// is how far back the club should be. Once it has caught up, the golfer fidgets there. Pushing the stick
// forward starts the downswing once the club is a little way back, and the furthest back the stick was of
// late counts as the top.
static u8 SW_vStateBackSwing(int PlayerID) {
    Player*        pPlayer;
    TCharacter*     pCharacter;
    SW_sSwingData* pSwingInfo;
    int            controllerNumber;
    int            iStickX, iStickY;
    int            nShotType;
    Controller_StickInfo* info;
    f32            fTime, fTop, fStart, fDist, fControllerTargetTime, fDiff, fSwingSpeed;
    f32            fSpeedCalibration;       // first the backswing's length, then the speed it is played at

    pPlayer          = &gPlayers[PlayerID];
    pCharacter       = pPlayer->pCharacterAnim;
    pSwingInfo       = &pPlayer->swing;
    controllerNumber = pPlayer->Controller;
    if (pCharacter->pSkeleton->pIKSkeleton != NULL) {
        pCharacter->pSkeleton->pIKSkeleton->nShoulderFrames = SWING_SHOULDER_FRAMES;
    }
    if (pCharacter->pBlend != NULL) {
        pCharacter->fBackswing = pCharacter->pBlend->fSwingArcFraction;
    } else {
        pCharacter->fBackswing = 0.0f;
    }
    fTime = pCharacter->anim.fTime;
    if (PLR_IsAIController(controllerNumber) || GM_GetModeType() == GM_Replay_mode) {
        f32 fTarget;

        EXPERT_PlrClubDistance(PlayerID, gPlayers[PlayerID].type, gPlayers[PlayerID].club);
        if (Lessons_IsShortBackswingLesson()) {
            fTarget = 0.65f;
        } else {
            fTarget = 0.98f;
        }
        if (fTime >= pSwingInfo->time_swingStart +
                         fTarget * (pSwingInfo->time_swingTop - pSwingInfo->time_swingStart)) {
            SKATime_SetTimeScale(&pCharacter->anim, 1.0f);
            CharacterState_SetSKAState(pCharacter, CHARANIM_DOWNSWING);
            if (SKA_SampleSwingProfile(pCharacter->pBlend, &pCharacter->swingTop,
                                       pCharacter->pBlend->pSwingProfile->fStartTime +
                                           (pCharacter->anim.fTime - pSwingInfo->time_swingStart))) {
                pSwingInfo->time_ballHit = pCharacter->anim.fTime +
                                           (pCharacter->pBlend->pTags[SKATAG_BALL_HIT].fTime -
                                            pCharacter->swingTop.fDownswingTime) +
                                           pCharacter->swingTop.fDownswingLag;
            }
            CharacterState_UpdateSKAState(pCharacter);
            pCharacter->nClampTag = SKATAG_BALL_HIT;
            pSwingInfo->time_swingTop = pCharacter->anim.fTime;
            Character_SetUnread3(pCharacter, 0.0f);
            Character_SetUnread2(pCharacter, 0.0f);
            Character_SetUnread1(pCharacter, 1.4f * Character_GetBackswing(pCharacter));
            pSwingInfo->state = SW_DOWN_SWING;
        }
        return 0;
    }
    info    = SW_vGetStickInfo(PlayerID, controllerNumber);
    iStickX = SW_vGetStickX(PlayerID, info);
    iStickY = SW_vGetStickY(PlayerID, info);
    fTop    = SW_vGetControllerTopOfSwing(pSwingInfo);
    fStart  = SW_vGetControllerStartOfSwing(pSwingInfo);
    if ((iStickY <= 255 && iStickY > SWING_STICK_DEAD_MIN) ||
        (Character_GetBackswing(pCharacter) < 0.1f && iStickY < SWING_STICK_DEAD_MIN)) {
        if (iStickY < SWING_STICK_DEAD_MIN) {
            fDist = 0.0f;
        } else {
            int tmpX = SW_ApplyStickDeadZone(iStickX);
            int tmpY = SW_ApplyStickDeadZone(iStickY);

            fDist = (f32)Math_Sqrt((tmpX - INPUT_STICK_CENTER) * (tmpX - INPUT_STICK_CENTER) +
                                   (tmpY - INPUT_STICK_CENTER) * (tmpY - INPUT_STICK_CENTER));
        }
        if (fDist > 100.0f) {
            fDist = 100.0f;
        }
        fSpeedCalibration     = fTop - fStart;
        fControllerTargetTime = fStart + (fDist / 100.0f) * fSpeedCalibration;
        fDiff       = fControllerTargetTime - fTime;
        fSwingSpeed = 1.0f + (f32)fabs(fDiff) / fSpeedCalibration;
        fSwingSpeed = fSwingSpeed * fSwingSpeed - 1.0f;
        fSwingSpeed = (fSwingSpeed < 1.0f) ? fSwingSpeed : 1.0f;
        nShotType = gPlayers[PlayerID].type;
        if (gPlayers[PlayerID].type == SHOT_TYPE_DRIVE_e || gPlayers[PlayerID].type == SHOT_TYPE_CHIP_e ||
            gPlayers[PlayerID].type == SHOT_TYPE_PITCH_e) {
            fSpeedCalibration = fSpeedCalibration / gBackswingTime[nShotType];
        } else {
            fSpeedCalibration = 1.0f;
        }
        SKATime_SetTimeScale(&pCharacter->anim, fSwingSpeed * fSpeedCalibration);
        if (fDist > SWING_STICK_ALL_THE_WAY) {
            SKATime_SetTimeScale(&pCharacter->anim, fSpeedCalibration);
        }
        if (fDiff > -0.05f && fDiff < 0.05f) {
            pSwingInfo->fFigitPauseTime = pCharacter->anim.fTime;
            pSwingInfo->iFigitControllerPauseVal = iStickY;
            SW_vStateInitBackSwingFigit(PlayerID);
            pSwingInfo->state = SW_BACK_FIGIT_SWING;
        } else if ((pCharacter->anim.uFlags & SKATIME_BACKWARD) && fDiff > 0.0f) {
            pCharacter->anim.uFlags &= ~SKATIME_BACKWARD;
        } else if (!(pCharacter->anim.uFlags & SKATIME_BACKWARD) && fDiff < 0.0f) {
            pCharacter->anim.uFlags |= SKATIME_BACKWARD;
            pSwingInfo->fPowerBoostDieTime = SWING_BOOST_DIE_TIME;
        }
        pSwingInfo->xCtrlListX[pSwingInfo->iCurrentCtrlListIndex] = iStickX;
        pSwingInfo->xCtrlListY[pSwingInfo->iCurrentCtrlListIndex] = iStickY;
        pSwingInfo->iCurrentCtrlListIndex++;
        pSwingInfo->iCurrentCtrlListIndex %= SWING_NUM_STICK_SAMPLES;
        SW_vSetSwingStrength(PlayerID);
        pSwingInfo->backSwingX = iStickX;
        pSwingInfo->backSwingY = iStickY;
        SW_vCheckForSwingBoost(PlayerID);
    } else if (iStickY <= SWING_STICK_DEAD_MIN) {
        int i;

        pSwingInfo->backSwingY = pSwingInfo->iCalibrateY;
        for (i = 0; i < SWING_NUM_STICK_SAMPLES; i++) {
            if (pSwingInfo->xCtrlListY[i] > pSwingInfo->backSwingY) {
                pSwingInfo->backSwingX = pSwingInfo->xCtrlListX[i];
                pSwingInfo->backSwingY = pSwingInfo->xCtrlListY[i];
            }
        }
        SW_vSetSwingStrength(PlayerID);
        SKATime_SetTimeScale(&pCharacter->anim, 1.0f);
        CharacterState_SetSKAState(pCharacter, CHARANIM_DOWNSWING);
        if (SKA_SampleSwingProfile(pCharacter->pBlend, &pCharacter->swingTop,
                                   pCharacter->pBlend->pSwingProfile->fStartTime +
                                       (pCharacter->anim.fTime - pSwingInfo->time_swingStart))) {
            pSwingInfo->time_ballHit = pCharacter->anim.fTime +
                                       (pCharacter->pBlend->pTags[SKATAG_BALL_HIT].fTime -
                                        pCharacter->swingTop.fDownswingTime) +
                                       pCharacter->swingTop.fDownswingLag;
        }
        CharacterState_UpdateSKAState(pCharacter);
        pCharacter->nClampTag = SKATAG_BALL_HIT;
        pSwingInfo->time_swingTop = pCharacter->anim.fTime;
        Character_SetUnread3(pCharacter, 0.0f);
        Character_SetUnread2(pCharacter, 0.0f);
        Character_SetUnread1(pCharacter, 1.4f * Character_GetBackswing(pCharacter));
        pSwingInfo->state = SW_DOWN_SWING;
        EVENT_Trigger(PlayerID, kEventID_BeganDownSwing, 0, 0);
        pSwingInfo->followThroughX = iStickX;
        pSwingInfo->followThroughY = iStickY;
        pSwingInfo->mishitX = iStickX;
        pSwingInfo->mishitY = iStickY;
        SW_vUIBlurReset(PlayerID);
    }
    return 0;
}

// Starts the fidget where the backswing has caught up with the stick: the animation creeps backward
// from there.
static void SW_vStateInitBackSwingFigit(int PlayerID) {
    Player*        pPlayer    = &gPlayers[PlayerID];
    TCharacter*     pCharacter = pPlayer->pCharacterAnim;
    SW_sSwingData* pSwingInfo = &pPlayer->swing;

    pSwingInfo->fFigitTargetTime = pSwingInfo->fFigitPauseTime;
    SKATime_SetTime(&pCharacter->anim, pSwingInfo->fFigitTargetTime);
    Character_UpdateAnimation(pCharacter, 0, 0.0f);
    SKATime_SetTimeScale(&pCharacter->anim, 0.008f);
    pCharacter->anim.uFlags |= SKATIME_BACKWARD;
    pSwingInfo->fFigitTimeElapsed = 0.0f;
    pSwingInfo->fFigitWaitToIdleReturn = 0.0f;
}

// The fidget: while the stick is held still, the club sways a little to and fro where the backswing
// stopped. Any move of the stick back or forward goes back to the backswing. With the stick let go for
// a tenth of a second the swing is called off, and the golfer is back at address. Holding a full
// backswing costs power (SW_vSetSwingStrength).
static u8 SW_vStateBackSwingFigit(int PlayerID) {
    Player*        pPlayer;
    TCharacter*     pCharacter;
    SW_sSwingData* pSwingInfo;
    int            controllerNumber;
    int            iStickX, iStickY;
    Controller_StickInfo* info;
    f32            fTop, fStart, fTime;

    pPlayer          = &gPlayers[PlayerID];
    pCharacter       = pPlayer->pCharacterAnim;
    pSwingInfo       = &pPlayer->swing;
    controllerNumber = pPlayer->Controller;
    if (pCharacter->pSkeleton->pIKSkeleton != NULL) {
        pCharacter->pSkeleton->pIKSkeleton->nShoulderFrames = SWING_SHOULDER_FRAMES;
    }
    info    = SW_vGetStickInfo(PlayerID, controllerNumber);
    iStickX = SW_vGetStickX(PlayerID, info);
    iStickY = SW_vGetStickY(PlayerID, info);
    fTop    = SW_vGetControllerTopOfSwing(pSwingInfo);
    fStart  = SW_vGetControllerStartOfSwing(pSwingInfo);
    fTime   = pCharacter->anim.fTime;
    pSwingInfo->fFigitTimeElapsed += gSession.fFrameTime;
    if (pSwingInfo->iFigitControllerPauseVal != iStickY) {
        if (iStickY < gPlayers[PlayerID].swing.iFigitControllerPauseVal) {
            pCharacter->anim.uFlags |= SKATIME_BACKWARD;
        } else {
            pCharacter->anim.uFlags &= ~SKATIME_BACKWARD;
        }
        pSwingInfo->fPowerBoostDieTime = SWING_BOOST_DIE_TIME;
        pSwingInfo->state = SW_BACK_SWING;
    } else if (((pCharacter->anim.uFlags & SKATIME_BACKWARD) && fTime < pSwingInfo->fFigitTargetTime)
               || fTime < fStart) {
        pSwingInfo->fFigitTargetTime = SWING_FIGIT_SWAY + pSwingInfo->fFigitPauseTime;
        pCharacter->anim.uFlags &= ~SKATIME_BACKWARD;
    } else if ((!(pCharacter->anim.uFlags & SKATIME_BACKWARD) && fTime > pSwingInfo->fFigitTargetTime)
               || fTime > fTop) {
        pSwingInfo->fFigitTargetTime = pSwingInfo->fFigitPauseTime - SWING_FIGIT_SWAY;
        pCharacter->anim.uFlags |= SKATIME_BACKWARD;
    } else if (pSwingInfo->iFigitControllerPauseVal <= SWING_STICK_DEAD_MAX
               && iStickX <= SWING_STICK_LET_GO_MAX && iStickX >= SWING_STICK_LET_GO_MIN) {
        pSwingInfo->fFigitWaitToIdleReturn += gSession.fFrameTime;
        if (pSwingInfo->fFigitWaitToIdleReturn > 0.1f) {
            pSwingInfo->state = SW_IDLE_SWING;
            CharacterState_SetSKAState(pCharacter, CHARANIM_ADDRESS);
            SKATime_SetTimeScale(&pCharacter->anim, 1.0f);
            EVENT_Trigger(PlayerID, kEventID_PracticeSwing, 0, 0);
        }
    }
    SW_vSetSwingStrength(PlayerID);
    return 0;
}

// The downswing, until the club meets the ball. A human's last stick reading forward of the dead zone
// and clear of the center is where the stroke went, which makes the miss. At impact the ball is launched;
// a human may then put spin on it, and a miss rumbles the pad.
static u8 SW_vStateDownSwing(int PlayerID) {
    Player*        pPlayer;
    int            controllerNumber;
    TCharacter*     pCharacter;
    SW_sSwingData* pSwingInfo;
    s32            iStickX, iStickY;
    Controller_StickInfo* info;

    pPlayer          = &gPlayers[PlayerID];
    pSwingInfo       = &pPlayer->swing;
    pCharacter       = pPlayer->pCharacterAnim;
    controllerNumber = pPlayer->Controller;
    if (pCharacter->pSkeleton->pIKSkeleton != NULL) {
        pCharacter->pSkeleton->pIKSkeleton->nShoulderFrames = SWING_SHOULDER_FRAMES;
    }
    if (!PLR_IsAIController(controllerNumber) && GM_GetModeType() != GM_Replay_mode) {
        int nOffsetX, nOffsetY;
        f32 fMagnitude;         // squared

        info     = SW_vGetStickInfo(PlayerID, controllerNumber);
        iStickX  = SW_vGetStickX(PlayerID, info);
        iStickY  = SW_vGetStickY(PlayerID, info);
        nOffsetX = iStickX - pSwingInfo->iCalibrateX;
        nOffsetY = iStickY - pSwingInfo->iCalibrateY;
        fMagnitude = nOffsetX * nOffsetX + nOffsetY * nOffsetY;
        if (iStickY <= SWING_STICK_DEAD_MIN && fMagnitude > 300.0f) {
            pSwingInfo->followThroughX = iStickX;
            pSwingInfo->followThroughY = iStickY;
            pSwingInfo->mishitX = iStickX;
            pSwingInfo->mishitY = iStickY;
        }
    }
    if (pCharacter->nClampTag < 0) {        // the animation has reached the ball
        SKEL_RelaxIK(pCharacter->pSkeleton->pIKSkeleton);
        gPlayers[PlayerID].swing.state = SW_POST_SWING;
        SW_vImpact(PlayerID);
        if (!PLR_IsAIController(controllerNumber) && gSession.bReplay == 0) {
            gPlayers[PlayerID].swing.bCanSpin = 1;
        }
        if (PLR_IsLocalHumanController(controllerNumber) && gSession.bReplay == 0) {
            SW_vAdjustVibrationFromAttribute(PlayerID);
        }
        if (gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e) {
            EVENT_Trigger(PlayerID, kEventID_SpinWindowFinished, 0, 0);
        }
        return 1;
    }
    return 0;
}

// Stops the rumble of a human at this console.
void SW_KillVibration(int PlayerID) {
    int temp;

    if (PLR_IsLocalHumanPlayer(PlayerID)) {
        // fake match: a dead store, only changes the registers and the stack frame
        temp = gPlayers[PlayerID].swing.iVibrateCount > 0 ? 1 : 0;
        Input_vVibrateBuzz(gPlayers[PlayerID].Controller, 0);
        Input_vVibrateWave(gPlayers[PlayerID].Controller, 0);
        gPlayers[PlayerID].swing.bVibrating = 0;
        gPlayers[PlayerID].swing.iVibrateCount = 0;
    }
}

// Counts the rumble down by one, and stops it when it has run out.
void SW_UpdateVibration(int PlayerID) {
    if (PLR_IsLocalHumanPlayer(PlayerID)) {
        if (gPlayers[PlayerID].swing.bVibrating) {
            if (gPlayers[PlayerID].swing.iVibrateCount <= 0) {
                SW_KillVibration(PlayerID);
            } else {
                gPlayers[PlayerID].swing.iVibrateCount--;
            }
        }
    }
}

static u8 SW_vStateThroughSwing(int PlayerID) {
    return 0;
}

// After impact: the rumble of a miss runs out, and the player can put spin on the ball.
static u8 SW_vStatePostSwing(int PlayerID) {
    int controllerNumber = gPlayers[PlayerID].Controller;
    Controller_StickInfo* stickInfo;
    int iStickX, iStickY;

    if (PLR_IsAIPlayer(PlayerID) || gSession.bReplay != 0) {
        return 0;
    }
    stickInfo = SW_vGetStickInfo(PlayerID, controllerNumber);
    iStickX   = SW_vGetStickX(PlayerID, stickInfo);
    iStickY   = SW_vGetStickY(PlayerID, stickInfo);
    SW_UpdateVibration(PlayerID);
    SW_vUpdateSpinControl(PlayerID);
    SW_vCalculateSpinFactor(PlayerID);
    return 0;
}

static u8 SW_vStateCancelSwing(int PlayerID) {
    return 0;
}

// Finds the club trail's textures. One set serves every player.
static void SW_vUIInit(int PlayerID) {
    u64 iTextureID;

    iTextureID = FEtm_PackName("clubback");
    TG_iFindTextureGroupAndTexture(iTextureID, &gpSwing->pBank, &gpSwing->pClubBack);
    iTextureID = FEtm_PackName("clubdown");
    TG_iFindTextureGroupAndTexture(iTextureID, &gpSwing->pBank, &gpSwing->pClubDown);
    iTextureID = FEtm_PackName("tball");
    TG_iFindTextureGroupAndTexture(iTextureID, &gpSwing->pBank, &gpSwing->pUnreadBall);
}

// Empties the club's trail.
void SW_vUIBlurReset(int PlayerID) {
    gPlayers[PlayerID].swing.iNumInBlurQueue = 0;
}

// Adds where the club is now to its trail, each time a view is drawn. When the club head has moved far
// since the last point, five points are added and not one, with the club at its full length at each, so
// that the trail of a fast swing is still an arc.
void SW_vUIUpdateBlurBuffer(int PlayerID) {
    f32            vMoved[4];
    f32            vNewClub[4];
    f32            vCurClub[4];
    f32            club1[4];            // the club head and the grip now
    f32            club0[4];            // and at the last point
    f32            hand1[4];
    f32            hand0[4];
    f32            vHandMove[4];
    f32            vClubMove[4];
    f32            handStep[4];
    f32            clubStep[4];
    f32            club[4];             // from the grip to the club head, then the club head
    TCharacter*     pCharacter = gPlayers[PlayerID].pCharacterAnim;
    SW_sSwingData* pSwingInfo = &gPlayers[PlayerID].swing;
    int            clubI = SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_CLUBHEAD);
    int            handI = SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_IGDRIVER);
    f32            curveStepFraction;
    f32            dist0;
    f32            fClubLength;
    int            j;
    int            i;

    LLMath_CopyVec(pCharacter->pSkeleton->pMatrices[clubI][3], vCurClub);
    LLMath_Subtract(vCurClub, pSwingInfo->xPrevClubInfo[0].xClubPos, vMoved);
    dist0 = Math_Sqrt(Vec4_LengthSqClamped(vMoved));
    LLMath_CopyVec(vCurClub, vNewClub);
    if (dist0 > 0.3f && pSwingInfo->iNumInBlurQueue != 0) {
        clubStep[3] = 0.0f;
        handStep[3] = 0.0f;
        LLMath_CopyVec(pCharacter->pSkeleton->pMatrices[clubI][3], club1);
        LLMath_CopyVec(pCharacter->pSkeleton->pMatrices[handI][3], hand1);
        LLMath_CopyVec(pSwingInfo->xPrevClubInfo[0].xClubPos, club0);
        LLMath_CopyVec(pSwingInfo->xPrevClubInfo[0].xHandPos, hand0);
        LLMath_Subtract(hand1, hand0, vHandMove);
        LLMath_Subtract(club1, club0, vClubMove);
        LLMath_Subtract(club1, hand1, club);
        fClubLength = Math_Sqrt(Vec4_LengthSqClamped(club));
        for (i = 1; i <= SWING_NUM_TRAIL_STEPS; i++) {
            curveStepFraction = (f32)i / (f32)SWING_NUM_TRAIL_STEPS;
            LLMath_Scale3(curveStepFraction, vClubMove, clubStep);
            LLMath_Scale3(curveStepFraction, vHandMove, handStep);
            LLMath_Add(clubStep, club0, clubStep);
            LLMath_Add(handStep, hand0, handStep);
            LLMath_Subtract(clubStep, handStep, club);
            if (club[0] != 0.0f || club[1] != 0.0f || club[2] != 0.0f || club[3] != 0.0f) {
                club[3] = 0.0f;
                LLMath_Normalize(club, club);
            }
            LLMath_Scale3(fClubLength, club, club);
            LLMath_Add(club, handStep, club);
            for (j = SWING_MAX_TRAIL_POINTS - 1; j > 0; j--) {
                Mem_cpy(&pSwingInfo->xPrevClubInfo[j], &pSwingInfo->xPrevClubInfo[j - 1],
                        sizeof(pSwingInfo->xPrevClubInfo[j]));
            }
            LLMath_CopyVec(club, pSwingInfo->xPrevClubInfo[0].xClubPos);
            pSwingInfo->xPrevClubInfo[0].xClubPos[3] = 1.0f;
            LLMath_CopyVec(hand1, pSwingInfo->xPrevClubInfo[0].xHandPos);
            if (pSwingInfo->iNumInBlurQueue < SWING_MAX_TRAIL_POINTS) {
                pSwingInfo->iNumInBlurQueue++;
            }
        }
    } else {
        for (j = SWING_MAX_TRAIL_POINTS - 1; j > 0; j--) {
            Mem_cpy(&pSwingInfo->xPrevClubInfo[j], &pSwingInfo->xPrevClubInfo[j - 1],
                    sizeof(pSwingInfo->xPrevClubInfo[j]));
        }
        LLMath_CopyVec(vNewClub, pSwingInfo->xPrevClubInfo[0].xClubPos);
        pSwingInfo->xPrevClubInfo[0].xClubPos[3] = 1.0f;
        LLMath_CopyVec(pCharacter->pSkeleton->pMatrices[handI][3], pSwingInfo->xPrevClubInfo[0].xHandPos);
        if (pSwingInfo->iNumInBlurQueue < SWING_MAX_TRAIL_POINTS) {
            pSwingInfo->iNumInBlurQueue++;
        }
    }
}

// Shows the player what the stick is doing to the shot, in the swing and not for a putt: the club twists
// with the stick, and the backswing's trail is blue with the stick left of center and yellow right of it,
// more opaque the further out. The downswing's trail has one color and fades away after the ball is hit.
// Of the CPU's swings only the demonstrations of a hook and a slice have this, with the stick hard over.
void SW_vUIUpdateIK(int PlayerID) {
    TCharacter*     pCharacter = gPlayers[PlayerID].pCharacterAnim;
    int            aSW_SKEL_CLUBHEAD_INDEX = SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_CLUBHEAD);
    SW_sSwingData* pSwingInfo;
    int            iStickX, iStickY;
    Controller_StickInfo* info;
    f32            xHeadPosOld[4];
    f32            fTimeSinceHit;

    if (PLR_IsAIPlayer(PlayerID)) {
        if (GM_GetModeType() != GM_Lessons_mode) return;
        if (GM_GetCurrentLesson() != LESSON_HOOK) {
            switch (GM_GetCurrentLesson()) {
            case LESSON_SLICE:
                break;
            default:
                return;
            }
        }
    }
    if ((pCharacter->nTargetState != CHARANIM_BACKSWING && pCharacter->nTargetState != CHARANIM_DOWNSWING) ||
        gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e || pCharacter->bPosed != 0 ||
        Character_GetClipResult(pCharacter) == CLIP_OUT_OF_VIEW) {
        return;
    }
    if (pCharacter->nTargetState == CHARANIM_BACKSWING || pCharacter->nTargetState == CHARANIM_DOWNSWING) {
        pSwingInfo = &gPlayers[PlayerID].swing;
        if (GM_GetModeType() == GM_Lessons_mode && PLR_IsAIPlayer(PlayerID)) {
            if (GM_GetCurrentLesson() == LESSON_HOOK) {
                iStickX = 0;
            } else {
                iStickX = 255;
            }
        } else {
            info    = SW_vGetStickInfo(PlayerID, gPlayers[PlayerID].Controller);
            iStickX = SW_vGetStickX(PlayerID, info);
            iStickY = SW_vGetStickY(PlayerID, info);
        }
        LLMath_CopyVec(pCharacter->pSkeleton->pMatrices[aSW_SKEL_CLUBHEAD_INDEX][3], xHeadPosOld);
        if (pCharacter->nTargetState == CHARANIM_BACKSWING) {
            if (iStickX < pSwingInfo->iCalibrateX) {
                pSwingInfo->fRedColor = 0.0f;
                pSwingInfo->fGreenColor = 0.0f;
                pSwingInfo->fBlueColor = 0.5f;
                pSwingInfo->fAlpha = gpSwing->fBackSwingAlpha * (f32)(pSwingInfo->iCalibrateX - iStickX) /
                                     (f32)pSwingInfo->iCalibrateX;
            } else {
                pSwingInfo->fRedColor = 0.5f;
                pSwingInfo->fGreenColor = 0.5f;
                pSwingInfo->fBlueColor = 0.0f;
                pSwingInfo->fAlpha = gpSwing->fBackSwingAlpha * (f32)(iStickX - pSwingInfo->iCalibrateX) /
                                     (f32)(255 - pSwingInfo->iCalibrateX);
            }
            SW_vUIAdjustClub(pCharacter, pSwingInfo, iStickX);
        } else if (pCharacter->nTargetState == CHARANIM_DOWNSWING) {
            pSwingInfo->fBlueColor = gpSwing->fDownSwingBlue;
            pSwingInfo->fGreenColor = gpSwing->fDownSwingGreen;
            pSwingInfo->fRedColor = gpSwing->fDownSwingRed;
            fTimeSinceHit = pCharacter->anim.fTime - pSwingInfo->time_ballHit;
            if (fTimeSinceHit >= 0.0f && fTimeSinceHit <= 1.0f) {
                pSwingInfo->fAlpha = gpSwing->fDownSwingAlpha * (1.0f - fTimeSinceHit);
            } else if (fTimeSinceHit < 0.0f) {
                pSwingInfo->fAlpha = gpSwing->fDownSwingAlpha;
            } else {
                pSwingInfo->fAlpha = 0.0f;
            }
            SW_vUIAdjustClub(pCharacter, pSwingInfo, pSwingInfo->backSwingX);
        }
    }
}

// Allows or hides the player's boost display.
void SW_vSetDisplayBoostUI(int PlayerID, int bDisplay) {
    gPlayers[PlayerID].swing.bDrawBoostUI = bDisplay;
}

// Draws the player's boost display once the shot has a power or spin boost. Never for a putt, in a
// replay, while paused or over the comic camera's panels.
void SW_vUIRender2D(int PlayerID) {
    if ((gPlayers[PlayerID].swing.iPowerBoost > 0 || gPlayers[PlayerID].swing.iSpinBoost > 0) &&
        gPlayers[PlayerID].type != SHOT_TYPE_PUTT_e && gPlayers[PlayerID].swing.bDrawBoostUI != 0 &&
        gSession.bReplay == 0 &&
        gSession.nPaused == 0 && !(u8)GolfCamera_bIs3ScreenCamOn()) {
        UI_Obj_RenderBoostUI(gPlayers[PlayerID].viewControllerID[0]);
    }
}

// Draws the club's trail, when the option is on: a fan from the grip through the points the club head has
// passed, fading toward the oldest. Of the CPU's swings only the demonstrations of a hook and a slice
// have one.
void SW_vUIRender3D(int PlayerID) {
    u16             uiIndices[SWING_MAX_TRAIL_VERTS];
    DynRenderFill   mesh;
    f32             hand[4];
    DynRenderDrawIn draw;
    TCharacter*      pCharacter;
    u8              clubB;
    s8              clubR;
    u8              clubG;
    SW_sSwingData*  pSwingInfo;
    int             nView;
    int             handI;
    int             i;

    pSwingInfo = &gPlayers[PlayerID].swing;
    pCharacter = gPlayers[PlayerID].pCharacterAnim;
    nView      = gPlayers[PlayerID].viewControllerID[0];
    handI      = SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_IGDRIVER);
    if (PLR_IsAIPlayer(PlayerID)) {
        if (GM_GetModeType() != GM_Lessons_mode) return;
        if (GM_GetCurrentLesson() != LESSON_HOOK) {
            switch (GM_GetCurrentLesson()) {
            case LESSON_SLICE:
                break;
            default:
                return;
            }
        }
    }
    if ((pCharacter->nTargetState == CHARANIM_BACKSWING || pCharacter->nTargetState == CHARANIM_DOWNSWING) &&
        Character_GetClipResult(pCharacter) != CLIP_OUT_OF_VIEW &&
        pSwingInfo->iNumInBlurQueue >= 2 && gSession.options.aOptionFlags[OPTION_SWING_TRAIL] != 0) {
        LLMath_CopyVec(pCharacter->pSkeleton->pMatrices[handI][3], hand);
        clubB = 255.0f * pSwingInfo->fBlueColor;
        clubR = 255.0f * pSwingInfo->fRedColor;
        clubG = 255.0f * pSwingInfo->fGreenColor;
        vec4flt_Copy3(hand, gpSwing->pTrailVertices[nView]);
        gpSwing->pTrailVertices[nView][0] = hand[0];
        gpSwing->pTrailVertices[nView][1] = hand[1];
        gpSwing->pTrailVertices[nView][2] = hand[2];
        gpSwing->pTrailTexCoords[nView][0] = 1.0f;
        gpSwing->pTrailTexCoords[nView][1] = 1.0f;
        gpSwing->pTrailColors[nView][0] = 128;
        gpSwing->pTrailColors[nView][1] = 128;
        gpSwing->pTrailColors[nView][2] = 128;
        gpSwing->pTrailColors[nView][3] =
            128.0f * pSwingInfo->fAlpha * (1.0f / pSwingInfo->iNumInBlurQueue);
        uiIndices[0] = 0;
        for (i = 0; i < pSwingInfo->iNumInBlurQueue; i++) {
            gpSwing->pTrailVertices[nView][i * 3 + 3] = pSwingInfo->xPrevClubInfo[i].xClubPos[0];
            gpSwing->pTrailVertices[nView][i * 3 + 4] = pSwingInfo->xPrevClubInfo[i].xClubPos[1];
            gpSwing->pTrailVertices[nView][i * 3 + 5] = pSwingInfo->xPrevClubInfo[i].xClubPos[2];
            gpSwing->pTrailTexCoords[nView][i * 2 + 2] = 0.0f;
            gpSwing->pTrailTexCoords[nView][i * 2 + 3] = 1.0f - 0.2f * i / pSwingInfo->iNumInBlurQueue;
            gpSwing->pTrailColors[nView][i * 4 + 4] = clubR;
            gpSwing->pTrailColors[nView][i * 4 + 5] = clubG;
            gpSwing->pTrailColors[nView][i * 4 + 6] = clubB;
            gpSwing->pTrailColors[nView][i * 4 + 7] =
                128.0f * pSwingInfo->fAlpha * (1.0f - (f32)i / pSwingInfo->iNumInBlurQueue);
            uiIndices[i + 1] = i + 1;
        }
        RenderState_SetClipMode(GX_CLIP_ENABLE);
        RenderState_SetCameraMatrices();
        RenderState_SetViewport(RC_spGetCurrentRenderCtx());
        RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        DS_vEnableZBufferUpdate(0);
        if (pCharacter->nTargetState == CHARANIM_BACKSWING) {
            RenderState_SetBankTexture(gpSwing->pBank, gpSwing->pClubBack);
        } else if (pCharacter->nTargetState == CHARANIM_DOWNSWING) {
            RenderState_SetBankTexture(gpSwing->pBank, gpSwing->pClubDown);
        }
        RenderState_Flush();
        draw.nPrim     = DYNRENDER_PRIM_TRIANGLE_FAN;
        draw.nStart    = 0;
        draw.nCount    = pSwingInfo->iNumInBlurQueue + 1;
        mesh.nCount    = 1;
        mesh.nVerts    = pSwingInfo->iNumInBlurQueue + 1;
        mesh.pDraws    = &draw;
        mesh.pIndices  = uiIndices;
        mesh.pPos      = gpSwing->pTrailVertices[nView];
        mesh.pColor    = gpSwing->pTrailColors[nView];
        mesh.pTexCoord = gpSwing->pTrailTexCoords[nView];
        SD_FillShaderObject(&gpSwing->mesh[nView], &mesh, 1);
        SD_DrawShaderObject(&gpSwing->mesh[nView]);
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
        DS_vEnableZBufferUpdate(1);
        RenderState_Flush();
    }
}

static f32 Swing_StrippedFn2(f32 x) {   // fake match: never called, puts 2.0f among the constants here
    return x + 2.0f;
}

// Twists the club by the stick's sideways position, offsetX, through the right shoulder's extra rotation.
// The twist comes in over the backswing and goes out again over the downswing, and it follows the stick
// with a lag.
static void SW_vUIAdjustClub(TCharacter* pCharacter, SW_sSwingData* pSwingInfo, int offsetX) {
    f32  fScale = 0.0f;
    f32  ds;
    f32  abs_ds;
    Quat qOff;

    SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_LSHLD);
    SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RSHLD);
    SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_IGDRIVER);
    if (pCharacter->nTargetState == CHARANIM_BACKSWING) {
        fScale = (pCharacter->anim.fTime - pSwingInfo->time_swingStart) /
                 (pSwingInfo->time_swingTop - pSwingInfo->time_swingStart);
        fScale *= fScale;
    } else if (pCharacter->nTargetState == CHARANIM_DOWNSWING) {
        fScale = (pCharacter->anim.fTime - pSwingInfo->time_swingTop) /
                 (pSwingInfo->time_ballHit - pSwingInfo->time_swingTop);
        fScale *= fScale;
        fScale = 1.0f - fScale;
        if (fScale < 0.0f) {
            fScale = 0.0f;
        }
        if (fScale > 1.0f) {
            fScale = 1.0f;
        }
    }
    pSwingInfo->fClubOffTargetScale = (f32)offsetX / 255.0f - 0.5f;
    ds     = pSwingInfo->fClubOffTargetScale - pSwingInfo->fClubOffScale;
    abs_ds = fabsf(ds);
    abs_ds = (abs_ds < 0.5f) ? 0.5f : ((abs_ds > 1.0f) ? 1.0f : abs_ds);
    pSwingInfo->fClubOffScale = 0.33333334f * (ds * abs_ds) + pSwingInfo->fClubOffScale;
    fScale = 0.75f * fScale * pSwingInfo->fClubOffScale;
    if (Character_IsLeftHanded(pCharacter)) {
        fScale = -fScale;
    }
    Quat_EulerAngles(0.0f, 0.0f, fScale, qOff);
    SKEL_SetExtraRightShoulderRotation(pCharacter->pSkeleton, qOff);
}

// The club meets the ball: the stick's path becomes the clubface's turn and the miss, the miss costs power,
// the golfer's attributes forgive part of it, and the ball is launched. A CPU's shot and a lucky one never
// miss. A putt from under two yards misses less, or not at all. The replay mode first puts back the recorded
// swing and random seed, and a human's live shot is saved for its replay unless it is a tap-in.
void SW_vImpact(int PlayerID) {
    Player* pPlayer;
    Ball*   theBall;
    int     clubID, stanceID, shotTypeID;
    f32     shotAngle;

    pPlayer = &gPlayers[PlayerID];
    if (GM_GetModeType() == GM_Replay_mode) {
        Misc_SetSeedFunc(RANDOM_GAME, gReplayData.nSeed);
        Mem_cpy(&gPlayers[0].swing, &gReplayData.player.swing, sizeof(gPlayers[0].swing));
    } else if (gSession.bReplay == 0) {
        AICore_PhantomImpartKnowledge(PlayerID);
        REPLAY_Save(PlayerID);
    } else {
        REPLAY_Play(PlayerID);
    }
    clubID     = pPlayer->club;
    stanceID   = pPlayer->stance;
    shotTypeID = pPlayer->type;
    theBall    = &pPlayer->ball;
    SW_vGetClubDirection(PlayerID, gPlayers[PlayerID].clubDirection);
    if (PLR_IsAIPlayer(PlayerID) || gPlayers[PlayerID].perfect) {
        gPlayers[PlayerID].swing.fMishitAngle = 0.0f;
    } else {
        gPlayers[PlayerID].swing.fMishitAngle = SW_vCalculateMishitAngle(PlayerID);
    }
    gPlayers[PlayerID].swing.fShotPower = SW_vCalculateShotPower(PlayerID);
    SW_vAdjustMishitFromAttribute(PlayerID);
    if (gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e && gPlayers[PlayerID].targetDistance < SWING_SHORT_PUTT) {
        gPlayers[PlayerID].clubDirection[0] = 0.0f;
        gPlayers[PlayerID].clubDirection[1] = 0.0f;
        gPlayers[PlayerID].clubDirection[2] = 1.0f;
        gPlayers[PlayerID].clubDirection[3] = 0.0f;
    }
    SW_vGetStrokeDirection(PlayerID, gPlayers[PlayerID].strokeDirection);
    gPlayers[PlayerID].swing.fHookSlice = gPlayers[PlayerID].clubDirection[0];
    if (PLR_IsOnlinePlayer(PlayerID)) {
        SW_vImpactForOnline_Empty(PlayerID);
        stanceID   = pPlayer->stance;
        clubID     = pPlayer->club;
        shotTypeID = pPlayer->type;
    }
    if (0.0f == gPlayers[PlayerID].clubDirection[2]) {
        shotAngle = pPlayer->direction + gPlayers[PlayerID].swing.fMishitAngle;
    } else {
        shotAngle = pPlayer->direction
                    + Math_Atan(gPlayers[PlayerID].clubDirection[0] / gPlayers[PlayerID].clubDirection[2])
                    + gPlayers[PlayerID].swing.fMishitAngle;
    }
    while (shotAngle < -PI) {
        shotAngle += 2 * PI;
    }
    while (shotAngle > PI) {
        shotAngle -= 2 * PI;
    }
    Physics_ShotImpact(theBall, clubID, shotTypeID, stanceID, gPlayers[PlayerID].swing.fShotPower, shotAngle,
                       gPlayers[PlayerID].clubDirection, gPlayers[PlayerID].strokeDirection);
}

// How hard the player is swinging, 0 to 1, from how far back the club is: it rises fast at first and slowly
// near the top. Holding a full backswing costs power, more and more up to 0.3; a putt can be held.
static void SW_vSetSwingStrength(int PlayerID) {
    f32 fStrength = gPlayers[PlayerID].pCharacterAnim->fBackswing;
    f32 fPowerBoost;                    // never above 0: what the hold costs

    if (!PLR_IsAIPlayer(PlayerID)) {
        fStrength = (f32)Math_Sqrt(fStrength);
    }
    if (1.0f - fStrength < 0.03f) {
        fStrength = 1.0f;
    }
    if (gPlayers[PlayerID].swing.fFigitTimeElapsed < 0.05f ||
        gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e || 1.0f != fStrength) {
        fPowerBoost = 0.0f;
    } else {
        fPowerBoost = gPlayers[PlayerID].swing.fFigitTimeElapsed - 0.05f;
        fPowerBoost = -(fPowerBoost * fPowerBoost);
    }
    if (fPowerBoost < -0.3f) {
        fPowerBoost = -0.3f;
    }
    gPlayers[PlayerID].strength = fStrength + fPowerBoost;
    if (gPlayers[PlayerID].strength < 0.0f) {
        gPlayers[PlayerID].strength = 0.0f;
    }
}

// How hard the ball is hit; 1 is the club's full power. A CPU's or a lucky shot takes the strength planned
// for it. A human's is the strength of the swing plus the power boost, less what the miss costs: a part of
// it while the miss is small, all of it beyond that. The golfer's driving accuracy says how much, or
// recovery for a flop and from sand or rough (but not thick rough). A chip, a pitch or a putt loses nothing
// for a miss. For a chip or a putt the swing's strength is a share of what reaches the target, and a putt
// takes no boost.
static f32 SW_vCalculateShotPower(int PlayerID) {
    f32 shotPower, fMishitAngle;
    int eScaleAttribute, eWindowAttribute;
    int iStat;
    int nShotType;
    f32 fPowerWindow, fPowerScale;

    if (PLR_IsAIPlayer(PlayerID) || gPlayers[PlayerID].perfect) {
        shotPower = gPlayers[PlayerID].strength;
        shotPower *= EXPERT_StrengthMultiplier(PlayerID);
        if (gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e &&
            !(gPlayers[PlayerID].replayFlags & REPLAYFLAG_TAP_IN)) {
            shotPower *= 1.05f;
            if (shotPower < 0.1f) {
                shotPower = 0.1f;
            }
        }
    } else {
        shotPower = gPlayers[PlayerID].strength;
        fMishitAngle = fabs(gPlayers[PlayerID].swing.fMishitAngle);
        gPlayers[PlayerID].swing.fNonPowerAttribAffectedShotPower =
            SW_fPowerBoostAdjustment(PlayerID, shotPower) - fMishitAngle;
        nShotType = gPlayers[PlayerID].type;
        switch (nShotType) {
        case SHOT_TYPE_PUTT_e: {
            f32 fDistance = gPlayers[PlayerID].targetDistance < 1.0f ? 1.0f
                                                                     : gPlayers[PlayerID].targetDistance;

            if (gPlayers[PlayerID].strength > gpSwing->fPuttFullPower) {
                gPlayers[PlayerID].strength = 1.0f;
            }
            shotPower = gPlayers[PlayerID].strength * Physics_EstimatePuttPower(fDistance);
            PLR_GetStat(&gPlayers[PlayerID], ATTR_PUTTING, ATTR_TOTAL);
            if (shotPower < 0.1f) {
                shotPower = 0.1f;
            }
            goto clamp;
        }
        case SHOT_TYPE_CHIP_e:
        case SHOT_TYPE_PITCH_e: {
            f32 fStrength;

            if (nShotType == SHOT_TYPE_CHIP_e) {
                fStrength = gPlayers[PlayerID].strength *
                            Physics_EstimateShotPower(&gPlayers[PlayerID].ball,
                                                      gPlayers[PlayerID].targetDistance, SHOT_TYPE_CHIP_e,
                                                      gPlayers[PlayerID].club);
            } else {
                fStrength = gPlayers[PlayerID].strength;
            }
            shotPower = SW_fPowerBoostAdjustment(PlayerID, fStrength);
            PLR_GetStat(&gPlayers[PlayerID], ATTR_APPROACH, ATTR_TOTAL);
            if (shotPower < 0.1f) {
                shotPower = 0.1f;
            }
            goto clamp;
        }
        case SHOT_TYPE_FLOP_e:
        case SHOT_TYPE_UNUSED1_e:
        case SHOT_TYPE_UNUSED2_e:
            shotPower        = SW_fPowerBoostAdjustment(PlayerID, gPlayers[PlayerID].strength);
            eScaleAttribute  = SW_ATTRIB_RECOVERY_POWER_SCALE;
            eWindowAttribute = SW_ATTRIB_RECOVERY_POWER_WINDOW;
            iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_RECOVERY, ATTR_TOTAL);
            break;
        default:
            if (gPlayers[PlayerID].ball.nLie == LIE_SAND_HIGH_e ||
                gPlayers[PlayerID].ball.nLie == LIE_SAND_MEDIUM_e ||
                gPlayers[PlayerID].ball.nLie == LIE_SAND_DEEP_e ||
                gPlayers[PlayerID].ball.nLie == LIE_ROUGH_HIGH_e ||
                gPlayers[PlayerID].ball.nLie == LIE_ROUGH_e) {
                eScaleAttribute  = SW_ATTRIB_RECOVERY_POWER_SCALE;
                eWindowAttribute = SW_ATTRIB_RECOVERY_POWER_WINDOW;
                iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_RECOVERY, ATTR_TOTAL);
            } else {
                eScaleAttribute  = SW_ATTRIB_DRIVING_POWER_SCALE;
                eWindowAttribute = SW_ATTRIB_DRIVING_POWER_WINDOW;
                iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_DRIVING_ACCURACY, ATTR_TOTAL);
            }
            shotPower = gPlayers[PlayerID].strength;
            shotPower *= EXPERT_StrengthMultiplier(PlayerID);
            shotPower = SW_fPowerBoostAdjustment(PlayerID, shotPower);
            shotPower = SW_fPowerAdjustForDraw(PlayerID, shotPower);
            break;
        }
        SW_ATTRIB_WINDOW_AND_SCALE(eWindowAttribute, eScaleAttribute, iStat, fPowerWindow, fPowerScale);
        if (fMishitAngle < fPowerWindow) {
            shotPower = shotPower - fPowerScale * fMishitAngle;
        } else {
            shotPower = shotPower - fMishitAngle;
        }
    }
clamp:
    if (!(gPlayers[PlayerID].replayFlags & REPLAYFLAG_TAP_IN)) {
        if (shotPower > 1.5f) {
            shotPower = 1.5f;
        } else if (shotPower < 0.05f) {
            shotPower = 0.05f;
        }
    }
    return shotPower;
}

f32 SW_vGetShotPower(int PlayerID) {
    return gPlayers[PlayerID].swing.fShotPower;
}

// Which way the clubface points as it meets the ball: a unit vector, x sideways and z along the aim. It is
// square for a CPU, a lucky shot and the staged demo. Otherwise pulling the stick back to one side turns it,
// by an amount that depends on the club, or on a putt by the stick's sideways offset.
static void SW_vGetClubDirection(int PlayerID, f32* vec) {
    f32 startZ, startX, centerX, fBackZ;    // start: the stick at the top of the backswing
    f32 fAngle, fSin, fCos, fScale;

    if (PLR_IsAIPlayer(PlayerID) || gPlayers[PlayerID].perfect) {
        vec[0] = 0.0f;
        vec[1] = 0.0f;
        vec[2] = 1.0f;
        vec[3] = 0.0f;
        return;
    }
    startX  = gPlayers[PlayerID].swing.backSwingX;
    startZ  = gPlayers[PlayerID].swing.backSwingY;
    centerX = gPlayers[PlayerID].swing.iCalibrateX;
    if (0.0f == centerX) {
        centerX = 1.0f;
    }
    if (0.0f == (fBackZ = startZ - (f32)gPlayers[PlayerID].swing.iCalibrateY)) {
        vec[0] = 0.0f;
        vec[1] = 0.0f;
        vec[2] = 1.0f;
        vec[3] = 0.0f;
    } else if (gPlayers[PlayerID].type != SHOT_TYPE_PUTT_e) {
        fAngle = Math_Atan((startX - centerX) / fBackZ);
        gPlayers[PlayerID].swing.fControllerSliceAngle = fAngle;
        fAngle = SW_fCalculateSliceAmount(&gPlayers[PlayerID].club, fAngle);
        fSin   = sinf(fAngle);
        fCos   = cosf(fAngle);
        vec[0] = -fSin;
        vec[1] = 0.0f;
        vec[2] = fCos;
        vec[3] = 0.0f;
    } else {
        gPlayers[PlayerID].swing.fControllerSliceAngle = 0.0f;
        if (startX > centerX) {
            fScale = ((startX - centerX) / (255.0f - centerX)) * gPuttXScale[gPlayers[PlayerID].type];
        } else {
            fScale = ((centerX - startX) / centerX) * gPuttXScale[gPlayers[PlayerID].type];
        }
        vec[0] = fScale * (centerX - startX);
        vec[1] = 0.0f;
        vec[2] = fBackZ;
        vec[3] = 0.0f;
    }
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) {
        vec[0] = 0.0f;
        vec[1] = 0.0f;
        vec[2] = 1.0f;
        vec[3] = 0.0f;
    }
    LLMath_Normalize(vec, vec);
}

// Which way the club is moving as it meets the ball, in the same terms: a CPU's or a lucky shot's has the
// shape planned for it, a human's is straight.
static void SW_vGetStrokeDirection(int PlayerID, f32* vec) {
    if (PLR_IsAIPlayer(PlayerID) || gPlayers[PlayerID].perfect) {
        EXPERT_SetAIStrokeDirection(PlayerID, vec);
    } else {
        vec[0] = 0.0f;
        vec[1] = 0.0f;
        vec[2] = 1.0f;
        vec[3] = 0.0f;
    }
}

// How far the clubface turns for fAngle, the stick's angle away from straight back; both in radians. The turn
// grows along a curve of three straight pieces, the middle one flat with the values it is given, and the
// club sets the most it can be: the more lofted, the more.
static f32 SW_fCalculateSliceAmount(s32* pClub, f32 fAngle) {
    f32 fSliceScale;
    f32 fNormalizedAngle;
    f32 fMaxSlice;

    fSliceScale = 0.0f;
    fMaxSlice = gpSwing->fCurveMin +
                ((f32)gClubCurve[*pClub] / (f32)CLUB_MAX_e) * (gpSwing->fCurveMax - gpSwing->fCurveMin);
    fNormalizedAngle = (f32)fabs(fAngle / (PI / 2));
    if (fNormalizedAngle < gpSwing->fKnot1X) {
        fSliceScale = gpSwing->fKnot1Y * fNormalizedAngle / gpSwing->fKnot1X;
    } else {
        fSliceScale += gpSwing->fKnot1Y;
        if (fNormalizedAngle < gpSwing->fKnot2X) {
            fSliceScale += (gpSwing->fKnot2Y - gpSwing->fKnot1Y) *
                           ((fNormalizedAngle - gpSwing->fKnot1X) / (gpSwing->fKnot2X - gpSwing->fKnot1X));
        } else {
            fSliceScale += gpSwing->fKnot2Y - gpSwing->fKnot1Y;
            fSliceScale += (1.0f - gpSwing->fKnot2Y) *
                           ((fNormalizedAngle - gpSwing->fKnot2X) / (1.0f - gpSwing->fKnot2X));
        }
    }
    fSliceScale *= (PI / 2) * fMaxSlice;
    if (fAngle < 0.0f) {
        return -fSliceScale;
    }
    return fSliceScale;
}

// How far off line the stroke went, in radians: how far the stick's way through leaves the line of its way
// back, nothing when it is pushed straight through the center. Chance moves both ends of the stroke a little
// sideways, and a putt counts the sideways part far less.
static f32 SW_vCalculateMishitAngle(int PlayerID) {
    f32 startX;
    f32 startZ;
    f32 endX;
    f32 centerX;
    f32 centerZ;
    f32 endZ;
    f32 xBackVec[4], xThroughVec[4], xDiffVec[4], vec[4];
    f32 fAngle, fMaxError;

    startX  = gPlayers[PlayerID].swing.backSwingX;
    startZ  = gPlayers[PlayerID].swing.backSwingY;
    endX    = gPlayers[PlayerID].swing.followThroughX;
    endZ    = gPlayers[PlayerID].swing.followThroughY;
    centerX = gPlayers[PlayerID].swing.iCalibrateX;
    centerZ = gPlayers[PlayerID].swing.iCalibrateY;

    startX += Misc_RandFuncf(RANDOM_GAME) * 30.0f - 15.0f;
    endX   += Misc_RandFuncf(RANDOM_GAME) * 30.0f - 15.0f;
    vec[0] = 0.0f;
    vec[1] = 0.0f;
    vec[2] = 1.0f;
    vec[3] = 0.0f;
    xBackVec[0] = (centerX - startX) * gSwingXScale[gPlayers[PlayerID].type];
    xBackVec[1] = 0.0f;
    xBackVec[2] = startZ - centerZ;
    xBackVec[3] = 0.0f;
    xThroughVec[0] = (endX - centerX) * gSwingXScale[gPlayers[PlayerID].type];
    xThroughVec[1] = 0.0f;
    xThroughVec[2] = centerZ - endZ;
    xThroughVec[3] = 0.0f;
    if (0.0f != xThroughVec[0] || 0.0f != xThroughVec[2]) {
        LLMath_Normalize(xThroughVec, xThroughVec);
    }
    if (0.0f != xBackVec[0] || 0.0f != xBackVec[2]) {
        LLMath_Normalize(xBackVec, xBackVec);
    }
    LLMath_Subtract(xThroughVec, xBackVec, xDiffVec);
    LLMath_Add(vec, xDiffVec, vec);
    if (vec[2]) {
        fAngle = Math_Atan(vec[0] / vec[2]);
    } else {
        fAngle = (PI / 2) * (vec[0] >= 0.0f ? 1.0f : -1.0f);
    }
    fMaxError = gpSwing->fMaxError;
    if (fAngle < -fMaxError) {
        fAngle = -fMaxError;
    } else if (fAngle > fMaxError) {
        fAngle = fMaxError;
    }
    return fAngle;
}

// power with what a draw adds to it: off the tee with CLUB_DRIVER1_e and the stick pulled back to the left,
// the most at an angle halfway between the turn curve's two points, and nothing outside them.
static f32 SW_fPowerAdjustForDraw(int PlayerID, f32 power) {
    Player* pPlayer = &gPlayers[PlayerID];
    f32     fNormalizedAngle, fPerfectAngle;

    if (pPlayer->ball.nLie == LIE_TEE_e && pPlayer->club == CLUB_DRIVER1_e &&
        pPlayer->swing.fControllerSliceAngle < 0.0f) {
        fNormalizedAngle = -pPlayer->swing.fControllerSliceAngle / (PI / 2);
        if (fNormalizedAngle > gpSwing->fKnot1X && fNormalizedAngle < gpSwing->fKnot2X) {
            f32 fBoost;

            fPerfectAngle = (gpSwing->fKnot2X - gpSwing->fKnot1X) / 2.0f;   // past the first point
            fBoost = 1.0f - (f32)fabs(fPerfectAngle - (fNormalizedAngle - gpSwing->fKnot1X)) / fPerfectAngle;
            fBoost *= gpSwing->fTeeBonus;
            return power + fBoost;
        }
    }
    return power;
}

// Each press of the boost button in the backswing, with the stick all the way out, raises the power boost a
// level. Letting the club turn back, or stop and go on, loses the boost a moment later.
static void SW_vCheckForSwingBoost(int PlayerID) {
    u32 padRead;
    int iStickX, iStickY;
    f32 fDist;

    if (PLR_IsAIPlayer(PlayerID)) return;
    if (gSession.options.bBoostEnabled == 0) return;
    padRead = Input_ReadControlPad(gPlayers[PlayerID].Controller);
    iStickY = SW_vGetStickY(PlayerID, SW_vGetStickInfo(PlayerID, gPlayers[PlayerID].Controller));
    iStickX = SW_vGetStickX(PlayerID, SW_vGetStickInfo(PlayerID, gPlayers[PlayerID].Controller));
    fDist   = (f32)Math_Sqrt((iStickX - INPUT_STICK_CENTER) * (iStickX - INPUT_STICK_CENTER) +
                             (iStickY - INPUT_STICK_CENTER) * (iStickY - INPUT_STICK_CENTER));
    if ((padRead & Input_uiMap(INPUT_POWER_BOOST, 0)) && fDist > SWING_STICK_ALL_THE_WAY) {
        if (gPlayers[PlayerID].swing.iPowerBoost < SWING_MAX_POWER_BOOST) {
            gPlayers[PlayerID].swing.iPowerBoost++;
            EVENT_Trigger(PlayerID, kEventID_TappaTappaTappa, 0, 0);
        }
    }
    if (gPlayers[PlayerID].swing.fPowerBoostDieTime > 0.0f) {
        gPlayers[PlayerID].swing.fPowerBoostDieTime -= gSession.fFrameTime;
        if (gPlayers[PlayerID].swing.fPowerBoostDieTime <= 0.0f) {
            gPlayers[PlayerID].swing.iPowerBoost = 0;
            gPlayers[PlayerID].swing.fTargetTurnAngle = 0.0f;
            gPlayers[PlayerID].swing.fCurrentTurnAngle = 0.0f;
            UI_Obj_ResetBoostRings(PlayerID);
        }
    }
}

// Takes away the player's power and spin boosts, and lets the boost display show the next ones.
void SW_vClearBoosts(int PlayerID) {
    gPlayers[PlayerID].swing.iPowerBoost = 0;
    gPlayers[PlayerID].swing.iSpinBoost = 0;
    gPlayers[PlayerID].swing.fPowerBoostDieTime = 0.0f;
    SW_vSetDisplayBoostUI(PlayerID, 1);
    UI_Obj_ResetBoostRings(PlayerID);
}

// power with the player's power boost added. Each step of it is worth more to a golfer with a better POWER
// BOOST attribute, equipment included but not what else the player has on top at the moment.
static f32 SW_fPowerBoostAdjustment(int PlayerID, f32 power) {
    int nLevel;
    int iStat = PLR_GetStat(&gPlayers[PlayerID], ATTR_POWER_BOOST, ATTR_BASE);

    nLevel = gPlayers[PlayerID].swing.iPowerBoost;
    if (nLevel > 0) {
        f32 fBoostFactor = SW_ATTRIB_VALUE(SW_ATTRIB_BOOST_FACTOR, iStat);
        f32 boost        = fBoostFactor * (f32)gBoostSteps[nLevel - 1];

        power += boost;
        return power;
    }
    return power;
}

// The spin the shot is to have, sideways and forward, -1..1; in a replay the one saved with the shot.
void SW_vGetCurrentSpin(int PlayerID, f32* fpSide, f32* fpForward) {
    if (gSession.bReplay) {
        REPLAY_GetSpin(PlayerID, &gPlayers[PlayerID].swing.fForwardSpin, &gPlayers[PlayerID].swing.fSideSpin);
    }
    *fpForward = gPlayers[PlayerID].swing.fForwardSpin;
    *fpSide = gPlayers[PlayerID].swing.fSideSpin;
}

// How far off straight the stick was pulled back, as a share of a quarter turn: above 0 for a hook and below
// for a slice, whichever hand the golfer plays with.
f32 SW_vGetHookSlice(int PlayerID) {
    if (Character_IsLeftHanded(gPlayers[PlayerID].pCharacterAnim)) {
        return gPlayers[PlayerID].swing.fControllerSliceAngle / (PI / 2);
    }
    return -(gPlayers[PlayerID].swing.fControllerSliceAngle / (PI / 2));
}

f32 SW_vGetMishitAngle(int PlayerID) {
    return gPlayers[PlayerID].swing.fMishitAngle;
}

f32 SW_vGetNonPowerAttributeAffectedShotPower(int PlayerID) {
    return gPlayers[PlayerID].swing.fNonPowerAttribAffectedShotPower;
}

// No more spin can be put on this shot.
void SW_vCloseSpinWindow(int PlayerID) {
    gPlayers[PlayerID].swing.bCanSpin = 0;
}

// While the ball can still take spin, each press of the spin button asks for more, the way the stick is
// pushed. Backspin until the stick says otherwise.
static void SW_vUpdateSpinControl(int PlayerID) {
    u32 padRead;
    int iStickX, iStickY;

    if (PLR_IsAIPlayer(PlayerID)) return;
    if (gSession.options.bSpinEnabled == 0) return;
    padRead = Input_ReadControlPad(gPlayers[PlayerID].Controller);
    if (!(padRead & Input_uiMap(INPUT_SPIN, 0))) return;
    if (gPlayers[PlayerID].swing.bCanSpin == 0) return;
    EVENT_Trigger(PlayerID, kEventID_SpinnaSpinnaSpinna, 0, 0);
    iStickX = SW_vGetStickX(PlayerID, SW_vGetStickInfo(PlayerID, gPlayers[PlayerID].Controller));
    iStickY = SW_vGetStickY(PlayerID, SW_vGetStickInfo(PlayerID, gPlayers[PlayerID].Controller));
    if (gPlayers[PlayerID].swing.iSpinBoost == 0) {
        gPlayers[PlayerID].swing.iSpinCtrlX = INPUT_STICK_CENTER;
        gPlayers[PlayerID].swing.iSpinCtrlY = 255;
    }
    if (iStickX < SWING_STICK_DEAD_MIN || iStickX > SWING_STICK_DEAD_MAX ||
        iStickY < SWING_STICK_DEAD_MIN || iStickY > SWING_STICK_DEAD_MAX) {
        gPlayers[PlayerID].swing.iSpinCtrlX = iStickX;
        gPlayers[PlayerID].swing.iSpinCtrlY = iStickY;
    }
    if (gPlayers[PlayerID].swing.iSpinBoost < SWING_MAX_SPIN_BOOST) {
        gPlayers[PlayerID].swing.iSpinBoost++;
    }
}

// The share of full spin that a golfer with this SPIN attribute can put on the ball.
f32 SW_GetSpinScale(s8 nSpin) {
    return SW_ATTRIB_VALUE(SW_ATTRIB_SPIN_FACTOR, nSpin);
}

// Works out the shot's spin from the stick and the number of presses, scaled by the golfer's SPIN. Pulling
// the stick back is backspin.
static void SW_vCalculateSpinFactor(int PlayerID) {
    SW_sSwingData* pSwingInfo = &gPlayers[PlayerID].swing;
    f32 fInvRange = 1.0f / 128.0f;
    s8  iStat;
    f32 fNormalizedX, fNormalizedY;
    f32 fAttributeFactor;

    if (gSession.bReplay) return;
    if (pSwingInfo->iSpinBoost == 0) {
        pSwingInfo->fForwardSpin = 0.0f;
        pSwingInfo->fSideSpin = 0.0f;
        return;
    }
    iStat = PLR_GetStat(&gPlayers[PlayerID], ATTR_SPIN, ATTR_TOTAL);
    fNormalizedX = (f32)(pSwingInfo->iSpinCtrlX - INPUT_STICK_CENTER) * fInvRange;
    fNormalizedY = (f32)(pSwingInfo->iSpinCtrlY - INPUT_STICK_CENTER) * fInvRange;
    pSwingInfo->fSideSpin = fNormalizedX * (f32)pSwingInfo->iSpinBoost / (f32)SWING_MAX_SPIN_BOOST;
    pSwingInfo->fForwardSpin = fNormalizedY * (f32)pSwingInfo->iSpinBoost / (f32)SWING_MAX_SPIN_BOOST;
    fAttributeFactor = SW_GetSpinScale(iStat);
    pSwingInfo->fSideSpin *= fAttributeFactor;
    pSwingInfo->fForwardSpin *= fAttributeFactor;
    pSwingInfo->fForwardSpin *= -1.0f;
}

// Forgives part of a human's miss. A miss inside the window of the attribute the shot depends on is cut
// down to a share of itself, and a bigger one stays as it is; a better golfer has a wider window and a
// smaller share. A putt from under two yards never misses, unless it is from sand or rough (but not thick
// rough).
static void SW_vAdjustMishitFromAttribute(int PlayerID) {
    f32 fMishitAngle;
    int eScaleAttribute, eWindowAttribute;
    int iStat;
    f32 fMishitWindow, fMishitScale;

    if (PLR_IsAIPlayer(PlayerID)) return;
    if (gPlayers[PlayerID].perfect) return;
    fMishitAngle = gPlayers[PlayerID].swing.fMishitAngle;
    if (gPlayers[PlayerID].ball.nLie == LIE_SAND_HIGH_e ||
        gPlayers[PlayerID].ball.nLie == LIE_SAND_MEDIUM_e ||
        gPlayers[PlayerID].ball.nLie == LIE_SAND_DEEP_e ||
        gPlayers[PlayerID].ball.nLie == LIE_ROUGH_HIGH_e ||
        gPlayers[PlayerID].ball.nLie == LIE_ROUGH_e) {
        eScaleAttribute  = SW_ATTRIB_RECOVERY_SCALE;
        eWindowAttribute = SW_ATTRIB_RECOVERY_WINDOW;
        iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_RECOVERY, ATTR_TOTAL);
    } else {
        switch (gPlayers[PlayerID].type) {
        case SHOT_TYPE_PUTT_e:
            eScaleAttribute  = SW_ATTRIB_PUTT_SCALE;
            eWindowAttribute = SW_ATTRIB_PUTT_WINDOW;
            iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_PUTTING, ATTR_TOTAL);
            if (gPlayers[PlayerID].targetDistance < SWING_SHORT_PUTT) {
                gPlayers[PlayerID].swing.fMishitAngle = 0.0f;
                return;
            }
            break;
        case SHOT_TYPE_CHIP_e:
            eScaleAttribute  = SW_ATTRIB_CHIP_SCALE;
            eWindowAttribute = SW_ATTRIB_CHIP_WINDOW;
            iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_APPROACH, ATTR_TOTAL);
            break;
        case SHOT_TYPE_PITCH_e:
            eScaleAttribute  = SW_ATTRIB_PITCH_SCALE;
            eWindowAttribute = SW_ATTRIB_PITCH_WINDOW;
            iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_APPROACH, ATTR_TOTAL);
            break;
        case SHOT_TYPE_FLOP_e:
        case SHOT_TYPE_UNUSED1_e:
        case SHOT_TYPE_UNUSED2_e:
            eScaleAttribute  = SW_ATTRIB_RECOVERY_SCALE;
            eWindowAttribute = SW_ATTRIB_RECOVERY_WINDOW;
            iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_RECOVERY, ATTR_TOTAL);
            break;
        default:
            switch (gPlayers[PlayerID].club) {
            case CLUB_DRIVER1_e:
            case CLUB_DRIVER2_e:
            case CLUB_DRIVER3_e:
            case CLUB_DRIVER4_e:
            case CLUB_DRIVER5_e:
            case CLUB_DRIVER6_e:
            case CLUB_3WOOD_e:
            case CLUB_5WOOD_e:
            case CLUB_7WOOD_e:
                eScaleAttribute  = SW_ATTRIB_DRIVING_SCALE;
                eWindowAttribute = SW_ATTRIB_DRIVING_WINDOW;
                iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_DRIVING_ACCURACY, ATTR_TOTAL);
                break;
            case CLUB_1IRON_e:
            case CLUB_2IRON_e:
            case CLUB_3IRON_e:
            case CLUB_4IRON_e:
                eScaleAttribute  = SW_ATTRIB_LONG_IRON_SCALE;
                eWindowAttribute = SW_ATTRIB_LONG_IRON_WINDOW;
                iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_BALL_STRIKING, ATTR_TOTAL);
                break;
            case CLUB_5IRON_e:
            case CLUB_6IRON_e:
            case CLUB_7IRON_e:
            case CLUB_8IRON_e:
                eScaleAttribute  = SW_ATTRIB_MIDDLE_IRON_SCALE;
                eWindowAttribute = SW_ATTRIB_MIDDLE_IRON_WINDOW;
                iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_BALL_STRIKING, ATTR_TOTAL);
                break;
            case CLUB_9IRON_e:
            case CLUB_PITCHINGWEDGE_e:
            case CLUB_APPROACHWEDGE_e:
            case CLUB_GAPWEDGE_e:
            case CLUB_SANDWEDGE_e:
            case CLUB_LOWBOUNCEWEDGE_e:
            case CLUB_LOBWEDGE_e:
            case CLUB_HIGHLOBWEDGE_e:
                eScaleAttribute  = SW_ATTRIB_SHORT_IRON_SCALE;
                eWindowAttribute = SW_ATTRIB_SHORT_IRON_WINDOW;
                iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_BALL_STRIKING, ATTR_TOTAL);
                break;
            default:
                eScaleAttribute  = SW_ATTRIB_SHORT_IRON_SCALE;
                eWindowAttribute = SW_ATTRIB_SHORT_IRON_WINDOW;
                iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_BALL_STRIKING, ATTR_TOTAL);
                break;
            }
            break;
        }
    }
    SW_ATTRIB_WINDOW_AND_SCALE(eWindowAttribute, eScaleAttribute, iStat, fMishitWindow, fMishitScale);
    if (fabs(fMishitAngle) < fMishitWindow) {
        fMishitAngle *= fMishitScale;
    }
    gPlayers[PlayerID].swing.fMishitAngle = fMishitAngle;
}

// Rumbles the pad for a miss, longer for a bigger one and for a golfer who is worse at the shot, up to
// SWING_MAX_VIBRATE_COUNT. While the ball flies the count goes down twice a frame: in SW_vStatePostSwing and
// in STATEFUNC_SimulateUpdate.
static void SW_vAdjustVibrationFromAttribute(int PlayerID) {
    int controllerNumber = gPlayers[PlayerID].Controller;
    int iStat;
    f32 fVibrationFactor;

    switch (gPlayers[PlayerID].type) {
    case SHOT_TYPE_PUTT_e:
        iStat = PLR_GetStat(&gPlayers[PlayerID], ATTR_PUTTING, ATTR_TOTAL);
        break;
    case SHOT_TYPE_CHIP_e:
    case SHOT_TYPE_PITCH_e:
        iStat = PLR_GetStat(&gPlayers[PlayerID], ATTR_APPROACH, ATTR_TOTAL);
        break;
    case SHOT_TYPE_FLOP_e:
    case SHOT_TYPE_UNUSED1_e:
    case SHOT_TYPE_UNUSED2_e:
        iStat = PLR_GetStat(&gPlayers[PlayerID], ATTR_RECOVERY, ATTR_TOTAL);
        break;
    default:
        iStat = PLR_GetStat(&gPlayers[PlayerID], ATTR_BALL_STRIKING, ATTR_TOTAL);
        break;
    }
    fVibrationFactor = SW_ATTRIB_VALUE(SW_ATTRIB_VIBRATION_FACTOR, iStat);
    gPlayers[PlayerID].swing.iVibrateCount =
        (int)(fVibrationFactor * fabs(gPlayers[PlayerID].swing.fMishitAngle));
    if (gPlayers[PlayerID].swing.iVibrateCount > SWING_MAX_VIBRATE_COUNT) {
        gPlayers[PlayerID].swing.iVibrateCount = SWING_MAX_VIBRATE_COUNT;
    }
    if (gPlayers[PlayerID].swing.iVibrateCount > 0) {
        gPlayers[PlayerID].swing.bVibrating = 1;
        Input_vVibrateBuzz(controllerNumber, 1);
        Input_vVibrateWave(controllerNumber, 255);
    }
}

int SW_fGetBoostMagnitude(int iPlayerID) {
    return gPlayers[iPlayerID].swing.iPowerBoost;
}

int SW_fGetSpinMagnitude(int iPlayerID) {
    return gPlayers[iPlayerID].swing.iSpinBoost;
}

// The time a tag (SKATagT) of the character's clip comes.
f32 Character_GetTagTime(TCharacter* pChar, u64 tag) {
    return pChar->aTags[(int)tag].fTime;
}

static void Character_SetUnread1(TCharacter* pChar, f32 fUnread) {
    if (pChar != NULL) {
        pChar->fUnread1 = fUnread;
    }
}

// How far along the backswing the character is, 0..1.
static f32 Character_GetBackswing(TCharacter* pChar) {
    if (pChar == NULL) {
        return 0.0f;
    }
    return pChar->fBackswing;
}

static void Character_SetUnread2(TCharacter* pChar, f32 fUnread) {
    if (pChar != NULL) {
        pChar->fUnread2 = fUnread;
    }
}

static void Character_SetUnread3(TCharacter* pChar, f32 fUnread) {
    if (pChar != NULL) {
        pChar->fUnread3 = fUnread;
    }
}

// dest becomes src1 + src2 (x, y, z and w).
static asm void LLMath_Add(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 0, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 0, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 0, 0
    blr
}

// dest becomes src1 - src2 (x, y, z and w).
static asm void LLMath_Subtract(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 0, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 0, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 0, 0
    blr
}

// The squared length of a vector of four floats, kept finite.
f32 Vec4_LengthSqClamped(f32* pV) {
    f32 fLengthSq = pV[0] * pV[0] + pV[1] * pV[1] + pV[2] * pV[2] + pV[3] * pV[3];

    if (fLengthSq > __float_max[0]) {
        fLengthSq = __float_max[0];
    }
    return fLengthSq;
}

static int GM_GetCurrentLesson(void) {
    return gCurrentLesson;
}

// The next things drawn take their texture from a bank.
void RenderState_SetBankTexture(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex) {
    gRenderState.pTexBank = pBank;
    gRenderState.pTexEntry = pTex;
    gRenderState.uFlags |= DS_TEXTURE_BANK;
}

static f32 Math_Atan(f32 fTan) {
    return atan(fTan);
}

// Called as an online player's shot is struck.
static void SW_vImpactForOnline_Empty(int PlayerID) {
}
