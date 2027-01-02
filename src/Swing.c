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

// Where a stick's dead zone ends, for the swing.
#define SWING_STICK_DEAD_MIN  96
#define SWING_STICK_DEAD_MAX  160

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
    f32  fKnot1Y;               // 0x0B8  } two points of the curve from the stick's angle (X) to the
    f32  fKnot1X;               // 0x0BC  }   clubface's (Y), both as shares of a quarter turn
    f32  fKnot2Y;               // 0x0C0  }   (SW_fCalculateSliceAmount)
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
    f32  fPuttFullPower;        // 0x118  a putt's swing further back than this counts as a full one
    u8   unk11C[0x128 - 0x11C];
} SW_sSwingMgr;
LAYOUT_ASSERT(SW_sSwingMgr, 0x128);

// Rows of gSwingAttributeTable, in pairs (threshold, scale) unless noted.
enum {
    ROW_DRIVING     = 0,    // driving accuracy: clubs 0-8
    ROW_STRIKING_A  = 2,    // ball striking: clubs 9-12
    ROW_STRIKING_B  = 4,    // 13-16
    ROW_STRIKING_C  = 6,    // 17-24
    ROW_DRIVING_PWR = 8,    // distance lost to error, driving
    ROW_RECOVERY    = 10,
    ROW_RECOVERY_PWR = 12,
    ROW_APPROACH_A  = 14,   // pitches
    ROW_APPROACH_B  = 16,   // chips
    ROW_PUTTING     = 20,
    ROW_BOOST       = 24,   // single: power per boost step
    ROW_RUMBLE      = 25,   // single: rumble frames per unit of error
    ROW_SPIN        = 26    // single: spin scale
};

// A table row interpolated by an attribute: 0..100 between the first two columns, 100..110
// between the last two.
#define TABLE_AT(row, attr)                                                                    \
    ((attr) <= 100                                                                             \
         ? gSwingAttributeTable[0][row] + ((f32)(attr) / 100.0f) *                                \
               (gSwingAttributeTable[1][row] - gSwingAttributeTable[0][row])                         \
         : gSwingAttributeTable[1][row] + (((f32)(attr) - 100.0f) / 10.0f) *                      \
               (gSwingAttributeTable[2][row] - gSwingAttributeTable[1][row]))

// Two rows at once (threshold and scale), one branch on the attribute.
#define TABLE_PAIR(rowT, rowS, attr, outT, outS)                                               \
    if ((attr) <= 100) {                                                                       \
        f32 t = (f32)(attr) / 100.0f;                                                          \
        outT = gSwingAttributeTable[0][rowT] +                                                    \
               t * (gSwingAttributeTable[1][rowT] - gSwingAttributeTable[0][rowT]);                  \
        outS = gSwingAttributeTable[0][rowS] +                                                    \
               t * (gSwingAttributeTable[1][rowS] - gSwingAttributeTable[0][rowS]);                  \
    } else {                                                                                   \
        f32 t = ((f32)(attr) - 100.0f) / 10.0f;                                                \
        outT = gSwingAttributeTable[1][rowT] +                                                    \
               t * (gSwingAttributeTable[2][rowT] - gSwingAttributeTable[1][rowT]);                  \
        outS = gSwingAttributeTable[1][rowS] +                                                    \
               t * (gSwingAttributeTable[2][rowS] - gSwingAttributeTable[1][rowS]);                  \
    }


extern f32           __float_max[];              // FLT_MAX

static void Character_Set162C(Character* pChar, f32 f);
static f32 Character_GetBackswing(Character* pChar);
static void Character_Set1630(Character* pChar, f32 f);
static void Character_Set1634(Character* pChar, f32 f);
static void  SW_vGetClubDirection(int nPlayer, f32* pOut);
static f32   SW_vCalculateMishitAngle(int nPlayer);
static void  SW_vGetStrokeDirection(int nPlayer, f32* pOut);
static f32   Math_Atan(f32 fTan);                     // atanf
static void  SW_vImpactForOnline(int nPlayer);
static void  Vec_Sub(f32* pA, f32* pB, f32* pOut);      // a - b
static void  Vec_Add(f32* pA, f32* pB, f32* pOut);      // a + b
static void  SW_vUIInit(int nPlayer);
static Controller_StickInfo* SW_vGetStickInfo(int PlayerID, int joyPad);
static int   SW_vGetStickX(int PlayerID, Controller_StickInfo* info);
static int   SW_vGetStickY(int PlayerID, Controller_StickInfo* info);
static f32   SW_vGetControllerTopOfSwing(SW_sSwingData* pSwingInfo);
static f32   SW_vGetControllerStartOfSwing(SW_sSwingData* pSwingInfo);
static void  SW_vSetSwingStrength(int nPlayer);
static void  SW_vCheckForSwingBoost(int nPlayer);
static void  SW_vUIAdjustClub(Character* pObj, SW_sSwingData* pSw, int nStickX);
static int   GM_GetCurrentLesson(void);
static void  SW_vStateInitBackSwingFigit(int PlayerID);
static f32   SW_vCalculateShotPower(int nPlayer);
static f32   SW_fCalculateSliceAmount(s32* pClub, f32 fBackAngle);
static f32   SW_fPowerAdjustForDraw(int nPlayer, f32 fPower);
static f32   SW_fPowerBoostAdjustment(int nPlayer, f32 fPower);
static void  SW_vUpdateSpinControl(int nPlayer);
static void  SW_vCalculateSpinFactor(int nPlayer);
static void  SW_vAdjustMishitFromAttribute(int nPlayer);
static void  SW_vAdjustVibrationFromAttribute(int nPlayer);
static u8    SW_vStateIdleSwing(int PlayerID);
static u8    SW_vStateBackSwing(int PlayerID);
static u8    SW_vStateBackSwingFigit(int PlayerID);
static u8    SW_vStateDownSwing(int PlayerID);
static u8    SW_vStateThroughSwing(int nPlayer);
static u8    SW_vStatePostSwing(int nPlayer);
static u8    SW_vStateCancelSwing(int nPlayer);

// The swing module's data; always reached through gpSwing.
SW_sSwingMgr gSwingMgr;

// per club, how far its clubface can turn, out of 26: 0 puts it at gpSwing->fCurveMin,
// 26 would put it at fCurveMax (SW_fCalculateSliceAmount)
const s32 gClubCurve[CLUB_MAX_e] = {
    0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 16, 16, 16, 17
};

SW_sSwingMgr* gpSwing = &gSwingMgr;

s32 gBoostSteps[SWING_MAX_POWER_BOOST] = {1, 2, 4, 6, 9, 12, 16, 20};  // power boost per level

// values that follow a golfer attribute, one column per ROW_ (threshold and scale
// pairs for the miss and the power lost to it, then the power boost, rumble and spin scales); the
// three rows are the value at attribute 0 / 100 / 110 (TABLE_AT, TABLE_PAIR interpolate)
f32 gSwingAttributeTable[3][27] = {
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

// per shot kind, the weight of the stick's sideways offset in a putt's clubface
// (SW_vGetClubDirection; only the putt's 0.03 is read)
f32 gPuttXScale[SHOT_TYPES_MAX_e] = {0.03f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f};

// per shot kind, the weight of the stick's sideways travel in the miss
// (SW_vCalculateMishitAngle): 0.03 for a putt, 0.2 otherwise
f32 gSwingXScale[SHOT_TYPES_MAX_e] = {0.03f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f};

// By shot type, the seconds a human's backswing takes with the stick held fully back. Only a drive, a
// chip and a pitch use theirs: the rest play the animation at its own speed.
f32 gBackswingTime[SHOT_TYPES_MAX_e] = {0.0f, 0.85f, 0.5f, 0.8f, 0.0f, 0.0f, 0.0f, 0.0f};

// the power boost display's colour per level (RGB; the fourth value is not read):
// grey for levels 1..3, then redder, plain (half-bright) red from level 6 (uiObject.c
// UI_Obj_RenderBoostUI)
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
    return pSwingInfo->time_swingTop - 0.0076f;
}

// The animation time that the centered stick stands for: just after the start of the backswing.
static f32 SW_vGetControllerStartOfSwing(SW_sSwingData* pSwingInfo) {
    return 0.0076f + pSwingInfo->time_swingStart;
}

// What a pad that cannot be read counts as: both sticks centered.
Controller_StickInfo gNeutralStickInfo = {
    INPUT_STICK_CENTER, INPUT_STICK_CENTER, INPUT_STICK_CENTER, INPUT_STICK_CENTER
};

