// GameMode_SkillZoneTarget.c: game mode 16, the target game, one hole. Each player has 20 balls
// (ballsHit) to hit the targets in any order; a target pays its points up to 4 times and is then
// closed out. Once every target has been hit, each further target hit pays the all-targets prize
// (the id 999 row) instead. A shot can get a random x2, x3 or x5 multiplier, and bonus objects hit
// on the way (pfnCollisionActor, CollisionActor) raise a second points multiplier. A target surface
// past the tee set's drive line counts as a drive, paying only for a new longest one. Bullseyes,
// streaks and the longest drive are counted. The game ends when nobody has a ball left. The shared
// target-game code is GameMode_SkillZoneBase.c.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/earnings.h"

// Mode 16's state; only this file uses it.
// options.nWeather before the game (StartGamePreData; Shutdown restores it)
s32 gTargetSavedWeather = WEATHER_OPTION_MODE_CLEAR;
s32 gTargetShotPoints;          // the points of the last shot (GetShotEarned)
s32 gTargetBonusMultiplier;     // the points multiplier from bonus objects: 1 each shot, raised by
                                //   CollisionActor (GetDriveMultiplier)
s32 gTargetSavedWind;           // options.nWind from before the game (StartGamePreData; Shutdown puts
                                //   it back)

static void  GameModeSkillZoneTarget_Shutdown(void);
static void  GameModeSkillZoneTarget_StartGamePreData(void);
static u8    GameModeSkillZoneTarget_GoToPlayoff(u8 bCheck);
static s32   GameModeSkillZoneTarget_GetHonors(int nPlayer);
static void  GameModeSkillZoneTarget_EndGolferTurn(int nPlayer);
static void  GameModeSkillZoneTarget_CheckShotAwards(int nPlayer);
static void  GameModeSkillZoneTarget_SetupNextGolfer(void);
static void  GameModeSkillZoneTarget_LoadHole(void);
static void  GameModeSkillZoneTarget_RestartHole(void);
static void  GameModeSkillZoneTarget_ClearPerHoleData(void);
static void  GameModeSkillZoneTarget_UpdateSwingUI(int nPlayer);
static u8    GameModeSkillZoneTarget_GameFinished(u8 bCheck);
static void  GameModeSkillZoneTarget_BallOOB(int nPlayer);
static u8    GameModeSkillZoneTarget_HoleFinished(int nPlayer, u8 bCheck);
static void  GameModeSkillZoneTarget_GetIDScore(s32 nSurface, s32* pPoints);
static s32   GameModeSkillZoneTarget_GreenType(int nPlayer, int nTarget);
static void  GameModeSkillZoneTarget_CollisionActor(int nPlayer, int nId);
static void  GameModeSkillZoneTarget_EndGame(void);

// Game mode 16's setup (pfnInit, from GM_SetModeType): its hooks (the target list ones from
// GameMode_SkillZoneBase.c), no wind, no gimmes, no mulligans, no GameBreakers
// (bAllowGameBreakers), bTargetCycling set (the re-plan button picks the next target), pin set 0,
// the target list emptied (the hole's targets fill it as they load) and the current hole 0.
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

// Puts back the two options StartGamePreData changed for the game: options.nWeather and the wind.
static void GameModeSkillZoneTarget_Shutdown(void) {
    gSession.options.nWeather = gTargetSavedWeather;
    gSession.options.nWind = gTargetSavedWind;
}

// As a round starts (pfnStartGamePreData, GM_InitModule_PreDataStream): saves options.nWeather and
// the wind setting (Shutdown puts them back) and sets them to 4 and 0, no wind.
static void GameModeSkillZoneTarget_StartGamePreData(void) {
    gTargetSavedWeather = gSession.options.nWeather;
    gTargetSavedWind = gSession.options.nWind;
    gSession.options.nWeather = WEATHER_OPTION_MODE_CLEAR;
    gSession.options.nWind = WIND_CALM;
}

// Never a playoff: returns 0.
static u8 GameModeSkillZoneTarget_GoToPlayoff(u8 bCheck) {
    return 0;
}

