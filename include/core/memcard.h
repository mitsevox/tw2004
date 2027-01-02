// memcard.h: the memory card. MC.c is the game side (finding a card, loading and saving the save
// profile, the messages for no card, card full, damaged card...); MC_Gc.c is the GameCube layer
// under it, over the CARD library.
//
// A card is addressed as (nPort, nSlot): nPort is the GameCube's card slot (0 = slot A, 1 = slot B;
// the CARD library's channel) and nSlot a multitap slot, always 0 here (one per port; MC_Connect
// sets gMCUnreadSlotsPerPort[nPort] to 1 and gbMCMultitapPluggedIn[nPort], "has a multitap", to 0).
//
// The save data is written and read as raw big-endian bytes (docs/game/formats/byte-order.md).

#ifndef CORE_MEMCARD_H
#define CORE_MEMCARD_H

#include "game.h"
#include "game/save.h"
#include "core/card.h"

#define MC_NUM_PORTS 2              // GameCube card slots A and B
#define MC_NUM_SLOTS 1              // multitap slots per port
#define MC_SECTOR_SIZE 0x2000       // the only sector size the menus accept

// What MC_Gc.c knows about the card in one port and slot (0x98 bytes).
typedef struct MCCardState {
    u32  uFlags;                // 0x00  MC_CARD_* below
    s32  nFreeBlocks;           // 0x04  free space, in whole sectors (CARDFreeBlocks' bytes, rounded up)
    u32  aReplayUsed[1];        // 0x08  a bit per replay saved on the card (MC_RefreshMCReplayInfo;
                                //       FE_MessageTable GM_vMCIsReplaySaved tests one)
    u32  aNameUsed[1];          // 0x0C  a bit per aszName entry that holds a profile's name
                                //       (MC_RefreshMCUserInfo)
    char aszName[4][0x1D];      // 0x10  four names the menus show (FE_MessageTable GM_vMCGetUserNames)
    s32  nFreeFiles;           // 0x84  free directory entries (CARDFreeBlocks)
    s32  nSectorSize;           // 0x88  CARDProbeEx
    s32  nXferStart;            // 0x8C  CARDGetXferredBytes when an operation starts (fn_8009CB9C)
    s32  nMemSize;              // 0x90  the card's size (CARDProbeEx)
    u8   bFormatIOError;        // 0x94  set when a format fails with an I/O error; a mount clears
                                //       it, but puts it back when the card turns out broken
    u8   unk95[3];
} MCCardState;
LAYOUT_ASSERT(MCCardState, 0x98);

// MCCardState.uFlags. Each bit is set or cleared where the CARD library returns the result named.
#define MC_CARD_PRESENT     0x02    // cleared on CARD_RESULT_NOCARD
#define MC_CARD_MOUNTED     0x04    // set by a mount (MC_MountCard), cleared by an unmount (MC_UnmountCard)
#define MC_CARD_FORMATTED   0x08    // cleared before a format and set when it succeeds (fn_8009E918);
                                    // without it MC_CheckCardReady answers -1
#define MC_CARD_WRONGDEVICE 0x10    // CARD_RESULT_WRONGDEVICE: not a memory card
#define MC_CARD_IOERROR     0x20    // CARD_RESULT_IOERROR
#define MC_CARD_BROKEN      0x40    // CARD_RESULT_BROKEN
#define MC_CARD_ENCODING    0x80    // CARD_RESULT_ENCODING, or a card with a non-ASCII encoding

