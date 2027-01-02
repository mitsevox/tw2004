// GameMode_Stroke.c: game mode 0, stroke play for up to four players. The lowest score on the last
// hole played has the honor, the farthest from the pin plays next, and a human who beats CPU
// golfers can win the best one's prize. Several other modes reuse its callbacks.

#include "golfer.h"
#include "game.h"
#include "game/save.h"
#include "game/earnings.h"

static void GameModeStroke_EndGame(void);

// Stroke play's setup. It leaves pfnEndHole at its empty default: nothing happens at the end of a
// hole.
void GameModeStroke_Init(void) {
    gpGame->pfnInit = GameModeStroke_Init;
    gpGame->pfnSetupNextGolfer = GameModeStroke_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeStroke_GetHonors;
    gpGame->pfnHoleFinished = GameModeStroke_HoleFinished;
    gpGame->pfnGameFinished = GameModeStroke_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeStroke_GoToPlayoff;
    gpGame->pfnEndGame = GameModeStroke_EndGame;
    gpGame->nScoringType = GM_SCORING_STROKES;
    gpGame->nMulligans = GM_MULLIGANS_ONE_PER_NINE;
    gpGame->nMaxGolfers = 4;
    gpGame->nMinGolfers = 1;
    gpGame->nCurrentRound = 0;
    GM_SetCurrentHole(0);
    gSession.nSplitScreen = 0;
}

// The next turn: the player with the honor gets ready and the others wait. With nSplitScreen 1
// every player gets ready at once.
void GameModeStroke_SetupNextGolfer(void) {
    int i;
    if (gSession.nSplitScreen == 1) {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            GOLFERSTATE_Set(GS_PRE_SHOT, i);
        }
        return;
    }
    gCurrentPlayer = gpGame->pfnGetHonors(PLAYER_NONE);
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i == gCurrentPlayer) {
            GOLFERSTATE_Set(GS_PRE_SHOT, i);
        } else {
            GOLFERSTATE_Set(GS_WAIT, i);
        }
    }
}

// Who plays next, never the player ignore (PLAYER_NONE leaves nobody out); PLAYER_NONE when there is
// nobody. While anyone is on the tee, the lowest score on the last hole played goes first, and a tie
// keeps the order of the hole before. After that it is the player farthest from the pin, those off
// the green before those on it.
s32 GameModeStroke_GetHonors(int ignore) {
    s32 currentTeeHonors[4] = {0, 1, 2, 3};
    s32 nextTeeHonors[4];
    int j;
    int i;
    int lowest;
    int highest;
    int score;
    int slot;
    TGD_TerrainInfo* pTerrainGameData;
    int nPinSet;
    f32 farthestDist;
    int furthest;
    f32 x;
    f32 y;
    f32 dist;
    for (j = 0; j < GM_GetCurrentHoleIndex(); j++) {
        if (gpGame->bHoleSelected[j]) {
            lowest = gPlayers[0].strokes[j];
            highest = lowest;
            for (i = 0; i < gNumPlayersSetUp; i++) {
                score = gPlayers[(u32)i].strokes[j];
                if (score < lowest) {
                    lowest = score;
                }
                if (score > highest) {
                    highest = score;
                }
            }
            slot = 0;
            for (score = lowest; score <= highest; score++) {
                for (i = 0; i < gNumPlayersSetUp; i++) {
                    GM_AddPlayerIfScore(nextTeeHonors, &slot, currentTeeHonors[i], j, score);
                }
            }
            for (i = 0; i < gNumPlayersSetUp; i++) {
                currentTeeHonors[i] = nextTeeHonors[i];
            }
        }
    }
    for (j = 0; j < gNumPlayersSetUp; j++) {
        if (ignore != currentTeeHonors[j] && PLR_OnTee(currentTeeHonors[j]) &&
            !gPlayers[currentTeeHonors[j]].playercut) {
            return currentTeeHonors[j];
        }
    }
    furthest = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != ignore && !PLR_HoledOut(i) && !PLAYER(i)->playercut) {
            furthest = i;
            break;
        }
    }
    if (ignore == PLAYER_NONE && furthest == PLAYER_NONE) {
        return PLAYER_NONE;
    }
    pTerrainGameData = Ter_GetTGD();
    nPinSet = Game_CurrentPinSet();
    farthestDist = 0.0f;
    furthest = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != ignore && !PLR_HoledOut(i) && !PLAYER(i)->playercut &&
            PLAYER(i)->ball.lie != LIE_GREEN_e) {
            x = PLAYER(i)->ball.location[0] - pTerrainGameData->pin[nPinSet].x;
            y = PLAYER(i)->ball.location[2] - pTerrainGameData->pin[nPinSet].z;
            dist = Math_Sqrt(x * x + y * y);
            if (dist > farthestDist) {
                farthestDist = dist;
                furthest = i;
            }
        }
    }
    if (furthest == PLAYER_NONE) {
        farthestDist = 0.0f;
        furthest = PLAYER_NONE;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (i != ignore && !PLR_HoledOut(i) && !PLAYER(i)->playercut) {
                x = PLAYER(i)->ball.location[0] - pTerrainGameData->pin[nPinSet].x;
                y = PLAYER(i)->ball.location[2] - pTerrainGameData->pin[nPinSet].z;
                dist = Math_Sqrt(x * x + y * y);
                if (dist > farthestDist) {
                    farthestDist = dist;
                    furthest = i;
                }
            }
        }
    }
    if (furthest == ignore) {
        return PLAYER_NONE;
    }
    return furthest;
}

