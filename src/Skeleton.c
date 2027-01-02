// Skeleton.c: the golfer's skeleton. A character's model (TSkeleton) is its bones, loaded by
// SKEL_LoadFromMem; SKEL_UpdateState copies an animation pose into them (mirrored for a
// left-hander) and SKEL_TransformBones builds each bone's pose, matrix and skinning matrix from its
// parent's, with the per-bone scales the character sliders set. The swing IK (TIKSkeleton): the first
// chain runs from the root up the spine and right arm to the club head, the second is the left arm.
// SKEL_InitIKSkeleton solves the first onto the ball at address by moving the hips
// (SKEL_AdjustHipPosition, SKEL_AdjustHipHeight); each frame SKEL_PreTransformIKSkeleton and
// SKEL_PostTransformIKSkeleton keep the club twist on the right shoulder and the left hand on the
// grip. The IK weight (0..1) sets how strongly the solution is applied; SKEL_RelaxIK and
// SKEL_TransitionIK blend it out and in. The types are in character.h.

#include "character.h"
#include "charstate.h"
#include "golfer.h"
#include "unsorted/cull.h"

f32 gSkelIdentityQuat[4];              // the identity rotation (quaternion), set by SKEL_InitModule
struct Character* gSkelIKCharacter;     // the character SKEL_InitIKSkeleton sets the IK up for
                                        // (SKEL_AdjustHipPosition moves its test points)

static void SKEL_TransformIKChain(TSkeleton* pModel, TIKChain* pChain);
static f32  SKEL_ItterateIKChain(TSkeleton* pModel, TIKChain* pChain, f32* pTarget, int nLast, int nFirst);
static void SKEL_InitIKChain(TSkeleton* pModel, TIKChain* pChain);
static void SKEL_TransformIKChainFromBones(TSkeleton* pModel, TIKChain* pChain);
static f32  SKEL_AdjustHipHeight(TSkeleton* pModel, TIKChain* pChain, f32* pTarget);
static void SKEL_SetHalfJoint(TSkeleton* pModel, int nBone, int nJoint, f32* pRest);
static void SKEL_Vec3Add(f32* pA, f32* pB, f32* pOut);
static void SKEL_VecSub(f32* pA, f32* pB, f32* pOut);
static void SKEL_Vec3Sub(f32* pA, f32* pB, f32* pOut);
static void BitArray_ShiftUp(u32* aSrc, u32* aDst, u32 nBits, u32 nShift);
static void SKEL_GenerateBoneLookupTable(TSkeleton* pModel);
static void SKEL_GenerateLeftHandedTable(TSkeleton* pModel);
static TIKSkeleton* SKEL_CreateIKSkeleton(TSkeleton* pModel, TIKInit* pDefs);

// Names the club bone (SKEL_BONE_IGDRIVER) can go by in a model (SKEL_GenerateBoneLookupTable).
char* gSkelClubBoneNames[5] = { "IGDriver", "IGputter", "IGiron3", "IGiron7", "IGwedge" };

// Left/right bone id pairs, each way round: the arms and hands (0x10-0x1E rcolr..rt3 with
// 0x23-0x31 lcolr..lt3) and the legs (0x36-0x3A rhip..rtoe with 0x44-0x48 lhip..ltoe). A
// left-handed golfer's pose puts each bone's rotation on its partner (SKEL_GenerateLeftHandedTable
// reads the first 41; the last two are empty).
u8 gSkelLeftHandedPairs[42][2] = {
    { 0x23, 0x10 }, { 0x24, 0x11 }, { 0x25, 0x12 }, { 0x26, 0x13 }, { 0x27, 0x14 }, { 0x28, 0x15 },
    { 0x29, 0x16 }, { 0x2A, 0x17 }, { 0x2B, 0x18 }, { 0x2C, 0x19 }, { 0x2D, 0x1A }, { 0x2E, 0x1B },
    { 0x2F, 0x1C }, { 0x30, 0x1D }, { 0x31, 0x1E }, { 0x10, 0x23 }, { 0x11, 0x24 }, { 0x12, 0x25 },
    { 0x13, 0x26 }, { 0x14, 0x27 }, { 0x15, 0x28 }, { 0x16, 0x29 }, { 0x17, 0x2A }, { 0x18, 0x2B },
    { 0x19, 0x2C }, { 0x1A, 0x2D }, { 0x1B, 0x2E }, { 0x1C, 0x2F }, { 0x1D, 0x30 }, { 0x1E, 0x31 },
    { 0x44, 0x36 }, { 0x45, 0x37 }, { 0x46, 0x38 }, { 0x47, 0x39 }, { 0x48, 0x3A }, { 0x36, 0x44 },
    { 0x37, 0x45 }, { 0x38, 0x46 }, { 0x39, 0x47 }, { 0x3A, 0x48 },
};

// The top bones of the model's dynamic chains (SKEL_LoadFromMem): the trouser legs (rbpnt1,
// rfpnt1, ropnt1, lbpnt1, lfpnt1, lopnt1, in DynChainPant order) and the sleeves (rslvBjnt,
// rslvFjnt, rslvHjnt and the left ones).
u8 gSkelPantBones[DYNCHAIN_NUM_PANTS] = { 0x3E, 0x41, 0x3B, 0x4C, 0x4F, 0x49 };
u8 gSkelSleeveBones[DYNCHAIN_NUM_SLEEVES] = { 0x1F, 0x20, 0x21, 0x32, 0x33, 0x34 };
u8 gSkelIKEnabled = 1;                  // SKEL_EnableIK; while 0 the IK functions do nothing

// Makes each turning link's accumulated turn (vTurn, axis times angle) its bone's IK rotation in the
// skeleton (pIKRots). Links with fTurnShare at 0 are left alone.
static void SKEL_SetIKChainRotations(TIKSkeleton* pSkel, TIKChain* pChain) {
    int i;
    for (i = 0; i < pChain->nLinks; i++) {
        TIKBone* pLink = &pChain->pLinks[i];
        if (pLink->fTurnShare > 0.0f) {
            Quat_BuildFromVector(pLink->vTurn, pSkel->pIKRots[pLink->nBone]);
        }
    }
}

