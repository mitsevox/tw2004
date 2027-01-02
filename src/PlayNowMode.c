// PlayNowMode.c: game mode 5, the Play Now challenges. Its data is the 'PLY ' stream object,
// DATA\PLAYNOW_GC.BIN: 83 challenges of 0x80 bytes (Challenge, include/game/modes/challenge.h),
// with their names and descriptions in 'PLYs' (PLAYNOW.STR) and their ball spots in the course's
// objects. The challenges come in 29 groups, one per entry of the Play Now menu ("Lucky 7", "2 Down
// Comeback"); a group is played as one or more challenges in a row, each a round set up in another
// game mode (stroke, match, skins, speed golf, a target game) with a target score, and it earns one
// of three medals, the best kept per group in the save profile, with money and trophy balls. Mode 5
// runs the played mode with its own callbacks wrapped around that mode's. The ladder
// (LadderedMode.c) plays some of these challenges as events, and the real-time events (mode 24,
// GameModeDriver_RealTimeEvents.c) play their own list of 111 through this code.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/modes/challenge.h"
#include "game/earnings.h"

// gSession.options.nWeather saved while a challenge runs
s32 gPlayNowSavedOptionC = WEATHER_OPTION_MODE_CLEAR;
Challenge* gChallengeList = gPlayNowChallenges; // the list being played (mode 24 swaps in its own)
s32 gNumChallenges = 83;                // its length

Challenge  gPlayNowChallenges[83];      // mode 5's own challenges ('PLY ')
ChallengeSpot gPlayNowBallSpots[83];    // where each places the ball (DYNOBJ_TYPE_BALL_SPOT)

// The played mode's own callbacks, kept by PlayNow_StartChallenge while mode 5's stand in for them.
void (*gPlayNowModeShutdown)(void);                             // pfnShutdown (called once)
void (*gPlayNowModeEndGame)(void);                              // pfnEndGame
void (*gPlayNowModeHoleStart)(void);                            // pfnLoadHole
u8  (*gPlayNowModeGameFinished)(u8 bCheck);                     // pfnGameFinished
u8 (*gPlayNowModeHoleFinished)(int nPlayer, u8 bCheck);         // pfnHoleFinished
void (*gPlayNowModeHoleOver)(int nPlayer);                      // pfnEndTurnEndHoleNotGame
u8 gPlayNowIntroPending;                // the group's intro message is still to be shown
char* gPlayNowText;                     // the 'PLYs' text block (group names and descriptions)
// The group's totals over the challenges played so far (PlayNow_GetMedal judges them).
s32 gPlayNowGroupStrokes;               // strokes
s32 gPlayNowGroupPar;                   // par of the holes played
s32 gPlayNowGroupHoles;                 // holes played
s32 gPlayNowGroupTime;                  // Player.timetaken summed: speed golf's hole times
u8 gPlayNowRestarting;                  // a restart is pending (PlayNow_Restart .. PlayNow_HoleOver)
u8 gPlayNowCalendarFlag;                // set by the calendar screen (PlayNow_GetCalendarFlag)
u8 gPlayNowChallengeRunning;            // PlayNow_IsChallengeRunning
s32 gPlayNowSelectedChallenge;          // the challenge a restart goes back to
s32 gCurChallenge;                      // the current challenge, an index into gChallengeList
s32 gPlayNowSavedWind;                  // gSession.options.nWind saved while a challenge runs

static void PlayNow_LoadPLYFromStream(TStreamData* pObject);

static int   PlayNow_GetChallengeTarget(int i);
static void  PlayNow_ApplyChallengeSetup(void);
static void  PlayNow_Shutdown(void);
static void  PlayNow_HoleStart(void);
static void  PlayNow_EndGame(void);
static void  PlayNow_HoleOver(int nPlayer);
static void  PlayNow_LoadPLYsFromStream(TStreamData* pObject);
static int   PlayNow_GetGroupTarget(int iUnused);
static void  PlayNow_QueueMedalMessage(int nMedal);
static u8    PlayNow_HasAllMedals(int nProfile);
static u8    PlayNow_GameFinished(u8 bCheck);
static int   PlayNow_CountGroupChallenges(int nGroup);
static u8 PlayNow_HoleFinished(int nPlayer, u8 bCheck);

// The group of the current challenge.
s32 PlayNow_GetCurrentGroup(void) {
    return gChallengeList[gCurChallenge].nGroup;
}

// The index in the list being played of group nGroup's first challenge; 0, not -1, when the list has
// no such group.
int PlayNow_GetGroupFirstChallenge(int nGroup) {
    int i;
    int nFirst = 0;
    for (i = 0; i < gNumChallenges; i++) {
        if (nGroup == gChallengeList[i].nGroup) {
            nFirst = i;
            break;
        }
    }
    return nFirst;
}

// Game mode 5 (the Play Now challenges) starts, from GM_SetModeType: its own shutdown, hole-start,
// end-game, hole-finished and hole-over callbacks go in, nMaxGolfers and nMinGolfers become 1, no restart is
// pending, and the challenge list goes back to the mode's own 83 (gPlayNowChallenges; mode 24 swaps
// in its own with PlayNow_SetChallengeList).
void PlayNow_Init(void) {
    gpGame->pfnInit = PlayNow_Init;
    gpGame->pfnShutdown = PlayNow_Shutdown;
    gpGame->pfnLoadHole = PlayNow_HoleStart;
    gpGame->pfnEndGame = PlayNow_EndGame;
    gpGame->pfnHoleFinished = PlayNow_HoleFinished;
    gpGame->pfnEndTurnEndHoleNotGame = PlayNow_HoleOver;
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gPlayNowRestarting = 0;
    gChallengeList = gPlayNowChallenges;
    gNumChallenges = 83;
}

// Mode 5's shutdown (pfnShutdown): the played mode's own shutdown runs once (then it is forgotten),
// nMaxGolfers and nMinGolfers go back to 1, the options nWeather and wind that PlayNow_StartChallenge saved
// are put back, and no challenge is running any more (PlayNow_IsChallengeRunning).
static void PlayNow_Shutdown(void) {
    if (gPlayNowModeShutdown) {
        gPlayNowModeShutdown();
        gPlayNowModeShutdown = NULL;
    }
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gSession.options.nWeather = gPlayNowSavedOptionC;
    gSession.options.nWind = gPlayNowSavedWind;
    gPlayNowChallengeRunning = 0;
}

// Mode 5's part of a round's teardown (GM_DeInitModule, after the mode's shutdown); empty in this
// build.
void PlayNow_DeInit(void) {
}

