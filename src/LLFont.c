// LLFont.c: the font renderer under UFont.c: loads 'sfn ' fonts, sets GX up for text and draws a
// string's glyphs, turned, aligned, word-wrapped or with a shadow. Also GxUtil_Begin and GxUtil_End, the
// wrappers for GXBegin and GXEnd.

#include "engine.h"
#include "gx.h"

static f32 gFontSavedViewport[6];       // the viewport and projection to put back when the text is
static f32 gFontSavedProjection[7];     // drawn

// The glyph palettes: a gray level and an alpha (0x80 = opaque) for each of a texel's 16 values.
//   0  white, more solid with each value
//   1  gray darkening to solid black (8), then back up to solid gray
//   2  black fading out (1 to 4), then white turning solid (9), then solid white down to black
static GXColor gFontPaletteColors[FO_NUM_PALETTES][FO_NUM_PALETTE_COLORS] __attribute__((aligned(32))) = {
    {
        { 0xFF, 0xFF, 0xFF, 0x00 }, { 0xFF, 0xFF, 0xFF, 0x08 }, { 0xFF, 0xFF, 0xFF, 0x11 },
        { 0xFF, 0xFF, 0xFF, 0x19 }, { 0xFF, 0xFF, 0xFF, 0x22 }, { 0xFF, 0xFF, 0xFF, 0x2A },
        { 0xFF, 0xFF, 0xFF, 0x33 }, { 0xFF, 0xFF, 0xFF, 0x3B }, { 0xFF, 0xFF, 0xFF, 0x44 },
        { 0xFF, 0xFF, 0xFF, 0x4C }, { 0xFF, 0xFF, 0xFF, 0x55 }, { 0xFF, 0xFF, 0xFF, 0x5D },
        { 0xFF, 0xFF, 0xFF, 0x66 }, { 0xFF, 0xFF, 0xFF, 0x6E }, { 0xFF, 0xFF, 0xFF, 0x77 },
        { 0xFF, 0xFF, 0xFF, 0x80 },
    },
    {
        { 0x80, 0x80, 0x80, 0x00 }, { 0x6F, 0x6F, 0x6F, 0x07 }, { 0x5F, 0x5F, 0x5F, 0x0F },
        { 0x50, 0x50, 0x50, 0x17 }, { 0x3F, 0x3F, 0x3F, 0x20 }, { 0x2F, 0x2F, 0x2F, 0x4F },
        { 0x20, 0x20, 0x20, 0x5F }, { 0x0F, 0x0F, 0x0F, 0x6F }, { 0x00, 0x00, 0x00, 0x80 },
        { 0x12, 0x12, 0x12, 0x80 }, { 0x24, 0x24, 0x24, 0x80 }, { 0x36, 0x36, 0x36, 0x80 },
        { 0x48, 0x48, 0x48, 0x80 }, { 0x5B, 0x5B, 0x5B, 0x80 }, { 0x6D, 0x6D, 0x6D, 0x80 },
        { 0x80, 0x80, 0x80, 0x80 },
    },
    {
        { 0xFF, 0xFF, 0xFF, 0x00 }, { 0x00, 0x00, 0x00, 0x80 }, { 0x3F, 0x3F, 0x3F, 0x5F },
        { 0x7F, 0x7F, 0x7F, 0x3F }, { 0xBF, 0xBF, 0xBF, 0x1F }, { 0xFF, 0xFF, 0xFF, 0x19 },
        { 0xFF, 0xFF, 0xFF, 0x33 }, { 0xFF, 0xFF, 0xFF, 0x4C }, { 0xFF, 0xFF, 0xFF, 0x66 },
        { 0xFF, 0xFF, 0xFF, 0x80 }, { 0xCB, 0xCB, 0xCB, 0x80 }, { 0x98, 0x98, 0x98, 0x80 },
        { 0x65, 0x65, 0x65, 0x80 }, { 0x32, 0x32, 0x32, 0x80 }, { 0x00, 0x00, 0x00, 0x80 },
        { 0x00, 0x00, 0x00, 0x80 },
    },
};

// The text colors FO_SFontPacket.nColor picks from, as RGBA (0x80 = opaque).
u32 gFontColors[FO_NUM_COLORS] = {
    0x00000080, 0xFF404080, 0xFF000080, 0xFF000080, 0x40FF4080,
    0x00FF0080, 0x00400080, 0x4040FF80, 0x0000FF80, 0x00004080,
    0xA0A0A080, 0xFFFFFF80, 0xFFFF8080, 0xFFFF0080, 0xFF80FF80,
    0xFF00FF80, 0x80FFFF80, 0x00FFFF80, 0x00000000,
};

// A character the font has no glyph for is drawn as this one.
#define FO_MISSING_GLYPH 0xAC

static int FO_WordWrapString(FO_SFont* pFont, FO_SFontPacket* pPacket, u8 bDraw, char* szText);
static u32 FO_CalcGradientColor(FO_SFontPacket* pPacket, f32 fXScale, f32 fYScale, f32 fX, f32 fY);
static void FO_GXSetViewportv(const f32* pViewport);
static void FO_GXSetTexCoordGen(s32 nCoord, s32 nFunc, s32 nSrc, s32 nMtx);
static void FO_GXEnd(void);
static void FO_GXTexCoord2f32(f32 fU, f32 fV);
static void FO_GXColor1u32(s32 uColor);
static void FO_GXPosition2f32(f32 fX, f32 fY);

