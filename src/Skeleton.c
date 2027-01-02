// Skeleton.c: the golfer's skeleton: loads a character's bones (TSkeleton) and poses them from an
// animation, and runs the swing IK (TIKSkeleton), which puts the club head at the ball by turning the
// spine and right arm and moving the hips, and the left hand on the grip.

#include "character.h"
#include "charstate.h"
#include "golfer.h"
#include "unsorted/cull.h"

f32 gSkelIdentityQuat[4];              // the identity rotation (quaternion), set by SKEL_InitModule
struct Character* gSkelIKCharacter;     // the character SKEL_InitIKSkeleton last set the IK up for

static void SKEL_TransformIKChain(TSkeleton* pSkeleton, TIKChain* pChain);
static f32  SKEL_ItterateIKChain(TSkeleton* pSkeleton, TIKChain* pChain, f32* pTarget, int nLast, int nFirst);
static void SKEL_InitIKChain(TSkeleton* pSkeleton, TIKChain* pChain);
static void SKEL_TransformIKChainFromBones(TSkeleton* pSkeleton, TIKChain* pChain);
static f32  SKEL_AdjustHipHeight(TSkeleton* pSkeleton, TIKChain* pChain, f32* pTarget);
static void SKEL_SetHalfJoint(TSkeleton* pModel, int nBone, int nJoint, f32* pRest);
static void LLMath_Add3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Subtract(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void BitArray_ShiftUp(u32* aSrc, u32* aDst, u32 nBits, u32 nShift);
static void SKEL_GenerateBoneLookupTable(TSkeleton* pModel);
static void SKEL_GenerateLeftHandedTable(TSkeleton* pModel);
static TIKSkeleton* SKEL_CreateIKSkeleton(TSkeleton* pSkeleton, TIKInit* pIKInit);

// Names the club bone (SKEL_BONE_IGDRIVER) can go by in a model (SKEL_GenerateBoneLookupTable).
char* gSkelClubBoneNames[5] = { "IGDriver", "IGputter", "IGiron3", "IGiron7", "IGwedge" };

// The bones of each arm, hand and leg, each with its partner on the other side, both ways round. A
// left-handed golfer's pose puts each bone's rotation on its partner (SKEL_GenerateLeftHandedTable
// reads the first 41; the last two are empty).
u8 gSkelLeftHandedPairs[42][2] = {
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

// The top bones of the model's dynamic chains (SKEL_LoadFromMem): the trouser legs (rbpnt1,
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
            fLengths = Math_Sqrtf(LLMath_LengthSquared3(vToEnd) * LLMath_LengthSquared3(vToTarget));
            fCos = LLMath_DotProduct3(vToEnd, vToTarget) / fLengths;
            if (fCos > 1.0f || fCos < -1.0f) {
                fAngle = 0.0f;
            } else {
                fAngle = pLink->fTurnShare * acosf(fCos);
            }
            if (fabsf(fAngle) > PI / 5000.0f) {
                // the turn's axis in the bone's own frame, without its y and locked (nLockedAxis)
                // components
                vec4flt_CrossProduct(vToEnd, vToTarget, vAxis);
                Quat_Invert(pSkeleton->pPoses[nBone].qRot, qInverse);
                Quat_RotateVector(qInverse, vAxis, vLocalTurn);
                vLocalTurn[3] = 0.0f;
                vLocalTurn[1] = 0.0f;
                if (pLink->nLockedAxis >= 0) {
                    vLocalTurn[pLink->nLockedAxis] = 0.0f;
                }
                LLMath_Normalize3(vLocalTurn, vLocalTurn);
                Vec3_Scale(fAngle, vLocalTurn, vLocalTurn);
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

static f64 Skeleton_StrippedFn(f64 x) {   // fake match: never called, orders the 0.5 and 3.0 of Math_Sqrtf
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

// Poses again, with their matrices, the links that hang from a bone outside the chain (TIKBONE_KEPT)
// and the links after them: a kept link goes to its kept place on the link before it (qKeptRot,
// vKeptOffset), one after it to its bone's own local rotation and position. So a club bone parented to
// the model's root follows the wrist the IK has moved. The other links are left as they are.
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
// without a skeleton or while the IK is off.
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
    Vec3_Scale(weight, pIKSkeleton->vHipOffset, pIKSkeleton->vHipOffsetWeighted);
}

// Sets the extra rotation (the quaternion rot) put on the right shoulder while the IK runs
// (SKEL_PreTransformIKSkeleton): the club twist SW_vUIAdjustClub reads off the stick. Below full IK
// weight it is scaled down by the weight. Nothing without a skeleton.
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
// Nothing without a skeleton, with the IK off or at no weight.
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
// the blend. Nothing without a skeleton or while the IK is off.
void SKEL_RelaxIK(TIKSkeleton* pIKSkeleton) {
    if (pIKSkeleton == NULL || gSkelIKEnabled == 0) return;
    if (pIKSkeleton->fIKWeight > 0.0f) {
        pIKSkeleton->fIKBlendLeft = 0.25f;
        pIKSkeleton->fIKBlendTime = 0.25f;
    }
}

// Starts blending the IK out (relax, when it has any weight) or in (below full weight) over relaxTime
// seconds; a negative time left (fIKBlendLeft) marks a blend in. SKEL_PostTransformIKSkeleton runs
// it. Nothing without a skeleton or while the IK is off.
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
//    (CHARACTER_CLUB_ON_ROOT) and the weight is below 1, only part of the way, by the weight.
// 3. Solves the second chain (the left arm) so the left wrist reaches its place on the club
//    (vLeftHandFromGrip), turns the wrist to its rotation on the club (qLeftHandFromGrip), rebuilds the
//    bones from the left collarbone down and the club's test point, and resets the left arm's chain.
void SKEL_PostTransformIKSkeleton(Character* pChar) {
    f32 vOldGrip[4];
    f32 qOldGrip[4];
    f32 vTarget[4];
    u32 aBits[4];
    f32 qRot[4];
    f32 qInverse[4];
    TSkeleton* pSkeleton = pChar->pModel;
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
    if (pChar->uCharFlags & CHARACTER_CLUB_ON_ROOT) {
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
                            (Vec4*)pChar->aTestPoints[4]);
    SKEL_ResetIKChain(pSkeleton->pIKSkeleton, pChain, 0);
}

// Records where the left wrist (the right one for a left-hander) sits on the club: its rotation from the
// club's into the skeleton's qLeftHandFromGrip and its position into vLeftHandFromGrip, where
// SKEL_PostTransformIKSkeleton puts it back each frame. A left-hander's club matrix has its x axis
// flipped (SKEL_TransformBones); it is flipped back first. Nothing without a skeleton or while the IK is
// off.
static void SKEL_SaveLeftHandGrip(Character* pChar) {
    f32 mInverse[4][4];
    f32 mFromGrip[4][4];
    f32 mGrip[4][4];
    f32 mFlip[4][4];
    TSkeleton* pSkeleton = pChar->pModel;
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
f32 SKEL_InitIKSkeleton(Character* pChar, f32* pTarget, int bResetPos) {
    TSkeleton* pSkeleton = pChar->pModel;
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

// Loads a character model from pData (read through BYTESWAP_SWAPDATA): its bone count, two floats
// (fLeftFootLen, fRightFootLen), then per bone its 8-byte name, parent and position. nExtra more
// bones are added at the root, named GBall1 (0x54); a negative nExtra asks for that many bones in
// all. Then its matrices and poses, the bone lookup and left-handed tables (bLeftHanded), its IK
// skeleton when pIKInit is given, every bone posed, its dynamic chains (the tail1 hair, the chest,
// gSkelPantBones' and gSkelSleeveBones' six each) and every bone's scale at 1.
TSkeleton* SKEL_LoadFromMem(u8* pData, s8 nExtra, TIKInit* pIKInit, int bLeftHanded) {
    u32 aAll[4];
    s8 nTotal;
    TSkeleton* pModel;
    int i;

    pModel = Circular_MemAllocFunc(sizeof(TSkeleton), MEMTYPE_LOW, 64, "Skeleton.c", 1228);
    memset(pModel, 0, sizeof(TSkeleton));
    BYTESWAP_SWAPDATA(&pData, (u8*)&pModel->nBones, 4, 4);
    if (nExtra < 0) {
        nExtra = -nExtra - pModel->nBones;
        if (nExtra < 0) {
            nExtra = 0;
        }
    }
    nTotal = pModel->nBones + nExtra;
    pModel->pBones = Circular_MemAllocFunc(nTotal * sizeof(TBone), MEMTYPE_LOW, 64, "Skeleton.c", 1242);
    BYTESWAP_SWAPDATA(&pData, (u8*)&pModel->fRightFootLen, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&pModel->fLeftFootLen, 4, 4);
    for (i = 0; i < pModel->nBones; i++) {
        BYTESWAP_SWAPDATA(&pData, (u8*)&pModel->pBones[i].uId, 8, -8);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pModel->pBones[i].nParent, 1, 1);
        BYTESWAP_SWAPDATA(&pData, (u8*)pModel->pBones[i].vLocalPos, 0x10, 4);
    }
    for (; i < nTotal; i++) {
        pModel->pBones[i].nParent = 0;
        pModel->pBones[i].vLocalPos[0] = 0.0f;
        pModel->pBones[i].vLocalPos[1] = 0.0f;
        pModel->pBones[i].vLocalPos[2] = 0.0f;
        pModel->pBones[i].vLocalPos[3] = 1.0f;
        pModel->pBones[i].uId = *(u64*)gSkelBoneNames[SKEL_BONE_GBALL1];  // the name's first 8 bytes
    }
    pModel->nBones = nTotal;
    pModel->pMatrices = Circular_MemAllocFunc(pModel->nBones * sizeof(f32[4][4]), MEMTYPE_LOW, 64,
                                              "Skeleton.c", 1265);
    pModel->pPoses = Circular_MemAllocFunc(pModel->nBones * sizeof(BonePose), MEMTYPE_LOW, 64,
                                           "Skeleton.c", 1266);
    for (i = 0; i < pModel->nBones; i++) {
        Quat_IdentifyForMul(pModel->pBones[i].qLocalRot);
    }
    BitArray_FillArray(pModel->aRotUpdateBits, SKEL_MAX_BONES);
    BitArray_FillArray(pModel->aPosUpdateBits, SKEL_MAX_BONES);
    pModel->bLeftHanded = bLeftHanded;
    SKEL_GenerateBoneLookupTable(pModel);
    SKEL_GenerateLeftHandedTable(pModel);
    if (pIKInit != NULL) {
        pModel->pIKSkeleton = SKEL_CreateIKSkeleton(pModel, pIKInit);
    } else {
        pModel->pIKSkeleton = NULL;
    }
    BitArray_FillArray(aAll, SKEL_MAX_BONES);
    SKEL_TransformBones(pModel, aAll);
    pModel->pPonytailChain = DynChain_Create(pModel, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_TAIL1),
                                             DYNCHAIN_TAIL, 0);
    pModel->pRightChestChain = DynChain_Create(pModel, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RBOOB),
                                               DYNCHAIN_CHEST, 0);
    pModel->pLeftChestChain = DynChain_Create(pModel, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_LBOOB),
                                              DYNCHAIN_CHEST, 1);
    for (i = 0; i < DYNCHAIN_NUM_PANTS; i++) {
        pModel->apPantChains[i] = DynChain_Create(pModel, SKEL_GetBoneIDIndex(pModel, gSkelPantBones[i]),
                                                  DYNCHAIN_PANT, i);
    }
    for (i = 0; i < DYNCHAIN_NUM_SLEEVES; i++) {
        pModel->apSleeveChains[i] = DynChain_Create(pModel,
                                                    SKEL_GetBoneIDIndex(pModel, gSkelSleeveBones[i]),
                                                    DYNCHAIN_SLEEVE, i);
    }
    for (i = 0; i < pModel->nBones; i++) {
        pModel->aBoneScales[i][0] = 1.0f;
        pModel->aBoneScales[i][1] = 1.0f;
        pModel->aBoneScales[i][2] = 1.0f;
    }
    pModel->pSkinPoses = NULL;
    pModel->pSkinMatrices = NULL;
    return pModel;
}

// Resets every bone's scale (aBoneScales) to 1 on all three axes, before the character sliders set them
// again.
void SKEL_ResetBoneScales(TSkeleton* pModel) {
    int i;
    for (i = 0; i < pModel->nBones; i++) {
        pModel->aBoneScales[i][0] = 1.0f;
        pModel->aBoneScales[i][1] = 1.0f;
        pModel->aBoneScales[i][2] = 1.0f;
    }
}

// Multiplies bone nBone's scale (aBoneScales) by fScale on the axes in uAxes (SKEL_SCALE_*).
// The character sliders shape the body with it; SKEL_TransformBones applies it. A bone out of
// range: nothing.
void SKEL_ScaleBone(TSkeleton* pModel, int nBone, u32 uAxes, f32 fScale) {
    if (nBone < 0 || nBone >= pModel->nBones) return;
    if (uAxes & SKEL_SCALE_X) {
        pModel->aBoneScales[nBone][0] *= fScale;
    }
    if (uAxes & SKEL_SCALE_Y) {
        pModel->aBoneScales[nBone][1] *= fScale;
    }
    if (uAxes & SKEL_SCALE_Z) {
        pModel->aBoneScales[nBone][2] *= fScale;
    }
}

// Rebuilds the pose and matrix of every bone in aBits and every bone below one (a rebuilt bone adds
// its bit to aBits, so its children follow), walking the bones in order with aCur holding the
// current bone's bit. A bone's pose comes from its parent's and its own local rotation and
// position, each only where the model's aRotUpdateBits (rotation) and aPosUpdateBits (position)
// bits allow (both are set again at the end); its IK rotation (pUsedRots) goes first while the IK
// has weight and the bone is in the IK set, and bone 1 (the root) is moved by the IK's hip offset
// (vHipOffsetWeighted). Its matrix takes the bone's scale (aBoneScales; the club's x negated for a
// left-hander), and its skinning matrix is updated. On the way the shoulders' half joints are set
// (SKEL_SetHalfJoint) and redone with their shoulders: at rshlddef (0x22) from qRightShoulderRest,
// and at lshlddef (0x35), where 0x22 is set again, from qLeftShoulderRest.
void SKEL_TransformBones(TSkeleton* pModel, u32* aBits) {
    f32 mScale[4][4];
    f32 mOut[4][4];
    f32 vPos[4];
    u32 aCur[4];
    u32 aParent[4];
    u32 aSkel[4];
    u32 aModel[4];
    f32 qRot[4];
    TBone* pBone;
    BonePose* pPose;
    BonePose* pParentPose;
    TIKSkeleton* pSkel;
    f32 (*pSkelRot)[4];
    int i;

    BitArray_ClearArray(aCur, SKEL_MAX_BONES);
    BitArray_SetBit(aCur, 0);
    if (pModel->pIKSkeleton != NULL) {
        if (0.0f == pModel->pIKSkeleton->fIKWeight) {
            BitArray_ClearArray(aSkel, SKEL_MAX_BONES);
        } else {
            BitArray_CopyArray(pModel->pIKSkeleton->aIKBones, aSkel, SKEL_MAX_BONES);
        }
        pSkelRot = pModel->pIKSkeleton->pUsedRots;
    } else {
        BitArray_ClearArray(aSkel, SKEL_MAX_BONES);
        pSkelRot = NULL;
    }
    BitArray_MergeArrayWithOr(pModel->aRotUpdateBits, pModel->aPosUpdateBits, aModel, SKEL_MAX_BONES);
    LLMath_IdentifyMat(mScale);
    if (BitArray_Intersects(aBits, aCur, SKEL_MAX_BONES)) {
        Quat_Copy(pModel->pBones[0].qLocalRot, pModel->pPoses[0].qRot);
        Quat_Copy(pModel->pBones[0].vLocalPos, pModel->pPoses[0].vPos);
        Quat_QuatToMatrix(pModel->pPoses[0].qRot, pModel->pMatrices[0]);
        mScale[0][0] = pModel->aBoneScales[0][0];
        mScale[1][1] = pModel->aBoneScales[0][1];
        mScale[2][2] = pModel->aBoneScales[0][2];
        LLMath_mat44fltMultiplyList(pModel->pMatrices[0], mScale, mOut, 4);
        LLMath_CopyMat44(mOut, pModel->pMatrices[0]);
        Vec4_CopyPoint(pModel->pPoses[0].vPos, pModel->pMatrices[0][3]);
        SKEL_UpdateSkinningMatrix(pModel, pModel->pMatrices[0], 0);
    }
    BitArray_ShiftUp(aCur, aCur, 4, 1);

    for (i = 1; i < pModel->nBones; i++) {
        pBone = &pModel->pBones[i];
        BitArray_ClearArray(aParent, SKEL_MAX_BONES);
        BitArray_SetBit(aParent, pBone->nParent);
        if (i == SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLDDEF)) {
            SKEL_SetHalfJoint(pModel, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLDDEF),
                              SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLD),
                        pModel->qRightShoulderRest);
            if (BitArray_TestBit(aBits, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLD))) {
                BitArray_SetBit(aBits, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLDDEF));
            }
            if (BitArray_TestBit(aModel, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLD))) {
                BitArray_SetBit(aModel, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLDDEF));
            }
            BitArray_SetBit(pModel->aPosUpdateBits, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLDDEF));
            if (BitArray_TestBit(pModel->aRotUpdateBits, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLD))) {
                BitArray_SetBit(pModel->aRotUpdateBits, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLDDEF));
            }
        } else if (i == SKEL_GetBoneIDIndex(pModel, SKEL_BONE_LSHLDDEF)) {
            // bone 0x22 here too, not 0x35
            SKEL_SetHalfJoint(pModel, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLDDEF),
                              SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLD),
                        pModel->qLeftShoulderRest);
            if (BitArray_TestBit(aBits, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_LSHLD))) {
                BitArray_SetBit(aBits, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_LSHLDDEF));
            }
            if (BitArray_TestBit(aModel, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_LSHLD))) {
                BitArray_SetBit(aModel, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_LSHLDDEF));
            }
            BitArray_SetBit(pModel->aPosUpdateBits, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_LSHLDDEF));
            if (BitArray_TestBit(pModel->aRotUpdateBits, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_LSHLD))) {
                BitArray_SetBit(pModel->aRotUpdateBits, SKEL_GetBoneIDIndex(pModel, SKEL_BONE_LSHLDDEF));
            }
        }
        if (BitArray_Intersects(aBits, aCur, SKEL_MAX_BONES) ||
            BitArray_Intersects(aBits, aParent, SKEL_MAX_BONES)) {
            pPose = &pModel->pPoses[i];
            if (BitArray_Intersects(aModel, aCur, SKEL_MAX_BONES)) {
                pParentPose = &pModel->pPoses[pBone->nParent];
                if (BitArray_Intersects(pModel->aPosUpdateBits, aCur, SKEL_MAX_BONES)) {
                    Quat_RotateVector(pParentPose->qRot, pBone->vLocalPos, vPos);
                    Quat_Add(pParentPose->vPos, vPos, pPose->vPos);
                    pPose->vPos[3] = 0.0f;
                    if (i == 1) {
                        pSkel = pModel->pIKSkeleton;
                        if (pSkel != NULL && 0.0f != pSkel->fHipOffsetWeight) {
                            LLMath_Add3(pPose->vPos, pSkel->vHipOffsetWeighted, pPose->vPos);
                        }
                    }
                }
                if (BitArray_Intersects(pModel->aRotUpdateBits, aCur, SKEL_MAX_BONES)) {
                    if (BitArray_Intersects(aSkel, aCur, SKEL_MAX_BONES)) {
                        Quat_Multiply(pSkelRot[i], pBone->qLocalRot, qRot);
                        Quat_Multiply(qRot, pParentPose->qRot, pPose->qRot);
                    } else {
                        Quat_Multiply(pBone->qLocalRot, pParentPose->qRot, pPose->qRot);
                    }
                }
            }
            Quat_QuatToMatrix(pPose->qRot, pModel->pMatrices[i]);
            mScale[0][0] = pModel->aBoneScales[i][0];
            mScale[1][1] = pModel->aBoneScales[i][1];
            mScale[2][2] = pModel->aBoneScales[i][2];
            if (pModel->bLeftHanded && i == SKEL_GetBoneIDIndex(pModel, SKEL_BONE_IGDRIVER)) {
                mScale[0][0] = -mScale[0][0];   // with bLeftHanded set, the club bone's x is flipped
            }
            LLMath_mat44fltMultiplyList(pModel->pMatrices[i], mScale, mOut, 4);
            LLMath_CopyMat44(mOut, pModel->pMatrices[i]);
            Vec4_CopyPoint(pPose->vPos, pModel->pMatrices[i][3]);
            SKEL_UpdateSkinningMatrix(pModel, pModel->pMatrices[i], i);
            BitArray_MergeArrayWithOr(aBits, aCur, aBits, SKEL_MAX_BONES);
        }
        BitArray_ShiftUp(aCur, aCur, SKEL_MAX_BONES, 1);
    }
    BitArray_FillArray(pModel->aRotUpdateBits, SKEL_MAX_BONES);
    BitArray_FillArray(pModel->aPosUpdateBits, SKEL_MAX_BONES);
}

