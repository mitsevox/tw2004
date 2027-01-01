// breakline.h: GoBreakLine.c's state, the putt's break line (gpBreakLine, 0xAB40 bytes, allocated
// by BreakLine_InitModule).

#ifndef BREAKLINE_H
#define BREAKLINE_H

#include "engine.h"
#include "ball.h"

#define BREAKLINE_POINTS 450    // points along the line per view, two vertices each
#define BREAKLINE_VERTS  (BREAKLINE_POINTS * 2)

typedef struct BreakLine {
    ShaderObject aMesh[2];      // 0x0000  a mesh object per view (Skin.c's SD_InitShaderObject sets it up,
                                //         SD_FreeShaderObject frees it); the second only in split screen
    f32  aVert[2][BREAKLINE_VERTS][3];      // 0x0050  per view: the line's vertices, a pair per point
    f32  vPin[3];               // 0x54B0  the pin, from the course's pin set (BreakLine_InitForHole)
    u8   aColor[2][BREAKLINE_VERTS][4];     // 0x54BC  per view: the vertices' colours (anColor)
    f32  aUV[2][BREAKLINE_VERTS][2];        // 0x70DC  per view: the vertices' texture coordinates
    u8   bGrowing[2];           // 0xA91C  per view: the line is still being laid (BreakLine_Render); set by
                                //         BreakLine_Reset
    u8   unkA91E[0xA921 - 0xA91E];
    u8   abSkip[2];             // 0xA921  per view: set by BreakLine_InitForHole; BreakLine_Update clears it
                                //         instead of stepping the line once
    u8   unkA923[0xA928 - 0xA923];
    s32  anVerts[2];            // 0xA928  per view: the vertices laid so far (BreakLine_Render)
    u8   unkA930[0xA93C - 0xA930];
    Ball aBall[2];              // 0xA93C  per view: a copy of the player's ball, rolled by the line
    f32  aClosestPoints[2][4];  // 0xAAB4  per view: where the rolling ball came nearest the pin; its start
                                //         until it moves (BreakLine_GetClosestPointToCupPos hands it out)
    f32  fClosestDistanceSquared[2]; // 0xAAD4  per view: that point's squared distance from the pin; 1000000
                                     //         at the start
    u8   bPassedCup[2];         // 0xAADC  per view: the ball has stopped getting nearer the pin, or has
                                //         stopped
    u8   unkAADE[0xAAE0 - 0xAADE];
    f32  fSimSeconds;           // 0xAAE0  } the time and the tick BreakLine_Render rolls the ball by
    f32  fSimTick;              // 0xAAE4  } (Physics_TimedSimulation)
    u8   unkAAE8[0xAAEC - 0xAAE8];
    s32  nPointsPerTexture;     // 0xAAEC  the points of the line one repeat of the texture covers
    s32  nTexturePoint[2];      // 0xAAF0  per view: the points laid in the current repeat
    u8   unkAAF8[0xAB04 - 0xAAF8];
    TexBank*  pBank;            // 0xAB04  the "brkline" texture's bank
    TexEntry* pTex;             // 0xAB08  and the texture
    f32  fUnread1;              // 0xAB0C  set to 0.01
    f32  fScrollU;              // 0xAB10  } the texture's scrolling (TexAnim.fU, fV),
    f32  fScrollV;              // 0xAB14  }
    f32  fScrollSteps;          // 0xAB18  }   in so many steps a repeat (TexAnim.fScale)
    f32  fHalfWidth;            // 0xAB1C  how far to each side of the line its vertices are
    s32  anColor[4];            // 0xAB20  red, green, blue, alpha (0x80, 0x80, 0x80, 0x33)
    f32  fStartAlpha;           // 0xAB30  the line's alpha where the ball started
    f32  fEndAlpha;             // 0xAB34  and the alpha it fades to at its last point
    f32  fUnread2;              // 0xAB38  set to 20
    f32  fUnread3;              // 0xAB3C  set to 0.009
} BreakLine;
LAYOUT_ASSERT(BreakLine, 0xAB40);

extern BreakLine* gpBreakLine;
extern u8 gbBreakLineOn;        // the line is on

void BreakLine_Render(int nView);
void BreakLine_GetClosestPointToCupPos(int nView, f32* pOut);
void BreakLine_GetCaddyTipInfo(int nView, f32* pLong, f32* pSide);

void BreakLine_InitForHole(void);
void BreakLine_CloseAfterHole(void);
void BreakLine_InitModule(void);
void BreakLine_CloseModule(void);
void BreakLine_Update(int nView);

#endif
