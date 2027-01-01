// sitdev.h: the commentary scripts ("situation development"): the loaded script tables
// (SitDevFile.c), their run-time state (SitDev.c) and what the other SitDev files share.

#ifndef SITDEV_H
#define SITDEV_H

#include "engine.h"
#include "endian.h"
#include "ball.h"

#define SITDEV_NUM_VALUES 96

// The state values the scripts test (SitDevData.aValue).
enum SitDevValue {
    SITDEV_VALUE_COMMENTARY_ZONES = 79     // the bits of the commentary zones the player's ballBefore
                                           // copy is in (SitDev_GetCommentaryZones)
};

// An event queued for the scripts (SitDev_QueueEvent adds them, SitDev_ProcessEventQueue runs and
// clears them).
typedef struct SitDevEvent {
    s32   nPlayer;              // 0x00
    u8    nEvent;               // 0x04  event.c's event number
    u8    unk5[3];
} SitDevEvent;

// The block gpSitDevData points at (gSitDevData, 0x140 bytes).
typedef struct SitDevData {
    u16   aValue[SITDEV_NUM_VALUES];            // 0x000  set through _SetStateVecAndCondition
    u32   aSetBits[SITDEV_NUM_VALUES / 32];     // 0x0C0  bit n: aValue[n] has been set
    void* pScriptObject;                        // 0x0CC  the last 'sscr' object loaded (the first one's data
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
    struct SitDevResponse* pLastResponse;       // 0x0E8  the last line played
                                                //        (SitDev_TriggerResponse kind 1)
    SitDevEvent aEvents[10];                    // 0x0EC  this frame's events, nEvents of them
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

// A situation: an entry of the scripts' first table (SitDevHeader.pSituations, 0x30 bytes), tried
// by SitDev_ProcessEventQueue. Its conditions (SitDev_ConditionsMatch): for each bit n set in
// auTests, in order, test k compares SitDevData.aValue[n] with aArg[k] by aOp[k].
typedef struct SitDevSituation {
    u8         nGroup;          // 0x00  its group, whose situations run once (its
                                //       SitDevData.pGroupFlags byte); 0: none
    u8         nEvent;          // 0x01  the queued event it waits for; 0: any
    SitDevBits source;          // 0x02  source.s.nFileIndex: its script file
    u32        auTests[SITDEV_NUM_VALUES / 32];   // 0x04
    u8         aOp[8];          // 0x10  0 always true, 1 value == argument, 2 !=, 3 value >
                                //       argument, 4 value < argument, 5 a bit in common
    u16        aArg[8];         // 0x18
    u16        aActions[4];     // 0x28  SitDevHeader.pActions entries to try
                                //       (SitDev_InvokeMultipleActions), 0xFFF0 ends
} SitDevSituation;

// An action: an entry of the scripts' second table (SitDevHeader.pActions, 0x68 bytes): what a
// situation does.
typedef struct SitDevAction {
    u8         nKind;           // 0x00  its SitDevData.abPlayed byte; kinds 1 and 2 are commentary
    u8         nChance;         // 0x01  percent
    u8         unk2;
    u8         bSound;          // 0x03  nonzero: play a sound from aList
                                //       (SitDev_InvokeCommentaryBank), else run the responses it
                                //       lists (SitDev_InvokeAction)
    u16        aList[50];       // 0x04  a deck (SitDev_NumEntries..
                                //       SitDev_ChooseRandomResponseNoRepeat); 0xFFF0 ends
} SitDevAction;

// A response: an entry of the scripts' third table (SitDevHeader.pResponses, 8 bytes): one thing to
// do.
typedef struct SitDevResponse {
    u8         nKind;           // 0x00  SitDev_TriggerResponse's switch; also its
                                //       SitDevData.abPlayed byte
    u8         unk1;
    SitDevBits source;          // 0x02  source.s.nFileIndex: its script file
    u32        nArgument;       // 0x04  what to do it with: a sound, a music number, ...
} SitDevResponse;

// The situation scripts' header (gpSitDevScripts): the data of the first 'sscr' stream object
// (SitDev_LoadScripts). SitDev_BindHeader turns the offsets at 0x14..0x20 into pointers.
typedef struct SitDevHeader {
    u32              nSituations;   // 0x00  entries at pSituations
    u32              nActions;      // 0x04  entries at pActions
    u32              nResponses;    // 0x08  entries at pResponses
    u32              nNameWords;    // 0x0C  words at pNames (four per name)
    u32              nGroups;       // 0x10  situation groups: bytes in SitDevData.pGroupFlags
    SitDevSituation* pSituations;   // 0x14
    SitDevAction*    pActions;      // 0x18  (SitDev_InvokeMultipleActions)
    SitDevResponse*  pResponses;    // 0x1C
    u8*              pNames;        // 0x20  16-byte names (state value 86: an animation clip's)
} SitDevHeader;

extern SitDevHeader* gpSitDevScripts;  // NULL until the scripts are loaded

// The byte-swap layouts of the header, a situation, an action and a response (ByteSwap_Records).
extern SwapField gSitDevHeaderSwap[9];
extern SwapField gSitDevSituationSwap[7];
extern SwapField gSitDevActionSwap[5];
extern SwapField gSitDevResponseSwap[4];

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

// Per game mode: the bit SitDev_TranslateGameMode returns for it, -1 for none.
extern s32 gSitDevGameModeBits[28];

void SitDev_ClearGroupFlags(void);         // SitDevTrigger.c: clear SitDevData.pGroupFlags
extern s32 gSitDevEmotionSet[NUM_PLAYER_SLOTS]; // per player; cleared by SitDev_ClearEmotionStates
extern s32 gSitDevPredictedEmotionSet[NUM_PLAYER_SLOTS]; // per player; for SitDev_PredictedEmotionAvailable

// Store uValue in pValues[nIndex] and set bit nIndex of pSetBits.
void _SetStateVecAndCondition(u16* pValues, int nIndex, u16 uValue, u32* pSetBits);

void SitDev_QueueEvent(int nPlayer, int a, u8 nEvent);    // event.c's handlers call it for most events

// SitDevStateVector.c
void SitDev_SetupStateVector(int nPlayer, u8 nKind);
u8   SitDev_ConditionsMatch(SitDevSituation* pEntry, SitDevData* pData, int nPlayer);
void SitDev_SetupClubCondition(int nValue);
u8   GM_IsPuttForWin(int nPlayer);
// SitDevTrigger.c
void SitDev_InvokeMultipleActions(SitDevSituation* pEntry, int nFile, int nPlayer, u8 nEvent);
// SitDevMisc.c
void SitDev_ClearCupBevelFlag(void);
void SitDev_ClearEmotionStates(void);
void SitDev_ClearBallThatWasHit(void);
void SitDev_SetBallHitTime(struct Ball* pBall);
void SitDev_OnMulligan(void);
u8   SitDev_GetCupBevelFlag(void);
void SitDev_ThrowBallHitDelayedEvent(void);
u8   SitDev_PredictedEmotionAvailable(int nPlayer);
int  SitDev_NumEntries(u16* pList, int nCount);
int  SitDev_NumEntriesUnused(u16* pList, int nCount);
u32  SitDev_ChooseRandomResponseNoRepeat(u16* pList, int nCount, int nLeft, u32 nPick);
int  SitDev_GetPGARank(int nPlayer);
u16  SitDev_TranslateGameMode(int nMode);
// SitDevFile.c
void SitDev_LoadScripts(TStreamData* pObject);  // the 'sscr' stream handler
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
