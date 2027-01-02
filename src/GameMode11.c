// GameMode11.c: game mode 11, the lessons. One player works through eleven lessons (gCurrentLesson) on hole
// 14 of Spyglass Hill. In each the CPU demonstrates a shot, then the player tries it, with the coach's lines
// and swing hints, until a try passes.

#include "golfer.h"
#include "game.h"
#include "breakline.h"
#include "dynobj.h"
#include "greengrid.h"
#include "engine.h"
#include "game/save.h"
#include "core/gameaudio.h"

// A lesson's shot: where the ball is placed, and what the shot is.
typedef struct Lesson {
    f32 vPos[4];                // 0x00  (-1, -1, -1): the tee
    s32 nShotKind;              // 0x10  SHOT_TYPES_MAX_e: any
    s32 nClub;                  // 0x14  CLUB_MAX_e: any
    s32 nShape;                 // 0x18  AI_SHOT_SHAPE_MAX: any
} Lesson;
LAYOUT_ASSERT(Lesson, 0x1C);

// The steps of a lesson (gLessonStep), run by Lessons_Update.
typedef enum LessonStep {
    LESSONSTEP_WAIT_FOR_BUTTON = 0,     // } until a button, the end of the coach's line or the end of a
    LESSONSTEP_WAIT_FOR_LINE = 1,       // } fade-out: then gLessonNextStep. Nothing starts the first
    LESSONSTEP_START_LESSONS = 2,
    LESSONSTEP_OPENING = 3,
    LESSONSTEP_SETUP_DEMO = 4,          // the CPU's demonstration, once the flyover is over
    LESSONSTEP_DEMO = 5,
    LESSONSTEP_START_TRY = 6,           // the lesson's first try
    LESSONSTEP_TRY = 7,
    LESSONSTEP_TRY_MISSED = 8,          // } a try failed (Lessons_JudgeShot): the coach says why and the
    LESSONSTEP_TRY_SHORT = 9,           // } next one starts
    LESSONSTEP_TRY_FAULT = 10,          // }
    LESSONSTEP_TRY_SEVERAL = 11,        // } more than one of the three
    LESSONSTEP_TRY_PASSED = 12,
    LESSONSTEP_QUIT = 13,
    LESSONSTEP_CONTINUE = 14,           // the player goes on after the putting lesson
    LESSONSTEP_NEXT_LESSON = 15,
    LESSONSTEP_DEMO_DONE = 16,
    LESSONSTEP_ASK_CONTINUE = 17,       // the question whether to go on is up
    LESSONSTEP_WAIT_FOR_FADE = 18,      // (see the first two)
    LESSONSTEP_BREAK = 19               // after the putting lesson and the last one
} LessonStep;

// The swing hints (Lessons_ShowSwingHint). The hook and slice lessons have their own, the others share
// the straight pair.
typedef enum LessonSwingHint {
    LESSONSWINGHINT_NONE = 0,
    LESSONSWINGHINT_DOWNSWING_SLICE = 1,
    LESSONSWINGHINT_DOWNSWING_STRAIGHT = 2,
    LESSONSWINGHINT_DOWNSWING_HOOK = 3,
    LESSONSWINGHINT_BACKSWING_HOOK = 4,
    LESSONSWINGHINT_BACKSWING_STRAIGHT = 5,
    LESSONSWINGHINT_BACKSWING_SLICE = 6
} LessonSwingHint;

// The part of the swing the hints are for (Lessons_SetHintPhase).
typedef enum LessonHintPhase {
    LESSONHINTPHASE_NONE = 0,
    LESSONHINTPHASE_BACKSWING = 1,
    LESSONHINTPHASE_DOWNSWING = 2,
    LESSONHINTPHASE_SPIN = 3            // the ball's flight in the spin lesson
} LessonHintPhase;

// A row of gLessonLines: where each group of lines starts, and the size of the groups of several.
#define LESSONLINES_OPENING         0
#define LESSONLINES_BEFORE_DEMO     1
#define LESSONLINES_AFTER_DEMO      2
#define LESSONLINES_MISSED          3
#define LESSONLINES_NUM_MISSED      5
#define LESSONLINES_FAULT           8
#define LESSONLINES_NUM_FAULT       3
#define LESSONLINES_SHORT           11
#define LESSONLINES_NUM_SHORT       2
#define LESSONLINES_SEVERAL         13
#define LESSONLINES_NUM_SEVERAL     2
#define LESSONLINES_ROW_SIZE        16

#define LESSONS_NUM_CYCLED_ITEMS    4   // HUD items 4..7, lit in turn in the chip and putting lessons

// Frames until the swing hint changes between the backswing's and the downswing's.
#define LESSONS_HINT_SWAP_FRAMES    59
#define LESSONS_ALL_ITEMS_FRAMES    389 // the four items are lit together for so long, then
#define LESSONS_ONE_ITEM_FRAMES     83  // one at a time

// Each lesson's pre-shot clip by lesson number (no lesson has row 0): for the player's tries and for the
// CPU's demonstration. Only the chip lesson's differ.
static char* gLessonTryAnims[LESSON_ALL_DONE] = {
    "tdlpre01", "tdlpre04", "gdlpre03", "gdlpre53", "g3lpre02", "g3lpre01",
    "g3lpre03", "gplpre51", "tdlpre04", "tdlpre05", "tdlpre04", "g3lpre04",
};
static char* gLessonDemoAnims[LESSON_ALL_DONE] = {
    "tdlpre01", "tdlpre04", "gdlpre03", "gdlpre53", "g3lpre02", "g3lpre01",
    "g3lpre02", "gplpre51", "tdlpre04", "tdlpre05", "tdlpre04", "g3lpre04",
};

// The lessons, from LESSON_TEE_SHOT on.
static Lesson gLessons[LESSON_ALL_DONE - 1] = {
    {{-1.0f, -1.0f, -1.0f, 1.0f}, SHOT_TYPES_MAX_e, CLUB_MAX_e, AI_SHOT_SHAPE_MAX},
    {{-372.0f, 0.0f, 324.0f, 1.0f}, SHOT_TYPE_PITCH_e, CLUB_MAX_e, AI_SHOT_SHAPE_MAX},
    {{-406.9f, 0.0f, 312.5f, 1.0f}, SHOT_TYPE_FLOP_e, CLUB_MAX_e, AI_SHOT_SHAPE_MAX},
    {{-296.5f, 0.0f, 281.5f, 1.0f}, SHOT_TYPE_PUNCH_e, CLUB_5IRON_e, AI_SHOT_SHAPE_MAX},
    {{-344.0f, 0.0f, 303.0f, 1.0f}, SHOT_TYPE_DRIVE_e, CLUB_LOBWEDGE_e, AI_SHOT_SHAPE_MAX},
    {{-407.0f, 0.0f, 340.0f, 1.0f}, SHOT_TYPE_CHIP_e, CLUB_SANDWEDGE_e, AI_SHOT_SHAPE_MAX},
    {{-398.0f, 0.0f, 330.0f, 1.0f}, SHOT_TYPES_MAX_e, CLUB_MAX_e, AI_SHOT_SHAPE_MAX},
    {{-1.0f, -1.0f, -1.0f, 1.0f}, SHOT_TYPES_MAX_e, CLUB_MAX_e, AI_SHOT_SHAPE_HOOK},
    {{-1.0f, -1.0f, -1.0f, 1.0f}, SHOT_TYPES_MAX_e, CLUB_MAX_e, AI_SHOT_SHAPE_SLICE},
    {{-1.0f, -1.0f, -1.0f, 1.0f}, SHOT_TYPES_MAX_e, CLUB_MAX_e, AI_SHOT_SHAPE_MAX},
    {{-407.0f, 0.0f, 340.0f, 1.0f}, SHOT_TYPES_MAX_e, CLUB_MAX_e, AI_SHOT_SHAPE_MAX},
};

