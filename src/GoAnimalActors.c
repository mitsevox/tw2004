// GoAnimalActors.c: the animals on the course (ActAnimal_*), dynamic objects of type 11 (dynobj.h)
// that walk their route and animate their pose.

#include "dynobj.h"
#include "ball.h"
#include "camera.h"

// The six pose changes ActAnimal_Update steps an animal through (AnimalStep).
AnimalStep gAnimalPoseSteps[6] = {
    { 0, 3, 1, 0.5f, 0.0f },
    { 1, 3, 2, 1.0f, 0.0f },
    { 2, 3, 3, 1.0f, 0.5f },
    { 3, 0, 2, 0.5f, 1.0f },
    { 2, 0, 1, 0.0f, 1.0f },
    { 1, 0, 0, 0.0f, 0.5f },
};

static void ActAnimal_SetWorldMatrix(DynObjAnimal* pAnimal, f32 f);
static int  ActAnimal_GetMeshFlags(UObjMesh* pMesh, int i);
static UObjMesh* ActAnimal_GetMeshAlternative(UObjMesh* pMesh, int i);
static UObjMesh* ActAnimal_GetRootMesh(UObjModelRoot* pRoot);
static void ActAnimal_Init(DynObjAnimal* pAnimal, DynObjSetup* pSetup);  // DYNOBJ_MSG_INIT
static void ActAnimal_Update(DynObjAnimal* pAnimal, void* pArg);    // DYNOBJ_MSG_UPDATE: pArg
                                                                    // holds the frame time's bits

