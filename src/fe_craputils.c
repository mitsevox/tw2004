// fe_craputils.c: a save profile's Create-A-Player data and its unlocks. It starts the created golfer's look
// afresh, keeps the golfer's custom animations, unlocks golfers, courses and rewards, and keeps the par 5
// eagles and the sponsor a new profile starts with.

#include "golfer.h"
#include "engine.h"
#include "game/save.h"
#include "charstate.h"
#include "frontend/fe.h"

char gszNoLogoName[] = "NoLogoName";  // a user logo's name until the player names it

static void UserInfo_InitCrAPItemBitArrays(SaveProfile* pProfile);
static void FE_CrAP_ResetSliders(SaveProfile* pProfile);

// Starts a profile's Create-A-Player data afresh: no parts chosen, the sliders in the middle, the assets as
// a new profile has them and no logos.
void FE_CrAP_InitCrAPInfo(SaveProfile* pProfile) {
    int i;

    // the choices, the date, the worn assets and the four bit arrays, which follow each other
    memset(&pProfile->choices, 0,
           sizeof(pProfile->choices) + sizeof(pProfile->nDateMonth) + sizeof(pProfile->nDateDay)
               + sizeof(pProfile->nDateYear) + sizeof(pProfile->aEquippedAssets)
               + sizeof(pProfile->aAssetLocked) + sizeof(pProfile->aAssetOwned)
               + sizeof(pProfile->aAssetNew) + sizeof(pProfile->aAssetMarkedNew));
    memset(pProfile->choices.aParts, -1, sizeof(pProfile->choices.aParts));
    memset(pProfile->choices.aSets, -1, sizeof(pProfile->choices.aSets));
    FE_CrAP_ResetSliders(pProfile);
    UserInfo_InitCrAPItemBitArrays(pProfile);
    for (i = 0; i < SAVE_NUM_LOGOS; i++) {
        strcpy(pProfile->choices.aLogo[i].szName, gszNoLogoName);
    }
}

// Only while the Create-A-Player database exists: the profile owns the level 0 assets, none is new, and the
// locked ones are marked, each tested with its own gender made current. No logo is saved and nothing is worn.
static void UserInfo_InitCrAPItemBitArrays(SaveProfile* pProfile) {
    s8 savedGender;
    s32 numDBEntries;
    s32 i;

    if (FE_CrAP_IsCrAPDBLoaded()) {
        savedGender = FE_CrAP_GetCurrentGender();
        numDBEntries = FE_CrAP_GetNumEntriesInCrAPDB();
        for (i = 0; i < numDBEntries; i++) {
            if (FE_CrAP_GetPartLevelFromAssetIndex(i) == 0) {
                BitArray_SetBit(pProfile->aAssetOwned, i);
            } else {
                BitArray_ClearBit(pProfile->aAssetOwned, i);
            }
            BitArray_ClearBit(pProfile->aAssetNew, i);
            BitArray_ClearBit(pProfile->aAssetMarkedNew, i);
            FE_CrAP_SetCurrentGender(FE_CrAP_GetAssetGender(i));
            if (FE_CrAP_IsItemLocked(i, pProfile)) {
                BitArray_SetBit(pProfile->aAssetLocked, i);
            } else {
                BitArray_ClearBit(pProfile->aAssetLocked, i);
            }
        }
        FE_CrAP_SetCurrentGender(savedGender);
        for (i = 0; i < SAVE_NUM_LOGOS; i++) {
            pProfile->choices.aLogo[i].bSaved = 0;
        }
        for (i = 0; i < CRAP_NUM_ITEM_SLOTS; i++) {
            pProfile->aEquippedAssets[i] = -1;
        }
    }
}

// Puts every slider in the middle.
static void FE_CrAP_ResetSliders(SaveProfile* pProfile) {
    pProfile->choices.aSliders[0] = 50;
    pProfile->choices.aSliders[1] = 50;
    pProfile->choices.aSliders[2] = 50;
    pProfile->choices.aSliders[3] = 50;
    pProfile->choices.aSliders[4] = 50;
    pProfile->choices.aSliders[5] = 50;
    pProfile->choices.aSliders[6] = 50;
    pProfile->choices.aSliders[7] = 50;
    pProfile->choices.aSliders[8] = 50;
    pProfile->choices.aSliders[9] = 50;
    pProfile->choices.aSliders[10] = 50;
    pProfile->choices.aSliders[11] = 50;
    pProfile->choices.aSliders[12] = 50;
    pProfile->choices.aSliders[13] = 50;
    pProfile->choices.aSliders[14] = 50;
    pProfile->choices.aSliders[15] = 50;
    pProfile->choices.aSliders[16] = 50;
    pProfile->choices.aSliders[17] = 50;
    pProfile->choices.aSliders[18] = 50;
    pProfile->choices.aSliders[19] = 50;
    pProfile->choices.aSliders[20] = 50;
    pProfile->choices.aSliders[21] = 50;
    pProfile->choices.aSliders[22] = 50;
    pProfile->choices.aSliders[23] = 50;
    pProfile->choices.aSliders[25] = 50;
    pProfile->choices.aSliders[24] = 50;
}

