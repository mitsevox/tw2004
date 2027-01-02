// SharedFileIO.c: EA's shared file library. It opens, creates, reads, writes, closes and deletes a save
// file on the memory card, a step at a time.

#include "Common/SharedFileIO.h"
#include "Common/TibExtMem.h"

SFIOActionDataT* SFIO_pActionData = NULL;
SFIOLibraryDataT* SFIO_pLibData = NULL;

extern void  fn_8012C8D0(u32* pSize, int unused);   // adds up the save's record sizes
extern int   EASB_ErrorFromTagError(int eError);
static u32 SFIOGetHeaderSize(void);
static int SFIONumDevicesInMask(u16 uDeviceMask);
static int SFIOFirstDeviceFromMask(u16 uDeviceMask);
static int SFIOLastDeviceFromMask(u16 uDeviceMask);

// Returned by fn_8016D0A8: a BMP file header ("BM"), 128 x 128 pixels, 8-bit, 256 colours.
static const u32 gSFIODefaultDescriptor[14] = {
    0x424D3644, 0x00000000, 0x00003604, 0x00002800, 0x00008000, 0x00008000, 0x00000100,
    0x08000000, 0x00000040, 0x0000220B, 0x0000220B, 0x00000001, 0x00000001, 0x00000000,
};

// Describe the save to the library: a header block image of exactly one card block, and the data
// size the host fills in.
int fn_8016CFF8_SetSaveDescriptor(void* pHeader) {
    SFIOSystemDataT desc;
    int eTagError = 0;
    int eError = 0;
    if (pHeader == NULL) return 3;
    desc.pIconBuffer = pHeader;
    desc.uNumBytesIcon = SFIO_HEADER_SIZE;
    desc.uNumBytesExtra = 0;
    fn_8012C8D0(&desc.uNumBytesData, 0);
    eTagError = TagFile_SetDescriptor(&desc);
    eError = EASB_ErrorFromTagError(eTagError);
    return eError;
}

const u32* fn_8016D0A8(void) {
    return gSFIODefaultDescriptor;
}

#line 222 "../../../Source/Common/SharedFileIO/SharedFileIO.c"
static int SFIOFirstDeviceFromMask(u16 uDeviceMask) {
    int eDevice = 0;
    SFIO_ASSERT(SFIOIsInitialized());
    SFIO_ASSERT(uDeviceMask != 0);
    for (eDevice = SFIO_DEVICE_FIRST; eDevice <= SFIO_DEVICE_LAST; eDevice++) {
        if (SFIO_DEVICE_MASK(eDevice) & uDeviceMask) break;
    }
#line 240
    SFIO_ASSERT(eDevice <= SFIO_DEVICE_LAST);
    return eDevice;
}

#line 277
static int SFIOLastDeviceFromMask(u16 uDeviceMask) {
    int eDevice = SFIO_DEVICE_LAST;
    SFIO_ASSERT(SFIOIsInitialized());
    SFIO_ASSERT(uDeviceMask != 0);
    for (eDevice = SFIO_DEVICE_LAST; eDevice >= SFIO_DEVICE_FIRST; eDevice--) {
        if (SFIO_DEVICE_MASK(eDevice) & uDeviceMask) break;
    }
#line 295
    SFIO_ASSERT(eDevice >= SFIO_DEVICE_FIRST);
    return eDevice;
}

