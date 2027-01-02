// terrain.h: the terrain renderer of GoTerrain.c: the current hole's ground and objects as they are
// loaded from the 'ter ' chunk, the lists they are sorted into and drawn from, and the
// renderer-state setters that share the file. ball.h includes it.

#ifndef TERRAIN_H
#define TERRAIN_H

#include "camera.h"                 // VIEWCONTROLLER_NUM_COURSE_VIEWS
#include "game_types.h"
#include "platform.h"

struct TGD_TerrainInfo;
struct TStreamData;
struct UObjMesh;                    // dynobj.h: the hole's model is a tree of them
struct UObjModelRoot;

// The passes a view's ground is drawn in, in this order.
enum {
    TER_PASS_0 = 0,                 // most of the ground
    TER_PASS_1 = 1,
    TER_PASS_LAKES = 2,             // the lakes' surfaces, drawn without depth writes
    TER_NUM_PASSES = 3
};

#define TER_NUM_LAYERS 4        // the layers a patch's ground can have, drawn one over the other
#define TER_NUM_PASS_LAYERS 3    // the layers each pass draws, 0 to 2 (Ter_DrawPatchLayer3 draws layer 3)
#define TER_NUM_CLIP_LISTS 3    // DC_CLIP_PARTLY_IN_VIEW to DC_CLIP_IN_VIEW

// A patch of ground to draw. Ter_BuildPatchLists makes one for each patch in view and chains it into
// Ter_TerrainRendererMgr.pSortedPatchList once for each layer its ground has.
typedef struct Ter_PatchReference {
    struct UObjMesh* pGround;   // 0x00
    struct UObjMesh* pObjects;  // 0x04  holds its object lists; NULL: it has no objects
    f32    fDistance;           // 0x08  from the camera to its bounding sphere, 0 inside it
    f32    fBoundingRadius;     // 0x0C
    s32    eClipMethod;         // 0x10  DC_EClippingMethod
    s32    iRenderPass;         // 0x14  TER_PASS_*
    s32    uGroundFlags3;       // 0x18  flag byte 3 of its ground's mesh
    s32    uGroundFlags2;       // 0x1C  flag byte 2 of its ground's mesh: TER_GROUND_F2_*
    s32    uPatchFlags1;        // 0x20  flag byte 1 of its own mesh: TER_PATCH_F1_*
    struct Ter_PatchReference* pNext[TER_NUM_LAYERS];   // 0x24  the next in each layer's list
} Ter_PatchReference;
LAYOUT_ASSERT(Ter_PatchReference, 0x34);

// Ter_PatchReference.uPatchFlags1.
#define TER_PATCH_F1_PINS   0x0F    // the pin positions it is used with, a bit each; none: all of them
#define TER_PATCH_F1_PASS_1 0x40    // drawn in TER_PASS_1
#define TER_PATCH_F1_LAKE   0x80    // a lake's surface, drawn in TER_PASS_LAKES

// Ter_PatchReference.uGroundFlags2.
#define TER_GROUND_F2_LAYER_0 0x01  // } it has this layer
#define TER_GROUND_F2_LAYER_1 0x02  // }
#define TER_GROUND_F2_LAYER_2 0x04  // }
#define TER_GROUND_F2_LAYER_3 0x80  // }
#define TER_GROUND_F2_NOT_IN_SPLIT_SCREEN 0x08  // layer 3 is not drawn in split screen

// Ter_PatchReference.uGroundFlags3.
#define TER_GROUND_F3_LAYER_4 0x02  // it has a fifth layer, which nothing draws

// Flag byte 0 of a ground's mesh. A lake's surface that has it is not drawn during a fly-by.
#define TER_GROUND_F0_ANY_DISTANCE 0x80 // layers 1 and 2 are drawn however far away it is

