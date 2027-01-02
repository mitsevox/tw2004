// EASBStorage.c: the storage half of the EA Sports Bio library (the player profile shared across EA
// games), under EASB.c's public calls: checking, sorting and packing the product records, the level
// formula, and the memory-card steps through the tag-file library (state at gpEASBStorage).

#include "core/easb.h"
#include "platform.h"

EASBStorageOp gEASBStorageOps[EASB_OPERATION_NONE + 1] = {
    { EASB_OPERATION_CREATE, 1, 1, {0, 0}, {0xB, 0, 0xC, 8, 0xD, 2, EASB_STEP_END, 0} },
    { EASB_OPERATION_DELETE, 1, 1, {0, 0}, {0xF, EASB_STEP_END, 0, 0, 0, 0, 0, 0} },
    { EASB_OPERATION_REPAIR, 1, 1, {0, 0}, {0, 0x10, 0x11, 0x12, 2, EASB_STEP_END, 0, 0} },
    { EASB_OPERATION_REOPEN_REPAIR, 1, 1, {0, 0}, {1, 0x10, 0x11, 0x13, 2, EASB_STEP_END, 0, 0} },
    { EASB_OPERATION_OPEN, 1, 0, {0, 0}, {0, 0x10, 3, 4, 5, EASB_STEP_END, 0, 0} },
    { EASB_OPERATION_REOPEN, 1, 0, {0, 0}, {1, 0x10, EASB_STEP_END, 0, 0, 0, 0, 0} },
    { EASB_OPERATION_CLOSE, 0, 1, {0, 0}, {2, EASB_STEP_END, 0, 0, 0, 0, 0, 0} },
    { EASB_OPERATION_SAVE, 0, 0, {0, 0}, {8, 9, EASB_STEP_END, 0, 0, 0, 0, 0} },
    { EASB_OPERATION_LOAD_PRODUCTS, 0, 0, {0, 0}, {6, EASB_STEP_END, 0, 0, 0, 0, 0, 0} },
    { EASB_OPERATION_LOAD_IMAGES, 0, 0, {0, 0}, {7, EASB_STEP_END, 0, 0, 0, 0, 0, 0} },
    { EASB_OPERATION_ERROR, 0, 1, {0, 0}, {2, EASB_STEP_END, 0, 0, 0, 0, 0, 0} },
    { EASB_OPERATION_NONE, 0, 0, {0, 0}, {EASB_STEP_END, 0, 0, 0, 0, 0, 0, 0} },
};

EASBStorage* gpEASBStorage;

// The two-letter language codes the library knows (EASBInitParams_t.uGamesPlayedTypeLanguage).
#define EASB_LANGUAGE(a, b) (((a) << 8) | (b))

// The upper-case form of a-z; other characters stay as they are.
#define EASB_TO_UPPER(c) (((c) >= 'a' && (c) <= 'z') ? (c) - ('a' - 'A') : (c))

static EASBErrorE fn_8012830C(char* sz, u32 uSize, u32* puLength);
static s32 fn_80128DD0(u16* szA, u16* szB);

// The order of product records (EASB_SortProducts): valid records first, then the most recently
// updated, then by name, ignoring case. Negative when pA goes first.
static s32 fn_80127D84(EASBProduct* pA, EASBProduct* pB) {
    s32 nOrder;
    u8 bAFirst;

    bAFirst = 1;
    if (EASB_CheckProduct(pA) != EASB_ERROR_NONE) {
        bAFirst = 0;
    } else if (EASB_CheckProduct(pB) != EASB_ERROR_NONE) {
        bAFirst = 1;
    } else if (pA->nTime < pB->nTime) {
        bAFirst = 0;
    } else if (pB->nTime < pA->nTime) {
        bAFirst = 1;
    } else if (EASB_CompareStrings(pA->szName, pB->szName, 0) > 0) {
        bAFirst = 0;
    }
    nOrder = 1;
    if (bAFirst) {
        nOrder = -1;
    }
    return nOrder;
}

// The order of accomplishments (EASB_SortAccomplishments): valid ones first, then (unless sorting
// by time) the higher nImportance, then the more recent, then by name. Negative when pA goes first.
static s32 fn_80127E44(EASBAccomplishment* pA, EASBAccomplishment* pB, EASBSortAccomplishmentE eSort) {
    s32 nOrder;
    u8 bAFirst;

    if (EASB_CheckAccomplishment(pA) != EASB_ERROR_NONE) {
        bAFirst = 0;
    } else if (EASB_CheckAccomplishment(pB) != EASB_ERROR_NONE) {
        bAFirst = 1;
    } else if (pA->nImportance > pB->nImportance && eSort == EASB_SORT_BY_IMPORTANCE) {
        bAFirst = 1;
    } else if (pB->nImportance > pA->nImportance && eSort == EASB_SORT_BY_IMPORTANCE) {
        bAFirst = 0;
    } else if (pA->nTime > pB->nTime) {
        bAFirst = 1;
    } else if (pB->nTime > pA->nTime) {
        bAFirst = 0;
    } else if (fn_80128DD0(pA->szName, pB->szName) > 0) {
        bAFirst = 1;
    } else {
        bAFirst = 0;
    }
    nOrder = 1;
    if (bAFirst) {
        nOrder = -1;
    }
    return nOrder;
}

// Whether uYear is a leap year.
static u8 fn_80127F40(u32 uYear) {
    if ((uYear & 3) || (uYear % 100 == 0 && uYear % 400 != 0)) {
        return 0;
    }
    return 1;
}

// Checks a product record: in use, updated within 2003-2023, nGamesPlayed at least nGamesWon, and both
// names of a usable length.
EASBErrorE EASB_CheckProduct(EASBProduct* pProduct) {
    u32 uLength;

    if (pProduct == NULL) return EASB_ERROR_NULL_PARAMETERS;
    if (pProduct->bValid == 0) return EASB_ERROR_INVALID_PRODUCT;
    if (pProduct->nTime < EASB_TIME_FIRST || pProduct->nTime > EASB_TIME_LAST) {
        return EASB_ERROR_INVALID_PRODUCT;
    }
    if (pProduct->nGamesPlayed < pProduct->nGamesWon) return EASB_ERROR_INVALID_PRODUCT;
    if (EASB_CheckWideString(pProduct->szGamesPlayedType, EASB_GAMES_PLAYED_TYPE_SIZE, &uLength)
        != EASB_ERROR_NONE) {
        return EASB_ERROR_INVALID_PRODUCT;
    }
    if (fn_8012830C(pProduct->szName, EASB_PRODUCT_NAME_SIZE, &uLength) != EASB_ERROR_NONE) {
        return EASB_ERROR_INVALID_PRODUCT;
    }
    return EASB_ERROR_NONE;
}

// Checks an accomplishment: in use, set within 2003-2023, nImportance in 1 to EASB_MAX_IMPORTANCE and a
// usable name.
EASBErrorE EASB_CheckAccomplishment(const EASBAccomplishment* pAccomplishment) {
    u32 uLength;

    if (pAccomplishment == NULL) return EASB_ERROR_NULL_PARAMETERS;
    if (pAccomplishment->bValid == 0) return EASB_ERROR_INVALID_ACCOMPLISHMENT;
    if (pAccomplishment->nTime < EASB_TIME_FIRST || pAccomplishment->nTime > EASB_TIME_LAST) {
        return EASB_ERROR_INVALID_ACCOMPLISHMENT;
    }
    if (pAccomplishment->nImportance < 1 || pAccomplishment->nImportance > EASB_MAX_IMPORTANCE) {
        return EASB_ERROR_INVALID_ACCOMPLISHMENT;
    }
    if (EASB_CheckWideString(pAccomplishment->szName, EASB_ACCOMPLISHMENT_NAME_SIZE, &uLength)
        != EASB_ERROR_NONE) {
        return EASB_ERROR_INVALID_ACCOMPLISHMENT;
    }
    return EASB_ERROR_NONE;
}

// Whether the library knows the language uLanguage.
u8 EASB_IsLanguageKnown(u16 uLanguage) {
    switch (uLanguage) {
    case EASB_LANGUAGE('b', 'z'):
    case EASB_LANGUAGE('d', 'e'):
    case EASB_LANGUAGE('e', 'n'):
    case EASB_LANGUAGE('e', 's'):
    case EASB_LANGUAGE('f', 'i'):
    case EASB_LANGUAGE('f', 'r'):
    case EASB_LANGUAGE('h', 'e'):
    case EASB_LANGUAGE('i', 't'):
    case EASB_LANGUAGE('j', 'a'):
    case EASB_LANGUAGE('k', 'o'):
    case EASB_LANGUAGE('n', 'l'):
    case EASB_LANGUAGE('p', 'l'):
    case EASB_LANGUAGE('p', 't'):
    case EASB_LANGUAGE('s', 'v'):
        return 1;
    }
    return 0;
}

u8 EASB_IsLanguageInList(u16 uLanguage, u16* aLanguages, u8 nLanguages) {
    u8 bFound;
    u8 i;

    bFound = 0;
    if (aLanguages != NULL) {
        for (i = 0; i < nLanguages; i++) {
            if (uLanguage == aLanguages[i]) {
                bFound = 1;
                break;
            }
        }
    }
    return bFound;
}

#define EASB_ICON_CRC 0x8F73F54A    // the CRC32 the block must have

// Checks the save's banner and icon block against its CRC32, starting the checksum library
// for the check if it is not running.
EASBErrorE EASB_CheckIcon(void* pIcon, u32 uHeapID) {
    const ChecksumTypeT* pCrc;
    ChecksumResultT* pResult;
    EASBErrorE eError;
    ChecksumErrorE eCrcError;
    BOOL bRunning;

    eError = EASB_ERROR_NONE;
    eCrcError = CHECKSUM_ERROR_NONE;
    pCrc = ChecksumCRC32QueryType();
    bRunning = pCrc->IsInitialized();
    if (!bRunning) {
        eCrcError = pCrc->Init(uHeapID);
    }
    if (eCrcError == CHECKSUM_ERROR_NONE) {
        eCrcError = pCrc->Start();
        if (eError == EASB_ERROR_NONE) {
            eCrcError = pCrc->Calculate(pIcon, EASB_ICON_SIZE);
            if (eCrcError == CHECKSUM_ERROR_NONE) {
                eCrcError = pCrc->Stop(&pResult);
                if (eCrcError == CHECKSUM_ERROR_NONE && *(u32*)pResult->pChecksum != EASB_ICON_CRC) {
                    eError = EASB_ERROR_INVALID_ICON;
                }
            }
        }
        if (eCrcError != CHECKSUM_ERROR_NONE) {
            eError = EASB_ERROR_UNKNOWN;
        }
        if (!bRunning) {
            eCrcError = pCrc->Shutdown();
        }
    }
    if (eCrcError != CHECKSUM_ERROR_NONE) {
        eError = EASB_ERROR_UNKNOWN;
    }
    return eError;
}

// The length of sz in *puLength: too large when it fills uSize, too small when empty.
static EASBErrorE fn_8012830C(char* sz, u32 uSize, u32* puLength) {
    *puLength = 0;
    while ((u8)sz[*puLength] != '\0' && *puLength < uSize) {
        *puLength = *puLength + 1;
    }
    if (*puLength >= uSize) return EASB_ERROR_STRING_TOO_LARGE;
    if (*puLength == 0) return EASB_ERROR_STRING_TOO_SMALL;
    return EASB_ERROR_NONE;
}

// The same for wide text, uSize in characters.
EASBErrorE EASB_CheckWideString(const u16* sz, u32 uSize, u32* puLength) {
    *puLength = 0;
    while (sz[*puLength] != 0 && *puLength < uSize) {
        *puLength = *puLength + 1;
    }
    if (*puLength >= uSize) return EASB_ERROR_STRING_TOO_LARGE;
    if (*puLength == 0) return EASB_ERROR_STRING_TOO_SMALL;
    return EASB_ERROR_NONE;
}

