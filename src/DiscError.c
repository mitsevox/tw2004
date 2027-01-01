// DiscError.c: the disc-error screens ("The Disc Cover is open.", "Please insert the
// ... Game Disc", "An error has occurred.") shown from DiscError_WaitForDrive when the drive reports a
// problem. They are drawn straight into the frame buffer (YCbCr pixels, every row doubled) with
// the game's own 8x8 font, one nibble per pixel.

#include "game_types.h"
#include "engine.h"
#include "golfer.h"
#include "platform.h"
#include "game.h"
#include "discerror.h"
#include "core/startup.h"

static void fn_800B6C14(s16 nX, s16 nY, const char* pFmt, ...);
static void fn_800B6CD0(u16 nColor);
static void fn_800B6CD8(int nX, int nY, u8* szText);
static int  fn_800B6DA4(const char* szText);
static void fn_800B6E1C(int nX, int nY, int nRow, DiscGlyph* pGlyph);

DiscGlyph gDiscErrorGlyphs[107];

u8 gbDiscErrorFillBackground = 1;
u8 gbDiscErrorFixedWidth = 1;
u8 gbDiscErrorCellPositions = 1;

u32  gDiscErrorFrameBufferSize;
u16* gpDiscErrorFrameBuffer;
u16  gDiscErrorTextColor;
s32  gDiscErrorScreenWidth;
s32  gDiscErrorScreenHeight;

// The font: 107 glyphs of 8 x 8 pixels, one nibble per pixel.
u32 gDiscErrorFont[107 * 8] __attribute__((aligned(32))) = {
#include "DiscError_font.inc"
};

DiscColor gDiscErrorColors[9] = {
    {0xB4, 0x80, 0x80}, {0xA2, 0x2C, 0x8E}, {0x83, 0x9C, 0x2C}, {0x70, 0x48, 0x3A}, {0x54, 0xB8, 0xC6},
    {0x41, 0x64, 0xD4}, {0x23, 0xD4, 0x72}, {0x10, 0x80, 0x80}, {0x80, 0x80, 0x80},
};

// Write the drawn screen back from the CPU cache.
void DiscError_StoreFrameBuffer(void) {
    DCStoreRange(gpDiscErrorFrameBuffer, gDiscErrorFrameBufferSize);
}

// Set the frame buffer's size and measure every glyph of the font: its first and last lit
// columns, with one column of space each side. The characters with descenders sit two rows lower.
void DiscError_Init(s32 nWidth, s32 nHeight, u32 uSize) {
    int nLeft;
    int nRight;
    int n;
    int i;
    u32 uBits;
    u32 u;
    int bDrop;
    int j;

    gDiscErrorScreenWidth = nWidth;
    gDiscErrorScreenHeight = nHeight;
    gDiscErrorFrameBufferSize = uSize;
    for (n = 0; n < 107; n++) {
        uBits = 0;
        for (i = 0; i < 8; i++) {
            uBits |= gDiscErrorFont[n * 8 + i];
        }
        if (uBits != 0) {
            u = uBits;
            for (i = 7; i >= 0; i--) {
                if (u & 0xF) {
                    nRight = i;
                    break;
                }
                u >>= 4;
            }
            u = uBits;
            for (j = 7; j >= 0; j--) {
                if (u & 0xF0000000) {
                    nLeft = 7 - j;
                    break;
                }
                u <<= 4;
            }
            if (nLeft > 0) {
                nLeft--;
            }
            if (nRight < 7) {
                nRight++;
            }
        } else {
            nLeft = 0;
            nRight = 3;
        }
        gDiscErrorGlyphs[n].nLeft = nLeft;
        gDiscErrorGlyphs[n].nRight = nRight;
        gDiscErrorGlyphs[n].nWidth = nRight + 1 - nLeft;
        bDrop = (n == 'g' - 0x20 || n == ',' - 0x20 || n == ';' - 0x20 || n == 'j' - 0x20 ||
                 n == 'p' - 0x20 || n == 'q' - 0x20 || n == 'y' - 0x20);
        gDiscErrorGlyphs[n].nDrop = bDrop ? 2 : 0;
    }
}

void DiscError_SetFrameBuffer(void* pFrameBuffer) {
    gpDiscErrorFrameBuffer = pFrameBuffer;
}

// printf onto the screen at (nX, nY).
static void fn_800B6C14(s16 nX, s16 nY, const char* pFmt, ...) {
    char szText[256];
    va_list args;

    va_start(args, pFmt);
    vsprintf(szText, pFmt, args);
    va_end(args);
    fn_800B6CD8(nX, nY, (u8*)szText);
}

static void fn_800B6CD0(u16 nColor) {
    gDiscErrorTextColor = nColor;
}

// Draw a string, characters outside 0x20..0x8A as spaces.
static void fn_800B6CD8(int nX, int nY, u8* szText) {
    DiscGlyph* pGlyph;
    int n;
    u8 c;

    c = *szText;
    if (gbDiscErrorCellPositions) {
        nX *= 8;
    }
    while (c != 0) {
        if (c < 0x20) {
            c = 0x20;
        } else if (c >= 0x8B) {
            c = 0x20;
        }
        n = c - 0x20;
        pGlyph = &gDiscErrorGlyphs[n];
        if (gbDiscErrorFixedWidth) {
            pGlyph = NULL;
        }
        fn_800B6E1C(nX, nY, n * 8, pGlyph);
        if (gbDiscErrorFixedWidth) {
            nX += 8;
        } else {
            nX += pGlyph->nWidth;
        }
        c = *++szText;
    }
}