// The coach's lines, commentary line numbers (-1: none), a row per lesson in LESSONLINES_* groups. No group
// reaches a row's last entry, so the lines there never play. The rows are in an order of their own
// (Lessons_NextLesson); the last one is the closing line's.
static s16 gLessonLines[LESSON_ALL_DONE * LESSONLINES_ROW_SIZE] = {
    3, 4, 5, -1, -1, -1, -1, -1, 6, 7, 8, 9, 10, 11, 12, -1,
    -1, 13, 14, 15, 16, 17, -1, -1, 6, 7, 8, 18, 19, 20, 21, 12,
    -1, 22, 23, 24, 25, 26, -1, -1, 6, 7, 8, 18, -1, 20, 21, 12,
    -1, 0, 1, 33, 34, 35, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, 27, 28, 29, 34, 35, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, 2, -1, 33, 34, 35, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, 36, -1, 33, 34, 35, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, 39, 40, 33, 34, 35, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, 42, 43, 44, 46, 61, 62, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, 49, 50, -1, -1, -1, -1, -1, 6, 7, 8, 9, 10, 53, 54, -1,
    -1, 55, 57, 63, 59, -1, -1, -1, 58, -1, -1, -1, -1, 59, 63, 58,
    60, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

// The options the mode changes, kept to put back: gLessonSaved* and gbLessonSaved*.
static s32 gLessonSavedWeather = WEATHER_OPTION_MODE_CLEAR;
static s32 gLessonStep;                     // a LessonStep
static s32 gLessonNextStep;                 // where a waiting step goes next
static s32 gLessonLineRow;                  // where the lesson's row in gLessonLines starts
static s32 gLessonBackswingHint;            // } the lesson's two swing hints (LessonSwingHint)
static s32 gLessonDownswingHint;            // }
static s32 gLessonHintSwapTimer;
static s32 gLessonHighlightTimer;           // frames until the next of the cycled HUD items is lit
static s32 gLessonHighlight;                // which one is lit, 0..3; LESSONS_NUM_CYCLED_ITEMS: all of them
static u8  gLessonSavedCommentaryVolume;
static u8  gbLessonSavedPuttingGrid;
static u8  gbLessonSavedBoost;
static u8  gbLessonSavedSpin;
static s32 gLessonController;               // player 0's controller, kept while the CPU demonstrates
static f32 gLessonHookSlice;                // sideways angle of the stick at the top of the try's backswing,
                                            // in quarter turns: above 0 for a hook, below 0 for a slice
s32 gCurrentLesson;                         // a LessonNumber
static u8  gbLessonPauseMenuClosed;         // the next update tells the front end that the pause menu closed
static s32 gLessonText;                     // the text shown with the hints
static u8  gbLessonShowBackswingHint;       // the backswing's hint is the one showing, not the downswing's
static u8  gbLessonTryHintsSet;             // the lesson's first try has put its hints up
static u8  gbLessonSkipPending;             // Lessons_StopWaiting ends the step; nothing sets it
static s32 gLessonSavedWind;
static u32 gLessonFailedTries;              // the lesson's failed tries: picks among the coach's lines
static u8  gbLessonShowSpinHint;            // the spin lesson's hints may show after the hit: until the first
                                            // bounce
static u8  gbLessonQuitChosen;              // } the player's answer after the putting lesson
static u8  gbLessonContinueChosen;          // }
static u8  gbLessonWaitingForLine;          // the step is LESSONSTEP_WAIT_FOR_LINE
static u8  gbLessonBoostUsed;               // } in this try
static u8  gbLessonSpinUsed;                // }

static void Lessons_LoadHole(void);
static void Lessons_RestartHole(void);
static void Lessons_Reset(void);
static void Lessons_StartGamePreData(void);
static void Lessons_Shutdown(void);
static void Lessons_StopWaitingForLine(void);
static int  Lessons_PlayLine(int nGroup, int nCount);
static void Lessons_ResetShot(int nPlayer);
static void Lessons_Update(void);
static void Lessons_JudgeShot(void);
static u8   Lessons_HoleFinished(int PlayerID, u8 predict);
static u8   Lessons_GameFinished(u8 predict);
static void Lessons_EndGame(void);
static void Lessons_SetHintPhase(int nPhase);
static void Lessons_ShowSwingHint(u8 bShow, int nHint);
static void Lessons_AskContinue(void);
static void Lessons_HighlightHudItem(int nItem, int bOn);
static void Lessons_StartLine(u16 nLine, TCommentPlayMode mode);

// The mode's rules. They leave out what would disturb a lesson, and the ball's rolls are not random. The
// options the lessons need are set until the mode ends.
void Lessons_Init(void) {
    gpGame->pfnInit = Lessons_Init;
    gpGame->pfnShutdown = Lessons_Shutdown;
    gpGame->pfnHoleFinished = Lessons_HoleFinished;
    gpGame->pfnGameFinished = Lessons_GameFinished;
    gpGame->pfnLoadHole = Lessons_LoadHole;
    gpGame->pfnUpdate = Lessons_Update;
    gpGame->pfnRestartHole = Lessons_RestartHole;
    gpGame->pfnResetShot = Lessons_ResetShot;
    gpGame->pfnStartGamePreData = Lessons_StartGamePreData;
    gpGame->pfnEndGame = Lessons_EndGame;
    gpGame->bShowYardage = 0;
    gpGame->bStrokeLimit = 0;
    gpGame->bDisplayScorecard = 0;
    gpGame->bGimmesAllowed = 0;
    gpGame->bRecordShotStats = 0;
    gpGame->bRecordHoleStats = 0;
    gpGame->bRecordGameStats = 0;
    gpGame->bDoFlyBy = 0;
    gpGame->bDoMidholeFlyBy = 0;
    gpGame->bAllowCaddieTips = 0;
    gpGame->bAllowShotReset = 0;
    gpGame->bAllowGameBreakers = 0;
    gpGame->bAllowSpeedSlowButtons = 0;
    gpGame->bAllowReplays = 0;
    gpGame->bAllowSpecialSwings = 0;
    gpGame->nPreShotAnimationsMode = GM_ANIMS_ON;
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gpGame->bAIPreshotSetup = 1;
    Physics_SetNoRandomRolls(1);
    gLessonSavedCommentaryVolume = gSession.options.nCommentaryVolume;
    gbLessonSavedPuttingGrid = gSession.options.bPuttingGrid;
    gbLessonSavedBoost = gSession.options.bBoostEnabled;
    gbLessonSavedSpin = gSession.options.bSpinEnabled;
    gSession.options.nCommentaryVolume = 4;
    gSession.options.bPuttingGrid = 0;
    gSession.options.bBoostEnabled = 1;
    gSession.options.bSpinEnabled = 1;
    Misc_SetSeedFunc(RANDOM_GAME, 69);
}

static void Lessons_LoadHole(void) {
    Lessons_Reset();
}

static void Lessons_RestartHole(void) {
    Lessons_Reset();
}

// Back to the first lesson, and the hole's flyover starts.
static void Lessons_Reset(void) {
    gLessonStep = LESSONSTEP_START_LESSONS;
    gCurrentLesson = LESSON_TEE_SHOT;
    gLessonLineRow = 0;
    GM_FlyByMode_Init();
}

// Before the round, and when the menus start the lessons (Lessons_StartFromMenu): hole 14 of Spyglass Hill
// alone, in clear and calm weather, and one player, on the CPU's controller.
static void Lessons_StartGamePreData(void) {
    GM_SetCurrentCourse(COURSE_SPYGLASS_HILL);
    GM_SelectHoleSet(GM_HOLES_NONE);
    gpGame->bHoleSelected[13] = 1;
    GM_InitializeCurrentHoleToFirstSelected();
    gSession.nTeeSet[0] = 0;
    gSession.nTeeSet[1] = 0;
    gSession.nPinSet = 0;
    gpGame->nPinSet[GM_GetCurrentHoleIndex()] = 0;
    gLessonSavedWeather = gSession.options.nWeather;
    gLessonSavedWind = gSession.options.nWind;
    gSession.options.nWeather = WEATHER_OPTION_MODE_CLEAR;
    gSession.options.nWind = WIND_CALM;
    Session_SetNumberOfPlayers(1);
    Session_SetGolfer(GOLFER_SUPERTIGER_e, 0);
    gPlayers[0].Controller = PLR_CONTROLLER_AI_e;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gbLessonContinueChosen = 0;
    gbLessonQuitChosen = 0;
}

// The mode ends: the options it changed go back.
static void Lessons_Shutdown(void) {
    gSession.options.nWeather = gLessonSavedWeather;
    gSession.options.nWind = gLessonSavedWind;
    Physics_SetNoRandomRolls(0);
    gSession.options.nCommentaryVolume = gLessonSavedCommentaryVolume;
    gSession.options.bPuttingGrid = gbLessonSavedPuttingGrid;
    gSession.options.bBoostEnabled = gbLessonSavedBoost;
    gSession.options.bSpinEnabled = gbLessonSavedSpin;
}

// Whether the game mode is the lessons.
u8 Lessons_IsRunning(void) {
    return GM_GetModeType() == GM_Lessons_mode;
}

// The front end asks to go on without waiting for the coach's line to end. The line plays on.
void Lessons_StopWaiting(void) {
    if (Lessons_IsRunning()) {
        if (gbLessonSkipPending) {
            gbLessonSkipPending = 0;
            gLessonStep = gLessonNextStep;
        }
        Lessons_StopWaitingForLine();
    }
}

static void Lessons_StopWaitingForLine(void) {
    if (gbLessonWaitingForLine) {
        gbLessonWaitingForLine = 0;
        gLessonStep = gLessonNextStep;
    }
}

// On to the next lesson: its lines, its swing hints and its text. The putting grid is on for the putting,
// hook and slice lessons. After the last lesson the hints go and the closing line plays.
static void Lessons_NextLesson(void) {
    switch (++gCurrentLesson) {
    case LESSON_TEE_SHOT:
        gLessonLineRow = 0 * LESSONLINES_ROW_SIZE;
        gLessonBackswingHint = LESSONSWINGHINT_BACKSWING_STRAIGHT;
        gLessonDownswingHint = LESSONSWINGHINT_DOWNSWING_STRAIGHT;
        break;
    case LESSON_HOOK:
        gLessonLineRow = 1 * LESSONLINES_ROW_SIZE;
        gLessonBackswingHint = LESSONSWINGHINT_BACKSWING_HOOK;
        gLessonDownswingHint = LESSONSWINGHINT_DOWNSWING_HOOK;
        break;
    case LESSON_SLICE:
        gLessonLineRow = 2 * LESSONLINES_ROW_SIZE;
        gLessonBackswingHint = LESSONSWINGHINT_BACKSWING_SLICE;
        gLessonDownswingHint = LESSONSWINGHINT_DOWNSWING_SLICE;
        break;
    case LESSON_PITCH:
        gLessonLineRow = 3 * LESSONLINES_ROW_SIZE;
        gLessonBackswingHint = LESSONSWINGHINT_BACKSWING_STRAIGHT;
        gLessonDownswingHint = LESSONSWINGHINT_DOWNSWING_STRAIGHT;
        break;
    case LESSON_SHORT_SWING:
        gLessonLineRow = 4 * LESSONLINES_ROW_SIZE;
        gLessonBackswingHint = LESSONSWINGHINT_BACKSWING_STRAIGHT;
        gLessonDownswingHint = LESSONSWINGHINT_DOWNSWING_STRAIGHT;
        break;
    case LESSON_CHIP:
        gLessonLineRow = 5 * LESSONLINES_ROW_SIZE;
        gLessonBackswingHint = LESSONSWINGHINT_BACKSWING_STRAIGHT;
        gLessonDownswingHint = LESSONSWINGHINT_DOWNSWING_STRAIGHT;
        break;
    case LESSON_FLOP:
        gLessonLineRow = 6 * LESSONLINES_ROW_SIZE;
        gLessonBackswingHint = LESSONSWINGHINT_BACKSWING_STRAIGHT;
        gLessonDownswingHint = LESSONSWINGHINT_DOWNSWING_STRAIGHT;
        break;
    case LESSON_PUNCH:
        gLessonLineRow = 7 * LESSONLINES_ROW_SIZE;
        gLessonBackswingHint = LESSONSWINGHINT_BACKSWING_STRAIGHT;
        gLessonDownswingHint = LESSONSWINGHINT_DOWNSWING_STRAIGHT;
        break;
    case LESSON_PUTT:
        gSession.options.bPuttingGrid = 1;
        gLessonLineRow = 8 * LESSONLINES_ROW_SIZE;
        gLessonBackswingHint = LESSONSWINGHINT_BACKSWING_STRAIGHT;
        gLessonDownswingHint = LESSONSWINGHINT_DOWNSWING_STRAIGHT;
        break;
    case LESSON_POWER_BOOST:
        gSession.options.bPuttingGrid = 0;
        gLessonLineRow = 9 * LESSONLINES_ROW_SIZE;
        gLessonBackswingHint = LESSONSWINGHINT_BACKSWING_STRAIGHT;
        gLessonDownswingHint = LESSONSWINGHINT_DOWNSWING_STRAIGHT;
        break;
    case LESSON_SPIN:
        gLessonLineRow = 10 * LESSONLINES_ROW_SIZE;
        gLessonBackswingHint = LESSONSWINGHINT_BACKSWING_STRAIGHT;
        gLessonDownswingHint = LESSONSWINGHINT_DOWNSWING_STRAIGHT;
        gbLessonShowSpinHint = 1;
        break;
    case LESSON_ALL_DONE:
        gLessonLineRow = 11 * LESSONLINES_ROW_SIZE;
        Lessons_ShowSwingHint(0, LESSONSWINGHINT_NONE);
        GUI_ShowLessonText(LESSON_TEXT_NONE);
        Lessons_SetHintPhase(LESSONHINTPHASE_NONE);
        Lessons_PlayLine(LESSONLINES_OPENING, 1);
        break;
    }
    gLessonText = gCurrentLesson - 1;
}

// Puts player 0's ball at the lesson's spot, on the ground there, and the player in the CPU's hands for the
// demonstration. A human's controller is kept, for Lessons_StartTry to give back.
static void Lessons_PlaceBall(void) {
    int nLesson = gCurrentLesson - 1;
    f32 fHeight;
    TGD_TerrainInfo* pCourse;
    if (-1.0f == gLessons[nLesson].vPos[0] && -1.0f == gLessons[nLesson].vPos[1] &&
        -1.0f == gLessons[nLesson].vPos[2]) {
        pCourse = Ter_GetTGD();
        LLMath_CopyVec(&pCourse->tee[gSession.nTeeSet[0]].x, gPlayers[0].Pos);
    } else {
        fHeight = CamScript_GuessBestPlayableHeight(gLessons[nLesson].vPos, NULL);
        if (TER_NO_GROUND != fHeight) {
            gLessons[nLesson].vPos[1] = fHeight;
        }
        LLMath_CopyVec(gLessons[nLesson].vPos, gPlayers[0].Pos);
    }
    LLMath_CopyVec(gPlayers[0].Pos, gPlayers[0].PreShotBallPos);
    LLMath_CopyVec(gPlayers[0].Pos, gPlayers[0].ball.location);
    Physics_InitBall(&gPlayers[0].ball, gPlayers[0].Pos, 0);
    if (gCurrentLesson != LESSON_TEE_SHOT || gCurrentLesson != LESSON_HOOK ||
        gCurrentLesson != LESSON_SLICE || gCurrentLesson != LESSON_SPIN) {
        Physics_DropBall(&gPlayers[0].ball, gPlayers[0].Pos);
    }
    gPlayers[0].modStats[ATTR_POWER] = 0;
    gPlayers[0].modStats[ATTR_IQ] = 0;
    gPlayers[0].modStats[ATTR_AGGRESSION] = 0;
    gPlayers[0].modStats[ATTR_BALL_STRIKING] = 0;
    gPlayers[0].modStats[ATTR_APPROACH] = 0;
    gPlayers[0].modStats[ATTR_PUTTING] = 0;
    gPlayers[0].modStats[ATTR_RECOVERY] = 0;
    gPlayers[0].modStats[ATTR_LUCK] = 0;
    gPlayers[0].swing.state = SW_IDLE_SWING;
    if (gPlayers[0].Controller != PLR_CONTROLLER_AI_e) {
        gLessonController = gPlayers[0].Controller;
    }
    gPlayers[0].Controller = PLR_CONTROLLER_AI_e;
}

// The lesson's shot shape; AI_SHOT_SHAPE_MAX (any) in the other modes. nPlayer is unused.
int Lessons_GetShape(int nPlayer) {
    int nLesson = gCurrentLesson - 1;
    if (GM_GetModeType() != GM_Lessons_mode) {
        return AI_SHOT_SHAPE_MAX;
    }
    return gLessons[nLesson].nShape;
}

// The lesson's club; CLUB_MAX_e (any) in the other modes. nPlayer is unused.
int Lessons_GetClub(int nPlayer) {
    int nLesson = gCurrentLesson - 1;
    if (GM_GetModeType() != GM_Lessons_mode) {
        return CLUB_MAX_e;
    }
    return gLessons[nLesson].nClub;
}

// The lesson's shot kind; SHOT_TYPES_MAX_e (any) in the other modes.
int Lessons_GetShotKind(void) {
    int nLesson = gCurrentLesson - 1;
    if (GM_GetModeType() != GM_Lessons_mode) {
        return SHOT_TYPES_MAX_e;
    }
    return gLessons[nLesson].nShotKind;
}

// Plays one of the coach's lines for the lesson: of the nCount entries from nGroup (LESSONLINES_*) on in its
// row, the one the failed tries have come round to, or the next that is not empty. Returns 0 when all are
// empty. Two of the lines for a missed putt come with a text of their own.
static int Lessons_PlayLine(int nGroup, int nCount) {
    s16* pLines = &gLessonLines[gLessonLineRow] + nGroup;
    u32 nLine = gLessonFailedTries % nCount;
    int nTried = 0;
    while (pLines[nLine] == -1 && nTried < nCount) {
        nLine = (nLine + 1) % nCount;
        nTried++;
    }
    if (pLines[nLine] != -1) {
        Lessons_StartLine(pLines[nLine], COMMENT_PLAY_NEXT);
        if (nGroup == LESSONLINES_MISSED && gCurrentLesson == LESSON_PUTT) {
            if (nLine == 0) {
                gLessonText = 12;
            } else if (nLine == 2) {
                gLessonText = 11;
            } else {
                gLessonText = LESSON_PUTT - 1;
            }
        }
    }
    return !(pLines[nLine] == -1);
}

// The name of the lesson's pre-shot clip (char_state.c), the player's or the demonstration's; NULL when
// gCurrentLesson is no lesson.
char* Lessons_GetAnimName(void) {
    if (gCurrentLesson > LESSON_NONE && gCurrentLesson < LESSON_ALL_DONE) {
        if (gLessonStep >= LESSONSTEP_START_TRY) {
            return gLessonTryAnims[gCurrentLesson];
        }
        return gLessonDemoAnims[gCurrentLesson];
    }
    return NULL;
}

// The player's try starts: the ball is back at the lesson's spot and player 0 has the controller again.
static void Lessons_StartTry(void) {
    Lessons_ShowSwingHint(0, LESSONSWINGHINT_NONE);
    GUI_ShowLessonText(LESSON_TEXT_NONE);
    Lessons_SetHintPhase(LESSONHINTPHASE_NONE);
    Lessons_PlaceBall();
    gPlayers[0].Controller = gLessonController;
    GOLFERSTATE_Switch(GS_PRE_SHOT, 0);
    if (gLessonStep == LESSONSTEP_TRY_MISSED || gLessonStep == LESSONSTEP_TRY_SHORT ||
        gLessonStep == LESSONSTEP_TRY_FAULT || gLessonStep == LESSONSTEP_TRY_SEVERAL) {
        CharacterState_ResetSKAState(gPlayers[0].pCharacterAnim);
    }
    if (gCurrentLesson == LESSON_PUTT) {
        AI_DefaultTarget(0);
        AIBrain_SetupShot(0, 1);
        BreakLine_Reset(gPlayers[0].viewControllerID[0]);
        GR_ResetGreenGrid(gPlayers[0].viewControllerID[0]);
        Character_AlignShotWithTarget(0, 1, 1);
        CharacterState_ResetSKAState(gPlayers[0].pCharacterAnim);
        SW_vInitSwing(0);
        if (gLessonStep != LESSONSTEP_TRY_MISSED && gLessonStep != LESSONSTEP_TRY_SHORT &&
            gLessonStep != LESSONSTEP_TRY_FAULT && gLessonStep != LESSONSTEP_TRY_SEVERAL) {
            CharacterState_SetSKAState(gPlayers[0].pCharacterAnim, CHARANIM_PRESHOT);
        }
    }
    gbLessonSpinUsed = 0;
    gbLessonBoostUsed = 0;
    gLessonStep = LESSONSTEP_TRY;
    DynObj_ShotDivotHoleHide(NULL, 0);
    DynObj_DivotHide(NULL, 0);
}

// The player asks for the shot to be planned again (INPUT_RESET_SHOT; the usual re-plan is off in the
// lessons, bAllowShotReset): player 0's shot is aimed and set up again, but keeps its club and shot kind.
// nPlayer is unused.
static void Lessons_ResetShot(int nPlayer) {
    s32 nShotKind = gPlayers[0].type;
    s32 nClub = gPlayers[0].club;
    if (nShotKind == SHOT_TYPE_PUTT_e) {
        AI_DefaultTarget(0);
    } else {
        AI_ChooseTarget(0);
    }
    AIBrain_SetupShot(0, 1);
    gPlayers[0].type = nShotKind;
    gPlayers[0].club = nClub;
    BreakLine_Reset(gPlayers[0].viewControllerID[0]);
    GR_ResetGreenGrid(gPlayers[0].viewControllerID[0]);
    Character_AlignShotWithTarget(0, 1, 1);
    CharacterState_ResetSKAState(gPlayers[0].pCharacterAnim);
    CharacterState_SetSKAState(gPlayers[0].pCharacterAnim, CHARANIM_ADDRESS);
    GUI_UpdateShotUIData();
}

// Whether the lesson is the short swing's: the CPU then starts down well before the top (Swing.c).
u8 Lessons_IsShortBackswingLesson(void) {
    if (Lessons_IsRunning() && gCurrentLesson == LESSON_SHORT_SWING) {
        return 1;
    }
    return 0;
}

// Starts the current lesson again from its demonstration: the pause menu closed, or the front end says a
// controller is plugged in. Not once the lessons are over, while the game is still paused, or while the
// player is asked whether to go on.
void Lessons_RestartLesson(void) {
    if (!Lessons_IsRunning() || gCurrentLesson == LESSON_ALL_DONE) {
        return;
    }
    if (gSession.nPaused == 0 && gLessonStep != LESSONSTEP_ASK_CONTINUE) {
        Gaud_StopComment();
        if (gCurrentLesson == LESSON_NONE) {
            gCurrentLesson = LESSON_TEE_SHOT;
        }
        gLessonStep = LESSONSTEP_SETUP_DEMO;
        gLessonFailedTries = 0;
        gbLessonWaitingForLine = 0;
        GM_EndOfGolferTurn(0);
        GUI_ToggleTargetInfo(gPlayers[0].nUISlot, 0);
        GUI_ToggleUI(0, 0);
        Lessons_ShowSwingHint(0, LESSONSWINGHINT_NONE);
        Lessons_SetHintPhase(LESSONHINTPHASE_NONE);
        GUI_ShowLessonText(LESSON_TEXT_NONE);
    }
}

// Whether the swing reads a neutral pad instead of the player's stick (SW_vGetStickInfo): never.
u8 Lessons_UseNeutralPad(void) {
    return 0;
}

// The HUD item that gLessonHighlight stands for.
static inline int Lessons_GetCycledItem(void) {
    int nItem;
    if (gLessonHighlight == 0) {
        nItem = 4;
    } else if (gLessonHighlight == 1) {
        nItem = 5;
    } else {
        nItem = 7;
        if (gLessonHighlight == 2) {
            nItem = 6;
        }
    }
    return nItem;
}

// Every frame of the round: runs the lesson's step. In a try the hints follow the swing: before it the
// backswing's and the downswing's take turns, and in the chip and putting lessons HUD items 4..7 are lit in
// turn too, after all four together in the lesson's first try.
static void Lessons_Update(void) {
    f32 vFadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    int nView;
    if (gbLessonPauseMenuClosed) {
        GameMsg_Send(GAMEMSG_PAUSE_MENU_CLOSED);
        gbLessonPauseMenuClosed = 0;
    }
    switch (gLessonStep) {
    case LESSONSTEP_WAIT_FOR_BUTTON:
        if (Input_ReadControlPad(gPlayers[0].Controller) & Input_uiMap(INPUT_ANY, 0)) {
            gLessonStep = gLessonNextStep;
        }
        break;
    case LESSONSTEP_WAIT_FOR_LINE:
        gbLessonWaitingForLine = 1;
        if (!Gaud_GetCommentStatus()) {
            gbLessonWaitingForLine = 0;
            gLessonStep = gLessonNextStep;
            if (gLessonNextStep == LESSONSTEP_QUIT) {
                gLessonStep = LESSONSTEP_WAIT_FOR_FADE;
                gLessonNextStep = LESSONSTEP_QUIT;
                CameraController_FadeOut(ViewController_GetCameraControl(gPlayers[0].viewControllerID[0]),
                                         0.25f, vFadeColor);
            }
        }
        break;
    case LESSONSTEP_WAIT_FOR_FADE:
        if (CameraController_IsFadeOutDone(
                ViewController_GetCameraControl(gPlayers[0].viewControllerID[0]))) {
            gLessonStep = gLessonNextStep;
        }
        break;
    case LESSONSTEP_START_LESSONS:
        Gaud_InitCrowdReactionSound(2, CROWD_REACSIT_STOP_FOLLOWING);
        gCurrentLesson = LESSON_NONE;
        Lessons_NextLesson();
        Lessons_PlaceBall();
        gLessonStep = LESSONSTEP_OPENING;
        break;
    case LESSONSTEP_OPENING:
        Lessons_ShowSwingHint(0, LESSONSWINGHINT_NONE);
        Lessons_SetHintPhase(LESSONHINTPHASE_NONE);
        GUI_ShowLessonText(LESSON_TEXT_NONE);
        Lessons_PlayLine(LESSONLINES_OPENING, 1);
        gLessonStep = LESSONSTEP_SETUP_DEMO;
        gLessonFailedTries = 0;
        break;
    case LESSONSTEP_SETUP_DEMO:
        if (GOLFERSTATE_GetCurrentState(0) != GS_INITIAL_FLY_BY) {
            Lessons_PlaceBall();
            GOLFERSTATE_Switch(GS_PRE_SHOT, 0);
            Lessons_ShowSwingHint(0, LESSONSWINGHINT_NONE);
            GUI_ShowLessonText(LESSON_TEXT_NONE);
            Lessons_SetHintPhase(LESSONHINTPHASE_NONE);
            Lessons_PlayLine(LESSONLINES_BEFORE_DEMO, 1);
            gLessonStep = LESSONSTEP_DEMO;
        }
        break;
    case LESSONSTEP_DEMO:
        if (GOLFERSTATE_GetCurrentState(0) != GS_PRE_SHOT) {
            if (gPlayers[0].swing.state == SW_BACK_SWING ||
                gPlayers[0].swing.state == SW_BACK_FIGIT_SWING) {
                Lessons_HighlightHudItem(2, 0);
                Lessons_ShowSwingHint(1, gLessonBackswingHint);
                GUI_ShowLessonText(gLessonText);
                Lessons_SetHintPhase(LESSONHINTPHASE_BACKSWING);
                if (gCurrentLesson == LESSON_POWER_BOOST) {
                    Lessons_HighlightHudItem(0, 1);
                }
            } else if (gPlayers[0].swing.state == SW_DOWN_SWING ||
                       gPlayers[0].swing.state == SW_FOLLOW_SWING ||
                       gPlayers[0].swing.state == SW_POST_SWING) {
                Lessons_HighlightHudItem(0, 0);
                if (gCurrentLesson == LESSON_SPIN && gPlayers[0].swing.state == SW_POST_SWING) {
                    if (gbLessonShowSpinHint) {
                        Lessons_ShowSwingHint(1, gLessonBackswingHint);
                        GUI_ShowLessonText(gLessonText);
                        Lessons_SetHintPhase(LESSONHINTPHASE_SPIN);
                        Lessons_HighlightHudItem(2, 1);
                    } else {
                        Lessons_ShowSwingHint(0, LESSONSWINGHINT_NONE);
                        GUI_ShowLessonText(LESSON_TEXT_NONE);
                        Lessons_SetHintPhase(LESSONHINTPHASE_NONE);
                    }
                } else {
                    Lessons_ShowSwingHint(1, gLessonDownswingHint);
                    GUI_ShowLessonText(gLessonText);
                    Lessons_SetHintPhase(LESSONHINTPHASE_DOWNSWING);
                    Lessons_HighlightHudItem(2, 0);
                }
            } else {
                Lessons_ShowSwingHint(1, LESSONSWINGHINT_NONE);
                GUI_ShowLessonText(gLessonText);
                Lessons_HighlightHudItem(0, 0);
            }
        }
        break;
    case LESSONSTEP_START_TRY:
        Lessons_StartTry();
        gbLessonTryHintsSet = 0;
        gbLessonShowSpinHint = 0;
        // falls through
    case LESSONSTEP_TRY:
        if (gPlayers[0].swing.state == SW_IDLE_SWING) {
            if (gbLessonTryHintsSet) {
                if (--gLessonHintSwapTimer <= 0) {
                    gLessonHintSwapTimer = LESSONS_HINT_SWAP_FRAMES;
                    gbLessonShowBackswingHint = !gbLessonShowBackswingHint;
                }
                if (gbLessonShowBackswingHint) {
                    Lessons_ShowSwingHint(1, gLessonBackswingHint);
                    GUI_ShowLessonText(gLessonText);
                    Lessons_SetHintPhase(LESSONHINTPHASE_BACKSWING);
                    if (gCurrentLesson == LESSON_POWER_BOOST) {
                        Lessons_HighlightHudItem(0, 1);
                    }
                } else {
                    Lessons_ShowSwingHint(1, gLessonDownswingHint);
                    GUI_ShowLessonText(gLessonText);
                    Lessons_SetHintPhase(LESSONHINTPHASE_DOWNSWING);
                    if (gCurrentLesson == LESSON_POWER_BOOST) {
                        Lessons_HighlightHudItem(0, 0);
                    }
                }
                if ((gCurrentLesson == LESSON_CHIP || gCurrentLesson == LESSON_PUTT) &&
                    --gLessonHighlightTimer <= 0) {
                    gLessonHighlightTimer = LESSONS_ONE_ITEM_FRAMES;
                    if (gLessonHighlight == LESSONS_NUM_CYCLED_ITEMS) {
                        gLessonHighlight = 0;
                        Lessons_HighlightHudItem(4, 1);
                        Lessons_HighlightHudItem(5, 0);
                        Lessons_HighlightHudItem(6, 0);
                        Lessons_HighlightHudItem(7, 0);
                    } else {
                        Lessons_HighlightHudItem(Lessons_GetCycledItem(), 0);
                        gLessonHighlight++;
                        gLessonHighlight %= LESSONS_NUM_CYCLED_ITEMS;
                        Lessons_HighlightHudItem(Lessons_GetCycledItem(), 1);
                    }
                }
            } else {
                gLessonHighlightTimer = LESSONS_ALL_ITEMS_FRAMES;
                gLessonHighlight = LESSONS_NUM_CYCLED_ITEMS;
                gLessonHintSwapTimer = LESSONS_HINT_SWAP_FRAMES;
                Lessons_ShowSwingHint(1, gLessonBackswingHint);
                GUI_ShowLessonText(gLessonText);
                Lessons_SetHintPhase(LESSONHINTPHASE_BACKSWING);
                gbLessonTryHintsSet = 1;
                gbLessonShowBackswingHint = 1;
                if (gCurrentLesson == LESSON_CHIP || gCurrentLesson == LESSON_PUTT) {
                    Lessons_HighlightHudItem(4, 1);
                    Lessons_HighlightHudItem(5, 1);
                    Lessons_HighlightHudItem(6, 1);
                    Lessons_HighlightHudItem(7, 1);
                } else {
                    Lessons_HighlightHudItem(4, 0);
                    Lessons_HighlightHudItem(5, 0);
                    Lessons_HighlightHudItem(6, 0);
                    Lessons_HighlightHudItem(7, 0);
                }
                if (gCurrentLesson == LESSON_POWER_BOOST) {
                    Lessons_HighlightHudItem(0, 1);
                } else if (gCurrentLesson == LESSON_HOOK) {
                    Lessons_HighlightHudItem(5, 1);
                } else if (gCurrentLesson == LESSON_SLICE) {
                    Lessons_HighlightHudItem(4, 1);
                } else if (gCurrentLesson == LESSON_PITCH) {
                    Lessons_HighlightHudItem(8, 1);
                }
            }
        } else {
            Lessons_HighlightHudItem(4, 0);
            Lessons_HighlightHudItem(5, 0);
            Lessons_HighlightHudItem(6, 0);
            Lessons_HighlightHudItem(7, 0);
            Lessons_HighlightHudItem(8, 0);
            // The downswing's hints come up before the top, earlier in the short swing's lesson.
            if (gPlayers[0].swing.state == SW_BACK_FIGIT_SWING ||
                gPlayers[0].swing.state == SW_DOWN_SWING ||
                (gPlayers[0].swing.state == SW_BACK_SWING &&
                 ((gCurrentLesson == LESSON_SHORT_SWING && gPlayers[0].pCharacterAnim->fBackswing > 0.45f) ||
                  (gCurrentLesson != LESSON_SHORT_SWING &&
                   gPlayers[0].pCharacterAnim->fBackswing > 0.75f)))) {
                Lessons_ShowSwingHint(1, gLessonDownswingHint);
                GUI_ShowLessonText(gLessonText);
                Lessons_SetHintPhase(LESSONHINTPHASE_DOWNSWING);
                gbLessonShowSpinHint = 1;
                if (gCurrentLesson == LESSON_POWER_BOOST) {
                    Lessons_HighlightHudItem(0, 0);
                } else if (gCurrentLesson == LESSON_SPIN) {
                    Lessons_HighlightHudItem(2, 0);
                }
            } else if (gPlayers[0].swing.state == SW_POST_SWING ||
                       gPlayers[0].swing.state == SW_FOLLOW_SWING) {
                gLessonHookSlice = SW_vGetHookSlice(0);
                if (gCurrentLesson == LESSON_SPIN) {
                    Lessons_HighlightHudItem(2, 1);
                    if (!gbLessonShowSpinHint) {
                        Lessons_ShowSwingHint(0, LESSONSWINGHINT_NONE);
                        GUI_ShowLessonText(LESSON_TEXT_NONE);
                        Lessons_SetHintPhase(LESSONHINTPHASE_NONE);
                    } else {
                        Lessons_ShowSwingHint(1, gLessonBackswingHint);
                        GUI_ShowLessonText(gLessonText);
                        Lessons_SetHintPhase(LESSONHINTPHASE_SPIN);
                    }
                } else {
                    Lessons_ShowSwingHint(0, LESSONSWINGHINT_NONE);
                    GUI_ShowLessonText(LESSON_TEXT_NONE);
                    Lessons_SetHintPhase(LESSONHINTPHASE_NONE);
                }
            } else {
                Lessons_ShowSwingHint(1, gLessonBackswingHint);
                GUI_ShowLessonText(gLessonText);
                Lessons_SetHintPhase(LESSONHINTPHASE_BACKSWING);
                if (gCurrentLesson == LESSON_POWER_BOOST) {
                    Lessons_HighlightHudItem(0, 1);
                }
            }
        }
        break;
    case LESSONSTEP_TRY_MISSED:
        if (gCurrentLesson == LESSON_POWER_BOOST) {
            Lessons_HighlightHudItem(0, 1);
        } else if (gCurrentLesson == LESSON_HOOK) {
            Lessons_HighlightHudItem(5, 1);
        } else if (gCurrentLesson == LESSON_SLICE) {
            Lessons_HighlightHudItem(4, 1);
        }
        Lessons_StartTry();
        Lessons_PlayLine(LESSONLINES_MISSED, LESSONLINES_NUM_MISSED);
        break;
    case LESSONSTEP_TRY_SHORT:
        if (gCurrentLesson == LESSON_POWER_BOOST) {
            Lessons_HighlightHudItem(0, 1);
        } else if (gCurrentLesson == LESSON_HOOK) {
            Lessons_HighlightHudItem(5, 1);
        } else if (gCurrentLesson == LESSON_SLICE) {
            Lessons_HighlightHudItem(4, 1);
        }
        Lessons_StartTry();
        Lessons_PlayLine(LESSONLINES_SHORT, LESSONLINES_NUM_SHORT);
        break;
    case LESSONSTEP_TRY_FAULT:
        if (gCurrentLesson == LESSON_POWER_BOOST) {
            Lessons_HighlightHudItem(0, 1);
        } else if (gCurrentLesson == LESSON_HOOK) {
            Lessons_HighlightHudItem(5, 1);
        } else if (gCurrentLesson == LESSON_SLICE) {
            Lessons_HighlightHudItem(4, 1);
        }
        Lessons_StartTry();
        Lessons_PlayLine(LESSONLINES_FAULT, LESSONLINES_NUM_FAULT);
        break;
    case LESSONSTEP_TRY_SEVERAL:
        if (gCurrentLesson == LESSON_POWER_BOOST) {
            Lessons_HighlightHudItem(0, 1);
        } else if (gCurrentLesson == LESSON_HOOK) {
            Lessons_HighlightHudItem(5, 1);
        } else if (gCurrentLesson == LESSON_SLICE) {
            Lessons_HighlightHudItem(4, 1);
        }
        Lessons_StartTry();
        Lessons_PlayLine(LESSONLINES_SEVERAL, LESSONLINES_NUM_SEVERAL);
        break;
    case LESSONSTEP_TRY_PASSED:
        if (gCurrentLesson == LESSON_POWER_BOOST) {
            Lessons_HighlightHudItem(2, 1);
        }
        Lessons_NextLesson();
        if (gCurrentLesson == LESSON_ALL_DONE) {
            gLessonStep = LESSONSTEP_BREAK;
        } else if (gCurrentLesson == LESSON_HOOK) {
            gLessonStep = LESSONSTEP_BREAK;
        } else {
            gLessonNextStep = LESSONSTEP_NEXT_LESSON;
            Gaud_StopComment();
            gbLessonWaitingForLine = 0;
            gLessonStep = gLessonNextStep;
            if (gLessonNextStep == LESSONSTEP_NEXT_LESSON) {
                GM_EndOfGolferTurn(0);
                gLessonStep = LESSONSTEP_OPENING;
            }
        }
        break;
    case LESSONSTEP_NEXT_LESSON:
        GM_EndOfGolferTurn(0);
        gLessonStep = LESSONSTEP_OPENING;
        break;
    case LESSONSTEP_DEMO_DONE:
        GM_EndOfGolferTurn(0);
        gLessonStep = LESSONSTEP_START_TRY;
        break;
    case LESSONSTEP_CONTINUE:
        gLessonNextStep = LESSONSTEP_NEXT_LESSON;
        gLessonStep = LESSONSTEP_WAIT_FOR_LINE;
        break;
    case LESSONSTEP_QUIT:
        gSession.bEndLoop = 1;
        EVENT_Trigger(0, kEventID_EndGame, 0, -1);
        break;
    case LESSONSTEP_ASK_CONTINUE:
        if (gbLessonContinueChosen) {
            gLessonStep = gLessonNextStep;
        } else if (gbLessonQuitChosen) {
            gLessonStep = LESSONSTEP_QUIT;
        }
        // falls through
    case LESSONSTEP_BREAK:
        if (CameraController_IsFadeOutDone(
                ViewController_GetCameraControl(gPlayers[0].viewControllerID[0]))) {
            nView = gPlayers[0].viewControllerID[0];
            CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_TUTORIAL_WAIT, 0,
                                           nView);
            if (gCurrentLesson == LESSON_ALL_DONE) {
                gLessonNextStep = LESSONSTEP_QUIT;
                gLessonStep = LESSONSTEP_WAIT_FOR_LINE;
                gbLessonWaitingForLine = 1;
                break;
            }
            // The lessons up to the putt earn profile 0 its first TOUR card level.
            if (gpSaveData->nTourCardLevel < 1) {
                gpSaveData->nTourCardLevel = 1;
            }
            gLessonNextStep = LESSONSTEP_CONTINUE;
            Lessons_AskContinue();
            gbLessonContinueChosen = 0;
            gbLessonQuitChosen = 0;
            gLessonStep = LESSONSTEP_ASK_CONTINUE;
        }
        break;
    }
}

