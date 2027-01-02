// memcard.h: the memory card. MC.c is the game side (finding a card, loading and saving the save
// profile, the messages for no card, card full, damaged card...); MC_Gc.c is the GameCube layer
// under it, over the CARD library.
//
// A card is addressed as (port, slot): port is the GameCube's card slot (0 = slot A, 1 = slot B;
// the CARD library's channel) and slot a multitap slot, always 0 here (one per port; MC_Connect
// sets gMCUnreadSlotsPerPort[port] to 1 and gbMCMultitapPluggedIn[port], "has a multitap", to 0).
//
// The save data is written and read as raw big-endian bytes (docs/game/formats/byte-order.md).

#ifndef CORE_MEMCARD_H
#define CORE_MEMCARD_H

#include "game.h"
#include "game/save.h"
#include "core/card.h"

#define MC_NUM_PORTS 2              // GameCube card slots A and B
#define MC_NUM_SLOTS 1              // multitap slots per port

#define NUM_SAVE_REPLAYS    5   // the replays in a save file
#define NUM_SAVE_PROFILES   4   // the profiles in one
#define MC_USER_NAME_SIZE   0x1D    // a profile's name, as the card functions copy it

// What MC_Gc.c knows about the card in one port and slot (0x98 bytes).
typedef struct GolfMemCard_t {
    u32  uFlags;                // 0x00  MC_CARD_* below
    s32  nFreeBlocks;           // 0x04  free space, in whole sectors (CARDFreeBlocks' bytes, rounded up)
    u32  aReplayUsed[1];        // 0x08  a bit per replay saved on the card (MC_RefreshMCReplayInfo;
                                //       FE_MessageTable GM_vMCIsReplaySaved tests one)
    u32  aNameUsed[1];          // 0x0C  a bit per aszName entry that holds a profile's name
                                //       (MC_RefreshMCUserInfo)
    char aszName[NUM_SAVE_PROFILES][MC_USER_NAME_SIZE];  // 0x10  the profiles' names, which the menus show
                                //       (FE_MessageTable GM_vMCGetUserNames)
    s32  nFreeFiles;            // 0x84  free directory entries (CARDFreeBlocks)
    s32  nSectorSize;           // 0x88  CARDProbeEx
    s32  nUnreadXferStart;      // 0x8C  CARDGetXferredBytes when an operation starts
                                //       (MC_RecordOperationStart)
    s32  nMemSize;              // 0x90  the card's size (CARDProbeEx)
    u8   bFormatIOError;        // 0x94  set when a format fails with an I/O error; a mount clears
                                //       it, but puts it back when the card turns out broken
    u8   unk95[3];
} GolfMemCard_t;
LAYOUT_ASSERT(GolfMemCard_t, 0x98);

// GolfMemCard_t.uFlags. Each bit is set or cleared where the CARD library returns the result named.
#define MC_CARD_PRESENT     0x02    // cleared on CARD_RESULT_NOCARD
#define MC_CARD_MOUNTED     0x04    // set by a mount (MC_MountCard), cleared by an unmount
                                    // (MC_UnmountCard) or when the card is pulled out
                                    // (MC_CardDetachCallback)
#define MC_CARD_FORMATTED   0x08    // set by a mount, and cleared again when CARDMountAsync finds another
                                    // encoding or CARDCheckAsync a broken card (MC_MountCard); cleared
                                    // before a format and set when it succeeds (MC_FormatCard_Gc);
                                    // without it MC_CheckCardReady answers MC_ERR_UNFORMATTED
#define MC_CARD_WRONGDEVICE 0x10    // CARD_RESULT_WRONGDEVICE: not a memory card
#define MC_CARD_IOERROR     0x20    // CARD_RESULT_IOERROR
#define MC_CARD_BROKEN      0x40    // CARD_RESULT_BROKEN
#define MC_CARD_ENCODING    0x80    // CARD_RESULT_ENCODING, or a card with a non-ANSI encoding

