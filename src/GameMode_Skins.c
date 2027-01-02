// GameMode_Skins.c: game mode 2, Skins. The lowest score on a hole, if nobody ties it, wins the hole's
// money and all that earlier ties carried over. A last hole that is tied goes to a playoff, one random
// hole at a time. The file ends with three selected-hole helpers that only speed golf (GameMode8.c) calls.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/earnings.h"
#include "game/modes/ladder.h"

s32 gSkinsCarryOver;                    // the money carried over by tied holes
s32 gSkinsNumCarryOver;                 // the skins carried over by tied holes

static void GameModeSkins_StartGamePreData(void);
static void GameModeSkins_SetupNextGolfer(void);
static s32  GameModeSkins_GetHonors(int ignore);
static u8   GameModeSkins_HoleFinished(int PlayerID, u8 predict);
static u8   GameModeSkins_GameFinished(u8 predict);
static u8   GameModeSkins_GoToPlayoff(u8 predict);
static void GameModeSkins_EndHole(void);
static void GameModeSkins_EndGame(void);

// Skins' setup.
void GameModeSkins_Init(void) {
    gpGame->pfnInit = GameModeSkins_Init;
    gpGame->pfnSetupNextGolfer = GameModeSkins_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeSkins_GetHonors;
    gpGame->pfnHoleFinished = GameModeSkins_HoleFinished;
    gpGame->pfnGameFinished = GameModeSkins_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeSkins_GoToPlayoff;
    gpGame->pfnEndHole = GameModeSkins_EndHole;
    gpGame->pfnStartGamePreData = GameModeSkins_StartGamePreData;
    gpGame->pfnEndGame = GameModeSkins_EndGame;
    gpGame->bDefaultScorecard = 0;
    gpGame->bAIConcedes = 1;
    gpGame->nScoringType = GM_SCORING_SKINS;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMaxGolfers = 4;
    gpGame->nMinGolfers = 2;
    gpGame->nCurrentRound = 0;
    gSkinsCarryOver = 0;
    gSkinsNumCarryOver = 0;
    gSession.nSplitScreen = 0;
}

// A new round starts with nothing carried over.
static void GameModeSkins_StartGamePreData(void) {
    gSkinsCarryOver = 0;
    gSkinsNumCarryOver = 0;
}

// The next turn: the player with the honor gets ready and the others wait.
static void GameModeSkins_SetupNextGolfer(void) {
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
// nobody. On the tee those who have won skins go first, the latest winner leading, then the others in
// player order. After that it is the player farthest from the pin, those off the green before those on
// it. Players who can no longer tie the best score holed so far do not play.
static s32 GameModeSkins_GetHonors(int ignore) {
    int i;
    int j;
    TGD_TerrainInfo* pTerrainGameData;
    int nPinSet;
    f32 farthestDist;
    int furthest;
    s32 bestScoreInHole;
    f32 x;
    f32 y;
    f32 dist;
    bestScoreInHole = 999;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLR_HoledOut(i) && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] < bestScoreInHole) {
            bestScoreInHole = PLAYER(i)->strokes[GM_GetCurrentHoleIndex()];
        }
    }
    for (j = GM_GetCurrentHoleIndex() - 1; j >= 0; j--) {
        if (gpGame->bHoleSelected[j]) {
            for (i = 0; i < gNumPlayersSetUp; i++) {
                if (i != ignore && PLR_OnTee(i) && gPlayers[(u32)i].skinwin[j] != 0 &&
                    PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] < bestScoreInHole) {
                    return i;
                }
            }
        }
    }
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != ignore && PLR_OnTee(i) && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] < bestScoreInHole) {
            return i;
        }
    }
    furthest = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != ignore && !PLR_HoledOut(i) &&
            PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] < bestScoreInHole) {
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
        if (i != ignore && !PLR_HoledOut(i) && PLAYER(i)->ball.lie != LIE_GREEN_e &&
            PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] < bestScoreInHole) {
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
                PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] < bestScoreInHole) {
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

// The hole is over once somebody has holed out and nobody still playing can change who wins it: they can
// neither tie a single best score nor beat a tied one.
static u8 GameModeSkins_HoleFinished(int PlayerID, u8 predict) {
    int i;
    int bestscore = PLAYER_NONE;
    int secondbest = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLR_HoledOut(i)) {
            if (bestscore == PLAYER_NONE ||
                bestscore != PLAYER_NONE && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] <
                                            gPlayers[bestscore].strokes[GM_GetCurrentHoleIndex()]) {
                bestscore = i;
            }
            if (bestscore != i &&
                (secondbest == PLAYER_NONE ||
                 secondbest != PLAYER_NONE && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] <
                                               gPlayers[secondbest].strokes[GM_GetCurrentHoleIndex()])) {
                secondbest = i;
            }
        }
    }
    if (bestscore == PLAYER_NONE) {
        return 0;
    }
    if (secondbest == PLAYER_NONE ||
        secondbest != PLAYER_NONE && gPlayers[secondbest].strokes[GM_GetCurrentHoleIndex()] >
                                      gPlayers[bestscore].strokes[GM_GetCurrentHoleIndex()]) {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (!PLR_HoledOut(i) && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] + 1 <=
                                      gPlayers[bestscore].strokes[GM_GetCurrentHoleIndex()]) {
                return 0;
            }
        }
    } else {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (!PLR_HoledOut(i) && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] + 1 <
                                      gPlayers[bestscore].strokes[GM_GetCurrentHoleIndex()]) {
                return 0;
            }
        }
    }
    return 1;
}

