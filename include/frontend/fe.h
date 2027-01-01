// fe.h: the front end, the game's menus: the menu screens (FE_Manager.c), the Create-A-Player
// database (FE_CrAPDB.c), the golfers animated on menu screens (FEgolferanim.c), the PGA Tour
// messages (FE_PGATourMessages.c), the logo editor (FE_LogoDesign.c) and the career calendar's
// day-details popups (FE_CalendarPopups.c).

#ifndef FRONTEND_FE_H
#define FRONTEND_FE_H

#include "game_types.h"
#include "platform.h"
#include "endian.h"
#include "game/save.h"
#include "game/frontend.h"

// ---- the menu screens (FE_Manager.c) ---------------------------------------------------------

// A movie waiting to be played (0x108 bytes).
typedef struct FEMovie {
    s32 nKind;                  // 0x000  FE_MOVIE_CREDITS or FE_MOVIE_BIO
    u8  unk4[0x104 - 0x4];
    s32 nBio;                   // 0x104  FE_MOVIE_BIO: which one, from 0 ("bio01"); nothing writes
                                //        it (GM_vQueueMovie): always bio01
} FEMovie;
LAYOUT_ASSERT(FEMovie, 0x108);

#define FE_MOVIE_CREDITS 1      // "credits"
#define FE_MOVIE_BIO     3      // "bios/bio<nn>"
#define FE_NUM_MOVIES    6      // the length of the movie queue

// The front end's state (gFEState, 0x660 bytes).
typedef struct FEState {
    u8  aLoaded[5];             // 0x000  per player slot: a profile is loaded (its name is shown)
    u8  aCPU[5];                // 0x005  per player slot: a CPU player (FE_vExitUI gives it
                                //        CONTROLLER_CPU and no profile)
    s8  aBackup[5];             // 0x00A  per player slot: its row in pProfileBackups (-1: none)
    u8  bFirstTime;             // 0x00F  the menus' first start: the intro movie plays and the
                                //        front end loads without the loading screen; set by
                                //        FE_vOpenONCE and front-end message 150
    u8  bMenuScriptFlag;        // 0x010  a flag of the menu scripts (front-end messages 333 /
                                //        334 read and set it); set by FE_vOpenONCE
    u8  bDemoStarting;          // 0x011  the menus start the demo (GM_vStartDemo); cleared as a
                                //        game starts (FE_vExitUI)
    u8  unk12[2];
    s32 nMode;                  // 0x014  the game mode the menus start in (FE_vExitUI): the
                                //        session's, or 4, 23, 27 or 28
    u8  bTourCardWithheld;      // 0x018  while clear a profile stored without a TOUR card gets
                                //        level 1 (GM_vStoreProfileInSlot); set by FE_vOpenONCE,
                                //        cleared by the "THEKITCHENSINK" cheat code
    u8  unk19[3];
    s32 nMCRewardMoney;         // 0x01C  the memory card's reward money (GM_vSetMCRewardMoney); a
                                //        new profile gets it on top of its 25,000
    s32 nMovieNext;             // 0x020  } the movie queue: the next to play, and where the next
    s32 nMovieFree;             // 0x024  } one is added (equal when it is empty)
    FEMovie aMovies[FE_NUM_MOVIES];     // 0x028
    SaveProfile* pProfileBackups; // 0x658  backup copies of the profiles; moved to ARAM and freed
                                //        by FE_MoveBackupsToARAM
    u8  unk65C[0x660 - 0x65C];
} FEState;
LAYOUT_ASSERT(FEState, 0x660);

extern FEState gFEState;

// GM_vIsGolferUnlocked and GM_vIsGolferUnlockedByDefault set it to 0.2 for a locked golfer, else 0
// (also for one that is not available).
extern f32 gFELockedGolferShade;        // uiProcessPolygon.c's (= 0.25f); nothing reads it

// The UI's controller input and fade state (gUIState, 0x4C bytes).
typedef struct UIState {
    u8  bFadeToBlack;           // 0x00  the fade to black runs (set when the round or the menus
                                //       are left; uiProcessInterface.c draws it and clears it)
    u8  abPluggedIn[4];         // 0x01  per controller: plugged in (UI_ReadControllers); read by a
                                //       menu message (GM_vIsControllerPluggedIn: 1 for index 9)
    u8  unk5[3];
    u32 auLastButtons[4];       // 0x08  per controller: the buttons held last frame, cleared when
                                //       they have been held past 8 frames (so they count as
                                //       pressed again)
    u32 anHeldFrames[4];        // 0x18  per controller: frames the same buttons have been held,
                                //       restarted past 8; cleared by UI_vInitModule
    u8  abPluggedInLast[4];     // 0x28  per controller: abPluggedIn, copied at the end of each
                                //       UI_ReadControllers; nothing reads it
    u8  abAssigned[4];          // 0x2C  per controller: given to a player (GM_vSetPlayerController;
                                //       GM_vIsControllerAssigned reads it)
    u8  abInputEnabled[4];      // 0x30  per controller: its buttons reach the UI
                                //       (UI_SetControllerEnabled; UI_vInitModule enables all four)
    s32 nFramesNoPad;           // 0x34  frames with no controller plugged in (UI_ReadControllers)
    s32 nNumPluggedIn;          // 0x38  controllers plugged in, counted every frame
                                //       (UI_ReadControllers; GM_vGetNumControllersPluggedIn)
    s32 nPictureTable;          // 0x3C  the UI file table holding the picture entries (kind 2;
                                //       UI_ResolveFileEntries)
    u8  bButtonsBlocked;        // 0x40  no button reaches the UI: a two-player mode (7 or 26) in
                                //       the menus has too few controllers (UI_ReadControllers)
    u8  unk41[0x44 - 0x41];
    f32 fFade;                  // 0x44  the fade to black before a movie, 0 to 1
    u8  bUnread;                // 0x48  cleared by UI_vInitModule; nothing else uses it
    u8  bHideMenuGolfer;        // 0x49  set with bButtonsBlocked: the menu golfer is not drawn
                                //       (FEgolferanim.c FE_IsGolferRenderAllowed)
    u8  unk4A[0x4C - 0x4A];
} UIState;
LAYOUT_ASSERT(UIState, 0x4C);

extern UIState gUIState;

// The loading screen and its bar of eight tiles (gUILoadingScreen, 0x38 bytes): uiProcessPolygon.c
// UI_InitLoadingBar sets it up and UI_DrawLoadingScreenAndProgressBar steps it; FE_Manager.c clears
// bRunning and pPicture.
typedef struct UILoadingScreen {
    s32 nUnread;                // 0x00  set to 0 by UI_InitLoadingBar; nothing reads it
    f32 fNextTile;              // 0x04  when fElapsed passes it the next tile is shown and it moves
                                //       on by fTileSecs (it starts at fTileSecs)
    f32 fNextRedraw;            // 0x08  until a tile is due the screen is redrawn only when
                                //       fElapsed passes it, which moves it on 2 seconds
    f32 fTileSecs;              // 0x0C  seconds per tile: (4.83 * nNumPlayers + 3.1) / 8
    f32 fElapsed;               // 0x10  seconds since it was set up
    s32 nNumPlayers;            // 0x14  the number of players in game type 4, else 0
    u8  bRunning;               // 0x18  set up and running (UI_InitLoadingBar does nothing while set)
    u8  unk19[0x1C - 0x19];
    s32 nLastTile;              // 0x1C  the last tile shown (-1: none yet; up to 8)
    u64 uLastTime;              // 0x20  TI_sRead's clock when it was set up, then at the last step
    u64 uTime;                  // 0x28  TI_sRead's clock at this step
    struct LLPict* pPicture;    // 0x30  the loading picture, decoded from the 'load' object
                                //       (UI_DecodeLoadingPicture)
    u8  unk34[0x38 - 0x34];
} UILoadingScreen;
LAYOUT_ASSERT(UILoadingScreen, 0x38);

