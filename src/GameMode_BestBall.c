// GameMode_BestBall.c: game mode 19, two-against-two stroke play where each team counts its better
// ball on every hole. Team 0 is players 0 and 1, team 1 players 2 and 3. A human team that beats a
// CPU team over a full round is paid.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/earnings.h"

static u8   GameModeBestBall_TeamDone(int teamNum);
static int  GameModeBestBall_GetPartner(int plr);
static void GameModeBestBall_SetupNextGolfer(void);
static s32  GameModeBestBall_GetHonors(int ignore);
static int  GameModeBestBall_GetPlayerTeam(int nPlayer);
static u8   GameModeBestBall_HoleFinished(int PlayerID, u8 predict);
static u8   GameModeBestBall_GameFinished(u8 predict);
static u8   GameModeBestBall_GoToPlayoff(u8 predict);
static void GameModeBestBall_EndHole(void);
static void GameModeBestBall_EndGame(void);

// Best ball's setup.
void GameModeBestBall_Init(void) {
    gpGame->pfnInit = GameModeBestBall_Init;
    gpGame->pfnSetupNextGolfer = GameModeBestBall_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeBestBall_GetHonors;
    gpGame->pfnHoleFinished = GameModeBestBall_HoleFinished;
    gpGame->pfnGameFinished = GameModeBestBall_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeBestBall_GoToPlayoff;
    gpGame->pfnEndHole = GameModeBestBall_EndHole;
    gpGame->pfnEndGame = GameModeBestBall_EndGame;
    gpGame->nScoringType = GM_SCORING_STROKES;
    gpGame->nMulligans = GM_MULLIGANS_ONE_PER_NINE;
    gpGame->nMaxGolfers = 4;
    gpGame->nMinGolfers = 4;
    gpGame->nCurrentRound = 0;
    GM_SetCurrentHole(0);
    gSession.nSplitScreen = 0;
}

// A team is done with the hole once one partner has holed out and the other, whose next stroke is
// the earliest that could drop, can no longer beat that score.
static u8 GameModeBestBall_TeamDone(int teamNum) {
    int currHole = Game_CurHoleIndex();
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
    if ((Player_IsHoled(plr1) &&
         gPlayers[plr1].nStrokes[currHole] <= gPlayers[plr2].nStrokes[currHole] + 1) ||
        (Player_IsHoled(plr2) &&
         gPlayers[plr2].nStrokes[currHole] <= gPlayers[plr1].nStrokes[currHole] + 1)) {
        bDone = 1;
    }
    return bDone;
}

// The player's partner; PLAYER_NONE for a number that is not one of the four players.
static int GameModeBestBall_GetPartner(int plr) {
    switch (plr) {
    case 0:
        return 1;
    case 1:
        return 0;
    case 2:
        return 3;
    case 3:
        return 2;
    default:
        return PLAYER_NONE;
    }
}

