// frontend.h: the front end (the HUD and menu screens) as the game code sees it. GameMessages.c
// sends its messages to the front end's handler; startUp.c uses it too. Also the menu UI's
// transform stack (uiTransform.c).

#ifndef GAME_FRONTEND_H
#define GAME_FRONTEND_H

#include "game_types.h"
#include "platform.h"
#include "gx.h"

// An entry of a table in the UI file's second list; uFlags says what it is. For a color (the color
// table, UI_FindColorTable) pColorOrPict points at four bytes, alpha first (uiText.c). For a texture
// UI_ResolveFileEntries points pResource at the texture; for a picture, at its record in the picture list
// (a UIPictureData), and pColorOrPict is the picture once decoded (an LLPict, uiPicture.c).
typedef struct UIFileEntry {
    u32  uFlags;                // 0x0  UIFILEENTRY_*
    void* pResource;            // 0x4
    u8*  pColorOrPict;          // 0x8
    char szName[4];             // 0xC  its name (UI_GetTextureBankIndex reads it)
} UIFileEntry;

// UIFileEntry.uFlags
#define UIFILEENTRY_TEXTURE      0x1
#define UIFILEENTRY_PICTURE      0x2
#define UIFILEENTRY_COLOR        0x10   // in the color table
#define UIFILEENTRY_FREE_PICTURE 0x10   // on a picture: free it at the end of the frame (uiPicture.c)

// A picture entry's record in the picture list (UIFileEntry.pResource): uSize bytes of a picture file at
// aData, which UI_DecodeEntryPicture turns into the entry's LLPict.
typedef struct UIPictureData {
    u8   szName[0x1C];
    u32  uSize;                 // 0x1C
    u8   aData[1];              // 0x20  uSize of them
} UIPictureData;

// One table of the UI file's second list: the color table, a table of textures or pictures.
typedef struct UIFileTable {
    s32  nCount;                // 0x0
    UIFileEntry* apEntries[1];  // 0x4  nCount of them
} UIFileTable;

// A pair in the UI file's first list. UI_ResLoad hands pScreenData to the studio.
typedef struct UIFilePair {
    void* pName;                // 0x0    the screen's name
    void* pScreenData;          // 0x4
} UIFilePair;

typedef struct UIFilePairs {
    u32  nCount;                // 0x0
    UIFilePair aPairs[1];      // 0x4  nCount of them
} UIFilePairs;

// The UI file's second list: its tables, one of them the colour table (UI_FindColorTable).
typedef struct UIFileTables {
    s32  nCount;                // 0x0
    UIFileTable* apTables[1];   // 0x4  nCount of them
} UIFileTables;

// The menu UI's file (the 'DATS' object uiLoadFile.c keeps). Its lists hold offsets from the
// file's start until UI_RelocateFile adds the file's address to them.
typedef struct UIFile {
    u32  unk0;                  // 0x0
    UIFilePairs*  pScreens;     // 0x4  the first list: the screens, by name
    UIFileTables* pTables;      // 0x8  the second list
} UIFile;

// The picture list at FrontEnd.pPictureList ('GRPS' / 'MPCS', UI_GetPictureList): a count, then pointers to
// records (UIPictureData) that each start with a name; UI_ResolveFileEntries gives a UI file's
// picture entry the record of its name.
typedef struct UINamedList {
    u32   nCount;               // 0x0
    char* apNames[1];           // 0x4  nCount of them
} UINamedList;

typedef struct FrontEnd {
    UIFile* pFile;              // 0x0
    void* pHandler;             // 0x4  where GameMessages.c sends its messages (UISProcessHint)
    struct UILoaded* pTextureBanks; // 0x8  the texture banks UI_FreeTextureBanks frees (UI_CloseInterface)
    UINamedList* pPictureList;  // 0xC  the picture list (UI_GetPictureList); uiLoadFile.c
                                //      frees it (UI_FreeMenuPictures)
    u32*  pFonts;               // 0x10  the fonts table UI_FreeFonts frees (UI_CloseInterface)
    UIFileTable* pColorTable;   // 0x14  the colours UIText.nColor picks from (uiText.c), NULL: none
    f32   fDrawDepth;           // 0x18  the depth the UI is drawn at: 0, or 1 in a round
} FrontEnd;

extern FrontEnd* gpFrontEnd;