// The game's memory card results (0 is success). Most are MC_Gc.c's translation of a CARD library
// result, named after it: fn_8009CDA0, MC_CardOpen, fn_8009DFD8, fn_8009E130 and the others turn
// CARD_RESULT_X into MC_ERR_X. The rest are the game's own, named from where they are returned.
typedef enum MCError {
    MC_ERR_NOCARD       = -3,   // CARD_RESULT_NOCARD
    MC_ERR_INSSPACE     = -5,   // CARD_RESULT_INSSPACE: the card is full
    MC_ERR_NAMETOOLONG  = -6,   // CARD_RESULT_NAMETOOLONG
    MC_ERR_NOFILE       = -12,  // CARD_RESULT_NOFILE: no such file; also "no file open" (MC_CloseFile)
    MC_ERR_BADDATA      = -18,  // the file read back is not a good save (the wrong size or
                                // attributes, or MC_SaveGameIsValid rejects it)
    MC_ERR_MOUNTED      = -22,  // MC_MountCard: the card was mounted already (callers treat it as 0,
                                // but do not unmount after)
    MC_ERR_NOPERM       = -23,  // CARD_RESULT_NOPERM
    MC_ERR_BROKEN       = -24,  // CARD_RESULT_BROKEN
    MC_ERR_IOERROR      = -25,  // CARD_RESULT_IOERROR; the card is then marked damaged (gbMCCardIOError)
    MC_ERR_NOENT        = -26,  // CARD_RESULT_NOENT: no free directory entry
    MC_ERR_CANCELED     = -27,  // CARD_RESULT_CANCELED
    MC_ERR_UNKNOWN      = -28,  // any CARD result not handled
    MC_ERR_ENCODING     = -29,  // CARD_RESULT_ENCODING
    MC_ERR_WRONGDEVICE  = -31,  // CARD_RESULT_WRONGDEVICE
    MC_ERR_EXIST        = -32,  // CARD_RESULT_EXIST
    MC_ERR_FATAL        = -33,  // CARD_RESULT_FATAL_ERROR
    MC_ERR_LIMIT        = -34,  // CARD_RESULT_LIMIT
    MC_ERR_NOTMOUNTED   = -35,  // MC_CheckCardReady, fn_8009E918: the card is not mounted
    MC_ERR_WRONGFILE    = -43,  // EASB_ERROR_WRONG_FILE: not the EA Sports Bio file opened before
    MC_ERR_CANNOTREOPEN = -44   // EASB_ERROR_CANNOT_REOPEN: the EA Sports Bio cannot be opened again
} MCError;

// A card and something on it, as MC.c's file functions take them (12 bytes).
typedef struct MCCardPos {
    s32  nPort;                 // 0x0
    s32  nSlot;                 // 0x4
    s32  nIndex;                // 0x8  the replay's number in the save (-1: the first free one), or the
                                //      player's profile slot
} MCCardPos;
LAYOUT_ASSERT(MCCardPos, 0xC);

// A card position and a string, as MC_LoadUser takes them (the menus pass a name typed in).
typedef struct MCCardPosStr {
    MCCardPos pos;              // 0x0
    char* szName;               // 0xC    the profile to load
} MCCardPosStr;
LAYOUT_ASSERT(MCCardPosStr, 0x10);

// The memory-card screens' operations (gMCFileTypeOps): four sets of five, one set per kind of save
// (MC_SetCurrentFileType picks one; set 0 is the game's save, starting with MC_SaveOptions and
// MC_LoadOptions; set 3 is the EA Sports Bio's). The menus' messages call them through
// MC_CallActionFnMemoryRequired and its neighbors with the card they picked.
typedef s32 (*MCOp)(MCCardPos* pPos);

// Message 672 passes them by number.
typedef enum MCOperation {
    MC_OP_SAVE = 0,
    MC_OP_LOAD = 1,
    MC_OP_NUM_FILES = 2,        // how many are on the card, or whether the file is
    MC_OP_DATA_CORRUPT = 3,     // whether the file on the card is bad data
    MC_OP_MEMORY_REQUIRED = 4,  // the space a save needs
    MC_NUM_OPS
} MCOperation;

typedef struct MCOpSet {
    MCOp apfn[MC_NUM_OPS];      // 0x00
} MCOpSet;
LAYOUT_ASSERT(MCOpSet, 0x14);

