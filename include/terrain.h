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
struct UObjMesh;                    // dynobj.h: the hole data is a tree of them
                                    // (Ter_GetMeshNext..Ter_GetHoleModelRoot)

// A patch of ground to draw (0x34 bytes). Ter_BuildPatchLists fills
// Ter_TerrainRendererMgr.pPatchList with them and chains each into pSortedPatchList by the bits of
// uGroundFlags2.
typedef struct Ter_PatchReference {
    void*  pGround;             // 0x00
    void*  pObjects;            // 0x04
    f32    fDistance;           // 0x08  from the camera, less the radius
    f32    fBoundingRadius;     // 0x0C
    s32    eClipMethod;         // 0x10  how it is clipped (0..2; 3, off screen, is not listed): the
                                //       last index of its pSortedPatchList rows
    s32    iRenderPass;         // 0x14  0..2: the first index of its pSortedPatchList rows
    s32    uGroundFlags3;       // 0x18  } bytes of its model (Ter_GetMeshFlags 3, 2, 1)
    s32    uGroundFlags2;       // 0x1C  }   bits 0x1, 0x2, 0x4: the passes it is drawn in; with 0x80,
    s32    uPatchFlags1;        // 0x20  }   the lists it goes in
    struct Ter_PatchReference* pNext[4];   // 0x24  the next in each of its lists
} Ter_PatchReference;
LAYOUT_ASSERT(Ter_PatchReference, 0x34);

// An object to sort by distance (0x30 bytes).
typedef struct Ter_ObjectReference {
    struct UObjMesh* apObject[3];   // 0x00  its model at each level of detail
                                    //       (Ter_BuildObjectDrawLists)
    struct Ter_PatchReference* pContainerPatch; // 0x0C  the patch it is in (Ter_AddPatchObjects)
    f32  fDistanceSquared;      // 0x10  the sort key (Ter_SortObjects, smallest first)
    f32  fXZDistanceSquared;    // 0x14  } Ter_BuildObjectDrawLists draws it opaque when this is beyond
    f32  fDistanceAhead;        // 0x18  }   fXZDistanceToClosestBallSquared and fDistanceAhead is above 0
    s8   nLODs;                 // 0x1C  how many levels of detail its model has
    s8   iOpaqueLOD;            // 0x1D  the level drawn opaque
    s8   iTranslucentLOD;       // 0x1E  the level faded in over it
    u8   unk1F;
    f32  fAlpha;                // 0x20  how far the fade has gone, 0..1
    s32  iGlobalObjectIndex;    // 0x24  its row of pObjectStateList
    s32  eClipMethod;           // 0x28
    u8   unk2C[0x30 - 0x2C];
} Ter_ObjectReference;
LAYOUT_ASSERT(Ter_ObjectReference, 0x30);

// An object in a draw list (0x20 bytes); Ter_DrawObjectList draws a list of them.
typedef struct Ter_ObjectDrawData {
    struct UObjMesh* pObject;   // 0x00  its model (Ter_AddObjectDraw)
    f32    fAlpha;              // 0x04
    f32    fMipmapBias;         // 0x08
    f32    fDistanceSquared;    // 0x0C
    s32    iGlobalObjectIndex;  // 0x10  its row of pObjectStateList
    s32    eClipMethod;         // 0x14
    s32    eShaderObjectType;   // 0x18
    u8     bUseFog;             // 0x1C
    u8     bSetsPrimField;      // 0x1D
    u8     unk1E[2];
} Ter_ObjectDrawData;
LAYOUT_ASSERT(Ter_ObjectDrawData, 0x20);

#define TER_NUM_OBJECTS 650     // Ter_TerrainRendererMgr.pObjectStateList's length

