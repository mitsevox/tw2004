// dynobj.h: the course's dynamic objects (the list is UKernel.c's, the base type GoDynObjBase.c's) and what
// play puts on the course (GoDynObj.c). Each type of object has a message handler, found by the type number
// (DynObj_GetTypeHandler), that answers the messages sent to the type's objects (DynObjMessage).

#ifndef DYNOBJ_H
#define DYNOBJ_H

#include "engine.h"
#include "shaderdata.h"

// A type's message handler: nMsg, the object (NULL for DYNOBJ_MSG_SIZE) and two message arguments
// (UKernel.c passes 0 for the second when a message has one).
typedef int (*DynObjHandler)(int nMsg, struct DynObj* pObj, void* pArg, void* pArg2);

// The messages a type's handler takes (nMsg).
typedef enum DynObjMessage {
    DYNOBJ_MSG_SIZE = 1,        // answers the size of the type's object (Kernel_CreateObject)
    DYNOBJ_MSG_INIT = 2,        // sets the object up; pArg is its DynObjSetup (Kernel_CreateObject)
    DYNOBJ_MSG_DRAW = 3,        // draws it (DynObj_RenderDynamicObjects, through
                                // Kernel_BroadcastMessage)
    DYNOBJ_MSG_REMOVE = 4,      // marks it DYNOBJ_REMOVED and gives it up; nothing sends it
    DYNOBJ_MSG_DESTROY = 5,     // it is about to be freed (Kernel_SweepDeadObjects)
    DYNOBJ_MSG_UPDATE = 6,      // the per-frame update; pArg holds the frame time's bits
                                // (DynObj_UpdateDynamicObjects, through Kernel_BroadcastMessage)
    DYNOBJ_MSG_UNSENT_7 = 7,    // the base type answers 1; nothing sends it
    DYNOBJ_MSG_HIT_BY_OBJECT = 8,   // pArg, another object, hit it; nothing sends it
    DYNOBJ_MSG_GET_VALUE = 9,   // answers a value of the object, pArg saying which (DynObjValue); the
                                // actor byte-code asks for it (RPN_RunScript)
    DYNOBJ_MSG_HIT_BY_ACTOR_ID = 10,    // the object whose actor id is pArg hit it; nothing sends it
    DYNOBJ_MSG_GET_HEADING = 11,    // answers which way vDirection points, in whole radians; nothing
                                // sends it
    DYNOBJ_MSG_BALL_HIT = 12    // the ball of player pArg hit it (DynObj_FindBallHit); the base type
                                // does nothing
} DynObjMessage;

// The values DYNOBJ_MSG_GET_VALUE answers, each from the DynObj field of that name.
typedef enum DynObjValue {
    DYNOBJ_VALUE_POINTS = 0,
    DYNOBJ_VALUE_FLOAT = 4,     // fValue, cut to a whole number
    DYNOBJ_VALUE_TYPE = 6,
    DYNOBJ_VALUE_GROUP = 7,
    DYNOBJ_VALUE_KEY = 8
} DynObjValue;

// The types of the course's actors (DynObjDef.nType). Kernel_DownloadActors makes no object of one that
// it hands to a system of its own, or of DYNOBJ_TYPE_IGNORED.
typedef enum DynObjType {
    DYNOBJ_TYPE_BASE = 0,       // the base type, with no behavior of its own (GoDynObjBase.c)
    DYNOBJ_TYPE_TURNING = 2,    // it turns at a steady speed (GoDynObjBase.c)
    DYNOBJ_TYPE_TEE = 5,        // a tee's position, for Ter_ParseTeeActor
    DYNOBJ_TYPE_PIN = 6,        // a pin position: Kernel_DownloadActors hands the actor to
                                // Ter_ParseCupActor, which always answers 0, so no object of
                                // this type is made
    DYNOBJ_TYPE_EMITTER = 7,    // a particle emitter, for FstPart_StartActorEmitter
    DYNOBJ_TYPE_IGNORED = 8,    // freed as it arrives, with nothing read but its type
    DYNOBJ_TYPE_SOUND = 9,      // a sound: Kernel_DownloadActors hands the actor to
                                // Gaud_ActorDownloadCallback, so no object of this type is made
    DYNOBJ_TYPE_BALL_SPOT = 10, // where a Play Now challenge places the ball, for PlayNow_LoadBallSpot
    DYNOBJ_TYPE_ANIMAL = 11,    // an animal (GoAnimalActors.c)
    DYNOBJ_TYPE_FLYBY_CAMERA = 200,     // } the course's cameras, for StaticCam_ParseFlybyCameraActor
    DYNOBJ_TYPE_STATIC_CAMERA = 201     // }   and StaticCam_ParseStaticCameraActor
} DynObjType;

// An object's definition in the course data: its 'tACT' chunk from the chunk's id on
// (Kernel_DownloadActors; TChunkR).
typedef struct DynObjDef {
    s32  nActorId;              // 0x00  the chunk's id -> DynObj.nActorId
    u8   nType;                 // 0x04  its type (DynObj_GetTypeHandler) -> DynObj.nType
    u8   unk5[3];
    f32  aPos[3];               // 0x08  where it stands
    u32  uFlags;                // 0x14  -> DynObj.uFlags (Kernel_InitObjectFromDef)
    u8   nGroup;                // 0x18  -> DynObj.nGroup (Kernel_InitObjectFromDef)
    u8   unk19;
    s16  nUnread;               // 0x1A  -> DynObj.nUnread2
} DynObjDef;
LAYOUT_ASSERT(DynObjDef, 0x1C);

// A turning object's definition (DYNOBJ_TYPE_TURNING): a DynObjDef and its turning speed.
typedef struct DynObjTurningDef {
    DynObjDef base;             // 0x00
    f32  fSpeed;                // 0x1C  degrees a second
} DynObjTurningDef;

