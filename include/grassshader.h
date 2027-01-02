// grassshader.h: the grass around the camera: the shader object that builds and draws it in rows over the
// terrain (GoShaderObject_Grass_Gc.c), the hole's grass file, and the manager that picks the cells to draw
// (GoGrass.c).

#ifndef GRASSSHADER_H
#define GRASSSHADER_H

#include "engine.h"
#include "camera.h"
#include "unsorted/cull.h"
#include "dynobj.h"
#include "gx.h"

// The width and height of the texture the grass is drawn into from above (Grass_UpdateTopTexture).
#define GRASS_TOP_TEXTURE_SIZE 256

#define GRASS_CELL_SIZE       2.5f  // yards: the side of a cell of the hole's grass grid, a square
#define GRASS_NUM_ROW_OFFSETS 8     // texture offsets the rows of a cell take in turn
#define GRASS_NUM_SWAYS       16    // sway offsets the vertices take in turn
#define GRASS_NUM_TEXTURES    4     // gGrassTextureNames
#define GRASS_NUM_BUFFERS     16    // GrassManager.pBuffers, each the grass of a cell
#define GRASS_NUM_LARGE_BUFFERS 4   // the first of them hold more
#define GRASS_LARGE_BUFFER_VERTS 600
#define GRASS_BUFFER_VERTS    450
#define GRASS_VERT_SIZE       16    // bytes: four GrassWords
#define GRASS_MAX_NETWORKS    10
#define GRASS_FILE_VERSION    100   // GrassFileHeader.nVersion: the header places the grid
#define GRASS_NO_TILE         (-1)  // GrassManager.pCellTiles: no grass in the cell

// One word of the grass vertex buffer. A vertex is four words: x, y, z, then four bytes: nRowOffset at
// the time, 1, the row's vertex count (on a row's first vertex) and 1 on a row's first vertex.
// The buffer is walked in words (GrassPacket_iEndPacket divides the word count by 4).
typedef union GrassWord {
    f32 f;
    s8  b[4];
} GrassWord;

// One shell's run of vertices in the buffer.
typedef struct GrassShell {
    GrassWord* pStart;          // 0x0
    u32        nVerts;          // 0x4
} GrassShell;

// The grass parameters SD_vShaderObject_Grass_Type_SetParameters is given (what the drawing reads).
typedef struct GrassParams {
    f32 fUnread;                // 0x00  128
    f32 aOriginAndTexWidth[3];  // 0x04  [0] and [1]: the cell's x and z; [2]: the width of one repeat of the
                                //       blade texture. [0] (set 0) or [2] (set 1) is also subtracted for the
                                //       texture's s
    f32 aSetAlphas[2];          // 0x10  per shell set: the opacity
    s32 aSetRuns[2];            // 0x18  per shell set: which of its two vertex runs to draw
    f32 fBladeHeight;           // 0x20  how far the upper vertices are raised
    s32 nSet;                   // 0x24  which shell set to draw
} GrassParams;
LAYOUT_ASSERT(GrassParams, 0x28);

// A grass object's render record (one 32-byte node of the type's pool): two sets of two vertex runs.
typedef struct GrassRenderData {
    GrassWord* apVerts[2][2];   // 0x00
    s32        anVerts[2][2];   // 0x10
} GrassRenderData;

// The grass type's data.
typedef struct SD_SShaderTypeData_Grass_Static {
    u16        aRowPoints[2][128]; // 0x000  the terrain points of the row being built and of the row before
    u8         aRowSteps[2][128]; // 0x200  per point: the 0/1 step to its edge's other end
    GrassShell aShells[10];     // 0x300
    GrassWord* pBase;           // 0x350  the start of the packet being built
    GrassWord* pCur;            // 0x354  the next free vertex
    GrassWord* pEnd;            // 0x358  the end of the buffer
    GrassWord* pUnreadRowStart; // 0x35C
    GrassWord* pRow;            // 0x360  the first vertex of the current row
    u32        unk364;
    MemPoolPtr pPool;           // 0x368  32 render records
    GrassParams* pParams;       // 0x36C  set by SD_vShaderObject_Grass_Type_SetParameters
    f32        fUnreadBladeHeight; // 0x370
    s8         nRowOffset;      // 0x374  the row's number % GRASS_NUM_ROW_OFFSETS, kept in its vertices:
                                //        picks the row's texture offset
    u8         unk375[3];
} SD_SShaderTypeData_Grass_Static;
LAYOUT_ASSERT(SD_SShaderTypeData_Grass_Static, 0x378);

