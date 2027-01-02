// GameMode_SkillZoneHorse.c: game mode 15, HORSE on the targets for two. The leader's shot has to be
// matched: the same target, in the same ring or a closer one. Failing earns a letter and ends the lead, and
// five letters put a player out. Every turn has a shot clock.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/earnings.h"
#include "core/gameaudio.h"

// The player's weather and wind options, put back when the game ends.
s32 gHorseSavedWeather = WEATHER_OPTION_MODE_CLEAR;
s32 gHorseLeader;               // whose shot has to be matched, PLAYER_NONE when there is none
s32 gHorseLeaderRing;
s8  gHorseLeaderTarget;
s32 gHorseShotPoints;
u8  gbHorseShotClockOut;        // the shot clock ran out on this shot
u8  gbHorseLastShotExceeded;    // a closer ring took the lead over; cleared when the next ball is hit
s32 gHorseSavedWind;

static void  GameModeSkillZoneHorse_Shutdown(void);
static void  GameModeSkillZoneHorse_StartGamePreData(void);
static u8    GameModeSkillZoneHorse_GoToPlayoff(u8 predict);
static s32   GameModeSkillZoneHorse_GetHonors(int ignore);
static void  GameModeSkillZoneHorse_EndGolferTurn(int PlayerID);
static void  GameModeSkillZoneHorse_CheckShotAwards(int PlayerID);
static void  GameModeSkillZoneHorse_SetupNextGolfer(void);
static void  GameModeSkillZoneHorse_LoadHole(void);
static void  GameModeSkillZoneHorse_RestartHole(void);
static void  GameModeSkillZoneHorse_ClearPerHoleData(void);
static void  GameModeSkillZoneHorse_UpdateSwingUI(int PlayerID);
static u8    GameModeSkillZoneHorse_GameFinished(u8 predict);
static void  GameModeSkillZoneHorse_BallOOB(int PlayerID);
static u8    GameModeSkillZoneHorse_HoleFinished(int PlayerID, u8 predict);
static u8    GameModeSkillZoneHorse_PickPrevTarget(int PlayerID);
static u8    GameModeSkillZoneHorse_PickTarget(int PlayerID);
static void  GameModeSkillZoneHorse_HitBall(int PlayerID);
static void  GameModeSkillZoneHorse_EndGame(void);
static void  GameModeSkillZoneHorse_GetIDScore(s32 surfaceID, s32* bonusAmount);
static s32   GameModeSkillZoneHorse_GreenType(int PlayerID, int iGreenIndex);

// Mode 15's callbacks and rules. The list of targets starts empty and fills as the hole loads.
void GameModeSkillZoneHorse_Init(void) {
    gpGame->pfnInit = GameModeSkillZoneHorse_Init;
    gpGame->pfnShutdown = GameModeSkillZoneHorse_Shutdown;
    gpGame->pfnSetupNextGolfer = GameModeSkillZoneHorse_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeSkillZoneHorse_GetHonors;
    gpGame->pfnHoleFinished = GameModeSkillZoneHorse_HoleFinished;
    gpGame->pfnGameFinished = GameModeSkillZoneHorse_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeSkillZoneHorse_GoToPlayoff;
    gpGame->pfnEndGolferTurn = GameModeSkillZoneHorse_EndGolferTurn;
    gpGame->pfnCheckShotAwards = GameModeSkillZoneHorse_CheckShotAwards;
    gpGame->pfnLoadHole = GameModeSkillZoneHorse_LoadHole;
    gpGame->pfnSwingUpdate = GameModeSkillZoneHorse_UpdateSwingUI;
    gpGame->pfnRestartHole = GameModeSkillZoneHorse_RestartHole;
    gpGame->pfnStartGamePreData = GameModeSkillZoneHorse_StartGamePreData;
    gpGame->pfnBallOOB = GameModeSkillZoneHorse_BallOOB;
    gpGame->pfnPickPrevTarget = GameModeSkillZoneHorse_PickPrevTarget;
    gpGame->pfnPickTarget = GameModeSkillZoneHorse_PickTarget;
    gpGame->pfnHitBall = GameModeSkillZoneHorse_HitBall;
    gpGame->pfnEndGame = GameModeSkillZoneHorse_EndGame;
    gpGame->pfnGreenType = GameModeSkillZoneHorse_GreenType;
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

static void GameModeSkillZoneHorse_Shutdown(void) {
    gSession.options.nWeather = gHorseSavedWeather;
    gSession.options.nWind = gHorseSavedWind;
}

// The game is played in clear, calm weather.
static void GameModeSkillZoneHorse_StartGamePreData(void) {
    gHorseSavedWeather = gSession.options.nWeather;
    gHorseSavedWind = gSession.options.nWind;
    gSession.options.nWeather = WEATHER_OPTION_MODE_CLEAR;
    gSession.options.nWind = WIND_CALM;
}

static u8 GameModeSkillZoneHorse_GoToPlayoff(u8 predict) {
    return 0;
}

// Player 0 starts, then the players who are not out yet take turns, leaving out the player ignore.
static s32 GameModeSkillZoneHorse_GetHonors(int ignore) {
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
        if (nextup != ignore && gPlayers[nextup].horseLetters < SKILLZONEHORSE_NUM_LETTERS) {
            return nextup;
        }
    }
    return PLAYER_NONE;
}

