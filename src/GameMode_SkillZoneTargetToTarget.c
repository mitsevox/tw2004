// GameMode_SkillZoneTargetToTarget.c: game mode 17, target to target, one hole. Each player starts
// with 5 balls (ballsHit) and must hit the targets in order, nearest the tee first (currentGreenIndex; the
// target buttons keep the aim on it); a hit on any other target pays nothing. The surface a ball
// lands on can pay points and extra balls. Hitting every target wins the all-targets prize (the id
// 999 row) plus 100 points per ball left. There are no shot multipliers. The hole ends when player
// 0 has hit every target or nobody has a ball left. The shared target-game code is
// GameMode_SkillZoneBase.c.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/earnings.h"

// Mode 17's state; only this file uses it.
s32 gTargetToTargetSavedWeather = WEATHER_OPTION_MODE_CLEAR;  // options.nWeather before the
                                        //   game (StartGamePreData; Shutdown restores it)
s32 gTargetToTargetShotPoints;          // the points of the last shot (GetShotEarned)
s32 gTargetToTargetShotBalls;           // the extra balls of the last shot (GetExtraBallsEarned)
s32 gTargetToTargetSavedWind;           // options.nWind from before the game (StartGamePreData;
                                        //   Shutdown puts it back)

static void  GameModeSkillZoneTargetToTarget_Shutdown(void);
static void  GameModeSkillZoneTargetToTarget_StartGamePreData(void);
static u8    GameModeSkillZoneTargetToTarget_GoToPlayoff(u8 bCheck);
static s32   GameModeSkillZoneTargetToTarget_GetHonors(int nPlayer);
static void  GameModeSkillZoneTargetToTarget_EndGolferTurn(int nPlayer);
static void  GameModeSkillZoneTargetToTarget_CheckShotAwards(int nPlayer);
static void  GameModeSkillZoneTargetToTarget_SetupNextGolfer(void);
static void  GameModeSkillZoneTargetToTarget_LoadHole(void);
static void  GameModeSkillZoneTargetToTarget_RestartHole(void);
static void  GameModeSkillZoneTargetToTarget_ClearPerHoleData(void);
static void  GameModeSkillZoneTargetToTarget_UpdateSwingUI(int nPlayer);
static u8    GameModeSkillZoneTargetToTarget_GameFinished(u8 bCheck);
static void  GameModeSkillZoneTargetToTarget_BallOOB(int nPlayer);
static u8    GameModeSkillZoneTargetToTarget_HoleFinished(int nPlayer, u8 bCheck);
static void  GameModeSkillZoneTargetToTarget_GetIDScore(s32 nSurface, s32* pPoints, s32* pBalls);
static u8    GameModeSkillZoneTargetToTarget_PickPrevTarget(int nPlayer);
static u8    GameModeSkillZoneTargetToTarget_PickTarget(int nPlayer);
static s32   GameModeSkillZoneTargetToTarget_GreenType(int nPlayer, int nTarget);
static void  GameModeSkillZoneTargetToTarget_EndGame(void);

// Game mode 17's setup (pfnInit, from GM_SetModeType): its hooks (its own target pickers, which
// keep the aim on the next target), no wind, no gimmes, no mulligans, no GameBreakers
// (bAllowGameBreakers), bTargetCycling set (the re-plan button calls PickTarget), pin set 0, the
// target list emptied (the hole's targets fill it as they load) and the current hole 0.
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

// Puts back the two options StartGamePreData changed for the game: options.nWeather and the wind.
static void GameModeSkillZoneTargetToTarget_Shutdown(void) {
    gSession.options.nWeather = gTargetToTargetSavedWeather;
    gSession.options.nWind = gTargetToTargetSavedWind;
}

// As a round starts (pfnStartGamePreData, GM_InitModule_PreDataStream): saves options.nWeather and
// the wind setting (Shutdown puts them back) and sets them to 4 and 0, no wind.
static void GameModeSkillZoneTargetToTarget_StartGamePreData(void) {
    gTargetToTargetSavedWeather = gSession.options.nWeather;
    gTargetToTargetSavedWind = gSession.options.nWind;
    gSession.options.nWeather = WEATHER_OPTION_MODE_CLEAR;
    gSession.options.nWind = WIND_CALM;
}

