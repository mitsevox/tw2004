// GameMode_SkillZoneCapture.c: game mode 14, the target game for two: a shot claims the target it lands on
// when its ring is closer than the one the target is held with. The first player to hold 5 targets wins,
// and only the winner is paid. Every turn has a shot clock.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/earnings.h"

// How a target is held.
typedef struct CaptureClaim {
    s32 nRing;      // the ring of the shot that claimed it, SKILLZONE_RING_NONE when it is free
    s32 nOwner;     // PLAYER_NONE when it is free
} CaptureClaim;

CaptureClaim gCaptureClaims[SKILLZONE_MAX_TARGETS];

// The player's weather and wind options, put back when the game ends.
s32 gCaptureSavedWeather = WEATHER_OPTION_MODE_CLEAR;
s32 gCaptureShotPoints;         // what the last claim was worth; a shot that claims nothing leaves it alone
u8  gbCaptureShotClockOut;      // the shot clock ran out on this shot
s32 gCaptureFirstGolfer;
s32 gCaptureSavedWind;

s32 gCaptureRingPoints[SKILLZONE_RING_NONE + 1] = {500, 400, 300, 200, 100, 0};

static void  GameModeSkillZoneCapture_Shutdown(void);
static void  GameModeSkillZoneCapture_StartGamePreData(void);
static u8    GameModeSkillZoneCapture_GoToPlayoff(u8 predict);
static s32   GameModeSkillZoneCapture_GetHonors(int ignore);
static void  GameModeSkillZoneCapture_EndGolferTurn(int PlayerID);
static void  GameModeSkillZoneCapture_CheckShotAwards(int PlayerID);
static void  GameModeSkillZoneCapture_SetupNextGolfer(void);
static void  GameModeSkillZoneCapture_LoadHole(void);
static void  GameModeSkillZoneCapture_RestartHole(void);
static void  GameModeSkillZoneCapture_ClearPerHoleData(void);
static void  GameModeSkillZoneCapture_UpdateSwingUI(int PlayerID);
static u8    GameModeSkillZoneCapture_GameFinished(u8 predict);
static void  GameModeSkillZoneCapture_BallOOB(int PlayerID);
static u8    GameModeSkillZoneCapture_HoleFinished(int PlayerID, u8 predict);
static void  GameModeSkillZoneCapture_ComputePlayerScore(void);
static void  GameModeSkillZoneCapture_HitBall(int PlayerID);
static void  GameModeSkillZoneCapture_EndGame(void);
static s32   GameModeSkillZoneCapture_GreenType(int PlayerID, int iGreenIndex);

// Mode 14's callbacks and rules. The list of targets starts empty and fills as the hole loads.
void GameModeSkillZoneCapture_Init(void) {
    gpGame->pfnInit = GameModeSkillZoneCapture_Init;
    gpGame->pfnShutdown = GameModeSkillZoneCapture_Shutdown;
    gpGame->pfnSetupNextGolfer = GameModeSkillZoneCapture_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeSkillZoneCapture_GetHonors;
    gpGame->pfnHoleFinished = GameModeSkillZoneCapture_HoleFinished;
    gpGame->pfnGameFinished = GameModeSkillZoneCapture_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeSkillZoneCapture_GoToPlayoff;
    gpGame->pfnEndGolferTurn = GameModeSkillZoneCapture_EndGolferTurn;
    gpGame->pfnCheckShotAwards = GameModeSkillZoneCapture_CheckShotAwards;
    gpGame->pfnLoadHole = GameModeSkillZoneCapture_LoadHole;
    gpGame->pfnSwingUpdate = GameModeSkillZoneCapture_UpdateSwingUI;
    gpGame->pfnRestartHole = GameModeSkillZoneCapture_RestartHole;
    gpGame->pfnStartGamePreData = GameModeSkillZoneCapture_StartGamePreData;
    gpGame->pfnBallOOB = GameModeSkillZoneCapture_BallOOB;
    gpGame->pfnPickPrevTarget = GameModeSkillZoneBase_PickPrevTarget;
    gpGame->pfnPickTarget = GameModeSkillZoneBase_PickTarget;
    gpGame->pfnHitBall = GameModeSkillZoneCapture_HitBall;
    gpGame->pfnEndGame = GameModeSkillZoneCapture_EndGame;
    gpGame->pfnGreenType = GameModeSkillZoneCapture_GreenType;
    gpGame->bAIPreshotSetup = 0;
    gpGame->bGimmesAllowed = 0;
    gpGame->bDoMidholeFlyBy = 0;
    gpGame->bBallHitToggleUI = 0;
    gpGame->bAllowCaddieTips = 0;
    gpGame->bStrokeLimit = 0;
    gpGame->bAllowGameBreakers = 0;
    gpGame->bDefaultScorecard = 0;
    gpGame->bAllowSpeedSlowButtons = 1;
    gpGame->bAllowReplays = 0;
    gpGame->bAllowEnvironmentSounds = 0;
    gpGame->bAllowCameraCollision = 0;
    gpGame->bAllowSpecialSwings = 0;
    gpGame->bNoWind = 1;
    gpGame->bBumpObstructions = 0;
    gpGame->bTargetCycling = 1;
    gpGame->nScoringType = GM_SCORING_STROKES;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMinGolfers = 2;
    gpGame->nMaxGolfers = 2;
    gpGame->nPreShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nPostShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nCurrentRound = 0;
    GM_SetCurrentHole(0);
    gSkillZoneNumCups = 0;
    gSession.nSplitScreen = 0;
    gSession.nPinSet = 0;
}