// The game's memory card results (0 is success). Most are MC_Gc.c's translation of a CARD library
// result, named after it: MC_CardRename, MC_CardOpen, MC_CardCreate, MC_CardWrite and the others turn
// CARD_RESULT_X into MC_ERR_X. The rest are the game's own.
typedef enum MCError {
    MC_ERR_UNFORMATTED  = -1,   // MC_CheckCardReady: the card is not formatted
    MC_ERR_NOCARD       = -3,   // CARD_RESULT_NOCARD
    MC_ERR_NOTPRESENT   = -4,   // MC_CheckCardReady, MC_FormatCard_Gc: no card was there when last looked at
    MC_ERR_INSSPACE     = -5,   // CARD_RESULT_INSSPACE: the card is full
    MC_ERR_NAMETOOLONG  = -6,   // CARD_RESULT_NAMETOOLONG
    MC_ERR_NOFILE       = -12,  // CARD_RESULT_NOFILE: no such file; also "no file open" (MC_CloseFile)
    MC_ERR_NOUSER       = -15,  // the save has no such profile, or no profile it was last saved from, or
                                // the save could not be read or found
    MC_ERR_NOREPLAY     = -16,  // the save has no such replay, or there is no save to replace one in
    MC_ERR_REPLAYSFULL  = -17,  // every replay in the save is taken
    MC_ERR_BADDATA      = -18,  // the file read back is not a good save (MC_LoadFile finds its comment or
                                // images out of place, or MC_SaveGameIsValid rejects it); also a bad
                                // position (MC_SeekFile) and most of the EA Sports Bio library's errors
    MC_ERR_MOUNTED      = -22,  // MC_MountCard: the card was mounted already, and is again. MC.c,
                                // MC_NumEASaveGames and MC_CheckSaveGame_WithRestore treat it as 0, but
                                // do not unmount after
    MC_ERR_NOPERM       = -23,  // CARD_RESULT_NOPERM
    MC_ERR_BROKEN       = -24,  // CARD_RESULT_BROKEN
    MC_ERR_IOERROR      = -25,  // CARD_RESULT_IOERROR; MC_RefreshCardState, MC_WriteFile and
                                // MC_CreateDirectory then set gbMCCardIOError
    MC_ERR_NOENT        = -26,  // CARD_RESULT_NOENT: no free directory entry
    MC_ERR_CANCELED     = -27,  // CARD_RESULT_CANCELED
    MC_ERR_UNKNOWN      = -28,  // any CARD result not handled
    MC_ERR_ENCODING     = -29,  // CARD_RESULT_ENCODING
    MC_ERR_WRONGDEVICE  = -31,  // CARD_RESULT_WRONGDEVICE
    MC_ERR_EXIST        = -32,  // CARD_RESULT_EXIST
    MC_ERR_FATAL        = -33,  // CARD_RESULT_FATAL_ERROR
    MC_ERR_LIMIT        = -34,  // CARD_RESULT_LIMIT
    MC_ERR_NOTMOUNTED   = -35,  // MC_CheckCardReady, MC_FormatCard_Gc: the card is not mounted
    MC_ERR_USERSFULL    = -36,  // every profile in the save is taken
    MC_ERR_NOBACKUP     = -37,  // MC_RestoreBackup: no backup to make the save file from
    MC_ERR_BADBACKUP    = -38,  // MC_RestoreBackup: the backup was not a good save either, and is deleted
    MC_ERR_WRONGFILE    = -43,  // EASB_ERROR_WRONG_FILE: not the EA Sports Bio file opened before
    MC_ERR_CANNOTREOPEN = -44   // EASB_ERROR_CANNOT_REOPEN: the EA Sports Bio cannot be opened again
} MCError;

#define MC_FIRST_FREE_REPLAY (-1)   // MC_SaveReplay, MC_ReplaceReplay: take the first free place

// What each operation on a kind of save takes: the card's port and slot, and what to save or load.
typedef struct MC_ArgsSaveT {
    s32  nPort;                 // 0x0
    s32  nSlot;                 // 0x4
    s32  nIndex;                // 0x8  the replay's place in the save or MC_FIRST_FREE_REPLAY, or the
                                //      profile slot (gpSaveData); the options have none
} MC_ArgsSaveT;
LAYOUT_ASSERT(MC_ArgsSaveT, 0xC);