// Places the animal on its route at fRoutePosition (0..1 round it): a spline through the four
// points around that place (camera spline code, CamScript_SplineCamerasByPositionAndLook) gives its
// position and heading, dropped onto the ground when bFollowGround is set and raised by
// fHeightOffset. Then the matrix faces the heading, and a spin fSpinSpeed turns the animal
// (fSpinAngle the angle so far, fDt the frame time) until it is near 0 or 180 degrees.
static void ActAnimal_SetWorldMatrix(DynObjAnimal* pAnimal, f32 fDt) {
    f32 aPos[4][4];
    f32 aTan[4][4];
    AnimalNode* apNodes[5];
    f32 vDir[4];
    f32 vGround[4];
    f32 fUnused;
    f32 fA;
    f32 fB;
    f32 fC;
    AnimalRoute* pRoute;
    AnimalNode* pNode;
    TGD_TerrainInfo* pCourse;
    f32 fPos;
    f32 fT;
    f32 fGround;
    int nSkip;
    int i;

    if (pAnimal->pRoute == NULL) {
        return;
    }
    while (pAnimal->fRoutePosition >= 1.0f) {
        pAnimal->fRoutePosition -= 1.0f;
    }
    pRoute = pAnimal->pRoute;
    fPos = pRoute->nNodes * pAnimal->fRoutePosition;
    nSkip = fPos;
    fT = fPos - nSkip;
    nSkip -= 2;
    if (nSkip < 0) {
        nSkip += pRoute->nNodes;
    }
    pNode = &pRoute->aNodes[0];
    for (i = 0; i < nSkip; i++) {
        pNode = &pRoute->aNodes[pNode->nNext];
    }
    apNodes[0] = &pRoute->aNodes[pNode->nNext];
    apNodes[1] = &pAnimal->pRoute->aNodes[apNodes[0]->nNext];
    apNodes[2] = &pAnimal->pRoute->aNodes[apNodes[1]->nNext];
    apNodes[3] = &pAnimal->pRoute->aNodes[apNodes[2]->nNext];
    apNodes[4] = &pAnimal->pRoute->aNodes[apNodes[3]->nNext];

    // the four points and their tangents (half the steps in and out)
    for (i = 0; i < 4; i++) {
        aPos[i][0] = apNodes[i]->vPos[0];
        aPos[i][1] = apNodes[i]->vPos[1];
        aPos[i][2] = apNodes[i]->vPos[2];
        aPos[i][3] = 0.0f;
        if (i == 0) {
            aTan[i][0] = 0.5f * ((apNodes[i]->vPos[0] - pNode->vPos[0]) +
                                 (apNodes[i + 1]->vPos[0] - apNodes[i]->vPos[0]));
            aTan[i][1] = 0.5f * ((apNodes[i]->vPos[1] - pNode->vPos[1]) +
                                 (apNodes[i + 1]->vPos[1] - apNodes[i]->vPos[1]));
            aTan[i][2] = 0.5f * ((apNodes[i]->vPos[2] - pNode->vPos[2]) +
                                 (apNodes[i + 1]->vPos[2] - apNodes[i]->vPos[2]));
            aTan[i][3] = 0.0f;
        } else {
            aTan[i][0] = 0.5f * ((apNodes[i + 1]->vPos[0] - apNodes[i]->vPos[0]) +
                                 (apNodes[i]->vPos[0] - apNodes[i - 1]->vPos[0]));
            aTan[i][1] = 0.5f * ((apNodes[i + 1]->vPos[1] - apNodes[i]->vPos[1]) +
                                 (apNodes[i]->vPos[1] - apNodes[i - 1]->vPos[1]));
            aTan[i][2] = 0.5f * ((apNodes[i + 1]->vPos[2] - apNodes[i]->vPos[2]) +
                                 (apNodes[i]->vPos[2] - apNodes[i - 1]->vPos[2]));
            aTan[i][3] = 0.0f;
        }
        if (aTan[i][0] || aTan[i][1] || aTan[i][2]) {
            LLMath_Normalize3(aTan[i], aTan[i]);
        }
    }
    CamScript_SplineCamerasByPositionAndLook(aPos[0], aPos[1], aPos[2], aPos[3], aTan[0], aTan[1], aTan[2],
                                             aTan[3],
                pAnimal->base.obj.mObjToWorld[3], vDir, &fUnused, 0.0f, 0.0f, fT);
    vDir[3] = 0.0f;
    if (pAnimal->bFollowGround && (pCourse = Ter_GetTGD()) != NULL) {
        vGround[0] = pAnimal->base.obj.mObjToWorld[3][0];
        vGround[1] = 10.0f + pAnimal->base.obj.mObjToWorld[3][1];
        vGround[2] = pAnimal->base.obj.mObjToWorld[3][2];
        vGround[3] = 1.0f;
        fGround = Ter_GetSupportingGroundHeight(pCourse, vGround);
        if (TER_NO_GROUND != fGround) {
            pAnimal->base.obj.mObjToWorld[3][1] = fGround;
        }
    }
    pAnimal->base.obj.mObjToWorld[3][1] = pAnimal->base.obj.mObjToWorld[3][1] + pAnimal->fHeightOffset;

    // face the heading: row 2 along it, row 0 level across it, row 1 up
    if (vDir[0] || vDir[1] || vDir[2]) {
        LLMath_Normalize3(vDir, pAnimal->base.obj.mRotation[2]);
    }
    if (fabsf(pAnimal->base.obj.mRotation[2][1]) < 0.98f) {
        pAnimal->base.obj.mRotation[0][0] = pAnimal->base.obj.mRotation[2][2];
        pAnimal->base.obj.mRotation[0][1] = 0.0f;
        pAnimal->base.obj.mRotation[0][2] = -pAnimal->base.obj.mRotation[2][0];
        pAnimal->base.obj.mRotation[0][3] = 0.0f;
        LLMath_Normalize3(pAnimal->base.obj.mRotation[0], pAnimal->base.obj.mRotation[0]);
    }
    vec4flt_CrossProduct(pAnimal->base.obj.mRotation[2], pAnimal->base.obj.mRotation[0],
                         pAnimal->base.obj.mRotation[1]);

    // the spin: fSpinSpeed slows by a full turn a second each second, down to 72 degrees a second either
    // way, and stops once it is there and the angle fSpinAngle is near 0 or 180 degrees
    if (pAnimal->fSpinSpeed) {
        pAnimal->fSpinAngle = pAnimal->fSpinSpeed * fDt + pAnimal->fSpinAngle;
        if (pAnimal->fSpinSpeed < 0.0f) {
            if (pAnimal->fSpinAngle < 0.0f) {
                pAnimal->fSpinAngle += 6.2831855f;
            }
            pAnimal->fSpinSpeed = 6.2831855f * fDt + pAnimal->fSpinSpeed;
            if (pAnimal->fSpinSpeed > -72.0f / 180.0f * PI) {
                pAnimal->fSpinSpeed = -72.0f / 180.0f * PI;
            }
        } else {
            if (pAnimal->fSpinAngle > 6.2831855f) {
                pAnimal->fSpinAngle = pAnimal->fSpinAngle - 6.2831855f;
            }
            pAnimal->fSpinSpeed = pAnimal->fSpinSpeed - 6.2831855f * fDt;
            if (pAnimal->fSpinSpeed < 72.0f / 180.0f * PI) {
                pAnimal->fSpinSpeed = 72.0f / 180.0f * PI;
            }
        }
        if (72.0f / 180.0f * PI == pAnimal->fSpinSpeed || -72.0f / 180.0f * PI == pAnimal->fSpinSpeed) {
            if (pAnimal->fSpinAngle < PI * 6.0f / 180.0f ||
                (pAnimal->fSpinAngle > PI * 177.0f / 180.0f && pAnimal->fSpinAngle < 183.0f / 180.0f * PI)) {
                pAnimal->fSpinAngle = 0.0f;
                pAnimal->fSpinSpeed = 0.0f;
            }
        }
        mat44flt_ExtractEulerAngles(pAnimal->base.obj.mRotation, &fA, &fB, &fC);
        fA = pAnimal->fSpinAngle;
        if (fA > 6.2831855f) {
            fA = fA - 6.2831855f;
        }
        mat44flt_EulerAngles(fA, fB, fC, pAnimal->base.obj.mRotation);
    }
    Object_UpdateO2WComposed33(&pAnimal->base.obj);
}