static void GameModeSkillZoneCapture_Shutdown(void) {
    gSession.options.nWeather = gCaptureSavedWeather;
    gSession.options.nWind = gCaptureSavedWind;
}

// The game is played in clear, calm weather, and either player may start.
static void GameModeSkillZoneCapture_StartGamePreData(void) {
    gCaptureSavedWeather = gSession.options.nWeather;
    gCaptureSavedWind = gSession.options.nWind;
    gSession.options.nWeather = WEATHER_OPTION_MODE_CLEAR;
    gSession.options.nWind = WIND_CALM;
    gCaptureFirstGolfer = Misc_RandFunc(RANDOM_GAME) & 1;
}

static u8 GameModeSkillZoneCapture_GoToPlayoff(u8 predict) {
    return 0;
}

// One player starts, picked at random, then they take turns, leaving out the player ignore.
static s32 GameModeSkillZoneCapture_GetHonors(int ignore) {
    int i;
    int currentGolfer;
    u8 juststarted = 1;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] != 0) {
            juststarted = 0;
        }
    }
    if (juststarted) {
        return gCaptureFirstGolfer;
    }
    currentGolfer = gCurrentPlayer;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        currentGolfer++;
        if (currentGolfer >= gNumPlayersSetUp) {
            currentGolfer = 0;
        }
        if (currentGolfer != ignore) {
            return currentGolfer;
        }
    }
    return PLAYER_NONE;
}

// The turn is over: the ball goes back to where the last saved shot was hit from, or to the player's tee.
static void GameModeSkillZoneCapture_EndGolferTurn(int PlayerID) {
    if (gReplayData.bShotSaved) {
        Mem_cpy(&gPlayers[PlayerID].ball, &gReplayData.player.ball, sizeof(PhysicsBall_t));
    } else {
        Physics_InitBall(&gPlayers[PlayerID].ball,
                    &gPlayers[PlayerID].ball.pTerrainData->tee[gSession.nTeeSet[PlayerID]].x, PlayerID);
    }
    gPlayers[PlayerID].ballsHit++;
}

