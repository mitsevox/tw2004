// SitDevTrigger.c: running a matched situation's actions. Each action fires by its chance unless it
// is held back; a sound action plays a line drawn from its bank, any other plays its responses, one
// per kind: commentary lines, crowd reactions, GameBreakers, the golfer's emotions. Its tail: the
// lines and crowd reaction kept for a GameBreaker's end, and two commentary playlists.

#include "game_types.h"
#include "engine.h"
#include "golfer.h"
#include "sitdev.h"
#include "game.h"
#include "game/modes/pgatoursim.h"
#include "game/modes/pgatour.h"

static void GameEffects_SetPostGBNegativeCommentary(int nSound);
static void GameEffects_SetPostGBCrowdLevel(u8 nCrowdLevel);
static void GameEffects_SetPostGBCommentary(u16 uSound);
static void Gaud_StartPlaylist2Comment(int nSound, int a);

// ---- running a script's actions ------------------------------------------------------------

static u8   SitDev_InvokeCommentaryBank(Action* pAction, u8 nEvent);
static u8   SitDev_InvokeAction(Action* pAction, int nPlayer, u8 nEvent);
static u8   SitDev_SuppressAction(Action* pAction, int nFile, int nPlayer, u8 nEvent);
static void SitDev_TriggerResponse(Response* pDo, int nPlayer, u8 nEvent);

// Runs a matched situation's actions for the player (up to four, to the first SITDEV_LIST_END): each
// fires by its percent chance unless SitDev_SuppressAction holds it back, a sound action through
// SitDev_InvokeCommentaryBank, any other through SitDev_InvokeAction. nFile is the situation's
// script file (nFileIndex in its source). Afterwards, when the prediction flags were set for this
// run (gbSitDevPredictionPending) and the last action tried played nothing, the prediction counts as
// not voiced (gbSitDevPredictionVoiced cleared); gbSitDevPredictionPending is cleared either way.
void SitDev_InvokeMultipleActions(Situation* pEntry, int nFile, int nPlayer, u8 nEvent) {
    int i;
    Action* pAction;
    u8 bPlayed = 0;
    for (i = 0; i < 4; i++) {
        if (pEntry->aActions[i] == SITDEV_LIST_END) break;
        pAction = &gpSitDevScripts->pActions[pEntry->aActions[i]];
        if (pAction->nChance > Misc_RandFunc(RANDOM_PRESENTATION) % 100
            && !SitDev_SuppressAction(pAction, nFile, nPlayer, nEvent)) {
            if (pAction->bSound) {
                bPlayed = SitDev_InvokeCommentaryBank(pAction, nEvent);
            } else {
                bPlayed = SitDev_InvokeAction(pAction, nPlayer, nEvent);
            }
        }
    }
    if (gbSitDevPredictionPending && !bPlayed) {
        gbSitDevPredictionVoiced = 0;
    }
    gbSitDevPredictionPending = 0;
}

// A sound action: unless one of its kind (nKind) has played, draws a line from its list
// (SitDev_NumEntries, SitDev_NumEntriesUnused, SitDev_ChooseRandomResponseNoRepeat) and plays it as
// regular commentary (play mode 1; 0 at situation event 30, the flyover). While the GameBreaker
// holds commentary back (GameEffects_SkipOtherCommentary) the drawn line is not played; at
// situation event 8 it is kept for the end of a scripted GameBreaker that fails. Returns whether it
// played.
static u8 SitDev_InvokeCommentaryBank(Action* pAction, u8 nEvent) {
    u32 nLeft;
    int nCount;
    u32 nSound;
    int bNot30;
    if (gpSitDevData->aKindsPlayed[pAction->nKind]) return 0;
    nCount = SitDev_NumEntries(pAction->aList, 50);
    nLeft = SitDev_NumEntriesUnused(pAction->aList, nCount);
    nSound = SitDev_ChooseRandomResponseNoRepeat(pAction->aList, nCount, nLeft,
                                                 Misc_RandFunc(RANDOM_PRESENTATION) % nLeft);
    bNot30 = nEvent != SITDEV_EVENT_FLY_BY;
    if (!GameEffects_SkipOtherCommentary()) {
        Gaud_StartRegularComment(nSound, bNot30);
        gpSitDevData->aKindsPlayed[pAction->nKind] = 1;
        return 1;
    }
    if (nEvent == SITDEV_EVENT_BALL_STOP) {
        GameEffects_SetPostGBNegativeCommentary(nSound);
    }
    return 0;
}

