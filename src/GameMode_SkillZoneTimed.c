// GameMode_SkillZoneTimed.c: game mode 13, a target game against the clock: 90 seconds to hit targets, in any
// order, as many as the time allows. Hits earn more time. The time left is in Player.timetaken.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/earnings.h"
#include "core/gameaudio.h"

// The player's weather and wind options, put back when the game ends.
s32 gTimedSavedWeather = WEATHER_OPTION_MODE_CLEAR;
// What the last shot earned, leaving out a target's first hit and the all-targets prize.
s32 gTimedShotPoints;
s32 gTimedShotSeconds;
s32 gTimedBonusMultiplier;      // the points multiplier from the bonus objects this shot has hit
s32 gTimedSavedWind;

static void  GameModeSkillZoneTimed_Shutdown(void);
static void  GameModeSkillZoneTimed_StartGamePreData(void);
static u8    GameModeSkillZoneTimed_GoToPlayoff(u8 predict);
static s32   GameModeSkillZoneTimed_GetHonors(int ignore);
static void  GameModeSkillZoneTimed_EndGolferTurn(int PlayerID);
static void  GameModeSkillZoneTimed_CheckShotAwards(int PlayerID);
static void  GameModeSkillZoneTimed_GetIDScore(s32 surfaceID, s32* bonusAmount, s32* time, s32* multiplier);
static void  GameModeSkillZoneTimed_SetupNextGolfer(void);
static void  GameModeSkillZoneTimed_LoadHole(void);
static void  GameModeSkillZoneTimed_InitialFlyByDone(int PlayerID);
static void  GameModeSkillZoneTimed_RestartHole(void);
static void  GameModeSkillZoneTimed_ClearPerHoleData(void);
static void  GameModeSkillZoneTimed_UpdateSwingUI(int PlayerID);
static u8    GameModeSkillZoneTimed_GameFinished(u8 predict);
static void  GameModeSkillZoneTimed_BallOOB(int PlayerID);
static void  GameModeSkillZoneTimed_Mulligan(int PlayerID);
static void  GameModeSkillZoneTimed_SetTimer(int PlayerID, int timer);
static u8    GameModeSkillZoneTimed_HoleFinished(int PlayerID, u8 predict);
static void  GameModeSkillZoneTimed_CollisionActor(int PlayerID, int actorID);
static s32   GameModeSkillZoneTimed_GreenType(int PlayerID, int iGreenIndex);
static void  GameModeSkillZoneTimed_EndGame(void);

// Mode 13's callbacks and rules. The list of targets starts empty and fills as the hole loads.
void GameModeSkillZoneTimed_Init(void) {
    gpGame->pfnInit = GameModeSkillZoneTimed_Init;
    gpGame->pfnShutdown = GameModeSkillZoneTimed_Shutdown;
    gpGame->pfnSetupNextGolfer = GameModeSkillZoneTimed_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeSkillZoneTimed_GetHonors;
    gpGame->pfnHoleFinished = GameModeSkillZoneTimed_HoleFinished;
    gpGame->pfnGameFinished = GameModeSkillZoneTimed_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeSkillZoneTimed_GoToPlayoff;
    gpGame->pfnEndGolferTurn = GameModeSkillZoneTimed_EndGolferTurn;
    gpGame->pfnCheckShotAwards = GameModeSkillZoneTimed_CheckShotAwards;
    gpGame->pfnLoadHole = GameModeSkillZoneTimed_LoadHole;
    gpGame->pfnSwingUpdate = GameModeSkillZoneTimed_UpdateSwingUI;
    gpGame->pfnInitialFlyByDone = GameModeSkillZoneTimed_InitialFlyByDone;
    gpGame->pfnRestartHole = GameModeSkillZoneTimed_RestartHole;
    gpGame->pfnStartGamePreData = GameModeSkillZoneTimed_StartGamePreData;
    gpGame->pfnBallOOB = GameModeSkillZoneTimed_BallOOB;
    gpGame->pfnMulligan = GameModeSkillZoneTimed_Mulligan;
    gpGame->pfnPickPrevTarget = GameModeSkillZoneBase_PickPrevTarget;
    gpGame->pfnPickTarget = GameModeSkillZoneBase_PickTarget;
    gpGame->pfnSetTimer = GameModeSkillZoneTimed_SetTimer;
    gpGame->pfnCollisionActor = GameModeSkillZoneTimed_CollisionActor;
    gpGame->pfnGreenType = GameModeSkillZoneTimed_GreenType;
    gpGame->pfnEndGame = GameModeSkillZoneTimed_EndGame;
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
    gpGame->nMulligans = GM_MULLIGANS_ANY;
    gpGame->nMinGolfers = 1;
    gpGame->nMaxGolfers = 1;
    gpGame->nPreShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nPostShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nCurrentRound = 0;
    GM_SetCurrentHole(0);
    gSkillZoneNumCups = 0;
    gSession.nSplitScreen = 0;
    gSession.nPinSet = 0;
}

