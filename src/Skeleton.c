// Skeleton.c: the golfer's skeleton: loads a character's bones (TSkeleton) and poses them from an
// animation, and runs the swing IK (TIKSkeleton), which puts the club head at the ball by turning the
// spine and right arm and moving the hips, and the left hand on the grip.

#include "character.h"
#include "charstate.h"
#include "golfer.h"
#include "unsorted/cull.h"

f32 gSkelIdentityQuat[4];              // the identity rotation (quaternion), set by SKEL_InitModule
struct TCharacter* gSkelIKCharacter;    // the character SKEL_InitIKSkeleton last set the IK up for

static void SKEL_TransformIKChain(TSkeleton* pSkeleton, TIKChain* pChain);
static f32  SKEL_ItterateIKChain(TSkeleton* pSkeleton, TIKChain* pChain, f32* pTarget, int nLast, int nFirst);
static void SKEL_InitIKChain(TSkeleton* pSkeleton, TIKChain* pChain);
static void SKEL_TransformIKChainFromBones(TSkeleton* pSkeleton, TIKChain* pChain);
static f32  SKEL_AdjustHipHeight(TSkeleton* pSkeleton, TIKChain* pChain, f32* pTarget);
static void SKEL_SetHalfJoint(TSkeleton* pSkeleton, int nHalfJoint, int nJoint, f32* qRest);
static void LLMath_Add3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Subtract(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void BitArray_ShiftUp(u32* sourceArray, u32* destArray, u32 numBits, u32 nShift);
static void SKEL_GenerateBoneLookupTable(TSkeleton* pSkeleton);
static void SKEL_GenerateLeftHandedTable(TSkeleton* pSkeleton);
static TIKSkeleton* SKEL_CreateIKSkeleton(TSkeleton* pSkeleton, TIKInit* pIKInit);

#define SKEL_MAX_UNKNOWN_BONES  30      // unmatched bones SKEL_GenerateBoneLookupTable keeps

// Names the club bone (SKEL_BONE_IGDRIVER) can go by in a model (SKEL_GenerateBoneLookupTable).
char* gSkelClubBoneNames[SKEL_NUM_CLUB_BONE_NAMES] = {
    "IGDriver", "IGputter", "IGiron3", "IGiron7", "IGwedge"
};

// The bones of each arm, hand and leg, each with its partner on the other side, both ways round. A
// left-handed golfer's pose puts each bone's rotation on its partner (SKEL_GenerateLeftHandedTable).
// The last pair is empty: bone 0 with itself.
u8 gSkelLeftHandedPairs[SKEL_NUM_LEFT_HANDED_PAIRS][2] = {
    { SKEL_BONE_LCOLR, SKEL_BONE_RCOLR },
    { SKEL_BONE_LSHLD, SKEL_BONE_RSHLD },
    { SKEL_BONE_LBICTWST, SKEL_BONE_RBICTWST },
    { SKEL_BONE_LELB, SKEL_BONE_RELB },
    { SKEL_BONE_L4RM, SKEL_BONE_R4RM },
    { SKEL_BONE_LWRST, SKEL_BONE_RWRST },
    { SKEL_BONE_LF1, SKEL_BONE_RF1 },
    { SKEL_BONE_LF2, SKEL_BONE_RF2 },
    { SKEL_BONE_LF3, SKEL_BONE_RF3 },
    { SKEL_BONE_LI1, SKEL_BONE_RI1 },
    { SKEL_BONE_LI2, SKEL_BONE_RI2 },
    { SKEL_BONE_LI3, SKEL_BONE_RI3 },
    { SKEL_BONE_LT1, SKEL_BONE_RT1 },
    { SKEL_BONE_LT2, SKEL_BONE_RT2 },
    { SKEL_BONE_LT3, SKEL_BONE_RT3 },
    { SKEL_BONE_RCOLR, SKEL_BONE_LCOLR },
    { SKEL_BONE_RSHLD, SKEL_BONE_LSHLD },
    { SKEL_BONE_RBICTWST, SKEL_BONE_LBICTWST },
    { SKEL_BONE_RELB, SKEL_BONE_LELB },
    { SKEL_BONE_R4RM, SKEL_BONE_L4RM },
    { SKEL_BONE_RWRST, SKEL_BONE_LWRST },
    { SKEL_BONE_RF1, SKEL_BONE_LF1 },
    { SKEL_BONE_RF2, SKEL_BONE_LF2 },
    { SKEL_BONE_RF3, SKEL_BONE_LF3 },
    { SKEL_BONE_RI1, SKEL_BONE_LI1 },
    { SKEL_BONE_RI2, SKEL_BONE_LI2 },
    { SKEL_BONE_RI3, SKEL_BONE_LI3 },
    { SKEL_BONE_RT1, SKEL_BONE_LT1 },
    { SKEL_BONE_RT2, SKEL_BONE_LT2 },
    { SKEL_BONE_RT3, SKEL_BONE_LT3 },
    { SKEL_BONE_LHIP, SKEL_BONE_RHIP },
    { SKEL_BONE_LTHITWST, SKEL_BONE_RTHITWST },
    { SKEL_BONE_LKNEE, SKEL_BONE_RKNEE },
    { SKEL_BONE_LANKL, SKEL_BONE_RANKL },
    { SKEL_BONE_LTOE, SKEL_BONE_RTOE },
    { SKEL_BONE_RHIP, SKEL_BONE_LHIP },
    { SKEL_BONE_RTHITWST, SKEL_BONE_LTHITWST },
    { SKEL_BONE_RKNEE, SKEL_BONE_LKNEE },
    { SKEL_BONE_RANKL, SKEL_BONE_LANKL },
    { SKEL_BONE_RTOE, SKEL_BONE_LTOE },
};

// The top bones of the model's trouser and sleeve chains (SKEL_LoadFromMem): the trouser legs (rbpnt1,
// rfpnt1, ropnt1, lbpnt1, lfpnt1, lopnt1, in DynChainPant order) and the sleeves (rslvBjnt,
// rslvFjnt, rslvHjnt and the left ones).
u8 gSkelPantBones[DYNCHAIN_NUM_PANTS] = {
    SKEL_BONE_RBPNT1, SKEL_BONE_RFPNT1, SKEL_BONE_ROPNT1,
    SKEL_BONE_LBPNT1, SKEL_BONE_LFPNT1, SKEL_BONE_LOPNT1
};
u8 gSkelSleeveBones[DYNCHAIN_NUM_SLEEVES] = {
    SKEL_BONE_RSLVBJNT, SKEL_BONE_RSLVFJNT, SKEL_BONE_RSLVHJNT,
    SKEL_BONE_LSLVBJNT, SKEL_BONE_LSLVFJNT, SKEL_BONE_LSLVHJNT
};
u8 gSkelIKEnabled = 1;                  // the swing IK may run (SKEL_EnableIK)

// Makes each turning link's accumulated turn (vTurn) its bone's IK rotation in the skeleton (pIKRots).
// Links with fTurnShare at 0 are left alone.
static void SKEL_SetIKChainRotations(TIKSkeleton* pIKSkeleton, TIKChain* pChain) {
    int i;
    for (i = 0; i < pChain->nLinks; i++) {
        TIKBone* pLink = &pChain->pLinks[i];
        if (pLink->fTurnShare > 0.0f) {
            Quat_BuildFromVector(pLink->vTurn, pIKSkeleton->pIKRots[pLink->nBone]);
        }
    }
}

// Poses the chain's bones from its links: the first link's bone takes the link's rotation (qRot) and
// position (vOffset); each later bone is placed at its offset (vOffset) from the link before it, turned by
// that link's rotation, and turned by its IK rotation (pIKRots) and its rotation from that link
// (qRot). Only the poses change, not the matrices.
static void SKEL_TransformIKChain(TSkeleton* pSkeleton, TIKChain* pChain) {
    f32 vOffset[4];
    f32 qRot[4];
    int i;
    TIKBone* pLink;
    BonePose* pPose;
    BonePose* pPrevPose;
    int nBone;
    TIKSkeleton* pIKSkeleton = pSkeleton->pIKSkeleton;

    Quat_Copy(pChain->pLinks[0].qRot, pSkeleton->pPoses[pChain->pLinks[0].nBone].qRot);
    Quat_Copy(pChain->pLinks[0].vOffset, pSkeleton->pPoses[pChain->pLinks[0].nBone].vPos);
    for (i = 1; i < pChain->nLinks; i++) {
        pLink = &pChain->pLinks[i];
        nBone = pLink->nBone;
        pPose = &pSkeleton->pPoses[nBone];
        pPrevPose = &pSkeleton->pPoses[pChain->pLinks[pLink->nPrev].nBone];
        Quat_RotateVector(pPrevPose->qRot, pLink->vOffset, vOffset);
        Quat_Add(pPrevPose->vPos, vOffset, pPose->vPos);
        pPose->vPos[3] = 0.0f;
        Quat_Multiply(pIKSkeleton->pIKRots[nBone], pLink->qRot, qRot);
        Quat_Multiply(qRot, pPrevPose->qRot, pPose->qRot);
    }
}

// One IK iteration (cyclic coordinate descent): from link nLast back to link nFirst, turns each
// link with fTurnShare above 0 so the chain's end swings toward pTarget, by fTurnShare of the angle
// between them (none under PI/5000), never about the bone's own y axis or the link's locked axis
// nLockedAxis (-1: none); each turn adds up in the link's vTurn and the IK rotations are then set
// (SKEL_SetIKChainRotations). The chain's end position goes into vEnd. Returns how far the end then
// is from pTarget.
static f32 SKEL_ItterateIKChain(TSkeleton* pSkeleton, TIKChain* pChain, f32* pTarget, int nLast, int nFirst) {
    f32 vEnd[4];
    f32 vMiss[4];
    f32 vToEnd[4];
    f32 vToTarget[4];
    f32 qInverse[4];
    f32 vAxis[4];
    f32 qLocalTurn[4];
    f32 vTurnedToEnd[4];
    f32 qTurn[4];
    f32 vLocalTurn[4];
    TIKSkeleton* pIKSkeleton = pSkeleton->pIKSkeleton;
    TIKBone* pLink;
    int nBone;
    f32 fLengths;
    f32 fAngle;
    f32 fCos;
    int i;

    Vec4_CopyPoint(pSkeleton->pPoses[pChain->pLinks[pChain->nLinks - 1].nBone].vPos, vEnd);
    vToEnd[3] = 0.0f;
    vEnd[3] = 1.0f;
    for (i = nLast; i >= nFirst; i--) {
        pLink = &pChain->pLinks[i];
        if (pLink->fTurnShare > 0.0f) {
            nBone = pLink->nBone;
            LLMath_Subtract3(vEnd, pSkeleton->pPoses[nBone].vPos, vToEnd);
            LLMath_Subtract3(pTarget, pSkeleton->pPoses[nBone].vPos, vToTarget);
            fLengths = sqrtf(LLMath_LengthSquared3(vToEnd) * LLMath_LengthSquared3(vToTarget));
            fCos = LLMath_DotProduct3(vToEnd, vToTarget) / fLengths;
            if (fCos > 1.0f || fCos < -1.0f) {
                fAngle = 0.0f;
            } else {
                fAngle = pLink->fTurnShare * acosf(fCos);
            }
            if (fabsf(fAngle) > PI / 5000.0f) {
                // the turn's axis in the bone's own frame, without its y and locked (nLockedAxis)
                // components
                LLMath_CrossProduct3W0(vToEnd, vToTarget, vAxis);
                Quat_Invert(pSkeleton->pPoses[nBone].qRot, qInverse);
                Quat_RotateVector(qInverse, vAxis, vLocalTurn);
                vLocalTurn[3] = 0.0f;
                vLocalTurn[1] = 0.0f;
                if (pLink->nLockedAxis >= 0) {
                    vLocalTurn[pLink->nLockedAxis] = 0.0f;
                }
                LLMath_Normalize3(vLocalTurn, vLocalTurn);
                LLMath_Scale3(fAngle, vLocalTurn, vLocalTurn);
                LLMath_Add3(vLocalTurn, pLink->vTurn, pLink->vTurn);
                Quat_BuildFromVectorAndScale(vLocalTurn, qLocalTurn, fAngle);
                Quat_RotateVector(pSkeleton->pPoses[nBone].qRot, qLocalTurn, qTurn);
                Quat_RotateVector(qTurn, vToEnd, vTurnedToEnd);
                LLMath_Add3(pSkeleton->pPoses[nBone].vPos, vTurnedToEnd, vEnd);
            }
        }
    }
    SKEL_SetIKChainRotations(pIKSkeleton, pChain);
    vec4flt_Copy3(vEnd, pChain->vEnd);
    LLMath_Subtract3(vEnd, pTarget, vMiss);
    return (f32)Math_Sqrt(LLMath_LengthSquared3(vMiss));
}

static f64 SKEL_OrderSqrtConstants(f64 x) {   // fake match: never called, orders the 0.5 and 3.0 of sqrtf
    return 0.5 * x * (3.0 - x);
}

// Takes the chain's IK off its bones: each link's IK rotation (pIKRots) becomes the identity and
// its bone leaves the skeleton's IK set (aIKBones); all links with bAll, else only those that turn
// (fTurnShare above 0).
static void SKEL_ResetIKChain(TIKSkeleton* pIKSkeleton, TIKChain* pChain, u8 bAll) {
    int i;
    for (i = 0; i < pChain->nLinks; i++) {
        if (bAll || pChain->pLinks[i].fTurnShare > 0.0f) {
            int nBone = pChain->pLinks[i].nBone;
            Quat_IdentifyForMul(pIKSkeleton->pIKRots[nBone]);
            BitArray_ClearBit(pIKSkeleton->aIKBones, nBone);
        }
    }
}

// Copies the chain's IK rotations (pIKRots) into pWeightedRots; below full weight, each is scaled
// down by the weight (a slerp from no rotation) and normalized.
static void SKEL_WeightIKChain(TIKSkeleton* pIKSkeleton, TIKChain* pChain, f32 weight) {
    int i;
    for (i = 0; i < pChain->nLinks; i++) {
        int iBoneID = pChain->pLinks[i].nBone;
        Quat_Copy(pIKSkeleton->pIKRots[iBoneID], pIKSkeleton->pWeightedRots[iBoneID]);
        if (weight < 1.0f) {
            Quat_Slerp(gSkelIdentityQuat, pIKSkeleton->pWeightedRots[iBoneID], weight);
            LLMath_Normalize(pIKSkeleton->pWeightedRots[iBoneID], pIKSkeleton->pWeightedRots[iBoneID]);
        }
    }
}

// Clears the IK solution, but not its weight (fIKWeight): no blend running (fIKBlendLeft), no bone in
// the IK set, no hip offset, and every chain's IK rotations reset (SKEL_ResetIKChain).
void SKEL_ResetIKSkeleton(TIKSkeleton* pIKSkeleton) {
    int i;

    pIKSkeleton->fIKBlendLeft = 0.0f;
    BitArray_ClearArray(pIKSkeleton->aIKBones, SKEL_MAX_BONES);
    vec4flt_Zero(pIKSkeleton->vHipOffset);
    vec4flt_Zero(pIKSkeleton->vHipOffsetWeighted);
    pIKSkeleton->fHipOffsetWeight = 1.0f;
    for (i = 0; i < pIKSkeleton->nChains; i++) {
        SKEL_ResetIKChain(pIKSkeleton, &pIKSkeleton->pChains[i], 1);
    }
}

// Sets the chain's links up from the model's current pose: each link's rotation (qRot) and offset
// (vOffset) from the link before it, taken from its bone's own local ones when that link's bone is
// its parent, else worked out from the two poses (and kept in qKeptRot and vKeptOffset, with
// TIKBONE_KEPT, when the bone's parent comes before the chain's first bone); the first link takes
// its bone's pose. Every turn (vTurn) is cleared and each turning link's bone (fTurnShare above 0)
// joins the skeleton's IK set (aIKBones). vEnd takes the chain end's position.
static void SKEL_InitIKChain(TSkeleton* pSkeleton, TIKChain* pChain) {
    f32 qInverse[4];
    f32 vFromPrev[4];
    int nPrevBone;
    int nBone;
    TIKBone* pLink;
    TBone* pBone;
    TIKSkeleton* pIKSkeleton = pSkeleton->pIKSkeleton;
    int i;
    TIKBone* pPrevLink;
    int nPrev;

    for (i = 0; i < pChain->nLinks; i++) {
        pLink = &pChain->pLinks[i];
        nBone = pLink->nBone;
        nPrev = pLink->nPrev;
        nPrevBone = pChain->pLinks[nPrev].nBone;
        pBone = &pSkeleton->pBones[nBone];
        pLink->uFlags = 0;
        vec4flt_Zero(pLink->vTurn);
        if (pLink->fTurnShare > 0.0f) {
            BitArray_SetBit(pIKSkeleton->aIKBones, pLink->nBone);
        }
        if (i > 0) {
            pPrevLink = &pChain->pLinks[nPrev];
        } else {
            pPrevLink = NULL;
        }
        if (i == 0) {
            Quat_Copy(pSkeleton->pPoses[nBone].qRot, pLink->qRot);
        } else {
            Quat_Copy(pBone->qLocalRot, pLink->qRot);
        }
        if (pPrevLink != NULL && pPrevLink->nBone != pBone->nParent) {
            Quat_Invert(pSkeleton->pPoses[nPrevBone].qRot, qInverse);
            Quat_Multiply(pSkeleton->pPoses[nBone].qRot, qInverse, pLink->qRot);
            LLMath_Subtract(pSkeleton->pPoses[nBone].vPos, pSkeleton->pPoses[nPrevBone].vPos, vFromPrev);
            vFromPrev[3] = 0.0f;
            Quat_RotateVector(qInverse, vFromPrev, pLink->vOffset);
            pLink->vOffset[3] = 0.0f;
            if (pBone->nParent < pChain->pLinks[0].nBone) {
                Quat_Copy(pLink->qRot, pLink->qKeptRot);
                Quat_Copy(pLink->vOffset, pLink->vKeptOffset);
                pLink->uFlags |= TIKBONE_KEPT;
            }
        } else if (i == 0) {
            LLMath_CopyVec(pSkeleton->pPoses[nBone].vPos, pLink->vOffset);
        } else {
            LLMath_CopyVec(pBone->vLocalPos, pLink->vOffset);
        }
    }
    Vec4_CopyPoint(pSkeleton->pPoses[pChain->pLinks[pChain->nLinks - 1].nBone].vPos, pChain->vEnd);
}

// Solves the chain toward pTarget: up to nIterations IK iterations (SKEL_ItterateIKChain over all
// links but the last, then the chain posed again), each error taken from pfnError when one is
// given; stops once the error is below fTolerance.
static void SKEL_SolveIKChain(TSkeleton* pSkeleton, TIKChain* pChain, f32* pTarget, s32 nIterations,
                              f32 (*pfnError)(TSkeleton* pSkeleton, TIKChain* pChain, f32* pTarget),
                              f32 fTolerance) {
    s32 i;
    f32 fError;

    for (i = 0; i < nIterations; i++) {
        fError = SKEL_ItterateIKChain(pSkeleton, pChain, pTarget, pChain->nLinks - 2, 0);
        if (pfnError != NULL) {
            fError = pfnError(pSkeleton, pChain, pTarget);
        }
        SKEL_TransformIKChain(pSkeleton, pChain);
        if (fError < fTolerance) {
            break;
        }
    }
}

// Poses again, with their matrices, the links that hang from a bone before the chain's first
// (TIKBONE_KEPT) and the links after them: a kept link goes to its kept place on the link before it
// (qKeptRot, vKeptOffset), one after it to its bone's own local rotation and position. So a club that hangs
// from the model's first bone follows the wrist the IK has moved. The other links are left as they are.
static void SKEL_TransformIKChainFromBones(TSkeleton* pSkeleton, TIKChain* pChain) {
    f32 vOffset[4];
    TIKBone* pLink;
    int i;
    int nBone;
    int nPrevBone;
    u64 uDone;
    u64 uPrevBit;
    int bKept;
    TBone* pBone;
    BonePose* pPose;
    BonePose* pPrevPose;

    SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_IGDRIVER);  // the answer is not used
    uDone = 0;
    for (i = 0; i < pChain->nLinks; i++) {
        pLink = &pChain->pLinks[i];
        nBone = pLink->nBone;
        nPrevBone = pChain->pLinks[pLink->nPrev].nBone;
        uPrevBit = (u64)1 << nPrevBone;
        bKept = pLink->uFlags & TIKBONE_KEPT;
        if (bKept || (uDone & uPrevBit)) {
            pBone = &pSkeleton->pBones[nBone];
            pPose = &pSkeleton->pPoses[nBone];
            pPrevPose = &pSkeleton->pPoses[nPrevBone];
            if (bKept) {
                Quat_RotateVector(pPrevPose->qRot, pLink->vKeptOffset, vOffset);
                Quat_Multiply(pLink->qKeptRot, pPrevPose->qRot, pPose->qRot);
            } else {
                Quat_RotateVector(pPrevPose->qRot, pBone->vLocalPos, vOffset);
                Quat_Multiply(pBone->qLocalRot, pPrevPose->qRot, pPose->qRot);
            }
            Quat_Add(pPrevPose->vPos, vOffset, pPose->vPos);
            pPose->vPos[3] = 0.0f;
            Quat_QuatToMatrix(pPose->qRot, pSkeleton->pMatrices[nBone]);
            Vec4_CopyPoint(pPose->vPos, pSkeleton->pMatrices[nBone][3]);
            uDone |= (u64)1 << nBone;
        }
    }
}

