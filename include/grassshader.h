// grassshader.h: the grass shader object (GoShaderObject_Grass_Gc.c) and the grass manager (GoGrass.c).

#ifndef GRASSSHADER_H
#define GRASSSHADER_H

#include "engine.h"
#include "camera.h"
#include "unsorted/cull.h"
#include "dynobj.h"
#include "gx.h"

// The width and height of the texture the grass is drawn into from above (Grass_RenderTopTexture).
#define GRASS_TOP_TEXTURE_SIZE 256

// The grass is laid out in square cells. A cell's grass is two sets of rows, one along x and one along z,
// each stored as two runs of vertices: the rows in order, and in reverse.
#define GRASS_CELL_SIZE       2.5f
#define GRASS_NUM_SETS        2
#define GRASS_NUM_RUNS        2
#define GRASS_NUM_ROWS        10
#define GRASS_MAX_ROW_EDGES   128   // the edges of the ground's triangles that a row can cross (not checked)
#define GRASS_NUM_ROW_OFFSETS 8     // the texture offsets that the rows take in turn
#define GRASS_NUM_SWAYS       16    // the sway offsets that the vertices take in turn; a power of 2

// One word of a grass vertex, which is four: x, y and z, then the info (GRASSVERT_INFO).
typedef union GrassWord {
    f32 f;
    struct {
        s8 nRowOffset;          // 0x0  which of the GRASS_NUM_ROW_OFFSETS its row uses
        s8 nUnread;             // 0x1  always 1
        s8 nStripVerts;         // 0x2  on a strip's first vertex: how many it has; one alone is not drawn
        s8 bStripStart;         // 0x3  starts a strip (not set on a row's first vertex)
    } info;
} GrassWord;

#define GRASSVERT_INFO      3
#define GRASSVERT_NUM_WORDS 4
#define GRASSVERT_SIZE      16      // in bytes

// One row's vertices.
typedef struct Grass_SRowInPacketInfo {
    GrassWord* pStart;          // 0x0
    u32        nVerts;          // 0x4
} Grass_SRowInPacketInfo;

// Which cell to draw and how (SD_vShaderObject_Grass_Type_SetParameters).
typedef struct SD_SShaderTypeParameters_Grass {
    u32 uUnreadDrawParam;       // 0x00
    f32 aOriginAndTexWidth[3];  // 0x04  the cell's x and z, then the width of one repeat of the blade texture
    f32 aSetAlphas[GRASS_NUM_SETS]; // 0x10  each set's opacity
    s32 aSetRuns[GRASS_NUM_SETS];   // 0x18  which of its two runs each set draws
    f32 fBladeHeight;           // 0x20  how far the upper vertices are raised
    s32 nSet;                   // 0x24  the set to draw
} SD_SShaderTypeParameters_Grass;

// A grass object's vertices, by set and run.
typedef struct SD_SShaderObjectData_Grass_StaticRenderData {
    GrassWord* apVerts[GRASS_NUM_SETS][GRASS_NUM_RUNS];  // 0x00
    s32        anVerts[GRASS_NUM_SETS][GRASS_NUM_RUNS];  // 0x10
} SD_SShaderObjectData_Grass_StaticRenderData;

