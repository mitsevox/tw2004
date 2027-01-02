// PlayNowMode.c: game mode 5, the Play Now challenges. A challenge is a round set up in another game mode,
// with three medals to win; the menu lists them by group, and a group's are played in a row. The ladder
// (LadderedMode.c) and the real-time events (GameModeDriver_RealTimeEvents.c) play challenges too.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/modes/challenge.h"
#include "game/earnings.h"

// Where a challenge places the ball.
typedef struct ChallengeSpot {
    f32 vPos[3];
} ChallengeSpot;

// A DYNOBJ_TYPE_BALL_SPOT actor: a challenge's ball spot, in the data of the hole.
typedef struct ChallengeSpotRecord {
    u8  unk0[0x10];
    f32 vPos[3];                // 0x10
    u8  nChallenge;             // 0x1C  from 1
} ChallengeSpotRecord;

static Challenge gPlayNowChallenges[PLAYNOW_NUM_CHALLENGES];    // the mode's own challenges
static ChallengeSpot gPlayNowBallSpots[PLAYNOW_NUM_CHALLENGES];

static s32 gPlayNowSavedWeather = WEATHER_OPTION_MODE_CLEAR;    // the player's weather option, put back later
static Challenge* gpChallengeList = gPlayNowChallenges;     // the challenges being played
static s32 gNumChallenges = PLAYNOW_NUM_CHALLENGES;         // how many there are in it

// The played mode's own callbacks, which this file's call in turn.
static void (*gpfnPlayNowModeShutdown)(void);
static void (*gpfnPlayNowModeEndGame)(void);
static void (*gpfnPlayNowModeLoadHole)(void);
static u8   (*gpfnPlayNowModeGameFinished)(u8 predict);
static u8   (*gpfnPlayNowModeHoleFinished)(int PlayerID, u8 predict);
static void (*gpfnPlayNowModeEndTurnEndHoleNotGame)(int PlayerID);

static u8  gbPlayNowIntroPending;           // the group's intro is still to be shown
static char* gpPlayNowText;                 // the groups' names and descriptions, one after another
static s32 gPlayNowGroupStrokes;            // } the group's totals: the holes of each challenge, added as it
static s32 gPlayNowGroupPar;                // } ends, and the scores one-hole challenges start with
static s32 gPlayNowGroupHoles;              // }
static s32 gPlayNowGroupTime;               // }
static u8  gbPlayNowRestarting;             // the hole now ending is thrown away: the challenge has restarted
static u8  gbPlayNowSpecialChallenge;       // see PlayNow_IsSpecialChallenge
static u8  gbPlayNowChallengeRunning;
static s32 gPlayNowSelectedChallenge;       // the challenge picked, where a restart goes back to
static s32 gCurrentChallenge;               // the challenge being played, an index into gpChallengeList
static s32 gPlayNowSavedWind;               // the player's wind option, put back too

static void PlayNow_Shutdown(void);
static void Locale_PlayNowMode_LoadPLYfromStream(TStreamData* pStreamData);
static void Locale_PlayNowMode_LoadPLYsfromStream(TStreamData* pStreamData);
static void PlayNow_LoadHole(void);
static u8   PlayNow_GameFinished(u8 predict);
static void PlayNow_ApplyChallengeSetup(void);
static void PlayNow_QueueMedalMessage(int nMedal);
static void PlayNow_EndGame(void);
static u8   PlayNow_HasAllMedals(int nProfile);
static int  PlayNow_GetGroupTarget(int iUnused);
static int  PlayNow_GetChallengeTarget(int i);
static int  PlayNow_CountGroupChallenges(int nGroup);
static u8   PlayNow_HoleFinished(int PlayerID, u8 predict);
static void PlayNow_EndTurnEndHoleNotGame(int PlayerID);

s32 PlayNow_GetCurrentGroup(void) {
    return gpChallengeList[gCurrentChallenge].nGroup;
}

// Answers 0, not -1, for a group with no challenge in the list.
int PlayNow_GetGroupFirstChallenge(int nGroup) {
    int i;
    int nFirst = 0;
    for (i = 0; i < gNumChallenges; i++) {
        if (nGroup == gpChallengeList[i].nGroup) {
            nFirst = i;
            break;
        }
    }
    return nFirst;
}

// The callbacks until a challenge starts, and the mode's own challenges as the list to play.
void PlayNow_Init(void) {
    gpGame->pfnInit = PlayNow_Init;
    gpGame->pfnShutdown = PlayNow_Shutdown;
    gpGame->pfnLoadHole = PlayNow_LoadHole;
    gpGame->pfnEndGame = PlayNow_EndGame;
    gpGame->pfnHoleFinished = PlayNow_HoleFinished;
    gpGame->pfnEndTurnEndHoleNotGame = PlayNow_EndTurnEndHoleNotGame;
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gbPlayNowRestarting = 0;
    gpChallengeList = gPlayNowChallenges;
    gNumChallenges = PLAYNOW_NUM_CHALLENGES;
}

static void PlayNow_Shutdown(void) {
    if (gpfnPlayNowModeShutdown) {
        gpfnPlayNowModeShutdown();
        gpfnPlayNowModeShutdown = NULL;
    }
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gSession.options.nWeather = gPlayNowSavedWeather;
    gSession.options.nWind = gPlayNowSavedWind;
    gbPlayNowChallengeRunning = 0;
}

void PlayNow_DeInit_Empty(void) {
}

// Keeps a ball spot that came in with a hole's actors, and frees the actor's data.
void PlayNow_LoadBallSpot(TStreamData* pStreamData) {
    ChallengeSpotRecord* pRecord = (ChallengeSpotRecord*)pStreamData->pData;
    int nChallenge = pRecord->nChallenge - 1;
    if (nChallenge < PLAYNOW_NUM_CHALLENGES) {
        gPlayNowBallSpots[nChallenge].vPos[0] = pRecord->vPos[0];
        gPlayNowBallSpots[nChallenge].vPos[1] = pRecord->vPos[1];
        gPlayNowBallSpots[nChallenge].vPos[2] = pRecord->vPos[2];
    }
    Circular_MemFreeFunc(pStreamData);
}

void PlayNow_SelectChallenge(s32 nChallenge) {
    gCurrentChallenge = nChallenge;
    gPlayNowSelectedChallenge = nChallenge;
}

// Selects the group's first challenge.
void PlayNow_SelectGroup(int nGroup) {
    int nChallenge = PlayNow_GetGroupFirstChallenge(nGroup);
    gCurrentChallenge = nChallenge;
    gPlayNowSelectedChallenge = nChallenge;
}

s32 PlayNow_GetNumGroups(void) {
    return SAVE_NUM_CHALLENGE_GROUPS;
}

void PlayNow_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('PLY ', Locale_PlayNowMode_LoadPLYfromStream);
    Stream_RegisterLoadChunkCallback('PLYs', Locale_PlayNowMode_LoadPLYsfromStream);
}

void PlayNow_UnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('PLY ');
    Stream_UnregisterLoadChunkCallback('PLYs');
}

