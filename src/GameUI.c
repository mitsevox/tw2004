// GameUI.c: the HUD during a round: showing and hiding it, the pause menu, the message after a shot, the
// queues of award messages, the scorecards, the caddie tip window and the target's readout. The HUD itself
// runs in the UI's scripts; this file sends it messages and keeps track of what it reports back.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "game/modes/mode22.h"
#include "game/modes/mode26.h"
#include "core/gameaudio.h"
#include "core/memcard.h"

#define GUI_MAX_CONTROLLERS 9

GUI_MessageQueueElement gRecordMessages[GUI_MAX_QUEUED_MESSAGES];
GUI_MessageQueueElement gPrizeMessages[GUI_MAX_QUEUED_MESSAGES];
GUI_MessageQueueElement gTrophyMessages[GUI_MAX_QUEUED_MESSAGES];
GUI_MessageQueueElement gUnlockMessages[GUI_MAX_QUEUED_MESSAGES];
GUI_MessageQueueElement gGolferUnlockMessages[GUI_MAX_QUEUED_MESSAGES];
GUI_MessageQueueElement gMovieMessages[GUI_MAX_QUEUED_MESSAGES];
GUI_MessageQueueElement gTourAwardMessages[GUI_MAX_QUEUED_MESSAGES];
GUI_MessageQueueElement gMedalMessages[GUI_MAX_QUEUED_MESSAGES];
GUI_MessageQueueElement gQueue8Messages[GUI_MAX_QUEUED_MESSAGES];
GUI_MessageQueueElement gQueue9Messages[GUI_MAX_QUEUED_MESSAGES];
GUI_MessageQueueElement gEventWonMessages[GUI_MAX_QUEUED_MESSAGES];
GUI_MessageQueueElement gLadderMessages[GUI_MAX_QUEUED_MESSAGES];
u8          gbControllerPulled[GUI_MAX_CONTROLLERS];

char gszUIMessage83[8] = "";

u8  gbPauseMenuOpen;
u8  gbPostShotUIAnimating[3];   // split screen has a display per player, one screen uses the first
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
u8  gbModeEndOfHoleCardDeferred;
u8  gbEndOfGameCardDeferred;
u8  gbModeEndOfGameCardDeferred;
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
s32 gDeferredPostShotMessage;   // a GUI_PostShotMessage, 0 for none
s32 gNumMovieMessages;
s32 gNumTourAwardMessages;
s32 gNumMedalMessages;
s32 gNumQueue8Messages;
s32 gNumQueue9Messages;
s32 gNumEventWonMessages;
s32 gNumLadderMessages;
s32 gUnreadUICount;
u8  gbEndOfGamePending;
u8  gbEndOfHolePending;
u8  gbUnreadKeyPopEnabled;

static void  GUI_UpdateAllUIData(void);
static void  GUI_SetControllerPulled(int nController);
static void GUI_UpdateCourseUIData(void);
static void GUI_UpdateGolferUIData(void);
static void GUI_ToggleTapin(int show);
static void GUI_ShowLadderMessage(int nMessage, int nValue, int nProfile);
static void GUI_ShowEventWonMessage(int nMessage, int nValue, int nProfile);
static void GUI_ShowQueue9Message(int nMessage, int nValue, int nProfile);
static void GUI_ShowQueue8Message(int nMessage, int nValue, int nProfile);
static void GUI_ShowMedalMessage(int nMessage, int nValue, int nProfile);
static void GUI_ShowTourAwardMessage(int nMessage, int nValue, int nProfile);
static void GUI_ShowGolferUnlockMessage(int nMessage, int nValue, int nProfile);
static void GUI_ShowUnlockMessage(int nMessage, int nValue, int nProfile);
static void GUI_ShowRecordMessage(int nMessage, int nValue, int nProfile);
static void GUI_ShowTrophyMessage(int nMessage, int nValue, int nProfile);
static void GUI_ShowPrizeMessage(int nMessage, int nValue, int nProfile);

// As a hole starts or restarts: nothing is showing, queued or waiting.
void GUI_Init(void) {
    gbPauseMenuOpen = 0;
    gbPostShotUIAnimating[0] = 0;
    gbPostShotUIAnimating[1] = 0;
    gbPostShotUIAnimating[2] = 0;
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
    gNumMovieMessages = 0;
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
    gbModeEndOfHoleCardDeferred = 0;
    gbEndOfGameCardDeferred = 0;
    gbModeEndOfGameCardDeferred = 0;
    gbUIMessage80Deferred = 0;
    gbUIMessage83Deferred = 0;
    gbCaddieTipWindowOpen = 0;
    gbCaddieTipWindowClosed = 0;
    gbMessageQueueHeld = 0;
    gbUnreadKeyPopEnabled = 0;
    GUI_ClearSpecialHUDCounters();
    GUI_SendControllersPresent();
}