static u8 gbFontWordWrapping;           // FO_WordWrapString is drawing a string's lines

// Byte swaps for a stream stored little-endian.
#define FO_SWAP32(x) \
    (((u32)(x) >> 24) + (((x) & 0xFF0000) >> 8) + (((x) << 8) & 0xFF0000) + ((x) << 24))
#define FO_SWAP16(x) ((((x) & 0xFF00) >> 8) + (((x) << 8) & 0xFF00))

static f32 FO_OrderConstants(f32 fValue) {  // fake match: never called, orders the float constants
    return fValue + 1.0f;
}

// Makes a font from an 'sfn ' stream object's data: its glyphs, with their sizes and texture
// coordinates, and a 4-bit palette texture with the bitmap's rows reordered into GX's 8x8 tiles.
FO_SFont* FO_spLoadFontFromStream(void* pData, UFontState* pState) {
    u8* vpGenPtr;
    u8* pBytes;
    int nByte;
    FO_SFont* spFont;
    FO_SFontFileHeader* pFile;
    u8* pSrc;
    int nPalette;
    int nRowBytes;
    FO_SFontTexturePixel* pDst;
    s32 i;
    int nTileLine;
    FO_SFontCharacter* pGlyphRec;
    int nTileCol;
    int nTexHeight;
    int nTileRow;
    f32 fLeftU;
    f32 fTopV;
    f32 fRightU;
    f32 fBotV;

    pFile = (FO_SFontFileHeader*)pData;
    pBytes = (u8*)pData;
    if (((FO_SFontFileHeader*)pData)->uFlags > 100) { // flags this high: the bytes are the other way round
        pFile->nUnread1 = FO_SWAP32(pFile->nUnread1);
        pFile->nUnread2 = FO_SWAP32(pFile->nUnread2);
        pFile->nVersion = FO_SWAP16(pFile->nVersion);
        pFile->nGlyphs = FO_SWAP16(pFile->nGlyphs);
        pFile->uFlags = FO_SWAP32(pFile->uFlags);
        pFile->nGlyphsOffset = FO_SWAP32(pFile->nGlyphsOffset);
        pFile->nUnread3 = FO_SWAP32(pFile->nUnread3);
        pFile->nBitmapOffset = FO_SWAP32(pFile->nBitmapOffset);
    }
    spFont = Circular_MemAllocFunc(sizeof(FO_SFont) + pFile->nGlyphs * sizeof(FO_SFontCharacter) +
                                       pFile->nGlyphs * sizeof(FO_SFontCharacterExtra),
                                   MEMTYPE_LOW, 16, "LLFont.c", 630);
    vpGenPtr = (u8*)(spFont + 1);
    spFont->pRecs = (FO_SFontCharacter*)vpGenPtr;
    vpGenPtr += pFile->nGlyphs * sizeof(FO_SFontCharacter);
    spFont->pGlyphs = (FO_SFontCharacterExtra*)vpGenPtr;
    FO_ResetDrawMode(spFont);
    for (i = 0; i < 256; i++) {
        spFont->apGlyphs[i] = NULL;
    }
    nPalette = 0;
    switch (pFile->uFlags & FO_FONTFILE_PALETTE_MASK) {
    case FO_FONTFILE_PALETTE2:
        nPalette = 2;
        break;
    case FO_FONTFILE_PALETTE1:
        nPalette = 1;
        break;
    }
    spFont->nPalette = nPalette;
    spFont->uUnread = pState->aUnreadPaletteWords[nPalette];

    // The glyph records: 12 bytes each from version 200, 11 before.
    pData = pBytes + pFile->nGlyphsOffset;
    for (i = 0; i < pFile->nGlyphs; i++) {
        spFont->pRecs[i] = *(FO_SFontCharacter*)pData;
        if (pFile->nVersion >= 200) {
            pData = (u8*)pData + 12;
        } else {
            pData = (u8*)pData + 11;
        }
        pGlyphRec = &spFont->pRecs[i];
        spFont->apGlyphs[pGlyphRec->aCode[0] + ((pGlyphRec->aCode[1] << 8) & 0xFF00u)] = &spFont->pGlyphs[i];
    }

    pBytes += pFile->nBitmapOffset;
    Mem_cpy(&spFont->bitmap, pBytes, sizeof(FO_SFontShape));
    spFont->bitmap.nWidth = FO_SWAP16(spFont->bitmap.nWidth);
    spFont->bitmap.nHeight = FO_SWAP16(spFont->bitmap.nHeight);
    spFont->bitmap.nUnread1 = FO_SWAP16(spFont->bitmap.nUnread1);
    spFont->bitmap.nUnread2 = FO_SWAP16(spFont->bitmap.nUnread2);
    spFont->bitmap.nUnread3 = FO_SWAP16(spFont->bitmap.nUnread3);
    spFont->bitmap.nUnread4 = FO_SWAP16(spFont->bitmap.nUnread4);
    nRowBytes = (spFont->bitmap.nWidth + 7) / 8 * 8 / 2;
    nTexHeight = (spFont->bitmap.nHeight + 7) / 8 * 8;
    spFont->pTexels = Circular_MemAllocFunc(nRowBytes * nTexHeight, MEMTYPE_LOW, 32, "LLFont.c", 795);

    // Rows of texels (two per byte, first in the high nibble) become 8x8 tiles, first texel low.
    pDst = spFont->pTexels;
    for (nTileRow = 0; nTileRow < nTexHeight / 8; nTileRow++) {
        for (nTileCol = 0; nTileCol < nRowBytes / 4; nTileCol++) {
            pSrc = pBytes + sizeof(FO_SFontShape);
            pSrc += spFont->bitmap.nWidth / 2 * (nTileRow * 8) + nTileCol * 4;
            for (nTileLine = 0; nTileLine < 8; nTileLine++) {
                for (nByte = 0; nByte < 4; nByte++) {
                    if (nTileCol * 4 + nByte >= spFont->bitmap.nWidth) {
                        pDst->nFirst = 0;
                        pDst->nSecond = 0;
                    } else {
                        pDst->nSecond = (*pSrc >> 4) & 0xF;
                        pDst->nFirst = *pSrc++ & 0xF;
                    }
                    pDst++;
                }
                pSrc += spFont->bitmap.nWidth / 2 - 4;
            }
        }
    }

    spFont->nUnread2 = 0;
    spFont->nUnread3 = 0;
    spFont->nUnreadWidth1 = spFont->bitmap.nWidth;
    spFont->nUnreadWidth2 = spFont->bitmap.nWidth;
    spFont->nUnreadHeight = spFont->bitmap.nHeight;
    for (i = 0; i < pFile->nGlyphs; i++) {
        spFont->pGlyphs[i].pRec = &spFont->pRecs[i];
        pGlyphRec = &spFont->pRecs[i];
        fLeftU = pGlyphRec->aX[0] + ((pGlyphRec->aX[1] & 0xFFu) << 8);
        fRightU = fLeftU + pGlyphRec->nWidth;
        fTopV = pGlyphRec->aY[0] + ((pGlyphRec->aY[1] & 0xFFu) << 8);
        fBotV = fTopV + pGlyphRec->nHeight;
        fLeftU /= nRowBytes * 2;
        fRightU /= nRowBytes * 2;
        fTopV /= nTexHeight;
        fBotV /= nTexHeight;
        spFont->pGlyphs[i].fU0 = fLeftU;
        spFont->pGlyphs[i].fU1 = fRightU;
        spFont->pGlyphs[i].fV0 = fTopV;
        spFont->pGlyphs[i].fV1 = fBotV;
        spFont->pGlyphs[i].fAdvance = spFont->pRecs[i].nAdvance / (f32)SCREEN_WIDTH;
        spFont->pGlyphs[i].fOffsetX = spFont->pRecs[i].nOffsetX / (f32)SCREEN_WIDTH;
        spFont->pGlyphs[i].fOffsetY = spFont->pRecs[i].nOffsetY / (f32)SCREEN_HEIGHT;
        spFont->pGlyphs[i].fWidth = spFont->pRecs[i].nWidth / (f32)SCREEN_WIDTH;
        spFont->pGlyphs[i].fHeight = spFont->pRecs[i].nHeight / (f32)SCREEN_HEIGHT;
    }
    spFont->fLineHeight = pFile->nLineHeight / (f32)SCREEN_HEIGHT;
    spFont->nUnread1 = 0;
    GXInitTexObjCI(&spFont->tex, spFont->pTexels, nRowBytes * 2, nTexHeight, GX_TF_C4, GX_CLAMP, GX_CLAMP, 0,
                   GX_TLUT0);
    return spFont;
}