// The shot is over: the ball goes back to where it was hit from.
static void GameModeSkillZoneHorse_EndGolferTurn(int PlayerID) {
    if (gReplayData.bShotSaved) {
        Mem_cpy(&gPlayers[PlayerID].ball, &gReplayData.player.ball, sizeof(PhysicsBall_t));
    } else {
        Physics_InitBall(&gPlayers[PlayerID].ball,
                    &gPlayers[PlayerID].ball.pTerrainData->tee[gSession.nTeeSet[PlayerID]].x, PlayerID);
    }
    gPlayers[PlayerID].ballsHit++;
}

// Scores a finished shot. With no leader, a ball on a target makes its player the leader. Against one, the
// leader's ring on the leader's target keeps the lead as it is, a closer ring takes it over, and anything
// else, a ball past the drive line too, earns a letter and ends the lead. A target hit short
// of the drive line adds its points to the player's score either way.
static void GameModeSkillZoneHorse_CheckShotAwards(int PlayerID) {
    s32 collisionSurfaceID;
    s8 greenIndex;
    SZ_BullsEyeColors_t ring;
    int commentID;
    f32 distance;
    s32 nMultiplier;
    PhysicsBall_t* pBall;
    f32 xpos;
    f32 ypos;
    commentID = -1;
    if (gbHorseShotClockOut) {
        GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, SKILLZONE_TEXT_SHOT_CLOCK_OUT, 1);
        commentID = 0x14;
    } else {
        collisionSurfaceID = gPlayers[PlayerID].ball.surfaceID;
        distance = GameAnalysis_GetCurrentBallFlightDistance(PlayerID);
        GameModeSkillZoneHorse_GetIDScore(collisionSurfaceID, &gHorseShotPoints);
        if (collisionSurfaceID >= SURFACE_TARGET_FIRST && collisionSurfaceID <= SURFACE_TARGET_LAST
            && !GameModeSkillZoneBase_IsLongDrive(PlayerID, distance)) {
            greenIndex = GameModeSkillZoneBase_GetGreenIndexHit(PlayerID);
            ring = GameModeSkillZoneBase_GetBullsEyeColor(collisionSurfaceID);
            gPlayers[PlayerID].greensHit[greenIndex]++;
            gPlayers[PlayerID].totalTargetsHit++;
            if (gHorseShotPoints != 0) {
                if (gHorseShotPoints > 0) {
                    gHorseShotPoints = GM_Earnings_ComputeBonusModifiers(gHorseShotPoints,
                                                                         PlayerID, 1, 1, 1, NULL);
                    gHorseShotPoints = GM_Earnings_ComputeTOURCardModifiers(gHorseShotPoints, PlayerID,
                                                                            NULL);
                }
                gPlayers[PlayerID].totalMoney += gHorseShotPoints;
                if (gPlayers[PlayerID].totalMoney < 0) {
                    gPlayers[PlayerID].totalMoney = 0;
                }
                if (!gSession.bReplay) {
                    RC_vComputeRenderCtxWorldToPrimitiveCoordinate(
                        ViewController_GetRenderContext(gPlayers[PlayerID].viewControllerID[0]),
                        gPlayers[PlayerID].ball.lastLocation, &xpos, &ypos, NULL);
                    RC_vCoordPrimitiveToFrame(
                        ViewController_GetRenderContext(gPlayers[PlayerID].viewControllerID[0]),
                        &xpos, &ypos);
                    GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gHorseShotPoints, SCREEN_WIDTH * xpos,
                                      SCREEN_HEIGHT * ypos, collisionSurfaceID, 1);
                }
            }
            if (gHorseLeader != PLAYER_NONE) {
                if (greenIndex == gHorseLeaderTarget && ring == gHorseLeaderRing) {
                    GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, collisionSurfaceID, 1);
                    if (ring == SKILLZONE_RING_BULLSEYE) {
                        Gaud_BullsEye();
                        commentID = 0x32;
                        pBall = &gPlayers[PlayerID].ball;
                        PsBallFx_PlayEffect(PSBALLFX_BULLSEYE, pBall, PlayerID, 0, 0.0f);
                        nMultiplier = gPlayers[PlayerID].shotmultiplier;
                        if (nMultiplier > 1) {
                            PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nMultiplier), pBall, PlayerID, 0, 0.0f);
                        }
                    } else {
                        Gaud_ScoreInRing();
                        commentID = 0x11;
                        nMultiplier = gPlayers[PlayerID].shotmultiplier;
                        if (nMultiplier > 1) {
                            PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nMultiplier), &gPlayers[PlayerID].ball,
                                                PlayerID, 0, 0.0f);
                        }
                    }
                } else if (greenIndex == gHorseLeaderTarget && ring < gHorseLeaderRing) {
                    gHorseLeader = PlayerID;
                    gHorseLeaderRing = ring;
                    gHorseLeaderTarget = greenIndex;
                    GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, SKILLZONE_TEXT_LEAD_TAKEN, 1);
                    gbHorseLastShotExceeded = 1;
                    if (ring == SKILLZONE_RING_BULLSEYE) {
                        Gaud_BullsEye();
                        commentID = 0x31;
                        pBall = &gPlayers[PlayerID].ball;
                        PsBallFx_PlayEffect(PSBALLFX_BULLSEYE, pBall, PlayerID, 0, 0.0f);
                        nMultiplier = gPlayers[PlayerID].shotmultiplier;
                        if (nMultiplier > 1) {
                            PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nMultiplier), pBall, PlayerID, 0, 0.0f);
                        }
                    } else {
                        Gaud_ScoreInRing();
                        commentID = 0x33;
                        nMultiplier = gPlayers[PlayerID].shotmultiplier;
                        if (nMultiplier > 1) {
                            PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nMultiplier), &gPlayers[PlayerID].ball,
                                                PlayerID, 0, 0.0f);
                        }
                    }
                } else {
                    gHorseLeader = PLAYER_NONE;
                    gPlayers[PlayerID].horseLetters++;
                    GameMsg_SendInt(GAMEMSG_HORSE_LETTERS, gPlayers[PlayerID].horseLetters);
                    Gaud_LetterGained();
                    if (greenIndex == gHorseLeaderTarget) {
                        GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, SKILLZONE_TEXT_MISSED, 1);
                        if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                            commentID = 0xE;
                        } else {
                            commentID = 0x10;
                        }
                    } else {
                        GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, SKILLZONE_TEXT_WRONG_TARGET, 1);
                        if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                            commentID = 0xA;
                        } else {
                            commentID = 0xC;
                        }
                    }
                }
            } else {
                gHorseLeader = PlayerID;
                gHorseLeaderRing = ring;
                gHorseLeaderTarget = greenIndex;
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, collisionSurfaceID, 1);
                if (ring == SKILLZONE_RING_BULLSEYE) {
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
        } else if (gHorseLeader != PLAYER_NONE) {
            gHorseLeader = PLAYER_NONE;
            gPlayers[PlayerID].horseLetters++;
            GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, SKILLZONE_TEXT_MISSED, 1);
            GameMsg_SendInt(GAMEMSG_HORSE_LETTERS, gPlayers[PlayerID].horseLetters);
            Gaud_LetterGained();
            switch (gPlayers[PlayerID].horseLetters) {
            case 1:
                if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                    commentID = 3;
                } else {
                    commentID = 4;
                }
                break;
            case 2:
                commentID = 5;
                break;
            case 3:
                commentID = 6;
                break;
            case 4:
                if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                    commentID = 7;
                } else {
                    commentID = 8;
                }
                break;
            case SKILLZONEHORSE_NUM_LETTERS:
                commentID = 9;
                break;
            }
        } else {
            gHorseLeader = PLAYER_NONE;
        }
    }
    if (commentID != -1) {
        GameModeSkillZoneBase_StartComment(commentID);
    }
}

