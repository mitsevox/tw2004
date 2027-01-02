// DynChain.c: the bones that swing on their own as a character moves and the wind blows: a ponytail,
// the chest, the trouser legs and the sleeves. They are chains, each made from a bone down through its
// children and updated with the model.

#include "engine.h"
#include "character.h"
#include "ball.h"
#include "charstate.h"
#include "unsorted/cull.h"

static f32  DynChain_CalcSwaySpeed(u32 nFrame, f32 fPhase, f32 fWindSpeed);
static f32  DynChain_CalcWindSpeed(void);
static void DynChain_DoBoobSimulation(TSkeleton* pModel, DynChain* pChain, f32 fDelta);
static void DynChain_UpdateTail(TSkeleton* pModel, DynChain* pChain, f32 fDelta);
static void DynChain_UpdatePant(TSkeleton* pModel, DynChain* pChain, f32 fDelta);
static void DynChain_UpdateSleeve(TSkeleton* pModel, DynChain* pChain, f32 fDelta);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Add3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Subtract(const f32* src1, const f32* src2, f32* dest);

// The way each trouser chain faces, in the model's root space.
f32 gDynChainPantDirections[DYNCHAIN_NUM_PANTS][4] = {
    { 0.0f, 0.0f, -1.0f, 0.0f },    // DYNCHAIN_PANT_RIGHT_BACK
    { 0.0f, 0.0f, 1.0f, 0.0f },     // DYNCHAIN_PANT_RIGHT_FRONT
    { -1.0f, 0.0f, 0.0f, 0.0f },    // DYNCHAIN_PANT_RIGHT_OUTSIDE
    { 0.0f, 0.0f, -1.0f, 0.0f },    // DYNCHAIN_PANT_LEFT_BACK
    { 0.0f, 0.0f, 1.0f, 0.0f },     // DYNCHAIN_PANT_LEFT_FRONT
    { 1.0f, 0.0f, 0.0f, 0.0f },     // DYNCHAIN_PANT_LEFT_OUTSIDE
};

// What each sleeve chain's parent bone's pitch is compared with, in degrees: the nearer it is, the
// more the sleeve bends down (DynChain_UpdateSleeve).
f32 gDynChainSleeveAngles[DYNCHAIN_NUM_SLEEVES] = { 0.0f, 260.0f, 130.0f, 0.0f, 260.0f, 130.0f };

DynChainVars_t* gpDynChainVars;

// Makes the chains' settings. Nothing changes them afterward.
void DynChain_Init(void) {
    gpDynChainVars = Circular_MemAllocFunc(sizeof(DynChainVars_t), MEMTYPE_LOW, 0, "DynChain.c", 173);
    gpDynChainVars->aPantAxisSways[1].aSizes[0] = 3.6f;
    gpDynChainVars->aPantAxisSways[1].aSizes[1] = 6.0f;
    gpDynChainVars->aPantAxisSways[1].aSizes[2] = 9.9f;
    gpDynChainVars->aPantAxisSways[1].aPeriods[0] = 0.5f;
    gpDynChainVars->aPantAxisSways[1].aPeriods[1] = 0.5f;
    gpDynChainVars->aPantAxisSways[1].aPeriods[2] = 0.5f;
    gpDynChainVars->aPantAxisSways[1].aPhases[0] = 0.0f;
    gpDynChainVars->aPantAxisSways[1].aPhases[1] = 0.9f;
    gpDynChainVars->aPantAxisSways[1].aPhases[2] = 0.7f;
    gpDynChainVars->aPantAxisSways[1].aOffsets[0] = 0.0f;
    gpDynChainVars->aPantAxisSways[1].aOffsets[1] = 0.0f;
    gpDynChainVars->aPantAxisSways[1].aOffsets[2] = 0.0f;
    gpDynChainVars->aPantAxisSways[0].aSizes[0] = 2.0f;
    gpDynChainVars->aPantAxisSways[0].aSizes[1] = 4.0f;
    gpDynChainVars->aPantAxisSways[0].aSizes[2] = 8.0f;
    gpDynChainVars->aPantAxisSways[0].aPeriods[0] = 0.25f;
    gpDynChainVars->aPantAxisSways[0].aPeriods[1] = 0.25f;
    gpDynChainVars->aPantAxisSways[0].aPeriods[2] = 0.25f;
    gpDynChainVars->aPantAxisSways[0].aPhases[0] = 0.0f;
    gpDynChainVars->aPantAxisSways[0].aPhases[1] = 0.9f;
    gpDynChainVars->aPantAxisSways[0].aPhases[2] = 0.7f;
    gpDynChainVars->aPantAxisSways[0].aOffsets[0] = -2.0f;
    gpDynChainVars->aPantAxisSways[0].aOffsets[1] = 0.0f;
    gpDynChainVars->aPantAxisSways[0].aOffsets[2] = 3.0f;
    gpDynChainVars->aPantSways[DYNCHAIN_PANT_RIGHT_BACK] = 1;
    gpDynChainVars->aPantSways[DYNCHAIN_PANT_RIGHT_FRONT] = 1;
    gpDynChainVars->aPantSways[DYNCHAIN_PANT_RIGHT_OUTSIDE] = 1;
    gpDynChainVars->aPantSways[DYNCHAIN_PANT_LEFT_BACK] = 1;
    gpDynChainVars->aPantSways[DYNCHAIN_PANT_LEFT_FRONT] = 1;
    gpDynChainVars->aPantSways[DYNCHAIN_PANT_LEFT_OUTSIDE] = 1;
    gpDynChainVars->nFixedWindDirection = DYNCHAIN_WIND_ACTUAL;
    gpDynChainVars->nFixedWindSpeed = -1;
    gpDynChainVars->nMidWindSpeed = 10;
    gpDynChainVars->fGustDrop = 0.9f;
    gpDynChainVars->fCalmGustBase = 0.2f;
    gpDynChainVars->fStormGustBase = 1.5f;
    gpDynChainVars->fUpwindSize = 0.02f;
    gpDynChainVars->fUpwindSpeed = 1.0f;
    gpDynChainVars->fCalmSize = 0.6f;
    gpDynChainVars->fStormSize = 1.0f;
    gpDynChainVars->fCalmSpeed = 0.6f;
    gpDynChainVars->fStormSpeed = 1.0f;
    gpDynChainVars->fSleeveMaxBend = 14.0f;
    gpDynChainVars->fSleeveBendRange = 180.0f;
    gpDynChainVars->fUnread = 1.0f;
    gpDynChainVars->fSleeveSwaySize = 5.0f;
    gpDynChainVars->fSleeveAxisMix = 0.5f;
    gpDynChainVars->fSleeveSwayPeriod = 0.2f;
}

