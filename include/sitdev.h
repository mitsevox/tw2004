// sitdev.h: the commentary scripts ("situation development"): the loaded script tables
// (SitDevFile.c), their run-time state (SitDev.c) and what the other SitDev files share.

#ifndef SITDEV_H
#define SITDEV_H

#include "engine.h"
#include "ball.h"

#define SITDEV_NUM_VALUES 96
#define SITDEV_NUM_VALUE_WORDS (SITDEV_NUM_VALUES / 32)     // the words of a bit per value
#define SITDEV_NAME_SIZE 16             // the bytes of a name at SitDevHeader.pNames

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
    SITDEV_EVENT_NEW_ANIMATION = 32,       // the golfer starts an IGSKA_REACTION clip
    SITDEV_EVENT_SHOT_OVER = 33,           // the golfer reacts: the ball is holed or has come to rest
    SITDEV_EVENT_CUP_BEVEL = 34            // the cup's bevel is under the struck ball, even in flight, for
                                           // the first time this shot
};

// The state values the scripts test (SitDevData.aValues), filled in by SitDev_SetupStateVector. A surface
// class is a SurfaceClass_t; with no surface it is 0xFFFF, or SURFCLASS_NONE_e for the two hit classes.
// The look-ahead ball is Player.estimatedBall; before a shot and once it is over that is a copy of the ball.
// With the mulligan rule on, no shot statistics are kept (GM_RecordIndividualShotStats,
// GM_RecordBonusShotStats): _LONGEST_FAIRWAY_RUN, _LONGEST_GREEN_RUN, _FAIRWAYS_HIT to _WATER_THIS_HOLE and
// _HOLED_4_FOOT_PUTT to _DROVE_GREEN stay 0.
enum SitDevValue {
    SITDEV_VALUE_HOLE = 0,                 // the hole's number, from 1
    SITDEV_VALUE_GAME_MODE = 1,            // a GM_ModeType_t
    SITDEV_VALUE_START_CLASS = 2,          // the surface class the shot starts on
    SITDEV_VALUE_START_PIN_DISTANCE_1 = 3,  // inches from the shot's start to the pin
                                            // (Player.distanceToPin)
    SITDEV_VALUE_START_PIN_DISTANCE_2 = 4,  // the same
    SITDEV_VALUE_CLUB = 5,                 // Player.club
    SITDEV_VALUE_ANIM_SLOT = 6,            // the golfer's animation slot, an AnimSlot: male or female
    SITDEV_VALUE_PAR = 7,                  // the hole's par
    SITDEV_VALUE_STROKES = 8,              // the strokes taken on the hole
    SITDEV_VALUE_PUTTS = 9,                // the putts taken on the hole
    SITDEV_VALUE_SHOT_TYPE = 10,           // a SHOT_TYPE_* (physics.h)
    SITDEV_VALUE_WEATHER_OPTION = 11,      // a WEATHER_OPTION_*
    SITDEV_VALUE_WIND_SPEED = 12,          // in mph
    SITDEV_VALUE_HUMAN_PLAYER = 13,        // whether the player is human
    SITDEV_VALUE_LAST_ROUND_SCORE = 14,    // Player.roundscore of a tour event's round before; 0 in the
                                           // first round and outside the tour. Nothing stores a score
                                           // there, so always 0
    SITDEV_VALUE_TARGET_CLASS = 15,        // the surface class under the aim point
    SITDEV_VALUE_TARGET_HEIGHT = 16,       // inches the aim point is above the shot's start, negative below
    SITDEV_VALUE_BREAK_ANGLE_1 = 17,       // the putt's break in degrees (GameAnalysis_GetPuttBreakAngle)
    SITDEV_VALUE_BALL_DISTANCE_1 = 18,     // inches from the shot's start to the ball, or to the look-ahead
                                           // ball at that ball's own events
    SITDEV_VALUE_BALL_DISTANCE_2 = 19,     // the same: a situation tests each value once, so two values let
                                           // it test a range
    SITDEV_VALUE_PIN_DISTANCE_1 = 20,      // inches from the ball to the pin
    SITDEV_VALUE_PIN_DISTANCE_2 = 21,      // the same
    SITDEV_VALUE_BALL_CLASS = 22,          // the surface class the ball is on or over
    SITDEV_VALUE_HOOK_SLICE = 23,          // the stick's sideways angle at the top of the backswing, in
                                           // percent of a quarter turn (SW_vGetHookSlice)
    SITDEV_VALUE_MISHIT_ANGLE = 24,        // the size of the swing's miss, in percent of a half turn
    SITDEV_VALUE_CLOSEST_TO_PIN = 25,      // inches: the closest the ball has come to the pin this shot
    SITDEV_VALUE_PREDICTED_PIN_DISTANCE = 26,  // inches from the look-ahead ball to the pin
    SITDEV_VALUE_PREDICTED_CLASS = 27,     // the surface class the look-ahead ball is on or over
    SITDEV_VALUE_NUM_HOLES = 28,           // the holes the round plays
    SITDEV_VALUE_PLAYOFF = 29,             // whether this is a playoff
    SITDEV_VALUE_COURSE = 30,              // the course
    SITDEV_VALUE_LAST_HOLE_TIED = 31,      // whether nobody took points or skins on the last hole played
                                           // (GameAnalysis_LastHoleWasTied)
    SITDEV_VALUE_WEATHER_CHANGE = 32,      // a SitDevWeatherChange
    SITDEV_VALUE_BIRDIE_STREAK = 33,       // the holes in a row, up to the last one, at birdie or better
    SITDEV_VALUE_EAGLE_STREAK = 34,        // the same at eagle or better
    SITDEV_VALUE_LONGEST_FAIRWAY_RUN = 35,  // the round's longest run of fairways hit
    SITDEV_VALUE_LONGEST_GREEN_RUN = 36,   // the round's longest run of greens in regulation
    SITDEV_VALUE_ROUND_PAR_SCORE = 37,     // the score to par for the round, before this hole
    SITDEV_VALUE_LEAD = 38,                // the player's lead (GameState.pfnGetCurrentLead)
    SITDEV_VALUE_BIRDIES = 39,             // the round's holes at birdie or better, before this one
    SITDEV_VALUE_EAGLES = 40,              // the same at eagle or better
    SITDEV_VALUE_FAIRWAYS_HIT = 41,        // the round's fairways hit
    SITDEV_VALUE_GREENS_HIT = 42,          // the round's greens in regulation
    SITDEV_VALUE_BUNKER_THIS_HOLE = 43,    // whether a shot on the hole has touched a bunker
    SITDEV_VALUE_WATER_THIS_HOLE = 44,     // the same for water
    SITDEV_VALUE_OPPONENT_GOLFER = 45,     // the other player's golfer; set only with two players
    SITDEV_VALUE_RECORDS_IN_REACH = 46,    // the course records this shot keeps in reach, as bits
                                           // (GameAnalysis_IsShotForRecord)
    SITDEV_VALUE_TROPHY_BALLS_IN_REACH = 47,  // the trophy balls this shot could earn, as bits
                                              // (GameAnalysis_IsShotForTrophyBall); only ids 0 to 15 fit
    SITDEV_VALUE_POTENTIAL_HOLE_RESULT = 48,  // how the hole ends if this ball drops, a GM_HoleResult_t
    SITDEV_VALUE_PUTT_FOR_WIN = 49,        // whether holing this ball wins
    SITDEV_VALUE_POTENTIAL_LEAD = 50,      // the player's lead if this ball drops
    SITDEV_VALUE_PREDICTED_TROPHY_BALL = 51,  // whether the look-ahead ball would earn one
    SITDEV_VALUE_PREDICTED_RECORD = 52,    // whether the look-ahead ball would set a record
    SITDEV_VALUE_POTENTIAL_HOLE_PAR_SCORE = 53,  // the score to par for the hole if the next stroke drops;
                                                 // at SITDEV_EVENT_SHOT_OVER, with the strokes taken
    SITDEV_VALUE_GAME_MODE_BIT = 54,       // the game mode as one bit, so a test can cover several modes; 0
                                           // for a mode without one (SitDev_TranslateGameMode)
    SITDEV_VALUE_EVENT_PAR_SCORE = 55,     // the score to par shown for the player
                                           // (GM_GetGolferRelativeCumulativeScore)
    SITDEV_VALUE_POTENTIAL_ROUND_PAR_SCORE = 56,  // the score to par for the round if the next stroke
                                                  // drops; 0 unless the round is scored by strokes
    SITDEV_VALUE_BREAK_ANGLE_2 = 57,       // the same as SITDEV_VALUE_BREAK_ANGLE_1
    SITDEV_VALUE_LIE_PERCENT_1 = 58,       // the share of its launch speed a shot keeps from the lie it
                                           // starts on, in percent
    SITDEV_VALUE_LIE_PERCENT_2 = 59,       // the same
    SITDEV_VALUE_FIRST_HOLE = 60,          // whether this is the round's first hole
    SITDEV_VALUE_GOLFER = 61,              // the player's golfer (gSession.nGolfer)
    SITDEV_VALUE_ROUND = 62,               // the tour event's round, from 1
    SITDEV_VALUE_HIT_CLASS = 63,           // the class of what the ball last hit
    SITDEV_VALUE_PREDICTED_HIT_CLASS = 64,  // the class of what the look-ahead ball hit
    SITDEV_VALUE_PIN_SET = 65,             // the hole's pin position, 0 to 3
    SITDEV_VALUE_WIND_DIRECTION = 66,      // which way the wind blows, seen along the
                                           // player's aim, a SitDev_WindDirections_t
    SITDEV_VALUE_SIDEHILL_ANGLE = 67,      // the slope across the player's aim in degrees, positive when
                                           // it rises to the right (GameAnalysis_GetSidehillLie)
    // The player's attributes, modifiers included (PLR_GetStat).
    SITDEV_VALUE_ATTR_POWER = 68,
    SITDEV_VALUE_ATTR_POWER_BOOST = 69,
    SITDEV_VALUE_ATTR_BALL_STRIKING = 70,
    SITDEV_VALUE_ATTR_DRIVING_ACCURACY = 71,
    SITDEV_VALUE_ATTR_APPROACH = 72,
    SITDEV_VALUE_ATTR_PUTTING = 73,
    SITDEV_VALUE_ATTR_RECOVERY = 74,
    SITDEV_VALUE_POWER_BOOST = 75,         // the swing's power boost, 0 to 8
    SITDEV_VALUE_SPIN_BOOST = 76,          // how much spin was asked for, 0 to 20
    SITDEV_VALUE_ATTR_SPIN = 77,           // these two belong with the attributes from 68 on
    SITDEV_VALUE_ATTR_LUCK = 78,
    SITDEV_VALUE_COMMENTARY_ZONES = 79,    // the bits of the commentary zones the player's estimatedBall copy
                                           // is in (SitDev_GetCommentaryZones)
    SITDEV_VALUE_HOLED_4_FOOT_PUTT = 80,   // whether the player has holed a putt of 4 feet or more this
                                           // round
    SITDEV_VALUE_WATER_THIS_ROUND = 81,    // nonzero once the player has hit water this round
    SITDEV_VALUE_DROVE_GREEN = 82,         // whether the player has driven the green of a par 4 or longer
                                           // this round
    SITDEV_VALUE_TOUR_EVENT = 83,          // profile 0's current tour event, from 1, in every mode; 0 once
                                           // the season is over
    SITDEV_VALUE_CREATED_GOLFER = 84,      // whether the player's golfer is a created one
    SITDEV_VALUE_ALWAYS_0 = 85,            // always 0
    SITDEV_VALUE_LAST_CLIP = 86,           // never stored: its test compares the golfer's last animation
                                           // clip with a name (SitDev_ConditionsMatch)
    SITDEV_VALUE_PREDICTION_MISSED = 87,   // whether the commentary on the look-ahead ball played something
                                           // and SITDEV_VALUE_BALL_CLASS is not the class that ball hit
    SITDEV_VALUE_FAIRWAY_SPEED = 88,       // a FAIRWAY_SPEEDS_e
    SITDEV_VALUE_GREEN_SPEED = 89,         // a GREEN_SPEEDS_e
    SITDEV_VALUE_ROUGH_LENGTH = 90,        // a ROUGH_LENGTHS_e
    SITDEV_VALUE_TEE_SET = 91,             // the player's tee set
    SITDEV_VALUE_WIND_OPTION = 92,         // a WIND_e
    SITDEV_VALUE_CLUB_LOST = 93,           // Battle: the club the player lost after the hole just finished,
                                           // CLUB_MAX_e for none
    SITDEV_VALUE_PGA_RANK = 94,            // the player's place in the tour event: 0 the top 3, 1 the top
                                           // 10, 2 the top 25, 3 below; 0 in other modes
                                           // (SitDev_GetPGARank)
    SITDEV_VALUE_CUP_BEVEL = 95            // whether the cup's bevel has been under the struck ball this
                                           // shot (SitDev_GetCupBevelFlag)
};