// SKEL_InitIKSkeleton's IK error for the first chain (the root up to the club head): raises or
// lowers the hips toward the target. The height miss (pTarget's less the chain end's) adds
// fHipFollow of itself to the hip offset vHipOffset[1], held between -fHipLowerMax and
// fHipRaiseMax; the chain's end moves by the miss less what the clamp cut, and the root link's
// height becomes fRootLinkHeight plus the offset. Returns how far the chain's end then is from
// pTarget.
static f32 SKEL_AdjustHipHeight(TSkeleton* pSkeleton, TIKChain* pChain, f32* pTarget) {
    f32 vMiss[4];
    TIKSkeleton* pIKSkeleton = pSkeleton->pIKSkeleton;
    f32 fMissY;

    SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_ROOT);  // the answer is not used
    fMissY = pTarget[1] - pChain->vEnd[1];
    pIKSkeleton->vHipOffset[1] = fMissY * pIKSkeleton->fHipFollow + pIKSkeleton->vHipOffset[1];
    if (pIKSkeleton->vHipOffset[1] > pIKSkeleton->fHipRaiseMax) {
        pChain->vEnd[1] += fMissY - (pIKSkeleton->vHipOffset[1] - pIKSkeleton->fHipRaiseMax);
        pIKSkeleton->vHipOffset[1] = pIKSkeleton->fHipRaiseMax;
    } else if (pIKSkeleton->vHipOffset[1] < -pIKSkeleton->fHipLowerMax) {
        pChain->vEnd[1] += fMissY - (pIKSkeleton->vHipOffset[1] + pIKSkeleton->fHipLowerMax);
        pIKSkeleton->vHipOffset[1] = -pIKSkeleton->fHipLowerMax;
    } else {
        pChain->vEnd[1] += fMissY;
    }
    pChain->pLinks[0].vOffset[1] = pIKSkeleton->fRootLinkHeight + pIKSkeleton->vHipOffset[1];
    LLMath_Subtract3(pTarget, pChain->vEnd, vMiss);
    Vec4_CopyPoint(pChain->vEnd, pSkeleton->pPoses[pChain->pLinks[pChain->nLinks - 1].nBone].vPos);
    return (f32)Math_Sqrt(LLMath_LengthSquared3(vMiss));
}