// Called at the start of a round.
void DynChain_InitIG_Empty(void) {
}

void DynChain_Shutdown(void) {
    Circular_MemFreeFunc(gpDynChainVars);
    gpDynChainVars = NULL;
}

// Sets up a link on bone nBone as the model stands now.
static void DynChain_InitLink(DynChainLink* pLink, TSkeleton* pModel, int nBone, s32 nType) {
    f32 vParent[4];
    f32 vBone[4];
    f32 vDiff[4];

    if (nBone != -1) {
        pLink->nBone = nBone;
        pLink->nParent = pModel->pBones[nBone].nParent;
        LLMath_CopyVec(pModel->pMatrices[nBone][3], pLink->vPosition);
        if (nType == DYNCHAIN_TAIL) {
            Vec4_CopyPoint(pModel->pPoses[pLink->nParent].vPos, vParent);
            Vec4_CopyPoint(pModel->pPoses[nBone].vPos, vBone);
            LLMath_Subtract3(vBone, vParent, vDiff);
            pLink->fLength = LLMath_NormalizeReturnLength3(vDiff, vDiff);
        } else {
            pLink->fLength = 0.5f;
        }
        pLink->fUnreadLag = 0.0f;
        Quat_Copy(pModel->pPoses[nBone].qRot, pLink->qBoneRotation);
        Quat_Copy(pModel->pPoses[nBone].qRot, pLink->qUnreadLastBoneRotation);
        Quat_Copy(pModel->pPoses[nBone].vPos, pLink->vBonePosition);
        Quat_Copy(pModel->pPoses[nBone].vPos, pLink->vUnreadLastBonePosition);
        vec4flt_Zero(pLink->vVelocity);
    }
}

// Sets up every link as the model stands now, and has the next update do it again. The links go on
// the bones from the chain's top one on, by index.
void DynChain_Reset(DynChain* pChain, TSkeleton* pModel) {
    int i;
    int nBone;

    if (pChain != NULL) {
        pChain->bReset = 1;
        nBone = pChain->nBone;
        for (i = 0; i < pChain->nLinks; i++) {
            DynChain_InitLink(&pChain->pLinks[i], pModel, nBone++, pChain->nType);
        }
    }
}

// Makes a chain from bone nBone down, with a link for it, its first child, that one's first child and
// so on. NULL without the bone. nIndex: which of the model's chains of this type it is.
DynChain* DynChain_Create(TSkeleton* pModel, int nBone, s32 nType, s32 nIndex) {
    DynChain* pChain;
    int nLinks;
    int nNext;
    int i;
    u8 bFound;

    nNext = nBone;
    if (nBone == SKEL_NO_BONE || nBone == -1) {
        return NULL;
    }
    bFound = 1;
    nLinks = 1;
    while (bFound == 1) {
        bFound = 0;
        for (i = 0; i < pModel->nBones; i++) {
            if (nNext == pModel->pBones[i].nParent) {
                nNext = i;
                bFound = 1;
                nLinks++;
                break;
            }
        }
    }
    pChain = Circular_MemAllocFunc(sizeof(DynChain), MEMTYPE_LOW, 64, "DynChain.c", 390);
    pChain->pLinks = Circular_MemAllocFunc(nLinks * sizeof(DynChainLink), MEMTYPE_LOW, 64, "DynChain.c", 392);
    pChain->nLinks = nLinks;
    pChain->nBone = nBone;
    pChain->nType = nType;
    pChain->nIndex = nIndex;
    pChain->nFrame = 0;
    pChain->nSwayTicks = 0;
    DynChain_Reset(pChain, pModel);
    return pChain;
}

void DynChain_Destroy(DynChain* pChain) {
    Circular_MemFreeFunc(pChain->pLinks);
    Circular_MemFreeFunc(pChain);
}

// Turns pIn (x, y, z, w) by pMtx's rotation into pOut; w is copied.
static void DynChain_RotateVector(const f32 (*pMtx)[4], const f32* pIn, f32* pOut) {
    pOut[0] = pIn[2] * pMtx[2][0] + (pIn[0] * pMtx[0][0] + pIn[1] * pMtx[1][0]);
    pOut[1] = pIn[2] * pMtx[2][1] + (pIn[0] * pMtx[0][1] + pIn[1] * pMtx[1][1]);
    pOut[2] = pIn[2] * pMtx[2][2] + (pIn[0] * pMtx[0][2] + pIn[1] * pMtx[1][2]);
    pOut[3] = pIn[3];
}

// Updates a chain by fDelta seconds, after setting it up again if DynChain_Reset asked for it. Does
// nothing when no time has passed.
void DynChain_Update(TSkeleton* pModel, DynChain* pChain, f32 fDelta) {
    if (fDelta && pChain != NULL) {
        if (pChain->bReset) {
            DynChain_Reset(pChain, pModel);
            pChain->bReset = 0;
        }
        if (pChain->nBone == SKEL_NO_BONE || pChain->nBone == -1) {
            return;
        }
        if (pChain->nType == DYNCHAIN_TAIL) {
            DynChain_UpdateTail(pModel, pChain, fDelta);
        }
        if (pChain->nType == DYNCHAIN_CHEST) {
            DynChain_DoBoobSimulation(pModel, pChain, fDelta);
        }
        if (pChain->nType == DYNCHAIN_PANT) {
            DynChain_UpdatePant(pModel, pChain, fDelta);
        }
        if (pChain->nType == DYNCHAIN_SLEEVE) {
            DynChain_UpdateSleeve(pModel, pChain, fDelta);
        }
    }
}

