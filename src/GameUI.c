// GameUI.c: the in-game HUD - showing and hiding each view's HUD, the pause menu, post-shot
// messages, the twelve message queues, the end-of-hole and end-of-round scorecards, and the flags
// that say one of them is up.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "game/modes/mode22.h"
#include "game/modes/mode26.h"
#include "core/gameaudio.h"

static void  GUI_UpdateAllUIData(void);
static void  GUI_SetControllerPulled(int nController);

// The display queues' items (GUI_QueueMessage).
UIQueueItem gRecordMessages[UI_QUEUE_LEN];
UIQueueItem gPrizeMessages[UI_QUEUE_LEN];
UIQueueItem gTrophyMessages[UI_QUEUE_LEN];
UIQueueItem gUnlockMessages[UI_QUEUE_LEN];
UIQueueItem gGolferUnlockMessages[UI_QUEUE_LEN];
UIQueueItem gUnshownMessages[UI_QUEUE_LEN];
UIQueueItem gTourAwardMessages[UI_QUEUE_LEN];
UIQueueItem gMedalMessages[UI_QUEUE_LEN];
UIQueueItem gQueue8Messages[UI_QUEUE_LEN];
UIQueueItem gQueue9Messages[UI_QUEUE_LEN];
UIQueueItem gEventWonMessages[UI_QUEUE_LEN];
UIQueueItem gLadderMessages[UI_QUEUE_LEN];
u8          gControllerPulled[9];

char lbl_80281640[8] = "";      // an empty string sent with message 0x53

u8  gbPauseMenuOpen;
u8  gPostShotUIAnimating[3];
u8  gbPostShotUIRequested;
u8  gbAwardUIAnimating;
u8  gbFullScreenHudVisible;
u8  gbPlayer1HudVisible;
u8  gbPlayer2HudVisible;
u8  gbUnreadHudFlag3;
u8  gbUnreadHudFlag2;
u8  gbUnreadHudFlag1;
u32 gUnreadFullScreenHudToggleFrame;
u32 gUnreadPlayer1HudToggleFrame;
u32 gUnreadPlayer2HudToggleFrame;
u8  gbEndOfHoleCardDeferred;
u8  gbHumanEndOfHoleCardDeferred;
u8  gbEndOfGameCardDeferred;
u8  gbHumanEndOfGameCardDeferred;
u8  gbUIMessage80Deferred;
u8  gbUIMessage83Deferred;
u8  gbCaddieTipWindowOpen;
u8  gbCaddieTipWindowClosed;
u8  gbMessageQueueHeld;
s32 gNumRecordMessages;
s32 gNumPrizeMessages;
s32 gNumTrophyMessages;
s32 gNumUnlockMessages;
s32 gNumGolferUnlockMessages;
s32 gDeferredPostShotMessage;
s32 gNumUnshownMessages;
s32 gNumTourAwardMessages;
s32 gNumMedalMessages;
s32 gNumQueue8Messages;
s32 gNumQueue9Messages;
s32 gNumEventWonMessages;
s32 gNumLadderMessages;
s32 gUnreadUICount;
u8  gbEndOfGamePending;
u8  gbEndOfHolePending;
u8  gbUnreadUIFlag;

// Clears every display flag, queue count and pending message at the start of a hole
// (GM_InitForHole) and when it restarts (GM_RestartHole); also lets the HUD's statistics
// be shown again (GUI_ClearSpecialHUDCounters) and sends UI message 31 (GUI_SendMessage31).
void GUI_Init(void) {
    gbPauseMenuOpen = 0;
    gPostShotUIAnimating[0] = 0;
    gPostShotUIAnimating[1] = 0;
    gPostShotUIAnimating[2] = 0;
    gbPostShotUIRequested = 0;
    gbAwardUIAnimating = 0;
    gbFullScreenHudVisible = 0;
    gbPlayer1HudVisible = 0;
    gbPlayer2HudVisible = 0;
    gbUnreadHudFlag3 = 0;
    gbUnreadHudFlag2 = 0;
    gbUnreadHudFlag1 = 0;
    gNumRecordMessages = 0;
    gNumPrizeMessages = 0;
    gNumTrophyMessages = 0;
    gNumUnlockMessages = 0;
    gNumGolferUnlockMessages = 0;
    gDeferredPostShotMessage = 0;
    gNumUnshownMessages = 0;
    gNumTourAwardMessages = 0;
    gNumMedalMessages = 0;
    gNumQueue8Messages = 0;
    gNumQueue9Messages = 0;
    gNumEventWonMessages = 0;
    gNumLadderMessages = 0;
    gUnreadUICount = 0;
    gbEndOfGamePending = 0;
    gbEndOfHolePending = 0;
    gbEndOfHoleCardDeferred = 0;
    gbHumanEndOfHoleCardDeferred = 0;
    gbEndOfGameCardDeferred = 0;
    gbHumanEndOfGameCardDeferred = 0;
    gbUIMessage80Deferred = 0;
    gbUIMessage83Deferred = 0;
    gbCaddieTipWindowOpen = 0;
    gbCaddieTipWindowClosed = 0;
    gbMessageQueueHeld = 0;
    gbUnreadUIFlag = 0;
    GUI_ClearSpecialHUDCounters();
    GUI_SendMessage31();
}

