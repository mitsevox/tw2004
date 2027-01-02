// ball.h: the ball and the ground it lies on. The PhysicsBall_t struct and Physics.c's physics, the surface
// types, the current hole's terrain data (its pins and tees) and the terrain queries
// (GoTerrainCollision.c) that other files call. Players are in golfer.h, which includes this file.

#ifndef BALL_H
#define BALL_H

#include "game_types.h"
#include "platform.h"
#include "fog.h"       // FG_NUM_DIRECTIONS
#include "terrain.h"   // the terrain manager (gTerRenderer)
#include "materialtypes.h"   // TGD_MaterialInfo

// A point on the course: x, y (up), z. For a hole's pins and tees w is 1 once the position is loaded, 0
// before.
typedef struct PinPos {
    f32  x, y, z, w;
} PinPos;

// One strip of triangles (8 bytes): triangle k of the strip is vertices k, k+1 and k+2 from its
// first vertex.
typedef struct TGD_PolygonReference {
    u16  nVertex;               // 0x0  first vertex, low 16 bits
    u16  nObject;               // 0x2  the course object (row of pObjects) the strip is part of; 0: ground
    u8   uFlags;                // 0x4  POLYREF_*; 0 for ground that is there whatever the pin position
    u8   nTris;                 // 0x5  its triangles
    u8   nSurface;              // 0x6  row of gSurfaceTypes
    u8   nVertexHi;             // 0x7  first vertex, high bits
} TGD_PolygonReference;
LAYOUT_ASSERT(TGD_PolygonReference, 0x8);

// TGD_PolygonReference.uFlags: a strip with any bit set is part of a cup's ground, there only for
// the pin positions it names.
#define POLYREF_PIN_POSITIONS       0x0F   // bit n: there when the hole's pin is at position n
#define POLYREF_NOT_IN_SPLIT_SCREEN 0x10   // and not while the screen is split

#define TER_FIRST_VERTEX(pRef) (((pRef)->nVertexHi << 16) + (pRef)->nVertex)

// One cell of the ground grid (0xC bytes).
typedef struct TGD_Cell {
    s16  nMaxHeight;            // 0x0  highest ground in the cell, whole yards
    s16  nMinHeight;            // 0x2  lowest ground in the cell, whole yards
    u32  uRefs;                 // 0x4  its strips: their first row of pPolyRefs << CELL_REFS_FIRST_SHIFT
                                //      | their count (CELL_REFS_COUNT_MASK)
    u16  nObjRefs;              // 0x8  its course objects: how many
    u16  nObjRefOffset;         // 0xA  and their first row of pObjRefs
} TGD_Cell;
LAYOUT_ASSERT(TGD_Cell, 0xC);

#define CELL_REFS_FIRST_SHIFT 12      // TGD_Cell.uRefs: the first strip's row, above the count
#define CELL_REFS_COUNT_MASK  0xFFF   // TGD_Cell.uRefs: how many strips

// A course object (0x24 bytes), such as a tree or a building: its strips in the course data name
// it (TGD_PolygonReference.nObject).
typedef struct TGD_ObjectInstanceInfo {
    f32  vCentre[3];            // 0x00  the centre of a sphere around the object
    f32  fRadius;               // 0x0C  that sphere's radius (Ter_MarkObjectsNearLine)
    f32  vBase[3];              // 0x10  the centre of the object's base
    f32  fBaseRadius;           // 0x1C  the base's radius
    u16  nPatch;                // 0x20  the patch holding its model (Ter_GetObjectListModel)
    u16  nObjList;              // 0x22  its model's object list in that patch
} TGD_ObjectInstanceInfo;
LAYOUT_ASSERT(TGD_ObjectInstanceInfo, 0x24);

// One of a hole's lights as the course data stores it.
typedef struct TGD_LightDesc {
    u8   nType;                 // 0x00  LI_TYPE_* (lighting.h)
    u8   unk1[0x10 - 0x1];
    f32  vColor[4];             // 0x10  red, green, blue (0..1)
    f32  vDirection[4];         // 0x20  toward the light
} TGD_LightDesc;