// Swings one side of the chest. Its tip belongs fLength from the bone along the bone's z axis, and
// moves back toward there with a velocity that gravity pulls down and drag slows. The model's
// fChestSwing scales its top speed and how far off it may be (0.4 at 1); it never moves off along the
// bone's y axis. The bone then turns by the angle between its z axis and the tip. Not in the front end.
static void DynChain_DoBoobSimulation(TSkeleton* pModel, DynChain* pChain, f32 fDelta) {
    f32 mScale[4][4];
    f32 mRot[4][4];
    f32 qTurn[4];
    f32 vAxis[4];
    f32 vRest[4];
    f32 vZ[4];
    f32 vUnitY[4];
    f32 vY[4];
    f32 vX[4];
    f32 vUnitX[4];
    f32 vUnitZ[4];
    f32 vToRest[4];
    f32 vToTip[4];
    f32 vFacing[4];
    f32 vBonePos[4];
    f32 vOffset[4];
    f32 vDrag[4];
    f32 vAlongY[4];
    f32 fSwing;
    f32 fMaxLag;
    f32 fMaxSpeed;
    f32 fLag;
    f32 fSpeed;
    f32 fDrag;
    f32 fAngle;

    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        return;
    }
    fSwing = pModel->fChestSwing;
    if (0.0f == fSwing) {
        return;
    }
    fMaxLag = 0.4f * fSwing;
    fMaxSpeed = 5.2000003f * fDelta * fSwing;
    vUnitY[0] = 0.0f;
    vUnitY[1] = 1.0f;
    vUnitY[2] = 0.0f;
    vUnitX[0] = 1.0f;
    vUnitX[1] = 0.0f;
    vUnitX[2] = 0.0f;
    vUnitZ[0] = 0.0f;
    vUnitZ[1] = 0.0f;
    vUnitZ[2] = 1.0f;
    DynChain_RotateVector(pModel->pMatrices[pChain->nBone], vUnitY, vY);
    DynChain_RotateVector(pModel->pMatrices[pChain->nBone], vUnitX, vX);
    DynChain_RotateVector(pModel->pMatrices[pChain->nBone], vUnitZ, vZ);
    LLMath_Normalize3(vZ, vZ);
    LLMath_Normalize3(vX, vX);
    LLMath_Normalize3(vY, vY);
    vec4flt_Copy3(vZ, vFacing);
    vRest[0] = vZ[0] * pChain->pLinks->fLength + pModel->pMatrices[pChain->nBone][3][0];
    vRest[1] = vZ[1] * pChain->pLinks->fLength + pModel->pMatrices[pChain->nBone][3][1];
    vRest[2] = vZ[2] * pChain->pLinks->fLength + pModel->pMatrices[pChain->nBone][3][2];

    // Pull it toward its place, and down.
    LLMath_Subtract3(vRest, pChain->pLinks->vPosition, vToRest);
    fLag = Math_Sqrt(LLMath_LengthSquared3(vToRest));
    LLMath_Scale3(fDelta, vToRest, vToRest);
    LLMath_Add3(pChain->pLinks->vVelocity, vToRest, pChain->pLinks->vVelocity);
    pChain->pLinks->vVelocity[1] -= 0.018f * fDelta;
    fSpeed = Math_Sqrt(LLMath_LengthSquared3(pChain->pLinks->vVelocity));
    if (fSpeed > fMaxSpeed) {
        fSpeed = fMaxSpeed;
        LLMath_Normalize3(pChain->pLinks->vVelocity, pChain->pLinks->vVelocity);
        LLMath_Scale3(fMaxSpeed, pChain->pLinks->vVelocity, pChain->pLinks->vVelocity);
    }
    if (fLag > fMaxLag) {
        // Too far off: put it at the limit, moving toward its place.
        LLMath_Normalize3(vToRest, vToRest);
        LLMath_Scale3(-fMaxLag, vToRest, vOffset);
        LLMath_Add3(vRest, vOffset, pChain->pLinks->vPosition);
        LLMath_Subtract3(vRest, pChain->pLinks->vPosition, vToRest);
        LLMath_Normalize3(vToRest, vToRest);
        LLMath_Scale3(fSpeed, vToRest, pChain->pLinks->vVelocity);
    }
    fDrag = -0.069f * fDelta;
    if (fabs(fDrag) < fabs(fSpeed)) {
        LLMath_Normalize3(pChain->pLinks->vVelocity, vDrag);
        LLMath_Scale3(fDrag, vDrag, vDrag);
        LLMath_Add3(pChain->pLinks->vVelocity, vDrag, pChain->pLinks->vVelocity);
        LLMath_Add3(pChain->pLinks->vVelocity, pChain->pLinks->vPosition, pChain->pLinks->vPosition);
    }

    // Take out the part of its offset along the bone's y axis.
    LLMath_Subtract3(vRest, pChain->pLinks->vPosition, vToRest);
    LLMath_Scale3(LLMath_DotProduct3(vToRest, vY), vY, vAlongY);
    LLMath_Add3(vAlongY, pChain->pLinks->vPosition, pChain->pLinks->vPosition);
    LLMath_Subtract3(pChain->pLinks->vPosition, pModel->pMatrices[pChain->nBone][3], vToTip);
    LLMath_Normalize3(vToTip, vToTip);
    pChain->pLinks->fUnreadLag = fLag;

    // Turn the bone, and rebuild its matrix.
    if ((vFacing[0] - vToTip[0]) * (vFacing[0] - vToTip[0]) +
            (vFacing[1] - vToTip[1]) * (vFacing[1] - vToTip[1]) +
            (vFacing[2] - vToTip[2]) * (vFacing[2] - vToTip[2]) > 0.00001f) {
        LLMath_Normalize3(vToTip, vToTip);
        LLMath_Normalize3(vFacing, vFacing);
        LLMath_CrossProduct3W0(vToTip, vFacing, vAxis);
        fAngle = acosf(LLMath_DotProduct3(vToTip, vFacing));
        if (fAngle > 0.00001f) {
            LLMath_Normalize3(vAxis, vAxis);
            vAxis[0] *= fAngle;
            vAxis[1] *= fAngle;
            vAxis[2] *= fAngle;
            Quat_BuildFromVector(vAxis, qTurn);
            Quat_Multiply(pModel->pPoses[pChain->nBone].qRot, qTurn, pModel->pPoses[pChain->nBone].qRot);
        }
        Quat_QuatToMatrix(pModel->pPoses[pChain->nBone].qRot, mRot);
        LLMath_IdentifyMat(mScale);
        mScale[0][0] = pModel->aBoneScales[pChain->nBone][0];
        mScale[1][1] = pModel->aBoneScales[pChain->nBone][1];
        mScale[2][2] = pModel->aBoneScales[pChain->nBone][2];
        LLMath_CopyVec(pModel->pMatrices[pChain->nBone][3], vBonePos);
        LLMath_mat44fltMultiplyList33(mRot, mScale, pModel->pMatrices[pChain->nBone], 3);
        LLMath_CopyVec(vBonePos, pModel->pMatrices[pChain->nBone][3]);
        SKEL_UpdateSkinningMatrix(pModel, pModel->pMatrices[pChain->nBone], pChain->nBone);
    }
    vec4flt_Copy3(pChain->pLinks->vPosition, pChain->pLinks->vUnreadLastPosition);
}

