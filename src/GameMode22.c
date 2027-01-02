// GameMode22.c: game mode 22, the long-drive contest. The players take turns from the same tee, and each
// drive scores by its length and by where it ends. After a set number of drives the highest score wins.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/earnings.h"
#include "game/modes/longdrive.h"
#include "game/modes/mode22.h"
#include "game/modes/mode26.h"

typedef struct GameMode22State {
    s32 nVariant;               // 0x0  LONGDRIVE_VARIANT_*
    s32 nDrives;                // 0x4  how many drives each player gets
    s32 nWinner;                // 0x8  PLAYER_NONE: nobody yet
    u8  bDecided;               // 0xC  there is a winner
    f32 fLongestDrive;          // 0x10  the longest drive so far that scored points, by any player
    s32 nLongestDriver;         // 0x14  whose it is
    s32 nWinnerFrames;          // 0x18  frames left of showing the winner
} GameMode22State;
LAYOUT_ASSERT(GameMode22State, 0x1C);

char gszGameMode22DrivesLeftText[16] = "D";
GameMode22State gGameMode22 = {
    LONGDRIVE_VARIANT_TOTAL, 5, PLAYER_NONE, 0, 0.0f, PLAYER_NONE, LONGDRIVE_WINNER_FRAMES
};
s32 gGameMode22LengthCheckFrames = LONGDRIVE_LENGTH_CHECK_FRAMES;

// The sound for reaching so many points has played for the player.
u8  gbGameMode22Reached1200[NUM_PLAYER_SLOTS];
u8  gbGameMode22Reached800[NUM_PLAYER_SLOTS];
u8  gbGameMode22Reached400[NUM_PLAYER_SLOTS];

s32 gbGameMode22LengthSoundOn;      // the sound of a growing drive is on
s32 gGameMode22LastLength;          // the drive at the last length check
s32 gbGameMode22ShowIntro;          // the next frame tells the UI the variant and the drives left

static void GameMode22_Shutdown_Empty(void);
static void GameMode22_StartGamePostData_Empty(void);
static void GameMode22_SetupNextGolfer(void);
static void GameMode22_EndGame(void);
static void GameMode22_Update(void);
static void GameMode22_PreShotInit(int nPlayer);
static u8   GameMode22_GoToPlayoff(u8 predict);
static s32  GameMode22_GetHonors(int ignore);
static u8   GameMode22_HoleFinished(int PlayerID, u8 predict);
static u8   GameMode22_GameFinished(u8 predict);
static void GameMode22_BallOOB(int nPlayer);
static void GameMode22_EndGolferTurn(int nPlayer);
static void GameMode22_DecideWinner(void);
static s32  GameMode22_GetLieGroup(int nLie);
static void GameMode22_ScoreShot(int nPlayer);
static void GameMode22_LoadHole(void);
static void GameMode22_RestartHole(void);
static void GameMode22_ClearPlayerStats(void);
static void GameMode22_AfterClearStats_Empty(void);
static void GameMode22_OnPreShotInit_Empty(void);
static u8   GameMode22_GetWinner(s32* pnWinner);
static void GameMode22_ShowDrivesLeft(int nPlayer);