static void Locale_PlayNowMode_LoadPLYfromStream(TStreamData* pStreamData) {
    Stream_StreamLoadFixedSize(pStreamData, sizeof(gPlayNowChallenges), gPlayNowChallenges);
}

static void Locale_PlayNowMode_LoadPLYsfromStream(TStreamData* pStreamData) {
    void* pText;
    u32 nSize = Stream_StreamLoadVariableSize(pStreamData, &pText);
    if (nSize) {
        gpPlayNowText = Mem_AllocFunc(nSize, 0x10, 1);
        Mem_cpy(gpPlayNowText, pText, nSize);
        Circular_MemFreeFunc(pStreamData);
    }
}

// Sets the session up for the current challenge: the mode it is played in, its holes, tees, pins, players,
// weather and wind, and the score player 0 starts with. Then this file's callbacks go over the mode's.
void PlayNow_StartChallenge(void) {
    int nHole;
    int nTotal;
    int nParTotal;
    int nStillToAdd;
    int i;
    int nStrokes;
    int nPar;
    int nHoles;
    u8  bGroupStarted;
    PlayerNumber_t nPlayer;
    gPlayNowSavedWeather = gSession.options.nWeather;
    gPlayNowSavedWind = gSession.options.nWind;
    GM_ClearDataForNewGame();
    if (gpSaveData[gPlayers[0].PlayerID].bActive) {
        gpSaveData[gPlayers[0].PlayerID].bChanged = 1;
    }
    GM_SetModeType(gpChallengeList[gCurrentChallenge].nMode);
    gbPlayNowChallengeRunning = 1;
    GM_SetCurrentCourse(gpChallengeList[gCurrentChallenge].nCourse);
    GM_SelectHoleSet(gpChallengeList[gCurrentChallenge].nHoles);
    if (gpChallengeList[gCurrentChallenge].nHoles == GM_HOLES_NONE) {
        GM_SelectSingleHole(gpChallengeList[gCurrentChallenge].nHole - 1);
    }
    if (gpChallengeList[gCurrentChallenge].nHoles != GM_HOLES_PAR5S &&
        gpChallengeList[gCurrentChallenge].nHoles != GM_HOLES_PAR4S &&
        gpChallengeList[gCurrentChallenge].nHoles != GM_HOLES_PAR3S &&
        gpChallengeList[gCurrentChallenge].nHoles != GM_HOLES_ALL_ALT) {
        GM_SetCurrentHole(gpChallengeList[gCurrentChallenge].nHole - 1);
    }
    for (nHole = 0; nHole < gpChallengeList[gCurrentChallenge].nHole - 1; nHole++) {
        gpGame->bHoleSelected[nHole] = 0;
    }
    gSession.nTeeSet[0] = gpChallengeList[gCurrentChallenge].nTeeSet;
    if (gpChallengeList[gCurrentChallenge].nPins) {
        gSession.nPinSet = gpChallengeList[gCurrentChallenge].nPins - 1;
        for (nHole = 0; nHole < 18; nHole++) {
            gpGame->nPinSet[nHole] = gSession.nPinSet;
        }
    } else {
        gSession.nPinSet = PIN_SET_NONE;
        for (nHole = 0; nHole < 18; nHole++) {
            gpGame->nPinSet[nHole] = 0;
        }
    }

    // A computer player with player 0's golfer and shirt gets the next shirt.
    gNumPlayersSetUp = 1;
    Session_SetNumberOfPlayers(gpChallengeList[gCurrentChallenge].nOpponents + 1);
    if (gpChallengeList[gCurrentChallenge].nOpponents > 0) {
        Session_SetGolfer(gpChallengeList[gCurrentChallenge].aOpponents[0], 1);
        gSession.nController[1] = PLR_CONTROLLER_AI_e;
        gSession.nTeeSet[1] = gpChallengeList[gCurrentChallenge].nTeeSet;
        gNumPlayersSetUp = 2;
        if (gSession.nGolfer[0] == gSession.nGolfer[1] &&
            gSession.aCharacterStyles[0].nShirt == gSession.aCharacterStyles[1].nShirt) {
            gSession.aCharacterStyles[1].nShirt++;
            if (gSession.aCharacterStyles[1].nShirt >= NUM_SHIRTS) {
                gSession.aCharacterStyles[1].nShirt = 0;
            }
        }
    }
    if (gpChallengeList[gCurrentChallenge].nOpponents > 1) {
        Session_SetGolfer(gpChallengeList[gCurrentChallenge].aOpponents[1], 2);
        gSession.nController[2] = PLR_CONTROLLER_AI_e;
        gSession.nTeeSet[2] = gpChallengeList[gCurrentChallenge].nTeeSet;
        gNumPlayersSetUp = 3;
        if (gSession.nGolfer[0] == gSession.nGolfer[2] &&
            gSession.aCharacterStyles[0].nShirt == gSession.aCharacterStyles[2].nShirt) {
            gSession.aCharacterStyles[2].nShirt++;
            if (gSession.aCharacterStyles[2].nShirt >= NUM_SHIRTS) {
                gSession.aCharacterStyles[2].nShirt = 0;
            }
        }
    }
    if (gpChallengeList[gCurrentChallenge].nOpponents > 2) {
        Session_SetGolfer(gpChallengeList[gCurrentChallenge].aOpponents[2], 3);
        gSession.nController[3] = PLR_CONTROLLER_AI_e;
        gSession.nTeeSet[3] = gpChallengeList[gCurrentChallenge].nTeeSet;
        gNumPlayersSetUp = 4;
        if (gSession.nGolfer[0] == gSession.nGolfer[3] &&
            gSession.aCharacterStyles[0].nShirt == gSession.aCharacterStyles[3].nShirt) {
            gSession.aCharacterStyles[3].nShirt++;
            if (gSession.aCharacterStyles[3].nShirt >= NUM_SHIRTS) {
                gSession.aCharacterStyles[3].nShirt = 0;
            }
        }
    }

    // Player 0's score on the holes before the challenge's. As strokes or strokes over par, a one-hole
    // challenge's goes straight into the group's totals, and any other is made up on the card: from pars, a
    // stroke at a time on holes picked at random, none more than one from par. A lead at match play is made
    // up of holes won, picked at random too.
    nStrokes = 0;
    nPar = 0;
    nHoles = 0;
    switch (gpChallengeList[gCurrentChallenge].nStartKind) {
    case CHALLENGESCORE_NONE:
        for (nHole = 0; nHole < GM_GetCurrentHoleIndex(); nHole++) {
            gPlayers[0].strokes[nHole] = 0;
        }
        break;
    case CHALLENGESCORE_STROKES:
        if (gpChallengeList[gCurrentChallenge].nHoles == GM_HOLES_NONE) {
            for (nHole = 0; nHole < GM_GetCurrentHoleIndex(); nHole++) {
                gPlayers[0].strokes[nHole] = 0;
            }
            nPar = 0;
            nHoles = 0;
            nStrokes = gpChallengeList[gCurrentChallenge].nStartScore;
        } else {
            nParTotal = 0;
            for (nHole = 0; nHole < GM_GetCurrentHoleIndex(); nHole++) {
                gPlayers[0].strokes[nHole] = GM_GetHoleIndexPar(nHole);
                nParTotal += gPlayers[0].strokes[nHole];
            }
            nStillToAdd = gpChallengeList[gCurrentChallenge].nStartScore - nParTotal;
            while (nStillToAdd != 0) {
                nHole = Misc_RandFunc(RANDOM_GAME) % (GM_GetCurrentHoleIndex() + 1);
                if (nStillToAdd < 0) {
                    if (gPlayers[0].strokes[nHole] > GM_GetHoleIndexPar(nHole) - 1) {
                        gPlayers[0].strokes[nHole]--;
                    }
                } else if (gPlayers[0].strokes[nHole] < GM_GetHoleIndexPar(nHole) + 1) {
                    gPlayers[0].strokes[nHole]++;
                }
                nTotal = 0;
                for (nHole = 0; nHole < GM_GetCurrentHoleIndex(); nHole++) {
                    nTotal += gPlayers[0].strokes[nHole];
                }
                nStillToAdd = gpChallengeList[gCurrentChallenge].nStartScore - nTotal;
            }
        }
        break;
    case CHALLENGESCORE_TO_PAR:
        if (gpChallengeList[gCurrentChallenge].nHoles == GM_HOLES_NONE) {
            for (nHole = 0; nHole < GM_GetCurrentHoleIndex(); nHole++) {
                gPlayers[0].strokes[nHole] = 0;
            }
            nPar = 0;
            nHoles = 1;
            nStrokes = gpChallengeList[gCurrentChallenge].nStartScore;
        } else {
            nParTotal = 0;
            for (nHole = 0; nHole < GM_GetCurrentHoleIndex(); nHole++) {
                gPlayers[0].strokes[nHole] = GM_GetHoleIndexPar(nHole);
                nParTotal += gPlayers[0].strokes[nHole];
            }
            nStillToAdd = gpChallengeList[gCurrentChallenge].nStartScore;
            while (nStillToAdd != 0) {
                nHole = Misc_RandFunc(RANDOM_GAME) % (GM_GetCurrentHoleIndex() + 1);
                if (nStillToAdd < 0) {
                    if (gPlayers[0].strokes[nHole] > GM_GetHoleIndexPar(nHole) - 1) {
                        gPlayers[0].strokes[nHole]--;
                    }
                } else if (gPlayers[0].strokes[nHole] < GM_GetHoleIndexPar(nHole) + 1) {
                    gPlayers[0].strokes[nHole]++;
                }
                nTotal = 0;
                for (nHole = 0; nHole < GM_GetCurrentHoleIndex(); nHole++) {
                    nTotal += gPlayers[0].strokes[nHole];
                }
                nStillToAdd = gpChallengeList[gCurrentChallenge].nStartScore - (nTotal - nParTotal);
            }
        }
        break;
    case CHALLENGESCORE_BIRDIES:
        for (nHole = 0; nHole < GM_GetCurrentHoleIndex(); nHole++) {
            gPlayers[0].strokes[nHole] = GM_GetHoleIndexPar(nHole) - 1;
        }
        break;
    case CHALLENGESCORE_PARS:
        for (nHole = 0; nHole < GM_GetCurrentHoleIndex(); nHole++) {
            gPlayers[0].strokes[nHole] = GM_GetHoleIndexPar(nHole);
        }
        break;
    case CHALLENGESCORE_BOGEYS:
        for (nHole = 0; nHole < GM_GetCurrentHoleIndex(); nHole++) {
            gPlayers[0].strokes[nHole] = GM_GetHoleIndexPar(nHole) + 1;
        }
        break;
    case CHALLENGESCORE_LEAD:
        if (gpGame->nScoringType == GM_SCORING_HOLES_WON) {
            nStillToAdd = gpChallengeList[gCurrentChallenge].nStartScore;
            while (nStillToAdd != 0) {
                nHole = Misc_RandFunc(RANDOM_GAME) % (GM_GetCurrentHoleIndex() + 1);
                if (nStillToAdd < 0) {
                    if (gPlayers[0].modepoints[nHole] == 0 && gPlayers[1].modepoints[nHole] == 0) {
                        nStillToAdd++;
                        gPlayers[1].modepoints[nHole] = 1;
                        gPlayers[1].matchwins++;
                    }
                } else if (gPlayers[0].modepoints[nHole] == 0 && gPlayers[1].modepoints[nHole] == 0) {
                    nStillToAdd--;
                    gPlayers[0].modepoints[nHole] = 1;
                    gPlayers[0].matchwins++;
                }
            }
        }
        if (gpGame->nScoringType == GM_SCORING_STROKES) {
            nParTotal = 0;
            for (nHole = 0; nHole < GM_GetCurrentHoleIndex(); nHole++) {
                gPlayers[0].strokes[nHole] = GM_GetHoleIndexPar(nHole);
                nParTotal += gPlayers[0].strokes[nHole];
                for (nPlayer = PLR_2_e; nPlayer < gNumPlayersSetUp; nPlayer++) {
                    gPlayers[nPlayer].strokes[nHole] = GM_GetHoleIndexPar(nHole);
                }
            }
            nStillToAdd = gpChallengeList[gCurrentChallenge].nStartScore;
            while (nStillToAdd != 0) {
                i = Misc_RandFunc(RANDOM_GAME) % (GM_GetCurrentHoleIndex() + 1);
                if (nStillToAdd < 0) {
                    if (gPlayers[0].strokes[i] > GM_GetHoleIndexPar(i) - 1) {
                        gPlayers[0].strokes[i]--;
                    }
                } else if (gPlayers[0].strokes[i] < GM_GetHoleIndexPar(i) + 1) {
                    gPlayers[0].strokes[i]++;
                }
                nTotal = 0;
                for (nHole = 0; nHole < GM_GetCurrentHoleIndex(); nHole++) {
                    nTotal += gPlayers[0].strokes[nHole];
                }
                nStillToAdd = gpChallengeList[gCurrentChallenge].nStartScore - (nTotal - nParTotal);
            }
        }
        break;
    }

    // And the strokes it has already taken on the challenge's hole.
    switch (gpChallengeList[gCurrentChallenge].nHoleStartKind) {
    case CHALLENGESCORE_NONE:
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = 0;
        break;
    case CHALLENGESCORE_STROKES:
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = gpChallengeList[gCurrentChallenge].nHoleStartScore;
        break;
    case CHALLENGESCORE_TO_PAR:
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = gpChallengeList[gCurrentChallenge].nHoleStartScore
                + GM_GetCurrentHolePar();
        break;
    case CHALLENGESCORE_BIRDIES:
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = GM_GetCurrentHolePar() - 1;
        break;
    case CHALLENGESCORE_PARS:
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = GM_GetCurrentHolePar();
        break;
    case CHALLENGESCORE_BOGEYS:
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = GM_GetCurrentHolePar() + 1;
        break;
    }

    if (gpChallengeList[gCurrentChallenge].bRain) {
        gSession.options.nWeather = WEATHER_OPTION_RAIN;
    } else {
        gSession.options.nWeather = WEATHER_OPTION_CLEAR;
    }
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gSession.options.nWind = gpChallengeList[gCurrentChallenge].nWind;

    // The group's first challenge starts its totals and shows its intro; a later one adds to them.
    bGroupStarted = 0;
    for (i = gCurrentChallenge - 1; i >= 0; i--) {
        if (gpChallengeList[i].nGroup == gpChallengeList[gCurrentChallenge].nGroup) {
            bGroupStarted = 1;
        }
    }
    if (!bGroupStarted) {
        gPlayNowGroupStrokes = nStrokes;
        gPlayNowGroupPar = nPar;
        gPlayNowGroupHoles = nHoles;
        gPlayNowGroupTime = 0;
        gbPlayNowIntroPending = 1;
    } else {
        gPlayNowGroupStrokes += nStrokes;
        gPlayNowGroupPar += nPar;
        gPlayNowGroupHoles += nHoles;
    }

    gpfnPlayNowModeShutdown = gpGame->pfnShutdown;
    gpfnPlayNowModeEndGame = gpGame->pfnEndGame;
    gpfnPlayNowModeLoadHole = gpGame->pfnLoadHole;
    gpfnPlayNowModeGameFinished = gpGame->pfnGameFinished;
    gpfnPlayNowModeHoleFinished = gpGame->pfnHoleFinished;
    gpfnPlayNowModeEndTurnEndHoleNotGame = gpGame->pfnEndTurnEndHoleNotGame;
    gpGame->pfnShutdown = PlayNow_Shutdown;
    gpGame->pfnEndGame = PlayNow_EndGame;
    gpGame->pfnLoadHole = PlayNow_LoadHole;
    gpGame->pfnGameFinished = PlayNow_GameFinished;
    gpGame->pfnHoleFinished = PlayNow_HoleFinished;
    gpGame->pfnEndTurnEndHoleNotGame = PlayNow_EndTurnEndHoleNotGame;
}

