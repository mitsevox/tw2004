// EASportsBio.c: the game's side of the EA Sports Bio, EA's cross-game player profile. It starts the
// library with this game's name, turns the memory-card screens' requests into library calls (EASB.c),
// and reports level-ups and accomplishments to the front end. Its state is the manager gpEASBioMgr.

#include "engine.h"
#include "core/memcard.h"
#include "core/easb.h"
#include "frontend/fe.h"

static s32 EASBio_ConvertError(EASBErrorE eError);
static s32 EASBio_WaitForAsyncProcessToComplete(void);
static s32 EASBio_RequestProducts_Empty(u8 nProduct);
static u8 EASBio_UpdateNextUnlockLevel(void);
static void EASBio_LoadEASIfromStream(TStreamData* pStreamData);

// This game's name and its "games played" label (16-bit characters) for the Bio library.
char gszEASBioProductName[28] = "Tiger Woods PGA TOUR\xAE 2004";
u16 gszEASBioGamesPlayedType[14] = {'R', 'o', 'u', 'n', 'd', 's', ' ', 'P', 'l', 'a', 'y', 'e', 'd', 0};

// The memory-card screens' error code for each EASBErrorE.
s32 EASB_gErrorMap[EASB_ERROR_UNKNOWN + 1] = {
    0,                      // EASB_ERROR_NONE
    MC_ERR_NOFILE,          // EASB_ERROR_NOFILE
    MC_ERR_NOCARD,          // EASB_ERROR_NODEVICE
    MC_ERR_BADDATA,         // EASB_ERROR_NULL_PARAMETERS
    MC_ERR_BADDATA,         // EASB_ERROR_INVALID_PARAMETERS
    MC_ERR_BADDATA,         // EASB_ERROR_CALLBACK_NOT_SET
    MC_ERR_BADDATA,         // EASB_ERROR_STRING_TOO_LARGE
    MC_ERR_BADDATA,         // EASB_ERROR_STRING_TOO_SMALL
    MC_ERR_BADDATA,         // EASB_ERROR_OUT_OF_MEMORY
    MC_ERR_INSSPACE,        // EASB_ERROR_NOT_ENOUGH_SPACE
    MC_ERR_BADDATA,         // EASB_ERROR_HEADER_NOT_LOADED
    MC_ERR_BADDATA,         // EASB_ERROR_PRODUCT_NOT_LOADED
    MC_ERR_BADDATA,         // EASB_ERROR_PRODUCT_ALREADY_LOADED
    MC_ERR_BADDATA,         // EASB_ERROR_IMAGE_NOT_LOADED
    MC_ERR_BADDATA,         // EASB_ERROR_IMAGE_ALREADY_LOADED
    MC_ERR_BADDATA,         // EASB_ERROR_INITIALIZED
    MC_ERR_BADDATA,         // EASB_ERROR_NOT_INITIALIZED
    MC_ERR_CANNOTREOPEN,    // EASB_ERROR_CANNOT_REOPEN
    MC_ERR_WRONGFILE,       // EASB_ERROR_WRONG_FILE
    MC_ERR_BADDATA,         // EASB_ERROR_FILE_OPEN
    MC_ERR_BADDATA,         // EASB_ERROR_FILE_EXISTS
    MC_ERR_BADDATA,         // EASB_ERROR_FILE_CORRUPT
    MC_ERR_BADDATA,         // EASB_ERROR_SECTION_CORRUPT
    MC_ERR_BADDATA,         // EASB_ERROR_INVALID_LEVEL
    MC_ERR_BADDATA,         // EASB_ERROR_INVALID_HEADER
    MC_ERR_BADDATA,         // EASB_ERROR_INVALID_PRODUCT
    MC_ERR_BADDATA,         // EASB_ERROR_INVALID_ACCOMPLISHMENT
    MC_ERR_BADDATA,         // EASB_ERROR_INVALID_LANGUAGE
    MC_ERR_BADDATA,         // EASB_ERROR_INVALID_ICON
    MC_ERR_BADDATA,         // EASB_ERROR_INVALID_IMAGE
    MC_ERR_BADDATA,         // EASB_ERROR_PROCESS_IN_PROGRESS
    MC_ERR_BADDATA,         // EASB_ERROR_NO_PROCESS_IN_PROGRESS
    MC_ERR_BADDATA,         // EASB_ERROR_IMAGE_NOT_SUPPORTED
    MC_ERR_BADDATA,         // EASB_ERROR_INTERNAL
    MC_ERR_BADDATA,         // EASB_ERROR_UNKNOWN
};

