// UISUtils.c: the helpers of EA's UI Studio library, the menu screens' runtime. They find screens and
// the handlers their nodes have for an event, run a handler's script, format text (a printf of its
// own), hold the colours nodes are drawn with and send hints to the nodes of a screen.

#include "frontend/uistudio.h"

void _ParseHints(UISInfoT* pInfo, UISScreenT* pScreen, UISStackInfoT* pStackInfo, u32 idxControl, u32 HINT,
                 s32 nParam, s32* pParam);
char* _WriteFloat(char* buf, char* eob, s32 width, s32 precision, f32 fval);

// .bss, reverse address order
UISColorVectorT _MultiplerColorFactor;
UISColorVectorT _AdditiveColorFactor;

// Whether one of pControl's groups links to the node pControlInfo belongs to.
static inline u8 _IsChildOfControl(UISScrDataT* pScrData, UISControlT* pControl,
                                   UISControlInfoT* pControlInfo) {
    UISLayerT* pLayer;
    UISObjT* pObj;
    u32 idxLayer;
    u32 idxObj;

    for (idxLayer = 0; idxLayer < pControl->NumLayers; idxLayer++) {
        pLayer = pControl->Layers[idxLayer];
        for (idxObj = 0; idxObj < pLayer->NumObjs; idxObj++) {
            pObj = &pLayer->Objs[idxObj];
            if (pObj->PluginIndex == 0xFFFF && pScrData->Controls[pObj->nNode].pControlInfo == pControlInfo) {
                return 1;
            }
        }
    }
    return 0;
}

// The info of the first node pControl links to whose IsEnabled is set, or NULL.
static inline UISControlInfoT* _GetFirstEnableControl(UISScrDataT* pScrData, UISControlT* pControl) {
    UISLayerT* pLayer;
    UISObjT* pObj;
    UISControlInfoT* pControlInfo;
    u32 idxLayer;
    u32 idxObj;

    for (idxLayer = 0; idxLayer < pControl->NumLayers; idxLayer++) {
        pLayer = pControl->Layers[idxLayer];
        for (idxObj = 0; idxObj < pLayer->NumObjs; idxObj++) {
            pObj = &pLayer->Objs[idxObj];
            if (pObj->PluginIndex == 0xFFFF) {
                pControlInfo = pScrData->Controls[pObj->nNode].pControlInfo;
                if (pControlInfo->IsEnabled != 0) return pControlInfo;
            }
        }
    }
    return NULL;
}

// Copies sz to buf, padded with spaces to width characters (on the left, or on the right when
// leftadjust), stopping at eob. Returns the end of the copy.
// Register note: the walking copies p and s and their declaration order (after nAbs, before
// nCount) give EA's r22-r25 in both inlined copies.
static inline char* _WriteString(char* buf, char* eob, const char* sz, s32 width, u8 leftadjust) {
    s32 nAbs;
    char* p;
    const char* s;
    s32 nCount;
    s32 nPad;
    s32 len;
    s32 i;

    nAbs = width;
    p = buf;
    s = sz;
    nCount = 0;
    if (width < 0) {
        nAbs = -width;
    }
    len = strlen(s);
    if (!leftadjust) {
        nPad = nAbs - len;
        while (nCount < nPad) {
            nCount++;
            *p++ = ' ';
        }
    }
    while (*s != 0) {
        *p++ = *s++;
        nCount++;
        if (p == eob) break;
    }
    if (leftadjust == 1) {
        for (i = nCount; i < nAbs; i++) {
            *p++ = ' ';
        }
    }
    return p;
}

// The index of a loaded screen, or the number of screens when it is not loaded. Written out, not
// through UIS_FindScreen: returning an inlined call adds a copy of the index (88.6 -> 90.5%).
// fake match: scheduled once, not twice: EA's entry block has `li idx` between the two u16 masks,
// which only the single scheduling pass gives (twice puts the li last). Code is unchanged.
#pragma scheduling once
u16 UISFindScreen(UISInfoT* pInfo, u16 GroupID, u16 ScreenID) {
    u16 idx;
    UISScreenT* pScreen;

    for (idx = 0; idx < pInfo->NumScreens; idx++) {
        pScreen = &pInfo->Screens[idx];
        if (pScreen->GroupID == GroupID && pScreen->ScreenID == ScreenID) break;
    }
    return idx;
}
#pragma scheduling reset