// Starts the shot clock for the golfer whose shot it is. A lead that comes back round to its leader ends, so
// the leader sets a new one. A golfer with a shot to match is aimed at the leader's target.
static void GameModeSkillZoneHorse_SetupNextGolfer(void) {
    int i;
    gbHorseShotClockOut = 0;
    GameModeSkillZoneBase_ClearPerShotData();
    GameModeStroke_SetupNextGolfer();
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if ((s8)GOLFERSTATE_GetCurrentState(i) == GS_PRE_SHOT) {
            GameModeSkillZoneCapture_SetShotClock(SKILLZONE_SHOT_CLOCK);
            if (gHorseLeader == i) {
                gHorseLeader = PLAYER_NONE;
                if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                    GameModeSkillZoneBase_PlayComment(0x23, COMMENT_PLAY_NEXT);
                } else {
                    GameModeSkillZoneBase_PlayComment(0x24, COMMENT_PLAY_NEXT);
                }
            }
            if (gHorseLeader != PLAYER_NONE || PLAYER(i)->ballsHit == 0) {
                if (gHorseLeader != PLAYER_NONE) {
                    PLAYER(i)->currentCup = gHorseLeaderTarget;
                }
                GameModeSkillZoneBase_SetCup_AlignGolfer(i, (s8)PLAYER(i)->currentCup);
            }
        }
    }
}