extern UILoadingScreen gUILoadingScreen;

// What UI_DrawLoadingScreenAndProgressBar is asked to do.
typedef enum UI_LoadScreen_state {
    UI_LOADSCREEN_STEP = 0,     // one step while the stream loads
    UI_LOADSCREEN_DONE = 1      // the stream has loaded: show the tiles still to come and stop
} UI_LoadScreen_state;

// uiProcessPolygon.c: the loading screen the stream manager shows while a list of files streams.
void UI_LoadLoadingBarTexture(void);
void UI_InitLoadingBar(void);
void UI_DrawLoadingScreenAndProgressBar(UI_LoadScreen_state state);
void UI_FreeLoadingPicture(void);

// A corner of a quad uiProcessPolygon.c UIPoly_UnpackVertex turns into draw arrays (uiArc.c builds
// them too).
typedef struct FEVertex {
    f32 fU;                     // 0x00  texture coordinates
    f32 fV;                     // 0x04
    f32 fX;                     // 0x08  position
    f32 fY;                     // 0x0C
    f32 fZ;                     // 0x10
    u8  auColour[4];            // 0x14  red, green, blue, alpha
} FEVertex;
LAYOUT_ASSERT(FEVertex, 0x18);

// A textured quad of the front end that uiProcessPolygon.c UIPoly_ProcessMessage takes messages
// for.
typedef struct FEQuad {
    s16 nEntry;                 // 0x00  } its UI file entry: entry nEntry of table nTable (-1:
    s16 nTable;                 // 0x02  } none, untextured); message 5 sets them
    s16 nColour;                // 0x04  its colour in the front end's colour table (-1: none)
    u8  unk6[0x8 - 0x6];
    s16 nFlags;                 // 0x08  bit 0: a texture keeps the corners' colours (UIPoly_Draw)
    s16 nBankOffset;            // 0x0A  passed to UI_LoadEntryPicture / UI_ReleaseEntryPicture,
                                //       which ignore it
    FEVertex aVtx[4];           // 0x0C  the corners (UIPoly_Draw draws them)
} FEQuad;

// A message argument of UIPoly_ProcessMessage: a number or a float, by message.
typedef union FEMsgArg {
    s32 n;
    f32 f;
} FEMsgArg;

void FE_InitGolferTextures(void);  // FEgolferanim.c (FE_Manager.c, uiProcessInterface.c call it)

// uiProcessPolygon.c: the quads' message handler (the studio's handler 0, uiProcessInterface.c
// UI_OpenInterface).
void UIPoly_ProcessMessage(FEQuad* pQuad, int nMsg, u32 bSplit, FEMsgArg* pArgs);

// Four floats each, set by uiProcessPolygon.c UIPoly_Draw: UIPoly_TintVertex tints a vertex colour to
// gpUIPolyColourMul * (colour + gpUIPolyColourAdd).
extern f32* gpUIPolyColourMul;
extern f32* gpUIPolyColourAdd;

// A value handed back to the UI as a hint a few frames later (gUIDelayedHint, 0xC bytes): front-end
// message 53 (GM_vMCfunction) and round command 84 (GM_vIG_MCfunction) set it, uiProcessInterface.c
// UI_DrawInterface counts the frames and sends it.
typedef struct UIDelayedHint {
    s32 nFrames;                // 0x0  -1: nothing waiting; the command sets 0, UI_DrawInterface
                                //      counts it up each frame; past 2 it sends nValue, back to -1
    s32 nValue;                 // 0x4  sent with hint 0x23 in the menus, 0x24 in a round
    u8  unk8[4];
} UIDelayedHint;
LAYOUT_ASSERT(UIDelayedHint, 0xC);

extern UIDelayedHint gUIDelayedHint;

// The state of one 'txf2' texture bank (gUITxf2BankState, one per bank of gFEtmBanks).
typedef struct UITxf2BankState {
    u8  bUnreadMarkedOnExit;    // 0x0  set (and bUnread cleared) at the menus' shutdown for the banks
                                //      gUITxf2BankMarkOnExit marks; cleared by FE_InitManager;
                                //      nothing reads it
    u8  bUnread;                // 0x1  only cleared (with bUnreadMarkedOnExit)
    u8  unk2[2];
    s32 nFreeBeforeMovie;       // 0x4  > 0: the bank's pixels are freed before a movie
                                //      (UI_FreeTxf2BankPixels); only ever cleared
} UITxf2BankState;
LAYOUT_ASSERT(UITxf2BankState, 0x8);

extern UITxf2BankState gUITxf2BankState[FETM_NUM_BANKS];
// One word per gUITxf2BankState entry: nonzero sets that entry's bUnreadMarkedOnExit (and clears its bUnread)
// when the front end is shut down in game type 3 (uiProcessInterface.c UI_CloseInterface).
extern u32 gUITxf2BankMarkOnExit[FETM_NUM_BANKS];

// The profile being worked on in the menus (gpFEProfile points to it; 0x11708 bytes, allocated
// and cleared by FE_InitManager).
typedef struct FEProfile {
    u8  bAwardReplay;           // 0x00000  the replay played is a trophy ball's
                                //          (GM_vShowAwardReplay); with game mode 10 the menus then
                                //          start in mode 27
    s8  nMenuScriptValue1;      // 0x00001  -1 when it is set up; only menu messages 267 and 268 read and set
                                //          it
    s8  nSlot;                  // 0x00002  the player slot whose profile it is
    s8  nCustomRoundSlot;       // 0x00003  the save slot whose custom round the menus edit
    s8  nCustomRound;           // 0x00004  that custom round (0..2; GM_vGetHolePar reads its holes)
    s8  nMenuScriptValue2;      // 0x00005  only set and read by menu messages (GM_vSetFEProfileN5)
    u8  unk6[0x10 - 0x6];
    SaveProfile profile;        // 0x00010  a working copy
    u8  unk10610[0x1061C - 0x10610];
    s32 nUnreadAwardReplay;     // 0x1061C  the award whose replay is shown (GM_vShowAwardReplay)
    s8  nNumAttributeLevelUps;  // 0x10620  how many aAttributeLevelUps pairs are in use; menu messages read
                                //          and clear it
    s8  aAttributeLevelUps[15][2]; // 0x10621  a pair per level-up (GM_vGetAttributeLevelUp)
    u8  bCopy;                  // 0x1063F  the working copy is the profile, not the slot's own
    u8  bEditingCopy;           // 0x10640  the logo editor works on logoCopy (GM_vCRAPCreatingLogo)
    u8  unk10641[3];
    // The day's sale items (FE_CrAP_UpdateSaleInfo, seeded from today's date), per gender and sale category
    // (-1 clothes, -2 accessories, -3 clubs and balls): a part picked at random, then up to five of
    // its assets as list entry and choice (-1: none; GM_vGetCrAPSaleItems, GM_vIsCrAPItemOnSale).
    s32 nDateSeed;              // 0x10644  the seed (today's date, packed)
    s16 aSalePart[2][3];        // 0x10648  the part on sale
    s16 aSaleEntry[2][3][5];    // 0x10654  its items' list entries
    s16 aSaleChoice[2][3][5];   // 0x10690  and choices
    u8  unk106CC[0x106D0 - 0x106CC];
    u64 uSquareHash;            // 0x106D0  the hash of "__LogoSquare" (the square logo's texture)
    u64 uRectHash;              // 0x106D8  the hash of "__LogoRect"
    LogoRecord logoCopy;        // 0x106E0  the logo being made, copied into the profile's logo
                                //          FE_LogoDesign_GetCurrentLogoNumber when kept (GM_vSaveLogo)
    u8  bAllGolfersPickable;    // 0x11702  every golfer counts as unlocked (GM_vSetAllGolfersPickable)
    u8  bGolferPicked;          // 0x11703  Play Now: player 0 keeps the golfer picked
                                //          (GM_vSetPlayerGolfer), not the created one
    s32 nEASBioError;           // 0x11704  the last EA Sports Bio error (GM_vEASBioGetLastError)
} FEProfile;
LAYOUT_ASSERT(FEProfile, 0x11708);

