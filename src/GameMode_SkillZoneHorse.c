// GameMode_SkillZoneHorse.c: game mode 15, HORSE on the targets, one hole, set up for two players.
// A shot landing in a target's ring (0 the bullseye .. 4) with no leader makes its player the
// leader. The next player must land on the leader's target in the same ring (a match: the lead
// stands) or a closer one (they take the lead); anything else takes a letter (horseLetters) and
// ends the lead, so the next shot sets a new one. The lead also ends when play comes back round to
// the leader. Five letters and you are out; the last player in wins. Each shot on a target also
// pays its surface's points, which the players still in are paid at the end. Each turn has a shot
// clock: running out forfeits the shot and, against a leader, takes a letter.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/earnings.h"
#include "core/gameaudio.h"

// Mode 15's state; only this file uses it.
s32 gHorseSavedWeather = WEATHER_OPTION_MODE_CLEAR; // options.nWeather before the game
                                                    //   (StartGamePreData; Shutdown restores it)
s32 gHorseLeader;               // the player whose shot is to be matched (PLAYER_NONE: no leader)
s32 gHorseLeaderRing;           // the leader's ring (0 the bullseye .. 4), read only while there is one
s8  gHorseLeaderTarget;         // the target the leader landed on
s32 gHorseShotPoints;           // the last shot's surface points (GetIDScore)
u8  gHorseShotClockOut;         // the shot clock ran out (ShotClockOut): the shot scores nothing
u8  gHorseLastShotExceeded;     // the last shot took the lead with a closer ring (GetLastShotExceeded;
                                //   not set for a first leader, cleared at HitBall)
s32 gHorseSavedWind;            // options.nWind from before the game (StartGamePreData; Shutdown puts
                                //   it back)

static void  GameModeSkillZoneHorse_Shutdown(void);
static void  GameModeSkillZoneHorse_StartGamePreData(void);
static u8    GameModeSkillZoneHorse_GoToPlayoff(u8 bCheck);
static s32   GameModeSkillZoneHorse_GetHonors(int nPlayer);
static void  GameModeSkillZoneHorse_EndGolferTurn(int nPlayer);
static void  GameModeSkillZoneHorse_CheckShotAwards(int nPlayer);
static void  GameModeSkillZoneHorse_SetupNextGolfer(void);
static void  GameModeSkillZoneHorse_LoadHole(void);
static void  GameModeSkillZoneHorse_RestartHole(void);
static void  GameModeSkillZoneHorse_ClearPerHoleData(void);
static void  GameModeSkillZoneHorse_UpdateSwingUI(int nPlayer);
static u8    GameModeSkillZoneHorse_GameFinished(u8 bCheck);
static void  GameModeSkillZoneHorse_BallOOB(int nPlayer);
static s32   GameModeSkillZoneHorse_HoleFinished(int nPlayer, u8 bCheck);
static u8    GameModeSkillZoneHorse_PickPrevTarget(int nPlayer);
static u8    GameModeSkillZoneHorse_PickTarget(int nPlayer);
static void  GameModeSkillZoneHorse_HitBall(int nPlayer);
static void  GameModeSkillZoneHorse_EndGame(void);
static void  GameModeSkillZoneHorse_GetIDScore(s32 nSurface, s32* pPoints);
static s32   GameModeSkillZoneHorse_GreenType(int nPlayer, int nTarget);