// The hole is over once everyone has holed out; nothing in the game ever cuts a player (playercut).
u8 GameModeStroke_HoleFinished(int PlayerID, u8 predict) {
    int i;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (!PLR_HoledOut(i) && !PLAYER(i)->playercut) {
            return 0;
        }
    }
    return 1;
}

// The round is over when no selected hole is left after the current one.
u8 GameModeStroke_GameFinished(u8 predict) {
    int i;
    for (i = GM_GetCurrentHoleIndex() + 1; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            return 0;
        }
    }
    return 1;
}

// Stroke play has no playoff: a tie stands.
u8 GameModeStroke_GoToPlayoff(u8 predict) {
    return 0;
}

// Pays the winners of a full round, outside a Play Now challenge. Each human with an active profile
// who beat at least one CPU golfer wins the prize of the best-rated one beaten: a base amount plus
// so much for each stroke of the margin, up to 5. The win counts and its message shows the base
// amount either way, but the money is paid only when the round allows no mulligans. However many
// humans win, one game is counted as won.
static void GameModeStroke_EndGame(void) {
    int i;
    int j;
    int playerscore;
    int cpuscore;
    int rank;
    int highest;
    int strokesAhead;
    int totalearned;
    int baseearned;
    int userID;
    u8 bFirstWinner;
    bFirstWinner = 1;
    if (GM_FullRoundOfGolf()) {
        switch (PlayNow_IsChallengeRunning()) {
        case 0:
            break;
        default:
            return;
        }
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (!PLR_IsAIPlayer(i)) {
                highest = -1;
                playerscore = GM_GetPlayerRoundScore(i);
                for (j = 0; j < gNumPlayersSetUp; j++) {
                    if (i != j && PLR_IsAIPlayer(j)) {
                        cpuscore = GM_GetPlayerRoundScore(j);
                        if (playerscore < cpuscore) {
                            rank = GM_Earnings_RateGolfer(j);
                            if (rank > highest) {
                                highest = rank;
                                strokesAhead = cpuscore - playerscore;
                            }
                        }
                    }
                }
                if (highest > -1) {
                    if (strokesAhead > EARNINGS_MAX_MARGIN) {
                        strokesAhead = EARNINGS_MAX_MARGIN;
                    }
                    baseearned = gEarningsTable.aStrokePrize[highest].nBase;
                    totalearned = baseearned + gEarningsTable.aStrokePrize[highest].nPerStroke * strokesAhead;
                    userID = PLAYER(i)->PlayerID;
                    if (gpSaveData[userID].bActive) {
                        if (bFirstWinner) {
                            EASBio_IncrementGamesWon(1);
                            bFirstWinner = 0;
                        }
                        if (baseearned) {
                            GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_STROKE_PLAY, baseearned,
                                                    userID);
                        }
                        GM_Earnings_AwardMoney(i, totalearned, NULL);
                    }
                }
            }
        }
    }
}