static void GameModeSkillZoneTimed_Shutdown(void) {
    gSession.options.nWeather = gTimedSavedWeather;
    gSession.options.nWind = gTimedSavedWind;
}

// The game is played in clear, calm weather.
static void GameModeSkillZoneTimed_StartGamePreData(void) {
    gTimedSavedWeather = gSession.options.nWeather;
    gTimedSavedWind = gSession.options.nWind;
    gSession.options.nWeather = WEATHER_OPTION_MODE_CLEAR;
    gSession.options.nWind = WIND_CALM;
}

static u8 GameModeSkillZoneTimed_GoToPlayoff(u8 predict) {
    return 0;
}

// Player 0 starts, then the players with time left take turns, leaving out the player ignore.
static s32 GameModeSkillZoneTimed_GetHonors(int ignore) {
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
        if (nextup != ignore && gPlayers[nextup].timetaken[GM_GetCurrentHoleIndex()] != 0) {
            return nextup;
        }
    }
    return PLAYER_NONE;
}

// The shot is over: the ball goes back to where it was hit from.
static void GameModeSkillZoneTimed_EndGolferTurn(int PlayerID) {
    PlayNow_SendMessage18(PlayerID);
    if (gReplayData.bShotSaved) {
        Mem_cpy(&gPlayers[PlayerID].ball, &gReplayData.player.ball, sizeof(PhysicsBall_t));
    } else {
        Physics_InitBall(&gPlayers[PlayerID].ball,
                    &gPlayers[PlayerID].ball.pTerrainData->tee[gSession.nTeeSet[PlayerID]].x, PlayerID);
    }
    gPlayers[PlayerID].ballsHit++;
    if (gPlayers[PlayerID].shotmultiplier > 1) {
        gPlayers[PlayerID].bonusBallsHit++;
    }
}