// An animal's definition (DYNOBJ_TYPE_ANIMAL; GoAnimalActors.c ActAnimal_Init): a DynObjDef and the
// animal's settings.
typedef struct DynObjAnimalDef {
    DynObjDef base;             // 0x00
    f32  fMaxSpeed;             // 0x1C  yards a second -> DynObjAnimal.fMaxSpeed (and twice it
                                //       fAcceleration)
    f32  fStandingPoseRate;     // 0x20  } -> DynObjAnimal's fields of these names
    f32  fMovingPoseRate;       // 0x24  }
    f32  fMinMoveInterval;      // 0x28  }
    f32  fMoveIntervalRange;    // 0x2C  }
    f32  fMoveDuration;         // 0x30  }
    f32  fRouteStart;           // 0x34  -> DynObjAnimal.fRoutePosition
    f32  fHeightOffset;         // 0x38  -> DynObjAnimal.fHeightOffset, or ANIMAL_NO_HEIGHT_OFFSET
    f32  aAngles[3];            // 0x3C  its pitch, yaw and roll, in degrees
} DynObjAnimalDef;

// DynObjAnimalDef.fHeightOffset: the animal stands at the height of its position or route and never
// follows the ground.
#define ANIMAL_NO_HEIGHT_OFFSET -999.0f

// The stream object an object's model comes from (a view of TStreamData: its +4 is the model).
typedef struct DynObjModelRef {
    u8*  pData;                 // 0x00  TStreamData.pData; an animal's route (a TNetwork) follows
                                //       a 12-byte header in it (ActAnimal_Init)
    struct UObjModel* pModel;   // 0x04  TStreamData.uHandlerData: goes to Object_Init
} DynObjModelRef;

// One stream object an object's 'aRSL' chunk names, found by UKernel.c's Kernel_DownloadActors.
typedef struct DynObjModelEntry {
    u32  uType;                 // 0x0  the stream object's type
    union {
        s32  nId;               // 0x4  its id in the file (0: none) ...
        DynObjModelRef* pRef;   //      ... replaced by the object once it is found
    } u;
} DynObjModelEntry;

// An object's 'aRSL' chunk, laid over the chunk from its id on (TChunkR): the stream objects
// it uses, the first its model.
typedef struct DynObjModel {
    s32  nEntries;              // 0x0  set from the chunk's size
    DynObjModelEntry aEntries[1]; // 0x4  nEntries of them (as many as the chunk holds)
} DynObjModel;

// The byte-code scripts an object runs with RPN_RunScript (DynObjSetup.pScripts): a view of the
// actor's TStreamData, whose aScriptRefs Stream_Progress made pointers.
typedef struct DynObjScripts {
    u8   unk0[0x28];
    u8*  pHitScript;            // 0x28  -> DynObj.pHitScript
    u8*  pReleaseScript;        // 0x2C  -> DynObj.pReleaseScript
    u8*  pUnreadScript;         // 0x30  -> DynObj.pUnreadScript
} DynObjScripts;

// What a type's DYNOBJ_MSG_INIT gets (Kernel_CreateObject asks its handler for the object's size
// first).
typedef struct DynObjSetup {
    DynObjHandler pfnHandler;   // 0x00
    DynObjModel* pModel;        // 0x04
    DynObjDef* pDef;            // 0x08
    DynObjScripts* pScripts;    // 0x0C  NULL: no scripts
} DynObjSetup;

// Two values the byte-code scripts post to objects (Kernel_PostPairByActorId, Kernel_PostPairByGroup,
// Kernel_PostPairByKey), recorded on the object (DynObj.aPairs) or in gKernelOverflowSlots when the
// object's are taken. Nothing reads them back but the test for a free pair.
typedef struct DynObjPair {
    u8   nFirst;                // 0x0  0: the pair is free
    u8   nSecond;               // 0x1
} DynObjPair;

#define DYNOBJ_NUM_PAIRS 4          // the pairs recorded on an object
#define DYNOBJPAIR_NOT_POSTED 126   // an nFirst Kernel_PostPairByActorId does not post

// The upright cylinder around a course object (Ter_AddPatchObjects).
typedef struct UObjMeshBounds {
    f32  vCenter[3];            // 0x00
    f32  fRadius;               // 0x0C
    u8   unk10[0x1C - 0x10];
    f32  fHalfHeight;           // 0x1C
} UObjMeshBounds;

// The header of a mesh's data (UObjMesh.pInfo).
typedef struct UObjMeshInfo {
    s16  nChildren;             // 0x00  how many child meshes it has
    u8   unk2[0x4 - 0x2];
    s32  nCommandWords;         // 0x04  the length of its drawing commands in 4-byte words; 0: it draws
                                //       nothing itself
    u8   unk8[0x24 - 0x8];
    s8   aFlags[0x54 - 0x24];   // 0x24  the mesh's flag bytes, read one at a time
                                //       (Object_GetMeshFlags, GoTerrain.c Ter_GetMeshFlags). Bytes
                                //       0 to 3 of an object's mesh: UOBJMESH_F0_* to UOBJMESH_F3_*
    f32  fMipmapBiasScale;      // 0x54  scales a terrain object's mipmap bias
    f32  vCenter[3];            // 0x58  } its bounding sphere, in model space
    f32  fRadius;               // 0x64  }
    UObjMeshBounds bounds;      // 0x68  a course object's bounds
    s16  nPartType;             // 0x88  the shader object type of its parts
    u8   unk8A[0x8B - 0x8A];
    u8   uDrawFlags;            // 0x8B  UOBJMESH_DRAW_*
    s16  nParts;                // 0x8C  how many parts it has, each with an array set of its own
                                //       (at most UOBJ_NUM_ARRAY_SETS)
    u16  nFrame;                // 0x8E  -> SD_SCommonInitShaderObjectData_Static.nFrame
} UObjMeshInfo;