// Who plays next (pfnGetHonors): player 0 while nobody has a stroke on the hole; after that the
// next player in turn after the current golfer (gCurrentPlayer) who is not nPlayer and still has
// balls (ballsHit); PLAYER_NONE when there is none.
static s32 GameModeSkillZoneTarget_GetHonors(int nPlayer) {
    int i;
    int nNext;
    u8 bFirst = 1;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->nStrokes[Game_CurHoleIndex()] != 0) {
            bFirst = 0;
        }
    }
    if (bFirst) {
        return 0;
    }
    nNext = gCurrentPlayer;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        nNext++;
        if (nNext >= gNumPlayersSetUp) {
            nNext = 0;
        }
        if (nNext != nPlayer && gPlayers[nNext].ballsHit != 0) {
            return nNext;
        }
    }
    return PLAYER_NONE;
}

// End of a golfer's turn (pfnEndGolferTurn): the ball goes back to how it was before the
// shot when that is saved (gReplayData.bShotSaved), else on the player's tee; one ball fewer is left
// (ballsHit), and bonusBallsHit counts the shot when it had a multiplier (shotmultiplier).
static void GameModeSkillZoneTarget_EndGolferTurn(int nPlayer) {
    if (gReplayData.bShotSaved) {
        Mem_cpy(&gPlayers[nPlayer].ball, &gReplayData.player.ball, sizeof(Ball));
    } else {
        Physics_InitBall(&gPlayers[nPlayer].ball,
                    &gPlayers[nPlayer].ball.pCourse->tee[gSession.nTeeSet[nPlayer]].x, nPlayer);
    }
    gPlayers[nPlayer].ballsHit--;
    if (gPlayers[nPlayer].shotmultiplier > 1) {
        gPlayers[nPlayer].bonusBallsHit++;
    }
}