// The game is over after the last hole, unless nobody won its skin and it goes to a playoff. The playoff
// is over once a player wins the skins carried over; until then, unless predict only asks, another hole
// is picked.
static u8 GameModeSkins_GameFinished(u8 predict) {
    int holecount;
    int j;
    int i;
    int nHole;
    if (gpGame->bInPlayoff) {
        if (gSkinsNumCarryOver == 0) {
            return 1;
        }
        if (predict) {
            return 0;
        }
        gpGame->nPlayoffHoles++;
        for (j = 0; j < 18; j++) {
            gpGame->bHoleSelected[j] = 0;
        }
        nHole = GM_GetCurrentHoleIndex();
        while (nHole == GM_GetCurrentHoleIndex()) {
            GM_SetCurrentHole(Misc_RandFunc(RANDOM_GAME) % 18);
        }
        gpGame->bHoleSelected[GM_GetCurrentHoleIndex()] = 1;
        // Every player's scores are cleared; the money won (skinwins) stays.
        for (i = 0; i < gNumPlayersSetUp; i++) {
            for (j = 0; j < 18; j++) {
                gPlayers[i].fairways[j] = gPlayers[i].gir[j] = gPlayers[i].timetaken[j] =
                    gPlayers[i].skinwin[j] = gPlayers[i].modepoints[j] = gPlayers[i].putts[j] =
                    gPlayers[i].strokes[j] = 0;
            }
            gPlayers[i].playoffrelscore = 0;
            gPlayers[i].longestdrive = 0;
            gPlayers[i].longestputt = 0;
            gPlayers[i].roundEventFlag = 0;
        }
        GUI_GolfersTiedUIMessage();
    } else {
        holecount = 0;
        for (j = GM_GetCurrentHoleIndex() + 1; j < 18; j++) {
            if (gpGame->bHoleSelected[j]) {
                holecount++;
            }
        }
        if (holecount == 0) {
            return !GameModeSkins_GoToPlayoff(predict);
        }
    }
    return 0;
}

// Starts a playoff if nobody won the last hole's skin, and returns whether there is one; predict 1 only
// asks. Each playoff hole is any of the 18 but the one just played, whether or not the round used it.
static u8 GameModeSkins_GoToPlayoff(u8 predict) {
    int j;
    int i;
    int nHole;
    for (j = GM_GetCurrentHoleIndex() + 1; j < 18; j++) {
        if (gpGame->bHoleSelected[j]) {
            return 0;
        }
    }
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->skinwin[GM_GetCurrentHoleIndex()] != 0) {
            return 0;
        }
    }
    if (predict) {
        return 1;
    }
    gpGame->bPlayoffFullRound = 1;
    for (j = 0; j < 18; j++) {
        if (!gpGame->bHoleSelected[j]) {
            gpGame->bPlayoffFullRound = 0;
        }
    }
    j = 0;
    while (j < 18) {
        gpGame->bHoleSelected[j++] = 0;
    }
    nHole = GM_GetCurrentHoleIndex();
    while (nHole == GM_GetCurrentHoleIndex()) {
        GM_SetCurrentHole(Misc_RandFunc(RANDOM_GAME) % 18);
    }
    gpGame->bHoleSelected[GM_GetCurrentHoleIndex()] = 1;
    // Every player's scores are cleared; the money won (skinwins) stays.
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