// The next turn: the player with the honor gets ready and the others wait. With nSplitScreen 1
// every player gets ready at once.
static void GameModeBestBall_SetupNextGolfer(void) {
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
// nobody. While anyone is on the tee, both players of the team that won the latest hole not tied go
// first, and within a team the partner with the lower score on the last hole played. After that it is
// the player farthest from the pin, those off the green before those on it. Players who were cut and
// teams that are done with the hole do not play.
static s32 GameModeBestBall_GetHonors(int ignore) {
    s32 currentTeeHonors[4] = {0, 1, 2, 3};
    s32* pTeeHonors;    // fake match: the within-team compares read currentTeeHonors through a pointer
    int team0Score;
    int team1Score;
    int nextTeamTeeFirstHonors;
    int swap;
    int i;
    TGD_TerrainInfo* pTerrainGameData;
    int nPinSet;
    f32 farthestDist;
    int furthest;
    int j;
    int currentTeamTeeFirstHonors;
    f32 x;
    f32 y;
    f32 dist;
    currentTeamTeeFirstHonors = 0;
    pTeeHonors = currentTeeHonors;
    for (j = 0; j < Game_CurHoleIndex(); j++) {
        if (gpGame->bHoleSelected[j]) {
            team0Score = gPlayers[1].nStrokes[j];
            if (gPlayers[0].nStrokes[j] <= team0Score) {
                team0Score = gPlayers[0].nStrokes[j];
            }
            team1Score = gPlayers[3].nStrokes[j];
            if (gPlayers[2].nStrokes[j] <= team1Score) {
                team1Score = gPlayers[2].nStrokes[j];
            }
            if (team0Score < team1Score) {
                nextTeamTeeFirstHonors = 0;
            } else if (team1Score < team0Score) {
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
            swap = currentTeeHonors[0];
            if (gPlayers[swap].nStrokes[j] > gPlayers[pTeeHonors[1]].nStrokes[j]) {
                currentTeeHonors[0] = currentTeeHonors[1];
                currentTeeHonors[1] = swap;
            }
            swap = currentTeeHonors[2];
            if (gPlayers[swap].nStrokes[j] > gPlayers[pTeeHonors[3]].nStrokes[j]) {
                currentTeeHonors[2] = currentTeeHonors[3];
                currentTeeHonors[3] = swap;
            }
        }
    }
    for (j = 0; j < gNumPlayersSetUp; j++) {
        if (ignore != currentTeeHonors[j] && Player_OnTee(currentTeeHonors[j]) &&
            !gPlayers[currentTeeHonors[j]].bPlayerCut &&
            !GameModeBestBall_TeamDone(GameModeBestBall_GetPlayerTeam(currentTeeHonors[j]))) {
            return currentTeeHonors[j];
        }
    }
    pTerrainGameData = Ter_GetTGD();
    nPinSet = Game_CurrentPinSet();
    farthestDist = 0.0f;
    furthest = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != ignore && !Player_IsHoled(i) && !PLAYER(i)->bPlayerCut &&
            !GameModeBestBall_TeamDone(GameModeBestBall_GetPlayerTeam(i)) &&
            PLAYER(i)->ball.nLie != LIE_GREEN_e) {
            x = PLAYER(i)->ball.vPos[0] - pTerrainGameData->pin[nPinSet].x;
            y = PLAYER(i)->ball.vPos[2] - pTerrainGameData->pin[nPinSet].z;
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
            if (i != ignore && !Player_IsHoled(i) && !PLAYER(i)->bPlayerCut &&
                !GameModeBestBall_TeamDone(GameModeBestBall_GetPlayerTeam(i))) {
                x = PLAYER(i)->ball.vPos[0] - pTerrainGameData->pin[nPinSet].x;
                y = PLAYER(i)->ball.vPos[2] - pTerrainGameData->pin[nPinSet].z;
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
static int GameModeBestBall_GetPlayerTeam(int nPlayer) {
    return nPlayer / 2;
}

// The hole is over once both teams are done with it.
static u8 GameModeBestBall_HoleFinished(int PlayerID, u8 predict) {
    int bDone = 0;
    if (GameModeBestBall_TeamDone(0) && GameModeBestBall_TeamDone(1)) {
        bDone = 1;
    }
    return bDone;
}

// The round is over when no selected hole is left after the current one.
static u8 GameModeBestBall_GameFinished(u8 predict) {
    int i;
    for (i = Game_CurHoleIndex() + 1; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            return 0;
        }
    }
    return 1;
}

// Best ball has no playoff: a tie stands.
static u8 GameModeBestBall_GoToPlayoff(u8 predict) {
    return 0;
}

// Scores the hole: on each team the ball that does not count, the worse one or one not holed, gets 9
// strokes. Of two equal balls, or when neither was holed, it is the first player's.
static void GameModeBestBall_EndHole(void) {
    int currHole = Game_CurHoleIndex();
    if (Player_IsHoled(0)) {
        if (Player_IsHoled(1)) {
            if (gPlayers[0].nStrokes[currHole] < gPlayers[1].nStrokes[currHole]) {
                gPlayers[1].nStrokes[currHole] = 9;
            } else {
                gPlayers[0].nStrokes[currHole] = 9;
            }
        } else {
            gPlayers[1].nStrokes[currHole] = 9;
        }
    } else {
        gPlayers[0].nStrokes[currHole] = 9;
    }
    if (Player_IsHoled(2)) {
        if (Player_IsHoled(3)) {
            if (gPlayers[2].nStrokes[currHole] < gPlayers[3].nStrokes[currHole]) {
                gPlayers[3].nStrokes[currHole] = 9;
            } else {
                gPlayers[2].nStrokes[currHole] = 9;
            }
        } else {
            gPlayers[3].nStrokes[currHole] = 9;
        }
    } else {
        gPlayers[2].nStrokes[currHole] = 9;
    }
}

// Pays a human team that beat a CPU team over a full round, outside a Play Now challenge. Each
// partner with an active profile wins the average of the two CPU golfers' prizes: a base amount plus
// so much for each stroke of the margin, up to 5. Each partner's round score is already the team's,
// so adding the two counts the margin double.
static void GameModeBestBall_EndGame(void) {
    int i;
    int plr1;
    int baseearned;
    int cpuscore;
    int strokesAhead;
    int rank1;
    int rank2;
    s32 playerscore;
    int plr4;
    int totalearned;
    int plr3;
    int player;
    int userID;
    int loseteam;
    if (GM_FullRoundOfGolf()) {
        switch (PlayNow_IsChallengeRunning()) {
        case 0:
            break;
        default:
            return;
        }
        for (i = 0; i < 2; i++) {
            if (Team_IsAllHuman(i)) {
                if (i == 0) {
                    plr1 = 0;
                    plr3 = 2;
                    loseteam = 1;
                } else {
                    plr1 = 2;
                    plr3 = 0;
                    loseteam = 0;
                }
                if (Team_IsAllCPU(loseteam)) {
                    playerscore = GM_GetPlayerRoundScore(plr1);
                    playerscore += GM_GetPlayerRoundScore(plr1 + 1);
                    cpuscore = GM_GetPlayerRoundScore(plr3);
                    plr4 = plr3 + 1;
                    cpuscore += GM_GetPlayerRoundScore(plr4);
                    if (playerscore < cpuscore) {
                        strokesAhead = cpuscore - playerscore;
                        if (strokesAhead > 5) {
                            strokesAhead = 5;
                        }
                        rank1 = GM_Earnings_RateGolfer(plr3);
                        rank2 = GM_Earnings_RateGolfer(plr4);
                        baseearned = gEarningsTable.aStrokePrize[rank1].nBase;
                        baseearned += gEarningsTable.aStrokePrize[rank2].nBase;
                        totalearned = baseearned +
                                      gEarningsTable.aStrokePrize[rank1].nPerStroke * strokesAhead;
                        totalearned += gEarningsTable.aStrokePrize[rank2].nPerStroke * strokesAhead;
                        playerscore = baseearned / 2;   // fake match: a spent score holds the base prize
                        totalearned /= 2;
                        for (i = 0; i < 2; i++) {
                            player = plr1 + i;
                            userID = PLAYER(player)->nIndex;
                            if (gpSaveData[userID].bActive) {
                                EASBio_SetCurrentGameWon(1);
                                if (playerscore) {
                                    GUI_QueueMessage(0, 0x76, playerscore, userID);
                                }
                                GM_Earnings_AwardMoney(player, totalearned, NULL);
                            }
                        }
                    }
                }
            }
        }
    }
}

// The team's score on a hole: the better of the player's and the partner's strokes.
int GM_BestBallMode_GetTeamHoleScore(int PlayerID, int holeNum) {
    if (gPlayers[PlayerID].nStrokes[holeNum] <=
        gPlayers[GameModeBestBall_GetPartner(PlayerID)].nStrokes[holeNum]) {
        return gPlayers[PlayerID].nStrokes[holeNum];
    }
    return gPlayers[GameModeBestBall_GetPartner(PlayerID)].nStrokes[holeNum];
}

// The team's score against par over the holes before the current one and, with bIncludeCurrentHole,
// the current one too once PlayerID has holed out on it.
int GM_BestBallMode_GetTeamRelativeScore(int PlayerID, u8 bIncludeCurrentHole) {
    int totalpar;
    int totalscore;
    int i;
    int hole;
    totalscore = 0;
    totalpar = 0;
    hole = gpGame->nCurHole;
    if (bIncludeCurrentHole && gPlayers[PlayerID].ball.nLie == LIE_INCUP_e && hole < 18) {
        hole++;
    }
    for (i = 0; i < hole; i++) {
        if (gpGame->bHoleSelected[i]) {
            totalpar += GM_GetHoleIndexPar(i);
            totalscore += GM_BestBallMode_GetTeamHoleScore(PlayerID, i);
        }
    }
    return totalscore - totalpar;
}
