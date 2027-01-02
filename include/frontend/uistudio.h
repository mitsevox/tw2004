#ifndef FRONTEND_UISTUDIO_H
#define FRONTEND_UISTUDIO_H

// EA's UI Studio library: the runtime the menu screens are built on. It keeps the loaded screens, a stack of
// pending actions, and "rate functions" that move a screen variable towards a target over a set time. The
// comments in UIStudio.c and UISUtils.c call a control (UISControlT) a node.

#include "game_types.h"
#include "platform.h"
#include "frontend/uisvec.h"

// The game's callback for the library's errors (bAssert 1) and warnings (bAssert 0): where in the
// library's source the problem was found, and its message.
typedef void UISRuntimeErrorFncT(u8 bAssert, const char* szFile, s32 iLine, const char* szError);

extern UISRuntimeErrorFncT* RuntimeErrorFnc;

// The actions the library queues on its action stack (UISAddThreadAction) and what it reads from
// their UISThreadGroupInfoT.
typedef enum {
    UISThreadAction_Load = 0,               // load a screen: ScreenInfo, with its parent
    UISThreadAction_Unload = 1,             // unload a screen: ScreenInfo, with iRetVal
    UISThreadAction_Update = 2,             // send UISEVENT_UPDATE to every screen: GenericInfo
    UISThreadAction_ScreenActivate = 3,     // make a screen the current one: ScreenInfo
    UISThreadAction_ScreenDeactivate = 4,   // nothing queues it
    UISThreadAction_ControlActivate = 5,    // switch a control on: ActivateInfo
    UISThreadAction_ControlDeactivate = 6,  // switch a control off: ActivateInfo
    UISThreadAction_ProcessEvent = 7,       // send an event to the current screen: MessageInfo
    UISThreadAction_MoveScreen = 8,         // move a screen in the drawing order: ScreenInfo, with iDir
    UISThreadAction_HINT = 9,               // send a hint to every screen: GenericInfo
} UISThreadActionT;

// The library's own events are negative.
enum {
    UISEVENT_SCREEN_LOAD = -2,      // the screen is loaded, or loaded again: with the load's arguments
    UISEVENT_SCREEN_UNLOAD = -3,    // the screen is about to be unloaded
    UISEVENT_SCREEN_ACTIVATE = -4,  // the screen is now the current one
    UISEVENT_SCREEN_DEACTIVATE = -5,  // to the current screen, before a screen is made the current one
    UISEVENT_CONTROL_ACTIVATE = -6,  // a control is switched on: with iDir and its place in a list
    UISEVENT_CONTROL_DEACTIVATE = -7,  // a control is switched off: with the same
    UISEVENT_UPDATE = -8,           // a script asked for it (UIS_UPDATESCREENS); screens waiting to be
                                    // unloaded do not get it
    UISEVENT_SCREEN_PATCHED = -9,   // the screen's file is ready, before its UISEVENT_SCREEN_LOAD
    UISEVENT_IDLE = -10,            // each time the game calls UISIdleProcess
    UISEVENT_UNSENT = -11,          // the library never sends it, but lets it reach a switched-off control
    UISEVENT_RATEFNC_DONE = -14,    // a rate function without an end script is finished: with its ID
};

#define UISSCREEN_NONE 0xFFFF       // as a screen's GroupID and ScreenID: no screen

// A script names a screen with one word, its GroupID in the low half and its ScreenID in the high half.
#define UISSCREEN_THIS 0xFFFF       // as the GroupID there: the script's own screen, for UIS_UNLOAD_SCREEN
                                    // and UIS_SET_SCREEN_ACTIVE
#define UISPACKID_NONE 0xFFFFFFFF   // no screen: UIS_GOTONEXTSCREEN then loads nothing

#define UISSCREEN_ALL_CONTROLLERS (-1)  // as a screen's ControllerDisable: it ignores every controller

// What UISUpdateVisibility's target is.
enum {
    UISVISIBILITY_LAYER = 7,
    UISVISIBILITY_CONTROL = 8,
};

// A rate function's State.
enum {
    UISRATE_LOAD = 0,               // just loaded, not run yet
    UISRATE_UNLOAD = 1,             // finished, to be dropped
    UISRATE_ACTIVE = 2,             // running
};

// What the transform callback is asked to do: Init and Shutdown by _ParseTransforms, Push and Pop by
// _ParseObjects.
typedef enum UISTransformAction_t {
    UISTransformInit = 0,
    UISTransformPush = 1,
    UISTransformPop = 2,
    UISTransformShutdown = 3,
} UISTransformAction;

