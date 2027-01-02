// SitDev.c: the core of the commentary scripts ("situation development"): their state for the round,
// the loaders they register, and the queue of situation events. The game queues each moment of a
// shot, and once a frame every situation waiting for a queued event is tried.

#include "game_types.h"
#include "engine.h"
#include "golfer.h"
#include "game.h"
#include "sitdev.h"

static SitDevData gSitDevData;
SitDevData* gpSitDevData = &gSitDevData;

static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);

static u8 gbSitDevBreaklinePassedCupQueued;    // SITDEV_EVENT_BREAKLINE_PASSED_CUP has been queued
                                               // since the turn began or the shot was set up
u8 gbSitDevPredictionPending;    // a situation that tests what the look-ahead ball first
                                 // bounces on is running
u8 gbSitDevPredictionResponded;  // the last such situation's actions played something; cleared at
                                 // every shot set-up

// Starts the scripts' state afresh as a round starts.
void SitDev_vInitModule(void) {
    Mem_set(gpSitDevData, 0, sizeof(SitDevData));
    gpSitDevData->pLastResponse = NULL;
    gpSitDevData->nEvents = 0;
    Network_RegisterLoadNetworkCallback(NETWORK_TYPE_COMMENTARY_ZONE, SitDev_NetworkLoadCallback);
    SitDev_ClearBallThatWasHit();
}

// Frees the scripts as a round ends.
void SitDev_vCloseModule(void) {
    if (gpSitDevData->pOptionalBuffer != NULL) {
        Circular_MemFreeFunc(gpSitDevData->pOptionalBuffer);
    }
    Circular_MemFreeFunc(gpSitDevData->pScriptObject);
    Circular_MemFreeFunc(gpSitDevData->pGroupFlags);
    gpSitDevScripts = NULL;
}

// Before a hole loads: forgets the last hole's commentary zones.
void SitDev_vInitBeforeHole(void) {
    gSitDevNumCommentaryZones = 0;
}

void SitDev_vRegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('sscr', SitDev_LoadScripts);
}

void SitDev_vUnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('sscr');
}

// Queues a situation event for a player (EVENT_NO_PLAYER counts as player 0; a negative player
// queues nothing). Some events are dropped:
// - the flyover in custom, random and dream rounds and on compilation courses;
// - a tree hit once the ball has already hit something;
// - the break line passing the cup, after the first time since the turn began or the shot was set up;
// - a new turn, shot set-up or swing while a ball's stop or drop in the cup is still in the
//   queue (what they clear is cleared all the same).
// A frame's first event fills in the state values the scripts test, for its player. For the two
// events about the look-ahead ball, the ball's distance is then that ball's, along the ground.
void SitDev_QueueEvent(int PlayerID, int nUnread, u8 situation) {
    int ePlayer;
    SitDev_EventQueueEntry* qEntry;
    int i;
    f32 delta[3];
    int nInches;

    if (PlayerID == EVENT_NO_PLAYER) {
        ePlayer = 0;
    } else if (PlayerID >= 0) {
        ePlayer = PlayerID;
    } else {
        return;
    }
    if (situation == SITDEV_EVENT_FLY_BY) {
        if (gpGame->bCustomRound || gpGame->bRandom18 || gpGame->bDream18 || gpGame->nCompilation) {
            return;
        }
    }
    switch (situation) {
    case SITDEV_EVENT_HIT_TREE:
        if (gPlayers[PlayerID].ball.collideCount > 0) {
            return;
        }
        break;
    case SITDEV_EVENT_BREAKLINE_PASSED_CUP:
        if (gbSitDevBreaklinePassedCupQueued) {
            return;
        }
        gbSitDevBreaklinePassedCupQueued = 1;
        break;
    case SITDEV_EVENT_SHOT_SETUP:
        gbSitDevPredictionResponded = 0;
        SitDev_ClearGroupFlags();
        SitDev_ClearCupBevelFlag();
        SitDev_ClearBallThatWasHit();
        SitDev_ClearEmotionStates();
        // fall through
    case SITDEV_EVENT_BEGIN_TURN:
        gbSitDevBreaklinePassedCupQueued = 0;
        // fall through
    case SITDEV_EVENT_PRE_SWING:
        SitDev_ClearEmotionStates();
        for (i = 0; i < gpSitDevData->nEvents; i++) {
            // nothing queues 10 or 11
            if (gpSitDevData->aEvents[i].nEvent == SITDEV_EVENT_BALL_STOP ||
                gpSitDevData->aEvents[i].nEvent == SITDEV_EVENT_IN_HOLE ||
                gpSitDevData->aEvents[i].nEvent == 10 || gpSitDevData->aEvents[i].nEvent == 11) {
                return;
            }
        }
        break;
    }
    qEntry = &gpSitDevData->aEvents[gpSitDevData->nEvents];
    qEntry->nPlayer = ePlayer;
    qEntry->nEvent = situation;
    gpSitDevData->nEvents++;
    if (gpSitDevData->nEvents == 1) {
        SitDev_SetupStateVector(ePlayer, situation);
        if (situation == SITDEV_EVENT_BALL_PREDICTION_DONE ||
            situation == SITDEV_EVENT_ESTIMATED_BALL_FIRST_BOUNCE) {
            LLMath_Subtract3(gPlayers[PlayerID].estimatedBall.location,
                             gPlayers[PlayerID].ball.initialShotPosition, delta);
            delta[1] = 0.0f;
            nInches = 36.0f * (f32)Math_Sqrt(LLMath_LengthSquared3(delta));
            _SetStateVecAndCondition(gpSitDevData->aValues, SITDEV_VALUE_BALL_DISTANCE_1, nInches,
                                     gpSitDevData->aUnreadSetBits);
            _SetStateVecAndCondition(gpSitDevData->aValues, SITDEV_VALUE_BALL_DISTANCE_2, nInches,
                                     gpSitDevData->aUnreadSetBits);
        }
    }
}

