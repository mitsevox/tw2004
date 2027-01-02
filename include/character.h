// character.h: the golfer's character object, the animated golfer on screen, its skeleton and
// animation state, and the functions that take one. Player.pCharacterAnim points at the player's.

#ifndef CHARACTER_H
#define CHARACTER_H

#include "engine.h"
#include "lldyntex.h"

typedef struct TSKALibrary TSKALibrary;     // skalib.c

// skalib.c: the clips for an animation group, emotion, club class and key.
void** SKALIB_FindClips(TSKALibrary* pLib, int nGroup, int nEmotion, int nClub, int nKey, s32* pCount,
                        u32* pFlags, u32** ppUsed, s32* pFirst);
// What it sets in *pFlags when the clips it finds are a fallback.
#define SKALIB_NO_CLIPS      0x1        // none for the group or club class, or for the emotion and the
                                        // neutral one
#define SKALIB_NO_KEY_CLIPS  0x2        // none for the key

// A link of an IK chain: one bone.
typedef struct TIKBone {
    u8   uFlags;                // 0x00  TIKBONE_KEPT
    u8   nBone;                 // 0x01  the model's bone index (SKEL_GetBoneIDSwapIfLefty)
    u8   unk2[2];
    f32  fTurnShare;            // 0x04  the share of each turn toward the target it takes
                                //       (SKEL_ItterateIKChain); a link at 0 never turns, and gets no IK
                                //       rotation (SKEL_InitIKChain, SKEL_SetIKChainRotations)
    s32  nLockedAxis;           // 0x08  an axis (0-2) its turns never go about, -1 none
    f32  fUnread1;              // 0x0C  } copied from the chain's setup; not read
    f32  fUnread2;              // 0x10  }
    s8   nPrev;                 // 0x14  the link before it in the chain, -1 for the first
    u8   unk15[3];
    f32  qRot[4];               // 0x18  from the link before it (quaternion)
    f32  vOffset[4];            // 0x28  from the link before it
    f32  qKeptRot[4];           // 0x38  } with TIKBONE_KEPT, its qRot and vOffset from the chain's set-up:
    f32  vKeptOffset[4];        // 0x48  }   SKEL_TransformIKChainFromBones poses it from these
    f32  vTurn[4];              // 0x58  the turn added up by SKEL_ItterateIKChain, as a vector (axis * angle)
    u8   unk68[0x78 - 0x68];
} TIKBone;
LAYOUT_ASSERT(TIKBone, 0x78);

// TIKBone.uFlags bit.
#define TIKBONE_KEPT  0x1       // its bone hangs from one before the chain's first (a club on the model's
                                // first bone): its place on the link before it is kept
                                // (SKEL_InitIKChain)

// An IK chain of a skeleton (TIKSkeleton.pChains).
typedef struct TIKChain {
    s8   nLinks;                // 0x00
    u8   unk1[3];
    TIKBone* pLinks;            // 0x04
    f32  vEnd[4];               // 0x08  its last link's position
    s32  nMaxIterations;        // 0x18  } SKEL_SolveIKChain: at most this many iterations,
    f32  fTolerance;            // 0x1C  }   stopping once the miss is below this
} TIKChain;
LAYOUT_ASSERT(TIKChain, 0x20);

// An IK link's setup: what SKEL_CreateIKChain copies into a TIKBone.
typedef struct TIKLinkParams {
    s32  nBone;                 // 0x00  a bone id (SKEL_GetBoneIDSwapIfLefty gives its index)
    f32  fTurnShare;            // 0x04  } copied to the TIKBone's fields of the same names
    s32  nLockedAxis;           // 0x08  }
    f32  fUnread1;              // 0x0C  }
    f32  fUnread2;              // 0x10  }
} TIKLinkParams;
LAYOUT_ASSERT(TIKLinkParams, 0x14);

// An IK chain's setup: what SKEL_CreateIKChain builds a TIKChain from.
typedef struct TIKChainParams {
    TIKLinkParams* pLinks;      // 0x00
    s32  nLinks;                // 0x04
    s32  nMaxIterations;        // 0x08  } TIKChain's nMaxIterations and fTolerance
    f32  fTolerance;            // 0x0C  }
} TIKChainParams;
LAYOUT_ASSERT(TIKChainParams, 0x10);

// A bone's pose in a model (TSkeleton.pPoses, SkinModel.pPoses).
typedef struct BonePose {
    f32  qRot[4];               // 0x00  its rotation (quaternion)
    f32  vPos[4];               // 0x10  its position (SKEL_TranslateIKChainY moves its y)
} BonePose;
LAYOUT_ASSERT(BonePose, 0x20);

#define SKEL_MAX_BONES  128     // bones a model or a pose can have: its bit arrays have a bit for each

// The pose of a skeleton: a pose per bone, and bit arrays that say which bones it is for.
typedef struct TSkeletonState {
    u32      aRotBits[4];       // 0x000  bones the pose gives a rotation (BitArray_TestBit tests them)
    u32      aPosBits[4];       // 0x010  bones it gives a position
    u32      aPosBlendBits[4];  // 0x020  } SKEL_BlendPoses blends a bone's position and rotation only
    u32      aRotBlendBits[4];  // 0x030  }   where both poses have its bit here
    BonePose aBones[SKEL_MAX_BONES];    // 0x040
} TSkeletonState;
LAYOUT_ASSERT(TSkeletonState, 0x1040);

#define SKELPOSE_NUM_MORPHS  20     // morphs in a block: its bits and weights
#define SKELPOSE_NUM_BLOCKS  3

typedef struct SkelPoseBlock {
    u32  aBits[1];              // 0x00  a bit per morph: the pose sets its weight
    u8   unk4[4];
    f32  aMorphWeights[SKELPOSE_NUM_MORPHS];   // 0x08
} SkelPoseBlock;
LAYOUT_ASSERT(SkelPoseBlock, 0x58);

// The pose of a face: how strongly each morph is applied, and a skeleton's pose.
typedef struct SkelPose1 {
    u8   unk0[4];
    SkelPoseBlock aBlocks[SKELPOSE_NUM_BLOCKS];   // 0x004
    TSkeletonState pose;        // 0x10C
} SkelPose1;
LAYOUT_ASSERT(SkelPose1, 0x114C);

void SKN_BlendMorphWeights(SkelPose1* pA, SkelPose1* pB, SkelPose1* pOut, f32 fWeight);  // Skin.c

// A golfer's swing IK (TSkeleton.pIKSkeleton): its two chains, the first from the root up the spine and
// right arm to the club head, the second the left arm, and how strongly their solution is applied (the
// IK weight, 0..1).
typedef struct TIKSkeleton {
    s32  nUnread;               // 0x0000  set to 0 by SKEL_CreateIKSkeleton; not read
    s32  nChains;               // 0x0004
    TIKChainParams* pUnreadChainParams; // 0x0008  the chains' setups (TIKInit.pChainParams)
    TIKChain* pChains;          // 0x000C
    u32  aIKBones[4];           // 0x0010  a bit per bone (128) the IK turns (SKEL_InitIKChain sets
                                //         them, SKEL_ResetIKChain clears them)
    f32  (*pIKRots)[4];         // 0x0020  the IK rotation (quaternion) per bone
    f32  (*pWeightedRots)[4];   // 0x0024  pIKRots scaled down by the IK weight (SKEL_WeightIKChain)
    f32  (*pUsedRots)[4];       // 0x0028  pIKRots at an IK weight of 0 or 1, otherwise
                                //         pWeightedRots (SKEL_SetIKSolutionWeight)
    struct TSkeletonAnimation* pClip; // 0x002C  its clip (Character_SetupForShot); cleared before and after
                                //         Character_AlignCharacterForShotImpact's animation update
    TSkeletonState pose;        // 0x0030  (Character_SetupForShot passes it to SKEL_UpdateState)
    f32  fIKWeight;             // 0x1070  SKEL_SetIKSolutionWeight
    f32  fIKBlendLeft;          // 0x1074  } the IK weight's blend: time left (negative while
    f32  fIKBlendTime;          // 0x1078  }   blending in) and its length (SKEL_RelaxIK,
                                //         SKEL_TransitionIK; SKEL_PostTransformIKSkeleton runs it)
    f32  qLeftHandFromGrip[4];  // 0x107C  the left wrist's rotation from the grip's (quaternion;
                                //         SKEL_SaveLeftHandGrip)
    f32  vLeftHandFromGrip[4];  // 0x108C  and its place on the grip, turned by the grip's rotation: the IK
                                //         target of the second chain (SKEL_PostTransformIKSkeleton)
    f32  fHipRaiseMax;          // 0x109C  } how far the hips may go up and down
    f32  fHipLowerMax;          // 0x10A0  }   (SKEL_AdjustHipHeight)
    f32  vHipOffset[4];         // 0x10A4  the hips' offset (y only; SKEL_AdjustHipHeight)
    f32  vHipOffsetWeighted[4]; // 0x10B4  vHipOffset scaled by the IK weight (added to the root
                                //         bone's position)
    f32  fHipOffsetWeight;      // 0x10C4  the IK weight; at 0 SKEL_TransformBones leaves the hips where they
                                //         are
    f32  fRootLinkHeight;       // 0x10C8  } set up by SKEL_InitIKSkeleton: the first link's offset
    f32  fHipFollow;            // 0x10CC  }   height; the share of the height miss the hips take (0.025)
    f32  fUnread;               // 0x10D0  0.05 from SKEL_InitIKSkeleton; not read
    f32  qShoulderRot[4];       // 0x10D4  the extra right-shoulder rotation (quaternion;
                                //         SKEL_SetExtraRightShoulderRotation)
    s32  nShoulderFrames;       // 0x10E4  frames it is still put on (Swing.c sets 4;
                                //         SKEL_PreTransformIKSkeleton puts it on,
                                //         SKEL_PostTransformIKSkeleton counts down)
    f32  aLegBendAxes[2][4];    // 0x10E8  per leg, the last good one, for when the new one can't be worked
                                //         out (Character_IKLegToGround)
    u8   aUnreadArmBones[4];    // 0x1108  the indexes of the left shoulder and upper arm, then the
                                //         right ones (SKEL_CreateIKSkeleton)
    u8   unk110C[0x112C - 0x110C];
    s32  nUnreadClubClass;      // 0x112C  } the character's club class and clip key the IK was
    s32  nUnreadClipKey;        // 0x1130  }   set up for (Character_SetupForShot; -1 at first)
} TIKSkeleton;
LAYOUT_ASSERT(TIKSkeleton, 0x1134);

// A bone of a character's model (TSkeleton.pBones).
typedef struct TBone {
    u64  uId;                   // 0x00  its name's 8 bytes (SKEL_GetBoneIDFromNameID finds a bone by it)
    s8   nParent;               // 0x08  its parent bone (DynChain_Create walks a chain down by it)
    u8   unk9[3];
    f32  qLocalRot[4];          // 0x0C  relative to its parent (quaternion)
    f32  vLocalPos[4];          // 0x1C  relative to its parent; the first bone's (SKEL_BONE_ORIGIN) is the
                                //       character's position (Character_SetPosition)
    u8   unk2C[0x30 - 0x2C];
} TBone;
LAYOUT_ASSERT(TBone, 0x30);

// A model's trouser chains, three to a leg, by the side of the leg they hang on: TSkeleton.apPantChains'
// order, and DynChain.nIndex.
typedef enum DynChainPant {
    DYNCHAIN_PANT_RIGHT_BACK,
    DYNCHAIN_PANT_RIGHT_FRONT,
    DYNCHAIN_PANT_RIGHT_OUTSIDE,
    DYNCHAIN_PANT_LEFT_BACK,
    DYNCHAIN_PANT_LEFT_FRONT,
    DYNCHAIN_PANT_LEFT_OUTSIDE,
    DYNCHAIN_NUM_PANTS
} DynChainPant;

#define DYNCHAIN_NUM_SLEEVES        6   // the right sleeve's three, then the left one's
#define DYNCHAIN_FIRST_LEFT_SLEEVE  3

#define SKEL_NUM_BONE_IDS  0x59     // the entries of gSkelBoneNames before its NULL
#define SKEL_NO_BONE       0xFF     // the index SKEL_GetBoneIDIndex gives for a bone the model lacks