#define UI_PUSH(q, n)       \
    {                       \
        int i = (n)++;      \
        (q)[i].nMessage = a;       \
        (q)[i].nValue = b;       \
        (q)[i].nProfile = c;       \
    }

// Shuts the in-game HUD down: it only stops every controller's rumble (Input_vStopAllVibration).
void GUI_DeInit(void) {
    Input_vStopAllVibration();
}

// Shows (b = 1: readouts refreshed by GUI_UpdateAllUIData, then UI message 2) or hides (message 1)
// the single-screen HUD, view 1; keeps the state for GUI_UIVisible and the frame count of the
// toggle.
void GUI_ShowToggleFullScreenUI(u8 b) {
    if (b) {
        GUI_UpdateAllUIData();
        GameMsg_SendInt(GAMEMSG_SHOW_HUD, 1);
    } else {
        GameMsg_SendInt(GAMEMSG_HIDE_HUD, 1);
    }
    gbFullScreenHudVisible = b;
    gUnreadFullScreenHudToggleFrame = gSession.nFrameCount;
}

// The same for split screen's first view.
void GUI_ShowTogglePlayer1UI(u8 b) {
    if (b) {
        GUI_UpdateAllUIData();
        GameMsg_SendInt(GAMEMSG_SHOW_HUD, 2);
    } else {
        GameMsg_SendInt(GAMEMSG_HIDE_HUD, 2);
    }
    gbPlayer1HudVisible = b;
    gUnreadPlayer1HudToggleFrame = gSession.nFrameCount;
}

// And its second view.
void GUI_ShowTogglePlayer2UI(u8 b) {
    if (b) {
        GUI_UpdateAllUIData();
        GameMsg_SendInt(GAMEMSG_SHOW_HUD, 3);
    } else {
        GameMsg_SendInt(GAMEMSG_HIDE_HUD, 3);
    }
    gbPlayer2HudVisible = b;
    gUnreadPlayer2HudToggleFrame = gSession.nFrameCount;
}

// Shows or hides a player's HUD.
void GUI_ToggleUI(int nPlayer, u8 b) {
    if (gSession.nSplitScreen) {
        if (nPlayer == 0) {
            GUI_ShowTogglePlayer1UI(b);
            return;
        }
        GUI_ShowTogglePlayer2UI(b);
        return;
    }
    GUI_ShowToggleFullScreenUI(b);
}

// Hides every HUD.
void GUI_HideAllToggleUI(void) {
    if (gSession.nSplitScreen) {
        GUI_ShowTogglePlayer1UI(0);
        GUI_ShowTogglePlayer2UI(0);
        return;
    }
    GUI_ShowToggleFullScreenUI(0);
}

// Whether a player's HUD is up.
u8 GUI_UIVisible(int nPlayer) {
    if (gSession.nSplitScreen) {
        if (nPlayer == 0) {
            return gbPlayer1HudVisible;
        }
        return gbPlayer2HudVisible;
    }
    return gbFullScreenHudVisible;
}

// Refreshes every HUD readout; the show functions call it before a HUD comes up.
static void GUI_UpdateAllUIData(void) {
    GUI_UpdateGolferUIData();
    GUI_UpdateCourseUIData();
    GUI_UpdateShotUIData();
    GUI_UpdateLieUIData();
    GUI_UpdateWindUIData();
}

// Opens the pause menu, once (nothing while already paused): pending UI message 0x31 flagged
// (GameMsg_SetPending(4)), the controllers' rumble stopped, message 0x23 with 0, the game's
// counter stopped, the pause flag GUI_IsPauseMenuOpen returns and gSession.nPaused set, a
// GameBreaker paused, EASBio's play state 0, and in a GameMode5 challenge PlayNow_OnPause.
void GUI_OpenPauseMenu(void) {
    if (gSession.nPaused == 0) {
        GameMsg_SetPending(GAMEMSG_PENDING_PAUSE_MENU_OPENED);
        Input_vStopAllVibration();
        GUI_ShowReplayLogo(0);
        if (TI_bCounterIsRunning(TI_COUNTER_GAME)) {
            TI_sStopCounter(TI_COUNTER_GAME);
        }
        gbPauseMenuOpen = 1;
        gSession.nPaused = 1;
        GameEffects_Pause(1);
        EASBio_SetGamePlayState(0);
        if (PlayNow_IsChallengeRunning()) {
            PlayNow_OnPause();
        }
    }
}

// Marks the end-of-round screen as up (and the end-of-hole one not) without showing it, so the next
// GUI_PauseMenuClosed ends the round; a menu command uses it in mode 9.
void GUI_SetEndOfGamePending(void) {
    gbEndOfGamePending = 1;
    gbEndOfHolePending = 0;
}