// The sticks of pad joyPad, or centered ones when it has none to give or the lessons ask for that
// (Lessons_UseNeutralPad, which never does).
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
    Character*     pCharacter = pPlayer->pCharacterAnim;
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
    Character* pCharacter = pPlayer->pCharacterAnim;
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
    Character*     pCharacter;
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
    if (pCharacter->pModel->pIKSkeleton != NULL) {
        pCharacter->pModel->pIKSkeleton->nShoulderFrames = 4;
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
            Character_Set1634(pCharacter, 0.0f);
            Character_Set1630(pCharacter, 0.0f);
            Character_Set162C(pCharacter, 1.4f * Character_GetBackswing(pCharacter));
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
        if (fDist > 93.0f) {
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
            pSwingInfo->fPowerBoostDieTime = 1.0f / 12.0f;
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
        Character_Set1634(pCharacter, 0.0f);
        Character_Set1630(pCharacter, 0.0f);
        Character_Set162C(pCharacter, 1.4f * Character_GetBackswing(pCharacter));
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
    Character*     pCharacter = pPlayer->pCharacterAnim;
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
    Character*     pCharacter;
    SW_sSwingData* pSwingInfo;
    int            controllerNumber;
    int            iStickX, iStickY;
    Controller_StickInfo* info;
    f32            fTop, fStart, fTime;

    pPlayer          = &gPlayers[PlayerID];
    pCharacter       = pPlayer->pCharacterAnim;
    pSwingInfo       = &pPlayer->swing;
    controllerNumber = pPlayer->Controller;
    if (pCharacter->pModel->pIKSkeleton != NULL) {
        pCharacter->pModel->pIKSkeleton->nShoulderFrames = 4;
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
        pSwingInfo->fPowerBoostDieTime = 1.0f / 12.0f;
        pSwingInfo->state = SW_BACK_SWING;
    } else if (((pCharacter->anim.uFlags & SKATIME_BACKWARD) && fTime < pSwingInfo->fFigitTargetTime)
               || fTime < fStart) {
        pSwingInfo->fFigitTargetTime = 0.0076f + pSwingInfo->fFigitPauseTime;
        pCharacter->anim.uFlags &= ~SKATIME_BACKWARD;
    } else if ((!(pCharacter->anim.uFlags & SKATIME_BACKWARD) && fTime > pSwingInfo->fFigitTargetTime)
               || fTime > fTop) {
        pSwingInfo->fFigitTargetTime = pSwingInfo->fFigitPauseTime - 0.0076f;
        pCharacter->anim.uFlags |= SKATIME_BACKWARD;
    } else if (pSwingInfo->iFigitControllerPauseVal <= SWING_STICK_DEAD_MAX && iStickX <= 192
               && iStickX >= 64) {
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
    Character*     pCharacter;
    SW_sSwingData* pSwingInfo;
    s32            iStickX, iStickY;
    Controller_StickInfo* info;

    pPlayer          = &gPlayers[PlayerID];
    pSwingInfo       = &pPlayer->swing;
    pCharacter       = pPlayer->pCharacterAnim;
    controllerNumber = pPlayer->Controller;
    if (pCharacter->pModel->pIKSkeleton != NULL) {
        pCharacter->pModel->pIKSkeleton->nShoulderFrames = 4;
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
        SKEL_RelaxIK(pCharacter->pModel->pIKSkeleton);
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
        // fake match: EA's local, set and not read; what it was set to is a guess
        temp = gPlayers[PlayerID].swing.iVibrateCount > 0 ? 1 : 0;
        Input_vVibrateBuzz(gPlayers[PlayerID].Controller, 0);
        Input_vVibrateWave(gPlayers[PlayerID].Controller, 0);
        gPlayers[PlayerID].swing.bVibrating = 0;
        gPlayers[PlayerID].swing.iVibrateCount = 0;
    }
}

// Each frame: counts the rumble down, and stops it when it has run out.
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

// ---- after impact ---------------------------------------------------------------------------------

// Swing state 4, the through-swing: does nothing and returns false. Nothing sets
// state 4 (the downswing goes straight to 5).
static u8 SW_vStateThroughSwing(int nPlayer) {
    return 0;
}

// Swing state 5, after the ball is struck; always returns false. For a human outside a replay: the
// sticks are read (the values unused), the mis-hit rumble counts down (SW_UpdateVibration) and spin
// can be put on the ball (SW_vUpdateSpinControl, SW_vCalculateSpinFactor).
static u8 SW_vStatePostSwing(int nPlayer) {
    int nController = gPlayers[nPlayer].Controller;
    Controller_StickInfo* info;
    if (PLR_IsAIPlayer(nPlayer) || gSession.bReplay != 0) {
        return 0;
    }
    info = SW_vGetStickInfo(nPlayer, nController);
    SW_vGetStickX(nPlayer, info);
    SW_vGetStickY(nPlayer, info);
    SW_UpdateVibration(nPlayer);
    SW_vUpdateSpinControl(nPlayer);
    SW_vCalculateSpinFactor(nPlayer);
    return 0;
}

// Swing state 6, a cancelled swing: does nothing and returns false. Nothing sets
// state 6.
static u8 SW_vStateCancelSwing(int nPlayer) {
    return 0;
}

// Look up the club trail's textures by name hash, "clubback" (the backswing's), "clubdown" (the
// downswing's) and "tball", into gpSwing (all three in one bank, gpSwing->pBank). nPlayer is
// unused: gpSwing holds one set for everyone.
static void SW_vUIInit(int nPlayer) {
    u64 uHash;
    uHash = FEtm_PackName("clubback");
    TG_iFindTextureGroupAndTexture(uHash, &gpSwing->pBank, &gpSwing->pClubBack);
    uHash = FEtm_PackName("clubdown");
    TG_iFindTextureGroupAndTexture(uHash, &gpSwing->pBank, &gpSwing->pClubDown);
    uHash = FEtm_PackName("tball");
    TG_iFindTextureGroupAndTexture(uHash, &gpSwing->pBank, &gpSwing->pUnreadBall);
}

// Empty a player's club trail history (iNumInBlurQueue = 0).
void SW_vUIBlurReset(int nPlayer) {
    gPlayers[nPlayer].swing.iNumInBlurQueue = 0;
}

// Each frame (gomainloop), record the club for its trail: the club head (bone 0x53) and grip
// (SKEL_BONE_IGDRIVER) positions go on the front of the 25-entry history (xPrevClubInfo), dropping the
// oldest. When the head has moved more than 0.3 since the last entry (and the history is not
// empty), five in-between entries are added instead, each blended from the last entry to now with
// the shaft re-extended to the club's current length, so a fast swing still draws a smooth arc.
void SW_vUIUpdateBlurBuffer(int nPlayer) {
    f32        vB8[4];
    f32        vA8[4];
    f32        v98[4];
    f32        v88[4];
    f32        v78[4];
    f32        v68[4];
    f32        v58[4];
    f32        v48[4];
    f32        v38[4];
    f32        v28[4];
    f32        v18[4];
    f32        v8[4];
    Character*   pObj = gPlayers[nPlayer].pCharacterAnim;
    SW_sSwingData* pSw  = &gPlayers[nPlayer].swing;
    int        nHead = SKEL_GetBoneIDIndex(pObj->pModel, SKEL_BONE_CLUBHEAD);
    int        nGrip = SKEL_GetBoneIDIndex(pObj->pModel, SKEL_BONE_IGDRIVER);
    f32        f;                  // the head's move, then the blend step
    f32        fLen;
    int        k;
    int        i;

    LLMath_CopyVec(pObj->pModel->pMatrices[nHead][3], v98);
    Vec_Sub(v98, pSw->xPrevClubInfo[0].xClubPos, vB8);
    f = Math_Sqrt(Vec4_LengthSqClamped(vB8));
    LLMath_CopyVec(v98, vA8);
    if (f > 0.3f && pSw->iNumInBlurQueue != 0) {
        v18[3] = 0.0f;
        v28[3] = 0.0f;
        LLMath_CopyVec(pObj->pModel->pMatrices[nHead][3], v88);
        LLMath_CopyVec(pObj->pModel->pMatrices[nGrip][3], v68);
        LLMath_CopyVec(pSw->xPrevClubInfo[0].xClubPos, v78);
        LLMath_CopyVec(pSw->xPrevClubInfo[0].xHandPos, v58);
        Vec_Sub(v68, v58, v48);
        Vec_Sub(v88, v78, v38);
        Vec_Sub(v88, v68, v8);
        fLen = Math_Sqrt(Vec4_LengthSqClamped(v8));
        for (i = 1; i <= 5; i++) {
            f = (f32)i / 5.0f;
            Vec3_Scale(f, v38, v18);
            Vec3_Scale(f, v48, v28);
            Vec_Add(v18, v78, v18);
            Vec_Add(v28, v58, v28);
            Vec_Sub(v18, v28, v8);
            if (v8[0] != 0.0f || v8[1] != 0.0f || v8[2] != 0.0f || v8[3] != 0.0f) {
                v8[3] = 0.0f;
                LLMath_Normalize(v8, v8);
            }
            Vec3_Scale(fLen, v8, v8);
            Vec_Add(v8, v28, v8);
            for (k = SWING_MAX_TRAIL_POINTS - 1; k > 0; k--) {
                Mem_cpy(&pSw->xPrevClubInfo[k], &pSw->xPrevClubInfo[k - 1], sizeof(pSw->xPrevClubInfo[k]));
            }
            LLMath_CopyVec(v8, pSw->xPrevClubInfo[0].xClubPos);
            pSw->xPrevClubInfo[0].xClubPos[3] = 1.0f;
            LLMath_CopyVec(v68, pSw->xPrevClubInfo[0].xHandPos);
            if (pSw->iNumInBlurQueue < SWING_MAX_TRAIL_POINTS) {
                pSw->iNumInBlurQueue++;
            }
        }
    } else {
        for (k = SWING_MAX_TRAIL_POINTS - 1; k > 0; k--) {
            Mem_cpy(&pSw->xPrevClubInfo[k], &pSw->xPrevClubInfo[k - 1], sizeof(pSw->xPrevClubInfo[k]));
        }
        LLMath_CopyVec(vA8, pSw->xPrevClubInfo[0].xClubPos);
        pSw->xPrevClubInfo[0].xClubPos[3] = 1.0f;
        LLMath_CopyVec(pObj->pModel->pMatrices[nGrip][3], pSw->xPrevClubInfo[0].xHandPos);
        if (pSw->iNumInBlurQueue < SWING_MAX_TRAIL_POINTS) {
            pSw->iNumInBlurQueue++;
        }
    }
}

// Each frame (gomainloop), during the backswing (animation 6) and downswing (7), set the club
// trail's colour and alpha and twist the club with the stick (SW_vUIAdjustClub). On the backswing
// the trail is blue with the stick left of centre and yellow right of it, more opaque the further
// out; on the downswing it takes gpSwing's colours and fades to nothing over 1.0 of animation time
// after the ball-hit mark, and the twist uses the stick x recorded at the top. Not for putts, nor
// when bPosed is set or the clip result is 2. A CPU only does this in lessons 8 and 9 of the
// lessons mode (11), with the stick hard left (8) or right (9).
void SW_vUIUpdateIK(int nPlayer) {
    Character*   pObj  = gPlayers[nPlayer].pCharacterAnim;
    int        nBone = SKEL_GetBoneIDIndex(pObj->pModel, SKEL_BONE_CLUBHEAD);
    SW_sSwingData* pSw;
    int        nStickX;
    Controller_StickInfo* info;
    f32        vPos[3];
    f32        fT;

    if (PLR_IsAIPlayer(nPlayer)) {
        if (GM_GetModeType() != GM_Lessons_mode) return;
        if (GM_GetCurrentLesson() != 8) {
            switch (GM_GetCurrentLesson()) {
            case 9:
                break;
            default:
                return;
            }
        }
    }
    if ((pObj->nTargetState != CHARANIM_BACKSWING && pObj->nTargetState != CHARANIM_DOWNSWING) ||
        gPlayers[nPlayer].type == SHOT_TYPE_PUTT_e
        || pObj->bPosed != 0 ||
        Character_GetClipResult(pObj) == CLIP_OUT_OF_VIEW) {
        return;
    }
    if (pObj->nTargetState == CHARANIM_BACKSWING || pObj->nTargetState == CHARANIM_DOWNSWING) {
        pSw = &gPlayers[nPlayer].swing;
        if (GM_GetModeType() == GM_Lessons_mode && PLR_IsAIPlayer(nPlayer)) {
            if (GM_GetCurrentLesson() == 8) {
                nStickX = 0;
            } else {
                nStickX = 0xFF;
            }
        } else {
            info    = SW_vGetStickInfo(nPlayer, gPlayers[nPlayer].Controller);
            nStickX = SW_vGetStickX(nPlayer, info);
            SW_vGetStickY(nPlayer, info);
        }
        LLMath_CopyVec(pObj->pModel->pMatrices[nBone][3], vPos);
        if (pObj->nTargetState == CHARANIM_BACKSWING) {
            if (nStickX < pSw->iCalibrateX) {
                pSw->fRedColor = 0.0f;
                pSw->fGreenColor = 0.0f;
                pSw->fBlueColor = 0.5f;
                pSw->fAlpha = gpSwing->fBackSwingAlpha * (f32)(pSw->iCalibrateX - nStickX)
                        / (f32)pSw->iCalibrateX;
            } else {
                pSw->fRedColor = 0.5f;
                pSw->fGreenColor = 0.5f;
                pSw->fBlueColor = 0.0f;
                pSw->fAlpha = gpSwing->fBackSwingAlpha * (f32)(nStickX - pSw->iCalibrateX) /
                              (f32)(0xFF - pSw->iCalibrateX);
            }
            SW_vUIAdjustClub(pObj, pSw, nStickX);
        } else if (pObj->nTargetState == CHARANIM_DOWNSWING) {
            pSw->fBlueColor = gpSwing->fDownSwingBlue;
            pSw->fGreenColor = gpSwing->fDownSwingGreen;
            pSw->fRedColor = gpSwing->fDownSwingRed;
            fT = pObj->anim.fTime - pSw->time_ballHit;
            if (fT >= 0.0f && fT <= 1.0f) {
                pSw->fAlpha = gpSwing->fDownSwingAlpha * (1.0f - fT);
            } else if (fT < 0.0f) {
                pSw->fAlpha = gpSwing->fDownSwingAlpha;
            } else {
                pSw->fAlpha = 0.0f;
            }
            SW_vUIAdjustClub(pObj, pSw, pSw->backSwingX);
        }
    }
}

// Show (nonzero) or hide (0) a player's boost display (bDrawBoostUI), which SW_vUIRender2D draws.
void SW_vSetDisplayBoostUI(int nPlayer, int bDisplay) {
    gPlayers[nPlayer].swing.bDrawBoostUI = bDisplay;
}

// Each frame (gomainloop), draw the player's boost display (UI_Obj_RenderBoostUI in the player's
// first view) while it has a power or spin boost, on any shot but a putt, when the display is
// switched on (SW_vSetDisplayBoostUI), outside a replay, unpaused, and not while the golf camera's
// GolfCamera_bIs3ScreenCamOn() flag is set.
void SW_vUIRender2D(int nPlayer) {
    if ((gPlayers[nPlayer].swing.iPowerBoost > 0 || gPlayers[nPlayer].swing.iSpinBoost > 0) &&
        gPlayers[nPlayer].type != SHOT_TYPE_PUTT_e && gPlayers[nPlayer].swing.bDrawBoostUI != 0 &&
        gSession.bReplay == 0 &&
        gSession.nPaused == 0 && !(u8)GolfCamera_bIs3ScreenCamOn()) {
        UI_Obj_RenderBoostUI(gPlayers[nPlayer].viewControllerID[0]);
    }
}

// Each frame (gomainloop), draw the club's trail when the trail option is on (session option
// OPTION_SWING_TRAIL): during the backswing (animation 6, texture "clubback") or downswing (7, "clubdown"),
// with at least two recorded positions and the clip result not 2, a ribbon from the grip through
// the recorded club-head positions (SW_vUIUpdateBlurBuffer) in the trail colour, fading along its
// length, blended and without depth writes. A CPU's trail is drawn only in lessons 8 and 9 of the
// lessons mode (11).
void SW_vUIRender3D(int nPlayer) {
    u16             idx[SWING_MAX_TRAIL_VERTS];
    DynRenderFill   mesh;
    f32             vGrip[4];
    DynRenderDrawIn draw;
    Character*      pObj;
    u8              nBlue;
    s8              nRed;
    u8              nGreen;
    SW_sSwingData*      pSw;
    int             nView;
    int             nGrip;
    int             i;

    pSw   = &gPlayers[nPlayer].swing;
    pObj  = gPlayers[nPlayer].pCharacterAnim;
    nView = gPlayers[nPlayer].viewControllerID[0];
    nGrip = SKEL_GetBoneIDIndex(pObj->pModel, SKEL_BONE_IGDRIVER);
    if (PLR_IsAIPlayer(nPlayer)) {
        if (GM_GetModeType() != GM_Lessons_mode) return;
        if (GM_GetCurrentLesson() != 8) {
            switch (GM_GetCurrentLesson()) {
            case 9:
                break;
            default:
                return;
            }
        }
    }
    {
        if ((pObj->nTargetState == CHARANIM_BACKSWING || pObj->nTargetState == CHARANIM_DOWNSWING) &&
            Character_GetClipResult(pObj) != CLIP_OUT_OF_VIEW &&
            pSw->iNumInBlurQueue >= 2 && gSession.options.aOptionFlags[OPTION_SWING_TRAIL] != 0) {
            LLMath_CopyVec(pObj->pModel->pMatrices[nGrip][3], vGrip);
            nBlue = 255.0f * pSw->fBlueColor;
            nRed = 255.0f * pSw->fRedColor;
            nGreen = 255.0f * pSw->fGreenColor;
            vec4flt_Copy3(vGrip, gpSwing->pTrailVertices[nView]);
            gpSwing->pTrailVertices[nView][0] = vGrip[0];
            gpSwing->pTrailVertices[nView][1] = vGrip[1];
            gpSwing->pTrailVertices[nView][2] = vGrip[2];
            gpSwing->pTrailTexCoords[nView][0] = 1.0f;
            gpSwing->pTrailTexCoords[nView][1] = 1.0f;
            gpSwing->pTrailColors[nView][0] = 0x80;
            gpSwing->pTrailColors[nView][1] = 0x80;
            gpSwing->pTrailColors[nView][2] = 0x80;
            gpSwing->pTrailColors[nView][3] = 128.0f * pSw->fAlpha * (1.0f / pSw->iNumInBlurQueue);
            idx[0] = 0;
            for (i = 0; i < pSw->iNumInBlurQueue; i++) {
                gpSwing->pTrailVertices[nView][i * 3 + 3] = pSw->xPrevClubInfo[i].xClubPos[0];
                gpSwing->pTrailVertices[nView][i * 3 + 4] = pSw->xPrevClubInfo[i].xClubPos[1];
                gpSwing->pTrailVertices[nView][i * 3 + 5] = pSw->xPrevClubInfo[i].xClubPos[2];
                gpSwing->pTrailTexCoords[nView][i * 2 + 2] = 0.0f;
                gpSwing->pTrailTexCoords[nView][i * 2 + 3] = 1.0f - 0.2f * i / pSw->iNumInBlurQueue;
                gpSwing->pTrailColors[nView][i * 4 + 4] = nRed;    // vertex colour R
                gpSwing->pTrailColors[nView][i * 4 + 5] = nGreen;  // G
                gpSwing->pTrailColors[nView][i * 4 + 6] = nBlue;   // B
                gpSwing->pTrailColors[nView][i * 4 + 7] =
                    128.0f * pSw->fAlpha * (1.0f - (f32)i / pSw->iNumInBlurQueue);
                idx[i + 1] = i + 1;
            }
            RenderState_SetClipMode(GX_CLIP_ENABLE);
            RenderState_SetCameraMatrices();
            RenderState_SetViewport(RC_spGetCurrentRenderCtx());
            RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
            RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
            DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
            DS_vEnableZBufferUpdate(0);
            if (pObj->nTargetState == CHARANIM_BACKSWING) {
                RenderState_SetBankTexture(gpSwing->pBank, gpSwing->pClubBack);
            } else if (pObj->nTargetState == CHARANIM_DOWNSWING) {
                RenderState_SetBankTexture(gpSwing->pBank, gpSwing->pClubDown);
            }
            RenderState_Flush();
            draw.nPrim     = DYNRENDER_PRIM_TRIANGLE_FAN;
            draw.nStart    = 0;
            draw.nCount    = pSw->iNumInBlurQueue + 1;
            mesh.nCount    = 1;
            mesh.nVerts    = pSw->iNumInBlurQueue + 1;
            mesh.pDraws    = &draw;
            mesh.pIndices  = idx;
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
}

// fake match: stands in for a function the original linker stripped. The pool has 2.0f
// here, before the 0.33333334f SW_vUIAdjustClub uses first; its body is unknown.
static f32 Swing_StrippedFn2(f32 x) {
    return x + 2.0f;
}

// Twist the club with the stick: how far through the backswing (animation 6, eased in) or the
// downswing (7, eased out) the animation is, times 0.75 and a smoothed copy of the stick's X,
// becomes a Z rotation on the model (SKEL_SetExtraRightShoulderRotation), negated when
// Character_IsLeftHanded().
static void SW_vUIAdjustClub(Character* pObj, SW_sSwingData* pSw, int nStickX) {
    f32 fAmount = 0.0f;
    f32 fDelta;
    f32 fRate;
    Quat qOff;
    SKEL_GetBoneIDSwapIfLefty(pObj->pModel, SKEL_BONE_LSHLD);
    SKEL_GetBoneIDSwapIfLefty(pObj->pModel, SKEL_BONE_RSHLD);
    SKEL_GetBoneIDIndex(pObj->pModel, SKEL_BONE_IGDRIVER);
    if (pObj->nTargetState == CHARANIM_BACKSWING) {
        fAmount = (pObj->anim.fTime - pSw->time_swingStart) / (pSw->time_swingTop - pSw->time_swingStart);
        fAmount *= fAmount;
    } else if (pObj->nTargetState == CHARANIM_DOWNSWING) {
        fAmount = (pObj->anim.fTime - pSw->time_swingTop) / (pSw->time_ballHit - pSw->time_swingTop);
        fAmount *= fAmount;
        fAmount = 1.0f - fAmount;
        if (fAmount < 0.0f) {
            fAmount = 0.0f;
        }
        if (fAmount > 1.0f) {
            fAmount = 1.0f;
        }
    }
    pSw->fClubOffTargetScale = (f32)nStickX / 255.0f - 0.5f;
    fDelta = pSw->fClubOffTargetScale - pSw->fClubOffScale;
    fRate = fabsf(fDelta);
    fRate = (fRate < 0.5f) ? 0.5f : ((fRate > 1.0f) ? 1.0f : fRate);
    pSw->fClubOffScale = 0.33333334f * (fDelta * fRate) + pSw->fClubOffScale;
    fAmount = 0.75f * fAmount * pSw->fClubOffScale;
    if (Character_IsLeftHanded(pObj)) {
        fAmount = -fAmount;
    }
    Quat_EulerAngles(0.0f, 0.0f, fAmount, qOff);
    SKEL_SetExtraRightShoulderRotation(pObj->pModel, qOff);
}

// ---- the hit -----------------------------------------------------------------------------------

// The ball is struck (from the downswing, a replayed swing, a tap-in or the green-watch roll). In
// the replay mode (10) the recorded random seed and the first player's recorded swing data are
// restored; otherwise a live shot runs AICore_PhantomImpartKnowledge and REPLAY_Save, a replayed one
// REPLAY_Play. Then the face vector (the first launch block), the mis-hit angle (zero for a CPU or
// a perfect shot), the power (SW_vCalculateShotPower) and forgiveness; a putt from under 2.0
// (targetDistance) goes dead straight. The second launch block follows, and the aim (the player's aim
// plus the face vector's angle plus the mis-hit angle, wrapped to -pi..pi) goes with the club, shot
// kind, power and trajectory to Physics_ShotImpact.
void SW_vImpact(int nPlayer) {
    Player* p;
    Ball*   pBall;
    int     nClub, nStance, nKind;
    f32     fAim;

    p = &gPlayers[nPlayer];
    if (GM_GetModeType() == GM_Replay_mode) {
        Misc_SetSeedFunc(RANDOM_GAME, gReplayData.nSeed);
        Mem_cpy(&gPlayers[0].swing, &gReplayData.player.swing, sizeof(gPlayers[0].swing));
    } else if (gSession.bReplay == 0) {
        AICore_PhantomImpartKnowledge(nPlayer);
        REPLAY_Save(nPlayer);
    } else {
        REPLAY_Play(nPlayer);
    }
    nClub      = p->club;
    nStance = p->stance;
    nKind       = p->type;
    pBall       = &p->ball;
    SW_vGetClubDirection(nPlayer, gPlayers[nPlayer].clubDirection);
    if (PLR_IsAIPlayer(nPlayer) || gPlayers[nPlayer].perfect) {
        gPlayers[nPlayer].swing.fMishitAngle = 0.0f;
    } else {
        gPlayers[nPlayer].swing.fMishitAngle = SW_vCalculateMishitAngle(nPlayer);
    }
    gPlayers[nPlayer].swing.fShotPower = SW_vCalculateShotPower(nPlayer);
    SW_vAdjustMishitFromAttribute(nPlayer);
    if (gPlayers[nPlayer].type == SHOT_TYPE_PUTT_e && gPlayers[nPlayer].targetDistance < 2.0f) {
        gPlayers[nPlayer].clubDirection[0] = 0.0f;
        gPlayers[nPlayer].clubDirection[1] = 0.0f;
        gPlayers[nPlayer].clubDirection[2] = 1.0f;
        gPlayers[nPlayer].clubDirection[3] = 0.0f;
    }
    SW_vGetStrokeDirection(nPlayer, gPlayers[nPlayer].strokeDirection);
    gPlayers[nPlayer].swing.fHookSlice = gPlayers[nPlayer].clubDirection[0];
    if (PLR_IsOnlinePlayer(nPlayer)) {
        SW_vImpactForOnline(nPlayer);
        nStance = p->stance;
        nClub       = p->club;
        nKind       = p->type;
    }
    if (0.0f == gPlayers[nPlayer].clubDirection[2]) {
        fAim = p->direction + gPlayers[nPlayer].swing.fMishitAngle;
    } else {
        fAim = p->direction
               + Math_Atan(gPlayers[nPlayer].clubDirection[0] / gPlayers[nPlayer].clubDirection[2])
               + gPlayers[nPlayer].swing.fMishitAngle;
    }
    while (fAim < -PI) {
        fAim += 2 * PI;
    }
    while (fAim > PI) {
        fAim -= 2 * PI;
    }
    Physics_ShotImpact(pBall, nClub, nKind, gPlayers[nPlayer].swing.fShotPower, fAim, nStance,
                gPlayers[nPlayer].clubDirection, gPlayers[nPlayer].strokeDirection);
}

// ---- the power meter -----------------------------------------------------------------------------

// Each frame of the backswing and of the hold at the top: the player's power (strength, 0..1) is the
// square root of how far along the backswing the animation is (a CPU takes it straight), snapping
// to 1 within 0.03 of the top. Holding at the top of a full backswing for over 0.05 s costs (hold -
// 0.05)^2, at most 0.3, except on a putt.
static void SW_vSetSwingStrength(int nPlayer) {
    f32  fPower = gPlayers[nPlayer].pCharacterAnim->fBackswing;
    f32  fPenalty;
    if (!PLR_IsAIPlayer(nPlayer)) {
        fPower = (f32)Math_Sqrt(fPower);
    }
    if (1.0f - fPower < 0.03f) {
        fPower = 1.0f;
    }
    if (gPlayers[nPlayer].swing.fFigitTimeElapsed < 0.05f ||
        gPlayers[nPlayer].type == SHOT_TYPE_PUTT_e || 1.0f != fPower) {
        fPenalty = 0.0f;
    } else {
        fPenalty = gPlayers[nPlayer].swing.fFigitTimeElapsed - 0.05f;
        fPenalty = -(fPenalty * fPenalty);
    }
    if (fPenalty < -0.3f) {
        fPenalty = -0.3f;
    }
    gPlayers[nPlayer].strength = fPower + fPenalty;
    if (gPlayers[nPlayer].strength < 0.0f) {
        gPlayers[nPlayer].strength = 0.0f;
    }
}

// The shot's final power, for SW_vImpact. A CPU or a perfect shot takes its planned power times
// EXPERT_StrengthMultiplier (a putt that is not a tap-in gets 5% more, at least 0.1). For a human,
// fNonPowerAttribAffectedShotPower is set to the boosted power less the mis-hit angle's size; then by
// shot kind: a putt (a meter over gpSwing->fPuttFullPower counts as full) is scaled by the putt table for its
// distance, a chip (scaled by Physics_EstimateShotPower) or a pitch gets the boost, each at least
// 0.1. Any other shot takes the boost (all but a flop and the two unused kinds also
// EXPERT_StrengthMultiplier and the tee sweet spot) and then loses power to the mis-hit angle: a
// scaled part of it below a threshold, all of it above (both from gSwingAttributeTable by the
// recovery rating for those three or a ball in the rough, lies 3-4, or sand, 6-8; else by driving
// accuracy). The result is kept within 0.05..1.5, except on a tap-in.
static f32 SW_vCalculateShotPower(int nPlayer) {
    f32     fPower, fError;
    f32*    pPower;
    int     nRowScale, nRowThresh;
    int     nAttr;
    int     nKind;
    f32     fThresh, fScale;

    if (PLR_IsAIPlayer(nPlayer) || gPlayers[nPlayer].perfect) {
        fPower = gPlayers[nPlayer].strength;
        fPower *= EXPERT_StrengthMultiplier(nPlayer);
        if (gPlayers[nPlayer].type == SHOT_TYPE_PUTT_e &&
            !(gPlayers[nPlayer].replayFlags & REPLAYFLAG_TAP_IN)) {
            fPower *= 1.05f;
            if (fPower < 0.1f) {
                fPower = 0.1f;
            }
        }
        goto clamp;         // fake match: the shared clamp as a jump (without the gotos: 83.9%, not 84.9%)
    }
    fPower = gPlayers[nPlayer].strength;
    // fake match: pPower through PLAYER(), everything else through gPlayers[] (all gPlayers[]:
    // 94.2%; one Player* local: 84.9%)
    pPower = &PLAYER(nPlayer)->strength;
    fError = fabs(gPlayers[nPlayer].swing.fMishitAngle);
    gPlayers[nPlayer].swing.fNonPowerAttribAffectedShotPower =
        SW_fPowerBoostAdjustment(nPlayer, fPower) - fError;
    nKind = gPlayers[nPlayer].type;
    switch (nKind) {
    case SHOT_TYPE_PUTT_e: {
        f32 fDist = gPlayers[nPlayer].targetDistance < 1.0f ? 1.0f : gPlayers[nPlayer].targetDistance;
        if (*pPower > gpSwing->fPuttFullPower) {
            *pPower = 1.0f;
        }
        fPower = *pPower * Physics_EstimatePuttPower(fDist);
        PLR_GetStat(&gPlayers[nPlayer], ATTR_PUTTING, ATTR_TOTAL);
        if (fPower < 0.1f) {
            fPower = 0.1f;
        }
        goto clamp;         // fake match: the shared clamp as a jump (without the gotos: 83.9%, not 84.9%)
    }
    case SHOT_TYPE_CHIP_e:
    case SHOT_TYPE_PITCH_e: {
        f32 f;
        if (nKind == SHOT_TYPE_CHIP_e) {
            f = *pPower * Physics_EstimateShotPower(gPlayers[nPlayer].targetDistance, &gPlayers[nPlayer].ball,
                                                    SHOT_TYPE_CHIP_e, gPlayers[nPlayer].club);
        } else {
            f = *pPower;
        }
        fPower = SW_fPowerBoostAdjustment(nPlayer, f);
        PLR_GetStat(&gPlayers[nPlayer], ATTR_APPROACH, ATTR_TOTAL);
        if (fPower < 0.1f) {
            fPower = 0.1f;
        }
        goto clamp;         // fake match: the shared clamp as a jump (without the gotos: 83.9%, not 84.9%)
    }
    case SHOT_TYPE_FLOP_e:
    case SHOT_TYPE_UNUSED1_e:
    case SHOT_TYPE_UNUSED2_e:
        fPower     = SW_fPowerBoostAdjustment(nPlayer, *pPower);
        nRowScale  = ROW_RECOVERY_PWR + 1;
        nRowThresh = ROW_RECOVERY_PWR;
        nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_RECOVERY, ATTR_TOTAL);
        break;
    default:
        if (gPlayers[nPlayer].ball.nLie == 6 || gPlayers[nPlayer].ball.nLie == 7 ||
            gPlayers[nPlayer].ball.nLie == 8 || gPlayers[nPlayer].ball.nLie == 3 ||
            gPlayers[nPlayer].ball.nLie == 4) {
            nRowScale  = ROW_RECOVERY_PWR + 1;
            nRowThresh = ROW_RECOVERY_PWR;
            nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_RECOVERY, ATTR_TOTAL);
        } else {
            nRowScale  = ROW_DRIVING_PWR + 1;
            nRowThresh = ROW_DRIVING_PWR;
            nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_DRIVING_ACCURACY, ATTR_TOTAL);
        }
        fPower = *pPower;
        fPower *= EXPERT_StrengthMultiplier(nPlayer);
        fPower = SW_fPowerBoostAdjustment(nPlayer, fPower);
        fPower = SW_fPowerAdjustForDraw(nPlayer, fPower);
        break;
    }
    TABLE_PAIR(nRowThresh, nRowScale, nAttr, fThresh, fScale);
    if (fError < fThresh) {
        fPower = fPower - fScale * fError;
    } else {
        fPower = fPower - fError;
    }
clamp:
    if (!(gPlayers[nPlayer].replayFlags & REPLAYFLAG_TAP_IN)) {
        if (fPower > 1.5f) {
            fPower = 1.5f;
        } else if (fPower < 0.05f) {
            fPower = 0.05f;
        }
    }
    return fPower;
}

f32 SW_vGetShotPower(int nPlayer) {
    return gPlayers[nPlayer].swing.fShotPower;
}

// The clubface direction at impact (Player.clubDirection), a unit vector in pOut: x sideways, z along
// the aim line. Square (0, 0, 1) for a CPU, a perfect shot, a stick that ended level with its
// calibrated centre, or in the demo of Pebble Beach's 18th (SESSION_DEMO_STAGED). On a full shot
// the stick's angle at the top of the backswing (atan of its sideways over its vertical offset from
// the calibrated centre) is kept in fControllerSliceAngle and turned into a face angle a by
// SW_fCalculateSliceAmount: (-sin a, 0, cos a). On a putt fControllerSliceAngle is 0 and the
// sideways part is the stick's sideways offset times how far toward that edge it went times
// gPuttXScale (0.03).
static void SW_vGetClubDirection(int nPlayer, f32* pOut) {
    f32     fTopY, fTopX, fCentreX, fDY;
    f32     fAngle, fSin, fCos, fK;

    if (PLR_IsAIPlayer(nPlayer) || gPlayers[nPlayer].perfect) {
        pOut[0] = 0.0f;
        pOut[1] = 0.0f;
        pOut[2] = 1.0f;
        pOut[3] = 0.0f;
        return;
    }
    fTopX    = gPlayers[nPlayer].swing.backSwingX;
    fTopY    = gPlayers[nPlayer].swing.backSwingY;
    fCentreX = gPlayers[nPlayer].swing.iCalibrateX;
    if (0.0f == fCentreX) {
        fCentreX = 1.0f;
    }
    if (0.0f == (fDY = fTopY - (f32)gPlayers[nPlayer].swing.iCalibrateY)) {
        pOut[0] = 0.0f;
        pOut[1] = 0.0f;
        pOut[2] = 1.0f;
        pOut[3] = 0.0f;
    } else if (gPlayers[nPlayer].type != SHOT_TYPE_PUTT_e) {
        fAngle = Math_Atan((fTopX - fCentreX) / fDY);
        gPlayers[nPlayer].swing.fControllerSliceAngle = fAngle;
        fAngle = SW_fCalculateSliceAmount(&gPlayers[nPlayer].club, fAngle);
        fSin   = sinf(fAngle);
        fCos   = cosf(fAngle);
        pOut[0] = -fSin;
        pOut[1] = 0.0f;
        pOut[2] = fCos;
        pOut[3] = 0.0f;
    } else {
        gPlayers[nPlayer].swing.fControllerSliceAngle = 0.0f;
        if (fTopX > fCentreX) {
            fK = ((fTopX - fCentreX) / (255.0f - fCentreX)) * gPuttXScale[gPlayers[nPlayer].type];
        } else {
            fK = ((fCentreX - fTopX) / fCentreX) * gPuttXScale[gPlayers[nPlayer].type];
        }
        pOut[0] = fK * (fCentreX - fTopX);
        pOut[1] = 0.0f;
        pOut[2] = fDY;
        pOut[3] = 0.0f;
    }
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) {
        pOut[0] = 0.0f;
        pOut[1] = 0.0f;
        pOut[2] = 1.0f;
        pOut[3] = 0.0f;
    }
    LLMath_Normalize(pOut, pOut);
}

