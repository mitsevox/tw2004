// GameMode7.c: the setup of game mode 7, two-player speed golf on event points
// (SpeedGolfPoints_* in GameMode8.c), and two hooks speed golf's modes share: the hole start
// (modes 6, 7 and 8) and the round start (modes 7 and 8).

#include "golfer.h"
#include "game.h"

// Game mode 7, two-player speed golf on event points, starts: speed golf's shared callbacks
// (GameMode8.c) with mode 7's own hole and game end (SpeedGolfPoints_*), the every-frame update
// (SpeedGolf_Update) and SpeedGolfPoints_ClearStartFlags each frame of the swing (pfnSwingUpdate);
// the golfer states go in through SpeedGolf_StartGamePreData. No stroke limit, gimmes or mulligans;
// bBallHitToggleUI, bPayRoundGoals, bCharacterPreshotReset, bAllowHoleRestart, bAutoSetupNextGolfer to
// bAllow3ShotCam, bAllowGameBreakers, bAllowSpeedSlowButtons, bAllowEnvironmentSounds and the pre- and
// post-shot animations off; nMinGolfers and nMaxGolfers 2, nScoringType GM_SCORING_STROKES (points, not
// holes won, in SpeedGolf_EndGame), nCurrentRound 0; split screen from gSplitScreen; two players; the
// event log starts again.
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
    gpGame->bPayRoundGoals = 0;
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
    gSession.nSplitScreen = gSplitScreen;
    gSpeedGolfEventLogCount = 0;
    Session_SetNumberOfPlayers(2);
}

// The hole-start hook (pfnLoadHole) of modes 6, 7 and 8: SpeedGolf_StartHole.
void SpeedGolf_LoadHole(void) {
    SpeedGolf_StartHole();
}

// As a round starts (pfnStartGamePreData of modes 7 and 8; mode 6 calls SpeedGolf_SetGolferStates
// alone): the first hole's run tips are switched on (gSpeedGolfFirstHoleTips) and speed golf's
// golfer states go in.
void SpeedGolf_StartGamePreData(void) {
    gSpeedGolfFirstHoleTips = 1;
    SpeedGolf_SetGolferStates();
}
