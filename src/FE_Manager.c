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

FEState gFEState;               // the front end's state: player slots, backup rows, the movie queue
FEProfile* gpFEProfile;         // the profile the menus work on, while the front end runs
u32 gFEBackupAramAddr;          // the profile backups' ARAM address while they are there (0: not)
u32 gFEBackupSize;              // the profile backups' size in bytes (FE_BACKUP_SIZE)
FEBio* gpFEBios;                // the golfers' bios, copied from the 'BIO ' stream object

// What a new profile has unlocked: gStartUnlockedGolfers, but not gStartLockedGolfers, and every course
// but gStartLockedCourses.
s32 gStartLockedCourses[NUM_START_LOCKED_COURSES] = {3, 9, 12, 17, 18, 4};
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
static u8   FE_CrAP_IsAssetUndesirable(s16 nPart, CrAPAsset* pAsset);
static u8   FE_CrAP_IsCrazyHairColor(CrAPAsset* pAsset);
static u8   FE_CrAP_IsCrazyHat(CrAPAsset* pAsset);
static u8   FE_CrAP_IsCrazyFaceHairColor(CrAPAsset* pAsset);
static void FE_MoveBackupsToARAM(void);
static void FE_RestoreBackupsFromARAM(void);
static u8   FE_IsHiddenAttribute(int nAttr);

// Sets the front end's state up once, as the game starts: no profile loaded in any player slot, no
// backups and no movie queued.
void FE_vOpenONCE(void) {
    int i;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gFEState.aLoaded[i] = 0;
        gFEState.aCPU[i] = 0;
        gFEState.aBackup[i] = -1;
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
    FE_StreamSetNextState(1);
    FE_StreamInterruptState();
    FE_StreamWaitForState(1);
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

// Plays the intro movie before the menus open, except in the demo set-up.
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

// Backs up every active player slot's profile, each into the row with the slot's number.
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
    if (gFEState.aBackup[nSlot] == -1) {
        for (i = 0; i < FE_NUM_BACKUP_ROWS; i++) {
            if (!gFEState.pProfileBackups[i].bActive) {
                nFreeRow = i;
                break;
            }
        }
        if (nFreeRow == -1) {
            Mem_cpy(&gFEState.pProfileBackups[nSlot], &gpSaveData[nSlot], sizeof(SaveProfile));
            gFEState.aBackup[nSlot] = nSlot;
        } else if (nSlot == nFreeRow) {
            Mem_cpy(&gFEState.pProfileBackups[nSlot], &gpSaveData[nSlot], sizeof(SaveProfile));
            gFEState.aBackup[nSlot] = nSlot;
        } else {
            FE_SwapBackupRows(nFreeRow, nSlot);
            Mem_cpy(&gFEState.pProfileBackups[nSlot], &gpSaveData[nSlot], sizeof(SaveProfile));
            gFEState.aBackup[nSlot] = nSlot;
        }
    } else {
        Mem_cpy(&gFEState.pProfileBackups[gFEState.aBackup[nSlot]], &gpSaveData[nSlot], sizeof(SaveProfile));
    }
}