// A DYNOBJ_TYPE_BALL_SPOT actor, from the 'Cact' handler (Kernel_DownloadActors): the spot where
// challenge nChallenge (1-based; 84 and up are ignored) places the ball is copied into
// gPlayNowBallSpots, and the object is freed.
void PlayNow_LoadBallSpot(void* pObj) {
    ChallengeSpotRecord* pRecord = *(ChallengeSpotRecord**)pObj;
    int i = pRecord->nChallenge - 1;
    if (i < 83) {
        gPlayNowBallSpots[i].fX = pRecord->v[0];
        gPlayNowBallSpots[i].fY = pRecord->v[1];
        gPlayNowBallSpots[i].fZ = pRecord->v[2];
    }
    Circular_MemFreeFunc(pObj);
}

// Selects challenge nChallenge (a 0-based index into gChallengeList) as the current one and as the
// one a restart goes back to (PlayNow_Restart). The menu (FE_MessageTable.c), the ladder
// (GameMode4_StartEvent) and the real-time events (GameModeDriverRTE_StartEvent) call it.
void PlayNow_SelectChallenge(s32 nChallenge) {
    gCurChallenge = nChallenge;
    gPlayNowSelectedChallenge = nChallenge;
}

// Selects the first challenge of group nGroup (challenge 0 when no challenge has that group) as
// current and as the restart point, as PlayNow_SelectChallenge does. A group is one entry of the
// Play Now menu, played as one or more challenges in a row; the menu's FE message passes its
// 1-based choice minus one.
void PlayNow_SelectGroup(int nGroup) {
    int i = PlayNow_GetGroupFirstChallenge(nGroup);
    gCurChallenge = i;
    gPlayNowSelectedChallenge = i;
}

// The number of challenge groups the menu lists.
s32 PlayNow_GetNumGroups(void) {
    return SAVE_NUM_CHALLENGE_GROUPS;
}

void PlayNow_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('PLY ', PlayNow_LoadPLYFromStream);
    Stream_RegisterLoadChunkCallback('PLYs', PlayNow_LoadPLYsFromStream);
}

void PlayNow_UnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('PLY ');
    Stream_UnregisterLoadChunkCallback('PLYs');
}

// The 'PLY ' stream object (DATA\PLAYNOW_GC.BIN): the 83 challenges, copied into
// gPlayNowChallenges.
static void PlayNow_LoadPLYFromStream(TStreamData* pObject) {
    Stream_StreamLoadFixedSize(pObject, sizeof(gPlayNowChallenges), gPlayNowChallenges);
}

// The 'PLYs' stream object (PLAYNOW.STR): the groups' names and descriptions, the text block
// Challenge.nGroupName and nGroupDesc are offsets into, copied into a new 16-byte aligned block at
// gPlayNowText; the stream's copy is freed. An empty object leaves gPlayNowText as it was.
static void PlayNow_LoadPLYsFromStream(TStreamData* pObject) {
    void* pData;
    u32 nSize = Stream_StreamLoadVariableSize(pObject, &pData);
    if (nSize) {
        gPlayNowText = Mem_AllocFunc(nSize, 0x10, 1);
        Mem_cpy(gPlayNowText, pData, nSize);
        Circular_MemFreeFunc(pObject);
    }
}

