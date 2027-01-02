// GameMode_SkillZoneTargetToTarget.c: game mode 17, a target game: 5 balls to hit the hole's targets in
// order, nearest the tee first. What a ball lands on can earn points and more balls.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/earnings.h"

// The player's weather and wind options, put back when the game ends.
s32 gTargetToTargetSavedWeather = WEATHER_OPTION_MODE_CLEAR;
s32 gTargetToTargetShotPoints;          // what the last shot scored, leaving out the all-targets prize
s32 gTargetToTargetShotBalls;           // the extra balls the last shot earned
s32 gTargetToTargetSavedWind;

static void  GameModeSkillZoneTargetToTarget_Shutdown(void);
static void  GameModeSkillZoneTargetToTarget_StartGamePreData(void);
static u8    GameModeSkillZoneTargetToTarget_GoToPlayoff(u8 predict);
static s32   GameModeSkillZoneTargetToTarget_GetHonors(int ignore);
static void  GameModeSkillZoneTargetToTarget_EndGolferTurn(int PlayerID);
static void  GameModeSkillZoneTargetToTarget_CheckShotAwards(int PlayerID);
static void  GameModeSkillZoneTargetToTarget_SetupNextGolfer(void);
static void  GameModeSkillZoneTargetToTarget_LoadHole(void);
static void  GameModeSkillZoneTargetToTarget_RestartHole(void);
static void  GameModeSkillZoneTargetToTarget_ClearPerHoleData(void);
static void  GameModeSkillZoneTargetToTarget_UpdateSwingUI(int PlayerID);
static u8    GameModeSkillZoneTargetToTarget_GameFinished(u8 predict);
static void  GameModeSkillZoneTargetToTarget_BallOOB(int PlayerID);
static u8    GameModeSkillZoneTargetToTarget_HoleFinished(int PlayerID, u8 predict);
static void  GameModeSkillZoneTargetToTarget_GetIDScore(s32 surfaceID, s32* bonusMoney, s32* bonusBalls);
static u8    GameModeSkillZoneTargetToTarget_PickPrevTarget(int PlayerID);
static u8    GameModeSkillZoneTargetToTarget_PickTarget(int PlayerID);
static s32   GameModeSkillZoneTargetToTarget_GreenType(int PlayerID, int iGreenIndex);
static void  GameModeSkillZoneTargetToTarget_EndGame(void);

// Mode 17's callbacks and rules. The list of targets starts empty and fills as the hole loads.
void GameModeSkillZoneTargetToTarget_Init(void) {
    gpGame->pfnInit = GameModeSkillZoneTargetToTarget_Init;
    gpGame->pfnShutdown = GameModeSkillZoneTargetToTarget_Shutdown;
    gpGame->pfnSetupNextGolfer = GameModeSkillZoneTargetToTarget_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeSkillZoneTargetToTarget_GetHonors;
    gpGame->pfnHoleFinished = GameModeSkillZoneTargetToTarget_HoleFinished;
    gpGame->pfnGameFinished = GameModeSkillZoneTargetToTarget_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeSkillZoneTargetToTarget_GoToPlayoff;
    gpGame->pfnEndGolferTurn = GameModeSkillZoneTargetToTarget_EndGolferTurn;
    gpGame->pfnCheckShotAwards = GameModeSkillZoneTargetToTarget_CheckShotAwards;
    gpGame->pfnLoadHole = GameModeSkillZoneTargetToTarget_LoadHole;
    gpGame->pfnSwingUpdate = GameModeSkillZoneTargetToTarget_UpdateSwingUI;
    gpGame->pfnRestartHole = GameModeSkillZoneTargetToTarget_RestartHole;
    gpGame->pfnStartGamePreData = GameModeSkillZoneTargetToTarget_StartGamePreData;
    gpGame->pfnBallOOB = GameModeSkillZoneTargetToTarget_BallOOB;
    gpGame->pfnPickPrevTarget = GameModeSkillZoneTargetToTarget_PickPrevTarget;
    gpGame->pfnPickTarget = GameModeSkillZoneTargetToTarget_PickTarget;
    gpGame->pfnGreenType = GameModeSkillZoneTargetToTarget_GreenType;
    gpGame->pfnEndGame = GameModeSkillZoneTargetToTarget_EndGame;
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
    gpGame->nMinGolfers = 1;
    gpGame->nMaxGolfers = 1;
    gpGame->nPreShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nPostShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nCurrentRound = 0;
    gSkillZoneNumCups = 0;
    gSession.nPinSet = 0;
    GM_SetCurrentHole(0);
}

