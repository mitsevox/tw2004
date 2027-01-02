// FE_Manager.c: the front end's manager: it starts and closes the menus, keeps the profile they work on
// (gpFEProfile) and its backups, queues their movies, picks the pro shop's daily sale, tests what is
// still locked, makes random created golfers and sets the players up when the menus start a game.

#include "engine.h"
#include "ustream.h"
#include "game.h"
#include "charstate.h"
#include "core/easb.h"
#include "frontend/fe.h"
#include "core/goaram.h"
#include "llvideo.h"
#include "core/gameaudio.h"
#include "game/modes/challenge.h"
#include "game/modes/ladder.h"
#include "game/modes/pgatour.h"

#define CRAP_MAX_AVAILABLE_ASSETS 250    // the choices a random pick from a category keeps

FEState gFEState;               // the front end's state: player slots, backup rows, the movie queue
FEProfile* gpFEProfile;         // the profile the menus work on, while the front end runs
u32 gFEBackupAramAddr;          // the profile backups' ARAM address while they are there (0: not)
u32 gFEBackupSize;              // the profile backups' size in bytes (FE_BACKUP_SIZE)
FEBio* gpFEBios;                // the golfers' bios, copied from the 'BIO ' stream object

// What a new profile has unlocked: gStartUnlockedGolfers, but not gStartLockedGolfers, and every course
// but gStartLockedCourses.
s32 gStartLockedCourses[NUM_START_LOCKED_COURSES] = {
    COURSE_BLACK_ROCK_COVE, COURSE_THE_PREDATOR, COURSE_THE_HIGHLANDS, COURSE_JAPAN, COURSE_WALLABY_CREEK,
    COURSE_PENGUIN_FALLS
};
s32 gStartUnlockedGolfers[NUM_START_UNLOCKED_GOLFERS] = {
    0, 18, 21, 3, 5, 7, 11, 23, 10, 13, 14, 28, 22, 24, 4, 12,
};
s32 gStartLockedGolfers[NUM_START_LOCKED_GOLFERS] = {
    9, 16, 6, 26, 29, 2, 8, 15, 17, 19, 20, 25, 27, 1,
};

static void FE_CharBios_FreeStreamMemory(void);
static void FE_Manager_FreeStreamMemory(void);
static void FE_CharBios_LoadBIOfromStream(TStreamData* pStreamData);
static void FE_MakeMoviePathWithSubDir(const char* movieName, const char* subDirName, char* moviePathOut);
static void FE_MakeBioMoviePath(const char* movieName, char* moviePathOut);
static void FE_PreMovieSetup(void);
static void FE_PostMovieSetup(void);
static void FE_InitManager(void);
static void FE_CloseManager(void);
static void FE_CrAP_UpdateSaleInfo(int saleCategory, int gender);
static u8   FE_CrAP_IsAssetUndesirable(s16 category, FE_CrAP_Asset_t* asset);
static u8   FE_CrAP_IsCrazyHairColor(FE_CrAP_Asset_t* pAsset);
static u8   FE_CrAP_IsCrazyHat(FE_CrAP_Asset_t* pAsset);
static u8   FE_CrAP_IsCrazyFaceHairColor(FE_CrAP_Asset_t* pAsset);
static void FE_MoveBackupsToARAM(void);
static void FE_RestoreBackupsFromARAM(void);
static u8   FE_IsHiddenAttribute(int nAttr);

// Sets the front end's state up once, as the game starts: no profile loaded in any player slot, no
// backups and no movie queued.
void FE_vOpenONCE(void) {
    int i;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gFEState.bLoaded[i] = 0;
        gFEState.bCPU[i] = 0;
        gFEState.nBackupRow[i] = -1;
    }
    gFEState.bFirstTime = 1;
    gFEState.bMenuScriptFlag = 1;
    gFEState.nMode = -1;
    gFEState.bDemoStarting = 0;
    gFEState.bTourCardWithheld = 1;
    gFEState.nMCRewardMoney = 0;
    gFEState.nMovieNext = 0;
    gFEState.nMovieFree = 0;
    gFEState.pProfileBackups = NULL;
    UI_InitLoadingBarTilePositions();
    gUILoadingScreen.pPicture = NULL;
}

// Frees the golfers' bios, if they were loaded.
static void FE_CharBios_FreeStreamMemory(void) {
    if (gpFEBios != NULL) {
        Circular_MemFreeFunc(gpFEBios);
        gpFEBios = NULL;
    }
}

// Empty: the manager keeps no stream data of its own.
static void FE_Manager_FreeStreamMemory(void) {
}

// Has the stream loader hand the golfers' bios (the 'BIO ' object) to FE_CharBios_LoadBIOfromStream.
void FE_CharBios_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback(TAG('B', 'I', 'O', ' '), FE_CharBios_LoadBIOfromStream);
}

// Empty: the manager has no stream handler of its own.
void FE_Manager_RegisterStreamClients(void) {
}

void FE_CharBios_UnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback(TAG('B', 'I', 'O', ' '));
}

// The 'BIO ' stream object's handler: keeps a copy of the golfers' bios in gpFEBios and frees the object.
static void FE_CharBios_LoadBIOfromStream(TStreamData* pStreamData) {
    gpFEBios = Circular_MemAllocFunc(pStreamData->uSize, MEMTYPE_LOW, 32, "FE_Manager.c", 285);
    Mem_cpy(gpFEBios, pStreamData->pData, pStreamData->uSize);
    Circular_MemFreeFunc(pStreamData);
}

// Asked while a movie plays: stop it? Any button on any controller does; the arguments are not read.
u8 FE_IsMovieSkipPressed(Video* pVideo, int nArg) {
    int i;
    Input_vUpdate();
    for (i = 0; i < INPUT_NUM_PADS; i++) {
        if (Input_ReadControlPad(i)) {
            return 1;
        }
    }
    return 0;
}

// A movie's path on the disc: "data/movies/<name>.NGC".
void FE_MakeMoviePath(const char* movieName, char* moviePathOut) {
    sprintf(moviePathOut, "data/movies/%s.%s", movieName, "NGC");
}

// A movie's path in a subfolder of the movies folder: "data/movies/<folder>/<name>.NGC".
static void FE_MakeMoviePathWithSubDir(const char* movieName, const char* subDirName, char* moviePathOut) {
    sprintf(moviePathOut, "data/movies/%s/%s.%s", subDirName, movieName, "NGC");
}

// The path of a cameo movie, one of which plays as the game starts.
void FE_MakeCameoMoviePath(const char* movieName, char* moviePathOut) {
    FE_MakeMoviePathWithSubDir(movieName, "cameos", moviePathOut);
}

// The path of a golfer's bio movie.
static void FE_MakeBioMoviePath(const char* movieName, char* moviePathOut) {
    FE_MakeMoviePathWithSubDir(movieName, "bios", moviePathOut);
}

