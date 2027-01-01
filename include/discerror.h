#ifndef DISCERROR_H
#define DISCERROR_H

// The disc-error screen, drawn straight into the frame buffer with its own 8x8 font while the drive
// reports a problem: the drawing (DiscError.c) and the messages (DiscErrorMessages.c).

#include "game_types.h"

// The font's characters, from the space (0x20) to 0x8A.
#define DISCERROR_NUM_GLYPHS 107

// What DiscError_Init measures of a font character, in font pixels.
typedef struct DiscGlyph {
    u8   nLeft;                 // 0x00  first column drawn
    u8   nRight;                // 0x01  last column drawn
    u8   nWidth;                // 0x02  how far the pen moves
    s8   nDrop;                 // 0x03  how much lower it sits (2 for , ; g j p q y)
} DiscGlyph;
LAYOUT_ASSERT(DiscGlyph, 0x4);

// A frame-buffer color: brightness and the blue and red chroma. A pixel holds the brightness and one chroma.
typedef struct DiscColor {
    u32  uY;                    // 0x00
    u32  uCb;                   // 0x04
    u32  uCr;                   // 0x08
} DiscColor;
LAYOUT_ASSERT(DiscColor, 0xC);

extern u8 gbDiscErrorFillBackground;    // paint the pixels around the letters black
extern u8 gbDiscErrorFixedWidth;        // every character 8 pixels wide, or its own width
extern u8 gbDiscErrorCellPositions;     // positions in 8-pixel cells, or in pixels

void DiscError_Init(s32 nWidth, s32 nHeight, u32 uSize);    // the frame buffer's size; measures the font
void DiscError_SetFrameBuffer(void* pFrameBuffer);          // the frame buffer to draw into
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