// Checks the game's start-up parameters (EASB_Init).
EASBErrorE EASB_CheckInitParams(EASBInitParams_t* pParams) {
    u32 uTypeLength;
    u32 uNameLength;
    EASBErrorE eError;

    if (pParams == NULL) return EASB_ERROR_NULL_PARAMETERS;
    if (pParams->szProductName == NULL || pParams->szGamesPlayedType == NULL || pParams->pCallbacks == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (!EASB_IsLanguageKnown(pParams->uGamesPlayedTypeLanguage)) return EASB_ERROR_INVALID_LANGUAGE;
    eError = fn_8012830C(pParams->szProductName, EASB_PRODUCT_NAME_SIZE, &uNameLength);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_CheckWideString(pParams->szGamesPlayedType, EASB_GAMES_PLAYED_TYPE_SIZE, &uTypeLength);
    if (eError != EASB_ERROR_NONE) return eError;
    return EASB_ERROR_NONE;
}

// Adds x and y, saturating at 0xFFFFFFFF.
u32 EASB_AddSaturated(u32 x, u32 y) {
    u32 uSum;

    uSum = x + y;
    if (uSum < x || uSum < y) {
        uSum = 0xFFFFFFFF;
    }
    return uSum;
}

// Starts a product record: the game's names, level 1, nothing played, updated now.
void EASB_InitProduct(EASBProduct* pProduct, u8 bValid, char* szName, u16* szGamesPlayedType, u16 uLanguage) {
    EASB_CopyWideString(pProduct->szGamesPlayedType, szGamesPlayedType, EASB_GAMES_PLAYED_TYPE_SIZE - 1);
    EASB_CopyString(pProduct->szName, szName, EASB_PRODUCT_NAME_SIZE - 1);
    pProduct->uGamesPlayedTypeLanguage = uLanguage;
    pProduct->bValid = bValid;
    pProduct->nGamesPlayed = 0;
    pProduct->nGamesWon = 0;
    pProduct->nStartLevel = 1;
    pProduct->nNextUnlockLevel = 1;
    pProduct->nGamePlaySeconds = 0;
    pProduct->nOtherSeconds = 0;
    pProduct->nTime = EASB_ClampTime(TibExtCurrentTimeGet());
}

// Starts the totals from one product record (all zero when it is not in use).
void EASB_InitTotals(EASBTotals* pTotals, EASBProduct* pProduct) {
    if (pProduct->bValid) {
        pTotals->nGamePlaySeconds = pProduct->nGamePlaySeconds;
        pTotals->nOtherSeconds = pProduct->nOtherSeconds;
        pTotals->nGamesPlayed = pProduct->nGamesPlayed;
        pTotals->nGamesWon = pProduct->nGamesWon;
        pTotals->nProducts = 1;
        pProduct->nStartLevel = 1;
        return;
    }
    pTotals->nGamePlaySeconds = 0;
    pTotals->nOtherSeconds = 0;
    pTotals->nGamesPlayed = 0;
    pTotals->nGamesWon = 0;
    pTotals->nProducts = 0;
}

// Adds one product record into the totals.
static void fn_80128580(EASBTotals* pTotals, const EASBProduct* pProduct) {
    if (pProduct->bValid) {
        pTotals->nGamePlaySeconds = EASB_AddSaturated(pTotals->nGamePlaySeconds, pProduct->nGamePlaySeconds);
        pTotals->nOtherSeconds = EASB_AddSaturated(pTotals->nOtherSeconds, pProduct->nOtherSeconds);
        pTotals->nGamesPlayed = EASB_AddSaturated(pTotals->nGamesPlayed, pProduct->nGamesPlayed);
        pTotals->nGamesWon = EASB_AddSaturated(pTotals->nGamesWon, pProduct->nGamesWon);
        pTotals->nProducts = EASB_AddSaturated(pTotals->nProducts, 1);
        if (pTotals->nGamesWon > pTotals->nGamesPlayed) {
            pTotals->nGamesPlayed = pTotals->nGamesWon;
        }
    }
}

// Sorts nCount product records (a shell sort, gaps 1, 4, 13, ...).
void EASB_SortProducts(EASBProduct* aProducts, u32 nCount) {
    EASBProduct product;
    s32 i;
    s32 nGap;
    s32 j;

    nGap = 1;
    while (nGap <= (s32)(nCount / 9)) {
        nGap = nGap * 3 + 1;
    }
    for (; nGap > 0; nGap /= 3) {
        for (i = nGap; i < (s32)nCount; i++) {
            memcpy(&product, &aProducts[i], sizeof(EASBProduct));
            for (j = i - nGap; j >= 0; j -= nGap) {
                if (fn_80127D84(&product, &aProducts[j]) >= 0) break;
                memcpy(&aProducts[j + nGap], &aProducts[j], sizeof(EASBProduct));
            }
            memcpy(&aProducts[j + nGap], &product, sizeof(EASBProduct));
        }
    }
}

// Sorts a list of nCount accomplishments the same way (fn_80127E44's order).
void EASB_SortAccomplishments(EASBAccomplishment** apList, u32 nCount, EASBSortAccomplishmentE eSort) {
    s32 i;
    s32 nGap;
    s32 j;
    EASBAccomplishment* pAccomplishment;

    nGap = 1;
    while (nGap <= (s32)(nCount / 9)) {
        nGap = nGap * 3 + 1;
    }
    for (; nGap > 0; nGap /= 3) {
        for (i = nGap; i < (s32)nCount; i++) {
            pAccomplishment = apList[i];
            for (j = i - nGap; j >= 0; j -= nGap) {
                if (fn_80127E44(pAccomplishment, apList[j], eSort) >= 0) break;
                apList[j + nGap] = apList[j];
            }
            apList[j + nGap] = pAccomplishment;
        }
    }
}

// Splits a number of seconds into days, hours, minutes and seconds.
EASBErrorE EASB_SecondsToDuration(u32 uTime, u16* pnDays, u8* pnHours, u8* pnMinutes, u8* pnSeconds) {
    if (pnDays == NULL || pnHours == NULL || pnMinutes == NULL || pnSeconds == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    *pnSeconds = uTime % 60;
    *pnMinutes = (uTime / 60) % 60;
    *pnHours = (uTime / 3600) % 24;
    *pnDays = uTime / 86400;
    return EASB_ERROR_NONE;
}

// Converts a time in seconds since 1970 to a calendar date and time of day.
EASBErrorE EASB_SecondsToDate(u32 uTime, u16* pnYear, u8* pnMonth, u8* pnDay, u8* pnHours, u8* pnMinutes,
                              u8* pnSeconds) {
    s32 aDaysBefore[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    s32 aDaysBeforeLeap[12] = { 0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335 };
    u16 nDays;
    u32 uDay;
    s32 nDayOfYear;
    EASBErrorE eError;

    if (pnYear == NULL || pnMonth == NULL || pnDay == NULL || pnHours == NULL || pnMinutes == NULL ||
        pnSeconds == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    eError = EASB_SecondsToDuration(uTime, &nDays, pnHours, pnMinutes, pnSeconds);
    if (eError != EASB_ERROR_NONE) return eError;
    // Days since the year 0, with the ten days the Gregorian calendar dropped.
    uDay = nDays + 719165;
    if (uDay > 577737) {
        uDay += 10;
    }
    *pnYear = uDay / 365;
    nDayOfYear = uDay % 365;
    nDayOfYear -= *pnYear / 4;
    nDayOfYear += *pnYear / 100;
    nDayOfYear -= *pnYear / 400;
    nDayOfYear -= 12;
    while (nDayOfYear <= 0) {
        if (fn_80127F40(*pnYear) == 1) {
            nDayOfYear += 366;
        } else {
            nDayOfYear += 365;
        }
        (*pnYear)--;
    }
    (*pnYear)++;
    if (fn_80127F40(*pnYear) == 1) {
        for (*pnMonth = 12; *pnMonth != 0; (*pnMonth)--) {
            if (nDayOfYear > aDaysBeforeLeap[*pnMonth - 1]) {
                *pnDay = nDayOfYear - aDaysBeforeLeap[*pnMonth - 1];
                break;
            }
        }
    } else {
        for (*pnMonth = 12; *pnMonth != 0; (*pnMonth)--) {
            if (nDayOfYear > aDaysBefore[*pnMonth - 1]) {
                *pnDay = nDayOfYear - aDaysBefore[*pnMonth - 1];
                break;
            }
        }
    }
    return EASB_ERROR_NONE;
}

// Clamps a time to 2003-01-01..2023-01-01.
u32 EASB_ClampTime(u32 uTime) {
    u32 uClamped;

    if (uTime < EASB_TIME_FIRST) {
        return EASB_TIME_FIRST;
    }
    uClamped = EASB_TIME_LAST;
    if (uTime <= EASB_TIME_LAST) {
        uClamped = uTime;
    }
    return uClamped;
}

// Copies szSrc into szDest, at most uSize - 1 characters, always ending the text. Returns szDest.
char* EASB_CopyString(char* szDest, char* szSrc, u32 uSize) {
    char* pDest;
    u8 c;

    if (szSrc != NULL && szDest != NULL && uSize != 0 && szSrc != szDest) {
        pDest = szDest;
        for (;;) {
            if (--uSize == 0) {
                *pDest = '\0';
                return szDest;
            }
            c = *szSrc++;
            *pDest++ = c;
            if (c == '\0') return szDest;
        }
    }
    return szDest;
}

// The same for wide text.
u16* EASB_CopyWideString(u16* szDest, const u16* szSrc, u32 uLength) {
    u16* pDest;
    u16 c;

    if (szSrc != NULL && szDest != NULL && uLength != 0 && szSrc != szDest) {
        pDest = szDest;
        for (;;) {
            if (--uLength == 0) {
                *pDest = 0;
                return szDest;
            }
            c = *szSrc++;
            *pDest++ = c;
            if (c == 0) return szDest;
        }
    }
    return szDest;
}

// Compares two texts like strcmp; bCase 0 ignores the case of a-z.
s32 EASB_CompareStrings(char* szA, char* szB, u8 bCase) {
    u8* pA;
    u8* pB;

    pA = (u8*)szA;
    pB = (u8*)szB;
    if (pA == pB || pA == NULL || pB == NULL) return 0;
    if (bCase) {
        while (*pA == *pB++) {
            if (*pA++ == '\0') return 0;
        }
        return *pA - pB[-1];
    }
    while (EASB_TO_UPPER(*pA) == EASB_TO_UPPER(*pB)) {
        if (*pA == '\0') return 0;
        pA++;
        pB++;
    }
    return EASB_TO_UPPER(*pA) - EASB_TO_UPPER(*pB);
}

// Compares two wide texts like strcmp.
static s32 fn_80128DD0(u16* szA, u16* szB) {
    if (szA == szB || szA == NULL || szB == NULL) return 0;
    while (*szA == *szB++) {
        if (*szA++ == 0) return 0;
    }
    return *szA - szB[-1];
}

// Makes a character safe for the Bio: the end of text and printable Latin-1 stay as they are,
// anything else becomes 0xAC.
static u8 fn_80128E28(u8 c) {
    u8 aMap[256] = {
        0x00, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC,
        0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC,
        0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F,
        0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,
        0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F,
        0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F,
        0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F,
        0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x7B, 0x7C, 0x7D, 0x7E, 0xAC,
        0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC,
        0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC, 0xAC,
        0xAC, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xAB, 0xAC, 0xAC, 0xAE, 0xAF,
        0xB0, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA, 0xBB, 0xBC, 0xBD, 0xBE, 0xBF,
        0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xCB, 0xCC, 0xCD, 0xCE, 0xCF,
        0xD0, 0xD1, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF,
        0xE0, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xEB, 0xEC, 0xED, 0xEE, 0xEF,
        0xF0, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF,
    };

    return aMap[c];
}

// Maps a wide character through fn_80128E28's table, for English text only (anything past 0xFF
// maps as 0xFF).
static u16 fn_80128E6C(u16 c, u16 uLanguage) {
    if (uLanguage != EASB_LANGUAGE('e', 'n')) {
        return c;
    }
    if (c > 0xFF) {
        return fn_80128E28(0xFF);
    }
    return fn_80128E28(c);
}

// Maps every character of sz through fn_80128E28's table.
void EASB_SanitizeString(char* sz) {
    while ((u8)*sz != '\0') {
        *sz = fn_80128E28(*sz);
        sz++;
    }
}

// The same for wide text (fn_80128E6C).
void EASB_SanitizeWideString(u16* sz, u16 uLanguage) {
    u16* pc;

    pc = sz;
    while (*pc != 0) {
        *pc = fn_80128E6C(*pc, uLanguage);
        pc++;
    }
}

// uValue / uDivisor * uScaleA plus uValue * uScaleB, each saturating at 0xFFFFFFFF.
static u32 fn_80128F58(u32 uValue, u32 uScaleB, u32 uDivisor, u32 uScaleA) {
    u32 uQuotient;
    u32 uB;
    u32 uA;

    uB = 0;
    uA = 0;
    if (uScaleA != 0) {
        uQuotient = uValue / uDivisor;
        if (0xFFFFFFFF / uScaleA >= uQuotient) {
            uA = uQuotient * uScaleA;
        } else {
            uA = 0xFFFFFFFF;
        }
    }
    if (uScaleB != 0) {
        if (0xFFFFFFFF / uScaleB >= uValue) {
            uB = uValue * uScaleB;
        } else {
            uB = 0xFFFFFFFF;
        }
    }
    return EASB_AddSaturated(uA, uB);
}

// The Bio's level from its totals: points for the games in it, the hours played and the two
// counters, then level n needs 20 * n + 1000 points more than level n - 1. *pfProgress is how
// far the points have got towards the next level (0 to 1).
EASBErrorE EASB_CalcBioLevel(const EASBTotals* pTotals, u16* puLevel, f32* pfProgress) {
    u32 nHours0;
    u32 nHours4;
    u32 uProducts;
    u32 uHours0;
    u32 uHours4;
    u32 u8Points;
    u32 uCPoints;
    u32 uPoints;
    u32 uLevelEnd;
    u32 uLevelStart;
    u16 nLevel;

    if (puLevel == NULL || pfProgress == NULL) return EASB_ERROR_NULL_PARAMETERS;
    *puLevel = 0;
    *pfProgress = 0.0f;
    nHours0 = pTotals->nGamePlaySeconds / 3600;
    nHours4 = pTotals->nOtherSeconds / 3600;
    uProducts = fn_80128F58(pTotals->nProducts, 600, 5, 1500);
    uHours0 = fn_80128F58(nHours0, 50, 50, 150);
    uHours4 = fn_80128F58(nHours4, 5, 1, 0);
    u8Points = fn_80128F58(pTotals->nGamesPlayed, 50, 1, 0);
    uCPoints = fn_80128F58(pTotals->nGamesWon, 150, 1, 0);
    uPoints = EASB_AddSaturated(uProducts, uHours0);
    uPoints = EASB_AddSaturated(uPoints, uHours4);
    uPoints = EASB_AddSaturated(uPoints, u8Points);
    uPoints = EASB_AddSaturated(uPoints, uCPoints);
    uLevelStart = 0;
    uLevelEnd = 0;
    for (nLevel = 1; nLevel <= EASB_MAX_LEVEL; nLevel++) {
        if (uPoints < uLevelEnd) break;
        uLevelStart = uLevelEnd;
        uLevelEnd = (nLevel + 1) * 20 + uLevelEnd + 1000;
    }
    *puLevel = nLevel - 1;
    *pfProgress = (f32)(uPoints - uLevelStart) / (f32)(uLevelEnd - uLevelStart);
    if (*pfProgress >= 1.0f) {
        *pfProgress = 1.0f;
    }
    if (*pfProgress < 0.0f) {
        *pfProgress = 0.0f;
    }
    return EASB_ERROR_NONE;
}

// The level after a drop: uLevel less the levels the product started at above 5 (u1160 - 5), kept
// within 1..EASB_MAX_LEVEL; the top level never drops.
EASBErrorE EASB_BioLevelToGameLevel(u16 uLevel, u16 u1160, u16* puLevel) {
    s32 nDrop;
    s32 nLevel;

    if (puLevel == NULL) return EASB_ERROR_NULL_PARAMETERS;
    nDrop = u1160 - 5;
    if (nDrop < 0) {
        nDrop = 0;
    }
    nLevel = uLevel - nDrop;
    if (nLevel < 1) {
        *puLevel = 1;
    } else if (nLevel > EASB_MAX_LEVEL) {
        *puLevel = EASB_MAX_LEVEL;
    } else {
        *puLevel = nLevel;
    }
    if (uLevel == EASB_MAX_LEVEL) {
        *puLevel = EASB_MAX_LEVEL;
    }
    return EASB_ERROR_NONE;
}

// The level after a rise: uLevel plus the levels the product started at above 5 (u1160 - 5), kept
// within 1..EASB_MAX_LEVEL; EASB_MAX_LEVEL + 1 stays as it is.
EASBErrorE EASB_GameLevelToBioLevel(u16 uLevel, u16 u1160, u16* puLevel) {
    s32 nRise;
    s32 nLevel;

    if (puLevel == NULL) return EASB_ERROR_NULL_PARAMETERS;
    if (uLevel == EASB_MAX_LEVEL + 1) {
        *puLevel = EASB_MAX_LEVEL + 1;
        return EASB_ERROR_NONE;
    }
    nRise = u1160 - 5;
    if (nRise < 0) {
        nRise = 0;
    }
    nLevel = uLevel + nRise;
    if (nLevel < 1) {
        *puLevel = 1;
    } else if (nLevel > EASB_MAX_LEVEL) {
        *puLevel = EASB_MAX_LEVEL;
    } else {
        *puLevel = nLevel;
    }
    return EASB_ERROR_NONE;
}

// The save file's byte packing. Each call works at pBuffer + *pnOffset and moves *pnOffset past
// what it wrote or read.

// Writes uValue, kept within uMin..uMax, as nBytes bytes, lowest first.
static void EASB_PackValue(u8* pBuffer, s32* pnOffset, u8 nBytes, u32 uValue, u32 uMin, u32 uMax) {
    u8 i;

    if (uValue < uMin) {
        uValue = uMin;
    } else if (uValue > uMax) {
        uValue = uMax;
    }
    for (i = 0; i < nBytes; i++) {
        pBuffer[*pnOffset + i] = uValue;
        uValue >>= 8;
    }
    *pnOffset += nBytes;
}

// Reads a value of nBytes bytes, lowest first, and keeps it within uMin..uMax.
static u32 EASB_UnpackValue(u8* pBuffer, s32* pnOffset, u8 nBytes, u32 uMin, u32 uMax) {
    u32 uValue;
    u8 i;

    uValue = 0;
    for (i = 0; i < nBytes; i++) {
        uValue |= pBuffer[*pnOffset + i] << (i * 8);
    }
    *pnOffset += nBytes;
    if (uValue < uMin) {
        uValue = uMin;
    } else if (uValue > uMax) {
        uValue = uMax;
    }
    return uValue;
}

// Writes uLength characters of sz, each through fn_80128E28's table.
static void fn_8012956C(u8* pBuffer, s32* pnOffset, u32 uLength, char* sz) {
    char* pc;
    u32 i;
    u8 c;

    pc = sz;
    for (i = 0; i < uLength; i++) {
        c = fn_80128E28(*pc);
        pc++;
        pBuffer[*pnOffset + i] = c;
    }
    *pnOffset += uLength;
}

// Reads uLength characters into sz, each through fn_80128E28's table.
static void fn_801295D8(u8* pBuffer, s32* pnOffset, u32 uLength, char* sz) {
    char* pc;
    u32 i;

    pc = sz;
    for (i = 0; i < uLength; i++, pc++) {
        *pc = fn_80128E28(pBuffer[*pnOffset + i]);
    }
    *pnOffset += uLength;
}

// Writes uSize bytes of wide text, each character through fn_80128E6C, lowest byte first.
static void fn_80129644(u8* pBuffer, s32* pnOffset, u32 uSize, u16* sz, u16 uLanguage) {
    u16* pc;
    u32 i;
    u16 c;

    pc = sz;
    for (i = 0; i < uSize; i += 2) {
        c = fn_80128E6C(*pc, uLanguage);
        pc++;
        pBuffer[*pnOffset + i] = c;
        pBuffer[*pnOffset + i + 1] = c >> 8;
    }
    *pnOffset += uSize;
}

// Reads uSize bytes of wide text into sz, each character through fn_80128E6C.
static void fn_801296CC(u8* pBuffer, s32* pnOffset, u32 uSize, u16* sz, u16 uLanguage) {
    u16* pc;
    u32 i;

    pc = sz;
    for (i = 0; i < uSize; i += 2) {
        *pc = fn_80128E6C((pBuffer[*pnOffset + i + 1] << 8) + pBuffer[*pnOffset + i], uLanguage);
        pc++;
    }
    *pnOffset += uSize;
}

// Packs the totals into pBuffer (uSize bytes, cleared first): the save file's 'HEAD' record.
static void fn_80129754(EASBTotals* pTotals, u8* pBuffer, u32 uSize) {
    s32 nOffset;

    nOffset = 0;
    memset(pBuffer, 0, uSize);
    EASB_PackValue(pBuffer, &nOffset, 4, pTotals->nGamePlaySeconds, 0, 0xFFFFFFFF);
    EASB_PackValue(pBuffer, &nOffset, 4, pTotals->nOtherSeconds, 0, 0xFFFFFFFF);
    EASB_PackValue(pBuffer, &nOffset, 4, pTotals->nGamesPlayed, 0, 0xFFFFFFFF);
    EASB_PackValue(pBuffer, &nOffset, 4, pTotals->nGamesWon, 0, pTotals->nGamesPlayed);
    EASB_PackValue(pBuffer, &nOffset, 1, pTotals->nProducts, 1, 250);
}

// Unpacks the totals from a 'HEAD' record (uSize is not used).
static void fn_80129828(EASBTotals* pTotals, u8* pBuffer, u32 uSize) {
    s32 nOffset;

    nOffset = 0;
    memset(pTotals, 0, sizeof(EASBTotals));
    pTotals->nGamePlaySeconds = EASB_UnpackValue(pBuffer, &nOffset, 4, 0, 0xFFFFFFFF);
    pTotals->nOtherSeconds = EASB_UnpackValue(pBuffer, &nOffset, 4, 0, 0xFFFFFFFF);
    pTotals->nGamesPlayed = EASB_UnpackValue(pBuffer, &nOffset, 4, 0, 0xFFFFFFFF);
    pTotals->nGamesWon = EASB_UnpackValue(pBuffer, &nOffset, 4, 0, pTotals->nGamesPlayed);
    pTotals->nProducts = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, 250);
}

// Packs a product record into pBuffer (uSize bytes, cleared first): names without their ends,
// each value within its range, then every accomplishment.
static void fn_801298FC(EASBProduct* pProduct, u8* pBuffer, u32 uSize) {
    s32 nOffset;
    u32 i;
    EASBAccomplishment* pAccomplishment;

    nOffset = 0;
    memset(pBuffer, 0, uSize);
    fn_8012956C(pBuffer, &nOffset, EASB_PRODUCT_NAME_SIZE - 1, pProduct->szName);
    EASB_PackValue(pBuffer, &nOffset, 2, pProduct->uGamesPlayedTypeLanguage, 0, 0xFFFF);
    fn_80129644(pBuffer, &nOffset, (EASB_GAMES_PLAYED_TYPE_SIZE - 1) * sizeof(u16),
                pProduct->szGamesPlayedType, pProduct->uGamesPlayedTypeLanguage);
    EASB_PackValue(pBuffer, &nOffset, 4, pProduct->nTime, EASB_TIME_FIRST, EASB_TIME_LAST);
    EASB_PackValue(pBuffer, &nOffset, 4, pProduct->nGamePlaySeconds, 0, 0xFFFFFFFF);
    EASB_PackValue(pBuffer, &nOffset, 4, pProduct->nOtherSeconds, 0, 0xFFFFFFFF);
    EASB_PackValue(pBuffer, &nOffset, 4, pProduct->nGamesPlayed, 0, 0xFFFFFFFF);
    EASB_PackValue(pBuffer, &nOffset, 4, pProduct->nGamesWon, 0, pProduct->nGamesPlayed);
    EASB_PackValue(pBuffer, &nOffset, 2, pProduct->nStartLevel, 0, EASB_MAX_LEVEL);
    EASB_PackValue(pBuffer, &nOffset, 2, pProduct->nNextUnlockLevel, 0, EASB_MAX_LEVEL + 1);
    EASB_PackValue(pBuffer, &nOffset, 1, pProduct->bValid, 0, 1);
    for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
        pAccomplishment = &pProduct->aAccomplishments[i];
        EASB_PackValue(pBuffer, &nOffset, 2, pAccomplishment->uLanguage, 0, 0xFFFF);
        fn_80129644(pBuffer, &nOffset, (EASB_ACCOMPLISHMENT_NAME_SIZE - 1) * sizeof(u16),
                    pAccomplishment->szName, pAccomplishment->uLanguage);
        EASB_PackValue(pBuffer, &nOffset, 4, pAccomplishment->nTime, EASB_TIME_FIRST, EASB_TIME_LAST);
        if (pAccomplishment->bValid == 1) {
            EASB_PackValue(pBuffer, &nOffset, 1, pAccomplishment->nImportance, 1, EASB_MAX_IMPORTANCE);
        } else {
            EASB_PackValue(pBuffer, &nOffset, 1, 0, 0, 0);
        }
    }
}

// Unpacks a product record from pBuffer (fn_801298FC's layout), ending the names; an
// accomplishment is in use when its nImportance is not 0. uSize is not used.
static void fn_80129B30(EASBProduct* pProduct, u8* pBuffer, u32 uSize) {
    s32 nOffset;
    u32 i;
    EASBAccomplishment* pAccomplishment;

    nOffset = 0;
    memset(pProduct, 0, sizeof(EASBProduct));
    fn_801295D8(pBuffer, &nOffset, EASB_PRODUCT_NAME_SIZE - 1, pProduct->szName);
    pProduct->szName[EASB_PRODUCT_NAME_SIZE - 1] = '\0';
    pProduct->uGamesPlayedTypeLanguage = EASB_UnpackValue(pBuffer, &nOffset, 2, 0, 0xFFFF);
    fn_801296CC(pBuffer, &nOffset, (EASB_GAMES_PLAYED_TYPE_SIZE - 1) * sizeof(u16),
                pProduct->szGamesPlayedType, pProduct->uGamesPlayedTypeLanguage);
    pProduct->szGamesPlayedType[EASB_GAMES_PLAYED_TYPE_SIZE - 1] = 0;
    pProduct->nTime = EASB_UnpackValue(pBuffer, &nOffset, 4, EASB_TIME_FIRST, EASB_TIME_LAST);
    pProduct->nGamePlaySeconds = EASB_UnpackValue(pBuffer, &nOffset, 4, 0, 0xFFFFFFFF);
    pProduct->nOtherSeconds = EASB_UnpackValue(pBuffer, &nOffset, 4, 0, 0xFFFFFFFF);
    pProduct->nGamesPlayed = EASB_UnpackValue(pBuffer, &nOffset, 4, 0, 0xFFFFFFFF);
    pProduct->nGamesWon = EASB_UnpackValue(pBuffer, &nOffset, 4, 0, pProduct->nGamesPlayed);
    pProduct->nStartLevel = EASB_UnpackValue(pBuffer, &nOffset, 2, 0, EASB_MAX_LEVEL);
    pProduct->nNextUnlockLevel = EASB_UnpackValue(pBuffer, &nOffset, 2, 0, EASB_MAX_LEVEL + 1);
    pProduct->bValid = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, 1);
    for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
        pAccomplishment = &pProduct->aAccomplishments[i];
        pAccomplishment->uLanguage = EASB_UnpackValue(pBuffer, &nOffset, 2, 0, 0xFFFF);
        fn_801296CC(pBuffer, &nOffset, (EASB_ACCOMPLISHMENT_NAME_SIZE - 1) * sizeof(u16),
                    pAccomplishment->szName, pAccomplishment->uLanguage);
        pProduct->aAccomplishments[i].szName[EASB_ACCOMPLISHMENT_NAME_SIZE - 1] = 0;
        pAccomplishment->nTime = EASB_UnpackValue(pBuffer, &nOffset, 4, EASB_TIME_FIRST, EASB_TIME_LAST);
        pAccomplishment->nImportance = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, EASB_MAX_IMPORTANCE);
        if (pAccomplishment->nImportance == 0) {
            pAccomplishment->bValid = 0;
        } else {
            pAccomplishment->bValid = 1;
        }
    }
}