// What UISStackProcess (and UISExecuteFnc) return.
enum {
    UISPROCESS_CONTINUE = 0,
    UIS_PROCESSSUBONLY = 1,
    UISPROCESS_HARDABORT = 2,
    UISPROCESS_DOMODAL = 3,
};

// The control info float a rate function drives (UISGetActionPtrValue).
enum {
    UIS_ACTION_NONE = 0,            // none: it only runs its script
    UIS_ACTION_ROTATION_X = 16,
    UIS_ACTION_ROTATION_Y = 17,
    UIS_ACTION_ROTATION_Z = 18,
    UIS_ACTION_TRANSLATE_X = 19,
    UIS_ACTION_TRANSLATE_Y = 20,
    UIS_ACTION_TRANSLATE_Z = 21,
    UIS_ACTION_SCALE_X = 22,
    UIS_ACTION_SCALE_Y = 23,
    UIS_ACTION_SCALE_Z = 24,
    UIS_ACTION_PIVOT_X = 25,
    UIS_ACTION_PIVOT_Y = 26,
    UIS_ACTION_PIVOT_Z = 27,
    UIS_ACTION_ADD_ALPHA = 32,
    UIS_ACTION_ADD_RED = 33,
    UIS_ACTION_ADD_GREEN = 34,
    UIS_ACTION_ADD_BLUE = 35,
    UIS_ACTION_MULTIPLY_ALPHA = 36,
    UIS_ACTION_MULTIPLY_RED = 37,
    UIS_ACTION_MULTIPLY_GREEN = 38,
    UIS_ACTION_MULTIPLY_BLUE = 39,
};

// The script interpreter's opcodes (UISStack.c).
typedef enum {
    UIS_NOOP = 1,
    UIS_LOAD_SCREEN = 2,
    UIS_UNLOAD_SCREEN = 3,
    UIS_LOAD_RATEFNC = 6,
    UIS_UNLOAD_RATEFNC = 7,
    UIS_SET_SCREEN_ACTIVE = 8,
    UIS_SET_CONTROL_ACTIVE = 9,
    UIS_PROCESS_OBJECT = 10,
    UIS_SEND_MESSAGE = 11,
    UIS_PROCESS_EVENT = 12,
    UIS_BASE_ADDR = 13,
    UIS_STRNCPY = 14,
    UIS_PUSH_STR = 15,
    UIS_PUSH_INT = 16,
    UIS_PUSH_FLT = 17,
    UIS_CAST_INT = 18,
    UIS_CAST_FLT = 19,
    UIS_CAST_INT_1 = 20,
    UIS_CAST_FLT_1 = 21,
    UIS_GET_D = 24,
    UIS_PUT_D = 25,
    UIS_GET_S = 26,
    UIS_PUT_S = 27,
    UIS_BAND = 28,
    UIS_BOR = 29,
    UIS_BNEG = 30,
    UIS_LAND = 31,
    UIS_LOR = 32,
    UIS_LNOT = 33,
    UIS_ABS = 34,
    UIS_ABS_F = 35,
    UIS_NEG = 36,
    UIS_ADD = 37,
    UIS_SUB = 38,
    UIS_MUL = 39,
    UIS_DIV = 40,
    UIS_NEG_F = 41,
    UIS_ADD_F = 42,
    UIS_SUB_F = 43,
    UIS_MUL_F = 44,
    UIS_DIV_F = 45,
    UIS_INC = 46,
    UIS_DEC = 47,
    UIS_INC_F = 48,
    UIS_DEC_F = 49,
    UIS_GE = 50,
    UIS_LE = 51,
    UIS_GT = 52,
    UIS_LT = 53,
    UIS_EQ = 54,
    UIS_NE = 55,
    UIS_GE_F = 56,
    UIS_LE_F = 57,
    UIS_GT_F = 58,
    UIS_LT_F = 59,
    UIS_EQ_F = 60,
    UIS_NE_F = 61,
    UIS_BRA_TRUE = 62,
    UIS_BRA_FALSE = 63,
    UIS_JUMP = 64,
    UIS_PUSH = 65,
    UIS_POP = 66,
    UIS_CALL = 67,
    UIS_RET = 68,
    UIS_GOTONEXTSCREEN = 69,
    UIS_DEACTIVECONTROL = 70,
    UIS_ACTIVECONTROL = 71,
    UIS_ACTIVEPARENTSCREEN = 72,
    UIS_STR_GETLENTGH = 73,
    UIS_STR_GETCHAR = 74,
    UIS_STR_SETCHAR = 75,
    UIS_STR_FORMAT = 76,
    UIS_UPDATESCREENS = 77,
    UIS_MAPLINE_DEBUGONLY = 78,
    UIS_EVENTSON = 79,
    UIS_EVENTSOFF = 80,
    UIS_DOMODAL = 81,
    UIS_SWAPSTACK = 82,
    UIS_PRINT_DEBUGONLY = 83,
    UIS_SET_SCREEN_OBJECT = 84,
    UIS_GET_D_THIS = 85,
    UIS_PUT_D_THIS = 86,
    UIS_CALOFFSET_THIS = 87,
    UIS_ADVRATEFNC = 88,
    UIS_VISIBILITY_CHANGE = 89,
    UIS_MOD = 90,
    UIS_GET_ELEMENT_S = 91,
    UIS_PUT_ELEMENT_S = 92,
    UIS_GET_ELEMENT_D = 93,
    UIS_PUT_ELEMENT_D = 94,
    UIS_GET_ELEMENT_D_THIS = 95,
    UIS_PUT_ELEMENT_D_THIS = 96,
    UIS_GET_ELEMENT_ADDR = 97,
    UIS_PUT_ELEMENT_ADDR = 98,
    UIS_PUSH_MULTIPLE = 99,
    UIS_POP_MULTIPLE = 100,
    UIS_COPY_MULTIPLE = 101,
    UIS_FILL_ARRAY_S = 102,
    UIS_FILL_ARRAY_D = 103,
    UIS_FILL_ARRAY_D_THIS = 104,
    UIS_ADDR_S = 105,
    UIS_ADDR_D = 106,
    UIS_ADDR_D_THIS = 107,
    UIS_ADDR_ELEMENT_S = 108,
    UIS_ADDR_ELEMENT_D = 109,
    UIS_ADDR_ELEMENT_D_THIS = 110,
    UIS_PATCH_STRING = 111,
    UIS_DOMODAL_PARAMS = 112,
    UIS_LOAD_SCREEN_PARAMS = 113,
    UIS_MOVE_SCREEN = 114,
    UIS_IS_TIMER_LOADED = 115,
    UIS_ENABLE_CONTROLLER = 116,
    UIS_IS_CONTROLLER_ENABLED = 117,
    UIS_HINT = 118,
    UIS_ISINGROUP = 119,
    UIS_GET_ACTIVE_SCREEN = 120,
    UIS_STR_GETSIZE = 121,
    UIS_STR_TOUPPER = 122,
    UIS_STR_TOLOWER = 123,
    UIS_STR_REPLACE = 124,
    UIS_SCREEN_DRAW_DEBUG = 125,
    UIS_ACTIVATE_CONTROL = 126,
} UISStackOpCode;

