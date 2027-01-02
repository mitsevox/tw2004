// GameMode_Replay.c: game mode 10, playing back a saved shot (gReplayData). The course, hole, wind,
// weather and player are put back as they were when it was saved, the shot is played again, and the
// round ends.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"

static void GameModeReplay_LoadHole(void);
static void GameModeReplay_RestartHole(void);
static void GameModeReplay_StartGamePreData(void);
static void GameModeReplay_SetupNextGolfer(void);
static void GameModeReplay_RestoreWeather(void);
static u8   GameModeReplay_HoleFinished(int PlayerID, u8 predict);
static u8   GameModeReplay_GameFinished(u8 predict);
static void GameModeReplay_EndGame(void);

// Game mode 10, a replay, starts (GM_SetModeType): this file's callbacks and one player. No
// statistics, round goals, planning the shot again as the swing begins, mulligans, flyovers or caddie
// tips.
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

// The hole starts (pfnLoadHole): the saved wind, and the saved greens, fairways and rough.
static void GameModeReplay_LoadHole(void) {
    Wind_SetPhysicsWind(gReplayData.nWindSpeed, gReplayData.nWindDir);
    Physics_SetGreenSpeedByType(gReplayData.nGreenSpeed);
    Physics_SetFairwaySpeedByType(gReplayData.nFairwaySpeed);
    Physics_SetRoughLengthByType(gReplayData.nRough);
}

static void GameModeReplay_RestartHole(void) {
    GameModeReplay_RestoreWeather();
}

// The round starts (pfnStartGamePreData): a round of just the saved hole, with its pin, tee and
// weather.
static void GameModeReplay_StartGamePreData(void) {
    int j;
    for (j = 0; j < 18; j++) {
        gpGame->nPinSet[j] = gSession.nPinSet = gReplayData.nPinSet;
    }
    GM_SetCurrentCourse(gReplayData.nCourse);
    GM_SelectHoleSet(GM_HOLES_NONE);
    GM_SelectSingleHole(gReplayData.nHole);
    Session_SetNumberOfPlayers(1);
    gSession.bReplay = 1;
    gSession.options.nWeather = gReplayData.nWeather;
    if (gSession.options.nWeather == WEATHER_OPTION_RAIN) {
        PlayNow_ForceWeather(gReplayData.nWeatherAmount / 100.0f);
    }
    gSession.nTeeSet[0] = gReplayData.nTeeSet;
    gSession.nPinSet = gReplayData.nPinSet;
}

