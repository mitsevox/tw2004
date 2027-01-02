// UISActionProcess.c: the action stack of EA's UI Studio library, the menu screens' runtime. Screen
// loads and unloads, screen and control activations, events and hints are queued here and run later.

#include "frontend/uistudio.h"

// Where an action's words lie on the stack, counted from its first word, which holds its type. The stack
// grows down: the action's arguments lie below the words named here, the last one first.
#define UISACTION_GROUP (-1)
#define UISACTION_SCREEN (-2)
#define UISACTION_INFO (-7)         // the lowest of the four words of its UISThreadGroupInfoT
#define UISACTION_NUM_PARMS (-8)

// Pushes an action on the stack whose next free word is pLocalThreadInfo and returns the next free word
// after it. pInfo is not used.
static inline s32* UISAddThreadActionAt(UISInfoT* pInfo, s32* pLocalThreadInfo,
                                        UISThreadGroupInfoT* pInputThreadInfo, s16 GroupID, s16 ScreenID,
                                        UISThreadActionT Action, s32 nParms, const s32* pParms) {
    UISThreadGroupInfoT* pLoadInfo;
    s32 idxParams;

    pLocalThreadInfo[0] = Action;
    pLocalThreadInfo[UISACTION_GROUP] = GroupID;
    pLocalThreadInfo[UISACTION_SCREEN] = ScreenID;
    pLocalThreadInfo += UISACTION_INFO;
    pLoadInfo = (UISThreadGroupInfoT*)pLocalThreadInfo;
    *pLoadInfo = *pInputThreadInfo;
    pLocalThreadInfo = (s32*)pLoadInfo - 1;
    *pLocalThreadInfo-- = nParms;
    if (pParms != NULL) {
        for (idxParams = nParms - 1; idxParams >= 0; idxParams--) {
            *pLocalThreadInfo-- = pParms[idxParams];
        }
    }
    return pLocalThreadInfo;
}

// Queues an action under a screen (GroupID, ScreenID): the one whose script asked for it or, when no
// script did, the one it is about (UISSCREEN_NONE for UISProcessHint's hints).
void UISAddThreadAction(s16 GroupID, s16 ScreenID, UISInfoT* pInfo, UISThreadActionT Action,
                        UISThreadGroupInfoT* pInputThreadInfo, s32 nParms, const s32* pParms) {
    UISLocalThreadInfoT* pThreadInfo = &pInfo->ThreadInfo;
    s32* pLocalThreadInfo = pThreadInfo->pCurrentParams;

    // fake match: nParms goes through s64 and back (the value is unchanged)
    pThreadInfo->pCurrentParams = UISAddThreadActionAt(pInfo, pLocalThreadInfo, pInputThreadInfo, GroupID,
                                                       ScreenID, Action, (s64)nParms, pParms);
}

// Whether the actions from pLocalThreadInfo to the end of the stack hold none queued under the screen
// but loads and unloads. An unload waits until they do.
static inline u8 _UISCanDoUnloadAction(u16 GroupID, u16 ScreenID, UISInfoT* pInfo, s32* pLocalThreadInfo) {
    UISThreadActionT Action;
    u16 uThisGroup;
    u16 uThisScreen;
    s32 nParms;

    while (pLocalThreadInfo > pInfo->ThreadInfo.pCurrentParams) {
        Action = pLocalThreadInfo[0];
        uThisGroup = pLocalThreadInfo[UISACTION_GROUP];
        uThisScreen = pLocalThreadInfo[UISACTION_SCREEN];
        if (Action != UISThreadAction_Load && Action != UISThreadAction_Unload && uThisGroup == GroupID
            && uThisScreen == ScreenID) {
            return 0;
        }
        pLocalThreadInfo += UISACTION_NUM_PARMS;
        nParms = *pLocalThreadInfo;
        pLocalThreadInfo -= nParms;
        pLocalThreadInfo--;
    }
    return 1;
}

// Sends every screen the hints queued under a screen, if that screen is still loaded. They stay on the
// stack.
s32 UISThreadProcessHints(UISInfoT* pInfo, u16 GroupID, u16 ScreenID) {
    UISThreadGroupInfoT* pLoadInfo;
    s32 nParms;
    s32* pParms;
    u16 uThisScreen;
    UISThreadActionT Action;
    u16 uThisGroup;
    s32* pLocalThreadInfo;

    pLocalThreadInfo = pInfo->ThreadInfo.pBeginParams;
    while (pLocalThreadInfo > pInfo->ThreadInfo.pCurrentParams) {
        Action = pLocalThreadInfo[0];
        uThisGroup = pLocalThreadInfo[UISACTION_GROUP];
        uThisScreen = pLocalThreadInfo[UISACTION_SCREEN];
        pLoadInfo = (UISThreadGroupInfoT*)(pLocalThreadInfo += UISACTION_INFO);
        nParms = pLocalThreadInfo[-1];
        pLocalThreadInfo -= 1;
        pLocalThreadInfo -= nParms;
        pParms = pLocalThreadInfo;
        pLocalThreadInfo -= 1;
        if (uThisGroup == GroupID && uThisScreen == ScreenID && Action == UISThreadAction_HINT
            && UISFindScreen(pInfo, uThisGroup, uThisScreen) < pInfo->NumScreens) {
            // fake match: the hint and nParms go through s64 and back (the values are unchanged)
            UISDoHint(pInfo, (s64)(s32)pLoadInfo->GenericInfo.Data[0], (s64)nParms, pParms);
        }
    }
    return 1;
}