// A text buffer the studio formats into and reads from (UISStringFormat, UISSprintf); a screen
// file's string table (Strings) holds them too.
typedef struct UISString_t {
    u32 ID;                         // 0x00
    u32 length;                     // 0x04: the most characters the library puts before the final 0
    char* ptr;                      // 0x08
} UISStringT;
LAYOUT_ASSERT(UISStringT, 0xC);

typedef struct UISArray_t {
    u32 nDimensions;                // 0x00
    u32 Size[1];                    // 0x04
} UISArrayT;

// A word of a call's arguments: UISSprintf reads them by its format string.
typedef union UISParam_t {
    f32 fValue;
    f32* pfValue;
    s32 iValue;
    s32* piValue;
    UISStringT* strAddr;
    UISArrayT* pArray;
    u32 u;                          // the word read unsigned
} UISParamT;

typedef struct UISVector_t {
    f32 x;                          // 0x00
    f32 y;                          // 0x04
    f32 z;                          // 0x08
} UISVectorT;

// The callbacks the game hands the studio (uiProcessInterface.c sets them).
// The game's UI_RunGameMessage: command MessageID of a screen, with nParam arguments at pParam and the
// place for its answer.
typedef void UISMessageFncT(s32 MessageID, s32 idxGrp, s32 idxScreen, u32 nParam, void* pParam,
                            void* pReturn);
// Returns the screen's file; the library patches it (the game's UI_ResLoad, which ignores the group).
typedef void* UISResLoadFncT(u16 Group, u16 Screen);
typedef void UISResUnloadFncT(u16 Group, u16 Screen, void* pData);
// Never set.
typedef UISVectorT UISLocalizeFncT();
// Would hear of each screen that becomes the current one. Never set.
typedef void UISScreenActivatedFncT(u16 uGroup, u16 uScreen);
// Given a text by a screen's script.
typedef void UISScreenDrawDebugFncT(u16 Group, u16 Screen, const char* szText);
// The table at UISInfoT.Plugins: pObjData is the handler's variable in the screen file, ProcessID the
// message, then nParam arguments at pParam and the place for the answer, both NULL for most of the
// studio's own messages.
typedef void UISPluginFncT(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn);

