// SitDevTrigger.c: running a matched situation's actions. Each action fires by its chance unless it
// is held back. An action with audio IDs plays a commentary line drawn from them; any other plays its
// responses, one per kind: commentary, crowd reactions, GameBreakers, the golfer's emotions. Last
// come the lines and crowd reaction kept for a GameBreaker's end, and two ways to play a line.

#include "game_types.h"
#include "engine.h"
#include "golfer.h"
#include "sitdev.h"
#include "game.h"

static u8   SitDev_InvokeCommentaryBank(Action* a, u8 situation);
static u8   SitDev_InvokeAction(Action* a, int PlayerID, u8 situation);
static u8   SitDev_SuppressAction(Action* a, int iFileIndex, int PlayerID, u8 situation);
static void SitDev_TriggerResponse(Response* r, int PlayerID, u8 situation);
static void GameEffects_SetPostGBNegativeCommentary(u16 fileID);
static void GameEffects_SetPostGBCrowdLevel(u8 crowdLevel);
static void GameEffects_SetPostGBCommentary(u16 fileID);
static void Gaud_StartAnnouncerIntroComment(u16 commentID, TCommentPlayMode mode);

// Tries each of the situation's actions. When the situation was about where the look-ahead ball lands
// and the last action tried played nothing, the scripts count as not having responded to it.
void SitDev_InvokeMultipleActions(Situation* s, int iFileIndex, int PlayerID, u8 situation) {
    int i;
    Action* a;
    u8 playedComment = 0;

    for (i = 0; i < SITDEV_MAX_ACTIONS; i++) {
        if (s->aActions[i] == SITDEV_LIST_END) break;
        a = &gpSitDevScripts->pActions[s->aActions[i]];
        if (a->nChance > Misc_RandFunc(RANDOM_PRESENTATION) % 100
            && !SitDev_SuppressAction(a, iFileIndex, PlayerID, situation)) {
            if (a->bHasAudioIDs) {
                playedComment = SitDev_InvokeCommentaryBank(a, situation);
            } else {
                playedComment = SitDev_InvokeAction(a, PlayerID, situation);
            }
        }
    }
    if (gbSitDevPredictionPending && !playedComment) {
        gbSitDevPredictionResponded = 0;
    }
    gbSitDevPredictionPending = 0;
}

// Draws a line from the action's audio IDs and plays it, unless one of the action's kind has played
// this frame. While a GameBreaker holds commentary back the drawn line is lost, except that one for
// the ball stopping is kept to play when a scripted GameBreaker fails. Returns whether the line played.
static u8 SitDev_InvokeCommentaryBank(Action* a, u8 situation) {
    u32 numUnused;
    int numChoices;
    u16 audioID;
    TCommentPlayMode mode;

    if (gpSitDevData->aKindsPlayed[a->nKind]) return 0;
    numChoices = SitDev_NumEntries(a->aList, SITDEV_MAX_LIST);
    numUnused = SitDev_NumEntriesUnused(a->aList, numChoices);
    audioID = SitDev_ChooseRandomResponseNoRepeat(a->aList, numChoices, numUnused,
                                                  Misc_RandFunc(RANDOM_PRESENTATION) % numUnused);
    mode = situation == SITDEV_EVENT_FLY_BY ? COMMENT_PLAY_NEXT : COMMENT_PLAY_IF_IDLE;
    if (!GameEffects_SkipOtherCommentary()) {
        Gaud_StartRegularComment(audioID, mode);
        gpSitDevData->aKindsPlayed[a->nKind] = 1;
        return 1;
    }
    if (situation == SITDEV_EVENT_BALL_STOP) {
        GameEffects_SetPostGBNegativeCommentary(audioID);
    }
    return 0;
}