EASBInitParams_t gEASBioInitParams;
EASBio_MgrT gEASBioMgr;
u8 gbEASBioSendProducts;
u8 gbEASBioSendAccomplishments;
s32 gEASBioFirstProduct;
s32 gEASBioFirstAccomplishment;
s32 gEASBioSelectedProduct;
s32 gEASBioUnreadListArg;
u8 gbEASBioSendSummary;
u8 gbEASBioSendProductDetails;
u8 gbEASBioSortByImportance;

EASBio_MgrT* gpEASBioMgr = &gEASBioMgr;
s32 gEASBioSummaryCountdown = EASBIO_SEND_DELAY;
s32 gEASBioProductDetailsCountdown = EASBIO_SEND_DELAY;
char gszEASBioEmptyLine[4] = "";

// Starts the Bio library once, under this game's name, with the memory-card callbacks of
// SharedFileIOCallbacks.c.
void EASBio_InitOnce(void) {
    gEASBioInitParams.szProductName = gszEASBioProductName;
    gEASBioInitParams.szGamesPlayedType = gszEASBioGamesPlayedType;
    gEASBioInitParams.pCallbacks = SFIO_spGetCallbacks();
    gEASBioInitParams.uHeapID = 0;
    gEASBioInitParams.uGamesPlayedTypeLanguage = 'en';
    Circular_SetCurrentMemType(MEMTYPE_SYSTEM);
    EASB_Init(&gEASBioInitParams);
    Circular_SetCurrentMemType(MEMTYPE_LOW);
    gpEASBioMgr->bNewAccomplishment = 0;
    gpEASBioMgr->bBioLoaded = 0;
    EASB_SetNextUnlockLevel(2);
    EASBio_SetCurrentRewardMessage(EASBio_eReward_None);
}

// Has the stream loader hand the 'EASI' object, the Bio file's icon, to this file's handler.
void EASBio_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('EASI', EASBio_LoadEASIfromStream);
}

// Stops the stream loader handing 'EASI' objects to this file's handler.
void EASBio_UnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('EASI');
}

// The memory-card screens' error code for a library error.
static s32 EASBio_ConvertError(EASBErrorE eError) {
    return EASB_gErrorMap[eError];
}

// Runs the library's memory-card operation step by step until it is complete.
static s32 EASBio_WaitForAsyncProcessToComplete(void) {
    EASBProcessE eProcess;
    EASBErrorE eError;

    eProcess = EASB_PROCESS_NONE;
    while (eProcess != EASB_PROCESS_COMPLETE) {
        eError = EASB_UpdateOperation(&eProcess);
        if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
        if (eProcess == EASB_PROCESS_NONE) return 0;
    }
    return 0;
}

// The 'EASI' object has been streamed in: copies the save's comment and icon block to the manager's
// buffer, for EASBio_MCCreateFile.
static void EASBio_LoadEASIfromStream(TStreamData* pStreamData) {
    Mem_cpy(gpEASBioMgr->pIcon, pStreamData->pData, pStreamData->uSize);
    Circular_MemFreeFunc(pStreamData);
}

// Sets up the manager for the front end: no pictures yet, room for the icon, nothing pending.
void EASBio_InitFE(void) {
    gpEASBioMgr->pCurrentGameImage = NULL;
    gpEASBioMgr->pOurGameImage = NULL;
    gpEASBioMgr->pIcon = Circular_MemAllocFunc(EASB_ICON_SIZE, MEMTYPE_LOW, 32, "EASportsBio.c", 454);
    gbEASBioSendProducts = 0;
    gbEASBioSendAccomplishments = 0;
    gEASBioFirstProduct = 0;
    gEASBioFirstAccomplishment = 0;
    gEASBioSelectedProduct = 0;
    gEASBioUnreadListArg = 0;
    gbEASBioSendSummary = 0;
    gbEASBioSendProductDetails = 0;
    gbEASBioSortByImportance = 1;
    EASBio_SetGamePlayState(0);
}