// Closes the pause menu (nothing when not paused) and finishes what the pause was covering. Unless a menu
// screen is still up (GUI_IsFadingToBlack) it unpauses: the game's counter restarted, the pause flags
// cleared, a GameBreaker resumed, sound unpaused, EASBio's play state 1. Then the save images are parked
// (fn_8009EF98) and message 0x23 with 1 goes out in a replay outside modes 10 and 11. After the
// end-of-round screen gSession.bEndLoop = 1 ends the round. After the end-of-hole screen: event
// 0x46 and the mode's pfnScorecardClosed, then in mode 12 every player's scores for the hole
// cleared and a hole load asked for (HoleLoader_QueueNextHole), the same load in a playoff
// (bInPlayoff) or with bNextHoleSet, otherwise GM_GotoNextSelectedHole; every ball's lie goes back to 0.
// The game's sounds come back on after either screen (and, with the music, in the skill-zone modes
// unless the round is ending); commentary stops after either screen, and whenever options byte 4 is 0.
void GUI_PauseMenuClosed(void) {
    int i;
    int j;
    if (gSession.nPaused != 0) {
        GameMsg_SetPending(GAMEMSG_PENDING_PAUSE_MENU_CLOSED);
        if (Lessons_IsRunning()) {
            Lessons_PauseMenuClosed();
        }
        if (!GUI_IsFadingToBlack()) {
            if (!TI_bCounterIsRunning(TI_COUNTER_GAME)) {
                TI_vStartCounter(TI_COUNTER_GAME);
            }
            gbPauseMenuOpen = 0;
            gSession.nPaused = 0;
            GameEffects_Pause(0);
            Gaud_Pause(0);
            EASBio_SetGamePlayState(1);
        }
        fn_8009EF98();
        if (gSession.bReplay && GM_GetModeType() != GM_Lessons_mode && GM_GetModeType() != GM_Replay_mode) {
            GUI_ShowReplayLogo(1);
        }
        if (GM_Currently_SkillZoneMode() && !gbEndOfGamePending) {
            Gaud_OnScoreCard(0, 1);
        }
        if (gbEndOfGamePending) {
            Gaud_OnScoreCard(0, 0);
            gSession.bEndLoop = 1;
            gbEndOfGamePending = 0;
            Gaud_StopComment();
        }
        if (gbEndOfHolePending) {
            Gaud_OnScoreCard(0, 0);
            EVENT_Trigger(0, 0x46, 0, -1);
            gpGame->pfnScorecardClosed();
            if (GM_GetModeType() == GM_StrokePoints_mode) {
                for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
                    GM_ClearPlayerHoleData(i, GM_GetCurrentHoleIndex());
                }
                HoleLoader_QueueNextHole();
            } else if (gpGame->bInPlayoff || gpGame->bNextHoleSet) {
                HoleLoader_QueueNextHole();
            } else {
                GM_GotoNextSelectedHole();
            }
            gbEndOfHolePending = 0;
            for (j = 0; j < gNumPlayersSetUp; j++) {
                gPlayers[j].ball.nLie = 0;
            }
            Gaud_StopComment();
        }
        if ((s8)gSession.options.nCommentaryVolume == 0) {
            Gaud_StopComment();
        }
    }
}

// The pause flag: set by GUI_OpenPauseMenu, cleared when the menu closes (GUI_PauseMenuClosed,
// GUI_OnControllerPresent) and by GUI_Init.
u8 GUI_IsPauseMenuOpen(void) {
    return gbPauseMenuOpen;
}

// Shows a post-shot message on the HUD: UI message 5 with the message
// type nMsg, the float f (a distance, strokes over par) and the player counted from 1, and a
// post-shot display flagged as requested (GUI_IsPostShotUIAnimating). Nothing in mode 11 (the
// lessons).
void GUI_StartPostShotUI(int nMsg, int nPlayer, f32 f) {
    int nWho;
    if (GM_GetModeType() != GM_Lessons_mode) {
        nWho = nPlayer + 1;
        GameMsg_Send3(GAMEMSG_POST_SHOT, 2, &nMsg, &f, &nWho);
        gbPostShotUIRequested = 1;
    }
}

// Marks a post-shot display as requested (the flag GUI_StartPostShotUI sets), so
// GUI_IsPostShotUIAnimating reports it until the UI starts or finishes it.
void GUI_FlagPostShotRequest(void) {
    gbPostShotUIRequested = 1;
}

// Moves a player's post-shot display on (message 42) and hides the HUD prompts.
void GUI_AdvancePostShotUI(int nPlayer) {
    GameMsg_SendInt(GAMEMSG_ADVANCE_POST_SHOT, nPlayer + 1);
    GUI_HideAllHelpTips();
}

// Hides the HUD's button prompts: mulligan (message 29), replay (46) and tap-in (47).
void GUI_HideAllHelpTips(void) {
    GUI_ToggleMulligan(0);
    GUI_ToggleReplay(0);
    GUI_ToggleTapin(0);
}

// The UI reports a post-shot display showing in screen slot i (the player's in split screen, else
// 0); the request flags clear.
void GUI_PostShotUIStart(int i) {
    gPostShotUIAnimating[i] = 1;
    gbAwardUIAnimating = 0;
    gbPostShotUIRequested = 0;
}

// Whether a post-shot display still holds the player: one has been requested (GUI_StartPostShotUI,
// GUI_FlagPostShotRequest), mode 26's or mode 22's end-of-game countdown is running, or the UI
// reports one showing in the player's screen slot (slot 0 outside split screen).
u8 GUI_IsPostShotUIAnimating(int nPlayer) {
    if (gbPostShotUIRequested) {
        return 1;
    }
    if (GameMode26_IsActive() && GameMode26_IsShowingWinner()) {
        return 1;
    }
    if (GameMode22_IsActive() && GameMode22_IsShowingWinner()) {
        return 1;
    }
    if (gSession.nSplitScreen) {
        return gPostShotUIAnimating[nPlayer];
    }
    return gPostShotUIAnimating[0];
}

