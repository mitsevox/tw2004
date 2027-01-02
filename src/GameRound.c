// GameRound.c: the round's rules and state - a game mode's setup and default callbacks, the round's
// holes and courses (Random 18, Dream 18, the regional rounds), scores against par, mulligans, the
// stroke limit, gimmes, honors, playoff holes, par-5 eagle records, course and hole folder names.

#include "golfer.h"
#include "ball.h"
#include "physics.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/modes/pgatoursim.h"
#include "game/earnings.h"
#include "game/modes/mode22.h"
#include "game/modes/mode26.h"
#include "game/modes/pgatour.h"

static void GM_SetSplitScreen(u8 b);

static void  GM_BuildDream18(void);
static void  GM_BuildRegionalRound(int nCourse);

GameState  lbl_802028F0;                    // the game state (reached through gpGame)
GameState* gpGame = &lbl_802028F0;
u8   gSplitScreen;
s32  gCurrentPlayer;
char lbl_80282270[8];                       // the hole name

static void  GM_DefaultNoOp(void);
static s32   GM_DefaultGetHonors(int a);
static u8    GM_DefaultHoleFinished(int nPlayer, u8 bCheck);
static u8    GM_DefaultGameFinished(u8 bCheck);
static u8    GM_DefaultGoToPlayoff(u8 bCheck);
static void  GM_DefaultNoOpPlayer(int nPlayer);
static u8    GM_DefaultFalsePlayer(int nPlayer);
static u8    GM_DefaultTrue(void);
static u8    GM_DefaultTruePlayer(int nPlayer);
static s32   GM_DefaultZeroPlayer(int nPlayer);
static void  GM_DefaultSetTimeLeft(int nPlayer, int nTime);
static void  GM_DefaultBonusCollected(int nPlayer, int nId);
static s32   GM_DefaultTargetState(int nPlayer, int nTarget);

static u8    GM_GetNeedToBuildPlayoffHoleList(void);