// Never a playoff: returns 0.
static u8 GameModeSkillZoneTargetToTarget_GoToPlayoff(u8 bCheck) {
    return 0;
}

// Who plays next (pfnGetHonors): player 0 while nobody has a stroke on the hole; after that the
// next player in turn after the current golfer (gCurrentPlayer) who is not nPlayer and still has
// balls (ballsHit); PLAYER_NONE when there is none.
static s32 GameModeSkillZoneTargetToTarget_GetHonors(int nPlayer) {
    int i;
    int nNext;
    u8 bFirst = 1;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] != 0) {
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
// shot when that is saved (gReplayData.bShotSaved), else on the player's tee, and one ball fewer is left
// (ballsHit).
static void GameModeSkillZoneTargetToTarget_EndGolferTurn(int nPlayer) {
    if (gReplayData.bShotSaved) {
        Mem_cpy(&gPlayers[nPlayer].ball, &gReplayData.player.ball, sizeof(Ball));
    } else {
        Physics_InitBall(&gPlayers[nPlayer].ball,
                    &gPlayers[nPlayer].ball.pCourse->tee[gSession.nTeeSet[nPlayer]].x, nPlayer);
    }
    gPlayers[nPlayer].ballsHit--;
}

// Scores a shot once the ball stops (pfnCheckShotAwards; BallOOB too). The landing surface's
// gEarningsTable.aMini row gives points and extra balls (GetIDScore). A target hit short of the
// drive line (GameModeSkillZoneBase_IsLongDrive) counts only when it is the player's next target
// (currentGreenIndex): the next target moves on (back to 0 after the last), the streak (currentStreak, best
// bestStreak), its hit count (greensHit) and totalTargetsHit go up; while every target has
// been hit, the all-targets prize plus 100 per ball left is paid instead of the points, with
// comment 0x2B or 0x2C the first time (allTargetsHit). The comment says how many targets are left
// (1 to 5), else how far along the player is; a bullseye is counted (bullsEyes), plays the
// bullseye sound and ball effect and gets comment 0x1D. Any other target pays nothing, no balls,
// ends the streak (message 0xD0, comment 0xB or 0xD). A target surface past the drive line pays
// nothing. Points get the earnings modifiers (no multipliers in this mode); a loss (comment 0 or
// 0x4E) never takes the winnings (totalMoney) below 0, and the result goes to the HUD
// (message 0x33) unless in a replay. Extra balls are added to ballsHit and counted in
// ballsEarned.
static void GameModeSkillZoneTargetToTarget_CheckShotAwards(int nPlayer) {
    s32 nSurface;
    s8 nTarget;
    s32 nMsg;
    s32 bDone;
    f32 fLength;
    s32 nMult;
    Ball* pBall;
    nMsg = -1;
    bDone = 0;
    nSurface = gPlayers[nPlayer].ball.nSurface;
    fLength = GameAnalysis_GetCurrentBallFlightDistance(nPlayer);
    GameModeSkillZoneTargetToTarget_GetIDScore(nSurface, &gTargetToTargetShotPoints,
                                               &gTargetToTargetShotBalls);
    if (nSurface >= SURFACE_TARGET_FIRST && nSurface <= SURFACE_TARGET_LAST
        && !GameModeSkillZoneBase_IsLongDrive(nPlayer, fLength)) {
        nTarget = GameModeSkillZoneBase_GetGreenIndexHit(nPlayer);
        GameModeSkillZoneBase_GetBullsEyeColor(nSurface);
        if (nTarget == gPlayers[nPlayer].currentGreenIndex) {
            gPlayers[nPlayer].currentGreenIndex++;
            if (gPlayers[nPlayer].currentGreenIndex >= gSkillZoneNumCups) {
                gPlayers[nPlayer].currentGreenIndex = 0;
            }
            gPlayers[nPlayer].currentStreak++;
            if (gPlayers[nPlayer].currentStreak > gPlayers[nPlayer].bestStreak) {
                gPlayers[nPlayer].bestStreak = gPlayers[nPlayer].currentStreak;
            }
            gPlayers[nPlayer].greensHit[nTarget]++;
            gPlayers[nPlayer].totalTargetsHit++;
            if (gSkillZoneNumCups == GameModeSkillZoneBase_CountGreensHit(nPlayer)) {
                gTargetToTargetShotPoints = GameModeSkillZoneBase_GetHitAllTargetsBonus();
                gTargetToTargetShotPoints += gPlayers[nPlayer].ballsHit * 100;
                gTargetToTargetShotPoints = GM_Earnings_ComputeBonusModifiers(gTargetToTargetShotPoints,
                        nPlayer, 1, 1, 1, 0);
                gTargetToTargetShotPoints = GM_Earnings_ComputeTOURCardModifiers(gTargetToTargetShotPoints,
                        nPlayer, 0);
                GM_Earnings_AwardMoney(nPlayer, gTargetToTargetShotPoints, 0);
                gPlayers[nPlayer].holeCollisions[GM_GetCurrentHoleIndex()]++;
                bDone = 1;
                gPlayers[nPlayer].totalMoney += gTargetToTargetShotPoints;
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTargetToTargetShotPoints, 0, 0,
                                  SKILLZONE_TEXT_ALL_TARGETS, 1);
                gTargetToTargetShotPoints = 0;
                if (gPlayers[nPlayer].allTargetsHit == 0) {
                    gPlayers[nPlayer].allTargetsHit = 1;
                    if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                        nMsg = 0x2B;
                    } else {
                        nMsg = 0x2C;
                    }
                }
            }
            if (nMsg == -1) {
                switch (gSkillZoneNumCups - GameModeSkillZoneBase_CountGreensHit(nPlayer)) {
                case 1:
                    if (Misc_RandFunc(RANDOM_GAME) & 1) {
                        nMsg = 0x26;
                    } else {
                        nMsg = 0x43;
                    }
                    break;
                case 2:
                    if (Misc_RandFunc(RANDOM_GAME) & 1) {
                        nMsg = 0x27;
                    } else {
                        nMsg = 0x44;
                    }
                    break;
                case 3:
                    if (Misc_RandFunc(RANDOM_GAME) & 1) {
                        nMsg = 0x28;
                    } else {
                        nMsg = 0x45;
                    }
                    break;
                case 4:
                    nMsg = 0x29;
                    break;
                case 5:
                    nMsg = 0x2A;
                    break;
                default:
                    if (GameModeSkillZoneBase_CountGreensHit(nPlayer) <= gSkillZoneNumCups / 4) {
                        if (gTargetToTargetShotBalls == 1) {
                            if (Misc_RandFunc(RANDOM_GAME) & 1) {
                                nMsg = 0x36;
                            } else {
                                nMsg = 0x37;
                            }
                        } else {
                            switch (Misc_RandFunc(RANDOM_GAME) & 3) {
                            case 0:
                                nMsg = 0x4F;
                                break;
                            case 1:
                                nMsg = 0x50;
                                break;
                            case 2:
                                nMsg = 0x51;
                                break;
                            case 3:
                                nMsg = 0x4F;
                                break;
                            }
                        }
                    } else {
                        switch (Misc_RandFunc(RANDOM_GAME) & 7) {
                        case 0:
                        case 1:
                            nMsg = 0x46;
                            break;
                        case 2:
                        case 3:
                            nMsg = 0x47;
                            break;
                        case 4:
                            nMsg = 0x32;
                            break;
                        case 5:
                            nMsg = 0x31;
                            break;
                        case 6:
                            nMsg = 0x12;
                            break;
                        case 7:
                            nMsg = 0x11;
                            break;
                        }
                    }
                    break;
                }
            }
            if (nSurface == SURFACE_TARGET3_BULLSEYE || nSurface == SURFACE_TARGET4_BULLSEYE
                || nSurface == SURFACE_TARGET5_BULLSEYE) {
                gPlayers[nPlayer].bullsEyes++;
                Gaud_BullsEye();
                pBall = &gPlayers[nPlayer].ball;
                PsBallFx_PlayEffect(PSBALLFX_BULLSEYE, pBall, nPlayer, 0, 0.0f);
                nMsg = 0x1D;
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
            if (bDone == 0) {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, nSurface, 1);
            }
        } else {
            GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, 0xD0, 1);
            gTargetToTargetShotPoints = 0;
            gPlayers[nPlayer].currentStreak = 0;
            gTargetToTargetShotBalls = 0;
            if (Misc_RandFunc(RANDOM_GAME) & 1) {
                nMsg = 0xB;
            } else {
                nMsg = 0xD;
            }
        }
    } else {
        gPlayers[nPlayer].currentStreak = 0;
    }
    if (nSurface >= SURFACE_TARGET_FIRST && nSurface <= SURFACE_TARGET_LAST
        && GameModeSkillZoneBase_IsLongDrive(nPlayer, fLength)) {
        gTargetToTargetShotPoints = 0;
        gTargetToTargetShotBalls = 0;
    }
    if (gTargetToTargetShotPoints != 0) {
        if (gTargetToTargetShotPoints > 0) {
            gTargetToTargetShotPoints = GM_Earnings_ComputeBonusModifiers(gTargetToTargetShotPoints, nPlayer,
                    1, 1, 1, 0);
            gTargetToTargetShotPoints = GM_Earnings_ComputeTOURCardModifiers(gTargetToTargetShotPoints,
                    nPlayer, 0);
        } else if (nMsg == -1) {
            if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                nMsg = 0;
            } else {
                nMsg = 0x4E;
            }
        }
        if (gTargetToTargetShotPoints + gPlayers[nPlayer].totalMoney < 0) {
            GM_Earnings_AwardMoney(nPlayer, -gPlayers[nPlayer].totalMoney, 0);
        } else {
            GM_Earnings_AwardMoney(nPlayer, gTargetToTargetShotPoints, 0);
        }
        gPlayers[nPlayer].totalMoney += gTargetToTargetShotPoints;
        if (gPlayers[nPlayer].totalMoney < 0) {
            gPlayers[nPlayer].totalMoney = 0;
        } else if (!gSession.bReplay) {
            if (GameModeSkillZoneBase_IsLongDrive(nPlayer, fLength)) {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTargetToTargetShotPoints, 0, 0,
                                  SKILLZONE_TEXT_LONG_DRIVE, 1);
            } else {
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gTargetToTargetShotPoints, 0, 0, nSurface, 1);
            }
            if (gTargetToTargetShotPoints > 0 && nSurface < SURFACE_TARGET_FIRST) {
                Gaud_MoneyAward();
            }
        }
    }
    if (gTargetToTargetShotBalls != 0) {
        gPlayers[nPlayer].ballsHit += gTargetToTargetShotBalls;
        gPlayers[nPlayer].ballsEarned += gTargetToTargetShotBalls;
    }
    if (nMsg != -1) {
        GameModeSkillZoneBase_StartComment(nMsg);
    }
    GameModeSkillZoneBase_PostShotAwards1_Empty(nPlayer);
    GameModeSkillZoneBase_PostShotAwards2_Empty(nPlayer);
}

