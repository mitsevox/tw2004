#ifndef CORE_EASB_H
#define CORE_EASB_H

// The EA Sports Bio library ("EASB"): EA's cross-game player profile on the memory card. The game
// side is EASportsBio.c.

#include "game_types.h"
#include "Common/TagFile.h"

#define EASB_FILE_NAME "EASB"       // the Bio's file on the memory card

// Every library call returns one of these.
typedef enum EASBErrorE {
    EASB_ERROR_NONE = 0,
    EASB_ERROR_NOFILE = 1,
    EASB_ERROR_NODEVICE = 2,
    EASB_ERROR_NULL_PARAMETERS = 3,
    EASB_ERROR_INVALID_PARAMETERS = 4,
    EASB_ERROR_CALLBACK_NOT_SET = 5,
    EASB_ERROR_STRING_TOO_LARGE = 6,
    EASB_ERROR_STRING_TOO_SMALL = 7,
    EASB_ERROR_OUT_OF_MEMORY = 8,
    EASB_ERROR_NOT_ENOUGH_SPACE = 9,
    EASB_ERROR_HEADER_NOT_LOADED = 10,
    EASB_ERROR_PRODUCT_NOT_LOADED = 11,
    EASB_ERROR_PRODUCT_ALREADY_LOADED = 12,
    EASB_ERROR_IMAGE_NOT_LOADED = 13,
    EASB_ERROR_IMAGE_ALREADY_LOADED = 14,
    EASB_ERROR_INITIALIZED = 15,
    EASB_ERROR_NOT_INITIALIZED = 16,
    EASB_ERROR_CANNOT_REOPEN = 17,
    EASB_ERROR_WRONG_FILE = 18,
    EASB_ERROR_FILE_OPEN = 19,
    EASB_ERROR_FILE_EXISTS = 20,
    EASB_ERROR_FILE_CORRUPT = 21,
    EASB_ERROR_SECTION_CORRUPT = 22,
    EASB_ERROR_INVALID_LEVEL = 23,
    EASB_ERROR_INVALID_HEADER = 24,
    EASB_ERROR_INVALID_PRODUCT = 25,
    EASB_ERROR_INVALID_ACCOMPLISHMENT = 26,
    EASB_ERROR_INVALID_LANGUAGE = 27,
    EASB_ERROR_INVALID_ICON = 28,
    EASB_ERROR_INVALID_IMAGE = 29,
    EASB_ERROR_PROCESS_IN_PROGRESS = 30,
    EASB_ERROR_NO_PROCESS_IN_PROGRESS = 31,
    EASB_ERROR_IMAGE_NOT_SUPPORTED = 32,
    EASB_ERROR_INTERNAL = 33,
    EASB_ERROR_UNKNOWN = 34
} EASBErrorE;

// Where a memory-card operation the library runs in steps has got to.
typedef enum EASBProcessE {
    EASB_PROCESS_NONE = 0,
    EASB_PROCESS_CONTINUE = 1,
    EASB_PROCESS_COMPLETE = 2
} EASBProcessE;

// How this game's place among the Bio's records was picked (EASBStorage.nSlotKind).
typedef enum EASBSlotKind {
    EASB_SLOT_NONE = 0,             // not picked
    EASB_SLOT_OLDEST = 1,           // the record saved longest ago: it makes way for this game's
    EASB_SLOT_EMPTY = 2,            // a free one
    EASB_SLOT_OWN = 3               // this game already had it
} EASBSlotKind;

// What a call needs from the memory-card session (the argument of EASB_CheckState).
#define EASB_NEED_FILE 0        // the Bio file must be open
#define EASB_NEED_NO_FILE 1     // no file may be open
#define EASB_NEED_ANY 2         // either

#define EASB_IMAGE_HEADER_SIZE 0x36     // a BMP's file and info headers
#define EASB_IMAGE_NUM_COLORS 256

// A game's picture in the Bio: a Windows BMP.
typedef struct EASBImage_t {
    u8 aBitMapFileHeader[EASB_IMAGE_HEADER_SIZE];   // 0x0000
    u8 aColorTable[EASB_IMAGE_NUM_COLORS * 4];  // 0x0036: blue, green, red and an unused byte for each
    u8 aData[0x4000];               // 0x0436: 128x128 pixels, 8 bits each
} EASBImage_t;