static void GameModeSkillZoneTargetToTarget_Shutdown(void) {
    gSession.options.nWeather = gTargetToTargetSavedWeather;
    gSession.options.nWind = gTargetToTargetSavedWind;
}

// The game is played in clear, calm weather.
static void GameModeSkillZoneTargetToTarget_StartGamePreData(void) {
    gTargetToTargetSavedWeather = gSession.options.nWeather;
    gTargetToTargetSavedWind = gSession.options.nWind;
    gSession.options.nWeather = WEATHER_OPTION_MODE_CLEAR;
    gSession.options.nWind = WIND_CALM;
}

static u8 GameModeSkillZoneTargetToTarget_GoToPlayoff(u8 predict) {
    return 0;
}

// Player 0 starts, then the players with balls left take turns, leaving out the player ignore.
static s32 GameModeSkillZoneTargetToTarget_GetHonors(int ignore) {
    int i;
    int nextup;
    u8 juststarted = 1;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] != 0) {
            juststarted = 0;
        }
    }
    if (juststarted) {
        return 0;
    }
    nextup = gCurrentPlayer;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        nextup++;
        if (nextup >= gNumPlayersSetUp) {
            nextup = 0;
        }
        if (nextup != ignore && gPlayers[nextup].ballsHit != 0) {
            return nextup;
        }
    }
    return PLAYER_NONE;
}

// The shot is over: the ball goes back to where it was hit from.
static void GameModeSkillZoneTargetToTarget_EndGolferTurn(int PlayerID) {
    if (gReplayData.bShotSaved) {
        Mem_cpy(&gPlayers[PlayerID].ball, &gReplayData.player.ball, sizeof(PhysicsBall_t));
    } else {
        Physics_InitBall(&gPlayers[PlayerID].ball,
                    &gPlayers[PlayerID].ball.pTerrainData->tee[gSession.nTeeSet[PlayerID]].x, PlayerID);
    }
    gPlayers[PlayerID].ballsHit--;
}