// Poses the chain's bones from its links: the first link's bone takes the link's rotation (qRot) and
// position (vOffset); each later bone is placed at its offset (vOffset) from the link before it, turned by
// that link's rotation, and turned by its IK rotation (pIKRots) and its rotation from that link
// (qRot). Only the poses change, not the matrices.
static void SKEL_TransformIKChain(TSkeleton* pModel, TIKChain* pChain) {
    f32 vOffset[4];
    f32 qRot[4];
    int i;
    TIKBone* pLink;
    BonePose* pPose;
    BonePose* pPrev;
    int nBone;
    TIKSkeleton* pSkel = pModel->pIKSkeleton;

    Quat_Copy(pChain->pLinks[0].qRot, pModel->pPoses[pChain->pLinks[0].nBone].qRot);
    Quat_Copy(pChain->pLinks[0].vOffset, pModel->pPoses[pChain->pLinks[0].nBone].vPos);
    for (i = 1; i < pChain->nLinks; i++) {
        pLink = &pChain->pLinks[i];
        nBone = pLink->nBone;
        pPose = &pModel->pPoses[nBone];
        pPrev = &pModel->pPoses[pChain->pLinks[pLink->nPrev].nBone];
        Quat_RotateVector(pPrev->qRot, pLink->vOffset, vOffset);
        Quat_Add(pPrev->vPos, vOffset, pPose->vPos);
        pPose->vPos[3] = 0.0f;
        Quat_Multiply(pSkel->pIKRots[nBone], pLink->qRot, qRot);
        Quat_Multiply(qRot, pPrev->qRot, pPose->qRot);
    }
}

// One IK iteration (cyclic coordinate descent): from link nLast back to link nFirst, turns each
// link with fTurnShare above 0 so the chain's end swings toward pTarget, by fTurnShare of the angle
// between them (none under PI/5000), never about the bone's own y axis or the link's locked axis
// nLockedAxis (-1: none); each turn adds up in the link's vTurn and the IK rotations are then set
// (SKEL_SetIKChainRotations). The chain's end position goes into vEnd. Returns how far the end then
// is from pTarget.
static f32 SKEL_ItterateIKChain(TSkeleton* pModel, TIKChain* pChain, f32* pTarget, int nLast, int nFirst) {
    f32 vEnd[4];
    f32 vDiff[4];
    f32 vToEnd[4];
    f32 vToTarget[4];
    f32 qInv[4];
    f32 vAxis[4];
    f32 qTurn[4];
    f32 vTurned[4];
    f32 qRot[4];
    f32 vLocal[4];
    TIKSkeleton* pSkel = pModel->pIKSkeleton;
    TIKBone* pLink;
    int nBone;
    f32 fLen;
    f32 fAngle;
    f32 fCos;
    int i;

    Vec4_CopyPoint(pModel->pPoses[pChain->pLinks[pChain->nLinks - 1].nBone].vPos, vEnd);
    vToEnd[3] = 0.0f;
    vEnd[3] = 1.0f;
    for (i = nLast; i >= nFirst; i--) {
        pLink = &pChain->pLinks[i];
        if (pLink->fTurnShare > 0.0f) {
            nBone = pLink->nBone;
            SKEL_Vec3Sub(vEnd, pModel->pPoses[nBone].vPos, vToEnd);
            SKEL_Vec3Sub(pTarget, pModel->pPoses[nBone].vPos, vToTarget);
            fLen = Math_Sqrtf(LLMath_LengthSquared3(vToEnd) * LLMath_LengthSquared3(vToTarget));
            fCos = LLMath_DotProduct3(vToEnd, vToTarget) / fLen;
            if (fCos > 1.0f || fCos < -1.0f) {
                fAngle = 0.0f;
            } else {
                fAngle = pLink->fTurnShare * acosf(fCos);
            }
            if (fabsf(fAngle) > PI / 5000.0f) {
                // the turn's axis in the bone's own frame, without its y and locked (nLockedAxis)
                // components
                vec4flt_CrossProduct(vToEnd, vToTarget, vAxis);
                Quat_Invert(pModel->pPoses[nBone].qRot, qInv);
                Quat_RotateVector(qInv, vAxis, vLocal);
                vLocal[3] = 0.0f;
                vLocal[1] = 0.0f;
                if (pLink->nLockedAxis >= 0) {
                    vLocal[pLink->nLockedAxis] = 0.0f;
                }
                LLMath_Normalize3(vLocal, vLocal);
                Vec3_Scale(fAngle, vLocal, vLocal);
                SKEL_Vec3Add(vLocal, pLink->vTurn, pLink->vTurn);
                Quat_BuildFromVectorAndScale(vLocal, qTurn, fAngle);
                Quat_RotateVector(pModel->pPoses[nBone].qRot, qTurn, qRot);
                Quat_RotateVector(qRot, vToEnd, vTurned);
                SKEL_Vec3Add(pModel->pPoses[nBone].vPos, vTurned, vEnd);
            }
        }
    }
    SKEL_SetIKChainRotations(pSkel, pChain);
    vec4flt_Copy3(vEnd, pChain->vEnd);
    SKEL_Vec3Sub(vEnd, pTarget, vDiff);
    return (f32)Math_Sqrt(LLMath_LengthSquared3(vDiff));
}

// fake match: EA's file had a function here that the linker stripped; it used the 0.5 and 3.0 of
// Math_Sqrtf's square root first, which puts them here in .sdata2.
static f64 Skeleton_StrippedFn(f64 x) {
    return 0.5 * x * (3.0 - x);
}