typedef struct MC_ArgsLoadT {
    s32  nPort;                 // 0x0
    s32  nSlot;                 // 0x4
    s32  nIndex;                // 0x8  as MC_ArgsSaveT's
    char* szName;               // 0xC  the name of the profile to load; only MC_LoadUser reads it
} MC_ArgsLoadT;
LAYOUT_ASSERT(MC_ArgsLoadT, 0x10);

typedef struct MC_ArgsNumFilesOnCardT {
    s32  nPort;                 // 0x0
    s32  nSlot;                 // 0x4
} MC_ArgsNumFilesOnCardT;
LAYOUT_ASSERT(MC_ArgsNumFilesOnCardT, 0x8);

typedef struct MC_ArgsDataCorruptT {
    s32  nPort;                 // 0x0
    s32  nSlot;                 // 0x4
    s32  nUnreadIndex;          // 0x8
} MC_ArgsDataCorruptT;
LAYOUT_ASSERT(MC_ArgsDataCorruptT, 0xC);

typedef struct MC_ArgsMemoryRequiredT {
    s32   nPort;                // 0x0
    s32   nSlot;                // 0x4
    char* szUnreadName;         // 0x8
} MC_ArgsMemoryRequiredT;
LAYOUT_ASSERT(MC_ArgsMemoryRequiredT, 0xC);

// The operations, as the menus' message GM_vMCCallActionFn numbers them.
typedef enum MC_ActionTypeE {
    MC_ACTION_SAVE = 0,
    MC_ACTION_LOAD = 1,
    MC_ACTION_NUM_FILES_ON_CARD = 2,
    MC_ACTION_DATA_CORRUPT = 3,
    MC_ACTION_MEMORY_REQUIRED = 4
} MC_ActionTypeE;

// The five operations on one kind of save (gMCFileTypeOps), in the order of MC_ActionTypeE. The menus
// and the start-up screens pick the kind with MC_SetCurrentFileType and run one through
// MC_CallActionFnSave and its four neighbors (FE_MessageTable.c).
typedef struct MC_ActionFnsT {
    s32 (*pfnSave)(MC_ArgsSaveT* spArgs);           // 0x00  0 or an MCError
    s32 (*pfnLoad)(MC_ArgsLoadT* spArgs);           // 0x04  the same; NULL for the EA Sports Bio
    s32 (*pfnNumFilesOnCard)(MC_ArgsNumFilesOnCardT* spArgs);   // 0x08  how many the save holds; for the
                                                    //       options and the Bio, whether there is one
    s32 (*pfnDataCorrupt)(MC_ArgsDataCorruptT* spArgs);         // 0x0C  whether the file is bad data
    s32 (*pfnMemoryRequired)(MC_ArgsMemoryRequiredT* spArgs);   // 0x10  the blocks a save still needs
} MC_ActionFnsT;
LAYOUT_ASSERT(MC_ActionFnsT, 0x14);

// The kinds of save (gMCCurrentFileType). The first three are in the one save file.
typedef enum MC_FileTypeE {
    MC_FILETYPE_OPTIONS = 0,
    MC_FILETYPE_USER = 1,       // a player's profile
    MC_FILETYPE_REPLAY = 2,
    MC_FILETYPE_EASBIO = 3,     // the EA Sports Bio, a file of its own
    MC_NUM_FILETYPES
} MC_FileTypeE;

extern MC_ActionFnsT gMCFileTypeOps[MC_NUM_FILETYPES];
extern s32 gMCCurrentFileType;          // the row of gMCFileTypeOps in use

void MC_SetCurrentFileType(MC_FileTypeE eFileType);
s32  MC_CallActionFnMemoryRequired(MC_ArgsMemoryRequiredT* pArgs);

// The save file's names on the card. The second is a backup copy's: the game looks for
// it, but never writes one.
#define MC_FILE_NAME    "BASLUS-20757"
#define MC_BACKUP_NAME  "BU_BASLUS-20757"
#define MC_DIR_NAME     "../BASLUS-20757"   // stands for the save file
#define MC_TW2003_FILE_NAME "BASLUS-20572"  // in the name of a save of Tiger Woods PGA Tour 2003

