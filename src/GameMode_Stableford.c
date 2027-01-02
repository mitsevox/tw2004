// GameMode_Stableford.c: game mode 18, modified Stableford. Each hole scores points by strokes
// against par: 8 for an albatross or better, down to -3 for a double bogey or worse. A player who can
// do no better than double bogey is done with the hole and is scored one.

#include "golfer.h"
#include "game.h"
#include "game/save.h"
#include "game/earnings.h"

// The points from 3 under par to 2 over.
s8  stablefordPointTable[6] = {8, 5, 2, 0, -1, -3};

static u8   GameModeStableford_PlayerDoneHole(int plr);
static void GameModeStableford_SetupNextGolfer(void);
static s32  GameModeStableford_GetHonors(int ignore);
static u8   GameModeStableford_HoleFinished(int PlayerID, u8 predict);
static u8   GameModeStableford_GameFinished(u8 bPredict);
static u8   GameModeStableford_GoToPlayoff(u8 predict);
static void GameModeStableford_EndHole(void);
static void GameModeStableford_EndGame(void);

// Stableford's setup.
void GameModeStableford_Init(void) {
    gpGame->pfnInit = GameModeStableford_Init;
    gpGame->pfnSetupNextGolfer = GameModeStableford_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeStableford_GetHonors;
    gpGame->pfnHoleFinished = GameModeStableford_HoleFinished;
    gpGame->pfnGameFinished = GameModeStableford_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeStableford_GoToPlayoff;
    gpGame->pfnEndHole = GameModeStableford_EndHole;
    gpGame->pfnEndGame = GameModeStableford_EndGame;
    gpGame->bAIConcedes = 1;
    gpGame->nScoringType = GM_SCORING_STABLEFORD;
    gpGame->nMulligans = GM_MULLIGANS_ONE_PER_NINE;
    gpGame->nMaxGolfers = 4;
    gpGame->nMinGolfers = 1;
    gpGame->nCurrentRound = 0;
    GM_SetCurrentHole(0);
    gSession.nSplitScreen = 0;
}

// A player is done with the hole once holed out, or after par + 1 strokes: the next one could only
// make a double bogey, which scores no better than giving up. Nothing in the game ever cuts a player.
static u8 GameModeStableford_PlayerDoneHole(int plr) {
    if (!PLR_HoledOut(plr) && !gPlayers[plr].playercut &&
        gPlayers[plr].strokes[GM_GetCurrentHoleIndex()] < GM_GetCurrentHolePar() + 1) {
        return 0;
    }
    return 1;
}

// The next turn: the player with the honor gets ready and the others wait. With nSplitScreen 1
// every player gets ready at once.
static void GameModeStableford_SetupNextGolfer(void) {
    int i;
    if (gSession.nSplitScreen == 1) {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            GOLFERSTATE_Set(GS_PRE_SHOT, i);
        }
    } else {
        gCurrentPlayer = gpGame->pfnGetHonors(PLAYER_NONE);
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (i == gCurrentPlayer) {
                GOLFERSTATE_Set(GS_PRE_SHOT, i);
            } else {
                GOLFERSTATE_Set(GS_WAIT, i);
            }
        }
    }
}