// The swing path direction at impact (Player.strokeDirection), which carries the shot's shape: for a
// CPU or a perfect shot the planned shape's direction (EXPERT_SetAIStrokeDirection), for a human
// straight, (0, 0, 1).
static void SW_vGetStrokeDirection(int nPlayer, f32* pOut) {
    if (PLR_IsAIPlayer(nPlayer) || gPlayers[nPlayer].perfect) {
        EXPERT_SetAIStrokeDirection(nPlayer, pOut);
    } else {
        pOut[0] = 0.0f;
        pOut[1] = 0.0f;
        pOut[2] = 1.0f;
        pOut[3] = 0.0f;
    }
}

// ---- the clubface -------------------------------------------------------------------------------

// How far the clubface turns, in radians and signed like fBackAngle, for a stick angle fBackAngle
// (radians off vertical at the top of the backswing). The angle as a fraction of a quarter turn
// goes through a three-piece linear curve, (0, 0) to (fKnot1X, fKnot1Y) to (fKnot2X, fKnot2Y) to
// (1, 1) (gpSwing), then is scaled by a quarter turn and by the club's shaping range,
// fCurveMin..fCurveMax by gClubCurve[club] / 26. pClub points at Player.club.
static f32 SW_fCalculateSliceAmount(s32* pClub, f32 fBackAngle) {
    f32 fOut;
    f32 fT;
    f32 fRange;

    fOut   = 0.0f;
    fRange = gpSwing->fCurveMin +
             ((f32)gClubCurve[*pClub] / 26.0f) * (gpSwing->fCurveMax - gpSwing->fCurveMin);
    fT     = (f32)fabs(fBackAngle / (PI / 2));
    if (fT < gpSwing->fKnot1X) {
        fOut = gpSwing->fKnot1Y * fT / gpSwing->fKnot1X;
    } else {
        fOut += gpSwing->fKnot1Y;
        if (fT < gpSwing->fKnot2X) {
            fOut += (gpSwing->fKnot2Y - gpSwing->fKnot1Y) *
                    ((fT - gpSwing->fKnot1X) / (gpSwing->fKnot2X - gpSwing->fKnot1X));
        } else {
            fOut += gpSwing->fKnot2Y - gpSwing->fKnot1Y;
            fOut += (1.0f - gpSwing->fKnot2Y) * ((fT - gpSwing->fKnot2X) / (1.0f - gpSwing->fKnot2X));
        }
    }
    fOut *= (PI / 2) * fRange;
    if (fBackAngle < 0.0f) {
        return -fOut;
    }
    return fOut;
}