// Runs the action at pLocalThreadInfo and returns where the next one starts. An unload that cannot run yet
// (_UISCanDoUnloadAction, or UISInternalUnloadScreen refuses it) is queued again at *pNextFrameThreadInfo.
// fake match: optimization level 3 for this function only
#pragma optimization_level 3
static s32* _UISDoThreadAction(UISInfoT* pInfo, s32* pLocalThreadInfo, s32** pNextFrameThreadInfo) {
    UISThreadActionT Action;
    UISThreadGroupInfoT* pLoadInfo;
    s32 nParms;
    s32* pParms;
    u16 GroupID;
    u16 ScreenID;
    u32 idxScreen;
    UISScreenT* pScreen;

    // fake match: pLocalThreadInfo goes through u64 and back (the value is unchanged)
    pLocalThreadInfo = (s32*)(u32)((u64)(s64)((u64)(u32)pLocalThreadInfo << 32) >> 32);
    Action = pLocalThreadInfo[0];
    GroupID = pLocalThreadInfo[UISACTION_GROUP];
    ScreenID = pLocalThreadInfo[UISACTION_SCREEN];
    pLoadInfo = (UISThreadGroupInfoT*)(pLocalThreadInfo += UISACTION_INFO);
    pLocalThreadInfo--;
    nParms = *pLocalThreadInfo;
    pLocalThreadInfo -= nParms;
    pParms = pLocalThreadInfo;
    pLocalThreadInfo--;
    switch (Action) {
    case UISThreadAction_Load:
        UISInternalLoadScreen(pInfo, pLoadInfo->ScreenInfo.GroupID, pLoadInfo->ScreenInfo.ScreenID,
                              pLoadInfo->ScreenInfo.ParentGroupID, pLoadInfo->ScreenInfo.ParentScreenID,
                              nParms, pParms);
        break;
    case UISThreadAction_Unload:
        idxScreen = UISFindScreen(pInfo, pLoadInfo->ScreenInfo.GroupID, pLoadInfo->ScreenInfo.ScreenID);
        if (idxScreen < pInfo->NumScreens) {
            pScreen = &pInfo->Screens[idxScreen];
            pScreen->bWaitingToBeUnloaded = 1;
        }
        if (!_UISCanDoUnloadAction(GroupID, ScreenID, pInfo, pLocalThreadInfo)) {
            *pNextFrameThreadInfo = UISAddThreadActionAt(pInfo, *pNextFrameThreadInfo, pLoadInfo, GroupID,
                                                         ScreenID, Action, nParms, pParms);
        } else if (!UISInternalUnloadScreen(pInfo, pLoadInfo->ScreenInfo.GroupID,
                                            pLoadInfo->ScreenInfo.ScreenID, pLoadInfo->ScreenInfo.iRetVal)) {
            *pNextFrameThreadInfo = UISAddThreadActionAt(pInfo, *pNextFrameThreadInfo, pLoadInfo, GroupID,
                                                         ScreenID, Action, nParms, pParms);
        }
        break;
    case UISThreadAction_HINT:
        if (UISFindScreen(pInfo, GroupID, ScreenID) < pInfo->NumScreens) {
            UISDoHint(pInfo, pLoadInfo->GenericInfo.Data[0], nParms, pParms);
        }
        break;
    case UISThreadAction_Update:
        pInfo->CriticalRegions |= UISINFO_SENDING_EVENT;
        UISProcessInternalEvents(pInfo, &pInfo->EventStack, pLoadInfo->GenericInfo.Data[0], UISEVENT_UPDATE,
                                 nParms, pParms, 1);
        pInfo->CriticalRegions &= ~UISINFO_SENDING_EVENT;
        break;
    case UISThreadAction_ScreenActivate:
        UISInternalActivateScreen(pInfo, 1, pLoadInfo->ScreenInfo.GroupID, pLoadInfo->ScreenInfo.ScreenID);
        break;
    case UISThreadAction_ScreenDeactivate:
        UISInternalActivateScreen(pInfo, 0, pLoadInfo->ScreenInfo.GroupID, pLoadInfo->ScreenInfo.ScreenID);
        break;
    case UISThreadAction_ControlActivate:
        if (pLoadInfo->ActivateInfo.iProcessed == 0) {
            UISInternalActivateControl(pInfo, 1, pLoadInfo->ActivateInfo.iDir,
                                       pLoadInfo->ActivateInfo.pControlInfo,
                                       pLoadInfo->ActivateInfo.pTableEntry, pLoadInfo->ActivateInfo.ScreenID,
                                       pLoadInfo->ActivateInfo.GroupID);
            pLoadInfo->ActivateInfo.iProcessed = 1;
        }
        break;
    case UISThreadAction_ControlDeactivate:
        if (pLoadInfo->ActivateInfo.iProcessed == 0) {
            UISInternalActivateControl(pInfo, 0, pLoadInfo->ActivateInfo.iDir,
                                       pLoadInfo->ActivateInfo.pControlInfo,
                                       pLoadInfo->ActivateInfo.pTableEntry, pLoadInfo->ActivateInfo.ScreenID,
                                       pLoadInfo->ActivateInfo.GroupID);
            pLoadInfo->ActivateInfo.iProcessed = 1;
        }
        break;
    case UISThreadAction_ProcessEvent:
        pInfo->CriticalRegions |= UISINFO_SENDING_EVENT;
        UISProcessInternalEvents(pInfo, &pInfo->EventStack, pLoadInfo->MessageInfo.Controller,
                                 pLoadInfo->MessageInfo.Message, nParms, pParms, 0);
        pInfo->CriticalRegions &= ~UISINFO_SENDING_EVENT;
        break;
    case UISThreadAction_MoveScreen:
        UISMoveScreenDrawPosition(pInfo, pLoadInfo->ScreenInfo.GroupID, pLoadInfo->ScreenInfo.ScreenID,
                                  pLoadInfo->ScreenInfo.iDir);
        break;
    }
    return pLocalThreadInfo;
}
#pragma optimization_level reset

