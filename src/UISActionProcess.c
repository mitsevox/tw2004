// UISActionProcess.c: the action stack of EA's UI Studio library, the menu screens' runtime. Screen
// loads and unloads, screen and control activations, events and hints are queued here and run later.

#include "frontend/uistudio.h"

// Pushes an event on the event stack whose top is pLocalThreadInfo: the event record, with its type on
// the top word, then its arguments below it, the last one first. Returns the new top.
// Signature (top by value, new top returned; pInfo unused): Madden 2003 STABS
static inline s32* UISAddThreadActionAt(UISInfoT* pInfo, s32* pLocalThreadInfo,
                                        UISThreadGroupInfoT* pInputThreadInfo, s16 GroupID, s16 ScreenID,
                                        UISThreadActionT Action, s32 nParms, const s32* pParms) {
    UISEvent* pEvent;
    s32* pDst;
    s32 idxParams;

    pEvent = (UISEvent*)(pLocalThreadInfo - 8);
    pEvent->nType = Action;
    pDst = (s32*)pEvent - 1;
    pEvent->nA = GroupID;
    pEvent->nB = ScreenID;
    pEvent->data = *pInputThreadInfo;
    pEvent->nArgs = nParms;
    if (pParms != NULL) {
        for (idxParams = nParms - 1; idxParams >= 0; idxParams--) {
            *pDst-- = pParms[idxParams];
        }
    }
    return pDst;
}

// Whether no event from pLocalThreadInfo up to the stack's top waits for the screen (GroupID,
// ScreenID), loads and unloads
// aside: a screen is unloaded only then.
// Parameter order and the nParms local: Madden 2003 STABS
static inline u8 _UISCanDoUnloadAction(u16 GroupID, u16 ScreenID, UISInfoT* pInfo, s32* pLocalThreadInfo) {
    UISThreadActionT Action;
    u16 uThisA;
    u16 uThisB;
    s32 nParms;

    while (pLocalThreadInfo > pInfo->ThreadInfo.pCurrentParams) {
        Action = pLocalThreadInfo[0];
        uThisA = pLocalThreadInfo[-1];
        uThisB = pLocalThreadInfo[-2];
        if (Action != UISThreadAction_Load && Action != UISThreadAction_Unload && uThisA == GroupID
            && uThisB == ScreenID) {
            return 0;
        }
        pLocalThreadInfo -= 8;
        nParms = *pLocalThreadInfo;
        pLocalThreadInfo -= nParms;
        pLocalThreadInfo--;
    }
    return 1;
}

// Pushes an event on the studio's event stack: the event record, with its type on the top word,
// then its arguments below it, the last one first.
void UISAddThreadAction(s16 GroupID, s16 ScreenID, UISInfoT* pInfo, UISThreadActionT Action,
                        UISThreadGroupInfoT* pInputThreadInfo, s32 nParms, const s32* pParms) {
    // fake match: nParms goes through s64 and back (the value is unchanged); the dead high word
    // lives until register allocation and gives the original's order of the GroupID/ScreenID sign extensions
    pInfo->ThreadInfo.pCurrentParams = UISAddThreadActionAt(pInfo, pInfo->ThreadInfo.pCurrentParams,
                                                            pInputThreadInfo, GroupID, ScreenID, Action,
                                                            (s64)nParms, pParms);
}

// Walks the event stack from the bottom up and, for each type 9 event queued for the given
// screen, while that screen is still loaded, calls UISDoHint with the event's first data word
// and its arguments.
s32 UISThreadProcessHints(UISInfoT* pInfo, u16 GroupID, u16 ScreenID) {
    s32* pLoadInfo;
    s32 nParms;
    s32* pParms;
    u16 uB;
    UISThreadActionT Action;
    u16 uA;
    s32* pLocalThreadInfo;

    pLocalThreadInfo = pInfo->ThreadInfo.pBeginParams;
    while (pLocalThreadInfo > pInfo->ThreadInfo.pCurrentParams) {
        Action = pLocalThreadInfo[0];
        uA = pLocalThreadInfo[-1];
        uB = pLocalThreadInfo[-2];
        pLoadInfo = pLocalThreadInfo -= 7;
        nParms = pLocalThreadInfo[-1];
        pLocalThreadInfo -= 1;
        pLocalThreadInfo -= nParms;
        pParms = pLocalThreadInfo;
        pLocalThreadInfo -= 1;
        if (uA == GroupID && uB == ScreenID && Action == UISThreadAction_HINT
            && UISFindScreen(pInfo, uA, uB) < pInfo->NumScreens) {
            // fake match: *pLoadInfo and nParms go through s64 and back (the values are unchanged);
            // the two dead high words live until register allocation and give pLocalThreadInfo, pInfo and
            // ScreenID the extra neighbours that put them in the original's saved registers
            UISDoHint(pInfo, (s64)*pLoadInfo, (s64)nParms, pParms);
        }
    }
    return 1;
}

