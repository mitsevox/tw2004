// EASB.c: the public calls of the EA Sports Bio library (the ones EASportsBio.c makes) and their
// helpers. Most first check the library's state (gpEASBState) and the card session
// (EASB_CheckState); file operations go to EASBStorage.c.

#include "core/easb.h"
#include "platform.h"

EASBState* gpEASBState;

// Checks that the library is running with a valid product, and that the Bio file is open or
// closed as the call needs (EASB_NEED_*).
static EASBErrorE EASB_CheckState(s32 nNeed) {
    if (gpEASBState == NULL) return EASB_ERROR_NOT_INITIALIZED;
    if (gpEASBState->product.bValid == 0) return EASB_ERROR_INVALID_PRODUCT;
    if (fn_8012C83C() == 1 && !fn_8012C848()) return EASB_ERROR_UNKNOWN;
    if (nNeed == EASB_NEED_FILE && !fn_8012C83C()) return EASB_ERROR_NOFILE;
    if (nNeed == EASB_NEED_NO_FILE && fn_8012C83C() == 1) return EASB_ERROR_FILE_OPEN;
    return EASB_ERROR_NONE;
}

// Allocates the buffer the Bio's product records are loaded into, every record marked empty.
static EASBErrorE fn_8012CD8C(void) {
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
static EASBErrorE fn_8012CF00(void) {
    if (gpEASBState->pProductBuffer == NULL) return EASB_ERROR_PRODUCT_NOT_LOADED;
    TibExtMemFree(gpEASBState->uHeapID, gpEASBState->pProductBuffer, EASB_PRODUCT_BUFFER_SIZE, 4);
    gpEASBState->pProductBuffer = NULL;
    gpEASBState->nProductSlot = EASB_PRODUCT_NONE;
    return EASB_ERROR_NONE;
}

// Puts this game's record into its slot in the loaded Bio, sorts the records, then finds where
// this game's record ended up.
static EASBErrorE fn_8012CF64(void) {
    EASBErrorE eError;
    u8 nSlot;
    u32 i;

    eError = fn_8012C854(&nSlot);
    if (eError == EASB_ERROR_NONE) {
        if (nSlot == EASB_PRODUCT_NONE) return eError;
        memcpy(&gpEASBState->pProductBuffer[nSlot], &gpEASBState->product, sizeof(EASBProduct));
        fn_80128624(gpEASBState->pProductBuffer, EASB_MAX_PRODUCTS);
        gpEASBState->nProductSlot = EASB_PRODUCT_NONE;
        for (i = 0; i < EASB_MAX_PRODUCTS; i++) {
            if (fn_80128CA0(gpEASBState->pProductBuffer[i].szName, gpEASBState->product.szName, 1) == 0) {
                gpEASBState->nProductSlot = i;
                break;
            }
        }
        return EASB_ERROR_NONE;
    }
    return eError;
}

// Copies this game's picture into the picture slot its record names.
static EASBErrorE fn_8012D030(void) {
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

// After operation 0 (create): the product buffer holds only this game's record, image slot 0 its picture.
static EASBErrorE fn_8012D0D4(void) {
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

// Adds the time since the last call to the play-time counters (the Bio's and this game's) and
// stamps the product record.
static EASBErrorE fn_8012D1A0(void) {
    EASBErrorE eError;
    u32 uNow;
    u32 uStamp;
    u32 uElapsed;

    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        uNow = TibExtCurrentTimeGet();
        uStamp = fn_80128BC4(uNow);
        if (gpEASBState->uLastTime <= uNow) {
            uElapsed = uNow - gpEASBState->uLastTime;
            if (gpEASBState->bInGamePlay) {
                gpEASBState->totals.nGamePlaySeconds = EASB_AddSaturated(
                        gpEASBState->totals.nGamePlaySeconds, uElapsed);
                gpEASBState->product.nGamePlaySeconds = EASB_AddSaturated(
                        gpEASBState->product.nGamePlaySeconds, uElapsed);
            } else {
                gpEASBState->totals.nOtherSeconds = EASB_AddSaturated(gpEASBState->totals.nOtherSeconds,
                        uElapsed);
                gpEASBState->product.nOtherSeconds = EASB_AddSaturated(gpEASBState->product.nOtherSeconds,
                        uElapsed);
            }
            gpEASBState->uLastTime = uNow;
        }
        gpEASBState->product.uTime = uStamp;
        return eError;
    }
}

// Finds a product record: one of the games in the loaded Bio (0 to EASB_MAX_PRODUCTS - 1) or
// EASB_PRODUCT_OURS. This game's slot in the Bio gives its live record.
static EASBErrorE fn_8012D290(u8 nProduct, EASBProduct** ppProduct) {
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
    } else if (fn_80127F88(&gpEASBState->pProductBuffer[nProduct]) != EASB_ERROR_NONE) {
        eError = EASB_ERROR_INVALID_PRODUCT;
    } else if (gpEASBState->nProductSlot == nProduct) {
        *ppProduct = &gpEASBState->product;
    } else {
        *ppProduct = &gpEASBState->pProductBuffer[nProduct];
    }
    return eError;
}

// Starts the library: checks the game's parameters, starts the storage code and sets up this
// game's own record with no accomplishments.
EASBErrorE fn_8012D394(EASBInitParams_t* pParams) {
    EASBErrorE eError;
    u32 uNow;
    u8 i;

    if (gpEASBState != NULL) return EASB_ERROR_INITIALIZED;
    eError = fn_801283B0(pParams);
    if (eError != EASB_ERROR_NONE) return eError;
    uNow = TibExtCurrentTimeGet();
    eError = fn_8012BD0C(pParams->uHeapID, pParams->pCallbacks);
    if (eError != EASB_ERROR_NONE) return eError;
    gpEASBState = TibExtMemAlloc(pParams->uHeapID, sizeof(EASBState), 4);
    if (gpEASBState == NULL) {
        eError = EASB_ERROR_OUT_OF_MEMORY;
    }
    if (eError == EASB_ERROR_NONE) {
        memset(gpEASBState, 0, sizeof(EASBState));
        gpEASBState->uHeapID = pParams->uHeapID;
        fn_80128BF8(gpEASBState->szProductName, pParams->szProductName, sizeof(gpEASBState->szProductName));
        fn_80128C4C(gpEASBState->szGamesPlayedType, pParams->szGamesPlayedType, EASB_GAMES_PLAYED_TYPE_SIZE);
        gpEASBState->uGamesPlayedTypeLanguage = pParams->uGamesPlayedTypeLanguage;
        fn_80128EC0(gpEASBState->szProductName);
        fn_80128F04(gpEASBState->szGamesPlayedType, gpEASBState->uGamesPlayedTypeLanguage);
        gpEASBState->product.bValid = 0;
        gpEASBState->nProductSlot = EASB_PRODUCT_NONE;
        for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
            gpEASBState->product.aAccomplishments[i].nImportance = 0;
            gpEASBState->product.aAccomplishments[i].bValid = 0;
            memset(gpEASBState->product.aAccomplishments[i].szName, 0,
                   sizeof(gpEASBState->product.aAccomplishments[i].szName));
        }
        gpEASBState->uLastTime = uNow;
        gpEASBState->bInGamePlay = 0;
        fn_80128488(&gpEASBState->product, 1, gpEASBState->szProductName, gpEASBState->szGamesPlayedType,
                    gpEASBState->uGamesPlayedTypeLanguage);
        fn_80128528(&gpEASBState->totals, &gpEASBState->product);
    }
    if (eError != EASB_ERROR_NONE) {
        fn_8012BE74();
    }
    return eError;
}