// uiProcessInterface.c's controller input (UI_ReadControllers): which UI event each button sends.
typedef struct UIButtonEvent {
    u32 uMask;                  // 0x0  the button's bit in Input_ReadControlPad's pressed-this-frame half
    s32 nEvent;                 // 0x4  the event UISProcessEvent sends the UI
} UIButtonEvent;
#define UI_NUM_BUTTON_EVENTS 16
extern UIButtonEvent gUIButtonEvents[UI_NUM_BUTTON_EVENTS];
extern s32 gUIButtonHeldFrames[8];     // per controller (0..3): frames Input_uiMap(0x20, 1)'s
                                       // button is held
                                // in game type 6; past 10 GUI_SendButtonHeld runs
extern s8 gSavedCrAPHidden;         // CrAPState.bHidden put aside while UI_ReadControllers's lone-player UI
                                    // is up (-1: none)

// What uiLoadFile.c's stream handlers loaded (gUITextureBanks): up to five objects, freed together
// by UI_FreeTextureBanks.
#define UI_NUM_LOADED 5
typedef struct UILoaded {
    s32   nCount;               // 0x0  how many apTextureBanks holds
    void* apTextureBanks[UI_NUM_LOADED]; // 0x4  from TX_spDownloadData (UI_StreamLoadTextures)
} UILoaded;
LAYOUT_ASSERT(UILoaded, 0x18);

extern UILoaded gUITextureBanks;

// uiLoadFile.c: what the front end's shutdown (uiProcessInterface.c UI_CloseInterface) frees.
void UI_FreeFileData(void* p);              // free p unless it is NULL
void UI_FreeTextureBanks(UILoaded* pLoaded);    // free the texture banks the 'TXFS' handler kept
void UI_FreePictureList(void* p);              // free p unless it is NULL
void UI_FreeFonts(u32* pTable);          // free the fonts' slots and the 'FONS' data
void UI_FreeMenuPictures(void);
void UI_RestoreMenuPictures(void);
// uiLoadFile.c: what the front end's start (uiProcessInterface.c UI_OpenInterface) takes. EA passes
// the UI set's name to each; only UI_SetInterfaceName uses it.
void UI_SetInterfaceName(char* szSet);
void* UI_GetFileData(char* szUnused);          // the UI file's data
UILoaded* UI_GetTextureBanks(char* szUnused);      // the texture banks
UINamedList* UI_GetPictureList(char* szUnused);   // the 'GRPS'/'MPCS' data
u32* UI_GetFonts(char* szUnused);           // the 'FONS' data
// uiLoadFile.c: its stream handlers, registered while the front end's, the round's and the start-up
// files stream.
void UI_RegisterStreamClients(void);
void UI_UnregisterStreamClients(void);
void  UI_ResetLoadedFiles(void);
void  UI_ParkFileInAram(void);
void* UI_GetFileBuffer(void);
void  UI_RestoreFileFromAram(void);

// One font in the 'FONS' object (uiLoadFile.c UI_StreamLoadFonts): the font's data starts at 0x20; once
// it is loaded into a font slot, its first word holds the slot.
typedef struct UIFont {
    u8  unk0[0x20];
    s32 nSlot;                  // 0x20
} UIFont;

// Print nValue into szOut with a comma between every three digits ("1,234,567").
void UI_GetMoneyString(int nValue, char* szOut);

// One value of a message: an int or a float (the mask passed with it says which), or a pointer.
typedef union MsgArg {
    s32   i;
    f32   f;
    void* p;
} MsgArg;

// A string value: the message holds a pointer to this.
typedef struct MsgString {
    s32   unk0;
    s32   nLen;
    char* pStr;
} MsgString;

// A handler in the menus' message tables (FE_MessageTable.c, GameUICommands.c): the message's
// values, and where its answers go (an int or float, or a string to fill in).
typedef void (*MsgHandler)(MsgArg* pArgs, MsgArg* pResult);

void GM_vSetupPlayers(MsgArg* pArgs, MsgArg* pResult);  // FE_MessageTable.c: FE_vExitUI (DiscCheck.c
                                        // calls it directly, with no values)

// Messages to a front-end handler (FrontEnd.pHandler) go through UISDoHint (UISUtils.c; its
// prototype is in frontend/uistudio.h). The values are passed as an s32 array.

