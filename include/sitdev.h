// sitdev.h: the commentary scripts ("situation development"): the loaded script tables
// (SitDevFile.c), their run-time state (SitDev.c) and what the other SitDev files share.

#ifndef SITDEV_H
#define SITDEV_H

#include "engine.h"
#include "ball.h"

#define SITDEV_NUM_VALUES 96

// The entries of Situation.aActions and Action.aList.
#define SITDEV_LIST_END    0xFFF0   // no entry here: the list has ended
#define SITDEV_ENTRY_DRAWN 0x8000   // an Action.aList entry already drawn. The marks go once every entry
                                    // of the list (sounds) or of its kind (responses) is drawn
#define SITDEV_ENTRY_MASK  0x7FFF   // the entry without that mark

// The situation events (SitDev_QueueEvent's situation, Situation.nEvent).
enum SitDevEventType {
    SITDEV_EVENT_ANY = 0,                  // in Situation.nEvent: any event will do; never queued
    SITDEV_EVENT_BEGIN_HOLE = 1,
    SITDEV_EVENT_BEGIN_TURN = 2,
    SITDEV_EVENT_SHOT_SETUP = 3,
    SITDEV_EVENT_PRACTICE_SWING = 4,
    SITDEV_EVENT_HIT_BALL = 5,
    SITDEV_EVENT_SWING_DONE = 6,
    SITDEV_EVENT_BALL_MOVING = 7,          // never queued: nothing fires event.c's event for it
    SITDEV_EVENT_BALL_STOP = 8,            // the ball comes to rest, or goes out of bounds
    SITDEV_EVENT_IN_HOLE = 9,              // the ball drops in the cup
    SITDEV_EVENT_END_HOLE = 12,
    SITDEV_EVENT_END_GAME = 13,
    SITDEV_EVENT_HIT_OBJECT = 16,          // the ball hits a course object or a tree
    SITDEV_EVENT_IDLE_10_SECONDS = 18,     // every 10 seconds of play but each 60th
    SITDEV_EVENT_IDLE_60_SECONDS = 19,     // every 60 seconds of play
    SITDEV_EVENT_BALL_PREDICTION_DONE = 20,    // the look-ahead ball (Player.estimatedBall) worked out
    SITDEV_EVENT_HIT_PIN = 21,
    SITDEV_EVENT_LEADERBOARD = 22,         // the leaderboard is shown
    SITDEV_EVENT_UNLOCKED_CHARACTER = 23,
    SITDEV_EVENT_UNLOCKED_COURSE = 24,
    SITDEV_EVENT_PRE_SWING = 25,           // just before the swing
    SITDEV_EVENT_BREAKLINE_PASSED_CUP = 26,    // the putt's break line is drawn past the cup
    SITDEV_EVENT_HIT_TREE = 27,
    SITDEV_EVENT_FIRST_BOUNCE = 28,
    SITDEV_EVENT_ESTIMATED_BALL_FIRST_BOUNCE = 29,    // the look-ahead ball's first bounce
    SITDEV_EVENT_FLY_BY = 30,              // a hole flyover starts
    SITDEV_EVENT_BALL_HIT_DELAYED = 31,    // 48 frames after the hit, the ball still moving
    SITDEV_EVENT_NEW_ANIMATION = 32,       // the golfer starts a clip of group 5
    SITDEV_EVENT_SHOT_OVER = 33,           // the golfer reacts: the ball is holed or has come to rest
    SITDEV_EVENT_CUP_BEVEL = 34            // the cup's bevel is under the struck ball, even in flight, for
                                           // the first time this shot
};

