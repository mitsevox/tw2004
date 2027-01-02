// FE_Manager.c: the front end's manager. In order:
//  - start-up (FE_vOpenONCE) and the golfers' bios from the stream (FE_CharBios_*);
//  - movies: their paths, the movie queue the menus fill and FE_movieFade plays after a fade to black,
//    the intro movie, a trophy ball's replay;
//  - the module's start and shut-down (FE_vInitModule / FE_vCloseModule, FE_InitManager /
//    FE_CloseManager, which copies the created golfers into the golfer table);
//  - the profile backups the menus keep (FE_BackupProfile...), then the getters (FE_spGetGolfer,
//    FE_GetCurrentProfile, FE_GetCurrUserID) and FE_bIsLicensedGolfer;
//  - Create-A-Player's daily sale, the item lock check (FE_CrAP_IsItemLocked; FE_DateToInt /
//    FE_IntToDate sit among them), the equipment tiers, the random created golfer and its default
//    choices;
//  - FE_vExitUI, which sets the players up when the menus start a game, and the profile backups'
//    moves out to ARAM and back while a game runs.

#include "engine.h"
#include "ustream.h"
#include "game.h"
#include "charstate.h"
#include "core/easb.h"
#include "frontend/fe.h"
#include "core/goaram.h"
#include "llvideo.h"
#include "core/gameaudio.h"
#include "game/modes/ladder.h"

// This file's functions.
static void FE_CharBios_FreeStreamMemory(void);
static void FE_Manager_FreeStreamMemory(void);
static void FE_CharBios_LoadBIOfromStream(TStreamData* pObject);
static void FE_MakeMoviePathWithSubDir(char* pName, char* pDir, char* pPath);
static void FE_MakeBioMoviePath(char* pName, char* pPath);
static void FE_PreMovieSetup(void);
static void FE_PostMovieSetup(void);
static void FE_InitManager(void);
static void FE_CloseManager(void);
static void FE_CrAP_UpdateSaleInfo(int a, int b);
static u8   FE_CrAP_IsAssetUndesirable(s16 nPart, FE_CrAP_Asset_t* pAsset);
static u8   FE_CrAP_IsCrazyHairColor(FE_CrAP_Asset_t* pAsset);
static u8   FE_CrAP_IsCrazyHat(FE_CrAP_Asset_t* pAsset);
static u8   FE_CrAP_IsCrazyFaceHairColor(FE_CrAP_Asset_t* pAsset);
static void FE_MoveBackupsToARAM(void);
static void FE_RestoreBackupsFromARAM(void);
static u8   FE_IsHiddenAttribute(int nAttr);

FEState gFEState;               // the front end's state: player slots, backup rows, the movie queue
FEProfile* gpFEProfile;         // the profile the menus work on (FE_InitManager .. FE_CloseManager)
u32 gFEBackupAramAddr;          // the profile backups' ARAM address while they are there (0: not)
u32 gFEBackupSize;              // the profile backups' size in bytes (FE_BACKUP_SIZE)
FEBio* gpFEBios;                // the golfers' bios, copied from the 'BIO ' stream object

// A new profile's unlocks (UserInfo_ResetUserInfo, PasswordManager_SetDefaults): golfers 0..29 are
// gStartUnlockedGolfers and gStartLockedGolfers (the ones the single-golfer cheat codes unlock);
// every course is unlocked but gStartLockedCourses. GM_GetGameProgress counts the locked ones since
// unlocked.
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

// Sets the front end's state up once, at start-up (gomainloop GO_vOpenONCE): no player slot loaded or
// CPU, no backup rows (aBackup -1), no profile backups (pProfileBackups), no movie queued, the menus'
// start mode (nMode) -1; bFirstTime, bMenuScriptFlag and bTourCardWithheld set, bDemoStarting and
// nMCRewardMoney cleared. Then the points uiProcessPolygon.c draws the loading bar's tiles at
// (UI_InitLoadingBarTilePositions) and no loading picture (gUILoadingScreen).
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

// Frees the golfers' bios (gpFEBios, the copy FE_CharBios_LoadBIOfromStream made), if there are
// any.
static void FE_CharBios_FreeStreamMemory(void) {
    if (gpFEBios != NULL) {
        Circular_MemFreeFunc(gpFEBios);
        gpFEBios = NULL;
    }
}