void GUI_DeInit(void) {
    Input_vStopAllVibration();
}

void GUI_ShowToggleFullScreenUI(u8 show) {
    if (show) {
        GUI_UpdateAllUIData();
        GameMsg_SendInt(GAMEMSG_SHOW_HUD, GUI_VIEW_FULL_SCREEN);
    } else {
        GameMsg_SendInt(GAMEMSG_HIDE_HUD, GUI_VIEW_FULL_SCREEN);
    }
    gbFullScreenHudVisible = show;
    gUnreadFullScreenHudToggleFrame = gSession.nFrameCount;
}

void GUI_ShowTogglePlayer1UI(u8 show) {
    if (show) {
        GUI_UpdateAllUIData();
        GameMsg_SendInt(GAMEMSG_SHOW_HUD, GUI_VIEW_PLAYER1);
    } else {
        GameMsg_SendInt(GAMEMSG_HIDE_HUD, GUI_VIEW_PLAYER1);
    }
    gbPlayer1HudVisible = show;
    gUnreadPlayer1HudToggleFrame = gSession.nFrameCount;
}

void GUI_ShowTogglePlayer2UI(u8 show) {
    if (show) {
        GUI_UpdateAllUIData();
        GameMsg_SendInt(GAMEMSG_SHOW_HUD, GUI_VIEW_PLAYER2);
    } else {
        GameMsg_SendInt(GAMEMSG_HIDE_HUD, GUI_VIEW_PLAYER2);
    }
    gbPlayer2HudVisible = show;
    gUnreadPlayer2HudToggleFrame = gSession.nFrameCount;
}

// Shows or hides the HUD a player sees.
void GUI_ToggleUI(int PlayerID, u8 show) {
    if (gSession.nSplitScreen) {
        if (PlayerID == 0) {
            GUI_ShowTogglePlayer1UI(show);
            return;
        }
        GUI_ShowTogglePlayer2UI(show);
        return;
    }
    GUI_ShowToggleFullScreenUI(show);
}

void GUI_HideAllToggleUI(void) {
    if (gSession.nSplitScreen) {
        GUI_ShowTogglePlayer1UI(0);
        GUI_ShowTogglePlayer2UI(0);
        return;
    }
    GUI_ShowToggleFullScreenUI(0);
}

u8 GUI_UIVisible(int PlayerID) {
    if (gSession.nSplitScreen) {
        if (PlayerID == 0) {
            return gbPlayer1HudVisible;
        }
        return gbPlayer2HudVisible;
    }
    return gbFullScreenHudVisible;
}

// Has the HUD read everything it shows again.
static void GUI_UpdateAllUIData(void) {
    GUI_UpdateGolferUIData();
    GUI_UpdateCourseUIData();
    GUI_UpdateShotUIData();
    GUI_UpdateLieUIData();
    GUI_UpdateWindUIData();
}

void GUI_OpenPauseMenu(void) {
    if (gSession.nPaused == 0) {
        GameMsg_SetPending(GAMEMSG_PENDING_PAUSE_MENU_OPENED);
        Input_vStopAllVibration();
        GUI_ShowReplayLogo(0);
        if (TI_bCounterIsRunning(TI_COUNTER_GAME)) {
            TI_sStopCounter(TI_COUNTER_GAME);
        }
        gbPauseMenuOpen = 1;
        gSession.nPaused = SESSION_PAUSED;
        GameEffects_Pause(1);
        EASBio_SetGamePlayState(0);
        if (PlayNow_IsChallengeRunning()) {
            PlayNow_OnPause();
        }
    }
}

// The next GUI_PauseMenuClosed ends the round, as it does after the end-of-game scorecard.
void GUI_SetEndOfGamePending(void) {
    gbEndOfGamePending = 1;
    gbEndOfHolePending = 0;
}

