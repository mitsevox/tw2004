// DynChain.c: the bones that swing on their own as a character moves and the wind blows: a ponytail,
// the chest, the trouser legs and the sleeves. Each is a chain, made from a bone down through its
// children and updated with the model.

#include "engine.h"
#include "character.h"
#include "ball.h"
#include "charstate.h"
#include "unsorted/cull.h"

static f32  DynChain_CalcSwaySpeed(u32 nFrame, f32 fPhase, f32 fWindSpeed);
static f32  DynChain_CalcWindSpeed(void);
static void DynChain_UpdateChest(CharModel* pModel, DynChain* pChain, f32 fDelta);
static void DynChain_UpdateTail(CharModel* pModel, DynChain* pChain, f32 fDelta);
static void DynChain_UpdatePant(CharModel* pModel, DynChain* pChain, f32 fDelta);
static void DynChain_UpdateSleeve(CharModel* pModel, DynChain* pChain, f32 fDelta);
static void DynChain_Vec3Sub(f32* pA, f32* pB, f32* pOut);
static void DynChain_Vec3Add(f32* pA, f32* pB, f32* pOut);
static void DynChain_Vec4Sub(f32* pA, f32* pB, f32* pOut);

// The way each trouser chain faces, by its DynChain.nIndex, in the model's root space.
f32 gDynChainPantDirections[DYNCHAIN_NUM_PANTS][4] = {
    { 0.0f, 0.0f, -1.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { -1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, -1.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { 1.0f, 0.0f, 0.0f, 0.0f },
};

// How each sleeve chain's arm is turned when the chain hangs the most, by its nIndex, in degrees
// about y (DynChain_UpdateSleeve).
f32 gDynChainSleeveAngles[DYNCHAIN_NUM_SLEEVES] = { 0.0f, 260.0f, 130.0f, 0.0f, 260.0f, 130.0f };

DynChainVars_t* gpDynChainVars;

// Makes the chains' settings, with their starting values.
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
    gpDynChainVars->aPantSways[0] = 1;
    gpDynChainVars->aPantSways[1] = 1;
    gpDynChainVars->aPantSways[2] = 1;
    gpDynChainVars->aPantSways[3] = 1;
    gpDynChainVars->aPantSways[4] = 1;
    gpDynChainVars->aPantSways[5] = 1;
    gpDynChainVars->nFixedWindDirection = 0;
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
static void DynChain_InitLink(DynChainLink* pLink, CharModel* pModel, int nBone, s32 nType) {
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
            DynChain_Vec3Sub(vBone, vParent, vDiff);
            pLink->fLength = LLMath_NormalizeReturnLength3(vDiff, vDiff);
        } else {
            pLink->fLength = 0.5f;
        }
        pLink->fLag = 0.0f;
        Quat_Copy(pModel->pPoses[nBone].qRot, pLink->qBoneRotation);
        Quat_Copy(pModel->pPoses[nBone].qRot, pLink->qLastBoneRotation);
        Quat_Copy(pModel->pPoses[nBone].vPos, pLink->vBonePosition);
        Quat_Copy(pModel->pPoses[nBone].vPos, pLink->vLastBonePosition);
        vec4flt_Zero(pLink->vVelocity);
    }
}