// Whether the ball's flight gets its camera (CAMMODE_BALL_FLIGHT, STATEFUNC_SimulateInit): not in the
// demonstrations from the tee, which are cut short at kEventID_TopOfArc (Lessons_OnEvent).
u8 Lessons_AllowFlightCamera(void) {
    if (GM_GetModeType() == GM_Lessons_mode && gLessonStep == LESSONSTEP_DEMO &&
        (gCurrentLesson == LESSON_TEE_SHOT || gCurrentLesson == LESSON_POWER_BOOST ||
         gCurrentLesson == LESSON_HOOK || gCurrentLesson == LESSON_SLICE)) {
        return 0;
    }
    return 1;
}

// The shot is over. The demonstration's only gets its closing line. A try is judged by what its lesson asks
// for, the chip's by nothing, so it always passes: 260 yards (else short), the right lie, curve, power boost
// or spin (else missed, or a fault). With more than one of the three it is LESSONSTEP_TRY_SEVERAL.
static void Lessons_JudgeShot(void) {
    u8 bShort = 0;
    u8 bMissed = 0;
    u8 bFault = 0;
    f32 fLength;
    int nLesson;
    int nLie;
    if (gLessonStep == LESSONSTEP_DEMO) {
        Gaud_InitCrowdReactionSound(1, CROWD_REACSIT_STOP_FOLLOWING);
        Lessons_PlayLine(LESSONLINES_AFTER_DEMO, 1);
        gLessonStep = LESSONSTEP_DEMO_DONE;
        return;
    }
    fLength = GameAnalysis_GetCurrentBallFlightDistance(0);
    nLesson = gCurrentLesson;
    nLie = gPlayers[0].ball.lie;
    switch (nLesson) {
    case LESSON_TEE_SHOT:
        if (fLength < 260.0f) {
            bShort = 1;
        }
        if (nLie != LIE_FAIRWAY_e) {
            bFault = 1;
        }
        break;
    case LESSON_HOOK:
        if (gLessonHookSlice < 0.01f) {
            bMissed = 1;
        }
        break;
    case LESSON_SLICE:
        if (gLessonHookSlice > -0.01f) {
            bMissed = 1;
        }
        break;
    case LESSON_PITCH:
        if (nLie != LIE_GREEN_e && nLie != LIE_INCUP_e) {
            bMissed = 1;
        }
        break;
    case LESSON_SHORT_SWING:
        if (nLie != LIE_GREEN_e && nLie != LIE_INCUP_e) {
            bMissed = 1;
        }
        break;
    case 80:            // no lesson has this number
        if (nLie != LIE_GREEN_e && nLie != LIE_INCUP_e) {
            bMissed = 1;
        }
        break;
    case LESSON_FLOP:
        if (nLie != LIE_GREEN_e && nLie != LIE_INCUP_e) {
            bMissed = 1;
        }
        break;
    case LESSON_PUNCH:
        if (nLie != LIE_GREEN_e && nLie != LIE_INCUP_e) {
            bMissed = 1;
        }
        break;
    case LESSON_PUTT:
        if (nLie != LIE_INCUP_e) {
            bMissed = 1;
        }
        break;
    case LESSON_POWER_BOOST:
        if (!gbLessonBoostUsed) {
            bMissed = 1;
            bFault = 1;
        }
        if (fLength < 260.0f) {
            bShort = 1;
        }
        break;
    case LESSON_SPIN:
        if (!gbLessonSpinUsed) {
            bMissed = 1;
        }
        if (nLie != LIE_GREEN_e && nLie != LIE_INCUP_e) {
            bFault = 1;
        }
        break;
    }
    if ((bShort & bMissed) || (bShort & bFault) || (bMissed & bFault)) {
        gLessonStep = LESSONSTEP_TRY_SEVERAL;
        Gaud_InitCrowdReactionSound(5, CROWD_REACSIT_STOP_FOLLOWING);
        gLessonFailedTries++;
    } else if (bShort) {
        gLessonStep = LESSONSTEP_TRY_SHORT;
        Gaud_InitCrowdReactionSound(5, CROWD_REACSIT_STOP_FOLLOWING);
        gLessonFailedTries++;
    } else if (bMissed) {
        gLessonStep = LESSONSTEP_TRY_MISSED;
        Gaud_InitCrowdReactionSound(5, CROWD_REACSIT_STOP_FOLLOWING);
        gLessonFailedTries++;
    } else if (bFault) {
        gLessonStep = LESSONSTEP_TRY_FAULT;
        Gaud_InitCrowdReactionSound(5, CROWD_REACSIT_STOP_FOLLOWING);
        gLessonFailedTries++;
    } else {
        gLessonStep = LESSONSTEP_TRY_PASSED;
        if (nLesson == LESSON_PUTT || nLesson == LESSON_SPIN) {
            Gaud_InitCrowdReactionSound(3, CROWD_REACSIT_STOP_FOLLOWING);
        } else {
            Gaud_InitCrowdReactionSound(1, CROWD_REACSIT_STOP_FOLLOWING);
        }
    }
}

