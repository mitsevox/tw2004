// llSharedFileIO.c: the GameCube layer under SharedFileIO.c: maps SFIO devices to memory card slots,
// names a save's file, sets its icon and comment, and runs the steps of a create and of a delete.

#include "Common/SharedFileIO.h"
#include "core/card.h"

// The memory card slot of an SFIO device.
void llSFIOGetDeviceInformation(SFIODeviceE eDevice, SFIODeviceInformationT* pDeviceInfo) {
#line 104 "../../../Source/NGC/SharedFileIO/llSharedFileIO.c"
    SFIO_ASSERT(NULL != pDeviceInfo);
    switch (eDevice) {
    case SFIO_DEVICE_FIRST:
        pDeviceInfo->uPort = 0;
        break;
    case SFIO_DEVICE_LAST:
        pDeviceInfo->uPort = 1;
        break;
    default:
#line 109
        SFIO_ASSERT(FALSE);
        break;
    }
}

// Sets up a new save's directory entry: no banner, one RGB5A3 icon frame shown slowly, the comment at
// the start of the file and the icon's image after it.
static void llSFIOSetFileStatus(int iHandle, SFIODeviceE eDevice) {
    SFIODeviceInformationT deviceInfo;
    s32 uErr = 0;
    CARDStat stat;
    llSFIOGetDeviceInformation(eDevice, &deviceInfo);
    uErr = CARDGetStatus(deviceInfo.uPort, iHandle, &stat);
#line 122
    SFIO_ASSERT(CARD_RESULT_READY == uErr);
    CARDSetBannerFormat(&stat, CARD_STAT_BANNER_NONE);
    CARDSetIconFormat(&stat, 0, CARD_STAT_ICON_RGB5A3);
    CARDSetIconSpeed(&stat, 0, CARD_STAT_SPEED_SLOW);
    CARDSetIconSpeed(&stat, 1, CARD_STAT_SPEED_END);
    CARDSetIconAnim(&stat, CARD_STAT_ANIM_LOOP);
    stat.iconAddr = CARD_COMMENT_SIZE;
    stat.commentAddr = 0;
    uErr = CARDSetStatus(deviceInfo.uPort, iHandle, &stat);
#line 133
    SFIO_ASSERT(CARD_RESULT_READY == uErr);
}

// The name to look for on the card: the host's name for the save. Returns the end of the name.
char* llSFIOMakeSearchName(char* pSearchName, SFIOSystemDataT* pSysData, const char* pFilename) {
    char* pCursor = pSearchName;
#line 161
    SFIO_ASSERT(NULL != pSearchName);
    SFIO_ASSERT(NULL != pSysData);
    SFIO_ASSERT(NULL != pFilename);
    memset(pCursor, 0, SFIO_MAX_FILENAME);
    memcpy(pCursor, pFilename, strlen(pFilename));
    pCursor = pCursor + strlen(pFilename);
    return pCursor;
}

// The directory and file name of a save: no directory, the host's name as it is.
void llSFIOMakeNames(char* pDirName, char* pFileName, SFIOSystemDataT* pSysData, const char* pSharedName) {
    char* pCursor = NULL;
#line 185
    SFIO_ASSERT(NULL != pDirName);
    SFIO_ASSERT(NULL != pFileName);
    SFIO_ASSERT(NULL != pSysData);
    SFIO_ASSERT(NULL != pSharedName);
    pCursor = pDirName;
    memset(pCursor, 0, SFIO_MAX_DIRECTORY);
    pCursor = pFileName;
    memset(pCursor, 0, SFIO_MAX_FILENAME);
    memcpy(pCursor, pSharedName, strlen(pSharedName));
    pCursor = pCursor + strlen(pSharedName);
}

