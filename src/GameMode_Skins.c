// GameMode_Skins.c: game mode 2, Skins. The lowest score on a hole, alone, wins its skin: the
// hole's money with everything carried over (skinwin, totalled in skinwins); a tie carries the
// skin over to the next hole. When the last hole's skin is carried over, a sudden-death playoff
// follows on random holes until one is won. Humans are paid their skins at the end; a ladder event
// (LadderedMode.c) played as Skins is won by the most skins money. The file ends with three
// selected-hole helpers that only speed golf (GameMode8.c) calls.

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
static s32  GameModeSkins_GetHonors(int nPlayer);
static u8   GameModeSkins_HoleFinished(int nPlayer, u8 bCheck);
static u8   GameModeSkins_GameFinished(u8 bCheck);
static u8   GameModeSkins_GoToPlayoff(u8 bCheck);
static void GameModeSkins_EndHole(void);
static void GameModeSkins_EndGame(void);

// Mode 2's setup (GM_SetModeType): this file's callbacks, bDefaultScorecard cleared, CPU players
// may concede, no mulligans, no split screen, and nothing carried over.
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

// Mode 2's round start (pfnStartGamePreData): nothing is carried over (money or skins).
static void GameModeSkins_StartGamePreData(void) {
    gSkinsCarryOver = 0;
    gSkinsNumCarryOver = 0;
}

// Mode 2's next turn (pfnSetupNextGolfer, once every golfer waits): the player pfnGetHonors
// picks becomes the player whose turn it is (gCurrentPlayer) and goes to the pre-shot state (1);
// every other player waits (19).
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

// Who plays after nPlayer in Skins (pfnGetHonors; nPlayer PLAYER_NONE leaves nobody out); PLAYER_NONE
// when nobody does. Only a player who can still win the hole (fewer strokes than the best holed
// score) is picked. On the tee: a player who won a skin (skinwin), latest hole first, then anyone
// on the tee; otherwise the player farthest from the pin, off the green first.
static s32 GameModeSkins_GetHonors(int nPlayer) {
    int i;
    int h;
    TGD_TerrainInfo* pCourse;
    int nPinSet;
    f32 fBest;
    int nBest;
    s32 nLow;
    f32 dx;
    f32 dz;
    f32 d;
    nLow = 999;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLR_HoledOut(i) && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] < nLow) {
            nLow = PLAYER(i)->strokes[GM_GetCurrentHoleIndex()];
        }
    }
    for (h = GM_GetCurrentHoleIndex() - 1; h >= 0; h--) {
        if (gpGame->bHoleSelected[h]) {
            for (i = 0; i < gNumPlayersSetUp; i++) {
                if (i != nPlayer && PLR_OnTee(i) && gPlayers[(u32)i].skinwin[h] != 0 &&
                    PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] < nLow) {
                    return i;
                }
            }
        }
    }
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != nPlayer && PLR_OnTee(i) && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] < nLow) {
            return i;
        }
    }
    nBest = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != nPlayer && !PLR_HoledOut(i) && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] < nLow) {
            nBest = i;
            break;
        }
    }
    if (nPlayer == PLAYER_NONE && nBest == PLAYER_NONE) {
        return PLAYER_NONE;
    }
    pCourse = Ter_GetTGD();
    nPinSet = Game_CurrentPinSet();
    fBest = 0.0f;
    nBest = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (i != nPlayer && !PLR_HoledOut(i) && PLAYER(i)->ball.nLie != LIE_GREEN_e &&
            PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] < nLow) {
            dx = PLAYER(i)->ball.vPos[0] - pCourse->pin[nPinSet].x;
            dz = PLAYER(i)->ball.vPos[2] - pCourse->pin[nPinSet].z;
            d = Math_Sqrt(dx * dx + dz * dz);
            if (d > fBest) {
                fBest = d;
                nBest = i;
            }
        }
    }
    if (nBest == PLAYER_NONE) {
        fBest = 0.0f;
        nBest = PLAYER_NONE;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (i != nPlayer && !PLR_HoledOut(i) && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] < nLow) {
                dx = PLAYER(i)->ball.vPos[0] - pCourse->pin[nPinSet].x;
                dz = PLAYER(i)->ball.vPos[2] - pCourse->pin[nPinSet].z;
                d = Math_Sqrt(dx * dx + dz * dz);
                if (d > fBest) {
                    fBest = d;
                    nBest = i;
                }
            }
        }
    }
    if (nBest == nPlayer) {
        return PLAYER_NONE;
    }
    return nBest;
}