// Game mode 15's setup (pfnInit, from GM_SetModeType): its hooks, nMaxGolfers and nMinGolfers 2
// (two players, as GameModeBattle sets them), no wind, no gimmes, no mulligans, bTargetCycling set (the
// re-plan button picks the next target), the current hole 0, pin set 0 and the target list emptied
// (the hole's targets fill it as they load). The same settings as mode 14.
void GameModeSkillZoneHorse_Init(void) {
    gpGame->pfnInit = GameModeSkillZoneHorse_Init;
    gpGame->pfnShutdown = GameModeSkillZoneHorse_Shutdown;
    gpGame->pfnSetupNextGolfer = GameModeSkillZoneHorse_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeSkillZoneHorse_GetHonors;
    gpGame->pfnHoleFinished = (u8 (*)(int, u8))GameModeSkillZoneHorse_HoleFinished;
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

// Puts back the two options StartGamePreData changed for the game: options.nWeather and the wind.
static void GameModeSkillZoneHorse_Shutdown(void) {
    gSession.options.nWeather = gHorseSavedWeather;
    gSession.options.nWind = gHorseSavedWind;
}

// As a round starts (pfnStartGamePreData, GM_InitModule_PreDataStream): saves options.nWeather and
// the wind setting (Shutdown puts them back) and sets them to 4 and 0, no wind.
static void GameModeSkillZoneHorse_StartGamePreData(void) {
    gHorseSavedWeather = gSession.options.nWeather;
    gHorseSavedWind = gSession.options.nWind;
    gSession.options.nWeather = WEATHER_OPTION_MODE_CLEAR;
    gSession.options.nWind = WIND_CALM;
}

static u8 GameModeSkillZoneHorse_GoToPlayoff(u8 bCheck) {
    return 0;
}

// Who plays next (pfnGetHonors): player 0 while nobody has a stroke on the hole; after that the
// next player in turn after the current golfer (gCurrentPlayer) who is not nPlayer and is still in
// (fewer than 5 letters, horseLetters); PLAYER_NONE when there is none.
static s32 GameModeSkillZoneHorse_GetHonors(int nPlayer) {
    int i;
    int n;
    u8 bFirst = 1;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] != 0) {
            bFirst = 0;
        }
    }
    if (bFirst) {
        return 0;
    }
    n = gCurrentPlayer;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        n++;
        if (n >= gNumPlayersSetUp) {
            n = 0;
        }
        if (n != nPlayer && gPlayers[n].horseLetters < 5) {
            return n;
        }
    }
    return PLAYER_NONE;
}

// End of a golfer's turn (pfnEndGolferTurn): the ball goes back to how it was before the
// shot when that is saved (gReplayData.bShotSaved), else on the player's tee, and the shots taken (ballsHit)
// are counted.
static void GameModeSkillZoneHorse_EndGolferTurn(int nPlayer) {
    if (gReplayData.bShotSaved) {
        Mem_cpy(&gPlayers[nPlayer].ball, &gReplayData.player.ball, sizeof(Ball));
    } else {
        Physics_InitBall(&gPlayers[nPlayer].ball,
                    &gPlayers[nPlayer].ball.pCourse->tee[gSession.nTeeSet[nPlayer]].x, nPlayer);
    }
    gPlayers[nPlayer].ballsHit++;
}