// Packs a picture into pBuffer (uSize bytes, cleared first): bLoaded, the colour table as red,
// green, blue, then the pixels.
static void fn_80129D70(EASBImage_t* pImage, u8 bLoaded, u8* pBuffer, u32 uSize) {
    s32 nOffset;
    u32 i;
    u32 j;

    nOffset = 0;
    memset(pBuffer, 0, uSize);
    EASB_PackValue(pBuffer, &nOffset, 1, bLoaded, 0, 1);
    for (i = 0; i < 256; i++) {
        EASB_PackValue(pBuffer, &nOffset, 1, pImage->aColorTable[i * 4 + 2], 0, 0xFF);
        EASB_PackValue(pBuffer, &nOffset, 1, pImage->aColorTable[i * 4 + 1], 0, 0xFF);
        EASB_PackValue(pBuffer, &nOffset, 1, pImage->aColorTable[i * 4 + 0], 0, 0xFF);
    }
    for (j = 0; j < sizeof(pImage->aData); j++) {
        EASB_PackValue(pBuffer, &nOffset, 1, pImage->aData[j], 0, 0xFF);
    }
}

// Unpacks a picture from pBuffer (fn_80129D70's layout); uSize is not used.
static void fn_80129E88(EASBImageSlot* pSlot, u8* pBuffer, u32 uSize) {
    s32 nOffset;
    u32 i;
    u32 j;

    nOffset = 0;
    memset(pSlot, 0, sizeof(EASBImageSlot));
    pSlot->bLoaded = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, 1);
    for (i = 0; i < 256; i++) {
        pSlot->aColorTable[i * 4 + 2] = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, 0xFF);
        pSlot->aColorTable[i * 4 + 1] = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, 0xFF);
        pSlot->aColorTable[i * 4 + 0] = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, 0xFF);
    }
    for (j = 0; j < sizeof(pSlot->aData); j++) {
        pSlot->aData[j] = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, 0xFF);
    }
}