// On in a round (Character_InitIG), off in the front end (Character_InitFE), whose golfers' models have
// no IK skeleton.
void SKEL_EnableIK(u8 enable) {
    gSkelIKEnabled = enable;
}

// Applies the IK weight to the first IK chain.
static void SKEL_WeightFirstIKChain(TIKSkeleton* pIKSkeleton, f32 weight) {
    SKEL_WeightIKChain(pIKSkeleton, pIKSkeleton->pChains, weight);
}

// Sets how strongly the IK solution is applied (weight, 0..1). At 0 or 1 the skeleton's pUsedRots are
// the IK rotations (pIKRots) as they are; in between, the first chain's are scaled by the weight into
// pWeightedRots and those are used. The hip offset is scaled too, into vHipOffsetWeighted. Nothing
// without an IK skeleton or while the IK is off.
void SKEL_SetIKSolutionWeight(TIKSkeleton* pIKSkeleton, f32 weight) {
    if (pIKSkeleton == NULL || gSkelIKEnabled == 0) return;
    pIKSkeleton->fIKWeight = weight;
    if (0.0f == weight) {
        pIKSkeleton->pUsedRots = pIKSkeleton->pIKRots;
    } else if (1.0f == weight) {
        pIKSkeleton->pUsedRots = pIKSkeleton->pIKRots;
    } else {
        SKEL_WeightFirstIKChain(pIKSkeleton, weight);
        pIKSkeleton->pUsedRots = pIKSkeleton->pWeightedRots;
    }
    pIKSkeleton->fHipOffsetWeight = weight;
    LLMath_Scale3(weight, pIKSkeleton->vHipOffset, pIKSkeleton->vHipOffsetWeighted);
}

// Sets the extra rotation (the quaternion rot) put on the right shoulder while the IK runs
// (SKEL_PreTransformIKSkeleton): the club twist SW_vUIAdjustClub reads off the stick. Below full IK
// weight it is scaled down by the weight. Nothing without an IK skeleton.
void SKEL_SetExtraRightShoulderRotation(TSkeleton* pSkeleton, f32* rot) {
    if (pSkeleton->pIKSkeleton != NULL) {
        Quat_Copy(rot, pSkeleton->pIKSkeleton->qShoulderRot);
        if (pSkeleton->pIKSkeleton->fIKWeight < 1.0f) {
            Quat_Slerp(gSkelIdentityQuat, pSkeleton->pIKSkeleton->qShoulderRot,
                       pSkeleton->pIKSkeleton->fIKWeight);
            LLMath_Normalize(pSkeleton->pIKSkeleton->qShoulderRot, pSkeleton->pIKSkeleton->qShoulderRot);
        }
    }
}

// Before the bones are posed (Character_UpdateAnimation): while nShoulderFrames, which Swing.c sets to 4,
// is above 0, puts the extra right-shoulder rotation (qShoulderRot) on the right shoulder's IK rotation
// (the left's for a left-hander); SKEL_PostTransformIKSkeleton takes it off again and counts down.
// Nothing without an IK skeleton, with the IK off or at no weight.
void SKEL_PreTransformIKSkeleton(TSkeleton* pSkeleton) {
    TIKSkeleton* pIKSkeleton = pSkeleton->pIKSkeleton;
    Quat Q;

    if (pIKSkeleton == NULL) return;
    if (gSkelIKEnabled == 0 || pIKSkeleton->fIKWeight <= 0.0f) return;
    if (pIKSkeleton->nShoulderFrames != 0) {
        Quat_Multiply(pIKSkeleton->qShoulderRot,
                      pIKSkeleton->pIKRots[SKEL_GetBoneIDSwapIfLefty(pSkeleton, SKEL_BONE_RSHLD)], Q);
        Quat_Copy(Q, pSkeleton->pIKSkeleton->pIKRots[SKEL_GetBoneIDSwapIfLefty(pSkeleton, SKEL_BONE_RSHLD)]);
    }
}

// Starts blending the IK out over 0.25 seconds when it has any weight; SKEL_PostTransformIKSkeleton runs
// the blend. Nothing without an IK skeleton or while the IK is off.
void SKEL_RelaxIK(TIKSkeleton* pIKSkeleton) {
    if (pIKSkeleton == NULL || gSkelIKEnabled == 0) return;
    if (pIKSkeleton->fIKWeight > 0.0f) {
        pIKSkeleton->fIKBlendLeft = 0.25f;
        pIKSkeleton->fIKBlendTime = 0.25f;
    }
}

// Starts blending the IK out (relax, when it has any weight) or in (below full weight) over relaxTime
// seconds; a negative time left (fIKBlendLeft) marks a blend in. SKEL_PostTransformIKSkeleton runs
// it. Nothing without an IK skeleton or while the IK is off.
void SKEL_TransitionIK(TIKSkeleton* pIKSkeleton, u8 relax, f32 relaxTime) {
    if (pIKSkeleton == NULL || gSkelIKEnabled == 0) return;
    if (relax) {
        if (pIKSkeleton->fIKWeight > 0.0f) {
            pIKSkeleton->fIKBlendTime = relaxTime;
            pIKSkeleton->fIKBlendLeft = relaxTime;
        }
    } else if (pIKSkeleton->fIKWeight < 1.0f) {
        pIKSkeleton->fIKBlendLeft = -relaxTime;
        pIKSkeleton->fIKBlendTime = relaxTime;
    }
}

