// GameModeReplay.c: game mode 10, playing back a saved shot (gReplayData): the saved course, hole,
// pins, tees, wind, weather and player are put back and the shot starts again. The file ends with
// the target games' target list (gSkillZoneCups, gSkillZoneNumCups points): how many targets it
// holds, where each one is, and adding one.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"

s8 gSkillZoneNumCups;                   // how many targets gSkillZoneCups holds

static void GameModeReplay_LoadHole(void);
static void GameModeReplay_RestartHole(void);
static void GameModeReplay_StartGamePreData(void);
static void GameModeReplay_SetupNextGolfer(void);
static void GameModeReplay_RestoreWeather(void);
static u8   GameModeReplay_HoleFinished(int nPlayer, u8 bCheck);
static u8   GameModeReplay_GameFinished(u8 bCheck);
static void GameModeReplay_EndGame(void);

f32 gSkillZoneCups[40][4];              // the target games' targets (x, y, z, w = 1)

// Mode 10's setup (GM_SetModeType): this file's callbacks; the flags bPayRoundGoals,
// bAIPreshotSetup (re-plan as the swing begins), bRecordShotStats, bRecordHoleStats,
// bRecordGameStats, bDoFlyBy, bDoMidholeFlyBy (the mid-hole flyover) and bAllowCaddieTips cleared;
// one player, no mulligans, no split screen, and hole 0 of the round made current.
void GameModeReplay_Init(void) {
    gpGame->pfnInit = GameModeReplay_Init;
    gpGame->pfnSetupNextGolfer = GameModeReplay_SetupNextGolfer;
    gpGame->pfnHoleFinished = GameModeReplay_HoleFinished;
    gpGame->pfnGameFinished = GameModeReplay_GameFinished;
    gpGame->pfnStartGamePreData = GameModeReplay_StartGamePreData;
    gpGame->pfnEndGame = GameModeReplay_EndGame;
    gpGame->pfnLoadHole = GameModeReplay_LoadHole;
    gpGame->pfnRestartHole = GameModeReplay_RestartHole;
    gpGame->bPayRoundGoals = 0;
    gpGame->bAIPreshotSetup = 0;
    gpGame->bRecordShotStats = 0;
    gpGame->bRecordHoleStats = 0;
    gpGame->bRecordGameStats = 0;
    gpGame->bDoFlyBy = 0;
    gpGame->bDoMidholeFlyBy = 0;
    gpGame->bAllowCaddieTips = 0;
    gpGame->nScoringType = GM_SCORING_STROKES;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gpGame->nCurrentRound = 0;
    GM_SetCurrentHole(0);
    gSession.nSplitScreen = 0;
    gSession.nNumPlayers = 1;
}

// Mode 10's hole start (pfnLoadHole): the saved wind (direction and speed) and the saved course
// settings nGreenSpeed, nFairwaySpeed (the fairway setting) and nRough go back in
// (Physics_SetGreenSpeedByType, Physics_SetFairwaySpeedByType, Physics_SetRoughLengthByType).
static void GameModeReplay_LoadHole(void) {
    Wind_SetPhysicsWind(gReplayData.nWindDir, gReplayData.nWindSpeed);
    Physics_SetGreenSpeedByType(gReplayData.nGreenSpeed);
    Physics_SetFairwaySpeedByType(gReplayData.nFairwaySpeed);
    Physics_SetRoughLengthByType(gReplayData.nRough);
}

// Mode 10's hole restart (pfnRestartHole): the saved weather is forced again
// (GameModeReplay_RestoreWeather).
static void GameModeReplay_RestartHole(void) {
    GameModeReplay_RestoreWeather();
}

// Sets the session's pin set from the replay and returns it.
static inline s8 Replay_SetPinSet(void) {
    return gSession.nPinSet = gReplayData.nPinSet;
}