// Closes the pause menu. After a scorecard it also moves on: the end-of-game one ends the round, the
// end-of-hole one starts the next hole. The game stays paused while the screen fades to black.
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
        MC_ParkSaveImages();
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
            EVENT_Trigger(0, kEventID_ScoreCardDone, 0, -1);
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
                gPlayers[j].ball.nLie = LIE_TEE_e;
            }
            Gaud_StopComment();
        }
        if ((s8)gSession.options.nCommentaryVolume == 0) {
            Gaud_StopComment();
        }
    }
}

u8 GUI_IsPauseMenuOpen(void) {
    return gbPauseMenuOpen;
}

// Shows the message after a shot, a GUI_PostShotMessage; yardage is the number that goes with it: the
// distance, the strokes over par (GUI_POST_SHOT_OVER_PAR) or how often the shot clock ran out, else 0. The
// lessons show none.
void GUI_StartPostShotUI(int type, f32 yardage, int PlayerID) {
    int value3;
    if (GM_GetModeType() != GM_Lessons_mode) {
        value3 = PlayerID + 1;
        GameMsg_Send3(GAMEMSG_POST_SHOT, GAMEMSG_FLOAT(1), &type, &yardage, &value3);
        gbPostShotUIRequested = 1;
    }
}

// For a post-shot message sent without GUI_StartPostShotUI.
void GUI_FlagPostShotRequest(void) {
    gbPostShotUIRequested = 1;
}

// Someone pressed the button to move on from the message after a shot.
void GUI_AdvancePostShotUI(int PlayerID) {
    GameMsg_SendInt(GAMEMSG_ADVANCE_POST_SHOT, PlayerID + 1);
    GUI_HideAllHelpTips();
}

// Hides the button prompts.
void GUI_HideAllHelpTips(void) {
    GUI_ToggleMulligan(0);
    GUI_ToggleReplay(0);
    GUI_ToggleTapin(0);
}

// The UI reports that the message after a shot has come up.
void GUI_PostShotUIStart(int nDisplay) {
    gbPostShotUIAnimating[nDisplay] = 1;
    gbAwardUIAnimating = 0;
    gbPostShotUIRequested = 0;
}

// Whether the message after a shot still holds the player up: it is on its way or showing. The long-drive
// modes' winner counts too.
u8 GUI_IsPostShotUIAnimating(int PlayerID) {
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
        return gbPostShotUIAnimating[PlayerID];
    }
    return gbPostShotUIAnimating[0];
}

// The UI reports that the message after a shot has gone.
void GUI_PostShotUIFinished(int nDisplay) {
    gbPostShotUIAnimating[nDisplay] = 0;
    gbAwardUIAnimating = 0;
    gbPostShotUIRequested = 0;
}

u8 GUI_IsPausedOrPostShotUIAnimating(int nPlayer) {
    int bResult = 0;
    if (GUI_IsPauseMenuOpen() || GUI_IsPostShotUIAnimating(nPlayer)) {
        bResult = 1;
    }
    return bResult;
}

