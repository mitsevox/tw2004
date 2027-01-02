// glows.h: the glows, soft rings and stars of light: the glow list (ColGlow.c) and the shader type that
// draws it (GoShaderObject_Glows_Gc.c), the balls' glows, the SFX glows and the sun flare.

#ifndef GLOWS_H
#define GLOWS_H

#include "engine.h"

// The glows' shapes (TGlowDef.glowType), rows of gGlowStrips: a ring of so many sides, or a star of
// so many two-pointed diamonds crossed at its center.
typedef enum TGlowShapeE {
    GLOW_RING_10 = 0,
    GLOW_RING_16 = 1,
    GLOW_RING_24 = 2,
    GLOW_RING_32 = 3,
    GLOW_STAR_1 = 4,
    GLOW_STAR_2 = 5,
    GLOW_STAR_3 = 6,
    GLOW_STAR_4 = 7,
    GLOW_RING_3 = 8,
    GLOW_RING_4 = 9,
    GLOW_RING_5 = 10,
    GLOW_RING_6 = 11,
    GLOW_RING_8 = 12,
    GLOW_NUM_SHAPES = 13
} TGlowShapeE;

#define GLOW_NOT_DRAWN 0x80     // TGlowDef.glowType: the glow is skipped; nothing sets it

// A shape's display list: _StartGlowStrip starts one, _EndGlowStrip ends it.
typedef struct GlowStripT {
    s32   nSize;                // 0x0  in bytes
    void* pList;                // 0x4
} GlowStripT;

typedef struct GlowStripListT {
    GlowStripT aStrips[GLOW_NUM_SHAPES];    // 0x00
    s32  nCount;                // 0x68  how many of aStrips are built
    u8   unk6C[4];
} GlowStripListT;
LAYOUT_ASSERT(GlowStripListT, 0x70);

// A queued glow: a ring from radius0, in color rgba0, to radius1 in rgba1 (the colors have alpha in
// the top byte, then blue, green and red).
typedef struct TGlowDefS {
    f32  center[4];             // 0x00  the fourth is copied but not used
    u32  rgba0;                 // 0x10
    u32  rgba1;                 // 0x14
    f32  radius0;               // 0x18
    f32  radius1;               // 0x1C
    f32  roll;                  // 0x20  radians it is turned about its center
    u8   noZtest;               // 0x24  1: drawn over everything
    u8   glowType;              // 0x25  its shape (TGlowShapeE)
    u8   nUnreadZSorting;       // 0x26
    u8   unk27[0x30 - 0x27];
} TGlowDef;
LAYOUT_ASSERT(TGlowDef, 0x30);

// The glows queued for drawing (gpCurrentGlowList): ColGlow_AddGlowToCurrentListWithSortingInfo
// adds one, ColGlow_RenderAllGlowInCurrentList draws them all.
#define GLOW_MAX_QUEUED 160     // glows added past it are dropped

typedef struct TGlowRenderList {
    TGlowDef aGlows[GLOW_MAX_QUEUED];   // 0x0000
    s32  nCount;                // 0x1E00
    u8   unk1E04[0x1E10 - 0x1E04];
} TGlowRenderList;
LAYOUT_ASSERT(TGlowRenderList, 0x1E10);

#define GLOW_NUM_LISTS 1

// The glow lists, and the one glows are queued on and drawn from: NULL from ColGlow_InitModule
// until GLW_vInitModule picks list 0 (ColGlow_SetCurrentList).
extern TGlowRenderList gGlowLists[GLOW_NUM_LISTS];
extern TGlowRenderList* gpCurrentGlowList;

// What ColGlow.c hands the glow shader object: one pass over the list.
typedef struct GlowDrawDesc {
    TGlowRenderList* pList;     // 0x0
    s32  bZTest;                // 0x4  1: the pass draws the depth-tested glows, 0: those over everything
    f32  (*pMtx)[4];            // 0x8  the lens's world-to-camera matrix
} GlowDrawDesc;

// The glow shader object as its type's hooks see it.
typedef struct GlowObject {
    s32  nType;                 // 0x0  SD_TYPE_GLOWS
    GlowDrawDesc desc;          // 0x4
} GlowObject;

// The sun flare (SunFlr.c, and SunFlr_Gc.c for the GameCube's part). Each frame a small window of
// the depth buffer around the sun is copied to memory; a later frame counts the copied pixels
// nothing is drawn on in front of the sun.

// The window read around the sun, in pixels.
#define SUNFLARE_WINDOW_WIDTH  8
#define SUNFLARE_WINDOW_HEIGHT 6

