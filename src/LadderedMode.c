// LadderedMode.c: game mode 4, the ladder of 25 events. An event is a match against one pro, or one of
// the Play Now challenges (mode 5). Winning a match, or a challenge played as Skins, pays the event's
// prize and unlocks the pro and a reward.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "game/earnings.h"
#include "game/modes/ladder.h"

#define LADDEREVENT_MAX_NEEDED 6

// What kind of event one is (GameMode4_GetEventKind).
enum {
    LADDEREVENT_NOT_PLAYED_HERE = 0,
    LADDEREVENT_CHALLENGE       = 1,
    LADDEREVENT_FINAL           = 2,    // a region final or the World final
    LADDEREVENT_MATCH           = 3
};

typedef struct LadderEvent {
    s32 nMenuOnlyValue;         // 0x00
    s32 nGolfer;                // 0x04  the opponent (NUM_GOLFERS: none)
    s32 nCourse;                // 0x08
    s32 nTeeSet;                // 0x0C
    s32 nPins;                  // 0x10  the pin set plus 1 (0: no change)
    s32 nHoles;                 // 0x14  GM_HoleSelectType_t: all or a nine
    s32 nChallenge;             // 0x18  the Play Now challenge plus 1 (0: a match)
    s32 bNotPlayedHere;         // 0x1C  neither a match nor a challenge
    s32 nReward;                // 0x20  the reward it unlocks plus 1 (0: none)
    s32 aNeeded[LADDEREVENT_MAX_NEEDED];    // 0x24  the events to win first, each plus 1 (0: none)
    s32 nName;                  // 0x3C  its name's offset in gLadderNames
    s32 nTourStop;              // 0x40  the tour stop number the map shows
} LadderEvent;

// The events' names, one after another.
typedef struct LadderNames {
    char* pText;
    u32   uSize;
} LadderNames;

LadderEvent gLadderEvents[LADDER_NUM_EVENTS];

// The player's weather option, put back after the event.
s32 gLadderSavedWeather = WEATHER_OPTION_MODE_CLEAR;
void (*gpfnLadderChallengeShutdown)(void);  // the challenge's own shutdown (NULL: a match)
s32 gLadderEventBonus;                  // extra money for winning: twice this much is paid
s32 gLadderOpponent;                    // the running event's opponent
s32 gLadderReward;                      // the running event's reward plus 1 (0: none)
LadderNames gLadderNames;
s32 gLadderCurrentEvent;
u8  gbLadderEventRunning;
s32 gLadderSavedWind;                   // the wind option, put back too

static void GameMode4_Shutdown(void);
static int  GameMode4_GetEventKind(int nEvent);
static void Locale_LadderedMode_LoadTCMfromStream(TStreamData* pStreamData);
static void Locale_LadderedMode_LoadTCMStrfromStream(TStreamData* pStreamData);
static void GameMode4_EndGame(void);
static void GameMode4_QueueRegionFinalMessage(void);

// Mode 4's callbacks and rules: match play, with this file's shutdown and end of game.
void GameMode4_Init(void) {
    gpGame->pfnInit = GameMode4_Init;
    gpGame->pfnShutdown = GameMode4_Shutdown;
    gpGame->pfnSetupNextGolfer = GameModeMatch_SetupNextGolfer;
    gpGame->pfnGetHonors = GameModeMatch_GetHonors;
    gpGame->pfnHoleFinished = GameModeMatch_HoleFinished;
    gpGame->pfnGameFinished = GameModeMatch_GameFinished;
    gpGame->pfnGoToPlayoff = GameModeMatch_GoToPlayoff;
    gpGame->pfnEndHole = GameModeMatch_EndHole;
    gpGame->pfnEndGame = GameMode4_EndGame;
    gpGame->nScoringType = GM_SCORING_HOLES_WON;
    gpGame->nMulligans = GM_MULLIGANS_NONE;
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gpGame->nCurrentRound = 0;
    gSession.nSplitScreen = 0;
}

void GameMode4_CloseFE_Empty(void) {
}

// How many events player 0's profile has won.
int GameMode4_GetNumEventsWon(void) {
    return UserInfo_GetNumLadderEventsWon(gPlayers[0].PlayerID);
}