// The text sizes of the records, in characters with the end: a name must be shorter.
#define EASB_PRODUCT_NAME_SIZE 0x24
#define EASB_GAMES_PLAYED_TYPE_SIZE 0x14
#define EASB_ACCOMPLISHMENT_NAME_SIZE 0x40

// Times the library accepts, in seconds since 1970 (TibExt.c's clock).
#define EASB_TIME_FIRST 0x3E122F80  // 2003-01-01 00:00:00
#define EASB_TIME_LAST 0x63B0CD00   // 2023-01-01 00:00:00

// One accomplishment in a product record (EASBProduct.aAccomplishments). EASB_CheckAccomplishment checks it.
typedef struct EASBAccomplishment {
    u16 szName[EASB_ACCOMPLISHMENT_NAME_SIZE];  // 0x00: wide text
    u32 nTime;                      // 0x80: when it was set, within 2003-2023
    u16 uLanguage;                  // 0x84: the language of szName
    u8 nImportance;                 // 0x86: 1 to EASB_MAX_IMPORTANCE
    u8 bValid;                      // 0x87
} EASBAccomplishment;               // size 0x88
LAYOUT_ASSERT(EASBAccomplishment, 0x88);

#define EASB_MAX_IMPORTANCE 250
#define EASB_MAX_ACCOMPLISHMENTS 32 // per product record; a full one keeps the most important and the latest
#define EASB_NUM_TOP_ACCOMPLISHMENTS 5
#define EASB_NUM_RECENT_ACCOMPLISHMENTS (EASB_MAX_ACCOMPLISHMENTS - EASB_NUM_TOP_ACCOMPLISHMENTS)

// The order a game's accomplishments are listed in.
typedef enum EASBSortAccomplishmentE {
    EASB_SORT_BY_IMPORTANCE = 0,    // then by time
    EASB_SORT_BY_TIME = 1           // the latest first
} EASBSortAccomplishmentE;

// The Bio's totals over every game that has joined it, those whose record has made way for another's included
// (EASBState.totals, EASBStorage.totals).
typedef struct EASBTotals {
    u32 nGamePlaySeconds;           // 0x00: EASBProduct.nGamePlaySeconds
    u32 nOtherSeconds;              // 0x04: EASBProduct.nOtherSeconds
    u32 nGamesPlayed;               // 0x08: EASBProduct.nGamesPlayed, never below nGamesWon
    u32 nGamesWon;                  // 0x0C: EASBProduct.nGamesWon
    u8 nProducts;                   // 0x10: times a game has joined the Bio; one that lost its slot
                                    //       since stays counted
} EASBTotals;                       // size 0x14
LAYOUT_ASSERT(EASBTotals, 0x14);

#define EASB_MAX_TOTAL_PRODUCTS 250 // where EASBTotals.nProducts stops counting

// This game's product record, as stored in the Bio file. Times are seconds since 1970
// (TibExt.c's clock).
typedef struct EASBProduct {
    char szName[EASB_PRODUCT_NAME_SIZE];                // 0x0000: EASBInitParams_t.szProductName
    u16 szGamesPlayedType[EASB_GAMES_PLAYED_TYPE_SIZE]; // 0x0024: EASBInitParams_t.szGamesPlayedType
    u32 nTime;                      // 0x004C: last update, kept within 2003-2023 by EASB_ClampTime
    u32 nGamePlaySeconds;           // 0x0050: play time with EASBState.bInGamePlay set
    u32 nOtherSeconds;              // 0x0054: play time with it clear (menus, pauses)
    u32 nGamesPlayed;               // 0x0058: never below nGamesWon in a valid record
    u32 nGamesWon;                  // 0x005C
    EASBAccomplishment aAccomplishments[EASB_MAX_ACCOMPLISHMENTS];  // 0x0060
    u16 nStartLevel;                // 0x1160: the Bio's level when this game took its slot; 1 at first
    u16 nNextUnlockLevel;           // 0x1162: the next level that unlocks something here, counted as
                                    //         EASB_GetGameLevel does
    u16 uGamesPlayedTypeLanguage;   // 0x1164: EASBInitParams_t.uGamesPlayedTypeLanguage
    u8 bValid;                      // 0x1166
    u8 nImageSlot;                  // 0x1167: which of EASBState.pImageBuffer's pictures is its own
} EASBProduct;                      // size 0x1168
LAYOUT_ASSERT(EASBProduct, 0x1168);

#define EASB_MAX_LEVEL 1250         // one more as a next unlock level: nothing left to unlock
#define EASB_MAX_JOIN_LEVEL 5       // the highest level a Bio counts as in a game that joins it