// A copy of the depth buffer: a square Z24X8 texture a little larger than the window, as copies
// start on a multiple of four pixels. A view has four, used in turn, one a frame.
#define SUNFLARE_ZCOPY_SIZE  12
#define SUNFLARE_ZCOPY_BYTES (SUNFLARE_ZCOPY_SIZE * SUNFLARE_ZCOPY_SIZE * 4)
#define SUNFLARE_NUM_ZCOPIES 4

// One depth copy, and which of its pixels lie in the window.
typedef struct SunFlareZCopy {
    s32  nReadX;                // 0x00  } the first pixel of the copy to read
    s32  nReadY;                // 0x04  }
    s32  nWindowX;              // 0x08  } where that pixel is in the window: not 0 when the view's
    s32  nWindowY;              // 0x0C  } left or top edge cuts the window
    s32  nWidth;                // 0x10  } how many columns and rows to read; 0 or less when the
    s32  nHeight;               // 0x14  } window is outside the view
    u32  uSunZ;                 // 0x18  the sun's own depth, 24 bits
    u8*  pImage;                // 0x1C  its part of SF_SSunFlareViewportInfo.pBuffer
} SunFlareZCopy;
LAYOUT_ASSERT(SunFlareZCopy, 0x20);

// A 4 x 4 pixel tile of a Z24X8 texture: each pixel's depth, high byte first, is in aHigh[y][x][1]
// and aMidLow[y][x].
typedef struct SunFlareZTile {
    u8   aHigh[4][4][2];        // 0x00
    u8   aMidLow[4][4][2];      // 0x20
} SunFlareZTile;
LAYOUT_ASSERT(SunFlareZTile, 0x40);

// A view's part of the sun flare.
typedef struct SF_SSunFlareViewportInfo {
    u8*  pBuffer;               // 0x00  the depth copies' images, one after the other
    u8   unk4[0xC - 0x4];
    s32  nZCopyBytes;           // 0x0C  SUNFLARE_ZCOPY_BYTES
    SunFlareZCopy aZCopies[SUNFLARE_NUM_ZCOPIES];     // 0x10
    f32  aUnreadZBufferCoverages[2]; // 0x90  how much of the sun is visible (0 to 1), written in turn,
                                //       one a frame
    f32  fSunX;                 // 0x98  } the sun on the view's screen: 0..1 across and down, and
    f32  fSunY;                 // 0x9C  } its depth (RC_vComputeRenderCtxWorldToPrimitiveCoordinate)
    f32  fSunZ;                 // 0xA0  }
    u8   bUnreadSunInFront;     // 0xA4  the sun is in front of the camera
    u8   bUnread;               // 0xA5  1 at set-up
    u8   unkA6[0xA8 - 0xA6];
} SF_SSunFlareViewportInfo;
LAYOUT_ASSERT(SF_SSunFlareViewportInfo, 0xA8);

// How much each pixel of the window counts.
extern f32 gSunFlareCoverageWeights[SUNFLARE_WINDOW_HEIGHT][SUNFLARE_WINDOW_WIDTH];

// A disc, ring or star of the sun flare. Nothing draws the flare here: only fOuterRadius is read,
// the other fields are named from the tables' values.
typedef struct SF_SSunFlareDesc {
    f32  vOuterColor[4];        // 0x00  } red, green, blue and alpha (0..1) at the two radii
    f32  vInnerColor[4];        // 0x10  }
    f32  fPosition;             // 0x20  along the flare's line: -1 on everything centered on the sun
    f32  fOuterRadius;          // 0x24
    f32  fInnerRadius;          // 0x28  0: a full disc
    f32  fRoll;                 // 0x2C  radians; the stars are each turned differently
    f32  fUnread;               // 0x30  2 on the stars, else 0
    u8   nUnread;               // 0x34  0 on the rings round the sun, else 1
    u8   nGlowType;             // 0x35  a shape as ColGlow_AddGlowToCurrentListWithSortingInfo takes
    u8   unk36[0x40 - 0x36];
} SF_SSunFlareDesc;
LAYOUT_ASSERT(SF_SSunFlareDesc, 0x40);

// The flare's parts, a list of each kind per flare type: the sun itself, the glow and star round
// it, and the rings and discs of the lens flare.
#define SUNFLARE_NUM_LISTS 3

typedef struct SF_SSunFlareListForSun {
    SF_SSunFlareDesc aDescs[2];  // 0x00
    s32  nNumDescs;             // 0x80
    u8   unk84[0x90 - 0x84];
} SF_SSunFlareListForSun;
LAYOUT_ASSERT(SF_SSunFlareListForSun, 0x90);

typedef struct SF_SSunFlareListForGlows {
    SF_SSunFlareDesc aDescs[6];  // 0x000
    s32  nNumDescs;             // 0x180
    u8   unk184[0x190 - 0x184];
} SF_SSunFlareListForGlows;
LAYOUT_ASSERT(SF_SSunFlareListForGlows, 0x190);

