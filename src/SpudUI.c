// SpudUI.c: the HUD's special statistic display. Picks a statistic worth showing, has the UI show it,
// and works out each player's number for it (fairways, greens, putts, pars, birdies and the like).

#include "golfer.h"
#include "game.h"

// A hole with this many putts or more is left out of the putting statistics: HOLE_NOT_FINISHED is stored
// for a hole the player gave up or ran out of strokes on.
#define GUI_SPUD_PUTTS_NOT_COUNTED 10

static u8 gSpecialHUDStatShown[GUI_SPUD_NUM_STATS];     // per statistic: already shown this hole

static u8   GUI_SPUDStatUsableByGameMode(GM_ModeType_t mode, GUI_SpecialHudStats_t stat);
static u8   GUI_SPUDStatInterestingData(GUI_SpecialHudStats_t stat);

// At the start or restart of a hole every statistic may be shown again.
void GUI_ClearSpecialHUDCounters(void) {
    int i;
    for (i = 0; i < GUI_SPUD_NUM_STATS; i++) {
        gSpecialHUDStatShown[i] = 0;
    }
}

// Has the UI show a statistic, or what goes with a GameBreaker, on its next update. Statistics are dropped
// during a playoff, and each but GUI_SPUD_PGATOUR is marked as shown for the hole.
void GUI_TriggerSpecialHUD(GUI_SpecialHudStats_t stat) {
    if (!gpGame->bInPlayoff || stat >= GUI_SPUD_GAMEBREAKER) {
        if (stat < GUI_SPUD_GAMEBREAKER && stat != GUI_SPUD_PGATOUR) {
            gSpecialHUDStatShown[stat] = 1;
        }
        GameMsg_SetPending(GAMEMSG_PENDING_SPECIAL_HUD);
        GameMsg_SetPendingValue(stat);
    }
}

// Picks the statistic to show, or GUI_SPUD_NONE. A Play Now challenge has none, and of the modes only
// stroke play, match play, skins, the ladder and the PGA TOUR season do. The season shows GUI_SPUD_PGATOUR
// three times in four; otherwise it is a random one that suits the mode, is not zero for everybody and has
// not been shown this hole.
GUI_SpecialHudStats_t GUI_ChooseARelevantStatForSPUD(void) {
    int i;
    u8 statfound;
    GUI_SpecialHudStats_t stat;
    u8 showable;
    if (PlayNow_IsChallengeRunning()
        || (GM_GetModeType() != GM_Stroke_mode && GM_GetModeType() != GM_Match_mode
            && GM_GetModeType() != GM_Skins_mode && GM_GetModeType() != GM_Laddered_mode
            && GM_GetModeType() != GM_PgaTour_mode)) {
        return GUI_SPUD_NONE;
    }
    if (GM_GetModeType() == GM_PgaTour_mode && Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 75) {
        return GUI_SPUD_PGATOUR;
    }
    showable = 0;
    for (i = 0; i < GUI_SPUD_NUM_STATS; i++) {
        if (GUI_SPUDStatUsableByGameMode(GM_GetModeType(), i) && GUI_SPUDStatInterestingData(i)
            && !gSpecialHUDStatShown[i]) {
            showable = 1;
        }
    }
    if (!showable) {
        return GUI_SPUD_NONE;
    }
    statfound = 0;
    stat = Misc_RandFunc(RANDOM_PRESENTATION) % GUI_SPUD_NUM_STATS;
    while (!statfound) {
        if (GUI_SPUDStatUsableByGameMode(GM_GetModeType(), stat) && GUI_SPUDStatInterestingData(stat)
            && !gSpecialHUDStatShown[stat]) {
            statfound = 1;
        } else {
            stat = (stat + 1) % GUI_SPUD_NUM_STATS;
        }
    }
    return stat;
}

// Whether a statistic suits the game mode. Double bogeys never do; match play, skins and the ladder leave
// out greens in regulation, putt counts and scores to par.
static u8 GUI_SPUDStatUsableByGameMode(GM_ModeType_t mode, GUI_SpecialHudStats_t stat) {
    if (stat == GUI_SPUD_DOUBLE_BOGEYS) {
        return 0;
    }
    switch (mode) {
    case GM_Stroke_mode:
        return stat != GUI_SPUD_PGATOUR;
    case GM_Match_mode:
    case GM_Skins_mode:
    case GM_Laddered_mode:
        if (stat != GUI_SPUD_PGATOUR && stat != GUI_SPUD_GREENS && stat != GUI_SPUD_GIR_PUTTS
            && stat != GUI_SPUD_PUTTS_PER_HOLE && stat != GUI_SPUD_PARS && stat != GUI_SPUD_BIRDIES
            && stat != GUI_SPUD_EAGLES && stat != GUI_SPUD_ALBATROSSES && stat != GUI_SPUD_BOGEYS
            && stat != GUI_SPUD_DOUBLE_BOGEYS) {
            return 1;
        }
        return 0;
    case GM_PgaTour_mode:
        return 1;
    default:
        return 0;
    }
}

// Whether any player's number for the statistic is not zero. GUI_SPUD_PGATOUR has no number here and always
// passes.
static u8 GUI_SPUDStatInterestingData(GUI_SpecialHudStats_t stat) {
    int i;
    if (stat == GUI_SPUD_PGATOUR) {
        return 1;
    }
    for (i = 0; i < gNumPlayersSetUp; i++) {
        if (0.0f != GUI_GetSPUDStat(i, stat)) {
            return 1;
        }
    }
    return 0;
}