// Adds pAdd into pTotals, keeping nGamesPlayed at least nGamesWon; the record count comes from pAdd, one more
// (up to 250) unless the game already had a record.
static void fn_80129F98(EASBTotals* pTotals, const EASBTotals* pAdd, s32 nSlotKind) {
    pTotals->nGamePlaySeconds = EASB_AddSaturated(pTotals->nGamePlaySeconds, pAdd->nGamePlaySeconds);
    pTotals->nOtherSeconds = EASB_AddSaturated(pTotals->nOtherSeconds, pAdd->nOtherSeconds);
    pTotals->nGamesPlayed = EASB_AddSaturated(pTotals->nGamesPlayed, pAdd->nGamesPlayed);
    pTotals->nGamesWon = EASB_AddSaturated(pTotals->nGamesWon, pAdd->nGamesWon);
    if (pTotals->nGamesWon > pTotals->nGamesPlayed) {
        pTotals->nGamesPlayed = pTotals->nGamesWon;
    }
    pTotals->nProducts = pAdd->nProducts;
    if (nSlotKind != EASB_SLOT_OWN && pTotals->nProducts < 250) {
        pTotals->nProducts++;
    }
}

// Adds pFrom's record into pInto when both are in use: the counters, every valid
// accomplishment (through EASB_AddAccomplishmentAtTime), nImageSlot, nStartLevel and the higher level.
static void fn_8012A050(EASBProduct* pInto, const EASBProduct* pFrom) {
    u32 i;

    if (!pInto->bValid || !pFrom->bValid) return;
    pInto->nGamePlaySeconds = EASB_AddSaturated(pInto->nGamePlaySeconds, pFrom->nGamePlaySeconds);
    pInto->nOtherSeconds = EASB_AddSaturated(pInto->nOtherSeconds, pFrom->nOtherSeconds);
    pInto->nGamesPlayed = EASB_AddSaturated(pInto->nGamesPlayed, pFrom->nGamesPlayed);
    pInto->nGamesWon = EASB_AddSaturated(pInto->nGamesWon, pFrom->nGamesWon);
    if (pInto->nGamesWon > pInto->nGamesPlayed) {
        pInto->nGamesPlayed = pInto->nGamesWon;
    }
    for (i = 0; i < EASB_MAX_ACCOMPLISHMENTS; i++) {
        if (EASB_CheckAccomplishment(&pFrom->aAccomplishments[i]) == EASB_ERROR_NONE) {
            EASB_AddAccomplishmentAtTime(pFrom->aAccomplishments[i].szName,
                                         pFrom->aAccomplishments[i].nImportance,
                                         pFrom->aAccomplishments[i].uLanguage,
                                         pFrom->aAccomplishments[i].nTime);
        }
    }
    pInto->nImageSlot = pFrom->nImageSlot;
    pInto->nStartLevel = pFrom->nStartLevel;
    if (pInto->nNextUnlockLevel < pFrom->nNextUnlockLevel) {
        pInto->nNextUnlockLevel = pFrom->nNextUnlockLevel;
    }
}

// ---- The memory-card steps, through the tag-file library ----
// The Bio file holds a HEAD record (the totals) and a PROD record per product; no operation
// writes an IMAG (picture) record. Each operation (EASBStorageOp) runs as a list of steps; a
// step is called with the process state until it reports EASB_PROCESS_COMPLETE.

#define EASB_TAG_HEAD 0x48454144    // 'HEAD'
#define EASB_TAG_PROD 0x50524F44    // 'PROD'
#define EASB_TAG_IMAG 0x494D4147    // 'IMAG'

// The packed size of each record (fn_80129754, fn_801298FC, fn_80129D70).
#define EASB_HEAD_SIZE 0x11
#define EASB_PROD_SIZE 0x1104
#define EASB_IMAG_SIZE 0x4301

static EASBErrorE fn_8012A4C4(EASBProcessE* peProcess);
EASBErrorE EASB_ErrorFromTagError(TagErrorE eTagError);
static EASBErrorE fn_8012CAA8(SFIOCallbacksT* pCallbacks, SFIODeviceE* pDevices);
static EASBErrorE EASB_UpdateTagFile(EASBProcessE* peProcess);
static EASBErrorE fn_8012CC48(void);

// Checks that the file holds nCount records tagged uTag, each uSize bytes.
static EASBErrorE fn_8012A164(TagFileDescriptorT* pSession, u32 uTag, u32 nCount, u32 uSize) {
    u32 nFound;
    u32 uFound;
    u32 i;

    if (EASB_ErrorFromTagError(TagFileGetNumber(pSession, uTag, &nFound)) != EASB_ERROR_NONE || nFound
        != nCount) {
        return EASB_ERROR_FILE_CORRUPT;
    }
    for (i = 0; i < nCount; i++) {
        if (EASB_ErrorFromTagError(TagFileGetTagSize(pSession, uTag, i, &uFound)) != EASB_ERROR_NONE || uFound
            != uSize) {
            return EASB_ERROR_FILE_CORRUPT;
        }
    }
    return EASB_ERROR_NONE;
}

// Whether the HEAD record or any PROD record is in state nState.
static u8 EASB_IsAnyRecordInState(s32 nState) {
    s32 i;

    if (gpEASBStorage->nHeadState == nState) {
        return 1;
    }
    for (i = 0; i < EASB_MAX_PRODUCTS; i++) {
        if (gpEASBStorage->anProductState[i] == nState) {
            return 1;
        }
    }
    return 0;
}

