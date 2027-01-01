#ifndef DISCERROR_H
#define DISCERROR_H

// DiscError.c: the disc-error screen, drawn straight into the frame buffer with its own 8x8 font
// while the drive reports a problem.

#include "game_types.h"

// A font glyph's columns (DiscError.c gDiscErrorGlyphs, one per character 0x20..0x8A, computed from
// the bitmaps by fn_800B694C).
typedef struct DiscGlyph {
    u8   nLeft;                 // 0x00  first column drawn
    u8   nRight;                // 0x01  last column drawn
    u8   nWidth;                // 0x02  how far the pen moves
    s8   nDrop;                 // 0x03  rows the glyph sits lower (2 for , ; g j p q y)
} DiscGlyph;
LAYOUT_ASSERT(DiscGlyph, 0x4);

// A frame-buffer colour (DiscError.c gDiscErrorColors): luma and the two chroma values; a pixel pair
// is written as Y|Cb then Y|Cr.
typedef struct DiscColor {
    u32  uY;                    // 0x00
    u32  uCb;                   // 0x04
    u32  uCr;                   // 0x08
} DiscColor;
LAYOUT_ASSERT(DiscColor, 0xC);

extern u32        gDiscErrorFont[107 * 8]; // the font: 8 rows of 8 nibbles for each character 0x20..0x8A
extern DiscColor  gDiscErrorColors[9];     // the colours (7 black, 8 grey)
extern DiscGlyph  gDiscErrorGlyphs[107];   // each character's columns, from fn_800B694C
extern const char** gppDiscErrorMessages;  // the screen's messages in the current language
extern u8         gbDiscErrorFillBackground; // fill the unset pixels with the background colour
extern u8         gbDiscErrorFixedWidth;   // fixed width: every character 8 pixels
extern u8         gbDiscErrorCellPositions; // positions in 8-pixel cells
extern s32        gDiscErrorScreenHeight;  // frame-buffer height
extern s32        gDiscErrorScreenWidth;   // frame-buffer width, in pixels
extern u16        gDiscErrorTextColor;     // the text colour (gDiscErrorColors index)
extern u16*       gpDiscErrorFrameBuffer;  // the frame buffer
extern u32        gDiscErrorFrameBufferSize; // its size in bytes
extern u8         gbDiscJustChanged;       // the cover was just closed or the wrong disc is in: for 8 seconds
                                           // a console reset passes nReset 1, not 0
extern u32        gDiscChangedTick;        // when (OSGetTick)

void fn_800B694C(s32 nWidth, s32 nHeight, u32 uSize);  // set the frame buffer's size, measure the font
void fn_800B6C0C(void* pFrameBuffer);                  // set the frame buffer to draw into
void fn_800B6924(void);
void fn_800B6FCC(int nLines);
void fn_800B70E8(int nLine, int nLines, int nSpan, const char* szText);

#endif
