#ifndef DISCERROR_H
#define DISCERROR_H

// The disc-error screen, drawn straight into the frame buffer with its own 8x8 font while the drive
// reports a problem: the drawing (DiscError.c) and the messages (DiscErrorMessages.c).

#include "game_types.h"

// A font glyph's columns (DiscError.c gDiscErrorGlyphs, one per character 0x20..0x8A, computed from
// the bitmaps by DiscError_Init).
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
extern DiscGlyph  gDiscErrorGlyphs[107];   // each character's columns, from DiscError_Init
extern u8         gbDiscErrorFillBackground; // fill the unset pixels with the background colour
extern u8         gbDiscErrorFixedWidth;   // fixed width: every character 8 pixels
extern u8         gbDiscErrorCellPositions; // positions in 8-pixel cells
extern s32        gDiscErrorScreenHeight;  // frame-buffer height
extern s32        gDiscErrorScreenWidth;   // frame-buffer width, in pixels
extern u16        gDiscErrorTextColor;     // the text colour (gDiscErrorColors index)
extern u16*       gpDiscErrorFrameBuffer;  // the frame buffer
extern u32        gDiscErrorFrameBufferSize; // its size in bytes

void DiscError_Init(s32 nWidth, s32 nHeight, u32 uSize);  // set the frame buffer's size, measure the font
void DiscError_SetFrameBuffer(void* pFrameBuffer);                  // set the frame buffer to draw into
void DiscError_StoreFrameBuffer(void);                 // write the drawn screen back from the CPU cache
void DiscError_DrawFrame(int nLines);                  // the box, nLines text rows high
// Line nLine (from 1) of a message of nLines, centered on the screen; the lines are
// (nSpan - 1) * 8 / nLines font pixels apart, each two screen rows high.
void DiscError_DrawTextLine(int nLine, int nLines, int nSpan, const char* szText);

// ---- DiscErrorMessages.c ----------------------------------------------------------------------

// The lines of text the messages are made of (gDiscErrorMessages).
enum DiscErrorText {
    DISCERROR_TEXT_COVER_OPEN           = 0,
    DISCERROR_TEXT_TO_CONTINUE          = 1,
    DISCERROR_TEXT_CLOSE_COVER          = 2,
    DISCERROR_TEXT_INSERT_THE           = 3,
    DISCERROR_TEXT_GAME_DISC_1          = 4,
    DISCERROR_TEXT_DISC_NOT_READ        = 5,
    DISCERROR_TEXT_READ_THE             = 6,
    DISCERROR_TEXT_INSTRUCTION_BOOKLET  = 7,
    DISCERROR_TEXT_FOR_INFORMATION      = 8,
    DISCERROR_TEXT_ERROR_OCCURRED       = 9,
    DISCERROR_TEXT_TURN_POWER_OFF       = 10,
    DISCERROR_TEXT_FOR_INSTRUCTIONS     = 11,
    DISCERROR_TEXT_UNRECOGNIZED_STATUS  = 12,
    DISCERROR_TEXT_THIS_IS_NOT_THE      = 13,
    DISCERROR_TEXT_GAME_DISC_2          = 14,
    DISCERROR_NUM_TEXTS
};

// How DiscError.c draws the text that follows.
void DiscError_SetFillBackground(u8 bFill);            // paint the pixels around the letters black
void DiscError_SetFixedWidth(u8 bFixedWidth);          // every character 8 pixels wide, or its own width
void DiscError_SetCellPositions(u8 bCellPositions);    // positions in 8-pixel cells, or in pixels

#endif