// A response action (bSound clear): its list names responses (pResponses), and each plays through
// SitDev_TriggerResponse. A single response plays unless its kind has played or it is the last line
// played (pLastResponse; allowed at situation event 30). Otherwise, for each kind not played yet: a
// kind with one response plays it unless it is the last line played; a kind with more draws one at
// random, skipping those already drawn (bit 15; when every one is, the marks are cleared) and stepping
// one on past the last line played, and marks it drawn. Returns whether anything played.
static u8 SitDev_InvokeAction(Action* pAction, int nPlayer, u8 nEvent) {
    s32 anCount[SITDEV_NUM_KINDS];
    s32 aaIndex[SITDEV_NUM_KINDS][50];
    Response* pDo;
    int nKind;
    int nPick;
    int nStart;
    int nEntry;
    int i;
    s32 j;
    u8 bPlayed = 0;

    if (pAction->aList[1] == SITDEV_LIST_END) {
        pDo = &gpSitDevScripts->pResponses[pAction->aList[0]];
        if (pDo == gpSitDevData->pLastResponse && nEvent != SITDEV_EVENT_FLY_BY) return 0;
        if (gpSitDevData->aKindsPlayed[pDo->nKind]) return 0;
        SitDev_TriggerResponse(pDo, nPlayer, nEvent);
        gpSitDevData->aKindsPlayed[pDo->nKind] = 1;
        return 1;
    }
    for (i = 0; i < SITDEV_NUM_KINDS; i++) {
        anCount[i] = 0;
    }
    // Sort the entries not played yet by kind.
    for (i = 0; i < 50; i++) {
        if (pAction->aList[i] != SITDEV_LIST_END) {
            nKind = gpSitDevScripts->pResponses[pAction->aList[i] & SITDEV_ENTRY_MASK].nKind;
            if (!gpSitDevData->aKindsPlayed[nKind]) {
                aaIndex[nKind][anCount[nKind]] = i;
                anCount[(u32)nKind]++;      // fake match: a second spelling of the index, not CSE'd
            }
        }
    }
    for (nKind = 0; nKind < SITDEV_NUM_KINDS; nKind++) {
        if (anCount[nKind] == 1) {
            if (&gpSitDevScripts->pResponses[pAction->aList[aaIndex[nKind][0]]]
                != gpSitDevData->pLastResponse) {
                SitDev_TriggerResponse(&gpSitDevScripts->pResponses[pAction->aList[aaIndex[nKind][0]]],
                                       nPlayer, nEvent);
                bPlayed = 1;
                gpSitDevData->aKindsPlayed[nKind] = 1;
            }
        } else if (anCount[nKind] > 1) {
            nPick = Misc_RandFunc(RANDOM_PRESENTATION) % anCount[nKind];
            nEntry = aaIndex[nKind][nPick];
            nStart = nPick;
            while (pAction->aList[nEntry] & SITDEV_ENTRY_DRAWN) {
                nPick++;
                if (nPick == anCount[nKind]) {
                    nPick = 0;
                }
                nEntry = aaIndex[nKind][nPick];
                if (nPick == nStart) {
                    // Every entry has been drawn: start the deck over.
                    for (j = 0; j < anCount[nKind]; j++) {
                        pAction->aList[aaIndex[nKind][j]] &= SITDEV_ENTRY_MASK;
                    }
                    nPick = nStart;
                    break;
                }
            }
            pDo = &gpSitDevScripts->pResponses[pAction->aList[nEntry]];
            if (pDo == gpSitDevData->pLastResponse) {
                nPick++;
                if (nPick == anCount[nKind]) {
                    nPick = 0;
                }
                nEntry = aaIndex[nKind][nPick];
                pDo =&gpSitDevScripts->pResponses[pAction->aList[nEntry] & SITDEV_ENTRY_MASK];
            }
            SitDev_TriggerResponse(pDo, nPlayer, nEvent);
            gpSitDevData->aKindsPlayed[nKind] = 1;
            pAction->aList[nEntry] |= SITDEV_ENTRY_DRAWN;
            bPlayed = 1;
        }
    }
    return bPlayed;
}

