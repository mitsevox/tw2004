// EASB.c: the calls a game makes to the EA Sports Bio library: what the profile counts (play time, games,
// accomplishments, its level) and the other games' records in it. The state is gpEASBState; the Bio file
// itself is EASBStorage.c's.

#include "core/easb.h"
#include "platform.h"

EASBState* gpEASBState;

// Checks that the library is running with a valid record for this game, and that the Bio file is open or
// closed as the call needs (EASB_NEED_*).
static EASBErrorE EASB_CheckState(s32 nNeed) {
    if (gpEASBState == NULL) return EASB_ERROR_NOT_INITIALIZED;
    if (gpEASBState->product.bValid == 0) return EASB_ERROR_INVALID_PRODUCT;
    if (EASB_IsFileOpen() == 1 && !EASB_CanReopen()) return EASB_ERROR_UNKNOWN;
    if (nNeed == EASB_NEED_FILE && !EASB_IsFileOpen()) return EASB_ERROR_NOFILE;
    if (nNeed == EASB_NEED_NO_FILE && EASB_IsFileOpen() == 1) return EASB_ERROR_FILE_OPEN;
    return EASB_ERROR_NONE;
}

// Allocates the buffer the Bio's product records are loaded into, every record marked empty.
static EASBErrorE EASB_AllocProductBuffer(void) {
    EASBErrorE eError;
    u8 i;
    u8 j;

    eError = EASB_ERROR_NONE;
    if (gpEASBState->pProductBuffer != NULL) return EASB_ERROR_PRODUCT_ALREADY_LOADED;
    gpEASBState->pProductBuffer = TibExtMemAlloc(gpEASBState->uHeapID, EASB_PRODUCT_BUFFER_SIZE, 4);
    if (gpEASBState->pProductBuffer == NULL) {
        eError = EASB_ERROR_OUT_OF_MEMORY;
    }
    if (eError == EASB_ERROR_NONE) {
        for (i = 0; i < EASB_MAX_PRODUCTS; i++) {
            gpEASBState->pProductBuffer[i].bValid = 0;
            for (j = 0; j < EASB_MAX_ACCOMPLISHMENTS; j++) {
                gpEASBState->pProductBuffer[i].aAccomplishments[j].bValid = 0;
            }
        }
    }
    return eError;
}

// Frees the product buffer.
static EASBErrorE EASB_FreeProductBuffer(void) {
    if (gpEASBState->pProductBuffer == NULL) return EASB_ERROR_PRODUCT_NOT_LOADED;
    TibExtMemFree(gpEASBState->uHeapID, gpEASBState->pProductBuffer, EASB_PRODUCT_BUFFER_SIZE, 4);
    gpEASBState->pProductBuffer = NULL;
    gpEASBState->nProductSlot = EASB_PRODUCT_NONE;
    return EASB_ERROR_NONE;
}

// Puts this game's record into its slot in the loaded Bio, sorts the records, then finds where
// this game's record ended up.
static EASBErrorE EASB_UpdateLoadedProducts(void) {
    EASBErrorE eError;
    u8 nSlot;
    u32 i;

    eError = EASB_GetSlot(&nSlot);
    if (eError == EASB_ERROR_NONE) {
        if (nSlot == EASB_PRODUCT_NONE) return eError;
        memcpy(&gpEASBState->pProductBuffer[nSlot], &gpEASBState->product, sizeof(EASBProduct));
        EASB_SortProducts(gpEASBState->pProductBuffer, EASB_MAX_PRODUCTS);
        gpEASBState->nProductSlot = EASB_PRODUCT_NONE;
        for (i = 0; i < EASB_MAX_PRODUCTS; i++) {
            if (EASB_CompareStrings(gpEASBState->pProductBuffer[i].szName, gpEASBState->product.szName, 1)
                == 0) {
                gpEASBState->nProductSlot = i;
                break;
            }
        }
        return EASB_ERROR_NONE;
    }
    return eError;
}