// Backs up player slot nSlot's profile into the backup row it already has.
void FE_BackupProfile(int nSlot) {
    Mem_cpy(&gFEState.pProfileBackups[gFEState.aBackup[nSlot]], &gpSaveData[nSlot], sizeof(SaveProfile));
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

// Picks the day's sale for a category and a gender: one of the category's parts, then up to five of its
// assets that the current profile has unlocked, none of level 0 (owned from the start). Today's date is
// the random seed, so the sale stays the same all day while the unlocked assets do.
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
        possibleCategories[0] = CRAP_PART_HEADWEAR;
        possibleCategories[1] = CRAP_PART_SHIRTS;
        possibleCategories[2] = CRAP_PART_PANTS;
        possibleCategories[3] = CRAP_PART_SHOES;
        numCategories = 4;
        break;
    case CRAP_SALE_ACCESSORIES:
        possibleCategories[0] = CRAP_PART_EYEWEAR;
        possibleCategories[1] = CRAP_PART_JEWELRY;
        possibleCategories[2] = CRAP_PART_MISCELLANEOUS;
        numCategories = 3;
        break;
    case CRAP_SALE_CLUBS:
        possibleCategories[0] = CRAP_PART_CLUBS;
        numCategories = 1;
        break;
    default:
        return;
    }
    RTClock_GetCurrentTime(&month, &day, &year, &hour, &minute, &second, &millisecond);
    tempDate = FE_DateToInt(month, day, year);
    for (j = 0; j < CRAP_NUM_SALE_ITEMS; j++) {
        gpFEProfile->aSaleEntry[gender][saleID][j] = -1;
        gpFEProfile->aSaleChoice[gender][saleID][j] = -1;
    }
    gpFEProfile->nDateSeed = tempDate;
    if (gpFEProfile->nDateSeed == 0) {
        gpFEProfile->nDateSeed = 3081979;          // 3 August 1979, as FE_DateToInt packs it
    }
    Misc_SetSeedFunc(RANDOM_GAME, gpFEProfile->nDateSeed);
    gpFEProfile->aSalePart[gender][saleID] = possibleCategories[Misc_RandFunc(RANDOM_GAME) % numCategories];
    nGender = gender;
    for (i = 0; i < numDBEntries; i++) {
        FE_CrAP_SetCurrentGender(FE_CrAP_GetAssetGender(i));
        tempCategory = FE_CrAP_GetCategoryFromAssetID(i);
        if (tempCategory == gpFEProfile->aSalePart[gender][saleID] &&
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
        gpFEProfile->aSaleEntry[gender][saleID][j] = tempSubcategory;
        gpFEProfile->aSaleChoice[gender][saleID][j] = tempItemID;
        for (i = 0; i < j; i++) {
            if (gpFEProfile->aSaleEntry[gender][saleID][j] == gpFEProfile->aSaleEntry[gender][saleID][i] &&
                gpFEProfile->aSaleChoice[gender][saleID][j] == gpFEProfile->aSaleChoice[gender][saleID][i]) {
                goto retry;
            }
        }
    }
    gSession.nSeed = Misc_CreateRandomSeed();
    Misc_SetSeedFunc(RANDOM_GAME, gSession.nSeed);
}

// Whether a Create-A-Player asset is still locked for the profile: its lock mode says what unlocks it.
// Nothing is locked in the demo set-up or once the code for PASSWORD_ALL_FREE was entered.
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
        isLocked = pProfile->aMedal[lockVal] != 0;
        break;
    case CRAP_LOCK_NUM_MEDALS:
        isLocked = 1;
        if (pProfile->nTourCardLevel >= 1) {
            totalNum = 1;
        }
        for (i = 0; i < SAVE_NUM_CHALLENGE_GROUPS; i++) {
            if (pProfile->aMedal[i]) {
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
    case CRAP_LOCK_LINKED_ASSET:
        isLocked = 0;
        break;
    default:
        isLocked = 0;
        break;
    }
    return isLocked;
}

// Packs a date into one number: day * 1000000 + month * 10000 + year (FE_IntToDate unpacks it).
int FE_DateToInt(int nMonth, int nDay, int nYear) {
    int nDate = nYear;
    nDate += nMonth * 10000;
    nDate += nDay * 1000000;
    return nDate;
}

// Unpacks a date FE_DateToInt packed into its month, day and year.
void FE_IntToDate(int nDate, int* pMonth, int* pDay, int* pYear) {
    *pDay = nDate / 1000000;
    nDate -= *pDay * 1000000;
    *pMonth = nDate / 10000;
    nDate -= *pMonth * 10000;
    *pYear = nDate;
}