// Takes the chain's IK off its bones: each link's IK rotation (pIKRots) becomes the identity and
// its bone leaves the skeleton's IK set (aIKBones); all links with bAll, else only those that turn
// (fTurnShare above 0).
static void SKEL_ResetIKChain(TIKSkeleton* pSkel, TIKChain* pChain, u8 bAll) {
    int i;
    for (i = 0; i < pChain->nLinks; i++) {
        if (bAll || pChain->pLinks[i].fTurnShare > 0.0f) {
            int nBone = pChain->pLinks[i].nBone;
            Quat_IdentifyForMul(pSkel->pIKRots[nBone]);
            BitArray_ClearBit(pSkel->aIKBones, nBone);
        }
    }
}

// Copies the chain's IK rotations (pIKRots) into pWeightedRots; below full weight, each is scaled
// down by the weight (a slerp from no rotation) and normalized.
static void SKEL_WeightIKChain(TIKSkeleton* pSkel, TIKChain* pChain, f32 fWeight) {
    int i;
    for (i = 0; i < pChain->nLinks; i++) {
        int nBone = pChain->pLinks[i].nBone;
        Quat_Copy(pSkel->pIKRots[nBone], pSkel->pWeightedRots[nBone]);
        if (fWeight < 1.0f) {
            Quat_Slerp(gSkelIdentityQuat, pSkel->pWeightedRots[nBone], fWeight);
            LLMath_Normalize(pSkel->pWeightedRots[nBone], pSkel->pWeightedRots[nBone]);
        }
    }
}

// Puts the IK back at rest: no transition running (fIKBlendLeft), no bone in the IK set, no hip
// offset (vHipOffset, vHipOffsetWeighted), fHipOffsetWeight at 1, and every chain's IK rotations reset
// (SKEL_ResetIKChain).
void SKEL_ResetIKSkeleton(TIKSkeleton* pSkel) {
    int i;

    pSkel->fIKBlendLeft = 0.0f;
    BitArray_ClearArray(pSkel->aIKBones, SKEL_MAX_BONES);
    vec4flt_Zero(pSkel->vHipOffset);
    vec4flt_Zero(pSkel->vHipOffsetWeighted);
    pSkel->fHipOffsetWeight = 1.0f;
    for (i = 0; i < pSkel->nChains; i++) {
        SKEL_ResetIKChain(pSkel, &pSkel->pChains[i], 1);
    }
}

// Sets the chain's links up from the model's current pose: each link's rotation (qRot) and offset
// (vOffset) from the link before it, taken from its bone's own local ones when that link's bone is
// its parent, else worked out from the two poses (and kept in qKeptRot/vKeptOffset, with uFlags bit
// 1, when the bone's parent comes before the chain's first bone); the first link takes its bone's
// pose. Every turn (vTurn) is cleared and each turning link's bone (fTurnShare above 0) joins the
// skeleton's IK set (aIKBones). vEnd takes the chain end's position.
static void SKEL_InitIKChain(TSkeleton* pModel, TIKChain* pChain) {
    f32 qInv[4];
    f32 vDelta[4];
    int nPrevBone;
    int nBone;
    TIKBone* pLink;
    TBone* pBone;
    TIKSkeleton* pSkel = pModel->pIKSkeleton;
    int i;
    TIKBone* pPrevLink;
    int nPrev;

    for (i = 0; i < pChain->nLinks; i++) {
        pLink = &pChain->pLinks[i];
        nBone = pLink->nBone;
        nPrev = pLink->nPrev;
        nPrevBone = pChain->pLinks[nPrev].nBone;
        pBone = &pModel->pBones[nBone];
        pLink->uFlags = 0;
        vec4flt_Zero(pLink->vTurn);
        if (pLink->fTurnShare > 0.0f) {
            BitArray_SetBit(pSkel->aIKBones, pLink->nBone);
        }
        if (i > 0) {
            pPrevLink = &pChain->pLinks[nPrev];
        } else {
            pPrevLink = NULL;
        }
        if (i == 0) {
            Quat_Copy(pModel->pPoses[nBone].qRot, pLink->qRot);
        } else {
            Quat_Copy(pBone->qLocalRot, pLink->qRot);
        }
        if (pPrevLink != NULL && pPrevLink->nBone != pBone->nParent) {
            Quat_Invert(pModel->pPoses[nPrevBone].qRot, qInv);
            Quat_Multiply(pModel->pPoses[nBone].qRot, qInv, pLink->qRot);
            SKEL_VecSub(pModel->pPoses[nBone].vPos, pModel->pPoses[nPrevBone].vPos, vDelta);
            vDelta[3] = 0.0f;
            Quat_RotateVector(qInv, vDelta, pLink->vOffset);
            pLink->vOffset[3] = 0.0f;
            if (pBone->nParent < pChain->pLinks[0].nBone) {
                Quat_Copy(pLink->qRot, pLink->qKeptRot);
                Quat_Copy(pLink->vOffset, pLink->vKeptOffset);
                pLink->uFlags |= 1;
            }
        } else if (i == 0) {
            LLMath_CopyVec(pModel->pPoses[nBone].vPos, pLink->vOffset);
        } else {
            LLMath_CopyVec(pBone->vLocalPos, pLink->vOffset);
        }
    }
    Vec4_CopyPoint(pModel->pPoses[pChain->pLinks[pChain->nLinks - 1].nBone].vPos, pChain->vEnd);
}

// Solves the chain toward pTarget: up to nIterations IK iterations (SKEL_ItterateIKChain over all
// links but the last, then the chain posed again), each error taken from pfnError when one is
// given; stops once the error is below fTolerance.
static void SKEL_SolveIKChain(TSkeleton* pModel, TIKChain* pChain, f32* pTarget, s32 nIterations,
                              f32 (*pfnError)(TSkeleton* pModel, TIKChain* pChain, f32* pTarget),
                              f32 fTolerance) {
    s32 i;
    f32 fError;

    for (i = 0; i < nIterations; i++) {
        fError = SKEL_ItterateIKChain(pModel, pChain, pTarget, pChain->nLinks - 2, 0);
        if (pfnError != NULL) {
            fError = pfnError(pModel, pChain, pTarget);
        }
        SKEL_TransformIKChain(pModel, pChain);
        if (fError < fTolerance) {
            break;
        }
    }
}