// Scores a finished shot by the surface its ball ended on, which can be worth points and time. A target
// counts as hit only short of the drive line; a ball on a target past the line is a drive, and scores only if
// it is the player's longest.
static void GameModeSkillZoneTimed_CheckShotAwards(int PlayerID) {
    s32 multiplier;
    s32 collisionSurfaceID;
    int greenIndex;
    int commentID;
    int saveTimeBonus;
    int timeAwarded;
    f32 distance;
    f32 alreadyHitBonus;
    s32 nShotMultiplier;
    PhysicsBall_t* pBall;
    long i;
    s32 nEarlierHits;
    commentID = -1;
    collisionSurfaceID = gPlayers[PlayerID].ball.surfaceID;
    GameModeSkillZoneTimed_GetIDScore(collisionSurfaceID, &gTimedShotPoints, &gTimedShotSeconds, &multiplier);
    alreadyHitBonus = 1.0f;
    timeAwarded = 0;
    saveTimeBonus = gTimedShotSeconds != 0;
    distance = GameAnalysis_GetCurrentBallFlightDistance(PlayerID);
    if (collisionSurfaceID >= SURFACE_TARGET_FIRST && collisionSurfaceID <= SURFACE_TARGET_LAST
        && !GameModeSkillZoneBase_IsLongDrive(PlayerID, distance)) {
        greenIndex = GameModeSkillZoneBase_GetGreenIndexHit(PlayerID);
        gPlayers[PlayerID].currentStreak++;
        if (gPlayers[PlayerID].currentStreak > gPlayers[PlayerID].bestStreak) {
            gPlayers[PlayerID].bestStreak = gPlayers[PlayerID].currentStreak;
        }
        // A target hit before earns 0.75 of its points and time for each earlier hit, compounded.
        nEarlierHits = gPlayers[PlayerID].greensHit[greenIndex];
        for (i = 0; i < gPlayers[PlayerID].greensHit[greenIndex]; i++) {
            alreadyHitBonus *= 0.75f;
        }
        if (nEarlierHits == 0) {
            // The last target not yet hit earns the all-targets prize instead of its points and time. Any
            // other first hit adds 100 points and 5 seconds to what the surface earns.
            if (gSkillZoneNumCups - 1 == GameModeSkillZoneBase_CountGreensHit(PlayerID)) {
                alreadyHitBonus = 1.0f;
                gTimedShotPoints = GameModeSkillZoneBase_GetHitAllTargetsBonus();
                gTimedShotPoints = GM_Earnings_ComputeBonusModifiers(gTimedShotPoints, PlayerID, 1, 1, 1,
                                                                     NULL);
                gTimedShotPoints = GM_Earnings_ComputeTOURCardModifiers(gTimedShotPoints, PlayerID, NULL);
                GM_Earnings_AwardMoney(PlayerID, gTimedShotPoints, NULL);
                gPlayers[PlayerID].holeCollisions[GM_GetCurrentHoleIndex()]++;
                gTimedShotSeconds = 0;
                gPlayers[PlayerID].totalMoney += gTimedShotPoints;
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTimedShotPoints, 0, 0,
                                  SKILLZONE_TEXT_ALL_TARGETS, 1);
                gTimedShotPoints = 0;
                gTimedShotSeconds = 0;
                if (gPlayers[PlayerID].allTargetsHit == 0) {
                    gPlayers[PlayerID].allTargetsHit = 1;
                    if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                        commentID = 0x2B;
                    } else {
                        commentID = 0x2C;
                    }
                }
            } else {
                alreadyHitBonus = 1.0f;
                gTimedShotPoints += 100;
                gTimedShotPoints *= gPlayers[PlayerID].shotmultiplier;
                gTimedShotPoints = GameModeSkillZoneBase_ScaleTargetPoints(gTimedShotPoints, greenIndex);
                gTimedShotPoints = GM_Earnings_ComputeBonusModifiers(gTimedShotPoints, PlayerID, 1, 1, 1,
                                                                     NULL);
                gTimedShotPoints = GM_Earnings_ComputeTOURCardModifiers(gTimedShotPoints, PlayerID, NULL);
                GM_Earnings_AwardMoney(PlayerID, gTimedShotPoints, NULL);
                gPlayers[PlayerID].collision[gPlayers[PlayerID].collisionCount] = collisionSurfaceID;
                gPlayers[PlayerID].collisionCount++;
                gPlayers[PlayerID].holeCollisions[GM_GetCurrentHoleIndex()]++;
                gPlayers[PlayerID].totalMoney += gTimedShotPoints;
                gTimedShotSeconds += 5;
                gPlayers[PlayerID].bonusTimeEarned += gTimedShotSeconds * 60;
                PlayNow_SendMessage18(PlayerID);
                GameModeSkillZoneTimed_SetHudClock(gPlayers[PlayerID].timetaken[GM_GetCurrentHoleIndex()]
                                                   + gTimedShotSeconds * 60);
                timeAwarded = gTimedShotSeconds;
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTimedShotPoints, 0, 0,
                                  SKILLZONE_TEXT_NEW_TARGET, 1);
                GameMsg_Send3Ints(GAMEMSG_SKILLZONE_METER, gTimedShotSeconds * 60, 0, 0);
                gTimedShotPoints = 0;
                gTimedShotSeconds = 0;
                if (gPlayers[PlayerID].shotmultiplier > 1) {
                    commentID = 0x31;
                } else {
                    commentID = 0x22;
                }
            }
        } else {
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
        }
        if (gPlayers[PlayerID].greensHit[greenIndex] > SKILLZONE_MAX_TARGET_HITS - 1) {
            alreadyHitBonus = 0.0f;
            gTimedShotPoints = 0;
            gTimedShotSeconds = 0;
            GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, SKILLZONE_TEXT_CLOSED_OUT, 1);
            Gaud_TargetClosedOut();
            commentID = 2;
        } else {
            gPlayers[PlayerID].greensHit[greenIndex]++;
            gPlayers[PlayerID].totalTargetsHit++;
            if (collisionSurfaceID == SURFACE_TARGET3_BULLSEYE
                || collisionSurfaceID == SURFACE_TARGET4_BULLSEYE
                || collisionSurfaceID == SURFACE_TARGET5_BULLSEYE) {
                gPlayers[PlayerID].bullsEyes++;
                Gaud_BullsEye();
                pBall = &gPlayers[PlayerID].ball;
                PsBallFx_PlayEffect(PSBALLFX_BULLSEYE, pBall, PlayerID, 0, 0.0f);
                nShotMultiplier = gPlayers[PlayerID].shotmultiplier;
                if (nShotMultiplier > 1) {
                    PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nShotMultiplier), pBall, PlayerID, 0, 0.0f);
                }
            } else {
                Gaud_ScoreInRing();
                nShotMultiplier = gPlayers[PlayerID].shotmultiplier;
                if (nShotMultiplier > 1) {
                    PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nShotMultiplier), &gPlayers[PlayerID].ball,
                                        PlayerID, 0, 0.0f);
                }
            }
        }
    } else {
        gPlayers[PlayerID].currentStreak = 0;
    }
    if (collisionSurfaceID >= SURFACE_TARGET_FIRST && collisionSurfaceID <= SURFACE_TARGET_LAST
        && GameModeSkillZoneBase_IsLongDrive(PlayerID, distance)) {
        if (distance > gPlayers[PlayerID].longestDrive) {
            gPlayers[PlayerID].longestDrive = distance;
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
        } else {
            alreadyHitBonus = 0.0f;
            gTimedShotPoints = 0;
            gTimedShotSeconds = 0;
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
    if (gTimedShotSeconds != 0) {
        gTimedShotSeconds = gTimedShotSeconds * alreadyHitBonus;
        gPlayers[PlayerID].bonusTimeEarned += gTimedShotSeconds * 60;
        PlayNow_SendMessage18(PlayerID);
        GameModeSkillZoneTimed_SetHudClock(gPlayers[PlayerID].timetaken[GM_GetCurrentHoleIndex()]
                                           + gTimedShotSeconds * 60);
        timeAwarded = gTimedShotSeconds;
        if (!gSession.bReplay) {
            GameMsg_Send3Ints(GAMEMSG_SKILLZONE_METER, gTimedShotSeconds * 60, 0, 0);
        }
    }
    if (gTimedShotPoints != 0) {
        if (gTimedShotPoints > 0) {
            gTimedShotPoints = (f32)gTimedShotPoints * gPlayers[PlayerID].shotmultiplier;
            gTimedShotPoints = gTimedShotPoints * alreadyHitBonus;
            if (collisionSurfaceID >= SURFACE_TARGET_FIRST && collisionSurfaceID <= SURFACE_TARGET_LAST
                && !GameModeSkillZoneBase_IsLongDrive(PlayerID, distance)) {
                gTimedShotPoints = GameModeSkillZoneBase_ScaleTargetPoints(gTimedShotPoints, greenIndex);
                switch (gPlayers[PlayerID].shotmultiplier) {
                case 2:
                    commentID = 0x32;
                    break;
                case 3:
                    commentID = 0x33;
                    break;
                case 4:
                    break;
                case 5:
                    commentID = 0x31;
                    break;
                }
            }
            gTimedShotPoints = (f32)(gTimedShotPoints * gTimedBonusMultiplier);
            gTimedShotPoints = GM_Earnings_ComputeBonusModifiers(gTimedShotPoints, PlayerID, 1, 1, 1, NULL);
            gTimedShotPoints = GM_Earnings_ComputeTOURCardModifiers(gTimedShotPoints, PlayerID, NULL);
        } else if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
            GameModeSkillZoneBase_StartComment(0);
        } else {
            GameModeSkillZoneBase_StartComment(0x4E);
        }
        gPlayers[PlayerID].collision[gPlayers[PlayerID].collisionCount] = collisionSurfaceID;
        gPlayers[PlayerID].collisionCount++;
        gPlayers[PlayerID].holeCollisions[GM_GetCurrentHoleIndex()]++;
        if (gTimedShotPoints + gPlayers[PlayerID].totalMoney < 0) {
            GM_Earnings_AwardMoney(PlayerID, -gPlayers[PlayerID].totalMoney, NULL);
        } else {
            GM_Earnings_AwardMoney(PlayerID, gTimedShotPoints, NULL);
        }
        gPlayers[PlayerID].totalMoney += gTimedShotPoints;
        if (gPlayers[PlayerID].totalMoney < 0) {
            gPlayers[PlayerID].totalMoney = 0;
        } else if (!gSession.bReplay) {
            if (GameModeSkillZoneBase_IsLongDrive(PlayerID, distance)) {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTimedShotPoints, 0, 0,
                                  SKILLZONE_TEXT_LONG_DRIVE, 1);
            } else {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTimedShotPoints, 0, 0, collisionSurfaceID, 1);
            }
            if (gTimedShotPoints > 0 && collisionSurfaceID < SURFACE_TARGET_FIRST) {
                Gaud_MoneyAward();
            }
        }
    }
    // The clock ran out during the shot: a surface that earns time saves the player.
    if ((s8)gPlayers[PlayerID].timerOut) {
        if (saveTimeBonus) {
            gPlayers[PlayerID].timerOut = 0;
            switch (Misc_RandFunc(RANDOM_GAME) & 3) {
            case 0:
                commentID = 0x38;
                break;
            case 1:
                commentID = 0x39;
                break;
            default:
                commentID = 0x34;
                break;
            }
        } else {
            commentID = 0x14;
        }
    }
    if (distance > gPlayers[PlayerID].longestDrive
        && !GM_IsBallOOB(PlayerID, &gPlayers[PlayerID].ball)) {
        gPlayers[PlayerID].longestDrive = distance;
    }
    if (commentID != -1) {
        GameModeSkillZoneBase_StartComment(commentID);
    }
    // The clock ticks through its last ten seconds: new time can stop it, or start it again from 0.
    if (gPlayers[PlayerID].timetaken[GM_GetCurrentHoleIndex()] + timeAwarded * 60
            > SKILLZONETIMED_TICKING_TIME
        && gPlayers[PlayerID].timetaken[GM_GetCurrentHoleIndex()] <= SKILLZONETIMED_TICKING_TIME) {
        Gaud_StopShotClock();
    }
    if (gPlayers[PlayerID].timetaken[GM_GetCurrentHoleIndex()] <= 0
        && timeAwarded * 60 <= SKILLZONETIMED_TICKING_TIME && timeAwarded > 0) {
        Gaud_StartShotClock();
    }
    GameModeSkillZoneBase_PostShotAwards1_Empty(PlayerID);
    GameModeSkillZoneBase_PostShotAwards2_Empty(PlayerID);
}