// Empty. Called only by FE_CloseManager, right after FE_CharBios_FreeStreamMemory.
static void FE_Manager_FreeStreamMemory(void) {
}

// Has the stream loader hand 'BIO ' objects (the golfers' bios) to FE_CharBios_LoadBIOfromStream.
// Called by the front end's stream-client registration (StreamManager.c
// StreamManagerFrontend_RegisterStreamClients).
void FE_CharBios_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback(TAG('B', 'I', 'O', ' '), FE_CharBios_LoadBIOfromStream);
}

// Empty. Called by the front end's stream-client registration (StreamManager.c
// StreamManagerFrontend_RegisterStreamClients), right after FE_CharBios_RegisterStreamClients.
void FE_Manager_RegisterStreamClients(void) {
}

// Stops the stream loader handing 'BIO ' objects to FE_CharBios_LoadBIOfromStream
// (StreamManager.c StreamManagerFrontend_UnregisterStreamClients).
void FE_CharBios_UnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback(TAG('B', 'I', 'O', ' '));
}

// The 'BIO ' stream object's handler: copies its data (the golfers' bios, FEBio records) into a new
// block, gpFEBios, and frees the object.
static void FE_CharBios_LoadBIOfromStream(TStreamData* pObject) {
    gpFEBios = Circular_MemAllocFunc(pObject->uSize, MEMTYPE_LOW, 32, "FE_Manager.c", 285);
    Mem_cpy(gpFEBios, pObject->pData, pObject->uSize);
    Circular_MemFreeFunc(pObject);
}

// A movie's skip test (LLVideo_PlayFile's pfnStop, whose arguments it ignores): any button on any
// controller.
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
void FE_MakeMoviePath(char* pName, char* pPath) {
    sprintf(pPath, "data/movies/%s.%s", pName, "NGC");
}

// A movie's path in a subfolder of the movies folder: "data/movies/<dir>/<name>.NGC".
static void FE_MakeMoviePathWithSubDir(char* pName, char* pDir, char* pPath) {
    sprintf(pPath, "data/movies/%s/%s.%s", pDir, pName, "NGC");
}

// A cameo movie's path: "data/movies/cameos/<name>.NGC" (uiProcessPolygon.c).
void FE_MakeCameoMoviePath(char* pName, char* pPath) {
    FE_MakeMoviePathWithSubDir(pName, "cameos", pPath);
}

// A golfer's bio movie's path: "data/movies/bios/<name>.NGC" (FE_movieFade, for "bio<nn>").
static void FE_MakeBioMoviePath(char* pName, char* pPath) {
    FE_MakeMoviePathWithSubDir(pName, "bios", pPath);
}

// ---- the movie queue: the menus queue a movie, the screen fades to black and it plays ----------

// Adds an entry to the movie queue (gFEState.aMovies, a ring of FE_NUM_MOVIES) and returns it for
// the caller to fill in (menu messages GM_vPlayCredits, GM_vQueueMovie). Nothing checks for a full
// ring.
FEMovie* FE_movieGetFreeEntry(void) {
    FEMovie* pMovie = &gFEState.aMovies[gFEState.nMovieFree++];
    if (gFEState.nMovieFree % FE_NUM_MOVIES == 0) {
        gFEState.nMovieFree = 0;
    }
    return pMovie;
}

// The queue is empty.
u8 FE_movieIsQueueEmpty(void) {
    return gFEState.nMovieFree == gFEState.nMovieNext;
}

