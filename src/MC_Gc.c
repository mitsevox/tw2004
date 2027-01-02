// MC_Gc.c: the GameCube side of the memory card code: mounts, checks and formats the cards, reads and
// writes files on them through the CARD library, and keeps what it learns about each card in gMCCards.
// MC.c, the game side, works on top of it.

#include "core/memcard.h"
#include "frontend/fe.h"
#include "core/goaram.h"
#include "core/easb.h"

static void MC_ProcessMountResult(s32 port, s32 slot, s32 nResult);
static void MC_ProcessMountResult_Empty(void);
static void fn_8009EB30(TStreamData* pObject);
static void fn_8009EB38(TStreamData* pObject);
static void MC_OnBusy(s32 nPort, s32 nSlot);
static s32  MC_CardGetStatus(s32 port, s32 slot, s32 nFile, CARDStat* pStat);
static s32  fn_8009ED34(s32 nPort, s32 nSlot, const char* pName, const char* pBackupName);
static s32  fn_8009EECC(s32 nPort, s32 nSlot, const char* pName);
static s32  fn_8009EF68(s32 nPort, s32 nSlot);
static s32  fn_8009F4D8(const void* pA, const void* pB);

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
    gMCSaveAramSize = MC_BUFFER_SIZE + 0x20;
    if (gMCSaveAramAddress == 0) {
        gMCSaveAramAddress = GoARAM_Alloc(MC_BUFFER_SIZE + 0x20);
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
// needed. id is not used.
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
// there, or there is no card, else 0 (also with a card that cannot be looked at or mounted). Mounts the
// card for the look if needed.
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
// if needed.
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

// Describe the open file's banner and icon in its directory entry: the banner and icon images
// start at 0x40 (MC_SAVEFILE_t.aBanner), both RGB5A3, the icon shown slowly and looping, and
// the comment strings at the start.
static s32 fn_8009E47C(s32 nPort, s32 nSlot, CARDFileInfo* pFile) {
    CARDStat stat;
    s32 nFile = pFile->fileNo;
    s32 nResult = MC_CardGetStatus(nPort, nSlot, nFile, &stat);
    if (nResult != 0) return nResult;
    stat.commentAddr = 0;
    stat.iconAddr = CARD_COMMENT_SIZE;
    CARDSetIconFormat(&stat, 0, CARD_STAT_ICON_RGB5A3);
    CARDSetBannerFormat(&stat, CARD_STAT_BANNER_RGB5A3);
    CARDSetIconSpeed(&stat, 0, CARD_STAT_SPEED_SLOW);
    CARDSetIconAnim(&stat, CARD_STAT_ANIM_LOOP);
    nResult = MC_CardSetStatus(nPort, nSlot, nFile, &stat);
    if (nResult != 0) return nResult;
    return 0;
}

// Fill in the save file's comment strings (the game's name and "Users and Options") and copy the
// icon ('MCI ') and banner ('MCB ') images when asked for.
void MC_FillSaveFileHeader(char* pGameName, char* pComment, u8* pIcon, u8* pBanner) {
    memset(pGameName, 0, 32);
    memset(pComment, 0, 32);
    strcpy(pGameName, "Tiger Woods PGA Tour 2004");
    strcpy(pComment, "Users and Options");
    if (pIcon != NULL) {
        memcpy(pIcon, gpMCIconObject->pData, gpMCIconObject->uSize);
    }
    if (pBanner != NULL) {
        memcpy(pBanner, gpMCBannerObject->pData, gpMCBannerObject->uSize);
    }
}

// Write nLen bytes from pBuf as file pName, creating it when it is not there, set its banner and
// icon (fn_8009E47C), then load it back (fn_8009ED34) to check it.
s32 MC_SaveFile(s32 nPort, s32 nSlot, const char* pName, void* pBuf, s32 nLen,
                const char* pBackupName) {
    CARDFileInfo file;
    s32 nResult;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    nResult = MC_CardProbe(nPort, nSlot);
    if (nResult != 0) return nResult;
    MC_RecordOperationStart(nPort, nSlot, nLen + 0x6000);
    nResult = MC_CardOpen(nPort, nSlot, pName, &file);
    if (nResult == MC_ERR_NOFILE) {
        nResult = MC_CardCreate(nPort, nSlot, pName, nLen, &file);
        if (nResult != 0) return nResult;
    } else if (nResult != 0) {
        return nResult;
    }
    nResult = MC_CardWrite(nPort, nSlot, &file, pBuf, nLen, 0);
    if (nResult != 0) {
        MC_CardClose(nPort, nSlot, &file);
        return nResult;
    }
    nResult = fn_8009E47C(nPort, nSlot, &file);
    if (nResult != 0) return nResult;
    nResult = MC_CardClose(nPort, nSlot, &file);
    if (nResult != 0) return nResult;
    nResult = fn_8009ED34(nPort, nSlot, pName, NULL);
    if (nResult != 0) return nResult;
    return 0;
}

// Delete file pName from the card ("EASB": the EA Sports Bio's file, by its number). Nothing to do
// without a name; a card with an I/O error is not touched.
s32 MC_DeleteFile(s32 nPort, s32 nSlot, const char* pName) {
    int nChan;
    s32 nResult;
    if (pName == NULL) return 0;
    if (gbMCCardIOError[nPort] != 0) return MC_ERR_IOERROR;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    nChan = nPort;
    nResult = MC_CardProbe(nPort, nSlot);
    if (nResult != 0) return nResult;
    MC_RecordOperationStart(nPort, nSlot, 0x54000);
    if (strcmp(EASB_FILE_NAME, pName) == 0) {
        CARDFastDeleteAsync(nChan, gMCEASBFile, NULL);
    } else {
        CARDDeleteAsync(nChan, pName, NULL);
    }
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        Gaud_Cycle();
        MC_OnBusy(nPort, nSlot);
        GO_vMinimalMainLoop();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_NOFILE:
        return MC_ERR_NOFILE;
    case CARD_RESULT_NOPERM:
        return MC_ERR_NOPERM;
    case CARD_RESULT_IOERROR:
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_IOERROR;
        return MC_ERR_IOERROR;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

// Format the card (it must be there and mounted). An I/O error also sets bFormatIOError.
s32 MC_FormatCard_Gc(s32 nPort, s32 nSlot) {
    s32 nResult;
    int nChan;
    if (!(gMCCards[nPort][nSlot].uFlags & MC_CARD_PRESENT)) return MC_ERR_NOTPRESENT;
    if (!(gMCCards[nPort][nSlot].uFlags & MC_CARD_MOUNTED)) return MC_ERR_NOTMOUNTED;
    nChan = nPort;
    nResult = MC_CardProbe(nChan, nSlot);
    if (nResult != 0) return nResult;
    gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_FORMATTED;
    MC_RecordOperationStart(nPort, nSlot, gMCCards[nPort][nSlot].nMemSize + CARD_WORKAREA_SIZE);
    CARDFormatAsync(nChan, NULL);
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        Gaud_Cycle();
        MC_OnBusy(nPort, nSlot);
        GO_vMinimalMainLoop();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_IOERROR:
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_IOERROR;
        gMCCards[nPort][nSlot].bFormatIOError = 1;
        return MC_ERR_IOERROR;
    case CARD_RESULT_READY:
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_FORMATTED;
        break;
    default:
        return MC_ERR_UNKNOWN;
    }
    return 0;
}

// Take the stream objects: the save file's icon ('MCI ') and banner ('MCB '), and MC.c's 'eagm'.
void MC_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('MCI ', fn_8009EB30);
    Stream_RegisterLoadChunkCallback('MCB ', fn_8009EB38);
    Stream_RegisterLoadChunkCallback('eagm', MC_LoadEAGameListfromStream);
}