// Scores a shot once the ball stops (pfnCheckShotAwards; BallOOB too). The landing surface's
// gEarningsTable.aMini row gives the points (GetIDScore, mode 16's column). A target hit short of
// the drive line (GameModeSkillZoneBase_IsLongDrive) adds to the streak (currentStreak, best
// bestStreak); after 4 hits a target is closed out and pays nothing (Gaud_TargetClosedOut,
// comment 2); otherwise its hit count (greensHit) and totalTargetsHit go up and, while every
// target has been hit (so on the last new one and on every hit after it), the all-targets prize is
// paid instead of the points, with comment 0x2B or 0x2C the first time (allTargetsHit). A bullseye
// is counted (bullsEyes) and plays the bullseye sound and ball effect; a multiplier plays its own
// effect; the comment is the multiplier's or the ring's. A target surface past the drive line is a
// drive: a new longest one (longestDrive) pays as a surface, any other nothing. Points
// are multiplied by the shot multiplier (shotmultiplier) and the bonus multiplier (gTargetBonusMultiplier,
// raised by CollisionActor), then the earnings modifiers; a loss (comment 0 or 0x4E) never takes
// the winnings (totalMoney) below 0. The result goes to the HUD (message 0x33) unless in a
// replay.
static void GameModeSkillZoneTarget_CheckShotAwards(int nPlayer) {
    s32 nSurface;
    s8 nTarget;
    s32 nMsg;
    f32 fLength;
    s32 nMult;
    Ball* pBall;
    nMsg = -1;
    nSurface = gPlayers[nPlayer].ball.nSurface;
    fLength = GameAnalysis_GetCurrentBallFlightDistance(nPlayer);
    GameModeSkillZoneTarget_GetIDScore(nSurface, &gTargetShotPoints);
    if (nSurface >= SURFACE_TARGET_FIRST && nSurface <= SURFACE_TARGET_LAST
        && !GameModeSkillZoneBase_IsLongDrive(nPlayer, fLength)) {
        nTarget = GameModeSkillZoneBase_GetGreenIndexHit(nPlayer);
        GameModeSkillZoneBase_GetBullsEyeColor(nSurface);
        gPlayers[nPlayer].currentStreak++;
        if (gPlayers[nPlayer].currentStreak > gPlayers[nPlayer].bestStreak) {
            gPlayers[nPlayer].bestStreak = gPlayers[nPlayer].currentStreak;
        }
        if (gPlayers[nPlayer].greensHit[nTarget] > 3) {
            gTargetShotPoints = 0;
            GameMsg_Send5Ints(0x33, 0, 0, 0, SKILLZONE_TEXT_CLOSED_OUT, 1);
            Gaud_TargetClosedOut();
            nMsg = 2;
        } else {
            gPlayers[nPlayer].greensHit[nTarget]++;
            gPlayers[nPlayer].totalTargetsHit++;
            if (gSkillZoneNumCups == GameModeSkillZoneBase_CountGreensHit(nPlayer)) {
                gTargetShotPoints = GameModeSkillZoneBase_GetHitAllTargetsBonus();
                gTargetShotPoints = GM_Earnings_ComputeBonusModifiers(gTargetShotPoints, nPlayer, 1, 1, 1, 0);
                gTargetShotPoints = GM_Earnings_ComputeTOURCardModifiers(gTargetShotPoints, nPlayer, 0);
                GM_Earnings_AwardMoney(nPlayer, gTargetShotPoints, 0);
                gPlayers[nPlayer].holeCollisions[Game_CurHoleIndex()]++;
                gPlayers[nPlayer].totalMoney += gTargetShotPoints;
                GameMsg_Send5Ints(0x33, gTargetShotPoints, 0, 0, SKILLZONE_TEXT_ALL_TARGETS, 1);
                gTargetShotPoints = 0;
                if ((s8)gPlayers[nPlayer].allTargetsHit == 0) {
                    gPlayers[nPlayer].allTargetsHit = 1;
                    if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                        nMsg = 0x2B;
                    } else {
                        nMsg = 0x2C;
                    }
                }
            }
            if (nSurface == SURFACE_TARGET3_BULLSEYE || nSurface == SURFACE_TARGET4_BULLSEYE
                || nSurface == SURFACE_TARGET5_BULLSEYE) {
                gPlayers[nPlayer].bullsEyes++;
                Gaud_BullsEye();
                pBall = &gPlayers[nPlayer].ball;
                PsBallFx_PlayEffect(PSBALLFX_BULLSEYE, pBall, nPlayer, 0, 0.0f);
                nMult = gPlayers[nPlayer].shotmultiplier;
                if (nMult > 1) {
                    PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nMult), pBall, nPlayer, 0, 0.0f);
                }
            } else {
                Gaud_ScoreInRing();
                nMult = gPlayers[nPlayer].shotmultiplier;
                if (nMult > 1) {
                    PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nMult), &gPlayers[nPlayer].ball, nPlayer, 0,
                                        0.0f);
                }
            }
            if (nMsg == -1) {
                switch (gPlayers[nPlayer].shotmultiplier) {
                case 2:
                    nMsg = 0x32;
                    break;
                case 3:
                    nMsg = 0x33;
                    break;
                case 5:
                    nMsg = 0x31;
                    break;
                default:
                    switch (GameModeSkillZoneBase_GetBullsEyeColor(nSurface)) {
                    case SKILLZONE_RING_BULLSEYE:
                        nMsg = 0x1D;
                        break;
                    case SKILLZONE_RING_1:
                        nMsg = 0x1E;
                        break;
                    case SKILLZONE_RING_2:
                        nMsg = 0x1F;
                        break;
                    case SKILLZONE_RING_3:
                        nMsg = 0x21;
                        break;
                    case SKILLZONE_RING_4:
                        nMsg = 0x20;
                        break;
                    }
                    break;
                }
                GameMsg_Send5Ints(0x33, 0, 0, 0, nSurface, 1);
            }
        }
    } else {
        gPlayers[nPlayer].currentStreak = 0;
    }
    if (nSurface >= SURFACE_TARGET_FIRST && nSurface <= SURFACE_TARGET_LAST
        && GameModeSkillZoneBase_IsLongDrive(nPlayer, fLength)) {
        if (fLength > gPlayers[nPlayer].longestDrive) {
            gPlayers[nPlayer].longestDrive = fLength;
            if (nMsg == -1) {
                switch (Misc_RandFunc(RANDOM_GAME) & 3) {
                case 0:
                    nMsg = 0x31;
                    break;
                case 1:
                    nMsg = 0x32;
                    break;
                default:
                    nMsg = 0x33;
                    break;
                }
            }
        } else {
            gTargetShotPoints = 0;
            if (nMsg == -1) {
                GameMsg_Send5Ints(0x33, 0, 0, 0, SKILLZONE_TEXT_SHORT_DRIVE, 1);
                switch (Misc_RandFunc(RANDOM_GAME) & 3) {
                case 0:
                    nMsg = 0x2F;
                    break;
                case 1:
                    nMsg = 1;
                    break;
                default:
                    nMsg = 0x30;
                    break;
                }
            }
        }
    }
    if (gTargetShotPoints != 0) {
        if (gTargetShotPoints > 0) {
            gTargetShotPoints = (f32)gTargetShotPoints * gPlayers[nPlayer].shotmultiplier;
            gTargetShotPoints = (f32)(gTargetShotPoints * gTargetBonusMultiplier);
            gTargetShotPoints = GM_Earnings_ComputeBonusModifiers(gTargetShotPoints, nPlayer, 1, 1, 1, 0);
            gTargetShotPoints = GM_Earnings_ComputeTOURCardModifiers(gTargetShotPoints, nPlayer, 0);
        } else if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
            GameModeSkillZoneBase_StartComment(0);
        } else {
            GameModeSkillZoneBase_StartComment(0x4E);
        }
        if (gTargetShotPoints + gPlayers[nPlayer].totalMoney < 0) {
            GM_Earnings_AwardMoney(nPlayer, -gPlayers[nPlayer].totalMoney, 0);
        } else {
            GM_Earnings_AwardMoney(nPlayer, gTargetShotPoints, 0);
        }
        gPlayers[nPlayer].totalMoney += gTargetShotPoints;
        if (gPlayers[nPlayer].totalMoney < 0) {
            gPlayers[nPlayer].totalMoney = 0;
        } else if (!gSession.bReplay) {
            if (GameModeSkillZoneBase_IsLongDrive(nPlayer, fLength)) {
                GameMsg_Send5Ints(0x33, gTargetShotPoints, 0, 0, SKILLZONE_TEXT_LONG_DRIVE, 1);
            } else {
                GameMsg_Send5Ints(0x33, gTargetShotPoints, 0, 0, nSurface, 1);
            }
            if (gTargetShotPoints > 0 && nSurface < SURFACE_TARGET_FIRST) {
                Gaud_MoneyAward();
            }
        }
    }
    if (nMsg != -1) {
        GameModeSkillZoneBase_StartComment(nMsg);
    }
    GameModeSkillZoneBase_PostShotAwards1_Empty(nPlayer);
    GameModeSkillZoneBase_PostShotAwards2_Empty(nPlayer);
}