// Runs the event whose type word is at pLocalThreadInfo and returns the next one's. An event that cannot run
// yet (unloading a screen that still has events queued, or that UISInternalUnloadScreen refuses) is pushed
// again on the stack at *pNextFrameThreadInfo.
// fake match: optimization level 3 for this function only: at level 4 an extra copy-propagation
// pass folds the copies of GroupID and ScreenID that _UISCanDoUnloadAction's loop compares with (the original
// keeps them: mr r4,r28; mr r3,r27)
#pragma optimization_level 3
s32* _UISDoThreadAction(UISInfoT* pInfo, s32* pLocalThreadInfo, s32** pNextFrameThreadInfo) {
    UISThreadActionT Action;
    UISThreadGroupInfoT* pLoadInfo;
    s32 nParms;
    s32* pParms;
    u16 GroupID;
    u16 ScreenID;
    u32 nIndex;
    UISScreenT* pScreen;

    // fake match: pLocalThreadInfo goes through u64 and back (the value is unchanged); the copy chain keeps
    // the original's copy of the parameter (mr r25,r4) through the copy-propagation passes
    pLocalThreadInfo =(s32*)(u32)((u64)(s64)((u64)(u32)pLocalThreadInfo << 32) >> 32);
    Action = pLocalThreadInfo[0];
    GroupID = pLocalThreadInfo[-1];
    ScreenID = pLocalThreadInfo[-2];
    pLoadInfo = (UISThreadGroupInfoT*)(pLocalThreadInfo -= 7);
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
        nIndex = UISFindScreen(pInfo, pLoadInfo->ScreenInfo.GroupID, pLoadInfo->ScreenInfo.ScreenID);
        if (nIndex < pInfo->NumScreens) {
            pScreen = &pInfo->Screens[nIndex];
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
        pInfo->CriticalRegions |= 2;
        UISProcessInternalEvents(pInfo, &pInfo->EventStack, pLoadInfo->GenericInfo.Data[0], -8, nParms,
                                 pParms, 1);
        pInfo->CriticalRegions &= ~2;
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
        pInfo->CriticalRegions |= 2;
        UISProcessInternalEvents(pInfo, &pInfo->EventStack, pLoadInfo->MessageInfo.Controller,
                                 pLoadInfo->MessageInfo.Message, nParms, pParms, 0);
        pInfo->CriticalRegions &= ~2;
        break;
    case UISThreadAction_MoveScreen:
        UISMoveScreenDrawPosition(pInfo, pLoadInfo->ScreenInfo.GroupID, pLoadInfo->ScreenInfo.ScreenID,
                                  pLoadInfo->ScreenInfo.iDir);
        break;
    }
    return pLocalThreadInfo;
}
#pragma optimization_level reset

// Runs the event stack from the bottom up. With bControlEventsOnly only the type 5 and 6 events run
// (each once), and they stay queued; otherwise every event runs and those that must wait are
// queued again, in order, from the bottom.
// fake match: dead-assignment removal off for this function only: with it on, Action and the
// argument count read below trade r0 and r3 (no source spelling found that does the same)
#pragma opt_dead_assignments off
void UISProcessThreadAction(UISInfoT* pInfo, u8 bControlEventsOnly) {
    s32* pLocalThreadInfo;
    s32* pNextFrameInfo;
    UISThreadGroupInfoT* pLoadInfo;
    UISThreadActionT Action;
    s32* pNext;

    if (pInfo->CriticalRegions & 1) return;
    pInfo->CriticalRegions |= 1;
    pLocalThreadInfo = pInfo->ThreadInfo.pBeginParams;
    pNextFrameInfo = pLocalThreadInfo;
    if (bControlEventsOnly) {
        while (pLocalThreadInfo > pInfo->ThreadInfo.pCurrentParams) {
            Action = pLocalThreadInfo[0];
            // below the type word: the event's data, its argument count and its arguments
            pNext = pLocalThreadInfo - 7;
            pLoadInfo = (UISThreadGroupInfoT*)pNext;
            pNext--;
            pNext -= pLocalThreadInfo[-8];
            switch (Action) {
            case UISThreadAction_ControlActivate:
                if (pLoadInfo->ActivateInfo.iProcessed == 0) {
                    UISInternalActivateControl(pInfo, 1, pLoadInfo->ActivateInfo.iDir,
                                               pLoadInfo->ActivateInfo.pControlInfo,
                                               pLoadInfo->ActivateInfo.pTableEntry,
                                               pLoadInfo->ActivateInfo.ScreenID,
                                               pLoadInfo->ActivateInfo.GroupID);
                    pLoadInfo->ActivateInfo.iProcessed = 1;
                }
                break;
            case UISThreadAction_ControlDeactivate:
                if (pLoadInfo->ActivateInfo.iProcessed == 0) {
                    UISInternalActivateControl(pInfo, 0, pLoadInfo->ActivateInfo.iDir,
                                               pLoadInfo->ActivateInfo.pControlInfo,
                                               pLoadInfo->ActivateInfo.pTableEntry,
                                               pLoadInfo->ActivateInfo.ScreenID,
                                               pLoadInfo->ActivateInfo.GroupID);
                    pLoadInfo->ActivateInfo.iProcessed = 1;
                }
                break;
            }
            pLocalThreadInfo = pNext - 1;
        }
    } else {
        while (pLocalThreadInfo > pInfo->ThreadInfo.pCurrentParams) {
            pLocalThreadInfo = _UISDoThreadAction(pInfo, pLocalThreadInfo, &pNextFrameInfo);
        }
        pInfo->ThreadInfo.pCurrentParams = pNextFrameInfo;
    }
    pInfo->CriticalRegions &= ~1;
}
#pragma opt_dead_assignments reset
