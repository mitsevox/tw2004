// GoAnimalActors.c: the animals on the course, dynamic objects (DYNOBJ_TYPE_ANIMAL, dynobj.h) that move
// along a route in bursts, animate their pose and spin when a ball hits them.

#include "dynobj.h"
#include "ball.h"
#include "camera.h"

// The slowest an animal spins after a hit, in radians a second.
#define ANIMAL_MIN_SPIN_SPEED (72.0f / 180.0f * PI)

// The pose changes from standing to moving and back, by way of poses 1 and 2.
static Ter_AnimationTransitionDesc gAnimalPoseSteps[6] = {
    { ANIMAL_POSE_STANDING, ANIMAL_POSE_MOVING, 1, 0.5f, 0.0f },
    { 1, ANIMAL_POSE_MOVING, 2, 1.0f, 0.0f },
    { 2, ANIMAL_POSE_MOVING, ANIMAL_POSE_MOVING, 1.0f, 0.5f },
    { ANIMAL_POSE_MOVING, ANIMAL_POSE_STANDING, 2, 0.5f, 1.0f },
    { 2, ANIMAL_POSE_STANDING, 1, 0.0f, 1.0f },
    { 1, ANIMAL_POSE_STANDING, ANIMAL_POSE_STANDING, 0.0f, 0.5f },
};

static int  ActAnimal_GetMeshFlags(UObjMesh* pMesh, int i);
static UObjMesh* ActAnimal_GetMeshChild(UObjMesh* pMesh, int i);
static UObjMesh* ActAnimal_GetRootMesh(UObjModelRoot* pRoot);