// The messages the studio itself sends the handlers; a screen's script sends the rest
// (UIS_PROCESS_OBJECT), each handler's own.
typedef enum UISPluginMessage {
    UISPLUGIN_SET_VISIBILITY = -4,  // one argument, whether the control is shown now; never sent, as
                                    // UISUpdateVisibility never finds its control
    UISPLUGIN_SHUTDOWN = -3,        // the screen unloads
    UISPLUGIN_DRAW = -2,
    UISPLUGIN_INITIALIZE = -1,      // the screen has loaded
} UISPluginMessage;

typedef struct UISPlugin_t {
    UISPluginFncT* pFnc;            // 0x00
} UISPluginT;

// What a UISMapT handles, in its ControlIndex. With neither bit set, it is an event of a control this one
// links to, whose index is in the UISMAP_CONTROL_MASK bits.
#define UISMAP_EVENT 0x8000         // an event sent to the control itself
#define UISMAP_HINT 0x4000          // a hint
#define UISMAP_CONTROL_MASK 0x2FFF

#define UISMAP_LINK 0xFFFF          // as a UISMapT's EventID: no handler, but a link to another control
#define UISOBJ_LINK 0xFFFF          // as a UISObjT's PluginIndex: no plugin, but a link to another control

// A handler a screen control has for an event (8 bytes; UISUtils.c looks them up).
typedef struct UISMap_t {
    u16 ControlIndex;               // 0x00: UISMAP_EVENT, UISMAP_HINT or a control's index
    u16 EventID;                    // 0x02: the event or hint it handles; UISMAP_LINK: a link to control
                                    //       nNode
    union {
        u8* pFnc;                   //       the script it runs (UISExecuteFnc starts the interpreter on it)
        u32 nNode;                  //       the linked control
    };                              // 0x04
} UISMapT;

// How a control is placed and colored. The transform callback gets it with UISTransformInit as the control's
// screen loads, UISTransformPush and UISTransformPop before and after the control is drawn, and
// UISTransformShutdown as the screen unloads.
typedef struct UISTransform_t {
    UISVectorT Offset;              // 0x00
    UISVectorT Pivot;               // 0x0C
    UISVectorT Rotation;            // 0x18
    UISVectorT Scale;               // 0x24
    void* pGlobalInfo;              // 0x30
    UISColorVectorT MultiplerFactor;  // 0x34
    UISColorVectorT AdditiveFactor;   // 0x44
} UISTransformT;
LAYOUT_ASSERT(UISTransformT, 0x54);

// The game's UITransform_ProcessActionCallback.
typedef void UISTransformFncT(UISTransformAction action, UISTransformT* pTransform);

// A control's drawing values (UIStudio.c). _ParseObjects multiplies Transform.MultiplerFactor
// into the studio's _MultiplerColorFactor and adds Transform.AdditiveFactor to _AdditiveColorFactor
// while it draws the control's children; a rate function drives one of the floats
// (UISGetActionPtrValue picks it).
typedef struct UISControlInfo_t {
    u32 IsVisible;                  // 0x00: whether the control, with what it links to, is drawn
    u32 IsEnabled;                  // 0x04: whether it is switched on: without it, only some of the studio's
                                    //       own events reach the control (_ParseMaps)
    UISTransformT Transform;        // 0x08: UISInfoT.pTransformFnc gets a pointer to it
    s32 idxFocusChild;              // 0x5C
    u32 CanHandleMessages;          // 0x60: without it, the same
} UISControlInfoT;
LAYOUT_ASSERT(UISControlInfoT, 0x64);

// An object of a control's layer or of a screen file's static list (8 bytes): a call to one of
// the studio's handlers with a variable of the screen file, or a link to another control.
typedef struct UISObj_t {
    u16 PluginIndex;                // 0x00: index into UISInfoT.Plugins; UISOBJ_LINK: a link to
                                    //       control nNode
    s16 bInitialized;               // 0x02: whether the object is set up now (_ParseInitialize); once set,
                                    //       a static object's stays 1
    union {
        u32* pData;                 //       a word that holds the handler's variable as an
                                    //       offset into the screen file
        u32 nNode;                  //       the linked control
    };                              // 0x04
} UISObjT;
LAYOUT_ASSERT(UISObjT, 8);

typedef struct UISLayerInfo_t {
    u32 IsVisible;                  // 0x00: whether the layer's objects are drawn
} UISLayerInfoT;
LAYOUT_ASSERT(UISLayerInfoT, 4);

