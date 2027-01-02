// MC_Gc.c: the GameCube memory card layer under MC.c: mounting, checking and formatting the cards
// and reading and writing the save file through the CARD library, turning its results into the
// game's error codes, and keeping what it learns about each card in gMCCards
// (include/core/memcard.h).
//
// The CARD library calls take the port through an int copy, nChan (and fn_8009E280 its file
// number, nFileNo). The copies do nothing, but EA's code evidently had them: the int-to-long copy
// is what the original's register use shows (fake match: nothing else reproduces it).

#include "core/memcard.h"
#include "frontend/fe.h"
#include "core/goaram.h"
#include "core/easb.h"

static void fn_8009DC80(s32 nPort, s32 nSlot, s32 nResult);
static void fn_8009DCE8(void);
static void fn_8009EB30(TStreamData* pObject);
static void fn_8009EB38(TStreamData* pObject);
static void MC_OnBusy(s32 nPort, s32 nSlot);
static s32  fn_8009E280(s32 nPort, s32 nSlot, s32 nFile, CARDStat* pStat);
static s32  fn_8009ED34(s32 nPort, s32 nSlot, const char* pName, const char* pBackupName);
static s32  fn_8009EECC(s32 nPort, s32 nSlot, const char* pName);
static s32  fn_8009EF68(s32 nPort, s32 nSlot);
static s32  fn_8009F4D8(const void* pA, const void* pB);

void* gpMCCardWorkArea = gMCCardWorkArea;
u8    gbMCUnreadSeekFromStart = 1;
s32   gMCCurrentFile = -1;

u8    gMCCardWorkArea[0xA000];
CARDStat gMCFoundFiles[127];
CARDFileInfo gMCOpenFiles[127];

u8    gbMCMultitapPluggedIn[MC_NUM_PORTS];
s32   gMCUnreadSlotsPerPort[MC_NUM_PORTS];
s32   gMCCurrentFileType;
s32   gMCLastSavedProfile;
s32   gMCNumEATitles;
MCEagmEntry* gpMCEATitles;
SaveImage* gpMCReplayReadImage;
SaveImage* gpMCReadImage;
SaveImage* gpMCUserReadImage;
SaveImage* gpMCReplayWriteImage;
SaveImage* gpMCWriteImage;
SaveImage* gpMCUserWriteImage;
u8    gbMCCardIOError[8];               // only [0] and [1] are used
s32   gMCEASBFile;
s32   gMCFilePosition;
u32   gMCSaveAramAddress;
u32   gMCSaveAramSize;
TStreamData* gpMCBannerObject;
TStreamData* gpMCIconObject;
s32   gMCUnreadOperationSize;
s32   gMCNumFoundFiles;

// Before a mount, read, write, delete or format: note the operation's size (gMCUnreadOperationSize)
// and the CARD library's transfer count so far (nXferStart).
static void fn_8009CB9C(s32 nPort, s32 nSlot, s32 nSize) {
    gMCCards[nPort][nSlot].nXferStart = CARDGetXferredBytes(nPort);
    gMCUnreadOperationSize = nSize;
}

// Park the save file images: take the ARAM once, allocate both images, then let MC_ParkSaveImages copy
// the first to ARAM and free both.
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

// Free the icon and banner objects, MC.c's 'eagm' list (MC_FreeEAGameList), the first image and the
// ARAM. The second image is not freed.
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

// Reset: gbMCMultitapPluggedIn 0 and gMCUnreadSlotsPerPort 1 for both ports, no I/O error noted
// (gbMCCardIOError); then mount slot 0 of each port once and unmount it again, which notes what is in
// it.
void MC_Connect(void) {
    int i;
    gbMCMultitapPluggedIn[0] = 0;
    gbMCMultitapPluggedIn[1] = 0;
    gMCUnreadSlotsPerPort[0] = 1;
    gMCUnreadSlotsPerPort[1] = 1;
    gbMCCardIOError[0] = 0;
    gbMCCardIOError[1] = 0;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        fn_8009DCEC(i, 0);
    }
}

// Empty on the GameCube. The menus and the start-up checks call it when their card work is done;
// that work begins with MC_Connect or MC_ConnectCard.
void MC_Disconnect(void) {
}

// Looks at the card in nPort, nSlot once (mounts it, notes the result, unmounts it) so its noted
// state is fresh; the menus call it before a card operation.
void MC_ConnectCard(s32 nPort, s32 nSlot) {
    fn_8009DCEC(nPort, nSlot);
}