// Copies this game's picture into the picture slot its record names. Never runs: nothing starts
// EASB_OPERATION_LOAD_IMAGES.
static EASBErrorE EASB_UpdateLoadedImages(void) {
    u32 nImage;

    nImage = EASB_PRODUCT_NONE;
    if (gpEASBState->nProductSlot != EASB_PRODUCT_NONE) {
        nImage = gpEASBState->pProductBuffer[gpEASBState->nProductSlot].nImageSlot;
    }
    if (nImage != EASB_PRODUCT_NONE) {
        memcpy(gpEASBState->pImageBuffer[nImage].aColorTable, gpEASBState->pImage->aColorTable,
               sizeof(gpEASBState->pImage->aColorTable));
        memcpy(gpEASBState->pImageBuffer[nImage].aData, gpEASBState->pImage->aData,
               sizeof(gpEASBState->pImage->aData));
        gpEASBState->pImageBuffer[nImage].bLoaded = 1;
    }
    return EASB_ERROR_NONE;
}

// After a Bio file is made: the product buffer holds only this game's record. The picture part
// never runs, since nothing sets pImageBuffer.
static EASBErrorE EASB_ResetLoadedRecords(void) {
    gpEASBState->product.nImageSlot = 0;
    if (gpEASBState->pProductBuffer != NULL) {
        memset(gpEASBState->pProductBuffer, 0, EASB_PRODUCT_BUFFER_SIZE);
        memcpy(gpEASBState->pProductBuffer, &gpEASBState->product, sizeof(EASBProduct));
        gpEASBState->nProductSlot = 0;
    }
    if (gpEASBState->pImageBuffer != NULL) {
        memset(gpEASBState->pImageBuffer, 0, 0);
        memcpy(gpEASBState->pImageBuffer->aColorTable, gpEASBState->pImage->aColorTable,
               sizeof(gpEASBState->pImage->aColorTable));
        memcpy(gpEASBState->pImageBuffer->aData, gpEASBState->pImage->aData,
               sizeof(gpEASBState->pImage->aData));
        gpEASBState->pImageBuffer->bLoaded = 1;
    }
    return EASB_ERROR_NONE;
}

// Adds the time since the last call to the Bio's and this game's play time, as game play or as other time
// (bInGamePlay), and dates this game's record now.
static EASBErrorE EASB_UpdatePlayTime(void) {
    EASBErrorE eError;
    u32 nNow;
    u32 nStamp;
    u32 nElapsed;

    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        nNow = TibExtCurrentTimeGet();
        nStamp = EASB_ClampTime(nNow);
        if (gpEASBState->nLastTime <= nNow) {
            nElapsed = nNow - gpEASBState->nLastTime;
            if (gpEASBState->bInGamePlay) {
                gpEASBState->totals.nGamePlaySeconds = EASB_AddSaturated(
                        gpEASBState->totals.nGamePlaySeconds, nElapsed);
                gpEASBState->product.nGamePlaySeconds = EASB_AddSaturated(
                        gpEASBState->product.nGamePlaySeconds, nElapsed);
            } else {
                gpEASBState->totals.nOtherSeconds = EASB_AddSaturated(gpEASBState->totals.nOtherSeconds,
                        nElapsed);
                gpEASBState->product.nOtherSeconds = EASB_AddSaturated(gpEASBState->product.nOtherSeconds,
                        nElapsed);
            }
            gpEASBState->nLastTime = nNow;
        }
        gpEASBState->product.nTime = nStamp;
        return eError;
    }
}

// Finds a product record: one of the games in the loaded Bio (0 to EASB_MAX_PRODUCTS - 1) or
// EASB_PRODUCT_OURS. This game's slot in the Bio gives its live record.
static EASBErrorE EASB_FindProduct(u8 nProduct, EASBProduct** ppProduct) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    *ppProduct = NULL;
    if (nProduct == EASB_PRODUCT_NONE) {
        eError = EASB_ERROR_PRODUCT_NOT_LOADED;
    } else if (nProduct == EASB_PRODUCT_OURS) {
        *ppProduct = &gpEASBState->product;
    } else if (gpEASBState->pProductBuffer == NULL) {
        eError = EASB_ERROR_PRODUCT_NOT_LOADED;
    } else if (nProduct >= EASB_MAX_PRODUCTS) {
        eError = EASB_ERROR_PRODUCT_NOT_LOADED;
    } else if (gpEASBState->nProductSlot == EASB_PRODUCT_NONE) {
        eError = EASB_ERROR_PRODUCT_NOT_LOADED;
    } else if (EASB_CheckProduct(&gpEASBState->pProductBuffer[nProduct]) != EASB_ERROR_NONE) {
        eError = EASB_ERROR_INVALID_PRODUCT;
    } else if (gpEASBState->nProductSlot == nProduct) {
        *ppProduct = &gpEASBState->product;
    } else {
        *ppProduct = &gpEASBState->pProductBuffer[nProduct];
    }
    return eError;
}

