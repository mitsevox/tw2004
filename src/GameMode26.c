// GameMode26.c: game mode 26, a long-drive race between two players in split screen, who both drive
// without waiting for each other. Each drive scores by its length and by where it ends, and the first
// player to the target score wins. Two functions at the end also serve the long-drive contest (mode 22).

#include "engine.h"
#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "game/modes/longdrive.h"
#include "game/modes/mode26.h"

s32 gGameMode26TargetScore = 10000;             // the points that win
s32 gGameMode26Winner = PLAYER_NONE;
s32 gGameMode26LongestDriver = PLAYER_NONE;     // whose gGameMode26LongestDrive is
s32 gGameMode26WinnerFrames = LONGDRIVE_WINNER_FRAMES;          // frames left of showing the winner
s32 gGameMode26LengthCheckFrames = LONGDRIVE_LENGTH_CHECK_FRAMES;
s32 gGameMode26LastLength[2] = {0, 0};          // each player's drive at the last length check
s32 gbGameMode26LengthSoundOn[2] = {0, 0};      // the sound of a growing drive is on for the player

// The sound for reaching so many points has played for the player.
u8  gbGameMode26Reached1200[NUM_PLAYER_SLOTS];
u8  gbGameMode26Reached800[NUM_PLAYER_SLOTS];
u8  gbGameMode26Reached400[NUM_PLAYER_SLOTS];

f32 gGameMode26LongestDrive;                    // the longest fair drive so far, by either player
u8  gbUnreadGameMode26SplitShot;                // a ball was hit in split screen
u8  gbGameMode26IntroSaid;

static void GameMode26_Shutdown_Empty(void);
static void GameMode26_SetupNextGolfer_Empty(void);
static void GameMode26_EndGame(void);
static void GameMode26_Update(void);
static void GameMode26_PreShotInit(int nPlayer);
static u8   GameMode26_GoToPlayoff(u8 predict);
static s32  GameMode26_GetHonors(int ignore);
static u8   GameMode26_HoleFinished(int PlayerID, u8 predict);
static u8   GameMode26_GameFinished(u8 predict);
static void GameMode26_BallOOB(int nPlayer);
static void GameMode26_EndGolferTurn(int nPlayer);
static s32  GameMode26_GetLieGroup(int nLie);
static void GameMode26_ScoreShot(PlayerNumber_t nPlayer);
static void GameMode26_LoadHole(void);
static void GameMode26_RestartHole(void);
static void GameMode26_ClearPlayerStats(void);
static void GameMode26_AfterClearStats_Empty(void);
static void GameMode26_OnPreShotInit_Empty(void);
static u8   GameMode26_GetWinner(s32* pnWinner);

// The race's callbacks and rules.
void GameMode26_Init(void) {
    s32 i;

    gpGame->pfnInit = GameMode26_Init;
    gpGame->pfnShutdown = GameMode26_Shutdown_Empty;
    gpGame->pfnSetupNextGolfer = GameMode26_SetupNextGolfer_Empty;
    gpGame->pfnGetHonors = GameMode26_GetHonors;
    gpGame->pfnBallOOB = GameMode26_BallOOB;
    gpGame->pfnHoleFinished = GameMode26_HoleFinished;
    gpGame->pfnGameFinished = GameMode26_GameFinished;
    gpGame->pfnGoToPlayoff = GameMode26_GoToPlayoff;
    gpGame->pfnEndGolferTurn = GameMode26_EndGolferTurn;
    gpGame->pfnEndGame = GameMode26_EndGame;
    gpGame->pfnUpdate = GameMode26_Update;
    gpGame->pfnPreShotInit = GameMode26_PreShotInit;
    gpGame->pfnCheckShotAwards = (void (*)(int))GameMode26_ScoreShot;
    gpGame->pfnLoadHole = GameMode26_LoadHole;
    gpGame->pfnRestartHole = GameMode26_RestartHole;
    gpGame->bGimmesAllowed = 0;
    gpGame->bAllowHoleRestart = 1;
    gpGame->bDoFlyBy = 0;
    gpGame->bDoMidholeFlyBy = 0;
    gpGame->bBallHitToggleUI = 0;
    gpGame->bAllowCaddieTips = 0;
    gpGame->bStrokeLimit = 0;
    gpGame->bAllowGameBreakers = 0;
    gpGame->bDefaultScorecard = 0;
    gpGame->bAllowSpeedSlowButtons = 0;
    gpGame->bAllowReplays = 0;
    gpGame->bAllowEnvironmentSounds = 0;
    gpGame->bAllowCameraCollision = 0;
    gpGame->bAllowSpecialSwings = 0;
    gpGame->bBumpObstructions = 0;
    gpGame->bShowYardage = 0;
    gpGame->nPreShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nPostShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMinGolfers = 2;
    gpGame->nMaxGolfers = 2;
    gpGame->nCurrentRound = 0;
    gpGame->nScoringType = GM_SCORING_STROKES;
    gSession.nSplitScreen = gbSplitScreen;
    gbUnreadGameMode26SplitShot = 0;
    gGameMode26LongestDrive = 0.0f;
    gGameMode26LongestDriver = PLAYER_NONE;
    gGameMode26WinnerFrames = LONGDRIVE_WINNER_FRAMES;
    gbGameMode26IntroSaid = 0;
    Session_SetNumberOfPlayers(2);
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gbGameMode26Reached1200[i] = 0;
        gbGameMode26Reached800[i] = 0;
        gbGameMode26Reached400[i] = 0;
    }
}