// A character's model: its bones.
typedef struct TSkeleton {
    s32       nBones;           // 0x000
    TBone*    pBones;           // 0x004
    f32     (*pMatrices)[4][4]; // 0x008  one per bone (SKEL_GetBoneIDIndex gives a bone's index); row 3 is its
                                //        position
    f32       fLeftFootLen;     // 0x00C  } lengths Character_UpdateTestPoints sets the foot points out
    f32       fRightFootLen;    // 0x010  }   by along the leg bones' axes when the skin has no
                                //        aFootPoints (SKEL_LoadFromMem reads them)
    u32       aRotUpdateBits[4]; // 0x014  } a bit per bone: SKEL_TransformBones works out a bone's
                                 //        }   rotation only where the first is set and its
    u32       aPosUpdateBits[4]; // 0x024  }   position only where the second is, then sets them all
    BonePose* pPoses;           // 0x034  one per bone; freed with the model
    TIKSkeleton* pIKSkeleton;   // 0x038
    u8        aBoneIndex[SKEL_NUM_BONE_IDS]; // 0x03C  each bone id's index
                                //        (SKEL_GetBoneIDIndex), or SKEL_NO_BONE;
                                //        SKEL_GenerateBoneLookupTable fills it in by name
    u8        aSwapIndex[SKEL_NUM_BONE_IDS]; // 0x095  by bone index, the index SKEL_GetBoneIDSwapIfLefty
                                //        gives while bLeftHanded is set
                                //        (SKEL_GenerateLeftHandedTable: itself, or the other bone
                                //        of a pair)
    u8        bLeftHanded;      // 0x0EE  Character_IsLeftHanded (set by SKEL_LoadFromMem and
                                //        Character_SetLeftHanded)
    u8        unkEF;
    struct DynChain* pPonytailChain;    // 0x0F0  } the bones that swing on their own, each NULL
    struct DynChain* pRightChestChain;  // 0x0F4  }   when the model has no such bone; destroyed
    struct DynChain* pLeftChestChain;   // 0x0F8  }   with the model
    struct DynChain* apPantChains[DYNCHAIN_NUM_PANTS];      // 0x0FC  }
    struct DynChain* apSleeveChains[DYNCHAIN_NUM_SLEEVES];  // 0x114  }
    f32       fChestSwing;      // 0x12C  } from the CHR object's header (Character_CreateFromMem):
    f32       fPonytailStiffness; // 0x130  }   how far the chest may swing, 0 not at all; how strongly
    f32       fPantWindEffect;  // 0x134  }   the ponytail is pulled to its posed place; how much the
    f32       fUnread;          // 0x138  }   wind sways the trousers and how far down the sleeves
    f32       fSleeveBend;      // 0x13C  }   bend, as shares
    f32       aBoneScales[SKEL_MAX_BONES][3]; // 0x140  per bone, a factor for each axis: reset to 1 by
                                //        SKEL_ResetBoneScales, multiplied by SKEL_ScaleBone
    f32       qRightShoulderRest[4]; // 0x740  } rotations (quaternions) SKEL_InitHalfJoints fills in
    f32       qLeftShoulderRest[4]; // 0x750  }
    BonePose* pSkinPoses;       // 0x760  the skin's bone poses, only tested: SKEL_UpdateSkinningMatrix does
                                //        nothing unless this and the next two are set
    f32     (*pWorld2Bone)[4][4]; // 0x764  the default world-to-bone matrices
    f32     (*pSkinMatrices)[4][4]; // 0x768  a matrix per bone, made from pWorld2Bone
                                    //        (SKEL_UpdateSkinningMatrix)
    s32       nSkinMatrices;    // 0x76C  the matrices in pSkinMatrices
} TSkeleton;
LAYOUT_ASSERT(TSkeleton, 0x770);

// ---- bones that swing on their own (DynChain.c) ----------------------------------------------

// What a chain is, and so how it moves.
typedef enum TDynChainTypeT {
    DYNCHAIN_TAIL = 0,          // a ponytail: trails behind the head
    DYNCHAIN_CHEST = 1,         // one side of the chest: falls and springs back
    DYNCHAIN_PANT = 2,          // one side of a trouser leg: sways in the wind
    DYNCHAIN_SLEEVE = 3         // part of a sleeve: bends down, and sways in the wind
} TDynChainTypeT;

// A bone of a chain.
typedef struct DynChainLink {
    f32  fLength;               // 0x00  a tail's: to its parent bone as the link was set up; 0.5 for the rest
    f32  vPosition[4];          // 0x04  where a chest bone's tip is
    f32  vUnreadLastPosition[4]; // 0x14  vPosition as the last update left it
    f32  vVelocity[4];          // 0x24  how far a chest bone's tip moves in an update
    f32  vToNext[4];            // 0x34  from a tail's bone to its next one, before they move
    f32  qBoneRotation[4];      // 0x44  a trouser leg's or sleeve's: the bone's local rotation without the
                                //       sway
    f32  qUnreadLastBoneRotation[4];    // 0x54  qBoneRotation after a tail's last update
    f32  vBonePosition[4];      // 0x64  where the last update put a tail's bone (the top one's: where it was
                                //       as the link was set up)
    f32  vUnreadLastBonePosition[4];    // 0x74  vBonePosition after a tail's last update
    s32  nBone;                 // 0x84
    s32  nParent;               // 0x88  its bone's parent
    f32  fUnreadLag;            // 0x8C  how far a chest bone's tip was from its place
} DynChainLink;
LAYOUT_ASSERT(DynChainLink, 0x90);

// A bone and the ones below it, swinging on their own.
typedef struct DynChain {
    s32  nBone;                 // 0x00  the top bone
    s32  nLinks;                // 0x04
    DynChainLink* pLinks;       // 0x08
    s32  nType;                 // 0x0C  a TDynChainTypeT
    s32  nIndex;                // 0x10  which of the model's chains of its type it is
    s32  nFrame;                // 0x14  the updates it has had (DynChain_CalcSwaySpeed's clock)
    s32  nSwayTicks;            // 0x18  the time its sway has run, in ticks of 1 / (60 * FRAME_RATE)
                                //       second at full speed
    u8   bReset;                // 0x1C  set up the links again on the next update
    u8   unk1D[3];
} DynChain;
LAYOUT_ASSERT(DynChain, 0x20);

#define DYNCHAIN_MAX_PANT_LINKS  3      // the links of a trouser chain the settings have waves for

// How the links of a trouser chain sway about one axis, by sine waves: one entry per link.
typedef struct DynChainSway {
    f32  aSizes[DYNCHAIN_MAX_PANT_LINKS];   // 0x00  in degrees
    f32  aPeriods[DYNCHAIN_MAX_PANT_LINKS]; // 0x0C  in seconds
    f32  aPhases[DYNCHAIN_MAX_PANT_LINKS];  // 0x18  in turns
    f32  aOffsets[DYNCHAIN_MAX_PANT_LINKS]; // 0x24  added to the wave, in degrees
} DynChainSway;
LAYOUT_ASSERT(DynChainSway, 0x30);

#define DYNCHAIN_MAX_WIND_SPEED  35.0f  // the wind, in mph, that the fStorm settings are for

// The wind direction the trouser chains sway by (DynChainVars_t.nFixedWindDirection): the wind's own, or
// one in the model's root space. Any other value is toward -z.
typedef enum DynChainWindDirection {
    DYNCHAIN_WIND_ACTUAL = 0,
    DYNCHAIN_WIND_POSITIVE_X = 2,
    DYNCHAIN_WIND_POSITIVE_Z = 3,
    DYNCHAIN_WIND_NEGATIVE_X = 4
} DynChainWindDirection;

// The chains' settings (gpDynChainVars), as DynChain_Init sets them: nothing changes them. The size and
// speed settings are shares of a sway's full size and speed.
typedef struct DynChainVars_t {
    DynChainSway aPantAxisSways[2];     // 0x00  the turns about two axes of the parent bone: [0] about x for
                                //       the back and front chains and z for the outside ones, [1] about
                                //       the other of the two
    f32  fSleeveSwaySize;       // 0x60  in degrees
    f32  fSleeveSwayPeriod;     // 0x64  in seconds
    f32  fSleeveMaxBend;        // 0x68  how far down a sleeve bends at most, in degrees
    f32  fSleeveAxisMix;        // 0x6C  how much a sleeve also sways in the plane of it and its upper
                                //       arm, against 1 across that plane
    f32  fSleeveBendRange;      // 0x70  how far its parent's pitch may be from gDynChainSleeveAngles
                                //       before the sleeve no longer bends, in degrees
    f32  fUnread;               // 0x74
    f32  fUpwindSize;           // 0x78  } of a trouser chain that faces into the wind (1 when it
    f32  fUpwindSpeed;          // 0x7C  }   faces the way it blows and fPantWindEffect is 1)
    f32  fCalmSize;             // 0x80  } in no wind and at DYNCHAIN_MAX_WIND_SPEED (1 at nMidWindSpeed)
    f32  fStormSize;            // 0x84  }
    f32  fCalmSpeed;            // 0x88  }
    f32  fStormSpeed;           // 0x8C  }
    f32  fGustDrop;             // 0x90  how much of its speed the sway loses between gusts
    f32  fCalmGustBase;         // 0x94  } what the gusts' waves are added to, in no wind and at
    f32  fStormGustBase;        // 0x98  }   DYNCHAIN_MAX_WIND_SPEED
    s32  aPantSways[DYNCHAIN_NUM_PANTS];    // 0x9C  whether each trouser chain sways
    s32  nFixedWindDirection;   // 0xB4  a DynChainWindDirection, always DYNCHAIN_WIND_ACTUAL
    s32  nFixedWindSpeed;       // 0xB8  always -1: the wind's
    s32  nMidWindSpeed;         // 0xBC  the wind, in mph, a sway has its full size and speed in
} DynChainVars_t;
LAYOUT_ASSERT(DynChainVars_t, 0xC0);

void  DynChain_Init(void);
void  DynChain_InitIG_Empty(void);
void  DynChain_Shutdown(void);
DynChain* DynChain_Create(TSkeleton* pModel, int nBone, s32 nType, s32 nIndex);
void  DynChain_Destroy(DynChain* pChain);
void  DynChain_Reset(DynChain* pChain, TSkeleton* pModel);
void  DynChain_Update(TSkeleton* pModel, DynChain* pChain, f32 fDelta);

// The bone names, by bone id (the first is empty, and a NULL follows the last);
// SKEL_GenerateBoneLookupTable finds the model's bones by them. The model loader (SKEL_LoadFromMem) copies
// the first 8 bytes of SKEL_BONE_GBALL1's name into each bone it adds as the bone's uId.
extern char* gSkelBoneNames[SKEL_NUM_BONE_IDS + 1];
// Bone ids: indexes into gSkelBoneNames, named for their entry. R and L are the golfer's right and left.
typedef enum ReferencedBoneID {
    SKEL_BONE_ORIGIN = 0,       // the model's first bone: where the character stands and faces
    SKEL_BONE_ROOT = 0x1,       // the hips
    // the center of gravity, the waist and the spine
    SKEL_BONE_CTRGRAV = 0x2, SKEL_BONE_WAIST, SKEL_BONE_S1, SKEL_BONE_S2, SKEL_BONE_S3,
    SKEL_BONE_S4, SKEL_BONE_S5,
    SKEL_BONE_NECK = 0x9, SKEL_BONE_HEAD,
    // a ponytail, from its top
    SKEL_BONE_TAIL1 = 0xB, SKEL_BONE_TAIL2, SKEL_BONE_TAIL3, SKEL_BONE_TAIL4,
    SKEL_BONE_SKULL = 0xF,
    // the right arm: collarbone, shoulder, upper arm, elbow, forearm, wrist
    SKEL_BONE_RCOLR = 0x10, SKEL_BONE_RSHLD, SKEL_BONE_RBICTWST,
    SKEL_BONE_RELB, SKEL_BONE_R4RM, SKEL_BONE_RWRST,
    // its other fingers, index finger and thumb
    SKEL_BONE_RF1 = 0x16, SKEL_BONE_RF2, SKEL_BONE_RF3,
    SKEL_BONE_RI1, SKEL_BONE_RI2, SKEL_BONE_RI3,
    SKEL_BONE_RT1, SKEL_BONE_RT2, SKEL_BONE_RT3,
    // its sleeve
    SKEL_BONE_RSLVBJNT = 0x1F, SKEL_BONE_RSLVFJNT, SKEL_BONE_RSLVHJNT,
    SKEL_BONE_RSHLDDEF = 0x22,  // its half joint (SKEL_SetHalfJoint)
    // the left arm, the same way
    SKEL_BONE_LCOLR = 0x23, SKEL_BONE_LSHLD, SKEL_BONE_LBICTWST,
    SKEL_BONE_LELB, SKEL_BONE_L4RM, SKEL_BONE_LWRST,
    SKEL_BONE_LF1 = 0x29, SKEL_BONE_LF2, SKEL_BONE_LF3,
    SKEL_BONE_LI1, SKEL_BONE_LI2, SKEL_BONE_LI3,
    SKEL_BONE_LT1, SKEL_BONE_LT2, SKEL_BONE_LT3,
    SKEL_BONE_LSLVBJNT = 0x32, SKEL_BONE_LSLVFJNT, SKEL_BONE_LSLVHJNT, SKEL_BONE_LSHLDDEF,
    // the right leg: hip, thigh, knee, ankle, toe
    SKEL_BONE_RHIP = 0x36, SKEL_BONE_RTHITWST, SKEL_BONE_RKNEE, SKEL_BONE_RANKL, SKEL_BONE_RTOE,
    // its trouser leg: outside, back and front
    SKEL_BONE_ROPNT1 = 0x3B, SKEL_BONE_ROPNT2, SKEL_BONE_ROPNT3,
    SKEL_BONE_RBPNT1, SKEL_BONE_RBPNT2, SKEL_BONE_RBPNT3,
    SKEL_BONE_RFPNT1, SKEL_BONE_RFPNT2, SKEL_BONE_RFPNT3,
    // the left leg, the same way
    SKEL_BONE_LHIP = 0x44, SKEL_BONE_LTHITWST, SKEL_BONE_LKNEE, SKEL_BONE_LANKL, SKEL_BONE_LTOE,
    SKEL_BONE_LOPNT1 = 0x49, SKEL_BONE_LOPNT2, SKEL_BONE_LOPNT3,
    SKEL_BONE_LBPNT1, SKEL_BONE_LBPNT2, SKEL_BONE_LBPNT3,
    SKEL_BONE_LFPNT1, SKEL_BONE_LFPNT2, SKEL_BONE_LFPNT3,
    SKEL_BONE_IGDRIVER = 0x52,  // the club bone, gripped; a club skin's bones start at it
    SKEL_BONE_CLUBHEAD = 0x53,  // its club head
    SKEL_BONE_GBALL1 = 0x54,    // the ball in the golfer's hand
    SKEL_BONE_TAIL5 = 0x55, SKEL_BONE_TAIL6,
    // the chest
    SKEL_BONE_RBOOB = 0x57, SKEL_BONE_LBOOB
} ReferencedBoneID;
// Skeleton.c: the names of the club models' bones ("IGDriver", "IGputter", "IGiron3", "IGiron7",
// "IGwedge"); SKEL_GenerateBoneLookupTable makes the first bone with one of them, of those no bone id
// matches, the model's SKEL_BONE_IGDRIVER.
#define SKEL_NUM_CLUB_BONE_NAMES  5
extern char* gSkelClubBoneNames[SKEL_NUM_CLUB_BONE_NAMES];
extern struct TCharacter* gSkelIKCharacter;  // Skeleton.c: the character the IK was last set up for
extern u8 gSkelPantBones[DYNCHAIN_NUM_PANTS];       // Skeleton.c: the top bone's id of each trouser chain
extern u8 gSkelSleeveBones[DYNCHAIN_NUM_SLEEVES];   // Skeleton.c: and of each sleeve chain