// The current challenge (gCurChallenge) starts. The options nWeather and wind are saved
// (gPlayNowSavedOptionC, gPlayNowSavedWind), the new-game data cleared, player 0's active profile
// gets bChanged set, and the challenge's game mode is set (GM_SetModeType fills that mode's
// callbacks); the challenge now counts as running. Then its course, hole set and hole (1-based; a
// one-hole challenge selects it alone; not set for the par-5/4/3 and GM_HOLES_ALL_ALT hole sets), the holes
// before it deselected, its tee set for everyone, its pin set (nPins - 1; nPins 0 gives nPinSet -1
// and pin set 0), and player 0 plus up to three CPU opponents (one playing player 0's golfer in the
// same look gets the next of four looks). The holes before the challenge hole get player 0's scores
// by nTargetKind: 0 none; 1 a one-hole challenge carries nTargetBase as strokes, else pars nudged
// at random to total nTargetBase; 2 pars nudged at random to nTargetBase over par (a one-hole
// challenge carries it, counting one hole); 3/4/5 birdie/par/bogey on each; 7 with match scoring
// (gpGame->nScoringType GM_SCORING_HOLES_WON) holes won at random until the margin is nTargetBase
// (negative: the opponent's), with stroke scoring everyone on par and player 0 nudged to
// nTargetBase over. The challenge hole starts at a score by nHoleKind: 0 none, 1 nHoleExtra, 2 par
// plus nHoleExtra, 3/4/5 birdie/par/bogey. Options nWeather becomes 3 when bForceWeather is set,
// else 0; no mulligans; the challenge's wind. The first challenge of its group starts the group
// totals (gPlayNowGroupStrokes, Par, Holes, Time) and flags the group's intro
// (gPlayNowIntroPending); a later one adds to them. Last, the played mode's shutdown, end game,
// hole start, game finished, hole finished and hole-over callbacks are kept (gPlayNowMode*) and
// mode 5's go in their place.
void PlayNow_StartChallenge(void) {
    int h;
    int nSum;
    int nSum0;
    int nDiff;
    int i;
    int nStrokes;
    int nPar;
    int nHoles;
    u8 bFound;
    gPlayNowSavedOptionC = gSession.options.nWeather;
    gPlayNowSavedWind = gSession.options.nWind;
    GM_ClearDataForNewGame();
    if (gpSaveData[gPlayers[0].PlayerID].bActive) {
        gpSaveData[gPlayers[0].PlayerID].bChanged = 1;
    }
    GM_SetModeType(gChallengeList[gCurChallenge].nMode);
    gPlayNowChallengeRunning = 1;
    GM_SetCurrentCourse(gChallengeList[gCurChallenge].nCourse);
    GM_SelectHoleSet(gChallengeList[gCurChallenge].nType);
    if (gChallengeList[gCurChallenge].nType == GM_HOLES_NONE) {
        GM_SelectSingleHole(gChallengeList[gCurChallenge].nHole - 1);
    }
    if (gChallengeList[gCurChallenge].nType != GM_HOLES_PAR5S &&
        gChallengeList[gCurChallenge].nType != GM_HOLES_PAR4S &&
        gChallengeList[gCurChallenge].nType != GM_HOLES_PAR3S &&
        gChallengeList[gCurChallenge].nType != GM_HOLES_ALL_ALT) {
        GM_SetCurrentHole(gChallengeList[gCurChallenge].nHole - 1);
    }
    for (h = 0; h < gChallengeList[gCurChallenge].nHole - 1; h++) {
        gpGame->bHoleSelected[h] = 0;
    }
    gSession.nTeeSet[0] = gChallengeList[gCurChallenge].nTeeSet;
    if (gChallengeList[gCurChallenge].nPins) {
        gSession.nPinSet = gChallengeList[gCurChallenge].nPins - 1;
        for (h = 0; h < 18; h++) {
            gpGame->nPinSet[h] = gSession.nPinSet;
        }
    } else {
        gSession.nPinSet = PIN_SET_NONE;
        for (h = 0; h < 18; h++) {
            gpGame->nPinSet[h] = 0;
        }
    }
    gNumPlayersSetUp = 1;
    Session_SetNumberOfPlayers(gChallengeList[gCurChallenge].nOpponents + 1);
    if (gChallengeList[gCurChallenge].nOpponents > 0) {
        Session_SetGolfer(gChallengeList[gCurChallenge].aOpponent[0], 1);
        gSession.nController[1] = PLR_CONTROLLER_AI_e;
        gSession.nTeeSet[1] = gChallengeList[gCurChallenge].nTeeSet;
        gNumPlayersSetUp = 2;
        if (gSession.nGolfer[0] == gSession.nGolfer[1] &&
            gSession.aCharacterStyles[0].nShirt == gSession.aCharacterStyles[1].nShirt) {
            gSession.aCharacterStyles[1].nShirt++;
            if (gSession.aCharacterStyles[1].nShirt >= NUM_SHIRTS) {
                gSession.aCharacterStyles[1].nShirt = 0;
            }
        }
    }
    if (gChallengeList[gCurChallenge].nOpponents > 1) {
        Session_SetGolfer(gChallengeList[gCurChallenge].aOpponent[1], 2);
        gSession.nController[2] = PLR_CONTROLLER_AI_e;
        gSession.nTeeSet[2] = gChallengeList[gCurChallenge].nTeeSet;
        gNumPlayersSetUp = 3;
        if (gSession.nGolfer[0] == gSession.nGolfer[2] &&
            gSession.aCharacterStyles[0].nShirt == gSession.aCharacterStyles[2].nShirt) {
            gSession.aCharacterStyles[2].nShirt++;
            if (gSession.aCharacterStyles[2].nShirt >= NUM_SHIRTS) {
                gSession.aCharacterStyles[2].nShirt = 0;
            }
        }
    }
    if (gChallengeList[gCurChallenge].nOpponents > 2) {
        Session_SetGolfer(gChallengeList[gCurChallenge].aOpponent[2], 3);
        gSession.nController[3] = PLR_CONTROLLER_AI_e;
        gSession.nTeeSet[3] = gChallengeList[gCurChallenge].nTeeSet;
        gNumPlayersSetUp = 4;
        if (gSession.nGolfer[0] == gSession.nGolfer[3] &&
            gSession.aCharacterStyles[0].nShirt == gSession.aCharacterStyles[3].nShirt) {
            gSession.aCharacterStyles[3].nShirt++;
            if (gSession.aCharacterStyles[3].nShirt >= NUM_SHIRTS) {
                gSession.aCharacterStyles[3].nShirt = 0;
            }
        }
    }
    nStrokes = 0;
    nPar = 0;
    nHoles = 0;
    switch (gChallengeList[gCurChallenge].nTargetKind) {
    case 0:
        for (h = 0; h < GM_GetCurrentHoleIndex(); h++) {
            gPlayers[0].strokes[h] = 0;
        }
        break;
    case 1:
        if (gChallengeList[gCurChallenge].nType == GM_HOLES_NONE) {
            for (h = 0; h < GM_GetCurrentHoleIndex(); h++) {
                gPlayers[0].strokes[h] = 0;
            }
            nPar = 0;
            nHoles = 0;
            nStrokes = gChallengeList[gCurChallenge].nTargetBase;
        } else {
            nSum0 = 0;
            for (h = 0; h < GM_GetCurrentHoleIndex(); h++) {
                gPlayers[0].strokes[h] = GM_GetHoleIndexPar(h);
                nSum0 += gPlayers[0].strokes[h];
            }
            nDiff = gChallengeList[gCurChallenge].nTargetBase - nSum0;
            while (nDiff != 0) {
                h = Misc_RandFunc(RANDOM_GAME) % (GM_GetCurrentHoleIndex() + 1);
                if (nDiff < 0) {
                    if (gPlayers[0].strokes[h] > GM_GetHoleIndexPar(h) - 1) {
                        gPlayers[0].strokes[h]--;
                    }
                } else if (gPlayers[0].strokes[h] < GM_GetHoleIndexPar(h) + 1) {
                    gPlayers[0].strokes[h]++;
                }
                nSum = 0;
                for (h = 0; h < GM_GetCurrentHoleIndex(); h++) {
                    nSum += gPlayers[0].strokes[h];
                }
                nDiff = gChallengeList[gCurChallenge].nTargetBase - nSum;
            }
        }
        break;
    case 2:
        if (gChallengeList[gCurChallenge].nType == GM_HOLES_NONE) {
            for (h = 0; h < GM_GetCurrentHoleIndex(); h++) {
                gPlayers[0].strokes[h] = 0;
            }
            nPar = 0;
            nHoles = 1;
            nStrokes = gChallengeList[gCurChallenge].nTargetBase;
        } else {
            nSum0 = 0;
            for (h = 0; h < GM_GetCurrentHoleIndex(); h++) {
                gPlayers[0].strokes[h] = GM_GetHoleIndexPar(h);
                nSum0 += gPlayers[0].strokes[h];
            }
            nDiff = gChallengeList[gCurChallenge].nTargetBase;
            while (nDiff != 0) {
                h = Misc_RandFunc(RANDOM_GAME) % (GM_GetCurrentHoleIndex() + 1);
                if (nDiff < 0) {
                    if (gPlayers[0].strokes[h] > GM_GetHoleIndexPar(h) - 1) {
                        gPlayers[0].strokes[h]--;
                    }
                } else if (gPlayers[0].strokes[h] < GM_GetHoleIndexPar(h) + 1) {
                    gPlayers[0].strokes[h]++;
                }
                nSum = 0;
                for (h = 0; h < GM_GetCurrentHoleIndex(); h++) {
                    nSum += gPlayers[0].strokes[h];
                }
                nDiff = gChallengeList[gCurChallenge].nTargetBase - (nSum - nSum0);
            }
        }
        break;
    case 3:
        for (h = 0; h < GM_GetCurrentHoleIndex(); h++) {
            gPlayers[0].strokes[h] = GM_GetHoleIndexPar(h) - 1;
        }
        break;
    case 4:
        for (h = 0; h < GM_GetCurrentHoleIndex(); h++) {
            gPlayers[0].strokes[h] = GM_GetHoleIndexPar(h);
        }
        break;
    case 5:
        for (h = 0; h < GM_GetCurrentHoleIndex(); h++) {
            gPlayers[0].strokes[h] = GM_GetHoleIndexPar(h) + 1;
        }
        break;
    case 7:
        if (gpGame->nScoringType == GM_SCORING_HOLES_WON) {
            nDiff = gChallengeList[gCurChallenge].nTargetBase;
            while (nDiff != 0) {
                h = Misc_RandFunc(RANDOM_GAME) % (GM_GetCurrentHoleIndex() + 1);
                if (nDiff < 0) {
                    if (gPlayers[0].modepoints[h] == 0 && gPlayers[1].modepoints[h] == 0) {
                        nDiff++;
                        gPlayers[1].modepoints[h] = 1;
                        gPlayers[1].matchwins++;
                    }
                } else if (gPlayers[0].modepoints[h] == 0 && gPlayers[1].modepoints[h] == 0) {
                    nDiff--;
                    gPlayers[0].modepoints[h] = 1;
                    gPlayers[0].matchwins++;
                }
            }
        }
        if (gpGame->nScoringType == GM_SCORING_STROKES) {
            nSum0 = 0;
            for (h = 0; h < GM_GetCurrentHoleIndex(); h++) {
                gPlayers[0].strokes[h] = GM_GetHoleIndexPar(h);
                nSum0 += gPlayers[0].strokes[h];
                for (i = 1; i < gNumPlayersSetUp; i++) {
                    gPlayers[(u32)i].strokes[h] = GM_GetHoleIndexPar(h);
                }
            }
            nDiff = gChallengeList[gCurChallenge].nTargetBase;
            while (nDiff != 0) {
                i = Misc_RandFunc(RANDOM_GAME) % (GM_GetCurrentHoleIndex() + 1);
                if (nDiff < 0) {
                    if (gPlayers[0].strokes[i] > GM_GetHoleIndexPar(i) - 1) {
                        gPlayers[0].strokes[i]--;
                    }
                } else if (gPlayers[0].strokes[i] < GM_GetHoleIndexPar(i) + 1) {
                    gPlayers[0].strokes[i]++;
                }
                nSum = 0;
                for (h = 0; h < GM_GetCurrentHoleIndex(); h++) {
                    nSum += gPlayers[0].strokes[h];
                }
                nDiff = gChallengeList[gCurChallenge].nTargetBase - (nSum - nSum0);
            }
        }
        break;
    }
    switch (gChallengeList[gCurChallenge].nHoleKind) {
    case 0:
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = 0;
        break;
    case 1:
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = gChallengeList[gCurChallenge].nHoleExtra;
        break;
    case 2:
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = gChallengeList[gCurChallenge].nHoleExtra
                + GM_GetCurrentHolePar();
        break;
    case 3:
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = GM_GetCurrentHolePar() - 1;
        break;
    case 4:
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = GM_GetCurrentHolePar();
        break;
    case 5:
        gPlayers[0].strokes[GM_GetCurrentHoleIndex()] = GM_GetCurrentHolePar() + 1;
        break;
    }
    if (gChallengeList[gCurChallenge].bForceWeather) {
        gSession.options.nWeather = WEATHER_OPTION_RAIN;
    } else {
        gSession.options.nWeather = WEATHER_OPTION_CLEAR;
    }
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gSession.options.nWind = gChallengeList[gCurChallenge].nWind;
    bFound = 0;
    for (i = gCurChallenge - 1; i >= 0; i--) {
        if (gChallengeList[i].nGroup == gChallengeList[gCurChallenge].nGroup) {
            bFound = 1;
        }
    }
    if (!bFound) {
        gPlayNowGroupStrokes = nStrokes;
        gPlayNowGroupPar = nPar;
        gPlayNowGroupHoles = nHoles;
        gPlayNowGroupTime = 0;
        gPlayNowIntroPending = 1;
    } else {
        gPlayNowGroupStrokes += nStrokes;
        gPlayNowGroupPar += nPar;
        gPlayNowGroupHoles += nHoles;
    }
    gPlayNowModeShutdown = gpGame->pfnShutdown;
    gPlayNowModeEndGame = gpGame->pfnEndGame;
    gPlayNowModeHoleStart = gpGame->pfnLoadHole;
    gPlayNowModeGameFinished = gpGame->pfnGameFinished;
    gPlayNowModeHoleFinished = gpGame->pfnHoleFinished;
    gPlayNowModeHoleOver = gpGame->pfnEndTurnEndHoleNotGame;
    gpGame->pfnShutdown = PlayNow_Shutdown;
    gpGame->pfnEndGame = PlayNow_EndGame;
    gpGame->pfnLoadHole = PlayNow_HoleStart;
    gpGame->pfnGameFinished = PlayNow_GameFinished;
    gpGame->pfnHoleFinished = PlayNow_HoleFinished;
    gpGame->pfnEndTurnEndHoleNotGame = PlayNow_HoleOver;
}