#define TGD_NUM_LIGHTS 5

// A hole's lights as the course data stores them.
typedef struct TGD_LightingData {
    s32  nLights;               // 0x00
    u8   unk4[0x10 - 0x4];
    TGD_LightDesc aLights[TGD_NUM_LIGHTS];  // 0x10
} TGD_LightingData;

// The optional block at TGD_TerrainInfo.pGlow: what Ter_CourseLoadCallback hands the glows (glows.h)
// when a hole is loaded; without it the glows get 0.8, 0.8, 0.4 / 0, 150, -400 / 1.
typedef struct CourseGlowBlock {
    f32  vSunPosition[3];       // 0x00  to SF_vSetSunPosition; also where shadows are cast from
                                //       (gSession.vSunPos) when the hole's vShadowLightPosition is
                                //       all 0
    u32  nFlareType;            // 0x0C  to SF_vSetFlareType when 0..3, else 1
    f32  vSunColor[4];          // 0x10  to SF_vSetSunColor
} CourseGlowBlock;

// One direction of a hole's fog as the course data stores it.
typedef struct TGD_FogDesc {
    f32  vColor[4];             // 0x00  red, green, blue (0..1); the fourth is replaced by fDistance
    f32  fDistance;             // 0x10
    u8   unk14[0x20 - 0x14];
} TGD_FogDesc;

// A hole's fog as the course data stores it: see fog.h.
typedef struct TGD_FoggingData {
    TGD_FogDesc aDirections[FG_NUM_DIRECTIONS]; // 0x00
    f32  fRotation;             // 0x80  FG_SFogEnvironment.fRotation
} TGD_FoggingData;

// The current hole's terrain data (Ter_GetTGD): the ground as collision data. The ground is
// triangle strips (TGD_PolygonReference) found through a grid of cells (TGD_Cell).
typedef struct TGD_TerrainInfo {
    u32    nGridWidth;          // 0x00  cells across (x)
    u32    nGridLength;         // 0x04  cells along (z)
    f32    fGridOrigin[2];      // 0x08  x, z of the grid's corner
    f32    fGridCellSize[2];    // 0x10  a cell's size along x and z
    u8     unk18[0x20 - 0x18];
    u32    nPolyRefs;           // 0x20  rows of pPolyRefs
    u8     unk24[4];
    f32  (*pVerts)[3];          // 0x28  every strip's vertices
    u8*    pTriFlags;           // 0x2C  per vertex, for the triangle that ends there (TER_TRI_*)
    u8*    pLight;              // 0x30  per vertex: the light on the ground there, 0..255
                                //       (Ter_GetAmbientLight)
    TGD_Cell* pGrid;            // 0x34  nGridWidth x nGridLength cells, row by row
    TGD_FoggingData* pFog;      // 0x38  four optional blocks, NULL when absent. The hole's fog
                                //       (LF_ENV_CHARACTERS to LF_ENV_TERRAIN), read without a NULL test
    struct CourseGlowBlock* pGlow;  // 0x3C  what the glows get (Ter_CourseLoadCallback)
    u8*    pUnread;             // 0x40  made a pointer (Ter_InitTGD), never read
    TGD_FoggingData* pRainFog;  // 0x44  the fog of LF_ENV_TERRAIN when rain starts
    TGD_ObjectInstanceInfo* pObjects;   // 0x48  the course objects
    TGD_PolygonReference* pPolyRefs;   // 0x4C  the strips, listed cell by cell (TGD_Cell.uRefs)
    u16*   pObjRefs;            // 0x50  per cell, the objects in it (indices)
    u8     unk54[0x60 - 0x54];
    f32    vShadowLightPosition[3]; // 0x60  the hole's own gSession.vSunPos; all 0: the sun's
                                    //       position (Ter_CourseLoadCallback)
    f32    fFloor;              // 0x6C  a ball in the air above this with no ground under it is still in play
    PinPos pin[4];              // 0x70  the hole's four pin positions: gpGame->nPinSet[] picks one
    PinPos tee[4];              // 0xB0  the tee of each tee set (gSession.nTeeSet[])
    u8     unkF0[0x100 - 0xF0];
    TGD_LightingData lights;    // 0x100 the hole's lights
} TGD_TerrainInfo;