// A hole starts: the played mode's part, then the challenge's.
static void PlayNow_LoadHole(void) {
    gpGame->bDisplayScorecard = 1;
    gpfnPlayNowModeLoadHole();
    PlayNow_ApplyChallengeSetup();
}

// When the played mode's game is over, its holes are added to the group's totals. The group's next
// challenge, if there is one, then starts and the game goes on.
static u8 PlayNow_GameFinished(u8 predict) {
    int nHole;
    int nStrokes;
    int i;
    if (gbPlayNowRestarting) {
        return 0;
    }
    if (gpfnPlayNowModeGameFinished(predict)) {
        nStrokes = 0;
        for (nHole = 0; nHole < 18; nHole++) {
            if (gpGame->bHoleSelected[nHole]) {
                nStrokes += gPlayers[0].strokes[nHole];
                gPlayNowGroupPar += GM_GetHoleIndexPar(nHole);
                gPlayNowGroupHoles++;
                gPlayNowGroupTime += gPlayers[0].timetaken[nHole];
            }
        }
        gPlayNowGroupStrokes += nStrokes;
        GM_SelectHoleSet(GM_HOLES_NONE);
        for (i = gCurrentChallenge + 1; i < gNumChallenges; i++) {
            if (gpChallengeList[i].nGroup == gpChallengeList[gCurrentChallenge].nGroup) {
                if (predict) {
                    return 0;
                }
                gCurrentChallenge = i;
                if (GM_Currently_RealtimeMode()) {
                    GM_SetModeType(GM_Realtime_mode);
                    GameModeDriverRTE_StartNextChallenge();
                } else {
                    GM_SetModeType(GM_PlayNow_mode);
                    PlayNow_StartChallenge();
                }
                gpGame->bNextHoleSet = 1;
                return 0;
            }
        }
        return 1;
    }
    return 0;
}