// Step: opens the Bio file and reads its record map; when that completes, keeps its session and
// marks the file open.
static EASBErrorE fn_8012A2A8(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        eError = EASB_ErrorFromTagError(TagFileOpenStart(EASB_FILE_NAME, SFIO_DEVICE_INVALID,
                                                         SFIO_SORT_ASCENDING));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
        if (eError == EASB_ERROR_NONE && *peProcess == EASB_PROCESS_COMPLETE) {
            eError = EASB_ErrorFromTagError(TagFileGetStorageMediaInfo(&gpEASBStorage->session));
            gpEASBStorage->bFileOpen = 1;
            gpEASBStorage->bCanReopen = 1;
            gpEASBStorage->bOpenedBefore = 1;
        }
    }
    return eError;
}

// Step: reopens the Bio file of the kept session; when that completes, keeps it and marks it open.
static EASBErrorE fn_8012A364(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bCanReopen == 0) {
        return EASB_ERROR_CANNOT_REOPEN;
    }
    if (gpEASBStorage->bOpenedBefore == 0) {
        return EASB_ERROR_CANNOT_REOPEN;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        eError = EASB_ErrorFromTagError(TagFileReopenStart(&gpEASBStorage->session));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
        if (eError == EASB_ERROR_NONE && *peProcess == EASB_PROCESS_COMPLETE) {
            eError = EASB_ErrorFromTagError(TagFileGetStorageMediaInfo(&gpEASBStorage->session));
            gpEASBStorage->bFileOpen = 1;
        }
    }
    return eError;
}

// Step: closes the Bio file.
static EASBErrorE fn_8012A434(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        eError = EASB_ErrorFromTagError(TagFileCloseStart(&gpEASBStorage->session));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (*peProcess == EASB_PROCESS_COMPLETE) {
        gpEASBStorage->bFileOpen = 0;
    }
    return eError;
}

// Step: reads the HEAD record and every PROD record to pick the game's slot: its own record
// (same name) if there is one, else the first empty record, else the oldest record.
static EASBErrorE fn_8012A4C4(EASBProcessE* peProcess) {
    EASBProduct product;
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        memset(&gpEASBStorage->nHeadState, 0, sizeof(gpEASBStorage->nHeadState));
        memset(gpEASBStorage->anProductState, 0, sizeof(gpEASBStorage->anProductState));
        gpEASBStorage->nSlotKind = EASB_SLOT_NONE;
        gpEASBStorage->nSlot = EASB_PRODUCT_NONE;
        gpEASBStorage->nFoundKind = EASB_SLOT_NONE;
        gpEASBStorage->nFoundSlot = EASB_PRODUCT_NONE;
        gpEASBStorage->uOldestTime = EASB_TIME_LAST;
        gpEASBStorage->nRecord = EASB_PRODUCT_NONE;
        eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_HEAD, 0,
                                                         gpEASBStorage->pBuffer, EASB_HEAD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (*peProcess == EASB_PROCESS_COMPLETE && gpEASBStorage->nRecord == EASB_PRODUCT_NONE) {
        if (eError == EASB_ERROR_NONE) {
            gpEASBStorage->nHeadState = 1;
        } else if (eError == EASB_ERROR_SECTION_CORRUPT) {
            gpEASBStorage->nHeadState = 2;
        } else {
            return eError;
        }
        gpEASBStorage->nRecord = 0;
        eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                         gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                         EASB_PROD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_COMPLETE && gpEASBStorage->nRecord != EASB_PRODUCT_NONE) {
        if (eError == EASB_ERROR_NONE) {
            fn_80129B30(&product, gpEASBStorage->pBuffer, gpEASBStorage->uBufferSize);
            gpEASBStorage->anProductState[gpEASBStorage->nRecord] = 1;
        } else if (eError == EASB_ERROR_SECTION_CORRUPT) {
            eError = EASB_ERROR_NONE;
            gpEASBStorage->anProductState[gpEASBStorage->nRecord] = 2;
        } else {
            return eError;
        }
        if (gpEASBStorage->anProductState[gpEASBStorage->nRecord] == 1
            && gpEASBStorage->nFoundKind != EASB_SLOT_OWN) {
            if (product.bValid == 1 && EASB_CompareStrings(product.szName, gpEASBStorage->args.szName, 1)
                == 0) {
                gpEASBStorage->nFoundSlot = gpEASBStorage->nRecord;
                gpEASBStorage->nFoundKind = EASB_SLOT_OWN;
            } else if (product.bValid == 0
                       && (gpEASBStorage->nFoundKind == EASB_SLOT_OLDEST
                           || gpEASBStorage->nFoundKind == EASB_SLOT_NONE)) {
                gpEASBStorage->nFoundSlot = gpEASBStorage->nRecord;
                gpEASBStorage->nFoundKind = EASB_SLOT_EMPTY;
            } else if (product.bValid == 1 && product.nTime <= gpEASBStorage->uOldestTime
                       && gpEASBStorage->nFoundKind != EASB_SLOT_EMPTY) {
                gpEASBStorage->uOldestTime = product.nTime;
                gpEASBStorage->nFoundSlot = gpEASBStorage->nRecord;
                gpEASBStorage->nFoundKind = EASB_SLOT_OLDEST;
            }
        }
        if (gpEASBStorage->nRecord < EASB_MAX_PRODUCTS - 1) {
            gpEASBStorage->nRecord++;
            eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                             gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                             EASB_PROD_SIZE));
            *peProcess = EASB_PROCESS_CONTINUE;
        } else if (gpEASBStorage->nRecord == EASB_MAX_PRODUCTS - 1) {
            gpEASBStorage->nSlot = gpEASBStorage->nFoundSlot;
            gpEASBStorage->nSlotKind = gpEASBStorage->nFoundKind;
        }
    }
    if (*peProcess == EASB_PROCESS_COMPLETE && eError == EASB_ERROR_NONE && EASB_IsAnyRecordInState(2)) {
        eError = EASB_ERROR_SECTION_CORRUPT;
    }
    return eError;
}

// Step: checks the file holds one HEAD record, 25 PROD records and no IMAG record, of the
// packed sizes.
static EASBErrorE fn_8012A848(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        if (eError == EASB_ERROR_NONE) {
            eError = fn_8012A164(&gpEASBStorage->session, EASB_TAG_HEAD, 1, EASB_HEAD_SIZE);
        }
        if (eError == EASB_ERROR_NONE) {
            eError = fn_8012A164(&gpEASBStorage->session, EASB_TAG_PROD, EASB_MAX_PRODUCTS, EASB_PROD_SIZE);
        }
        if (eError == EASB_ERROR_NONE) {
            eError = fn_8012A164(&gpEASBStorage->session, EASB_TAG_IMAG, 0, EASB_IMAG_SIZE);
        }
        *peProcess = EASB_PROCESS_COMPLETE;
    }
    return eError;
}

// Step: sets the totals from the game's record alone (EASB_InitTotals).
static EASBErrorE fn_8012A900(EASBProcessE* peProcess) {
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        EASB_InitTotals(gpEASBStorage->args.pTotals, gpEASBStorage->args.pProduct);
        *peProcess = EASB_PROCESS_COMPLETE;
    }
    return EASB_ERROR_NONE;
}

// Step: reads the HEAD record into the totals.
static EASBErrorE fn_8012A95C(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (gpEASBStorage->nSlot == EASB_PRODUCT_NONE) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        gpEASBStorage->nHeadState = 0;
        eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_HEAD, 0,
                                                         gpEASBStorage->pBuffer, EASB_HEAD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (eError == EASB_ERROR_NONE && *peProcess == EASB_PROCESS_COMPLETE) {
        fn_80129828(&gpEASBStorage->totals, gpEASBStorage->pBuffer, gpEASBStorage->uBufferSize);
        gpEASBStorage->nHeadState = 1;
    } else if (eError == EASB_ERROR_SECTION_CORRUPT && *peProcess == EASB_PROCESS_COMPLETE) {
        gpEASBStorage->nHeadState = 2;
    }
    return eError;
}

// Step: reads the game's PROD record from its slot and merges it into the game's record, with
// the totals; a record with another name is refused. If the slot is not the game's own (nSlotKind),
// only the totals merge and the record takes the slot and, in nStartLevel, the file's level.
static EASBErrorE fn_8012AA7C(EASBProcessE* peProcess) {
    EASBProduct product;
    f32 fProgress;
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (gpEASBStorage->nSlot == EASB_PRODUCT_NONE) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(0)) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(2)) {
        return EASB_ERROR_SECTION_CORRUPT;
    }
    if (gpEASBStorage->nSlotKind != EASB_SLOT_OWN) {
        fn_80129F98(gpEASBStorage->args.pTotals, &gpEASBStorage->totals, gpEASBStorage->nSlotKind);
        gpEASBStorage->args.pProduct->nImageSlot = gpEASBStorage->nSlot;
        eError = EASB_CalcBioLevel(&gpEASBStorage->totals, &gpEASBStorage->args.pProduct->nStartLevel,
                                   &fProgress);
        *peProcess = EASB_PROCESS_COMPLETE;
        return eError;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                         gpEASBStorage->nSlot, gpEASBStorage->pBuffer,
                                                         EASB_PROD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (eError == EASB_ERROR_NONE && *peProcess == EASB_PROCESS_COMPLETE) {
        fn_80129B30(&product, gpEASBStorage->pBuffer, gpEASBStorage->uBufferSize);
        if (product.bValid == 1 && EASB_CompareStrings(product.szName, gpEASBStorage->args.szName, 1) == 0) {
            product.nImageSlot = gpEASBStorage->nSlot;
            fn_80129F98(gpEASBStorage->args.pTotals, &gpEASBStorage->totals, gpEASBStorage->nSlotKind);
            fn_8012A050(gpEASBStorage->args.pProduct, &product);
        } else {
            eError = EASB_ERROR_INVALID_PRODUCT;
        }
    }
    return eError;
}

// Step: reads all 25 PROD records into the records; a corrupt one comes back cleared.
static EASBErrorE fn_8012AC40(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(0)) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        gpEASBStorage->nRecord = 0;
        eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                         gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                         EASB_PROD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (*peProcess == EASB_PROCESS_COMPLETE) {
        if (eError == EASB_ERROR_NONE) {
            fn_80129B30(&gpEASBStorage->args.pProduct[gpEASBStorage->nRecord], gpEASBStorage->pBuffer,
                        gpEASBStorage->uBufferSize);
            gpEASBStorage->args.pProduct[gpEASBStorage->nRecord].nImageSlot = gpEASBStorage->nRecord;
        } else if (eError == EASB_ERROR_SECTION_CORRUPT) {
            memset(&gpEASBStorage->args.pProduct[gpEASBStorage->nRecord], 0, sizeof(EASBProduct));
            eError = EASB_ERROR_NONE;
            gpEASBStorage->args.pProduct[gpEASBStorage->nRecord].bValid = 0;
            gpEASBStorage->anProductState[gpEASBStorage->nRecord] = 2;
        } else {
            return eError;
        }
        if (gpEASBStorage->nRecord < EASB_MAX_PRODUCTS - 1) {
            gpEASBStorage->nRecord++;
            eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                             gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                             EASB_PROD_SIZE));
            *peProcess = EASB_PROCESS_CONTINUE;
        }
    }
    if (*peProcess == EASB_PROCESS_COMPLETE && eError == EASB_ERROR_NONE && EASB_IsAnyRecordInState(2)) {
        eError = EASB_ERROR_SECTION_CORRUPT;
    }
    return eError;
}