#define UOBJMESH_DRAW_CONSTANT_ALPHA 1      // drawn with the renderer's constant alpha
#define UOBJMESH_DRAW_NO_Z_WRITE 2          // in the terrain: blended and without depth writes while solid

// UObjMeshInfo.aFlags[0] of an object's mesh.
#define UOBJMESH_F0_ANIMATED   0x01 // it animates: a value goes to its shader each draw (a tree's
                                    // sway, a crowd's or an animal's pose blend)
#define UOBJMESH_F0_POSES      0x02 // with UOBJMESH_F0_ANIMATED, by poses: a child mesh is drawn in
                                    // its place (the crowd, an animal's ANIMAL_POSES_STAND_MOVE)
#define UOBJMESH_F0_CROWD      0x20 // a course object that fades near the camera over the crowd's
                                    // distances (GoTerrain.c Ter_BuildObjectDrawLists)
#define UOBJMESH_F0_NO_FADE    0x40 // a course object that stays solid near the camera instead of
                                    // fading (GoTerrain.c Ter_BuildObjectDrawLists)
// UObjMeshInfo.aFlags[1] of a crowd object's mesh: the crowd around the tee of one tee set, drawn only
// while the view's player plays that set and has the ball on the tee (GoTerrain.c Ter_AddPatchObjects).
#define UOBJMESH_F1_TEE_SET_0  0x01
#define UOBJMESH_F1_TEE_SET_1  0x02
#define UOBJMESH_F1_TEE_SET_2  0x04
#define UOBJMESH_F1_UNUSED_STATE 0x20   // no effect: where it changes between two course objects, the same
                                        // draw flags are set again (GoTerrain.c Ter_DrawObjectList)
// UObjMeshInfo.aFlags[2] of an object's mesh (a terrain patch's ground uses the byte otherwise).
#define UOBJMESH_F2_POSE_KIND0 0x01 // } with UOBJMESH_F0_ANIMATED, the other two kinds of poses:
#define UOBJMESH_F2_POSE_KIND1 0x02 // }   an animal's ANIMAL_POSES_SWING and ANIMAL_POSES_MOVE_CYCLE.
                                    // }   A child mesh is drawn too
#define UOBJMESH_F2_LIT        0x04 // lit by the light set (Object_Render)
// The next four are a course object's or the panorama's (GoTerrain.c).
#define UOBJMESH_F2_NOT_IN_SPLIT_SCREEN 0x08
#define UOBJMESH_F2_NO_FOG     0x20 // the panorama's
#define UOBJMESH_F2_ONE_LOD    0x40 // it has one level of detail
#define UOBJMESH_F2_POST_DRAW  0x80 // drawn after the rest of the view, and only up to
                                    // Ter_TerrainRendererMgr.fDistanceCullFrameYardsSquared
// UObjMeshInfo.aFlags[3] of a course object's mesh: the three kinds of crowd. Kinds 1 and 2 have one
// level of detail, fade as UOBJMESH_F0_CROWD and are drawn with the rest of the view even with
// UOBJMESH_F2_POST_DRAW.
#define UOBJMESH_F3_CROWD_KIND0 0x04
#define UOBJMESH_F3_CROWD_KIND1 0x10
#define UOBJMESH_F3_CROWD_KIND2 0x20
// The same byte, for a UOBJMESH_F0_ANIMATED course object (GoTerrain.c Ter_AnimateObjects).
#define UOBJMESH_F3_MOVES_WHEN_HIT 0x01 // without UOBJMESH_F0_POSES: still until the ball hits it
#define UOBJMESH_F3_TWO_POSES   0x40    // with UOBJMESH_F0_POSES: it has two poses, not four

#define UOBJ_NUM_ARRAY_SETS 4   // array sets in a model, and the most parts a mesh has

// A mesh of a model's tree. The terrain's hole data is one tree (GoTerrain.c,
// Ter_GetMeshNext..Ter_GetHoleModelRoot): the root holds a mesh per patch in its ppChildren[1], a
// patch's ppChildren[0] is its ground and its ppChildren[1] holds its object lists, whose meshes are
// the objects' (Ter_GetObjectListModel).
typedef struct UObjMesh {
    UObjMeshInfo* pInfo;        // 0x00
    u8   unk4[4];
    struct UObjMesh** ppChildren; // 0x08  its child meshes, the last one in the model's data
                                //       first: a terrain mesh's children (Ter_GetMeshChild); an object's mesh
                                //       draws child TObject.nMeshChild instead of itself
                                //       (Object_GetMeshChild)
    struct UObjMesh* pParent;   // 0x0C
    struct UObjMesh* pFirstChild; // 0x10  the same children as a list, in the same order
    struct UObjMesh* pNext;     // 0x14  the next child of its parent
    SD_SShaderObject_Static* pParts; // 0x18  pInfo->nParts of them; NULL: none
    u8   abPartUsed[UOBJ_NUM_ARRAY_SETS];   // 0x1C  part i has something to draw
    void* pList;                // 0x20  } its first part's display list and the list's size
    u32  nListSize;             // 0x24  }
    s32  nDrawPart;             // 0x28  the part drawn (Object_DrawMesh): always 0
} UObjMesh;

// The head of a chunk of a model's data.
typedef struct UObjChunk {
    u32  uTag;                  // 0x0  'ARRA', 'HEAD', ...
    u32  nSize;                 // 0x4  the size of the data after it
} UObjChunk;

// The data of a model's 'HEAD' chunk. The mesh chunks follow it.
typedef struct UObjModelHead {
    s16  nMeshes;               // 0x00  how many meshes the tree has
    u8   unk2[0x70 - 0x2];
} UObjModelHead;

