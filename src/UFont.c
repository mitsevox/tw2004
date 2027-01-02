// UFont.c: the text layer over LLFont.c. It keeps the font slots and the current text settings
// (FO_SFontPacket), and draws strings with them: at once, or queued with a copy of the settings until
// FO_vAddAllToDisplayList (FO_EAddMode).

#include "engine.h"

static void FO_vClearPacketLists(void);
static void FO_LoadFontStreamCallback(TStreamData* xpStreamData_p);
static char* FO_chpCopyString(char* chpString_p);
static f32  FO_GetStringSizeInFont(char* szText, int nFont);
static void FO_vSetFontContext(void);
static void FO_vRestoreFontContext(void);
static void FO_CalcGradientInvSpan(FO_SFontPacket* pPacket);
static void FO_SetDrawMode(FO_SFont* pFont, s32 nDrawMode);
static void FO_UpdateDrawMode(FO_SFont* pFont, FO_SFontPacket* pPacket);
static s32  FO_GetDrawMode(FO_SFont* pFont);

// An 'sfn ' object's id is its font's slot, plus this bit, which has no effect.
#define UFONT_STREAM_ID_UNUSED_FLAG 0x80

static UFontState gUFontState __attribute__((aligned(32)));
UFontState* gpUFontState = &gUFontState;

// Empties every font's queue and both pools.
static void FO_vClearPacketLists(void) {
    int iFont;

    for (iFont = 0; iFont < UFONT_NUM_FONTS; iFont++) {
        gpUFontState->apQueue[iFont] = NULL;
    }
    gpUFontState->pQueueNext = gpUFontState->pQueuePool;
    gpUFontState->pStringNext = gpUFontState->pStrings;
}

// An 'sfn ' object: loads its font into the slot its id names, then frees the object.
static void FO_LoadFontStreamCallback(TStreamData* xpStreamData_p) {
    s32 bFlag;
    u32 uId;

    bFlag = 0;
    uId = xpStreamData_p->uId;
    if (uId & UFONT_STREAM_ID_UNUSED_FLAG) {
        bFlag = 1;
    }
    FO_LoadFontIntoSlot(uId & ~UFONT_STREAM_ID_UNUSED_FLAG, xpStreamData_p->pData, bFlag);
    Circular_MemFreeFunc(xpStreamData_p);
}

// Sets up the text system: no fonts, nothing queued, the default settings.
void FO_vInitModule(void) {
    int i;

    Stream_RegisterLoadChunkCallback('sfn ', FO_LoadFontStreamCallback);
    FO_InitPalettes(gpUFontState);
    gpUFontState->pQueuePool = Circular_MemAllocFunc(UFONT_MAX_QUEUED_STRINGS * sizeof(FO_SFontPacket),
                                                     MEMTYPE_LOW, 16, "UFont.c", 293);
    gpUFontState->pStrings = Circular_MemAllocFunc(UFONT_QUEUED_TEXT_SIZE, MEMTYPE_LOW, 16, "UFont.c", 303);
    FO_vClearPacketLists();
    FO_vSetDefaultStates();
    for (i = 0; i < UFONT_NUM_FONTS; i++) {
        gpUFontState->apFonts[i] = NULL;
    }
}

// Frees the fonts still loaded and the queue's memory.
void FO_vCloseModule(void) {
    int i;

    for (i = 0; i < UFONT_NUM_FONTS; i++) {
        if (gpUFontState->apFonts[i] != NULL) {
            FO_vFreeFont(gpUFontState->apFonts[i]);
        }
    }
    FO_ClosePalettes_Empty(gpUFontState);
    Circular_MemFreeFunc(gpUFontState->pQueuePool);
    Circular_MemFreeFunc(gpUFontState->pStrings);
}

// Queues strings from now on and resets most text settings (the custom color, the gradient stops,
// the position, the wrap box, and the shadow's color and offset keep theirs; the shadow itself is off).
void FO_vSetDefaultStates(void) {
    FO_SFontPacket* spCurStatePacket;

    FO_vSetCurrentAddMode(FO_ADD_QUEUED);
    spCurStatePacket = FO_spGetCurrentPacket();
    spCurStatePacket->fSpacingScale = 1.0f;
    spCurStatePacket->fWidthScale = 1.0f;
    spCurStatePacket->fHeightScale = 1.0f;
    spCurStatePacket->fUnreadScreenScaleX = 1.0f;
    spCurStatePacket->fScreenScaleY = 1.0f;
    spCurStatePacket->nFont = 0;
    spCurStatePacket->nColor = FO_COLOR_WHITE;
    spCurStatePacket->bWordWrap = 0;
    spCurStatePacket->uTextFlags = 0;
    spCurStatePacket->nAreaLeft = 0;
    spCurStatePacket->nAreaTop = 0;
    spCurStatePacket->nAreaWidth = 1;
    spCurStatePacket->nAreaHeight = 1;
    spCurStatePacket->bFixedPitch = 0;
    spCurStatePacket->fFixedAdvance = 1.0f;
    spCurStatePacket->fLineSpacing = 1.0f;
    spCurStatePacket->fAngle = 0.0f;
    spCurStatePacket->fAlignPointX = 0.5f;
    spCurStatePacket->fAlignPointY = 0.5f;
    spCurStatePacket->uGradientFlags = 0;
    spCurStatePacket->fGradientStart = 0.0f;
    spCurStatePacket->fGradientEnd = 1.0f;
    FO_CalcGradientInvSpan(spCurStatePacket);
}