// ---- the meter's miss ----------------------------------------------------------------------------

// The swing's miss in radians, added to the aim; SW_vImpact asks only for a human's shot that is
// not perfect. Back is (centre - top, 0, top - centre) from the stick's calibrated centre and its
// position at the top of the backswing, through is (through - centre, 0, centre - through) from its
// downswing sample, each normalised; the miss is the angle (atan x/z) of (0, 0, 1) + through -
// back, clamped to +-gpSwing->fMaxError, so a straight back-and-through gives about 0. Both x
// samples first get a random +-15 (the stick reads 0..255), and the x differences are scaled by
// gSwingXScale (0.03 on a putt, 0.2 otherwise).
static f32 SW_vCalculateMishitAngle(int nPlayer) {
    f32 fTopX;
    f32 fTopY;
    f32 fImpactX;
    f32 fCentreX;
    f32 fCentreY;
    f32 fImpactY;
    f32 vBack[4], vThrough[4], vDiff[4], vDir[4];
    f32 fAngle, fMax;

    fTopX    = gPlayers[nPlayer].swing.backSwingX;
    fTopY    = gPlayers[nPlayer].swing.backSwingY;
    fImpactX = gPlayers[nPlayer].swing.followThroughX;
    fImpactY = gPlayers[nPlayer].swing.followThroughY;
    fCentreX = gPlayers[nPlayer].swing.iCalibrateX;
    fCentreY = gPlayers[nPlayer].swing.iCalibrateY;

    fTopX    += Misc_RandFuncf(RANDOM_GAME) * 30.0f - 15.0f;
    fImpactX += Misc_RandFuncf(RANDOM_GAME) * 30.0f - 15.0f;
    vDir[0] = 0.0f;
    vDir[1] = 0.0f;
    vDir[2] = 1.0f;
    vDir[3] = 0.0f;
    vBack[0] = (fCentreX - fTopX) * gSwingXScale[gPlayers[nPlayer].type];
    vBack[1] = 0.0f;
    vBack[2] = fTopY - fCentreY;
    vBack[3] = 0.0f;
    vThrough[0] = (fImpactX - fCentreX) * gSwingXScale[gPlayers[nPlayer].type];
    vThrough[1] = 0.0f;
    vThrough[2] = fCentreY - fImpactY;
    vThrough[3] = 0.0f;
    if (0.0f != vThrough[0] || 0.0f != vThrough[2]) {
        LLMath_Normalize(vThrough, vThrough);
    }
    if (0.0f != vBack[0] || 0.0f != vBack[2]) {
        LLMath_Normalize(vBack, vBack);
    }
    Vec_Sub(vThrough, vBack, vDiff);
    Vec_Add(vDir, vDiff, vDir);
    if (vDir[2]) {
        fAngle = Math_Atan(vDir[0] / vDir[2]);
    } else {
        fAngle = (PI / 2) * (vDir[0] >= 0.0f ? 1.0f : -1.0f);
    }
    fMax = gpSwing->fMaxError;
    if (fAngle < -fMax) {
        fAngle = -fMax;
    } else if (fAngle > fMax) {
        fAngle = fMax;
    }
    return fAngle;
}