// The kinds of save (gMCCurrentFileType). The first three are in the one save file.
typedef enum MC_FileTypeE {
    MC_FILETYPE_OPTIONS = 0,
    MC_FILETYPE_USER = 1,       // a player's profile
    MC_FILETYPE_REPLAY = 2,
    MC_FILETYPE_EASBIO = 3,     // the EA Sports Bio, a file of its own
    MC_NUM_FILETYPES
} MC_FileTypeE;

extern MCOpSet gMCFileTypeOps[MC_NUM_FILETYPES];
extern s32 gMCCurrentFileType;          // the row of gMCFileTypeOps in use

void MC_SetCurrentFileType(MC_FileTypeE eFileType);
s32  MC_CallActionFnMemoryRequired(void* pArgs);

// The operations do not all take the same payload: the menus' message GM_vMCCallActionFn builds op 0
// and 3 an MCCardPos, op 1 an MCCardPosStr, op 2 the card alone and op 4 the card and a name.
// So MC_CallActionFnMemoryRequired and its neighbours take the payload as a void*.
typedef struct MCOpCard {       // op 2's payload (8 bytes)
    s32  nPort;                 // 0x0
    s32  nSlot;                 // 0x4
} MCOpCard;
LAYOUT_ASSERT(MCOpCard, 0x8);

typedef struct MCOpCardName {   // op 4's payload
    s32   nPort;                // 0x0
    s32   nSlot;                // 0x4
    char* szName;               // 0x8  the message's string
} MCOpCardName;
LAYOUT_ASSERT(MCOpCardName, 0xC);

// The save file's names on the card, the second a backup copy.
#define MC_FILE_NAME    "BASLUS-20757"
#define MC_BACKUP_NAME  "BU_BASLUS-20757"
#define MC_DIR_NAME     "../BASLUS-20757"   // stands for the save file

#define MC_BUFFER_SIZE  0x50000     // one save file image in memory

// The end of the saved data: a mark and a checksum of everything before it (MC_ComputeSaveGameCheckSum).
typedef struct SaveTrailer {
    char aMagic[3];             // 0x0  "@BE" (MC_SaveGameIsValid also takes "@BD")
    u8   unk3;
    u32  uChecksum;             // 0x4  MC_ComputeSaveGameCheckSum over the image up to here, this word read
                                //      as 0
} SaveTrailer;
LAYOUT_ASSERT(SaveTrailer, 0x8);

#define NUM_SAVE_REPLAYS    5   // the replay bits of SaveImage.uFlags
#define NUM_SAVE_PROFILES   4   // the profile bits

// The save file, as it is read and written whole (MC_BUFFER_SIZE bytes). It starts with the
// GameCube's comment strings, banner and icon (fn_8009E544 fills them); uFlags says which of the
// parts after it hold data.
typedef struct SaveImage {
    char szGameName[32];        // 0x00000  the card's comment strings (fn_8009E544)
    char szComment[32];         // 0x00020
    u8   aBanner[0x1800];       // 0x00040  from the 'MCB ' object
    u8   aIcon[0x800];          // 0x01840  from the 'MCI ' object
    u32  uFlags;                // 0x02040  MC_SAVE_* below
    GAME_OPTIONS_t options;     // 0x02044  gSession.options
    SaveRecords records;        // 0x020CC
    REPLAY_MOMENT_t aReplay[NUM_SAVE_REPLAYS];  // 0x06CF8  saved shots (gReplayData)
    SaveProfile aProfile[NUM_SAVE_PROFILES];    // 0x0B8C0
    s32  nLastSavedProfile;     // 0x4D0C0  -> gMCLastSavedProfile when MC_SAVE_LAST_PROFILE is set
    SaveTrailer trailer;        // 0x4D0C4
    u8   unk4D0CC[MC_BUFFER_SIZE - 0x4D0CC];
} SaveImage;
LAYOUT_ASSERT(SaveImage, MC_BUFFER_SIZE);