// Mode 5's hole start (pfnLoadHole, from GM_InitForHole): the between-holes scorecard is turned on
// (bDisplayScorecard), the played mode's own hole start runs, then the challenge's ball spot, bag
// and weather go in (PlayNow_ApplyChallengeSetup).
static void PlayNow_HoleStart(void) {
    gpGame->bDisplayScorecard = 1;
    gPlayNowModeHoleStart();
    PlayNow_ApplyChallengeSetup();
}

// Mode 5's game-over test (pfnGameFinished; bCheck 1 only asks). Never over while a restart is
// pending. When the played mode says its game is over, the round's selected holes are added to the
// group totals (strokes, par, hole count, time timetaken), the hole set goes back to none, and if a later
// challenge in the list has the same group, the game is not over: with bCheck that is all,
// otherwise that challenge becomes current and starts (in a real-time event as mode 24 through
// GameModeDriverRTE_StartNextChallenge, else as mode 5 through PlayNow_StartChallenge) and bNextHoleSet is
// set. 1 only after the group's last challenge. The totals are added even when bCheck only asks.
static u8 PlayNow_GameFinished(u8 bCheck) {
    int h;
    int nStrokes;
    int i;
    if (gPlayNowRestarting) {
        return 0;
    }
    if (gPlayNowModeGameFinished(bCheck)) {
        nStrokes = 0;
        for (h = 0; h < 18; h++) {
            if (gpGame->bHoleSelected[h]) {
                nStrokes += gPlayers[0].strokes[h];
                gPlayNowGroupPar += GM_GetHoleIndexPar(h);
                gPlayNowGroupHoles++;
                gPlayNowGroupTime += gPlayers[0].timetaken[h];
            }
        }
        gPlayNowGroupStrokes += nStrokes;
        GM_SelectHoleSet(GM_HOLES_NONE);
        for (i = gCurChallenge + 1; i < gNumChallenges; i++) {
            if (gChallengeList[i].nGroup == gChallengeList[gCurChallenge].nGroup) {
                if (bCheck) {
                    return 0;
                }
                gCurChallenge = i;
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

// The current challenge's hole setup (PlayNow_HoleStart): with bPlaceBall, player 0's ball starts
// at the challenge's spot (gPlayNowBallSpots), dropped to the ground; a nonzero nClubBits replaces
// player 0's bag (clubAvailable): the putter always, then a club a bit, from bit 0: the first driver,
// the 3-, 5- and 7-woods, the 1- to 9-irons, the pitching, approach, sand and lob wedges; with
// bForceWeather the weather amount fWeatherAmount is forced (PlayNow_ForceWeather).
static void PlayNow_ApplyChallengeSetup(void) {
    f32 v[4];
    if (gChallengeList[gCurChallenge].bPlaceBall) {
        v[0] = gPlayNowBallSpots[gCurChallenge].fX;
        v[1] = gPlayNowBallSpots[gCurChallenge].fY;
        v[2] = gPlayNowBallSpots[gCurChallenge].fZ;
        v[3] = 1.0f;
        Physics_InitBall(&gPlayers[0].ball, v, 0);
        Physics_DropBall(&gPlayers[0].ball, v);
        LLMath_CopyVec(v, gPlayers[0].Pos);
    }
    if (gChallengeList[gCurChallenge].nClubBits) {
        gPlayers[0].data.clubAvailable = 1 << CLUB_PUTTER_e;
        if (gChallengeList[gCurChallenge].nClubBits & 1) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_DRIVER1_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 2) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_3WOOD_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 4) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_5WOOD_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 8) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_7WOOD_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x10) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_1IRON_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x20) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_2IRON_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x40) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_3IRON_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x80) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_4IRON_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x100) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_5IRON_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x200) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_6IRON_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x400) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_7IRON_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x800) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_8IRON_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x1000) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_9IRON_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x2000) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_PITCHINGWEDGE_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x4000) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_APPROACHWEDGE_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x8000) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_SANDWEDGE_e;
        }
        if (gChallengeList[gCurChallenge].nClubBits & 0x10000) {
            gPlayers[0].data.clubAvailable |= 1 << CLUB_LOBWEDGE_e;
        }
    }
    if (gChallengeList[gCurChallenge].bForceWeather) {
        PlayNow_ForceWeather(gChallengeList[gCurChallenge].fWeatherAmount);
    }
}