// A node's handler of the kind marked 0x8000 for an event.
u8* UISFindEventPC(UISControlT* pControl, u32 EventID) {
    u32 idxMap;
    for (idxMap = 0; idxMap < pControl->NumMaps; idxMap++) {
        UISMapT* pMap = &pControl->Maps[idxMap];
        if ((pMap->ControlIndex & 0x8000) && pMap->EventID == (u16)EventID) {
            return pMap->pFnc;
        }
    }
    return NULL;
}

// A node's plain handler (neither kind bit) with the given ID for an event.
// fake match: scheduled once, not twice: EA's entry block has `li idxMap` between the two masks,
// which only the single scheduling pass gives (twice puts the li last). Code is unchanged.
#pragma scheduling once
u8* UISFindSubControlEventPC(UISControlT* pControl, u16 idxControl, u32 EventID) {
    u32 idxMap;
    int nId = idxControl;
    for (idxMap = 0; idxMap < pControl->NumMaps; idxMap++) {
        UISMapT* pMap = &pControl->Maps[idxMap];
        if (!(pMap->ControlIndex & 0xC000) && pMap->EventID == (u16)EventID &&
            (pMap->ControlIndex & 0x2FFF) == nId) {
            return pMap->pFnc;
        }
    }
    return NULL;
}
#pragma scheduling reset

// The node's handler of the kind marked 0x4000 for an event.
u8* _UISFindHintPC(UISControlT* pControl, u32 HintID) {
    u32 idxMap;
    for (idxMap = 0; idxMap < pControl->NumMaps; idxMap++) {
        UISMapT* pMap = &pControl->Maps[idxMap];
        if ((pMap->ControlIndex & 0x4000) && pMap->EventID == (u16)HintID) {
            return pMap->pFnc;
        }
    }
    return NULL;
}

// Pushes a call frame on pStackInfo (the saved word, the extra word, both argument lists, the node's
// info and a 0) and runs pcEvent on it. The frame stays on the stack only when the script
// returns 3 (it paused).
s32 UISExecuteFnc(UISInfoT* pInfo, UISScreenT* pScreen, UISControlInfoT* pControlInfo,
                  UISStackInfoT* pStackInfo, u8* pcEvent, s32 nParam, s32* pParam, u32 nAppend,
                  const s32* pAppend, u8 bUseChannel, s32 Channel, s32* pReturn) {
    // fake match: pStackCopy is pStackInfo through a void* copy, declared first; the local's higher
    // variable number makes the allocator colour it before pStackBase and pReturn (EA's r31).
    UISStackInfoT* pStackCopy = (UISStackInfoT*)(void*)pStackInfo;
    s32* pStackBase;
    u32 idxParam;
    s32 rVal;
    void* pScriptCopy = pcEvent;

    // fake match: pScriptCopy is pcEvent, so this OR leaves pcEvent unchanged. The frontend cannot
    // fold the OR of two variables; it stays as `or r11,r7,r7` (the original's `mr r11,r7`, the
    // same encoding), which the allocator never coalesces, so pcEvent leaves r7 as in EA.
    pcEvent = (u8*)((u32)pcEvent | (u32)pScriptCopy);
    pStackBase = pStackCopy->pStack;
    if (pReturn == NULL) {
        *pStackBase = 0;
    } else {
        *pStackBase = *pReturn;
    }
    pStackCopy->pStack++;
    if (bUseChannel) {
        *pStackCopy->pStack = Channel;
        pStackCopy->pStack++;
    }
    for (idxParam = 0; idxParam < nParam; idxParam++) {
        *pStackCopy->pStack = pParam[idxParam];
        pStackCopy->pStack++;
    }
    for (idxParam = 0; idxParam < nAppend; idxParam++) {
        *pStackCopy->pStack = pAppend[idxParam];
        pStackCopy->pStack++;
    }
    *pStackCopy->pStack = (s32)pControlInfo;
    pStackCopy->pStack++;
    *pStackCopy->pStack = 0;
    pStackCopy->pStack++;
    pStackCopy->pPC = pcEvent;
    rVal = UISStackProcess(pInfo, pStackBase, pStackCopy, pScreen, pControlInfo);
    if (pReturn != NULL) {
        *pReturn = *pStackBase;
    }
    if (rVal != UISPROCESS_DOMODAL) {
        pStackCopy->pStack = pStackBase;
    }
    return rVal;
}