static void GameModeSkillZoneHorse_LoadHole(void) {
    GameModeSkillZoneBase_SortCupsByDistanceFromTee();
    GameModeSkillZoneHorse_ClearPerHoleData();
}

static void GameModeSkillZoneHorse_RestartHole(void) {
    GameModeSkillZoneHorse_ClearPerHoleData();
    AI_DefaultTarget(0);
}

static void GameModeSkillZoneHorse_ClearPerHoleData(void) {
    GameModeSkillZoneBase_ClearPerHoleData();
    gHorseLeader = PLAYER_NONE;
    gHorseLeaderRing = SKILLZONE_RING_NONE;
    gHorseLeaderTarget = 0;
    gbHorseLastShotExceeded = 0;
}

// Tells the front end, every frame, that the player's swing is under way.
static void GameModeSkillZoneHorse_UpdateSwingUI(int PlayerID) {
    if (gPlayers[PlayerID].swing.state != SW_IDLE_SWING) {
        GameMsg_Send(GAMEMSG_SWING_UNDER_WAY);
    }
}

// The game is one hole.
static u8 GameModeSkillZoneHorse_GameFinished(u8 predict) {
    return 1;
}

static void GameModeSkillZoneHorse_BallOOB(int PlayerID) {
    GameModeSkillZoneHorse_CheckShotAwards(PlayerID);
}