// Scores a shot once the ball stops (pfnCheckShotAwards from GM_Earnings_PayShotGoals; BallOOB
// too). After a shot-clock timeout (gHorseShotClockOut) it only shows text 0xD1 and comment 0x14. A
// landing on a target short of the drive line (GameModeSkillZoneBase_IsLongDrive) is in one of its
// rings (0 the bullseye .. 4) and counts as a hit (greensHit per target, totalTargetsHit); its
// surface's points (GetIDScore, gHorseShotPoints; positive ones with the earnings modifiers) go to
// the winnings (totalMoney, never below 0) and, outside replays, float up at the ball's
// screen position (message 0x33). With a leader (gHorseLeader): the leader's target in the leader's
// ring matches (comment 0x32 for a bullseye, else 0x11); the leader's target in a closer ring takes
// the lead (text 0xCF, gHorseLastShotExceeded set, comment 0x31 or 0x33); anything else takes a
// letter (horseLetters, message 0x38 with the count, Gaud_LetterGained; text 0xCE on the leader's
// target, else 0xD0) and ends the lead. Without a leader the shot sets the lead: its target and
// ring (a comment per ring). A shot off the targets takes a letter and ends the lead when there is
// one (text 0xCE, a comment per letter count 1..5); without one it does nothing. Rings, bullseyes
// and the shot multiplier (shotmultiplier) play their sounds and ball effects.
static void GameModeSkillZoneHorse_CheckShotAwards(int nPlayer) {
    s32 nSurface;
    s8 nTarget;
    s32 nRing;
    s32 nMsg;
    f32 fLength;
    s32 nMult;
    Ball* pBall;
    f32 x;
    f32 y;
    nMsg = -1;
    if (gHorseShotClockOut) {
        GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, 0xD1, 1);
        nMsg = 0x14;
    } else {
        nSurface = gPlayers[nPlayer].ball.nSurface;
        fLength = GameAnalysis_GetCurrentBallFlightDistance(nPlayer);
        GameModeSkillZoneHorse_GetIDScore(nSurface, &gHorseShotPoints);
        if (nSurface >= SURFACE_TARGET_FIRST && nSurface <= SURFACE_TARGET_LAST
            && !GameModeSkillZoneBase_IsLongDrive(nPlayer, fLength)) {
            nTarget = GameModeSkillZoneBase_GetGreenIndexHit(nPlayer);
            nRing = GameModeSkillZoneBase_GetBullsEyeColor(nSurface);
            gPlayers[nPlayer].greensHit[nTarget]++;
            gPlayers[nPlayer].totalTargetsHit++;
            if (gHorseShotPoints != 0) {
                if (gHorseShotPoints > 0) {
                    gHorseShotPoints = GM_Earnings_ComputeBonusModifiers(gHorseShotPoints,
                                                                         nPlayer, 1, 1, 1, 0);
                    gHorseShotPoints = GM_Earnings_ComputeTOURCardModifiers(gHorseShotPoints, nPlayer, 0);
                }
                gPlayers[nPlayer].totalMoney += gHorseShotPoints;
                if (gPlayers[nPlayer].totalMoney < 0) {
                    gPlayers[nPlayer].totalMoney = 0;
                }
                if (!gSession.bReplay) {
                    RC_vComputeRenderCtxWorldToPrimitiveCoordinate(
                            ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0]),
                                gPlayers[nPlayer].ball.vPrev, &x, &y,
                                0);
                    RC_vCoordPrimitiveToFrame(
                            ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0]),
                                              &x, &y);
                    GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, gHorseShotPoints, SCREEN_WIDTH * x,
                                      SCREEN_HEIGHT * y, nSurface,
                                      1);
                }
            }
            if (gHorseLeader != PLAYER_NONE) {
                if (nTarget == gHorseLeaderTarget && nRing == gHorseLeaderRing) {
                    GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, nSurface, 1);
                    if (nRing == SKILLZONE_RING_BULLSEYE) {
                        Gaud_BullsEye();
                        nMsg = 0x32;
                        pBall = &gPlayers[nPlayer].ball;
                        PsBallFx_PlayEffect(PSBALLFX_BULLSEYE, pBall, nPlayer, 0, 0.0f);
                        nMult = gPlayers[nPlayer].shotmultiplier;
                        if (nMult > 1) {
                            PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nMult), pBall, nPlayer, 0, 0.0f);
                        }
                    } else {
                        Gaud_ScoreInRing();
                        nMsg = 0x11;
                        nMult = gPlayers[nPlayer].shotmultiplier;
                        if (nMult > 1) {
                            PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nMult), &gPlayers[nPlayer].ball,
                                                nPlayer, 0, 0.0f);
                        }
                    }
                } else if (nTarget == gHorseLeaderTarget && nRing < gHorseLeaderRing) {
                    gHorseLeader = nPlayer;
                    gHorseLeaderRing = nRing;
                    gHorseLeaderTarget = nTarget;
                    GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, 0xCF, 1);
                    gHorseLastShotExceeded = 1;
                    if (nRing == SKILLZONE_RING_BULLSEYE) {
                        Gaud_BullsEye();
                        nMsg = 0x31;
                        pBall = &gPlayers[nPlayer].ball;
                        PsBallFx_PlayEffect(PSBALLFX_BULLSEYE, pBall, nPlayer, 0, 0.0f);
                        nMult = gPlayers[nPlayer].shotmultiplier;
                        if (nMult > 1) {
                            PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nMult), pBall, nPlayer, 0, 0.0f);
                        }
                    } else {
                        Gaud_ScoreInRing();
                        nMsg = 0x33;
                        nMult = gPlayers[nPlayer].shotmultiplier;
                        if (nMult > 1) {
                            PsBallFx_PlayEffect(PSBALLFX_MULTIPLIER(nMult), &gPlayers[nPlayer].ball,
                                                nPlayer, 0, 0.0f);
                        }
                    }
                } else {
                    gHorseLeader = PLAYER_NONE;
                    gPlayers[nPlayer].horseLetters++;
                    GameMsg_SendInt(GAMEMSG_HORSE_LETTERS, gPlayers[nPlayer].horseLetters);
                    Gaud_LetterGained();
                    if (nTarget == gHorseLeaderTarget) {
                        GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, 0xCE, 1);
                        if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                            nMsg = 0xE;
                        } else {
                            nMsg = 0x10;
                        }
                    } else {
                        GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, 0xD0, 1);
                        if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                            nMsg = 0xA;
                        } else {
                            nMsg = 0xC;
                        }
                    }
                }
            } else {
                gHorseLeader = nPlayer;
                gHorseLeaderRing = nRing;
                gHorseLeaderTarget = nTarget;
                GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, nSurface, 1);
                if (nRing == SKILLZONE_RING_BULLSEYE) {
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
            }
        } else if (gHorseLeader != PLAYER_NONE) {
            gHorseLeader = PLAYER_NONE;
            gPlayers[nPlayer].horseLetters++;
            GameMsg_Send5Ints(GAMEMSG_SKILLZONE_POINTS, 0, 0, 0, 0xCE, 1);
            GameMsg_SendInt(GAMEMSG_HORSE_LETTERS, gPlayers[nPlayer].horseLetters);
            Gaud_LetterGained();
            switch (gPlayers[nPlayer].horseLetters) {
            case 1:
                if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                    nMsg = 3;
                } else {
                    nMsg = 4;
                }
                break;
            case 2:
                nMsg = 5;
                break;
            case 3:
                nMsg = 6;
                break;
            case 4:
                if (!(Misc_RandFunc(RANDOM_GAME) & 1)) {
                    nMsg = 7;
                } else {
                    nMsg = 8;
                }
                break;
            case 5:
                nMsg = 9;
                break;
            }
        } else {
            gHorseLeader = PLAYER_NONE;
        }
    }
    if (nMsg != -1) {
        GameModeSkillZoneBase_StartComment(nMsg);
    }
}