// Queues a message to show once the message after the shot is up (GUI_CheckMessageQue). Movies already queued
// are not queued again.
void GUI_QueUIMessageMessage(GUI_MessageQue_t messageType, int param1, int param2, int param3) {
    int i;
    switch (messageType) {
    case GUI_QUEUE_PRIZE:
        i = gNumPrizeMessages++;
        gPrizeMessages[i].nMessage = param1;
        gPrizeMessages[i].nValue = param2;
        gPrizeMessages[i].nProfile = param3;
        return;
    case GUI_QUEUE_RECORD:
        i = gNumRecordMessages++;
        gRecordMessages[i].nMessage = param1;
        gRecordMessages[i].nValue = param2;
        gRecordMessages[i].nProfile = param3;
        return;
    case GUI_QUEUE_TROPHY:
        i = gNumTrophyMessages++;
        gTrophyMessages[i].nMessage = param1;
        gTrophyMessages[i].nValue = param2;
        gTrophyMessages[i].nProfile = param3;
        return;
    case GUI_QUEUE_UNLOCK:
        i = gNumUnlockMessages++;
        gUnlockMessages[i].nMessage = param1;
        gUnlockMessages[i].nValue = param2;
        gUnlockMessages[i].nProfile = param3;
        return;
    case GUI_QUEUE_GOLFER_UNLOCK:
        i = gNumGolferUnlockMessages++;
        gGolferUnlockMessages[i].nMessage = param1;
        gGolferUnlockMessages[i].nValue = param2;
        gGolferUnlockMessages[i].nProfile = param3;
        return;
    case GUI_QUEUE_TOUR_AWARD:
        i = gNumTourAwardMessages++;
        gTourAwardMessages[i].nMessage = param1;
        gTourAwardMessages[i].nValue = param2;
        gTourAwardMessages[i].nProfile = param3;
        return;
    case GUI_QUEUE_MEDAL:
        i = gNumMedalMessages++;
        gMedalMessages[i].nMessage = param1;
        gMedalMessages[i].nValue = param2;
        gMedalMessages[i].nProfile = param3;
        return;
    case GUI_QUEUE8:
        i = gNumQueue8Messages++;
        gQueue8Messages[i].nMessage = param1;
        gQueue8Messages[i].nValue = param2;
        gQueue8Messages[i].nProfile = param3;
        return;
    case GUI_QUEUE9:
        i = gNumQueue9Messages++;
        gQueue9Messages[i].nMessage = param1;
        gQueue9Messages[i].nValue = param2;
        gQueue9Messages[i].nProfile = param3;
        return;
    case GUI_QUEUE_EVENT_WON:
        i = gNumEventWonMessages++;
        gEventWonMessages[i].nMessage = param1;
        gEventWonMessages[i].nValue = param2;
        gEventWonMessages[i].nProfile = param3;
        return;
    case GUI_QUEUE_LADDER:
        i = gNumLadderMessages++;
        gLadderMessages[i].nMessage = param1;
        gLadderMessages[i].nValue = param2;
        gLadderMessages[i].nProfile = param3;
        return;
    case GUI_QUEUE_MOVIE:
        for (i = 0; i < gNumMovieMessages; i++) {
            if (param1 == gMovieMessages[i].nMessage) {
                return;
            }
        }
        gMovieMessages[gNumMovieMessages].nMessage = param1;
        gMovieMessages[gNumMovieMessages].nValue = param2;
        gMovieMessages[gNumMovieMessages].nProfile = param3;
        gNumMovieMessages++;
        return;
    }
}

// The game ends level and goes to a playoff: says so once no message after a shot is up.
void GUI_GolfersTiedUIMessage(void) {
    gDeferredPostShotMessage = GUI_POST_SHOT_GOLFERS_TIED;
}

// Whether a message or a scorecard waits to be shown.
u8 GUI_GetUIMessageQued(void) {
    if (gNumRecordMessages != 0 || gNumPrizeMessages != 0 || gNumTrophyMessages != 0
        || gNumUnlockMessages != 0 || gNumGolferUnlockMessages != 0 || gDeferredPostShotMessage != 0
        || gbModeEndOfHoleCardDeferred != 0 || gbEndOfHoleCardDeferred != 0
        || gbModeEndOfGameCardDeferred != 0 || gbEndOfGameCardDeferred != 0
        || gNumTourAwardMessages != 0 || gNumMedalMessages != 0 || gNumQueue8Messages != 0
        || gNumQueue9Messages != 0 || gNumEventWonMessages != 0 || gNumLadderMessages != 0
        || gbUIMessage80Deferred != 0 || gbUIMessage83Deferred != 0) {
        return 1;
    }
    return 0;
}