EASBErrorE fn_8012D560(void) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_NO_FILE);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        eError = fn_8012D1A0();
        if (eError == EASB_ERROR_NONE) {
            eError = fn_8012C5F8(&gpEASBState->totals,&gpEASBState->product, gpEASBState->szProductName);
        }
        return eError;
    }
}

EASBErrorE fn_8012D5B0(void) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_FILE);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        return fn_8012C69C();
    }
}

// Creates the Bio file (operation 0) with the save's icon. A picture is not supported here.
EASBErrorE fn_8012D5E4(void* pIcon, EASBImage_t* pImage) {
    EASBErrorE eError;

    if (pIcon == NULL) return EASB_ERROR_NULL_PARAMETERS;
    if (pImage != NULL) return EASB_ERROR_IMAGE_NOT_SUPPORTED;
    eError = EASB_CheckState(EASB_NEED_NO_FILE);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_80128200(pIcon, gpEASBState->uHeapID);
    if (eError != EASB_ERROR_NONE) return eError;
    gpEASBState->pImage = pImage;
    eError = fn_8012D1A0();
    if (eError == EASB_ERROR_NONE) {
        eError = fn_8012C6D4(&gpEASBState->totals, &gpEASBState->product, -1, pIcon, pImage);
    }
    return eError;
}