// Before each shot (pfnSetupNextGolfer): per-shot data cleared (ClearPerShotData) and stroke play's
// golfer order (GameModeStroke_SetupNextGolfer); then the golfer about to play (GS_PRE_SHOT), when
// not aimed at their next target (currentGreenIndex), is set up for it (SetCup_AlignGolfer).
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

// Hole start (pfnLoadHole): the targets sorted nearest the tee first (SortCupsByDistanceFromTee, so
// they are played nearest first), then ClearPerHoleData.
static void GameModeSkillZoneTargetToTarget_LoadHole(void) {
    GameModeSkillZoneBase_SortCupsByDistanceFromTee();
    GameModeSkillZoneTargetToTarget_ClearPerHoleData();
}

// The hole restarts (pfnRestartHole, GM_RestartHole): the per-hole data cleared with 5 balls each
// and target 0 next again (ClearPerHoleData), and player 0's default aim.
static void GameModeSkillZoneTargetToTarget_RestartHole(void) {
    GameModeSkillZoneTargetToTarget_ClearPerHoleData();
    AI_DefaultTarget(0);
}

// The shared per-hole clear (GameModeSkillZoneBase_ClearPerHoleData), then all five players get 5
// balls (ballsHit) and target 0 as their next (currentGreenIndex).
static void GameModeSkillZoneTargetToTarget_ClearPerHoleData(void) {
    int i;
    GameModeSkillZoneBase_ClearPerHoleData();
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gPlayers[i].currentGreenIndex = 0;
        gPlayers[i].ballsHit = SKILLZONETARGETTOTARGET_NUM_BALLS;
    }
}