f32* UISGetActionPtrValue(s32 Action, UISControlInfoT* pControlInfo) {
    switch (Action) {
    case UIS_ACTION_ROTATION_X:
        return &pControlInfo->Transform.Rotation.x;
    case UIS_ACTION_ROTATION_Y:
        return &pControlInfo->Transform.Rotation.y;
    case UIS_ACTION_ROTATION_Z:
        return &pControlInfo->Transform.Rotation.z;
    case UIS_ACTION_TRANSLATE_X:
        return &pControlInfo->Transform.Offset.x;
    case UIS_ACTION_TRANSLATE_Y:
        return &pControlInfo->Transform.Offset.y;
    case UIS_ACTION_TRANSLATE_Z:
        return &pControlInfo->Transform.Offset.z;
    case UIS_ACTION_SCALE_X:
        return &pControlInfo->Transform.Scale.x;
    case UIS_ACTION_SCALE_Y:
        return &pControlInfo->Transform.Scale.y;
    case UIS_ACTION_SCALE_Z:
        return &pControlInfo->Transform.Scale.z;
    case UIS_ACTION_PIVOT_X:
        return &pControlInfo->Transform.Pivot.x;
    case UIS_ACTION_PIVOT_Y:
        return &pControlInfo->Transform.Pivot.y;
    case UIS_ACTION_PIVOT_Z:
        return &pControlInfo->Transform.Pivot.z;
    case UIS_ACTION_ADD_ALPHA:
        return &pControlInfo->Transform.AdditiveFactor.a;
    case UIS_ACTION_ADD_RED:
        return &pControlInfo->Transform.AdditiveFactor.r;
    case UIS_ACTION_ADD_GREEN:
        return &pControlInfo->Transform.AdditiveFactor.g;
    case UIS_ACTION_ADD_BLUE:
        return &pControlInfo->Transform.AdditiveFactor.b;
    case UIS_ACTION_MULTIPLY_ALPHA:
        return &pControlInfo->Transform.MultiplerFactor.a;
    case UIS_ACTION_MULTIPLY_RED:
        return &pControlInfo->Transform.MultiplerFactor.r;
    case UIS_ACTION_MULTIPLY_GREEN:
        return &pControlInfo->Transform.MultiplerFactor.g;
    case UIS_ACTION_MULTIPLY_BLUE:
        return &pControlInfo->Transform.MultiplerFactor.b;
    default:
        return &pControlInfo->Transform.MultiplerFactor.a;
    }
}

UISColorVectorT* UISGetColorMultipler(void) {
    return &_MultiplerColorFactor;
}

UISColorVectorT* UISGetColorAdditive(void) {
    return &_AdditiveColorFactor;
}

void UISSetColorMultipler(f32 r, f32 g, f32 b, f32 a) {
    // fake match: the original stores the fourth value second
    _MultiplerColorFactor.r = r;
    _MultiplerColorFactor.a = a;
    _MultiplerColorFactor.g = g;
    _MultiplerColorFactor.b = b;
}

// The values every node is drawn with: _ParseObjects adds a node's Transform.AdditiveFactor to the first and
// multiplies its Transform.MultiplerFactor into the second for the node's children.
void UISSetColorAdditive(f32 r, f32 g, f32 b, f32 a) {
    // fake match: the original stores the fourth value second
    _AdditiveColorFactor.r = r;
    _AdditiveColorFactor.a = a;
    _AdditiveColorFactor.g = g;
    _AdditiveColorFactor.b = b;
}

// Writes fval with precision decimals (6 when negative), padded with spaces to width characters, into
// buf up to eob. Returns the end of what it wrote.
char* _WriteFloat(char* buf, char* eob, s32 width, s32 precision, f32 fval) {
    char revStr[64];
    s32 nDigits;
    s32 sign;
    f32 fRound;
    s32 i;
    f32 fraction;
    f32 nextVal;
    s32 nPad;

    nDigits = 0;
    if (precision < 0) {
        precision = 6;
    }
    sign = fval < 0.0f;
    if (sign) {
        fval = -fval;
    }
    fRound = 0.5f;
    for (i = 0; i < precision; i++) {
        fRound = 0.1f * fRound;
    }
    fval += fRound;
    fraction = fval - (s32)fval;
    do {
        nextVal = fval / 10.0f;
        revStr[nDigits++] = (s32)(fval - (s32)nextVal * 10) + '0';
        fval = nextVal;
    } while (fval >= 1.0f);
    if (sign) {
        revStr[nDigits++] = '-';
    }
    if (width != 0) {
        for (nPad = width - (precision + nDigits + (precision != 0)); nPad > 0; nPad--) {
            revStr[nDigits++] = ' ';
        }
    }
    while (--nDigits >= 0 && buf < eob) {
        *buf++ = revStr[nDigits];
    }
    if (precision != 0 && buf < eob) {
        *buf++ = '.';
        do {
            fraction *= 10.0f;
            // (int) and (s32) (a long) are separate conversions to the compiler: EA stores the
            // digit and the whole part as two words.
            *buf++ = (int)fraction + '0';
            fraction -= (s32)fraction;
        } while (--precision != 0 && buf < eob);
    }
    return buf;
}