EASBErrorE fn_8012D694(void) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_NO_FILE);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        eError = fn_8012C73C();
        return eError;
    }
}

EASBErrorE fn_8012D6C8(void) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_FILE);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        eError = fn_8012CD8C();
        if (eError == EASB_ERROR_NONE) {
            eError = fn_8012C774(gpEASBState->pProductBuffer);
        }
        return eError;
    }
}

EASBErrorE fn_8012D710(void) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        eError = fn_8012CF00();
        return eError;
    }
}

EASBErrorE fn_8012D744(u32* pOut) {
    EASBErrorE eError;

    if (pOut == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    return fn_8012C888(pOut);
}

EASBErrorE fn_8012D794(void* pImage) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_FILE);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        eError = fn_8012D1A0();
        if (eError == EASB_ERROR_NONE) {
            eError = fn_8012C7BC(&gpEASBState->totals,&gpEASBState->product, pImage);
        }
        return eError;
    }
}

// Images are not supported.
EASBErrorE fn_8012D7F0(void) {
    return EASB_ERROR_IMAGE_NOT_SUPPORTED;
}

// Runs the next step of the storage operation. When one finishes, the loaded records are brought
// in line with it (operations 8, 9 and 0), and the product buffer is freed after a failed 8.
EASBErrorE fn_8012D7F8(EASBProcessE* peProcess) {
    s32 nOperation;
    EASBErrorE eError;

    if (peProcess == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_8012C388(peProcess, &nOperation);
    if (*peProcess == EASB_PROCESS_COMPLETE) {
        if (eError == EASB_ERROR_NONE && nOperation == 8) {
            fn_8012CF64();
        }
        if (eError == EASB_ERROR_NONE && nOperation == 9) {
            fn_8012D030();
        }
        if (eError == EASB_ERROR_NONE && nOperation == 0) {
            fn_8012D0D4();
        }
        if (nOperation == EASB_OPERATION_ERROR && fn_8012CCC0() == 8) {
            fn_8012CF00();
        }
    }
    return eError;
}

// Adds uCount to this game's counter at 0x58 and the Bio's at 0x5C.
EASBErrorE fn_8012D8C4(u32 uCount) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        gpEASBState->product.nGamesPlayed = EASB_AddSaturated(gpEASBState->product.nGamesPlayed, uCount);
        gpEASBState->totals.nGamesPlayed = EASB_AddSaturated(gpEASBState->totals.nGamesPlayed, uCount);
        return eError;
    }
}

// Adds uCount to this game's counter at 0x5C and the Bio's at 0x60.
EASBErrorE fn_8012D93C(u32 uCount) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        gpEASBState->product.nGamesWon = EASB_AddSaturated(gpEASBState->product.nGamesWon, uCount);
        gpEASBState->totals.nGamesWon = EASB_AddSaturated(gpEASBState->totals.nGamesWon, uCount);
        return eError;
    }
}

// The level the Bio's totals are worth for this game.
EASBErrorE fn_8012D9B4(u16* puLevel) {
    EASBProduct* pProduct;
    f32 fProgress;
    u16 uLevel;
    EASBErrorE eError;

    if (puLevel == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_8012D290(EASB_PRODUCT_OURS, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        eError = fn_8012DF4C(&uLevel, &fProgress);
    }
    if (eError == EASB_ERROR_NONE) {
        eError = fn_801291A8(uLevel, pProduct->nStartLevel, puLevel);
    }
    return eError;
}

// This game's own level (the one fn_8012DAB8 raises).
EASBErrorE fn_8012DA38(u16* puNextLevel) {
    EASBProduct* pProduct;
    EASBErrorE eError;
    u16 uLevel;

    if (puNextLevel == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_8012D290(EASB_PRODUCT_OURS, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        uLevel = pProduct->nNextLevel;
        if (uLevel > EASB_MAX_LEVEL && uLevel != EASB_MAX_LEVEL + 1) return EASB_ERROR_INVALID_LEVEL;
        *puNextLevel = uLevel;
    }
    return eError;
}

// Raises this game's level; it may never go down or past EASB_MAX_LEVEL (+1).
EASBErrorE fn_8012DAB8(u16 uLevel) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        if (uLevel <= gpEASBState->product.nNextLevel) {
            eError = EASB_ERROR_INVALID_LEVEL;
        } else if (uLevel > EASB_MAX_LEVEL && uLevel != EASB_MAX_LEVEL + 1) {
            eError = EASB_ERROR_INVALID_LEVEL;
        } else {
            gpEASBState->product.nNextLevel = uLevel;
        }
        return eError;
    }
}