// The grass type's data: mostly what it needs while it makes a cell's grass.
typedef struct SD_SShaderTypeData_Grass_Static {
    u16        aRowEdges[2][GRASS_MAX_ROW_EDGES]; // 0x000  the edges crossed by the row being made and by the
                                //        one before it, each as its first vertex; the two swap each row
    u8         aRowSteps[2][GRASS_MAX_ROW_EDGES]; // 0x200  each edge's end: 0 for the next vertex, 1 for the
                                //        one after that
    Grass_SRowInPacketInfo aRows[GRASS_NUM_ROWS];  // 0x300
    GrassWord* pBase;           // 0x350  the start of the packet being built
    GrassWord* pCur;            // 0x354  the next free vertex
    GrassWord* pEnd;            // 0x358  the end of the buffer (never read)
    GrassWord* pUnreadRowStart; // 0x35C
    GrassWord* pStrip;          // 0x360  the first vertex of the current strip
    u32        unk364;
    MemPoolPtr pPool;           // 0x368  the objects' render data
    SD_SShaderTypeParameters_Grass* pParams;  // 0x36C
    f32        fUnreadBladeHeight; // 0x370
    s8         nRowOffset;      // 0x374  for the current row's vertices: its number % GRASS_NUM_ROW_OFFSETS
    u8         unk375[3];
} SD_SShaderTypeData_Grass_Static;
LAYOUT_ASSERT(SD_SShaderTypeData_Grass_Static, 0x378);

extern SD_SShaderTypeData_Grass_Static gSDGrassTypeData;
extern SD_SShaderTypeData_Grass_Static* gpSDGrassTypeData;

// The data after the last node of a grass network (Grass_LoadNetworkData).
typedef struct GrassChunkData {
    s32 nTexture;               // 0x0    row of gGrassTextureNames
    f32 fBladeHeight;           // 0x4
} GrassChunkData;

// The grass file ('gras' stream object, Grass_LoadStreamFile): a word giving the size of the part after its
// 16-byte header, then this header, nCells halfwords, a word count and 16 bytes on, the records.
typedef struct GrassFileHeader {
    s32 nCells;                 // 0x0  the grid's cells, a halfword each
    u16 uVersion;               // 0x4  100: nGridMinX/nGridMinZ/nGridWidth are given
    s16 nGridMinX;              // 0x6
    s16 nGridMinZ;              // 0x8
    s16 nGridWidth;             // 0xA  cells along x
    u8  unkC[4];
} GrassFileHeader;

typedef struct GrassTile {
    s32 nVerts;                 // 0x0  its buffer needs (nVerts * 32 + 0x580) / 16 vertices (Grass_PlaceCell)
    f32 fMinHeight;             // 0x4  } the cell's bounding sphere spans fMinHeight to fMaxHeight +
    f32 fMaxHeight;             // 0x8  } the blade height (Grass_BuildVisibleList)
    u8  unkC[0x10 - 0xC];
    u32 aSetData[GRASS_NUM_SETS]; // 0x10  per set of rows: offsets from the file's start (after its first
                                //       16 bytes), made into addresses on load
} GrassTile;

// One of GoGrass.c's 16 buffers (0x4C bytes): the array at GrassManager.pBuffers, which Grass_AllocBuffers
// makes and puts in the apFreeBuffers slots; apReleaseQueue and apVisibleBuffers hold pointers into it too.
typedef struct GrassBuffer {
    f32   fX;                   // 0x00  } the x, z it was placed at (Grass_PlaceCell); handed on by
    f32   fZ;                   // 0x04  } Grass_DrawBuffers
    f32   fDistanceSquared;     // 0x08  its squared distance from the camera (Grass_PlaceCell's fourth
                                //       argument)
    s32   nPlacedKind;          // 0x0C  always 1 (Grass_PlaceCell)
    u8    bPlaced;              // 0x10  in this frame's list; one left at 0 is queued for release
    u8    unk11[0x14 - 0x11];
    SD_SShaderObject_Static object; // 0x14  its shader object (SD_TYPE_GRASS): ObjPart_Init sets it up,
                                //       ObjPart_Shutdown closes it when the buffer is put back
    void* pVerts;               // 0x40  nVerts 16-byte vertices (Grass_AllocBuffers); freed with the buffers
    s32   nVerts;               // 0x44  its vertex count: Grass_TakeFreeBuffer picks the smallest big enough
    struct GrassTile* pTile;    // 0x48  the file record it was built from
} GrassBuffer;