// The counts below cover the round's holes before the current one.

static int _NumPuttsSoFarThisRound(int playerID) {
    int putts = 0;
    int i;
    for (i = GM_GetCurrentHoleIndex() - 1; i >= 0; i--) {
        if (gpGame->bHoleSelected[i] && gPlayers[playerID].putts[i] < GUI_SPUD_PUTTS_NOT_COUNTED) {
            putts += gPlayers[playerID].putts[i];
        }
    }
    return putts;
}

// Holes scored at exactly par + add (-1 for birdies).
static int _CountHoleScores(int playerID, int add) {
    int i;
    int numCount = 0;
    for (i = GM_GetCurrentHoleIndex() - 1; i >= 0; i--) {
        if (gpGame->bHoleSelected[i] && gPlayers[playerID].strokes[i] == add + GM_GetHoleIndexPar(i)) {
            numCount++;
        }
    }
    return numCount;
}

// Holes scored above par + add (1 for double bogeys or worse).
static int _CountOverHoleScores(int playerID, int add) {
    int i;
    int numCount = 0;
    for (i = GM_GetCurrentHoleIndex() - 1; i >= 0; i--) {
        if (gpGame->bHoleSelected[i] && gPlayers[playerID].strokes[i] > add + GM_GetHoleIndexPar(i)) {
            numCount++;
        }
    }
    return numCount;
}

static int _CountGIRs(int playerID) {
    int numCount = 0;
    int i;
    for (i = GM_GetCurrentHoleIndex() - 1; i >= 0; i--) {
        if (gpGame->bHoleSelected[i] && gPlayers[playerID].gir[i]) {
            numCount++;
        }
    }
    return numCount;
}

static int _CountFairways(int playerID) {
    int numCount = 0;
    int i;
    for (i = GM_GetCurrentHoleIndex() - 1; i >= 0; i--) {
        if (gpGame->bHoleSelected[i] && gPlayers[playerID].fairways[i]) {
            numCount++;
        }
    }
    return numCount;
}

static int _CountHoles(void) {
    int numCount = 0;
    int i;
    for (i = GM_GetCurrentHoleIndex() - 1; i >= 0; i--) {
        if (gpGame->bHoleSelected[i]) {
            numCount++;
        }
    }
    return numCount;
}

// Holes whose putts _NumPuttsSoFarThisRound counts.
static int _CountPuttHoles(int playerID) {
    int numCount = 0;
    int i;
    for (i = GM_GetCurrentHoleIndex() - 1; i >= 0; i--) {
        if (gpGame->bHoleSelected[i] && gPlayers[playerID].putts[i] < GUI_SPUD_PUTTS_NOT_COUNTED) {
            numCount++;
        }
    }
    return numCount;
}

// A player's number for a statistic; 0 for the ones without a number.
f32 GUI_GetSPUDStat(int PlayerID, GUI_SpecialHudStats_t stat) {
    f32 returnVal = 0.0f;
    int holes = _CountHoles();
    int puttholes = _CountPuttHoles(PlayerID);
    int numGIRputts;
    int i;
    switch (stat) {
    case GUI_SPUD_LONGEST_DRIVE:
        returnVal = gPlayers[PlayerID].longestdrive;
        break;
    case GUI_SPUD_FAIRWAYS:
        if (holes != 0) {
            returnVal = 100.0f * ((f32)_CountFairways(PlayerID) / (f32)holes);
        }
        break;
    case GUI_SPUD_GREENS:
        if (holes != 0) {
            returnVal = 100.0f * ((f32)_CountGIRs(PlayerID) / (f32)holes);
        }
        break;
    case GUI_SPUD_GIR_PUTTS:
        numGIRputts = 0;
        for (i = GM_GetCurrentHoleIndex() - 1; i >= 0; i--) {
            if (gpGame->bHoleSelected[i] && gPlayers[PlayerID].gir[i]
                && gPlayers[PlayerID].putts[i] < GUI_SPUD_PUTTS_NOT_COUNTED) {
                numGIRputts += gPlayers[PlayerID].putts[i];
            }
        }
        returnVal = numGIRputts;
        break;
    case GUI_SPUD_PUTTS_PER_HOLE:
        if (puttholes != 0) {
            returnVal = (f32)_NumPuttsSoFarThisRound(PlayerID) / (f32)puttholes;
        }
        break;
    case GUI_SPUD_LONGEST_PUTT:
        returnVal = gPlayers[PlayerID].longestputt;
        break;
    case GUI_SPUD_PARS:
        returnVal = _CountHoleScores(PlayerID, 0);
        break;
    case GUI_SPUD_BIRDIES:
        returnVal = _CountHoleScores(PlayerID, -1);
        break;
    case GUI_SPUD_EAGLES:
        returnVal = _CountHoleScores(PlayerID, -2);
        break;
    case GUI_SPUD_ALBATROSSES:
        returnVal = _CountHoleScores(PlayerID, -3);
        break;
    case GUI_SPUD_BOGEYS:
        returnVal = _CountHoleScores(PlayerID, 1);
        break;
    case GUI_SPUD_DOUBLE_BOGEYS:
        returnVal = _CountOverHoleScores(PlayerID, 1);
        break;
    }
    return returnVal;
}