// Notes which Create-A-Player assets are locked for pProfile, one bit each in aAssetLocked
// (FE_CrAP_IsItemLocked, each tested with its own gender made current); nothing before the asset
// database is loaded (menu message GM_vCheckCrAPUnlocks).
void FE_CrAP_SetupLockedAssets(SaveProfile* pProfile) {
    int i;
    int nCount;
    s8 nSaved;
    if (FE_CrAP_IsCrAPDBLoaded()) {
        nSaved = FE_CrAP_GetCurrentGender();
        nCount = FE_CrAP_GetNumEntriesInCrAPDB();
        for (i = 0; i < nCount; i++) {
            FE_CrAP_SetCurrentGender(FE_CrAP_GetAssetGender(i));
            if (FE_CrAP_IsItemLocked(i, pProfile)) {
                BitArray_SetBit(pProfile->aAssetLocked, i);
            } else {
                BitArray_ClearBit(pProfile->aAssetLocked, i);
            }
        }
        FE_CrAP_SetCurrentGender(nSaved);
    }
}

// ---- the created golfer's parts -----------------------------------------------------------------

// pProfile's created golfer's equipment tiers, from the equipment in the 53 slots of the profile
// being worked on (FE_CrAP_GetEquippedAsset reads that profile, not pProfile; every caller passes
// it): each slot can raise up to two attributes' tiers.
void FE_CrAP_UpdateUserAttributeMods(SaveProfile* pProfile) {
    s32 i;
    int nAsset;
    s16 nSlot;
    int nAttrA;
    int nAttrB;
    int nTierA;
    int nTierB;
    if (FE_CrAP_IsCrAPDBLoaded()) {
        for (i = 0; i < NUM_ATTRS; i++) {
            pProfile->createdGolfer.modLevel[i] = 0;
        }
        for (nSlot = 0; nSlot < CRAP_NUM_ITEM_SLOTS; nSlot++) {
            nAsset = FE_CrAP_GetEquippedAsset(nSlot);
            if (nAsset >= 0) {
                nAttrA = FE_CrAP_GetPartAttributeUpgrade1ByAssetID(nAsset);
                nAttrB = FE_CrAP_GetPartAttributeUpgrade2ByAssetID(nAsset);
                nTierA = FE_CrAP_GetPartAttributeModifier1ByAssetID(nAsset);
                nTierB = FE_CrAP_GetPartAttributeModifier2ByAssetID(nAsset);
                if (nAttrA >= 0 && pProfile->createdGolfer.modLevel[nAttrA] < nTierA) {
                    pProfile->createdGolfer.modLevel[nAttrA] = nTierA;
                }
                if (nAttrB >= 0 && pProfile->createdGolfer.modLevel[nAttrB] < nTierB) {
                    pProfile->createdGolfer.modLevel[nAttrB] = nTierB;
                }
            }
        }
    }
}

// Only part 10 (the face) has undesirable choices: scars, tattoos, acne, old age and make-up.
static u8 FE_CrAP_IsAssetUndesirable(s16 nPart, CrAPAsset* pAsset) {
    switch (nPart) {
    case 10:
        if (stricmp(pAsset->szName, "Cheek Scar & Tat") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Facial Tattoo") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Acne") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Weathered") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Old") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Gold Makeup") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Beauty 4") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Punk") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Punk Makeup") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Alt Punk") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Alt Punk Makeup") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Pink Makeup") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Old Makeup") == 0) {
            return 1;
        }
        if (stricmp(pAsset->szName, "Old") == 0) {      // "Old" is tested twice
            return 1;
        }
        break;
    }
    return 0;
}

// Puts a random choice on part nPart: a desirable one (not FE_CrAP_IsAssetUndesirable) nChance
// percent of the time, else an undesirable one; only choices FE_CrAP_IsAssetAvailableForUser
// allows, and nothing changes when none fits.
void FE_CrAP_RandomizeCategoryWithUndesirableTest(s16 nPart, int nChance) {
    int aChoices[250];
    u32 bDesirable = (int)(Misc_RandFunc(RANDOM_GAME) % 100) < nChance;
    int nFound = 0;
    int nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(nPart, 0);
    int i;
    int nAsset;
    CrAPAsset* pAsset;
    for (i = 0; i < nCount; i++) {
        nAsset = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(nPart, 0, i);
        pAsset = FE_CrAP_GetAssetFromAssetIndex(nAsset);
        if (bDesirable && !FE_CrAP_IsAssetUndesirable(nPart, pAsset)
            && FE_CrAP_IsAssetAvailableForUser(nAsset)) {
            aChoices[nFound++] = i;
        } else if (!bDesirable && FE_CrAP_IsAssetUndesirable(nPart, pAsset)
                   && FE_CrAP_IsAssetAvailableForUser(nAsset)) {
            aChoices[nFound++] = i;
        }
    }
    if (nFound) {
        FE_CrAP_TurnOnPart(nPart, 0, aChoices[Misc_RandFunc(RANDOM_GAME) % nFound]);
    }
}