// The state values the scripts test (SitDevData.aValues).
enum SitDevValue {
    SITDEV_VALUE_HOLE = 0,                 // the hole's number, from 1
    SITDEV_VALUE_BALL_DISTANCE_1 = 18,     // inches from the shot's start to the ball, or to the look-ahead
                                           // ball at that ball's own events
    SITDEV_VALUE_BALL_DISTANCE_2 = 19,     // the same: a situation tests each value once, so two
                                           // values let it test a range
    SITDEV_VALUE_GAME_MODE_BIT = 54,       // the game mode as one bit, so a test can cover several modes; 0
                                           // for a mode without one (SitDev_TranslateGameMode)
    SITDEV_VALUE_PREDICTED_HIT_CLASS = 64, // the class of what the look-ahead ball hit
    SITDEV_VALUE_COMMENTARY_ZONES = 79,    // the bits of the commentary zones the player's estimatedBall
                                           // copy is in (SitDev_GetCommentaryZones)
    SITDEV_VALUE_PGA_RANK = 94,            // the player's place in the tour event: 0 the top 3, 1 the top 10,
                                           // 2 the top 25, 3 below; 0 in other modes (SitDev_GetPGARank)
    SITDEV_VALUE_CUP_BEVEL = 95            // whether the cup's bevel has been under the struck ball this
                                           // shot (SitDev_GetCupBevelFlag)
};

// An event queued for the scripts (SitDev_QueueEvent adds them, SitDev_ProcessEventQueue runs and
// clears them).
typedef struct SitDev_EventQueueEntry {
    s32   nPlayer;              // 0x00
    u8    nEvent;               // 0x04  one of SitDevEventType
    u8    unk5[3];
} SitDev_EventQueueEntry;
LAYOUT_ASSERT(SitDev_EventQueueEntry, 0x8);

// What an action or a response does (Action.nKind, Response.nKind). One of each kind plays a frame.
enum SitDevKind {
    SITDEV_KIND_COMMENTARY = 1,            // a line of regular commentary
    SITDEV_KIND_COMMENTARY_2 = 2,          // in Action.nKind: also commentary, counted apart from the first
    SITDEV_KIND_GAMEBREAKER = 4,           // for a human player; argument 0: in flight, else scripted, with
                                           // the argument as its reason
    SITDEV_KIND_CROWD_REACTION = 7,        // while a GameBreaker holds commentary back, kept in case it fails
    SITDEV_KIND_POST_GB_COMMENTARY = 10,   // a line kept to play when a GameBreaker comes off
    SITDEV_KIND_ANNOUNCER_INTRO = 11,      // a line of the announcer introducing a player
    SITDEV_KIND_EMOTION = 12,              // the golfer's reaction to the shot
    SITDEV_KIND_PREDICTED_EMOTION = 13,    // the reaction expected while the ball is still moving
    SITDEV_NUM_KINDS = 14
};

// The most actions a situation has, and the most entries an action's list has.
#define SITDEV_MAX_ACTIONS 4
#define SITDEV_MAX_LIST    50

// How many events the queue holds in a frame.
#define SITDEV_MAX_EVENTS 10

// The scripts' state for the round (gpSitDevData).
typedef struct SitDevData {
    u16   aValues[SITDEV_NUM_VALUES];           // 0x000  set through _SetStateVecAndCondition
    u32   aSetBits[SITDEV_NUM_VALUES / 32];     // 0x0C0  bit n: aValues[n] has been set
    TStreamData* pScriptObject;                 // 0x0CC  the last 'sscr' object loaded (the first one's data
                                                //        is gpSitDevScripts); freed by SitDev_vCloseModule
    void* pOptionalBuffer;                      // 0x0D0  freed by SitDev_vCloseModule when set; nothing sets
                                                //        it
    u8*   pGroupFlags;                          // 0x0D4  a byte per situation group (nGroups): 1
                                                //        once the group has run; allocated by
                                                //        SitDev_LoadScripts, cleared by
                                                //        SitDev_ClearGroupFlags, freed by
                                                //        SitDev_vCloseModule
    u8    aKindsPlayed[SITDEV_NUM_KINDS];       // 0x0D8  per kind: one has played for this frame's
                                                //        events
    u8    unkE6[2];
    struct Response* pLastResponse;             // 0x0E8  the last SITDEV_KIND_COMMENTARY response, even
                                                //        if a GameBreaker held its line back
    SitDev_EventQueueEntry aEvents[SITDEV_MAX_EVENTS]; // 0x0EC  this frame's events, nEvents of them
    s32   nEvents;                              // 0x13C
} SitDevData;
LAYOUT_ASSERT(SitDevData, 0x140);