extern FEProfile* gpFEProfile;

// One golfer's bio in the 'BIO ' stream object, as the menus show it (FE_MessageTable.c
// GM_vFindGolferBio, GM_vGetBioTexts, GM_vGetBioLines).
typedef struct FEBio {
    s32  nId;                   // 0x000  the golfer it describes (GM_vFindGolferBio searches on it)
    char szName[0x20];          // 0x004
    char szNickname[0x10];      // 0x024
    s32  aHeightWeightBirthdate[6]; // 0x034  feet, inches, pounds, month, day, year
    char szHometown[0x1C];      // 0x04C
    s32  nMenuNumber;           // 0x068  handed to the menus (GM_vFindGolferBio)
    s32  nCourse;               // 0x06C  shown as the course's name (gCourseNames); -1: "N/A"
    char szStrength[0x28];      // 0x070  such as "Power / Forging Drivers"
    char szBiography[0x160];    // 0x098  up to five lines, split at '\n'
} FEBio;
LAYOUT_ASSERT(FEBio, 0x1F8);

extern s32 gStartUnlockedGolfers[16];  // the golfers unlocked from the start (GM_vIsGolferUnlockedByDefault)

#define FE_NUM_BIOS 29
extern FEBio* gpFEBios;           // a copy of the 'BIO ' stream object's data (FE_CharBios_LoadBIOfromStream)
void FE_CharBios_RegisterStreamClients(void);       // FE_Manager.c
void FE_CharBios_UnRegisterStreamClients(void);     // FE_Manager.c
void FE_Manager_RegisterStreamClients(void);        // FE_Manager.c

// The profile backups (FEState.pProfileBackups) can be moved out to ARAM (FE_MoveBackupsToARAM) and back
// (FE_RestoreBackupsFromARAM).
#define FE_BACKUP_SIZE 0x41820  // the four slots' backups (4 x 0x10600) and 0x20 more
extern u32 gFEBackupSize;       // their size
extern u32 gFEBackupAramAddr;   // their ARAM address while they are there (0: not there)

// ---- the golfers animated on menu screens (FEgolferanim.c) -----------------------------------

// A state of the golfer loader (gFEStreamStates): run by FE_StreamUpdateState.
typedef struct FEGolferState {
    void (*pfnEnter)(void);     // 0x00
    void (*pfnUpdate)(void);    // 0x04  every frame
    void (*pfnExit)(void);      // 0x08
    void (*pfnAbort)(void);     // 0x0C  FE_StreamInterruptState
    s32  nNext;                 // 0x10  the state that follows it
} FEGolferState;
LAYOUT_ASSERT(FEGolferState, 0x14);

#define FE_NUM_GOLFER_STATES 5  // state 0 is empty

// The golfer loader's state machine (gFEStreamStateMgr).
typedef struct FEGolferMachine {
    s32 nNext;                  // 0x0  the state after this one
    s32 nState;                 // 0x4  the running state (0: stopped)
    u8  bDone;                  // 0x8  the state is finished: go to nNext
    u8  bEnter;                 // 0x9  the state's pfnEnter is still to run
    u8  bAbort;                 // 0xA  set by FE_StreamInterruptState
    u8  bPaused;                // 0xB
} FEGolferMachine;
LAYOUT_ASSERT(FEGolferMachine, 0xC);

void FE_lite_vRegisterStreamClients(void);

// ---- the Create-A-Player database (FE_CrAPDB.c) ----------------------------------------------

// A created golfer is put together from CRAP_NUM_PARTS parts (headwear, shirts, shoes...), and
// each part offers a list of assets to choose from.
#define CRAP_NUM_PARTS 24

// A Create-A-Player asset (0x118 bytes): a hat, a shirt, a colour... The 'CR_A' stream object is
// the array of them all (FE_CrAP_LoadAssetsFromStream).
typedef struct CrAPAsset {
    s32  ID;                    // 0x000  part 18's assets pass it to FE_SetLastCrAPAsset (sApplySlider)
    char szName[0x28 - 0x4];    // 0x004  "White", "Bright Red", "... backwards" ...
    s16  nPart;                 // 0x028  the part it is a choice for
    s16  nCategory;             // 0x02A  its category: where the category's name ("Hats",
                                //        "Visors") starts in the 'CR_S' strings (FE_CrAP_GetStringFromTable)
    s16  sponsorID;             // 0x02C  its sponsor: an index into the brand names gCrAPSponsorNames
                                //        (FE_CrAP_GetPartSponsor)
    s16  itemSlot;              // 0x02E  its slot: the SaveProfile.aEquippedAssets entry that holds it when
                                //        worn (0..52; -1: none; FE_CrAP_EquipAsset)
    s32  retailPrice;           // 0x030  its price (FE_CrAP_GetPartRetailPrice)
    s32  salePrice;             // 0x034  its sale price (FE_CrAP_GetPartSalePrice)
    s32  nLevel;                // 0x038  its level (FE_CrAP_GetPartLevel): level 0 assets are owned from
                                //        the start
    s8   nAttrA;                // 0x03C  } the two attributes it raises (-1: none) and the tier
    s8   nTierA;                // 0x03D  } it raises each to
    s8   nAttrB;                // 0x03E  }
    s8   nTierB;                // 0x03F  }
    s8   nGender;               // 0x040  the gender it is for (2: either); offered when it is the
                                //        database's nGender or 2 (FE_CrAP_GetAssetGender,
                                //        FE_IsValidCurrentGender)
    s8   nLockKind;             // 0x041  } how it is unlocked and the number that goes with it
    s16  nLock;                 // 0x042  } (FE_CrAP_IsItemLocked)
    s16  color1;                // 0x044  } its three colour ids (FE_CrAP_GetPartColor1..3)
    s16  color2;                // 0x046  }
    s16  color3;                // 0x048  }
    s8   aPartValues[6];        // 0x04A  indexed by FE_CrAP_GetPartValue's last argument
    s8   aColorKind[6];         // 0x050  per colour: 0..2 take the skin option's colour of that
                                //        kind (FE_CrAP_GetPartColorRGBA); -1 and others use aColor
    u8   unk56[2];
    u8   aColor[6][4];          // 0x058  its colours, RGBA; assets of a category whose first
                                //        colour differs are different choices
                                //        (FE_CrAP_GetNumberUniqueGeometries)
    u64  aPart[4];              // 0x070  } the ids of four skin parts it sets (SkinPart_FindPart finds
    u64  aVariant[4];           // 0x090  } them) and the id of each one's variant (FE_CrAP_ApplyAssetParts)
    u64  aSet[4];               // 0x0B0  the ids of four skin sets; taking the asset off puts
                                //        them back to "Defaults" (FE_CrAP_RemoveAssetSets)
    u64  aSetVariant[4];        // 0x0D0  } putting it on gives each set the variant and option
    u64  aSetOption[4];         // 0x0F0  } with these ids (FE_CrAP_ApplyAssetSets)
    s16  nUnlockText;           // 0x110  the offset in 'CR_S' of its unlock text (-1: none;
                                //        FE_CrAP_GetUnlockMessageFrom)
    s16  animNameSymbolNdx;     // 0x112  } the offsets in 'CR_S' of the animation the menu golfer plays to
    s16  cameraNameSymbolNdx;   // 0x114  } show it off and of its camera shot (FE_CrAP_TurnOnAsset,
                                //        } sApplySlider)
    s16  animGroupID;           // 0x116  (swapped by CrAPAssetsByteSwap)
} CrAPAsset;
LAYOUT_ASSERT(CrAPAsset, 0x118);