// What Grass_PlaceCell hands to a buffer's render object when it builds it.
typedef struct SD_SInitShaderObjectData_Grass {
    struct GrassTile* pTile;    // 0x00
    void*             pVerts;   // 0x04  GrassBuffer.pVerts
    s32               nVerts;   // 0x08  GrassBuffer.nVerts
    f32               fX;       // 0x0C
    f32               fZ;       // 0x10
    f32               fBladeHeight; // 0x14  GrassManager.fBladeHeight
} SD_SInitShaderObjectData_Grass;
LAYOUT_ASSERT(GrassBuffer, 0x4C);

// GoGrass.c's state (*gpGrassMgr).
typedef struct GrassManager {
    TX_STextureGroupTexture* pTex; // 0x00  } the grass texture named by nTexture (akgras1..4), found by
    TX_STextureGroup* pBank;       // 0x04  } GrassRender_vBuildAndUploadOneTimeData
    s16*         pCellTiles;    // 0x08   per cell of the grid (nGridWidth x nGridLength): its row of pTiles,
                                //        -1 for no grass
    struct GrassTile* pTiles;   // 0x0C   the grass file's records
    s32          nTiles;        // 0x10
    s16          nGridMinX;     // 0x14  from a version-100 file's header, else -500
    s16          nGridMinZ;     // 0x16  from a version-100 file's header, else -500
    s16          nGridWidth;    // 0x18  from a version-100 file's header, else 400
    s16          nGridLength;   // 0x1A   the header's nCells / nGridWidth
    s32          nNetworks;     // 0x1C  the chunks added (Grass_LoadNetworkData); cleared when the grass is
                                //       freed
    struct GrassChunkData* apNetworkData[10]; // 0x20  each chunk's data, byte-swapped in place
    struct TNetwork*       apNetworks[10]; // 0x48  the grass networks
    struct RC_SRenderCtx* pCamera;  // 0x70  the grass's render camera, made from the three below
                                //       (Grass_CreateTopCamera)
    CA_SCamera*  pLens;         // 0x74  a flat lens, 20 x 20
    FB_SFrameBuffer* pFrameBuf; // 0x78  256 x 256
    VM_SViewport* pRect;        // 0x7C  its viewport
    GxTexture    unreadTexture; // 0x80  a 256 x 256 texture Grass_InitModule sets up; nothing draws with it
    f32          fMinX;         // 0xB0  } the placed buffers' bounds (Grass_PlaceCell); the lens looks
    f32          fMaxX;         // 0xB4  } down on the corner fMinX, fMinZ (Grass_AimTopCamera)
    f32          fMinZ;         // 0xB8  }
    f32          fMaxZ;         // 0xBC  }
    s32          nUnread1;      // 0xC0  10 at start
    u8           unkC4[0xD8 - 0xC4];
    GrassBuffer** apReleaseQueue; // 0xD8   a stack of buffers (Grass_QueueRelease pushes, Grass_ReleaseQueued
                                  //        empties)
    GrassBuffer** apFreeBuffers; // 0xDC   16 free buffers (Grass_AddFreeBuffer puts one back,
                                 //        Grass_TakeFreeBuffer takes the best fit)
    s32          nBuffers;      // 0xE0  the records at pBuffers
    u32          nReleaseQueued; // 0xE4  apReleaseQueue's depth
    u32          nFreeBuffers;  // 0xE8   apFreeBuffers' used slots
    GrassBuffer* pBuffers;      // 0xEC  the nBuffers buffers
    GrassBuffer** apVisibleBuffers[2]; // 0xF0   the placed buffers: this frame's list and the last one's
    s32          aNumVisibleBuffers[2]; // 0xF8  their lengths
    s32          nCurrentList;  // 0x100  which of the two is being drawn
    s32          nUnread2;      // 0x104  0 at start
    // 0x108..0x230: the parameters GrassRender_vBuildAndUploadOneTimeData hands to
    // SD_vSetGrassParamsOnce.
    f32          aTopTexGen[2][4]; // 0x108  from the grass lens: 1 + (its position - half its view) / its
                                   //        view, then -1 / its view
    u8           unk128[0x148 - 0x128];
    f32          aFade[2][4];   // 0x148  0, 0, 0, 1 + fFadeStart, then 1, 1, 1, -1 / fFadeLength
    f32          aRowOffsets[GRASS_NUM_ROW_OFFSETS]; // 0x168  added to the blade texture's s, by row; made
                                 //        at random (Grass_UpdateView)
    u8           unk188[0x208 - 0x188];
    f32          vUnreadColor[4]; // 0x208  fColorLevel / 255 three times, then 0.5
    f32          vUnreadLookColor[4]; // 0x218  fLookColorLevel * fLookYFraction / 255 three times, then 0.5
    f32          fSwayStepX;    // 0x228  16 * fSwayStepScale * cos(fSwayAngle) (Grass_UpdateView)
    f32          fSwayStepZ;    // 0x22C  16 * fSwayStepScale * sin(fSwayAngle)
    f32          aSwayOffsets[GRASS_NUM_SWAYS][4]; // 0x230  offsets along the line at fSwayAngle:
                                      //        fSwayAmplitude times the sine of 16 steps of a turn from
                                      //        fSwayPhase
    u8           unk330[0x348 - 0x330];
    // 0x348..0x370: the block Grass_DrawBuffers hands to SD_SetShaderTypeParameters (SD_TYPE_GRASS) once
    // per buffer and pass.
    f32          fUnreadDrawParam; // 0x348  fUnreadDrawSetting
    f32          fDrawX;        // 0x34C  the buffer's fX
    f32          fDrawZ;        // 0x350  the buffer's fZ
    f32          fDrawTexWidth; // 0x354  fBladeTexWidth
    f32          fDrawSet0Alpha; // 0x358  |z| of the camera's flattened direction
    f32          fDrawSet1Alpha; // 0x35C  |x| of it
    s32          nDrawSet0Run;  // 0x360  0 when its z is below 0, else 1
    s32          nDrawSet1Run;  // 0x364  0 when its x is below 0, else 1
    f32          fDrawBladeHeight; // 0x368  fBladeHeight
    s32          nDrawSet;      // 0x36C  the pass (0 or 1)
    void*        pStreamData;   // 0x370  the 'gras' stream object; NULL while no grass is loaded
                                //        (Grass_IsLoaded)
    u8           unk374[0x3A4 - 0x374];
    s32          nTexture;      // 0x3A4  the last chunk's GrassChunkData.nTexture
    // 0x3A8..0x420: values Grass_InitModule sets at start (given there).
    f32          fUnreadCellSizeX; // 0x3A8  2.5
    f32          fUnreadCellSizeZ; // 0x3AC  2.5
    f32          fTopCameraHeight; // 0x3B0  the height the grass lens looks down from (Grass_AimTopCamera);
                                   //        500
    f32          fBladeTexWidth; // 0x3B4  0.6: what one repeat of the blade texture covers
    f32          fBladeHeight;  // 0x3B8  the last chunk's GrassChunkData.fBladeHeight; 0.13
    f32          fColorLevel;   // 0x3BC  128
    f32          fLookColorLevel; // 0x3C0  128
    f32          fFadeLength;   // 0x3C4  1.5: the grass fades out over this distance
    f32          fFadeStart;    // 0x3C8  2.6: where the fade starts, in fade lengths
    s32          bDebugTopTexture; // 0x3CC  0; set: the top texture is drawn on the screen (Grass_Render)
    f32          fUnreadDrawSetting; // 0x3D0  128
    f32          fRowOffsetRange; // 0x3D4  2.5914: new row offsets are this times a random 0..1
    f32          fLastRowOffsetRange; // 0x3D8  2.5914: new row offsets are made when fRowOffsetRange differs
    s32          bUpdateOn;     // 0x3DC  1 (Grass_UpdateView)
    s32          bDrawOn;       // 0x3E0  1 (Grass_Render)
    s32          bTopTextureOn; // 0x3E4  1: the top texture is rendered (Grass_UpdateView)
    f32          fDrawRadius;   // 0x3E8  4.9: how far around the center cells are placed
    f32          fCenterAhead;  // 0x3EC  0: how far that center is ahead of the camera
    s32          nUnread3;      // 0x3F0  1
    u8           unk3F4[0x3F8 - 0x3F4];
    f32          fLookYFraction; // 0x3F8  where the y of the camera's direction lies from fLookYMin to
                                 //        fLookYMax, 0..1
    f32          fLookYMax;     // 0x3FC  0
    f32          fLookYMin;     // 0x400  -0.36
    s32          nUnreadPlaced; // 0x404  } buffers placed with nPlacedKind 1 / otherwise (Grass_PlaceCell)
    s32          nUnreadPlacedOther; // 0x408  }
    f32          fSwayAngle;    // 0x40C  0.78: the direction the grass sways in
    f32          fSwayStepScale; // 0x410  0.16
    f32          fSwayPhase;    // 0x414  0: goes up by fSwaySpeed, wraps at 2 pi
    f32          fSwaySpeed;    // 0x418  0.025: per 60th of a second
    f32          fSwayAmplitude; // 0x41C  0.025
} GrassManager;