// Adds an entry to the movie queue, a ring, and returns it for the caller to fill in.
FE_MovieInfoEntry* FE_movieGetFreeEntry(void) {
    FE_MovieInfoEntry* pEntry = &gFEState.aMovies[gFEState.nMovieFree++];
    if (gFEState.nMovieFree % FE_NUM_MOVIES == 0) {
        gFEState.nMovieFree = 0;
    }
    return pEntry;
}

u8 FE_movieIsQueueEmpty(void) {
    return gFEState.nMovieFree == gFEState.nMovieNext;
}

// Once a frame: while a movie is queued, fades the menus to black; once they are black, plays the movie,
// takes it off the queue and starts the menu music again.
void FE_movieFade(void) {
    char tempMoviePath[256];
    char bioNameBuffer[32];
    f32 vColor[4];
    FE_MovieInfoEntry* pEntry;
    if (!FE_movieIsQueueEmpty()) {
        vColor[0] = 0.0f;
        vColor[1] = 0.0f;
        vColor[2] = 0.0f;
        vColor[3] = gUIState.fFade;
        PostFx_SetFadeAllViews(1, vColor);
        gUIState.fFade += 0.05f;
        pEntry = &gFEState.aMovies[gFEState.nMovieNext];
        if (gUIState.fFade >= 1.0f) {
            Gaud_StopMusic();
            FE_PreMovieSetup();
            switch (pEntry->nType) {
            case FE_MOVIE_CREDITS:
                FE_MakeMoviePath("credits", tempMoviePath);
                LLVideo_PlayFile(tempMoviePath, FE_IsMovieSkipPressed, 0, 0);
                break;
            case FE_MOVIE_EMPTY_2:
                break;
            case FE_MOVIE_BIO:
                sprintf(bioNameBuffer, "bio%02d", pEntry->nBio + 1);
                FE_MakeBioMoviePath(bioNameBuffer, tempMoviePath);
                LLVideo_PlayFile(tempMoviePath, FE_IsMovieSkipPressed, 0, 0);
                break;
            case FE_MOVIE_EMPTY_4:
                break;
            }
            FE_PostMovieSetup();
            Gaud_StartFEMusic(0);
            gUIState.fFade = 0.0f;
            gFEState.nMovieNext++;
            if (gFEState.nMovieNext % FE_NUM_MOVIES == 0) {
                gFEState.nMovieNext = 0;
            }
        }
    }
}

// Makes room for a movie: the menu golfer's loading is stopped and the golfer dropped. The last call
// frees nothing, as no texture bank is ever marked for it.
static void FE_PreMovieSetup(void) {
    FE_StreamSetNextState(FESTREAM_IDLE);
    FE_StreamInterruptState();
    FE_StreamWaitForState(FESTREAM_IDLE);
    FE_vClearGolferCache();
    FE_vExecuteClearGolferCache();
    UI_FreeTxf2BankPixels();
}

// After a movie: sets the textures the menu golfer is drawn with up again.
static void FE_PostMovieSetup(void) {
    UI_AfterMovie_Empty();
    FE_InitGolferTextures();
}

// Empty: called as the menus have faded to black to start the PGA TOUR season.
void FE_PlayPGATourMovie(void) {
}

// Empty: called as the menus have faded to black to start a real-time event.
void FE_PlayRTEMovie(void) {
}

// Empty: called as the menus have faded to black to start the ladder mode.
void FE_PlayLadderMovie(void) {
}

// Plays the intro movie before the menus open for the first time.
void FE_PlayIntroMovies(void) {
    char tempMoviePath[64];
    if (!(gSession.uFlags & SESSION_DEMO_SETUP)) {
        FE_MakeMoviePath("intro", tempMoviePath);
        LLVideo_PlayFile(tempMoviePath, FE_IsMovieSkipPressed, 0, 0);
    }
}

// Sets up the replay of the shot saved with a trophy ball: the replay mode, with the shot's golfer as
// player 0's and its course.
void FE_PlayTrophyBallHighlight(REPLAY_MOMENT_t* pReplay) {
    Mem_cpy(&gReplayData, pReplay, sizeof(REPLAY_MOMENT_t));
    GM_SetModeType(GM_Replay_mode);
    Session_SetGolfer(gReplayData.player.data.ID, 0);
    GM_SetCurrentCourse(gReplayData.nCourse);
}

// Starts the menus' messages, the profile they work on and the menu golfer, and brings the profile
// backups back from ARAM.
void FE_vInitModule(void) {
    TG_vRegisterStreamClients();
    FE_InitGameMessages();
    FE_InitManager();
    FE_vInitFECharModule();
    FE_RestoreBackupsFromARAM();
}

// Closes the manager as the front end shuts down; the profile backups wait in ARAM for the next time.
void FE_vCloseModule(void) {
    FE_CloseManager();
    FE_MoveBackupsToARAM();
}

// Allocates the profile the menus work on and clears it: player slot 0, on its saved profile. Clears the
// loading screen too.
static void FE_InitManager(void) {
    int i;
    gpFEProfile = Circular_MemAllocFunc(sizeof(FEProfile), MEMTYPE_LOW, 16, "FE_Manager.c", 1035);
    Mem_set(gpFEProfile, 0, sizeof(FEProfile));
    gpFEProfile->bCopy = 0;
    gpFEProfile->bEditingCopy = 0;
    gpFEProfile->nSlot = 0;
    gpFEProfile->nMenuScriptValue1 = -1;
    for (i = 0; i < FETM_NUM_BANKS; i++) {
        gUITxf2BankState[i].bUnreadMarkedOnExit = 0;
        gUITxf2BankState[i].nFreeBeforeMovie = 0;
        gUITxf2BankState[i].bUnread = 0;
    }
    gUILoadingScreen.bRunning = 0;
    gUILoadingScreen.pPicture = NULL;
    gpFEProfile->uSquareHash = FEtm_PackName("__LogoSquare");
    gpFEProfile->uRectHash = FEtm_PackName("__LogoRect");
    gpFEProfile->bAllGolfersPickable = 0;
    gpFEProfile->bGolferPicked = 0;
    gpFEProfile->nEASBioError = 0;
}

