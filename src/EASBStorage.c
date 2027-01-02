// EASBStorage.c: the lower half of the EA Sports Bio library, under EASB.c's public calls. It checks, sorts
// and packs the games' records, works out the Bio's level, and runs the memory-card operations on the Bio
// file, one step at a time (gpEASBStorage).

#include "core/easb.h"
#include "platform.h"

// Each storage operation's steps, and whether the tag-file library is started before them and shut down
// after.
EASBStorageOp gEASBStorageOps[EASB_OPERATION_NONE + 1] = {
    { EASB_OPERATION_CREATE, 1, 1, {0, 0},
      {EASB_STEP_CREATE, EASB_STEP_OPEN, EASB_STEP_INIT_TOTALS, EASB_STEP_WRITE_TOTALS,
       EASB_STEP_WRITE_NEW_PRODUCTS, EASB_STEP_CLOSE, EASB_STEP_END} },
    { EASB_OPERATION_DELETE, 1, 1, {0, 0}, {EASB_STEP_DELETE, EASB_STEP_END} },
    { EASB_OPERATION_REPAIR, 1, 1, {0, 0},
      {EASB_STEP_OPEN, EASB_STEP_CHECK_RECORDS, EASB_STEP_RECOUNT_TOTALS,
       EASB_STEP_REPAIR_TOTALS_AND_PRODUCTS, EASB_STEP_CLOSE, EASB_STEP_END} },
    { EASB_OPERATION_REOPEN_REPAIR, 1, 1, {0, 0},
      {EASB_STEP_REOPEN, EASB_STEP_CHECK_RECORDS, EASB_STEP_RECOUNT_TOTALS, EASB_STEP_REPAIR_PRODUCTS,
       EASB_STEP_CLOSE, EASB_STEP_END} },
    { EASB_OPERATION_OPEN, 1, 0, {0, 0},
      {EASB_STEP_OPEN, EASB_STEP_CHECK_RECORDS, EASB_STEP_FIND_SLOT, EASB_STEP_READ_TOTALS,
       EASB_STEP_MERGE_PRODUCT, EASB_STEP_END} },
    { EASB_OPERATION_REOPEN, 1, 0, {0, 0}, {EASB_STEP_REOPEN, EASB_STEP_CHECK_RECORDS, EASB_STEP_END} },
    { EASB_OPERATION_CLOSE, 0, 1, {0, 0}, {EASB_STEP_CLOSE, EASB_STEP_END} },
    { EASB_OPERATION_SAVE, 0, 0, {0, 0}, {EASB_STEP_WRITE_TOTALS, EASB_STEP_WRITE_PRODUCT, EASB_STEP_END} },
    { EASB_OPERATION_LOAD_PRODUCTS, 0, 0, {0, 0}, {EASB_STEP_READ_PRODUCTS, EASB_STEP_END} },
    { EASB_OPERATION_LOAD_IMAGES, 0, 0, {0, 0}, {EASB_STEP_READ_IMAGES, EASB_STEP_END} },
    { EASB_OPERATION_ERROR, 0, 1, {0, 0}, {EASB_STEP_CLOSE, EASB_STEP_END} },
    { EASB_OPERATION_NONE, 0, 0, {0, 0}, {EASB_STEP_END} },
};

EASBStorage* gpEASBStorage;

// The upper-case form of a-z; other characters stay as they are.
#define EASB_TO_UPPER(c) (((c) >= 'a' && (c) <= 'z') ? (c) - ('a' - 'A') : (c))

static EASBErrorE EASB_CheckString(char* szText, u32 nSize, u32* pnLength);
static s32 EASB_CompareWideStrings(u16* szA, u16* szB);

// The order of product records (EASB_SortProducts): valid records first, then the most recently
// updated, then by name, ignoring case. Negative when pA goes first.
static s32 EASB_CompareProducts(EASBProduct* pA, EASBProduct* pB) {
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
// by time) the more important, then the more recent, then by name from Z to A. Negative when pA goes first.
static s32 EASB_CompareAccomplishments(EASBAccomplishment* pA, EASBAccomplishment* pB,
                                       EASBSortAccomplishmentE eSort) {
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
    } else if (EASB_CompareWideStrings(pA->szName, pB->szName) > 0) {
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

static u8 EASB_IsLeapYear(u32 nYear) {
    if ((nYear & 3) || (nYear % 100 == 0 && nYear % 400 != 0)) {
        return 0;
    }
    return 1;
}

// Checks a product record: it is in use, its time is one the library accepts, it has no more games won than
// played, and its name and what it counts its games in are texts that fit and are not empty.
EASBErrorE EASB_CheckProduct(EASBProduct* pProduct) {
    u32 nLength;

    if (pProduct == NULL) return EASB_ERROR_NULL_PARAMETERS;
    if (pProduct->bValid == 0) return EASB_ERROR_INVALID_PRODUCT;
    if (pProduct->nTime < EASB_TIME_FIRST || pProduct->nTime > EASB_TIME_LAST) {
        return EASB_ERROR_INVALID_PRODUCT;
    }
    if (pProduct->nGamesPlayed < pProduct->nGamesWon) return EASB_ERROR_INVALID_PRODUCT;
    if (EASB_CheckWideString(pProduct->szGamesPlayedType, EASB_GAMES_PLAYED_TYPE_SIZE, &nLength)
        != EASB_ERROR_NONE) {
        return EASB_ERROR_INVALID_PRODUCT;
    }
    if (EASB_CheckString(pProduct->szName, EASB_PRODUCT_NAME_SIZE, &nLength) != EASB_ERROR_NONE) {
        return EASB_ERROR_INVALID_PRODUCT;
    }
    return EASB_ERROR_NONE;
}

// Checks an accomplishment: it is in use, its time is one the library accepts, its importance is in range,
// and its name fits and is not empty.
EASBErrorE EASB_CheckAccomplishment(const EASBAccomplishment* pAccomplishment) {
    u32 nLength;

    if (pAccomplishment == NULL) return EASB_ERROR_NULL_PARAMETERS;
    if (pAccomplishment->bValid == 0) return EASB_ERROR_INVALID_ACCOMPLISHMENT;
    if (pAccomplishment->nTime < EASB_TIME_FIRST || pAccomplishment->nTime > EASB_TIME_LAST) {
        return EASB_ERROR_INVALID_ACCOMPLISHMENT;
    }
    if (pAccomplishment->nImportance < 1 || pAccomplishment->nImportance > EASB_MAX_IMPORTANCE) {
        return EASB_ERROR_INVALID_ACCOMPLISHMENT;
    }
    if (EASB_CheckWideString(pAccomplishment->szName, EASB_ACCOMPLISHMENT_NAME_SIZE, &nLength)
        != EASB_ERROR_NONE) {
        return EASB_ERROR_INVALID_ACCOMPLISHMENT;
    }
    return EASB_ERROR_NONE;
}

// Whether uLanguage, a two-letter code, is one the library knows.
u8 EASB_IsLanguageKnown(u16 uLanguage) {
    switch (uLanguage) {
    case 'bz':
    case 'de':
    case 'en':
    case 'es':
    case 'fi':
    case 'fr':
    case 'he':
    case 'it':
    case 'ja':
    case 'ko':
    case 'nl':
    case 'pl':
    case 'pt':
    case 'sv':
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

#define EASB_ICON_CRC 0x8F73F54A

// Checks the save's comment and icon block, which must have this CRC32. The checksum library is started
// just for the check if it is not running.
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

// Measures szText into *pnLength. It must not be empty, and must fit in nSize characters with its end.
static EASBErrorE EASB_CheckString(char* szText, u32 nSize, u32* pnLength) {
    *pnLength = 0;
    while ((u8)szText[*pnLength] != '\0' && *pnLength < nSize) {
        *pnLength = *pnLength + 1;
    }
    if (*pnLength >= nSize) return EASB_ERROR_STRING_TOO_LARGE;
    if (*pnLength == 0) return EASB_ERROR_STRING_TOO_SMALL;
    return EASB_ERROR_NONE;
}

// The same for wide text.
EASBErrorE EASB_CheckWideString(const u16* szText, u32 nSize, u32* pnLength) {
    *pnLength = 0;
    while (szText[*pnLength] != 0 && *pnLength < nSize) {
        *pnLength = *pnLength + 1;
    }
    if (*pnLength >= nSize) return EASB_ERROR_STRING_TOO_LARGE;
    if (*pnLength == 0) return EASB_ERROR_STRING_TOO_SMALL;
    return EASB_ERROR_NONE;
}

// Checks what the game starts the library with: both texts and the callbacks must be given, the language be
// known, and the texts not be empty and fit a product record.
EASBErrorE EASB_CheckInitParams(EASBInitParams_t* pParams) {
    u32 nTypeLength;
    u32 nNameLength;
    EASBErrorE eError;

    if (pParams == NULL) return EASB_ERROR_NULL_PARAMETERS;
    if (pParams->szProductName == NULL || pParams->szGamesPlayedType == NULL || pParams->pCallbacks == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (!EASB_IsLanguageKnown(pParams->uGamesPlayedTypeLanguage)) return EASB_ERROR_INVALID_LANGUAGE;
    eError = EASB_CheckString(pParams->szProductName, EASB_PRODUCT_NAME_SIZE, &nNameLength);
    if (eError != EASB_ERROR_NONE) return eError;
    eError = EASB_CheckWideString(pParams->szGamesPlayedType, EASB_GAMES_PLAYED_TYPE_SIZE, &nTypeLength);
    if (eError != EASB_ERROR_NONE) return eError;
    return EASB_ERROR_NONE;
}

// Adds two counts, stopping at the highest a u32 holds.
u32 EASB_AddSaturated(u32 nValue, u32 nAdd) {
    u32 nSum;

    nSum = nValue + nAdd;
    if (nSum < nValue || nSum < nAdd) {
        nSum = 0xFFFFFFFF;
    }
    return nSum;
}

// Starts a product record: the game's texts, level 1, nothing played, updated now. Its accomplishments are
// left as they are.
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

// Starts the totals from one product record alone: a Bio with just this game in it, which joined it at
// level 1. All zero when the record is not in use.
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

// Adds one product record into the totals, if it is in use.
static void EASB_AddProductToTotals(EASBTotals* pTotals, const EASBProduct* pProduct) {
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

// Sorts product records into EASB_CompareProducts's order: a shell sort, with gaps 1, 4, 13 and so on.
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
                if (EASB_CompareProducts(&product, &aProducts[j]) >= 0) break;
                memcpy(&aProducts[j + nGap], &aProducts[j], sizeof(EASBProduct));
            }
            memcpy(&aProducts[j + nGap], &product, sizeof(EASBProduct));
        }
    }
}

// Sorts a list of accomplishments the same way, into EASB_CompareAccomplishments's order.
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
                if (EASB_CompareAccomplishments(pAccomplishment, apList[j], eSort) >= 0) break;
                apList[j + nGap] = apList[j];
            }
            apList[j + nGap] = pAccomplishment;
        }
    }
}