// Four floats: pOut gets pA minus pB.
asm void GM_Vec4Sub(register f32* pA, register f32* pB, register f32* pOut) {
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

// The 20 course ids the random mixed round picks from (lbl_80184D40).
typedef struct CourseList {
    u32 a[20];
} CourseList;
const CourseList lbl_80184D40 = {{
    COURSE_PEBBLE, COURSE_PRINCEVILLE, COURSE_SAWGRASS, COURSE_BLACK_ROCK_COVE, COURSE_PEBBLE,
    COURSE_BETHPAGE_BLACK, COURSE_ROYAL_BIRKDALE, COURSE_BAY_HILL, COURSE_THE_PREDATOR,
    COURSE_SPYGLASS_HILL, COURSE_POPPY_HILLS, COURSE_THE_HIGHLANDS, COURSE_SCOTTSDALE, COURSE_TORREY_PINES,
    COURSE_SAINTANDREWS, COURSE_SAHALEE, COURSE_EMERALD_DRAGON, COURSE_WALLABY_CREEK,
    COURSE_KAPALUA_PLANTATION, COURSE_PINEHURST_NO_2,
}};

// A course counts as unlocked when any of the five profiles (or the second block) has its flag.
#define COURSE_UNLOCKED(c, k) (gpSaveData[k].aCourseUnlocked[c] || gpPasswordUnlocks->aCourseUnlocked[c])

// Three floats: pOut gets pA minus pB.
asm void GM_Vec3Sub(register f32* pA, register f32* pB, register f32* pOut) {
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

// Sets up a game mode: the rule flags and callbacks to their defaults (the callbacks are mostly
// empty stubs), then the mode's own setup (26 modes; 3 has none), then the round as holes 1..18.
void GM_SetModeType(int nMode) {
    int i;
    gpGame->nMode = nMode;
    gpGame->bInPlayoff = 0;
    gpGame->nPlayoffHoles = 0;
    gpGame->bCustomRound = 0;
    gpGame->bRandom18 = 0;
    gpGame->bDream18 = 0;
    gpGame->nRegionalRound = 0;
    gpGame->nSaveSlot = 5;
    gpGame->nSaveCourse = 0;
    gpGame->bShowYardage = 1;
    gpGame->bBallHitToggleUI = 1;
    gpGame->bStrokeLimit = 1;
    gpGame->bPayRoundGoals = 1;
    gpGame->bDefaultScorecard = 1;
    gpGame->bDisplayScorecard = 1;
    gpGame->bAIPreshotSetup = 1;
    gpGame->bCharacterPreshotReset = 1;
    gpGame->bGimmesAllowed = 1;
    gpGame->bAllowHoleRestart = 1;
    gpGame->bAIConcedes = 0;
    gpGame->bRecordShotStats = 1;
    gpGame->bRecordHoleStats = 1;
    gpGame->bRecordGameStats = 1;
    gpGame->bAutoSetupNextGolfer = 1;
    gpGame->bDoFlyBy = 1;
    gpGame->bDoMidholeFlyBy = 1;
    gpGame->bAllowCaddieTips = 1;
    gpGame->bHideUIOnSwing = 1;
    gpGame->bAllow3ShotCam = 1;
    gpGame->bAllowShotReset = 1;
    gpGame->bAllowGameBreakers = 1;
    gpGame->bAllowSpeedSlowButtons = 1;
    gpGame->bAllowReplays = 1;
    gpGame->bAllowEnvironmentSounds = 1;
    gpGame->bAllowCameraCollision = 1;
    gpGame->bAllowSpecialSwings = 1;
    gpGame->bNoWind = 0;
    gpGame->bBumpObstructions = 1;
    gpGame->bTargetCycling = 0;
    gpGame->nPreShotAnimationsMode = GM_ANIMS_SOME;
    gpGame->nPostShotAnimationsMode = GM_ANIMS_ON;
    gpGame->bUnreadGameFinished = 0;
    gpGame->pfnInit = GM_DefaultNoOp;
    gpGame->pfnShutdown = GM_DefaultNoOp;
    gpGame->pfnSetupNextGolfer = GM_DefaultNoOp;
    gpGame->pfnGetHonors = GM_DefaultGetHonors;
    gpGame->pfnHoleFinished = GM_DefaultHoleFinished;
    gpGame->pfnGameFinished = GM_DefaultGameFinished;
    gpGame->pfnGoToPlayoff = GM_DefaultGoToPlayoff;
    gpGame->pfnLoadHole = GM_DefaultNoOp;
    gpGame->pfnEndHole = GM_DefaultNoOp;
    gpGame->pfnStartGamePreData = GM_DefaultNoOp;
    gpGame->pfnStartGamePostData = GM_DefaultNoOp;
    gpGame->pfnEndGame = GM_DefaultNoOp;
    gpGame->pfnIsPuttForLead = GameAnalysis_IsPuttForLead;
    gpGame->pfnIsPuttForWin = GameAnalysis_IsPuttForWin;
    gpGame->pfnGetCurrentLead = GameAnalysis_GetCurrentEventLead;
    gpGame->pfnGetPotentialLead = GameAnalysis_GetPotentialEventLead;
    gpGame->pfnGetPotentialHoleResult = GameAnalysis_GetPotentialHoleResult;
    gpGame->pfnEndTurnEndHoleNotGame = GM_DefaultNoOpPlayer;
    gpGame->pfnScorecardClosed = GM_DefaultNoOp;
    gpGame->pfnHoledOut = GM_DefaultNoOpPlayer;
    gpGame->pfnShotOverLimit = GM_DefaultNoOpPlayer;
    gpGame->pfnUpdate = GM_DefaultNoOp;
    gpGame->pfnRestartHole = GM_DefaultNoOp;
    gpGame->pfnSwingUpdate = GM_DefaultNoOpPlayer;
    gpGame->pfnResetShot = GM_DefaultNoOpPlayer;
    gpGame->pfnRenderBallTarget = GM_DefaultFalsePlayer;
    gpGame->pfnCheckControllerPulled = GM_DefaultTrue;
    gpGame->pfnOKToShoot = GM_DefaultTruePlayer;
    gpGame->pfnBallCollision = GM_DefaultNoOpPlayer;
    gpGame->pfnTriggerSplash = GM_DefaultZeroPlayer;
    gpGame->pfnCheckShotAwards = GM_DefaultNoOpPlayer;
    gpGame->pfnEndGolferTurn = GM_DefaultNoOpPlayer;
    gpGame->pfnInitialFlyByDone = GM_DefaultNoOpPlayer;
    gpGame->pfnBallOOB = GM_DefaultNoOpPlayer;
    gpGame->pfnMulligan = GM_DefaultNoOpPlayer;
    gpGame->pfnPickTarget = GM_DefaultFalsePlayer;
    gpGame->pfnSetTimer = GM_DefaultSetTimeLeft;
    gpGame->pfnHitBall = GM_DefaultNoOpPlayer;
    gpGame->pfnPickPrevTarget = GM_DefaultFalsePlayer;
    gpGame->pfnCollisionActor = GM_DefaultBonusCollected;
    gpGame->pfnGreenType = GM_DefaultTargetState;
    gpGame->pfnPreShotInit = GM_DefaultNoOpPlayer;
    gCurrentPlayer = 0;
    switch (GM_GetModeType()) {
    case GM_Stroke_mode:
        GameModeStroke_Init();
        break;
    case GM_Match_mode:
        GameModeMatch_Init();
        break;
    case GM_Skins_mode:
        GameModeSkins_Init();
        break;
    case GM_Laddered_mode:
        GameMode4_Init();
        break;
    case GM_SpeedGolfMatch_mode:
        SpeedGolfMatch_Init();
        break;
    case GM_SpeedGolfPoints_mode:
        SpeedGolfPoints_Init();
        break;
    case GM_SpeedGolf_mode:
        SpeedGolf_Init();
        break;
    case GM_Practice_mode:
        GameModePractice_Init();
        break;
    case GM_PlayNow_mode:
        PlayNow_Init();
        break;
    case GM_Replay_mode:
        GameModeReplay_Init();
        break;
    case GM_Lessons_mode:
        Lessons_Init();
        break;
    case GM_StrokePoints_mode:
        GameMode12_Init();
        break;
    case GM_SkillZoneTimed_mode:
        GameModeSkillZoneTimed_Init();
        break;
    case GM_SkillZoneCapture_mode:
        GameModeSkillZoneCapture_Init();
        break;
    case GM_SkillZoneHorse_mode:
        GameModeSkillZoneHorse_Init();
        break;
    case GM_SkillZoneTarget_mode:
        GameModeSkillZoneTarget_Init();
        break;
    case GM_SkillZoneTargetToTarget_mode:
        GameModeSkillZoneTargetToTarget_Init();
        break;
    case GM_Stableford_mode:
        GameModeStableford_Init();
        break;
    case GM_BestBall_mode:
        GameModeBestBall_Init();
        break;
    case GM_FourBall_mode:
        GameModeFourBall_Init();
        break;
    case GM_AlternateShot_mode:
        GameModeAlternateShot_Init();
        break;
    case GM_PgaTour_mode:
        GameModeDriverPGATour_Init();
        break;
    case GM_Realtime_mode:
        GameModeDriverRTE_Init();
        break;
    case GM_Battle_mode:
        GameModeBattle_Init();
        break;
    case GM_LongDriveRace_mode:
        GameMode26_Init();
        break;
    case GM_LongDrive_mode:
        GameMode22_Init();
        break;
    }
    for (i = 0; i < 18; i++) {
        gpGame->nHoleNum[i] = i;
    }
}

// Clears one player's record of one hole: strokes, putts, points and the rest.
void GM_ClearPlayerHoleData(int nPlayer, int nHole) {
    gPlayers[nPlayer].strokes[nHole] = 0;
    gPlayers[nPlayer].putts[nHole] = 0;
    gPlayers[nPlayer].modepoints[nHole] = 0;
    gPlayers[nPlayer].skinwin[nHole] = 0;
    gPlayers[nPlayer].timetaken[nHole] = 0;
    gPlayers[nPlayer].gir[nHole] = 0;
    gPlayers[nPlayer].fairways[nHole] = 0;
    gpGame->bHoleCompleted[nPlayer][nHole] = 0;
    gPlayers[nPlayer].nHolePoints[nHole] = 0;
    gPlayers[nPlayer].holeCollisions[nHole] = 0;
}

// A new round: every player's holes and round totals cleared, the pin for every hole set from
// the session's pin option (-1 = the first pin), and every player's mulligan given back.
void GM_ClearDataForNewGame(void) {
    int     j;
    int     i;
    Player* p;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        for (j = 0; j < 18; j++) {
            GM_ClearPlayerHoleData(i, j);
        }
        p = PLAYER(i);
        for (j = 0; j < 4; j++) {
            p->roundscore[j] = 0;
        }
        p->playercut = 0;
        p->matchwins = 0;
        p->skinwins = 0;
        p->playoffrelscore = 0;
        p->longestdrive = 0;
        p->longestputt = 0;
        p->roundEventFlag = 0;
        p->nSGPoints = 3000;
        p->nSGFlags = 0;
        p->uSGEventFlags = 0;
        for (j = 0; j < 18; j++) {
            p->nSGHoleScore[j] = 0;
        }
        GM_ClearGameBonusStats(i);
        if (gpSaveData[p->PlayerID].bActive != 0) {
            gpSaveData[p->PlayerID].bChanged = 0;
        }
    }
    for (i = 0; i < 18; i++) {
        if (gSession.nPinSet == PIN_SET_NONE) {
            gpGame->nPinSet[i] = 0;
        } else {
            gpGame->nPinSet[i] = gSession.nPinSet;
        }
    }
    GM_ClearMulliganCounters();
    gpGame->nNumRoundsToPlay = 1;
    gpGame->bPlayoffFullRound = 0;
}

// Selects the round's holes, then makes the first selected one the current hole.
void GM_SelectHoleSet(GM_HoleSelectType_t selection) {
    int i;
    for (i = 0; i < 18; i++) {
        switch (selection) {
        case HOLESELECT_NONE:
            gpGame->bHoleSelected[i] = 0;
            break;
        case HOLESELECT_ALL:
            gpGame->bHoleSelected[i] = 1;
            break;
        case HOLESELECT_FRONT_NINE:
            if (i < 9) {
                gpGame->bHoleSelected[i] = 1;
            } else {
                gpGame->bHoleSelected[i] = 0;
            }
            break;
        case HOLESELECT_BACK_NINE:
            if (i >= 9) {
                gpGame->bHoleSelected[i] = 1;
            } else {
                gpGame->bHoleSelected[i] = 0;
            }
            break;
        case HOLESELECT_PAR5S:
            if (GM_GetHoleIndexPar(i) == 5) {
                gpGame->bHoleSelected[i] = 1;
            } else {
                gpGame->bHoleSelected[i] = 0;
            }
            break;
        case HOLESELECT_PAR4S:
            if (GM_GetHoleIndexPar(i) == 4) {
                gpGame->bHoleSelected[i] = 1;
            } else {
                gpGame->bHoleSelected[i] = 0;
            }
            break;
        case HOLESELECT_PAR3S:
            if (GM_GetHoleIndexPar(i) == 3) {
                gpGame->bHoleSelected[i] = 1;
            } else {
                gpGame->bHoleSelected[i] = 0;
            }
            break;
        case HOLESELECT_ALL_7:
            gpGame->bHoleSelected[i] = 1;
            break;
        }
    }
    GM_InitializeCurrentHoleToFirstSelected();
}

// Adds a hole to the round and moves to the round's first hole.
void GM_SelectSingleHole(int nHole) {
    gpGame->bHoleSelected[nHole] = 1;
    GM_InitializeCurrentHoleToFirstSelected();
}

// Makes the round's first selected hole the current one (GM_SetCurrentHole); nothing changes when
// no hole is selected.
void GM_InitializeCurrentHoleToFirstSelected(void) {
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            GM_SetCurrentHole(i);
            return;
        }
    }
}

