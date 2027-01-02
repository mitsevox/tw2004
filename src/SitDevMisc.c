// SitDevMisc.c: smaller parts of the commentary scripts: watching the struck ball for two situation
// events, whether the scripts chose a golfer's emotions this shot, drawing from a list without
// repeats, and two values the scripts test (the tour event place, the game mode).

#include "game_types.h"
#include "engine.h"
#include "golfer.h"
#include "sitdev.h"
#include "game/modes/pgatoursim.h"

static u8    gbSitDevBallOverCupBevel;  // the cup's bevel has been under the watched ball this shot
static PhysicsBall_t* gpSitDevBallThatWasHit;    // the watched ball, NULL for none
static u32   gSitDevBallHitTime;        // gSession.nFrameCount when it was struck

s32 gbSitDevPredictedEmotionSet[NUM_PLAYER_SLOTS];  // per player: the scripts set the predicted
                                                    // emotion this shot
s32 gbSitDevEmotionSet[NUM_PLAYER_SLOTS];           // per player: the scripts set the shot's emotion

// ---- the watched ball ----------------------------------------------------------------------

// A mulligan is taken: the shot played again can raise the cup bevel's situation event again.
void SitDev_OnMulligan(void) {
    SitDev_ClearCupBevelFlag();
}

// Stops watching the struck ball.
void SitDev_ClearBallThatWasHit(void) {
    gpSitDevBallThatWasHit = NULL;
}

u8 SitDev_GetCupBevelFlag(void) {
    return gbSitDevBallOverCupBevel;
}

void SitDev_ClearCupBevelFlag(void) {
    gbSitDevBallOverCupBevel = 0;
}

// Each frame of play, for the watched ball: triggers kEventID_BallHitDelayed 48 frames after the
// hit if the ball is flying or rolling then, and queues a situation event the first time the cup's
// bevel is under the ball, even while it flies.
void SitDev_ThrowBallHitDelayedEvent(void) {
    if (gpSitDevBallThatWasHit == NULL) return;
    switch (gpSitDevBallThatWasHit->state) {
    case PHYSICS_BALLSTATE_BallFlying_e:
    case PHYSICS_BALLSTATE_BallRollingAndSlipping_e:
    case PHYSICS_BALLSTATE_BallPureRolling_e:
        if (48.0f == (f32)(gSession.nFrameCount - gSitDevBallHitTime)) {
            EVENT_Trigger(gpSitDevBallThatWasHit->playerID, kEventID_BallHitDelayed, NULL, -1);
        }
        break;
    }
    if (gpSitDevBallThatWasHit->surfaceID == SURFACE_CUP_BEVEL && !gbSitDevBallOverCupBevel) {
        SitDev_QueueEvent(gpSitDevBallThatWasHit->playerID, 0, SITDEV_EVENT_CUP_BEVEL);
        gbSitDevBallOverCupBevel = 1;
    }
}

// Starts watching a ball as it is struck.
void SitDev_SetBallHitTime(PhysicsBall_t* pBall) {
    gpSitDevBallThatWasHit = pBall;
    gSitDevBallHitTime = gSession.nFrameCount;
}

// Forgets, for every player, that the scripts set an emotion or a predicted emotion.
void SitDev_ClearEmotionStates(void) {
    int i;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gbSitDevEmotionSet[i] = 0;
        gbSitDevPredictedEmotionSet[i] = 0;
    }
}

// Whether the scripts set the player's predicted emotion this shot; GM_SimulateBallMovement starts
// the golfer's reaction animation only then.
u8 SitDev_PredictedEmotionAvailable(int PlayerID) {
    return gbSitDevPredictedEmotionSet[PlayerID] == 1;
}

// ---- drawing without repeats ---------------------------------------------------------------

// The list is used as a deck: a drawn entry is marked SITDEV_ENTRY_DRAWN, and an empty slot holds
// SITDEV_LIST_END.

// How many of the list's iMaxNumEntries entries are in use.
int SitDev_NumEntries(u16* pArray, int iMaxNumEntries) {
    int i;
    int count = 0;
    for (i = 0; i < iMaxNumEntries; i++) {
        if (pArray[i] != SITDEV_LIST_END) {
            count++;
        }
    }
    return count;
}

// How many of the list's numChoices entries are not drawn yet. When all of them are, their marks
// are cleared and the deck starts over: the answer is numChoices.
int SitDev_NumEntriesUnused(u16* pArray, int numChoices) {
    int unused = 0;
    int i;
    u16* pArraySave = pArray;
    for (i = 0; i < numChoices; i++) {
        if ((*pArray & SITDEV_ENTRY_DRAWN) != SITDEV_ENTRY_DRAWN) {
            unused++;
        }
        pArray++;
    }
    if (unused == 0) {
        for (i = numChoices; i > 0; i--) {
            *pArraySave &= SITDEV_ENTRY_MASK;
            pArraySave++;
        }
        return numChoices;
    }
    return unused;
}

// Draws an entry: of those not drawn yet, the one at place random_num (from 0). Marks it drawn and
// returns it without the mark. Its one caller keeps random_num under their number, except with an empty
// list: then the answer is never set. numUnused is not read.
u16 SitDev_ChooseRandomResponseNoRepeat(u16* responses, int numChoices, int numUnused, u32 random_num) {
    int i;
    int index = 0;
    u16 audioID;

    for (i = 0; i < numChoices; i++) {
        if (!(*responses & SITDEV_ENTRY_DRAWN)) {
            if (random_num == index) {
                audioID = *responses;
                *responses |= SITDEV_ENTRY_DRAWN;
                break;
            }
            index++;
        }
        responses++;
    }
    return audioID;
}

// ---- values the scripts test ---------------------------------------------------------------

// The player's place in the tour event as a band: 0 the top 3, 1 the top 10, 2 the top 25, 3 below
// that. 0 outside the PGA TOUR season.
int SitDev_GetPGARank(int playerID) {
    int rank;
    if (GM_GetModeType() == GM_PgaTour_mode) {
        rank = GM_PgaTourSim_GetScoreRankFromEntrantID(playerID, PGA_USER_ENTRANT);
    } else {
        rank = 1;
    }
    if (rank <= 3) return 0;
    if (rank <= 10) return 1;
    return rank <= 25 ? 2 : 3;
}

// The scripts' bit for a game mode, so that one test can cover several modes; 0 for a mode they
// have no bit for.
u16 SitDev_TranslateGameMode(int gameMode) {
    // per GM_ModeType_t: the bit's number, -1 for none
    static s32 lookup[] = {
        0, 1, 2, 3, 4, 5, -1, -1, -1, -1, -1, 6, -1, -1, -1, -1, -1, -1, 7, 8, 9, 10, 11, 12, 13, 14,
        -1, 0,
    };
    s32 nBit = lookup[gameMode];
    return nBit == -1 ? 0 : 1 << nBit;
}