// Starts the library: checks the game's parameters, starts the storage code and sets up this
// game's own record, with nothing played.
EASBErrorE EASB_Init(EASBInitParams_t* pParams) {
    EASBErrorE eError;
    u32 nNow;
    u8 i;

    if (gpEASBState != NULL) return EASB_ERROR_INITIALIZED;
    eError = EASB_CheckInitParams(pParams);
    if (eError != EASB_ERROR_NONE) return eError;
    nNow = TibExtCurrentTimeGet();
    eError = EASB_StorageInit(pParams->uHeapID, pParams->pCallbacks);
    if (eError != EASB_ERROR_NONE) return eError;
    gpEASBState = TibExtMemAlloc(pParams->uHeapID, sizeof(EASBState), 4);
    if (gpEASBState == NULL) {
        eError = EASB_ERROR_OUT_OF_MEMORY;
    }
    if (eError == EASB_ERROR_NONE) {
        memset(gpEASBState, 0, sizeof(EASBState));
        gpEASBState->uHeapID = pParams->uHeapID;
        EASB_CopyString(gpEASBState->szProductName, pParams->szProductName,
                        sizeof(gpEASBState->szProductName));
        EASB_CopyWideString(gpEASBState->szGamesPlayedType, pParams->szGamesPlayedType,
                            EASB_GAMES_PLAYED_TYPE_SIZE);
        gpEASBState->uGamesPlayedTypeLanguage = pParams->uGamesPlayedTypeLanguage;
        EASB_SanitizeString(gpEASBState->szProductName);
        EASB_SanitizeWideString(gpEASBState->szGamesPlayedType, gpEASBState->uGamesPlayedTypeLanguage);
        gpEASBState->product.bValid = 0;
        gpEASBState->nProductSlot = EASB_PRODUCT_NONE;
        for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
            gpEASBState->product.aAccomplishments[i].nImportance = 0;
            gpEASBState->product.aAccomplishments[i].bValid = 0;
            memset(gpEASBState->product.aAccomplishments[i].szName, 0,
                   sizeof(gpEASBState->product.aAccomplishments[i].szName));
        }
        gpEASBState->nLastTime = nNow;
        gpEASBState->bInGamePlay = 0;
        EASB_InitProduct(&gpEASBState->product, 1, gpEASBState->szProductName, gpEASBState->szGamesPlayedType,
                         gpEASBState->uGamesPlayedTypeLanguage);
        EASB_InitTotals(&gpEASBState->totals, &gpEASBState->product);
    }
    if (eError != EASB_ERROR_NONE) {
        EASB_StorageShutdown();
    }
    return eError;
}

// Starts opening the Bio file. This and the file calls below only start the operation:
// EASB_UpdateOperation runs it.
EASBErrorE EASB_OpenFile(void) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_NO_FILE);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        eError = EASB_UpdatePlayTime();
        if (eError == EASB_ERROR_NONE) {
            eError = EASB_StartOpen(&gpEASBState->totals, &gpEASBState->product, gpEASBState->szProductName);
        }
        return eError;
    }
}

EASBErrorE EASB_CloseFile(void) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_FILE);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        return EASB_StartClose();
    }
}