// fake match: UISSprintf's 'x' case as an inline. Inlined code gets the frontend's goto
// cleanup that a large function body skips, which places the output loop's preheader at the
// end of UISSprintf as in EA's code. Code is unchanged.
static inline char* _WriteHex(char* buf, char* eob, u32 uval, s32 width, char pad, s32 caseDelta) {
    s32 nDigits;
    s32 nPad;
    char c;
    char revStr[12];

    nDigits = 0;
    do {
        c = (uval & 0xF) + '0';
        if (c > '9') {
            c += caseDelta + 'a' - '9' - 1;
        }
        uval >>= 4;
        revStr[nDigits++] = c;
    } while (uval != 0);
    if (width != 0) {
        for (nPad = width - nDigits; nPad > 0; nPad--) {
            revStr[nDigits++] = pad;
        }
    }
    while (--nDigits >= 0 && buf < eob) {
        *buf++ = revStr[nDigits];
    }
    return buf;
}

// fake match: UISSprintf's 'd' case as an inline, for the same preheader placement as
// _WriteHex. `bUnsigned ^ 1` for !bUnsigned (it is 0 or 1) gives EA's xori, and
// `sign = ival >> 31` inside the && EA's srwi. whose result is the sign kept in r0. The caller
// passes its own u as ival, which keeps EA's `mr r11,r7` before the negate. Code is unchanged.
static inline char* _WriteInt(char* buf, char* eob, u32 ival, s32 width, char pad, s32 bUnsigned) {
    s32 nDigits;
    s32 nPad;
    s32 sign;
    char revStr[20];
    u32 val;

    nDigits = 0;
    sign = 0;
    val = ((bUnsigned ^ 1) && (sign = ival >> 31)) ? -ival : ival;
    do {
        revStr[nDigits++] = val + '0' - val / 10 * 10;
        val /= 10;
    } while (val != 0);
    if (width != 0) {
        for (nPad = width - sign - nDigits; nPad > 0; nPad--) {
            revStr[nDigits++] = pad;
        }
    }
    if (sign) {
        revStr[nDigits++] = '-';
    }
    while (--nDigits >= 0 && buf < eob) {
        *buf++ = revStr[nDigits];
    }
    return buf;
}

// fake match: UISSprintf's start pointer read through an inline whose parameter is changed (the
// dead p++), so the parameter is a frontend variable numbered before every other inline's; the
// start then ranks lowest of the saved registers (EA's r26). Returns p unchanged.
static inline char* fn_8016B844_Get(char* p) {
    return p++;
}