// A layer of objects in a control.
typedef struct UISLayer_t {
    UISLayerInfoT* pLayerInfo;      // 0x00
    u32 NumObjs;                    // 0x04
    UISObjT* Objs;                  // 0x08
} UISLayerT;

// A control of a loaded screen (0x14 bytes).
typedef struct UISControl_t {
    UISControlInfoT* pControlInfo;  // 0x00
    u32 NumLayers;                  // 0x04
    UISLayerT** Layers;             // 0x08
    u32 NumMaps;                    // 0x0C
    UISMapT* Maps;                  // 0x10: one with EventID UISMAP_LINK links to control nNode
} UISControlT;
LAYOUT_ASSERT(UISControlT, 0x14);

// A loaded screen file (what the load callback returns; also the global script's file): its
// controls, control 0 first, and a list of objects run before the controls. Its pointer fields
// hold offsets from the file's start until PatchScrData patches them.
typedef struct UISScrData_t {
    u32 NumControls;                // 0x00
    UISControlT* Controls;          // 0x04
    u32 NumStrings;                 // 0x08
    UISStringT* Strings;            // 0x0C
    u32 NumPatchStrings;            // 0x10
    u32* StringPatchTable;          // 0x14: file offsets of words that name a Strings entry
    u32 NumStaticObjects;           // 0x18
    UISObjT* StaticObjects;         // 0x1C
} UISScrDataT;

// A loaded screen (0x14 bytes, in the studio's screen table; the global script is one too).
typedef struct UISScreen_t {
    u32 ControllerDisable;          // 0x00: one bit per controller the screen ignores
    u16 GroupID;                    // 0x04: the screen's group ID
    u16 ScreenID;                   // 0x06: its ID within the group
    u16 ParentGroupID;              // 0x08: with ParentScreenID, the screen made current when this
    u16 ParentScreenID;             // 0x0A: one is unloaded (UISInternalUnloadScreen)
    s32 bWaitingToBeUnloaded;       // 0x0C: set while the screen waits to be unloaded
    UISScrDataT* pScrData;          // 0x10: what the load callback returned; the unload callback gets it
} UISScreenT;
LAYOUT_ASSERT(UISScreenT, 0x14);

// The info words of an action (16 bytes): which of the four views it uses depends on the action.
typedef struct UISThreadGroupInfoMessage_t {
    u32 Message;                    // 0x00
    u32 Controller;                 // 0x04
    u32 pad1;                       // 0x08
    u32 pad2;                       // 0x0C
} UISThreadGroupInfoMessageT;

// A list of controls in a screen file.
typedef struct UISControlList_t {
    s32 nList;                      // 0x00: how many offsets follow
    s32 ThisObject;                 // 0x04: nothing reads it
    s32 Offsets[1];                 // 0x08: each control's UISControlInfoT, from the file's start
} UISControlListT;

typedef struct UISThreadGroupInfoActivate_t {
    s16 iDir;                       // 0x00: a word from the script that asked, given to the scripts
                                    //       UISInternalActivateControl runs
    s16 iProcessed;                 // 0x02: set once the action has run
    UISControlListT* pTableEntry;   // 0x04: the list the control was picked from, or NULL
    UISControlInfoT* pControlInfo;  // 0x08
    u16 ScreenID;                   // 0x0C
    u16 GroupID;                    // 0x0E
} UISThreadGroupInfoActivateT;

typedef struct UISThreadGroupInfoScreen_t {
    u16 GroupID;                    // 0x00: with ScreenID, the screen it is about
    u16 ScreenID;                   // 0x02
    u16 ParentGroupID;              // 0x04: with ParentScreenID, the parent of a screen to load
    u16 ParentScreenID;             // 0x06
    u32 iRetVal;                    // 0x08: what an unloaded screen answers the script that waits for it
    s32 iDir;                       // 0x0C: how many places to move a screen, and which way
} UISThreadGroupInfoScreenT;

typedef struct UISThreadGroupInfoGeneric_t {
    u32 Data[4];                    // 0x00: [0] is the hint, or the controller UISEVENT_UPDATE is
                                    //       sent as
} UISThreadGroupInfoGenericT;

// UISAddThreadAction copies all of it.
typedef union {
    UISThreadGroupInfoMessageT MessageInfo;
    UISThreadGroupInfoActivateT ActivateInfo;
    UISThreadGroupInfoScreenT ScreenInfo;
    UISThreadGroupInfoGenericT GenericInfo;
} UISThreadGroupInfoT;