// Told of an event by event.c's handlers; nonzero has most of them leave out their work, or part of it. 0 in
// other modes. The hit picks the crowd's sound (one of its own for a try from the tee), the first bounce ends
// the spin hints and the top of the arc ends a demonstration from the tee. The shot's end judges it, and spin
// and power boost taps are noted for the lessons about them. The club and shot type buttons are held back,
// and so is moving the target nearer or farther, but for the chip and putting lessons.
u8 Lessons_OnEvent(int nPlayer, int nEvent) {
    if (!Lessons_IsRunning()) {
        return 0;
    }
    if (nEvent == kEventID_HitBall) {
        if (gLessonStep == LESSONSTEP_DEMO) {
            Gaud_InitCrowdReactionSound(0, CROWD_REACSIT_KEEP_FOLLOWING);
        } else if (gCurrentLesson == LESSON_TEE_SHOT || gCurrentLesson == LESSON_HOOK ||
                   gCurrentLesson == LESSON_SLICE || gCurrentLesson == LESSON_POWER_BOOST) {
            Gaud_InitCrowdReactionSound(2, CROWD_REACSIT_KEEP_FOLLOWING);
        } else {
            Gaud_InitCrowdReactionSound(0, CROWD_REACSIT_KEEP_FOLLOWING);
        }
        return 0;
    }
    if (nEvent == kEventID_FirstBounce) {
        gbLessonShowSpinHint = 0;
        return 0;
    }
    if (nEvent == kEventID_TopOfArc && gLessonStep == LESSONSTEP_DEMO &&
        (gCurrentLesson == LESSON_TEE_SHOT || gCurrentLesson == LESSON_POWER_BOOST ||
         gCurrentLesson == LESSON_HOOK || gCurrentLesson == LESSON_SLICE)) {
        Lessons_PlayLine(LESSONLINES_AFTER_DEMO, 1);
        gLessonStep = LESSONSTEP_DEMO_DONE;
        return 1;
    }
    if (nEvent == kEventID_EndTurn) {
        return 1;
    }
    if (nEvent == kEventID_BallStop || nEvent == kEventID_OutOfBounds) {
        Lessons_JudgeShot();
        return 1;
    }
    if (nEvent == kEventID_SpinnaSpinnaSpinna) {
        gbLessonSpinUsed = 1;
        return 1;
    }
    if (nEvent == kEventID_TappaTappaTappa) {
        gbLessonBoostUsed = 1;
        return 1;
    }
    if (gCurrentLesson == LESSON_PUTT &&
        (nEvent == kEventID_MoveTargetForward || nEvent == kEventID_MoveTargetBack)) {
        return 0;
    }
    if (gCurrentLesson == LESSON_CHIP &&
        (nEvent == kEventID_MoveTargetForward || nEvent == kEventID_MoveTargetBack)) {
        return 0;
    }
    if (nEvent == kEventID_NextClub || nEvent == kEventID_PrevClub || nEvent == kEventID_NextShotType ||
        nEvent == kEventID_PrevStance || nEvent == kEventID_NextStance ||
        nEvent == kEventID_MoveTargetForward || nEvent == kEventID_MoveTargetBack ||
        nEvent == kEventID_BeginHole || nEvent == kEventID_EndHole || nEvent == kEventID_BeginTurn ||
        nEvent == kEventID_ShotSetup || nEvent == kEventID_PreSwing) {
        return 1;
    }
    return 0;
}