// Copies pPose's local rotations (bones in its aRotBits) and positions (aPosBits) into
// the model's bones; with bTransform, then rebuilds those bones (SKEL_TransformBones). For a
// left-handed golfer (bLeftHanded) the pose is mirrored: each rotation goes to the bone's
// left/right partner (aBone2, whose aRotBits bit is set), the root's (1) and a club bone
// hanging from the root turned half a turn in pitch; the root's, GBall1's and the club's positions
// have z negated (the club's x instead when it has a parent).
void SKEL_UpdateState(TSkeleton* pModel, TSkeletonState* pPose, u8 bTransform) {
    u32 aRot[4];
    u32 aPos[4];
    u32 aAll[4];
    f32 qTurn[4];
    int i;

    BitArray_CopyArray(pPose->aRotBits, aRot, SKEL_MAX_BONES);
    BitArray_CopyArray(pPose->aPosBits, aPos, SKEL_MAX_BONES);
    for (i = 0; i < pModel->nBones; i++) {
        if (BitArray_TestBit(aRot, i)) {
            if (pModel->bLeftHanded) {
                if (i == SKEL_GetBoneIDIndex(pModel, SKEL_BONE_ROOT)) {
                    Legacy_Quat_BuildFromPitch(PI, qTurn);
                    Quat_Multiply(pPose->aBones[i].qRot, qTurn, pModel->pBones[pModel->aBone2[i]].qLocalRot);
                    BitArray_SetBit(pPose->aRotBits, pModel->aBone2[i]);
                } else if (i == SKEL_GetBoneIDIndex(pModel, SKEL_BONE_IGDRIVER)) {
                    if (pModel->pBones[i].nParent == 0) {
                        Legacy_Quat_BuildFromPitch(PI, qTurn);
                        Quat_Multiply(pPose->aBones[i].qRot, qTurn,
                                      pModel->pBones[pModel->aBone2[i]].qLocalRot);
                        BitArray_SetBit(pPose->aRotBits, pModel->aBone2[i]);
                    } else {
                        Quat_Copy(pPose->aBones[i].qRot, pModel->pBones[pModel->aBone2[i]].qLocalRot);
                        BitArray_SetBit(pPose->aRotBits, pModel->aBone2[i]);
                    }
                } else {
                    Quat_Copy(pPose->aBones[i].qRot, pModel->pBones[pModel->aBone2[i]].qLocalRot);
                    BitArray_SetBit(pPose->aRotBits, pModel->aBone2[i]);
                }
            } else {
                Quat_Copy(pPose->aBones[i].qRot, pModel->pBones[i].qLocalRot);
            }
        }
        if (BitArray_TestBit(aPos, i)) {
            if (pModel->bLeftHanded
                && (i == SKEL_GetBoneIDIndex(pModel, SKEL_BONE_ROOT)
                    || i == SKEL_GetBoneIDIndex(pModel, SKEL_BONE_GBALL1))) {
                Quat_Copy(pPose->aBones[i].vPos, pModel->pBones[i].vLocalPos);
                pModel->pBones[i].vLocalPos[2] = -pModel->pBones[i].vLocalPos[2];
            } else if (pModel->bLeftHanded && i == SKEL_GetBoneIDIndex(pModel, SKEL_BONE_IGDRIVER)) {
                if (pModel->pBones[i].nParent == 0) {
                    Quat_Copy(pPose->aBones[i].vPos, pModel->pBones[i].vLocalPos);
                    pModel->pBones[i].vLocalPos[2] = -pModel->pBones[i].vLocalPos[2];
                } else {
                    Quat_Copy(pPose->aBones[i].vPos, pModel->pBones[i].vLocalPos);
                    pModel->pBones[i].vLocalPos[0] = -pModel->pBones[i].vLocalPos[0];
                }
            } else {
                Quat_Copy(pPose->aBones[i].vPos, pModel->pBones[i].vLocalPos);
            }
        }
    }
    if (bTransform) {
        BitArray_MergeArrayWithOr(pPose->aPosBits, pPose->aRotBits, aAll, SKEL_MAX_BONES);
        SKEL_TransformBones(pModel, aAll);
    }
}

