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
#define SWING_NUM_TRAIL_STEPS 5    // the points added at once when the club head moves far

// Where a stick's dead zone ends, for the swing.
#define SWING_STICK_DEAD_MIN  96
#define SWING_STICK_DEAD_MAX  160

// How far sideways the stick may be and still count as let go, in the fidget.
#define SWING_STICK_LET_GO_MIN  64
#define SWING_STICK_LET_GO_MAX  192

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
static void  SW_vGetClubDirection(int PlayerID, f32* vec);
static f32   SW_vCalculateMishitAngle(int PlayerID);
static void  SW_vGetStrokeDirection(int PlayerID, f32* vec);
static f32   Math_Atan(f32 fTan);                     // atanf
static void  SW_vImpactForOnline(int nPlayer);
static void  Vec_Sub(f32* pA, f32* pB, f32* pOut);      // a - b
static void  Vec_Add(f32* pA, f32* pB, f32* pOut);      // a + b
static void  SW_vUIInit(int PlayerID);
static Controller_StickInfo* SW_vGetStickInfo(int PlayerID, int joyPad);
static int   SW_vGetStickX(int PlayerID, Controller_StickInfo* info);
static int   SW_vGetStickY(int PlayerID, Controller_StickInfo* info);
static f32   SW_vGetControllerTopOfSwing(SW_sSwingData* pSwingInfo);
static f32   SW_vGetControllerStartOfSwing(SW_sSwingData* pSwingInfo);
static void  SW_vSetSwingStrength(int PlayerID);
static void  SW_vCheckForSwingBoost(int nPlayer);
static void  SW_vUIAdjustClub(Character* pCharacter, SW_sSwingData* pSwingInfo, int offsetX);
static int   GM_GetCurrentLesson(void);
static void  SW_vStateInitBackSwingFigit(int PlayerID);
static f32   SW_vCalculateShotPower(int PlayerID);
static f32   SW_fCalculateSliceAmount(s32* pClub, f32 fAngle);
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
static u8    SW_vStateThroughSwing(int PlayerID);
static u8    SW_vStatePostSwing(int PlayerID);
static u8    SW_vStateCancelSwing(int PlayerID);

// The swing module's data; always reached through gpSwing.
SW_sSwingMgr gSwingMgr;

// By club, how far its clubface can turn: 0 is gpSwing->fCurveMin, and CLUB_MAX_e would be fCurveMax.
const s32 gClubCurve[CLUB_MAX_e] = {
    0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 16, 16, 16, 17
};

SW_sSwingMgr* gpSwing = &gSwingMgr;

s32 gBoostSteps[SWING_MAX_POWER_BOOST] = {1, 2, 4, 6, 9, 12, 16, 20};  // power boost per level

// What a golfer's attributes are worth in the swing, at 0, 100 and 110 (TABLE_AT and TABLE_PAIR fill in
// between), by ROW_: how big a miss is forgiven and how much of it is left, for the aim and for the power;
// then the power boost, the rumble and the spin.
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

// By shot type, how much the stick's sideways offset turns the clubface. Only the putt's is read.
f32 gPuttXScale[SHOT_TYPES_MAX_e] = {0.03f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f};