// CrAPAsset.nLockKind: how an asset is unlocked.
enum {
    CRAP_LOCK_RTE_AWARD = 17    // by real-time event award nLock
};

// The Create-A-Player database (0x18 bytes, allocated by FE_CrAP_InitModule).
typedef struct CrAPDB {
    s32  nAssets;               // 0x00  how many assets pAssets holds
    s8   nGender;               // 0x04  the gender of the golfer being created, which picks the assets
                                //       offered (FE_IsValidCurrentGender); FE_CrAP_SetCurrentGender sets it
    u8   unk5[3];
    CrAPAsset* pAssets;         // 0x08  the 'CR_A' object's data: every asset
    char* pStrings;             // 0x0C  } the 'CR_S' object's data (the names the assets use)
    u32  uStringsSize;          // 0x10  } and its size
    u8   bTriggerAnims;         // 0x14  1 when allocated; FE_CrAP_SetTriggerAnims sets it
    u8   unk15[3];
} CrAPDB;
LAYOUT_ASSERT(CrAPDB, 0x18);

// A 0x2C-byte record of the Create-A-Player database's table gpCrAPSponsorshipItems (64 of them,
// FE_CrAP_InitModule); FE_CrAP_GetSponsorshipItemInfo copies one out.
typedef struct CrAPRecord {
    s16  nSponsor;              // 0x00  the sponsor (an index into gCrAPSponsorNames)
    u8   unk2[2];
    s32  nBonusCash;            // 0x04  the sponsorship's cash bonus
                                //       (GameModeDriverPGATour_GetSponsorshipBonusCash)
    char szItemName[0x2C - 0x8]; // 0x08  the worn asset's name (FE_CrAP_CollectSponsorshipItems)
} CrAPRecord;
LAYOUT_ASSERT(CrAPRecord, 0x2C);

extern CrAPDB* gpCrAPDB;
extern TStreamData* gpCrAPAssetsObject; // the 'CR_A' object (the assets), kept until freed
extern TStreamData* gpCrAPStringsObject; // the 'CR_S' object (their names)
extern s32 gNumCrAPSponsorshipItems; // how many records gpCrAPSponsorshipItems holds
                                     // (FE_CrAP_CollectSponsorshipItems)
// 64 records (FE_CrAP_GetSponsorshipItemInfo); freed by FE_CrAP_CloseModule
extern CrAPRecord* gpCrAPSponsorshipItems;
extern s32* gpCrAPFirstAssets;       // per part: the index of its first asset
// Per part, 24 entries: the categories FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex found
extern s32* gpCrAPUnreadSubcategories;
// 0x600 entries, rows 24 apart (FE_CrAP_ResetLastCategoryTables clears 64 from each row's start);
// FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex stores a part's choice count
extern s32* gpCrAPUnreadEntryCounts;
extern s32* gpCrAPUnreadSubcategoryCounts; // 24 entries (FE_CrAP_ResetLastCategoryTables sets them to -1)
extern SwapField gCrAPAssetSwapFields[20]; // an asset's byte-swap layout (CrAPAssetsByteSwap)
extern char gCrAPSponsorNames[16][32]; // the 16 sponsors' brand names ("adidas", "Callaway Golf"...;
                                     // FE_CrAP_GetSponsorName)
extern char gCrAPLogoSetNames[11][32]; // the skin sets a logo can go on ("ushirtlogof",
                                     // "uhatlogof", "uarmtattool"...; sTurnOnLogo)
extern s32 gCrAPReplacedAsset;       // } an asset to put on and one to take off when
extern s32 gCrAPLastAppliedAsset;    // } FE_CrAP_RestoreLastRemovedAsset runs (-1: none)
// Per part: the name of its "All ..." entry that lists every category ("All Headwear"), or ""
extern char gCrAPAllEntryNames[CRAP_NUM_PARTS][32];

// The asset nAsset takes its attributes from (itself, or for lock kind 28 the asset its nLock
// names)
int  sGetLinkedAssetID(int nAsset);
CrAPAsset* sGetLinkedAsset(CrAPAsset* pAsset);                 // the same, by asset
u8   FE_CrAP_GetTriggerAnims(void);                            // the database's bTriggerAnims
void FE_CrAP_RegisterStreamClients(void);
void FE_CrAP_UnRegisterStreamClients(void);
// Set the database's nGender (which assets are offered)
void FE_CrAP_SetCurrentGender(s8 n);
s8   FE_CrAP_GetAssetGender(int nAsset);                       // an asset's nGender
s8   FE_CrAP_GetCurrentGender(void);                           // the database's nGender
// The profile's aEquippedAssets[nSlot], an asset (-1 past slot 52)
int  FE_CrAP_GetEquippedAsset(s16 nSlot);
int  FE_CrAP_GetNumberOfSubcategoryIndicesForCategory(s16 nPart);
void FE_CrAP_RestoreLastRemovedAsset(void);
// Copy the name of a part's entry n (for 0 its "All ..." entry when it has one); 0 if there is none
u8   FE_CrAP_GetSubCategoryNameForCategoryAndSubcategoryIndex(s16 nPart, int n, char* pDst);
// How many different choices fit a part's entry b
int  FE_CrAP_GetNumberUniqueGeometries(s16 nPart, int b);
// Where an asset is listed: its part, the entry of its category, its place there.
void FE_CrAP_GetCategorySubcategoryAndEntryNumFromAssetID(int nAsset, s16* pnPart, s32* pnEntry,
                                                          s32* pnPlace);