// Step: reads all 25 IMAG records into the picture slots; one that reads back corrupt comes back
// cleared; a missing record, no file or no device ends the step with the error.
static EASBErrorE fn_8012AE40(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(0)) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(2)) {
        return EASB_ERROR_SECTION_CORRUPT;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        gpEASBStorage->nRecord = 0;
        eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_IMAG,
                                                         gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                         EASB_IMAG_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (*peProcess == EASB_PROCESS_COMPLETE) {
        if (eError == EASB_ERROR_NONE) {
            fn_80129E88(&gpEASBStorage->args.pImageSlots[gpEASBStorage->nRecord], gpEASBStorage->pBuffer,
                        gpEASBStorage->uBufferSize);
        } else if (eError == EASB_ERROR_NOFILE || eError == EASB_ERROR_NODEVICE) {
            return eError;
        } else {
            memset(&gpEASBStorage->args.pImageSlots[gpEASBStorage->nRecord], 0, sizeof(EASBImageSlot));
            eError = EASB_ERROR_NONE;
            gpEASBStorage->args.pImageSlots[gpEASBStorage->nRecord].bLoaded = 0;
        }
        if (gpEASBStorage->nRecord < EASB_MAX_PRODUCTS - 1) {
            gpEASBStorage->nRecord++;
            eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_IMAG,
                                                             gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                             EASB_IMAG_SIZE));
            *peProcess = EASB_PROCESS_CONTINUE;
        }
    }
    return eError;
}

// Step: writes the totals as the HEAD record.
static EASBErrorE fn_8012B004(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        fn_80129754(gpEASBStorage->args.pTotals, gpEASBStorage->pBuffer, gpEASBStorage->uBufferSize);
        eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_HEAD, 0,
                                                          gpEASBStorage->pBuffer, EASB_HEAD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (*peProcess == EASB_PROCESS_COMPLETE && eError == EASB_ERROR_NONE) {
        gpEASBStorage->nHeadState = 1;
    }
    return eError;
}

// Step: writes the game's picture as the IMAG record of its slot.
static EASBErrorE fn_8012B0D8(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        fn_80129D70(gpEASBStorage->args.pImage, 1, gpEASBStorage->pBuffer, gpEASBStorage->uBufferSize);
        eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_IMAG,
                                                          gpEASBStorage->nSlot, gpEASBStorage->pBuffer,
                                                          EASB_IMAG_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    return eError;
}

// Step: writes the game's record as the PROD record of its slot.
static EASBErrorE fn_8012B190(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        fn_801298FC(gpEASBStorage->args.pProduct, gpEASBStorage->pBuffer, gpEASBStorage->uBufferSize);
        eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                          gpEASBStorage->nSlot, gpEASBStorage->pBuffer,
                                                          EASB_PROD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (*peProcess == EASB_PROCESS_COMPLETE && eError == EASB_ERROR_NONE) {
        gpEASBStorage->nSlotKind = EASB_SLOT_OWN;
        gpEASBStorage->anProductState[gpEASBStorage->nSlot] = 1;
    }
    return eError;
}

// Step: creates the Bio file on the chosen device; when that completes, keeps the session and
// starts with no records read.
static EASBErrorE fn_8012B27C(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 1) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        eError = fn_8016CFF8_SetSaveDescriptor(gpEASBStorage->args.pHeader);
        if (eError == EASB_ERROR_NONE) {
            eError = EASB_ErrorFromTagError(TagFileCreateStart(EASB_FILE_NAME, gpEASBStorage->args.eDevice,
                                                               SFIO_SORT_ASCENDING));
        }
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (eError == EASB_ERROR_NONE && *peProcess == EASB_PROCESS_COMPLETE) {
        eError = EASB_ErrorFromTagError(TagFileGetStorageMediaInfo(&gpEASBStorage->session));
        memset(&gpEASBStorage->nHeadState, 0, sizeof(gpEASBStorage->nHeadState));
        memset(gpEASBStorage->anProductState, 0, sizeof(gpEASBStorage->anProductState));
        gpEASBStorage->nSlotKind = EASB_SLOT_NONE;
        gpEASBStorage->nSlot = EASB_PRODUCT_NONE;
        gpEASBStorage->bOpenedBefore = 1;
        gpEASBStorage->bFileOpen = 0;
        gpEASBStorage->bCanReopen = 1;
    }
    return eError;
}

// Step: deletes the Bio file; when that completes, forgets the session, every record read and
// the game's slot.
static EASBErrorE fn_8012B3B0(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 1) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        eError = EASB_ErrorFromTagError(TagFileDeleteStart(EASB_FILE_NAME, SFIO_DEVICE_INVALID,
                                                           SFIO_SORT_ASCENDING));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
        if (eError == EASB_ERROR_NONE && *peProcess == EASB_PROCESS_COMPLETE) {
            memset(&gpEASBStorage->session, 0, sizeof(TagFileDescriptorT));
            memset(&gpEASBStorage->nHeadState, 0, sizeof(gpEASBStorage->nHeadState));
            memset(gpEASBStorage->anProductState, 0, sizeof(gpEASBStorage->anProductState));
            gpEASBStorage->bFileOpen = 0;
            gpEASBStorage->bCanReopen = 0;
            gpEASBStorage->nSlotKind = EASB_SLOT_NONE;
            gpEASBStorage->nSlot = EASB_PRODUCT_NONE;
        }
    }
    return eError;
}

// Step: reads the HEAD record, then every PROD record, adding each valid record into the
// totals. A corrupt record is marked (state 2) and skipped.
static EASBErrorE fn_8012B4C0(EASBProcessE* peProcess) {
    EASBProduct product;
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        memset(&gpEASBStorage->nHeadState, 0, sizeof(gpEASBStorage->nHeadState));
        memset(gpEASBStorage->anProductState, 0, sizeof(gpEASBStorage->anProductState));
        memset(&gpEASBStorage->totals, 0, sizeof(EASBTotals));
        gpEASBStorage->nRecord = EASB_PRODUCT_NONE;
        eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_HEAD, 0,
                                                         gpEASBStorage->pBuffer, EASB_HEAD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (*peProcess == EASB_PROCESS_COMPLETE && gpEASBStorage->nRecord == EASB_PRODUCT_NONE) {
        if (eError == EASB_ERROR_NONE) {
            gpEASBStorage->nHeadState = 1;
        } else if (eError == EASB_ERROR_SECTION_CORRUPT) {
            gpEASBStorage->nHeadState = 2;
        } else {
            return eError;
        }
        gpEASBStorage->nRecord = 0;
        eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                         gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                         EASB_PROD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_COMPLETE && gpEASBStorage->nRecord != EASB_PRODUCT_NONE) {
        if (eError == EASB_ERROR_NONE) {
            fn_80129B30(&product, gpEASBStorage->pBuffer, gpEASBStorage->uBufferSize);
            gpEASBStorage->anProductState[gpEASBStorage->nRecord] = 1;
            fn_80128580(&gpEASBStorage->totals, &product);
        } else if (eError == EASB_ERROR_SECTION_CORRUPT) {
            eError = EASB_ERROR_NONE;
            gpEASBStorage->anProductState[gpEASBStorage->nRecord] = 2;
        } else {
            return eError;
        }
        if (gpEASBStorage->nRecord < EASB_MAX_PRODUCTS - 1) {
            gpEASBStorage->nRecord++;
            eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                             gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                             EASB_PROD_SIZE));
            *peProcess = EASB_PROCESS_CONTINUE;
        }
    }
    return eError;
}

// Step: rewrites the records marked corrupt: the HEAD record from the totals, a PROD record
// empty.
static EASBErrorE fn_8012B708(EASBProcessE* peProcess) {
    EASBErrorE eError;
    u8 nNext;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(0)) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        gpEASBStorage->nRecord = EASB_PRODUCT_NONE;
        if (gpEASBStorage->nHeadState == 2) {
            fn_80129754(&gpEASBStorage->totals, gpEASBStorage->pBuffer, gpEASBStorage->uBufferSize);
            eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_HEAD, 0,
                                                              gpEASBStorage->pBuffer, EASB_HEAD_SIZE));
            *peProcess = EASB_PROCESS_CONTINUE;
        } else {
            *peProcess = EASB_PROCESS_COMPLETE;
        }
        if (*peProcess == EASB_PROCESS_NONE) {
            *peProcess = EASB_PROCESS_COMPLETE;
        }
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (*peProcess == EASB_PROCESS_COMPLETE && eError == EASB_ERROR_NONE) {
        nNext = gpEASBStorage->nRecord;
        if (nNext == EASB_PRODUCT_NONE) {
            gpEASBStorage->nHeadState = 1;
            nNext = 0;
        } else {
            gpEASBStorage->anProductState[nNext] = 1;
            nNext++;
        }
        gpEASBStorage->nRecord = nNext;
        while (gpEASBStorage->nRecord < EASB_MAX_PRODUCTS) {
            if (gpEASBStorage->anProductState[gpEASBStorage->nRecord] == 2) {
                memset(gpEASBStorage->pBuffer, 0, EASB_PROD_SIZE);
                eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                                  gpEASBStorage->nRecord,
                                                                  gpEASBStorage->pBuffer, EASB_PROD_SIZE));
                *peProcess = EASB_PROCESS_CONTINUE;
                break;
            }
            gpEASBStorage->nRecord++;
        }
    }
    return eError;
}

// Step: rewrites the PROD records marked corrupt, the game's own from its record and the
// others empty.
static EASBErrorE fn_8012B8E4(EASBProcessE* peProcess) {
    EASBErrorE eError;
    u8 nNext;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(0)) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (*peProcess == EASB_PROCESS_NONE
        || (*peProcess == EASB_PROCESS_COMPLETE && eError == EASB_ERROR_NONE)) {
        if (*peProcess == EASB_PROCESS_NONE) {
            nNext = 0;
        } else {
            nNext = gpEASBStorage->nRecord;
            gpEASBStorage->anProductState[gpEASBStorage->nRecord] = 1;
            nNext++;
        }
        gpEASBStorage->nRecord = nNext;
        while (gpEASBStorage->nRecord < EASB_MAX_PRODUCTS) {
            if (gpEASBStorage->anProductState[gpEASBStorage->nRecord] == 2) {
                if (gpEASBStorage->nRecord == gpEASBStorage->nSlot) {
                    fn_801298FC(gpEASBStorage->args.pProduct, gpEASBStorage->pBuffer,
                                gpEASBStorage->uBufferSize);
                } else {
                    memset(gpEASBStorage->pBuffer, 0, EASB_PROD_SIZE);
                }
                eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                                  gpEASBStorage->nRecord,
                                                                  gpEASBStorage->pBuffer, EASB_PROD_SIZE));
                *peProcess = EASB_PROCESS_CONTINUE;
                break;
            }
            gpEASBStorage->nRecord++;
        }
    }
    return eError;
}

// Step: writes the 25 PROD records of a new file: the game's record in slot 0, the others
// empty.
static EASBErrorE fn_8012BA58(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        memset(gpEASBStorage->anProductState, 0, sizeof(gpEASBStorage->anProductState));
        fn_801298FC(gpEASBStorage->args.pProduct, gpEASBStorage->pBuffer, gpEASBStorage->uBufferSize);
        gpEASBStorage->nRecord = 0;
        eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                          gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                          EASB_PROD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (eError == EASB_ERROR_NONE && *peProcess == EASB_PROCESS_COMPLETE) {
        gpEASBStorage->anProductState[gpEASBStorage->nRecord] = 1;
        if (gpEASBStorage->nRecord == 0) {
            gpEASBStorage->nSlotKind = EASB_SLOT_OWN;
            gpEASBStorage->nSlot = 0;
        }
        if (gpEASBStorage->nRecord < EASB_MAX_PRODUCTS - 1) {
            gpEASBStorage->nRecord++;
            memset(gpEASBStorage->pBuffer, 0, EASB_PROD_SIZE);
            eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                              gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                              EASB_PROD_SIZE));
            *peProcess = EASB_PROCESS_CONTINUE;
        }
    }
    return eError;
}