// Rename file pOldName on the card to pNewName.
static s32 fn_8009CDA0(s32 nPort, s32 nSlot, const char* pOldName, const char* pNewName) {
    int nChan = nPort;
    s32 nResult;
    CARDRenameAsync(nChan, pOldName, pNewName, NULL);
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        MC_OnBusy(nPort, nSlot);
        GO_vMinimalMainLoop();
        Gaud_Cycle();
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
    case CARD_RESULT_EXIST:
        return MC_ERR_EXIST;
    case CARD_RESULT_NAMETOOLONG:
        return MC_ERR_NAMETOOLONG;
    case CARD_RESULT_IOERROR:
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_IOERROR;
        return MC_ERR_IOERROR;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

// Open file pName on the card into pFile.
static s32 MC_CardOpen(int nPort, s32 nSlot, const char* pName, CARDFileInfo* pFile) {
    s32 nResult;
    int nChan = nPort;
    do {
        Gaud_Cycle();
        nResult = CARDOpen(nChan, pName, pFile);
        GO_vMinimalMainLoop();
    } while (nResult == CARD_RESULT_BUSY);
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[nChan][nSlot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_NOFILE:
        return MC_ERR_NOFILE;
    case CARD_RESULT_NOPERM:
        return MC_ERR_NOPERM;
    case CARD_RESULT_BROKEN:
        gMCCards[nChan][nSlot].uFlags |= MC_CARD_BROKEN;
        return MC_ERR_BROKEN;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

// Close pFile.
static s32 MC_CardClose(s32 nPort, s32 nSlot, CARDFileInfo* pFile) {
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
        gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

// See whether there is a card in the port, and note its size and sector size.
static s32 MC_CardProbe(s32 nPort, s32 nSlot) {
    s32 nMemSize;
    s32 nSectorSize;
    s32 nResult;
    gMCCards[nPort][nSlot].nSectorSize = 0;
    gMCCards[nPort][nSlot].nMemSize = 0;
    gMCCards[nPort][nSlot].uFlags |= MC_CARD_PRESENT;
    do {
        Gaud_Cycle();
        nResult = CARDProbeEx(nPort, &nMemSize, &nSectorSize);
        GO_vMinimalMainLoop();
    } while (nResult == CARD_RESULT_BUSY);
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_WRONGDEVICE:
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_WRONGDEVICE;
        return MC_ERR_WRONGDEVICE;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        gMCCards[nPort][nSlot].nSectorSize = nSectorSize;
        gMCCards[nPort][nSlot].nMemSize = nMemSize;
        return 0;
    }
}

// The space a save of kind nKind (MC_FileTypeE) needs: 40 when its file is not on the card yet (the EA
// Sports Bio's own size for that kind), else 0; 40 also when there is no card. Mounts the card for the
// look if needed.
s32 MC_BlocksNeededForSave(s32 nPort, s32 nSlot, s32 arg2, s32 nKind) {
    u32 uFlags = gMCCards[nPort][nSlot].uFlags;
    u32 bMounted = (uFlags >> 2) & 1;   // MC_CARD_MOUNTED
    s32 nResult;
    if (nPort == -1 && nSlot == -1) return 40;
    if (!(uFlags & MC_CARD_PRESENT)) return 40;
    if (MC_CardProbe(nPort, nSlot) != 0) return 0;
    if (!bMounted && MC_MountCard(nPort, nSlot) != 0) return 0;
    switch (nKind) {
    case MC_FILETYPE_OPTIONS:
    case MC_FILETYPE_USER:
    case MC_FILETYPE_REPLAY:
        nResult = MC_FileExists(nPort, nSlot, MC_FILE_NAME);
        break;
    case MC_FILETYPE_EASBIO:
        nResult = MC_FileExists(nPort, nSlot, "EASB");
        break;
    default:
        nResult = MC_ERR_NOFILE;
        break;
    }
    if (nResult != 0) {
        switch (nKind) {
        case MC_FILETYPE_OPTIONS:
        case MC_FILETYPE_USER:
        case MC_FILETYPE_REPLAY:
            return 40;
        case MC_FILETYPE_EASBIO:
            return EASBio_GetNumBlocks();
        default:
            return 0;
        }
    }
    switch (nKind) {
    case MC_FILETYPE_OPTIONS:
    case MC_FILETYPE_USER:
    case MC_FILETYPE_REPLAY:
        if (MC_FileExists(nPort, nSlot, MC_BACKUP_NAME) != 0) return 0;
        break;
    case MC_FILETYPE_EASBIO:
        return 0;
    }
    if (!bMounted && MC_UnmountCard(nPort, nSlot) != 0) return 0;
    return 0;
}

// MC_BlocksNeededForSave's count for the game's save, plus the EA Sports Bio's.
s32 MC_GetTotalBlocksNeeded(s32 nPort, s32 nSlot) {
    MCOpCard card;
    s32 nCount = 0;
    card.nPort = nPort;
    card.nSlot = nSlot;
    nCount += MC_BlocksNeededForSave(nPort, nSlot, 0, MC_FILETYPE_OPTIONS);
    nCount += EASBio_MCMemoryRequired(&card);
    return nCount;
}

// How many new files a save of the game needs: 1 when the save file or its backup is not on the
// card yet or there is no card, else 0 (also 0 when the card cannot be read). Mounts the card for
// the look if needed.
s32 MC_GetSaveFilesNeeded(s32 nPort, s32 nSlot) {
    u32 uFlags = gMCCards[nPort][nSlot].uFlags;
    u32 bMounted = (uFlags >> 2) & 1;   // MC_CARD_MOUNTED
    if (nPort == -1 && nSlot == -1) return 1;
    if (!(uFlags & MC_CARD_PRESENT)) return 1;
    if (MC_CardProbe(nPort, nSlot) != 0) return 0;
    if (!bMounted && MC_MountCard(nPort, nSlot) != 0) return 0;
    if (MC_FileExists(nPort, nSlot, MC_FILE_NAME) != 0) return 1;
    if (MC_FileExists(nPort, nSlot, MC_BACKUP_NAME) != 0) return 1;
    if (!bMounted && MC_UnmountCard(nPort, nSlot) != 0) return 0;
    return 0;
}

// How many new files a save of the EA Sports Bio needs on the card: 1 when there is no "EASB" file
// yet, else 0 (also 0 when the card cannot be read). Mounts the card for the look if needed.
s32 fn_8009D50C(s32 nPort, s32 nSlot) {
    u32 uFlags = gMCCards[nPort][nSlot].uFlags;
    u32 bMounted = (uFlags >> 2) & 1;   // MC_CARD_MOUNTED
    if (nPort == -1 && nSlot == -1) return 1;
    if (!(uFlags & MC_CARD_PRESENT)) return 1;
    if (MC_CardProbe(nPort, nSlot) != 0) return 0;
    if (!bMounted && MC_MountCard(nPort, nSlot) != 0) return 0;
    if (MC_FileExists(nPort, nSlot, "EASB") != 0) return 1;
    if (!bMounted && MC_UnmountCard(nPort, nSlot) != 0) return 0;
    return 0;
}

// Whether file pName is on the card (0), tried by opening and closing it. The name "EASB" means
// the EA Sports Bio file, asked of its own code: one that fails to open as the wrong file, as bad data or
// because it cannot be reopened counts as there.
s32 MC_FileExists(s32 nPort, s32 nSlot, const char* pName) {
    CARDFileInfo file;
    s32 nResult;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    if (strcmp("EASB", pName) == 0) {
        nResult = EASBio_MCCheckFile(0, 0);
        if (nResult == MC_ERR_CANNOTREOPEN || nResult == MC_ERR_WRONGFILE || nResult == MC_ERR_BADDATA) {
            nResult = 0;
        }
        return nResult;
    }
    nResult = MC_CardOpen(nPort, nSlot, pName, &file);
    if (nResult == 0) {
        nResult = MC_CardClose(nPort, nSlot, &file);
    }
    return nResult;
}

// Look for the save file, then for its backup: 0 when one is there.
static s32 fn_8009D6CC(s32 nPort, s32 nSlot) {
    s32 nResult = MC_FileExists(nPort, nSlot, MC_FILE_NAME);
    if (nResult != 0) {
        nResult = MC_FileExists(nPort, nSlot, MC_BACKUP_NAME);
    }
    return nResult;
}

// The detach callback given to CARDMountAsync: the card was pulled out, so it is no longer mounted.
static void fn_8009D728(s32 nPort, s32 nResult) {
    if (nResult == CARD_RESULT_NOCARD) {
        gMCCards[nPort][0].uFlags &= ~MC_CARD_MOUNTED;
    }
}

// Mount the card (unmounting it first if it was mounted: the answer is then MC_ERR_MOUNTED), check it
// and note what it holds: its encoding, free space and free directory entries. The flags start again
// from present and formatted; bFormatIOError is cleared, but put back when the card is broken. A card
// with an I/O error is not touched. Brings the save file images back (MC_RestoreSaveImages).
s32 MC_MountCard(s32 nPort, s32 nSlot) {
    int nChan;
    s32 nFreeBytes;
    s32 nFreeFiles;
    u16 uEncoding;
    u32 bWasMounted = 0;
    u8 b94;
    s32 nResult;
    if (gbMCCardIOError[nPort] != 0) return MC_ERR_IOERROR;
    nChan = nPort;
    b94 = gMCCards[nPort][nSlot].bFormatIOError;
    gMCCards[nPort][nSlot].bFormatIOError = 0;
    nResult = MC_CardProbe(nChan, nSlot);
    if (nResult != 0) return nResult;
    if (gMCCards[nPort][nSlot].uFlags & MC_CARD_MOUNTED) {
        nResult = MC_UnmountCard(nPort, nSlot);
        if (nResult != 0) return nResult;
        bWasMounted = 1;
    }
    fn_8009CB9C(nPort, nSlot, 0xA000);
    gMCCards[nPort][nSlot].nFreeBlocks = 0;
    gMCCards[nPort][nSlot].uFlags = 0;
    gMCCards[nPort][nSlot].uFlags |= MC_CARD_PRESENT | MC_CARD_FORMATTED;
    CARDMountAsync(nChan, gpMCCardWorkArea, fn_8009D728, NULL);
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        Gaud_Cycle();
        MC_OnBusy(nPort, nSlot);
        GO_vMinimalMainLoop();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        return MC_ERR_FATAL;
    case CARD_RESULT_WRONGDEVICE:
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_WRONGDEVICE;
        return MC_ERR_WRONGDEVICE;
    case CARD_RESULT_NOCARD:
        gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_IOERROR:
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_IOERROR;
        return MC_ERR_IOERROR;
    case CARD_RESULT_ENCODING:
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_MOUNTED;
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_ENCODING;
        gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_FORMATTED;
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
        return MC_ERR_IOERROR;
    case CARD_RESULT_ENCODING:
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_MOUNTED;
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_ENCODING;
        return MC_ERR_ENCODING;
    case CARD_RESULT_BROKEN:
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_MOUNTED;
        gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_FORMATTED;
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_BROKEN;
        gMCCards[nPort][nSlot].bFormatIOError = b94;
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
        gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_READY:
        if (uEncoding != 0) {
            gMCCards[nPort][nSlot].uFlags |= MC_CARD_ENCODING;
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
        gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_BROKEN:
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_BROKEN;
        gMCCards[nPort][nSlot].bFormatIOError = b94;
        return MC_ERR_BROKEN;
    case CARD_RESULT_READY:
        // the free bytes in whole sectors, rounded up
        gMCCards[nPort][nSlot].nFreeBlocks = (gMCCards[nPort][nSlot].nSectorSize - 1 + nFreeBytes)
                                               / gMCCards[nPort][nSlot].nSectorSize;
        gMCCards[nPort][nSlot].nFreeFiles = nFreeFiles;
        break;
    default:
        return MC_ERR_UNKNOWN;
    }
    MC_OnBusy(nPort, nSlot);
    gMCCards[nPort][nSlot].uFlags |= MC_CARD_MOUNTED;
    MC_RestoreSaveImages();
    return bWasMounted ? MC_ERR_MOUNTED : 0;
}

// Unmount the card if it is mounted, then park the save file images in ARAM (MC_ParkSaveImages).
s32 MC_UnmountCard(s32 nPort, s32 nSlot) {
    s32 nResult;
    int nChan;
    if (gMCCards[nPort][nSlot].uFlags & MC_CARD_MOUNTED) {
        gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_MOUNTED;
        nChan = nPort;
        do {
            Gaud_Cycle();
            nResult = CARDUnmount(nChan);
            GO_vMinimalMainLoop();
        } while (nResult == CARD_RESULT_BUSY);
        switch (nResult) {
        case CARD_RESULT_FATAL_ERROR:
            return MC_ERR_FATAL;
        case CARD_RESULT_NOCARD:
            gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_PRESENT;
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

// Note a mount's result: an I/O error marks the card damaged (gbMCCardIOError).
static void fn_8009DC80(s32 nPort, s32 nSlot, s32 nResult) {
    fn_8009DCE8();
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
        gbMCCardIOError[nPort] = 1;
        break;
    }
}

static void fn_8009DCE8(void) {
}

// Mount the card to see what is there, note the result, and unmount it.
void fn_8009DCEC(s32 nPort, s32 nSlot) {
    s32 nResult = MC_MountCard(nPort, nSlot);
    fn_8009DC80(nPort, nSlot, nResult);
    MC_UnmountCard(nPort, nSlot);
}

// Whether the card holds a save file (0) or its backup. pName is not used.
s32 MC_GotoDirectory(s32 nPort, s32 nSlot, const char* pName) {
    s32 nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    return fn_8009D6CC(nPort, nSlot);
}

// Read the whole of file pName (nLen bytes) into pBuf, then check that it is one of the game's
// saves: its banner and icon at 0x40 and its comments at the start, else MC_ERR_BADDATA. A card
// with an I/O error is not touched.
s32 MC_LoadFile(s32 nPort, s32 nSlot, const char* pName, void* pBuf, s32 nLen) {
    CARDFileInfo file;
    CARDStat stat;
    int nChan;
    s32 nResult;
    if (gbMCCardIOError[nPort] != 0) return MC_ERR_IOERROR;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    nResult = MC_CardProbe(nPort, nSlot);
    if (nResult != 0) return nResult;
    nResult = MC_CardOpen(nPort, nSlot, pName, &file);
    if (nResult != 0) return nResult;
    fn_8009CB9C(nPort, nSlot, nLen);
    CARDReadAsync(&file, pBuf, nLen, 0, NULL);
    nChan = nPort;
    while ((nResult = CARDGetResultCode(nChan)) == CARD_RESULT_BUSY) {
        Gaud_Cycle();
        MC_OnBusy(nPort, nSlot);
        GO_vMinimalMainLoop();
    }
    switch (nResult) {
    case CARD_RESULT_FATAL_ERROR:
        MC_CardClose(nPort, nSlot, &file);
        return MC_ERR_FATAL;
    case CARD_RESULT_NOCARD:
        MC_CardClose(nPort, nSlot, &file);
        gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_PRESENT;
        return MC_ERR_NOCARD;
    case CARD_RESULT_NOFILE:
        MC_CardClose(nPort, nSlot, &file);
        return MC_ERR_NOFILE;
    case CARD_RESULT_LIMIT:
        MC_CardClose(nPort, nSlot, &file);
        return MC_ERR_LIMIT;
    case CARD_RESULT_CANCELED:
        MC_CardClose(nPort, nSlot, &file);
        return MC_ERR_CANCELED;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        nResult = fn_8009E280(nPort, nSlot, file.fileNo, &stat);
        if (nResult != 0) return nResult;
        if (stat.iconAddr != 0x40 || stat.commentAddr != 0) {
            MC_CardClose(nPort, nSlot, &file);
            return MC_ERR_BADDATA;
        }
        nResult = MC_CardClose(nPort, nSlot, &file);
        if (nResult != 0) return nResult;
        return 0;
    }
}

// Create file pName of uSize bytes on the card, open in pFile.
static s32 fn_8009DFD8(s32 nPort, s32 nSlot, const char* pName, u32 uSize, CARDFileInfo* pFile) {
    int nChan = nPort;
    s32 nResult;
    CARDCreateAsync(nChan, pName, uSize, pFile, NULL);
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
    case CARD_RESULT_EXIST:
        return MC_ERR_EXIST;
    case CARD_RESULT_NOENT:
        return MC_ERR_NOENT;
    case CARD_RESULT_INSSPACE:
        return MC_ERR_INSSPACE;
    case CARD_RESULT_NAMETOOLONG:
        return MC_ERR_NAMETOOLONG;
    case CARD_RESULT_IOERROR:
        gMCCards[nPort][nSlot].uFlags |= MC_CARD_IOERROR;
        return MC_ERR_IOERROR;
    default:
        return MC_ERR_UNKNOWN;
    case CARD_RESULT_READY:
        return 0;
    }
}

// Write nLen bytes from pBuf to open file pFile at nOffset.
static s32 fn_8009E130(s32 nPort, s32 nSlot, CARDFileInfo* pFile, const void* pBuf, s32 nLen, s32 nOffset) {
    int nChan = nPort;
    s32 nResult;
    CARDWriteAsync(pFile, pBuf, nLen, nOffset, NULL);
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

// Read the directory entry of file nFile into pStat.
static s32 fn_8009E280(s32 nPort, s32 nSlot, s32 nFile, CARDStat* pStat) {
    s32 nResult;
    int nChan = nPort;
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
        gMCCards[nChan][nSlot].uFlags &= ~MC_CARD_PRESENT;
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

// Write pStat back as the directory entry of file nFile.
static s32 fn_8009E360(s32 nPort, s32 nSlot, s32 nFile, CARDStat* pStat) {
    int nChan = nPort;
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

// Describe the open file's banner and icon in its directory entry: the banner and icon images
// start at 0x40 (SaveImage.aBanner), both RGB5A3, the icon shown slowly and looping, and
// the comment strings at the start.
static s32 fn_8009E47C(s32 nPort, s32 nSlot, CARDFileInfo* pFile) {
    CARDStat stat;
    s32 nFile = pFile->fileNo;
    s32 nResult = fn_8009E280(nPort, nSlot, nFile, &stat);
    if (nResult != 0) return nResult;
    stat.commentAddr = 0;
    stat.iconAddr = 0x40;
    CARDSetIconFormat(&stat, 0, CARD_STAT_ICON_RGB5A3);
    CARDSetBannerFormat(&stat, CARD_STAT_BANNER_RGB5A3);
    CARDSetIconSpeed(&stat, 0, CARD_STAT_SPEED_SLOW);
    CARDSetIconAnim(&stat, CARD_STAT_ANIM_LOOP);
    nResult = fn_8009E360(nPort, nSlot, nFile, &stat);
    if (nResult != 0) return nResult;
    return 0;
}

// Fill in the save file's comment strings (the game's name and "Users and Options") and copy the
// icon ('MCI ') and banner ('MCB ') images when asked for.
void fn_8009E544(char* pGameName, char* pComment, u8* pIcon, u8* pBanner) {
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
    fn_8009CB9C(nPort, nSlot, nLen + 0x6000);
    nResult = MC_CardOpen(nPort, nSlot, pName, &file);
    if (nResult == MC_ERR_NOFILE) {
        nResult = fn_8009DFD8(nPort, nSlot, pName, nLen, &file);
        if (nResult != 0) return nResult;
    } else if (nResult != 0) {
        return nResult;
    }
    nResult = fn_8009E130(nPort, nSlot, &file, pBuf, nLen, 0);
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
    fn_8009CB9C(nPort, nSlot, 0x54000);
    if (strcmp("EASB", pName) == 0) {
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
s32 fn_8009E918(s32 nPort, s32 nSlot) {
    s32 nResult;
    int nChan;
    if (!(gMCCards[nPort][nSlot].uFlags & MC_CARD_PRESENT)) return -4;
    if (!(gMCCards[nPort][nSlot].uFlags & MC_CARD_MOUNTED)) return MC_ERR_NOTMOUNTED;
    nChan = nPort;
    nResult = MC_CardProbe(nChan, nSlot);
    if (nResult != 0) return nResult;
    gMCCards[nPort][nSlot].uFlags &= ~MC_CARD_FORMATTED;
    fn_8009CB9C(nPort, nSlot, gMCCards[nPort][nSlot].nMemSize + 0xA000);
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
            for (i = 0; i < 127; i++) {
                nResult = fn_8009E280(nPort, nSlot, i, &stat);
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
// backup, and if it is good rename it to pName. A bad backup is deleted (-38). No backup: -37.
static s32 fn_8009EC30(s32 nPort, s32 nSlot, const char* pName, const char* pBackupName) {
    s32 nResult = MC_FileExists(nPort, nSlot, pBackupName);
    if (nResult == 0) {
        if (MC_FileExists(nPort, nSlot, pName) == 0) {
            nResult = MC_DeleteFile(nPort, nSlot, pName);
            if (nResult != 0) return nResult;
        }
        nResult = fn_8009EF68(nPort, nSlot);
        if (nResult == 0) return fn_8009CDA0(nPort, nSlot, pBackupName, pName);
        if (nResult == MC_ERR_BADDATA) {
            nResult = MC_DeleteFile(nPort, nSlot, pBackupName);
            return (nResult != 0) ? nResult : -38;
        }
        return nResult;
    }
    return (nResult != MC_ERR_NOFILE) ? nResult : -37;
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
s32 fn_8009EE28(s32 nPort, s32 nSlot) {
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

// Bring the save file images back: take the memory (while a hole is played the clip banks',
// SKALIB_LendBankMemory) and copy the first image back from ARAM.
void MC_RestoreSaveImages(void) {
    if (gpMCReadImage == NULL) {
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            gpMCReadImage = gpMCReplayReadImage = gpMCUserReadImage =
                (SaveImage*)SKALIB_LendBankMemory(MC_IMAGE_READ);
            gpMCWriteImage = gpMCReplayWriteImage = gpMCUserWriteImage =
                (SaveImage*)SKALIB_LendBankMemory(MC_IMAGE_WRITE);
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
    for (i = 0; i < 127; i++) {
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
    s32 nResult = fn_8009E130(0, 0, &gMCOpenFiles[nFile], pBuf, nLen, gMCFilePosition);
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
// beginning. pName "EASB" also hands it to the EA Sports Bio's code (fn_8012CCCC). uFlags is not used.
s32 MC_OpenFile(s32 nPort, s32 nSlot, const char* pName, u32 uFlags, s32* pnFile) {
    CARDFileInfo file;
    s32 nResult;
    gMCFilePosition = 0;
    if (gMCCurrentFile == -1) return MC_ERR_NOFILE;
    nResult = CARDFastOpen(nPort, gMCCurrentFile, &file);
    if (nResult != 0) return nResult;
    memcpy(&gMCOpenFiles[file.fileNo], &file, sizeof(CARDFileInfo));
    *pnFile = file.fileNo;
    if (strcmp("EASB", pName) == 0) {
        fn_8012CCCC(file.fileNo);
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
    if (strcmp("EASB", pName) == 0) {
        nResult = fn_8009DFD8(nPort, nSlot, pName, nLen, &file);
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

s32 fn_8009F6A0(s32 nPort, s32 nSlot) {
    CARDStat stat;
    int nChan = nPort;
    int i;
    for (i = 0; i < 127; i++) {
        if (CARDGetStatus(nChan, i, &stat) == CARD_RESULT_READY &&
            strstr(stat.fileName, "BASLUS-20572") != NULL) {
            return 0;
        }
    }
    return MC_ERR_NOFILE;
}

// Whether the card in this port had an I/O error.
s32 fn_8009F728(int nPort) {
    return gbMCCardIOError[nPort];
}

// 0 when the card can be used for files (present, formatted and mounted), read from the flags
// already noted without asking the card; else -4 (no card), -1 (not formatted) or
// MC_ERR_NOTMOUNTED.
s32 MC_CheckCardReady(s32 nPort, s32 nSlot) {
    u32 uFlags = gMCCards[nPort][nSlot].uFlags;
    if (!(uFlags & MC_CARD_PRESENT)) return -4;
    if (!(uFlags & MC_CARD_FORMATTED)) return -1;
    if (!(uFlags & MC_CARD_MOUNTED)) return MC_ERR_NOTMOUNTED;
    return 0;
}

// Vertex format 2: position (x, y, z floats), colour (RGBA8) and a texture coordinate (s, t floats).
void SD_InitVertexFormat(void) {
    GXSetVtxAttrFmt(2, GX_VA_POS, 1, 4, 0);
    GXSetVtxAttrFmt(2, 11, 1, 5, 0);
    GXSetVtxAttrFmt(2, 13, 1, 4, 0);
}

void SD_ShutdownVertexFormat_Empty(void) {
}

// Whether a multitap is plugged into the port (gbMCMultitapPluggedIn); MC_Connect sets it to 0 for both
// ports.
u8 MC_IsMultitapPluggedIn(int nPort) {
    return gbMCMultitapPluggedIn[nPort];
}

// Copies the card's noted state (MCCardState) into pState.
void MC_GetMC(MCCardState* pState, int nPort, int nSlot) {
    *pState = gMCCards[nPort][nSlot];
}

MCCardState* MC_pGetMC(s32 nPort, s32 nSlot) {
    return &gMCCards[nPort][nSlot];
}