// Flag byte 2 of a layer's mesh, a child of the ground's: the meshes it holds, in this order
// (Ter_DrawPatchGround).
#define TER_LAYER_F2_BASE       0x08
#define TER_LAYER_F2_DEFERRED_0 0x10    // } drawn as items of pDeferredItemsList
#define TER_LAYER_F2_DEFERRED_1 0x20    // }
#define TER_LAYER_F2_RAISED     0x40    // drawn just above the ground near the camera, not in split screen

#define TER_NUM_LODS 3          // an object's levels of detail, 0 the finest

// A course object that may be drawn this frame, to sort by distance (Ter_AddPatchObjects).
typedef struct Ter_ObjectReference {
    struct UObjMesh* apObject[TER_NUM_LODS];    // 0x00  its mesh at each level of detail
    struct Ter_PatchReference* pContainerPatch; // 0x0C  the patch it is in; nothing reads it
    f32  fDistanceSquared;      // 0x10  from the camera to its bounds, 0 inside them
    f32  fXZDistanceSquared;    // 0x14  from the camera to its center, across the ground
    f32  fDistanceAhead;        // 0x18  how far in front of the camera its center is
    s8   nLODs;                 // 0x1C  1 or TER_NUM_LODS: how many of apObject are set
    s8   iOpaqueLOD;            // 0x1D  the level drawn opaque
    s8   iTranslucentLOD;       // 0x1E  the level faded in over it
    u8   unk1F;
    f32  fAlpha;                // 0x20  how far the fade has gone, 0..1
    s32  iGlobalObjectIndex;    // 0x24  its row of pObjectStateList
    s32  eClipMethod;           // 0x28  DC_EClippingMethod
    u8   unk2C[0x30 - 0x2C];
} Ter_ObjectReference;
LAYOUT_ASSERT(Ter_ObjectReference, 0x30);

// An item of a draw list: a course object, or a mesh of the ground or the panorama.
typedef struct Ter_ObjectDrawData {
    struct UObjMesh* pObject;   // 0x00  the mesh drawn
    f32    fAlpha;              // 0x04  1: solid
    f32    fMipmapBias;         // 0x08  only compared with the last item's: no texture is drawn with it
    f32    fDistanceSquared;    // 0x0C  from the camera; 0 for the ground and the panorama
    s32    iGlobalObjectIndex;  // 0x10  its row of pObjectStateList; the ground and the panorama use rows
                                //       from the end
    s32    eClipMethod;         // 0x14  DC_EClippingMethod
    s32    eShaderObjectType;   // 0x18  SD_EShaderObjectType
    u8     bUseFog;             // 0x1C
    u8     bSetsPrimField;      // 0x1D  it sets the draw flags itself: always 0
    u8     unk1E[2];
} Ter_ObjectDrawData;
LAYOUT_ASSERT(Ter_ObjectDrawData, 0x20);

#define TER_NUM_OBJECTS 650     // the course objects there is room for: the length of
                                // Ter_TerrainRendererMgr.pObjectStateList

// Ter_ObjectFadeState.nFadeState. Nothing starts a fade (TER_FADING_OUT or TER_FADING_IN), so every
// object stays TER_FADED_IN.
typedef enum Ter_EObjectFadeDirection {
    TER_FADING_OUT = 0,
    TER_FADED_OUT = 1,
    TER_FADING_IN = 2,
    TER_FADED_IN = 3
} Ter_EObjectFadeDirection;

// How far an object has faded into one view. Only Ter_AnimateObjects reads it.
typedef struct Ter_ObjectFadeState {
    f32  fFade;                 // 0x0  0..1; 1 when nFadeState is TER_FADED_IN
    s32  nFadeState;            // 0x4  Ter_EObjectFadeDirection
} Ter_ObjectFadeState;

