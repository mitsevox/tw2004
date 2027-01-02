// user.c: the save profiles. Allocates them at start-up (gpSaveData, one per player slot), sets a
// profile up as a new one, and tests the cheat codes typed in the menus, whose unlocks hold for every
// profile (gpPasswordUnlocks).

#include "game/save.h"
#include "game.h"
#include "frontend/fe.h"
#include "charstate.h"
#include "game/modes/pgatour.h"
#include "game/modes/pgatoursim.h"

SaveProfile* gpSaveData;
SaveProfile* gpPasswordUnlocks;
SponsorSlot  gStartingSponsor;
u32 gPasswordEnteredBits[8];
u32 gSponsorPasswordBits[CRAP_NUM_SPONSORS];

static void UserInfo_ResetGolferData(SaveProfile* pProfile);

// The sponsors' cheat codes, in the order of gCrAPSponsorNames.
char* gSponsorPasswords[CRAP_NUM_SPONSORS] = {
    "91treSTR", "cgTR78qw", "CL45etUB", "lsfkajfd", "lsfkajfd", "FDGH597i", "YJHk342B", "Uit45TW6",
    "lsfkajfd", "kjnMR3qv", "R453DrTe", "BRi3498Z", "CXCbr883", "cDsa2fgY", "CXCbr883", "TS345329",
};

// Once, at start-up: allocates the save profiles and the unlocks that hold for every profile, and sets
// each of them up. No sponsor is signed yet for a new profile.
void UserManager_OpenOnce(void) {
    int i;

    gStartingSponsor.bSigned = 0;
    gStartingSponsor.nSponsor = 0;
    gpSaveData = Circular_MemAllocFunc(SAVE_NUM_SLOTS * sizeof(SaveProfile), MEMTYPE_SYSTEM, 32, "user.c",
                                       97);
    gpPasswordUnlocks = Circular_MemAllocFunc(sizeof(SaveProfile), MEMTYPE_SYSTEM, 32, "user.c", 98);
    for (i = 0; i < SAVE_NUM_SLOTS; i++) {
        UserInfo_InitSlot(i);
    }
    PasswordManager_SetDefaults();
}

// Frees what UserManager_OpenOnce allocated, once the game's outer loop ends.
void UserManager_CloseOnce(void) {
    Circular_MemFreeFunc(gpSaveData);
    Circular_MemFreeFunc(gpPasswordUnlocks);
}

// Whether a cheat that only sets a bit is on.
u8 PasswordManager_IsPasswordEntered(PasswordType passwordType) {
    return BitArray_TestBit(gPasswordEnteredBits, passwordType);
}

// Whether the code of sponsor index (gSponsorPasswords) was entered.
u8 PasswordManager_IsSponsorshipPasswordEntered(int index) {
    return BitArray_TestBit(gSponsorPasswordBits, index);
}

