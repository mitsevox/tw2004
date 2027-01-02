// GameMessages.c: the in-game UI's side of EA UI Studio, after GameUI.c. Every message the game sends
// the front end (the HUD and menu screens) goes out here, as a message number with up to eight int,
// float or string values handed to UISProcessHint (GameMsg_Send and its siblings). Around the senders:
// the HUD pieces those messages drive (the target info box, the caddie tip window that holds the swing,
// tips, the long-drive panel, the lessons' text), the handler GUI_CheckMessageQue gives each display
// queue's item to, the messages held for the UI's next update (GameMsg_SetPending), and the flags the
// UI's commands set (award display, scorecard, controllers pulled).

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "game/frontend.h"
#include "frontend/fe.h"
#include "frontend/uistudio.h"

static void  GameMsg_TogglePending(int nBits);
static void  GameMsg_OnSend(int nMsg);
static u8    GUI_GetFadeToBlack(void);

u8  gGameMsgPending;        // messages held for the UI's next update (GameMsg_SetPending's bits)
s32 gGameMsgPendingValue;   // the one value sent with pending bits 1, 0x10 and 0x20

// Sends front-end message nMsg with three int values.
void GameMsg_Send3Ints(int nMsg, int nA, int nB, int nC) {
    GameMsg_Send3(nMsg, 0, &nA, &nB, &nC);
}

// One of the five HUD readout refreshes GUI_UpdateAllUIData sends before a HUD comes up: message 6,
// no values.
void GUI_UpdateUIData6(void) {
    GameMsg_Send(6);
}

// The first of the five HUD readout refreshes GUI_UpdateAllUIData sends: message 4, no values (see
// GUI_UpdateUIData6).
void GUI_UpdateUIData4(void) {
    GameMsg_Send(4);
}

// Shows or hides the HUD's tap-in prompt (message 47 with bShow as a byte); GUI_HideAllHelpTips
// hides it with the mulligan and replay prompts.
void GUI_ToggleTapin(int bShow) {
    GameMsg_SendInt(47, (bShow & 0xFF));
}

// Shows an item of display queue 11 (GUI_CheckMessageQue): message 96 with its three values.
// GameMode4 queues its ladder milestones there (kinds 3, 4, 5, 7, 8 and 13, by event).
void GUI_ShowLadderMessage(int nA, int nB, int nC) {
    GameMsg_Send3Ints(96, nA, nB, nC);
}

// Shows an item of display queue 10 (GUI_CheckMessageQue): message 95 with its three values.
// GameModeDriverRTE_QueueWinMessages queues a won real-time event's messages there.
void GUI_ShowEventWonMessage(int nA, int nB, int nC) {
    GameMsg_Send3Ints(95, nA, nB, nC);
}

// Shows an item of display queue 9 (GUI_CheckMessageQue): message 94 with its three values. Nothing
// queues to queue 9.
void GUI_ShowQueue9Message(int nA, int nB, int nC) {
    GameMsg_Send3Ints(94, nA, nB, nC);
}

// Shows an item of display queue 8 (GUI_CheckMessageQue, which reads its third value one item too
// far): message 93 with its three values. Nothing queues to queue 8.
void GUI_ShowQueue8Message(int nA, int nB, int nC) {
    GameMsg_Send3Ints(93, nA, nB, nC);
}

// Shows an item of display queue 7 (GUI_CheckMessageQue): message 92 with its three values.
// PlayNow_QueueMedalMessage queues a challenge's medal message there.
void GUI_ShowMedalMessage(int nA, int nB, int nC) {
    GameMsg_Send3Ints(92, nA, nB, nC);
}

// Shows an item of display queue 6 (GUI_CheckMessageQue): message 91 with its three values.
// Earnings.c queues a PGA TOUR award won there (its message index, 0, the profile).
void GUI_ShowTourAwardMessage(int nA, int nB, int nC) {
    GameMsg_Send3Ints(91, nA, nB, nC);
}