// Copies the created golfer of each player who plays one from their save slot into the golfer table;
// only the hidden attributes keep the table's values. Then frees the bios and the menus' profile.
static void FE_CloseManager(void) {
    int i;
    int j;
    int nGolfer;
    s8 saveBaseStats[NUM_ATTRS];
    s8 saveCrapStats[NUM_ATTRS];
    for (i = 0; i < gSession.nNumPlayers; i++) {
        nGolfer = gSession.nGolfer[i];
        if (nGolfer >= FIRST_CREATED_GOLFER) {
            gSession.nGolfer[i] = nGolfer;
            for (j = 0; j < NUM_ATTRS; j++) {
                saveBaseStats[j] = gGolferTable[nGolfer].baseStats[j];
                saveCrapStats[j] = gGolferTable[nGolfer].crapStats[j];
            }
            Mem_cpy(&gGolferTable[gSession.nGolfer[i]], &gpSaveData[i].createdGolfer, sizeof(GolferData_t));
            for (j = 0; j < NUM_ATTRS; j++) {
                if (FE_IsHiddenAttribute(j)) {
                    gGolferTable[gSession.nGolfer[i]].baseStats[j] = saveBaseStats[j];
                    gGolferTable[gSession.nGolfer[i]].crapStats[j] = saveCrapStats[j];
                }
            }
        }
    }
    FE_CharBios_FreeStreamMemory();
    FE_Manager_FreeStreamMemory();
    Circular_MemFreeFunc(gpFEProfile);
}

// Backs up the active profiles of player slots 0 to 3, each into the row with the slot's number.
void FE_BackupAllProfiles(void) {
    int i;
    for (i = 0; i < FE_NUM_BACKUP_ROWS; i++) {
        if (gpSaveData[i].bActive) {
            Mem_cpy(&gFEState.pProfileBackups[i], &gpSaveData[i], sizeof(SaveProfile));
        }
    }
}

// Backs up player slot nSlot's profile into its backup row. A slot without one gets the row with its own
// number; a profile already in that row moves to a free one, or is overwritten when none is free.
void FE_BackupProfileClaimRow(int nSlot) {
    int nFreeRow = -1;
    int i;
    if (gFEState.nBackupRow[nSlot] == -1) {
        for (i = 0; i < FE_NUM_BACKUP_ROWS; i++) {
            if (!gFEState.pProfileBackups[i].bActive) {
                nFreeRow = i;
                break;
            }
        }
        if (nFreeRow == -1) {
            Mem_cpy(&gFEState.pProfileBackups[nSlot], &gpSaveData[nSlot], sizeof(SaveProfile));
            gFEState.nBackupRow[nSlot] = nSlot;
        } else if (nSlot == nFreeRow) {
            Mem_cpy(&gFEState.pProfileBackups[nSlot], &gpSaveData[nSlot], sizeof(SaveProfile));
            gFEState.nBackupRow[nSlot] = nSlot;
        } else {
            FE_SwapBackupRows(nFreeRow, nSlot);
            Mem_cpy(&gFEState.pProfileBackups[nSlot], &gpSaveData[nSlot], sizeof(SaveProfile));
            gFEState.nBackupRow[nSlot] = nSlot;
        }
    } else {
        Mem_cpy(&gFEState.pProfileBackups[gFEState.nBackupRow[nSlot]],
                &gpSaveData[nSlot], sizeof(SaveProfile));
    }
}

// Backs up player slot nSlot's profile into the backup row it already has.
void FE_BackupProfile(int nSlot) {
    Mem_cpy(&gFEState.pProfileBackups[gFEState.nBackupRow[nSlot]], &gpSaveData[nSlot], sizeof(SaveProfile));
}

void FE_SwapBackupRows(int nRowA, int nRowB) {
    SaveProfile* pTemp = Circular_MemAllocFunc(sizeof(SaveProfile), MEMTYPE_HIGH, 32, "FE_Manager.c", 1194);
    Mem_cpy(pTemp, &gFEState.pProfileBackups[nRowB], sizeof(SaveProfile));
    Mem_cpy(&gFEState.pProfileBackups[nRowB], &gFEState.pProfileBackups[nRowA], sizeof(SaveProfile));
    Mem_cpy(&gFEState.pProfileBackups[nRowA], pTemp, sizeof(SaveProfile));
    Circular_MemFreeFunc(pTemp);
}

// A golfer's record as the menus see it: a created golfer's is the one of the profile they work on.
GolferData_t* FE_spGetGolfer(Golfer_t golferNum) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    if (golferNum < FIRST_CREATED_GOLFER) {
        return &gGolferTable[golferNum];
    }
    return &pProfile->createdGolfer;
}

// The profile the menus work on: their own copy of it, or the player slot's saved profile.
SaveProfile* FE_GetCurrentProfile(void) {
    if (gpFEProfile->bCopy) {
        return &gpFEProfile->profile;
    }
    return &gpSaveData[gpFEProfile->nSlot];
}

// The player slot whose profile the menus work on.
PlayerNumber_t FE_GetCurrUserID(void) {
    return gpFEProfile->nSlot;
}

// Whether the golfer is one of the 16 licensed ones, whose ball type does not depend on their spin
// (Session_SetCharacterStyle).
u8 FE_bIsLicensedGolfer(Golfer_t golferNum) {
    if (golferNum == GOLFER_WOODS_e || golferNum == GOLFER_SUPERTIGER_e || golferNum == 3 || golferNum == 4 ||
        golferNum == 5 || golferNum == 7 || golferNum == 10 || golferNum == 11 || golferNum == 13 ||
        golferNum == 14 || golferNum == 18 || golferNum == 21 || golferNum == 22 || golferNum == 23 ||
        golferNum == 24 || golferNum == 28) {
        return 1;
    }
    return 0;
}

// Picks the day's sale items, for both genders; run once the Create-A-Player assets are loaded.
void FE_SetupSaleInfo(void) {
    FE_CrAP_UpdateSaleInfo(CRAP_SALE_CLOTHES, 0);
    FE_CrAP_UpdateSaleInfo(CRAP_SALE_CLOTHES, 1);
    FE_CrAP_UpdateSaleInfo(CRAP_SALE_ACCESSORIES, 0);
    FE_CrAP_UpdateSaleInfo(CRAP_SALE_ACCESSORIES, 1);
    FE_CrAP_UpdateSaleInfo(CRAP_SALE_CLUBS, 0);
    FE_CrAP_UpdateSaleInfo(CRAP_SALE_CLUBS, 1);
}

// A sale category's index in FEProfile's sale arrays.
int FE_GetSaleIDFromSaleCategory(int saleCategory) {
    switch (saleCategory) {
    case CRAP_SALE_CLOTHES:
        return 0;
    case CRAP_SALE_ACCESSORIES:
        return 1;
    case CRAP_SALE_CLUBS:
        return 2;
    default:
        return 0;
    }
}