// The path of the data file in a save's directory: "<directory>/<directory>". Nothing calls this or the
// next two.
char* llSFIOMakeSaveName(char* pSaveName, const char* pDirectory) {
    char* pCursor = pSaveName;
    u8 i = 0;
#line 277
    SFIO_ASSERT(NULL != pSaveName);
    SFIO_ASSERT(NULL != pDirectory);
    memset(pCursor, 0, SFIO_MAX_FILENAME);
    memcpy(pCursor, pDirectory, SFIO_MAX_DIRECTORY);
    for (i = 0; i < SFIO_MAX_DIRECTORY; i++) {
        if (*pCursor == 0) {
            break;
        } else {
            pCursor++;
        }
    }
    memcpy(pCursor, "/", 1);
    pCursor++;
    memcpy(pCursor, pDirectory, SFIO_MAX_DIRECTORY);
    return pCursor;
}

// The path of the icon file in a save's directory: "<directory>/View.ico".
char* llSFIOMakeIconName(char* pIconName, const char* pDirectory) {
    char* pCursor = pIconName;
    char szIcon[] = "View.ico";
    u8 i = 0;
#line 338
    SFIO_ASSERT(NULL != pIconName);
    SFIO_ASSERT(NULL != pDirectory);
    memset(pCursor, 0, SFIO_MAX_FILENAME);
    memcpy(pCursor, pDirectory, SFIO_MAX_DIRECTORY);
    for (i = 0; i < SFIO_MAX_DIRECTORY; i++) {
        if (*pCursor == 0) {
            break;
        } else {
            pCursor++;
        }
    }
    memcpy(pCursor, "/", 1);
    pCursor++;
    memcpy(pCursor, szIcon, strlen(szIcon));
    return pCursor;
}

// The path of the system file in a save's directory: "<directory>/icon.sys".
char* llSFIOMakeSystemName(char* pSystemName, const char* pDirectory) {
    char* pCursor = pSystemName;
    char szSystem[] = "icon.sys";
    u8 i = 0;
#line 399
    SFIO_ASSERT(NULL != pSystemName);
    SFIO_ASSERT(NULL != pDirectory);
    memset(pCursor, 0, SFIO_MAX_FILENAME);
    memcpy(pCursor, pDirectory, SFIO_MAX_DIRECTORY);
    for (i = 0; i < SFIO_MAX_DIRECTORY; i++) {
        if (*pCursor == 0) {
            break;
        } else {
            pCursor++;
        }
    }
    memcpy(pCursor, "/", 1);
    pCursor++;
    memcpy(pCursor, szSystem, strlen(szSystem));
    return pCursor;
}