// What the challenge changes as a hole starts: where player 0's ball is, its clubs, and how hard it rains.
static void PlayNow_ApplyChallengeSetup(void) {
    f32 vBallPos[4];
    if (gpChallengeList[gCurrentChallenge].bPlaceBall) {
        vBallPos[0] = gPlayNowBallSpots[gCurrentChallenge].vPos[0];
        vBallPos[1] = gPlayNowBallSpots[gCurrentChallenge].vPos[1];
        vBallPos[2] = gPlayNowBallSpots[gCurrentChallenge].vPos[2];
        vBallPos[3] = 1.0f;
        Physics_InitBall(&gPlayers[0].ball, vBallPos, 0);
        Physics_DropBall(&gPlayers[0].ball, vBallPos);
        LLMath_CopyVec(vBallPos, gPlayers[0].Pos);
    }
    if (gpChallengeList[gCurrentChallenge].uClubs) {
        gPlayers[0].data.clubAvailable = 1 << CLUB_PUTTER_e;
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_DRIVER) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_DRIVER1_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_3WOOD) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_3WOOD_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_5WOOD) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_5WOOD_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_7WOOD) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_7WOOD_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_1IRON) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_1IRON_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_2IRON) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_2IRON_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_3IRON) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_3IRON_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_4IRON) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_4IRON_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_5IRON) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_5IRON_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_6IRON) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_6IRON_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_7IRON) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_7IRON_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_8IRON) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_8IRON_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_9IRON) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_9IRON_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_PITCHINGWEDGE) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_PITCHINGWEDGE_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_APPROACHWEDGE) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_APPROACHWEDGE_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_SANDWEDGE) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_SANDWEDGE_e;
        }
        if (gpChallengeList[gCurrentChallenge].uClubs & CHALLENGECLUB_LOBWEDGE) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_LOBWEDGE_e;
        }
    }
    if (gpChallengeList[gCurrentChallenge].bRain) {
        PlayNow_ForceWeather(gpChallengeList[gCurrentChallenge].fRainStrength);
    }
}

// The medals' messages, by MedalType: one of three is picked.
static s32 gPlayNowMedalMessages[CHALLENGE_NUM_MEDALS][3] = {
    {0, 1, 2},
    {3, 4, 5},
    {6, 7, 8},
};

static void PlayNow_QueueMedalMessage(int nMedal) {
    s32 nMessage = gPlayNowMedalMessages[nMedal][Misc_RandFunc(RANDOM_GAME) % 3];
    GUI_QueUIMessageMessage(GUI_QUEUE_MEDAL, nMessage, 0, 0);
}