// Step: writes 25 IMAG records: the game's picture in slot 0, the others empty. No operation
// lists this step.
static EASBErrorE fn_8012BBD8(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        fn_80129D70(gpEASBStorage->args.pImage, 1, gpEASBStorage->pBuffer, gpEASBStorage->uBufferSize);
        gpEASBStorage->nRecord = 0;
        eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_IMAG,
                                                          gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                          EASB_IMAG_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (eError == EASB_ERROR_NONE && *peProcess == EASB_PROCESS_COMPLETE) {
        if (gpEASBStorage->nRecord < EASB_MAX_PRODUCTS - 1) {
            gpEASBStorage->nRecord++;
            memset(gpEASBStorage->pBuffer, 0, EASB_IMAG_SIZE);
            eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_IMAG,
                                                              gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                              EASB_IMAG_SIZE));
            *peProcess = EASB_PROCESS_CONTINUE;
        }
    }
    return eError;
}

// Starts the storage code: the state, with no file, slot or operation, and a copy of the
// memory-card callbacks.
EASBErrorE EASB_StorageInit(u32 uHeapID, SFIOCallbacksT* pCallbacks) {
    if (gpEASBStorage != NULL) {
        return EASB_ERROR_INITIALIZED;
    }
    gpEASBStorage = TibExtMemAlloc(uHeapID, sizeof(EASBStorage), 4);
    if (gpEASBStorage == NULL) {
        return EASB_ERROR_OUT_OF_MEMORY;
    }
    memset(gpEASBStorage, 0, sizeof(EASBStorage));
    gpEASBStorage->uHeapID = uHeapID;
    gpEASBStorage->bOpenedBefore = 0;
    gpEASBStorage->bFileOpen = 0;
    gpEASBStorage->bCanReopen = 0;
    gpEASBStorage->nOperation = EASB_OPERATION_NONE;
    gpEASBStorage->eStepProcess = EASB_PROCESS_NONE;
    gpEASBStorage->pnSteps = NULL;
    gpEASBStorage->nSlotKind = EASB_SLOT_NONE;
    gpEASBStorage->nSlot = EASB_PRODUCT_NONE;
    gpEASBStorage->pBuffer = NULL;
    memset(&gpEASBStorage->nHeadState, 0, sizeof(gpEASBStorage->nHeadState));
    memset(gpEASBStorage->anProductState, 0, sizeof(gpEASBStorage->anProductState));
    // The buffer holds the biggest record.
    gpEASBStorage->uBufferSize = EASB_HEAD_SIZE;
    if (gpEASBStorage->uBufferSize < EASB_PROD_SIZE) {
        gpEASBStorage->uBufferSize = EASB_PROD_SIZE;
    }
    if (gpEASBStorage->uBufferSize < EASB_IMAG_SIZE) {
        gpEASBStorage->uBufferSize = EASB_IMAG_SIZE;
    }
    gpEASBStorage->callbacks = *pCallbacks;
    return EASB_ERROR_NONE;
}

// Stops the storage code; not while the file is open.
EASBErrorE EASB_StorageShutdown(void) {
    EASBErrorE eError;

    if (gpEASBStorage == NULL) {
        return EASB_ERROR_NOT_INITIALIZED;
    }
    if (gpEASBStorage->bFileOpen == 1) {
        return EASB_ERROR_FILE_OPEN;
    }
    if (gpEASBStorage->pBuffer != NULL) {
        eError = EASB_ErrorFromTagError(TagFileFree(gpEASBStorage->pBuffer, gpEASBStorage->uHeapID,
                                                    gpEASBStorage->uBufferSize, TAG_MODE_ANY));
        gpEASBStorage->pBuffer = NULL;
    } else {
        eError = EASB_ERROR_NONE;
    }
    TibExtMemFree(gpEASBStorage->uHeapID, gpEASBStorage, sizeof(EASBStorage), 4);
    gpEASBStorage = NULL;
    return eError;
}

// Starts operation nOperation with pArgs, first starting the tag-file library if it needs it.
static EASBErrorE EASB_StartOperation(s32 nOperation, EASBStorageArgs* pArgs) {
    SFIODeviceE aDevices[2] = {SFIO_DEVICE_FIRST, SFIO_DEVICE_INVALID};
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (gpEASBStorage->nOperation == EASB_OPERATION_NONE) {
        if (gEASBStorageOps[nOperation].bStartTagFile) {
            eError = fn_8012CAA8(&gpEASBStorage->callbacks, aDevices);
        }
        if (eError == EASB_ERROR_NONE) {
            gpEASBStorage->nOperation = nOperation;
            gpEASBStorage->eStepProcess = EASB_PROCESS_NONE;
            gpEASBStorage->pnSteps = gEASBStorageOps[nOperation].anSteps;
            gpEASBStorage->nResult = EASB_ERROR_NONE;
            gpEASBStorage->nLastOperation = EASB_OPERATION_NONE;
            if (gpEASBStorage->nOperation != EASB_OPERATION_ERROR) {
                memcpy(&gpEASBStorage->session, &gpEASBStorage->savedSession, sizeof(TagFileDescriptorT));
            }
            gpEASBStorage->nRecord = 0;
            memcpy(&gpEASBStorage->args, pArgs, sizeof(EASBStorageArgs));
        }
    } else {
        eError = EASB_ERROR_PROCESS_IN_PROGRESS;
    }
    return eError;
}

// Ends operation nOperation, shutting the tag-file library down if the table says so. After the
// clean-up operation (EASB_OPERATION_ERROR) the result is the failed operation's error.
static EASBErrorE fn_8012C03C(s32 nOperation) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (nOperation == gpEASBStorage->nOperation) {
        gpEASBStorage->nOperation = EASB_OPERATION_NONE;
        gpEASBStorage->eStepProcess = EASB_PROCESS_NONE;
        gpEASBStorage->pnSteps = NULL;
        gpEASBStorage->nRecord = 0;
        if (gEASBStorageOps[nOperation].bStopTagFile) {
            eError = fn_8012CC48();
            gpEASBStorage->bFileOpen = 0;
        }
        if (nOperation == EASB_OPERATION_ERROR) {
            if (gpEASBStorage->nLastOperation == EASB_OPERATION_CREATE
                || gpEASBStorage->nLastOperation == EASB_OPERATION_OPEN) {
                memset(&gpEASBStorage->session, 0, sizeof(TagFileDescriptorT));
                gpEASBStorage->bFileOpen = 0;
                gpEASBStorage->bOpenedBefore = 0;
                gpEASBStorage->bCanReopen = 0;
                gpEASBStorage->nSlotKind = EASB_SLOT_NONE;
                gpEASBStorage->nSlot = EASB_PRODUCT_NONE;
            }
            eError = gpEASBStorage->nResult;
        } else if (nOperation == EASB_OPERATION_REPAIR) {
            gpEASBStorage->bFileOpen = 0;
            gpEASBStorage->bOpenedBefore = 0;
            gpEASBStorage->bCanReopen = 0;
            gpEASBStorage->nSlotKind = EASB_SLOT_NONE;
            gpEASBStorage->nSlot = EASB_PRODUCT_NONE;
        } else {
            memcpy(&gpEASBStorage->savedSession, &gpEASBStorage->session, sizeof(TagFileDescriptorT));
        }
    } else if (gpEASBStorage->nOperation == EASB_OPERATION_NONE) {
        eError = EASB_ERROR_NO_PROCESS_IN_PROGRESS;
    } else {
        eError = EASB_ERROR_PROCESS_IN_PROGRESS;
    }
    return eError;
}

// After a step fails. An error of the file library (TAG_ERROR_SFIO_*) in a create, open or reopen, and
// any error in a close or the clean-up itself, ends the operation there; any other failure starts
// the clean-up operation, which later returns the error.
static void fn_8012C1AC(EASBErrorE* peError, EASBProcessE* peProcess) {
    EASBStorageArgs args;
    s32 nOperation;
    u8 bCleanUp;

    nOperation = gpEASBStorage->nOperation;
    if (nOperation == EASB_OPERATION_NONE) {
        return;
    }
    if (nOperation != EASB_OPERATION_ERROR && nOperation != EASB_OPERATION_CLOSE) {
        if (nOperation == EASB_OPERATION_CREATE || nOperation == EASB_OPERATION_OPEN
            || nOperation == EASB_OPERATION_REOPEN) {
            if (gpEASBStorage->nLastError < TAG_ERROR_SFIOFIRST ||
                gpEASBStorage->nLastError > TAG_ERROR_SFIO_INTERNAL) {
                bCleanUp = 1;
            } else {
                bCleanUp = 0;
            }
        } else {
            bCleanUp = 1;
        }
    } else {
        bCleanUp = 0;
    }
    if (bCleanUp == 1) {
        gpEASBStorage->nOperation = EASB_OPERATION_NONE;
        memset(&args, 0, sizeof(EASBStorageArgs));
        EASB_StartOperation(EASB_OPERATION_ERROR, &args);
        *peProcess = EASB_PROCESS_CONTINUE;
        gpEASBStorage->nLastOperation = nOperation;
        gpEASBStorage->nResult = *peError;
        *peError = EASB_ERROR_NONE;
        return;
    }
    *peProcess = EASB_PROCESS_COMPLETE;
    gpEASBStorage->nOperation = EASB_OPERATION_NONE;
    gpEASBStorage->eStepProcess = EASB_PROCESS_NONE;
    gpEASBStorage->pnSteps = NULL;
    gpEASBStorage->nRecord = 0;
    if (gEASBStorageOps[nOperation].bStartTagFile || gEASBStorageOps[nOperation].bStopTagFile) {
        if (TagFileIsInitialized()) {
            fn_8012CC48();
        }
        gpEASBStorage->bFileOpen = 0;
    }
    if (nOperation == EASB_OPERATION_ERROR) {
        if (gpEASBStorage->nLastOperation == EASB_OPERATION_CREATE
            || gpEASBStorage->nLastOperation == EASB_OPERATION_OPEN) {
            memset(&gpEASBStorage->session, 0, sizeof(TagFileDescriptorT));
            gpEASBStorage->bFileOpen = 0;
            gpEASBStorage->bOpenedBefore = 0;
            gpEASBStorage->bCanReopen = 0;
            gpEASBStorage->nSlotKind = EASB_SLOT_NONE;
            gpEASBStorage->nSlot = EASB_PRODUCT_NONE;
        }
        *peError = gpEASBStorage->nResult;
    }
}

// Runs the current operation's step once. *peProcess says whether the operation goes on,
// *pnOperation which operation it is.
EASBErrorE EASB_StorageUpdate(EASBProcessE* peProcess, s32* pnOperation) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (gpEASBStorage->nOperation != EASB_OPERATION_NONE && gpEASBStorage->pnSteps == NULL) {
        return EASB_ERROR_INTERNAL;
    }
    *pnOperation = gpEASBStorage->nOperation;
    if (gpEASBStorage->nOperation == EASB_OPERATION_NONE) {
        *peProcess = EASB_PROCESS_NONE;
        return EASB_ERROR_NONE;
    }
    switch (*gpEASBStorage->pnSteps) {
    case 0:
        eError = fn_8012A2A8(&gpEASBStorage->eStepProcess);
        break;
    case 1:
        eError = fn_8012A364(&gpEASBStorage->eStepProcess);
        break;
    case 2:
        eError = fn_8012A434(&gpEASBStorage->eStepProcess);
        break;
    case 3:
        eError = fn_8012A4C4(&gpEASBStorage->eStepProcess);
        break;
    case 4:
        eError = fn_8012A95C(&gpEASBStorage->eStepProcess);
        break;
    case 5:
        eError = fn_8012AA7C(&gpEASBStorage->eStepProcess);
        break;
    case 6:
        eError = fn_8012AC40(&gpEASBStorage->eStepProcess);
        break;
    case 9:
        eError = fn_8012B190(&gpEASBStorage->eStepProcess);
        break;
    case 7:
        eError = fn_8012AE40(&gpEASBStorage->eStepProcess);
        break;
    case 10:
        eError = fn_8012B0D8(&gpEASBStorage->eStepProcess);
        break;
    case 8:
        eError = fn_8012B004(&gpEASBStorage->eStepProcess);
        break;
    case 11:
        eError = fn_8012B27C(&gpEASBStorage->eStepProcess);
        break;
    case 12:
        eError = fn_8012A900(&gpEASBStorage->eStepProcess);
        break;
    case 15:
        eError = fn_8012B3B0(&gpEASBStorage->eStepProcess);
        break;
    case 17:
        eError = fn_8012B4C0(&gpEASBStorage->eStepProcess);
        break;
    case 18:
        eError = fn_8012B708(&gpEASBStorage->eStepProcess);
        break;
    case 19:
        eError = fn_8012B8E4(&gpEASBStorage->eStepProcess);
        break;
    case 13:
        eError = fn_8012BA58(&gpEASBStorage->eStepProcess);
        break;
    case 14:
        eError = fn_8012BBD8(&gpEASBStorage->eStepProcess);
        break;
    case 16:
        eError = fn_8012A848(&gpEASBStorage->eStepProcess);
        break;
    default:
        eError = EASB_ERROR_UNKNOWN;
        break;
    }
    *peProcess = gpEASBStorage->eStepProcess;
    if (gpEASBStorage->eStepProcess == EASB_PROCESS_COMPLETE && eError == EASB_ERROR_NONE) {
        gpEASBStorage->pnSteps++;
        if (*gpEASBStorage->pnSteps != EASB_STEP_END) {
            gpEASBStorage->eStepProcess = EASB_PROCESS_NONE;
            *peProcess = EASB_PROCESS_CONTINUE;
        } else {
            eError = fn_8012C03C(gpEASBStorage->nOperation);
        }
    }
    if (eError != EASB_ERROR_NONE) {
        fn_8012C1AC(&eError, peProcess);
    }
    return eError;
}