// Scores a finished shot by the surface its ball ended on. A target counts as hit only when it is the
// player's next one and the shot is short of the drive line; any other ball on a target earns nothing.
static void GameModeSkillZoneTargetToTarget_CheckShotAwards(int PlayerID) {
    s32 collisionSurfaceID;
    s8 greenIndex;
    SZ_BullsEyeColors_t ring;
    int commentID;
    int UIMessageSent;
    f32 distance;
    s32 nMultiplier;
    PhysicsBall_t* pBall;
    commentID = -1;
    UIMessageSent = 0;
    collisionSurfaceID = gPlayers[PlayerID].ball.surfaceID;
    distance = GameAnalysis_GetCurrentBallFlightDistance(PlayerID);
    GameModeSkillZoneTargetToTarget_GetIDScore(collisionSurfaceID, &gTargetToTargetShotPoints,
                                               &gTargetToTargetShotBalls);
    if (collisionSurfaceID >= SURFACE_TARGET_FIRST && collisionSurfaceID <= SURFACE_TARGET_LAST
        && !GameModeSkillZoneBase_IsLongDrive(PlayerID, distance)) {
        greenIndex = GameModeSkillZoneBase_GetGreenIndexHit(PlayerID);
        ring = GameModeSkillZoneBase_GetBullsEyeColor(collisionSurfaceID);
        if (greenIndex == gPlayers[PlayerID].currentGreenIndex) {
            gPlayers[PlayerID].currentGreenIndex++;
            if (gPlayers[PlayerID].currentGreenIndex >= gSkillZoneNumCups) {
                gPlayers[PlayerID].currentGreenIndex = 0;
            }
            gPlayers[PlayerID].currentStreak++;
            if (gPlayers[PlayerID].currentStreak > gPlayers[PlayerID].bestStreak) {
                gPlayers[PlayerID].bestStreak = gPlayers[PlayerID].currentStreak;
            }
            gPlayers[PlayerID].greensHit[greenIndex]++;
            gPlayers[PlayerID].totalTargetsHit++;
            // Every target has now been hit: the prize, with 100 for each ball left, the one just played
            // included, instead of the target's points.
            if (gSkillZoneNumCups == GameModeSkillZoneBase_CountGreensHit(PlayerID)) {
                gTargetToTargetShotPoints = GameModeSkillZoneBase_GetHitAllTargetsBonus();
                gTargetToTargetShotPoints += gPlayers[PlayerID].ballsHit * 100;
                gTargetToTargetShotPoints = GM_Earnings_ComputeBonusModifiers(gTargetToTargetShotPoints,
                                                                              PlayerID, 1, 1, 1, NULL);
                gTargetToTargetShotPoints = GM_Earnings_ComputeTOURCardModifiers(gTargetToTargetShotPoints,
                                                                                 PlayerID, NULL);
                GM_Earnings_AwardMoney(PlayerID, gTargetToTargetShotPoints, NULL);
                gPlayers[PlayerID].holeCollisions[GM_GetCurrentHoleIndex()]++;
                UIMessageSent = 1;
                gPlayers[PlayerID].totalMoney += gTargetToTargetShotPoints;
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTargetToTargetShotPoints, 0, 0,
                                  SKILLZONE_TEXT_ALL_TARGETS, 1);
                gTargetToTargetShotPoints = 0;
                if (gPlayers[PlayerID].allTargetsHit == 0) {
                    gPlayers[PlayerID].allTargetsHit = 1;
                    if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                        commentID = 0x2B;
                    } else {
                        commentID = 0x2C;
                    }
                }
            }
            if (commentID == -1) {
                switch (gSkillZoneNumCups - GameModeSkillZoneBase_CountGreensHit(PlayerID)) {
                case 1:
                    if (Misc_RandFunc(RANDOM_GAME) & 1) {
                        commentID = 0x26;
                    } else {
                        commentID = 0x43;
                    }
                    break;
                case 2:
                    if (Misc_RandFunc(RANDOM_GAME) & 1) {
                        commentID = 0x27;
                    } else {
                        commentID = 0x44;
                    }
                    break;
                case 3:
                    if (Misc_RandFunc(RANDOM_GAME) & 1) {
                        commentID = 0x28;
                    } else {
                        commentID = 0x45;
                    }
                    break;
                case 4:
                    commentID = 0x29;
                    break;
                case 5:
                    commentID = 0x2A;
                    break;
                default:
                    if (GameModeSkillZoneBase_CountGreensHit(PlayerID) <= gSkillZoneNumCups / 4) {
                        if (gTargetToTargetShotBalls == 1) {
                            if (Misc_RandFunc(RANDOM_GAME) & 1) {
                                commentID = 0x36;
                            } else {
                                commentID = 0x37;
                            }
                        } else {
                            switch (Misc_RandFunc(RANDOM_GAME) & 3) {
                            case 0:
                                commentID = 0x4F;
                                break;
                            case 1:
                                commentID = 0x50;
                                break;
                            case 2:
                                commentID = 0x51;
                                break;
                            case 3:
                                commentID = 0x4F;
                                break;
                            }
                        }
                    } else {
                        switch (Misc_RandFunc(RANDOM_GAME) & 7) {
                        case 0:
                        case 1:
                            commentID = 0x46;
                            break;
                        case 2:
                        case 3:
                            commentID = 0x47;
                            break;
                        case 4:
                            commentID = 0x32;
                            break;
                        case 5:
                            commentID = 0x31;
                            break;
                        case 6:
                            commentID = 0x12;
                            break;
                        case 7:
                            commentID = 0x11;
                            break;
                        }
                    }
                    break;
                }
            }
            if (collisionSurfaceID == SURFACE_TARGET3_BULLSEYE
                || collisionSurfaceID == SURFACE_TARGET4_BULLSEYE
                || collisionSurfaceID == SURFACE_TARGET5_BULLSEYE) {
                gPlayers[PlayerID].bullsEyes++;
                Gaud_BullsEye();
                pBall = &gPlayers[PlayerID].ball;
                PsBallFx_PlayEffect(PSBALLFX_BULLSEYE, pBall, PlayerID, 0, 0.0f);
                commentID = 0x1D;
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
            if (UIMessageSent == 0) {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, collisionSurfaceID, 1);
            }
        } else {
            GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, SKILLZONE_TEXT_WRONG_TARGET, 1);
            gTargetToTargetShotPoints = 0;
            gPlayers[PlayerID].currentStreak = 0;
            gTargetToTargetShotBalls = 0;
            if (Misc_RandFunc(RANDOM_GAME) & 1) {
                commentID = 0xB;
            } else {
                commentID = 0xD;
            }
        }
    } else {
        gPlayers[PlayerID].currentStreak = 0;
    }
    if (collisionSurfaceID >= SURFACE_TARGET_FIRST && collisionSurfaceID <= SURFACE_TARGET_LAST
        && GameModeSkillZoneBase_IsLongDrive(PlayerID, distance)) {
        gTargetToTargetShotPoints = 0;
        gTargetToTargetShotBalls = 0;
    }
    if (gTargetToTargetShotPoints != 0) {
        if (gTargetToTargetShotPoints > 0) {
            gTargetToTargetShotPoints = GM_Earnings_ComputeBonusModifiers(gTargetToTargetShotPoints,
                                                                          PlayerID, 1, 1, 1, NULL);
            gTargetToTargetShotPoints = GM_Earnings_ComputeTOURCardModifiers(gTargetToTargetShotPoints,
                                                                             PlayerID, NULL);
        } else if (commentID == -1) {
            if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                commentID = 0;
            } else {
                commentID = 0x4E;
            }
        }
        if (gTargetToTargetShotPoints + gPlayers[PlayerID].totalMoney < 0) {
            GM_Earnings_AwardMoney(PlayerID, -gPlayers[PlayerID].totalMoney, NULL);
        } else {
            GM_Earnings_AwardMoney(PlayerID, gTargetToTargetShotPoints, NULL);
        }
        gPlayers[PlayerID].totalMoney += gTargetToTargetShotPoints;
        if (gPlayers[PlayerID].totalMoney < 0) {
            gPlayers[PlayerID].totalMoney = 0;
        } else if (!gSession.bReplay) {
            if (GameModeSkillZoneBase_IsLongDrive(PlayerID, distance)) {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTargetToTargetShotPoints, 0, 0,
                                  SKILLZONE_TEXT_LONG_DRIVE, 1);
            } else {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTargetToTargetShotPoints, 0, 0,
                                  collisionSurfaceID, 1);
            }
            if (gTargetToTargetShotPoints > 0 && collisionSurfaceID < SURFACE_TARGET_FIRST) {
                Gaud_MoneyAward();
            }
        }
    }
    if (gTargetToTargetShotBalls != 0) {
        gPlayers[PlayerID].ballsHit += gTargetToTargetShotBalls;
        gPlayers[PlayerID].ballsEarned += gTargetToTargetShotBalls;
    }
    if (commentID != -1) {
        GameModeSkillZoneBase_StartComment(commentID);
    }
    GameModeSkillZoneBase_PostShotAwards1_Empty(PlayerID);
    GameModeSkillZoneBase_PostShotAwards2_Empty(PlayerID);
}