// The hole is over (pfnHoleFinished) once the lessons are done and LESSONSTEP_BREAK is past. The last try's
// turn ends during that step, so it does not end the hole: LESSONSTEP_QUIT ends the round.
static u8 Lessons_HoleFinished(int PlayerID, u8 predict) {
    if (gCurrentLesson == LESSON_ALL_DONE && gLessonStep != LESSONSTEP_BREAK) {
        return 1;
    }
    return 0;
}

// The game is over (pfnGameFinished) once the lessons are done.
static u8 Lessons_GameFinished(u8 predict) {
    return gCurrentLesson == LESSON_ALL_DONE;
}

// Game finished (pfnEndGame): one more game won in the EA Sports Bio. LESSONSTEP_QUIT does not call it.
static void Lessons_EndGame(void) {
    EASBio_IncrementGamesWon(1);
}

// The player chose to stop after the putting lesson (UI command GM_vLessonsQuit). The crowd sound ends.
void Lessons_ChooseQuit(void) {
    gbLessonQuitChosen = 1;
    Gaud_ExitCrowdReactionSound();
}

// The player chose to go on after the putting lesson (UI command GM_vLessonsContinue). The crowd sound ends.
void Lessons_ChooseContinue(void) {
    gbLessonContinueChosen = 1;
    Gaud_ExitCrowdReactionSound();
}