// Shows an item of display queue 4 (GUI_CheckMessageQue, which takes its second and third values at
// queue 3's count): message 27 with its three values. GameMode4_WinEvent queues a golfer a ladder
// event unlocks there (the golfer, 0, the profile).
void GUI_ShowGolferUnlockMessage(int nA, int nB, int nC) {
    GameMsg_Send3Ints(27, nA, nB, nC);
}

// Shows an item of display queue 3 (GUI_CheckMessageQue): message 12 with its three values.
// Earnings.c queues the courses the money earned unlocks there (the course, 0, the profile; kind 7
// with 2 or 3), and GameMode4_WinEvent a ladder event's reward (0x16, the reward, the profile).
void GUI_ShowUnlockMessage(int nA, int nB, int nC) {
    GameMsg_Send3Ints(12, nA, nB, nC);
}

// Shows an item of display queue 1 (GUI_CheckMessageQue): message 11 with its three values.
// Earnings.c queues the records a shot, putt or round sets there (the record kind, its place, the
// profile), and GameManager the hole contests' results (kind 10 the longest drive, 11 closest to
// the pin).
void GUI_ShowRecordMessage(int nA, int nB, int nC) {
    GameMsg_Send3Ints(11, nA, nB, nC);
}

// Shows an item of display queue 2 (GUI_CheckMessageQue): message 13 with its three values.
// Earnings.c queues the trophy balls won there (the award's message index, its money, the profile);
// GameMode4 the ladder's final prize.
void GUI_ShowTrophyMessage(int nA, int nB, int nC) {
    GameMsg_Send3Ints(13, nA, nB, nC);
}

// Shows an item of display queue 0 (GUI_CheckMessageQue shows this queue first): message 10 with
// its three values. The modes and Earnings.c queue prize money there (the prize's message kind, the
// amount, the profile), and the tour card level reached.
void GUI_ShowPrizeMessage(int nA, int nB, int nC) {
    GameMsg_Send3Ints(10, nA, nB, nC);
}

// Drops every pending message (uiProcessInterface's controller reset, UI_vInitModule).
void GameMsg_ClearPending(void) {
    gGameMsgPending = 0;
}

// Flags messages to send on the UI's next update (GameMsg_SendPending): bit 1 a conceded hole, 2 a
// restarted hole, 4 the pause menu opened, 8 it closed, 0x10 the zoom camera left, 0x20 the
// special HUD.
void GameMsg_SetPending(int nBits) {
    gGameMsgPending = (gGameMsgPending | nBits);
}

// The value sent with pending messages 1 (the conceding player), 0x10 (the player) and 0x20 (the
// special HUD's statistic). There is one slot: two set before the next update both go with the last value.
void GameMsg_SetPendingValue(int nValue) {
    gGameMsgPendingValue = nValue;
}

// Flips pending bits nBits (an exclusive or); the senders call it with a bit they have just sent,
// which clears it.
static void GameMsg_TogglePending(int nBits) {
    gGameMsgPending = (gGameMsgPending ^ nBits);
}

// GameMsg_SendPending's counterpart in the menus (game type 3; UI_SendPendingMessages picks one): pending bit
// 1 sends message 0x8D and bit 2 message 0x54, no values, each once; the other bits wait.
void GameMsg_SendPendingMenus(void) {
    if ((s8) gGameMsgPending != 0) {
        if (gGameMsgPending & 1) {
            GameMsg_Send(0x8D);
            GameMsg_TogglePending(1);
        }
        if (gGameMsgPending & 2) {
            GameMsg_Send(0x54);
            GameMsg_TogglePending(2);
        }
    }
}