// A model as it is built from stream data (LLObj_CreateModel): its vertex arrays and its mesh tree.
typedef struct UObjModelRoot {
    UObjArraySet aSets[UOBJ_NUM_ARRAY_SETS];    // 0x000
    void* pUnreadData;          // 0x0E0  the data it was made from
    void* pUnsetBlock;          // 0x0E4  always NULL; freed with the model otherwise
    UObjModelHead* pHead;       // 0x0E8
    UObjMesh* pMesh;            // 0x0EC  the mesh tree, which follows this in the same block
} UObjModelRoot;
LAYOUT_ASSERT(UObjModelRoot, 0xF0);

// The most levels of detail a model has.
#define UOBJ_NUM_LODS 3

// A TObject's model (TObject.pModel).
typedef struct UObjModel {
    u8   unk0[0x10];
    UObjModelRoot* pRoot;       // 0x10  its mesh tree and its arrays
    UObjMesh* apLod[UOBJ_NUM_LODS * 2];     // 0x14  its levels of detail, NULL past the last one: the
                                //       first half from the model's data, the second half always NULL
    f32  vUnreadCenter[3];      // 0x2C  its first level of detail's UObjMeshInfo.vCenter
                                //       (Kernel_InitObjectFromDef); not read
    u8   unk38[0x5C - 0x38];
    f32  fRadius;               // 0x5C  its bounding radius: Kernel_InitObjectFromDef copies its first
                                //       level of detail's (UObjMeshInfo.fRadius) here
    u8   unk60[0x7C - 0x60];
} UObjModel;
LAYOUT_ASSERT(UObjModel, 0x7C);

// UObject3D.c: a model made from its stream data, and the recorded display list's start-up and
// shut-down.
UObjModel* Object_CreateModel(u8* pData);
void       Object_InitStateList(void);
void       Object_ShutdownStateList(void);

// LLObj_Gc.c: a model's arrays and mesh tree, built from its stream data and freed.
UObjModelRoot* LLObj_CreateModel(u8* pData, int nUnused);
void LLObj_DestroyModel(UObjModelRoot* pRoot);

// LLObj_Gc.c: a mesh part, through its type's functions. pDesc is what the type makes it from: a
// SD_SCommonInitShaderObjectData_Static, or a SD_SInitShaderObjectData_Grass for the grass.
void ObjPart_Shutdown(SD_SShaderObject_Static* pPart);
void ObjPart_Init(SD_SShaderObject_Static* pPart, UObjArraySet* pSet, int nType, void* pDesc);
void ObjPart_Draw(SD_SShaderObject_Static* pPart);

// UObject.c's object (0x118 bytes, Object_Create allocates one; a DynObj holds one at +0x10): a
// model and the matrices that place it. Object_UpdateO2WComposed33 makes the 3x3 part of its
// mObjToWorld mRotation x mScale; row 3 is the position.
typedef struct TObjectS {
    f32  mRotation[4][4];       // 0x000  identity at setup
    f32  mScale[4][4];          // 0x040  identity at setup; a scale on its diagonal
    f32  mObjToWorld[4][4];     // 0x080  identity at setup; what it is drawn with, [3] the position
                                //        (x, y, z, 1)
    u8   unkC0[0xE4 - 0xC0];
    f32  fRadius;               // 0x0E4  the model's fRadius at setup; nothing reads it
    u8   unkE8[0xF0 - 0xE8];
    UObjModel* pModel;          // 0x0F0  NULL: nothing to draw
    u8   unkF4[4];
    u32  uFlags;                // 0x0F8  TOBJECT_HAS_LODS; the other bits its setup is given are
                                //        never read
    f32  fLodScale;             // 0x0FC  0.5 / the model's fRadius, kept to 0.1..2.5 (0.1 for radius
                                //        0); nothing reads it
    f32  fUnread;               // 0x100  0 at setup; nothing reads it
    s8   nLod;                  // 0x104  the level of detail drawn: an index into pModel->apLod
                                //        (Object_SetLod sets it)
    u8   unk105;
    s16  nUnread;               // 0x106  0 at setup; nothing reads it
    s32  nMeshChild;            // 0x108  0 at setup; the child of its mesh drawn in the mesh's place
                                //        when the mesh's flags ask for one (Object_Render); an
                                //        animal puts its pose here before it is drawn
    f32  fShaderParam;          // 0x10C  0.5 at setup; handed to shader type 3 for a mesh with 0x1
                                //        in flag byte 0 (Object_Render); an animal sets it before it
                                //        is drawn (DynObjAnimal.fPoseBlend)
    u8   unk110[0x118 - 0x110];
} TObject;
LAYOUT_ASSERT(TObject, 0x118);

// TObject.uFlags.
#define TOBJECT_UNREAD_1  0x01  // } set by a dynamic object's setup (DYNOBJ_TOBJECT_FLAGS) and on
#define TOBJECT_UNREAD_10 0x10  // }   GoDynObj.c's ball (TEO_BALL); nothing reads them
#define TOBJECT_HAS_LODS  0x04  // the first four entries of the model's apLod are not all the same. The
                                // fourth is always NULL, so any model with a first level of detail
                                // gets it
#define TOBJECT_UNREAD_40 0x40  // set by a dynamic object's setup (DYNOBJ_HIDE_WITH_FLAG_OUT); nothing
                                // reads it

