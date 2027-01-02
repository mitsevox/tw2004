// GameModeCore.c: the round's rules and state (gpGame): setting up a game mode, the round's courses and
// holes, scores, mulligans, the stroke limit, gimmes, honors, playoff holes and par-5 eagle records.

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

// The courses Random 18 draws its holes from.
typedef struct CourseList {
    u32 aCourses[COURSELIST_NUM_COURSES];
} CourseList;

const CourseList gRandom18Courses = {{
    COURSE_PEBBLE, COURSE_PRINCEVILLE, COURSE_SAWGRASS, COURSE_BLACK_ROCK_COVE, COURSE_PEBBLE,
    COURSE_BETHPAGE_BLACK, COURSE_ROYAL_BIRKDALE, COURSE_BAY_HILL, COURSE_THE_PREDATOR,
    COURSE_SPYGLASS_HILL, COURSE_POPPY_HILLS, COURSE_THE_HIGHLANDS, COURSE_SCOTTSDALE,
    COURSE_TORREY_PINES, COURSE_SAINTANDREWS, COURSE_SAHALEE, COURSE_JAPAN, COURSE_WALLABY_CREEK,
    COURSE_KAPALUA, COURSE_PINEHURST
}};

static GameState gGameState;
GameState* gpGame = &gGameState;
u8   gbSplitScreen;
s32  gCurrentPlayer;
static char gszHoleName[8];                 // "HOLE_01" .. "HOLE_18" (GM_GetHoleName)

static void  GM_SetSplitScreen(u8 bSplitScreen);
static void  GM_BuildDream18(void);
static void  GM_BuildCompilationCourse(int nCourse);
static void  GM_DefaultCallback_Empty(void);
static s32   GM_DefaultGetHonors(int ignore);
static u8    GM_DefaultHoleFinished(int PlayerID, u8 predict);
static u8    GM_DefaultGameFinished(u8 predict);
static u8    GM_DefaultGoToPlayoff(u8 predict);
static void  GM_DefaultPlayerCallback_Empty(int nPlayer);
static u8    GM_DefaultFalsePlayer(int nPlayer);
static u8    GM_DefaultTrue(void);
static u8    GM_DefaultTruePlayer(int nPlayer);
static s32   GM_DefaultZeroPlayer(int nPlayer);
static void  GM_DefaultSetTimer_Empty(int nPlayer, int nTime);
static void  GM_DefaultCollisionActor_Empty(int PlayerID, int actorID);
static s32   GM_DefaultGreenType(int PlayerID, int nGreenIndex);

static u8    GM_GetNeedToBuildPlayoffHoleList(void);