// Builds the glyph palettes' GX colors (the alpha doubled from the table's 0x80 scale, the gray level
// from its red) and palette objects.
void FO_InitPalettes(UFontState* pState) {
    int i;
    int j;
    int nAlpha;

    for (i = 0; i < FO_NUM_PALETTES; i++) {
        for (j = 0; j < FO_NUM_PALETTE_COLORS; j++) {
            nAlpha = gFontPaletteColors[i][j].a * 2;
            if (nAlpha > 255) {
                nAlpha = 255;
            }
            pState->aaPalettes[i][j] = gFontPaletteColors[i][j].r | (nAlpha << 8);
        }
        GXInitTlutObj(&pState->aTluts[i], pState->aaPalettes[i], GX_TL_IA8, FO_NUM_PALETTE_COLORS);
    }
}

// Called as the font module closes; does nothing.
void FO_ClosePalettes_Empty(UFontState* pState) {
}

static void FO_FreeFontTexture(FO_SFont* pFont) {
    if (pFont->pTexels != NULL) {
        Circular_MemFreeFunc(pFont->pTexels);
        pFont->pTexels = NULL;
    }
}

void FO_vFreeFont(FO_SFont* spFont_p) {
    FO_FreeFontTexture(spFont_p);
    Circular_MemFreeFunc(spFont_p);
}

// Sets GX up to draw text in 2D: each vertex a position, a color and texture coordinates, no culling
// or depth test, and the whole screen 0..1. FO_RestoreGXFontContext puts the viewport and projection
// back.
void FO_SetGXFontContext(void) {
    f32 mProj[4][4];
    f32 mView[3][4];

    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT7, GX_VA_POS, GX_POS_XY, GX_F32, 0);
    GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT7, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT7, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GXGetViewportv(gFontSavedViewport);
    GXGetProjectionv(gFontSavedProjection);
    GXSetCullMode(GX_CULL_NONE);
    GXSetZMode(0, GX_ALWAYS, 1);
    PSMTXIdentity(mView);
    C_MTXOrtho(mProj, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f);
    GXSetProjection(mProj, GX_ORTHOGRAPHIC);
    GXLoadPosMtxImm(mView, GX_PNMTX0);
    GXSetCurrentMtx(GX_PNMTX0);
}