// A dynamic object (0x16C bytes for the base type; a type may add fields after it).
typedef struct DynObj {
    f32  vDirection[4];         // 0x000  (0, 0, 0, 1) at setup, and nothing changes it; read only for
                                //        DYNOBJ_MSG_GET_HEADING, which nothing sends
    TObject obj;                // 0x010  what is drawn (Object_Init sets it up)
    struct DynObj* pNext;       // 0x128  the next object in UKernel.c's list
    u8   unk12C[0x130 - 0x12C];
    DynObjHandler pfnHandler;   // 0x130  its type's message handler
    s32  nId;                   // 0x134  its id (Kernel_FindObjectById finds it by this), from 1 up;
                                //        DYNOBJ_ID_RELEASED, then DYNOBJ_ID_DEAD once it is given up
    DynObjPair aPairs[DYNOBJ_NUM_PAIRS];    // 0x138  pairs the byte-code scripts posted to it
    u16  nActorId;              // 0x140  its actor chunk's id (DynObjDef.nActorId): the byte-code
                                //        addresses objects by it (Kernel_PostPairByActorId,
                                //        Kernel_QueryActorById), and a ball that hits it passes it
                                //        to the game mode (event.c)
    s16  nHitAmount;            // 0x142  0 at setup, and nothing changes it; read only for
                                //        DYNOBJ_MSG_HIT_BY_OBJECT, which nothing sends
    s16  nPoints;               // 0x144  0 at setup, and nothing changes it (the two hit
                                //        messages, which would, are never sent);
                                //        DYNOBJ_VALUE_POINTS
    u8   nType;                 // 0x146  its type (DynObjDef.nType); DYNOBJ_VALUE_TYPE
    u8   nGroup;                // 0x147  from its definition (Kernel_InitObjectFromDef; 0 for pins
                                //        and sounds): a script posts a pair to every object of a
                                //        group (Kernel_PostPairByGroup); DYNOBJ_VALUE_GROUP
    u8   nKey;                  // 0x148  0 at setup, and nothing changes it: a script posts a pair
                                //        to every object with a key (Kernel_PostPairByKey);
                                //        DYNOBJ_VALUE_KEY
    u8   unk149[3];
    s16  nUnread1;              // 0x14C  0 at setup; nothing reads it
    s16  nUnread2;              // 0x14E  DynObjDef.nUnread (-1 for a pin); nothing reads it
    s32  nUnread3;              // 0x150  0 at setup; nothing reads it
    u32  uFlags;                // 0x154  DYNOBJ_*; from its definition (Kernel_InitObjectFromDef; 0
                                //        for pins and sounds)
    f32  fValue;                // 0x158  0 at setup, and nothing changes it; DYNOBJ_VALUE_FLOAT
    u8*  pHitScript;            // 0x15C  } its byte-code scripts (RPN_RunScript), from its actor's
    u8*  pReleaseScript;        // 0x160  }   stream object: pReleaseScript runs when
    u8*  pUnreadScript;         // 0x164  }   Kernel_ReleaseObject gives it up. pHitScript is run
                                //        }   only by the two hit messages, which nothing sends;
                                //        }   nothing reads pUnreadScript
    s32  nUnread4;              // 0x168  0 at setup; nothing reads it
} DynObj;
LAYOUT_ASSERT(DynObj, 0x16C);

// DynObj.nId of an object that was given up.
#define DYNOBJ_ID_RELEASED 0    // released (Kernel_ReleaseObject)
#define DYNOBJ_ID_DEAD     -1   // the next Kernel_SweepDeadObjects frees it

// DynObj.uFlags. They start as the definition's; the high bits are mostly the object's state.
#define DYNOBJ_INACTIVE           0x00000004 // set up with DYNOBJ_REMOVED
#define DYNOBJ_BALL_CAN_HIT       0x00000008 // the ball can hit it (DynObj_FindBallHit)
#define DYNOBJ_TOBJECT_FLAGS      0x00000080 // its TObject gets TOBJECT_UNREAD_1 | TOBJECT_UNREAD_10
// When DynObjBase_MessageHandler draws the object, the next three change how it is drawn.
#define DYNOBJ_HIDE_WITH_FLAG_OUT 0x00000200 // not drawn while the flagstick is out; its TObject
                                             // also gets TOBJECT_UNREAD_40 at setup
#define DYNOBJ_NO_ZWRITE          0x00000400 // drawn without z-buffer writes; also sets
                                             // DYNOBJ_UNREAD_2000000 at setup
#define DYNOBJ_NO_ALPHA_TEST      0x00000800 // drawn without the alpha test
#define DYNOBJ_UNREAD_1000000     0x01000000 // cleared at setup; nothing else touches it
#define DYNOBJ_UNREAD_2000000     0x02000000 // set at setup with DYNOBJ_NO_ZWRITE; nothing reads it
#define DYNOBJ_REMOVED            0x04000000 // set at setup with DYNOBJ_INACTIVE
                                             // (DYNOBJ_MSG_REMOVE would set it too)
#define DYNOBJ_UNREAD_8000000     0x08000000 // set when a hit takes points off; nothing reads it
#define DYNOBJ_REMOVED_WITH_ALL   0x10000000 // set as all the objects are removed: its release script's
                                             // argument is 0, not 1 (Kernel_ReleaseObject)
// No code sets the next two: only a definition could.
#define DYNOBJ_NO_RELEASE_SCRIPT  0x20000000 // its release script is not run
#define DYNOBJ_COUNTED            0x40000000 // ObjCounter_UncountObject is told when it is freed

// A turning object (DYNOBJ_TYPE_TURNING, GoDynObjBase.c).
typedef struct DynObjTurning {
    DynObj base;                // 0x000
    f32  fSpeed;                // 0x16C  degrees a second
    u8   unk170[0x194 - 0x170];
} DynObjTurning;
LAYOUT_ASSERT(DynObjTurning, 0x194);

// How an animal's pose is animated (DynObjAnimal.nPoseKind), from the UOBJMESH_F0_* and UOBJMESH_F2_*
// flags of its model. A pose is a child mesh, drawn with a blend value (fPoseBlend).
typedef enum AnimalPoseKind {
    ANIMAL_POSES_SWING = 0,         // swings through poses 0 and 1 and back, moving or not
    ANIMAL_POSES_MOVE_CYCLE = 1,    // as ANIMAL_POSES_STAND_MOVE, but a moving animal runs through poses
                                    // ANIMAL_POSE_MOVING to ANIMAL_POSE_LAST_MOVING over and over
    ANIMAL_POSES_STAND_MOVE = 2,    // one pose standing and one moving, each with its blend swinging
    ANIMAL_POSES_BLEND_ONLY = 3,    // no child meshes: only the blend swings
    ANIMAL_POSES_NONE = 4           // not animated, or no model
} AnimalPoseKind;

