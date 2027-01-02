// SharedFileIOCallbacks.c: the memory-card callbacks EA's shared file library calls, over MC_Gc.c. A device
// is a port (eDevice / SFIO_DEVICES_PER_PORT) and a slot in it (the remainder); gpSFIOCard keeps the last
// error and result, which SFIO_eProcessCallback hands to the library.

#include "engine.h"
#include "core/easb.h"
#include "Common/SharedFileIO.h"
#include "core/memcard.h"

#define SFIO_DEVICES_PER_PORT 4
#define SFIO_MAX_MATCHING_FILES 10  // names one search takes

static void SFIO_vSetCurrentError(int MCError);
static void SFIO_vSetCurrentResult(int iResult);
static void SFIO_vFindCallback(const char* pSavename, SFIODeviceE eDevice);
static void SFIO_vFreeSpaceCallback(SFIODeviceE eDevice);
static void SFIO_vFreeEntryCallback(SFIODeviceE eDevice);
static void SFIO_vMountCallback(SFIODeviceE eDevice);
static void SFIO_vUnMountCallback(SFIODeviceE eDevice);
static void SFIO_vOpenCallback(const char* pPath, const char* pFilename, SFIODeviceE eDevice, u32 uMode);
static void SFIO_vCloseCallback(int iHandle);
static void SFIO_vCreateCallback(const char* pSavename, u32 uSize, SFIODeviceE eDevice);
static void SFIO_vDeleteCallback(const char* pPath, const char* pFilename, SFIODeviceE eDevice);
static void SFIO_vDestroyCallback(const char* pSavename, SFIODeviceE eDevice);
static void SFIO_vReadCallback(int iHandle, void* pBuffer, u32 uNumBytes);
static void SFIO_vWriteCallback(int iHandle, void* pBuffer, u32 uNumBytes);
static void SFIO_vSeekCallback(int iHandle, int iOffset, SFIOSeekE eSeek);
static void SFIO_vFlushCallback(int iHandle);
static void SFIO_vSetAttrCallback(int iHandle, u32 uAttr);
static SFIOErrorE SFIO_eProcessCallback(SFIOProcessE* pProcess, int* pResult);
static void SFIO_vGetFileCallback(char* pFilename);

SFIOCardState gSFIOCard;
SFIOCardState* gpSFIOCard = &gSFIOCard;

SFIOCallbacksT* SFIO_spGetCallbacks(void) {
    gpSFIOCard->callbacks.FindCallback = SFIO_vFindCallback;
    gpSFIOCard->callbacks.FreeSpaceCallback = SFIO_vFreeSpaceCallback;
    gpSFIOCard->callbacks.FreeEntryCallback = SFIO_vFreeEntryCallback;
    gpSFIOCard->callbacks.MountCallback = SFIO_vMountCallback;
    gpSFIOCard->callbacks.UnMountCallback = SFIO_vUnMountCallback;
    gpSFIOCard->callbacks.OpenCallback = SFIO_vOpenCallback;
    gpSFIOCard->callbacks.CloseCallback = SFIO_vCloseCallback;
    gpSFIOCard->callbacks.CreateCallback = SFIO_vCreateCallback;
    gpSFIOCard->callbacks.DeleteCallback = SFIO_vDeleteCallback;
    gpSFIOCard->callbacks.DestroyCallback = SFIO_vDestroyCallback;
    gpSFIOCard->callbacks.ReadCallback = SFIO_vReadCallback;
    gpSFIOCard->callbacks.WriteCallback = SFIO_vWriteCallback;
    gpSFIOCard->callbacks.SeekCallback = SFIO_vSeekCallback;
    gpSFIOCard->callbacks.FlushCallback = SFIO_vFlushCallback;
    gpSFIOCard->callbacks.SetAttrCallback = SFIO_vSetAttrCallback;
    gpSFIOCard->callbacks.ProcessCallback = SFIO_eProcessCallback;
    gpSFIOCard->callbacks.GetFileCallback = SFIO_vGetFileCallback;
    return &gpSFIOCard->callbacks;
}