// Picks the day's sale for a sale category and a gender: one of its asset categories, then up to five of
// that one's assets that the current profile has unlocked, none of level 0 (owned from the start). Today's
// date is the random seed, so the sale stays the same all day while the unlocked assets do.
static void FE_CrAP_UpdateSaleInfo(int saleCategory, int gender) {
    int possibleAssetIDs[CRAP_MAX_ASSETS];
    int possibleCategories[88];
    s32 month;
    s32 day;
    s32 year;
    s32 hour;
    s32 minute;
    s32 second;
    s32 millisecond;
    s32 tempSubcategory;
    s32 tempItemID;
    s16 tempCategory;
    int j;
    SaveProfile* pProfile;
    int numDBEntries;
    int saleID;
    int tempDate;
    int i;
    int numAssets;
    int numCategories;
    s8 nGender;             // gender, in the asset database's type
    pProfile = FE_GetCurrentProfile();
    numAssets = 0;
    numDBEntries = FE_CrAP_GetNumEntriesInCrAPDB();
    tempCategory = 0;
    tempSubcategory = 0;
    tempItemID = 0;
    saleID = FE_GetSaleIDFromSaleCategory(saleCategory);
    switch (saleCategory) {
    case CRAP_SALE_CLOTHES:
        possibleCategories[0] = CRAP_CATEGORY_HEADWEAR;
        possibleCategories[1] = CRAP_CATEGORY_SHIRTS;
        possibleCategories[2] = CRAP_CATEGORY_PANTS;
        possibleCategories[3] = CRAP_CATEGORY_SHOES;
        numCategories = 4;
        break;
    case CRAP_SALE_ACCESSORIES:
        possibleCategories[0] = CRAP_CATEGORY_EYEWEAR;
        possibleCategories[1] = CRAP_CATEGORY_JEWELRY;
        possibleCategories[2] = CRAP_CATEGORY_MISC;
        numCategories = 3;
        break;
    case CRAP_SALE_CLUBS:
        possibleCategories[0] = CRAP_CATEGORY_EQUIPMENT;
        numCategories = 1;
        break;
    default:
        return;
    }
    RTClock_GetCurrentTime(&month, &day, &year, &hour, &minute, &second, &millisecond);
    tempDate = FE_DateToInt(month, day, year);
    for (j = 0; j < CRAP_NUM_SALE_ITEMS; j++) {
        gpFEProfile->aSaleSubcategories[gender][saleID][j] = -1;
        gpFEProfile->aSaleEntryNums[gender][saleID][j] = -1;
    }
    gpFEProfile->nDateSeed = tempDate;
    if (gpFEProfile->nDateSeed == 0) {
        gpFEProfile->nDateSeed = 3081979;          // 3 August 1979, as FE_DateToInt packs it
    }
    Misc_SetSeedFunc(RANDOM_GAME, gpFEProfile->nDateSeed);
    gpFEProfile->aSaleAssetCategories[gender][saleID] =
            possibleCategories[Misc_RandFunc(RANDOM_GAME) % numCategories];
    nGender = gender;
    for (i = 0; i < numDBEntries; i++) {
        FE_CrAP_SetCurrentGender(FE_CrAP_GetAssetGender(i));
        tempCategory = FE_CrAP_GetCategoryFromAssetID(i);
        if (tempCategory == gpFEProfile->aSaleAssetCategories[gender][saleID] &&
            (FE_CrAP_GetAssetGender(i) == nGender || FE_CrAP_GetAssetGender(i) == CRAP_GENDER_EITHER) &&
            !FE_CrAP_IsItemLocked(i, pProfile) && FE_CrAP_GetLevelFromAssetID(i) > 0) {
            possibleAssetIDs[numAssets] = i;
            numAssets++;
        }
    }
    FE_CrAP_SetCurrentGender(nGender);
    for (j = 0; j < CRAP_NUM_SALE_ITEMS; j++) {
        if (j >= numAssets) break;
    retry:
        FE_CrAP_GetCategorySubcategoryAndEntryNumFromAssetID(
                possibleAssetIDs[Misc_RandFunc(RANDOM_GAME) % numAssets],
                &tempCategory, &tempSubcategory, &tempItemID);
        gpFEProfile->aSaleSubcategories[gender][saleID][j] = tempSubcategory;
        gpFEProfile->aSaleEntryNums[gender][saleID][j] = tempItemID;
        for (i = 0; i < j; i++) {
            if (gpFEProfile->aSaleSubcategories[gender][saleID][j] ==
                        gpFEProfile->aSaleSubcategories[gender][saleID][i] &&
                gpFEProfile->aSaleEntryNums[gender][saleID][j] ==
                        gpFEProfile->aSaleEntryNums[gender][saleID][i]) {
                goto retry;
            }
        }
    }
    gSession.nSeed = Misc_CreateRandomSeed();
    Misc_SetSeedFunc(RANDOM_GAME, gSession.nSeed);
}