// TGD_TerrainInfo.pTriFlags, the byte of the triangle that ends at a vertex
#define TER_TRI_KICK_MASK    0x07   // bits 0-2; 0: the height and collision lookups skip the triangle
                                    // (Ter_GetGroundPolyList's strip list does not test them)
#define TER_TRI_GRASS_TO_NEXT   0x02 // } the grass shader stops or starts its grass where a row crosses the
#define TER_TRI_GRASS_TO_SECOND 0x04 // } edge from this vertex to the next one, or to the one after that
#define TER_TRI_DONE         0x08   // set while a walk over the strips has seen the triangle
#define TER_TRI_HIGHEST_SHIFT 4     // bits 4-5: which corner (0..2) is highest
#define TER_TRI_LOWEST_SHIFT  6     // bits 6-7: which corner is lowest
#define TER_TRI_HIGHEST_CORNER(uFlags) (((uFlags) >> TER_TRI_HIGHEST_SHIFT) & 3)
#define TER_TRI_LOWEST_CORNER(uFlags)  (((uFlags) >> TER_TRI_LOWEST_SHIFT) & 3)

// A golf ball in flight or at rest (0xBC bytes): Player.ball and Player.estimatedBall hold one each.
typedef struct PhysicsBall_t {
    f32  location[4];           // 0x00  where the ball is, in yards
    f32  lastLocation[4];       // 0x10  position last step
    f32  linearVelocity[4];     // 0x20  its velocity, in inches a tick (1/60 s)
    f32  angularVelocity[4];    // 0x30  its spin, in radians a tick: the axis, as long as the spin is fast
    f32  initialShotPosition[4]; // 0x40  where the shot started
    f32  speed;                 // 0x50  yards a second; 0 when it is at rest or out of play
    f32  altitude;              // 0x54  height above the ground in the air, 0 while it rolls
                                //       (Physics_GetBallAltitude)
    f32  sideSpinOverride;      // 0x58  the spin the player put in for the first bounce, -15..15: to the
    f32  forwardSpinOverride;   // 0x5C  side and forward (Physics_SetSpin); both 0: the strike's own
    f32  closestToCupThisShot;  // 0x60  closest approach to the pin this shot, in yards
    s32  state;                 // 0x64  a physicsBallState_t
    s32  lie;                   // 0x68  a Lie_t
    s32  lieAngle;              // 0x6C  the UI can ask for it (message 19,
                                //       GM_vGetPlayerCurrentLieAngle); only ever set to 0
    f32  lieModifier;           // 0x70  the random lie quality (Physics_SetLie: up to +- the surface's
                                //       impactV_Modifier, less with LUCK), added to its impactV at launch
    s32  surfaceID;             // 0x74  surface type under the ball (a SURFACE_*); -1 in the air
                                //       with no ground under it
    s32  initialSurfaceID;      // 0x78  surface at the start of the shot
    TGD_TerrainInfo* pTerrainData; // 0x7C  the hole's terrain (Ter_GetTGD)
    s32  collideCount;          // 0x80  collisions since it was last hit, thrown or let fall
                                //       (Physics_HandleCollision counts them); Physics_DropBall, which
                                //       sets it on the ground, does not clear it
    s32  solidCollideCount;     // 0x84  those on a surface whose restitution is not negative
    const TGD_MaterialInfo* pLastCollisionSurface; // 0x88  what it last hit
    TGD_ObjectInstanceInfo* pLastCollisionObject; // 0x8C  the object it last hit
    struct DynObj* pLastCollisionActor; // 0x90  the dynamic object it last hit
                                //       (Physics_CheckDynObjCollisions)
    s32  playerID;              // 0x94  -1 when nobody's
    u8   bHoled;                // 0x98
    u8   bLanded;               // 0x99  first bounce on a solid surface done (kEventID_FirstBounce);
                                //       1 from the start for a putt or a thrown ball
    u8   bHitTopArc;            // 0x9A  set when the ball starts coming down; 1 from the start for a
                                //       putt or a thrown ball
    u8   bSpinApplied;          // 0x9B  the spin-stick input went into the spin at that bounce
                                //       (kEventID_LastBounceForSpinna); 1 from the start for a putt
                                //       or a thrown ball
    u8   bGotFirstSandPos;      // 0x9C  landed in sand (SURFCLASS_SAND_e) this shot
    u8   unk9D[0xA0 - 0x9D];
    f32  firstSandPosition[3];  // 0xA0  where it first landed in sand
    f32  fTicksWithoutGround;   // 0xAC  ticks spent with no ground under a rolling ball
    f32  firstSandVMag;         // 0xB0  how hard it landed there (sqrt of Physics_HandleCollision's
                                //       result)
    f32  lastDistFromInitShotPos;  // 0xB4  distance from the start at the last stall check
    f32  timeSinceLastCheck;    // 0xB8  time since the last stall check
} PhysicsBall_t;
LAYOUT_ASSERT(PhysicsBall_t, 0xBC);

