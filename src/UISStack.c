// UISStack.c: the script interpreter of EA's UI Studio library, the menu screens' runtime.

#include "frontend/uistudio.h"

#define UISSTACK_MAX_FORMAT_PARAMS 20

// A script address, as the scripts hold it: an offset into the global script's file with
// UISSCRIPT_GLOBAL, otherwise into the screen's own file.
#define UISSCRIPT_GLOBAL 0x80000000
#define UISSCRIPT_OFFSET_MASK 0x7FFFFFFF

// The arguments UIS_STR_FORMAT hands UISStringFormat.
static UISParamT uisFormatStringStack[UISSTACK_MAX_FORMAT_PARAMS];

// Sets pOut to where the script address uOffset is in memory; pScreenData is the screen's file.
#define _UISPatchFncPC(pInfo, pScreenData, uOffset, pOut)                                          \
    do {                                                                                           \
        UISScrDataT* pBase;                                                                        \
        u32 uPC;                                                                                   \
        u8* pFncPC;                                                                                \
                                                                                                   \
        uPC = (uOffset);                                                                           \
        pBase = (pScreenData);                                                                     \
        if ((uPC & UISSCRIPT_GLOBAL) == UISSCRIPT_GLOBAL) {                                        \
            pFncPC = (u8*)(pInfo)->pGlobalScript->pScrData + (uPC & UISSCRIPT_OFFSET_MASK);        \
        } else {                                                                                   \
            pFncPC = (u8*)pBase + uPC;                                                             \
        }                                                                                          \
        (pOut) = pFncPC;                                                                           \
    } while (0)