// Shows the next thing that waits; true while there was one, or a scorecard is up. Queued messages need a
// display after a shot up to show in, so with none they first ask for one; then each call shows the newest
// message of the first queue that has any. What was deferred goes up when no display is up.
// Nothing sets gbUIMessage80Deferred or gbUIMessage83Deferred.
u8 GUI_CheckMessageQue(void) {
    u8 messageSent = 0;
    if (gbMessageQueueHeld) {
        return 1;
    }
    if (!gbPostShotUIAnimating[0] && !gbPostShotUIAnimating[1] && !gbPostShotUIAnimating[2]) {
        if (gNumRecordMessages != 0 || gNumPrizeMessages != 0 || gNumTrophyMessages != 0
            || gNumUnlockMessages != 0 || gNumGolferUnlockMessages != 0 || gNumTourAwardMessages != 0
            || gNumMedalMessages != 0 || gNumQueue8Messages != 0 || gNumQueue9Messages != 0
            || gNumEventWonMessages != 0 || gNumLadderMessages != 0) {
            if (!gbPostShotUIRequested) {
                GUI_StartPostShotUI(GUI_POST_SHOT_QUEUED_MESSAGES, 0.0f, 0);
            }
            return 1;
        }
        if (gDeferredPostShotMessage != 0 && !gbPostShotUIRequested) {
            GUI_StartPostShotUI(gDeferredPostShotMessage, 0.0f, 0);
            gDeferredPostShotMessage = 0;
            return 1;
        }
        if (gbModeEndOfHoleCardDeferred && !gbPostShotUIRequested) {
            gbModeEndOfHoleCardDeferred = 0;
            GUI_BetweenHolesScorecard(1);
            return 1;
        }
        if (gbEndOfHoleCardDeferred && !gbPostShotUIRequested) {
            gbEndOfHoleCardDeferred = 0;
            GUI_BetweenHolesScorecard(0);
            return 1;
        }
        if (gbModeEndOfGameCardDeferred && !gbPostShotUIRequested) {
            gbModeEndOfGameCardDeferred = 0;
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
            GameMsg_SendString(0x53, gszUIMessage83);
            return 1;
        }
    }
    if (gNumPrizeMessages != 0) {
        GUI_ShowPrizeMessage(gPrizeMessages[gNumPrizeMessages - 1].nMessage,
                             gPrizeMessages[gNumPrizeMessages - 1].nValue,
                             gPrizeMessages[gNumPrizeMessages - 1].nProfile);
        messageSent = 1;
        gNumPrizeMessages--;
    } else if (gNumTrophyMessages != 0) {
        GUI_ShowTrophyMessage(gTrophyMessages[gNumTrophyMessages - 1].nMessage,
                              gTrophyMessages[gNumTrophyMessages - 1].nValue,
                              gTrophyMessages[gNumTrophyMessages - 1].nProfile);
        messageSent = 1;
        gNumTrophyMessages--;
    } else if (gNumRecordMessages != 0) {
        GUI_ShowRecordMessage(gRecordMessages[gNumRecordMessages - 1].nMessage,
                              gRecordMessages[gNumRecordMessages - 1].nValue,
                              gRecordMessages[gNumRecordMessages - 1].nProfile);
        messageSent = 1;
        gNumRecordMessages--;
    } else if (gNumUnlockMessages != 0) {
        GUI_ShowUnlockMessage(gUnlockMessages[gNumUnlockMessages - 1].nMessage,
                              gUnlockMessages[gNumUnlockMessages - 1].nValue,
                              gUnlockMessages[gNumUnlockMessages - 1].nProfile);
        messageSent = 1;
        gNumUnlockMessages--;
    } else if (gNumGolferUnlockMessages != 0) {
        GUI_ShowGolferUnlockMessage(gGolferUnlockMessages[gNumGolferUnlockMessages - 1].nMessage,
                                    gGolferUnlockMessages[gNumUnlockMessages - 1].nValue,
                                    gGolferUnlockMessages[gNumUnlockMessages - 1].nProfile);
        messageSent = 1;
        gNumGolferUnlockMessages--;
    } else if (gNumTourAwardMessages != 0) {
        GUI_ShowTourAwardMessage(gTourAwardMessages[gNumTourAwardMessages - 1].nMessage,
                                 gTourAwardMessages[gNumTourAwardMessages - 1].nValue,
                                 gTourAwardMessages[gNumTourAwardMessages - 1].nProfile);
        messageSent = 1;
        gNumTourAwardMessages--;
    } else if (gNumMedalMessages != 0) {
        GUI_ShowMedalMessage(gMedalMessages[gNumMedalMessages - 1].nMessage,
                             gMedalMessages[gNumMedalMessages - 1].nValue,
                             gMedalMessages[gNumMedalMessages - 1].nProfile);
        messageSent = 1;
        gNumMedalMessages--;
    } else if (gNumQueue8Messages != 0) {
        GUI_ShowQueue8Message(gQueue8Messages[gNumQueue8Messages - 1].nMessage,
                              gQueue8Messages[gNumQueue8Messages - 1].nValue,
                              gQueue8Messages[gNumQueue8Messages].nProfile);
        messageSent = 1;
        gNumQueue8Messages--;
    } else if (gNumQueue9Messages != 0) {
        GUI_ShowQueue9Message(gQueue9Messages[gNumQueue9Messages - 1].nMessage,
                              gQueue9Messages[gNumQueue9Messages - 1].nValue,
                              gQueue9Messages[gNumQueue9Messages - 1].nProfile);
        messageSent = 1;
        gNumQueue9Messages--;
    } else if (gNumEventWonMessages != 0) {
        GUI_ShowEventWonMessage(gEventWonMessages[gNumEventWonMessages - 1].nMessage,
                                gEventWonMessages[gNumEventWonMessages - 1].nValue,
                                gEventWonMessages[gNumEventWonMessages - 1].nProfile);
        messageSent = 1;
        gNumEventWonMessages--;
    } else if (gNumLadderMessages != 0) {
        GUI_ShowLadderMessage(gLadderMessages[gNumLadderMessages - 1].nMessage,
                              gLadderMessages[gNumLadderMessages - 1].nValue,
                              gLadderMessages[gNumLadderMessages - 1].nProfile);
        messageSent = 1;
        gNumLadderMessages--;
    } else if (gbEndOfGamePending || gbEndOfHolePending) {
        messageSent = 1;
    }
    return messageSent;
}

