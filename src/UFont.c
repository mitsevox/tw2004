// UFont.c: the text layer over LLFont.c. It keeps six font slots and the current text settings
// (FO_SFontPacket). In mode 0 a drawn string is queued with a copy of the settings and drawn in
// UFont_DrawQueue; in mode 1 it is drawn at once.

#include "engine.h"

static void FO_vClearPacketLists(void);
static void UFont_LoadFontFromStream(TStreamData* pObject);
static char* FO_chpCopyString(char* sz);
static f32  UFont_GetStringWidth(char* sz, int nFont);
static void FO_vSetFontContext(void);
static void FO_vRestoreFontContext(void);
static void fn_80012E00_CalcGradientScale(FO_SFontPacket* pCtx);
static void fn_80012E1C(FO_SFont* pFont, s32 v);
static void fn_80012E24(FO_SFont* pFont, FO_SFontPacket* pCtx);
static s32  fn_80012E4C(FO_SFont* pFont);

UFontState gUFontState __attribute__((aligned(32)));
UFontState* gpUFontState = &gUFontState;

// Empties every font's queue and both pools.
static void FO_vClearPacketLists(void) {
    gpUFontState->apQueue[0] = NULL;
    gpUFontState->apQueue[1] = NULL;
    gpUFontState->apQueue[2] = NULL;
    gpUFontState->apQueue[3] = NULL;
    gpUFontState->apQueue[4] = NULL;
    gpUFontState->apQueue[5] = NULL;
    gpUFontState->pQueueNext = gpUFontState->pQueuePool;
    gpUFontState->pStringNext = gpUFontState->pStrings;
}

// The 'sfn ' stream handler: loads the font into the slot its id names (bit 0x80 is a flag).
static void UFont_LoadFontFromStream(TStreamData* pObject) {
    s32 bFlag;
    u32 uId;

    bFlag = 0;
    uId = pObject->uId;
    if (uId & 0x80) {
        bFlag = 1;
    }
    UFont_LoadFont(uId & ~0x80, pObject->pData, bFlag);
    Circular_MemFreeFunc(pObject);
}

void FO_vInitModule(void) {
    Stream_RegisterLoadChunkCallback('sfn ', UFont_LoadFontFromStream);
    FO_InitPalettes(gpUFontState);
    gpUFontState->pQueuePool = Circular_MemAllocFunc(50 * sizeof(FO_SFontPacket), MEMTYPE_LOW, 0x10,
                                                     "UFont.c", 0x125);
    gpUFontState->pStrings = Circular_MemAllocFunc(0x1F4, MEMTYPE_LOW, 0x10, "UFont.c", 0x12F);
    FO_vClearPacketLists();
    UFont_ResetContext();
    gpUFontState->apFonts[0] = NULL;
    gpUFontState->apFonts[1] = NULL;
    gpUFontState->apFonts[2] = NULL;
    gpUFontState->apFonts[3] = NULL;
    gpUFontState->apFonts[4] = NULL;
    gpUFontState->apFonts[5] = NULL;
}

void FO_vCloseModule(void) {
    int i;

    for (i = 0; i < 6; i++) {
        if (gpUFontState->apFonts[i] != NULL) {
            FO_vFreeFont(gpUFontState->apFonts[i]);
        }
    }
    FO_ClosePalettes_Empty(gpUFontState);
    Circular_MemFreeFunc(gpUFontState->pQueuePool);
    Circular_MemFreeFunc(gpUFontState->pStrings);
}

// Sets mode 0 (queued) and resets most text settings (the color, the gradient stops, the
// position, the wrap box and the shadow keep theirs).
void UFont_ResetContext(void) {
    FO_SFontPacket* pCtx;

    FO_vSetCurrentAddMode(FO_ADD_QUEUED);
    pCtx = FO_spGetCurrentPacket();
    pCtx->fSpacingScale = 1.0f;
    pCtx->fWidthScale = 1.0f;
    pCtx->fHeightScale = 1.0f;
    pCtx->fUnreadScreenScaleX = 1.0f;
    pCtx->fScreenScaleY = 1.0f;
    pCtx->nFont = 0;
    pCtx->nColor = FO_COLOR_WHITE;
    pCtx->bWordWrap = 0;
    pCtx->uTextFlags = 0;
    pCtx->nAreaLeft = 0;
    pCtx->nAreaTop = 0;
    pCtx->nAreaWidth = 1;
    pCtx->nAreaHeight = 1;
    pCtx->bFixedPitch = 0;
    pCtx->fFixedAdvance = 1.0f;
    pCtx->fLineSpacing = 1.0f;
    pCtx->fAngle = 0.0f;
    pCtx->fAlignPointX = 0.5f;
    pCtx->fAlignPointY = 0.5f;
    pCtx->uGradientFlags = 0;
    pCtx->fGradientStart = 0.0f;
    pCtx->fGradientEnd = 1.0f;
    fn_80012E00_CalcGradientScale(pCtx);
}