// The state of one course object (0x40 bytes). Found by patch:
// iPatchFirstObjectInstanceIndex[patch] + the object's number in it.
typedef struct Ter_ObjectState {
    f32  fPeriod;               // 0x00  Ter_vInitModule: fTreeMinPeriod plus a random share of
                                //       fTreeDiffPeriod
    f32  fInterpValue;          // 0x04  handed to row 2 or 3 of SD_SetShaderTypeParameters
                                //       (Ter_DrawObjectList), 0.5 the rest; fTreeOverdrive at first
    f32  fUnread;               // 0x08  set to 0
    s32  nPoseFrames;           // 0x0C  frames since nPose last changed
    f32  fPoseChangeDelay;      // 0x10  the object's own random wait, 0..1: fPoseChangeTimer restarts from it
                                //       when the crowd starts or stops cheering
    f32  fPoseChangeTimer;      // 0x14  nPose stays as it is while this is above 0
    s32  nPose;                 // 0x18  the child mesh that is drawn (Ter_AddObjectDraw)
    s32  nTargetPose;           // 0x1C  the pose nPose is stepped to (gTerCrowdPoseSteps)
    s32  aFlags[4];             // 0x20  four flag words read from the object's model (Ter_GetMeshFlags, 0..3)
    struct {
        f32  fFade;             // 0x0   goes to 1 or 0 at 4 a second (Ter_AnimateObjects);
                                //       Ter_BuildObjectDrawLists sets 1 and nFadeState 3 for an object it
                                //       draws opaque
        s32  nFadeState;        // 0x4   0 fading out, 1 out, 2 fading in, 3 in
    } aView[VIEWCONTROLLER_NUM_COURSE_VIEWS];   // 0x30  one per view
                                //       (Ter_TerrainRendererMgr.iCurrentViewContext)
} Ter_ObjectState;
LAYOUT_ASSERT(Ter_ObjectState, 0x40);

// A level of detail's distance range.
typedef struct Ter_LODPlane {
    f32  fBegin;                // 0x0
    f32  fEnd;                  // 0x4
} Ter_LODPlane;
LAYOUT_ASSERT(Ter_LODPlane, 8);

// The data of the chunks Ter_TeeLoadCallback and Ter_PinLoadCallback are given (by UKernel.c): the
// position of one tee or one pin.
typedef struct TerPosData {
    u8   unk0[0x10];
    f32  vPos[3];               // 0x10
    u8   nIndex;                // 0x1C  its row of TGD_TerrainInfo.tee or TGD_TerrainInfo.pin
} TerPosData;

// What Ter_BeginRender hands to row 4 of the table SD_SetShaderTypeParameters calls through: four
// values that swing between 0 and 1 over cycles of different lengths, and the frame count they were made for.
typedef struct TerWaveData {
    f32  aWave[4];              // 0x00
    u32  nFrame;                // 0x10  gSession.nFrameCount
} TerWaveData;

// The data of the 'tLOD' chunk (Ter_LODLoadCallback); only two values are read.
typedef struct TerLODData {
    u8   unk0[0xC];
    f32  fNear;                 // 0xC  } made whole numbers into gTerLODDataNear and gTerLODDataFar
    f32  fFar;                  // 0x10 }
} TerLODData;