// Makes a hole of the round the current one: its number, and its course when the round mixes
// courses.
void GM_SetCurrentHole(int nHole) {
    gpGame->nCurHole = nHole;
    gpGame->nCurHoleNum = gpGame->nHoleNum[nHole];
    if (gpGame->bCustomRound || gpGame->bRandom18 || gpGame->nRegionalRound || gpGame->bDream18) {
        gpGame->nCurCourse = gpGame->nHoleCourse[nHole];
    }
}

// Sets the round's course. 23 builds "Random 18" (GM_BuildRandom18, flag bRandom18), 22 "Tiger's
// Dream 18" (GM_BuildDream18, bDream18) and 24..29 "Compilation 1..6" (GM_BuildRegionalRound,
// nRegionalRound = 1..6); these compilation courses then take the current hole's course from their
// hole list. Any other value is
// one course played as its holes 1..18; while a custom round is set up (bCustomRound) only the
// current course changes.
void GM_SetCurrentCourse(int nCourse) {
    int i;
    if (nCourse == COURSE_RANDOM_18) {
        GM_BuildRandom18();
        gpGame->bRandom18 = 1;
        return;
    }
    gpGame->bRandom18 = 0;
    if (nCourse == COURSE_TIGERS_DREAM_18) {
        gpGame->bDream18 = 1;
        GM_BuildDream18();
        gpGame->nCurCourse = gpGame->nHoleCourse[gpGame->nCurHole];
        return;
    }
    gpGame->bDream18 = 0;
    if (nCourse >= COURSE_COMPILATION_1 && nCourse < NUM_COURSES) {
        gpGame->nRegionalRound = nCourse - (COURSE_COMPILATION_1 - 1);
        GM_BuildRegionalRound(nCourse);
        gpGame->nCurCourse = gpGame->nHoleCourse[gpGame->nCurHole];
    } else {
        gpGame->nRegionalRound = 0;
        gpGame->nCurCourse = nCourse;
    }
    if (!gpGame->bCustomRound && !gpGame->bRandom18 && !gpGame->bDream18 && !gpGame->nRegionalRound) {
        for (i = 0; i < 18; i++) {
            gpGame->nHoleCourse[i] = nCourse;
        }
        for (i = 0; i < 18; i++) {
            gpGame->nHoleNum[i] = i;
        }
    }
}

// The round's next hole after the current one, or -1.
int GM_GetNextSelectedHole(void) {
    int i;
    for (i = gpGame->nCurHole + 1; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            return i;
        }
    }
    return -1;
}

// Whether the current hole is the round's first.
u8 GM_OnFirstSelectedHole(void) {
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            return i == gpGame->nCurHole;
        }
    }
    return 0;
}

// The mode's mulligan rule: 0 none, 1 any number, 2 one per player per nine.
int Game_GetMulliganRule(void) {
    return gpGame->nMulligans;
}

// A player's total over all 18 holes in the mode's scoring: see GM_GetPlayerRoundScoreThroughHole.
int GM_GetPlayerRoundScore(int nPlayer) {
    return GM_GetPlayerRoundScoreThroughHole(nPlayer, 18);
}

// A player's total strokes for the round.
int GM_GetPlayerRoundStrokes(int nPlayer) {
    int i;
    int n = 0;
    for (i = 0; i < 18; i++) {
        n += gPlayers[nPlayer].strokes[i];
    }
    return n;
}

// Strokes against par over the holes played so far (and the current one, when asked and the
// ball is in the hole).
int GM_GetGolferRelativeCurrentScore(int nPlayer, u8 bCurrent) {
    int nPar;
    int nStrokes = 0;
    int i;
    int nEnd = gpGame->nCurHole;
    nPar = 0;
    if (bCurrent && gPlayers[nPlayer].ball.nLie == LIE_INCUP_e && nEnd < 18) {
        nEnd++;
    }
    for (i = 0; i < nEnd; i++) {
        if (gpGame->bHoleSelected[i]) {
            nPar += GM_GetHoleIndexPar(i);
            nStrokes += gPlayers[nPlayer].strokes[i];
        }
    }
    return nStrokes - nPar;
}

