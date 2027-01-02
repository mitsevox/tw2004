// GameMode12.c: game mode 12, stroke play with points for the surfaces a shot lands on, listed in the
// mini-game prize table (gEarningsTable.aMini). At the end of a hole the points are scaled by the score
// against par, and after a full round they are paid as money.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/earnings.h"

// A surface stops scoring after this many landings in one shot; one that costs points, after the first.
#define GAMEMODE12_MAX_SURFACE_HITS     5
#define GAMEMODE12_MAX_PENALTY_HITS     1

#define GAMEMODE12_MAX_BONUS_METER      100

s32 gGameMode12Surface;             // the surface the ball last touched, a gSurfaceTypes index (-1: none)

// The surfaces the player has scored on this shot, for the HUD (GameMode12_ListScoredSurfaces).
s32 gGameMode12NumScored;
s32 gGameMode12ScoredSurfaces[NUM_MINI_PRIZES];
s32 gGameMode12ScoredHits[NUM_MINI_PRIZES];

static u8   GameMode12_GoToPlayoff(u8 predict);
static void GameMode12_GetSurfacePrize(s32 nSurface, s32* pPoints, s32* pMeterPoints, s32* pMultiplier);
static s32  GameMode12_CountSurfaceHits(int nPlayer, s32 nSurface);
static void GameMode12_BallLanded(int nPlayer);
static s32  GameMode12_BallHitSurface(int nPlayer);
static void GameMode12_EndHole(void);
static void GameMode12_EndGame(void);
static void GameMode12_LoadHole(void);
static void GameMode12_SetupNextGolfer(void);
static void GameMode12_AddShotPoints(int nPlayer);
static void GameMode12_UpdateSwingUI(int nPlayer);

// Mode 12's callbacks and rules. Who plays first, and when a hole or the game is over, are decided as
// in stroke play.
void GameMode12_Init(void) {
    gpGame->pfnInit = GameMode12_Init;
    gpGame->pfnGetHonors = GameModeStroke_GetHonors;
    gpGame->pfnHoleFinished = GameModeStroke_HoleFinished;
    gpGame->pfnGameFinished = GameModeStroke_GameFinished;
    gpGame->pfnGoToPlayoff = GameMode12_GoToPlayoff;
    gpGame->pfnEndGame = GameMode12_EndGame;
    gpGame->pfnBallCollision = GameMode12_BallLanded;
    gpGame->pfnTriggerSplash = GameMode12_BallHitSurface;
    gpGame->pfnEndHole = GameMode12_EndHole;
    gpGame->pfnLoadHole = GameMode12_LoadHole;
    gpGame->pfnSetupNextGolfer = GameMode12_SetupNextGolfer;
    gpGame->pfnCheckShotAwards = GameMode12_AddShotPoints;
    gpGame->pfnSwingUpdate = GameMode12_UpdateSwingUI;
    gpGame->bBallHitToggleUI = 0;
    gpGame->bAllowCaddieTips = 0;
    gpGame->bStrokeLimit = 0;
    gpGame->bAllowEnvironmentSounds = 0;
    gpGame->nScoringType = GM_SCORING_STROKES;
    gpGame->nMulligans = GM_MULLIGANS_ANY;
    gpGame->nMaxGolfers = 4;
    gpGame->nMinGolfers = 1;
    gpGame->nCurrentRound = 0;
    GM_SetCurrentHole(0);
    gGameMode12Surface = -1;
    gSession.nSplitScreen = 0;
    gSession.options.nWeather = WEATHER_OPTION_CLEAR;
}

// A tie is never played off.
static u8 GameMode12_GoToPlayoff(u8 predict) {
    return 0;
}

// Whether the surface has nothing more to give this shot. One worth no points never has anything, so its
// meter points and multiplier don't count.
static inline u8 GameMode12_IsSurfaceUsedUp(s32* pPoints, s32 nHits) {
    u8 bUsedUp = 1;
    s32 nPoints = *pPoints;
    if (nPoints < 0 && nHits < GAMEMODE12_MAX_PENALTY_HITS) {
        bUsedUp = 0;
    }
    if (nPoints > 0 && nHits < GAMEMODE12_MAX_SURFACE_HITS) {
        bUsedUp = 0;
    }
    return bUsedUp;
}