// Scores a finished shot. A ball on a target short of the drive line claims the target when its ring is
// closer than the one it is held with, whoever holds it; one held with a bullseye can't be taken.
static void GameModeSkillZoneCapture_CheckShotAwards(int PlayerID) {
    s32 collisionSurfaceID;
    int greenIndex;
    SZ_BullsEyeColors_t ring;
    int commentID = -1;
    s32 nText;
    int stolenLockedState = 0;      // 1: taken from the other player, 2: a bullseye, taken or not
    f32 distance;
    s32 nMultiplier;
    if (gbCaptureShotClockOut) {
        GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, SKILLZONE_TEXT_SHOT_CLOCK_OUT, 1);
        commentID = 0x14;
    } else {
        collisionSurfaceID = gPlayers[PlayerID].ball.surfaceID;
        distance = GameAnalysis_GetCurrentBallFlightDistance(PlayerID);
        if (collisionSurfaceID >= SURFACE_TARGET_FIRST && collisionSurfaceID <= SURFACE_TARGET_LAST
            && !GameModeSkillZoneBase_IsLongDrive(PlayerID, distance)) {
            greenIndex = GameModeSkillZoneBase_GetGreenIndexHit(PlayerID);
            ring = GameModeSkillZoneBase_GetBullsEyeColor(collisionSurfaceID);
            if (gCaptureClaims[greenIndex].nRing == SKILLZONE_RING_BULLSEYE) {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, SKILLZONE_TEXT_LOCKED, 1);
                Gaud_TargetClosedOut();
                commentID = 2;
            } else if (ring >= gCaptureClaims[greenIndex].nRing) {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, SKILLZONE_TEXT_NOT_CLOSER, 1);
                commentID = 0x10;
            } else {
                nText = 0;
                if (gCaptureClaims[greenIndex].nRing == SKILLZONE_RING_NONE) {
                    if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                        commentID = 0x1A;
                    } else {
                        commentID = 0x52;
                    }
                } else if (PlayerID == gCaptureClaims[greenIndex].nOwner) {
                    commentID = 0x42;
                } else {
                    nText = SKILLZONE_TEXT_STOLEN;
                    stolenLockedState = 1;
                    gPlayers[PlayerID].targetsStolen++;
                    if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                        commentID = 0xF;
                    } else {
                        commentID = 0x1B;
                    }
                }
                if (ring == SKILLZONE_RING_BULLSEYE) {
                    gPlayers[PlayerID].bullsEyes++;
                    if (stolenLockedState == 0) {
                        nText = SKILLZONE_TEXT_BULLSEYE_CLAIM;
                        if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                            commentID = 0x16;
                        } else {
                            commentID = 0x53;
                        }
                    } else {
                        nText = SKILLZONE_TEXT_BULLSEYE_STEAL;
                        if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                            commentID = 0x17;
                        } else {
                            commentID = 0x1C;
                        }
                    }
                    stolenLockedState = 2;
                }
                gCaptureClaims[greenIndex].nRing = ring;
                gCaptureClaims[greenIndex].nOwner = PlayerID;
                gPlayers[PlayerID].collision[gPlayers[PlayerID].collisionCount] = collisionSurfaceID;
                gPlayers[PlayerID].collisionCount++;
                gPlayers[PlayerID].holeCollisions[GM_GetCurrentHoleIndex()]++;
                gCaptureShotPoints = GameModeSkillZoneCapture_GetMadeMoneyFromIndex(greenIndex);
                gCaptureShotPoints = GameModeSkillZoneBase_ScaleTargetPoints(gCaptureShotPoints, greenIndex);
                gCaptureShotPoints = GM_Earnings_ComputeBonusModifiers(gCaptureShotPoints,
                                                                       PlayerID, 1, 1, 1, NULL);
                gCaptureShotPoints = GM_Earnings_ComputeTOURCardModifiers(gCaptureShotPoints, PlayerID,
                                                                          NULL);
                GameModeSkillZoneCapture_ComputePlayerScore();
                if (nText != 0) {
                    GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gCaptureShotPoints, 0, 0, nText, 1);
                }
                if (!gSession.bReplay) {
                    GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gCaptureShotPoints, 0, 0,
                                      collisionSurfaceID, 1);
                    if (stolenLockedState == 0) {
                        GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gCaptureShotPoints, 0, 0,
                                          SKILLZONE_TEXT_CLAIMED, 1);
                    }
                    if (ring == SKILLZONE_RING_BULLSEYE) {
                        PhysicsBall_t* pBall;
                        Gaud_BullsEye();
                        pBall = &gPlayers[PlayerID].ball;
                        PsBallFx_PlayEffect(PSBALLFX_BULLSEYE, pBall, PlayerID, 0, 0.0f);
                        nMultiplier = gPlayers[PlayerID].shotmultiplier;
                        if (nMultiplier > 1) {
                            PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nMultiplier), pBall, PlayerID, 0, 0.0f);
                        }
                    } else {
                        Gaud_ScoreInRing();
                        nMultiplier = gPlayers[PlayerID].shotmultiplier;
                        if (nMultiplier > 1) {
                            PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nMultiplier), &gPlayers[PlayerID].ball,
                                                PlayerID, 0, 0.0f);
                        }
                    }
                }
            }
        }
    }
    if (commentID != -1) {
        GameModeSkillZoneBase_StartComment(commentID);
    }
}