// Which product record a call means (the u8 the per-game calls take): the Bio file holds
// EASB_MAX_PRODUCTS games' records, loaded into EASBState.pProductBuffer.
#define EASB_MAX_PRODUCTS 25
#define EASB_PRODUCT_OURS 26        // this game's own record (EASBState.product)
#define EASB_PRODUCT_NONE 27        // no record (EASBState.nProductSlot when this game has no slot)

// A game's picture as the Bio file keeps it (EASBState.pImageBuffer; EASBProduct.nImageSlot picks one).
typedef struct EASBImageSlot {
    u8 aColorTable[EASB_IMAGE_NUM_COLORS * 4];  // 0x0000: EASBImage_t.aColorTable
    u8 aData[0x4000];               // 0x0400: EASBImage_t.aData
    u8 bLoaded;                     // 0x4400
} EASBImageSlot;                    // size 0x4401
LAYOUT_ASSERT(EASBImageSlot, 0x4401);

// The library's state, allocated when it starts (gpEASBState).
typedef struct EASBState {
    u32 uHeapID;                    // 0x0000: EASBInitParams_t.uHeapID, passed to TibExt.c's allocator
    char szProductName[EASB_PRODUCT_NAME_SIZE];                 // 0x0004: EASBInitParams_t.szProductName
    u16 szGamesPlayedType[EASB_GAMES_PLAYED_TYPE_SIZE];         // 0x0028: EASBInitParams_t.szGamesPlayedType
    u16 uGamesPlayedTypeLanguage;   // 0x0050: EASBInitParams_t.uGamesPlayedTypeLanguage
    u8 unk52[2];
    EASBTotals totals;             // 0x0054: the Bio's totals, raised with the product's
    EASBProduct product;            // 0x0068: this game's record
    u8 nProductSlot;                // 0x11D0: this game's slot in pProductBuffer, or EASB_PRODUCT_NONE
    u8 unk11D1[3];
    EASBProduct* pProductBuffer;    // 0x11D4: EASB_MAX_PRODUCTS records, from the heap
    EASBImageSlot* pImageBuffer;    // 0x11D8: a picture per product record: always NULL
    u32 nLastTime;                  // 0x11DC: when play time was last added up
    u8 bInGamePlay;                 // 0x11E0: a game is being played: its time is counted apart
    u8 unk11E1[3];
    EASBImage_t* pImage;            // 0x11E4: the game's own picture: always NULL
} EASBState;

#define EASB_PRODUCT_BUFFER_SIZE (EASB_MAX_PRODUCTS * sizeof(EASBProduct))     // 0x1B328

#define EASB_ICON_SIZE SFIO_HEADER_SIZE     // the save's comment and icon block

// What the game passes to EASB_Init to start the library.
typedef struct EASBInitParams_t {
    char* szProductName;            // 0x00: this game's name in the Bio
    u16* szGamesPlayedType;         // 0x04: what the Bio counts this game's games in (wide text)
    SFIOCallbacksT* pCallbacks;     // 0x08: the memory-card callbacks (SharedFileIOCallbacks.c)
    u32 uHeapID;                    // 0x0C
    u16 uGamesPlayedTypeLanguage;   // 0x10: the language of szGamesPlayedType, two letters
} EASBInitParams_t;
LAYOUT_ASSERT(EASBInitParams_t, 0x14);

extern EASBState* gpEASBState;

// A time in seconds since 1970-01-01.
typedef u32 EASTimeT;

// TibExt.c: the library's memory and clock. The heap id is not used: memory comes from the game's current
// heap (Circular_GetCurrentMemType).
void* TibExtMemAlloc(u32 uID, u32 uSize, u32 uAlign);
void TibExtMemFree(u32 uID, void* pMem, u32 uSize, u32 uAlign);
EASTimeT TibExtCurrentTimeGet(void);        // the console's clock

// SharedFileIOCallbacks.c: the memory-card callbacks.
#define SFIO_FILENAME_SIZE 64       // a file name on the card, with room to spare

// The callbacks handed to the shared file library, and what the last one left for it.
typedef struct SFIOCardState {
    SFIOCallbacksT callbacks;       // 0x00: SFIO_spGetCallbacks fills these in
    s32 nError;                     // 0x44: the last operation's SFIOErrorE
    s32 nResult;                    // 0x48: the last result set (a size, a count, a file number)
    char szFilename[SFIO_FILENAME_SIZE];    // 0x4C: the save file SFIO_vFindCallback found
    u8 unk8C[4];
} SFIOCardState;
LAYOUT_ASSERT(SFIOCardState, 0x90);