// Ter_ObjectState.nPose and nTargetPose. A crowd member's poses are its child meshes; 1 and 2 lie between
// resting and cheering, except on a UOBJMESH_F3_TWO_POSES one, which has two poses only.
enum {
    TER_POSE_RESTING = 0,
    TER_TWO_POSE_CHEERING = 1,
    TER_POSE_CHEERING = 3
};
#define TER_TARGET_HIT 1        // nTargetPose of a UOBJMESH_F3_MOVES_WHEN_HIT object once the ball has hit it

// The state of one course object. Found by patch:
// iPatchFirstObjectInstanceIndex[patch] + the object's number in it.
typedef struct Ter_ObjectState {
    f32  fPeriod;               // 0x00  Ter_vInitModule: fTreeMinPeriod plus a random share of
                                //       fTreeDiffPeriod
    f32  fInterpValue;          // 0x04  how far the object is between its mesh's two shapes, 0..1: what its
                                //       shader is given (Ter_DrawObjectList)
    f32  fUnread;               // 0x08  set to 0
    s32  nPoseFrames;           // 0x0C  frames since nPose last changed
    f32  fPoseChangeDelay;      // 0x10  the object's own random wait, 0..1: fPoseChangeTimer restarts from it
                                //       when the crowd starts or stops cheering
    f32  fPoseChangeTimer;      // 0x14  nPose stays as it is while this is above 0
    s32  nPose;                 // 0x18  the child mesh that is drawn (Ter_AddObjectDraw)
    s32  nTargetPose;           // 0x1C  the pose nPose is stepped to (gTerCrowdPoseSteps)
    s32  aFlags[4];             // 0x20  the first four flag bytes of its mesh (UOBJMESH_F0_* to
                                //       UOBJMESH_F3_*), copied when it is put in the sort list
    Ter_ObjectFadeState aView[VIEWCONTROLLER_NUM_COURSE_VIEWS];   // 0x30  one per view
                                //       (Ter_TerrainRendererMgr.iCurrentViewContext)
} Ter_ObjectState;
LAYOUT_ASSERT(Ter_ObjectState, 0x40);

// The distances a level of detail is drawn between. Two levels' ranges overlap: an object in the
// overlap fades from one to the other.
typedef struct Ter_LODPlane {
    f32  fBegin;                // 0x0
    f32  fEnd;                  // 0x4
} Ter_LODPlane;
LAYOUT_ASSERT(Ter_LODPlane, 8);

// The data of the chunks Ter_ParseTeeActor and Ter_ParseCupActor are given (by UKernel.c): the
// position of one tee or one pin.
typedef struct TerPosData {
    u8   unk0[0x10];
    f32  vPos[3];               // 0x10
    u8   nIndex;                // 0x1C  its row of TGD_TerrainInfo.tee or TGD_TerrainInfo.pin
} TerPosData;

// What SD_TYPE_PRELIT_RGBA_UV_ANIMATION's objects are drawn with (Ter_SetDrawState).
typedef struct TerWaveData {
    f32  aUnreadWaves[4];       // 0x00  waves between 0 and 1, each slower than the last
    u32  nFrame;                // 0x10  gSession.nFrameCount, which the texture animations are moved to
} TerWaveData;

// The data of the 'tLOD' chunk (Ter_LODLoadCallback).
typedef struct TerLODData {
    u8   unk0[0xC];
    f32  fLOD1Begin;            // 0xC  } the distances where levels of detail 1 and 2 start to show
    f32  fLOD2Begin;            // 0x10 }
} TerLODData;

// The lengths of Ter_TerrainRendererMgr's lists.
#define TER_MAX_PATCHES 1024            // pPatchList and iPatchFirstObjectInstanceIndex
#define TER_MAX_POST_DRAW_PATCHES 20    // pPostDrawTerrainList
#define TER_MAX_TRANSLUCENT_OBJECTS 200 // pTranslucentObjectList
#define TER_MAX_NEARBY_OBJECTS 70       // pNearbyObjectList
#define TER_MAX_DEFERRED_ITEMS 50       // pDeferredItemsList
#define TER_MAX_PANORAMA_ITEMS 300      // pPanoramaItemsList
#define TER_MAX_POST_DRAW_ITEMS 400     // pPostDrawItemsList
#define TER_MAX_GRASS_PATCHES 128       // xpGrassPatchList