#define MC_BUFFER_SIZE  0x50000     // one save file image in memory
#define MC_SECTOR_SIZE  0x2000      // the only card sector size the game takes: a block
#define MC_SAVE_NUM_BLOCKS  (MC_BUFFER_SIZE / MC_SECTOR_SIZE)   // the blocks the save file fills
#define MC_SAVE_ARAM_SIZE   (MC_BUFFER_SIZE + 0x20) // the ARAM a parked save file image takes
#define MC_MAX_FILE_POSITION    (59 * MC_SECTOR_SIZE)   // MC_SeekFile's limit: the smallest card's blocks

// The third character of a save's mark: its version. A profile loaded from an older save gets its
// Create-A-Player data reset.
#define MC_SAVE_VERSION     'E'     // what this game writes
#define MC_SAVE_VERSION_OLD 'D'     // still loaded

// The end of the saved data: a mark and a checksum of everything before it (MC_ComputeSaveGameCheckSum).
typedef struct MC_CHECKSUM_INFO_t {
    char aMagic[3];             // 0x0  "@B" and the version, MC_SAVE_VERSION*
    u8   unk3;
    u32  uChecksum;             // 0x4  MC_ComputeSaveGameCheckSum over the image up to here
} MC_CHECKSUM_INFO_t;
LAYOUT_ASSERT(MC_CHECKSUM_INFO_t, 0x8);

// The save file, as it is read and written whole (MC_BUFFER_SIZE bytes). It starts with the
// GameCube's comment strings, banner and icon (MC_FillSaveFileHeader fills them); uFlags says which of the
// parts after it hold data.
typedef struct MC_SAVEFILE_t {
    char szGameName[CARD_COMMENT_LINE_SIZE];    // 0x00000  the card's comment strings (MC_FillSaveFileHeader)
    char szComment[CARD_COMMENT_LINE_SIZE];     // 0x00020
    u8   aBanner[0x1800];       // 0x00040  from the 'MCB ' object
    u8   aIcon[0x800];          // 0x01840  from the 'MCI ' object
    u32  uFlags;                // 0x02040  MC_SAVE_* below
    GAME_OPTIONS_t options;     // 0x02044  gSession.options
    GAME_RECORDS_t records;     // 0x020CC
    REPLAY_MOMENT_t aReplay[NUM_SAVE_REPLAYS];  // 0x06CF8  saved shots (gReplayData)
    SaveProfile aProfile[NUM_SAVE_PROFILES];    // 0x0B8C0
    s32  nLastSavedProfile;     // 0x4D0C0  the aProfile entry saved last, which the boot loads
                                //          (MC_LoadLastUser)
    MC_CHECKSUM_INFO_t trailer; // 0x4D0C4
    u8   unk4D0CC[MC_BUFFER_SIZE - 0x4D0CC];
} MC_SAVEFILE_t;
LAYOUT_ASSERT(MC_SAVEFILE_t, MC_BUFFER_SIZE);

// MC_SAVEFILE_t.uFlags
#define MC_SAVE_OPTIONS     0x0002
#define MC_SAVE_RECORDS     0x0004
#define MC_SAVE_PROFILE(n)  (0x8 << (n))    // aProfile[n]
#define MC_SAVE_REPLAY(n)   (0x80 << (n))   // aReplay[n]
#define MC_SAVE_LAST_PROFILE 0x1000         // nLastSavedProfile

extern GolfMemCard_t gMCCards[MC_NUM_PORTS][MC_NUM_SLOTS];
extern u8    gbMCCardIOError[8];            // the card in this port had an I/O error: its operations fail
                                            // with MC_ERR_IOERROR until MC_Connect clears it, or an
                                            // MC_WriteFile with no I/O error does (port 0)
extern s32   gMCUnreadSlotsPerPort[MC_NUM_PORTS]; // slots per port (1)
extern u8    gbMCMultitapPluggedIn[MC_NUM_PORTS]; // the port has a multitap (0)