// Starts the shot clock for the golfer whose shot it is. The commentary remarks on a golfer who is three or
// more targets behind.
static void GameModeSkillZoneCapture_SetupNextGolfer(void) {
    int i;
    s32 nPlayer0Targets;
    s32 nPlayer1Targets;
    int commentID = -1;
    gbCaptureShotClockOut = 0;
    GameModeSkillZoneBase_ClearPerShotData();
    GameModeStroke_SetupNextGolfer();
    nPlayer0Targets = GameModeSkillZoneCapture_GetTotalTargetsHit(0);
    nPlayer1Targets = GameModeSkillZoneCapture_GetTotalTargetsHit(1);
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if ((s8)GOLFERSTATE_GetCurrentState(i) == GS_PRE_SHOT) {
            GameModeSkillZoneCapture_SetShotClock(SKILLZONE_SHOT_CLOCK);
            if (PLAYER(i)->ballsHit == 0) {
                GameModeSkillZoneBase_SetCup_AlignGolfer(i, (s8)PLAYER(i)->currentCup);
            }
            if (i == 0 && nPlayer1Targets >= nPlayer0Targets + 3) {
                if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                    commentID = 0x4A;
                } else {
                    commentID = 0x4C;
                }
            } else if (i == 1 && nPlayer0Targets >= nPlayer1Targets + 3) {
                if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                    commentID = 0x4B;
                } else {
                    commentID = 0x4D;
                }
            }
        }
    }
    if (commentID != -1) {
        GameModeSkillZoneBase_PlayComment(commentID, COMMENT_PLAY_NEXT);
    }
}

static void GameModeSkillZoneCapture_LoadHole(void) {
    GameModeSkillZoneBase_SortCupsByDistanceFromTee();
    GameModeSkillZoneCapture_ClearPerHoleData();
}

static void GameModeSkillZoneCapture_RestartHole(void) {
    GameModeSkillZoneCapture_ClearPerHoleData();
    AI_DefaultTarget(0);
}

static void GameModeSkillZoneCapture_ClearPerHoleData(void) {
    int i;
    GameModeSkillZoneBase_ClearPerHoleData();
    for (i = 0; i < SKILLZONE_MAX_TARGETS; i++) {
        gCaptureClaims[i].nRing = SKILLZONE_RING_NONE;
        gCaptureClaims[i].nOwner = PLAYER_NONE;
    }
}

// Tells the front end, every frame, that the player's swing is under way.
static void GameModeSkillZoneCapture_UpdateSwingUI(int PlayerID) {
    if (gPlayers[PlayerID].swing.state != SW_IDLE_SWING) {
        GameMsg_Send(GAMEMSG_SWING_UNDER_WAY);
    }
}

// The game is one hole.
static u8 GameModeSkillZoneCapture_GameFinished(u8 predict) {
    return 1;
}

static void GameModeSkillZoneCapture_BallOOB(int PlayerID) {
    GameModeSkillZoneCapture_CheckShotAwards(PlayerID);
}

// The hole is over when a player holds enough targets to win.
static u8 GameModeSkillZoneCapture_HoleFinished(int PlayerID, u8 predict) {
    int i;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (GameModeSkillZoneCapture_GetTotalTargetsHit(i) >= SKILLZONECAPTURE_TARGETS_TO_WIN) {
            return 1;
        }
    }
    return 0;
}

// Who holds the target the player aims at, PLAYER_NONE when nobody does; -1 when the aim is not on a target.
s32 GameModeSkillZoneCapture_GetTargettedRingOwner(int PlayerID) {
    int greenIndex;
    if (gPlayers[PlayerID].targetedSurfaceID < SURFACE_TARGET_FIRST
        || gPlayers[PlayerID].targetedSurfaceID > SURFACE_TARGET_LAST) {
        return -1;
    }
    greenIndex = GameModeSkillZoneBase_GetGreenTargetted(PlayerID);
    return gCaptureClaims[greenIndex].nOwner;
}

// The ring the target the player aims at is held with, SKILLZONE_RING_NONE when it is free; -1 when the aim
// is not on a target.
s32 GameModeSkillZoneCapture_GetTargettedCapturedRing(int PlayerID) {
    if (gPlayers[PlayerID].targetedSurfaceID < SURFACE_TARGET_FIRST
        || gPlayers[PlayerID].targetedSurfaceID > SURFACE_TARGET_LAST) {
        return -1;
    }
    return gCaptureClaims[GameModeSkillZoneBase_GetGreenTargetted(PlayerID)].nRing;
}

// How many targets the player holds now.
int GameModeSkillZoneCapture_GetTotalTargetsHit(int PlayerID) {
    int count = 0;
    int i;
    for (i = 0; i < SKILLZONE_MAX_TARGETS; i++) {
        if (PlayerID == gCaptureClaims[i].nOwner) {
            count++;
        }
    }
    return count;
}