// A clip: a skeletal animation, kept as this header and its data, whose blocks follow it in the order
// SKA_LoadFromMem goes through them. Its rotations are Euler angles in two frame streams, one with 16
// bits per angle and one with 8 bits per angle off a base angle; a bone that does not turn during the
// clip has one fixed rotation instead.
typedef struct TSkeletonAnimation {
    u32    uFlags;              // 0x00  SKA_*
    s32    n8BitBytes;          // 0x04  bytes at p8BitFrames
    u8     unk08[2];
    s16    b16BitFrames;        // 0x0A  it has the 16-bit frame stream
    s16    nFrames;             // 0x0C
    s16    nLastFrame;          // 0x0E
    f32    fFrameTime;          // 0x10  the time from one frame to the next
    u8     unk14[4];
    f32    fDuration;           // 0x18
    s32    nTracks;             // 0x1C  one per bone
    u8     unk20[8];
    s16    nExtraBytes;         // 0x28  } bytes of each 16-bit frame copied out when it is decoded from
    s16    nExtraOffset;        // 0x2A  }   ARAM, and where they start; the copy is not read
    s32    nTrackBytes;         // 0x2C  bytes at pTracks
    u32    nBytes;              // 0x30  the clip's size
    u8     unk34[2];
    s16    b8BitFrames;         // 0x36  it has the 8-bit frame stream
    s32    n16BitBytes;         // 0x38  bytes at p16BitFrames
    s32    nBaseAngleBytes;     // 0x3C  bytes at pBaseAngles
    s32    nFixedRotBytes;      // 0x40  bytes at pFixedRots
    u8     unk44[4];
    s16    nTags;               // 0x48  entries in pTags
    u8     unk4A[2];
    s32    nKeyBytes;           // 0x4C  bytes at pKeys
    s32    nRangeBytes;         // 0x50  bytes at pRanges
    s32    nFrameDataBytes;     // 0x54  bytes from pFrameData to the morph library
    s32    n8BitBones;          // 0x58  bones an 8-bit frame turns
    s32    n16BitBones;         // 0x5C  bones a 16-bit frame turns
    s32    nFixedBones;         // 0x60  bones pFixedRots turns
    s32    nMtaLibBytes;        // 0x64  the size of its own morph library, 0 none
    u8     unk68[0x80 - 0x68];
    f32    vEndOffset[3];       // 0x80  where the golfer ends up, in bone 0's space
                                //       (Character_GetEndOfAnimationPosition)
    s16    n16BitStride;        // 0x8C  halfwords per 16-bit frame
    s16    n8BitStride;         // 0x8E  bytes per 8-bit frame
    u64    uClubBoneId;         // 0x90  the club the clip is for, one of gClubBoneIds
    u8     unk98[8];
    char   szName[0x20];        // 0xA0
    void*  pMemory;             // 0xC0  what SKA_Free frees: the clip, or the buffer it is aligned in
    u8*    pTracksEnd;          // 0xC4  just past the last track
    u8*    pFrameData;          // 0xC8  the same: the fixed rotations and base angles start at the next
                                //       16-byte boundary
    f32    fSwingArcFraction;   // 0xCC  how far along its swing profile's arc the last SKA_Update was,
                                //       0..1 (a clip with a profile only)
    struct ClipTrack* pTracks;  // 0xD0
    struct TSKATag* pTags;      // 0xD4  its tags
    struct TSwingProfile* pSwingProfile; // 0xD8  a swing's, NULL in other clips
    u8*    p16BitFrames;        // 0xDC  } the frame streams (ARAM addresses with SKA_IN_ARAM, as are
    u16*   pBaseAngles;         // 0xE0  }   pRanges and pKeys); pBaseAngles: what the 8-bit angles are
    u8*    p8BitFrames;         // 0xE4  }   taken from, three angles a bone
    u16*   pFixedRots;          // 0xE8  the fixed rotations, three angles a bone
    f32*   pRanges;             // 0xEC  ClipTrack.aRange of each track with CLIPTRACK_HAS_KEYS, in order
    u16*   pKeys;               // 0xF0  and ClipTrack.pKeys
    struct MtaLib* pMtaLib;     // 0xF4  its own morph library, NULL none
    u32*   p8BitAxes;           // 0xF8  } two bits a bone: which angles the 8-bit and the 16-bit frames
    u32*   p16BitAxes;          // 0xFC  }   hold for it (SKAAXIS_*)
} TSkeletonAnimation;
LAYOUT_ASSERT(TSkeletonAnimation, 0x100);

// TSkeletonAnimation.uFlags bits.
#define SKA_HAS_SWING_PROFILE  2        // a swing profile follows its tags
#define SKA_IN_ARAM            4        // its frames, ranges and keys are in ARAM
#define SKA_CLUB_IN_HAND       0x10     // the club hangs from the hand, not from SKEL_BONE_ORIGIN
                                        // (Character_UpdateClubAttachment)

// Which angles a bone's frames hold, for the two bits a bone has in p8BitAxes and p16BitAxes.
#define SKAAXIS_ALL    0        // yaw, pitch and roll
#define SKAAXIS_YAW    1
#define SKAAXIS_ROLL   2
#define SKAAXIS_PITCH  3

// One of a clip's tracks: what it does with one bone.
typedef struct ClipTrack {
    u32  uFlags;                // 0x0  CLIPTRACK_*
    u32  unk4;                  // 0x4
    f32* aRange;                // 0x8  min and max of x, y and z, which the keys are scaled between
    u16* pKeys;                 // 0xC  the bone's position in each frame, three u16s, NULL none
} ClipTrack;
LAYOUT_ASSERT(ClipTrack, 0x10);

// ClipTrack.uFlags bits. A track with neither of the first two is skipped.
#define CLIPTRACK_FIXED_ROT    4        // the bone's rotation is a fixed one
#define CLIPTRACK_FRAME_ROT    8        // its rotation comes from the frames:
#define CLIPTRACK_8BIT         0x20     // from the 8-bit ones (clear: from the 16-bit ones)
#define CLIPTRACK_HAS_KEYS     0x10     // it has keys for the bone's position

void SKA_Free(TSkeletonAnimation* pSKA);        // SKA.c

// ska_shared.c
struct TSwingProfileFrame;
TSkeletonAnimation* SKA_LoadFromMem(u8* pData, u32* iSize, u32 align);   // makes a clip read from disc ready
void SKA_SwapClip(u8* pData);                   // } the same in two steps, for a clip that is copied between
TSkeletonAnimation* SKA_PatchMemory(TSkeletonAnimation* pSKA, u32 uAram);    // } them, its frames to uAram
void SKA_Update(struct TCharacter* pChar, TSkeletonAnimation* pSKA, TSkeletonState* pPose, u32* aBits,
                f32 fTime);                     // poses pPose from a clip at fTime
int  SKA_SampleSwingProfile(TSkeletonAnimation* pSKA, struct TSwingProfileFrame* pOut, f32 fTime);
void SKA_SetLeftHanded(u8 bLeftHanded);         // whether the clips posed from now on are mirrored
void SKA_BlendQuat(f32* qFrom, f32* qTo, f32* qOut, f32 fBlend);
void SKA_BlendVec3(f32* vFrom, f32* vTo, f32* vOut, f32 fBlend);
void BitArray_MergeArrayWithOr(u32* sourceArray1, u32* sourceArray2, u32* destArray, u32 numBits);

typedef struct TSKABlendData TSKABlendData;

void SKALIB_InitModule(void);                 // skalib.c
void SKALIB_CloseModule(void);             // skalib.c
void MtaLib_InitModule(void);                 // mtalib.c
void AnimBlender_InitModule(void);            // AnimBlender.c
void SKALIB_FreeLibrary(TSKALibrary* pLib);  // skalib.c
void SKALIB_ReleaseBank(int nSlot);     // skalib.c
void MtaLib_CloseModule(void);                 // mtalib.c
void AnimBlender_CloseModule(void);           // AnimBlender.c
void SKALIB_RegisterStreamClients(void);      // skalib.c
void SKALIB_UnregisterStreamClients(void);    // skalib.c
void MtaLib_Register(void);                   // mtalib.c
void MtaLib_Unregister(void);                 // mtalib.c

int  MtaLib_ApplyToPose(struct TCharacter* pChar, struct MtaLib* pLib, SkelPose1* pPose, f32 fTime);
// TSKABlendData.nType.
#define SKABLENDTYPE_CHANNEL     0      // a channel: plays one animation
#define SKABLENDTYPE_BLENDER     1      // a blender: blends its two children

// TSKABlendData.nFormat: what its pose holds.
#define SKABLENDFORMAT_SKELETON  0      // a TSkeletonState, posed from skeletal clips
#define SKABLENDFORMAT_MORPHS    1      // a SkelPose1, posed from morph libraries

#define SKABLENDER_NUM_CHILDREN  2

// The function a blender blends its children's poses into its own with (SKABlender_BlendLinear).
typedef void (*SKABlendFn)(TSKABlendData* pNode, TSkeleton* pModel, f32 fTime);

// A node of a blend tree: what a character's skeleton, or its face, is playing and how the animations are
// blended. The root is always a blender (TCharacter.blend and morphBlend). Its pool gives a node only the
// fields its type has: a channel a whole TSKAChannel, a node of neither type none of the union.
struct TSKABlendData {
    s32  bPooled;               // 0x00  it came from a pool, and goes back there
    s32  nType;                 // 0x04  SKABLENDTYPE_*
    s32  nFormat;               // 0x08  SKABLENDFORMAT_*
    u8   bFreeASAP;             // 0x0C  give it back as soon as it has ended
    u8   unkD[3];
    f32  fStart;                // 0x10  } when it plays, on the player's clock; a blender's are its
    f32  fEnd;                  // 0x14  }   children's earliest start and latest end
    f32  fWeight;               // 0x18  its share of its parent's pose, 0..1
    struct TSkeletonState* pPose; // 0x1C
    union {
        struct {
            SKABlendFn pfnBlend;                                // 0x20
            TSKABlendData* apChild[SKABLENDER_NUM_CHILDREN];    // 0x24  NULL none
        } blender;
        struct {
            void* pAnim;        // 0x20  a TSkeletonAnimation or an MtaLib, by nFormat
            f32   fFrom;        // 0x24  } the part of it that plays, stretched over fStart to fEnd
            f32   fTo;          // 0x28  }
        } channel;
    } u;
};
LAYOUT_ASSERT(TSKABlendData, 0x2C);

// A channel node.
typedef struct TSKAChannel {
    TSKABlendData node;         // 0x00
    f32  fUnreadLocalTime;      // 0x2C  the time in the animation it was last posed at; not read
    s32  nUnread;               // 0x30  only ever set to 0
} TSKAChannel;
LAYOUT_ASSERT(TSKAChannel, 0x34);

// How an animation is added to a blend tree.
typedef struct TSKABlendInfo {
    f32  fFrom;                 // 0x00  } the part of it that plays
    f32  fTo;                   // 0x04  }
    f32  fTagTime;              // 0x08  a moment in it to match up with the last one's
    f32  fStart;                // 0x0C  } when it plays, on the player's clock
    f32  fEnd;                  // 0x10  }
    f32  fOffset;               // 0x14  what its start was moved by
} TSKABlendInfo;
LAYOUT_ASSERT(TSKABlendInfo, 0x18);

// AnimBlender.c: the blend trees.
extern MemPoolPtr gpSKAChannelPool;     // } the nodes, by type
extern MemPoolPtr gpSKABlenderPool;     // }
extern MemPoolPtr gpSKABlendDataPool;   // }   (neither channel nor blender)
extern MemPoolPtr gpSkelPosePool;       // } the poses, by format
extern MemPoolPtr gpMorphPosePool;      // }
void SKABlendData_Init(TSKABlendData** ppNode, int nType, int nFormat, SKABlendFn pfnBlend,
                       int bFreeASAP);  // sets up an empty node, from a pool when *ppNode is NULL
void SKABlendData_Shutdown(TSKABlendData** ppNode, u8 bFreeAnims);  // gives back a tree, and with
                                        // bFreeAnims the animations it plays
void SKABlender_AddBlenderData(struct TCharacter* pChar, TSKABlendData* pNew, TSKABlendData** ppNode,
                               TSKABlendInfo* pInfo, SKABlendFn pfnBlend, int bFreeASAP);
void SKAChannel_SetChannel(TSKABlendData* pNode, TSKABlendData* pNew, void* pAnim, f32 fWeight);
void SKABlender_SetBlender(TSKABlendData* pNode, SKABlendFn pfnBlend, f32 fWeight);
void SKABlender_Update(struct TCharacter* pChar, TSKABlendData* pNode, TSkeleton* pModel, f32 fTime);
f32  SKABlender_GetEndTime(TSKABlendData* pNode);
void SKABlender_BlendLinear(TSKABlendData* pNode, TSkeleton* pModel, f32 fTime);
f32  SKABlender_GetTagTime(TSKABlendData* pNode, u64 tag);         // a tag's time in its clip, 0 none
void SKABlender_ClampT1(TSKABlendData* pNode, struct TSKATime* pTime, f32 fTime);   // ends a tree early
u8   SKABlender_IsNotSingleSKA(TSKABlendData* pNode);               // it does not play exactly one animation
u8   SKABlender_HasClip(TSKABlendData* pNode, void* pClip);         // it plays this clip
u8   SKABlender_HasMtaLib(TSKABlendData* pNode, void* pLib);        // it plays this morph library
void SKABlender_ClearMorph(TSKABlendData* pNode, s32 nMorph);       // its poses leave this morph alone

#define SWINGPROFILE_NUM_FRAMES  20

// Where a swing is at one moment of its backswing, and how the downswing would start from there.
typedef struct TSwingProfileFrame {
    f32  fUnread1;              // 0x00
    f32  fDownswingTime;        // 0x04  the time in the clip its downswing starts at
    f32  fUnread2;              // 0x08
    f32  fDownswingLag;         // 0x0C  how much later than the change to the downswing that is
    f32  fUnread3;              // 0x10
    f32  fArcLen;               // 0x14  how far the swing has come, out of the last frame's
} TSwingProfileFrame;
LAYOUT_ASSERT(TSwingProfileFrame, 0x18);