// The terrain renderer. Ter_GetTGD returns pCourse.
typedef struct Ter_TerrainRendererMgr {
    struct UObjModelRoot* pCurrentHoleData;     // 0x000  the hole's model, made from the 'ter ' chunk;
                                                //        NULL until loaded. Its root holds a mesh per
                                                //        patch (dynobj.h UObjMesh)
    struct TStreamData* pCurrentHoleDataStreamData;     // 0x004  the 'ter ' chunk
    struct TGD_TerrainInfo* pCourse;                 // 0x008  NULL until loaded
    struct TStreamData* pCourseStreamData;      // 0x00C  the chunk pCourse came in
    Ter_PatchReference*  pPatchList;            // 0x010  iTotalPatches of them
    Ter_PatchReference*  pPostDrawTerrainList;  // 0x014  iTotalPostDrawTerrainPatches of them
    Ter_ObjectReference* pObjectSortList;       // 0x018  iTotalSortObjects of them (at most
                                                //        TER_NUM_OBJECTS, like pOpaqueObjectList)
    Ter_ObjectDrawData*  pOpaqueObjectList;     // 0x01C  } iOpaqueObjects of them, and so on
    Ter_ObjectDrawData*  pTranslucentObjectList;    // 0x020  }
    Ter_ObjectDrawData*  pNearbyObjectList;     // 0x024  }
    Ter_ObjectDrawData*  pDeferredItemsList;    // 0x028  }
    Ter_ObjectDrawData*  pPanoramaItemsList;    // 0x02C  }
    Ter_ObjectDrawData*  pPostDrawItemsList;    // 0x030  }
    Ter_ObjectState*     pObjectStateList;      // 0x034  TER_NUM_OBJECTS of them
    Ter_PatchReference*  pSortedPatchList[TER_NUM_PASSES][TER_NUM_LAYERS][TER_NUM_CLIP_LISTS];
                                                // 0x038  the heads of the patch lists, by pass, layer and
                                                //        clip method; layer 3's are all in TER_PASS_0
    s32          iPatchFirstObjectInstanceIndex[TER_MAX_PATCHES];   // 0x0C8  a patch's first object in
                                                //        pObjectStateList
    s32          iTotalPatches;                 // 0x10C8
    s32          iTotalPostDrawTerrainPatches;  // 0x10CC  always 0: nothing adds to the list
    s32          iTotalSortObjects;             // 0x10D0
    s32          iOpaqueObjects;                // 0x10D4
    s32          iTranslucentObjects;           // 0x10D8
    s32          iNearbyObjects;                // 0x10DC
    s32          iDeferredItems;                // 0x10E0
    s32          iPostDrawItems;                // 0x10E4
    f32          xCameraReferencePos[4];        // 0x10E8  the camera's position
    f32          xCameraLookVector[4];          // 0x10F8  the way it looks
    f32          fXZDistanceToClosestBallSquared;   // 0x1108  from the camera, across the ground
    f32          fCameraMinHalfFieldOfViewTan;  // 0x110C  of the smaller of the view's two angles
    Ter_LODPlane LODPlanes[TER_NUM_LODS];       // 0x1110  filled by Ter_SetLODPlanes
    s32          iLOD0End;                      // 0x1128
    s32          iLOD1Begin;                    // 0x112C
    s32          iLOD1End;                      // 0x1130
    s32          iLOD2Begin;                    // 0x1134
    f32          fDetailMipmapBias;             // 0x1138
    f32          fLakeSurfaceMipmapBias;        // 0x113C
    f32          fDefaultObjectMipmapBias[TER_NUM_LODS];    // 0x1140  a row of gTerCourseMipmapBias
                                                //         (Ter_SetCourseMipmapBias)
    u8           bObjectTestMode;               // 0x114C  draw only the model's objects: nothing turns
                                                //         it on
    u8           unk114D[3];
    s32          iCurrentViewContext;           // 0x1150  a view number (ViewController_GetCameraControl)
    s32          iLowLODListOffset;             // 0x1154  a patch's object lists 1 + this and 2 + this are
                                                //         levels of detail 1 and 2; -1 until the hole's
                                                //         first objects are seen
    f32          fTreeOverdrive;                // 0x1158
    f32          fTreeMinPeriod;                // 0x115C
    f32          fTreeDiffPeriod;               // 0x1160
    f32          fTreeNoisePeriodScale;         // 0x1164
    f32          fTreeNoiseAmplitudeScale;      // 0x1168
    f32          fCrowdAnimationDelayedStartTimer;      // 0x116C  0 or less: no cheer is waiting to start
    f32          fCrowdAnimationDelayedStartPercentage; // 0x1170  the last cheer's too: 1 once one started
    f32          fCrowdAnimationDelayedStartDuration;   // 0x1174
    f32          fCrowdAnimationCountdown;      // 0x1178  the seconds the cheer still has to go
    f32          fCrowdFadeDistanceMin;         // 0x117C
    f32          fCrowdFadeDistanceMax;         // 0x1180
    s32          iCrowdPose;                    // 0x1184  0: the crowd moves; else it is held, resting (1) or
                                                //         cheering. Always 0
    f32          fCrowdInterpValue;             // 0x1188  the held crowd's Ter_ObjectState.fInterpValue
    f32          fGolferDistanceToCup;          // 0x118C  nothing reads it
    f32          fCrowdFullMaxDistanceFromGolfer;   // 0x1190  } in yards: the whole crowd is drawn up to
    f32          fCrowdHalfMaxDistanceFromGolfer;   // 0x1194  } the first, part of it up to the second
    f32          fTreeDampingDistance;          // 0x1198  squared
    f32          fTreeDampingMaxForce;          // 0x119C
    f32          fFOVScale;                     // 0x11A0  how much farther off things show their detail:
                                                //         1 for a 60-degree lens, more when zoomed in
    f32          fDistanceCullYardsBase;        // 0x11A4
    f32          fDistanceCullFrameYardsSquared;    // 0x11A8  UOBJMESH_F2_POST_DRAW objects farther from
                                                //         the camera are not drawn this frame
    u8           boManageZUpdate;               // 0x11AC  Ter_SetZWrite passes its value on only when set
    u8           unk11AD[3];
    s32          eTerrainFilterMin;             // 0x11B0  } passed on to Ter_DrawObjectList, which does not
    s32          eTerrainFilterMag;             // 0x11B4  } read them
    s32          eObjectFilterMin;              // 0x11B8  }
    s32          eObjectFilterMag;              // 0x11BC  }
    Ter_PatchReference* xpGrassPatchList;       // 0x11C0
    s32          iNumGrassPatches;              // 0x11C4
} Ter_TerrainRendererMgr;
LAYOUT_ASSERT(Ter_TerrainRendererMgr, 0x11C8);