// Blends poses pA and pB into pOut by fT (0: pA, 1: pB) for nCount bones from nBone: a rotation
// where both carry the bone's rotation (their aRotBlendBits), a position where both carry its
// position (aPosBlendBits); pOut's aRotBits and aPosBits say which bones got a
// rotation and a position. The animation blender's two-child blend.
void SKEL_BlendPoses(int nBone, int nCount, TSkeletonState* pA, TSkeletonState* pB, TSkeletonState* pOut,
                     f32 fT) {
    u32 aCur[4];
    u32 aPos[4];
    u32 aRot[4];
    int i;
    int nLast;

    BitArray_MergeArrayWithAnd(pA->aPosBlendBits, pB->aPosBlendBits, aPos, SKEL_MAX_BONES);
    BitArray_MergeArrayWithAnd(pA->aRotBlendBits, pB->aRotBlendBits, aRot, SKEL_MAX_BONES);
    BitArray_ClearArray(aCur, SKEL_MAX_BONES);
    BitArray_SetBit(aCur, nBone);
    nLast = nBone + nCount - 1;
    BitArray_ClearArray(pOut->aRotBits, SKEL_MAX_BONES);
    BitArray_ClearArray(pOut->aPosBits, SKEL_MAX_BONES);
    for (i = nBone; i <= nLast; i++) {
        if (BitArray_Intersects(aRot, aCur, SKEL_MAX_BONES)) {
            SKA_BlendQuat(pA->aBones[i].qRot, pB->aBones[i].qRot, pOut->aBones[i].qRot, fT);
            BitArray_MergeArrayWithOr(pOut->aRotBits, aCur, pOut->aRotBits, SKEL_MAX_BONES);
        }
        if (BitArray_Intersects(aPos, aCur, SKEL_MAX_BONES)) {
            SKA_BlendVec3(pA->aBones[i].vPos, pB->aBones[i].vPos, pOut->aBones[i].vPos, fT);
            BitArray_MergeArrayWithOr(pOut->aPosBits, aCur, pOut->aPosBits, SKEL_MAX_BONES);
        }
        BitArray_ShiftUp(aCur, aCur, SKEL_MAX_BONES, 1);
    }
}