typedef struct SF_SSunFlareListForFlares {
    SF_SSunFlareDesc aDescs[45]; // 0x000
    s32  nNumDescs;             // 0xB40
    u8   unkB44[0xB50 - 0xB44];
} SF_SSunFlareListForFlares;
LAYOUT_ASSERT(SF_SSunFlareListForFlares, 0xB50);

extern SF_SSunFlareListForSun gSunFlareSunLists[SUNFLARE_NUM_LISTS];
extern SF_SSunFlareListForGlows gSunFlareGlowLists[SUNFLARE_NUM_LISTS];
extern SF_SSunFlareListForFlares gSunFlareFlareLists[SUNFLARE_NUM_LISTS];

// The saturation polygon's size (SF_vBuildSaturationPolys): steps along each side of the screen,
// and the vertices there is room for.
#define SUNFLARE_SIDE_STEPS           10
#define SUNFLARE_MAX_SATURATION_VERTS 200

// The sun flare's state (gSunFlareMgr).
typedef struct SF_SSunFlareMgr {
    f32  fCoverageScale;        // 0x0000  1 over the sum of gSunFlareCoverageWeights
    f32  vSunPosition[4];       // 0x0004  in the world
    f32  vUnreadSunColor[4];    // 0x0014  red, green, blue (0..1)
    f32  aSaturationVerts[SUNFLARE_MAX_SATURATION_VERTS][4];   // 0x0024  0..1 screen coordinates
    f32  aSaturationColors[SUNFLARE_MAX_SATURATION_VERTS][4];  // 0x0CA4  all 0
    SF_SSunFlareListForSun* pSunLists;          // 0x1924
    SF_SSunFlareListForGlows* pUnreadGlowLists; // 0x1928
    SF_SSunFlareListForFlares* pUnreadFlareLists; // 0x192C
    s32  nUnreadFlareType;      // 0x1930  0 to 3
    f32  fUnread1;              // 0x1934  0 at set-up
    f32  fUnread2;              // 0x1938  1 at set-up
    f32  aMaxSunRadii[SUNFLARE_NUM_LISTS];  // 0x193C  the largest fOuterRadius of each sun list
    s32  nUnreadNumSaturationVerts; // 0x1948  the vertices in use, the unfilled [0] included
    s32  nNumViewports;         // 0x194C  how many of viewportInfo are in use
    SF_SSunFlareViewportInfo viewportInfo[4];  // 0x1950
    u8   bEnabled;              // 0x1BF0  0: no depth copies are made or read; set-up sets it, and nothing
                                //         clears it
} SF_SSunFlareMgr;
LAYOUT_ASSERT(SF_SSunFlareMgr, 0x1BF4);

extern SF_SSunFlareMgr  gSunFlareMgr;
extern SF_SSunFlareMgr* gpSunFlareMgr;

// BallGlow.c: the glows round each view's ball in speed golf. Each grows from fStartSize to fMaxSize,
// fading out past fFadeSize, and is drawn larger the further away the camera is.
#define BALLGLOW_NUM_VIEWS 2
#define BALLGLOW_NUM_GLOWS 2    // glows at each view's ball

typedef struct BallGlow {
    f32  vPos[3];               // 0x00  the ball's position
    f32  fScale;                // 0x0C  fDistanceScale times the camera's distance to the ball
} BallGlow;

typedef struct BG_sBallGlowMgr {
    f32  vColor[BALLGLOW_NUM_VIEWS][4];     // 0x00  blue, green, red (0..1); [3] is set but not read
    f32  aSizes[BALLGLOW_NUM_VIEWS][BALLGLOW_NUM_GLOWS];        // 0x20
    u8   unk30[0x38 - 0x30];
    BallGlow aGlows[BALLGLOW_NUM_VIEWS][BALLGLOW_NUM_GLOWS];    // 0x38
    u8   aColors[BALLGLOW_NUM_VIEWS][BALLGLOW_NUM_GLOWS][4];    // 0x78  vColor as bytes, and the alpha
    f32  fUnread1;              // 0x88  } 0.1, 0.2 and 0.1 from BallGlow_Init
    f32  fUnread2;              // 0x8C  }
    f32  fUnread3;              // 0x90  }
    f32  fMaxSize;              // 0x94
    f32  fFadeSize;             // 0x98
    f32  fGrowth;               // 0x9C  added to a glow's size at each BallGlow_Update
    f32  fStartSize;            // 0xA0
    f32  fDistanceScale;        // 0xA4
} BG_sBallGlowMgr;
LAYOUT_ASSERT(BG_sBallGlowMgr, 0xA8);

extern BG_sBallGlowMgr  gBallGlowMgr;
extern BG_sBallGlowMgr* gpBallGlowMgr;

void BallGlow_Init(void);
void BallGlow_Shutdown_Empty(void);
void BallGlow_Update(int nPlayer);
void BallGlow_Draw(int nPlayer);

