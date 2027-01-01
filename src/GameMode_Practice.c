// GameMode_Practice.c: game mode 9, practice. The chosen holes (bHoleSelected) are played with the
// ball placed by hand before every shot (player 0 goes to GS_PLACE_BALL, InitCamera), any number of
// mulligans, and no GameBreakers, profile statistics or flyover at the hole start. The player can
// end a hole early (FinishHole, from a UI command). It borrows mode 0's GetHonors and GoToPlayoff
// (GameModeStroke_GetHonors, GameModeStroke_GoToPlayoff). The pad reading for placing the ball in
// every mode (GameModePractice_ReadPlaceBallSticks) is here too.

#include "golfer.h"
#include "game.h"
#include "engine.h"

u8 gPracticeHoleEndedEarly;     // the player ended the hole early (FinishHole); cleared once the hole
                                //   is over (EndTurnEndHoleNotGame) and by Init

static void GameModePractice_LoadHole(void);
static void GameModePractice_RestartHole(void);
static void GameModePractice_SetupNextGolfer(void);
static u8   GameModePractice_IsHoleEndedEarly(void);
static u8   GameModePractice_HoleFinished(int nPlayer, u8 bCheck);
static u8   GameModePractice_GameFinished(u8 bCheck);
static void GameModePractice_ClearHoleEndedEarly(void);
static void GameModePractice_EndGame(void);
static void GameModePractice_EndTurnEndHoleNotGame(int nPlayer);
static void GameModePractice_InitCamera(void);

// Game mode 9's (practice) setup (pfnInit, from GM_SetModeType): its hooks (stroke play's GetHonors
// and GameModeStroke_GoToPlayoff as GoToPlayoff), any number of mulligans (GM_MULLIGANS_ANY), no
// gimmes, no stroke limit, no GameBreakers (bAllowGameBreakers), no scorecards from the game
// manager (bDisplayScorecard; EndGame and EndTurnEndHoleNotGame show their own), nothing counted in
// the profile's statistics (bRecordHoleStats, bRecordGameStats), no flyover at the hole start
// (bDoFlyBy) but the mid-hole flyover button on (bDoMidholeFlyBy), one view, the current hole 0 and
// the hole not ended early.
void GameModePractice_Init(void) {
    gpGame->pfnInit = GameModePractice_Init;
    gpGame->pfnSetupNextGolfer = GameModePractice_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeStroke_GetHonors;
    gpGame->pfnHoleFinished = GameModePractice_HoleFinished;
    gpGame->pfnGameFinished = GameModePractice_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeStroke_GoToPlayoff;
    gpGame->pfnEndGame = GameModePractice_EndGame;
    gpGame->pfnLoadHole = GameModePractice_LoadHole;
    gpGame->pfnRestartHole = GameModePractice_RestartHole;
    gpGame->pfnEndTurnEndHoleNotGame = GameModePractice_EndTurnEndHoleNotGame;
    gpGame->bStrokeLimit = 0;
    gpGame->bDisplayScorecard = 0;
    gpGame->bGimmesAllowed = 0;
    gpGame->bRecordHoleStats = 0;
    gpGame->bRecordGameStats = 0;
    gpGame->bDoFlyBy = 0;
    gpGame->bDoMidholeFlyBy = 1;
    gpGame->bAllowGameBreakers = 0;
    gpGame->nPreShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nPostShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nScoringType = GM_SCORING_STROKES;
    gpGame->nMulligans = GM_MULLIGANS_ANY;
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gpGame->nCurrentRound = 0;
    GM_SetCurrentHole(0);
    gPracticeHoleEndedEarly = 0;
    gSession.nSplitScreen = 0;
}

// Hole start (pfnLoadHole): player 0 goes to placing the ball with the camera faded in (InitCamera)
// and the HUD is hidden.
static void GameModePractice_LoadHole(void) {
    GameModePractice_InitCamera();
    GUI_ShowToggleFullScreenUI(0);
}

// The hole restarts (pfnRestartHole, GM_RestartHole): as at the hole start, player 0 goes to
// placing the ball (InitCamera) and the HUD is hidden.
static void GameModePractice_RestartHole(void) {
    GameModePractice_InitCamera();
    GUI_ShowToggleFullScreenUI(0);
}

// Before each shot (pfnSetupNextGolfer): player 0 goes to placing the ball again (InitCamera), so
// every shot is played from where the player puts the ball.
static void GameModePractice_SetupNextGolfer(void) {
    GameModePractice_InitCamera();
}

static u8 GameModePractice_IsHoleEndedEarly(void) {
    return gPracticeHoleEndedEarly;
}