int GameMode4_GetEventOpponent(int nEvent) {
    return gLadderEvents[nEvent].nGolfer;
}

int GameMode4_GetEventCourse(int nEvent) {
    return gLadderEvents[nEvent].nCourse;
}

// The event's holes, a GM_HoleSelectType_t.
int GameMode4_GetEventHoles(int nEvent) {
    return gLadderEvents[nEvent].nHoles;
}

int GameMode4_GetCurrentEventHoles(void) {
    return GameMode4_GetEventHoles(GameMode4_GetCurrentEvent());
}

static int GameMode4_GetCurrentEventKind(void) {
    return GameMode4_GetEventKind(GameMode4_GetCurrentEvent());
}

static int GameMode4_GetEventKind(int nEvent) {
    if (gLadderEvents[nEvent].bNotPlayedHere != 0) {
        return LADDEREVENT_NOT_PLAYED_HERE;
    }
    if (gLadderEvents[nEvent].nChallenge != 0) {
        return LADDEREVENT_CHALLENGE;
    }
    if (nEvent == 3 || nEvent == 7 || nEvent == 11 || nEvent == 15 || nEvent == 19 || nEvent == 23 ||
        nEvent == LADDER_WORLD_FINAL_EVENT) {
        return LADDEREVENT_FINAL;
    }
    return LADDEREVENT_MATCH;
}

int GameMode4_GetCurrentEvent(void) {
    return gLadderCurrentEvent;
}

u8 GameMode4_HasWonEvent(int nProfile, int nEvent) {
    return gpSaveData[nProfile].aLadderAward[nEvent].bWon;
}

// Whether the profile has won every event this one needs.
u8 GameMode4_IsEventOpen(int nProfile, int nEvent) {
    int i;
    u8 bOpen = 1;
    for (i = 0; i < LADDEREVENT_MAX_NEEDED; i++) {
        if (gLadderEvents[nEvent].aNeeded[i] != 0 &&
            !GameMode4_HasWonEvent(nProfile, gLadderEvents[nEvent].aNeeded[i] - 1)) {
            bOpen = 0;
            break;
        }
    }
    return bOpen;
}

// Makes nEvent the current event if the profile may play it. Returns whether it did.
u8 GameMode4_SelectEvent(int nProfile, int nEvent) {
    u8 bSelected = 0;
    if (GameMode4_IsEventOpen(nProfile, nEvent)) {
        gLadderCurrentEvent = nEvent;
        bSelected = 1;
    }
    return bSelected;
}

void GameMode4_SetEventBonus(s32 nBonus) {
    gLadderEventBonus = nBonus;
}

void GameMode4_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('TCM ', Locale_LadderedMode_LoadTCMfromStream);
    Stream_RegisterLoadChunkCallback('TCMS', Locale_LadderedMode_LoadTCMStrfromStream);
}

void GameMode4_UnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('TCM ');
}

static void Locale_LadderedMode_LoadTCMfromStream(TStreamData* pStreamData) {
    Stream_StreamLoadFixedSize(pStreamData, sizeof(gLadderEvents), gLadderEvents);
}

static void Locale_LadderedMode_LoadTCMStrfromStream(TStreamData* pStreamData) {
    if (pStreamData) {
        gLadderNames.uSize = pStreamData->uSize;
        gLadderNames.pText = Mem_AllocFunc(gLadderNames.uSize, 0x10, 1);
        memcpy(gLadderNames.pText, pStreamData->pData, gLadderNames.uSize);
    }
}

// The event is over, match or challenge.
static void GameMode4_Shutdown(void) {
    if (gpfnLadderChallengeShutdown) {
        gpfnLadderChallengeShutdown();
    }
    gpGame->nMaxGolfers = 1;
    gpGame->nMinGolfers = 1;
    gSession.options.nWeather = gLadderSavedWeather;
    gSession.options.nWind = gLadderSavedWind;
    gbLadderEventRunning = 0;
}

