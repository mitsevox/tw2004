// frontend.h: the front end (the HUD and menu screens) as the game code sees it. GameMessages.c
// sends its messages to the front end's handler; startUp.c uses it too. Also the menu UI's
// transform stack (uiTransform.c).

#ifndef GAME_FRONTEND_H
#define GAME_FRONTEND_H

#include "game_types.h"
#include "platform.h"
#include "gx.h"
#include "frontend/uistudio.h"

// An entry of a table in the UI file's second list; uFlags says what it is. For a color (the color
// table, UI_FindColorTable) pColor points at its alpha, blue, green and red. For a texture
// UI_ResolveFileEntries points pResource at the texture; for a picture, at its record in the picture list
// (a UIPictureData), and pPict is the picture once decoded (uiPicture.c).
typedef struct UIFileEntry {
    u32  uFlags;                // 0x0  UIFILEENTRY_*
    void* pResource;            // 0x4
    union {
        u8* pColor;
        struct LLPict* pPict;
    };                          // 0x8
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
    char szName[0x1C];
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
    char* szName;               // 0x0  the screen's name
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

// The picture list (a 'GRPS' or 'MPCS' object). UI_ResolveFileEntries gives a UI file's picture entry the
// record of its name. The pointers are offsets from the list's start until uiLoadFile.c adds its address.
typedef struct UIPictureList {
    u32   nCount;               // 0x0
    UIPictureData* apPictures[1];   // 0x4  nCount of them
} UIPictureList;

// One of the UI's fonts.
typedef struct UIFont {
    u8  unk0[0x20];
    s32 nSlot;                  // 0x20  the font's data starts here; once it is loaded, its first word
                                //       holds the font slot it is in
} UIFont;

// The UI's fonts (a 'FONS' object), offsets until loaded as in the picture list.
typedef struct UIFontTable {
    u32     nCount;             // 0x0
    UIFont* apFonts[1];         // 0x4  nCount of them
} UIFontTable;

// The UI's texture banks (from 'TXFS' objects).
#define UI_MAX_TEXTURE_BANKS 5
typedef struct UITextureBanks {
    s32   nCount;               // 0x0
    struct TX_STextureGroup* apTextureBanks[UI_MAX_TEXTURE_BANKS]; // 0x4
} UITextureBanks;
LAYOUT_ASSERT(UITextureBanks, 0x18);

// A 'TXFS' object's texture group: its id modulo 100000.
#define UI_TEXTURE_GROUP_LESSONS 3      // wanted only during a lesson

typedef struct FrontEnd {
    UIFile* pFile;              // 0x0
    UISInfoT* pHandler;         // 0x4  the studio, which the game sends its messages to (UISProcessHint)
    UITextureBanks* pTextureBanks;  // 0x8
    UIPictureList* pPictureList;    // 0xC  NULL while the menus' is only in ARAM
    UIFontTable* pFonts;        // 0x10
    UIFileTable* pColorTable;   // 0x14  the colors a text or a polygon can pick from, NULL: none
    f32   fDrawDepth;           // 0x18  the depth polygons and arcs are drawn at: 0, or 1 in a
                                //       round
} FrontEnd;

extern FrontEnd* gpFrontEnd;

// uiProcessInterface.c's controller input (UI_ReadControllers): which UI event each button sends.
typedef struct UIButtonEvent {
    u32 uMask;                  // 0x0  the button's bit in Input_ReadControlPad's pressed-this-frame half
    s32 nEvent;                 // 0x4  the event UISProcessEvent sends the UI
} UIButtonEvent;
#define UI_NUM_BUTTON_EVENTS 16

// The UI's plugins (UISRegisterPluginFnc): what an object of a UI file is.
typedef enum UIPluginIndex {
    UI_PLUGIN_POLYGON = 0,      // uiProcessPolygon.c
    UI_PLUGIN_BLANK_1 = 1,      // } these do nothing
    UI_PLUGIN_BLANK_2 = 2,      // }
    UI_PLUGIN_BLANK_3 = 3,      // }
    UI_PLUGIN_BLANK_4 = 4,      // }
    UI_PLUGIN_BLANK_5 = 5,      // }
    UI_PLUGIN_BLANK_6 = 6,      // }
    UI_PLUGIN_TEXT = 7,         // uiText.c
    UI_PLUGIN_ARC = 8,          // uiArc.c
    UI_NUM_PLUGINS = 9
} UIPluginIndex;

// uiLoadFile.c
void  UI_ResetLoadedFiles(void);
void  UI_RegisterStreamClients(void);
void  UI_UnregisterStreamClients(void);
// What UI_OpenInterface takes. Each is passed the UI set's name; only UI_SetInterfaceName uses it.
void  UI_SetInterfaceName(char* szSet);
UIFile* UI_GetFileData(char* szSet);
UITextureBanks* UI_GetTextureBanks(char* szSet);
UIPictureList* UI_GetPictureList(char* szSet);
UIFontTable* UI_GetFonts(char* szSet);
// What UI_CloseInterface frees.
void  UI_FreeFileData(UIFile* pFile);
void  UI_FreeTextureBanks(UITextureBanks* pBanks);
void  UI_FreePictureList(UIPictureList* pList);
void  UI_FreeFonts(UIFontTable* pFonts);
// The menus' picture list and the UI file out of the way while the menus show or load a golfer, and back.
void  UI_FreeMenuPictures(void);
void  UI_RestoreMenuPictures(void);
void  UI_ParkFileInAram(void);
void* UI_GetFileBuffer(void);
void  UI_RestoreFileFromAram(void);

// Prints an amount of money with a comma between every three digits ("1,234,567").
void UI_GetMoneyString(int money, char* string);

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

void GM_vSetupPlayers(MsgArg* pArgs, MsgArg* pResult);  // FE_MessageTable.c: FE_vExitUI (SwapDisc.c
                                        // calls it directly, with no values)

// Messages to a front-end handler (FrontEnd.pHandler) go through UISDoHint (UISUtils.c; its
// prototype is in frontend/uistudio.h). The values are passed as an s32 array.

// An arc on a menu UI screen (uiArc.c), as the screen's file holds it. Its middle is where the UI's
// transform puts it; an angle of 0 is to the right, and angles grow clockwise, in degrees.
typedef struct UIArc {
    s16  nEntry;                // 0x00  } its texture or picture: entry nEntry of the UI file's table
    s16  nTable;                // 0x02  } nTable (-1: none)
    u8   unk4[4];
    u16  nBankOffset;           // 0x08  added to nEntry to pick a texture's bank in the menus (gFEtmBanks)
    u16  uFlags;                // 0x0A  UIARC_*
    u16  nSegments;             // 0x0C
    u16  nQuarterTurns;         // 0x0E  how far the texture is turned; only the low two bits are used
    GXColor startColor;         // 0x10  the whole arc's color unless it is UIARC_SHADED
    GXColor endColor;           // 0x14
    f32  vTexOffset[2];         // 0x18  added to the texture coordinates
    f32  vInnerRadii[2];        // 0x20  across and down, as fractions of vOuterRadii; only for UIARC_RING
    f32  vOuterRadii[2];        // 0x28  across and down
    f32  fStartAngle;           // 0x30
    f32  fEndAngle;             // 0x34
} UIArc;

// UIArc.uFlags
#define UIARC_RING        0x1   // has a hole, vInnerRadii; else it is filled to its middle
#define UIARC_KEEP_COLORS 0x2   // UIARC_WHITE does not count
#define UIARC_WHITE       0x4   // white, with only its colors' alpha
#define UIARC_FULL_CIRCLE 0x10  // from 0 to 360 degrees, whatever its angles
#define UIARC_SHADED      0x20  // from startColor at its start to endColor at its end

// What a screen's script can send an arc (UIArc_ProcessMessage).
typedef enum UIArcMessage {
    UIARC_SET_INNER_RADII = 1,
    UIARC_SET_OUTER_RADII = 2,
    UIARC_SET_START_ANGLE = 3,
    UIARC_SET_END_ANGLE = 4,
    UIARC_SET_TEXTURE_OFFSET = 5,
    UIARC_SET_START_COLOR = 6,      // red, green, blue, alpha
    UIARC_SET_END_COLOR = 7,        // the same
    UIARC_SET_NUM_SEGMENTS = 8,
    UIARC_SET_TEXTURE_TURN = 11,    // degrees, cut to quarter turns
    UIARC_IGNORED_12 = 12,
    UIARC_IGNORED_13 = 13,
    UIARC_IGNORED_14 = 14,
} UIArcMessage;

// A text on a menu UI screen (uiText.c), as the screen's file holds it. Places and sizes are in the UI's
// units, a 512 x 448 screen.
typedef struct UIText {
    s32  nTextOffset;           // 0x00  where its string (a MsgString) is, as an offset from the element
    s16  nFont;                 // 0x04  its font (FO_SetCurrentFont)
    u8   unk6[2];
    s16  nColor;                // 0x08  an entry of the front end's color table, or -1: vColor
    s16  nUnreadColorHigh;      // 0x0A  the high half of the number nColor was set from
    s16  uFlags;                // 0x0C  UITEXT_*
    s16  nMenuValue;            // 0x0E  a number the screen's script keeps with the text
    u8   vColor[4];             // 0x10  red, green, blue, alpha
    u8   vShadowColor[4];       // 0x14
    f32  vPosition[3];          // 0x18  (z is not used)
    f32  fShadowX;              // 0x24  } how far the shadow is moved from the text, right and down
    f32  fShadowY;              // 0x28  }
    u8   unk2C[4];
    f32  fBoxWidth;             // 0x30  } the box it is word-wrapped in, from vPosition; each side
    f32  fBoxHeight;            // 0x34  } counts only with its flag
} UIText;

// UIText.uFlags. Text that is not turned, centered or right-aligned has its left edge on its place.
#define UITEXT_CENTERED       0x1
#define UITEXT_RIGHT_ALIGNED  0x2
#define UITEXT_ALIGNMENT_MASK 0x3
#define UITEXT_SHADOW         0x10
#define UITEXT_BOX_WIDTH      0x100
#define UITEXT_BOX_HEIGHT     0x200

// What a screen's script can send a text (UIText_ProcessMessage).
typedef enum UITextMessage {
    UITEXT_SET_COLOR = 0,           // red, green, blue, alpha
    UITEXT_SET_SHADOW_COLOR = 1,    // the same
    UITEXT_SET_STRING = 3,          // a MsgString
    UITEXT_GET_STRING = 4,
    UITEXT_SET_ALIGNMENT = 5,       // a UITextAlignment
    UITEXT_SET_POSITION = 6,        // x, y, z
    UITEXT_SET_TABLE_COLOR = 8,     // nColor in the low half, nUnreadColorHigh in the high half
    UITEXT_SET_MENU_VALUE = 16,
    UITEXT_GET_MENU_VALUE = 17,
    UITEXT_SET_BOX_WIDTH = 18,      // whole numbers, these four
    UITEXT_SET_BOX_HEIGHT = 19,
    UITEXT_GET_BOX_WIDTH = 20,
    UITEXT_GET_BOX_HEIGHT = 21,
} UITextMessage;

// UITEXT_SET_ALIGNMENT's value; any other aligns the text left.
typedef enum UITextAlignment {
    UITEXT_ALIGN_CENTER = 0,
    UITEXT_ALIGN_RIGHT = 1,
} UITextAlignment;

// The menu UI's commands go to one of these, by the session's game type (uiProcessInterface.c's
// UI_RunGameMessage): each runs the handler for message nMsg of its table.
void FE_RunGameMessage(int nMsg, MsgArg* pArgs, MsgArg* pResult);    // the menus (FE_MessageTable.c)
void IG_RunGameMessage(int nMsg, MsgArg* pArgs, MsgArg* pResult);    // a round (GameUICommands.c)
void Startup_RunGameMessage(int nMsg, MsgArg* pArgs, MsgArg* pResult);    // start-up (StartupMessages.c)
void Startup_InitGameMessages(void);

void GM_vGetDiscChangeStatus(MsgArg* pArgs, MsgArg* pResult);  // FE_MessageTable.c; start-up's message 22 too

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
struct MC_ArgsMemoryRequiredT;      // core/memcard.h
s32  MC_CallActionFnMemoryRequired(struct MC_ArgsMemoryRequiredT* pArgs);

extern u8 gbUnreadPausedWithoutScoreCard;   // set by the pause handler (GameUICommands.c GM_vPauseGame)
extern u8 gbUICloseRequested;         // (uiProcessInterface.c) FEgolferanim.c's FE_IsGolferRenderAllowed
                                      // tests it

// One level of the menu UI's transform stack (uiTransform.c): the transform of a control and of all the
// controls it is in.
typedef struct UITransform {
    f32      m[4][4];           // 0x00  row 3 is the translation
    UISColorVectorT colorScale; // 0x40  the color multiplier of the innermost control
    f32      vColorAdd[3];      // 0x50  red, green and blue to add, of the innermost control
    f32      fAlphaAdd;         // 0x5C  alpha to add: the controls' sum
    f32      fAngle;            // 0x60  the turn about z, radians: the controls' sum
    f32      fPivotX;           // 0x64  } the pivots' sum
    f32      fPivotY;           // 0x68  }
    f32      fScaleX;           // 0x6C  } the scales' product
    f32      fScaleY;           // 0x70  }
    f32      fUnreadMoveX;      // 0x74  } the moves' sum
    f32      fUnreadMoveY;      // 0x78  }
} UITransform;
LAYOUT_ASSERT(UITransform, 0x7C);

#define UITRANSFORM_MAX_LEVELS 8

typedef struct UITransformStack {
    s32         nTop;           // 0x0  the current level
    UITransform aLevels[UITRANSFORM_MAX_LEVELS];    // 0x4  level 0 is under every control
} UITransformStack;
LAYOUT_ASSERT(UITransformStack, 0x3E4);

// The perspective view the menu UI is drawn in.
typedef struct UIViewParams {
    f32 fFieldOfView;           // 0x0  radians
    f32 fTanHalfFieldOfView;    // 0x4
    f32 fDistance;              // 0x8  from the eye to the screen, in the UI's units
} UIViewParams;
LAYOUT_ASSERT(UIViewParams, 0xC);

// uiTransform.c
UITransform* UITransform_GetCurrent(void);
void UITransform_ProcessActionCallback(UISTransformAction action, UISTransformT* pTransform);
void UITransform_Init(void);
UIViewParams* UITransform_GetViewParams(void);
void UITransform_Shutdown(void);

// The studio's message handlers the front end registers (uiProcessInterface.c UI_OpenInterface).
// uiText.c, uiArc.c
void UIText_ProcessMessage(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn);
void UIText_SetFontDrawAtOnce(void);
void UIText_SetFontDrawQueued(void);
void UIArc_ProcessMessage(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn);

// uiProcessInterface.c: start the front end with the UI set szSet ("frontend", "ingame" or
// "startup").
FrontEnd* UI_OpenInterface(char* szSet);
// uiProcessInterface.c: run the UI once a frame and draw it (gomainloop.c passes 1 to both).
void UI_UpdateInterface(u32 nTicks);
void UI_DrawInterface(s32 nTicks);
void UI_vInitModule(void);
void UI_vCloseModule(void);
u8   UI_IsClosed(void);
void UI_SendPendingMessages(void);
void UI_ExitFade(void);

// uiProcessInterface.c: the texture bank of a UI name: 0 for every name in start-up; after that 1 in a
// lesson and -1 (none) outside one for a name starting "tu", 0 for the rest.
int UI_GetTextureBankIndex(const char* szName);
void UI_SetControllerEnabled(s32 nController, s32 bEnabled);
void UI_RefreshFileEntries(void);

// uiPicture.c: the pictures in the UI file's picture table; nEntry is an entry of it.
UIFileEntry* UI_DecodeEntryPicture(int nEntry);
void UI_MarkEntryPictureForFree(int nEntry);
void UI_FreeMarkedEntryPictures(void);
void UI_FreeAllEntryPictures(void);

// fake match: never called. Stands in for a function EA's header likely had: every file that
// includes this one and has 1.0f among its float constants has it first.
static f32 FrontEnd_StrippedFn(f32 x) {
    return x + 1.0f;
}

#endif