// A CPU player in a lesson is always lucky, except in the short swing, hook, slice and spin lessons; in the
// putting lesson only while player 0 is the CPU.
u8 Lessons_IsLucky(int nPlayer) {
    if (gCurrentLesson == LESSON_PUTT && gPlayers[0].Controller != PLR_CONTROLLER_AI_e) {
        return 0;
    }
    if (GM_GetModeType() == GM_Lessons_mode && gCurrentLesson != LESSON_SHORT_SWING &&
        gCurrentLesson != LESSON_SPIN && gCurrentLesson != LESSON_HOOK &&
        gCurrentLesson != LESSON_SLICE && gPlayers[nPlayer].Controller == PLR_CONTROLLER_AI_e) {
        return 1;
    }
    return 0;
}

// Whether a CPU's shot may get spin from its distance and aim errors (AIBrain_ScrewItUp): in the lessons only
// in the spin lesson; always in other modes.
u8 Lessons_AllowCPUSpin(void) {
    if (GM_GetModeType() == GM_Lessons_mode && gCurrentLesson != LESSON_SPIN) {
        return 0;
    }
    return 1;
}

// Whether the clip is in the lessons' tables of pre-shot clips, the tries' or the demonstrations'.
u8 Lessons_IsLessonAnim(char* szName) {
    int i;
    if (szName == NULL) {
        return 0;
    }
    for (i = 0; i < LESSON_ALL_DONE; i++) {
        if (strcmp(gLessonTryAnims[i], szName) == 0 || strcmp(gLessonDemoAnims[i], szName) == 0) {
            return 1;
        }
    }
    return 0;
}