// Drop the three stream handlers MC_RegisterStreamClients set up.
void MC_UnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('MCI ');
    Stream_UnregisterLoadChunkCallback('MCB ');
    Stream_UnregisterLoadChunkCallback('eagm');
}

static void fn_8009EB30(TStreamData* pObject) {
    gpMCIconObject = pObject;
}

static void fn_8009EB38(TStreamData* pObject) {
    gpMCBannerObject = pObject;
}

// Called while waiting for the CARD library.
static void MC_OnBusy(s32 nPort, s32 nSlot) {
}

// Look at every file on the card and mark the 'eagm' entries (MC.c) whose names match the file's
// game code; return how many are marked. Mounts the card for the look if needed.
s32 MC_NumEASaveGames(s32 nPort, s32 nSlot) {
    CARDStat stat;
    char szGameCode[5];
    s32 nMount;
    int i;
    s32 nResult;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult == 0) {
        nResult = MC_CardProbe(nPort, nSlot);
        if (nResult == 0) {
            for (i = 0; i < CARD_MAX_FILE; i++) {
                nResult = MC_CardGetStatus(nPort, nSlot, i, &stat);
                if (nResult == 0) {
                    strncpy(szGameCode, stat.gameName, 4);
                    szGameCode[4] = '\0';
                    MC_RecordEATitleByName(szGameCode);
                }
            }
        }
    }
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    if (nResult == 0 || nResult == MC_ERR_NOFILE) return MC_TalleyEATitlesFound();
    return nResult;
}

