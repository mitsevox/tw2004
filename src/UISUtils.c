// UISUtils.c: the helpers of EA's UI Studio library, the menu screens' runtime. They find screens and
// the handlers their nodes have for an event, run a handler's script, format text (a printf of its
// own), hold the colors nodes are drawn with and send hints to the nodes of every screen.

#include "frontend/uistudio.h"

static void _ParseHints(UISInfoT* pInfo, UISScreenT* pScreen, UISStackInfoT* pStackInfo, u32 idxControl,
                        u32 HINT, u32 nParam, s32* pParam);
static char* _WriteFloat(f32 fval, char* buf, char* eob, s32 width, s32 precision);

// What the colors of the nodes being drawn are multiplied by and have added. _ParseObjects works each
// node's own factors in while it draws the node's children.
static UISColorVectorT _MultiplerColorFactor;
static UISColorVectorT _AdditiveColorFactor;

// The index of a loaded screen, or the number of screens when it is not loaded.
// fake match: scheduled once for this function only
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

// The script a node runs for an event sent to it, or NULL.
u8* UISFindEventPC(UISControlT* pControl, u32 EventID) {
    u32 idxMap;
    for (idxMap = 0; idxMap < pControl->NumMaps; idxMap++) {
        UISMapT* pMap = &pControl->Maps[idxMap];
        if ((pMap->ControlIndex & UISMAP_EVENT) && pMap->EventID == (u16)EventID) {
            return pMap->pFnc;
        }
    }
    return NULL;
}

// The script a node runs for an event of node idxControl, which it links to, or NULL.
// fake match: scheduled once for this function only
#pragma scheduling once
u8* UISFindSubControlEventPC(UISControlT* pControl, u16 idxControl, u32 EventID) {
    u32 idxMap;
    for (idxMap = 0; idxMap < pControl->NumMaps; idxMap++) {
        UISMapT* pMap = &pControl->Maps[idxMap];
        if (!(pMap->ControlIndex & (UISMAP_EVENT | UISMAP_HINT)) && pMap->EventID == (u16)EventID &&
            (pMap->ControlIndex & UISMAP_CONTROL_MASK) == idxControl) {
            return pMap->pFnc;
        }
    }
    return NULL;
}
#pragma scheduling reset

// The script a node runs for a hint, or NULL.
static u8* _UISFindHintPC(UISControlT* pControl, u32 HintID) {
    u32 idxMap;
    for (idxMap = 0; idxMap < pControl->NumMaps; idxMap++) {
        UISMapT* pMap = &pControl->Maps[idxMap];
        if ((pMap->ControlIndex & UISMAP_HINT) && pMap->EventID == (u16)HintID) {
            return pMap->pFnc;
        }
    }
    return NULL;
}