typedef struct UISAnimateData_t {
    u32 iType;                      // 0x00 (0x20): which of pSubControlInfo's floats it drives, a
                                    //       UIS_ACTION_ value (UISGetActionPtrValue)
    f32 fEndValue;                  // 0x04 (0x24): the value it moves towards
    f32 fStepValue;                 // 0x08 (0x28): the change per tick
    u8* pEndFnc;                    // 0x0C (0x2C): a script run when the target is reached (NULL:
                                    //       the first control's script for UISEVENT_RATEFNC_DONE)
    UISControlInfoT* pSubControlInfo;  // 0x10 (0x30): the control the variable belongs to
} UISAnimateDataT;

// A rate function: moves one float of a control towards a target, a step every MSRate ms, or only
// runs a script that often.
typedef struct UISRateFnc_t {
    u32 RateFncID;                  // 0x00: the rate function's ID
    u8* pFnc;                       // 0x04: a script run each step (_ParseRateFncs); it can scale the
                                    //       step. NULL for none
    u32 MSCount;                    // 0x08: ms run so far
    u32 MSLastCount;                // 0x0C: ms stepped so far
    u32 MSRate;                     // 0x10: ms per step: the studio's MSPerTick for one that moves a
                                    //       float, the script's own rate for one that only runs a
                                    //       script; 0: never steps
    u32 State;                      // 0x14: a UISRATE_ value
    UISControlInfoT* pControlInfo;  // 0x18: the control info its scripts run with (UISExecuteFnc); with
                                    //       RateFncID, what a rate function is looked up by
    UISScreenT* pScreen;            // 0x1C: the screen it belongs to
    UISAnimateDataT AnimationData;  // 0x20
} UISRateFncT;
LAYOUT_ASSERT(UISRateFncT, 0x34);

// A block of words the studio hands out (UISInit sets pStackStart, pStackCurrent and pStack to its
// start). It is also where the script interpreter (UISStackProcess) is in a screen's script:
// UISExecuteFnc pushes a call's words on it and hands it to the interpreter as its frame.
typedef struct UISStackInfo_t {
    s32* pStackStart;               // 0x00: the start
    s32* pStackCurrent;             // 0x04
    s32* pStackEnd;                 // 0x08: the end
    s32* pStack;                    // 0x0C: the value stack's top, the next free word
    u8* pPC;                        // 0x10: the next opcode byte
} UISStackInfoT;
LAYOUT_ASSERT(UISStackInfoT, 0x14);

// A 0x28-byte entry of UISInfoT.ModalStack; the last one in use names the current screen. It keeps
// a paused script: UISInternalUnloadModal restores the frame and runs it on when the screen it
// names is done.
typedef struct UISModalStack_t {
    UISStackInfoT StackState;       // 0x00: a copy of *pRestoreState, taken when the script paused
    UISControlInfoT* pControlInfo;  // 0x14: the control whose script paused
    UISScreenT* pScreen;            // 0x18: the screen whose script paused; UISMoveScreenDrawPosition
                                    //       keeps it pointing at the same screen when screens move
    s32* pRestoreStack;             // 0x1C: where the paused script's words start on the stack, whose
                                    //       top goes back there when the script ends
    UISStackInfoT* pRestoreState;   // 0x20: the live frame
    u16 ScreenID;                   // 0x24: with GroupID, the screen the script waits for
    u16 GroupID;                    // 0x26
} UISModalStackT;
LAYOUT_ASSERT(UISModalStackT, 0x28);

typedef struct UISLocalThreadInfo_t {
    s32* pBeginParams;              // 0x00: the first action; the stack grows down from here
    s32* pCurrentParams;            // 0x04: the next free word (UISAddThreadAction)
    s32** ppEndParams;              // 0x08: points at EventStack.pStackCurrent; nothing reads it
} UISLocalThreadInfoT;

// The bits of UISInfoT.CriticalRegions.
#define UISINFO_RUNNING_ACTIONS 1   // the action stack is being run: it is not run again from inside
#define UISINFO_SENDING_EVENT 2     // an event or a hint is being sent to a screen
#define UISINFO_RUNNING_RATEFNCS 4  // the rate functions are being run, or a screen's are being ended

#define UIS_MAGIC 0x5549535F        // "UIS_", while the studio is set up

