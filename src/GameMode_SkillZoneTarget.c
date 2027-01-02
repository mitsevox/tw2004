// GameMode_SkillZoneTarget.c: game mode 16, a target game: 20 balls to hit the hole's targets in any order.
// A target scores up to 4 times. The hit that completes the set, and each scoring hit after it, earns a
// prize instead of the target's points.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/earnings.h"

// The player's weather and wind options, put back when the game ends.
s32 gTargetSavedWeather = WEATHER_OPTION_MODE_CLEAR;
s32 gTargetShotPoints;              // what the last shot scored, leaving out the all-targets prize
s32 gTargetBonusMultiplier;         // the points multiplier from the bonus objects this shot has hit
s32 gTargetSavedWind;

static void  GameModeSkillZoneTarget_Shutdown(void);
static void  GameModeSkillZoneTarget_StartGamePreData(void);
static u8    GameModeSkillZoneTarget_GoToPlayoff(u8 predict);
static s32   GameModeSkillZoneTarget_GetHonors(int ignore);
static void  GameModeSkillZoneTarget_EndGolferTurn(int PlayerID);
static void  GameModeSkillZoneTarget_CheckShotAwards(int PlayerID);
static void  GameModeSkillZoneTarget_SetupNextGolfer(void);
static void  GameModeSkillZoneTarget_LoadHole(void);
static void  GameModeSkillZoneTarget_RestartHole(void);
static void  GameModeSkillZoneTarget_ClearPerHoleData(void);
static void  GameModeSkillZoneTarget_UpdateSwingUI(int PlayerID);
static u8    GameModeSkillZoneTarget_GameFinished(u8 predict);
static void  GameModeSkillZoneTarget_BallOOB(int PlayerID);
static u8    GameModeSkillZoneTarget_HoleFinished(int PlayerID, u8 predict);
static void  GameModeSkillZoneTarget_GetIDScore(s32 surfaceID, s32* bonusAmount);
static s32   GameModeSkillZoneTarget_GreenType(int PlayerID, int nGreenIndex);
static void  GameModeSkillZoneTarget_CollisionActor(int PlayerID, int actorID);
static void  GameModeSkillZoneTarget_EndGame(void);

