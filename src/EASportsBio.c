// EASportsBio.c: the game's side of the EA Sports Bio, EA's cross-game player profile. It starts the
// library with this game's name, turns the memory-card screens' requests into library calls (EASB.c),
// and reports level-ups and accomplishments to the front end. Its state is the manager gpEASBioMgr.

#include "engine.h"
#include "core/memcard.h"
#include "core/easb.h"
#include "frontend/fe.h"

static s32 EASBio_ConvertError(EASBErrorE eError);
static s32 EASBio_WaitForAsyncProcessToComplete(void);
static s32 fn_80125520(u8 b);
static u8 fn_801257A0(void);
static void fn_80124B10(TStreamData* pObject);

// This game's name and its "games played" label (16-bit characters) for the Bio library.
char lbl_80195308[28] = "Tiger Woods PGA TOUR\xAE 2004";
u16 lbl_80195324[14] = {'R', 'o', 'u', 'n', 'd', 's', ' ', 'P', 'l', 'a', 'y', 'e', 'd', 0};

// The memory-card screens' error code for each EASBErrorE.
s32 EASB_gErrorMap[35] = {
    0,   -12, -3,  -18, -18, -18, -18, -18, -18, -5,  -18, -18, -18, -18, -18, -18, -18, -44,
    -43, -18, -18, -18, -18, -18, -18, -18, -18, -18, -18, -18, -18, -18, -18, -18, -18,
};

EASBInitParams gEASBioInitParams;
EASBioMgr lbl_80261028;
u8 gbEASBioSendGames;
u8 gbEASBioSendAccomplishments;
s32 gEASBioFirstGame;
s32 gEASBioFirstAccomplishment;
s32 gEASBioSelectedGame;
s32 gEASBioUnreadListArg;
u8 gbEASBioSendSummary;
u8 gbEASBioSendGameDetails;
u8 gbEASBioSortByImportance;

EASBioMgr* gpEASBioMgr = &lbl_80261028;
s32 gEASBioSummaryCountdown = 15;
s32 gEASBioGameDetailsCountdown = 15;
char gszEASBioEmptyLine[4] = "";

// Starts the Bio library once, under this game's name, with the memory-card callbacks of
// SharedFileIOCallbacks.c.
void EASBio_InitOnce(void) {
    gEASBioInitParams.szProductName = lbl_80195308;
    gEASBioInitParams.szGamesPlayedType = lbl_80195324;
    gEASBioInitParams.pCallbacks = SFIO_spGetCallbacks();
    gEASBioInitParams.uHeapID = 0;
    gEASBioInitParams.uGamesPlayedTypeLanguage = 'en';
    Circular_SetCurrentMemType(MEMTYPE_SYSTEM);
    fn_8012D394(&gEASBioInitParams);
    Circular_SetCurrentMemType(MEMTYPE_LOW);
    gpEASBioMgr->bNewAccomplishment = 0;
    gpEASBioMgr->bBioLoaded = 0;
    fn_8012DAB8(2);
    EASBio_SetCurrentRewardMessage(EASBio_eReward_None);
}

// Has the stream loader hand the 'EASI' object, the Bio icon, to this file's handler.
void EASBio_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('EASI', fn_80124B10);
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
        eError = fn_8012D7F8(&eProcess);
        if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
        if (eProcess == EASB_PROCESS_NONE) return 0;
    }
    return 0;
}

// Copies the 'EASI' icon into the manager's buffer.
static void fn_80124B10(TStreamData* pObject) {
    Mem_cpy(gpEASBioMgr->pIcon, pObject->pData, pObject->uSize);
    Circular_MemFreeFunc(pObject);
}

// Sets up the manager for the front end: no pictures yet, room for the icon, nothing pending.
void EASBio_InitFE(void) {
    gpEASBioMgr->pCurrentGameImage = NULL;
    gpEASBioMgr->pOurGameImage = NULL;
    gpEASBioMgr->pIcon = Circular_MemAllocFunc(0x2000, MEMTYPE_LOW, 32, "EASportsBio.c", 454);
    gbEASBioSendGames = 0;
    gbEASBioSendAccomplishments = 0;
    gEASBioFirstGame = 0;
    gEASBioFirstAccomplishment = 0;
    gEASBioSelectedGame = 0;
    gEASBioUnreadListArg = 0;
    gbEASBioSendSummary = 0;
    gbEASBioSendGameDetails = 0;
    gbEASBioSortByImportance = 1;
    EASBio_SetGamePlayState(0);
}