// Places the animal on its route at fRoutePosition: a spline through the four nodes around that place
// (CamScript_SplineCamerasByPositionAndLook) gives its position and heading. With bFollowGround it is put
// on the ground there; fHeightOffset raises it. fTime, the frame time, moves on the spin of an animal a
// ball hit: while it lasts, the animal faces its spin angle instead of its heading.
static void ActAnimal_SetWorldMatrix(DynObjAnimal* pAnimal, f32 fTime) {
    f32 aPositions[4][4];
    f32 aTangents[4][4];
    TNode* apNodes[5];
    f32 vDir[4];
    f32 vGround[4];
    f32 fFovUnused;
    f32 fYaw;
    f32 fPitch;
    f32 fRoll;
    TNetwork* pRoute;
    TNode* pNode;
    TGD_TerrainInfo* pCourse;
    f32 fNodePosition;
    f32 fShare;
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
    fNodePosition = pRoute->nNumNodes * pAnimal->fRoutePosition;
    nSkip = fNodePosition;
    fShare = fNodePosition - nSkip;
    nSkip -= 2;
    if (nSkip < 0) {
        nSkip += pRoute->nNumNodes;
    }
    pNode = &pRoute->aNodes[0];
    for (i = 0; i < nSkip; i++) {
        pNode = &pRoute->aNodes[pNode->aLinks[0]];
    }
    apNodes[0] = &pRoute->aNodes[pNode->aLinks[0]];
    apNodes[1] = &pAnimal->pRoute->aNodes[apNodes[0]->aLinks[0]];
    apNodes[2] = &pAnimal->pRoute->aNodes[apNodes[1]->aLinks[0]];
    apNodes[3] = &pAnimal->pRoute->aNodes[apNodes[2]->aLinks[0]];
    apNodes[4] = &pAnimal->pRoute->aNodes[apNodes[3]->aLinks[0]];

    // the four nodes and the route's direction at each: the mean of the steps in and out, made length 1
    for (i = 0; i < 4; i++) {
        aPositions[i][0] = apNodes[i]->vPos[0];
        aPositions[i][1] = apNodes[i]->vPos[1];
        aPositions[i][2] = apNodes[i]->vPos[2];
        aPositions[i][3] = 0.0f;
        if (i == 0) {
            aTangents[i][0] = 0.5f * ((apNodes[i]->vPos[0] - pNode->vPos[0]) +
                                      (apNodes[i + 1]->vPos[0] - apNodes[i]->vPos[0]));
            aTangents[i][1] = 0.5f * ((apNodes[i]->vPos[1] - pNode->vPos[1]) +
                                      (apNodes[i + 1]->vPos[1] - apNodes[i]->vPos[1]));
            aTangents[i][2] = 0.5f * ((apNodes[i]->vPos[2] - pNode->vPos[2]) +
                                      (apNodes[i + 1]->vPos[2] - apNodes[i]->vPos[2]));
            aTangents[i][3] = 0.0f;
        } else {
            aTangents[i][0] = 0.5f * ((apNodes[i + 1]->vPos[0] - apNodes[i]->vPos[0]) +
                                      (apNodes[i]->vPos[0] - apNodes[i - 1]->vPos[0]));
            aTangents[i][1] = 0.5f * ((apNodes[i + 1]->vPos[1] - apNodes[i]->vPos[1]) +
                                      (apNodes[i]->vPos[1] - apNodes[i - 1]->vPos[1]));
            aTangents[i][2] = 0.5f * ((apNodes[i + 1]->vPos[2] - apNodes[i]->vPos[2]) +
                                      (apNodes[i]->vPos[2] - apNodes[i - 1]->vPos[2]));
            aTangents[i][3] = 0.0f;
        }
        if (aTangents[i][0] || aTangents[i][1] || aTangents[i][2]) {
            LLMath_Normalize3(aTangents[i], aTangents[i]);
        }
    }
    CamScript_SplineCamerasByPositionAndLook(aPositions[0], aPositions[1], aPositions[2], aPositions[3],
                                             aTangents[0], aTangents[1], aTangents[2], aTangents[3],
                                             pAnimal->base.obj.mObjToWorld[3], vDir, &fFovUnused, 0.0f, 0.0f,
                                             fShare);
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

    // face the heading: row 2 along it, row 0 level across it (left as it was when the heading is nearly
    // straight up or down), row 1 up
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
    LLMath_CrossProduct3W0(pAnimal->base.obj.mRotation[2], pAnimal->base.obj.mRotation[0],
                           pAnimal->base.obj.mRotation[1]);

    // the spin slows by a full turn a second each second, down to ANIMAL_MIN_SPIN_SPEED either way, and
    // stops once it is that slow and the angle is under 6 degrees or within 3 of 180
    if (pAnimal->fSpinSpeed) {
        pAnimal->fSpinAngle = pAnimal->fSpinSpeed * fTime + pAnimal->fSpinAngle;
        if (pAnimal->fSpinSpeed < 0.0f) {
            if (pAnimal->fSpinAngle < 0.0f) {
                pAnimal->fSpinAngle += 2.0f * PI;
            }
            pAnimal->fSpinSpeed = 2.0f * PI * fTime + pAnimal->fSpinSpeed;
            if (pAnimal->fSpinSpeed > -ANIMAL_MIN_SPIN_SPEED) {
                pAnimal->fSpinSpeed = -ANIMAL_MIN_SPIN_SPEED;
            }
        } else {
            if (pAnimal->fSpinAngle > 2.0f * PI) {
                pAnimal->fSpinAngle = pAnimal->fSpinAngle - 2.0f * PI;
            }
            pAnimal->fSpinSpeed = pAnimal->fSpinSpeed - 2.0f * PI * fTime;
            if (pAnimal->fSpinSpeed < ANIMAL_MIN_SPIN_SPEED) {
                pAnimal->fSpinSpeed = ANIMAL_MIN_SPIN_SPEED;
            }
        }
        if (ANIMAL_MIN_SPIN_SPEED == pAnimal->fSpinSpeed || -ANIMAL_MIN_SPIN_SPEED == pAnimal->fSpinSpeed) {
            if (pAnimal->fSpinAngle < PI * 6.0f / 180.0f ||
                (pAnimal->fSpinAngle > PI * 177.0f / 180.0f && pAnimal->fSpinAngle < 183.0f / 180.0f * PI)) {
                pAnimal->fSpinAngle = 0.0f;
                pAnimal->fSpinSpeed = 0.0f;
            }
        }
        mat44flt_ExtractEulerAngles(pAnimal->base.obj.mRotation, &fYaw, &fPitch, &fRoll);
        fYaw = pAnimal->fSpinAngle;
        if (fYaw > 2.0f * PI) {
            fYaw = fYaw - 2.0f * PI;
        }
        mat44flt_EulerAngles(fYaw, fPitch, fRoll, pAnimal->base.obj.mRotation);
    }
    Object_UpdateO2WComposed33(&pAnimal->base.obj);
}