// Make the backup the save file: when both are on the card, delete pName first; then load the
// backup, and if it is good rename it to pName. A bad backup is deleted (MC_ERR_BADBACKUP). With no
// backup: MC_ERR_NOBACKUP.
static s32 fn_8009EC30(s32 nPort, s32 nSlot, const char* pName, const char* pBackupName) {
    s32 nResult = MC_FileExists(nPort, nSlot, pBackupName);
    if (nResult == 0) {
        if (MC_FileExists(nPort, nSlot, pName) == 0) {
            nResult = MC_DeleteFile(nPort, nSlot, pName);
            if (nResult != 0) return nResult;
        }
        nResult = fn_8009EF68(nPort, nSlot);
        if (nResult == 0) return MC_CardRename(nPort, nSlot, pBackupName, pName);
        if (nResult == MC_ERR_BADDATA) {
            nResult = MC_DeleteFile(nPort, nSlot, pBackupName);
            return (nResult != 0) ? nResult : MC_ERR_BADBACKUP;
        }
        return nResult;
    }
    return (nResult != MC_ERR_NOFILE) ? nResult : MC_ERR_NOBACKUP;
}

// Load and check the save file, then its backup, each into the first image (a backup on the card is
// read last, so the image holds it after). A good save file makes the backup redundant (deleted), a
// good backup alone becomes the save file (fn_8009EC30). Both bad, or one bad and the other
// missing: MC_ERR_BADDATA. pName and pBackupName are not used; the names are always MC_FILE_NAME
// and MC_BACKUP_NAME.
static s32 fn_8009ED34(s32 nPort, s32 nSlot, const char* pName, const char* pBackupName) {
    s32 nMain = fn_8009EECC(nPort, nSlot, MC_FILE_NAME);
    s32 nBackup = fn_8009EECC(nPort, nSlot, MC_BACKUP_NAME);
    if ((nMain == MC_ERR_BADDATA && nBackup == MC_ERR_BADDATA) ||
        (nMain == MC_ERR_NOFILE && nBackup == MC_ERR_BADDATA) ||
        (nMain == MC_ERR_BADDATA && nBackup == MC_ERR_NOFILE)) {
        return MC_ERR_BADDATA;
    }
    if (nMain == 0) {
        if (nBackup != MC_ERR_NOFILE) {
            MC_DeleteFile(nPort, nSlot, MC_BACKUP_NAME);
        }
        return 0;
    }
    if (nBackup == 0) {
        nMain = fn_8009EC30(nPort, nSlot, MC_FILE_NAME, MC_BACKUP_NAME);
    }
    return nMain;
}