// Scores the hole: the lowest score, if nobody ties it, wins all that is at stake. A tie carries the
// hole's money and its skin over; in the playoff it leaves the carry-over as it is. In this mode
// modepoints marks a hole won.
static void GameModeSkins_EndHole(void) {
    int i;
    int bestscore = PLAYER_NONE;
    int secondbest = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLR_HoledOut(i)) {
            if (bestscore == PLAYER_NONE ||
                bestscore != PLAYER_NONE && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] <
                                            gPlayers[bestscore].strokes[GM_GetCurrentHoleIndex()]) {
                bestscore = i;
            }
            if (bestscore != i &&
                (secondbest == PLAYER_NONE ||
                 secondbest != PLAYER_NONE && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] <
                                               gPlayers[secondbest].strokes[GM_GetCurrentHoleIndex()])) {
                secondbest = i;
            }
        }
    }
    if (secondbest != PLAYER_NONE && gPlayers[bestscore].strokes[GM_GetCurrentHoleIndex()] ==
                                      gPlayers[secondbest].strokes[GM_GetCurrentHoleIndex()]) {
        if (!gpGame->bInPlayoff) {
            gSkinsCarryOver += GM_Earnings_GetSkinsHoleValue(GM_GetHighestRatedGolfer(),
                    GM_GetCurrentHoleIndex());
            gSkinsNumCarryOver++;
        }
    } else {
        gPlayers[bestscore].skinwin[GM_GetCurrentHoleIndex()] = GameModeSkins_CurrentHoleValue();
        gPlayers[bestscore].skinwins += gPlayers[bestscore].skinwin[GM_GetCurrentHoleIndex()];
        gPlayers[bestscore].modepoints[GM_GetCurrentHoleIndex()] = 1;
        gPlayers[bestscore].matchwins += GameModeSkins_CurrentHoleNumberSkins();
        gSkinsCarryOver = 0;
        gSkinsNumCarryOver = 0;
    }
}

// Pays each human with an active profile the money of the skins they won, outside a Play Now challenge
// that is not a ladder event. However many humans won skins, one game is counted as won. Player 0 also
// wins a ladder event's prize for more skins money than every other player.
static void GameModeSkins_EndGame(void) {
    int i;
    int userID;
    u8 bFirstWinner = 1;
    s32 bWon;
    if (!PlayNow_IsChallengeRunning() || GameMode4_IsEventRunning()) {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (!PLR_IsAIPlayer(i)) {
                userID = PLAYER(i)->PlayerID;
                if (gpSaveData[userID].bActive) {
                    if (PLAYER(i)->skinwins != 0) {
                        if (bFirstWinner) {
                            EASBio_IncrementGamesWon(1);
                            bFirstWinner = 0;
                        }
                        GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_SKINS, PLAYER(i)->skinwins,
                                                userID);
                    }
                    GM_Earnings_AwardMoney(i, PLAYER(i)->skinwins, NULL);
                    PLAYER(i)->money.skinsMoneyThisCourse += PLAYER(i)->skinwins;
                }
            }
        }
        if (GameMode4_IsEventRunning()) {
            bWon = 1;
            for (i = 1; i < gNumPlayersSetUp; i++) {
                if (gPlayers[0].skinwins <= gPlayers[i].skinwins) {
                    bWon = 0;
                }
            }
            if (bWon) {
                GameMode4_WinSkinsEvent();
            } else {
                GameMode4_WinEvent();
            }
        }
    }
}

// The money at stake: what is carried over and the hole's own value at the best earnings rating
// among the players. While a scorecard is up the hole is the next one, if there is one. In the
// playoff only the carry-over is at stake.
s32 GameModeSkins_CurrentHoleValue(void) {
    int i;
    if (gpGame->bInPlayoff) {
        return gSkinsCarryOver;
    }
    if (GUI_ScoreCardUp()) {
        for (i = GM_GetCurrentHoleIndex() + 1; i < 18; i++) {
            if (gpGame->bHoleSelected[i]) {
                return gSkinsCarryOver + GM_Earnings_GetSkinsHoleValue(GM_GetHighestRatedGolfer(), i);
            }
        }
    }
    i = GM_GetCurrentHoleIndex();
    return gSkinsCarryOver + GM_Earnings_GetSkinsHoleValue(GM_GetHighestRatedGolfer(), i);
}

// Skins at stake on this hole: those carried over, plus one outside the playoff.
s32 GameModeSkins_CurrentHoleNumberSkins(void) {
    if (gpGame->bInPlayoff) {
        return gSkinsNumCarryOver;
    }
    return gSkinsNumCarryOver + 1;
}

// The round's first selected hole, or -1 when none is selected.
s32 SpeedGolf_GetFirstSelectedHole(void) {
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            return i;
        }
    }
    return -1;
}

// The first selected hole after nHole, or -1.
s32 SpeedGolf_GetNextSelectedHole(int nHole) {
    for (nHole = nHole + 1; nHole < 18; nHole++) {
        if (gpGame->bHoleSelected[nHole]) {
            return nHole;
        }
    }
    return -1;
}

// The last selected hole before nHole, or -1.
s32 SpeedGolf_GetPrevSelectedHole(int nHole) {
    for (nHole = nHole - 1; nHole >= 0; nHole--) {
        if (gpGame->bHoleSelected[nHole]) {
            return nHole;
        }
    }
    return -1;
}