// Mode 2's hole-over test (pfnHoleFinished): not before someone has holed out; then the hole is
// over once nobody still playing can tie the best holed score or, when two holed players share it,
// beat it. nPlayer and bCheck are not read.
static u8 GameModeSkins_HoleFinished(int nPlayer, u8 bCheck) {
    int i;
    int nBest = PLAYER_NONE;
    int nSecond = PLAYER_NONE;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLR_HoledOut(i)) {
            if (nBest == PLAYER_NONE ||
                nBest != PLAYER_NONE && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] <
                                            gPlayers[nBest].strokes[GM_GetCurrentHoleIndex()]) {
                nBest = i;
            }
            if (nBest != i &&
                (nSecond == PLAYER_NONE ||
                 nSecond != PLAYER_NONE && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] <
                                               gPlayers[nSecond].strokes[GM_GetCurrentHoleIndex()])) {
                nSecond = i;
            }
        }
    }
    if (nBest == PLAYER_NONE) {
        return 0;
    }
    if (nSecond == PLAYER_NONE ||
        nSecond != PLAYER_NONE && gPlayers[nSecond].strokes[GM_GetCurrentHoleIndex()] >
                                      gPlayers[nBest].strokes[GM_GetCurrentHoleIndex()]) {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (!PLR_HoledOut(i) && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] + 1 <=
                                      gPlayers[nBest].strokes[GM_GetCurrentHoleIndex()]) {
                return 0;
            }
        }
    } else {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (!PLR_HoledOut(i) && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] + 1 <
                                      gPlayers[nBest].strokes[GM_GetCurrentHoleIndex()]) {
                return 0;
            }
        }
    }
    return 1;
}

// Mode 2's game-over test (pfnGameFinished). In the playoff the game is over once no skin is
// carried over; otherwise, unless bCheck only asks, a new random hole (not the current one) becomes
// the only one selected, every player's scores are cleared and the tie message is queued. Outside
// the playoff the game is over after the last selected hole unless GameModeSkins_GoToPlayoff starts
// a playoff.
static u8 GameModeSkins_GameFinished(u8 bCheck) {
    int nLeft;
    int h;
    int i;
    int nHole;
    if (gpGame->bInPlayoff) {
        if (gSkinsNumCarryOver == 0) {
            return 1;
        }
        if (bCheck) {
            return 0;
        }
        gpGame->nPlayoffHoles++;
        for (h = 0; h < 18; h++) {
            gpGame->bHoleSelected[h] = 0;
        }
        nHole = GM_GetCurrentHoleIndex();
        while (nHole == GM_GetCurrentHoleIndex()) {
            GM_SetCurrentHole(Misc_RandFunc(RANDOM_GAME) % 18);
        }
        gpGame->bHoleSelected[GM_GetCurrentHoleIndex()] = 1;
        // Every player's scores are cleared for the new playoff hole.
        for (i = 0; i < gNumPlayersSetUp; i++) {
            for (h = 0; h < 18; h++) {
                // fake match: one chained assignment (stored right to left, so strokes first, as in
                // GameModeSkins_GoToPlayoff) for the original register order
                gPlayers[i].fairways[h] = gPlayers[i].gir[h] = gPlayers[i].timetaken[h]
                        = gPlayers[i].skinwin[h] =
                    gPlayers[i].modepoints[h] = gPlayers[i].putts[h] = gPlayers[i].strokes[h] = 0;
            }
            gPlayers[i].playoffrelscore = 0;
            gPlayers[i].longestdrive = 0;
            gPlayers[i].longestputt = 0;
            gPlayers[i].roundEventFlag = 0;
        }
        GUI_GolfersTiedUIMessage();
    } else {
        nLeft = 0;
        for (h = GM_GetCurrentHoleIndex() + 1; h < 18; h++) {
            if (gpGame->bHoleSelected[h]) {
                nLeft++;
            }
        }
        if (nLeft == 0) {
            return !GameModeSkins_GoToPlayoff(bCheck);
        }
    }
    return 0;
}