// Looks for the save file. Of the files MC_FindFiles gives for pSavename, the first that the library
// takes as a save file name is kept in szFilename, with a result of 1; the result is 0 if there is none.
static void SFIO_vFindCallback(const char* pSavename, SFIODeviceE eDevice) {
    char pFilenames[SFIO_MAX_MATCHING_FILES][SFIO_FILENAME_SIZE];
    char* ppFilenames[SFIO_MAX_MATCHING_FILES];
    s32 iNumMatchingFiles;
    int error;
    int i;

    SFIO_vSetCurrentResult(0);
    for (i = 0; i < SFIO_MAX_MATCHING_FILES; i++) {
        ppFilenames[i] = pFilenames[i];
    }
    error = MC_FindFiles(eDevice / SFIO_DEVICES_PER_PORT, eDevice % SFIO_DEVICES_PER_PORT, pSavename,
                         ppFilenames, SFIO_MAX_MATCHING_FILES, &iNumMatchingFiles);
    if (error != 0) {
        SFIO_vSetCurrentError(error);
        return;
    }
    for (i = 0; i < iNumMatchingFiles; i++) {
        if (SFIOValidateFilename(ppFilenames[i])) {
            strcpy(gpSFIOCard->szFilename, ppFilenames[i]);
            SFIO_vSetCurrentError(0);
            SFIO_vSetCurrentResult(1);
            return;
        }
    }
    SFIO_vSetCurrentError(0);
}

// The library's error for each memory-card error, by -error.
s32 gSFIOCardErrorMap[SFIO_NUM_CARD_ERRORS] = {
    SFIO_ERROR_NONE,              // 0: success
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_UNFORMATTED
    SFIO_ERROR_UNKNOWN,           // 2
    SFIO_ERROR_NODEVICE,          // -MC_ERR_NOCARD
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_NOTPRESENT
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_INSSPACE
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_NAMETOOLONG
    SFIO_ERROR_UNKNOWN,           // 7
    SFIO_ERROR_UNKNOWN,           // 8
    SFIO_ERROR_UNKNOWN,           // 9
    SFIO_ERROR_UNKNOWN,           // 10
    SFIO_ERROR_UNKNOWN,           // 11
    SFIO_ERROR_NOFILE,            // -MC_ERR_NOFILE
    SFIO_ERROR_UNKNOWN,           // 13
    SFIO_ERROR_NOFILE,            // 14
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_NOUSER
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_NOREPLAY
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_REPLAYSFULL
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_BADDATA
    SFIO_ERROR_UNKNOWN,           // 19
    SFIO_ERROR_UNKNOWN,           // 20
    SFIO_ERROR_UNKNOWN,           // 21
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_MOUNTED
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_NOPERM
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_BROKEN
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_IOERROR
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_NOENT
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_CANCELED
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_UNKNOWN
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_ENCODING
    SFIO_ERROR_UNKNOWN,           // 30
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_WRONGDEVICE
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_EXIST
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_FATAL
    SFIO_ERROR_NOTENOUGHSPACE,    // -MC_ERR_LIMIT
    SFIO_ERROR_NODEVICE,          // -MC_ERR_NOTMOUNTED
    SFIO_ERROR_NOTENOUGHSPACE,    // -MC_ERR_USERSFULL
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_NOBACKUP
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_BADBACKUP
    SFIO_ERROR_UNKNOWN,           // 39
    SFIO_ERROR_UNKNOWN,           // 40
    SFIO_ERROR_UNKNOWN,           // 41
    SFIO_ERROR_UNKNOWN,           // 42
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_WRONGFILE
    SFIO_ERROR_UNKNOWN,           // -MC_ERR_CANNOTREOPEN
    SFIO_ERROR_UNKNOWN,           // 45
};

static void SFIO_vSetCurrentError(int MCError) {
    gpSFIOCard->nError = gSFIOCardErrorMap[-MCError];
}

static void SFIO_vSetCurrentResult(int iResult) {
    gpSFIOCard->nResult = iResult;
}

// The result is the card's free space in bytes.
static void SFIO_vFreeSpaceCallback(SFIODeviceE eDevice) {
    s32 iFreeSpace;

    SFIO_vSetCurrentError(MC_GetFreeSpace(eDevice / SFIO_DEVICES_PER_PORT, eDevice % SFIO_DEVICES_PER_PORT,
                                          &iFreeSpace));
    SFIO_vSetCurrentResult(iFreeSpace);
}

// The result is how many more files the card's directory has room for.
static void SFIO_vFreeEntryCallback(SFIODeviceE eDevice) {
    s32 iNumFreeEntries;

    SFIO_vSetCurrentError(MC_GetNumFreeEntries(eDevice / SFIO_DEVICES_PER_PORT,
                                               eDevice % SFIO_DEVICES_PER_PORT, ".", &iNumFreeEntries));
    SFIO_vSetCurrentResult(iNumFreeEntries);
}

static void SFIO_vMountCallback(SFIODeviceE eDevice) {
    int error = MC_MountCard(eDevice / SFIO_DEVICES_PER_PORT, eDevice % SFIO_DEVICES_PER_PORT);

    SFIO_vSetCurrentError(error);
    if (error == 0) {
        SFIO_vSetCurrentError(error);
    }
}