// Moves a ponytail. Each link below the top one goes from where the last update put it toward where
// the pose has it now: by a steady step plus one that grows with the distance, both smaller further
// down the chain. The model's fPonytailStiffness lessens the first and raises the second. A link 0.4
// or more away goes all the way at once. It is then kept from passing 0.025 along the top bone's z
// axis and put fLength from its parent. Each bone but the last then turns as its direction to the
// next one did.
static void DynChain_UpdateTail(TSkeleton* pModel, DynChain* pChain, f32 fDelta) {
    f32 mScale[4][4];
    f32 mRot[4][4];
    f32 vNowToNext[4];
    f32 vWasToNext[4];
    f32 vAxis[4];
    f32 vLinkPos[4];
    f32 qTurn[4];
    f32 vParent[4];
    f32 vDiff[4];
    f32 vUnitZ[4];
    f32 vZ[4];
    f32 vLimit[4];
    f32 vLimitOffset[4];
    f32 vPoint[4];
    f32 vBonePos[4];
    f32 fSteadyStep;
    f32 fLoose;
    f32 fPullStep;
    f32 fStiffness;
    f32 fDownChain;
    f32 fDistance;
    f32 fShare;
    f32 fStep;
    f32 fDot;
    f32 fAngle;
    int i;

    fStiffness = pModel->fPonytailStiffness;
    vUnitZ[0] = 0.0f;
    vUnitZ[1] = 0.0f;
    vUnitZ[2] = 1.0f;
    DynChain_RotateVector(pModel->pMatrices[pChain->nBone], vUnitZ, vZ);
    LLMath_Normalize3(vZ, vZ);
    vec4flt_Copy3(pModel->pMatrices[pChain->nBone][3], vLimit);
    LLMath_Scale3(0.025f, vZ, vLimitOffset);
    LLMath_Add3(vLimit, vLimitOffset, vLimit);

    // Each link's offset to the next bone as the model stands now.
    for (i = 0; i < pChain->nLinks - 1; i++) {
        pChain->pLinks[i].vToNext[0] =
            pModel->pPoses[pChain->nBone + i + 1].vPos[0] - pModel->pPoses[pChain->nBone + i].vPos[0];
        pChain->pLinks[i].vToNext[1] =
            pModel->pPoses[pChain->nBone + i + 1].vPos[1] - pModel->pPoses[pChain->nBone + i].vPos[1];
        pChain->pLinks[i].vToNext[2] =
            pModel->pPoses[pChain->nBone + i + 1].vPos[2] - pModel->pPoses[pChain->nBone + i].vPos[2];
        pChain->pLinks[i].vToNext[3] = 0.0f;
    }

    // Move each link below the top one.
    fSteadyStep = 0.5f * fDelta;
    fLoose = 1.0f - fStiffness;
    fPullStep = 30.0f * fStiffness * fDelta;
    for (i = 1; i < pChain->nLinks; i++) {
        fDownChain = (f32)i / (f32)(pChain->nLinks + 1);
        Quat_Copy(pModel->pPoses[pChain->nBone + i].vPos, vLinkPos);
        pChain->pLinks[i].vBonePosition[3] = 1.0f;
        vLinkPos[3] = 1.0f;
        vDiff[0] = vLinkPos[0] - pChain->pLinks[i].vBonePosition[0];
        vDiff[1] = vLinkPos[1] - pChain->pLinks[i].vBonePosition[1];
        vDiff[2] = vLinkPos[2] - pChain->pLinks[i].vBonePosition[2];
        vDiff[3] = 0.0f;
        fDistance = LLMath_NormalizeReturnLength(vDiff, vDiff);
        if (fDistance < 0.4f) {
            // Close to where it was: go only a step toward the pose.
            fShare = 1.0f - fDownChain;
            fStep = fShare * fSteadyStep;
            fStep *= fLoose;
            fStep = fDistance / 0.4f * (fShare * fPullStep) + fStep;
            if (fStep > fDistance) {
                fStep = fDistance;
            }
            vLinkPos[0] = vDiff[0] * fStep + pChain->pLinks[i].vBonePosition[0];
            vLinkPos[1] = vDiff[1] * fStep + pChain->pLinks[i].vBonePosition[1];
            vLinkPos[2] = vDiff[2] * fStep + pChain->pLinks[i].vBonePosition[2];
        }
        vPoint[0] = vLinkPos[0];
        vPoint[1] = vLinkPos[1];
        vPoint[2] = vLinkPos[2];
        LLMath_Subtract3(vLimit, vPoint, vLimitOffset);
        fDot = LLMath_DotProduct3(vLimitOffset, vZ);
        if (fDot < 0.0f) {
            vLinkPos[0] += vZ[0] * fDot;
            vLinkPos[1] += vZ[1] * fDot;
            vLinkPos[2] += vZ[2] * fDot;
        }
        Quat_Copy(pModel->pPoses[pChain->pLinks[i].nParent].vPos, vParent);
        vDiff[0] = vLinkPos[0] - vParent[0];
        vDiff[1] = vLinkPos[1] - vParent[1];
        vDiff[2] = vLinkPos[2] - vParent[2];
        if (0.0f != vDiff[0] && 0.0f != vDiff[1] && 0.0f != vDiff[2]) {
            LLMath_Normalize3(vDiff, vDiff);
        }
        vLinkPos[0] = vDiff[0] * pChain->pLinks[i].fLength + vParent[0];
        vLinkPos[1] = vDiff[1] * pChain->pLinks[i].fLength + vParent[1];
        vLinkPos[2] = vDiff[2] * pChain->pLinks[i].fLength + vParent[2];
        Quat_Copy(vLinkPos, pChain->pLinks[i].vBonePosition);
        Quat_Copy(vLinkPos, pModel->pPoses[pChain->nBone + i].vPos);
        Vec4_CopyPoint(vLinkPos, pModel->pMatrices[pChain->nBone + i][3]);
        SKEL_UpdateSkinningMatrix(pModel, pModel->pMatrices[pChain->nBone + i], pChain->nBone + i);
    }

    // Turn each bone as its direction to the next one turned, and rebuild its matrix.
    for (i = 0; i < pChain->nLinks; i++) {
        if (i + 1 < pChain->nLinks) {
            vNowToNext[0] =
                pModel->pPoses[pChain->nBone + i + 1].vPos[0] - pModel->pPoses[pChain->nBone + i].vPos[0];
            vNowToNext[1] =
                pModel->pPoses[pChain->nBone + i + 1].vPos[1] - pModel->pPoses[pChain->nBone + i].vPos[1];
            vNowToNext[2] =
                pModel->pPoses[pChain->nBone + i + 1].vPos[2] - pModel->pPoses[pChain->nBone + i].vPos[2];
            vNowToNext[3] = 0.0f;
            vec4flt_Copy3(pChain->pLinks[i].vToNext, vWasToNext);
            if (0.0f != vNowToNext[0] || 0.0f != vNowToNext[1] || 0.0f != vNowToNext[2]) {
                LLMath_Normalize3(vNowToNext, vNowToNext);
            }
            if (0.0f != vWasToNext[0] || 0.0f != vWasToNext[1] || 0.0f != vWasToNext[2]) {
                LLMath_Normalize3(vWasToNext, vWasToNext);
            }
            if ((f32)Math_Sqrt((vWasToNext[0] - vNowToNext[0]) * (vWasToNext[0] - vNowToNext[0]) +
                               (vWasToNext[1] - vNowToNext[1]) * (vWasToNext[1] - vNowToNext[1]) +
                               (vWasToNext[2] - vNowToNext[2]) * (vWasToNext[2] - vNowToNext[2])) > 0.001f) {
                LLMath_CrossProduct3W0(vWasToNext, vNowToNext, vAxis);
                fAngle = acosf(LLMath_DotProduct3(vNowToNext, vWasToNext));
                if (fabs(fAngle) > 0.01f) {
                    if (0.0f != vAxis[0] || 0.0f != vAxis[1] || 0.0f != vAxis[2]) {
                        LLMath_Normalize3(vAxis, vAxis);
                    }
                    vAxis[0] *= fAngle;
                    vAxis[1] *= fAngle;
                    vAxis[2] *= fAngle;
                    Quat_BuildFromVector(vAxis, qTurn);
                    Quat_Multiply(pModel->pPoses[pChain->nBone + i].qRot, qTurn,
                                  pModel->pPoses[pChain->nBone + i].qRot);
                }
            }
            Quat_QuatToMatrix(pModel->pPoses[pChain->nBone + i].qRot, mRot);
            LLMath_IdentifyMat(mScale);
            mScale[0][0] = pModel->aBoneScales[pChain->nBone + i][0];
            mScale[1][1] = pModel->aBoneScales[pChain->nBone + i][1];
            mScale[2][2] = pModel->aBoneScales[pChain->nBone + i][2];
            LLMath_CopyVec(pModel->pMatrices[pChain->nBone + i][3], vBonePos);
            LLMath_mat44fltMultiplyList33(mRot, mScale, pModel->pMatrices[pChain->nBone + i], 3);
            LLMath_CopyVec(vBonePos, pModel->pMatrices[pChain->nBone + i][3]);
            SKEL_UpdateSkinningMatrix(pModel, pModel->pMatrices[pChain->nBone + i], pChain->nBone + i);
        } else {
            // The last bone takes the rotation of the one above it (not in 4-link chains).
            if (pChain->nLinks != 4) {
                Quat_Copy(pModel->pPoses[pChain->nBone + i - 1].qRot, pModel->pPoses[pChain->nBone + i].qRot);
            }
            Quat_QuatToMatrix(pModel->pPoses[pChain->nBone + i].qRot, mRot);
            LLMath_IdentifyMat(mScale);
            mScale[0][0] = pModel->aBoneScales[pChain->nBone + i][0];
            mScale[1][1] = pModel->aBoneScales[pChain->nBone + i][1];
            mScale[2][2] = pModel->aBoneScales[pChain->nBone + i][2];
            LLMath_CopyVec(pModel->pMatrices[pChain->nBone + i][3], vBonePos);
            LLMath_mat44fltMultiplyList33(mRot, mScale, pModel->pMatrices[pChain->nBone + i], 3);
            LLMath_CopyVec(vBonePos, pModel->pMatrices[pChain->nBone + i][3]);
            SKEL_UpdateSkinningMatrix(pModel, pModel->pMatrices[pChain->nBone + i], pChain->nBone + i);
        }
        Quat_Copy(pChain->pLinks[i].qBoneRotation, pChain->pLinks[i].qUnreadLastBoneRotation);
        Quat_Copy(pChain->pLinks[i].vBonePosition, pChain->pLinks[i].vUnreadLastBonePosition);
    }
}