// Makes a new Bio file with this game's record in it. pIcon is the save's comment and icon block; pImage
// must be NULL, as pictures are not supported.
EASBErrorE EASB_CreateFile(void* pIcon, EASBImage_t* pImage) {
    EASBErrorE eError;

    if (pIcon == NULL) return EASB_ERROR_NULL_PARAMETERS;
    if (pImage != NULL) return EASB_ERROR_IMAGE_NOT_SUPPORTED;
    eError = EASB_CheckState(EASB_NEED_NO_FILE);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_CheckIcon(pIcon, gpEASBState->uHeapID);
    if (eError != EASB_ERROR_NONE) return eError;
    gpEASBState->pImage = pImage;
    eError = EASB_UpdatePlayTime();
    if (eError == EASB_ERROR_NONE) {
        eError = EASB_StartCreate(&gpEASBState->totals, &gpEASBState->product, SFIO_DEVICE_INVALID,
                                  pIcon, pImage);
    }
    return eError;
}

EASBErrorE EASB_DeleteFile(void) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_NO_FILE);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        eError = EASB_StartDelete();
        return eError;
    }
}

// Loads every game's record into the product buffer, which EASB_UnloadProducts frees.
EASBErrorE EASB_LoadProducts(void) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_FILE);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        eError = EASB_AllocProductBuffer();
        if (eError == EASB_ERROR_NONE) {
            eError = EASB_StartLoadProducts(gpEASBState->pProductBuffer);
        }
        return eError;
    }
}

EASBErrorE EASB_UnloadProducts(void) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        eError = EASB_FreeProductBuffer();
        return eError;
    }
}

// How this game's place in the Bio file was picked (an EASBSlotKind); EASB_ERROR_NOFILE before that.
EASBErrorE EASB_GetSlotKind(s32* pnSlotKind) {
    EASBErrorE eError;

    if (pnSlotKind == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    return EASB_GetStorageSlotKind(pnSlotKind);
}

// Writes the Bio's totals and this game's record to the open file.
EASBErrorE EASB_SaveFile(EASBImage_t* pImage) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_FILE);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        eError = EASB_UpdatePlayTime();
        if (eError == EASB_ERROR_NONE) {
            eError = EASB_StartSave(&gpEASBState->totals, &gpEASBState->product, pImage);
        }
        return eError;
    }
}

// Pictures are not supported.
EASBErrorE EASB_UnloadImages(void) {
    return EASB_ERROR_IMAGE_NOT_SUPPORTED;
}

// Runs the next step of the storage operation. When a load or a create finishes, the loaded records are
// brought in line with it; when a load of the records fails, the product buffer is freed.
EASBErrorE EASB_UpdateOperation(EASBProcessE* peProcess) {
    s32 nOperation;
    EASBErrorE eError;

    if (peProcess == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_StorageUpdate(peProcess, &nOperation);
    if (*peProcess == EASB_PROCESS_COMPLETE) {
        if (eError == EASB_ERROR_NONE && nOperation == EASB_OPERATION_LOAD_PRODUCTS) {
            EASB_UpdateLoadedProducts();
        }
        if (eError == EASB_ERROR_NONE && nOperation == EASB_OPERATION_LOAD_IMAGES) {
            EASB_UpdateLoadedImages();
        }
        if (eError == EASB_ERROR_NONE && nOperation == EASB_OPERATION_CREATE) {
            EASB_ResetLoadedRecords();
        }
        if (nOperation == EASB_OPERATION_ERROR && EASB_GetFailedOperation() == EASB_OPERATION_LOAD_PRODUCTS) {
            EASB_FreeProductBuffer();
        }
    }
    return eError;
}

// Counts nCount more games played, for this game and in the Bio's totals.
EASBErrorE EASB_AddGamesPlayed(u32 nCount) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        gpEASBState->product.nGamesPlayed = EASB_AddSaturated(gpEASBState->product.nGamesPlayed, nCount);
        gpEASBState->totals.nGamesPlayed = EASB_AddSaturated(gpEASBState->totals.nGamesPlayed, nCount);
        return eError;
    }
}

// Counts nCount more games won, for this game and in the Bio's totals.
EASBErrorE EASB_AddGamesWon(u32 nCount) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        gpEASBState->product.nGamesWon = EASB_AddSaturated(gpEASBState->product.nGamesWon, nCount);
        gpEASBState->totals.nGamesWon = EASB_AddSaturated(gpEASBState->totals.nGamesWon, nCount);
        return eError;
    }
}