// The group is over. A medal goes into player 0's profile, with the day, when it is the group's best so far.
// An active profile is paid for it, and may win two trophy balls: one for gold in the special challenge, one
// for a medal in every group. The real-time events and the ladder have rewards of their own.
static void PlayNow_EndGame(void) {
    CourseMoneyTracking money;
    int nReward;
    int nMedal;
    int nProfile;
    int nMoney;
    gpfnPlayNowModeEndGame();
    if (!GM_Currently_RealtimeMode()) {
        nMedal = PlayNow_GetMedal();
        if (!GameMode4_IsEventRunning() && nMedal != CHALLENGE_MEDAL_NONE) {
            if (nMedal < gpSaveData[gPlayers[0].PlayerID].aMedal[PlayNow_GetCurrentGroup()]) {
                gpSaveData[gPlayers[0].PlayerID].aMedal[PlayNow_GetCurrentGroup()] = nMedal;
                gpSaveData[gPlayers[0].PlayerID].aMedalDate[PlayNow_GetCurrentGroup()] = CalDate_GetToday();
            }
            switch (nMedal) {
            case CHALLENGE_MEDAL_GOLD:
                nReward = gpChallengeList[gCurrentChallenge].aMedals[CHALLENGE_MEDAL_GOLD].nReward;
                break;
            case CHALLENGE_MEDAL_SILVER:
                nReward = gpChallengeList[gCurrentChallenge].aMedals[CHALLENGE_MEDAL_SILVER].nReward;
                break;
            case CHALLENGE_MEDAL_BRONZE:
                nReward = gpChallengeList[gCurrentChallenge].aMedals[CHALLENGE_MEDAL_BRONZE].nReward;
                break;
            }
            PlayNow_QueueMedalMessage(nMedal);
            nProfile = gPlayers[0].PlayerID;
            if (gpSaveData[nProfile].bActive) {
                nMoney = GM_Earnings_ComputeTOURCardModifiers(nReward, 0, &money);
                if (nMoney) {
                    switch (nMedal) {
                    case CHALLENGE_MEDAL_GOLD:
                        GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_GOLD_MEDAL, nMoney, nProfile);
                        break;
                    case CHALLENGE_MEDAL_SILVER:
                        GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_SILVER_MEDAL, nMoney, nProfile);
                        break;
                    case CHALLENGE_MEDAL_BRONZE:
                        GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_BRONZE_MEDAL, nMoney, nProfile);
                        break;
                    }
                }
                GM_Earnings_AwardMoney(0, nMoney, &money);
                if (PlayNow_IsSpecialChallenge() && Earnings_IsTourAwardEarned(0, AWARD_SPECIAL_CHALLENGE)
                    && GM_Earnings_AwardTrophyBall(0, AWARD_SPECIAL_CHALLENGE)) {
                    GUI_QueUIMessageMessage(GUI_QUEUE_TOUR_AWARD, AWARD_SPECIAL_CHALLENGE,
                                            gEarningsTable.nSpecialChallengePrize, nProfile);
                    GM_Earnings_AwardMoney(0, gEarningsTable.nSpecialChallengePrize, NULL);
                    gPlayers[0].money.trophyBallMoneyThisCourse += gEarningsTable.nSpecialChallengePrize;
                }
                if (PlayNow_HasAllMedals(nProfile) && GM_Earnings_AwardTrophyBall(0, AWARD_ALL_MEDALS)) {
                    GUI_QueUIMessageMessage(GUI_QUEUE_TROPHY, AWARD_ALL_MEDALS,
                                            gEarningsTable.nAllMedalsPrize, nProfile);
                    GM_Earnings_AwardMoney(0, gEarningsTable.nAllMedalsPrize, NULL);
                    gPlayers[0].money.trophyBallMoneyThisCourse += gEarningsTable.nAllMedalsPrize;
                }
            }
        }
    }
}

// Whether the profile has a medal in every group, and a TOUR card.
static u8 PlayNow_HasAllMedals(int nProfile) {
    SaveProfile* pProfile = &gpSaveData[nProfile];
    int i;
    if (pProfile->nTourCardLevel < 1) {
        return 0;
    }
    for (i = 0; i < SAVE_NUM_CHALLENGE_GROUPS; i++) {
        if (pProfile->aMedal[i] == CHALLENGE_MEDAL_NONE) {
            return 0;
        }
    }
    return 1;
}

// Plays from another list of challenges until PlayNow_Init puts the mode's own back.
void PlayNow_SetChallengeList(Challenge* pChallenges, s32 nNumChallenges) {
    gpChallengeList = pChallenges;
    gNumChallenges = nNumChallenges;
}

u8 PlayNow_IsChallengeRunning(void) {
    return gbPlayNowChallengeRunning;
}

// The best medal (MedalType) whose score player 0 has reached; some playoffs have a medal of their own.
int PlayNow_GetMedal(void) {
    int nMedal;
    int nScoreKind;
    int nMark;
    int nStrokes;
    int nTime;
    int nOpponentStrokes;
    int nPar;
    int nHoles;
    u8  bMostSkins;
    int i;
    int nPlayoffMedal;
    for (nMedal = 0; nMedal < CHALLENGE_NUM_MEDALS; nMedal++) {
        switch (nMedal) {
        case CHALLENGE_MEDAL_GOLD:
            nScoreKind = gpChallengeList[gCurrentChallenge].aMedals[CHALLENGE_MEDAL_GOLD].nScoreKind;
            nMark = gpChallengeList[gCurrentChallenge].aMedals[CHALLENGE_MEDAL_GOLD].nMark;
            break;
        case CHALLENGE_MEDAL_SILVER:
            nScoreKind = gpChallengeList[gCurrentChallenge].aMedals[CHALLENGE_MEDAL_SILVER].nScoreKind;
            nMark = gpChallengeList[gCurrentChallenge].aMedals[CHALLENGE_MEDAL_SILVER].nMark;
            break;
        case CHALLENGE_MEDAL_BRONZE:
            nScoreKind = gpChallengeList[gCurrentChallenge].aMedals[CHALLENGE_MEDAL_BRONZE].nScoreKind;
            nMark = gpChallengeList[gCurrentChallenge].aMedals[CHALLENGE_MEDAL_BRONZE].nMark;
            break;
        }
        switch (gpChallengeList[gCurrentChallenge].nMedalScope) {
        case CHALLENGESCOPE_GROUP:
            nStrokes = gPlayNowGroupStrokes;
            nPar = gPlayNowGroupPar;
            nHoles = gPlayNowGroupHoles;
            nTime = gPlayNowGroupTime;
            switch (nScoreKind) {
            case CHALLENGESCORE_STROKES:
                if (nStrokes + gpChallengeList[gCurrentChallenge].nStartScore <= nMark) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_TO_PAR:
                if (nStrokes - nPar <= nMark) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_BIRDIES:
                if (nStrokes <= nPar - nHoles) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_PARS:
                if (nStrokes <= nPar) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_BOGEYS:
                if (nStrokes <= nPar + nHoles) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_TIME:
                if (nTime < nMark) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_LEAD:
                if (gpGame->nScoringType == GM_SCORING_HOLES_WON) {
                    if (PlayNow_IsSpecialChallenge()) {
                        // Won in a playoff it is silver, lost bronze.
                        if (gpGame->bInPlayoff) {
                            nPlayoffMedal = CHALLENGE_MEDAL_BRONZE;
                            if (gPlayers[0].matchwins > gPlayers[1].matchwins) {
                                nPlayoffMedal = CHALLENGE_MEDAL_SILVER;
                            }
                            return nPlayoffMedal;
                        }
                        if (gPlayers[0].matchwins - gPlayers[1].matchwins >= nMark) {
                            return nMedal;
                        }
                    } else if (gpGame->bInPlayoff) {
                        if (nMark == 0 && gPlayers[0].matchwins > gPlayers[1].matchwins) {
                            return nMedal;
                        }
                    } else if (gPlayers[0].matchwins - gPlayers[1].matchwins >= nMark) {
                        return nMedal;
                    }
                }
                if (gpGame->nScoringType == GM_SCORING_STROKES) {
                    if (gSession.nNumPlayers > 1) {
                        nOpponentStrokes = 0;
                        for (i = 0; i < 18; i++) {
                            if (gpGame->bHoleSelected[i]) {
                                nOpponentStrokes += gPlayers[1].strokes[i];
                            }
                        }
                    }
                    if (nOpponentStrokes - nStrokes <= nMark) {
                        return nMedal;
                    }
                }
                break;
            case CHALLENGESCORE_SKINS:
                bMostSkins = 1;
                for (i = 1; i < gNumPlayersSetUp; i++) {
                    if (gPlayers[0].skinwins <= PLAYER(i)->skinwins) {
                        bMostSkins = 0;
                    }
                }
                if (bMostSkins && gpGame->nPlayoffHoles <= nMark) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_POINTS:
                if (GM_Currently_SkillZoneMode() && gPlayers[0].totalMoney >= nMark) {
                    return nMedal;
                }
                break;
            }
            break;
        case CHALLENGESCOPE_HOLE:
            nStrokes = gPlayers[0].strokes[GM_GetCurrentHoleIndex()];
            nPar = GM_GetCurrentHolePar();
            switch (nScoreKind) {
            case CHALLENGESCORE_STROKES:
                if (nStrokes <= nMark) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_TO_PAR:
                if (nStrokes - nPar <= nMark) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_BIRDIES:
                if (nStrokes <= nPar - 1) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_PARS:
                if (nStrokes <= nPar) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_BOGEYS:
                if (nStrokes <= nPar + 1) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_TIME:
                if (nTime < nMark) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_LEAD:
                if (gpGame->bInPlayoff && gPlayers[0].matchwins > gPlayers[1].matchwins) {
                    return CHALLENGE_MEDAL_BRONZE;
                }
                if (gPlayers[0].matchwins - gPlayers[1].matchwins >= nMark) {
                    return nMedal;
                }
                break;
            case CHALLENGESCORE_POINTS:
                if (GM_Currently_SkillZoneMode() && gPlayers[0].totalMoney >= nMark) {
                    return nMedal;
                }
                break;
            }
            break;
        }
    }
    return CHALLENGE_MEDAL_NONE;
}

