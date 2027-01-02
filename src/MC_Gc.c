// MC_Gc.c: the GameCube side of the memory card code: mounts, checks and formats the cards, reads and
// writes files on them through the CARD library, and keeps what it learns about each card in gMCCards.
// MC.c, the game side, works on top of it.

#include "core/memcard.h"
#include "frontend/fe.h"
#include "core/goaram.h"
#include "core/easb.h"

static void MC_ProcessMountResult(s32 port, s32 slot, s32 nResult);
static void MC_ProcessMountResult_Empty(void);
static void MC_LoadIconCallback(TStreamData* pObject);
static void MC_LoadBannerCallback(TStreamData* pObject);
static void MC_OnBusy(s32 port, s32 slot);
static s32  MC_CardGetStatus(s32 port, s32 slot, s32 nFile, CARDStat* pStat);
static s32  MC_CheckSaveAndBackup(s32 port, s32 slot, const char* name, const char* backup);
static s32  MC_LoadAndCheckSave(s32 port, s32 slot, const char* name);
static s32  MC_LoadAndCheckBackup(s32 port, s32 slot);
static s32  MC_CompareFoundFilesCallback(const void* pFileA, const void* pFileB);

void* gpMCCardWorkArea = gMCCardWorkArea;
u8    gbMCUnreadSeekFromStart = 1;
s32   gMCCurrentFile = -1;

u8    gMCCardWorkArea[CARD_WORKAREA_SIZE];
CARDStat gMCFoundFiles[CARD_MAX_FILE];
CARDFileInfo gMCOpenFiles[CARD_MAX_FILE];

u8    gbMCMultitapPluggedIn[MC_NUM_PORTS];
s32   gMCUnreadSlotsPerPort[MC_NUM_PORTS];
s32   gMCCurrentFileType;
s32   gMCLastSavedProfile;
s32   gMCNumEATitles;
MC_EATITLEINFO_t* gpMCEATitles;
MC_SAVEFILE_t* gpMCReplayReadImage;
MC_SAVEFILE_t* gpMCReadImage;
MC_SAVEFILE_t* gpMCUserReadImage;
MC_SAVEFILE_t* gpMCReplayWriteImage;
MC_SAVEFILE_t* gpMCWriteImage;
MC_SAVEFILE_t* gpMCUserWriteImage;
u8    gbMCCardIOError[8];               // only [0] and [1] are used
s32   gMCEASBFile;
s32   gMCFilePosition;
u32   gMCSaveAramAddress;
u32   gMCSaveAramSize;
TStreamData* gpMCBannerObject;
TStreamData* gpMCIconObject;
s32   gMCUnreadOperationSize;
s32   gMCNumFoundFiles;

// Notes the size of an operation about to start, and how many bytes the CARD library has moved so far.
// Nothing reads either.
static void MC_RecordOperationStart(s32 port, s32 slot, s32 size) {
    gMCCards[port][slot].nUnreadXferStart = CARDGetXferredBytes(port);
    gMCUnreadOperationSize = size;
}

// Takes the ARAM the first save file image is parked in, and allocates both images; MC_ParkSaveImages then
// copies the first to the ARAM and frees both until a card is mounted.
void MC_Init(void) {
    gMCSaveAramSize = MC_SAVE_ARAM_SIZE;
    if (gMCSaveAramAddress == 0) {
        gMCSaveAramAddress = GoARAM_Alloc(MC_SAVE_ARAM_SIZE);
    }
    gpMCReadImage = Circular_MemAllocFunc(MC_BUFFER_SIZE, MEMTYPE_HIGH, 0x20, "MC_Gc.c", 129);
    gpMCUserReadImage = gpMCReadImage;
    gpMCReplayReadImage = gpMCReadImage;
    gpMCWriteImage = Circular_MemAllocFunc(MC_BUFFER_SIZE, MEMTYPE_HIGH, 0x20, "MC_Gc.c", 133);
    gpMCUserWriteImage = gpMCWriteImage;
    gpMCReplayWriteImage = gpMCWriteImage;
    MC_ParkSaveImages();
}

// Frees the icon and banner objects, the list of EA's games and the ARAM, and the first save file image when
// the images are not parked.
void MC_DeInit(void) {
    if (gpMCIconObject != NULL) {
        Circular_MemFreeFunc(gpMCIconObject);
        gpMCIconObject = NULL;
    }
    if (gpMCBannerObject != NULL) {
        Circular_MemFreeFunc(gpMCBannerObject);
        gpMCBannerObject = NULL;
    }
    MC_FreeEAGameList();
    if (gpMCReadImage != NULL) {
        Circular_MemFreeFunc(gpMCReadImage);
        gpMCReplayReadImage = NULL;
        gpMCUserReadImage = NULL;
        gpMCReadImage = NULL;
    }
    if (gMCSaveAramAddress != 0) {
        GoARAM_Free(gMCSaveAramAddress);
        gMCSaveAramAddress = 0;
    }
}

// Starts the card work from scratch: one slot a port, no multitap and no I/O error noted; then looks at the
// card in each port.
void MC_Connect(void) {
    int port;
    gbMCMultitapPluggedIn[0] = 0;
    gbMCMultitapPluggedIn[1] = 0;
    gMCUnreadSlotsPerPort[0] = 1;
    gMCUnreadSlotsPerPort[1] = 1;
    gbMCCardIOError[0] = 0;
    gbMCCardIOError[1] = 0;
    for (port = 0; port < MC_NUM_PORTS; port++) {
        MC_RefreshCardState(port, 0);
    }
}

// Ends the card work MC_Connect or MC_ConnectCard started. Empty on the GameCube.
void MC_Disconnect(void) {
}

// Looks at one card, so that what gMCCards says about it is fresh; the menus and the round's screens call
// it before they ask about a card.
void MC_ConnectCard(s32 port, s32 slot) {
    MC_RefreshCardState(port, slot);
}