// A menu UI arc (uiArc.c): nSegments pieces from fStart to fEnd degrees, shaded from colour colorA
// to colorB.
typedef struct UIArc {
    s16  nEntry;                // 0x00  } passed to uiProcessPolygon.c's UI_LoadEntryPicture and
    s16  nTable;                // 0x02  } UI_ReleaseEntryPicture (-1: none)
    u8   unk4[4];
    u16  nBankOffset;           // 0x08  added to nEntry to pick the texture bank (gFEtmBanks)
    u16  uFlags;                // 0x0A
    u16  nSegments;             // 0x0C  message 8
    u16  nQuarterTurns;         // 0x0E  message 11: a rotation in degrees, as quarter turns 0..3
    GXColor colorA;             // 0x10  message 6 (UIArc_Draw copies it whole)
    GXColor colorB;             // 0x14  message 7
    f32  vTexOffset[2];         // 0x18  message 5: added to the texture coordinates
    f32  vInnerRadii[2];        // 0x20  message 1: the inner edge, as fractions of vOuterRadii
    f32  vOuterRadii[2];        // 0x28  message 2
    f32  fStart;                // 0x30  message 3: degrees
    f32  fEnd;                  // 0x34  message 4: degrees
} UIArc;

// A menu UI text element (uiText.c): a string drawn in a font, in a colour of its own or of the
// front end's colour table, optionally with a shadow.
typedef struct UIText {
    s32  nText;                 // 0x00  messages 3 and 4: its string (a MsgString), as an offset
                                //       from the element
    s16  nFont;                 // 0x04  its font (UFont_SetFont)
    u8   unk6[2];
    s16  nColor;                // 0x08  message 8, low half: an entry of the colour table, -1: aColor
    s16  nUnreadColorHigh;      // 0x0A  message 8, high half
    s16  nFlags;                // 0x0C  bits 0/1: message 5; 0x10: a shadow; 0x100/0x200:
                                //       fBoxWidth/fBoxHeight
    s16  nMenuValue;            // 0x0E  messages 16 and 17
    u8   aColor[4];             // 0x10  message 0: red, green, blue, alpha
    u8   aShadowColor[4];       // 0x14  message 1
    f32  vPosition[3];          // 0x18  message 6
    f32  fShadowX;              // 0x24  } passed to UIText_SetFontShadowOffset when it has a shadow
    f32  fShadowY;              // 0x28  }
    u8   unk2C[4];
    f32  fBoxWidth;             // 0x30  messages 18 and 20, as an int
    f32  fBoxHeight;            // 0x34  messages 19 and 21, as an int
} UIText;

// The menu UI's commands go to one of these, by the session's game type (uiProcessInterface.c's
// UI_RunGameMessage): each runs the handler for message nMsg of its table.
void FE_RunGameMessage(int nMsg, MsgArg* pArgs, MsgArg* pResult);    // the menus (FE_MessageTable.c)
void IG_RunGameMessage(int nMsg, MsgArg* pArgs, MsgArg* pResult);    // a round (GameUICommands.c)
void Startup_RunGameMessage(int nCmd, MsgArg* pArgs, MsgArg* pResult);    // start-up (Code800B1D3C.c)
void Startup_InitGameMessages(void);

extern MsgHandler gStartupMessageHandlers[30];     // start-up's handlers (Startup_InitGameMessages fills
                                                   // 0..22)
void GM_vGetDiscChangeStatus(MsgArg* pArgs, MsgArg* pResult);  // FE_MessageTable.c; start-up's command 22 too

// The round's handlers (GameUICommands.c): IG_InitGameMessages fills the table. Entries 0 and 119 stay
// empty.
#define UI_NUM_ROUND_COMMANDS 214
extern MsgHandler gIGMessageHandlers[UI_NUM_ROUND_COMMANDS];

// Menu handlers (FE_MessageTable.c) that the round's table also runs, or that round handlers
// pass on to.
void GM_vMCGetNumReplays(MsgArg* pArgs, MsgArg* pResult);
void GM_vFEGetLetter(MsgArg* pArgs, MsgArg* pResult);
void GM_vMCIsSaveCorrupt(MsgArg* pArgs, MsgArg* pResult);
void GM_vMCDeleteSave(MsgArg* pArgs, MsgArg* pResult);
void GM_vMCHadIOError(MsgArg* pArgs, MsgArg* pResult);
void GM_vMCGetSaveNeeds(MsgArg* pArgs, MsgArg* pResult);
s32  MC_CallActionFnMemoryRequired(void* pArg);

extern u8 gbPausedWithoutScoreCard;         // set by the pause handler (GameUICommands.c GM_vPauseGame)
extern u8 gbUICloseRequested;         // (uiProcessInterface.c) FEgolferanim.c's FE_IsGolferRenderAllowed
                                      // tests it