// Whether the game mode is 8, speed golf (a UI command asks).
u8 PlayNow_IsSpeedGolf(void) {
    return GM_GetModeType() == GM_SpeedGolf_mode;
}

// The mark for a medal as the UI shows it, by k: 0 bronze, 1 silver, 2 gold. It is the group's last
// challenge's mark minus the group's target (PlayNow_GetGroupTarget; taken as 0 for
// CHALLENGESCORE_STROKES, and for CHALLENGESCORE_LEAD in stroke play). -1 when the current challenge has
// no such medal; 0 for any other k.
s32 PlayNow_GetMedalMark(int k) {
    int i;
    int nLast = gCurrentChallenge;
    int nTarget;
    for (i = 0; i < gNumChallenges; i++) {
        if (gpChallengeList[i].nGroup == gpChallengeList[gCurrentChallenge].nGroup && i > nLast) {
            nLast = i;
        }
    }
    nTarget = PlayNow_GetGroupTarget(gCurrentChallenge);
    if ((gpChallengeList[gCurrentChallenge].nStartKind == CHALLENGESCORE_LEAD &&
         GM_GetModeType() == GM_Stroke_mode) ||
        gpChallengeList[gCurrentChallenge].nStartKind == CHALLENGESCORE_STROKES) {
        nTarget = 0;
    }
    switch (k) {
    case 0:
        if (gpChallengeList[gCurrentChallenge].aMedals[CHALLENGE_MEDAL_BRONZE].nScoreKind
            == CHALLENGESCORE_NONE) {
            return -1;
        } else {
            return gpChallengeList[nLast].aMedals[CHALLENGE_MEDAL_BRONZE].nMark - nTarget;
        }
    case 1:
        if (gpChallengeList[gCurrentChallenge].aMedals[CHALLENGE_MEDAL_SILVER].nScoreKind
            == CHALLENGESCORE_NONE) {
            return -1;
        } else {
            return gpChallengeList[nLast].aMedals[CHALLENGE_MEDAL_SILVER].nMark - nTarget;
        }
    case 2:
        if (gpChallengeList[gCurrentChallenge].aMedals[CHALLENGE_MEDAL_GOLD].nScoreKind
            == CHALLENGESCORE_NONE) {
            return -1;
        } else {
            return gpChallengeList[nLast].aMedals[CHALLENGE_MEDAL_GOLD].nMark - nTarget;
        }
    default:
        return 0;
    }
}

// The pause menu opens during a challenge (GUI_OpenPauseMenu): in speed golf (mode 8), game message
// 18 for player 0 (PlayNow_SendMessage18).
void PlayNow_OnPause(void) {
    if (GM_GetModeType() == GM_SpeedGolf_mode) {
        PlayNow_SendMessage18(0);
    }
}

// The number shown against the challenge's target. In match play (mode 1) the margin of holes won
// (0 in a playoff); speed golf (8) the total time (timetaken) of the selected holes; skins (2) the
// playoff holes (nPlayoffHoles); a skill zone game the points (totalMoney). Otherwise the
// group's strokes so far (not for CHALLENGESCORE_STROKES) plus this round's (in stroke play with
// CHALLENGESCORE_LEAD the holes before the current one, and the current one once the scorecard is up;
// else every selected hole, or all 18 for CHALLENGESCORE_STROKES), minus the group's targets up to this
// challenge (PlayNow_GetChallengeTarget; 0 for CHALLENGESCORE_STROKES).
int PlayNow_GetScoreToTarget(void) {
    int nTarget;
    int nScore;
    int i;
    int k;
    int h;
    if (GM_GetModeType() == GM_Match_mode) {
        if (gpGame->bInPlayoff) {
            return 0;
        }
        return gPlayers[0].matchwins - gPlayers[1].matchwins;
    }
    if (GM_GetModeType() == GM_SpeedGolf_mode) {
        nScore = 0;
        for (h = 0; h < 18; h++) {
            if (gpGame->bHoleSelected[h]) {
                nScore += gPlayers[0].timetaken[h];
            }
        }
        return nScore;
    }
    i = GM_GetModeType();   // i is the mode here, a challenge index below
    if (i == GM_Skins_mode) {
        return gpGame->nPlayoffHoles;
    }
    if (GM_Currently_SkillZoneMode()) {
        return gPlayers[0].totalMoney;
    }
    i = 0;
    nTarget = 0;
    for (; i <= gCurrentChallenge; i++) {
        if (gpChallengeList[i].nGroup == gpChallengeList[gCurrentChallenge].nGroup) {
            nTarget += PlayNow_GetChallengeTarget(i);
        }
    }
    k = 0;
    nScore = gpChallengeList[gCurrentChallenge].nStartKind != CHALLENGESCORE_STROKES ? gPlayNowGroupStrokes
                                                                                     : 0;
    if (GM_GetModeType() == GM_Stroke_mode
        && gpChallengeList[gCurrentChallenge].nStartKind == CHALLENGESCORE_LEAD) {
        if (GUI_ScoreCardUp()) {
            k = 1;
        }
        for (h = 0; h < k + GM_GetCurrentHoleIndex(); h++) {
            if (gpGame->bHoleSelected[h]) {
                nScore += gPlayers[0].strokes[h];
            }
        }
    } else {
        for (h = 0; h < 18; h++) {
            if (gpGame->bHoleSelected[h]
                || gpChallengeList[gCurrentChallenge].nStartKind == CHALLENGESCORE_STROKES) {
                nScore += gPlayers[0].strokes[h];
            }
        }
    }
    if (gpChallengeList[gCurrentChallenge].nStartKind == CHALLENGESCORE_STROKES) {
        nTarget = 0;
    }
    return nScore - nTarget;
}