static void GameMode26_Shutdown_Empty(void) {
}

// The menus start the race: both players drive from tee set 0 on slow fairways, and nobody has won.
void GameMode26_StartEvent(void) {
    gSession.nTeeSet[0] = 0;
    gSession.nTeeSet[1] = 0;
    gSession.options.nFairwaySpeed = FAIRWAY_SPEED_SLOW;
    gGameMode26Winner = PLAYER_NONE;
}

static void GameMode26_SetupNextGolfer_Empty(void) {
}

// The game is over. The EA Sports Bio counts it as won, whichever player won it.
static void GameMode26_EndGame(void) {
    EASBio_SetCurrentGameWon(1);
}

// Every 16 frames the UI gets how far each player's ball has gone, and a sound plays while that is
// still changing. The opening comment comes on the first frame.
static void GameMode26_Update(void) {
    PlayerNumber_t i;
    s32 nLength;

    if (gGameMode26LengthCheckFrames-- <= 0) {
        for (i = PLR_1_e; i <= PLR_2_e; i++) {
            nLength = GameAnalysis_GetCurrentBallFlightDistance(i);
            GameMsg_Send2Ints(GAMEMSG_DRIVE_LENGTH, i, nLength);
            if (nLength != 0 && nLength != gGameMode26LastLength[i]) {
                if (!gbGameMode26LengthSoundOn[i]) {
                    Gaud_LongDriveUi_Play(LONGDRIVEUI_TRACK, 1, 0, 1, (i != PLR_1_e) ? 1 : -1);
                    gbGameMode26LengthSoundOn[i] = 1;
                }
            } else if (gbGameMode26LengthSoundOn[i]) {
                Gaud_LongDriveUi_Stop(LONGDRIVEUI_TRACK, 1, 0);
                gbGameMode26LengthSoundOn[i] = 0;
            }
            gGameMode26LastLength[i] = nLength;
        }
        gGameMode26LengthCheckFrames = LONGDRIVE_LENGTH_CHECK_FRAMES;
    }
    if (gGameMode26Winner != PLAYER_NONE) {
        gGameMode26WinnerFrames--;
    }
    if (!gbGameMode26IntroSaid) {
        GameMode26_StartComment(0, COMMENT_PLAY_NEXT);
        gbGameMode26IntroSaid = 1;
    }
}

static void GameMode26_PreShotInit(int nPlayer) {
    GameMode26_OnPreShotInit_Empty();
}

static u8 GameMode26_GoToPlayoff(u8 predict) {
    return 0;
}

// Nobody has the honor: both players drive at once.
static s32 GameMode26_GetHonors(int ignore) {
    return PLAYER_NONE;
}

// The hole is over when the winner has been shown for long enough.
static u8 GameMode26_HoleFinished(int PlayerID, u8 predict) {
    s32 bFinished = 0;

    if (GameMode26_GameFinished(predict) && gGameMode26WinnerFrames < 0) {
        bFinished = 1;
    }
    return bFinished;
}

static u8 GameMode26_GameFinished(u8 predict) {
    return GameMode26_GetWinner(NULL);
}

static void GameMode26_BallOOB(int nPlayer) {
    GameMode26_ScoreShot(nPlayer);
}

// The ball goes back on the tee for the next drive.
static void GameMode26_EndGolferTurn(int nPlayer) {
    Physics_InitBall(&gPlayers[nPlayer].ball,
                     &gPlayers[nPlayer].ball.pTerrainData->tee[gSession.nTeeSet[nPlayer]].x, nPlayer);
}

