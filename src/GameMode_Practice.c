// GameMode_Practice.c: game mode 9, practice. One player plays the chosen holes, placing the ball by
// hand for each new shot, and can end a hole early from the UI. Mulligans are unlimited and replay the
// shot from the same spot.

#include "golfer.h"
#include "game.h"
#include "engine.h"

u8 gbPracticeHoleEndedEarly;    // the player ended the current hole early

static void GameModePractice_LoadHole(void);
static void GameModePractice_RestartHole(void);
static void GameModePractice_SetupNextGolfer(void);
static u8   GameModePractice_IsHoleEndedEarly(void);
static u8   GameModePractice_HoleFinished(int PlayerID, u8 predict);
static u8   GameModePractice_GameFinished(u8 bPredict);
static void GameModePractice_ClearHoleEndedEarly(void);
static void GameModePractice_EndGame(void);
static void GameModePractice_EndTurnEndHoleNotGame(int PlayerID);
static void GameModePractice_InitCamera(void);

// Game mode 9, practice, starts (GM_SetModeType): this file's callbacks, with stroke play's turn order
// and, like it, no playoff. Any number of mulligans; no stroke limit, gimmes, GameBreakers, golfer
// animations before or after the shot, or hole and round statistics in the profile. No flyover opens
// a hole, but the button for one mid-hole works. The mode shows the scorecards itself.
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
    gbPracticeHoleEndedEarly = 0;
    gSession.nSplitScreen = 0;
}

// A hole starts (pfnLoadHole): the player places the ball, with the HUD hidden.
static void GameModePractice_LoadHole(void) {
    GameModePractice_InitCamera();
    GUI_ShowToggleFullScreenUI(0);
}

// The hole restarts (pfnRestartHole): the same as at its start.
static void GameModePractice_RestartHole(void) {
    GameModePractice_InitCamera();
    GUI_ShowToggleFullScreenUI(0);
}

// The next shot (pfnSetupNextGolfer): the player places the ball again.
static void GameModePractice_SetupNextGolfer(void) {
    GameModePractice_InitCamera();
}

static u8 GameModePractice_IsHoleEndedEarly(void) {
    return gbPracticeHoleEndedEarly;
}

// The hole is over (pfnHoleFinished) once the player has ended it early or everyone has holed out.
static u8 GameModePractice_HoleFinished(int PlayerID, u8 predict) {
    int i;
    if (GameModePractice_IsHoleEndedEarly()) {
        return 1;
    }
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (!PLR_HoledOut(i)) {
            return 0;
        }
    }
    return 1;
}

// The player ends the hole early, from the UI (GM_vPracticeNextHole).
void GameModePractice_FinishHole(void) {
    gbPracticeHoleEndedEarly = 1;
    GM_EndOfGolferTurn(0);
}

static void GameModePractice_ClearHoleEndedEarly(void) {
    gbPracticeHoleEndedEarly = 0;
}

// The game is over (pfnGameFinished) when none of the chosen holes is left after the current one.
static u8 GameModePractice_GameFinished(u8 bPredict) {
    int i;
    for (i = GM_GetCurrentHoleIndex() + 1; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            return 0;
        }
    }
    return 1;
}

// The game ends (pfnEndGame): finishing practice always counts as a game won in the EA Sports Bio.
static void GameModePractice_EndGame(void) {
    EASBio_SetCurrentGameWon(1);
    GUI_EndOfGameScorecard(0);
}

// The hole is over and another follows (pfnEndTurnEndHoleNotGame): a hole ended early goes straight
// on to the next one, without the scorecard.
static void GameModePractice_EndTurnEndHoleNotGame(int PlayerID) {
    if (GameModePractice_IsHoleEndedEarly()) {
        GUI_SetEndOfHolePending();
        GUI_PauseMenuClosed();
    } else {
        GUI_BetweenHolesScorecard(0);
    }
    GameModePractice_ClearHoleEndedEarly();
}

// Starts placing the ball: the view clears from half black over half a second.
static void GameModePractice_InitCamera(void) {
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    GOLFERSTATE_Set(GS_PLACE_BALL, 0);
    CameraController_FadeIn(ViewController_GetCameraControl(gPlayers[0].viewControllerID[0]), 0.5f,
                            fadeColor);
}

// Each frame while the ball is being placed (STATEFUNC_PlaceBallUpdate): the main stick moves the
// placement point and the C stick turns its heading. Each runs from 0 at the edge of a dead zone
// (96 to 160) to about 1 or -1 at full tilt. In the dead zone the last value stays, for
// PlaceBall_UpdateMomentums to ease back to 0.
void GameModePractice_ReadPlaceBallSticks(int nPlayer) {
    Controller_StickInfo* pStickInfo = Input_sGetStickInfo(gPlayers[nPlayer].Controller);
    if (pStickInfo) {
        if (pStickInfo->nStickY < 96.0f) {
            gPlayers[nPlayer].BPZdistanceTargetMomentum = (96.0f - pStickInfo->nStickY) / 96.0f;
        }
        if (pStickInfo->nStickY > 160.0f) {
            gPlayers[nPlayer].BPZdistanceTargetMomentum = (160.0f - pStickInfo->nStickY) / 96.0f;
        }
        if (pStickInfo->nStickX < 96.0f) {
            gPlayers[nPlayer].BPXdistanceTargetMomentum = (96.0f - pStickInfo->nStickX) / 96.0f;
        }
        if (pStickInfo->nStickX > 160.0f) {
            gPlayers[nPlayer].BPXdistanceTargetMomentum = (160.0f - pStickInfo->nStickX) / 96.0f;
        }
        if (pStickInfo->nSubStickX < 96.0f) {
            gPlayers[nPlayer].BProtationTargetMomentum = -(96.0f - pStickInfo->nSubStickX) / 96.0f;
        }
        if (pStickInfo->nSubStickX > 160.0f) {
            gPlayers[nPlayer].BProtationTargetMomentum = -(160.0f - pStickInfo->nSubStickX) / 96.0f;
        }
    }
}