// DynObjAnimal.nPose and nTargetPose for ANIMAL_POSES_MOVE_CYCLE and ANIMAL_POSES_STAND_MOVE. Poses 1
// and 2 lead from the standing one to the moving one and back.
enum {
    ANIMAL_POSE_STANDING = 0,
    ANIMAL_POSE_MOVING = 3,
    ANIMAL_POSE_LAST_MOVING = 7
};

struct TNetwork;

// An animal (DYNOBJ_TYPE_ANIMAL, GoAnimalActors.c).
typedef struct DynObjAnimal {
    DynObj base;                // 0x000
    f32  fMaxSpeed;             // 0x16C  } its definition's, divided by the route's length when it
                                //        }   has one: routes a second
    f32  fSpeed;                // 0x170  }
    f32  fAcceleration;         // 0x174  } twice fMaxSpeed, a second
    f32  fStandingPoseRate;     // 0x178  how many times a second its blend swings in the standing
                                //        pose (ANIMAL_POSES_SWING and ANIMAL_POSES_BLEND_ONLY: always)
    f32  fMovingPoseRate;       // 0x17C  and in the moving one, or for ANIMAL_POSES_MOVE_CYCLE how many
                                //        times a second it runs through the moving poses
    f32  fMinMoveInterval;      // 0x180  } the seconds from the start of one move to the next: the first
    f32  fMoveIntervalRange;    // 0x184  }   plus a random share of the second
    f32  fMoveDuration;         // 0x188  the seconds a move lasts
    f32  fNextMoveTime;         // 0x18C  seconds to the next move
    f32  fMoveTimeLeft;         // 0x190  seconds left of this move
    f32  fRoutePosition;        // 0x194  how far round its route it is, 0..1
    f32  fHeightOffset;         // 0x198  how high it stands above its position, route or the ground
    f32  fSpinSpeed;            // 0x19C  radians a second, 0 when it isn't spinning: a ball that hits it
                                //        sets it (Physics.c Physics_CheckAnimalHit)
    f32  fSpinAngle;            // 0x1A0  which way it faces while it spins
    s32  nPoseKind;             // 0x1A4  an AnimalPoseKind
    struct TNetwork* pRoute;    // 0x1A8  its nodes in a ring, each one's first link the next; NULL: it
                                //        stays at its definition's position
    u32  nPose;                 // 0x1AC  the pose it is drawn in (-> TObject.nMeshChild)
    u32  nTargetPose;           // 0x1B0  the pose it is heading for
    f32  fPoseBlend;            // 0x1B4  0..1 (-> TObject.fShaderParam)
    u32  nPoseFrames;           // 0x1B8  frames counted for the pose's movement; back to 0 when the pose
                                //        changes
    u8   bMoving;               // 0x1BC  set: it speeds up to fMaxSpeed; else it slows to a stop
    u8   bFollowGround;         // 0x1BD  set when its route's first node with ground under it is
                                //        less than half a yard above the ground (unless its definition
                                //        has ANIMAL_NO_HEIGHT_OFFSET)
    u8   unk1BE[2];
} DynObjAnimal;
LAYOUT_ASSERT(DynObjAnimal, 0x1C0);

// A pair that did not fit on its object (gKernelOverflowSlots).
typedef struct DynObjSlot {
    DynObjPair pair;            // 0x00
    s16  nUnread;               // 0x02  600 when taken; not read
    DynObj* pObj;               // 0x04
    s32  nId;                   // 0x08  the object's id (DynObj.nId)
} DynObjSlot;
LAYOUT_ASSERT(DynObjSlot, 0xC);

#define KERNEL_NUM_OVERFLOW_SLOTS  32
#define KERNEL_OVERFLOW_SLOTS_FULL 0xFFFF   // gKernelOverflowSlotMask when no more are taken: only the
                                            // first 16 slots are used
extern DynObjSlot gKernelOverflowSlots[KERNEL_NUM_OVERFLOW_SLOTS];

// The ids of the 'TEO ' model objects the course and the front end stream.
enum {
    TEO_BALL = 10000,               // the golf ball
    TEO_DIVOT_HOLE = 10001,         // the hole a shot leaves in the grass
    TEO_DIVOT = 10002,              // the turf it throws up
    TEO_SPIN_BALL = 10003,          // the spin display's ball (uiObject.c)
    TEO_TEE = 10004,
    TEO_PITCH_MARK = 10005,
    TEO_TARGET = 10006,             // the target games' targets, one per TargetType (4)
    TEO_TARGET_OVERLAY = 10020,     // what is drawn over those not closed (3)
    TEO_BALL_LOGO = 10030,          // } each player's ball logo, drawn with two models (4 each)
    TEO_BALL_LOGO_SIDE = 10040      // }
};

// A player's tee (DynObj_sDynObjMgr.aTeeMgr): the ball sits on it, and the shot knocks it flying.
typedef struct DynObj_sTeeMgr {
    u8   bActive;               // 0x00  placed or flying, not landed yet
    u8   unk1[0xC - 0x1];
    f32  fHeading;              // 0x0C  which way it flies
    f32  fFlightTime;           // 0x10  seconds since the launch
    u8   unk14[0x20 - 0x14];
    f32  vStart[4];             // 0x20  where DynObj_TeeAdd put it, under the ball (x, y, z, 1)
    f32  vPos[4];               // 0x30  where it is now (in the golfer's hand, STATEFUNC_PreShotUpdate
                                //       fills it)
    f32  vVel[4];               // 0x40  its launch velocity (x, y, z; [3] is y again, never read)
    f32  vAngles[4];            // 0x50  its turn angles (STATEFUNC_PreShotUpdate fills them too)
    f32  vSpin[4];              // 0x60  how far they turn each frame
    u8   bStruck;               // 0x70  the ball was hit off it (DynObj_TeeStruck)
    u8   unk71[0xB4 - 0x71];
    f32  mRotation[4][4];       // 0xB4
    DynObj* pObj;               // 0xF4  its object (TEO_TEE)
    u8   bCreated;              // 0xF8  pObj is made
    u8   bLaunch;               // 0xF9  the next update after the hit launches it
    u8   unkFA[0x104 - 0xFA];
} DynObj_sTeeMgr;
LAYOUT_ASSERT(DynObj_sTeeMgr, 0x104);