// fPower plus the draw bonus: a driver (club 0) off the tee (lie 0) swung with a draw (a negative
// fControllerSliceAngle) gains up to gpSwing->fTeeBonus (0.1), the most when the stick's angle as a
// fraction of a quarter turn sits midway between the curve's knots fKnot1X (0.4) and fKnot2X (0.6),
// nothing at or outside them. Any other shot gets fPower back unchanged.
static f32 SW_fPowerAdjustForDraw(int nPlayer, f32 fPower) {
    Player* p = &gPlayers[nPlayer];
    f32     fT, fHalf;
    if (p->ball.nLie == 0 && p->club == 0 && p->swing.fControllerSliceAngle < 0.0f) {
        fT = -p->swing.fControllerSliceAngle / 1.5707964f;
        if (fT > gpSwing->fKnot1X && fT < gpSwing->fKnot2X) {
            f32 fBonus;
            fHalf  = (gpSwing->fKnot2X - gpSwing->fKnot1X) / 2.0f;
            fBonus = 1.0f - (f32)fabs(fHalf - (fT - gpSwing->fKnot1X)) / fHalf;
            fBonus *= gpSwing->fTeeBonus;
            return fPower + fBonus;
        }
    }
    return fPower;
}

// ---- the power boost input --------------------------------------------------------------------