static s32 GameMode26_GetLieGroup(int nLie) {
    switch (nLie) {
    case LIE_TEE_e:
        return LONGDRIVE_LIE_TEE;
    case LIE_FAIRWAY_e:
    case LIE_FAIRWAY_TIGHT_e:
    case LIE_FRINGE_e:
        return LONGDRIVE_LIE_FAIRWAY;
    case LIE_ROUGH_HIGH_e:
    case LIE_ROUGH_e:
    case LIE_THICK_ROUGH_e:
    case LIE_ICE_e:
    case LIE_SNOW_e:
    case LIE_MISC_e:
        return LONGDRIVE_LIE_ROUGH;
    case LIE_SAND_HIGH_e:
    case LIE_SAND_MEDIUM_e:
    case LIE_SAND_DEEP_e:
        return LONGDRIVE_LIE_SAND;
    case LIE_GREEN_e:
        return LONGDRIVE_LIE_GREEN;
    case LIE_INCUP_e:
        return LONGDRIVE_LIE_CUP;
    default:
        return LONGDRIVE_LIE_FAIRWAY;
    }
}

// A drive is over, in bounds or not. Unless somebody has already won, its points (LongDriveKind) are added
// to the player's score, which never falls below 0; a fair drive of 400 yards or more earns 100 extra. If
// the score reaches the target the player has won, otherwise the commentary may say something about the
// drive.
static void GameMode26_ScoreShot(PlayerNumber_t nPlayer) {
    s32 nKind;
    Player* pPlayer = &gPlayers[nPlayer];
    u8 bFair = 0;
    s32 nNumLines = 0;
    s32 nLength;
    s32 nOldLead;
    s32 nPoints;
    s32 nScore;
    s32 nWinLine;
    u16 aLines[LONGDRIVE_MAX_LINES];

    if (GameMode26_GetWinner(NULL)) {
        return;
    }
    nOldLead = gPlayers[nPlayer].nDriveScore - gPlayers[nPlayer == 0].nDriveScore;
    gPlayers[nPlayer].nDrivesTaken++;
    switch (pPlayer->ball.surfaceID) {
    case SURFACE_FAIRWAY_BONUS:
        nKind = LONGDRIVE_BONUS;
        bFair = 1;
        break;
    case SURFACE_WATER_2:
    case SURFACE_WATER_OOB:
        nKind = LONGDRIVE_WATER;
        break;
    default:
        if (pPlayer->lastShotOB) {
            nKind = LONGDRIVE_PENALTY;
            break;
        }
        switch (GameMode26_GetLieGroup(pPlayer->ball.lie)) {
        case LONGDRIVE_LIE_TEE:
        case LONGDRIVE_LIE_ROUGH:
            nKind = LONGDRIVE_ROUGH;
            break;
        case LONGDRIVE_LIE_FAIRWAY:
        case LONGDRIVE_LIE_GREEN:
        case LONGDRIVE_LIE_CUP:
            nKind = LONGDRIVE_FAIRWAY;
            bFair = 1;
            break;
        case LONGDRIVE_LIE_SAND:
            nKind = LONGDRIVE_SAND;
            break;
        default:
            nKind = LONGDRIVE_FAIRWAY;
            break;
        }
        break;
    }

    nLength = GameAnalysis_GetCurrentBallFlightDistance(nPlayer);
    if (bFair) {
        gPlayers[nPlayer].nFairDrives++;
        gPlayers[nPlayer].nFairDriveTotal += nLength;
        gPlayers[nPlayer].nAverageDrive = (f32)gPlayers[nPlayer].nFairDriveTotal
                / (f32)gPlayers[nPlayer].nFairDrives;
    }

    nPoints = 0;
    switch (nKind) {
    case LONGDRIVE_BONUS:
        LONGDRIVE_ADD_LINE(aLines, nNumLines, 0x17);
        gPlayers[nPlayer].nBonusDrives++;
        nPoints = nLength + (s32)(0.2f * nLength);
        break;
    case LONGDRIVE_FAIRWAY:
        nPoints = nLength;
        gPlayers[nPlayer].nUnreadFairwayDrives++;
        break;
    case LONGDRIVE_ROUGH:
        LONGDRIVE_ADD_LINE(aLines, nNumLines, 0x1C);
        nPoints = 0;
        gPlayers[nPlayer].nUnreadRoughDrives++;
        break;
    case LONGDRIVE_SAND:
        LONGDRIVE_ADD_LINE(aLines, nNumLines, 0x1D);
        nPoints = -50;
        gPlayers[nPlayer].nSandDrives++;
        break;
    case LONGDRIVE_WATER:
        if (Game_GetCurHoleNum() == 4) {
            Gaud_LongDriveUi_Play(LONGDRIVEUI_STEP, 0, 2, 0, 0);
        } else {
            Gaud_LongDriveUi_Play(LONGDRIVEUI_STEP, 0, 1, 0, 0);
        }
        LONGDRIVE_ADD_LINE(aLines, nNumLines, 0x1E);
        nPoints = -100;
        gPlayers[nPlayer].nWaterDrives++;
        break;
    case LONGDRIVE_PENALTY:
        LONGDRIVE_ADD_LINE(aLines, nNumLines, 0x1B);
        nPoints = -100;
        gPlayers[nPlayer].nPenaltyDrives++;
        break;
    }
    if (nLength >= 400 && (nKind == LONGDRIVE_BONUS || nKind == LONGDRIVE_FAIRWAY)) {
        nPoints += 100;
    }

    // The longest fair drive so far. Beating an earlier one has lines of its own, and more when it was the
    // other player's.
    if (nPoints > 0) {
        if (nLength > gGameMode26LongestDrive) {
            if (gGameMode26LongestDrive != 0.0f) {
                if (nPlayer != gGameMode26LongestDriver && gGameMode26LongestDriver != PLAYER_NONE) {
                    LONGDRIVE_ADD_LINE(aLines, nNumLines, 0xB);
                    if (nPlayer == 0) {
                        LONGDRIVE_ADD_LINE(aLines, nNumLines, 5);
                        LONGDRIVE_ADD_LINE(aLines, nNumLines, 9);
                    }
                    if (nPlayer == 1) {
                        LONGDRIVE_ADD_LINE(aLines, nNumLines, 6);
                        LONGDRIVE_ADD_LINE(aLines, nNumLines, 0xA);
                    }
                }
                if (nPlayer == 0) {
                    LONGDRIVE_ADD_LINE(aLines, nNumLines, 7);
                }
                if (nPlayer == 1) {
                    LONGDRIVE_ADD_LINE(aLines, nNumLines, 8);
                }
                LONGDRIVE_ADD_LINE(aLines, nNumLines, 0xC);
            }
            gGameMode26LongestDriver = nPlayer;
            gGameMode26LongestDrive = nLength;
        } else if (nLength > 400) {
            LONGDRIVE_ADD_LINE(aLines, nNumLines, 0x22);
        }
    }
    if (nPoints < 0) {
        LONGDRIVE_ADD_LINE(aLines, nNumLines, 0x1A);
    }
    if (nPoints == 0) {
        LONGDRIVE_ADD_LINE(aLines, nNumLines, 0x19);
    }

    pPlayer->nDriveScore += nPoints;
    nScore = pPlayer->nDriveScore;
    pPlayer->nDriveScore = (nScore <= 0) ? 0 : nScore;
    GUI_UpdateLongDriveScore(nPlayer, gPlayers[nPlayer].nDriveScore, nLength, nKind, 0, 0, nPoints, 0.0f);

    if (!gbGameMode26Reached1200[nPlayer] && gPlayers[nPlayer].nDriveScore >= 1200) {
        Gaud_LongDriveUi_Play(LONGDRIVEUI_TRACK, 0, 2, 0, (nPlayer != 0) ? 1 : -1);
        gbGameMode26Reached1200[nPlayer] = 1;
    }
    if (!gbGameMode26Reached800[nPlayer] && gPlayers[nPlayer].nDriveScore >= 800) {
        Gaud_LongDriveUi_Play(LONGDRIVEUI_TRACK, 0, 3, 0, (nPlayer != 0) ? 1 : -1);
        gbGameMode26Reached800[nPlayer] = 1;
    }
    if (!gbGameMode26Reached400[nPlayer] && gPlayers[nPlayer].nDriveScore >= 400) {
        Gaud_LongDriveUi_Play(LONGDRIVEUI_TRACK, 0, 4, 0, (nPlayer != 0) ? 1 : -1);
        gbGameMode26Reached400[nPlayer] = 1;
    }

    // The drive took the lead.
    if (nOldLead < 0 && gPlayers[nPlayer].nDriveScore - gPlayers[nPlayer == 0].nDriveScore > 0) {
        LONGDRIVE_ADD_LINE(aLines, nNumLines, 0x18);
    }

    if (bFair && nLength > pPlayer->nBestDrive) {
        pPlayer->nBestDrive = nLength;
        LLMath_CopyVec(pPlayer->ball.location, pPlayer->vUnreadBestDrivePos);
        if (gPlayers[nPlayer].nBestDrive > gPlayers[1 - nPlayer].nBestDrive) {
            GameMsg_Send2Ints(GAMEMSG_LONGEST_DRIVE, nLength, nPlayer);
            Gaud_LongDriveUi_Play(LONGDRIVEUI_TRACK, 0, 0, 0, 0);
        }
    }

    // One of three winning lines; the third is a different one for each player.
    if (pPlayer->nDriveScore >= gGameMode26TargetScore) {
        gGameMode26Winner = nPlayer;
        nNumLines = 0;
        nWinLine = Misc_RandFunc(RANDOM_PRESENTATION) % 3;
        if (nWinLine == 0) {
            GameMode26_StartComment(1, COMMENT_PLAY_NEXT);
        } else if (nWinLine == 1) {
            GameMode26_StartComment(2, COMMENT_PLAY_NEXT);
        } else if (nPlayer == 0) {
            GameMode26_StartComment(3, COMMENT_PLAY_NEXT);
        } else {
            GameMode26_StartComment(4, COMMENT_PLAY_NEXT);
        }
    }
    if (nNumLines > 0 && gGameMode26Winner == PLAYER_NONE) {
        GameMode26_StartComment(aLines[Misc_RandFunc(RANDOM_PRESENTATION) % nNumLines], COMMENT_PLAY_NEXT);
    }
}