// After a golfer's bones are posed each frame (Character_UpdateAnimation), in three steps (for a
// left-hander the right and left sides are swapped):
// 1. Runs a blend of the IK weight (SKEL_RelaxIK, SKEL_TransitionIK): a positive time left (fIKBlendLeft)
//    counts down to 0 and the weight with it, a negative one counts up to 0 and the weight up to 1. At no
//    weight it stops here.
// 2. Takes the extra right-shoulder rotation (qShoulderRot) back off, and puts a club whose place on the
//    right wrist was kept back there (SKEL_TransformIKChainFromBones); while the clip places the club
//    (CHARACTER_CLUB_ON_ORIGIN) and the weight is below 1, only part of the way, by the weight.
// 3. Solves the second chain (the left arm) so the left wrist reaches its place on the club
//    (vLeftHandFromGrip), turns the wrist to its rotation on the club (qLeftHandFromGrip), rebuilds the
//    bones from the left collarbone down and the club's test point, and resets the left arm's chain.
void SKEL_PostTransformIKSkeleton(TCharacter* pChar) {
    f32 vOldGrip[4];
    f32 qOldGrip[4];
    f32 vTarget[4];
    u32 aBits[4];
    f32 qRot[4];
    f32 qInverse[4];
    TSkeleton* pSkeleton = pChar->pSkeleton;
    TIKSkeleton* pIKSkeleton = pSkeleton->pIKSkeleton;
    TIKChain* pChain;
    BonePose* pGrip;
    BonePose* pWrist;
    int nGrip;
    int nWrist;

    if (pIKSkeleton == NULL || gSkelIKEnabled == 0) return;
    if (pIKSkeleton->fIKBlendLeft > 0.0f) {
        pSkeleton->pIKSkeleton->fIKBlendLeft -= gSession.fFrameTime;
        if (pSkeleton->pIKSkeleton->fIKBlendLeft < 0.0f) {
            pSkeleton->pIKSkeleton->fIKBlendLeft = 0.0f;
        }
        SKEL_SetIKSolutionWeight(pSkeleton->pIKSkeleton, pSkeleton->pIKSkeleton->fIKBlendLeft
                                 / pSkeleton->pIKSkeleton->fIKBlendTime);
    } else if (pIKSkeleton->fIKBlendLeft < 0.0f) {
        pIKSkeleton->fIKBlendLeft += gSession.fFrameTime;
        if (pSkeleton->pIKSkeleton->fIKBlendLeft > 0.0f) {
            pSkeleton->pIKSkeleton->fIKBlendLeft = 0.0f;
        }
        SKEL_SetIKSolutionWeight(pSkeleton->pIKSkeleton, 1.0f + pSkeleton->pIKSkeleton->fIKBlendLeft
                                 / pSkeleton->pIKSkeleton->fIKBlendTime);
    }
    if (pIKSkeleton->fIKWeight <= 0.0f) return;

    pChain = &pIKSkeleton->pChains[1];
    if (pIKSkeleton->nShoulderFrames != 0) {
        Quat_Invert(pIKSkeleton->qShoulderRot, qInverse);
        Quat_Multiply(qInverse, pIKSkeleton->pIKRots[SKEL_GetBoneIDSwapIfLefty(pSkeleton, SKEL_BONE_RSHLD)],
                      qRot);
        Quat_Copy(qRot, pIKSkeleton->pIKRots[SKEL_GetBoneIDSwapIfLefty(pSkeleton, SKEL_BONE_RSHLD)]);
        pIKSkeleton->nShoulderFrames--;
    }
    nGrip = SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_IGDRIVER);
    pGrip = &pSkeleton->pPoses[nGrip];
    if (pIKSkeleton->fIKWeight > 0.0f && pIKSkeleton->fIKWeight < 1.0f) {
        Quat_Copy(pGrip->qRot, qOldGrip);
        Quat_Copy(pGrip->vPos, vOldGrip);
    }
    SKEL_TransformIKChainFromBones(pSkeleton, pIKSkeleton->pChains);
    if (pChar->uCharFlags & CHARACTER_CLUB_ON_ORIGIN) {
        if (pIKSkeleton->fIKWeight > 0.0f && pIKSkeleton->fIKWeight < 1.0f) {
            Quat_Slerp(qOldGrip, pGrip->qRot, pIKSkeleton->fIKWeight);
            SKA_BlendVec3(pGrip->vPos, vOldGrip, pGrip->vPos, 1.0f - pIKSkeleton->fIKWeight);
            Quat_QuatToMatrix(pGrip->qRot, pSkeleton->pMatrices[nGrip]);
            Vec4_CopyPoint(pGrip->vPos, pSkeleton->pMatrices[nGrip][3]);
        }
    }
    SKEL_InitIKChain(pSkeleton, pChain);
    SKEL_GetBoneIDSwapIfLefty(pSkeleton, SKEL_BONE_RWRST);  // the answer is not used
    nWrist = SKEL_GetBoneIDSwapIfLefty(pSkeleton, SKEL_BONE_LWRST);
    pWrist = &pSkeleton->pPoses[nWrist];
    Quat_RotateVector(pGrip->qRot, pIKSkeleton->vLeftHandFromGrip, vTarget);
    Quat_Add(vTarget, pGrip->vPos, vTarget);
    vTarget[3] = 0.0f;
    SKEL_SolveIKChain(pSkeleton, pChain, vTarget, pChain->nMaxIterations, NULL, pChain->fTolerance);
    if (pIKSkeleton->fIKWeight < 1.0f) {
        SKEL_WeightIKChain(pIKSkeleton, pChain, pIKSkeleton->fIKWeight);
    }
    Quat_Multiply(pIKSkeleton->qLeftHandFromGrip, pGrip->qRot, pWrist->qRot);
    BitArray_ClearBit(pSkeleton->aRotUpdateBits, nWrist);
    BitArray_ClearArray(aBits, SKEL_MAX_BONES);
    BitArray_SetBit(aBits, SKEL_GetBoneIDSwapIfLefty(pSkeleton, SKEL_BONE_LCOLR));
    SKEL_TransformBones(pSkeleton, aBits);
    LLMath_mat44fltMultiply(pSkeleton->pMatrices[nGrip],
                            (Vec4*)pChar->pClubSet->aClubPoints[pChar->nClubClass],
                            (Vec4*)pChar->aTestPoints[TESTPOINT_CLUB]);
    SKEL_ResetIKChain(pSkeleton->pIKSkeleton, pChain, 0);
}

// Records where the left wrist (the right one for a left-hander) sits on the club: its rotation from the
// club's into the skeleton's qLeftHandFromGrip and its position into vLeftHandFromGrip, where
// SKEL_PostTransformIKSkeleton puts it back each frame. A left-hander's club matrix has its x axis
// flipped (SKEL_TransformBones); it is flipped back first. Nothing without an IK skeleton or while the IK
// is off.
static void SKEL_SaveLeftHandGrip(TCharacter* pChar) {
    f32 mInverse[4][4];
    f32 mFromGrip[4][4];
    f32 mGrip[4][4];
    f32 mFlip[4][4];
    TSkeleton* pSkeleton = pChar->pSkeleton;
    f32 (*pWristMatrix)[4];
    f32 (*pGripMatrix)[4];

    if (pSkeleton->pIKSkeleton == NULL || gSkelIKEnabled == 0) return;
    pWristMatrix = pSkeleton->pMatrices[SKEL_GetBoneIDSwapIfLefty(pSkeleton, SKEL_BONE_LWRST)];
    pGripMatrix = pSkeleton->pMatrices[SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_IGDRIVER)];
    if (pSkeleton->bLeftHanded) {
        LLMath_IdentifyMat(mFlip);
        mFlip[0][0] = -1.0f;
        LLMath_mat44fltMultiplyList(pGripMatrix, mFlip, mGrip, 4);
    } else {
        LLMath_CopyMat44(pGripMatrix, mGrip);
    }
    LLMath_InvertNormalized(mGrip, mInverse);
    LLMath_mat44fltMultiplyList(mInverse, pWristMatrix, mFromGrip, 4);
    Quat_BuildFromMatrix(mFromGrip, pSkeleton->pIKSkeleton->qLeftHandFromGrip);
    LLMath_mat44fltMultiply(mInverse, (Vec4*)pWristMatrix[3],
                            (Vec4*)pSkeleton->pIKSkeleton->vLeftHandFromGrip);
    pSkeleton->pIKSkeleton->vLeftHandFromGrip[3] = 0.0f;
}

// Moves the chain's bones up by fMoveY, in their poses and matrices.
void SKEL_TranslateIKChainY(TSkeleton* pSkeleton, TIKChain* pChain, f32 fMoveY) {
    int i;
    for (i = 0; i < pChain->nLinks; i++) {
        int nBone = pChain->pLinks[i].nBone;
        pSkeleton->pPoses[nBone].vPos[1] += fMoveY;
        pSkeleton->pMatrices[nBone][3][1] += fMoveY;
    }
}

// When the club head (the chain's end) hangs more than 0.1 below pTarget, moves the golfer back
// from it: the drop (eased in between 0.1 and 0.2, at most 0.65, then times 0.75) becomes a
// sideways move, away from the club head, of the chain's root, the model's first bone and
// gSkelIKCharacter's test points. The feet are then put back on the ground (with bResetPos, the
// terrain under them is read first), and the chain takes the height change and is posed again. Returns
// the move (negative), 0 when nothing moved.
static f32 SKEL_AdjustHipPosition(TSkeleton* pSkeleton, TIKChain* pChain, f32* pTarget, int bResetPos) {
    f32 fMoveX;
    f32 fMoveZ;
    f32 fDrop;
    f32 fOldY;
    f32 fScale;
    f32 fMoveY;
    int i;

    fDrop = pChain->vEnd[1] - pTarget[1];
    if (fDrop < -0.1f) {
        if (fDrop > -0.2f) {
            fDrop *= (fDrop - -0.1f) / -0.1f;
        }
        if (fDrop < -0.65f) {
            fDrop = -0.65f;
        }
        fDrop *= 0.75f;
        fMoveX = pChain->vEnd[0] - pChain->pLinks[0].vOffset[0];
        fMoveZ = pChain->vEnd[2] - pChain->pLinks[0].vOffset[2];
        fScale = fDrop / (f32)Math_Sqrt(fMoveX * fMoveX + fMoveZ * fMoveZ);
        fMoveX *= fScale;
        fMoveZ *= fScale;
        pChain->pLinks[0].vOffset[0] += fMoveX;
        pChain->pLinks[0].vOffset[2] += fMoveZ;
        pSkeleton->pBones[0].vLocalPos[0] += fMoveX;
        pSkeleton->pBones[0].vLocalPos[2] += fMoveZ;
        for (i = 0; i < CHARACTER_NUM_TEST_POINTS; i++) {
            gSkelIKCharacter->aTestPoints[i][0] += fMoveX;
            gSkelIKCharacter->aTestPoints[i][2] += fMoveZ;
        }
        if (bResetPos) {
            Character_UpdateFeetTerrainInfo(gSkelIKCharacter, 1);
        }
        fOldY = pSkeleton->pBones[0].vLocalPos[1];
        Character_PlaceFeetOnGround(gSkelIKCharacter);
        fMoveY = pSkeleton->pBones[0].vLocalPos[1] - fOldY;
        pChain->pLinks[0].vOffset[1] += fMoveY;
        pChain->vEnd[1] += fMoveY;
        pChain->vEnd[0] += fMoveX;
        pChain->vEnd[2] += fMoveZ;
        SKEL_TransformIKChain(pSkeleton, pChain);
        return fDrop;
    }
    return 0.0f;
}