// Unlocks a golfer and lets the commentary know.
void UserInfo_UnlockGolfer(int nProfile, int golferID) {
    gpSaveData[nProfile].aGolferUnlocked[golferID] = 1;
    EVENT_Trigger(nProfile, EVENT_UNLOCKED_NEW_CHARACTER, NULL, -1);
}

void UserInfo_SetUserFlag(SaveProfile* pProfile, int flagType, u8 bVal) {
    if (bVal) {
        BitArray_SetBit(pProfile->aUserFlags, flagType);
    } else {
        BitArray_ClearBit(pProfile->aUserFlags, flagType);
    }
}

u8 UserInfo_GetUserFlag(SaveProfile* pProfile, int flagType) {
    return BitArray_TestBit(pProfile->aUserFlags, flagType);
}

// Whether the profile can play as the golfer: unlocked in the profile, or available to everyone.
u8 UserInfo_IsGolferAvailable(int nProfile, int golferID) {
    if (golferID < FIRST_CREATED_GOLFER) {
        if (gpSaveData[nProfile].aGolferUnlocked[golferID]) {
            return 1;
        }
        return (s8)gGolferTable[golferID].bAvailable == 1;
    }
    return (s8)gGolferTable[golferID].bAvailable == 1;
}

// Unlocks a course and lets the commentary know.
void UserInfo_UnlockCourse(int nProfile, int courseID) {
    gpSaveData[nProfile].aCourseUnlocked[courseID] = 1;
    EVENT_Trigger(nProfile, EVENT_UNLOCKED_NEW_COURSE, NULL, -1);
}

u8 UserInfo_IsCourseUnlocked(int nProfile, int courseID) {
    return gpSaveData[nProfile].aCourseUnlocked[courseID] != 0;
}

void UserInfo_UnlockReward(int nProfile, int nReward) {
    gpSaveData[nProfile].aRewardUnlocked[nReward] = 1;
}

// Lets choice 2 of GM_vIsCourseChoiceUnlocked be picked.
void UserInfo_UnlockCourseSlot21(int nProfile) {
    gpSaveData[nProfile].aCourseUnlocked[COURSE_NA] = 1;
}

u8 UserInfo_IsCourseSlot21Unlocked(int nProfile) {
    return gpSaveData[nProfile].aCourseUnlocked[COURSE_NA] != 0;
}

// Unlocks Tiger's Dream 18, choice 3 of GM_vIsCourseChoiceUnlocked.
void UserInfo_UnlockTigersDream18(int nProfile) {
    gpSaveData[nProfile].aCourseUnlocked[COURSE_TIGERS_DREAM_18] = 1;
}

u8 UserInfo_IsTigersDream18Unlocked(int nProfile) {
    return gpSaveData[nProfile].aCourseUnlocked[COURSE_TIGERS_DREAM_18] != 0;
}

int UserInfo_GetNumLadderEventsWon(int nProfile) {
    int nWon = 0;
    int i;

    for (i = 0; i < LADDER_NUM_EVENTS; i++) {
        if (gpSaveData[nProfile].aLadderAward[i].bWon) {
            nWon++;
        }
    }
    return nWon;
}

// Adds an animation to the created golfer's choices. A full list ignores it; the swing is replaced.
void FE_CrAP_AddCustomAnimation(SaveProfile* pProfile, int category, char* animName) {
    switch (category) {
    case CUSTOMANIM_SWING:
        strcpy(pProfile->choices.szSwingAnim, animName);
        pProfile->choices.nSwingAnims = 1;
        break;
    case CUSTOMANIM_GOOD_PUTT:
        if (pProfile->choices.nGoodPuttAnims < CRAP_MAX_CUSTOM_ANIMS) {
            strcpy(pProfile->choices.aGoodPuttAnims[pProfile->choices.nGoodPuttAnims], animName);
            pProfile->choices.nGoodPuttAnims++;
        }
        break;
    case CUSTOMANIM_BAD_PUTT:
        if (pProfile->choices.nBadPuttAnims < CRAP_MAX_CUSTOM_ANIMS) {
            strcpy(pProfile->choices.aBadPuttAnims[pProfile->choices.nBadPuttAnims], animName);
            pProfile->choices.nBadPuttAnims++;
        }
        break;
    }
}