// Before each shot (pfnSetupNextGolfer): the shot-clock timeout flag (gHorseShotClockOut) and the
// per-shot data clear (ClearPerShotData) and stroke play's golfer order runs
// (GameModeStroke_SetupNextGolfer). The golfer about to play (GS_PRE_SHOT) gets a 900 shot clock
// (GameModeSkillZoneCapture_SetShotClock); if they are the leader, play has come round to them
// unmatched and the lead ends (comment 0x23 or 0x24). While there is a leader the golfer is aimed
// at the leader's target (Player.currentCup, SetCup_AlignGolfer); with none, only before their first
// shot, at their own target.
static void GameModeSkillZoneHorse_SetupNextGolfer(void) {
    int i;
    gHorseShotClockOut = 0;
    GameModeSkillZoneBase_ClearPerShotData();
    GameModeStroke_SetupNextGolfer();
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if ((s8)GOLFERSTATE_GetCurrentState(i) == GS_PRE_SHOT) {
            GameModeSkillZoneCapture_SetShotClock(900);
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

// Hole start (pfnLoadHole): the targets sorted nearest the tee first (SortCupsByDistanceFromTee),
// then ClearPerHoleData.
static void GameModeSkillZoneHorse_LoadHole(void) {
    GameModeSkillZoneBase_SortCupsByDistanceFromTee();
    GameModeSkillZoneHorse_ClearPerHoleData();
}

// The hole restarts (pfnRestartHole, GM_RestartHole): the lead cleared (ClearPerHoleData) and
// player 0 given the default aim.
static void GameModeSkillZoneHorse_RestartHole(void) {
    GameModeSkillZoneHorse_ClearPerHoleData();
    AI_DefaultTarget(0);
}

// The shared per-hole clear (GameModeSkillZoneBase_ClearPerHoleData), then no leader: gHorseLeader
// PLAYER_NONE, gHorseLeaderRing 5, gHorseLeaderTarget 0, gHorseLastShotExceeded clear.
static void GameModeSkillZoneHorse_ClearPerHoleData(void) {
    GameModeSkillZoneBase_ClearPerHoleData();
    gHorseLeader = PLAYER_NONE;
    gHorseLeaderRing = SKILLZONE_RING_NONE;
    gHorseLeaderTarget = 0;
    gHorseLastShotExceeded = 0;
}

// Every frame of the swing state (pfnSwingUpdate): once the swing has begun (SwingData.nState not
// SW_IDLE_SWING), UI message 0x36 (no value) is sent.
static void GameModeSkillZoneHorse_UpdateSwingUI(int nPlayer) {
    if (gPlayers[nPlayer].swing.nState != 0) {
        GameMsg_Send(GAMEMSG_SWING_UNDER_WAY);
    }
}

// The game is over once its one hole is: always 1.
static u8 GameModeSkillZoneHorse_GameFinished(u8 bCheck) {
    return 1;
}

// The ball went out of bounds (pfnBallOOB): the shot is scored as usual (CheckShotAwards).
static void GameModeSkillZoneHorse_BallOOB(int nPlayer) {
    GameModeSkillZoneHorse_CheckShotAwards(nPlayer);
}

// The hole (and so the game) is over once at most one player is still in (fewer than 5 letters,
// horseLetters): 1, else 0. nPlayer and bCheck are not used.
static s32 GameModeSkillZoneHorse_HoleFinished(int nPlayer, u8 bCheck) {
    int i;
    s32 n = 0;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->horseLetters < 5) {
            n++;
        }
    }
    return n <= 1;
}