// The UI reports the post-shot display in screen slot i gone; the request flags clear too.
void GUI_PostShotUIFinished(int i) {
    gPostShotUIAnimating[i] = 0;
    gbAwardUIAnimating = 0;
    gbPostShotUIRequested = 0;
}

// Whether the pause menu is open or player nPlayer's post-shot display is still running;
// stateFunc.c's flight update takes no replay or mulligan button while it is.
u8 GUI_IsPausedOrPostShotUIAnimating(int nPlayer) {
    int b = 0;
    if (GUI_IsPauseMenuOpen() || GUI_IsPostShotUIAnimating(nPlayer)) {
        b = 1;
    }
    return b;
}

// Adds an item (three values a, b, c) to display queue nQueue, 0..11. Queue 5 skips an item whose a
// is already queued; no queue checks for room (UI_QUEUE_LEN items each). GUI_CheckMessageQue shows
// the items, newest first.
void GUI_QueueMessage(u32 nQueue, int a, int b, int c) {
    int i;
    switch (nQueue) {
    case 0:
        UI_PUSH(gPrizeMessages, gNumPrizeMessages);
        return;
    case 1:
        UI_PUSH(gRecordMessages, gNumRecordMessages);
        return;
    case 2:
        UI_PUSH(gTrophyMessages, gNumTrophyMessages);
        return;
    case 3:
        UI_PUSH(gUnlockMessages, gNumUnlockMessages);
        return;
    case 4:
        UI_PUSH(gGolferUnlockMessages, gNumGolferUnlockMessages);
        return;
    case 6:
        UI_PUSH(gTourAwardMessages, gNumTourAwardMessages);
        return;
    case 7:
        UI_PUSH(gMedalMessages, gNumMedalMessages);
        return;
    case 8:
        UI_PUSH(gQueue8Messages, gNumQueue8Messages);
        return;
    case 9:
        UI_PUSH(gQueue9Messages, gNumQueue9Messages);
        return;
    case 10:
        UI_PUSH(gEventWonMessages, gNumEventWonMessages);
        return;
    case 11:
        UI_PUSH(gLadderMessages, gNumLadderMessages);
        return;
    case 5:
        for (i = 0; i < gNumUnshownMessages; i++) {
            if (a == gUnshownMessages[i].nMessage) {
                return;
            }
        }
        gUnshownMessages[gNumUnshownMessages].nMessage = a;
        gUnshownMessages[gNumUnshownMessages].nValue = b;
        gUnshownMessages[gNumUnshownMessages].nProfile = c;
        gNumUnshownMessages++;
        return;
    }
}

// Queues the golfers-tied HUD message (post-shot message 14), which GUI_CheckMessageQue shows once
// no screen slot is up; the modes call it when a game ends level and goes to a playoff.
void GUI_GolfersTiedUIMessage(void) {
    gDeferredPostShotMessage = 14;
}

// Whether anything waits: a queued item (not queue 5), the pending message or a deferred screen.
u8 GUI_GetUIMessageQued(void) {
    if (gNumRecordMessages != 0 || gNumPrizeMessages != 0 || gNumTrophyMessages != 0 || gNumUnlockMessages
        != 0 ||
        gNumGolferUnlockMessages != 0 || gDeferredPostShotMessage != 0 || gbHumanEndOfHoleCardDeferred != 0
                || gbEndOfHoleCardDeferred != 0 ||
        gbHumanEndOfGameCardDeferred != 0 || gbEndOfGameCardDeferred != 0 || gNumTourAwardMessages != 0
                || gNumMedalMessages != 0 ||
        gNumQueue8Messages != 0 || gNumQueue9Messages != 0 || gNumEventWonMessages != 0 || gNumLadderMessages
                != 0 ||
        gbUIMessage80Deferred != 0 || gbUIMessage83Deferred != 0) {
        return 1;
    }
    return 0;
}