// The asset is named one of eight bright colours (White, Bright Red, Orange, Pink, Yellow, Green,
// Purple, Blue).
static u8 FE_CrAP_IsCrazyHairColor(CrAPAsset* pAsset) {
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

// Anything worn on the head but a plain hat (one worn backwards counts) or a visor.
static u8 FE_CrAP_IsCrazyHat(CrAPAsset* pAsset) {
    if (pAsset == NULL) {
        return 0;
    }
    if (stricmp(FE_CrAP_GetStringFromTable(pAsset->nCategory), "Hats") == 0 &&
        strstr(pAsset->szName, "backwards") == NULL) {
        return 0;
    }
    if (stricmp(FE_CrAP_GetStringFromTable(pAsset->nCategory), "Visors") == 0) {
        return 0;
    }
    return 1;
}

// The same test as FE_CrAP_IsCrazyHairColor.
static u8 FE_CrAP_IsCrazyFaceHairColor(CrAPAsset* pAsset) {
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

// A random look for the created golfer (menu message GM_vRandomizeCrAPLookInFaceShot, and
// FE_CrAP_RandomizeAll): random parts 10, 9 and 16; hair (part 3) with a 10% chance of corn rows,
// an afro or a mohawk; parts 4, 5 and 6 on a random choice 20%, 10% and 10% of the time, else their
// first; part 14 a crazy colour (FE_CrAP_IsCrazyHairColor) one time in five, and part 15 the same
// choice 90% of the time, else its own pick; a hat (part 0) 40% of the time, a crazy one
// (FE_CrAP_IsCrazyHat) one time in five, else part 0's first choice. Slots 5..8 and 11..14 are
// emptied, then parts 19 and 20 are put on 30% of the time each; 20% of the time part 19 gets a
// choice drawn from the count of its subcategory 3 but turned on in subcategory 0; and part 8 5% of
// the time (else slot 13 emptied).
void FE_CrAP_RandomizeFace(SaveProfile* pProfile) {
    char szDebug[256];
    u8 bPicking;
    u8 bChance;
    int nAsset;
    int nCount;
    int nPick;
    int nPrev;
    CrAPAsset* pAsset;
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 10, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 9, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 16, 0);

    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 10;
    bPicking = 1;
    nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(3, 0);
    while (bPicking) {
        nPick = Misc_RandFunc(RANDOM_GAME) % nCount;
        pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(3, 0, nPick);
        if (bChance && pAsset &&
            (stricmp(pAsset->szName, "Corn Rows") == 0 || stricmp(pAsset->szName, "Afro") == 0 ||
             stricmp(pAsset->szName, "Mohawk") == 0)) {
            FE_CrAP_TurnOnPart(3, 0, nPick);
            bPicking = 0;
        }
        if (!bChance &&
            (pAsset == NULL || (stricmp(pAsset->szName, "Corn Rows") != 0 &&
                                stricmp(pAsset->szName, "Afro") != 0 &&
                                stricmp(pAsset->szName, "Mohawk") != 0))) {
            FE_CrAP_TurnOnPart(3, 0, nPick);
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
    nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(14, 0);
    while (bPicking) {
        nPick = Misc_RandFunc(RANDOM_GAME) % nCount;
        pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(14, 0, nPick);
        if (bChance && !FE_CrAP_IsCrazyHairColor(pAsset)) {
            FE_CrAP_TurnOnPart(14, 0, nPick);
            bPicking = 0;
        }
        if (!bChance && FE_CrAP_IsCrazyHairColor(pAsset)) {
            FE_CrAP_TurnOnPart(14, 0, nPick);
            bPicking = 0;
        }
        nPrev = nPick;
    }
    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 90;
    if (bChance) {
        FE_CrAP_TurnOnPart(15, 0, nPrev);
    } else {
        bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 80;
        bPicking = 1;
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(15, 0);
        while (bPicking) {
            nPick = Misc_RandFunc(RANDOM_GAME) % nCount;
            pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(15, 0, nPick);
            if (bChance && !FE_CrAP_IsCrazyFaceHairColor(pAsset)) {
                FE_CrAP_TurnOnPart(15, 0, nPick);
                bPicking = 0;
            }
            if (!bChance && FE_CrAP_IsCrazyFaceHairColor(pAsset)) {
                FE_CrAP_TurnOnPart(15, 0, nPick);
                bPicking = 0;
            }
        }
    }

    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 40;
    if (bChance) {
        bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 80;
        bPicking = 1;
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(CRAP_PART_HEADWEAR, 0);
        while (bPicking) {
            nPick = Misc_RandFunc(RANDOM_GAME) % nCount;
            pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(CRAP_PART_HEADWEAR, 0, nPick);
            if (bChance && !FE_CrAP_IsCrazyHat(pAsset)) {
                FE_CrAP_TurnOnPart(CRAP_PART_HEADWEAR, 0, nPick);
                bPicking = 0;
            }
            if (!bChance && FE_CrAP_IsCrazyHat(pAsset)) {
                FE_CrAP_TurnOnPart(CRAP_PART_HEADWEAR, 0, nPick);
                bPicking = 0;
            }
        }
        nAsset = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(CRAP_PART_HEADWEAR, 0,
                                                                                 nPick);
        sprintf(szDebug, "I hate everone: %d", nAsset);     // a leftover debug line; never shown
    } else {
        FE_CrAP_TurnOnPart(CRAP_PART_HEADWEAR, 0, 0);
    }

    FE_CrAP_UnequipSlot(5);
    FE_CrAP_UnequipSlot(6);
    FE_CrAP_UnequipSlot(7);
    FE_CrAP_UnequipSlot(8);
    FE_CrAP_UnequipSlot(11);
    FE_CrAP_UnequipSlot(12);
    FE_CrAP_UnequipSlot(13);
    FE_CrAP_UnequipSlot(14);
    if (Misc_RandFunc(RANDOM_GAME) % 100 < 30) {
        FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_PART_JEWELRY, 0);
    }
    if (Misc_RandFunc(RANDOM_GAME) % 100 < 30) {
        FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_PART_MISCELLANEOUS, 0);
    }
    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 20;
    if (bChance) {
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(CRAP_PART_JEWELRY, 3);
        nPick = Misc_RandFunc(RANDOM_GAME) % nCount;
        FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(CRAP_PART_JEWELRY, 3, nPick);
        FE_CrAP_TurnOnPart(CRAP_PART_JEWELRY, 0, nPick);
    }
    bChance = Misc_RandFunc(RANDOM_GAME) % 100 < 5;
    if (bChance) {
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(CRAP_PART_EYEWEAR, 0);
        FE_CrAP_TurnOnPart(CRAP_PART_EYEWEAR, 0, Misc_RandFunc(RANDOM_GAME) % nCount);
    } else {
        FE_CrAP_UnequipSlot(13);
    }
}

// A whole random created golfer (menu message GM_vRandomizeCrAPGolferInIdleShot): every subcategory
// of part 12 (clubs and balls) but 4 at its first choice, FE_SetCrapClub(0), random parts 1, 2 and
// 7, then part 7 again in subcategory 1 or 2, and a random look (FE_CrAP_RandomizeFace).
void FE_CrAP_RandomizeAll(SaveProfile* pProfile) {
    FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 1, 0);
    FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 2, 0);
    FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 3, 0);
    FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 5, 0);
    FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 6, 0);
    FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 7, 0);
    FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 0, 0);
    FE_SetCrapClub(0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_PART_SHIRTS, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_PART_PANTS, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_PART_SHOES, 0);
    FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem(pProfile, CRAP_PART_SHOES,
                                                    (Misc_RandFunc(RANDOM_GAME) & 1) + 1, 0);
    FE_CrAP_RandomizeFace(pProfile);
}