// Every backswing frame, for a human with the power boost option on: each press of the boost button
// (INPUT_POWER_BOOST) with the stick more than 93 from centre raises the boost level (iPowerBoost)
// by one, up to 8, and sends event 0x2D. A running
// fPowerBoostDieTime (1/12 s once the backswing backs down) counts down; when it runs out the level
// and the turn angles are cleared and the boost display is reset (UI_Obj_ResetBoostRings).
static void SW_vCheckForSwingBoost(int nPlayer) {
    u32  uButtons;
    int  nX, nY;
    f32  fMag;

    if (PLR_IsAIPlayer(nPlayer)) return;
    if (gSession.options.bBoostEnabled == 0) return;
    uButtons    = Input_ReadControlPad(gPlayers[nPlayer].Controller);
    nY   = SW_vGetStickY(nPlayer, SW_vGetStickInfo(nPlayer, gPlayers[nPlayer].Controller));
    nX   = SW_vGetStickX(nPlayer, SW_vGetStickInfo(nPlayer, gPlayers[nPlayer].Controller));
    fMag = (f32)Math_Sqrt((nX - INPUT_STICK_CENTER) * (nX - INPUT_STICK_CENTER) +
                          (nY - INPUT_STICK_CENTER) * (nY - INPUT_STICK_CENTER));
    if ((uButtons & Input_uiMap(INPUT_POWER_BOOST, 0)) && fMag > 93.0f) {
        if (gPlayers[nPlayer].swing.iPowerBoost < SWING_MAX_POWER_BOOST) {
            (gPlayers[nPlayer].swing.iPowerBoost)++;
            EVENT_Trigger(nPlayer, kEventID_TappaTappaTappa, 0, 0);
        }
    }
    if (gPlayers[nPlayer].swing.fPowerBoostDieTime > 0.0f) {
        gPlayers[nPlayer].swing.fPowerBoostDieTime -= gSession.fFrameTime;
        if (gPlayers[nPlayer].swing.fPowerBoostDieTime <= 0.0f) {
            gPlayers[nPlayer].swing.iPowerBoost = 0;
            gPlayers[nPlayer].swing.fTargetTurnAngle = 0.0f;
            gPlayers[nPlayer].swing.fCurrentTurnAngle = 0.0f;
            UI_Obj_ResetBoostRings(nPlayer);
        }
    }
}