// Loads a font from its file's data into a slot.
void FO_LoadFontIntoSlot(u32 uSlot, void* pData, s32 bUnused) {
    gpUFontState->apFonts[uSlot] = FO_spLoadFontFromStream(pData, gpUFontState);
}

void FO_FreeFontInSlot(int nSlot) {
    FO_vFreeFont(gpUFontState->apFonts[nSlot]);
    gpUFontState->apFonts[nSlot] = NULL;
}

void FO_SetCurrentFont(s32 nFont) {
    FO_SFontPacket* spCurPacket;

    spCurPacket = FO_spGetCurrentPacket();
    spCurPacket->nFont = nFont;
}

// Sets whether the next strings are drawn at once or queued.
void FO_vSetCurrentAddMode(FO_EAddMode eAddMode_p) {
    gpUFontState->nAddMode = eAddMode_p;
}

FO_EAddMode FO_eGetCurrentAddMode(void) {
    return gpUFontState->nAddMode;
}

// Copies a string to the end of the queued text and returns the copy.
static char* FO_chpCopyString(char* chpString_p) {
    char* chpBase;
    char* chpCurrent;

    chpBase = gpUFontState->pStringNext;
    chpCurrent = chpBase;
    while (*chpString_p != '\0') {
        *chpCurrent++ = *chpString_p++;
    }
    *chpCurrent++ = '\0';
    gpUFontState->pStringNext = chpCurrent;
    return chpBase;
}

// Draws a string with the current settings, or queues it with a copy of them (the add mode).
void FO_vAddStringToDisplayList(f32 fPositionX_p, f32 fPositionY_p, char* chpString_p) {
    s32 nSavedDrawMode;
    FO_SFontPacket* spCurStatePacket;
    FO_SFontPacket* spListPacket;
    FO_SFont* spCurFont;

    switch (gpUFontState->nAddMode) {
    case FO_ADD_AT_ONCE:
        spCurStatePacket = FO_spGetCurrentPacket();
        spCurFont = gpUFontState->apFonts[spCurStatePacket->nFont];
        spCurStatePacket->fX = fPositionX_p;
        spCurStatePacket->fY = fPositionY_p;
        nSavedDrawMode = FO_GetDrawMode(spCurFont);
        FO_UpdateDrawMode(spCurFont, spCurStatePacket);
        FO_vSetFontContext();
        FO_InitFontTexture(spCurFont, gpUFontState);
        FO_vAddPacketToFontSequence(spCurFont, spCurStatePacket, chpString_p);
        FO_vFlushText(spCurFont);
        FO_SetDrawMode(spCurFont, nSavedDrawMode);
        FO_vRestoreFontContext();
        break;
    case FO_ADD_QUEUED:
        spCurStatePacket = FO_spGetCurrentPacket();
        spListPacket = gpUFontState->pQueueNext++;
        Mem_cpy(spListPacket, spCurStatePacket, sizeof(FO_SFontPacket));
        spListPacket->pNext = gpUFontState->apQueue[spCurStatePacket->nFont];
        gpUFontState->apQueue[spCurStatePacket->nFont] = spListPacket;
        spListPacket->szText = FO_chpCopyString(chpString_p);
        spListPacket->fX = fPositionX_p;
        spListPacket->fY = fPositionY_p;
        FO_CalcGradientInvSpan(spListPacket);
        FO_UpdateDrawMode(gpUFontState->apFonts[spCurStatePacket->nFont], spCurStatePacket);
        break;
    }
}

// Draws every queued string, font by font (a font's newest first), then empties the queues.
void FO_vAddAllToDisplayList(void) {
    int iFont;
    FO_SFontPacket* spFontPacket;
    FO_SFont* spFont;

    FO_vSetFontContext();
    for (iFont = 0; iFont < UFONT_NUM_FONTS; iFont++) {
        spFont = gpUFontState->apFonts[iFont];
        if (spFont != NULL) {
            spFontPacket = gpUFontState->apQueue[iFont];
            if (spFontPacket != NULL) {
                FO_InitFontTexture(spFont, gpUFontState);
                do {
                    FO_vAddPacketToFontSequence(spFont, spFontPacket, NULL);
                    spFontPacket = spFontPacket->pNext;
                } while (spFontPacket != NULL);
                FO_vFlushText(spFont);
            }
            FO_ResetDrawMode(spFont);
        }
    }
    FO_vClearPacketLists();
    FO_vRestoreFontContext();
}