// Sets the golfer's IK up for a shot (Character_SetupForShot) toward pTarget, the club head's goal:
// records the left hand on the club (SKEL_SaveLeftHandGrip), sets the first chain (the root up to
// the club head) up from the pose, moves the golfer back when the club head hangs too low
// (SKEL_AdjustHipPosition), resets the hip offset (at most 0.025 up and 0.15 down, 0.025 of each
// miss) and the extra shoulder rotation, solves the chain with SKEL_AdjustHipHeight as its error
// and applies it at full weight. Returns SKEL_AdjustHipPosition's move (0 or negative); 0 while the
// IK is off.
f32 SKEL_InitIKSkeleton(TCharacter* pChar, f32* pTarget, int bResetPos) {
    TSkeleton* pSkeleton = pChar->pSkeleton;
    TIKSkeleton* pIKSkeleton = pSkeleton->pIKSkeleton;
    TIKChain* pChain = pSkeleton->pIKSkeleton->pChains;
    f32 fMove;

    if (pIKSkeleton == NULL || gSkelIKEnabled == 0) return 0.0f;
    gSkelIKCharacter = pChar;
    SKEL_SaveLeftHandGrip(pChar);
    SKEL_InitIKChain(pSkeleton, pChain);
    fMove = SKEL_AdjustHipPosition(pSkeleton, pChain, pTarget, bResetPos);
    pIKSkeleton->fHipRaiseMax = 0.025f;
    pIKSkeleton->fHipLowerMax = 0.15f;
    vec4flt_Zero(pIKSkeleton->vHipOffset);
    vec4flt_Zero(pIKSkeleton->vHipOffsetWeighted);
    pIKSkeleton->fHipOffsetWeight = 1.0f;
    pIKSkeleton->fRootLinkHeight = pChain->pLinks[0].vOffset[1];
    pIKSkeleton->fHipFollow = 0.025f;
    pIKSkeleton->fUnread = 0.05f;
    pIKSkeleton->nShoulderFrames = 0;
    Quat_IdentifyForMul(pIKSkeleton->qShoulderRot);
    SKEL_SolveIKChain(pSkeleton, pChain, pTarget, pChain->nMaxIterations, SKEL_AdjustHipHeight,
                      pChain->fTolerance);
    SKEL_SetIKSolutionWeight(pIKSkeleton, 1.0f);
    pIKSkeleton->fIKBlendLeft = 0.0f;
    return fMove;
}

// Builds an IK chain from its setup: a link per bone, each after the one before it. A model loaded
// left-handed gets the bones of the other side.
static void SKEL_CreateIKChain(TSkeleton* pSkeleton, TIKChain* pChain, TIKChainParams* pParams) {
    int i;
    s8 nPrev = -1;
    TIKBone* pBone;

    pChain->nLinks = pParams->nLinks;
    pChain->nMaxIterations = pParams->nMaxIterations;
    pChain->fTolerance = pParams->fTolerance;
    pChain->pLinks = Circular_MemAllocFunc(pChain->nLinks * sizeof(TIKBone), MEMTYPE_LOW, 64,
                                           "Skeleton.c", 1126);
    for (i = 0; i < pChain->nLinks; i++) {
        pBone = &pChain->pLinks[i];
        pBone->nBone = SKEL_GetBoneIDSwapIfLefty(pSkeleton, pParams->pLinks[i].nBone);
        pBone->nPrev = nPrev;
        nPrev = i;
        pBone->uFlags = 0;
        pBone->nLockedAxis = pParams->pLinks[i].nLockedAxis;
        pBone->fTurnShare = pParams->pLinks[i].fTurnShare;
        pBone->fUnread1 = pParams->pLinks[i].fUnread1;
        pBone->fUnread2 = pParams->pLinks[i].fUnread2;
    }
}

// Makes a model's IK skeleton: an IK chain per setup in pIKInit, the two per-bone IK rotation sets,
// the indexes of the shoulders and upper arms (aUnreadArmBones), and the IK at rest: weight 0, hip
// offset limits 0.1 up and 0.2 down, no extra shoulder rotation.
static TIKSkeleton* SKEL_CreateIKSkeleton(TSkeleton* pSkeleton, TIKInit* pIKInit) {
    int i;
    TIKSkeleton* pIKSkeleton;
    TIKChainParams* pParam = pIKInit->pChainParams;
    s8 numIKChains = pIKInit->nChains;

    pIKSkeleton = Circular_MemAllocFunc(sizeof(TIKSkeleton), MEMTYPE_LOW, 64, "Skeleton.c", 1148);
    pIKSkeleton->nChains = numIKChains;
    pIKSkeleton->pChains = Circular_MemAllocFunc(numIKChains * sizeof(TIKChain), MEMTYPE_LOW, 64,
                                                 "Skeleton.c", 1151);
    for (i = 0; i < pIKSkeleton->nChains; i++) {
        SKEL_CreateIKChain(pSkeleton, &pIKSkeleton->pChains[i], &pParam[i]);
    }
    pIKSkeleton->pUnreadChainParams = pParam;
    pIKSkeleton->pIKRots = Circular_MemAllocFunc(pSkeleton->nBones * sizeof(f32[4]), MEMTYPE_LOW, 64,
                                                 "Skeleton.c", 1159);
    pIKSkeleton->pWeightedRots = Circular_MemAllocFunc(pSkeleton->nBones * sizeof(f32[4]), MEMTYPE_LOW, 64,
                                                       "Skeleton.c", 1160);
    pIKSkeleton->pUsedRots = pIKSkeleton->pIKRots;
    pIKSkeleton->nUnreadClubClass = -1;
    pIKSkeleton->nUnreadClipKey = -1;
    BitArray_ClearArray(pIKSkeleton->aIKBones, SKEL_MAX_BONES);
    pIKSkeleton->nUnread = 0;
    pIKSkeleton->fHipRaiseMax = 0.1f;
    pIKSkeleton->fHipLowerMax = 0.2f;
    vec4flt_Zero(pIKSkeleton->vHipOffset);
    vec4flt_Zero(pIKSkeleton->vHipOffsetWeighted);
    pIKSkeleton->fHipOffsetWeight = 1.0f;
    pIKSkeleton->fRootLinkHeight = 0.0f;
    pIKSkeleton->fHipFollow = 1.0f;
    pIKSkeleton->pClip = NULL;
    pIKSkeleton->fIKBlendLeft = 0.0f;
    pIKSkeleton->aUnreadArmBones[0] = SKEL_GetBoneIDSwapIfLefty(pSkeleton, SKEL_BONE_LSHLD);
    pIKSkeleton->aUnreadArmBones[1] = SKEL_GetBoneIDSwapIfLefty(pSkeleton, SKEL_BONE_LBICTWST);
    pIKSkeleton->aUnreadArmBones[2] = SKEL_GetBoneIDSwapIfLefty(pSkeleton, SKEL_BONE_RSHLD);
    pIKSkeleton->aUnreadArmBones[3] = SKEL_GetBoneIDSwapIfLefty(pSkeleton, SKEL_BONE_RBICTWST);
    SKEL_SetIKSolutionWeight(pIKSkeleton, 0.0f);
    Quat_IdentifyForMul(pIKSkeleton->qShoulderRot);
    pIKSkeleton->nShoulderFrames = 0;
    return pIKSkeleton;
}

// Frees an IK skeleton: its chains' links, the chains, and both rotation sets.
static void SKEL_FreeIKSkeleton(TIKSkeleton* pIKSkeleton) {
    int i;
    for (i = 0; i < pIKSkeleton->nChains; i++) {
        Circular_MemFreeFunc(pIKSkeleton->pChains[i].pLinks);
    }
    Circular_MemFreeFunc(pIKSkeleton->pChains);
    Circular_MemFreeFunc(pIKSkeleton->pWeightedRots);
    Circular_MemFreeFunc(pIKSkeleton->pIKRots);
    Circular_MemFreeFunc(pIKSkeleton);
}