// SunFlr.c: the sun flare's set-up, shut-down and per-view update.
void SF_vInitModule(s32 iNumberOfViewports_p);
void SF_vCloseModule(void);
void SF_vDownloadZBufferData(void);
void SF_vUpdateSunFlare(s32 iViewportID);

// Queues a glow on the current list; does nothing when the list is full. The glow is a ring from
// radius0, in color rgba0 (alpha in the top byte, then blue, green, red), to radius1 in rgba1,
// turned by roll radians about its center. glowType picks its shape (TGlowShapeE); noZtest draws
// it over everything; boZSorting is stored but never read.
void ColGlow_AddGlowToCurrentListWithSortingInfo(f32* center, u32 rgba0, u32 rgba1, f32 radius0, f32 radius1,
                                                 u32 glowType, f32 roll, u8 noZtest, u8 boZSorting);

// GoTerrain.c: the sun of the course being played.
void SF_vSetFlareType(s32 eFlareType_p);
void SF_vSetSunPosition(f32* xSunPosition_p);
void SF_vSetSunColor(f32* xSunColor_p);

// SunFlr_Gc.c: the sun flare's GameCube part, for SunFlr.c.
void SF_vPlatformInit(void);
void SF_vPlatformClose(void);
void SF_vPlatformVPInit(s32 iViewport_p, SF_SSunFlareViewportInfo* pViewportInfo);
void SF_vPlatformVPClose(s32 iViewport_p, SF_SSunFlareViewportInfo* pViewportInfo);
void SF_vCopyZBufferZone(s32 iViewport_p);
void SF_vStoreZBufferZone(s32 iViewport_p);
f32  SF_fComputeZBufferCoverage(s32 iViewport_p, SF_SSunFlareViewportInfo* spSunFlareViewportInfo);

// GoShaderObject_Glows_Gc.c: SD_TYPE_GLOWS's hooks.
void GlowsRenderData_InitModule(void);
void GlowsRenderData_CloseModule(void);
void SD_vShaderObject_Glows_Dynamic_Init(GlowObject* pObj, const void* pDesc);
void SD_vShaderObject_Glows_Dynamic_Close(GlowObject* pObj);
void SD_vShaderObject_Glows_Dynamic_Render(GlowObject* pObj);
void SD_vShaderObject_Glows_Dynamic_Refresh(GlowObject* pObj, GlowDrawDesc* pDesc);

// ColGlow.c: the current glow list, drawn through a shader object.
void ColGlow_InitModule(void);
void ColGlow_CloseModule(void);
void ColGlow_RenderAllGlowInCurrentList(void);

// SFXGlow.c: a list of glows that change size, fade and are freed once faded out. Nothing in the
// game adds one.

// TSFXGlow.uFlags: which side of the radius the glow fades away on, and whether it has faded out.
#define SFXGLOW_INNER_RING 0x1         // towards fInnerRadius only
#define SFXGLOW_BOTH_RINGS 0x2         // towards fInnerRadius, and as far again outwards
#define SFXGLOW_FADED      0x80000000  // faded out: to be freed

typedef struct SFXGlowAnchor {
    u8   unk0[0x30];
    f32  vPos[4];               // 0x30
} SFXGlowAnchor;

typedef struct TSFXGlowS {
    struct TSFXGlowS* pNext;    // 0x00
    f32  vPos[4];               // 0x04  the center, when there is no pAnchor
    u32  uFlags;                // 0x14  SFXGLOW_*
    f32  fRadius;               // 0x18
    f32  fInnerRadius;          // 0x1C  fRadius + fInnerOffset, at least 0
    f32  fInnerOffset;          // 0x20
    u32  uColor;                // 0x24  the alpha in the top byte follows fAlpha
    f32  fAlpha;                // 0x28  0..1
    f32  fAlphaSpeed;           // 0x2C  } how much fAlpha and fRadius change a second
    f32  fRadiusSpeed;          // 0x30  }
    SFXGlowAnchor* pAnchor;     // 0x34  what the glow is centered on, or NULL
} TSFXGlow;
LAYOUT_ASSERT(TSFXGlow, 0x38);

extern TSFXGlow* gpSFXGlowList;

void SFXGlow_UpdateAll(f32 fTime);
void SFXGlow_DrawAll(void);
void SFXGlow_Init(void);
void SFXGlow_Shutdown(void);

// GlowMgr.c: the glows' module hooks for gomainloop.c.
void GLW_vInitModule(int iNumberOfViewports);
void GLW_vCloseModule(void);
void GLW_vUpdateGlows(int iViewportID);
void GLW_vRenderGlows(int iViewportID);
void ColGlow_ResetCurrentList(void);    // empties the current glow list

#endif