s32 GameModeSkillZoneCapture_GetRingOwnerFromIndex(int greenIndex) {
    return gCaptureClaims[greenIndex].nOwner;
}

s32 GameModeSkillZoneCapture_GetCapturedRingFromIndex(int greenIndex) {
    return gCaptureClaims[greenIndex].nRing;
}

// What a held target is worth by its ring alone, before the hole's and the player's modifiers; 0 when it is
// free.
s32 GameModeSkillZoneCapture_GetMadeMoneyFromIndex(int greenIndex) {
    if (gCaptureClaims[greenIndex].nOwner != PLAYER_NONE) {
        return gCaptureRingPoints[gCaptureClaims[greenIndex].nRing];
    }
    return 0;
}

// Works out every player's score again from the targets they hold now.
static void GameModeSkillZoneCapture_ComputePlayerScore(void) {
    int i;
    s32 bonusAmount;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        PLAYER(i)->totalMoney = 0;
    }
    for (i = 0; i < SKILLZONE_MAX_TARGETS; i++) {
        if (gCaptureClaims[i].nOwner != PLAYER_NONE) {
            bonusAmount = GameModeSkillZoneCapture_GetMadeMoneyFromIndex(i);
            bonusAmount = GameModeSkillZoneBase_ScaleTargetPoints(bonusAmount, i);
            bonusAmount = GM_Earnings_ComputeBonusModifiers(bonusAmount, gCaptureClaims[i].nOwner,
                                                            1, 1, 1, NULL);
            bonusAmount = GM_Earnings_ComputeTOURCardModifiers(bonusAmount, gCaptureClaims[i].nOwner, NULL);
            gPlayers[gCaptureClaims[i].nOwner].totalMoney += bonusAmount;
        }
    }
}

s32 GameModeSkillZoneCapture_GetShotEarned(s32 PlayerID) {
    return gCaptureShotPoints;
}

static void GameModeSkillZoneCapture_HitBall(int PlayerID) {
    GameModeSkillZoneCapture_SetShotClock(-1);
    Gaud_StopShotClock();
}

// The player took too long: the shot is over and will claim nothing.
void GameModeSkillZoneCapture_ShotClockOut(void) {
    GOLFERSTATE_Switch(GS_SIMULATE, gCurrentPlayer);
    GUI_HideAllToggleUI();
    Gaud_StopShotClock();
    gbCaptureShotClockOut = 1;
}

// The player holding enough targets wins and is paid the score, if they play with a profile; the other's
// goes to 0, and the commentary remarks on a loser who holds no target at all.
static void GameModeSkillZoneCapture_EndGame(void) {
    int i;
    int commentID = -1;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (GameModeSkillZoneCapture_GetTotalTargetsHit(i) < SKILLZONECAPTURE_TARGETS_TO_WIN) {
            PLAYER(i)->totalMoney = 0;
            if (GameModeSkillZoneCapture_GetTotalTargetsHit(i) == 0) {
                commentID = 0x48;
            }
        } else {
            EASBio_SetCurrentGameWon(1);
            GM_Earnings_AwardMoney(i, PLAYER(i)->totalMoney, NULL);
        }
    }
    if (commentID != -1) {
        GameModeSkillZoneBase_PlayComment(commentID, COMMENT_PLAY_NEXT);
    }
}

// A target's TargetType: closed when it is locked by a bullseye, else which player holds it, open when
// neither does.
static s32 GameModeSkillZoneCapture_GreenType(int PlayerID, int iGreenIndex) {
    if (gCaptureClaims[iGreenIndex].nRing == SKILLZONE_RING_BULLSEYE) {
        return TARGETTYPE_CLOSED;
    }
    if (gCaptureClaims[iGreenIndex].nOwner == 0) {
        return TARGETTYPE_PLAYER_0;
    }
    if (gCaptureClaims[iGreenIndex].nOwner == 1) {
        return TARGETTYPE_PLAYER_1;
    }
    return TARGETTYPE_OPEN;
}

void GameMsg_Send5Ints(int nMsg, s32 nA, s32 nB, s32 nC, s32 nD, s32 nE) {
    GameMsg_Send5(nMsg, 0, &nA, &nB, &nC, &nD, &nE);
}

// Starts the HUD's shot clock at nClock; -1 switches it off. Mode 15 uses it too.
void GameModeSkillZoneCapture_SetShotClock(s32 nClock) {
    GameMsg_SendInt(GAMEMSG_SHOT_CLOCK, nClock);
}