// A swing clip's profile: its backswing from fStartTime to fEndTime in the clip, in evenly spaced frames.
typedef struct TSwingProfile {
    u8   unk0[4];
    f32  fFrameTime;            // 0x04  the time from one frame to the next
    f32  fStartTime;            // 0x08
    f32  fEndTime;              // 0x0C
    TSwingProfileFrame aFrames[SWINGPROFILE_NUM_FRAMES];    // 0x10
} TSwingProfile;
LAYOUT_ASSERT(TSwingProfile, 0x1F0);

// What happens at a tag (TSKATag.uId, and its place in TCharacter.aTags). A swing clip lists these three
// first and in this order, so SKATAG_BALL_HIT also finds its tag in TSkeletonAnimation.pTags.
typedef enum SKATagT {
    SKATAG_SWING_START = 0,     // the backswing starts
    SKATAG_SWING_TOP = 1,       // the top of the backswing
    SKATAG_BALL_HIT = 2,        // the club meets the ball
    SKATAG_BALL_RELEASED = 3,   // the ball leaves the golfer's hand: dropped, put on the tee or thrown
    SKATAG_BALL_PICKED_UP = 4,  // the golfer has taken the ball out of the cup
    SKATAG_SHAKE_FIRST = 5,     // } the moments the camera shakes at (CameraController_Idle): ten tags, each
    SKATAG_SHAKE_LAST = 14,     // } shaking it once
    SKATAG_GRASS_START = 16,    // } the golfer lets grass fall to see the wind: from the first to the
    SKATAG_GRASS_STOP = 17,     // } second
    SKATAG_NUM = 18
} SKATagT;

// One of a clip's tags: a moment something happens at.
typedef struct TSKATag {
    u32  uId;                   // 0x0  SKATagT
    f32  fTime;                 // 0x4
    u8   unk8[8];
} TSKATag;
LAYOUT_ASSERT(TSKATag, 0x10);

#define CHARACTER_NUM_EXPANDED_FRAMES  4
#define CHARACTER_EXPANDED_FRAME_BYTES 0x890  // the size of each one's buffer

// The points of a golfer tested against the ground (TCharacter.aTestPoints). A left-hander's feet are
// swapped, as its bones are (SKEL_GetBoneIDSwapIfLefty).
typedef enum CharacterTestPoint {
    TESTPOINT_RTOE = 0,         // } under the toe bones
    TESTPOINT_LTOE = 1,         // }
    TESTPOINT_RANKLE = 2,       // } the heels, set out from the ankle bones
    TESTPOINT_LANKLE = 3,       // }
    TESTPOINT_CLUB = 4,         // a point of the club (CharSkinSet.aClubPoints)
    CHARACTER_NUM_TEST_POINTS = 5
} CharacterTestPoint;
#define CHARACTER_NUM_FOOT_POINTS  4    // those of the feet, the first four

// A frame of a clip, decoded into a rotation (quaternion) for each bone the clip turns. Each character
// keeps the last few it was posed from (TCharacter.aExpandedFrames).
typedef struct TExpandedFrame {
    s32   nFrame;               // 0x00  -1 none
    TSkeletonAnimation* pClip;  // 0x04
    f32 (*pRots)[4];            // 0x08  the buffer
    f32 (*pFixedRots)[4];       // 0x0C  } the rotations in it: the clip's fixed ones, then the 8-bit
    f32 (*p8BitRots)[4];        // 0x10  }   frame's and the 16-bit frame's
    f32 (*p16BitRots)[4];       // 0x14  }
    u8*   pExtra;               // 0x18  after them, the clip's nExtraBytes; not read
} TExpandedFrame;
LAYOUT_ASSERT(TExpandedFrame, 0x1C);

#define SKATIME_NUM_ENTRIES  10

// An entry of an animation player's list, which nothing uses.
typedef struct AnimPlayerEntry {
    struct AnimPlayerEntry* pNext;  // 0x00
    struct AnimPlayerEntry* pPrev;  // 0x04
    u8    unk8[0x18 - 0x8];
} AnimPlayerEntry;
LAYOUT_ASSERT(AnimPlayerEntry, 0x18);

// TSKATime.uFlags bits. Nothing sets those marked "unused".
#define SKATIME_HELD      0x1       // the time does not move
#define SKATIME_PAUSED    0x2       // held once the frame is posed (SKATime_Pause)
#define SKATIME_AT_END    0x4       // the last update reached an end
#define SKATIME_EASE_IN   0x8       // unused: speeding up from a stop, over fEaseTime
#define SKATIME_EASE_OUT  0x10      // unused: slowing down, to fEaseFloor or a stop
#define SKATIME_PINGPONG  0x20      // unused: at an end, turn round instead of starting over
#define SKATIME_BACKWARD  0x40      // the time runs backward
#define SKATIME_HELD_FOR  0x80      // unused: held until fHoldTime runs out
#define SKATIME_REWIND    0x100     // unused: after the last play, go back to time 0
#define SKATIME_UNREAD_200  0x200   // the clip picked is a fallback for the group, style or club; not read
#define SKATIME_UNREAD_400  0x400   // or for the key; not read (both set by Character_PickClip)
#define SKATIME_UNUSED_800  0x800   // unused: nothing tests it, but it is kept when a clip starts
#define SKATIME_WRAPPED   0x1000    // the last update started over from the other end

// An animation player: the clock a blend tree plays by, which runs from the tree's start to its end.
typedef struct TSKATime {
    s32   nUnread1;             // 0x00  only ever set to 0
    s32   uFlags;               // 0x04  SKATIME_*
    s32   nPlays;               // 0x08  plays left; it stops when none is, and negative plays on forever
    s32   nTransitionState;     // 0x0C  } the animation state to change to when fTime reaches
    f32   fTransitionTime;      // 0x10  }   fTransitionTime (CharacterState_SetTransition), 0 none
    f32   fTimeScale;           // 0x14  how fast it runs, 1 normally
    f32   fTime;                // 0x18
    f32   fStart;               // 0x1C  } the tree's
    f32   fEnd;                 // 0x20  }
    f32   fEaseTime;            // 0x24  } easing in or out (SKATIME_EASE_IN, SKATIME_EASE_OUT): it runs at
    f32   fEase;                // 0x28  }   fEase / fEaseTime of its speed
    f32   fEaseFloor;           // 0x2C  the lowest fEase easing out
    f32   fHoldTime;            // 0x30  the time left with SKATIME_HELD_FOR
    f32   fIdleClock;           // 0x34  } SKATime_Idle: how long the golfer has stood still, and the time
    f32   fIdleCenter;          // 0x38  }   the sway starts from
    s32   nUnread2;             // 0x3C  } only ever set to 0
    s32   nUnread3;             // 0x40  }
    struct AnimPlayerEntry* pUnreadFirstEntry;      // 0x44  } the list
    AnimPlayerEntry aEntries[SKATIME_NUM_ENTRIES];  // 0x48  }
} TSKATime;
LAYOUT_ASSERT(TSKATime, 0x138);

// AnimBlender.c
void SKATime_Init(TSKATime* pTime);
void SKATime_Update(TSKATime* pTime, TSKABlendData* pBlender, f32 dt);      // moves its time on by dt
void SKATime_Idle(struct TCharacter* pChar, int nPlayer, TSKATime* pTime, TSKABlendData* pBlender, f32 dt);
void SKATime_Pause(TSKATime* pTime);
void SKATime_UnPause(TSKATime* pTime);
void SKATime_SetTime(TSKATime* pTime, f32 fTime);               // fTime may be an ANIMTIME_*
void SKATime_SetTimeScale(TSKATime* pTime, f32 scale);          // char.c

// What Character_CreateFromMem hands the skeleton loader (SKEL_LoadFromMem) for a golfer's model:
// gIKInit, or gIKInitSplit in split screen.
typedef struct TIKInit {
    TIKChainParams* pChainParams;   // 0x0  one per chain (SKEL_CreateIKSkeleton)
    s32   nChains;              // 0x4
} TIKInit;
LAYOUT_ASSERT(TIKInit, 0x8);

extern TIKInit gIKInit;
extern TIKInit gIKInitSplit;
extern TIKChainParams gIKChainParams[2];       // gIKInit's chains
extern TIKChainParams gIKChainParamsSplit[2];  // gIKInitSplit's chains

// The kinds of club (TCharacter.nClubClass): each has its own clips and its own club model.
typedef enum ClubClass {
    CLUBCLASS_DRIVER = 0,
    CLUBCLASS_FAIRWAY_WOOD = 1,     // clip lookups use the driver's clips
    CLUBCLASS_PUTTER = 2,
    CLUBCLASS_IRON_3 = 3,
    CLUBCLASS_IRON_7 = 4,
    CLUBCLASS_WEDGE = 5,
    CLUBCLASS_NUM = 6
} ClubClass;

// Per club class, how far back from the ball the golfer stands (x, y, z: Character_SetupForShot).
extern f32 gClubStanceOffsets[CLUBCLASS_NUM][3];

// The body states (TCharacter.nTargetState, nCurState): what the golfer is doing, each playing one
// clip group or more (CharacterState_UpdateSKAState).
typedef enum CharacterAnimStateE {
    CHARANIM_NONE = 0,
    CHARANIM_PRESHOT = 1,           // the pre-shot routine, then CHARANIM_STAND
    CHARANIM_STAND = 2,             // standing behind the ball, held at the end of the clip before
    CHARANIM_STAND_TO_ADDRESS = 3,  // stepping up to the ball, then CHARANIM_ADDRESS
    CHARANIM_ADDRESS_TO_STAND = 4,  // stepping away from it, then CHARANIM_STAND
    CHARANIM_ADDRESS = 5,           // over the ball: the idle clips and fidgets
    CHARANIM_BACKSWING = 6,
    CHARANIM_DOWNSWING = 7,         // the downswing and follow-through, then CHARANIM_HOLD_END
    CHARANIM_HOLD_END = 8,          // holding the clip's last pose with a small sway (SKATime_Idle)
    CHARANIM_REACTION = 9,          // reacting to how the shot turned out
    CHARANIM_DROP_BALL = 10,        // dropping a new ball
    CHARANIM_TAP_IN = 11,           // the conceded tap-in
    CHARANIM_REMOVE_BALL = 12,      // taking the ball out of the hole
    CHARANIM_IGNORED = 13,          // CharacterState_SetSKAState ignores a change to it
    CHARANIM_WATCH_BALL = 14        // watching the ball fly, then CHARANIM_HOLD_END
} CharacterAnimStateE;

// The clip groups of the animation library (TSKALibrary.aGroups) that the body states play.
typedef enum eIGSkaStates {
    IGSKA_SWING = 0,
    IGSKA_PRESHOT = 1,
    IGSKA_AMBIENT_IDLE = 2,         // the idle played 8 to 10 times before IGSKA_IDLE
    IGSKA_IDLE = 3,
    IGSKA_FIDGET = 4,
    IGSKA_REACTION = 5,
    IGSKA_REMOVE_BALL = 6,
    IGSKA_ADDRESS_TO_STAND = 7,
    IGSKA_STAND_TO_ADDRESS = 8,
    IGSKA_TAP_IN = 9,
    IGSKA_REACTION_2 = 10,          // a putt's POSTSHOTANIM_EARLY_GOOD and _BAD reactions
    IGSKA_WATCH_BALL = 11,
    IGSKA_DROP_BALL = 14,
    IGSKA_TEE_PRESHOT = 16,         // a second pre-shot routine, on the tee only
    IGSKA_SUPER_SWING = 18,         // the replay's special swing (GolfCamera_ChooseSuperSwing)
    IGSKA_CUSTOM_ANIMS = 20,        // a pool: the clips a created golfer's custom animations are taken from
                                    // (SKALIB_SetLeafClipsByName)
    IGSKA_NUM = 21
} eIGSkaStates;

// The same for the front end's characters, whose files hold other clips.
typedef enum eFESkaStates {
    FESKA_DISPLAY = 0,              // the golfer on the menus other than create-a-player
    FESKA_IDLE = 1,                 // } the create-a-player screen's idle clips, by the camera's idle
    FESKA_IDLE_2 = 7,               // }   state: CRAP_CAMERA_IDLE, CRAP_CAMERA_IDLE_2 and
    FESKA_FACE_IDLE = 11,           // }   CRAP_CAMERA_FACE
    FESKA_CLOSE_UP_IDLE = 8         // its idle clips while it shows a club or the ball
} eFESkaStates;

// A golfer's emotion (TCharacter.nEmotion): the animation library keeps clips for each.
typedef enum eSkaEmotionState {
    SKAEMOTION_NONE = -1,           // no clip starts; nothing sets it
    SKAEMOTION_NEUTRAL = 0,         // used where an emotion has no clips of its own
    SKAEMOTION_VERY_BAD = 1,
    SKAEMOTION_BAD = 2,
    SKAEMOTION_BAD_2 = 3,
    SKAEMOTION_BAD_3 = 4,
    SKAEMOTION_GOOD = 5,
    SKAEMOTION_VERY_GOOD = 6,
    SKAEMOTION_BEST = 7,
    SKAEMOTION_NUM = 8
} eSkaEmotionState;

// The morph states (TCharacter.nMorphTargetState, nMorphCurState): what the morph player plays.
typedef enum CharMorphState {
    CHARMORPH_NONE = 0,
    CHARMORPH_RANDOM_0 = 1,         // } a random library of the 'MAL ' bank's group 0, 1 or 2, over
    CHARMORPH_RANDOM_1 = 2,         // }   and over, while the golfer swings
    CHARMORPH_RANDOM_2 = 3,         // }   (no code asks for 1 or 2)
    CHARMORPH_CLIP = 4,             // the body clip's own library (TSkeletonAnimation.pMtaLib)
    CHARMORPH_ENDED = 5             // that library has reached its end
} CharMorphState;