// ---- the terrain ----------------------------------------------------------------------------

#define NUM_NODE_LINKS 10

// A node of a TNetwork outline (0x30 bytes). Each names its two neighbours; the outline is
// walked from node 0 by taking the neighbour it did not come from.
typedef struct TNodeS {
    f32  vPos[3];               // 0x00
    u8   unkC[4];
    s16  aLinks[NUM_NODE_LINKS]; // 0x10  linked node indexes (-1: none); an outline's first two
                                //       are its two neighbours. PlaceBall_NetworkLoadCallback
                                //       and AI_TargetsLoad clear those naming the node itself
    u8   unk24[0x30 - 0x24];
} TNode;
LAYOUT_ASSERT(TNode, 0x30);

#define PLACEBALL_MAX_NODES 85

// A node of the placement outline (Target.c PlaceBall_NetworkLoadCallback; gNumPlaceBallNodes counts
// them).
typedef struct TPlaceNode {
    TNode* pUnreadNode;         // 0x0
    u8   unk4[4];
} TPlaceNode;
LAYOUT_ASSERT(TPlaceNode, 0x8);
extern TPlaceNode gPlaceBallNodes[PLACEBALL_MAX_NODES];
extern s32 gNumPlaceBallNodes;

// A network: a set of linked nodes on the course, from the hole's 'Cnet' stream objects
// (UNetwork.c). Most are closed outlines (out of bounds, free-drop areas, commentary zones, where
// the ball may be placed); the AI's aim points and the grass come the same way. An animal's route
// (DynObjAnimal.pRoute) is laid out as one too. The nodes follow the two halfwords, and some types
// put more data after the last node.
typedef struct TNetwork {
    s16  nExportType;           // 0x0  which system it is for (NetworkType)
    s16  nNumNodes;             // 0x2
    TNode aNodes[1];            // 0x4  nNumNodes of them
} TNetwork;

// TNetwork.nExportType: which system a network is for, the type its loader is registered under
// (Network_RegisterLoadNetworkCallback).
enum NetworkType {
    NETWORK_TYPE_AI_TARGETS = 0,        // the AI's aim points (AI_TargetsLoad)
    NETWORK_TYPE_OUT_OF_BOUNDS = 1,     // an in-bounds outline (Ter_OOBNetworkLoadCallback)
    NETWORK_TYPE_PLACE_BALL = 3,        // where the ball may be placed (Target.c)
    NETWORK_TYPE_FREE_DROP = 4,         // a free-drop area (Ter_FreeDropNetworkLoadCallback)
    NETWORK_TYPE_COMMENTARY_ZONE = 5,   // a commentary zone (SitDevCommentaryZones.c)
    NETWORK_TYPE_GRASS = 6              // the grass (Grass_LoadNetworkData)
};

#define MAX_FREE_DROP_NETWORKS 25
#define MAX_OOB_NETWORKS       5

// The bounds of one set of 3D cup geometry (0x20 bytes).
typedef struct TerBox {
    f32  vMin[4];               // 0x00
    f32  vMax[4];               // 0x10
} TerBox;
LAYOUT_ASSERT(TerBox, 0x20);