// The contest's callbacks and rules.
void GameMode22_Init(void) {
    s32 i;

    gpGame->pfnInit = GameMode22_Init;
    gpGame->pfnShutdown = GameMode22_Shutdown_Empty;
    gpGame->pfnStartGamePostData = GameMode22_StartGamePostData_Empty;
    gpGame->pfnSetupNextGolfer = GameMode22_SetupNextGolfer;
    gpGame->pfnGetHonors = GameMode22_GetHonors;
    gpGame->pfnBallOOB = GameMode22_BallOOB;
    gpGame->pfnHoleFinished = GameMode22_HoleFinished;
    gpGame->pfnGameFinished = GameMode22_GameFinished;
    gpGame->pfnGoToPlayoff = GameMode22_GoToPlayoff;
    gpGame->pfnEndGolferTurn = GameMode22_EndGolferTurn;
    gpGame->pfnEndGame = GameMode22_EndGame;
    gpGame->pfnUpdate = GameMode22_Update;
    gpGame->pfnPreShotInit = GameMode22_PreShotInit;
    gpGame->pfnCheckShotAwards = GameMode22_ScoreShot;
    gpGame->pfnLoadHole = GameMode22_LoadHole;
    gpGame->pfnRestartHole = GameMode22_RestartHole;
    gpGame->bGimmesAllowed = 0;
    gpGame->bAllowHoleRestart = 1;
    gpGame->bDoFlyBy = 0;
    gpGame->bDoMidholeFlyBy = 0;
    gpGame->bBallHitToggleUI = 0;
    gpGame->bAllowCaddieTips = 0;
    gpGame->bStrokeLimit = 0;
    gpGame->bAllowGameBreakers = 0;
    gpGame->bDefaultScorecard = 0;
    gpGame->bAllowSpeedSlowButtons = 1;
    gpGame->bAllowReplays = 1;
    gpGame->bAllowEnvironmentSounds = 0;
    gpGame->bAllowCameraCollision = 0;
    gpGame->bAllowSpecialSwings = 0;
    gpGame->bBumpObstructions = 0;
    gpGame->bShowYardage = 0;
    gpGame->nPreShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nPostShotAnimationsMode = GM_ANIMS_OFF;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMinGolfers = 2;
    gpGame->nMaxGolfers = 4;
    gpGame->nCurrentRound = 0;
    gpGame->nScoringType = GM_SCORING_STROKES;
    gSession.nSplitScreen = gbSplitScreen;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gbGameMode22Reached1200[i] = 0;
        gbGameMode22Reached800[i] = 0;
        gbGameMode22Reached400[i] = 0;
    }
    gbGameMode22ShowIntro = 1;
}

static void GameMode22_Shutdown_Empty(void) {
}

static void GameMode22_StartGamePostData_Empty(void) {
}

// The menus start the contest: everybody drives from tee set 0 on slow fairways, and nobody has won.
void GameMode22_StartEvent(void) {
    PlayerNumber_t i;

    for (i = PLR_1_e; i < gSession.nNumPlayers; i++) {
        gSession.nTeeSet[i] = 0;
    }
    gSession.options.nFairwaySpeed = FAIRWAY_SPEED_SLOW;
    gGameMode22.nWinner = PLAYER_NONE;
    gGameMode22.bDecided = 0;
    gGameMode22.fLongestDrive = 0.0f;
    gGameMode22.nLongestDriver = PLAYER_NONE;
    gGameMode22.nWinnerFrames = LONGDRIVE_WINNER_FRAMES;
}

static void GameMode22_SetupNextGolfer(void) {
    GameModeStroke_SetupNextGolfer();
}

// The winner gets 5000, if a human with an active profile.
static void GameMode22_EndGame(void) {
    s32 nPlayer;

    GameMode22_GetWinner(&nPlayer);
    GM_Earnings_AwardMoney(nPlayer, 5000, NULL);
}