// Opens the Bio file (EASB_OpenFile): EASB_OPERATION_OPEN when no file has been opened yet, else
// EASB_OPERATION_REOPEN, which needs bCanReopen.
EASBErrorE EASB_StartOpen(EASBTotals* pTotals, EASBProduct* pProduct, char* szName) {
    EASBStorageArgs args;

    memset(&args, 0, sizeof(EASBStorageArgs));
    if (gpEASBStorage->bOpenedBefore == 0) {
        gpEASBStorage->nSlot = EASB_PRODUCT_NONE;
        args.pTotals = pTotals;
        args.pProduct = pProduct;
        args.szName = szName;
        return EASB_StartOperation(EASB_OPERATION_OPEN, &args);
    }
    if (gpEASBStorage->bCanReopen == 0) {
        return EASB_ERROR_CANNOT_REOPEN;
    }
    return EASB_StartOperation(EASB_OPERATION_REOPEN, &args);
}

EASBErrorE EASB_StartClose(void) {
    EASBStorageArgs args;

    memset(&args, 0, sizeof(EASBStorageArgs));
    return EASB_StartOperation(EASB_OPERATION_CLOSE, &args);
}

// Creates the Bio file on eDevice.
EASBErrorE EASB_StartCreate(EASBTotals* pTotals, EASBProduct* pProduct, int eDevice, void* pHeader,
                            EASBImage_t* pImage) {
    EASBStorageArgs args;

    memset(&args, 0, sizeof(EASBStorageArgs));
    args.pTotals = pTotals;
    args.pProduct = pProduct;
    args.eDevice = eDevice;
    args.pHeader = pHeader;
    args.pImage = pImage;
    return EASB_StartOperation(EASB_OPERATION_CREATE, &args);
}

EASBErrorE EASB_StartDelete(void) {
    EASBStorageArgs args;

    memset(&args, 0, sizeof(EASBStorageArgs));
    return EASB_StartOperation(EASB_OPERATION_DELETE, &args);
}

EASBErrorE EASB_StartLoadProducts(EASBProduct* pProducts) {
    EASBStorageArgs args;

    memset(&args, 0, sizeof(EASBStorageArgs));
    args.pProduct = pProducts;
    return EASB_StartOperation(EASB_OPERATION_LOAD_PRODUCTS, &args);
}

// Saves the totals and the game's record; not without a slot for the game.
EASBErrorE EASB_StartSave(EASBTotals* pTotals, EASBProduct* pProduct, EASBImage_t* pImage) {
    EASBStorageArgs args;

    if (gpEASBStorage->nSlot >= EASB_MAX_PRODUCTS) {
        return EASB_ERROR_INVALID_PRODUCT;
    }
    memset(&args, 0, sizeof(EASBStorageArgs));
    args.pTotals = pTotals;
    args.pProduct = pProduct;
    args.pImage = pImage;
    return EASB_StartOperation(EASB_OPERATION_SAVE, &args);
}

u8 EASB_IsFileOpen(void) {
    return gpEASBStorage->bFileOpen;
}

u8 EASB_CanReopen(void) {
    return gpEASBStorage->bCanReopen;
}

EASBErrorE EASB_GetSlot(u8* pnSlot) {
    if (pnSlot == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage == NULL) {
        return EASB_ERROR_NOT_INITIALIZED;
    }
    *pnSlot = gpEASBStorage->nSlot;
    return EASB_ERROR_NONE;
}

EASBErrorE EASB_GetStorageSlotKind(u32* pOut) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (pOut == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage == NULL) {
        return EASB_ERROR_NOT_INITIALIZED;
    }
    *pOut = gpEASBStorage->nSlotKind;
    if ((s32)*pOut == 0) {  // fake match: the original compares signed (cmpwi)
        eError = EASB_ERROR_NOFILE;
    }
    return eError;
}

// The size of the Bio file: a HEAD record and 25 PROD records as the tag file pads them; with
// bCard set, what that takes on the card (fn_8017124C, which reads only the sizes it is given).
EASBErrorE fn_8012C8D0(u32* puSize, u8 bCard) {
    u32 uRecordSize;
    u32 uEntries;
    SFIOSystemDataT desc;
    u32 i;

    *puSize = 0;
    TagFileCalculateDataSize(EASB_HEAD_SIZE, &uRecordSize);
    *puSize += uRecordSize;
    for (i = 0; i < EASB_MAX_PRODUCTS; i++) {
        TagFileCalculateDataSize(EASB_PROD_SIZE, &uRecordSize);
        *puSize += uRecordSize;
    }
    if (bCard == 1) {
        desc.uNumBytesData = *puSize;
        desc.uNumBytesIcon = SFIO_HEADER_SIZE;
        fn_8017124C(&desc, puSize, &uEntries);
    }
    return EASB_ERROR_NONE;
}

// The EASB error for a tag-file library error; the library's own code is kept for later.
EASBErrorE EASB_ErrorFromTagError(TagErrorE eTagError) {
    EASBErrorE eError;

    switch (eTagError) {
    case TAG_ERROR_NONE:
        eError = EASB_ERROR_NONE;
        break;
    case TAG_ERROR_INITIALIZED:
        eError = EASB_ERROR_INITIALIZED;
        break;
    case TAG_ERROR_NOTINITIALIZED:
        eError = EASB_ERROR_NOT_INITIALIZED;
        break;
    case TAG_ERROR_INVALIDPARAMETERS:
        eError = EASB_ERROR_INVALID_PARAMETERS;
        break;
    case TAG_ERROR_OUTOFMEMORY:
    case TAG_ERROR_SFIO_OUTOFMEMORY:
        eError = EASB_ERROR_OUT_OF_MEMORY;
        break;
    case TAG_ERROR_SFIO_NOFILE:
        eError = EASB_ERROR_NOFILE;
        break;
    case TAG_ERROR_SFIO_NODEVICE:
        eError = EASB_ERROR_NODEVICE;
        break;
    case TAG_ERROR_SFIO_NOTENOUGHSPACE:
        eError = EASB_ERROR_NOT_ENOUGH_SPACE;
        break;
    case TAG_ERROR_IDMISMATCH:
        eError = EASB_ERROR_WRONG_FILE;
        break;
    case TAG_ERROR_SFIO_FILEALREADYEXISTS:
        eError = EASB_ERROR_FILE_EXISTS;
        break;
    case TAG_ERROR_INVALIDCHECKSUM:
        eError = EASB_ERROR_SECTION_CORRUPT;
        break;
    case TAG_ERROR_EOF:
    case TAG_ERROR_TAGNOTFOUND:
    case TAG_ERROR_SFIO_RESULTOUTOFRANGE:
        eError = EASB_ERROR_FILE_CORRUPT;
        break;
    default:
        eError = EASB_ERROR_UNKNOWN;
        break;
    }
    gpEASBStorage->nLastError = eTagError;
    return eError;
}

// Starts the tag-file library with the memory-card callbacks and the cipher (keyed with EA's
// copyright line), and allocates the record buffer.
static EASBErrorE fn_8012CAA8(SFIOCallbacksT* pCallbacks, SFIODeviceE* pDevices) {
    char szKey[] = "Copyright Electronic Arts";
    TagFileParamsT params;
    EASBErrorE eError;
    TagErrorE eTagError;

    params.uMaxTags = 1 + EASB_MAX_PRODUCTS;
    params.pDeviceList = pDevices;
    params.pCallbacks = pCallbacks;
    params.pKey = szKey;
    params.uKeySize = sizeof(szKey);
    params.pCrypt = CryptXORQueryType();
    params.uMemID = gpEASBStorage->uHeapID;
    eError = EASB_ErrorFromTagError(TagFileInit(&params));
    if (eError == EASB_ERROR_NONE && gpEASBStorage->pBuffer == NULL) {
        eTagError = TagFileAlloc((void**)&gpEASBStorage->pBuffer, gpEASBStorage->uHeapID,
                                 gpEASBStorage->uBufferSize, TAG_MODE_ANY);
        if (eTagError == TAG_ERROR_NONE) {
            if (gpEASBStorage->pBuffer == NULL) {
                eError = EASB_ERROR_OUT_OF_MEMORY;
            } else {
                eError = EASB_ErrorFromTagError(eTagError);
            }
        } else {
            eError = EASB_ErrorFromTagError(eTagError);
        }
    }
    return eError;
}

// Runs the tag-file library's current operation once: *peProcess becomes where it has got to,
// or EASB_PROCESS_COMPLETE on an error.
static EASBErrorE EASB_UpdateTagFile(EASBProcessE* peProcess) {
    SFIOProcessE eSFIOProcess;
    int nResult;
    EASBProcessE eProcess;
    EASBErrorE eError;

    eProcess = EASB_PROCESS_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    eError = EASB_ErrorFromTagError(TagFileProcess(&eSFIOProcess, &nResult));
    if (eError == EASB_ERROR_NONE) {
        switch (eSFIOProcess) {
        case SFIO_PROCESS_NONE:
            eProcess = EASB_PROCESS_NONE;
            break;
        case SFIO_PROCESS_CONTINUE:
            eProcess = EASB_PROCESS_CONTINUE;
            break;
        case SFIO_PROCESS_COMPLETE:
            eProcess = EASB_PROCESS_COMPLETE;
            break;
        default:
            eError = EASB_ERROR_UNKNOWN;
            break;
        }
    }
    *peProcess = eProcess;
    if (eError != EASB_ERROR_NONE) {
        *peProcess = EASB_PROCESS_COMPLETE;
    }
    return eError;
}

// Frees the record buffer and shuts the tag-file library down.
static EASBErrorE fn_8012CC48(void) {
    TagErrorE eTagError;
    EASBErrorE eError;

    eTagError = TAG_ERROR_NONE;
    if (gpEASBStorage->pBuffer != NULL) {
        eTagError = TagFileFree(gpEASBStorage->pBuffer, gpEASBStorage->uHeapID, gpEASBStorage->uBufferSize,
                                TAG_MODE_ANY);
        eError = EASB_ErrorFromTagError(eTagError);
        gpEASBStorage->pBuffer = NULL;
    } else {
        eError = EASB_ERROR_UNKNOWN;
    }
    if (eError == EASB_ERROR_NONE) {
        // The shutdown's own error is dropped: the free's is converted again.
        TagFileShutdown();
        eError = EASB_ErrorFromTagError(eTagError);
    }
    return eError;
}

s32 EASB_GetFailedOperation(void) {
    return gpEASBStorage->nLastOperation;
}

void fn_8012CCCC(int uHandle) {
    gpEASBStorage->session.SFIODesc.iHandle = uHandle;
}