// The total of PlayNow_GetChallengeTarget over every challenge in the current challenge's group.
// The argument is not read (PlayNow_GetMedalMark passes the current index).
static int PlayNow_GetGroupTarget(int iUnused) {
    int n = 0;
    int i;
    for (i = 0; i < gNumChallenges; i++) {
        if (gpChallengeList[i].nGroup == gpChallengeList[gCurrentChallenge].nGroup) {
            n += PlayNow_GetChallengeTarget(i);
        }
    }
    return n;
}

// Challenge i's target score, in stroke play only, else 0: the score it starts with (nStartKind for the
// holes before the challenge hole, nHoleStartKind for that hole). For CHALLENGESCORE_LEAD it is player 1's
// strokes on the selected holes played so far, the current one too once the scorecard is up.
static int PlayNow_GetChallengeTarget(int i) {
    int nTarget = 0;
    int nHole = gpChallengeList[i].nHole - 1;
    int k;               // a loop counter, and for CHALLENGESCORE_LEAD 1 once the current hole counts
    int h;
    h = GM_GetModeType();   // h is the mode here, a hole number below
    if (h == GM_Stroke_mode) {
        switch (gpChallengeList[i].nStartKind) {
        case CHALLENGESCORE_STROKES:
            nTarget = gpChallengeList[i].nStartScore;
            break;
        case CHALLENGESCORE_TO_PAR:
            for (k = 0; k < nHole; k++) {
                nTarget += GM_GetHolePar(gpChallengeList[i].nCourse, k);
            }
            nTarget += gpChallengeList[i].nStartScore;
            break;
        case CHALLENGESCORE_BIRDIES:
            for (h = 0; h < nHole; h++) {
                nTarget += GM_GetHolePar(gpChallengeList[i].nCourse, h) - 1;
            }
            break;
        case CHALLENGESCORE_PARS:
            for (h = 0; h < nHole; h++) {
                nTarget += GM_GetHolePar(gpChallengeList[i].nCourse, h);
            }
            break;
        case CHALLENGESCORE_BOGEYS:
            for (h = 0; h < nHole; h++) {
                nTarget += GM_GetHolePar(gpChallengeList[i].nCourse, h) + 1;
            }
            break;
        case CHALLENGESCORE_LEAD:
            k = 0;
            if (GUI_ScoreCardUp()) {
                k = 1;
            }
            for (h = 0; h < k + GM_GetCurrentHoleIndex(); h++) {
                if (gpGame->bHoleSelected[h]) {
                    nTarget += gPlayers[1].strokes[h];
                }
            }
            break;
        }
        switch (gpChallengeList[i].nHoleStartKind) {
        case CHALLENGESCORE_STROKES:
            nTarget += gpChallengeList[i].nHoleStartScore;
            break;
        case CHALLENGESCORE_TO_PAR:
            nTarget += GM_GetHolePar(gpChallengeList[i].nCourse, nHole) + gpChallengeList[i].nHoleStartScore;
            break;
        case CHALLENGESCORE_BIRDIES:
            nTarget += GM_GetHolePar(gpChallengeList[i].nCourse, nHole) - 1;
            break;
        case CHALLENGESCORE_PARS:
            nTarget += GM_GetHolePar(gpChallengeList[i].nCourse, nHole);
            break;
        case CHALLENGESCORE_BOGEYS:
            nTarget += GM_GetHolePar(gpChallengeList[i].nCourse, nHole) + 1;
            break;
        }
    }
    return nTarget;
}

// Group nGroup's name: the text at its first challenge's nGroupName in the 'PLYs' block. The first
// challenge is looked up in the list being played (PlayNow_GetGroupFirstChallenge), but its
// nGroupName is read from the mode's own 83 (gPlayNowChallenges); the menu and the in-round screens
// show it (a real-time event shows GameModeDriverRTE_GetName instead).
char* PlayNow_GetGroupName(int nGroup) {
    int i = PlayNow_GetGroupFirstChallenge(nGroup);
    // never -1: PlayNow_GetGroupFirstChallenge gives 0 for a group it does not find
    if (i == -1) {
        return 0;
    }
    return gpPlayNowText + gPlayNowChallenges[i].nGroupName;
}

// Group nGroup's description: the text at its first challenge's nGroupDescription in the 'PLYs' block, as
// PlayNow_GetGroupName reads the name.
char* PlayNow_GetGroupDescription(int nGroup) {
    int i = PlayNow_GetGroupFirstChallenge(nGroup);
    // never -1, as in PlayNow_GetGroupName
    if (i == -1) {
        return 0;
    }
    return gpPlayNowText + gPlayNowChallenges[i].nGroupDescription;
}