// Makes a character's skeleton from the model data pData: the bone count, the right and left foot
// lengths, then each bone's 8-byte name, parent and position. numExtraBones more bones are added on
// bone 0, named GBall1; a negative count (no caller gives one) asks for that many bones in all.
// pIKInit sets up the swing IK (NULL: none). Every bone is posed, the chains that swing on their own
// are made (the ponytail, the chest, the trouser legs and the sleeves) and the bones' scales start at 1.
TSkeleton* SKEL_LoadFromMem(u8* pData, s8 numExtraBones, TIKInit* pIKInit, int leftHanded) {
    u32 setAllArray[4];
    s8 numBones;
    TSkeleton* pSkeleton;
    int i;

    pSkeleton = Circular_MemAllocFunc(sizeof(TSkeleton), MEMTYPE_LOW, 64, "Skeleton.c", 1228);
    memset(pSkeleton, 0, sizeof(TSkeleton));
    BYTESWAP_SWAPDATA(&pData, (u8*)&pSkeleton->nBones, 4, 4);
    if (numExtraBones < 0) {
        numExtraBones = -numExtraBones - pSkeleton->nBones;
        if (numExtraBones < 0) {
            numExtraBones = 0;
        }
    }
    numBones = pSkeleton->nBones + numExtraBones;
    pSkeleton->pBones = Circular_MemAllocFunc(numBones * sizeof(TBone), MEMTYPE_LOW, 64, "Skeleton.c", 1242);
    BYTESWAP_SWAPDATA(&pData, (u8*)&pSkeleton->fRightFootLen, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&pSkeleton->fLeftFootLen, 4, 4);
    for (i = 0; i < pSkeleton->nBones; i++) {
        BYTESWAP_SWAPDATA(&pData, (u8*)&pSkeleton->pBones[i].uId, 8, -8);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pSkeleton->pBones[i].nParent, 1, 1);
        BYTESWAP_SWAPDATA(&pData, (u8*)pSkeleton->pBones[i].vLocalPos, 0x10, 4);
    }
    for (; i < numBones; i++) {
        pSkeleton->pBones[i].nParent = 0;
        pSkeleton->pBones[i].vLocalPos[0] = 0.0f;
        pSkeleton->pBones[i].vLocalPos[1] = 0.0f;
        pSkeleton->pBones[i].vLocalPos[2] = 0.0f;
        pSkeleton->pBones[i].vLocalPos[3] = 1.0f;
        pSkeleton->pBones[i].uId = *(u64*)gSkelBoneNames[SKEL_BONE_GBALL1];  // the name's first 8 bytes
    }
    pSkeleton->nBones = numBones;
    pSkeleton->pMatrices = Circular_MemAllocFunc(pSkeleton->nBones * sizeof(f32[4][4]), MEMTYPE_LOW, 64,
                                                 "Skeleton.c", 1265);
    pSkeleton->pPoses = Circular_MemAllocFunc(pSkeleton->nBones * sizeof(BonePose), MEMTYPE_LOW, 64,
                                              "Skeleton.c", 1266);
    for (i = 0; i < pSkeleton->nBones; i++) {
        Quat_IdentifyForMul(pSkeleton->pBones[i].qLocalRot);
    }
    BitArray_FillArray(pSkeleton->aRotUpdateBits, SKEL_MAX_BONES);
    BitArray_FillArray(pSkeleton->aPosUpdateBits, SKEL_MAX_BONES);
    pSkeleton->bLeftHanded = leftHanded;
    SKEL_GenerateBoneLookupTable(pSkeleton);
    SKEL_GenerateLeftHandedTable(pSkeleton);
    if (pIKInit != NULL) {
        pSkeleton->pIKSkeleton = SKEL_CreateIKSkeleton(pSkeleton, pIKInit);
    } else {
        pSkeleton->pIKSkeleton = NULL;
    }
    BitArray_FillArray(setAllArray, SKEL_MAX_BONES);
    SKEL_TransformBones(pSkeleton, setAllArray);
    pSkeleton->pPonytailChain = DynChain_Create(pSkeleton, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_TAIL1),
                                                DYNCHAIN_TAIL, 0);
    pSkeleton->pRightChestChain = DynChain_Create(pSkeleton, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RBOOB),
                                                  DYNCHAIN_CHEST, 0);
    pSkeleton->pLeftChestChain = DynChain_Create(pSkeleton, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_LBOOB),
                                                 DYNCHAIN_CHEST, 1);
    for (i = 0; i < DYNCHAIN_NUM_PANTS; i++) {
        pSkeleton->apPantChains[i] = DynChain_Create(pSkeleton,
                                                     SKEL_GetBoneIDIndex(pSkeleton, gSkelPantBones[i]),
                                                     DYNCHAIN_PANT, i);
    }
    for (i = 0; i < DYNCHAIN_NUM_SLEEVES; i++) {
        pSkeleton->apSleeveChains[i] = DynChain_Create(pSkeleton,
                                                       SKEL_GetBoneIDIndex(pSkeleton, gSkelSleeveBones[i]),
                                                       DYNCHAIN_SLEEVE, i);
    }
    for (i = 0; i < pSkeleton->nBones; i++) {
        pSkeleton->aBoneScales[i][0] = 1.0f;
        pSkeleton->aBoneScales[i][1] = 1.0f;
        pSkeleton->aBoneScales[i][2] = 1.0f;
    }
    pSkeleton->pSkinPoses = NULL;
    pSkeleton->pSkinMatrices = NULL;
    return pSkeleton;
}

// Puts every bone's scale back to 1 on all three axes, before the character sliders set them again.
void SKEL_ResetBoneScales(TSkeleton* pSkeleton) {
    int i;
    for (i = 0; i < pSkeleton->nBones; i++) {
        pSkeleton->aBoneScales[i][0] = 1.0f;
        pSkeleton->aBoneScales[i][1] = 1.0f;
        pSkeleton->aBoneScales[i][2] = 1.0f;
    }
}

// Multiplies bone nBone's scale by fScale on the axes in uAxes (SKEL_SCALE_*). The character sliders
// shape the body with it; SKEL_TransformBones applies it.
void SKEL_ScaleBone(TSkeleton* pSkeleton, int nBone, u32 uAxes, f32 fScale) {
    if (nBone < 0 || nBone >= pSkeleton->nBones) return;
    if (uAxes & SKEL_SCALE_X) {
        pSkeleton->aBoneScales[nBone][0] *= fScale;
    }
    if (uAxes & SKEL_SCALE_Y) {
        pSkeleton->aBoneScales[nBone][1] *= fScale;
    }
    if (uAxes & SKEL_SCALE_Z) {
        pSkeleton->aBoneScales[nBone][2] *= fScale;
    }
}

// Works out the pose and matrix of each bone with its bit in changed, and of every bone below one: a
// bone done sets its own bit, and the bones are taken in order, parents before children. A bone's pose
// is its parent's with the bone's local rotation and position on top, each worked out only where
// aRotUpdateBits and aPosUpdateBits have the bone. While the swing IK has weight, its bones are turned by
// it first; the hips are moved by its offset. The matrix takes the bone's scale, and the bone's skinning
// matrix follows it. On the way the right shoulder's half joint is turned to follow its shoulder, once at
// each half joint; the left one is never turned.
void SKEL_TransformBones(TSkeleton* pSkeleton, u32* changed) {
    f32 mScale[4][4];
    f32 mScaled[4][4];
    f32 vPos[4];
    u32 aBoneBit[4];
    u32 aParentBit[4];
    u32 aIKBones[4];
    u32 aUpdateBits[4];
    f32 qRot[4];
    TBone* pBone;
    BonePose* pPose;
    BonePose* pParentPose;
    TIKSkeleton* pIKSkeleton;
    f32 (*pIKRots)[4];
    int iBone;

    BitArray_ClearArray(aBoneBit, SKEL_MAX_BONES);
    BitArray_SetBit(aBoneBit, 0);
    if (pSkeleton->pIKSkeleton != NULL) {
        if (0.0f == pSkeleton->pIKSkeleton->fIKWeight) {
            BitArray_ClearArray(aIKBones, SKEL_MAX_BONES);
        } else {
            BitArray_CopyArray(pSkeleton->pIKSkeleton->aIKBones, aIKBones, SKEL_MAX_BONES);
        }
        pIKRots = pSkeleton->pIKSkeleton->pUsedRots;
    } else {
        BitArray_ClearArray(aIKBones, SKEL_MAX_BONES);
        pIKRots = NULL;
    }
    BitArray_MergeArrayWithOr(pSkeleton->aRotUpdateBits, pSkeleton->aPosUpdateBits, aUpdateBits,
                              SKEL_MAX_BONES);
    LLMath_IdentifyMat(mScale);
    if (BitArray_Intersects(changed, aBoneBit, SKEL_MAX_BONES)) {
        Quat_Copy(pSkeleton->pBones[0].qLocalRot, pSkeleton->pPoses[0].qRot);
        Quat_Copy(pSkeleton->pBones[0].vLocalPos, pSkeleton->pPoses[0].vPos);
        Quat_QuatToMatrix(pSkeleton->pPoses[0].qRot, pSkeleton->pMatrices[0]);
        mScale[0][0] = pSkeleton->aBoneScales[0][0];
        mScale[1][1] = pSkeleton->aBoneScales[0][1];
        mScale[2][2] = pSkeleton->aBoneScales[0][2];
        LLMath_mat44fltMultiplyList(pSkeleton->pMatrices[0], mScale, mScaled, 4);
        LLMath_CopyMat44(mScaled, pSkeleton->pMatrices[0]);
        Vec4_CopyPoint(pSkeleton->pPoses[0].vPos, pSkeleton->pMatrices[0][3]);
        SKEL_UpdateSkinningMatrix(pSkeleton, pSkeleton->pMatrices[0], 0);
    }
    BitArray_ShiftUp(aBoneBit, aBoneBit, 4, 1);    // one word is enough: bit 0 is the only one set

    for (iBone = 1; iBone < pSkeleton->nBones; iBone++) {
        pBone = &pSkeleton->pBones[iBone];
        BitArray_ClearArray(aParentBit, SKEL_MAX_BONES);
        BitArray_SetBit(aParentBit, pBone->nParent);
        if (iBone == SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLDDEF)) {
            SKEL_SetHalfJoint(pSkeleton, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLDDEF),
                              SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLD),
                              pSkeleton->qRightShoulderRest);
            if (BitArray_TestBit(changed, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLD))) {
                BitArray_SetBit(changed, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLDDEF));
            }
            if (BitArray_TestBit(aUpdateBits, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLD))) {
                BitArray_SetBit(aUpdateBits, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLDDEF));
            }
            BitArray_SetBit(pSkeleton->aPosUpdateBits, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLDDEF));
            if (BitArray_TestBit(pSkeleton->aRotUpdateBits,
                                 SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLD))) {
                BitArray_SetBit(pSkeleton->aRotUpdateBits,
                                SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLDDEF));
            }
        } else if (iBone == SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_LSHLDDEF)) {
            // the right half joint again, not the left one
            SKEL_SetHalfJoint(pSkeleton, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLDDEF),
                              SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLD),
                              pSkeleton->qLeftShoulderRest);
            if (BitArray_TestBit(changed, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_LSHLD))) {
                BitArray_SetBit(changed, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_LSHLDDEF));
            }
            if (BitArray_TestBit(aUpdateBits, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_LSHLD))) {
                BitArray_SetBit(aUpdateBits, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_LSHLDDEF));
            }
            BitArray_SetBit(pSkeleton->aPosUpdateBits, SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_LSHLDDEF));
            if (BitArray_TestBit(pSkeleton->aRotUpdateBits,
                                 SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_LSHLD))) {
                BitArray_SetBit(pSkeleton->aRotUpdateBits,
                                SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_LSHLDDEF));
            }
        }
        if (BitArray_Intersects(changed, aBoneBit, SKEL_MAX_BONES) ||
            BitArray_Intersects(changed, aParentBit, SKEL_MAX_BONES)) {
            pPose = &pSkeleton->pPoses[iBone];
            if (BitArray_Intersects(aUpdateBits, aBoneBit, SKEL_MAX_BONES)) {
                pParentPose = &pSkeleton->pPoses[pBone->nParent];
                if (BitArray_Intersects(pSkeleton->aPosUpdateBits, aBoneBit, SKEL_MAX_BONES)) {
                    Quat_RotateVector(pParentPose->qRot, pBone->vLocalPos, vPos);
                    Quat_Add(pParentPose->vPos, vPos, pPose->vPos);
                    pPose->vPos[3] = 0.0f;
                    if (iBone == 1) {     // the hips
                        pIKSkeleton = pSkeleton->pIKSkeleton;
                        if (pIKSkeleton != NULL && 0.0f != pIKSkeleton->fHipOffsetWeight) {
                            LLMath_Add3(pPose->vPos, pIKSkeleton->vHipOffsetWeighted, pPose->vPos);
                        }
                    }
                }
                if (BitArray_Intersects(pSkeleton->aRotUpdateBits, aBoneBit, SKEL_MAX_BONES)) {
                    if (BitArray_Intersects(aIKBones, aBoneBit, SKEL_MAX_BONES)) {
                        Quat_Multiply(pIKRots[iBone], pBone->qLocalRot, qRot);
                        Quat_Multiply(qRot, pParentPose->qRot, pPose->qRot);
                    } else {
                        Quat_Multiply(pBone->qLocalRot, pParentPose->qRot, pPose->qRot);
                    }
                }
            }
            Quat_QuatToMatrix(pPose->qRot, pSkeleton->pMatrices[iBone]);
            mScale[0][0] = pSkeleton->aBoneScales[iBone][0];
            mScale[1][1] = pSkeleton->aBoneScales[iBone][1];
            mScale[2][2] = pSkeleton->aBoneScales[iBone][2];
            if (pSkeleton->bLeftHanded && iBone == SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_IGDRIVER)) {
                mScale[0][0] = -mScale[0][0];   // the club is mirrored
            }
            LLMath_mat44fltMultiplyList(pSkeleton->pMatrices[iBone], mScale, mScaled, 4);
            LLMath_CopyMat44(mScaled, pSkeleton->pMatrices[iBone]);
            Vec4_CopyPoint(pPose->vPos, pSkeleton->pMatrices[iBone][3]);
            SKEL_UpdateSkinningMatrix(pSkeleton, pSkeleton->pMatrices[iBone], iBone);
            BitArray_MergeArrayWithOr(changed, aBoneBit, changed, SKEL_MAX_BONES);
        }
        BitArray_ShiftUp(aBoneBit, aBoneBit, SKEL_MAX_BONES, 1);
    }
    BitArray_FillArray(pSkeleton->aRotUpdateBits, SKEL_MAX_BONES);
    BitArray_FillArray(pSkeleton->aPosUpdateBits, SKEL_MAX_BONES);
}

