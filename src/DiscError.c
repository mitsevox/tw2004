// DiscError.c: draws the disc-error screens: a box and its lines of text, straight into the frame buffer
// (YCbCr pixels, every row doubled) with a font of its own, 8 x 8 pixels a character. What they say is
// in DiscErrorMessages.c.

#include "game_types.h"
#include "engine.h"
#include "platform.h"
#include "discerror.h"
#include "core/startup.h"

#define DISCERROR_GLYPH_SIZE     8      // a character's width and height in font pixels
#define DISCERROR_SCREEN_COLUMNS (SCREEN_WIDTH / DISCERROR_GLYPH_SIZE)
#define DISCERROR_SCREEN_ROWS    (SCREEN_HEIGHT / 2 / DISCERROR_GLYPH_SIZE) // a font pixel is two rows high
#define DISCERROR_FRAME_COLUMNS  40     // the box's width in characters

// The font's characters that make the box.
enum DiscErrorFrameChar {
    DISCERROR_CHAR_TOP_LEFT     = 0x82,
    DISCERROR_CHAR_TOP_RIGHT    = 0x83,
    DISCERROR_CHAR_BOTTOM_LEFT  = 0x84,
    DISCERROR_CHAR_BOTTOM_RIGHT = 0x85,
    DISCERROR_CHAR_TOP          = 0x86,
    DISCERROR_CHAR_RIGHT        = 0x87,
    DISCERROR_CHAR_BOTTOM       = 0x88,
    DISCERROR_CHAR_LEFT         = 0x89
};

// The colors as gDiscErrorColors gives them.
enum DiscErrorColor {
    DISCERROR_COLOR_WHITE   = 0,
    DISCERROR_COLOR_YELLOW  = 1,
    DISCERROR_COLOR_CYAN    = 2,
    DISCERROR_COLOR_GREEN   = 3,
    DISCERROR_COLOR_MAGENTA = 4,
    DISCERROR_COLOR_RED     = 5,
    DISCERROR_COLOR_BLUE    = 6,
    DISCERROR_COLOR_BLACK   = 7,
    DISCERROR_COLOR_GRAY    = 8,
    DISCERROR_NUM_COLORS
};

static DiscGlyph gDiscErrorGlyphs[DISCERROR_NUM_GLYPHS];    // each character's columns, from DiscError_Init

u8 gbDiscErrorFillBackground = 1;
u8 gbDiscErrorFixedWidth = 1;
u8 gbDiscErrorCellPositions = 1;

static u32  gDiscErrorFrameBufferSize;      // in bytes
static u16* gpDiscErrorFrameBuffer;
static u16  gDiscErrorTextColor;            // a DISCERROR_COLOR_ value
static s32  gDiscErrorScreenWidth;          // the frame buffer's, in pixels
static s32  gDiscErrorUnreadScreenHeight;

// The font: a character's 8 rows, one hex digit a pixel (0 unlit), for each from the space (0x20) to 0x8A.
static u32 gDiscErrorFont[DISCERROR_NUM_GLYPHS * DISCERROR_GLYPH_SIZE] __attribute__((aligned(32))) = {
#include "DiscError_font.inc"
};

static DiscColor gDiscErrorColors[DISCERROR_NUM_COLORS] = {
    {0xB4, 0x80, 0x80}, {0xA2, 0x2C, 0x8E}, {0x83, 0x9C, 0x2C}, {0x70, 0x48, 0x3A}, {0x54, 0xB8, 0xC6},
    {0x41, 0x64, 0xD4}, {0x23, 0xD4, 0x72}, {0x10, 0x80, 0x80}, {0x80, 0x80, 0x80},
};

static void DiscError_Printf(s16 nX, s16 nY, const char* pFmt, ...);
static void DiscError_SetTextColor(u16 nColor);
static void DiscError_DrawString(int nX, int nY, u8* szText);
static int  DiscError_GetStringWidth(const char* szText);
static void DiscError_DrawGlyph(int nX, int nY, int nFontRow, DiscGlyph* pGlyph);

// Writes the drawn screen back from the CPU cache, so that it shows.
void DiscError_StoreFrameBuffer(void) {
    DCStoreRange(gpDiscErrorFrameBuffer, gDiscErrorFrameBufferSize);
}