// Starts the Skins playoff after the last selected hole when nobody won that hole's skin (it was
// carried over); bCheck 1 only asks. The playoff notes whether the round was all 18 holes, plays
// one random hole (not the current one) at a time, clears every player's scores and queues the tie
// message. Returns 1 when there is a playoff.
static u8 GameModeSkins_GoToPlayoff(u8 bCheck) {
    int h;
    int i;
    int nHole;
    for (h = GM_GetCurrentHoleIndex() + 1; h < 18; h++) {
        if (gpGame->bHoleSelected[h]) {
            return 0;
        }
    }
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLAYER(i)->skinwin[GM_GetCurrentHoleIndex()] != 0) {
            return 0;
        }
    }
    if (bCheck) {
        return 1;
    }
    gpGame->bPlayoffFullRound = 1;
    for (h = 0; h < 18; h++) {
        if (!gpGame->bHoleSelected[h]) {
            gpGame->bPlayoffFullRound = 0;
        }
    }
    h = 0;
    while (h < 18) {
        gpGame->bHoleSelected[h++] = 0;
    }
    nHole = GM_GetCurrentHoleIndex();
    while (nHole == GM_GetCurrentHoleIndex()) {
        GM_SetCurrentHole(Misc_RandFunc(RANDOM_GAME) % 18);
    }
    gpGame->bHoleSelected[GM_GetCurrentHoleIndex()] = 1;
    // Every player's scores are cleared for the playoff.
    for (i = 0; i < gNumPlayersSetUp; i++) {
        for (h = 0; h < 18; h++) {
            PLAYER(i)->strokes[h] = 0;
            PLAYER(i)->putts[h] = 0;
            PLAYER(i)->modepoints[h] = 0;
            PLAYER(i)->skinwin[h] = 0;
            PLAYER(i)->timetaken[h] = 0;
            PLAYER(i)->gir[h] = 0;
            PLAYER(i)->fairways[h] = 0;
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

// Mode 2's end of hole (pfnEndHole). The lowest holed score alone wins the skin: the hole's value
// with everything carried over (GameModeSkins_CurrentHoleValue) in its skinwin and its
// skinwins total, the hole marked won and the skins at stake added to its matchwins; the
// carry-over starts again. A tie carries the skin over (outside the playoff the hole's value at the
// players' best earnings rating, and one more skin).
static void GameModeSkins_EndHole(void) {
    int i;
    int nBest = PLAYER_NONE;
    int nSecond = PLAYER_NONE;
    s32 n;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (PLR_HoledOut(i)) {
            if (nBest == PLAYER_NONE ||
                nBest != PLAYER_NONE && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] <
                                            gPlayers[nBest].strokes[GM_GetCurrentHoleIndex()]) {
                nBest = i;
            }
            if (nBest != i &&
                (nSecond == PLAYER_NONE ||
                 nSecond != PLAYER_NONE && PLAYER(i)->strokes[GM_GetCurrentHoleIndex()] <
                                               gPlayers[nSecond].strokes[GM_GetCurrentHoleIndex()])) {
                nSecond = i;
            }
        }
    }
    if (nSecond != PLAYER_NONE && gPlayers[nBest].strokes[GM_GetCurrentHoleIndex()] ==
                                      gPlayers[nSecond].strokes[GM_GetCurrentHoleIndex()]) {
        if (!gpGame->bInPlayoff) {
            gSkinsCarryOver += GM_Earnings_GetSkinsHoleValue(GM_GetHighestRatedGolfer(),
                    GM_GetCurrentHoleIndex());
            gSkinsNumCarryOver++;
        }
    } else {
        n = GameModeSkins_CurrentHoleValue();
        gPlayers[nBest].skinwin[GM_GetCurrentHoleIndex()] = n;
        gPlayers[nBest].skinwins += gPlayers[nBest].skinwin[GM_GetCurrentHoleIndex()];
        gPlayers[nBest].modepoints[GM_GetCurrentHoleIndex()] = 1;
        gPlayers[nBest].matchwins += GameModeSkins_CurrentHoleNumberSkins();
        gSkinsCarryOver = 0;
        gSkinsNumCarryOver = 0;
    }
}

