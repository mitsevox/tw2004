// SharedFileIO.c: EA's shared file library. It opens, creates, reads, writes, closes and deletes a save
// file on the memory card, a step at a time.

#include "Common/TagFile.h"
#include "Common/TibExtMem.h"

static SFIOErrorE _SFIOValidateNoAction(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateMount(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateFind(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateSeekReadWrite(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateFlush(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateClose(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateUnMount(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateCreate(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateOpen(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateDelete(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateDestroy(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateGetFreeSpace(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateGetFreeEntry(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOValidateSetAttr(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);
static SFIOErrorE _SFIOProcessNoAction(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult);
static SFIOErrorE _SFIOProcessOpen(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult);
static SFIOErrorE _SFIOProcessSeekReadWrite(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult);
static SFIOErrorE _SFIOProcessClose(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult);
static SFIOErrorE _SFIOProcessRecover(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult);
static u32 SFIOGetHeaderSize(void);

SFIOProcessFncT SFIO_aProcessFncs[SFIO_ACTION_MAX] = {
    _SFIOProcessNoAction,          // SFIO_ACTION_NONE
    llSFIOProcessCreate,           // SFIO_ACTION_CREATE_MULTIDEVICE
    llSFIOProcessDelete,           // SFIO_ACTION_DELETE_MULTIDEVICE
    _SFIOProcessOpen,              // SFIO_ACTION_OPEN_MULTIDEVICE
    llSFIOProcessCreate,           // SFIO_ACTION_CREATE_SINGLEDEVICE
    llSFIOProcessDelete,           // SFIO_ACTION_DELETE_SINGLEDEVICE
    _SFIOProcessOpen,              // SFIO_ACTION_OPEN_SINGLEDEVICE
    _SFIOProcessClose,             // SFIO_ACTION_CLOSE
    _SFIOProcessSeekReadWrite,     // SFIO_ACTION_SEEK
    _SFIOProcessSeekReadWrite,     // SFIO_ACTION_WRITE
    _SFIOProcessSeekReadWrite,     // SFIO_ACTION_READ
    _SFIOProcessRecover,           // SFIO_ACTION_RECOVER_FLUSH
    _SFIOProcessRecover,           // SFIO_ACTION_RECOVER_CLOSE
    _SFIOProcessRecover,           // SFIO_ACTION_RECOVER_UNMOUNT
};

SFIOValidateFncT SFIO_aValidateFncs[SFIO_SUBACTION_MAX] = {
    _SFIOValidateNoAction,         // SFIO_SUBACTION_NONE
    _SFIOValidateMount,            // SFIO_SUBACTION_MOUNT
    _SFIOValidateFind,             // SFIO_SUBACTION_FIND
    _SFIOValidateGetFreeSpace,     // SFIO_SUBACTION_GETFREESPACE
    _SFIOValidateGetFreeEntry,     // SFIO_SUBACTION_GETFREEENTRY
    _SFIOValidateCreate,           // SFIO_SUBACTION_CREATE
    _SFIOValidateOpen,             // SFIO_SUBACTION_OPENICON
    _SFIOValidateSeekReadWrite,    // SFIO_SUBACTION_WRITEICON
    _SFIOValidateFlush,            // SFIO_SUBACTION_FLUSHICON
    _SFIOValidateClose,            // SFIO_SUBACTION_CLOSEICON
    _SFIOValidateOpen,             // SFIO_SUBACTION_OPENSYSTEM
    _SFIOValidateSeekReadWrite,    // SFIO_SUBACTION_WRITESYSTEM
    _SFIOValidateFlush,            // SFIO_SUBACTION_FLUSHSYSTEM
    _SFIOValidateClose,            // SFIO_SUBACTION_CLOSESYSTEM
    _SFIOValidateOpen,             // SFIO_SUBACTION_OPENDATA
    _SFIOValidateSeekReadWrite,    // SFIO_SUBACTION_WRITEDATA
    _SFIOValidateFlush,            // SFIO_SUBACTION_FLUSHDATA
    _SFIOValidateClose,            // SFIO_SUBACTION_CLOSEDATA
    _SFIOValidateDestroy,          // SFIO_SUBACTION_DESTROY
    _SFIOValidateDelete,           // SFIO_SUBACTION_DELETESYSTEM
    _SFIOValidateDelete,           // SFIO_SUBACTION_DELETEICON
    _SFIOValidateDelete,           // SFIO_SUBACTION_DELETEDATA
    _SFIOValidateOpen,             // SFIO_SUBACTION_OPEN
    _SFIOValidateSetAttr,          // SFIO_SUBACTION_SETATTR
    _SFIOValidateFlush,            // SFIO_SUBACTION_FLUSH
    _SFIOValidateClose,            // SFIO_SUBACTION_CLOSE
    _SFIOValidateUnMount,          // SFIO_SUBACTION_UNMOUNT
    _SFIOValidateSeekReadWrite,    // SFIO_SUBACTION_SEEK
    _SFIOValidateSeekReadWrite,    // SFIO_SUBACTION_WRITE
    _SFIOValidateSeekReadWrite,    // SFIO_SUBACTION_READ
};

SFIOActionDataT* SFIO_pActionData = NULL;
SFIOLibraryDataT* SFIO_pLibData = NULL;

// The first of the devices in a mask (SFIO_DEVICE_MASK).
#line 222 "../../../Source/Common/SharedFileIO/SharedFileIO.c"
static SFIODeviceE SFIOGetFirstDevice(u16 uDeviceMask) {
    SFIODeviceE eDevice = SFIO_DEVICE_FIRST;
    SFIO_ASSERT(SFIOIsInitialized());
    SFIO_ASSERT(uDeviceMask != 0);
    for (eDevice = SFIO_DEVICE_FIRST; eDevice <= SFIO_DEVICE_LAST; eDevice++) {
        if (SFIO_DEVICE_MASK(eDevice) & uDeviceMask) break;
    }
#line 240
    SFIO_ASSERT(eDevice <= SFIO_DEVICE_LAST);
    return eDevice;
}

// The last of them.
#line 277
static SFIODeviceE SFIOGetLastDevice(u16 uDeviceMask) {
    SFIODeviceE eDevice = SFIO_DEVICE_LAST;
    SFIO_ASSERT(SFIOIsInitialized());
    SFIO_ASSERT(uDeviceMask != 0);
    for (eDevice = SFIO_DEVICE_LAST; eDevice >= SFIO_DEVICE_FIRST; eDevice--) {
        if (SFIO_DEVICE_MASK(eDevice) & uDeviceMask) break;
    }
#line 295
    SFIO_ASSERT(eDevice >= SFIO_DEVICE_FIRST);
    return eDevice;
}

// The device a search goes to after the action's current one, up or down the mask; SFIO_DEVICE_INVALID
// when it has been over them all.
#line 335
SFIODeviceE SFIOGetNextDevice(u16 uDeviceMask, SFIOSortE eSort) {
    SFIODeviceE eDevice = SFIO_DEVICE_INVALID;
    s16 iDevice = 0;
    SFIO_ASSERT(SFIOIsInitialized());
    SFIO_ASSERT(uDeviceMask != 0);
    iDevice = SFIO_pActionData->FileDesc.eDevice;
    if (eSort == SFIO_SORT_ASCENDING) {
        iDevice++;
        while (iDevice <= SFIO_DEVICE_LAST) {
            if ((1 << iDevice) & uDeviceMask) break;
            iDevice++;
        }
        if (iDevice > SFIO_DEVICE_LAST) {
            eDevice = SFIO_DEVICE_INVALID;
        } else {
            eDevice = iDevice;
        }
    } else if (eSort == SFIO_SORT_DESCENDING) {
        iDevice--;
        while (iDevice >= SFIO_DEVICE_FIRST) {
            if ((1 << iDevice) & uDeviceMask) break;
            iDevice--;
        }
        if (iDevice < SFIO_DEVICE_FIRST) {
            eDevice = SFIO_DEVICE_INVALID;
        } else {
            eDevice = iDevice;
        }
    } else {
        return SFIO_ERROR_INTERNAL;
    }
    return eDevice;
}

// How many devices a mask has.
#line 425
static u32 SFIOGetNumDevices(u16 uDeviceMask) {
    u32 uNumDevices = 0;
    SFIODeviceE eDevice = SFIO_DEVICE_FIRST;
    SFIO_ASSERT(SFIOIsInitialized());
    SFIO_ASSERT(uDeviceMask != 0);
    for (eDevice = SFIO_DEVICE_FIRST; eDevice <= SFIO_DEVICE_LAST; eDevice++) {
        if (SFIO_DEVICE_MASK(eDevice) & uDeviceMask) {
            uNumDevices++;
        }
    }
#line 442
    SFIO_ASSERT(uNumDevices > 0);
    return uNumDevices;
}

// Keeps the error the running action is to end with. While the library closes down after a failure
// nothing replaces that failure.
void SFIOSetLastError(SFIOErrorE eError) {
    if (SFIO_pActionData->eAction != SFIO_ACTION_RECOVER_FLUSH &&
        SFIO_pActionData->eAction != SFIO_ACTION_RECOVER_CLOSE &&
        SFIO_pActionData->eAction != SFIO_ACTION_RECOVER_UNMOUNT) {
        SFIO_pActionData->eLastError = eError;
    }
}

SFIOErrorE SFIOGetLastError(void) {
    return SFIO_pActionData->eLastError;
}

// Closes down after a failure, once the caller has kept it with SFIOSetLastError: flushes the open file,
// then _SFIOProcessRecover closes it, unmounts the card and ends the action with the failure.
#line 535
SFIOErrorE SFIORecoverFlushStart(SFIOFileDescriptorT* pDescriptor, SFIOProcessE* pProcess) {
    SFIO_ASSERT(NULL != pDescriptor);
    SFIO_ASSERT(NULL != pProcess);
    *pProcess = SFIO_PROCESS_CONTINUE;
    SFIO_pActionData->eAction = SFIO_ACTION_RECOVER_FLUSH;
    SFIO_pActionData->eSubAction = SFIO_SUBACTION_FLUSH;
    SFIO_pLibData->Callbacks.FlushCallback(SFIO_pActionData->FileDesc.iHandle);
    return SFIO_ERROR_NONE;
}

// The same from the close on.
#line 581
SFIOErrorE SFIORecoverCloseStart(SFIOFileDescriptorT* pDescriptor, SFIOProcessE* pProcess) {
    SFIO_ASSERT(NULL != pDescriptor);
    SFIO_ASSERT(NULL != pProcess);
    *pProcess = SFIO_PROCESS_CONTINUE;
    SFIO_pActionData->eAction = SFIO_ACTION_RECOVER_CLOSE;
    SFIO_pActionData->eSubAction = SFIO_SUBACTION_CLOSE;
    SFIO_pLibData->Callbacks.CloseCallback(SFIO_pActionData->FileDesc.iHandle);
    return SFIO_ERROR_NONE;
}

// The same with only the unmount left to do.
#line 629
SFIOErrorE SFIORecoverUnMountStart(SFIODeviceE eDevice, SFIOProcessE* pProcess) {
    SFIO_ASSERT(SFIO_DEVICE_INVALID != eDevice);
    SFIO_ASSERT(NULL != pProcess);
    *pProcess = SFIO_PROCESS_CONTINUE;
    SFIO_pActionData->eAction = SFIO_ACTION_RECOVER_UNMOUNT;
    SFIO_pActionData->eSubAction = SFIO_SUBACTION_UNMOUNT;
    SFIO_pLibData->Callbacks.UnMountCallback(eDevice);
    return SFIO_ERROR_NONE;
}

// The validators, one for each kind of step. _SFIOValidateNoAction, for when no step runs, lets every error
// through. The others list the steps they are for and the errors those may end with: one of those goes
// through as it is, any other becomes SFIO_ERROR_UNEXPECTEDERROR, and a step not listed gives
// SFIO_ERROR_INTERNAL.

static SFIOErrorE _SFIOValidateNoAction(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    return eError;
}

static SFIOErrorE _SFIOValidateMount(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_MOUNT)) {
#line 719
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NODEVICE || eError == SFIO_ERROR_UNKNOWN)) {
#line 727
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

static SFIOErrorE _SFIOValidateFind(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_FIND)) {
#line 767
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NOFILE || eError == SFIO_ERROR_NODEVICE ||
          eError == SFIO_ERROR_INVALIDDEVICE || eError == SFIO_ERROR_UNKNOWN)) {
#line 777
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

static SFIOErrorE _SFIOValidateSeekReadWrite(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_SEEK ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_READ ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_WRITE ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_WRITEICON ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_WRITESYSTEM ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_FLUSH)) {
#line 822
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NODEVICE || eError == SFIO_ERROR_NOFILE ||
          eError == SFIO_ERROR_INVALIDDEVICE || eError == SFIO_ERROR_NOTENOUGHSPACE ||
          eError == SFIO_ERROR_INVALIDCALL || eError == SFIO_ERROR_UNKNOWN ||
          eError == SFIO_ERROR_RESULTOUTOFRANGE)) {
#line 836
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

static SFIOErrorE _SFIOValidateFlush(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_FLUSH ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_FLUSHICON ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_FLUSHSYSTEM ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_FLUSHDATA)) {
#line 879
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NODEVICE || eError == SFIO_ERROR_NOFILE ||
          eError == SFIO_ERROR_INVALIDDEVICE || eError == SFIO_ERROR_UNKNOWN)) {
#line 889
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

static SFIOErrorE _SFIOValidateClose(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_CLOSE ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_CLOSEICON ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_CLOSESYSTEM ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_CLOSEDATA)) {
#line 932
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NODEVICE || eError == SFIO_ERROR_NOFILE ||
          eError == SFIO_ERROR_INVALIDDEVICE || eError == SFIO_ERROR_UNKNOWN)) {
#line 942
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

static SFIOErrorE _SFIOValidateUnMount(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_UNMOUNT)) {
#line 982
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NODEVICE ||
          eError == SFIO_ERROR_INVALIDDEVICE || eError == SFIO_ERROR_UNKNOWN)) {
#line 991
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

static SFIOErrorE _SFIOValidateCreate(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_CREATE)) {
#line 1031
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NODEVICE ||
          eError == SFIO_ERROR_INVALIDDEVICE || eError == SFIO_ERROR_NOTENOUGHSPACE ||
          eError == SFIO_ERROR_FILEALREADYEXISTS || eError == SFIO_ERROR_UNKNOWN)) {
#line 1042
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

static SFIOErrorE _SFIOValidateOpen(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_OPEN ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_OPENICON ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_OPENDATA ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_OPENSYSTEM)) {
#line 1085
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NODEVICE || eError == SFIO_ERROR_NOFILE ||
          eError == SFIO_ERROR_INVALIDDEVICE || eError == SFIO_ERROR_INVALIDCALL ||
          eError == SFIO_ERROR_UNKNOWN)) {
#line 1096
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

static SFIOErrorE _SFIOValidateDelete(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_DELETEICON ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_DELETEDATA ||
          SFIO_pActionData->eSubAction == SFIO_SUBACTION_DELETESYSTEM)) {
#line 1138
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NODEVICE || eError == SFIO_ERROR_NOFILE ||
          eError == SFIO_ERROR_INVALIDDEVICE || eError == SFIO_ERROR_INVALIDCALL ||
          eError == SFIO_ERROR_NOTEMPTY || eError == SFIO_ERROR_FILEINUSE ||
          eError == SFIO_ERROR_UNKNOWN)) {
#line 1151
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

static SFIOErrorE _SFIOValidateDestroy(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_DESTROY)) {
#line 1191
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NODEVICE || eError == SFIO_ERROR_NOFILE ||
          eError == SFIO_ERROR_INVALIDDEVICE || eError == SFIO_ERROR_INVALIDCALL ||
          eError == SFIO_ERROR_UNKNOWN)) {
#line 1202
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

static SFIOErrorE _SFIOValidateGetFreeSpace(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_GETFREESPACE)) {
#line 1242
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NODEVICE || eError == SFIO_ERROR_UNKNOWN)) {
#line 1250
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

static SFIOErrorE _SFIOValidateGetFreeEntry(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_GETFREEENTRY)) {
#line 1290
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NODEVICE || eError == SFIO_ERROR_UNKNOWN)) {
#line 1298
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

static SFIOErrorE _SFIOValidateSetAttr(SFIOErrorE eError, SFIOProcessE eProcess, int iResult) {
    if (!(SFIO_pActionData->eSubAction == SFIO_SUBACTION_SETATTR)) {
#line 1338
        SFIO_ASSERT(0);
        return SFIO_ERROR_INTERNAL;
    }
    if (!(eError == SFIO_ERROR_NONE || eError == SFIO_ERROR_NODEVICE || eError == SFIO_ERROR_NOFILE ||
          eError == SFIO_ERROR_INVALIDDEVICE || eError == SFIO_ERROR_UNKNOWN)) {
#line 1348
        SFIO_ASSERT(0);
        return SFIO_ERROR_UNEXPECTEDERROR;
    }
    return eError;
}

// The process functions, each run when a step of its kind of action ends. Creates and deletes have theirs in
// llSharedFileIO.c.

static SFIOErrorE _SFIOProcessNoAction(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    return eError;
}

// The next step of an open: mount the card, look for the save, which must exist, and open its file; the card
// stays mounted. A search over several cards moves on when a card is missing or does not hold the save; any
// other failure ends it.
static SFIOErrorE _SFIOProcessOpen(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    char aFullPath[SFIO_MAX_FILENAME];
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(SFIO_pActionData->eAction == SFIO_ACTION_OPEN_MULTIDEVICE ||
          SFIO_pActionData->eAction == SFIO_ACTION_OPEN_SINGLEDEVICE)) {
        return SFIO_ERROR_INTERNAL;
    }
    *pProcess = SFIO_PROCESS_CONTINUE;
    switch (SFIO_pActionData->eSubAction) {
    case SFIO_SUBACTION_MOUNT:
        if (eError == SFIO_ERROR_NONE) {
            llSFIOMakeSearchName(aFullPath, &SFIO_pLibData->SysData, SFIO_pActionData->FileDesc.aSharedName);
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_FIND;
            SFIO_pLibData->Callbacks.FindCallback(aFullPath, SFIO_pActionData->FileDesc.eDevice);
        } else if (eError == SFIO_ERROR_NODEVICE) {
            if (SFIO_pActionData->eAction == SFIO_ACTION_OPEN_MULTIDEVICE) {
                SFIO_pActionData->FileDesc.eDevice =
                    SFIOGetNextDevice(SFIO_pLibData->uDeviceMask, SFIO_pActionData->eSort);
                if (SFIO_pActionData->FileDesc.eDevice != SFIO_DEVICE_INVALID) {
                    SFIO_pActionData->eSubAction = SFIO_SUBACTION_MOUNT;
                    SFIO_pLibData->Callbacks.MountCallback(SFIO_pActionData->FileDesc.eDevice);
                    return SFIO_ERROR_NONE;
                }
            }
            *pProcess = SFIO_PROCESS_COMPLETE;
            return eError;
        } else {
            *pProcess = SFIO_PROCESS_COMPLETE;
            return eError;
        }
        break;
    case SFIO_SUBACTION_FIND:
        if (eError == SFIO_ERROR_NONE) {
            if (*pResult == TRUE) {
                llSFIOMakeNames(SFIO_pActionData->FileDesc.aDirectory, SFIO_pActionData->FileDesc.aFilename,
                                &SFIO_pLibData->SysData, SFIO_pActionData->FileDesc.aSharedName);
                SFIO_pActionData->eSubAction = SFIO_SUBACTION_OPEN;
                SFIO_pLibData->Callbacks.OpenCallback(SFIO_pActionData->FileDesc.aDirectory,
                                                      SFIO_pActionData->FileDesc.aFilename,
                                                      SFIO_pActionData->FileDesc.eDevice,
                                                      SFIO_OPEN_EXISTING);
            } else if (*pResult == FALSE) {
                SFIOSetLastError(SFIO_ERROR_NOFILE);
                SFIO_pActionData->eSubAction = SFIO_SUBACTION_UNMOUNT;
                SFIO_pLibData->Callbacks.UnMountCallback(SFIO_pActionData->FileDesc.eDevice);
            } else {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_RESULTOUTOFRANGE;
            }
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverUnMountStart(SFIO_pActionData->FileDesc.eDevice, pProcess);
        }
        break;
    case SFIO_SUBACTION_OPEN:
        if (eError == SFIO_ERROR_NONE) {
            if (*pResult >= 0) {
                SFIO_pActionData->FileDesc.iHandle = *pResult;
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_NONE;
            } else {
                SFIO_pActionData->FileDesc.iHandle = *pResult;
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_RESULTOUTOFRANGE;
            }
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverUnMountStart(SFIO_pActionData->FileDesc.eDevice, pProcess);
        }
        break;
    case SFIO_SUBACTION_UNMOUNT:
        if (eError == SFIO_ERROR_NONE) {
            if (SFIO_pActionData->eAction == SFIO_ACTION_CREATE_SINGLEDEVICE ||
                SFIO_pActionData->eAction == SFIO_ACTION_OPEN_SINGLEDEVICE) {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIOGetLastError();
            } else if (SFIOGetLastError() == SFIO_ERROR_NONE) {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_NONE;
            } else {
                SFIO_pActionData->FileDesc.eDevice =
                    SFIOGetNextDevice(SFIO_pLibData->uDeviceMask, SFIO_pActionData->eSort);
                if (SFIO_pActionData->FileDesc.eDevice != SFIO_DEVICE_INVALID) {
                    SFIO_pActionData->eSubAction = SFIO_SUBACTION_MOUNT;
                    SFIO_pLibData->Callbacks.MountCallback(SFIO_pActionData->FileDesc.eDevice);
                    return SFIO_ERROR_NONE;
                } else {
                    *pProcess = SFIO_PROCESS_COMPLETE;
                    return SFIOGetLastError();
                }
            }
        } else {
            *pProcess = SFIO_PROCESS_COMPLETE;
            return eError;
        }
        break;
    default:
        *pProcess = SFIO_PROCESS_COMPLETE;
        return SFIO_ERROR_INTERNAL;
        break;
    }
    return SFIO_ERROR_NONE;
}