// Puts a pose on the skeleton: the rotations and positions pSkeletonState has (aRotBits, aPosBits)
// become the bones' own. With bTransform the bones are then worked out (SKEL_TransformBones).
// For a left-hander the pose is mirrored: each rotation goes to the same bone of the other side
// (aSwapIndex), whose bit is set in pSkeletonState too; the root, and the club when it hangs from bone 0,
// are also turned half a turn in pitch, and z is negated in the root's, the ball's and the club's
// positions (x in the club's when it hangs from another bone).
void SKEL_UpdateState(TSkeleton* pSkeleton, TSkeletonState* pSkeletonState, u8 bTransform) {
    u32 rotChange[4];
    u32 tranChange[4];
    u32 mergedChange[4];
    f32 qHalfTurn[4];
    int iBone;

    BitArray_CopyArray(pSkeletonState->aRotBits, rotChange, SKEL_MAX_BONES);
    BitArray_CopyArray(pSkeletonState->aPosBits, tranChange, SKEL_MAX_BONES);
    for (iBone = 0; iBone < pSkeleton->nBones; iBone++) {
        if (BitArray_TestBit(rotChange, iBone)) {
            if (pSkeleton->bLeftHanded) {
                if (iBone == SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_ROOT)) {
                    Legacy_Quat_BuildFromPitch(PI, qHalfTurn);
                    Quat_Multiply(pSkeletonState->aBones[iBone].qRot, qHalfTurn,
                                  pSkeleton->pBones[pSkeleton->aSwapIndex[iBone]].qLocalRot);
                    BitArray_SetBit(pSkeletonState->aRotBits, pSkeleton->aSwapIndex[iBone]);
                } else if (iBone == SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_IGDRIVER)) {
                    if (pSkeleton->pBones[iBone].nParent == 0) {
                        Legacy_Quat_BuildFromPitch(PI, qHalfTurn);
                        Quat_Multiply(pSkeletonState->aBones[iBone].qRot, qHalfTurn,
                                      pSkeleton->pBones[pSkeleton->aSwapIndex[iBone]].qLocalRot);
                        BitArray_SetBit(pSkeletonState->aRotBits, pSkeleton->aSwapIndex[iBone]);
                    } else {
                        Quat_Copy(pSkeletonState->aBones[iBone].qRot,
                                  pSkeleton->pBones[pSkeleton->aSwapIndex[iBone]].qLocalRot);
                        BitArray_SetBit(pSkeletonState->aRotBits, pSkeleton->aSwapIndex[iBone]);
                    }
                } else {
                    Quat_Copy(pSkeletonState->aBones[iBone].qRot,
                              pSkeleton->pBones[pSkeleton->aSwapIndex[iBone]].qLocalRot);
                    BitArray_SetBit(pSkeletonState->aRotBits, pSkeleton->aSwapIndex[iBone]);
                }
            } else {
                Quat_Copy(pSkeletonState->aBones[iBone].qRot, pSkeleton->pBones[iBone].qLocalRot);
            }
        }
        if (BitArray_TestBit(tranChange, iBone)) {
            if (pSkeleton->bLeftHanded
                && (iBone == SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_ROOT)
                    || iBone == SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_GBALL1))) {
                Quat_Copy(pSkeletonState->aBones[iBone].vPos, pSkeleton->pBones[iBone].vLocalPos);
                pSkeleton->pBones[iBone].vLocalPos[2] = -pSkeleton->pBones[iBone].vLocalPos[2];
            } else if (pSkeleton->bLeftHanded
                       && iBone == SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_IGDRIVER)) {
                if (pSkeleton->pBones[iBone].nParent == 0) {
                    Quat_Copy(pSkeletonState->aBones[iBone].vPos, pSkeleton->pBones[iBone].vLocalPos);
                    pSkeleton->pBones[iBone].vLocalPos[2] = -pSkeleton->pBones[iBone].vLocalPos[2];
                } else {
                    Quat_Copy(pSkeletonState->aBones[iBone].vPos, pSkeleton->pBones[iBone].vLocalPos);
                    pSkeleton->pBones[iBone].vLocalPos[0] = -pSkeleton->pBones[iBone].vLocalPos[0];
                }
            } else {
                Quat_Copy(pSkeletonState->aBones[iBone].vPos, pSkeleton->pBones[iBone].vLocalPos);
            }
        }
    }
    if (bTransform) {
        BitArray_MergeArrayWithOr(pSkeletonState->aPosBits, pSkeletonState->aRotBits, mergedChange,
                                  SKEL_MAX_BONES);
        SKEL_TransformBones(pSkeleton, mergedChange);
    }
}

// Blends poses pA and pB into pOut for nCount bones from nFirstBone on: fWeight 0 is pA, 1 is pB. Only
// bones both poses let blend are done (aRotBlendBits, aPosBlendBits), and pOut's aRotBits and aPosBits
// say which those were. The animation blender uses it on a node's two children.
void SKEL_BlendPoses(int nFirstBone, int nCount, TSkeletonState* pA, TSkeletonState* pB,
                     TSkeletonState* pOut, f32 fWeight) {
    u32 aBoneBit[4];
    u32 aPosBlend[4];
    u32 aRotBlend[4];
    int iBone;
    int nLastBone;

    BitArray_MergeArrayWithAnd(pA->aPosBlendBits, pB->aPosBlendBits, aPosBlend, SKEL_MAX_BONES);
    BitArray_MergeArrayWithAnd(pA->aRotBlendBits, pB->aRotBlendBits, aRotBlend, SKEL_MAX_BONES);
    BitArray_ClearArray(aBoneBit, SKEL_MAX_BONES);
    BitArray_SetBit(aBoneBit, nFirstBone);
    nLastBone = nFirstBone + nCount - 1;
    BitArray_ClearArray(pOut->aRotBits, SKEL_MAX_BONES);
    BitArray_ClearArray(pOut->aPosBits, SKEL_MAX_BONES);
    for (iBone = nFirstBone; iBone <= nLastBone; iBone++) {
        if (BitArray_Intersects(aRotBlend, aBoneBit, SKEL_MAX_BONES)) {
            SKA_BlendQuat(pA->aBones[iBone].qRot, pB->aBones[iBone].qRot, pOut->aBones[iBone].qRot, fWeight);
            BitArray_MergeArrayWithOr(pOut->aRotBits, aBoneBit, pOut->aRotBits, SKEL_MAX_BONES);
        }
        if (BitArray_Intersects(aPosBlend, aBoneBit, SKEL_MAX_BONES)) {
            SKA_BlendVec3(pA->aBones[iBone].vPos, pB->aBones[iBone].vPos, pOut->aBones[iBone].vPos, fWeight);
            BitArray_MergeArrayWithOr(pOut->aPosBits, aBoneBit, pOut->aPosBits, SKEL_MAX_BONES);
        }
        BitArray_ShiftUp(aBoneBit, aBoneBit, SKEL_MAX_BONES, 1);
    }
}

// Starts the module: sets gSkelIdentityQuat and the dynamic chains' settings (DynChain.c).
void SKEL_InitModule(void) {
    Quat_IdentifyForMul(gSkelIdentityQuat);
    DynChain_Init();
}

void SKEL_CloseModule(void) {
    DynChain_Shutdown();
}