// Renames file pOldName on the card to pNewName.
static s32 MC_CardRename(s32 port, s32 slot, const char* pOldName, const char* pNewName) {
    int nChan = port;
    s32 nResult;
    CARDRenameAsync(nChan, pOldName, pNewName, NULL);
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        MC_OnBusy(port, slot);
        GO_vMinimalMainLoop();
        Gaud_Cycle();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_NOFILE:
        return MC_ERR_NOFILE;
    case CARD_RESULT_NOPERM:
        return MC_ERR_NOPERM;
    case CARD_RESULT_EXIST:
        return MC_ERR_EXIST;
    case CARD_RESULT_NAMETOOLONG:
        return MC_ERR_NAMETOOLONG;
    case CARD_RESULT_IOERROR:
        gMCCards[port][slot].uFlags |= MC_CARD_IOERROR;
        return MC_ERR_IOERROR;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

// Opens file name on the card into pFile.
static s32 MC_CardOpen(int port, s32 slot, const char* name, CARDFileInfo* pFile) {
    s32 nResult;
    int nChan = port;
    do {
        Gaud_Cycle();
        nResult = CARDOpen(nChan, name, pFile);
        GO_vMinimalMainLoop();
    } while (nResult == CARD_RESULT_BUSY);
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[nChan][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_NOFILE:
        return MC_ERR_NOFILE;
    case CARD_RESULT_NOPERM:
        return MC_ERR_NOPERM;
    case CARD_RESULT_BROKEN:
        gMCCards[nChan][slot].uFlags |= MC_CARD_BROKEN;
        return MC_ERR_BROKEN;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

static s32 MC_CardClose(s32 port, s32 slot, CARDFileInfo* pFile) {
    s32 nResult;
    do {
        Gaud_Cycle();
        nResult = CARDClose(pFile);
        GO_vMinimalMainLoop();
    } while (nResult == CARD_RESULT_BUSY);
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

// Looks whether there is a memory card in the port, and notes its size and sector size.
static s32 MC_CardProbe(s32 port, s32 slot) {
    s32 nMemSize;
    s32 nSectorSize;
    s32 nResult;
    gMCCards[port][slot].nSectorSize = 0;
    gMCCards[port][slot].nMemSize = 0;
    gMCCards[port][slot].uFlags |= MC_CARD_PRESENT;
    do {
        Gaud_Cycle();
        nResult = CARDProbeEx(port, &nMemSize, &nSectorSize);
        GO_vMinimalMainLoop();
    } while (nResult == CARD_RESULT_BUSY);
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_WRONGDEVICE:
        gMCCards[port][slot].uFlags |= MC_CARD_WRONGDEVICE;
        return MC_ERR_WRONGDEVICE;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        gMCCards[port][slot].nSectorSize = nSectorSize;
        gMCCards[port][slot].nMemSize = nMemSize;
        return 0;
    }
}

// The blocks a save of kind eType needs on the card: 0 when its file is there, else the save file's or the
// EA Sports Bio's size. With no card noted in the slot, or port and slot -1, it is the save file's size
// for every kind; with a card that cannot be looked at or mounted it is 0. Mounts the card for the look if
// needed, and leaves it mounted: only a backup on the card, which the game never writes, gets it
// unmounted. id is not used.
s32 MC_BlocksNeededForSave(s32 port, s32 slot, s32 id, MC_FileTypeE eType) {
    u32 uFlags = gMCCards[port][slot].uFlags;
    u32 bMounted = (uFlags & MC_CARD_MOUNTED) != 0;
    s32 nResult;
    if (port == -1 && slot == -1) return MC_SAVE_NUM_BLOCKS;
    if (!(uFlags & MC_CARD_PRESENT)) return MC_SAVE_NUM_BLOCKS;
    if (MC_CardProbe(port, slot) != 0) return 0;
    if (!bMounted && MC_MountCard(port, slot) != 0) return 0;
    switch (eType) {
    case MC_FILETYPE_OPTIONS:
    case MC_FILETYPE_USER:
    case MC_FILETYPE_REPLAY:
        nResult = MC_FileExists(port, slot, MC_FILE_NAME);
        break;
    case MC_FILETYPE_EASBIO:
        nResult = MC_FileExists(port, slot, EASB_FILE_NAME);
        break;
    default:
        nResult = MC_ERR_NOFILE;
        break;
    }
    if (nResult != 0) {
        switch (eType) {
        case MC_FILETYPE_OPTIONS:
        case MC_FILETYPE_USER:
        case MC_FILETYPE_REPLAY:
            return MC_SAVE_NUM_BLOCKS;
        case MC_FILETYPE_EASBIO:
            return EASBio_GetNumBlocks();
        default:
            return 0;
        }
    }
    switch (eType) {
    case MC_FILETYPE_OPTIONS:
    case MC_FILETYPE_USER:
    case MC_FILETYPE_REPLAY:
        if (MC_FileExists(port, slot, MC_BACKUP_NAME) != 0) return 0;
        break;
    case MC_FILETYPE_EASBIO:
        return 0;
    }
    if (!bMounted && MC_UnmountCard(port, slot) != 0) return 0;
    return 0;
}

// The blocks the save file and the EA Sports Bio need together on the card.
s32 MC_GetTotalBlocksNeeded(s32 port, s32 slot) {
    MC_ArgsMemoryRequiredT card;
    s32 nCount = 0;
    card.nPort = port;
    card.nSlot = slot;
    nCount += MC_BlocksNeededForSave(port, slot, 0, MC_FILETYPE_OPTIONS);
    nCount += EASBio_MCMemoryRequired(&card);
    return nCount;
}

// How many new files a save of the game needs on the card: 1 when the save file or its backup is not
// there, or there is no card, else 0 (also with a card that cannot be looked at or mounted). The game
// never writes the backup, so a card that can be read always gives 1. Mounts the card for the look if
// needed, and leaves it mounted when the answer is 1.
s32 MC_GetSaveFilesNeeded(s32 port, s32 slot) {
    u32 uFlags = gMCCards[port][slot].uFlags;
    u32 bMounted = (uFlags & MC_CARD_MOUNTED) != 0;
    if (port == -1 && slot == -1) return 1;
    if (!(uFlags & MC_CARD_PRESENT)) return 1;
    if (MC_CardProbe(port, slot) != 0) return 0;
    if (!bMounted && MC_MountCard(port, slot) != 0) return 0;
    if (MC_FileExists(port, slot, MC_FILE_NAME) != 0) return 1;
    if (MC_FileExists(port, slot, MC_BACKUP_NAME) != 0) return 1;
    if (!bMounted && MC_UnmountCard(port, slot) != 0) return 0;
    return 0;
}

// How many new files a save of the EA Sports Bio needs on the card: 1 when its file is not there, or there
// is no card, else 0 (also with a card that cannot be looked at or mounted). Mounts the card for the look
// if needed, and leaves it mounted when the answer is 1.
s32 MC_GetEASBFilesNeeded(s32 port, s32 slot) {
    u32 uFlags = gMCCards[port][slot].uFlags;
    u32 bMounted = (uFlags & MC_CARD_MOUNTED) != 0;
    if (port == -1 && slot == -1) return 1;
    if (!(uFlags & MC_CARD_PRESENT)) return 1;
    if (MC_CardProbe(port, slot) != 0) return 0;
    if (!bMounted && MC_MountCard(port, slot) != 0) return 0;
    if (MC_FileExists(port, slot, EASB_FILE_NAME) != 0) return 1;
    if (!bMounted && MC_UnmountCard(port, slot) != 0) return 0;
    return 0;
}

// 0 when file name is on the card, tried by opening and closing it, else why it does not open. The EA
// Sports Bio's file is looked for by EASportsBio.c, in port 0 whatever port was asked about;
// MC_ERR_CANNOTREOPEN, MC_ERR_WRONGFILE and MC_ERR_BADDATA (most of that library's errors) count as there.
s32 MC_FileExists(s32 port, s32 slot, const char* name) {
    CARDFileInfo file;
    s32 nResult;
    nResult = MC_CheckCardReady(port, slot);
    if (nResult != 0) return nResult;
    if (strcmp(EASB_FILE_NAME, name) == 0) {
        nResult = EASBio_MCCheckFile(0, 0);
        if (nResult == MC_ERR_CANNOTREOPEN || nResult == MC_ERR_WRONGFILE || nResult == MC_ERR_BADDATA) {
            nResult = 0;
        }
        return nResult;
    }
    nResult = MC_CardOpen(port, slot, name, &file);
    if (nResult == 0) {
        nResult = MC_CardClose(port, slot, &file);
    }
    return nResult;
}

// 0 when the save file or its backup is on the card.
static s32 MC_SaveOrBackupExists(s32 port, s32 slot) {
    s32 nResult = MC_FileExists(port, slot, MC_FILE_NAME);
    if (nResult != 0) {
        nResult = MC_FileExists(port, slot, MC_BACKUP_NAME);
    }
    return nResult;
}

// The CARD library calls it when a mounted card is pulled out: the card is no longer mounted.
static void MC_CardDetachCallback(s32 port, s32 nResult) {
    if (nResult == CARD_RESULT_NOCARD) {
        gMCCards[port][0].uFlags &= ~MC_CARD_MOUNTED;
    }
}

// Mounts the card, checks its file system, and notes its free space and free directory entries. A card
// that was mounted already is unmounted first, and the answer is then MC_ERR_MOUNTED, not 0. The card's
// flags start again from present and formatted, and bFormatIOError from 0, but it is put back when the
// card turns out broken. On success the save file images are brought back from ARAM. A card with an I/O
// error noted is left alone.
s32 MC_MountCard(s32 port, s32 slot) {
    int nChan;
    s32 nFreeBytes;
    s32 nFreeFiles;
    u16 uEncoding;
    u32 bWasMounted = 0;
    u8 bFormatIOError;
    s32 nResult;
    if (gbMCCardIOError[port] != 0) return MC_ERR_IOERROR;
    nChan = port;
    bFormatIOError = gMCCards[port][slot].bFormatIOError;
    gMCCards[port][slot].bFormatIOError = 0;
    nResult = MC_CardProbe(nChan, slot);
    if (nResult != 0) return nResult;
    if (gMCCards[port][slot].uFlags & MC_CARD_MOUNTED) {
        nResult = MC_UnmountCard(port, slot);
        if (nResult != 0) return nResult;
        bWasMounted = 1;
    }
    MC_RecordOperationStart(port, slot, CARD_WORKAREA_SIZE);
    gMCCards[port][slot].nFreeBlocks = 0;
    gMCCards[port][slot].uFlags = 0;
    gMCCards[port][slot].uFlags |= MC_CARD_PRESENT | MC_CARD_FORMATTED;
    CARDMountAsync(nChan, gpMCCardWorkArea, MC_CardDetachCallback, NULL);
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        Gaud_Cycle();
        MC_OnBusy(port, slot);
        GO_vMinimalMainLoop();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_WRONGDEVICE:
        gMCCards[port][slot].uFlags |= MC_CARD_WRONGDEVICE;
        return MC_ERR_WRONGDEVICE;
    case CARD_RESULT_NOCARD:
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_IOERROR:
        gMCCards[port][slot].uFlags |= MC_CARD_IOERROR;
        return MC_ERR_IOERROR;
    case CARD_RESULT_ENCODING:
        gMCCards[port][slot].uFlags |= MC_CARD_MOUNTED;
        gMCCards[port][slot].uFlags |= MC_CARD_ENCODING;
        gMCCards[port][slot].uFlags &= ~MC_CARD_FORMATTED;
        return MC_ERR_ENCODING;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
    case CARD_RESULT_BROKEN:        // the check below finds out
        break;
    }
    CARDCheckAsync(nChan, NULL);
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        Gaud_Cycle();
        MC_OnBusy(port, slot);
        GO_vMinimalMainLoop();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_IOERROR:
        gMCCards[port][slot].uFlags |= MC_CARD_IOERROR;
        return MC_ERR_IOERROR;
    case CARD_RESULT_ENCODING:
        gMCCards[port][slot].uFlags |= MC_CARD_MOUNTED;
        gMCCards[port][slot].uFlags |= MC_CARD_ENCODING;
        return MC_ERR_ENCODING;
    case CARD_RESULT_BROKEN:
        gMCCards[port][slot].uFlags |= MC_CARD_MOUNTED;
        gMCCards[port][slot].uFlags &= ~MC_CARD_FORMATTED;
        gMCCards[port][slot].uFlags |= MC_CARD_BROKEN;
        gMCCards[port][slot].bFormatIOError = bFormatIOError;
        return MC_ERR_BROKEN;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        break;
    }
    switch (CARDGetEncoding(nChan, &uEncoding)) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_READY:
        if (uEncoding != CARD_ENCODE_ANSI) {
            gMCCards[port][slot].uFlags |= MC_CARD_ENCODING;
        }
        break;
    case CARD_RESULT_WRONGDEVICE:
    default:
        return MC_ERR_UNKNOWN;
    }
    switch (CARDFreeBlocks(nChan, &nFreeBytes, &nFreeFiles)) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_BROKEN:
        gMCCards[port][slot].uFlags |= MC_CARD_BROKEN;
        gMCCards[port][slot].bFormatIOError = bFormatIOError;
        return MC_ERR_BROKEN;
    case CARD_RESULT_READY:
        // in whole sectors, rounded up
        gMCCards[port][slot].nFreeBlocks = (gMCCards[port][slot].nSectorSize - 1 + nFreeBytes)
                                               / gMCCards[port][slot].nSectorSize;
        gMCCards[port][slot].nFreeFiles = nFreeFiles;
        break;
    default:
        return MC_ERR_UNKNOWN;
    }
    MC_OnBusy(port, slot);
    gMCCards[port][slot].uFlags |= MC_CARD_MOUNTED;
    MC_UnparkSaveImages();
    return bWasMounted ? MC_ERR_MOUNTED : 0;
}