// TCharacter.uSKAFlags and uMorphFlags: a state change is waiting for the next update.
#define CHARSTATE_CHANGE_WAITING  0x1

// Times that stand for a place in the clip, the blend tree or the animation player.
#define ANIMTIME_END             (-10000.0f)  // the end
#define ANIMTIME_NOW             (-20000.0f)  // the player's time now
#define ANIMTIME_START           (-30000.0f)  // the start
#define ANIMTIME_BACKSWING_END   (-40000.0f)  // } the end and start of the backswing (TSwingProfile)
#define ANIMTIME_BACKSWING_START (-50000.0f)  // }
#define ANIMTIME_SWING_TOP       (-70000.0f)  // where its downswing starts (swingTop.fDownswingTime)
#define ANIMTIME_HALFWAY_TO_HIT  (-90000.0f)  // halfway from the backswing's end to the ball hit

// TCharacter.nPlayer of a character that is no player's: the skeletal objects ('SKLO'), such as the flag.
#define CHARACTER_NO_PLAYER 1000

// What TCharacter.pNeverSet would point at.
typedef struct CharNeverSet {
    u8    unk0[0x2C];
    u32   uValue;               // 0x2C  6 is tested for
} CharNeverSet;

// A character: a golfer, or another skinned model such as the flag.
typedef struct TCharacter {
    s32   nIndex;               // 0x000  its entry in gCharacters (Character_Add)
    s32   nPlayer;              // 0x004  the player it belongs to (PLR_CreatePlayer), -1 none yet, or
                                //        CHARACTER_NO_PLAYER
    u32   uId;                  // 0x008  the id of the 'SKLO' object it was built from
                                //        (SkeletalObject_StreamCallback); SkeletalObject_FindObject
                                //        finds it by this
    s32   nGolferId;            // 0x00C  its golfer's id (Character_CreateFromMem; its texture
                                //        file is numbered nGolferId + 1;
                                //        CREATED_GOLFER_MODEL_* are the created golfers)
    u32   uCharFlags;           // 0x010  CHARACTER_*
    f32   fNearestCamDist;      // 0x014  the nearest its hips (SKEL_BONE_ROOT) came to a camera since the
                                //        last update (Character_ClipTest): a character that is not a
                                //        golfer is not animated when that is too far to be drawn
    s32   uSKAFlags;            // 0x018  CHARSTATE_CHANGE_WAITING, for the body's state
    s32   nTargetState;         // 0x01C  } the body state wanted and the one playing
    s32   nCurState;            // 0x020  }   (CharacterAnimStateE)
    s8    nAmbientFidgets;      // 0x024  } counters the idle update
    s8    nIdleFidgets;         // 0x025  }   (CharacterState_UpdateFidgetState) runs down: the
                                //        ambient idle's, then the idle's
    s8    bFidgeting;           // 0x026  1 while a fidget (IGSKA_FIDGET) plays
    u8    unk27;
    s32   uMorphFlags;          // 0x028  CHARSTATE_CHANGE_WAITING, for the face's state
    s32   nMorphTargetState;    // 0x02C  } the face's state wanted and the one playing
    s32   nMorphCurState;       // 0x030  }   (CharMorphState)
    s32   nSlot;                // 0x034  the animation slot it uses (skalib); the CrAP camera's shot names
                                //        get an 'f' in front when it is 1
    TSkeleton* pSkeleton;       // 0x038
    struct Skin* pSkin;         // 0x03C  its body's skin (Skin.c), the first of apSkins
    s32   nCourseLights;        // 0x040  entries in pCourseLights
    struct LightParams* pCourseLights; // 0x044  its light settings, by course, then LIGHTPARAMS_*
                                //        (CharacterRender_GetLightEntry); freed with it (Character_Free)
    s32   nTexBankSlot;         // 0x048  always -1: a texture bank slot (LLTexGrp.c) Character_Free
                                //        would free
    u8*   pTexData;             // 0x04C  where the textures start in its CHR object, after the slider
                                //        definitions (Character_LoadTextures reads them from here)
    TX_STextureGroup* pBank;    // 0x050  &texBank once its textures are loaded (Character_LoadTextures);
                                //        LLDynTex.c is given this field's address (DynTexLoadInfoT)
    s32   hFile;                // 0x054  its open texture file (Character_LoadTextures), -1 none
    s32   nTexFileBase;         // 0x058  } from its CHR object's texture header (Character_LoadTextures):
                                //        where its textures start in the texture file (LLDynTex.c)
    s32   nUnreadPaletteBase;   // 0x05C  } 0 without palettes; not read
    struct DynTexGroupT* pDynTex;   // 0x060  the one of apDynTex a texture load fills (the load callbacks)
    struct DynTexGroupT* apDynTex[2];   // 0x064  } its dynamic texture groups, taken from the pool
    s8    aDynTexSlot[2];       // 0x06C  } gCharDynTexPool, and their entries there (-1 once given back)
    u8    unk6E[2];
    s32   nDynTex;              // 0x070  how many of apDynTex it takes
    s32   nCurDynTex;           // 0x074  the one of apDynTex shown (the menu golfer loads the other one
                                //        and Character_ExecuteTextureSwapFE switches)
    TX_STextureGroup texBank;             // 0x078  its textures (Character_LoadTextures)
    TX_STextureGroupTexture* pTexEntries; // 0x0A8  } texBank's tables, freed by Character_FreeTextures
    s32   nTexEntries;          // 0x0AC  how many textures pTexEntries holds
    TX_STextureGroupCLUT* pPalettes; // 0x0B0  }
    s32   nPalettes;            // 0x0B4  how many palettes pPalettes holds
    TX_STextureGroupTextureExtra* pGXObjs; // 0x0B8  } the textures' GX objects
    TX_STextureGroupCLUTExtra* pGXTluts;   // 0x0BC  } the GX palette objects (allocated a byte per palette)
    struct Skin* apSkins[1 + CLUBCLASS_NUM];    // 0x0C0  its skins: the body's, then its clubs'
                                //        (Character_GolferStreamCallbackIG)
    s32   nSkins;               // 0x0DC
    u8    bTexLoaded;           // 0x0E0  its textures are in: set by Character_EndLoadTexturesCallbackIG,
                                //        cleared by CharacterTex_ReleasePoolEntries
    char  szTexFile[0x164 - 0xE1];  // 0x0E1  its texture file's name, opened into hFile
                                //        (Character_LoadTextures)
    TSKATime anim;              // 0x164  plays its skeleton's blend tree (blend)
    TSKATime morphAnim;         // 0x29C  plays its face's (morphBlend)
    s32   nUnreadLibOffset;     // 0x3D4  the bytes of its CHR object before the animation library; not read
    TSKALibrary* pLib;          // 0x3D8  its animation library
    struct ClipRecord* pRecords;    // 0x3DC  records for its merged library (skalib)
    TSKABlendData morphBlend;   // 0x3E0  the root of morphAnim's blend tree
    TSKABlendData blend;        // 0x40C  the root of its blend tree
    s32   nGroup;               // 0x438  the clip group CharacterState_AddSKABlendData last added
    TExpandedFrame aExpandedFrames[CHARACTER_NUM_EXPANDED_FRAMES];  // 0x43C
    struct { u32 bSet; f32 fTime; u8 unk8[8]; } aTags[SKATAG_NUM];  // 0x4AC  the clip's tags, by id (SKATagT;
                                //         whether set, and the time it comes)
    s32   nClampTag;            // 0x5CC  SKA_Update holds the clip at this tag's time once (the
                                //        swing sets SKATAG_BALL_HIT), then sets it to -1
    u8    unk5D0[0x1614 - 0x5D0];
    char  szLastClip[16];       // 0x1614  the name of the clip CharacterState_AddSKABlendData played
                                //         last; the situation scripts test it (SitDev_ConditionsMatch)
    TSkeletonAnimation* pBlend; // 0x1624
    f32   fBackswing;           // 0x1628  how far along the backswing is, 0..1 (pBlend's fSwingArcFraction,
                                //         copied every frame of the backswing; the swing's power is its
                                //         square root)
    f32   fUnread1;             // 0x162C  } 1, 0.5 and 0.2 from Character_Create; 1.4 times fBackswing,
    f32   fUnread2;             // 0x1630  }   0 and 0 at the top of the backswing (Swing.c); not read
    f32   fUnread3;             // 0x1634  }
    TSwingProfileFrame swingTop; // 0x1638  the swing clip's profile at the top of the backswing
    s32   nUnread;              // 0x1650  set to 0 by Character_Create; not read
    s32   nClipResult;          // 0x1654  Character_ClipTest's answer for its bounding sphere,
                                //         2 = out of view (Character_GetClipResult)
    s32   nShadowClipResult;    // 0x1658  the same for a 3-unit sphere, its shadow
    f32   fMaxShadowDist;       // 0x165C  } how far along the view its shadow and it are drawn
    f32   fMaxVisibleDist;      // 0x1660  }   (100 and 200, or 50 and 100), scaled by the lens
                                //         (Character_ComputeMaxVisableShadowDistance,
                                //         Character_ComputeMaxVisableDistance)
    f32   fUnreadNearFade;      // 0x1664  Character_ClipTest: 1 near the camera, fading to 0 from
                                //         6 to 15 units deep (not read)
    f32   vSphereCenter[3];     // 0x1668  } its bounding sphere, tested against the camera
    f32   fSphereRadius;        // 0x1674  }   (Character_ClipTest)
    f32   vMin[4];              // 0x1678  } the box around its bones
    f32   vMax[3];              // 0x1688  }   (Character_CalculateClipPoints), grown by 0.33;
                                //         vSphereCenter and fSphereRadius are its center and half
                                //         its diagonal
    u8    unk1694[0x1698 - 0x1694];
    s32   bPosed;               // 0x1698  1 once CharacterRender_PreRender has posed its skins (0 for a
                                //         character found by id); cleared when an update is skipped
    s32   nClubClass;           // 0x169C  ClubClass: the club it holds (Character_SelectClub), and the class
                                //         its clips are picked for (Character_PickClip)
    s32   nClubHeadBone;        // 0x16A0  SKEL_BONE_CLUBHEAD's index (the swing trail's end)
    s32   nGripBone;            // 0x16A4  SKEL_BONE_IGDRIVER's index: the grip (the trail's other end)
    s32   nWristBone;           // 0x16A8  SKEL_BONE_RWRST's index (the left wrist's for a left-hander): the
                                //         grip bone's parent without CHARACTER_CLUB_ON_ORIGIN
                                //         (Character_UpdateClubAttachment)
    f32   qGripFromOrigin[4];   // 0x16AC  } the grip bone's rotation and offset from SKEL_BONE_ORIGIN while
    f32   vGripFromOrigin[4];   // 0x16BC  } CHARACTER_CLUB_ON_ORIGIN is set (Character_UpdateClubAttachment)
    s32   nClub;                // 0x16CC  the club (Character_SelectGameClub)
    s32   nShotKind;            // 0x16D0  the player's shot kind (Character_SelectGameShotType)
    s32   nClipKey;             // 0x16D4  ClipKey: the shot its clips are picked for (Character_PickClip)
    struct CharSkinSet* pClubSet; // 0x16D8  its clubs: six club skins, one per club class (SkinPart.c)
    s32   nUnreadPlayerOrder;   // 0x16DC  twice the players set up so far, in split screen 2
                                //         (PLR_CreatePlayer); not read
    s32   nEmotion;             // 0x16E0  eSkaEmotionState (Character_SetEmotion): the style its clips
                                //         are picked with
    f32   aTestPoints[CHARACTER_NUM_TEST_POINTS][4];    // 0x16E4  CharacterTestPoint: where they are
                                //         (Character_UpdateTestPoints); moved with the golfer by
                                //         Character_PlaceFeetOnGround and SKEL_AdjustHipPosition
    f32   aGroundNormals[CHARACTER_NUM_FOOT_POINTS][4]; // 0x1734  } the ground under the foot points
    f32   aGroundHeights[CHARACTER_NUM_FOOT_POINTS];    // 0x1774  }   (Character_UpdateFeetTerrainInfo)
    s32   nFootPointStart;      // 0x1784  the first foot point Character_UpdateFeetTerrainInfo
                                //         updates (it sets -1 first, so all four each time); -1
                                //         from Character_SetPosition
    TSkeletonAnimation* pCurClip; // 0x1788  the clip Character_PickClip picked
    struct MtaLib* pUnreadMorphLib; // 0x178C  the morph library the morph player plays
                                //         (CharacterState_AddMorphBlendData), cleared as a new
                                //         body clip starts; not read
    TSkeletonAnimation* pReactionClip; // 0x1790  the clip kept for the reactions and IGSKA_REMOVE_BALL:
                                //         CharacterState_AddSKABlendData picks it once and plays it
                                //         again; cleared by STATEFUNC_ClearReactionClip
    TSkeletonAnimation* pTapInClip; // 0x1794  the same for IGSKA_TAP_IN; cleared by
                                //         STATEFUNC_ClearTapInClip
    CharNeverSet* pNeverSet;    // 0x1798  always NULL, so the tests on it never pass: with uValue 6,
                                //         Character_SetupForShot would make CLIPKEY_DRIVE into
                                //         CLIPKEY_UNUSED2
    f32   vAvgGroundNormal[4];  // 0x179C  the average ground normal under the four foot points
                                //         (Character_PlaceFeetOnGround); Character_KeepClubOutOfGround
                                //         acts only while its y is above 0.9
    struct CharSlider_SliderDefinitions_t* pSliderDefs;    // 0x17AC  its body sliders
                                //         (CharSliders.c), NULL when its file has none
    void (*pfnPreBones)(void);  // 0x17B0  called by Character_UpdateAnimation before the bones are
                                //         transformed; cleared by Character_Create
    s8    nView;                // 0x17B4  the view CharRend.c poses the skins for and picks their parts in
                                //         (the Skin.apOverride index, SkinPart_BeginDraw); cleared
                                //         by Character_Create
    u8    unk17B5[0x17B8 - 0x17B5];
    struct SkinChoices* pChoices;   // 0x17B8  its look: Character_SetClubsAndClothes dresses it from this, and
                                    //         Character_EndLoadTexturesCallbackIG puts its logos on
                                    //         (sApplyUserLogos)
} TCharacter;
LAYOUT_ASSERT(TCharacter, 0x17BC);