extern SD_SShaderTypeData_Grass_Static SD_gGrassTypeData;
extern SD_SShaderTypeData_Grass_Static* SD_gpGrassTypeData;

// The data after the last node of a grass network (Grass_LoadNetworkData).
typedef struct GrassNetworkData {
    s32  nTexture;              // 0x0  which of gGrassTextureNames the blades have
    f32  fBladeHeight;          // 0x4  yards
} GrassNetworkData;

// The hole's grass file ('gras', Grass_LoadStreamFile): a GrassFileBlock and the tiles' rows, a
// GrassFileHeader and the grid's cells (GrassManager.pCellTiles), a GrassFileBlock and the tiles.
typedef struct GrassFileBlock {
    s32  nSize;                 // 0x0  the bytes of rows, or the number of tiles, that follow
    u8   unk4[0x10 - 0x4];
} GrassFileBlock;
LAYOUT_ASSERT(GrassFileBlock, 0x10);

typedef struct GrassFileHeader {
    s32  nCells;                // 0x0
    u16  nVersion;              // 0x4  GRASS_FILE_VERSION: the next three are there
    s16  nGridMinX;             // 0x6  } the grid's corner, in yards
    s16  nGridMinZ;             // 0x8  }
    s16  nGridWidth;            // 0xA  its cells along x
    u8   unkC[0x10 - 0xC];
} GrassFileHeader;
LAYOUT_ASSERT(GrassFileHeader, 0x10);

// The grass of a cell.
typedef struct GrassTile {
    s32  nVerts;                // 0x00  sizes the buffer it needs (Grass_PlaceCell)
    f32  fMinHeight;            // 0x04  } how low and high the ground goes in the cell
    f32  fMaxHeight;            // 0x08  }
    u8   unkC[0x10 - 0xC];
    u32  aSetData[2];           // 0x10  the rows along x and along z: offsets in the file, made into
                                //       addresses on load
} GrassTile;
LAYOUT_ASSERT(GrassTile, 0x18);

// A buffer for the built grass of a cell.
typedef struct GrassBuffer {
    f32  fX;                    // 0x00  } the cell's corner
    f32  fZ;                    // 0x04  }
    f32  fDistanceSquared;      // 0x08  from the camera to the middle of the cell's grass
    s32  nPlacedKind;           // 0x0C  always 1
    u8   bPlaced;               // 0x10  it is in the list being built
    u8   unk11[0x14 - 0x11];
    UObjMeshPart part;          // 0x14  draws it, SD_TYPE_GRASS
    void* pVerts;               // 0x40  nVerts vertices of GRASS_VERT_SIZE bytes
    s32  nVerts;                // 0x44
    GrassTile* pTile;           // 0x48  what it was built from
} GrassBuffer;
LAYOUT_ASSERT(GrassBuffer, 0x4C);

// What a buffer's grass is built from (SD_vShaderObject_Grass_Static_Init).
typedef struct GrassBufferDesc {
    GrassTile* pTile;           // 0x00
    void* pVerts;               // 0x04
    s32  nVerts;                // 0x08
    f32  fX;                    // 0x0C  } the cell's corner
    f32  fZ;                    // 0x10  }
    f32  fBladeHeight;          // 0x14
} GrassBufferDesc;
LAYOUT_ASSERT(GrassBufferDesc, 0x18);