// Four floats a UI element passes down its transform stack, copied as one struct; uiProcessPolygon.c's
// UIPoly_Draw scales its quad's colours by them / 511.
typedef struct UIColorScale {
    f32 a[4];
} UIColorScale;

// One level of the menu UI's transform stack (uiTransform.c). A pushed element's transform is
// multiplied into the matrix; the other fields keep running totals of what was applied.
typedef struct UITransform {
    f32      m[4][4];           // 0x00  row 3 is the translation
    UIColorScale colorScale;    // 0x40  copied from the element (UITransformDesc.colorScale)
    f32      vColorAdd[3];      // 0x50  the element's vColorAdd[0..2] / 511
    f32      fAlphaAdd;         // 0x5C  sum of the elements' vColorAdd[3] / 511
    f32      fAngle;            // 0x60  sum of the third rotations, radians
    f32      fPivotX;           // 0x64  sum of the pivots' x
    f32      fPivotY;           // 0x68  sum of the pivots' y
    f32      fScaleX;           // 0x6C  product of the scales' x
    f32      fScaleY;           // 0x70  product of the scales' y
    f32      fUnreadMoveX;      // 0x74  sum of the moves' x
    f32      fUnreadMoveY;      // 0x78  sum of the moves' y
} UITransform;
LAYOUT_ASSERT(UITransform, 0x7C);

// The stack itself: UITransform_Init allocates it (0x3E4 bytes: eight levels), UITransform_Shutdown frees it.
typedef struct UITransformStack {
    s32         nTop;           // 0x0  the current level
    UITransform aLevel[8];      // 0x4
} UITransformStack;
LAYOUT_ASSERT(UITransformStack, 0x3E4);

// A UI element's transform, as pushed onto the stack (UITransform_HandleOp, op 1): moved, then rotated and
// scaled about a pivot.
typedef struct UITransformDesc {
    f32      vMove[3];          // 0x00
    f32      vPivot[3];         // 0x0C  moved to before rotating and scaling, and back after
    f32      vRotate[3];        // 0x18  degrees, one per axis
    f32      vScale[3];         // 0x24
    s32      nUnread;           // 0x30  cleared by op 3
    UIColorScale colorScale;    // 0x34  copied to UITransform.colorScale
    f32      vColorAdd[4];      // 0x44  divided by 511 when pushed
} UITransformDesc;

UITransform* UITransform_GetCurrent(void);         // the current level (uiTransform.c)
void UITransform_HandleOp(int nOp, UITransformDesc* p);  // uiTransform.c: the studio's transform callback
void UITransform_Init(void);                         // uiTransform.c: allocate the stack
f32* UITransform_GetViewParams(void);
void UITransform_Shutdown(void);

// The studio's message handlers the front end registers (uiProcessInterface.c UI_OpenInterface).
void UIText_ProcessMessage(UIText* pText, int nMsg, s32 n, MsgArg* pArgs, MsgArg* pResult);  // uiText.c
void UIText_SetFontDrawAtOnce(void);
void UIText_SetFontDrawQueued(void);
void UIArc_ProcessMessage(UIArc* pArc, int nMsg, s32 n, MsgArg* pArgs);                     // uiArc.c

// uiProcessInterface.c: start the front end with the UI set szSet ("frontend", "ingame" or
// "startup").
FrontEnd* UI_OpenInterface(char* szSet);
// uiProcessInterface.c: run the UI once a frame and draw it (gomainloop.c passes 1 to both).
void UI_UpdateInterface(u32 uEvent);
void UI_DrawInterface(s32 nTicks);
void UI_vInitModule(void);
void UI_vCloseModule(void);
u8   UI_IsClosed(void);
void UI_SendPendingMessages(void);
void UI_ExitFade(void);

// uiProcessInterface.c: for a UI name starting "tu", 1 in a lesson and -1 otherwise; else 0.
int UI_GetTextureBankIndex(const char* szName);
void UI_SetControllerEnabled(s32 n, s32 b);
void UI_RefreshFileEntries(void);

// uiPicture.c: the pictures in the UI file's picture table; nEntry is an entry of it.
UIFileEntry* UI_DecodeEntryPicture(int nEntry);
void UI_MarkEntryPictureForFree(int nEntry);
void UI_FreeMarkedEntryPictures(void);
void UI_FreeAllEntryPictures(void);

#endif