// TCharacter.uCharFlags bits.
#define CHARACTER_HIDDEN                0x01    // not drawn and not animated
#define CHARACTER_HIDE_WITH_FLAG_OUT    0x02    // the flag: CHARACTER_HIDDEN while the view has the flag out
                                                // (Character_PreRenderAll)
#define CHARACTER_SETUP_FOR_SHOT        0x04    // the next update puts the golfer at its ball, facing the
                                                // target (Character_SetupForShot)
#define CHARACTER_INIT_IK               0x08    // } and with these it also takes its stance and arm IK,
#define CHARACTER_RESET_POS             0x200   // }   samples the ground under its feet again,
#define CHARACTER_POSE_AT_HIT           0x10000 // }   and starts its clip at the ball hit
#define CHARACTER_NOT_DRAWN             0x40    // not drawn: a golfer asleep (Character_Sleep) or without its
                                                // textures, and the flag in the target games
#define CHARACTER_CLUB_CHANGED          0x80    // its club or shot kind changed: CHARANIM_ADDRESS starts over
#define CHARACTER_FAST_ANIM             0x100   // the animation runs 5 times as fast; nothing sets it
#define CHARACTER_UNREAD_400            0x400   // a flag of its CHR object; not read
#define CHARACTER_SKIP_POSING           0x1000  // Character_PreRenderAll clears it, then poses only the
                                                // characters without it; nothing sets it
#define CHARACTER_CLEARED_ON_SKIN_LOAD  0x2000  // cleared when CharacterSkin_LoadOnlyPlayer gives the
                                                // body skin its render data; nothing sets it
#define CHARACTER_CLUB_ON_ORIGIN        0x4000  // the club hangs from SKEL_BONE_ORIGIN, placed by the
                                                // clip, not from the wrist (Character_UpdateClubAttachment)
#define CHARACTER_STANCE_ON_SLOPE       0x8000  // the putting stance follows the slope

// The golfer made for each player as a round loads; PLR_CreatePlayer takes it from here.
typedef struct PlayerChar {
    void*       unk0;           // 0x0
    TCharacter* pChar;          // 0x4
} PlayerChar;
LAYOUT_ASSERT(PlayerChar, 0x8);

extern PlayerChar gPlayerChars[NUM_PLAYER_SLOTS];

// Club names as 64-bit ids ("IGdriver", [1] unset, "IGputter", "IGiron3", "IGiron7", "IGwedge"),
// set by Legacy_Character_InitModule; FEgolferanim compares ids against them.
extern u64 gClubBoneIds[CLUBCLASS_NUM];

extern f32 gFEGolferPos[4];             // (0, 0, 0, 0): where Character_GolferStreamCallbackFE places the menu's golfer

// char.c: the club skins' part and set names, one per club kind (0 drivers, 1 fairway woods,
// 2 putters, 3 and 4 the 3 and 7 irons, 5 wedges), for Character_SetClubStatesForCharacter
extern char gClubPartNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1];  // the parts: "Drivers" ...
extern char gClubShaftSetNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1];  // "fwd_shaft", "pwi_shaft" sets
extern char gClubShaftVariantNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1];  // "Defaults", their variants
extern char gClubHeadSetNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1];  // "EA_Driver" ... sets
extern char gClubHeadVariantNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1];  // "Defaults"
extern char gClubGripSetNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1];  // "fwd_grip", "pwi_grip" sets
extern char gClubGripVariantNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1];  // "Defaults"

// Skeleton.c
extern f32 gSkelIdentityQuat[4];             // the identity rotation (quaternion), set by SKEL_InitModule
extern u8  gSkelIKEnabled;                // the swing IK may run (SKEL_EnableIK)
#define SKEL_NUM_LEFT_HANDED_PAIRS  41
extern u8  gSkelLeftHandedPairs[SKEL_NUM_LEFT_HANDED_PAIRS][2]; // each arm, hand and leg bone with its partner

// AnimStream.c. Its stream is always off (AnimStream_Init).
#define ANIMSTREAM_NUM_GROUPS  2    // the groups it streams clips for (gAnimStreamGroups)
#define ANIMSTREAM_NUM_SLOTS   2    // the players whose clips have buffers at one time

// A group it streams clips for.
typedef struct AnimStreamGroup {
    u8   nGroup;                // 0x0  IGSKA_
    s32  nIndex;                // 0x4  its place in the stream's tables
} AnimStreamGroup;
LAYOUT_ASSERT(AnimStreamGroup, 8);

extern AnimStreamGroup gAnimStreamGroups[ANIMSTREAM_NUM_GROUPS];

// A buffer with the streamed clip that plays for one group, emotion and club class.
typedef struct AnimStreamBuf {
    void* pData;                // 0x0  NULL none
    s32   nSize;                // 0x4  -1 none
} AnimStreamBuf;
LAYOUT_ASSERT(AnimStreamBuf, 8);

// A player's streamed clips for one group, emotion and club class. They take turns in the buffer.
typedef struct AnimStreamClips {
    s32  nCurrent;              // 0x0  the one in the buffer, or being read into it
    s32  nMaxSize;              // 0x4  the largest one's bytes, in whole sectors
    u8   bReadNext;             // 0x8  its next clip is to be read (AnimStream_MarkClips)
    u8   unk9[3];
} AnimStreamClips;
LAYOUT_ASSERT(AnimStreamClips, 0xC);

// A player's part of the stream.
typedef struct AnimStreamPlayer {
    s32  nSlot;                 // 0x000  the stream slot (0 or 1) the player's clips use, -1 none
                                //        (AnimStream_FindSlotPlayer)
    AnimStreamClips aClips[ANIMSTREAM_NUM_GROUPS][SKAEMOTION_NUM][CLUBCLASS_NUM];   // 0x004
} AnimStreamPlayer;
LAYOUT_ASSERT(AnimStreamPlayer, 0x484);

// What the stream is doing (AnimStream.nState).
typedef enum AnimStreamState {
    ANIMSTREAM_IDLE = 0,
    ANIMSTREAM_READING = 1,
    ANIMSTREAM_READ = 2         // the read is done, its clip still in the staging buffer
} AnimStreamState;

// The stream's state (gpAnimStream, allocated by AnimStream_Init).
typedef struct AnimStream {
    AnimStreamBuf*   pReadBuf;  // 0x0000  the buffer the current read is for, NULL with no read
    AnimStreamClips* pReadClips;    // 0x0004  the clips it is for
    AnimStreamBuf aBufs[ANIMSTREAM_NUM_SLOTS][ANIMSTREAM_NUM_GROUPS][SKAEMOTION_NUM][CLUBCLASS_NUM]; // 0x0008
    AnimStreamPlayer aPlayers[NUM_PLAYER_SLOTS]; // 0x0608
    void* pStaging;             // 0x1C9C  a background read's clip lands here (AnimStream_EndRead copies it)
    s32   nUnreadStagingSize;   // 0x1CA0
    s32   aUnreadPlayerBytes[NUM_PLAYER_SLOTS]; // 0x1CA4  bytes each player's clips need
    s32   nUnreadBytes;         // 0x1CB8  bytes the stream uses in all
    s32   hFile;                // 0x1CBC  the open file, -1 none
    s32   nState;               // 0x1CC0  AnimStreamState
    s32   nReadBytes;           // 0x1CC4  the bytes the last read got
    s32   nReadPlayer;          // 0x1CC8  the player the current read is for
    u8    bReadDone;            // 0x1CCC  a waited-for read is done (AnimStream_ReadNowDoneCallback)
    u8    bOn;                  // 0x1CCD  streaming is on: never
    u8    unk1CCE[2];
} AnimStream;
LAYOUT_ASSERT(AnimStream, 0x1CD0);

extern AnimStream* gpAnimStream;

u8    AnimStream_IsStreamed(int nGroup, int nEmotion, int nClub, int nKey);
void  AnimStream_SizeSlotClips(int nAnimSlot);

void  Character_InitBoneState(TCharacter* pCharacter, TSkeletonState* pState);  // the body skin's rest pose
void  Character_InitBoneStateBits(TCharacter* pCharacter, TSkeletonState* pState);  // only its bit arrays
void  Character_SetSkeleton(TCharacter* pCharacter, TSkeleton* pSkeleton);
u8    Character_IsHuman(TCharacter* pChar);
void  Character_Free(TCharacter* pCharacter);
void  Character_SelectClub(TCharacter* pCharacter, int club);
void  Character_RegisterGolferStreamClientFE(void);
void  Character_RegisterGolferStreamClientIG(void);
void  Character_UnregisterGolferStreamClient(void);
void  Character_RegisterClubStreamClientIG(void);
void  Character_RegisterClubStreamClientFE(void);
void  Character_UnregisterClubStreamClient(void);
void  SkeletalObject_RegisterStreamClient(void);
void  SkeletalObject_UnregisterStreamClient(void);
void  Character_SetClubsAndClothes(TCharacter* pCharacter, int nSlot);   // dresses a slot's golfer
void  Character_ApplyCrAPSettings(TCharacter* pCharacter, struct SkinChoices* pChoices);  // a created look
void  Character_SetLeftHanded(TCharacter* pCharacter, u8 bLeftHanded);
void  Character_SetPosition(TCharacter* pCharacter, f32* pos, u8 xformSkeleton);
int   Character_GetGolferModelID(int nPlayer);
void  Character_SelectGameShotType(TCharacter* pCharacter, int shot);
void  Character_SelectGameClub(TCharacter* pCharacter, int clubType);
void  Character_SetEmotion(TCharacter* pCharacter, eSkaEmotionState Emotion);
#define SKELETALOBJECT_FLAG 100     // the flag in the cup, by its id
TCharacter* SkeletalObject_FindObject(u32 iObjectID);     // the one with this id, or NULL
void  Character_RequestClothesUpdateFE(int nIndex);
void  Character_Sleep(TCharacter* pCharacter);
void  Character_GetTeeInHandPositionAndRot(TCharacter* pCharacter, f32* pos, f32* rot);
void  Character_GetEndOfAnimationPosition(TCharacter* pCharacter, f32* pos);
void  Character_ClearKeyFrameBuffers(TCharacter* pCharacter);
u8    Character_IsHoldingBall(TCharacter* pCharacter);   // its clip moves the ball too
void  Character_GetBallOnFingerPosition(TCharacter* pCharacter, f32* pos);
void  Character_GetBonePos(TCharacter* pCharacter, ReferencedBoneID boneID, f32* pos);
f32 (*Character_GetBoneMatrix(TCharacter* pCharacter, ReferencedBoneID boneID))[4];
u8    Character_IsLeftHanded(TCharacter* pCharacter);
int   Character_GetShadowClipResult(TCharacter* pCharacter);   // a CLIP_* value, as the next
int   Character_GetClipResult(TCharacter* pCharacter);
int   SKEL_GetBoneIDIndex(TSkeleton* pSkeleton, ReferencedBoneID refID);   // a bone's place in the model
int   SKEL_GetBoneIDSwapIfLefty(TSkeleton* pSkeleton, ReferencedBoneID refID);
f32   SKA_GetTagTime(struct TSkeletonAnimation* pSKA, u64 tag);   // 0 if the clip lacks the tag
// Plays a clip on the character: blended in from the current one, or (bNoBlend) from scratch.
void  Character_PlayClip(TCharacter* pCharacter, TSkeletonAnimation* pClip, int bNoBlend, f32 fBlendTime);
void  Quat_Copy(f32* src, f32* dest);
void  SKEL_SetIKSolutionWeight(TIKSkeleton* pIKSkeleton, f32 weight);
void  SKEL_ResetIKSkeleton(TIKSkeleton* pIKSkeleton);
void  SKEL_TranslateIKChainY(TSkeleton* pSkeleton, TIKChain* pChain, f32 fMoveY);
void  SKEL_SetExtraRightShoulderRotation(TSkeleton* pSkeleton, f32* rot);   // rot a quaternion
void  SKEL_RelaxIK(TIKSkeleton* pIKSkeleton);
void  SKEL_TransitionIK(TIKSkeleton* pIKSkeleton, u8 relax, f32 relaxTime);
void  SKEL_ResetBoneScales(TSkeleton* pSkeleton);
#define SKEL_SCALE_X  1     // SKEL_ScaleBone's uAxes
#define SKEL_SCALE_Z  2
#define SKEL_SCALE_Y  4
void  SKEL_ScaleBone(TSkeleton* pSkeleton, int nBone, u32 uAxes, f32 fScale);
void  SKEL_InitModule(void);
void  SKEL_CloseModule(void);
void  SKEL_Free(TSkeleton* pSkeleton);
int   SKEL_GetBoneIDFromNameID(TSkeleton* pSkeleton, u64 boneName);
void  SKEL_UpdateDynChain(TSkeleton* pSkeleton, struct DynChain* pChain, f32 fDelta);
void  SKEL_SetSkinBonePoses(TSkeleton* pSkeleton, BonePose* pPoses);
void  SKEL_SetSkinningMatrices(TSkeleton* pSkeleton, f32 (*pMatrices)[4][4], s32 nMatrices);
void  SKEL_SetDefaultWorld2BoneMatrices(TSkeleton* pSkel, f32 (*pMat)[4][4]);
void  SKEL_UpdateSkinningMatrix(TSkeleton* pSkeleton, f32 (*bone2World)[4], int index);
void  SKEL_UpdateAllSkinningMatrices(TSkeleton* pSkeleton);
void       SKEL_EnableIK(u8 enable);
void       SKEL_PreTransformIKSkeleton(TSkeleton* pSkeleton);
void       SKEL_PostTransformIKSkeleton(TCharacter* pChar);
f32        SKEL_InitIKSkeleton(TCharacter* pChar, f32* pTarget, int bResetPos);
TSkeleton* SKEL_LoadFromMem(u8* pData, s8 numExtraBones, TIKInit* pIKInit, int leftHanded);
void       SKEL_TransformBones(TSkeleton* pSkeleton, u32* changed);  // poses the bones set in changed
void       SKEL_UpdateState(TSkeleton* pSkeleton, TSkeletonState* pSkeletonState, u8 bTransform);
void       SKEL_BlendPoses(int nFirstBone, int nCount, TSkeletonState* pA, TSkeletonState* pB,
                           TSkeletonState* pOut, f32 fWeight);