// Sets the module up: gSkelIdentityQuat to the identity rotation, then the dynamic chains' settings
// (DynChain.c).
void SKEL_InitModule(void) {
    Quat_IdentifyForMul(gSkelIdentityQuat);
    DynChain_Init();
}

// Shuts down the dynamic chains.
void SKEL_CloseModule(void) {
    DynChain_Shutdown();
}

// Frees a model: its bones, matrices and poses, its dynamic chains, its IK skeleton and the model.
void SKEL_Free(TSkeleton* pModel) {
    int i;

    Circular_MemFreeFunc(pModel->pBones);
    Circular_MemFreeFunc(pModel->pMatrices);
    Circular_MemFreeFunc(pModel->pPoses);
    if (pModel->pPonytailChain != NULL) {
        DynChain_Destroy(pModel->pPonytailChain);
    }
    if (pModel->pRightChestChain != NULL) {
        DynChain_Destroy(pModel->pRightChestChain);
    }
    if (pModel->pLeftChestChain != NULL) {
        DynChain_Destroy(pModel->pLeftChestChain);
    }
    for (i = 0; i < DYNCHAIN_NUM_PANTS; i++) {
        if (pModel->apPantChains[i] != NULL) {
            DynChain_Destroy(pModel->apPantChains[i]);
        }
    }
    for (i = 0; i < DYNCHAIN_NUM_SLEEVES; i++) {
        if (pModel->apSleeveChains[i] != NULL) {
            DynChain_Destroy(pModel->apSleeveChains[i]);
        }
    }
    if (pModel->pIKSkeleton != NULL) {
        SKEL_FreeIKSkeleton(pModel->pIKSkeleton);
    }
    Circular_MemFreeFunc(pModel);
}

