// GameMode_Battle.c: game mode 25, two-player match play for clubs. The winner of a hole may take a club
// out of the other's bag, or put back one of their own they have lost. A player with at most one club
// left that can be taken loses the match as soon as the other wins a hole.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/earnings.h"

// The clubs that can never be taken.
#define REQUIRED_CLUBS ((1 << CLUB_5IRON_e) | (1 << CLUB_SANDWEDGE_e) | (1 << CLUB_PUTTER_e))

// Each player's bag at the round's start, and how many clubs it held.
u32 gBattleStartBagMask[NUM_PLAYER_SLOTS];
s32 gBattleStartClubCount[NUM_PLAYER_SLOTS];

// The club each player lost after the last hole (CLUB_MAX_e: none).
s32 gBattleClubLostThisHole[NUM_PLAYER_SLOTS] = {
    CLUB_MAX_e, CLUB_MAX_e, CLUB_MAX_e, CLUB_MAX_e, CLUB_MAX_e
};

s32 gBattleHoleWinner = PLAYER_NONE;    // the last hole's winner; PLAYER_NONE when it was halved
u8  gbBattleShowClubAddRemove;  // the last hole's winner gets to pick a club

static void GameModeBattle_Shutdown(void);
static void GameModeBattle_StartGamePostData(void);
static u8   GameModeBattle_GameFinished(u8 predict);
static void GameModeBattle_EndHole(void);
static void GameModeBattle_EndGame(void);
static u8   GameModeBattle_ClubIsRequired(int club);
static void GameModeBattle_SaveClubSetup(void);
static void GameModeBattle_RestoreClubSetup(void);

// Battle golf's callbacks and rules. The order of play, the honors and the playoff are match play's.
void GameModeBattle_Init(void) {
    gpGame->pfnInit = GameModeBattle_Init;
    gpGame->pfnShutdown = GameModeBattle_Shutdown;
    gpGame->pfnSetupNextGolfer = GameModeMatch_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeMatch_GetHonors;
    gpGame->pfnHoleFinished = GameModeMatch_HoleFinished;
    gpGame->pfnGameFinished = GameModeBattle_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeMatch_GoToPlayoff;
    gpGame->pfnEndHole = GameModeBattle_EndHole;
    gpGame->pfnEndGame = GameModeBattle_EndGame;
    gpGame->pfnStartGamePostData = GameModeBattle_StartGamePostData;
    gpGame->bAIConcedes = 1;
    gpGame->nScoringType = GM_SCORING_HOLES_WON;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMaxGolfers = 2;
    gpGame->nMinGolfers = 2;
    gpGame->nCurrentRound = 0;
    gSession.nSplitScreen = 0;
}

// The clubs lost in the match come back when it is over.
static void GameModeBattle_Shutdown(void) {
    GameModeBattle_RestoreClubSetup();
}

static void GameModeBattle_StartGamePostData(void) {
    GameModeBattle_SaveClubSetup();
}

// The usual match-play end, or a player with at most one club left to lose who has just lost a hole.
static u8 GameModeBattle_GameFinished(u8 predict) {
    if (GameModeMatch_GameFinished(predict)) {
        return 1;
    }
    if ((GameModeBattle_NumRemovableClubsLeft(0) <= 1 && gPlayers[1].modepoints[GM_GetCurrentHoleIndex()]
         != 0) ||
        (GameModeBattle_NumRemovableClubsLeft(1) <= 1 && gPlayers[0].modepoints[GM_GetCurrentHoleIndex()]
         != 0)) {
        return 1;
    }
    return 0;
}

// The player who holed out in fewer strokes wins the hole, and gets to pick a club unless that ends the
// match.
static void GameModeBattle_EndHole(void) {
    int i;
    gbBattleShowClubAddRemove = 0;
    gBattleHoleWinner = PLAYER_NONE;
    if (PLR_HoledOut(0) &&
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] < gPlayers[1].strokes[GM_GetCurrentHoleIndex()]) {
        gPlayers[0].modepoints[GM_GetCurrentHoleIndex()] = 1;
        gbBattleShowClubAddRemove = 1;
        gBattleHoleWinner = 0;
        gPlayers[0].matchwins++;
    }
    if (PLR_HoledOut(1) &&
        gPlayers[1].strokes[GM_GetCurrentHoleIndex()] < gPlayers[0].strokes[GM_GetCurrentHoleIndex()]) {
        gPlayers[1].modepoints[GM_GetCurrentHoleIndex()] = 1;
        gbBattleShowClubAddRemove = 1;
        gBattleHoleWinner = 1;
        gPlayers[1].matchwins++;
    }
    if (GameModeBattle_GameFinished(1)) {
        gbBattleShowClubAddRemove = 0;
    }
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gBattleClubLostThisHole[i] = CLUB_MAX_e;
    }
}

