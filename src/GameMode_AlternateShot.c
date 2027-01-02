// GameMode_AlternateShot.c: game mode 21, two-against-two match play where partners take turns
// hitting one ball and tee off on alternate holes. Team 0 is players 0 and 1, team 1 players 2 and
// 3; a team's holes won are kept on its first player (0 or 2).

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/earnings.h"

u8 gAltShotTeamHonors[2] = {0, 0};      // per team: 1 when the second partner (1 or 3) hits next

static u8   GameModeAlternateShot_TeamDone(int teamNum);
static int  GameModeAlternateShot_GetPartner(int player);
static u8   GameModeAlternateShot_PlayerHasTeamHonors(int plr);
static int  GetGamePlayerTeam(int plr);
static int  GameModeAlternateShot_TeamBestPossibleScore(int teamNum);
static int  GameModeAlternateShot_TeamMatchWins(int teamNum);
static void GameModeAlternateShot_SetupNextGolfer(void);
static s32  GameModeAlternateShot_GetHonors(int ignore);
static void GameModeAlternateShot_EndGolferTurn(int PlayerID);
static u8   GameModeAlternateShot_HoleFinished(int PlayerID, u8 predict);
static u8   GameModeAlternateShot_GameFinished(u8 predict);
static u8   GameModeAlternateShot_GoToPlayoff(u8 predict);
static void GameModeAlternateShot_EndHole(void);
static void GameModeAlternateShot_EndGame(void);

// Alternate shot's setup: it always takes four golfers.
void GameModeAlternateShot_Init(void) {
    gpGame->pfnInit = GameModeAlternateShot_Init;
    gpGame->pfnSetupNextGolfer = GameModeAlternateShot_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeAlternateShot_GetHonors;
    gpGame->pfnEndGolferTurn = GameModeAlternateShot_EndGolferTurn;
    gpGame->pfnHoleFinished = GameModeAlternateShot_HoleFinished;
    gpGame->pfnGameFinished = GameModeAlternateShot_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeAlternateShot_GoToPlayoff;
    gpGame->pfnEndHole = GameModeAlternateShot_EndHole;
    gpGame->pfnEndGame = GameModeAlternateShot_EndGame;
    gpGame->bGimmesAllowed = 0;
    gpGame->nScoringType = GM_SCORING_HOLES_WON;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMaxGolfers = 4;
    gpGame->nMinGolfers = 4;
    gpGame->nCurrentRound = 0;
    gSession.nSplitScreen = 0;
}

// A team is done with the hole once either partner has holed out: they share one ball.
static u8 GameModeAlternateShot_TeamDone(int teamNum) {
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
    if (PLR_HoledOut(plr1) || PLR_HoledOut(plr2)) {
        bDone = 1;
    }
    return bDone;
}