// Per medal (0..2): three messages to pick from.
s32 gPlayNowMedalMessages[CHALLENGE_NUM_MEDALS][3] = {
    {0, 1, 2},
    {3, 4, 5},
    {6, 7, 8},
};

// Queues a message for medal nMedal (0 best .. 2): one of its three in gPlayNowMedalMessages, picked at
// random.
static void PlayNow_QueueMedalMessage(int nMedal) {
    s32 nMsg = gPlayNowMedalMessages[nMedal][Misc_RandFunc(RANDOM_GAME) % 3];
    GUI_QueUIMessageMessage(GUI_QUEUE_MEDAL, nMsg, 0, 0);
}

// Mode 5's end of game (pfnEndGame): the played mode's own end game runs first. Then, outside a
// real-time event and a ladder event, when a medal is earned (PlayNow_GetMedal, not 3): it is saved
// with today's date if it beats the profile's best for the group, and the medal's message is
// queued; for an active profile the medal's reward goes through
// GM_Earnings_ComputeTOURCardModifiers, its payout message (0x6F, 0x70, 0x71 by medal) is queued
// when it is not 0, and it is paid. Then two trophy balls, each paid (message, money, and counted
// in money.trophyBallMoneyThisCourse) only when newly given: 0x1C when the calendar flag is set and
// award 0x1C is earned (a best medal, Earnings.c), and 0xC once the profile has a medal in every
// group (PlayNow_HasAllMedals).
static void PlayNow_EndGame(void) {
    s32 aOut[18];               // the payout's breakdown, handed on as a CourseMoneyTracking
    int nReward;
    int nMedal;
    int nProfile;
    int nMoney;
    gPlayNowModeEndGame();
    if (!GM_Currently_RealtimeMode()) {
        nMedal = PlayNow_GetMedal();
        if (!GameMode4_IsEventRunning() && nMedal != CHALLENGE_MEDAL_NONE) {
            if (nMedal < gpSaveData[gPlayers[0].PlayerID].aMedal[PlayNow_GetCurrentGroup()]) {
                gpSaveData[gPlayers[0].PlayerID].aMedal[PlayNow_GetCurrentGroup()] = nMedal;
                gpSaveData[gPlayers[0].PlayerID].aMedalDate[PlayNow_GetCurrentGroup()] = CalDate_GetToday();
            }
            switch (nMedal) {
            case CHALLENGE_MEDAL_GOLD:
                nReward = gChallengeList[gCurChallenge].aMedal[CHALLENGE_MEDAL_GOLD].nReward;
                break;
            case CHALLENGE_MEDAL_SILVER:
                nReward = gChallengeList[gCurChallenge].aMedal[CHALLENGE_MEDAL_SILVER].nReward;
                break;
            case CHALLENGE_MEDAL_BRONZE:
                nReward = gChallengeList[gCurChallenge].aMedal[CHALLENGE_MEDAL_BRONZE].nReward;
                break;
            }
            PlayNow_QueueMedalMessage(nMedal);
            nProfile = gPlayers[0].PlayerID;
            if (gpSaveData[nProfile].bActive) {
                nMoney = GM_Earnings_ComputeTOURCardModifiers(nReward, 0, (CourseMoneyTracking*)aOut);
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
                GM_Earnings_AwardMoney(0, nMoney, (CourseMoneyTracking*)aOut);
                if (PlayNow_GetCalendarFlag() && Earnings_IsTourAwardEarned(0, 0x1C)
                    && GM_Earnings_AwardTrophyBall(0, 0x1C)) {
                    GUI_QueUIMessageMessage(GUI_QUEUE_TOUR_AWARD, 0x1C, gEarningsTable.nCalendarMedalPrize,
                                            nProfile);
                    GM_Earnings_AwardMoney(0, gEarningsTable.nCalendarMedalPrize, 0);
                    gPlayers[0].money.trophyBallMoneyThisCourse += gEarningsTable.nCalendarMedalPrize;
                }
                if (PlayNow_HasAllMedals(nProfile) && GM_Earnings_AwardTrophyBall(0, 0xC)) {
                    GUI_QueUIMessageMessage(GUI_QUEUE_TROPHY, 0xC, gEarningsTable.nAllMedalsPrize, nProfile);
                    GM_Earnings_AwardMoney(0, gEarningsTable.nAllMedalsPrize, 0);
                    gPlayers[0].money.trophyBallMoneyThisCourse += gEarningsTable.nAllMedalsPrize;
                }
            }
        }
    }
}