static void GameMode26_LoadHole(void) {
    GameMode26_ClearPlayerStats();
}

static void GameMode26_RestartHole(void) {
    GameMode26_ClearPlayerStats();
    gGameMode26Winner = PLAYER_NONE;
}

// Every player starts again with no drives and no points, and the UI is told.
static void GameMode26_ClearPlayerStats(void) {
    s32 i;

    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        PLAYER(i)->nDrivesTaken = 0;
        PLAYER(i)->nFairDrives = 0;
        PLAYER(i)->nBestDrive = 0;
        PLAYER(i)->nDriveScore = 0;
        PLAYER(i)->nAverageDrive = 0;
        PLAYER(i)->nFairDriveTotal = 0;
        PLAYER(i)->nUnreadFairwayDrives = 0;
        PLAYER(i)->nBonusDrives = 0;
        PLAYER(i)->nUnreadRoughDrives = 0;
        PLAYER(i)->nSandDrives = 0;
        PLAYER(i)->nWaterDrives = 0;
        PLAYER(i)->nPenaltyDrives = 0;
        GUI_UpdateLongDriveScore(i, PLAYER(i)->nDriveScore, 0, 0, 0, 0, 0, 0.0f);
    }
    GameMode26_AfterClearStats_Empty();
}

static void GameMode26_AfterClearStats_Empty(void) {
}