// Sets the session up for the current event, with the weather and wind options at clear and calm. In a
// match, player 1 is the event's pro, played by the computer.
void GameMode4_StartEvent(void) {
    int nEvent;
    int nPins;
    gLadderSavedWeather = gSession.options.nWeather;
    gLadderSavedWind = gSession.options.nWind;
    gSession.options.nWeather = WEATHER_OPTION_MODE_CLEAR;
    gSession.options.nWind = WIND_CALM;
    gbLadderEventRunning = 1;
    nEvent = GameMode4_GetCurrentEvent();
    gLadderOpponent = gLadderEvents[nEvent].nGolfer;
    gLadderReward = gLadderEvents[nEvent].nReward;
    if (gLadderEvents[nEvent].bNotPlayedHere == 0) {
        if (gLadderEvents[nEvent].nChallenge != 0) {
            gSession.nNumPlayers = 1;
            GM_SetModeType(GM_PlayNow_mode);
            PlayNow_SelectChallenge(gLadderEvents[nEvent].nChallenge - 1);
            PlayNow_StartChallenge();
            gpfnLadderChallengeShutdown = gpGame->pfnShutdown;
            gpGame->pfnShutdown = GameMode4_Shutdown;
        } else {
            gpfnLadderChallengeShutdown = NULL;
            gpGame->nMaxGolfers = 2;
            gpGame->nMinGolfers = 2;
            Session_SetNumberOfPlayers(2);
            Session_SetGolfer(gLadderEvents[nEvent].nGolfer, 1);
            gSession.nController[1] = PLR_CONTROLLER_AI_e;
            GM_SetCurrentCourse(gLadderEvents[nEvent].nCourse);
            GM_SelectHoleSet(gLadderEvents[nEvent].nHoles);
            nPins = gLadderEvents[nEvent].nPins;
            gSession.nTeeSet[0] = gLadderEvents[nEvent].nTeeSet;
            gSession.nTeeSet[1] = gLadderEvents[nEvent].nTeeSet;
            if (nPins != 0) {
                gSession.nPinSet = nPins - 1;
            }
        }
    }
}

u8 GameMode4_IsEventRunning(void) {
    return gbLadderEventRunning;
}

// Ends a match. If player 0 won it and has an active profile, the event's prize is paid, plus an amount
// for each hole won by (at most EARNINGS_MAX_MARGIN).
static void GameMode4_EndGame(void) {
    int nMargin;
    int nMoney;
    int nProfile;
    int nEvent;
    s32 nPrize;
    if (gPlayers[0].matchwins > gPlayers[1].matchwins) {
        nMargin = gPlayers[0].matchwins - gPlayers[1].matchwins;
        if (nMargin > EARNINGS_MAX_MARGIN) {
            nMargin = EARNINGS_MAX_MARGIN;
        }
        nMoney = GM_Earnings_GetLadderWinnings(0, 1, nMargin, &nPrize);
        nProfile = gPlayers[0].PlayerID;
        if (gpSaveData[nProfile].bActive) {
            EASBio_SetCurrentGameWon(1);
            GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_LADDER, nPrize, nProfile);
            GM_Earnings_AwardMoney(0, nMoney, NULL);
            nEvent = GameMode4_GetCurrentEvent();
            gPlayers[0].money.worldTourPurseMoneyThisCourse += gEarningsTable.aLadderPrize[nEvent].nBase;
            gPlayers[0].money.marginBonusMoneyThisCourse += gEarningsTable.aLadderPrize[nEvent].nPerHole
                * nMargin;
            GameMode4_WinEvent();
        }
    }
}

// Player 0 won a challenge event played as Skins: with an active profile, the event's prize is paid.
void GameMode4_WinSkinsEvent(void) {
    s32 nPrize;
    int nMoney = GM_Earnings_GetLadderWinnings(0, 1, 0, &nPrize);
    if (nMoney != 0) {
        int nProfile = gPlayers[0].PlayerID;
        if (gpSaveData[nProfile].bActive) {
            GUI_QueUIMessageMessage(GUI_QUEUE_PRIZE, GUI_PRIZE_LADDER, nPrize, nProfile);
            GM_Earnings_AwardMoney(0, nMoney, NULL);
            gPlayers[0].money.worldTourPurseMoneyThisCourse += nMoney;
        }
    }
    GameMode4_WinEvent();
}