// The first frame tells the UI the variant and the drives left. Every 16 frames the UI gets how far the
// ball has gone, and a sound plays while that is still changing.
static void GameMode22_Update(void) {
    s32 nLength;

    if (gbGameMode22ShowIntro) {
        switch (gGameMode22.nVariant) {
        case LONGDRIVE_VARIANT_TOTAL:
            GUI_SendLongDriveVariant(1);
            break;
        case LONGDRIVE_VARIANT_BEST:
            GUI_SendLongDriveVariant(2);
            break;
        }
        GameMode22_ShowDrivesLeft(gCurrentPlayer);
        gbGameMode22ShowIntro = 0;
    }
    if (gGameMode22LengthCheckFrames-- <= 0) {
        nLength = GameAnalysis_GetCurrentBallFlightDistance(gCurrentPlayer);
        GameMsg_Send2Ints(GAMEMSG_DRIVE_LENGTH, 0, nLength);
        if (nLength != 0 && nLength != gGameMode22LastLength) {
            if (!gbGameMode22LengthSoundOn) {
                Gaud_LongDriveUi_Play(LONGDRIVEUI_TRACK, 1, 0, 1, 0);
                gbGameMode22LengthSoundOn = 1;
            }
        } else if (gbGameMode22LengthSoundOn) {
            Gaud_LongDriveUi_Stop(LONGDRIVEUI_TRACK, 1, 0);
            gbGameMode22LengthSoundOn = 0;
        }
        gGameMode22LastLength = nLength;
        gGameMode22LengthCheckFrames = LONGDRIVE_LENGTH_CHECK_FRAMES;
    }
    if (gGameMode22.nWinner != PLAYER_NONE) {
        gGameMode22.nWinnerFrames--;
    }
}

static void GameMode22_PreShotInit(int nPlayer) {
    GameMode22_OnPreShotInit_Empty();
    GameMode22_ShowDrivesLeft(nPlayer);
    GUI_UpdateLongDriveScore(0, gPlayers[nPlayer].nDriveScore, 0, 0, 0, 0, 0, 0.0f);
}

static u8 GameMode22_GoToPlayoff(u8 predict) {
    return 0;
}

// Who drives next: player 0 first, and then each player in turn but player ignore.
static s32 GameMode22_GetHonors(int ignore) {
    u8 bNobodyDrove = 1;
    s32 nNext;
    s32 i;

    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (PLAYER(i)->nDrivesTaken != 0) {
            bNobodyDrove = 0;
        }
    }
    if (bNobodyDrove) {
        return 0;
    }
    nNext = gCurrentPlayer;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        nNext++;
        if (nNext >= gSession.nNumPlayers) {
            nNext = 0;
        }
        if (nNext != ignore) {
            return nNext;
        }
    }
    return PLAYER_NONE;
}

// The hole is over when the winner has been shown for long enough.
static u8 GameMode22_HoleFinished(int PlayerID, u8 predict) {
    s32 bFinished = 0;

    if (GameMode22_GameFinished(predict) && gGameMode22.nWinnerFrames < 0) {
        bFinished = 1;
    }
    return bFinished;
}

static u8 GameMode22_GameFinished(u8 predict) {
    return GameMode22_GetWinner(NULL);
}

static void GameMode22_BallOOB(int nPlayer) {
    GameMode22_ScoreShot(nPlayer);
}

// The ball goes back on the tee for the next drive.
static void GameMode22_EndGolferTurn(int nPlayer) {
    Physics_InitBall(&gPlayers[nPlayer].ball,
                     &gPlayers[nPlayer].ball.pTerrainData->tee[gSession.nTeeSet[nPlayer]].x, nPlayer);
}

// Once every player has taken the same number of drives, and at least the contest's, the highest score
// wins. A tie plays on, and where only the best drive counts everybody starts again from 0.
static void GameMode22_DecideWinner(void) {
    s32 nDrives;
    s32 nTaken;
    s32* pScore;
    Player* pPlayer;
    s32 nPlayers;
    PlayerNumber_t i;
    s32 nWinner = PLAYER_NONE;
    s32 nBest = (s32)0x80000000;
    u8 bTie = 0;

    nDrives = gGameMode22.nDrives;
    nTaken = gPlayers[0].nDrivesTaken;
    nPlayers = gSession.nNumPlayers;
    for (i = 0; i < nPlayers; i++) {
        pPlayer = PLAYER(i);
        if (pPlayer->nDrivesTaken < nDrives) {
            return;
        }
        if (nTaken != pPlayer->nDrivesTaken) {
            return;
        }
        pScore = &pPlayer->nDriveScore;
        if (*pScore >= nBest) {
            bTie = 0;
            if (nBest == *pScore && nWinner != PLAYER_NONE) {
                bTie = 1;
            }
            nWinner = i;
            nBest = *(s32*)pScore;  // fake match: the cast makes the score load again
        }
    }
    // fake match: leaves nWinner as it is, but keeps pPlayer in a register through the loop
    nWinner = (s32)((u64)(s64)nWinner | ((u64)(u32)pPlayer << 32));
    gGameMode22.nWinner = nWinner;
    gGameMode22.bDecided = 1;
    if (bTie) {
        gGameMode22.nWinner = PLAYER_NONE;
        gGameMode22.bDecided = 0;
        if (gGameMode22.nVariant == LONGDRIVE_VARIANT_BEST) {
            for (i = 0; i < nPlayers; i++) {
                PLAYER(i)->nDriveScore = 0;
            }
        }
    }
}