// Each frame of play: runs the situations the queued events call for, then empties the queue. A
// situation runs when an event it waits for is queued for the first event's player, its conditions
// hold, and no situation of its group, if it has one, has run since the shot was set up. When the
// search meets a shot's end and the scripts set no emotion for that player, it asks for the
// neutral reaction; a winning putt in the cup still gets the winning one.
void SitDev_ProcessEventQueue(void) {
    int i;
    int j;
    Situation* s;
    int PlrAnimEmotionUpdate;
    SitDev_EventQueueEntry* e;
    SitDevData* pData;
    u8 bSituationMatches;
    u8 situation;

    PlrAnimEmotionUpdate = PLAYER_NONE;
    if (gpSitDevData->nEvents == 0) {
        return;
    }
    s = gpSitDevScripts->pSituations;
    for (i = 0; i < (int)gpSitDevScripts->nSituations; i++, s++) {
        pData = gpSitDevData;
        bSituationMatches = 0;
        for (j = 0; j < pData->nEvents; j++) {
            e = &pData->aEvents[j];
            if (e->nEvent == SITDEV_EVENT_SHOT_OVER) {
                PlrAnimEmotionUpdate = e->nPlayer;
            }
            if ((s->nEvent == e->nEvent || s->nEvent == SITDEV_EVENT_ANY) &&
                e->nPlayer == pData->aEvents[0].nPlayer) {
                bSituationMatches = 1;
                break;
            }
        }
        if (bSituationMatches) {
            if (s->source.s.nFileIndex != 22) {
                _SetStateVecAndCondition(gpSitDevData->aValues, SITDEV_VALUE_HOLE,
                                         GM_GetCurrentHoleIndex() + 1, pData->aUnreadSetBits);
            }
            if (SitDev_ConditionsMatch(s, gpSitDevData, e->nPlayer) &&
                (s->nGroup == 0 || !gpSitDevData->pGroupFlags[s->nGroup])) {
                gpSitDevData->pGroupFlags[s->nGroup] = 1;
                situation = gpSitDevData->aEvents[j].nEvent;
                if (situation == SITDEV_EVENT_ESTIMATED_BALL_FIRST_BOUNCE &&
                    (s->aTestBits[SITDEV_VALUE_PREDICTED_HIT_CLASS / 32] &
                     (1 << (SITDEV_VALUE_PREDICTED_HIT_CLASS % 32)))) {
                    gbSitDevPredictionResponded = 1;
                    gbSitDevPredictionPending = 1;
                }
                SitDev_InvokeMultipleActions(s, s->source.s.nFileIndex, gpSitDevData->aEvents[j].nPlayer,
                                             situation);
            }
        }
    }
    if (PlrAnimEmotionUpdate != PLAYER_NONE && gbSitDevEmotionSet[PlrAnimEmotionUpdate] == 0) {
        Emotion_SetAnimationType(PlrAnimEmotionUpdate, POSTSHOTANIM_NEUTRAL);
    }
    gpSitDevData->nEvents = 0;
}

// Stores one state value and marks it set.
void _SetStateVecAndCondition(u16* state_vec, int index, u16 value, u32* condition_vec) {
    state_vec[index] = (int)value;
    condition_vec[index / 32] |= 1 << (index % 32);
}

// Subtracts src2 from src1 into dest: x, y and z.
static asm void LLMath_Subtract3(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}