// Tests a code typed in the menus (GM_vTestPassword). If it is a cheat, sets what it unlocks, for every
// profile, and returns 1; else 0. Only SHERWOOD TARGET may be typed in any mix of cases.
u8 PasswordManager_TestPassword(char* password) {
    s32 aItemTypes[NUM_ITEM_PASSWORDS] = {PASSWORD_A, PASSWORD_B, PASSWORD_C, PASSWORD_D, PASSWORD_E};
    char aszItemCodes[NUM_ITEM_PASSWORDS][32] = {"A", "B", "C", "D", "E"};
    int i;

    if (strcmp(password, "THEKITCHENSINK") == 0) {
        for (i = 0; i < FIRST_CREATED_GOLFER; i++) {
            gpPasswordUnlocks->aGolferUnlocked[i] = 1;
        }
        for (i = 0; i < NUM_COURSE_DATA; i++) {
            gpPasswordUnlocks->aCourseUnlocked[i] = 1;
        }
        gpPasswordUnlocks->aCourseUnlocked[COURSE_NA] = 1;
        gpPasswordUnlocks->aCourseUnlocked[COURSE_TIGERS_DREAM_18] = 1;
        for (i = 0; i < SAVE_NUM_REWARDS; i++) {
            gpPasswordUnlocks->aRewardUnlocked[i] = 1;
        }
        gpPasswordUnlocks->nTourCardLevel = 1;
        gFEState.bTourCardWithheld = 0;
        return 1;
    }
    if (strcmp(password, "ALLTHETRACKS") == 0) {
        for (i = 0; i < NUM_COURSE_DATA; i++) {
            gpPasswordUnlocks->aCourseUnlocked[i] = 1;
        }
        gpPasswordUnlocks->aCourseUnlocked[COURSE_NA] = 1;
        gpPasswordUnlocks->aCourseUnlocked[COURSE_TIGERS_DREAM_18] = 1;
        for (i = 0; i < SAVE_NUM_REWARDS; i++) {
            gpPasswordUnlocks->aRewardUnlocked[i] = 1;
        }
        return 1;
    }
    if (strcmp(password, "CANYOUPICKONE") == 0) {
        for (i = 0; i < FIRST_CREATED_GOLFER; i++) {
            gpPasswordUnlocks->aGolferUnlocked[i] = 1;
        }
        return 1;
    }
    // One golfer each.
    if (strcmp(password, "4REDSHIRTS") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[GOLFER_SUPERTIGER_e] = 1;
        return 1;
    }
    if (strcmp(password, "ACEINTHEHOLE") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[2] = 1;
        return 1;
    }
    if (strcmp(password, "DISCOKING") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[8] = 1;
        return 1;
    }
    if (strcmp(password, "SHORTGAME") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[15] = 1;
        return 1;
    }
    if (strcmp(password, "DWILBY") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[17] = 1;
        return 1;
    }
    if (strcmp(password, "EMERALDCHAMP") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[19] = 1;
        return 1;
    }
    if (strcmp(password, "TRAVELER") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[20] = 1;
        return 1;
    }
    if (strcmp(password, "BEVERLYHILLS") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[25] = 1;
        return 1;
    }
    if (strcmp(password, "THENEWLEFTY") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[27] = 1;
        return 1;
    }
    if (strcmp(password, "CEDDYBEAR") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[9] = 1;
        return 1;
    }
    if (strcmp(password, "DTBROWN") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[6] = 1;
        return 1;
    }
    if (strcmp(password, "EDDIE") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[16] = 1;
        return 1;
    }
    if (strcmp(password, "ERUPTION") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[26] = 1;
        return 1;
    }
    if (strcmp(password, "ICYONE") == 0) {
        gpPasswordUnlocks->aGolferUnlocked[29] = 1;
        return 1;
    }
    if (stricmp(password, "SHERWOOD TARGET") == 0) {
        BitArray_SetBit(gPasswordEnteredBits, PASSWORD_SHERWOOD_TARGET);
        return 1;
    }
    // Tested, but it unlocks nothing.
    if (strcmp(password, "ALLOFITSFREE") == 0) {
    }
    for (i = 0; i < CRAP_NUM_SPONSORS; i++) {
        if (strcmp(password, gSponsorPasswords[i]) == 0) {
            BitArray_SetBit(gSponsorPasswordBits, i);
            return 1;
        }
    }
    for (i = 0; i < NUM_ITEM_PASSWORDS; i++) {
        if (strcmp(password, aszItemCodes[i]) == 0) {
            BitArray_SetBit(gPasswordEnteredBits, aItemTypes[i]);
            return 1;
        }
    }
    return 0;
}