// Squeezes the area the next strings are placed in about the middle of the screen (1: the whole area).
// Only the vertical scale has an effect.
void FO_SetScreenScale(f32 fScaleX, f32 fScaleY) {
    FO_SFontPacket* spCurPacket;

    spCurPacket = FO_spGetCurrentPacket();
    spCurPacket->fUnreadScreenScaleX = fScaleX;
    spCurPacket->fScreenScaleY = fScaleY;
}

// Sets how far apart the next strings' characters are, as a multiple of the font's own spacing.
void FO_vSetCurrentSpacingScaleFactor(f32 fSpacingScaleFactor_p) {
    FO_SFontPacket* spCurPacket;

    spCurPacket = FO_spGetCurrentPacket();
    spCurPacket->fSpacingScale = fSpacingScaleFactor_p;
}

// Sets how wide and tall the next strings are drawn, as a multiple of the font's own size.
void FO_vSetCurrentScaleFactor(f32 fWidthScaleFactor_p, f32 fHeightScaleFactor_p) {
    FO_SFontPacket* spCurPacket;

    spCurPacket = FO_spGetCurrentPacket();
    spCurPacket->fWidthScale = fWidthScaleFactor_p;
    spCurPacket->fHeightScale = fHeightScaleFactor_p;
}

// A string's width, as a fraction of the screen's, in the font of slot nFont, which becomes the
// current font.
static f32 FO_GetStringSizeInFont(char* szText, int nFont) {
    FO_SFontPacket* spCurPacket;

    FO_SetCurrentFont(nFont);
    spCurPacket = FO_spGetCurrentPacket();
    return FO_fComputeStringSize(gpUFontState->apFonts[spCurPacket->nFont], spCurPacket, szText);
}

// A string's width, as a fraction of the screen's, in the font of slot 4, which becomes the current
// font.
f32 FO_fGetStringSize(char* chpString_p) {
    return FO_GetStringSizeInFont(chpString_p, 4);
}

// Sets whether the next strings are wrapped inside the box FO_SetWordWrapBox sets.
void FO_SetWordWrap(s32 bWordWrap) {
    FO_SFontPacket* spCurPacket;

    spCurPacket = FO_spGetCurrentPacket();
    spCurPacket->bWordWrap = bWordWrap;
}

// Sets how the next strings are aligned on their point, and whether they have a shadow.
void FO_vSetCurrentTextMode(FO_FTextMode flTextMode_p) {
    FO_SFontPacket* spCurPacket;

    spCurPacket = FO_spGetCurrentPacket();
    spCurPacket->uTextFlags = flTextMode_p;
}

// Sets the box that word wrap fits text into, in fractions of the screen.
void FO_SetWordWrapBox(f32 fX, f32 fY, f32 fWidth, f32 fHeight) {
    FO_SFontPacket* spCurPacket;

    spCurPacket = FO_spGetCurrentPacket();
    spCurPacket->aWrapBox[0] = fX;
    spCurPacket->aWrapBox[1] = fY;
    spCurPacket->aWrapBox[2] = fWidth;
    spCurPacket->aWrapBox[3] = fHeight;
}

// The first free font slot, or -1.
s32 FO_FindFreeFontSlot(void) {
    int i;

    for (i = 0; i < UFONT_NUM_FONTS; i++) {
        if (gpUFontState->apFonts[i] == NULL) {
            return i;
        }
    }
    return -1;
}

// Sets the renderer up for text: no depth test or writes, and fully clear pixels skipped.
static void FO_vSetFontContext(void) {
    FO_SetGXFontContext();
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 1);
    DS_vEnableZBufferUpdate(0);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_Flush();
}

// Puts the viewport and projection back, and the depth test and writes on.
static void FO_vRestoreFontContext(void) {
    FO_RestoreGXFontContext();
    DS_vEnableZBufferUpdate(1);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_Flush();
}

static void FO_CalcGradientInvSpan(FO_SFontPacket* pPacket) {
    pPacket->fGradientInvSpan = 1.0f / (pPacket->fGradientEnd - pPacket->fGradientStart);
}

static void FO_SetDrawMode(FO_SFont* pFont, s32 nDrawMode) {
    pFont->nDrawMode = nDrawMode;
}

// Puts a font in FO_DRAW_TURNED when a string's settings have a gradient or an angle.
static void FO_UpdateDrawMode(FO_SFont* pFont, FO_SFontPacket* pPacket) {
    if (pPacket->uGradientFlags != 0 || 0.0f != pPacket->fAngle) {
        pFont->nDrawMode = FO_DRAW_TURNED;
    }
}

static s32 FO_GetDrawMode(FO_SFont* pFont) {
    return pFont->nDrawMode;
}

// Packs an RGBA color of four 0..1 floats into four bytes.
void FO_PackColor(const f32* vColor, u8* pOut) {
    pOut[0] = (int)(255.0f * vColor[0]);
    pOut[1] = (int)(255.0f * vColor[1]);
    pOut[2] = (int)(255.0f * vColor[2]);
    pOut[3] = (int)(255.0f * vColor[3]);
}

FO_SFontPacket* FO_spGetCurrentPacket(void) {
    return &gpUFontState->ctx;
}