// The end of a seek, write or read. After an error the file is closed and the card unmounted before the
// action ends; a write or read of another size than asked for also fails, but leaves the file open.
static SFIOErrorE _SFIOProcessSeekReadWrite(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(SFIO_pActionData->eAction == SFIO_ACTION_SEEK || SFIO_pActionData->eAction == SFIO_ACTION_READ ||
          SFIO_pActionData->eAction == SFIO_ACTION_WRITE)) {
        return SFIO_ERROR_INTERNAL;
    }
    *pProcess = SFIO_PROCESS_CONTINUE;
    switch (SFIO_pActionData->eSubAction) {
    case SFIO_SUBACTION_SEEK:
        if (eError == SFIO_ERROR_NONE) {
            *pProcess = SFIO_PROCESS_COMPLETE;
            return SFIO_ERROR_NONE;
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverFlushStart(&SFIO_pActionData->FileDesc, pProcess);
        }
        break;
    case SFIO_SUBACTION_WRITE:
    case SFIO_SUBACTION_READ:
        if (eError == SFIO_ERROR_NONE) {
            if (SFIO_pActionData->iExpected == *pResult) {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_NONE;
            } else {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_RESULTOUTOFRANGE;
            }
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverFlushStart(&SFIO_pActionData->FileDesc, pProcess);
        }
        break;
    default:
        *pProcess = SFIO_PROCESS_COMPLETE;
        return SFIO_ERROR_INTERNAL;
        break;
    }
    return SFIO_ERROR_NONE;
}