// Resets the unlocks that hold for every profile to a new profile's, with no money, and turns every cheat
// off.
void PasswordManager_SetDefaults(void) {
    int i;

    UserInfo_ResetUserInfo(gpPasswordUnlocks);
    BitArray_ClearArray(gPasswordEnteredBits, NUM_PASSWORDS);
    BitArray_ClearArray(gSponsorPasswordBits, CRAP_NUM_SPONSORS);
    gpPasswordUnlocks->bActive = 0;
    for (i = 0; i < NUM_START_UNLOCKED_GOLFERS; i++) {
        gpPasswordUnlocks->aGolferUnlocked[gStartUnlockedGolfers[i]] = 1;
    }
    for (i = 0; i < NUM_COURSE_DATA; i++) {
        gpPasswordUnlocks->aCourseUnlocked[i] = 1;
    }
    gpPasswordUnlocks->aCourseUnlocked[COURSE_NA] = 1;
    gpPasswordUnlocks->aCourseUnlocked[COURSE_TIGERS_DREAM_18] = 1;
    for (i = 0; i < NUM_START_LOCKED_COURSES; i++) {
        gpPasswordUnlocks->aCourseUnlocked[gStartLockedCourses[i]] = 0;
    }
    gpPasswordUnlocks->aCourseUnlocked[COURSE_NA] = 1;
    gpPasswordUnlocks->aCourseUnlocked[COURSE_TIGERS_DREAM_18] = 1;
    for (i = 0; i < SAVE_NUM_REWARDS; i++) {
        gpPasswordUnlocks->aRewardUnlocked[i] = 0;
    }
    gpPasswordUnlocks->aRewardUnlocked[0] = 1;

    gpPasswordUnlocks->nTotalCash = 0;
    gpPasswordUnlocks->nCurrentCash = 0;
    gpPasswordUnlocks->nStrokeRounds = 0;
    gpPasswordUnlocks->nStrokeRoundStrokes = 0;
    gpPasswordUnlocks->nRounds = 0;
    gpPasswordUnlocks->nPuttHoles = 0;
    gpPasswordUnlocks->nPutts = 0;
    gpPasswordUnlocks->nDrives = 0;
    gpPasswordUnlocks->nDriveDistance = 0;
    gpPasswordUnlocks->nFairways = 0;
    gpPasswordUnlocks->nFairwaysHit = 0;
    gpPasswordUnlocks->nHoles = 0;
    gpPasswordUnlocks->nGreensHit = 0;
    gpPasswordUnlocks->nLongestDrive = 0;
    gpPasswordUnlocks->nLongestPutt = 0;
    gpPasswordUnlocks->nBestRound = 0;
    gpPasswordUnlocks->bChanged = 0;
    for (i = 0; i < LADDER_NUM_EVENTS; i++) {
        gpPasswordUnlocks->aLadderAward[i].bWon = 0;
    }
    for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
        gpPasswordUnlocks->aTourWins[i].award.bWon = 0;
    }
    for (i = 0; i < SAVE_NUM_TOUR_AWARDS; i++) {
        gpPasswordUnlocks->aTourAward[i].bWon = 0;
    }
    for (i = 0; i < SAVE_NUM_MONEY_LIST_AWARDS; i++) {
        gpPasswordUnlocks->aMoneyListAward[i].bWon = 0;
    }
    for (i = 0; i < RTE_NUM_EVENTS; i++) {
        gpPasswordUnlocks->aRTEAward[i].bWon = 0;
    }
    for (i = 0; i < SAVE_NUM_PAR5S; i++) {
        UserInfo_SetPar5EagleStat(gpPasswordUnlocks, PAR5STAT_EAGLED, i, 0);
    }
    for (i = 0; i < SAVE_NUM_CHALLENGE_GROUPS; i++) {
        gpPasswordUnlocks->aMedal[i] = CHALLENGE_MEDAL_NONE;
    }
    gpPasswordUnlocks->nUnreadMedal = CHALLENGE_MEDAL_NONE;

    gpPasswordUnlocks->nHolesInOne = 0;
    gpPasswordUnlocks->nAlbatrosses = 0;
    gpPasswordUnlocks->nEagles = 0;
    gpPasswordUnlocks->nBirdies = 0;
    gpPasswordUnlocks->nPars = 0;
    gpPasswordUnlocks->nBogeys = 0;
    gpPasswordUnlocks->nDoubleBogeys = 0;
    for (i = 0; i < SAVE_NUM_AWARDS; i++) {
        gpPasswordUnlocks->aAward[i].bWon = 0;
    }
    for (i = 0; i < NUM_CADDIE_TIPS; i++) {
        gpPasswordUnlocks->aTipsSeen[i] = 0;
    }
    gpPasswordUnlocks->bCaddieTipsOff = 0;
    gpPasswordUnlocks->nTourCardLevel = 0;
}