// Mode 2's end of game (pfnEndGame), outside a Play Now challenge unless it is a ladder event: each
// human player with an active profile is paid their skins money (skinwins), booked in
// money.skinsMoneyThisCourse, with a message (0x6C) when it is not 0; the first such winner counts
// a game won for the EA Sports Bio. In a ladder event, player 0 with more skins money than every
// other player wins it (GameMode4_WinSkinsEvent).
static void GameModeSkins_EndGame(void) {
    int i;
    int nProfile;
    u8 bFirst = 1;
    s32 bWon;
    if (!PlayNow_IsChallengeRunning() || GameMode4_IsEventRunning()) {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (!PLR_IsAIPlayer(i)) {
                nProfile = PLAYER(i)->PlayerID;
                if (gpSaveData[nProfile].bActive) {
                    if (PLAYER(i)->skinwins != 0) {
                        if (bFirst) {
                            EASBio_IncrementGamesWon(1);
                            bFirst = 0;
                        }
                        GUI_QueueMessage(0, 0x6C, PLAYER(i)->skinwins, nProfile);
                    }
                    GM_Earnings_AwardMoney(i, PLAYER(i)->skinwins, 0);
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
                // A lost ladder event gets its award and unlocks here too.
                GameMode4_WinEvent();
            }
        }
    }
}

// The money the current skin is worth: what is carried over plus the hole's value at the players'
// best earnings rating (GM_Earnings_GetSkinsHoleValue, GM_GetHighestRatedGolfer). While the
// scorecard is up the next selected hole's value is used; in the playoff only the carry-over
// counts.
s32 GameModeSkins_CurrentHoleValue(void) {
    int h;
    if (gpGame->bInPlayoff) {
        return gSkinsCarryOver;
    }
    if (GUI_ScoreCardUp()) {
        for (h = GM_GetCurrentHoleIndex() + 1; h < 18; h++) {
            if (gpGame->bHoleSelected[h]) {
                return gSkinsCarryOver + GM_Earnings_GetSkinsHoleValue(GM_GetHighestRatedGolfer(), h);
            }
        }
    }
    h = GM_GetCurrentHoleIndex();
    return gSkinsCarryOver + GM_Earnings_GetSkinsHoleValue(GM_GetHighestRatedGolfer(), h);
}

// Skins at stake on this hole: those carried over, plus one outside the playoff.
s32 GameModeSkins_CurrentHoleNumberSkins(void) {
    if (gpGame->bInPlayoff) {
        return gSkinsNumCarryOver;
    }
    return gSkinsNumCarryOver + 1;
}

// The round's first selected hole, or -1 when none is selected. Only speed golf (GameMode8.c, which
// follows these three functions) calls it.
s32 SpeedGolf_GetFirstSelectedHole(void) {
    int h;
    for (h = 0; h < 18; h++) {
        if (gpGame->bHoleSelected[h]) {
            return h;
        }
    }
    return -1;
}

// The first selected hole after hole h, or -1 (GM_GetNextSelectedHole does the same from the
// current hole).
s32 SpeedGolf_GetNextSelectedHole(int h) {
    for (h = h + 1; h < 18; h++) {
        if (gpGame->bHoleSelected[h]) {
            return h;
        }
    }
    return -1;
}

// The last selected hole before hole h, or -1.
s32 SpeedGolf_GetPrevSelectedHole(int h) {
    for (h = h - 1; h >= 0; h--) {
        if (gpGame->bHoleSelected[h]) {
            return h;
        }
    }
    return -1;
}