// A player's divot (DynObj_sDynObjMgr.aDivotMgr): the turf the shot throws up.
typedef struct DynObj_sDivotMgr {
    u8   bActive;               // 0x00  thrown, not landed yet
    u8   unk1[0xC - 0x1];
    f32  fHeading;              // 0x0C  which way it flies: minus the player's aim
    f32  fFlightTime;           // 0x10  seconds since the launch
    u8   unk14[0x20 - 0x14];
    f32  vStart[4];             // 0x20  where DynObj_DivotAdd put it (x, y, z, 1)
    f32  vPos[4];               // 0x30  where it is now
    f32  vVel[4];               // 0x40  its launch velocity (x, y, z; [3] is y again, never read)
    f32  vAngles[4];            // 0x50  its turn angles
    f32  vSpin[4];              // 0x60  how far they turn each frame
    u8   unk70[0xB0 - 0x70];
    f32  mRotation[4][4];       // 0xB0
    DynObj* pObj;               // 0xF0  its object (TEO_DIVOT)
    u8   bCreated;              // 0xF4  pObj is made
    u8   bLaunch;               // 0xF5  the next update launches it
    u8   unkF6[0x100 - 0xF6];
} DynObj_sDivotMgr;
LAYOUT_ASSERT(DynObj_sDivotMgr, 0x100);

#define DYNOBJ_NUM_BALLS           4    // the players' balls
#define DYNOBJ_NUM_BALL_LOGOS      27   // the logos a ball can have
#define DYNOBJ_NUM_PITCH_MARKS     10
#define DYNOBJ_NUM_TARGET_MODELS   4    // one per TargetType (game.h)
#define DYNOBJ_NUM_TARGET_OVERLAYS 3    // one per TargetType but TARGETTYPE_CLOSED

// GoDynObj.c's state (gpDynObjState, allocated by DynObj_InitModule): each player's tee, divot and
// divot hole, the pitch marks, and the models drawn without an object of their own, which
// DynObj_InitForHole makes from the 'TEO ' objects.
typedef struct DynObj_sDynObjMgr {
    DynObj_sTeeMgr aTeeMgr[NUM_PLAYER_SLOTS]; // 0x000
    DynObj_sDivotMgr aDivotMgr[NUM_PLAYER_SLOTS]; // 0x514
    DynObj* apDivotHole[NUM_PLAYER_SLOTS]; // 0xA14  each player's divot hole, NULL when there is none
    DynObj* apPitchMark[DYNOBJ_NUM_PITCH_MARKS];    // 0xA28  the pitch marks, used in turn ...
    s32  nNextPitchMark;                // 0xA50  ... the next one
    TObject* pBallModel;                // 0xA54  the ball, drawn for every player
    TObject* apBallLogoModel[DYNOBJ_NUM_BALLS];        // 0xA58  } each player's ball logo
    TObject* apBallLogoSideModel[DYNOBJ_NUM_BALLS];    // 0xA68  }
    TObject* apTargetOverlayModel[DYNOBJ_NUM_TARGET_OVERLAYS];  // 0xA78  what is drawn over the target
                                        //        games' targets
    TObject* apTargetModel[DYNOBJ_NUM_TARGET_MODELS];  // 0xA84  the targets, by TargetType
    f32  fTeeSpeed;             // 0xA94  the tee's top launch speed
    f32  fDivotSpeed;           // 0xA98  the divot's top launch speed (at least half of it)
    f32  fTeeTilt;              // 0xA9C  how far from straight up the tee is launched (radians)
    f32  fDivotTilt;            // 0xAA0  and the divot
    f32  fTeeSpin;              // 0xAA4  the range of the tee's random spin, half of it either way
    f32  fDivotSpin;            // 0xAA8  and of the divot's
    f32  fTeeRaise;             // 0xAAC  added to the ball's height for the tee's (negative: down to about
                                //        the ground under a teed ball)
} DynObj_sDynObjMgr;
LAYOUT_ASSERT(DynObj_sDynObjMgr, 0xAB0);

extern DynObj_sDynObjMgr* gpDynObjState;
extern s32  gAltShotPartner[DYNOBJ_NUM_BALLS];      // each player's partner in alternate shot
extern char gGolfBallLogoTextureNames[DYNOBJ_NUM_BALL_LOGOS][SKA_NAME_LENGTH + 1];    // the ball logos'
// the texture on each player's logo models
extern char gGolfBallLogoSlotNames[DYNOBJ_NUM_BALLS][SKA_NAME_LENGTH + 1];
extern f32  gGolfBallScale;                         // the drawn ball's size (1: its model's own)

// UKernel.c's two node pools the objects are made in: an object smaller than a pool's nodes fits it.
#define KERNEL_NUM_POOL_NODES    256    // in each pool
#define KERNEL_SMALL_OBJECT_SIZE 400    // the base type's objects fit
#define KERNEL_LARGE_OBJECT_SIZE 528    // and the turning objects and the animals

#define KERNEL_NO_OBJECT -2             // Kernel_CreateObjectId's answer when it made no object

// UKernel.c's list of the objects, first and last, the last id given out (DynObj.nId), a bit
// mask of the used entries of gKernelOverflowSlots, and the two node pools.
extern DynObj* gKernelFirstObject;
extern DynObj* gKernelLastObject;
extern s32 gKernelLastObjectId;
extern u32 gKernelOverflowSlotMask;
extern MemPoolPtr gKernelSmallObjectPool;
extern MemPoolPtr gKernelLargeObjectPool;