// Sends each pending message once and clears its bit, on the UI's update in a round (UI_SendPendingMessages):
// bit 1 a conceded hole's post-shot message (message 5 built as GUI_StartPostShotUI does: type 15,
// 0.0, then the value, the player not counted from 1 as GUI_StartPostShotUI counts it), 2 a
// restarted hole (message 0x3D, then message 1 with 1 hides the single-screen HUD), 4 the pause
// menu opened (0x31), 8 closed (0x27), 0x10 the zoom camera left (0x62 with 0 and the player), 0x20
// the special HUD (0x21 with the statistic, GUI_TriggerSpecialHUD).
void GameMsg_SendPending(void) {
    MsgArg args[3];
    if ((s8)gGameMsgPending != 0) {
        if (gGameMsgPending & 1) {
            Mem_set(args, 0, sizeof(args));
            args[0].i = 15;
            args[1].f = 0.0f;
            args[2].i = gGameMsgPendingValue;
            UISProcessHint(gpFrontEnd->pHandler, 5, 3, (s32*)args);
            GameMsg_TogglePending(1);
        }
        if (gGameMsgPending & 2) {
            GameMsg_Send(0x3D);
            GameMsg_TogglePending(2);
            GameMsg_SendInt(1, 1);
        }
        if (gGameMsgPending & 4) {
            GameMsg_Send(0x31);
            GameMsg_TogglePending(4);
        }
        if (gGameMsgPending & 8) {
            GameMsg_Send(0x27);
            GameMsg_TogglePending(8);
        }
        if (gGameMsgPending & 0x10) {
            GameMsg_Send2Ints(0x62, 0, gGameMsgPendingValue);
            GameMsg_TogglePending(0x10);
        }
        if (gGameMsgPending & GAMEMSG_PENDING_SPECIAL_HUD) {
            GameMsg_SendInt(0x21, gGameMsgPendingValue);
            GameMsg_TogglePending(GAMEMSG_PENDING_SPECIAL_HUD);
        }
    }
}

// Sends front-end message nMsg with no values.
void GameMsg_Send(int nMsg) {
    MsgArg arg;
    GameMsg_OnSend(nMsg);
    Mem_set(&arg, 0, sizeof(arg));
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 0, (s32*)&arg);
}

// Empty: every GameMsg_ sender calls it with the message number before it sends.
static void GameMsg_OnSend(int nMsg) {
}

// Sends front-end message nMsg with one value, read through pA: a float when bit 0 of uFloats is
// set, else an int. Every GameMsg_ sender hands its values to the front end's handler
// (gpFrontEnd->pHandler) through UISProcessHint.
void GameMsg_Send1(int nMsg, u32 uFloats, void* pA) {
    MsgArg args[1];
    GameMsg_OnSend(nMsg);
    Mem_set(args, 0, sizeof(args));
    if (uFloats & 1) {
        args[0].f = *(f32*)pA;
    }
    if (!(uFloats & 1)) {
        args[0].i = *(s32*)pA;
    }
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 1, (s32*)args);
}

// Sends front-end message nMsg with two values, read through pA and pB; bits 0 and 1 of uFloats
// mark which are floats (else ints).
void GameMsg_Send2(int nMsg, u32 uFloats, void* pA, void* pB) {
    MsgArg args[2];
    GameMsg_OnSend(nMsg);
    Mem_set(args, 0, sizeof(args));
    if (uFloats & 1) {
        args[0].f = *(f32*)pA;
    }
    if (!(uFloats & 1)) {
        args[0].i = *(s32*)pA;
    }
    if (uFloats & 2) {
        args[1].f = *(f32*)pB;
    } else {
        args[1].i = *(s32*)pB;
    }
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 2, (s32*)args);
}

// Sends front-end message nMsg with three values, read through pA, pB and pC; bits 0..2 of uFloats
// mark which are floats (else ints).
void GameMsg_Send3(int nMsg, u32 uFloats, void* pA, void* pB, void* pC) {
    MsgArg args[3];
    Mem_set(args, 0, sizeof(args));
    GameMsg_OnSend(nMsg);
    if (uFloats & 1) {
        args[0].f = *(f32*)pA;
    }
    if (!(uFloats & 1)) {
        args[0].i = *(s32*)pA;
    }
    if (uFloats & 2) {
        args[1].f = *(f32*)pB;
    } else {
        args[1].i = *(s32*)pB;
    }
    if (uFloats & 4) {
        args[2].f = *(f32*)pC;
    } else {
        args[2].i = *(s32*)pC;
    }
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 3, (s32*)args);
}