// The HUD message pump, every frame; returns nonzero while anything is still showing (always while
// gbMessageQueueHeld is set). With no screen slot up, queued items only raise message 16, and the pending
// message and the deferred scorecards and messages go up one at a time. With a slot up, the newest
// item of the first non-empty queue, taken in the order 0, 2, 1, 3, 4, 6..11 (queue 5 never), goes
// to that queue's handler. Queue 4 reads its item's second and third values with queue 3's count
// (always 0 there, so from the entry before the queue), and queue 8 reads its third value from one
// entry past the item.
u8 GUI_CheckMessageQue(void) {
    u8 bBusy = 0;
    if (gbMessageQueueHeld) {
        return 1;
    }
    if (!gPostShotUIAnimating[0] && !gPostShotUIAnimating[1] && !gPostShotUIAnimating[2]) {
        if (gNumRecordMessages != 0 || gNumPrizeMessages != 0 || gNumTrophyMessages != 0
            || gNumUnlockMessages != 0 ||
            gNumGolferUnlockMessages != 0 || gNumTourAwardMessages != 0 || gNumMedalMessages != 0
                    || gNumQueue8Messages != 0 ||
            gNumQueue9Messages != 0 || gNumEventWonMessages != 0 || gNumLadderMessages != 0) {
            if (!gbPostShotUIRequested) {
                GUI_StartPostShotUI(GUI_POST_SHOT_QUEUED_MESSAGES, 0, 0.0f);
            }
            return 1;
        }
        if (gDeferredPostShotMessage != 0 && !gbPostShotUIRequested) {
            GUI_StartPostShotUI(gDeferredPostShotMessage, 0, 0.0f);
            gDeferredPostShotMessage = 0;
            return 1;
        }
        if (gbHumanEndOfHoleCardDeferred && !gbPostShotUIRequested) {
            gbHumanEndOfHoleCardDeferred = 0;
            GUI_BetweenHolesScorecard(1);
            return 1;
        }
        if (gbEndOfHoleCardDeferred && !gbPostShotUIRequested) {
            gbEndOfHoleCardDeferred = 0;
            GUI_BetweenHolesScorecard(0);
            return 1;
        }
        if (gbHumanEndOfGameCardDeferred && !gbPostShotUIRequested) {
            gbHumanEndOfGameCardDeferred = 0;
            GUI_EndOfGameScorecard(1);
            return 1;
        }
        if (gbEndOfGameCardDeferred && !gbPostShotUIRequested) {
            gbEndOfGameCardDeferred = 0;
            GUI_EndOfGameScorecard(0);
            return 1;
        }
        if (gbUIMessage80Deferred && !gbPostShotUIRequested) {
            gbUIMessage80Deferred = 0;
            GameMsg_Send(0x50);
            return 1;
        }
        if (gbUIMessage83Deferred && !gbPostShotUIRequested) {
            gbUIMessage83Deferred = 0;
            GameMsg_SendString(0x53, lbl_80281640);
            return 1;
        }
    }
    if (gNumPrizeMessages != 0) {
        GUI_ShowPrizeMessage(gPrizeMessages[gNumPrizeMessages - 1].nMessage,
                             gPrizeMessages[gNumPrizeMessages - 1].nValue,
                    gPrizeMessages[gNumPrizeMessages - 1].nProfile);
        bBusy = 1;
        gNumPrizeMessages--;
    } else if (gNumTrophyMessages != 0) {
        GUI_ShowTrophyMessage(gTrophyMessages[gNumTrophyMessages - 1].nMessage,
                              gTrophyMessages[gNumTrophyMessages - 1].nValue,
                    gTrophyMessages[gNumTrophyMessages - 1].nProfile);
        bBusy = 1;
        gNumTrophyMessages--;
    } else if (gNumRecordMessages != 0) {
        GUI_ShowRecordMessage(gRecordMessages[gNumRecordMessages - 1].nMessage,
                              gRecordMessages[gNumRecordMessages - 1].nValue,
                    gRecordMessages[gNumRecordMessages - 1].nProfile);
        bBusy = 1;
        gNumRecordMessages--;
    } else if (gNumUnlockMessages != 0) {
        GUI_ShowUnlockMessage(gUnlockMessages[gNumUnlockMessages - 1].nMessage,
                              gUnlockMessages[gNumUnlockMessages - 1].nValue,
                    gUnlockMessages[gNumUnlockMessages - 1].nProfile);
        bBusy = 1;
        gNumUnlockMessages--;
    } else if (gNumGolferUnlockMessages != 0) {
        GUI_ShowGolferUnlockMessage(gGolferUnlockMessages[gNumGolferUnlockMessages - 1].nMessage,
                                    gGolferUnlockMessages[gNumUnlockMessages - 1].nValue,
                    gGolferUnlockMessages[gNumUnlockMessages - 1].nProfile);
        bBusy = 1;
        gNumGolferUnlockMessages--;
    } else if (gNumTourAwardMessages != 0) {
        GUI_ShowTourAwardMessage(gTourAwardMessages[gNumTourAwardMessages - 1].nMessage,
                                 gTourAwardMessages[gNumTourAwardMessages - 1].nValue,
                    gTourAwardMessages[gNumTourAwardMessages - 1].nProfile);
        bBusy = 1;
        gNumTourAwardMessages--;
    } else if (gNumMedalMessages != 0) {
        GUI_ShowMedalMessage(gMedalMessages[gNumMedalMessages - 1].nMessage,
                             gMedalMessages[gNumMedalMessages - 1].nValue,
                    gMedalMessages[gNumMedalMessages - 1].nProfile);
        bBusy = 1;
        gNumMedalMessages--;
    } else if (gNumQueue8Messages != 0) {
        GUI_ShowQueue8Message(gQueue8Messages[gNumQueue8Messages - 1].nMessage,
                              gQueue8Messages[gNumQueue8Messages - 1].nValue,
                    gQueue8Messages[gNumQueue8Messages].nProfile);
        bBusy = 1;
        gNumQueue8Messages--;
    } else if (gNumQueue9Messages != 0) {
        GUI_ShowQueue9Message(gQueue9Messages[gNumQueue9Messages - 1].nMessage,
                              gQueue9Messages[gNumQueue9Messages - 1].nValue,
                    gQueue9Messages[gNumQueue9Messages - 1].nProfile);
        bBusy = 1;
        gNumQueue9Messages--;
    } else if (gNumEventWonMessages != 0) {
        GUI_ShowEventWonMessage(gEventWonMessages[gNumEventWonMessages - 1].nMessage,
                                gEventWonMessages[gNumEventWonMessages - 1].nValue,
                    gEventWonMessages[gNumEventWonMessages - 1].nProfile);
        bBusy = 1;
        gNumEventWonMessages--;
    } else if (gNumLadderMessages != 0) {
        GUI_ShowLadderMessage(gLadderMessages[gNumLadderMessages - 1].nMessage,
                              gLadderMessages[gNumLadderMessages - 1].nValue,
                    gLadderMessages[gNumLadderMessages - 1].nProfile);
        bBusy = 1;
        gNumLadderMessages--;
    } else if (gbEndOfGamePending || gbEndOfHolePending) {
        bBusy = 1;
    }
    return bBusy;
}

