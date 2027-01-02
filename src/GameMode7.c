// GameMode7.c: the setup of game mode 7, two-player speed golf on event points, where what
// happens on the course moves points from one player to the other. It also holds two hooks that
// speed golf's modes share, for the start of a round and of a hole. The rest is in GameMode8.c.

#include "golfer.h"
#include "game.h"

// Game mode 7 starts (GM_SetModeType): speed golf's shared callbacks with mode 7's own hole and game
// end (SpeedGolfPoints_*). No stroke limit, gimmes, mulligans, hole restart, flyovers, caddie tips,
// GameBreakers, slow-motion replays of the swing, flight speed buttons, course sounds or golfer
// animations before or after the shot, and no prizes of the game rules at the end. The HUD is not hidden for
// the swing or the shot, and the next turn does not start by itself. Two players; when the menus start
// the mode they turn split screen on (GM_SetSplitScreenForMode). The event log starts again.
void SpeedGolfPoints_Init(void) {
    gpGame->pfnInit = SpeedGolfPoints_Init;
    gpGame->pfnShutdown = SpeedGolf_Shutdown;
    gpGame->pfnStartGamePreData = SpeedGolf_StartGamePreData;
    gpGame->pfnSetupNextGolfer = SpeedGolf_SetupNextGolfer;
    gpGame->pfnGetHonors = SpeedGolf_GetHonors;
    gpGame->pfnHoleFinished = SpeedGolfPoints_HoleFinished;
    gpGame->pfnGameFinished = SpeedGolfPoints_GameFinished;
    gpGame->pfnGoToPlayoff = SpeedGolf_GoToPlayoff;
    gpGame->pfnEndHole = SpeedGolfPoints_EndHole;
    gpGame->pfnEndGame = SpeedGolf_EndGame;
    gpGame->pfnLoadHole = SpeedGolf_LoadHole;
    gpGame->pfnUpdate = SpeedGolf_Update;
    gpGame->pfnSwingUpdate = SpeedGolfPoints_ClearStartFlags;
    gpGame->pfnRenderBallTarget = SpeedGolf_RenderBallTarget;
    gpGame->pfnCheckControllerPulled = SpeedGolf_CheckControllerPulled;
    gpGame->pfnSetTimer = SpeedGolf_SetHoleTime;
    gpGame->bBallHitToggleUI = 0;
    gpGame->bStrokeLimit = 0;
    gpGame->bPayGameBonus = 0;
    gpGame->bCharacterPreshotReset = 0;
    gpGame->bGimmesAllowed = 0;
    gpGame->bAllowHoleRestart = 0;
    gpGame->bAutoSetupNextGolfer = 0;
    gpGame->bDoFlyBy = 0;
    gpGame->bDoMidholeFlyBy = 0;
    gpGame->bAllowCaddieTips = 0;
    gpGame->bHideUIOnSwing = 0;
    gpGame->bAllow3ShotCam = 0;
    gpGame->bAllowGameBreakers = 0;
    gpGame->bAllowSpeedSlowButtons = 0;
    gpGame->bAllowEnvironmentSounds = 0;
    gpGame->nPreShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nPostShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMinGolfers = 2;
    gpGame->nMaxGolfers = 2;
    gpGame->nCurrentRound = 0;
    gpGame->nScoringType = GM_SCORING_STROKES;
    gSpeedGolfUnused = 0;
    gSession.nSplitScreen = gbSplitScreen;
    gSpeedGolfEventLogCount = 0;
    Session_SetNumberOfPlayers(2);
}

// A hole starts in modes 6, 7 and 8 (pfnLoadHole).
void SpeedGolf_LoadHole(void) {
    SpeedGolf_StartHole();
}

// A round starts in modes 7 and 8 (pfnStartGamePreData): its first hole will show the run tips that
// open a round, and speed golf's golfer states go in.
void SpeedGolf_StartGamePreData(void) {
    gbSpeedGolfFirstHoleTips = 1;
    SpeedGolf_SetGolferStates();
}