// Runs the script pcEvent on a call frame it pushes on pStackInfo: the word *pReturn (0 without one), which
// the script can change, Channel when bUseChannel, the arguments at pParam and at pAppend, the node's info
// and a 0. The frame stays on the stack only when the script pauses (UISPROCESS_DOMODAL).
s32 UISExecuteFnc(UISInfoT* pInfo, UISScreenT* pScreen, UISControlInfoT* pControlInfo,
                  UISStackInfoT* pStackInfo, u8* pcEvent, u32 nParam, s32* pParam, u32 nAppend,
                  const s32* pAppend, u8 bUseChannel, s32 Channel, s32* pReturn) {
    UISStackInfoT* pStackCopy = (UISStackInfoT*)(void*)pStackInfo;  // fake match: a redundant copy
    s32* pStackBase;
    u32 idxParam;
    s32 rVal;
    void* pScriptCopy = pcEvent;

    // fake match: pScriptCopy is pcEvent, so this OR leaves pcEvent unchanged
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

f32* UISGetActionPtrValue(u32 Action, UISControlInfoT* pControlInfo) {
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
    _MultiplerColorFactor.r = r;
    _MultiplerColorFactor.a = a;
    _MultiplerColorFactor.g = g;
    _MultiplerColorFactor.b = b;
}

void UISSetColorAdditive(f32 r, f32 g, f32 b, f32 a) {
    _AdditiveColorFactor.r = r;
    _AdditiveColorFactor.a = a;
    _AdditiveColorFactor.g = g;
    _AdditiveColorFactor.b = b;
}

// Writes ival in decimal, as a signed number when bsigned, padded in front with pad to width characters,
// into buf up to eob. Returns the end of what it wrote.
static inline char* _WriteInt(u32 ival, char* buf, char* eob, char pad, s32 width, s32 bsigned) {
    char revStr[12];
    s32 i;
    s32 n;
    s32 sign;
    u32 val;

    n = 0;
    sign = 0;
    val = (bsigned && (sign = ival >> 31)) ? -ival : ival;
    do {
        revStr[n++] = val + '0' - val / 10 * 10;
        val /= 10;
    } while (val != 0);
    if (width != 0) {
        for (i = width - sign - n; i > 0; i--) {
            revStr[n++] = pad;
        }
    }
    if (sign) {
        revStr[n++] = '-';
    }
    while (--n >= 0 && buf < eob) {
        *buf++ = revStr[n];
    }
    return buf;
}

// Writes fval with precision decimals (6 when negative), padded in front with spaces to width characters,
// into buf up to eob. Returns the end of what it wrote.
static char* _WriteFloat(f32 fval, char* buf, char* eob, s32 width, s32 precision) {
    char revStr[64];
    s32 n;
    s32 sign;
    f32 round;
    s32 i;
    f32 fraction;
    f32 nextVal;
    s32 nPad;

    n = 0;
    if (precision < 0) {
        precision = 6;
    }
    sign = fval < 0.0f;
    if (sign) {
        fval = -fval;
    }
    round = 0.5f;
    for (i = 0; i < precision; i++) {
        round = 0.1f * round;
    }
    fval += round;
    fraction = fval - (s32)fval;
    do {
        nextVal = fval / 10.0f;
        revStr[n++] = (s32)(fval - (s32)nextVal * 10) + '0';
        fval = nextVal;
    } while (fval >= 1.0f);
    if (sign) {
        revStr[n++] = '-';
    }
    if (width != 0) {
        for (nPad = width - (precision + n + (precision != 0)); nPad > 0; nPad--) {
            revStr[n++] = ' ';
        }
    }
    while (--n >= 0 && buf < eob) {
        *buf++ = revStr[n];
    }
    if (precision != 0 && buf < eob) {
        *buf++ = '.';
        do {
            fraction *= 10.0f;
            *buf++ = (int)fraction + '0';
            fraction -= (s32)fraction;
        } while (--precision != 0 && buf < eob);
    }
    return buf;
}

// Writes uval in hexadecimal, padded in front with pad to width characters, into buf up to eob. caseDelta
// is added to the letter digits: 0, or the step from lower to upper case. Returns the end of what it
// wrote.
static inline char* _WriteHex(u32 uval, char* buf, char* eob, s32 width, char pad, s32 caseDelta) {
    char c;
    char revStr[10];
    s32 i;
    s32 n;

    n = 0;
    do {
        c = (uval & 0xF) + '0';
        if (c > '9') {
            c += caseDelta + 'a' - '9' - 1;
        }
        uval >>= 4;
        revStr[n++] = c;
    } while (uval != 0);
    if (width != 0) {
        for (i = width - n; i > 0; i--) {
            revStr[n++] = pad;
        }
    }
    while (--n >= 0 && buf < eob) {
        *buf++ = revStr[n];
    }
    return buf;
}

// Copies s to buf, up to eob, padded with spaces to width characters: after it when leftadjust, else
// before it. Returns the end of what it wrote.
static inline char* _WriteString(const char* s, char* buf, char* eob, s32 width, u8 leftadjust) {
    char* pDest;
    const char* pSrc;
    s32 nWritten;
    s32 len;
    s32 i;

    pDest = buf;
    pSrc = s;
    nWritten = 0;
    if (width < 0) {
        width = -width;
    }
    len = strlen(pSrc);
    if (!leftadjust) {
        i = width - len;
        while (nWritten < i) {
            nWritten++;
            *pDest++ = ' ';
        }
    }
    while (*pSrc != 0) {
        *pDest++ = *pSrc++;
        nWritten++;
        if (pDest == eob) break;
    }
    if (leftadjust == 1) {
        for (i = nWritten; i < width; i++) {
            *pDest++ = ' ';
        }
    }
    return pDest;
}

// fake match: an identity: the buf++ is dead
static inline char* _SameString(char* buf) {
    return buf++;
}

// The studio's printf: formats fmt with pParam into buf (destSize bytes). Takes %c %s %d %i %u %f %x
// %X %p, with '-' (%s only), '0', a width and a precision. Returns the length written, or -1 with no
// buffer, a buffer of no size or no format.
static s32 UISSprintf(char* buf, s32 destSize, const char* fmt, u32 nParam, const UISParamT* pParam) {
    s32 width;
    s32 precision;
    s32 caseDelta;
    s32 bUnsigned;
    s32 bUpper;
    u32 uval;
    char c;
    char pad;
    char* buf0;
    char* eob;
    u8 leftadjust;
    s32 iParam;

    buf0 = _SameString(buf);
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
                    buf = _WriteString(pText->ptr, buf, eob, width, leftadjust);
                } else {
                    buf = _WriteString("(null)", buf, eob, width, leftadjust);
                }
                continue;
            }
            case 'u':
                bUnsigned = 1;
            case 'd':
            case 'i':
                uval = pParam[iParam++].iValue;
                buf = _WriteInt(uval, buf, eob, pad, width, bUnsigned ^ 1);
                continue;
            case 'f':
                buf = _WriteFloat(pParam[iParam++].fValue, buf, eob, width, precision);
                continue;
            case 'X':
            case 'p':
            case 'x':
                uval = pParam[iParam++].iValue;
                buf = _WriteHex(uval, buf, eob, width, pad, caseDelta);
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
void UISStringFormat(UISScrDataT* pScrData, UISStringT* pString, UISStringT* pFormatStr, u32 nParam,
                     const UISParamT* pParam) {
    if (pFormatStr != NULL && pString != NULL) {
        UISSprintf(pString->ptr, pString->length, pFormatStr->ptr, nParam, pParam);
    }
}