// The terrain renderer (0x11C8 bytes). Ter_GetTGD returns pCourse.
typedef struct Ter_TerrainRendererMgr {
    void*        pCurrentHoleData;              // 0x000  made from the 'ter ' chunk's data
                                                //        (LLObj_CreateModel)
    struct TStreamData* pCurrentHoleDataStreamData;     // 0x004  the 'ter ' chunk
    struct TGD_TerrainInfo* pCourse;                 // 0x008  NULL until loaded
    struct TStreamData* pCourseStreamData;      // 0x00C  the chunk pCourse came in
    Ter_PatchReference*  pPatchList;            // 0x010  iTotalPatches of them
    Ter_PatchReference*  pPostDrawTerrainList;  // 0x014  iTotalPostDrawTerrainPatches of them
    Ter_ObjectReference* pObjectSortList;       // 0x018  iTotalSortObjects of them
    Ter_ObjectDrawData*  pOpaqueObjectList;     // 0x01C  } iOpaqueObjects of them, and so on
    Ter_ObjectDrawData*  pTranslucentObjectList;    // 0x020  }
    Ter_ObjectDrawData*  pNearbyObjectList;     // 0x024  }
    Ter_ObjectDrawData*  pDeferredItemsList;    // 0x028  }
    Ter_ObjectDrawData*  pPanoramaItemsList;    // 0x02C  }
    Ter_ObjectDrawData*  pPostDrawItemsList;    // 0x030  }
    Ter_ObjectState*     pObjectStateList;      // 0x034  TER_NUM_OBJECTS of them
    Ter_PatchReference*  pSortedPatchList[3][4][3];     // 0x038  the heads of the patch lists
    s32          iPatchFirstObjectInstanceIndex[1024];  // 0x0C8  a patch's first object in pObjectStateList
    s32          iTotalPatches;                 // 0x10C8
    s32          iTotalPostDrawTerrainPatches;  // 0x10CC
    s32          iTotalSortObjects;             // 0x10D0
    s32          iOpaqueObjects;                // 0x10D4
    s32          iTranslucentObjects;           // 0x10D8
    s32          iNearbyObjects;                // 0x10DC
    s32          iDeferredItems;                // 0x10E0
    s32          iPostDrawItems;                // 0x10E4
    f32          xCameraReferencePos[4];        // 0x10E8
    f32          xCameraLookVector[4];          // 0x10F8
    f32          fXZDistanceToClosestBallSquared;   // 0x1108
    f32          fCameraMinHalfFieldOfViewTan;  // 0x110C
    Ter_LODPlane LODPlanes[3];                  // 0x1110  filled by Ter_SetLODPlanes
    s32          iLOD0End;                      // 0x1128
    s32          iLOD1Begin;                    // 0x112C
    s32          iLOD1End;                      // 0x1130
    s32          iLOD2Begin;                    // 0x1134
    f32          fDetailMipmapBias;             // 0x1138
    f32          fLakeSurfaceMipmapBias;        // 0x113C
    f32          fDefaultObjectMipmapBias[3];   // 0x1140  a row of gTerCourseMipmapBias
                                                //         (Ter_SetCourseMipmapBias)
    u8           bObjectTestMode;               // 0x114C
    u8           unk114D[3];
    s32          iCurrentViewContext;           // 0x1150  a view number (ViewController_GetCameraControl)
    s32          iLowLODListOffset;             // 0x1154  -1 once unloaded
    f32          fTreeOverdrive;                // 0x1158
    f32          fTreeMinPeriod;                // 0x115C
    f32          fTreeDiffPeriod;               // 0x1160
    f32          fTreeNoisePeriodScale;         // 0x1164
    f32          fTreeNoiseAmplitudeScale;      // 0x1168
    f32          fCrowdAnimationDelayedStartTimer;      // 0x116C  -1 after Ter_StopCrowdAnimation
    f32          fCrowdAnimationDelayedStartPercentage; // 0x1170  GameManager's crowd flyby wants 0.5
    f32          fCrowdAnimationDelayedStartDuration;   // 0x1174
    f32          fCrowdAnimationCountdown;      // 0x1178  GameManager's crowd flyby wants 5
    f32          fCrowdFadeDistanceMin;         // 0x117C
    f32          fCrowdFadeDistanceMax;         // 0x1180
    s32          iCrowdPose;                    // 0x1184
    f32          fCrowdInterpValue;             // 0x1188
    f32          fGolferDistanceToCup;          // 0x118C
    f32          fCrowdFullMaxDistanceFromGolfer;   // 0x1190
    f32          fCrowdHalfMaxDistanceFromGolfer;   // 0x1194
    f32          fTreeDampingDistance;          // 0x1198
    f32          fTreeDampingMaxForce;          // 0x119C
    f32          fFOVScale;                     // 0x11A0
    f32          fDistanceCullYardsBase;        // 0x11A4
    f32          fDistanceCullFrameYardsSquared;    // 0x11A8  (fFOVScale x fDistanceCullYardsBase)^2
    u8           boManageZUpdate;               // 0x11AC  Ter_SetZWrite passes its value on only when set
    u8           unk11AD[3];
    s32          eTerrainFilterMin;             // 0x11B0
    s32          eTerrainFilterMag;             // 0x11B4
    s32          eObjectFilterMin;              // 0x11B8  } passed on to Ter_DrawObjectList, which does not
    s32          eObjectFilterMag;              // 0x11BC  } read them
    Ter_PatchReference* xpGrassPatchList;       // 0x11C0
    s32          iNumGrassPatches;              // 0x11C4
} Ter_TerrainRendererMgr;
LAYOUT_ASSERT(Ter_TerrainRendererMgr, 0x11C8);

extern Ter_TerrainRendererMgr gTerRenderer;

// A step of a crowd member's move from one pose to another (0x14 bytes; Ter_AnimateObjects): while its pose
// is nPose and its target nTargetPose, its fInterpValue is eased toward fEndValue; once there it takes the
// pose nNextPose and fInterpValue starts from fNextStartValue. An animal's pose steps the same way
// (GoAnimalActors.c; its blend is DynObjAnimal.fPoseBlend).
typedef struct TerPoseStep {
    s32  nPose;                 // 0x00
    s32  nTargetPose;           // 0x04
    s32  nNextPose;             // 0x08
    f32  fEndValue;             // 0x0C
    f32  fNextStartValue;       // 0x10
} TerPoseStep;