// What a surface earns, from the prize table: points, seconds and a third value that mode 13 doesn't use. All
// 0 when it has no row there.
static void GameModeSkillZoneTimed_GetIDScore(s32 surfaceID, s32* bonusAmount, s32* time, s32* multiplier) {
    int i;
    *bonusAmount = 0;
    *time = 0;
    *multiplier = 0;
    for (i = 0; i < NUM_MINI_PRIZES; i++) {
        if (surfaceID == gEarningsTable.aMini[i].nId) {
            *bonusAmount = gEarningsTable.aMini[i].nTimedPoints;
            *time = gEarningsTable.aMini[i].nTimeOrMeter;
            *multiplier = gEarningsTable.aMini[i].nBallsOrMultiplier;
        }
    }
}

static void GameModeSkillZoneTimed_SetupNextGolfer(void) {
    int i;
    GameModeSkillZoneBase_ClearPerShotData();
    GameModeStroke_SetupNextGolfer();
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if ((s8)GOLFERSTATE_GetCurrentState(i) == GS_PRE_SHOT) {
            GameModeSkillZoneBase_SetupBonusBall(i);
            GameModeSkillZoneTimed_SetHudClock(PLAYER(i)->timetaken[GM_GetCurrentHoleIndex()]);
            if (PLAYER(i)->ballsHit == 0) {
                GameModeSkillZoneBase_SetCup_AlignGolfer(i, (s8)PLAYER(i)->currentCup);
            }
        }
    }
    gTimedBonusMultiplier = 1;
}