// Re-poses the chain's bones and their matrices from the link before each: a link with uFlags bit 1
// from its kept rotation and offset (qKeptRot, vKeptOffset), any other, once the link before it was
// redone, from its bone's own local rotation and position (qLocalRot, vLocalPos), so without the IK
// rotations.
static void SKEL_TransformIKChainFromBones(TSkeleton* pModel, TIKChain* pChain) {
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
    BonePose* pPrev;

    SKEL_GetBoneIDIndex(pModel, SKEL_BONE_IGDRIVER);  // the answer is not used
    uDone = 0;
    for (i = 0; i < pChain->nLinks; i++) {
        pLink = &pChain->pLinks[i];
        nBone = pLink->nBone;
        nPrevBone = pChain->pLinks[pLink->nPrev].nBone;
        uPrevBit = (u64)1 << nPrevBone;
        bKept = pLink->uFlags & 1;
        if (bKept || (uDone & uPrevBit)) {
            pBone = &pModel->pBones[nBone];
            pPose = &pModel->pPoses[nBone];
            pPrev = &pModel->pPoses[nPrevBone];
            if (bKept) {
                Quat_RotateVector(pPrev->qRot, pLink->vKeptOffset, vOffset);
                Quat_Multiply(pLink->qKeptRot, pPrev->qRot, pPose->qRot);
            } else {
                Quat_RotateVector(pPrev->qRot, pBone->vLocalPos, vOffset);
                Quat_Multiply(pBone->qLocalRot, pPrev->qRot, pPose->qRot);
            }
            Quat_Add(pPrev->vPos, vOffset, pPose->vPos);
            pPose->vPos[3] = 0.0f;
            Quat_QuatToMatrix(pPose->qRot, pModel->pMatrices[nBone]);
            Vec4_CopyPoint(pPose->vPos, pModel->pMatrices[nBone][3]);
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
static f32 SKEL_AdjustHipHeight(TSkeleton* pModel, TIKChain* pChain, f32* pTarget) {
    f32 vDiff[4];
    TIKSkeleton* pSkel = pModel->pIKSkeleton;
    f32 fDy;

    SKEL_GetBoneIDIndex(pModel, 1);  // the answer is not used
    fDy = pTarget[1] - pChain->vEnd[1];
    pSkel->vHipOffset[1] = fDy * pSkel->fHipFollow + pSkel->vHipOffset[1];
    if (pSkel->vHipOffset[1] > pSkel->fHipRaiseMax) {
        pChain->vEnd[1] += fDy - (pSkel->vHipOffset[1] - pSkel->fHipRaiseMax);
        pSkel->vHipOffset[1] = pSkel->fHipRaiseMax;
    } else if (pSkel->vHipOffset[1] < -pSkel->fHipLowerMax) {
        pChain->vEnd[1] += fDy - (pSkel->vHipOffset[1] + pSkel->fHipLowerMax);
        pSkel->vHipOffset[1] = -pSkel->fHipLowerMax;
    } else {
        pChain->vEnd[1] += fDy;
    }
    pChain->pLinks[0].vOffset[1] = pSkel->fRootLinkHeight + pSkel->vHipOffset[1];
    SKEL_Vec3Sub(pTarget, pChain->vEnd, vDiff);
    Vec4_CopyPoint(pChain->vEnd, pModel->pPoses[pChain->pLinks[pChain->nLinks - 1].nBone].vPos);
    return (f32)Math_Sqrt(LLMath_LengthSquared3(vDiff));
}

// Turns the IK on or off.
void SKEL_EnableIK(u8 bOn) {
    gSkelIKEnabled = bOn;
}

// Applies the IK weight to the first IK chain.
static void SKEL_WeightFirstIKChain(TIKSkeleton* pSkel, f32 fWeight) {
    SKEL_WeightIKChain(pSkel, pSkel->pChains, fWeight);
}

// Sets how strongly the IK solution is applied (fWeight, 0..1). At 0 or 1 the bones use the IK
// rotations (pIKRots) as they are; in between, the first chain's are scaled by the weight into
// pWeightedRots and those are used. The hip offset used (vHipOffsetWeighted) becomes vHipOffset
// times the weight, and fHipOffsetWeight the weight. Nothing without a skeleton or while the IK is off.
void SKEL_SetIKSolutionWeight(TIKSkeleton* pSkel, f32 fWeight) {
    if (pSkel == NULL || gSkelIKEnabled == 0) return;
    pSkel->fIKWeight = fWeight;
    if (0.0f == fWeight) {
        pSkel->pUsedRots = pSkel->pIKRots;
    } else if (1.0f == fWeight) {
        pSkel->pUsedRots = pSkel->pIKRots;
    } else {
        SKEL_WeightFirstIKChain(pSkel, fWeight);
        pSkel->pUsedRots = pSkel->pWeightedRots;
    }
    pSkel->fHipOffsetWeight = fWeight;
    Vec3_Scale(fWeight, pSkel->vHipOffset, pSkel->vHipOffsetWeighted);
}

// Sets the extra rotation (quaternion pRot) put on the right shoulder while the IK runs
// (SKEL_PreTransformIKSkeleton): the club twist SW_vUIAdjustClub reads off the stick. Below full IK
// weight it is scaled down by the weight. Nothing without a skeleton.
void SKEL_SetExtraRightShoulderRotation(TSkeleton* pModel, f32* pRot) {
    if (pModel->pIKSkeleton != NULL) {
        Quat_Copy(pRot, pModel->pIKSkeleton->qShoulderRot);
        if (pModel->pIKSkeleton->fIKWeight < 1.0f) {
            Quat_Slerp(gSkelIdentityQuat, pModel->pIKSkeleton->qShoulderRot, pModel->pIKSkeleton->fIKWeight);
            LLMath_Normalize(pModel->pIKSkeleton->qShoulderRot, pModel->pIKSkeleton->qShoulderRot);
        }
    }
}

// Before the bones are posed (Character_UpdateAnimation): while nShoulderFrames counts down
// (Swing.c sets it to 4), puts the extra right-shoulder rotation (qShoulderRot) on the right
// shoulder's (0x11) IK rotation; SKEL_PostTransformIKSkeleton takes it off again. Nothing without a
// skeleton, with the IK off or at no weight.
void SKEL_PreTransformIKSkeleton(TSkeleton* pModel) {
    TIKSkeleton* pSkel = pModel->pIKSkeleton;
    f32 qRot[4];

    if (pSkel == NULL) return;
    if (gSkelIKEnabled == 0 || pSkel->fIKWeight <= 0.0f) return;
    if (pSkel->nShoulderFrames != 0) {
        Quat_Multiply(pSkel->qShoulderRot, pSkel->pIKRots[SKEL_GetBoneIDSwapIfLefty(pModel, 0x11)], qRot);
        Quat_Copy(qRot, pModel->pIKSkeleton->pIKRots[SKEL_GetBoneIDSwapIfLefty(pModel, 0x11)]);
    }
}

// Starts blending the IK out over 0.25 seconds (fIKBlendLeft the time left, fIKBlendTime its
// length; SKEL_PostTransformIKSkeleton runs it), when the IK has any weight. Nothing without a
// skeleton or while the IK is off.
void SKEL_RelaxIK(TIKSkeleton* pSkel) {
    if (pSkel == NULL || gSkelIKEnabled == 0) return;
    if (pSkel->fIKWeight > 0.0f) {
        pSkel->fIKBlendLeft = 0.25f;
        pSkel->fIKBlendTime = 0.25f;
    }
}

// Starts blending the IK out (bRelax, when it has any weight) or in (below full weight) over fTime
// seconds; a negative time left (fIKBlendLeft) marks a blend in. SKEL_PostTransformIKSkeleton runs
// it. Nothing without a skeleton or while the IK is off.
void SKEL_TransitionIK(TIKSkeleton* pSkel, u8 bRelax, f32 fTime) {
    if (pSkel == NULL || gSkelIKEnabled == 0) return;
    if (bRelax) {
        if (pSkel->fIKWeight > 0.0f) {
            pSkel->fIKBlendTime = fTime;
            pSkel->fIKBlendLeft = fTime;
        }
    } else if (pSkel->fIKWeight < 1.0f) {
        pSkel->fIKBlendLeft = -fTime;
        pSkel->fIKBlendTime = fTime;
    }
}

// After the bones are posed each frame (Character_UpdateAnimation). First runs a blend of the IK
// weight (SKEL_RelaxIK, SKEL_TransitionIK): a positive time left (fIKBlendLeft) counts down to 0
// and the weight with it, a negative one counts up to 0 and the weight up to 1. Then, with any
// weight: takes the extra right-shoulder rotation (qShoulderRot) back off while nShoulderFrames
// counts down; re-poses the first chain from its bones' own rotations
// (SKEL_TransformIKChainFromBones), and while the character's flag 0x4000 is set and the weight is
// between 0 and 1, blends the club bone from its pose before that toward the new one by the weight.
// Then solves the second chain (the left arm) so the left wrist (0x28) reaches its place on the
// club (vLeftHandFromGrip, SKEL_SaveLeftHandGrip), turns the wrist to its rotation on the club
// (qLeftHandFromGrip), rebuilds the bones from the left collarbone (0x23) down, keeping the wrist's
// rotation, and the club head's test point from the club's matrix, and resets the left arm's chain.
// Bone ids go through the left-handed map.
void SKEL_PostTransformIKSkeleton(Character* pChar) {
    f32 vGrip[4];
    f32 qGrip[4];
    f32 vTarget[4];
    u32 aBits[4];
    f32 qRot[4];
    f32 qInv[4];
    TSkeleton* pModel = pChar->pModel;
    TIKSkeleton* pSkel = pModel->pIKSkeleton;
    TIKChain* pChain;
    BonePose* pGrip;
    BonePose* pWrist;
    int nGrip;
    int nWrist;

    if (pSkel == NULL || gSkelIKEnabled == 0) return;
    if (pSkel->fIKBlendLeft > 0.0f) {
        pModel->pIKSkeleton->fIKBlendLeft -= gSession.fFrameTime;
        if (pModel->pIKSkeleton->fIKBlendLeft < 0.0f) {
            pModel->pIKSkeleton->fIKBlendLeft = 0.0f;
        }
        SKEL_SetIKSolutionWeight(pModel->pIKSkeleton,
                                 pModel->pIKSkeleton->fIKBlendLeft / pModel->pIKSkeleton->fIKBlendTime);
    } else if (pSkel->fIKBlendLeft < 0.0f) {
        pSkel->fIKBlendLeft += gSession.fFrameTime;
        if (pModel->pIKSkeleton->fIKBlendLeft > 0.0f) {
            pModel->pIKSkeleton->fIKBlendLeft = 0.0f;
        }
        SKEL_SetIKSolutionWeight(pModel->pIKSkeleton, 1.0f + pModel->pIKSkeleton->fIKBlendLeft
                                 / pModel->pIKSkeleton->fIKBlendTime);
    }
    if (pSkel->fIKWeight <= 0.0f) return;

    pChain = &pSkel->pChains[1];
    if (pSkel->nShoulderFrames != 0) {
        Quat_Invert(pSkel->qShoulderRot, qInv);
        Quat_Multiply(qInv, pSkel->pIKRots[SKEL_GetBoneIDSwapIfLefty(pModel, 0x11)], qRot);
        Quat_Copy(qRot, pSkel->pIKRots[SKEL_GetBoneIDSwapIfLefty(pModel, 0x11)]);
        pSkel->nShoulderFrames--;
    }
    nGrip = SKEL_GetBoneIDIndex(pModel, SKEL_BONE_IGDRIVER);
    pGrip = &pModel->pPoses[nGrip];
    if (pSkel->fIKWeight > 0.0f && pSkel->fIKWeight < 1.0f) {
        Quat_Copy(pGrip->qRot, qGrip);
        Quat_Copy(pGrip->vPos, vGrip);
    }
    SKEL_TransformIKChainFromBones(pModel, pSkel->pChains);
    if (pChar->uCharFlags & 0x4000) {
        if (pSkel->fIKWeight > 0.0f && pSkel->fIKWeight < 1.0f) {
            Quat_Slerp(qGrip, pGrip->qRot, pSkel->fIKWeight);
            SKA_BlendVec3(pGrip->vPos, vGrip, pGrip->vPos, 1.0f - pSkel->fIKWeight);
            Quat_QuatToMatrix(pGrip->qRot, pModel->pMatrices[nGrip]);
            Vec4_CopyPoint(pGrip->vPos, pModel->pMatrices[nGrip][3]);
        }
    }
    SKEL_InitIKChain(pModel, pChain);
    SKEL_GetBoneIDSwapIfLefty(pModel, 0x15);  // the answer is not used
    nWrist = SKEL_GetBoneIDSwapIfLefty(pModel, 0x28);
    pWrist = &pModel->pPoses[nWrist];
    Quat_RotateVector(pGrip->qRot, pSkel->vLeftHandFromGrip, vTarget);
    Quat_Add(vTarget, pGrip->vPos, vTarget);
    vTarget[3] = 0.0f;
    SKEL_SolveIKChain(pModel, pChain, vTarget, pChain->nMaxIterations, NULL, pChain->fTolerance);
    if (pSkel->fIKWeight < 1.0f) {
        SKEL_WeightIKChain(pSkel, pChain, pSkel->fIKWeight);
    }
    Quat_Multiply(pSkel->qLeftHandFromGrip, pGrip->qRot, pWrist->qRot);
    BitArray_ClearBit(pModel->aRotUpdateBits, nWrist);
    BitArray_ClearArray(aBits, SKEL_MAX_BONES);
    BitArray_SetBit(aBits, SKEL_GetBoneIDSwapIfLefty(pModel, 0x23));
    SKEL_TransformBones(pModel, aBits);
    LLMath_mat44fltMultiply(pModel->pMatrices[nGrip], (Vec4*)pChar->pClubSet->aClubPoints[pChar->nClubClass],
                (Vec4*)pChar->aTestPoints[4]);
    SKEL_ResetIKChain(pModel->pIKSkeleton, pChain, 0);
}

// Records where the left wrist (0x28) sits on the club (SKEL_BONE_IGDRIVER, mirrored in x for a
// left-hander): its rotation relative to the club's into the skeleton's qLeftHandFromGrip and its
// position into vLeftHandFromGrip, where SKEL_PostTransformIKSkeleton puts it back each frame.
// Nothing without a skeleton or while the IK is off.
static void SKEL_SaveLeftHandGrip(Character* pChar) {
    f32 mInv[4][4];
    f32 mRel[4][4];
    f32 mGrip[4][4];
    f32 mFlip[4][4];
    TSkeleton* pModel = pChar->pModel;
    f32 (*pWristMtx)[4];
    f32 (*pGripMtx)[4];

    if (pModel->pIKSkeleton == NULL || gSkelIKEnabled == 0) return;
    pWristMtx = pModel->pMatrices[SKEL_GetBoneIDSwapIfLefty(pModel, 0x28)];
    pGripMtx = pModel->pMatrices[SKEL_GetBoneIDIndex(pModel, SKEL_BONE_IGDRIVER)];
    if (pModel->bLeftHanded) {
        LLMath_IdentifyMat(mFlip);
        mFlip[0][0] = -1.0f;
        LLMath_mat44fltMultiplyList(pGripMtx, mFlip, mGrip, 4);
    } else {
        LLMath_CopyMat44(pGripMtx, mGrip);
    }
    LLMath_InvertNormalized(mGrip, mInv);
    LLMath_mat44fltMultiplyList(mInv, pWristMtx, mRel, 4);
    Quat_BuildFromMatrix(mRel, pModel->pIKSkeleton->qLeftHandFromGrip);
    LLMath_mat44fltMultiply(mInv, (Vec4*)pWristMtx[3], (Vec4*)pModel->pIKSkeleton->vLeftHandFromGrip);
    pModel->pIKSkeleton->vLeftHandFromGrip[3] = 0.0f;
}

// Moves the chain's bones up by fDy, in their poses and matrices.
void SKEL_TranslateIKChainY(TSkeleton* pModel, TIKChain* pChain, f32 fDy) {
    int i;
    for (i = 0; i < pChain->nLinks; i++) {
        int nBone = pChain->pLinks[i].nBone;
        pModel->pPoses[nBone].vPos[1] += fDy;
        pModel->pMatrices[nBone][3][1] += fDy;
    }
}

// When the club head (the chain's end) hangs more than 0.1 below pTarget, moves the golfer back
// from it: the drop (eased in between 0.1 and 0.2, at most 0.65, then times 0.75) becomes a
// sideways move, away from the club head, of the chain's root, the model's root bone and
// gSkelIKCharacter's test points. The feet are then put back on the ground (with bNormals, their
// terrain is read first), and the chain takes the root's height change and is posed again. Returns
// the move (negative), 0 when nothing moved.
static f32 SKEL_AdjustHipPosition(TSkeleton* pModel, TIKChain* pChain, f32* pTarget, int bNormals) {
    f32 fDx;
    f32 fDz;
    f32 fDrop;
    f32 fOldY;
    f32 fScale;
    f32 fDy;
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
        fDx = pChain->vEnd[0] - pChain->pLinks[0].vOffset[0];
        fDz = pChain->vEnd[2] - pChain->pLinks[0].vOffset[2];
        fScale = fDrop / (f32)Math_Sqrt(fDx * fDx + fDz * fDz);
        fDx *= fScale;
        fDz *= fScale;
        pChain->pLinks[0].vOffset[0] += fDx;
        pChain->pLinks[0].vOffset[2] += fDz;
        pModel->pBones[0].vLocalPos[0] += fDx;
        pModel->pBones[0].vLocalPos[2] += fDz;
        for (i = 0; i < 5; i++) {
            gSkelIKCharacter->aTestPoints[i][0] += fDx;
            gSkelIKCharacter->aTestPoints[i][2] += fDz;
        }
        if (bNormals) {
            Character_UpdateFeetTerrainInfo(gSkelIKCharacter, 1);
        }
        fOldY = pModel->pBones[0].vLocalPos[1];
        Character_PlaceFeetOnGround(gSkelIKCharacter);
        fDy = pModel->pBones[0].vLocalPos[1] - fOldY;
        pChain->pLinks[0].vOffset[1] += fDy;
        pChain->vEnd[1] += fDy;
        pChain->vEnd[0] += fDx;
        pChain->vEnd[2] += fDz;
        SKEL_TransformIKChain(pModel, pChain);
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
f32 SKEL_InitIKSkeleton(Character* pChar, f32* pTarget, int bNormals) {
    TSkeleton* pModel = pChar->pModel;
    TIKSkeleton* pSkel = pModel->pIKSkeleton;
    TIKChain* pChain = pModel->pIKSkeleton->pChains;
    f32 fDrop;

    if (pSkel == NULL || gSkelIKEnabled == 0) return 0.0f;
    gSkelIKCharacter = pChar;
    SKEL_SaveLeftHandGrip(pChar);
    SKEL_InitIKChain(pModel, pChain);
    fDrop = SKEL_AdjustHipPosition(pModel, pChain, pTarget, bNormals);
    pSkel->fHipRaiseMax = 0.025f;
    pSkel->fHipLowerMax = 0.15f;
    vec4flt_Zero(pSkel->vHipOffset);
    vec4flt_Zero(pSkel->vHipOffsetWeighted);
    pSkel->fHipOffsetWeight = 1.0f;
    pSkel->fRootLinkHeight = pChain->pLinks[0].vOffset[1];
    pSkel->fHipFollow = 0.025f;
    pSkel->fUnread = 0.05f;
    pSkel->nShoulderFrames = 0;
    Quat_IdentifyForMul(pSkel->qShoulderRot);
    SKEL_SolveIKChain(pModel, pChain, pTarget, pChain->nMaxIterations, SKEL_AdjustHipHeight,
                      pChain->fTolerance);
    SKEL_SetIKSolutionWeight(pSkel, 1.0f);
    pSkel->fIKBlendLeft = 0.0f;
    return fDrop;
}

// Builds an IK chain from its setup: a link per bone, each after the one before it.
static void SKEL_CreateIKChain(TSkeleton* pModel, TIKChain* pChain, TIKChainParams* pDef) {
    int i;
    s8 nPrev = -1;
    TIKBone* pLink;

    pChain->nLinks = pDef->nLinks;
    pChain->nMaxIterations = pDef->nMaxIterations;
    pChain->fTolerance = pDef->fTolerance;
    pChain->pLinks = Circular_MemAllocFunc(pChain->nLinks * sizeof(TIKBone), MEMTYPE_LOW, 64,
                                           "Skeleton.c", 1126);
    for (i = 0; i < pChain->nLinks; i++) {
        pLink = &pChain->pLinks[i];
        pLink->nBone = SKEL_GetBoneIDSwapIfLefty(pModel, pDef->pLinks[i].nBone);
        pLink->nPrev = nPrev;
        nPrev = i;
        pLink->uFlags = 0;
        pLink->nLockedAxis = pDef->pLinks[i].nLockedAxis;
        pLink->fTurnShare = pDef->pLinks[i].fTurnShare;
        pLink->fUnread1 = pDef->pLinks[i].fUnread1;
        pLink->fUnread2 = pDef->pLinks[i].fUnread2;
    }
}

// Makes a model's IK skeleton: an IK chain per setup in pDefs, the two per-bone IK rotation sets,
// the indexes of bones 0x24, 0x25, 0x11 and 0x12 (the shoulders and upper arms) in aUnreadArmBones, and the
// IK at rest: weight 0, hip offset limits 0.1 up and 0.2 down, no extra shoulder rotation.
static TIKSkeleton* SKEL_CreateIKSkeleton(TSkeleton* pModel, TIKInit* pDefs) {
    int i;
    TIKSkeleton* pSkel;
    TIKChainParams* pChainDefs = pDefs->pChainParams;
    s8 nChains = pDefs->nChains;

    pSkel = Circular_MemAllocFunc(sizeof(TIKSkeleton), MEMTYPE_LOW, 64, "Skeleton.c", 1148);
    pSkel->nChains = nChains;
    pSkel->pChains = Circular_MemAllocFunc(nChains * sizeof(TIKChain), MEMTYPE_LOW, 64, "Skeleton.c", 1151);
    for (i = 0; i < pSkel->nChains; i++) {
        SKEL_CreateIKChain(pModel, &pSkel->pChains[i], &pChainDefs[i]);
    }
    pSkel->pUnreadChainParams = pChainDefs;
    pSkel->pIKRots = Circular_MemAllocFunc(pModel->nBones * sizeof(f32[4]), MEMTYPE_LOW, 64,
                                           "Skeleton.c", 1159);
    pSkel->pWeightedRots = Circular_MemAllocFunc(pModel->nBones * sizeof(f32[4]), MEMTYPE_LOW, 64,
                                                 "Skeleton.c", 1160);
    pSkel->pUsedRots = pSkel->pIKRots;
    pSkel->nUnreadClubClass = -1;
    pSkel->nUnreadClipKey = -1;
    BitArray_ClearArray(pSkel->aIKBones, SKEL_MAX_BONES);
    pSkel->nUnread = 0;
    pSkel->fHipRaiseMax = 0.1f;
    pSkel->fHipLowerMax = 0.2f;
    vec4flt_Zero(pSkel->vHipOffset);
    vec4flt_Zero(pSkel->vHipOffsetWeighted);
    pSkel->fHipOffsetWeight = 1.0f;
    pSkel->fRootLinkHeight = 0.0f;
    pSkel->fHipFollow = 1.0f;
    pSkel->pClip = NULL;
    pSkel->fIKBlendLeft = 0.0f;
    pSkel->aUnreadArmBones[0] = SKEL_GetBoneIDSwapIfLefty(pModel, 0x24);
    pSkel->aUnreadArmBones[1] = SKEL_GetBoneIDSwapIfLefty(pModel, 0x25);
    pSkel->aUnreadArmBones[2] = SKEL_GetBoneIDSwapIfLefty(pModel, 0x11);
    pSkel->aUnreadArmBones[3] = SKEL_GetBoneIDSwapIfLefty(pModel, 0x12);
    SKEL_SetIKSolutionWeight(pSkel, 0.0f);
    Quat_IdentifyForMul(pSkel->qShoulderRot);
    pSkel->nShoulderFrames = 0;
    return pSkel;
}

// Frees a skeleton: its chains' links, the chains, and both rotation sets.
static void SKEL_FreeIKSkeleton(TIKSkeleton* pSkel) {
    int i;
    for (i = 0; i < pSkel->nChains; i++) {
        Circular_MemFreeFunc(pSkel->pChains[i].pLinks);
    }
    Circular_MemFreeFunc(pSkel->pChains);
    Circular_MemFreeFunc(pSkel->pWeightedRots);
    Circular_MemFreeFunc(pSkel->pIKRots);
    Circular_MemFreeFunc(pSkel);
}

// Loads a character model from pData (read through BYTESWAP_SWAPDATA): its bone count, two floats
// (fLeftFootLen, fRightFootLen), then per bone its 8-byte name, parent and position. nExtra more
// bones are added at the root, named GBall1 (0x54); a negative nExtra asks for that many bones in
// all. Then its matrices and poses, the bone lookup and left-handed tables (bLeftHanded), its IK
// skeleton when pDefs is given, every bone posed, its dynamic chains (the tail1 hair, the chest,
// gSkelPantBones' and gSkelSleeveBones' six each) and every bone's scale at 1.
TSkeleton* SKEL_LoadFromMem(u8* pData, s8 nExtra, TIKInit* pDefs, int bLeftHanded) {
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
    if (pDefs != NULL) {
        pModel->pIKSkeleton = SKEL_CreateIKSkeleton(pModel, pDefs);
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
        if (i == SKEL_GetBoneIDIndex(pModel, 0x22)) {
            SKEL_SetHalfJoint(pModel, SKEL_GetBoneIDIndex(pModel, 0x22),
                              SKEL_GetBoneIDIndex(pModel, 0x11),
                        pModel->qRightShoulderRest);
            if (BitArray_TestBit(aBits, SKEL_GetBoneIDIndex(pModel, 0x11))) {
                BitArray_SetBit(aBits, SKEL_GetBoneIDIndex(pModel, 0x22));
            }
            if (BitArray_TestBit(aModel, SKEL_GetBoneIDIndex(pModel, 0x11))) {
                BitArray_SetBit(aModel, SKEL_GetBoneIDIndex(pModel, 0x22));
            }
            BitArray_SetBit(pModel->aPosUpdateBits, SKEL_GetBoneIDIndex(pModel, 0x22));
            if (BitArray_TestBit(pModel->aRotUpdateBits, SKEL_GetBoneIDIndex(pModel, 0x11))) {
                BitArray_SetBit(pModel->aRotUpdateBits, SKEL_GetBoneIDIndex(pModel, 0x22));
            }
        } else if (i == SKEL_GetBoneIDIndex(pModel, 0x35)) {
            // bone 0x22 here too, not 0x35
            SKEL_SetHalfJoint(pModel, SKEL_GetBoneIDIndex(pModel, 0x22),
                              SKEL_GetBoneIDIndex(pModel, 0x11),
                        pModel->qLeftShoulderRest);
            if (BitArray_TestBit(aBits, SKEL_GetBoneIDIndex(pModel, 0x24))) {
                BitArray_SetBit(aBits, SKEL_GetBoneIDIndex(pModel, 0x35));
            }
            if (BitArray_TestBit(aModel, SKEL_GetBoneIDIndex(pModel, 0x24))) {
                BitArray_SetBit(aModel, SKEL_GetBoneIDIndex(pModel, 0x35));
            }
            BitArray_SetBit(pModel->aPosUpdateBits, SKEL_GetBoneIDIndex(pModel, 0x35));
            if (BitArray_TestBit(pModel->aRotUpdateBits, SKEL_GetBoneIDIndex(pModel, 0x24))) {
                BitArray_SetBit(pModel->aRotUpdateBits, SKEL_GetBoneIDIndex(pModel, 0x35));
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
                            SKEL_Vec3Add(pPose->vPos, pSkel->vHipOffsetWeighted, pPose->vPos);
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
                if (i == SKEL_GetBoneIDIndex(pModel, 1)) {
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
                && (i == SKEL_GetBoneIDIndex(pModel, 1)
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
    int nFirst = SKEL_GetBoneIDIndex(pModel, 0x22);
    int nSecond = SKEL_GetBoneIDIndex(pModel, 0x22);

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

// pA + pB into out, three floats (paired singles).
static asm void SKEL_Vec3Add(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 1, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 1, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 1, 0
    blr
}

// pA - pB into out, three floats (paired singles).
static asm void SKEL_Vec3Sub(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 1, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 1, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 1, 0
    blr
}

// pA - pB into out, four floats (paired singles).
static asm void SKEL_VecSub(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 0, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 0, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 0, 0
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