// Unmounts the card if it is mounted, and parks the save file images in ARAM unless the unmount failed.
s32 MC_UnmountCard(s32 port, s32 slot) {
    s32 nResult;
    int nChan;
    if (gMCCards[port][slot].uFlags & MC_CARD_MOUNTED) {
        gMCCards[port][slot].uFlags &= ~MC_CARD_MOUNTED;
        nChan = port;
        do {
            Gaud_Cycle();
            nResult = CARDUnmount(nChan);
            GO_vMinimalMainLoop();
        } while (nResult == CARD_RESULT_BUSY);
        switch (nResult) {
        case CARD_RESULT_FATAL_ERROR:
            return MC_ERR_FATAL;
        case CARD_RESULT_NOCARD:
            gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
            return MC_ERR_NOCARD;
        case CARD_RESULT_READY:
            break;
        default:
            return MC_ERR_UNKNOWN;
        }
    }
    MC_ParkSaveImages();
    return 0;
}

// Notes an I/O error in a mount's result (gbMCCardIOError), after which mounts, loads and deletes on that
// card fail at once.
static void MC_ProcessMountResult(s32 port, s32 slot, s32 nResult) {
    MC_ProcessMountResult_Empty();
    switch (nResult) {
    case MC_ERR_LIMIT:
    case MC_ERR_FATAL:
    case MC_ERR_EXIST:
    case MC_ERR_WRONGDEVICE:
    case MC_ERR_ENCODING:
    case MC_ERR_UNKNOWN:
    case MC_ERR_CANCELED:
    case MC_ERR_NOENT:
    case MC_ERR_BROKEN:
    case MC_ERR_NOPERM:
    case MC_ERR_MOUNTED:
    case MC_ERR_BADDATA:
    case MC_ERR_NOFILE:
    case MC_ERR_NAMETOOLONG:
    case MC_ERR_INSSPACE:
    case MC_ERR_NOCARD:
        break;
    case MC_ERR_IOERROR:
        gbMCCardIOError[port] = 1;
        break;
    }
}

