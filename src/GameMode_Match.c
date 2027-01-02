// GameMode_Match.c: game mode 1, one-against-one match play. A hole goes to the player who holes out
// in fewer strokes; the match ends once one player leads by more holes than are left, and a playoff
// settles a tie. The ladder's matches, Battle and the real-time events reuse most of its callbacks.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/earnings.h"

s32 gMatchPlayoffHonors = PLAYER_NONE;  // who has the honor on the playoff's tees

static int  GameModeMatch_GetTeeHonors(int ignore);
static void GameModeMatch_EndGame(void);

// Match play's setup.
void GameModeMatch_Init(void) {
    gpGame->pfnInit = GameModeMatch_Init;
    gpGame->pfnSetupNextGolfer = GameModeMatch_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeMatch_GetHonors;
    gpGame->pfnHoleFinished = GameModeMatch_HoleFinished;
    gpGame->pfnGameFinished = GameModeMatch_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeMatch_GoToPlayoff;
    gpGame->pfnEndHole = GameModeMatch_EndHole;
    gpGame->pfnEndGame = GameModeMatch_EndGame;
    gpGame->bAIConcedes = 1;
    gpGame->nScoringType = GM_SCORING_HOLES_WON;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMaxGolfers = 2;
    gpGame->nMinGolfers = 2;
    gpGame->nCurrentRound = 0;
    gMatchPlayoffHonors = PLAYER_NONE;
    gSession.nSplitScreen = 0;
}

// The next turn: the player with the honor gets ready and the other waits.
void GameModeMatch_SetupNextGolfer(void) {
    int i;
    gCurrentPlayer = gpGame->pfnGetHonors(PLAYER_NONE);
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i == gCurrentPlayer) {
            GOLFERSTATE_Set(GS_PRE_SHOT, i);
        } else {
            GOLFERSTATE_Set(GS_WAIT, i);
        }
    }
}

// Who has the honor on the tee, leaving out the player ignore (PLAYER_NONE leaves nobody out). In
// the playoff it stays with whoever had it when the playoff began. Otherwise it is the winner of the
// latest hole somebody won, or the first player while every hole has been halved.
static int GameModeMatch_GetTeeHonors(int ignore) {
    int j;
    int i;
    if (gpGame->bInPlayoff && ignore != gMatchPlayoffHonors) {
        return gMatchPlayoffHonors;
    }
    for (j = GM_GetCurrentHoleIndex() - 1; j >= 0; j--) {
        if (gpGame->bHoleSelected[j]) {
            for (i = 0; i < gNumPlayersSetUp; i++) {
                if (i != ignore && gPlayers[(u32)i].modepoints[j] != 0) {
                    return i;
                }
            }
        }
    }
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != ignore) {
            return i;
        }
    }
    return PLAYER_NONE;
}

