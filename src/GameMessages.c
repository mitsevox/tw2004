// GameMessages.c: sends the round's messages to its UI, which runs on EA's UI Studio: a message number
// and up to eight values, each an int, a float or a string. A few messages are not sent at once but kept
// for the UI's next update.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "game/frontend.h"
#include "frontend/fe.h"
#include "frontend/uistudio.h"

s8  gGameMsgPending;        // GAMEMSG_PENDING_*
s32 gGameMsgPendingValue;

static void  GameMsg_TogglePending(int uBits);
static void  GameMsg_OnSend_Empty(int nMsg);
static u8    GUI_GetFadeToBlack(void);

void GameMsg_Send3Ints(int nMsg, int nValue1, int nValue2, int nValue3) {
    GameMsg_Send3(nMsg, 0, &nValue1, &nValue2, &nValue3);
}

void GUI_UpdateCourseUIData(void) {
    GameMsg_Send(GAMEMSG_UPDATE_COURSE);
}

void GUI_UpdateGolferUIData(void) {
    GameMsg_Send(GAMEMSG_UPDATE_GOLFER);
}

// Shows or hides the tap-in prompt.
void GUI_ToggleTapin(int show) {
    GameMsg_SendInt(GAMEMSG_TOGGLE_TAPIN, (show & 0xFF));
}

// The functions below show one queued message (GUI_CheckMessageQue).

void GUI_ShowLadderMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_LADDER, nMessage, nValue, nProfile);
}

void GUI_ShowEventWonMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_EVENT_WON, nMessage, nValue, nProfile);
}

void GUI_ShowQueue9Message(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_QUEUE9, nMessage, nValue, nProfile);
}

void GUI_ShowQueue8Message(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_QUEUE8, nMessage, nValue, nProfile);
}

void GUI_ShowMedalMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_MEDAL, nMessage, nValue, nProfile);
}

void GUI_ShowTourAwardMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_TOUR_AWARD, nMessage, nValue, nProfile);
}

void GUI_ShowGolferUnlockMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_GOLFER_UNLOCK, nMessage, nValue, nProfile);
}

void GUI_ShowUnlockMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_UNLOCK, nMessage, nValue, nProfile);
}

void GUI_ShowRecordMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_RECORD, nMessage, nValue, nProfile);
}

void GUI_ShowTrophyMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_TROPHY, nMessage, nValue, nProfile);
}

void GUI_ShowPrizeMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_PRIZE, nMessage, nValue, nProfile);
}

// As the UI module starts.
void GameMsg_ClearPending(void) {
    gGameMsgPending = 0;
}

void GameMsg_SetPending(int uBits) {
    gGameMsgPending |= uBits;
}

// There is one value for every pending message: the last one set goes with them all.
void GameMsg_SetPendingValue(int nValue) {
    gGameMsgPendingValue = nValue;
}

// Called with the bit just sent, to clear it.
static void GameMsg_TogglePending(int uBits) {
    gGameMsgPending ^= uBits;
}

// While the menus run: GameMsg_SendPending's counterpart. The message numbers are the menus' own, and the
// other bits stay pending.
void GameMsg_SendPendingMenus(void) {
    if (gGameMsgPending != 0) {
        if (gGameMsgPending & GAMEMSG_PENDING_CONCEDED) {
            GameMsg_Send(0x8D);
            GameMsg_TogglePending(GAMEMSG_PENDING_CONCEDED);
        }
        if (gGameMsgPending & GAMEMSG_PENDING_HOLE_RESTARTED) {
            GameMsg_Send(0x54);
            GameMsg_TogglePending(GAMEMSG_PENDING_HOLE_RESTARTED);
        }
    }
}

// Every frame outside the menus: sends the messages that wait.
void GameMsg_SendPending(void) {
    MsgArg args[3];
    if (gGameMsgPending != 0) {
        if (gGameMsgPending & GAMEMSG_PENDING_CONCEDED) {
            Mem_set(args, 0, sizeof(args));
            args[0].i = GUI_POST_SHOT_CONCEDED;
            args[1].f = 0.0f;
            args[2].i = gGameMsgPendingValue;
            UISProcessHint(gpFrontEnd->pHandler, GAMEMSG_POST_SHOT, 3, (s32*)args);
            GameMsg_TogglePending(GAMEMSG_PENDING_CONCEDED);
        }
        if (gGameMsgPending & GAMEMSG_PENDING_HOLE_RESTARTED) {
            GameMsg_Send(GAMEMSG_HOLE_RESTARTED);
            GameMsg_TogglePending(GAMEMSG_PENDING_HOLE_RESTARTED);
            GameMsg_SendInt(GAMEMSG_HIDE_HUD, GUI_VIEW_FULL_SCREEN);
        }
        if (gGameMsgPending & GAMEMSG_PENDING_PAUSE_MENU_OPENED) {
            GameMsg_Send(GAMEMSG_PAUSE_MENU_OPENED);
            GameMsg_TogglePending(GAMEMSG_PENDING_PAUSE_MENU_OPENED);
        }
        if (gGameMsgPending & GAMEMSG_PENDING_PAUSE_MENU_CLOSED) {
            GameMsg_Send(GAMEMSG_PAUSE_MENU_CLOSED);
            GameMsg_TogglePending(GAMEMSG_PENDING_PAUSE_MENU_CLOSED);
        }
        if (gGameMsgPending & GAMEMSG_PENDING_ZOOM_CAMERA_OFF) {
            GameMsg_Send2Ints(GAMEMSG_ZOOM_CAMERA, 0, gGameMsgPendingValue);
            GameMsg_TogglePending(GAMEMSG_PENDING_ZOOM_CAMERA_OFF);
        }
        if (gGameMsgPending & GAMEMSG_PENDING_SPECIAL_HUD) {
            GameMsg_SendInt(GAMEMSG_SPECIAL_HUD, gGameMsgPendingValue);
            GameMsg_TogglePending(GAMEMSG_PENDING_SPECIAL_HUD);
        }
    }
}