// The next step of a close: flush the file, close it and unmount the card. After an error the steps left
// still run, and the close ends with that error.
static SFIOErrorE _SFIOProcessClose(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(SFIO_pActionData->eAction == SFIO_ACTION_CLOSE)) return SFIO_ERROR_INTERNAL;
    *pProcess = SFIO_PROCESS_CONTINUE;
    switch (SFIO_pActionData->eSubAction) {
    case SFIO_SUBACTION_FLUSH:
        if (eError == SFIO_ERROR_NONE) {
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_CLOSE;
            SFIO_pLibData->Callbacks.CloseCallback(SFIO_pActionData->FileDesc.iHandle);
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverCloseStart(&SFIO_pActionData->FileDesc, pProcess);
        }
        break;
    case SFIO_SUBACTION_CLOSE:
        if (eError == SFIO_ERROR_NONE) {
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_UNMOUNT;
            SFIO_pLibData->Callbacks.UnMountCallback(SFIO_pActionData->FileDesc.eDevice);
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverUnMountStart(SFIO_pActionData->FileDesc.eDevice, pProcess);
        }
        break;
    case SFIO_SUBACTION_UNMOUNT:
        if (eError == SFIO_ERROR_NONE) {
            *pProcess = SFIO_PROCESS_COMPLETE;
            return SFIO_ERROR_NONE;
        } else {
            *pProcess = SFIO_PROCESS_COMPLETE;
            return eError;
        }
        break;
    default:
        *pProcess = SFIO_PROCESS_COMPLETE;
        return SFIO_ERROR_INTERNAL;
        break;
    }
    return SFIO_ERROR_NONE;
}