// Sets up game mode mode: the rule flags and the callbacks go to their defaults, then the mode's own
// setup changes the ones it needs (GM_OnlineTour_mode has no setup), then the round's holes are
// numbered as one course's 1 to 18.
void GM_SetModeType(int mode) {
    int i;
    gpGame->nMode = mode;
    gpGame->bInPlayoff = 0;
    gpGame->nPlayoffHoles = 0;
    gpGame->bCustomRound = 0;
    gpGame->bRandom18 = 0;
    gpGame->bDream18 = 0;
    gpGame->nCompilation = 0;
    gpGame->nSaveSlot = SAVE_NUM_SLOTS;
    gpGame->nCustomRound = 0;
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
    gpGame->pfnInit = GM_DefaultCallback_Empty;
    gpGame->pfnShutdown = GM_DefaultCallback_Empty;
    gpGame->pfnSetupNextGolfer = GM_DefaultCallback_Empty;
    gpGame->pfnGetHonors = GM_DefaultGetHonors;
    gpGame->pfnHoleFinished = GM_DefaultHoleFinished;
    gpGame->pfnGameFinished = GM_DefaultGameFinished;
    gpGame->pfnGoToPlayoff = GM_DefaultGoToPlayoff;
    gpGame->pfnLoadHole = GM_DefaultCallback_Empty;
    gpGame->pfnEndHole = GM_DefaultCallback_Empty;
    gpGame->pfnStartGamePreData = GM_DefaultCallback_Empty;
    gpGame->pfnStartGamePostData = GM_DefaultCallback_Empty;
    gpGame->pfnEndGame = GM_DefaultCallback_Empty;
    gpGame->pfnIsPuttForLead = GameAnalysis_IsPuttForLead;
    gpGame->pfnIsPuttForWin = GameAnalysis_IsPuttForWin;
    gpGame->pfnGetCurrentLead = GameAnalysis_GetCurrentEventLead;
    gpGame->pfnGetPotentialLead = GameAnalysis_GetPotentialEventLead;
    gpGame->pfnGetPotentialHoleResult = GameAnalysis_GetPotentialHoleResult;
    gpGame->pfnEndTurnEndHoleNotGame = GM_DefaultPlayerCallback_Empty;
    gpGame->pfnScorecardClosed = GM_DefaultCallback_Empty;
    gpGame->pfnHoledOut = GM_DefaultPlayerCallback_Empty;
    gpGame->pfnShotOverLimit = GM_DefaultPlayerCallback_Empty;
    gpGame->pfnUpdate = GM_DefaultCallback_Empty;
    gpGame->pfnRestartHole = GM_DefaultCallback_Empty;
    gpGame->pfnSwingUpdate = GM_DefaultPlayerCallback_Empty;
    gpGame->pfnResetShot = GM_DefaultPlayerCallback_Empty;
    gpGame->pfnRenderBallTarget = GM_DefaultFalsePlayer;
    gpGame->pfnCheckControllerPulled = GM_DefaultTrue;
    gpGame->pfnOKToShoot = GM_DefaultTruePlayer;
    gpGame->pfnBallCollision = GM_DefaultPlayerCallback_Empty;
    gpGame->pfnTriggerSplash = GM_DefaultZeroPlayer;
    gpGame->pfnCheckShotAwards = GM_DefaultPlayerCallback_Empty;
    gpGame->pfnEndGolferTurn = GM_DefaultPlayerCallback_Empty;
    gpGame->pfnInitialFlyByDone = GM_DefaultPlayerCallback_Empty;
    gpGame->pfnBallOOB = GM_DefaultPlayerCallback_Empty;
    gpGame->pfnMulligan = GM_DefaultPlayerCallback_Empty;
    gpGame->pfnPickTarget = GM_DefaultFalsePlayer;
    gpGame->pfnSetTimer = GM_DefaultSetTimer_Empty;
    gpGame->pfnHitBall = GM_DefaultPlayerCallback_Empty;
    gpGame->pfnPickPrevTarget = GM_DefaultFalsePlayer;
    gpGame->pfnCollisionActor = GM_DefaultCollisionActor_Empty;
    gpGame->pfnGreenType = GM_DefaultGreenType;
    gpGame->pfnPreShotInit = GM_DefaultPlayerCallback_Empty;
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

// Clears a player's record of one hole: the score, the fairway and green hit, the time, the points.
void GM_ClearPlayerHoleData(int PlayerID, int holeindex) {
    gPlayers[PlayerID].strokes[holeindex] = 0;
    gPlayers[PlayerID].putts[holeindex] = 0;
    gPlayers[PlayerID].modepoints[holeindex] = 0;
    gPlayers[PlayerID].skinwin[holeindex] = 0;
    gPlayers[PlayerID].timetaken[holeindex] = 0;
    gPlayers[PlayerID].gir[holeindex] = 0;
    gPlayers[PlayerID].fairways[holeindex] = 0;
    gpGame->bHoleCompleted[PlayerID][holeindex] = 0;
    gPlayers[PlayerID].nHolePoints[holeindex] = 0;
    gPlayers[PlayerID].holeCollisions[holeindex] = 0;
}

// A new round: clears every player slot's holes, totals and money, and marks the active profiles as
// unchanged. Every hole gets the session's pin position, or position 0 when none is chosen. The
// players set up get their mulligans back.
void GM_ClearDataForNewGame(void) {
    int     j;
    int     i;
    Player* pPlayer;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        for (j = 0; j < 18; j++) {
            GM_ClearPlayerHoleData(i, j);
        }
        pPlayer = PLAYER(i);
        for (j = 0; j < PLAYER_NUM_ROUND_SCORES; j++) {
            pPlayer->roundscore[j] = 0;
        }
        pPlayer->playercut = 0;
        pPlayer->matchwins = 0;
        pPlayer->skinwins = 0;
        pPlayer->playoffrelscore = 0;
        pPlayer->longestdrive = 0;
        pPlayer->longestputt = 0;
        pPlayer->roundEventFlag = 0;
        pPlayer->nSGPoints = PLAYER_SG_START_POINTS;
        pPlayer->nSGFlags = 0;
        pPlayer->uSGEventFlags = 0;
        for (j = 0; j < 18; j++) {
            pPlayer->nSGHoleScore[j] = 0;
        }
        GM_ClearGameBonusStats(i);
        if (gpSaveData[pPlayer->PlayerID].bActive != 0) {
            gpSaveData[pPlayer->PlayerID].bChanged = 0;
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

// Selects the holes the round plays (a GM_HoleSelectType_t) and makes the first of them the current
// hole. The par sets go by the pars of the round's holes as they are now.
void GM_SelectHoleSet(int selection) {
    int i;
    for (i = 0; i < 18; i++) {
        switch (selection) {
        case GM_HOLES_NONE:
            gpGame->bHoleSelected[i] = 0;
            break;
        case GM_HOLES_ALL:
            gpGame->bHoleSelected[i] = 1;
            break;
        case GM_HOLES_FRONT_NINE:
            if (i < 9) {
                gpGame->bHoleSelected[i] = 1;
            } else {
                gpGame->bHoleSelected[i] = 0;
            }
            break;
        case GM_HOLES_BACK_NINE:
            if (i >= 9) {
                gpGame->bHoleSelected[i] = 1;
            } else {
                gpGame->bHoleSelected[i] = 0;
            }
            break;
        case GM_HOLES_PAR5S:
            if (GM_GetHoleIndexPar(i) == 5) {
                gpGame->bHoleSelected[i] = 1;
            } else {
                gpGame->bHoleSelected[i] = 0;
            }
            break;
        case GM_HOLES_PAR4S:
            if (GM_GetHoleIndexPar(i) == 4) {
                gpGame->bHoleSelected[i] = 1;
            } else {
                gpGame->bHoleSelected[i] = 0;
            }
            break;
        case GM_HOLES_PAR3S:
            if (GM_GetHoleIndexPar(i) == 3) {
                gpGame->bHoleSelected[i] = 1;
            } else {
                gpGame->bHoleSelected[i] = 0;
            }
            break;
        case GM_HOLES_ALL_ALT:
            gpGame->bHoleSelected[i] = 1;
            break;
        }
    }
    GM_InitializeCurrentHoleToFirstSelected();
}

// Adds a hole to the round and makes the round's first hole the current one.
void GM_SelectSingleHole(int singlehole) {
    gpGame->bHoleSelected[singlehole] = 1;
    GM_InitializeCurrentHoleToFirstSelected();
}

// With no hole selected the current hole stays.
void GM_InitializeCurrentHoleToFirstSelected(void) {
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            GM_SetCurrentHole(i);
            return;
        }
    }
}

// Makes a hole of the round (0 to 17) the current one. Where the round's holes come from several
// courses, the current course changes with it.
void GM_SetCurrentHole(int nHole) {
    gpGame->nCurHole = nHole;
    gpGame->nCurHoleNum = gpGame->nHoleNum[nHole];
    if (gpGame->bCustomRound || gpGame->bRandom18 || gpGame->nCompilation || gpGame->bDream18) {
        gpGame->nCurCourse = gpGame->nHoleCourse[nHole];
    }
}

// Sets the round's course (a GM_CourseType_t). Random 18, Tiger's Dream 18 and the compilation courses
// get their list of 18 holes built; for all but Random 18 the current course is then the current
// hole's. Any other course is played as its own holes 1 to 18, except that a custom round keeps the
// holes it has.
void GM_SetCurrentCourse(int course) {
    int i;
    if (course == COURSE_RANDOM_18) {
        GM_BuildRandom18();
        gpGame->bRandom18 = 1;
        return;
    }
    gpGame->bRandom18 = 0;
    if (course == COURSE_TIGERS_DREAM_18) {
        gpGame->bDream18 = 1;
        GM_BuildDream18();
        gpGame->nCurCourse = gpGame->nHoleCourse[gpGame->nCurHole];
        return;
    }
    gpGame->bDream18 = 0;
    if (course >= COURSE_COMPILATION_1 && course < NUM_COURSES) {
        gpGame->nCompilation = course - (COURSE_COMPILATION_1 - COMPILATION_1);
        GM_BuildCompilationCourse(course);
        gpGame->nCurCourse = gpGame->nHoleCourse[gpGame->nCurHole];
    } else {
        gpGame->nCompilation = 0;
        gpGame->nCurCourse = course;
    }
    if (!gpGame->bCustomRound && !gpGame->bRandom18 && !gpGame->bDream18 && !gpGame->nCompilation) {
        for (i = 0; i < 18; i++) {
            gpGame->nHoleCourse[i] = course;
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

// Whether the current hole is the first of the selected holes. A playoff hole always is: the playoff
// selects it alone.
u8 GM_OnFirstSelectedHole(void) {
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            return i == gpGame->nCurHole;
        }
    }
    return 0;
}

// The round's mulligan rule, a GM_MulliganType_t.
int GM_GetMulligans(void) {
    return gpGame->nMulligans;
}

// The player's total for all 18 holes, counted as the mode scores them
// (GM_GetPlayerRoundScoreThroughHole).
int GM_GetPlayerRoundScore(int index) {
    return GM_GetPlayerRoundScoreThroughHole(index, 18);
}

int GM_GetPlayerRoundStrokes(int index) {
    int i;
    int total = 0;
    for (i = 0; i < 18; i++) {
        total += gPlayers[index].strokes[i];
    }
    return total;
}

// The player's strokes against par for the round's holes before the current one. With
// bIncludeCurrentHole the current hole counts too, once the player's ball is in the cup.
int GM_GetGolferRelativeCurrentScore(int PlayerID, u8 bIncludeCurrentHole) {
    int totalpar;
    int totalscore = 0;
    int i;
    int hole = gpGame->nCurHole;
    totalpar = 0;
    if (bIncludeCurrentHole && gPlayers[PlayerID].ball.lie == LIE_INCUP_e && hole < 18) {
        hole++;
    }
    for (i = 0; i < hole; i++) {
        if (gpGame->bHoleSelected[i]) {
            totalpar += GM_GetHoleIndexPar(i);
            totalscore += gPlayers[PlayerID].strokes[i];
        }
    }
    return totalscore - totalpar;
}

// The player's score to par for the whole event. In the PGA TOUR it is that of PGA_USER_ENTRANT, over all
// the rounds so far. Elsewhere it is the round's, or in a playoff playoffrelscore, which stays 0. The 0 at
// the end is for a mode whose setup leaves nCurrentRound alone, such as the lessons, after the second or a
// later round of a tour event.
int GM_GetGolferRelativeCumulativeScore(int PlayerID, u8 bIncludeCurrentHole) {
    if (GM_Currently_PgaTourMode()) {
        return GM_PgaTourSim_GetRelativeScoreFromEntrantID(PlayerID, PGA_USER_ENTRANT, bIncludeCurrentHole);
    }
    if (gpGame->bInPlayoff) {
        return gPlayers[PlayerID].playoffrelscore;
    }
    if (gpGame->nCurrentRound < gpGame->nNumRoundsToPlay) {
        return GM_GetGolferRelativeCurrentScore(PlayerID, bIncludeCurrentHole);
    }
    return 0;
}

// The player's total for the round's first holeNum holes, as the mode scores them: the team's better
// score on each hole in best ball, points in Stableford, strokes in every other mode.
int GM_GetPlayerRoundScoreThroughHole(int index, int holeNum) {
    int total;
    int i;
    if (GM_GetModeType() == GM_BestBall_mode) {
        total = 0;
        for (i = 0; i < holeNum; i++) {
            total += GM_BestBallMode_GetTeamHoleScore(index, i);
        }
    } else if (GM_GetModeType() == GM_Stableford_mode) {
        total = 0;
        for (i = 0; i < holeNum; i++) {
            total += gPlayers[index].modepoints[i];
        }
    } else {
        total = 0;
        for (i = 0; i < holeNum; i++) {
            total += gPlayers[index].strokes[i];
        }
    }
    return total;
}

// Whether the round plays all 18 holes. During a playoff it answers for the round before it.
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

// Whether no hole of the round comes after the current one.
u8 GM_CurrentlyOnLastHole(void) {
    u8 wasLastHole = 1;
    int j;
    for (j = gpGame->nCurHole + 1; j < 18; j++) {
        if (gpGame->bHoleSelected[j]) {
            wasLastHole = 0;
        }
    }
    return wasLastHole;
}

// The number the save profile keeps a par 5's eagle under (0 to SAVE_NUM_PAR5S - 1), or -1 when the hole
// is not a par 5. hole counts from 0, the cases below from 1.
int GM_ConvertCourseAndHoleToPar5EagleIndex(int eCourse, int hole) {
    switch (eCourse) {
    case COURSE_PEBBLE:
        switch (hole + 1) {
        case 2: return 0;
        case 6: return 1;
        case 14: return 2;
        case 18: return 3;
        default: return -1;
        }
    case COURSE_PRINCEVILLE:
        switch (hole + 1) {
        case 2: return 4;
        case 4: return 5;
        case 10: return 6;
        case 15: return 7;
        default: return -1;
        }
    case COURSE_SAWGRASS:
        switch (hole + 1) {
        case 2: return 8;
        case 9: return 9;
        case 11: return 10;
        case 16: return 11;
        default: return -1;
        }
    case COURSE_BLACK_ROCK_COVE:
        switch (hole + 1) {
        case 2: return 12;
        case 9: return 13;
        case 13: return 14;
        case 18: return 15;
        default: return -1;
        }
    case COURSE_ROYAL_BIRKDALE:
        switch (hole + 1) {
        case 6: return 16;
        case 15: return 17;
        case 17: return 18;
        default: return -1;
        }
    case COURSE_THE_HIGHLANDS:
        switch (hole + 1) {
        case 2: return 19;
        case 6: return 20;
        case 11: return 21;
        case 18: return 22;
        default: return -1;
        }
    case COURSE_THE_PREDATOR:
        switch (hole + 1) {
        case 4: return 23;
        case 6: return 24;
        case 12: return 25;
        case 16: return 26;
        default: return -1;
        }
    case COURSE_SPYGLASS_HILL:
        switch (hole + 1) {
        case 1: return 27;
        case 7: return 28;
        case 11: return 29;
        case 14: return 30;
        default: return -1;
        }
    case COURSE_POPPY_HILLS:
        switch (hole + 1) {
        case 4: return 31;
        case 9: return 32;
        case 10: return 33;
        case 12: return 34;
        case 18: return 35;
        default: return -1;
        }
    case COURSE_SCOTTSDALE:
        switch (hole + 1) {
        case 3: return 36;
        case 13: return 37;
        case 15: return 38;
        default: return -1;
        }
    case COURSE_SAINTANDREWS:
        switch (hole + 1) {
        case 5: return 39;
        case 14: return 40;
        default: return -1;
        }
    case COURSE_TORREY_PINES:
        switch (hole + 1) {
        case 6: return 41;
        case 9: return 42;
        case 13: return 43;
        case 18: return 44;
        default: return -1;
        }
    case COURSE_SAHALEE:
        switch (hole + 1) {
        case 2: return 45;
        case 6: return 46;
        case 11: return 47;
        default: return -1;
        }
    case COURSE_JAPAN:
        switch (hole + 1) {
        case 1: return 48;
        case 6: return 49;
        case 7: return 50;
        case 11: return 51;
        case 15: return 52;
        default: return -1;
        }
    case COURSE_WALLABY_CREEK:
        switch (hole + 1) {
        case 5: return 53;
        case 8: return 54;
        case 13: return 55;
        case 18: return 56;
        default: return -1;
        }
    case COURSE_KAPALUA:
        switch (hole + 1) {
        case 5: return 57;
        case 9: return 58;
        case 15: return 59;
        case 18: return 60;
        default: return -1;
        }
    case COURSE_PINEHURST:
        switch (hole + 1) {
        case 4: return 61;
        case 10: return 62;
        case 16: return 63;
        default: return -1;
        }
    case COURSE_BETHPAGE_BLACK:
        switch (hole + 1) {
        case 4: return 64;
        case 7: return 65;
        case 13: return 66;
        default: return -1;
        }
    case COURSE_BAY_HILL:
        switch (hole + 1) {
        case 4: return 67;
        case 6: return 68;
        case 12: return 69;
        case 16: return 70;
        default: return -1;
        }
    case COURSE_PENGUIN_FALLS:
        switch (hole + 1) {
        case 1: return 71;
        case 7: return 72;
        case 10: return 73;
        case 18: return 74;
        default: return -1;
        }
    }
    return -1;
}

// Whether save profile userID has eagled a par 5 (hole counts from 0); 0 for any other hole.
u8 GM_UserHasEagledHole(int userID, int eCourse, int hole) {
    int par5Index = GM_ConvertCourseAndHoleToPar5EagleIndex(eCourse, hole);
    if (par5Index != -1) {
        return UserInfo_GetPar5EagleStat(&gpSaveData[userID], PAR5STAT_EAGLED, par5Index);
    }
    return 0;
}

// The day save profile userID last eagled a par 5 (hole counts from 0); 0 for any other hole.
int GM_GetPar5EagleDate(int userID, int eCourse, int hole) {
    int par5Index = GM_ConvertCourseAndHoleToPar5EagleIndex(eCourse, hole);
    if (par5Index != -1) {
        return UserInfo_GetPar5EagleStat(&gpSaveData[userID], PAR5STAT_DATE, par5Index);
    }
    return 0;
}

// Whether a hole is given up after this many strokes: both the player's option and the mode have to ask
// for the limit. PlayerID is not read.
u8 GM_IsShotOverLimit(int PlayerID, int strokes) {
    if (gSession.bStrokeLimit && gpGame->bStrokeLimit && strokes >= GM_STROKE_LIMIT) {
        return 1;
    }
    return 0;
}

// Whether a player may take a mulligan: never a CPU player, and under the one-per-nine rule only while
// this nine's is unused.
u8 GM_CanPlayerTakeMulligan(int PlayerID) {
    if (PLR_IsAIPlayer(PlayerID)) {
        return 0;
    }
    if (GM_GetMulligans() == GM_MULLIGANS_NONE) {
        return 0;
    }
    if (GM_GetMulligans() == GM_MULLIGANS_ONE_PER_NINE && gPlayers[PlayerID].mulligan) {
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

// The fewest players a game mode needs, for the menus; 0 for the modes not listed here. For speed golf it
// depends on how the mode set up last scores, which need not be the mode asked about.
int GM_GetMinPlayersForMode(int mode) {
    switch (mode) {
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

// Turns split screen on or off. gbSplitScreen keeps the choice, which speed golf and the long-drive modes
// put back as they are set up.
static void GM_SetSplitScreen(u8 bSplitScreen) {
    gbSplitScreen = bSplitScreen;
    gSession.nSplitScreen = bSplitScreen;
}

// Two-player speed golf and the long-drive race are always in split screen. Stroke play, match play and
// skins keep it while nSplitScreen is 1 and otherwise turn it off. No other mode has it.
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

// The current course's folder on the disc.
char* GM_GetCourseName(void) {
    switch (Game_GetCourse()) {
    case COURSE_PEBBLE: return "01_Peb";
    case COURSE_PRINCEVILLE: return "02_Pri";
    case COURSE_SAWGRASS: return "03_Saw";
    case COURSE_BLACK_ROCK_COVE:  return "04_Vol";
    case COURSE_PENGUIN_FALLS: return "22_Ant";
    case COURSE_BETHPAGE_BLACK:  return "06_Bet";
    case COURSE_ROYAL_BIRKDALE: return "07_Bir";
    case COURSE_SKILLZ:  return "08_Dri";
    case COURSE_BAY_HILL:  return "09_Bay";
    case COURSE_THE_PREDATOR:  return "10_For";
    case COURSE_SPYGLASS_HILL: return "11_Spy";
    case COURSE_POPPY_HILLS: return "12_Pop";
    case COURSE_THE_HIGHLANDS: return "13_Hig";
    case COURSE_SCOTTSDALE: return "14_Sco";
    case COURSE_TORREY_PINES: return "15_Tor";
    case COURSE_SAINTANDREWS: return "16_Sai";
    case COURSE_SAHALEE: return "17_Sah";
    case COURSE_JAPAN: return "18_Jpn";
    case COURSE_WALLABY_CREEK: return "19_Aus";
    case COURSE_KAPALUA: return "20_Kap";
    case COURSE_PINEHURST: return "21_Pin";
    }
    return "none";
}

// The folder of a hole (counted from 0) in its course's folder. The next call overwrites the answer.
char* GM_GetHoleName(int hole) {
    sprintf(gszHoleName, "HOLE_%02d", hole + 1);
    return gszHoleName;
}

// Whether the golfers react to their shots: not in speed golf, practice, the target games or the
// long-drive modes.
u8 GM_IsValidPostShotGameType(void) {
    return gpGame->nPostShotAnimationsMode != GM_ANIMS_OFF;
}

// Seconds since GM_Update last ran or the hole was restarted, not since the hole began: GM_Update runs on
// every frame of play, so the answer is then 0.
int GM_GetElapsedHoleTime(void) {
    return (1.0f / FRAME_RATE) * (f32)(u32)(gSession.nFrameCount - gpGame->nLastUpdateFrame);
}

// Whether the player's ball, at rest, is given a gimme: the option and the mode allow it, the mode does not
// call the hole finished yet, and the ball is within half a yard of the pin. With more than one player
// the putter has to be in hand. Never in split screen, a saved replay or the staged demo.
u8 GM_CanPlayerTapIn(int PlayerID) {
    if (!gSession.options.bGimmes) return 0;
    if (gSession.nSplitScreen) return 0;
    if (gSession.bReplay) return 0;
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) return 0;
    if (!gpGame->bGimmesAllowed) return 0;
    if (gpGame->pfnHoleFinished(PlayerID, 1)) return 0;
    if (GameAnalysis_GetCurrentDistanceToPin(PlayerID) > 0.5f) return 0;
    if (gPlayers[PlayerID].club != CLUB_PUTTER_e && gSession.nNumPlayers > 1) return 0;
    return 1;
}

// The player to play next.
s32 GM_GetHonors(void) {
    return gpGame->pfnGetHonors(PLAYER_NONE);
}

// The player who would play next if the one GM_GetHonors names were left out.
s32 GM_GetSecondHonors(void) {
    return gpGame->pfnGetHonors(gpGame->pfnGetHonors(PLAYER_NONE));
}

// Puts every player and their ball on the tee they play from, as a hole starts or restarts.
void GM_InitBallsToTee(void) {
    TGD_TerrainInfo* pTerrainGameData = Ter_GetTGD();
    int i;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        gPlayers[i].ball.lie = LIE_TEE_e;
        Physics_InitBall(&gPlayers[i].ball, &pTerrainGameData->tee[gSession.nTeeSet[i]].x, i);
        Mem_cpy(&gPlayers[i].estimatedBall, &gPlayers[i].ball, sizeof(PhysicsBall_t));
        LLMath_CopyVec(&pTerrainGameData->tee[gSession.nTeeSet[i]].x, gPlayers[i].Pos);
        LLMath_CopyVec(&pTerrainGameData->tee[gSession.nTeeSet[i]].x, gPlayers[i].TeePosn);
        GOLFERSTATE_Set(GS_WAIT, (u8)i);
        gPlayers[i].lastShotOB = 0;
    }
}

// Starts the next golfer's turn once nobody is playing. In split screen a waiting golfer who has not
// holed out goes straight on to the next shot instead.
void GM_SetupGolfer_IfAllWaiting(void) {
    int i;
    u8  golferReadyToPlay = 0;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if ((s8)GOLFERSTATE_GetCurrentState(i) != GS_WAIT) {
            golferReadyToPlay = 1;
        } else if (gSession.nSplitScreen && !PLR_HoledOut(i)) {
            GOLFERSTATE_Set(GS_PRE_SHOT, i);
            golferReadyToPlay = 1;
        }
    }
    if (!golferReadyToPlay) {
        gpGame->pfnSetupNextGolfer();
    }
}

// Whether a ball is out of bounds: outside the hole's in-bounds outlines, or already ruled so by its
// state or lie. PlayerID is not read.
u8 GM_IsBallOOB(int PlayerID, PhysicsBall_t* ball) {
    if (!Ter_PointInOOBNetwork(ball->location)) {
        return 1;
    }
    if (ball->state == PHYSICS_BALLSTATE_BallOutOfBounds_e || ball->lie == LIE_OUT_OF_BOUNDS_e) {
        return 1;
    }
    return 0;
}

// Makes a random hole of the round the next playoff hole, the only one selected. It is not the hole just
// played, unless the round has no other. The round's own holes are kept in bHoleSaved as the first
// playoff hole is picked.
void GM_Pick_PlayOffHole(void) {
    int holeNums[18];
    int numSelected = 0;
    int i;
    int newHole;
    int prevHole;
    if (GM_GetNeedToBuildPlayoffHoleList()) {
        for (i = 0; i < 18; i++) {
            gpGame->bHoleSaved[i] = gpGame->bHoleSelected[i];
        }
        GM_SetNeedToBuildPlayoffHoleList(0);
    }
    prevHole = GM_GetCurrentHoleIndex();
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSaved[i] && i != prevHole) {
            holeNums[numSelected] = i;
            numSelected++;
        }
    }
    if (numSelected == 0) {
        GM_SelectHoleSet(GM_HOLES_NONE);
        GM_SetCurrentHole(prevHole);
        GM_SelectSingleHole(prevHole);
        return;
    }
    GM_SelectHoleSet(GM_HOLES_NONE);
    newHole = holeNums[Misc_RandFunc(RANDOM_GAME) % numSelected];
    GM_SetCurrentHole(newHole);
    GM_SelectSingleHole(newHole);
}

// Whether the player's ball is in the hole. Where the cup is real geometry the ball has to have dropped
// into it; where it is not, a ball within half a yard of the pin counts, and its lie becomes LIE_INCUP_e.
// Always 0 in the target games.
u8 GM_CheckForBallInHole(int PlayerID) {
    TGD_TerrainInfo* pTerrainGameData;
    int nPinSet;
    f32 x;
    f32 y;
    f32 dist;
    u8  use3dcup;
    if (GM_Currently_SkillZoneMode()) {
        return 0;
    }
    pTerrainGameData = Ter_GetTGD();
    nPinSet = Game_CurrentPinSet();
    x = gPlayers[PlayerID].ball.location[0] - pTerrainGameData->pin[nPinSet].x;
    y = gPlayers[PlayerID].ball.location[2] - pTerrainGameData->pin[nPinSet].z;
    dist = Math_Sqrt(x * x + y * y);
    use3dcup = Ter_Use3DCupGeometry();
    if ((use3dcup && gPlayers[PlayerID].ball.lie == LIE_INCUP_e) || (!use3dcup && dist < 0.5f)) {
        gPlayers[PlayerID].ball.lie = LIE_INCUP_e;
        return 1;
    }
    return 0;
}

// Whether to draw the target that shows where the player will put the ball down: while the golfer places
// it. The mode can ask for it at other times too, but none does.
u8 GM_RenderBallTarget(int PlayerID) {
    s8  currentState = GOLFERSTATE_GetCurrentState(PlayerID);
    int bRender = 0;
    if (currentState == GS_PLACE_BALL || gpGame->pfnRenderBallTarget(PlayerID)) {
        bRender = 1;
    }
    return bRender;
}

// As play starts with no active save profile and a human as the first player, gives that player a fresh
// profile, "USER1".
void GM_SetupDefaultProfile(void) {
    int i;
    u8  bInitAll = 0;
    u8  bAnyActive;
    if (gSession.bHoleFileOverride == 0) {
        // bInitAll is always 0, so this loop does nothing.
        for (i = 0; i < 18; i++) {
            if (bInitAll) {
                UserInfo_InitSlot(i);
            }
        }
    }
    bAnyActive = 0;
    for (i = 0; i < SAVE_NUM_SLOTS; i++) {
        if (gpSaveData[i].bActive == 1) {
            bAnyActive = 1;
        }
    }
    if (!bAnyActive && !PLR_IsAIPlayer(0)) {
        UserInfo_InitSlot(0);
    }
}

// Fills in the 18 holes of Tiger's Dream 18 from the compilation table, which counts holes from 1.
static void GM_BuildDream18(void) {
    int i;
    for (i = 0; i < 18; i++) {
        gpGame->nHoleCourse[i] = GM_CourseInfo_GetCompilationCourse(COURSE_TIGERS_DREAM_18, i);
        gpGame->nHoleNum[i] = GM_CourseInfo_GetCompilationHole(COURSE_TIGERS_DREAM_18, i) - 1;
    }
}

// The same for a compilation course, COURSE_COMPILATION_1 to COURSE_COMPILATION_6.
static void GM_BuildCompilationCourse(int nCourse) {
    int i;
    for (i = 0; i < 18; i++) {
        gpGame->nHoleCourse[i] = GM_CourseInfo_GetCompilationCourse(nCourse, i);
        gpGame->nHoleNum[i] = GM_CourseInfo_GetCompilationHole(nCourse, i) - 1;
    }
}

// Whether course c is unlocked, in save profile k or for every profile.
#define COURSE_UNLOCKED(c, k) (gpSaveData[k].aCourseUnlocked[c] || gpPasswordUnlocks->aCourseUnlocked[c])

// Draws the 18 holes of a Random 18 round: a par 3 in two places on each nine, then a par 5 in two free
// places on each, and par 4s everywhere else. No two of the par 3s are next to each other, nor two of the
// par 5s. Only courses on the disc in the drive are drawn, a hole comes up once at most, and an entry of
// the course list comes up again only after all of them have been tried. The courses drawn from are the
// list's first nNumUnlocked, unlocked or not.
void GM_BuildRandom18(void) {
    CourseList courses;
    u8  aHoles[18];     // the drawn course's holes of the par wanted
    u8  aUsed[COURSELIST_NUM_COURSES];
    u32 aSlots[4];      // where in the round the four par 3s, then the four par 5s, go
    int nNumUnlocked = 0;
    int i;
    int k;
    u32 nCourse = 0;
    int j;
    u32 nPick;
    u32 nPickedHole;
    int nHole;
    s8  nHoles;
    u8* pHole;

    courses = gRandom18Courses;
    for (i = 0; i < COURSELIST_NUM_COURSES; i++) {
        aUsed[i] = 0;
    }
    for (i = 0; i < COURSELIST_NUM_COURSES; i++) {
        for (k = 0; k < SAVE_NUM_SLOTS; k++) {
            if (COURSE_UNLOCKED(courses.aCourses[i], k)) {
                nNumUnlocked++;
                break;
            }
        }
    }
    for (j = 0; j < 18; j++) {
        gpGame->nHoleCourse[j] = 0;
        gpGame->nHoleNum[j] = -1;
    }

    // Par 3s.
    for (j = 0; j < 4; j++) {
    slot3:
        if (j < 2) {
            aSlots[j] = Misc_RandFunc(RANDOM_PRESENTATION) % 9;
        } else {
            aSlots[j] = Misc_RandFunc(RANDOM_PRESENTATION) % 9 + 9;
        }
        for (k = 0; k < j; k++) {
            if (aSlots[j] == aSlots[k] || aSlots[j] == aSlots[k] + 1 || aSlots[j] == aSlots[k] - 1) {
                goto slot3;
            }
        }
    pick3:
        nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nNumUnlocked;
        gpGame->nCurCourse = courses.aCourses[nPick];
        gpGame->nCurHoleNum = 0;
        while (!DiscCheck_IsCourseOnDisc()) {
            nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nNumUnlocked;
            gpGame->nCurCourse = courses.aCourses[nPick];
            gpGame->nCurHoleNum = 0;
            if (!DiscCheck_IsCourseOnDisc()) {
                aUsed[nPick] = 1;
            }
        }
        nCourse = courses.aCourses[nPick];
        for (k = 0; k < COURSELIST_NUM_COURSES; k++) {
            for (i = 0; i < SAVE_NUM_SLOTS; i++) {
                if (COURSE_UNLOCKED(k, i)) {
                    break;
                }
            }
            if (k == nPick) {
                nCourse = courses.aCourses[nPick];
                break;
            }
        }
        pHole = aHoles;
        nHoles = 0;
        for (nHole = 0; nHole < 18; nHole++) {
            if (GM_GetHolePar(nCourse, nHole) == 3) {
                *pHole++ = nHole;
                nHoles++;
            }
        }
        nPickedHole = (s8)aHoles[Misc_RandFunc(RANDOM_PRESENTATION) % nHoles];
        for (k = 0; k < j; k++) {
            if (nCourse == gpGame->nHoleCourse[aSlots[k]] && nPickedHole == gpGame->nHoleNum[aSlots[k]]) {
                goto pick3;
            }
        }
        if (aUsed[nPick] == 1) {
            for (k = 0; k < nNumUnlocked; k++) {
                if (!aUsed[k]) {
                    goto pick3;
                }
            }
        }
        aUsed[nPick] = 1;
        gpGame->nHoleCourse[aSlots[j]] = nCourse;
        gpGame->nHoleNum[aSlots[j]] = nPickedHole;
    }

    // Par 5s.
    for (j = 0; j < 4; j++) {
    slot5:
        if (j < 2) {
            aSlots[j] = Misc_RandFunc(RANDOM_PRESENTATION) % 9;
        } else {
            aSlots[j] = Misc_RandFunc(RANDOM_PRESENTATION) % 9 + 9;
        }
        if (gpGame->nHoleNum[aSlots[j]] != -1) {
            goto slot5;
        }
        for (k = 0; k < j; k++) {
            if (aSlots[j] == aSlots[k] || aSlots[j] == aSlots[k] + 1 || aSlots[j] == aSlots[k] - 1) {
                goto slot5;
            }
        }
    pick5:
        nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nNumUnlocked;
        gpGame->nCurCourse = courses.aCourses[nPick];
        gpGame->nCurHoleNum = 0;
        while (!DiscCheck_IsCourseOnDisc()) {
            nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nNumUnlocked;
            gpGame->nCurCourse = courses.aCourses[nPick];
            gpGame->nCurHoleNum = 0;
            if (!DiscCheck_IsCourseOnDisc()) {
                aUsed[nPick] = 1;
            }
        }
        nCourse = courses.aCourses[nPick];
        pHole = aHoles;
        nHoles = 0;
        for (nHole = 0; nHole < 18; nHole++) {
            if (GM_GetHolePar(nCourse, nHole) == 5) {
                *pHole++ = nHole;
                nHoles++;
            }
        }
        nPickedHole = (s8)aHoles[Misc_RandFunc(RANDOM_PRESENTATION) % nHoles];
        for (k = 0; k < j; k++) {
            if (nCourse == gpGame->nHoleCourse[aSlots[k]] && nPickedHole == gpGame->nHoleNum[aSlots[k]]) {
                goto pick5;
            }
        }
        if (aUsed[nPick] == 1) {
            for (k = 0; k < nNumUnlocked; k++) {
                if (!aUsed[k]) {
                    goto pick5;
                }
            }
        }
        aUsed[nPick] = 1;
        gpGame->nHoleCourse[aSlots[j]] = nCourse;
        gpGame->nHoleNum[aSlots[j]] = nPickedHole;
    }

    // Par 4s for the rest.
    for (i = 0; i < 18; i++) {
        if (gpGame->nHoleNum[i] == -1) {
        pick4:
            nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nNumUnlocked;
            gpGame->nCurCourse = courses.aCourses[nPick];
            gpGame->nCurHoleNum = 0;
            while (!DiscCheck_IsCourseOnDisc()) {
                nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nNumUnlocked;
                gpGame->nCurCourse = courses.aCourses[nPick];
                gpGame->nCurHoleNum = 0;
                if (!DiscCheck_IsCourseOnDisc()) {
                    aUsed[nPick] = 1;
                }
            }
            nHoles = 0;
            nCourse = courses.aCourses[nPick];
            pHole = aHoles;
            for (nHole = 0; nHole < 18; nHole++) {
                if (GM_GetHolePar(nCourse, nHole) == 4) {
                    *pHole++ = nHole;
                    nHoles++;
                }
            }
            nPickedHole = (s8)aHoles[Misc_RandFunc(RANDOM_PRESENTATION) % nHoles];
            for (k = 0; k < i; k++) {
                if (nCourse == gpGame->nHoleCourse[k] && nPickedHole == gpGame->nHoleNum[k]) {
                    goto pick4;
                }
            }
            if (aUsed[nPick] == 1) {
                for (k = 0; k < nNumUnlocked; k++) {
                    if (!aUsed[k]) {
                        goto pick4;
                    }
                }
            }
            gpGame->nHoleCourse[i] = nCourse;
            aUsed[nPick] = 1;
            gpGame->nHoleNum[i] = nPickedHole;
        }
    }
    GM_InitializeCurrentHoleToFirstSelected();
}

// Whether the game mode is one of the target games.
u8 GM_Currently_SkillZoneMode(void) {
    if (GM_GetModeType() == GM_SkillZoneTimed_mode || GM_GetModeType() == GM_SkillZoneCapture_mode ||
        GM_GetModeType() == GM_SkillZoneHorse_mode || GM_GetModeType() == GM_SkillZoneTarget_mode ||
        GM_GetModeType() == GM_SkillZoneTargetToTarget_mode) {
        return 1;
    }
    return 0;
}

u8 GM_IsSpeedGolfMode(void) {
    if (GM_GetModeType() == GM_SpeedGolfMatch_mode || GM_GetModeType() == GM_SpeedGolfPoints_mode ||
        GM_GetModeType() == GM_SpeedGolf_mode) {
        return 1;
    }
    return 0;
}

// The default mode callbacks GM_SetModeType installs.
static s32 GM_DefaultGreenType(int PlayerID, int nGreenIndex) {
    return TARGETTYPE_OPEN;
}

static void GM_DefaultCollisionActor_Empty(int PlayerID, int actorID) {
}

static void GM_DefaultSetTimer_Empty(int nPlayer, int nTime) {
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

static void GM_DefaultPlayerCallback_Empty(int nPlayer) {
}

static u8 GM_DefaultGoToPlayoff(u8 predict) {
    return 0;
}

static u8 GM_DefaultGameFinished(u8 predict) {
    return 0;
}

static u8 GM_DefaultHoleFinished(int PlayerID, u8 predict) {
    return 0;
}

static s32 GM_DefaultGetHonors(int ignore) {
    return 0;
}

static void GM_DefaultCallback_Empty(void) {
}

// Whether the playoff still has to take its holes from the round's (GM_Pick_PlayOffHole).
static u8 GM_GetNeedToBuildPlayoffHoleList(void) {
    return gpGame->bNeedToBuildPlayoffHoleList;
}

// Tells the HUD that no controller is missing, as a hole starts or restarts. GUI_OnControllerPresent would
// send it too, when the last pulled controller is back, but no controller is ever marked as pulled.
void GUI_SendControllersPresent(void) {
    GameMsg_Send(GAMEMSG_CONTROLLERS_PRESENT);
}