// bFlag is read from the stream id but not used.
void UFont_LoadFont(u32 uSlot, void* pData, s32 bFlag) {
    gpUFontState->apFonts[uSlot] = FO_spLoadFontFromStream(pData, gpUFontState);
}

void UFont_FreeFont(int nSlot) {
    FO_vFreeFont(gpUFontState->apFonts[nSlot]);
    gpUFontState->apFonts[nSlot] = NULL;
}

void UFont_SetFont(s32 nFont) {
    FO_SFontPacket* pCtx;

    pCtx = FO_spGetCurrentPacket();
    pCtx->nFont = nFont;
}

void FO_vSetCurrentAddMode(s32 nMode) {
    gpUFontState->nAddMode = nMode;
}

s32 FO_eGetCurrentAddMode(void) {
    return gpUFontState->nAddMode;
}

// Copies a string into the text pool and returns the copy.
static char* FO_chpCopyString(char* sz) {
    char* szCopy;
    char* pDst;

    szCopy = gpUFontState->pStringNext;
    pDst = szCopy;
    while (*sz != '\0') {
        *pDst++ = *sz++;
    }
    *pDst++ = '\0';
    gpUFontState->pStringNext = pDst;
    return szCopy;
}

// Draws a string with the current settings: at once in mode 1, queued in mode 0.
void UFont_DrawString(char* sz, f32 fX, f32 fY) {
    s32 nOld;
    FO_SFontPacket* pCtx;
    FO_SFontPacket* pRec;
    FO_SFont* pFont;

    switch (gpUFontState->nAddMode) {
    case FO_ADD_AT_ONCE:
        pCtx = FO_spGetCurrentPacket();
        pFont = gpUFontState->apFonts[pCtx->nFont];
        pCtx->fX = fX;
        pCtx->fY = fY;
        nOld = fn_80012E4C(pFont);
        fn_80012E24(pFont, pCtx);
        FO_vSetFontContext();
        FO_InitFontTexture(pFont, gpUFontState);
        FO_vAddPacketToFontSequence(pFont, pCtx, sz);
        FO_vFlushText(pFont);
        fn_80012E1C(pFont, nOld);
        FO_vRestoreFontContext();
        break;
    case FO_ADD_QUEUED:
        pCtx = FO_spGetCurrentPacket();
        pRec = gpUFontState->pQueueNext++;
        Mem_cpy(pRec, pCtx, sizeof(FO_SFontPacket));
        pRec->pNext = gpUFontState->apQueue[pCtx->nFont];
        gpUFontState->apQueue[pCtx->nFont] = pRec;
        pRec->szText = FO_chpCopyString(sz);
        pRec->fX = fX;
        pRec->fY = fY;
        fn_80012E00_CalcGradientScale(pRec);
        fn_80012E24(gpUFontState->apFonts[pCtx->nFont], pCtx);
        break;
    }
}

// Draws every queued string, font by font, then empties the queues.
void UFont_DrawQueue(void) {
    int i;
    FO_SFontPacket* pRec;
    FO_SFont* pFont;

    FO_vSetFontContext();
    for (i = 0; i < 6; i++) {
        pFont = gpUFontState->apFonts[i];
        if (pFont != NULL) {
            pRec = gpUFontState->apQueue[i];
            if (pRec != NULL) {
                FO_InitFontTexture(pFont, gpUFontState);
                do {
                    FO_vAddPacketToFontSequence(pFont, pRec, NULL);
                    pRec = pRec->pNext;
                } while (pRec != NULL);
                FO_vFlushText(pFont);
            }
            FO_ResetDrawMode(pFont);
        }
    }
    FO_vClearPacketLists();
    FO_vRestoreFontContext();
}