// Fills in aBone, each bone id's index in the model (SKEL_NO_BONE: none; id 0 is bone 0): each model bone
// from 1 is found by its name (the first 8 bytes of uId) in gSkelBoneNames.
// The club bone (SKEL_BONE_IGDRIVER) goes by other names: of the first 30 bones with no known name, the first
// named in gSkelClubBoneNames becomes it.
static void SKEL_GenerateBoneLookupTable(TSkeleton* pModel) {
    char szName[9];
    u8 aUnknown[30];
    int nUnknown = 0;
    int i;
    int j;
    s32 nId;

    pModel->aBone[0] = 0;
    for (nId = 1; nId < SKEL_NUM_BONE_IDS; nId++) {
        pModel->aBone[nId] = SKEL_NO_BONE;
    }
    for (nId = 1; nId < pModel->nBones; nId++) {
        strncpy(szName, (char*)&pModel->pBones[nId].uId, 8);
        szName[8] = '\0';
        for (j = 0; j < SKEL_NUM_BONE_IDS; j++) {
            if (strcmp(szName, gSkelBoneNames[j]) == 0) {
                pModel->aBone[j] = nId;
                break;
            }
        }
        if (j == SKEL_NUM_BONE_IDS && nUnknown < 30) {
            aUnknown[nUnknown] = nId;
            nUnknown++;
        }
    }
    if (nUnknown != 0) {
        for (i = 0; i < nUnknown; i++) {
            strncpy(szName, (char*)&pModel->pBones[aUnknown[i]].uId, 8);
            szName[8] = '\0';
            for (j = 0; j < sizeof(gSkelClubBoneNames) / sizeof(gSkelClubBoneNames[0]); j++) {
                if (strcmp(gSkelClubBoneNames[j], szName) == 0) {
                    pModel->aBone[SKEL_BONE_IGDRIVER] = aUnknown[i];
                    return;
                }
            }
        }
    }
}