// Sways one side of a trouser leg in the wind. Each link turns about two axes by sine waves
// (aPantAxisSways): the bigger the more that side faces the way the wind blows (times the model's
// fPantWindEffect), the bigger the stronger the wind up to nMidWindSpeed, and the faster the stronger
// the wind. The bones are posed with the sway, and their local rotations then put back. Not in the
// front end.
static void DynChain_UpdatePant(TSkeleton* pModel, DynChain* pChain, f32 fDelta) {
    f32 vFirstAxis[4];
    f32 vSecondAxis[4];
    f32 vFixedWind[4];
    f32 vWind[4];
    f32 vPant[4];
    f32 qTurn[4];
    f32 qOut[4];
    u32 aBoneBits[4];
    f32 fPeriod;
    f32 fPhase;
    f32 fGustSpeed;
    f32 fFacing;
    f32 fFacingSpeed;
    f32 fFacingSize;
    f32 fStrengthSpeed;
    f32 fStrengthSize;
    f32 fWindSpeed;
    f32 fWindEffect;
    f32 fT;
    f32 fSize;
    f32 fAngle;
    s32 nTicks;
    u32 nPeriod;
    int i;

    fWindEffect = pModel->fPantWindEffect;
    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        return;
    }
    BitArray_ClearArray(aBoneBits, SKEL_MAX_BONES);
    fWindSpeed = DynChain_CalcWindSpeed();
    nTicks = 60.0f * (FRAME_RATE * fDelta);
    if (pChain->nIndex < DYNCHAIN_PANT_LEFT_BACK) {
        fPhase = 0.72f / 180.0f * PI * pChain->nIndex;
    } else {
        fPhase = 0.72f / 180.0f * PI * (pChain->nIndex - DYNCHAIN_PANT_LEFT_BACK) + PI / 4.0f;
    }
    fGustSpeed = DynChain_CalcSwaySpeed(pChain->nFrame, fPhase, fWindSpeed);
    pChain->nFrame++;
    nTicks = nTicks * fGustSpeed;
    pChain->nSwayTicks += nTicks;

    // The way the wind blows.
    if (gpDynChainVars->nFixedWindDirection == DYNCHAIN_WIND_ACTUAL) {
        Wind_GetDirection(vWind);
    } else {
        // Never used, as nFixedWindDirection is always DYNCHAIN_WIND_ACTUAL.
        if (gpDynChainVars->nFixedWindDirection == DYNCHAIN_WIND_POSITIVE_X) {
            vFixedWind[0] = 1.0f;
            vFixedWind[1] = 0.0f;
            vFixedWind[2] = 0.0f;
            vFixedWind[3] = 0.0f;
        } else if (gpDynChainVars->nFixedWindDirection == DYNCHAIN_WIND_POSITIVE_Z) {
            vFixedWind[0] = 0.0f;
            vFixedWind[1] = 0.0f;
            vFixedWind[2] = 1.0f;
            vFixedWind[3] = 0.0f;
        } else if (gpDynChainVars->nFixedWindDirection == DYNCHAIN_WIND_NEGATIVE_X) {
            vFixedWind[0] = -1.0f;
            vFixedWind[1] = 0.0f;
            vFixedWind[2] = 0.0f;
            vFixedWind[3] = 0.0f;
        } else {
            vFixedWind[0] = 0.0f;
            vFixedWind[1] = 0.0f;
            vFixedWind[2] = -1.0f;
            vFixedWind[3] = 0.0f;
        }
        LLMath_mat44fltMultiply(pModel->pMatrices[0], (Vec4*)vFixedWind, (Vec4*)vWind);
    }
    LLMath_mat44fltMultiply(pModel->pMatrices[0], (Vec4*)gDynChainPantDirections[pChain->nIndex],
                            (Vec4*)vPant);
    vPant[1] = 0.0f;
    vWind[1] = 0.0f;
    fFacing = LLMath_DotProduct3(vPant, vWind);
    fFacing = (1.0f + fFacing) / 2.0f;
    fFacing *= fWindEffect;
    fFacingSpeed = (1.0f - gpDynChainVars->fUpwindSpeed) * fFacing + gpDynChainVars->fUpwindSpeed;
    fFacingSize = (1.0f - gpDynChainVars->fUpwindSize) * fFacing + gpDynChainVars->fUpwindSize;
    if (fWindSpeed < gpDynChainVars->nMidWindSpeed) {
        fT = fWindSpeed / gpDynChainVars->nMidWindSpeed;
        fStrengthSpeed = (1.0f - gpDynChainVars->fCalmSpeed) * fT + gpDynChainVars->fCalmSpeed;
        fStrengthSize = (1.0f - gpDynChainVars->fCalmSize) * fT + gpDynChainVars->fCalmSize;
    } else {
        if (DYNCHAIN_MAX_WIND_SPEED == gpDynChainVars->nMidWindSpeed) {
            fT = 1.0f;
        } else {
            fT = (fWindSpeed - gpDynChainVars->nMidWindSpeed) /
                 (DYNCHAIN_MAX_WIND_SPEED - gpDynChainVars->nMidWindSpeed);
        }
        fStrengthSpeed = (gpDynChainVars->fStormSpeed - 1.0f) * fT + 1.0f;
        fStrengthSize = (gpDynChainVars->fStormSize - 1.0f) * fT + 1.0f;
    }

    // The first sway, after keeping each bone's local rotation.
    for (i = 0; i < pChain->nLinks; i++) {
        if (pChain->nIndex == DYNCHAIN_PANT_RIGHT_OUTSIDE || pChain->nIndex == DYNCHAIN_PANT_LEFT_OUTSIDE) {
            vFirstAxis[0] = 0.0f;
            vFirstAxis[1] = 0.0f;
            vFirstAxis[2] = 1.0f;
            vFirstAxis[3] = 0.0f;
        } else {
            vFirstAxis[0] = 1.0f;
            vFirstAxis[1] = 0.0f;
            vFirstAxis[2] = 0.0f;
            vFirstAxis[3] = 0.0f;
        }
        fPeriod = 60.0f * FRAME_RATE * gpDynChainVars->aPantAxisSways[0].aPeriods[i];
        if (0.0f != fFacingSpeed) {
            fPeriod = fPeriod * (1.0f / fFacingSpeed);
        } else {
            fPeriod = 100000000.0f;
        }
        if (0.0f != fStrengthSpeed) {
            fPeriod = fPeriod * (1.0f / fStrengthSpeed);
        } else {
            fPeriod = 100000000.0f;
        }
        fSize = DEG(gpDynChainVars->aPantAxisSways[0].aSizes[i]);
        fSize *= fFacingSize;
        fSize *= fStrengthSize;
        if (0.0f != fPeriod) {
            nPeriod = fPeriod;
            fT = (f32)(pChain->nSwayTicks % nPeriod) / fPeriod;
            fAngle = fSize * sinf(2.0f * PI * fT +
                                  PI * (2.0f * gpDynChainVars->aPantAxisSways[0].aPhases[i]));
            fAngle += PI * gpDynChainVars->aPantAxisSways[0].aOffsets[i] / 180.0f;
        } else {
            fAngle = 0.0f;
        }
        LLMath_Scale(fAngle, vFirstAxis, vFirstAxis);
        Quat_BuildFromVector(vFirstAxis, qTurn);
        Quat_Copy(pModel->pBones[pChain->pLinks[i].nBone].qLocalRot, pChain->pLinks[i].qBoneRotation);
        if (gpDynChainVars->aPantSways[pChain->nIndex] != 0) {
            Quat_Multiply(pModel->pBones[pChain->pLinks[i].nBone].qLocalRot, qTurn, qOut);
            Quat_Copy(qOut, pModel->pBones[pChain->pLinks[i].nBone].qLocalRot);
            BitArray_SetBit(aBoneBits, pChain->pLinks[i].nBone);
        }
    }

    // The second sway, about the other axis.
    for (i = 0; i < pChain->nLinks; i++) {
        if (pChain->nIndex == DYNCHAIN_PANT_RIGHT_OUTSIDE || pChain->nIndex == DYNCHAIN_PANT_LEFT_OUTSIDE) {
            vSecondAxis[0] = 1.0f;
            vSecondAxis[1] = 0.0f;
            vSecondAxis[2] = 0.0f;
            vSecondAxis[3] = 0.0f;
        } else {
            vSecondAxis[0] = 0.0f;
            vSecondAxis[1] = 0.0f;
            vSecondAxis[2] = 1.0f;
            vSecondAxis[3] = 0.0f;
        }
        fPeriod = 60.0f * FRAME_RATE * gpDynChainVars->aPantAxisSways[1].aPeriods[i];
        if (0.0f != fFacingSpeed) {
            fPeriod = fPeriod * (1.0f / fFacingSpeed);
        } else {
            fPeriod = 100000000.0f;
        }
        if (0.0f != fStrengthSpeed) {
            fPeriod = fPeriod * (1.0f / fStrengthSpeed);
        } else {
            fPeriod = 100000000.0f;
        }
        fSize = DEG(gpDynChainVars->aPantAxisSways[1].aSizes[i]);
        fSize *= fFacingSize;
        fSize *= fStrengthSize;
        if (0.0f != fPeriod) {
            nPeriod = fPeriod;
            fT = (f32)(pChain->nSwayTicks % nPeriod) / fPeriod;
            fAngle = fSize * sinf(2.0f * PI * fT +
                                  PI * (2.0f * gpDynChainVars->aPantAxisSways[1].aPhases[i]));
            fAngle += PI * gpDynChainVars->aPantAxisSways[1].aOffsets[i] / 180.0f;
        } else {
            fAngle = 0.0f;
        }
        LLMath_Scale(fAngle, vSecondAxis, vSecondAxis);
        Quat_BuildFromVector(vSecondAxis, qTurn);
        if (gpDynChainVars->aPantSways[pChain->nIndex] != 0) {
            Quat_Multiply(pModel->pBones[pChain->pLinks[i].nBone].qLocalRot, qTurn, qOut);
            Quat_Copy(qOut, pModel->pBones[pChain->pLinks[i].nBone].qLocalRot);
            BitArray_SetBit(aBoneBits, pChain->pLinks[i].nBone);
        }
    }
    SKEL_TransformBones(pModel, aBoneBits);
    for (i = 0; i < pChain->nLinks; i++) {
        Quat_Copy(pChain->pLinks[i].qBoneRotation, pModel->pBones[pChain->pLinks[i].nBone].qLocalRot);
    }
}