// The score against par shown for a player: the PGA TOUR simulation's while a tour event runs
// (GM_Currently_PgaTourMode), playoffrelscore in a playoff (gpGame->bInPlayoff), else
// GM_GetGolferRelativeCurrentScore while the event's round number (gpGame->nCurrentRound) is below its round
// count (nNumRoundsToPlay), and 0 after the last round.
int GM_GetGolferRelativeCumulativeScore(int nPlayer, u8 bCurrent) {
    if (GM_Currently_PgaTourMode()) {
        return GM_PgaTourSim_GetRelativeScoreFromEntrantID(nPlayer, 0, bCurrent);
    }
    if (gpGame->bInPlayoff) {
        return gPlayers[nPlayer].playoffrelscore;
    }
    if (gpGame->nCurrentRound < gpGame->nNumRoundsToPlay) {
        return GM_GetGolferRelativeCurrentScore(nPlayer, bCurrent);
    }
    return 0;
}

// A player's total for the first nHoles holes: the mode's points in mode 18 (Stableford), the
// team's better score per hole (GM_BestBallMode_GetTeamHoleScore) in mode 19 (best ball), strokes otherwise.
int GM_GetPlayerRoundScoreThroughHole(int nPlayer, int nHoles) {
    int n;
    int i;
    if (GM_GetModeType() == GM_BestBall_mode) {
        n = 0;
        for (i = 0; i < nHoles; i++) {
            n += GM_BestBallMode_GetTeamHoleScore(nPlayer, i);
        }
    } else if (GM_GetModeType() == GM_Stableford_mode) {
        n = 0;
        for (i = 0; i < nHoles; i++) {
            n += gPlayers[nPlayer].modepoints[i];
        }
    } else {
        n = 0;
        for (i = 0; i < nHoles; i++) {
            n += gPlayers[nPlayer].strokes[i];
        }
    }
    return n;
}

// Whether the round plays every hole (in a playoff, gpGame->bInPlayoff, the answer
// bPlayoffFullRound kept from before the playoff narrowed the selection).
u8 GM_FullRoundOfGolf(void) {
    int i;
    if (gpGame->bInPlayoff) {
        return gpGame->bPlayoffFullRound;
    }
    for (i = 0; i < 18; i++) {
        if (!gpGame->bHoleSelected[i]) {
            return 0;
        }
    }
    return 1;
}

// Whether the current hole is the round's last.
u8 GM_CurrentlyOnLastHole(void) {
    u8 b = 1;
    int i;
    for (i = gpGame->nCurHole + 1; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            b = 0;
        }
    }
    return b;
}

// A course's par 5 to its index in the profile's par-5 eagle records (0..74: two to five per
// course, none on course 7), or -1 for a hole that is not one; nHole counts from 0.
// GM_UserHasEagledHole and GM_GetPar5EagleDate read the records (UserInfo_GetPar5EagleStat) and
// GM_GetGameProgress counts them. The cases are 1-based hole numbers; the records are
// numbered in the order of the courses here.
int GM_ConvertCourseAndHoleToPar5EagleIndex(int nCourse, int nHole) {
    switch (nCourse) {
    case COURSE_PEBBLE:
        switch (nHole + 1) {
        case 2: return 0;
        case 6: return 1;
        case 14: return 2;
        case 18: return 3;
        default: return -1;
        }
    case COURSE_PRINCEVILLE:
        switch (nHole + 1) {
        case 2: return 4;
        case 4: return 5;
        case 10: return 6;
        case 15: return 7;
        default: return -1;
        }
    case COURSE_SAWGRASS:
        switch (nHole + 1) {
        case 2: return 8;
        case 9: return 9;
        case 11: return 10;
        case 16: return 11;
        default: return -1;
        }
    case COURSE_BLACK_ROCK_COVE:
        switch (nHole + 1) {
        case 2: return 12;
        case 9: return 13;
        case 13: return 14;
        case 18: return 15;
        default: return -1;
        }
    case COURSE_ROYAL_BIRKDALE:
        switch (nHole + 1) {
        case 6: return 16;
        case 15: return 17;
        case 17: return 18;
        default: return -1;
        }
    case COURSE_THE_HIGHLANDS:
        switch (nHole + 1) {
        case 2: return 19;
        case 6: return 20;
        case 11: return 21;
        case 18: return 22;
        default: return -1;
        }
    case COURSE_THE_PREDATOR:
        switch (nHole + 1) {
        case 4: return 23;
        case 6: return 24;
        case 12: return 25;
        case 16: return 26;
        default: return -1;
        }
    case COURSE_SPYGLASS_HILL:
        switch (nHole + 1) {
        case 1: return 27;
        case 7: return 28;
        case 11: return 29;
        case 14: return 30;
        default: return -1;
        }
    case COURSE_POPPY_HILLS:
        switch (nHole + 1) {
        case 4: return 31;
        case 9: return 32;
        case 10: return 33;
        case 12: return 34;
        case 18: return 35;
        default: return -1;
        }
    case COURSE_SCOTTSDALE:
        switch (nHole + 1) {
        case 3: return 36;
        case 13: return 37;
        case 15: return 38;
        default: return -1;
        }
    case COURSE_SAINTANDREWS:
        switch (nHole + 1) {
        case 5: return 39;
        case 14: return 40;
        default: return -1;
        }
    case COURSE_TORREY_PINES:
        switch (nHole + 1) {
        case 6: return 41;
        case 9: return 42;
        case 13: return 43;
        case 18: return 44;
        default: return -1;
        }
    case COURSE_SAHALEE:
        switch (nHole + 1) {
        case 2: return 45;
        case 6: return 46;
        case 11: return 47;
        default: return -1;
        }
    case COURSE_EMERALD_DRAGON:
        switch (nHole + 1) {
        case 1: return 48;
        case 6: return 49;
        case 7: return 50;
        case 11: return 51;
        case 15: return 52;
        default: return -1;
        }
    case COURSE_WALLABY_CREEK:
        switch (nHole + 1) {
        case 5: return 53;
        case 8: return 54;
        case 13: return 55;
        case 18: return 56;
        default: return -1;
        }
    case COURSE_KAPALUA_PLANTATION:
        switch (nHole + 1) {
        case 5: return 57;
        case 9: return 58;
        case 15: return 59;
        case 18: return 60;
        default: return -1;
        }
    case COURSE_PINEHURST_NO_2:
        switch (nHole + 1) {
        case 4: return 61;
        case 10: return 62;
        case 16: return 63;
        default: return -1;
        }
    case COURSE_BETHPAGE_BLACK:
        switch (nHole + 1) {
        case 4: return 64;
        case 7: return 65;
        case 13: return 66;
        default: return -1;
        }
    case COURSE_BAY_HILL:
        switch (nHole + 1) {
        case 4: return 67;
        case 6: return 68;
        case 12: return 69;
        case 16: return 70;
        default: return -1;
        }
    case COURSE_PENGUIN_FALLS:
        switch (nHole + 1) {
        case 1: return 71;
        case 7: return 72;
        case 10: return 73;
        case 18: return 74;
        default: return -1;
        }
    }
    return -1;
}