// Sets up every link again, from the top bone down.
void DynChain_Reset(DynChain* pChain, CharModel* pModel) {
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

// Makes a chain from bone nBone down: a link for it and each first child below it. NULL without the
// bone. nIndex: which of the model's chains of this type it is.
DynChain* DynChain_Create(CharModel* pModel, int nBone, s32 nType, s32 nIndex) {
    DynChain* pChain;
    int nLinks;
    int nNext;
    int i;
    u8 bFound;

    nNext = nBone;
    if (nBone == 0xFF || nBone == -1) {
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

// Updates a chain by fDelta seconds: sets it up again first if asked, then moves it by its type.
void DynChain_Update(CharModel* pModel, DynChain* pChain, f32 fDelta) {
    if (fDelta && pChain != NULL) {
        if (pChain->bReset) {
            DynChain_Reset(pChain, pModel);
            pChain->bReset = 0;
        }
        if (pChain->nBone == 0xFF || pChain->nBone == -1) {
            return;
        }
        if (pChain->nType == DYNCHAIN_TAIL) {
            DynChain_UpdateTail(pModel, pChain, fDelta);
        }
        if (pChain->nType == DYNCHAIN_CHEST) {
            DynChain_UpdateChest(pModel, pChain, fDelta);
        }
        if (pChain->nType == DYNCHAIN_PANT) {
            DynChain_UpdatePant(pModel, pChain, fDelta);
        }
        if (pChain->nType == DYNCHAIN_SLEEVE) {
            DynChain_UpdateSleeve(pModel, pChain, fDelta);
        }
    }
}

// Moves the chest: its tip belongs fLength from its bone along the bone's z axis. It springs back
// there with a velocity that gravity pulls down, limited to a top speed and slowed by drag; it may
// lag at most 0.4 (times the model's fChestSwing) behind, but never along the bone's y axis. The
// bone then turns to point at it. Not in the front end.
static void DynChain_UpdateChest(CharModel* pModel, DynChain* pChain, f32 fDelta) {
    f32 mScale[4][4];
    f32 mRot[4][4];
    f32 qTurn[4];
    f32 vAxis[4];
    f32 vHang[4];
    f32 vZ[4];
    f32 vUnitY[4];
    f32 vUp[4];
    f32 vX[4];
    f32 vUnitX[4];
    f32 vUnitZ[4];
    f32 vDiff[4];
    f32 vTo[4];
    f32 vWas[4];
    f32 vPos[4];
    f32 vBack[4];
    f32 vDrag[4];
    f32 vMove[4];
    f32 fScale;
    f32 fMaxLag;
    f32 fMaxSpeed;
    f32 fLag;
    f32 fSpeed;
    f32 fDrag;
    f32 fAngle;

    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        return;
    }
    fScale = pModel->fChestSwing;
    if (0.0f == fScale) {
        return;
    }
    fMaxLag = 0.4f * fScale;
    fMaxSpeed = 5.2000003f * fDelta * fScale;
    vUnitY[0] = 0.0f;
    vUnitY[1] = 1.0f;
    vUnitY[2] = 0.0f;
    vUnitX[0] = 1.0f;
    vUnitX[1] = 0.0f;
    vUnitX[2] = 0.0f;
    vUnitZ[0] = 0.0f;
    vUnitZ[1] = 0.0f;
    vUnitZ[2] = 1.0f;
    DynChain_RotateVector(pModel->pMatrices[pChain->nBone], vUnitY, vUp);
    DynChain_RotateVector(pModel->pMatrices[pChain->nBone], vUnitX, vX);
    DynChain_RotateVector(pModel->pMatrices[pChain->nBone], vUnitZ, vZ);
    LLMath_Normalize3(vZ, vZ);
    LLMath_Normalize3(vX, vX);
    LLMath_Normalize3(vUp, vUp);
    vec4flt_Copy3(vZ, vWas);
    vHang[0] = vZ[0] * pChain->pLinks->fLength + pModel->pMatrices[pChain->nBone][3][0];
    vHang[1] = vZ[1] * pChain->pLinks->fLength + pModel->pMatrices[pChain->nBone][3][1];
    vHang[2] = vZ[2] * pChain->pLinks->fLength + pModel->pMatrices[pChain->nBone][3][2];

    // Pulled toward where it hangs, and by gravity.
    DynChain_Vec3Sub(vHang, pChain->pLinks->vPosition, vDiff);
    fLag = Math_Sqrt(LLMath_LengthSquared3(vDiff));
    Vec3_Scale(fDelta, vDiff, vDiff);
    DynChain_Vec3Add(pChain->pLinks->vVelocity, vDiff, pChain->pLinks->vVelocity);
    pChain->pLinks->vVelocity[1] -= 0.018f * fDelta;
    fSpeed = Math_Sqrt(LLMath_LengthSquared3(pChain->pLinks->vVelocity));
    if (fSpeed > fMaxSpeed) {
        fSpeed = fMaxSpeed;
        LLMath_Normalize3(pChain->pLinks->vVelocity, pChain->pLinks->vVelocity);
        Vec3_Scale(fMaxSpeed, pChain->pLinks->vVelocity, pChain->pLinks->vVelocity);
    }
    if (fLag > fMaxLag) {
        // Too far behind: put it back at the limit, moving toward where it hangs.
        LLMath_Normalize3(vDiff, vDiff);
        Vec3_Scale(-fMaxLag, vDiff, vBack);
        DynChain_Vec3Add(vHang, vBack, pChain->pLinks->vPosition);
        DynChain_Vec3Sub(vHang, pChain->pLinks->vPosition, vDiff);
        LLMath_Normalize3(vDiff, vDiff);
        Vec3_Scale(fSpeed, vDiff, pChain->pLinks->vVelocity);
    }
    fDrag = -0.069f * fDelta;
    if (fabs(fDrag) < fabs(fSpeed)) {
        LLMath_Normalize3(pChain->pLinks->vVelocity, vDrag);
        Vec3_Scale(fDrag, vDrag, vDrag);
        DynChain_Vec3Add(pChain->pLinks->vVelocity, vDrag, pChain->pLinks->vVelocity);
        DynChain_Vec3Add(pChain->pLinks->vVelocity, pChain->pLinks->vPosition, pChain->pLinks->vPosition);
    }

    // Drop the part of its offset along the matrix's y axis.
    DynChain_Vec3Sub(vHang, pChain->pLinks->vPosition, vDiff);
    Vec3_Scale(LLMath_DotProduct3(vDiff, vUp), vUp, vMove);
    DynChain_Vec3Add(vMove, pChain->pLinks->vPosition, pChain->pLinks->vPosition);
    DynChain_Vec3Sub(pChain->pLinks->vPosition, pModel->pMatrices[pChain->nBone][3], vTo);
    LLMath_Normalize3(vTo, vTo);
    pChain->pLinks->fLag = fLag;

    // Turn the bone from its z axis to the link.
    if ((vWas[0] - vTo[0]) * (vWas[0] - vTo[0]) + (vWas[1] - vTo[1]) * (vWas[1] - vTo[1]) +
            (vWas[2] - vTo[2]) * (vWas[2] - vTo[2]) >
        0.00001f) {
        LLMath_Normalize3(vTo, vTo);
        LLMath_Normalize3(vWas, vWas);
        vec4flt_CrossProduct(vTo, vWas, vAxis);
        fAngle = acosf(LLMath_DotProduct3(vTo, vWas));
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
        LLMath_CopyVec(pModel->pMatrices[pChain->nBone][3], vPos);
        LLMath_mat44fltMultiplyList33(mRot, mScale, pModel->pMatrices[pChain->nBone], 3);
        LLMath_CopyVec(vPos, pModel->pMatrices[pChain->nBone][3]);
        SKEL_UpdateSkinningMatrix(pModel, pModel->pMatrices[pChain->nBone], pChain->nBone);
    }
    vec4flt_Copy3(pChain->pLinks->vPosition, pChain->pLinks->vLastPosition);
}

// Moves a ponytail: each link below the top one trails behind, staying nearer to where it was the
// less the model's fPonytailStiffness and the further down the chain it is, kept from passing 0.025
// along the top bone's z axis and held at fLength from its parent. Each bone then turns by how its
// direction to the next one moved in this update (from vToNext, taken before the links move).
static void DynChain_UpdateTail(CharModel* pModel, DynChain* pChain, f32 fDelta) {
    f32 mScale[4][4];
    f32 mRot[4][4];
    f32 vBone[4];
    f32 vWas[4];
    f32 vAxis[4];
    f32 vPos[4];
    f32 qTurn[4];
    f32 vParent[4];
    f32 vDiff[4];
    f32 vUnitZ[4];
    f32 vZ[4];
    f32 vTop[4];
    f32 vOff[4];
    f32 vPoint[4];
    f32 vSave[4];
    f32 fDrag;
    f32 fLoose;
    f32 fPull;
    f32 fStiff;
    f32 fDown;
    f32 fDist;
    f32 fFall;
    f32 fStep;
    f32 fDot;
    f32 fAngle;
    int i;

    fStiff = pModel->fPonytailStiffness;
    vUnitZ[0] = 0.0f;
    vUnitZ[1] = 0.0f;
    vUnitZ[2] = 1.0f;
    DynChain_RotateVector(pModel->pMatrices[pChain->nBone], vUnitZ, vZ);
    LLMath_Normalize3(vZ, vZ);
    vec4flt_Copy3(pModel->pMatrices[pChain->nBone][3], vTop);
    Vec3_Scale(0.025f, vZ, vOff);
    DynChain_Vec3Add(vTop, vOff, vTop);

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
    fDrag = 0.5f * fDelta;
    fLoose = 1.0f - fStiff;
    fPull = 30.0f * fStiff * fDelta;
    for (i = 1; i < pChain->nLinks; i++) {
        fDown = (f32)i / (f32)(pChain->nLinks + 1);
        Quat_Copy(pModel->pPoses[pChain->nBone + i].vPos, vPos);
        pChain->pLinks[i].vBonePosition[3] = 1.0f;
        vPos[3] = 1.0f;
        vDiff[0] = vPos[0] - pChain->pLinks[i].vBonePosition[0];
        vDiff[1] = vPos[1] - pChain->pLinks[i].vBonePosition[1];
        vDiff[2] = vPos[2] - pChain->pLinks[i].vBonePosition[2];
        vDiff[3] = 0.0f;
        fDist = LLMath_NormalizeReturnLength(vDiff, vDiff);
        if (fDist < 0.4f) {
            // Close to where it was: stay back, the more so the further down the chain.
            fFall = 1.0f - fDown;
            fStep = fFall * fDrag;
            fStep *= fLoose;
            fStep = fDist / 0.4f * (fFall * fPull) + fStep;
            if (fStep > fDist) {
                fStep = fDist;
            }
            vPos[0] = vDiff[0] * fStep + pChain->pLinks[i].vBonePosition[0];
            vPos[1] = vDiff[1] * fStep + pChain->pLinks[i].vBonePosition[1];
            vPos[2] = vDiff[2] * fStep + pChain->pLinks[i].vBonePosition[2];
        }
        vPoint[0] = vPos[0];
        vPoint[1] = vPos[1];
        vPoint[2] = vPos[2];
        DynChain_Vec3Sub(vTop, vPoint, vOff);
        fDot = LLMath_DotProduct3(vOff, vZ);
        if (fDot < 0.0f) {
            vPos[0] += vZ[0] * fDot;
            vPos[1] += vZ[1] * fDot;
            vPos[2] += vZ[2] * fDot;
        }
        Quat_Copy(pModel->pPoses[pChain->pLinks[i].nParent].vPos, vParent);
        vDiff[0] = vPos[0] - vParent[0];
        vDiff[1] = vPos[1] - vParent[1];
        vDiff[2] = vPos[2] - vParent[2];
        if (0.0f != vDiff[0] && 0.0f != vDiff[1] && 0.0f != vDiff[2]) {
            LLMath_Normalize3(vDiff, vDiff);
        }
        vPos[0] = vDiff[0] * pChain->pLinks[i].fLength + vParent[0];
        vPos[1] = vDiff[1] * pChain->pLinks[i].fLength + vParent[1];
        vPos[2] = vDiff[2] * pChain->pLinks[i].fLength + vParent[2];
        Quat_Copy(vPos, pChain->pLinks[i].vBonePosition);
        Quat_Copy(vPos, pModel->pPoses[pChain->nBone + i].vPos);
        Vec4_CopyPoint(vPos, pModel->pMatrices[pChain->nBone + i][3]);
        SKEL_UpdateSkinningMatrix(pModel, pModel->pMatrices[pChain->nBone + i], pChain->nBone + i);
    }

    // Turn each bone toward the next one, and rebuild its matrix.
    for (i = 0; i < pChain->nLinks; i++) {
        if (i + 1 < pChain->nLinks) {
            vBone[0] =
                pModel->pPoses[pChain->nBone + i + 1].vPos[0] - pModel->pPoses[pChain->nBone + i].vPos[0];
            vBone[1] =
                pModel->pPoses[pChain->nBone + i + 1].vPos[1] - pModel->pPoses[pChain->nBone + i].vPos[1];
            vBone[2] =
                pModel->pPoses[pChain->nBone + i + 1].vPos[2] - pModel->pPoses[pChain->nBone + i].vPos[2];
            vBone[3] = 0.0f;
            vec4flt_Copy3(pChain->pLinks[i].vToNext, vWas);
            if (0.0f != vBone[0] || 0.0f != vBone[1] || 0.0f != vBone[2]) {
                LLMath_Normalize3(vBone, vBone);
            }
            if (0.0f != vWas[0] || 0.0f != vWas[1] || 0.0f != vWas[2]) {
                LLMath_Normalize3(vWas, vWas);
            }
            if ((f32)Math_Sqrt((vWas[0] - vBone[0]) * (vWas[0] - vBone[0]) +
                                 (vWas[1] - vBone[1]) * (vWas[1] - vBone[1]) +
                                 (vWas[2] - vBone[2]) * (vWas[2] - vBone[2])) > 0.001f) {
                vec4flt_CrossProduct(vWas, vBone, vAxis);
                fAngle = acosf(LLMath_DotProduct3(vBone, vWas));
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
            LLMath_CopyVec(pModel->pMatrices[pChain->nBone + i][3], vSave);
            LLMath_mat44fltMultiplyList33(mRot, mScale, pModel->pMatrices[pChain->nBone + i], 3);
            LLMath_CopyVec(vSave, pModel->pMatrices[pChain->nBone + i][3]);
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
            LLMath_CopyVec(pModel->pMatrices[pChain->nBone + i][3], vSave);
            LLMath_mat44fltMultiplyList33(mRot, mScale, pModel->pMatrices[pChain->nBone + i], 3);
            LLMath_CopyVec(vSave, pModel->pMatrices[pChain->nBone + i][3]);
            SKEL_UpdateSkinningMatrix(pModel, pModel->pMatrices[pChain->nBone + i], pChain->nBone + i);
        }
        Quat_Copy(pChain->pLinks[i].qBoneRotation, pChain->pLinks[i].qLastBoneRotation);
        Quat_Copy(pChain->pLinks[i].vBonePosition, pChain->pLinks[i].vLastBonePosition);
    }
}

// Sways a trouser leg in the wind: each link turns about two axes by sine waves (the two
// DynChainSways), bigger the more the chain faces the way the wind blows (by the model's
// fPantWindEffect), and bigger and faster the stronger the wind is. The bones are posed with the sway
// and then set back to their rest rotations. Not in the front end.
static void DynChain_UpdatePant(CharModel* pModel, DynChain* pChain, f32 fDelta) {
    f32 vAxis1[4];
    f32 vAxis2[4];
    f32 vDir[4];
    f32 vWind[4];
    f32 vFace[4];
    f32 qTurn[4];
    f32 qOut[4];
    u32 aBoneBits[4];
    f32 fPeriod;
    f32 fPhase;
    f32 fSway;
    f32 fFacing;
    f32 fSpeedA;
    f32 fSizeA;
    f32 fSpeedB;
    f32 fSizeB;
    f32 fWindSpeed;
    f32 fFaceAmt;
    f32 fT;
    f32 fSize;
    f32 fAngle;
    s32 nTicks;
    u32 nPeriod;
    int i;

    fFaceAmt = pModel->fPantWindEffect;
    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        return;
    }
    BitArray_ClearArray(aBoneBits, SKEL_MAX_BONES);
    fWindSpeed = DynChain_CalcWindSpeed();
    nTicks = 60.0f * (FRAME_RATE * fDelta);
    if (pChain->nIndex < 3) {
        fPhase = 0.72f / 180.0f * PI * pChain->nIndex;
    } else {
        fPhase = 0.72f / 180.0f * PI * (pChain->nIndex - 3) + PI / 4.0f;
    }
    fSway = DynChain_CalcSwaySpeed(pChain->nFrame, fPhase, fWindSpeed);
    pChain->nFrame++;
    nTicks = nTicks * fSway;
    pChain->nSwayTicks += nTicks;

    // The way the wind blows.
    if (gpDynChainVars->nFixedWindDirection == 0) {
        Wind_GetDirection(vWind);
    } else {
        // A fixed direction in the model's root space (1 and 5 are the same).
        if (gpDynChainVars->nFixedWindDirection == 2) {
            vDir[0] = 1.0f;
            vDir[1] = 0.0f;
            vDir[2] = 0.0f;
            vDir[3] = 0.0f;
        } else if (gpDynChainVars->nFixedWindDirection == 3) {
            vDir[0] = 0.0f;
            vDir[1] = 0.0f;
            vDir[2] = 1.0f;
            vDir[3] = 0.0f;
        } else if (gpDynChainVars->nFixedWindDirection == 4) {
            vDir[0] = -1.0f;
            vDir[1] = 0.0f;
            vDir[2] = 0.0f;
            vDir[3] = 0.0f;
        } else {
            vDir[0] = 0.0f;
            vDir[1] = 0.0f;
            vDir[2] = -1.0f;
            vDir[3] = 0.0f;
        }
        LLMath_mat44fltMultiply(pModel->pMatrices[0], (Vec4*)vDir, (Vec4*)vWind);
    }
    LLMath_mat44fltMultiply(pModel->pMatrices[0], (Vec4*)gDynChainPantDirections[pChain->nIndex],
                            (Vec4*)vFace);
    vFace[1] = 0.0f;
    vWind[1] = 0.0f;
    fFacing = LLMath_DotProduct3(vFace, vWind);
    fFacing = (1.0f + fFacing) / 2.0f;
    fFacing *= fFaceAmt;
    fSpeedA = (1.0f - gpDynChainVars->fUpwindSpeed) * fFacing + gpDynChainVars->fUpwindSpeed;
    fSizeA = (1.0f - gpDynChainVars->fUpwindSize) * fFacing + gpDynChainVars->fUpwindSize;
    if (fWindSpeed < gpDynChainVars->nMidWindSpeed) {
        fT = fWindSpeed / gpDynChainVars->nMidWindSpeed;
        fSpeedB = (1.0f - gpDynChainVars->fCalmSpeed) * fT + gpDynChainVars->fCalmSpeed;
        fSizeB = (1.0f - gpDynChainVars->fCalmSize) * fT + gpDynChainVars->fCalmSize;
    } else {
        if (DYNCHAIN_MAX_WIND_SPEED == gpDynChainVars->nMidWindSpeed) {
            fT = 1.0f;
        } else {
            fT = (fWindSpeed - gpDynChainVars->nMidWindSpeed) /
                 (DYNCHAIN_MAX_WIND_SPEED - gpDynChainVars->nMidWindSpeed);
        }
        fSpeedB = (gpDynChainVars->fStormSpeed - 1.0f) * fT + 1.0f;
        fSizeB = (gpDynChainVars->fStormSize - 1.0f) * fT + 1.0f;
    }

    // The first sway, keeping each bone's rest rotation.
    for (i = 0; i < pChain->nLinks; i++) {
        if (pChain->nIndex == 2 || pChain->nIndex == 5) {
            vAxis1[0] = 0.0f;
            vAxis1[1] = 0.0f;
            vAxis1[2] = 1.0f;
            vAxis1[3] = 0.0f;
        } else {
            vAxis1[0] = 1.0f;
            vAxis1[1] = 0.0f;
            vAxis1[2] = 0.0f;
            vAxis1[3] = 0.0f;
        }
        fPeriod = 60.0f * FRAME_RATE * gpDynChainVars->aPantAxisSways[0].aPeriods[i];
        if (0.0f != fSpeedA) {
            fPeriod = fPeriod * (1.0f / fSpeedA);
        } else {
            fPeriod = 100000000.0f;
        }
        if (0.0f != fSpeedB) {
            fPeriod = fPeriod * (1.0f / fSpeedB);
        } else {
            fPeriod = 100000000.0f;
        }
        fSize = DEG(gpDynChainVars->aPantAxisSways[0].aSizes[i]);
        fSize *= fSizeA;
        fSize *= fSizeB;
        if (0.0f != fPeriod) {
            nPeriod = fPeriod;
            fT = (f32)(pChain->nSwayTicks % nPeriod) / fPeriod;
            fAngle = fSize * sinf(2.0f * PI * fT +
                                  PI * (2.0f * gpDynChainVars->aPantAxisSways[0].aPhases[i]));
            fAngle += PI * gpDynChainVars->aPantAxisSways[0].aOffsets[i] / 180.0f;
        } else {
            fAngle = 0.0f;
        }
        LLMath_Scale(fAngle, vAxis1, vAxis1);
        Quat_BuildFromVector(vAxis1, qTurn);
        Quat_Copy(pModel->pBones[pChain->pLinks[i].nBone].qLocalRot, pChain->pLinks[i].qBoneRotation);
        if (gpDynChainVars->aPantSways[pChain->nIndex] != 0) {
            Quat_Multiply(pModel->pBones[pChain->pLinks[i].nBone].qLocalRot, qTurn, qOut);
            Quat_Copy(qOut, pModel->pBones[pChain->pLinks[i].nBone].qLocalRot);
            BitArray_SetBit(aBoneBits, pChain->pLinks[i].nBone);
        }
    }

    // The second sway, about the other axis.
    for (i = 0; i < pChain->nLinks; i++) {
        if (pChain->nIndex == 2 || pChain->nIndex == 5) {
            vAxis2[0] = 1.0f;
            vAxis2[1] = 0.0f;
            vAxis2[2] = 0.0f;
            vAxis2[3] = 0.0f;
        } else {
            vAxis2[0] = 0.0f;
            vAxis2[1] = 0.0f;
            vAxis2[2] = 1.0f;
            vAxis2[3] = 0.0f;
        }
        fPeriod = 60.0f * FRAME_RATE * gpDynChainVars->aPantAxisSways[1].aPeriods[i];
        if (0.0f != fSpeedA) {
            fPeriod = fPeriod * (1.0f / fSpeedA);
        } else {
            fPeriod = 100000000.0f;
        }
        if (0.0f != fSpeedB) {
            fPeriod = fPeriod * (1.0f / fSpeedB);
        } else {
            fPeriod = 100000000.0f;
        }
        fSize = DEG(gpDynChainVars->aPantAxisSways[1].aSizes[i]);
        fSize *= fSizeA;
        fSize *= fSizeB;
        if (0.0f != fPeriod) {
            nPeriod = fPeriod;
            fT = (f32)(pChain->nSwayTicks % nPeriod) / fPeriod;
            fAngle = fSize * sinf(2.0f * PI * fT +
                                  PI * (2.0f * gpDynChainVars->aPantAxisSways[1].aPhases[i]));
            fAngle += PI * gpDynChainVars->aPantAxisSways[1].aOffsets[i] / 180.0f;
        } else {
            fAngle = 0.0f;
        }
        LLMath_Scale(fAngle, vAxis2, vAxis2);
        Quat_BuildFromVector(vAxis2, qTurn);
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

// Hangs and sways a sleeve, a chain of one link: it bends down toward the ground the more its arm is
// turned the way gDynChainSleeveAngles gives and the more level it is (fSleeveMaxBend at most, times
// the model's fSleeveBend), then sways by a sine wave about an axis across it and its upper arm
// (the right one's for chains 0-2, the left one's for 3-5). Not in the front end.
static void DynChain_UpdateSleeve(CharModel* pModel, DynChain* pChain, f32 fDelta) {
    f32 qTurn[4];
    f32 vBoneN[4];
    f32 vBone[4];
    f32 vDown[4];
    f32 vNew[4];
    f32 vSide[4];
    f32 vAxis[4];
    f32 vAxisN[4];
    f32 vTurn[4];
    f32 vRef[4];
    f32 vRefN[4];
    f32 vDir[4];
    f32 vDirN[4];
    f32 vSwung[4];
    f32 fX;
    f32 fY;
    f32 fZ;
    f32 fWindSpeed;
    f32 fSway;
    f32 fLevel;
    f32 fBend;
    f32 fOff;
    f32 fT;
    f32 fSpeed;
    f32 fSize;
    f32 fPeriod;
    f32 fAngle;
    f32 fScale;
    s32 nTicks;
    f32 fAmp;
    f32 fWave;
    u32 nPeriod;
    int nRef;
    int i;

    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        return;
    }
    fWindSpeed = DynChain_CalcWindSpeed();
    nTicks = 60.0f * (FRAME_RATE * fDelta);
    fBend = pModel->fSleeveBend;
    fSway = DynChain_CalcSwaySpeed(pChain->nFrame, PI * pChain->nIndex / 8.0f, fWindSpeed);
    pChain->nFrame++;
    nTicks = nTicks * fSway;
    pChain->nSwayTicks += nTicks;
    DynChain_Vec4Sub(pModel->pMatrices[pChain->pLinks->nBone][3],
                     pModel->pMatrices[pChain->pLinks->nParent][3],
                vBone);
    if (0.0f != vBone[0] || 0.0f != vBone[1] || 0.0f != vBone[2]) {
        // Bend down, by how level the link is and how near its arm's turn is to
        // gDynChainSleeveAngles.
        LLMath_Normalize3(vBone, vBoneN);
        fLevel = 1.0f - fabsf(vBoneN[1]);
        Quat_ExtractEulerAngles(pModel->pPoses[pChain->pLinks->nParent].qRot, &fX, &fY, &fZ);
        fOff = fabsf(180.0f / PI * fY - gDynChainSleeveAngles[pChain->nIndex]);
        if (fOff > 360.0f) {
            fOff = (s32)fOff % 360;
        }
        if (fOff > gpDynChainVars->fSleeveBendRange || 0.0f == gpDynChainVars->fSleeveBendRange) {
            fLevel = 0.0f;
        } else {
            fLevel *= 1.0f - fOff / gpDynChainVars->fSleeveBendRange;
        }
        fLevel *= fBend;
        LLMath_CopyVec(vBone, vDown);
        vDown[1] = vDown[1] - 1.0f;
        vec4flt_CrossProduct(vBone, vDown, vAxis);
        if (0.0f != vAxis[0] || 0.0f != vAxis[1] || 0.0f != vAxis[2]) {
            LLMath_Normalize3(vAxis, vAxisN);
            LLMath_Scale(DEG(gpDynChainVars->fSleeveMaxBend) * fLevel, vAxisN, vTurn);
            Quat_BuildFromVector(vTurn, qTurn);
            Quat_RotateVector(qTurn, vBone, vNew);
            DynChain_Vec3Add(vNew, pModel->pMatrices[pChain->pLinks->nParent][3],
                        pModel->pMatrices[pChain->pLinks->nBone][3]);

            // The sway, faster and bigger in a stronger wind.
            if (fWindSpeed < gpDynChainVars->nMidWindSpeed) {
                fT = fWindSpeed / gpDynChainVars->nMidWindSpeed;
                fSpeed = (1.0f - gpDynChainVars->fCalmSpeed) * fT + gpDynChainVars->fCalmSpeed;
                fSize = (1.0f - gpDynChainVars->fCalmSize) * fT + gpDynChainVars->fCalmSize;
            } else {
                if (DYNCHAIN_MAX_WIND_SPEED == gpDynChainVars->nMidWindSpeed) {
                    fT = 1.0f;
                } else {
                    fT = (fWindSpeed - gpDynChainVars->nMidWindSpeed) /
                         (DYNCHAIN_MAX_WIND_SPEED - gpDynChainVars->nMidWindSpeed);
                }
                // The storm speed for both, where a trouser leg has fStormSize for its size.
                fScale = (1.0f - gpDynChainVars->fStormSpeed) * fT + 1.0f;
                fSpeed = fScale;
                fSize = fScale;
            }
            fPeriod = 60.0f * FRAME_RATE * gpDynChainVars->fSleeveSwayPeriod;
            if (0.0f != fSpeed) {
                fPeriod = fPeriod * (1.0f / fSpeed);
            } else {
                fPeriod = 100000000.0f;
            }
            fAmp = DEG(gpDynChainVars->fSleeveSwaySize);
            fAmp *= fSize;
            if (0.0f != fPeriod) {
                nPeriod = fPeriod;
                fWave = sinf(2.0f * PI * ((f32)(pChain->nSwayTicks % nPeriod) / fPeriod) +
                                    pChain->nIndex / 0.5f);
                fAngle = fAmp * fWave;
            } else {
                fAngle = 0.0f;
            }
            Quat_Copy(pModel->pBones[pChain->pLinks->nBone].qLocalRot, pChain->pLinks->qBoneRotation);
            DynChain_Vec4Sub(pModel->pMatrices[pChain->pLinks->nBone][3],
                        pModel->pMatrices[pChain->pLinks->nParent][3], vDir);
            if (!(fabsf(vDir[0]) < 0.001f) || !(fabsf(vDir[1]) < 0.001f) || !(fabsf(vDir[2]) < 0.001f)) {
                LLMath_Normalize3(vDir, vDirN);
                if (pChain->nIndex < 3) {
                    nRef = CharModel_GetBoneIndex(pModel, SKEL_BONE_RBICTWST);
                } else {
                    nRef = CharModel_GetBoneIndex(pModel, SKEL_BONE_LBICTWST);
                }
                DynChain_Vec4Sub(pModel->pMatrices[nRef][3], pModel->pMatrices[pChain->pLinks->nParent][3],
                                 vRef);
                if (!(fabsf(vRef[0]) < 0.001f) || !(fabsf(vRef[1]) < 0.001f) || !(fabsf(vRef[2]) < 0.001f)) {
                    LLMath_Normalize3(vRef, vRefN);
                    vec4flt_CrossProduct(vRefN, vDirN, vSide);
                    if (!(fabsf(vSide[0]) < 0.001f) || !(fabsf(vSide[1]) < 0.001f) ||
                        !(fabsf(vSide[2]) < 0.001f)) {
                        LLMath_Normalize3(vSide, vSide);
                        vec4flt_CrossProduct(vSide, vDirN, vAxis);
                        if (!(fabsf(vAxis[0]) < 0.001f) || !(fabsf(vAxis[1]) < 0.001f) ||
                            !(fabsf(vAxis[2]) < 0.001f)) {
                            LLMath_Normalize3(vAxis, vAxis);
                            Vec3_Scale(gpDynChainVars->fSleeveAxisMix, vSide, vSide);
                            DynChain_Vec3Add(vSide, vAxis, vAxis);
                            if (!(fabsf(vAxis[0]) < 0.001f) || !(fabsf(vAxis[1]) < 0.001f) ||
                                !(fabsf(vAxis[2]) < 0.001f)) {
                                LLMath_Normalize3(vAxis, vAxis);
                                LLMath_Scale(fAngle, vAxis, vAxis);
                                Quat_BuildFromVector(vAxis, qTurn);
                                Quat_RotateVector(qTurn, vDir, vSwung);
                                DynChain_Vec3Add(vSwung, pModel->pMatrices[pChain->pLinks->nParent][3],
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

// How fast the sway runs at frame nFrame, as the wind comes in gusts (its callers scale their frame
// step by it; 1: full speed): four sine waves with a 600-frame period (1, 3, 5 and 7 times the base
// frequency), offset by fPhase, on a base that grows with the wind, limited to 0..1; fGustDrop is how
// much they can slow it.
static f32 DynChain_CalcSwaySpeed(u32 nFrame, f32 fPhase, f32 fWindSpeed) {
    f32 fPeriod = 600.0f;
    f32 fOne = 1.0f;            // the wave's scale and the most sway
    f32 fAngle;
    f32 fWave;
    f32 fSway;

    fAngle = PI * (2.0f * ((f32)(nFrame % (u32)fPeriod) / fPeriod));
    fWave = sinf(7.0f * fAngle + 6.0f + fPhase) +
            (sinf(5.0f * fAngle + 4.0f + fPhase) +
             (sinf(fAngle + fPhase) + sinf(3.0f * fAngle + 2.0f + fPhase)));
    fSway = fOne * fWave;
    fSway += gpDynChainVars->fCalmGustBase +
             fWindSpeed * (gpDynChainVars->fStormGustBase - gpDynChainVars->fCalmGustBase) /
                 DYNCHAIN_MAX_WIND_SPEED;
    fSway = (fSway < 0.0f) ? 0.0f : ((fSway > fOne) ? fOne : fSway);
    return 1.0f - gpDynChainVars->fGustDrop * (fOne - fSway);
}

// The wind speed the chains sway with: the wind's, or the settings' fixed one; at least 5.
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

// Three floats: pOut gets pA minus pB.
static asm void DynChain_Vec3Sub(register f32* pA, register f32* pB, register f32* pOut) {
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

// Three floats: pOut gets pB plus pA.
static asm void DynChain_Vec3Add(register f32* pA, register f32* pB, register f32* pOut) {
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

// Four floats: pOut gets pA minus pB.
static asm void DynChain_Vec4Sub(register f32* pA, register f32* pB, register f32* pOut) {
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