// The Bio's level as this game counts it: less the levels above EASB_MAX_JOIN_LEVEL it already had when this
// game joined it.
EASBErrorE EASB_GetGameLevel(u16* pnLevel) {
    EASBProduct* pProduct;
    f32 fProgress;
    u16 nLevel;
    EASBErrorE eError;

    if (pnLevel == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_FindProduct(EASB_PRODUCT_OURS, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        eError = EASB_GetBioLevel(&nLevel, &fProgress);
    }
    if (eError == EASB_ERROR_NONE) {
        eError = EASB_BioLevelToGameLevel(nLevel, pProduct->nStartLevel, pnLevel);
    }
    return eError;
}

// The next level that unlocks something in this game (EASB_SetNextUnlockLevel).
EASBErrorE EASB_GetNextUnlockLevel(u16* pnNextUnlockLevel) {
    EASBProduct* pProduct;
    EASBErrorE eError;
    u16 nNextUnlockLevel;

    if (pnNextUnlockLevel == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_FindProduct(EASB_PRODUCT_OURS, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        nNextUnlockLevel = pProduct->nNextUnlockLevel;
        if (nNextUnlockLevel > EASB_MAX_LEVEL && nNextUnlockLevel != EASB_MAX_LEVEL + 1) {
            return EASB_ERROR_INVALID_LEVEL;
        }
        *pnNextUnlockLevel = nNextUnlockLevel;
    }
    return eError;
}

// Sets the next level that unlocks something in this game. It can only rise, up to EASB_MAX_LEVEL + 1:
// nothing more to unlock.
EASBErrorE EASB_SetNextUnlockLevel(u16 nLevel) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        if (nLevel <= gpEASBState->product.nNextUnlockLevel) {
            eError = EASB_ERROR_INVALID_LEVEL;
        } else if (nLevel > EASB_MAX_LEVEL && nLevel != EASB_MAX_LEVEL + 1) {
            eError = EASB_ERROR_INVALID_LEVEL;
        } else {
            gpEASBState->product.nNextUnlockLevel = nLevel;
        }
        return eError;
    }
}

// Adds an accomplishment to this game's record, in the first free entry. With none free, the five most
// important of the entries and the new one are kept, and the oldest of the rest is dropped.
EASBErrorE EASB_AddAccomplishmentAtTime(const u16* szName, u32 nImportance, u16 uLanguage, u32 nTime) {
    EASBAccomplishment newAccomplishment;
    EASBAccomplishment* apList[EASB_MAX_ACCOMPLISHMENTS + 1];
    EASBAccomplishment* pSlot;
    u32 nNameLength;
    EASBErrorE eError;
    u8 i;

    pSlot = NULL;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    if (nImportance > EASB_MAX_IMPORTANCE || nImportance == 0) return EASB_ERROR_INVALID_ACCOMPLISHMENT;
    if (!EASB_IsLanguageKnown(uLanguage)) return EASB_ERROR_INVALID_LANGUAGE;
    eError = EASB_CheckWideString(szName, EASB_ACCOMPLISHMENT_NAME_SIZE, &nNameLength);
    if (eError != EASB_ERROR_NONE) return eError;
    nTime = EASB_ClampTime(nTime);
    memset(&newAccomplishment, 0, sizeof(newAccomplishment));
    newAccomplishment.nTime = nTime;
    newAccomplishment.nImportance = nImportance;
    newAccomplishment.bValid = 1;
    newAccomplishment.uLanguage = uLanguage;
    EASB_CopyWideString(newAccomplishment.szName, szName, EASB_ACCOMPLISHMENT_NAME_SIZE);
    EASB_SanitizeWideString(newAccomplishment.szName, uLanguage);
    for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
        if (gpEASBState->product.aAccomplishments[i].bValid == 0) {
            pSlot = &gpEASBState->product.aAccomplishments[i];
            break;
        }
    }
    if (pSlot == NULL) {
        for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
            apList[i] = &gpEASBState->product.aAccomplishments[i];
        }
        apList[EASB_MAX_ACCOMPLISHMENTS] = &newAccomplishment;
        EASB_SortAccomplishments(apList, EASB_MAX_ACCOMPLISHMENTS + 1, EASB_SORT_BY_IMPORTANCE);
        EASB_SortAccomplishments(&apList[EASB_NUM_TOP_ACCOMPLISHMENTS],
                                 EASB_MAX_ACCOMPLISHMENTS + 1 - EASB_NUM_TOP_ACCOMPLISHMENTS,
                                 EASB_SORT_BY_TIME);
        pSlot = apList[EASB_MAX_ACCOMPLISHMENTS];
        if (pSlot == &newAccomplishment) {
            pSlot = NULL;
        }
    }
    if (pSlot != NULL) {
        memcpy(pSlot, &newAccomplishment, sizeof(newAccomplishment));
    }
    return eError;
}