void GameMsg_Send(int nMsg) {
    MsgArg arg;
    GameMsg_OnSend_Empty(nMsg);
    Mem_set(&arg, 0, sizeof(arg));
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 0, (s32*)&arg);
}

// Each sender calls it before its message goes out.
static void GameMsg_OnSend_Empty(int nMsg) {
}

void GameMsg_Send1(int nMsg, u32 uFloats, void* pValue1) {
    MsgArg args[1];
    GameMsg_OnSend_Empty(nMsg);
    Mem_set(args, 0, sizeof(args));
    if (uFloats & GAMEMSG_FLOAT(0)) {
        args[0].f = *(f32*)pValue1;
    } else {
        args[0].i = *(s32*)pValue1;
    }
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 1, (s32*)args);
}

void GameMsg_Send2(int nMsg, u32 uFloats, void* pValue1, void* pValue2) {
    MsgArg args[2];
    GameMsg_OnSend_Empty(nMsg);
    Mem_set(args, 0, sizeof(args));
    if (uFloats & GAMEMSG_FLOAT(0)) {
        args[0].f = *(f32*)pValue1;
    } else {
        args[0].i = *(s32*)pValue1;
    }
    if (uFloats & GAMEMSG_FLOAT(1)) {
        args[1].f = *(f32*)pValue2;
    } else {
        args[1].i = *(s32*)pValue2;
    }
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 2, (s32*)args);
}

void GameMsg_Send3(int nMsg, u32 uFloats, void* pValue1, void* pValue2, void* pValue3) {
    MsgArg args[3];
    Mem_set(args, 0, sizeof(args));
    GameMsg_OnSend_Empty(nMsg);
    if (uFloats & GAMEMSG_FLOAT(0)) {
        args[0].f = *(f32*)pValue1;
    } else {
        args[0].i = *(s32*)pValue1;
    }
    if (uFloats & GAMEMSG_FLOAT(1)) {
        args[1].f = *(f32*)pValue2;
    } else {
        args[1].i = *(s32*)pValue2;
    }
    if (uFloats & GAMEMSG_FLOAT(2)) {
        args[2].f = *(f32*)pValue3;
    } else {
        args[2].i = *(s32*)pValue3;
    }
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 3, (s32*)args);
}

void GameMsg_Send5(int nMsg, u32 uFloats, void* pValue1, void* pValue2, void* pValue3, void* pValue4,
                   void* pValue5) {
    MsgArg args[5];
    GameMsg_OnSend_Empty(nMsg);
    Mem_set(args, 0, sizeof(args));
    if (uFloats & GAMEMSG_FLOAT(0)) {
        args[0].f = *(f32*)pValue1;
    } else {
        args[0].i = *(s32*)pValue1;
    }
    if (uFloats & GAMEMSG_FLOAT(1)) {
        args[1].f = *(f32*)pValue2;
    } else {
        args[1].i = *(s32*)pValue2;
    }
    if (uFloats & GAMEMSG_FLOAT(2)) {
        args[2].f = *(f32*)pValue3;
    } else {
        args[2].i = *(s32*)pValue3;
    }
    if (uFloats & GAMEMSG_FLOAT(3)) {
        args[3].f = *(f32*)pValue4;
    } else {
        args[3].i = *(s32*)pValue4;
    }
    if (uFloats & GAMEMSG_FLOAT(4)) {
        args[4].f = *(f32*)pValue5;
    } else {
        args[4].i = *(s32*)pValue5;
    }
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 5, (s32*)args);
}

void GameMsg_SendString(int nMsg, char* szText) {
    MsgString str;
    MsgArg arg;
    GameMsg_OnSend_Empty(nMsg);
    Mem_set(&arg, 0, sizeof(arg));
    str.pStr = szText;
    arg.p = &str;
    ((MsgString*)arg.p)->nLen = strlen(szText);
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 1, (s32*)&arg);
}

// Whether the screen is fading to black to leave the round.
u8 GUI_IsFadingToBlack(void) {
    return GUI_GetFadeToBlack();
}

// The long-drive modes' score panel: the score, the last drive's length and kind, and the points it scored.
// In the two-player race each player has a panel; otherwise the player up uses panel 0. nValue5, fValue6 and
// nValue7 are 0 from every caller.
void GUI_UpdateLongDriveScore(int nPanel, int nScore, int nLength, int nKind, int nValue5, int nValue7,
                              int nPoints, f32 fValue6) {
    MsgArg args[8];
    GameMsg_OnSend_Empty(GAMEMSG_LONG_DRIVE_SCORE);
    Mem_set(args, 0, sizeof(args));
    args[0].i = nPanel;
    args[1].i = nScore;
    args[2].i = nLength;
    args[3].i = nKind;
    args[4].i = nValue5;
    args[5].f = fValue6;
    args[6].i = nValue7;
    args[7].i = nPoints;
    UISProcessHint(gpFrontEnd->pHandler, GAMEMSG_LONG_DRIVE_SCORE, 8, (s32*)args);
}

// Tells the UI which variant of the long-drive mode is played, counted from 1.
void GUI_SendLongDriveVariant(int nVariant) {
    GameMsg_SendInt(GAMEMSG_LONG_DRIVE_VARIANT, nVariant);
}

// The number of drives the player has left, as text.
void GUI_SendLongDriveText(char* szText) {
    GameMsg_SendString(GAMEMSG_LONG_DRIVES_LEFT, szText);
}

static u8 GUI_GetFadeToBlack(void) {
    return gUIState.bFadeToBlack;
}