// Who plays next, never the player ignore (PLAYER_NONE leaves nobody out); PLAYER_NONE when there is
// nobody. While anyone is on the tee, the fewest strokes (not the most points) on the last hole
// played go first, and a tie keeps the order of the hole before. After that it is the player farthest
// from the pin, those off the green before those on it. A player who is done with the hole does not
// play.
static s32 GameModeStableford_GetHonors(int ignore) {
    s32 currentTeeHonors[4] = {0, 1, 2, 3};
    s32 nextTeeHonors[4];
    int slot;
    int j;
    int i;
    int k;
    s32 lowest;
    s32 score;
    s32 highest;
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
                if (gPlayers[(u32)i].strokes[j] < lowest) {
                    lowest = gPlayers[(u32)i].strokes[j];
                }
                if (gPlayers[(u32)i].strokes[j] > highest) {
                    highest = gPlayers[(u32)i].strokes[j];
                }
            }
            slot = 0;
            for (score = lowest; score <= highest; score++) {
                for (k = 0; k < gNumPlayersSetUp; k++) {
                    GM_AddPlayerIfScore(nextTeeHonors, &slot, currentTeeHonors[k], j, score);
                }
            }
            for (i = 0; i < gNumPlayersSetUp; i++) {
                currentTeeHonors[i] = nextTeeHonors[i];
            }
        }
    }
    for (j = 0; j < gNumPlayersSetUp; j++) {
        if (ignore != currentTeeHonors[j] && PLR_OnTee(currentTeeHonors[j]) &&
            !GameModeStableford_PlayerDoneHole(currentTeeHonors[j])) {
            return currentTeeHonors[j];
        }
    }
    furthest = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != ignore && !GameModeStableford_PlayerDoneHole(i)) {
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
        if (i != ignore && PLAYER(i)->ball.lie != LIE_GREEN_e && !GameModeStableford_PlayerDoneHole(i)) {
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
            if (i != ignore && !GameModeStableford_PlayerDoneHole(i)) {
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

// The hole is over when every player is done with it.
static u8 GameModeStableford_HoleFinished(int PlayerID, u8 predict) {
    int i;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (!GameModeStableford_PlayerDoneHole(i)) {
            return 0;
        }
    }
    return 1;
}

// The round is over when no selected hole is left after the current one.
static u8 GameModeStableford_GameFinished(u8 bPredict) {
    int i;
    for (i = GM_GetCurrentHoleIndex() + 1; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            return 0;
        }
    }
    return 1;
}

// Stableford has no playoff: a tie stands.
static u8 GameModeStableford_GoToPlayoff(u8 predict) {
    return 0;
}

// Scores the hole: a player who did not hole out gets a double bogey, and every player gets the
// points for their score.
static void GameModeStableford_EndHole(void) {
    int currHole;
    s32 par;
    int i;
    int delta;
    currHole = GM_GetCurrentHoleIndex();
    par = GM_GetCurrentHolePar();
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (!PLR_HoledOut(i)) {
            gPlayers[(u32)i].strokes[currHole] = par + 2;
        }
        delta = gPlayers[(u32)i].strokes[currHole] - par;
        delta = (delta < RELATIVESCORE_ALBATROSS) ? RELATIVESCORE_ALBATROSS
                : ((delta > RELATIVESCORE_DOUBLE_BOGEY) ? RELATIVESCORE_DOUBLE_BOGEY : delta);
        gPlayers[(u32)i].modepoints[currHole] = stablefordPointTable[delta - RELATIVESCORE_ALBATROSS];
    }
}

// Pays humans after a full round, outside a Play Now challenge, by stroke play's rule: a lower score
// than a CPU golfer's wins. The scores here are Stableford points, so it is a human with fewer points
// who wins, though more points is better. The prize is that of the best-rated CPU golfer with more
// points: a base amount plus so much for each point between them, up to 5. Only a human with an active
// profile wins, and however many do, one game is counted as won. The money is paid only when the
// round allows no mulligans.
static void GameModeStableford_EndGame(void) {
    int i;
    int j;
    int highest;
    int playerscore;
    int cpuscore;
    int rank;
    int totalearned;
    int nPointsBehind;
    int baseearned;
    int userID;
    u8 bFirstWinner = 1;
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
                                nPointsBehind = cpuscore - playerscore;
                            }
                        }
                    }
                }
                if (highest > -1) {
                    if (nPointsBehind > EARNINGS_MAX_MARGIN) {
                        nPointsBehind = EARNINGS_MAX_MARGIN;
                    }
                    baseearned = gEarningsTable.aStrokePrize[highest].nBase;
                    userID = PLAYER(i)->PlayerID;
                    totalearned = baseearned +
                                  gEarningsTable.aStrokePrize[highest].nPerStroke * nPointsBehind;
                    if (gpSaveData[userID].bActive) {
                        if (bFirstWinner) {
                            EASBio_IncrementGamesWon(1);
                            bFirstWinner = 0;
                        }
                        if (baseearned) {
                            GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_STABLEFORD, baseearned,
                                                    userID);
                        }
                        GM_Earnings_AwardMoney(i, totalearned, NULL);
                    }
                }
            }
        }
    }
}