// How far the Bio has got towards its next level, as a percentage.
f32 EASBio_GetLevelProgress(void) {
    u16 nLevel;
    f32 fProgress;

    EASB_GetBioLevel(&nLevel, &fProgress);
    return 100.0f * fProgress;
}

// Sends the Bio screens what they asked for with EASBio_RequestProducts and the calls after it: the list
// of games, the picked game's accomplishments, and, every 16 frames, the Bio's summary and the picked
// game's details.
void EASBio_UpdateFE(void) {
    u16 szWideName[EASB_ACCOMPLISHMENT_NAME_SIZE];
    char szName[EASB_PRODUCT_NAME_SIZE];
    char szAccomplishment[0x40];
    u16 szGamesPlayedType[EASB_GAMES_PLAYED_TYPE_SIZE];
    char szGamesPlayed[0x40];
    s32 nPlayed;
    u32 nDays;
    u32 nTimeOfDay;
    s32 nWon;
    u32 nOtherSeconds;
    u32 nGamePlaySeconds;
    u32 nDate;
    f32 fProgress;
    u16 nNextLevel;
    u16 nYear;
    u16 nBioLevel;
    u16 uWantedLanguage;    // the languages asked for: a list of one
    u16 uLanguage;
    u16 nUnlockLevel;
    u8 nHours;
    u8 nMinutes;
    u8 nSeconds;
    u8 nMonth;
    u8 nDay;
    u8 nProducts;
    u8 nCount;
    s32 i;
    s32 nRow;
    s32 nPercent;
    s32 bLevelReached;
    EASBSortAccomplishmentE eSort;

    uWantedLanguage = 'en';
    uLanguage = 'en';
    if (gbEASBioSendProducts) {
        EASB_GetNumProducts(&nProducts);
        FE_SendHintInt(EASBIO_HINT_NUM_PRODUCTS, nProducts);
        EASB_GetBioLevel(&nBioLevel, &fProgress);
        for (i = gEASBioFirstProduct, nRow = 0; i < nProducts; nRow++, i++) {
            EASB_GetProductNextUnlockLevel(i, &nUnlockLevel);
            // Whether the Bio is at the level that next unlocks something in that game.
            bLevelReached = nBioLevel >= nUnlockLevel;
            EASB_GetProductName(i, szName, sizeof(szName));
            FE_SendHintIntStringInt(EASBIO_HINT_PRODUCT, nRow, szName, bLevelReached);
        }
        for (i = nProducts; i < EASBIO_NUM_PRODUCT_ROWS; i++) {
            FE_SendHintIntStringInt(EASBIO_HINT_PRODUCT, i, gszEASBioEmptyLine, 0);
        }
        gbEASBioSendProducts = 0;
    }
    if (gbEASBioSendAccomplishments) {
        nCount = 0;
        eSort = gbEASBioSortByImportance == 0;     // EASB_SORT_BY_TIME unless by importance
        EASB_GetNumProductAccomplishments(gEASBioSelectedProduct, eSort, &nCount);
        FE_SendHintInt(EASBIO_HINT_NUM_ACCOMPLISHMENTS, nCount);
        for (i = gEASBioFirstAccomplishment, nRow = 0; i < nCount; i++) {
            if (EASB_GetProductAccomplishment(gEASBioSelectedProduct, i, eSort, szWideName,
                                              EASB_ACCOMPLISHMENT_NAME_SIZE, &nDate, &uWantedLanguage, 1,
                                              &uLanguage) == EASB_ERROR_NONE) {
                MC_ConvertWideCharToChar(szWideName, szAccomplishment, sizeof(szAccomplishment) - 1);
                FE_SendHintIntString(EASBIO_HINT_ACCOMPLISHMENT, nRow, szAccomplishment);
                nRow++;
            }
        }
        for (; nRow < EASBIO_NUM_ACCOMPLISHMENT_ROWS; nRow++) {
            FE_SendHintIntString(EASBIO_HINT_ACCOMPLISHMENT, nRow, gszEASBioEmptyLine);
        }
        gbEASBioSendAccomplishments = 0;
    }
    if (gbEASBioSendSummary && gEASBioSummaryCountdown-- <= 0) {
        nPlayed = 0;
        nDays = 0;
        nHours = 0;
        nMinutes = 0;
        nSeconds = 0;
        nBioLevel = 0;
        fProgress = 0.0f;
        EASB_GetBioLevel(&nBioLevel, &fProgress);
        EASB_GetGamePlaySeconds(&nGamePlaySeconds);
        EASB_GetOtherSeconds(&nOtherSeconds);
        EASB_ConvertTimeToDuration(nGamePlaySeconds + nOtherSeconds, (u16*)&nDays, &nHours, &nMinutes,
                                   &nSeconds);
        EASB_GetNumProducts(&nProducts);
        FE_SendHint7Args(EASBIO_HINT_SUMMARY, nBioLevel, nProducts, nDays, nHours, nMinutes, nSeconds,
                         nBioLevel);
        gEASBioSummaryCountdown = EASBIO_SEND_DELAY;
    }
    if (gbEASBioSendProductDetails && gEASBioProductDetailsCountdown-- <= 0) {
        nDays = 0;
        nHours = 0;
        nMinutes = 0;
        nSeconds = 0;
        nWon = 0;
        nPlayed = 0;
        nMonth = 0;
        nDay = 0;
        nYear = 0;
        nTimeOfDay = 0;
        fProgress = 0.0f;
        EASB_GetProductName(gEASBioSelectedProduct, szName, sizeof(szName));
        FE_SendHintString(szName, EASBIO_HINT_PRODUCT_NAME);
        EASB_GetProductGamePlaySeconds(gEASBioSelectedProduct, &nGamePlaySeconds);
        EASB_GetProductOtherSeconds(gEASBioSelectedProduct, &nOtherSeconds);
        EASB_ConvertTimeToDuration(nGamePlaySeconds + nOtherSeconds, (u16*)&nDays, &nHours, &nMinutes,
                                   &nSeconds);
        EASB_GetProductTime(gEASBioSelectedProduct, &nDate);
        // The time of day is not shown: its three parts go to one word nothing reads.
        EASB_ConvertTimeToDate(nDate, &nYear, &nMonth, &nDay, (u8*)&nTimeOfDay, (u8*)&nTimeOfDay,
                               (u8*)&nTimeOfDay);
        EASB_GetProductGamesPlayed(gEASBioSelectedProduct, (u32*)&nPlayed);
        EASB_GetProductGamesWon(gEASBioSelectedProduct, (u32*)&nWon);
        if (nPlayed == 0) {
            nPercent = 0;
        } else {
            nPercent = 100.0f * nWon / nPlayed;
        }
        EASB_GetProductNextUnlockLevel(gEASBioSelectedProduct, &nNextLevel);
        EASB_GetProductGamesPlayedType(gEASBioSelectedProduct, szGamesPlayedType, EASB_GAMES_PLAYED_TYPE_SIZE,
                                       &uWantedLanguage, 1, &uLanguage);
        MC_ConvertWideCharToChar(szGamesPlayedType, szGamesPlayed, sizeof(szGamesPlayed) - 1);
        FE_SendHintString(szGamesPlayed, EASBIO_HINT_GAMES_PLAYED_TYPE);
        FE_SendHintString(szName, EASBIO_HINT_PRODUCT_NAME);
        FE_SendHint10Args(EASBIO_HINT_PRODUCT_DETAILS, nDays, nHours, nMinutes, nSeconds, nMonth, nDay,
                          nYear, nPlayed, nPercent, nNextLevel);
        gEASBioProductDetailsCountdown = EASBIO_SEND_DELAY;
    }
}