#define SFIO_NUM_CARD_ERRORS 46

extern SFIOCardState gSFIOCard;
extern SFIOCardState* gpSFIOCard;
extern s32 gSFIOCardErrorMap[SFIO_NUM_CARD_ERRORS]; // the SFIOErrorE for each memory-card error, by -error

SFIOCallbacksT* SFIO_spGetCallbacks(void);  // fills in and returns the callbacks

// A storage operation's arguments, kept in EASBStorage.args while its steps run (EASB_StartOperation).
typedef struct EASBStorageArgs {
    char* szName;                   // 0x00: the name this game's record has
    EASBTotals* pTotals;            // 0x04
    EASBProduct* pProduct;          // 0x08: one record, or EASB_StartLoadProducts's EASB_MAX_PRODUCTS
    EASBImageSlot* pImageSlots;     // 0x0C: EASB_MAX_PRODUCTS pictures (EASB_RunReadImagesStep)
    EASBImage_t* pImage;            // 0x10
    void* pHeader;                  // 0x14: the save's comment and icon block (EASB_SetSystemData)
    SFIODeviceE eDevice;            // 0x18: where to create the file
} EASBStorageArgs;                  // size 0x1C

#define EASB_MAX_STEPS 8            // the most steps an operation can list, its EASB_STEP_END included

// One of the storage operations (gEASBStorageOps, by operation number): whether it starts the
// tag-file library first and shuts it down after, and its steps in order.
typedef struct EASBStorageOp {
    s32 nOperation;                 // 0x00: its own number
    u8 bStartTagFile;               // 0x04: EASB_StartOperation starts the library (EASB_StartTagFile)
    u8 bStopTagFile;                // 0x05: EASB_FinishOperation shuts it down (EASB_StopTagFile)
    u8 unk6[2];
    s32 aSteps[EASB_MAX_STEPS];     // 0x08: EASB_STEP_*; EASB_STEP_END ends the list
} EASBStorageOp;                    // size 0x28

enum {
    EASB_OPERATION_CREATE = 0,
    EASB_OPERATION_DELETE = 1,
    EASB_OPERATION_REPAIR = 2,      // open, rewrite the corrupt records, close; never started
    EASB_OPERATION_REOPEN_REPAIR = 3,   // reopen, rewrite only the corrupt PROD records, close; never started
    EASB_OPERATION_OPEN = 4,        // the first time: also picks this game's record
    EASB_OPERATION_REOPEN = 5,
    EASB_OPERATION_CLOSE = 6,
    EASB_OPERATION_SAVE = 7,
    EASB_OPERATION_LOAD_PRODUCTS = 8,
    EASB_OPERATION_LOAD_IMAGES = 9, // never started
    EASB_OPERATION_ERROR = 10,      // clean-up after a failed operation (EASB_ProcessFailedStep)
    EASB_OPERATION_NONE = 11        // EASBStorage.nOperation when nothing runs
};

// The steps the storage operations are made of (EASBStorageOp.aSteps), on the Bio file unless they say
// otherwise.
enum {
    EASB_STEP_OPEN = 0,
    EASB_STEP_REOPEN = 1,
    EASB_STEP_CLOSE = 2,
    EASB_STEP_FIND_SLOT = 3,            // picks this game's place among the PROD records
    EASB_STEP_READ_TOTALS = 4,
    EASB_STEP_MERGE_PRODUCT = 5,        // adds the file's totals, and the game's record there, to the game's
    EASB_STEP_READ_PRODUCTS = 6,        // all of them
    EASB_STEP_READ_IMAGES = 7,          // only EASB_OPERATION_LOAD_IMAGES lists it, which never starts
    EASB_STEP_WRITE_TOTALS = 8,
    EASB_STEP_WRITE_PRODUCT = 9,        // this game's
    EASB_STEP_WRITE_IMAGE = 10,         // in no operation
    EASB_STEP_CREATE = 11,
    EASB_STEP_INIT_TOTALS = 12,         // no file access: the totals become this game's alone
    EASB_STEP_WRITE_NEW_PRODUCTS = 13,  // a new file's: this game's, and the rest empty
    EASB_STEP_WRITE_NEW_IMAGES = 14,    // in no operation
    EASB_STEP_DELETE = 15,
    EASB_STEP_CHECK_RECORDS = 16,       // that the file holds the right number of each, of the right size
    EASB_STEP_RECOUNT_TOTALS = 17,      // adds up the totals from the PROD records
    EASB_STEP_REPAIR_TOTALS_AND_PRODUCTS = 18,  // rewrites a corrupt HEAD, and empties corrupt PRODs
    EASB_STEP_REPAIR_PRODUCTS = 19,     // rewrites this game's PROD if corrupt, empties other corrupt ones
    EASB_STEP_END = 20
};