// The next turn (pfnSetupNextGolfer): player 0 is put back as they were before the saved shot and
// goes to the pre-shot state, with the saved random seed.
static void GameModeReplay_SetupNextGolfer(void) {
    PhysicsBall_t tempBall;
    f32 saveForwardSPin;
    f32 saveSideSpin;
    u32 saveRandomSeed;
    s16 saveWind;
    s16 saveWindSpeed;
    s16 saveWeather;
    s16 saveRainIntensity;

    Mem_cpy(&gPlayers[0].data, &gReplayData.player.data, sizeof(gPlayers[0].data));
    Mem_cpy(gPlayers[0].modStats, gReplayData.player.modStats, sizeof(gPlayers[0].modStats));
    // The scores and the round's statistics.
    Mem_cpy(gPlayers[0].strokes, gReplayData.player.strokes, PLAYER_SPAN_SIZE(strokes, hitObstacle));
    // What the player has hit on this shot and hole, and the round's money.
    Mem_cpy(&gPlayers[0].hitObstacle, &gReplayData.player.hitObstacle, PLAYER_SPAN_SIZE(hitObstacle, club));
    // The shot being set up.
    Mem_cpy(&gPlayers[0].club, &gReplayData.player.club, PLAYER_SPAN_SIZE(club, savedShotType));
    Mem_cpy(&gPlayers[0].savedShotType, &gReplayData.player.savedShotType, sizeof(gPlayers[0].savedShotType));
    Mem_cpy(&gPlayers[0].swing, &gReplayData.player.swing, sizeof(gPlayers[0].swing));
    gPlayers[0].replayFlags = gReplayData.player.replayFlags;
    LLMath_CopyVec(gReplayData.player.Pos, gPlayers[0].Pos);
    LLMath_CopyVec(gReplayData.player.PreShotBallPos, gPlayers[0].PreShotBallPos);
    LLMath_CopyVec(gReplayData.player.targetPos, gPlayers[0].targetPos);
    LLMath_CopyVec(gReplayData.player.bouncePos, gPlayers[0].bouncePos);
    LLMath_CopyVec(gReplayData.player.originalTargetPos, gPlayers[0].originalTargetPos);
    LLMath_CopyVec(gReplayData.player.TeePosn, gPlayers[0].TeePosn);
    gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = gReplayData.nStrokes;
    gPlayers[0].targetDistance = gReplayData.player.targetDistance;
    gPlayers[0].bounceDistance = gReplayData.player.bounceDistance;
    Mem_cpy(&gPlayers[0].ball, &gReplayData.player.ball, sizeof(PhysicsBall_t));
    Physics_InitBall(&tempBall, gReplayData.player.ball.location, 0);
    gPlayers[0].ball.pTerrainData = tempBall.pTerrainData;
    gPlayers[0].ball.playerID = 0;
    Physics_DropBall(&tempBall, gReplayData.player.ball.location);
    Character_SelectGameClub(gPlayers[0].pCharacterAnim, gPlayers[0].club);
    Character_SelectGameShotType(gPlayers[0].pCharacterAnim, gPlayers[0].type);
    gPlayers[0].swing.bUIInit = 0;
    // The shot is saved again. That picks a new seed, clears the spin and takes the wind and weather
    // of the moment, so those of the replay are put back.
    saveForwardSPin = gReplayData.fForwardSpin;
    gSession.bReplay = 0;
    saveSideSpin = gReplayData.fSideSpin;
    saveRandomSeed = gReplayData.nSeed;
    saveWind = gReplayData.nWindDir;
    saveWindSpeed = gReplayData.nWindSpeed;
    saveWeather = gReplayData.nWeather;
    saveRainIntensity = gReplayData.nWeatherAmount;
    REPLAY_Save(0);
    gSession.bReplay = 1;
    gReplayData.fForwardSpin = saveForwardSPin;
    gReplayData.fSideSpin = saveSideSpin;
    gSession.nSeed = saveRandomSeed;
    gReplayData.nSeed = saveRandomSeed;
    gReplayData.nWindDir = saveWind;
    gReplayData.nWindSpeed = saveWindSpeed;
    gReplayData.nWeather = saveWeather;
    gReplayData.nWeatherAmount = saveRainIntensity;
    Misc_SetSeedFunc(RANDOM_GAME, saveRandomSeed);
    GOLFERSTATE_Switch(GS_PRE_SHOT, 0);
}

// Asks for rain as hard as the saved shot's the next time a hole loads, unless the saved weather option
// was clear. A restart loads no hole, so the weather just goes on.
static void GameModeReplay_RestoreWeather(void) {
    if (gReplayData.nWeather == WEATHER_OPTION_RANDOM ||
        gReplayData.nWeather == WEATHER_OPTION_CHANGING || gReplayData.nWeather == WEATHER_OPTION_RAIN) {
        PlayNow_ForceWeather(gReplayData.nWeatherAmount / 100.0f);
    }
}

// The hole and the game are both over after the one shot.
static u8 GameModeReplay_HoleFinished(int PlayerID, u8 predict) {
    return 1;
}

static u8 GameModeReplay_GameFinished(u8 predict) {
    return 1;
}

// The game ends (pfnEndGame): straight out of the round, with no scorecard.
static void GameModeReplay_EndGame(void) {
    gSession.bEndLoop = 1;
}