// GoGrass.c's state.
typedef struct GrassManager {
    TexEntry* pTex;             // 0x000  } the blades' texture
    TexBank*  pBank;            // 0x004  }
    s16* pCellTiles;            // 0x008  each grid cell's row of pTiles, or GRASS_NO_TILE
    GrassTile* pTiles;          // 0x00C
    s32  nTiles;                // 0x010
    s16  nGridMinX;             // 0x014  } the grid's corner, in yards
    s16  nGridMinZ;             // 0x016  }
    s16  nGridWidth;            // 0x018  its cells along x
    s16  nGridLength;           // 0x01A  ... and along z
    s32  nNetworks;             // 0x01C  the hole's grass networks loaded so far
    GrassNetworkData* apNetworkData[GRASS_MAX_NETWORKS];    // 0x020
    struct TNetwork* apNetworks[GRASS_MAX_NETWORKS];        // 0x048
    void* pCamera;              // 0x070  the top camera, looking straight down, made of the next three
    CA_SCamera* pLens;          // 0x074  flat, 20 x 20 yards
    FB_SFrameBuffer* pFrameBuf; // 0x078  GRASS_TOP_TEXTURE_SIZE square
    VM_SViewport* pViewport;    // 0x07C
    GxTexture unreadTexture;    // 0x080  on the screen copy's pixels
    f32  fMinX;                 // 0x0B0  } the range of the placed cells' corners
    f32  fMaxX;                 // 0x0B4  }
    f32  fMinZ;                 // 0x0B8  }
    f32  fMaxZ;                 // 0x0BC  }
    s32  nUnread1;              // 0x0C0  10
    u8   unkC4[0xD8 - 0xC4];
    GrassBuffer** apReleaseQueue;       // 0x0D8  a stack of the buffers to free on the next update
    GrassBuffer** apFreeBuffers;        // 0x0DC  GRASS_NUM_BUFFERS slots, the empty ones NULL
    s32  nBuffers;              // 0x0E0  GRASS_NUM_BUFFERS
    u32  nReleaseQueued;        // 0x0E4  how many are in apReleaseQueue
    u32  nFreeBuffers;          // 0x0E8  ... and in apFreeBuffers
    GrassBuffer* pBuffers;      // 0x0EC
    GrassBuffer** apVisibleBuffers[2];  // 0x0F0  the cells to draw, and those of the update before
    s32  aNumVisibleBuffers[2]; // 0x0F8
    s32  nCurrentList;          // 0x100  which of the two is to be drawn
    s32  nUnread2;              // 0x104  0
    f32  aTopTexGen[2][4];      // 0x108  the top texture's s, t at a point: [0] + its x, z * [1]
    u8   unk128[0x148 - 0x128];
    f32  aFade[2][4];           // 0x148  a vertex's opacity: [0][3] + its distance * [1][3], held to 0..1
    f32  aRowOffsets[GRASS_NUM_ROW_OFFSETS];    // 0x168  yards the blades' texture is moved along a row, by
                                                //        the row's number
    u8   unk188[0x208 - 0x188];
    f32  vUnreadColor[4];       // 0x208
    f32  vUnreadLookColor[4];   // 0x218
    f32  fSwayStepX;            // 0x228  } handed on with the sways, never read
    f32  fSwayStepZ;            // 0x22C  }
    f32  aSwayOffsets[GRASS_NUM_SWAYS][4];      // 0x230  how far the blades' tips lean, in turn
    u8   unk330[0x348 - 0x330];
    GrassParams params;         // 0x348  what the shader object draws the next buffer with
    void* pStreamData;          // 0x370  the hole's grass file; NULL: no grass
    u8   unk374[0x3A4 - 0x374];
    s32  nTexture;              // 0x3A4  which of gGrassTextureNames the blades have
    f32  fUnreadCellSizeX;      // 0x3A8
    f32  fUnreadCellSizeZ;      // 0x3AC
    f32  fTopCameraHeight;      // 0x3B0  the top camera's y
    f32  fBladeTexWidth;        // 0x3B4  yards a repeat of the blades' texture covers
    f32  fBladeHeight;          // 0x3B8  yards
    f32  fColorLevel;           // 0x3BC  } what vUnreadColor and vUnreadLookColor are made from, 0..255
    f32  fLookColorLevel;       // 0x3C0  }
    f32  fFadeLength;           // 0x3C4  yards over which the grass fades out
    f32  fFadeStart;            // 0x3C8  how far from the camera that starts, in fade lengths
    s32  bDebugTopTexture;      // 0x3CC  show the top texture on the screen; always 0
    f32  fUnreadDrawSetting;    // 0x3D0
    f32  fRowOffsetRange;       // 0x3D4  new row offsets go from 0 to this; they are made when it changes
    f32  fLastRowOffsetRange;   // 0x3D8  the range at the update before
    s32  bUpdateOn;             // 0x3DC  }
    s32  bDrawOn;               // 0x3E0  } always 1
    s32  bTopTextureOn;         // 0x3E4  }
    f32  fDrawRadius;           // 0x3E8  yards from the center to place cells, rounded up to cells
    f32  fCenterAhead;          // 0x3EC  yards from the camera to that center; always 0
    s32  nUnread3;              // 0x3F0  1
    u8   unk3F4[0x3F8 - 0x3F4];
    f32  fLookYFraction;        // 0x3F8  0..1: where the y of the camera's view direction is between
    f32  fLookYMax;             // 0x3FC  } these two
    f32  fLookYMin;             // 0x400  }
    s32  nUnreadPlaced;         // 0x404  } the buffers placed with nPlacedKind 1, and with another
    s32  nUnreadPlacedOther;    // 0x408  }
    f32  fSwayAngle;            // 0x40C  the direction the grass sways in, in radians from x
    f32  fSwayStepScale;        // 0x410
    f32  fSwayPhase;            // 0x414  0 to 2 pi
    f32  fSwaySpeed;            // 0x418  radians in a 60th of a second
    f32  fSwayAmplitude;        // 0x41C  yards
} GrassManager;
LAYOUT_ASSERT(GrassManager, 0x420);