// The studio (0xBC bytes). UISInit builds it in one block: this header, then the screen
// table, the plugin table, the rate functions, the modal stack, the global script's screen and
// the two word stacks. UISGetMemSize gives the block's size.
typedef struct UISInfo_t {
    u32 InfoID;                     // 0x00: UIS_MAGIC, cleared when every screen is unloaded
    u32 CriticalRegions;            // 0x04: what the library is in the middle of (UISINFO_ bits)
    u32 MSPerTick;                  // 0x08: a tick's length in ms (the game passes 16)
    UISMessageFncT* pMessageFnc;    // 0x0C: UISRegisterMessageFnc
    UISResUnloadFncT* pShutdownScreenFnc;  // 0x10: never set
    UISResLoadFncT* pLoadFnc;       // 0x14: UISRegisterResourceFncs
    UISResUnloadFncT* pUnloadFnc;   // 0x18: UISRegisterResourceFncs
    UISTransformFncT* pTransformFnc;  // 0x1C: UISRegisterTransformFncs
    UISLocalizeFncT* pLocalizeFnc;  // 0x20: never set
    UISScreenActivatedFncT* pScreenActivatedFnc;  // 0x24: never set
    UISScreenDrawDebugFncT* pScreenDrawDebugFnc;  // 0x28: UISRegisterScreenDrawDebugFnc
    u32 ActiveScreenIdx;            // 0x2C: index into Screens, -1 for none
    u32 MaxScreens;                 // 0x30
    u32 NumScreens;                 // 0x34
    UISScreenT* Screens;            // 0x38
    UISScreenT* pGlobalScript;      // 0x3C: the global script, kept as a screen: its IDs are
                                    //       UISSCREEN_NONE, its pScrData the file (UISSetGlobalScript)
    u32 MaxPlugins;                 // 0x40
    u32 NumPlugins;                 // 0x44
    UISPluginT* Plugins;            // 0x48: filled by UISRegisterPluginFnc
    u32 MaxRateFncs;                // 0x4C
    s32 NumRateFncs;                // 0x50: rate functions in use
    UISRateFncT* RateFncs;          // 0x54
    u32 MaxModals;                  // 0x58
    u32 NumModals;                  // 0x5C: entries in use in ModalStack
    UISModalStackT* ModalStack;     // 0x60
    UISStackInfoT EventStack;       // 0x64: scripts' words grow up from its start, queued actions
                                    //       (ThreadInfo) down from its end
    UISStackInfoT RateStack;        // 0x78: the rate functions' scripts run on it
    UISColorVectorT MultiplerFactor;  // 0x8C
    UISColorVectorT AdditiveFactor;   // 0x9C
    UISLocalThreadInfoT ThreadInfo;   // 0xAC
    u32 bShuttingDown;              // 0xB8: set while UISShutdown unloads every screen
} UISInfoT;
LAYOUT_ASSERT(UISInfoT, 0xBC);

// UISActionProcess.c
void UISProcessThreadAction(UISInfoT* pInfo, u8 bControlEventsOnly);
s32 UISThreadProcessHints(UISInfoT* pInfo, u16 GroupID, u16 ScreenID);
void UISAddThreadAction(s16 GroupID, s16 ScreenID, UISInfoT* pInfo, UISThreadActionT Action,
                        UISThreadGroupInfoT* pInputThreadInfo, s32 nParms, const s32* pParms);

// UISError.c
void UISRegisterRuntimeErrorFnc(UISRuntimeErrorFncT* pRuntimeErrorFnc);

// UISEvent.c
void UISRemoveUnNessaryRateFncs(UISInfoT* pInfo);
void UISUnloadRateFnc(UISInfoT* pInfo, UISControlInfoT* pControlInfo, u32 RateFncID);
void UISLoadRateFnc(UISInfoT* pInfo, UISScreenT* pScreen, UISControlInfoT* pControlInfo, u32 RateFncID,
                    u8* pFnc, u32 MSRate);
void UISLoadAdvRateFnc(UISInfoT* pInfo, UISScreenT* pScreen, UISControlInfoT* pControlInfo,
                       UISControlInfoT* pSubControlInfo, u32 RateFncID, u8* pEndFnc, u8* pAcelFnc, u32 MSDur,
                       f32 targValue, u32 animType);
u32 UISFindRateFnc(UISInfoT* pInfo, UISControlInfoT* pControlInfo, u32 RateFncID);

// UISStack.c
s8 UISStackProcess(UISInfoT* pInfo, s32* pBeginStack, UISStackInfoT* pStackState, UISScreenT* pScreen,
                   UISControlInfoT* pControlInfo);

// UIStudio.c
void UISUpdateVisibility(UISInfoT* pInfo, UISScreenT* pScreen, s32 targType, void* pTarget,
                         s32 uNewVisibility);