// What a read or a write has told of a record in the Bio file (EASBStorage.nHeadState, aProductStates).
enum {
    EASB_RECORD_UNKNOWN = 0,            // not read or written yet
    EASB_RECORD_GOOD = 1,
    EASB_RECORD_CORRUPT = 2
};

extern EASBStorageOp gEASBStorageOps[EASB_OPERATION_NONE + 1];

// The storage code's state (gpEASBStorage, 0x1A8 bytes from EASB_StorageInit).
typedef struct EASBStorage {
    SFIOCallbacksT callbacks;       // 0x000: a copy of EASBInitParams_t.pCallbacks
    TagFileDescriptorT savedSession;    // 0x044: the open file, kept between operations
    u32 uHeapID;                    // 0x08C
    u8 bOpenedBefore;               // 0x090: the save file has been opened or created; the next open picks
                                    //        its operation by it. Cleared when a failed first open or create
                                    //        is cleaned up, but not by a delete
    u8 bFileOpen;                   // 0x091
    u8 bCanReopen;                  // 0x092: set and cleared with bOpenedBefore, and cleared by a delete too;
                                    //        after that an open fails (EASB_ERROR_CANNOT_REOPEN)
    u8 unk93;
    s32 nSlotKind;                  // 0x094: an EASBSlotKind, how nSlot was picked (EASB_RunFindSlotStep)
    u8 nSlot;                       // 0x098: this game's record, or EASB_PRODUCT_NONE
    u8 unk99[3];
    u8* pBuffer;                    // 0x09C: one record's packed bytes (EASB_StartTagFile)
    u32 nBufferSize;                // 0x0A0: the size of the biggest record, an image
    s32 nHeadState;                 // 0x0A4: the HEAD record, EASB_RECORD_*
    s32 aProductStates[EASB_MAX_PRODUCTS];  // 0x0A8: the same for each PROD record
    EASBTotals totals;              // 0x10C: the totals in the file's HEAD record
    TagFileDescriptorT session;     // 0x120: the file the running operation works on
    u8 nRecord;                     // 0x168: the record a step is on (EASB_PRODUCT_NONE: HEAD)
    u8 nFoundSlot;                  // 0x169: the slot EASB_RunFindSlotStep picks for the game
    u8 unk16A[2];
    u32 nOldestTime;                // 0x16C: the oldest record seen by EASB_RunFindSlotStep
    s32 nFoundKind;                 // 0x170: how nFoundSlot was picked (becomes nSlotKind)
    s32 nLastError;                 // 0x174: the tag-file library's last error (EASB_ErrorFromTagError)
    s32 nResult;                    // 0x178: the error that stopped nFailedOperation (EASB_ProcessFailedStep)
    s32 nFailedOperation;           // 0x17C: the operation that failed
    EASBStorageArgs args;           // 0x180: the running operation's arguments
    s32 nOperation;                 // 0x19C: EASB_OPERATION_NONE when idle
    s32* pStep;                     // 0x1A0: the running step, in its operation's EASBStorageOp.aSteps
    EASBProcessE eStepProcess;      // 0x1A4: where the running step has got to (EASB_StorageUpdate)
} EASBStorage;
LAYOUT_ASSERT(EASBStorage, 0x1A8);

extern EASBStorage* gpEASBStorage;

// NGC/EASB/llEASB.c: the GameCube part.
EASBErrorE EASB_SetSystemData(void* pHeader);
const u8* EASB_GetBitMapFileHeader(void);