// SITDEV_VALUE_WIND_DIRECTION: which way the wind blows, seen along the player's aim.
typedef enum SitDev_WindDirections_t {
    SITDEV_WIND_LIGHT = 0,          // too light to matter
    SITDEV_WIND_AGAINST_AIM = 1,
    SITDEV_WIND_WITH_AIM = 2,
    SITDEV_WIND_TO_LEFT = 3,
    SITDEV_WIND_TO_RIGHT = 4
} SitDev_WindDirections_t;

// SITDEV_VALUE_WEATHER_CHANGE: how the rain changed from the last hole.
enum SitDevWeatherChange {
    SITDEV_WEATHER_DRY = 0,
    SITDEV_WEATHER_RAIN_BEGAN = 1,
    SITDEV_WEATHER_RAIN_GOES_ON = 2,
    SITDEV_WEATHER_RAIN_ENDED = 3
};

// How a condition compares a state value with its argument (Situation.aOperators).
enum SitDevOperator {
    SITDEV_OP_ALWAYS = 0,                  // true whatever the value
    SITDEV_OP_EQUAL = 1,
    SITDEV_OP_NOT_EQUAL = 2,
    SITDEV_OP_GREATER = 3,                 // the value is greater than the argument
    SITDEV_OP_LESS = 4,
    SITDEV_OP_ANY_BIT = 5                  // they have a bit in common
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
    u32   aUnreadSetBits[SITDEV_NUM_VALUE_WORDS]; // 0x0C0  bit n: aValues[n] set since
                                                //        SitDev_SetupStateVector last ran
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
    u32        aTestBits[SITDEV_NUM_VALUE_WORDS];   // 0x04
    u8         aOperators[8];   // 0x10  each one of SitDevOperator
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
    u8*              pNames;        // 0x20  the names SITDEV_VALUE_LAST_CLIP is tested against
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
void SitDev_SetupStateVector(int playerID, u8 situation);
u8   SitDev_ConditionsMatch(Situation* s, SitDevData* pData, int playerID);
void SitDev_SetupClubCondition(int club_id);
u8   GM_IsPuttForWin(int PlayerID);
// SitDevTrigger.c
void SitDev_InvokeMultipleActions(Situation* s, int iFileIndex, int PlayerID, u8 situation);
// SitDevMisc.c
void SitDev_ClearCupBevelFlag(void);
void SitDev_ClearEmotionStates(void);
void SitDev_ClearBallThatWasHit(void);
void SitDev_SetBallHitTime(struct PhysicsBall_t* pBall);
void SitDev_OnMulligan(void);
u8   SitDev_GetCupBevelFlag(void);
void SitDev_ThrowBallHitDelayedEvent(void);
u8   SitDev_PredictedEmotionAvailable(int PlayerID);
int  SitDev_NumEntries(u16* pArray, int iMaxNumEntries);
int  SitDev_NumEntriesUnused(u16* pArray, int numChoices);
u16  SitDev_ChooseRandomResponseNoRepeat(u16* responses, int numChoices, int numUnused, u32 random_num);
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