void FO_RestoreGXFontContext(void) {
    FO_GXSetViewportv(gFontSavedViewport);
    GXSetProjectionv(gFontSavedProjection);
}

// Sets GX up to draw pFont's glyphs: the glyph texture, through the font's palette, times the vertex
// color, alpha blended.
void FO_InitFontTexture(FO_SFont* pFont, UFontState* pState) {
    pFont->nUnreadGlyphsDrawn = 0;
    FO_GXSetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GXSetNumTevStages(1);
    GXSetNumChans(1);
    GXSetNumTexGens(1);
    GXSetChanCtrl(GX_COLOR0A0, 0, GX_SRC_REG, GX_SRC_VTX, 0, GX_DF_NONE, GX_AF_NONE);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
    GXLoadTlut(&pState->aTluts[pFont->nPalette], GX_TLUT0);
    GXLoadTexObj(&pFont->tex, GX_TEXMAP0);
    GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_SET);
}

static inline f32 FO_SameValue(f32 fValue) {    // fake match: returns its argument, orders a multiply
    return fValue;
}

// Draws chpOverString_p (NULL: the packet's own text) with the packet's settings, a textured quad a
// character. With bWordWrap set FO_WordWrapString calls back here a line at a time. A shadow is the
// same text drawn first, moved and in the shadow's color.
void FO_vAddPacketToFontSequence(FO_SFont* spFont_p, FO_SFontPacket* spPacket_p, char* chpOverString_p) {
    f32 fX1;
    f32 fY1;
    FO_SFontCharacterExtra* spCharacterExtra;
    char* chpString;
    f32 fY0;
    f32 fStdVpOffsetX;
    f32 fX2;
    f32 fY2;
    f32 fX0;
    f32 fCurStdVpPosX;
    f32 fCurStdVpPosY;
    f32 fStringSize;
    f32 fStdWidthScaleFactor;
    f32 fScaledStdVpAdvance;
    f32 fStdHeightScaleFactor;
    f32 fGradientXScale;
    u32 uiCurColor;
    u8 boStringSizeUpToDate;
    f32 fGradientYScale;
    f32 fCurPosX;
    f32 fStdVpOffsetY;
    f32 fTextX;
    f32 fSin;
    f32 fSavedY;
    f32 fNegSin;
    f32 fSpacingScaleFactor;
    f32 fGlyphRight;
    f32 fX3;
    f32 fCurPosY;
    f32 fMoveRatioX;
    f32 fCos;
    f32 fY3;
    f32 fOffsetX;
    f32 fOffsetY;
    f32 fWidthX;
    f32 fWidthY;
    f32 fTextHeight;
    f32 fHeightY;
    s32 nSaved;
    s32 nSavedColor;
    GXColor savedColor;
    f32 fGlyphBottom;
    f32 fMoveRatioY;
    f32 fGlyphLeft;
    f32 fGlyphTop;
    f32 fSavedX;
    f32 fWidthScaleFactor;
    f32 fHeightScaleFactor;

    if (spPacket_p->bWordWrap != 0 && gbFontWordWrapping == 0) {
        gbFontWordWrapping = 1;
        FO_WordWrapString(spFont_p, spPacket_p, 1,
                          (chpOverString_p == NULL) ? spPacket_p->szText : chpOverString_p);
        gbFontWordWrapping = 0;
        return;
    }
    if (spPacket_p->uTextFlags & FO_TEXT_SHADOW) {
        savedColor = spPacket_p->color;
        nSavedColor = spPacket_p->nColor;
        fSavedX = spPacket_p->fX;
        fSavedY = spPacket_p->fY;
        spPacket_p->nColor = spPacket_p->nShadowColor;
        spPacket_p->color = spPacket_p->shadowColor;
        spPacket_p->fX = spPacket_p->fX + spPacket_p->fShadowOffsetX;
        spPacket_p->fY = spPacket_p->fY + spPacket_p->fShadowOffsetY;
        spPacket_p->uTextFlags &= ~FO_TEXT_SHADOW;
        FO_vAddPacketToFontSequence(spFont_p, spPacket_p, chpOverString_p);
        spPacket_p->nColor = nSavedColor;
        spPacket_p->color = savedColor;
        spPacket_p->fX = fSavedX;
        spPacket_p->fY = fSavedY;
        spPacket_p->uTextFlags |= FO_TEXT_SHADOW;
    }
    if (chpOverString_p != NULL) {
        chpString = chpOverString_p;
    } else {
        chpString = spPacket_p->szText;
    }
    fMoveRatioX = 0.0f;
    boStringSizeUpToDate = 0;
    fMoveRatioY = fMoveRatioX;
    fHeightScaleFactor = spPacket_p->fHeightScale;
    fWidthScaleFactor = spPacket_p->fWidthScale;
    fStdWidthScaleFactor = spPacket_p->nAreaWidth * fWidthScaleFactor;
    fStdHeightScaleFactor = spPacket_p->fScreenScaleY * (spPacket_p->nAreaHeight * fHeightScaleFactor);
    if (spPacket_p->uTextFlags & FO_TEXT_X_MASK) {
        fStringSize = FO_fComputeStringSize(spFont_p, spPacket_p, chpString);
        boStringSizeUpToDate = 1;
        if (spPacket_p->uTextFlags & FO_TEXT_RIGHT) {
            fMoveRatioX = 1.0f;
        } else if (spPacket_p->uTextFlags & FO_TEXT_CENTER_X) {
            fMoveRatioX = 0.5f;
        } else if (spPacket_p->uTextFlags & FO_TEXT_ALIGN_POINT_X) {
            fMoveRatioX = spPacket_p->fAlignPointX;
        }
    }
    if (spPacket_p->uTextFlags & FO_TEXT_Y_MASK) {
        if (spPacket_p->uTextFlags & FO_TEXT_BOTTOM) {
            fMoveRatioY = 1.0f;
        } else if (spPacket_p->uTextFlags & FO_TEXT_CENTER_Y) {
            fMoveRatioY = 0.5f;
        } else if (spPacket_p->uTextFlags & FO_TEXT_ALIGN_POINT_Y) {
            fMoveRatioY = spPacket_p->fAlignPointY;
        }
    }
    fCurPosX = spPacket_p->fX;
    fCurPosY = spPacket_p->fY;
    if (0.0f != spPacket_p->fAngle) {
        fSin = sinf(spPacket_p->fAngle);
        fCos = cosf(spPacket_p->fAngle);
        if (0.0f != fMoveRatioX) {
            fStringSize = FO_fComputeStringSize(spFont_p, spPacket_p, chpString);
            boStringSizeUpToDate = 1;
            fCurPosX -= fCos * (fStringSize * fMoveRatioX);
            fCurPosY += fSin * (fStringSize * fMoveRatioX);
        }
        fTextHeight = spFont_p->fLineHeight * fHeightScaleFactor;
        fCurPosX -= fSin * (fTextHeight * fMoveRatioY);
        fCurPosY -= fCos * (fTextHeight * fMoveRatioY);
    } else {
        if (0.0f != fMoveRatioX) {
            fStringSize = FO_fComputeStringSize(spFont_p, spPacket_p, chpString);
            boStringSizeUpToDate = 1;
            fCurPosX -= fStringSize * fMoveRatioX;
        }
        fTextHeight = spFont_p->fLineHeight * fHeightScaleFactor;
        fCurPosY -= fTextHeight * fMoveRatioY;
    }
    fTextX = 0.0f;
    fSpacingScaleFactor = spPacket_p->fSpacingScale;
    fCurStdVpPosX = fCurPosX * spPacket_p->nAreaWidth + spPacket_p->nAreaLeft;
    fCurStdVpPosY = spPacket_p->nAreaTop * spPacket_p->fScreenScaleY +
                    (spPacket_p->fScreenScaleY * (fCurPosY * spPacket_p->nAreaHeight) +
                     (0.5f - 0.5f * spPacket_p->fScreenScaleY));
    if (spPacket_p->uGradientFlags != 0) {
        if (!boStringSizeUpToDate && spPacket_p->uGradientFlags != 0) {
            fStringSize = FO_fComputeStringSize(spFont_p, spPacket_p, chpString);
        }
        fGradientXScale = 1.0f / (fStringSize / fWidthScaleFactor);
        fGradientYScale = 1.0f / spFont_p->fLineHeight;
    }
    if (spPacket_p->nColor == FO_COLOR_CUSTOM) {
        uiCurColor = *(u32*)&spPacket_p->color;
    } else {
        uiCurColor = gFontColors[spPacket_p->nColor];
    }
    nSaved = spFont_p->nSaved;
    fNegSin = -fSin;
    for (;; chpString++) {
        if (*chpString == '\0') {
            break;
        }
        spCharacterExtra = spFont_p->apGlyphs[(u8)*chpString];
        if (spCharacterExtra == NULL) {
            spCharacterExtra = spFont_p->apGlyphs[FO_MISSING_GLYPH];
            if (spCharacterExtra == NULL) {
                continue;
            }
        }
        fStdVpOffsetX = spCharacterExtra->fOffsetX * fStdWidthScaleFactor;
        fStdVpOffsetY = spCharacterExtra->fOffsetY * fStdHeightScaleFactor;
        if (*chpString != ' ') {
            switch (spFont_p->nDrawMode) {
            case FO_DRAW_PLAIN:
                GxUtil_Begin(GX_QUADS, GX_VTXFMT7, 4);
                fX0 = fCurStdVpPosX + fStdVpOffsetX;
                fY0 = fCurStdVpPosY + fStdVpOffsetY;
                FO_GXPosition2f32(fX0, fY0);
                FO_GXColor1u32(uiCurColor);
                FO_GXTexCoord2f32(spCharacterExtra->fU0, spCharacterExtra->fV0);
                FO_GXPosition2f32(spCharacterExtra->fWidth * fStdWidthScaleFactor + fX0, fY0);
                FO_GXColor1u32(uiCurColor);
                FO_GXTexCoord2f32(spCharacterExtra->fU1, spCharacterExtra->fV0);
                FO_GXPosition2f32(spCharacterExtra->fWidth * fStdWidthScaleFactor + fX0,
                                  spCharacterExtra->fHeight * fStdHeightScaleFactor + fY0);
                FO_GXColor1u32(uiCurColor);
                FO_GXTexCoord2f32(spCharacterExtra->fU1, spCharacterExtra->fV1);
                FO_GXPosition2f32(fX0, spCharacterExtra->fHeight * fStdHeightScaleFactor + fY0);
                FO_GXColor1u32(uiCurColor);
                FO_GXTexCoord2f32(spCharacterExtra->fU0, spCharacterExtra->fV1);
                GxUtil_End();
                break;
            case FO_DRAW_TURNED:
                if (0.0f != spPacket_p->fAngle) {
                    fOffsetX = fSin * spCharacterExtra->fOffsetY + fCos * spCharacterExtra->fOffsetX;
                    fX0 = fOffsetX * fStdWidthScaleFactor + fCurStdVpPosX;
                    fOffsetY = fCos * spCharacterExtra->fOffsetY - fSin * spCharacterExtra->fOffsetX;
                    fY0 = fOffsetY * fStdHeightScaleFactor + fCurStdVpPosY;
                    fWidthX = fCos * spCharacterExtra->fWidth;
                    fX1 = fWidthX * fStdWidthScaleFactor + fX0;
                    fWidthY = fNegSin * spCharacterExtra->fWidth;
                    fY1 = fWidthY * fStdHeightScaleFactor + fY0;
                    fX3 = fX0 + fSin * spCharacterExtra->fHeight * FO_SameValue(fStdWidthScaleFactor);
                    fHeightY = fCos * spCharacterExtra->fHeight;
                    fY2 = fY1 + fHeightY * fStdHeightScaleFactor;
                    fX2 = fX1 + fSin * spCharacterExtra->fHeight * FO_SameValue(fStdWidthScaleFactor);
                    fY3 = fY0 + fHeightY * fStdHeightScaleFactor;
                } else {
                    fX0 = fCurStdVpPosX + fStdVpOffsetX;
                    fY0 = fCurStdVpPosY + fStdVpOffsetY;
                    fX2 = spCharacterExtra->fWidth * fStdWidthScaleFactor + fX0;
                    fX3 = fX0;
                    fY2 = spCharacterExtra->fHeight * fStdHeightScaleFactor + fY0;
                    fY1 = fY0;
                    fX1 = fX2;
                    fY3 = fY2;
                }
                if (spPacket_p->uGradientFlags != 0) {
                    // No text has a gradient, and the colors worked out here are not used.
                    if (spPacket_p->uGradientFlags & FO_GRADIENT_PER_GLYPH) {
                        f32 fTextY = 0.0f;
                        fGlyphTop = fTextY + spCharacterExtra->fOffsetY;
                        FO_CalcGradientColor(
                            spPacket_p, fGradientXScale, fGradientYScale,
                            0.5f * spCharacterExtra->fWidth + (fTextX + spCharacterExtra->fOffsetX),
                            0.5f * spCharacterExtra->fHeight + fGlyphTop);
                    } else {
                        f32 fTextY = 0.0f;
                        fGlyphLeft = fTextX + spCharacterExtra->fOffsetX;
                        fGlyphRight = fGlyphLeft + spCharacterExtra->fWidth;
                        fGlyphTop = fTextY + spCharacterExtra->fOffsetY;
                        fGlyphBottom = fGlyphTop + spCharacterExtra->fHeight;

                        FO_CalcGradientColor(spPacket_p, fGradientXScale, fGradientYScale, fGlyphLeft,
                                             fGlyphTop);
                        FO_CalcGradientColor(spPacket_p, fGradientXScale, fGradientYScale, fGlyphRight,
                                             fGlyphTop);
                        FO_CalcGradientColor(spPacket_p, fGradientXScale, fGradientYScale, fGlyphLeft,
                                             fGlyphBottom);
                        FO_CalcGradientColor(spPacket_p, fGradientXScale, fGradientYScale, fGlyphRight,
                                             fGlyphBottom);
                    }
                }
                GxUtil_Begin(GX_QUADS, GX_VTXFMT7, 4);
                FO_GXPosition2f32(fX0, fY0);
                FO_GXColor1u32(uiCurColor);
                FO_GXTexCoord2f32(spCharacterExtra->fU0, spCharacterExtra->fV0);
                FO_GXPosition2f32(fX1, fY1);
                FO_GXColor1u32(uiCurColor);
                FO_GXTexCoord2f32(spCharacterExtra->fU1, spCharacterExtra->fV0);
                FO_GXPosition2f32(fX2, fY2);
                FO_GXColor1u32(uiCurColor);
                FO_GXTexCoord2f32(spCharacterExtra->fU1, spCharacterExtra->fV1);
                FO_GXPosition2f32(fX3, fY3);
                FO_GXColor1u32(uiCurColor);
                FO_GXTexCoord2f32(spCharacterExtra->fU0, spCharacterExtra->fV1);
                GxUtil_End();
                break;
            }
            spFont_p->nUnreadGlyphsDrawn++;
        }
        if (spPacket_p->bFixedPitch == 0) {
            fScaledStdVpAdvance = spCharacterExtra->fAdvance;
        } else {
            fScaledStdVpAdvance = spPacket_p->fFixedAdvance;
        }
        fScaledStdVpAdvance = fSpacingScaleFactor * fScaledStdVpAdvance;
        fTextX += fScaledStdVpAdvance;
        if (0.0f != spPacket_p->fAngle) {
            fCurStdVpPosX += fStdWidthScaleFactor * (fCos * fScaledStdVpAdvance);
            fCurStdVpPosY += fStdHeightScaleFactor * (fNegSin * fScaledStdVpAdvance);
        } else {
            fCurStdVpPosX += fScaledStdVpAdvance * fStdWidthScaleFactor;
        }
    }
    spFont_p->nSaved = nSaved;
}