u8   FE_IsValidCurrentGender(s8 n);                            // an asset of this gender is offered
// The asset in the first slot of aEquippedAssets whose asset is of the part (-1: none)
int  FE_CrAP_GetFirstEquippedIndexForCategory(s16 nPart);
u8   FE_CrAP_GetColorNameFromID(int nOffset, char* pDst);      // copy a 'CR_S' name ("" for "NONE")
// Count a part's assets offered for the current gender: locked, owned, new and all
void FE_CrAP_GetCategoryInfo(s16 nPart, s32* pLocked, s32* pOwned, s32* pNew, s32* pAll);
u8   FE_CrAP_IsAssetRemovable(int nAsset);
s16  FE_CrAP_GetCategoryFromAssetID(int nAsset);               // the part an asset is a choice for
int  FE_CrAP_GetLevelFromAssetID(int nAsset);                  // an asset's nLevel
// The asset may be picked: not locked when last checked, and its aAssetOwned bit is set
u8   FE_CrAP_IsAssetAvailableForUser(int nAsset);
// How many choices a part's entry b has
int  FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(s16 nPart, int b);
// A part's choice i: the asset's index
int  FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(s16 nPart, int b, int i);
// A part's choice i: the asset
CrAPAsset* FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(s16 nPart, int b, int i);
CrAPAsset* FE_CrAP_GetAssetFromAssetIndex(int nAsset);         // an asset by index
int  FE_CrAP_GetPartAttributeUpgrade1ByAssetID(int nAsset);    // } the two attributes it raises
int  FE_CrAP_GetPartAttributeUpgrade2ByAssetID(int nAsset);    // } (-1: none)
int  FE_CrAP_GetPartAttributeModifier1ByAssetID(int nAsset);   // } and the tier it raises each to
int  FE_CrAP_GetPartAttributeModifier2ByAssetID(int nAsset);   // }
s8   FE_CrAP_GetPartGMLockIDByAssetNum(int nAsset);            // } an asset's lock kind and number
s16  FE_CrAP_GetPartGMLockValByAssetNum(int nAsset);           // } (-1: no such asset)
s32  FE_CrAP_GetNumEntriesInCrAPDB(void);                      // how many assets there are
s32  FE_CrAP_GetPartLevelFromAssetIndex(int nAsset);           // an asset's nLevel (-1: no such asset)
u8   FE_CrAP_IsCrAPDBLoaded(void);                             // the Create-A-Player database is allocated
char* FE_CrAP_GetStringFromTable(int nCategory);               // a category's name
// The category of a part's entry n (-1: its "All ..." entry; 0x40: none)
int  FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(s16 nPart, int n);
u8   FE_CrAP_IsAssetEquipped(CrAPAsset* pAsset);
void FE_CrAP_TurnOffPart(s16 nPart, int b, int i);
// A part's choice i, by the part, its entry b and i.
char* FE_CrAP_GetPartName(s16 nPart, int b, int i);
s16  FE_CrAP_GetPartColor1(s16 nPart, int b, int i);
s16  FE_CrAP_GetPartColor2(s16 nPart, int b, int i);
s16  FE_CrAP_GetPartColor3(s16 nPart, int b, int i);
s16  FE_CrAP_GetPartSponsor(s16 nPart, int b, int i);
s32  FE_CrAP_GetPartRetailPrice(s16 nPart, int b, int i);
s32  FE_CrAP_GetPartSalePrice(s16 nPart, int b, int i);
s32  FE_CrAP_GetPartLevel(s16 nPart, int b, int i);
int  FE_CrAP_GetPartAttributeUpgrade1(s16 nPart, int b, int i);
int  FE_CrAP_GetPartAttributeModifier1(s16 nPart, int b, int i);
int  FE_CrAP_GetPartAttributeUpgrade2(s16 nPart, int b, int i);
int  FE_CrAP_GetPartAttributeModifier2(s16 nPart, int b, int i);
s8   FE_CrAP_GetPartGMLockID(s16 nPart, int b, int i);
s16  FE_CrAP_GetPartGMLockVal(s16 nPart, int b, int i);
int  FE_CrAP_GetPartValue(s16 nPart, int b, int i, int n);
// pColor: 4 bytes
void FE_CrAP_GetPartColorRGBA(s16 nPart, int b, int i, int n, u8* pColor);
void FE_CrAP_GetPartVariantName(s16 nPart, int b, int i, char* pName);
u8   FE_CrAP_IsItemEquipped(s16 nPart, int b, int i);
u8   FE_CrAP_GetUnlockMessageFrom(s16 nPart, int b, int i, char* pDst);
// Copy the name of an asset's category
void FE_CrAP_GetSubcategoryNameFromAssetID(int nAsset, char* pDst);
void FE_CrAP_GetAssetNameFromAssetID(int nAsset, char* pDst);  // copy an asset's name
// The asset's place in the list of the part's offered assets that fit its entry n
void FE_CrAP_GetEntryNumFromAssetIDCategorySubcategory(int nAsset, s16 nPart, int n, s32* pnPlace);
// The asset in the first slot of aEquippedAssets of the part that fits its entry n (-1: none)
int  FE_CrAP_GetFirstEquippedIndexForCategoryAndSubcategory(s16 nPart, int n);

void FE_MakeMoviePath(char* pName, char* pPath);        // "data/movies/<name>.NGC"
void FE_MakeCameoMoviePath(char* pName, char* pPath);   // "data/movies/cameos/<name>.NGC"
// A movie's skip test for LLVideo.c's LLVideo_PlayFile (whose arguments it ignores): any button.
u8   FE_IsMovieSkipPressed(struct Video* pVideo, int nArg);

// uiProcessPolygon.c: the texture bank loaded from FETextureMgr.c's 'txf2' copy
// (UI_LoadLoadingBarTexture), its slot and its first texture.
struct TexEntry* UI_GetTexBankFirstTexture(struct TexBank* pBank);   // a bank's first texture
extern int gUILoadingBarBankSlot;                // the bank's slot
extern struct TexBank*  gpUILoadingBarBank;
extern struct TexEntry* gpUILoadingBarTexture;
extern f32 gUILoadingBarTilePos[8][2];          // eight x, y points UI_InitLoadingBarTilePos sets,
                                                // UI_DrawLoadingBarTile reads
void FE_CrAP_TurnOnPart(s16 nPart, int b, int i);    // FE_CrAPDB.c
int  FE_CrAP_GetNumEquippedItemsWithSponsor(s16 n);  // FE_CrAPDB.c: the profile's assets whose sponsorID is n
s32  FE_CrAP_CollectSponsorshipItems(void);          // FE_CrAPDB.c: fill gpCrAPSponsorshipItems; how many
                                                     // records
// FE_CrAPDB.c: copy record n out
void FE_CrAP_GetSponsorshipItemInfo(int n, s16* pN0, s32* pN4, char* pDst);
void FE_CrAP_GetSponsorName(s16 n, char* pDst);      // FE_CrAPDB.c: name n of gCrAPSponsorNames
// FE_CrAPDB.c: the names of the first three assets offered for the current gender with lock kind
// nKind and number nLock; how many there are, up to 3.
s32  FE_CrAP_GetFirstThreeItemsWithLockModeAndVal(s32 nKind, s32 nLock, char* szFirst, char* szSecond,
                                                  char* szThird);
// FE_CrAPDB.c: send message nMsg with its values to the front end (the EA Sports Bio screens).
void FE_SendHintInt(int nMsg, s32 nA);
void FE_SendHintIntString(int nMsg, s32 nA, char* szB);
void FE_SendHintIntStringInt(int nMsg, s32 nA, char* szB, s32 nC);
int  FE_SendHintString(char* sz, int nMsg);
void FE_SendHint7Args(int nMsg, s32 nA, s32 nB, s32 nC, s32 nD, s32 nE, s32 nF, f32 fG);
void FE_SendHint10Args(int nMsg, s32 nA, s32 nB, s32 nC, s32 nD, s32 nE, s32 nF, s32 nG, s32 nH, s32 nI,
                 s32 nJ);