// SaveImage.uFlags
#define MC_SAVE_OPTIONS     0x0002
#define MC_SAVE_RECORDS     0x0004
#define MC_SAVE_PROFILE(n)  (0x8 << (n))    // aProfile[n]
#define MC_SAVE_REPLAY(n)   (0x80 << (n))   // aReplay[n]
#define MC_SAVE_LAST_PROFILE       0x1000          // nLastSavedProfile

extern MCCardState gMCCards[MC_NUM_PORTS][MC_NUM_SLOTS];
extern u8    gbMCCardIOError[8];            // the card in this port had an I/O error: its
                                            // operations fail with -25 until the next start
extern s32   gMCUnreadSlotsPerPort[MC_NUM_PORTS]; // slots per port (1)
extern u8    gbMCMultitapPluggedIn[MC_NUM_PORTS]; // the port has a multitap (0)

// Two save file images, each reached through three pointers. MC_Gc.c allocates them, or borrows
// skalib's scratch memory, and parks them in ARAM between uses. MC.c reads the card into the
// first and builds what it writes in the second.
extern SaveImage* gpMCUserWriteImage; // } the second image
extern SaveImage* gpMCWriteImage; // }
extern SaveImage* gpMCReplayWriteImage; // }
extern SaveImage* gpMCUserReadImage; // } the first image
extern SaveImage* gpMCReadImage; // }
extern SaveImage* gpMCReplayReadImage; // }
extern s32   gMCLastSavedProfile; // SaveImage.nLastSavedProfile of the save loaded (0 when it has none)

// One entry of the list the 'eagm' stream object carries (MC_LoadEAGameListfromStream builds it, 0x4C bytes).
typedef struct MCEagmEntry {
    u8    bFound;               // 0x00  one of the game's saves was found (MC_RecordEATitleByName); cleared
                                //       when the list is loaded
    u8    unk1[3];
    char* pSlusNumbers;         // 0x04  nNumSlusNumbers game codes of 16 characters each, compared with a
                                //       save's
    s32   nNumSlusNumbers;      // 0x08
    char  szName[0x40];         // 0x0C
} MCEagmEntry;
LAYOUT_ASSERT(MCEagmEntry, 0x4C);

extern u32   gMCUnreadEATitlesFound[4]; // a bit per 'eagm' entry, set when MC_RecordEATitleByName marks it
extern u32   gMCCRCTable[256]; // the save checksum's CRC table (MC_FillCRCTable)
extern MCEagmEntry* gpMCEATitles;   // the 'eagm' list (MC_FreeEAGameList frees it)
extern s32   gMCNumEATitles;    // its number of entries
extern u32   gMCSaveAramSize;  // the size parked in ARAM (MC_BUFFER_SIZE + 0x20)
extern u32   gMCSaveAramAddress; // the ARAM address they are parked at (0: none yet)
extern TStreamData* gpMCIconObject;     // the 'MCI ' object (fn_8009EB30)
extern TStreamData* gpMCBannerObject;   // the 'MCB ' object (fn_8009EB38)

// ---- MC_Gc.c ------------------------------------------------------------------------------------

void MC_Init(void);
void MC_DeInit(void);
void MC_Connect(void);
void MC_Disconnect(void);
// The space a save of kind nKind (MC_FileTypeE) needs: compared with
// MCCardState.nFreeBlocks. arg2 is not used.
s32  MC_BlocksNeededForSave(s32 nPort, s32 nSlot, s32 arg2, s32 nKind);
s32  MC_GetTotalBlocksNeeded(s32 nPort, s32 nSlot);
s32  MC_GetSaveFilesNeeded(s32 nPort, s32 nSlot);
s32  fn_8009D50C(s32 nPort, s32 nSlot);     // new files an EA Sports Bio save needs (0 or 1)
s32  MC_FileExists(s32 nPort, s32 nSlot, const char* pName);
s32  MC_MountCard(s32 nPort, s32 nSlot);     // mount the card; 0, or -22 when it was mounted already
s32  MC_UnmountCard(s32 nPort, s32 nSlot);     // unmount it
void fn_8009DCEC(s32 nPort, s32 nSlot);
s32  MC_GotoDirectory(s32 nPort, s32 nSlot, const char* pName);
s32  MC_LoadFile(s32 nPort, s32 nSlot, const char* pName, void* pBuf, s32 nLen);  // read a file
// Fill in the file's comment strings (szGameName, szComment), banner and icon.
void fn_8009E544(char* pGameName, char* pComment, u8* pIcon, u8* pBanner);
// Write a file. pBackupName is not used.
s32  MC_SaveFile(s32 nPort, s32 nSlot, const char* pName, void* pBuf, s32 nLen,
                 const char* pBackupName);