// GoDynObj.c
void DynObj_RegisterStreamClients(void);
void DynObj_UnRegisterStreamClients(void);
void DynObj_InitModule(void);
void DynObj_CloseModule(void);
void DynObj_InitForHole(void);
void DynObj_DeInitForHole(void);
void DynObj_UpdateDynamicObjects(void);
void DynObj_RenderDynamicObjects(int iViewportID);
void DynObj_RenderBalls(int iViewportID);
void DynObj_PitchMarkAdd(f32* pPos, int nPlayer);       // a fast ball that hits something over the
                                                        // green leaves a mark
void DynObj_ShotDivotHoleAdd(f32* pPos, int nPlayer);   // put the player's divot hole at pPos
void DynObj_ShotDivotHoleHide(f32* location, int PlayerID); // and take it away (location unused)
void DynObj_DivotAdd(f32* location, int PlayerID);      // throw the player's divot from location
void DynObj_DivotHide(f32* location, int PlayerID);     // and take it away (location unused)
void DynObj_TeeAdd(f32* location, int PlayerID, u8 bSnap);  // put the player's tee under the ball at
                                                        // location; bSnap: upright at once, unless
                                                        // this call makes it (it keeps its angles)
void DynObj_TeeStruck(int PlayerID);                    // send the player's tee flying
const char* DynObj_GetGolfBallLogoTextureName(int index);
int  DynObj_GetGolfBallLogoIndex(const char* name);     // -1: no such logo
void DynObj_InitModule_Empty(void);
void DynObj_CloseModule_Empty(void);

// UKernel.c
DynObj* Kernel_GetFirstObject(void);                                 // the first object
DynObj* Kernel_FindObjectById(int nId);                              // the object with this id, or NULL
s32  Kernel_CreateObjectId(DynObjSetup* pSetup);                     // a new object's id
void Kernel_SweepDeadObjects(void);                                  // sweeps out the objects given up
void Kernel_ReleaseObject(DynObj* pObj);                             // gives an object up
void Kernel_RemoveAllObjects(void);                                  // frees them all, as a hole closes
void Kernel_InitObjectFromDef(DynObj* pObj, DynObjSetup* pSetup);    // the base type's DYNOBJ_MSG_INIT
// Record a pair (DynObjPair) on every object with this nActorId, nGroup or nKey.
void Kernel_PostPairByActorId(int nActorId, int nFirst, int nSecond);
void Kernel_PostPairByGroup(int nGroup, int nFirst, int nSecond);
void Kernel_PostPairByKey(int nKey, int nFirst, int nSecond);
// Asks the first object with this nActorId for a value (DYNOBJ_MSG_GET_VALUE).
int  Kernel_QueryActorById(int nActorId, uptr nWhat);
// Sends nMsg to every object that is not released.
void Kernel_BroadcastMessage(int nMsg, void* pArg, void* pArg2);
void Kernel_InitModule(void);
void Kernel_CloseModule(void);
void Kernel_InitModules_Empty(void);
void Kernel_CloseModules_Empty(void);

// UObject.c. A dynamic object passes its object part (&DynObj.obj).
void Object_Init(TObject* pObject, UObjModel* pModel, u32 Flags);
TObject* Object_Create(UObjModel* pModel);
void Object_Free(TObject* pObj);
void Object_Destroy(TObject* xpObject_p);
void Object_Draw(TObject* pObj);

// UNetwork.c
// The 3x3 parts of rows 0..2 of pObject's mObjToWorld become mRotation x mScale; its position row
// mObjToWorld[3] is left alone.
void Object_UpdateO2WComposed33(TObject* pObject);

// GoDynObjBase.c
int  DynObjBase_MessageHandler(int nMsg, DynObj* pObj, void* pArg, void* pArg2);
DynObjHandler DynObj_GetTypeHandler(int nType);

// GoDynObjTypes.c: the handlers of DYNOBJ_TYPE_PIN and DYNOBJ_TYPE_SOUND.
int  DynObjPin_MessageHandler(int nMsg, DynObj* pObj, void* pArg, void* pArg2);
int  DynObjSound_MessageHandler(int nMsg, DynObj* pObj, void* pArg, void* pArg2);

// GoAnimalActors.c: the animals' handler.
int  ActAnimal_MessageHandler(int nMsg, DynObj* pObj, void* pArg, void* pArg2);

// How a mesh, a terrain patch or an object is drawn against the view (LLObj_GetMeshClipMethod never
// answers DC_CLIP_UNTESTED). The drawing code turns GX clipping on only for DC_CLIP_PARTLY_IN_VIEW.
typedef enum DC_EClippingMethod {
    DC_CLIP_PARTLY_IN_VIEW = 0, // crosses the view's edge: drawn with GX clipping
    DC_CLIP_UNTESTED = 1,       // drawn without GX clipping: a character not wholly in view (CharRend.c),
                                // and GoTerrain.c's patch in object-test mode, which nothing turns on
    DC_CLIP_IN_VIEW = 2,        // wholly in view: drawn without GX clipping
    DC_CLIP_OUT_OF_VIEW = 3     // not drawn
} DC_EClippingMethod;

struct RC_SRenderCtx;
// LLObj_Gc.c: how a mesh is clipped against the camera (DC_EClippingMethod).
int  LLObj_GetMeshClipMethod(UObjMesh* pMesh, struct RC_SRenderCtx* pRenderCtx, f32 fDist, f32 fHalfFovTan,
                             f32 fScale);

// DynObjBallHit.c
void DynObj_GetBoundingSphere(DynObj* pObj, f32* pCenter, f32* pRadius);
u8   DynObj_FindBallHit(int nPlayer, f32* pTo, f32* pFrom, f32* pHit, f32* pNormal, DynObj** ppObj);

#endif