#define NUM_CUP_POSITIONS 4     // one set of cup geometry per pin position (TGD_TerrainInfo.pin)

#define MAX_OBJECTS 1000        // course objects a line test can mark
#define TER_NO_GROUND -65536.125f   // the height the ground lookups return when nothing is under the point
#define TER_MIN_GROUND_HEIGHT -60000.0f // a lookup's height below this is no ground (TER_NO_GROUND)

extern TerBox   gTerCupGeometryBounds[NUM_CUP_POSITIONS];  // the 3D cup geometry of each pin position
extern TNetwork* gTerFreeDropNetworks[MAX_FREE_DROP_NETWORKS];
extern TNetwork* gTerOOBNetworks[MAX_OOB_NETWORKS];
extern u8        gTerObjectMarks[MAX_OBJECTS];        // objects near the current line
extern f32       gBallDropSpot[4][4];  // per player: the last spot where the ball could be dropped
extern f32       gBallPreferredLieSpot[4][4];  // per player: the last such spot with a preferred lie
extern u8        gTerUse3DCupGeometry;        // the cup is real geometry
extern s32       gTerNumFreeDropNetworks;        // free-drop outlines loaded
extern s32       gTerNumOOBNetworks;        // in-bounds outlines loaded

// UNetwork.c: the hole's networks and the outline tests.
typedef void (*LoadNetworkCallbackPtr)(TNetwork* pNetwork);   // a loader: gets each network of its type

// A registered loader: the network type it takes and the loader.
typedef struct TLoadNetworkCallbackListEntryS {
    int  nNetType;                      // 0x0  a NetworkType
    LoadNetworkCallbackPtr pfnLoad;     // 0x4
} TLoadNetworkCallbackListEntry;
LAYOUT_ASSERT(TLoadNetworkCallbackListEntry, 0x8);

#define NETWORK_NUM_NETWORKS 32         // the networks the hole's list holds
#define NETWORK_NUM_LOADERS  8          // the loaders that can be registered

// Registers callbackPtr as the loader of networks of type netType; 0 when all
// NETWORK_NUM_LOADERS are taken.
u8   Network_RegisterLoadNetworkCallback(int netType, LoadNetworkCallbackPtr callbackPtr);
void Network_CloseModule(void);
void Network_InitModule(void);
// The winding number of the outline around P (x, z): nonzero when P is inside.
s32  wn_PnPoly(f32* P, TNetwork* network, s32 n);
// Whether the segment start-end crosses the outline (x, z); intersect gets the crossing nearest start.
u8   Network_LineNetworkIntersection(f32* start, f32* end, TNetwork* network, s32 n, f32* intersect);
// Whether the ray from start through end crosses the outline (x, z).
u8   Network_RayNetworkDoesIntersect(f32* start, f32* end, TNetwork* network, s32 n);
TGD_TerrainInfo* Ter_GetTGD(void);          // the current hole's terrain data, NULL until loaded

// Target.c: placing the ball
u8   PlaceBall_CheckInBounds(f32* vec);             // inside the hole's placement outline or in bounds
TNetwork* PlaceBall_GetPlaceBallNetwork(void);      // the placement outline, NULL when the hole has none

// GoCamScripts.c: the height of the ground a camera (or a target) would stand on at pos, and its surface
// in pMaterialInfo unless that is NULL; TER_NO_GROUND with no ground there
f32  CamScript_GuessBestPlayableHeight(f32* pos, const TGD_MaterialInfo** pMaterialInfo);

// TerrainGround.c: the ground under a quad or a point
// The ground strips under a quad, as runs of triangles, leaving out surfaces with uiIgnoreFlags
int  Ter_GetGroundPolyList(TGD_TerrainInfo* pTerrainData, f32* p1, f32* p2, f32* p3, f32* p4,
                           TGD_PolygonReference* pReturnResult, int iListSize, u32 uiIgnoreFlags);