// The hole is over when the player ended it early (FinishHole) or once every player has holed out;
// nPlayer and bCheck are not used.
static u8 GameModePractice_HoleFinished(int nPlayer, u8 bCheck) {
    int i;
    if (GameModePractice_IsHoleEndedEarly()) {
        return 1;
    }
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (!Player_IsHoled(i)) {
            return 0;
        }
    }
    return 1;
}

// The player ends the hole early (a UI command, GM_vPracticeNextHole): the ended-early flag is set
// (HoleFinished then says the hole is over) and player 0's turn ends (GM_EndOfGolferTurn).
void GameModePractice_FinishHole(void) {
    gPracticeHoleEndedEarly = 1;
    GM_EndOfGolferTurn(0);
}

static void GameModePractice_ClearHoleEndedEarly(void) {
    gPracticeHoleEndedEarly = 0;
}

// The game is over when no hole after the current one is among the chosen holes
// (gpGame->bHoleSelected); bCheck is not used.
static u8 GameModePractice_GameFinished(u8 bCheck) {
    int h;
    for (h = Game_CurHoleIndex() + 1; h < 18; h++) {
        if (gpGame->bHoleSelected[h]) {
            return 0;
        }
    }
    return 1;
}

// End of the game (pfnEndGame): the game counts as won in the bio (EASBio_SetCurrentGameWon), then
// the end-of-game scorecard (GUI_EndOfGameScorecard).
static void GameModePractice_EndGame(void) {
    EASBio_SetCurrentGameWon(1);
    GUI_EndOfGameScorecard(0);
}

// The hole is over and the game is not (pfnEndTurnEndHoleNotGame): after an early end
// (IsHoleEndedEarly) the end-of-hole screen is marked up without showing (GUI_SetEndOfHolePending)
// and the pause menu closed, which moves on to the next hole; otherwise the end-of-hole scorecard.
// The ended-early flag is cleared.
static void GameModePractice_EndTurnEndHoleNotGame(int nPlayer) {
    if (GameModePractice_IsHoleEndedEarly()) {
        GUI_SetEndOfHolePending();
        GUI_PauseMenuClosed();
    } else {
        GUI_BetweenHolesScorecard(0);
    }
    GameModePractice_ClearHoleEndedEarly();
}

// Player 0's golfer state is set to placing the ball (GS_PLACE_BALL) and their view's camera fades
// in (CameraController_FadeIn, time 0.5, fade colour {0, 0, 0, 0.5}). LoadHole, RestartHole and
// SetupNextGolfer call it.
static void GameModePractice_InitCamera(void) {
    f32 vFadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    GOLFERSTATE_Set(GS_PLACE_BALL, 0);
    CameraController_FadeIn(ViewController_GetCameraControl(gPlayers[0].nView[0]), 0.5f, vFadeColor);
}

// The pad's sticks while the ball is being placed (STATEFUNC_PlaceBallUpdate, in every mode): the
// main stick's y and x and the C stick's x (Input_sGetStickInfo), beyond a 96..160 dead zone and
// scaled to about -1..1, go into fMomentumZ, fMomentumX and fMomentumTurn (the last negated), which
// PlaceBall_UpdateMomentums uses to move the cursor and turn its heading. Inside the dead zone a
// value is left as it was (PlaceBall_UpdateMomentums eases it back to 0).
void GameModePractice_ReadPlaceBallSticks(int nPlayer) {
    Controller_StickInfo* pStickInfo = Input_sGetStickInfo(gPlayers[nPlayer].nController);
    if (pStickInfo) {
        if (pStickInfo->nStickY < 96.0f) {
            gPlayers[nPlayer].fMomentumZ = (96.0f - pStickInfo->nStickY) / 96.0f;
        }
        if (pStickInfo->nStickY > 160.0f) {
            gPlayers[nPlayer].fMomentumZ = (160.0f - pStickInfo->nStickY) / 96.0f;
        }
        if (pStickInfo->nStickX < 96.0f) {
            gPlayers[nPlayer].fMomentumX = (96.0f - pStickInfo->nStickX) / 96.0f;
        }
        if (pStickInfo->nStickX > 160.0f) {
            gPlayers[nPlayer].fMomentumX = (160.0f - pStickInfo->nStickX) / 96.0f;
        }
        if (pStickInfo->nSubStickX < 96.0f) {
            gPlayers[nPlayer].fMomentumTurn = -(96.0f - pStickInfo->nSubStickX) / 96.0f;
        }
        if (pStickInfo->nSubStickX > 160.0f) {
            gPlayers[nPlayer].fMomentumTurn = -(160.0f - pStickInfo->nSubStickX) / 96.0f;
        }
    }
}