// Frees a skeleton and everything it holds.
void SKEL_Free(TSkeleton* pSkeleton) {
    int i;

    Circular_MemFreeFunc(pSkeleton->pBones);
    Circular_MemFreeFunc(pSkeleton->pMatrices);
    Circular_MemFreeFunc(pSkeleton->pPoses);
    if (pSkeleton->pPonytailChain != NULL) {
        DynChain_Destroy(pSkeleton->pPonytailChain);
    }
    if (pSkeleton->pRightChestChain != NULL) {
        DynChain_Destroy(pSkeleton->pRightChestChain);
    }
    if (pSkeleton->pLeftChestChain != NULL) {
        DynChain_Destroy(pSkeleton->pLeftChestChain);
    }
    for (i = 0; i < DYNCHAIN_NUM_PANTS; i++) {
        if (pSkeleton->apPantChains[i] != NULL) {
            DynChain_Destroy(pSkeleton->apPantChains[i]);
        }
    }
    for (i = 0; i < DYNCHAIN_NUM_SLEEVES; i++) {
        if (pSkeleton->apSleeveChains[i] != NULL) {
            DynChain_Destroy(pSkeleton->apSleeveChains[i]);
        }
    }
    if (pSkeleton->pIKSkeleton != NULL) {
        SKEL_FreeIKSkeleton(pSkeleton->pIKSkeleton);
    }
    Circular_MemFreeFunc(pSkeleton);
}

// Finds each bone id's index in the model (aBoneIndex; SKEL_NO_BONE for a bone it lacks) by matching the
// model's bone names with gSkelBoneNames. Id 0 is bone 0. The club bone goes by the club's own
// name: of the bones no id matches, the first one named in gSkelClubBoneNames becomes SKEL_BONE_IGDRIVER.
static void SKEL_GenerateBoneLookupTable(TSkeleton* pSkeleton) {
    char name[9];
    u8 aUnknown[SKEL_MAX_UNKNOWN_BONES];
    int nUnknown = 0;
    s32 i;
    int j;
    s32 refID;

    pSkeleton->aBoneIndex[0] = 0;
    for (i = 1; i < SKEL_NUM_BONE_IDS; i++) {
        pSkeleton->aBoneIndex[i] = SKEL_NO_BONE;
    }
    for (i = 1; i < pSkeleton->nBones; i++) {
        strncpy(name, (char*)&pSkeleton->pBones[i].uId, 8);
        name[8] = '\0';
        for (refID = 0; refID < SKEL_NUM_BONE_IDS; refID++) {
            if (strcmp(name, gSkelBoneNames[refID]) == 0) {
                pSkeleton->aBoneIndex[refID] = i;
                break;
            }
        }
        if (refID == SKEL_NUM_BONE_IDS && nUnknown < SKEL_MAX_UNKNOWN_BONES) {
            aUnknown[nUnknown] = i;
            nUnknown++;
        }
    }
    if (nUnknown != 0) {
        for (j = 0; j < nUnknown; j++) {
            strncpy(name, (char*)&pSkeleton->pBones[aUnknown[j]].uId, 8);
            name[8] = '\0';
            for (refID = 0; refID < sizeof(gSkelClubBoneNames) / sizeof(gSkelClubBoneNames[0]); refID++) {
                if (strcmp(gSkelClubBoneNames[refID], name) == 0) {
                    pSkeleton->aBoneIndex[SKEL_BONE_IGDRIVER] = aUnknown[j];
                    return;
                }
            }
        }
    }
}

// Finds the bone a left-hander's pose uses in place of each bone (aSwapIndex): itself, or for an arm, hand
// or leg bone (gSkelLeftHandedPairs) the same bone of the other side, when the model has both.
static void SKEL_GenerateLeftHandedTable(TSkeleton* pSkeleton) {
    int i;
    int regBoneID;
    int leftBoneID;

    pSkeleton->aSwapIndex[0] = 0;
    for (i = 1; i < SKEL_NUM_BONE_IDS; i++) {
        pSkeleton->aSwapIndex[i] = i;
    }
    for (i = 0; i < SKEL_NUM_LEFT_HANDED_PAIRS; i++) {
        regBoneID = SKEL_GetBoneIDIndex(pSkeleton, gSkelLeftHandedPairs[i][0]);
        leftBoneID = SKEL_GetBoneIDIndex(pSkeleton, gSkelLeftHandedPairs[i][1]);
        if (regBoneID != SKEL_NO_BONE && leftBoneID != SKEL_NO_BONE) {
            pSkeleton->aSwapIndex[regBoneID] = leftBoneID;
        }
    }
}

// The index of the bone named boneName (its first 8 characters as a u64), -1 for none.
int SKEL_GetBoneIDFromNameID(TSkeleton* pSkeleton, u64 boneName) {
    int i;
    for (i = 0; i < pSkeleton->nBones; i++) {
        if (pSkeleton->pBones[i].uId == boneName) {
            return i;
        }
    }
    return -1;
}

// Moves one of the skeleton's dynamic chains (ponytail, chest, trouser leg, sleeve) on by fDelta.
void SKEL_UpdateDynChain(TSkeleton* pSkeleton, struct DynChain* pChain, f32 fDelta) {
    DynChain_Update(pSkeleton, pChain, fDelta);
}

// Keeps the rest rotations of the shoulders' half joints from pSkeletonState, the skin's rest pose, for
// SKEL_TransformBones. The left one is taken from the right half joint too.
void SKEL_InitHalfJoints(TSkeleton* pSkeleton, TSkeletonState* pSkeletonState) {
    int nRight = SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLDDEF);
    int nLeft = SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_RSHLDDEF);

    if (nRight != SKEL_NO_BONE) {
        Quat_Copy(pSkeletonState->aBones[nRight].qRot, pSkeleton->qRightShoulderRest);
    }
    if (nLeft != SKEL_NO_BONE) {
        Quat_Copy(pSkeletonState->aBones[nLeft].qRot, pSkeleton->qLeftShoulderRest);
    }
}

// Turns half joint nHalfJoint halfway from its rest rotation qRest to joint nJoint's rotation, so that the
// skin at the shoulder follows the arm's turn only half as far.
static void SKEL_SetHalfJoint(TSkeleton* pSkeleton, int nHalfJoint, int nJoint, f32* qRest) {
    Quat_Copy(qRest, pSkeleton->pBones[nHalfJoint].qLocalRot);
    Quat_Slerp(pSkeleton->pBones[nJoint].qLocalRot, pSkeleton->pBones[nHalfJoint].qLocalRot, 0.5f);
}

// Gives the skeleton its skin's bone poses; no skinning matrix is made without them.
void SKEL_SetSkinBonePoses(TSkeleton* pSkeleton, BonePose* pPoses) {
    pSkeleton->pSkinPoses = pPoses;
}

// Gives the skeleton the skin's nMatrices matrices to keep up to date (Skin.pSkinMatrices); NULL and 0 take
// them back.
void SKEL_SetSkinningMatrices(TSkeleton* pSkeleton, f32 (*pMatrices)[4][4], s32 nMatrices) {
    pSkeleton->pSkinMatrices = pMatrices;
    pSkeleton->nSkinMatrices = nMatrices;
}

// Gives the skeleton the skin's world-to-bone matrices in its rest pose, one per bone (Skin.pWorld2Bone).
void SKEL_SetDefaultWorld2BoneMatrices(TSkeleton* pSkel, f32 (*pMat)[4][4]) {
    pSkel->pWorld2Bone = pMat;
}

// Makes the skinning matrix of bone index, which moves the skin from its rest pose to the bone's place now:
// its world-to-bone matrix, then bone2World. Does nothing for a bone past the skin's, or before the skin has
// given its poses and matrices.
void SKEL_UpdateSkinningMatrix(TSkeleton* pSkeleton, f32 (*bone2World)[4], int index) {
    if (index >= pSkeleton->nSkinMatrices || pSkeleton->pSkinPoses == NULL ||
        pSkeleton->pSkinMatrices == NULL || pSkeleton->pWorld2Bone == NULL) {
        return;
    }
    LLMath_mat44fltMultiplyList(bone2World, pSkeleton->pWorld2Bone[index], pSkeleton->pSkinMatrices[index],
                                4);
}

// Makes every bone's skinning matrix again from its matrix now.
void SKEL_UpdateAllSkinningMatrices(TSkeleton* pSkeleton) {
    int i;
    for (i = 0; i < pSkeleton->nBones; i++) {
        SKEL_UpdateSkinningMatrix(pSkeleton, pSkeleton->pMatrices[i], i);
    }
}

// Square root of a float (the C library's): three Newton steps from the processor's estimate of
// 1 / sqrt(x). x itself when x <= 0.
f32 sqrtf(f32 x) {
    volatile f32 y;
    f64 guess;

    if (x > 0.0f) {
        guess = __frsqrte((f64)x);
        guess = 0.5 * guess * (3.0 - guess * guess * x);
        guess = 0.5 * guess * (3.0 - guess * guess * x);
        guess = 0.5 * guess * (3.0 - guess * guess * x);
        y = (f32)(x * guess);
        return y;
    }
    return x;
}

void vec4flt_Zero(f32* vec) {
    LLMath_CopyVec(gVec4Zero, vec);
}

// dest = src1 + src2 (x, y and z; dest's w as it was).
static asm void LLMath_Add3(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}

// dest = src1 - src2 (x, y and z; dest's w as it was).
static asm void LLMath_Subtract3(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}

// dest becomes src1 - src2 (x, y, z and w).
static asm void LLMath_Subtract(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 0, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 0, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 0, 0
    blr
}

// Moves each bit of sourceArray nShift places up into destArray (bit i to bit i + nShift), over the
// whole words that hold numBits bits; what goes past the last word is lost. nShift is 1 to 31.
static void BitArray_ShiftUp(u32* sourceArray, u32* destArray, u32 numBits, u32 nShift) {
    u32 uWord;
    u32 i;
    u32 j;
    u32 uCarry = 0;
    u32 uCarryMask = 0;

    for (i = 0; i < nShift; i++) {
        uCarryMask |= 1 << (31 - i);
    }
    for (j = 0; j < (numBits + 31) >> 5; j++) {
        uWord = sourceArray[j];
        destArray[j] = uWord << nShift;
        destArray[j] |= uCarry >> (32 - nShift);
        uCarry = uCarryMask & uWord;
    }
}

// Copies the whole words that hold numBits bits of sourceArray to destArray; nothing when either is NULL.
void BitArray_CopyArray(u32* sourceArray, u32* destArray, u32 numBits) {
    u32 nWords;
    u32 i;

    if (destArray == NULL || sourceArray == NULL) return;
    nWords = (numBits + 31) >> 5;
    for (i = 0; i < nWords; i++) {
        destArray[i] = sourceArray[i];
    }
}