// Whether save profile nSlot has eagled par 5 b (counted from 0) of course a: the record's flag
// (UserInfo_GetPar5EagleStat); 0 when the hole is not a par 5.
u8 GM_UserHasEagledHole(int nSlot, int a, int b) {
    int i = GM_ConvertCourseAndHoleToPar5EagleIndex(a, b);
    if (i != -1) {
        return UserInfo_GetPar5EagleStat(&gpSaveData[nSlot], PAR5STAT_EAGLED, i);
    }
    return 0;
}

// The date save profile nSlot eagled par 5 b of course a (UserInfo_GetPar5EagleStat); 0 when
// the hole is not a par 5.
int GM_GetPar5EagleDate(int nSlot, int a, int b) {
    int i = GM_ConvertCourseAndHoleToPar5EagleIndex(a, b);
    if (i != -1) {
        return UserInfo_GetPar5EagleStat(&gpSaveData[nSlot], PAR5STAT_DATE, i);
    }
    return 0;
}

// Whether nStrokes has reached the hole's stroke limit of 10: only with the stroke-limit option on
// (gSession.bStrokeLimit) and a mode that uses it (gpGame->bStrokeLimit); GM_PlayerTookShot then
// picks the ball up. nPlayer is not read.
u8 GM_IsShotOverLimit(int nPlayer, int nStrokes) {
    if (gSession.bStrokeLimit && gpGame->bStrokeLimit && nStrokes >= 10) {
        return 1;
    }
    return 0;
}

// Whether a player may take a mulligan: humans only, the mode allows them, and in the
// one-per-nine rule not already used.
u8 GM_CanPlayerTakeMulligan(int nPlayer) {
    if (PLR_IsAIPlayer(nPlayer)) {
        return 0;
    }
    if (Game_GetMulliganRule() == GM_MULLIGANS_NONE) {
        return 0;
    }
    if (Game_GetMulliganRule() == GM_MULLIGANS_ONE_PER_NINE && gPlayers[nPlayer].mulligan) {
        return 0;
    }
    return 1;
}

// Gives every player their mulligan back.
void GM_ClearMulliganCounters(void) {
    int i;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        PLAYER(i)->mulligan = 0;
    }
}

// The fewest players game mode nMode takes, for the front end (FE_MessageTable messages 2, 4 and
// 6): 1 for stroke play (0), 4, 5, 9, Stableford (18), 23 and 24; 2 for match play (1), skins (2)
// and 26; 4 for the team modes 19-21 (best ball, four-ball, alternate shot); speed golf (6-8) 1 or
// 2 by gpGame->nScoringType; 0 for any other mode.
int GM_GetMinPlayersForMode(int nMode) {
    switch (nMode) {
    case GM_Stroke_mode:
        return 1;
    case GM_Match_mode:
        return 2;
    case GM_Skins_mode:
        return 2;
    case GM_Laddered_mode:
        return 1;
    case GM_PlayNow_mode:
        return 1;
    case GM_SpeedGolfMatch_mode:
    case GM_SpeedGolfPoints_mode:
    case GM_SpeedGolf_mode:
        return gpGame->nScoringType == GM_SCORING_STROKES ? 1 : 2;
    case GM_Practice_mode:
        return 1;
    case GM_Stableford_mode:
        return 1;
    case GM_BestBall_mode:
        return 4;
    case GM_FourBall_mode:
        return 4;
    case GM_AlternateShot_mode:
        return 4;
    case GM_PgaTour_mode:
        return 1;
    case GM_Realtime_mode:
        return 1;
    case GM_LongDriveRace_mode:
        return 2;
    }
    return 0;
}

// Turns split screen on or off (gSession.nSplitScreen), keeping the choice in gSplitScreen, which
// modes 6, 7, 8, 22 and 26 put back as they start.
static void GM_SetSplitScreen(u8 b) {
    gSplitScreen = b;
    gSession.nSplitScreen = b;
}

// Split screen for the mode: modes 0-2 as the session has it, 6, 7 and 26 always, others never.
void GM_SetSplitScreenForMode(void) {
    switch (GM_GetModeType()) {
    case GM_SpeedGolfMatch_mode:
    case GM_SpeedGolfPoints_mode:
        GM_SetSplitScreen(1);
        return;
    case GM_LongDriveRace_mode:
        GM_SetSplitScreen(1);
        return;
    case GM_Stroke_mode:
    case GM_Match_mode:
    case GM_Skins_mode:
        if (gSession.nSplitScreen == 1) {
            GM_SetSplitScreen(1);
            return;
        }
        GM_SetSplitScreen(0);
        return;
    default:
        GM_SetSplitScreen(0);
        return;
    }
}

// The current course's folder name on the disc ("01_Peb" = Pebble Beach ...; Penguin Falls' is
// "22_Ant"), "none" past course 20. StreamManagerHole and the disc check build their data paths
// from it.
char* GM_GetCourseName(void) {
    switch (Game_GetCourse()) {
    case COURSE_PEBBLE: return "01_Peb";
    case COURSE_PRINCEVILLE: return "02_Pri";
    case COURSE_SAWGRASS: return "03_Saw";
    case COURSE_BLACK_ROCK_COVE: return "04_Vol";
    case COURSE_PENGUIN_FALLS: return "22_Ant";
    case COURSE_BETHPAGE_BLACK: return "06_Bet";
    case COURSE_ROYAL_BIRKDALE: return "07_Bir";
    case COURSE_SKILLZ: return "08_Dri";
    case COURSE_BAY_HILL: return "09_Bay";
    case COURSE_THE_PREDATOR: return "10_For";
    case COURSE_SPYGLASS_HILL: return "11_Spy";
    case COURSE_POPPY_HILLS: return "12_Pop";
    case COURSE_THE_HIGHLANDS: return "13_Hig";
    case COURSE_SCOTTSDALE: return "14_Sco";
    case COURSE_TORREY_PINES: return "15_Tor";
    case COURSE_SAINTANDREWS: return "16_Sai";
    case COURSE_SAHALEE: return "17_Sah";
    case COURSE_EMERALD_DRAGON: return "18_Jpn";
    case COURSE_WALLABY_CREEK: return "19_Aus";
    case COURSE_KAPALUA_PLANTATION: return "20_Kap";
    case COURSE_PINEHURST_NO_2: return "21_Pin";
    }
    return "none";
}

