// breakline.h: the putt's break line (GoBreakLine.c): its state, a line per view, and its functions.

#ifndef BREAKLINE_H
#define BREAKLINE_H

#include "engine.h"
#include "ball.h"

#define BREAKLINE_NUM_VIEWS   2         // the second is for split screen
#define BREAKLINE_POINTS      450       // points there is room for along a view's line, two vertices each
#define BREAKLINE_VERTS       (BREAKLINE_POINTS * 2)
#define BREAKLINE_SPLIT_VERTS (BREAKLINE_VERTS / 2)     // the most a line should have in split screen
#define BREAKLINE_MAX_TARGET_DISTANCE 75.0f     // yards: a putt at a target this far has no line

typedef struct BreakLine {
    ShaderObject mesh[BREAKLINE_NUM_VIEWS];         // 0x0000
    f32  aVerts[BREAKLINE_NUM_VIEWS][BREAKLINE_VERTS][3];   // 0x0050  a pair per point of the line
    f32  vPin[3];               // 0x54B0
    u8   aColors[BREAKLINE_NUM_VIEWS][BREAKLINE_VERTS][4];  // 0x54BC
    f32  aUVs[BREAKLINE_NUM_VIEWS][BREAKLINE_VERTS][2];     // 0x70DC
    u8   bGrowing[BREAKLINE_NUM_VIEWS];     // 0xA91C  the line's ball still rolls and lays points
    u8   unkA91E[0xA921 - 0xA91E];
    u8   bSkip[BREAKLINE_NUM_VIEWS];        // 0xA921  don't draw the line this once (BreakLine_Update)
    u8   unkA923[0xA928 - 0xA923];
    s32  nVerts[BREAKLINE_NUM_VIEWS];       // 0xA928  the vertices laid so far
    u8   unkA930[0xA93C - 0xA930];
    PhysicsBall_t ball[BREAKLINE_NUM_VIEWS];        // 0xA93C  the copy of the player's ball that lays the
                                                    //         line
    f32  vClosestPoint[BREAKLINE_NUM_VIEWS][4];     // 0xAAB4  where that ball came nearest the pin
    f32  fClosestDistanceSquared[BREAKLINE_NUM_VIEWS];  // 0xAAD4  and how near, squared
    u8   bPassedCup[BREAKLINE_NUM_VIEWS];   // 0xAADC  it has stopped getting nearer the pin, or stopped
    u8   unkAADE[0xAAE0 - 0xAADE];
    f32  fSimSeconds;           // 0xAAE0  } how far that ball is rolled at a time, as
    f32  fSimTick;              // 0xAAE4  } Physics_TimedSimulation takes it
    u8   unkAAE8[0xAAEC - 0xAAE8];
    s32  nPointsPerTexture;     // 0xAAEC  the points of the line one repeat of the texture covers
    s32  nTexturePoint[BREAKLINE_NUM_VIEWS];        // 0xAAF0  the points laid in the current repeat
    u8   unkAAF8[0xAB04 - 0xAAF8];
    TX_STextureGroup* pBank;       // 0xAB04  the texture's bank
    TX_STextureGroupTexture* pTex; // 0xAB08  the texture, "brkline"
    f32  fUnread1;              // 0xAB0C  0.01
    f32  fScrollU;              // 0xAB10  } the texture's scrolling (TexAnim.fSpeedU and fSpeedV),
    f32  fScrollV;              // 0xAB14  }
    f32  fScrollSteps;          // 0xAB18  } in so many steps a repeat (TexAnim.fSteps)
    f32  fHalfWidth;            // 0xAB1C  yards from the line's middle to either edge
    s32  vColor[4];             // 0xAB20  red, green, blue, alpha
    f32  fStartAlpha;           // 0xAB30  the alpha where the ball started
    f32  fEndAlpha;             // 0xAB34  the alpha it fades to at the last point
    f32  fUnread2;              // 0xAB38  20
    f32  fUnread3;              // 0xAB3C  0.009
} BreakLine;
LAYOUT_ASSERT(BreakLine, 0xAB40);

extern BreakLine* gpBreakLine;
extern u8 gbBreakLineOn;        // a line was started on this hole

void BreakLine_InitModule(void);
void BreakLine_CloseModule(void);
void BreakLine_InitForHole(void);
void BreakLine_CloseAfterHole(void);
void BreakLine_Update(int viewport);
void BreakLine_GetClosestPointToCupPos(int viewport, f32* location);
void BreakLine_Reset(int viewport);
// The caddie's putt read, in feet past (+) or short (-) of the cup and to its side.
void BreakLine_GetCaddyTipInfo(int viewport, f32* pForwardBack, f32* pRightLeft);

#endif