// Mode 16's callbacks and rules. The list of targets starts empty and fills as the hole loads.
void GameModeSkillZoneTarget_Init(void) {
    gpGame->pfnInit = GameModeSkillZoneTarget_Init;
    gpGame->pfnShutdown = GameModeSkillZoneTarget_Shutdown;
    gpGame->pfnSetupNextGolfer = GameModeSkillZoneTarget_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeSkillZoneTarget_GetHonors;
    gpGame->pfnHoleFinished = GameModeSkillZoneTarget_HoleFinished;
    gpGame->pfnGameFinished = GameModeSkillZoneTarget_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeSkillZoneTarget_GoToPlayoff;
    gpGame->pfnEndGolferTurn = GameModeSkillZoneTarget_EndGolferTurn;
    gpGame->pfnCheckShotAwards = GameModeSkillZoneTarget_CheckShotAwards;
    gpGame->pfnLoadHole = GameModeSkillZoneTarget_LoadHole;
    gpGame->pfnSwingUpdate = GameModeSkillZoneTarget_UpdateSwingUI;
    gpGame->pfnRestartHole = GameModeSkillZoneTarget_RestartHole;
    gpGame->pfnStartGamePreData = GameModeSkillZoneTarget_StartGamePreData;
    gpGame->pfnBallOOB = GameModeSkillZoneTarget_BallOOB;
    gpGame->pfnPickPrevTarget = GameModeSkillZoneBase_PickPrevTarget;
    gpGame->pfnPickTarget = GameModeSkillZoneBase_PickTarget;
    gpGame->pfnGreenType = GameModeSkillZoneTarget_GreenType;
    gpGame->pfnCollisionActor = GameModeSkillZoneTarget_CollisionActor;
    gpGame->pfnEndGame = GameModeSkillZoneTarget_EndGame;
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

static void GameModeSkillZoneTarget_Shutdown(void) {
    gSession.options.nWeather = gTargetSavedWeather;
    gSession.options.nWind = gTargetSavedWind;
}

// The game is always played in clear, calm weather.
static void GameModeSkillZoneTarget_StartGamePreData(void) {
    gTargetSavedWeather = gSession.options.nWeather;
    gTargetSavedWind = gSession.options.nWind;
    gSession.options.nWeather = WEATHER_OPTION_MODE_CLEAR;
    gSession.options.nWind = WIND_CALM;
}

static u8 GameModeSkillZoneTarget_GoToPlayoff(u8 predict) {
    return 0;
}

// Player 0 starts, then the players with balls left take turns, leaving out the player ignore.
static s32 GameModeSkillZoneTarget_GetHonors(int ignore) {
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
static void GameModeSkillZoneTarget_EndGolferTurn(int PlayerID) {
    if (gReplayData.bShotSaved) {
        Mem_cpy(&gPlayers[PlayerID].ball, &gReplayData.player.ball, sizeof(PhysicsBall_t));
    } else {
        Physics_InitBall(&gPlayers[PlayerID].ball,
                    &gPlayers[PlayerID].ball.pTerrainData->tee[gSession.nTeeSet[PlayerID]].x, PlayerID);
    }
    gPlayers[PlayerID].ballsHit--;
    if (gPlayers[PlayerID].shotmultiplier > 1) {
        gPlayers[PlayerID].bonusBallsHit++;
    }
}

// Scores a finished shot by the surface its ball ended on. A target counts as hit only short of the drive
// line; a ball on a target past the line is a drive, and scores only if it is the player's longest.
static void GameModeSkillZoneTarget_CheckShotAwards(int PlayerID) {
    s32 collisionSurfaceID;
    s8 greenIndex;
    SZ_BullsEyeColors_t ring;
    s32 commentID;
    f32 distance;
    s32 nMultiplier;
    PhysicsBall_t* pBall;
    commentID = -1;
    collisionSurfaceID = gPlayers[PlayerID].ball.surfaceID;
    distance = GameAnalysis_GetCurrentBallFlightDistance(PlayerID);
    GameModeSkillZoneTarget_GetIDScore(collisionSurfaceID, &gTargetShotPoints);
    if (collisionSurfaceID >= SURFACE_TARGET_FIRST && collisionSurfaceID <= SURFACE_TARGET_LAST
        && !GameModeSkillZoneBase_IsLongDrive(PlayerID, distance)) {
        greenIndex = GameModeSkillZoneBase_GetGreenIndexHit(PlayerID);
        ring = GameModeSkillZoneBase_GetBullsEyeColor(collisionSurfaceID);
        gPlayers[PlayerID].currentStreak++;
        if (gPlayers[PlayerID].currentStreak > gPlayers[PlayerID].bestStreak) {
            gPlayers[PlayerID].bestStreak = gPlayers[PlayerID].currentStreak;
        }
        if (gPlayers[PlayerID].greensHit[greenIndex] > SKILLZONE_MAX_TARGET_HITS - 1) {
            gTargetShotPoints = 0;
            GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, SKILLZONE_TEXT_CLOSED_OUT, 1);
            Gaud_TargetClosedOut();
            commentID = 2;
        } else {
            gPlayers[PlayerID].greensHit[greenIndex]++;
            gPlayers[PlayerID].totalTargetsHit++;
            // Every target has now been hit: the prize, on this hit and on each later one that still counts.
            if (gSkillZoneNumCups == GameModeSkillZoneBase_CountGreensHit(PlayerID)) {
                gTargetShotPoints = GameModeSkillZoneBase_GetHitAllTargetsBonus();
                gTargetShotPoints =
                    GM_Earnings_ComputeBonusModifiers(gTargetShotPoints, PlayerID, 1, 1, 1, NULL);
                gTargetShotPoints = GM_Earnings_ComputeTOURCardModifiers(gTargetShotPoints, PlayerID, NULL);
                GM_Earnings_AwardMoney(PlayerID, gTargetShotPoints, NULL);
                gPlayers[PlayerID].holeCollisions[GM_GetCurrentHoleIndex()]++;
                gPlayers[PlayerID].totalMoney += gTargetShotPoints;
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTargetShotPoints, 0, 0,
                                  SKILLZONE_TEXT_ALL_TARGETS, 1);
                gTargetShotPoints = 0;
                if (gPlayers[PlayerID].allTargetsHit == 0) {
                    gPlayers[PlayerID].allTargetsHit = 1;
                    if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                        commentID = 0x2B;
                    } else {
                        commentID = 0x2C;
                    }
                }
            }
            if (collisionSurfaceID == SURFACE_TARGET3_BULLSEYE
                || collisionSurfaceID == SURFACE_TARGET4_BULLSEYE
                || collisionSurfaceID == SURFACE_TARGET5_BULLSEYE) {
                gPlayers[PlayerID].bullsEyes++;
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
            if (commentID == -1) {
                switch (gPlayers[PlayerID].shotmultiplier) {
                case 2:
                    commentID = 0x32;
                    break;
                case 3:
                    commentID = 0x33;
                    break;
                case 5:
                    commentID = 0x31;
                    break;
                default:
                    switch (GameModeSkillZoneBase_GetBullsEyeColor(collisionSurfaceID)) {
                    case SKILLZONE_RING_BULLSEYE:
                        commentID = 0x1D;
                        break;
                    case SKILLZONE_RING_1:
                        commentID = 0x1E;
                        break;
                    case SKILLZONE_RING_2:
                        commentID = 0x1F;
                        break;
                    case SKILLZONE_RING_3:
                        commentID = 0x21;
                        break;
                    case SKILLZONE_RING_4:
                        commentID = 0x20;
                        break;
                    }
                    break;
                }
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, collisionSurfaceID, 1);
            }
        }
    } else {
        gPlayers[PlayerID].currentStreak = 0;
    }
    if (collisionSurfaceID >= SURFACE_TARGET_FIRST && collisionSurfaceID <= SURFACE_TARGET_LAST
        && GameModeSkillZoneBase_IsLongDrive(PlayerID, distance)) {
        if (distance > gPlayers[PlayerID].longestDrive) {
            gPlayers[PlayerID].longestDrive = distance;
            if (commentID == -1) {
                switch (Misc_RandFunc(RANDOM_GAME) & 3) {
                case 0:
                    commentID = 0x31;
                    break;
                case 1:
                    commentID = 0x32;
                    break;
                default:
                    commentID = 0x33;
                    break;
                }
            }
        } else {
            gTargetShotPoints = 0;
            if (commentID == -1) {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, SKILLZONE_TEXT_SHORT_DRIVE, 1);
                switch (Misc_RandFunc(RANDOM_GAME) & 3) {
                case 0:
                    commentID = 0x2F;
                    break;
                case 1:
                    commentID = 1;
                    break;
                default:
                    commentID = 0x30;
                    break;
                }
            }
        }
    }
    if (gTargetShotPoints != 0) {
        if (gTargetShotPoints > 0) {
            gTargetShotPoints = (f32)gTargetShotPoints * gPlayers[PlayerID].shotmultiplier;
            gTargetShotPoints = (f32)(gTargetShotPoints * gTargetBonusMultiplier);
            gTargetShotPoints = GM_Earnings_ComputeBonusModifiers(gTargetShotPoints, PlayerID, 1, 1, 1, NULL);
            gTargetShotPoints = GM_Earnings_ComputeTOURCardModifiers(gTargetShotPoints, PlayerID, NULL);
        } else if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
            GameModeSkillZoneBase_StartComment(0);
        } else {
            GameModeSkillZoneBase_StartComment(0x4E);
        }
        if (gTargetShotPoints + gPlayers[PlayerID].totalMoney < 0) {
            GM_Earnings_AwardMoney(PlayerID, -gPlayers[PlayerID].totalMoney, NULL);
        } else {
            GM_Earnings_AwardMoney(PlayerID, gTargetShotPoints, NULL);
        }
        gPlayers[PlayerID].totalMoney += gTargetShotPoints;
        if (gPlayers[PlayerID].totalMoney < 0) {
            gPlayers[PlayerID].totalMoney = 0;
        } else if (!gSession.bReplay) {
            if (GameModeSkillZoneBase_IsLongDrive(PlayerID, distance)) {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTargetShotPoints, 0, 0,
                                  SKILLZONE_TEXT_LONG_DRIVE, 1);
            } else {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTargetShotPoints, 0, 0, collisionSurfaceID, 1);
            }
            if (gTargetShotPoints > 0 && collisionSurfaceID < SURFACE_TARGET_FIRST) {
                Gaud_MoneyAward();
            }
        }
    }
    if (commentID != -1) {
        GameModeSkillZoneBase_StartComment(commentID);
    }
    GameModeSkillZoneBase_PostShotAwards1_Empty(PlayerID);
    GameModeSkillZoneBase_PostShotAwards2_Empty(PlayerID);
}