void EASBio_ShutdownFE(void) {
    if (gpEASBioMgr->pCurrentGameImage != NULL) {
        Circular_MemFreeFunc(gpEASBioMgr->pCurrentGameImage);
    }
    if (gpEASBioMgr->pOurGameImage != NULL) {
        Circular_MemFreeFunc(gpEASBioMgr->pOurGameImage);
    }
    if (gpEASBioMgr->pIcon != NULL) {
        Circular_MemFreeFunc(gpEASBioMgr->pIcon);
    }
}

// Whether a Bio file is on the card: TRUE when it opens (it is closed again) or fails to with
// MC_ERR_BADDATA, the code of most library errors.
s32 EASBio_MCFileExists(MC_ArgsNumFilesOnCardT* pArgs) {
    s32 nPort;
    s32 nSlot;
    s32 nError;
    u8 bExists;

    nSlot = pArgs->nSlot;
    nPort = pArgs->nPort;
    nError = EASBio_MCOpenFile(nPort, nSlot);
    if (nError == 0 || nError == MC_ERR_BADDATA) {
        bExists = 1;
    } else {
        bExists = 0;
    }
    if (nError == 0) {
        EASBio_MCCloseFile(nPort, nSlot);
    }
    return bExists;
}

// Opens the Bio file and closes it again: 0, or why it did not open.
s32 EASBio_MCCheckFile(s32 nPort, s32 nSlot) {
    s32 nError;

    nError = EASBio_MCOpenFile(nPort, nSlot);
    if (nError == 0) {
        EASBio_MCCloseFile(nPort, nSlot);
    }
    return nError;
}

