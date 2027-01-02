// StartupMessages.c: the start-up screens' messages, the questions and orders the menu UI sends while the
// game boots (session game type 1). Most check the memory cards, load the options, format a card or
// delete the save on it; the rest play the built-in sounds, leave start-up and change the disc.

#include "core/startup.h"
#include "core/memcard.h"
#include "core/gameaudio.h"
#include "game/frontend.h"
#include "frontend/uistudio.h"
#include "frontend/fe.h"

static void   GM_vStartupGetBlocksNeeded(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupCheckCards(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupFindFirstCard(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupFindNextCard(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupFadeToBlack(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupLoadFromCard(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupSkipCardLoad(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupFormatCard(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupGetNextCardStatus(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupGetCurrentCardStatus(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupPlaySound(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupFormatHadIOError(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupMessage11_Return0(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupMessage12_Empty(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupMessage13_Empty(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupMessage14_Return1(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupGetFilesNeeded(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupEndGameLoop(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupDeleteSaveGame(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupLoadOptionsCheckDisc(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupChangeDisc(MsgArg* pArgs, MsgArg* pResult);
static void   GM_vStartupGetDiscChangeStatus(MsgArg* pArgs, MsgArg* pResult);

#define STARTUP_NUM_MESSAGES 23
#define STARTUP_MAX_MESSAGES 30

// The handlers by message number. Message 4 has none, and the slots from STARTUP_NUM_MESSAGES on are unused.
MsgHandler gStartupMessageHandlers[STARTUP_MAX_MESSAGES];

// Runs start-up message nMsg with the message's values (pArgs) and a place for its answer (pResult).
void Startup_RunGameMessage(int nMsg, MsgArg* pArgs, MsgArg* pResult) {
    gStartupMessageHandlers[nMsg](pArgs, pResult);
}

void Startup_InitGameMessages(void) {
    int i;

    for (i = 0; i < STARTUP_NUM_MESSAGES; i++) {
        gStartupMessageHandlers[i] = NULL;
    }
    gStartupMessageHandlers[0] = GM_vStartupGetBlocksNeeded;
    gStartupMessageHandlers[1] = GM_vStartupCheckCards;
    gStartupMessageHandlers[2] = GM_vStartupFindFirstCard;
    gStartupMessageHandlers[3] = GM_vStartupFindNextCard;
    gStartupMessageHandlers[5] = GM_vStartupFadeToBlack;
    gStartupMessageHandlers[6] = GM_vStartupLoadFromCard;
    gStartupMessageHandlers[7] = GM_vStartupFormatCard;
    gStartupMessageHandlers[8] = GM_vStartupGetNextCardStatus;
    gStartupMessageHandlers[9] = GM_vStartupGetCurrentCardStatus;
    gStartupMessageHandlers[10] = GM_vStartupPlaySound;
    gStartupMessageHandlers[11] = GM_vStartupMessage11_Return0;
    gStartupMessageHandlers[12] = GM_vStartupMessage12_Empty;
    gStartupMessageHandlers[13] = GM_vStartupMessage13_Empty;
    gStartupMessageHandlers[14] = GM_vStartupMessage14_Return1;
    gStartupMessageHandlers[15] = GM_vStartupGetFilesNeeded;
    gStartupMessageHandlers[16] = GM_vStartupEndGameLoop;
    gStartupMessageHandlers[17] = GM_vStartupDeleteSaveGame;
    gStartupMessageHandlers[18] = GM_vStartupFormatHadIOError;
    gStartupMessageHandlers[19] = GM_vStartupSkipCardLoad;
    gStartupMessageHandlers[20] = GM_vStartupLoadOptionsCheckDisc;
    gStartupMessageHandlers[21] = GM_vStartupChangeDisc;
    gStartupMessageHandlers[22] = GM_vStartupGetDiscChangeStatus;
}

// Message 0: the blocks the game's save and the EA Sports Bio need on the card at port pArgs[0], slot
// pArgs[1]. The slot counts from 1, as messages 2 and 3 answer it; 0 also means the first.
static void GM_vStartupGetBlocksNeeded(MsgArg* pArgs, MsgArg* pResult) {
    s32 nPort = pArgs[0].i;
    s32 nSlot = pArgs[1].i;

    if (nSlot > 0) {
        nSlot--;
    }
    if (nPort < 0) {
        nPort = 0;
    }
    if (nSlot < 0) {
        nSlot = 0;
    }
    MC_Connect();
    pResult->i = MC_GetTotalBlocksNeeded(nPort, nSlot);
    MC_Disconnect();
}

// Message 1: check both cards and tell the UI about the first one that is ready or has a problem, or that
// there is none.
static void GM_vStartupCheckCards(MsgArg* pArgs, MsgArg* pResult) {
    Startup_CheckCards();
}

// Message 2: find the first port that had something in it when the cards were last looked at. Answers
// whether there is one; the port (from 0) and its slot (from 1) go to the addresses in pArgs[0] and pArgs[1].
static void GM_vStartupFindFirstCard(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = (u8)Startup_FindFirstCardWithStatus(pArgs[0].p, pArgs[1].p);
}

// Message 3: the same for the ports after the one reached last.
static void GM_vStartupFindNextCard(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = (u8)Startup_FindNextCardWithStatus(pArgs[0].p, pArgs[1].p);
}

// Message 5: start the fade to black, which closes the start-up screens once it is done.
static void GM_vStartupFadeToBlack(MsgArg* pArgs, MsgArg* pResult) {
    gUIState.bFadeToBlack = 1;
}

// Message 6: load the options and the last user from the cards. After message 19 it only tells the UI that
// no save was found.
static void GM_vStartupLoadFromCard(MsgArg* pArgs, MsgArg* pResult) {
    Startup_LoadFromCard();
}

// Message 19: make message 6 skip the load, until the cards are looked at again.
static void GM_vStartupSkipCardLoad(MsgArg* pArgs, MsgArg* pResult) {
    Startup_SkipCardLoad();
}

// Message 7: format the card at port pArgs[0], slot pArgs[1]; the UI is sent the result.
static void GM_vStartupFormatCard(MsgArg* pArgs, MsgArg* pResult) {
    Startup_FormatCard(pArgs[0].i, pArgs[1].i);
}

// Message 8: the status (STARTUP_CARD_*) of the next port not reported yet, STARTUP_CARD_ALL_REPORTED when
// every port has been, STARTUP_CARD_ALL_EMPTY when there is no card in either. The port and its slot go to
// the addresses in pArgs[0] and pArgs[1].
static void GM_vStartupGetNextCardStatus(MsgArg* pArgs, MsgArg* pResult) {
    MC_Connect();
    pResult->i = Startup_GetNextCardStatus(pArgs[0].p, pArgs[1].p);
    MC_Disconnect();
}

// Message 9: the status, read again, of the port that message 1, 2, 3, 8 or 20 reached last, or
// STARTUP_CARD_ALL_EMPTY when there is no card in either. When none is reached it does what message 8
// does. The port and its slot go to the addresses in pArgs[0] and pArgs[1].
static void GM_vStartupGetCurrentCardStatus(MsgArg* pArgs, MsgArg* pResult) {
    MC_Connect();
    pResult->i = Startup_GetCurrentCardStatus(pArgs[0].p, pArgs[1].p);
    MC_Disconnect();
}

// Message 10: play one of the two built-in sounds, the first when pArgs[0] is 2, else the second.
static void GM_vStartupPlaySound(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[0].i == 2) {
        Aud_PlayBuiltInSound(0);
        return;
    }
    Aud_PlayBuiltInSound(1);
}

// Message 18: whether the card at port pArgs[0], slot pArgs[1] is marked as having failed a format with an
// I/O error.
static void GM_vStartupFormatHadIOError(MsgArg* pArgs, MsgArg* pResult) {
    GolfMemCard_t state;

    state = MC_GetMC(pArgs[0].i, pArgs[1].i);
    pResult->i = state.bFormatIOError;
}

static void GM_vStartupMessage11_Return0(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = 0;
}

static void GM_vStartupMessage12_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

static void GM_vStartupMessage13_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

static void GM_vStartupMessage14_Return1(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = 1;
}

// Message 15: how many new files the game's save needs on the card at port pArgs[0], slot pArgs[1]: 1 when
// the save or its backup is missing, or there is no card, else 0.
static void GM_vStartupGetFilesNeeded(MsgArg* pArgs, MsgArg* pResult) {
    MC_Connect();
    pResult->i = MC_GetSaveFilesNeeded(pArgs[0].i, pArgs[1].i);
    MC_Disconnect();
}

// Message 16: end start-up's main loop; the console is then reset.
static void GM_vStartupEndGameLoop(MsgArg* pArgs, MsgArg* pResult) {
    gSession.nExitMode = EXITMODE_RESET;
}

// Message 17: delete the game's save from the card at port pArgs[0], slot pArgs[1]; the UI is sent the
// result.
static void GM_vStartupDeleteSaveGame(MsgArg* pArgs, MsgArg* pResult) {
    Startup_DeleteSaveGame(pArgs[0].i, pArgs[1].i);
}

// Message 20: load the options from a card. Answers 1 when none were loaded and the second disc is in the
// drive, else 0.
static void GM_vStartupLoadOptionsCheckDisc(MsgArg* pArgs, MsgArg* pResult) {
    Startup_LoadOptionsFromCard();
    if (DiscCheck_IsSecondDisc() && !DiscCheck_AreOptionsLoaded()) {
        pResult->i = 1;
    } else {
        pResult->i = 0;
    }
}

// Message 21: ask for the other disc and wait until it is in the drive.
static void GM_vStartupChangeDisc(MsgArg* pArgs, MsgArg* pResult) {
    DiscCheck_RequestOtherDisc();
}

// Message 22: 100 once the disc change of message 21 is done, else 5. The menus' handler also tells the
// drive's states apart, but only for a disc change started from the menus.
static void GM_vStartupGetDiscChangeStatus(MsgArg* pArgs, MsgArg* pResult) {
    GM_vGetDiscChangeStatus(pArgs, pResult);
}