// The Bio's level progress as a percentage.
f32 fn_80124BDC(void) {
    u16 uLevel;
    f32 fProgress;

    fn_8012DF4C(&uLevel, &fProgress);
    return 100.0f * fProgress;
}

// Sends the Bio screens what they asked for (fn_80125600, fn_80125648, fn_8012566C, fn_80125680):
// the list of games (each marked when the Bio's level has reached it), a game's accomplishments,
// and every 16 frames the Bio's summary and one game's details.
void EASBio_UpdateFE(void) {
    u16 szWide[EASB_ACCOMPLISHMENT_NAME_SIZE];
    char szName[EASB_PRODUCT_NAME_SIZE];
    char szAccomplishment[0x40];
    u16 szGamesPlayedType[EASB_GAMES_PLAYED_TYPE_SIZE];
    char szGamesPlayed[0x40];
    s32 nPlayed;
    u32 nDays;
    u32 uUnused;
    s32 nWon;
    u32 uTimeB;
    u32 uTimeA;
    u32 uTime;
    f32 fProgress;
    u16 uGameLevel;
    u16 nYear;
    u16 uBioLevel;
    u16 uWantLanguage;      // the one language asked for (a list of one)
    u16 uLanguage;
    u16 uLevel;
    u8 nHours;
    u8 nMinutes;
    u8 nSeconds;
    u8 nMonth;
    u8 nDay;
    u8 nProducts;
    u8 nCount;
    s32 i;
    s32 n;
    s32 nPercent;
    s32 bUnlocked;
    s32 bByTime;

    uWantLanguage = 'en';
    uLanguage = 'en';
    if (gbEASBioSendGames) {
        fn_8012DE90(&nProducts);
        FE_SendHintInt(0xAD, nProducts);
        fn_8012DF4C(&uBioLevel, &fProgress);
        for (i = gEASBioFirstGame, n = 0; i < nProducts; n++, i++) {
            fn_8012E1E0(i, &uLevel);
            bUnlocked = uBioLevel >= uLevel;
            fn_8012DFDC(i, szName, sizeof(szName));
            FE_SendHintIntStringInt(0xAC, n, szName, bUnlocked);
        }
        for (i = nProducts; i < 11; i++) {
            FE_SendHintIntStringInt(0xAC, i, gszEASBioEmptyLine, 0);
        }
        gbEASBioSendGames = 0;
    }
    if (gbEASBioSendAccomplishments) {
        nCount = 0;
        bByTime = gbEASBioSortByImportance == 0;
        fn_8012E670(gEASBioSelectedGame, bByTime, &nCount);
        FE_SendHintInt(0xAF, nCount);
        for (i = gEASBioFirstAccomplishment, n = 0; i < nCount; i++) {
            if (fn_8012E434(gEASBioSelectedGame, i, bByTime, szWide, EASB_ACCOMPLISHMENT_NAME_SIZE, &uTime,
                            &uWantLanguage, 1, &uLanguage) == EASB_ERROR_NONE) {
                MC_ConvertWideCharToChar(szWide, szAccomplishment, 0x3F);
                FE_SendHintIntString(0xAE, n, szAccomplishment);
                n++;
            }
        }
        for (; n < 10; n++) {
            FE_SendHintIntString(0xAE, n, gszEASBioEmptyLine);
        }
        gbEASBioSendAccomplishments = 0;
    }
    if (gbEASBioSendSummary && gEASBioSummaryCountdown-- <= 0) {
        nPlayed = 0;
        nDays = 0;
        nHours = 0;
        nMinutes = 0;
        nSeconds = 0;
        uBioLevel = 0;
        fProgress = 0.0f;
        fn_8012DF4C(&uBioLevel, &fProgress);
        fn_8012DDE0(&uTimeA);
        fn_8012DE38(&uTimeB);
        fn_8012E820(uTimeA + uTimeB, (u16*)&nDays, &nHours, &nMinutes, &nSeconds);
        fn_8012DE90(&nProducts);
        FE_SendHint7Args(0xB1, uBioLevel, nProducts, nDays, nHours, nMinutes, nSeconds, uBioLevel);
        gEASBioSummaryCountdown = 15;
    }
    if (gbEASBioSendGameDetails && gEASBioGameDetailsCountdown-- <= 0) {
        nDays = 0;
        nHours = 0;
        nMinutes = 0;
        nSeconds = 0;
        nWon = 0;
        nPlayed = 0;
        nMonth = 0;
        nDay = 0;
        nYear = 0;
        uUnused = 0;
        fProgress = 0.0f;
        fn_8012DFDC(gEASBioSelectedGame, szName, sizeof(szName));
        FE_SendHintString(szName, 0xB3);
        fn_8012E25C(gEASBioSelectedGame, &uTimeA);
        fn_8012E2D4(gEASBioSelectedGame, &uTimeB);
        fn_8012E820(uTimeA + uTimeB, (u16*)&nDays, &nHours, &nMinutes, &nSeconds);
        fn_8012E16C(gEASBioSelectedGame, &uTime);
        // the time of day is not shown: all three go to one unused word
        fn_8012E8A8(uTime, &nYear, &nMonth, &nDay, (u8*)&uUnused, (u8*)&uUnused, (u8*)&uUnused);
        fn_8012E34C(gEASBioSelectedGame, (u32*)&nPlayed);
        fn_8012E3C0(gEASBioSelectedGame, (u32*)&nWon);
        if (nPlayed == 0) {
            nPercent = 0;
        } else {
            nPercent = 100.0f * nWon / nPlayed;
        }
        fn_8012E1E0(gEASBioSelectedGame, &uGameLevel);
        fn_8012E084(gEASBioSelectedGame, szGamesPlayedType, EASB_GAMES_PLAYED_TYPE_SIZE, &uWantLanguage, 1,
                    &uLanguage);
        MC_ConvertWideCharToChar(szGamesPlayedType, szGamesPlayed, 0x3F);
        FE_SendHintString(szGamesPlayed, 0xBF);
        FE_SendHintString(szName, 0xB3);
        FE_SendHint10Args(0xB2, nDays, nHours, nMinutes, nSeconds, nMonth, nDay, nYear, nPlayed, nPercent,
                    uGameLevel);
        gEASBioGameDetailsCountdown = 15;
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

// TRUE when the Bio opened (then closed again) or failed with -18, the code of most library errors.
int fn_80125118(s32* pArgs) {
    s32 nPort;
    s32 nSlot;
    s32 nError;
    u8 bOk;

    nSlot = pArgs[1];
    nPort = pArgs[0];
    nError = fn_80125354(nPort, nSlot);
    if (nError == 0 || nError == -18) {
        bOk = 1;
    } else {
        bOk = 0;
    }
    if (nError == 0) {
        fn_801253F0(nPort, nSlot);
    }
    return bOk;
}

s32 fn_80125194(s32 arg0, s32 arg1) {
    s32 nError;

    nError = fn_80125354(arg0, arg1);
    if (nError == 0) {
        fn_801253F0(arg0, arg1);
    }
    return nError;
}

s32 fn_801251EC(s32* pArgs) {
    s32 nPort;
    s32 nSlot;
    s32 nError;
    EASBErrorE eError;

    nSlot = pArgs[1];
    nPort = pArgs[0];
    nError = fn_80125354(nPort, nSlot);
    if (nError != 0) return nError;
    eError = fn_8012D794(gpEASBioMgr->pOurGameImage);
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    nError = EASBio_WaitForAsyncProcessToComplete();
    fn_801253F0(nPort, nSlot);
    return nError & ((-nError | nError) >> 31);
}

// nPort and nSlot are unused, as in the ones below: the menus pass the card they picked.
s32 fn_80125280(s32 nPort, s32 nSlot) {
    s32 nError;
    EASBErrorE eError;

    eError = fn_8012D694();
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    nError = EASBio_WaitForAsyncProcessToComplete();
    if (nError != 0) return nError;
    gpEASBioMgr->bBioLoaded = 0;
    return 0;
}

s32 fn_801252D0(s32 nPort, s32 nSlot) {
    s32 nMount;
    s32 nError;
    EASBErrorE eError;

    nMount = MC_MountCard(0, 0);
    MC_UnmountCard(0, 0);
    if (nMount == -25) return -25;
    eError = fn_8012D5E4(gpEASBioMgr->pIcon, gpEASBioMgr->pOurGameImage);
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    nError = EASBio_WaitForAsyncProcessToComplete();
    return nError & ((-nError | nError) >> 31);
}

// arg0 and arg1 are unused; its callers hand on their own two arguments.
s32 fn_80125354(s32 arg0, s32 arg1) {
    s32 nMount;
    s32 nError;
    EASBErrorE eError;

    nMount = MC_MountCard(0, 0);
    MC_UnmountCard(0, 0);
    if (nMount == -25) return -25;
    eError = fn_8012D560();
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    nError = EASBio_WaitForAsyncProcessToComplete();
    if (nError != 0) return nError;
    if (!gpEASBioMgr->bBioLoaded) {
        fn_8012D9B4(&gpEASBioMgr->uCurLevel);
        gpEASBioMgr->bBioLoaded = 1;
    }
    return 0;
}

s32 fn_801253F0(s32 arg0, s32 arg1) {
    s32 nError;
    EASBErrorE eError;

    eError = fn_8012D5B0();
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    nError = EASBio_WaitForAsyncProcessToComplete();
    return nError & ((-nError | nError) >> 31);
}

s32 fn_80125434(s32 arg0, s32 arg1) {
    s32 nWait;
    s32 nError;
    EASBErrorE eError;

    nError = fn_80125354(arg0, arg1);
    if (nError != 0) return nError;
    eError = fn_8012D6C8();
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    nWait = EASBio_WaitForAsyncProcessToComplete();
    fn_801253F0(arg0, arg1);
    return nWait & ((-nWait | nWait) >> 31);
}

s32 fn_801254B8(void) {
    EASBErrorE eError;

    eError = fn_8012D7F0();
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    return 0;
}

s32 fn_801254EC(void) {
    EASBErrorE eError;

    eError = fn_8012D710();
    if (eError != EASB_ERROR_NONE) return EASBio_ConvertError(eError);
    return 0;
}

static s32 fn_80125520(u8 b) {
    return 0;
}

// TRUE when the Bio's file status (fn_8012D744) is 1.
u8 fn_80125528(s32 nPort, s32 nSlot) {
    u32 uStatus;

    fn_8012D744(&uStatus);
    return uStatus == 1;
}

s32 fn_8012555C(s32* pArgs) {
    s32 nError;
    s32 nPort;
    s32 nSlot;

    nSlot = pArgs[1];
    nPort = pArgs[0];
    nError = fn_80125354(nPort, nSlot);
    if (nError == -18) return 1;
    if (nError == 0) {
        fn_801253F0(nPort, nSlot);
    }
    return 0;
}

s32 fn_801255C4(s32* pArgs) {
    return MC_BlocksNeededForSave(pArgs[0], pArgs[1], 0, 3);
}

s32 fn_801255F8(void) {
    return 27;
}

void fn_80125600(s32 a0, s32 a1) {
    gEASBioFirstGame = a0;
    gbEASBioSendGames = 1;
    gEASBioSelectedGame = a1;
    fn_8012E818(a1, gpEASBioMgr->pCurrentGameImage);
    fn_80125520(gEASBioSelectedGame);
}

void fn_80125648(s32 p0, s32 p1, s32 p2) {
    gbEASBioSendAccomplishments = 1;
    gEASBioFirstAccomplishment = p0;
    gEASBioUnreadListArg = p1;
    gbEASBioSortByImportance = (u32)(-p2 | p2) >> 31;
}

void fn_8012566C(s32 p0) {
    gbEASBioSendSummary = (u32)(-p0 | p0) >> 31;
}

void fn_80125680(s32 p0) {
    gbEASBioSendGameDetails = (u32)(-p0 | p0) >> 31;
}

u8 EASBio_IsBioLoaded(void) {
    return gpEASBioMgr->bBioLoaded;
}

void EASBio_SetCurrentRewardMessage(s32 eReward) {
    gpEASBioMgr->eCurrentRewardMessage = eReward;
}

s32 EASBio_GetCurrentRewardMessage(void) {
    return gpEASBioMgr->eCurrentRewardMessage;
}

// Which reward message to show: a new accomplishment, a level-up (which replaces it), or a
// level-up that unlocked something.
EASBio_eReward fn_801256B8(void) {
    EASBio_eReward eReward;
    u16 uLevel;
    u16 uNextLevel;

    eReward = EASBio_eReward_None;
    if (!EASBio_IsBioLoaded()) return EASBio_eReward_None;
    if (gpEASBioMgr->bNewAccomplishment) {
        gpEASBioMgr->bNewAccomplishment = 0;
        eReward = EASBio_eReward_NewAccomplishment;
    }
    if (fn_8012D9B4(&uLevel) != EASB_ERROR_NONE) return eReward;
    if (fn_8012DA38(&uNextLevel) != EASB_ERROR_NONE) return eReward;
    if (uLevel > gpEASBioMgr->uCurLevel || uLevel >= uNextLevel) {
        gpEASBioMgr->uCurLevel = uLevel;
        eReward = EASBio_eReward_LeveledUp;
        if (uNextLevel == EASB_MAX_LEVEL + 1 || gpEASBioMgr->uCurLevel < uNextLevel) {
            return EASBio_eReward_LeveledUp;
        }
        if (fn_801257A0()) {
            eReward = EASBio_eReward_LeveledUpAndUnlocked;
        }
    }
    return eReward;
}

static u8 fn_801257A0(void) {
    s32 nLevel;
    s32 nUnlocked;
    s32 nNext;

    nLevel = fn_801258E8();
    nUnlocked = FE_CrAP_GetNumItemsWithLockModeAndLockVal(12, nLevel);
    nNext = FE_CrAP_GetNextUnlockVal(12, nLevel);
    if (nNext == -1) {
        nNext = EASB_MAX_LEVEL + 1;
    }
    fn_8012DAB8((u16)nNext);
    return nUnlocked > 0;
}

void EASBio_SetGamePlayState(u8 bFlag) {
    fn_8012DD7C(bFlag);
}

void EASBio_IncrementGamesPlayed(u32 uCount) {
    fn_8012D8C4(uCount);
}

void EASBio_IncrementGamesWon(u32 uCount) {
    fn_8012D93C(uCount);
}

// Records an accomplishment by name; the next reward check reports it.
void EASBio_SetAccomplishment(const char* szName, s32 arg1) {
    u16 szWide[0x40];

    if (EASBio_IsBioLoaded()) {
        fn_800A27BC(szName, szWide, 0x3F);
        if (fn_8012DD24(szWide, arg1, 'en') == EASB_ERROR_NONE) {
            gpEASBioMgr->bNewAccomplishment = 1;
        }
    }
}

// The level as the library reports it; returned as an int (fn_801257A0 does not re-extend it).
s32 fn_801258E8(void) {
    u16 uLevel;

    fn_8012D9B4(&uLevel);
    return uLevel;
}

void EASBio_SetCurrentGameWon(u8 bWon) {
    gpEASBioMgr->bGameWon = bWon;
}

u8 EASBio_IsCurrentGameWon(void) {
    return gpEASBioMgr->bGameWon;
}

// The Bio's level, or 0 when no Bio is loaded.
s32 fn_80125928(void) {
    u16 uLevel = 0;
    f32 fProgress = 0.0f;

    if (gpEASBioMgr->bBioLoaded) {
        fn_8012DF4C(&uLevel, &fProgress);
        return uLevel;
    }
    return 0;
}
