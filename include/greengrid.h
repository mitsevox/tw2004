// greengrid.h: the grid drawn over the putting green (GoGreenGrid.c): its state, a grid per view, and
// its functions.

#ifndef GREENGRID_H
#define GREENGRID_H

#include "engine.h"

#define GREENGRID_NUM_VIEWS     2       // the second is for split screen
#define GREENGRID_COLUMNS       4       // points across the grid
#define GREENGRID_MAX_ROWS      16      // the most points along it
#define GREENGRID_SPLIT_MAX_ROWS 8      // ... in split screen
#define GREENGRID_MAX_VERTS     256     // four for each point: two in the lines across, two in those along
#define GREENGRID_SPLIT_MAX_VERTS 128
#define GREENGRID_POINTS_PER_FRAME 4    // the heights GR_UpdateGreenGrid looks up in a call

typedef struct GreenGrid {
    ShaderObject mesh[GREENGRID_NUM_VIEWS];     // 0x000
    f32* pVerts[GREENGRID_NUM_VIEWS];           // 0x050  positions, three floats each
    f32* pUVs[GREENGRID_NUM_VIEWS];             // 0x058  texture coordinates, two floats each
    u8*  pColors[GREENGRID_NUM_VIEWS];          // 0x060  red, green, blue, alpha
    u16* pIndices[GREENGRID_NUM_VIEWS];         // 0x068  the line strip's vertices
    s32  nVerts;                // 0x070  } how many of each there are in the view being built
    s32  nIndices;              // 0x074  }
    f32* pHeights[GREENGRID_NUM_VIEWS];         // 0x078  the ground's height under each point, row by row
    f32  vCorner[GREENGRID_NUM_VIEWS][4];       // 0x080  the first point, its x and z
    f32  vDirection[GREENGRID_NUM_VIEWS][4];    // 0x0A0  from the ball to the target, level, unit length
    f32  vTarget[GREENGRID_NUM_VIEWS][4];       // 0x0C0  the target the grid was laid out for
    s32  nPointsDone[GREENGRID_NUM_VIEWS];      // 0x0E0  the points whose height has been looked up
    s32  nColumns;              // 0x0E8  GREENGRID_COLUMNS
    s32  nRows[GREENGRID_NUM_VIEWS];            // 0x0EC  points along the grid
    f32  fCellWidth;            // 0x0F4  yards between points across the grid
    f32  fCellLength;           // 0x0F8  yards between points along it, in the view laid out last
    f32  fCellTextureLength;    // 0x0FC  how much of the texture goes along a line as long as a cell is wide
    f32  fScrollSpeed;          // 0x100  repeats of the texture a frame for each yard a cell falls
    s32  bTextured;             // 0x104  always 1
    s32  vColor[4];             // 0x108  red, green, blue, alpha
} GreenGrid;
LAYOUT_ASSERT(GreenGrid, 0x118);

extern GreenGrid* gpGreenGrid;

void GR_vInit(void);
void GR_vInitForHole(void);
void GR_vClose(void);
void GR_ResetGreenGrid(s32 viewport);
void GR_UpdateGreenGrid(s32 viewport);
void GR_DrawGreenGrid(s32 viewport);

#endif