// The ball has landed: what the surface gives is added to the shot and shown where the ball is on
// screen. The second landing on a surface is worth twice its points, the third three times, and so on.
static void GameMode12_BallLanded(int nPlayer) {
    s32 nHits;
    s32 nScore;
    s32 nPoints;
    s32 nMeterPoints;
    s32 nMultiplier;
    f32 fScreenX;
    f32 fScreenY;
    if (gGameMode12Surface >= 0) {
        GameMode12_GetSurfacePrize(gGameMode12Surface, &nPoints, &nMeterPoints, &nMultiplier);
        nHits = GameMode12_CountSurfaceHits(nPlayer, gGameMode12Surface);
        if (!GameMode12_IsSurfaceUsedUp(&nPoints, nHits)) {
            RC_vComputeRenderCtxWorldToPrimitiveCoordinate(
                    ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0]),
                    gPlayers[nPlayer].ball.lastLocation, &fScreenX, &fScreenY, NULL);
            RC_vCoordPrimitiveToFrame(ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0]),
                                      &fScreenX, &fScreenY);
            if (nMultiplier > gPlayers[nPlayer].shotmultiplier) {
                gPlayers[nPlayer].shotmultiplier = nMultiplier;
                GameMsg_Send3Ints(GAMEMSG_SKILLZONE_MULTIPLIER, nMultiplier, SCREEN_WIDTH * fScreenX,
                                  SCREEN_HEIGHT * fScreenY);
            }
            if (nPoints != 0) {
                gPlayers[nPlayer].collision[gPlayers[nPlayer].collisionCount] = gGameMode12Surface;
                gPlayers[nPlayer].collisionCount++;
                gPlayers[nPlayer].holeCollisions[GM_GetCurrentHoleIndex()]++;
                nScore = nPoints * (nHits + 1);
                gPlayers[nPlayer].currentshotcash += nScore * gPlayers[nPlayer].shotmultiplier;
                if (!gSession.bReplay) {
                    GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, nScore, SCREEN_WIDTH * fScreenX,
                                      SCREEN_HEIGHT * fScreenY,
                                      gGameMode12Surface, nHits + 1);
                }
            }
            if (nMeterPoints != 0) {
                gPlayers[nPlayer].nBonusMeter += nMeterPoints;
                if (gPlayers[nPlayer].nBonusMeter > GAMEMODE12_MAX_BONUS_METER) {
                    gPlayers[nPlayer].nBonusMeter = GAMEMODE12_MAX_BONUS_METER;
                }
                GameMsg_Send3Ints(GAMEMSG_SKILLZONE_METER, nMeterPoints, SCREEN_WIDTH * fScreenX,
                                  SCREEN_HEIGHT * fScreenY);
            }
        }
    }
}

// fake match: an unused function that keeps 0.0 and 0.5 in this file's constants, where the game has them
static f32 GameMode12_OrderConstants(f32 fValue) {
    if (fValue > 0.5f) {
        return 0.0f;
    }
    return fValue;
}

// What landing on a surface gives: all 0 when it has no row in the prize table.
static void GameMode12_GetSurfacePrize(s32 nSurface, s32* pPoints, s32* pMeterPoints, s32* pMultiplier) {
    int i;
    *pPoints = 0;
    *pMeterPoints = 0;
    *pMultiplier = 0;
    for (i = 0; i < NUM_MINI_PRIZES; i++) {
        if (nSurface == gEarningsTable.aMini[i].nId) {
            *pPoints = gEarningsTable.aMini[i].nTimedPoints;
            *pMeterPoints = gEarningsTable.aMini[i].nTimeOrMeter;
            *pMultiplier = gEarningsTable.aMini[i].nBallsOrMultiplier;
        }
    }
}

// How many times the player has scored on a surface this shot.
static s32 GameMode12_CountSurfaceHits(int nPlayer, s32 nSurface) {
    s32 nHits = 0;
    int i;
    for (i = 0; i < gPlayers[nPlayer].collisionCount; i++) {
        if (nSurface == gPlayers[nPlayer].collision[i]) {
            nHits++;
        }
    }
    return nHits;
}

// The ball has touched a surface: remembers which, for GameMode12_BallLanded. Returns the mode's extra
// hit effect, which is none even for a surface that scores.
static s32 GameMode12_BallHitSurface(int nPlayer) {
    const TGD_MaterialInfo* pSurface;
    s32 nHits;
    s32 nPoints;
    s32 nMeterPoints;
    s32 nMultiplier;
    pSurface = PLAYER(nPlayer)->ball.pLastCollisionSurface;
    gGameMode12Surface = -1;
    if (pSurface) {
        gGameMode12Surface = pSurface - gSurfaceTypes;
        nHits = GameMode12_CountSurfaceHits(nPlayer, gGameMode12Surface);
        GameMode12_GetSurfacePrize(gGameMode12Surface, &nPoints, &nMeterPoints, &nMultiplier);
        if (!GameMode12_IsSurfaceUsedUp(&nPoints, nHits) && nPoints != 0) {
            return PSBALLFX_NONE;
        }
    }
    return PSBALLFX_NONE;
}