// Divides fMaxSpeed and fAcceleration by the length of the animal's route (once round its points).
static void ActAnimal_ScaleSpeedsByRouteLength(DynObjAnimal* pAnimal) {
    f32 vStep[4];
    f32 fLength = 0.0f;
    TNode* pNode;
    int i;
    TNode* pNext;

    if (pAnimal->pRoute != NULL) {
        pNode = &pAnimal->pRoute->aNodes[0];
        for (i = 0; i < pAnimal->pRoute->nNumNodes; i++) {
            pNext = &pAnimal->pRoute->aNodes[pNode->aLinks[0]];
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

// DYNOBJ_MSG_INIT: sets the animal up from its definition, the base type's part first. Its pose kind
// comes from the flags of its model's first level of detail, its route from its second stream object.
// It starts on its route, or without one at the definition's position, raised by fHeightOffset.
static void ActAnimal_Init(DynObjAnimal* pAnimal, DynObjSetup* pSetup) {
    f32 vPos[4];
    DynObjModel* pModel;
    int i;
    DynObjAnimalDef* pDef;
    DynObjModelRef* pRef;
    UObjMesh* pMesh;
    int nFlags0;
    int nFlags2;
    TGD_TerrainInfo* pCourse;
    f32 fGround;
    f32 fNodeHeight;

    Kernel_InitObjectFromDef(&pAnimal->base, pSetup);
    pDef = (DynObjAnimalDef*)pSetup->pDef;
    pAnimal->fMaxSpeed = pDef->fMaxSpeed;
    pAnimal->fSpeed = 0.0f;
    pAnimal->fAcceleration = 2.0f * pAnimal->fMaxSpeed;
    pAnimal->fStandingPoseRate = pDef->fStandingPoseRate;
    pAnimal->fMovingPoseRate = pDef->fMovingPoseRate;
    pAnimal->fMinMoveInterval = pDef->fMinMoveInterval;
    pAnimal->fMoveIntervalRange = pDef->fMoveIntervalRange;
    pAnimal->fMoveDuration = pDef->fMoveDuration;
    pAnimal->fNextMoveTime = 0.0f;
    pAnimal->fMoveTimeLeft = 0.0f;
    pAnimal->fRoutePosition = pDef->fRouteStart;
    pAnimal->fHeightOffset = pDef->fHeightOffset;
    pAnimal->nPose = ANIMAL_POSE_STANDING;
    pAnimal->nTargetPose = ANIMAL_POSE_STANDING;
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
        pMesh = ActAnimal_GetMeshChild(pMesh, 0);
        pMesh = ActAnimal_GetMeshChild(pMesh, 0);
        nFlags0 = ActAnimal_GetMeshFlags(pMesh, 0);
        nFlags2 = ActAnimal_GetMeshFlags(pMesh, 2);
        if (nFlags0 & UOBJMESH_F0_ANIMATED) {
            if (nFlags0 & UOBJMESH_F0_POSES) {
                pAnimal->nPoseKind = ANIMAL_POSES_STAND_MOVE;
            } else if (nFlags2 & UOBJMESH_F2_POSE_KIND0) {
                pAnimal->nPoseKind = ANIMAL_POSES_SWING;
            } else if (nFlags2 & UOBJMESH_F2_POSE_KIND1) {
                pAnimal->nPoseKind = ANIMAL_POSES_MOVE_CYCLE;
            } else {
                pAnimal->nPoseKind = ANIMAL_POSES_BLEND_ONLY;
            }
        } else {
            pAnimal->nPoseKind = ANIMAL_POSES_NONE;
        }
    } else {
        pAnimal->nPoseKind = ANIMAL_POSES_NONE;
    }

    pAnimal->bFollowGround = 0;
    if (pModel != NULL && (u32)pModel->nEntries > 1) {
        pAnimal->pRoute = (TNetwork*)(pModel->aEntries[1].u.pRef->pData + 12);
        pCourse = Ter_GetTGD();
        for (i = 0; i < pAnimal->pRoute->nNumNodes; i++) {
            vPos[0] = pAnimal->pRoute->aNodes[i].vPos[0];
            vPos[1] = 10.0f + pAnimal->pRoute->aNodes[i].vPos[1];
            vPos[2] = pAnimal->pRoute->aNodes[i].vPos[2];
            fNodeHeight = pAnimal->pRoute->aNodes[i].vPos[1];
            vPos[3] = 1.0f;
            if (pCourse != NULL) {
                fGround = Ter_GetSupportingGroundHeight(pCourse, vPos);
                if (fGround != TER_NO_GROUND) {
                    if (fNodeHeight - fGround < 0.5f && pAnimal->fHeightOffset != ANIMAL_NO_HEIGHT_OFFSET) {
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
    if (pAnimal->fHeightOffset == ANIMAL_NO_HEIGHT_OFFSET) {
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

// A wave that swings between 0 and 1, fRate times a second, at frame nFrame (0.5 and rising at frame 0).
#define ANIMAL_WAVE(nFrame, fRate) \
    (0.5f * sinf(2.0f * PI * (fRate) * Ter_GetTimeInCycle((nFrame), 1.0f / (fRate))) + 0.5f)

// DYNOBJ_MSG_UPDATE, the per-frame update (pArg holds the frame time's bits): moves the animal along its
// route, speeds it up while it moves and slows it down after, starts and ends its moves, and animates
// its pose by its kind.
static void ActAnimal_Update(DynObjAnimal* pAnimal, void* pArg) {
    f32 fTime;
    f32 fStep;
    f32 fMaxFastStep;
    f32 fMinFastStep;
    f32 fMaxStep;
    f32 fMinStep;
    u32 i;

    fTime = *(f32*)&pArg;
    if (fTime > 30.0f * FRAME_TIME) {
        fTime = 30.0f * FRAME_TIME;
    }
    if (fTime < 0.0f) {
        fTime = 0.0f;
    }
    if (0.0f == fTime) {
        return;
    }
    if (pAnimal->pRoute != NULL && pAnimal->fSpeed) {
        pAnimal->fRoutePosition = pAnimal->fSpeed * fTime + pAnimal->fRoutePosition;
        ActAnimal_SetWorldMatrix(pAnimal, fTime);
    }
    if (pAnimal->bMoving && pAnimal->fSpeed < pAnimal->fMaxSpeed) {
        pAnimal->fSpeed = pAnimal->fAcceleration * fTime + pAnimal->fSpeed;
        if (pAnimal->fSpeed > pAnimal->fMaxSpeed) {
            pAnimal->fSpeed = pAnimal->fMaxSpeed;
        }
    }
    if (!pAnimal->bMoving && pAnimal->fSpeed > 0.0f) {
        pAnimal->fSpeed = pAnimal->fSpeed - pAnimal->fAcceleration * fTime;
        if (pAnimal->fSpeed < 0.0f) {
            pAnimal->fSpeed = 0.0f;
        }
    }
    pAnimal->fMoveTimeLeft -= fTime;
    if (pAnimal->fMoveTimeLeft <= 0.0f) {
        pAnimal->bMoving = 0;
        switch (pAnimal->nPoseKind) {
        case ANIMAL_POSES_STAND_MOVE:
            pAnimal->nTargetPose = ANIMAL_POSE_STANDING;
            break;
        case ANIMAL_POSES_MOVE_CYCLE:
            pAnimal->nTargetPose = ANIMAL_POSE_STANDING;
            break;
        case ANIMAL_POSES_SWING:
        case ANIMAL_POSES_BLEND_ONLY:
            break;
        }
    }
    pAnimal->fNextMoveTime -= fTime;
    if (pAnimal->fNextMoveTime <= 0.0f) {
        pAnimal->bMoving = 1;
        pAnimal->fMoveTimeLeft = pAnimal->fMoveDuration;
        switch (pAnimal->nPoseKind) {
        case ANIMAL_POSES_STAND_MOVE:
            pAnimal->nTargetPose = ANIMAL_POSE_MOVING;
            break;
        case ANIMAL_POSES_MOVE_CYCLE:
            pAnimal->nTargetPose = ANIMAL_POSE_MOVING;
            break;
        case ANIMAL_POSES_SWING:
        case ANIMAL_POSES_BLEND_ONLY:
            break;
        }
        pAnimal->fNextMoveTime = pAnimal->fMoveIntervalRange * Misc_RandFuncf(RANDOM_PRESENTATION)
                + pAnimal->fMinMoveInterval;
    }
    pAnimal->nPoseFrames += (u32)(FRAME_RATE * fTime);  // the frames that passed

    switch (pAnimal->nPoseKind) {
    case ANIMAL_POSES_BLEND_ONLY:
        pAnimal->fPoseBlend = ANIMAL_WAVE(pAnimal->nPoseFrames, pAnimal->fStandingPoseRate);
        break;
    case ANIMAL_POSES_MOVE_CYCLE:
        // standing, or running through the moving poses; a move that ends lets its run finish first
        if ((pAnimal->nPose == ANIMAL_POSE_STANDING && pAnimal->nTargetPose == ANIMAL_POSE_STANDING)
            || (pAnimal->nPose >= ANIMAL_POSE_MOVING && pAnimal->nTargetPose == ANIMAL_POSE_MOVING)
            || pAnimal->nPose > ANIMAL_POSE_MOVING) {
            if (pAnimal->nPose >= ANIMAL_POSE_MOVING) {
                pAnimal->fPoseBlend = 5.0f * pAnimal->fMovingPoseRate * fTime + pAnimal->fPoseBlend;
                while (pAnimal->fPoseBlend > 1.0f) {
                    pAnimal->nPose++;
                    if (pAnimal->nPose > ANIMAL_POSE_LAST_MOVING) {
                        pAnimal->nPose = ANIMAL_POSE_MOVING;
                    }
                    pAnimal->fPoseBlend -= 1.0f;
                }
            } else {
                pAnimal->fPoseBlend = ANIMAL_WAVE(pAnimal->nPoseFrames, pAnimal->fStandingPoseRate);
            }
            break;
        }
        // fall through
    case ANIMAL_POSES_STAND_MOVE:
        if (pAnimal->nPose == pAnimal->nTargetPose) {
            if (pAnimal->nPose == ANIMAL_POSE_STANDING) {
                pAnimal->fPoseBlend = ANIMAL_WAVE(pAnimal->nPoseFrames, pAnimal->fStandingPoseRate);
            } else {
                pAnimal->fPoseBlend = ANIMAL_WAVE(pAnimal->nPoseFrames, pAnimal->fMovingPoseRate);
            }
        } else {
            fMaxFastStep = 6.0f * fTime;
            fMinFastStep = -6.0f * fTime;
            fMaxStep = 4.0f * fTime;
            fMinStep = -4.0f * fTime;
            for (i = 0; i < sizeof(gAnimalPoseSteps) / sizeof(gAnimalPoseSteps[0]); i++) {
                if (pAnimal->nPose == gAnimalPoseSteps[i].nPose
                    && pAnimal->nTargetPose == gAnimalPoseSteps[i].nTargetPose) {
                    fStep = gAnimalPoseSteps[i].fEndValue - pAnimal->fPoseBlend;
                    if (pAnimal->nPose == 2 || pAnimal->nPose == ANIMAL_POSE_MOVING) {
                        if (fStep > fMaxFastStep) {
                            fStep = fMaxFastStep;
                        }
                        if (fStep < fMinFastStep) {
                            fStep = fMinFastStep;
                        }
                    } else {
                        if (fStep > fMaxStep) {
                            fStep = fMaxStep;
                        }
                        if (fStep < fMinStep) {
                            fStep = fMinStep;
                        }
                    }
                    pAnimal->fPoseBlend += fStep;
                    if (fabsf(pAnimal->fPoseBlend - gAnimalPoseSteps[i].fEndValue) < 0.01f) {
                        pAnimal->nPose = gAnimalPoseSteps[i].nNextPose;
                        pAnimal->fPoseBlend = gAnimalPoseSteps[i].fNextStartValue;
                        pAnimal->nPoseFrames = 0;
                        return;
                    }
                }
            }
        }
        break;
    case ANIMAL_POSES_SWING:
        pAnimal->fPoseBlend = ANIMAL_WAVE(pAnimal->nPoseFrames, pAnimal->fStandingPoseRate);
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

// An animal's message handler: its own size, setup, update and drawing (in its pose), and the base
// type's for the rest.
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

// The mesh's flag byte i.
static int ActAnimal_GetMeshFlags(UObjMesh* pMesh, int i) {
    return pMesh->pInfo->aFlags[i];
}

static UObjMesh* ActAnimal_GetMeshChild(UObjMesh* pMesh, int i) {
    return pMesh->ppChildren[i];
}

static UObjMesh* ActAnimal_GetRootMesh(UObjModelRoot* pRoot) {
    return pRoot->pMesh;
}