// Aims the golfer whose shot it is at their next target.
static void GameModeSkillZoneTargetToTarget_SetupNextGolfer(void) {
    int i;
    GameModeSkillZoneBase_ClearPerShotData();
    GameModeStroke_SetupNextGolfer();
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if ((s8)GOLFERSTATE_GetCurrentState(i) == GS_PRE_SHOT) {
            if (PLAYER(i)->currentCup != PLAYER(i)->currentGreenIndex) {
                GameModeSkillZoneBase_SetCup_AlignGolfer(i, PLAYER(i)->currentGreenIndex);
            }
        }
    }
}

static void GameModeSkillZoneTargetToTarget_LoadHole(void) {
    GameModeSkillZoneBase_SortCupsByDistanceFromTee();
    GameModeSkillZoneTargetToTarget_ClearPerHoleData();
}

static void GameModeSkillZoneTargetToTarget_RestartHole(void) {
    GameModeSkillZoneTargetToTarget_ClearPerHoleData();
    AI_DefaultTarget(0);
}

static void GameModeSkillZoneTargetToTarget_ClearPerHoleData(void) {
    int i;
    GameModeSkillZoneBase_ClearPerHoleData();
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gPlayers[i].currentGreenIndex = 0;
        gPlayers[i].ballsHit = SKILLZONETARGETTOTARGET_NUM_BALLS;
    }
}