void FE_CrAP_InitModule(void);
void FE_CrAP_CloseModule(void);
void FE_CrAP_SetTriggerAnims(u8 b);
s32  FE_CrAP_GetNumItemsWithLockModeAndLockVal(s32 nKind, s32 nLock);
s32  FE_CrAP_GetNextUnlockVal(s32 nKind, s32 nAfter);
void FE_CrAP_UnequipSlot(s16 nSlot);
SaveProfile* FE_GetCurrentProfile(void);         // the profile being worked on
u8   FE_CrAP_IsItemLocked(s32 nAsset, SaveProfile* pProfile);  // the asset is locked (FE_Manager.c)
int  FE_DateToInt(int nMonth, int nDay, int nYear);  // nDay * 1000000 + nMonth * 10000 + nYear
int  FE_GetCurrUserID(void);                 // its player slot
u8   FE_movieIsQueueEmpty(void);
int  FE_GetSaleIDFromSaleCategory(int n);                // -1, -2, -3 to 0, 1, 2; anything else to 0
void FE_CrAP_SetupLockedAssets(SaveProfile* pProfile);    // note which assets are locked (aAssetLocked)
void FE_CrAP_UpdateUserAttributeMods(SaveProfile* pProfile);
void FE_CrAP_RandomizeCategoryWithUndesirableTest(s16 nPart, int nChance);
void FE_CrAP_RandomizeFace(SaveProfile* pProfile);
void FE_CrAP_RandomizeAll(SaveProfile* pProfile);
// A random b and choice of part nPart; returns the choice
// (FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem)
int  FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(SaveProfile* pProfile, s16 nPart, int nChance);
int  FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem(SaveProfile* pProfile, s16 nPart, int b, int nChance);
u8   FE_bIsLicensedGolfer(int n);                // 16 of golfers 0..28: ball type 0 (Session_SetupProfiles)
void FE_SetupSaleInfo(void);                 // pick the day's random assets (FE_CrAP_UpdateSaleInfo)
FEMovie* FE_movieGetFreeEntry(void);             // the next free place in the movie queue
void FE_BackupAllProfiles(void);
void FE_BackupProfileClaimRow(int nSlot);
void FE_BackupProfile(int nSlot);
void FE_SwapBackupRows(int a, int b);         // swap backup rows a and b (pProfileBackups)
GolferRecord* FE_spGetGolfer(int nGolfer); // a golfer's record (created golfers: the profile's)
void FE_IntToDate(int nDate, int* pMonth, int* pDay, int* pYear);  // unpack FE_DateToInt's number
void FE_vExitUI(void);
void FE_vOpenONCE(void);
void FE_movieFade(void);
void FE_PlayPGATourMovie(void);
void FE_PlayRTEMovie(void);
void FE_PlayLadderMovie(void);
void FE_PlayIntroMovies(void);
void FE_PlayTrophyBallHighlight(Replay* pReplay);
void FE_vInitModule(void);
void FE_vCloseModule(void);
void FE_CrAP_EquipDefaults(void);
void Gaud_StopMusic(void);                 // FE_Manager.c calls it after queueing a movie

// ---- the menus' message table (FE_MessageTable.c) --------------------------------------------

void FE_InitGameMessages(void);                 // fill the table
void MC_SetCurrentFileType(int n);      // sets gMCCurrentFileType
extern s32 gMCCurrentFileType;          // set by MC_SetCurrentFileType: the gMCFileTypeOps set (memcard.h)
                                        // the menus' memory-card messages use

// ---- the golfers animated on menu screens (FEgolferanim.c) ------------------------------------

void FE_setupStreaming(int nGolfer, int nOtherA, int nOtherB);   // show golfer nGolfer
void FE_StreamStopAllStreaming(void);
u8   FE_PauseFECharStreaming(u8 bPaused);   // pause the golfer loader (or not); the old setting
int  FE_StreamGetCurrentState(void);
void FE_vClearGolferCache(void);
void FE_ResetCrAPZoom(void);
void FE_SetCrapRotation(u8 bTarget, f32 fAngle);
void FE_SetCrAPCameraIdleState(int nState);
int  FE_HasGolferCharacter(void);
int  FE_IsGolferReady(void);
// 1: the animation was started
u8   FE_vTriggerCrAPAnimAndCamera(char* szAnim, char* szShot, u8 bBlend);
char* FE_GetCurrentAnimName(void);
void FE_SetCrapClub(int nClub);
void FE_SetTempCrapClub(int nClub);
void FE_QueueCrAPAnim(char* szAnim, char* szShot, s8 bFade, u8 bWaitForEnd);
void FE_SetAnimRepeatCount(int nCount);
void FE_RestartCrAPAnim(void);
void FE_SetCrapRenderState(int nState);
void FE_SetTempCrapRenderState(int nState);
u8   FE_SetDelayTextureSwap(u8 bDelay, f32 fTime);
void FE_QueueBallChange(char* szTex);
int  FE_GetCrapRenderState(void);
void FE_RestartClubIdleAnim(void);
void FE_SetNewTexturesFlag(u8 bNew);
u8   FE_GetClubStatesAllowed(void);
u8   FE_IsTextureSwapDue(void);
void FE_SetClubStatesAllowed(u8 bAllowed);
void FE_SetLastCrAPAsset(int nAsset);
int  FE_GetLastCrAPAsset(void);
void FE_SetLastCrAPCategory(int nPart);
int  FE_GetLastCrAPCategory(void);
void FE_ResetCrAPGolferFromPreview(void);
void FE_CharMgrClose(void);
void FE_StreamInterruptState(void);
void FE_StreamSetNextState(int nNext);
void FE_StreamWaitForState(int nState);
void FE_StreamUpdateState(void);
void FE_SetupCamera(void);
void FE_vUpdateGolferAll(void);
void FE_vRenderGolferAllPhase1(void);
void FE_vRenderGolferAllPhase2(void);
void FE_vInitFECharModule(void);
void FE_vExecuteClearGolferCache(void);
void FE_vFreeUnusedCharacters(void);
void FE_SetProfileLeftHanded(int nProfile, int bLeftHanded);
void FE_OnGolferHiddenChanged(void);
void FE_SetOffscreenBufferRender(u8 bOn);
void FE_SetTextureSwapState(int nState);
u8   FE_IsTextureSwapDone(void);
u8   FE_GetDelayTextureSwap(void);
void FE_SetTextureSwapDue(u8 bDue);
u8   FE_IsGolferRenderAllowed(void);
// Code800B9944.c: the ball the Create-A-Player menu golfer holds.
void FE_CrAPBall_RegisterStreamClients(void);     // its 'TEO ' models and 'BALF' logo bank
void FE_CrAPBall_UnRegisterStreamClients(void);
void FE_CrAPBall_Init(void);
void FE_CrAPBall_Free(void);
void FE_CrAPBall_MakeObjects(void);
void FE_CrAPBall_SetLogo(char* szBall);           // the logo on it (NULL: none)
void FE_CrAPBall_Render(u8 bTarget);              // the ball in the menu golfer's hand

// ---- the logo editor (FE_LogoDesign.c) -------------------------------------------------------

// A logo (LogoRecord, game/save.h) is 8-bit colour indexes into a 256-colour palette.

// The logo being edited (12 bytes, allocated by FE_LogoDesign_InitModule).
typedef struct LogoEdit {
    s32 nLogo;                  // 0x0  the user logo edited (0..4): SkinChoices.aLogo[nLogo]
                                //      (FE_LogoDesign_GetCurrentLogo)
    s32 nShape;                 // 0x4  LOGO_SQUARE or LOGO_RECT
    u8  bDirty;                 // 0x8  changed since it was last copied into its texture
} LogoEdit;
LAYOUT_ASSERT(LogoEdit, 0xC);

extern LogoEdit* gpLogoEdit;
extern s16* gpLogoClut;               // the palette: 256 colours, 1-bit alpha (the sign bit)
                                        // and 5-5-5 RGB
extern u8 gbLogoClutLoaded;                 // the palette has been copied from "__LogoSquare"