// Two save file images, each reached through three pointers. MC_Gc.c allocates them, or borrows
// skalib.c's clip bank memory while a hole is played. Between uses the first is parked in ARAM and the
// memory of both is given back; the second's contents are lost. The card is read into the first
// (MC_LoadOptionsFromFirstCardFound also reads into the second), and MC.c builds what it writes in the
// second.
#define MC_IMAGE_READ   0       // SKALIB_LendBankMemory's nImage
#define MC_IMAGE_WRITE  1
extern MC_SAVEFILE_t* gpMCUserWriteImage; // } the second image
extern MC_SAVEFILE_t* gpMCWriteImage; // }
extern MC_SAVEFILE_t* gpMCReplayWriteImage; // }
extern MC_SAVEFILE_t* gpMCUserReadImage; // } the first image
extern MC_SAVEFILE_t* gpMCReadImage; // }
extern MC_SAVEFILE_t* gpMCReplayReadImage; // }
extern s32   gMCLastSavedProfile; // MC_SAVEFILE_t.nLastSavedProfile as MC_LoadOptions read it, which never
                                  // gets a save to read: always 0

// A game code in the list of EA's games. A file on the card is that game's when the file's own code
// starts with it.
typedef struct MC_SLUSSTRING_t {
    char szCode[16];
} MC_SLUSSTRING_t;
LAYOUT_ASSERT(MC_SLUSSTRING_t, 0x10);

#define MC_EA_TITLE_NAME_SIZE   0x40

// One of EA's games, from the 'eagm' stream object (MC_LoadEAGameListfromStream).
typedef struct MC_EATITLEINFO_t {
    u8    bFound;               // 0x00  one of the game's saves was found (MC_RecordEATitleByName); cleared
                                //       when the list is loaded
    u8    unk1[3];
    MC_SLUSSTRING_t* pSlusNumbers;  // 0x04  its game codes, nNumSlusNumbers of them
    s32   nNumSlusNumbers;      // 0x08
    char  szName[MC_EA_TITLE_NAME_SIZE];    // 0x0C
} MC_EATITLEINFO_t;
LAYOUT_ASSERT(MC_EATITLEINFO_t, 0x4C);

#define MC_CRC_TABLE_SIZE   256
#define MC_CRC_POLYNOMIAL   0x04C11DB7  // CRC-32's

extern u32   gMCUnreadEATitlesFound[4]; // a bit per 'eagm' entry, set when MC_RecordEATitleByName marks it
extern u32   gMCCRCTable[MC_CRC_TABLE_SIZE]; // the save checksum's CRC table (MC_FillCRCTable)
extern MC_EATITLEINFO_t* gpMCEATitles;  // the 'eagm' list (MC_FreeEAGameList frees it)
extern s32   gMCNumEATitles;    // its number of entries
extern u32   gMCSaveAramSize;  // the size parked in ARAM (MC_SAVE_ARAM_SIZE)
extern u32   gMCSaveAramAddress; // the ARAM address the first image is parked at (0: none yet)
extern TStreamData* gpMCIconObject;     // the 'MCI ' object (MC_LoadIconCallback)
extern TStreamData* gpMCBannerObject;   // the 'MCB ' object (MC_LoadBannerCallback)

// ---- MC_Gc.c ------------------------------------------------------------------------------------