// The next step of closing down after a failure: flush, close and unmount, from the step it started at on.
// Errors on the way are ignored; the action ends with the failure.
static SFIOErrorE _SFIOProcessRecover(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(SFIO_pActionData->eAction == SFIO_ACTION_RECOVER_FLUSH ||
          SFIO_pActionData->eAction == SFIO_ACTION_RECOVER_CLOSE ||
          SFIO_pActionData->eAction == SFIO_ACTION_RECOVER_UNMOUNT)) {
        return SFIO_ERROR_INTERNAL;
    }
    *pProcess = SFIO_PROCESS_CONTINUE;
    switch (SFIO_pActionData->eSubAction) {
    case SFIO_SUBACTION_FLUSH:
        SFIO_pActionData->eSubAction = SFIO_SUBACTION_CLOSE;
        SFIO_pLibData->Callbacks.CloseCallback(SFIO_pActionData->FileDesc.iHandle);
        break;
    case SFIO_SUBACTION_CLOSE:
        SFIO_pActionData->eSubAction = SFIO_SUBACTION_UNMOUNT;
        SFIO_pLibData->Callbacks.UnMountCallback(SFIO_pActionData->FileDesc.eDevice);
        break;
    case SFIO_SUBACTION_UNMOUNT:
        *pProcess = SFIO_PROCESS_COMPLETE;
        return SFIOGetLastError();
        break;
    default:
        *pProcess = SFIO_PROCESS_COMPLETE;
        return SFIO_ERROR_INTERNAL;
        break;
    }
    return SFIO_ERROR_NONE;
}