extern SitDevData* gpSitDevData;

// A halfword the loader rewrites (SitDev_SwapTables): on disc its two bit-fields are in the other bit
// order, so it reads the raw value and stores its low 11 bits and its top 5 bits back as fields.
typedef union SitDevBits {
    u16 uRaw;
    struct {
        u16 nUnread : 11;       // bits 15..5
        u16 nFileIndex : 5;     // bits 4..0: the script file the entry comes from
    } s;
} SitDevBits;

// A situation: an entry of the scripts' first table (SitDevHeader.pSituations), tried by
// SitDev_ProcessEventQueue. Its conditions (SitDev_ConditionsMatch): for each bit n set in
// aTestBits, in order, test k compares SitDevData.aValues[n] with aArguments[k] by aOperators[k].
typedef struct Situation {
    u8         nGroup;          // 0x00  its group, whose situations run once (its
                                //       SitDevData.pGroupFlags byte); 0: none
    u8         nEvent;          // 0x01  the queued event it waits for (SitDevEventType)
    SitDevBits source;          // 0x02  source.s.nFileIndex: its script file
    u32        aTestBits[SITDEV_NUM_VALUES / 32];   // 0x04
    u8         aOperators[8];   // 0x10  0 always true, 1 value == argument, 2 !=, 3 value >
                                //       argument, 4 value < argument, 5 a bit in common
    u16        aArguments[8];   // 0x18
    u16        aActions[SITDEV_MAX_ACTIONS];    // 0x28  SitDevHeader.pActions entries to try
                                //       (SitDev_InvokeMultipleActions), to SITDEV_LIST_END
} Situation;
LAYOUT_ASSERT(Situation, 0x30);

// An action: an entry of the scripts' second table (SitDevHeader.pActions): what a situation does.
typedef struct Action {
    u8         nKind;           // 0x00  one of SitDevKind: an action with audio IDs plays only if none
                                //       of its kind has this frame
    u8         nChance;         // 0x01  percent
    u8         unk2;
    u8         bHasAudioIDs;    // 0x03  aList holds commentary lines; else pResponses entries
    u16        aList[SITDEV_MAX_LIST];  // 0x04  drawn from without repeats; to SITDEV_LIST_END
} Action;
LAYOUT_ASSERT(Action, 0x68);

// A response: an entry of the scripts' third table (SitDevHeader.pResponses): one thing to do.
typedef struct Response {
    u8         nKind;           // 0x00  one of SitDevKind
    u8         unk1;
    SitDevBits source;          // 0x02  source.s.nFileIndex: its script file
    u32        nArgument;       // 0x04  what to do it with: a commentary line, a crowd reaction,
                                //       a GameBreaker, an emotion
} Response;
LAYOUT_ASSERT(Response, 0x8);

// The situation scripts' header (gpSitDevScripts): the data of the first 'sscr' stream object
// (SitDev_LoadScripts). In the chunk the four table pointers are offsets from the header's start;
// BindHeader makes them pointers.
typedef struct SitDevHeader {
    u32              nSituations;   // 0x00  entries at pSituations
    u32              nActions;      // 0x04  entries at pActions
    u32              nResponses;    // 0x08  entries at pResponses
    u32              nNameWords;    // 0x0C  words at pNames (four per name)
    u32              nGroups;       // 0x10  situation groups: bytes in SitDevData.pGroupFlags
    Situation*       pSituations;   // 0x14
    Action*          pActions;      // 0x18
    Response*        pResponses;    // 0x1C
    u8*              pNames;        // 0x20  16-byte names (state value 86: an animation clip's)
} SitDevHeader;
LAYOUT_ASSERT(SitDevHeader, 0x24);

extern SitDevHeader* gpSitDevScripts;  // NULL until the scripts are loaded

// What follows a commentary zone's outline, right after its last node (SitDev_GetCommentaryZones).
typedef struct TCommentaryNetworkParam {
    u32 uZoneBits;              // 0x0  the bits SITDEV_VALUE_COMMENTARY_ZONES has while a point is
                                //      inside the zone
} TCommentaryNetworkParam;