// Whether an action is held back. Script files 21 and 22: in rounds with custom holes (gpGame
// bCustomRound, bRandom18, bDream18, nRegionalRound), and during a challenge
// (PlayNow_IsChallengeRunning; file 22 only for a ball not on lie 0). Situation events 20 and 31
// while a GameBreaker is up, except script file 2. Commentary actions (kinds 1 and 2) during a
// replay, in modes 6 to 8, when GM_Currently_SkillZoneMode says so, and in mode 11.
static u8 SitDev_SuppressAction(Action* pAction, int nFile, int nPlayer, u8 nEvent) {
    int nMode = GM_GetModeType();
    if (nFile == 22 || nFile == 21) {
        if (gpGame->bCustomRound || gpGame->bRandom18 || gpGame->bDream18 || gpGame->nRegionalRound) return 1;
        if (PlayNow_IsChallengeRunning()) {
            if (nFile == 21) return 1;
            if (nFile == 22 && gPlayers[nPlayer].ball.nLie != 0) return 1;
        }
    }
    if (gGameEffects.bGameBreaker &&
        (nEvent == SITDEV_EVENT_BALL_PREDICTION_DONE || nEvent == SITDEV_EVENT_BALL_HIT_DELAYED)
        && nFile != 2) return 1;
    if (pAction->nKind != 1 && pAction->nKind != 2) return 0;
    if (gSession.bReplay || (u32)(nMode - GM_SpeedGolfMatch_mode) <= 2
        || GM_Currently_SkillZoneMode()) return 1;
    if (!PlayNow_IsChallengeRunning() && nMode != GM_Lessons_mode) return 0;
    if (nMode == GM_Lessons_mode) return 1;
    return 0;
}