// The holes left in the challenge group: the selected holes after the current one, plus, when the
// group has more than one challenge, the holes of each challenge after the current one (from the
// current one itself once PlayNow_HoleFinished says the hole is over) by nHoles: one, 18, a nine, or
// the par 5s, 4s or 3s of its course (GM_HOLES_ALL_ALT none). 0 while the end-of-round screen is up
// (GUI_IsEndGameUiShowing).
int PlayNow_GetHolesLeft(void) {
    int h;
    int i;
    int n = 0;
    for (h = GM_GetCurrentHoleIndex() + 1; h < 18; h++) {
        if (gpGame->bHoleSelected[h]) {
            n++;
        }
    }
    i = !PlayNow_HoleFinished(0, 1);
    if (PlayNow_CountGroupChallenges(gpChallengeList[gCurrentChallenge].nGroup) > 1) {
        for (i = gCurrentChallenge + i; i < gNumChallenges; i++) {
            if (gpChallengeList[i].nGroup == gpChallengeList[gCurrentChallenge].nGroup) {
                switch (gpChallengeList[i].nHoles) {
                case GM_HOLES_NONE:
                    n += 1;
                    break;
                case GM_HOLES_ALL:
                    n += 18;
                    break;
                case GM_HOLES_FRONT_NINE:
                    n += 9;
                    break;
                case GM_HOLES_BACK_NINE:
                    n += 9;
                    break;
                case GM_HOLES_PAR5S:
                    for (h = 0; h < 18; h++) {
                        if (GM_GetHolePar(gpChallengeList[i].nCourse, h) == 5) {
                            n++;
                        }
                    }
                    break;
                case GM_HOLES_PAR4S:
                    for (h = 0; h < 18; h++) {
                        if (GM_GetHolePar(gpChallengeList[i].nCourse, h) == 4) {
                            n++;
                        }
                    }
                    break;
                case GM_HOLES_PAR3S:
                    for (h = 0; h < 18; h++) {
                        if (GM_GetHolePar(gpChallengeList[i].nCourse, h) == 3) {
                            n++;
                        }
                    }
                    break;
                case GM_HOLES_ALL_ALT:
                    break;
                }
            }
        }
    }
    if (GUI_IsEndGameUiShowing()) {
        return 0;
    }
    // fake match: the binary calls GUI_ScoreCardUp and branches on its result, but both paths return
    // n (a bare call without the test loses the compare: 99.2%).
    if (GUI_ScoreCardUp()) {
        return n;
    }
    return n;
}

// How many challenges of the list being played belong to group nGroup.
static int PlayNow_CountGroupChallenges(int nGroup) {
    int n = 0;
    int i;
    for (i = 0; i < gNumChallenges; i++) {
        if (nGroup == gpChallengeList[i].nGroup) {
            n++;
        }
    }
    return n;
}

// Whether the challenge group's intro is still to be shown: set when the group's first challenge
// starts (PlayNow_StartChallenge); at the first swing (STATEFUNC_SwingInit) a human player gets the
// group's message and PlayNow_ClearIntroPending clears it.
u8 PlayNow_IsIntroPending(void) {
    return gbPlayNowIntroPending;
}

void PlayNow_ClearIntroPending(void) {
    gbPlayNowIntroPending = 0;
}

// The challenge restarts (the restart command, after GM_RestartHole): a restart is flagged
// (gbPlayNowRestarting: the hole counts as finished and the game as not, until
// PlayNow_EndTurnEndHoleNotGame), bNextHoleSet is set, the current challenge goes back to the selected
// one, the golfer's turn is ended, the mode's hole-restart hook runs, GAMEMSG_PENDING_HOLE_RESTARTED is
// set, the new-game data is cleared and the challenge starts again (in a real-time event through
// GameModeDriverRTE_StartEvent, else PlayNow_StartChallenge); then Character_PreHoleInit.
void PlayNow_Restart(void) {
    gbPlayNowRestarting = 1;
    gpGame->bNextHoleSet = 1;
    gCurrentChallenge = gPlayNowSelectedChallenge;
    GM_EndOfGolferTurn(0);
    gpGame->pfnRestartHole();
    GameMsg_SetPending(GAMEMSG_PENDING_HOLE_RESTARTED);
    GM_ClearDataForNewGame();
    if (GM_Currently_RealtimeMode()) {
        GameModeDriverRTE_StartEvent();
    } else {
        PlayNow_StartChallenge();
    }
    Character_PreHoleInit();
}

// Mode 5's hole-finished test (pfnHoleFinished; predict 1 only asks): always over while a restart is
// pending (PlayNow_Restart), otherwise the played mode's own test.
static u8 PlayNow_HoleFinished(int PlayerID, u8 predict) {
    if (gbPlayNowRestarting) {
        return 1;
    }
    return gpfnPlayNowModeHoleFinished(PlayerID, predict);
}

// Mode 5's hook for a hole that is over while the game goes on (pfnEndTurnEndHoleNotGame): after a
// restart the end-of-hole screen is flagged pending (GUI_SetEndOfHolePending) and the restart flag
// and bDisplayScorecard (the between-holes scorecard) are cleared; otherwise the played mode's own hook runs.
static void PlayNow_EndTurnEndHoleNotGame(int PlayerID) {
    if (gbPlayNowRestarting) {
        GUI_SetEndOfHolePending();
        gbPlayNowRestarting = 0;
        gpGame->bDisplayScorecard = 0;
        return;
    }
    gpfnPlayNowModeEndTurnEndHoleNotGame(PlayerID);
}

// Challenge i's three medal rewards, bronze first.
void PlayNow_GetRewards(int i, s32* pThird, s32* pSecond, s32* pBest) {
    *pThird = gpChallengeList[i].aMedals[CHALLENGE_MEDAL_BRONZE].nReward;
    *pSecond = gpChallengeList[i].aMedals[CHALLENGE_MEDAL_SILVER].nReward;
    *pBest = gpChallengeList[i].aMedals[CHALLENGE_MEDAL_GOLD].nReward;
}

s32 PlayNow_GetNumOpponents(int i) {
    return gpChallengeList[i].nOpponents;
}

// The golfer of challenge i's CPU opponent k (0, 1; any other k gives the third).
s32 PlayNow_GetOpponent(int i, int k) {
    if (k == 0) {
        return gpChallengeList[i].aOpponents[0];
    }
    if (k == 1) {
        return gpChallengeList[i].aOpponents[1];
    }
    return gpChallengeList[i].aOpponents[2];
}

// The menus set it (FE message 694, CalendarScreen.c).
void PlayNow_SetSpecialChallenge(u8 bOn) {
    gbPlayNowSpecialChallenge = bOn;
}

// Whether the menus have set up the special challenge (PlayNow_SetSpecialChallenge). While it is set the
// loading screen uses file 2 (FEtm_StreamLoadScreen), the hole contests change (GameHoleContests.c:
// the round counts as having none, but the long drive and closest to the pin are on holes 18 and 17
// outside a playoff), a match-play challenge's playoff decides silver or bronze (PlayNow_GetMedal),
// and gold earns AWARD_SPECIAL_CHALLENGE, a trophy ball PlayNow_EndGame pays.
u8 PlayNow_IsSpecialChallenge(void) {
    return gbPlayNowSpecialChallenge;
}

// Makes the next hole rainy at strength fAmount (kept to 0.1..1 when applied), whatever the weather
// option. A challenge with bRain passes its fRainStrength (PlayNow_ApplyChallengeSetup); a
// replay passes its saved amount (GameMode_Replay.c).
void PlayNow_ForceWeather(f32 fAmount) {
    gpWeatherMgr->bForceRain = 1;
    gpWeatherMgr->fStrength = fAmount;
}

// Sends game message 18 with player nPlayer. The timed modes send it when a player's turn or time
// ends (GameMode8.c, GameMode_SkillZoneTimed.c), and PlayNow_OnPause when a speed golf challenge is paused.
void PlayNow_SendMessage18(s32 nPlayer) {
    GameMsg_SendInt(18, nPlayer);
}