static void SFIO_vUnMountCallback(SFIODeviceE eDevice) {
    SFIO_vSetCurrentError(MC_UnmountCard(eDevice / SFIO_DEVICES_PER_PORT, eDevice % SFIO_DEVICES_PER_PORT));
}

// Opens the save file; the result is its file number, the iHandle of the calls below.
static void SFIO_vOpenCallback(const char* pPath, const char* pFilename, SFIODeviceE eDevice, u32 uMode) {
    s32 id;
    int error = MC_OpenFile(eDevice / SFIO_DEVICES_PER_PORT, eDevice % SFIO_DEVICES_PER_PORT, pFilename,
                            uMode, &id);

    SFIO_vSetCurrentError(error);
    if (error == 0) {
        SFIO_vSetCurrentResult(id);
    }
}

static void SFIO_vCloseCallback(int iHandle) {
    SFIO_vSetCurrentError(MC_CloseFile(iHandle));
}

// Creates the save file with uSize bytes.
static void SFIO_vCreateCallback(const char* pSavename, u32 uSize, SFIODeviceE eDevice) {
    int error = MC_CreateDirectory(eDevice / SFIO_DEVICES_PER_PORT, eDevice % SFIO_DEVICES_PER_PORT,
                                   pSavename, uSize);

    SFIO_vSetCurrentError(error);
    if (error != 0) return;
}

static void SFIO_vDeleteCallback(const char* pPath, const char* pFilename, SFIODeviceE eDevice) {
    int error = MC_DeleteFile(eDevice / SFIO_DEVICES_PER_PORT, eDevice % SFIO_DEVICES_PER_PORT, pFilename);

    SFIO_vSetCurrentError(error);
    if (error != 0) return;
}

// Deletes the save's directory. A GameCube save has none: the library passes an empty name here.
static void SFIO_vDestroyCallback(const char* pSavename, SFIODeviceE eDevice) {
    SFIO_vSetCurrentError(MC_DeleteDirectory(eDevice / SFIO_DEVICES_PER_PORT,
                                             eDevice % SFIO_DEVICES_PER_PORT, pSavename));
}

// Reads from the open file. The result is always uNumBytes: MC_ReadFile does not tell of a failed read.
static void SFIO_vReadCallback(int iHandle, void* pBuffer, u32 uNumBytes) {
    int error = MC_ReadFile(iHandle, pBuffer, uNumBytes, NULL);

    SFIO_vSetCurrentError(error);
    if (error != 0) {
        SFIO_vSetCurrentResult(0);
    } else {
        SFIO_vSetCurrentResult(uNumBytes);
    }
}

// Writes to the open file; the result is uNumBytes, or 0 on an I/O error, the only one MC_WriteFile gives.
static void SFIO_vWriteCallback(int iHandle, void* pBuffer, u32 uNumBytes) {
    int error = MC_WriteFile(iHandle, pBuffer, uNumBytes);

    SFIO_vSetCurrentError(error);
    if (error != 0) {
        SFIO_vSetCurrentResult(0);
    } else {
        SFIO_vSetCurrentResult(uNumBytes);
    }
}

static void SFIO_vSeekCallback(int iHandle, int iOffset, SFIOSeekE eSeek) {
    int error = MC_SeekFile(iHandle, iOffset, eSeek == SFIO_SEEK_SET);

    SFIO_vSetCurrentError(error);
    if (error != 0) return;
}

// MC_FlushFile has nothing to do on the GameCube: it always gives 0.
static void SFIO_vFlushCallback(int iHandle) {
    int error = MC_FlushFile(iHandle);

    SFIO_vSetCurrentError(error);
    if (error != 0) return;
}

// The attributes are dropped: MC_SetAttributesOnFile does nothing on the GameCube.
static void SFIO_vSetAttrCallback(int iHandle, u32 uAttr) {
    SFIO_vSetCurrentError(MC_SetAttributesOnFile(iHandle, uAttr));
}

// The library's update call. The callbacks above finish their work before they return, so the operation
// is always complete by now.
static SFIOErrorE SFIO_eProcessCallback(SFIOProcessE* pProcess, int* pResult) {
    *pResult = gpSFIOCard->nResult;
    *pProcess = SFIO_PROCESS_COMPLETE;
    return gpSFIOCard->nError;
}

// The save file's name, as SFIO_vFindCallback last found it.
static void SFIO_vGetFileCallback(char* pFilename) {
    snprintf(pFilename, SFIO_FILENAME_SIZE, "%s", gpSFIOCard->szFilename);
}