// Every frame of the swing state (pfnSwingUpdate): once the swing has begun (SwingData.nState not
// SW_IDLE_SWING), UI message 0x36 (no value) is sent.
static void GameModeSkillZoneTargetToTarget_UpdateSwingUI(int nPlayer) {
    if (gPlayers[nPlayer].swing.nState != 0) {
        GameMsg_Send(GAMEMSG_SWING_UNDER_WAY);
    }
}

// The game is over once its one hole is: always 1.
static u8 GameModeSkillZoneTargetToTarget_GameFinished(u8 bCheck) {
    return 1;
}

// The ball went out of bounds (pfnBallOOB): the shot is scored as usual (CheckShotAwards).
static void GameModeSkillZoneTargetToTarget_BallOOB(int nPlayer) {
    GameModeSkillZoneTargetToTarget_CheckShotAwards(nPlayer);
}

// The hole (and so the game) is over once player 0 has hit every target, or once no player has a
// ball left (ballsHit); nPlayer and bCheck are not used.
static u8 GameModeSkillZoneTargetToTarget_HoleFinished(int nPlayer, u8 bCheck) {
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

// The points (mode 17's column, nTargetToTargetPoints) and extra balls (nBallsOrMultiplier) of the
// gEarningsTable.aMini row for surface nSurface; both 0 when there is none (the last matching of
// the 20 rows wins).
static void GameModeSkillZoneTargetToTarget_GetIDScore(s32 nSurface, s32* pPoints, s32* pBalls) {
    int i;
    *pPoints = 0;
    *pBalls = 0;
    for (i = 0; i < NUM_MINI_PRIZES; i++) {
        if (nSurface == gEarningsTable.aMini[i].nId) {
            *pPoints = gEarningsTable.aMini[i].nTargetToTargetPoints;
            *pBalls = gEarningsTable.aMini[i].nBallsOrMultiplier;
        }
    }
}

// The previous-target button (pfnPickPrevTarget): the player stays aimed at their next target in
// order (currentGreenIndex, SetCup); always returns 1.
static u8 GameModeSkillZoneTargetToTarget_PickPrevTarget(int nPlayer) {
    GameModeSkillZoneBase_SetCup(nPlayer, gPlayers[nPlayer].currentGreenIndex);
    return 1;
}

// The next-target (re-plan) button (pfnPickTarget): the player stays aimed at their next target in
// order (currentGreenIndex, SetCup); always returns 1.
static u8 GameModeSkillZoneTargetToTarget_PickTarget(int nPlayer) {
    GameModeSkillZoneBase_SetCup(nPlayer, gPlayers[nPlayer].currentGreenIndex);
    return 1;
}

// The points the last shot earned (gTargetToTargetShotPoints), whoever nPlayer is.
s32 GameModeSkillZoneTargetToTarget_GetShotEarned(s32 nPlayer) {
    return gTargetToTargetShotPoints;
}

// Which marker model target nTarget shows for the player (pfnGreenType, GoDynObj.c): 0 for their
// next target in order (currentGreenIndex), 1 for every other.
static s32 GameModeSkillZoneTargetToTarget_GreenType(int nPlayer, int nTarget) {
    return nTarget != gPlayers[nPlayer].currentGreenIndex;
}

// The extra balls the last shot earned (gTargetToTargetShotBalls), whoever nPlayer is.
s32 GameModeSkillZoneTargetToTarget_GetExtraBallsEarned(s32 nPlayer) {
    return gTargetToTargetShotBalls;
}

// End of the game (pfnEndGame): the game counts as won in the bio (EASBio_SetCurrentGameWon).
static void GameModeSkillZoneTargetToTarget_EndGame(void) {
    EASBio_SetCurrentGameWon(1);
}