// The highest ground triangle at or below a point: its height there, its cell, its strip, its first
// vertex and that vertex's number in the strip; TER_NO_GROUND when there is none
f32  Ter_GetSupportingGroundTriangle(TGD_TerrainInfo* pTerrainData, f32* location, TGD_Cell** pCellResult,
                                     TGD_PolygonReference** pPolyRefResult, f32 (**pTriangleVertices)[3],
                                     s32* iFirstVertexIndex);
// The surface of that triangle; NULL when there is none
const TGD_MaterialInfo* Ter_GetSupportingGroundMaterial(TGD_TerrainInfo* pTerrainData, f32* location);

// GoTerrainCollision.c: the course's ground as collision data
void Ter_Init(void);                            // registers the outline loaders (a round starts)
void Ter_InitTGD(TGD_TerrainInfo* pTerrainData);     // readies a loaded course's data
u8   Ter_Use3DCupGeometry(void);               // the cup is real geometry the ball drops into
s32  Ter_iNumOOBNetworksLoaded(void);
u8   Ter_PointInFreeDropNetwork(f32* location);    // inside a free-drop area
u8   Ter_PointInOOBNetwork(f32* location);     // inside the in-bounds outlines (always, with none loaded)
// The segment crosses an in-bounds outline (at intersect).
u8   Ter_CollisionWithOOBNetwork(f32* start, f32* end, f32* intersect);
// Something spoils the spot for a ball: an object near it, or (as asked) its lie or slope.
u8   Ter_CheckObjectAndHazardObstruction(f32* position, f32 obstructionDistance,
                                         u8 bOnlyCheckNonFadingObjects, u8 bCheckLie, f32 hazardDistance,
                                         u8 bCheckHeight, f32 fMaxSlope);
// Where to drop the player's ball; 0 when that is where the shot started, or (bRevertToTee) near the tee.
u8   Ter_SearchForDropLocation(int PlayerID, u8 bUsePreferredLies, u8 bRevertToTee, f32* dropPosition);
// Whether a ball could be dropped at a point (and with a preferred lie); returns the ground's height.
f32  Ter_CheckForDropLocation(TGD_TerrainInfo* pTerrainData, f32* location, u8 networksOnly,
                              u8* pbIsAcceptable, u8* pbIsPreferred, const TGD_MaterialInfo** pDropMaterial);
u8   Ter_IsValidDropSurface(s32 surfaceID);    // a green or cup surface type
// the supporting ground's upward normal; 0 with no ground
u8   Ter_GetSupportingGroundNormal(TGD_TerrainInfo* pTerrainData, f32* location, f32* normal);
u8   Ter_PointInTriangleXZpY(f32* t0, f32* t1, f32* t2, f32 x, f32 z);   // (x, z) lies inside the triangle
// a point's weights against a triangle's corners, in the x-z plane
void Ter_GetBarycentricCoords(f32 (*pVertexData)[3], f32* location, f32* pWeight0, f32* pWeight1,
                              f32* pWeight2);
// the highest ground over or under (x, z); TER_NO_GROUND if none
f32  Ter_GetHighestGroundHeight(TGD_TerrainInfo* pTerrainData, f32* location);
// the lowest ground over or under (x, z); TER_NO_GROUND if none
f32  Ter_GetLowestGroundHeight(TGD_TerrainInfo* pTerrainData, f32* location);
// the ground's light at a point, 0..1
f32  Ter_GetAmbientLight(TGD_TerrainInfo* pTerrainData, f32* position);
// Every ground height over or under (x, z) (up to iMaxResults), with its surface; returns how many.
u32  Ter_GetTerrainLayers(TGD_TerrainInfo* pTerrainData, f32* location,
                          const TGD_MaterialInfo** pSurfaceInfoList,
                          f32* pHeightList, u32 iMaxResults);