// Whether a scorecard is up, until GUI_PauseMenuClosed moves on from it.
u8 GUI_ScoreCardUp(void) {
    int bUp = 0;
    if (gbEndOfGamePending || gbEndOfHolePending) {
        bUp = 1;
    }
    return bUp;
}

// Shows the scorecard after a hole: the mode's own (bModeCard) or the standard one. It waits while a message
// after a shot is up or anything is queued.
void GUI_BetweenHolesScorecard(u8 bModeCard) {
    if (gbPostShotUIAnimating[0] || gbPostShotUIAnimating[1] || gbPostShotUIAnimating[2]
        || gNumRecordMessages != 0 || gNumPrizeMessages != 0 || gNumTrophyMessages != 0
        || gNumUnlockMessages != 0 || gNumGolferUnlockMessages != 0 || gDeferredPostShotMessage != 0
        || gNumTourAwardMessages != 0 || gNumMedalMessages != 0 || gNumQueue8Messages != 0
        || gNumQueue9Messages != 0 || gNumEventWonMessages != 0 || gNumLadderMessages != 0) {
        if (bModeCard) {
            gbModeEndOfHoleCardDeferred = 1;
        }
        if (!bModeCard) {
            gbEndOfHoleCardDeferred = 1;
        }
    } else {
        if (GM_GetModeType() != GM_SpeedGolfPoints_mode) {
            Gaud_OnScoreCard(1, 0);
        }
        gbEndOfHolePending = 1;
        GameEffects_ResetGameEffectSettings();
        if (bModeCard) {
            GameMsg_Send2Ints(GAMEMSG_SCORECARD, GUI_SCORECARD_END_OF_HOLE, 1);
            EVENT_Trigger(EVENT_NO_PLAYER, kEventID_LeaderboardDisplay, 0, -1);
            return;
        }
        GameMsg_Send2Ints(GAMEMSG_SCORECARD, GUI_SCORECARD_END_OF_HOLE, 0);
    }
}

// The next GUI_PauseMenuClosed moves on to the next hole, as it does after the end-of-hole scorecard.
void GUI_SetEndOfHolePending(void) {
    gbEndOfHolePending = 1;
}

// The same for the scorecard after the last hole. In the long-drive modes' split screen the views come back
// from black at once.
void GUI_EndOfGameScorecard(u8 bModeCard) {
    if (gbPostShotUIAnimating[0] || gbPostShotUIAnimating[1] || gbPostShotUIAnimating[2]
        || gNumRecordMessages != 0 || gNumPrizeMessages != 0 || gNumTrophyMessages != 0
        || gNumUnlockMessages != 0 || gNumGolferUnlockMessages != 0 || gDeferredPostShotMessage != 0
        || gNumTourAwardMessages != 0 || gNumMedalMessages != 0 || gNumQueue8Messages != 0
        || gNumQueue9Messages != 0 || gNumEventWonMessages != 0 || gNumLadderMessages != 0) {
        if (bModeCard) {
            gbModeEndOfGameCardDeferred = 1;
        }
        if (!bModeCard) {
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
            f32 vFadeColor[4] = {0.0f, 0.0f, 0.0f, 1.0f};
            CameraController_FadeIn(ViewController_GetCameraControl(gPlayers[0].viewControllerID[0]), 0.0f,
                                    vFadeColor);
            CameraController_FadeIn(ViewController_GetCameraControl(gPlayers[1].viewControllerID[0]), 0.0f,
                                    vFadeColor);
        }
        if (bModeCard) {
            GameMsg_Send2Ints(GAMEMSG_SCORECARD, GUI_SCORECARD_END_OF_GAME, 1);
            EVENT_Trigger(EVENT_NO_PLAYER, kEventID_LeaderboardDisplay, 0, -1);
            return;
        }
        GameMsg_Send2Ints(GAMEMSG_SCORECARD, GUI_SCORECARD_END_OF_GAME, 0);
    }
}