// Runs a screen's script from pStackState->pPC: byte code that works on a stack of 32-bit words (ints,
// floats and pointers). pStackState->pStack is the next free word; the arguments the script's caller
// pushed lie below it, from pBeginStack up. Returns UISPROCESS_CONTINUE at the script's end, or
// UISPROCESS_DOMODAL when the script waits for another screen: UISInternalUnloadModal then runs it on from
// the ModalStack record made here.
s8 UISStackProcess(UISInfoT* pInfo, s32* pBeginStack, UISStackInfoT* pStackState, UISScreenT* pScreen,
                   UISControlInfoT* pControlInfo) {
    s32* pStack;
    u8 OpCode;
    UISThreadGroupInfoT ThreadInfo;

    while (pStackState->pPC != NULL) {
        OpCode = *pStackState->pPC;
        pStack = pStackState->pStack;
        pStackState->pPC++;
        switch (OpCode) {
        case UIS_LOAD_SCREEN:  // load a screen, with arguments and this screen as its parent
        case UIS_LOAD_SCREEN_PARAMS: {
            u32 PackID;
            u8 nParams;
            s32* pParams;

            nParams = *pStackState->pPC;
            pStackState->pPC++;
            pParams = pStackState->pStack - nParams;
            PackID = pParams[-1];
            ThreadInfo.ScreenInfo.GroupID = PackID;
            ThreadInfo.ScreenInfo.ScreenID = PackID >> 16;
            ThreadInfo.ScreenInfo.ParentGroupID = pScreen->GroupID;
            ThreadInfo.ScreenInfo.ParentScreenID = pScreen->ScreenID;
            UISAddThreadAction(ThreadInfo.ScreenInfo.ParentGroupID, ThreadInfo.ScreenInfo.ParentScreenID,
                               pInfo, UISThreadAction_Load, &ThreadInfo, nParams, pParams);
            while (nParams-- != 0) {
                pStackState->pStack--;
            }
            pStackState->pStack--;
            break;
        }
        case UIS_UNLOAD_SCREEN: {  // unload a screen, with an answer for the script that waits for it
            u32 PackID;
            u16 GroupID;
            u16 ScreenID;
            s32 iValue;
            u16* pScreenID;

            iValue = *--pStackState->pStack;
            PackID = *--pStackState->pStack;
            GroupID = PackID;
            ScreenID = PackID >> 16;
            // fake match: both arms give the same address
            pScreenID = (GroupID == UISSCREEN_THIS)
                            ? (GroupID = pScreen->GroupID, ScreenID = pScreen->ScreenID,
                               &ThreadInfo.ScreenInfo.ScreenID)
                            : &ThreadInfo.ScreenInfo.ScreenID;
            ThreadInfo.ScreenInfo.GroupID = GroupID;
            *pScreenID = ScreenID;
            ThreadInfo.ScreenInfo.iRetVal = iValue;
            UISAddThreadAction(pScreen->GroupID, pScreen->ScreenID, pInfo, UISThreadAction_Unload,
                               &ThreadInfo, 0, NULL);
            break;
        }
        case UIS_SET_SCREEN_ACTIVE: {  // make a screen the current one
            u32 PackID;
            u16 GroupID;
            u16 ScreenID;

            PackID = *--pStackState->pStack;
            GroupID = PackID;
            ScreenID = PackID >> 16;
            if (GroupID == UISSCREEN_THIS) {
                GroupID = pScreen->GroupID;
                ScreenID = pScreen->ScreenID;
            }
            ThreadInfo.ScreenInfo.GroupID = GroupID;
            ThreadInfo.ScreenInfo.ScreenID = ScreenID;
            UISAddThreadAction(pScreen->GroupID, pScreen->ScreenID, pInfo, UISThreadAction_ScreenActivate,
                               &ThreadInfo, 0, NULL);
            break;
        }
        case UIS_ADVRATEFNC: {
            // Start a rate function that moves one of a control's floats. The script
            // run at the end and the one run each step can be left out.
            UISControlInfoT* pInternControlInfo;
            UISControlInfoT* pSubControlInfo;
            u32 nParams;
            u32 RateFncID;
            u32 Type;
            f32 Value;
            u32 MSTime;
            u8* pEndFnc = NULL;
            u8* pAcelFnc = NULL;

            nParams = *pStackState->pPC;
            pStackState->pPC++;
            pInternControlInfo = (UISControlInfoT*)*--pStackState->pStack;
            pSubControlInfo = (UISControlInfoT*)*--pStackState->pStack;
            if (nParams >= 5) {
                if (nParams >= 6) {
                    _UISPatchFncPC(pInfo, pScreen->pScrData, *--pStackState->pStack, pAcelFnc);
                }
                _UISPatchFncPC(pInfo, pScreen->pScrData, *--pStackState->pStack, pEndFnc);
            }
            MSTime = *--pStackState->pStack;
            Value = *(f32*)--pStackState->pStack;
            Type = *--pStackState->pStack;
            RateFncID = *--pStackState->pStack;
            UISLoadAdvRateFnc(pInfo, pScreen, pInternControlInfo, pSubControlInfo, RateFncID, pEndFnc,
                              pAcelFnc, MSTime, Value, Type);
            break;
        }
        case UIS_LOAD_RATEFNC: {  // start a rate function that runs a script every MSRate ms
            UISControlInfoT* pControlInfo = (UISControlInfoT*)*--pStackState->pStack;
            u32 MSRate = *--pStackState->pStack;
            u8* pFnc;
            u32 RateFncID;

            _UISPatchFncPC(pInfo, pScreen->pScrData, *--pStackState->pStack, pFnc);
            RateFncID = *--pStackState->pStack;
            UISLoadRateFnc(pInfo, pScreen, pControlInfo, RateFncID, pFnc, MSRate);
            break;
        }
        case UIS_UNLOAD_RATEFNC: {  // stop a rate function
            UISControlInfoT* pControlInfo = (UISControlInfoT*)*--pStackState->pStack;
            u32 RateFncID = *--pStackState->pStack;

            UISUnloadRateFnc(pInfo, pControlInfo, RateFncID);
            break;
        }
        case UIS_PROCESS_OBJECT: {  // send a message to one of the game's object handlers
            u32 nParam;
            u32 PluginID;
            u32 ProcessID;
            u32* pData;
            void* pObjData;
            s32* pParam;

            nParam = *--pStackState->pStack;
            PluginID = *--pStackState->pStack;
            ProcessID = *--pStackState->pStack;
            pData = (u32*)*--pStackState->pStack;
            if (pData != NULL) {
                pObjData = (void*)(*pData + (uptr)pScreen->pScrData);
            } else {
                pObjData = NULL;
            }
            pParam = pStackState->pStack - nParam;
            pInfo->Plugins[PluginID].pFnc(pObjData, ProcessID, nParam, pParam, pParam - 1);
            break;
        }
        case UIS_HINT: {  // send a hint to every screen
            s32* pParam;
            u32 nParam;

            nParam = *--pStackState->pStack;
            pStackState->pStack--;
            pParam = pStackState->pStack - nParam;
            ThreadInfo.GenericInfo.Data[0] = pParam[0];
            UISAddThreadAction(pScreen->GroupID, pScreen->ScreenID, pInfo, UISThreadAction_HINT, &ThreadInfo,
                               nParam, pParam + 1);
            break;
        }
        case UIS_SEND_MESSAGE: {  // run one of the game's menu commands
            u16 GroupID;
            u16 ScreenID;
            s32* pParam;
            u32 nParam;

            GroupID = pScreen->GroupID;
            ScreenID = pScreen->ScreenID;
            nParam = *--pStackState->pStack;
            pStackState->pStack--;
            pParam = pStackState->pStack - nParam;
            pInfo->pMessageFnc(pParam[0], GroupID, ScreenID, nParam, pParam + 1, pParam - 1);
            break;
        }
        case UIS_PROCESS_EVENT: {  // send an event to the current screen
            u32 nParams;

            nParams = *--pStackState->pStack;
            ThreadInfo.MessageInfo.Message = *--pStackState->pStack;
            ThreadInfo.MessageInfo.Controller = *--pStackState->pStack;
            UISAddThreadAction(pScreen->GroupID, pScreen->ScreenID, pInfo, UISThreadAction_ProcessEvent,
                               &ThreadInfo, nParams, pStackState->pStack - nParams);
            break;
        }
        case UIS_BASE_ADDR:  // push the address of the screen file
            *pStack = (s32)pScreen->pScrData;
            pStackState->pStack++;
            break;
        case UIS_STRNCPY: {  // copy a text
            UISStringT* dst;
            UISStringT* src;
            u32 num;

            dst = (UISStringT*)*--pStackState->pStack;
            src = (UISStringT*)*--pStackState->pStack;
            if (dst != NULL && src != NULL) {
                num = src->length;
                if (dst->length < num) {
                    num = dst->length;
                }
                strncpy(dst->ptr, src->ptr, num);
                dst->ptr[num] = 0;
            }
            break;
        }
        case UIS_PUSH_STR:  // push a word
        case UIS_PUSH_INT: {
            u32 Word;
            u32 a;
            u32 b;
            u32 c;
            u32 d;

            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            c = *pStackState->pPC;
            pStackState->pPC++;
            d = *pStackState->pPC;
            pStackState->pPC++;
            Word = (a << 24) | (b << 16) | (c << 8) | d;
            *pStackState->pStack = Word;
            pStackState->pStack++;
            break;
        }
        case UIS_PUSH_FLT: {  // push a float
            UISParamT Value;
            u32 a;
            u32 b;
            u32 c;
            u32 d;

            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            c = *pStackState->pPC;
            pStackState->pPC++;
            d = *pStackState->pPC;
            pStackState->pPC++;
            Value.u = (a << 24) | (b << 16) | (c << 8) | d;
            *(f32*)pStackState->pStack = Value.fValue;
            pStackState->pStack++;
            break;
        }
        case UIS_CAST_INT:  // float to int, top
            pStack[-1] = *(f32*)&pStack[-1];
            break;
        case UIS_CAST_FLT:  // int to float, top
            *(f32*)&pStack[-1] = pStack[-1];
            break;
        case UIS_CAST_INT_1:  // float to int, second
            pStack[-2] = *(f32*)&pStack[-2];
            break;
        case UIS_CAST_FLT_1:  // int to float, second
            *(f32*)&pStack[-2] = pStack[-2];
            break;
        case UIS_ADDR_D:  // the address of a global
            pStack[-1] = (s32)&*(s32*)pStack[-1];
            break;
        case UIS_GET_D:  // load through a pointer
            pStack[-1] = *(s32*)pStack[-1];
            break;
        case UIS_PUT_D:  // store through a pointer
            *(s32*)pStack[-1] = pStack[-2];
            pStackState->pStack -= 2;
            break;
        case UIS_ADDR_S:  // the address of a local
            pStack[-1] = (s32)&pStack[pStack[-1] - 1];
            break;
        case UIS_GET_S:  // load a local
            pStack[-1] = pStack[pStack[-1] - 1];
            break;
        case UIS_PUT_S: {  // store a local
            s32 Offset;

            Offset = pStack[-1] - 1;
            pStack[Offset] = pStack[-2];
            pStackState->pStack -= 2;
            break;
        }
        case UIS_BAND: {  // bitwise and
            s32 A;
            s32 B;

            A = *--pStackState->pStack;
            B = *--pStackState->pStack;
            *pStackState->pStack = A & B;
            pStackState->pStack++;
            break;
        }
        case UIS_BOR: {  // bitwise or
            s32 A;
            s32 B;

            A = *--pStackState->pStack;
            B = *--pStackState->pStack;
            *pStackState->pStack = A | B;
            pStackState->pStack++;
            break;
        }
        case UIS_BNEG: {  // bitwise not
            s32 A;

            A = *--pStackState->pStack;
            *pStackState->pStack = ~A;
            pStackState->pStack++;
            break;
        }
        case UIS_LAND: {  // logical and
            s32 A;
            s32 B;

            A = *--pStackState->pStack;
            B = *--pStackState->pStack;
            *pStackState->pStack = A != 0 && B != 0;
            pStackState->pStack++;
            break;
        }
        case UIS_LOR: {  // logical or
            s32 A;
            s32 B;

            A = *--pStackState->pStack;
            B = *--pStackState->pStack;
            *pStackState->pStack = A != 0 || B != 0;
            pStackState->pStack++;
            break;
        }
        case UIS_LNOT: {  // logical not
            s32 A;

            A = *--pStackState->pStack;
            *pStackState->pStack = A == 0;
            pStackState->pStack++;
            break;
        }
        case UIS_ABS: {  // int abs
            s32 Value;

            Value = pStack[-1];
            pStack[-1] = (Value < 0) ? -Value : Value;
            break;
        }
        case UIS_ABS_F: {  // float abs
            f32 Value;

            Value = *(f32*)--pStackState->pStack;
            *(f32*)pStackState->pStack = (Value < 0.0f) ? -Value : Value;
            pStackState->pStack++;
            break;
        }
        case UIS_NEG:  // int negate
            pStackState->pStack[-1] = -pStack[-1];
            break;
        case UIS_ADD:  // int add
            pStack[-2] = pStack[-2] + pStack[-1];
            pStackState->pStack--;
            break;
        case UIS_SUB:  // int subtract
            pStack = pStackState->pStack;
            pStack[-2] = pStack[-2] - pStack[-1];
            pStackState->pStack--;
            break;
        case UIS_MUL:  // int multiply
            pStack[-2] = pStack[-2] * pStack[-1];
            pStackState->pStack--;
            break;
        case UIS_DIV:  // int divide
            pStack[-2] = pStack[-2] / pStack[-1];
            pStackState->pStack--;
            break;
        case UIS_NEG_F: {  // float negate
            f32 A;

            A = *(f32*)--pStackState->pStack;
            *(f32*)pStackState->pStack = -A;
            pStackState->pStack++;
            break;
        }
        case UIS_ADD_F:  // float add
            *(f32*)&pStack[-2] = *(f32*)&pStack[-2] + *(f32*)&pStack[-1];
            pStackState->pStack--;
            break;
        case UIS_SUB_F:  // float subtract
            *(f32*)&pStack[-2] = *(f32*)&pStack[-2] - *(f32*)&pStack[-1];
            pStackState->pStack--;
            break;
        case UIS_MUL_F:  // float multiply
            *(f32*)&pStack[-2] = *(f32*)&pStack[-2] * *(f32*)&pStack[-1];
            pStackState->pStack--;
            break;
        case UIS_DIV_F:  // float divide (0 by zero)
            if (*(f32*)&pStack[-1] != 0.0f) {
                *(f32*)&pStack[-2] = *(f32*)&pStack[-2] / *(f32*)&pStack[-1];
            } else {
                *(f32*)&pStack[-2] = 0.0f;
            }
            pStackState->pStack--;
            break;
        case UIS_INC:  // int increment
            pStack[-1] = pStack[-1] + 1;
            break;
        case UIS_DEC:  // int decrement
            pStack[-1] = pStack[-1] - 1;
            break;
        case UIS_INC_F:  // float increment
            *(f32*)&pStack[-1] += 1.0f;
            break;
        case UIS_DEC_F:  // float decrement
            *(f32*)&pStack[-1] -= 1.0f;
            break;
        case UIS_GE:  // int >=
            pStack[-2] = pStack[-1] <= pStack[-2];
            pStackState->pStack--;
            break;
        case UIS_LE:  // int <=
            pStack[-2] = pStack[-1] >= pStack[-2];
            pStackState->pStack--;
            break;
        case UIS_GT:  // int >
            pStack[-2] = pStack[-1] < pStack[-2];
            pStackState->pStack--;
            break;
        case UIS_LT:  // int <
            pStack[-2] = pStack[-1] > pStack[-2];
            pStackState->pStack--;
            break;
        case UIS_EQ:  // int ==
            pStack[-2] = pStack[-1] == pStack[-2];
            pStackState->pStack--;
            break;
        case UIS_NE:  // int !=
            pStack[-2] = pStack[-1] != pStack[-2];
            pStackState->pStack--;
            break;
        case UIS_GE_F:  // float >=
            pStack[-2] = *(f32*)&pStack[-1] <= *(f32*)&pStack[-2];
            pStackState->pStack--;
            break;
        case UIS_LE_F:  // float <=
            pStack[-2] = *(f32*)&pStack[-1] >= *(f32*)&pStack[-2];
            pStackState->pStack--;
            break;
        case UIS_GT_F:  // float >
            pStack[-2] = *(f32*)&pStack[-1] < *(f32*)&pStack[-2];
            pStackState->pStack--;
            break;
        case UIS_LT_F:  // float <
            pStack[-2] = *(f32*)&pStack[-1] > *(f32*)&pStack[-2];
            pStackState->pStack--;
            break;
        case UIS_EQ_F:  // float ==
            pStack[-2] = *(f32*)&pStack[-1] == *(f32*)&pStack[-2];
            pStackState->pStack--;
            break;
        case UIS_NE_F:  // float !=
            pStack[-2] = *(f32*)&pStack[-1] != *(f32*)&pStack[-2];
            pStackState->pStack--;
            break;
        case UIS_BRA_TRUE: {  // jump by an offset if true
            u32 Offset;
            u32 Condition;

            Offset = *--pStackState->pStack;
            Condition = *--pStackState->pStack;
            if (Condition != 0) {
                pStackState->pPC += Offset;
            }
            break;
        }
        case UIS_BRA_FALSE: {  // jump by an offset if false
            u32 Offset;
            u32 Condition;

            Offset = *--pStackState->pStack;
            Condition = *--pStackState->pStack;
            if (Condition == 0) {
                pStackState->pPC += Offset;
            }
            break;
        }
        case UIS_JUMP: {  // jump by an offset
            u32 Offset;

            Offset = *--pStackState->pStack;
            pStackState->pPC += Offset;
            break;
        }
        case UIS_PUSH:  // duplicate the top
            pStack[0] = pStack[-1];
            pStackState->pStack++;
            break;
        case UIS_POP:  // drop the top
            pStackState->pStack--;
            break;
        case UIS_CALL: {  // call a script address, pushing the return address
            u32 a;
            u32 b;
            u32 c;
            u32 d;
            u32 Word;

            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            c = *pStackState->pPC;
            pStackState->pPC++;
            d = *pStackState->pPC;
            pStackState->pPC++;
            Word = (a << 24) | (b << 16) | (c << 8) | d;
            *pStackState->pStack = (s32)pStackState->pPC;
            pStackState->pStack++;
            _UISPatchFncPC(pInfo, pScreen->pScrData, Word, pStackState->pPC);
            break;
        }
        case UIS_RET:  // return to the popped address
            pStackState->pPC = (u8*)*--pStackState->pStack;
            break;
        case UIS_GOTONEXTSCREEN: {
            // Load the screen that a word of the screen file names and make it the current one.
            u32 PackID;
            s32* pScreenTable;
            s32* ScreenOffset;
            u8 nParams;

            nParams = *pStackState->pPC;
            pStackState->pPC++;
            ScreenOffset = (s32*)*--pStackState->pStack;
            pScreenTable = (s32*)(*ScreenOffset + (u32)pScreen->pScrData);
            PackID = *pScreenTable;
            if (PackID != UISPACKID_NONE) {
                // fake match: both arms of the ?: are the same address
                u16* pParentScreenID = (PackID != UISPACKID_NONE) ? &ThreadInfo.ScreenInfo.ParentScreenID
                                                                  : &ThreadInfo.ScreenInfo.ParentScreenID;

                ThreadInfo.ScreenInfo.GroupID = PackID;
                ThreadInfo.ScreenInfo.ScreenID = PackID >> 16;
                ThreadInfo.ScreenInfo.ParentGroupID = pScreen->GroupID;
                *pParentScreenID = pScreen->ScreenID;
                UISAddThreadAction(ThreadInfo.ScreenInfo.ParentGroupID, ThreadInfo.ScreenInfo.ParentScreenID,
                                   pInfo, UISThreadAction_Load, &ThreadInfo, nParams,
                                   pStackState->pStack - nParams);
                UISAddThreadAction(pScreen->GroupID, pScreen->ScreenID, pInfo, UISThreadAction_ScreenActivate,
                                   &ThreadInfo, 0, NULL);
                while (nParams-- != 0) {
                    pStackState->pStack--;
                }
            }
            break;
        }
        case UIS_DEACTIVECONTROL: {  // switch a control off
            UISControlInfoT* pControlInfo;

            pControlInfo = (UISControlInfoT*)*--pStackState->pStack;
            ThreadInfo.ActivateInfo.iDir = 0;
            ThreadInfo.ActivateInfo.iProcessed = 0;
            ThreadInfo.ActivateInfo.pControlInfo = pControlInfo;
            ThreadInfo.ActivateInfo.pTableEntry = NULL;
            ThreadInfo.ActivateInfo.GroupID = pScreen->GroupID;
            ThreadInfo.ActivateInfo.ScreenID = pScreen->ScreenID;
            UISAddThreadAction(ThreadInfo.ActivateInfo.GroupID, ThreadInfo.ActivateInfo.ScreenID, pInfo,
                               UISThreadAction_ControlDeactivate, &ThreadInfo, 0, NULL);
            break;
        }
        case UIS_ACTIVATE_CONTROL: {  // switch a control on
            UISControlInfoT* pControlInfo2;

            pControlInfo2 = (UISControlInfoT*)*--pStackState->pStack;
            ThreadInfo.ActivateInfo.iDir = 0;
            ThreadInfo.ActivateInfo.iProcessed = 0;
            ThreadInfo.ActivateInfo.pControlInfo = pControlInfo2;
            ThreadInfo.ActivateInfo.pTableEntry = NULL;
            ThreadInfo.ActivateInfo.GroupID = pScreen->GroupID;
            ThreadInfo.ActivateInfo.ScreenID = pScreen->ScreenID;
            UISAddThreadAction(ThreadInfo.ActivateInfo.GroupID, ThreadInfo.ActivateInfo.ScreenID, pInfo,
                               UISThreadAction_ControlActivate, &ThreadInfo, 0, NULL);
            break;
        }
        case UIS_ACTIVECONTROL: {
            // Switch on a control picked from a list, unless it is the script's own and already on.
            s32 iDir = *--pStackState->pStack;
            s32* NextTableOffset = (s32*)*--pStackState->pStack;
            UISControlListT* pNextTable;
            UISControlInfoT* pControlInfo2;
            s32 TableEntry;

            TableEntry = *--pStackState->pStack;
            pNextTable = (UISControlListT*)(*NextTableOffset + (u32)pScreen->pScrData);
            if (TableEntry < pNextTable->nList) {
                // fake match: both arms of the ?: are the same address
                UISControlListT** ppTableEntry = (TableEntry < pNextTable->nList)
                                                     ? &ThreadInfo.ActivateInfo.pTableEntry
                                                     : &ThreadInfo.ActivateInfo.pTableEntry;
                pControlInfo2 = (UISControlInfoT*)(pNextTable->Offsets[TableEntry] + (u32)pScreen->pScrData);
                if (pControlInfo != pControlInfo2 || pControlInfo2->IsEnabled == 0) {
                    ThreadInfo.ActivateInfo.iDir = iDir;
                    ThreadInfo.ActivateInfo.iProcessed = 0;
                    ThreadInfo.ActivateInfo.pControlInfo = pControlInfo2;
                    *ppTableEntry = pNextTable;
                    ThreadInfo.ActivateInfo.GroupID = pScreen->GroupID;
                    ThreadInfo.ActivateInfo.ScreenID = pScreen->ScreenID;
                    UISAddThreadAction(ThreadInfo.ActivateInfo.GroupID, ThreadInfo.ActivateInfo.ScreenID,
                                       pInfo, UISThreadAction_ControlActivate, &ThreadInfo, 1, &TableEntry);
                }
            }
            break;
        }
        case UIS_ACTIVEPARENTSCREEN:  // make this screen's parent the current one
            ThreadInfo.ScreenInfo.GroupID = pScreen->ParentGroupID;
            ThreadInfo.ScreenInfo.ScreenID = pScreen->ParentScreenID;
            UISAddThreadAction(pScreen->GroupID, pScreen->ScreenID, pInfo, UISThreadAction_ScreenActivate,
                               &ThreadInfo, 0, NULL);
            break;
        case UIS_STR_GETLENTGH: {  // a text's length
            UISStringT* pString;

            pString = (UISStringT*)*--pStackState->pStack;
            if (pString != NULL) {
                pStackState->pStack[-1] = strlen(pString->ptr);
            } else {
                pStackState->pStack[-1] = 0;
            }
            break;
        }
        case UIS_STR_GETCHAR: {  // a text's character n
            u32 idxChar;
            UISStringT* pString;
            u32 charValue = 0;

            idxChar = *--pStackState->pStack;
            pString = (UISStringT*)*--pStackState->pStack;
            if (pString != NULL && idxChar < pString->length) {
                charValue = pString->ptr[idxChar];
            }
            pStackState->pStack[-1] = charValue;
            break;
        }
        case UIS_STR_SETCHAR: {  // set a text's character n
            u32 charValue;
            u32 idxChar;
            UISStringT* pString;

            charValue = *--pStackState->pStack;
            idxChar = *--pStackState->pStack;
            pString = (UISStringT*)*--pStackState->pStack;
            if (pString != NULL && idxChar < pString->length) {
                pString->ptr[idxChar] = charValue;
            }
            break;
        }
        case UIS_STR_FORMAT: {  // format a text
            u32 nParms;
            UISStringT* pFormat;
            u32 iItem;
            UISStringT* pString;

            nParms = *--pStackState->pStack;
            for (iItem = 0; iItem < nParms; iItem++) {
                if (iItem < UISSTACK_MAX_FORMAT_PARAMS) {
                    uisFormatStringStack[nParms - iItem - 1].iValue = *--pStackState->pStack;
                } else {
                    pStackState->pStack--;
                }
            }
            pFormat = (UISStringT*)*--pStackState->pStack;
            pString = (UISStringT*)*--pStackState->pStack;
            UISStringFormat(pScreen->pScrData, pString, pFormat, nParms, uisFormatStringStack);
            break;
        }
        case UIS_ISINGROUP: {  // whether this screen is in a group
            u32 iGroup;

            iGroup = *--pStackState->pStack;
            if (iGroup == pScreen->GroupID) {
                pStackState->pStack[-1] = 1;
            } else {
                pStackState->pStack[-1] = 0;
            }
            break;
        }
        case UIS_GET_ACTIVE_SCREEN: {  // the current screen, packed
            u16 uScreenID;
            u16 uGroupID;

            UISGetActiveScreen(pInfo, &uGroupID, &uScreenID);
            pStackState->pStack[-1] = ((u32)uScreenID << 16) | uGroupID;
            break;
        }
        case UIS_UPDATESCREENS: {  // send UISEVENT_UPDATE to every screen, with an argument
            s32 iParam;

            iParam = *--pStackState->pStack;
            ThreadInfo.GenericInfo.Data[0] = *--pStackState->pStack;
            UISAddThreadAction(pScreen->GroupID, pScreen->ScreenID, pInfo, UISThreadAction_Update,
                               &ThreadInfo, 1, &iParam);
            break;
        }
        case UIS_MAPLINE_DEBUGONLY:  // skip a word
            pStackState->pPC += 4;
            break;
        case UIS_SWAPSTACK: {  // swap the top two
            s32 iTemp;

            iTemp = pStackState->pStack[-1];
            pStackState->pStack[-1] = pStackState->pStack[-2];
            pStackState->pStack[-2] = iTemp;
            break;
        }
        case UIS_EVENTSON:  // the screen listens to every controller
            pScreen->ControllerDisable = 0;
            break;
        case UIS_EVENTSOFF:  // the screen ignores every controller
            pScreen->ControllerDisable = UISSCREEN_ALL_CONTROLLERS;
            break;
        case UIS_DOMODAL:  // load a screen and wait until it is unloaded
        case UIS_DOMODAL_PARAMS: {
            u32 PackID;
            u32 idxModal;
            u8 nParams;
            UISModalStackT* pModal;
            s32* pParams;

            nParams = *pStackState->pPC;
            pStackState->pPC++;
            idxModal = pInfo->NumModals;
            if (idxModal < pInfo->MaxModals) {
                pParams = pStackState->pStack - nParams;
                PackID = pParams[-1];
                ThreadInfo.ScreenInfo.GroupID = PackID;
                ThreadInfo.ScreenInfo.ScreenID = PackID >> 16;
                ThreadInfo.ScreenInfo.ParentGroupID = pScreen->GroupID;
                ThreadInfo.ScreenInfo.ParentScreenID = pScreen->ScreenID;
                UISAddThreadAction(ThreadInfo.ScreenInfo.ParentGroupID, ThreadInfo.ScreenInfo.ParentScreenID,
                                   pInfo, UISThreadAction_Load, &ThreadInfo, nParams, pParams);
                while (nParams-- != 0) {
                    pStackState->pStack--;
                }
                pStackState->pStack--;
                pModal = &pInfo->ModalStack[idxModal];
                pModal->StackState.pPC = pStackState->pPC;
                pModal->StackState.pStack = pStackState->pStack;
                pModal->StackState.pStackCurrent = pStackState->pStackCurrent;
                pModal->StackState.pStackEnd = pStackState->pStackEnd;
                pModal->StackState.pStackStart = pStackState->pStackStart;
                pModal->pRestoreStack = pBeginStack;
                pModal->pRestoreState = pStackState;
                pStackState->pStackCurrent = pModal->StackState.pStack;
                pModal->GroupID = ThreadInfo.ScreenInfo.GroupID;
                pModal->ScreenID = ThreadInfo.ScreenInfo.ScreenID;
                pModal->pScreen = pScreen;
                pModal->pControlInfo = pControlInfo;
                pInfo->NumModals++;
                return UISPROCESS_DOMODAL;
            }
            while (nParams-- != 0) {
                pStackState->pStack--;
            }
            break;
        }
        case UIS_SET_SCREEN_OBJECT: {  // switch a control on
            UISControlInfoT* pControlInfo2;

            pControlInfo2 = (UISControlInfoT*)*--pStackState->pStack;
            ThreadInfo.ActivateInfo.iDir = 0;
            ThreadInfo.ActivateInfo.iProcessed = 0;
            ThreadInfo.ActivateInfo.pControlInfo = pControlInfo2;
            ThreadInfo.ActivateInfo.pTableEntry = NULL;
            ThreadInfo.ActivateInfo.GroupID = pScreen->GroupID;
            ThreadInfo.ActivateInfo.ScreenID = pScreen->ScreenID;
            UISAddThreadAction(ThreadInfo.ActivateInfo.GroupID, ThreadInfo.ActivateInfo.ScreenID, pInfo,
                               UISThreadAction_ControlActivate, &ThreadInfo, 0, NULL);
            break;
        }
        case UIS_GET_D_THIS:  // push the word at a local's pointer plus an offset, or its address
        case UIS_ADDR_D_THIS: {
            u32 Word;
            u32 a;
            u32 b;
            u32 c;
            u32 d;

            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            c = *pStackState->pPC;
            pStackState->pPC++;
            d = *pStackState->pPC;
            pStackState->pPC++;
            Word = (a << 24) | (b << 16) | (c << 8) | d;
            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            Word += pStackState->pStack[(s16)((a << 8) | b)];
            if (OpCode == UIS_ADDR_D_THIS) {
                *pStackState->pStack = Word;
                pStackState->pStack++;
            } else {
                *pStackState->pStack = *(s32*)Word;
                pStackState->pStack++;
            }
            break;
        }
        case UIS_PUT_D_THIS: {  // store the top at a local's pointer plus an offset
            u32 Word;
            u32 a;
            u32 b;
            u32 c;
            u32 d;

            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            c = *pStackState->pPC;
            pStackState->pPC++;
            d = *pStackState->pPC;
            pStackState->pPC++;
            Word = (a << 24) | (b << 16) | (c << 8) | d;
            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            Word += pStackState->pStack[(s16)((a << 8) | b)];
            *(s32*)Word = pStack[-1];
            pStackState->pStack--;
            break;
        }
        case UIS_CALOFFSET_THIS: {  // push a local's pointer plus an offset
            u32 Word;
            u32 a;
            u32 b;
            u32 c;
            u32 d;

            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            c = *pStackState->pPC;
            pStackState->pPC++;
            d = *pStackState->pPC;
            pStackState->pPC++;
            Word = (a << 24) | (b << 16) | (c << 8) | d;
            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            pStack = pStackState->pStack;
            Word += pStack[(s16)((a << 8) | b)];
            *pStack = Word;
            pStackState->pStack++;
            break;
        }
        case UIS_MOD:  // int remainder
            pStack[-2] = pStack[-2] % pStack[-1];
            pStackState->pStack--;
            break;
        case UIS_GET_ELEMENT_S:
        case UIS_GET_ELEMENT_D:
        case UIS_GET_ELEMENT_D_THIS:
        case UIS_GET_ELEMENT_ADDR:
        case UIS_ADDR_ELEMENT_S:
        case UIS_ADDR_ELEMENT_D:
        case UIS_ADDR_ELEMENT_D_THIS: {
            // Read an array element, or push its address. An array is a count of dimensions, their
            // sizes, then the elements; an index out of range becomes the dimension's last.
            int dim;
            s32* pArrayHeader;
            s32 offset;
            s32 idxSize;
            s32 nDimens;
            s32 consume;

            pArrayHeader = NULL;
            offset = 0;
            idxSize = 1;
            consume = 0;
            switch (OpCode) {
            case UIS_GET_ELEMENT_ADDR:
                consume = 1;
                pArrayHeader = (s32*)pStack[pStack[-1] - 1];
                break;
            case UIS_GET_ELEMENT_S:
            case UIS_ADDR_ELEMENT_S:
                consume = 1;
                pArrayHeader = &pStack[pStack[-1] - 1];
                break;
            case UIS_GET_ELEMENT_D:
            case UIS_ADDR_ELEMENT_D:
                pArrayHeader = (s32*)pStack[-1];
                consume = 1;
                break;
            case UIS_GET_ELEMENT_D_THIS:
            case UIS_ADDR_ELEMENT_D_THIS: {
                u32 Word;
                u32 a;
                u32 b;
                u32 c;
                u32 d;

                consume = 0;
                a = *pStackState->pPC;
                pStackState->pPC++;
                b = *pStackState->pPC;
                pStackState->pPC++;
                c = *pStackState->pPC;
                pStackState->pPC++;
                d = *pStackState->pPC;
                pStackState->pPC++;
                Word = (a << 24) | (b << 16) | (c << 8) | d;
                a = *pStackState->pPC;
                pStackState->pPC++;
                b = *pStackState->pPC;
                pStackState->pPC++;
                Word += pStackState->pStack[(s16)((a << 8) | b)];
                pArrayHeader = (s32*)Word;
                break;
            }
            }
            nDimens = pArrayHeader[0];
            for (dim = 1; dim <= nDimens; dim++) {
                s32 dimIndex;
                s32 dimSize;

                dimIndex = pStack[-(dim + consume)];
                dimSize = pArrayHeader[dim];
                if (dimIndex >= dimSize || dimIndex < 0) {
                    dimIndex = dimSize - 1;
                }
                offset += idxSize * dimIndex;
                idxSize *= dimSize;
            }
            if (OpCode == UIS_ADDR_ELEMENT_S || OpCode == UIS_ADDR_ELEMENT_D
                || OpCode == UIS_ADDR_ELEMENT_D_THIS) {
                pStack[-(nDimens + consume)] = (s32)&pArrayHeader[nDimens + 1 + offset];
            } else {
                pStack[-(nDimens + consume)] = pArrayHeader[nDimens + 1 + offset];
            }
            pStackState->pStack -= nDimens - (1 - consume);
            break;
        }
        case UIS_PUT_ELEMENT_S:  // write an array element; the indexes work the same way
        case UIS_PUT_ELEMENT_D:
        case UIS_PUT_ELEMENT_D_THIS:
        case UIS_PUT_ELEMENT_ADDR: {
            int dim;
            s32* pArrayHeader;
            s32 offset;
            s32 idxSize;
            s32 nDimens;
            s32 consume;

            pArrayHeader = NULL;
            offset = 0;
            idxSize = 1;
            consume = 0;
            switch (OpCode) {
            case UIS_PUT_ELEMENT_ADDR:
                consume = 1;
                pArrayHeader = (s32*)pStack[pStack[-1] - 1];
                break;
            case UIS_PUT_ELEMENT_S:
                consume = 1;
                pArrayHeader = &pStack[pStack[-1] - 1];
                break;
            case UIS_PUT_ELEMENT_D:
                pArrayHeader = (s32*)pStack[-1];
                consume = 1;
                break;
            case UIS_PUT_ELEMENT_D_THIS: {
                u32 Word;
                u32 a;
                u32 b;
                u32 c;
                u32 d;

                consume = 0;
                a = *pStackState->pPC;
                pStackState->pPC++;
                b = *pStackState->pPC;
                pStackState->pPC++;
                c = *pStackState->pPC;
                pStackState->pPC++;
                d = *pStackState->pPC;
                pStackState->pPC++;
                Word = (a << 24) | (b << 16) | (c << 8) | d;
                a = *pStackState->pPC;
                pStackState->pPC++;
                b = *pStackState->pPC;
                pStackState->pPC++;
                Word += pStackState->pStack[(s16)((a << 8) | b)];
                pArrayHeader = (s32*)Word;
                break;
            }
            }
            nDimens = pArrayHeader[0];
            for (dim = 1; dim <= nDimens; dim++) {
                s32 dimIndex;
                s32 dimSize;

                dimIndex = pStack[-(dim + 1 + consume)];
                dimSize = pArrayHeader[dim];
                if (dimIndex >= dimSize || dimIndex < 0) {
                    dimIndex = dimSize - 1;
                }
                offset += idxSize * dimIndex;
                idxSize *= dimSize;
            }
            pArrayHeader[nDimens + 1 + offset] = pStack[-1 - consume];
            pStackState->pStack -= nDimens + 1 + consume;
            break;
        }
        case UIS_PUSH_MULTIPLE: {  // push n copies of the top
            s32 Word;
            s32 i;
            u8 a;
            u8 b;
            u8 c;
            u8 d;

            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            c = *pStackState->pPC;
            pStackState->pPC++;
            d = *pStackState->pPC;
            pStackState->pPC++;
            Word = ((u32)a << 24) | (b << 16) | (c << 8) | d;
            for (i = 0; i < Word; i++) {
                pStack[i] = pStack[-1];
            }
            pStackState->pStack += Word;
            break;
        }
        case UIS_POP_MULTIPLE: {  // drop n words
            s32 Word;
            u8 a;
            u8 b;
            u8 c;
            u8 d;

            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            c = *pStackState->pPC;
            pStackState->pPC++;
            d = *pStackState->pPC;
            pStackState->pPC++;
            Word = ((u32)a << 24) | (b << 16) | (c << 8) | d;
            pStackState->pStack -= Word;
            break;
        }
        case UIS_COPY_MULTIPLE: {  // push a copy of the top n words
            s32 i;
            s32 Word;
            u8 a;
            u8 b;
            u8 c;
            u8 d;

            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            c = *pStackState->pPC;
            pStackState->pPC++;
            d = *pStackState->pPC;
            pStackState->pPC++;
            Word = ((u32)a << 24) | (b << 16) | (c << 8) | d;
            for (i = 0; i < Word; i++) {
                pStack[i] = pStack[i - Word];
            }
            pStackState->pStack += Word;
            break;
        }
        case UIS_FILL_ARRAY_S:  // fill an array with a value
        case UIS_FILL_ARRAY_D:
        case UIS_FILL_ARRAY_D_THIS: {
            int i;
            s32* pArrayHeader;
            s32 nDimens;
            s32 nElems;
            s32 consume;

            pArrayHeader = NULL;
            nElems = 1;
            consume = 0;
            switch (OpCode) {
            case UIS_FILL_ARRAY_S:
                consume = 1;
                pArrayHeader = &pStack[pStack[-1] - 1];
                break;
            case UIS_FILL_ARRAY_D:
                pArrayHeader = (s32*)pStack[-1];
                consume = 1;
                break;
            case UIS_FILL_ARRAY_D_THIS: {
                u32 Word;
                u32 a;
                u32 b;
                u32 c;
                u32 d;

                consume = 0;
                a = *pStackState->pPC;
                pStackState->pPC++;
                b = *pStackState->pPC;
                pStackState->pPC++;
                c = *pStackState->pPC;
                pStackState->pPC++;
                d = *pStackState->pPC;
                pStackState->pPC++;
                Word = (a << 24) | (b << 16) | (c << 8) | d;
                a = *pStackState->pPC;
                pStackState->pPC++;
                b = *pStackState->pPC;
                pStackState->pPC++;
                Word += pStackState->pStack[(s16)((a << 8) | b)];
                pArrayHeader = (s32*)Word;
                break;
            }
            }
            nDimens = pArrayHeader[0];
            for (i = 1; i <= nDimens; i++) {
                nElems *= pArrayHeader[i];
            }
            for (i = 0; i < nElems; i++) {
                pArrayHeader[nDimens + 1 + i] = pStack[-1 - consume];
            }
            pStackState->pStack -= consume + 1;
            break;
        }
        case UIS_PATCH_STRING: {  // the address of one of the screen file's texts (0 past the last)
            u32 idxString;

            idxString = pStack[-1];
            if (idxString < pScreen->pScrData->NumStrings) {
                pStack[-1] = (s32)&pScreen->pScrData->Strings[idxString];
            } else {
                pStack[-1] = 0;
            }
            break;
        }
        case UIS_VISIBILITY_CHANGE: {
            // Meant to tell the objects in a control or layer that it is shown or hidden, but
            // UISUpdateVisibility does nothing.
            u32 Word;
            u32 a;
            u32 b;
            u32 c;
            u32 d;
            s16 nIndex;

            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            c = *pStackState->pPC;
            pStackState->pPC++;
            d = *pStackState->pPC;
            pStackState->pPC++;
            Word = (a << 24) | (b << 16) | (c << 8) | d;
            a = *pStackState->pPC;
            pStackState->pPC++;
            b = *pStackState->pPC;
            pStackState->pPC++;
            nIndex = (a << 8) | b;
            a = *pStackState->pPC;
            pStackState->pPC++;
            Word += pStackState->pStack[nIndex];
            UISUpdateVisibility(pInfo, pScreen, a, (void*)Word, pStack[-1]);
            pStackState->pStack--;
            break;
        }
        case UIS_IS_TIMER_LOADED: {  // whether a rate function is loaded
            UISControlInfoT* pControlInfo = (UISControlInfoT*)*--pStackState->pStack;
            u32 RateFncID = *--pStackState->pStack;

            *pStackState->pStack = UISFindRateFnc(pInfo, pControlInfo, RateFncID) < pInfo->NumRateFncs;
            pStackState->pStack++;
            break;
        }
        case UIS_MOVE_SCREEN: {  // move a screen in the drawing order
            s32 iDir;
            u32 PackID;

            iDir = *--pStackState->pStack;
            PackID = *--pStackState->pStack;
            ThreadInfo.ScreenInfo.GroupID = PackID;
            ThreadInfo.ScreenInfo.ScreenID = PackID >> 16;
            ThreadInfo.ScreenInfo.ParentGroupID = pScreen->GroupID;
            ThreadInfo.ScreenInfo.ParentScreenID = pScreen->ScreenID;
            ThreadInfo.ScreenInfo.iDir = iDir;
            UISAddThreadAction(ThreadInfo.ScreenInfo.ParentGroupID, ThreadInfo.ScreenInfo.ParentScreenID,
                               pInfo, UISThreadAction_MoveScreen, &ThreadInfo, 0, NULL);
            break;
        }
        case UIS_ENABLE_CONTROLLER: {  // ignore a controller (bEnabled set) or listen to it; negative: all
            s32 iController;
            s32 bEnabled;
            u32 iMask;

            bEnabled = *--pStackState->pStack;
            iController = *--pStackState->pStack;
            iMask = iController >= 0 ? 1 << iController : UISSCREEN_ALL_CONTROLLERS;
            if (bEnabled != 0) {
                pScreen->ControllerDisable |= iMask;
            } else {
                pScreen->ControllerDisable &= ~iMask;
            }
            break;
        }
        case UIS_IS_CONTROLLER_ENABLED: {  // whether the screen listens to a controller
            s32 iController;

            iController = *--pStackState->pStack;
            *pStackState->pStack = (pScreen->ControllerDisable & (1 << iController)) == 0;
            pStackState->pStack++;
            break;
        }
        case UIS_STR_GETSIZE: {  // how many characters a text can have
            UISStringT* pString;

            pString = (UISStringT*)*--pStackState->pStack;
            if (pString != NULL) {
                pStackState->pStack[-1] = pString->length;
            } else {
                pStackState->pStack[-1] = 0;
            }
            break;
        }
        case UIS_STR_TOUPPER: {  // a text to upper case
            UISStringT* pString;
            u32 idxChar;

            pString = (UISStringT*)*--pStackState->pStack;
            if (pString != NULL) {
                for (idxChar = 0; idxChar < pString->length; idxChar++) {
                    if (pString->ptr[idxChar] >= 'a' && pString->ptr[idxChar] <= 'z') {
                        pString->ptr[idxChar] -= 'a' - 'A';
                    }
                }
            }
            break;
        }
        case UIS_STR_TOLOWER: {  // a text to lower case
            UISStringT* pString;
            u32 idxChar;

            pString = (UISStringT*)*--pStackState->pStack;
            if (pString != NULL) {
                for (idxChar = 0; idxChar < pString->length; idxChar++) {
                    if (pString->ptr[idxChar] >= 'A' && pString->ptr[idxChar] <= 'Z') {
                        pString->ptr[idxChar] += 'a' - 'A';
                    }
                }
            }
            break;
        }
        case UIS_STR_REPLACE: {  // replace pFind by pReplace throughout a text
            UISStringT* pReplace;
            UISStringT* pFind;
            UISStringT* pString;
            u32 nFindLength;
            u32 nStringLength;
            u32 nReplaceLength;
            u32 idxChar;
            s32 nGrow;
            u32 idxText;
            u8 bMatch;
            u32 nGrowCopy;

            pReplace = (UISStringT*)*--pStackState->pStack;
            pFind = (UISStringT*)*--pStackState->pStack;
            pString = (UISStringT*)*--pStackState->pStack;
            if (pString != NULL && pFind != NULL && pReplace != NULL) {
                nStringLength = strlen(pString->ptr);
                // fake match: 64-bit round trips that leave the two lengths unchanged
                nStringLength = (u32)((s64)((u64)(u32)nStringLength << 32) >> 32);
                nStringLength = (u32)(u64)(u32)nStringLength;
                nFindLength = strlen(pFind->ptr);
                nFindLength = (u32)((s64)((u64)(u32)nFindLength << 32) >> 32);
                nFindLength = (u32)(u64)(u32)nFindLength;
                nReplaceLength = strlen(pReplace->ptr);
                // fake match: one test split in three, each with a ?: whose arms are equal
                if (nStringLength != 0) {
                    nReplaceLength = nStringLength != 0 ? nReplaceLength : (u32)(s32)nReplaceLength;
                    if (nFindLength != 0) {
                        nStringLength = nFindLength != 0 ? nStringLength : (u32)(s32)nStringLength;
                        if (nStringLength >= nFindLength) {
                            nReplaceLength =
                                nStringLength >= nFindLength ? nReplaceLength : (u32)(s32)nReplaceLength;
                            nGrow = nReplaceLength - nFindLength;
                            // fake match: nGrowCopy is nGrow, so `nGrow | nGrowCopy` is nGrow
                            nGrowCopy = nGrow;
                            for (idxChar = 0; idxChar < nStringLength - nFindLength + 1; idxChar++) {
                                bMatch = 1;
                                for (idxText = idxChar; idxText < idxChar + nFindLength; idxText++) {
                                    if (idxText >= pString->length) {
                                        bMatch = 0;
                                        break;
                                    }
                                    if (pString->ptr[idxText] != pFind->ptr[idxText - idxChar]) {
                                        bMatch = 0;
                                        break;
                                    }
                                }
                                if (bMatch) {
                                    // fake match: idxChar is unchanged here and in the nGrow < 0 branch
                                    idxChar = bMatch ? idxChar : (u32)(s32)idxChar;
                                    if (nGrow > 0) {
                                        for (idxText = pString->length - 1;
                                             idxText >= idxChar + (nGrow | nGrowCopy); idxText--) {
                                            pString->ptr[idxText] =
                                                pString->ptr[idxText - (nGrow | nGrowCopy)];
                                        }
                                    } else if (nGrow < 0) {
                                        idxText = idxChar + nReplaceLength;
                                        idxChar = nGrow < 0 ? idxChar : (u32)(s32)idxChar;
                                        for (; idxText <= pString->length + (nGrow | nGrowCopy); idxText++) {
                                            pString->ptr[idxText] =
                                                pString->ptr[idxText - (nGrow | nGrowCopy)];
                                        }
                                    }
                                    for (idxText = idxChar;
                                         idxText < idxChar + nReplaceLength && idxText < pString->length;
                                         idxText++) {
                                        pString->ptr[idxText] = pReplace->ptr[idxText - idxChar];
                                    }
                                    idxChar += nReplaceLength - 1;
                                }
                            }
                        }
                    }
                }
            }
            break;
        }
        case UIS_SCREEN_DRAW_DEBUG: {  // hand a text to the game's debug-text callback
            UISStringT* pString;

            pString = (UISStringT*)*--pStackState->pStack;
            if (pString != NULL && pInfo->pScreenDrawDebugFnc != NULL && pScreen != NULL) {
                pInfo->pScreenDrawDebugFnc(pScreen->GroupID, pScreen->ScreenID, pString->ptr);
            }
            break;
        }
        }
    }
    return UISPROCESS_CONTINUE;
}