// Plays one of the action's responses for each kind that has not played this frame, drawn at random
// without repeats. The last commentary line played is not played again straight away: another of its
// kind takes its place, or nothing when it is the only one. An action's only response still plays on
// a flyover. Returns whether anything played.
static u8 SitDev_InvokeAction(Action* a, int PlayerID, u8 situation) {
    s32 numMatchingResponses[SITDEV_NUM_KINDS];
    s32 responseIDs[SITDEV_NUM_KINDS][SITDEV_MAX_LIST];
    Response* r;
    int nKind;
    int nPick;
    int start;
    int actionResponseIndex;
    int i;
    s32 j;
    u8 triggeredResponse = 0;

    if (a->aList[1] == SITDEV_LIST_END) {
        r = &gpSitDevScripts->pResponses[a->aList[0]];
        if (r == gpSitDevData->pLastResponse && situation != SITDEV_EVENT_FLY_BY) return 0;
        if (gpSitDevData->aKindsPlayed[r->nKind]) return 0;
        SitDev_TriggerResponse(r, PlayerID, situation);
        gpSitDevData->aKindsPlayed[r->nKind] = 1;
        return 1;
    }
    for (i = 0; i < SITDEV_NUM_KINDS; i++) {
        numMatchingResponses[i] = 0;
    }
    for (i = 0; i < SITDEV_MAX_LIST; i++) {
        if (a->aList[i] != SITDEV_LIST_END) {
            r = &gpSitDevScripts->pResponses[a->aList[i] & SITDEV_ENTRY_MASK];
            if (!gpSitDevData->aKindsPlayed[r->nKind]) {
                responseIDs[r->nKind][numMatchingResponses[r->nKind]] = i;
                numMatchingResponses[r->nKind]++;
            }
        }
    }
    for (nKind = 0; nKind < SITDEV_NUM_KINDS; nKind++) {
        if (numMatchingResponses[nKind] == 1) {
            if (&gpSitDevScripts->pResponses[a->aList[responseIDs[nKind][0]]]
                != gpSitDevData->pLastResponse) {
                SitDev_TriggerResponse(&gpSitDevScripts->pResponses[a->aList[responseIDs[nKind][0]]],
                                       PlayerID, situation);
                triggeredResponse = 1;
                gpSitDevData->aKindsPlayed[nKind] = 1;
            }
        } else if (numMatchingResponses[nKind] > 1) {
            nPick = Misc_RandFunc(RANDOM_PRESENTATION) % numMatchingResponses[nKind];
            actionResponseIndex = responseIDs[nKind][nPick];
            start = nPick;
            while (a->aList[actionResponseIndex] & SITDEV_ENTRY_DRAWN) {
                nPick++;
                if (nPick == numMatchingResponses[nKind]) {
                    nPick = 0;
                }
                actionResponseIndex = responseIDs[nKind][nPick];
                if (nPick == start) {
                    // Every entry has been drawn: start the deck over.
                    for (j = 0; j < numMatchingResponses[nKind]; j++) {
                        a->aList[responseIDs[nKind][j]] &= SITDEV_ENTRY_MASK;
                    }
                    nPick = start;
                    break;
                }
            }
            r = &gpSitDevScripts->pResponses[a->aList[actionResponseIndex]];
            if (r == gpSitDevData->pLastResponse) {
                nPick++;
                if (nPick == numMatchingResponses[nKind]) {
                    nPick = 0;
                }
                actionResponseIndex = responseIDs[nKind][nPick];
                r = &gpSitDevScripts->pResponses[a->aList[actionResponseIndex] & SITDEV_ENTRY_MASK];
            }
            SitDev_TriggerResponse(r, PlayerID, situation);
            gpSitDevData->aKindsPlayed[nKind] = 1;
            a->aList[actionResponseIndex] |= SITDEV_ENTRY_DRAWN;
            triggeredResponse = 1;
        }
    }
    return triggeredResponse;
}

// Whether an action is held back. Script files 21 and 22 never run in a round of picked holes (custom,
// Random 18, Dream 18 or a compilation course), and in a Play Now challenge only file 22 does, for a
// tee shot.
// Nothing but file 2 runs for the shot's prediction, or soon after the hit, while a GameBreaker is up.
// Commentary is off in replays, speed golf, target games and lessons.
static u8 SitDev_SuppressAction(Action* a, int iFileIndex, int PlayerID, u8 situation) {
    int nMode = GM_GetModeType();

    if (iFileIndex == 22 || iFileIndex == 21) {
        if (gpGame->bCustomRound || gpGame->bRandom18 || gpGame->bDream18 || gpGame->nCompilation) return 1;
        if (PlayNow_IsChallengeRunning()) {
            if (iFileIndex == 21) return 1;
            if (iFileIndex == 22 && gPlayers[PlayerID].ball.nLie != LIE_TEE_e) return 1;
        }
    }
    if (gGameEffects.bGameBreaker
        && (situation == SITDEV_EVENT_BALL_PREDICTION_DONE || situation == SITDEV_EVENT_BALL_HIT_DELAYED)
        && iFileIndex != 2) return 1;
    if (a->nKind != SITDEV_KIND_COMMENTARY && a->nKind != SITDEV_KIND_COMMENTARY_2) return 0;
    if (gSession.bReplay || nMode == GM_SpeedGolfMatch_mode || nMode == GM_SpeedGolfPoints_mode
        || nMode == GM_SpeedGolf_mode
        || GM_Currently_SkillZoneMode()) return 1;
    if (!PlayNow_IsChallengeRunning() && nMode != GM_Lessons_mode) return 0;
    if (nMode == GM_Lessons_mode) return 1;
    return 0;
}