// The pause menu closed during a lesson (GUI_PauseMenuClosed): the next update tells the
// front end (GAMEMSG_PAUSE_MENU_CLOSED).
void Lessons_PauseMenuClosed(void) {
    gbLessonPauseMenuClosed = 1;
}

// The front end starts the lessons (GM_vStartEventCheckDisc): the round's setup
// (Lessons_StartGamePreData, which also puts GOLFER_SUPERTIGER_e in place of the golfer just chosen) with
// player 0 on the first controller. The round's start puts player 0 back on the CPU's controller.
void Lessons_StartFromMenu(void) {
    Lessons_StartGamePreData();
    gPlayers[0].Controller = PLR_CONTROLLER_1a_e;
}

// Tells the front end which part of the swing the hints are for (a LessonHintPhase).
static void Lessons_SetHintPhase(int nPhase) {
    GameMsg_SendInt(GAMEMSG_LESSON_HINT_PHASE, nPhase);
}

// Shows swing hint nHint (a LessonSwingHint), or hides the hint.
static void Lessons_ShowSwingHint(u8 bShow, int nHint) {
    GameMsg_Send2Ints(GAMEMSG_LESSON_SWING_HINT, bShow, nHint);
}

// Asks, after the putting lesson, whether to go on: answered by Lessons_ChooseContinue or Lessons_ChooseQuit.
static void Lessons_AskContinue(void) {
    GameMsg_Send(GAMEMSG_LESSON_ASK_CONTINUE);
}

// HUD item nItem highlighted (bOn 1) or not. The lessons use item 0 (power boost), 2 (spin), 4..7 (the four
// of the chip and putting lessons; 5 alone for the hook, 4 alone for the slice) and 8 (the pitch).
static void Lessons_HighlightHudItem(int nItem, int bOn) {
    GameMsg_Send2Ints(GAMEMSG_LESSON_HIGHLIGHT, nItem, bOn);
}

// Plays the coach's line nLine, from the lessons' commentary playlist.
static void Lessons_StartLine(u16 nLine, TCommentPlayMode mode) {
    Gaud_StartComment(9, nLine, mode);
}