// Called once a font's strings are drawn; does nothing.
void FO_vFlushText(FO_SFont* spFont) {
}

// The width of chpString_p in the font at the packet's scale. A character with no glyph is as wide as
// FO_MISSING_GLYPH, or adds nothing when the font has no such glyph either.
f32 FO_fComputeStringSize(FO_SFont* spFont_p, FO_SFontPacket* spPacket_p, char* chpString_p) {
    f32 fAdvanceScalingFactor;
    f32 fCurPosX;
    FO_SFontCharacterExtra* spCharacterExtra;
    f32 fAdvance;

    if (spFont_p == NULL || spPacket_p == NULL) {
        return 0.0f;
    }
    fAdvanceScalingFactor = spPacket_p->fSpacingScale * spPacket_p->fWidthScale;
    fCurPosX = 0.0f;
    for (; *chpString_p != '\0'; chpString_p++) {
        spCharacterExtra = spFont_p->apGlyphs[(u8)*chpString_p];
        if (spCharacterExtra == NULL) {
            spCharacterExtra = spFont_p->apGlyphs[FO_MISSING_GLYPH];
            if (spCharacterExtra == NULL) {
                continue;
            }
        }
        if (spPacket_p->bFixedPitch == 0) {
            fAdvance = spCharacterExtra->fAdvance;
        } else {
            fAdvance = spPacket_p->fFixedAdvance;
        }
        fCurPosX += fAdvanceScalingFactor * fAdvance;
    }
    return fCurPosX;
}

