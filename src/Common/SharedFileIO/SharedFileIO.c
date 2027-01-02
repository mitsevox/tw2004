// SharedFileIO.c: EA's shared file library. It opens, creates, reads, writes, closes and deletes a save
// file on the memory card, a step at a time.

#include "Common/SharedFileIO.h"
#include "Common/TibExtMem.h"

SFIOData* _SFIO_pData = NULL;
SFIODevice* _SFIO_pDevice = NULL;

enum { SFIO_STATE_BUSY_A = 0xB, SFIO_STATE_BUSY_B = 0xC, SFIO_STATE_BUSY_C = 0xD };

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
    SFIODescriptor desc;
    int eTagError = 0;
    int eError = 0;
    if (pHeader == NULL) return 3;
    desc.pHeader = pHeader;
    desc.uFirstPartSize = 0x2000;
    desc.uSecondPartSize = 0;
    fn_8012C8D0(&desc.uDataSize, 0);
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

// Find the next (uDirection 0) or previous (1) device in the mask after the current one.
#line 335
int SFIONextDeviceFromMask(u16 uDeviceMask, int uDirection) {
    int eResult = SFIO_DEVICE_INVALID;
    s16 sDevice = 0;
    SFIO_ASSERT(SFIOIsInitialized());
    SFIO_ASSERT(uDeviceMask != 0);
    sDevice = _SFIO_pData->Session.eDevice;
    if (uDirection == 0) {
        sDevice++;
        while (sDevice <= SFIO_DEVICE_LAST) {
            if ((1 << sDevice) & uDeviceMask) break;
            sDevice++;
        }
        if (sDevice > SFIO_DEVICE_LAST) eResult = SFIO_DEVICE_INVALID;
        else eResult = sDevice;
    } else if (uDirection == 1) {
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
    if (_SFIO_pData->eState != SFIO_STATE_BUSY_A && _SFIO_pData->eState != SFIO_STATE_BUSY_B &&
        _SFIO_pData->eState != SFIO_STATE_BUSY_C) {
        _SFIO_pData->eLastError = eError;
    }
}

SFIOErrorE SFIOGetLastError(void) {
    return _SFIO_pData->eLastError;
}

#line 535
SFIOErrorE SFIOStartOp18(int* pDescriptor, SFIOProcessE* pProcess) {
    SFIO_ASSERT(NULL != pDescriptor);
    SFIO_ASSERT(NULL != pProcess);
    *pProcess = SFIO_PROCESS_CONTINUE;
    _SFIO_pData->eState = SFIO_STATE_BUSY_A;
    _SFIO_pData->eOperation = 0x18;
    _SFIO_pDevice->fn.FlushCallback(_SFIO_pData->Session.uHandle);
    return SFIO_ERROR_NONE;
}

#line 581
SFIOErrorE SFIOStartOp19(int* pDescriptor, SFIOProcessE* pProcess) {
    SFIO_ASSERT(NULL != pDescriptor);
    SFIO_ASSERT(NULL != pProcess);
    *pProcess = SFIO_PROCESS_CONTINUE;
    _SFIO_pData->eState = SFIO_STATE_BUSY_B;
    _SFIO_pData->eOperation = 0x19;
    _SFIO_pDevice->fn.CloseCallback(_SFIO_pData->Session.uHandle);
    return SFIO_ERROR_NONE;
}

#line 629
SFIOErrorE fn_8016DA84_StartUnmount(int eDevice, SFIOProcessE* pProcess) {
    SFIO_ASSERT(SFIO_DEVICE_INVALID != eDevice);
    SFIO_ASSERT(NULL != pProcess);
    *pProcess = SFIO_PROCESS_CONTINUE;
    _SFIO_pData->eState = SFIO_STATE_BUSY_C;
    _SFIO_pData->eOperation = 0x1A;
    _SFIO_pDevice->fn.UnMountCallback(eDevice);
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
    if (!(_SFIO_pData->eOperation == 0x1)) {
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
    if (!(_SFIO_pData->eOperation == 0x2)) {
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
    if (!(_SFIO_pData->eOperation == 0x1B || _SFIO_pData->eOperation == 0x1D || _SFIO_pData->eOperation == 0x1C || _SFIO_pData->eOperation == 0x7 || _SFIO_pData->eOperation == 0xB || _SFIO_pData->eOperation == 0x18)) {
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
    if (!(_SFIO_pData->eOperation == 0x18 || _SFIO_pData->eOperation == 0x8 || _SFIO_pData->eOperation == 0xC || _SFIO_pData->eOperation == 0x10)) {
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
    if (!(_SFIO_pData->eOperation == 0x19 || _SFIO_pData->eOperation == 0x9 || _SFIO_pData->eOperation == 0xD || _SFIO_pData->eOperation == 0x11)) {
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
    if (!(_SFIO_pData->eOperation == 0x1A)) {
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
    if (!(_SFIO_pData->eOperation == 0x5)) {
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
    if (!(_SFIO_pData->eOperation == 0x16 || _SFIO_pData->eOperation == 0x6 || _SFIO_pData->eOperation == 0xE || _SFIO_pData->eOperation == 0xA)) {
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
    if (!(_SFIO_pData->eOperation == 0x14 || _SFIO_pData->eOperation == 0x15 || _SFIO_pData->eOperation == 0x13)) {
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
    if (!(_SFIO_pData->eOperation == 0x12)) {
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
    if (!(_SFIO_pData->eOperation == 0x3)) {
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
    if (!(_SFIO_pData->eOperation == 0x4)) {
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
    if (!(_SFIO_pData->eOperation == 0x17)) {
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

// Continuation for an open (states 3, 6): find the file on the mounted device, then open it.
// A failed step unmounts; state 3 then tries the next device.
static SFIOErrorE fn_8016EA94_ContinueOpen(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    char szSearchName[0x20];
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(_SFIO_pData->eState == 3 || _SFIO_pData->eState == 6)) return SFIO_ERROR_INTERNAL;
    *pProcess = SFIO_PROCESS_CONTINUE;
    switch (_SFIO_pData->eOperation) {
    case 1:
        if (eError == SFIO_ERROR_NONE) {
            fn_801715B8(szSearchName, &_SFIO_pDevice->desc, _SFIO_pData->Session.szName);
            _SFIO_pData->eOperation = 2;
            _SFIO_pDevice->fn.FindCallback(szSearchName, _SFIO_pData->Session.eDevice);
        } else if (eError == SFIO_ERROR_NODEVICE) {
            if (_SFIO_pData->eState == 3) {
                _SFIO_pData->Session.eDevice = SFIONextDeviceFromMask(_SFIO_pDevice->uAvailableMask, _SFIO_pData->uSearchDirection);
                if (_SFIO_pData->Session.eDevice != SFIO_DEVICE_INVALID) {
                    _SFIO_pData->eOperation = 1;
                    _SFIO_pDevice->fn.MountCallback(_SFIO_pData->Session.eDevice);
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
    case 2:
        if (eError == SFIO_ERROR_NONE) {
            if (*pResult == 1) {
                fn_80171744(_SFIO_pData->Session.szDirName, _SFIO_pData->Session.szFileName, &_SFIO_pDevice->desc,
                            _SFIO_pData->Session.szName);
                _SFIO_pData->eOperation = 0x16;
                _SFIO_pDevice->fn.OpenCallback(_SFIO_pData->Session.szDirName,
                                               _SFIO_pData->Session.szFileName, _SFIO_pData->Session.eDevice,
                                           0x80000004);
            } else if (*pResult == 0) {
                SFIOSetLastError(SFIO_ERROR_NOFILE);
                _SFIO_pData->eOperation = 0x1A;
                _SFIO_pDevice->fn.UnMountCallback(_SFIO_pData->Session.eDevice);
            } else {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_RESULTOUTOFRANGE;
            }
        } else {
            SFIOSetLastError(eError);
            return fn_8016DA84_StartUnmount(_SFIO_pData->Session.eDevice, pProcess);
        }
        break;
    case 0x16:
        if (eError == SFIO_ERROR_NONE) {
            if (*pResult >= 0) {
                _SFIO_pData->Session.uHandle = *pResult;
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_NONE;
            } else {
                _SFIO_pData->Session.uHandle = *pResult;
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_RESULTOUTOFRANGE;
            }
        } else {
            SFIOSetLastError(eError);
            return fn_8016DA84_StartUnmount(_SFIO_pData->Session.eDevice, pProcess);
        }
        break;
    case 0x1A:
        if (eError == SFIO_ERROR_NONE) {
            if (_SFIO_pData->eState == 4 || _SFIO_pData->eState == 6) {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIOGetLastError();
            } else if (SFIOGetLastError() == SFIO_ERROR_NONE) {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_NONE;
            } else {
                _SFIO_pData->Session.eDevice = SFIONextDeviceFromMask(_SFIO_pDevice->uAvailableMask, _SFIO_pData->uSearchDirection);
                if (_SFIO_pData->Session.eDevice != SFIO_DEVICE_INVALID) {
                    _SFIO_pData->eOperation = 1;
                    _SFIO_pDevice->fn.MountCallback(_SFIO_pData->Session.eDevice);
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

// Continuation for a seek, write or read (states 8, 9, 0xA); a failure closes and unmounts.
static SFIOErrorE fn_8016EF90_ContinueSeekReadWrite(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(_SFIO_pData->eState == 8 || _SFIO_pData->eState == 0xA || _SFIO_pData->eState == 9)) {
        return SFIO_ERROR_INTERNAL;
    }
    *pProcess = SFIO_PROCESS_CONTINUE;
    switch (_SFIO_pData->eOperation) {
    case 0x1B:
        if (eError == SFIO_ERROR_NONE) {
            *pProcess = SFIO_PROCESS_COMPLETE;
            return SFIO_ERROR_NONE;
        } else {
            SFIOSetLastError(eError);
            return SFIOStartOp18(&_SFIO_pData->Session.uHandle, pProcess);
        }
        break;
    case 0x1C:
    case 0x1D:
        if (eError == SFIO_ERROR_NONE) {
            if (_SFIO_pData->uExpectedResult == *pResult) {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_NONE;
            } else {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_RESULTOUTOFRANGE;
            }
        } else {
            SFIOSetLastError(eError);
            return SFIOStartOp18(&_SFIO_pData->Session.uHandle, pProcess);
        }
        break;
    default:
        *pProcess = SFIO_PROCESS_COMPLETE;
        return SFIO_ERROR_INTERNAL;
        break;
    }
    return SFIO_ERROR_NONE;
}

// Continuation for a close (state 7): op 0x18 -> 0x19 (close the file) -> 0x1A (unmount).
static SFIOErrorE fn_8016F148_ContinueClose(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(_SFIO_pData->eState == 7)) return SFIO_ERROR_INTERNAL;
    *pProcess = SFIO_PROCESS_CONTINUE;
    switch (_SFIO_pData->eOperation) {
    case 0x18:
        if (eError == SFIO_ERROR_NONE) {
            _SFIO_pData->eOperation = 0x19;
            _SFIO_pDevice->fn.CloseCallback(_SFIO_pData->Session.uHandle);
        } else {
            SFIOSetLastError(eError);
            return SFIOStartOp19(&_SFIO_pData->Session.uHandle, pProcess);
        }
        break;
    case 0x19:
        if (eError == SFIO_ERROR_NONE) {
            _SFIO_pData->eOperation = 0x1A;
            _SFIO_pDevice->fn.UnMountCallback(_SFIO_pData->Session.eDevice);
        } else {
            SFIOSetLastError(eError);
            return fn_8016DA84_StartUnmount(_SFIO_pData->Session.eDevice, pProcess);
        }
        break;
    case 0x1A:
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

// Continuation after a failure while busy (states 0xB, 0xC, 0xD): unwind op 0x18 -> 0x19 -> 0x1A.
static SFIOErrorE SFIOContinueAbort(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(_SFIO_pData->eState == SFIO_STATE_BUSY_A || _SFIO_pData->eState == SFIO_STATE_BUSY_B ||
          _SFIO_pData->eState == SFIO_STATE_BUSY_C)) return SFIO_ERROR_INTERNAL;
    *pProcess = SFIO_PROCESS_CONTINUE;
    switch (_SFIO_pData->eOperation) {
    case 0x18:
        _SFIO_pData->eOperation = 0x19;
        _SFIO_pDevice->fn.CloseCallback(_SFIO_pData->Session.uHandle);
        break;
    case 0x19:
        _SFIO_pData->eOperation = 0x1A;
        _SFIO_pDevice->fn.UnMountCallback(_SFIO_pData->Session.eDevice);
        break;
    case 0x1A:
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
    return _SFIO_pDevice != NULL;
}

// pDevices: list of device types terminated by SFIO_DEVICE_INVALID (0..1 = a slot, 3 = both slots).
SFIOErrorE SFIOInit(int* pDevices, const SFIOCallbacksT* pFuncs, void* pAllocator) {
    int* pEntry = NULL;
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
    if (_SFIO_pDevice != NULL || _SFIO_pData != NULL) return SFIO_ERROR_INITIALIZED;
#line 2157
    _SFIO_pDevice = TibExtMemAlloc(pAllocator, sizeof(SFIODevice), 4, __FILE__, __LINE__);
    if (_SFIO_pDevice == NULL) return SFIO_ERROR_OUTOFMEMORY;
#line 2162
    _SFIO_pData = TibExtMemAlloc(pAllocator, sizeof(SFIOData), 4, __FILE__, __LINE__);
    if (_SFIO_pData == NULL) return SFIO_ERROR_OUTOFMEMORY;
    _SFIO_pDevice->pAllocator = pAllocator;
    _SFIO_pDevice->uAvailableMask = 0;
    pEntry = pDevices;
    while (*pEntry != SFIO_DEVICE_INVALID) {
        if (!((*pEntry <= SFIO_DEVICE_LAST && *pEntry >= SFIO_DEVICE_FIRST) || *pEntry == 3)) {
            return SFIO_ERROR_INVALIDDEVICE;
        }
        if (uCount == 2) return SFIO_ERROR_INVALIDPARAMETERS;
        if (*pEntry == 3) {
            signed char i = 0;
            for (i = 0; i <= SFIO_DEVICE_LAST; i++) {
                _SFIO_pDevice->uAvailableMask |= SFIO_DEVICE_MASK(i);
            }
        } else {
            _SFIO_pDevice->uAvailableMask |= SFIO_DEVICE_MASK(*pEntry);
        }
        pEntry++;
        uCount++;
    }
    _SFIO_pDevice->fn.FindCallback = pFuncs->FindCallback;
    _SFIO_pDevice->fn.FreeSpaceCallback = pFuncs->FreeSpaceCallback;
    _SFIO_pDevice->fn.FreeEntryCallback = pFuncs->FreeEntryCallback;
    _SFIO_pDevice->fn.MountCallback = pFuncs->MountCallback;
    _SFIO_pDevice->fn.UnMountCallback = pFuncs->UnMountCallback;
    _SFIO_pDevice->fn.OpenCallback = pFuncs->OpenCallback;
    _SFIO_pDevice->fn.CloseCallback = pFuncs->CloseCallback;
    _SFIO_pDevice->fn.CreateCallback = pFuncs->CreateCallback;
    _SFIO_pDevice->fn.DeleteCallback = pFuncs->DeleteCallback;
    _SFIO_pDevice->fn.DestroyCallback = pFuncs->DestroyCallback;
    _SFIO_pDevice->fn.ReadCallback = pFuncs->ReadCallback;
    _SFIO_pDevice->fn.WriteCallback = pFuncs->WriteCallback;
    _SFIO_pDevice->fn.SeekCallback = pFuncs->SeekCallback;
    _SFIO_pDevice->fn.FlushCallback = pFuncs->FlushCallback;
    _SFIO_pDevice->fn.SetAttrCallback = pFuncs->SetAttrCallback;
    _SFIO_pDevice->fn.ProcessCallback = pFuncs->ProcessCallback;
    _SFIO_pDevice->fn.GetFileCallback = pFuncs->GetFileCallback;
    _SFIO_pDevice->pContinueTable = gSFIOContinueTable;
    _SFIO_pDevice->pValidateTable = gSFIOValidateTable;
    _SFIO_pData->eState = 0;
    _SFIO_pData->eOperation = 0;
    return SFIO_ERROR_NONE;
}

SFIOErrorE SFIOShutdown(void) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (!(_SFIO_pDevice != NULL && _SFIO_pData != NULL)) return SFIO_ERROR_NOTINITIALIZED;
    _SFIO_pDevice->fn.FindCallback = NULL;
    _SFIO_pDevice->fn.FreeSpaceCallback = NULL;
    _SFIO_pDevice->fn.FreeEntryCallback = NULL;
    _SFIO_pDevice->fn.MountCallback = NULL;
    _SFIO_pDevice->fn.UnMountCallback = NULL;
    _SFIO_pDevice->fn.OpenCallback = NULL;
    _SFIO_pDevice->fn.CloseCallback = NULL;
    _SFIO_pDevice->fn.CreateCallback = NULL;
    _SFIO_pDevice->fn.DeleteCallback = NULL;
    _SFIO_pDevice->fn.DestroyCallback = NULL;
    _SFIO_pDevice->fn.ReadCallback = NULL;
    _SFIO_pDevice->fn.WriteCallback = NULL;
    _SFIO_pDevice->fn.SeekCallback = NULL;
    _SFIO_pDevice->fn.FlushCallback = NULL;
    _SFIO_pDevice->fn.SetAttrCallback = NULL;
    _SFIO_pDevice->fn.ProcessCallback = NULL;
    _SFIO_pDevice->fn.GetFileCallback = NULL;
    _SFIO_pData->eState = 0;
    _SFIO_pData->eOperation = 0;
    TibExtMemFree(_SFIO_pDevice->pAllocator, _SFIO_pData, sizeof(SFIOData), 4);
    _SFIO_pData = NULL;
    TibExtMemFree(_SFIO_pDevice->pAllocator, _SFIO_pDevice, sizeof(SFIODevice), 4);
    _SFIO_pDevice = NULL;
    return SFIO_ERROR_NONE;
}

// Copies the open save's session out to the caller.
SFIOErrorE SFIOGetSessionInfo(SFIOSession* pOut) {
    if (pOut == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    memcpy(pOut, &_SFIO_pData->Session, sizeof(SFIOSession));
    return SFIO_ERROR_NONE;
}

// Start a delete: pick the device (or start searching for one) and mount it.
SFIOErrorE fn_8016FBB8_DeleteStart(const char* pName, int eDevice, int uSearchDirection) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pName == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (!(eDevice == SFIO_DEVICE_INVALID
          || (eDevice <= SFIO_DEVICE_LAST && eDevice >= SFIO_DEVICE_FIRST))) return SFIO_ERROR_INVALIDDEVICE;
    if (eDevice != SFIO_DEVICE_INVALID) {
        if (!(u16)((1 << eDevice) & _SFIO_pDevice->uAvailableMask)) return SFIO_ERROR_UNSUPPORTEDDEVICE;
    }
    if (_SFIO_pData->eState != 0) return SFIO_ERROR_INVALIDCALL;
    memset(&_SFIO_pData->Session, 0, sizeof(SFIOSession));
    if (eDevice == SFIO_DEVICE_INVALID) {
        if (SFIONumDevicesInMask(_SFIO_pDevice->uAvailableMask) == 1) {
            _SFIO_pData->Session.eDevice = SFIOFirstDeviceFromMask(_SFIO_pDevice->uAvailableMask);
            _SFIO_pData->eState = 5;
        } else if (uSearchDirection == 0) {
            _SFIO_pData->Session.eDevice = SFIOFirstDeviceFromMask(_SFIO_pDevice->uAvailableMask);
            _SFIO_pData->eState = 2;
        } else if (uSearchDirection == 1) {
            _SFIO_pData->Session.eDevice = SFIOLastDeviceFromMask(_SFIO_pDevice->uAvailableMask);
            _SFIO_pData->eState = 2;
        } else {
            return SFIO_ERROR_INVALIDPARAMETERS;
        }
    } else {
        _SFIO_pData->Session.eDevice = eDevice;
        _SFIO_pData->eState = 5;
    }
    SFIOSetLastError(SFIO_ERROR_NONE);
    strcpy(_SFIO_pData->Session.szName, pName);
    _SFIO_pData->uSearchDirection = uSearchDirection;
    fn_80172FA4(1);
    _SFIO_pDevice->fn.MountCallback(_SFIO_pData->Session.eDevice);
    _SFIO_pData->eOperation = 1;
    return SFIO_ERROR_NONE;
}

// Three entry points share one body; they differ only in the state they leave behind
// (single device / searching): delete 5/2, create 4/1, open 6/3. Create caps the name at 25 chars.
SFIOErrorE SFIOCreateStart(const char* pName, int eDevice, int uSearchDirection) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pName == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (strlen(pName) > 25) return SFIO_ERROR_INVALIDPARAMETERS;
    if (!(eDevice == SFIO_DEVICE_INVALID
          || (eDevice <= SFIO_DEVICE_LAST && eDevice >= SFIO_DEVICE_FIRST))) return SFIO_ERROR_INVALIDDEVICE;
    if (eDevice != SFIO_DEVICE_INVALID) {
        if (!(u16)((1 << eDevice) & _SFIO_pDevice->uAvailableMask)) return SFIO_ERROR_UNSUPPORTEDDEVICE;
    }
    if (_SFIO_pData->eState != 0) return SFIO_ERROR_INVALIDCALL;
    memset(&_SFIO_pData->Session, 0, sizeof(SFIOSession));
    if (eDevice == SFIO_DEVICE_INVALID) {
        if (SFIONumDevicesInMask(_SFIO_pDevice->uAvailableMask) == 1) {
            _SFIO_pData->Session.eDevice = SFIOFirstDeviceFromMask(_SFIO_pDevice->uAvailableMask);
            _SFIO_pData->eState = 4;
        } else if (uSearchDirection == 0) {
            _SFIO_pData->Session.eDevice = SFIOFirstDeviceFromMask(_SFIO_pDevice->uAvailableMask);
            _SFIO_pData->eState = 1;
        } else if (uSearchDirection == 1) {
            _SFIO_pData->Session.eDevice = SFIOLastDeviceFromMask(_SFIO_pDevice->uAvailableMask);
            _SFIO_pData->eState = 1;
        } else {
            return SFIO_ERROR_INVALIDPARAMETERS;
        }
    } else {
        _SFIO_pData->Session.eDevice = eDevice;
        _SFIO_pData->eState = 4;
    }
    SFIOSetLastError(SFIO_ERROR_NONE);
    strcpy(_SFIO_pData->Session.szName, pName);
    _SFIO_pData->uSearchDirection = uSearchDirection;
    fn_80172FA4(1);
    _SFIO_pDevice->fn.MountCallback(_SFIO_pData->Session.eDevice);
    _SFIO_pData->eOperation = 1;
    return SFIO_ERROR_NONE;
}

SFIOErrorE fn_8017009C_OpenStart(const char* pName, int eDevice, int uSearchDirection) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pName == NULL) return SFIO_ERROR_INVALIDPARAMETERS;

    if (!(eDevice == SFIO_DEVICE_INVALID
          || (eDevice <= SFIO_DEVICE_LAST && eDevice >= SFIO_DEVICE_FIRST))) return SFIO_ERROR_INVALIDDEVICE;
    if (eDevice != SFIO_DEVICE_INVALID) {
        if (!(u16)((1 << eDevice) & _SFIO_pDevice->uAvailableMask)) return SFIO_ERROR_UNSUPPORTEDDEVICE;
    }
    if (_SFIO_pData->eState != 0) return SFIO_ERROR_INVALIDCALL;
    memset(&_SFIO_pData->Session, 0, sizeof(SFIOSession));
    if (eDevice == SFIO_DEVICE_INVALID) {
        if (SFIONumDevicesInMask(_SFIO_pDevice->uAvailableMask) == 1) {
            _SFIO_pData->Session.eDevice = SFIOFirstDeviceFromMask(_SFIO_pDevice->uAvailableMask);
            _SFIO_pData->eState = 6;
        } else if (uSearchDirection == 0) {
            _SFIO_pData->Session.eDevice = SFIOFirstDeviceFromMask(_SFIO_pDevice->uAvailableMask);
            _SFIO_pData->eState = 3;
        } else if (uSearchDirection == 1) {
            _SFIO_pData->Session.eDevice = SFIOLastDeviceFromMask(_SFIO_pDevice->uAvailableMask);
            _SFIO_pData->eState = 3;
        } else {
            return SFIO_ERROR_INVALIDPARAMETERS;
        }
    } else {
        _SFIO_pData->Session.eDevice = eDevice;
        _SFIO_pData->eState = 6;
    }
    SFIOSetLastError(SFIO_ERROR_NONE);
    strcpy(_SFIO_pData->Session.szName, pName);
    _SFIO_pData->uSearchDirection = uSearchDirection;
    fn_80172FA4(1);
    _SFIO_pDevice->fn.MountCallback(_SFIO_pData->Session.eDevice);
    _SFIO_pData->eOperation = 1;
    return SFIO_ERROR_NONE;
}

// Close the session: copy the caller's session info back and start the close sequence (op 0x18).
SFIOErrorE SFIOEnd(SFIOSession* pSession) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pSession == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (_SFIO_pData->eState != 0) return SFIO_ERROR_INVALIDCALL;
    memcpy(&_SFIO_pData->Session, pSession, sizeof(SFIOSession));
    _SFIO_pData->eState = 7;
    _SFIO_pData->eOperation = 0x18;
    _SFIO_pDevice->fn.FlushCallback(pSession->uHandle);
    return SFIO_ERROR_NONE;
}

// Seek within the open save. SFIO_SEEK_SET adds the header size, so uOffset counts from the data.
SFIOErrorE SFIOSeek(SFIOSession* pSession, u32 uOffset, SFIOSeekE eSeek) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pSession == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (_SFIO_pData->eState != 0) return SFIO_ERROR_INVALIDCALL;
    _SFIO_pData->eState = 8;
    _SFIO_pData->eOperation = 0x1B;
    SFIOSetLastError(SFIO_ERROR_NONE);
    memcpy(&_SFIO_pData->Session, pSession, sizeof(SFIOSession));
    if (eSeek == SFIO_SEEK_SET) {
        _SFIO_pData->uExpectedResult = uOffset + SFIOGetHeaderSize();
        _SFIO_pDevice->fn.SeekCallback(_SFIO_pData->Session.uHandle, uOffset + SFIOGetHeaderSize(), eSeek);
    } else {
        _SFIO_pData->uExpectedResult = uOffset;
        _SFIO_pDevice->fn.SeekCallback(_SFIO_pData->Session.uHandle, uOffset, eSeek);
    }
    return SFIO_ERROR_NONE;
}

SFIOErrorE SFIORead(SFIOSession* pSession, void* pBuffer, u32 uSize) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pSession == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (_SFIO_pData->eState != 0) return SFIO_ERROR_INVALIDCALL;
    _SFIO_pData->eState = 0xA;
    _SFIO_pData->eOperation = 0x1D;
    SFIOSetLastError(SFIO_ERROR_NONE);
    memcpy(&_SFIO_pData->Session, pSession, sizeof(SFIOSession));
    _SFIO_pData->uExpectedResult = uSize;
    _SFIO_pDevice->fn.ReadCallback(pSession->uHandle, pBuffer, uSize);
    return SFIO_ERROR_NONE;
}

SFIOErrorE SFIOWrite(SFIOSession* pSession, void* pBuffer, u32 uSize) {
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (pSession == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (_SFIO_pData->eState != 0) return SFIO_ERROR_INVALIDCALL;
    _SFIO_pData->eState = 9;
    _SFIO_pData->eOperation = 0x1C;
    SFIOSetLastError(SFIO_ERROR_NONE);
    memcpy(&_SFIO_pData->Session, pSession, sizeof(SFIOSession));
    _SFIO_pData->uExpectedResult = uSize;
    _SFIO_pDevice->fn.WriteCallback(pSession->uHandle, pBuffer, uSize);
    return SFIO_ERROR_NONE;
}


// Main pump. Drives the platform layer, filters the error, then runs this state's continuation.
SFIOErrorE SFIOUpdate(SFIOProcessE* pProcess, int* pResult) {
    SFIOErrorE eError = SFIO_ERROR_NONE;
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (_SFIO_pDevice->fn.ProcessCallback == NULL) return SFIO_ERROR_INVALIDCALL;
    if (pProcess == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (pResult == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    eError = _SFIO_pDevice->fn.ProcessCallback(pProcess, pResult);
    if (*pProcess == SFIO_PROCESS_NONE && _SFIO_pData->eState != 0) return SFIO_ERROR_DIDNOTTERMINATE;
    if (*pProcess == SFIO_PROCESS_COMPLETE) {
        eError = _SFIO_pDevice->pValidateTable[_SFIO_pData->eOperation](eError, *pProcess, *pResult);
        if (eError == SFIO_ERROR_RESULTOUTOFRANGE) {
            _SFIO_pData->eState = 0;
            _SFIO_pData->eOperation = 0;
            return eError;
        }
        if (eError == SFIO_ERROR_UNEXPECTEDERROR) return eError;
        eError = _SFIO_pDevice->pContinueTable[_SFIO_pData->eState](eError, pProcess, pResult);
        if (*pProcess == SFIO_PROCESS_COMPLETE) {
            if (_SFIO_pData->eState == 5 || _SFIO_pData->eState == 2 || _SFIO_pData->eState == 7 ||
                _SFIO_pData->eState == SFIO_STATE_BUSY_A || _SFIO_pData->eState == SFIO_STATE_BUSY_B ||
                _SFIO_pData->eState == SFIO_STATE_BUSY_C) {
                fn_80172FA4(0);
            }
            _SFIO_pData->eState = 0;
            _SFIO_pData->eOperation = 0;
        }
    }
    return eError;
}

SFIOErrorE SFIOGetDeviceInfo(int eDevice, u8* pInfo) {
    if (pInfo == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    if (!(eDevice <= SFIO_DEVICE_LAST && eDevice >= SFIO_DEVICE_FIRST)) return SFIO_ERROR_INVALIDDEVICE;
    fn_80171308(eDevice, pInfo);
    return SFIO_ERROR_NONE;
}

SFIOErrorE SFIOSetDescriptor(SFIODescriptor* pDescriptor) {
    if (pDescriptor == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if (!SFIOIsInitialized()) return SFIO_ERROR_NOTINITIALIZED;
    memcpy(&_SFIO_pDevice->desc, pDescriptor, sizeof(SFIODescriptor));
    fn_8017124C(pDescriptor, &_SFIO_pDevice->uFileSize, &_SFIO_pDevice->uNumFiles);
    return fn_80173024(pDescriptor);
}

#line 3286
BOOL SFIOValidateFilename(const char* pFilename) {
    SFIO_ASSERT(NULL != pFilename);
    return fn_80172D54(pFilename);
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
void fn_8017124C(SFIODescriptor* pDescriptor, u32* pSize, u32* pEntries) {
    fn_80172D7C(pDescriptor, pSize, pEntries);
}

void SFIOGetSignatureMethod(const ChecksumTypeT** ppInterface) {
    llSFIOGetSignatureMethod(ppInterface);
}

static u32 SFIOGetHeaderSize(void) {
    return fn_80173000();
}

// Dispatch tables. Two states (1/2 and 4/5) are handled by the platform layer directly.
SFIOErrorE (*gSFIOContinueTable[14])(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) = {
    fn_8016EA60_ContinueIdle,   // 0  idle
    fn_80171E94,                    // 1
    fn_801727C8,                    // 2
    fn_8016EA94_ContinueOpen,             // 3
    fn_80171E94,                    // 4
    fn_801727C8,                    // 5
    fn_8016EA94_ContinueOpen,             // 6
    fn_8016F148_ContinueClose,            // 7
    fn_8016EF90_ContinueSeekReadWrite,              // 8
    fn_8016EF90_ContinueSeekReadWrite,              // 9
    fn_8016EF90_ContinueSeekReadWrite,              // 10
    SFIOContinueAbort,              // 11
    SFIOContinueAbort,              // 12
    SFIOContinueAbort,              // 13
};

SFIOErrorE (*gSFIOValidateTable[30])(SFIOErrorE eError, int uProcess, int uResult) = {
    SFIOReturnFirstArg,       SFIOValidateErrorOp01,   SFIOValidateErrorOp02,   SFIOValidateErrorOp03,
    SFIOValidateErrorOp04,    SFIOValidateErrorOp05,   SFIOValidateErrorOp16,   SFIOValidateErrorOpMisc,
    SFIOValidateErrorOp18,    SFIOValidateErrorOp19,   SFIOValidateErrorOp16,   SFIOValidateErrorOpMisc,
    SFIOValidateErrorOp18,    SFIOValidateErrorOp19,   SFIOValidateErrorOp16,   SFIOValidateErrorOpMisc,
    SFIOValidateErrorOp18,    SFIOValidateErrorOp19,   SFIOValidateErrorOp12,   SFIOValidateErrorOp14,
    SFIOValidateErrorOp14,    SFIOValidateErrorOp14,   SFIOValidateErrorOp16,   SFIOValidateErrorOp17,
    SFIOValidateErrorOp18,    SFIOValidateErrorOp19,   SFIOValidateErrorOp1A,   SFIOValidateErrorOpMisc,
    SFIOValidateErrorOpMisc,  SFIOValidateErrorOpMisc,
};