// EASBStorage.c
EASBErrorE EASB_CheckProduct(EASBProduct* pProduct);
EASBErrorE EASB_CheckAccomplishment(const EASBAccomplishment* pAccomplishment);
u8 EASB_IsLanguageKnown(u16 uLanguage);
u8 EASB_IsLanguageInList(u16 uLanguage, u16* aLanguages, u8 nLanguages);
EASBErrorE EASB_CheckWideString(const u16* szText, u32 nSize, u32* pnLength);
EASBErrorE EASB_CheckInitParams(EASBInitParams_t* pParams);
void EASB_InitProduct(EASBProduct* pProduct, u8 bValid, char* szName, u16* szGamesPlayedType, u16 uLanguage);
u32 EASB_AddSaturated(u32 nValue, u32 nAdd);
void EASB_InitTotals(EASBTotals* pTotals, EASBProduct* pProduct);
void EASB_SortProducts(EASBProduct* aProducts, u32 nCount);
void EASB_SortAccomplishments(EASBAccomplishment** apList, u32 nCount, EASBSortAccomplishmentE eSort);
s32 EASB_CompareStrings(char* szA, char* szB, u8 bMatchCase);
char* EASB_CopyString(char* szDest, char* szSrc, u32 nSize);
u16* EASB_CopyWideString(u16* szDest, const u16* szSrc, u32 nSize);
void EASB_SanitizeString(char* szText);
void EASB_SanitizeWideString(u16* szText, u16 uLanguage);
EASBErrorE EASB_CalcBioLevel(const EASBTotals* pTotals, u16* pnLevel, f32* pfProgress);
EASBErrorE EASB_BioLevelToGameLevel(u16 nBioLevel, u16 nStartLevel, u16* pnGameLevel);
EASBErrorE EASB_GameLevelToBioLevel(u16 nGameLevel, u16 nStartLevel, u16* pnBioLevel);
u32 EASB_ClampTime(u32 nTime);
EASBErrorE EASB_SecondsToDuration(u32 nTotalSeconds, u16* pnDays, u8* pnHours, u8* pnMinutes,
                                  u8* pnSeconds);
EASBErrorE EASB_SecondsToDate(u32 nTime, u16* pnYear, u8* pnMonth, u8* pnDay, u8* pnHours, u8* pnMinutes,
                              u8* pnSeconds);
EASBErrorE EASB_StartOpen(EASBTotals* pTotals, EASBProduct* pProduct, char* szName);
EASBErrorE EASB_StartClose(void);
EASBErrorE EASB_StartDelete(void);
EASBErrorE EASB_StartLoadProducts(EASBProduct* pProducts);
EASBErrorE EASB_StartSave(EASBTotals* pTotals, EASBProduct* pProduct, EASBImage_t* pImage);
u8 EASB_IsFileOpen(void);
u8 EASB_CanReopen(void);
EASBErrorE EASB_GetSlot(u8* pnSlot); // the storage code's slot number (EASB_PRODUCT_NONE: none)
EASBErrorE EASB_GetStorageSlotKind(s32* pnSlotKind);
EASBErrorE EASB_CheckIcon(void* pIcon, u32 uHeapID);
EASBErrorE EASB_StorageInit(u32 uHeapID, SFIOCallbacksT* pCallbacks);
EASBErrorE EASB_StorageShutdown(void);
EASBErrorE EASB_StorageUpdate(EASBProcessE* peProcess, s32* pnOperation);
EASBErrorE EASB_StartCreate(EASBTotals* pTotals, EASBProduct* pProduct, SFIODeviceE eDevice, void* pHeader,
                            EASBImage_t* pImage);
s32 EASB_GetFailedOperation(void);
EASBErrorE EASB_CalcFileSize(u32* pnSize, u8 bOnCard);
EASBErrorE EASB_ErrorFromTagError(TagErrorE eTagError);
void EASB_SetFileHandle(int nHandle);