static void GameModeSkillZoneTimed_LoadHole(void) {
    GameModeSkillZoneBase_SortCupsByDistanceFromTee();
    GameModeSkillZoneTimed_ClearPerHoleData();
}

static void GameModeSkillZoneTimed_InitialFlyByDone(int PlayerID) {
    int i;
    GameModeSkillZoneTimed_SetHudClock(SKILLZONETIMED_START_TIME);
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        PLAYER(i)->timetaken[GM_GetCurrentHoleIndex()] = SKILLZONETIMED_START_TIME;
    }
}

static void GameModeSkillZoneTimed_RestartHole(void) {
    GameModeSkillZoneTimed_ClearPerHoleData();
    AI_DefaultTarget(0);
    GameModeSkillZoneTimed_SetHudClock(-1);
    Gaud_StopShotClock();
}

static void GameModeSkillZoneTimed_ClearPerHoleData(void) {
    int i;
    GameModeSkillZoneBase_ClearPerHoleData();
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        PLAYER(i)->timetaken[GM_GetCurrentHoleIndex()] = SKILLZONETIMED_START_TIME;
    }
}

// Tells the front end, every frame, that the player's swing is under way.
static void GameModeSkillZoneTimed_UpdateSwingUI(int PlayerID) {
    if (gPlayers[PlayerID].swing.state != SW_IDLE_SWING) {
        GameMsg_Send(GAMEMSG_SWING_UNDER_WAY);
    }
}