extern GrassManager gGrassMgr;
extern GrassManager* gpGrassMgr;
extern s32 gbGrassFrameSkipped; // cleared when the grass is freed (Grass_DeInitForHole)
extern void* gpGrassTopTexBuf;  // the grass's 256x256 texture buffer (Grass_CreateTopTexture)
extern GXTexObj gGrassTopTexObj; // its texture

// The mesh Grass_BuildVisibleList culls each grass cell with: its bounding sphere is set to the cell's before
// the test. A full UObjMesh (0x2C bytes), so it is not small data.
extern UObjMesh     gGrassCellMesh;
extern UObjMeshInfo gGrassCellMeshInfo;

// GoShaderObject_Grass_Gc.c: SD_TYPE_GRASS's hooks, then the parameters every cell shares
void SD_vShaderObject_Grass_Type_Init(void);
void SD_vShaderObject_Grass_Type_Close(void);
void SD_vShaderObject_Grass_Type_SetParameters(void* pParams);
void SD_vShaderObject_Grass_Static_Init(SD_SShaderObject_Static* pObject,
                                        SD_SInitShaderObjectData_Grass* pDesc);
void SD_vShaderObject_Grass_Static_Close(SD_SShaderObject_Static* pObject);
void SD_vShaderObject_Grass_Static_Render(SD_SShaderObject_Static* pObject);

void SD_vSetGrassParamsOnce(f32* pUnreadColor, f32* pUnreadLookColor, f32 (*aTopTexGen)[4], f32* aRowOffsets,
                            f32 (*aFade)[4], f32 (*aSwayOffsets)[4], f32 fSwayStepX, f32 fSwayStepZ);
extern f32 gSDGrassSwayOffsets[GRASS_NUM_SWAYS][4];
extern f32 gSDGrassUnreadSwayStep[4];
extern f32 gSDGrassRowOffsets[GRASS_NUM_ROW_OFFSETS];
extern f32 gSDGrassFade[2][4];
extern f32 gSDGrassTopTexGen[2][4];

// GoGrass.c
void Grass_DeInitForHole(void);
void Grass_CreateTopTexture(void);
void Grass_FreeTopTexture(void);
void Grass_RegisterStreamClients(void);
void Grass_UnRegisterStreamClients(void);
void Grass_InitModule(void);
void Grass_CloseModule(void);
void Grass_UpdateView(void);
void Grass_Render(void);
u8   Grass_IsLoaded(void);

#endif