// Divides fMaxSpeed and fAcceleration by the length of the animal's route (once round its points).
static void ActAnimal_ScaleSpeedsByRouteLength(DynObjAnimal* pAnimal) {
    f32 vStep[4];
    f32 fLength = 0.0f;
    AnimalNode* pNode;
    int i;
    AnimalNode* pNext;

    if (pAnimal->pRoute != NULL) {
        pNode = &pAnimal->pRoute->aNodes[0];
        for (i = 0; i < pAnimal->pRoute->nNodes; i++) {
            pNext = &pAnimal->pRoute->aNodes[pNode->nNext];
            vStep[0] = pNext->vPos[0] - pNode->vPos[0];
            vStep[1] = pNext->vPos[1] - pNode->vPos[1];
            vStep[2] = pNext->vPos[2] - pNode->vPos[2];
            vStep[3] = 1.0f;
            fLength += (f32)Math_Sqrt(LLMath_LengthSquared3(vStep));
            pNode = pNext;
        }
        pAnimal->fMaxSpeed /= fLength;
        pAnimal->fAcceleration /= fLength;
    }
}

// DYNOBJ_MSG_INIT: sets the animal up from its definition (type 0's setup first), picks its nPoseKind from
// its model's mesh bits and its route from the second stream object, then places it: along the
// route, or at the definition's position raised by fHeightOffset.
static void ActAnimal_Init(DynObjAnimal* pAnimal, DynObjSetup* pSetup) {
    f32 vPos[4];
    DynObjModel* pModel;
    int i;
    DynObjAnimalDef* pDef;
    DynObjModelRef* pRef;
    UObjMesh* pMesh;
    int nBitsA;
    int nBitsB;
    TGD_TerrainInfo* pCourse;
    f32 fGround;
    f32 fY;

    Kernel_InitObjectFromDef(&pAnimal->base, pSetup);
    pDef = (DynObjAnimalDef*)pSetup->pDef;
    pAnimal->fMaxSpeed = pDef->fMaxSpeed;
    pAnimal->fSpeed = 0.0f;
    pAnimal->fAcceleration = 2.0f * pAnimal->fMaxSpeed;
    pAnimal->aMotionSettings[0] = pDef->aMotionSettings[0];
    pAnimal->aMotionSettings[1] = pDef->aMotionSettings[1];
    pAnimal->aMotionSettings[2] = pDef->aMotionSettings[2];
    pAnimal->aMotionSettings[3] = pDef->aMotionSettings[3];
    pAnimal->aMotionSettings[4] = pDef->aMotionSettings[4];
    pAnimal->fNextMoveTime = 0.0f;
    pAnimal->fMoveTimeLeft = 0.0f;
    pAnimal->fRoutePosition = pDef->fRouteStart;
    pAnimal->fHeightOffset = pDef->fHeightOffset;
    pAnimal->nPose = 0;
    pAnimal->nTargetPose = 0;
    pAnimal->fPoseBlend = 0.5f;
    pAnimal->nPoseFrames = 0;
    pAnimal->bMoving = 0;

    pModel = pSetup->pModel;
    if (pModel != NULL) {
        pRef = pModel->aEntries[0].u.pRef;
    } else {
        pRef = NULL;
    }
    if (pRef != NULL) {
        pMesh = ActAnimal_GetRootMesh(pRef->pModel->pRoot);
        pMesh = ActAnimal_GetMeshAlternative(pMesh, 0);
        pMesh = ActAnimal_GetMeshAlternative(pMesh, 0);
        nBitsA = ActAnimal_GetMeshFlags(pMesh, 0);
        nBitsB = ActAnimal_GetMeshFlags(pMesh, 2);
        if (nBitsA & UOBJMESH_F0_ANIMATED) {
            if (nBitsA & UOBJMESH_F0_POSES) {
                pAnimal->nPoseKind = 2;
            } else if (nBitsB & UOBJMESH_F2_POSE_KIND0) {
                pAnimal->nPoseKind = 0;
            } else if (nBitsB & UOBJMESH_F2_POSE_KIND1) {
                pAnimal->nPoseKind = 1;
            } else {
                pAnimal->nPoseKind = 3;
            }
        } else {
            pAnimal->nPoseKind = 4;
        }
    } else {
        pAnimal->nPoseKind = 4;
    }

    pAnimal->bFollowGround = 0;
    if (pModel != NULL && (u32)pModel->nEntries > 1) {  // fake match: EA compares unsigned here
        pAnimal->pRoute = (AnimalRoute*)(pModel->aEntries[1].u.pRef->pData + 12);
        pCourse = Ter_GetTGD();
        for (i = 0; i < pAnimal->pRoute->nNodes; i++) {
            vPos[0] = pAnimal->pRoute->aNodes[i].vPos[0];
            vPos[1] = 10.0f + pAnimal->pRoute->aNodes[i].vPos[1];
            vPos[2] = pAnimal->pRoute->aNodes[i].vPos[2];
            fY = pAnimal->pRoute->aNodes[i].vPos[1];
            vPos[3] = 1.0f;
            if (pCourse != NULL) {
                fGround = Ter_GetSupportingGroundHeight(pCourse, vPos);
                if (fGround != TER_NO_GROUND) {
                    if (fY - fGround < 0.5f && pAnimal->fHeightOffset != -999.0f) {
                        pAnimal->bFollowGround = 1;
                    } else {
                        pAnimal->bFollowGround = 0;
                    }
                    break;
                }
            }
        }
    } else {
        pAnimal->pRoute = NULL;
    }
    if (pAnimal->fHeightOffset == -999.0f) {
        pAnimal->fHeightOffset = 0.0f;
    }
    pAnimal->fSpinSpeed = 0.0f;
    pAnimal->fSpinAngle = 0.0f;
    mat44flt_EulerAngles(pDef->aAngles[1] * (PI / 180.0f), pDef->aAngles[0] * (PI / 180.0f),
                         pDef->aAngles[2] * (PI / 180.0f), pAnimal->base.obj.mRotation);
    LLMath_IdentifyMat(pAnimal->base.obj.mScale);
    Object_UpdateO2WComposed33(&pAnimal->base.obj);
    if (pAnimal->pRoute != NULL) {
        ActAnimal_SetWorldMatrix(pAnimal, 0.0f);
    } else {
        pAnimal->base.obj.mObjToWorld[3][0] = pDef->base.aPos[0];
        pAnimal->base.obj.mObjToWorld[3][1] = pDef->base.aPos[1] + pAnimal->fHeightOffset;
        pAnimal->base.obj.mObjToWorld[3][2] = pDef->base.aPos[2];
    }
    ActAnimal_ScaleSpeedsByRouteLength(pAnimal);
}