void       SKEL_InitHalfJoints(TSkeleton* pSkeleton, TSkeletonState* pSkeletonState);
void       vec4flt_Zero(f32* vec);
void       BitArray_CopyArray(u32* sourceArray, u32* destArray, u32 numBits);
int   Character_IsTagValid(const TCharacter* pCharacter, u64 tag);  // its clip's tag is set (GoDynObj.c)
// char_state.c: the golfer's animation states.
void  CharacterState_SetSKAState(TCharacter* pCharacter, CharacterAnimStateE animState);
CharacterAnimStateE CharacterState_GetCurrentSKAState(TCharacter* pCharacter);
CharacterAnimStateE CharacterState_GetTargetSKAState(TCharacter* pCharacter);
void  CharacterState_SetMorphState(TCharacter* pCharacter, int nState);     // CharMorphState
void  CharacterState_ResetSKAState(TCharacter* pCharacter);
void  CharacterState_ResetMorphState(TCharacter* pCharacter, u8 reset);
void  CharacterState_SetTransition(TSKATime* pTime, s32 nState, f32 fTime);
void  CharacterState_PlayClipMorphs(TCharacter* pCharacter, struct MtaLib* pLib, u8 reset, f32 dt);
eIGSkaStates CharacterState_ResetFidgetState(TCharacter* pCharacter);
u8    CharacterState_IsNotFidgeting(TCharacter* pCharacter);
void  CharacterState_UpdateMorphState(TCharacter* pCharacter);
void  CharacterState_AddSKABlendData(TCharacter* pCharacter, u8 reset, eIGSkaStates skaStateID,
                                     SKABlendFn pfnBlend, int bFreeASAP,
                                     CharacterAnimStateE transitionStateID, f32 t0, f32 localT0,
                                     f32 localT1, f32 dt, f32 transitionTime);
void  CharacterState_SetTapInState(TCharacter* pCharacter);
void  CharacterState_UpdateSKAState(TCharacter* pCharacter);
void  SkinPart_ChooseBodyPartVariantByName(TCharacter* pChar, char* pPart, char* pVariant);  // the glove on / off

// ---- the skeletal animation library (skalib.c) ------------------------------------------------

// An animation library (a SAL object: glbchar.gcb holds the shared male/female ones, and each
// character's CHR object embeds its own). On disc it is little-endian; the loader swaps it and
// fills in the pointers. Its clips are found through a tree: a node for each group (TSKALIBStateHeader),
// in it one for each emotion (TSKALIBEmotion), in that one for each club class (TSKALIBClub), and in that
// a leaf of clips for each key (AnimLeaf). Nodes and leaves are found by byte offsets into pTree, -1 for
// none.
struct TSKALibrary {
    s32    aGroups[64];         // 0x000  each group's node (eIGSkaStates; the first IGSKA_NUM are used)
    u64    uId;                 // 0x100  must match the clip bank's when the clips live there
    s32    nUnread;             // 0x108  copied from library to library (SKALIB_LoadSacClips); not read
    s32    nDefault;            // 0x10C  the leaf used when a group has nothing
    s32    nTreeSize;           // 0x110
    s32    nClips;              // 0x114  entries in ppClips
    s32    nRecords;            // 0x118  clip records (ClipRecord)
    u8*    pTree;               // 0x11C
    void** ppClips;             // 0x120  clip pointers (TSkeletonAnimation)
    s16*   pIndex;              // 0x124  record of each clip
    void*  pFile;               // 0x128  the loaded file this library sits in
    s32    nUnreadSize;         // 0x12C  a golfer's merged library: its size; not read
    struct ClipRecord* pRecords;    // 0x130
    u8*    pClipData;           // 0x134  the library's own clips
    struct TSKABank* pBank;     // 0x138  set in the file: the clips are in a bank instead
    u32    uFlags;              // 0x13C  SKALIB_OWN_CLIPS
    s32    nClipBytes;          // 0x140  its clips' bytes (SKALIB_PlanBank; the male and female
                                //        slots share a budget by them)
    s16    unk144;              // 0x144
    s16    nIndexEntries;       // 0x146  entries in pIndex as loaded
};
LAYOUT_ASSERT(TSKALibrary, 0x148);

// TSKALibrary.uFlags bits.
#define SKALIB_OWN_CLIPS  1     // its clips follow it in its file (pClipData)

// The memory each golfer's merged library is built in (SKALIB_LoadSacClips), its size not checked.
#define SKALIB_MERGED_BYTES  0x2800

// The clip tree's node for a group.
typedef struct TSKALIBStateHeader {
    s16 nDefault;               // 0x00  the group's default leaf
    s16 aEmotions[SKAEMOTION_NUM];  // 0x02  each emotion's node
    u8  unk12[2];
} TSKALIBStateHeader;
LAYOUT_ASSERT(TSKALIBStateHeader, 0x14);

// The clip tree's node for an emotion in a group.
typedef struct TSKALIBEmotion {
    s16 aClubs[CLUBCLASS_NUM];  // 0x00  each club class's node
} TSKALIBEmotion;
LAYOUT_ASSERT(TSKALIBEmotion, 0xC);

// The keys a club's clips are kept under (TCharacter.nClipKey): the kind of shot, as gShotKindClipKeys
// maps it. No shot has key 5, 7 or 9.
typedef enum ClipKey {
    CLIPKEY_DRIVE = 0,              // every full swing (SHOT_TYPE_DRIVE_e)
    CLIPKEY_FLOP = 1,
    CLIPKEY_PUNCH = 2,
    CLIPKEY_PITCH = 3,
    CLIPKEY_UNUSED2 = 4,            // SHOT_TYPE_UNUSED2_e
    CLIPKEY_CHIP = 6,
    CLIPKEY_PUTT = 8,
    CLIPKEY_UNUSED1 = 10,           // SHOT_TYPE_UNUSED1_e
    SKALIB_NUM_KEYS = 11,
    // IGSKA_WATCH_BALL's clips go by where the ball lies instead.
    CLIPKEY_WATCH_OFF_TEE = 0,
    CLIPKEY_WATCH_ON_TEE = 6
} ClipKey;

// The clip tree's node for a club class in an emotion.
typedef struct TSKALIBClub {
    s16 unk0;                   // 0x00
    s16 nDefault;               // 0x02  the club's default leaf
    s16 aKeys[SKALIB_NUM_KEYS]; // 0x04  each key's leaf
    u8  unk1A[2];
    u32 uFlags;                 // 0x1C  SKALIBCLUB_ADD_LIBRARY
} TSKALIBClub;
LAYOUT_ASSERT(TSKALIBClub, 0x20);

// TSKALIBClub.uFlags bits.
#define SKALIBCLUB_ADD_LIBRARY  1       // the golfers' shared clips here go with the overlay's (AnimStream.c)

// A leaf of the clip tree: the clips to choose from in one place.
typedef struct AnimLeaf {
    s16 nCount;                 // 0x0
    s16 nFirst;                 // 0x2  the first of its entries in ppClips or pIndex
    u32 uMask;                  // 0x4  the clips played already, a bit each (SKALIB_PickClip); while two
                                //      libraries are merged, ANIMLEAF_ flags instead
} AnimLeaf;
LAYOUT_ASSERT(AnimLeaf, 8);

// AnimLeaf.uMask flags.
#define ANIMLEAF_KEEP_LIBRARY  0x1      // an overlay's leaf: the slot's library's clips here stay beside it;
                                        // the library's own leaf: an overlay still uses it
#define ANIMLEAF_UNUSED        0x2      // the merge does not use it

// A clip's record in a library.
typedef struct ClipRecord {
    char   szName[16];          // 0x00
    s16    nUsers;              // 0x10  the leaves using the clip, while libraries are merged; -1 once
                                //       dropped
    s16    uFlags;              // 0x12  CLIPRECORD_ flags
    s32    nBytes;              // 0x14  the clip's size (MergeCtx.nBytes loses it when it goes)
    s32    nFileBytes;          // 0x18  its size in the stream file
    void*  pClip;               // 0x1C  offset into the clip data on disc, pointer once loaded; the record
                                //       it was merged into (CLIPRECORD_IS_MERGED)
    s32    nFileOffset;         // 0x20  where it is in the stream file (AnimStream.c)
} ClipRecord;
LAYOUT_ASSERT(ClipRecord, 0x24);

// ClipRecord.uFlags bits.
#define CLIPRECORD_DROP          0x1    // to be dropped, to fit the bank (SKALIB_DropMarkedClipsCallback)
#define CLIPRECORD_FROM_LIBRARY  0x2    // an overlay's clip: merged into the slot library's of that name;
                                        // in a golfer's merged library: it is in the slot's stream file, not
                                        // the golfer's (AnimStream.c)
#define CLIPRECORD_STREAMED      0x4    // AnimStream.c reads it when it is needed (streaming is never on)
#define CLIPRECORD_IN_BANK       0x8    // copied into the slot's clip bank (SKALIB_LoadSacClips)
#define CLIPRECORD_FROM_OVERLAY  0x10   // merged into an earlier overlay's clip of the same name

// Whether a clip was merged into another library's: pClip is then that record.
#define CLIPRECORD_IS_MERGED(pRec) \
    (((pRec)->uFlags & CLIPRECORD_FROM_LIBRARY) || ((pRec)->uFlags & CLIPRECORD_FROM_OVERLAY))

// A clip bank: clips shared by several libraries (a 0x20-byte header, the clip offsets, then the
// clips, each 16-aligned).
typedef struct TSKABank {
    u64    uId;                 // 0x00  a library's clips are in it when their uIds match; a
                                //       planned bank counts the bytes copied in here instead
                                //       (SKALIB_LoadSacClips)
    s32    nClips;              // 0x08
    s32    unkC;                // 0x0C
    void** ppClips;             // 0x10
    void*  pFile;               // 0x14  the loaded file, while the bank owns it
    u8*    pUnreadClipBytes;    // 0x18  a planned bank: room for a byte a clip, after ppClips' table;
                                //       not used
    u32    unk1C;               // 0x1C
} TSKABank;
LAYOUT_ASSERT(TSKABank, 0x20);

// A library that can be layered over a slot's own.
typedef struct LibOverlay {
    TSKALibrary* pWork;         // 0x00  the loaded (swapped) copy
    void*  pCopy;               // 0x04  the file as it came off the disc
    u32    nSize;               // 0x08
    TCharacter* pChar;          // 0x0C  the golfer it was loaded for
    s32    nStreamId;           // 0x10  the 'SAC ' stream id of its clips: nGolferId + ANIM_SLOT_NUM, -1 once
                                //       merged (SKALIB_LoadSacClips)
    s32    nGolferId;           // 0x14  nStreamId - ANIM_SLOT_NUM, kept while merged (SKALIB_ReloadSlot)
    u8     bCustomAnims;        // 0x18  the golfer was made in Create-A-Player: the player's custom
                                //       animations go in (SKALIB_ApplySlotCustomAnims)
    u8     unk19[3];
    s32    nTreeSize;           // 0x1C  the bytes of pWork's tree as loaded: its own nTreeSize is then the
                                //       merged library's
} LibOverlay;
LAYOUT_ASSERT(LibOverlay, 0x20);

// The animation slots (gLibSlots, TCharacter.nSlot). The sac files of the golfers' two are malesac.gcb and
// femsac.gcb.
typedef enum AnimSlot {
    ANIM_SLOT_MALE   = 0,
    ANIM_SLOT_FEMALE = 1,
    ANIM_SLOT_OTHER  = 2,       // characters that are not golfers (Character_IsHuman)
    ANIM_SLOT_NUM    = 3
} AnimSlot;

#define LIBSLOT_MAX_OVERLAYS  10

// An animation slot's library and its overlays.
typedef struct LibSlot {
    TSKALibrary* pLib;          // 0x000  the loaded (swapped) library
    void*      pCopy;           // 0x004  the file as it came off the disc
    u32        nSize;           // 0x008
    LibOverlay aOverlays[LIBSLOT_MAX_OVERLAYS]; // 0x00C
    s32        nOverlays;       // 0x14C
    s32        nCopied;         // 0x150  clips copied into the slot's bank so far: the next
                                //        TSKABank.ppClips entry (SKALIB_LoadSacClips)
    u8*        pEnd;            // 0x154  where the next clip copied into the slot's bank goes
} LibSlot;
LAYOUT_ASSERT(LibSlot, 0x158);

// What the merge adds up as it walks.
typedef struct MergeCtx {
    u32  unk0;                  // 0x00
    s32* pCount;                // 0x04  clips still in use
    s32  nBytes;                // 0x08  bytes of clip data still in use
    s32  nTarget;               // 0x0C  bytes to get down to
    s32  nKeep;                 // 0x10  clips a leaf keeps
    s32  nMaxUsers;             // 0x14  clips shared by more leaves than this are not picked
} MergeCtx;

// The library a merge writes, and the records it copies clips into.
typedef struct BuildCtx {
    TSKALibrary* pLib;          // 0x0
    ClipRecord* pRecords;       // 0x4
} BuildCtx;

// What was spent on each slot's clip bank. Nothing reads it.
typedef struct SlotStats {
    s32 nBudget;                // 0x00  bytes the bank may use
    s32 nCopiedBytes;           // 0x04  clip bytes copied into the bank
    s32 nBytes;                 // 0x08  bytes of the clips planned for the bank, after any trim
    s32 nTrimmed;               // 0x0C  bytes the trim took off
    s32 nKeep;                  // 0x10  clips per leaf it settled on
    s32 nMaxUsers;              // 0x14  MergeCtx.nMaxUsers
} SlotStats;
LAYOUT_ASSERT(SlotStats, 0x18);