// Does one response. Nothing that plays or keeps a line runs with the commentary volume
// (nCommentaryVolume) at 0. A regular line counts as the last one played even when a GameBreaker
// holds it back.
static void SitDev_TriggerResponse(Response* r, int PlayerID, u8 situation) {
    TCommentPlayMode mode;

    switch (r->nKind) {
    case SITDEV_KIND_COMMENTARY:
        if (gSession.options.nCommentaryVolume) {
            mode = situation == SITDEV_EVENT_FLY_BY ? COMMENT_PLAY_NEXT : COMMENT_PLAY_IF_IDLE;
            if (!GameEffects_SkipOtherCommentary()) {
                Gaud_StartRegularComment(r->nArgument, mode);
            }
            gpSitDevData->pLastResponse = r;
        }
        break;
    case SITDEV_KIND_ANNOUNCER_INTRO:
        if (gSession.options.nCommentaryVolume && !GameEffects_SkipOtherCommentary()) {
            u16 commentID = r->nArgument;
            mode = COMMENT_PLAY_NOW;
            if (PlayerID == PLR_1_e) {
                mode = COMMENT_PLAY_NEXT;
            }
            Gaud_StartAnnouncerIntroComment(commentID, mode);
        }
        break;
    case SITDEV_KIND_POST_GB_COMMENTARY:
        if (gSession.options.nCommentaryVolume) {
            GameEffects_SetPostGBCommentary(r->nArgument);
        }
        break;
    case SITDEV_KIND_CROWD_REACTION:
        if (GameEffects_SkipOtherCommentary()) {
            GameEffects_SetPostGBCrowdLevel(r->nArgument);
        } else {
            Gaud_InitCrowdReactionSound(r->nArgument, situation != SITDEV_EVENT_HIT_BALL
                                        ? CROWD_REACSIT_STOP_FOLLOWING : CROWD_REACSIT_KEEP_FOLLOWING);
        }
        break;
    case SITDEV_KIND_GAMEBREAKER:
        if (PLR_IsHumanPlayer(PlayerID)) {
            if (r->nArgument == 0) {
                GameEffects_InFlightGameBreakerTrigger(PlayerID);
            } else {
                GameEffects_ScriptedGameBreakerTrigger(PlayerID, r->nArgument);
            }
        }
        break;
    case SITDEV_KIND_EMOTION:
        Emotion_SetAnimationType(PlayerID, r->nArgument);
        gbSitDevEmotionSet[PlayerID] = 1;
        break;
    case SITDEV_KIND_PREDICTED_EMOTION:
        Emotion_SetPredictedAnimationType(PlayerID, r->nArgument);
        gbSitDevPredictedEmotionSet[PlayerID] = 1;
        break;
    }
}

// Lets every situation group run again: as the scripts load, and as each shot is set up.
void SitDev_ClearGroupFlags(void) {
    u32 i;

    for (i = 0; i < gpSitDevScripts->nGroups; i++) {
        gpSitDevData->pGroupFlags[i] = 0;
    }
}

// Keeps a commentary line to play when a scripted GameBreaker fails. The first one kept stays.
static void GameEffects_SetPostGBNegativeCommentary(u16 fileID) {
    if (GM_GetModeType() != GM_Lessons_mode && !gGameEffects.bPostGBNegLine) {
        gGameEffects.nPostGBNegLine = fileID;
        gGameEffects.bPostGBNegLine = 1;
    }
}

// Keeps a crowd reaction to play when a scripted GameBreaker fails.
static void GameEffects_SetPostGBCrowdLevel(u8 crowdLevel) {
    gGameEffects.bPostGBCrowdLevel = 1;
    gGameEffects.nPostGBCrowdLevel = crowdLevel;
}

// Keeps a commentary line to play when a GameBreaker comes off. The first one kept stays.
static void GameEffects_SetPostGBCommentary(u16 fileID) {
    if (GM_GetModeType() != GM_Lessons_mode && !gGameEffects.bPostGBLine) {
        gGameEffects.nPostGBLine = fileID;
        gGameEffects.bPostGBLine = 1;
    }
}

void Gaud_StartRegularComment(u16 commentID, TCommentPlayMode mode) {
    Gaud_StartComment(0, commentID, mode);
}

static void Gaud_StartAnnouncerIntroComment(u16 commentID, TCommentPlayMode mode) {
    Gaud_StartComment(2, commentID, mode);
}