// Aim at the previous target (pfnPickPrevTarget, a re-plan), only without a leader
// (GameModeSkillZoneBase_PickPrevTarget); with one, the player's target (the leader's) is set
// again. Always 1.
static u8 GameModeSkillZoneHorse_PickPrevTarget(int nPlayer) {
    if (gHorseLeader == PLAYER_NONE) {
        GameModeSkillZoneBase_PickPrevTarget(nPlayer);
    } else {
        GameModeSkillZoneBase_SetCup(nPlayer, (s8)gPlayers[nPlayer].currentCup);
    }
    return 1;
}

// Aim at the next target (pfnPickTarget, a re-plan), only without a leader
// (GameModeSkillZoneBase_PickTarget); with one, the player's target (the leader's) is set again.
// Always 1.
static u8 GameModeSkillZoneHorse_PickTarget(int nPlayer) {
    if (gHorseLeader == PLAYER_NONE) {
        GameModeSkillZoneBase_PickTarget(nPlayer);
    } else {
        GameModeSkillZoneBase_SetCup(nPlayer, (s8)gPlayers[nPlayer].currentCup);
    }
    return 1;
}

// The ring the leader landed in, for the HUD (UI command 21): 0 the bullseye .. 4; -1 when there is
// no leader.
s8 GameModeSkillZoneHorse_GetCurrentLeaderRing(void) {
    if ((s32) gHorseLeader != PLAYER_NONE) {
        return (s8) gHorseLeaderRing;
    }
    return -1;
}

// The ball was hit (pfnHitBall): the shot clock is switched off (-1), its ticking stopped and
// gHorseLastShotExceeded cleared.
static void GameModeSkillZoneHorse_HitBall(int nPlayer) {
    GameModeSkillZoneCapture_SetShotClock(-1);
    Gaud_StopShotClock();
    gHorseLastShotExceeded = 0;
}

// The shot clock ran out (GameModeSkillZoneBase_ShotClockOut, from a UI command): the current
// golfer goes to GS_SIMULATE, the toggle UI hides, the ticking stops and gHorseShotClockOut is set,
// so CheckShotAwards scores nothing and shows text 0xD1. With a leader, the player who is not the
// leader takes a letter (player 1 when the leader is player 0, else player 0: two players only;
// message 0x38, Gaud_LetterForfeit).
void GameModeSkillZoneHorse_ShotClockOut(void) {
    GOLFERSTATE_Switch(GS_SIMULATE, gCurrentPlayer);
    GUI_HideAllToggleUI();
    Gaud_StopShotClock();
    gHorseShotClockOut = 1;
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

// End of the game (pfnEndGame): the game counts as won in the bio (EASBio_SetCurrentGameWon); each
// player still in (fewer than 5 letters) is paid their winnings (totalMoney,
// GM_Earnings_AwardMoney), the others lose theirs (totalMoney 0).
static void GameModeSkillZoneHorse_EndGame(void) {
    int i;
    EASBio_SetCurrentGameWon(1);
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->horseLetters < 5) {
            GM_Earnings_AwardMoney(i, PLAYER(i)->totalMoney, 0);
        } else {
            PLAYER(i)->totalMoney = 0;
        }
    }
}

// The points for landing on surface nSurface: the nHorsePoints of its gEarningsTable.aMini row (the last of
// the 20 rows with that id), 0 when no row has it.
static void GameModeSkillZoneHorse_GetIDScore(s32 nSurface, s32* pPoints) {
    int i;
    *pPoints = 0;
    for (i = 0; i < NUM_MINI_PRIZES; i++) {
        if (nSurface == gEarningsTable.aMini[i].nId) {
            *pPoints = gEarningsTable.aMini[i].nHorsePoints;
        }
    }
}

// Whether the last shot took the lead from a leader (gHorseLastShotExceeded), for the HUD (UI
// command 26): 1 or 0.
s32 GameModeSkillZoneHorse_GetLastShotExceeded(void) {
    return ((u32)((-gHorseLastShotExceeded) | gHorseLastShotExceeded) >> 31);
}

// Which marker model target nTarget shows (pfnGreenType, GoDynObj.c): with a leader, 1 for every
// target but the leader's; 0 for the leader's and for all when there is none. nPlayer is not used.
static s32 GameModeSkillZoneHorse_GreenType(int nPlayer, int nTarget) {
    if (gHorseLeader == PLAYER_NONE || nTarget == gHorseLeaderTarget) {
        return 0;
    }
    return 1;
}