// Bends a sleeve down and sways it, by moving the chain's top bone around that bone's parent. The more
// level the sleeve is, and the nearer its parent's pitch is to gDynChainSleeveAngles, the more it
// bends down (fSleeveMaxBend at most, times the model's fSleeveBend). It then sways by a sine wave
// about an axis at right angles to itself. Not in the front end.
static void DynChain_UpdateSleeve(TSkeleton* pModel, DynChain* pChain, f32 fDelta) {
    f32 qTurn[4];
    f32 vSleeveDir[4];
    f32 vSleeve[4];
    f32 vDown[4];
    f32 vBent[4];
    f32 vSide[4];
    f32 vAxis[4];
    f32 vAxisDir[4];
    f32 vTurn[4];
    f32 vUpperArm[4];
    f32 vUpperArmDir[4];
    f32 vFromParent[4];
    f32 vBentDir[4];
    f32 vSwung[4];
    f32 fYaw;
    f32 fPitch;
    f32 fRoll;
    f32 fWindSpeed;
    f32 fGustSpeed;
    f32 fBendShare;
    f32 fModelBend;
    f32 fPitchDifference;
    f32 fT;
    f32 fStrengthSpeed;
    f32 fStrengthSize;
    f32 fPeriod;
    f32 fAngle;
    f32 fStrength;
    s32 nTicks;
    f32 fSwaySize;
    f32 fWave;
    u32 nPeriod;
    int nUpperArm;
    int i;

    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        return;
    }
    fWindSpeed = DynChain_CalcWindSpeed();
    nTicks = 60.0f * (FRAME_RATE * fDelta);
    fModelBend = pModel->fSleeveBend;
    fGustSpeed = DynChain_CalcSwaySpeed(pChain->nFrame, PI * pChain->nIndex / 8.0f, fWindSpeed);
    pChain->nFrame++;
    nTicks = nTicks * fGustSpeed;
    pChain->nSwayTicks += nTicks;
    LLMath_Subtract(pModel->pMatrices[pChain->pLinks->nBone][3],
                    pModel->pMatrices[pChain->pLinks->nParent][3], vSleeve);
    if (0.0f != vSleeve[0] || 0.0f != vSleeve[1] || 0.0f != vSleeve[2]) {
        // Bend it down.
        LLMath_Normalize3(vSleeve, vSleeveDir);
        fBendShare = 1.0f - fabsf(vSleeveDir[1]);
        Quat_ExtractEulerAngles(pModel->pPoses[pChain->pLinks->nParent].qRot, &fYaw, &fPitch, &fRoll);
        fPitchDifference = fabsf(180.0f / PI * fPitch - gDynChainSleeveAngles[pChain->nIndex]);
        if (fPitchDifference > 360.0f) {
            fPitchDifference = (s32)fPitchDifference % 360;
        }
        if (fPitchDifference > gpDynChainVars->fSleeveBendRange || 0.0f == gpDynChainVars->fSleeveBendRange) {
            fBendShare = 0.0f;
        } else {
            fBendShare *= 1.0f - fPitchDifference / gpDynChainVars->fSleeveBendRange;
        }
        fBendShare *= fModelBend;
        LLMath_CopyVec(vSleeve, vDown);
        vDown[1] = vDown[1] - 1.0f;
        LLMath_CrossProduct3W0(vSleeve, vDown, vAxis);
        if (0.0f != vAxis[0] || 0.0f != vAxis[1] || 0.0f != vAxis[2]) {
            LLMath_Normalize3(vAxis, vAxisDir);
            LLMath_Scale(DEG(gpDynChainVars->fSleeveMaxBend) * fBendShare, vAxisDir, vTurn);
            Quat_BuildFromVector(vTurn, qTurn);
            Quat_RotateVector(qTurn, vSleeve, vBent);
            LLMath_Add3(vBent, pModel->pMatrices[pChain->pLinks->nParent][3],
                        pModel->pMatrices[pChain->pLinks->nBone][3]);

            // The sway, bigger the stronger the wind up to nMidWindSpeed, and the faster the
            // stronger it is.
            if (fWindSpeed < gpDynChainVars->nMidWindSpeed) {
                fT = fWindSpeed / gpDynChainVars->nMidWindSpeed;
                fStrengthSpeed = (1.0f - gpDynChainVars->fCalmSpeed) * fT + gpDynChainVars->fCalmSpeed;
                fStrengthSize = (1.0f - gpDynChainVars->fCalmSize) * fT + gpDynChainVars->fCalmSize;
            } else {
                if (DYNCHAIN_MAX_WIND_SPEED == gpDynChainVars->nMidWindSpeed) {
                    fT = 1.0f;
                } else {
                    fT = (fWindSpeed - gpDynChainVars->nMidWindSpeed) /
                         (DYNCHAIN_MAX_WIND_SPEED - gpDynChainVars->nMidWindSpeed);
                }
                fStrength = (1.0f - gpDynChainVars->fStormSpeed) * fT + 1.0f;
                fStrengthSpeed = fStrength;
                fStrengthSize = fStrength;
            }
            fPeriod = 60.0f * FRAME_RATE * gpDynChainVars->fSleeveSwayPeriod;
            if (0.0f != fStrengthSpeed) {
                fPeriod = fPeriod * (1.0f / fStrengthSpeed);
            } else {
                fPeriod = 100000000.0f;
            }
            fSwaySize = DEG(gpDynChainVars->fSleeveSwaySize);
            fSwaySize *= fStrengthSize;
            if (0.0f != fPeriod) {
                nPeriod = fPeriod;
                fWave = sinf(2.0f * PI * ((f32)(pChain->nSwayTicks % nPeriod) / fPeriod) +
                             pChain->nIndex / 0.5f);
                fAngle = fSwaySize * fWave;
            } else {
                fAngle = 0.0f;
            }
            Quat_Copy(pModel->pBones[pChain->pLinks->nBone].qLocalRot, pChain->pLinks->qBoneRotation);
            LLMath_Subtract(pModel->pMatrices[pChain->pLinks->nBone][3],
                            pModel->pMatrices[pChain->pLinks->nParent][3], vFromParent);
            if (!(fabsf(vFromParent[0]) < 0.001f) || !(fabsf(vFromParent[1]) < 0.001f) ||
                !(fabsf(vFromParent[2]) < 0.001f)) {
                LLMath_Normalize3(vFromParent, vBentDir);
                if (pChain->nIndex < DYNCHAIN_FIRST_LEFT_SLEEVE) {
                    nUpperArm = SKEL_GetBoneIDIndex(pModel, SKEL_BONE_RBICTWST);
                } else {
                    nUpperArm = SKEL_GetBoneIDIndex(pModel, SKEL_BONE_LBICTWST);
                }
                LLMath_Subtract(pModel->pMatrices[nUpperArm][3],
                                pModel->pMatrices[pChain->pLinks->nParent][3], vUpperArm);
                if (!(fabsf(vUpperArm[0]) < 0.001f) || !(fabsf(vUpperArm[1]) < 0.001f) ||
                    !(fabsf(vUpperArm[2]) < 0.001f)) {
                    LLMath_Normalize3(vUpperArm, vUpperArmDir);
                    LLMath_CrossProduct3W0(vUpperArmDir, vBentDir, vSide);
                    if (!(fabsf(vSide[0]) < 0.001f) || !(fabsf(vSide[1]) < 0.001f) ||
                        !(fabsf(vSide[2]) < 0.001f)) {
                        LLMath_Normalize3(vSide, vSide);
                        LLMath_CrossProduct3W0(vSide, vBentDir, vAxis);
                        if (!(fabsf(vAxis[0]) < 0.001f) || !(fabsf(vAxis[1]) < 0.001f) ||
                            !(fabsf(vAxis[2]) < 0.001f)) {
                            LLMath_Normalize3(vAxis, vAxis);
                            LLMath_Scale3(gpDynChainVars->fSleeveAxisMix, vSide, vSide);
                            LLMath_Add3(vSide, vAxis, vAxis);
                            if (!(fabsf(vAxis[0]) < 0.001f) || !(fabsf(vAxis[1]) < 0.001f) ||
                                !(fabsf(vAxis[2]) < 0.001f)) {
                                LLMath_Normalize3(vAxis, vAxis);
                                LLMath_Scale(fAngle, vAxis, vAxis);
                                Quat_BuildFromVector(vAxis, qTurn);
                                Quat_RotateVector(qTurn, vFromParent, vSwung);
                                LLMath_Add3(vSwung, pModel->pMatrices[pChain->pLinks->nParent][3],
                                            pModel->pMatrices[pChain->pLinks->nBone][3]);
                                SKEL_UpdateSkinningMatrix(pModel, pModel->pMatrices[pChain->pLinks->nBone],
                                                          pChain->pLinks->nBone);
                                for (i = 0; i < pChain->nLinks; i++) {
                                    Quat_Copy(pChain->pLinks[i].qBoneRotation,
                                              pModel->pBones[pChain->pLinks[i].nBone].qLocalRot);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

// How fast a sway runs at a chain's update nFrame, as the wind comes in gusts: 1 is full speed. The
// gusts are four sine waves added up (1, 3, 5 and 7 waves every 600 updates, shifted by fPhase) on a
// base that grows with the wind, held to 0..1. At 0 they take fGustDrop off the speed, at 1 nothing.
static f32 DynChain_CalcSwaySpeed(u32 nFrame, f32 fPhase, f32 fWindSpeed) {
    f32 fPeriod = 600.0f;
    f32 fMaxGust = 1.0f;        // the strongest gust, and the waves' scale
    f32 fAngle;
    f32 fWave;
    f32 fGust;

    fAngle = PI * (2.0f * ((f32)(nFrame % (u32)fPeriod) / fPeriod));
    fWave = sinf(7.0f * fAngle + 6.0f + fPhase) +
            (sinf(5.0f * fAngle + 4.0f + fPhase) +
             (sinf(fAngle + fPhase) + sinf(3.0f * fAngle + 2.0f + fPhase)));
    fGust = fMaxGust * fWave;
    fGust += gpDynChainVars->fCalmGustBase +
             fWindSpeed * (gpDynChainVars->fStormGustBase - gpDynChainVars->fCalmGustBase) /
                 DYNCHAIN_MAX_WIND_SPEED;
    fGust = (fGust < 0.0f) ? 0.0f : ((fGust > fMaxGust) ? fMaxGust : fGust);
    return 1.0f - gpDynChainVars->fGustDrop * (fMaxGust - fGust);
}

// The wind speed the chains sway with, in mph: the wind's, but at least 5. nFixedWindSpeed would
// replace the wind's, but is always -1.
static f32 DynChain_CalcWindSpeed(void) {
    f32 fWindSpeed;

    if (gpDynChainVars->nFixedWindSpeed == -1) {
        fWindSpeed = Wind_GetPhysicsSpeed();
    } else if (gpDynChainVars->nFixedWindSpeed == -1) {
        fWindSpeed = 0.0f;
    } else {
        fWindSpeed = gpDynChainVars->nFixedWindSpeed;
    }
    if (fWindSpeed < 5.0f) {
        fWindSpeed = 5.0f;
    }
    return fWindSpeed;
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

// dest = src2 + src1 (x, y and z; dest's w as it was).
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