s32  MC_DeleteFile(s32 nPort, s32 nSlot, const char* pName);
s32  fn_8009E918(s32 nPort, s32 nSlot);     // format the card
void MC_RegisterStreamClients(void);
void MC_UnRegisterStreamClients(void);
s32  fn_8009EE28(s32 nPort, s32 nSlot);
u32  fn_8009EF90(void);
void fn_8009F02C(void);             // bring the images back, the first one from ARAM (MC_ParkSaveImages)
// Up to nMax names of the card's files whose name holds pPattern, into apName; how many in pnFound.
s32  MC_FindFiles(s32 nPort, s32 nSlot, const char* pPattern, char** apName, s32 nMax, s32* pnFound);
// Read from open file nFile at the file position, moving it on. arg3 is not used (SFIO_vReadCallback
// passes 0).
s32  MC_ReadFile(s32 nFile, void* pBuf, s32 nLen, s32 arg3);
s32  MC_WriteFile(s32 nFile, void* pBuf, s32 nLen);          // write to open file nFile
s32  MC_SeekFile(s32 nFile, s32 nOffset, u8 bFromStart);    // move the open file's position
s32  MC_FlushFile(void);             // always 0
s32  MC_SetAttributesOnFile(void);             // always 0
s32  MC_GetFreeSpace(s32 nPort, s32 nSlot, s32* pnFreeBytes);   // the card's free space
// The card's free directory entries. pName is not used.
s32  MC_GetNumFreeEntries(s32 nPort, s32 nSlot, const char* pName, s32* pnFreeFiles);
// Open the file noted in gMCCurrentFile (pName only picks the "EASB" extra); its number into pnFile.
s32  MC_OpenFile(s32 nPort, s32 nSlot, const char* pName, u32 uFlags, s32* pnFile);
s32  MC_CloseFile(s32 nFile);        // close open file nFile
// Create pName with nLen bytes, but only when it is "EASB" (the EA Sports Bio's file); any other
// name does nothing and gives 0.
s32  MC_CreateDirectory(s32 nPort, s32 nSlot, const char* pName, s32 nLen);
s32  MC_DeleteDirectory(s32 nPort, s32 nSlot, const char* pName);    // delete the save file

// Look through the card's files for one whose name holds "BASLUS-20572": 0 if there is one, else
// MC_ERR_NOFILE. nSlot is not used.
s32  fn_8009F6A0(s32 nPort, s32 nSlot);
// The card's state as an error code: -4 no card, -1 when uFlags bit 0x08 is clear (a mount sets it;
// a format clears it until it succeeds, and so do a card check that finds the card broken and an
// encoding error from CARDMountAsync), -35 not mounted, else 0.
s32  MC_CheckCardReady(s32 nPort, s32 nSlot);
s32  fn_8009F728(int nPort);        // gbMCCardIOError[nPort] (the menus read it as a whole word)
u8   MC_IsMultitapPluggedIn(int nPort);        // gbMCMultitapPluggedIn[nPort]
void MC_GetMC(MCCardState* pState, int nPort, int nSlot);   // copy out gMCCards[nPort][nSlot]
MCCardState* MC_pGetMC(s32 nPort, s32 nSlot);                 // &gMCCards[nPort][nSlot]
void         MC_ConnectCard(s32 nPort, s32 nSlot);
s32          MC_NumEASaveGames(s32 nPort, s32 nSlot);