// Formats fmt with pParam into buf (destSize bytes). Returns the length written, or -1.
s32 UISSprintf(char* buf, s32 destSize, const char* fmt, s32 nParam, const UISParamT* pParam) {
    // Register note: this declaration order gives EA's c r7, pad r8 and caseDelta r0.
    char* eob;
    s32 iParam;
    s32 caseDelta;
    u32 u;
    s32 width;
    s32 precision;
    s32 bUpper;
    s32 bUnsigned;
    u8 leftadjust;
    char c;
    char pad;
    char* buf0;

    buf0 = fn_8016B844_Get(buf);
    eob = buf + destSize;
    leftadjust = 0;
    if (buf == NULL || destSize == 0 || fmt == NULL) return -1;
    iParam = 0;
    while ((c = *fmt++) != 0 && buf < eob) {
        if (c == '%') {
            bUnsigned = 0;
            width = 0;
            precision = -1;
            c = *fmt++;
            pad = ' ';
            if (c == '-') {
                leftadjust = 1;
                c = *fmt++;
            }
            if (c == '0') {
                pad = c;
                c = *fmt++;
            }
            while (c >= '0' && c <= '9') {
                width = width * 10 + c - '0';
                c = *fmt++;
            }
            if (c == '.') {
                c = *fmt++;
            }
            if (c >= '0' && c <= '9') {
                precision = c - '0';
                c = *fmt++;
            }
            while (c >= '0' && c <= '9') {
                precision = precision * 10 + c - '0';
                c = *fmt++;
            }
            bUpper = 0;
            if (c >= 'A' && c <= 'Z') {
                bUpper = 1;
            }
            caseDelta = bUpper ? 'A' - 'a' : 0;
            switch (c) {
            case 'c':
                *buf++ = pParam[iParam++].iValue;
                continue;
            case 's': {
                UISStringT* pText = pParam[iParam++].strAddr;
                if (pText->ptr != NULL) {
                    buf = _WriteString(buf, eob, pText->ptr, width, leftadjust);
                } else {
                    buf = _WriteString(buf, eob, "(null)", width, leftadjust);
                }
                continue;
            }
            case 'u':
                bUnsigned = 1;
            case 'd':
            case 'i':
                u = pParam[iParam++].u;
                buf = _WriteInt(buf, eob, u, width, pad, bUnsigned);
                continue;
            case 'f':
                buf = _WriteFloat(buf, eob, width, precision, pParam[iParam++].fValue);
                continue;
            case 'X':
            case 'p':
            case 'x':
                u = pParam[iParam++].u;
                buf = _WriteHex(buf, eob, u, width, pad, caseDelta);
                continue;
            }
        }
        if (c != 0) {
            *buf++ = c;
        }
    }
    *buf++ = '\0';
    return buf - (buf0 + 1);
}

// Formats pFormatStr's text with pParam into pString's buffer.
void UISStringFormat(u32 pScrData, UISStringT* pString, UISStringT* pFormatStr, s32 nParam,
                     const UISParamT* pParam) {
    if (pFormatStr != NULL && pString != NULL) {
        UISSprintf(pString->ptr, pString->length, pFormatStr->ptr, nParam, pParam);
    }
}

// Finds the node that links to pControlInfo's node and returns the info of the first node it links to
// whose IsEnabled is set.
UISControlInfoT* UISFindSiblingEnableControl(UISScreenT* pScreen, UISControlInfoT* pControlInfo) {
    UISScrDataT* pScrData;
    u32 idxControl;

    pScrData = pScreen->pScrData;
    for (idxControl = 0; idxControl < pScrData->NumControls; idxControl++) {
        UISControlT* pControl = &pScrData->Controls[idxControl];
        if (_IsChildOfControl(pScrData, pControl, pControlInfo)) {
            return _GetFirstEnableControl(pScrData, pControl);
        }
    }
    return NULL;
}

// Moves a loaded screen iDir places up or down the screen table, one swap at a time, keeping
// the current screen, the rate functions and the ModalStack records on the screens they named.
void UISMoveScreenDrawPosition(UISInfoT* pInfo, u16 GroupID, u16 ScreenID, s32 iDir) {
    s32 nScreens;
    s32 nLimit;
    s32 iScreen;
    s32 iMovements;
    s32 idxOld;
    s32 idxNew;
    u32 idxRate;
    u32 idxModals;
    s32 increment;
    UISScreenT TempScreen;

    iScreen = UISFindScreen(pInfo, GroupID, ScreenID);
    nScreens = pInfo->NumScreens;
    if (iScreen < nScreens) {
        if (iDir >= 0) {
            iMovements = iDir;
            increment = 1;
        } else {
            iMovements = -iDir;
            increment = -1;
        }
        idxNew = iScreen;
        // fake match: nLimit is always nScreens; its second assignment in the loop keeps EA's copy of
        // the count (`mr r28,r8`) from being propagated away.
        nLimit = nScreens;
        while (iMovements-- != 0) {
            idxOld = idxNew;
            idxNew += increment;
            if (idxNew >= nLimit || idxNew < 0) break;
            nLimit = nScreens;
            if (pInfo->ActiveScreenIdx == idxNew) {
                pInfo->ActiveScreenIdx = idxOld;
            } else if (pInfo->ActiveScreenIdx == idxOld) {
                pInfo->ActiveScreenIdx = idxNew;
            }
            for (idxRate = 0; idxRate < pInfo->NumRateFncs; idxRate++) {
                if (pInfo->RateFncs[idxRate].pScreen == &pInfo->Screens[idxNew]) {
                    pInfo->RateFncs[idxRate].pScreen = &pInfo->Screens[idxOld];
                } else if (pInfo->RateFncs[idxRate].pScreen == &pInfo->Screens[idxOld]) {
                    pInfo->RateFncs[idxRate].pScreen = &pInfo->Screens[idxNew];
                }
            }
            for (idxModals = 0; idxModals < pInfo->NumModals; idxModals++) {
                if (pInfo->ModalStack[idxModals].pScreen == &pInfo->Screens[idxNew]) {
                    pInfo->ModalStack[idxModals].pScreen = &pInfo->Screens[idxOld];
                } else if (pInfo->ModalStack[idxModals].pScreen == &pInfo->Screens[idxOld]) {
                    pInfo->ModalStack[idxModals].pScreen = &pInfo->Screens[idxNew];
                }
            }
            memcpy(&TempScreen, &pInfo->Screens[idxNew], sizeof(UISScreenT));
            memcpy(&pInfo->Screens[idxNew], &pInfo->Screens[idxOld], sizeof(UISScreenT));
            memcpy(&pInfo->Screens[idxOld], &TempScreen, sizeof(UISScreenT));
        }
    }
}