// Tells the front end, every frame, that the player's swing is under way.
static void GameModeSkillZoneTargetToTarget_UpdateSwingUI(int PlayerID) {
    if (gPlayers[PlayerID].swing.state != SW_IDLE_SWING) {
        GameMsg_Send(GAMEMSG_SWING_UNDER_WAY);
    }
}

// The game is one hole.
static u8 GameModeSkillZoneTargetToTarget_GameFinished(u8 predict) {
    return 1;
}

static void GameModeSkillZoneTargetToTarget_BallOOB(int PlayerID) {
    GameModeSkillZoneTargetToTarget_CheckShotAwards(PlayerID);
}

// The hole is over when player 0 has hit every target, or nobody has a ball left.
static u8 GameModeSkillZoneTargetToTarget_HoleFinished(int PlayerID, u8 predict) {
    int i;
    if (gSkillZoneNumCups == GameModeSkillZoneBase_CountGreensHit(0)) {
        return 1;
    }
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->ballsHit != 0) {
            return 0;
        }
    }
    return 1;
}

// The points and extra balls a surface earns, from the prize table: none when it has no row there.
static void GameModeSkillZoneTargetToTarget_GetIDScore(s32 surfaceID, s32* bonusMoney, s32* bonusBalls) {
    int i;
    *bonusMoney = 0;
    *bonusBalls = 0;
    for (i = 0; i < NUM_MINI_PRIZES; i++) {
        if (surfaceID == gEarningsTable.aMini[i].nId) {
            *bonusMoney = gEarningsTable.aMini[i].nTargetToTargetPoints;
            *bonusBalls = gEarningsTable.aMini[i].nBallsOrMultiplier;
        }
    }
}

// The targets come in a fixed order, so both target buttons aim at the next one again.
static u8 GameModeSkillZoneTargetToTarget_PickPrevTarget(int PlayerID) {
    GameModeSkillZoneBase_SetCup(PlayerID, gPlayers[PlayerID].currentGreenIndex);
    return 1;
}

static u8 GameModeSkillZoneTargetToTarget_PickTarget(int PlayerID) {
    GameModeSkillZoneBase_SetCup(PlayerID, gPlayers[PlayerID].currentGreenIndex);
    return 1;
}

s32 GameModeSkillZoneTargetToTarget_GetShotEarned(s32 PlayerID) {
    return gTargetToTargetShotPoints;
}

// A target's TargetType: TARGETTYPE_OPEN for the player's next one, TARGETTYPE_CLOSED for the others.
static s32 GameModeSkillZoneTargetToTarget_GreenType(int PlayerID, int iGreenIndex) {
    return iGreenIndex != gPlayers[PlayerID].currentGreenIndex;
}

s32 GameModeSkillZoneTargetToTarget_GetExtraBallsEarned(s32 PlayerID) {
    return gTargetToTargetShotBalls;
}

// Every finished game counts as won in the player's EA Sports Bio.
static void GameModeSkillZoneTargetToTarget_EndGame(void) {
    EASBio_SetCurrentGameWon(1);
}