// Clears the power boost level, the spin amount and the boost back-down timer, shows the boost
// display again (SW_vSetDisplayBoostUI) and resets it (UI_Obj_ResetBoostRings). Called when a shot is set up
// and when the swing starts.
void SW_vClearBoosts(int nPlayer) {
    gPlayers[nPlayer].swing.iPowerBoost = 0;
    gPlayers[nPlayer].swing.iSpinBoost = 0;
    gPlayers[nPlayer].swing.fPowerBoostDieTime   = 0.0f;
    SW_vSetDisplayBoostUI(nPlayer, 1);
    UI_Obj_ResetBoostRings(nPlayer);
}

// fPower plus the power boost: the step of the level pressed (gBoostSteps: 1, 2, 4 ... 20 for
// levels 1..8) times a scale from the POWER BOOST attribute's base value (0.005 at 0, 0.01 at 100,
// 0.011 at 110; per-player modifiers do not count). Level 0 adds nothing.
static f32 SW_fPowerBoostAdjustment(int nPlayer, f32 fPower) {
    int nLevel;
    int nBoost = PLR_GetStat(&gPlayers[nPlayer], ATTR_POWER_BOOST, ATTR_BASE);
    nLevel = gPlayers[nPlayer].swing.iPowerBoost;
    if (nLevel > 0) {
        f32 fScale = TABLE_AT(ROW_BOOST, nBoost);
        f32 fAdd   = fScale * (f32)gBoostSteps[nLevel - 1];
        fPower += fAdd;
        return fPower;
    }
    return fPower;
}

// The spin asked for: fSideSpin into *pfSide, fForwardSpin into *pfForward. In a replay both are
// first read back from the recording into the swing data (REPLAY_GetSpin).
void SW_vGetCurrentSpin(int nPlayer, f32* pfSide, f32* pfForward) {
    if (gSession.bReplay) {
        REPLAY_GetSpin(nPlayer, &gPlayers[nPlayer].swing.fForwardSpin, &gPlayers[nPlayer].swing.fSideSpin);
    }
    *pfForward = gPlayers[nPlayer].swing.fForwardSpin;
    *pfSide = gPlayers[nPlayer].swing.fSideSpin;
}

// The stick's sideways angle at the top of the backswing (fControllerSliceAngle) as a fraction of a
// quarter turn, -1..1, sign flipped for a right-handed golfer so it reads the same for either hand.
// Read by the situation scripts (SitDev) and the lessons (mode 11).
f32 SW_vGetHookSlice(int nPlayer) {
    if (Character_IsLeftHanded(gPlayers[nPlayer].pCharacterAnim)) {
        return gPlayers[nPlayer].swing.fControllerSliceAngle / 1.5707964f;
    }
    return -(gPlayers[nPlayer].swing.fControllerSliceAngle / 1.5707964f);
}

f32 SW_vGetMishitAngle(int nPlayer) {
    return gPlayers[nPlayer].swing.fMishitAngle;
}

f32 SW_vGetNonPowerAttributeAffectedShotPower(int nPlayer) {
    return gPlayers[nPlayer].swing.fNonPowerAttribAffectedShotPower;
}

// Ends the spin input for this shot (bCanSpin = 0): SW_vUpdateSpinControl takes no more stick.
// Called from the event code (EVENT_LastBounceForSpinna).
void SW_vCloseSpinWindow(int nPlayer) {
    gPlayers[nPlayer].swing.bCanSpin = 0;
}

// Spin input, every frame after impact (SW_vStatePostSwing), for a human with the spin option on.
// Each press of the spin button (INPUT_SPIN) while the window is open (bCanSpin) sends event 0x2E,
// raises the amount (iSpinBoost) by one, up to 20 for full spin, and takes the stick as the direction
// (iSpinCtrlX/Y) if either axis is outside 96..160. The first press starts the direction at x 128,
// y 255 (full y deflection), which stays until a press with the stick out of that dead zone.
static void SW_vUpdateSpinControl(int nPlayer) {
    u32     uButtons;
    int     nX, nY;
    if (PLR_IsAIPlayer(nPlayer)) return;
    if (gSession.options.bSpinEnabled == 0) return;
    uButtons    = Input_ReadControlPad(gPlayers[nPlayer].Controller);
    if (!(uButtons & Input_uiMap(INPUT_SPIN, 0))) return;
    if (gPlayers[nPlayer].swing.bCanSpin == 0) return;
    EVENT_Trigger(nPlayer, kEventID_SpinnaSpinnaSpinna, 0, 0);
    nX = SW_vGetStickX(nPlayer, SW_vGetStickInfo(nPlayer, gPlayers[nPlayer].Controller));
    nY = SW_vGetStickY(nPlayer, SW_vGetStickInfo(nPlayer, gPlayers[nPlayer].Controller));
    if (gPlayers[nPlayer].swing.iSpinBoost == 0) {
        gPlayers[nPlayer].swing.iSpinCtrlX = INPUT_STICK_CENTER;
        gPlayers[nPlayer].swing.iSpinCtrlY = 255;
    }
    if (nX < SWING_STICK_DEAD_MIN || nX > SWING_STICK_DEAD_MAX || nY < SWING_STICK_DEAD_MIN ||
        nY > SWING_STICK_DEAD_MAX) {
        gPlayers[nPlayer].swing.iSpinCtrlX = nX;
        gPlayers[nPlayer].swing.iSpinCtrlY = nY;
    }
    if (gPlayers[nPlayer].swing.iSpinBoost < 20) {
        (gPlayers[nPlayer].swing.iSpinBoost)++;
    }
}
// How much spin the SPIN attribute allows: 0.15 at 0, 0.6 at 100, 1.0 at 110.
f32 SW_GetSpinScale(s8 nSpin) {
    return TABLE_AT(ROW_SPIN, nSpin);
}

// Turns the spin input into the shot's spin: each stick axis (-1..1 from centre) times the amount
// asked for (iSpinBoost / 20) times the SPIN scale (SW_GetSpinScale: 0.15 at 0, 0.6 at 100, 1.0 at
// 110) gives fSideSpin (x) and fForwardSpin (y, sign flipped). No input gives no spin; a replay
// keeps the recorded spin.
static void SW_vCalculateSpinFactor(int nPlayer) {
    SW_sSwingData* pSw = &gPlayers[nPlayer].swing;
    f32        fInv = 1.0f / 128.0f;
    s8         nSpin;
    f32        fScale;
    if (gSession.bReplay) return;
    if (pSw->iSpinBoost == 0) {
        pSw->fForwardSpin = 0.0f;
        pSw->fSideSpin = 0.0f;
        return;
    }
    nSpin       = PLR_GetStat(&gPlayers[nPlayer], ATTR_SPIN, ATTR_TOTAL);
    {
        f32 fX = (f32)(pSw->iSpinCtrlX - INPUT_STICK_CENTER) * fInv;
        f32 fY = (f32)(pSw->iSpinCtrlY - INPUT_STICK_CENTER) * fInv;
        pSw->fSideSpin = fX * (f32)pSw->iSpinBoost / 20.0f;
        pSw->fForwardSpin = fY * (f32)pSw->iSpinBoost / 20.0f;
    }
    fScale = SW_GetSpinScale(nSpin);
    pSw->fSideSpin *= fScale;
    pSw->fForwardSpin *= fScale;
    pSw->fForwardSpin *= -1.0f;
}