// Whether profile nProfile has a medal in every challenge group (no aMedal is 3) and a TOUR card
// (level 1 or more).
static u8 PlayNow_HasAllMedals(int nProfile) {
    SaveProfile* p = &gpSaveData[nProfile];
    int i;
    if (p->nTourCardLevel < 1) {
        return 0;
    }
    for (i = 0; i < SAVE_NUM_CHALLENGE_GROUPS; i++) {
        if (p->aMedal[i] == CHALLENGE_MEDAL_NONE) {
            return 0;
        }
    }
    return 1;
}

// Plays challenges from another list of nCount: mode 24 passes its 111 (gRTEs.aChallenges);
// PlayNow_Init puts the mode's own 83 back.
void PlayNow_SetChallengeList(Challenge* pList, s32 nCount) {
    gChallengeList = pList;
    gNumChallenges = nCount;
}

// Whether one of the mode's challenges is being played (set when it starts, cleared when it ends).
u8 PlayNow_IsChallengeRunning(void) {
    return gPlayNowChallengeRunning;
}

// The medal the current challenge has earned: the first of 0 (best), 1, 2 whose rule
// (aMedal[m].nRule; 0 never passes) holds against its mark, else 3 (none). With nScoring 0 the
// group's totals so far are judged: 1 strokes plus nTargetBase at most the mark; 2 strokes over par
// at most the mark; 3/4/5 birdie, par or bogey golf over the holes played; 6 the total time (timetaken)
// under the mark; 7 in match scoring (gpGame->nScoringType GM_SCORING_HOLES_WON) a margin of holes
// won of at least the mark (with the calendar flag a playoff gives 1 if player 0 has won more
// holes, else 2; without it a playoff counts only for mark 0 and a lead), in stroke scoring player
// 1's strokes minus player 0's at most the mark; 8 more skins than every opponent and at most the
// mark in playoff holes (nPlayoffHoles); 9 in a skill zone game at least the mark in points
// (totalMoney). With nScoring 1 this hole alone: 1 strokes at most the mark, 2 over par at
// most the mark, 3/4/5 birdie, par or bogey or better, 6 as above, 7 a playoff player 0 leads gives
// 2, else the margin, 9 as above.
int PlayNow_GetMedal(void) {
    int m;
    int nRule;
    int nMark;
    int nStrokes;
    int nTime;
    int nSum;
    int nPar;
    int nHoles;
    u8 bBest;
    int i;
    int nPlayoff;
    for (m = 0; m < CHALLENGE_NUM_MEDALS; m++) {
        switch (m) {
        case CHALLENGE_MEDAL_GOLD:
            nRule = gChallengeList[gCurChallenge].aMedal[CHALLENGE_MEDAL_GOLD].nRule;
            nMark = gChallengeList[gCurChallenge].aMedal[CHALLENGE_MEDAL_GOLD].nMark;
            break;
        case CHALLENGE_MEDAL_SILVER:
            nRule = gChallengeList[gCurChallenge].aMedal[CHALLENGE_MEDAL_SILVER].nRule;
            nMark = gChallengeList[gCurChallenge].aMedal[CHALLENGE_MEDAL_SILVER].nMark;
            break;
        case CHALLENGE_MEDAL_BRONZE:
            nRule = gChallengeList[gCurChallenge].aMedal[CHALLENGE_MEDAL_BRONZE].nRule;
            nMark = gChallengeList[gCurChallenge].aMedal[CHALLENGE_MEDAL_BRONZE].nMark;
            break;
        }
        switch (gChallengeList[gCurChallenge].nScoring) {
        case 0:
            nStrokes = gPlayNowGroupStrokes;
            nPar = gPlayNowGroupPar;
            nHoles = gPlayNowGroupHoles;
            nTime = gPlayNowGroupTime;
            switch (nRule) {
            case 1:
                if (nStrokes + gChallengeList[gCurChallenge].nTargetBase <= nMark) {
                    return m;
                }
                break;
            case 2:
                if (nStrokes - nPar <= nMark) {
                    return m;
                }
                break;
            case 3:
                if (nStrokes <= nPar - nHoles) {
                    return m;
                }
                break;
            case 4:
                if (nStrokes <= nPar) {
                    return m;
                }
                break;
            case 5:
                if (nStrokes <= nPar + nHoles) {
                    return m;
                }
                break;
            case 6:
                if (nTime < nMark) {
                    return m;
                }
                break;
            case 7:
                if (gpGame->nScoringType == GM_SCORING_HOLES_WON) {
                    if (PlayNow_GetCalendarFlag()) {
                        if (gpGame->bInPlayoff) {
                            nPlayoff = CHALLENGE_MEDAL_BRONZE;
                            if (gPlayers[0].matchwins > gPlayers[1].matchwins) {
                                nPlayoff = CHALLENGE_MEDAL_SILVER;
                            }
                            return nPlayoff;
                        }
                        if (gPlayers[0].matchwins - gPlayers[1].matchwins >= nMark) {
                            return m;
                        }
                    } else if (gpGame->bInPlayoff) {
                        if (nMark == 0 && gPlayers[0].matchwins > gPlayers[1].matchwins) {
                            return m;
                        }
                    } else if (gPlayers[0].matchwins - gPlayers[1].matchwins >= nMark) {
                        return m;
                    }
                }
                if (gpGame->nScoringType == GM_SCORING_STROKES) {
                    if (gSession.nNumPlayers > 1) {
                        nSum = 0;
                        for (i = 0; i < 18; i++) {
                            if (gpGame->bHoleSelected[i]) {
                                nSum += gPlayers[1].strokes[i];
                            }
                        }
                    }
                    if (nSum - nStrokes <= nMark) {
                        return m;
                    }
                }
                break;
            case 8:
                bBest = 1;
                for (i = 1; i < gNumPlayersSetUp; i++) {
                    if (gPlayers[0].skinwins <= PLAYER(i)->skinwins) {
                        bBest = 0;
                    }
                }
                if (bBest && gpGame->nPlayoffHoles <= nMark) {
                    return m;
                }
                break;
            case 9:
                if (GM_Currently_SkillZoneMode() && gPlayers[0].totalMoney >= nMark) {
                    return m;
                }
                break;
            }
            break;
        case 1:
            nStrokes = gPlayers[0].strokes[GM_GetCurrentHoleIndex()];
            nPar = GM_GetCurrentHolePar();
            switch (nRule) {
            case 1:
                if (nStrokes <= nMark) {
                    return m;
                }
                break;
            case 2:
                if (nStrokes - nPar <= nMark) {
                    return m;
                }
                break;
            case 3:
                if (nStrokes <= nPar - 1) {
                    return m;
                }
                break;
            case 4:
                if (nStrokes <= nPar) {
                    return m;
                }
                break;
            case 5:
                if (nStrokes <= nPar + 1) {
                    return m;
                }
                break;
            case 6:
                if (nTime < nMark) {
                    return m;
                }
                break;
            case 7:
                if (gpGame->bInPlayoff && gPlayers[0].matchwins > gPlayers[1].matchwins) {
                    return CHALLENGE_MEDAL_BRONZE;
                }
                if (gPlayers[0].matchwins - gPlayers[1].matchwins >= nMark) {
                    return m;
                }
                break;
            case 9:
                if (GM_Currently_SkillZoneMode() && gPlayers[0].totalMoney >= nMark) {
                    return m;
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

// The mark for medal k as the UI shows it, counted from the lowest (k 0 is aMedal[2], 2 the best,
// aMedal[0]): the group's last challenge's mark minus the group's target (PlayNow_GetGroupTarget;
// taken as 0 for target kind 1, and for kind 7 in stroke play, mode 0). -1 when the current
// challenge has no such medal (its rule 0); 0 for any other k.
s32 PlayNow_GetMedalMark(int k) {
    int i;
    int nLast = gCurChallenge;
    int nTarget;
    for (i = 0; i < gNumChallenges; i++) {
        if (gChallengeList[i].nGroup == gChallengeList[gCurChallenge].nGroup && i > nLast) {
            nLast = i;
        }
    }
    nTarget = PlayNow_GetGroupTarget(gCurChallenge);
    if ((gChallengeList[gCurChallenge].nTargetKind == 7 && GM_GetModeType() == GM_Stroke_mode) ||
        gChallengeList[gCurChallenge].nTargetKind == 1) {
        nTarget = 0;
    }
    switch (k) {
    case 0:
        if (gChallengeList[gCurChallenge].aMedal[CHALLENGE_MEDAL_BRONZE].nRule == 0) {
            return -1;
        } else {
            return gChallengeList[nLast].aMedal[CHALLENGE_MEDAL_BRONZE].nMark - nTarget;
        }
    case 1:
        if (gChallengeList[gCurChallenge].aMedal[CHALLENGE_MEDAL_SILVER].nRule == 0) {
            return -1;
        } else {
            return gChallengeList[nLast].aMedal[CHALLENGE_MEDAL_SILVER].nMark - nTarget;
        }
    case 2:
        if (gChallengeList[gCurChallenge].aMedal[CHALLENGE_MEDAL_GOLD].nRule == 0) {
            return -1;
        } else {
            return gChallengeList[nLast].aMedal[CHALLENGE_MEDAL_GOLD].nMark - nTarget;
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
// group's strokes so far (not for target kind 1) plus this round's (in stroke play, mode 0, with
// target kind 7 the holes before the current one, and the current one once the scorecard is up;
// else every selected hole, or all 18 for kind 1), minus the group's targets up to this challenge
// (PlayNow_GetChallengeTarget; 0 for kind 1).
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
    for (; i <= gCurChallenge; i++) {
        if (gChallengeList[i].nGroup == gChallengeList[gCurChallenge].nGroup) {
            nTarget += PlayNow_GetChallengeTarget(i);
        }
    }
    k = 0;
    nScore = gChallengeList[gCurChallenge].nTargetKind != 1 ? gPlayNowGroupStrokes : 0;
    if (GM_GetModeType() == GM_Stroke_mode && gChallengeList[gCurChallenge].nTargetKind == 7) {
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
            if (gpGame->bHoleSelected[h] || gChallengeList[gCurChallenge].nTargetKind == 1) {
                nScore += gPlayers[0].strokes[h];
            }
        }
    }
    if (gChallengeList[gCurChallenge].nTargetKind == 1) {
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
        if (gChallengeList[i].nGroup == gChallengeList[gCurChallenge].nGroup) {
            n += PlayNow_GetChallengeTarget(i);
        }
    }
    return n;
}

// Challenge i's target score, in stroke play (game mode 0) only, else 0. For the holes before the
// challenge hole, by nTargetKind: 1 nTargetBase; 2 their par plus nTargetBase; 3/4/5 birdie, par or
// bogey on each; 7 player 1's strokes on the selected holes played so far (the current one too once
// the scorecard is up). The challenge hole adds, by nHoleKind: 1 nHoleExtra, 2 its par plus
// nHoleExtra, 3/4/5 birdie, par or bogey.
static int PlayNow_GetChallengeTarget(int i) {
    int nTarget = 0;
    int nHole = gChallengeList[i].nHole - 1;
    int k;               // a loop counter, and in case 7 the current hole once it is over
    int h;
    h = GM_GetModeType();   // h is the mode here, a hole number below
    if (h == GM_Stroke_mode) {
        switch (gChallengeList[i].nTargetKind) {
        case 1:
            nTarget = gChallengeList[i].nTargetBase;
            break;
        case 2:
            for (k = 0; k < nHole; k++) {
                nTarget += GM_GetHolePar(gChallengeList[i].nCourse, k);
            }
            nTarget += gChallengeList[i].nTargetBase;
            break;
        case 3:
            for (h = 0; h < nHole; h++) {
                nTarget += GM_GetHolePar(gChallengeList[i].nCourse, h) - 1;
            }
            break;
        case 4:
            for (h = 0; h < nHole; h++) {
                nTarget += GM_GetHolePar(gChallengeList[i].nCourse, h);
            }
            break;
        case 5:
            for (h = 0; h < nHole; h++) {
                nTarget += GM_GetHolePar(gChallengeList[i].nCourse, h) + 1;
            }
            break;
        case 7:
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
        switch (gChallengeList[i].nHoleKind) {
        case 1:
            nTarget += gChallengeList[i].nHoleExtra;
            break;
        case 2:
            nTarget += GM_GetHolePar(gChallengeList[i].nCourse, nHole) + gChallengeList[i].nHoleExtra;
            break;
        case 3:
            nTarget += GM_GetHolePar(gChallengeList[i].nCourse, nHole) - 1;
            break;
        case 4:
            nTarget += GM_GetHolePar(gChallengeList[i].nCourse, nHole);
            break;
        case 5:
            nTarget += GM_GetHolePar(gChallengeList[i].nCourse, nHole) + 1;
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
    return gPlayNowText + gPlayNowChallenges[i].nGroupName;
}

// Group nGroup's description: the text at its first challenge's nGroupDesc in the 'PLYs' block, as
// PlayNow_GetGroupName reads the name.
char* PlayNow_GetGroupDescription(int nGroup) {
    int i = PlayNow_GetGroupFirstChallenge(nGroup);
    // never -1, as in PlayNow_GetGroupName
    if (i == -1) {
        return 0;
    }
    return gPlayNowText + gPlayNowChallenges[i].nGroupDesc;
}

// The holes left in the challenge group: the selected holes after the current one, plus, when the
// group has more than one challenge, the holes of each challenge after the current one (from the
// current one itself once PlayNow_HoleFinished says the hole is over) by nType: one, 18, a nine, or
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
    if (PlayNow_CountGroupChallenges(gChallengeList[gCurChallenge].nGroup) > 1) {
        for (i = gCurChallenge + i; i < gNumChallenges; i++) {
            if (gChallengeList[i].nGroup == gChallengeList[gCurChallenge].nGroup) {
                switch (gChallengeList[i].nType) {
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
                        if (GM_GetHolePar(gChallengeList[i].nCourse, h) == 5) {
                            n++;
                        }
                    }
                    break;
                case GM_HOLES_PAR4S:
                    for (h = 0; h < 18; h++) {
                        if (GM_GetHolePar(gChallengeList[i].nCourse, h) == 4) {
                            n++;
                        }
                    }
                    break;
                case GM_HOLES_PAR3S:
                    for (h = 0; h < 18; h++) {
                        if (GM_GetHolePar(gChallengeList[i].nCourse, h) == 3) {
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
        if (nGroup == gChallengeList[i].nGroup) {
            n++;
        }
    }
    return n;
}

// Whether the challenge group's intro is still to be shown: set when the group's first challenge
// starts (PlayNow_StartChallenge); at the first swing (STATEFUNC_SwingInit) a human player gets the
// group's message and PlayNow_ClearIntroPending clears it.
u8 PlayNow_IsIntroPending(void) {
    return gPlayNowIntroPending;
}

void PlayNow_ClearIntroPending(void) {
    gPlayNowIntroPending = 0;
}

// The challenge restarts (the restart command, after GM_RestartHole): a restart is flagged
// (gPlayNowRestarting: the hole counts as finished and the game as not, until PlayNow_HoleOver),
// bNextHoleSet is set, the current challenge goes back to the selected one (the group's first), the
// golfer's turn is ended, the mode's hole-restart hook runs, UI message flag 2 is set, the new-game
// data is cleared and the challenge starts again (in a real-time event through
// GameModeDriverRTE_StartEvent, else PlayNow_StartChallenge); then Character_PreHoleInit.
void PlayNow_Restart(void) {
    gPlayNowRestarting = 1;
    gpGame->bNextHoleSet = 1;
    gCurChallenge = gPlayNowSelectedChallenge;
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

// Mode 5's hole-finished test (pfnHoleFinished; bCheck 1 only asks): always over while a restart is
// pending (PlayNow_Restart), otherwise the played mode's own test.
static u8 PlayNow_HoleFinished(int nPlayer, u8 bCheck) {
    if (gPlayNowRestarting) {
        return 1;
    }
    return gPlayNowModeHoleFinished(nPlayer, bCheck);
}

// Mode 5's hook for a hole that is over while the game goes on (pfnEndTurnEndHoleNotGame): after a
// restart the end-of-hole screen is flagged pending (GUI_SetEndOfHolePending) and the restart flag
// and bDisplayScorecard (the between-holes scorecard) are cleared; otherwise the played mode's own hook runs.
static void PlayNow_HoleOver(int nPlayer) {
    if (gPlayNowRestarting) {
        GUI_SetEndOfHolePending();
        gPlayNowRestarting = 0;
        gpGame->bDisplayScorecard = 0;
        return;
    }
    gPlayNowModeHoleOver(nPlayer);
}

// Challenge i's three medal rewards, the lowest medal's (aMedal[2]) first and the best's
// (aMedal[0]) last.
void PlayNow_GetRewards(int i, s32* pThird, s32* pSecond, s32* pBest) {
    *pThird = gChallengeList[i].aMedal[CHALLENGE_MEDAL_BRONZE].nReward;
    *pSecond = gChallengeList[i].aMedal[CHALLENGE_MEDAL_SILVER].nReward;
    *pBest = gChallengeList[i].aMedal[CHALLENGE_MEDAL_GOLD].nReward;
}

s32 PlayNow_GetNumOpponents(int i) {
    return gChallengeList[i].nOpponents;
}

// The golfer of challenge i's CPU opponent k (0, 1; any other k gives the third).
s32 PlayNow_GetOpponent(int i, int k) {
    if (k == 0) {
        return gChallengeList[i].aOpponent[0];
    }
    if (k == 1) {
        return gChallengeList[i].aOpponent[1];
    }
    return gChallengeList[i].aOpponent[2];
}

// Sets the flag the calendar screen controls (FE message 694, CalendarScreen.c; see
// PlayNow_GetCalendarFlag for what it changes).
void PlayNow_SetCalendarFlag(u8 bOn) {
    gPlayNowCalendarFlag = bOn;
}

// The flag the calendar screen sets (PlayNow_SetCalendarFlag; FE message 695 reads it). While it is
// set the loading screen uses file 2 (FEtm_StreamLoadScreen), the hole contests change (GameHoleContests.c:
// the round counts as having none, but the long drive and closest to the pin are on holes 18 and 17
// outside a playoff), a match-play challenge's playoff decides medal 1 or 2 (PlayNow_GetMedal), and
// a best medal earns award 0x1C, a trophy ball PlayNow_EndGame pays.
u8 PlayNow_GetCalendarFlag(void) {
    return gPlayNowCalendarFlag;
}

// Makes the next hole rainy at strength fAmount (kept to 0.1..1 when applied), whatever the weather
// option. A challenge with bForceWeather passes its fWeatherAmount (PlayNow_ApplyChallengeSetup); a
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