// The hole is over: each player's points for it are scaled by the score against par, a hole in one
// best of all, and shown.
static void GameMode12_EndHole(void) {
    int i;
    f32 fScoreScale;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] == 1) {
            fScoreScale = 32.0f;
        } else {
            switch (PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] - GM_GetCurrentHolePar()) {
            case RELATIVESCORE_ALBATROSS:
                fScoreScale = 16.0f;
                break;
            case RELATIVESCORE_EAGLE:
                fScoreScale = 8.0f;
                break;
            case RELATIVESCORE_BIRDIE:
                fScoreScale = 4.0f;
                break;
            case RELATIVESCORE_PAR:
                fScoreScale = 2.0f;
                break;
            case RELATIVESCORE_BOGEY:
                fScoreScale = 0.66f;
                break;
            case RELATIVESCORE_DOUBLE_BOGEY:
                fScoreScale = 0.5f;
                break;
            case RELATIVESCORE_TRIPLE_BOGEY:
                fScoreScale = 0.33f;
                break;
            default:
                fScoreScale = 0.0f;
                break;
            }
        }
        PLAYER(i)->nHolePoints[GM_GetCurrentHoleIndex()] =
                fScoreScale * PLAYER(i)->nHolePoints[GM_GetCurrentHoleIndex()];
        GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_SURFACE_POINTS,
                                PLAYER(i)->nHolePoints[GM_GetCurrentHoleIndex()], PLAYER(i)->PlayerID);
    }
}

// The game is over: a full round with no mulligans allowed pays each human player with an active
// profile their points as money.
static void GameMode12_EndGame(void) {
    int i;
    int nHole;
    s32 nMoney;
    if (GM_FullRoundOfGolf()) {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            nMoney = 0;
            if (!PLR_IsAIPlayer(i)) {
                for (nHole = 0; nHole < 18; nHole++) {
                    nMoney += PLAYER(i)->nHolePoints[nHole];
                }
            }
            if (gpSaveData[PLAYER(i)->PlayerID].bActive) {
                if (nMoney) {
                    GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_STROKE_PLAY, nMoney,
                                            PLAYER(i)->PlayerID);
                }
                GM_Earnings_AwardMoney(i, nMoney, NULL);
            }
        }
    }
}

// Every player starts a hole with an empty bonus meter.
static void GameMode12_LoadHole(void) {
    int i = 0;
    while (i < NUM_PLAYER_SLOTS) {
        gPlayers[i++].nBonusMeter = 0;
    }
}

// Clears what the last shot scored, then stroke play picks who plays next.
static void GameMode12_SetupNextGolfer(void) {
    int i;
    int j;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        PLAYER(i)->collisionCount = 0;
        PLAYER(i)->shotmultiplier = 1;
        PLAYER(i)->currentshotcash = 0;
        for (j = 0; j < MAX_SHOT_SURFACES; j++) {
            PLAYER(i)->collision[j] = 0;
        }
    }
    GameModeStroke_SetupNextGolfer();
}

s32 GameMode12_GetShotMultiplier(int nPlayer) {
    return gPlayers[nPlayer].shotmultiplier;
}

s32 GameMode12_GetBonusMeter(int nPlayer) {
    return gPlayers[nPlayer].nBonusMeter;
}

s32 GameMode12_GetHolePoints(int nPlayer) {
    return gPlayers[nPlayer].nHolePoints[GM_GetCurrentHoleIndex()];
}

s32 GameMode12_GetRoundPoints(int nPlayer) {
    s32 nRoundPoints = 0;
    int nHole;
    for (nHole = 0; nHole < 18; nHole++) {
        nRoundPoints += gPlayers[nPlayer].nHolePoints[nHole];
    }
    return nRoundPoints;
}

// A shot that stayed in bounds is over: its points go to the hole. Not reached when the round allows
// mulligans (EarningsManager_CheckShotAwards).
static void GameMode12_AddShotPoints(int nPlayer) {
    gPlayers[nPlayer].nHolePoints[GM_GetCurrentHoleIndex()] += gPlayers[nPlayer].currentshotcash;
}

// The HUD reads the list GameMode12_ListScoredSurfaces made with these three.
s32 GameMode12_GetNumScoredSurfaces(int nPlayer) {
    return gGameMode12NumScored;
}

s32 GameMode12_GetScoredSurface(int nPlayer, int nEntry) {
    return gGameMode12ScoredSurfaces[nEntry];
}

s32 GameMode12_GetScoredSurfaceHits(int nPlayer, int nEntry) {
    return gGameMode12ScoredHits[nEntry];
}

// Lists the surfaces the player has scored on this shot, in the prize table's order, for the HUD.
void GameMode12_ListScoredSurfaces(int nPlayer) {
    int i;
    s32 nHits;
    gGameMode12NumScored = 0;
    for (i = 0; i < NUM_MINI_PRIZES; i++) {
        nHits = GameMode12_CountSurfaceHits(nPlayer, gEarningsTable.aMini[i].nId);
        if (nHits != 0) {
            gGameMode12ScoredSurfaces[gGameMode12NumScored] = gEarningsTable.aMini[i].nId;
            gGameMode12ScoredHits[gGameMode12NumScored] = nHits;
            gGameMode12NumScored++;
        }
    }
}

// Tells the front end, every frame, that the player's swing is under way.
static void GameMode12_UpdateSwingUI(int nPlayer) {
    if (gPlayers[nPlayer].swing.state != SW_IDLE_SWING) {
        GameMsg_Send(GAMEMSG_SWING_UNDER_WAY);
    }
}
