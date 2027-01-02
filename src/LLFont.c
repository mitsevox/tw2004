// LLFont.c: the font renderer under UFont.c: loads 'sfn ' fonts, sets GX up for text and draws a
// string's glyphs, turned, aligned, word-wrapped or with a shadow.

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
#define FONT_MISSING_GLYPH 0xAC

static int FO_WordWrapString(FO_SFont* pFont, FO_SFontPacket* pPacket, u8 bDraw, char* sz);
static u32 FO_CalcGradientColor(FO_SFontPacket* pPacket, f32 fXScale, f32 fYScale, f32 fX, f32 fY);
static void FO_GXSetViewportv(const f32* pViewport);
static void FO_GXSetTexCoordGen(s32 eDst, s32 eFunc, s32 eSrc, s32 nMtx);
static void FO_GXEnd(void);
static void FO_GXTexCoord2f32(f32 fU, f32 fV);
static void FO_GXColor1u32(s32 nColor);
static void FO_GXPosition2f32(f32 fX, f32 fY);

static u8 gbFontWordWrapping;           // FO_WordWrapString is drawing a string's lines

// Byte swaps for a stream stored little-endian.
#define LLFONT_SWAP32(x) (((u32)(x) >> 24) + (((x) & 0xFF0000) >> 8) + (((x) << 8) & 0xFF0000) + ((x) << 24))
#define LLFONT_SWAP16(x) ((((x) & 0xFF00) >> 8) + (((x) << 8) & 0xFF00))

// fake match: puts 1.0 first among the file's constants.
static f32 LLFont_StrippedFn(f32 fValue) {
    return fValue + 1.0f;
}