// EASB.c
EASBErrorE EASB_Init(EASBInitParams_t* pParams);
EASBErrorE EASB_OpenFile(void);
EASBErrorE EASB_CloseFile(void);
EASBErrorE EASB_CreateFile(void* pIcon, EASBImage_t* pImage);
EASBErrorE EASB_DeleteFile(void);
EASBErrorE EASB_LoadProducts(void);
EASBErrorE EASB_UnloadProducts(void);
EASBErrorE EASB_GetSlotKind(s32* pnSlotKind);
EASBErrorE EASB_SaveFile(EASBImage_t* pImage);
EASBErrorE EASB_UnloadImages(void);
EASBErrorE EASB_UpdateOperation(EASBProcessE* peProcess);
EASBErrorE EASB_AddGamesPlayed(u32 nCount);
EASBErrorE EASB_AddGamesWon(u32 nCount);
EASBErrorE EASB_GetGameLevel(u16* pnLevel);
EASBErrorE EASB_GetNextUnlockLevel(u16* pnNextUnlockLevel);
EASBErrorE EASB_SetNextUnlockLevel(u16 nLevel);
EASBErrorE EASB_AddAccomplishmentAtTime(const u16* szName, u32 nImportance, u16 uLanguage, u32 nTime);
EASBErrorE EASB_AddAccomplishment(const u16* szName, u32 nImportance, u16 uLanguage);
EASBErrorE EASB_SetInGamePlay(u8 bInGamePlay);
EASBErrorE EASB_GetGamePlaySeconds(u32* pnSeconds);
EASBErrorE EASB_GetOtherSeconds(u32* pnSeconds);
EASBErrorE EASB_GetNumProducts(u8* pnProducts);
EASBErrorE EASB_GetBioLevel(u16* pnLevel, f32* pfProgress);
EASBErrorE EASB_GetProductName(u8 nProduct, char* szName, u32 nSize);
EASBErrorE EASB_GetProductGamesPlayedType(u8 nProduct, u16* szGamesPlayedType, u32 nLength,
                                          u16* aLanguages, u8 nLanguages, u16* puLanguage);
EASBErrorE EASB_GetProductTime(u8 nProduct, u32* pnTime);
EASBErrorE EASB_GetProductNextUnlockLevel(u8 nProduct, u16* pnNextUnlockLevel);
EASBErrorE EASB_GetProductGamePlaySeconds(u8 nProduct, u32* pnSeconds);
EASBErrorE EASB_GetProductOtherSeconds(u8 nProduct, u32* pnSeconds);
EASBErrorE EASB_GetProductGamesPlayed(u8 nProduct, u32* pnGamesPlayed);
EASBErrorE EASB_GetProductGamesWon(u8 nProduct, u32* pnGamesWon);
EASBErrorE EASB_GetProductAccomplishment(u8 nProduct, u8 nIndex, EASBSortAccomplishmentE eSort, u16* szName,
                                         u32 nLength, u32* pnTime, u16* aLanguages, u8 nLanguages,
                                         u16* puLanguage);
EASBErrorE EASB_GetNumProductAccomplishments(u8 nProduct, EASBSortAccomplishmentE eSort, u8* pnCount);
EASBErrorE EASB_GetProductImage(u8 nProduct, EASBImage_t* pImage);
EASBErrorE EASB_ConvertTimeToDuration(u32 nTotalSeconds, u16* pnDays, u8* pnHours, u8* pnMinutes,
                                      u8* pnSeconds);
EASBErrorE EASB_ConvertTimeToDate(u32 nTime, u16* pnYear, u8* pnMonth, u8* pnDay, u8* pnHours,
                                  u8* pnMinutes, u8* pnSeconds);

// ---- EASportsBio.c: the game's side ----

// What the front end tells the player after a round.
typedef enum EASBio_eReward {
    EASBio_eReward_None = -1,
    EASBio_eReward_LeveledUpAndUnlocked = 0,
    EASBio_eReward_LeveledUp = 1,
    EASBio_eReward_NewAccomplishment = 2
} EASBio_eReward;

// The messages EASBio_UpdateFE sends the Bio screens.
enum {
    EASBIO_HINT_PRODUCT = 0xAC,             // a row of the list of games
    EASBIO_HINT_NUM_PRODUCTS = 0xAD,
    EASBIO_HINT_ACCOMPLISHMENT = 0xAE,      // a row of the list of accomplishments
    EASBIO_HINT_NUM_ACCOMPLISHMENTS = 0xAF,
    EASBIO_HINT_SUMMARY = 0xB1,             // the Bio's level, number of games and time played
    EASBIO_HINT_PRODUCT_DETAILS = 0xB2,     // the picked game's numbers
    EASBIO_HINT_PRODUCT_NAME = 0xB3,        // the picked game's name
    EASBIO_HINT_GAMES_PLAYED_TYPE = 0xBF    // what the picked game counts ("Rounds Played")
};

#define EASBIO_NUM_PRODUCT_ROWS 11          // the rows of the two lists on the screens
#define EASBIO_NUM_ACCOMPLISHMENT_ROWS 10
#define EASBIO_SEND_DELAY 15                // the frames skipped between two sends