// A controller has held INPUT_SPIN for more than 10 frames.
void GUI_SendButtonHeld(int nController) {
    GameMsg_SendInt(GAMEMSG_BUTTON_HELD, nController);
}

// Shows a caddie tip, a CADDIETIP_* with its text. The full one holds the swing until its window closes.
void GUI_ShowCaddieTipWindow(u8 show, int textID) {
    GameMsg_Send2Ints(GAMEMSG_CADDIE_TIP, show, textID);
    if (show == CADDIETIP_FULL) {
        gbCaddieTipWindowOpen = 1;
    }
}

// A Play Now challenge's intro, before its first swing. Like the other two intros it uses the caddie tip's
// window, which holds the swing until it closes.
void GUI_ShowChallengeIntro(int nGroup) {
    GameMsg_SendInt(GAMEMSG_CHALLENGE_INTRO, nGroup);
    gbCaddieTipWindowOpen = 1;
}

void GUI_ShowRealtimeEventIntro(int nGroup) {
    GameMsg_SendInt(GAMEMSG_REALTIME_EVENT_INTRO, nGroup);
    gbCaddieTipWindowOpen = 1;
}

// Before a tee shot on a hole with a contest.
void GUI_ShowHoleContestIntro(int nContest) {
    GameMsg_SendInt(GAMEMSG_HOLE_CONTEST_INTRO, nContest);
    gbCaddieTipWindowOpen = 1;
}

// The UI reports the window open.
void GUI_CaddieTipWindowIsOpen(void) {
    gbCaddieTipWindowOpen = 1;
}

// Whether the swing is held for the caddie tip window. The first call after it closes brings the HUD and the
// target's readout back, and is still true.
u8 GUI_IsCaddieTipWindowOpen(void) {
    if (gbCaddieTipWindowClosed) {
        GUI_ShowToggleFullScreenUI(1);
        GUI_ToggleTargetInfo(gPlayers[gCurrentPlayer].nUISlot, 1);
        gbCaddieTipWindowClosed = 0;
        return 1;
    }
    return gbCaddieTipWindowOpen;
}

// The UI reports the window closed.
void GUI_CaddieTipWindowClosed(void) {
    gbCaddieTipWindowOpen = 0;
    gbCaddieTipWindowClosed = 1;
}

u8 GUI_IsEndGameUiShowing(void) {
    return gbEndOfGamePending;
}

// Moves the target's readout to a point on the 512 by 448 screen.
void GUI_MoveTargetInfo(int x, int y, int PlayerID) {
    int value3;
    if (gSession.nSplitScreen) {
        if (PlayerID == 0) {
            value3 = GUI_VIEW_PLAYER1;
        } else {
            value3 = GUI_VIEW_PLAYER2;
        }
    } else {
        value3 = 0;
    }
    GameMsg_Send3Ints(GAMEMSG_MOVE_TARGET_INFO, x, y, value3);
}

// The target's readout: its distance, its height above the ball in feet and the same in inches, and the
// distance as a percentage of what the club reaches.
void GUI_UpdateTargetInfo(f32 yardage, f32 elevfeet, f32 elevinches, f32 powerpercent, int PlayerID) {
    int value4;
    if (gSession.nSplitScreen) {
        if (PlayerID == 0) {
            value4 = 0;
        } else {
            value4 = 1;
        }
    } else {
        value4 = 0;
    }
    GameMsg_Send5(GAMEMSG_UPDATE_TARGET_INFO,
                  GAMEMSG_FLOAT(0) | GAMEMSG_FLOAT(1) | GAMEMSG_FLOAT(2) | GAMEMSG_FLOAT(3),
                  &yardage, &elevfeet, &elevinches, &powerpercent, &value4);
}

// Shows one of the lessons' texts, or none (-1).
void GUI_ShowLessonText(int nText) {
    GameMsg_SendInt(GAMEMSG_LESSON_TEXT, nText);
}

// Empty, so a pulled controller never pauses the game.
void GUI_DetectControllerPull(void) {
}

static void GUI_SetControllerPulled(int nController) {
    gbControllerPulled[nController] = 1;
}