// By shot type, how much the stick's sideways travel counts in the miss.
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
        // fake match: a dead store, only changes the registers and the stack frame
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
    Character*     pCharacter = gPlayers[PlayerID].pCharacterAnim;
    SW_sSwingData* pSwingInfo = &gPlayers[PlayerID].swing;
    int            clubI = SKEL_GetBoneIDIndex(pCharacter->pModel, SKEL_BONE_CLUBHEAD);
    int            handI = SKEL_GetBoneIDIndex(pCharacter->pModel, SKEL_BONE_IGDRIVER);
    f32            curveStepFraction;
    f32            dist0;
    f32            fClubLength;
    int            j;
    int            i;

    LLMath_CopyVec(pCharacter->pModel->pMatrices[clubI][3], vCurClub);
    Vec_Sub(vCurClub, pSwingInfo->xPrevClubInfo[0].xClubPos, vMoved);
    dist0 = Math_Sqrt(Vec4_LengthSqClamped(vMoved));
    LLMath_CopyVec(vCurClub, vNewClub);
    if (dist0 > 0.3f && pSwingInfo->iNumInBlurQueue != 0) {
        clubStep[3] = 0.0f;
        handStep[3] = 0.0f;
        LLMath_CopyVec(pCharacter->pModel->pMatrices[clubI][3], club1);
        LLMath_CopyVec(pCharacter->pModel->pMatrices[handI][3], hand1);
        LLMath_CopyVec(pSwingInfo->xPrevClubInfo[0].xClubPos, club0);
        LLMath_CopyVec(pSwingInfo->xPrevClubInfo[0].xHandPos, hand0);
        Vec_Sub(hand1, hand0, vHandMove);
        Vec_Sub(club1, club0, vClubMove);
        Vec_Sub(club1, hand1, club);
        fClubLength = Math_Sqrt(Vec4_LengthSqClamped(club));
        for (i = 1; i <= SWING_NUM_TRAIL_STEPS; i++) {
            curveStepFraction = (f32)i / (f32)SWING_NUM_TRAIL_STEPS;
            Vec3_Scale(curveStepFraction, vClubMove, clubStep);
            Vec3_Scale(curveStepFraction, vHandMove, handStep);
            Vec_Add(clubStep, club0, clubStep);
            Vec_Add(handStep, hand0, handStep);
            Vec_Sub(clubStep, handStep, club);
            if (club[0] != 0.0f || club[1] != 0.0f || club[2] != 0.0f || club[3] != 0.0f) {
                club[3] = 0.0f;
                LLMath_Normalize(club, club);
            }
            Vec3_Scale(fClubLength, club, club);
            Vec_Add(club, handStep, club);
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
        LLMath_CopyVec(pCharacter->pModel->pMatrices[handI][3], pSwingInfo->xPrevClubInfo[0].xHandPos);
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
    Character*     pCharacter = gPlayers[PlayerID].pCharacterAnim;
    int            aSW_SKEL_CLUBHEAD_INDEX = SKEL_GetBoneIDIndex(pCharacter->pModel, SKEL_BONE_CLUBHEAD);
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
        LLMath_CopyVec(pCharacter->pModel->pMatrices[aSW_SKEL_CLUBHEAD_INDEX][3], xHeadPosOld);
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
    Character*      pCharacter;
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
    handI      = SKEL_GetBoneIDIndex(pCharacter->pModel, SKEL_BONE_IGDRIVER);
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
        LLMath_CopyVec(pCharacter->pModel->pMatrices[handI][3], hand);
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
static void SW_vUIAdjustClub(Character* pCharacter, SW_sSwingData* pSwingInfo, int offsetX) {
    f32  fScale = 0.0f;
    f32  ds;
    f32  abs_ds;
    Quat qOff;

    SKEL_GetBoneIDSwapIfLefty(pCharacter->pModel, SKEL_BONE_LSHLD);
    SKEL_GetBoneIDSwapIfLefty(pCharacter->pModel, SKEL_BONE_RSHLD);
    SKEL_GetBoneIDIndex(pCharacter->pModel, SKEL_BONE_IGDRIVER);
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
    SKEL_SetExtraRightShoulderRotation(pCharacter->pModel, qOff);
}

// The club meets the ball: the stick's path becomes the clubface's turn and the miss, the miss costs power,
// the golfer's attributes forgive part of it, and the ball is launched. A CPU's shot and a lucky one never
// miss. A putt from under two yards goes where it is aimed. The replay mode first puts back the recorded
// swing and random seed, and a human's live shot is saved for its replay.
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
    if (gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e && gPlayers[PlayerID].targetDistance < 2.0f) {
        gPlayers[PlayerID].clubDirection[0] = 0.0f;
        gPlayers[PlayerID].clubDirection[1] = 0.0f;
        gPlayers[PlayerID].clubDirection[2] = 1.0f;
        gPlayers[PlayerID].clubDirection[3] = 0.0f;
    }
    SW_vGetStrokeDirection(PlayerID, gPlayers[PlayerID].strokeDirection);
    gPlayers[PlayerID].swing.fHookSlice = gPlayers[PlayerID].clubDirection[0];
    if (PLR_IsOnlinePlayer(PlayerID)) {
        SW_vImpactForOnline(PlayerID);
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
    Physics_ShotImpact(theBall, clubID, shotTypeID, gPlayers[PlayerID].swing.fShotPower, shotAngle, stanceID,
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
// recovery from rough or sand and for a flop. A chip, a pitch or a putt loses nothing for a miss. For a chip
// or a putt the swing's strength is a share of what reaches the target, and a putt takes no boost.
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
                            Physics_EstimateShotPower(gPlayers[PlayerID].targetDistance,
                                                      &gPlayers[PlayerID].ball, SHOT_TYPE_CHIP_e,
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
            eScaleAttribute  = ROW_RECOVERY_PWR + 1;
            eWindowAttribute = ROW_RECOVERY_PWR;
            iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_RECOVERY, ATTR_TOTAL);
            break;
        default:
            if (gPlayers[PlayerID].ball.nLie == LIE_SAND_HIGH_e ||
                gPlayers[PlayerID].ball.nLie == LIE_SAND_MEDIUM_e ||
                gPlayers[PlayerID].ball.nLie == LIE_SAND_DEEP_e ||
                gPlayers[PlayerID].ball.nLie == LIE_ROUGH_HIGH_e ||
                gPlayers[PlayerID].ball.nLie == LIE_ROUGH_e) {
                eScaleAttribute  = ROW_RECOVERY_PWR + 1;
                eWindowAttribute = ROW_RECOVERY_PWR;
                iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_RECOVERY, ATTR_TOTAL);
            } else {
                eScaleAttribute  = ROW_DRIVING_PWR + 1;
                eWindowAttribute = ROW_DRIVING_PWR;
                iStat            = PLR_GetStat(&gPlayers[PlayerID], ATTR_DRIVING_ACCURACY, ATTR_TOTAL);
            }
            shotPower = gPlayers[PlayerID].strength;
            shotPower *= EXPERT_StrengthMultiplier(PlayerID);
            shotPower = SW_fPowerBoostAdjustment(PlayerID, shotPower);
            shotPower = SW_fPowerAdjustForDraw(PlayerID, shotPower);
            break;
        }
        TABLE_PAIR(eWindowAttribute, eScaleAttribute, iStat, fPowerWindow, fPowerScale);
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
    Vec_Sub(xThroughVec, xBackVec, xDiffVec);
    Vec_Add(vec, xDiffVec, vec);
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

// The lesson being played in game mode 11 (gCurrentLesson, a LessonNumber). The swing's
// trail and IK read it to pull a CPU demonstrator's stick hard to one side in the hook and slice lessons.
static int GM_GetCurrentLesson(void) {
    return gCurrentLesson;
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