// The game is one hole.
static u8 GameModeSkillZoneTimed_GameFinished(u8 predict) {
    return 1;
}

s32 GameModeSkillZoneTimed_GetShotEarned(s32 PlayerID) {
    return gTimedShotPoints;
}

s32 GameModeSkillZoneTimed_GetTimeEarned(s32 PlayerID) {
    return gTimedShotSeconds;
}

// The HUD says that ten seconds are left: the clock starts to tick.
void GameModeSkillZoneTimed_TenSecWarning(void) {
    Gaud_StartShotClock();
    if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
        GameModeSkillZoneBase_StartComment(0x15);
        return;
    }
    GameModeSkillZoneBase_StartComment(0x25);
}

// The HUD's clock has run out. A golfer who hasn't hit yet is done with the hole; a shot under way still
// counts, and can earn time to go on with.
void GameModeSkillZoneTimed_TimerOut(void) {
    Gaud_StopShotClock();
    if ((s8)GOLFERSTATE_GetCurrentState(gCurrentPlayer) == GS_PRE_SHOT ||
        (s8)GOLFERSTATE_GetCurrentState(gCurrentPlayer) == GS_SHOT_SETUP ||
        (s8)GOLFERSTATE_GetCurrentState(gCurrentPlayer) == GS_ZOOM ||
        (s8)GOLFERSTATE_GetCurrentState(gCurrentPlayer) == GS_ELEVATOR ||
        (s8)GOLFERSTATE_GetCurrentState(gCurrentPlayer) == GS_SWING) {
        gPlayers[gCurrentPlayer].ball.lie = LIE_INCUP_e;
        gPlayers[gCurrentPlayer].nSGFlags |= PLAYER_SG_TIME_OUT;
        GameModeSkillZoneTimed_SetHudClock(0);
        PlayNow_SendMessage18(gCurrentPlayer);
        GOLFERSTATE_Switch(GS_IN_THE_HOLE, gCurrentPlayer);
        GameModeSkillZoneBase_StartComment(0x14);
        return;
    }
    gPlayers[gCurrentPlayer].timerOut = 1;
}