// Sends front-end message nMsg with five values, read through pA..pE; bits 0..4 of uFloats mark
// which are floats (else ints).
void GameMsg_Send5(int nMsg, u32 uFloats, void* pA, void* pB, void* pC, void* pD, void* pE) {
    MsgArg args[5];
    GameMsg_OnSend(nMsg);
    Mem_set(args, 0, sizeof(args));
    if (uFloats & 1) {
        args[0].f = *(f32*)pA;
    }
    if (!(uFloats & 1)) {
        args[0].i = *(s32*)pA;
    }
    if (uFloats & 2) {
        args[1].f = *(f32*)pB;
    } else {
        args[1].i = *(s32*)pB;
    }
    if (uFloats & 4) {
        args[2].f = *(f32*)pC;
    } else {
        args[2].i = *(s32*)pC;
    }
    if (uFloats & 8) {
        args[3].f = *(f32*)pD;
    } else {
        args[3].i = *(s32*)pD;
    }
    if (uFloats & 0x10) {
        args[4].f = *(f32*)pE;
    } else {
        args[4].i = *(s32*)pE;
    }
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 5, (s32*)args);
}

// Sends front-end message nMsg with one string value (a MsgString: the text and its length, on the
// stack for the call).
void GameMsg_SendString(int nMsg, char* pStr) {
    MsgString str;
    MsgArg arg;
    GameMsg_OnSend(nMsg);
    Mem_set(&arg, 0, sizeof(arg));
    str.pStr = pStr;
    arg.p = &str;
    ((MsgString*)arg.p)->nLen = strlen(pStr);
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 1, (s32*)&arg);
}

// Whether the front end's fade to black is running (GUI_GetFadeToBlack): GUI_PauseMenuClosed leaves
// the game paused while it is (quitting the round from the pause menu starts it; UI_ExitFade
// unpauses once the screen is black).
u8 GUI_IsFadingToBlack(void) {
    return GUI_GetFadeToBlack();
}

// The long-drive contests' score panel (modes 22 and 26): message 0x42 with eight values in this
// order: the player, the score, the shot's length, its kind, nValue5 (0 from every caller), the
// float fValue6 (0.0), nValue7 (0), and the points the shot scored.
void GUI_UpdateLongDriveScore(int nPlayer, int nScore, int nLength, int nKind, int nValue5, int nValue7,
                              int nPoints, f32 fValue6) {
    MsgArg args[8];
    GameMsg_OnSend(0x42);
    Mem_set(args, 0, sizeof(args));
    args[0].i = nPlayer;
    args[1].i = nScore;
    args[2].i = nLength;
    args[3].i = nKind;
    args[4].i = nValue5;
    args[5].f = fValue6;
    args[6].i = nValue7;
    args[7].i = nPoints;
    UISProcessHint(gpFrontEnd->pHandler, 0x42, 8, (s32*)args);
}

// Mode 22's scoring variant for the UI (message 89), once when the mode asks: 1 for variant 0, 2
// for variant 1 (a shot scores only what it adds to the player's best).
void GUI_SendLongDriveVariant(int nVariant) {
    GameMsg_SendInt(89, nVariant);
}

// Mode 22's text for the UI (message 90 with a string): GameMode22_ShowDrivesLeft sends the number
// nDrives less the current player's nDrivesTaken.
void GUI_SendLongDriveText(char* pStr) {
    GameMsg_SendString(90, pStr);
}

// The front end's fade-to-black flag (gUIState.bFadeToBlack): set when the round or the menus
// are left, and UI_ExitFade darkens the screen while it is.
static u8 GUI_GetFadeToBlack(void) {
    return gUIState.bFadeToBlack;
}