// Mount the card, load and check the save file and its backup (fn_8009ED34), and unmount it again
// if this mounted it. When the card's state is bad (MC_CheckCardReady) the card is left mounted.
s32 MC_CheckSaveGame_WithRestore(s32 nPort, s32 nSlot) {
    s32 nMount;
    s32 nResult;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    nResult = fn_8009ED34(nPort, nSlot, MC_FILE_NAME, MC_BACKUP_NAME);
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

// Load the save file pName into the first image and check it (MC_SaveGameIsValid): MC_ERR_BADDATA when it
// is not a good save.
static s32 fn_8009EECC(s32 nPort, s32 nSlot, const char* pName) {
    s32 nResult = MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME);
    if (nResult == 0) {
        nResult = MC_LoadFile(nPort, nSlot, pName, gpMCReadImage, MC_BUFFER_SIZE);
        if (nResult == 0) {
            if (MC_SaveGameIsValid(gpMCReadImage, &gpMCReadImage->trailer)) return 0;
            return MC_ERR_BADDATA;
        }
    }
    return nResult;
}

// Read the backup copy of the save file into the first image.
static s32 fn_8009EF68(s32 nPort, s32 nSlot) {
    return fn_8009EECC(nPort, nSlot, MC_BACKUP_NAME);
}

// The memory a save file image takes: what is parked in ARAM.
u32 MC_GetSaveImageSize(void) {
    return gMCSaveAramSize;
}