extern TerPoseStep gTerCrowdPoseSteps[6]; // Ter_AnimateObjects: for objects without bit 0x40 of word 3
extern TerPoseStep gTerCrowdPoseStepsFlag40[2]; // Ter_AnimateObjects: for objects with it
extern f32 gTerTreePeriodRandom;           // Ter_vInitModule's random number, 0..1, stepped once per object
extern s32 gTerLowBitCounts[5][32];     // [n][k]: how many of k's lowest n bits are set (Ter_vInitModule);
                                    // Ter_DrawPatchGround picks a ground's mesh by it

extern f32 gTerCourseMipmapBias[21][3];     // rows Ter_SetCourseMipmapBias copies into
                                            // fDefaultObjectMipmapBias
extern f32 gTerLastObjectAlpha;
extern s8  gTerLastZWrite;
extern u8  gTerDrawPanoramaList0;          // } 1: Ter_DrawPanoramaList draws object list 0, list 2
extern u8  gTerDrawPanoramaList2;          // }
extern s32 gTerPanoramaList2HiddenCount;   // how many of list 2's last objects Ter_DrawPanoramaList
                                           // leaves out
extern s32 gTerLOD0Steps;                  // } Ter_SetLODPlanes's arguments (the LOD planes); 26 and
extern s32 gTerLOD1Steps;                  // } 16 once unloaded, else set by
extern f32 gTerLODStepSize;                // } Ter_LODStepsFromDistances from the 'tLOD' chunk
extern s32 gTerLOD1OverlapSteps;           // }
extern s32 gTerLOD2OverlapSteps;           // }
extern s32 gTerLODDataNear;                // } from the 'tLOD' chunk (Ter_LODLoadCallback); -1
extern s32 gTerLODDataFar;                 // } until then

// GoTerrain.c
void Ter_vCloseModule(void);             // frees the terrain
void Ter_vInitModule(void);
void Ter_AnimateObjects(void);
void Ter_DrawHoleView(int nView);
void Ter_DrawPostDrawPatches(void);
void Ter_DrawPostDrawObjects(void);
void Ter_vRegisterStreamClients(void);
void Ter_vUnregisterStreamClients(void);
void Ter_StopCrowdAnimation(u8 bReset);
f32  Ter_GetCrowdAnimationCountdown(void);
f32  Ter_GetCrowdAnimationDelayedStartPercentage(void);
f32  Math_Floor(f32 x);            // floor
void Ter_TeeLoadCallback(struct TStreamData* pObject);     // a tee's position (TerPosData)
u8   Ter_PinLoadCallback(struct TStreamData* pObject);     // a pin's position (TerPosData)
void RenderState_SetBlendFactors(int a, int b);     // renderer state: nBlendSrc and nBlendDst
void RenderState_SetConstantAlphaOn(u8 b);             // renderer state
void RenderState_SetConstantAlpha(u8 b);             // renderer state
void RenderState_SetClipMode(int a);            // renderer state: nClipMode
void RenderState_SetFogStart(f32 f);
void RenderState_SetFogEnd(f32 f);
void RenderState_SetFogColour(u8 r, u8 g, u8 b);
void CharacterRender_SetCurrentBuffer(s32 iBuffer);
struct UObjMesh* Ter_GetObjectListModel(u16 nPatch, u16 nObjList);    // a course object's model

void Ter_UnloadHole(void);
void Ter_StartCrowdAnimation(f32 fPercentage, f32 fDuration, f32 fDelay);
void Ter_SetObjectHit(u16 nPatch, u16 nObject);
void Ter_UpdateFlagForWind(void);
void Ter_RenderGrass(void);
u8   Ter_SetManageZUpdate(u8 b);
f32  Ter_GetTimeInCycle(u32 n, f32 fPeriod);
void RC_vUpdateCurrentRenderCtxTransformationMatrices(void);
void RC_UpdateCurrentScreenMatrices(void);
void CharacterRender_StartNewFrame(void);
void CharacterRender_RenderSetup(u32 uFlags);

#endif