extern Ter_TerrainRendererMgr gTerRenderer;

// A step of a move from one pose to another, for a crowd member or an animal (GoAnimalActors.c): while
// the pose is nPose and the target nTargetPose, the blend value is eased toward fEndValue; once there the
// pose becomes nNextPose, and the value starts from fNextStartValue.
typedef struct Ter_AnimationTransitionDesc {
    s32  nPose;                 // 0x00
    s32  nTargetPose;           // 0x04
    s32  nNextPose;             // 0x08
    f32  fEndValue;             // 0x0C
    f32  fNextStartValue;       // 0x10
} Ter_AnimationTransitionDesc;

extern Ter_AnimationTransitionDesc gTerCrowdPoseSteps[6];
extern Ter_AnimationTransitionDesc gTerCrowdTwoPoseSteps[2];
extern f32 gTerTreePeriodRandom;

// The bits of the mask that says which meshes a patch's ground has (Ter_DrawPatchGround).
#define TER_NUM_GROUND_MESH_BITS 5
extern s32 gTerLowBitCounts[TER_NUM_GROUND_MESH_BITS][1 << TER_NUM_GROUND_MESH_BITS];

#define TER_NUM_MIPMAP_BIAS_COURSES 21  // the courses with a row of their own; the rest use the first
extern f32 gTerCourseMipmapBias[TER_NUM_MIPMAP_BIAS_COURSES][TER_NUM_LODS];
extern f32 gTerLastObjectAlpha;
extern s8  gTerLastZWrite;
extern u8  gTerDrawPanoramaList0;
extern u8  gTerDrawPanoramaList2;
extern s32 gTerPanoramaList2HiddenCount;