// Word-wraps szText into the packet's aWrapBox, drawing each line when bDraw is set. The packet's fX,
// fY come in as 0..1 within the box and are turned into the text area's; fY then steps down a line at a
// time. Lines break at spaces and '\n' ('\r' counts as a space); a word wider than the box is cut where
// it stops fitting. Returns the number of lines broken, 0 for an empty box, or -1 when not even one
// character fits.
static int FO_WordWrapString(FO_SFont* pFont, FO_SFontPacket* pPacket, u8 bDraw, char* szText) {
    f32 fLineHeight;
    char* pLine;
    char* pChar;
    char* pBreak;
    int nLines;
    char cSaved;
    char c;
    int nChars;

    if (pPacket->aWrapBox[2] <= 0.0f || pPacket->aWrapBox[3] <= 0.0f) {
        return 0;
    }
    nLines = 0;
    fLineHeight = pPacket->fLineSpacing * (pFont->fLineHeight * pPacket->fHeightScale);
    pPacket->fX = pPacket->aWrapBox[2] * pPacket->fX + pPacket->aWrapBox[0];
    pPacket->fY = pPacket->aWrapBox[3] * pPacket->fY + pPacket->aWrapBox[1];
    if (szText == NULL) {
        pLine = pPacket->szText;
    } else {
        pLine = szText;
    }
    pChar = pLine;
    pBreak = NULL;
    for (;; pChar++) {
        c = *pChar;
        if (c != ' ' && c != '\n' && c != '\r' && c != '\0') {
            continue;
        }
        cSaved = c;
        if (c == '\r') {
            cSaved = ' ';
        }
        *pChar = '\0';
        if (FO_fComputeStringSize(pFont, pPacket, pLine) <= pPacket->aWrapBox[2]) {
            // The line still fits up to here: remember the break and go on.
            *pChar = cSaved;
            pBreak = pChar;
            if (*pChar == '\0') {
                if (bDraw) {
                    FO_vAddPacketToFontSequence(pFont, pPacket, pLine);
                }
                break;
            }
            if (*pChar == '\r') {
                *pChar = ' ';
            }
            if (*pChar == '\n') {
                *pChar = '\0';
                if (bDraw) {
                    FO_vAddPacketToFontSequence(pFont, pPacket, pLine);
                }
                *pChar = cSaved;
                nLines++;
                pPacket->fY += fLineHeight;
                if (bDraw && pPacket->fY + fLineHeight > pPacket->aWrapBox[1] + pPacket->aWrapBox[3]) {
                    return nLines;
                }
                for (pChar++; *pChar != '\0'; pChar++) {
                    if (*pChar != ' ') {
                        break;
                    }
                }
                pLine = pChar;
                pBreak = NULL;
                pChar--;
            }
        } else {
            *pChar = cSaved;
            if (pBreak == NULL) {
                // One word wider than the box: cut it where it stops fitting.
                nChars = pChar - pLine - 1;
                for (; nChars > 0; nChars--) {
                    cSaved = pLine[nChars];
                    pLine[nChars] = '\0';
                    if (FO_fComputeStringSize(pFont, pPacket, pLine) <= pPacket->aWrapBox[2]) {
                        if (bDraw) {
                            FO_vAddPacketToFontSequence(pFont, pPacket, pLine);
                        }
                        nLines++;
                        pPacket->fY += fLineHeight;
                        if (bDraw &&
                            pPacket->fY + fLineHeight > pPacket->aWrapBox[1] + pPacket->aWrapBox[3]) {
                            return nLines;
                        }
                        pLine[nChars] = cSaved;
                        pLine += nChars;
                        pChar = pLine;
                        break;
                    }
                    pLine[nChars] = cSaved;
                }
                if (nChars == 0) {
                    return -1;
                }
            } else {
                // Break the line at the last space that fitted.
                c = *pBreak;
                *pBreak = '\0';
                if (bDraw) {
                    FO_vAddPacketToFontSequence(pFont, pPacket, pLine);
                }
                *pBreak = c;
                nLines++;
                pPacket->fY += fLineHeight;
                if (bDraw && pPacket->fY + fLineHeight > pPacket->aWrapBox[1] + pPacket->aWrapBox[3]) {
                    return nLines;
                }
                for (; *pBreak != '\0'; pBreak++) {
                    if (*pBreak != ' ' && *pBreak != '\n') {
                        break;
                    }
                }
                pLine = pBreak;
                pChar = pBreak - 1;
                pBreak = NULL;
            }
        }
    }
    return nLines;
}