// The hole is over when no more than one player is still in.
static u8 GameModeSkillZoneHorse_HoleFinished(int PlayerID, u8 predict) {
    int i;
    int numberPlaying = 0;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->horseLetters < SKILLZONEHORSE_NUM_LETTERS) {
            numberPlaying++;
        }
    }
    if (numberPlaying > 1) {
        return 0;
    }
    return 1;
}

// With no leader the target buttons pick any target; with one they only aim at the leader's again.
static u8 GameModeSkillZoneHorse_PickPrevTarget(int PlayerID) {
    if (gHorseLeader == PLAYER_NONE) {
        GameModeSkillZoneBase_PickPrevTarget(PlayerID);
    } else {
        GameModeSkillZoneBase_SetCup(PlayerID, (s8)gPlayers[PlayerID].currentCup);
    }
    return 1;
}

static u8 GameModeSkillZoneHorse_PickTarget(int PlayerID) {
    if (gHorseLeader == PLAYER_NONE) {
        GameModeSkillZoneBase_PickTarget(PlayerID);
    } else {
        GameModeSkillZoneBase_SetCup(PlayerID, (s8)gPlayers[PlayerID].currentCup);
    }
    return 1;
}

// The ring to match, for the HUD; -1 when there is no leader.
s8 GameModeSkillZoneHorse_GetCurrentLeaderRing(void) {
    if (gHorseLeader != PLAYER_NONE) {
        return gHorseLeaderRing;
    }
    return -1;
}

static void GameModeSkillZoneHorse_HitBall(int PlayerID) {
    GameModeSkillZoneCapture_SetShotClock(-1);
    Gaud_StopShotClock();
    gbHorseLastShotExceeded = 0;
}

// The player took too long: the shot is over and scores nothing. With a leader, the other player, whose turn
// it was, earns a letter too.
void GameModeSkillZoneHorse_ShotClockOut(void) {
    GOLFERSTATE_Switch(GS_SIMULATE, gCurrentPlayer);
    GUI_HideAllToggleUI();
    Gaud_StopShotClock();
    gbHorseShotClockOut = 1;
    if (gHorseLeader != PLAYER_NONE) {
        if (gHorseLeader == 0) {
            gPlayers[1].horseLetters++;
            GameMsg_SendInt(GAMEMSG_HORSE_LETTERS, gPlayers[1].horseLetters);
        } else {
            gPlayers[0].horseLetters++;
            GameMsg_SendInt(GAMEMSG_HORSE_LETTERS, gPlayers[0].horseLetters);
        }
        Gaud_LetterForfeit();
    }
}

// Every finished game counts as won in the player's EA Sports Bio. Whoever is still in is paid their score,
// if they play with a profile; a player who is out loses theirs.
static void GameModeSkillZoneHorse_EndGame(void) {
    int i;
    EASBio_SetCurrentGameWon(1);
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->horseLetters < SKILLZONEHORSE_NUM_LETTERS) {
            GM_Earnings_AwardMoney(i, PLAYER(i)->totalMoney, NULL);
        } else {
            PLAYER(i)->totalMoney = 0;
        }
    }
}

// What a surface scores, from the prize table: 0 when it has no row there.
static void GameModeSkillZoneHorse_GetIDScore(s32 surfaceID, s32* bonusAmount) {
    int i;
    *bonusAmount = 0;
    for (i = 0; i < NUM_MINI_PRIZES; i++) {
        if (surfaceID == gEarningsTable.aMini[i].nId) {
            *bonusAmount = gEarningsTable.aMini[i].nHorsePoints;
        }
    }
}

s32 GameModeSkillZoneHorse_GetLastShotExceeded(void) {
    return gbHorseLastShotExceeded != 0;
}

// A target's TargetType: closed when there is a leader and it isn't the leader's target.
static s32 GameModeSkillZoneHorse_GreenType(int PlayerID, int iGreenIndex) {
    if (gHorseLeader == PLAYER_NONE || iGreenIndex == gHorseLeaderTarget) {
        return TARGETTYPE_OPEN;
    }
    return TARGETTYPE_CLOSED;
}