// the supporting ground's height; TER_NO_GROUND if none
f32  Ter_GetSupportingGroundHeight(TGD_TerrainInfo* pTerrainData, f32* location);
// the covering ground's height and upward normal
f32  Ter_GetCoveringGroundHeightAndNormal(TGD_TerrainInfo* pTerrainData, f32* location, f32* normal);
// the height of whatever supports a point, objects included
f32  Ter_GetSupportingWorldHeight(TGD_TerrainInfo* pTerrainData, f32* location);
// the surface of whatever supports a point, objects included
const TGD_MaterialInfo* Ter_GetSupportingWorldMaterial(TGD_TerrainInfo* pTerrainData, f32* location);
// the supporting ground's height, surface and upward normal
f32  Ter_GetSupportingGroundData(TGD_TerrainInfo* pTerrainData, f32* location,
                                 const TGD_MaterialInfo** pSurfaceInfo, f32* normal);
// The same with objects included.
f32  Ter_GetSupportingWorldData(TGD_TerrainInfo* pTerrainData, f32* location,
                                const TGD_MaterialInfo** pSurfaceInfo,
                                f32* normal);
// the heights of the ground just below and just above a point
void Ter_GetEnclosingGroundHeight(TGD_TerrainInfo* pTerrainData, f32* location, f32* fSupportingGroundHeight,
                                  f32* fCoveringGroundHeight);
// The same with their surfaces and upward normals.
void Ter_GetEnclosingGroundData(TGD_TerrainInfo* pTerrainData, f32* location, f32* fSupportingGroundHeight,
                                const TGD_MaterialInfo** pSupportingSurfaceInfo, f32* supportingNormal,
                                f32* fCoveringGroundHeight, const TGD_MaterialInfo** pCoveringSurfaceInfo,
                                f32* coveringNormal);
// whether a segment runs into the flagstick
u8   Ter_CheckForPinCollision(TGD_TerrainInfo* pTerrainData, int playerID, f32* fPoint0, f32* fPoint1,
                              f32* pCollisionPoint, f32* pSurfaceNormal,
                              const TGD_MaterialInfo** pSurfaceInfo,
                              TGD_ObjectInstanceInfo** pSurfaceObject);
// the first thing a segment hits: the flagstick, the ground or an object
u8   Ter_CheckForWorldCollision(TGD_TerrainInfo* pTerrainData, int playerID, f32* fPoint0, f32* fPoint1,
                                f32* pCollisionPoint, f32* pSurfaceNormal,
                                const TGD_MaterialInfo** pSurfaceInfo,
                                TGD_ObjectInstanceInfo** pSurfaceObject, u8* pDrawKick);
// the same, but surfaces with a negative restitution do not count
u8   Ter_CheckForSolidWorldCollision(TGD_TerrainInfo* pTerrainData, int playerID, f32* fPoint0, f32* fPoint1,
                                     f32* pCollisionPoint, f32* pSurfaceNormal,
                                     const TGD_MaterialInfo** pSurfaceInfo,
                                     TGD_ObjectInstanceInfo** pSurfaceObject);
// the first ground a segment hits (no flagstick, no objects)
u8   Ter_CheckForGroundCollision(TGD_TerrainInfo* pTerrainData, f32* fPoint0, f32* fPoint1,
                                 f32* pCollisionPoint, f32* pSurfaceNormal,
                                 const TGD_MaterialInfo** pSurfaceInfo,
                                 TGD_ObjectInstanceInfo** pSurfaceObject);
// the first course object (or MATERIAL_COLLIDES_AS_OBJECT ground) a segment hits
u8   Ter_CheckForObjectCollision(TGD_TerrainInfo* pTerrainData, f32* fPoint0, f32* fPoint1,
                                 f32* pCollisionPoint, f32* pSurfaceNormal,
                                 const TGD_MaterialInfo** pSurfaceInfo,
                                 TGD_ObjectInstanceInfo** pSurfaceObject);

// ---- the ball (Physics.c) -------------------------------------------------------------------

// How wet the turf is (Physics_SetWetScaleByType), from slow to fast. Nothing sets the two above dry.
enum {
    TURF_SOAKED = 0,            // heavy rain
    TURF_WET = 1,               // light rain
    TURF_DRY = 2,
    TURF_NUM_SETTINGS = 5
};

#define BALL_GRAVITY 0.10717f   // what a tick (1/60 s) of gravity adds to a fall, in inches a tick