// Mode 10's round start (pfnStartGamePreData): every hole's pin set and the session's from the
// replay; the saved course with the saved hole as the only one selected; one player; the replay
// flag (gSession.bReplay) set; the saved weather option (nWeather), with its amount
// (nWeatherAmount / 100) forced for option 3; player 0's tee set.
static void GameModeReplay_StartGamePreData(void) {
    int i;
    for (i = 0; i < 18; i++) {
        gpGame->nPinSet[i] = Replay_SetPinSet();
    }
    GM_SetCurrentCourse(gReplayData.nCourse);
    GM_SelectHoleSet(0);
    GM_SelectSingleHole(gReplayData.nHole);
    Session_SetNumPlayers(1);
    gSession.bReplay = 1;
    // fake match: a no-op cast of &gSession; written plainly the address is scheduled
    // differently (96.9%)
    ((Session*)&gSession)->options.nWeather = gReplayData.nWeather;
    if (gReplayData.nWeather == WEATHER_OPTION_RAIN) {
        PlayNow_ForceWeather(gReplayData.nWeatherAmount / 100.0f);
    }
    gSession.nTeeSet[0] = gReplayData.nTeeSet;
    Replay_SetPinSet();
}

// Mode 10's next turn (pfnSetupNextGolfer): player 0 is put back as they were before the saved shot
// (golfer data, attribute changes, score, shot and swing blocks, flags, aim points, this hole's
// strokes, the ball, dropped again where it lay) with the saved club and shot type. The shot is
// then saved again (REPLAY_Save with the replay flag off, so it saves), the saved timing values,
// seed, wind and weather put back over what that save wrote, the random seed set from it, and
// player 0 switched to the pre-shot state (1).
static void GameModeReplay_SetupNextGolfer(void) {
    Ball ball;
    f32 fF08;
    f32 fF0C;
    u32 nSeed;
    s16 nWindDir;
    s16 nWindSpeed;
    s16 nF12;
    s16 nF14;

    Mem_cpy(&gPlayers[0].golfer, &gReplayData.player.golfer, sizeof(gPlayers[0].golfer));
    Mem_cpy(gPlayers[0].attrMod, gReplayData.player.attrMod, 0xC);
    // The score block, from nStrokes up to bHitObject.
    Mem_cpy(gPlayers[0].nStrokes, gReplayData.player.nStrokes, 0x1B8);
    // bHitObject up to the shot block (nClub): the flags and the round's money.
    Mem_cpy(&gPlayers[0].bHitObject, &gReplayData.player.bHitObject, 0x48);
    // The shot block, from nClub up to savedShotType.
    Mem_cpy(&gPlayers[0].nClub, &gReplayData.player.nClub, 0x5C);
    Mem_cpy(&gPlayers[0].savedShotType, &gReplayData.player.savedShotType, 4);
    // The swing data, up to its byte 0x630.
    Mem_cpy(&gPlayers[0].swing, &gReplayData.player.swing, 0x630);
    gPlayers[0].replayFlags = gReplayData.player.replayFlags;
    LLMath_CopyVec(gReplayData.player.vBall, gPlayers[0].vBall);
    LLMath_CopyVec(gReplayData.player.vPreShot, gPlayers[0].vPreShot);
    LLMath_CopyVec(gReplayData.player.vTarget, gPlayers[0].vTarget);
    LLMath_CopyVec(gReplayData.player.vTargetCopy, gPlayers[0].vTargetCopy);
    LLMath_CopyVec(gReplayData.player.originalTargetPos, gPlayers[0].originalTargetPos);
    LLMath_CopyVec(gReplayData.player.vTeePos, gPlayers[0].vTeePos);
    gPlayers[0].nStrokes[Game_CurHoleIndex()] = gReplayData.nStrokes;
    gPlayers[0].fDistance = gReplayData.player.fDistance;
    gPlayers[0].bounceDistance = gReplayData.player.bounceDistance;
    Mem_cpy(&gPlayers[0].ball, &gReplayData.player.ball, sizeof(Ball));
    Physics_InitBall(&ball, gReplayData.player.ball.vPos, 0);
    gPlayers[0].ball.pCourse = ball.pCourse;
    gPlayers[0].ball.nPlayer = 0;
    Physics_DropBall(&ball, gReplayData.player.ball.vPos);
    Character_SelectGameClub(gPlayers[0].pChar, gPlayers[0].nClub);
    Character_SelectGameShotType(gPlayers[0].pChar, gPlayers[0].nShotKind);
    gPlayers[0].swing.bUIInit = 0;
    fF08 = gReplayData.fForwardSpin;
    gSession.bReplay = 0;
    fF0C = gReplayData.fSideSpin;
    nSeed = gReplayData.nSeed;
    nWindDir = gReplayData.nWindDir;
    nWindSpeed = gReplayData.nWindSpeed;
    nF12 = gReplayData.nWeather;
    nF14 = gReplayData.nWeatherAmount;
    REPLAY_Save(0);
    gSession.bReplay = 1;
    gReplayData.fForwardSpin = fF08;
    gReplayData.fSideSpin = fF0C;
    gSession.nSeed = nSeed;
    gReplayData.nSeed = nSeed;
    gReplayData.nWindDir = nWindDir;
    gReplayData.nWindSpeed = nWindSpeed;
    gReplayData.nWeather = nF12;
    gReplayData.nWeatherAmount = nF14;
    Misc_SetSeedFunc(RANDOM_GAME, nSeed);
    GOLFERSTATE_Switch(GS_PRE_SHOT, 0);
}