// The color of a point of the text under the packet's gradients, as a GXColor's bytes (no text has
// any). fX and fY are where it is, the scales one over the text's width and height. The gradient across
// runs from fGradientStart to fGradientEnd and repeats, blending between the two stops around the point;
// the one down blends stop 4 into stop 5, and wins when both are on.
static u32 FO_CalcGradientColor(FO_SFontPacket* pPacket, f32 fXScale, f32 fYScale, f32 fX, f32 fY) {
    GXColor color;
    int r;
    int g;
    int b;
    int a;
    UFontStop* pNext;
    UFontStop* pStop;
    f32 fT;
    s32 i;

    fX *= fXScale;
    fY *= fYScale;
    pStop = &pPacket->aGradientStops[0];
    pNext = pStop + 1;
    fX = pPacket->fGradientInvSpan * (fX - pPacket->fGradientStart);
    fX -= (s32)fX;
    if (fX < 0.0f) {
        fX = 1.0f + fX;
    }
    fY -= (s32)fY;
    if (fY < 0.0f) {
        fY = 1.0f + fY;
    }
    if (pPacket->uGradientFlags & FO_GRADIENT_ACROSS) {
        for (i = 0; i < 4; i++) {
            if (fX <= pNext->fPos) {
                fT = pStop->fInvSpan * (fX - pStop->fPos);
                if (1.0f == fT) {
                    r = pNext->color.r;
                    g = pNext->color.g;
                    b = pNext->color.b;
                    a = pNext->color.a;
                } else if (0.0f == fT) {
                    r = pStop->color.r;
                    g = pStop->color.g;
                    b = pStop->color.b;
                    a = pStop->color.a;
                } else {
                    r = fT * (pNext->color.r - pStop->color.r) + pStop->color.r;
                    g = fT * (pNext->color.g - pStop->color.g) + pStop->color.g;
                    b = fT * (pNext->color.b - pStop->color.b) + pStop->color.b;
                    a = fT * (pNext->color.a - pStop->color.a) + pStop->color.a;
                }
                break;
            }
            pStop++;
            pNext++;
        }
    }
    if (pPacket->uGradientFlags & FO_GRADIENT_DOWN) {
        if (1.0f == fY) {
            r = pPacket->aGradientStops[5].color.r;
            g = pPacket->aGradientStops[5].color.g;
            b = pPacket->aGradientStops[5].color.b;
            a = pPacket->aGradientStops[5].color.a;
        } else if (0.0f == fY) {
            r = pPacket->aGradientStops[4].color.r;
            g = pPacket->aGradientStops[4].color.g;
            b = pPacket->aGradientStops[4].color.b;
            a = pPacket->aGradientStops[4].color.a;
        } else {
            r = fY * (pPacket->aGradientStops[5].color.r - pPacket->aGradientStops[4].color.r) +
                pPacket->aGradientStops[4].color.r;
            g = fY * (pPacket->aGradientStops[5].color.g - pPacket->aGradientStops[4].color.g) +
                pPacket->aGradientStops[4].color.g;
            b = fY * (pPacket->aGradientStops[5].color.b - pPacket->aGradientStops[4].color.b) +
                pPacket->aGradientStops[4].color.b;
            a = fY * (pPacket->aGradientStops[5].color.a - pPacket->aGradientStops[4].color.a) +
                pPacket->aGradientStops[4].color.a;
        }
    }
    color.r = r;
    color.g = g;
    color.b = b;
    color.a = a;
    return *(u32*)&color;
}