// Before each shot (pfnSetupNextGolfer): per-shot data cleared (ClearPerShotData) and stroke play's
// golfer order (GameModeStroke_SetupNextGolfer); then for the golfer about to play (GS_PRE_SHOT) a
// chance of a shot multiplier (SetupBonusBall) and, when they have no balls left (ballsHit is 0),
// their current target set up again (SetCup_AlignGolfer). The bonus multiplier goes back to 1. The
// ballsHit test is GameModeSkillZoneTimed_SetupNextGolfer's, where ballsHit counts shots up from 0 and
// so means before the first shot; here ballsHit counts balls down from 20.
static void GameModeSkillZoneTarget_SetupNextGolfer(void) {
    int i;
    GameModeSkillZoneBase_ClearPerShotData();
    GameModeStroke_SetupNextGolfer();
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if ((s8)GOLFERSTATE_GetCurrentState(i) == GS_PRE_SHOT) {
            GameModeSkillZoneBase_SetupBonusBall(i);
            if (PLAYER(i)->ballsHit == 0) {
                GameModeSkillZoneBase_SetCup_AlignGolfer(i, (s8)PLAYER(i)->currentCup);
            }
        }
    }
    gTargetBonusMultiplier = 1;
}

// Hole start (pfnLoadHole): the targets sorted nearest the tee first (SortCupsByDistanceFromTee),
// then ClearPerHoleData.
static void GameModeSkillZoneTarget_LoadHole(void) {
    GameModeSkillZoneBase_SortCupsByDistanceFromTee();
    GameModeSkillZoneTarget_ClearPerHoleData();
}