// Find the next (ascending) or previous (descending) device in the mask after the current one.
#line 335
SFIODeviceE SFIOGetNextDevice(u16 uDeviceMask, SFIOSortE eSort) {
    int eResult = SFIO_DEVICE_INVALID;
    s16 sDevice = 0;
    SFIO_ASSERT(SFIOIsInitialized());
    SFIO_ASSERT(uDeviceMask != 0);
    sDevice = SFIO_pActionData->FileDesc.eDevice;
    if (eSort == SFIO_SORT_ASCENDING) {
        sDevice++;
        while (sDevice <= SFIO_DEVICE_LAST) {
            if ((1 << sDevice) & uDeviceMask) break;
            sDevice++;
        }
        if (sDevice > SFIO_DEVICE_LAST) eResult = SFIO_DEVICE_INVALID;
        else eResult = sDevice;
    } else if (eSort == SFIO_SORT_DESCENDING) {
        sDevice--;
        while (sDevice >= SFIO_DEVICE_FIRST) {
            if ((1 << sDevice) & uDeviceMask) break;
            sDevice--;
        }
        if (sDevice < SFIO_DEVICE_FIRST) eResult = SFIO_DEVICE_INVALID;
        else eResult = sDevice;
    } else {
        return SFIO_ERROR_INTERNAL;
    }
    return eResult;
}

#line 425
static int SFIONumDevicesInMask(u16 uDeviceMask) {
    u32 uNumDevices = 0;
    int eDevice = 0;
    SFIO_ASSERT(SFIOIsInitialized());
    SFIO_ASSERT(uDeviceMask != 0);
    for (eDevice = SFIO_DEVICE_FIRST; eDevice <= SFIO_DEVICE_LAST; eDevice++) {
        if (SFIO_DEVICE_MASK(eDevice) & uDeviceMask) uNumDevices++;
    }
#line 442
    SFIO_ASSERT(uNumDevices > 0);
    return uNumDevices;
}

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

static int SFIOReturnFirstArg(int a, int b, int c) {
    return a;
}

// Completion handlers: one per operation family. Each checks that the operation it belongs to is
// the one in progress, then passes through the error codes that operation may legitimately return.
// Anything else is a bug (SFIO_ASSERT(0)) and becomes SFIO_ERROR_INTERNAL (wrong operation) or
// SFIO_ERROR_UNEXPECTEDERROR (bad error).