// Who plays next, never the player ignore (PLAYER_NONE leaves nobody out); PLAYER_NONE when there is
// nobody. The player with the tee honor goes first; after that it is the player farthest from the
// pin, one off the green before one on it.
s32 GameModeMatch_GetHonors(int ignore) {
    int i;
    TGD_TerrainInfo* pTerrainGameData;
    int nPinSet;
    f32 farthestDist;
    int furthest;
    f32 x;
    f32 y;
    f32 dist;
    int teePlayer;
    teePlayer = GameModeMatch_GetTeeHonors(ignore);
    if (teePlayer != PLAYER_NONE && PLR_OnTee(teePlayer)) {
        return teePlayer;
    }
    furthest = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != ignore && !PLR_HoledOut(i)) {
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
        if (i != ignore && !PLR_HoledOut(i) && PLAYER(i)->ball.lie != LIE_GREEN_e) {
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
            if (i != ignore && !PLR_HoledOut(i)) {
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

// The hole is over when both players have holed out, or when one has and the other's next stroke can
// no longer change anything: it cannot halve the hole, or it can only halve it while the holed
// player leads by as many holes as are left, this one included. Unless predict only asks, the other
// is then given the stroke they did not play. While gbTestingHoleEnd is set, PlayerID holing out is
// not enough by itself.
u8 GameModeMatch_HoleFinished(int PlayerID, u8 predict) {
    int holecount;
    int i;
    if (PLR_HoledOut(0) && PLR_HoledOut(1)) {
        return 1;
    }
    if (PLR_HoledOut(0) && (!gbTestingHoleEnd || PlayerID != 0)) {
        if (gPlayers[0].strokes[GM_GetCurrentHoleIndex()] <= gPlayers[1].strokes[GM_GetCurrentHoleIndex()]) {
            if (!predict) {
                gPlayers[1].strokes[GM_GetCurrentHoleIndex()]++;
            }
            return 1;
        }
    }
    if (PLR_HoledOut(1) && (!gbTestingHoleEnd || PlayerID != 1)) {
        if (gPlayers[1].strokes[GM_GetCurrentHoleIndex()] <= gPlayers[0].strokes[GM_GetCurrentHoleIndex()]) {
            if (!predict) {
                gPlayers[0].strokes[GM_GetCurrentHoleIndex()]++;
            }
            return 1;
        }
    }
    holecount = 0;
    for (i = GM_GetCurrentHoleIndex(); i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            holecount++;
        }
    }
    if (PLR_HoledOut(0) && (!gbTestingHoleEnd || PlayerID != 0) &&
        gPlayers[0].matchwins == gPlayers[1].matchwins + holecount) {
        if (gPlayers[0].strokes[GM_GetCurrentHoleIndex()] <= gPlayers[1].strokes[GM_GetCurrentHoleIndex()]
            + 1) {
            if (!predict) {
                gPlayers[1].strokes[GM_GetCurrentHoleIndex()]++;
            }
            return 1;
        }
    }
    if (PLR_HoledOut(1) && (!gbTestingHoleEnd || PlayerID != 1) &&
        gPlayers[1].matchwins == gPlayers[0].matchwins + holecount) {
        if (gPlayers[1].strokes[GM_GetCurrentHoleIndex()] <= gPlayers[0].strokes[GM_GetCurrentHoleIndex()]
            + 1) {
            if (!predict) {
                gPlayers[0].strokes[GM_GetCurrentHoleIndex()]++;
            }
            return 1;
        }
    }
    return 0;
}

// The match is over once a player leads by more holes than are left, or, after the last hole, unless
// it is tied and goes to a playoff. The playoff is over once somebody wins a hole; after a halved
// one, unless predict only asks, another hole is picked.
u8 GameModeMatch_GameFinished(u8 predict) {
    int holecount;
    int j;
    int i;
    if (gpGame->bInPlayoff) {
        if (gPlayers[0].matchwins != gPlayers[1].matchwins) {
            return 1;
        }
        if (!predict) {
            gpGame->nPlayoffHoles++;
            GM_Pick_PlayOffHole();
            // Every player's round starts again; the holes won stay, and stay level.
            for (i = 0; i < gNumPlayersSetUp; i++) {
                for (j = 0; j < 18; j++) {
                    gPlayers[i].strokes[j] = 0;
                    gPlayers[i].putts[j] = 0;
                    gPlayers[i].modepoints[j] = 0;
                    gPlayers[i].skinwin[j] = 0;
                    gPlayers[i].timetaken[j] = 0;
                    gPlayers[i].gir[j] = 0;
                    gPlayers[i].fairways[j] = 0;
                }
                gPlayers[i].playoffrelscore = 0;
                gPlayers[i].longestdrive = 0;
                gPlayers[i].longestputt = 0;
                gPlayers[i].roundEventFlag = 0;
            }
            GUI_GolfersTiedUIMessage();
        }
    } else {
        holecount = 0;
        for (j = GM_GetCurrentHoleIndex() + 1; j < 18; j++) {
            if (gpGame->bHoleSelected[j]) {
                holecount++;
            }
        }
        if (holecount == 0) {
            return !GameModeMatch_GoToPlayoff(predict);
        }
        if (gPlayers[1].matchwins + holecount < gPlayers[0].matchwins ||
            gPlayers[0].matchwins + holecount < gPlayers[1].matchwins) {
            return 1;
        }
    }
    return 0;
}

// Starts a sudden-death playoff if the match is tied after its last hole, and returns whether there
// is one; predict 1 only asks.
u8 GameModeMatch_GoToPlayoff(u8 predict) {
    int j;
    int i;
    for (j = GM_GetCurrentHoleIndex() + 1; j < 18; j++) {
        if (gpGame->bHoleSelected[j]) {
            return 0;
        }
    }
    if (gPlayers[0].matchwins == gPlayers[1].matchwins) {
        if (predict) {
            return 1;
        }
        // The honor is worked out as on the next tee, so that the hole just played counts.
        gpGame->nCurHole++;
        gMatchPlayoffHonors = GameModeMatch_GetTeeHonors(PLAYER_NONE);
        gpGame->nCurHole--;
        gpGame->bPlayoffFullRound = 1;
        for (j = 0; j < 18; j++) {
            if (!gpGame->bHoleSelected[j]) {
                gpGame->bPlayoffFullRound = 0;
            }
        }
        GM_Pick_PlayOffHole();
        // Every player's round starts again; the holes won stay, and stay level.
        for (i = 0; i < gNumPlayersSetUp; i++) {
            for (j = 0; j < 18; j++) {
                PLAYER(i)->strokes[j] = 0;
                PLAYER(i)->putts[j] = 0;
                PLAYER(i)->modepoints[j] = 0;
                PLAYER(i)->skinwin[j] = 0;
                PLAYER(i)->timetaken[j] = 0;
                PLAYER(i)->gir[j] = 0;
                PLAYER(i)->fairways[j] = 0;
            }
            PLAYER(i)->playoffrelscore = 0;
            PLAYER(i)->longestdrive = 0;
            PLAYER(i)->longestputt = 0;
            PLAYER(i)->roundEventFlag = 0;
        }
        gpGame->bInPlayoff = 1;
        gpGame->nPlayoffHoles++;
        GUI_GolfersTiedUIMessage();
        return 1;
    }
    return 0;
}

// Scores the hole: the player who holed out in fewer strokes wins it, and a tie halves it. In this
// mode modepoints marks a hole won.
void GameModeMatch_EndHole(void) {
    if (PLR_HoledOut(0) &&
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] < gPlayers[1].strokes[GM_GetCurrentHoleIndex()]) {
        gPlayers[0].modepoints[GM_GetCurrentHoleIndex()] = 1;
        gPlayers[0].matchwins++;
    }
    if (PLR_HoledOut(1) &&
        gPlayers[1].strokes[GM_GetCurrentHoleIndex()] < gPlayers[0].strokes[GM_GetCurrentHoleIndex()]) {
        gPlayers[1].modepoints[GM_GetCurrentHoleIndex()] = 1;
        gPlayers[1].matchwins++;
    }
}

// Pays the winner of a full round, outside a Play Now challenge. A human winner with an active
// profile has a game counted as won and, for beating a CPU golfer, gets that golfer's prize: a base
// amount plus so much for each hole of the margin, up to 5.
static void GameModeMatch_EndGame(void) {
    int baseearned;
    int winner;
    int loser;
    int pointsAhead;
    int totalearned;
    int userID;
    if (GM_FullRoundOfGolf()) {
        switch (PlayNow_IsChallengeRunning()) {
        case 0:
            break;
        default:
            return;
        }
        if (gPlayers[0].matchwins > gPlayers[1].matchwins) {
            pointsAhead = gPlayers[0].matchwins - gPlayers[1].matchwins;
            winner = 0;
            loser = 1;
        } else {
            pointsAhead = gPlayers[1].matchwins - gPlayers[0].matchwins;
            winner = 1;
            loser = 0;
        }
        totalearned = GM_Earnings_GetStrokeWinnings(winner, loser, pointsAhead, &baseearned);
        if (!PLR_IsAIPlayer(winner)) {
            userID = gPlayers[winner].PlayerID;
            if (gpSaveData[userID].bActive) {
                EASBio_SetCurrentGameWon(1);
                if (totalearned) {
                    GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_MATCH_PLAY, baseearned, userID);
                    GM_Earnings_AwardMoney(winner, totalearned, NULL);
                    gPlayers[winner].money.matchPlayMoneyThisCourse += baseearned;
                    gPlayers[winner].money.marginBonusMoneyThisCourse
                            = gPlayers[winner].money.totalMoneyThisCourse - baseearned;
                }
            }
        }
    }
}