// Part nPart at a random subcategory (FE_CrAP_GetNumberOfSubcategoryIndicesForCategory; 0 when it
// has none), then a random choice in it (FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem with the
// same nChance), which is returned.
int FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(SaveProfile* pProfile, s16 nPart, int nChance) {
    int nCount = FE_CrAP_GetNumberOfSubcategoryIndicesForCategory(nPart);
    int nPick;
    if (nCount > 0) {
        nPick = Misc_RandFunc(RANDOM_GAME) % nCount;
    } else {
        nPick = 0;
    }
    return FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem(pProfile, nPart, nPick, nChance);
}

// Part nPart, subcategory b at a random choice, which is returned (-1: nothing was picked). With a
// chance of nChance percent the part is left alone, except in the demo set-up (SESSION_DEMO_SETUP),
// where it gets its first choice. Outside that mode only choices FE_CrAP_IsAssetAvailableForUser
// allows are drawn (at most 250; none: the first choice).
int FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem(SaveProfile* pProfile, s16 nPart, int b, int nChance) {
    int aChoices[250];
    int nFound = 0;
    int nCount;
    int i;
    int nPick;
    FE_CrAP_GetNumEntriesInCrAPDB();
    if ((int)(Misc_RandFunc(RANDOM_GAME) % 100) + 1 <= nChance) {
        if (gSession.uFlags & SESSION_DEMO_SETUP) {
            FE_CrAP_TurnOnPart(nPart, b, 0);
            return 0;
        }
        return -1;
    }
    if (gSession.uFlags & SESSION_DEMO_SETUP) {
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(nPart, b);
        if (nCount != 0) {
            nPick = Misc_RandFunc(RANDOM_GAME) % nCount;
            FE_CrAP_TurnOnPart(nPart, b, nPick);
            return nPick;
        }
    } else {
        nCount = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(nPart, b);
        for (i = 0; i < nCount; i++) {
            if (FE_CrAP_IsAssetAvailableForUser(
                    FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i))) {
                aChoices[nFound] = i;
                nFound++;
            }
            if (nFound == 250) break;
        }
        if (nFound == 0) {
            FE_CrAP_TurnOnPart(nPart, b, 0);
            return 0;
        }
        nPick = Misc_RandFunc(RANDOM_GAME) % nFound;
        FE_CrAP_TurnOnPart(nPart, b, aChoices[nPick]);
        return aChoices[nPick];
    }
    return -1;
}