static void GameModeSkillZoneTarget_SetupNextGolfer(void) {
    int i;
    GameModeSkillZoneBase_ClearPerShotData();
    GameModeStroke_SetupNextGolfer();
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if ((s8)GOLFERSTATE_GetCurrentState(i) == GS_PRE_SHOT) {
            GameModeSkillZoneBase_SetupBonusBall(i);
            // Never true: the hole ends with the last ball.
            if (PLAYER(i)->ballsHit == 0) {
                GameModeSkillZoneBase_SetCup_AlignGolfer(i, (s8)PLAYER(i)->currentCup);
            }
        }
    }
    gTargetBonusMultiplier = 1;
}

static void GameModeSkillZoneTarget_LoadHole(void) {
    GameModeSkillZoneBase_SortCupsByDistanceFromTee();
    GameModeSkillZoneTarget_ClearPerHoleData();
}

static void GameModeSkillZoneTarget_RestartHole(void) {
    GameModeSkillZoneTarget_ClearPerHoleData();
    AI_DefaultTarget(0);
}

static void GameModeSkillZoneTarget_ClearPerHoleData(void) {
    int i;
    GameModeSkillZoneBase_ClearPerHoleData();
    i = 0;
    while (i < NUM_PLAYER_SLOTS) {
        gPlayers[i++].ballsHit = SKILLZONETARGET_NUM_BALLS;
    }
}