// The match is over, after a full round that is not a Play Now challenge. A human with an active profile
// who beats a CPU golfer wins that golfer's prize: a base amount, and more for each hole of the margin,
// up to 5. Beating a human pays nothing. A win over a player with at most one club left to lose, who
// has just lost a hole, counts as a margin of 0.
static void GameModeBattle_EndGame(void) {
    int winner;
    int loser;
    int pointsAhead;
    int totalearned;
    int baseearned;
    int userID;
    if (GM_FullRoundOfGolf()) {
        switch (PlayNow_IsChallengeRunning()) {
        case 0:
            break;
        default:
            return;
        }
        if (GameModeBattle_NumRemovableClubsLeft(0) <= 1 &&
            gPlayers[1].modepoints[GM_GetCurrentHoleIndex()] != 0) {
            winner = 1;
            loser = 0;
            pointsAhead = 0;
        } else if (GameModeBattle_NumRemovableClubsLeft(1) <= 1 &&
                   gPlayers[0].modepoints[GM_GetCurrentHoleIndex()] != 0) {
            winner = 0;
            loser = 1;
            pointsAhead = 0;
        } else if (gPlayers[0].matchwins > gPlayers[1].matchwins) {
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
                    gPlayers[winner].money.matchPlayMoneyThisCourse += totalearned;
                }
            }
        }
    }
}

static u8 GameModeBattle_ClubIsRequired(int club) {
    u8 bRequired = 0;
    if ((1 << club) & REQUIRED_CLUBS) {
        bRequired = 1;
    }
    return bRequired;
}

int GameModeBattle_NumRemovableClubsLeft(int plrID) {
    int i;
    int clubCount = 0;
    for (i = 0; i < CLUB_MAX_e; i++) {
        if (PLR_HasClub(plrID, i) && !GameModeBattle_ClubIsRequired(i)) {
            clubCount++;
        }
    }
    return clubCount;
}

// The winner of the hole takes a club out of player plrID's bag. Returns whether it was taken: a
// required club never is.
u8 GameModeBattle_RemoveClub(int plrID, int club) {
    u8 retval;
    if (GameModeBattle_ClubIsRequired(club)) {
        return 0;
    }
    retval = PLR_RemoveClub(plrID, club);
    gBattleClubLostThisHole[plrID] = club;
    return retval;
}

// The winner of the hole puts back a club they have lost instead.
void GameModeBattle_AddClub(int plrID, int club) {
    PLR_AddClub(plrID, club);
}

static void GameModeBattle_SaveClubSetup(void) {
    int i;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        gBattleStartBagMask[(u32)i] = PLAYER(i)->data.clubAvailable;
        gBattleStartClubCount[(u32)i] = PLR_CountClubs(i);
    }
}

static void GameModeBattle_RestoreClubSetup(void) {
    int i;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        PLAYER(i)->data.clubAvailable = gBattleStartBagMask[(u32)i];
    }
}

s32 GameModeBattle_GetNumberStartingClubs(int plrID) {
    return gBattleStartClubCount[plrID];
}

// Only a club the player started the round with and no longer has can be put back.
u8 GameModeBattle_CanAddClub(int plrID, int club) {
    u32 clubMask = 1 << club;
    u8 retval = 0;
    if (PLR_HasClub(plrID, club)) {
        return 0;
    }
    if (clubMask & gBattleStartBagMask[plrID]) {
        retval = 1;
    }
    return retval;
}

// The club the player lost after the last hole, CLUB_MAX_e for none.
s32 GameModeBattle_GetClubLostOnLastHole(int plrID) {
    return gBattleClubLostThisHole[plrID];
}

u8 GameModeBattle_ShowEndOfHole_ClubAddRemove_UI(void) {
    return gbBattleShowClubAddRemove;
}

// The last hole's winner, PLAYER_NONE when it was halved.
s32 GameModeBattle_GetHoleWinner(void) {
    return gBattleHoleWinner;
}