// The game's Bio manager.
typedef struct EASBio_MgrT {
    void* pCurrentGameImage;        // 0x00: a picture for the game picked in the list: always NULL
    void* pOurGameImage;            // 0x04: a picture to save with this game's record: always NULL
    void* pIcon;                    // 0x08: the save's comment and icon block, while in the front end
    u8 bBioLoaded;                  // 0x0C: a Bio has been opened, and not deleted since
    u8 bGameWon;                    // 0x0D: the game now ending counts as won
    u16 nCurLevel;                  // 0x0E: the level last noted or reported (EASBio_GetGameLevel's)
    u8 bNewAccomplishment;          // 0x10: one was added since the last EASBio_CheckReward
    u8 unk11[3];
    EASBio_eReward eCurrentRewardMessage;   // 0x14
} EASBio_MgrT;
LAYOUT_ASSERT(EASBio_MgrT, 0x18);

// Declared in engine.h: EASBio_SetGamePlayState, EASBio_IncrementGamesWon,
// EASBio_SetCurrentGameWon, EASBio_IsCurrentGameWon.
u8 EASBio_IsBioLoaded(void);
void EASBio_SetCurrentRewardMessage(EASBio_eReward eReward);
EASBio_eReward EASBio_GetCurrentRewardMessage(void);
EASBio_eReward EASBio_CheckReward(void);
void EASBio_IncrementGamesPlayed(u32 nCount);
void EASBio_SetAccomplishment(const char* szName, s32 nImportance);

// The front end's Bio requests. The Bio file is always on the card in port 0: only EASBio_MCMemoryRequired
// uses the port and slot of the card the menus picked. EASBio_MCCheckFile, MCSaveFile,
// MCDeleteFile, MCCreateFile, MCOpenFile, MCCloseFile, MCLoadProducts, UnloadImages and UnloadProducts
// answer 0 or an MCError.
struct MC_ArgsSaveT;            // core/memcard.h: each starts with the card's port and slot
struct MC_ArgsNumFilesOnCardT;
struct MC_ArgsDataCorruptT;
struct MC_ArgsMemoryRequiredT;
f32  EASBio_GetLevelProgress(void);
s32  EASBio_MCCheckFile(s32 nPort, s32 nSlot);
s32  EASBio_MCFileExists(struct MC_ArgsNumFilesOnCardT* pArgs);
s32  EASBio_MCSaveFile(struct MC_ArgsSaveT* pArgs);
s32  EASBio_MCDeleteFile(s32 nPort, s32 nSlot);
s32  EASBio_MCCreateFile(s32 nPort, s32 nSlot);
s32  EASBio_MCOpenFile(s32 nPort, s32 nSlot);
s32  EASBio_MCCloseFile(s32 nPort, s32 nSlot);
s32  EASBio_MCLoadProducts(s32 nPort, s32 nSlot);
s32  EASBio_UnloadImages(void);
s32  EASBio_UnloadProducts(void);
u8   EASBio_IsReplacingOldestProduct(s32 nPort, s32 nSlot);
void EASBio_RequestProducts(s32 nFirstProduct, s32 nSelectedProduct);
void EASBio_RequestAccomplishments(s32 nFirstAccomplishment, s32 nUnread, s32 bByImportance);
void EASBio_SetShowSummary(s32 bShow);
void EASBio_SetShowProductDetails(s32 bShow);
s32  EASBio_GetBioLevel(void);
void EASBio_InitOnce(void);
void EASBio_InitFE(void);
void EASBio_UpdateFE(void);
void EASBio_ShutdownFE(void);
s32  EASBio_MCIsDataCorrupt(struct MC_ArgsDataCorruptT* pArgs);
s32  EASBio_MCMemoryRequired(struct MC_ArgsMemoryRequiredT* pArgs);
s32  EASBio_GetNumBlocks(void);
s32  EASBio_GetGameLevel(void);

extern EASBio_MgrT* gpEASBioMgr;
extern EASBInitParams_t gEASBioInitParams;
extern u8 gbEASBioSortByImportance;
extern u8 gbEASBioSendProductDetails;
extern u8 gbEASBioSendSummary;
extern s32 gEASBioUnreadListArg;
extern s32 gEASBioSelectedProduct;
extern s32 gEASBioFirstAccomplishment;
extern s32 gEASBioFirstProduct;
extern u8 gbEASBioSendAccomplishments;
extern u8 gbEASBioSendProducts;
extern s32 gEASBioSummaryCountdown;         // } frames until EASBio_UpdateFE sends them again
extern s32 gEASBioProductDetailsCountdown;  // }
extern char gszEASBioEmptyLine[4];          // "": fills the unused rows of the Bio screens' lists

#endif