// Whether the end-of-hole or end-of-round scorecard is up (the flags GUI_BetweenHolesScorecard and
// GUI_EndOfGameScorecard set; GUI_PauseMenuClosed acts on them and clears them).
u8 GUI_ScoreCardUp(void) {
    int b = 0;
    if (gbEndOfGamePending || gbEndOfHolePending) {
        b = 1;
    }
    return b;
}

// Shows the end-of-hole scorecard (UI message 14 with kind 1 and bHuman). While a screen slot is up
// or anything is queued it is deferred (GUI_CheckMessageQue shows it later); otherwise the game's
// sounds go off (not in mode 7), the end-of-hole flag is set for GUI_ScoreCardUp and
// GUI_PauseMenuClosed, the GameBreaker settings are reset, and with bHuman event 0x41 fires.
void GUI_BetweenHolesScorecard(u8 bHuman) {
    if (gPostShotUIAnimating[0] || gPostShotUIAnimating[1] || gPostShotUIAnimating[2] || gNumRecordMessages
        != 0 || gNumPrizeMessages != 0 ||
        gNumTrophyMessages != 0 || gNumUnlockMessages != 0 || gNumGolferUnlockMessages != 0
                || gDeferredPostShotMessage != 0 ||
        gNumTourAwardMessages != 0 || gNumMedalMessages != 0 || gNumQueue8Messages != 0 || gNumQueue9Messages
                != 0 ||
        gNumEventWonMessages != 0 || gNumLadderMessages != 0) {
        if (bHuman) {
            gbHumanEndOfHoleCardDeferred = 1;
        }
        if (!bHuman) {
            gbEndOfHoleCardDeferred = 1;
        }
    } else {
        if (GM_GetModeType() != GM_SpeedGolfPoints_mode) {
            Gaud_OnScoreCard(1, 0);
        }
        gbEndOfHolePending = 1;
        GameEffects_ResetGameEffectSettings();
        if (bHuman) {
            GameMsg_Send2Ints(GAMEMSG_SCORECARD, 1, 1);
            EVENT_Trigger(0xFF, 0x41, 0, -1);
            return;
        }
        GameMsg_Send2Ints(GAMEMSG_SCORECARD, 1, 0);
    }
}

// Marks the end-of-hole screen as up without showing it, so the next GUI_PauseMenuClosed moves on
// (modes 5 and 9, when a hole ends early or restarts).
void GUI_SetEndOfHolePending(void) {
    gbEndOfHolePending = 1;
}

// Shows the end-of-round scorecard (UI message 14 with kind 2), as GUI_BetweenHolesScorecard does
// the end-of-hole one, setting the end-of-round flag; in modes 22 and 26 in split screen both
// players' views have their black fade cleared at once first (CameraController_FadeIn over 0 s).
void GUI_EndOfGameScorecard(u8 bHuman) {
    if (gPostShotUIAnimating[0] || gPostShotUIAnimating[1] || gPostShotUIAnimating[2] || gNumRecordMessages
        != 0 || gNumPrizeMessages != 0 ||
        gNumTrophyMessages != 0 || gNumUnlockMessages != 0 || gNumGolferUnlockMessages != 0
                || gDeferredPostShotMessage != 0 ||
        gNumTourAwardMessages != 0 || gNumMedalMessages != 0 || gNumQueue8Messages != 0 || gNumQueue9Messages
                != 0 ||
        gNumEventWonMessages != 0 || gNumLadderMessages != 0) {
        if (bHuman) {
            gbHumanEndOfGameCardDeferred = 1;
        }
        if (!bHuman) {
            gbEndOfGameCardDeferred = 1;
        }
    } else {
        if (GM_GetModeType() != GM_SpeedGolfPoints_mode) {
            Gaud_OnScoreCard(1, 0);
        }
        gbEndOfGamePending = 1;
        GameEffects_ResetGameEffectSettings();
        if ((GM_GetModeType() == GM_LongDriveRace_mode || GM_GetModeType() == GM_LongDrive_mode)
            && gSession.nSplitScreen) {
            f32 v[4] = {0.0f, 0.0f, 0.0f, 1.0f};
            CameraController_FadeIn(ViewController_GetCameraControl(gPlayers[0].viewControllerID[0]), 0.0f,
                                    v);
            CameraController_FadeIn(ViewController_GetCameraControl(gPlayers[1].viewControllerID[0]), 0.0f,
                                    v);
        }
        if (bHuman) {
            GameMsg_Send2Ints(GAMEMSG_SCORECARD, 2, 1);
            EVENT_Trigger(0xFF, 0x41, 0, -1);
            return;
        }
        GameMsg_Send2Ints(GAMEMSG_SCORECARD, 2, 0);
    }
}