// Where a walk of two clip trees (SKALIB_WalkLibraries) is.
typedef enum SKALIBWalkLevel {
    SKALIBWALK_LIBRARY = 0,     // at the top: the libraries' default leaves
    SKALIBWALK_GROUP   = 1,     // a group's node: its default leaves
    SKALIBWALK_EMOTION = 2,     // an emotion's node: no leaves
    SKALIBWALK_CLUB    = 3,     // a club class's node: its default leaves
    SKALIBWALK_KEY     = 4      // a key's leaves
} SKALIBWalkLevel;

// What a walk calls at each place, with the leaves the two libraries have there (NULL: none). nIndex is the
// group, emotion, club class or key. A result above 0 stops the walk.
typedef int (*SKALIBWalkFn)(TSKALibrary* pLibA, TSKALibrary* pLibB, AnimLeaf* pLeafA, AnimLeaf* pLeafB,
                            void* pCtx, int nLevel, int nIndex);

#define SKALIB_BANK_BYTES  0xE6000      // what a golfer slot's clip bank is trimmed to fit (920 KB); the
                                        // male and female slots share it when they take turns
#define SKALIB_FRAME_SPACE_BYTES  0x1DC   // the space of a staging buffer for one frame of a clip
#define SKALIB_KEY_SPACE_BYTES    0x6290  // and of one for a clip's ranges or its keys
#define SKALIB_NUM_LENT_BANKS     2       // the areas lent to the memory card code, one a save file image
                                          // (MC_IMAGE_)
#define SKALIB_TRIM_MIN_CLIPS     3       // gTrimMinLeafClips at first: a trim that needs more goes down to 1

// the staging buffers' space (see gpSKAAram8BitFrame)
extern u8          gSKAAramKeysSpace[SKALIB_KEY_SPACE_BYTES];
extern u8          gSKAAramRangesSpace[SKALIB_KEY_SPACE_BYTES];
extern u8          gSKAAram16BitFrameSpace[SKALIB_FRAME_SPACE_BYTES];
extern u8          gSKAAram8BitFrameSpace[SKALIB_FRAME_SPACE_BYTES];
extern SlotStats   gUnreadClipBankStats[ANIM_SLOT_NUM];
extern TSKABank*   gClipBanks[ANIM_SLOT_NUM];   // the clip bank of each slot
extern TSKALibrary* gBankLibs[ANIM_SLOT_NUM];   // the library of each slot, when its clips are in the bank
extern LibSlot     gLibSlots[ANIM_SLOT_NUM];
extern u32         gClipBankAram[ANIM_SLOT_NUM];     // ARAM copy of each slot's bank file
extern u32         gClipBankAramSizes[ANIM_SLOT_NUM];     // its size
extern TStreamData* gClipBankFiles[ANIM_SLOT_NUM];    // each slot's bank file, while it is in main memory
extern u8          gUnreadAnimLibBuffer[0xC8];  // char_state.c's; the first byte is cleared, nothing reads it
extern s32         gTrimMinLeafClips;        // leaves this short are left alone by the drop pass
extern s32         gClipsPerLeaf;        // clips a leaf may keep this round
extern u32         gCurLibSlot;        // the current slot
extern u8          gbSKALeftHanded;       // clips are posed mirrored (SKA_SetLeftHanded)
extern u8*         gpSKAAram8BitFrame;    // } what is copied to or from a clip in ARAM passes through
extern u8*         gpSKAAram16BitFrame;   // }   these buffers (32-aligned)
extern u8*         gpSKAAramRanges;       // }
extern u8*         gpSKAAramKeys;         // }
extern u8          gbSlotsDoubleBuffered;        // the male and female slots take turns at being reloaded
// bytes a golfer slot's bank may take, its header and tables included; not used when the two slots share
extern u32         gClipBankBudget;
extern TStreamData* gpClipBankRestoreFile;       // the buffer banks are brought back from ARAM into
extern u8          gbSacReloading;
u32  SKALIB_GetCurSlot(void);           // the current slot (gCurLibSlot)
int  SKALIB_HasOverlays(int nSlot);     // the slot has overlay libraries
extern s32         gWalkGroup;        // where the walk of two clip trees is: group, emotion, club, key
extern s32         gWalkEmotion;
extern s32         gWalkClub;
extern s32         gWalkKey;
extern TSKALIBStateHeader* gpBuildGroupNode;        // the group, emotion and club node being built
extern TSKALIBEmotion*     gpBuildEmotionNode;
extern TSKALIBClub*        gpBuildClubNode;
extern u32         gLentBankAram[SKALIB_NUM_LENT_BANKS];     // ARAM copy of each lent bank area
extern u32         gLentBankAramSizes[SKALIB_NUM_LENT_BANKS];     // its size
#define LASTPLAYED_NUM_PLAYERS  4
#define LASTPLAYED_REACTION     0       // the clips gpLastPlayedClips keeps: IGSKA_REACTION's
#define LASTPLAYED_PRESHOT      1       // and IGSKA_PRESHOT's
#define LASTPLAYED_NUM_KINDS    2
// the name of the clip last played, by player, kind, emotion and club class
extern char (*gpLastPlayedClips)[LASTPLAYED_NUM_KINDS][SKAEMOTION_NUM][CLUBCLASS_NUM][16];
extern u32         gUnreadAnimLibInMenus;   // cleared in the menus; nothing reads it
extern f32         gMaleBankShare;      // the male slot's part of the two slots' budget, 0..1

// The clip choice (skalib.c, char.c).
void* SKALIB_PickClip(int nPlayer, TSKALibrary* pLib, int nGroup, int nEmotion, int nClub, int nKey,
                      u32* pFlags, const char* szName);
TSkeletonAnimation* Character_PickClip(TCharacter* pCharacter, int nGroup, int nStyle, const char* pName);
// a random morph library of its 'MAL ' bank
struct MtaLib* Character_GetRandomMtaLib(TCharacter* pCharacter, int nGroup, int nUnused);

// char.c: turning the character, and its dynamic textures (the menu golfer, FEgolferanim.c).
void  Character_SetOrientation(TCharacter* pCharacter, f32 yaw);
void  Character_AddTextureLoadRequest(TCharacter* pCharacter, LLDynTex_fnLoadCallbackT pBeginCallbackFunc,
                                      LLDynTex_fnLoadCallbackT pEndCallbackFunc);
void  Character_BeginLoadTexturesCallbackFE(void* pArg);
void  Character_EndLoadTexturesCallbackFE(void* pArg);
void  Character_BeginSwapTexturesCallbackFE(void* pArg);
void  Character_EndSwapTexturesCallbackFE(void* pArg);
s32  SKALIB_LoadSacClips(u8* pData, int nStreamId);    // skalib.c; char.c's 'SAC ' handler
void  SKALIB_FreeWorkCopies(void);
void  SKALIB_ReloadSlot(void);
void* SKALIB_FindClipByName(TSKALibrary* pLib, const char* szName);  // a clip by name (NULL: none)
TSKALibrary* SKALIB_GetCharacterOverlay(TCharacter* pCharacter);        // its overlay's library
TSKALibrary* SKALIB_GetCharacterSlotLibrary(TCharacter* pCharacter);    // its slot's own library
TSKABank* SKALIB_GetBank(u32 nSlot);
u8*       SKALIB_LendBankMemory(int nImage);       // for a save file image (MC_IMAGE_)
void      SKALIB_ReclaimBankMemory(int nImage);
void      SKALIB_ApplySlotCustomAnims(int nSlot);
void      SKALIB_PlanBanks(void);
TSKALibrary* SKALIB_LoadLibrary(u8* pData, TSKABank* pBank);
void      SKALIB_RestoreBank(int nSlot);

// Swing.c
f32   Character_GetTagTime(TCharacter* pChar, u64 tag);    // the time of a tag of its animation
int   Character_ResetTag(TCharacter* pChar, u64 tag);
int   Character_CheckTag(TCharacter* pChar, u64 tag); // the tag is set and its time has come
int   Character_IsAnimationDone(TCharacter* pChar);     // the last update reached an end
int   Character_IsAnimationPaused(TCharacter* pChar);   // its time does not move (SKATIME_HELD)
f32   Character_GetAnimationTimeLeft(TCharacter* pChar);    // how far it still has to run

// ---- mtalib.c --------------------------------------------------------------------------------

// A morph animation library: records, one for a block of the pose buffer, of entries, each the track
// of one morph's weight. In memory the header, the records, all their entries and then each entry's
// data follow each other.

// One morph's weight over time, a byte per frame: byte b is fLow + (fHigh - fLow) * b / 256.
typedef struct MtaEntry {
    u8     unk00[0x20];
    s32    nMorph;              // 0x20  the morph whose weight it drives (SkelPoseBlock.aMorphWeights);
                                //       < 0: none
    s32    nBytes;              // 0x24  the bytes of its data
    s32    nLastFrame;          // 0x28
    f32    fFrameTime;          // 0x2C  the time per frame
    u8     unk30[4];
    f32    fLow;                // 0x34
    f32    fHigh;               // 0x38
    u8*    pData;               // 0x3C  a byte per frame
    u8     unk40[0x48 - 0x40];
} MtaEntry;
LAYOUT_ASSERT(MtaEntry, 0x48);

typedef struct MtaRecord {
    u8     unk00[0x20];
    s32    nBlock;              // 0x20  its block of the pose buffer (SkelPose1.aBlocks)
    s32    nEntries;            // 0x24
    MtaEntry* pEntries;         // 0x28
} MtaRecord;
LAYOUT_ASSERT(MtaRecord, 0x2C);

typedef struct MtaLib {
    u8     unk00[0x14];
    s32    nBytes;              // 0x14  the library's size, with all its data
    u8     unk18[4];
    f32    fDuration;           // 0x1C  its end time
    s32    nRecords;            // 0x20
    u8     unk24[0x30 - 0x24];
    MtaRecord* pRecords;        // 0x30
} MtaLib;
LAYOUT_ASSERT(MtaLib, 0x34);

#define MALBANK_NUM_GROUPS 3

// The libraries of a 'MAL ' bank one is picked from at random (MtaLib_GetRandom).
typedef struct MalGroup {
    int      nLibs;             // 0x0
    MtaLib** apLibs;            // 0x4
} MalGroup;

// A bank of morph animation libraries, loaded from a 'MAL ' stream object.
typedef struct MalBank {
    int      nGroups;           // 0x00  groups the object had; only those are set
    MalGroup aGroups[MALBANK_NUM_GROUPS];   // 0x04
} MalBank;
LAYOUT_ASSERT(MalBank, 0x1C);

MtaLib* MtaLib_SwapAndLink(MtaLib* pData, s32* pnSize);    // char.c: for a library in a file's byte order
void    MtaLib_Link(MtaLib* pLib);      // for a library already in the GameCube's byte order

MalBank* MtaLib_GetBank(int nBank);
MtaLib*  MtaLib_GetRandom(MalBank* pBank, int nGroup, int* pnUnused, int nUnused);
void     MtaLib_Free(MtaLib* pLib);

void Character_PreHoleInit(void);
void Character_InitSKATags(TCharacter* pCharacter, TSkeletonAnimation* pSKA, f32 T0);
void Character_UpdateFeetTerrainInfo(TCharacter* pCharacter, int updateNormals);
void Character_UpdateAnimation(TCharacter* pCharacter, int forceUpdate, f32 dt);
void Character_PlaceFeetOnGround(TCharacter* pCharacter);
void Character_SetOrientationVec(TCharacter* pCharacter, f32* dir, f32 extraYaw);
void Character_AlignCharacterForShotImpact(TCharacter* pCharacter);
void Character_ExecuteTextureSwapFE(TCharacter* pCharacter);
void CharacterTex_TextureLoader(void);
void CharacterTex_WaitEndOfTextureLoader(void);
void Character_ReloadSacFiles(void);
void Character_ReopenTextureFiles(void);
void Character_PostInit(void);
void Character_ClipTest(TCharacter* pCharacter, int PlayerID);
void Character_PreRenderAll(void);
void Character_RenderAll(u32 flags);
void Character_UpdateAll(f32 dt);
int  Character_UpdateClubAttachment(TCharacter* pCharacter, TSkeletonAnimation* pClip);
void Character_InitIG(void);
void Character_CloseIG(void);
void Character_ExitHole(void);
void Character_InitFE(void);
void Character_CloseFE(void);
void Legacy_Character_InitModule(void);
void Legacy_Character_CloseModule(void);
void Character_FreeFEGolfers(void);
void Character_InitNewClubAndShotType(int PlayerID);
void Character_AlignShotWithTarget(int PlayerID, u8 resetPos, u8 initIK);
void SkeletalObject_RenderShadowsAll(void);
void SkeletalObject_ClipTestAll(void);
void Character_UpdateClothesFE(void);
void Character_UpdateClothesIG(void);
void Character_ResetTimeScalesOnCombo(void);
f32  CA_fGetCameraFieldOfViewRatio(struct CA_SCamera* spCamera_p);

// char_skin.c: which golfers' body skins have their render data, in a single view; and the skin's
// steps in the characters' set-up, frame, hole exit and shutdown, which are empty.
void  CharacterSkin_PostExitHole(void);
void  CharacterSkin_Update(void);
void  CharacterSkin_PreHoleInit(void);
void  CharacterSkin_PostInit(void);
void  CharacterSkin_Init(void);
void  CharacterSkin_Close(void);
void  CharacterSkin_FreeAll(void);
void  CharacterSkin_LoadOnlyPlayer(int nPlayer);

// AnimStream.c
void AnimStream_WaitForRead(void);
void  AnimStream_Init(void);
void  AnimStream_Close(void);
void  AnimStream_Update(void);
void  AnimStream_AssignSlots(void);
void  AnimStream_AllocBuffers(void);
void* AnimStream_GetClip(int nPlayer, int nGroup, int nEmotion, int nClub);
void  AnimStream_RandomizeClips(void);
void  AnimStream_ReadFirstClips(void);

#endif