// The next step of a create: mount the card, look for the save, which must not exist yet, check the free
// space and directory entries, create and open the file, write its header block, set its icon, close it
// and unmount. A search over several cards moves on when a card is missing, already holds the save or has
// no room for it; any other failure closes down and ends it.
SFIOErrorE llSFIOProcessCreate(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    char aFullPath[SFIO_MAX_FILENAME];
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(SFIO_pActionData->eAction == SFIO_ACTION_CREATE_MULTIDEVICE ||
          SFIO_pActionData->eAction == SFIO_ACTION_CREATE_SINGLEDEVICE)) {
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
            if (SFIO_pActionData->eAction == SFIO_ACTION_CREATE_MULTIDEVICE) {
                SFIO_pActionData->FileDesc.eDevice =
                    SFIOGetNextDevice(SFIO_pLibData->uDeviceMask, SFIO_pActionData->eSort);
                if (SFIO_pActionData->FileDesc.eDevice != SFIO_DEVICE_INVALID) {
                    SFIO_pActionData->eSubAction = SFIO_SUBACTION_MOUNT;
                    SFIO_pLibData->Callbacks.MountCallback(SFIO_pActionData->FileDesc.eDevice);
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
    case SFIO_SUBACTION_FIND:
        if (eError == SFIO_ERROR_NONE) {
            if (*pResult == FALSE) {
                SFIO_pActionData->eSubAction = SFIO_SUBACTION_GETFREESPACE;
                SFIO_pLibData->Callbacks.FreeSpaceCallback(SFIO_pActionData->FileDesc.eDevice);
            } else if (*pResult == TRUE) {
                SFIOSetLastError(SFIO_ERROR_FILEALREADYEXISTS);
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
    case SFIO_SUBACTION_GETFREESPACE:
        if (eError == SFIO_ERROR_NONE) {
            if (*pResult < 0) {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_RESULTOUTOFRANGE;
            } else if (SFIO_pLibData->uSpaceRequired <= *pResult) {
                SFIO_pActionData->eSubAction = SFIO_SUBACTION_GETFREEENTRY;
                SFIO_pLibData->Callbacks.FreeEntryCallback(SFIO_pActionData->FileDesc.eDevice);
            } else {
                SFIOSetLastError(SFIO_ERROR_NOTENOUGHSPACE);
                SFIO_pActionData->eSubAction = SFIO_SUBACTION_UNMOUNT;
                SFIO_pLibData->Callbacks.UnMountCallback(SFIO_pActionData->FileDesc.eDevice);
            }
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverUnMountStart(SFIO_pActionData->FileDesc.eDevice, pProcess);
        }
        break;
    case SFIO_SUBACTION_GETFREEENTRY:
        if (eError == SFIO_ERROR_NONE) {
            if (*pResult < 0) {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_RESULTOUTOFRANGE;
            } else if (SFIO_pLibData->uEntriesRequired <= *pResult) {
                llSFIOMakeNames(SFIO_pActionData->FileDesc.aDirectory, SFIO_pActionData->FileDesc.aFilename,
                                &SFIO_pLibData->SysData, SFIO_pActionData->FileDesc.aSharedName);
                SFIO_pActionData->eSubAction = SFIO_SUBACTION_CREATE;
                SFIO_pLibData->Callbacks.CreateCallback(SFIO_pActionData->FileDesc.aFilename,
                                                        SFIO_pLibData->uSpaceRequired,
                                                        SFIO_pActionData->FileDesc.eDevice);
            } else {
                SFIOSetLastError(SFIO_ERROR_NOTENOUGHSPACE);
                SFIO_pActionData->eSubAction = SFIO_SUBACTION_UNMOUNT;
                SFIO_pLibData->Callbacks.UnMountCallback(SFIO_pActionData->FileDesc.eDevice);
            }
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverUnMountStart(SFIO_pActionData->FileDesc.eDevice, pProcess);
        }
        break;
    case SFIO_SUBACTION_CREATE:
        if (eError == SFIO_ERROR_NONE) {
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_OPENICON;
            SFIO_pLibData->Callbacks.OpenCallback("", SFIO_pActionData->FileDesc.aFilename,
                                                  SFIO_pActionData->FileDesc.eDevice, SFIO_OPEN_NEW);
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverUnMountStart(SFIO_pActionData->FileDesc.eDevice, pProcess);
        }
        break;
    case SFIO_SUBACTION_OPENICON:
        if (eError == SFIO_ERROR_NONE) {
            SFIO_pActionData->FileDesc.iHandle = *pResult;
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_WRITEICON;
            SFIO_pLibData->Callbacks.WriteCallback(SFIO_pActionData->FileDesc.iHandle,
                                                   SFIO_pLibData->SysData.pIconBuffer,
                                                   SFIO_pLibData->SysData.uNumBytesIcon +
                                                       SFIO_pLibData->SysData.uNumBytesExtra);
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverUnMountStart(SFIO_pActionData->FileDesc.eDevice, pProcess);
        }
        break;
    case SFIO_SUBACTION_WRITEICON:
        if (eError == SFIO_ERROR_NONE) {
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_SETATTR;
            SFIO_pLibData->Callbacks.SetAttrCallback(SFIO_pActionData->FileDesc.iHandle,
                                                     CARD_ATTR_COMPANY | CARD_ATTR_PUBLIC);
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverFlushStart(&SFIO_pActionData->FileDesc, pProcess);
        }
        break;
    case SFIO_SUBACTION_SETATTR:
        if (eError == SFIO_ERROR_NONE) {
            llSFIOSetFileStatus(SFIO_pActionData->FileDesc.iHandle, SFIO_pActionData->FileDesc.eDevice);
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_FLUSHICON;
            SFIO_pLibData->Callbacks.FlushCallback(SFIO_pActionData->FileDesc.iHandle);
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverFlushStart(&SFIO_pActionData->FileDesc, pProcess);
        }
        break;
    case SFIO_SUBACTION_FLUSHICON:
        if (eError == SFIO_ERROR_NONE) {
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_CLOSEICON;
            SFIO_pLibData->Callbacks.CloseCallback(SFIO_pActionData->FileDesc.iHandle);
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverCloseStart(&SFIO_pActionData->FileDesc, pProcess);
        }
        break;
    case SFIO_SUBACTION_CLOSEICON:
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
            if (SFIO_pActionData->eAction == SFIO_ACTION_CREATE_SINGLEDEVICE) {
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

// The next step of a delete: mount the card, look for the save, which must exist, delete its file, call the
// directory delete with an empty name (a GameCube save has no directory), and unmount. When only deleting
// the file fails, a search over several cards moves on; any other failure ends it, a missing card or save
// among them.
SFIOErrorE llSFIOProcessDelete(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult) {
    char aFullPath[SFIO_MAX_FILENAME];
    if (pProcess == NULL) return SFIO_ERROR_INTERNAL;
    if (pResult == NULL) return SFIO_ERROR_INTERNAL;
    if (!(SFIO_pActionData->eAction == SFIO_ACTION_DELETE_MULTIDEVICE ||
          SFIO_pActionData->eAction == SFIO_ACTION_DELETE_SINGLEDEVICE)) {
        return SFIO_ERROR_INTERNAL;
    }
    *pProcess = SFIO_PROCESS_CONTINUE;
    switch (SFIO_pActionData->eSubAction) {
    case SFIO_SUBACTION_MOUNT:
        SFIOSetLastError(SFIO_ERROR_NONE);
        if (eError == SFIO_ERROR_NONE) {
            llSFIOMakeSearchName(aFullPath, &SFIO_pLibData->SysData, SFIO_pActionData->FileDesc.aSharedName);
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_FIND;
            SFIO_pLibData->Callbacks.FindCallback(aFullPath, SFIO_pActionData->FileDesc.eDevice);
        } else if (eError == SFIO_ERROR_NODEVICE) {
            if (SFIO_pActionData->eAction == SFIO_ACTION_CREATE_MULTIDEVICE) {
                SFIO_pActionData->FileDesc.eDevice =
                    SFIOGetNextDevice(SFIO_pLibData->uDeviceMask, SFIO_pActionData->eSort);
                if (SFIO_pActionData->FileDesc.eDevice != SFIO_DEVICE_INVALID) {
                    SFIO_pActionData->eSubAction = SFIO_SUBACTION_MOUNT;
                    SFIO_pLibData->Callbacks.MountCallback(SFIO_pActionData->FileDesc.eDevice);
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
    case SFIO_SUBACTION_FIND:
        if (eError == SFIO_ERROR_NONE) {
            if (*pResult == TRUE) {
                SFIO_pLibData->Callbacks.GetFileCallback(SFIO_pActionData->FileDesc.aFilename);
                SFIO_pActionData->eSubAction = SFIO_SUBACTION_DELETEDATA;
                SFIO_pLibData->Callbacks.DeleteCallback(SFIO_pActionData->FileDesc.aDirectory,
                                                        SFIO_pActionData->FileDesc.aFilename,
                                                        SFIO_pActionData->FileDesc.eDevice);
            } else if (*pResult == FALSE) {
                SFIOSetLastError(SFIO_ERROR_NOFILE);
                return SFIORecoverUnMountStart(SFIO_pActionData->FileDesc.eDevice, pProcess);
            } else {
                *pProcess = SFIO_PROCESS_COMPLETE;
                return SFIO_ERROR_RESULTOUTOFRANGE;
            }
        } else {
            SFIOSetLastError(eError);
            return SFIORecoverUnMountStart(SFIO_pActionData->FileDesc.eDevice, pProcess);
        }
        break;
    case SFIO_SUBACTION_DELETEDATA:
        if (eError == SFIO_ERROR_NODEVICE) {
            if (SFIOGetLastError() == SFIO_ERROR_NONE) {
                SFIOSetLastError(eError);
            }
            return SFIORecoverUnMountStart(SFIO_pActionData->FileDesc.eDevice, pProcess);
        } else {
            if (eError != SFIO_ERROR_NOFILE && SFIOGetLastError() == SFIO_ERROR_NONE) {
                SFIOSetLastError(eError);
            }
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_DESTROY;
            SFIO_pLibData->Callbacks.DestroyCallback(SFIO_pActionData->FileDesc.aDirectory,
                                                     SFIO_pActionData->FileDesc.eDevice);
        }
        break;
    case SFIO_SUBACTION_DESTROY:
        if (eError == SFIO_ERROR_NONE) {
            if (SFIOGetLastError() == SFIO_ERROR_NONE) {
                SFIOSetLastError(eError);
            }
            SFIO_pActionData->eSubAction = SFIO_SUBACTION_UNMOUNT;
            SFIO_pLibData->Callbacks.UnMountCallback(SFIO_pActionData->FileDesc.eDevice);
        } else {
            if (SFIOGetLastError() == SFIO_ERROR_NONE) {
                SFIOSetLastError(eError);
            }
            return SFIORecoverUnMountStart(SFIO_pActionData->FileDesc.eDevice, pProcess);
        }
        break;
    case SFIO_SUBACTION_UNMOUNT:
        if (eError == SFIO_ERROR_NONE) {
            if (SFIO_pActionData->eAction == SFIO_ACTION_DELETE_SINGLEDEVICE) {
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

// Any file name is valid on the GameCube.
BOOL llSFIOValidateFilename(const char* pFilename) {
    return TRUE;
}

// The size of a save on the card (the header block plus the data, in whole blocks) and the
// directory entries it takes.
void llSFIOCalculateSaveSize(SFIOSystemDataT* pData, u32* pSize, u32* pEntries) {
    u32 uDataSize = 0;
    u32 uIconSize = 0;
    u32 uFileSize = 0;
#line 1400
    SFIO_ASSERT(NULL != pData);
    SFIO_ASSERT(NULL != pSize);
    SFIO_ASSERT(NULL != pEntries);
    uDataSize = pData->uNumBytesData;
    uIconSize = SFIO_HEADER_SIZE;
    uFileSize = uDataSize + uIconSize;
    uFileSize = uFileSize % SFIO_BLOCK_SIZE != 0 ? (uFileSize / SFIO_BLOCK_SIZE + 1) * SFIO_BLOCK_SIZE
                                                 : uFileSize / SFIO_BLOCK_SIZE * SFIO_BLOCK_SIZE;
    *pSize = uFileSize;
    *pEntries = 1;
}

// The checksum the library uses on this platform: CRC32.
void llSFIOGetSignatureMethod(const ChecksumTypeT** pSignature) {
    const ChecksumTypeT* pInternalSignature = NULL;
    pInternalSignature = ChecksumCRC32QueryType();
    if (pSignature != NULL) {
        *pSignature = pInternalSignature;
    }
}

// Allows or forbids access to card files that other games of the same company share.
void llSFIOEnableSharing(BOOL bEnable) {
    BOOL bPrevious = FALSE;
    bPrevious = __CARDEnableGlobal(bEnable);
}

// The space a save keeps in front of its data.
u32 llSFIOGetReservedSize(void) {
    return SFIO_HEADER_SIZE;
}

// Checks a save's description: the header block's image must be 32-byte aligned (the card is written by
// DMA) and exactly one block long.
SFIOErrorE llSFIOValidateSystemData(SFIOSystemDataT* pSysData) {
    if (pSysData == NULL) return SFIO_ERROR_INVALIDPARAMETERS;
    if ((uptr)pSysData->pIconBuffer % 32 != 0) return SFIO_ERROR_INVALIDPARAMETERS;
    if ((pSysData->uNumBytesIcon + pSysData->uNumBytesExtra) % SFIO_BLOCK_SIZE != 0) {
        return SFIO_ERROR_INVALIDPARAMETERS;
    }
    if (pSysData->uNumBytesIcon + pSysData->uNumBytesExtra != SFIO_HEADER_SIZE) {
        return SFIO_ERROR_INVALIDPARAMETERS;
    }
    return SFIO_ERROR_NONE;
}