// The player's partner; PLAYER_NONE for a number that is not one of the four players.
static int GameModeAlternateShot_GetPartner(int player) {
    switch (player) {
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

// Whether it is this player's turn to hit the team's ball.
static u8 GameModeAlternateShot_PlayerHasTeamHonors(int plr) {
    int odd = (plr == 1 || plr == 3) ? 1 : 0;
    return odd == gAltShotTeamHonors[GetGamePlayerTeam(plr)];
}

// The player's team, 0 or 1.
static int GetGamePlayerTeam(int plr) {
    return plr / 2;
}

// The best score the team can still make on the hole: its strokes once holed out, one more while the
// ball is in play. Anything over 9 counts as 9.
static int GameModeAlternateShot_TeamBestPossibleScore(int teamNum) {
    int currHole = GM_GetCurrentHoleIndex();
    int plr1;
    int minScore;
    plr1 = 2;
    if (teamNum == 0) {
        plr1 = 0;
    }
    minScore = MIN(9, gPlayers[plr1].strokes[currHole] + 1);
    if (PLR_HoledOut(plr1)) {
        minScore = MIN(minScore, gPlayers[plr1].strokes[currHole]);
    }
    return minScore;
}

// The holes the team has won.
static int GameModeAlternateShot_TeamMatchWins(int teamNum) {
    int currHole = GM_GetCurrentHoleIndex();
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
    return gPlayers[plr1].matchwins + gPlayers[plr2].matchwins;
}

// The next turn: the player with the honor gets ready and the others wait.
static void GameModeAlternateShot_SetupNextGolfer(void) {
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
// nobody. Only the partner whose turn it is plays, on a team that has not holed out. On the tee the
// team that won the latest hole not halved goes first; after that it is the team farthest from the
// pin, one off the green before one on it.
static s32 GameModeAlternateShot_GetHonors(int ignore) {
    PlayerNumber_t currentTeeHonors[4] = {PLR_1_e, PLR_2_e, PLR_3_e, PLR_4_e};
    int furthest;
    TGD_TerrainInfo* pTerrainGameData;
    int nextTeamTeeFirstHonors;
    PlayerNumber_t swap;
    int i;
    int j;
    int nPinSet;
    f32 farthestDist;
    int currentTeamTeeFirstHonors;
    f32 x;
    f32 y;
    f32 dist;
    currentTeamTeeFirstHonors = 0;
    for (j = 0; j < GM_GetCurrentHoleIndex(); j++) {
        if (gpGame->bHoleSelected[j]) {
            int team0Score = gPlayers[0].modepoints[j] + gPlayers[1].modepoints[j];
            int team1Score = gPlayers[2].modepoints[j] + gPlayers[3].modepoints[j];
            if (team0Score > team1Score) {
                nextTeamTeeFirstHonors = 0;
            } else if (team1Score > team0Score) {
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
        }
    }
    for (j = 0; j < gNumPlayersSetUp; j++) {
        if (ignore != currentTeeHonors[j] && PLR_OnTee(currentTeeHonors[j]) &&
            GameModeAlternateShot_PlayerHasTeamHonors(currentTeeHonors[j]) &&
            !GameModeAlternateShot_TeamDone(GetGamePlayerTeam(currentTeeHonors[j]))) {
            return currentTeeHonors[j];
        }
    }
    pTerrainGameData = Ter_GetTGD();
    nPinSet = Game_CurrentPinSet();
    farthestDist = 0.0f;
    furthest = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != ignore && !PLR_HoledOut(i) && GameModeAlternateShot_PlayerHasTeamHonors(i) &&
            !GameModeAlternateShot_TeamDone(GetGamePlayerTeam(i)) && PLAYER(i)->ball.lie != LIE_GREEN_e) {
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
            if (i != ignore && !PLR_HoledOut(i) && GameModeAlternateShot_PlayerHasTeamHonors(i) &&
                !GameModeAlternateShot_TeamDone(GetGamePlayerTeam(i))) {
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

// The partner takes over the team's ball where this shot left it, with the strokes so far, and has the
// next turn.
static void GameModeAlternateShot_EndGolferTurn(int PlayerID) {
    int teammate = GameModeAlternateShot_GetPartner(PlayerID);
    int nTeam;
    Mem_cpy(&gPlayers[teammate].ball, &gPlayers[PlayerID].ball, sizeof(PhysicsBall_t));
    gPlayers[teammate].lastShotOB = gPlayers[PlayerID].lastShotOB;
    gPlayers[teammate].ball.playerID = teammate;
    gPlayers[teammate].strokes[GM_GetCurrentHoleIndex()] =
        gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()];
    nTeam = GetGamePlayerTeam(PlayerID);
    gAltShotTeamHonors[nTeam] = 1 - gAltShotTeamHonors[nTeam];
}

// The hole is over when both teams have holed out, or when one has and the other can no longer change
// anything: it cannot halve the hole, or it can only halve it while the holed team leads by as many
// holes as are left, this one included. While gbTestingHoleEnd is set, PlayerID's own team holing out
// is not enough by itself.
static u8 GameModeAlternateShot_HoleFinished(int PlayerID, u8 predict) {
    int holecount;
    int i;
    if (GameModeAlternateShot_TeamDone(0) && GameModeAlternateShot_TeamDone(1)) {
        return 1;
    }
    if (GameModeAlternateShot_TeamDone(0) && (!gbTestingHoleEnd || !(PlayerID == 0 || PlayerID == 1))) {
        if (GameModeAlternateShot_TeamBestPossibleScore(0) < GameModeAlternateShot_TeamBestPossibleScore(1)) {
            return 1;
        }
    }
    if (GameModeAlternateShot_TeamDone(1) && (!gbTestingHoleEnd || !(PlayerID == 2 || PlayerID == 3))) {
        if (GameModeAlternateShot_TeamBestPossibleScore(1) < GameModeAlternateShot_TeamBestPossibleScore(0)) {
            return 1;
        }
    }
    holecount = 0;
    for (i = GM_GetCurrentHoleIndex(); i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            holecount++;
        }
    }
    if (GameModeAlternateShot_TeamDone(0) && (!gbTestingHoleEnd || !(PlayerID == 0 || PlayerID == 1))) {
        if (holecount + GameModeAlternateShot_TeamMatchWins(1) == GameModeAlternateShot_TeamMatchWins(0)) {
            if (GameModeAlternateShot_TeamBestPossibleScore(0) <=
                GameModeAlternateShot_TeamBestPossibleScore(1)) {
                return 1;
            }
        }
    }
    if (GameModeAlternateShot_TeamDone(1) && (!gbTestingHoleEnd || !(PlayerID == 2 || PlayerID == 3))) {
        if (holecount + GameModeAlternateShot_TeamMatchWins(0) == GameModeAlternateShot_TeamMatchWins(1)) {
            if (GameModeAlternateShot_TeamBestPossibleScore(1) <=
                GameModeAlternateShot_TeamBestPossibleScore(0)) {
                return 1;
            }
        }
    }
    return 0;
}

// The match is over once a team leads by more holes than are left, or, after the last hole, unless it
// is tied and goes to a playoff. The playoff is over once a team wins a hole; after a halved one,
// unless predict only asks, another hole is picked.
static u8 GameModeAlternateShot_GameFinished(u8 predict) {
    int holecount;
    int j;
    int i;
    if (gpGame->bInPlayoff) {
        if (GameModeAlternateShot_TeamMatchWins(0) != GameModeAlternateShot_TeamMatchWins(1)) {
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
            return !GameModeAlternateShot_GoToPlayoff(predict);
        }
        if (holecount + GameModeAlternateShot_TeamMatchWins(0) < GameModeAlternateShot_TeamMatchWins(1) ||
            holecount + GameModeAlternateShot_TeamMatchWins(1) < GameModeAlternateShot_TeamMatchWins(0)) {
            return 1;
        }
    }
    return 0;
}

// Starts a sudden-death playoff if the match is tied after its last hole, and returns whether there
// is one; predict 1 only asks.
static u8 GameModeAlternateShot_GoToPlayoff(u8 predict) {
    int j;
    int i;
    for (j = GM_GetCurrentHoleIndex() + 1; j < 18; j++) {
        if (gpGame->bHoleSelected[j]) {
            return 0;
        }
    }
    if (GameModeAlternateShot_TeamMatchWins(0) == GameModeAlternateShot_TeamMatchWins(1)) {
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

// Scores the hole: the team that holed out in fewer strokes wins it, and a tie halves it. In this mode
// modepoints marks a hole won. The next tee shot goes by this hole's place among the 18, whichever of
// them are played: the second partner's after the 1st, 3rd ... 17th, the first partner's after the others.
static void GameModeAlternateShot_EndHole(void) {
    int currHole = GM_GetCurrentHoleIndex();
    if (GameModeAlternateShot_TeamDone(0) &&
        GameModeAlternateShot_TeamBestPossibleScore(0) < GameModeAlternateShot_TeamBestPossibleScore(1)) {
        gPlayers[0].modepoints[currHole] = 1;
        gPlayers[0].matchwins++;
    }
    if (GameModeAlternateShot_TeamDone(1) &&
        GameModeAlternateShot_TeamBestPossibleScore(1) < GameModeAlternateShot_TeamBestPossibleScore(0)) {
        gPlayers[2].modepoints[currHole] = 1;
        gPlayers[2].matchwins++;
    }
    gAltShotTeamHonors[0] = gAltShotTeamHonors[1] = 1 - (currHole & 1);
}

// Pays the winners of a full round, outside a Play Now challenge, when both are human. The game counts
// as won if either has an active profile, and each who has one is paid for beating two CPU golfers, in
// a round without mulligans: the average of their prizes, a base amount plus so much for each hole of
// the margin, up to 5.
static void GameModeAlternateShot_EndGame(void) {
    int baseearned;
    int loser;
    int pointsAhead;
    int totalearned;
    int plr1;
    int winner;
    int userID;
    int plr;
    int i;
    if (GM_FullRoundOfGolf()) {
        switch (PlayNow_IsChallengeRunning()) {
        case 0:
            break;
        default:
            return;
        }
        if (GameModeAlternateShot_TeamMatchWins(0) > GameModeAlternateShot_TeamMatchWins(1)) {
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
                userID = PLAYER(plr)->PlayerID;
                if (gpSaveData[userID].bActive) {
                    EASBio_SetCurrentGameWon(1);
                    if (totalearned) {
                        GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_MATCH_PLAY, baseearned, userID);
                        GM_Earnings_AwardMoney(plr, totalearned, NULL);
                        PLAYER(plr)->money.matchPlayMoneyThisCourse += totalearned;
                    }
                }
            }
        }
    }
}