// Splits a number of seconds into days, hours, minutes and seconds.
EASBErrorE EASB_SecondsToDuration(u32 nTotalSeconds, u16* pnDays, u8* pnHours, u8* pnMinutes,
                                  u8* pnSeconds) {
    if (pnDays == NULL || pnHours == NULL || pnMinutes == NULL || pnSeconds == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    *pnSeconds = nTotalSeconds % 60;
    *pnMinutes = (nTotalSeconds / 60) % 60;
    *pnHours = (nTotalSeconds / 3600) % 24;
    *pnDays = nTotalSeconds / 86400;
    return EASB_ERROR_NONE;
}

// Converts a time in seconds since 1970 to a calendar date and time of day.
EASBErrorE EASB_SecondsToDate(u32 nTime, u16* pnYear, u8* pnMonth, u8* pnDay, u8* pnHours, u8* pnMinutes,
                              u8* pnSeconds) {
    s32 aDaysBefore[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    s32 aDaysBeforeLeap[12] = { 0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335 };
    u16 nDays;
    u32 nDay;
    s32 nDayOfYear;
    EASBErrorE eError;

    if (pnYear == NULL || pnMonth == NULL || pnDay == NULL || pnHours == NULL || pnMinutes == NULL ||
        pnSeconds == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    eError = EASB_SecondsToDuration(nTime, &nDays, pnHours, pnMinutes, pnSeconds);
    if (eError != EASB_ERROR_NONE) return eError;
    // The days since the year 1, counted as the old calendar did, without the ten days October 1582 skipped.
    // Those are then put back: every time since 1970 is past them.
    nDay = nDays + 719165;
    if (nDay > 577737) {
        nDay += 10;
    }
    *pnYear = nDay / 365;
    nDayOfYear = nDay % 365;
    nDayOfYear -= *pnYear / 4;
    nDayOfYear += *pnYear / 100;
    nDayOfYear -= *pnYear / 400;
    nDayOfYear -= 12;
    while (nDayOfYear <= 0) {
        if (EASB_IsLeapYear(*pnYear) == 1) {
            nDayOfYear += 366;
        } else {
            nDayOfYear += 365;
        }
        (*pnYear)--;
    }
    (*pnYear)++;
    if (EASB_IsLeapYear(*pnYear) == 1) {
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

// Keeps a time within those the library accepts.
u32 EASB_ClampTime(u32 nTime) {
    u32 nClamped;

    if (nTime < EASB_TIME_FIRST) {
        return EASB_TIME_FIRST;
    }
    nClamped = EASB_TIME_LAST;
    if (nTime <= EASB_TIME_LAST) {
        nClamped = nTime;
    }
    return nClamped;
}

// Copies szSrc into szDest, which holds nSize characters: a longer text is cut, and always ended. Returns
// szDest.
char* EASB_CopyString(char* szDest, char* szSrc, u32 nSize) {
    char* pDest;
    u8 c;

    if (szSrc != NULL && szDest != NULL && nSize != 0 && szSrc != szDest) {
        pDest = szDest;
        for (;;) {
            if (--nSize == 0) {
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
u16* EASB_CopyWideString(u16* szDest, const u16* szSrc, u32 nSize) {
    u16* pDest;
    u16 c;

    if (szSrc != NULL && szDest != NULL && nSize != 0 && szSrc != szDest) {
        pDest = szDest;
        for (;;) {
            if (--nSize == 0) {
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

// Compares two texts like strcmp; without bMatchCase, a to z count as A to Z. A NULL text compares equal to
// any other.
s32 EASB_CompareStrings(char* szA, char* szB, u8 bMatchCase) {
    u8* pA;
    u8* pB;

    pA = (u8*)szA;
    pB = (u8*)szB;
    if (pA == pB || pA == NULL || pB == NULL) return 0;
    if (bMatchCase) {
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

// The same for wide text, case always counting.
static s32 EASB_CompareWideStrings(u16* szA, u16* szB) {
    if (szA == szB || szA == NULL || szB == NULL) return 0;
    while (*szA == *szB++) {
        if (*szA++ == 0) return 0;
    }
    return *szA - szB[-1];
}

// Makes a character safe for the Bio: the end of text and printable Latin-1 characters stay as they are, and
// any other (a control character, a no-break space, a soft hyphen) becomes 0xAC, a "not" sign.
static u8 EASB_SanitizeChar(u8 nChar) {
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

    return aMap[nChar];
}

// The same for a wide character, of English text only: other languages' stay as they are. Anything past 0xFF
// becomes 0xFF.
static u16 EASB_SanitizeWideChar(u16 nChar, u16 uLanguage) {
    if (uLanguage != 'en') {
        return nChar;
    }
    if (nChar > 0xFF) {
        return EASB_SanitizeChar(0xFF);
    }
    return EASB_SanitizeChar(nChar);
}

// Makes a whole text safe for the Bio (EASB_SanitizeChar).
void EASB_SanitizeString(char* szText) {
    while ((u8)*szText != '\0') {
        *szText = EASB_SanitizeChar(*szText);
        szText++;
    }
}

// The same for wide text, which changes only if it is English (EASB_SanitizeWideChar).
void EASB_SanitizeWideString(u16* szText, u16 uLanguage) {
    u16* pChar;

    pChar = szText;
    while (*pChar != 0) {
        *pChar = EASB_SanitizeWideChar(*pChar, uLanguage);
        pChar++;
    }
}

// What nCount of something is worth towards the Bio's level: nPointsEach for each, and nBonusPoints more for
// every nBonusEvery of them.
static u32 EASB_CalcPoints(u32 nCount, u32 nPointsEach, u32 nBonusEvery, u32 nBonusPoints) {
    u32 nBonuses;
    u32 nPoints;
    u32 nBonus;

    nPoints = 0;
    nBonus = 0;
    if (nBonusPoints != 0) {
        nBonuses = nCount / nBonusEvery;
        if (0xFFFFFFFF / nBonusPoints >= nBonuses) {
            nBonus = nBonuses * nBonusPoints;
        } else {
            nBonus = 0xFFFFFFFF;
        }
    }
    if (nPointsEach != 0) {
        if (0xFFFFFFFF / nPointsEach >= nCount) {
            nPoints = nCount * nPointsEach;
        } else {
            nPoints = 0xFFFFFFFF;
        }
    }
    return EASB_AddSaturated(nBonus, nPoints);
}

// The Bio's level from its totals. Each game in it is worth 600 points and every five of them 1500 more, each
// hour of game play 50 and every 50 of them 150 more, each other hour 5, each game played 50 and each game
// won 150. Level n takes 20 * n + 1000 points more than level n - 1, level 1 none. *pfProgress is how far the
// points have got towards the next level (0 to 1).
EASBErrorE EASB_CalcBioLevel(const EASBTotals* pTotals, u16* pnLevel, f32* pfProgress) {
    u32 nGamePlayHours;
    u32 nOtherHours;
    u32 nProductPoints;
    u32 nGamePlayPoints;
    u32 nOtherPoints;
    u32 nPlayedPoints;
    u32 nWonPoints;
    u32 nPoints;
    u32 nLevelEnd;
    u32 nLevelStart;
    u16 nLevel;

    if (pnLevel == NULL || pfProgress == NULL) return EASB_ERROR_NULL_PARAMETERS;
    *pnLevel = 0;
    *pfProgress = 0.0f;
    nGamePlayHours = pTotals->nGamePlaySeconds / 3600;
    nOtherHours = pTotals->nOtherSeconds / 3600;
    nProductPoints = EASB_CalcPoints(pTotals->nProducts, 600, 5, 1500);
    nGamePlayPoints = EASB_CalcPoints(nGamePlayHours, 50, 50, 150);
    nOtherPoints = EASB_CalcPoints(nOtherHours, 5, 1, 0);
    nPlayedPoints = EASB_CalcPoints(pTotals->nGamesPlayed, 50, 1, 0);
    nWonPoints = EASB_CalcPoints(pTotals->nGamesWon, 150, 1, 0);
    nPoints = EASB_AddSaturated(nProductPoints, nGamePlayPoints);
    nPoints = EASB_AddSaturated(nPoints, nOtherPoints);
    nPoints = EASB_AddSaturated(nPoints, nPlayedPoints);
    nPoints = EASB_AddSaturated(nPoints, nWonPoints);
    nLevelStart = 0;
    nLevelEnd = 0;
    for (nLevel = 1; nLevel <= EASB_MAX_LEVEL; nLevel++) {
        if (nPoints < nLevelEnd) break;
        nLevelStart = nLevelEnd;
        nLevelEnd = (nLevel + 1) * 20 + nLevelEnd + 1000;
    }
    *pnLevel = nLevel - 1;
    *pfProgress = (f32)(nPoints - nLevelStart) / (f32)(nLevelEnd - nLevelStart);
    if (*pfProgress >= 1.0f) {
        *pfProgress = 1.0f;
    }
    if (*pfProgress < 0.0f) {
        *pfProgress = 0.0f;
    }
    return EASB_ERROR_NONE;
}

// The Bio's level as a game counts it: a Bio above EASB_MAX_JOIN_LEVEL when the game joined it (nStartLevel)
// counted as that level then, and has risen from there since. The top level is the top in every game.
EASBErrorE EASB_BioLevelToGameLevel(u16 nBioLevel, u16 nStartLevel, u16* pnGameLevel) {
    s32 nLevelsNotCounted;
    s32 nLevel;

    if (pnGameLevel == NULL) return EASB_ERROR_NULL_PARAMETERS;
    nLevelsNotCounted = nStartLevel - EASB_MAX_JOIN_LEVEL;
    if (nLevelsNotCounted < 0) {
        nLevelsNotCounted = 0;
    }
    nLevel = nBioLevel - nLevelsNotCounted;
    if (nLevel < 1) {
        *pnGameLevel = 1;
    } else if (nLevel > EASB_MAX_LEVEL) {
        *pnGameLevel = EASB_MAX_LEVEL;
    } else {
        *pnGameLevel = nLevel;
    }
    if (nBioLevel == EASB_MAX_LEVEL) {
        *pnGameLevel = EASB_MAX_LEVEL;
    }
    return EASB_ERROR_NONE;
}

// The Bio's level at which a game counts it as nGameLevel: EASB_BioLevelToGameLevel the other way around.
// EASB_MAX_LEVEL + 1, a next unlock level with nothing left to unlock, stays as it is.
EASBErrorE EASB_GameLevelToBioLevel(u16 nGameLevel, u16 nStartLevel, u16* pnBioLevel) {
    s32 nLevelsNotCounted;
    s32 nLevel;

    if (pnBioLevel == NULL) return EASB_ERROR_NULL_PARAMETERS;
    if (nGameLevel == EASB_MAX_LEVEL + 1) {
        *pnBioLevel = EASB_MAX_LEVEL + 1;
        return EASB_ERROR_NONE;
    }
    nLevelsNotCounted = nStartLevel - EASB_MAX_JOIN_LEVEL;
    if (nLevelsNotCounted < 0) {
        nLevelsNotCounted = 0;
    }
    nLevel = nGameLevel + nLevelsNotCounted;
    if (nLevel < 1) {
        *pnBioLevel = 1;
    } else if (nLevel > EASB_MAX_LEVEL) {
        *pnBioLevel = EASB_MAX_LEVEL;
    } else {
        *pnBioLevel = nLevel;
    }
    return EASB_ERROR_NONE;
}

// The save file's byte packing. Each call works at pBuffer + *pnOffset and moves *pnOffset past
// what it wrote or read.

// Writes nValue, kept within nMin..nMax, as nBytes bytes, lowest first.
static void EASB_PackValue(u8* pBuffer, s32* pnOffset, u8 nBytes, u32 nValue, u32 nMin, u32 nMax) {
    u8 i;

    if (nValue < nMin) {
        nValue = nMin;
    } else if (nValue > nMax) {
        nValue = nMax;
    }
    for (i = 0; i < nBytes; i++) {
        pBuffer[*pnOffset + i] = nValue;
        nValue >>= 8;
    }
    *pnOffset += nBytes;
}

// Reads a value of nBytes bytes, lowest first, and keeps it within nMin..nMax.
static u32 EASB_UnpackValue(u8* pBuffer, s32* pnOffset, u8 nBytes, u32 nMin, u32 nMax) {
    u32 nValue;
    u8 i;

    nValue = 0;
    for (i = 0; i < nBytes; i++) {
        nValue |= pBuffer[*pnOffset + i] << (i * 8);
    }
    *pnOffset += nBytes;
    if (nValue < nMin) {
        nValue = nMin;
    } else if (nValue > nMax) {
        nValue = nMax;
    }
    return nValue;
}

// Writes nLength characters of szText, each made safe for the Bio (EASB_SanitizeChar).
static void EASB_PackString(u8* pBuffer, s32* pnOffset, u32 nLength, char* szText) {
    char* pChar;
    u32 i;
    u8 nChar;

    pChar = szText;
    for (i = 0; i < nLength; i++) {
        nChar = EASB_SanitizeChar(*pChar);
        pChar++;
        pBuffer[*pnOffset + i] = nChar;
    }
    *pnOffset += nLength;
}

// Reads nLength characters into szText, each made safe for the Bio. The caller ends the text.
static void EASB_UnpackString(u8* pBuffer, s32* pnOffset, u32 nLength, char* szText) {
    char* pChar;
    u32 i;

    pChar = szText;
    for (i = 0; i < nLength; i++, pChar++) {
        *pChar = EASB_SanitizeChar(pBuffer[*pnOffset + i]);
    }
    *pnOffset += nLength;
}

// Writes nBytes bytes of wide text, each character made safe for the Bio (EASB_SanitizeWideChar), lowest
// byte first.
static void EASB_PackWideString(u8* pBuffer, s32* pnOffset, u32 nBytes, u16* szText, u16 uLanguage) {
    u16* pChar;
    u32 i;
    u16 nChar;

    pChar = szText;
    for (i = 0; i < nBytes; i += 2) {
        nChar = EASB_SanitizeWideChar(*pChar, uLanguage);
        pChar++;
        pBuffer[*pnOffset + i] = nChar;
        pBuffer[*pnOffset + i + 1] = nChar >> 8;
    }
    *pnOffset += nBytes;
}

// Reads nBytes bytes of wide text into szText, each character made safe for the Bio. The caller ends the
// text.
static void EASB_UnpackWideString(u8* pBuffer, s32* pnOffset, u32 nBytes, u16* szText, u16 uLanguage) {
    u16* pChar;
    u32 i;

    pChar = szText;
    for (i = 0; i < nBytes; i += 2) {
        *pChar = EASB_SanitizeWideChar((pBuffer[*pnOffset + i + 1] << 8) + pBuffer[*pnOffset + i], uLanguage);
        pChar++;
    }
    *pnOffset += nBytes;
}

// Packs the totals as the file's HEAD record. pBuffer is nSize bytes, cleared first.
static void EASB_PackTotals(EASBTotals* pTotals, u8* pBuffer, u32 nSize) {
    s32 nOffset;

    nOffset = 0;
    memset(pBuffer, 0, nSize);
    EASB_PackValue(pBuffer, &nOffset, 4, pTotals->nGamePlaySeconds, 0, 0xFFFFFFFF);
    EASB_PackValue(pBuffer, &nOffset, 4, pTotals->nOtherSeconds, 0, 0xFFFFFFFF);
    EASB_PackValue(pBuffer, &nOffset, 4, pTotals->nGamesPlayed, 0, 0xFFFFFFFF);
    EASB_PackValue(pBuffer, &nOffset, 4, pTotals->nGamesWon, 0, pTotals->nGamesPlayed);
    EASB_PackValue(pBuffer, &nOffset, 1, pTotals->nProducts, 1, EASB_MAX_TOTAL_PRODUCTS);
}

// Unpacks the totals from a HEAD record.
static void EASB_UnpackTotals(EASBTotals* pTotals, u8* pBuffer, u32 nSize) {
    s32 nOffset;

    nOffset = 0;
    memset(pTotals, 0, sizeof(EASBTotals));
    pTotals->nGamePlaySeconds = EASB_UnpackValue(pBuffer, &nOffset, 4, 0, 0xFFFFFFFF);
    pTotals->nOtherSeconds = EASB_UnpackValue(pBuffer, &nOffset, 4, 0, 0xFFFFFFFF);
    pTotals->nGamesPlayed = EASB_UnpackValue(pBuffer, &nOffset, 4, 0, 0xFFFFFFFF);
    pTotals->nGamesWon = EASB_UnpackValue(pBuffer, &nOffset, 4, 0, pTotals->nGamesPlayed);
    pTotals->nProducts = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, EASB_MAX_TOTAL_PRODUCTS);
}

// Packs a game's record as a PROD record: each text without its end, each value within its range. An
// accomplishment not in use gets importance 0. pBuffer is nSize bytes, cleared first.
static void EASB_PackProduct(EASBProduct* pProduct, u8* pBuffer, u32 nSize) {
    s32 nOffset;
    u32 i;
    EASBAccomplishment* pAccomplishment;

    nOffset = 0;
    memset(pBuffer, 0, nSize);
    EASB_PackString(pBuffer, &nOffset, EASB_PRODUCT_NAME_SIZE - 1, pProduct->szName);
    EASB_PackValue(pBuffer, &nOffset, 2, pProduct->uGamesPlayedTypeLanguage, 0, 0xFFFF);
    EASB_PackWideString(pBuffer, &nOffset, (EASB_GAMES_PLAYED_TYPE_SIZE - 1) * sizeof(u16),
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
        EASB_PackWideString(pBuffer, &nOffset, (EASB_ACCOMPLISHMENT_NAME_SIZE - 1) * sizeof(u16),
                            pAccomplishment->szName, pAccomplishment->uLanguage);
        EASB_PackValue(pBuffer, &nOffset, 4, pAccomplishment->nTime, EASB_TIME_FIRST, EASB_TIME_LAST);
        if (pAccomplishment->bValid == 1) {
            EASB_PackValue(pBuffer, &nOffset, 1, pAccomplishment->nImportance, 1, EASB_MAX_IMPORTANCE);
        } else {
            EASB_PackValue(pBuffer, &nOffset, 1, 0, 0, 0);
        }
    }
}

// Unpacks a game's record from a PROD record. An accomplishment with importance 0 is not in use.
static void EASB_UnpackProduct(EASBProduct* pProduct, u8* pBuffer, u32 nSize) {
    s32 nOffset;
    u32 i;
    EASBAccomplishment* pAccomplishment;

    nOffset = 0;
    memset(pProduct, 0, sizeof(EASBProduct));
    EASB_UnpackString(pBuffer, &nOffset, EASB_PRODUCT_NAME_SIZE - 1, pProduct->szName);
    pProduct->szName[EASB_PRODUCT_NAME_SIZE - 1] = '\0';
    pProduct->uGamesPlayedTypeLanguage = EASB_UnpackValue(pBuffer, &nOffset, 2, 0, 0xFFFF);
    EASB_UnpackWideString(pBuffer, &nOffset, (EASB_GAMES_PLAYED_TYPE_SIZE - 1) * sizeof(u16),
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
        EASB_UnpackWideString(pBuffer, &nOffset, (EASB_ACCOMPLISHMENT_NAME_SIZE - 1) * sizeof(u16),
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

// Packs a picture as an IMAG record: whether there is one, its colors as red, green and blue, then its
// pixels. pBuffer is nSize bytes, cleared first.
static void EASB_PackImage(EASBImage_t* pImage, u8 bLoaded, u8* pBuffer, u32 nSize) {
    s32 nOffset;
    u32 i;
    u32 j;

    nOffset = 0;
    memset(pBuffer, 0, nSize);
    EASB_PackValue(pBuffer, &nOffset, 1, bLoaded, 0, 1);
    for (i = 0; i < EASB_IMAGE_NUM_COLORS; i++) {
        EASB_PackValue(pBuffer, &nOffset, 1, pImage->aColorTable[i * 4 + 2], 0, 0xFF);
        EASB_PackValue(pBuffer, &nOffset, 1, pImage->aColorTable[i * 4 + 1], 0, 0xFF);
        EASB_PackValue(pBuffer, &nOffset, 1, pImage->aColorTable[i * 4 + 0], 0, 0xFF);
    }
    for (j = 0; j < sizeof(pImage->aData); j++) {
        EASB_PackValue(pBuffer, &nOffset, 1, pImage->aData[j], 0, 0xFF);
    }
}

// Unpacks a picture from an IMAG record.
static void EASB_UnpackImage(EASBImageSlot* pSlot, u8* pBuffer, u32 nSize) {
    s32 nOffset;
    u32 i;
    u32 j;

    nOffset = 0;
    memset(pSlot, 0, sizeof(EASBImageSlot));
    pSlot->bLoaded = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, 1);
    for (i = 0; i < EASB_IMAGE_NUM_COLORS; i++) {
        pSlot->aColorTable[i * 4 + 2] = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, 0xFF);
        pSlot->aColorTable[i * 4 + 1] = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, 0xFF);
        pSlot->aColorTable[i * 4 + 0] = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, 0xFF);
    }
    for (j = 0; j < sizeof(pSlot->aData); j++) {
        pSlot->aData[j] = EASB_UnpackValue(pBuffer, &nOffset, 1, 0, 0xFF);
    }
}

// Adds the file's totals (pFrom) into the game's (pInto), which then count the file's games, and this one
// too if it had no record there, up to EASB_MAX_TOTAL_PRODUCTS.
static void EASB_MergeTotals(EASBTotals* pInto, const EASBTotals* pFrom, s32 nSlotKind) {
    pInto->nGamePlaySeconds = EASB_AddSaturated(pInto->nGamePlaySeconds, pFrom->nGamePlaySeconds);
    pInto->nOtherSeconds = EASB_AddSaturated(pInto->nOtherSeconds, pFrom->nOtherSeconds);
    pInto->nGamesPlayed = EASB_AddSaturated(pInto->nGamesPlayed, pFrom->nGamesPlayed);
    pInto->nGamesWon = EASB_AddSaturated(pInto->nGamesWon, pFrom->nGamesWon);
    if (pInto->nGamesWon > pInto->nGamesPlayed) {
        pInto->nGamesPlayed = pInto->nGamesWon;
    }
    pInto->nProducts = pFrom->nProducts;
    if (nSlotKind != EASB_SLOT_OWN && pInto->nProducts < EASB_MAX_TOTAL_PRODUCTS) {
        pInto->nProducts++;
    }
}

// Adds the record the file has for this game (pFrom) into the one it plays with (pInto), when both are in
// use. Its accomplishments go in through EASB_AddAccomplishmentAtTime, which adds to the record the game
// plays with. Where the game started and its slot come from the file, and of the two next unlock levels the
// higher stays.
static void EASB_MergeProduct(EASBProduct* pInto, const EASBProduct* pFrom) {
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
// The Bio file holds a HEAD record (the totals) and EASB_MAX_PRODUCTS PROD records (a game each,
// or empty). No operation writes an IMAG record (a picture). EASB_StorageUpdate calls a step again and again
// until *peProcess is EASB_PROCESS_COMPLETE.

#define EASB_TAG_HEAD 'HEAD'
#define EASB_TAG_PROD 'PROD'
#define EASB_TAG_IMAG 'IMAG'

// The packed size of each record (EASB_PackTotals, EASB_PackProduct, EASB_PackImage).
#define EASB_HEAD_SIZE 0x11
#define EASB_PROD_SIZE 0x1104
#define EASB_IMAG_SIZE 0x4301

static EASBErrorE EASB_StartTagFile(SFIOCallbacksT* pCallbacks, SFIODeviceE* aDevices);
static EASBErrorE EASB_UpdateTagFile(EASBProcessE* peProcess);
static EASBErrorE EASB_StopTagFile(void);

// Checks that a file holds nCount records tagged uTag, each of nSize bytes.
static EASBErrorE EASB_CheckRecords(TagFileDescriptorT* pFile, u32 uTag, u32 nCount, u32 nSize) {
    u32 nFound;
    u32 nFoundSize;
    u32 i;

    if (EASB_ErrorFromTagError(TagFileGetNumber(pFile, uTag, &nFound)) != EASB_ERROR_NONE
        || nFound != nCount) {
        return EASB_ERROR_FILE_CORRUPT;
    }
    for (i = 0; i < nCount; i++) {
        if (EASB_ErrorFromTagError(TagFileGetTagSize(pFile, uTag, i, &nFoundSize)) != EASB_ERROR_NONE
            || nFoundSize != nSize) {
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
        if (gpEASBStorage->aProductStates[i] == nState) {
            return 1;
        }
    }
    return 0;
}

// EASB_STEP_OPEN: opens the Bio file, and keeps its descriptor so it can be reopened.
static EASBErrorE EASB_RunOpenStep(EASBProcessE* peProcess) {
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

// EASB_STEP_REOPEN: opens the Bio file of the kept descriptor again. That fails if the file is not as it was
// when it was closed.
static EASBErrorE EASB_RunReopenStep(EASBProcessE* peProcess) {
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

// EASB_STEP_CLOSE: closes the Bio file, which counts as closed once that is over, even with an error.
static EASBErrorE EASB_RunCloseStep(EASBProcessE* peProcess) {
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

// EASB_STEP_FIND_SLOT: reads the HEAD record and every PROD record, and picks this game's slot: its own
// record (the same name) if there is one, else the first empty one, else the one saved longest ago. A corrupt
// record does not stop the reading, but ends the step with EASB_ERROR_SECTION_CORRUPT.
static EASBErrorE EASB_RunFindSlotStep(EASBProcessE* peProcess) {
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
        memset(gpEASBStorage->aProductStates, 0, sizeof(gpEASBStorage->aProductStates));
        gpEASBStorage->nSlotKind = EASB_SLOT_NONE;
        gpEASBStorage->nSlot = EASB_PRODUCT_NONE;
        gpEASBStorage->nFoundKind = EASB_SLOT_NONE;
        gpEASBStorage->nFoundSlot = EASB_PRODUCT_NONE;
        gpEASBStorage->nOldestTime = EASB_TIME_LAST;
        gpEASBStorage->nRecord = EASB_PRODUCT_NONE;
        eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_HEAD, 0,
                                                         gpEASBStorage->pBuffer, EASB_HEAD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (*peProcess == EASB_PROCESS_COMPLETE && gpEASBStorage->nRecord == EASB_PRODUCT_NONE) {
        if (eError == EASB_ERROR_NONE) {
            gpEASBStorage->nHeadState = EASB_RECORD_GOOD;
        } else if (eError == EASB_ERROR_SECTION_CORRUPT) {
            gpEASBStorage->nHeadState = EASB_RECORD_CORRUPT;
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
            EASB_UnpackProduct(&product, gpEASBStorage->pBuffer, gpEASBStorage->nBufferSize);
            gpEASBStorage->aProductStates[gpEASBStorage->nRecord] = EASB_RECORD_GOOD;
        } else if (eError == EASB_ERROR_SECTION_CORRUPT) {
            eError = EASB_ERROR_NONE;
            gpEASBStorage->aProductStates[gpEASBStorage->nRecord] = EASB_RECORD_CORRUPT;
        } else {
            return eError;
        }
        if (gpEASBStorage->aProductStates[gpEASBStorage->nRecord] == EASB_RECORD_GOOD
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
            } else if (product.bValid == 1 && product.nTime <= gpEASBStorage->nOldestTime
                       && gpEASBStorage->nFoundKind != EASB_SLOT_EMPTY) {
                gpEASBStorage->nOldestTime = product.nTime;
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
    if (*peProcess == EASB_PROCESS_COMPLETE && eError == EASB_ERROR_NONE
        && EASB_IsAnyRecordInState(EASB_RECORD_CORRUPT)) {
        eError = EASB_ERROR_SECTION_CORRUPT;
    }
    return eError;
}

// EASB_STEP_CHECK_RECORDS: checks that the file holds one HEAD record, EASB_MAX_PRODUCTS PROD records and no
// IMAG record, each of its packed size.
static EASBErrorE EASB_RunCheckRecordsStep(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        if (eError == EASB_ERROR_NONE) {
            eError = EASB_CheckRecords(&gpEASBStorage->session, EASB_TAG_HEAD, 1, EASB_HEAD_SIZE);
        }
        if (eError == EASB_ERROR_NONE) {
            eError = EASB_CheckRecords(&gpEASBStorage->session, EASB_TAG_PROD, EASB_MAX_PRODUCTS,
                                       EASB_PROD_SIZE);
        }
        if (eError == EASB_ERROR_NONE) {
            eError = EASB_CheckRecords(&gpEASBStorage->session, EASB_TAG_IMAG, 0, EASB_IMAG_SIZE);
        }
        *peProcess = EASB_PROCESS_COMPLETE;
    }
    return eError;
}

// EASB_STEP_INIT_TOTALS: starts the totals from the game's record alone, for a new file.
static EASBErrorE EASB_RunInitTotalsStep(EASBProcessE* peProcess) {
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        EASB_InitTotals(gpEASBStorage->args.pTotals, gpEASBStorage->args.pProduct);
        *peProcess = EASB_PROCESS_COMPLETE;
    }
    return EASB_ERROR_NONE;
}

// EASB_STEP_READ_TOTALS: reads the file's totals from the HEAD record.
static EASBErrorE EASB_RunReadTotalsStep(EASBProcessE* peProcess) {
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
        gpEASBStorage->nHeadState = EASB_RECORD_UNKNOWN;
        eError = EASB_ErrorFromTagError(TagFileReadStart(&gpEASBStorage->session, EASB_TAG_HEAD, 0,
                                                         gpEASBStorage->pBuffer, EASB_HEAD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (eError == EASB_ERROR_NONE && *peProcess == EASB_PROCESS_COMPLETE) {
        EASB_UnpackTotals(&gpEASBStorage->totals, gpEASBStorage->pBuffer, gpEASBStorage->nBufferSize);
        gpEASBStorage->nHeadState = EASB_RECORD_GOOD;
    } else if (eError == EASB_ERROR_SECTION_CORRUPT && *peProcess == EASB_PROCESS_COMPLETE) {
        gpEASBStorage->nHeadState = EASB_RECORD_CORRUPT;
    }
    return eError;
}

// EASB_STEP_MERGE_PRODUCT: adds the file's totals to the game's and, if this game has a record in the file,
// that record to its own. A game with none takes the slot found for it, and starts at the level the file's
// totals give.
static EASBErrorE EASB_RunMergeProductStep(EASBProcessE* peProcess) {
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
    if (EASB_IsAnyRecordInState(EASB_RECORD_UNKNOWN)) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(EASB_RECORD_CORRUPT)) {
        return EASB_ERROR_SECTION_CORRUPT;
    }
    if (gpEASBStorage->nSlotKind != EASB_SLOT_OWN) {
        EASB_MergeTotals(gpEASBStorage->args.pTotals, &gpEASBStorage->totals, gpEASBStorage->nSlotKind);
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
        EASB_UnpackProduct(&product, gpEASBStorage->pBuffer, gpEASBStorage->nBufferSize);
        if (product.bValid == 1 && EASB_CompareStrings(product.szName, gpEASBStorage->args.szName, 1) == 0) {
            product.nImageSlot = gpEASBStorage->nSlot;
            EASB_MergeTotals(gpEASBStorage->args.pTotals, &gpEASBStorage->totals, gpEASBStorage->nSlotKind);
            EASB_MergeProduct(gpEASBStorage->args.pProduct, &product);
        } else {
            eError = EASB_ERROR_INVALID_PRODUCT;
        }
    }
    return eError;
}

// EASB_STEP_READ_PRODUCTS: reads every PROD record. A corrupt one comes back cleared; with any corrupt record
// in the file, the step ends with EASB_ERROR_SECTION_CORRUPT once all are read.
static EASBErrorE EASB_RunReadProductsStep(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(EASB_RECORD_UNKNOWN)) {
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
            EASB_UnpackProduct(&gpEASBStorage->args.pProduct[gpEASBStorage->nRecord], gpEASBStorage->pBuffer,
                               gpEASBStorage->nBufferSize);
            gpEASBStorage->args.pProduct[gpEASBStorage->nRecord].nImageSlot = gpEASBStorage->nRecord;
        } else if (eError == EASB_ERROR_SECTION_CORRUPT) {
            memset(&gpEASBStorage->args.pProduct[gpEASBStorage->nRecord], 0, sizeof(EASBProduct));
            eError = EASB_ERROR_NONE;
            gpEASBStorage->args.pProduct[gpEASBStorage->nRecord].bValid = 0;
            gpEASBStorage->aProductStates[gpEASBStorage->nRecord] = EASB_RECORD_CORRUPT;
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
    if (*peProcess == EASB_PROCESS_COMPLETE && eError == EASB_ERROR_NONE
        && EASB_IsAnyRecordInState(EASB_RECORD_CORRUPT)) {
        eError = EASB_ERROR_SECTION_CORRUPT;
    }
    return eError;
}

// EASB_STEP_READ_IMAGES: reads an IMAG record into every picture slot, clearing a slot whose read goes
// wrong; a missing file or card ends the step instead. It never runs: nothing starts the operation that lists
// it.
static EASBErrorE EASB_RunReadImagesStep(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(EASB_RECORD_UNKNOWN)) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(EASB_RECORD_CORRUPT)) {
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
            EASB_UnpackImage(&gpEASBStorage->args.pImageSlots[gpEASBStorage->nRecord], gpEASBStorage->pBuffer,
                             gpEASBStorage->nBufferSize);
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

// EASB_STEP_WRITE_TOTALS: writes the game's totals as the HEAD record.
static EASBErrorE EASB_RunWriteTotalsStep(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        EASB_PackTotals(gpEASBStorage->args.pTotals, gpEASBStorage->pBuffer, gpEASBStorage->nBufferSize);
        eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_HEAD, 0,
                                                          gpEASBStorage->pBuffer, EASB_HEAD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (*peProcess == EASB_PROCESS_COMPLETE && eError == EASB_ERROR_NONE) {
        gpEASBStorage->nHeadState = EASB_RECORD_GOOD;
    }
    return eError;
}

// EASB_STEP_WRITE_IMAGE: writes the game's picture as the IMAG record of its slot. No operation lists it.
static EASBErrorE EASB_RunWriteImageStep(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        EASB_PackImage(gpEASBStorage->args.pImage, 1, gpEASBStorage->pBuffer, gpEASBStorage->nBufferSize);
        eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_IMAG,
                                                          gpEASBStorage->nSlot, gpEASBStorage->pBuffer,
                                                          EASB_IMAG_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    return eError;
}

// EASB_STEP_WRITE_PRODUCT: writes the game's record to its slot, which then is its own.
static EASBErrorE EASB_RunWriteProductStep(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        EASB_PackProduct(gpEASBStorage->args.pProduct, gpEASBStorage->pBuffer, gpEASBStorage->nBufferSize);
        eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                          gpEASBStorage->nSlot, gpEASBStorage->pBuffer,
                                                          EASB_PROD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (*peProcess == EASB_PROCESS_COMPLETE && eError == EASB_ERROR_NONE) {
        gpEASBStorage->nSlotKind = EASB_SLOT_OWN;
        gpEASBStorage->aProductStates[gpEASBStorage->nSlot] = EASB_RECORD_GOOD;
    }
    return eError;
}

// EASB_STEP_CREATE: creates the Bio file with its comment and icon, and forgets the records and the slot of
// any before it. The file is not open yet.
static EASBErrorE EASB_RunCreateStep(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 1) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        eError = EASB_SetSystemData(gpEASBStorage->args.pHeader);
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
        memset(gpEASBStorage->aProductStates, 0, sizeof(gpEASBStorage->aProductStates));
        gpEASBStorage->nSlotKind = EASB_SLOT_NONE;
        gpEASBStorage->nSlot = EASB_PRODUCT_NONE;
        gpEASBStorage->bOpenedBefore = 1;
        gpEASBStorage->bFileOpen = 0;
        gpEASBStorage->bCanReopen = 1;
    }
    return eError;
}

// EASB_STEP_DELETE: deletes the Bio file, and forgets its descriptor, its records and this game's slot.
static EASBErrorE EASB_RunDeleteStep(EASBProcessE* peProcess) {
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
            memset(gpEASBStorage->aProductStates, 0, sizeof(gpEASBStorage->aProductStates));
            gpEASBStorage->bFileOpen = 0;
            gpEASBStorage->bCanReopen = 0;
            gpEASBStorage->nSlotKind = EASB_SLOT_NONE;
            gpEASBStorage->nSlot = EASB_PRODUCT_NONE;
        }
    }
    return eError;
}

// EASB_STEP_RECOUNT_TOTALS: reads every record, and adds up the file's totals from the PROD records. A
// corrupt record is marked and left out. It never runs: nothing starts the two repair operations.
static EASBErrorE EASB_RunRecountTotalsStep(EASBProcessE* peProcess) {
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
        memset(gpEASBStorage->aProductStates, 0, sizeof(gpEASBStorage->aProductStates));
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
            gpEASBStorage->nHeadState = EASB_RECORD_GOOD;
        } else if (eError == EASB_ERROR_SECTION_CORRUPT) {
            gpEASBStorage->nHeadState = EASB_RECORD_CORRUPT;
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
            EASB_UnpackProduct(&product, gpEASBStorage->pBuffer, gpEASBStorage->nBufferSize);
            gpEASBStorage->aProductStates[gpEASBStorage->nRecord] = EASB_RECORD_GOOD;
            EASB_AddProductToTotals(&gpEASBStorage->totals, &product);
        } else if (eError == EASB_ERROR_SECTION_CORRUPT) {
            eError = EASB_ERROR_NONE;
            gpEASBStorage->aProductStates[gpEASBStorage->nRecord] = EASB_RECORD_CORRUPT;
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

// EASB_STEP_REPAIR_TOTALS_AND_PRODUCTS: writes a corrupt HEAD record again from the recounted totals, and
// every corrupt PROD record as an empty one. It never runs.
static EASBErrorE EASB_RunRepairTotalsAndProductsStep(EASBProcessE* peProcess) {
    EASBErrorE eError;
    u8 nNext;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(EASB_RECORD_UNKNOWN)) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        gpEASBStorage->nRecord = EASB_PRODUCT_NONE;
        if (gpEASBStorage->nHeadState == EASB_RECORD_CORRUPT) {
            EASB_PackTotals(&gpEASBStorage->totals, gpEASBStorage->pBuffer, gpEASBStorage->nBufferSize);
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
            gpEASBStorage->nHeadState = EASB_RECORD_GOOD;
            nNext = 0;
        } else {
            gpEASBStorage->aProductStates[nNext] = EASB_RECORD_GOOD;
            nNext++;
        }
        gpEASBStorage->nRecord = nNext;
        while (gpEASBStorage->nRecord < EASB_MAX_PRODUCTS) {
            if (gpEASBStorage->aProductStates[gpEASBStorage->nRecord] == EASB_RECORD_CORRUPT) {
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

// EASB_STEP_REPAIR_PRODUCTS: writes every corrupt PROD record again, this game's from the record it plays
// with and the others empty. It never runs.
static EASBErrorE EASB_RunRepairProductsStep(EASBProcessE* peProcess) {
    EASBErrorE eError;
    u8 nNext;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (EASB_IsAnyRecordInState(EASB_RECORD_UNKNOWN)) {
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
            gpEASBStorage->aProductStates[gpEASBStorage->nRecord] = EASB_RECORD_GOOD;
            nNext++;
        }
        gpEASBStorage->nRecord = nNext;
        while (gpEASBStorage->nRecord < EASB_MAX_PRODUCTS) {
            if (gpEASBStorage->aProductStates[gpEASBStorage->nRecord] == EASB_RECORD_CORRUPT) {
                if (gpEASBStorage->nRecord == gpEASBStorage->nSlot) {
                    EASB_PackProduct(gpEASBStorage->args.pProduct, gpEASBStorage->pBuffer,
                                     gpEASBStorage->nBufferSize);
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

// EASB_STEP_WRITE_NEW_PRODUCTS: writes a new file's PROD records: this game's in slot 0, and the rest
// empty.
static EASBErrorE EASB_RunWriteNewProductsStep(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        memset(gpEASBStorage->aProductStates, 0, sizeof(gpEASBStorage->aProductStates));
        EASB_PackProduct(gpEASBStorage->args.pProduct, gpEASBStorage->pBuffer, gpEASBStorage->nBufferSize);
        gpEASBStorage->nRecord = 0;
        eError = EASB_ErrorFromTagError(TagFileWriteStart(&gpEASBStorage->session, EASB_TAG_PROD,
                                                          gpEASBStorage->nRecord, gpEASBStorage->pBuffer,
                                                          EASB_PROD_SIZE));
        *peProcess = EASB_PROCESS_CONTINUE;
    } else if (*peProcess == EASB_PROCESS_CONTINUE) {
        eError = EASB_UpdateTagFile(peProcess);
    }
    if (eError == EASB_ERROR_NONE && *peProcess == EASB_PROCESS_COMPLETE) {
        gpEASBStorage->aProductStates[gpEASBStorage->nRecord] = EASB_RECORD_GOOD;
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

// EASB_STEP_WRITE_NEW_IMAGES: writes a new file's IMAG records: the game's picture in slot 0, and the rest
// empty. No operation lists it.
static EASBErrorE EASB_RunWriteNewImagesStep(EASBProcessE* peProcess) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (peProcess == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage->bFileOpen == 0) {
        return EASB_ERROR_INTERNAL;
    }
    if (*peProcess == EASB_PROCESS_NONE) {
        EASB_PackImage(gpEASBStorage->args.pImage, 1, gpEASBStorage->pBuffer, gpEASBStorage->nBufferSize);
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

// Starts the storage code, with no file, slot or operation yet. pCallbacks, the memory-card callbacks, are
// copied.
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
    gpEASBStorage->pStep = NULL;
    gpEASBStorage->nSlotKind = EASB_SLOT_NONE;
    gpEASBStorage->nSlot = EASB_PRODUCT_NONE;
    gpEASBStorage->pBuffer = NULL;
    memset(&gpEASBStorage->nHeadState, 0, sizeof(gpEASBStorage->nHeadState));
    memset(gpEASBStorage->aProductStates, 0, sizeof(gpEASBStorage->aProductStates));
    // The buffer holds the biggest record.
    gpEASBStorage->nBufferSize = EASB_HEAD_SIZE;
    if (gpEASBStorage->nBufferSize < EASB_PROD_SIZE) {
        gpEASBStorage->nBufferSize = EASB_PROD_SIZE;
    }
    if (gpEASBStorage->nBufferSize < EASB_IMAG_SIZE) {
        gpEASBStorage->nBufferSize = EASB_IMAG_SIZE;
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
                                                    gpEASBStorage->nBufferSize, TAG_MODE_ANY));
        gpEASBStorage->pBuffer = NULL;
    } else {
        eError = EASB_ERROR_NONE;
    }
    TibExtMemFree(gpEASBStorage->uHeapID, gpEASBStorage, sizeof(EASBStorage), 4);
    gpEASBStorage = NULL;
    return eError;
}

// Starts an operation with pArgs, unless one is running. The clean-up works on the failed operation's file,
// any other on the one kept in savedSession. The tag-file library is started first if the operation needs it.
static EASBErrorE EASB_StartOperation(s32 nOperation, EASBStorageArgs* pArgs) {
    SFIODeviceE aDevices[2] = {SFIO_DEVICE_FIRST, SFIO_DEVICE_INVALID};
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (gpEASBStorage->nOperation == EASB_OPERATION_NONE) {
        if (gEASBStorageOps[nOperation].bStartTagFile) {
            eError = EASB_StartTagFile(&gpEASBStorage->callbacks, aDevices);
        }
        if (eError == EASB_ERROR_NONE) {
            gpEASBStorage->nOperation = nOperation;
            gpEASBStorage->eStepProcess = EASB_PROCESS_NONE;
            gpEASBStorage->pStep = gEASBStorageOps[nOperation].aSteps;
            gpEASBStorage->nResult = EASB_ERROR_NONE;
            gpEASBStorage->nFailedOperation = EASB_OPERATION_NONE;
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

// Ends an operation whose steps are all done, and keeps its file for the next one, except after the clean-up
// (EASB_OPERATION_ERROR), whose result is the error of the operation that failed. The tag-file library is
// shut down if the operation ends with that. The branch for EASB_OPERATION_REPAIR never runs: nothing
// starts it.
static EASBErrorE EASB_FinishOperation(s32 nOperation) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (nOperation == gpEASBStorage->nOperation) {
        gpEASBStorage->nOperation = EASB_OPERATION_NONE;
        gpEASBStorage->eStepProcess = EASB_PROCESS_NONE;
        gpEASBStorage->pStep = NULL;
        gpEASBStorage->nRecord = 0;
        if (gEASBStorageOps[nOperation].bStopTagFile) {
            eError = EASB_StopTagFile();
            gpEASBStorage->bFileOpen = 0;
        }
        if (nOperation == EASB_OPERATION_ERROR) {
            if (gpEASBStorage->nFailedOperation == EASB_OPERATION_CREATE
                || gpEASBStorage->nFailedOperation == EASB_OPERATION_OPEN) {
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

// After a step fails. A create, open or reopen that the shared file library stopped (TAG_ERROR_SFIO_*) ends
// there, and so does a close or the clean-up itself, whatever the error. After any other failure the clean-up
// operation takes over: it closes the file, then gives the error.
static void EASB_ProcessFailedStep(EASBErrorE* peError, EASBProcessE* peProcess) {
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
        gpEASBStorage->nFailedOperation = nOperation;
        gpEASBStorage->nResult = *peError;
        *peError = EASB_ERROR_NONE;
        return;
    }
    *peProcess = EASB_PROCESS_COMPLETE;
    gpEASBStorage->nOperation = EASB_OPERATION_NONE;
    gpEASBStorage->eStepProcess = EASB_PROCESS_NONE;
    gpEASBStorage->pStep = NULL;
    gpEASBStorage->nRecord = 0;
    if (gEASBStorageOps[nOperation].bStartTagFile || gEASBStorageOps[nOperation].bStopTagFile) {
        if (TagFileIsInitialized()) {
            EASB_StopTagFile();
        }
        gpEASBStorage->bFileOpen = 0;
    }
    if (nOperation == EASB_OPERATION_ERROR) {
        if (gpEASBStorage->nFailedOperation == EASB_OPERATION_CREATE
            || gpEASBStorage->nFailedOperation == EASB_OPERATION_OPEN) {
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

// Runs the current operation's step once. *peProcess says whether the operation goes on, and *pnOperation
// which operation it is.
EASBErrorE EASB_StorageUpdate(EASBProcessE* peProcess, s32* pnOperation) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (gpEASBStorage->nOperation != EASB_OPERATION_NONE && gpEASBStorage->pStep == NULL) {
        return EASB_ERROR_INTERNAL;
    }
    *pnOperation = gpEASBStorage->nOperation;
    if (gpEASBStorage->nOperation == EASB_OPERATION_NONE) {
        *peProcess = EASB_PROCESS_NONE;
        return EASB_ERROR_NONE;
    }
    switch (*gpEASBStorage->pStep) {
    case EASB_STEP_OPEN:
        eError = EASB_RunOpenStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_REOPEN:
        eError = EASB_RunReopenStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_CLOSE:
        eError = EASB_RunCloseStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_FIND_SLOT:
        eError = EASB_RunFindSlotStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_READ_TOTALS:
        eError = EASB_RunReadTotalsStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_MERGE_PRODUCT:
        eError = EASB_RunMergeProductStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_READ_PRODUCTS:
        eError = EASB_RunReadProductsStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_WRITE_PRODUCT:
        eError = EASB_RunWriteProductStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_READ_IMAGES:
        eError = EASB_RunReadImagesStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_WRITE_IMAGE:
        eError = EASB_RunWriteImageStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_WRITE_TOTALS:
        eError = EASB_RunWriteTotalsStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_CREATE:
        eError = EASB_RunCreateStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_INIT_TOTALS:
        eError = EASB_RunInitTotalsStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_DELETE:
        eError = EASB_RunDeleteStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_RECOUNT_TOTALS:
        eError = EASB_RunRecountTotalsStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_REPAIR_TOTALS_AND_PRODUCTS:
        eError = EASB_RunRepairTotalsAndProductsStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_REPAIR_PRODUCTS:
        eError = EASB_RunRepairProductsStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_WRITE_NEW_PRODUCTS:
        eError = EASB_RunWriteNewProductsStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_WRITE_NEW_IMAGES:
        eError = EASB_RunWriteNewImagesStep(&gpEASBStorage->eStepProcess);
        break;
    case EASB_STEP_CHECK_RECORDS:
        eError = EASB_RunCheckRecordsStep(&gpEASBStorage->eStepProcess);
        break;
    default:
        eError = EASB_ERROR_UNKNOWN;
        break;
    }
    *peProcess = gpEASBStorage->eStepProcess;
    if (gpEASBStorage->eStepProcess == EASB_PROCESS_COMPLETE && eError == EASB_ERROR_NONE) {
        gpEASBStorage->pStep++;
        if (*gpEASBStorage->pStep != EASB_STEP_END) {
            gpEASBStorage->eStepProcess = EASB_PROCESS_NONE;
            *peProcess = EASB_PROCESS_CONTINUE;
        } else {
            eError = EASB_FinishOperation(gpEASBStorage->nOperation);
        }
    }
    if (eError != EASB_ERROR_NONE) {
        EASB_ProcessFailedStep(&eError, peProcess);
    }
    return eError;
}

// Starts opening the Bio file. If none has been opened or created yet, the file's totals and record are added
// to the game's; otherwise it is only opened again, if it can be.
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

// Starts making a new Bio file on eDevice; SFIO_DEVICE_INVALID leaves the choice to the library.
EASBErrorE EASB_StartCreate(EASBTotals* pTotals, EASBProduct* pProduct, SFIODeviceE eDevice, void* pHeader,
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

// Starts writing the totals and the game's record, which needs a slot. pImage is not written.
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

// How this game's slot was picked (an EASBSlotKind); EASB_ERROR_NOFILE if it has none yet.
EASBErrorE EASB_GetStorageSlotKind(s32* pnSlotKind) {
    EASBErrorE eError;

    eError = EASB_ERROR_NONE;
    if (pnSlotKind == NULL) {
        return EASB_ERROR_NULL_PARAMETERS;
    }
    if (gpEASBStorage == NULL) {
        return EASB_ERROR_NOT_INITIALIZED;
    }
    *pnSlotKind = gpEASBStorage->nSlotKind;
    if (*pnSlotKind == EASB_SLOT_NONE) {
        eError = EASB_ERROR_NOFILE;
    }
    return eError;
}

// The size of the Bio file's records, as the tag file pads them. With bOnCard, which no caller sets, it is
// what they and the header block take on the card.
EASBErrorE EASB_CalcFileSize(u32* pnSize, u8 bOnCard) {
    u32 nRecordSize;
    u32 nEntries;
    SFIOSystemDataT systemData;
    u32 i;

    *pnSize = 0;
    TagFileCalculateDataSize(EASB_HEAD_SIZE, &nRecordSize);
    *pnSize += nRecordSize;
    for (i = 0; i < EASB_MAX_PRODUCTS; i++) {
        TagFileCalculateDataSize(EASB_PROD_SIZE, &nRecordSize);
        *pnSize += nRecordSize;
    }
    if (bOnCard == 1) {
        systemData.uNumBytesData = *pnSize;
        systemData.uNumBytesIcon = SFIO_HEADER_SIZE;
        SFIOCalculateSaveSize(&systemData, pnSize, &nEntries);
    }
    return EASB_ERROR_NONE;
}

// The EASB error for one of the tag-file library's, which is kept too (nLastError).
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

// Starts the tag-file library with the memory-card callbacks and a cipher, keyed with EA's copyright line,
// and allocates the record buffer.
static EASBErrorE EASB_StartTagFile(SFIOCallbacksT* pCallbacks, SFIODeviceE* aDevices) {
    char szKey[] = "Copyright Electronic Arts";
    TagFileParamsT params;
    EASBErrorE eError;
    TagErrorE eTagError;

    params.uMaxTags = 1 + EASB_MAX_PRODUCTS;
    params.pDeviceList = aDevices;
    params.pCallbacks = pCallbacks;
    params.pKey = szKey;
    params.uKeySize = sizeof(szKey);
    params.pCrypt = CryptXORQueryType();
    params.uMemID = gpEASBStorage->uHeapID;
    eError = EASB_ErrorFromTagError(TagFileInit(&params));
    if (eError == EASB_ERROR_NONE && gpEASBStorage->pBuffer == NULL) {
        eTagError = TagFileAlloc((void**)&gpEASBStorage->pBuffer, gpEASBStorage->uHeapID,
                                 gpEASBStorage->nBufferSize, TAG_MODE_ANY);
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

// Runs the tag-file library's current action once. *peProcess says how far it has got, and is
// EASB_PROCESS_COMPLETE on an error.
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
static EASBErrorE EASB_StopTagFile(void) {
    TagErrorE eTagError;
    EASBErrorE eError;

    eTagError = TAG_ERROR_NONE;
    if (gpEASBStorage->pBuffer != NULL) {
        eTagError = TagFileFree(gpEASBStorage->pBuffer, gpEASBStorage->uHeapID, gpEASBStorage->nBufferSize,
                                TAG_MODE_ANY);
        eError = EASB_ErrorFromTagError(eTagError);
        gpEASBStorage->pBuffer = NULL;
    } else {
        eError = EASB_ERROR_UNKNOWN;
    }
    if (eError == EASB_ERROR_NONE) {
        TagFileShutdown();
        eError = EASB_ErrorFromTagError(eTagError);
    }
    return eError;
}

// The operation whose failure the last clean-up followed; EASB_OPERATION_NONE once another has started.
s32 EASB_GetFailedOperation(void) {
    return gpEASBStorage->nFailedOperation;
}

// The memory-card code has opened the Bio file as card file nHandle.
void EASB_SetFileHandle(int nHandle) {
    gpEASBStorage->session.SFIODesc.iHandle = nHandle;
}