static void GameMode26_OnPreShotInit_Empty(void) {
}

void GameMode26_SetTargetScore(s32 nScore) {
    gGameMode26TargetScore = nScore;
}

// Whether somebody has won. Every caller passes NULL, so who it was is never asked.
static u8 GameMode26_GetWinner(s32* pnWinner) {
    if (pnWinner != NULL) {
        *pnWinner = gGameMode26Winner;
    }
    return gGameMode26Winner != PLAYER_NONE;
}

u8 GameMode26_IsActive(void) {
    return GM_GetModeType() == GM_LongDriveRace_mode;
}

u8 GameMode26_IsShowingWinner(void) {
    if (gGameMode26Winner != PLAYER_NONE && gGameMode26WinnerFrames > 0) {
        return 1;
    }
    return 0;
}

// A ball was hit, in any game mode. Nothing reads what this keeps.
void GameMode26_NoteSplitScreenShot(int nPlayer) {
    if (gSession.nSplitScreen) {
        gbUnreadGameMode26SplitShot = 1;
    }
}

// The ball bounced, in either long-drive mode: a sound when it is over the bonus fairway.
void GameMode26_PlayBonusFairwaySound(int nPlayer) {
    Player* pPlayer = &gPlayers[nPlayer];

    if (pPlayer->ball.surfaceID == SURFACE_FAIRWAY_BONUS) {
        Gaud_LongDriveUi_Play(LONGDRIVEUI_STEP, 0, 0, 0, 0);
    }
}

// Says line nLine of the long-drive commentary, for both long-drive modes.
void GameMode26_StartComment(u16 nLine, TCommentPlayMode mode) {
    Gaud_StartComment(8, nLine, mode);
}