void FO_ResetDrawMode(FO_SFont* pFont) {
    pFont->nDrawMode = FO_DRAW_PLAIN;
}

static void FO_GXSetViewportv(const f32* pViewport) {
    GXSetViewport(pViewport[0], pViewport[1], pViewport[2], pViewport[3], pViewport[4], pViewport[5]);
}

static void FO_GXSetTexCoordGen(s32 nCoord, s32 nFunc, s32 nSrc, s32 nMtx) {
    GXSetTexCoordGen2(nCoord, nFunc, nSrc, nMtx, 0, GX_PTIDENTITY);
}

static void FO_GXEnd(void) {
}

void GxUtil_End(void) {
    FO_GXEnd();
    GxUtil_UpdateFifoPeak();
}

void GxUtil_UpdateFifoPeak(void) {
    u32 uCount;
    u8 bOverHigh;
    u8 bUnderLow;
    u8 bCpuWrite;
    u8 bGpRead;
    u8 bWrapped;

    GXGetFifoStatus(gpGXFifo, &bOverHigh, &bUnderLow, &uCount, &bCpuWrite, &bGpRead, &bWrapped);
    gGXFifoPeak = (gGXFifoPeak <= uCount) ? uCount : gGXFifoPeak;
}

void GxUtil_Begin(u32 nPrim, u32 nFormat, u16 nVerts) {
    GXBegin(nPrim, nFormat, nVerts);
}

static void FO_GXTexCoord2f32(f32 fU, f32 fV) {
    GXWGFifo.f32 = fU;
    GXWGFifo.f32 = fV;
}

static void FO_GXColor1u32(s32 uColor) {
    GXWGFifo.u32 = uColor;
}

static void FO_GXPosition2f32(f32 fX, f32 fY) {
    GXWGFifo.f32 = fX;
    GXWGFifo.f32 = fY;
}