void UISInternalActivateScreen(UISInfoT* pInfo, u8 bActivate, u16 GroupID, u16 ScreenID);
void UISInternalActivateControl(UISInfoT* pInfo, u8 bActivate, s32 iDir, UISControlInfoT* pControlInfo,
                                UISControlListT* pTableEntry, u16 ScreenID, u16 GroupID);
void UISIdleProcess(UISInfoT* pInfo, u32 NumTicks);
void UISDrawObjects(UISInfoT* pInfo, u32 NumTicks);
void UISProcessInternalEvents(UISInfoT* pInfo, UISStackInfoT* pStackInfo, int Channel, u32 Message,
                              u32 nParam, void* pParam, u8 AllScreens);
void UISProcessEvent(UISInfoT* pInfo, s32 Channel, s32 Message, u32 nParam, void* pParam, u8 AllScreens);
void UISGetActiveScreen(UISInfoT* pInfo, u16* pGroupID, u16* pScreenID);
void UISSetScreenActive(UISInfoT* pInfo, u16 GroupID, u16 ScreenID);
u8 UISInternalUnloadScreen(UISInfoT* pInfo, u16 GroupID, u16 ScreenID, s32 iRetVal);
s32 UISLoadScreen(UISInfoT* pInfo, u16 GroupID, u16 ScreenID, u8 nParams, s32* pParams);
u8 UISSetGlobalScript(UISInfoT* pInfo, UISScrDataT* pGlobalScriptData);
s32 UISInternalLoadScreen(UISInfoT* pInfo, u16 GroupID, u16 ScreenID, u16 ParentGroupID, u16 ParentScreenID,
                          u8 nParams, s32* pParams);
void UISRegisterPluginFnc(UISInfoT* pInfo, u32 PluginIndex, UISPluginFncT* pPluginFnc);
void UISRegisterTransformFncs(UISInfoT* pInfo, UISTransformFncT* pTransformFnc);
void UISRegisterResourceFncs(UISInfoT* pInfo, UISResLoadFncT* pLoadFnc, UISResUnloadFncT* pUnloadFnc);
void UISRegisterScreenDrawDebugFnc(UISInfoT* pInfo, UISScreenDrawDebugFncT* pScreenDrawDebugFnc);
void UISRegisterMessageFnc(UISInfoT* pInfo, UISMessageFncT* pMessageFnc);
void UISShutdown(UISInfoT* pInfo);
void UISInit(UISInfoT* pInfo, u32 MaxScreens, u32 MaxPlugins, u32 MaxRateFncs, u32 MaxModals, u32 StackSize,
             u32 RateStackSize, u32 MSPerTick);
u32 UISGetMemSize(u32 MaxScreens, u32 MaxPlugins, u32 MaxRateFncs, u32 MaxModals, u32 StackSize,
                  u32 RateStackSize);

// UISUtils.c
void UISProcessHint(UISInfoT* pInfo, u32 Hint, u32 nParms, s32* pParam);
void UISDoHint(UISInfoT* pInfo, u32 Hint, u32 nParms, s32* pParam);
void UISMoveScreenDrawPosition(UISInfoT* pInfo, u16 GroupID, u16 ScreenID, s32 iDir);
UISControlInfoT* UISFindSiblingEnableControl(UISScreenT* pScreen, UISControlInfoT* pControlInfo);
void UISStringFormat(UISScrDataT* pScrData, UISStringT* pString, UISStringT* pFormatStr, u32 nParam,
                     const UISParamT* pParam);
void UISSetColorAdditive(f32 r, f32 g, f32 b, f32 a);
void UISSetColorMultipler(f32 r, f32 g, f32 b, f32 a);
// Returns a pointer to the float of pControlInfo that Action (a UIS_ACTION_ value) names;
// MultiplerFactor.a for any other value.
f32* UISGetActionPtrValue(u32 Action, UISControlInfoT* pControlInfo);
// Runs a script of the node with info pControlInfo. Returns what UISStackProcess does.
s32 UISExecuteFnc(UISInfoT* pInfo, UISScreenT* pScreen, UISControlInfoT* pControlInfo,
                  UISStackInfoT* pStackInfo, u8* pcEvent, u32 nParam, s32* pParam, u32 nAppend,
                  const s32* pAppend, u8 bUseChannel, s32 Channel, s32* pReturn);
// A node's scripts for an event of a node it links to and for an event of its own; NULL for none. Only the
// low 16 bits of EventID count.
u8* UISFindSubControlEventPC(UISControlT* pControl, u16 idxControl, u32 EventID);
u8* UISFindEventPC(UISControlT* pControl, u32 EventID);
u16 UISFindScreen(UISInfoT* pInfo, u16 GroupID, u16 ScreenID);

#endif