extern GrassManager* gpGrassMgr;
extern s32 gbGrassFrameSkipped;
extern void* gpGrassTopTexPixels;

void SD_vSetGrassParamsOnce(f32* pUnused0, f32* pUnused1, f32 (*a2)[4], f32* p8, f32 (*b2)[4],
                            f32 (*a16)[4], f32 fA, f32 fB);
// GoShaderObject_Grass_Gc.c: SD_TYPE_GRASS's hooks.
void SD_vShaderObject_Grass_Type_Init(void);
void SD_vShaderObject_Grass_Type_Close(void);
void SD_vShaderObject_Grass_Type_SetParameters(void* pParams);
void SD_vShaderObject_Grass_Static_Init(SD_SShaderObject_Static* pObject, GrassBufferDesc* pDesc);
void SD_vShaderObject_Grass_Static_Close(SD_SShaderObject_Static* pObject);
void SD_vShaderObject_Grass_Static_Render(SD_SShaderObject_Static* pObject);

// What GoGrass.c hands over each time the grass is drawn (SD_vSetGrassParamsOnce).
extern f32 SD_gavGrassSway[GRASS_NUM_SWAYS][4];
extern f32 SD_gafGrassSwayStep[4];
extern f32 SD_gafGrassRowOffset[GRASS_NUM_ROW_OFFSETS];
extern f32 SD_gafGrassFade[2][4];
extern f32 SD_gafGrassTexGen[2][4];

// GoGrass.c
void Grass_DeInitForHole(void);
void Grass_CreateTopTexture(void);
void Grass_DestroyTopTexture(void);
void Grass_RegisterStreamClients(void);
void Grass_UnRegisterStreamClients(void);
void Grass_InitModule(void);
void Grass_CloseModule(void);
void Grass_UpdateView(void);
void Grass_Draw(void);
u8   Grass_IsLoaded(void);

#endif