// A controller is plugged in. Nothing ever marks one as pulled (GUI_DetectControllerPull is empty), so the
// body, which would end the pause for a pulled controller, never runs.
void GUI_OnControllerPresent(int nController) {
    PlayerCtrl_t i;
    if (gbControllerPulled[nController]) {
        if (nController >= 0) {
            gbControllerPulled[nController] = 0;
        }
        for (i = 0; i < GUI_MAX_CONTROLLERS; i++) {
            if (gbControllerPulled[i]) {
                GUI_SetControllerPulled(i);
                return;
            }
        }
        GUI_SendControllersPresent();
        if (gSession.nPaused == SESSION_PAUSED_FOR_CONTROLLER) {
            if (!TI_bCounterIsRunning(TI_COUNTER_GAME)) {
                TI_vStartCounter(TI_COUNTER_GAME);
            }
            gbPauseMenuOpen = 0;
            GameEffects_Pause(0);
            MC_ParkSaveImages();
            gSession.nPaused = 0;
            return;
        }
        gSession.nPaused = SESSION_PAUSED;
    }
}

void GUI_ClearControllersPulled(void) {
    int i;
    for (i = 0; i < GUI_MAX_CONTROLLERS; i++) {
        gbControllerPulled[i] = 0;
    }
}

// The hole contests' results, in the same queue as the records, don't count.
u8 GUI_AreTrophysOrRecordsQueued(void) {
    int i;
    if (gNumTrophyMessages > 0 || gNumTourAwardMessages > 0) {
        return 1;
    }
    if (gNumRecordMessages > 0) {
        for (i = 0; i < gNumRecordMessages; i++) {
            if (gRecordMessages[i].nMessage < GUI_RECORD_LONGEST_DRIVE_CONTEST) {
                return 1;
            }
        }
    }
    return 0;
}

// The UI holds the queues back, or lets them go: while held nothing waiting is shown.
void GUI_SetMessageQueHeld(u8 bHeld) {
    gbMessageQueueHeld = bHeld;
}

// The UI reports an award coming up. It counts as showing until the message after a shot starts or ends.
void GUI_StartAwardUI(void) {
    gbAwardUIAnimating = 1;
}

u8 GUI_IsAwardUIAnimating(void) {
    return gbAwardUIAnimating;
}

// The UI reports the scorecard up: the game's sounds go quiet.
void GUI_ScorecardForced(void) {
    Gaud_OnScoreCard(1, 0);
}

void GUI_EnableKeyPop(u8 bOn) {
    gbUnreadKeyPopEnabled = bOn;
}

void GameMsg_Send3Ints(int nMsg, int nValue1, int nValue2, int nValue3) {
    GameMsg_Send3(nMsg, 0, &nValue1, &nValue2, &nValue3);
}

static void GUI_UpdateCourseUIData(void) {
    GameMsg_Send(GAMEMSG_UPDATE_COURSE);
}

static void GUI_UpdateGolferUIData(void) {
    GameMsg_Send(GAMEMSG_UPDATE_GOLFER);
}

// Shows or hides the tap-in prompt.
static void GUI_ToggleTapin(int show) {
    GameMsg_SendInt(GAMEMSG_TOGGLE_TAPIN, (show & 0xFF));
}

// The eleven functions below each show one queued message (GUI_CheckMessageQue).

static void GUI_ShowLadderMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_LADDER, nMessage, nValue, nProfile);
}

static void GUI_ShowEventWonMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_EVENT_WON, nMessage, nValue, nProfile);
}

static void GUI_ShowQueue9Message(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_QUEUE9, nMessage, nValue, nProfile);
}

static void GUI_ShowQueue8Message(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_QUEUE8, nMessage, nValue, nProfile);
}

static void GUI_ShowMedalMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_MEDAL, nMessage, nValue, nProfile);
}

static void GUI_ShowTourAwardMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_TOUR_AWARD, nMessage, nValue, nProfile);
}

static void GUI_ShowGolferUnlockMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_GOLFER_UNLOCK, nMessage, nValue, nProfile);
}

static void GUI_ShowUnlockMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_UNLOCK, nMessage, nValue, nProfile);
}

static void GUI_ShowRecordMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_RECORD, nMessage, nValue, nProfile);
}

static void GUI_ShowTrophyMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_TROPHY, nMessage, nValue, nProfile);
}

static void GUI_ShowPrizeMessage(int nMessage, int nValue, int nProfile) {
    GameMsg_Send3Ints(GAMEMSG_PRIZE, nMessage, nValue, nProfile);
}
