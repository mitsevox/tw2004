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

// The movies the menus can queue.
typedef enum FE_eMovieType {
    FE_MOVIE_CREDITS = 1,       // "credits"
    FE_MOVIE_EMPTY_2 = 2,       // plays nothing: the menus only fade to black and come back
    FE_MOVIE_BIO = 3,           // a golfer's, "bios/bio<nn>"
    FE_MOVIE_EMPTY_4 = 4        // plays nothing; no code queues it
} FE_eMovieType;

// A movie waiting to be played (0x108 bytes).
typedef struct FE_MovieInfoEntry {
    s32 nType;                  // 0x000  FE_eMovieType
    u8  unk4[0x104 - 0x4];
    s32 nBio;                   // 0x104  FE_MOVIE_BIO: which one, from 0 ("bio01"); nothing writes
                                //        it (GM_vQueueMovie): always bio01
} FE_MovieInfoEntry;
LAYOUT_ASSERT(FE_MovieInfoEntry, 0x108);

#define FE_NUM_MOVIES    6      // the length of the movie queue

// What FEState.nMode can be besides a game mode.
#define FE_MODE_AWARD_REPLAY      27    // a trophy ball's replay
#define FE_MODE_LESSONS_TOUR_CARD 28    // the lessons, for a player who has a TOUR card

// The front end's state (gFEState, 0x660 bytes).
typedef struct FEState {
    u8  aLoaded[NUM_PLAYER_SLOTS]; // 0x000  per player slot: a profile is loaded (its name is shown)
    u8  aCPU[NUM_PLAYER_SLOTS]; // 0x005  per player slot: a CPU player (FE_vExitUI gives it
                                //        PLR_CONTROLLER_AI_e and no profile)
    s8  aBackup[NUM_PLAYER_SLOTS]; // 0x00A  per player slot: its row in pProfileBackups (-1: none)
    u8  bFirstTime;             // 0x00F  the menus' first start: the intro movie plays and the
                                //        front end loads without the loading screen; set by
                                //        FE_vOpenONCE and front-end message 150
    u8  bMenuScriptFlag;        // 0x010  only menu messages 333 and 334 read and set it; set by
                                //        FE_vOpenONCE
    u8  bDemoStarting;          // 0x011  the menus start the demo (GM_vStartDemo); cleared as a
                                //        game starts (FE_vExitUI)
    u8  unk12[2];
    s32 nMode;                  // 0x014  the game mode the menus start in, kept by FE_vExitUI
                                //        as they start a game, or FE_MODE_*
    u8  bTourCardWithheld;      // 0x018  while clear a profile stored without a TOUR card gets
                                //        level 1 (GM_vStoreProfileInSlot); set by FE_vOpenONCE,
                                //        cleared by the "THEKITCHENSINK" cheat code
    u8  unk19[3];
    s32 nMCRewardMoney;         // 0x01C  the memory card's reward money (GM_vSetMCRewardMoney); a
                                //        new profile gets it on top of SAVE_START_CASH
    s32 nMovieNext;             // 0x020  } the movie queue: the next to play, and where the next
    s32 nMovieFree;             // 0x024  } one is added (equal when it is empty)
    FE_MovieInfoEntry aMovies[FE_NUM_MOVIES]; // 0x028
    SaveProfile* pProfileBackups; // 0x658  backup copies of the profiles; moved to ARAM and freed
                                //        by FE_MoveBackupsToARAM
    u8  unk65C[0x660 - 0x65C];
} FEState;
LAYOUT_ASSERT(FEState, 0x660);

extern FEState gFEState;

// GM_vIsGolferUnlocked and GM_vIsGolferUnlockedByDefault set it to 0.2 for a locked golfer, else 0
// (also for one that is not available).
extern f32 gFEUnreadLockedGolferShade;

// The UI's controller input and fade state (gUIState, 0x4C bytes).
typedef struct UIState {
    u8  bFadeToBlack;           // 0x00  the exit fade to black runs (set when start-up, the menus or
                                //       a round is left; UI_ExitFade draws it, UI_OpenInterface
                                //       clears it)
    u8  aPadsPluggedIn[4];      // 0x01  per controller: plugged in (UI_ReadControllers); read by a
                                //       menu message (GM_vIsControllerPluggedIn: 1 for index 9)
    u8  unk5[3];
    u32 aLastButtons[4];        // 0x08  per controller: what UI_ReadControllers read last frame,
                                //       cleared after 9 frames without a change (so a held
                                //       direction counts as pressed again)
    u32 aHeldFrames[4];         // 0x18  per controller: frames without a change in aLastButtons,
                                //       restarted after 9; cleared by UI_vInitModule
    u8  aUnreadPadsPluggedIn[4];    // 0x28  per controller: aPadsPluggedIn, copied at the end of each
                                //       UI_ReadControllers
    u8  aPadsAssigned[4];       // 0x2C  per controller: given to a player (GM_vSetPlayerController;
                                //       GM_vIsControllerAssigned reads it)
    u8  aPadsEnabled[4];        // 0x30  per controller: its buttons reach the UI
                                //       (UI_SetControllerEnabled; UI_vInitModule enables all four)
    s32 nUnreadFramesNoPad;     // 0x34  frames with no controller plugged in (UI_ReadControllers)
    s32 nNumPluggedIn;          // 0x38  controllers plugged in, counted every frame
                                //       (UI_ReadControllers; GM_vGetNumControllersPluggedIn)
    s32 nPictureTable;          // 0x3C  the UI file table holding the picture entries
                                //       (UI_ResolveFileEntries)
    u8  bButtonsBlocked;        // 0x40  no button reaches the UI: a two-player mode (7 or 26) in
                                //       the menus has too few controllers (UI_ReadControllers)
    u8  unk41[0x44 - 0x41];
    f32 fFade;                  // 0x44  how black the screen is, 0 to 1: the exit fade (UI_ExitFade)
                                //       and the one before a movie (FE_movieFade);
                                //       UI_OpenInterface clears it
    u8  bUnread;                // 0x48  cleared by UI_vInitModule; nothing else uses it
    u8  bHideMenuGolfer;        // 0x49  set with bButtonsBlocked: the menu golfer is not drawn
                                //       (FEgolferanim.c FE_IsGolferRenderAllowed)
    u8  unk4A[0x4C - 0x4A];
} UIState;
LAYOUT_ASSERT(UIState, 0x4C);