// Shrinks a human's miss (fMishitAngle) by the governing attribute: when the miss is smaller than
// the attribute's threshold it is multiplied by its scale (at 100, a drive's misses under 0.415
// become 82% smaller). RECOVERY in sand, high rough and rough (lies 3, 4, 6..8) and for shot kinds
// 5..7, PUTTING on a putt, APPROACH on a chip or pitch, otherwise DRIVING ACCURACY for clubs 0..8
// and BALL STRIKING (three rows by club) for the rest. A putt from under 2 units loses its miss
// entirely. CPU and perfect shots are left alone.
static void SW_vAdjustMishitFromAttribute(int nPlayer) {
    if (PLR_IsAIPlayer(nPlayer)) return;
    if (gPlayers[nPlayer].perfect) return;
    {
    f32  fError = gPlayers[nPlayer].swing.fMishitAngle;
    int  nRowScale, nRowThresh;
    int  nAttr;
    f32  fThresh, fScale;

    if (gPlayers[nPlayer].ball.nLie == 6 || gPlayers[nPlayer].ball.nLie == 7 ||
        gPlayers[nPlayer].ball.nLie == 8 || gPlayers[nPlayer].ball.nLie == 3 ||
        gPlayers[nPlayer].ball.nLie == 4) {
        nRowScale  = ROW_RECOVERY + 1;
        nRowThresh = ROW_RECOVERY;
        nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_RECOVERY, ATTR_TOTAL);
    } else {
        switch (gPlayers[nPlayer].type) {
        case SHOT_TYPE_PUTT_e:
            nRowScale  = ROW_PUTTING + 1;
            nRowThresh = ROW_PUTTING;
            nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_PUTTING, ATTR_TOTAL);
            if (gPlayers[nPlayer].targetDistance < 2.0f) {
                gPlayers[nPlayer].swing.fMishitAngle = 0.0f;
                return;
            }
            break;
        case SHOT_TYPE_CHIP_e:
            nRowScale  = ROW_APPROACH_B + 1;
            nRowThresh = ROW_APPROACH_B;
            nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_APPROACH, ATTR_TOTAL);
            break;
        case SHOT_TYPE_PITCH_e:
            nRowScale  = ROW_APPROACH_A + 1;
            nRowThresh = ROW_APPROACH_A;
            nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_APPROACH, ATTR_TOTAL);
            break;
        case SHOT_TYPE_FLOP_e:
        case SHOT_TYPE_UNUSED1_e:
        case SHOT_TYPE_UNUSED2_e:
            nRowScale  = ROW_RECOVERY + 1;
            nRowThresh = ROW_RECOVERY;
            nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_RECOVERY, ATTR_TOTAL);
            break;
        default:
            switch (gPlayers[nPlayer].club) {
            case 0: case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8:
                nRowScale  = ROW_DRIVING + 1;
                nRowThresh = ROW_DRIVING;
                nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_DRIVING_ACCURACY, ATTR_TOTAL);
                break;
            case 9: case 10: case 11: case 12:
                nRowScale  = ROW_STRIKING_A + 1;
                nRowThresh = ROW_STRIKING_A;
                nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_BALL_STRIKING, ATTR_TOTAL);
                break;
            case 13: case 14: case 15: case 16:
                nRowScale  = ROW_STRIKING_B + 1;
                nRowThresh = ROW_STRIKING_B;
                nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_BALL_STRIKING, ATTR_TOTAL);
                break;
            case 17: case 18: case 19: case 20: case 21: case 22: case 23: case 24:
                nRowScale  = ROW_STRIKING_C + 1;
                nRowThresh = ROW_STRIKING_C;
                nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_BALL_STRIKING, ATTR_TOTAL);
                break;
            default:
                nRowScale  = ROW_STRIKING_C + 1;
                nRowThresh = ROW_STRIKING_C;
                nAttr      = PLR_GetStat(&gPlayers[nPlayer], ATTR_BALL_STRIKING, ATTR_TOTAL);
                break;
            }
            break;
        }
    }
    TABLE_PAIR(nRowThresh, nRowScale, nAttr, fThresh, fScale);
    if (fabs(fError) < fThresh) {
        fError *= fScale;
    }
    gPlayers[nPlayer].swing.fMishitAngle = fError;
    }
}

// Rumbles the pad for a miss: iVibrateCount = |fMishitAngle| times a rate from the shot's attribute
// (135 frames per radian at 0, 35 at 100, 30 at 110; PUTTING on a putt, APPROACH on a chip or
// pitch, RECOVERY for a flop or an unused kind, BALL STRIKING otherwise), at most 30; any at all
// starts the buzz and the wave (0xFF) and sets bVibrating. Called from the downswing
// (SW_vStateDownSwing).
static void SW_vAdjustVibrationFromAttribute(int nPlayer) {
    int nPad = gPlayers[nPlayer].Controller;
    int nAttr;
    f32 fScale;
    switch (gPlayers[nPlayer].type) {
    case SHOT_TYPE_PUTT_e:
        nAttr = PLR_GetStat(&gPlayers[nPlayer], ATTR_PUTTING, ATTR_TOTAL);
        break;
    case SHOT_TYPE_CHIP_e:
    case SHOT_TYPE_PITCH_e:
        nAttr = PLR_GetStat(&gPlayers[nPlayer], ATTR_APPROACH, ATTR_TOTAL);
        break;
    case SHOT_TYPE_FLOP_e:
    case SHOT_TYPE_UNUSED1_e:
    case SHOT_TYPE_UNUSED2_e:
        nAttr = PLR_GetStat(&gPlayers[nPlayer], ATTR_RECOVERY, ATTR_TOTAL);
        break;
    default:
        nAttr = PLR_GetStat(&gPlayers[nPlayer], ATTR_BALL_STRIKING, ATTR_TOTAL);
        break;
    }
    fScale = TABLE_AT(ROW_RUMBLE, nAttr);
    gPlayers[nPlayer].swing.iVibrateCount = (int)(fScale * fabs(gPlayers[nPlayer].swing.fMishitAngle));
    if (gPlayers[nPlayer].swing.iVibrateCount > 30) {
        gPlayers[nPlayer].swing.iVibrateCount = 30;
    }
    if (gPlayers[nPlayer].swing.iVibrateCount > 0) {
        gPlayers[nPlayer].swing.bVibrating = 1;
        Input_vVibrateBuzz(nPad, 1);
        Input_vVibrateWave(nPad, 0xFF);
    }
}

int SW_fGetBoostMagnitude(int nPlayer) {
    return gPlayers[nPlayer].swing.iPowerBoost;
}

int SW_fGetSpinMagnitude(int nPlayer) {
    return gPlayers[nPlayer].swing.iSpinBoost;
}

// The time a tag of the character's clip comes, by its id.
// Read by the swing, the cameras and the golfer states.
f32 Character_GetTagTime(Character* pChar, u64 tag) {
    return pChar->aTags[(int)tag].fTime;
}

// Sets Character.fUnread1 (nothing without a character). Its only caller, the backswing
// (SW_vStateBackSwing), sets it to 1.4 x Character_GetBackswing at the top of the swing;
// Character_Create starts it at 1.0. No code reads it.
static void Character_Set162C(Character* pChar, f32 f) {
    if (pChar != NULL) {
        pChar->fUnread1 = f;
    }
}

// How far along the backswing the character is (Character.fBackswing, 0..1); 0 without a character.
static f32 Character_GetBackswing(Character* pChar) {
    if (pChar == NULL) {
        return 0.0f;
    }
    return pChar->fBackswing;
}

// Sets Character.fUnread2 (nothing without a character). Its only caller, the backswing
// (SW_vStateBackSwing), sets it to 0 at the top of the swing; Character_Create starts it at 0.5.
// No code reads it.
static void Character_Set1630(Character* pChar, f32 f) {
    if (pChar != NULL) {
        pChar->fUnread2 = f;
    }
}

// Sets Character.fUnread3 (nothing without a character). Its only caller, the backswing
// (SW_vStateBackSwing), sets it to 0 at the top of the swing; Character_Create starts it at 0.2.
// No code reads it.
static void Character_Set1634(Character* pChar, f32 f) {
    if (pChar != NULL) {
        pChar->fUnread3 = f;
    }
}

// Paired-single vector add over four floats (the fourth is carried along).
static asm void Vec_Add(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 0, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 0, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 0, 0
    blr
}

// Paired-single vector subtract over four floats: pOut = pA - pB.
static asm void Vec_Sub(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 0, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 0, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 0, 0
    blr
}

// A 4-float vector's squared length, at most FLT_MAX (__float_max).
f32 Vec4_LengthSqClamped(f32* pV) {
    f32 f = pV[0] * pV[0] + pV[1] * pV[1] + pV[2] * pV[2] + pV[3] * pV[3];
    if (f > __float_max[0]) {
        f = __float_max[0];
    }
    return f;
}

// The lesson being played in game mode 11 (gLessonNum: 1..11, 12 when all are done). The swing's
// trail and IK read it to pull a CPU demonstrator's stick hard to one side in lessons 8 and 9.
static int GM_GetCurrentLesson(void) {
    return gLessonNum;
}

// The texture of the next draw: entry pTex of bank pBank.
void RenderState_SetBankTexture(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex) {
    gRenderState.pTexBank = pBank;
    gRenderState.pTexEntry = pTex;
    gRenderState.uFlags |= DS_TEXTURE_BANK;
}

static f32 Math_Atan(f32 fTan) {
    return atan(fTan);
}

// Empty. SW_vImpact calls it only for an online player and re-reads the player's club, trajectory
// and shot kind after it, so it presumably once set them.
static void SW_vImpactForOnline(int nPlayer) {
}