// Does one response, by its kind: 1 a line of regular commentary when commentary is on (options
// aSoundLevels[4]): played unless the GameBreaker holds commentary back, and remembered as the last
// line (pLastResponse) either way; 11 a line of playlist 2 (play mode 0 for player 0, else 2) when
// commentary is on and not held back; 10 a line kept for a GameBreaker that works, when commentary is
// on; 7 a crowd reaction (Gaud_InitCrowdReactionSound), kept for the GameBreaker's end while it holds
// commentary back; 4 a GameBreaker for a player whose controller is 8 or lower (fn_8002E8B4): in
// flight for argument 0, else scripted with it; 12 and 13 set the player's shot emotion
// (Emotion_SetAnimationType) or its predicted emotion (fn_8006ACE0) and note that the scripts did.
static void SitDev_TriggerResponse(Response* pDo, int nPlayer, u8 nEvent) {
    int bNot30;
    int nArg;
    switch (pDo->nKind) {
    case 1:
        if (gSession.options.aSoundLevels[4]) {
            bNot30 = nEvent != SITDEV_EVENT_FLY_BY;
            if (!GameEffects_SkipOtherCommentary()) {
                Gaud_StartRegularComment((u16)pDo->nArgument, bNot30);
            }
            gpSitDevData->pLastResponse = pDo;
        }
        break;
    case 11:
        if (gSession.options.aSoundLevels[4] && !GameEffects_SkipOtherCommentary()) {
            u16 uSound = pDo->nArgument;
            nArg = 2;
            if (nPlayer == 0) {
                nArg = 0;
            }
            Gaud_StartPlaylist2Comment(uSound, nArg);
        }
        break;
    case 10:
        if (gSession.options.aSoundLevels[4]) {
            GameEffects_SetPostGBCommentary(pDo->nArgument);
        }
        break;
    case 7:
        if (GameEffects_SkipOtherCommentary()) {
            GameEffects_SetPostGBCrowdLevel(pDo->nArgument);
        } else {
            Gaud_InitCrowdReactionSound(pDo->nArgument, nEvent != SITDEV_EVENT_HIT_BALL);
        }
        break;
    case 4:
        if (fn_8002E8B4(nPlayer)) {
            if (pDo->nArgument == 0) {
                GameEffects_InFlightGameBreakerTrigger(nPlayer);
            } else {
                GameEffects_ScriptedGameBreakerTrigger(nPlayer, pDo->nArgument);
            }
        }
        break;
    case 12:
        Emotion_SetAnimationType(nPlayer, pDo->nArgument);
        gbSitDevEmotionSet[nPlayer] = 1;
        break;
    case 13:
        fn_8006ACE0(nPlayer, pDo->nArgument);
        gbSitDevPredictedEmotionSet[nPlayer] = 1;
        break;
    }
}

// Clears the group flags (SitDevData.pGroupFlags, one byte per group, nGroups of them), so every
// situation group may fire again: at each shot set-up (situation event 3) and when the scripts
// load.
void SitDev_ClearGroupFlags(void) {
    u32 i;
    for (i = 0; i < gpSitDevScripts->nGroups; i++) {
        gpSitDevData->pGroupFlags[i] = 0;
    }
}

// ---- sounds and music ----------------------------------------------------------------------

// Keeps a commentary line for the end of a scripted GameBreaker the shot did not achieve
// (gGameEffects.nPostGBNegLine; GameEffects_EndGameBreaker plays it), unless one is kept already;
// not in mode 11.
static void GameEffects_SetPostGBNegativeCommentary(int nSound) {
    if (GM_GetModeType() != GM_Lessons_mode && !gGameEffects.bPostGBNegLine) {
        gGameEffects.nPostGBNegLine = nSound;
        gGameEffects.bPostGBNegLine = 1;
    }
}

// Keeps a crowd reaction (gGameEffects.nPostGBCrowdLevel) for the end of a scripted GameBreaker the
// shot did not achieve (GameEffects_EndGameBreaker).
static void GameEffects_SetPostGBCrowdLevel(u8 nCrowdLevel) {
    gGameEffects.bPostGBCrowdLevel = 1;
    gGameEffects.nPostGBCrowdLevel = nCrowdLevel;
}

// Keeps a commentary line for the end of a GameBreaker that works (gGameEffects.nPostGBLine: a
// predicted one, or a scripted one the shot achieved; GameEffects_EndGameBreaker plays it), unless
// one is kept already; not in mode 11.
static void GameEffects_SetPostGBCommentary(u16 uSound) {
    if (GM_GetModeType() != GM_Lessons_mode && !gGameEffects.bPostGBLine) {
        gGameEffects.nPostGBLine = uSound;
        gGameEffects.bPostGBLine = 1;
    }
}

// Plays commentary line nSound of playlist 0, the regular commentary (Gaud_StartComment; a is its
// play mode).
void Gaud_StartRegularComment(int nSound, int a) {
    Gaud_StartComment(0, nSound, a);
}

// Plays commentary line nSound of playlist 2 (Gaud_StartComment; a is its play mode): response kind
// 11.
static void Gaud_StartPlaylist2Comment(int nSound, int a) {
    Gaud_StartComment(2, nSound, a);
}