// Winning a region final shows a message of its own.
static void GameMode4_QueueRegionFinalMessage(void) {
    switch (GameMode4_GetCurrentEvent()) {
    case 11:
        GUI_QueUIMessageMessage(GUI_QUEUE_LADDER, 3, 0, 0);
        break;
    case 3:
        GUI_QueUIMessageMessage(GUI_QUEUE_LADDER, 4, 0, 0);
        break;
    case 19:
        GUI_QueUIMessageMessage(GUI_QUEUE_LADDER, 5, 0, 0);
        break;
    case 7:
        GUI_QueUIMessageMessage(GUI_QUEUE_LADDER, 7, 0, 0);
        break;
    case 15:
        GUI_QueUIMessageMessage(GUI_QUEUE_LADDER, 8, 0, 0);
        break;
    case 23:
        GUI_QueUIMessageMessage(GUI_QUEUE_LADDER, 13, 0, 0);
        break;
    }
}

// Marks the current event won in player 0's profile and gives what winning it unlocks. Winning the World
// final also earns a trophy ball and its money, once.
void GameMode4_WinEvent(void) {
    int nProfile = gPlayers[0].PlayerID;
    int nEvent;
    u8 bWorldFinal;
    if (gpSaveData[nProfile].bActive) {
        nEvent = GameMode4_GetCurrentEvent();
        GameMode4_QueueRegionFinalMessage();
        GM_Earnings_GiveAwardToUser(nProfile, &gpSaveData[nProfile].aLadderAward[nEvent]);
        if (gLadderOpponent != NUM_GOLFERS && !UserInfo_IsGolferAvailable(nProfile, gLadderOpponent)) {
            UserInfo_UnlockGolfer(nProfile, gLadderOpponent);
            GUI_QueUIMessageMessage(GUI_QUEUE_GOLFER_UNLOCK, gLadderOpponent, 0, nProfile);
        }
        if (gLadderReward != 0) {
            UserInfo_UnlockReward(nProfile, gLadderReward - 1);
            GUI_QueUIMessageMessage(GUI_QUEUE_UNLOCK, GUI_UNLOCK_LADDER_REWARD, gLadderReward, nProfile);
        }
        if (gLadderEventBonus != 0) {
            GM_Earnings_AwardDoubleMoney(0, gLadderEventBonus);
        }
        if (GameMode4_GetCurrentEventKind() == LADDEREVENT_FINAL) {
            bWorldFinal = 0;
            if (nEvent >= LADDER_WORLD_FINAL_EVENT) {
                bWorldFinal = 1;
            }
            if (bWorldFinal == 1) {
                GUI_QueUIMessageMessage(GUI_QUEUE_MOVIE, 0x1A, 0, nProfile);
                if (GM_Earnings_AwardTrophyBall(0, AWARD_WORLD_FINAL)) {
                    GUI_QueUIMessageMessage(GUI_QUEUE_TROPHY, AWARD_WORLD_FINAL,
                                            gEarningsTable.aAwardPrizes[AWARD_WORLD_FINAL], nProfile);
                    GM_Earnings_AwardMoney(0, gEarningsTable.aAwardPrizes[AWARD_WORLD_FINAL], NULL);
                    gPlayers[0].money.trophyBallMoneyThisCourse +=
                            gEarningsTable.aAwardPrizes[AWARD_WORLD_FINAL];
                }
            } else if ((nEvent + 1) % LADDER_EVENTS_PER_REGION == 0) {
                GUI_QueUIMessageMessage(GUI_QUEUE_MOVIE, nEvent / LADDER_EVENTS_PER_REGION + 20, 0, nProfile);
            }
        }
    }
}

int GameMode4_GetEventMenuOnlyValue(int nEvent) {
    return gLadderEvents[nEvent].nMenuOnlyValue;
}

void GameMode4_GetEventName(int nEvent, char* szOut) {
    if (nEvent < 0 || nEvent >= LADDER_NUM_EVENTS) return;
    strcpy(szOut, gLadderNames.pText + gLadderEvents[nEvent].nName);
}

int GameMode4_GetEventTourStop(int nEvent) {
    return gLadderEvents[nEvent].nTourStop;
}

void GameMode4_ExitFE_Empty(void) {
}