// Whether a Create-A-Player asset is still locked for the profile: its lock mode says what unlocks it.
// Nothing is locked once the code for PASSWORD_ALL_FREE was entered.
u8 FE_CrAP_IsItemLocked(s32 assetID, SaveProfile* pProfile) {
    int aItemPasswords[NUM_ITEM_PASSWORDS] = {PASSWORD_A, PASSWORD_B, PASSWORD_C, PASSWORD_D, PASSWORD_E};
    int totalNum = 0;
    s8 lockMode;
    s16 lockVal;
    u8 isLocked;
    int i;
    if (gSession.uFlags & SESSION_DEMO_SETUP) {
        return 0;
    }
    lockMode = FE_CrAP_GetPartGMLockIDByAssetNum(assetID);
    lockVal = FE_CrAP_GetPartGMLockValByAssetNum(assetID);
    if (PasswordManager_IsPasswordEntered(PASSWORD_ALL_FREE)) {
        return 0;
    }
    switch (lockMode) {
    case CRAP_LOCK_OWNED:
        isLocked = BitArray_TestBit(pProfile->aAssetOwned, lockVal) == 0;
        break;
    case CRAP_LOCK_GBA_LINK:
        isLocked = !UserInfo_GetUserFlag(pProfile, USERFLAG_GBA_UNLOCKS);
        break;
    case CRAP_LOCK_ALWAYS:
        isLocked = 1;
        break;
    case CRAP_LOCK_NEVER:
        isLocked = 0;
        break;
    case CRAP_LOCK_PASSWORD:
        isLocked = BitArray_TestBit(gPasswordEnteredBits, aItemPasswords[lockVal]) == 0;
        break;
    case CRAP_LOCK_TOUR_WIN:
        isLocked = !pProfile->aTourWins[lockVal].award.bWon;
        break;
    case CRAP_LOCK_NUM_TOUR_WINS:
        isLocked = 1;
        for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
            if (pProfile->aTourWins[i].award.bWon) {
                totalNum++;
            }
        }
        if (totalNum >= lockVal) {
            isLocked = 0;
        }
        break;
    case CRAP_LOCK_TOUR_SEASON:
        isLocked = pProfile->tour.nSeason < lockVal;
        break;
    case CRAP_LOCK_SPONSOR:
        isLocked = 1;
        if (PasswordManager_IsSponsorshipPasswordEntered(lockVal)) {
            isLocked = 0;
        }
        for (i = 0; i < PGA_NUM_SPONSORSHIPS; i++) {
            if (pProfile->aSponsor[i].bSigned && pProfile->aSponsor[i].nSponsor == lockVal) {
                isLocked = 0;
            }
        }
        break;
    case CRAP_LOCK_NUM_SPONSORS:
        isLocked = 1;
        for (i = 0; i < PGA_NUM_SPONSORSHIPS; i++) {
            if (pProfile->aSponsor[i].bSigned) {
                totalNum++;
            }
        }
        if (totalNum >= lockVal) {
            isLocked = 0;
        }
        break;
    case CRAP_LOCK_EASBIO_LEVEL:
        if (EASBio_IsBioLoaded() && lockVal <= EASBio_GetGameLevel()) {
            isLocked = 0;
        } else {
            isLocked = 1;
        }
        break;
    case CRAP_LOCK_ALWAYS_13:
        isLocked = 1;
        break;
    case CRAP_LOCK_LADDER_AWARD:
        isLocked = !pProfile->aLadderAward[lockVal].bWon;
        break;
    case CRAP_LOCK_NUM_LADDER_AWARDS:
        isLocked = 1;
        for (i = 0; i < LADDER_NUM_EVENTS; i++) {
            if (pProfile->aLadderAward[i].bWon) {
                totalNum++;
            }
        }
        if (totalNum >= lockVal) {
            isLocked = 0;
        }
        break;
    case CRAP_LOCK_GAME_PROGRESS:
        isLocked = lockVal > GM_GetGameProgress(pProfile);
        break;
    case CRAP_LOCK_RTE_AWARD:
        isLocked = !pProfile->aRTEAward[lockVal].bWon;
        break;
    case CRAP_LOCK_NUM_RTE_AWARDS:
        isLocked = 1;
        for (i = 0; i < SAVE_NUM_RTE_AWARDS; i++) {
            if (pProfile->aRTEAward[i].bWon) {
                totalNum++;
            }
        }
        if (totalNum >= lockVal) {
            isLocked = 0;
        }
        break;
    case CRAP_LOCK_BEST_MEDAL:
        isLocked = pProfile->aMedal[lockVal] != CHALLENGE_MEDAL_GOLD;
        break;
    case CRAP_LOCK_NUM_MEDALS:
        isLocked = 1;
        if (pProfile->nTourCardLevel >= 1) {
            totalNum = 1;
        }
        for (i = 0; i < SAVE_NUM_CHALLENGE_GROUPS; i++) {
            if (pProfile->aMedal[i] != CHALLENGE_MEDAL_GOLD) {
                totalNum++;
            }
        }
        if (totalNum >= lockVal) {
            isLocked = 0;
        }
        break;
    case CRAP_LOCK_TROPHY_BALL:
        isLocked = !pProfile->aAward[lockVal].bWon;
        break;
    case CRAP_LOCK_NUM_TROPHY_BALLS:
        isLocked = 1;
        for (i = 0; i < SAVE_NUM_GAME_AWARDS; i++) {
            if (pProfile->aAward[i].bWon) {
                totalNum++;
            }
        }
        if (totalNum >= lockVal) {
            isLocked = 0;
        }
        break;
    case CRAP_LOCK_BONUS_TROPHY_BALL:
        lockVal += SAVE_NUM_GAME_AWARDS;
        isLocked = !pProfile->aAward[lockVal].bWon;
        break;
    case CRAP_LOCK_NUM_BONUS_TROPHY_BALLS:
        isLocked = 1;
        // never runs: i starts past its end
        for (i = SAVE_NUM_GAME_AWARDS; i < SAVE_NUM_AWARDS - SAVE_NUM_GAME_AWARDS; i++) {
            if (pProfile->aAward[i].bWon) {
                totalNum++;
            }
        }
        if (totalNum >= lockVal) {
            isLocked = 0;
        }
        break;
    case CRAP_LOCK_TOUR_TROPHY:
        isLocked = !pProfile->aTourAward[lockVal + TOURAWARD_ROOKIE_OF_YEAR].bWon;
        break;
    case CRAP_LOCK_NUM_TOUR_TROPHIES:
        isLocked = 1;
        for (i = TOURAWARD_ROOKIE_OF_YEAR; i < NUM_TOUR_AWARDS; i++) {
            if (pProfile->aTourAward[i].bWon) {
                totalNum++;
            }
        }
        if (totalNum >= lockVal) {
            isLocked = 0;
        }
        break;
    case CRAP_LOCK_TOUR_CARD_LEVEL:
        isLocked = pProfile->nTourCardLevel < lockVal;
        break;
    case CRAP_LOCK_NONE:
        isLocked = 0;
        break;
    case CRAP_LOCK_LINKED:
        isLocked = 0;
        break;
    default:
        isLocked = 0;
        break;
    }
    return isLocked;
}

// Packs a date into one number, DDMMYYYY read as a decimal number.
int FE_DateToInt(int month, int day, int year) {
    int date = year;
    date += month * 10000;
    date += day * 1000000;
    return date;
}

// Unpacks a date FE_DateToInt packed.
void FE_IntToDate(int date, int* month, int* day, int* year) {
    *day = date / 1000000;
    date -= *day * 1000000;
    *month = date / 10000;
    date -= *month * 10000;
    *year = date;
}

// Tests every Create-A-Player asset's lock again and keeps the answers in the profile (aAssetLocked).
void FE_CrAP_SetupLockedAssets(SaveProfile* pProfile) {
    int i;
    int numDBEntries;
    s8 savedGender;
    if (FE_CrAP_IsCrAPDBLoaded()) {
        savedGender = FE_CrAP_GetCurrentGender();
        numDBEntries = FE_CrAP_GetNumEntriesInCrAPDB();
        for (i = 0; i < numDBEntries; i++) {
            FE_CrAP_SetCurrentGender(FE_CrAP_GetAssetGender(i));
            if (FE_CrAP_IsItemLocked(i, pProfile)) {
                BitArray_SetBit(pProfile->aAssetLocked, i);
            } else {
                BitArray_ClearBit(pProfile->aAssetLocked, i);
            }
        }
        FE_CrAP_SetCurrentGender(savedGender);
    }
}