// Hole nHole's folder name (nHole counted from 0): "HOLE_01" .. "HOLE_18", in one static buffer the
// next call overwrites.
char* GameManager_GetHoleName(int nHole) {
    sprintf(lbl_80282270, "HOLE_%02d", nHole + 1);
    return lbl_80282270;
}

// Whether the mode allows the golfer's post-shot reactions (GM_ShowPostShotAnimation,
// GM_ChooseRemoveBallState): gpGame->nPostShotAnimationsMode, on by default and off in modes 6-9,
// 13-17, 22 and 26.
u8 GM_IsValidPostShotGameType(void) {
    return gpGame->nPostShotAnimationsMode != GM_ANIMS_OFF;
}

// Seconds since the session's frame count was stored in gpGame->nLastUpdateFrame (by GM_Update in game type
// 6, and by GM_RestartHole).
int GM_GetElapsedHoleTime(void) {
    return (1.0f / FRAME_RATE) * (f32)(u32)(gSession.nFrameCount - gpGame->nLastUpdateFrame);
}

// Whether the player may be given a gimme: the Gimmes option is on, not split screen, not a saved
// replay, not the demo of Pebble Beach's 18th (SESSION_DEMO_STAGED), the mode allows gimmes
// (gpGame->bGimmesAllowed), the mode's pfnHoleFinished(nPlayer, 1) does not already end the hole,
// and the ball is within half a yard (18 inches) of the pin; with more than one player the putter
// must also be in hand. Swing state 14 asks it; yes leads to state 15 (the tap-in is planned) and
// 16 (played for the player).
u8 Gimme_Allowed(int nPlayer) {
    if (!gSession.options.bGimmes) return 0;
    if (gSession.nSplitScreen) return 0;
    if (gSession.bReplay) return 0;
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) return 0;
    if (!gpGame->bGimmesAllowed) return 0;
    if (gpGame->pfnHoleFinished(nPlayer, 1)) return 0;
    if (GameAnalysis_GetCurrentDistanceToPin(nPlayer) > 0.5f) return 0;
    if (gPlayers[nPlayer].club != CLUB_PUTTER_e && gSession.nNumPlayers > 1) return 0;
    return 1;
}

// The first player to play: the one the mode picks with nobody left out.
s32 GM_GetHonors(void) {
    return gpGame->pfnGetHonors(PLAYER_NONE);
}

// The player after the first (the mode's choice run twice).
s32 GM_GetSecondHonors(void) {
    return gpGame->pfnGetHonors(gpGame->pfnGetHonors(PLAYER_NONE));
}

// Puts every set-up player's ball on their tee set's tee at the start of a hole (and on a restart):
// lie 0, the physics ball reset, the before-shot copy (estimatedBall) and the Pos/TeePosn positions at
// the tee, the golfer waiting (GS_WAIT) and the low-IQ penalty cleared.
void GM_InitBallsToTee(void) {
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    int         i;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        gPlayers[i].ball.nLie = 0;
        Physics_InitBall(&gPlayers[i].ball, &pCourse->tee[gSession.nTeeSet[i]].x, i);
        Mem_cpy(&gPlayers[i].estimatedBall, &gPlayers[i].ball, sizeof(Ball));
        LLMath_CopyVec(&pCourse->tee[gSession.nTeeSet[i]].x, gPlayers[i].Pos);
        LLMath_CopyVec(&pCourse->tee[gSession.nTeeSet[i]].x, gPlayers[i].TeePosn);
        GOLFERSTATE_Set(GS_WAIT, (u8)i);
        gPlayers[i].lastShotOB = 0;
    }
}

// When every player is waiting (in split screen, those not holed yet are sent back to their
// pre-shot state instead), the mode's pfnSetupNextGolfer callback.
void GM_SetupGolfer_IfAllWaiting(void) {
    int i;
    u8  bBusy = 0;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if ((s8)GOLFERSTATE_GetCurrentState(i) != GS_WAIT) {
            bBusy = 1;
        } else if (gSession.nSplitScreen && !PLR_HoledOut(i)) {
            GOLFERSTATE_Set(GS_PRE_SHOT, i);
            bBusy = 1;
        }
    }
    if (!bBusy) {
        gpGame->pfnSetupNextGolfer();
    }
}

// Whether the ball is out of bounds: its position is outside the course's in-bounds area
// (Ter_PointInOOBNetwork), or its physics state or lie already says so. nPlayer is not read.
u8 GM_IsBallOOB(int nPlayer, Ball* pBall) {
    if (!Ter_PointInOOBNetwork(pBall->vPos)) {
        return 1;
    }
    if (pBall->nState == PHYSICS_BALLSTATE_BallOutOfBounds_e || pBall->nLie == LIE_OUT_OF_BOUNDS_e) {
        return 1;
    }
    return 0;
}

// Picks the next playoff hole: the first time (GM_GetNeedToBuildPlayoffHoleList) the round's
// selected holes are saved as the pool (bHoleSaved); then the selection becomes one random pool
// hole other than the current one, or the current hole again when there is no other, and it becomes
// the current hole.
void GM_Pick_PlayOffHole(void) {
    int  nHoles[18];
    int  n = 0;
    int  i;
    int  nCur;
    if (GM_GetNeedToBuildPlayoffHoleList()) {
        for (i = 0; i < 18; i++) {
            gpGame->bHoleSaved[i] = gpGame->bHoleSelected[i];
        }
        GM_SetNeedToBuildPlayoffHoleList(0);
    }
    nCur = GM_GetCurrentHoleIndex();
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSaved[i] && i != nCur) {
            nHoles[n] = i;
            n++;
        }
    }
    if (n == 0) {
        GM_SelectHoleSet(HOLESELECT_NONE);
        GM_SetCurrentHole(nCur);
        GM_SelectSingleHole(nCur);
        return;
    }
    GM_SelectHoleSet(HOLESELECT_NONE);
    nCur = nHoles[Misc_RandFunc(RANDOM_GAME) % n];
    GM_SetCurrentHole(nCur);
    GM_SelectSingleHole(nCur);
}

// Whether the ball is in the hole (never in modes 13-17), setting its lie to holed: with
// Ter_Use3DCupGeometry on, when the lie already is; with it off, within half a yard of the pin.
u8 GM_CheckForBallInHole(int nPlayer) {
    TGD_TerrainInfo* pCourse;
    int         nPinSet;
    f32         dx;
    f32         dz;
    f32         fDist;
    u8          b;
    if (GM_Currently_SkillZoneMode()) {
        return 0;
    }
    pCourse = Ter_GetTGD();
    nPinSet = Game_CurrentPinSet();
    dx = gPlayers[nPlayer].ball.vPos[0] - pCourse->pin[nPinSet].x;
    dz = gPlayers[nPlayer].ball.vPos[2] - pCourse->pin[nPinSet].z;
    fDist = Math_Sqrt(dx * dx + dz * dz);
    b = Ter_Use3DCupGeometry();
    if ((b && gPlayers[nPlayer].ball.nLie == LIE_INCUP_e) || (!b && fDist < 0.5f)) {
        gPlayers[nPlayer].ball.nLie = LIE_INCUP_e;
        return 1;
    }
    return 0;
}