// The hole restarts (pfnRestartHole, GM_RestartHole): the per-hole data cleared with 20 balls each
// again (ClearPerHoleData) and player 0's default aim.
static void GameModeSkillZoneTarget_RestartHole(void) {
    GameModeSkillZoneTarget_ClearPerHoleData();
    AI_DefaultTarget(0);
}

// The shared per-hole clear (GameModeSkillZoneBase_ClearPerHoleData), then all five players get 20
// balls (ballsHit).
static void GameModeSkillZoneTarget_ClearPerHoleData(void) {
    int i;
    GameModeSkillZoneBase_ClearPerHoleData();
    i = 0;
    while (i < NUM_PLAYER_SLOTS) {
        gPlayers[i++].ballsHit = 20;
    }
}

// Every frame of the swing state (pfnSwingUpdate): once the swing has begun (SwingData.nState not
// SW_IDLE_SWING), UI message 0x36 (no value) is sent.
static void GameModeSkillZoneTarget_UpdateSwingUI(int nPlayer) {
    if (gPlayers[nPlayer].swing.nState != 0) {
        GameMsg_Send(0x36);
    }
}

// The game is over once its one hole is: always 1.
static u8 GameModeSkillZoneTarget_GameFinished(u8 bCheck) {
    return 1;
}

// The ball went out of bounds (pfnBallOOB): the shot is scored as usual (CheckShotAwards).
static void GameModeSkillZoneTarget_BallOOB(int nPlayer) {
    GameModeSkillZoneTarget_CheckShotAwards(nPlayer);
}

// The hole (and so the game) is over once no player has a ball left (ballsHit); nPlayer and bCheck
// are not used.
static u8 GameModeSkillZoneTarget_HoleFinished(int nPlayer, u8 bCheck) {
    int i;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->ballsHit != 0) {
            return 0;
        }
    }
    return 1;
}

// The points of the gEarningsTable.aMini row for surface nSurface, from mode 16's column (nTargetPoints); 0
// when there is none (the last matching of the 20 rows wins).
static void GameModeSkillZoneTarget_GetIDScore(s32 nSurface, s32* pPoints) {
    int i;
    *pPoints = 0;
    for (i = 0; i < NUM_MINI_PRIZES; i++) {
        if (nSurface == gEarningsTable.aMini[i].nId) {
            *pPoints = gEarningsTable.aMini[i].nTargetPoints;
        }
    }
}

// The points the last shot earned (gTargetShotPoints), whoever nPlayer is.
s32 GameModeSkillZoneTarget_GetShotEarned(s32 nPlayer) {
    return gTargetShotPoints;
}

// The bonus-object multiplier (gTargetBonusMultiplier), whoever nPlayer is.
s32 GameModeSkillZoneTarget_GetDriveMultiplier(s32 nPlayer) {
    return gTargetBonusMultiplier;
}

// Which marker model target nTarget shows for the player (pfnGreenType, GoDynObj.c): 1 once they
// have hit it 4 times (closed out, it pays no more), else 0.
static s32 GameModeSkillZoneTarget_GreenType(int nPlayer, int nTarget) {
    if (gPlayers[nPlayer].greensHit[nTarget] > 3) {
        return 1;
    }
    return 0;
}

// The ball hit a bonus object (pfnCollisionActor, with its id, DynObj.nActorId): the bullseye ball effect
// plays and the bonus multiplier (gTargetBonusMultiplier) goes up by 2 plus the object's index
// (GameModeSkillZoneBase_GetBonusIndex), so by 2 to 6.
static void GameModeSkillZoneTarget_CollisionActor(int nPlayer, int nId) {
    s32 nIndex = GameModeSkillZoneBase_GetBonusIndex(nId);
    PsBallFx_PlayEffect(PSBALLFX_BULLSEYE, &gPlayers[nPlayer].ball, nPlayer, 0, 0.0f);
    gTargetBonusMultiplier += nIndex + 2;
}

// End of the game (pfnEndGame): the game counts as won in the bio (EASBio_SetCurrentGameWon).
static void GameModeSkillZoneTarget_EndGame(void) {
    EASBio_SetCurrentGameWon(1);
}