// Runs the action at pLocalThreadInfo if it switches a control on or off and has not run yet, and returns
// where the next one starts.
static inline s32* _UISDoThreadControlAction(UISInfoT* pInfo, s32* pLocalThreadInfo) {
    UISThreadActionT Action;
    UISThreadGroupInfoT* pLoadInfo;
    s32 nParms;

    Action = pLocalThreadInfo[0];
    pLoadInfo = (UISThreadGroupInfoT*)(pLocalThreadInfo += UISACTION_INFO);
    pLocalThreadInfo--;
    nParms = *pLocalThreadInfo;
    pLocalThreadInfo -= nParms;
    pLocalThreadInfo--;
    switch (Action) {
    case UISThreadAction_ControlActivate:
        if (pLoadInfo->ActivateInfo.iProcessed == 0) {
            UISInternalActivateControl(pInfo, 1, pLoadInfo->ActivateInfo.iDir,
                                       pLoadInfo->ActivateInfo.pControlInfo,
                                       pLoadInfo->ActivateInfo.pTableEntry, pLoadInfo->ActivateInfo.ScreenID,
                                       pLoadInfo->ActivateInfo.GroupID);
            pLoadInfo->ActivateInfo.iProcessed = 1;
        }
        break;
    case UISThreadAction_ControlDeactivate:
        if (pLoadInfo->ActivateInfo.iProcessed == 0) {
            UISInternalActivateControl(pInfo, 0, pLoadInfo->ActivateInfo.iDir,
                                       pLoadInfo->ActivateInfo.pControlInfo,
                                       pLoadInfo->ActivateInfo.pTableEntry, pLoadInfo->ActivateInfo.ScreenID,
                                       pLoadInfo->ActivateInfo.GroupID);
            pLoadInfo->ActivateInfo.iProcessed = 1;
        }
        break;
    }
    return pLocalThreadInfo;
}

// Runs the queued actions in the order they were queued, unless they are being run already. With
// bControlEventsOnly only the ones that switch controls on or off run, once each, and everything stays
// queued; otherwise the queue is emptied but for the unloads that must wait.
void UISProcessThreadAction(UISInfoT* pInfo, u8 bControlEventsOnly) {
    s32* pLocalThreadInfo;
    UISLocalThreadInfoT* pThreadInfo;
    s32* pNextFrameInfo;

    if (pInfo->CriticalRegions & UISINFO_RUNNING_ACTIONS) return;
    pInfo->CriticalRegions |= UISINFO_RUNNING_ACTIONS;
    pThreadInfo = &pInfo->ThreadInfo;
    pLocalThreadInfo = pThreadInfo->pBeginParams;
    pNextFrameInfo = pLocalThreadInfo;
    if (bControlEventsOnly) {
        while (pLocalThreadInfo > pThreadInfo->pCurrentParams) {
            pLocalThreadInfo = _UISDoThreadControlAction(pInfo, pLocalThreadInfo);
        }
    } else {
        while (pLocalThreadInfo > pThreadInfo->pCurrentParams) {
            pLocalThreadInfo = _UISDoThreadAction(pInfo, pLocalThreadInfo, &pNextFrameInfo);
        }
        pThreadInfo->pCurrentParams = pNextFrameInfo;
    }
    pInfo->CriticalRegions &= ~UISINFO_RUNNING_ACTIONS;
}