void MC_Init(void);
void MC_DeInit(void);
void MC_Connect(void);
void MC_Disconnect(void);
// The blocks a save of kind eType needs on the card, to compare with GolfMemCard_t.nFreeBlocks; 0 when its
// file is there already. id is not used.
s32  MC_BlocksNeededForSave(s32 port, s32 slot, s32 id, MC_FileTypeE eType);
s32  MC_GetTotalBlocksNeeded(s32 port, s32 slot);
s32  MC_GetSaveFilesNeeded(s32 port, s32 slot);
s32  MC_GetEASBFilesNeeded(s32 port, s32 slot); // new files an EA Sports Bio save needs (0 or 1)
s32  MC_FileExists(s32 port, s32 slot, const char* name);
s32  MC_MountCard(s32 port, s32 slot);     // mount the card; 0, or MC_ERR_MOUNTED when it was already
s32  MC_UnmountCard(s32 port, s32 slot);     // unmount it
void MC_RefreshCardState(s32 port, s32 slot);
s32  MC_GotoDirectory(s32 port, s32 slot, const char* directory);
s32  MC_LoadFile(s32 port, s32 slot, const char* name, void* data, s32 size);  // read a file
// Fill in a save file's comment lines, icon and banner (MC_SAVEFILE_t's first four fields).
void MC_FillSaveFileHeader(char* szGameName, char* szComment, u8* pIcon, u8* pBanner);
// Load and check the save file (MC_CheckSaveAndBackup): 0 when there is a good save, MC_ERR_BADDATA when what
// is there is not one. Mounts the card for it.
s32  MC_CheckSaveGame_WithRestore(s32 port, s32 slot);
// Write a save file and check it. backup is not used.
s32  MC_SaveFile(s32 port, s32 slot, const char* name, void* data, s32 size, const char* backup);
s32  MC_DeleteFile(s32 port, s32 slot, const char* name);
s32  MC_FormatCard_Gc(s32 port, s32 slot);
void MC_RegisterStreamClients(void);
void MC_UnRegisterStreamClients(void);
u32  MC_GetSaveAramSize(void);      // gMCSaveAramSize
void MC_ParkSaveImages(void);       // the first image to ARAM, and the memory of both given back
void MC_UnparkSaveImages(void);     // memory for both again, and the first image back from ARAM
s32  MC_FindFiles(s32 port, s32 slot, const char* pSearchStr, char** pFilenames, s32 iNumFilenames,
                  s32* iNumMatching);
s32  MC_ReadFile(s32 fd, void* pBuffer, u32 uiNumBytes, s32* bytesRead);   // from the file position
s32  MC_WriteFile(s32 fd, void* pBuffer, u32 uiNumBytes);                  // at the file position
s32  MC_SeekFile(s32 fd, s32 iOffset, u8 bSeekFromStart);   // moves the file position
s32  MC_FlushFile(s32 fd);                                  // always 0
s32  MC_SetAttributesOnFile(s32 fd, u32 attrFlags);         // always 0
s32  MC_GetFreeSpace(s32 port, s32 slot, s32* iSpaceInBytes);
s32  MC_GetNumFreeEntries(s32 port, s32 slot, const char* pPath, s32* iNumEntries);
s32  MC_OpenFile(s32 port, s32 slot, const char* pFilename, u32 flags, s32* fd);    // opens gMCCurrentFile
s32  MC_CloseFile(s32 fd);
// Create the EA Sports Bio's file when directory is EASB_FILE_NAME; anything else does nothing and gives 0.
s32  MC_CreateDirectory(s32 port, s32 slot, const char* directory, s32 size);
s32  MC_DeleteDirectory(s32 port, s32 slot, const char* directory);     // delete the save file

// 0 when the card holds a save of TW2003 (MC_TW2003_FILE_NAME), else MC_ERR_NOFILE.
s32  MC_TW2003SaveGameExists_Gc(s32 port, s32 slot);
// 0 when the card can be used for files, else MC_ERR_NOTPRESENT, MC_ERR_UNFORMATTED (MC_CARD_FORMATTED) or
// MC_ERR_NOTMOUNTED.
s32  MC_CheckCardReady(s32 port, s32 slot);
s32  MC_GetCardIOError(int port);   // gbMCCardIOError[port]
void MC_ConnectCard(s32 port, s32 slot);
s32  MC_NumEASaveGames(s32 port, s32 slot);

// ---- MC.c ---------------------------------------------------------------------------------------

u8   MC_IsMultitapPluggedIn(int port);
GolfMemCard_t  MC_GetMC(int port, int slot);    // a copy of what is known about the card
GolfMemCard_t* MC_pGetMC(s32 port, s32 slot);
u8   MC_LoadInitialUser(void);             // at boot: MC_LoadLastUser on each card until one succeeds
void MC_OpenONCE(void);