// Fills in aBone2, the bone a left-handed golfer's pose puts each bone's rotation on
// (SKEL_UpdateState): itself, except each bone of gSkelLeftHandedPairs (the arms, hands and legs),
// which maps to its partner when the model has both.
static void SKEL_GenerateLeftHandedTable(TSkeleton* pModel) {
    int i;
    int nA;
    int nB;

    pModel->aBone2[0] = 0;  // fake match: bone 0 on its own (a loop from 0 unrolls differently)
    for (i = 1; i < SKEL_NUM_BONE_IDS; i++) {
        pModel->aBone2[i] = i;
    }
    for (i = 0; i < 0x29; i++) {
        nA = SKEL_GetBoneIDIndex(pModel, gSkelLeftHandedPairs[i][0]);
        nB = SKEL_GetBoneIDIndex(pModel, gSkelLeftHandedPairs[i][1]);
        if (nA != SKEL_NO_BONE && nB != SKEL_NO_BONE) {
            pModel->aBone2[nA] = nB;
        }
    }
}

// The index of the model's bone whose 8-byte name is uId, -1 for none.
int SKEL_GetBoneIDFromNameID(TSkeleton* pModel, u64 uId) {
    int i;
    for (i = 0; i < pModel->nBones; i++) {
        if (pModel->pBones[i].uId == uId) {
            return i;
        }
    }
    return -1;
}