// Takes an animation out of the created golfer's choices, closing the gap it leaves. The swing goes whatever
// animName is.
void FE_CrAP_RemoveCustomAnimation(SaveProfile* pProfile, int category, char* animName) {
    int slotNum;
    int i;

    switch (category) {
    case CUSTOMANIM_SWING:
        pProfile->choices.nSwingAnims = 0;
        break;
    case CUSTOMANIM_GOOD_PUTT:
        slotNum = -1;
        for (i = 0; i < pProfile->choices.nGoodPuttAnims; i++) {
            if (strcmp(animName, pProfile->choices.aGoodPuttAnims[i]) == 0) {
                slotNum = i;
                break;
            }
        }
        if (slotNum >= 0) {
            for (; slotNum < pProfile->choices.nGoodPuttAnims - 1; slotNum++) {
                strcpy(pProfile->choices.aGoodPuttAnims[slotNum],
                       pProfile->choices.aGoodPuttAnims[slotNum + 1]);
            }
            pProfile->choices.nGoodPuttAnims--;
        }
        break;
    case CUSTOMANIM_BAD_PUTT:
        slotNum = -1;
        for (i = 0; i < pProfile->choices.nBadPuttAnims; i++) {
            if (strcmp(animName, pProfile->choices.aBadPuttAnims[i]) == 0) {
                slotNum = i;
                break;
            }
        }
        if (slotNum >= 0) {
            for (; slotNum < pProfile->choices.nBadPuttAnims - 1; slotNum++) {
                strcpy(pProfile->choices.aBadPuttAnims[slotNum],
                       pProfile->choices.aBadPuttAnims[slotNum + 1]);
            }
            pProfile->choices.nBadPuttAnims--;
        }
        break;
    }
}

u8 FE_CrAP_IsCustomAnimationSelected(SaveProfile* pProfile, int category, char* animName) {
    int i;

    switch (category) {
    case CUSTOMANIM_GOOD_PUTT:
        for (i = 0; i < pProfile->choices.nGoodPuttAnims; i++) {
            if (strcmp(pProfile->choices.aGoodPuttAnims[i], animName) == 0) {
                return 1;
            }
        }
        break;
    case CUSTOMANIM_BAD_PUTT:
        for (i = 0; i < pProfile->choices.nBadPuttAnims; i++) {
            if (strcmp(pProfile->choices.aBadPuttAnims[i], animName) == 0) {
                return 1;
            }
        }
        break;
    case CUSTOMANIM_SWING:
        for (i = 0; i < pProfile->choices.nSwingAnims; i++) {
            if (strcmp(pProfile->choices.szSwingAnim, animName) == 0) {
                return 1;
            }
        }
        break;
    }
    return 0;
}

// Signs the sponsor a new profile starts with.
void FE_SetStartingSponsor(s16 nSponsor) {
    gStartingSponsor.bSigned = 1;
    gStartingSponsor.nSponsor = nSponsor;
}

int FE_GetStartingSponsor(void) {
    return gStartingSponsor.nSponsor;
}

// One of the profile's records of a par 5 (numbered by GM_ConvertCourseAndHoleToPar5EagleIndex).
int UserInfo_GetPar5EagleStat(SaveProfile* pProfile, int statType, int courseAndHole) {
    u8 bFirst = courseAndHole < SAVE_NUM_FIRST_PAR5S;

    switch (statType) {
    case PAR5STAT_EAGLED:
        if (bFirst) {
            return pProfile->bPar5Eagled[courseAndHole];
        }
        return pProfile->bPar5EagledExtra[courseAndHole - SAVE_NUM_FIRST_PAR5S];
    case PAR5STAT_DATE:
        if (bFirst) {
            return pProfile->nPar5EagleDate[courseAndHole];
        }
        return pProfile->nPar5EagleDateExtra[courseAndHole - SAVE_NUM_FIRST_PAR5S];
    }
    return -1;
}

void UserInfo_SetPar5EagleStat(SaveProfile* pProfile, int statType, int courseAndHole, int iValue) {
    u8 bFirst = courseAndHole < SAVE_NUM_FIRST_PAR5S;

    switch (statType) {
    case PAR5STAT_EAGLED:
        if (bFirst) {
            pProfile->bPar5Eagled[courseAndHole] = iValue;
        } else {
            pProfile->bPar5EagledExtra[courseAndHole - SAVE_NUM_FIRST_PAR5S] = iValue;
        }
        break;
    case PAR5STAT_DATE:
        if (bFirst) {
            pProfile->nPar5EagleDate[courseAndHole] = iValue;
        } else {
            pProfile->nPar5EagleDateExtra[courseAndHole - SAVE_NUM_FIRST_PAR5S] = iValue;
        }
        break;
    }
}