void Physics_SetSimulating(u8 bOn);             // the balls moved from now on are rehearsals, or not
void Physics_SetSimFullCup(u8 bOn);             // rehearsals feel the cup as a real ball does, or not
f32  Physics_EstimatePuttPower(f32 targetDistance);             // the power for a putt of so many yards
f32  Physics_EstimateShotDistance100(int whichShot, int whichClub);     // yards at full power, roll included
f32  Physics_EstimateShotPower(PhysicsBall_t* pBall, f32 targetDistance, int whichShot, int whichClub);
f32  Physics_GetLiePowerPercentage(PhysicsBall_t* pBall);    // the share of a shot's speed the lie leaves
// throw it: speed is in mph
void Physics_ThrowBall(PhysicsBall_t* pBall, f32 speed, f32* direction, f32* initialLocation);
// strike the ball: clubID is a Club_t, shotTypeID a ShotType_t, stanceID a ShotStance_t
void Physics_ShotImpact(PhysicsBall_t* pBall, int clubID, int shotTypeID, int stanceID, f32 shotPowerPercent,
                        f32 shotAngle, f32* clubFaceDirection, f32* strokeDirection);
void Physics_InitShotData(PhysicsBall_t* pBall);
// Physics_Simulate's time is in simulation ticks: so many of them are one step of the ball, 1/60 s.
#define BALL_STEP_SIMU_TICKS 20
int  Physics_Simulate(PhysicsBall_t* pBall, int simuTicksElapsed);
u8   Physics_DropBall(PhysicsBall_t* pBall, f32* where);         // put the ball on the ground at a point
// move it on by totalTime seconds, in steps of timeInterval ticks
void Physics_TimedSimulation(PhysicsBall_t* pBall, f32 totalTime, f32 timeInterval);
u8   Physics_SetBallPosition(PhysicsBall_t* pBall, f32* where);  // let it fall from a point
u8   Physics_InitBall(PhysicsBall_t* pBall, f32* initialPosition, int playerID);   // a fresh ball on a tee
void Physics_SetNoRandomRolls(u8 bOn);
void Physics_SetWetScaleByType(int whatValue);          // how wet the turf is (TURF_*)
void Physics_SetGreenSpeedByType(int whatValue);
void Physics_SetFairwaySpeedByType(int whatValue);
void Physics_SetRoughLengthByType(int whatValue);
void Wind_SetPhysicsWind(f32 velocity, int direction);    // velocity: the speed, mph
f32  Wind_GetPhysicsWindVelocity(f32* windVector);         // the wind's speed; its velocity (four floats)
                                                           // into windVector unless that is NULL
void Wind_InitForHole(void);
void Wind_vInitModule(void);
void Wind_vCloseModule(void);
int  Wind_GetPhysicsDirection(void);                       // 0..7
f32  Wind_GetPhysicsSpeed(void);
void Wind_GetDirection(f32* dir);                          // a unit vector, four floats
void RotateXY(f32* x, f32* y, f32 sinAngle, f32 cosAngle);    // turns the pair (*x, *y) by an angle
// the spin for the first bounce, each -1..1
void Physics_SetSpin(PhysicsBall_t* pBall, f32 sideSpin, f32 forwardSpin);
int  Physics_GetGreenSpeedType(void);
int  Physics_GetFairwaySpeedType(void);
int  Physics_GetRoughLengthType(void);
void Physics_InitOnce(void);
void Physics_InitModule(void);
void Physics_CloseModule(void);

// PsBallFx.c: plays a ball effect (CollisionEffect_t, materialtypes.h) at the ball
#define PSBALLFX_MULTIPLIER(nMult) ((nMult) + (PSBALLFX_BONUS_X2 - 2))  // a shot multiplier's: 2, 3 or 5
void PsBallFx_PlayEffect(int nEffect, PhysicsBall_t* pBall, int nPlayer, u8 bFaceVelocity, f32 fStrength);

// goballfx.c: the ball markers
void BFX_vInit(void);
void BFX_StartFrame(void);                              // before the frame's first marker is drawn
void BFX_vRender(PhysicsBall_t* pBall, int id);                  // player id's marker, under the ball
void BFX_vClose(void);

#endif