// ---- MC.c ---------------------------------------------------------------------------------------

u8   MC_LoadInitialUser(void);             // at boot: MC_LoadLastUser on each card until one succeeds
void MC_OpenONCE(void);

s32  MC_LoadOptionsFromFirstCardFound(void);
s32  MC_DeleteSaveGame(s32 nPort, s32 nSlot);
void MC_FreeEAGameList(void);
void MC_LoadEAGameListfromStream(TStreamData* pObject);    // the 'eagm' handler
void MC_RecordEATitleByName(const char* szGameCode);   // mark the first matching 'eagm' entry
s32  MC_TalleyEATitlesFound(void);                     // how many 'eagm' entries are marked
s32  MC_FormatCard(s32 nPort, s32 nSlot);
s32  fn_800A218C(s32 nPort, s32 nSlot);    // always MC_ERR_NOFILE
s32  fn_800A2194(s32 nPort, s32 nSlot);

// ---- the save file's checksum -------------------------------------------------------

// Whether the data from pData up to pTrailer is a good save: the mark, then the checksum.
u8   MC_SaveGameIsValid(void* pData, SaveTrailer* pTrailer);

// ---- the 'eagm' list and string helpers (MC.c) ----------------------------------------------------

u8    MC_EASaveExists(s32 nEntry);      // gpMCEATitles[nEntry].bFound
char* MC_GetEASaveName(s32 nEntry);      // gpMCEATitles[nEntry].szName
s32   MC_GetNumEATitles(void);            // gMCNumEATitles
s32   fn_800A27F4(void);            // gMCLastSavedProfile
// Copy a string of 16-bit characters into 8-bit ones (and back), nMax characters at most, the
// terminator included. A character above 0xFF becomes 0xAC.
void  MC_ConvertWideCharToChar(const u16* szSrc, char* szDst, s32 nMax);
void  MC_ConvertCharToWideChar(const char* szSrc, u16* szDst, s32 nMax);
s32   MC_LoadOptions(MCCardPos* pPos);
s32   MC_SaveOptions(MCCardPos* pPos);
s32   MC_LoadReplay(MCCardPos* pPos);
s32   MC_SaveReplay(MCCardPos* pPos);
s32   fn_800A0610(s32 nPort, s32 nSlot, s32 nReplay);
s32   fn_800A09EC(MCCardPos* pPos);
s32   MC_LoadUser(MCCardPosStr* pPos);
s32   MC_SaveUser(MCCardPos* pPos);
s32   fn_800A1164(s32 nPort, s32 nSlot, const char* szName, s32 nProfile);
s32   MC_GetUser(s32 nPort, s32 nSlot, s32 nProfile, char* szName);
s32   MC_GetNumUser(MCCardPos* pPos);

// ---- MC_Gc.c's CARD state (the CARD library itself is in core/card.h) ----------------------------

extern CARDFileInfo gMCOpenFiles[127];  // the open files, by file number
extern u8    gMCCardWorkArea[0xA000];   // the CARD library's work area (gpMCCardWorkArea points here)
extern void* gpMCCardWorkArea;  // the CARD library's work area, given to CARDMountAsync
extern CARDStat gMCFoundFiles[127];     // the directory entries MC_FindFiles found
extern s32   gMCNumFoundFiles;  // how many MC_FindFiles found
extern u8    gbMCUnreadSeekFromStart; // the last position move (MC_SeekFile) was from the start
extern s32   gMCCurrentFile;    // the file open through MC_OpenFile (-1: none)
extern s32   gMCFilePosition;   // where the next MC_ReadFile read starts
extern s32   gMCEASBFile;       // the file number of the EA Sports Bio file, when MC_OpenFile opens it
extern s32   gMCUnreadOperationSize; // the size of the operation in progress (fn_8009CB9C)

#endif