// Only while the menus work on their working copy (bCopy): with the Create-A-Player trigger
// animations off, a random part 9, then the first choice of parts 3 (hair), 14, 15, 16 and of every
// subcategory of part 12 (clubs and balls), choices 0..7 of part 13's subcategories 0 and 1 and the
// first of its subcategory 2. Called when the menu golfer is golfer 7 or 29 and its textures are
// set up (FEgolferanim.c FE_StreamFunc_TexturesInit).
void FE_CrAP_EquipDefaults(void) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    int i;
    if (gpFEProfile->bCopy) {
        FE_CrAP_SetTriggerAnims(0);
        FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 9, 0);
        FE_CrAP_TurnOnPart(3, 0, 0);
        FE_CrAP_TurnOnPart(0xE, 0, 0);
        FE_CrAP_TurnOnPart(0xF, 0, 0);
        FE_CrAP_TurnOnPart(0x10, 0, 0);
        FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 0, 0);
        FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 1, 0);
        FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 2, 0);
        FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 3, 0);
        FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 5, 0);
        FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 6, 0);
        FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 7, 0);
        FE_CrAP_TurnOnPart(CRAP_PART_CLUBS, 4, 0);
        for (i = 0; i < CRAP_MAX_CUSTOM_ANIMS; i++) {
            FE_CrAP_TurnOnPart(0xD, CUSTOMANIM_GOOD_PUTT, i);
            FE_CrAP_TurnOnPart(0xD, CUSTOMANIM_BAD_PUTT, i);
        }
        FE_CrAP_TurnOnPart(0xD, CUSTOMANIM_SWING, 0);
        FE_CrAP_SetTriggerAnims(1);
    }
}