// Saves this game's record into the Bio file on the card.
s32 EASBio_MCSaveFile(MC_ArgsSaveT* pArgs) {
    s32 nPort;
    s32 nSlot;
    s32 nError;
    EASBErrorE eError;

    nSlot = pArgs->nSlot;
    nPort = pArgs->nPort;
    nError = EASBio_MCOpenFile(nPort, nSlot);
    if (nError != 0) return nError;
    eError = EASB_SaveFile(gpEASBioMgr->pOurGameImage);
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    nError = EASBio_WaitForAsyncProcessToComplete();
    EASBio_MCCloseFile(nPort, nSlot);
    if (nError != 0) return nError;
    return 0;
}

// Deletes the Bio file from the card. nPort and nSlot, the card the menus picked, are not used here, nor
// by the create, open, close and load calls below.
s32 EASBio_MCDeleteFile(s32 nPort, s32 nSlot) {
    s32 nError;
    EASBErrorE eError;

    eError = EASB_DeleteFile();
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    nError = EASBio_WaitForAsyncProcessToComplete();
    if (nError != 0) return nError;
    gpEASBioMgr->bBioLoaded = 0;
    return 0;
}

// Makes a new Bio file on the card in port 0, holding this game's record.
s32 EASBio_MCCreateFile(s32 nPort, s32 nSlot) {
    s32 nMount;
    s32 nError;
    EASBErrorE eError;

    nMount = MC_MountCard(0, 0);
    MC_UnmountCard(0, 0);
    if (nMount == MC_ERR_IOERROR) return MC_ERR_IOERROR;
    eError = EASB_CreateFile(gpEASBioMgr->pIcon, gpEASBioMgr->pOurGameImage);
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    nError = EASBio_WaitForAsyncProcessToComplete();
    if (nError != 0) return nError;
    return 0;
}

// Opens the Bio file on the card in port 0. The first time since the game started, or since the file was
// deleted, the Bio's level is noted: EASBio_CheckReward reports any rise from it.
s32 EASBio_MCOpenFile(s32 nPort, s32 nSlot) {
    s32 nMount;
    s32 nError;
    EASBErrorE eError;

    nMount = MC_MountCard(0, 0);
    MC_UnmountCard(0, 0);
    if (nMount == MC_ERR_IOERROR) return MC_ERR_IOERROR;
    eError = EASB_OpenFile();
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    nError = EASBio_WaitForAsyncProcessToComplete();
    if (nError != 0) return nError;
    if (!gpEASBioMgr->bBioLoaded) {
        EASB_GetGameLevel(&gpEASBioMgr->nCurLevel);
        gpEASBioMgr->bBioLoaded = 1;
    }
    return 0;
}

s32 EASBio_MCCloseFile(s32 nPort, s32 nSlot) {
    s32 nError;
    EASBErrorE eError;

    eError = EASB_CloseFile();
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    nError = EASBio_WaitForAsyncProcessToComplete();
    if (nError != 0) return nError;
    return 0;
}