// Makes a font from an 'sfn ' stream object's data: its glyphs, with their sizes and texture
// coordinates, and a 4-bit palette texture with the bitmap's rows reordered into GX's 8x8 tiles.
FO_SFont* FO_spLoadFontFromStream(void* pData, UFontState* pState) {
    u8* pRec;
    u8* pBytes;
    int k;
    FO_SFont* pFont;
    FO_SFontFileHeader* pFile;
    u8* pSrc;
    int nPalette;
    int nRowBytes;
    FO_SFontTexturePixel* pDst;
    s32 i;
    int nRow;
    FO_SFontCharacter* pGlyphRec;
    int nTileCol;
    int nTexHeight;
    int nTileRow;
    f32 fX;
    f32 fY;
    f32 fX1;
    f32 fY1;

    pFile = (FO_SFontFileHeader*)pData;
    pBytes = (u8*)pData;
    if (((FO_SFontFileHeader*)pData)->uFlags > 100) { // flags this high: the bytes are the other way round
        pFile->nUnread1 = LLFONT_SWAP32(pFile->nUnread1);
        pFile->nUnread2 = LLFONT_SWAP32(pFile->nUnread2);
        pFile->nVersion = LLFONT_SWAP16(pFile->nVersion);
        pFile->nGlyphs = LLFONT_SWAP16(pFile->nGlyphs);
        pFile->uFlags = LLFONT_SWAP32(pFile->uFlags);
        pFile->nGlyphsOffset = LLFONT_SWAP32(pFile->nGlyphsOffset);
        pFile->nUnread3 = LLFONT_SWAP32(pFile->nUnread3);
        pFile->nBitmapOffset = LLFONT_SWAP32(pFile->nBitmapOffset);
    }
    pFont = Circular_MemAllocFunc(sizeof(FO_SFont) + pFile->nGlyphs * sizeof(FO_SFontCharacter) +
                            pFile->nGlyphs * sizeof(FO_SFontCharacterExtra),
                        MEMTYPE_LOW, 16, "LLFont.c", 630);
    pRec = (u8*)(pFont + 1);
    pFont->pRecs = (FO_SFontCharacter*)pRec;
    pRec += pFile->nGlyphs * sizeof(FO_SFontCharacter);
    pFont->pGlyphs = (FO_SFontCharacterExtra*)pRec;
    FO_ResetDrawMode(pFont);
    for (i = 0; i < 256; i++) {
        pFont->apGlyphs[i] = NULL;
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
    pFont->nPalette = nPalette;
    pFont->uUnread = pState->aUnreadPaletteWords[nPalette];

    // The glyph records: 12 bytes each from version 200, 11 before.
    pData = pBytes + pFile->nGlyphsOffset;
    for (i = 0; i < pFile->nGlyphs; i++) {
        pFont->pRecs[i] = *(FO_SFontCharacter*)pData;
        if (pFile->nVersion >= 200) {
            pData = (u8*)pData + 12;
        } else {
            pData = (u8*)pData + 11;
        }
        pGlyphRec = &pFont->pRecs[i];
        pFont->apGlyphs[pGlyphRec->aCode[0] + ((pGlyphRec->aCode[1] << 8) & 0xFF00u)] = &pFont->pGlyphs[i];
    }

    pBytes += pFile->nBitmapOffset;
    Mem_cpy(&pFont->bitmap, pBytes, sizeof(FO_SFontShape));
    pFont->bitmap.nWidth = LLFONT_SWAP16(pFont->bitmap.nWidth);
    pFont->bitmap.nHeight = LLFONT_SWAP16(pFont->bitmap.nHeight);
    pFont->bitmap.nUnread1 = LLFONT_SWAP16(pFont->bitmap.nUnread1);
    pFont->bitmap.nUnread2 = LLFONT_SWAP16(pFont->bitmap.nUnread2);
    pFont->bitmap.nUnread3 = LLFONT_SWAP16(pFont->bitmap.nUnread3);
    pFont->bitmap.nUnread4 = LLFONT_SWAP16(pFont->bitmap.nUnread4);
    nRowBytes = (pFont->bitmap.nWidth + 7) / 8 * 8 / 2;
    nTexHeight = (pFont->bitmap.nHeight + 7) / 8 * 8;
    pFont->pTexels = Circular_MemAllocFunc(nRowBytes * nTexHeight, MEMTYPE_LOW, 32, "LLFont.c", 795);

    // Rows of texels (two per byte, first in the high nibble) become 8x8 tiles, first texel low.
    pDst = pFont->pTexels;
    for (nTileRow = 0; nTileRow < nTexHeight / 8; nTileRow++) {
        for (nTileCol = 0; nTileCol < nRowBytes / 4; nTileCol++) {
            pSrc = pBytes + sizeof(FO_SFontShape);
            pSrc += pFont->bitmap.nWidth / 2 * (nTileRow * 8) + nTileCol * 4;
            for (nRow = 0; nRow < 8; nRow++) {
                for (k = 0; k < 4; k++) {
                    if (nTileCol * 4 + k >= pFont->bitmap.nWidth) {
                        pDst->nFirst = 0;
                        pDst->nSecond = 0;
                    } else {
                        pDst->nSecond = (*pSrc >> 4) & 0xF;
                        pDst->nFirst = *pSrc++ & 0xF;
                    }
                    pDst++;
                }
                pSrc += pFont->bitmap.nWidth / 2 - 4;
            }
        }
    }

    pFont->nUnread2 = 0;
    pFont->nUnread3 = 0;
    pFont->nUnreadWidth1 = pFont->bitmap.nWidth;
    pFont->nUnreadWidth2 = pFont->bitmap.nWidth;
    pFont->nUnreadHeight = pFont->bitmap.nHeight;
    for (i = 0; i < pFile->nGlyphs; i++) {
        pFont->pGlyphs[i].pRec = &pFont->pRecs[i];
        pGlyphRec = &pFont->pRecs[i];
        fX = pGlyphRec->aX[0] + ((pGlyphRec->aX[1] & 0xFFu) << 8);
        fX1 = fX + pGlyphRec->nWidth;
        fY = pGlyphRec->aY[0] + ((pGlyphRec->aY[1] & 0xFFu) << 8);
        fY1 = fY + pGlyphRec->nHeight;
        fX /= nRowBytes * 2;
        fX1 /= nRowBytes * 2;
        fY /= nTexHeight;
        fY1 /= nTexHeight;
        pFont->pGlyphs[i].fU0 = fX;
        pFont->pGlyphs[i].fU1 = fX1;
        pFont->pGlyphs[i].fV0 = fY;
        pFont->pGlyphs[i].fV1 = fY1;
        pFont->pGlyphs[i].fAdvance = pFont->pRecs[i].nAdvance / (f32)SCREEN_WIDTH;
        pFont->pGlyphs[i].fOffsetX = pFont->pRecs[i].nOffsetX / (f32)SCREEN_WIDTH;
        pFont->pGlyphs[i].fOffsetY = pFont->pRecs[i].nOffsetY / (f32)SCREEN_HEIGHT;
        pFont->pGlyphs[i].fWidth = pFont->pRecs[i].nWidth / (f32)SCREEN_WIDTH;
        pFont->pGlyphs[i].fHeight = pFont->pRecs[i].nHeight / (f32)SCREEN_HEIGHT;
    }
    pFont->fLineHeight = pFile->nLineHeight / (f32)SCREEN_HEIGHT;
    pFont->nUnread1 = 0;
    GXInitTexObjCI(&pFont->tex, pFont->pTexels, nRowBytes * 2, nTexHeight, GX_TF_C4, GX_CLAMP, GX_CLAMP, 0,
                   GX_TLUT0);
    return pFont;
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

void FO_vFreeFont(FO_SFont* pFont) {
    FO_FreeFontTexture(pFont);
    Circular_MemFreeFunc(pFont);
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

// fake match: an inline that returns its argument, for the operands' order in two multiplies.
static inline f32 FO_SameValue(f32 fValue) {
    return fValue;
}

// Draws sz (NULL: the packet's own text) in pFont with pPacket's settings, a textured quad a
// character. With bWordWrap set FO_WordWrapString calls back here a line at a time. A shadow is the
// same text drawn first, moved and in the shadow's color.
void FO_vAddPacketToFontSequence(FO_SFont* pFont, FO_SFontPacket* pPacket, char* sz) {
    f32 fX1;
    f32 fY1;
    FO_SFontCharacterExtra* pGlyph;
    char* p;
    f32 fY0;
    f32 fOffX;
    f32 fX2;
    f32 fY2;
    f32 fX0;
    f32 fLeft;
    f32 fTop;
    f32 fWidth;
    f32 fScaleX;
    f32 fAdvance;
    f32 fScaleY;
    f32 fGradX;
    u32 uColor;
    u8 bMeasured;
    f32 fGradY;
    f32 fX;
    f32 fOffY;
    f32 fRun;
    f32 fSin;
    f32 fSavedY;
    f32 fNegSin;
    f32 fAdvScale;
    f32 fGX1;
    f32 fX3;
    f32 fY;
    f32 fAlignX;
    f32 fCos;
    f32 fY3;
    f32 fRight;
    f32 fBottom;
    f32 fHeightY;
    s32 nSaved;
    s32 nSavedFont;
    GXColor uSavedColor;
    f32 fGY1;
    f32 fAlignY;
    f32 fGX0;
    f32 fGY0;
    f32 fSavedX;
    f32 fSizeX;
    f32 fSizeY;

    if (pPacket->bWordWrap != 0 && gbFontWordWrapping == 0) {
        gbFontWordWrapping = 1;
        FO_WordWrapString(pFont, pPacket, 1, (sz == NULL) ? pPacket->szText : sz);
        gbFontWordWrapping = 0;
        return;
    }
    if (pPacket->uTextFlags & FO_TEXT_SHADOW) {
        uSavedColor = pPacket->color;
        nSavedFont = pPacket->nColor;
        fSavedX = pPacket->fX;
        fSavedY = pPacket->fY;
        pPacket->nColor = pPacket->nShadowColor;
        pPacket->color = pPacket->shadowColor;
        pPacket->fX = pPacket->fX + pPacket->fShadowOffsetX;
        pPacket->fY = pPacket->fY + pPacket->fShadowOffsetY;
        pPacket->uTextFlags &= ~FO_TEXT_SHADOW;
        FO_vAddPacketToFontSequence(pFont, pPacket, sz);
        pPacket->nColor = nSavedFont;
        pPacket->color = uSavedColor;
        pPacket->fX = fSavedX;
        pPacket->fY = fSavedY;
        pPacket->uTextFlags |= FO_TEXT_SHADOW;
    }
    if (sz != NULL) {
        p = sz;
    } else {
        p = pPacket->szText;
    }
    fAlignX = 0.0f;
    bMeasured = 0;
    fAlignY = fAlignX;
    fSizeY = pPacket->fHeightScale;
    fSizeX = pPacket->fWidthScale;
    fScaleX = pPacket->nAreaWidth * fSizeX;
    fScaleY = pPacket->fScreenScaleY * (pPacket->nAreaHeight * fSizeY);
    if (pPacket->uTextFlags & FO_TEXT_X_MASK) {
        fWidth = FO_fComputeStringSize(pFont, pPacket, p);
        bMeasured = 1;
        if (pPacket->uTextFlags & FO_TEXT_RIGHT) {
            fAlignX = 1.0f;
        } else if (pPacket->uTextFlags & FO_TEXT_CENTER_X) {
            fAlignX = 0.5f;
        } else if (pPacket->uTextFlags & FO_TEXT_ALIGN_POINT_X) {
            fAlignX = pPacket->fAlignPointX;
        }
    }
    if (pPacket->uTextFlags & FO_TEXT_Y_MASK) {
        if (pPacket->uTextFlags & FO_TEXT_BOTTOM) {
            fAlignY = 1.0f;
        } else if (pPacket->uTextFlags & FO_TEXT_CENTER_Y) {
            fAlignY = 0.5f;
        } else if (pPacket->uTextFlags & FO_TEXT_ALIGN_POINT_Y) {
            fAlignY = pPacket->fAlignPointY;
        }
    }
    fX = pPacket->fX;
    fY = pPacket->fY;
    if (0.0f != pPacket->fAngle) {
        fSin = sinf(pPacket->fAngle);
        fCos = cosf(pPacket->fAngle);
        if (0.0f != fAlignX) {
            fWidth = FO_fComputeStringSize(pFont, pPacket, p);
            bMeasured = 1;
            fX -= fCos * (fWidth * fAlignX);
            fY += fSin * (fWidth * fAlignX);
        }
        fBottom = pFont->fLineHeight * fSizeY;
        fX -= fSin * (fBottom * fAlignY);
        fY -= fCos * (fBottom * fAlignY);
    } else {
        if (0.0f != fAlignX) {
            fWidth = FO_fComputeStringSize(pFont, pPacket, p);
            bMeasured = 1;
            fX -= fWidth * fAlignX;
        }
        fBottom = pFont->fLineHeight * fSizeY;
        fY -= fBottom * fAlignY;
    }
    fRun = 0.0f;
    fAdvScale = pPacket->fSpacingScale;
    fLeft = fX * pPacket->nAreaWidth + pPacket->nAreaLeft;
    fTop = pPacket->nAreaTop * pPacket->fScreenScaleY +
           (pPacket->fScreenScaleY * (fY * pPacket->nAreaHeight) + (0.5f - 0.5f * pPacket->fScreenScaleY));
    if (pPacket->uGradientFlags != 0) {
        if (!bMeasured && pPacket->uGradientFlags != 0) {
            fWidth = FO_fComputeStringSize(pFont, pPacket, p);
        }
        fGradX = 1.0f / (fWidth / fSizeX);
        fGradY = 1.0f / pFont->fLineHeight;
    }
    if (pPacket->nColor == FO_COLOR_CUSTOM) {
        uColor = *(u32*)&pPacket->color;
    } else {
        uColor = gFontColors[pPacket->nColor];
    }
    nSaved = pFont->nSaved;
    fNegSin = -fSin;
    for (;; p++) {
        if (*p == '\0') {
            break;
        }
        pGlyph = pFont->apGlyphs[(u8)*p];
        if (pGlyph == NULL) {
            pGlyph = pFont->apGlyphs[FONT_MISSING_GLYPH];
            if (pGlyph == NULL) {
                continue;
            }
        }
        fOffX = pGlyph->fOffsetX * fScaleX;
        fOffY = pGlyph->fOffsetY * fScaleY;
        if (*p != ' ') {
            switch (pFont->nDrawMode) {
            case FO_DRAW_PLAIN:
                GxUtil_Begin(GX_QUADS, GX_VTXFMT7, 4);
                fX0 = fLeft + fOffX;
                fY0 = fTop + fOffY;
                FO_GXPosition2f32(fX0, fY0);
                FO_GXColor1u32(uColor);
                FO_GXTexCoord2f32(pGlyph->fU0, pGlyph->fV0);
                FO_GXPosition2f32(pGlyph->fWidth * fScaleX + fX0, fY0);
                FO_GXColor1u32(uColor);
                FO_GXTexCoord2f32(pGlyph->fU1, pGlyph->fV0);
                FO_GXPosition2f32(pGlyph->fWidth * fScaleX + fX0, pGlyph->fHeight * fScaleY + fY0);
                FO_GXColor1u32(uColor);
                FO_GXTexCoord2f32(pGlyph->fU1, pGlyph->fV1);
                FO_GXPosition2f32(fX0, pGlyph->fHeight * fScaleY + fY0);
                FO_GXColor1u32(uColor);
                FO_GXTexCoord2f32(pGlyph->fU0, pGlyph->fV1);
                GxUtil_End();
                break;
            case FO_DRAW_TURNED:
                if (0.0f != pPacket->fAngle) {
                    fOffX = fSin * pGlyph->fOffsetY + fCos * pGlyph->fOffsetX;
                    fX0 = fOffX * fScaleX + fLeft;
                    fOffY = fCos * pGlyph->fOffsetY - fSin * pGlyph->fOffsetX;
                    fY0 = fOffY * fScaleY + fTop;
                    fRight = fCos * pGlyph->fWidth;
                    fX1 = fRight * fScaleX + fX0;
                    fBottom = fNegSin * pGlyph->fWidth;
                    fY1 = fBottom * fScaleY + fY0;
                    fX3 = fX0 + fSin * pGlyph->fHeight * FO_SameValue(fScaleX);
                    fHeightY = fCos * pGlyph->fHeight;
                    fY2 = fY1 + fHeightY * fScaleY;
                    fX2 = fX1 + fSin * pGlyph->fHeight * FO_SameValue(fScaleX);
                    fY3 = fY0 + fHeightY * fScaleY;
                } else {
                    fX0 = fLeft + fOffX;
                    fY0 = fTop + fOffY;
                    fX2 = pGlyph->fWidth * fScaleX + fX0;
                    fX3 = fX0;
                    fY2 = pGlyph->fHeight * fScaleY + fY0;
                    fY1 = fY0;
                    fX1 = fX2;
                    fY3 = fY2;
                }
                if (pPacket->uGradientFlags != 0) {
                    // The gradient's colors are worked out but not used.
                    if (pPacket->uGradientFlags & FO_GRADIENT_PER_GLYPH) {
                        f32 fZero = 0.0f;
                        f32 fGYMid;
                        fGYMid = fZero + pGlyph->fOffsetY;
                        FO_CalcGradientColor(pPacket, fGradX, fGradY,
                                             0.5f * pGlyph->fWidth + (fRun + pGlyph->fOffsetX),
                                             0.5f * pGlyph->fHeight + fGYMid);
                    } else {
                        f32 fZero = 0.0f;
                        fGX0 = fRun + pGlyph->fOffsetX;
                        fGX1 = fGX0 + pGlyph->fWidth;
                        fGY0 = fZero + pGlyph->fOffsetY;
                        fGY1 = fGY0 + pGlyph->fHeight;

                        FO_CalcGradientColor(pPacket, fGradX, fGradY, fGX0, fGY0);
                        FO_CalcGradientColor(pPacket, fGradX, fGradY, fGX1, fGY0);
                        FO_CalcGradientColor(pPacket, fGradX, fGradY, fGX0, fGY1);
                        FO_CalcGradientColor(pPacket, fGradX, fGradY, fGX1, fGY1);
                    }
                }
                GxUtil_Begin(GX_QUADS, GX_VTXFMT7, 4);
                FO_GXPosition2f32(fX0, fY0);
                FO_GXColor1u32(uColor);
                FO_GXTexCoord2f32(pGlyph->fU0, pGlyph->fV0);
                FO_GXPosition2f32(fX1, fY1);
                FO_GXColor1u32(uColor);
                FO_GXTexCoord2f32(pGlyph->fU1, pGlyph->fV0);
                FO_GXPosition2f32(fX2, fY2);
                FO_GXColor1u32(uColor);
                FO_GXTexCoord2f32(pGlyph->fU1, pGlyph->fV1);
                FO_GXPosition2f32(fX3, fY3);
                FO_GXColor1u32(uColor);
                FO_GXTexCoord2f32(pGlyph->fU0, pGlyph->fV1);
                GxUtil_End();
                break;
            }
            pFont->nUnreadGlyphsDrawn++;
        }
        if (pPacket->bFixedPitch == 0) {
            fAdvance = pGlyph->fAdvance;
        } else {
            fAdvance = pPacket->fFixedAdvance;
        }
        fAdvance = fAdvScale * fAdvance;
        fRun += fAdvance;
        if (0.0f != pPacket->fAngle) {
            fLeft += fScaleX * (fCos * fAdvance);
            fTop += fScaleY * (fNegSin * fAdvance);
        } else {
            fLeft += fAdvance * fScaleX;
        }
    }
    pFont->nSaved = nSaved;
}

// Called once a font's strings are drawn; does nothing.
void FO_vFlushText(FO_SFont* pFont) {
}

// The width of sz in pFont at pPacket's scale. A character with no glyph is as wide as
// FONT_MISSING_GLYPH, or adds nothing when the font has no such glyph either.
f32 FO_fComputeStringSize(FO_SFont* pFont, FO_SFontPacket* pPacket, char* sz) {
    f32 fScale;
    f32 fWidth;
    FO_SFontCharacterExtra* pGlyph;
    f32 fAdvance;

    if (pFont == NULL || pPacket == NULL) {
        return 0.0f;
    }
    fScale = pPacket->fSpacingScale * pPacket->fWidthScale;
    fWidth = 0.0f;
    for (; *sz != '\0'; sz++) {
        pGlyph = pFont->apGlyphs[(u8)*sz];
        if (pGlyph == NULL) {
            pGlyph = pFont->apGlyphs[FONT_MISSING_GLYPH];
            if (pGlyph == NULL) {
                continue;
            }
        }
        if (pPacket->bFixedPitch == 0) {
            fAdvance = pGlyph->fAdvance;
        } else {
            fAdvance = pPacket->fFixedAdvance;
        }
        fWidth += fScale * fAdvance;
    }
    return fWidth;
}

// Word-wraps sz (NULL: the packet's own text) into the packet's aWrapBox, drawing each line when
// bDraw is set. The packet's fX, fY come in as 0..1 within the box and are turned into the text
// area's; fY then steps down a line at a time. Lines break at spaces and '\n' ('\r' counts as a
// space); a word wider than the box is cut where it stops fitting. Returns the number of lines
// broken, 0 for an empty box, or -1 when not even one character fits.
static int FO_WordWrapString(FO_SFont* pFont, FO_SFontPacket* pPacket, u8 bDraw, char* sz) {
    f32 fLine;
    char* pLine;
    char* p;
    char* pBreak;
    int nLines;
    char cSaved;
    char c;
    int n;

    if (pPacket->aWrapBox[2] <= 0.0f || pPacket->aWrapBox[3] <= 0.0f) {
        return 0;
    }
    nLines = 0;
    fLine = pPacket->fLineSpacing * (pFont->fLineHeight * pPacket->fHeightScale);
    pPacket->fX = pPacket->aWrapBox[2] * pPacket->fX + pPacket->aWrapBox[0];
    pPacket->fY = pPacket->aWrapBox[3] * pPacket->fY + pPacket->aWrapBox[1];
    if (sz == NULL) {
        pLine = pPacket->szText;
    } else {
        pLine = sz;
    }
    p = pLine;
    pBreak = NULL;
    for (;; p++) {
        c = *p;
        if (c != ' ' && c != '\n' && c != '\r' && c != '\0') {
            continue;
        }
        cSaved = c;
        if (c == '\r') {
            cSaved = ' ';
        }
        *p = '\0';
        if (FO_fComputeStringSize(pFont, pPacket, pLine) <= pPacket->aWrapBox[2]) {
            // The line still fits up to here: remember the break and go on.
            *p = cSaved;
            pBreak = p;
            if (*p == '\0') {
                if (bDraw) {
                    FO_vAddPacketToFontSequence(pFont, pPacket, pLine);
                }
                break;
            }
            if (*p == '\r') {
                *p = ' ';
            }
            if (*p == '\n') {
                *p = '\0';
                if (bDraw) {
                    FO_vAddPacketToFontSequence(pFont, pPacket, pLine);
                }
                *p = cSaved;
                nLines++;
                pPacket->fY += fLine;
                if (bDraw && pPacket->fY + fLine > pPacket->aWrapBox[1] + pPacket->aWrapBox[3]) {
                    return nLines;
                }
                for (p++; *p != '\0'; p++) {
                    if (*p != ' ') {
                        break;
                    }
                }
                pLine = p;
                pBreak = NULL;
                p--;
            }
        } else {
            *p = cSaved;
            if (pBreak == NULL) {
                // One word wider than the box: cut it where it stops fitting.
                n = p - pLine - 1;
                for (; n > 0; n--) {
                    cSaved = pLine[n];
                    pLine[n] = '\0';
                    if (FO_fComputeStringSize(pFont, pPacket, pLine) <= pPacket->aWrapBox[2]) {
                        if (bDraw) {
                            FO_vAddPacketToFontSequence(pFont, pPacket, pLine);
                        }
                        nLines++;
                        pPacket->fY += fLine;
                        if (bDraw && pPacket->fY + fLine > pPacket->aWrapBox[1] + pPacket->aWrapBox[3]) {
                            return nLines;
                        }
                        pLine[n] = cSaved;
                        pLine += n;
                        p = pLine;
                        break;
                    }
                    pLine[n] = cSaved;
                }
                if (n == 0) {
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
                pPacket->fY += fLine;
                if (bDraw && pPacket->fY + fLine > pPacket->aWrapBox[1] + pPacket->aWrapBox[3]) {
                    return nLines;
                }
                for (; *pBreak != '\0'; pBreak++) {
                    if (*pBreak != ' ' && *pBreak != '\n') {
                        break;
                    }
                }
                pLine = pBreak;
                p = pBreak - 1;
                pBreak = NULL;
            }
        }
    }
    return nLines;
}

// The color of a point of the text under the packet's gradients, as a GXColor's bytes. fX and fY are
// where it is, the scales one over the text's width and height. The gradient across runs from
// fGradientStart to fGradientEnd and repeats, blending between the two stops around the point; the
// one down blends stop 4 into stop 5, and wins when both are on.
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

static void FO_GXSetTexCoordGen(s32 eDst, s32 eFunc, s32 eSrc, s32 nMtx) {
    GXSetTexCoordGen2(eDst, eFunc, eSrc, nMtx, 0, GX_PTIDENTITY);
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

void GxUtil_Begin(u32 ePrim, u32 eFormat, u16 nVerts) {
    GXBegin(ePrim, eFormat, nVerts);
}

static void FO_GXTexCoord2f32(f32 fU, f32 fV) {
    GXWGFifo.f32 = fU;
    GXWGFifo.f32 = fV;
}

static void FO_GXColor1u32(s32 nColor) {
    GXWGFifo.u32 = nColor;
}

static void FO_GXPosition2f32(f32 fX, f32 fY) {
    GXWGFifo.f32 = fX;
    GXWGFifo.f32 = fY;
}