#define SITDEV_NUM_COMMENTARY_ZONES 10

extern TNetwork* gSitDevCommentaryZones[SITDEV_NUM_COMMENTARY_ZONES];  // the hole's zones
extern s32 gSitDevNumCommentaryZones;                                  // how many

// The look-ahead ball's commentary (SITDEV_EVENT_ESTIMATED_BALL_FIRST_BOUNCE): a situation for it that
// tests SITDEV_VALUE_PREDICTED_HIT_CLASS sets both flags as it runs; SitDev_InvokeMultipleActions clears
// gbSitDevPredictionPending after the run, and gbSitDevPredictionResponded too when the last action
// tried played nothing.
extern u8 gbSitDevPredictionResponded; // the last such situation's actions played something (a line,
                                       // a crowd reaction...); cleared at every shot set-up
extern u32 gSitDevPredictedHitClass;   // the class of what the look-ahead ball hit at that event
extern u8 gbSitDevPredictionPending;   // such a situation is running

// Per state value: nonzero when SitDev_CompareConditions compares it as signed. It covers values
// 0..87 only, of the SITDEV_NUM_VALUES the scripts can test.
#define SITDEV_NUM_SIGNED_FLAGS 88
extern u8 gSitDevValueIsSigned[SITDEV_NUM_SIGNED_FLAGS];

void SitDev_ClearGroupFlags(void);         // SitDevTrigger.c: clear SitDevData.pGroupFlags
extern s32 gbSitDevEmotionSet[NUM_PLAYER_SLOTS];           // per player: the scripts set the shot's emotion
extern s32 gbSitDevPredictedEmotionSet[NUM_PLAYER_SLOTS];  // per player: and its predicted emotion

// Store value in state_vec[index] and set bit index of condition_vec.
void _SetStateVecAndCondition(u16* state_vec, int index, u16 value, u32* condition_vec);

void SitDev_QueueEvent(int PlayerID, int nUnread, u8 situation);

// SitDevStateVector.c
void SitDev_SetupStateVector(int nPlayer, u8 nKind);
u8   SitDev_ConditionsMatch(Situation* pEntry, SitDevData* pData, int nPlayer);
void SitDev_SetupClubCondition(int nValue);
u8   GM_IsPuttForWin(int nPlayer);
// SitDevTrigger.c
void SitDev_InvokeMultipleActions(Situation* s, int iFileIndex, int PlayerID, u8 situation);
// SitDevMisc.c
void SitDev_ClearCupBevelFlag(void);
void SitDev_ClearEmotionStates(void);
void SitDev_ClearBallThatWasHit(void);
void SitDev_SetBallHitTime(struct Ball* pBall);
void SitDev_OnMulligan(void);
u8   SitDev_GetCupBevelFlag(void);
void SitDev_ThrowBallHitDelayedEvent(void);
u8   SitDev_PredictedEmotionAvailable(int PlayerID);
int  SitDev_NumEntries(u16* pArray, int iMaxNumEntries);
int  SitDev_NumEntriesUnused(u16* pArray, int numChoices);
u32  SitDev_ChooseRandomResponseNoRepeat(u16* responses, int numChoices, int numUnused, u32 random_num);
int  SitDev_GetPGARank(int playerID);
u16  SitDev_TranslateGameMode(int gameMode);
// SitDevFile.c
void SitDev_LoadScripts(TStreamData* pStream);  // the 'sscr' stream handler
// SitDevCommentaryZones.c
void SitDev_NetworkLoadCallback(TNetwork* netPtr);        // the loader for commentary-zone networks
u32  SitDev_GetCommentaryZones(f32* location);

void SitDev_vInitBeforeHole(void);
void SitDev_vRegisterStreamClients(void);
void SitDev_vUnregisterStreamClients(void);
void SitDev_vInitModule(void);
void SitDev_vCloseModule(void);
void SitDev_ProcessEventQueue(void);

#endif