// Sends UI message 59 with a controller number: uiProcessInterface's input loop (UI_ReadControllers)
// calls it in game type 6 when that controller has held button 0x20 of the button table for more
// than 10 frames.
void GUI_SendButtonHeld(int nPlayer) {
    GameMsg_SendInt(GAMEMSG_BUTTON_HELD, nPlayer);
}

// Shows a caddie tip: message 0x22 with CADDIETIP_FULL or CADDIETIP_SHORT and the text's number. A full
// tip also holds the swing (GUI_IsCaddieTipWindowOpen).
void GUI_ShowCaddieTipWindow(u8 show, int textID) {
    GameMsg_Send2Ints(GAMEMSG_CADDIE_TIP, show, textID);
    if (show == CADDIETIP_FULL) {
        gbCaddieTipWindowOpen = 1;
    }
}

// Opens the intro popup of a Play Now challenge in the caddie tip window: message 48 with the
// challenge's group (PlayNow_GetCurrentGroup). STATEFUNC_SwingInit calls it at a human's first
// swing while the intro is pending; the swing is held until the UI closes the window
// (GUI_IsCaddieTipWindowOpen).
void GUI_ShowChallengeIntro(int nGroup) {
    GameMsg_SendInt(GAMEMSG_CHALLENGE_INTRO, nGroup);
    gbCaddieTipWindowOpen = 1;
}

// The same intro for a real-time event (mode 24): message 97 with the challenge's group, in the
// caddie tip window, holding the swing.
void GUI_ShowRealtimeEventIntro(int nGroup) {
    GameMsg_SendInt(GAMEMSG_REALTIME_EVENT_INTRO, nGroup);
    gbCaddieTipWindowOpen = 1;
}

// Opens a hole contest's intro in the caddie tip window (message 57): nContest 0 the longest drive,
// 1 closest to the pin, 2 the hole-in-one prize. STATEFUNC_SwingInit calls it at a human's tee shot
// on a contest hole, in place of a caddie tip; the swing is held until the UI closes the window
// (GUI_IsCaddieTipWindowOpen).
void GUI_ShowHoleContestIntro(int nContest) {
    GameMsg_SendInt(GAMEMSG_HOLE_CONTEST_INTRO, nContest);
    gbCaddieTipWindowOpen = 1;
}

// The UI reports the caddie tip window open (menu command 74 with an argument other than 1, after
// it hides the HUD and the target info): the swing is held (GUI_IsCaddieTipWindowOpen).
// GUI_ShowCaddieTipWindow's full tip and the intro popups set the same flag.
void GUI_CaddieTipWindowIsOpen(void) {
    gbCaddieTipWindowOpen = 1;
}

// Whether the caddie tip window is up: while it is, STATEFUNC_SwingUpdate skips the swing and the
// aim marker (TARGET_RenderMarker) and green grid are not drawn. On the first call after
// GUI_CaddieTipWindowClosed it instead brings the HUD back (GUI_ShowToggleFullScreenUI(1), the
// single-screen one even in split screen) and the current player's target info (message 0x1E
// through GUI_ToggleTargetInfo), and returns 1 once more.
u8 GUI_IsCaddieTipWindowOpen(void) {
    if (gbCaddieTipWindowClosed) {
        GUI_ShowToggleFullScreenUI(1);
        GUI_ToggleTargetInfo(gPlayers[gCurrentPlayer].nUISlot, 1);
        gbCaddieTipWindowClosed = 0;
        return 1;
    }
    return gbCaddieTipWindowOpen;
}

// The UI reports the caddie tip window closed (menu command 74 with 1): the hold ends, and the next
// GUI_IsCaddieTipWindowOpen brings the HUD and the target info back.
void GUI_CaddieTipWindowClosed(void) {
    gbCaddieTipWindowOpen = 0;
    gbCaddieTipWindowClosed = 1;
}

// Whether the end-of-round scorecard is up (the flag GUI_EndOfGameScorecard and
// GUI_SetEndOfGamePending set; GUI_PauseMenuClosed ends the round on it and clears it).
u8 GUI_IsEndGameUiShowing(void) {
    return gbEndOfGamePending;
}

// Places the target info box (message 0x18): x and y on a 512 x 416 screen (TARGET_RenderBallTarget
// keeps y at most 285) and the HUD view it belongs to: 0 on one screen, 2 for player 0 and 3 for
// player 1 in split screen.
void GUI_MoveTargetInfo(int nX, int nY, int nPlayer) {
    int nView;
    if (gSession.nSplitScreen) {
        if (nPlayer == 0) {
            nView = 2;
        } else {
            nView = 3;
        }
    } else {
        nView = 0;
    }
    GameMsg_Send3Ints(GAMEMSG_MOVE_TARGET_INFO, nX, nY, nView);
}

// The target info box's readouts (message 0x19, four floats and an int): the shot's distance, the
// target's height above the ball in feet and in inches (TARGET_RenderBallTarget: 3 and 36 times the
// rise, 0 within 0.015), the share of the club's range (1..100), and the view: 0 on one screen, 0
// for player 0 and 1 for player 1 in split screen (not GUI_MoveTargetInfo's 2 and 3).
void GUI_UpdateTargetInfo(int nPlayer, f32 fYardage, f32 fElevFeet, f32 fElevInches, f32 fPowerPercent) {
    int nView;
    if (gSession.nSplitScreen) {
        if (nPlayer == 0) {
            nView = 0;
        } else {
            nView = 1;
        }
    } else {
        nView = 0;
    }
    GameMsg_Send5(GAMEMSG_UPDATE_TARGET_INFO, 0xF, &fYardage, &fElevFeet, &fElevInches, &fPowerPercent,
                  &nView);
}

