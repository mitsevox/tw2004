// GameMode_FourBall.c: game mode 20, two-against-two match play where each team counts its better ball
// on every hole. Team 0 is players 0 and 1, team 1 players 2 and 3; a team's holes won are kept on its
// first player (0 or 2).

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/earnings.h"

static u8   GameModeFourBall_TeamDone(int teamNum);
static u8   GameModeFourBall_TeamConceded(int teamNum);
static int  GameModeFourBall_TeamBestPossibleScore(int teamNum);
static int  GameModeFourBall_TeamMatchWins(int teamNum);
static void GameModeFourBall_SetupNextGolfer(void);
static s32  GameModeFourBall_GetHonors(int ignore);
static int  GameModeFourBall_GetPlayerTeam(int plr);
static u8   GameModeFourBall_HoleFinished(int PlayerID, u8 predict);
static u8   GameModeFourBall_GameFinished(u8 predict);
static u8   GameModeFourBall_GoToPlayoff(u8 predict);
static void GameModeFourBall_EndHole(void);
static void GameModeFourBall_EndGame(void);

// Four-ball's setup: it always takes four golfers.
void GameModeFourBall_Init(void) {
    gpGame->pfnInit = GameModeFourBall_Init;
    gpGame->pfnSetupNextGolfer = GameModeFourBall_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeFourBall_GetHonors;
    gpGame->pfnHoleFinished = GameModeFourBall_HoleFinished;
    gpGame->pfnGameFinished = GameModeFourBall_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeFourBall_GoToPlayoff;
    gpGame->pfnEndHole = GameModeFourBall_EndHole;
    gpGame->pfnEndGame = GameModeFourBall_EndGame;
    gpGame->bAIConcedes = 1;
    gpGame->nScoringType = GM_SCORING_HOLES_WON;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMaxGolfers = 4;
    gpGame->nMinGolfers = 4;
    gpGame->nCurrentRound = 0;
    gSession.nSplitScreen = 0;
}

// A team is done with the hole once one partner has holed out and the other, whose next stroke is the
// earliest that could drop, can no longer beat that score.
static u8 GameModeFourBall_TeamDone(int teamNum) {
    int currHole = GM_GetCurrentHoleIndex();
    int plr1;
    int bDone;
    int plr2;
    plr1 = 2;
    if (teamNum == 0) {
        plr1 = 0;
    }
    plr2 = 3;
    if (teamNum == 0) {
        plr2 = 1;
    }
    bDone = 0;
    if ((PLR_HoledOut(plr1) &&
         gPlayers[plr1].strokes[currHole] <= gPlayers[plr2].strokes[currHole] + 1) ||
        (PLR_HoledOut(plr2) &&
         gPlayers[plr2].strokes[currHole] <= gPlayers[plr1].strokes[currHole] + 1)) {
        bDone = 1;
    }
    return bDone;
}

// Whether both partners are in the conceded state at once. They never are: a golfer who concedes goes
// on to wait as the turn ends, before the partner can concede too.
static u8 GameModeFourBall_TeamConceded(int teamNum) {
    int currHole = GM_GetCurrentHoleIndex();
    int bConceded;
    int plr2;
    int plr1;
    plr1 = 2;
    if (teamNum == 0) {
        plr1 = 0;
    }
    plr2 = 3;
    if (teamNum == 0) {
        plr2 = 1;
    }
    bConceded = 0;
    if (PLR_HoledOut(plr1) && !PLR_HoledOutNotConceded(plr1) &&
        PLR_HoledOut(plr2) && !PLR_HoledOutNotConceded(plr2)) {
        bConceded = 1;
    }
    return bConceded;
}

// The team's first player.
static inline int GameModeFourBall_GetFirstPlayer(int teamNum) {
    return teamNum == 0 ? PLR_1_e : PLR_3_e;
}

// The team's second player.
static inline int GameModeFourBall_GetSecondPlayer(int teamNum) {
    return teamNum == 0 ? PLR_2_e : PLR_4_e;
}

// The best score the team can still make on the hole: the lower of its two balls, one more stroke
// counted for each still in play. Anything over 9 counts as 9.
static int GameModeFourBall_TeamBestPossibleScore(int teamNum) {
    int currHole = GM_GetCurrentHoleIndex();
    int plr1 = GameModeFourBall_GetFirstPlayer(teamNum);
    int plr2 = GameModeFourBall_GetSecondPlayer(teamNum);
    int minScore;
    int nBest;
    minScore = MIN(9, gPlayers[plr1].strokes[currHole] + 1);
    nBest = MIN(minScore, gPlayers[plr2].strokes[currHole] + 1);
    if (PLR_HoledOut(plr1)) {
        nBest = MIN(nBest, gPlayers[plr1].strokes[currHole]);
    }
    if (PLR_HoledOut(plr2)) {
        nBest = MIN(nBest, gPlayers[plr2].strokes[currHole]);
    }
    return nBest;
}