static void GameModeSkillZoneTimed_BallOOB(int PlayerID) {
    GameModeSkillZoneTimed_CheckShotAwards(PlayerID);
}

// A mulligan loses the shot's multiplier, and the run of target hits ends.
static void GameModeSkillZoneTimed_Mulligan(int PlayerID) {
    gPlayers[PlayerID].shotmultiplier = 1;
    gPlayers[PlayerID].currentStreak = 0;
}

// The HUD gives back the player's time left, in frames.
static void GameModeSkillZoneTimed_SetTimer(int PlayerID, int timer) {
    gPlayers[PlayerID].timetaken[GM_GetCurrentHoleIndex()] = timer;
}

// The hole is over when nobody has time left.
static u8 GameModeSkillZoneTimed_HoleFinished(int PlayerID, u8 predict) {
    int i;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->timetaken[GM_GetCurrentHoleIndex()] != 0) {
            return 0;
        }
    }
    return 1;
}

// The ball hit an object on its way: the points multiplier goes up by 2 to 6.
static void GameModeSkillZoneTimed_CollisionActor(int PlayerID, int actorID) {
    s32 nIndex = GameModeSkillZoneBase_GetBonusIndex(actorID);
    PsBallFx_PlayEffect(PSBALLFX_BULLSEYE, &gPlayers[PlayerID].ball, PlayerID, 0, 0.0f);
    gTimedBonusMultiplier += nIndex + 2;
}

// A target's TargetType: closed when it scores no more.
static s32 GameModeSkillZoneTimed_GreenType(int PlayerID, int iGreenIndex) {
    if (gPlayers[PlayerID].greensHit[iGreenIndex] > SKILLZONE_MAX_TARGET_HITS - 1) {
        return TARGETTYPE_CLOSED;
    }
    return TARGETTYPE_OPEN;
}

s32 GameModeSkillZoneTimed_GetDriveMultiplier(s32 PlayerID) {
    return gTimedBonusMultiplier;
}

// Every finished game counts as won in the player's EA Sports Bio.
static void GameModeSkillZoneTimed_EndGame(void) {
    EASBio_SetCurrentGameWon(1);
    GUI_ShowToggleFullScreenUI(0);
}

// Sets the HUD's clock: the time left, in frames, or -1 when the hole restarts. Speed golf sends 3 as its
// countdown starts, 2 at the go, and 0 when a player is done.
void GameModeSkillZoneTimed_SetHudClock(s32 nTime) {
    GameMsg_SendInt(GAMEMSG_TIMER, nTime);
}