// Whether one of pControl's layers links to the node pControlInfo belongs to.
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
            if (pObj->PluginIndex == UISOBJ_LINK
                && pScrData->Controls[pObj->nNode].pControlInfo == pControlInfo) {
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
            if (pObj->PluginIndex == UISOBJ_LINK) {
                pControlInfo = pScrData->Controls[pObj->nNode].pControlInfo;
                if (pControlInfo->IsEnabled != 0) return pControlInfo;
            }
        }
    }
    return NULL;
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

// Moves a loaded screen iDir places up (or down when negative) the screen table, which is the drawing
// order, one swap at a time and no further than the table's end. The current screen, the rate functions
// and the ModalStack records stay with the screens they named.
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
        // fake match: nLimit is always nScreens, and is assigned again in the loop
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

// Runs the scripts that node idxControl and every node below it have for a hint, the linked nodes' first.
static void _ParseHints(UISInfoT* pInfo, UISScreenT* pScreen, UISStackInfoT* pStackInfo, u32 idxControl,
                        u32 HINT, u32 nParam, s32* pParam) {
    UISControlT* pControl;
    u32 idxMap;
    UISMapT* pMap;
    u8* pcEvent;

    // fake match: Controls[idxControl], with the byte offset as a 64-bit product
    pControl = (UISControlT*)((u8*)pScreen->pScrData->Controls + idxControl * (u64)sizeof(UISControlT));
    for (idxMap = 0; idxMap < pControl->NumMaps; idxMap++) {
        pMap = &pControl->Maps[idxMap];
        if (pMap->EventID == UISMAP_LINK) {
            _ParseHints(pInfo, pScreen, pStackInfo, pMap->nNode, HINT, nParam, pParam);
        }
    }
    pcEvent = _UISFindHintPC(pControl, HINT);
    if (pcEvent != NULL) {
        UISExecuteFnc(pInfo, pScreen, pControl->pControlInfo, pStackInfo, pcEvent, nParam, pParam, 0, NULL, 0,
                      0, NULL);
    }
}

// Sends a hint to every screen's node 0 and the nodes below it.
void UISDoHint(UISInfoT* pInfo, u32 Hint, u32 nParms, s32* pParam) {
    u32 idxScreen;
    u32 numScreens = pInfo->NumScreens;
    for (idxScreen = 0; idxScreen < numScreens; idxScreen++) {
        UISScreenT* pScreen = &pInfo->Screens[idxScreen];
        pInfo->CriticalRegions |= UISINFO_SENDING_EVENT;
        _ParseHints(pInfo, pScreen, &pInfo->EventStack, 0, Hint, nParms, pParam);
        pInfo->CriticalRegions &= ~UISINFO_SENDING_EVENT;
    }
}

// Sends a hint to every screen. While the studio is sending an event or another hint, or running its rate
// functions, the hint is queued on the action stack instead.
void UISProcessHint(UISInfoT* pInfo, u32 Hint, u32 nParms, s32* pParam) {
    UISThreadGroupInfoT ThreadInfo;
    if ((pInfo->CriticalRegions & UISINFO_SENDING_EVENT)
        || (pInfo->CriticalRegions & UISINFO_RUNNING_RATEFNCS)) {
        ThreadInfo.GenericInfo.Data[0] = Hint;
        UISAddThreadAction(UISSCREEN_NONE, UISSCREEN_NONE, pInfo, UISThreadAction_HINT, &ThreadInfo, nParms,
                           pParam);
    } else {
        UISDoHint(pInfo, Hint, nParms, pParam);
    }
}
