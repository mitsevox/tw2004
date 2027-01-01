// llSharedFileIO.c: the GameCube layer under SharedFileIO.c: maps SFIO devices to memory card
// slots, builds the save's file name, sets the banner and icon of a new save, and runs the save and
// delete sequences (probe, check free space, mount, write the header block).

#include "Common/SharedFileIO.h"
#include "core/card.h"

#define SFIO_HEADER_SIZE 0x2000     // the header block at the start of every save: one card block

// The CARD channel (slot A or B) of an SFIO device.
void fn_80171308(int eDevice, u8* pDeviceInfo) {
#line 104 "../../../Source/NGC/SharedFileIO/llSharedFileIO.c"
    SFIO_ASSERT(NULL != pDeviceInfo);
    switch (eDevice) {
    case SFIO_DEVICE_FIRST:
        *pDeviceInfo = 0;
        break;
    case SFIO_DEVICE_LAST:
        *pDeviceInfo = 1;
        break;
    default:
#line 109
        SFIO_ASSERT(FALSE);
        break;
    }
}

// Set up a new save's directory entry: no banner, one RGB5A3 icon frame shown slowly, the icon
// image at 0x40 and the comment at the start of the file.
static void fn_80171400(s32 nFileNo, int eDevice) {
    u8 uChan;
    s32 uErr = 0;
    CARDStat stat;
    fn_80171308(eDevice, &uChan);
    uErr = CARDGetStatus(uChan, nFileNo, &stat);
#line 122
    SFIO_ASSERT(CARD_RESULT_READY == uErr);
    // The CARD library's setter macros, expanded: clear the field, OR in the value.
    // n in "<< (2 * n)" is the icon frame.
    stat.bannerFormat = (u8)((stat.bannerFormat & ~3) | 0);                            // no banner
    stat.iconFormat = (u16)((stat.iconFormat & ~(3 << (2 * 0))) | (2 << (2 * 0)));  // frame 0: RGB5A3
    stat.iconSpeed = (u16)((stat.iconSpeed & ~(3 << (2 * 0))) | (3 << (2 * 0)));    // frame 0: slow
    stat.iconSpeed = (u16)((stat.iconSpeed & ~(3 << (2 * 1))) | (0 << (2 * 1)));    // frame 1: the end
    stat.bannerFormat = (u8)((stat.bannerFormat & ~4) | 0);                            // loop the icon
    stat.iconAddr = 0x40;
    stat.commentAddr = 0;
    uErr = CARDSetStatus(uChan, nFileNo, &stat);
#line 133
    SFIO_ASSERT(CARD_RESULT_READY == uErr);
}

// The name to look for on the card: the save's file name. Returns the end of the name.
char* fn_801715B8(char* pSearchName, SFIODescriptor* pSysData, const char* pFilename) {
    char* p = pSearchName;
#line 161
    SFIO_ASSERT(NULL != pSearchName);
    SFIO_ASSERT(NULL != pSysData);
    SFIO_ASSERT(NULL != pFilename);
    memset(p, 0, 0x20);
    memcpy(p, pFilename, strlen(pFilename));
    p = p + strlen(pFilename);
    return p;
}

// The directory and file name a save is created under: no directory, the host's name as it is.
void fn_80171744(char* pDirName, char* pFileName, SFIODescriptor* pSysData, const char* pSharedName) {
    char* p = NULL;
#line 185
    SFIO_ASSERT(NULL != pDirName);
    SFIO_ASSERT(NULL != pFileName);
    SFIO_ASSERT(NULL != pSysData);
    SFIO_ASSERT(NULL != pSharedName);
    p = pDirName;
    memset(p, 0, 1);
    p = pFileName;
    memset(p, 0, 0x20);
    memcpy(p, pSharedName, strlen(pSharedName));
    p = p + strlen(pSharedName);
}

// The next three build "<directory>/<file>" paths (not used on the GameCube).
char* fn_8017193C(char* pSaveName, const char* pDirectory) {
    char* p = pSaveName;
    u8 i = 0;
#line 277
    SFIO_ASSERT(NULL != pSaveName);
    SFIO_ASSERT(NULL != pDirectory);
    memset(p, 0, 0x20);
    memcpy(p, pDirectory, 1);
    for (i = 0; i < 1; i++) {
        if (*p == 0) {
            break;
        } else {
            p++;
        }
    }
    memcpy(p, "/", 1);
    p++;
    memcpy(p, pDirectory, 1);
    return p;
}