static s32 GameMode22_GetLieGroup(int nLie) {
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

// A drive is over, in bounds or not. Its points (LongDriveKind) are added to the player's score, which never
// falls below 0; a fair drive of 400 yards or more earns 100 extra. Where only the best drive counts, the
// score is the longest fair drive instead. The commentary has a line for a win, and otherwise may say
// something about the drive.
static void GameMode22_ScoreShot(int nPlayer) {
    s32 nPoints;
    s32 nKind;
    Player* pPlayer = &gPlayers[nPlayer];
    s32 nLength;
    u8 bFair = 0;
    s32 nNumLines;
    u16 aLines[LONGDRIVE_MAX_LINES];
    s32 nScore;

    nNumLines = 0;
    pPlayer->nDrivesTaken++;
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
        switch (GameMode22_GetLieGroup(pPlayer->ball.lie)) {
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

    // The longest drive so far. Beating an earlier one adds lines, and more when it was another player's.
    if (nPoints > 0) {
        if (nLength > gGameMode22.fLongestDrive) {
            if (gGameMode22.fLongestDrive != 0.0f) {
                if (nPlayer != gGameMode22.nLongestDriver && gGameMode22.nLongestDriver != PLAYER_NONE) {
                    GameMsg_Send2Ints(GAMEMSG_LONGEST_DRIVE, nLength, nPlayer);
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
            gGameMode22.nLongestDriver = nPlayer;
            gGameMode22.fLongestDrive = nLength;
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

    // The score is the best drive: a longer one adds the difference.
    if (gGameMode22.nVariant == LONGDRIVE_VARIANT_BEST) {
        nPoints = 0;
        if (bFair && pPlayer->nDriveScore < nLength) {
            nPoints = nLength - pPlayer->nDriveScore;
        }
    }
    pPlayer->nDriveScore += nPoints;
    nScore = pPlayer->nDriveScore;
    pPlayer->nDriveScore = (nScore <= 0) ? 0 : nScore;
    GUI_UpdateLongDriveScore(0, gPlayers[nPlayer].nDriveScore, nLength, nKind, 0, 0, nPoints, 0.0f);

    if (!gbGameMode22Reached1200[nPlayer] && gPlayers[nPlayer].nDriveScore >= 1200) {
        Gaud_LongDriveUi_Play(LONGDRIVEUI_TRACK, 0, 2, 0, 0);
        gbGameMode22Reached1200[nPlayer] = 1;
    }
    if (!gbGameMode22Reached800[nPlayer] && gPlayers[nPlayer].nDriveScore >= 800) {
        Gaud_LongDriveUi_Play(LONGDRIVEUI_TRACK, 0, 3, 0, 0);
        gbGameMode22Reached800[nPlayer] = 1;
    }
    if (!gbGameMode22Reached400[nPlayer] && gPlayers[nPlayer].nDriveScore >= 400) {
        Gaud_LongDriveUi_Play(LONGDRIVEUI_TRACK, 0, 4, 0, 0);
        gbGameMode22Reached400[nPlayer] = 1;
    }

    if (bFair && nLength > pPlayer->nBestDrive) {
        pPlayer->nBestDrive = nLength;
        LLMath_CopyVec(pPlayer->ball.location, pPlayer->vUnreadBestDrivePos);
        if (gPlayers[nPlayer].nBestDrive > gPlayers[1 - nPlayer].nBestDrive) {
            GameMsg_Send2Ints(GAMEMSG_LONGEST_DRIVE, nLength, nPlayer);
            Gaud_LongDriveUi_Play(LONGDRIVEUI_TRACK, 0, 0, 0, 0);
        }
    }

    GameMode22_DecideWinner();
    // Players 0 and 1 have a winning line each, said only if one of the two took the last drive.
    if (gGameMode22.nWinner != PLAYER_NONE) {
        nNumLines = 0;
        if (nPlayer > 1) {
            if (nPlayer == gGameMode22.nWinner) {
                GameMode26_StartComment(2, COMMENT_PLAY_NEXT);
            } else {
                GameMode26_StartComment(1, COMMENT_PLAY_NEXT);
            }
        } else if (gGameMode22.nWinner == 0) {
            GameMode26_StartComment(3, COMMENT_PLAY_NEXT);
        } else if (gGameMode22.nWinner == 1) {
            GameMode26_StartComment(4, COMMENT_PLAY_NEXT);
        } else {
            GameMode26_StartComment(1, COMMENT_PLAY_NEXT);
        }
    }
    if (nNumLines > 0 && gGameMode22.nWinner == PLAYER_NONE) {
        GameMode26_StartComment(aLines[Misc_RandFunc(RANDOM_PRESENTATION) % nNumLines], COMMENT_PLAY_NEXT);
    }
}

static void GameMode22_LoadHole(void) {
    GameMode22_ClearPlayerStats();
}

static void GameMode22_RestartHole(void) {
    GameMode22_ClearPlayerStats();
    gGameMode22.nWinner = PLAYER_NONE;
    gGameMode22.bDecided = 0;
}

// Every player starts again with no drives and no points, and the UI is told.
static void GameMode22_ClearPlayerStats(void) {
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
    gCurrentPlayer = PLAYER_NONE;
    GameMode22_AfterClearStats_Empty();
}

static void GameMode22_AfterClearStats_Empty(void) {
}

static void GameMode22_OnPreShotInit_Empty(void) {
}

void GameMode22_SetNumDrives(s32 nDrives) {
    gGameMode22.nDrives = nDrives;
}

void GameMode22_SetVariant(s32 nVariant) {
    gGameMode22.nVariant = nVariant;
}

s32 GameMode22_GetVariant(void) {
    return gGameMode22.nVariant;
}

// Whether somebody has won; *pnWinner, when given, gets who (PLAYER_NONE: nobody yet).
static u8 GameMode22_GetWinner(s32* pnWinner) {
    if (pnWinner != NULL) {
        *pnWinner = gGameMode22.nWinner;
    }
    return gGameMode22.bDecided;
}

u8 GameMode22_IsActive(void) {
    return GM_GetModeType() == GM_LongDrive_mode;
}

u8 GameMode22_IsShowingWinner(void) {
    if (gGameMode22.nWinner != PLAYER_NONE && gGameMode22.nWinnerFrames > 0) {
        return 1;
    }
    return 0;
}

// The UI shows how many drives the current player has left.
static void GameMode22_ShowDrivesLeft(int nPlayer) {
    sprintf(gszGameMode22DrivesLeftText, "%d", gGameMode22.nDrives - gPlayers[gCurrentPlayer].nDrivesTaken);
    GUI_SendLongDriveText(gszGameMode22DrivesLeftText);
}

// Which of the long-drive records (aLongDriveRecords) are those of hole nHole: holes 3 to 7 have their own,
// and any other gets hole 6's.
s32 GameMode22_GetHoleRecordIndex(s32 nHole) {
    switch (nHole) {
    case 6:
        return 0;
    case 7:
        return 1;
    case 5:
        return 2;
    case 3:
        return 3;
    case 4:
        return 4;
    default:
        return 0;
    }
}