// Park the save file images: copy the first to ARAM, then give the memory back. While a
// hole is played the images are in clip bank memory, which gets its clips back (SKALIB_ReclaimBankMemory).
void MC_ParkSaveImages(void) {
    if (gpMCReadImage != NULL) {
        gMCSaveAramSize = MC_BUFFER_SIZE + 0x20;
        GoARAM_WaitTransfer(GoARAM_CopyToAram(gpMCReadImage, gMCSaveAramAddress, gMCSaveAramSize));
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            SKALIB_ReclaimBankMemory(MC_IMAGE_READ);
            SKALIB_ReclaimBankMemory(MC_IMAGE_WRITE);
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

// Bring the save file images back: take the memory (skalib's lent clip bank areas in game type 6, whose
// contents go to ARAM meanwhile) and copy the first image back from ARAM.
void MC_UnparkSaveImages(void) {
    if (gpMCReadImage == NULL) {
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            gpMCReadImage = gpMCReplayReadImage = gpMCUserReadImage =
                (MC_SAVEFILE_t*)SKALIB_LendBankMemory(MC_IMAGE_READ);
            gpMCWriteImage = gpMCReplayWriteImage = gpMCUserWriteImage =
                (MC_SAVEFILE_t*)SKALIB_LendBankMemory(MC_IMAGE_WRITE);
        } else {
            gpMCReadImage = gpMCReplayReadImage = gpMCUserReadImage =
                Circular_MemAllocFunc(gMCSaveAramSize, MEMTYPE_HIGH, 0x20, "MC_Gc.c", 2805);
            gpMCWriteImage = gpMCReplayWriteImage = gpMCUserWriteImage =
                Circular_MemAllocFunc(gMCSaveAramSize, MEMTYPE_HIGH, 0x20, "MC_Gc.c", 2810);
        }
        GoARAM_WaitTransfer(GoARAM_CopyFromAram(gpMCReadImage, gMCSaveAramAddress, gMCSaveAramSize));
    }
}

// List the files on the card whose names hold pPattern, sorted by fn_8009F4D8: copy up to nMax
// names into apName and the number found into pnFound. The last one found is noted as the file to
// open (gMCCurrentFile, gMCEASBFile). nSlot is not used.
s32 MC_FindFiles(s32 nPort, s32 nSlot, const char* pPattern, char** apName, s32 nMax, s32* pnFound) {
    CARDStat stat;
    int nChan = nPort;
    int i;
    gMCNumFoundFiles = 0;
    for (i = 0; i < CARD_MAX_FILE; i++) {
        if (CARDGetStatus(nChan, i, &stat) == CARD_RESULT_READY &&
            strstr(stat.fileName, pPattern) != NULL) {
            memcpy(&gMCFoundFiles[gMCNumFoundFiles], &stat, sizeof(CARDStat));
            gMCCurrentFile = i;
            gMCNumFoundFiles++;
            gMCEASBFile = i;
        }
    }
    qsort(gMCFoundFiles, gMCNumFoundFiles, sizeof(CARDStat), fn_8009F4D8);
    for (i = 0; i < gMCNumFoundFiles && i < nMax; i++) {
        strcpy(apName[i], gMCFoundFiles[i].fileName);
    }
    *pnFound = gMCNumFoundFiles;
    gMCNumFoundFiles = 0;
    return 0;
}

// Read nLen bytes of open file nFile into pBuf at the file position (gMCFilePosition) and move the
// position on; CARDRead's result is ignored. arg3 is not used (SFIO_vReadCallback passes 0).
s32 MC_ReadFile(s32 nFile, void* pBuf, s32 nLen, s32 arg3) {
    CARDRead(&gMCOpenFiles[nFile], pBuf, nLen, gMCFilePosition);
    gMCFilePosition += nLen;
    return 0;
}

// Write nLen bytes from pBuf to open file nFile on port 0 at the file position (gMCFilePosition) and
// move the position on. An I/O error marks the card in port 0 damaged; any other result clears that
// and gives 0.
s32 MC_WriteFile(s32 nFile, void* pBuf, s32 nLen) {
    s32 nResult = MC_CardWrite(0, 0, &gMCOpenFiles[nFile], pBuf, nLen, gMCFilePosition);
    gMCFilePosition += nLen;
    if (nResult == MC_ERR_IOERROR) {
        gbMCCardIOError[0] = 1;
        return MC_ERR_IOERROR;
    }
    gbMCCardIOError[0] = 0;
    return 0;
}

// Move the file position (gMCFilePosition) to nOffset, from the start or from where it is. An nOffset
// above 0x76000, or below 0 from the start, gives MC_ERR_BADDATA and puts the position back at the
// start. nFile is not used.
s32 MC_SeekFile(s32 nFile, s32 nOffset, u8 bFromStart) {
    if (bFromStart) {
        if (nOffset < 0) {
            gMCFilePosition = 0;
            return MC_ERR_BADDATA;
        }
        if (nOffset > 0x76000) {
            gMCFilePosition = 0;
            return MC_ERR_BADDATA;
        }
    } else if (nOffset > 0x76000) {
        gMCFilePosition = 0;
        return MC_ERR_BADDATA;
    }
    gMCFilePosition = bFromStart ? nOffset : gMCFilePosition + nOffset;
    gbMCUnreadSeekFromStart = bFromStart;
    return 0;
}

// Nothing to flush on the GameCube (SFIO_vFlushCallback): always 0.
s32 MC_FlushFile(void) {
    return 0;
}

// Does nothing on the GameCube (SFIO_vSetAttrCallback): always 0.
s32 MC_SetAttributesOnFile(void) {
    return 0;
}

// The card's free space in bytes.
s32 MC_GetFreeSpace(s32 nPort, s32 nSlot, s32* pnFreeBytes) {
    s32 nFreeFiles = 0;
    CARDFreeBlocks(nPort, pnFreeBytes, &nFreeFiles);
    return 0;
}

// The card's free directory entries (CARDFreeBlocks' file count) into pnFreeFiles; the result is
// always 0. pName is not used.
s32 MC_GetNumFreeEntries(s32 nPort, s32 nSlot, const char* pName, s32* pnFreeFiles) {
    s32 nFreeBytes = 0;
    CARDFreeBlocks(nPort, &nFreeBytes, pnFreeFiles);
    return 0;
}

// Open the file MC_FindFiles or MC_CreateDirectory noted last (gMCCurrentFile) and start at its
// beginning. pName "EASB" also hands it to the EA Sports Bio's code (EASB_SetFileHandle). uFlags is not used.
s32 MC_OpenFile(s32 nPort, s32 nSlot, const char* pName, u32 uFlags, s32* pnFile) {
    CARDFileInfo file;
    s32 nResult;
    gMCFilePosition = 0;
    if (gMCCurrentFile == -1) return MC_ERR_NOFILE;
    nResult = CARDFastOpen(nPort, gMCCurrentFile, &file);
    if (nResult != 0) return nResult;
    memcpy(&gMCOpenFiles[file.fileNo], &file, sizeof(CARDFileInfo));
    *pnFile = file.fileNo;
    if (strcmp(EASB_FILE_NAME, pName) == 0) {
        EASB_SetFileHandle(file.fileNo);
        gMCEASBFile = file.fileNo;
    }
    return 0;
}

// Close open file nFile.
s32 MC_CloseFile(s32 nFile) {
    if (gMCCurrentFile == -1) return MC_ERR_NOFILE;
    CARDClose(&gMCOpenFiles[nFile]);
    gMCCurrentFile = -1;
    return 0;
}

// MC_FindFiles's qsort order. It reads the time stamps through the addresses of its two parameters,
// not through the entries they point to, so the order does not follow the entries' times.
static s32 fn_8009F4D8(const void* pA, const void* pB) {
    u32 uTimeA = ((const CARDStat*)&pA)->time;
    u32 uTimeB = ((const CARDStat*)&pB)->time;
    if (uTimeA > uTimeB) return -1;
    return uTimeA < uTimeB;
}

// Create pName with nLen bytes (only the EA Sports Bio's "EASB"), share it with EA's other games and
// note it as the file to open (gMCCurrentFile). An I/O error marks the card damaged.
s32 MC_CreateDirectory(s32 nPort, s32 nSlot, const char* pName, s32 nLen) {
    CARDFileInfo file;
    u8 uAttr;
    s32 nResult;
    if (strcmp(EASB_FILE_NAME, pName) == 0) {
        nResult = MC_CardCreate(nPort, nSlot, pName, nLen, &file);
        CARDGetAttributes(nPort, file.fileNo, &uAttr);
        uAttr |= CARD_ATTR_COMPANY;
        CARDSetAttributes(nPort, file.fileNo, uAttr);
        gMCCurrentFile = file.fileNo;
        if (nResult == MC_ERR_IOERROR) {
            gbMCCardIOError[nPort] = 1;
        }
        return nResult;
    }
    return 0;
}

// Delete the save file, when pName is its name or the save directory's. No file is not an error.
s32 MC_DeleteDirectory(s32 nPort, s32 nSlot, const char* pName) {
    s32 nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    if (strcmp(MC_FILE_NAME, pName) == 0 || strcmp(MC_DIR_NAME, pName) == 0) {
        nResult = MC_DeleteFile(nPort, nSlot, MC_FILE_NAME);
    }
    if (nResult != 0 && nResult != MC_ERR_NOFILE) return nResult;
    return 0;
}

s32 MC_TW2003SaveGameExists_Gc(s32 nPort, s32 nSlot) {
    CARDStat stat;
    int nChan = nPort;
    int i;
    for (i = 0; i < CARD_MAX_FILE; i++) {
        if (CARDGetStatus(nChan, i, &stat) == CARD_RESULT_READY &&
            strstr(stat.fileName, "BASLUS-20572") != NULL) {
            return 0;
        }
    }
    return MC_ERR_NOFILE;
}

// Whether the card in this port had an I/O error.
s32 MC_GetCardIOError(int nPort) {
    return gbMCCardIOError[nPort];
}

// 0 when the card can be used for files (present, formatted and mounted), read from the flags
// already noted without asking the card; else MC_ERR_NOTPRESENT, MC_ERR_UNFORMATTED or
// MC_ERR_NOTMOUNTED.
s32 MC_CheckCardReady(s32 nPort, s32 nSlot) {
    u32 uFlags = gMCCards[nPort][nSlot].uFlags;
    if (!(uFlags & MC_CARD_PRESENT)) return MC_ERR_NOTPRESENT;
    if (!(uFlags & MC_CARD_FORMATTED)) return MC_ERR_UNFORMATTED;
    if (!(uFlags & MC_CARD_MOUNTED)) return MC_ERR_NOTMOUNTED;
    return 0;
}
