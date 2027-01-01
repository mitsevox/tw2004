// sitdev.h: the commentary scripts ("situation development"): the loaded script tables
// (SitDevFile.c), their run-time state (SitDev.c) and what the other SitDev files share.

#ifndef SITDEV_H
#define SITDEV_H

#include "engine.h"
#include "ball.h"

#define SITDEV_NUM_VALUES 96

// The entries of Situation.aActions and Action.aList.
#define SITDEV_LIST_END    0xFFF0   // no entry here: the list has ended
#define SITDEV_ENTRY_DRAWN 0x8000   // an Action.aList entry already drawn, until the whole list has been
#define SITDEV_ENTRY_MASK  0x7FFF   // the entry without that mark

// The situation events (SitDev_QueueEvent's nEvent, Situation.nEvent).
enum SitDevEventType {
    SITDEV_EVENT_BALL_HIT_DELAYED = 31,    // 48 frames after the hit, the ball still moving
    SITDEV_EVENT_CUP_BEVEL = 34            // the ball lies on the cup's bevel, first time this shot
};

// The state values the scripts test (SitDevData.aValue).
enum SitDevValue {
    SITDEV_VALUE_GAME_MODE_BIT = 54,       // SitDev_TranslateGameMode
    SITDEV_VALUE_COMMENTARY_ZONES = 79,    // the bits of the commentary zones the player's ballBefore
                                           // copy is in (SitDev_GetCommentaryZones)
    SITDEV_VALUE_PGA_RANK = 94,            // SitDev_GetPGARank
    SITDEV_VALUE_CUP_BEVEL = 95            // SitDev_GetCupBevelFlag
};

// An event queued for the scripts (SitDev_QueueEvent adds them, SitDev_ProcessEventQueue runs and
// clears them).
typedef struct SitDev_EventQueueEntry {
    s32   nPlayer;              // 0x00
    u8    nEvent;               // 0x04  event.c's event number
    u8    unk5[3];
} SitDev_EventQueueEntry;
LAYOUT_ASSERT(SitDev_EventQueueEntry, 0x8);

// The block gpSitDevData points at (gSitDevData, 0x140 bytes).
typedef struct SitDevData {
    u16   aValue[SITDEV_NUM_VALUES];            // 0x000  set through _SetStateVecAndCondition
    u32   aSetBits[SITDEV_NUM_VALUES / 32];     // 0x0C0  bit n: aValue[n] has been set
    TStreamData* pScriptObject;                 // 0x0CC  the last 'sscr' object loaded (the first one's data
                                                //        is gpSitDevScripts); freed by SitDev_vCloseModule
    void* pOptionalBuffer;                      // 0x0D0  freed by SitDev_vCloseModule when set; nothing sets
                                                //        it
    u8*   pGroupFlags;                          // 0x0D4  a byte per situation group (nGroups): 1
                                                //        once the group has run; allocated by
                                                //        SitDev_LoadScripts, cleared by
                                                //        SitDev_ClearGroupFlags, freed by
                                                //        SitDev_vCloseModule
    u8    abPlayed[14];                         // 0x0D8  per kind of action: one has played already
    u8    unkE6[2];
    struct Response* pLastResponse;             // 0x0E8  the last line played
                                                //        (SitDev_TriggerResponse kind 1)
    SitDev_EventQueueEntry aEvents[10];         // 0x0EC  this frame's events, nEvents of them
    s32   nEvents;                              // 0x13C  cleared with the block by SitDev_vInitModule
} SitDevData;
LAYOUT_ASSERT(SitDevData, 0x140);

extern SitDevData  gSitDevData;
extern SitDevData* gpSitDevData;    // points at gSitDevData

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
// aTestBits, in order, test k compares SitDevData.aValue[n] with aArguments[k] by aOperators[k].
typedef struct Situation {
    u8         nGroup;          // 0x00  its group, whose situations run once (its
                                //       SitDevData.pGroupFlags byte); 0: none
    u8         nEvent;          // 0x01  the queued event it waits for; 0: any
    SitDevBits source;          // 0x02  source.s.nFileIndex: its script file
    u32        aTestBits[SITDEV_NUM_VALUES / 32];   // 0x04
    u8         aOperators[8];   // 0x10  0 always true, 1 value == argument, 2 !=, 3 value >
                                //       argument, 4 value < argument, 5 a bit in common
    u16        aArguments[8];   // 0x18
    u16        aActions[4];     // 0x28  SitDevHeader.pActions entries to try
                                //       (SitDev_InvokeMultipleActions), to SITDEV_LIST_END
} Situation;
LAYOUT_ASSERT(Situation, 0x30);

// An action: an entry of the scripts' second table (SitDevHeader.pActions): what a situation does.
typedef struct Action {
    u8         nKind;           // 0x00  its SitDevData.abPlayed byte; kinds 1 and 2 are commentary
    u8         nChance;         // 0x01  percent
    u8         unk2;
    u8         bSound;          // 0x03  nonzero: play a sound from aList
                                //       (SitDev_InvokeCommentaryBank), else run the responses it
                                //       lists (SitDev_InvokeAction)
    u16        aList[50];       // 0x04  drawn from without repeats; to SITDEV_LIST_END
} Action;
LAYOUT_ASSERT(Action, 0x68);

// A response: an entry of the scripts' third table (SitDevHeader.pResponses): one thing to do.
typedef struct Response {
    u8         nKind;           // 0x00  SitDev_TriggerResponse's switch; also its
                                //       SitDevData.abPlayed byte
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

// The look-ahead ball's commentary (situation event 29, its first bounce; SitDev.c): a situation
// for it that tests value 64 sets both flags as it runs; SitDev_InvokeMultipleActions clears
// gSitDevPredictionPending after the run, and gSitDevPredictionVoiced too when nothing played.
extern u8 gSitDevPredictionVoiced;     // a line about where the look-ahead ball lands played
extern u32 gSitDevPredictedHitClass;   // the class of what the look-ahead ball hit (state value 64,
                                       // SitDevStateVector.c)
extern u8 gSitDevPredictionPending;    // such a situation is running

// Per state value: nonzero when SitDev_CompareConditions compares it as signed. It covers values
// 0..87 only, of the SITDEV_NUM_VALUES the scripts can test.
#define SITDEV_NUM_SIGNED_FLAGS 88
extern u8 gSitDevValueIsSigned[SITDEV_NUM_SIGNED_FLAGS];

void SitDev_ClearGroupFlags(void);         // SitDevTrigger.c: clear SitDevData.pGroupFlags
extern s32 gbSitDevEmotionSet[5];           // per player: the scripts set the shot's emotion
extern s32 gbSitDevPredictedEmotionSet[5];  // per player: the scripts set its predicted emotion

// Store uValue in pValues[nIndex] and set bit nIndex of pSetBits.
void _SetStateVecAndCondition(u16* pValues, int nIndex, u16 uValue, u32* pSetBits);

void SitDev_QueueEvent(int nPlayer, int a, u8 nEvent);    // event.c's handlers call it for most events

// SitDevStateVector.c
void SitDev_SetupStateVector(int nPlayer, u8 nKind);
u8   SitDev_ConditionsMatch(Situation* pEntry, SitDevData* pData, int nPlayer);
void SitDev_SetupClubCondition(int nValue);
u8   GM_IsPuttForWin(int nPlayer);
// SitDevTrigger.c
void SitDev_InvokeMultipleActions(Situation* pEntry, int nFile, int nPlayer, u8 nEvent);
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