// Steps one of the model's dynamic chains (hair, chest, trouser legs, sleeves) by fDelta
// (DynChain.c).
void SKEL_UpdateDynChain(TSkeleton* pModel, struct DynChain* pChain, f32 fDelta) {
    DynChain_Update(pModel, pChain, fDelta);
}

// Keeps the rest rotation of the right shoulder's half joint (rshlddef, 0x22) in pPose as
// qRightShoulderRest and qLeftShoulderRest, for SKEL_TransformBones, when the model has that bone.
// Both look bone 0x22 up (the left one, lshlddef, is 0x35), as SKEL_TransformBones sets 0x22 from
// both.
void SKEL_InitHalfJoints(TSkeleton* pModel, TSkeletonState* pPose) {
    int nFirst = SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLDDEF);
    int nSecond = SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RSHLDDEF);

    if (nFirst != SKEL_NO_BONE) {
        Quat_Copy(pPose->aBones[nFirst].qRot, pModel->qRightShoulderRest);
    }
    if (nSecond != SKEL_NO_BONE) {
        Quat_Copy(pPose->aBones[nSecond].qRot, pModel->qLeftShoulderRest);
    }
}

// Sets half joint nBone's local rotation halfway between its rest rotation pRest and bone nJoint's
// (the shoulder deformer between its rest and the shoulder's turn).
static void SKEL_SetHalfJoint(TSkeleton* pModel, int nBone, int nJoint, f32* pRest) {
    Quat_Copy(pRest, pModel->pBones[nBone].qLocalRot);
    Quat_Slerp(pModel->pBones[nJoint].qLocalRot, pModel->pBones[nBone].qLocalRot, 0.5f);
}