BOOL SFIOIsInitialized(void) {
    return SFIO_pLibData != NULL;
}

// Starts the library: pDeviceList lists the devices to use, ended by SFIO_DEVICE_INVALID, pCallbacks has the
// game's card functions, all of which must be there, and uMemID is the heap to allocate from.
SFIOErrorE SFIOInit(SFIODeviceE* pDeviceList, const SFIOCallbacksT* pCallbacks, u32 uMemID) {
    SFIODeviceE* pDevice = NULL;
    u8 uNumDevices = 0;
    if (SFIOIsInitialized()) return SFIO_ERROR_INITIALIZED;
    if (pDeviceList == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (*pDeviceList == SFIO_DEVICE_INVALID) return SFIO_ERROR_INVALIDPARAMETERS;
    if (pCallbacks == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (!(pCallbacks->FindCallback && pCallbacks->FreeSpaceCallback && pCallbacks->FreeEntryCallback &&
          pCallbacks->MountCallback && pCallbacks->UnMountCallback && pCallbacks->OpenCallback &&
          pCallbacks->CloseCallback && pCallbacks->CreateCallback && pCallbacks->DeleteCallback &&
          pCallbacks->DestroyCallback && pCallbacks->ReadCallback && pCallbacks->WriteCallback &&
          pCallbacks->SeekCallback && pCallbacks->FlushCallback && pCallbacks->SetAttrCallback &&
          pCallbacks->ProcessCallback && pCallbacks->GetFileCallback)) {
        return SFIO_ERROR_INVALIDPARAMETERS;
    }
    if (SFIO_pLibData != NULL || SFIO_pActionData != NULL) return SFIO_ERROR_INITIALIZED;
#line 2157
    SFIO_pLibData = TibExtMemAlloc(uMemID, sizeof(SFIOLibraryDataT), 4, __FILE__, __LINE__);
    if (SFIO_pLibData == NULL) return SFIO_ERROR_OUTOFMEMORY;
#line 2162
    SFIO_pActionData = TibExtMemAlloc(uMemID, sizeof(SFIOActionDataT), 4, __FILE__, __LINE__);
    if (SFIO_pActionData == NULL) return SFIO_ERROR_OUTOFMEMORY;
    SFIO_pLibData->uMemID = uMemID;
    SFIO_pLibData->uDeviceMask = 0;
    pDevice = pDeviceList;
    while (*pDevice != SFIO_DEVICE_INVALID) {
        if (!((*pDevice <= SFIO_DEVICE_LAST && *pDevice >= SFIO_DEVICE_FIRST) ||
              *pDevice == SFIO_DEVICE_ALL)) {
            return SFIO_ERROR_INVALIDDEVICE;
        }
        if (uNumDevices == SFIO_DEVICE_MAX) return SFIO_ERROR_INVALIDPARAMETERS;
        if (*pDevice == SFIO_DEVICE_ALL) {
            signed char iDevice = 0;
            for (iDevice = SFIO_DEVICE_FIRST; iDevice <= SFIO_DEVICE_LAST; iDevice++) {
                SFIO_pLibData->uDeviceMask |= SFIO_DEVICE_MASK(iDevice);
            }
        } else {
            SFIO_pLibData->uDeviceMask |= SFIO_DEVICE_MASK(*pDevice);
        }
        pDevice++;
        uNumDevices++;
    }
    SFIO_pLibData->Callbacks.FindCallback = pCallbacks->FindCallback;
    SFIO_pLibData->Callbacks.FreeSpaceCallback = pCallbacks->FreeSpaceCallback;
    SFIO_pLibData->Callbacks.FreeEntryCallback = pCallbacks->FreeEntryCallback;
    SFIO_pLibData->Callbacks.MountCallback = pCallbacks->MountCallback;
    SFIO_pLibData->Callbacks.UnMountCallback = pCallbacks->UnMountCallback;
    SFIO_pLibData->Callbacks.OpenCallback = pCallbacks->OpenCallback;
    SFIO_pLibData->Callbacks.CloseCallback = pCallbacks->CloseCallback;
    SFIO_pLibData->Callbacks.CreateCallback = pCallbacks->CreateCallback;
    SFIO_pLibData->Callbacks.DeleteCallback = pCallbacks->DeleteCallback;
    SFIO_pLibData->Callbacks.DestroyCallback = pCallbacks->DestroyCallback;
    SFIO_pLibData->Callbacks.ReadCallback = pCallbacks->ReadCallback;
    SFIO_pLibData->Callbacks.WriteCallback = pCallbacks->WriteCallback;
    SFIO_pLibData->Callbacks.SeekCallback = pCallbacks->SeekCallback;
    SFIO_pLibData->Callbacks.FlushCallback = pCallbacks->FlushCallback;
    SFIO_pLibData->Callbacks.SetAttrCallback = pCallbacks->SetAttrCallback;
    SFIO_pLibData->Callbacks.ProcessCallback = pCallbacks->ProcessCallback;
    SFIO_pLibData->Callbacks.GetFileCallback = pCallbacks->GetFileCallback;
    SFIO_pLibData->pProcessFncs = SFIO_aProcessFncs;
    SFIO_pLibData->pValidateFncs = SFIO_aValidateFncs;
    SFIO_pActionData->eAction = SFIO_ACTION_NONE;
    SFIO_pActionData->eSubAction = SFIO_SUBACTION_NONE;
    return SFIO_ERROR_NONE;
}

SFIOErrorE SFIOShutdown(void) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (!(SFIO_pLibData != NULL && SFIO_pActionData != NULL)) return SFIO_ERROR_NOTINITIALIZED;
    SFIO_pLibData->Callbacks.FindCallback = NULL;
    SFIO_pLibData->Callbacks.FreeSpaceCallback = NULL;
    SFIO_pLibData->Callbacks.FreeEntryCallback = NULL;
    SFIO_pLibData->Callbacks.MountCallback = NULL;
    SFIO_pLibData->Callbacks.UnMountCallback = NULL;
    SFIO_pLibData->Callbacks.OpenCallback = NULL;
    SFIO_pLibData->Callbacks.CloseCallback = NULL;
    SFIO_pLibData->Callbacks.CreateCallback = NULL;
    SFIO_pLibData->Callbacks.DeleteCallback = NULL;
    SFIO_pLibData->Callbacks.DestroyCallback = NULL;
    SFIO_pLibData->Callbacks.ReadCallback = NULL;
    SFIO_pLibData->Callbacks.WriteCallback = NULL;
    SFIO_pLibData->Callbacks.SeekCallback = NULL;
    SFIO_pLibData->Callbacks.FlushCallback = NULL;
    SFIO_pLibData->Callbacks.SetAttrCallback = NULL;
    SFIO_pLibData->Callbacks.ProcessCallback = NULL;
    SFIO_pLibData->Callbacks.GetFileCallback = NULL;
    SFIO_pActionData->eAction = SFIO_ACTION_NONE;
    SFIO_pActionData->eSubAction = SFIO_SUBACTION_NONE;
    TibExtMemFree(SFIO_pLibData->uMemID, SFIO_pActionData, sizeof(SFIOActionDataT), 4);
    SFIO_pActionData = NULL;
    TibExtMemFree(SFIO_pLibData->uMemID, SFIO_pLibData, sizeof(SFIOLibraryDataT), 4);
    SFIO_pLibData = NULL;
    return SFIO_ERROR_NONE;
}

// Gives the caller the save the last action worked on, to hand back to the calls that act on an open one.
SFIOErrorE SFIOGetStorageMediaInfo(SFIOFileDescriptorT* pDescriptor) {
    if (pDescriptor == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    memcpy(pDescriptor, &SFIO_pActionData->FileDesc, sizeof(SFIOFileDescriptorT));
    return SFIO_ERROR_NONE;
}

// Start a delete: pick the device (or start searching for one) and mount it.
SFIOErrorE SFIODeleteStart(const char* pName, SFIODeviceE eDevice, SFIOSortE eSort) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pName == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (!(eDevice == SFIO_DEVICE_INVALID
          || (eDevice <= SFIO_DEVICE_LAST && eDevice >= SFIO_DEVICE_FIRST))) return SFIO_ERROR_INVALIDDEVICE;
    if (eDevice != SFIO_DEVICE_INVALID) {
        if (!(u16)((1 << eDevice) & SFIO_pLibData->uDeviceMask)) return SFIO_ERROR_UNSUPPORTEDDEVICE;
    }
    if (SFIO_pActionData->eAction != SFIO_ACTION_NONE) return SFIO_ERROR_INVALIDCALL;
    memset(&SFIO_pActionData->FileDesc, 0, sizeof(SFIOFileDescriptorT));
    if (eDevice == SFIO_DEVICE_INVALID) {
        if (SFIOGetNumDevices(SFIO_pLibData->uDeviceMask) == 1) {
            SFIO_pActionData->FileDesc.eDevice = SFIOGetFirstDevice(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_DELETE_SINGLEDEVICE;
        } else if (eSort == SFIO_SORT_ASCENDING) {
            SFIO_pActionData->FileDesc.eDevice = SFIOGetFirstDevice(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_DELETE_MULTIDEVICE;
        } else if (eSort == SFIO_SORT_DESCENDING) {
            SFIO_pActionData->FileDesc.eDevice = SFIOGetLastDevice(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_DELETE_MULTIDEVICE;
        } else {
            return SFIO_ERROR_INVALIDPARAMETERS;
        }
    } else {
        SFIO_pActionData->FileDesc.eDevice = eDevice;
        SFIO_pActionData->eAction = SFIO_ACTION_DELETE_SINGLEDEVICE;
    }
    SFIOSetLastError(SFIO_ERROR_NONE);
    strcpy(SFIO_pActionData->FileDesc.aSharedName, pName);
    SFIO_pActionData->eSort = eSort;
    llSFIOEnableSharing(TRUE);
    SFIO_pLibData->Callbacks.MountCallback(SFIO_pActionData->FileDesc.eDevice);
    SFIO_pActionData->eSubAction = SFIO_SUBACTION_MOUNT;
    return SFIO_ERROR_NONE;
}

// Start a create, as SFIODeleteStart starts a delete. Create caps the name at 25 chars.
SFIOErrorE SFIOCreateStart(const char* pName, SFIODeviceE eDevice, SFIOSortE eSort) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pName == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (strlen(pName) > 25) return SFIO_ERROR_INVALIDPARAMETERS;
    if (!(eDevice == SFIO_DEVICE_INVALID
          || (eDevice <= SFIO_DEVICE_LAST && eDevice >= SFIO_DEVICE_FIRST))) return SFIO_ERROR_INVALIDDEVICE;
    if (eDevice != SFIO_DEVICE_INVALID) {
        if (!(u16)((1 << eDevice) & SFIO_pLibData->uDeviceMask)) return SFIO_ERROR_UNSUPPORTEDDEVICE;
    }
    if (SFIO_pActionData->eAction != SFIO_ACTION_NONE) return SFIO_ERROR_INVALIDCALL;
    memset(&SFIO_pActionData->FileDesc, 0, sizeof(SFIOFileDescriptorT));
    if (eDevice == SFIO_DEVICE_INVALID) {
        if (SFIOGetNumDevices(SFIO_pLibData->uDeviceMask) == 1) {
            SFIO_pActionData->FileDesc.eDevice = SFIOGetFirstDevice(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_CREATE_SINGLEDEVICE;
        } else if (eSort == SFIO_SORT_ASCENDING) {
            SFIO_pActionData->FileDesc.eDevice = SFIOGetFirstDevice(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_CREATE_MULTIDEVICE;
        } else if (eSort == SFIO_SORT_DESCENDING) {
            SFIO_pActionData->FileDesc.eDevice = SFIOGetLastDevice(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_CREATE_MULTIDEVICE;
        } else {
            return SFIO_ERROR_INVALIDPARAMETERS;
        }
    } else {
        SFIO_pActionData->FileDesc.eDevice = eDevice;
        SFIO_pActionData->eAction = SFIO_ACTION_CREATE_SINGLEDEVICE;
    }
    SFIOSetLastError(SFIO_ERROR_NONE);
    strcpy(SFIO_pActionData->FileDesc.aSharedName, pName);
    SFIO_pActionData->eSort = eSort;
    llSFIOEnableSharing(TRUE);
    SFIO_pLibData->Callbacks.MountCallback(SFIO_pActionData->FileDesc.eDevice);
    SFIO_pActionData->eSubAction = SFIO_SUBACTION_MOUNT;
    return SFIO_ERROR_NONE;
}

SFIOErrorE SFIOOpenStart(const char* pName, SFIODeviceE eDevice, SFIOSortE eSort) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pName == NULL) return SFIO_ERROR_INVALIDPARAMETERS;

    if (!(eDevice == SFIO_DEVICE_INVALID
          || (eDevice <= SFIO_DEVICE_LAST && eDevice >= SFIO_DEVICE_FIRST))) return SFIO_ERROR_INVALIDDEVICE;
    if (eDevice != SFIO_DEVICE_INVALID) {
        if (!(u16)((1 << eDevice) & SFIO_pLibData->uDeviceMask)) return SFIO_ERROR_UNSUPPORTEDDEVICE;
    }
    if (SFIO_pActionData->eAction != SFIO_ACTION_NONE) return SFIO_ERROR_INVALIDCALL;
    memset(&SFIO_pActionData->FileDesc, 0, sizeof(SFIOFileDescriptorT));
    if (eDevice == SFIO_DEVICE_INVALID) {
        if (SFIOGetNumDevices(SFIO_pLibData->uDeviceMask) == 1) {
            SFIO_pActionData->FileDesc.eDevice = SFIOGetFirstDevice(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_OPEN_SINGLEDEVICE;
        } else if (eSort == SFIO_SORT_ASCENDING) {
            SFIO_pActionData->FileDesc.eDevice = SFIOGetFirstDevice(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_OPEN_MULTIDEVICE;
        } else if (eSort == SFIO_SORT_DESCENDING) {
            SFIO_pActionData->FileDesc.eDevice = SFIOGetLastDevice(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_OPEN_MULTIDEVICE;
        } else {
            return SFIO_ERROR_INVALIDPARAMETERS;
        }
    } else {
        SFIO_pActionData->FileDesc.eDevice = eDevice;
        SFIO_pActionData->eAction = SFIO_ACTION_OPEN_SINGLEDEVICE;
    }
    SFIOSetLastError(SFIO_ERROR_NONE);
    strcpy(SFIO_pActionData->FileDesc.aSharedName, pName);
    SFIO_pActionData->eSort = eSort;
    llSFIOEnableSharing(TRUE);
    SFIO_pLibData->Callbacks.MountCallback(SFIO_pActionData->FileDesc.eDevice);
    SFIO_pActionData->eSubAction = SFIO_SUBACTION_MOUNT;
    return SFIO_ERROR_NONE;
}

// Close the session: copy the caller's session info back and start the close with a flush.
SFIOErrorE SFIOCloseStart(SFIOFileDescriptorT* pSession) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pSession == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (SFIO_pActionData->eAction != SFIO_ACTION_NONE) return SFIO_ERROR_INVALIDCALL;
    memcpy(&SFIO_pActionData->FileDesc, pSession, sizeof(SFIOFileDescriptorT));
    SFIO_pActionData->eAction = SFIO_ACTION_CLOSE;
    SFIO_pActionData->eSubAction = SFIO_SUBACTION_FLUSH;
    SFIO_pLibData->Callbacks.FlushCallback(pSession->iHandle);
    return SFIO_ERROR_NONE;
}

// Seek within the open save. SFIO_SEEK_SET adds the header size, so uOffset counts from the data.
SFIOErrorE SFIOSeekStart(SFIOFileDescriptorT* pSession, u32 uOffset, SFIOSeekE eSeek) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pSession == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (SFIO_pActionData->eAction != SFIO_ACTION_NONE) return SFIO_ERROR_INVALIDCALL;
    SFIO_pActionData->eAction = SFIO_ACTION_SEEK;
    SFIO_pActionData->eSubAction = SFIO_SUBACTION_SEEK;
    SFIOSetLastError(SFIO_ERROR_NONE);
    memcpy(&SFIO_pActionData->FileDesc, pSession, sizeof(SFIOFileDescriptorT));
    if (eSeek == SFIO_SEEK_SET) {
        SFIO_pActionData->iExpected = uOffset + SFIOGetHeaderSize();
        SFIO_pLibData->Callbacks.SeekCallback(SFIO_pActionData->FileDesc.iHandle,
                                              uOffset + SFIOGetHeaderSize(), eSeek);
    } else {
        SFIO_pActionData->iExpected = uOffset;
        SFIO_pLibData->Callbacks.SeekCallback(SFIO_pActionData->FileDesc.iHandle, uOffset, eSeek);
    }
    return SFIO_ERROR_NONE;
}

SFIOErrorE SFIOReadStart(SFIOFileDescriptorT* pSession, void* pBuffer, u32 uSize) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pSession == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (SFIO_pActionData->eAction != SFIO_ACTION_NONE) return SFIO_ERROR_INVALIDCALL;
    SFIO_pActionData->eAction = SFIO_ACTION_READ;
    SFIO_pActionData->eSubAction = SFIO_SUBACTION_READ;
    SFIOSetLastError(SFIO_ERROR_NONE);
    memcpy(&SFIO_pActionData->FileDesc, pSession, sizeof(SFIOFileDescriptorT));
    SFIO_pActionData->iExpected = uSize;
    SFIO_pLibData->Callbacks.ReadCallback(pSession->iHandle, pBuffer, uSize);
    return SFIO_ERROR_NONE;
}

SFIOErrorE SFIOWriteStart(SFIOFileDescriptorT* pSession, void* pBuffer, u32 uSize) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pSession == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (SFIO_pActionData->eAction != SFIO_ACTION_NONE) return SFIO_ERROR_INVALIDCALL;
    SFIO_pActionData->eAction = SFIO_ACTION_WRITE;
    SFIO_pActionData->eSubAction = SFIO_SUBACTION_WRITE;
    SFIOSetLastError(SFIO_ERROR_NONE);
    memcpy(&SFIO_pActionData->FileDesc, pSession, sizeof(SFIOFileDescriptorT));
    SFIO_pActionData->iExpected = uSize;
    SFIO_pLibData->Callbacks.WriteCallback(pSession->iHandle, pBuffer, uSize);
    return SFIO_ERROR_NONE;
}


// Main pump. Drives the platform layer, filters the error, then runs this action's continuation.
SFIOErrorE SFIOProcess(SFIOProcessE* pProcess, int* pResult) {
    SFIOErrorE eError = SFIO_ERROR_NONE;
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (SFIO_pLibData->Callbacks.ProcessCallback == NULL) return SFIO_ERROR_INVALIDCALL;
    if (pProcess == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (pResult == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    eError = SFIO_pLibData->Callbacks.ProcessCallback(pProcess, pResult);
    if (*pProcess == SFIO_PROCESS_NONE &&
        SFIO_pActionData->eAction != SFIO_ACTION_NONE) return SFIO_ERROR_DIDNOTTERMINATE;
    if (*pProcess == SFIO_PROCESS_COMPLETE) {
        eError = SFIO_pLibData->pValidateFncs[SFIO_pActionData->eSubAction](eError, *pProcess, *pResult);
        if (eError == SFIO_ERROR_RESULTOUTOFRANGE) {
            SFIO_pActionData->eAction = SFIO_ACTION_NONE;
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_NONE;
            return eError;
        }
        if (eError == SFIO_ERROR_UNEXPECTEDERROR) return eError;
        eError = SFIO_pLibData->pProcessFncs[SFIO_pActionData->eAction](eError, pProcess, pResult);
        if (*pProcess == SFIO_PROCESS_COMPLETE) {
            if (SFIO_pActionData->eAction == SFIO_ACTION_DELETE_SINGLEDEVICE ||
                SFIO_pActionData->eAction == SFIO_ACTION_DELETE_MULTIDEVICE ||
                SFIO_pActionData->eAction == SFIO_ACTION_CLOSE ||
                SFIO_pActionData->eAction == SFIO_ACTION_RECOVER_FLUSH || SFIO_pActionData->eAction == SFIO_ACTION_RECOVER_CLOSE ||
                SFIO_pActionData->eAction == SFIO_ACTION_RECOVER_UNMOUNT) {
                llSFIOEnableSharing(FALSE);
            }
            SFIO_pActionData->eAction = SFIO_ACTION_NONE;
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_NONE;
        }
    }
    return eError;
}

SFIOErrorE SFIOGetDeviceInfo(SFIODeviceE eDevice, SFIODeviceInformationT* pInfo) {
    if (pInfo == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (!(eDevice <= SFIO_DEVICE_LAST && eDevice >= SFIO_DEVICE_FIRST)) return SFIO_ERROR_INVALIDDEVICE;
    llSFIOGetDeviceInformation(eDevice, pInfo);
    return SFIO_ERROR_NONE;
}

SFIOErrorE SFIOSetSystemData(SFIOSystemDataT* pDescriptor) {
    if (pDescriptor == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    memcpy(&SFIO_pLibData->SysData, pDescriptor, sizeof(SFIOSystemDataT));
    SFIOCalculateSaveSize(pDescriptor, &SFIO_pLibData->uSpaceRequired, &SFIO_pLibData->uEntriesRequired);
    return llSFIOValidateSystemData(pDescriptor);
}

#line 3286
BOOL SFIOValidateFilename(const char* pFilename) {
    SFIO_ASSERT(NULL != pFilename);
    return llSFIOValidateFilename(pFilename);
}

// Convert an ASCII string to full-width Shift-JIS; the output gets no terminating 0.
// Letters and digits map arithmetically; punctuation goes through the table. Output is byte-swapped.
void SFIOAsciiToShiftJIS(const char* pSrc, u16* pDst) {
    u8 i = 0;
    u16 c;
    u8 aTable[] = {
        0x40, 0x49, 0x68, 0x94, 0x90, 0x93, 0x95, 0x66, 0x69, 0x6A, 0x96, 0x7B, 0x43, 0x7C, 0x44, 0x5E,
        0x46, 0x47, 0x71, 0x81, 0x72, 0x48, 0x97, 0x6D, 0x8F, 0x6E, 0x4F, 0x51, 0x65, 0x6F, 0x62, 0x70,
        0x50,
    };
    while ((c = *pSrc++) != 0) {
        if (c > 0x80 && c <= 0x98) {
            c = (c << 8) + *pSrc++;
        } else if (c > 0x7A) {
            c = aTable[c - 0x5E] + 0x8100;
        } else if (c > 0x60) {
            c = c + 0x8220;
        } else if (c > 0x5A) {
            c = aTable[c - 0x44] + 0x8100;
        } else if (c > 0x40) {
            c = c + 0x821F;
        } else if (c > 0x39) {
            c = aTable[c - 0x2A] + 0x8100;
        } else if (c > 0x2F) {
            c = c + 0x821F;
        } else {
            c = aTable[c - 0x20] + 0x8100;
        }
        c = (c >> 8) + ((c & 0xFF) << 8);
        pDst[i++] = c;
    }
}

// Shift-JIS back to ASCII, undoing SFIOAsciiToShiftJIS; punctuation after '/' comes back wrong.
void SFIOShiftJISToAscii(const u16* pSrc, char* pDst) {
    u16 c;
    u8 i = 0;
    signed char j = 0;
    u16 uLow = 0;
    u8 aTable[] = {
        0x40, 0x49, 0x68, 0x94, 0x90, 0x93, 0x95, 0x66, 0x69, 0x6A, 0x96, 0x7B, 0x43, 0x7C, 0x44, 0x5E,
        0x46, 0x47, 0x71, 0x81, 0x72, 0x48, 0x97, 0x6D, 0x8F, 0x6E, 0x4F, 0x51, 0x65, 0x6F, 0x62, 0x70,
        0x50,
    };
    while ((c = *pSrc++) != 0) {
        uLow = c & 0xFF;
        c = (c >> 8) & 0xFF;
        c = c | ((uLow << 8) & ~0xFF);
        if ((c & 0x8100) == 0x8100) {
            c = c & 0xFF;
            for (j = 0; j <= 0x20; j++) {
                if (aTable[j] == c) {
                    c = j;
                    if (c > 0x1C) {
                        pDst[i++] = (u8)c + 0x7B;
                    } else if (c > 0x16) {
                        pDst[i++] = (u8)c + 0x5B;
                    } else if (c > 0x0F) {
                        pDst[i++] = (u8)c + 0x3A;
                    } else {
                        pDst[i++] = (u8)c + 0x20;
                    }
                    break;
                }
            }
        } else if ((c & 0x8200) == 0x8200) {
            if (c > 0x8280 && c <= 0x829A) {
                pDst[i++] = (u8)c - 0x20;
            } else if (c > 0x825F && c <= 0x8279) {
                pDst[i++] = (u8)c - 0x1F;
            } else if (c > 0x824E && c <= 0x8258) {
                pDst[i++] = (u8)c - 0x1F;
            } else {
#line 3458
                SFIO_ASSERT(0);
            }
        } else {
            break;
        }
    }
    pDst[i] = 0;
}

// Thin wrappers over the platform layer (llSharedFileIO.c).
void SFIOCalculateSaveSize(SFIOSystemDataT* pData, u32* pSize, u32* pEntries) {
    llSFIOCalculateSaveSize(pData, pSize, pEntries);
}

void SFIOGetSignatureMethod(const ChecksumTypeT** ppInterface) {
    llSFIOGetSignatureMethod(ppInterface);
}

static u32 SFIOGetHeaderSize(void) {
    return llSFIOGetReservedSize();
}