// A string's width in pixels.
static int fn_800B6DA4(const char* szText) {
    int nWidth;
    int n;
    u8 c;

    nWidth = 0;
    while ((c = *szText++) != 0) {
        if (gbDiscErrorFixedWidth) {
            nWidth += 8;
        } else {
            if (c < 0x20) {
                c = 0x20;
            } else if (c >= 0x8B) {
                c = 0x20;
            }
            n = c - 0x20;
            nWidth += gDiscErrorGlyphs[n].nWidth;
        }
    }
    return nWidth;
}

// Draw one glyph (its bitmap rows from gDiscErrorFont[nRow]) at twice the height; without a
// DiscGlyph every column is drawn (fixed width).
static void fn_800B6E1C(int nX, int nY, int nRow, DiscGlyph* pGlyph) {
    u16* pPixel;
    u16 uForeCb;
    u32* pBits;
    int nY2;
    u16 uForeCr;
    u16 uBackCb;
    u16 uBackCr;
    u16 uFore;
    u16 uBack;
    int nX2;
    u32 uBits;
    int bOdd;
    int nLine;
    int nCol;

    if (gbDiscErrorCellPositions) {
        nY *= 8;
    }
    if (pGlyph != NULL) {
        nY += pGlyph->nDrop;
    }
    uForeCb = (gDiscErrorColors[gDiscErrorTextColor].uY << 8) + gDiscErrorColors[gDiscErrorTextColor].uCb;
    uBackCb = (gDiscErrorColors[7].uY << 8) + gDiscErrorColors[7].uCb;
    uForeCr = (gDiscErrorColors[gDiscErrorTextColor].uY << 8) + gDiscErrorColors[gDiscErrorTextColor].uCr;
    uBackCr = (gDiscErrorColors[7].uY << 8) + gDiscErrorColors[7].uCr;
    uFore = uForeCb;
    uBack = uBackCb;
    pBits = &gDiscErrorFont[nRow];
    nY2 = nY * 2;
    bOdd = 0;
    for (nLine = 0; nLine < 8; nLine++) {
        nX2 = nX;
        uBits = *pBits;
        for (nCol = 0; nCol < 8; nCol++) {
            if (pGlyph == NULL || (nCol >= pGlyph->nLeft && nCol <= pGlyph->nRight)) {
                if (uBits & 0xF0000000) {
                    pPixel = gpDiscErrorFrameBuffer + nX2 + gDiscErrorScreenWidth * nY2;
                    pPixel[0] = uFore;
                    pPixel[gDiscErrorScreenWidth] = uFore;
                } else if (gbDiscErrorFillBackground) {
                    pPixel = gpDiscErrorFrameBuffer + nX2 + gDiscErrorScreenWidth * nY2;
                    pPixel[0] = uBack;
                    pPixel[gDiscErrorScreenWidth] = uBack;
                }
            }
            if (pGlyph == NULL || (nCol >= pGlyph->nLeft && nCol <= pGlyph->nRight)) {
                nX2++;
            }
            bOdd = 1 - bOdd;
            uBits <<= 4;
            if (bOdd) {
                uBack = uBackCb;
                uFore = uForeCb;
            } else {
                uBack = uBackCr;
                uFore = uForeCr;
            }
        }
        nY2 += 2;
        pBits++;
    }
}

// The screen's frame: nLines rows of 40 cells, box-drawing characters 0x82..0x89, centred on the
// 28 rows.
void DiscError_DrawFrame(int nLines) {
    char szLine[0x29];
    int nY;
    char* p;
    int i;

    DiscError_SetFillBackground(1);
    szLine[0x28] = 0;
    fn_800B6CD0(2);
    p = &szLine[1];
    nY = (28 - nLines) / 2;
    for (i = 0; i < nLines; i++) {
        if (i == 0 || i == nLines - 1) {
            if (i == 0) {
                szLine[0] = 0x82;
                szLine[0x27] = 0x83;
                Mem_set(p, 0x86, sizeof(szLine) - 3);
            } else {
                szLine[0] = 0x84;
                szLine[0x27] = 0x85;
                Mem_set(p, 0x88, sizeof(szLine) - 3);
            }
        } else {
            Mem_set(p, ' ', sizeof(szLine) - 3);
            szLine[0] = 0x89;
            szLine[0x27] = 0x87;
        }
        fn_800B6C14(12, nY, szLine);
        nY++;
    }
}

// Print line nLine of nLines, centred across the screen and spread over the frame's inner nSpan
// rows.
void DiscError_DrawTextLine(int nLine, int nLines, int nSpan, const char* szText) {
    int nWidth;
    f32 fStep;

    DiscError_SetCellPositions(0);
    DiscError_SetFillBackground(0);
    fn_800B6CD0(8);
    DiscError_SetFixedWidth(0);
    nWidth = fn_800B6DA4(szText);
    fStep = ((nSpan - 1) * 8) / nLines;
    fn_800B6C14((0x200 - (nWidth + 3)) / 2,
                ((fStep - 8.0f) + (224.0f - nLines * fStep)) / 2.0f + (nLine - 1) * fStep, szText);
    DiscError_SetCellPositions(1);
    DiscError_SetFixedWidth(1);
}