// Adds an accomplishment to this game's record, in the first free entry. With none free, the
// entries and the new one are sorted (by nImportance, then all but the first five by time) and the one
// that comes last is replaced, unless that is the new one.
EASBErrorE fn_8012DB30(const u16* szName, u32 uValue, u16 uLanguage, u32 uTime) {
    EASBAccomplishment newAccomplishment;
    EASBAccomplishment* apList[EASB_MAX_ACCOMPLISHMENTS + 1];
    EASBAccomplishment* pSlot;
    u32 uLength;
    EASBErrorE eError;
    u8 i;

    pSlot = NULL;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    if (uValue > 250 || uValue == 0) return EASB_ERROR_INVALID_ACCOMPLISHMENT;
    if (!fn_801280F8(uLanguage)) return EASB_ERROR_INVALID_LANGUAGE;
    eError = fn_8012835C(szName, EASB_ACCOMPLISHMENT_NAME_SIZE, &uLength);
    if (eError != EASB_ERROR_NONE) return eError;
    uTime = fn_80128BC4(uTime);
    memset(&newAccomplishment, 0, sizeof(newAccomplishment));
    newAccomplishment.uTime = uTime;
    newAccomplishment.nImportance = uValue;
    newAccomplishment.bValid = 1;
    newAccomplishment.uLanguage = uLanguage;
    fn_80128C4C(newAccomplishment.szName, szName, EASB_ACCOMPLISHMENT_NAME_SIZE);
    fn_80128F04(newAccomplishment.szName, uLanguage);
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
        fn_8012872C(apList, EASB_MAX_ACCOMPLISHMENTS + 1, 0);
        fn_8012872C(&apList[5], EASB_MAX_ACCOMPLISHMENTS + 1 - 5, 1);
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
EASBErrorE fn_8012DD24(u16* szName, u32 uValue, u16 uLanguage) {
    return fn_8012DB30(szName, uValue, uLanguage, TibExtCurrentTimeGet());
}

// Switches which play-time counter runs, adding up the time so far first.
EASBErrorE fn_8012DD7C(u8 bFlag) {
    EASBErrorE eError;

    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) {
        return eError;
    } else {
        if (bFlag != gpEASBState->bInGamePlay) {
            eError = fn_8012D1A0();
            gpEASBState->bInGamePlay = bFlag;
        }
        return eError;
    }
}