// gTerLOD0Steps and gTerLOD1Steps for a hole without a 'tLOD' chunk.
#define TER_DEFAULT_LOD0_STEPS 26
#define TER_DEFAULT_LOD1_STEPS 16
extern s32 gTerLOD0Steps;
extern s32 gTerLOD1Steps;
extern f32 gTerLODStepSize;
extern s32 gTerLOD1OverlapSteps;
extern s32 gTerLOD2OverlapSteps;
extern s32 gTerLOD1Begin;
extern s32 gTerLOD2Begin;

// GoTerrain.c
void Ter_vCloseModule(void);
void Ter_vInitModule(void);
void Ter_AnimateObjects(void);
void Ter_DrawHoleView(int nView);
void Ter_AddPostDrawTerrainToDisplayList(void);
void Ter_AddNearbyObjectsToDisplayList(void);
void Ter_vRegisterStreamClients(void);
void Ter_vUnregisterStreamClients(void);
void Ter_StopCrowdCheerAnimation(u8 bReset);
f32  Ter_fCurrentCrowdCheerLength(void);
f32  Ter_fCurrentCrowdCheerIntensity(void);
f32  Math_Floor(f32 x);            // floor
void Ter_ParseTeeActor(struct TStreamData* pObject);       // a tee's position (TerPosData)
u8   Ter_ParseCupActor(struct TStreamData* pObject);       // a pin's position (TerPosData)
void RenderState_SetBlendFactors(int a, int b);     // renderer state: nBlendSrc and nBlendDst
void RenderState_SetConstantAlphaOn(u8 b);             // renderer state
void RenderState_SetConstantAlpha(u8 b);             // renderer state
void RenderState_SetClipMode(int a);            // renderer state: nClipMode
void RenderState_SetFogStart(f32 f);
void RenderState_SetFogEnd(f32 f);
void RenderState_SetFogColour(u8 r, u8 g, u8 b);
void CharacterRender_SetCurrentBuffer(s32 iBuffer);
struct UObjMesh* Ter_GetObjectListModel(u16 nPatch, u16 nObjList);    // a course object's model

void Ter_DeInitForHole(void);
void Ter_StartCrowdCheerAnimation(f32 fIntensity, f32 fDuration, f32 fDelay);
void Ter_UpdateObjectRenderStateForCollision(u16 uiPatchNum, u16 uiObjectListNum);
void Ter_OrientFlagForWindDirection(void);
void Ter_DrawGrassGround(void);
u8   Ter_SetManageZUpdate(u8 b);
f32  Ter_GetTimeInCycle(u32 n, f32 fPeriod);
void RC_vUpdateCurrentRenderCtxTransformationMatrices(void);
void RC_UpdateCurrentScreenMatrices(void);
void CharacterRender_StartNewFrame(void);
void CharacterRender_RenderSetup(u32 uFlags);

#endif