// Hands the model its skin's bone poses (SkinModel.pPoses); SKEL_UpdateSkinningMatrix does nothing
// without them.
void SKEL_SetSkinBonePoses(TSkeleton* pModel, void* pPoses) {
    pModel->pSkinPoses = pPoses;
}

// Hands the model the skin's nMatrices skinning matrices (Skin.pSkinMatrices) that
// SKEL_UpdateSkinningMatrix fills in; NULL and 0 take them back.
void SKEL_SetSkinningMatrices(TSkeleton* pModel, f32 (*pMatrices)[4][4], s32 nMatrices) {
    pModel->pSkinMatrices = pMatrices;
    pModel->nSkinMatrices = nMatrices;
}

// Hands the model the skin's default world-to-bone matrices (Skin.pWorld2Bone), one per bone, that
// SKEL_UpdateSkinningMatrix puts each bone's matrix on.
void SKEL_SetDefaultWorld2BoneMatrices(TSkeleton* pModel, f32 (*pMatrices)[4][4]) {
    pModel->pWorld2Bone = pMatrices;
}

// Updates bone nBone's skinning matrix (pSkinMatrices): its default world-to-bone matrix (pWorld2Bone)
// through the bone's matrix pMtx. Nothing for a bone past nSkinMatrices or until the skin's poses
// and both matrix sets are handed over (Character_SetPreferedPos).
void SKEL_UpdateSkinningMatrix(TSkeleton* pModel, f32 (*pMtx)[4], int nBone) {
    if (nBone >= pModel->nSkinMatrices || pModel->pSkinPoses == NULL || pModel->pSkinMatrices == NULL ||
        pModel->pWorld2Bone == NULL) {
        return;
    }
    LLMath_mat44fltMultiplyList(pMtx, pModel->pWorld2Bone[nBone], pModel->pSkinMatrices[nBone], 4);
}

// Updates every bone's skinning matrix from its current matrix (SKEL_UpdateSkinningMatrix).
void SKEL_UpdateAllSkinningMatrices(TSkeleton* pModel) {
    int i;
    for (i = 0; i < pModel->nBones; i++) {
        SKEL_UpdateSkinningMatrix(pModel, pModel->pMatrices[i], i);
    }
}

// Square root of a float: three Newton steps from the reciprocal-root estimate; x itself when x <= 0.
f32 Math_Sqrtf(f32 x) {
    volatile f32 y;  // fake match: volatile, as in the library's sqrtf
    f64 g;

    if (x > 0.0f) {
        g = __frsqrte((f64)x);
        g = 0.5 * g * (3.0 - g * g * x);
        g = 0.5 * g * (3.0 - g * g * x);
        g = 0.5 * g * (3.0 - g * g * x);
        y = (f32)(x * g);
        return y;
    }
    return x;
}

// Sets a four-float vector to zero.
void vec4flt_Zero(f32* pVec) {
    LLMath_CopyVec(gVec4Zero, pVec);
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

// Shifts a bit array of nBits bits (whole words) from aSrc into aDst up by nShift places (bit i to
// bit i + nShift): each word's top nShift bits carry into the bottom of the next word, and the last
// word's are lost. nShift must be 1..31 (the callers pass 1).
static void BitArray_ShiftUp(u32* aSrc, u32* aDst, u32 nBits, u32 nShift) {
    u32 uWord;
    u32 i;
    u32 j;
    u32 uCarry = 0;
    u32 uMask = 0;

    for (i = 0; i < nShift; i++) {
        uMask |= 1 << (31 - i);
    }
    for (j = 0; j < (nBits + 31) >> 5; j++) {
        uWord = aSrc[j];
        aDst[j] = uWord << nShift;
        aDst[j] |= uCarry >> (32 - nShift);
        uCarry = uMask & uWord;
    }
}

// Copies a bit array of nBits bits (whole words) from pSrc to pDst, when both are given.
void BitArray_CopyArray(u32* pSrc, u32* pDst, u32 nBits) {
    u32 nWords;
    u32 i;

    if (pDst == NULL || pSrc == NULL) return;
    nWords = (nBits + 31) >> 5;
    for (i = 0; i < nWords; i++) {
        pDst[i] = pSrc[i];
    }
}