// Whether Target.c draws the player's ball-placement target: while the golfer is placing the ball
// (GS_PLACE_BALL), or when the mode's pfnRenderBallTarget says so.
u8 GM_RenderBallTarget(int nPlayer) {
    s8  nState = GOLFERSTATE_GetCurrentState(nPlayer);
    int b = 0;
    if (nState == GS_PLACE_BALL || gpGame->pfnRenderBallTarget(nPlayer)) {
        b = 1;
    }
    return b;
}

// When play starts (GO_vInitIG): if no save profile is active and player 1 is human, save profile 0
// is set up afresh as "USER1" (UserInfo_InitSlot). The loop before it does nothing (see inside).
void GM_SetupDefaultProfile(void) {
    int i;
    u8  bDead = 0;
    u8  bAny;
    if (gSession.bHoleFileOverride == 0) {
        // bDead is always 0 here, so this loop does nothing.
        for (i = 0; i < 18; i++) {
            if (bDead) {
                UserInfo_InitSlot(i);
            }
        }
    }
    bAny = 0;
    for (i = 0; i < SAVE_NUM_SLOTS; i++) {
        if (gpSaveData[i].bActive == 1) {
            bAny = 1;
        }
    }
    if (!bAny && !PLR_IsAIPlayer(0)) {
        UserInfo_InitSlot(0);
    }
}

// Builds the compilation course "Tiger's Dream 18" (course 22): each hole's course and hole number
// from row 0 of the 'CMPS' table (GM_CourseInfo_GetCompilationCourse,
// GM_CourseInfo_GetCompilationHole; the table counts holes from 1).
static void GM_BuildDream18(void) {
    int i;
    for (i = 0; i < 18; i++) {
        gpGame->nHoleCourse[i] = GM_CourseInfo_GetCompilationCourse(COURSE_TIGERS_DREAM_18, i);
        gpGame->nHoleNum[i] = GM_CourseInfo_GetCompilationHole(COURSE_TIGERS_DREAM_18, i) - 1;
    }
}

// Builds compilation course nCourse (24..29, Compilation 1..6: US Northwest, US Southwest, US East,
// Europe, Pacific, S. Hemisphere) from its row of the 'CMPS' table, as GM_BuildDream18 does.
static void GM_BuildRegionalRound(int nCourse) {
    int i;
    for (i = 0; i < 18; i++) {
        gpGame->nHoleCourse[i] = GM_CourseInfo_GetCompilationCourse(nCourse, i);
        gpGame->nHoleNum[i] = GM_CourseInfo_GetCompilationHole(nCourse, i) - 1;
    }
}