// A wave from 0 to 1 and back, fRate times a second, at frame nFrame.
#define ANIMAL_WAVE(nFrame, fRate) \
    (0.5f * sinf(6.2831855f * (fRate) * Ter_GetTimeInCycle((nFrame), 1.0f / (fRate))) + 0.5f)

// DYNOBJ_MSG_UPDATE, the per-frame update: moves the animal along its route, speeds it up or slows it down
// (bMoving: moving), counts down its moving (fMoveTimeLeft) and resting (fNextMoveTime) times, and
// animates its pose (nPose, blended by fPoseBlend) by its kind nPoseKind.
static void ActAnimal_Update(DynObjAnimal* pAnimal, void* pArg) {
    f32 fDt;
    f32 fDiff;
    f32 fMaxA;
    f32 fMinA;
    f32 fMaxB;
    f32 fMinB;
    u32 i;

    fDt = *(f32*)&pArg;  // the frame time's float bits arrive as the message argument
    // at most 30 frames at the NTSC rate
    if (fDt > 30.0f * (1.0f / 59.94f)) {
        fDt = 30.0f * (1.0f / 59.94f);
    }
    if (fDt < 0.0f) {
        fDt = 0.0f;
    }
    if (0.0f == fDt) {
        return;
    }
    if (pAnimal->pRoute != NULL && pAnimal->fSpeed) {
        pAnimal->fRoutePosition = pAnimal->fSpeed * fDt + pAnimal->fRoutePosition;
        ActAnimal_SetWorldMatrix(pAnimal, fDt);
    }
    if (pAnimal->bMoving && pAnimal->fSpeed < pAnimal->fMaxSpeed) {
        pAnimal->fSpeed = pAnimal->fAcceleration * fDt + pAnimal->fSpeed;
        if (pAnimal->fSpeed > pAnimal->fMaxSpeed) {
            pAnimal->fSpeed = pAnimal->fMaxSpeed;
        }
    }
    if (!pAnimal->bMoving && pAnimal->fSpeed > 0.0f) {
        pAnimal->fSpeed = pAnimal->fSpeed - pAnimal->fAcceleration * fDt;
        if (pAnimal->fSpeed < 0.0f) {
            pAnimal->fSpeed = 0.0f;
        }
    }
    pAnimal->fMoveTimeLeft -= fDt;
    if (pAnimal->fMoveTimeLeft <= 0.0f) {
        pAnimal->bMoving = 0;
        switch (pAnimal->nPoseKind) {
        case 2:
            pAnimal->nTargetPose = 0;
            break;
        case 1:
            pAnimal->nTargetPose = 0;
            break;
        case 0:
        case 3:
            break;
        }
    }
    pAnimal->fNextMoveTime -= fDt;
    if (pAnimal->fNextMoveTime <= 0.0f) {
        pAnimal->bMoving = 1;
        pAnimal->fMoveTimeLeft = pAnimal->aMotionSettings[4];
        switch (pAnimal->nPoseKind) {
        case 2:
            pAnimal->nTargetPose = 3;
            break;
        case 1:
            pAnimal->nTargetPose = 3;
            break;
        case 0:
        case 3:
            break;
        }
        pAnimal->fNextMoveTime = pAnimal->aMotionSettings[3] * Misc_RandFuncf(RANDOM_PRESENTATION)
                + pAnimal->aMotionSettings[2];
    }
    pAnimal->nPoseFrames += (u32)(59.94f * fDt);  // the frames that passed

    switch (pAnimal->nPoseKind) {
    case 3:
        pAnimal->fPoseBlend = ANIMAL_WAVE(pAnimal->nPoseFrames, pAnimal->aMotionSettings[0]);
        break;
    case 1:
        if ((pAnimal->nPose == 0 && pAnimal->nTargetPose == 0)
            || (pAnimal->nPose >= 3 && pAnimal->nTargetPose == 3) ||
            pAnimal->nPose > 3) {
            if (pAnimal->nPose >= 3) {
                pAnimal->fPoseBlend = 5.0f * pAnimal->aMotionSettings[1] * fDt + pAnimal->fPoseBlend;
                while (pAnimal->fPoseBlend > 1.0f) {
                    pAnimal->nPose++;
                    if (pAnimal->nPose > 7) {
                        pAnimal->nPose = 3;
                    }
                    pAnimal->fPoseBlend -= 1.0f;
                }
            } else {
                pAnimal->fPoseBlend = ANIMAL_WAVE(pAnimal->nPoseFrames, pAnimal->aMotionSettings[0]);
            }
            break;
        }
        // fall through
    case 2:
        if (pAnimal->nPose == pAnimal->nTargetPose) {
            if (pAnimal->nPose == 0) {
                pAnimal->fPoseBlend = ANIMAL_WAVE(pAnimal->nPoseFrames, pAnimal->aMotionSettings[0]);
            } else {
                pAnimal->fPoseBlend = ANIMAL_WAVE(pAnimal->nPoseFrames, pAnimal->aMotionSettings[1]);
            }
        } else {
            fMaxA = 6.0f * fDt;
            fMinA = -6.0f * fDt;
            fMaxB = 4.0f * fDt;
            fMinB = -4.0f * fDt;
            for (i = 0; i < 6; i++) {
                if (pAnimal->nPose == gAnimalPoseSteps[i].nFrom && pAnimal->nTargetPose
                    == gAnimalPoseSteps[i].nTo) {
                    fDiff = gAnimalPoseSteps[i].fTarget - pAnimal->fPoseBlend;
                    if (pAnimal->nPose == 2 || pAnimal->nPose == 3) {
                        if (fDiff > fMaxA) {
                            fDiff = fMaxA;
                        }
                        if (fDiff < fMinA) {
                            fDiff = fMinA;
                        }
                    } else {
                        if (fDiff > fMaxB) {
                            fDiff = fMaxB;
                        }
                        if (fDiff < fMinB) {
                            fDiff = fMinB;
                        }
                    }
                    pAnimal->fPoseBlend += fDiff;
                    if (fabsf(pAnimal->fPoseBlend - gAnimalPoseSteps[i].fTarget) < 0.01f) {
                        pAnimal->nPose = gAnimalPoseSteps[i].nNext;
                        pAnimal->fPoseBlend = gAnimalPoseSteps[i].fStart;
                        pAnimal->nPoseFrames = 0;
                        return;
                    }
                }
            }
        }
        break;
    case 0:
        pAnimal->fPoseBlend = ANIMAL_WAVE(pAnimal->nPoseFrames, pAnimal->aMotionSettings[0]);
        if (pAnimal->fPoseBlend < 0.5f) {
            pAnimal->fPoseBlend *= 2.0f;
            pAnimal->nPose = 0;
        } else {
            pAnimal->fPoseBlend -= 0.5f;
            pAnimal->fPoseBlend *= 2.0f;
            pAnimal->nPose = 1;
        }
        break;
    }
}