// Once a frame: while a movie is queued, fade the screen to black; once it is black, play the
// movie and take it off the queue.
void FE_movieFade(void) {
    char szPath[256];
    char szName[32];
    f32 vColor[4];
    FEMovie* pMovie;
    if (!FE_movieIsQueueEmpty()) {
        vColor[0] = 0.0f;
        vColor[1] = 0.0f;
        vColor[2] = 0.0f;
        vColor[3] = gUIState.fFade;
        PostFx_SetFadeAllViews(1, vColor);
        gUIState.fFade += 0.05f;
        pMovie = &gFEState.aMovies[gFEState.nMovieNext];
        if (gUIState.fFade >= 1.0f) {
            Gaud_StopMusic();
            FE_PreMovieSetup();
            switch (pMovie->nKind) {
            case FE_MOVIE_CREDITS:
                FE_MakeMoviePath("credits", szPath);
                LLVideo_PlayFile(szPath, FE_IsMovieSkipPressed, 0, 0);
                break;
            case FE_MOVIE_BIO:
                sprintf(szName, "bio%02d", pMovie->nBio + 1);
                FE_MakeBioMoviePath(szName, szPath);
                LLVideo_PlayFile(szPath, FE_IsMovieSkipPressed, 0, 0);
                break;
            case 4:                     // fake match: the original never compares with 4; this empty
                break;                  // case only makes the dispatch test 3 before 1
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

// Makes room before a movie plays (FE_movieFade): the menu golfers' streaming is stopped
// (FE_StreamSetNextState(1), interrupted, waited for), and the golfer cache cleared.
// UI_FreeTxf2BankPixels frees the texture banks marked for it, and nothing marks any.
static void FE_PreMovieSetup(void) {
    FE_StreamSetNextState(1);
    FE_StreamInterruptState();
    FE_StreamWaitForState(1);
    FE_vClearGolferCache();
    FE_vExecuteClearGolferCache();
    UI_FreeTxf2BankPixels();
}

// After a movie (FE_movieFade): the menu golfers' textures set up again
// (FE_InitGolferTextures).
static void FE_PostMovieSetup(void) {
    UI_AfterMovie_Empty();
    FE_InitGolferTextures();
}

// Empty. Called when the menus' fade to black ends and game mode 23, the PGA TOUR
// season, starts (uiProcessInterface.c UI_ExitFade).
void FE_PlayPGATourMovie(void) {
}

// Empty. Called when the menus' fade to black ends and game
// mode 24, the real-time events, starts (uiProcessInterface.c UI_ExitFade).
void FE_PlayRTEMovie(void) {
}

// Empty. Called when the menus' fade to black ends and game mode 4, the ladder,
// starts (uiProcessInterface.c UI_ExitFade).
void FE_PlayLadderMovie(void) {
}

// Plays the intro movie at boot (GoEntry.c), except in the demo set-up (SESSION_DEMO_SETUP); any
// button skips it (FE_IsMovieSkipPressed).
void FE_PlayIntroMovies(void) {
    char szPath[64];
    if (!(gSession.uFlags & SESSION_DEMO_SETUP)) {
        FE_MakeMoviePath("intro", szPath);
        LLVideo_PlayFile(szPath, FE_IsMovieSkipPressed, 0, 0);
    }
}

// Sets a trophy ball's saved shot up to be replayed (the trophy room, menu message
// GM_vShowAwardReplay): copies it into gReplayData, then game mode 10 (the replay) with its golfer
// as player 0's and its course.
void FE_PlayTrophyBallHighlight(REPLAY_MOMENT_t* pReplay) {
    Mem_cpy(&gReplayData, pReplay, sizeof(REPLAY_MOMENT_t));
    GM_SetModeType(GM_Replay_mode);
    Session_SetGolfer(gReplayData.player.data.ID, 0);
    GM_SetCurrentCourse(gReplayData.nCourse);
}

// Starts the front end (GO_vInitFE): the 'txf ' texture-group stream client
// (TG_vRegisterStreamClients), the menus' message table, the manager (FE_InitManager), the menu
// golfers' module, and the profile backups back from ARAM (FE_RestoreBackupsFromARAM).
void FE_vInitModule(void) {
    TG_vRegisterStreamClients();
    FE_InitGameMessages();
    FE_InitManager();
    FE_vInitFECharModule();
    FE_RestoreBackupsFromARAM();
}

// Shuts the front end down (gomainloop GO_vCloseFE): the manager (FE_CloseManager: the created
// golfers into the golfer table, the bios and the menus' profile freed), then the profile backups
// out to ARAM (FE_MoveBackupsToARAM).
void FE_vCloseModule(void) {
    FE_CloseManager();
    FE_MoveBackupsToARAM();
}

// Allocates the profile the menus work on (gpFEProfile), cleared: slot 0, the slot's own profile (not
// the working copy), nMenuScriptValue1 -1; clears every gUITxf2BankState entry and gUILoadingScreen
// (bRunning, its picture); keeps the hashes of the logo textures "__LogoSquare" and "__LogoRect".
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

// Closes the manager (FE_vCloseModule). First every player on a created golfer gets its save slot's
// created golfer (gpSaveData[i].createdGolfer) copied over its golfer-table entry, keeping the
// table's hidden attributes (FE_IsHiddenAttribute: aggression, IQ, speed) in both attribute
// blocks. Then the bios (FE_CharBios_FreeStreamMemory) and the menus' profile (gpFEProfile) are freed.
static void FE_CloseManager(void) {
    int i;
    int j;
    int nGolfer;
    s8 aAttr[NUM_ATTRS];
    s8 aAttrAlt[NUM_ATTRS];
    for (i = 0; i < gSession.nNumPlayers; i++) {
        nGolfer = gSession.nGolfer[i];
        if (nGolfer >= FIRST_CREATED_GOLFER) {
            gSession.nGolfer[i] = nGolfer;      // stored back unchanged
            for (j = 0; j < NUM_ATTRS; j++) {
                aAttr[j] = gGolferTable[nGolfer].baseStats[j];
                aAttrAlt[j] = gGolferTable[nGolfer].crapStats[j];
            }
            Mem_cpy(&gGolferTable[gSession.nGolfer[i]], &gpSaveData[i].createdGolfer, sizeof(GolferData_t));
            for (j = 0; j < NUM_ATTRS; j++) {
                if (FE_IsHiddenAttribute(j)) {
                    gGolferTable[gSession.nGolfer[i]].baseStats[j] = aAttr[j];
                    gGolferTable[gSession.nGolfer[i]].crapStats[j] = aAttrAlt[j];
                }
            }
        }
    }
    FE_CharBios_FreeStreamMemory();
    FE_Manager_FreeStreamMemory();
    Circular_MemFreeFunc(gpFEProfile);
}

// Backs up every active save slot's profile (gpSaveData[0..3]) into the row of the same number of
// the backups (gFEState.pProfileBackups; menu message GM_vBackupAllProfiles).
void FE_BackupAllProfiles(void) {
    int i;
    for (i = 0; i < 4; i++) {
        if (gpSaveData[i].bActive) {
            Mem_cpy(&gFEState.pProfileBackups[i], &gpSaveData[i], sizeof(SaveProfile));
        }
    }
}

// Backs up save slot nSlot's profile into the backups (gFEState.pProfileBackups). A slot with a backup
// row (aBackup) overwrites it. A slot without one takes row nSlot: when some row is free (not bActive)
// and it is not row nSlot, the two rows are swapped first (FE_SwapBackupRows), so what sat in row
// nSlot moves to the free row (no aBackup is changed for it); with no free row, row nSlot is
// overwritten.
void FE_BackupProfileClaimRow(int nSlot) {
    int nFree = -1;
    int i;
    if (gFEState.aBackup[nSlot] == -1) {
        for (i = 0; i < 4; i++) {
            if (!gFEState.pProfileBackups[i].bActive) {
                nFree = i;
                break;
            }
        }
        if (nFree == -1) {
            Mem_cpy(&gFEState.pProfileBackups[nSlot], &gpSaveData[nSlot], sizeof(SaveProfile));
            gFEState.aBackup[nSlot] = nSlot;
        } else if (nSlot == nFree) {
            Mem_cpy(&gFEState.pProfileBackups[nSlot], &gpSaveData[nSlot], sizeof(SaveProfile));
            gFEState.aBackup[nSlot] = nSlot;
        } else {
            FE_SwapBackupRows(nFree, nSlot);
            Mem_cpy(&gFEState.pProfileBackups[nSlot], &gpSaveData[nSlot], sizeof(SaveProfile));
            gFEState.aBackup[nSlot] = nSlot;
        }
    } else {
        Mem_cpy(&gFEState.pProfileBackups[gFEState.aBackup[nSlot]], &gpSaveData[nSlot], sizeof(SaveProfile));
    }
}

// Backs up save slot nSlot's profile into its backup row (gFEState.aBackup[nSlot], menu message
// GM_vBackupProfile). The slot must have a row: -1 is not checked.
void FE_BackupProfile(int nSlot) {
    Mem_cpy(&gFEState.pProfileBackups[gFEState.aBackup[nSlot]], &gpSaveData[nSlot], sizeof(SaveProfile));
}

// Swaps backup rows a and b (gFEState.pProfileBackups) through a temporary block.
void FE_SwapBackupRows(int a, int b) {
    SaveProfile* pTemp = Circular_MemAllocFunc(sizeof(SaveProfile), MEMTYPE_HIGH, 32, "FE_Manager.c", 1194);
    Mem_cpy(pTemp, &gFEState.pProfileBackups[b], sizeof(SaveProfile));
    Mem_cpy(&gFEState.pProfileBackups[b], &gFEState.pProfileBackups[a], sizeof(SaveProfile));
    Mem_cpy(&gFEState.pProfileBackups[a], pTemp, sizeof(SaveProfile));
    Circular_MemFreeFunc(pTemp);
}

// Golfer nGolfer's record: its golfer-table entry, or for a created golfer (FIRST_CREATED_GOLFER
// and up) the created golfer of the profile the menus work on (FE_GetCurrentProfile).
GolferData_t* FE_spGetGolfer(int nGolfer) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    if (nGolfer < FIRST_CREATED_GOLFER) {
        return &gGolferTable[nGolfer];
    }
    return &pProfile->createdGolfer;
}

// ---- the profile being worked on ---------------------------------------------------------------

// The profile the front end is working on: its working copy while bCopy is set, else the slot's own
// save profile.
SaveProfile* FE_GetCurrentProfile(void) {
    if (gpFEProfile->bCopy) {
        return &gpFEProfile->profile;
    }
    return &gpSaveData[gpFEProfile->nSlot];
}

// The player slot whose profile the menus work on (gpFEProfile->nSlot, the slot
// FE_GetCurrentProfile reads when not on the working copy).
int FE_GetCurrUserID(void) {
    return gpFEProfile->nSlot;
}

// Whether golfer nGolfer is one of the 16 licensed golfers (ids 0, 1, 3, 4, 5, 7, 10, 11, 13, 14,
// 18, 21, 22, 23, 24 and 28). Session_SetCharacterStyle gives them ball type 0 and the other golfers a
// ball picked from their spin.
u8 FE_bIsLicensedGolfer(int n) {
    if (n == GOLFER_WOODS_e || n == GOLFER_SUPERTIGER_e || n == 3 || n == 4 || n == 5 || n == 7 ||
        n == 10 || n == 11 || n == 13 || n == 14 || n == 18 ||
        n == 21 || n == 22 || n == 23 || n == 24 || n == 28) {
        return 1;
    }
    return 0;
}

// Picks today's sale items (FE_CrAP_UpdateSaleInfo) for the three sale categories (-1 clothes, -2
// accessories, -3 clubs and balls) and both genders; run once the Create-A-Player assets are loaded
// (FE_CrAP_PostAssetsLoad).
void FE_SetupSaleInfo(void) {
    FE_CrAP_UpdateSaleInfo(-1, 0);
    FE_CrAP_UpdateSaleInfo(-1, 1);
    FE_CrAP_UpdateSaleInfo(-2, 0);
    FE_CrAP_UpdateSaleInfo(-2, 1);
    FE_CrAP_UpdateSaleInfo(-3, 0);
    FE_CrAP_UpdateSaleInfo(-3, 1);
}

// A sale category (-1, -2 or -3) as the index 0, 1 or 2 of FEProfile's sale arrays; anything else
// 0.
int FE_GetSaleIDFromSaleCategory(int n) {
    switch (n) {
    case -1:
        return 0;
    case -2:
        return 1;
    case -3:
        return 2;
    default:
        return 0;
    }
}

// Picks today's sale items for gender b and sale category a (-1 clothes: parts 0, 1, 2, 7; -2
// accessories: 8, 19, 20; -3 clubs and balls: 12; anything else: nothing), seeded by today's date
// (FE_DateToInt; 3081979 if that is 0): one of the category's parts at random, then up to five
// different assets of that part for gender b (or for either) that are unlocked for the
// current profile (FE_CrAP_IsItemLocked) and have a level above 0. They go in gpFEProfile's
// aSalePart, aSaleEntry and aSaleChoice (-1: none). The draws come from RANDOM_GAME, seeded with the
// date; after them it is seeded from the clock (a new gSession.nSeed).
static void FE_CrAP_UpdateSaleInfo(int a, int b) {
    int aFound[3000];
    int aKinds[88];         // fake match: 4 are used; 88 gives the original's stack frame
    s32 nMonth;
    s32 nDay;
    s32 nYear;
    s32 nHour;
    s32 nMinute;
    s32 nSecond;
    s32 nMsec;
    s32 nPart;
    s32 nChoice;
    s16 nKind;
    int j;
    SaveProfile* pProfile;
    int nCount;
    int nCategory;
    int nSeed;
    int i;
    int nFound;
    int nKinds;
    s8 nB;                  // b as FE_CrAP_SetCurrentGender and FE_CrAP_GetAssetGender take it
    pProfile = FE_GetCurrentProfile();
    nFound = 0;
    nCount = FE_CrAP_GetNumEntriesInCrAPDB();
    nKind = 0;
    nPart = 0;
    nChoice = 0;
    nCategory = FE_GetSaleIDFromSaleCategory(a);
    switch (a) {
    case -1:
        aKinds[0] = CRAP_CATEGORY_HEADWEAR;
        aKinds[1] = CRAP_CATEGORY_SHIRTS;
        aKinds[2] = CRAP_CATEGORY_PANTS;
        aKinds[3] = CRAP_CATEGORY_SHOES;
        nKinds = 4;
        break;
    case -2:
        aKinds[0] = CRAP_CATEGORY_EYEWEAR;
        aKinds[1] = CRAP_CATEGORY_JEWELRY;
        aKinds[2] = CRAP_CATEGORY_MISC;
        nKinds = 3;
        break;
    case -3:
        aKinds[0] = CRAP_CATEGORY_EQUIPMENT;
        nKinds = 1;
        break;
    default:
        return;
    }
    RTClock_GetCurrentTime(&nMonth, &nDay, &nYear, &nHour, &nMinute, &nSecond, &nMsec);
    nSeed = FE_DateToInt(nMonth, nDay, nYear);
    for (j = 0; j < 5; j++) {
        gpFEProfile->aSaleEntry[b][nCategory][j] = -1;
        gpFEProfile->aSaleChoice[b][nCategory][j] = -1;
    }
    gpFEProfile->nDateSeed = nSeed;
    if (gpFEProfile->nDateSeed == 0) {
        gpFEProfile->nDateSeed = 3081979;          // 8/3/1979, packed as FE_DateToInt does
    }
    Misc_SetSeedFunc(RANDOM_GAME, gpFEProfile->nDateSeed);
    gpFEProfile->aSalePart[b][nCategory] = aKinds[Misc_RandFunc(RANDOM_GAME) % nKinds];
    nB = b;
    for (i = 0; i < nCount; i++) {
        FE_CrAP_SetCurrentGender(FE_CrAP_GetAssetGender(i));
        nKind = FE_CrAP_GetCategoryFromAssetID(i);
        if (nKind == gpFEProfile->aSalePart[b][nCategory] &&
            (FE_CrAP_GetAssetGender(i) == nB || FE_CrAP_GetAssetGender(i) == CRAP_GENDER_EITHER) &&
            !FE_CrAP_IsItemLocked(i, pProfile) && FE_CrAP_GetLevelFromAssetID(i) > 0) {
            aFound[nFound] = i;
            nFound++;
        }
    }
    FE_CrAP_SetCurrentGender(nB);
    for (j = 0; j < 5; j++) {
        if (j >= nFound) break;
    retry:
        FE_CrAP_GetCategorySubcategoryAndEntryNumFromAssetID(aFound[Misc_RandFunc(RANDOM_GAME) % nFound],
                &nKind, &nPart, &nChoice);
        gpFEProfile->aSaleEntry[b][nCategory][j] = nPart;
        gpFEProfile->aSaleChoice[b][nCategory][j] = nChoice;
        for (i = 0; i < j; i++) {
            if (gpFEProfile->aSaleEntry[b][nCategory][j] == gpFEProfile->aSaleEntry[b][nCategory][i] &&
                gpFEProfile->aSaleChoice[b][nCategory][j] == gpFEProfile->aSaleChoice[b][nCategory][i]) {
                goto retry;                         // fake match: a do-while scores 98.3
            }
        }
    }
    gSession.nSeed = Misc_CreateRandomSeed();
    Misc_SetSeedFunc(RANDOM_GAME, gSession.nSeed);
}

// Whether Create-A-Player asset nAsset is still locked for profile pProfile: never in the demo
// set-up (SESSION_DEMO_SETUP) or with the cheat PASSWORD_ALL_FREE. The asset gives a lock kind
// (FE_CrAP_GetPartGMLockIDByAssetNum) and a value n (FE_CrAP_GetPartGMLockValByAssetNum). Unlocked by kind:
//   0 bit n of aAssetOwned (bought)       2 a Game Boy Advance was linked (CRAP_LOCK_GBA_LINK)
//   6 code n of "A".."E" entered          7 award aTourWins[n] won; 8 n of those 31 won
//   9 PGA TOUR season n reached           10 sponsor n's code entered
//                                            (PasswordManager_IsSponsorshipPasswordEntered) or signed
//   11 n sponsors signed                  12 an EA Sports Bio of level n or more
//   14 ladder award n; 15 n of the 25     16 game progress n (GM_GetGameProgress)
//   17 real-time event award n; 18 n of the 75
//   19 gold in challenge group n
//   20 n challenge groups whose aMedal is not CHALLENGE_MEDAL_GOLD (a TOUR card counts as one more)
//   21 award n; 22 n of the first 23      23 award 23 + n (a bonus trophy ball)
//   24 n bonus trophy balls, but the count never runs
//   25 the PGA TOUR season's trophy n; 26 n of the four      27 TOUR card level n
// Kinds 3 and 13 are always locked; -1, 4, 28 and the rest never.
u8 FE_CrAP_IsItemLocked(s32 nAsset, SaveProfile* pProfile) {
    int aItemTypes[NUM_ITEM_PASSWORDS] = {PASSWORD_A, PASSWORD_B, PASSWORD_C, PASSWORD_D, PASSWORD_E};
    int nCount = 0;
    s8 nKind;
    s16 n;
    u8 bLocked;
    int i;
    if (gSession.uFlags & SESSION_DEMO_SETUP) {
        return 0;
    }
    nKind = FE_CrAP_GetPartGMLockIDByAssetNum(nAsset);
    n = FE_CrAP_GetPartGMLockValByAssetNum(nAsset);
    if (PasswordManager_IsPasswordEntered(PASSWORD_ALL_FREE)) {
        return 0;
    }
    switch (nKind) {
    case 0:
        bLocked = BitArray_TestBit(pProfile->aAssetOwned, n) == 0;
        break;
    case CRAP_LOCK_GBA_LINK:
        bLocked = !UserInfo_GetUserFlag(pProfile, USERFLAG_GBA_UNLOCKS);
        break;
    case 3:
        bLocked = 1;
        break;
    case 4:
        bLocked = 0;
        break;
    case 6:
        bLocked = BitArray_TestBit(gPasswordEnteredBits, aItemTypes[n]) == 0;
        break;
    case 7:
        bLocked = !pProfile->aTourWins[n].award.bWon;
        break;
    case 8:
        bLocked = 1;
        for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
            if (pProfile->aTourWins[i].award.bWon) {
                nCount++;
            }
        }
        if (nCount >= n) {
            bLocked = 0;
        }
        break;
    case 9:
        bLocked = pProfile->tour.nSeason < n;
        break;
    case 10:
        bLocked = 1;
        if (PasswordManager_IsSponsorshipPasswordEntered(n)) {
            bLocked = 0;
        }
        for (i = 0; i < PGA_NUM_SPONSORSHIPS; i++) {
            if (pProfile->aSponsor[i].bSigned && pProfile->aSponsor[i].nSponsor == n) {
                bLocked = 0;
            }
        }
        break;
    case 11:
        bLocked = 1;
        for (i = 0; i < PGA_NUM_SPONSORSHIPS; i++) {
            if (pProfile->aSponsor[i].bSigned) {
                nCount++;
            }
        }
        if (nCount >= n) {
            bLocked = 0;
        }
        break;
    case CRAP_LOCK_EASBIO_LEVEL:
        if (EASBio_IsBioLoaded() && n <= EASBio_GetGameLevel()) {
            bLocked = 0;
        } else {
            bLocked = 1;
        }
        break;
    case 13:
        bLocked = 1;
        break;
    case 14:
        bLocked = !pProfile->aLadderAward[n].bWon;
        break;
    case 15:
        bLocked = 1;
        for (i = 0; i < LADDER_NUM_EVENTS; i++) {
            if (pProfile->aLadderAward[i].bWon) {
                nCount++;
            }
        }
        if (nCount >= n) {
            bLocked = 0;
        }
        break;
    case 16:
        bLocked = n > GM_GetGameProgress(pProfile);
        break;
    case CRAP_LOCK_RTE_AWARD:
        bLocked = !pProfile->aRTEAward[n].bWon;
        break;
    case 18:
        bLocked = 1;
        for (i = 0; i < SAVE_NUM_RTE_AWARDS; i++) {
            if (pProfile->aRTEAward[i].bWon) {
                nCount++;
            }
        }
        if (nCount >= n) {
            bLocked = 0;
        }
        break;
    case 19:
        bLocked = pProfile->aMedal[n] != CHALLENGE_MEDAL_GOLD;
        break;
    case 20:
        bLocked = 1;
        if (pProfile->nTourCardLevel >= 1) {
            nCount = 1;
        }
        // counts the groups without a medal too: UserInfo_ResetUserInfo sets all to CHALLENGE_MEDAL_NONE
        for (i = 0; i < SAVE_NUM_CHALLENGE_GROUPS; i++) {
            if (pProfile->aMedal[i] != CHALLENGE_MEDAL_GOLD) {
                nCount++;
            }
        }
        if (nCount >= n) {
            bLocked = 0;
        }
        break;
    case 21:
        bLocked = !pProfile->aAward[n].bWon;
        break;
    case 22:
        bLocked = 1;
        for (i = 0; i < SAVE_NUM_GAME_AWARDS; i++) {
            if (pProfile->aAward[i].bWon) {
                nCount++;
            }
        }
        if (nCount >= n) {
            bLocked = 0;
        }
        break;
    case 23:
        n += SAVE_NUM_GAME_AWARDS;
        bLocked = !pProfile->aAward[n].bWon;
        break;
    case 24:
        bLocked = 1;
        // never runs: i starts past its end
        for (i = SAVE_NUM_GAME_AWARDS; i < 16; i++) {
            if (pProfile->aAward[i].bWon) {
                nCount++;
            }
        }
        if (nCount >= n) {
            bLocked = 0;
        }
        break;
    case 25:
        bLocked = !pProfile->aTourAward[n + TOURAWARD_ROOKIE_OF_YEAR].bWon;
        break;
    case 26:
        bLocked = 1;
        for (i = TOURAWARD_ROOKIE_OF_YEAR; i < NUM_TOUR_AWARDS; i++) {
            if (pProfile->aTourAward[i].bWon) {
                nCount++;
            }
        }
        if (nCount >= n) {
            bLocked = 0;
        }
        break;
    case 27:
        bLocked = pProfile->nTourCardLevel < n;
        break;
    case -1:
        bLocked = 0;
        break;
    case CRAP_LOCK_LINKED:
        bLocked = 0;
        break;
    default:
        bLocked = 0;
        break;
    }
    return bLocked;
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
static u8 FE_CrAP_IsAssetUndesirable(s16 nPart, FE_CrAP_Asset_t* pAsset) {
    switch (nPart) {
    case CRAP_CATEGORY_FACE:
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
    FE_CrAP_Asset_t* pAsset;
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

// Anything worn on the head but a plain hat (one worn backwards counts) or a visor.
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

// The same test as FE_CrAP_IsCrazyHairColor.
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
        sprintf(szDebug, "I hate everone: %d", nAsset);     // a leftover debug line; never shown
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

// A whole random created golfer (menu message GM_vRandomizeCrAPGolferInIdleShot): every subcategory
// of the equipment but the putters at its first choice with the driver shown, a random shirt, pants
// and shoes, then shoes again from subcategory 1 or 2, and a random look (FE_CrAP_RandomizeFace).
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
// first of its subcategory 2. Called when the menu golfer is a created golfer's model and its textures are
// set up (FEgolferanim.c FE_StreamFunc_TexturesInit).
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