// Sets save slot nSlot up as a new profile named "USER<nSlot + 1>", not loaded in the menus.
void UserInfo_InitSlot(int nSlot) {
    char szName[16];

    gFEState.aLoaded[nSlot] = 0;
    UserInfo_ResetUserInfo(&gpSaveData[nSlot]);
    sprintf(szName, "USER%d", nSlot + 1);
    strcpy(gpSaveData[nSlot].szName, szName);
}

// Makes slot 0's profile active and loaded, under the name "Dummy", when none is loaded there.
void UserInfo_CreateDummyUserInfo(void) {
    SaveProfile* pProfile = gpSaveData;

    if (gFEState.aLoaded[0] == 0) {
        strcpy(pProfile->szName, "Dummy");
        pProfile->bActive = 1;
        gFEState.aLoaded[0] = 1;
    }
}

// Sets a save profile up as a new one: not active, the starting golfers and courses and reward 0
// unlocked, the starting cash, nothing won or played, the default created golfer, and the starting
// sponsor signed if there is one. In the menus it is named after the slot they work on.
void UserInfo_ResetUserInfo(SaveProfile* pProfile) {
    int i;
    int j;

    memset(pProfile, 0, sizeof(SaveProfile));
    pProfile->bActive = 0;
    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        sprintf(pProfile->szName, "User %d", gpFEProfile->nSlot + 1);
    } else {
        strcpy(pProfile->szName, "NoName");
    }
    pProfile->szName[SAVE_SECOND_NAME] = 0;

    for (i = 0; i < FIRST_CREATED_GOLFER; i++) {
        pProfile->aGolferUnlocked[i] = 0;
    }
    for (i = 0; i < PGA_NUM_SPONSORSHIPS; i++) {
        pProfile->aSponsor[i].bSigned = 0;
        pProfile->aSponsor[i].nSponsor = 0;
    }
    for (i = 0; i < NUM_START_UNLOCKED_GOLFERS; i++) {
        pProfile->aGolferUnlocked[gStartUnlockedGolfers[i]] = 1;
    }
    for (i = 0; i < NUM_COURSE_DATA; i++) {
        pProfile->aCourseUnlocked[i] = 1;
    }
    pProfile->aCourseUnlocked[COURSE_NA] = 1;
    pProfile->aCourseUnlocked[COURSE_TIGERS_DREAM_18] = 1;
    for (i = 0; i < NUM_START_LOCKED_COURSES; i++) {
        pProfile->aCourseUnlocked[gStartLockedCourses[i]] = 0;
    }
    pProfile->aCourseUnlocked[COURSE_NA] = 1;
    pProfile->aCourseUnlocked[COURSE_TIGERS_DREAM_18] = 1;
    for (i = 0; i < SAVE_NUM_REWARDS; i++) {
        pProfile->aRewardUnlocked[i] = 0;
    }
    pProfile->aRewardUnlocked[0] = 1;

    pProfile->nTotalCash = 0;
    pProfile->nUnread = 0;
    if (PasswordManager_IsPasswordEntered(PASSWORD_ALL_FREE)) {
        pProfile->nCurrentCash = 1000000000;
    } else {
        pProfile->nCurrentCash = gFEState.nMCRewardMoney + SAVE_START_CASH;
        if (gStartingSponsor.bSigned) {
            pProfile->nCurrentCash += GameModeDriverPGATour_GetSponsorshipStartCash(0);
        }
    }

    pProfile->nStrokeRounds = 0;
    pProfile->nStrokeRoundStrokes = 0;
    pProfile->nRounds = 0;
    pProfile->nPuttHoles = 0;
    pProfile->nPutts = 0;
    pProfile->nDrives = 0;
    pProfile->nDriveDistance = 0;
    pProfile->nFairways = 0;
    pProfile->nFairwaysHit = 0;
    pProfile->nHoles = 0;
    pProfile->nGreensHit = 0;
    pProfile->nLongestDrive = 0;
    pProfile->nLongestPutt = 0;
    pProfile->nBestRound = 0;
    pProfile->bChanged = 0;
    for (i = 0; i < LADDER_NUM_EVENTS; i++) {
        pProfile->aLadderAward[i].bWon = 0;
    }
    for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
        pProfile->aTourWins[i].award.bWon = 0;
    }
    for (i = 0; i < SAVE_NUM_TOUR_AWARDS; i++) {
        pProfile->aTourAward[i].bWon = 0;
    }
    for (i = 0; i < SAVE_NUM_MONEY_LIST_AWARDS; i++) {
        pProfile->aMoneyListAward[i].bWon = 0;
    }
    for (i = 0; i < RTE_NUM_EVENTS; i++) {
        pProfile->aRTEAward[i].bWon = 0;
    }
    for (i = 0; i < SAVE_NUM_PAR5S; i++) {
        UserInfo_SetPar5EagleStat(pProfile, PAR5STAT_EAGLED, i, 0);
    }
    for (i = 0; i < SAVE_NUM_CHALLENGE_GROUPS; i++) {
        pProfile->aMedal[i] = CHALLENGE_MEDAL_NONE;
    }
    pProfile->nUnreadMedal = CHALLENGE_MEDAL_NONE;

    pProfile->nHolesInOne = 0;
    pProfile->nAlbatrosses = 0;
    pProfile->nEagles = 0;
    pProfile->nBirdies = 0;
    pProfile->nPars = 0;
    pProfile->nBogeys = 0;
    pProfile->nDoubleBogeys = 0;
    for (i = 0; i < SAVE_NUM_AWARDS; i++) {
        pProfile->aAward[i].bWon = 0;
    }
    for (i = 0; i < NUM_CADDIE_TIPS; i++) {
        pProfile->aTipsSeen[i] = 0;
    }
    pProfile->bCaddieTipsOff = 0;
    pProfile->nTourCardLevel = 0;

    for (i = 0; i < NUM_SAVED_ROUNDS; i++) {
        pProfile->aSavedRound[i].bInUse = 0;
        pProfile->aSavedRound[i].nMenuOnlyValue = 1;
        for (j = 0; j < 18; j++) {
            pProfile->aSavedRound[i].nHoleNum[j] = -1;
            pProfile->aSavedRound[i].nCourse[j] = 0;
        }
    }

    UserInfo_ResetGolferData(pProfile);
    pProfile->aUnread[0] = 0;
    pProfile->aUnread[1] = 0;
    pProfile->nGolferGlove = 0;
    for (i = 0; i < NUM_STYLE_NAMES; i++) {
        SKA_PackName(&pProfile->aGolferNames[i], "");
    }
    pProfile->nGolferBallType = 0;
    pProfile->nGolferBallLogo = -1;
    GM_PgaTourSim_ClearAllSeasons(&pProfile->tour);
    BitArray_ClearArray(pProfile->aUserFlags, NUM_USERFLAGS);
    FE_CrAP_InitCrAPInfo(pProfile);
    if (gStartingSponsor.bSigned) {
        pProfile->aSponsor[0].bSigned = 1;
        pProfile->aSponsor[0].nSponsor = gStartingSponsor.nSponsor;
    }
}

// Sets the profile's created golfer up as a new one: every attribute 10, or ATTR_DEMO_SETUP in the demo
// set-up.
static void UserInfo_ResetGolferData(SaveProfile* pProfile) {
    int i;

    memset(&pProfile->createdGolfer, 0, sizeof(GolferData_t));
    pProfile->createdGolfer.available = 1;
    pProfile->createdGolfer.modelID = 0;
    strcpy(pProfile->createdGolfer.lname, "NoName");
    strcpy(pProfile->createdGolfer.fname, "");
    strcpy(pProfile->createdGolfer.nname, "NA");
    pProfile->createdGolfer.clubAvailable = BAG_STANDARD;
    for (i = 0; i < NUM_ATTRS; i++) {
        pProfile->createdGolfer.baseStats[i] = 10;
        if (gSession.uFlags & SESSION_DEMO_SETUP) {
            pProfile->createdGolfer.baseStats[i] = ATTR_DEMO_SETUP;
        }
    }
}

// Names the profile: its name and its created golfer's last name.
void UserInfo_SetUserName(SaveProfile* pProfile, const char* szName) {
    strcpy(pProfile->createdGolfer.lname, szName);
    strcpy(pProfile->szName, szName);
}