// Loads every game's record from the Bio file, for the list of games and their accomplishments.
s32 EASBio_MCLoadProducts(s32 nPort, s32 nSlot) {
    s32 nLoadError;
    s32 nError;
    EASBErrorE eError;

    nError = EASBio_MCOpenFile(nPort, nSlot);
    if (nError != 0) return nError;
    eError = EASB_LoadProducts();
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    nLoadError = EASBio_WaitForAsyncProcessToComplete();
    EASBio_MCCloseFile(nPort, nSlot);
    if (nLoadError != 0) return nLoadError;
    return 0;
}

// Always MC_ERR_BADDATA: the library does not support pictures.
s32 EASBio_UnloadImages(void) {
    EASBErrorE eError;

    eError = EASB_UnloadImages();
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    return 0;
}

// Frees the records EASBio_MCLoadProducts loaded.
s32 EASBio_UnloadProducts(void) {
    EASBErrorE eError;

    eError = EASB_UnloadProducts();
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    return 0;
}

static s32 EASBio_RequestProducts_Empty(u8 nProduct) {
    return 0;
}

// Whether this game's record takes the place of the one saved longest ago, as the Bio has no record of
// this game and no free one.
u8 EASBio_IsReplacingOldestProduct(s32 nPort, s32 nSlot) {
    s32 nSlotKind;

    EASB_GetSlotKind(&nSlotKind);
    return nSlotKind == EASB_SLOT_OLDEST;
}

// Whether the Bio file fails to open with MC_ERR_BADDATA, the code of most library errors.
s32 EASBio_MCIsDataCorrupt(MC_ArgsDataCorruptT* pArgs) {
    s32 nError;
    s32 nPort;
    s32 nSlot;

    nSlot = pArgs->nSlot;
    nPort = pArgs->nPort;
    nError = EASBio_MCOpenFile(nPort, nSlot);
    if (nError == MC_ERR_BADDATA) return 1;
    if (nError == 0) {
        EASBio_MCCloseFile(nPort, nSlot);
    }
    return 0;
}

// The blocks the Bio file still needs on the card in the port and slot given: 0 when there is a Bio file,
// but that is always looked for on the card in port 0, so for slot B the answer goes by slot A's card.
s32 EASBio_MCMemoryRequired(MC_ArgsMemoryRequiredT* pArgs) {
    return MC_BlocksNeededForSave(pArgs->nPort, pArgs->nSlot, 0, MC_FILETYPE_EASBIO);
}

// The blocks a card with no Bio file needs for one.
s32 EASBio_GetNumBlocks(void) {
    return 27;
}

// Asks for the list of games from nFirstProduct on, and picks nSelectedProduct as the game whose
// accomplishments and details the next calls ask for.
void EASBio_RequestProducts(s32 nFirstProduct, s32 nSelectedProduct) {
    gEASBioFirstProduct = nFirstProduct;
    gbEASBioSendProducts = 1;
    gEASBioSelectedProduct = nSelectedProduct;
    EASB_GetProductImage(nSelectedProduct, gpEASBioMgr->pCurrentGameImage);
    EASBio_RequestProducts_Empty(gEASBioSelectedProduct);
}

// Asks for the picked game's accomplishments from nFirstAccomplishment on: the most important ones, or
// the latest when bByImportance is 0.
void EASBio_RequestAccomplishments(s32 nFirstAccomplishment, s32 nUnread, s32 bByImportance) {
    gbEASBioSendAccomplishments = 1;
    gEASBioFirstAccomplishment = nFirstAccomplishment;
    gEASBioUnreadListArg = nUnread;
    gbEASBioSortByImportance = bByImportance != 0;
}

// While bShow is set, EASBio_UpdateFE keeps sending the Bio's summary.
void EASBio_SetShowSummary(s32 bShow) {
    gbEASBioSendSummary = bShow != 0;
}

// While bShow is set, EASBio_UpdateFE keeps sending the picked game's details.
void EASBio_SetShowProductDetails(s32 bShow) {
    gbEASBioSendProductDetails = bShow != 0;
}

u8 EASBio_IsBioLoaded(void) {
    return gpEASBioMgr->bBioLoaded;
}

void EASBio_SetCurrentRewardMessage(EASBio_eReward eReward) {
    gpEASBioMgr->eCurrentRewardMessage = eReward;
}

EASBio_eReward EASBio_GetCurrentRewardMessage(void) {
    return gpEASBioMgr->eCurrentRewardMessage;
}