// Adds an accomplishment stamped with the current time.
EASBErrorE EASB_AddAccomplishment(const u16* szName, u32 nImportance, u16 uLanguage) {
    return EASB_AddAccomplishmentAtTime(szName, nImportance, uLanguage, TibExtCurrentTimeGet());
}

// Switches whether the time from now on counts as game play, adding up the time so far first.
EASBErrorE EASB_SetInGamePlay(u8 bInGamePlay) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        if (bInGamePlay != gpEASBState->bInGamePlay) {
            eError = EASB_UpdatePlayTime();
            gpEASBState->bInGamePlay = bInGamePlay;
        }
        return eError;
    }
}

// The Bio's game-play time, all games together.
EASBErrorE EASB_GetGamePlaySeconds(u32* pnSeconds) {
    EASBErrorE eResult;
    EASBErrorE eError;

    if (pnSeconds == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eResult = EASB_UpdatePlayTime();
    *pnSeconds = gpEASBState->totals.nGamePlaySeconds;
    return eResult;
}

// The Bio's time outside game play, all games together.
EASBErrorE EASB_GetOtherSeconds(u32* pnSeconds) {
    EASBErrorE eResult;
    EASBErrorE eError;

    if (pnSeconds == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eResult = EASB_UpdatePlayTime();
    *pnSeconds = gpEASBState->totals.nOtherSeconds;
    return eResult;
}

// Counts the valid game records in the loaded Bio.
EASBErrorE EASB_GetNumProducts(u8* pnProducts) {
    EASBErrorE eError;
    u32 i;

    if (pnProducts == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    if (gpEASBState->pProductBuffer == NULL) return EASB_ERROR_PRODUCT_NOT_LOADED;
    *pnProducts = 0;
    for (i = 0; i < EASB_MAX_PRODUCTS; i++) {
        if (EASB_CheckProduct(&gpEASBState->pProductBuffer[i]) == EASB_ERROR_NONE) {
            (*pnProducts)++;
        }
    }
    return eError;
}

// The level and the progress towards the next that the Bio's totals are worth.
EASBErrorE EASB_GetBioLevel(u16* pnLevel, f32* pfProgress) {
    EASBErrorE eError;

    if (pnLevel == NULL || pfProgress == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    *pnLevel = 0;
    *pfProgress = 0.0f;
    eError = EASB_UpdatePlayTime();
    if (eError != EASB_ERROR_NONE) return eError;
    return EASB_CalcBioLevel(&gpEASBState->totals, pnLevel, pfProgress);
}

// Copies a game's name.
EASBErrorE EASB_GetProductName(u8 nProduct, char* szName, u32 nSize) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (szName == NULL) return EASB_ERROR_NULL_PARAMETERS;
    if (nSize < sizeof(pProduct->szName)) return EASB_ERROR_STRING_TOO_SMALL;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_FindProduct(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        if (pProduct == NULL) {
            eError = EASB_ERROR_PRODUCT_NOT_LOADED;
        } else {
            EASB_CopyString(szName, pProduct->szName, nSize);
        }
    }
    return eError;
}

// Copies what a game counts its games in, if its language is one of aLanguages.
EASBErrorE EASB_GetProductGamesPlayedType(u8 nProduct, u16* szGamesPlayedType, u32 nLength,
                                          u16* aLanguages, u8 nLanguages, u16* puLanguage) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (szGamesPlayedType == NULL || aLanguages == NULL || puLanguage == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (nLength < sizeof(pProduct->szGamesPlayedType) / sizeof(u16)) return EASB_ERROR_STRING_TOO_SMALL;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_FindProduct(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        if (pProduct->szGamesPlayedType == NULL) {
            eError = EASB_ERROR_PRODUCT_NOT_LOADED;
        } else if (!EASB_IsLanguageInList(pProduct->uGamesPlayedTypeLanguage, aLanguages, nLanguages)) {
            eError = EASB_ERROR_INVALID_LANGUAGE;
        } else {
            EASB_CopyWideString(szGamesPlayedType, pProduct->szGamesPlayedType, nLength);
            *puLanguage = pProduct->uGamesPlayedTypeLanguage;
        }
    }
    return eError;
}

// When a game's record was last updated.
EASBErrorE EASB_GetProductTime(u8 nProduct, u32* pnTime) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (pnTime == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_FindProduct(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        *pnTime = pProduct->nTime;
    }
    return eError;
}

// The Bio's level at which a game next unlocks something.
EASBErrorE EASB_GetProductNextUnlockLevel(u8 nProduct, u16* pnNextUnlockLevel) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (pnNextUnlockLevel == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_FindProduct(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        eError = EASB_GameLevelToBioLevel(pProduct->nNextUnlockLevel, pProduct->nStartLevel,
                                          pnNextUnlockLevel);
    }
    return eError;
}

// A game's game-play time (this game's is brought up to date first).
EASBErrorE EASB_GetProductGamePlaySeconds(u8 nProduct, u32* pnSeconds) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (pnSeconds == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_FindProduct(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        eError = EASB_UpdatePlayTime();
        *pnSeconds = pProduct->nGamePlaySeconds;
    }
    return eError;
}

// A game's time outside game play (this game's is brought up to date first).
EASBErrorE EASB_GetProductOtherSeconds(u8 nProduct, u32* pnSeconds) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (pnSeconds == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_FindProduct(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        eError = EASB_UpdatePlayTime();
        *pnSeconds = pProduct->nOtherSeconds;
    }
    return eError;
}

// How many games were played in a game.
EASBErrorE EASB_GetProductGamesPlayed(u8 nProduct, u32* pnGamesPlayed) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (pnGamesPlayed == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_FindProduct(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        *pnGamesPlayed = pProduct->nGamesPlayed;
    }
    return eError;
}

// How many games were won in a game.
EASBErrorE EASB_GetProductGamesWon(u8 nProduct, u32* pnGamesWon) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (pnGamesWon == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_FindProduct(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        *pnGamesWon = pProduct->nGamesWon;
    }
    return eError;
}

// Copies one of a game's accomplishments, by its place in the order eSort gives: one of the five most
// important, or of the 27 latest. Its language must be one of aLanguages.
EASBErrorE EASB_GetProductAccomplishment(u8 nProduct, u8 nIndex, EASBSortAccomplishmentE eSort, u16* szName,
                                         u32 nLength, u32* pnTime, u16* aLanguages, u8 nLanguages,
                                         u16* puLanguage) {
    EASBAccomplishment* apList[EASB_MAX_ACCOMPLISHMENTS];
    EASBProduct* pProduct;
    EASBErrorE eError;
    u32 i;

    if (pnTime == NULL || szName == NULL || aLanguages == NULL || puLanguage == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (nIndex >= EASB_MAX_ACCOMPLISHMENTS) return EASB_ERROR_INVALID_ACCOMPLISHMENT;
    if (nLength < EASB_ACCOMPLISHMENT_NAME_SIZE) return EASB_ERROR_STRING_TOO_SMALL;
    if (eSort == EASB_SORT_BY_IMPORTANCE && nIndex >= EASB_NUM_TOP_ACCOMPLISHMENTS) {
        return EASB_ERROR_INVALID_PARAMETERS;
    }
    if (eSort == EASB_SORT_BY_TIME && nIndex >= EASB_NUM_RECENT_ACCOMPLISHMENTS) {
        return EASB_ERROR_INVALID_PARAMETERS;
    }
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_FindProduct(nProduct, &pProduct);
    if (eError != EASB_ERROR_NONE) return eError;
    for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
        apList[i] = &pProduct->aAccomplishments[i];
    }
    EASB_SortAccomplishments(apList, EASB_MAX_ACCOMPLISHMENTS, eSort);
    if (!apList[nIndex]->bValid) {
        eError = EASB_ERROR_INVALID_ACCOMPLISHMENT;
    } else if (apList[nIndex]->nTime > EASB_TIME_LAST || apList[nIndex]->nImportance > EASB_MAX_IMPORTANCE) {
        eError = EASB_ERROR_INVALID_ACCOMPLISHMENT;
    } else if (!EASB_IsLanguageInList(apList[nIndex]->uLanguage, aLanguages, nLanguages)) {
        eError = EASB_ERROR_INVALID_LANGUAGE;
        *pnTime = apList[nIndex]->nTime;
    } else {
        EASB_CopyWideString(szName, apList[nIndex]->szName, nLength);
        *puLanguage = apList[nIndex]->uLanguage;
        *pnTime = apList[nIndex]->nTime;
    }
    return eError;
}

// Counts a game's valid accomplishments, up to as many as EASB_GetProductAccomplishment gives for eSort.
EASBErrorE EASB_GetNumProductAccomplishments(u8 nProduct, EASBSortAccomplishmentE eSort, u8* pnCount) {
    EASBAccomplishment* apList[EASB_MAX_ACCOMPLISHMENTS];
    EASBProduct* pProduct;
    EASBErrorE eError;
    u32 i;
    u8 bGap;

    bGap = 0;
    if (pnCount == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    *pnCount = 0;
    eError = EASB_FindProduct(nProduct, &pProduct);
    if (eError != EASB_ERROR_NONE) return eError;
    for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
        apList[i] = &pProduct->aAccomplishments[i];
    }
    EASB_SortAccomplishments(apList, EASB_MAX_ACCOMPLISHMENTS, eSort);
    for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
        if (EASB_CheckAccomplishment(apList[i]) == EASB_ERROR_NONE) {
            *pnCount = *pnCount + 1;
            if (bGap == 1) {
                eError = EASB_ERROR_UNKNOWN;
            }
        } else {
            bGap = 1;
        }
    }
    if (eSort == EASB_SORT_BY_IMPORTANCE && *pnCount > EASB_NUM_TOP_ACCOMPLISHMENTS) {
        *pnCount = EASB_NUM_TOP_ACCOMPLISHMENTS;
    }
    if (eSort == EASB_SORT_BY_TIME && *pnCount > EASB_NUM_RECENT_ACCOMPLISHMENTS) {
        *pnCount = EASB_NUM_RECENT_ACCOMPLISHMENTS;
    }
    return eError;
}

// Pictures are not supported.
EASBErrorE EASB_GetProductImage(u8 nProduct, EASBImage_t* pImage) {
    return EASB_ERROR_IMAGE_NOT_SUPPORTED;
}

// Splits a number of seconds into days, hours, minutes and seconds.
EASBErrorE EASB_ConvertTimeToDuration(u32 nTotalSeconds, u16* pnDays, u8* pnHours, u8* pnMinutes,
                                      u8* pnSeconds) {
    EASBErrorE eError;

    if (pnDays == NULL || pnHours == NULL || pnMinutes == NULL || pnSeconds == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    return EASB_SecondsToDuration(nTotalSeconds, pnDays, pnHours, pnMinutes, pnSeconds);
}

// Converts a time in seconds since 1970 to a calendar date and time of day.
EASBErrorE EASB_ConvertTimeToDate(u32 nTime, u16* pnYear, u8* pnMonth, u8* pnDay, u8* pnHours,
                                  u8* pnMinutes, u8* pnSeconds) {
    EASBErrorE eError;

    if (pnYear == NULL || pnMonth == NULL || pnDay == NULL || pnHours == NULL || pnMinutes == NULL ||
        pnSeconds == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    return EASB_SecondsToDate(nTime, pnYear, pnMonth, pnDay, pnHours, pnMinutes, pnSeconds);
}