// Tells the front end, every frame, that the player's swing is under way.
static void GameModeSkillZoneTarget_UpdateSwingUI(int PlayerID) {
    if (gPlayers[PlayerID].swing.state != SW_IDLE_SWING) {
        GameMsg_Send(GAMEMSG_SWING_UNDER_WAY);
    }
}

// The game is one hole.
static u8 GameModeSkillZoneTarget_GameFinished(u8 predict) {
    return 1;
}

static void GameModeSkillZoneTarget_BallOOB(int PlayerID) {
    GameModeSkillZoneTarget_CheckShotAwards(PlayerID);
}

// The hole is over when nobody has a ball left.
static u8 GameModeSkillZoneTarget_HoleFinished(int PlayerID, u8 predict) {
    int i;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->ballsHit != 0) {
            return 0;
        }
    }
    return 1;
}

// What a surface scores, from the prize table: 0 when it has no row there.
static void GameModeSkillZoneTarget_GetIDScore(s32 surfaceID, s32* bonusAmount) {
    int i;
    *bonusAmount = 0;
    for (i = 0; i < NUM_MINI_PRIZES; i++) {
        if (surfaceID == gEarningsTable.aMini[i].nId) {
            *bonusAmount = gEarningsTable.aMini[i].nTargetPoints;
        }
    }
}

s32 GameModeSkillZoneTarget_GetShotEarned(s32 PlayerID) {
    return gTargetShotPoints;
}

s32 GameModeSkillZoneTarget_GetDriveMultiplier(s32 PlayerID) {
    return gTargetBonusMultiplier;
}

// A target's TargetType: closed when it scores no more.
static s32 GameModeSkillZoneTarget_GreenType(int PlayerID, int nGreenIndex) {
    if (gPlayers[PlayerID].greensHit[nGreenIndex] > SKILLZONE_MAX_TARGET_HITS - 1) {
        return TARGETTYPE_CLOSED;
    }
    return TARGETTYPE_OPEN;
}

// The ball hit an object on its way: the points multiplier goes up by 2 to 6.
static void GameModeSkillZoneTarget_CollisionActor(int PlayerID, int actorID) {
    s32 nIndex = GameModeSkillZoneBase_GetBonusIndex(actorID);
    PsBallFx_PlayEffect(PSBALLFX_BULLSEYE, &gPlayers[PlayerID].ball, PlayerID, 0, 0.0f);
    gTargetBonusMultiplier += nIndex + 2;
}

// Every finished game counts as won in the player's EA Sports Bio.
static void GameModeSkillZoneTarget_EndGame(void) {
    EASBio_SetCurrentGameWon(1);
}