// Works out the created golfer's equipment tiers: each worn asset can raise two attributes, and the best
// tier an attribute is raised to counts. What is worn is read from the profile the menus work on.
void FE_CrAP_UpdateUserAttributeMods(SaveProfile* pProfile) {
    s32 i;
    int assetID;
    s16 iSlot;
    int statIndex1;
    int statIndex2;
    int statMod1;
    int statMod2;
    if (FE_CrAP_IsCrAPDBLoaded()) {
        for (i = 0; i < NUM_ATTRS; i++) {
            pProfile->createdGolfer.modLevel[i] = 0;
        }
        for (iSlot = 0; iSlot < CRAP_NUM_ITEM_SLOTS; iSlot++) {
            assetID = FE_CrAP_GetEquippedAsset(iSlot);
            if (assetID >= 0) {
                statIndex1 = FE_CrAP_GetPartAttributeUpgrade1ByAssetID(assetID);
                statIndex2 = FE_CrAP_GetPartAttributeUpgrade2ByAssetID(assetID);
                statMod1 = FE_CrAP_GetPartAttributeModifier1ByAssetID(assetID);
                statMod2 = FE_CrAP_GetPartAttributeModifier2ByAssetID(assetID);
                if (statIndex1 >= 0 && pProfile->createdGolfer.modLevel[statIndex1] < statMod1) {
                    pProfile->createdGolfer.modLevel[statIndex1] = statMod1;
                }
                if (statIndex2 >= 0 && pProfile->createdGolfer.modLevel[statIndex2] < statMod2) {
                    pProfile->createdGolfer.modLevel[statIndex2] = statMod2;
                }
            }
        }
    }
}

// Whether a random golfer should seldom get the asset: one of the faces with scars, tattoos, acne, age
// or showy make-up.
static u8 FE_CrAP_IsAssetUndesirable(s16 category, FE_CrAP_Asset_t* asset) {
    switch (category) {
    case CRAP_CATEGORY_FACE:
        if (stricmp(asset->szName, "Cheek Scar & Tat") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Facial Tattoo") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Acne") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Weathered") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Old") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Gold Makeup") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Beauty 4") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Punk") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Punk Makeup") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Alt Punk") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Alt Punk Makeup") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Pink Makeup") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Old Makeup") == 0) {
            return 1;
        }
        if (stricmp(asset->szName, "Old") == 0) {
            return 1;
        }
        break;
    }
    return 0;
}

// Puts on a random owned and unlocked choice from a category: percentDesirable percent of the time one that
// is not undesirable (FE_CrAP_IsAssetUndesirable), else one that is. Nothing changes when there is none.
void FE_CrAP_RandomizeCategoryWithUndesirableTest(s16 category, int percentDesirable) {
    int availableAssets[CRAP_MAX_AVAILABLE_ASSETS];
    u32 useDesirable = (int)(Misc_RandFunc(RANDOM_GAME) % 100) < percentDesirable;
    int numAvailableAssets = 0;
    int numAssets = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(category, 0);
    int i;
    int assetID;
    FE_CrAP_Asset_t* asset;
    for (i = 0; i < numAssets; i++) {
        assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, 0, i);
        asset = FE_CrAP_GetAssetFromAssetIndex(assetID);
        if (useDesirable && !FE_CrAP_IsAssetUndesirable(category, asset)
            && FE_CrAP_IsAssetAvailableForUser(assetID)) {
            availableAssets[numAvailableAssets++] = i;
        } else if (!useDesirable && FE_CrAP_IsAssetUndesirable(category, asset)
                   && FE_CrAP_IsAssetAvailableForUser(assetID)) {
            availableAssets[numAvailableAssets++] = i;
        }
    }
    if (numAvailableAssets) {
        FE_CrAP_TurnOnPart(category, 0, availableAssets[Misc_RandFunc(RANDOM_GAME) % numAvailableAssets]);
    }
}

// Whether a hair color is one few people have.
static u8 FE_CrAP_IsCrazyHairColor(FE_CrAP_Asset_t* pAsset) {
    if (pAsset == NULL) {
        return 0;
    }
    if (stricmp(pAsset->szName, "White") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Bright Red") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Orange") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Pink") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Yellow") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Green") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Purple") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Blue") == 0) {
        return 1;
    }
    return 0;
}

// Whether headwear is anything but a visor or a hat worn forwards.
static u8 FE_CrAP_IsCrazyHat(FE_CrAP_Asset_t* pAsset) {
    if (pAsset == NULL) {
        return 0;
    }
    if (stricmp(FE_CrAP_GetStringFromTable(pAsset->subCategorySymbolNdx), "Hats") == 0 &&
        strstr(pAsset->szName, "backwards") == NULL) {
        return 0;
    }
    if (stricmp(FE_CrAP_GetStringFromTable(pAsset->subCategorySymbolNdx), "Visors") == 0) {
        return 0;
    }
    return 1;
}

// Whether a facial hair color is one few people have.
static u8 FE_CrAP_IsCrazyFaceHairColor(FE_CrAP_Asset_t* pAsset) {
    if (pAsset == NULL) {
        return 0;
    }
    if (stricmp(pAsset->szName, "White") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Bright Red") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Orange") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Pink") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Yellow") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Green") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Purple") == 0) {
        return 1;
    }
    if (stricmp(pAsset->szName, "Blue") == 0) {
        return 1;
    }
    return 0;
}