void fn_80012B2C(f32 x0, f32 x1) {
    FO_SFontPacket* pCtx;

    pCtx = FO_spGetCurrentPacket();
    pCtx->fUnreadScreenScaleX = x0;
    pCtx->fScreenScaleY = x1;
}

// How far apart the characters of the next strings are, as a multiple of the font's own spacing.
void FO_vSetCurrentSpacingScaleFactor(f32 fSpacingScaleFactor_p) {
    FO_SFontPacket* pCtx;

    pCtx = FO_spGetCurrentPacket();
    pCtx->fSpacingScale = fSpacingScaleFactor_p;
}

// Sets how wide and tall the next strings are drawn, as a multiple of the font's own size.
void FO_vSetCurrentScaleFactor(f32 fWidthScaleFactor_p, f32 fHeightScaleFactor_p) {
    FO_SFontPacket* pCtx;

    pCtx = FO_spGetCurrentPacket();
    pCtx->fWidthScale = fWidthScaleFactor_p;
    pCtx->fHeightScale = fHeightScaleFactor_p;
}

// A string's width in font slot nFont (which becomes the current font).
static f32 UFont_GetStringWidth(char* sz, int nFont) {
    FO_SFontPacket* pCtx;

    UFont_SetFont(nFont);
    pCtx = FO_spGetCurrentPacket();
    return FO_fComputeStringSize(gpUFontState->apFonts[pCtx->nFont], pCtx, sz);
}

f32 fn_80012C30(char* sz) {
    return UFont_GetStringWidth(sz, 4);
}

void fn_80012C54_SetWordWrap(s32 v) {
    FO_SFontPacket* pCtx;

    pCtx = FO_spGetCurrentPacket();
    pCtx->bWordWrap = v;
}

// Sets how the next strings are drawn (FO_TEXT_*).
void FO_vSetCurrentTextMode(s32 uMode) {
    FO_SFontPacket* pCtx;

    pCtx = FO_spGetCurrentPacket();
    pCtx->uTextFlags = uMode;
}

// The box the next strings are word-wrapped in, when word wrap is on: its left and top, width and
// height, as fractions of the screen.
void UFont_SetWordWrapBox(f32 fX, f32 fY, f32 fWidth, f32 fHeight) {
    FO_SFontPacket* pCtx;

    pCtx = FO_spGetCurrentPacket();
    pCtx->aWrapBox[0] = fX;
    pCtx->aWrapBox[1] = fY;
    pCtx->aWrapBox[2] = fWidth;
    pCtx->aWrapBox[3] = fHeight;
}

// The first free font slot, or -1.
s32 UFont_FindFreeSlot(void) {
    int i;

    for (i = 0; i < 6; i++) {
        if (gpUFontState->apFonts[i] == NULL) {
            return i;
        }
    }
    return -1;
}

static void FO_vSetFontContext(void) {
    FO_SetGXFontContext();
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 1);
    DS_vEnableZBufferUpdate(0);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_Flush();
}

static void FO_vRestoreFontContext(void) {
    FO_RestoreGXFontContext();
    DS_vEnableZBufferUpdate(1);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_Flush();
}

static void fn_80012E00_CalcGradientScale(FO_SFontPacket* pCtx) {
    pCtx->fGradientInvSpan = 1.0f / (pCtx->fGradientEnd - pCtx->fGradientStart);
}

static void fn_80012E1C(FO_SFont* pFont, s32 v) {
    pFont->nDrawMode = v;
}

static void fn_80012E24(FO_SFont* pFont, FO_SFontPacket* pCtx) {
    if (pCtx->uGradientFlags != 0 || 0.0f != pCtx->fAngle) {
        pFont->nDrawMode = FO_DRAW_TURNED;
    }
}

static s32 fn_80012E4C(FO_SFont* pFont) {
    return pFont->nDrawMode;
}

// A colour of four 0-1 floats as four bytes.
void UFont_PackColor(const f32* pColor, u8* pOut) {
    pOut[0] = (int)(255.0f * pColor[0]);
    pOut[1] = (int)(255.0f * pColor[1]);
    pOut[2] = (int)(255.0f * pColor[2]);
    pOut[3] = (int)(255.0f * pColor[3]);
}

FO_SFontPacket* FO_spGetCurrentPacket(void) {
    return &gpUFontState->ctx;
}