// Leaves the menus for a game (menu message GM_vSetupPlayers). In game modes 5 and 11, when slot 0
// holds a profile its backup row becomes row 0 and player 0 plays the created golfer (unless
// gpFEProfile->bGolferPicked is set); else player 0 plays golfer 0. Each player slot is a CPU player
// (no profile, no bag), a loaded profile (a created golfer brings its own bag), a CPU controller (no
// profile) or a table golfer with its bag (its save slot still marked active); slots past the players
// have no profile. Then the menus' return mode (gFEState.nMode): the game mode, or 4 (a ladder event),
// 23 (PGA TOUR), 27 (mode 10 with gpFEProfile->bAwardReplay set) or 28 (lessons with a TOUR card).
// Last: bDemoStarting cleared, the fade to black started, the demo off, and the front end's audio and
// ladder closed (Gaud_ExitFE, GameMode4_ExitFE_Empty).
void FE_vExitUI(void) {
    int i;
    if (GM_GetModeType() == GM_PlayNow_mode || GM_GetModeType() == GM_Lessons_mode) {
        if (gpSaveData[0].bActive) {
            gFEState.aBackup[0] = 0;
            if (!gpFEProfile->bGolferPicked) {
                Session_SetGolfer(FIRST_CREATED_GOLFER, 0);
            }
        } else {
            Session_SetGolfer(GOLFER_WOODS_e, 0);
        }
    }
    for (i = 0; i < SAVE_NUM_SLOTS; i++) {
        if (gFEState.aCPU[i]) {
            gSession.nController[i] = PLR_CONTROLLER_AI_e;
            gSession.uBag[i] = 0;
            gpSaveData[i].bActive = 0;
        } else if (gFEState.aLoaded[i]) {
            gpSaveData[i].bActive = 1;
            if (gSession.nGolfer[i] >= FIRST_CREATED_GOLFER) {
                gSession.uBag[i] = gpSaveData[i].createdGolfer.clubAvailable;
            }
        } else if (gSession.nController[i] == PLR_CONTROLLER_AI_e) {
            gpSaveData[i].bActive = 0;
        } else if (!gFEState.aLoaded[i]) {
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
        gFEState.nMode = 27;
    }
    if (gFEState.nMode == GM_Lessons_mode && gpSaveData[gpFEProfile->nSlot].nTourCardLevel > 0) {
        gFEState.nMode = 28;
    }
    gFEState.bDemoStarting = 0;
    gUIState.bFadeToBlack = 1;
    gSession.bDemo = 0;
    Gaud_ExitFE();
    GameMode4_ExitFE_Empty();
}

// ---- the profile backups in ARAM ---------------------------------------------------------------

// Moves the profile backups (gFEState.pProfileBackups) out to ARAM (allocated once, kept in
// gFEBackupAramAddr) and frees their main memory; nothing when they are not in main memory
// (FE_vCloseModule).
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

// Gives the profile backups (gFEState.pProfileBackups) main memory again, cleared, and copies them
// back from ARAM if they were there, freeing the ARAM (FE_vInitModule). Nothing when they are already
// in main memory.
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

// Whether attribute nAttr is one of the hidden ones (ATTR_AGGRESSION, ATTR_IQ, ATTR_SPEED), which
// FE_CloseManager keeps from the golfer table when it copies a created golfer in.
static u8 FE_IsHiddenAttribute(int nAttr) {
    int bHidden = 0;
    if (nAttr == ATTR_AGGRESSION || nAttr == ATTR_IQ || nAttr == ATTR_SPEED) {
        bHidden = 1;
    }
    return bHidden;
}