static void MC_ProcessMountResult_Empty(void) {
}

// Mounts the card and unmounts it again, which notes its state in gMCCards.
void MC_RefreshCardState(s32 port, s32 slot) {
    s32 nResult = MC_MountCard(port, slot);
    MC_ProcessMountResult(port, slot, nResult);
    MC_UnmountCard(port, slot);
}

// 0 when the card can be used and holds the save file or its backup. directory is not used.
s32 MC_GotoDirectory(s32 port, s32 slot, const char* directory) {
    s32 nResult = MC_CheckCardReady(port, slot);
    if (nResult != 0) return nResult;
    return MC_SaveOrBackupExists(port, slot);
}

// Reads size bytes, from the start, of file name on the card into data. Gives MC_ERR_BADDATA for a file
// whose directory entry does not put the comment and the images where the game's saves have them. A card
// with an I/O error noted is left alone.
s32 MC_LoadFile(s32 port, s32 slot, const char* name, void* data, s32 size) {
    CARDFileInfo file;
    CARDStat stat;
    int nChan;
    s32 nResult;
    if (gbMCCardIOError[port] != 0) return MC_ERR_IOERROR;
    nResult = MC_CheckCardReady(port, slot);
    if (nResult != 0) return nResult;
    nResult = MC_CardProbe(port, slot);
    if (nResult != 0) return nResult;
    nResult = MC_CardOpen(port, slot, name, &file);
    if (nResult != 0) return nResult;
    MC_RecordOperationStart(port, slot, size);
    CARDReadAsync(&file, data, size, 0, NULL);
    nChan = port;
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        Gaud_Cycle();
        MC_OnBusy(port, slot);
        GO_vMinimalMainLoop();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        MC_CardClose(port, slot, &file);
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        MC_CardClose(port, slot, &file);
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_NOFILE:
        MC_CardClose(port, slot, &file);
        return MC_ERR_NOFILE;
    case CARD_RESULT_LIMIT:
        MC_CardClose(port, slot, &file);
        return MC_ERR_LIMIT;
    case CARD_RESULT_CANCELED:
        MC_CardClose(port, slot, &file);
        return MC_ERR_CANCELED;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        nResult = MC_CardGetStatus(port, slot, file.fileNo, &stat);
        if (nResult != 0) return nResult;
        if (stat.iconAddr != CARD_COMMENT_SIZE || stat.commentAddr != 0) {
            MC_CardClose(port, slot, &file);
            return MC_ERR_BADDATA;
        }
        nResult = MC_CardClose(port, slot, &file);
        if (nResult != 0) return nResult;
        return 0;
    }
}