// Gives the created golfer a random head: face, hair and colors, now and then a hat, jewelry or eyewear.
// Wild hair, colors and hats are kept rare.
void FE_CrAP_RandomizeFace(SaveProfile* pProfile) {
    char szDebug[256];
    u8 bPicking;
    u8 bChance;
    int nAsset;
    int nCount;
    int nPick;
    int nPrev;
    FE_CrAP_Asset_t* pAsset;
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_FACE, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 9, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 16, 0);

    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 10;
    bPicking = 1;
    nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(CRAP_CATEGORY_HAIR, 0);
    while (bPicking) {
        nPick = Misc_RandFunc(RANDOM_GAME) % nCount;
        pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(CRAP_CATEGORY_HAIR, 0, nPick);
        if (bChance && pAsset &&
            (stricmp(pAsset->szName, "Corn Rows") == 0 || stricmp(pAsset->szName, "Afro") == 0 ||
             stricmp(pAsset->szName, "Mohawk") == 0)) {
            FE_CrAP_TurnOnPart(CRAP_CATEGORY_HAIR, 0, nPick);
            bPicking = 0;
        }
        if (!bChance &&
            (pAsset == NULL || (stricmp(pAsset->szName, "Corn Rows") != 0 &&
                                stricmp(pAsset->szName, "Afro") != 0 &&
                                stricmp(pAsset->szName, "Mohawk") != 0))) {
            FE_CrAP_TurnOnPart(CRAP_CATEGORY_HAIR, 0, nPick);
            bPicking = 0;
        }
    }

    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 20;
    if (bChance) {
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(4, 0);
        nPick = Misc_RandFunc(RANDOM_GAME) % (nCount - 1);
        nPick++;
        FE_CrAP_TurnOnPart(4, 0, nPick);
    } else {
        FE_CrAP_TurnOnPart(4, 0, 0);
    }
    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 10;
    if (bChance) {
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(5, 0);
        nPick = Misc_RandFunc(RANDOM_GAME) % (nCount - 1);
        nPick++;
        FE_CrAP_TurnOnPart(5, 0, nPick);
    } else {
        FE_CrAP_TurnOnPart(5, 0, 0);
    }
    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 10;
    if (bChance) {
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(6, 0);
        if (nCount != -1) {
            if (nCount > 1) {
                nPick = Misc_RandFunc(RANDOM_GAME) % (nCount - 1);
            } else {
                nPick = Misc_RandFunc(RANDOM_GAME) % (nCount - 1);
                nPick++;
            }
            FE_CrAP_TurnOnPart(6, 0, nPick);
        }
    } else {
        FE_CrAP_TurnOnPart(6, 0, 0);
    }

    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 80;
    bPicking = 1;
    nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(CRAP_CATEGORY_HAIR_COLOR, 0);
    while (bPicking) {
        nPick = Misc_RandFunc(RANDOM_GAME) % nCount;
        pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(CRAP_CATEGORY_HAIR_COLOR, 0,
                                                                            nPick);
        if (bChance && !FE_CrAP_IsCrazyHairColor(pAsset)) {
            FE_CrAP_TurnOnPart(CRAP_CATEGORY_HAIR_COLOR, 0, nPick);
            bPicking = 0;
        }
        if (!bChance && FE_CrAP_IsCrazyHairColor(pAsset)) {
            FE_CrAP_TurnOnPart(CRAP_CATEGORY_HAIR_COLOR, 0, nPick);
            bPicking = 0;
        }
        nPrev = nPick;
    }
    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 90;
    if (bChance) {
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0, nPrev);
    } else {
        bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 80;
        bPicking = 1;
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0);
        while (bPicking) {
            nPick = Misc_RandFunc(RANDOM_GAME) % nCount;
            pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(
                    CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0, nPick);
            if (bChance && !FE_CrAP_IsCrazyFaceHairColor(pAsset)) {
                FE_CrAP_TurnOnPart(CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0, nPick);
                bPicking = 0;
            }
            if (!bChance && FE_CrAP_IsCrazyFaceHairColor(pAsset)) {
                FE_CrAP_TurnOnPart(CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0, nPick);
                bPicking = 0;
            }
        }
    }

    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 40;
    if (bChance) {
        bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 80;
        bPicking = 1;
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(CRAP_CATEGORY_HEADWEAR, 0);
        while (bPicking) {
            nPick = Misc_RandFunc(RANDOM_GAME) % nCount;
            pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(CRAP_CATEGORY_HEADWEAR, 0,
                                                                                nPick);
            if (bChance && !FE_CrAP_IsCrazyHat(pAsset)) {
                FE_CrAP_TurnOnPart(CRAP_CATEGORY_HEADWEAR, 0, nPick);
                bPicking = 0;
            }
            if (!bChance && FE_CrAP_IsCrazyHat(pAsset)) {
                FE_CrAP_TurnOnPart(CRAP_CATEGORY_HEADWEAR, 0, nPick);
                bPicking = 0;
            }
        }
        nAsset = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(CRAP_CATEGORY_HEADWEAR, 0,
                                                                                 nPick);
        sprintf(szDebug, "I hate everone: %d", nAsset);     // never shown
    } else {
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_HEADWEAR, 0, 0);
    }

    FE_CrAP_UnequipSlot(5);
    FE_CrAP_UnequipSlot(6);
    FE_CrAP_UnequipSlot(7);
    FE_CrAP_UnequipSlot(8);
    FE_CrAP_UnequipSlot(11);
    FE_CrAP_UnequipSlot(12);
    FE_CrAP_UnequipSlot(CRAP_SLOT_EYEWEAR);
    FE_CrAP_UnequipSlot(14);
    if (Misc_RandFunc(RANDOM_GAME) % 100 < 30) {
        FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_JEWELRY, 0);
    }
    if (Misc_RandFunc(RANDOM_GAME) % 100 < 30) {
        FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_MISC, 0);
    }
    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 20;
    if (bChance) {
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(CRAP_CATEGORY_JEWELRY, 3);
        nPick = Misc_RandFunc(RANDOM_GAME) % nCount;
        FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(CRAP_CATEGORY_JEWELRY, 3, nPick);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_JEWELRY, 0, nPick);
    }
    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 5;
    if (bChance) {
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(CRAP_CATEGORY_EYEWEAR, 0);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_EYEWEAR, 0, Misc_RandFunc(RANDOM_GAME) % nCount);
    } else {
        FE_CrAP_UnequipSlot(CRAP_SLOT_EYEWEAR);
    }
}

// Makes a whole random created golfer: the first choice of most kinds of club and ball, and random
// clothes and looks.
void FE_CrAP_RandomizeAll(SaveProfile* pProfile) {
    FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_FAIRWAY_WOODS, 0);
    FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_IRONS, 0);
    FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_WEDGES, 0);
    FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_SHAFTS, 0);
    FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_BALLS, 0);
    FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_GRIPS, 0);
    FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_DRIVERS, 0);
    FE_SetCrapClub(CLUBCLASS_DRIVER);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_SHIRTS, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_PANTS, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_SHOES, 0);
    FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem(pProfile, CRAP_CATEGORY_SHOES,
                                                    (Misc_RandFunc(RANDOM_GAME) & 1) + 1, 0);
    FE_CrAP_RandomizeFace(pProfile);
}

// Puts on a random choice from a random subcategory of a category and returns it, as
// FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem does.
int FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(SaveProfile* pProfile, s16 category, int defaultPercent) {
    int numSubcats = FE_CrAP_GetNumberOfSubcategoryIndicesForCategory(category);
    int randSubcat;
    if (numSubcats > 0) {
        randSubcat = Misc_RandFunc(RANDOM_GAME) % numSubcats;
    } else {
        randSubcat = 0;
    }
    return FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem(pProfile, category, randSubcat, defaultPercent);
}

// Puts on a random owned and unlocked choice from a subcategory (the first when none is) and returns it.
// defaultPercent percent of the time it changes nothing and returns -1. The demo set-up's branches never
// run, as no code turns it on.
int FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem(SaveProfile* pProfile, s16 category, int subcategory,
                                                    int defaultPercent) {
    int availableAssets[CRAP_MAX_AVAILABLE_ASSETS];
    int numAvailableAssets = 0;
    int numAssets;
    int i;
    int randItem;
    FE_CrAP_GetNumEntriesInCrAPDB();
    if ((int)(Misc_RandFunc(RANDOM_GAME) % 100) + 1 <= defaultPercent) {
        if (gSession.uFlags & SESSION_DEMO_SETUP) {
            FE_CrAP_TurnOnPart(category, subcategory, 0);
            return 0;
        }
        return -1;
    }
    if (gSession.uFlags & SESSION_DEMO_SETUP) {
        numAssets = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(category, subcategory);
        if (numAssets != 0) {
            randItem = Misc_RandFunc(RANDOM_GAME) % numAssets;
            FE_CrAP_TurnOnPart(category, subcategory, randItem);
            return randItem;
        }
    } else {
        numAssets = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(category, subcategory);
        for (i = 0; i < numAssets; i++) {
            if (FE_CrAP_IsAssetAvailableForUser(
                    FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, subcategory,
                                                                                    i))) {
                availableAssets[numAvailableAssets] = i;
                numAvailableAssets++;
            }
            if (numAvailableAssets == CRAP_MAX_AVAILABLE_ASSETS) break;
        }
        if (numAvailableAssets == 0) {
            FE_CrAP_TurnOnPart(category, subcategory, 0);
            return 0;
        }
        randItem = Misc_RandFunc(RANDOM_GAME) % numAvailableAssets;
        FE_CrAP_TurnOnPart(category, subcategory, availableAssets[randItem]);
        return availableAssets[randItem];
    }
    return -1;
}