static SFIOErrorE SFIOValidateErrorOp01(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE SFIOValidateErrorOp02(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE SFIOValidateErrorOpMisc(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE SFIOValidateErrorOp18(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE SFIOValidateErrorOp19(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE SFIOValidateErrorOp1A(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE SFIOValidateErrorOp05(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE SFIOValidateErrorOp16(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE SFIOValidateErrorOp14(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE SFIOValidateErrorOp12(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE SFIOValidateErrorOp03(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE SFIOValidateErrorOp04(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE SFIOValidateErrorOp17(SFIOErrorE eError, void* pArg1, void* pArg2) {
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

static SFIOErrorE fn_8016EA60_ContinueIdle(SFIOErrorE eError, void* pArg1, void* pArg2) {
    return eError;
}

// Continuation for an open: find the file on the mounted device, then open it.
// A missing card or file sends a search over several devices on to the next; any other failure ends it.
static SFIOErrorE fn_8016EA94_ContinueOpen(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    char szSearchName[SFIO_MAX_FILENAME];
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(SFIO_pActionData->eAction == SFIO_ACTION_OPEN_MULTIDEVICE ||
          SFIO_pActionData->eAction == SFIO_ACTION_OPEN_SINGLEDEVICE)) return SFIO_ERROR_INTERNAL;
    *pProcess = SFIO_PROCESS_CONTINUE;
    switch (SFIO_pActionData->eSubAction) {
    case SFIO_SUBACTION_MOUNT:
        if (eError == SFIO_ERROR_NONE) {
            llSFIOMakeSearchName(szSearchName, &SFIO_pLibData->SysData,
                                 SFIO_pActionData->FileDesc.aSharedName);
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_FIND;
            SFIO_pLibData->Callbacks.FindCallback(szSearchName, SFIO_pActionData->FileDesc.eDevice);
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
            if (*pResult == 1) {
                llSFIOMakeNames(SFIO_pActionData->FileDesc.aDirectory, SFIO_pActionData->FileDesc.aFilename,
                                &SFIO_pLibData->SysData, SFIO_pActionData->FileDesc.aSharedName);
                SFIO_pActionData->eSubAction = SFIO_SUBACTION_OPEN;
                SFIO_pLibData->Callbacks.OpenCallback(SFIO_pActionData->FileDesc.aDirectory,
                                                      SFIO_pActionData->FileDesc.aFilename,
                                                      SFIO_pActionData->FileDesc.eDevice,
                                                      SFIO_OPEN_EXISTING);
            } else if (*pResult == 0) {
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

// Continuation for a seek, write or read; a failure closes and unmounts.
static SFIOErrorE fn_8016EF90_ContinueSeekReadWrite(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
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

// Continuation for a close: after the flush, close the file, then unmount.
static SFIOErrorE fn_8016F148_ContinueClose(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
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

// Continuation after a failure: whatever is left of flush, close and unmount, then the error.
static SFIOErrorE SFIOContinueAbort(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(SFIO_pActionData->eAction == SFIO_ACTION_RECOVER_FLUSH ||
          SFIO_pActionData->eAction == SFIO_ACTION_RECOVER_CLOSE ||
          SFIO_pActionData->eAction == SFIO_ACTION_RECOVER_UNMOUNT)) return SFIO_ERROR_INTERNAL;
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

// pDevices: list of device types terminated by SFIO_DEVICE_INVALID (0..1 = a slot, 3 = both slots).
SFIOErrorE SFIOInit(SFIODeviceE* pDevices, const SFIOCallbacksT* pFuncs, void* pAllocator) {
    SFIODeviceE* pEntry = NULL;
    u8 uCount = 0;
    if (SFIOIsInitialized()) return SFIO_ERROR_INITIALIZED;
    if (pDevices == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (*pDevices == SFIO_DEVICE_INVALID) return SFIO_ERROR_INVALIDPARAMETERS;
    if (pFuncs == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (!(pFuncs->FindCallback && pFuncs->FreeSpaceCallback && pFuncs->FreeEntryCallback
          && pFuncs->MountCallback &&
          pFuncs->UnMountCallback && pFuncs->OpenCallback && pFuncs->CloseCallback && pFuncs->CreateCallback
                  && pFuncs->DeleteCallback &&
          pFuncs->DestroyCallback && pFuncs->ReadCallback && pFuncs->WriteCallback && pFuncs->SeekCallback
                  && pFuncs->FlushCallback &&
          pFuncs->SetAttrCallback && pFuncs->ProcessCallback
                  && pFuncs->GetFileCallback)) return SFIO_ERROR_INVALIDPARAMETERS;
    if (SFIO_pLibData != NULL || SFIO_pActionData != NULL) return SFIO_ERROR_INITIALIZED;
#line 2157
    SFIO_pLibData = TibExtMemAlloc(pAllocator, sizeof(SFIOLibraryDataT), 4, __FILE__, __LINE__);
    if (SFIO_pLibData == NULL) return SFIO_ERROR_OUTOFMEMORY;
#line 2162
    SFIO_pActionData = TibExtMemAlloc(pAllocator, sizeof(SFIOActionDataT), 4, __FILE__, __LINE__);
    if (SFIO_pActionData == NULL) return SFIO_ERROR_OUTOFMEMORY;
    SFIO_pLibData->pAllocator = pAllocator;
    SFIO_pLibData->uDeviceMask = 0;
    pEntry = pDevices;
    while (*pEntry != SFIO_DEVICE_INVALID) {
        if (!((*pEntry <= SFIO_DEVICE_LAST && *pEntry >= SFIO_DEVICE_FIRST) || *pEntry == SFIO_DEVICE_ALL)) {
            return SFIO_ERROR_INVALIDDEVICE;
        }
        if (uCount == SFIO_DEVICE_MAX) return SFIO_ERROR_INVALIDPARAMETERS;
        if (*pEntry == SFIO_DEVICE_ALL) {
            signed char i = 0;
            for (i = 0; i <= SFIO_DEVICE_LAST; i++) {
                SFIO_pLibData->uDeviceMask |= SFIO_DEVICE_MASK(i);
            }
        } else {
            SFIO_pLibData->uDeviceMask |= SFIO_DEVICE_MASK(*pEntry);
        }
        pEntry++;
        uCount++;
    }
    SFIO_pLibData->Callbacks.FindCallback = pFuncs->FindCallback;
    SFIO_pLibData->Callbacks.FreeSpaceCallback = pFuncs->FreeSpaceCallback;
    SFIO_pLibData->Callbacks.FreeEntryCallback = pFuncs->FreeEntryCallback;
    SFIO_pLibData->Callbacks.MountCallback = pFuncs->MountCallback;
    SFIO_pLibData->Callbacks.UnMountCallback = pFuncs->UnMountCallback;
    SFIO_pLibData->Callbacks.OpenCallback = pFuncs->OpenCallback;
    SFIO_pLibData->Callbacks.CloseCallback = pFuncs->CloseCallback;
    SFIO_pLibData->Callbacks.CreateCallback = pFuncs->CreateCallback;
    SFIO_pLibData->Callbacks.DeleteCallback = pFuncs->DeleteCallback;
    SFIO_pLibData->Callbacks.DestroyCallback = pFuncs->DestroyCallback;
    SFIO_pLibData->Callbacks.ReadCallback = pFuncs->ReadCallback;
    SFIO_pLibData->Callbacks.WriteCallback = pFuncs->WriteCallback;
    SFIO_pLibData->Callbacks.SeekCallback = pFuncs->SeekCallback;
    SFIO_pLibData->Callbacks.FlushCallback = pFuncs->FlushCallback;
    SFIO_pLibData->Callbacks.SetAttrCallback = pFuncs->SetAttrCallback;
    SFIO_pLibData->Callbacks.ProcessCallback = pFuncs->ProcessCallback;
    SFIO_pLibData->Callbacks.GetFileCallback = pFuncs->GetFileCallback;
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
    TibExtMemFree(SFIO_pLibData->pAllocator, SFIO_pActionData, sizeof(SFIOActionDataT), 4);
    SFIO_pActionData = NULL;
    TibExtMemFree(SFIO_pLibData->pAllocator, SFIO_pLibData, sizeof(SFIOLibraryDataT), 4);
    SFIO_pLibData = NULL;
    return SFIO_ERROR_NONE;
}

// Copies the open save's session out to the caller.
SFIOErrorE SFIOGetStorageMediaInfo(SFIOFileDescriptorT* pOut) {
    if (pOut == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    memcpy(pOut, &SFIO_pActionData->FileDesc, sizeof(SFIOFileDescriptorT));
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
        if (SFIONumDevicesInMask(SFIO_pLibData->uDeviceMask) == 1) {
            SFIO_pActionData->FileDesc.eDevice = SFIOFirstDeviceFromMask(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_DELETE_SINGLEDEVICE;
        } else if (eSort == SFIO_SORT_ASCENDING) {
            SFIO_pActionData->FileDesc.eDevice = SFIOFirstDeviceFromMask(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_DELETE_MULTIDEVICE;
        } else if (eSort == SFIO_SORT_DESCENDING) {
            SFIO_pActionData->FileDesc.eDevice = SFIOLastDeviceFromMask(SFIO_pLibData->uDeviceMask);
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
        if (SFIONumDevicesInMask(SFIO_pLibData->uDeviceMask) == 1) {
            SFIO_pActionData->FileDesc.eDevice = SFIOFirstDeviceFromMask(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_CREATE_SINGLEDEVICE;
        } else if (eSort == SFIO_SORT_ASCENDING) {
            SFIO_pActionData->FileDesc.eDevice = SFIOFirstDeviceFromMask(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_CREATE_MULTIDEVICE;
        } else if (eSort == SFIO_SORT_DESCENDING) {
            SFIO_pActionData->FileDesc.eDevice = SFIOLastDeviceFromMask(SFIO_pLibData->uDeviceMask);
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
        if (SFIONumDevicesInMask(SFIO_pLibData->uDeviceMask) == 1) {
            SFIO_pActionData->FileDesc.eDevice = SFIOFirstDeviceFromMask(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_OPEN_SINGLEDEVICE;
        } else if (eSort == SFIO_SORT_ASCENDING) {
            SFIO_pActionData->FileDesc.eDevice = SFIOFirstDeviceFromMask(SFIO_pLibData->uDeviceMask);
            SFIO_pActionData->eAction = SFIO_ACTION_OPEN_MULTIDEVICE;
        } else if (eSort == SFIO_SORT_DESCENDING) {
            SFIO_pActionData->FileDesc.eDevice = SFIOLastDeviceFromMask(SFIO_pLibData->uDeviceMask);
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
    fn_8017124C(pDescriptor, &SFIO_pLibData->uSpaceRequired, &SFIO_pLibData->uEntriesRequired);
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
void fn_8017124C(SFIOSystemDataT* pDescriptor, u32* pSize, u32* pEntries) {
    llSFIOCalculateSaveSize(pDescriptor, pSize, pEntries);
}

void SFIOGetSignatureMethod(const ChecksumTypeT** ppInterface) {
    llSFIOGetSignatureMethod(ppInterface);
}

static u32 SFIOGetHeaderSize(void) {
    return llSFIOGetReservedSize();
}

// Dispatch tables. Creates and deletes are handled by the platform layer directly.
SFIOProcessFncT SFIO_aProcessFncs[SFIO_ACTION_MAX] = {
    fn_8016EA60_ContinueIdle,   // 0  idle
    llSFIOProcessCreate,            // 1
    llSFIOProcessDelete,            // 2
    fn_8016EA94_ContinueOpen,             // 3
    llSFIOProcessCreate,            // 4
    llSFIOProcessDelete,            // 5
    fn_8016EA94_ContinueOpen,             // 6
    fn_8016F148_ContinueClose,            // 7
    fn_8016EF90_ContinueSeekReadWrite,              // 8
    fn_8016EF90_ContinueSeekReadWrite,              // 9
    fn_8016EF90_ContinueSeekReadWrite,              // 10
    SFIOContinueAbort,              // 11
    SFIOContinueAbort,              // 12
    SFIOContinueAbort,              // 13
};

SFIOValidateFncT SFIO_aValidateFncs[SFIO_SUBACTION_MAX] = {
    SFIOReturnFirstArg,       SFIOValidateErrorOp01,   SFIOValidateErrorOp02,   SFIOValidateErrorOp03,
    SFIOValidateErrorOp04,    SFIOValidateErrorOp05,   SFIOValidateErrorOp16,   SFIOValidateErrorOpMisc,
    SFIOValidateErrorOp18,    SFIOValidateErrorOp19,   SFIOValidateErrorOp16,   SFIOValidateErrorOpMisc,
    SFIOValidateErrorOp18,    SFIOValidateErrorOp19,   SFIOValidateErrorOp16,   SFIOValidateErrorOpMisc,
    SFIOValidateErrorOp18,    SFIOValidateErrorOp19,   SFIOValidateErrorOp12,   SFIOValidateErrorOp14,
    SFIOValidateErrorOp14,    SFIOValidateErrorOp14,   SFIOValidateErrorOp16,   SFIOValidateErrorOp17,
    SFIOValidateErrorOp18,    SFIOValidateErrorOp19,   SFIOValidateErrorOp1A,   SFIOValidateErrorOpMisc,
    SFIOValidateErrorOpMisc,  SFIOValidateErrorOpMisc,
};