// The lessons' text on the HUD (mode 11): message 60 with the text's index (GameMode11's
// lbl_802823F4: the lesson's number less one, or a variant it picks), -1 to hide it.
void GUI_ShowLessonText(int nText) {
    GameMsg_SendInt(GAMEMSG_LESSON_TEXT, nText);
}

// Empty: GM_CheckControllerPulled calls it every frame of a round. Nothing else marks
// a controller pulled (GUI_SetControllerPulled is called only from GUI_OnControllerPresent), so the
// controller-pulled pause never starts.
void GUI_DetectControllerPull(void) {
}

// Marks controller nController as pulled out (gControllerPulled: nine slots, 0..3 used), for
// GUI_OnControllerPresent to clear when it is back.
static void GUI_SetControllerPulled(int nController) {
    gControllerPulled[nController] = 1;
}

// Controller nController is plugged in: uiProcessInterface's input loop calls it every frame for
// each controller present in game type 6, and menu command 61 too. If it was marked pulled,
// the mark is cleared; while another is still marked nothing more happens. With none left the
// controller message goes (GUI_SendMessage31) and the pause ends: gSession.nPaused 2 (paused for
// the controllers) is lifted - the game's counter restarted, the pause-menu flag cleared, a GameBreaker
// resumed, the save images parked (fn_8009EF98) - and any other value becomes 1, the pause menu's
// pause. Nothing marks a controller pulled (GUI_DetectControllerPull is empty).
void GUI_OnControllerPresent(int nController) {
    int i;
    u8* p;
    if (gControllerPulled[nController]) {
        if (nController >= 0) {
            gControllerPulled[nController] = 0;
        }
        for (i = 0, p = gControllerPulled; i < 9; i++, p++) {
            if (*p) {
                GUI_SetControllerPulled(i);
                return;
            }
        }
        GUI_SendMessage31();
        if (gSession.nPaused == 2) {
            if (!TI_bCounterIsRunning(TI_COUNTER_GAME)) {
                TI_vStartCounter(TI_COUNTER_GAME);
            }
            gbPauseMenuOpen = 0;
            GameEffects_Pause(0);
            fn_8009EF98();
            gSession.nPaused = 0;
            return;
        }
        gSession.nPaused = 1;
    }
}

// Clears every controller-pulled mark (all nine slots), when the in-game code starts (GO_vInitIG).
void GUI_ClearControllersPulled(void) {
    gControllerPulled[0] = 0;
    gControllerPulled[1] = 0;
    gControllerPulled[2] = 0;
    gControllerPulled[3] = 0;
    gControllerPulled[4] = 0;
    gControllerPulled[5] = 0;
    gControllerPulled[6] = 0;
    gControllerPulled[7] = 0;
    gControllerPulled[8] = 0;
}

// Whether a trophy or record message waits for the HUD: a trophy ball award (display queue 2) or a
// PGA TOUR award (queue 6), or a record in queue 1 (kind below 10; 10 and 11 are the hole contests'
// results). GameEffects' GameEffects_ScriptedGBDidIt reads it.
u8 GUI_AreTrophysOrRecordsQueued(void) {
    int i;
    if (gNumTrophyMessages > 0 || gNumTourAwardMessages > 0) {
        return 1;
    }
    if (gNumRecordMessages > 0) {
        for (i = 0; i < gNumRecordMessages; i++) {
            if (gRecordMessages[i].nMessage < 10) {
                return 1;
            }
        }
    }
    return 0;
}

// Set by the UI (menu command 145, bHeld 0 or 1): while set, GUI_CheckMessageQue shows nothing and
// reports the HUD busy. GUI_Init clears it.
void GUI_SetMessageQueHeld(u8 bHeld) {
    gbMessageQueueHeld = bHeld;
}

// The UI reports an award display starting (menu command 162, after it hides the HUD prompts):
// GUI_IsAwardUIAnimating is set until a post-shot display starts or finishes (GUI_PostShotUIStart,
// GUI_PostShotUIFinished) or GUI_Init.
void GUI_StartAwardUI(void) {
    gbAwardUIAnimating = 1;
}

// Whether an award display is running (GUI_StartAwardUI): while it is, no mulligan is taken
// (GM_PlayerTakeMulligan) and the replay button is ignored (the show-yardage and simulate states,
// GM_DoPostShotInHoleUI).
u8 GUI_IsAwardUIAnimating(void) {
    return gbAwardUIAnimating;
}

// The UI reports the scorecard up (menu command 163): the game's sounds go off as for the scorecard
// (Gaud_OnScoreCard(1, 0)); GUI_PauseMenuClosed turns them back on.
void GUI_MuteForScoreCard(void) {
    Gaud_OnScoreCard(1, 0);
}

// Set by the UI (menu command 208, b 0 or 1) and cleared by GUI_Init; nothing reads the flag
// (gbUnreadUIFlag).
void GUI_SetUnreadFlag(u8 b) {
    gbUnreadUIFlag = b;
}