// The holes the team has won.
static int GameModeFourBall_TeamMatchWins(int teamNum) {
    int currHole = GM_GetCurrentHoleIndex();
    int plr1;
    plr1 = 2;
    if (teamNum == 0) {
        plr1 = 0;
    }
    return gPlayers[plr1].matchwins;
}

// The next turn: the player with the honor gets ready and the others wait.
static void GameModeFourBall_SetupNextGolfer(void) {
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

// Who plays next, never the player ignore (PLAYER_NONE leaves nobody out); PLAYER_NONE when there is
// nobody. On the tee both players of the team that won the latest hole not halved go first, the partner
// with the lower score on the last hole played leading; the other pair keeps the order it had. After
// that it is the player farthest from the pin, those off the green before those on it. Teams that are
// done with the hole do not play.
static s32 GameModeFourBall_GetHonors(int ignore) {
    PlayerNumber_t currentTeeHonors[4] = {PLR_1_e, PLR_2_e, PLR_3_e, PLR_4_e};
    int nextTeamTeeFirstHonors;
    PlayerNumber_t swap;
    int i;
    int j;
    TGD_TerrainInfo* pTerrainGameData;
    int nPinSet;
    f32 farthestDist;
    int furthest;
    int k;
    int currentTeamTeeFirstHonors;
    f32 x;
    f32 y;
    f32 dist;
    currentTeamTeeFirstHonors = 0;
    for (k = 0; k < GM_GetCurrentHoleIndex(); k++) {
        if (gpGame->bHoleSelected[k]) {
            if (gPlayers[0].modepoints[k] != 0) {
                nextTeamTeeFirstHonors = 0;
            } else if (gPlayers[2].modepoints[k] != 0) {
                nextTeamTeeFirstHonors = 1;
            } else {
                nextTeamTeeFirstHonors = currentTeamTeeFirstHonors;
            }
            if (nextTeamTeeFirstHonors != currentTeamTeeFirstHonors) {
                currentTeamTeeFirstHonors = nextTeamTeeFirstHonors;
                swap = currentTeeHonors[0];
                currentTeeHonors[0] = currentTeeHonors[2];
                currentTeeHonors[2] = swap;
                swap = currentTeeHonors[1];
                currentTeeHonors[1] = currentTeeHonors[3];
                currentTeeHonors[3] = swap;
            }
            if (gPlayers[currentTeeHonors[1]].strokes[k] < gPlayers[currentTeeHonors[0]].strokes[k]) {
                swap = currentTeeHonors[0];
                currentTeeHonors[0] = currentTeeHonors[1];
                currentTeeHonors[1] = swap;
            }
        }
    }
    for (j = 0; j < gNumPlayersSetUp; j++) {
        if (ignore != currentTeeHonors[j] && PLR_OnTee(currentTeeHonors[j]) &&
            !GameModeFourBall_TeamDone(GameModeFourBall_GetPlayerTeam(currentTeeHonors[j]))) {
            return currentTeeHonors[j];
        }
    }
    pTerrainGameData = Ter_GetTGD();
    nPinSet = Game_CurrentPinSet();
    farthestDist = 0.0f;
    furthest = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != ignore && !PLR_HoledOut(i) &&
            !GameModeFourBall_TeamDone(GameModeFourBall_GetPlayerTeam(i)) &&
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
            if (i != ignore && !PLR_HoledOut(i) &&
                !GameModeFourBall_TeamDone(GameModeFourBall_GetPlayerTeam(i))) {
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

// The player's team, 0 or 1.
static int GameModeFourBall_GetPlayerTeam(int plr) {
    return plr / 2;
}

// The hole is over when both teams are done with it, or when one is and the other can no longer change
// anything: it cannot halve the hole, or it can only halve it while the team that is done leads by as
// many holes as are left, this one included. While gbTestingHoleEnd is set, PlayerID's own team being
// done is not enough by itself.
static u8 GameModeFourBall_HoleFinished(int PlayerID, u8 predict) {
    int holecount;
    int i;
    if (GameModeFourBall_TeamDone(0) && GameModeFourBall_TeamDone(1)) {
        return 1;
    }
    if (GameModeFourBall_TeamConceded(0) || GameModeFourBall_TeamConceded(1)) {
        return 1;
    }
    if (GameModeFourBall_TeamDone(0) && (!gbTestingHoleEnd || !(PlayerID == 0 || PlayerID == 1))) {
        if (GameModeFourBall_TeamBestPossibleScore(0) < GameModeFourBall_TeamBestPossibleScore(1)) {
            return 1;
        }
    }
    if (GameModeFourBall_TeamDone(1) && (!gbTestingHoleEnd || !(PlayerID == 2 || PlayerID == 3))) {
        if (GameModeFourBall_TeamBestPossibleScore(1) < GameModeFourBall_TeamBestPossibleScore(0)) {
            return 1;
        }
    }
    holecount = 0;
    for (i = GM_GetCurrentHoleIndex(); i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            holecount++;
        }
    }
    if (GameModeFourBall_TeamDone(0) && (!gbTestingHoleEnd || !(PlayerID == 0 || PlayerID == 1))) {
        if (holecount + GameModeFourBall_TeamMatchWins(1) == GameModeFourBall_TeamMatchWins(0)) {
            if (GameModeFourBall_TeamBestPossibleScore(0) <= GameModeFourBall_TeamBestPossibleScore(1)) {
                return 1;
            }
        }
    }
    if (GameModeFourBall_TeamDone(1) && (!gbTestingHoleEnd || !(PlayerID == 2 || PlayerID == 3))) {
        if (holecount + GameModeFourBall_TeamMatchWins(0) == GameModeFourBall_TeamMatchWins(1)) {
            if (GameModeFourBall_TeamBestPossibleScore(1) <= GameModeFourBall_TeamBestPossibleScore(0)) {
                return 1;
            }
        }
    }
    return 0;
}

// The match is over once a team leads by more holes than are left, or, after the last hole, unless it
// is tied and goes to a playoff. The playoff is over once a team wins a hole; after a halved one,
// unless predict only asks, another hole is picked.
static u8 GameModeFourBall_GameFinished(u8 predict) {
    int holecount;
    int j;
    int i;
    if (gpGame->bInPlayoff) {
        if (GameModeFourBall_TeamMatchWins(0) != GameModeFourBall_TeamMatchWins(1)) {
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
            return !GameModeFourBall_GoToPlayoff(predict);
        }
        if (holecount + GameModeFourBall_TeamMatchWins(0) < GameModeFourBall_TeamMatchWins(1) ||
            holecount + GameModeFourBall_TeamMatchWins(1) < GameModeFourBall_TeamMatchWins(0)) {
            return 1;
        }
    }
    return 0;
}

// Starts a sudden-death playoff if the match is tied after its last hole, and returns whether there
// is one; predict 1 only asks.
static u8 GameModeFourBall_GoToPlayoff(u8 predict) {
    int j;
    int i;
    for (j = GM_GetCurrentHoleIndex() + 1; j < 18; j++) {
        if (gpGame->bHoleSelected[j]) {
            return 0;
        }
    }
    if (GameModeFourBall_TeamMatchWins(0) == GameModeFourBall_TeamMatchWins(1)) {
        if (predict) {
            return 1;
        }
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

// Scores the hole: the team with the lower better ball wins it, and a tie halves it. In this mode
// modepoints marks a hole won.
static void GameModeFourBall_EndHole(void) {
    int winTeam = -1;
    int currHole = GM_GetCurrentHoleIndex();
    if (GameModeFourBall_TeamConceded(0)) {
        winTeam = 1;
    } else if (GameModeFourBall_TeamConceded(1)) {
        winTeam = 0;
    } else if (GameModeFourBall_TeamDone(0) &&
               GameModeFourBall_TeamBestPossibleScore(0) < GameModeFourBall_TeamBestPossibleScore(1)) {
        winTeam = 0;
    } else if (GameModeFourBall_TeamDone(1) &&
               GameModeFourBall_TeamBestPossibleScore(1) < GameModeFourBall_TeamBestPossibleScore(0)) {
        winTeam = 1;
    }
    switch (winTeam) {
    case 0:
        gPlayers[0].modepoints[currHole] = 1;
        gPlayers[0].matchwins++;
        return;
    case 1:
        gPlayers[2].modepoints[currHole] = 1;
        gPlayers[2].matchwins++;
        return;
    }
}

// Pays the winners of a full round, outside a Play Now challenge, when both are human: each with an
// active profile is paid for beating two CPU golfers, in a round without mulligans, the average of their
// prizes, a base amount plus so much for each hole of the margin, up to 5.
static void GameModeFourBall_EndGame(void) {
    int baseearned;
    int loser;
    int pointsAhead;
    int plr1;
    int winner;
    int plr;
    int totalearned;
    int i;
    if (GM_FullRoundOfGolf()) {
        switch (PlayNow_IsChallengeRunning()) {
        case 0:
            break;
        default:
            return;
        }
        if (GameModeFourBall_TeamMatchWins(0) > GameModeFourBall_TeamMatchWins(1)) {
            winner = 0;
            loser = 1;
            pointsAhead = gPlayers[0].matchwins - gPlayers[2].matchwins;
        } else {
            winner = 1;
            loser = 0;
            pointsAhead = gPlayers[2].matchwins - gPlayers[0].matchwins;
        }
        totalearned = GM_Earnings_GetStrokeWinningsTeam(winner, loser, pointsAhead, &baseearned);
        if (PLR_IsHumanTeam(winner)) {
            plr1 = 2;
            if (winner == 0) {
                plr1 = 0;
            }
            for (i = 0, plr = plr1; i < 2; i++, plr++) {
                if (gpSaveData[PLAYER(plr)->PlayerID].bActive && totalearned) {
                    GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_MATCH_PLAY, baseearned,
                                            PLAYER(plr)->PlayerID);
                    GM_Earnings_AwardMoney(plr, totalearned, NULL);
                    PLAYER(plr)->money.matchPlayMoneyThisCourse += totalearned;
                }
            }
        }
    }
}