void FE_LogoDesign_SetCurrentLogoNumber(s32 n);           // pick the logo to edit (LogoEdit.nLogo)
s32  FE_LogoDesign_GetCurrentLogoNumber(void);            // which logo is edited
void FE_LogoDesign_SetCurrentLogoMode(s32 nShape);        // set its shape
// A palette colour, 0-255 each
void FE_LogoDesign_GetClutEntry(int nColor, u32* pR, u32* pG, u32* pB, u32* pA);
void FE_LogoDesign_RefreshLogo(void);                     // mark the logo changed
void FE_LogoDesign_SetLogoToPremadeTexture(char* pName);  // load the logo from a texture
void FE_LogoDesign_SetPixel(int nX, int nY, int nColor);  // set a pixel
LogoRecord* FE_LogoDesign_GetCurrentLogo(void);           // the logo being edited
s16* FE_LogoDesign_GetClut(void);                         // the palette
// A pixel's colour index, and its colour as FE_LogoDesign_GetClutEntry gives it
int  FE_LogoDesign_GetPixelColor(int nX, int nY, u32* pR, u32* pG, u32* pB, u32* pA);
// Copy pixels: bToTexture 0 from a texture into the logo, 1 from the logo into one.
void FE_LogoDesign_CopyLogoTexturePixels(u8* pDst, u8* pSrc, int bToTexture, int nWidth, int nHeight);
// The logo's pixels as a texture (in gLogoTexturePixels).
u8*  FE_LogoDesign_GetLogoAsTexture(u8* pLogo, int nWidth, int nHeight);
void FE_LogoDesign_OpenOnce(void);
void FE_LogoDesign_CloseOnce(void);
void FE_LogoDesign_InitModule(void);
void FE_LogoDesign_CloseModule(void);
void FE_LogoDesign_UploadCustomLogo(void);

extern u8 gLogoTexturePixels[64 * 64];  // a logo's pixels laid out as a texture
                                        // (FE_LogoDesign_GetLogoAsTexture); 64 x 64 or 128 x 32

// ---- the career calendar's day-details popups (FE_CalendarPopups.c) ---------------------------

// Rows 3 to 8 of the popup CareerCalendar.nPopupType names (CALENDAR_POPUP_*, game.h), for the
// calendar drivers' row functions (FE_Calendar.c).
void PGATourPopup_GetRow_EventInProgress(int nRow, char* szTitle, char* szText);
void PGATourPopup_GetRow_EventResults(int nRow, char* szTitle, char* szText);
void PGATourPopup_GetRow_EventUpcoming(int nRow, char* szTitle, char* szText);
void PGATourPopup_GetRow_EventNextEvent(int nRow, char* szTitle, char* szText);
void RealtimePopup_GetRow_TodaysEvent(int nRow, char* szTitle, char* szText);
void RealtimePopup_GetRow_EventResults(int nRow, char* szTitle, char* szText);
void RealtimePopup_GetRow_EventUpcoming(int nRow, char* szTitle, char* szText);
// Menu handlers for front-end messages 536 (the next real-time event) and 544 (the console clock's
// date), and for message 696's real-time event awards.
void FE_GetNextRealtimeEventInfo(MsgArg* pArgs, MsgArg* pResult);
void FE_GetDateTimeIfClockEarly(MsgArg* pArgs, MsgArg* pResult);
void TrophyRoom_GetRTEAwardStatus(MsgArg* pArgs, MsgArg* pResult);

// ---- the UI's polygon element, loading screen and start-up movies (uiProcessPolygon.c) -------

extern u8 gbUIFirstMenuDraw;       // UI_ClearFirstMenuDraw clears it; the front end's shutdown in game type 3
                                // sets it (uiProcessInterface.c UI_CloseInterface)
void UI_FreeAllEntryPictures(void);
void UI_ClearFirstMenuDraw(void);
void UI_PlayStartUpMovies(void);
void UIPoly_UnpackVertex(FEVertex* pVtx, f32* pPos, f32* pUV, f32* pColour, f32* pScale, f32* pAdd);
void UI_LoadEntryPicture(s16 nTable, s16 nEntry, s16 nA, int nUnused0, int nUnused1);
void UI_ReleaseEntryPicture(s16 nTable, s16 nEntry, s16 nA, int nUnused0, int nUnused1);
void UI_InitLoadingBarTilePos(void);
void UI_FreeLoadingBarTexture(void);
void UI_ShowLoadingScreen(void);
void UI_ShowDemoLoadingScreen(void);
void UI_OnFrontEndStart(void);
void UI_FreeTxf2BankPixels(void);
void UI_RestoreAfterMovie(void);
f32  UI_GetDrawDepth(void);
void UI_GetPictureUVScale(f32* pOut, struct LLPict* pPict);