// Which reward message to show: a new accomplishment, a level-up (which replaces it), or a
// level-up that unlocked something.
EASBio_eReward EASBio_CheckReward(void) {
    EASBio_eReward eReward;
    u16 nLevel;
    u16 nNextLevel;

    eReward = EASBio_eReward_None;
    if (!EASBio_IsBioLoaded()) return EASBio_eReward_None;
    if (gpEASBioMgr->bNewAccomplishment) {
        gpEASBioMgr->bNewAccomplishment = 0;
        eReward = EASBio_eReward_NewAccomplishment;
    }
    if (EASB_GetGameLevel(&nLevel) != EASB_ERROR_NONE) return eReward;
    if (EASB_GetNextUnlockLevel(&nNextLevel) != EASB_ERROR_NONE) return eReward;
    if (nLevel > gpEASBioMgr->nCurLevel || nLevel >= nNextLevel) {
        gpEASBioMgr->nCurLevel = nLevel;
        eReward = EASBio_eReward_LeveledUp;
        if (nNextLevel == EASB_MAX_LEVEL + 1 || gpEASBioMgr->nCurLevel < nNextLevel) {
            return EASBio_eReward_LeveledUp;
        }
        if (EASBio_UpdateNextUnlockLevel()) {
            eReward = EASBio_eReward_LeveledUpAndUnlocked;
        }
    }
    return eReward;
}

// Tells the library the next level that unlocks Create-A-Player items (EASB_MAX_LEVEL + 1 when none
// does). TRUE when the level just reached unlocks some for the current golfer's gender.
static u8 EASBio_UpdateNextUnlockLevel(void) {
    s32 nLevel;
    s32 nUnlocked;
    s32 nNext;

    nLevel = EASBio_GetGameLevel();
    nUnlocked = FE_CrAP_GetNumItemsWithLockModeAndLockVal(CRAP_LOCK_EASBIO_LEVEL, nLevel);
    nNext = FE_CrAP_GetNextUnlockVal(CRAP_LOCK_EASBIO_LEVEL, nLevel);
    if (nNext == -1) {
        nNext = EASB_MAX_LEVEL + 1;
    }
    EASB_SetNextUnlockLevel((u16)nNext);
    return nUnlocked > 0;
}

// Whether a round is being played: the Bio counts that time apart from the rest.
void EASBio_SetGamePlayState(u8 bInGamePlay) {
    EASB_SetInGamePlay(bInGamePlay);
}

void EASBio_IncrementGamesPlayed(u32 nCount) {
    EASB_AddGamesPlayed(nCount);
}

void EASBio_IncrementGamesWon(u32 nCount) {
    EASB_AddGamesWon(nCount);
}

// Adds an accomplishment to the Bio, if one is loaded; the next EASBio_CheckReward reports it.
void EASBio_SetAccomplishment(const char* szName, s32 nImportance) {
    u16 szWideName[EASB_ACCOMPLISHMENT_NAME_SIZE];

    if (EASBio_IsBioLoaded()) {
        MC_ConvertCharToWideChar(szName, szWideName, EASB_ACCOMPLISHMENT_NAME_SIZE - 1);
        if (EASB_AddAccomplishment(szWideName, nImportance, 'en') == EASB_ERROR_NONE) {
            gpEASBioMgr->bNewAccomplishment = 1;
        }
    }
}

// The level this game's unlocks go by: the Bio's own, less the levels above EASB_MAX_JOIN_LEVEL it already
// had when this game joined it.
s32 EASBio_GetGameLevel(void) {
    u16 nLevel;

    EASB_GetGameLevel(&nLevel);
    return nLevel;
}

void EASBio_SetCurrentGameWon(u8 bWon) {
    gpEASBioMgr->bGameWon = bWon;
}

u8 EASBio_IsCurrentGameWon(void) {
    return gpEASBioMgr->bGameWon;
}

// The Bio's own level, or 0 when no Bio is loaded.
s32 EASBio_GetBioLevel(void) {
    u16 nLevel = 0;
    f32 fProgress = 0.0f;

    if (gpEASBioMgr->bBioLoaded) {
        EASB_GetBioLevel(&nLevel, &fProgress);
        return nLevel;
    }
    return 0;
}