// For a replay whose weather option (nWeather) is 1, 2 or 3, forces its saved weather amount
// (nWeatherAmount / 100) again (PlayNow_ForceWeather).
static void GameModeReplay_RestoreWeather(void) {
    if (gReplayData.nWeather == WEATHER_OPTION_RANDOM ||
        gReplayData.nWeather == WEATHER_OPTION_CHANGING || gReplayData.nWeather == WEATHER_OPTION_RAIN) {
        PlayNow_ForceWeather(gReplayData.nWeatherAmount / 100.0f);
    }
}

// Mode 10's hole-over test (pfnHoleFinished): always 1.
static u8 GameModeReplay_HoleFinished(int nPlayer, u8 bCheck) {
    return 1;
}

// Mode 10's game-over test (pfnGameFinished): always 1.
static u8 GameModeReplay_GameFinished(u8 bCheck) {
    return 1;
}

// Mode 10's end of game (pfnEndGame): the game loop ends (gSession.bEndLoop).
static void GameModeReplay_EndGame(void) {
    gSession.bEndLoop = 1;
}

// fake match: the original's .sdata2 has a 0.0f here (after 100.0f and before 1.0f)
// that no code loads; where it came from is unknown (a stripped function's constant would be
// stripped with it). Defined as data, kept through the linker's dead-stripping, so the file's
// constants line up.
#pragma force_active on
const f32 lbl_80284694 = 0.0f;
#pragma force_active reset

// How many targets the target games' list holds (gSkillZoneNumCups).
int GameModeSkillZoneBase_GetCupCount(void) {
    return gSkillZoneNumCups;
}

// Copies target i's position (x, y, z and w = 1, four floats) from the target games' list
// (gSkillZoneCups) to pOut.
void GameModeSkillZoneBase_GetCupPosition(int i, f32* pOut) {
    LLMath_CopyVec(gSkillZoneCups[i], pOut);
}

// Adds a target at (x, y, z) (w = 1) to the end of the target games' list and counts it. In a
// target game (GM_Currently_SkillZoneMode) each pin position the course stream brings (Ter_PinLoadCallback,
// GoTerrain.c) becomes a target. Nothing checks the list's 40 entries.
void GameModeSkillZoneBase_AddCup(f32 x, f32 y, f32 z) {
    gSkillZoneCups[gSkillZoneNumCups][0] = x;
    gSkillZoneCups[gSkillZoneNumCups][1] = y;
    gSkillZoneCups[gSkillZoneNumCups][2] = z;
    gSkillZoneCups[gSkillZoneNumCups][3] = 1.0f;
    gSkillZoneNumCups++;
}