// CalendarScreen.c
void Calendar_FillCell(MsgArg* pArgs, MsgArg* pResult);
void Calendar_GetLine(MsgArg* pArgs, MsgArg* pResult);
void Calendar_GetBottomLine(MsgArg* pArgs, MsgArg* pResult);
void Calendar_GetMonthShown(MsgArg* pArgs, MsgArg* pResult);
void Calendar_PrevMonth(MsgArg* pArgs, MsgArg* pResult);
void Calendar_NextMonth(MsgArg* pArgs, MsgArg* pResult);
void Calendar_GetTodayCell(MsgArg* pArgs, MsgArg* pResult);
void Calendar_SetDriver(MsgArg* pArgs, MsgArg* pResult);
void Calendar_SelectCell(MsgArg* pArgs, MsgArg* pResult);
void Calendar_GetPopupRow(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEMessage511_Empty(MsgArg* pArgs, MsgArg* pResult);
void Calendar_Play(MsgArg* pArgs, MsgArg* pResult);
void Calendar_IsSimulationNecessary(MsgArg* pArgs, MsgArg* pResult);
void Calendar_GetRTEDescription(MsgArg* pArgs, MsgArg* pResult);
void FE_Sqrt(MsgArg* pArgs, MsgArg* pResult);
void Calendar_IsSherwoodTargetEntered(MsgArg* pArgs, MsgArg* pResult);
void Calendar_SetPlayNowFlag(MsgArg* pArgs, MsgArg* pResult);
void Calendar_GetPlayNowFlag(MsgArg* pArgs, MsgArg* pResult);

// FE_CrAPMessages.c
void GM_vGetNumCrAPItems(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPItemValue(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPItemColor(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEMessage404_Empty(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEMessage405_Empty(MsgArg* pArgs, MsgArg* pResult);
void GM_vSetCRAPSlider(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCRAPItem(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEMessage408_Empty(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCRAPSlider(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetNumCrAPGeometries(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEMessage411_Return0(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPItemInfo(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPItemAttributes(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPItemPriceAndLock(MsgArg* pArgs, MsgArg* pResult);
void GM_vCRAPTryOnItem(MsgArg* pArgs, MsgArg* pResult);
void GM_vPreviewItem(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetNumCrAPSubcategories(MsgArg* pArgs, MsgArg* pResult);
void GM_vSetCrAPGolferInfo(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPGolferInfo(MsgArg* pArgs, MsgArg* pResult);
void GM_vSetUseProfileCopy(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsCrAPItemLocked(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsCrAPItemOwned(MsgArg* pArgs, MsgArg* pResult);
void GM_vPurchaseCrAPItem(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsCrAPCategoryWorn(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsCrAPItemEquipped(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPSaleItems(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPSaleSubcategories(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsCrAPItemOnSale(MsgArg* pArgs, MsgArg* pResult);
void GM_vSelectLogo(MsgArg* pArgs, MsgArg* pResult);
void GM_vSetLogoEditorShape(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetLogoPaletteColor(MsgArg* pArgs, MsgArg* pResult);
void GM_vLoadLogoFromTexture(MsgArg* pArgs, MsgArg* pResult);
void GM_vMarkLogoChanged(MsgArg* pArgs, MsgArg* pResult);
void GM_vSetLogoPixel(MsgArg* pArgs, MsgArg* pResult);
void GM_vCheckCrAPUnlocks(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsCrAPItemNew(MsgArg* pArgs, MsgArg* pResult);
void GM_vMarkNewCrAPItem(MsgArg* pArgs, MsgArg* pResult);
void GM_vClearMarkedNewCrAPItems(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsAnyPadHoldingA(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetDPadHeld(MsgArg* pArgs, MsgArg* pResult);
void GM_vSetProfileFlag(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetProfileFlag(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetNewCrAPItemsText(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetTodaysDate(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetRandom1To99(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetLogoName(MsgArg* pArgs, MsgArg* pResult);
void GM_vSetLogoName(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsProfileLogoMade(MsgArg* pArgs, MsgArg* pResult);
void GM_vSaveLogo(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetGolferAttributeTier(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPSubcategoryName(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPColorName(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPItemUnlockText(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEMessage534_Empty(MsgArg* pArgs, MsgArg* pResult);
void GM_vSetCrAPCameraIdleState(MsgArg* pArgs, MsgArg* pResult);
void GM_vHasMenuGolfer(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsMenuGolferReady(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsGolferLoaderIdle(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEMessage539_Empty(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetUseProfileCopy(MsgArg* pArgs, MsgArg* pResult);
void GM_vCRAPCreatingLogo(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetLogoPaletteEntry(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetLogoPixel(MsgArg* pArgs, MsgArg* pResult);
void GM_vSetLogoShape(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetLogoShape(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEMessage609_Empty(MsgArg* pArgs, MsgArg* pResult);
void GM_vSetCrAPTriggerAnims(MsgArg* pArgs, MsgArg* pResult);
void GM_vRestartCrAPAnim(MsgArg* pArgs, MsgArg* pResult);
void GM_vSetCrAPRenderStateForSubcategory(MsgArg* pArgs, MsgArg* pResult);
void GM_vSetCrAPClub(MsgArg* pArgs, MsgArg* pResult);
void GM_vClearGolferCache(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEMessage598_Empty(MsgArg* pArgs, MsgArg* pResult);
void GM_vRandomizeCrAPGolfer(MsgArg* pArgs, MsgArg* pResult);
void GM_vRandomizeCrAPOutfit(MsgArg* pArgs, MsgArg* pResult);
void GM_vRandomizeCrAPGolferInIdleShot(MsgArg* pArgs, MsgArg* pResult);
void GM_vRandomizeCrAPLookInFaceShot(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEMessage566_Empty(MsgArg* pArgs, MsgArg* pResult);
void GM_vSellCrAPItem(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPCategoryCounts(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetNumCrAPSaleItemsOwned(MsgArg* pArgs, MsgArg* pResult);
void GM_vRandomizeCrAPBody(MsgArg* pArgs, MsgArg* pResult);
void GM_vClearQueuedCrAPAnim(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetEquippedCrAPItemInSubcategory(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsCrAPAnimInGolferLib(MsgArg* pArgs, MsgArg* pResult);
void GM_vGetCrAPItemSlot(MsgArg* pArgs, MsgArg* pResult);
void GM_vRestoreAfterPreview(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEMessage741_Empty(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsLeapYear(MsgArg* pArgs, MsgArg* pResult);
void GM_vIsCrAPItemRemovable(MsgArg* pArgs, MsgArg* pResult);

// FE_PGATourMessages.c
void PGALeaderboard_GetRow(MsgArg* pArgs, MsgArg* pResult);
void PGALeaderboard_GetNumRows(MsgArg* pArgs, MsgArg* pResult);
void PGASchedule_GetRow(MsgArg* pArgs, MsgArg* pResult);
void PGASchedule_Build(MsgArg* pArgs, MsgArg* pResult);
void PGATourMsg_GetLastEventLine(MsgArg* pArgs, MsgArg* pResult);
void PGATourMsg_IsSeasonOver(MsgArg* pArgs, MsgArg* pResult);
void PGASeasonWrapUp_GetLine(MsgArg* pArgs, MsgArg* pResult);
void PGADriver_ShowCalendar_AdvanceSeason(void);
void PGATourMsg_GetTestText(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEMessage560_Return25(MsgArg* pArgs, MsgArg* pResult);
void PGASponsor_SignNext(MsgArg* pArgs, MsgArg* pResult);
void PGASponsor_GetItemBonus(MsgArg* pArgs, MsgArg* pResult);
void PGASponsor_PickStartingSponsor(MsgArg* pArgs, MsgArg* pResult);
void PGASponsor_CollectItems(MsgArg* pArgs, MsgArg* pResult);
void PGASponsor_GetItem(MsgArg* pArgs, MsgArg* pResult);
void PGASponsor_GetName(MsgArg* pArgs, MsgArg* pResult);
void TrophyRoom_GetTourWinStatus(MsgArg* pArgs, MsgArg* pResult);
void TrophyRoom_GetPlayerOfMonthStatus(MsgArg* pArgs, MsgArg* pResult);
void PGATourWins_GetDetails(MsgArg* pArgs, MsgArg* pResult);
void PGATourMsg_CheckAdvanceTournament(MsgArg* pArgs, MsgArg* pResult);
void PGATourMsg_SetStatsDirty(MsgArg* pArgs, MsgArg* pResult);
void PGATourMsg_SetScoresDirty(MsgArg* pArgs, MsgArg* pResult);
void PGATourMsg_DidUserQuit(MsgArg* pArgs, MsgArg* pResult);
void PGASponsor_GetSlot(MsgArg* pArgs, MsgArg* pResult);
void PGASponsor_GetTotalItemBonus(MsgArg* pArgs, MsgArg* pResult);

// GameMode22.c
void TrophyRoom_GetTourTrophy(MsgArg* pArgs, MsgArg* pResult);
void TrophyRoom_GetTourTrophyText(MsgArg* pArgs, MsgArg* pResult);
void TrophyRoom_CountEventsInMonth(MsgArg* pArgs, MsgArg* pResult);
void TrophyRoom_GetPlaceholderText(MsgArg* pArgs, MsgArg* pResult);
void TrophyRoom_GetIndexMod4(MsgArg* pArgs, MsgArg* pResult);
void TrophyRoom_GetMedalDate(MsgArg* pArgs, MsgArg* pResult);
void TrophyRoom_GetLadderAward(MsgArg* pArgs, MsgArg* pResult);
void TrophyRoom_GetLadderEventCourse(MsgArg* pArgs, MsgArg* pResult);
void TrophyRoom_GetRTEAwardIcon(MsgArg* pArgs, MsgArg* pResult);
void TrophyRoom_GetAwardEarnedText(MsgArg* pArgs, MsgArg* pResult);

// GameMode4Menu.c
void LadderMenu_SetNodePos(MsgArg* pArgs, MsgArg* pResult);
void LadderMenu_GetNodePos(MsgArg* pArgs, MsgArg* pResult);
void LadderMenu_GetEventText(MsgArg* pArgs, MsgArg* pResult);
void LadderMenu_MoveCursor(MsgArg* pArgs, MsgArg* pResult);
void LadderMenu_GetNodeEventN0(MsgArg* pArgs, MsgArg* pResult);
void LadderMenu_GetFirstAndCursorNodePos(MsgArg* pArgs, MsgArg* pResult);
void LadderMenu_StartEvent(MsgArg* pArgs, MsgArg* pResult);
void LadderMenu_GetAngleBetween(MsgArg* pArgs, MsgArg* pResult);
void LadderMenu_GetNodeState(MsgArg* pArgs, MsgArg* pResult);
void LadderMenu_GetEventName(MsgArg* pArgs, MsgArg* pResult);

// fe_stats.c
void UIStatsRankings_GetRow(MsgArg* pArgs, MsgArg* pResult);
void UIStatsRankings_GetProfileName(MsgArg* pArgs, MsgArg* pResult);
void UIStatsRankings_SetActiveStat(MsgArg* pArgs, MsgArg* pResult);
void UIStatsRankings_GetIndStatsRow(MsgArg* pArgs, MsgArg* pResult);
void UIStatsRankings_GetIndStatsNumRows(MsgArg* pArgs, MsgArg* pResult);
void UIStatsRankings_GetNumRows(MsgArg* pArgs, MsgArg* pResult);

#endif