s32  MC_LoadOptionsFromFirstCardFound(void);
s32  MC_DeleteSaveGame(s32 port, s32 slot);
void MC_FreeEAGameList(void);
void MC_LoadEAGameListfromStream(TStreamData* pObject);    // the 'eagm' handler
void MC_RecordEATitleByName(const char* slusStr);      // mark the first matching 'eagm' entry
s32  MC_TalleyEATitlesFound(void);                     // how many 'eagm' entries are marked
s32  MC_FormatCard(s32 port, s32 slot);
s32  MC_OldSaveGameExists_ReturnNoFile(s32 port, s32 slot);
s32  MC_TW2003SaveGameExists(s32 port, s32 slot);   // 0 when the card holds a save of TW2003

// ---- the save file's checksum -------------------------------------------------------

// Whether the data from pData up to info is a good save: the mark, then the checksum.
u8   MC_SaveGameIsValid(void* pData, MC_CHECKSUM_INFO_t* info);

// ---- the 'eagm' list and string helpers (MC.c) ----------------------------------------------------

u8    MC_EASaveExists(s32 id);      // gpMCEATitles[id].bFound
char* MC_GetEASaveName(s32 id);     // gpMCEATitles[id].szName
s32   MC_GetNumEATitles(void);            // gMCNumEATitles
s32   MC_LastSavedUserFileIndex(void); // gMCLastSavedProfile
// Copy a string of 16-bit characters into 8-bit ones (and back), nChars characters at most, the
// terminator included. A character above 0xFF becomes MC_REPLACEMENT_CHAR.
#define MC_REPLACEMENT_CHAR '\xAC'      // the "not" sign
void  MC_ConvertWideCharToChar(const u16* wCharStrIn, char* charStrOut, s32 nChars);
void  MC_ConvertCharToWideChar(const char* charStrIn, u16* wCharStrOut, s32 nChars);
s32   MC_LoadOptions(MC_ArgsLoadT* spArgs);
s32   MC_SaveOptions(MC_ArgsSaveT* spArgs);
s32   MC_LoadReplay(MC_ArgsLoadT* spArgs);
s32   MC_SaveReplay(MC_ArgsSaveT* spArgs);
s32   MC_ReplaceReplay(s32 port, s32 slot, s32 replayID);
s32   MC_GetNumReplay(MC_ArgsNumFilesOnCardT* spArgs);
s32   MC_LoadUser(MC_ArgsLoadT* spArgs);
s32   MC_SaveUser(MC_ArgsSaveT* spArgs);
s32   MC_ReplaceUser(s32 port, s32 slot, const char* name, s32 nSaveUser);
s32   MC_GetUser(s32 port, s32 slot, s32 userID, char* username);   // username: MC_USER_NAME_SIZE long
s32   MC_GetNumUser(MC_ArgsNumFilesOnCardT* spArgs);

// ---- MC_Gc.c's CARD state (the CARD library itself is in core/card.h) ----------------------------

extern CARDFileInfo gMCOpenFiles[CARD_MAX_FILE];  // the open files, by file number
extern u8    gMCCardWorkArea[CARD_WORKAREA_SIZE];  // what gpMCCardWorkArea points to
extern void* gpMCCardWorkArea;  // the CARD library's work area, given to CARDMountAsync
extern CARDStat gMCFoundFiles[CARD_MAX_FILE];     // the directory entries MC_FindFiles found
extern s32   gMCNumFoundFiles;  // how many MC_FindFiles has found; 0 again when it ends
extern u8    gbMCUnreadSeekFromStart; // the last position move (MC_SeekFile) was from the start
extern s32   gMCCurrentFile;    // the file MC_OpenFile opens: the last MC_FindFiles found or the one
                                // MC_CreateDirectory made; -1 (none) after MC_CloseFile
extern s32   gMCFilePosition;   // where the next MC_ReadFile or MC_WriteFile starts
extern s32   gMCEASBFile;       // the EA Sports Bio file's number: the last file MC_FindFiles found,
                                // or the one MC_OpenFile opened as the Bio's
extern s32   gMCUnreadOperationSize; // the size of the operation in progress (MC_RecordOperationStart)

#endif