// Type 11's message handler (the animals): its size, ActAnimal_Init, ActAnimal_Update, and
// draws it with its pose (nPose as the model's alternative, fPoseBlend as its blend); the rest as type 0
// (DynObjBase_MessageHandler).
int ActAnimal_MessageHandler(int nMsg, DynObj* pObj, void* pArg, void* pArg2) {
    switch (nMsg) {
    case DYNOBJ_MSG_SIZE:
        return sizeof(DynObjAnimal);
    case DYNOBJ_MSG_INIT:
        ActAnimal_Init((DynObjAnimal*)pObj, pArg);
        return 0;
    case DYNOBJ_MSG_UPDATE:
        ActAnimal_Update((DynObjAnimal*)pObj, pArg);
        return 0;
    case DYNOBJ_MSG_DRAW:
        if (pObj->obj.pModel != NULL) {
            pObj->obj.nMeshChild = ((DynObjAnimal*)pObj)->nPose;
            pObj->obj.fShaderParam = ((DynObjAnimal*)pObj)->fPoseBlend;
            Object_Draw(&pObj->obj);
        }
        return 0;
    default:
        return DynObjBase_MessageHandler(nMsg, pObj, pArg, pArg2);
    }
}

// The same as UObject.c's Object_GetMeshFlags.
static int ActAnimal_GetMeshFlags(UObjMesh* pMesh, int i) {
    return pMesh->pInfo->aFlags[i];
}

// The same as UObject.c's Object_GetMeshChild.
static UObjMesh* ActAnimal_GetMeshAlternative(UObjMesh* pMesh, int i) {
    return pMesh->ppChildren[i];
}

static UObjMesh* ActAnimal_GetRootMesh(UObjModelRoot* pRoot) {
    return pRoot->pMesh;
}