// Creates file name, size bytes long, on the card and opens it into pFile.
static s32 MC_CardCreate(s32 port, s32 slot, const char* name, u32 size, CARDFileInfo* pFile) {
    int nChan = port;
    s32 nResult;
    CARDCreateAsync(nChan, name, size, pFile, NULL);
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        Gaud_Cycle();
        MC_OnBusy(port, slot);
        GO_vMinimalMainLoop();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_EXIST:
        return MC_ERR_EXIST;
    case CARD_RESULT_NOENT:
        return MC_ERR_NOENT;
    case CARD_RESULT_INSSPACE:
        return MC_ERR_INSSPACE;
    case CARD_RESULT_NAMETOOLONG:
        return MC_ERR_NAMETOOLONG;
    case CARD_RESULT_IOERROR:
        gMCCards[port][slot].uFlags |= MC_CARD_IOERROR;
        return MC_ERR_IOERROR;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

// Writes size bytes from data to open file pFile at nOffset.
static s32 MC_CardWrite(s32 port, s32 slot, CARDFileInfo* pFile, const void* data, s32 size, s32 nOffset) {
    int nChan = port;
    s32 nResult;
    CARDWriteAsync(pFile, data, size, nOffset, NULL);
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        Gaud_Cycle();
        MC_OnBusy(port, slot);
        GO_vMinimalMainLoop();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_NOFILE:
        return MC_ERR_NOFILE;
    case CARD_RESULT_NOPERM:
        return MC_ERR_NOPERM;
    case CARD_RESULT_IOERROR:
        gMCCards[port][slot].uFlags |= MC_CARD_IOERROR;
        return MC_ERR_IOERROR;
    case CARD_RESULT_LIMIT:
        return MC_ERR_LIMIT;
    case CARD_RESULT_CANCELED:
        return MC_ERR_CANCELED;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

// Reads the directory entry of file nFile into pStat.
static s32 MC_CardGetStatus(s32 port, s32 slot, s32 nFile, CARDStat* pStat) {
    s32 nResult;
    int nChan = port;
    int nFileNo = nFile;
    do {
        Gaud_Cycle();
        nResult = CARDGetStatus(nChan, nFileNo, pStat);
        GO_vMinimalMainLoop();
    } while (nResult == CARD_RESULT_BUSY);
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[nChan][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_NOFILE:
        return MC_ERR_NOFILE;
    case CARD_RESULT_NOPERM:
        return MC_ERR_NOPERM;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

// Makes pStat the directory entry of file nFile.
static s32 MC_CardSetStatus(s32 port, s32 slot, s32 nFile, CARDStat* pStat) {
    int nChan = port;
    s32 nResult;
    CARDSetStatus(nChan, nFile, pStat);
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        Gaud_Cycle();
        GO_vMinimalMainLoop();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_NOFILE:
        return MC_ERR_NOFILE;
    case CARD_RESULT_NOPERM:
        return MC_ERR_NOPERM;
    case CARD_RESULT_IOERROR:
        gMCCards[port][slot].uFlags |= MC_CARD_IOERROR;
        return MC_ERR_IOERROR;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

// Describes the save file's images in the directory entry of open file pFile: the comment at the start of
// the file, the banner and the one icon after it, both RGB5A3, and the icon shown slowly.
static s32 MC_SetIconAndBanner(s32 port, s32 slot, CARDFileInfo* pFile) {
    CARDStat stat;
    s32 nFile = pFile->fileNo;
    s32 nResult = MC_CardGetStatus(port, slot, nFile, &stat);
    if (nResult != 0) return nResult;
    stat.commentAddr = 0;
    stat.iconAddr = CARD_COMMENT_SIZE;
    CARDSetIconFormat(&stat, 0, CARD_STAT_ICON_RGB5A3);
    CARDSetBannerFormat(&stat, CARD_STAT_BANNER_RGB5A3);
    CARDSetIconSpeed(&stat, 0, CARD_STAT_SPEED_SLOW);
    CARDSetIconAnim(&stat, CARD_STAT_ANIM_LOOP);
    nResult = MC_CardSetStatus(port, slot, nFile, &stat);
    if (nResult != 0) return nResult;
    return 0;
}

// Fills in the start of a save file: its two comment lines, the game's name and "Users and Options", and
// the icon and the banner from the stream's objects, each unless its pointer is NULL.
void MC_FillSaveFileHeader(char* szGameName, char* szComment, u8* pIcon, u8* pBanner) {
    memset(szGameName, 0, CARD_COMMENT_LINE_SIZE);
    memset(szComment, 0, CARD_COMMENT_LINE_SIZE);
    strcpy(szGameName, "Tiger Woods PGA Tour 2004");
    strcpy(szComment, "Users and Options");
    if (pIcon != NULL) {
        memcpy(pIcon, gpMCIconObject->pData, gpMCIconObject->uSize);
    }
    if (pBanner != NULL) {
        memcpy(pBanner, gpMCBannerObject->pData, gpMCBannerObject->uSize);
    }
}

// Writes size bytes from data to file name on the card, creating it when it is not there, describes its
// images, and loads the save file back to check it. backup is not used: no backup is written.
s32 MC_SaveFile(s32 port, s32 slot, const char* name, void* data, s32 size,
                const char* backup) {
    CARDFileInfo file;
    s32 nResult;
    nResult = MC_CheckCardReady(port, slot);
    if (nResult != 0) return nResult;
    nResult = MC_CardProbe(port, slot);
    if (nResult != 0) return nResult;
    MC_RecordOperationStart(port, slot, size + 3 * MC_SECTOR_SIZE);
    nResult = MC_CardOpen(port, slot, name, &file);
    if (nResult == MC_ERR_NOFILE) {
        nResult = MC_CardCreate(port, slot, name, size, &file);
        if (nResult != 0) return nResult;
    } else if (nResult != 0) {
        return nResult;
    }
    nResult = MC_CardWrite(port, slot, &file, data, size, 0);
    if (nResult != 0) {
        MC_CardClose(port, slot, &file);
        return nResult;
    }
    nResult = MC_SetIconAndBanner(port, slot, &file);
    if (nResult != 0) return nResult;
    nResult = MC_CardClose(port, slot, &file);
    if (nResult != 0) return nResult;
    nResult = MC_CheckSaveAndBackup(port, slot, name, NULL);
    if (nResult != 0) return nResult;
    return 0;
}

// Deletes file name from the card; the EA Sports Bio's by its number (gMCEASBFile). 0 with no name. A card
// with an I/O error noted is left alone.
s32 MC_DeleteFile(s32 port, s32 slot, const char* name) {
    int nChan;
    s32 nResult;
    if (name == NULL) return 0;
    if (gbMCCardIOError[port] != 0) return MC_ERR_IOERROR;
    nResult = MC_CheckCardReady(port, slot);
    if (nResult != 0) return nResult;
    nChan = port;
    nResult = MC_CardProbe(port, slot);
    if (nResult != 0) return nResult;
    MC_RecordOperationStart(port, slot, MC_BUFFER_SIZE + 2 * MC_SECTOR_SIZE);
    if (strcmp(EASB_FILE_NAME, name) == 0) {
        CARDFastDeleteAsync(nChan, gMCEASBFile, NULL);
    } else {
        CARDDeleteAsync(nChan, name, NULL);
    }
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        Gaud_Cycle();
        MC_OnBusy(port, slot);
        GO_vMinimalMainLoop();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_NOFILE:
        return MC_ERR_NOFILE;
    case CARD_RESULT_NOPERM:
        return MC_ERR_NOPERM;
    case CARD_RESULT_IOERROR:
        gMCCards[port][slot].uFlags |= MC_CARD_IOERROR;
        return MC_ERR_IOERROR;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

// Formats the card, which must be there and mounted. An I/O error is also noted in bFormatIOError, which
// the start-up screens ask for.
s32 MC_FormatCard_Gc(s32 port, s32 slot) {
    s32 nResult;
    int nChan;
    if (!(gMCCards[port][slot].uFlags & MC_CARD_PRESENT)) return MC_ERR_NOTPRESENT;
    if (!(gMCCards[port][slot].uFlags & MC_CARD_MOUNTED)) return MC_ERR_NOTMOUNTED;
    nChan = port;
    nResult = MC_CardProbe(nChan, slot);
    if (nResult != 0) return nResult;
    gMCCards[port][slot].uFlags &= ~MC_CARD_FORMATTED;
    MC_RecordOperationStart(port, slot, gMCCards[port][slot].nMemSize + CARD_WORKAREA_SIZE);
    CARDFormatAsync(nChan, NULL);
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        Gaud_Cycle();
        MC_OnBusy(port, slot);
        GO_vMinimalMainLoop();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[port][slot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_IOERROR:
        gMCCards[port][slot].uFlags |= MC_CARD_IOERROR;
        gMCCards[port][slot].bFormatIOError = 1;
        return MC_ERR_IOERROR;
    case CARD_RESULT_READY:
        gMCCards[port][slot].uFlags |= MC_CARD_FORMATTED;
        break;
    default:
        return MC_ERR_UNKNOWN;
    }
    return 0;
}

// Takes three kinds of object from the stream: the save file's icon ('MCI ') and banner ('MCB '), and the
// list of EA's games ('eagm').
void MC_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('MCI ', MC_LoadIconCallback);
    Stream_RegisterLoadChunkCallback('MCB ', MC_LoadBannerCallback);
    Stream_RegisterLoadChunkCallback('eagm', MC_LoadEAGameListfromStream);
}

void MC_UnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('MCI ');
    Stream_UnregisterLoadChunkCallback('MCB ');
    Stream_UnregisterLoadChunkCallback('eagm');
}

static void MC_LoadIconCallback(TStreamData* pObject) {
    gpMCIconObject = pObject;
}

static void MC_LoadBannerCallback(TStreamData* pObject) {
    gpMCBannerObject = pObject;
}

// Called while the CARD library works. Empty.
static void MC_OnBusy(s32 port, s32 slot) {
}

// Looks at every file on the card, marks the EA games whose codes the files carry, and gives how many are
// marked; or a card error. Mounts the card for the look if needed.
s32 MC_NumEASaveGames(s32 port, s32 slot) {
    CARDStat stat;
    char szGameCode[sizeof(stat.gameName) + 1];
    s32 nMount;
    int i;
    s32 nResult;
    nMount = MC_MountCard(port, slot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(port, slot);
    if (nResult == 0) {
        nResult = MC_CardProbe(port, slot);
        if (nResult == 0) {
            for (i = 0; i < CARD_MAX_FILE; i++) {
                nResult = MC_CardGetStatus(port, slot, i, &stat);
                if (nResult == 0) {
                    strncpy(szGameCode, stat.gameName, sizeof(stat.gameName));
                    szGameCode[sizeof(stat.gameName)] = '\0';
                    MC_RecordEATitleByName(szGameCode);
                }
            }
        }
    }
    if (nMount == 0) {
        MC_UnmountCard(port, slot);
    }
    if (nResult == 0 || nResult == MC_ERR_NOFILE) return MC_TalleyEATitlesFound();
    return nResult;
}

// Makes file backup the save file name: deletes name when it is there, loads and checks the backup, and
// renames it to name. A bad backup is deleted (MC_ERR_BADBACKUP). MC_ERR_NOBACKUP when there is none.
// Never runs in play, as the game writes no backup.
static s32 MC_RestoreBackup(s32 port, s32 slot, const char* name, const char* backup) {
    s32 nResult = MC_FileExists(port, slot, backup);
    if (nResult == 0) {
        if (MC_FileExists(port, slot, name) == 0) {
            nResult = MC_DeleteFile(port, slot, name);
            if (nResult != 0) return nResult;
        }
        nResult = MC_LoadAndCheckBackup(port, slot);
        if (nResult == 0) return MC_CardRename(port, slot, backup, name);
        if (nResult == MC_ERR_BADDATA) {
            nResult = MC_DeleteFile(port, slot, backup);
            return (nResult != 0) ? nResult : MC_ERR_BADBACKUP;
        }
        return nResult;
    }
    return (nResult != MC_ERR_NOFILE) ? nResult : MC_ERR_NOBACKUP;
}

// Loads the save file and its backup in turn into the first image, and checks them. 0 with a good save
// file, and a backup is then deleted; a good backup with no good save file takes its place. MC_ERR_BADDATA
// when one is bad and the other is bad or missing, else the save file's error. The game never writes a
// backup, so in practice the answer is the save file's own. name and backup are not used.
static s32 MC_CheckSaveAndBackup(s32 port, s32 slot, const char* name, const char* backup) {
    s32 nMain = MC_LoadAndCheckSave(port, slot, MC_FILE_NAME);
    s32 nBackup = MC_LoadAndCheckSave(port, slot, MC_BACKUP_NAME);
    if ((nMain == MC_ERR_BADDATA && nBackup == MC_ERR_BADDATA) ||
        (nMain == MC_ERR_NOFILE && nBackup == MC_ERR_BADDATA) ||
        (nMain == MC_ERR_BADDATA && nBackup == MC_ERR_NOFILE)) {
        return MC_ERR_BADDATA;
    }
    if (nMain == 0) {
        if (nBackup != MC_ERR_NOFILE) {
            MC_DeleteFile(port, slot, MC_BACKUP_NAME);
        }
        return 0;
    }
    if (nBackup == 0) {
        nMain = MC_RestoreBackup(port, slot, MC_FILE_NAME, MC_BACKUP_NAME);
    }
    return nMain;
}

// Mounts the card, checks the save file and its backup (MC_CheckSaveAndBackup), and unmounts the card if
// it was not mounted before. A card that fails MC_CheckCardReady is left mounted.
s32 MC_CheckSaveGame_WithRestore(s32 port, s32 slot) {
    s32 nMount;
    s32 nResult;
    nMount = MC_MountCard(port, slot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(port, slot);
    if (nResult != 0) return nResult;
    nResult = MC_CheckSaveAndBackup(port, slot, MC_FILE_NAME, MC_BACKUP_NAME);
    if (nMount == 0) {
        MC_UnmountCard(port, slot);
    }
    return nResult;
}

// Loads file name into the first image: 0 when it is a good save, MC_ERR_BADDATA when it is not, or why it
// could not be read.
static s32 MC_LoadAndCheckSave(s32 port, s32 slot, const char* name) {
    s32 nResult = MC_GotoDirectory(port, slot, MC_DIR_NAME);
    if (nResult == 0) {
        nResult = MC_LoadFile(port, slot, name, gpMCReadImage, MC_BUFFER_SIZE);
        if (nResult == 0) {
            if (MC_SaveGameIsValid(gpMCReadImage, &gpMCReadImage->trailer)) return 0;
            return MC_ERR_BADDATA;
        }
    }
    return nResult;
}

static s32 MC_LoadAndCheckBackup(s32 port, s32 slot) {
    return MC_LoadAndCheckSave(port, slot, MC_BACKUP_NAME);
}

// The bytes skalib.c lends for each save file image.
u32 MC_GetSaveAramSize(void) {
    return gMCSaveAramSize;
}

// Copies the first save file image to ARAM and gives up the memory of both: while a hole is played it is
// skalib.c's clip bank memory and gets its clips back, else it is freed. The second image's contents are
// lost.
void MC_ParkSaveImages(void) {
    if (gpMCReadImage != NULL) {
        gMCSaveAramSize = MC_SAVE_ARAM_SIZE;
        GoARAM_WaitTransfer(GoARAM_CopyToAram(gpMCReadImage, gMCSaveAramAddress, gMCSaveAramSize));
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            Skalib_ReclaimBankMemory(0);
            Skalib_ReclaimBankMemory(1);
        } else {
            Circular_MemFreeFunc(gpMCReadImage);
            Circular_MemFreeFunc(gpMCWriteImage);
        }
        gpMCReadImage = NULL;
        gpMCReplayReadImage = NULL;
        gpMCUserReadImage = NULL;
        gpMCWriteImage = NULL;
        gpMCReplayWriteImage = NULL;
        gpMCUserWriteImage = NULL;
    }
}

// Takes memory for the two save file images, clip bank memory lent by skalib.c while a hole is played, and
// copies the first back from ARAM. The second is not filled.
void MC_UnparkSaveImages(void) {
    if (gpMCReadImage == NULL) {
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            gpMCReadImage = gpMCReplayReadImage = gpMCUserReadImage =
                (MC_SAVEFILE_t*)Skalib_LendBankMemory(0);
            gpMCWriteImage = gpMCReplayWriteImage = gpMCUserWriteImage =
                (MC_SAVEFILE_t*)Skalib_LendBankMemory(1);
        } else {
            gpMCReadImage = gpMCReplayReadImage = gpMCUserReadImage =
                Circular_MemAllocFunc(gMCSaveAramSize, MEMTYPE_HIGH, 0x20, "MC_Gc.c", 2805);
            gpMCWriteImage = gpMCReplayWriteImage = gpMCUserWriteImage =
                Circular_MemAllocFunc(gMCSaveAramSize, MEMTYPE_HIGH, 0x20, "MC_Gc.c", 2810);
        }
        GoARAM_WaitTransfer(GoARAM_CopyFromAram(gpMCReadImage, gMCSaveAramAddress, gMCSaveAramSize));
    }
}

// Finds the files on the card whose names hold pSearchStr: up to iNumFilenames of the names into
// pFilenames, and the number found into iNumMatching. The last file found is the one MC_OpenFile opens,
// and MC_DeleteFile deletes as the EA Sports Bio's. slot is not used.
s32 MC_FindFiles(s32 port, s32 slot, const char* pSearchStr, char** pFilenames, s32 iNumFilenames,
                 s32* iNumMatching) {
    CARDStat stat;
    int nChan = port;
    int i;
    gMCNumFoundFiles = 0;
    for (i = 0; i < CARD_MAX_FILE; i++) {
        if (CARDGetStatus(nChan, i, &stat) == CARD_RESULT_READY &&
            strstr(stat.fileName, pSearchStr) != NULL) {
            memcpy(&gMCFoundFiles[gMCNumFoundFiles], &stat, sizeof(CARDStat));
            gMCCurrentFile = i;
            gMCNumFoundFiles++;
            gMCEASBFile = i;
        }
    }
    qsort(gMCFoundFiles, gMCNumFoundFiles, sizeof(CARDStat), MC_CompareFoundFilesCallback);
    for (i = 0; i < gMCNumFoundFiles && i < iNumFilenames; i++) {
        strcpy(pFilenames[i], gMCFoundFiles[i].fileName);
    }
    *iNumMatching = gMCNumFoundFiles;
    gMCNumFoundFiles = 0;
    return 0;
}

// Reads uiNumBytes bytes of open file fd into pBuffer, from the file position, and moves the position on.
// Always 0, as CARDRead's result is dropped. bytesRead is not used.
s32 MC_ReadFile(s32 fd, void* pBuffer, u32 uiNumBytes, s32* bytesRead) {
    CARDRead(&gMCOpenFiles[fd], pBuffer, uiNumBytes, gMCFilePosition);
    gMCFilePosition += uiNumBytes;
    return 0;
}

// Writes uiNumBytes bytes from pBuffer to open file fd, on the card in port 0, at the file position, and
// moves the position on. An I/O error is noted in gbMCCardIOError; any other result clears that and gives
// 0.
s32 MC_WriteFile(s32 fd, void* pBuffer, u32 uiNumBytes) {
    s32 nResult = MC_CardWrite(0, 0, &gMCOpenFiles[fd], pBuffer, uiNumBytes, gMCFilePosition);
    gMCFilePosition += uiNumBytes;
    if (nResult == MC_ERR_IOERROR) {
        gbMCCardIOError[0] = 1;
        return MC_ERR_IOERROR;
    }
    gbMCCardIOError[0] = 0;
    return 0;
}

// Moves the file position to iOffset, counted from the start or from where it is. An offset above
// MC_MAX_FILE_POSITION, or below 0 from the start, gives MC_ERR_BADDATA and puts the position at the
// start. fd is not used.
s32 MC_SeekFile(s32 fd, s32 iOffset, u8 bSeekFromStart) {
    if (bSeekFromStart) {
        if (iOffset < 0) {
            gMCFilePosition = 0;
            return MC_ERR_BADDATA;
        }
        if (iOffset > MC_MAX_FILE_POSITION) {
            gMCFilePosition = 0;
            return MC_ERR_BADDATA;
        }
    } else if (iOffset > MC_MAX_FILE_POSITION) {
        gMCFilePosition = 0;
        return MC_ERR_BADDATA;
    }
    gMCFilePosition = bSeekFromStart ? iOffset : gMCFilePosition + iOffset;
    gbMCUnreadSeekFromStart = bSeekFromStart;
    return 0;
}

// Nothing to do on the GameCube: always 0.
s32 MC_FlushFile(s32 fd) {
    return 0;
}

// Nothing is done with the attributes on the GameCube: always 0.
s32 MC_SetAttributesOnFile(s32 fd, u32 attrFlags) {
    return 0;
}

// The card's free space, in bytes, into iSpaceInBytes. Always 0, as CARDFreeBlocks' result is dropped.
// slot is not used.
s32 MC_GetFreeSpace(s32 port, s32 slot, s32* iSpaceInBytes) {
    s32 nFreeFiles = 0;
    CARDFreeBlocks(port, iSpaceInBytes, &nFreeFiles);
    return 0;
}

// The card's free directory entries into iNumEntries. Always 0, as CARDFreeBlocks' result is dropped. slot
// and pPath are not used.
s32 MC_GetNumFreeEntries(s32 port, s32 slot, const char* pPath, s32* iNumEntries) {
    s32 nFreeBytes = 0;
    CARDFreeBlocks(port, &nFreeBytes, iNumEntries);
    return 0;
}

// Opens the file MC_FindFiles found last or MC_CreateDirectory made (gMCCurrentFile), its number into fd,
// and puts the file position at its start. pFilename only tells whether it is the EA Sports Bio's, whose
// library is then given the number too. slot and flags are not used.
s32 MC_OpenFile(s32 port, s32 slot, const char* pFilename, u32 flags, s32* fd) {
    CARDFileInfo file;
    s32 nResult;
    gMCFilePosition = 0;
    if (gMCCurrentFile == -1) return MC_ERR_NOFILE;
    nResult = CARDFastOpen(port, gMCCurrentFile, &file);
    if (nResult != 0) return nResult;
    memcpy(&gMCOpenFiles[file.fileNo], &file, sizeof(CARDFileInfo));
    *fd = file.fileNo;
    if (strcmp(EASB_FILE_NAME, pFilename) == 0) {
        EASB_SetFileHandle(file.fileNo);
        gMCEASBFile = file.fileNo;
    }
    return 0;
}

// Closes open file fd. MC_ERR_NOFILE when none was found or made since the last close.
s32 MC_CloseFile(s32 fd) {
    if (gMCCurrentFile == -1) return MC_ERR_NOFILE;
    CARDClose(&gMCOpenFiles[fd]);
    gMCCurrentFile = -1;
    return 0;
}

// MC_FindFiles's qsort order. It reads the time stamps through the addresses of its two parameters, not
// through the entries they point to, so the order does not follow the entries' times.
static s32 MC_CompareFoundFilesCallback(const void* pFileA, const void* pFileB) {
    u32 uTimeA = ((const CARDStat*)&pFileA)->time;
    u32 uTimeB = ((const CARDStat*)&pFileB)->time;
    if (uTimeA > uTimeB) return -1;
    return uTimeA < uTimeB;
}

// Creates the EA Sports Bio's file, size bytes long, lets EA's other games use it, and makes it the file
// MC_OpenFile opens. An I/O error is noted in gbMCCardIOError. Any other directory needs nothing on the
// GameCube: 0.
s32 MC_CreateDirectory(s32 port, s32 slot, const char* directory, s32 size) {
    CARDFileInfo file;
    u8 uAttr;
    s32 nResult;
    if (strcmp(EASB_FILE_NAME, directory) == 0) {
        nResult = MC_CardCreate(port, slot, directory, size, &file);
        CARDGetAttributes(port, file.fileNo, &uAttr);
        uAttr |= CARD_ATTR_COMPANY;
        CARDSetAttributes(port, file.fileNo, uAttr);
        gMCCurrentFile = file.fileNo;
        if (nResult == MC_ERR_IOERROR) {
            gbMCCardIOError[port] = 1;
        }
        return nResult;
    }
    return 0;
}

// Deletes the save file when directory is its name or the save's directory. 0 also when there was no such
// file.
s32 MC_DeleteDirectory(s32 port, s32 slot, const char* directory) {
    s32 nResult = MC_CheckCardReady(port, slot);
    if (nResult != 0) return nResult;
    if (strcmp(MC_FILE_NAME, directory) == 0 || strcmp(MC_DIR_NAME, directory) == 0) {
        nResult = MC_DeleteFile(port, slot, MC_FILE_NAME);
    }
    if (nResult != 0 && nResult != MC_ERR_NOFILE) return nResult;
    return 0;
}

// 0 when a file on the card is a save of Tiger Woods PGA Tour 2003, by its name, else MC_ERR_NOFILE. slot
// is not used.
s32 MC_TW2003SaveGameExists_Gc(s32 port, s32 slot) {
    CARDStat stat;
    int nChan = port;
    int i;
    for (i = 0; i < CARD_MAX_FILE; i++) {
        if (CARDGetStatus(nChan, i, &stat) == CARD_RESULT_READY &&
            strstr(stat.fileName, MC_TW2003_FILE_NAME) != NULL) {
            return 0;
        }
    }
    return MC_ERR_NOFILE;
}

// Whether an I/O error is noted for the card in port.
s32 MC_GetCardIOError(int port) {
    return gbMCCardIOError[port];
}

// 0 when the card is there, formatted and mounted, else which of the three is missing (MC_ERR_NOTPRESENT,
// MC_ERR_UNFORMATTED, MC_ERR_NOTMOUNTED). Goes by the flags already noted, without asking the card.
s32 MC_CheckCardReady(s32 port, s32 slot) {
    u32 uFlags = gMCCards[port][slot].uFlags;
    if (!(uFlags & MC_CARD_PRESENT)) return MC_ERR_NOTPRESENT;
    if (!(uFlags & MC_CARD_FORMATTED)) return MC_ERR_UNFORMATTED;
    if (!(uFlags & MC_CARD_MOUNTED)) return MC_ERR_NOTMOUNTED;
    return 0;
}