// Takes the frame buffer's size and measures every character of the font: its first and last lit columns,
// with a column of space on each side where the 8 have room; an empty one is four columns wide. Commas,
// semicolons and the letters with a tail sit two font pixels lower.
void DiscError_Init(s32 nWidth, s32 nHeight, u32 uSize) {
    int nLeft;
    int nRight;
    int nGlyph;
    int i;
    u32 uBits;
    u32 uShifted;
    int bDrop;
    int j;

    gDiscErrorScreenWidth = nWidth;
    gDiscErrorUnreadScreenHeight = nHeight;
    gDiscErrorFrameBufferSize = uSize;
    for (nGlyph = 0; nGlyph < DISCERROR_NUM_GLYPHS; nGlyph++) {
        uBits = 0;
        for (i = 0; i < DISCERROR_GLYPH_SIZE; i++) {
            uBits |= gDiscErrorFont[nGlyph * DISCERROR_GLYPH_SIZE + i];
        }
        if (uBits != 0) {
            uShifted = uBits;
            for (i = 7; i >= 0; i--) {
                if (uShifted & 0xF) {
                    nRight = i;
                    break;
                }
                uShifted >>= 4;
            }
            uShifted = uBits;
            for (j = 7; j >= 0; j--) {
                if (uShifted & 0xF0000000) {
                    nLeft = 7 - j;
                    break;
                }
                uShifted <<= 4;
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
        gDiscErrorGlyphs[nGlyph].nLeft = nLeft;
        gDiscErrorGlyphs[nGlyph].nRight = nRight;
        gDiscErrorGlyphs[nGlyph].nWidth = nRight + 1 - nLeft;
        bDrop = (nGlyph == 'g' - ' ' || nGlyph == ',' - ' ' || nGlyph == ';' - ' ' || nGlyph == 'j' - ' ' ||
                 nGlyph == 'p' - ' ' || nGlyph == 'q' - ' ' || nGlyph == 'y' - ' ');
        gDiscErrorGlyphs[nGlyph].nDrop = bDrop ? 2 : 0;
    }
}

void DiscError_SetFrameBuffer(void* pFrameBuffer) {
    gpDiscErrorFrameBuffer = pFrameBuffer;
}

// printf onto the screen at (nX, nY), in characters or font pixels (gbDiscErrorCellPositions).
static void DiscError_Printf(s16 nX, s16 nY, const char* pFmt, ...) {
    char szText[256];
    va_list args;

    va_start(args, pFmt);
    vsprintf(szText, pFmt, args);
    va_end(args);
    DiscError_DrawString(nX, nY, (u8*)szText);
}

static void DiscError_SetTextColor(u16 nColor) {
    gDiscErrorTextColor = nColor;
}

// Draws a string; a character the font lacks is drawn as a space.
static void DiscError_DrawString(int nX, int nY, u8* szText) {
    DiscGlyph* pGlyph;
    int nGlyph;
    u8 c;

    c = *szText;
    if (gbDiscErrorCellPositions) {
        nX *= DISCERROR_GLYPH_SIZE;
    }
    while (c != 0) {
        if (c < ' ') {
            c = ' ';
        } else if (c >= ' ' + DISCERROR_NUM_GLYPHS) {
            c = ' ';
        }
        nGlyph = c - ' ';
        pGlyph = &gDiscErrorGlyphs[nGlyph];
        if (gbDiscErrorFixedWidth) {
            pGlyph = NULL;
        }
        DiscError_DrawGlyph(nX, nY, nGlyph * DISCERROR_GLYPH_SIZE, pGlyph);
        if (gbDiscErrorFixedWidth) {
            nX += DISCERROR_GLYPH_SIZE;
        } else {
            nX += pGlyph->nWidth;
        }
        c = *++szText;
    }
}

// A string's width in font pixels.
static int DiscError_GetStringWidth(const char* szText) {
    int nWidth;
    int nGlyph;
    u8 c;

    nWidth = 0;
    while ((c = *szText++) != 0) {
        if (gbDiscErrorFixedWidth) {
            nWidth += DISCERROR_GLYPH_SIZE;
        } else {
            if (c < ' ') {
                c = ' ';
            } else if (c >= ' ' + DISCERROR_NUM_GLYPHS) {
                c = ' ';
            }
            nGlyph = c - ' ';
            nWidth += gDiscErrorGlyphs[nGlyph].nWidth;
        }
    }
    return nWidth;
}

// Draws one character, its 8 rows from gDiscErrorFont[nFontRow], each on two rows of the screen. With
// pGlyph only its own columns are drawn and it sits nDrop lower; without, all eight. A pixel holds one of
// the color's two chroma values: the blue in odd columns and the first of all, the red in the others.
static void DiscError_DrawGlyph(int nX, int nY, int nFontRow, DiscGlyph* pGlyph) {
    u16* pPixel;
    u16 uForeCb;
    u32* pBits;
    int nScreenY;
    u16 uForeCr;
    u16 uBackCb;
    u16 uBackCr;
    u16 uFore;
    u16 uBack;
    int nScreenX;
    u32 uBits;
    int bOdd;
    int nRow;
    int nColumn;

    if (gbDiscErrorCellPositions) {
        nY *= DISCERROR_GLYPH_SIZE;
    }
    if (pGlyph != NULL) {
        nY += pGlyph->nDrop;
    }
    uForeCb = (gDiscErrorColors[gDiscErrorTextColor].uY << 8) + gDiscErrorColors[gDiscErrorTextColor].uCb;
    uBackCb = (gDiscErrorColors[DISCERROR_COLOR_BLACK].uY << 8) + gDiscErrorColors[DISCERROR_COLOR_BLACK].uCb;
    uForeCr = (gDiscErrorColors[gDiscErrorTextColor].uY << 8) + gDiscErrorColors[gDiscErrorTextColor].uCr;
    uBackCr = (gDiscErrorColors[DISCERROR_COLOR_BLACK].uY << 8) + gDiscErrorColors[DISCERROR_COLOR_BLACK].uCr;
    uFore = uForeCb;
    uBack = uBackCb;
    pBits = &gDiscErrorFont[nFontRow];
    nScreenY = nY * 2;
    bOdd = 0;
    for (nRow = 0; nRow < DISCERROR_GLYPH_SIZE; nRow++) {
        nScreenX = nX;
        uBits = *pBits;
        for (nColumn = 0; nColumn < DISCERROR_GLYPH_SIZE; nColumn++) {
            if (pGlyph == NULL || (nColumn >= pGlyph->nLeft && nColumn <= pGlyph->nRight)) {
                if (uBits & 0xF0000000) {
                    pPixel = gpDiscErrorFrameBuffer + nScreenX + gDiscErrorScreenWidth * nScreenY;
                    pPixel[0] = uFore;
                    pPixel[gDiscErrorScreenWidth] = uFore;
                } else if (gbDiscErrorFillBackground) {
                    pPixel = gpDiscErrorFrameBuffer + nScreenX + gDiscErrorScreenWidth * nScreenY;
                    pPixel[0] = uBack;
                    pPixel[gDiscErrorScreenWidth] = uBack;
                }
            }
            if (pGlyph == NULL || (nColumn >= pGlyph->nLeft && nColumn <= pGlyph->nRight)) {
                nScreenX++;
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
        nScreenY += 2;
        pBits++;
    }
}

// Draws the box the text goes in, black with a border: nLines rows of 40 characters in the middle of the
// screen.
void DiscError_DrawFrame(int nLines) {
    char szLine[DISCERROR_FRAME_COLUMNS + 1];
    int nY;
    char* pInside;
    int i;

    DiscError_SetFillBackground(1);
    szLine[DISCERROR_FRAME_COLUMNS] = '\0';
    DiscError_SetTextColor(DISCERROR_COLOR_CYAN);
    pInside = &szLine[1];
    nY = (DISCERROR_SCREEN_ROWS - nLines) / 2;
    for (i = 0; i < nLines; i++) {
        if (i == 0 || i == nLines - 1) {
            if (i == 0) {
                szLine[0] = DISCERROR_CHAR_TOP_LEFT;
                szLine[DISCERROR_FRAME_COLUMNS - 1] = DISCERROR_CHAR_TOP_RIGHT;
                Mem_set(pInside, DISCERROR_CHAR_TOP, DISCERROR_FRAME_COLUMNS - 2);
            } else {
                szLine[0] = DISCERROR_CHAR_BOTTOM_LEFT;
                szLine[DISCERROR_FRAME_COLUMNS - 1] = DISCERROR_CHAR_BOTTOM_RIGHT;
                Mem_set(pInside, DISCERROR_CHAR_BOTTOM, DISCERROR_FRAME_COLUMNS - 2);
            }
        } else {
            Mem_set(pInside, ' ', DISCERROR_FRAME_COLUMNS - 2);
            szLine[0] = DISCERROR_CHAR_LEFT;
            szLine[DISCERROR_FRAME_COLUMNS - 1] = DISCERROR_CHAR_RIGHT;
        }
        DiscError_Printf((DISCERROR_SCREEN_COLUMNS - DISCERROR_FRAME_COLUMNS) / 2, nY, szLine);
        nY++;
    }
}

// Draws line nLine (from 1) of a message of nLines in gray, over what is there. The lines are
// (nSpan - 1) * 8 / nLines font pixels apart, and the whole message is centered on the screen.
void DiscError_DrawTextLine(int nLine, int nLines, int nSpan, const char* szText) {
    int nWidth;
    f32 fStep;

    DiscError_SetCellPositions(0);
    DiscError_SetFillBackground(0);
    DiscError_SetTextColor(DISCERROR_COLOR_GRAY);
    DiscError_SetFixedWidth(0);
    nWidth = DiscError_GetStringWidth(szText);
    fStep = ((nSpan - 1) * DISCERROR_GLYPH_SIZE) / nLines;
    DiscError_Printf((SCREEN_WIDTH - (nWidth + 3)) / 2,
                     ((fStep - 8.0f) + (SCREEN_HEIGHT / 2.0f - nLines * fStep)) / 2.0f + (nLine - 1) * fStep,
                     szText);
    DiscError_SetCellPositions(1);
    DiscError_SetFixedWidth(1);
}