char* fn_80171ADC(char* pIconName, const char* pDirectory) {
    char* p = pIconName;
    char szIcon[] = "View.ico";
    u8 i = 0;
#line 338
    SFIO_ASSERT(NULL != pIconName);
    SFIO_ASSERT(NULL != pDirectory);
    memset(p, 0, 0x20);
    memcpy(p, pDirectory, 1);
    for (i = 0; i < 1; i++) {
        if (*p == 0) {
            break;
        } else {
            p++;
        }
    }
    memcpy(p, "/", 1);
    p++;
    memcpy(p, szIcon, strlen(szIcon));
    return p;
}

char* fn_80171CB8(char* pSystemName, const char* pDirectory) {
    char* p = pSystemName;
    char szSystem[] = "icon.sys";
    u8 i = 0;
#line 399
    SFIO_ASSERT(NULL != pSystemName);
    SFIO_ASSERT(NULL != pDirectory);
    memset(p, 0, 0x20);
    memcpy(p, pDirectory, 1);
    for (i = 0; i < 1; i++) {
        if (*p == 0) {
            break;
        } else {
            p++;
        }
    }
    memcpy(p, "/", 1);
    p++;
    memcpy(p, szSystem, strlen(szSystem));
    return p;
}

// Continuation for a save (states 1 and 4): probe for the file, which must not exist yet, check the
// free space and directory entries, create and open it, write the header block, set its banner and
// icon, close it and unmount. When searching (state 1), a failure moves on to the next device.
SFIOErrorE fn_80171E94(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    char szSearchName[0x20];
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(_SFIO_pData->eState == 1 || _SFIO_pData->eState == 4)) return SFIO_ERROR_INTERNAL;
    *pProcess = SFIO_PROCESS_CONTINUE;
    switch (_SFIO_pData->eOperation) {
    case 1:
        if (eError == SFIO_ERROR_NONE) {
            fn_801715B8(szSearchName, &_SFIO_pDevice->desc, _SFIO_pData->Session.szName);
            _SFIO_pData->eOperation = 2;
            _SFIO_pDevice->fn.FindCallback(szSearchName, _SFIO_pData->Session.eDevice);
        } else if (eError == SFIO_ERROR_NODEVICE) {
            if (_SFIO_pData->eState == 1) {
                _SFIO_pData->Session.eDevice = SFIONextDeviceFromMask(_SFIO_pDevice->uAvailableMask, _SFIO_pData->uSearchDirection);
                if (_SFIO_pData->Session.eDevice != SFIO_DEVICE_INVALID) {
                    _SFIO_pData->eOperation = 1;
                    _SFIO_pDevice->fn.MountCallback(_SFIO_pData->Session.eDevice);
                    return SFIO_ERROR_NONE;
                }
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIOGetLastError();
            } else {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return eError;
            }
        } else {
            *pProcess = SFIO_PROCESS_COMPLETE;
            return eError;
        }
        break;
    case 2:
        if (eError == SFIO_ERROR_NONE) {
            if (*pResult == 0) {
                _SFIO_pData->eOperation = 3;
                _SFIO_pDevice->fn.FreeSpaceCallback(_SFIO_pData->Session.eDevice);
            } else if (*pResult == 1) {
                SFIOSetLastError(SFIO_ERROR_FILEALREADYEXISTS);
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
    case 3:
        if (eError == SFIO_ERROR_NONE) {
            if (*pResult < 0) {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_RESULTOUTOFRANGE;
            } else if (_SFIO_pDevice->uFileSize <= *pResult) {
                _SFIO_pData->eOperation = 4;
                _SFIO_pDevice->fn.FreeEntryCallback(_SFIO_pData->Session.eDevice);
            } else {
                SFIOSetLastError(SFIO_ERROR_NOTENOUGHSPACE);
                _SFIO_pData->eOperation = 0x1A;
                _SFIO_pDevice->fn.UnMountCallback(_SFIO_pData->Session.eDevice);
            }
        } else {
            SFIOSetLastError(eError);
            return fn_8016DA84_StartUnmount(_SFIO_pData->Session.eDevice, pProcess);
        }
        break;
    case 4:
        if (eError == SFIO_ERROR_NONE) {
            if (*pResult < 0) {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_RESULTOUTOFRANGE;
            } else if (_SFIO_pDevice->uNumFiles <= *pResult) {
                fn_80171744(_SFIO_pData->Session.szDirName, _SFIO_pData->Session.szFileName, &_SFIO_pDevice->desc,
                            _SFIO_pData->Session.szName);
                _SFIO_pData->eOperation = 5;
                _SFIO_pDevice->fn.CreateCallback(_SFIO_pData->Session.szFileName, _SFIO_pDevice->uFileSize,
                                                 _SFIO_pData->Session.eDevice);
            } else {
                SFIOSetLastError(SFIO_ERROR_NOTENOUGHSPACE);  // no free directory entry
                _SFIO_pData->eOperation = 0x1A;
                _SFIO_pDevice->fn.UnMountCallback(_SFIO_pData->Session.eDevice);
            }
        } else {
            SFIOSetLastError(eError);
            return fn_8016DA84_StartUnmount(_SFIO_pData->Session.eDevice, pProcess);
        }
        break;
    case 5:
        if (eError == SFIO_ERROR_NONE) {
            _SFIO_pData->eOperation = 6;
            _SFIO_pDevice->fn.OpenCallback("", _SFIO_pData->Session.szFileName, _SFIO_pData->Session.eDevice,
                                           4);
        } else {
            SFIOSetLastError(eError);
            return fn_8016DA84_StartUnmount(_SFIO_pData->Session.eDevice, pProcess);
        }
        break;
    case 6:
        if (eError == SFIO_ERROR_NONE) {
            _SFIO_pData->Session.uHandle = *pResult;
            _SFIO_pData->eOperation = 7;
            _SFIO_pDevice->fn.WriteCallback(_SFIO_pData->Session.uHandle, _SFIO_pDevice->desc.pHeader,
                                       _SFIO_pDevice->desc.uFirstPartSize
                                               + _SFIO_pDevice->desc.uSecondPartSize);
        } else {
            SFIOSetLastError(eError);
            return fn_8016DA84_StartUnmount(_SFIO_pData->Session.eDevice, pProcess);
        }
        break;
    case 7:
        if (eError == SFIO_ERROR_NONE) {
            _SFIO_pData->eOperation = 0x17;
            _SFIO_pDevice->fn.SetAttrCallback(_SFIO_pData->Session.uHandle, 0x44);
        } else {
            SFIOSetLastError(eError);
            return SFIOStartOp18(&_SFIO_pData->Session.uHandle, pProcess);
        }
        break;
    case 0x17:
        if (eError == SFIO_ERROR_NONE) {
            fn_80171400(_SFIO_pData->Session.uHandle, _SFIO_pData->Session.eDevice);
            _SFIO_pData->eOperation = 8;
            _SFIO_pDevice->fn.FlushCallback(_SFIO_pData->Session.uHandle);
        } else {
            SFIOSetLastError(eError);
            return SFIOStartOp18(&_SFIO_pData->Session.uHandle, pProcess);
        }
        break;
    case 8:
        if (eError == SFIO_ERROR_NONE) {
            _SFIO_pData->eOperation = 9;
            _SFIO_pDevice->fn.CloseCallback(_SFIO_pData->Session.uHandle);
        } else {
            SFIOSetLastError(eError);
            return SFIOStartOp19(&_SFIO_pData->Session.uHandle, pProcess);
        }
        break;
    case 9:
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
            if (_SFIO_pData->eState == 4) {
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

// Continuation for a delete (states 2 and 5): probe for the file, which must exist, delete it
// (GetFileCallback, DeleteCallback, DestroyCallback), then select the device again. Searching, a failure
// tries the next device.
SFIOErrorE fn_801727C8(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    char szSearchName[0x20];
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(_SFIO_pData->eState == 2 || _SFIO_pData->eState == 5)) return SFIO_ERROR_INTERNAL;
    *pProcess = SFIO_PROCESS_CONTINUE;
    switch (_SFIO_pData->eOperation) {
    case 1:
        SFIOSetLastError(SFIO_ERROR_NONE);
        if (eError == SFIO_ERROR_NONE) {
            fn_801715B8(szSearchName, &_SFIO_pDevice->desc, _SFIO_pData->Session.szName);
            _SFIO_pData->eOperation = 2;
            _SFIO_pDevice->fn.FindCallback(szSearchName, _SFIO_pData->Session.eDevice);
        } else if (eError == SFIO_ERROR_NODEVICE) {
            if (_SFIO_pData->eState == 1) {
                _SFIO_pData->Session.eDevice = SFIONextDeviceFromMask(_SFIO_pDevice->uAvailableMask, _SFIO_pData->uSearchDirection);
                if (_SFIO_pData->Session.eDevice != SFIO_DEVICE_INVALID) {
                    _SFIO_pData->eOperation = 1;
                    _SFIO_pDevice->fn.MountCallback(_SFIO_pData->Session.eDevice);
                    return SFIO_ERROR_NONE;
                }
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIOGetLastError();
            } else {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return eError;
            }
        } else {
            *pProcess = SFIO_PROCESS_COMPLETE;
            return eError;
        }
        break;
    case 2:
        if (eError == SFIO_ERROR_NONE) {
            if (*pResult == 1) {
                _SFIO_pDevice->fn.GetFileCallback(_SFIO_pData->Session.szFileName);
                _SFIO_pData->eOperation = 0x15;
                _SFIO_pDevice->fn.DeleteCallback(_SFIO_pData->Session.szDirName,
                                                 _SFIO_pData->Session.szFileName, _SFIO_pData->Session.eDevice);
            } else if (*pResult == 0) {
                SFIOSetLastError(SFIO_ERROR_NOFILE);
                return fn_8016DA84_StartUnmount(_SFIO_pData->Session.eDevice, pProcess);
            } else {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_RESULTOUTOFRANGE;
            }
        } else {
            SFIOSetLastError(eError);
            return fn_8016DA84_StartUnmount(_SFIO_pData->Session.eDevice, pProcess);
        }
        break;
    case 0x15:
        if (eError == SFIO_ERROR_NODEVICE) {
            if (SFIOGetLastError() == SFIO_ERROR_NONE) {
                SFIOSetLastError(eError);
            }
            return fn_8016DA84_StartUnmount(_SFIO_pData->Session.eDevice, pProcess);
        } else {
            if (eError != SFIO_ERROR_NOFILE && SFIOGetLastError() == SFIO_ERROR_NONE) {
                SFIOSetLastError(eError);
            }
            _SFIO_pData->eOperation = 0x12;
            _SFIO_pDevice->fn.DestroyCallback(_SFIO_pData->Session.szDirName, _SFIO_pData->Session.eDevice);
        }
        break;
    case 0x12:
        if (eError == SFIO_ERROR_NONE) {
            if (SFIOGetLastError() == SFIO_ERROR_NONE) {
                SFIOSetLastError(eError);
            }
            _SFIO_pData->eOperation = 0x1A;
            _SFIO_pDevice->fn.UnMountCallback(_SFIO_pData->Session.eDevice);
        } else {
            if (SFIOGetLastError() == SFIO_ERROR_NONE) {
                SFIOSetLastError(eError);
            }
            return fn_8016DA84_StartUnmount(_SFIO_pData->Session.eDevice, pProcess);
        }
        break;
    case 0x1A:
        if (eError == SFIO_ERROR_NONE) {
            if (_SFIO_pData->eState == 5) {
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

// Any file name is valid on the GameCube.
BOOL fn_80172D54(const char* pFilename) {
    return TRUE;
}

// The size of a save on the card (the header block plus the data, in whole blocks) and the
// directory entries it takes.
void fn_80172D7C(SFIODescriptor* pData, u32* pSize, u32* pEntries) {
    u32 uDataSize = 0;
    u32 uHeaderSize = 0;
    u32 uSize = 0;
#line 1400
    SFIO_ASSERT(NULL != pData);
    SFIO_ASSERT(NULL != pSize);
    SFIO_ASSERT(NULL != pEntries);
    uDataSize = pData->uDataSize;
    uHeaderSize = SFIO_HEADER_SIZE;
    uSize = uDataSize + uHeaderSize;
    uSize = uSize % 0x2000 != 0 ? (uSize / 0x2000 + 1) * 0x2000 : uSize / 0x2000 * 0x2000;
    *pSize = uSize;
    *pEntries = 1;
}

// The checksum the library uses on this platform: CRC32.
void llSFIOGetSignatureMethod(const ChecksumTypeT** ppInterface) {
    const ChecksumTypeT* pInterface = NULL;
    pInterface = ChecksumCRC32QueryType();
    if (ppInterface != NULL) {
        *ppInterface = pInterface;
    }
}

// Allow or forbid access to other games' files for the length of an operation.
void fn_80172FA4(BOOL bEnable) {
    BOOL bPrevious = FALSE;
    bPrevious = __CARDEnableGlobal(bEnable);
}

u32 fn_80173000(void) {
    return SFIO_HEADER_SIZE;
}

// Check a save descriptor: the header image must be 32-byte aligned (the card is written by DMA)
// and exactly one block long.
SFIOErrorE fn_80173024(SFIODescriptor* pDescriptor) {
    if (pDescriptor == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if ((uptr)pDescriptor->pHeader % 32 != 0) return SFIO_ERROR_INVALIDPARAMETERS;
    if ((pDescriptor->uFirstPartSize + pDescriptor->uSecondPartSize) % 0x2000 != 0) {
        return SFIO_ERROR_INVALIDPARAMETERS;
    }
    if (pDescriptor->uFirstPartSize + pDescriptor->uSecondPartSize != SFIO_HEADER_SIZE) {
        return SFIO_ERROR_INVALIDPARAMETERS;
    }
    return SFIO_ERROR_NONE;
}