// Builds the "Random 18" round (course 23): two par 3s on the front nine and two on the back (not
// on neighbouring holes), then four par 5s the same way on holes still free (kept apart from each
// other only), then par 4s everywhere else. Each hole comes from a random course among the first
// nAvail entries of lbl_80184D40 (nAvail = how many of its courses any profile has unlocked) whose
// data is on the disc in the drive (DiscCheck_IsCourseOnDisc; it retries until one is); no course and hole
// twice, and no course again while another is unused. Ends on the round's first hole.
// fake match: nCourse starts at 0 though every path sets it before use; without the initializer the
// par-4 loop's registers come out differently.
void GM_BuildRandom18(void) {
    CourseList courses;
    u8  holes[18];      // the hole numbers (0..17) of the chosen par on the chosen course
    u8  bUsed[20];
    u32 slots[4];
    int nAvail = 0;
    int i;
    int k;
    u32 nCourse = 0;
    int n;
    u32 nPick;
    u32 nHole;
    int h;
    s8  nHoles;
    u8* p;

    courses = lbl_80184D40;
    for (i = 0; i < 20; i++) {
        bUsed[i] = 0;
    }
    for (i = 0; i < 20; i++) {
        for (k = 0; k < 5; k++) {
            if (COURSE_UNLOCKED(courses.a[i], k)) {
                nAvail++;
                break;
            }
        }
    }
    for (n = 0; n < 18; n++) {
        gpGame->nHoleCourse[n] = COURSE_PEBBLE;
        gpGame->nHoleNum[n] = -1;
    }

    // Par 3s.
    for (n = 0; n < 4; n++) {
    slot3:
        if (n < 2) {
            slots[n] = Misc_RandFunc(RANDOM_PRESENTATION) % 9;
        } else {
            slots[n] = Misc_RandFunc(RANDOM_PRESENTATION) % 9 + 9;
        }
        for (k = 0; k < n; k++) {
            if (slots[n] == slots[k] || slots[n] == slots[k] + 1 || slots[n] == slots[k] - 1) {
                // fake match: a retry jump, as the binary branches; structured retries untried
                goto slot3;
            }
        }
    pick3:
        nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nAvail;
        gpGame->nCurCourse = courses.a[nPick];
        gpGame->nCurHoleNum = 0;
        while (!DiscCheck_IsCourseOnDisc()) {
            nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nAvail;
            gpGame->nCurCourse = courses.a[nPick];
            gpGame->nCurHoleNum = 0;
            if (!DiscCheck_IsCourseOnDisc()) {
                bUsed[nPick] = 1;
            }
        }
        nCourse = courses.a[nPick];
        for (k = 0; k < 20; k++) {
            for (i = 0; i < SAVE_NUM_SLOTS; i++) {
                if (COURSE_UNLOCKED(k, i)) {
                    break;
                }
            }
            if (k == nPick) {
                nCourse = courses.a[nPick];
                break;
            }
        }
        p = holes;
        nHoles = 0;
        for (h = 0; h < 18; h++) {
            if (GM_GetHolePar(nCourse, h) == 3) {
                *p++ = h;
                nHoles++;
            }
        }
        // fake match: the original sign-extends the picked byte into a register of its own (the
        // (s8) of a u8); a plain s8 array read loads straight into nHole's register
        nHole = (s8)holes[Misc_RandFunc(RANDOM_PRESENTATION) % nHoles];
        for (k = 0; k < n; k++) {
            if (nCourse == gpGame->nHoleCourse[slots[k]] && nHole == gpGame->nHoleNum[slots[k]]) {
                // fake match: a retry jump, as the binary branches; structured retries untried
                goto pick3;
            }
        }
        if (bUsed[nPick] == 1) {
            for (k = 0; k < nAvail; k++) {
                if (!bUsed[k]) {
                    // fake match: a retry jump, as the binary branches; structured retries untried
                    goto pick3;
                }
            }
        }
        bUsed[nPick] = 1;
        gpGame->nHoleCourse[slots[n]] = nCourse;
        gpGame->nHoleNum[slots[n]] = nHole;
    }

    // Par 5s.
    for (n = 0; n < 4; n++) {
    slot5:
        if (n < 2) {
            slots[n] = Misc_RandFunc(RANDOM_PRESENTATION) % 9;
        } else {
            slots[n] = Misc_RandFunc(RANDOM_PRESENTATION) % 9 + 9;
        }
        if (gpGame->nHoleNum[slots[n]] != -1) {
            // fake match: a retry jump, as the binary branches; structured retries untried
            goto slot5;
        }
        for (k = 0; k < n; k++) {
            if (slots[n] == slots[k] || slots[n] == slots[k] + 1 || slots[n] == slots[k] - 1) {
                // fake match: a retry jump, as the binary branches; structured retries untried
                goto slot5;
            }
        }
    pick5:
        nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nAvail;
        gpGame->nCurCourse = courses.a[nPick];
        gpGame->nCurHoleNum = 0;
        while (!DiscCheck_IsCourseOnDisc()) {
            nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nAvail;
            gpGame->nCurCourse = courses.a[nPick];
            gpGame->nCurHoleNum = 0;
            if (!DiscCheck_IsCourseOnDisc()) {
                bUsed[nPick] = 1;
            }
        }
        nCourse = courses.a[nPick];
        p = holes;
        nHoles = 0;
        for (h = 0; h < 18; h++) {
            if (GM_GetHolePar(nCourse, h) == 5) {
                *p++ = h;
                nHoles++;
            }
        }
        nHole = (s8)holes[Misc_RandFunc(RANDOM_PRESENTATION) % nHoles];
        for (k = 0; k < n; k++) {
            if (nCourse == gpGame->nHoleCourse[slots[k]] && nHole == gpGame->nHoleNum[slots[k]]) {
                // fake match: a retry jump, as the binary branches; structured retries untried
                goto pick5;
            }
        }
        if (bUsed[nPick] == 1) {
            for (k = 0; k < nAvail; k++) {
                if (!bUsed[k]) {
                    // fake match: a retry jump, as the binary branches; structured retries untried
                    goto pick5;
                }
            }
        }
        bUsed[nPick] = 1;
        gpGame->nHoleCourse[slots[n]] = nCourse;
        gpGame->nHoleNum[slots[n]] = nHole;
    }

    // Par 4s for the rest.
    for (i = 0; i < 18; i++) {
        if (gpGame->nHoleNum[i] == -1) {
        pick4:
            nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nAvail;
            gpGame->nCurCourse = courses.a[nPick];
            gpGame->nCurHoleNum = 0;
            while (!DiscCheck_IsCourseOnDisc()) {
                nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nAvail;
                gpGame->nCurCourse = courses.a[nPick];
                gpGame->nCurHoleNum = 0;
                if (!DiscCheck_IsCourseOnDisc()) {
                    bUsed[nPick] = 1;
                }
            }
            nHoles = 0;
            nCourse = courses.a[nPick];
            p = holes;
            for (h = 0; h < 18; h++) {
                if (GM_GetHolePar(nCourse, h) == 4) {
                    *p++ = h;
                    nHoles++;
                }
            }
            nHole = (s8)holes[Misc_RandFunc(RANDOM_PRESENTATION) % nHoles];
            for (k = 0; k < i; k++) {
                if (nCourse == gpGame->nHoleCourse[k] && nHole == gpGame->nHoleNum[k]) {
                    // fake match: a retry jump, as the binary branches; structured retries untried
                    goto pick4;
                }
            }
            if (bUsed[nPick] == 1) {
                for (k = 0; k < nAvail; k++) {
                    if (!bUsed[k]) {
                        // fake match: a retry jump, as the binary branches; structured retries untried
                        goto pick4;
                    }
                }
            }
            gpGame->nHoleCourse[i] = nCourse;
            bUsed[nPick] = 1;
            gpGame->nHoleNum[i] = nHole;
        }
    }
    GM_InitializeCurrentHoleToFirstSelected();
}

// Whether the game mode is one of the skill-zone games (modes 13-17).
u8 GM_Currently_SkillZoneMode(void) {
    if (GM_GetModeType() == GM_SkillZoneTimed_mode || GM_GetModeType() == GM_SkillZoneCapture_mode
        || GM_GetModeType() == GM_SkillZoneHorse_mode || GM_GetModeType()
        == GM_SkillZoneTarget_mode ||
        GM_GetModeType() == GM_SkillZoneTargetToTarget_mode) {
        return 1;
    }
    return 0;
}

// Whether the game mode is speed golf (modes 6-8).
u8 GM_IsSpeedGolfMode(void) {
    if (GM_GetModeType() == GM_SpeedGolfMatch_mode || GM_GetModeType() == GM_SpeedGolfPoints_mode
        || GM_GetModeType() == GM_SpeedGolf_mode) {
        return 1;
    }
    return 0;
}

// The default mode callbacks GM_SetModeType installs.
static s32 GM_DefaultTargetState(int nPlayer, int nTarget) {
    return TARGETTYPE_OPEN;
}

static void GM_DefaultBonusCollected(int nPlayer, int nId) {
}

static void GM_DefaultSetTimeLeft(int nPlayer, int nTime) {
}

static s32 GM_DefaultZeroPlayer(int nPlayer) {
    return 0;
}

static u8 GM_DefaultTruePlayer(int nPlayer) {
    return 1;
}

static u8 GM_DefaultTrue(void) {
    return 1;
}

static u8 GM_DefaultFalsePlayer(int nPlayer) {
    return 0;
}

static void GM_DefaultNoOpPlayer(int nPlayer) {
}

static u8 GM_DefaultGoToPlayoff(u8 bCheck) {
    return 0;
}

static u8 GM_DefaultGameFinished(u8 bCheck) {
    return 0;
}

static u8 GM_DefaultHoleFinished(int nPlayer, u8 bCheck) {
    return 0;
}

static s32 GM_DefaultGetHonors(int a) {
    return 0;
}

static void GM_DefaultNoOp(void) {
}

// Whether GM_Pick_PlayOffHole still has to save the round's hole selection as the playoff holes
// (gpGame->bNeedToBuildPlayoffHoleList).
static u8 GM_GetNeedToBuildPlayoffHoleList(void) {
    return gpGame->bNeedToBuildPlayoffHoleList;
}

// Sends UI message 31 (no values): from GUI_Init at the start of a hole, and when the last
// pause-menu screen closes (GUI_OnControllerPresent).
void GUI_SendMessage31(void) {
    GameMsg_Send(31);
}