extern UIState gUIState;

#define UILOADINGBAR_NUM_TILES 8

// The loading screen and its progress bar (uiProcessPolygon.c).
typedef struct UILoadingScreen {
    s32 nUnread;                // 0x00  only ever 0
    f32 fNextTile;              // 0x04  when fElapsed passes it the next tile is shown and it moves
                                //       on by fTileSecs (it starts at fTileSecs)
    f32 fNextRedraw;            // 0x08  until a tile is due the screen is redrawn only when
                                //       fElapsed passes it, which moves it on 2 seconds
    f32 fTileSecs;              // 0x0C  seconds per tile
    f32 fElapsed;               // 0x10  seconds since it was set up
    s32 nNumPlayers;            // 0x14  the players when it is for the set-up of a round, else 0
    u8  bRunning;               // 0x18  set up and running (UI_InitLoadingBar does nothing while set)
    u8  unk19[0x1C - 0x19];
    s32 nLastTile;              // 0x1C  the last tile shown, -1 for none yet; it can go past the last
                                //       of the tiles, which are then all shown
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

// A corner of a polygon or of an arc's segment.
typedef struct FEVertex {
    f32 fU;                     // 0x00  texture coordinates
    f32 fV;                     // 0x04
    f32 fX;                     // 0x08  position
    f32 fY;                     // 0x0C
    f32 fZ;                     // 0x10
    u8  vColor[4];              // 0x14  red, green, blue, alpha
} FEVertex;
LAYOUT_ASSERT(FEVertex, 0x18);

// A polygon on a menu UI screen (uiProcessPolygon.c), as the screen's file holds it.
typedef struct FEQuad {
    s16 nEntry;                 // 0x00  } its texture or picture: entry nEntry of the UI file's table
    s16 nTable;                 // 0x02  } nTable (-1: none)
    s16 nColor;                 // 0x04  an entry of the front end's color table, or -1: its corners' colors
    u8  unk6[0x8 - 0x6];
    s16 uFlags;                 // 0x08  FEQUAD_*
    s16 nBankOffset;            // 0x0A  unlike an arc's, not used to pick its texture
    FEVertex aVerts[4];         // 0x0C  in order around it
} FEQuad;

// FEQuad.uFlags
#define FEQUAD_KEEP_COLORS 0x1  // a texture takes its corners' colors; without it, only their alpha

// What a screen's script can send a polygon (UIPoly_ProcessMessage).
typedef enum UIPolyMessage {
    UIPOLY_SET_POSITION = 0,        // a corner, then x, y, z
    UIPOLY_SET_TEXTURE_COORDS = 1,  // a corner, then u, v
    UIPOLY_SET_COLOR = 2,           // a corner or UIPOLY_ALL_CORNERS, then red, green, blue
    UIPOLY_SET_ALPHA = 3,           // a corner or UIPOLY_ALL_CORNERS, then alpha
    UIPOLY_SET_ENTRY = 5,           // a table and an entry, or both in one number (the table in the high
                                    // half); a first value of -1 changes nothing
    UIPOLY_IGNORED_6 = 6,
} UIPolyMessage;
#define UIPOLY_ALL_CORNERS (-1)

// uiProcessPolygon.c: the polygons' message handler (UI_PLUGIN_POLYGON).
void UIPoly_ProcessMessage(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn);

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
// Per bank: nonzero sets its bUnreadMarkedOnExit and clears its bUnread as the menus close
// (uiProcessInterface.c UI_CloseInterface). Nothing sets one.
extern u32 gUITxf2BankMarkOnExit[FETM_NUM_BANKS];

// What the pro shop puts on sale each day, as the menus ask for it.
typedef enum FE_eCrAP_Sale_Categories {
    CRAP_SALE_CLOTHES = -1,     // headwear, shirts, pants and shoes
    CRAP_SALE_ACCESSORIES = -2, // eyewear, watches and jewelry, miscellaneous
    CRAP_SALE_CLUBS = -3        // clubs and balls
} FE_eCrAP_Sale_Categories;
#define CRAP_NUM_SALE_CATEGORIES 3
#define CRAP_NUM_GENDERS         2
#define CRAP_NUM_SALE_ITEMS      5  // on sale in a category at once, at most

// The groups the menus show a created golfer's attributes in, each with a level of 1 to 4.
typedef enum AttributeGroup {
    ATTRIBUTEGROUP_POWER = 1,
    ATTRIBUTEGROUP_BALL_STRIKING = 2,   // and approach: the lower of the two decides
    ATTRIBUTEGROUP_PUTTING = 3,
    ATTRIBUTEGROUP_SPIN = 4,
    ATTRIBUTEGROUP_RECOVERY = 5
} AttributeGroup;

// A level a created golfer has newly reached (GM_vBuildAttributeLevelUps).
typedef struct AttributeLevelUp {
    s8  nGroup;                 // 0x0  an AttributeGroup, -1 in an unused entry
    s8  nLevel;                 // 0x1  2 to 4, -1 in an unused entry
} AttributeLevelUp;
#define FE_MAX_ATTRIBUTE_LEVEL_UPS 15   // room for three levels in each group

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
    s8  nMenuScriptValue2;      // 0x00005  only menu messages 225 and 226 read and set it
    u8  unk6[0x10 - 0x6];
    SaveProfile profile;        // 0x00010  a working copy
    u8  unk10610[0x1061C - 0x10610];
    s32 nUnreadAwardReplay;     // 0x1061C  the award whose replay is shown (GM_vShowAwardReplay)
    s8  nNumAttributeLevelUps;  // 0x10620  how many aAttributeLevelUps are in use; menu messages read and
                                //          clear it
    AttributeLevelUp aAttributeLevelUps[FE_MAX_ATTRIBUTE_LEVEL_UPS]; // 0x10621
    u8  bCopy;                  // 0x1063F  the working copy is the profile, not the slot's own
    u8  bEditingCopy;           // 0x10640  the logo editor works on logoCopy (GM_vCRAPCreatingLogo)
    u8  unk10641[3];
    // The day's sale items (FE_CrAP_UpdateSaleInfo, seeded from today's date), per gender and sale category
    // (FE_GetSaleIDFromSaleCategory): an asset category picked at random, then up to five of its assets, each
    // by its subcategory's index and its entry number there (-1: none; GM_vGetCrAPSaleItems,
    // GM_vGetCrAPSaleSubcategories, GM_vIsCrAPItemOnSale).
    s32 nDateSeed;              // 0x10644  the seed (today's date, packed)
    s16 aSaleCategories[CRAP_NUM_GENDERS][CRAP_NUM_SALE_CATEGORIES];   // 0x10648  a CRAP_CATEGORY_*
    s16 aSaleSubcategories[CRAP_NUM_GENDERS][CRAP_NUM_SALE_CATEGORIES][CRAP_NUM_SALE_ITEMS];   // 0x10654
    s16 aSaleEntries[CRAP_NUM_GENDERS][CRAP_NUM_SALE_CATEGORIES][CRAP_NUM_SALE_ITEMS];         // 0x10690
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

#define FE_NUM_BIOS 29
extern FEBio* gpFEBios;           // a copy of the 'BIO ' stream object's data (FE_CharBios_LoadBIOfromStream)
void FE_CharBios_RegisterStreamClients(void);       // FE_Manager.c
void FE_CharBios_UnRegisterStreamClients(void);     // FE_Manager.c
void FE_Manager_RegisterStreamClients(void);        // FE_Manager.c

// The profile backups (FEState.pProfileBackups) can be moved out to ARAM (FE_MoveBackupsToARAM) and back
// (FE_RestoreBackupsFromARAM).
#define FE_NUM_BACKUP_ROWS 4
#define FE_BACKUP_SIZE (FE_NUM_BACKUP_ROWS * sizeof(SaveProfile) + 32)
extern u32 gFEBackupSize;       // their size
extern u32 gFEBackupAramAddr;   // their ARAM address while they are there (0: not there)

// ---- the golfers animated on menu screens (FEgolferanim.c) -----------------------------------

// The states of the golfer loader.
typedef enum FE_eCharStreamState {
    FESTREAM_NONE = 0,          // does nothing; the loader never enters it
    FESTREAM_IDLE = 1,          // waits for a golfer to load
    FESTREAM_SKIN = 2,          // streams his file in
    FESTREAM_TEXTURES = 3,      // dresses him and loads his textures
    FESTREAM_SWAP_TEXTURES = 4, // dresses the golfer already shown again and loads the new textures
    FESTREAM_NUM_STATES = 5
} FE_eCharStreamState;

// One state's functions (gFEStreamStates). FE_StreamUpdateState runs them; the argument is not used.
typedef struct FEStreamState {
    void (*pfnInit)(void* pData);       // 0x00
    void (*pfnUpdate)(void* pData);     // 0x04  every frame
    void (*pfnClose)(void* pData);      // 0x08
    void (*pfnInterrupt)(void* pData);  // 0x0C  FE_StreamInterruptState
    s32  nNext;                 // 0x10  the state that follows it
} FEStreamState;
LAYOUT_ASSERT(FEStreamState, 0x14);

// The golfer loader's state machine (gFEStreamStateMgr).
typedef struct FEStreamStateMgr {
    s32 nNext;                  // 0x0  the state after this one
    s32 nState;                 // 0x4  the running state
    u8  bDone;                  // 0x8  the state is finished: go to nNext
    u8  bInitPending;           // 0x9  the state's pfnInit is still to run
    u8  bInterrupted;           // 0xA  the state is to give up what it is loading
    u8  bPaused;                // 0xB
} FEStreamStateMgr;
LAYOUT_ASSERT(FEStreamStateMgr, 0xC);

void FE_lite_vRegisterStreamClients(void);
void FE_InitGolferTextures(void);

// ---- the Create-A-Player database (FE_CrAPDB.c) ----------------------------------------------

// Every asset is in one of these categories, and in a subcategory the 'CR_S' strings name. The menus and the
// functions below find an asset by its category, its subcategory's index there (subCategoryIndex) and its
// place in that (entryNum). Only the assets for the current gender count. The numbers up to
// CRAP_NUM_CATEGORIES that are missing below are categories too.
typedef enum FE_CrAP_Asset_Category_e {
    CRAP_CATEGORY_HEADWEAR = 0,
    CRAP_CATEGORY_SHIRTS = 1,
    CRAP_CATEGORY_PANTS = 2,        // and shorts
    CRAP_CATEGORY_HAIR = 3,
    CRAP_CATEGORY_SHOES = 7,
    CRAP_CATEGORY_EYEWEAR = 8,
    CRAP_CATEGORY_FACE = 10,        // skin and make-up
    CRAP_CATEGORY_EQUIPMENT = 12,   // clubs and balls
    CRAP_CATEGORY_ANIMATIONS = 13,  // its subcategories are the CustomAnim_Category_e
    CRAP_CATEGORY_HAIR_COLOR = 14,
    CRAP_CATEGORY_FACIAL_HAIR_COLOR = 15,
    CRAP_CATEGORY_LOGOS = 17,       // put on without an asset: its subcategories are the places of
                                    // gCrAPLogoSetNames (sTurnOnLogo)
    CRAP_CATEGORY_SLIDERS = 18,     // what moving each body slider shows
    CRAP_CATEGORY_JEWELRY = 19,     // and watches
    CRAP_CATEGORY_MISC = 20
} FE_CrAP_Asset_Category_e;
#define CRAP_NUM_CATEGORIES 24

// The subcategories of CRAP_CATEGORY_EQUIPMENT, by their index.
typedef enum FE_eCrAPEquipmentSubcategories {
    CRAP_EQUIPMENT_DRIVERS = 0,
    CRAP_EQUIPMENT_FAIRWAY_WOODS = 1,
    CRAP_EQUIPMENT_IRONS = 2,
    CRAP_EQUIPMENT_WEDGES = 3,
    CRAP_EQUIPMENT_PUTTERS = 4,
    CRAP_EQUIPMENT_SHAFTS = 5,
    CRAP_EQUIPMENT_BALLS = 6,
    CRAP_EQUIPMENT_GRIPS = 7
} FE_eCrAPEquipmentSubcategories;

#define CRAP_MAX_SUBCATEGORIES 64   // in a category: one with this many is taken as having none
// What FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex returns for no real subcategory.
#define CRAP_SUBCATEGORY_ALL (-1)   // the one that lists the whole category (gCrAPAllSubcategoryNames)
#define CRAP_SUBCATEGORY_NONE 0x40  // no such subcategory

// Where the golfer wears an asset (FE_CrAP_Asset_t.itemSlot), one in each: an entry of
// SaveProfile.aEquippedAssets. 5 to 8, 11, 12 and 14 are for jewelry and the miscellaneous assets.
typedef enum FE_CrAP_Asset_Slot_e {
    CRAP_SLOT_NONE = -1,
    CRAP_SLOT_HEADWEAR = 2,
    CRAP_SLOT_EYEWEAR = 13,
    CRAP_SLOT_HAIR = 16,
    CRAP_SLOT_HAIR_COLOR = 22,
    CRAP_SLOT_FACIAL_HAIR_COLOR = 23,
    CRAP_SLOT_FACE = 25,
    CRAP_SLOT_DRIVER = 44,
    CRAP_SLOT_FAIRWAY_WOODS = 45,
    CRAP_SLOT_IRONS = 46,
    CRAP_SLOT_WEDGES = 47,
    CRAP_SLOT_PUTTER = 48,
    CRAP_SLOT_SHAFTS = 49,
    CRAP_SLOT_GRIPS = 50,
    CRAP_SLOT_BALL = 51
} FE_CrAP_Asset_Slot_e;

// Where an asset's color comes from (FE_CrAP_GetPartColorRGBA): itself, or its first tint, by the color's
// place in that.
enum {
    CRAP_COLOR_OWN = -1,        // aColor, as for any value above CRAP_COLOR_TINT_FIRST
    CRAP_COLOR_TINT_THIRD = 0,
    CRAP_COLOR_TINT_SECOND = 1,
    CRAP_COLOR_TINT_FIRST = 2
};

#define CRAP_NUM_SWAPS 4            // how many skin parts, and how many skin sets, an asset can change
#define CRAP_GENDER_EITHER 2        // the gender of an asset that suits both

// A Create-A-Player asset: a hat, a shirt, a color... The 'CR_A' stream object is the array of them
// all (FE_CrAP_LoadAssetsFromStream). Its names are offsets in the 'CR_S' strings
// (FE_CrAP_GetStringFromTable).
typedef struct FE_CrAP_Asset_t {
    s32  ID;                    // 0x000
    char szName[0x28 - 0x4];    // 0x004  "White", "Bright Red", "... backwards" ...
    s16  category;              // 0x028  an FE_CrAP_Asset_Category_e
    s16  subCategorySymbolNdx;  // 0x02A  its subcategory's name ("Hats", "Visors"), also the subcategory's ID
    s16  sponsorID;             // 0x02C  its sponsor: an index into the brand names gCrAPSponsorNames
    s16  itemSlot;              // 0x02E  where it is worn, an FE_CrAP_Asset_Slot_e
    s32  retailPrice;           // 0x030
    s32  salePrice;             // 0x034
    s32  level;                 // 0x038  level 0 assets are owned from the start
    s8   attributeUpgrade1;     // 0x03C  } the two attributes it raises (-1: none) and the tier
    s8   attributeModifier1;    // 0x03D  } it raises each to
    s8   attributeUpgrade2;     // 0x03E  }
    s8   attributeModifier2;    // 0x03F  }
    s8   gender;                // 0x040  the gender it is for, or CRAP_GENDER_EITHER
    s8   gameModeLock_Id;       // 0x041  } how it is unlocked, an FE_eCrAP_LockMode, and the number that
    s16  gameModeLock_Value;    // 0x042  } goes with it (FE_CrAP_IsItemLocked)
    s16  color1;                // 0x044  } its three color IDs, color names (FE_CrAP_GetColorNameFromID)
    s16  color2;                // 0x046  }
    s16  color3;                // 0x048  }
    s8   aPartValues[6];        // 0x04A  indexed by FE_CrAP_GetPartValue's last argument
    s8   aColorKind[6];         // 0x050  per color: where it comes from, a CRAP_COLOR value
    u8   unk56[2];
    u8   aColor[6][4];          // 0x058  its colors, RGBA; assets of a subcategory whose first
                                //        color differs are different ones
                                //        (FE_CrAP_GetNumberUniqueGeometries)
    // packed names:
    u64  swapParts[CRAP_NUM_SWAPS];         // 0x070  } the skin parts it changes (SkinPart_FindPart)
    u64  swapNodes[CRAP_NUM_SWAPS];         // 0x090  } and the variant of each (FE_CrAP_ApplyAssetParts)
    u64  swapTextures[CRAP_NUM_SWAPS];      // 0x0B0  } the skin sets it changes (SkinPart_FindSet)
    u64  swapTextureNodes[CRAP_NUM_SWAPS];  // 0x0D0  } and the variant and the tint of each
    u64  swapTints[CRAP_NUM_SWAPS];         // 0x0F0  } (FE_CrAP_ApplyAssetSets)
    s16  unlockDescSymbolNdx;   // 0x110  its unlock text (-1: none; FE_CrAP_GetUnlockMessageFrom)
    s16  animNameSymbolNdx;     // 0x112  } the animation the menu golfer plays to show it off and that
    s16  cameraNameSymbolNdx;   // 0x114  } one's camera shot (FE_CrAP_TurnOnAsset, sApplySlider)
    s16  animGroupID;           // 0x116  (swapped by CrAPAssetsByteSwap)
} FE_CrAP_Asset_t;
LAYOUT_ASSERT(FE_CrAP_Asset_t, 0x118);

// What unlocks an asset (FE_CrAP_Asset_t.gameModeLock_Id), by the number n in gameModeLock_Value
// (FE_CrAP_IsItemLocked).
typedef enum FE_eCrAP_LockMode {
    CRAP_LOCK_NONE = -1,                // never locked
    CRAP_LOCK_OWNED = 0,                // asset n is owned
    CRAP_LOCK_GBA_LINK = 2,             // linking a Game Boy Advance (USERFLAG_GBA_UNLOCKS); no number
    CRAP_LOCK_ALWAYS = 3,               // nothing: always locked
    CRAP_LOCK_NEVER = 4,                // never locked
    CRAP_LOCK_PASSWORD = 6,             // the code "A" to "E" (n 0 to 4) was entered
    CRAP_LOCK_TOUR_WIN = 7,             // PGA TOUR tournament n won
    CRAP_LOCK_NUM_TOUR_WINS = 8,        // n different tournaments won
    CRAP_LOCK_TOUR_SEASON = 9,          // PGA TOUR season n reached (0: the first)
    CRAP_LOCK_SPONSOR = 10,             // sponsor n signed, or its code entered
    CRAP_LOCK_NUM_SPONSORS = 11,        // n sponsorships signed
    CRAP_LOCK_EASBIO_LEVEL = 12,        // EA Sports Bio level n (EASBio_GetGameLevel)
    CRAP_LOCK_ALWAYS_13 = 13,           // nothing: always locked
    CRAP_LOCK_LADDER_AWARD = 14,        // ladder event n's award won
    CRAP_LOCK_NUM_LADDER_AWARDS = 15,   // n of them
    CRAP_LOCK_GAME_PROGRESS = 16,       // a game progress of n (GM_GetGameProgress)
    CRAP_LOCK_RTE_AWARD = 17,           // real-time event award n
    CRAP_LOCK_NUM_RTE_AWARDS = 18,      // n of them
    CRAP_LOCK_BEST_MEDAL = 19,          // CHALLENGE_MEDAL_GOLD in challenge group n
    CRAP_LOCK_NUM_MEDALS = 20,          // n challenge groups whose aMedal is not CHALLENGE_MEDAL_GOLD; a
                                        // TOUR card counts as one more
    CRAP_LOCK_TROPHY_BALL = 21,         // trophy ball n
    CRAP_LOCK_NUM_TROPHY_BALLS = 22,    // n of the first SAVE_NUM_GAME_AWARDS
    CRAP_LOCK_BONUS_TROPHY_BALL = 23,   // trophy ball n of the ones after those
    CRAP_LOCK_NUM_BONUS_TROPHY_BALLS = 24,  // n of those, but they are never counted
    CRAP_LOCK_TOUR_TROPHY = 25,         // trophy n of the PGA TOUR season's four
    CRAP_LOCK_NUM_TOUR_TROPHIES = 26,   // n of them
    CRAP_LOCK_TOUR_CARD_LEVEL = 27,     // TOUR card level n
    CRAP_LOCK_LINKED = 28               // never locked: it stands for asset n of the database
                                        // (sGetLinkedAssetID)
} FE_eCrAP_LockMode;

// The Create-A-Player database.
typedef struct FE_CrAP_DB_t {
    s32  nAssets;               // 0x00  how many assets pAssets holds
    s8   nGender;               // 0x04  the gender of the golfer being created, which picks the assets
                                //       offered (FE_IsValidCurrentGender)
    u8   unk5[3];
    FE_CrAP_Asset_t* pAssets;   // 0x08  the 'CR_A' object's data: every asset (an assetID is its
                                //       place here)
    char* pStrings;             // 0x0C  } the 'CR_S' object's data (the names the assets use)
    u32  uStringsSize;          // 0x10  } and its size
    u8   bTriggerAnims;         // 0x14  asset animations are on (FE_CrAP_SetTriggerAnims)
    u8   unk15[3];
} FE_CrAP_DB_t;
LAYOUT_ASSERT(FE_CrAP_DB_t, 0x18);

// A worn asset that earns its sponsor's bonus (FE_CrAP_CollectSponsorshipItems).
typedef struct FE_CrAP_EquippedSponsorshipItem {
    s16  nSponsor;              // 0x00  the sponsor (an index into gCrAPSponsorNames)
    u8   unk2[2];
    s32  nBonusCash;            // 0x04  the sponsorship's cash bonus
                                //       (GameModeDriverPGATour_GetSponsorshipBonusCash)
    char szItemName[0x2C - 0x8]; // 0x08  the asset's name
} FE_CrAP_EquippedSponsorshipItem;
LAYOUT_ASSERT(FE_CrAP_EquippedSponsorshipItem, 0x2C);
#define CRAP_MAX_SPONSORSHIP_ITEMS 64

#define CRAP_NUM_LOGO_PLACES 11     // where a logo or tattoo can go: shirt, hat, gloves, arms and legs

extern FE_CrAP_DB_t* gpCrAPDB;
extern TStreamData* gpCrAPAssetsObject; // the 'CR_A' object (the assets), kept until freed
extern TStreamData* gpCrAPStringsObject; // the 'CR_S' object (their names)
extern s32 gNumCrAPSponsorshipItems; // how many of gpCrAPSponsorshipItems are in use
extern FE_CrAP_EquippedSponsorshipItem* gpCrAPSponsorshipItems; // CRAP_MAX_SPONSORSHIP_ITEMS of them
extern s32* gpCrAPFirstAssets;       // per category: its first asset
// What the subcategory functions last worked out; nothing reads them. The first has a value per category; the
// others have CRAP_MAX_SUBCATEGORIES per category, but their rows start CRAP_NUM_CATEGORIES apart.
extern s32* gpCrAPUnreadSubcategoryCounts;  // how many subcategories it has
extern s32* gpCrAPUnreadSubcategories;      // their IDs
extern s32* gpCrAPUnreadEntryCounts;        // how many assets each has
extern SwapField gCrAPAssetSwapFields[20]; // an asset's byte-swap layout (CrAPAssetsByteSwap)
extern char gCrAPSponsorNames[CRAP_NUM_SPONSORS][32]; // the sponsors' brand names
extern char gCrAPLogoSetNames[CRAP_NUM_LOGO_PLACES][32]; // per logo place: its skin set
// For FE_CrAP_RestoreLastRemovedAsset (-1: none).
extern s32 gCrAPReplacedAsset;       // what the slot of the last asset put on held
extern s32 gCrAPLastAppliedAsset;    // the last asset put on
// Per category: the name of the subcategory that lists them all, "" when it has none
extern char gCrAPAllSubcategoryNames[CRAP_NUM_CATEGORIES][32];

u8   FE_CrAP_GetTriggerAnims(void);
void FE_CrAP_RegisterStreamClients(void);
void FE_CrAP_UnRegisterStreamClients(void);
void FE_CrAP_SetCurrentGender(s8 gender);
s8   FE_CrAP_GetAssetGender(int assetID);
s8   FE_CrAP_GetCurrentGender(void);
int  FE_CrAP_GetEquippedAsset(s16 itemSlot);
int  FE_CrAP_GetNumberOfSubcategoryIndicesForCategory(s16 category);
void FE_CrAP_RestoreLastRemovedAsset(void);
u8   FE_CrAP_GetSubCategoryNameForCategoryAndSubcategoryIndex(s16 category, int subCategoryIndex,
                                                              char* subCategoryName);
int  FE_CrAP_GetNumberUniqueGeometries(s16 category, int subCategoryIndex);
void FE_CrAP_GetCategorySubcategoryAndEntryNumFromAssetID(int assetID, s16* category, s32* subcategory,
                                                          s32* entryNum);
u8   FE_IsValidCurrentGender(s8 eGender);
int  FE_CrAP_GetFirstEquippedIndexForCategory(s16 category);
u8   FE_CrAP_GetColorNameFromID(int colorID, char* colorName);
void FE_CrAP_GetCategoryInfo(s16 category, s32* numLocked, s32* numOwned, s32* numNew, s32* numTotal);
u8   FE_CrAP_IsAssetRemovable(int assetID);
s16  FE_CrAP_GetCategoryFromAssetID(int assetID);
int  FE_CrAP_GetLevelFromAssetID(int assetID);
u8   FE_CrAP_IsAssetAvailableForUser(int assetID);
int  FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(s16 category, int subCategoryIndex);
int  FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(s16 category, int subCategoryIndex,
                                                                     int entryNum);
FE_CrAP_Asset_t*
FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(s16 category, int subCategoryIndex,
                                                           int entryNum);
FE_CrAP_Asset_t* FE_CrAP_GetAssetFromAssetIndex(int assetID);
int  FE_CrAP_GetPartAttributeUpgrade1ByAssetID(int assetID);
int  FE_CrAP_GetPartAttributeUpgrade2ByAssetID(int assetID);
int  FE_CrAP_GetPartAttributeModifier1ByAssetID(int assetID);
int  FE_CrAP_GetPartAttributeModifier2ByAssetID(int assetID);
s8   FE_CrAP_GetPartGMLockIDByAssetNum(int assetNum);
s16  FE_CrAP_GetPartGMLockValByAssetNum(int assetNum);
s32  FE_CrAP_GetNumEntriesInCrAPDB(void);
s32  FE_CrAP_GetPartLevelFromAssetIndex(int index);
u8   FE_CrAP_IsCrAPDBLoaded(void);
char* FE_CrAP_GetStringFromTable(int id);
int  FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(s16 category, int subCategoryIndex);
u8   FE_CrAP_IsAssetEquipped(FE_CrAP_Asset_t* asset);
void FE_CrAP_TurnOffPart(s16 category, int subCategoryIndex, int entryNum);
char* FE_CrAP_GetPartName(s16 category, int subCategoryIndex, int entryNum);
s16  FE_CrAP_GetPartColor1(s16 category, int subCategoryIndex, int entryNum);
s16  FE_CrAP_GetPartColor2(s16 category, int subCategoryIndex, int entryNum);
s16  FE_CrAP_GetPartColor3(s16 category, int subCategoryIndex, int entryNum);
s16  FE_CrAP_GetPartSponsor(s16 category, int subCategoryIndex, int entryNum);
s32  FE_CrAP_GetPartRetailPrice(s16 category, int subCategoryIndex, int entryNum);
s32  FE_CrAP_GetPartSalePrice(s16 category, int subCategoryIndex, int entryNum);
s32  FE_CrAP_GetPartLevel(s16 category, int subCategoryIndex, int entryNum);
int  FE_CrAP_GetPartAttributeUpgrade1(s16 category, int subCategoryIndex, int entryNum);
int  FE_CrAP_GetPartAttributeModifier1(s16 category, int subCategoryIndex, int entryNum);
int  FE_CrAP_GetPartAttributeUpgrade2(s16 category, int subCategoryIndex, int entryNum);
int  FE_CrAP_GetPartAttributeModifier2(s16 category, int subCategoryIndex, int entryNum);
s8   FE_CrAP_GetPartGMLockID(s16 category, int subCategoryIndex, int entryNum);
s16  FE_CrAP_GetPartGMLockVal(s16 category, int subCategoryIndex, int entryNum);
int  FE_CrAP_GetPartValue(s16 category, int subCategoryIndex, int entryNum, int nValue);
void FE_CrAP_GetPartColorRGBA(s16 category, int subCategoryIndex, int entryNum, int nColor, u8* pColor);
void FE_CrAP_GetPartVariantName(s16 category, int subCategoryIndex, int entryNum, char* pName);
u8   FE_CrAP_IsItemEquipped(s16 category, int subCategoryIndex, int entryNum);
u8   FE_CrAP_GetUnlockMessageFrom(s16 category, int subCategory, int entryNum, char* unlockMsg);
void FE_CrAP_GetSubcategoryNameFromAssetID(int assetID, char* subcatName);
void FE_CrAP_GetAssetNameFromAssetID(int assetID, char* assetName);
void FE_CrAP_GetEntryNumFromAssetIDCategorySubcategory(int assetID, s16 category, int subcategory,
                                                        s32* entryNum);
int  FE_CrAP_GetFirstEquippedIndexForCategoryAndSubcategory(s16 category, int subcategory);

void FE_MakeMoviePath(const char* movieName, char* moviePathOut);       // "data/movies/<name>.NGC"
void FE_MakeCameoMoviePath(const char* movieName, char* moviePathOut);  // "data/movies/cameos/<name>.NGC"
// A movie's skip test for LLVideo.c's LLVideo_PlayFile (whose arguments it ignores): any button.
u8   FE_IsMovieSkipPressed(struct Video* pVideo, int nArg);

// FE_CrAPDB.c
void FE_CrAP_TurnOnPart(s16 category, int subCategoryIndex, int entryNum);
int  FE_CrAP_GetNumEquippedItemsWithSponsor(s16 sponsor);
s32  FE_CrAP_CollectSponsorshipItems(void);
void FE_CrAP_GetSponsorshipItemInfo(int itemID, s16* sponsorID, s32* cashBonus, char* itemName);
void FE_CrAP_GetSponsorName(s16 sponsorID, char* name);
s32  FE_CrAP_GetFirstThreeItemsWithLockModeAndVal(s32 mode, s32 val, char* itemName1, char* itemName2,
                                                  char* itemName3);
// fe_hints.c: the EA Sports Bio screens' messages
void FE_SendHintInt(int nMsg, s32 nA);
void FE_SendHintIntString(int nMsg, s32 nA, char* szB);
void FE_SendHintIntStringInt(int nMsg, s32 nA, char* szB, s32 nC);
int  FE_SendHintString(char* sz, int nMsg);
void FE_SendHint7Args(int nMsg, s32 nA, s32 nB, s32 nC, s32 nD, s32 nE, s32 nF, f32 fG);
void FE_SendHint10Args(int nMsg, s32 nA, s32 nB, s32 nC, s32 nD, s32 nE, s32 nF, s32 nG, s32 nH, s32 nI,
                       s32 nJ);
void FE_CrAP_InitModule(void);
void FE_CrAP_CloseModule(void);
void FE_CrAP_SetTriggerAnims(u8 val);
s32  FE_CrAP_GetNumItemsWithLockModeAndLockVal(s32 mode, s32 val);
s32  FE_CrAP_GetNextUnlockVal(s32 mode, s32 val);
void FE_CrAP_UnequipSlot(s16 iSlot);
SaveProfile* FE_GetCurrentProfile(void);         // the profile being worked on
u8   FE_CrAP_IsItemLocked(s32 assetID, SaveProfile* pProfile);  // the asset is locked (FE_Manager.c)
int  FE_DateToInt(int month, int day, int year);     // day * 1000000 + month * 10000 + year
PlayerNumber_t FE_GetCurrUserID(void);       // its player slot
u8   FE_movieIsQueueEmpty(void);
int  FE_GetSaleIDFromSaleCategory(int saleCategory);     // its index in FEProfile's sale arrays
void FE_CrAP_SetupLockedAssets(SaveProfile* pProfile);    // note which assets are locked (aAssetLocked)
void FE_CrAP_UpdateUserAttributeMods(SaveProfile* pProfile);
void FE_CrAP_RandomizeCategoryWithUndesirableTest(s16 category, int percentDesirable);
void FE_CrAP_RandomizeFace(SaveProfile* pProfile);
void FE_CrAP_RandomizeAll(SaveProfile* pProfile);
// Put a random choice on a part; they return it
int  FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(SaveProfile* pProfile, s16 category, int defaultPercent);
int  FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem(SaveProfile* pProfile, s16 category, int subcategory,
                                                     int defaultPercent);
u8   FE_bIsLicensedGolfer(Golfer_t golferNum);   // one of the 16 licensed golfers
void FE_SetupSaleInfo(void);                 // pick the day's sale items
FE_MovieInfoEntry* FE_movieGetFreeEntry(void);   // the next free place in the movie queue
void FE_BackupAllProfiles(void);
void FE_BackupProfileClaimRow(int nSlot);
void FE_BackupProfile(int nSlot);
void FE_SwapBackupRows(int nRowA, int nRowB); // (pProfileBackups)
GolferData_t* FE_spGetGolfer(Golfer_t golferNum); // a golfer's record (created golfers: the profile's)
void FE_IntToDate(int date, int* month, int* day, int* year);  // unpack FE_DateToInt's number
void FE_vExitUI(void);
void FE_vOpenONCE(void);
void FE_movieFade(void);
void FE_PlayPGATourMovie(void);
void FE_PlayRTEMovie(void);
void FE_PlayLadderMovie(void);
void FE_PlayIntroMovies(void);
void FE_PlayTrophyBallHighlight(REPLAY_MOMENT_t* pReplay);
void FE_vInitModule(void);
void FE_vCloseModule(void);
void FE_CrAP_EquipDefaults(void);
void Gaud_StopMusic(void);                 // FE_Manager.c calls it after queueing a movie

// ---- the menus' message table (FE_MessageTable.c) --------------------------------------------

void FE_InitGameMessages(void);                 // fill the table

// ---- the golfers animated on menu screens (FEgolferanim.c) ------------------------------------

void FE_setupStreaming(int midModel, int nOtherModelA, int nOtherModelB);   // show golfer midModel
void FE_StreamStopAllStreaming(void);
u8   FE_PauseFECharStreaming(u8 pause);     // pause the golfer loader; the old setting
FE_eCharStreamState FE_StreamGetCurrentState(void);
void FE_vClearGolferCache(void);
void FE_ResetCrAPZoom(void);
void FE_SetCrapRotation(f32 rotAmount, u8 blend);
void FE_SetCrAPCameraIdleState(FE_eCrAPCameraState state);
u8   FE_HasGolferCharacter(void);
u8   FE_IsGolferReady(void);
// 1: the animation was started
u8   FE_vTriggerCrAPAnimAndCamera(char* anim, char* camera, u8 blend);
char* FE_GetCurrentAnimName(void);
void FE_SetCrapClub(int club);
void FE_SetTempCrapClub(int club);
void FE_QueueCrAPAnim(char* anim, char* camera, s8 bFade, u8 waitForFinish);
void FE_SetAnimRepeatCount(int nCount);
void FE_RestartCrAPAnim(void);
void FE_SetCrapRenderState(FE_eCrapRenderState eState);
void FE_SetTempCrapRenderState(FE_eCrapRenderState eState);
u8   FE_SetDelayTextureSwap(u8 delay, f32 time);
void FE_QueueBallChange(char* texName);
FE_eCrapRenderState FE_GetCrapRenderState(void);
void FE_RestartClubIdleAnim(void);
void FE_SetNewTexturesFlag(u8 bNew);
u8   FE_GetClubStatesAllowed(void);
u8   FE_IsTextureSwapDue(void);
void FE_SetClubStatesAllowed(u8 bAllowed);
void FE_SetLastCrAPAsset(int lastCrapAssetUsed);
int  FE_GetLastCrAPAsset(void);
void FE_SetLastCrAPCategory(int lastCrapCategoryUsed);
int  FE_GetLastCrAPCategory(void);
void FE_ResetCrAPGolferFromPreview(void);
void FE_CharMgrClose(void);
void FE_StreamInterruptState(void);
void FE_StreamSetNextState(FE_eCharStreamState eState);
void FE_StreamWaitForState(FE_eCharStreamState eState);
void FE_StreamUpdateState(void);
void FE_SetupCamera(void);
void FE_vUpdateGolferAll(void);
void FE_vRenderGolferAllPhase1(void);
void FE_vRenderGolferAllPhase2(void);
void FE_vInitFECharModule(void);
void FE_vExecuteClearGolferCache(void);
void FE_vFreeUnusedCharacters(void);
void FE_SetProfileLeftHanded(int nProfile, int bLeftHanded);
void FE_OnGolferHiddenChanged_Empty(void);
void FE_SetOffscreenBufferRender(u8 bOn);
void FE_SetTextureSwapState(FE_CrapTextureSwap_e swapState);
u8   FE_IsTextureSwapDone(void);
u8   FE_GetDelayTextureSwap(void);
void FE_SetTextureSwapDue(u8 bDue);
u8   FE_IsGolferRenderAllowed(void);
// FEObject.c: the ball the Create-A-Player menu golfer holds.
void FEObj_RegisterStreamClients(void);     // its 'TEO ' models and 'BALF' logo bank
void FEObj_UnRegisterStreamClients(void);
void FEObj_InitModule(void);
void FEObj_CloseModule(void);
void FEObj_InitForRender(void);
void FEObj_UploadBallLogoTexture(const char* texName);    // the logo on it (NULL: none)
void FEObj_ObjectRender(u8 bOffscreen);     // the ball in the menu golfer's hand

// ---- the logo editor (FE_LogoDesign.c) -------------------------------------------------------

// What the logo editor is working on.
typedef struct FE_LogoDesignMgr_t {
    s32 nLogo;                  // 0x0  the user logo edited (0..4): SkinChoices.aLogo[nLogo]
    s32 nShape;                 // 0x4  LOGO_SQUARE or LOGO_RECT
    u8  bDirty;                 // 0x8  changed since it was last copied into its texture
} FE_LogoDesignMgr_t;
LAYOUT_ASSERT(FE_LogoDesignMgr_t, 0xC);

void FE_LogoDesign_OpenOnce(void);
void FE_LogoDesign_CloseOnce(void);
void FE_LogoDesign_InitModule(void);
void FE_LogoDesign_CloseModule(void);
void FE_LogoDesign_SetCurrentLogoNumber(s32 num);
s32  FE_LogoDesign_GetCurrentLogoNumber(void);
void FE_LogoDesign_SetCurrentLogoMode(s32 mode);            // LOGO_SQUARE or LOGO_RECT
void FE_LogoDesign_GetClutEntry(int clutEntry, u32* red, u32* green, u32* blue, u32* alpha);
void FE_LogoDesign_RefreshLogo(void);
void FE_LogoDesign_SetLogoToPremadeTexture(char* textureName);
void FE_LogoDesign_SetPixel(int x, int y, int clutEntry);
void FE_LogoDesign_UploadCustomLogo(void);
LogoRecord* FE_LogoDesign_GetCurrentLogo(void);
s16* FE_LogoDesign_GetClut(void);                           // LOGO_NUM_COLORS colors
int  FE_LogoDesign_GetPixelColor(int x, int y, u32* r, u32* g, u32* b, u32* a);
u8*  FE_LogoDesign_GetLogoAsTexture(u8* pLogoPixels, int width, int height);

// ---- the career calendar's day-details popups (FE_CalendarPopups.c) ---------------------------

// Rows 3 to 8 of the popup CalendarState_t.nPopupType names (CALENDAR_POPUP_*, game.h), for the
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

extern u8 gbUIFirstMenuDraw;       // the menus have not been drawn yet
void UI_ClearFirstMenuDraw(void);
void UI_PlayStartUpMovies(void);
void UIPoly_UnpackVertex(FEVertex* pVertex, f32* pPosition, f32* pTexCoords, f32* pColor, f32* pColorScale,
                         f32* pColorAdd);
void UI_LoadEntryPicture(s16 nTable, s16 nEntry, s16 nBankOffset, int nUnused0, int nUnused1);
void UI_ReleaseEntryPicture(s16 nTable, s16 nEntry, s16 nBankOffset, int nUnused0, int nUnused1);
void UI_InitLoadingBarTilePositions(void);
void UI_FreeLoadingBarTexture(void);
void UI_ShowLoadingScreen(void);
void UI_ShowDemoLoadingScreen(void);
void UI_OnFrontEndStart_Empty(void);
void UI_FreeTxf2BankPixels(void);
void UI_AfterMovie_Empty(void);
f32  UI_GetDrawDepth(void);
void UI_GetPictureUVScale(f32* pScale, struct LLPict* pPict);
struct TX_STextureGroupTexture* UI_GetTexBankFirstTexture(struct TX_STextureGroup* pBank);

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
void FE_IsSherwoodTargetEntered(MsgArg* pArgs, MsgArg* pResult);
void FE_SetPlayNowSpecialChallenge(MsgArg* pArgs, MsgArg* pResult);
void FE_IsPlayNowSpecialChallenge(MsgArg* pArgs, MsgArg* pResult);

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
void PGADriver_ShowCalendar_AdvanceSeason(MsgArg* pArgs, MsgArg* pResult);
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

// FE_TrophyRoom.c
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
void LadderMenu_GetNodeMenuOnlyValue(MsgArg* pArgs, MsgArg* pResult);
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