// Runs the 0x4000 handlers for an event of node idxControl and of every node it links to, the linked
// nodes first.
void _ParseHints(UISInfoT* pInfo, UISScreenT* pScreen, UISStackInfoT* pStackInfo, u32 idxControl, u32 HINT,
                 s32 nParam, s32* pParam) {
    UISControlT* pControl;
    u32 idxMap;
    u8* pcEvent;

    // fake match: the byte offset as a 64-bit product (low word = idxControl * 20, the same address as
    // Controls[idxControl]); its dead high word (li 20; mulhw) goes first in the pre-allocation schedule,
    // which moves the pInfo copy after the pScrData load as in the original, and is deleted later.
    pControl = (UISControlT*)((u8*)pScreen->pScrData->Controls + (s32)idxControl * (s64)sizeof(UISControlT));
    for (idxMap = 0; idxMap < pControl->NumMaps; idxMap++) {
        UISMapT* pMap = &pControl->Maps[idxMap];
        if (pMap->EventID == 0xFFFF) {
            _ParseHints(pInfo, pScreen, pStackInfo, pMap->nNode, HINT, nParam, pParam);
        }
    }
    // The node's script for the event (_UISFindHintPC's search). The original has _UISFindHintPC
    // inlined here and called only at the deepest inlined level; a static inline copy of it matches
    // better (93%) but adds a function the original does not have, so the unit could not link.
    pcEvent = _UISFindHintPC(pControl, HINT);
    if (pcEvent != NULL) {
        UISExecuteFnc(pInfo, pScreen, pControl->pControlInfo, pStackInfo, pcEvent, nParam, pParam, 0, NULL, 0,
                      0, NULL);
    }
}

void UISDoHint(UISInfoT* pInfo, u32 Hint, s32 nParms, s32* pParam) {
    u32 idxScreen;
    u32 numScreens = pInfo->NumScreens;
    for (idxScreen = 0; idxScreen < numScreens; idxScreen++) {
        UISScreenT* pScreen = &pInfo->Screens[idxScreen];
        pInfo->CriticalRegions |= 2;
        _ParseHints(pInfo, pScreen, &pInfo->EventStack, 0, Hint, nParms, pParam);
        pInfo->CriticalRegions &= ~2;
    }
}

// Send an event to every screen. While the studio is busy (flag 2: sending an event; 4: running
// its rate functions), it is queued on the event stack instead.
void UISProcessHint(UISInfoT* pInfo, u32 Hint, s32 nParms, s32* pParam) {
    UISThreadGroupInfoT ThreadInfo;
    if ((pInfo->CriticalRegions & 2) || (pInfo->CriticalRegions & 4)) {
        ThreadInfo.GenericInfo.Data[0] = Hint;
        UISAddThreadAction(-1, -1, pInfo, UISThreadAction_HINT, &ThreadInfo, nParms, pParam);
    } else {
        UISDoHint(pInfo, Hint, nParms, pParam);
    }
}