EASBErrorE fn_8012DDE0(u32* pOut) {
    EASBErrorE eResult;
    EASBErrorE eError;

    if (pOut == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eResult = fn_8012D1A0();
    *pOut = gpEASBState->totals.nGamePlaySeconds;
    return eResult;
}

EASBErrorE fn_8012DE38(u32* pOut) {
    EASBErrorE eResult;
    EASBErrorE eError;

    if (pOut == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eResult = fn_8012D1A0();
    *pOut = gpEASBState->totals.nOtherSeconds;
    return eResult;
}

// Counts the valid game records in the loaded Bio.
EASBErrorE fn_8012DE90(u8* pnProducts) {
    EASBErrorE eError;
    u32 i;

    if (pnProducts == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    if (gpEASBState->pProductBuffer == NULL) return EASB_ERROR_PRODUCT_NOT_LOADED;
    *pnProducts = 0;
    for (i = 0; i < EASB_MAX_PRODUCTS; i++) {
        if (fn_80127F88(&gpEASBState->pProductBuffer[i]) == EASB_ERROR_NONE) {
            (*pnProducts)++;
        }
    }
    return eError;
}

// The level and the progress towards the next that the Bio's totals are worth.
EASBErrorE fn_8012DF4C(u16* puLevel, f32* pfProgress) {
    EASBErrorE eError;

    if (puLevel == NULL || pfProgress == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    *puLevel = 0;
    *pfProgress = 0.0f;
    eError = fn_8012D1A0();
    if (eError != EASB_ERROR_NONE) return eError;
    return fn_80128FD4(&gpEASBState->totals,puLevel, pfProgress);
}

// Copies a game's name.
EASBErrorE fn_8012DFDC(u8 nProduct, char* szName, u32 uSize) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (szName == NULL) return EASB_ERROR_NULL_PARAMETERS;
    if (uSize < sizeof(pProduct->szName)) return EASB_ERROR_STRING_TOO_SMALL;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_8012D290(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        if (pProduct == NULL) {
            eError = EASB_ERROR_PRODUCT_NOT_LOADED;
        } else {
            fn_80128BF8(szName, pProduct->szName, uSize);
        }
    }
    return eError;
}

// Copies what a game counts its games in, if its language is one of aLanguages.
EASBErrorE fn_8012E084(u8 nProduct, u16* szGamesPlayedType, u32 uLength, u16* aLanguages, u8 nLanguages,
                       u16* puLanguage) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (szGamesPlayedType == NULL || aLanguages == NULL || puLanguage == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (uLength < sizeof(pProduct->szGamesPlayedType) / sizeof(u16)) return EASB_ERROR_STRING_TOO_SMALL;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_8012D290(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        if (pProduct->szGamesPlayedType == NULL) {
            eError = EASB_ERROR_PRODUCT_NOT_LOADED;
        } else if (!fn_801281B4(pProduct->uGamesPlayedTypeLanguage, aLanguages, nLanguages)) {
            eError = EASB_ERROR_INVALID_LANGUAGE;
        } else {
            fn_80128C4C(szGamesPlayedType, pProduct->szGamesPlayedType, uLength);
            *puLanguage = pProduct->uGamesPlayedTypeLanguage;
        }
    }
    return eError;
}

// A game's last update time.
EASBErrorE fn_8012E16C(u8 nProduct, u32* puTime) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (puTime == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_8012D290(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        *puTime = pProduct->uTime;
    }
    return eError;
}

// A game's level.
EASBErrorE fn_8012E1E0(u8 nProduct, u16* puLevel) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (puLevel == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_8012D290(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        eError = fn_80129218(pProduct->nNextLevel, pProduct->nStartLevel, puLevel);
    }
    return eError;
}

// A game's play time while bInGamePlay is set (the tick first brings this game's own up to date).
EASBErrorE fn_8012E25C(u8 nProduct, u32* pOut) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (pOut == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_8012D290(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        eError = fn_8012D1A0();
        *pOut = pProduct->nGamePlaySeconds;
    }
    return eError;
}

// A game's play time while bInGamePlay is clear (the tick first brings this game's own up to date).
EASBErrorE fn_8012E2D4(u8 nProduct, u32* pOut) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (pOut == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_8012D290(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        eError = fn_8012D1A0();
        *pOut = pProduct->nOtherSeconds;
    }
    return eError;
}

// A game's counter at 0x58 (fn_8012D8C4).
EASBErrorE fn_8012E34C(u8 nProduct, u32* pOut) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (pOut == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_8012D290(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        *pOut = pProduct->nGamesPlayed;
    }
    return eError;
}

// A game's counter at 0x5C (fn_8012D93C).
EASBErrorE fn_8012E3C0(u8 nProduct, u32* pOut) {
    EASBProduct* pProduct;
    EASBErrorE eError;

    if (pOut == NULL) return EASB_ERROR_NULL_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_8012D290(nProduct, &pProduct);
    if (eError == EASB_ERROR_NONE) {
        *pOut = pProduct->nGamesWon;
    }
    return eError;
}

// Copies one of a game's accomplishments, by its place in the order nSort gives (0: the first
// five, 1: the first 27).
EASBErrorE fn_8012E434(u8 nProduct, u8 nIndex, s32 nSort, u16* szName, u32 uLength, u32* puTime,
                       u16* aLanguages, u8 nLanguages, u16* puLanguage) {
    EASBAccomplishment* apList[EASB_MAX_ACCOMPLISHMENTS];
    EASBProduct* pProduct;
    EASBErrorE eError;
    u32 i;

    if (puTime == NULL || szName == NULL || aLanguages == NULL || puLanguage == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (nIndex >= EASB_MAX_ACCOMPLISHMENTS) return EASB_ERROR_INVALID_ACCOMPLISHMENT;
    if (uLength < EASB_ACCOMPLISHMENT_NAME_SIZE) return EASB_ERROR_STRING_TOO_SMALL;
    if (nSort == 0 && nIndex >= 5) return EASB_ERROR_INVALID_PARAMETERS;
    if (nSort == 1 && nIndex >= 27) return EASB_ERROR_INVALID_PARAMETERS;
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = fn_8012D290(nProduct, &pProduct);
    if (eError != EASB_ERROR_NONE) return eError;
    for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
        apList[i] = &pProduct->aAccomplishments[i];
    }
    fn_8012872C(apList, EASB_MAX_ACCOMPLISHMENTS, nSort);
    if (!apList[nIndex]->bValid) {
        eError = EASB_ERROR_INVALID_ACCOMPLISHMENT;
    } else if (apList[nIndex]->uTime > EASB_TIME_LAST || apList[nIndex]->nImportance > 250) {
        eError = EASB_ERROR_INVALID_ACCOMPLISHMENT;
    } else if (!fn_801281B4(apList[nIndex]->uLanguage, aLanguages, nLanguages)) {
        eError = EASB_ERROR_INVALID_LANGUAGE;
        *puTime = apList[nIndex]->uTime;
    } else {
        fn_80128C4C(szName, apList[nIndex]->szName, uLength);
        *puLanguage = apList[nIndex]->uLanguage;
        *puTime = apList[nIndex]->uTime;
    }
    return eError;
}

// Counts a game's valid accomplishments, up to what fn_8012E434 shows for nSort. A valid one
// after an invalid one in the sorted list gives EASB_ERROR_UNKNOWN.
EASBErrorE fn_8012E670(u8 nProduct, s32 nSort, u8* pnCount) {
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
    eError = fn_8012D290(nProduct, &pProduct);
    if (eError != EASB_ERROR_NONE) return eError;
    for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
        apList[i] = &pProduct->aAccomplishments[i];
    }
    fn_8012872C(apList, EASB_MAX_ACCOMPLISHMENTS, nSort);
    for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
        if (fn_80128054(apList[i]) == EASB_ERROR_NONE) {
            *pnCount = *pnCount + 1;
            if (bGap == 1) {
                eError = EASB_ERROR_UNKNOWN;
            }
        } else {
            bGap = 1;
        }
    }
    if (nSort == 0 && *pnCount > 5) {
        *pnCount = 5;
    }
    if (nSort == 1 && *pnCount > 27) {
        *pnCount = 27;
    }
    return eError;
}

// Images are not supported.
EASBErrorE fn_8012E818(u8 n, void* pImage) {
    return EASB_ERROR_IMAGE_NOT_SUPPORTED;
}

// Splits a number of seconds into days, hours, minutes and seconds.
EASBErrorE fn_8012E820(u32 uTime, u16* pnDays, u8* pnHours, u8* pnMinutes, u8* pnSeconds) {
    EASBErrorE eError;

    if (pnDays == NULL || pnHours == NULL || pnMinutes == NULL || pnSeconds == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    return fn_8012881C(uTime, pnDays, pnHours, pnMinutes, pnSeconds);
}

// Converts a time in seconds since 1970 to a calendar date and time of day.
EASBErrorE fn_8012E8A8(u32 uTime, u16* pnYear, u8* pnMonth, u8* pnDay, u8* pnHours, u8* pnMinutes,
                       u8* pnSeconds) {
    EASBErrorE eError;

    if (pnYear == NULL || pnMonth == NULL || pnDay == NULL || pnHours == NULL || pnMinutes == NULL ||
        pnSeconds == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    eError = EASB_CheckState(EASB_NEED_ANY);
    if (eError != EASB_ERROR_NONE) return eError;
    return fn_801288DC(uTime, pnYear, pnMonth, pnDay, pnHours, pnMinutes, pnSeconds);
}