// Gives the created golfer a plain start, only while the menus work on their copy of the profile: the
// first choice of hair, its colors, clubs, balls and swing, and the first putt reactions.
void FE_CrAP_EquipDefaults(void) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    int i;
    if (gpFEProfile->bCopy) {
        FE_CrAP_SetTriggerAnims(0);
        FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 9, 0);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_HAIR, 0, 0);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_HAIR_COLOR, 0, 0);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0, 0);
        FE_CrAP_TurnOnPart(16, 0, 0);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_DRIVERS, 0);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_FAIRWAY_WOODS, 0);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_IRONS, 0);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_WEDGES, 0);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_SHAFTS, 0);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_BALLS, 0);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_GRIPS, 0);
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_EQUIPMENT, CRAP_EQUIPMENT_PUTTERS, 0);
        for (i = 0; i < CRAP_MAX_CUSTOM_ANIMS; i++) {
            FE_CrAP_TurnOnPart(CRAP_CATEGORY_ANIMATIONS, CUSTOMANIM_GOOD_PUTT, i);
            FE_CrAP_TurnOnPart(CRAP_CATEGORY_ANIMATIONS, CUSTOMANIM_BAD_PUTT, i);
        }
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_ANIMATIONS, CUSTOMANIM_SWING, 0);
        FE_CrAP_SetTriggerAnims(1);
    }
}

// Sets the players up as the menus start a game. In Play Now and the lessons player 0 plays the created
// golfer of their profile, unless they picked another. A computer player's profile is made inactive, unless
// one is loaded in a slot the menus did not mark as the computer's. Notes the mode the menus come back in,
// and starts the fade to black.
void FE_vExitUI(void) {
    int i;
    if (GM_GetModeType() == GM_PlayNow_mode || GM_GetModeType() == GM_Lessons_mode) {
        if (gpSaveData[0].bActive) {
            gFEState.nBackupRow[0] = 0;
            if (!gpFEProfile->bGolferPicked) {
                Session_SetGolfer(FIRST_CREATED_GOLFER, 0);
            }
        } else {
            Session_SetGolfer(GOLFER_WOODS_e, 0);
        }
    }
    for (i = 0; i < SAVE_NUM_SLOTS; i++) {
        if (gFEState.bCPU[i]) {
            gSession.nController[i] = PLR_CONTROLLER_AI_e;
            gSession.uBag[i] = 0;
            gpSaveData[i].bActive = 0;
        } else if (gFEState.bLoaded[i]) {
            gpSaveData[i].bActive = 1;
            if (gSession.nGolfer[i] >= FIRST_CREATED_GOLFER) {
                gSession.uBag[i] = gpSaveData[i].createdGolfer.clubAvailable;
            }
        } else if (gSession.nController[i] == PLR_CONTROLLER_AI_e) {
            gpSaveData[i].bActive = 0;
        } else if (!gFEState.bLoaded[i]) {
            gpSaveData[i].bActive = 1;
            gSession.uBag[i] = gGolferTable[gSession.nGolfer[i]].clubAvailable;
        }
        if (i > gSession.nNumPlayers - 1) {
            gpSaveData[i].bActive = 0;
        }
    }
    gFEState.nMode = GM_GetModeType();
    if (GameMode4_IsEventRunning()) {
        gFEState.nMode = GM_Laddered_mode;
    }
    if (GM_Currently_PgaTourMode()) {
        gFEState.nMode = GM_PgaTour_mode;
    }
    if (gpFEProfile->bAwardReplay && GM_GetModeType() == GM_Replay_mode) {
        gFEState.nMode = FE_MODE_AWARD_REPLAY;
    }
    if (gFEState.nMode == GM_Lessons_mode && gpSaveData[gpFEProfile->nSlot].nTourCardLevel > 0) {
        gFEState.nMode = FE_MODE_LESSONS_TOUR_CARD;
    }
    gFEState.bDemoStarting = 0;
    gUIState.bFadeToBlack = 1;
    gSession.bDemo = 0;
    Gaud_ExitFE();
    GameMode4_ExitFE_Empty();
}

// Moves the profile backups out to ARAM as the front end closes, and frees their main memory.
static void FE_MoveBackupsToARAM(void) {
    if (gFEState.pProfileBackups != NULL) {
        gFEBackupSize = FE_BACKUP_SIZE;
        if (gFEBackupAramAddr == 0) {
            gFEBackupAramAddr = GoARAM_Alloc(FE_BACKUP_SIZE);
        }
        GoARAM_WaitTransfer(GoARAM_CopyToAram(gFEState.pProfileBackups, gFEBackupAramAddr, gFEBackupSize));
        Circular_MemFreeFunc(gFEState.pProfileBackups);
        gFEState.pProfileBackups = NULL;
    }
}

// Gives the profile backups main memory again and copies them back from ARAM, if they were there; else they
// start cleared.
static void FE_RestoreBackupsFromARAM(void) {
    if (gFEState.pProfileBackups == NULL) {
        gFEBackupSize = FE_BACKUP_SIZE;
        gFEState.pProfileBackups = Circular_MemAllocFunc(gFEBackupSize, MEMTYPE_LOW, 32, "FE_Manager.c",
                                                         2778);
        memset(gFEState.pProfileBackups, 0, gFEBackupSize);
        if (gFEBackupAramAddr != 0) {
            GoARAM_WaitTransfer(GoARAM_CopyFromAram(gFEState.pProfileBackups, gFEBackupAramAddr,
                                                    gFEBackupSize));
            GoARAM_Free(gFEBackupAramAddr);
            gFEBackupAramAddr = 0;
        }
    }
}

// Whether an attribute is one of the hidden ones, which a created golfer takes from the golfer table.
static u8 FE_IsHiddenAttribute(int nAttr) {
    int bHidden = 0;
    if (nAttr == ATTR_AGGRESSION || nAttr == ATTR_IQ || nAttr == ATTR_SPEED) {
        bHidden = 1;
    }
    return bHidden;
}
