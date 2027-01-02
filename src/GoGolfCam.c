// GoGolfCam.c: the golf cameras. Each camera mode (CameraController_t.nCurCamera) has an init, called by
// CameraController_SetCameraMode, and a per-frame process, called by CameraController_Idle; both
// drive the view's camera script (GoCamScripts.c). CameraMode_t lists the modes. Also here: the special
// swing cameras picked at the hit (CameraController_t.nSpecialSwingType: matrix, super zoom, swing replays,
// comic, heartbeat, shutter) and the shared camera state (gpGolfCamManager), with a per-course
// elevator camera height.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "camera.h"
#include "dyncam.h"
#include "comiccam.h"
#include "core/gameaudio.h"
#include "grassshader.h"
#include "unsorted/cull.h"

static void     LLMath_Add3(const f32* src1, const f32* src2, f32* dest);
static void     LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void     LLMath_Negate3(const f32* src, f32* dest);
static f32      GolfCam_GetBlendTagTime(Character* pChar, u64 tag);
static void     GolfCamera_ChooseReactionCam(CameraController_t* pCameraController, int ePlayerID,
                                             int nUnreadEvent);
static void     GolfCamera_ComputeSteepSlopeCamVectors(CameraController_t* pCameraController, int ePlayerID);
static void     GolfCamera_CreateReplayCamera(CameraController_t* pCameraController, f32* cameraOrigin,
                                              f32* lookAt, int ePlayerID);
static void     GolfCamera_ClampLookAngle(f32* origin, f32* target, f32* newTarget);
static int      GolfCamera_LimitPositionChange(f32* fromPos, f32* toPos, f32* newToPos, f32 maxDist);
static CameraChainLink* GolfCamera_GetAlternateSwingCamera(int num, int ePlayerID);
static void     GolfCamera_UpdateSwingSlowMoCamera(CameraController_t* pCameraController, f32* cameraOrigin,
                                                   f32* lookAt, int ePlayerID);
static f32      GolfCamera_GetTimeToNextShot(CameraController_t* pView);
static f32      GolfCamera_UpdateMatrixCamera(CameraController_t* pCameraController, f32* cameraOrigin,
                                              f32* lookAt, int ePlayerID);
static f32      GolfCamera_UpdateSuperZoomCamera(CameraController_t* pCameraController, f32* cameraOrigin,
                                                 f32* lookAt, int ePlayerID);
static u8       GameEffects_IsPredictedGameBreakerOn(void);
static u8       GolfCamera_ZoomCamGetStartAndEndVecs(CameraController_t* pCameraController, int ePlayerID,
                                                     f32* pCameraOrigin, f32* startingPosition, f32* endPosition);
static u8       GolfCamera_ChooseImpactMatrixCam(CameraController_t* pCameraController, int ePlayerID);
static u8       GolfCamera_ChooseSuperZoomCam(CameraController_t* pCameraController, int ePlayerID);
static void     GolfCamera_CreateMatrixCamera(CameraController_t* pCameraController, f32* cameraOrigin,
                                              f32* lookAt, int ePlayerID);
static void     GolfCamera_CreateSuperZoomCamera(CameraController_t* pCameraController, f32* cameraOrigin,
                                                 f32* lookAt, int ePlayerID);

f32 gSteepSlopeCamLastTarget[4];    // the target the steep-slope camera last worked for
GolfCamManager_t* gpGolfCamManager;    // the shared state (GolfCamera_Init)

s32 gSteepSlopeCamLastTries = -1;   // the steep-slope camera's tries last time (-1: none yet)

// fake match: never called, puts 1.0f first among the constants
static f32 GoGolfCam_StrippedFn(f32 x) {
    return x + 1.0f;
}

// Allocates the golf cameras' shared state and resets it: no special camera running, the first fly-by
// route, SPECIALSWING_MATRIX as each player's next special swing and the elevator camera 10 up on every
// course.
void GolfCamera_Init(void) {
    int i;
    gpGolfCamManager = Circular_MemAllocFunc(sizeof(GolfCamManager_t), MEMTYPE_LOW, 0, "GoGolfCam.c", 164);
    gpGolfCamManager->bMatrixCam = 0;
    gpGolfCamManager->bScriptMatrixMode = 0;
    gpGolfCamManager->bComicCam = 0;
    gpGolfCamManager->bUnread1 = 0;
    gpGolfCamManager->bSuperZoomCam = 0;
    gpGolfCamManager->bSlowMoSwingCam = 0;
    gpGolfCamManager->bHeartBeatCam = 0;
    gpGolfCamManager->bShutterCam = 0;
    gpGolfCamManager->nFlyByRoute = 0;
    gpGolfCamManager->bUnread2 = 0;
    gpGolfCamManager->fUnread = 0.0f;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gpGolfCamManager->nNextSpecialSwing[i] = SPECIALSWING_MATRIX;
    }
    for (i = 0; i < NUM_COURSE_DATA; i++) {
        gpGolfCamManager->fElevatorHeight[i] = 10.0f;
    }
}

// Frees the golf cameras' shared state.
void GolfCamera_DeInit(void) {
    Circular_MemFreeFunc(gpGolfCamManager);
    gpGolfCamManager = NULL;
}

// The shot set-up camera: the sequence that follows the current pre-shot one when that is for the shot
// set-up, else a new pre-flight sequence for the ball's lie. Its CAMEVENT_BALL_LOW shot starts: with its
// own blend from a pre-shot shot with none queued after it, else with a cut. A color fade under way becomes
// a fade in from its start.
void GolfCamera_InitShotSetupCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    CameraChainLink* setupLink;
    CameraSequence_t* sequence;
    int interpType;
    f32 interpTime;
    f32 interpSpeed;
    int timeTrigger;
    f32 timeTriggerTime;
    int startLie;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    pCameraController->script.bFairwayFix = 0;
    gpGolfCamManager->fUnread = 0.0f;
    startLie = gPlayers[ePlayerID].ball.nLie;
    sequence = pCameraController->pSequence;
    if (sequence != NULL && sequence->nStateType == CAMSTATE_PRE_SHOT && sequence->pNext != sequence
        && sequence->pNext != NULL && sequence->pNext->nStateType == CAMSTATE_SHOT_SETUP) {
        pCameraController->pSequence = sequence->pNext;
    } else {
        pCameraController->pSequence =
                DynamicCam_ChoosePreFlightSequence(ePlayerID, startLie, CAMSTATE_SHOT_SETUP);
    }
    setupLink =
            DynamicCam_ChooseScriptInSequence(pCameraController->pSequence, CAMEVENT_BALL_LOW, &interpType,
                                              &interpTime, &interpSpeed, &timeTrigger, &timeTriggerTime,
                                              ePlayerID);
    if (setupLink != NULL) {
        if (pCameraController->script.pShot == NULL
            || pCameraController->script.pShot->nStateType != CAMSTATE_PRE_SHOT
            || pCameraController->script.pNextShot != NULL) {
            interpType = CAMINTERP_CUT;
        }
        CameraScript_InterpToNewScript(&pCameraController->script, setupLink, ePlayerID, pCameraOrigin,
                                       pCameraLookPoint, interpType, interpTime, interpSpeed, timeTrigger,
                                       timeTriggerTime);
        if (pCameraController->script.nFade != CAMFADE_NONE) {
            pCameraController->script.fFadeTime = 0.0f;
            pCameraController->script.nFade = CAMFADE_IN;
        }
    }
}

// The shot set-up camera's frame: runs the script.
void GolfCamera_ProcessShotSetupCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                        &pCameraController->customShot, 0, gSession.fFrameTime);
}

// The zoom-to-aim camera (the view flies out to look at the aim): it starts where the camera is, and
// customShot keeps its height over the ground and the offsets of the last shot before the next move that
// waits for the flight or the downswing. A shot placed along the golfer's z axis has its two level offsets
// swapped. Unless the golfer is in shot setup, the look point moves along the camera's look to as far out
// as the aim.
void GolfCamera_InitZoomToAimCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 targetPos[4];
    f32 originToTarget[4];
    f32 originToLook[4];
    f32 fSupportingGroundHeight;
    f32 fCoveringGroundHeight;
    CameraChainLink* finalLink;
    f32 fStartGroundHeight;
    f32 originToTargetDist;
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    LLMath_CopyVec(gPlayers[ePlayerID].bouncePos, targetPos);
    Ter_GetEnclosingGroundHeight(Ter_GetTGD(), pCameraOrigin, &fSupportingGroundHeight,
                                 &fCoveringGroundHeight);
    if (fSupportingGroundHeight < TER_MIN_GROUND_HEIGHT) {
        if (!(fCoveringGroundHeight < TER_MIN_GROUND_HEIGHT)) {
            fStartGroundHeight = fCoveringGroundHeight;
        } else {
            fStartGroundHeight = gPlayers[ePlayerID].Pos[1];
        }
    } else {
        fStartGroundHeight = fSupportingGroundHeight;
    }
    if (pCameraController->script.pShot != NULL) {
        for (finalLink = pCameraController->script.pShot; finalLink->pNext
                 != NULL; finalLink = finalLink->pNext) {
            if (finalLink->pNext->nInterpType == CAMINTERP_LERP_IN_FLIGHT
                || finalLink->pNext->nInterpType == CAMINTERP_ARC_IN_FLIGHT
                || finalLink->pNext->nInterpType == CAMINTERP_LERP_ON_DOWNSWING
                || finalLink->pNext->nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
                break;
            }
        }
        pCameraController->customShot.fMinHeight = pCameraOrigin[1] - fStartGroundHeight;
        pCameraController->customShot.fLookUpOffset = finalLink->fLookUpOffset;
        pCameraController->customShot.fLookSideOffset = 0.0f;
        if (finalLink->nFromPoint == CAMPOINT_GOLFER_AXIS_Z
            || finalLink->nToPoint == CAMPOINT_GOLFER_AXIS_Z) {
            pCameraController->customShot.fSideOffset = finalLink->fDist;
            pCameraController->customShot.fDist = -finalLink->fSideOffset;
        } else {
            pCameraController->customShot.fDist = finalLink->fDist;
            pCameraController->customShot.fSideOffset = finalLink->fSideOffset;
        }
    } else {
        pCameraController->customShot.fMinHeight = pCameraOrigin[1] - fStartGroundHeight;
        pCameraController->customShot.fLookUpOffset = 0.0f;
        pCameraController->customShot.fLookSideOffset = 0.0f;
        pCameraController->customShot.fDist = 0.0f;
        pCameraController->customShot.fSideOffset = 0.0f;
    }
    vec4flt_Copy3(pCameraOrigin, pCameraController->customShot.vLook);
    pCameraController->script.pShot = NULL;
    pCameraController->script.fModeProgress = -1.0f;
    if (GOLFERSTATE_GetCurrentState(ePlayerID) != GS_SHOT_SETUP) {
        LLMath_Subtract3(pCameraLookPoint, pCameraOrigin, originToLook);
        if (originToLook[0] != 0.0f || originToLook[1] != 0.0f || originToLook[2] != 0.0f) {
            LLMath_Normalize3(originToLook, originToLook);
        }
        LLMath_Subtract3(targetPos, pCameraOrigin, originToTarget);
        originToTargetDist = Math_Sqrt(LLMath_LengthSquared3(originToTarget));
        Vec3_Scale(originToTargetDist, originToLook, originToLook);
        LLMath_Add3(pCameraOrigin, originToLook, pCameraLookPoint);
    }
    EVENT_Trigger(ePlayerID, kEventID_StartCameraZoom, NULL, -1);
}

// The zoom-to-aim camera's frame. First it waits (script.fModeProgress -1), rising to the course's elevator
// height when it has more than 20 to go. Then it flies on the level to the goal from
// GolfCamera_ZoomCamGetStartAndEndVecs, faster the further it has left, ramping up over the tuning's
// fZoomToAimRampDist, with the view blurred by its speed; fModeProgress is the share of the way flown. Its
// height is customShot.fMinHeight over the ground at that function's start position, and goes over the
// second half of the way to the tuning's fZoomToAimHeight over the ground at the aim. Once there
// (fModeProgress 1) it eases on to the goal and that height. The look point trails the aim
// (CameraScript_LagAimMarker) from when it sets off.
void GolfCamera_ProcessZoomToAimCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 position[4];
    f32 endPosition[4];
    f32 playerToEndPos[4];
    f32 posToCam[4];
    f32 targetPos[4];
    f32 origCamToEnd[4];
    f32 oldCameraPos[4];
    f32 startingPosition[4];
    f32 fSupportingGroundHeight;
    f32 fCoveringGroundHeight;
    u8 validTerrain;
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    TGD_TerrainInfo* pTerrainGameData;
    u8 outsideBounds;
    u8 keepFlat;
    f32 zoomSpeed;
    f32 curDist;
    f32 totalDist;
    f32 fBaseSpeed;
    f32 camToPosDist;
    f32 easeOut;
    f32 zoomAmount;
    f32 heightVal;
    f32 aimLag;
    f32 fStartGroundHeight;
    f32 fEndGroundHeight;
    f32 flatDist;
    f32 blurAmount;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    vec4flt_Copy3(pCameraOrigin, oldCameraPos);
    LLMath_CopyVec(gPlayers[ePlayerID].bouncePos, targetPos);
    outsideBounds =
            GolfCamera_ZoomCamGetStartAndEndVecs(pCameraController, ePlayerID, pCameraOrigin,
                                                 startingPosition, endPosition);
    pTerrainGameData = Ter_GetTGD();
    fBaseSpeed = gpCamTuning->fZoomToAimSpeed;
    easeOut = gpCamTuning->fZoomToAimRampDist;
    // level distances to the goal: from the camera, the start position and where the camera set off
    LLMath_Subtract3(endPosition, pCameraOrigin, position);
    position[1] = 0.0f;
    curDist = Math_Sqrt(LLMath_LengthSquared3(position));
    LLMath_Subtract3(endPosition, startingPosition, playerToEndPos);
    playerToEndPos[1] = 0.0f;
    totalDist = Math_Sqrt(LLMath_LengthSquared3(playerToEndPos));
    LLMath_Subtract3(endPosition, pCameraController->customShot.vLook, origCamToEnd);
    origCamToEnd[1] = 0.0f;
    camToPosDist = Math_Sqrt(LLMath_LengthSquared3(origCamToEnd));
    if (totalDist < camToPosDist) {
        totalDist = camToPosDist;
    }
    if (pCameraController->script.fModeProgress >= 1.0f) {
        LLMath_Subtract3(endPosition, pCameraOrigin, posToCam);
        posToCam[1] = 0.0f;
        camToPosDist = Math_Sqrt(LLMath_LengthSquared3(posToCam));
        if (posToCam[0] != 0.0f || posToCam[1] != 0.0f || posToCam[2] != 0.0f) {
            LLMath_Normalize3(posToCam, posToCam);
        }
        camToPosDist /= gpCamTuning->fZoomToAimLag;
        Vec3_Scale(camToPosDist, posToCam, posToCam);
        LLMath_Add3(pCameraOrigin, posToCam, pCameraOrigin);
        curDist = 0.0f;
    } else if (curDist > gpCamTuning->fZoomArriveDist && LLMath_DotProduct3(position, playerToEndPos) > 0.0f
               && pCameraController->script.fModeProgress >= 0.0f) {
        // on the way: faster the further it is
        if (curDist < 1.0f) {
            zoomSpeed = fBaseSpeed;
        } else {
            zoomSpeed = fBaseSpeed * (f32)Math_Sqrt(curDist);
        }
        if (totalDist - curDist < easeOut && easeOut > 0.0f) {
            zoomSpeed *= (totalDist - curDist) / easeOut;
            if (zoomSpeed < fBaseSpeed) {
                zoomSpeed = fBaseSpeed - (fBaseSpeed - zoomSpeed);
            }
            if (zoomSpeed < 0.5f) {
                zoomSpeed = 0.5f;
            }
        }
        zoomAmount = zoomSpeed * gSession.fFrameTime;
        if (curDist - zoomAmount < 0.0f) {
            zoomAmount = curDist;
        }
        if (position[0] != 0.0f || position[1] != 0.0f || position[2] != 0.0f) {
            LLMath_Normalize3(position, position);
        }
        Vec3_Scale(zoomAmount, position, position);
        LLMath_Add3(position, pCameraOrigin, pCameraOrigin);
        blurAmount = gpCamTuning->fZoomBlur * (1.0f - fBaseSpeed / zoomSpeed);
        if (blurAmount < 0.0f) {
            blurAmount = 0.0f;
        }
        if (gSession.nPaused == 0) {
            PostFx_SetBlur(1, ViewController_GetCurrentViewControllerID(), 0.0f, blurAmount);
        }
        pCameraController->script.fModeProgress = 1.0f - curDist / totalDist;
    } else if (pCameraController->script.fModeProgress >= 0.0f) {
        EVENT_Trigger(ePlayerID, kEventID_EndCameraZoom, NULL, -1);
        pCameraController->script.fModeProgress = 1.0f;
    } else if (gSession.nPaused == 0) {
        PostFx_SetBlur(1, ViewController_GetCurrentViewControllerID(), 0.0f,
                       gpCamTuning->fZoomToAimWaitBlur);
    }
    if (pTerrainGameData != NULL) {
        Ter_GetEnclosingGroundHeight(pTerrainGameData, targetPos, &fSupportingGroundHeight,
                                     &fCoveringGroundHeight);
        if (fSupportingGroundHeight < TER_MIN_GROUND_HEIGHT) {
            if (!(fCoveringGroundHeight < TER_MIN_GROUND_HEIGHT)) {
                pCameraController->script.fGroundHeight = fCoveringGroundHeight;
            }
        } else {
            pCameraController->script.fGroundHeight = fSupportingGroundHeight;
        }
    }
    // before setting off, far from the goal: rise to the course's elevator height
    if (pCameraController->customShot.fMinHeight < gpGolfCamManager->fElevatorHeight[Game_GetCourse()]
        && pCameraController->script.fModeProgress < 0.0f && curDist > 20.0f) {
        pCameraController->customShot.fMinHeight += 0.25f * (FRAME_RATE * gSession.fFrameTime);
    } else if (pCameraController->script.fModeProgress < 0.0f) {
        pCameraController->script.fModeProgress = 0.0f;
    }
    if (pTerrainGameData != NULL) {
        Ter_GetEnclosingGroundHeight(pTerrainGameData, startingPosition, &fSupportingGroundHeight,
                                     &fCoveringGroundHeight);
        if (fSupportingGroundHeight < TER_MIN_GROUND_HEIGHT) {
            if (!(fCoveringGroundHeight < TER_MIN_GROUND_HEIGHT)) {
                fStartGroundHeight = fCoveringGroundHeight;
            } else {
                fStartGroundHeight = gPlayers[ePlayerID].Pos[1];
            }
        } else {
            fStartGroundHeight = fSupportingGroundHeight;
        }
        fStartGroundHeight += pCameraController->customShot.fMinHeight;
        fEndGroundHeight = pCameraController->script.fGroundHeight;
        fEndGroundHeight += gpCamTuning->fZoomToAimHeight;
    } else {
        fStartGroundHeight = 0.0f;
        fEndGroundHeight = 0.0f;
    }
    if (pCameraController->script.fModeProgress < 0.0f || curDist / totalDist > 0.5f) {
        heightVal = fStartGroundHeight;
    } else {
        heightVal = curDist / totalDist;
        heightVal *= 2.0f;
        heightVal = fStartGroundHeight + (1.0f - heightVal) * (fEndGroundHeight - fStartGroundHeight);
    }
    if (pCameraController->script.fModeProgress >= 1.0f) {
        pCameraOrigin[1] = pCameraOrigin[1] + gpCamTuning->fZoomToAimHeightShare
                * (heightVal - pCameraOrigin[1]);
    } else {
        pCameraOrigin[1] = heightVal;
    }
    CamScript_KeepAboveGround(ePlayerID, pCameraOrigin, oldCameraPos, 1, &validTerrain, NULL, NULL, 0.5f);
    if (pCameraController->script.fModeProgress >= 1.0f) {
        flatDist = 1.0f + gpCamTuning->fZoomToAimBack;
        flatDist *= 1.0f
                / Camera_GetLensFovScale(
                        RC_spGetRenderCtxCamera(
                                ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])));
    } else {
        flatDist = 10000.0f;
    }
    if (!validTerrain && pCameraOrigin[1] < gpCamTuning->fGroundClearance + Ter_GetTGD()->fFloor) {
        pCameraOrigin[1] = gpCamTuning->fGroundClearance + Ter_GetTGD()->fFloor;
    }
    aimLag = gpCamTuning->fZoomToAimLag + curDist / totalDist
            * (gpCamTuning->fZoomToAimStartLag - gpCamTuning->fZoomToAimLag);
    if (pCameraController->script.fModeProgress >= 0.0f) {
        if (outsideBounds) {
            keepFlat = 1;
        } else {
            keepFlat = 0;
        }
        CameraScript_LagAimMarker(ePlayerID, pCameraLookPoint, pCameraOrigin, &pCameraController->customShot,
                                  1, keepFlat, aimLag, flatDist, gpCamTuning->fAimMarkerHeightShare);
    }
}

// The zoom-to-aim camera on the green: as GolfCamera_InitZoomToAimCamera, but customShot.fMinHeight is a
// height in the course, the tuning's fGroundClearance over the pin or over the ground under the camera,
// whichever is higher. The ground counts 0.5 higher where it is not green, fringe or cup, and as 1 below
// the camera when the camera is more than 5 above it. vSide starts as the lens's own side vector.
void GolfCamera_InitGreenZoomToAimCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 targetPos[4];
    f32 originToLook[4];
    f32 originToTarget[4];
    f32 coveringNormal[4];
    f32 supportingNormal[4];
    const TGD_MaterialInfo* pSupportingSurfaceInfo;
    const TGD_MaterialInfo* pCoveringSurfaceInfo;
    f32 fSupportingGroundHeight;
    f32 fCoveringGroundHeight;
    CameraChainLink* finalLink;
    f32 fStartGroundHeight;
    f32 originToTargetDist;
    f32 fBaseHeight;
    TGD_TerrainInfo* pTerrainGameData;
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    pTerrainGameData = Ter_GetTGD();
    if (pTerrainGameData != NULL) {
        LLMath_CopyVec(gPlayers[ePlayerID].bouncePos, targetPos);
        Ter_GetEnclosingGroundData(Ter_GetTGD(), pCameraOrigin, &fSupportingGroundHeight,
                                   &pSupportingSurfaceInfo, supportingNormal, &fCoveringGroundHeight,
                                   &pCoveringSurfaceInfo, coveringNormal);
        if (fSupportingGroundHeight < TER_MIN_GROUND_HEIGHT) {
            if (!(fCoveringGroundHeight < TER_MIN_GROUND_HEIGHT)) {
                fStartGroundHeight = fCoveringGroundHeight;
                if (pCoveringSurfaceInfo != NULL && pCoveringSurfaceInfo->lieID != SURFCLASS_GREEN_e
                    && pCoveringSurfaceInfo->lieID != SURFCLASS_FRINGE_e
                    && pCoveringSurfaceInfo->lieID != SURFCLASS_CUP_e
                    && pCoveringSurfaceInfo->lieID != SURFCLASS_CUP_GREEN_e) {
                    fStartGroundHeight += 0.5f;
                }
            } else {
                fStartGroundHeight = 0.0f;
            }
        } else {
            fStartGroundHeight = fSupportingGroundHeight;
            if (pSupportingSurfaceInfo != NULL && pSupportingSurfaceInfo->lieID != SURFCLASS_GREEN_e
                && pSupportingSurfaceInfo->lieID != SURFCLASS_FRINGE_e
                && pSupportingSurfaceInfo->lieID != SURFCLASS_CUP_e
                && pSupportingSurfaceInfo->lieID != SURFCLASS_CUP_GREEN_e) {
                fStartGroundHeight += 0.5f;
            }
        }
        if (pCameraOrigin[1] - fStartGroundHeight > 5.0f) {
            fStartGroundHeight = pCameraOrigin[1] - 1.0f;
        }
        if (pCameraController->script.pShot != NULL) {
            for (finalLink = pCameraController->script.pShot; finalLink->pNext
                     != NULL; finalLink = finalLink->pNext) {
                if (finalLink->pNext->nInterpType == CAMINTERP_LERP_IN_FLIGHT
                    || finalLink->pNext->nInterpType == CAMINTERP_ARC_IN_FLIGHT
                    || finalLink->pNext->nInterpType == CAMINTERP_LERP_ON_DOWNSWING
                    || finalLink->pNext->nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
                    break;
                }
            }
            pCameraController->customShot.fLookUpOffset = finalLink->fLookUpOffset;
            pCameraController->customShot.fLookSideOffset = 0.0f;
            if (finalLink->nFromPoint == CAMPOINT_GOLFER_AXIS_Z
                || finalLink->nToPoint == CAMPOINT_GOLFER_AXIS_Z) {
                pCameraController->customShot.fSideOffset = finalLink->fDist;
                pCameraController->customShot.fDist = -finalLink->fSideOffset;
            } else {
                pCameraController->customShot.fDist = finalLink->fDist;
                pCameraController->customShot.fSideOffset = finalLink->fSideOffset;
            }
        } else {
            pCameraController->customShot.fLookUpOffset = 0.0f;
            pCameraController->customShot.fLookSideOffset = 0.0f;
            pCameraController->customShot.fDist = 0.0f;
            pCameraController->customShot.fSideOffset = 0.0f;
        }
        fBaseHeight = pTerrainGameData->pin[Game_CurrentPinSet()].y;
        if (fBaseHeight <= fStartGroundHeight) {
            fBaseHeight = fStartGroundHeight;
        }
        pCameraController->customShot.fMinHeight = gpCamTuning->fGroundClearance + fBaseHeight;
        vec4flt_Copy3(pCameraOrigin, pCameraController->customShot.vLook);
        pCameraController->script.pShot = NULL;
        pCameraController->script.fModeProgress = -1.0f;
        pCameraController->script.fModeMeasure = 100000000.0f;
        if (GOLFERSTATE_GetCurrentState(ePlayerID) != GS_SHOT_SETUP) {
            LLMath_Subtract3(pCameraLookPoint, pCameraOrigin, originToLook);
            if (originToLook[0] != 0.0f || originToLook[1] != 0.0f || originToLook[2] != 0.0f) {
                LLMath_Normalize3(originToLook, originToLook);
            }
            LLMath_Subtract3(targetPos, pCameraOrigin, originToTarget);
            originToTargetDist = Math_Sqrt(LLMath_LengthSquared3(originToTarget));
            Vec3_Scale(originToTargetDist, originToLook, originToLook);
            LLMath_Add3(pCameraOrigin, originToLook, pCameraLookPoint);
        }
        EVENT_Trigger(ePlayerID, kEventID_StartCameraZoom, NULL, -1);
        vec4flt_Copy3(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(
                                gPlayers[ePlayerID].viewControllerID[0]))->mViewToWorld[0],
                      pCameraController->vSide);
    }
}

// The green zoom-to-aim camera's frame: as GolfCamera_ProcessZoomToAimCamera, without the wait and with the
// tuning's fGreenZoom values. It rises to fGreenZoomHeight over customShot.fMinHeight, or as high as it
// takes for the lens to take in the pin (at most 20 from the aim). vSide trails the view's side, and once
// there the side of the line from Player.Pos to the aim.
void GolfCamera_ProcessGreenZoomToAimCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 position[4];
    f32 endPosition[4];
    f32 playerToEndPos[4];
    f32 posToCam[4];
    f32 targetPos[4];
    f32 origCamToEnd[4];
    f32 oldCameraPos[4];
    f32 startingPosition[4];
    f32 cupToAim[4];
    f32 playerToAim[4];
    f32 desiredSide[4];
    u8 raisedOffGround;
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    TGD_TerrainInfo* pTerrainGameData;
    CA_SCamera* pCam;
    u8 zoomDone;
    int currentCup;
    f32 curDist;
    f32 totalDist;
    f32 zoomSpeed;
    f32 fBaseSpeed;
    f32 zoomAmount;
    f32 idealZoomSpeed;
    f32 camToPosDist;
    f32 easeOut;
    f32 cupToAimDist;
    f32 cupAndAimHeight;
    f32 blurAmount;
    f32 heightDiff;
    f32 aimLag;
    f32 fZoomHeight;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    zoomDone = 0;
    if (gSession.nPaused == 0) {
        LLMath_CopyVec(gPlayers[ePlayerID].bouncePos, targetPos);
        vec4flt_Copy3(pCameraOrigin, oldCameraPos);
        GolfCamera_ZoomCamGetStartAndEndVecs(pCameraController, ePlayerID, pCameraOrigin, startingPosition,
                                             endPosition);
        pTerrainGameData = Ter_GetTGD();
        fBaseSpeed = gpCamTuning->fGreenZoomSpeed;
        easeOut = gpCamTuning->fGreenZoomRampDist;
        // level distances to the goal: from the camera, the start position and where the camera set off
        LLMath_Subtract3(endPosition, pCameraOrigin, position);
        position[1] = 0.0f;
        curDist = Math_Sqrt(LLMath_LengthSquared3(position));
        LLMath_Subtract3(endPosition, startingPosition, playerToEndPos);
        playerToEndPos[1] = 0.0f;
        totalDist = Math_Sqrt(LLMath_LengthSquared3(playerToEndPos));
        LLMath_Subtract3(endPosition, pCameraController->customShot.vLook, origCamToEnd);
        origCamToEnd[1] = 0.0f;
        camToPosDist = Math_Sqrt(LLMath_LengthSquared3(origCamToEnd));
        if (totalDist < camToPosDist) {
            totalDist = camToPosDist;
        }
        fZoomHeight = gpCamTuning->fGreenZoomHeight;
        pCam =
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0]));
        fZoomHeight *= 1.0f / Camera_GetLensFovScale(pCam);
        // high enough to see the pin (up to 20 from the target) through the lens
        currentCup = Game_CurrentPinSet();
        LLMath_Subtract3(&pTerrainGameData->pin[currentCup].x, targetPos, cupToAim);
        cupToAim[1] = 0.0f;
        cupToAimDist = Math_Sqrt(LLMath_LengthSquared3(cupToAim));
        cupToAimDist += 1.5f;
        cupToAimDist = (cupToAimDist < 0.0f) ? 0.0f : ((cupToAimDist > 20.0f) ? 20.0f : cupToAimDist);
        cupAndAimHeight = cupToAimDist / Math_Tan(CA_fGetCameraFieldOfView(pCam) / 2.0f);
        if (cupAndAimHeight > fZoomHeight) {
            fZoomHeight = cupAndAimHeight;
        }
        if (pCameraController->script.fModeProgress >= 1.0f) {
            LLMath_Subtract3(endPosition, pCameraOrigin, posToCam);
            posToCam[1] = 0.0f;
            camToPosDist = Math_Sqrt(LLMath_LengthSquared3(posToCam));
            if (posToCam[0] != 0.0f || posToCam[1] != 0.0f || posToCam[2] != 0.0f) {
                LLMath_Normalize3(posToCam, posToCam);
            }
            camToPosDist /= gpCamTuning->fGreenZoomLag;
            Vec3_Scale(camToPosDist, posToCam, posToCam);
            LLMath_Add3(pCameraOrigin, posToCam, pCameraOrigin);
            if (pCameraOrigin[1] < pCameraController->customShot.fMinHeight + fZoomHeight) {
                pCameraOrigin[1] += gpCamTuning->fGreenZoomHeightStep;
                if (pCameraOrigin[1] > pCameraController->customShot.fMinHeight + fZoomHeight) {
                    pCameraOrigin[1] = pCameraController->customShot.fMinHeight + fZoomHeight;
                }
            } else if (pCameraOrigin[1] > pCameraController->customShot.fMinHeight + fZoomHeight) {
                pCameraOrigin[1] -= gpCamTuning->fGreenZoomHeightStep;
                if (pCameraOrigin[1] < pCameraController->customShot.fMinHeight + fZoomHeight) {
                    pCameraOrigin[1] = pCameraController->customShot.fMinHeight + fZoomHeight;
                }
            }
        } else if (curDist > gpCamTuning->fZoomArriveDist
                   && LLMath_DotProduct3(position, playerToEndPos) > 0.0f) {
            // still short of the goal: faster the further it is
            if (curDist < 1.0f) {
                idealZoomSpeed = fBaseSpeed;
            } else {
                idealZoomSpeed = fBaseSpeed * (f32)Math_Sqrt(curDist);
            }
            zoomSpeed = idealZoomSpeed;
            if (curDist > pCameraController->script.fModeMeasure) {
                zoomSpeed = idealZoomSpeed + (curDist - pCameraController->script.fModeMeasure);
                pCameraController->script.fModeMeasure = pCameraController->script.fModeMeasure - 0.3f;
            } else {
                pCameraController->script.fModeMeasure = curDist;
            }
            if (totalDist - curDist < easeOut) {
                zoomSpeed *= (totalDist - curDist) / easeOut;
                if (zoomSpeed < fBaseSpeed) {
                    zoomSpeed = fBaseSpeed - (fBaseSpeed - zoomSpeed);
                }
                if (zoomSpeed < 0.5f) {
                    zoomSpeed = 0.5f;
                }
            }
            zoomAmount = zoomSpeed * gSession.fFrameTime;
            if (curDist - zoomAmount < 0.0f) {
                zoomAmount = curDist;
                zoomDone = 1;
            } else if (curDist - zoomAmount < gpCamTuning->fZoomArriveDist) {
                zoomDone = 1;
            }
            if (position[0] != 0.0f || position[1] != 0.0f || position[2] != 0.0f) {
                LLMath_Normalize3(position, position);
            }
            Vec3_Scale(zoomAmount, position, position);
            LLMath_Add3(position, pCameraOrigin, pCameraOrigin);
            blurAmount = gpCamTuning->fZoomBlur * (1.0f - fBaseSpeed / zoomSpeed);
            if (blurAmount < 0.0f) {
                blurAmount = 0.0f;
            }
            if (gSession.nPaused == 0) {
                PostFx_SetBlur(1, ViewController_GetCurrentViewControllerID(), 0.0f, blurAmount);
            }
            if (zoomDone) {
                EVENT_Trigger(ePlayerID, kEventID_EndCameraZoom, NULL, -1);
                pCameraController->script.fModeProgress = 1.0f;
            } else {
                pCameraController->script.fModeProgress = 1.0f - curDist / totalDist;
            }
            heightDiff = fZoomHeight
                    + (pCameraController->customShot.fMinHeight - pCameraController->customShot.vLook[1]);
            heightDiff *= 1.0f - curDist / totalDist;
            pCameraOrigin[1] = pCameraController->customShot.vLook[1] + heightDiff;
        } else {
            EVENT_Trigger(ePlayerID, kEventID_EndCameraZoom, NULL, -1);
            pCameraController->script.fModeProgress = 1.0f;
        }
        raisedOffGround = 0;
        if ((CamScript_KeepAboveGround(ePlayerID, pCameraOrigin, oldCameraPos, 1, NULL, NULL,
                                       &raisedOffGround, gpCamTuning->fGroundClearance) || raisedOffGround)
            && pCameraController->script.fModeProgress < 0.0f) {
            pCameraController->script.fModeProgress = 0.0f;
        }
        aimLag = gpCamTuning->fGreenZoomLag;
        if (pCameraController->customShot.fLookUpOffset >= 0.0f) {
            pCameraController->customShot.fLookUpOffset -= gpCamTuning->fGreenZoomLookDrop;
        }
        CameraScript_LagAimMarker(ePlayerID, pCameraLookPoint, pCameraOrigin, &pCameraController->customShot,
                                  0, 0, aimLag, 0.0f, gpCamTuning->fAimMarkerHeightShare);
        if (pCameraController->script.fModeProgress < 1.0f) {
            LLMath_Subtract3(pCameraLookPoint, pCameraOrigin, playerToAim);
            desiredSide[0] = playerToAim[2];
            desiredSide[1] = 0.0f;
            desiredSide[2] = -playerToAim[0];
        } else {
            LLMath_Subtract3(targetPos, gPlayers[ePlayerID].Pos, playerToAim);
            desiredSide[0] = playerToAim[2];
            desiredSide[1] = 0.0f;
            desiredSide[2] = -playerToAim[0];
        }
        CameraController_LagSideVector(pCameraController->vSide, desiredSide, pCameraController->vSide);
    }
}

// The steep slope camera (moved to where the slope does not hide the aim): with a shot running, it is
// placed (GolfCamera_ComputeSteepSlopeCamVectors) and kept in customShot as "STEEPSLOPE CAM", with no shot
// running.
void GolfCamera_InitSteepSlopeCamera(CameraController_t* pCameraController, int ePlayerID) {
    if (pCameraController->script.pShot != NULL) {
        GolfCamera_ComputeSteepSlopeCamVectors(pCameraController, ePlayerID);
        pCameraController->script.pShot = NULL;
        CameraScript_RecordCurrentCam(&pCameraController->customShot, pCameraController->vOrigin,
                                      pCameraController->vLookPoint, ePlayerID, &pCameraController->script,
                                      0);
        strcpy(pCameraController->customShot.szName, "STEEPSLOPE CAM");
    }
}

// The steep slope camera's frame: places it again and runs the script.
void GolfCamera_ProcessSteepSlopeCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    GolfCamera_ComputeSteepSlopeCamVectors(pCameraController, ePlayerID);
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                        &pCameraController->customShot, 0, gSession.fFrameTime);
}

// The elevator camera: with a shot running, the camera blends up by the course's fElevatorHeight to a shot
// of the aim, kept in customShot as "ELEVATOR CAM".
void GolfCamera_InitElevatorCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    if (pCameraController->script.pShot != NULL) {
        CameraScript_RecordCurrentCam(&pCameraController->customShot, pCameraOrigin, pCameraLookPoint,
                                      ePlayerID, &pCameraController->script, 0);
        strcpy(pCameraController->customShot.szName, "ELEVATOR CAM");
        pCameraController->customShot.vPos[1] += gpGolfCamManager->fElevatorHeight[Game_GetCourse()];
        pCameraController->customShot.nLookAtKind = CAMPOINT_AIM;
        CameraScript_InterpToNewScript(&pCameraController->script, &pCameraController->customShot, ePlayerID,
                                       pCameraOrigin, pCameraLookPoint, CAMINTERP_LERP_FIXED_TARGET,
                                       gpCamTuning->fElevatorBlendTime, 100.0f, CAMEVENT_NONE, 0.0f);
    }
}

// The elevator camera's frame: runs the script.
void GolfCamera_ProcessElevatorCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                        &pCameraController->customShot, 0, gSession.fFrameTime);
}

// The ball-placement camera: a 60-degree lens, with no shot or sequence. script.nModeStep 0 has the first
// frame put the camera in place at once.
void GolfCamera_InitPlaceBallCamera(CameraController_t* pCameraController, int ePlayerID) {
    CameraController_GetCameraOrigin(pCameraController);
    CameraController_GetCameraLookPoint(pCameraController);
    CA_vSetCameraFieldOfView(
            RC_spGetRenderCtxCamera(ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                             DEG(60.0f));
    pCameraController->script.nModeStep = 0;
    pCameraController->pSequence = NULL;
    pCameraController->script.pShot = NULL;
}

// The ball-placement camera's frame: 10 from the placement spot, 20 degrees up, behind it along BProtation,
// and looking at it. Where the ball can be placed the camera's height is over the higher of the ground
// under it and the spot; elsewhere that base steps 0.1 a frame towards the spot's height, or to the ground
// under the camera when that is higher, and stops once past both the tee's and the pin's height. The camera
// eases to its height, except that it jumps up when the ground is in the way. The look point's height eases
// too, at most 5 below the camera.
void GolfCamera_ProcessPlaceBallCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 origCamPos[4];
    f32 camPos1[4];
    f32 collisionPoint[4];
    f32 surfaceNormal[4];
    const TGD_MaterialInfo* pSurface;
    f32 actualTerrainHeight;
    const TGD_MaterialInfo* pSurfaceInfo;
    TGD_ObjectInstanceInfo* pSurfaceObject;
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    TGD_TerrainInfo* pTerrainGameData;
    int currentCup;
    f32 newHeight;
    f32 heightDiff;
    f32 hgt;
    f32 dis;
    f32 sinp;
    f32 cosp;
    f32 fBackX;
    f32 fBackZ;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    pTerrainGameData = Ter_GetTGD();
    if (pTerrainGameData != NULL) {
        vec4flt_Copy3(pCameraOrigin, origCamPos);
        currentCup = Game_CurrentPinSet();
        if (gSession.nPaused == 0) {
            CamScript_Fade(&pCameraController->script, gSession.fFrameTime);
            pCameraController->script.fFadeTime += gSession.fFrameTime;
        }
        if (gSession.fFrameTime != 0.0f) {
            sinp = sinf(20.0f * PI / 180.0f);   // 20 degrees up
            cosp = cosf(20.0f * PI / 180.0f);
            hgt = 10.0f * sinp;
            dis = 10.0f * cosp;
            sinp = sinf(gPlayers[ePlayerID].BProtation);
            cosp = cosf(gPlayers[ePlayerID].BProtation);
            fBackX = dis * -sinp;
            fBackZ = dis * cosp;
            pCameraOrigin[0] = fBackX + gPlayers[ePlayerID].BPtargetPos[0];
            pCameraOrigin[2] = fBackZ + gPlayers[ePlayerID].BPtargetPos[2];
            newHeight = CamScript_GuessBestPlayableHeight(pCameraOrigin, &pSurface);
            if (newHeight < TER_MIN_GROUND_HEIGHT) {
                newHeight = gPlayers[ePlayerID].BPtargetPos[1];
            }
            if (pCameraController->script.nModeStep == 0) {
                pCameraController->script.fGroundHeight = newHeight;
            } else if (gPlayers[ePlayerID].BPtargetFlags & BPTARGET_CAN_PLACE) {
                if (pCameraController->script.fGroundHeight > gPlayers[ePlayerID].BPtargetPos[1]) {
                    if (gPlayers[ePlayerID].BPtargetPos[1] > newHeight) {
                        pCameraController->script.fGroundHeight = gPlayers[ePlayerID].BPtargetPos[1];
                    } else {
                        pCameraController->script.fGroundHeight = newHeight;
                    }
                } else if (pCameraController->script.fGroundHeight < gPlayers[ePlayerID].BPtargetPos[1]) {
                    if (gPlayers[ePlayerID].BPtargetPos[1] > newHeight) {
                        pCameraController->script.fGroundHeight = gPlayers[ePlayerID].BPtargetPos[1];
                    } else {
                        pCameraController->script.fGroundHeight = newHeight;
                    }
                }
                newHeight = pCameraController->script.fGroundHeight;
            } else {
                if (pCameraController->script.fGroundHeight < gPlayers[ePlayerID].BPtargetPos[1]) {
                    if (pCameraController->script.fGroundHeight
                            < pTerrainGameData->tee[gSession.nTeeSet[ePlayerID]].y + 0.1f
                        || pCameraController->script.fGroundHeight < pTerrainGameData->pin[currentCup].y
                        + 0.1f) {
                        if (pCameraController->script.fGroundHeight > newHeight) {
                            newHeight = 0.1f + pCameraController->script.fGroundHeight;
                        }
                        pCameraController->script.fGroundHeight = newHeight;
                    }
                } else {
                    if (pCameraController->script.fGroundHeight
                            > pTerrainGameData->tee[gSession.nTeeSet[ePlayerID]].y - 0.1f
                        || pCameraController->script.fGroundHeight > pTerrainGameData->pin[currentCup].y
                        - 0.1f) {
                        if (pCameraController->script.fGroundHeight > newHeight) {
                            newHeight = pCameraController->script.fGroundHeight - 0.1f;
                        }
                        pCameraController->script.fGroundHeight = newHeight;
                    }
                }
                newHeight = pCameraController->script.fGroundHeight;
            }
            if (newHeight < TER_MIN_GROUND_HEIGHT) {
                newHeight = 0.0f;
            }
            if (pCameraController->script.nModeStep != 0) {
                hgt += newHeight;
                camPos1[0] = pCameraOrigin[0];
                camPos1[2] = pCameraOrigin[2];
                camPos1[1] = hgt;
                if (hgt > pCameraOrigin[1]) {
                    if (Ter_CheckForGroundCollision(pTerrainGameData, camPos1, pCameraOrigin, collisionPoint,
                                                    surfaceNormal, &pSurfaceInfo, &pSurfaceObject)) {
                        pCameraOrigin[1] = hgt;
                        pCameraController->script.fGroundHeight = newHeight;
                    } else {
                        heightDiff = hgt;
                        heightDiff -= pCameraOrigin[1];
                        pCameraOrigin[1] += (1.0f - gpCamTuning->fHeightKeepShare) * heightDiff;
                    }
                } else {
                    pCameraOrigin[1] += (1.0f - gpCamTuning->fHeightKeepShare) * (hgt - pCameraOrigin[1]);
                }
            } else {
                pCameraOrigin[1] = hgt + newHeight;
            }
            if (pCameraController->script.nModeStep != 0) {
                CamScript_KeepAboveGround(ePlayerID, pCameraOrigin, origCamPos, 1, NULL, &actualTerrainHeight,
                                          NULL, 0.2f + gpCamTuning->fGroundClearance);
            }
            pCameraLookPoint[0] = gPlayers[ePlayerID].BPtargetPos[0];
            pCameraLookPoint[2] = gPlayers[ePlayerID].BPtargetPos[2];
            newHeight = gPlayers[ePlayerID].BPtargetPos[1];
            if (newHeight < TER_MIN_GROUND_HEIGHT) {
                newHeight = 0.0f;
            }
            if (pCameraController->script.nModeStep != 0) {
                heightDiff = newHeight;
                heightDiff -= pCameraLookPoint[1];
                pCameraLookPoint[1] += (1.0f - gpCamTuning->fHeightKeepShare) * heightDiff;
                if (pCameraOrigin[1] - pCameraLookPoint[1] > 5.0f) {
                    pCameraLookPoint[1] = pCameraOrigin[1] - 5.0f;
                }
            } else {
                pCameraLookPoint[1] = newHeight;
            }
            if (pCameraController->script.nModeStep == 0) {
                pCameraController->script.nModeStep = 1;
            }
        }
    }
}

// Speed golf's run to the ball: a 60-degree lens, with no shot or sequence.
void GolfCamera_InitSpeedGolfRunCamera(CameraController_t* pCameraController, int ePlayerID) {
    CameraController_GetCameraOrigin(pCameraController);
    CameraController_GetCameraLookPoint(pCameraController);
    CA_vSetCameraFieldOfView(
            RC_spGetRenderCtxCamera(ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                             DEG(60.0f));
    pCameraController->script.nModeStep = 0;
    pCameraController->script.pShot = NULL;
    pCameraController->pSequence = NULL;
}

// Speed golf's run camera, per player.
f32 gSpeedGolfRunCamBob[NUM_PLAYER_SLOTS] = {0};        // the bob's place in its cycle, 0..16
f32 gSpeedGolfRunCamSway[NUM_PLAYER_SLOTS] = {8.0f, 8.0f, 8.0f, 8.0f};      // the sway's, 0..16
f32 gSpeedGolfRunCamEyeHeight[NUM_PLAYER_SLOTS] = {1.0f, 1.0f, 1.0f, 1.0f}; // the eye's: 1 up, 0 in water
s32 gSpeedGolfRunCamSwaySide[NUM_PLAYER_SLOTS] = {0};   // the side the sway is on
s32 gSpeedGolfRunCamRumble[NUM_PLAYER_SLOTS] = {0};     // the step's rumble: frames since it started (stopped
                                                        // at 2), -1 armed for the next step

// The level axes GolfCamera_ZoomCamGetStartAndEndVecs works with.
f32 gGolfCamAxisX[4] = {1.0f, 0.0f, 0.0f, 0.0f};
f32 gGolfCamAxisZ[4] = {0.0f, 0.0f, 1.0f, 0.0f};

// Speed golf's run, in first person: the eye is 1.4 over the runner (BPtargetPos), going down to 0.1 over
// him in water, and looks along BProtation, tilted by the C stick (BProtationX). It bobs and sways as he
// covers ground (three times vMoveStep), with a short rumble at each step for a human player.
void GolfCamera_ProcessSpeedGolfRunCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 origCamPos[4];
    f32 actualTerrainHeight;
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    const TGD_MaterialInfo* pSurface;
    u32 uLieClass;
    f32 hgt;
    f32 dis;
    f32 sinp;
    f32 cosp;
    f32 fBackX;
    f32 fBackZ;
    f32 fStep;
    f32 fSway;
    f32 newHeight;
    f32 fCamDist = 10.0f;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    if (Ter_GetTGD() != NULL) {
        vec4flt_Copy3(pCameraOrigin, origCamPos);
        Game_CurrentPinSet();
        if (gSession.nPaused == 0) {
            CamScript_Fade(&pCameraController->script, gSession.fFrameTime);
            pCameraController->script.fFadeTime += gSession.fFrameTime;
        }
        if (gSession.fFrameTime != 0.0f) {
            hgt = fCamDist * sinf(20.0f * PI / 180.0f);     // the ball-placement camera's height; not used
            dis = fCamDist * cosf(20.0f * PI / 180.0f);
            sinp = sinf(gPlayers[ePlayerID].BProtation);
            cosp = cosf(gPlayers[ePlayerID].BProtation);
            fBackX = dis * -sinp;
            fBackZ = dis * cosp;
            pCameraOrigin[0] = gPlayers[ePlayerID].BPtargetPos[0];
            pCameraOrigin[2] = gPlayers[ePlayerID].BPtargetPos[2];
            pCameraOrigin[1] = (1.4f + gPlayers[ePlayerID].BPtargetPos[1])
                    * gSpeedGolfRunCamEyeHeight[ePlayerID] + (0.1f + gPlayers[ePlayerID].BPtargetPos[1])
                    * (1.0f - gSpeedGolfRunCamEyeHeight[ePlayerID]);
            CamScript_KeepAboveGround(ePlayerID, pCameraOrigin, origCamPos, 1, NULL, &actualTerrainHeight,
                                      NULL, gpCamTuning->fGroundClearance);
            pSurface = Ter_GetSupportingWorldMaterial(gPlayers[ePlayerID].ball.pCourse, pCameraOrigin);
            if (pSurface != NULL) {
                uLieClass = pSurface->lieID;
            } else {
                uLieClass = SURFCLASS_NONE_e;
            }
            if (uLieClass == SURFCLASS_WATER_e || uLieClass == SURFCLASS_WATER_OOB_e) {
                gSpeedGolfRunCamEyeHeight[ePlayerID] -= 0.1f;
            } else {
                gSpeedGolfRunCamEyeHeight[ePlayerID] += 0.1f;
            }
            if (gSpeedGolfRunCamEyeHeight[ePlayerID] > 1.0f) {
                gSpeedGolfRunCamEyeHeight[ePlayerID] = 1.0f;
            } else if (gSpeedGolfRunCamEyeHeight[ePlayerID] < 0.0f) {
                gSpeedGolfRunCamEyeHeight[ePlayerID] = 0.0f;
            }
            if (gSpeedGolfRunCamRumble[ePlayerID] >= 0) {
                gSpeedGolfRunCamRumble[ePlayerID]++;
            }
            if ((gSpeedGolfRunCamRumble[ePlayerID] >= 2 || gSpeedGolfRunCamRumble[ePlayerID] < 0)
                && !PLR_IsAIPlayer(ePlayerID)) {
                Input_vVibrateBuzz(gPlayers[ePlayerID].Controller, 0);
            }
            if (uLieClass != SURFCLASS_WATER_e) {
                fStep =
                        (f32)Math_Sqrt((f32)(pow(3.0f * gPlayers[ePlayerID].vMoveStep[2], 2.0)
                                             + pow(3.0f * gPlayers[ePlayerID].vMoveStep[0], 2.0)))
                        / (FRAME_RATE / 60.0f);
                gSpeedGolfRunCamBob[ePlayerID] += fStep;
                gSpeedGolfRunCamSway[ePlayerID] += fStep;
                if (gSpeedGolfRunCamBob[ePlayerID] > 16.0f) {
                    gSpeedGolfRunCamBob[ePlayerID] -= 16.0f;
                }
                if (gSpeedGolfRunCamBob[ePlayerID] < 8.0f) {
                    pCameraOrigin[1] += gSpeedGolfRunCamBob[ePlayerID] / 16.0f;
                    if (gSpeedGolfRunCamBob[ePlayerID] < 3.0f && !PLR_IsAIPlayer(ePlayerID)) {
                        gSpeedGolfRunCamRumble[ePlayerID] = -1;
                    }
                } else {
                    pCameraOrigin[1] += 0.5f - (gSpeedGolfRunCamBob[ePlayerID] - 8.0f) / 16.0f;
                    if (gSpeedGolfRunCamBob[ePlayerID] > 14.0f && fStep > 0.1f
                        && gSpeedGolfRunCamRumble[ePlayerID] == -1 && !PLR_IsAIPlayer(ePlayerID)) {
                        Input_vVibrateBuzz(gPlayers[ePlayerID].Controller, 1);
                        gSpeedGolfRunCamRumble[ePlayerID] = 0;
                    }
                }
                if (gSpeedGolfRunCamSway[ePlayerID] > 16.0f) {
                    gSpeedGolfRunCamSway[ePlayerID] -= 16.0f;
                    gSpeedGolfRunCamSwaySide[ePlayerID] ^= 1;
                }
                if (gSpeedGolfRunCamSwaySide[ePlayerID] == 0) {
                    if (gSpeedGolfRunCamSway[ePlayerID] < 8.0f) {
                        fSway = 0.7f * (gSpeedGolfRunCamSway[ePlayerID] / 16.0f);
                    } else {
                        fSway = 0.7f * (0.5f - (gSpeedGolfRunCamSway[ePlayerID] - 8.0f) / 16.0f);
                    }
                } else {
                    if (gSpeedGolfRunCamSway[ePlayerID] < 8.0f) {
                        fSway = 0.7f * -(gSpeedGolfRunCamSway[ePlayerID] / 16.0f);
                    } else {
                        fSway = 0.7f * -(0.5f - (gSpeedGolfRunCamSway[ePlayerID] - 8.0f) / 16.0f);
                    }
                }
                pCameraOrigin[0] += fSway * cosp;
                pCameraOrigin[2] += fSway * sinp;
            }
            if (pCameraController->script.nModeStep != 0) {
                CamScript_KeepAboveGround(ePlayerID, pCameraOrigin, origCamPos, 1, NULL, &actualTerrainHeight,
                                          NULL, gpCamTuning->fGroundClearance);
            }
            pCameraLookPoint[0] = gPlayers[ePlayerID].BPtargetPos[0];
            pCameraLookPoint[2] = gPlayers[ePlayerID].BPtargetPos[2];
            newHeight = gPlayers[ePlayerID].BPtargetPos[1];
            if (newHeight < pCameraOrigin[1] - 5.0f) {
                newHeight = pCameraOrigin[1] - 5.0f;
            }
            if (newHeight < TER_MIN_GROUND_HEIGHT) {
                newHeight = 0.0f;
            }
            if (pCameraController->script.nModeStep != 0) {
                if (newHeight - pCameraLookPoint[1] < -5.0f) {
                    pCameraLookPoint[1] = 5.0f + newHeight;
                }
                pCameraLookPoint[1] = newHeight - gpCamTuning->fHeightKeepShare
                        * (newHeight - pCameraLookPoint[1]);
            } else {
                pCameraLookPoint[1] = newHeight;
            }
            // the height just worked out is not used
            pCameraLookPoint[1] = (4.0f * gPlayers[ePlayerID].BProtationX + pCameraOrigin[1])
                    * gSpeedGolfRunCamEyeHeight[ePlayerID]
                    + (2.0f + pCameraOrigin[1] + gPlayers[ePlayerID].BProtationX)
                    * (1.0f - gSpeedGolfRunCamEyeHeight[ePlayerID]);
            pCameraLookPoint[0] = pCameraOrigin[0] - fBackX / 3.0f;
            pCameraLookPoint[2] = pCameraOrigin[2] - fBackZ / 3.0f;
            if (pCameraController->script.nModeStep == 0) {
                pCameraController->script.nModeStep = 1;
            }
        }
    }
}

// The green camera: turns between the ball and the pin (kept in script.vCamPos and vNextCamPos) with a
// 30-degree lens. script.fCamTime is where it is on its turn: 2, behind the pin, with
// INPUT_GREEN_MORPH_FROM_PIN held, else 0, behind the ball. What it sees is not scaled yet (vViewScale).
// The camera's own place and a point 1 along its look are kept for a move in (vGreenStartPos,
// vGreenStartLook), but customShot.fMaxHeight, the share of that move made, starts at 1.
void GolfCamera_InitGreenCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 xLook[4];
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    TGD_TerrainInfo* pTerrainGameData;
    int currentCup;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    pTerrainGameData = Ter_GetTGD();
    if (pTerrainGameData != NULL) {
        pCameraController->vViewScale[0] = 1.0f;
        pCameraController->vViewScale[1] = 1.0f;
        pCameraController->vViewScale[2] = 1.0f;
        if (Input_ReadControlPad(gPlayers[ePlayerID].Controller) & Input_uiMap(INPUT_GREEN_MORPH_FROM_PIN,
                                                                               1)) {
            pCameraController->script.fCamTime = 2.0f;
        } else {
            pCameraController->script.fCamTime = 0.0f;
        }
        currentCup = Game_CurrentPinSet();
        LLMath_CopyVec(pCameraOrigin, pCameraController->vGreenStartPos);
        LLMath_Subtract3(pCameraLookPoint, pCameraOrigin, xLook);
        if (xLook[0] != 0.0f || xLook[1] != 0.0f || xLook[2] != 0.0f) {
            LLMath_Normalize3(xLook, xLook);
        }
        LLMath_Add3(pCameraOrigin, xLook, xLook);
        LLMath_CopyVec(xLook, pCameraController->vGreenStartLook);
        LLMath_CopyVec(gPlayers[ePlayerID].ball.vPos, pCameraController->script.vCamPos);
        LLMath_CopyVec(&pTerrainGameData->pin[currentCup].x, pCameraController->script.vNextCamPos);
        pCameraController->customShot.fMaxHeight = 1.0f;
        pCameraController->customShot.fMinHeight = gPlayers[ePlayerID].ball.vPos[1];
        pCameraController->script.pShot = NULL;
        pCameraController->script.pNextShot = NULL;
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                                 DEG(30.0f));
    }
}

// The green camera's frame. Holding INPUT_GREEN_MORPH or INPUT_GREEN_MORPH_FROM_PIN stretches what it sees
// upward (vViewScale[1], up to the tuning's fGreenCamMaxScale) so that the green's slopes show, and letting
// go takes it back. The INPUT_GREEN_ORBIT_ buttons turn the camera round (script.fCamTime, -2 to 2): behind
// the ball and behind the pin on an arc, from one to the other past the side. It stays over the ground and
// the ball. Were customShot.fMaxHeight under 1, the camera would still be moving in from where it started.
void GolfCamera_ProcessGreenCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 origCamPos[4];
    f32 pt1[4];
    f32 pt2[4];
    f32 terrainHeight;
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    f32* endPoint;
    f32* startPoint;
    f32 fParam;
    f32 lookHeightAdjust;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    vec4flt_Copy3(pCameraOrigin, origCamPos);
    if (pCameraController->customShot.fMaxHeight < 1.0f) {
        pCameraController->vViewScale[1] = 1.001f;
        if ((Input_ReadControlPad(gPlayers[ePlayerID].Controller) & Input_uiMap(INPUT_GREEN_MORPH, 1))
            || (Input_ReadControlPad(gPlayers[ePlayerID].Controller) & Input_uiMap(INPUT_GREEN_MORPH_FROM_PIN,
                                                                                   1))) {
            pCameraController->customShot.fMaxHeight += gpCamTuning->fGreenCamMoveInSpeed
                    * gSession.fFrameTime;
        } else {
            pCameraController->customShot.fMaxHeight -= gpCamTuning->fGreenCamMoveInSpeed
                    * gSession.fFrameTime;
            if (pCameraController->customShot.fMaxHeight <= 0.0f) {
                pCameraController->customShot.fMaxHeight = 0.0f;
                pCameraController->vViewScale[1] = 1.0f;
            }
        }
        PostFx_SetScreenDimmingPercentage(gPlayers[ePlayerID].viewControllerID[0],
                                          pCameraController->customShot.fMaxHeight);
    } else {
        if ((Input_ReadControlPad(gPlayers[ePlayerID].Controller) & Input_uiMap(INPUT_GREEN_MORPH, 1))
            || (Input_ReadControlPad(gPlayers[ePlayerID].Controller) & Input_uiMap(INPUT_GREEN_MORPH_FROM_PIN,
                                                                                   1))) {
            if (pCameraController->vViewScale[1] + gpCamTuning->fGreenCamScaleSpeed * gSession.fFrameTime
                    < gpCamTuning->fGreenCamMaxScale) {
                pCameraController->vViewScale[1] += gpCamTuning->fGreenCamScaleSpeed * gSession.fFrameTime;
            }
        } else {
            pCameraController->vViewScale[1] -= gpCamTuning->fGreenCamScaleSpeed * gSession.fFrameTime;
            if (pCameraController->vViewScale[1] < 1.0f) {
                pCameraController->vViewScale[1] = 1.0f;
            }
        }
        PostFx_SetScreenDimmingPercentage(gPlayers[ePlayerID].viewControllerID[0], 1.0f);
    }
    if (Input_ReadControlPad(gPlayers[ePlayerID].Controller) & Input_uiMap(INPUT_GREEN_ORBIT_PLUS, 1)) {
        pCameraController->script.fCamTime += gpCamTuning->fGreenCamOrbitSpeed * gSession.fFrameTime;
        if (pCameraController->script.fCamTime >= 2.0f) {
            pCameraController->script.fCamTime -= 4.0f;
        }
    } else if (Input_ReadControlPad(gPlayers[ePlayerID].Controller) & Input_uiMap(INPUT_GREEN_ORBIT_MINUS,
                                                                                  1)) {
        pCameraController->script.fCamTime -= gpCamTuning->fGreenCamOrbitSpeed * gSession.fFrameTime;
        if (pCameraController->script.fCamTime < -2.0f) {
            pCameraController->script.fCamTime = 4.0f + pCameraController->script.fCamTime;
        }
    }
    if (fabsf(pCameraController->script.fCamTime) > 0.5f
        && fabsf(pCameraController->script.fCamTime) <= 1.5f) {
        // between the two: the camera goes past the side, its aim along the line from the ball to the pin
        if (pCameraController->script.fCamTime > 0.0f) {
            fParam = -gpCamTuning->fGreenCamArcSide;
        } else {
            fParam = gpCamTuning->fGreenCamArcSide;
        }
        CamUtils_vGetPositionBetweenTwoPoints(pCameraController->script.vCamPos,
                                              pCameraController->script.vNextCamPos, 1, 1, pCameraOrigin,
                                              fabsf(pCameraController->script.fCamTime) - 0.5f, fParam);
        CamUtils_vGetPositionBetweenTwoPoints(pCameraController->script.vCamPos,
                                              pCameraController->script.vNextCamPos, 1, 1, pCameraLookPoint,
                                              fabsf(pCameraController->script.fCamTime) - 0.5f, 0.0f);
    } else {
        // behind the pin or behind the ball, looking at it
        if (fabsf(pCameraController->script.fCamTime) >= 1.5f) {
            startPoint = pCameraController->script.vCamPos;
            endPoint = pCameraController->script.vNextCamPos;
            fParam = 2.5f + pCameraController->script.fCamTime;
            if (fParam > 1.0f) {
                fParam -= 4.0f;
            }
        } else {
            startPoint = pCameraController->script.vNextCamPos;
            endPoint = pCameraController->script.vCamPos;
            fParam = 0.5f + pCameraController->script.fCamTime;
        }
        CamUtils_vGetPositionBetweenTwoPoints(startPoint, endPoint, 1, 1, pt1, 1.0f,
                                              -gpCamTuning->fGreenCamArcSide);
        CamUtils_vGetPositionBetweenTwoPoints(startPoint, endPoint, 1, 1, pt2, 1.0f,
                                              gpCamTuning->fGreenCamArcSide);
        CamUtils_vCalcArcPosition(pt1, pt2, endPoint, CAMERA_ARC_ANGLE_UP, pCameraOrigin, fParam);
        LLMath_CopyVec(endPoint, pCameraLookPoint);
    }
    CamScript_KeepAboveGround(ePlayerID, pCameraOrigin, origCamPos, 1, NULL, &terrainHeight, NULL,
                              gpCamTuning->fGreenCamClearance);
    if (pCameraOrigin[1] < pCameraController->customShot.fMinHeight + gpCamTuning->fGreenCamClearance) {
        pCameraOrigin[1] = pCameraController->customShot.fMinHeight + gpCamTuning->fGreenCamClearance;
    }
    lookHeightAdjust = gpCamTuning->fGreenCamAimRaise * (gpCamTuning->fGreenCamMaxScale - 1.0f);
    if (gpCamTuning->bGreenCamLevelAim) {
        pCameraLookPoint[1] = pCameraOrigin[1];
    } else {
        pCameraLookPoint[1] += lookHeightAdjust;
    }
    if (pCameraController->customShot.fMaxHeight < 1.0f) {
        CamUtils_vGetPositionBetweenTwoPoints(pCameraController->vGreenStartPos, pCameraController->vOrigin,
                                              1, 1, pCameraOrigin, pCameraController->customShot.fMaxHeight,
                                              0.0f);
        CamUtils_vGetPositionBetweenTwoPoints(pCameraController->vGreenStartLook,
                                              pCameraController->vLookPoint, 1, 1, pCameraLookPoint,
                                              pCameraController->customShot.fMaxHeight, 0.0f);
    }
    if (pCameraController->customShot.fMaxHeight >= 1.0f) {
        pCameraController->vViewOffset[0] = 0.0f;
        pCameraController->vViewOffset[1] = pCameraOrigin[1] - pCameraController->customShot.fMinHeight;
        pCameraController->vViewOffset[2] = 0.0f;
    }
}

// The putt preview's camera: looks at the pin through a 30-degree lens, with no shot.
void GolfCamera_InitGreenRollCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraLookPoint;
    TGD_TerrainInfo* pTerrainGameData;
    CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    pTerrainGameData = Ter_GetTGD();
    if (pTerrainGameData != NULL) {
        int currentCup = Game_CurrentPinSet();
        vec4flt_Copy3(&pTerrainGameData->pin[currentCup].x, pCameraLookPoint);
        pCameraController->script.pShot = NULL;
        pCameraController->script.pNextShot = NULL;
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                                 DEG(30.0f));
        pCameraController->script.fCamTime = 0.0f;
    }
}

// The putt preview's frame: the camera closes in on the ghost ball (estimatedBall) from the far side of it,
// as seen from the pin, and then stays over it, the tuning's fGreenRollHeight up. It starts fGreenRollDist
// out and takes fGreenRollTime, both less in proportion when the ball is nearer than that to the pin.
void GolfCamera_ProcessGreenRollCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 cupToBall[4];
    f32 playerToCup[4];
    f32 origCamPos[4];
    f32* pCameraOrigin;
    TGD_TerrainInfo* pTerrainGameData;
    int currentCup;
    f32 distToCup;
    f32 fMoveTime;
    f32 fStartDist;
    f32 fMoveLeft;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    CameraController_GetCameraLookPoint(pCameraController);
    pTerrainGameData = Ter_GetTGD();
    if (pTerrainGameData != NULL) {
        vec4flt_Copy3(pCameraOrigin, origCamPos);
        currentCup = Game_CurrentPinSet();
        LLMath_Subtract3(&pTerrainGameData->pin[currentCup].x, gPlayers[ePlayerID].Pos, playerToCup);
        playerToCup[1] = 0.0f;
        distToCup = Math_Sqrt(LLMath_LengthSquared3(playerToCup));
        if (distToCup < 0.1f) {
            distToCup = 0.1f;
        }
        if (distToCup < gpCamTuning->fGreenRollDist) {
            distToCup /= gpCamTuning->fGreenRollDist;
            fMoveTime = gpCamTuning->fGreenRollTime * distToCup;
            fStartDist = gpCamTuning->fGreenRollDist * distToCup;
        } else {
            fMoveTime = gpCamTuning->fGreenRollTime;
            fStartDist = gpCamTuning->fGreenRollDist;
        }
        if (pCameraController->script.fCamTime < fMoveTime) {
            LLMath_Subtract3(gPlayers[ePlayerID].estimatedBall.vPos, &pTerrainGameData->pin[currentCup].x,
                             cupToBall);
            cupToBall[1] = 0.0f;
            if (cupToBall[0] != 0.0f || cupToBall[1] != 0.0f || cupToBall[2] != 0.0f) {
                LLMath_Normalize3(cupToBall, cupToBall);
            }
            fMoveLeft = 1.0f - pCameraController->script.fCamTime / fMoveTime;
            Vec3_Scale(fStartDist * (fMoveLeft * fMoveLeft), cupToBall, cupToBall);
            LLMath_Add3(cupToBall, gPlayers[ePlayerID].estimatedBall.vPos, pCameraOrigin);
        } else {
            vec4flt_Copy3(gPlayers[ePlayerID].estimatedBall.vPos, pCameraOrigin);
        }
        pCameraOrigin[1] = gpCamTuning->fGreenRollHeight + gPlayers[ePlayerID].estimatedBall.vPos[1];
        CamScript_Fade(&pCameraController->script, gSession.fFrameTime);
        pCameraController->script.fFadeTime += gSession.fFrameTime;
        pCameraController->script.fCamTime += gSession.fFrameTime;
        CamScript_KeepAboveGround(ePlayerID, pCameraOrigin, origCamPos, 1, NULL, NULL, NULL,
                                  gpCamTuning->fGroundClearance);
    }
}

// The reverse putt view: a cut to a CAMSTATE_REVERSE_PUTT shot.
void GolfCamera_InitReversePuttCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    CameraChainLink* reverseLink;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    reverseLink = DynamicCam_ChooseScript(ePlayerID, CAMSTATE_REVERSE_PUTT, NULL);
    if (reverseLink != NULL) {
        CameraScript_InterpToNewScript(&pCameraController->script, reverseLink, ePlayerID, pCameraOrigin,
                                       pCameraLookPoint, CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
    }
}

// The reverse putt view's frame: runs the script.
void GolfCamera_ProcessReversePuttCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                        &pCameraController->customShot, 0, gSession.fFrameTime);
}

// The knee camera: blends down to half a yard over the ground at the ball, looking at the aim, with the
// current shot's lens. Nothing enters its golfer state (GS_KNEE_CAM).
void GolfCamera_InitKneeCamera(CameraController_t* pCameraController, int ePlayerID) {
    CameraController_GetCameraOrigin(pCameraController);
    CameraController_GetCameraLookPoint(pCameraController);
    pCameraController->customShot.pNext = NULL;
    pCameraController->customShot.fDist = 0.0f;
    pCameraController->customShot.fSideOffset = 0.0f;
    pCameraController->customShot.fMinHeight = 0.5f;
    pCameraController->customShot.fMaxHeight = 0.5f;
    pCameraController->customShot.fLookSideOffset = 0.0f;
    pCameraController->customShot.fLookUpOffset = 0.0f;
    pCameraController->customShot.fFovStart = pCameraController->script.pShot->fFovStart;
    pCameraController->customShot.fFovEnd = pCameraController->customShot.fFovStart;
    pCameraController->customShot.bShowGolfer = pCameraController->script.pShot->bShowGolfer;
    pCameraController->customShot.fUnread = 0.0f;
    pCameraController->customShot.bDynamic = 1;
    pCameraController->customShot.nInterpType = CAMINTERP_LERP_FIXED_TARGET;
    pCameraController->customShot.nLookAtKind = CAMPOINT_AIM;
    pCameraController->customShot.nFromPoint = CAMPOINT_BALL_SPOT;
    pCameraController->customShot.nToPoint = CAMPOINT_AIM;
    pCameraController->customShot.nTrackMode = CAMTRACK_OFFSET_FLAT;
    pCameraController->customShot.nHeightRef = CAMHEIGHT_NONE;
    pCameraController->script.pNextShot = &pCameraController->customShot;
    pCameraController->script.fCamTime = 0.0f;
    pCameraController->script.nInterpType = CAMINTERP_LERP_FIXED_TARGET;
    pCameraController->script.fInterpTime = 0.55f;
}

// The knee camera's frame: runs the script.
void GolfCamera_ProcessKneeCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                        &pCameraController->customShot, 0, gSession.fFrameTime);
}

// The hole fly-by: the script starts on the first shot of the fly-by route (nFlyByRoute). With none, no
// shot runs.
void GolfCamera_InitFlyByCamera(CameraController_t* pCameraController, int ePlayerID) {
    CameraChainLink* link;
    int flybyNum;
    flybyNum = gpGolfCamManager->nFlyByRoute;
    gpGolfCamManager->fUnread = 0.0f;
    link = StaticCam_GetFlyByCam(flybyNum);
    if (link != NULL) {
        pCameraController->script.pShot = link;
        pCameraController->script.pNextShot = link->pNext;
        pCameraController->script.fInterpTime = pCameraController->script.pShot->fInterpTime;
        pCameraController->script.nInterpType = pCameraController->script.pShot->nInterpType;
        pCameraController->script.fCamTime = 0.0f;
        pCameraController->script.fFlyByDist = 0.0f;
        pCameraController->script.fSegmentShare = 0.0f;
    } else {
        pCameraController->script.pShot = NULL;
        pCameraController->script.fCamTime = 0.0f;
    }
    pCameraController->script.bFairwayFix = 0;
}

// The hole fly-by's frame: runs its script, and fades to the tuning's vFlyByFadeColor over the time left
// once the move to the last shot of a route has less than fFlyByFadeTime to go.
void GolfCamera_ProcessFlyByCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 fadeColor[4];
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    f32 fadeLength;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    fadeLength = gpCamTuning->fFlyByFadeTime;
    LLMath_CopyVec(gpCamTuning->vFlyByFadeColor, fadeColor);
    CamScript_RunFlybyCamera(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                             &pCameraController->customShot, 0, gSession.fFrameTime);
    if (pCameraController->script.pNextShot != NULL
        && (pCameraController->script.pNextShot->pNext == NULL
            || pCameraController->script.pNextShot->pick.nRoute
                != pCameraController->script.pNextShot->pNext->pick.nRoute)
        && pCameraController->script.nFade == CAMFADE_NONE
        && pCameraController->script.fInterpTime - pCameraController->script.fCamTime < fadeLength) {
        pCameraController->script.nFade = CAMFADE_OUT;
        LLMath_CopyVec(fadeColor, pCameraController->script.vFadeColor);
        pCameraController->script.fFadeTime = 0.0f;
        pCameraController->script.fFadeLength = pCameraController->script.fInterpTime
                - pCameraController->script.fCamTime;
    }
}

// The pre-shot camera: a pre-shot static camera where there is one, about half the time. Else the sequence
// or the shot paired with the golfer's animation, or a new pre-flight sequence; a sequence starts at its
// CAMEVENT_TIMED_FIRST shot. A color fade under way becomes a fade in from its start.
void GolfCamera_InitPreShotCamera(CameraController_t* pCameraController, int ePlayerID) {
    int startLie;
    CameraChainLink* preShotCam = NULL;
    int interpType = CAMINTERP_CUT;
    f32 interpTime = 0.0f;
    f32 interpSpeed = 0.0f;
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    f32* pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    int timeTrigger = CAMEVENT_NONE;
    f32 timeTriggerTime = 0.0f;
    gpGolfCamManager->fUnread = 0.0f;
    pCameraController->script.bFairwayFix = 0;
    startLie = gPlayers[ePlayerID].ball.nLie;
    pCameraController->pSequence = NULL;
    preShotCam =
            StaticCam_ChooseScript(ePlayerID, STATICCAM_EVENT_PRE_SHOT, 0, pCameraController->script.pShot);
    if (preShotCam == NULL || Misc_RandFunc(RANDOM_PRESENTATION) % 100 > 50) {
        if (DynamicCam_ChoosePairedSequenceOrCamera(ePlayerID, 0, &pCameraController->pSequence, &preShotCam)
            && pCameraController->pSequence != NULL) {
            preShotCam =
                    DynamicCam_ChooseScriptInSequence(pCameraController->pSequence, CAMEVENT_TIMED_FIRST,
                                                      &interpType, &interpTime, &interpSpeed, &timeTrigger,
                                                      &timeTriggerTime, ePlayerID);
        }
        if (preShotCam == NULL) {
            pCameraController->pSequence =
                    DynamicCam_ChoosePreFlightSequence(ePlayerID, startLie, CAMSTATE_PRE_SHOT);
            preShotCam =
                    DynamicCam_ChooseScriptInSequence(pCameraController->pSequence, CAMEVENT_TIMED_FIRST,
                                                      &interpType, &interpTime, &interpSpeed, &timeTrigger,
                                                      &timeTriggerTime, ePlayerID);
        }
        pCameraController->script.nHandledEvent = CAMEVENT_TIMED_FIRST;
        pCameraController->script.nRequestedEvent = CAMEVENT_TIMED_FIRST;
    }
    if (preShotCam != NULL) {
        CameraScript_InterpToNewScript(&pCameraController->script, preShotCam, ePlayerID, pCameraOrigin,
                                       pCameraLookPoint, interpType, interpTime, interpSpeed, timeTrigger,
                                       timeTriggerTime);
        if (pCameraController->script.nFade != CAMFADE_NONE) {
            pCameraController->script.fFadeTime = 0.0f;
            pCameraController->script.nFade = CAMFADE_IN;
        }
        pCameraController->script.nModeStep = 0;
        pCameraController->script.nModeState = 0;
    }
}

// The pre-shot camera's frame: starts the sequence's shot for a newly requested camera event, and runs the
// script. With less than a second of the golfer's animation left the shot is not started, unless
// CAMEVENT_PRESHOT_TIMED has come (script.nModeStep 1), which also turns a color fade into a fade in.
void GolfCamera_ProcessPreShotCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    u8 switchCams;
    f32 interpTime;
    f32 interpSpeed;
    int timeTrigger;
    f32 timeTriggerTime;
    int interpType;
    CameraChainLink* preShotCam;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    timeTrigger = CAMEVENT_NONE;
    switchCams = 1;
    interpTime = 0.0f;
    interpSpeed = 0.0f;
    timeTriggerTime = 0.0f;
    interpType = CAMINTERP_CUT;
    if (pCameraController->script.nRequestedEvent != pCameraController->script.nHandledEvent) {
        if (pCameraController->script.nRequestedEvent == CAMEVENT_PRESHOT_TIMED) {
            pCameraController->script.nModeStep = 1;
            if (pCameraController->script.nFade != CAMFADE_NONE) {
                pCameraController->script.fFadeTime = 0.0f;
                pCameraController->script.nFade = CAMFADE_IN;
            }
        }
        if (pCameraController->script.nModeStep < 1
            && fn_80062C28(gPlayers[ePlayerID].pCharacterAnim) < 1.0f) {
            switchCams = 0;
        }
        pCameraController->script.nHandledEvent = pCameraController->script.nRequestedEvent;
        if (switchCams) {
            preShotCam =
                    DynamicCam_ChooseScriptInSequence(pCameraController->pSequence,
                                                      pCameraController->script.nRequestedEvent, &interpType,
                                                      &interpTime, &interpSpeed, &timeTrigger,
                                                      &timeTriggerTime, ePlayerID);
            if (preShotCam != NULL) {
                CameraScript_InterpToNewScript(&pCameraController->script, preShotCam, ePlayerID,
                                               pCameraOrigin, pCameraLookPoint, interpType, interpTime,
                                               interpSpeed, timeTrigger, timeTriggerTime);
            }
        }
    }
    CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                        &pCameraController->customShot, 0, gSession.fFrameTime);
}

// The swing camera. The sequence, outside a replay, is the one the shot already has (pSwingSequence); else
// the swing sequence that follows the current set-up or pre-shot one, or a new pre-flight one for the lie.
// The shot is likewise the one the shot already has (pSwingShot, or its alternate); else the sequence's
// own, with an alternate in its place, where there is one, for a human's target over 10 above or below the
// golfer, and for a ball in the rough on a hole with grass. A shot in which something would hide the golfer
// gives way to a CAMSTATE_SWING_OBSTRUCTED one. Split screen and bSkipFancyPreshotCams go straight to the
// last shot before one that waits for the flight or the downswing. The shot starts with a cut, unless it
// comes from the shot set-up camera in a CAMPLAYER_HUMAN sequence. A tap-in then takes the sequence or shot
// paired with its animation instead.
void GolfCamera_InitSwingCamera(CameraController_t* pCameraController, int ePlayerID) {
    int interpType;
    f32 interpTime;
    f32 interpSpeed;
    int timeTrigger;
    f32 timeTriggerTime;
    CameraSequence_t* tapinSeq;
    CameraChainLink* tapinLink;
    CameraChainLink* swingCam = NULL;
    CameraChainLink* closeLink = NULL;
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    int startLie;
    CameraSequence_t* prevSequence;
    CameraSequence_t* closeSeq;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    prevSequence = pCameraController->pSequence;
    pCameraController->script.bFairwayFix = 0;
    gpGolfCamManager->fUnread = 0.0f;
    gpGolfCamManager->bGameBreakerCamPicked = 0;
    GolfCamera_TurnOffComicCam(pCameraController, ePlayerID);
    pCameraController->nSpecialSwingType = SPECIALSWING_NONE;
    gpGolfCamManager->bHeartBeatCam = 0;
    gpGolfCamManager->bShutterCam = 0;
    startLie = gPlayers[ePlayerID].ball.nLie;
    if (pCameraController->pSwingSequence != NULL && !gSession.bReplay) {
        pCameraController->pSequence = pCameraController->pSwingSequence;
    } else if (pCameraController->pSequence != NULL
               && (pCameraController->pSequence->nStateType == CAMSTATE_SHOT_SETUP
                   || pCameraController->pSequence->nStateType == CAMSTATE_PRE_SHOT)
               && pCameraController->pSequence->pNext != pCameraController->pSequence
               && pCameraController->pSequence->pNext != NULL
               && pCameraController->pSequence->pNext->nStateType == CAMSTATE_SWING) {
        pCameraController->pSequence = pCameraController->pSequence->pNext;
        if (!gSession.bReplay) {
            pCameraController->pSwingSequence = pCameraController->pSequence;
        }
    } else {
        pCameraController->pSequence =
                DynamicCam_ChoosePreFlightSequence(ePlayerID, startLie, CAMSTATE_SWING);
        if (!gSession.bReplay) {
            pCameraController->pSwingSequence = pCameraController->pSequence;
        }
    }
    if (!gSession.bReplay) {
        pCameraController->pSwingSequence = pCameraController->pSequence;
        pCameraController->pSavedSequence = pCameraController->pSequence;
    }
    if (pCameraController->pSwingShot != NULL && !gSession.bReplay) {
        if (pCameraController->nAlternateSwing > ALTSWING_NONE
            && pCameraController->nAlternateSwing != ALTSWING_SAVED_SHOT) {
            swingCam = GolfCamera_GetAlternateSwingCamera(pCameraController->nAlternateSwing, ePlayerID);
        }
        if (swingCam == NULL) {
            swingCam = pCameraController->pSwingShot;
        }
        timeTriggerTime = 0.0f;
        timeTrigger = CAMEVENT_NONE;
        interpType = CAMINTERP_CUT;
        interpSpeed = 100.0f;
        interpTime = 0.0f;
    } else {
        swingCam =
                DynamicCam_ChooseScriptInSequence(pCameraController->pSequence, CAMEVENT_ANY, &interpType,
                                                  &interpTime, &interpSpeed, &timeTrigger, &timeTriggerTime,
                                                  ePlayerID);
        if (!gSession.bReplay) {
            pCameraController->nAlternateSwing = ALTSWING_NONE;
            pCameraController->pSwingShot = swingCam;
        }
        if (!PLR_IsAIPlayer(ePlayerID)) {
            f32 fTargetRise = gPlayers[ePlayerID].targetPos[1] - gPlayers[ePlayerID].Pos[1];
            if (fTargetRise > 10.0f) {
                swingCam = GolfCamera_GetAlternateSwingCamera(ALTSWING_TARGET_ABOVE, ePlayerID);
                if (swingCam == NULL) {
                    swingCam = pCameraController->pSwingShot;
                } else {
                    pCameraController->nAlternateSwing = ALTSWING_TARGET_ABOVE;
                    timeTriggerTime = 0.0f;
                    timeTrigger = CAMEVENT_NONE;
                    interpType = CAMINTERP_CUT;
                    interpSpeed = 100.0f;
                    interpTime = 0.0f;
                }
            } else if (fTargetRise < -10.0f) {
                swingCam = GolfCamera_GetAlternateSwingCamera(ALTSWING_TARGET_BELOW, ePlayerID);
                if (swingCam == NULL) {
                    swingCam = pCameraController->pSwingShot;
                } else {
                    pCameraController->nAlternateSwing = ALTSWING_TARGET_BELOW;
                    timeTriggerTime = 0.0f;
                    timeTrigger = CAMEVENT_NONE;
                    interpType = CAMINTERP_CUT;
                    interpSpeed = 100.0f;
                    interpTime = 0.0f;
                }
            }
        }
        if (Grass_IsLoaded()
            && (startLie == LIE_ROUGH_HIGH_e || startLie == LIE_ROUGH_e || startLie == LIE_THICK_ROUGH_e)
            && gPlayers[ePlayerID].club != CLUB_DRIVER3_e) {
            swingCam = GolfCamera_GetAlternateSwingCamera(ALTSWING_ROUGH, ePlayerID);
            if (swingCam == NULL) {
                swingCam = pCameraController->pSwingShot;
            } else {
                pCameraController->nAlternateSwing = ALTSWING_ROUGH;
                timeTriggerTime = 0.0f;
                timeTrigger = CAMEVENT_NONE;
                interpType = CAMINTERP_CUT;
                interpSpeed = 100.0f;
                interpTime = 0.0f;
            }
        }
    }
    if (swingCam != NULL) {
        if (CameraScript_WillGolferBeOccludedInThisView(ePlayerID, swingCam, &pCameraController->script)) {
            closeSeq = DynamicCam_ChoosePreFlightSequence(ePlayerID, startLie, CAMSTATE_SWING_OBSTRUCTED);
            if (closeSeq != NULL) {
                closeLink =
                        DynamicCam_ChooseScriptInSequence(closeSeq, CAMEVENT_ANY, &interpType, &interpTime,
                                                          &interpSpeed, &timeTrigger, &timeTriggerTime,
                                                          ePlayerID);
            }
            if (closeLink != NULL) {
                pCameraController->pSequence = closeSeq;
                swingCam = closeLink;
                pCameraController->nAlternateSwing = ALTSWING_NONE;
            }
        }
        if (pCameraController->pSwingShot != NULL) {
            // the saved shot moves on to the last shot of its chain, stopping before one whose move waits
            // for the flight or the downswing
            while (pCameraController->pSwingShot->pNext != NULL) {
                if (pCameraController->pSwingShot->pNext->nInterpType == CAMINTERP_LERP_IN_FLIGHT
                    || pCameraController->pSwingShot->pNext->nInterpType == CAMINTERP_ARC_IN_FLIGHT
                    || pCameraController->pSwingShot->pNext->nInterpType == CAMINTERP_LERP_ON_DOWNSWING
                    || pCameraController->pSwingShot->pNext->nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
                    break;
                }
                pCameraController->pSwingShot = pCameraController->pSwingShot->pNext;
            }
        }
        if (gSession.nSplitScreen || pCameraController->bSkipFancyPreshotCams) {
            while (swingCam->pNext != NULL) {
                if (swingCam->pNext->nInterpType == CAMINTERP_LERP_IN_FLIGHT
                    || swingCam->pNext->nInterpType == CAMINTERP_ARC_IN_FLIGHT
                    || swingCam->pNext->nInterpType == CAMINTERP_LERP_ON_DOWNSWING
                    || swingCam->pNext->nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
                    break;
                }
                swingCam = swingCam->pNext;
            }
            interpType = CAMINTERP_CUT;
        }
        if (pCameraController->nCurCamera != CAMMODE_SHOT_SETUP || prevSequence == NULL
            || prevSequence->nPlayerType != CAMPLAYER_HUMAN) {
            interpType = CAMINTERP_CUT;
            interpTime = 0.0f;
        }
        if (CharacterState_GetCurrentSKAState(gPlayers[ePlayerID].pCharacterAnim) == CHARANIM_TAP_IN
            && DynamicCam_ChoosePairedSequenceOrCamera(ePlayerID, 0, &tapinSeq, &tapinLink)) {
            if (tapinSeq != NULL) {
                pCameraController->pSequence = tapinSeq;
                swingCam =
                        DynamicCam_ChooseScriptInSequence(tapinSeq, CAMEVENT_ANY, &interpType, &interpTime,
                                                          &interpSpeed, &timeTrigger, &timeTriggerTime,
                                                          ePlayerID);
            } else if (tapinLink != NULL) {
                interpType = CAMINTERP_CUT;
                swingCam = tapinLink;
                interpTime = 0.0f;
                interpSpeed = 100.0f;
                timeTrigger = CAMEVENT_NONE;
                timeTriggerTime = 0.0f;
            }
        }
        CameraScript_InterpToNewScript(&pCameraController->script, swingCam, ePlayerID, pCameraOrigin,
                                       pCameraLookPoint, interpType, interpTime, interpSpeed, timeTrigger,
                                       timeTriggerTime);
        if (gSession.nSplitScreen) {
            pCameraController->script.pNextShot = NULL;
        }
        pCameraController->script.nModeStep = 0;
        if (pCameraController->script.nFade == CAMFADE_OUT_DONE) {
            pCameraController->script.nFade = CAMFADE_IN;
            pCameraController->script.fFadeTime = 0.0f;
        }
    }
}

// The swing camera's frame: runs the script, without its next shot while that waits for the flight or the
// downswing (script.nInterpType), and starts a move that waits for the downswing once that begins. In slow
// motion the script steps a whole frame (FRAME_TIME).
void GolfCamera_ProcessSwingCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    f32 timeStep;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    timeStep = gSession.fFrameTime;
    if (pCameraController->script.nInterpType == CAMINTERP_LERP_IN_FLIGHT
        || pCameraController->script.nInterpType == CAMINTERP_ARC_IN_FLIGHT
        || pCameraController->script.nInterpType == CAMINTERP_LERP_ON_DOWNSWING
        || pCameraController->script.nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
        pCameraController->script.pNextShot = NULL;
    }
    if (GameEffects_IsSlowDownSwingOn(ePlayerID) && gSession.nPaused == 0) {
        timeStep = FRAME_TIME;
    }
    CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                        &pCameraController->customShot, 0, timeStep);
    if (pCameraController->script.nInterpType == CAMINTERP_LERP_IN_FLIGHT
        || pCameraController->script.nInterpType == CAMINTERP_ARC_IN_FLIGHT
        || pCameraController->script.nInterpType == CAMINTERP_LERP_ON_DOWNSWING
        || pCameraController->script.nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
        pCameraController->script.pNextShot = pCameraController->script.pShot->pNext;
    }
    if (gPlayers[ePlayerID].swing.nState == SW_DOWN_SWING) {
        if (pCameraController->script.nInterpType == CAMINTERP_LERP_ON_DOWNSWING) {
            pCameraController->script.nInterpType = CAMINTERP_LERP;
            pCameraController->script.fCamTime = 0.0f;
            pCameraController->script.bBlendPending = 1;
        } else if (pCameraController->script.nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
            pCameraController->script.nInterpType = CAMINTERP_ARC;
            pCameraController->script.fCamTime = 0.0f;
            pCameraController->script.bBlendPending = 1;
        }
    }
}

// The replays of the swing before the ball flies (GS_REPLAY_SWING): sets up the first one's shot.
void GolfCamera_InitReplaySwingCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    pCameraController->script.nModeStep = 0;
    pCameraController->script.nModeState = 0;
    pCameraController->script.fCamTime = 0.0f;
    gpGolfCamManager->fUnread = 0.0f;
    GolfCamera_CreateReplayCamera(pCameraController, pCameraOrigin, pCameraLookPoint, ePlayerID);
}

// The swing replays' frame: runs the script under the tuning's vReplayTint, which fades out over its
// fReplayTintTime. The slow-motion swing camera (bSlowMoSwingCam) has no tint, and takes the script's clock
// from the swing instead (GolfCamera_UpdateSwingSlowMoCamera); once the script has moved on from its shot,
// that shot is queued again, or the script stays on the new one if the old had no follow-on.
void GolfCamera_ProcessReplaySwingCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 fadeColor[4];
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    CameraChainLink* origLink;
    s32 origInterpType;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    if (GolfCamera_IsSlowMoSwingCamActive()) {
        GolfCamera_UpdateSwingSlowMoCamera(pCameraController, pCameraOrigin, pCameraLookPoint, ePlayerID);
    }
    LLMath_CopyVec(gpCamTuning->vReplayTint, fadeColor);
    if (!GolfCamera_IsSlowMoSwingCamActive()
        && pCameraController->script.fCamTime < gpCamTuning->fReplayTintTime) {
        fadeColor[3] *= 1.0f - pCameraController->script.fCamTime / gpCamTuning->fReplayTintTime;
        PostFx_SetFade(1, ViewController_GetCurrentViewControllerID(), fadeColor);
    }
    origLink = pCameraController->script.pShot;
    origInterpType = pCameraController->script.nInterpType;
    CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                        &pCameraController->customShot, 0, gSession.fFrameTime);
    if (GolfCamera_IsSlowMoSwingCamActive() && origLink != pCameraController->script.pShot) {
        if (origLink != NULL && origLink->pNext == NULL) {
            pCameraController->script.nInterpType = CAMINTERP_CUT;
            pCameraController->script.fInterpTime = 0.0f;
            pCameraController->script.pNextShot = NULL;
        } else {
            pCameraController->script.pNextShot = origLink;
            pCameraController->script.nInterpType = origInterpType;
        }
    }
}

// The swing in comic-book panels (GoComicCam.c): a 3x3 grid for SPECIALSWING_9SCREEN, else three side by
// side.
void GolfCamera_Init3ScreenCamera(CameraController_t* pCameraController, int ePlayerID) {
    if (pCameraController->nSpecialSwingType == SPECIALSWING_9SCREEN) {
        ComicCam_StartComicCam(COMICCAM_9SCREEN_RAPID, pCameraController, ePlayerID);
    } else {
        ComicCam_StartComicCam(COMICCAM_3SCREEN, pCameraController, ePlayerID);
    }
    gpGolfCamManager->bComicCam = 1;
}

// The comic camera's frame: runs the script until the panels are done, then goes to the ball-flight camera.
void GolfCamera_Process3ScreenCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    int viewContID;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    viewContID = gPlayers[ePlayerID].viewControllerID[0];
    if (ComicCam_UpdateComicCam(pCameraController, ePlayerID, gSession.fFrameTime)) {
        GolfCamera_TurnOffComicCam(pCameraController, ePlayerID);
        CameraController_SetCameraMode(ViewController_GetCameraControl(viewContID), CAMMODE_BALL_FLIGHT,
                                       ePlayerID, viewContID);
        GolfCamera_ProcessBallFlightCamera(pCameraController, ePlayerID);
    } else {
        CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                            &pCameraController->customShot, 0, gSession.fFrameTime);
    }
}

// Gives the view the whole screen back if the comic camera is on.
void GolfCamera_TurnOffComicCam(CameraController_t* pCameraController, int ePlayerID) {
    int viewContID = gPlayers[ePlayerID].viewControllerID[0];
    if (gpGolfCamManager->bComicCam) {
        VM_vSetViewportRect(RC_spGetRenderCtxViewport(ViewController_GetRenderContext(viewContID)), 0.0f,
                            0.0f, 1.0f, 1.0f);
        RC_UpdateCurrentScreenMatrices();
        RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
        RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
        RenderState_SetViewport(RC_spGetCurrentRenderCtx());
        RenderState_SetCameraMatrices();
        RenderState_Flush();
        gpGolfCamManager->bComicCam = 0;
        gpGolfCamManager->bUnread1 = 0;
    }
}

// The heartbeat camera: cuts to a CAMSTATE_HEARTBEAT shot (else a CAMSTATE_REPLAY_SWING one) other than the
// current one, unless the ground would hide the golfer, and slows the game so that the swing up to the hit
// takes as long as the tuning's beats (nBeats).
void GolfCamera_InitHeartBeatCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    f32* pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    CameraChainLink* link;
    f32 topTime = 0.0f;
    f32 hitTime;
    f32 timeDiff;
    f32 camTime;
    f32 numFramesForCompleteSwing;
    f32 numFramesForCompleteCam;
    f32 gameSpeed;
    link = DynamicCam_ChooseScript(ePlayerID, CAMSTATE_HEARTBEAT, pCameraController->script.pShot);
    if (link == NULL) {
        link = DynamicCam_ChooseScript(ePlayerID, CAMSTATE_REPLAY_SWING, pCameraController->script.pShot);
    }
    if (link != NULL
        && !CameraScript_WillGolferBeOccludedInThisView(ePlayerID, link, &pCameraController->script)) {
        CameraScript_InterpToNewScript(&pCameraController->script, link, ePlayerID, pCameraOrigin,
                                       pCameraLookPoint, CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
    }
    pCameraController->script.nModeStep = 0;
    pCameraController->script.fModeProgress = 0.0f;
    gpGolfCamManager->bHeartBeatCam = 1;
    CameraController_FadeIn(pCameraController, gpCamTuning->fBeatFadeInTime, fadeColor);
    hitTime = GolfCam_GetBlendTagTime(gPlayers[ePlayerID].pCharacterAnim, SKATAG_BALL_HIT);
    timeDiff = hitTime - topTime;
    camTime = gpCamTuning->fBeatFadeInTime * (gpCamTuning->nBeatFrames * (gpCamTuning->nBeats + 1))
            + (gpCamTuning->nBeats * gpCamTuning->fBeatFadeOutTime + gpCamTuning->nBeats
               * gpCamTuning->fBeatHoldTime);
    numFramesForCompleteSwing = FRAME_RATE * timeDiff;
    numFramesForCompleteCam = FRAME_RATE * camTime;
    gameSpeed = numFramesForCompleteSwing / numFramesForCompleteCam;
    GameEffects_SetSuperSlowMo(1, gameSpeed, ePlayerID);
    gpGolfCamManager->fHeartBeatSlowMo = gameSpeed;
}

// The heartbeat camera's frame. A beat is the tuning's nBeatFrames fades in from a color, then a fade out
// to it, a hold and a cut to another shot; the last beat cuts to the swing camera's own (pSwingShot). No
// cut is made to a shot in which the ground would hide the golfer.
void GolfCamera_ProcessHeartBeatCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    f32* pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    CameraChainLink* link = NULL;
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    if (gSession.nPaused == 0) {
        if (gpGolfCamManager->bHeartBeatCam) {
            if (pCameraController->script.nFade == CAMFADE_IN_DONE) {
                if (pCameraController->script.nModeStep >= gpCamTuning->nBeats * gpCamTuning->nBeatFrames) {
                    gpGolfCamManager->bHeartBeatCam = 0;
                } else if ((pCameraController->script.nModeStep + 1) % gpCamTuning->nBeatFrames == 0) {
                    CameraController_FadeOut(pCameraController, gpCamTuning->fBeatFadeOutTime, fadeColor);
                } else {
                    CameraController_FadeIn(pCameraController, gpCamTuning->fBeatFadeInTime, fadeColor);
                    pCameraController->script.nModeStep++;
                }
            } else if (pCameraController->script.fModeProgress > gpCamTuning->fBeatHoldTime) {
                if (pCameraController->script.nModeStep >= (gpCamTuning->nBeats - 1)
                    * gpCamTuning->nBeatFrames) {
                    link = pCameraController->pSwingShot;
                }
                if (link == NULL) {
                    link =
                            DynamicCam_ChooseScript(ePlayerID, CAMSTATE_HEARTBEAT,
                                                    pCameraController->script.pShot);
                }
                if (link == NULL) {
                    link =
                            DynamicCam_ChooseScript(ePlayerID, CAMSTATE_REPLAY_SWING,
                                                    pCameraController->script.pShot);
                }
                if (link != NULL
                    && !CameraScript_WillGolferBeOccludedInThisView(ePlayerID, link,
                                                                    &pCameraController->script)) {
                    CameraScript_InterpToNewScript(&pCameraController->script, link, ePlayerID, pCameraOrigin,
                                                   pCameraLookPoint, CAMINTERP_CUT, 0.0f, 100.0f,
                                                   CAMEVENT_NONE, 0.0f);
                }
                CameraController_FadeIn(pCameraController, gpCamTuning->fBeatFadeInTime, fadeColor);
                pCameraController->script.nModeStep++;
                pCameraController->script.fModeProgress = 0.0f;
            } else if (pCameraController->script.nFade == CAMFADE_NONE
                       || pCameraController->script.nFade == CAMFADE_OUT_DONE
                       || pCameraController->script.nFade == CAMFADE_HOLD) {
                pCameraController->script.fModeProgress += FRAME_TIME;
                CameraController_HoldFadeColor(pCameraController, fadeColor);
            }
        }
        CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                            &pCameraController->customShot, 0, FRAME_TIME);
    }
}

// The shutter camera: cuts to a CAMSTATE_SHUTTER_1 shot (else a CAMSTATE_REPLAY_SWING one) other than the
// current one. GameEffects_SetSuperSlowMo is on at a rate of 1, so the swing keeps its speed.
void GolfCamera_InitShutterCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    CameraChainLink* link;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    link = DynamicCam_ChooseScript(ePlayerID, CAMSTATE_SHUTTER_1, pCameraController->script.pShot);
    if (link == NULL) {
        link = DynamicCam_ChooseScript(ePlayerID, CAMSTATE_REPLAY_SWING, pCameraController->script.pShot);
    }
    if (link != NULL) {
        CameraScript_InterpToNewScript(&pCameraController->script, link, ePlayerID, pCameraOrigin,
                                       pCameraLookPoint, CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
    }
    pCameraController->script.nModeStep = 0;
    pCameraController->script.fModeProgress = 0.0f;
    pCameraController->script.fModeMeasure = 0.0f;
    gpGolfCamManager->bShutterCam = 1;
    pCameraController->script.fModeMeasure = 0.0f;
    GameEffects_SetSuperSlowMo(1, 1.0f, ePlayerID);
}

// The shutter camera's frame. Once a third, and again two thirds, of the swing's time up to the hit has
// gone by, the shutter closes over 0.15 s (script.fModeProgress, -0.15 to 0), the camera cuts to a
// CAMSTATE_SHUTTER_2 or CAMSTATE_SHUTTER_3 shot, and the shutter opens over 0.15 s more.
void GolfCamera_ProcessShutterCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    f32* pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    f32 origFade;
    f32 topTime = 0.0f;
    f32 hitTime;
    f32 timeDiff;
    CameraChainLink* link;
    if (gSession.nPaused == 0) {
        origFade = pCameraController->script.fModeProgress;
        if (origFade < 0.0f) {
            fadeColor[3] = 0.5f * (1.0f - -origFade / 0.15f);
            PostFx_SetFocus(1, fadeColor, 0, 0, 0.5f, 0.5f);
            fadeColor[3] = fadeColor[3] * 2.0f;
            fadeColor[3] = fadeColor[3] * fadeColor[3];
            fadeColor[3] = fadeColor[3] / 2.0f;
            PostFx_SetFade(1, 0, fadeColor);
        } else if (origFade < 0.15f) {
            fadeColor[3] = 0.5f * (1.0f - origFade / 0.15f);
            PostFx_SetFocus(1, fadeColor, 0, 0, 0.5f, 0.5f);
            PostFx_SetFade(1, 0, fadeColor);
            fadeColor[3] = fadeColor[3] * 2.0f;     // the result is not used
            fadeColor[3] = fadeColor[3] * fadeColor[3];
            fadeColor[3] = fadeColor[3] / 2.0f;
        }
        CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                            &pCameraController->customShot, 0, FRAME_TIME);
        pCameraController->script.fModeProgress += gSession.fFrameTime;
        pCameraController->script.fModeMeasure += gSession.fFrameTime;
        hitTime = GolfCam_GetBlendTagTime(gPlayers[ePlayerID].pCharacterAnim, SKATAG_BALL_HIT);
        timeDiff = hitTime - topTime;
        if (pCameraController->script.nModeStep == 0
            && pCameraController->script.fModeMeasure > timeDiff / 3.0f) {
            pCameraController->script.fModeProgress = -0.15f;
            pCameraController->script.nModeStep++;
        } else if (pCameraController->script.nModeStep == 1
                   && pCameraController->script.fModeMeasure > 2.0f * (timeDiff / 3.0f)) {
            pCameraController->script.fModeProgress = -0.15f;
            pCameraController->script.nModeStep++;
        }
        if (origFade < 0.0f && gSession.fFrameTime + origFade >= 0.0f) {
            link =
                    DynamicCam_ChooseScript(ePlayerID,
                                            pCameraController->script.nModeStep + CAMSTATE_SHUTTER_1,
                                            pCameraController->script.pShot);
            if (link != NULL) {
                CameraScript_InterpToNewScript(&pCameraController->script, link, ePlayerID, pCameraOrigin,
                                               pCameraLookPoint, CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE,
                                               0.0f);
            }
        }
    }
}

// The ball-flight camera. Its sequence is the swing sequence's follow-on if that suits the shot, else one
// picked for the lie, the distance and the surface the ball ends on (known in a replay, else the fairway);
// a flop shot takes a CAMSHOT_FLOP one if it can. A move that waited for the flight starts. With no next
// shot the script holds the camera as it is (customShot). Last, the matrix camera or the super zoom starts
// if the special swing camera is one of them.
void GolfCamera_InitBallFlightCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 shotDirection[4];
    f32 shotPath[4];
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    int endLie;
    int startLie;
    f32 shotDist;
    CameraSequence_t* pFlopSeq;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    pCameraController->script.bFairwayFix = 0;
    startLie = gPlayers[ePlayerID].ball.nLie;
    if (gSession.bReplay && gPlayers[ePlayerID].estimatedBall.nState == PHYSICS_BALLSTATE_BallDead_e) {
        // a replay whose look-ahead ball has stopped: that ball's surface and distance
        if (gPlayers[ePlayerID].estimatedBall.nSurface >= 0) {
            endLie = gSurfaceTypes[gPlayers[ePlayerID].estimatedBall.nSurface].lieID;
        } else {
            endLie = SURFCLASS_OTHER_e;
        }
        LLMath_Subtract3(gPlayers[ePlayerID].estimatedBall.vPos, gPlayers[ePlayerID].ball.vStart, shotPath);
        shotDist = Math_Sqrt(LLMath_LengthSquared3(shotPath));
    } else {
        shotDist = EXPERT_PlrClubDistance(ePlayerID, gPlayers[ePlayerID].type, gPlayers[ePlayerID].club);
        shotDist *= Physics_GetLiePowerPercentage(&gPlayers[ePlayerID].ball);
        shotDist *= SW_vGetShotPower(ePlayerID);
        endLie = SURFCLASS_FAIRWAY_e;
        LLMath_Subtract3(gPlayers[ePlayerID].targetPos, gPlayers[ePlayerID].Pos, shotDirection);
        LLMath_Normalize3(shotDirection, shotDirection);
        Vec3_Scale(shotDist, shotDirection, shotDirection);
        LLMath_Add3(shotDirection, gPlayers[ePlayerID].Pos, pCameraController->script.vLandingEstimate);
    }
    if (pCameraController->pSequence != NULL && pCameraController->pSequence->nStateType == CAMSTATE_SWING
        && pCameraController->pSequence->pNext != pCameraController->pSequence
        && pCameraController->pSequence->pNext != NULL
        && pCameraController->pSequence->pNext->nStateType == CAMSTATE_BALL_FLIGHT
        && DynamicCam_IsValidFlightSequence(pCameraController->pSequence->pNext, ePlayerID)) {
        pCameraController->pSequence = pCameraController->pSequence->pNext;
    } else {
        pCameraController->pSequence =
                DynamicCam_ChooseSequence(ePlayerID, startLie, endLie, CAMSTATE_BALL_FLIGHT, 1, shotDist);
    }
    if (gPlayers[ePlayerID].type == SHOT_TYPE_FLOP_e
        && (pCameraController->pSequence == NULL
            || pCameraController->pSequence->nShotType != CAMSHOT_FLOP)) {
        pFlopSeq = DynamicCam_ChooseSequence(ePlayerID, startLie, endLie, CAMSTATE_BALL_FLIGHT, 0, shotDist);
        if (pFlopSeq != NULL && pFlopSeq->nShotType == CAMSHOT_FLOP) {
            pCameraController->pSequence = pFlopSeq;
        }
    }
    if (pCameraController->pSequence == NULL) {
        CameraScript_RecordCurrentCam(&pCameraController->customShot, pCameraOrigin, pCameraLookPoint,
                                      ePlayerID, &pCameraController->script, 0);
        pCameraController->script.pShot = &pCameraController->customShot;
        pCameraController->script.pNextShot = NULL;
        pCameraController->script.fCamTime = 0.0f;
        pCameraController->script.pShot->fShakeSpeed = 0.0f;
    }
    if (pCameraController->script.pShot != NULL && pCameraController->script.pNextShot != NULL
        && pCameraController->script.nInterpType == CAMINTERP_LERP_IN_FLIGHT) {
        pCameraController->script.nInterpType = CAMINTERP_LERP;
        pCameraController->script.fCamTime = 0.0f;
        pCameraController->script.bBlendPending = 1;
    } else if (pCameraController->script.pShot != NULL && pCameraController->script.pNextShot != NULL
               && pCameraController->script.nInterpType == CAMINTERP_ARC_IN_FLIGHT) {
        pCameraController->script.nInterpType = CAMINTERP_ARC;
        pCameraController->script.fCamTime = 0.0f;
        pCameraController->script.bBlendPending = 1;
    } else if (pCameraController->script.pNextShot == NULL) {
        if (GolfCamera_Choose3ScreenCam(pCameraController, ePlayerID)) {
            CameraScript_RecordCurrentCam(&pCameraController->customShot, pCameraOrigin, pCameraLookPoint,
                                          ePlayerID, &pCameraController->script, 0);
            pCameraController->customShot.pPrev = pCameraController->script.pShot;
            pCameraController->script.pShot = &pCameraController->customShot;
            pCameraController->script.fCamTime = 0.0f;
            pCameraController->script.pShot->fLength = -1.0f;
            pCameraController->script.pNextShot = NULL;
        } else {
            CameraScript_RecordCurrentCam(&pCameraController->customShot, pCameraOrigin, pCameraLookPoint,
                                          ePlayerID, &pCameraController->script, 0);
            pCameraController->customShot.pPrev = pCameraController->script.pShot;
            pCameraController->script.pShot = &pCameraController->customShot;
            pCameraController->script.fCamTime = 0.0f;
            if (pCameraController->pSequence != NULL) {
                pCameraController->script.pShot->fLength = pCameraController->pSequence->fLength;
            } else {
                pCameraController->script.pShot->fLength = 1.0f;
            }
            pCameraController->script.pNextShot = NULL;
        }
    }
    pCameraController->script.pLastShot = NULL;
    if (GolfCamera_ChooseImpactMatrixCam(pCameraController, ePlayerID)) {
        gpGolfCamManager->bMatrixCam = 1;
        Character_AlignCharacterForShotImpact(gPlayers[ePlayerID].pCharacterAnim);
        SKATime_Pause(&gPlayers[ePlayerID].pCharacterAnim->anim);
        GolfCamera_CreateMatrixCamera(pCameraController, pCameraOrigin, pCameraLookPoint, ePlayerID);
        pCameraController->script.fModeProgress = 0.0f;
        EVENT_Trigger(ePlayerID, kEventID_StartMatrixCam, NULL, -1);
    } else if (GolfCamera_ChooseSuperZoomCam(pCameraController, ePlayerID)) {
        gpGolfCamManager->bSuperZoomCam = 1;
        SKATime_Pause(&gPlayers[ePlayerID].pCharacterAnim->anim);
        GolfCamera_CreateSuperZoomCamera(pCameraController, pCameraOrigin, pCameraLookPoint, ePlayerID);
        EVENT_Trigger(ePlayerID, kEventID_StartSuperZoomCam, NULL, -1);
    } else if (pCameraController->nSpecialSwingType == SPECIALSWING_SLOW_BACKSWING
               || pCameraController->nSpecialSwingType == SPECIALSWING_SLOW_DOWNSWING) {
        pCameraController->script.pShot->fLength = 1.0f;
    }
    pCameraController->script.nRequestedEvent = CAMEVENT_FLIGHT_START;
    pCameraController->script.nHandledEvent = CAMEVENT_ANY;
    if (pCameraController->script.nFade != CAMFADE_NONE && pCameraController->script.nFade != CAMFADE_IN) {
        pCameraController->script.nFade = CAMFADE_NONE;
    }
}

// The ball-flight camera's frame. A new shot is picked when the current one has run its length, or once
// when a predicted GameBreaker comes on: in a replay or for a CPU player a static camera for what the ball
// is doing; else the sequence's latest CAMEVENT_FLIGHT_SHARE choice the flight has reached, or its choice
// for the camera event asked for. The shot starts if it is not the last one, the event is new and
// CamScript_SkipLookBackCam does not pass it over. A move from a default swing camera takes longer the
// farther the shot started from the pin, beyond 15; from another shot from before the flight, or from a
// static flight camera, it is a cut. While the matrix camera or the super zoom runs, it gives the script's
// time step.
void GolfCamera_ProcessBallFlightCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 originalPos[4];
    f32 interpTime;
    int interpType;
    f32 interpSpeed;
    int timeTrigger;
    CameraChainLink* pairedLink;
    CameraSequence_t* pairedSeq;
    f32 timeTriggerTime;
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    CameraChainLink* newLink;
    CameraSequence_t* curSeq;
    f32 timeStep;
    f32 fClosestTimeTrigger;
    f32 estimatedBallFlight;
    f32 distanceToPin;
    int iClosestTimeTrigger;
    int i;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    interpTime = 0.0f;
    interpType = CAMINTERP_CUT;
    timeTrigger = CAMEVENT_NONE;
    newLink = NULL;
    timeTriggerTime = 0.0f;
    RC_spGetRenderCtxViewport(ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0]));
    vec4flt_Copy3(pCameraOrigin, originalPos);
    CameraController_CheckForEvents(pCameraController, ePlayerID);
    if (GolfCamera_IsMatrixCamActive()) {
        timeStep =
                GolfCamera_UpdateMatrixCamera(pCameraController, pCameraOrigin, pCameraLookPoint, ePlayerID);
    } else if (GolfCamera_IsSuperZoomCamActive()) {
        timeStep =
                GolfCamera_UpdateSuperZoomCamera(pCameraController, pCameraOrigin, pCameraLookPoint,
                                                 ePlayerID);
    } else {
        timeStep = gSession.fFrameTime;
    }
    if (gSession.fFrameTime != 0.0f && !pCameraController->script.bFairwayFix
        && ((!gpGolfCamManager->bGameBreakerCamPicked && GameEffects_IsPredictedGameBreakerOn())
            || ((pCameraController->script.pShot == NULL
                 || pCameraController->script.fCamTime > pCameraController->script.pShot->fLength)
                && (pCameraController->script.pNextShot == NULL
                    || pCameraController->pSwingShot != pCameraController->script.pShot)))) {
        if (gSession.bReplay || PLR_IsAIPlayer(ePlayerID)) {
            if (gPlayers[ePlayerID].club == CLUB_PUTTER_e) {
                newLink =
                        StaticCam_ChooseScript(ePlayerID, STATICCAM_EVENT_PUTT, 0,
                                               pCameraController->script.pShot);
            } else if (gPlayers[ePlayerID].ball.nState == PHYSICS_BALLSTATE_BallFlying_e) {
                if (gPlayers[ePlayerID].ball.nCollideCount > 0) {
                    newLink =
                            StaticCam_ChooseScript(ePlayerID, STATICCAM_EVENT_BALL_BOUNCED, 0,
                                                   pCameraController->script.pShot);
                } else {
                    newLink =
                            StaticCam_ChooseScript(ePlayerID, STATICCAM_EVENT_BALL_IN_AIR, 0,
                                                   pCameraController->script.pShot);
                }
            } else {
                newLink =
                        StaticCam_ChooseScript(ePlayerID, STATICCAM_EVENT_BALL_ON_GROUND, 0,
                                               pCameraController->script.pShot);
            }
        }
        if (newLink == NULL) {
            // the latest CAMEVENT_FLIGHT_SHARE choice the flight has already reached
            fClosestTimeTrigger = 0.0f;
            iClosestTimeTrigger = -1;
            estimatedBallFlight = CamScript_EstimateBallFlightPercent(ePlayerID, &pCameraController->script);
            curSeq = pCameraController->pSequence;
            if (curSeq != NULL) {
                for (i = 0; i < curSeq->nChoices; i++) {
                    if (curSeq->pChoices[i].nEvent == CAMEVENT_FLIGHT_SHARE
                        && curSeq->pChoices[i].fFlightShare < estimatedBallFlight
                        && curSeq->pChoices[i].fFlightShare > fClosestTimeTrigger) {
                        fClosestTimeTrigger = curSeq->pChoices[i].fFlightShare;
                        iClosestTimeTrigger = i;
                    }
                }
            }
            if (iClosestTimeTrigger >= 0 && curSeq != NULL
                && curSeq->pChoices[iClosestTimeTrigger].pShot != pCameraController->script.pLastShot) {
                newLink = curSeq->pChoices[iClosestTimeTrigger].pShot;
                interpType = curSeq->pChoices[iClosestTimeTrigger].nInterpType;
                interpTime = pCameraController->pSequence->pChoices[iClosestTimeTrigger].fInterpTime;
                interpSpeed = pCameraController->pSequence->pChoices[iClosestTimeTrigger].fMaxSpeed;
                timeTrigger = pCameraController->pSequence->pChoices[iClosestTimeTrigger].nTimeTrigger;
                timeTriggerTime =
                        pCameraController->pSequence->pChoices[iClosestTimeTrigger].fTimeTriggerTime;
            } else {
                newLink =
                        DynamicCam_ChooseScriptInSequence(curSeq, pCameraController->script.nRequestedEvent,
                                                          &interpType, &interpTime, &interpSpeed,
                                                          &timeTrigger, &timeTriggerTime, ePlayerID);
            }
            if (newLink == NULL && pCameraController->script.nHandledEvent == CAMEVENT_ANY) {
                newLink =
                        DynamicCam_ChooseScriptInSequence(pCameraController->pSequence, CAMEVENT_FLIGHT_START,
                                                          &interpType, &interpTime, &interpSpeed,
                                                          &timeTrigger, &timeTriggerTime, ePlayerID);
            }
        }
        if (newLink != NULL
            && (pCameraController->script.bFairwayFix
                || (newLink != pCameraController->script.pLastShot
                    && pCameraController->script.nHandledEvent
                        != pCameraController->script.nRequestedEvent))) {
            if ((!CameraScript_IsDefaultSwingCam(pCameraController->script.pShot, ePlayerID, pCameraOrigin)
                 && pCameraController->script.pShot->bDynamic == 0
                 && pCameraController->script.pShot->nStateType == CAMSTATE_BALL_FLIGHT)
                || pCameraController->script.bFairwayFix) {
                interpType = CAMINTERP_CUT;
                interpTime = 0.0f;
                pCameraController->script.bFairwayFix = 0;
            }
            pCameraController->script.pLastShot = newLink;
            if (interpType != CAMINTERP_CUT && pCameraController->script.pShot != NULL
                && pCameraController->script.pShot->nStateType != CAMSTATE_BALL_FLIGHT) {
                if (!CameraScript_IsDefaultSwingCam(pCameraController->script.pShot, ePlayerID,
                                                    pCameraOrigin)) {
                    interpType = CAMINTERP_CUT;
                    interpTime = 0.0f;
                } else {
                    distanceToPin = GameAnalysis_GetInitialDistanceToPin(ePlayerID);
                    if (distanceToPin > 15.0f) {
                        interpTime += 0.05f * (distanceToPin - 15.0f);
                    }
                }
            }
            if (!CamScript_SkipLookBackCam(&pCameraController->script, newLink, ePlayerID)) {
                if (interpType == CAMINTERP_CUT && CamScript_DoesScriptTrackGolfer(newLink)
                    && gPlayers[ePlayerID].type != SHOT_TYPE_PUTT_e
                    && CharacterState_GetCurrentSKAState(gPlayers[ePlayerID].pCharacterAnim)
                        != CHARANIM_REACTION) {
                    // a cut to the golfer waits until he watches the ball
                    if (CharacterState_GetCurrentSKAState(gPlayers[ePlayerID].pCharacterAnim)
                            == CHARANIM_WATCH_BALL) {
                        if (pCameraController->script.pShot->bDynamic == 0
                            || (pCameraController->script.pShot->nFromPoint != CAMPOINT_LANDING
                                && pCameraController->script.pShot->nToPoint != CAMPOINT_LANDING)
                            || interpType == CAMINTERP_CUT) {
                            CameraScript_UpdateLandingEstimate(&pCameraController->script, ePlayerID);
                        }
                        if (timeTriggerTime > fn_80062C28(gPlayers[ePlayerID].pCharacterAnim)) {
                            timeTriggerTime = fn_80062C28(gPlayers[ePlayerID].pCharacterAnim);
                        }
                        if (DynamicCam_ChoosePairedSequenceOrCamera(ePlayerID, 0, &pairedSeq, &pairedLink)) {
                            if (pairedLink == NULL) {
                                CameraScript_InterpToNewScript(&pCameraController->script, newLink, ePlayerID,
                                                               pCameraOrigin, pCameraLookPoint, interpType,
                                                               interpTime, interpSpeed, timeTrigger,
                                                               timeTriggerTime);
                                if (GameEffects_IsPredictedGameBreakerOn()) {
                                    gpGolfCamManager->bGameBreakerCamPicked = 1;
                                }
                            } else {
                                CameraScript_InterpToNewScript(&pCameraController->script, pairedLink,
                                                               ePlayerID, pCameraOrigin, pCameraLookPoint,
                                                               interpType, interpTime, interpSpeed,
                                                               timeTrigger, timeTriggerTime);
                                if (GameEffects_IsPredictedGameBreakerOn()) {
                                    gpGolfCamManager->bGameBreakerCamPicked = 1;
                                }
                            }
                        } else {
                            CameraScript_InterpToNewScript(&pCameraController->script, newLink, ePlayerID,
                                                           pCameraOrigin, pCameraLookPoint, interpType,
                                                           interpTime, interpSpeed, timeTrigger,
                                                           timeTriggerTime);
                            if (GameEffects_IsPredictedGameBreakerOn()) {
                                gpGolfCamManager->bGameBreakerCamPicked = 1;
                            }
                        }
                        pCameraController->script.nHandledEvent = pCameraController->script.nRequestedEvent;
                    } else {
                        CharacterState_SetSKAState(gPlayers[ePlayerID].pCharacterAnim, CHARANIM_WATCH_BALL);
                        pCameraController->script.pLastShot = pCameraController->script.pShot;
                    }
                } else {
                    CameraScript_InterpToNewScript(&pCameraController->script, newLink, ePlayerID,
                                                   pCameraOrigin, pCameraLookPoint, interpType, interpTime,
                                                   interpSpeed, timeTrigger, timeTriggerTime);
                    pCameraController->script.nHandledEvent = pCameraController->script.nRequestedEvent;
                    if (GameEffects_IsPredictedGameBreakerOn()) {
                        gpGolfCamManager->bGameBreakerCamPicked = 1;
                    }
                }
            } else {
                pCameraController->script.nHandledEvent = pCameraController->script.nRequestedEvent;
            }
        }
    }
    if (pCameraController->script.nFade == CAMFADE_OUT_DONE) {
        pCameraController->script.nFade = CAMFADE_IN;
        pCameraController->script.fFadeTime = 0.0f;
    }
    CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                        &pCameraController->customShot, 0, timeStep);
    if (GolfCamera_IsMatrixCamActive() && gSession.nPaused == 0) {
        PostFx_SetBlur(1, ViewController_GetCurrentViewControllerID(), 0.0f, gpCamTuning->fMatrixBlur);
    }
}

// The post-shot camera: the reaction camera if the golfer's post-shot animations are shown; else the crowd
// fly-by, a post-shot static camera or the sequence's CAMEVENT_POST_SHOT shot. With the ball in sand or
// water it waits until the current shot has run for the tuning's fPostShotSandWait.
void GolfCamera_InitPostShotCamera(CameraController_t* pCameraController, int ePlayerID) {
    CameraChainLink* newLink = NULL;
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    f32* pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    int interpType = CAMINTERP_CUT;
    f32 interpTime = 0.0f;
    f32 interpSpeed = 0.0f;
    int timeTrigger = CAMEVENT_NONE;
    f32 timeTriggerTime = 0.0f;
    pCameraController->script.nModeStep = 0;
    pCameraController->pSavedSequence = pCameraController->pSequence;
    if (pCameraController->script.nRequestedEvent != CAMEVENT_OUT_OF_BOUNDS
        && pCameraController->script.nRequestedEvent != CAMEVENT_IN_HOLE
        && pCameraController->script.nRequestedEvent != CAMEVENT_WATER) {
        CameraController_PostEvent(pCameraController, CAMEVENT_POST_SHOT, ePlayerID);
    }
    pCameraController->script.nModeState = 0;
    if ((pCameraController->script.nRequestedEvent != CAMEVENT_WATER
         && gPlayers[ePlayerID].ball.nLie != LIE_SAND_HIGH_e
         && gPlayers[ePlayerID].ball.nLie != LIE_SAND_MEDIUM_e
         && gPlayers[ePlayerID].ball.nLie != LIE_SAND_DEEP_e)
        || pCameraController->script.fCamTime >= gpCamTuning->fPostShotSandWait) {
        if (GolfCamera_ShowPostShotAnimations(pCameraController)) {
            GolfCamera_ChooseReactionCam(pCameraController, ePlayerID, STATICCAM_EVENT_POST_SHOT);
        } else {
            if (GM_ShowPostShotCrowdFlyby()) {
                newLink = StaticCam_GetFlyByCam(STATICCAM_CROWD_ROUTE);
            }
            if (newLink != NULL) {
                pCameraController->script.pShot = newLink;
                pCameraController->script.pNextShot = newLink->pNext;
                pCameraController->script.fInterpTime = pCameraController->script.pShot->fInterpTime;
                pCameraController->script.nInterpType = pCameraController->script.pShot->nInterpType;
                pCameraController->script.fCamTime = 0.0f;
                pCameraController->script.fSegmentShare = 0.0f;
                pCameraController->script.fFlyByDist = 0.0f;
            } else {
                newLink =
                        StaticCam_ChooseScript(ePlayerID, STATICCAM_EVENT_POST_SHOT, 1,
                                               pCameraController->script.pShot);
                if (newLink != NULL && fn_80062C28(gPlayers[ePlayerID].pCharacterAnim) < 1.0f) {
                    pCameraController->script.nModeState = 1;
                }
                if (newLink == NULL || newLink->nLookAtKind == CAMPOINT_GOLFER_WAIST_LAGGED) {
                    newLink =
                            DynamicCam_ChooseScriptInSequence(pCameraController->pSequence,
                                                              CAMEVENT_POST_SHOT, &interpType, &interpTime,
                                                              &interpSpeed, &timeTrigger, &timeTriggerTime,
                                                              ePlayerID);
                    if (newLink != NULL && newLink->bShowGolfer == 0) {
                        pCameraController->script.nModeState = 1;
                    }
                }
                if (newLink != NULL) {
                    CameraScript_InterpToNewScript(&pCameraController->script, newLink, ePlayerID,
                                                   pCameraOrigin, pCameraLookPoint, interpType, interpTime,
                                                   interpSpeed, timeTrigger, timeTriggerTime);
                    pCameraController->script.bFairwayFix = 0;
                }
            }
        }
        pCameraController->script.nModeStep = 1;
    }
}

// The post-shot camera's frame: tries GolfCamera_InitPostShotCamera again until that has run. A shot held
// since the camera was put back on the fairway (script.bFairwayFix), if it follows the ball, looks higher
// the farther off the ball is. After CAMEVENT_WATER the camera rises until it is 1 over the ground at
// Player.Pos. When the golfer's reaction has ended the crowd fly-by starts or the camera cuts to him,
// unless the current shot hides him or is a fly-by. Where the fly-by ends, the camera stays, looking the
// same way.
void GolfCamera_ProcessPostShotCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 eulerMatrix[4][4];
    f32 camToBall[4];
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    f32* pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    CameraChainLink* newLink = NULL;
    f32 straightAheadVec[4] = {0.0f, 0.0f, 1.0f, 0.0f};
    f32 offset;
    if (pCameraController->script.nModeStep != 1) {
        GolfCamera_InitPostShotCamera(pCameraController, ePlayerID);
    }
    if (pCameraController->script.bFairwayFix
        && CamScript_DoesScriptTrackBall(pCameraController->script.pShot)) {
        LLMath_Subtract3(pCameraOrigin, gPlayers[ePlayerID].ball.vPos, camToBall);
        camToBall[1] = 0.0f;
        offset = (f32)Math_Sqrt(LLMath_LengthSquared3(camToBall)) / 30.0f;
        offset = (offset < 0.5f) ? 0.5f : ((offset > 5.0f) ? 5.0f : offset);
        offset = 0.01f * (offset - pCameraController->script.pShot->fLookUpOffset);
        pCameraController->script.pShot->fLookUpOffset += offset;
    } else if (pCameraController->script.nRequestedEvent == CAMEVENT_WATER) {
        if (pCameraController->script.pShot->vPos[1]
            - Ter_GetSupportingGroundHeight(Ter_GetTGD(), gPlayers[ePlayerID].Pos) < 1.0f) {
            pCameraController->script.pShot->vPos[1] += 0.01f;
        }
    }
    if ((fn_80062C1C(gPlayers[ePlayerID].pCharacterAnim) || fn_80062C10(gPlayers[ePlayerID].pCharacterAnim))
        && CharacterState_GetCurrentSKAState(gPlayers[ePlayerID].pCharacterAnim) == CHARANIM_REACTION
        && (pCameraController->script.pShot == NULL
            || (pCameraController->script.pShot->bShowGolfer
                && pCameraController->script.pShot->nStateType != CAMSTATE_FLYBY
                && ePlayerID != CameraController_GetClippedGolfer()))) {
        if (GM_ShowPostShotCrowdFlyby()) {
            newLink = StaticCam_GetFlyByCam(STATICCAM_CROWD_ROUTE);
        }
        if (newLink != NULL) {
            pCameraController->script.pShot = newLink;
            pCameraController->script.pNextShot = newLink->pNext;
            pCameraController->script.fInterpTime = pCameraController->script.pShot->fInterpTime;
            pCameraController->script.nInterpType = pCameraController->script.pShot->nInterpType;
            pCameraController->script.fCamTime = 0.0f;
            pCameraController->script.fFlyByDist = 0.0f;
            pCameraController->script.fSegmentShare = 0.0f;
        } else {
            GolfCamera_CutToGolferDoneAnimatingCam(pCameraController, ePlayerID);
            pCameraController->script.nModeState = 1;
        }
    }
    if (pCameraController->script.pShot != NULL
        && pCameraController->script.pShot->nStateType == CAMSTATE_FLYBY) {
        CamScript_RunFlybyCamera(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                                 &pCameraController->customShot, 0, gSession.fFrameTime);
        if (pCameraController->script.pShot == NULL) {
            pCameraController->script.fCamTime = 0.0f;
            pCameraController->script.bFairwayFix = 0;
            mat44flt_EulerAngles(pCameraLookPoint[1], pCameraLookPoint[0], pCameraLookPoint[2], eulerMatrix);
            LLMath_mat44fltMultiply33(eulerMatrix, straightAheadVec, pCameraLookPoint);
            LLMath_Add3(pCameraLookPoint, pCameraOrigin, pCameraLookPoint);
            CameraScript_RecordCurrentCam(&pCameraController->customShot, pCameraOrigin, pCameraLookPoint,
                                          ePlayerID, &pCameraController->script, 0);
            pCameraController->script.pShot = &pCameraController->customShot;
            pCameraController->script.pShot->nStateType = CAMSTATE_POST_SHOT;
            pCameraController->script.pNextShot = NULL;
            pCameraController->script.fCamTime = 0.0f;
            pCameraController->script.nTimeTrigger = CAMEVENT_NONE;
            pCameraController->script.bFairwayFix = 1;
            pCameraController->script.pShot->fShakeAmount = 0.0f;
            pCameraController->script.pShot->fShakeSpeed = 0.0f;
            pCameraController->script.pShot->bShowGolfer = 0;
        }
    } else {
        CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                            &pCameraController->customShot, 0, gSession.fFrameTime);
    }
}

// The ball-in-the-hole camera. With the golfer's post-shot animations shown it is the reaction camera.
// Without them, after a tap-in that was solved (tapInCheat) it cuts to the golfer once the current shot has
// run for 2 seconds, trying again each frame until then (script.nModeStep 0); after any other shot the
// reaction camera comes on if he is taking the ball out (GS_REMOVE_BALL), and else the shot stays.
void GolfCamera_InitInHoleCamera(CameraController_t* pCameraController, int ePlayerID) {
    CameraController_GetCameraOrigin(pCameraController);
    CameraController_GetCameraLookPoint(pCameraController);
    GOLFERSTATE_GetCurrentState(ePlayerID);
    pCameraController->pSavedSequence = pCameraController->pSequence;
    pCameraController->script.nModeStep = 0;
    pCameraController->script.nModeStep = 1;
    CameraController_PostEvent(pCameraController, CAMEVENT_IN_HOLE, ePlayerID);
    if (gPlayers[ePlayerID].tapInCheat == 1) {
        if (GolfCamera_ShowPostShotAnimations(pCameraController)) {
            GolfCamera_ChooseReactionCam(pCameraController, ePlayerID, STATICCAM_EVENT_IN_HOLE);
            pCameraController->script.nModeState = 0;
        } else if (pCameraController->script.fCamTime > 2.0f) {
            GolfCamera_CutToGolferDoneAnimatingCam(pCameraController, ePlayerID);
        } else {
            pCameraController->script.nModeStep = 0;
        }
    } else {
        if (GolfCamera_ShowPostShotAnimations(pCameraController)
            || GOLFERSTATE_GetCurrentState(ePlayerID) == GS_REMOVE_BALL) {
            GolfCamera_ChooseReactionCam(pCameraController, ePlayerID, STATICCAM_EVENT_IN_HOLE);
        }
        pCameraController->script.nModeState = 0;
    }
}

// The ball-in-the-hole camera's frame: cuts to the golfer, once, when his reaction or his taking the ball
// out has ended, unless the shot hides him.
void GolfCamera_ProcessInHoleCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    if (pCameraController->script.nModeStep != 1) {
        GolfCamera_InitInHoleCamera(pCameraController, ePlayerID);
    }
    if ((fn_80062C1C(gPlayers[ePlayerID].pCharacterAnim) || fn_80062C10(gPlayers[ePlayerID].pCharacterAnim))
        && (CharacterState_GetCurrentSKAState(gPlayers[ePlayerID].pCharacterAnim) == CHARANIM_REACTION
            || CharacterState_GetCurrentSKAState(gPlayers[ePlayerID].pCharacterAnim) == CHARANIM_REMOVE_BALL)
        && (pCameraController->script.pShot == NULL || pCameraController->script.pShot->bShowGolfer)
        && pCameraController->script.nModeState < 1) {
        GolfCamera_CutToGolferDoneAnimatingCam(pCameraController, ePlayerID);
        pCameraController->script.nModeState = 1;
    }
    CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                        &pCameraController->customShot, 0, gSession.fFrameTime);
}

// The camera under the scorecard, when the hole or the game is over: the view fades back in if it was
// fading or had faded out.
void GolfCamera_InitScoreCardCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    if (CameraController_IsFadeOutDone(pCameraController) || CameraController_IsFadeOn(pCameraController)) {
        CameraController_FadeIn(pCameraController, gpCamTuning->fFadeTime, fadeColor);
    }
}

// The scorecard camera's frame: the camera stays where it is, and the fade goes on even while paused.
void GolfCamera_ProcessScoreCardCamera(CameraController_t* pCameraController, int ePlayerID) {
    CamScript_Fade(&pCameraController->script, FRAME_TIME);
    pCameraController->script.fFadeTime += FRAME_TIME;
}

// The camera after a lesson: goes round the pin, 15 off, once every 40 seconds, with the flagstick back in.
void GolfCamera_InitTutorialWaitCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    char name[] = "TUTORIAL WAIT";
    if (CameraController_IsFadeOutDone(pCameraController)) {
        CameraController_FadeIn(pCameraController, gpCamTuning->fFadeTime, fadeColor);
    }
    ViewController_GetIndexedViewController(gPlayers[ePlayerID].viewControllerID[0])->bFlagOut = 0;
    strcpy(gpGolfCamManager->customShotA.szName, name);
    gpGolfCamManager->customShotA.pNext = &gpGolfCamManager->customShotA;
    gpGolfCamManager->customShotA.fDist = 15.0f;
    gpGolfCamManager->customShotA.fSideOffset = 0.0f;
    gpGolfCamManager->customShotA.fLookSideOffset = 0.0f;
    gpGolfCamManager->customShotA.fLookUpOffset = 2.0f;
    gpGolfCamManager->customShotA.fMinHeight = 2.0f;
    gpGolfCamManager->customShotA.fMaxHeight = 20.0f;
    gpGolfCamManager->customShotA.fFovStart = 40.0f * PI / 180.0f;    // 40 degrees
    gpGolfCamManager->customShotA.fFovEnd = gpGolfCamManager->customShotA.fFovStart;
    gpGolfCamManager->customShotA.fHeightOffset = 0.0f;
    gpGolfCamManager->customShotA.fRoll = 0.0f;
    gpGolfCamManager->customShotA.fUnread = 0.0f;
    gpGolfCamManager->customShotA.bDynamic = 1;
    gpGolfCamManager->customShotA.bShowGolfer = 0;
    gpGolfCamManager->customShotA.nLookAtKind = CAMPOINT_PIN;
    gpGolfCamManager->customShotA.nTrackMode = CAMTRACK_OFFSET_FLAT;
    gpGolfCamManager->customShotA.nHeightRef = CAMHEIGHT_NONE;
    gpGolfCamManager->customShotA.nFromPoint = CAMPOINT_PIN;
    gpGolfCamManager->customShotA.nToPoint = CAMPOINT_BALL_SPOT;
    gpGolfCamManager->customShotA.nStateType = CAMSTATE_POST_SHOT;
    gpGolfCamManager->customShotA.pPrev = NULL;
    strcpy(gpGolfCamManager->customShotB.szName, name);
    gpGolfCamManager->customShotB.pNext = NULL;
    gpGolfCamManager->customShotB.fDist = -15.0f;
    gpGolfCamManager->customShotB.fSideOffset = 0.0f;
    gpGolfCamManager->customShotB.fLookSideOffset = 0.0f;
    gpGolfCamManager->customShotB.fLookUpOffset = 2.0f;
    gpGolfCamManager->customShotB.fMinHeight = 2.0f;
    gpGolfCamManager->customShotB.fMaxHeight = 20.0f;
    gpGolfCamManager->customShotB.fFovStart = 40.0f * PI / 180.0f;
    gpGolfCamManager->customShotB.fFovEnd = gpGolfCamManager->customShotB.fFovStart;
    gpGolfCamManager->customShotB.fHeightOffset = 0.0f;
    gpGolfCamManager->customShotB.fRoll = 0.0f;
    gpGolfCamManager->customShotB.fUnread = 0.0f;
    gpGolfCamManager->customShotB.bDynamic = 1;
    gpGolfCamManager->customShotB.bShowGolfer = 0;
    gpGolfCamManager->customShotB.nLookAtKind = CAMPOINT_PIN;
    gpGolfCamManager->customShotB.nTrackMode = CAMTRACK_OFFSET_FLAT;
    gpGolfCamManager->customShotB.nHeightRef = CAMHEIGHT_NONE;
    gpGolfCamManager->customShotB.nFromPoint = CAMPOINT_PIN;
    gpGolfCamManager->customShotB.nToPoint = CAMPOINT_BALL_SPOT;
    gpGolfCamManager->customShotB.nStateType = CAMSTATE_POST_SHOT;
    gpGolfCamManager->customShotB.pPrev = NULL;
    pCameraController->script.pShot = &gpGolfCamManager->customShotA;
    pCameraController->script.pNextShot = &gpGolfCamManager->customShotB;
    pCameraController->script.nInterpType = CAMINTERP_CIRCLE;
    pCameraController->script.fInterpTime = 40.0f;
    pCameraController->script.nArcDir = CAMERA_ARC_ANGLE_DOWN;
    pCameraController->script.fCamTime = 0.00001f;
}

// The camera after a lesson's frame: runs the script, and starts the next turn round the pin when one is
// done.
void GolfCamera_ProcessTutorialWaitCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                        &pCameraController->customShot, 0, gSession.fFrameTime);
    if (pCameraController->script.pNextShot == NULL) {
        pCameraController->script.pShot = &gpGolfCamManager->customShotA;
        pCameraController->script.pNextShot = &gpGolfCamManager->customShotB;
        pCameraController->script.nInterpType = CAMINTERP_CIRCLE;
        pCameraController->script.fInterpTime = 40.0f;
        pCameraController->script.nArcDir = CAMERA_ARC_ANGLE_DOWN;
        pCameraController->script.fCamTime = 0.00001f;
    }
}

// The menus' camera: starts on a CAMSTATE_FE_GOLFER shot, which pSwingShot remembers.
void GolfCamera_InitFECamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    CameraChainLink* pLink;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    pCameraController->script.pShot = NULL;
    pCameraOrigin[0] = gPlayers[ePlayerID].Pos[0];
    pCameraOrigin[2] = gPlayers[ePlayerID].Pos[2];
    pCameraOrigin[1] = 1.5f;
    pCameraLookPoint[0] = pCameraOrigin[0] - 1.0f;
    pCameraLookPoint[1] = pCameraOrigin[1];
    pCameraLookPoint[2] = pCameraOrigin[2];
    pLink = DynamicCam_ChooseScript(0, CAMSTATE_FE_GOLFER, NULL);
    if (pLink != NULL) {
        CameraScript_InterpToNewScript(&pCameraController->script, pLink, ePlayerID, pCameraOrigin,
                                       pCameraLookPoint, CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
        pCameraController->pSwingShot = pLink;
        pCameraController->script.nModeStep = -1;
        pCameraController->script.nModeState = CAMSTATE_FE_GOLFER;
    }
}

// The menus' camera's frame: when another golfer is shown, or another screen shows him, it cuts to a shot
// for that screen, if it can another than the last one (pSwingShot). The script runs only while he is
// loaded.
void GolfCamera_ProcessFECamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    CameraChainLink* pLink;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    pLink = NULL;
    if (gpCrAPState->pShown != NULL && gpCrAPState->pShown->bLoaded
        && (pCameraController->script.nModeStep != gpCrAPState->pShown->nGolferId
            || (f32)pCameraController->script.nModeState != gpCrAPState->nScreenKind)) {
        switch (gpCrAPState->nScreenKind) {
        case FESCREEN_GOLFER_CYCLE:
            pLink = DynamicCam_ChooseScript(0, CAMSTATE_FE_GOLFER, pCameraController->pSwingShot);
            if (pLink == NULL) {
                pLink = DynamicCam_ChooseScript(0, CAMSTATE_FE_GOLFER, NULL);
            }
            break;
        case FESCREEN_1:
            if (Character_IsLeftHanded(gpCrAPState->pShown->pChar)) {
                pLink =
                        DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_1_LEFTY,
                                                pCameraController->pSwingShot);
                if (pLink == NULL) {
                    pLink = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_1_LEFTY, NULL);
                }
            } else {
                pLink = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_1, pCameraController->pSwingShot);
                if (pLink == NULL) {
                    pLink = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_1, NULL);
                }
            }
            break;
        case FESCREEN_2:
            pLink = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_2, pCameraController->pSwingShot);
            if (pLink == NULL) {
                pLink = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_2, NULL);
            }
            break;
        case FESCREEN_CRAP:
            pLink = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_IDLE, pCameraController->pSwingShot);
            if (pLink == NULL) {
                pLink = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_IDLE, NULL);
            }
            break;
        case FESCREEN_4:
            pLink = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_4, pCameraController->pSwingShot);
            if (pLink == NULL) {
                pLink = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_4, NULL);
            }
            break;
        }
        pCameraController->script.nModeState = gpCrAPState->nScreenKind;
        if (pLink == NULL) {
            return;
        }
        CameraScript_InterpToNewScript(&pCameraController->script, pLink, ePlayerID, pCameraOrigin,
                                       pCameraLookPoint, CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
        pCameraController->pSwingShot = pLink;
        pCameraController->script.nModeStep = gpCrAPState->pShown->nGolferId;
    }
    if (gpCrAPState->pShown->bLoaded) {
        CamScript_RunFEScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                              &pCameraController->customShot, 0, FRAME_TIME);
    }
}

// The create-a-player screen's camera goes to the shot called camName (for a female golfer also by that
// name with an f for its first letter), else to one for idleState (FE_eCrAPCameraState; zoom makes
// CRAPCAM_IDLE and CRAPCAM_2 his face). interp blends to it from the camera as it is, else it is a cut.
// undoInterp is not read.
void GolfCamera_SwitchCrAPCamera(CameraController_t* pCameraController, char* camName, int idleState,
                                 u8 interp, u8 zoom, int undoInterp) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    CameraChainLink* pLink;
    char oldCamChar;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    if (zoom && (idleState == CRAPCAM_IDLE || idleState == CRAPCAM_2)) {
        idleState = CRAPCAM_FACE;
    }
    pLink = NULL;
    if (camName != NULL) {
        pLink = DynamicCam_ChooseScriptByName(camName);
        if (pLink == NULL && gpCrAPState->pShown != NULL && gpCrAPState->pShown->pChar != NULL
            && gpCrAPState->pShown->pChar->nSlot == ANIM_SLOT_FEMALE) {
            oldCamChar = camName[0];
            camName[0] = 'f';
            pLink = DynamicCam_ChooseScriptByName(camName);
            camName[0] = oldCamChar;
        }
    }
    if (pLink == NULL) {
        if (idleState == CRAPCAM_IDLE) {
            pLink = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_IDLE, NULL);
        } else if (idleState == CRAPCAM_FACE) {
            pLink = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_FACE, NULL);
        } else if (idleState == CRAPCAM_2) {
            pLink = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_2, NULL);
        } else if (idleState == CRAPCAM_CLUBS) {
            pLink = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_CLUBS, NULL);
        } else if (idleState == CRAPCAM_BALL) {
            pLink = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_BALL, NULL);
        } else {
            pLink = NULL;
        }
    }
    if (pLink != NULL && pLink != pCameraController->script.pShot
        && pLink != pCameraController->script.pNextShot) {
        if (interp) {
            CameraScript_RecordCurrentCam(pCameraController->script.pRecordShot, pCameraOrigin,
                                          pCameraLookPoint, 0, &pCameraController->script, 0);
            pCameraController->script.pShot = pCameraController->script.pRecordShot;
            pCameraController->script.pNextShot = NULL;
            CameraScript_InterpToNewScript(&pCameraController->script, pLink, 0, pCameraOrigin,
                                           pCameraLookPoint, CAMINTERP_LERP, pLink->fInterpTime, 1000.0f,
                                           CAMEVENT_NONE, 0.0f);
        } else {
            CameraScript_InterpToNewScript(&pCameraController->script, pLink, 0, pCameraOrigin,
                                           pCameraLookPoint, CAMINTERP_CUT, 0.0f, 1000.0f, CAMEVENT_NONE,
                                           0.0f);
        }
    }
    pCameraController->script.nModeStep = gpCrAPState->pShown->nGolferId;
    pCameraController->script.nModeState = gpCrAPState->nScreenKind;
    if (gpCrAPState->pShown->bLoaded) {
        CamScript_RunFEScript(0, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                              &pCameraController->customShot, 0, FRAME_TIME);
    }
}

// The golfer bone camera, which nothing switches to: starts a CAMSTATE_ANY_SECOND_VIEW shot.
void GolfCamera_InitGolferBoneCamera(CameraController_t* pCameraController, int ePlayerID) {
    CameraController_StartScriptOfKind(pCameraController, ePlayerID, CAMSTATE_ANY_SECOND_VIEW);
}

// The golfer bone camera's frame: looks at the golfer's head (bone 10) from half a unit off along the
// bone's z axis, both 0.1 up its y axis. The script does not run.
void GolfCamera_ProcessGolferBoneCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    f32 (*boneMatrix)[4];
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    boneMatrix = Character_GetBoneMatrix(gPlayers[ePlayerID].pCharacterAnim, 10);
    LLMath_CopyVec(boneMatrix[3], pCameraLookPoint);
    LLMath_AddScale3(pCameraLookPoint, boneMatrix[1], 0.1f, pCameraLookPoint);
    Vec3_Scale(0.5f, boneMatrix[2], pCameraOrigin);
    LLMath_Add3(boneMatrix[3], pCameraOrigin, pCameraOrigin);
    LLMath_AddScale3(pCameraOrigin, boneMatrix[1], 0.1f, pCameraOrigin);
    pCameraOrigin[3] = 1.0f;
    LLMath_Negate3(boneMatrix[0], pCameraController->vSide);
}

// Where the zoom-to-aim camera's move starts and ends. startingPosition: from the player's ball
// customShot.fDist towards the target and fSideOffset across, at the height of customShot.vLook.
// endPosition: on the line from there to the target, short of it by the tuning's fZoomToAimBack
// (fZoomToAimPuttBack on a putt), more for a narrower lens, less when the ball is near the target
// (fZoomToAimNearRange); its height is left at 0. Out of bounds it comes in to where the line crosses the
// boundary, or without a crossing goes as far behind the ball as startingPosition is ahead, and the
// function returns 1. It is startingPosition when it would lie behind that.
static u8 GolfCamera_ZoomCamGetStartAndEndVecs(CameraController_t* pCameraController, int ePlayerID,
                                               f32* pCameraOrigin, f32* startingPosition, f32* endPosition) {
    f32 targetPos[4];
    f32 playerToAim[4];
    f32 playerToAimScaled[4];
    f32 zoomDir[4];
    f32 startToEnd[4];
    f32 intersect[4];
    f32* pPlayerPos;
    u8 intersectedBoundary;
    f32 playerToAimDist;
    f32 zoomToAimDist;
    f32 fNearDist;
    TNetwork* network;
    intersectedBoundary = 0;
    Ter_GetTGD();
    LLMath_CopyVec(gPlayers[ePlayerID].bouncePos, targetPos);
    pPlayerPos = gPlayers[ePlayerID].Pos;
    LLMath_Subtract3(targetPos, pPlayerPos, playerToAim);
    playerToAim[1] = 0.0f;
    playerToAimDist = Math_Sqrt(LLMath_LengthSquared3(playerToAim));
    if (playerToAim[0] != 0.0f || playerToAim[1] != 0.0f || playerToAim[2] != 0.0f) {
        LLMath_Normalize3(playerToAim, playerToAim);
    }
    Vec3_Scale(pCameraController->customShot.fDist, playerToAim, playerToAimScaled);
    LLMath_Add3(pPlayerPos, playerToAimScaled, startingPosition);
    startingPosition[0] += pCameraController->customShot.fSideOffset
            * -LLMath_DotProduct3(playerToAim, gGolfCamAxisZ);
    startingPosition[2] += pCameraController->customShot.fSideOffset
            * LLMath_DotProduct3(playerToAim, gGolfCamAxisX);
    startingPosition[1] = pCameraController->customShot.vLook[1];
    LLMath_Subtract3(targetPos, startingPosition, zoomDir);
    zoomDir[1] = 0.0f;
    if (zoomDir[0] != 0.0f || zoomDir[1] != 0.0f || zoomDir[2] != 0.0f) {
        LLMath_Normalize3(zoomDir, zoomDir);
    }
    if (gPlayers[ePlayerID].type != SHOT_TYPE_PUTT_e) {
        zoomToAimDist = gpCamTuning->fZoomToAimBack;
    } else {
        zoomToAimDist = gpCamTuning->fZoomToAimPuttBack;
    }
    zoomToAimDist *= 1.0f
            / Camera_GetLensFovScale(
                    RC_spGetRenderCtxCamera(
                            ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])));
    if (zoomToAimDist + gpCamTuning->fZoomToAimNearRange > playerToAimDist
        && gPlayers[ePlayerID].type != SHOT_TYPE_PUTT_e) {
        if (zoomToAimDist > playerToAimDist) {
            zoomToAimDist = gpCamTuning->fZoomToAimNearShare * playerToAimDist;
        } else {
            fNearDist = gpCamTuning->fZoomToAimNearShare * playerToAimDist;
            zoomToAimDist = ((playerToAimDist - zoomToAimDist) / gpCamTuning->fZoomToAimNearRange)
                    * (zoomToAimDist - fNearDist) + fNearDist;
        }
    }
    endPosition[0] = targetPos[0] - zoomDir[0] * zoomToAimDist;
    endPosition[2] = targetPos[2] - zoomDir[2] * zoomToAimDist;
    endPosition[1] = 0.0f;
    if (!PlaceBall_CheckInBounds(endPosition)) {
        network = PlaceBall_GetPlaceBallNetwork();
        if (network != NULL) {
            if (Network_LineNetworkIntersection(endPosition, startingPosition, network, network->nNumNodes,
                                                intersect)) {
                intersectedBoundary = 1;
                endPosition[0] = intersect[0];
                endPosition[2] = intersect[2];
            } else if (Ter_CollisionWithOOBNetwork(endPosition, startingPosition, intersect)) {
                intersectedBoundary = 1;
                endPosition[0] = intersect[0];
                endPosition[2] = intersect[2];
            } else {
                intersectedBoundary = 1;
                endPosition[0] = gPlayers[ePlayerID].Pos[0]
                        + (gPlayers[ePlayerID].Pos[0] - startingPosition[0]);
                endPosition[2] = gPlayers[ePlayerID].Pos[2]
                        + (gPlayers[ePlayerID].Pos[2] - startingPosition[2]);
            }
        } else if (Ter_CollisionWithOOBNetwork(endPosition, startingPosition, intersect)) {
            intersectedBoundary = 1;
            endPosition[0] = intersect[0];
            endPosition[2] = intersect[2];
        } else {
            intersectedBoundary = 1;
            endPosition[0] = gPlayers[ePlayerID].Pos[0] + (gPlayers[ePlayerID].Pos[0] - startingPosition[0]);
            endPosition[2] = gPlayers[ePlayerID].Pos[2] + (gPlayers[ePlayerID].Pos[2] - startingPosition[2]);
        }
    }
    LLMath_Subtract3(endPosition, pCameraOrigin, zoomDir);
    zoomDir[1] = 0.0f;
    LLMath_Subtract3(targetPos, startingPosition, playerToAim);
    LLMath_Subtract3(endPosition, startingPosition, startToEnd);
    startToEnd[1] = 0.0f;
    playerToAim[1] = 0.0f;
    if (LLMath_DotProduct3(playerToAim, startToEnd) < 0.0f) {
        endPosition[0] = startingPosition[0];
        endPosition[2] = startingPosition[2];
        LLMath_Subtract3(endPosition, pCameraOrigin, zoomDir);
        zoomDir[1] = 0.0f;
    }
    return intersectedBoundary;
}

// Whether this shot's special swing camera is a matrix camera, which starts at the hit.
static u8 GolfCamera_ChooseImpactMatrixCam(CameraController_t* pCameraController, int ePlayerID) {
    CameraController_GetCameraOrigin(pCameraController);
    if (pCameraController->nSpecialSwingType == SPECIALSWING_MATRIX) {
        return 1;
    }
    if (pCameraController->nSpecialSwingType == SPECIALSWING_MATRIX_REVERSE) {
        return 1;
    }
    return pCameraController->nSpecialSwingType == SPECIALSWING_MATRIX_LONG;
}

// Whether this shot's special swing camera replays the swing (GolfCamera_InitReplaySwingCamera).
u8 GolfCamera_Choose3ShotCam(CameraController_t* pCameraController, int ePlayerID) {
    CameraController_GetCameraOrigin(pCameraController);
    if (pCameraController->nSpecialSwingType == SPECIALSWING_3_SWINGS) {
        return 1;
    }
    if (pCameraController->nSpecialSwingType == SPECIALSWING_2_SWINGS) {
        return 1;
    }
    if (pCameraController->nSpecialSwingType == SPECIALSWING_3_SWINGS_SLOW_LAST) {
        return 1;
    }
    if (pCameraController->nSpecialSwingType == SPECIALSWING_SUPER_SWING) {
        return 1;
    }
    if (pCameraController->nSpecialSwingType == SPECIALSWING_SLOW_BACKSWING) {
        return 1;
    }
    return pCameraController->nSpecialSwingType == SPECIALSWING_SLOW_DOWNSWING;
}

// Whether this shot's special swing camera is the comic camera, with three panels or nine.
u8 GolfCamera_Choose3ScreenCam(CameraController_t* pCameraController, int ePlayerID) {
    if (pCameraController->nSpecialSwingType == SPECIALSWING_3SCREEN) {
        return 1;
    }
    return pCameraController->nSpecialSwingType == SPECIALSWING_9SCREEN;
}

// Whether this shot's special swing camera is the heartbeat camera.
u8 GolfCamera_ChooseHeartBeatCam(CameraController_t* pCameraController, int ePlayerID) {
    return pCameraController->nSpecialSwingType == SPECIALSWING_HEART_BEAT;
}

// Whether this shot's special swing camera is the shutter camera.
u8 GolfCamera_ChooseShutterCam(CameraController_t* pCameraController, int ePlayerID) {
    return pCameraController->nSpecialSwingType == SPECIALSWING_SHUTTER;
}

// Whether this shot's special swing camera is the super zoom, which starts at the hit.
static u8 GolfCamera_ChooseSuperZoomCam(CameraController_t* pCameraController, int ePlayerID) {
    if (pCameraController->nSpecialSwingType == SPECIALSWING_SUPER_ZOOM) {
        return 1;
    }
    return pCameraController->nSpecialSwingType == SPECIALSWING_SUPER_ZOOM_REVERSE;
}

// How many of the swing's replays are over (GolfCamera_PickNextSwingReplayCam).
int GolfCamera_NumCompletedReplayCams(CameraController_t* pCameraController) {
    return pCameraController->script.nModeStep;
}

// Whether the target is at a steep slope from the ball: at least inclineSlope up to it, or declineSlope
// down. The slope is the height over the x distance alone, and with no x distance the answer is no.
static u8 GolfCamera_SteepSlopeCamCheckSlope(CameraController_t* pCameraController, int ePlayerID, f32 inclineSlope,
                                             f32 declineSlope) {
    f32 dx = gPlayers[ePlayerID].targetPos[0] - gPlayers[ePlayerID].ball.vPos[0];
    f32 dy = gPlayers[ePlayerID].targetPos[1] - gPlayers[ePlayerID].ball.vPos[1];
    f32 slope;
    if (fabs(dx) < 1e-6f) {
        return 0;
    }
    slope = fabs(dy / dx);
    if (dy > 0.0f) {
        if (slope < inclineSlope) {
            return 0;
        }
    } else {
        if (slope < declineSlope) {
            return 0;
        }
    }
    return 1;
}

// Whether the ground hides the player's target from the camera.
static u8 GolfCamera_SteepSlopeCamCheckCollision(CameraController_t* pCameraController, int ePlayerID) {
    f32 collisionPoint[4];
    f32 surfaceNormal[4];
    const TGD_MaterialInfo* pSurfaceInfo;
    TGD_ObjectInstanceInfo* pSurfaceObject;
    return Ter_CheckForGroundCollision(gPlayers[ePlayerID].ball.pCourse, pCameraController->vOrigin,
                                       gPlayers[ePlayerID].targetPos, collisionPoint, surfaceNormal,
                                       &pSurfaceInfo, &pSurfaceObject);
}

// Whether the steep-slope camera should stand in for the elevator camera: not with the putter; with the
// tuning's bCheckSlope on, when the target is at a steep slope; with it off, when the ground hides the
// target (bCheckTerrain) or it is off the screen.
u8 GolfCamera_NeedSteepSlopeCam(CameraController_t* pCameraController, int ePlayerID) {
    u8 runThisCamera;
    if (gPlayers[ePlayerID].club == CLUB_PUTTER_e) {
        return 0;
    }
    runThisCamera = 0;
    if (gpCamTuning->bCheckSlope) {
        runThisCamera =
                GolfCamera_SteepSlopeCamCheckSlope(pCameraController, ePlayerID, gpCamTuning->fSlopeUp,
                                                   gpCamTuning->fSlopeDown);
        if (!runThisCamera) {
            return 0;
        }
    }
    if (!runThisCamera && gpCamTuning->bCheckTerrain) {
        runThisCamera = GolfCamera_SteepSlopeCamCheckCollision(pCameraController, ePlayerID);
    }
    if (!runThisCamera) {
        runThisCamera = CameraController_TargetIsOnScreen(ePlayerID) == 0;
    }
    return runThisCamera;
}

// The steep-slope camera looks at the target from behind the ball. Each try steps back from the target, and
// down when it looks up or up when it looks down, until the ground does not hide the target, and then on to
// about as many tries as the last call took. The limit is that many, one more when the target has moved, or
// on the first call the tuning's nSteepSlopeMaxTries. The camera and its look point then move there, no
// faster than fSteepSlopeMaxCamMove and fSteepSlopeMaxAimMove a call and no steeper than
// GolfCamera_ClampLookAngle lets them.
static void GolfCamera_ComputeSteepSlopeCamVectors(CameraController_t* pCameraController, int ePlayerID) {
    f32 targetPos[4];
    f32 lastGoodCamPos[4];
    f32 lastGoodCamLookPoint[4];
    f32 prevCamPos[4];
    f32 prevTarget[4];
    f32 camPos[4];
    f32 offsetPlayerPos[4];
    f32 lookVect[4];
    f32 lookVectNormalized[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 collisionPoint[4];
    f32 surfaceNormal[4];
    const TGD_MaterialInfo* pSurfaceInfo;
    TGD_ObjectInstanceInfo* pSurfaceObject;
    int nMaxTries;
    int maxIter;
    u8 lookingUp;
    Ball* pBall;
    int iter;
    u8 done;
    u8 almostDone;
    f32* pPlayerTarget;
    u8 gotCollision;
    f32 distBack;
    pPlayerTarget = gPlayers[ePlayerID].targetPos;
    LLMath_CopyVec(pPlayerTarget, targetPos);
    pBall = &gPlayers[ePlayerID].ball;
    if (gSteepSlopeCamLastTries == -1) {
        LLMath_CopyVec3(pPlayerTarget, gSteepSlopeCamLastTarget);
        nMaxTries = gpCamTuning->nSteepSlopeMaxTries;
    } else if (LLMath_SquareDistanceBetween3(gSteepSlopeCamLastTarget, pPlayerTarget) > 0.1f) {
        LLMath_CopyVec3(pPlayerTarget, gSteepSlopeCamLastTarget);
        nMaxTries = (gSteepSlopeCamLastTries + 1 <= gpCamTuning->nSteepSlopeMaxTries)
                ? gSteepSlopeCamLastTries + 1 : gpCamTuning->nSteepSlopeMaxTries;
    } else {
        nMaxTries = gSteepSlopeCamLastTries;
    }
    maxIter = (nMaxTries > 2) ? nMaxTries : 2;
    offsetPlayerPos[0] = gpCamTuning->fSteepSlopeOffsetX + gPlayers[ePlayerID].ball.vPos[0];
    offsetPlayerPos[1] = gpCamTuning->fSteepSlopeHeight + gPlayers[ePlayerID].ball.vPos[1];
    offsetPlayerPos[2] = gPlayers[ePlayerID].ball.vPos[2];
    offsetPlayerPos[3] = 0.0f;
    LLMath_Subtract3(targetPos, offsetPlayerPos, lookVect);
    if (lookVect[0] != 0.0f || lookVect[1] != 0.0f || lookVect[2] != 0.0f) {
        LLMath_Normalize3(lookVect, lookVectNormalized);
    } else {
        lookVectNormalized[0] = 0.0f;
        lookVectNormalized[1] = 0.0f;
        lookVectNormalized[2] = 0.0f;
    }
    if (lookVect[1] > 0.0f) {
        lookingUp = 1;
    } else {
        lookingUp = 0;
    }
    distBack = gpCamTuning->fSteepSlopeBack;
    LLMath_AddScale3(offsetPlayerPos, lookVectNormalized, -distBack, camPos);
    LLMath_CopyVec3(pCameraController->vOrigin, lastGoodCamPos);
    LLMath_CopyVec3(pCameraController->vLookPoint, lastGoodCamLookPoint);
    iter = 0;
    done = 0;
    almostDone = 0;
    while (!done && iter < maxIter) {
        camPos[1] = (pBall->vPos[1] + 0.1f <= camPos[1]) ? camPos[1] : pBall->vPos[1] + 0.1f;
        LLMath_CopyVec3(pCameraController->vOrigin, prevCamPos);
        LLMath_CopyVec3(pCameraController->vLookPoint, prevTarget);
        LLMath_CopyVec3(camPos, pCameraController->vOrigin);
        LLMath_CopyVec3(targetPos, pCameraController->vLookPoint);
        RC_UpdateCurrentScreenMatrices();
        RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
        gotCollision =
                Ter_CheckForGroundCollision(pBall->pCourse, camPos, targetPos, collisionPoint, surfaceNormal,
                                            &pSurfaceInfo, &pSurfaceObject);
        CameraController_BallIsOnScreen(ePlayerID);
        if (gotCollision || almostDone) {
            distBack += gpCamTuning->fSteepSlopeBackStep;
            LLMath_AddScale3(offsetPlayerPos, lookVectNormalized, -distBack, camPos);
            if (lookingUp) {
                camPos[1] -= gpCamTuning->fSteepSlopeHeightStep;
            } else {
                camPos[1] += gpCamTuning->fSteepSlopeHeightStep;
            }
        } else {
            almostDone = 1;
        }
        if (almostDone && iter >= gSteepSlopeCamLastTries - 2) {
            done = 1;
        }
        iter++;
    }
    gSteepSlopeCamLastTries = iter;
    GolfCamera_LimitPositionChange(lastGoodCamPos, pCameraController->vOrigin, pCameraController->vOrigin,
                                   gpCamTuning->fSteepSlopeMaxCamMove);
    GolfCamera_LimitPositionChange(lastGoodCamLookPoint, pCameraController->vLookPoint,
                                   pCameraController->vLookPoint, gpCamTuning->fSteepSlopeMaxAimMove);
    GolfCamera_ClampLookAngle(pCameraController->vOrigin, pCameraController->vLookPoint,
                              pCameraController->vLookPoint);
}

// When target is seen from origin at a steeper angle than the tuning's fMaxPitchUp or fMaxPitchDown,
// newTarget is target turned about origin to that angle. Else newTarget is left as it was.
static void GolfCamera_ClampLookAngle(f32* origin, f32* target, f32* newTarget) {
    f32 rotationQuat[4];
    f32 rotationAxis[4];
    f32 xzVect[4];
    f32 xzVectNormalized[4];
    f32 lookVect[4];
    f32 lookVectNormalized[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 newLook[4];
    f32 rotateLookBy;
    f32 maxUpAngle = PI * gpCamTuning->fMaxPitchUp / 180.0f;
    f32 maxDownAngle = PI * gpCamTuning->fMaxPitchDown / 180.0f;
    f32 angle;
    u8 boClampLookAngle;
    LLMath_Subtract3(target, origin, lookVect);
    xzVect[0] = lookVect[0];
    xzVect[1] = 0.0f;
    xzVect[2] = lookVect[2];
    xzVect[3] = 0.0f;
    if (lookVect[0] != 0.0f || lookVect[1] != 0.0f || lookVect[2] != 0.0f) {
        LLMath_Normalize3(lookVect, lookVectNormalized);
    } else {
        lookVectNormalized[0] = 0.0f;
        lookVectNormalized[1] = 0.0f;
        lookVectNormalized[2] = 0.0f;
    }
    if (xzVect[0] != 0.0f || xzVect[1] != 0.0f || xzVect[2] != 0.0f) {
        LLMath_Normalize3(xzVect, xzVectNormalized);
    } else {
        xzVectNormalized[0] = 0.0f;
        xzVectNormalized[1] = 0.0f;
        xzVectNormalized[2] = 0.0f;
    }
    angle =
            acosf((LLMath_DotProduct3(lookVectNormalized, xzVectNormalized) < -1.0f) ? -1.0f
                  : ((LLMath_DotProduct3(lookVectNormalized, xzVectNormalized) > 1.0f) ? 1.0f
                     : LLMath_DotProduct3(lookVectNormalized, xzVectNormalized)));
    boClampLookAngle = 0;
    if (lookVect[1] > 0.0f && angle > maxUpAngle) {
        rotateLookBy = angle - maxUpAngle;
        boClampLookAngle = 1;
    } else if (lookVect[1] < 0.0f && angle > maxDownAngle) {
        boClampLookAngle = 1;
        rotateLookBy = angle - maxDownAngle;
    }
    if (boClampLookAngle) {
        vec4flt_CrossProduct(lookVectNormalized, xzVectNormalized, rotationAxis);
        if (rotationAxis[0] != 0.0f || rotationAxis[1] != 0.0f || rotationAxis[2] != 0.0f) {
            LLMath_Normalize3(rotationAxis, rotationAxis);
        }
        LLMath_Scale(rotateLookBy, rotationAxis, rotationAxis);
        Quat_BuildFromVector(rotationAxis, rotationQuat);
        lookVect[3] = 0.0f;
        Quat_RotateVector(rotationQuat, lookVect, newLook);
        LLMath_Add3(origin, newLook, newTarget);
    }
}

// newToPos is toPos, or the point maxDist along the way to it from fromPos when it is farther off; 1 if so.
static int GolfCamera_LimitPositionChange(f32* fromPos, f32* toPos, f32* newToPos, f32 maxDist) {
    int retValue = 0;
    f32 diff[4];
    f32 scaledDiff[4];
    f32 dist;
    LLMath_Subtract3(toPos, fromPos, diff);
    dist = Math_Sqrt(LLMath_LengthSquared3(diff));
    if (dist > maxDist && dist > 1e-6f) {
        Vec3_Scale(maxDist / dist, diff, scaledDiff);
        LLMath_Add3(fromPos, scaledDiff, newToPos);
        retValue = 1;
    } else {
        vec4flt_Copy3(toPos, newToPos);
    }
    return retValue;
}

// A shot of alternate swing camera num (AlternateSwing), or of the next one after it that has any; NULL
// with none, and in speed golf.
static CameraChainLink* GolfCamera_GetAlternateSwingCamera(int num, int ePlayerID) {
    int i;
    CameraChainLink* newLink;
    if (GM_GetModeType() != GM_SpeedGolfMatch_mode && GM_GetModeType() != GM_SpeedGolfPoints_mode
        && GM_GetModeType() != GM_SpeedGolf_mode) {
        for (i = num; i <= ALTSWING_LAST; i++) {
            newLink = DynamicCam_ChooseScript(ePlayerID, i + (CAMSTATE_ALT_SWING_1 - ALTSWING_FIRST), NULL);
            if (newLink != NULL) {
                return newLink;
            }
        }
    }
    return NULL;
}

// The button for another swing camera: goes to the next alternate swing camera, round from the last to the
// first. ALTSWING_SAVED_SHOT, or one with no shot, is the swing camera's own shot (pSwingShot). Not while
// the camera is on its way to another shot, unless that move waits for the flight or the downswing.
void GolfCamera_vSwitchToNextAlternateSwingCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    CameraChainLink* newLink;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    if (pCameraController->script.pNextShot != NULL
        && pCameraController->script.nInterpType != CAMINTERP_LERP_IN_FLIGHT
        && pCameraController->script.nInterpType != CAMINTERP_LERP_ON_DOWNSWING
        && pCameraController->script.nInterpType != CAMINTERP_ARC_IN_FLIGHT
        && pCameraController->script.nInterpType != CAMINTERP_ARC_ON_DOWNSWING) {
        return;
    }
    pCameraController->nAlternateSwing++;
    if (pCameraController->nAlternateSwing > ALTSWING_LAST) {
        pCameraController->nAlternateSwing = ALTSWING_FIRST;
    }
    newLink = GolfCamera_GetAlternateSwingCamera(pCameraController->nAlternateSwing, ePlayerID);
    if (newLink != NULL && pCameraController->nAlternateSwing != ALTSWING_SAVED_SHOT) {
        CameraScript_InterpToNewScript(&pCameraController->script, newLink, ePlayerID, pCameraOrigin,
                                       pCameraLookPoint, newLink->nInterpType, newLink->fInterpTime, 1000.0f,
                                       CAMEVENT_NONE, 0.0f);
    } else if (pCameraController->pSwingShot != NULL
               && pCameraController->pSwingShot != pCameraController->script.pShot) {
        if (pCameraController->script.pShot != NULL) {
            CameraScript_InterpToNewScript(&pCameraController->script, pCameraController->pSwingShot,
                                           ePlayerID, pCameraOrigin, pCameraLookPoint,
                                           pCameraController->script.pShot->nInterpType,
                                           pCameraController->script.pShot->fInterpTime, 1000.0f,
                                           CAMEVENT_NONE, 0.0f);
        } else {
            CameraScript_InterpToNewScript(&pCameraController->script, pCameraController->pSwingShot,
                                           ePlayerID, pCameraOrigin, pCameraLookPoint, CAMINTERP_CUT, 0.0f,
                                           1000.0f, CAMEVENT_NONE, 0.0f);
        }
    }
}

// The matrix camera goes round lookAt between two shots made here: the near side, where the camera is, and
// the far side of lookAt (or a CAMSTATE_MATRIX_SWING shot, where there is one). SPECIALSWING_MATRIX goes
// from near to far, SPECIALSWING_MATRIX_REVERSE from far to near, and SPECIALSWING_MATRIX_LONG a full turn
// in twice the time. The shots made here keep the view's field of view, less what a GameBreaker adds. Both
// lead back to the shot before (pPrev).
static void GolfCamera_CreateMatrixCamera(CameraController_t* pCameraController, f32* cameraOrigin,
                                          f32* lookAt, int ePlayerID) {
    f32 vFarSide[4];
    f32 vNearSide[4];
    char szShotName[] = "MATRIX CAM";
    f32 fFovChange;
    CameraChainLink* pMatrixShot;
    int nPath;          // 0 from the near side to the far side, 1 back from there, 2 all the way round
    LLMath_CopyVec(cameraOrigin, vNearSide);
    LLMath_Subtract3(lookAt, vNearSide, vFarSide);
    vFarSide[1] = 0.0f;
    LLMath_Add3(lookAt, vFarSide, vFarSide);
    vFarSide[1] = vNearSide[1];
    Mem_set(&gpGolfCamManager->customShotA, 0, sizeof(CameraChainLink) * 2);
    strcpy(gpGolfCamManager->customShotA.szName, szShotName);
    vec4flt_Copy3(vNearSide, gpGolfCamManager->customShotA.vPos);
    vec4flt_Copy3(lookAt, gpGolfCamManager->customShotA.vLook);
    gpGolfCamManager->customShotA.pNext = NULL;
    gpGolfCamManager->customShotA.fDist = 0.0f;
    gpGolfCamManager->customShotA.fSideOffset = 0.0f;
    gpGolfCamManager->customShotA.fLookSideOffset = 0.0f;
    gpGolfCamManager->customShotA.fLookUpOffset = 0.0f;
    gpGolfCamManager->customShotA.fMinHeight = 0.2f;
    gpGolfCamManager->customShotA.fMaxHeight = 20.0f;
    fFovChange = GameEffects_FieldOfViewChange();
    gpGolfCamManager->customShotA.fFovStart =
            CA_fGetCameraFieldOfView(
                    RC_spGetRenderCtxCamera(
                            ViewController_GetIndexedViewController(
                                    gPlayers[ePlayerID].viewControllerID[0])->pRenderContext)) - fFovChange;
    gpGolfCamManager->customShotA.fFovEnd = gpGolfCamManager->customShotA.fFovStart;
    gpGolfCamManager->customShotA.fHeightOffset = 0.0f;
    gpGolfCamManager->customShotA.fLength = 1.0f;
    gpGolfCamManager->customShotA.fRoll = 0.0f;
    gpGolfCamManager->customShotA.fUnread = 0.0f;
    gpGolfCamManager->customShotA.bDynamic = 0;
    gpGolfCamManager->customShotA.bShowGolfer = 1;
    gpGolfCamManager->customShotA.nLookAtKind = CAMPOINT_SHOT_POINT;
    gpGolfCamManager->customShotA.nTrackMode = CAMTRACK_FIXED;
    gpGolfCamManager->customShotA.nHeightRef = CAMHEIGHT_NONE;
    gpGolfCamManager->customShotA.nStateType = CAMSTATE_SWING;
    gpGolfCamManager->customShotA.pPrev = pCameraController->script.pShot;
    gpGolfCamManager->customShotA.fBlur = 0.0f;
    pMatrixShot = DynamicCam_ChooseScript(ePlayerID, CAMSTATE_MATRIX_SWING, NULL);
    if (pMatrixShot != NULL) {
        Mem_cpy(&gpGolfCamManager->customShotB, pMatrixShot, sizeof(CameraChainLink));
        gpGolfCamManager->customShotB.pNext = NULL;
        gpGolfCamManager->customShotB.pPrev = pCameraController->script.pShot;
        gpGolfCamManager->customShotB.nStateType = CAMSTATE_SWING;
        gpGolfCamManager->customShotB.fBlur = 0.0f;
        gpGolfCamManager->customShotB.fLength = 1.0f;
    } else {
        strcpy(gpGolfCamManager->customShotB.szName, szShotName);
        vec4flt_Copy3(vFarSide, gpGolfCamManager->customShotB.vPos);
        vec4flt_Copy3(lookAt, gpGolfCamManager->customShotB.vLook);
        gpGolfCamManager->customShotB.pNext = NULL;
        gpGolfCamManager->customShotB.fDist = 0.0f;
        gpGolfCamManager->customShotB.fSideOffset = 0.0f;
        gpGolfCamManager->customShotB.fLookSideOffset = 0.0f;
        gpGolfCamManager->customShotB.fLookUpOffset = 0.0f;
        gpGolfCamManager->customShotB.fMinHeight = 0.2f;
        gpGolfCamManager->customShotB.fMaxHeight = 20.0f;
        gpGolfCamManager->customShotB.fFovStart = gpGolfCamManager->customShotA.fFovStart;
        gpGolfCamManager->customShotB.fFovEnd = gpGolfCamManager->customShotB.fFovStart;
        gpGolfCamManager->customShotB.fHeightOffset = 0.0f;
        gpGolfCamManager->customShotB.fLength = 1.0f;
        gpGolfCamManager->customShotB.fRoll = 0.0f;
        gpGolfCamManager->customShotB.fUnread = 0.0f;
        gpGolfCamManager->customShotB.bDynamic = 0;
        gpGolfCamManager->customShotB.bShowGolfer = 1;
        gpGolfCamManager->customShotB.nLookAtKind = CAMPOINT_SHOT_POINT;
        gpGolfCamManager->customShotB.nTrackMode = CAMTRACK_FIXED;
        gpGolfCamManager->customShotB.nHeightRef = CAMHEIGHT_NONE;
        gpGolfCamManager->customShotB.nStateType = CAMSTATE_SWING;
        gpGolfCamManager->customShotB.pPrev = pCameraController->script.pShot;
        gpGolfCamManager->customShotB.fBlur = 0.0f;
    }
    switch (pCameraController->nSpecialSwingType) {
    case SPECIALSWING_MATRIX:
        nPath = 0;
        break;
    case SPECIALSWING_MATRIX_REVERSE:
        nPath = 1;
        break;
    case SPECIALSWING_MATRIX_LONG:
    default:
        nPath = 2;
        break;
    }
    if (nPath == 0) {
        pCameraController->script.pShot = &gpGolfCamManager->customShotA;
        pCameraController->script.pNextShot = &gpGolfCamManager->customShotB;
        pCameraController->script.fInterpTime = gpCamTuning->fMatrixBlendTime;
        pCameraController->script.nInterpType = CAMINTERP_ARC;
        if (CameraScript_FlipCameraForLefty(ePlayerID, NULL)) {
            pCameraController->script.nArcDir = CAMERA_ARC_ANGLE_UP;
        } else {
            pCameraController->script.nArcDir = CAMERA_ARC_ANGLE_DOWN;
        }
    } else if (nPath == 1) {
        pCameraController->script.pShot = &gpGolfCamManager->customShotB;
        pCameraController->script.pNextShot = &gpGolfCamManager->customShotA;
        pCameraController->script.fInterpTime = gpCamTuning->fMatrixBlendTime;
        pCameraController->script.nInterpType = CAMINTERP_ARC;
        if (CameraScript_FlipCameraForLefty(ePlayerID, NULL)) {
            pCameraController->script.nArcDir = CAMERA_ARC_ANGLE_DOWN;
        } else {
            pCameraController->script.nArcDir = CAMERA_ARC_ANGLE_DOWN;
        }
    } else {
        pCameraController->script.pShot = &gpGolfCamManager->customShotA;
        pCameraController->script.pNextShot = &gpGolfCamManager->customShotB;
        pCameraController->script.nInterpType = CAMINTERP_CIRCLE;
        pCameraController->script.fInterpTime = 2.0f * gpCamTuning->fMatrixBlendTime;
        if (CameraScript_FlipCameraForLefty(ePlayerID, NULL)) {
            pCameraController->script.nArcDir = CAMERA_ARC_ANGLE_UP;
        } else {
            pCameraController->script.nArcDir = CAMERA_ARC_ANGLE_DOWN;
        }
    }
    pCameraController->script.fCamTime = 0.00001f;
    if (pCameraController->pSequence != NULL) {
        pCameraController->script.pNextShot->fLength = pCameraController->pSequence->fLength;
    } else {
        pCameraController->script.pNextShot->fLength = 0.5f;
    }
    pCameraController->script.pNextShot->fLength = 1.0f;    // replaces the length set just above
}

// The matrix camera's frame. When its move is over, time runs on, and the camera cuts back to the shot
// before after the tuning's fReturnBlendTime. Returns how far the script goes: fMatrixStepTime at a time,
// each after that long a wait (or a frame every frame, when that is 0), and nothing while paused.
static f32 GolfCamera_UpdateMatrixCamera(CameraController_t* pCameraController, f32* cameraOrigin,
                                         f32* lookAt, int ePlayerID) {
    f32 timeStep = 0.0f;
    CameraChainLink* pPrevShot;
    if (gSession.nPaused == 0) {
        PostFx_SetBlur(1, ViewController_GetCurrentViewControllerID(), 0.0f, gpCamTuning->fMatrixBlur);
    }
    if (pCameraController->script.pNextShot == NULL) {
        gpGolfCamManager->bMatrixCam = 0;
        SKATime_UnPause(&gPlayers[ePlayerID].pCharacterAnim->anim);
        EVENT_Trigger(ePlayerID, kEventID_EndMatrixCam, NULL, -1);
        EVENT_Trigger(ePlayerID, kEventID_SpecialSwingEnded, NULL, 1);
        pPrevShot = pCameraController->script.pShot->pPrev;
        if (pPrevShot != NULL) {
            Mem_cpy(&pCameraController->customShot, pPrevShot, sizeof(CameraChainLink));
            pCameraController->customShot.pPrev = pPrevShot;
            pCameraController->script.pNextShot = &pCameraController->customShot;
            pCameraController->script.fCamTime = 0.0f;
            pCameraController->script.fInterpTime = gpCamTuning->fReturnBlendTime;
            pCameraController->script.nInterpType = CAMINTERP_CUT;
            if (pCameraController->pSequence != NULL) {
                pCameraController->script.pNextShot->fLength = pCameraController->pSequence->fLength
                        - gpCamTuning->fReturnBlendTime;
            } else {
                pCameraController->script.pNextShot->fLength = gpCamTuning->fReturnBlendTime;
            }
            pCameraController->script.pNextShot->pPrev = pPrevShot;
        }
    }
    if (gSession.nPaused == 0) {
        if (gpCamTuning->fMatrixStepTime) {
            if (pCameraController->script.fModeProgress > gpCamTuning->fMatrixStepTime) {
                timeStep = gpCamTuning->fMatrixStepTime;
                pCameraController->script.fModeProgress = 0.0f;
            } else {
                timeStep = 0.0f;
                pCameraController->script.fModeProgress += FRAME_TIME;
            }
        } else {
            timeStep = FRAME_TIME;
        }
    }
    return timeStep;
}

// The super zoom looks at lookAt from where the camera is, or from the far side of lookAt for
// SPECIALSWING_SUPER_ZOOM_REVERSE, and its lens goes from the tuning's fSuperZoomStartFov to the view's own
// field of view, less what a GameBreaker adds (kept in the tuning's fSuperZoomEndFov), as the view makes
// one full roll. Both of its shots lead back to the shot before (pPrev).
static void GolfCamera_CreateSuperZoomCamera(CameraController_t* pCameraController, f32* cameraOrigin,
                                             f32* lookAt, int ePlayerID) {
    f32 vFarSide[4];
    f32 vNearSide[4];
    char szShotName[] = "SUPER ZOOM";
    f32 fFovChange;
    sCameraTuningVars* pTuning;
    LLMath_CopyVec(cameraOrigin, vNearSide);
    LLMath_Subtract3(lookAt, vNearSide, vFarSide);
    vFarSide[1] = 0.0f;
    LLMath_Add3(lookAt, vFarSide, vFarSide);
    vFarSide[1] = vNearSide[1];
    strcpy(gpGolfCamManager->customShotA.szName, szShotName);
    if (pCameraController->nSpecialSwingType == SPECIALSWING_SUPER_ZOOM) {
        vec4flt_Copy3(cameraOrigin, gpGolfCamManager->customShotA.vPos);
    } else {
        vec4flt_Copy3(vFarSide, gpGolfCamManager->customShotA.vPos);
    }
    vec4flt_Copy3(lookAt, gpGolfCamManager->customShotA.vLook);
    gpGolfCamManager->customShotA.pNext = NULL;
    gpGolfCamManager->customShotA.fDist = 0.0f;
    gpGolfCamManager->customShotA.fSideOffset = 0.0f;
    gpGolfCamManager->customShotA.fLookSideOffset = 0.0f;
    gpGolfCamManager->customShotA.fLookUpOffset = 0.0f;
    gpGolfCamManager->customShotA.fMinHeight = 0.2f;
    gpGolfCamManager->customShotA.fMaxHeight = 20.0f;
    gpGolfCamManager->customShotA.fFovStart = gpCamTuning->fSuperZoomStartFov;
    gpGolfCamManager->customShotA.fFovEnd = gpGolfCamManager->customShotA.fFovStart;
    gpGolfCamManager->customShotA.fHeightOffset = 0.0f;
    gpGolfCamManager->customShotA.fLength = 0.1f;
    gpGolfCamManager->customShotA.fRoll = -2.0f * PI;
    gpGolfCamManager->customShotA.fUnread = 0.0f;
    gpGolfCamManager->customShotA.bDynamic = 0;
    gpGolfCamManager->customShotA.bShowGolfer = 1;
    gpGolfCamManager->customShotA.nLookAtKind = CAMPOINT_SHOT_POINT;
    gpGolfCamManager->customShotA.nTrackMode = CAMTRACK_FIXED;
    gpGolfCamManager->customShotA.nHeightRef = CAMHEIGHT_NONE;
    gpGolfCamManager->customShotA.nStateType = CAMSTATE_SWING;
    gpGolfCamManager->customShotA.pPrev = pCameraController->script.pShot;
    strcpy(gpGolfCamManager->customShotB.szName, szShotName);
    vec4flt_Copy3(gpGolfCamManager->customShotA.vPos, gpGolfCamManager->customShotB.vPos);
    vec4flt_Copy3(lookAt, gpGolfCamManager->customShotB.vLook);
    gpGolfCamManager->customShotB.pNext = NULL;
    gpGolfCamManager->customShotB.fDist = 0.0f;
    gpGolfCamManager->customShotB.fSideOffset = 0.0f;
    gpGolfCamManager->customShotB.fLookSideOffset = 0.0f;
    gpGolfCamManager->customShotB.fLookUpOffset = 0.0f;
    gpGolfCamManager->customShotB.fMinHeight = 0.2f;
    gpGolfCamManager->customShotB.fMaxHeight = 20.0f;
    fFovChange = GameEffects_FieldOfViewChange();
    gpCamTuning->fSuperZoomEndFov =
            CA_fGetCameraFieldOfView(
                    RC_spGetRenderCtxCamera(
                            ViewController_GetIndexedViewController(
                                    gPlayers[ePlayerID].viewControllerID[0])->pRenderContext)) - fFovChange;
    gpGolfCamManager->customShotB.fFovStart = gpCamTuning->fSuperZoomEndFov;
    gpGolfCamManager->customShotB.fFovEnd = gpGolfCamManager->customShotB.fFovStart;
    gpGolfCamManager->customShotB.fHeightOffset = 0.0f;
    gpGolfCamManager->customShotB.fLength = 0.1f;
    gpGolfCamManager->customShotB.fRoll = 0.0f;
    gpGolfCamManager->customShotB.fUnread = 0.0f;
    gpGolfCamManager->customShotB.bDynamic = 0;
    gpGolfCamManager->customShotB.bShowGolfer = 1;
    gpGolfCamManager->customShotB.nLookAtKind = CAMPOINT_SHOT_POINT;
    gpGolfCamManager->customShotB.nTrackMode = CAMTRACK_FIXED;
    gpGolfCamManager->customShotB.nHeightRef = CAMHEIGHT_NONE;
    gpGolfCamManager->customShotB.nStateType = CAMSTATE_SWING;
    gpGolfCamManager->customShotB.pPrev = pCameraController->script.pShot;
    pTuning = gpCamTuning;
    PostFx_SetBlur(1, ViewController_GetCurrentViewControllerID(), pTuning->fSuperZoomShake,
                   pTuning->fSuperZoomBlur);
    pCameraController->script.pShot = &gpGolfCamManager->customShotA;
    pCameraController->script.pNextShot = &gpGolfCamManager->customShotB;
    pCameraController->script.fInterpTime = gpCamTuning->fSuperZoomBlendTime;
    pCameraController->script.nInterpType = CAMINTERP_LERP_FIXED_TARGET;
    pCameraController->script.fCamTime = 0.0f;
    if (pCameraController->pSequence != NULL) {
        pCameraController->script.pNextShot->fLength = pCameraController->pSequence->fLength;
    } else {
        pCameraController->script.pNextShot->fLength = 0.5f;
    }
    pCameraController->script.pNextShot->nStateType = CAMSTATE_BALL_FLIGHT;
    pCameraController->script.pNextShot->fLength = 1.0f;    // replaces the length set just above
}

// The super zoom's frame. Its lens follows the move to its second shot, slow at first. 0.05 s after that
// has come, time runs on, and the camera cuts back to the shot before, after the tuning's fReturnBlendTime.
// Returns how far the script goes: a frame, or nothing while paused.
static f32 GolfCamera_UpdateSuperZoomCamera(CameraController_t* pCameraController, f32* cameraOrigin,
                                            f32* lookAt, int ePlayerID) {
    f32 timeStep = 0.0f;
    CameraChainLink* pPrevShot;
    sCameraTuningVars* pTuning;
    f32 fShare;
    f32 fFov;
    if (gSession.nPaused == 0) {
        pTuning = gpCamTuning;
        PostFx_SetBlur(1, ViewController_GetCurrentViewControllerID(), pTuning->fSuperZoomShake,
                       pTuning->fSuperZoomBlur);
    }
    if (pCameraController->script.pNextShot == NULL && pCameraController->script.fCamTime > 0.05f) {
        gpGolfCamManager->bSuperZoomCam = 0;
        SKATime_UnPause(&gPlayers[ePlayerID].pCharacterAnim->anim);
        EVENT_Trigger(ePlayerID, kEventID_EndSuperZoomCam, NULL, -1);
        EVENT_Trigger(ePlayerID, kEventID_SpecialSwingEnded, NULL, 1);
        if (pCameraController->script.pShot != NULL) {
            gpGolfCamManager->customShotA.fFovStart = gpCamTuning->fSuperZoomEndFov;
            gpGolfCamManager->customShotA.fFovEnd = gpCamTuning->fSuperZoomEndFov;
            gpGolfCamManager->customShotB.fFovStart = gpCamTuning->fSuperZoomEndFov;
            gpGolfCamManager->customShotB.fFovEnd = gpCamTuning->fSuperZoomEndFov;
        }
        pPrevShot = pCameraController->script.pShot->pPrev;
        if (pPrevShot != NULL) {
            Mem_cpy(&pCameraController->customShot, pPrevShot, sizeof(CameraChainLink));
            pCameraController->customShot.pPrev = pPrevShot;
            pCameraController->script.pNextShot = &pCameraController->customShot;
            pCameraController->script.fCamTime = 0.0f;
            pCameraController->script.fInterpTime = gpCamTuning->fReturnBlendTime;
            pCameraController->script.nInterpType = CAMINTERP_CUT;
            if (pCameraController->pSequence != NULL) {
                pCameraController->script.pNextShot->fLength = pCameraController->pSequence->fLength
                        - gpCamTuning->fReturnBlendTime;
            } else {
                pCameraController->script.pNextShot->fLength = gpCamTuning->fReturnBlendTime;
            }
            pCameraController->script.pNextShot->pPrev = pPrevShot;
        }
    } else if (pCameraController->script.pNextShot != NULL) {
        fShare = pCameraController->script.fCamTime / pCameraController->script.fInterpTime;
        fShare *= fShare;
        fFov = fShare * (gpCamTuning->fSuperZoomEndFov - gpCamTuning->fSuperZoomStartFov)
                + gpCamTuning->fSuperZoomStartFov;
        gpGolfCamManager->customShotA.fFovStart = fFov;
        gpGolfCamManager->customShotA.fFovEnd = fFov;
        gpGolfCamManager->customShotB.fFovStart = fFov;
        gpGolfCamManager->customShotB.fFovEnd = fFov;
    } else if (pCameraController->script.pShot != NULL) {
        gpGolfCamManager->customShotA.fFovStart = gpCamTuning->fSuperZoomEndFov;
        gpGolfCamManager->customShotA.fFovEnd = gpCamTuning->fSuperZoomEndFov;
        gpGolfCamManager->customShotB.fFovStart = gpCamTuning->fSuperZoomEndFov;
        gpGolfCamManager->customShotB.fFovEnd = gpCamTuning->fSuperZoomEndFov;
    }
    if (gSession.nPaused == 0) {
        timeStep = FRAME_TIME;
    }
    return timeStep;
}

// The swing has been replayed once more: counts it, and goes to the next replay's shot.
void GolfCamera_PickNextSwingReplayCam(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    pCameraController->script.nModeStep++;
    pCameraController->script.fCamTime = 0.0f;
    GolfCamera_CreateReplayCamera(pCameraController, pCameraOrigin, pCameraLookPoint, ePlayerID);
}

// A swing replay's shot: another CAMSTATE_REPLAY_SWING one, unless the ground would hide the golfer, and
// for the last replay (GolfCamera_HowManyReplaySwings) the shot the swing was hit in, which
// customShot.pPrev keeps. SPECIALSWING_SLOW_BACKSWING and SPECIALSWING_SLOW_DOWNSWING have one replay, in a
// CAMSTATE_MATRIX_SWING shot, with the slow-motion swing camera on.
static void GolfCamera_CreateReplayCamera(CameraController_t* pCameraController, f32* cameraOrigin,
                                          f32* lookAt, int ePlayerID) {
    CameraChainLink* link;
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    if (pCameraController->nSpecialSwingType == SPECIALSWING_SLOW_BACKSWING
        || pCameraController->nSpecialSwingType == SPECIALSWING_SLOW_DOWNSWING) {
        link = DynamicCam_ChooseScript(ePlayerID, CAMSTATE_MATRIX_SWING, NULL);
        if (link != NULL) {
            CameraScript_InterpToNewScript(&pCameraController->script, link, ePlayerID, pCameraOrigin,
                                           pCameraLookPoint, CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE,
                                           0.0f);
            pCameraController->script.fInterpTime = 1.0f;
        }
        pCameraController->script.fModeMeasure = 0.0f;
        gpGolfCamManager->bSlowMoSwingCam = 1;
    } else {
        if (pCameraController->script.nModeStep == 0) {
            pCameraController->customShot.pPrev = pCameraController->script.pShot;
        }
        if (pCameraController->script.nModeStep >= GolfCamera_HowManyReplaySwings(pCameraController)) {
            pCameraController->script.pShot = pCameraController->customShot.pPrev;
            pCameraController->script.pNextShot = NULL;
            pCameraController->script.fCamTime = 0.0f;
        } else {
            link =
                    DynamicCam_ChooseScript(ePlayerID, CAMSTATE_REPLAY_SWING,
                                            pCameraController->script.pShot);
            if (link != NULL
                && !CameraScript_WillGolferBeOccludedInThisView(ePlayerID, link,
                                                                &pCameraController->script)) {
                CameraScript_InterpToNewScript(&pCameraController->script, link, ePlayerID, pCameraOrigin,
                                               pCameraLookPoint, CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE,
                                               0.0f);
            }
        }
    }
}

// The slow-motion swing camera's clock follows the swing: script.fCamTime goes from 0 to 1 over the
// backswing (script.fModeMeasure 0), and again from the top to the hit (fModeMeasure 1).
static void GolfCamera_UpdateSwingSlowMoCamera(CameraController_t* pCameraController, f32* cameraOrigin,
                                               f32* lookAt, int ePlayerID) {
    f32 hitTime;
    f32 startTime;
    f32 topTime;
    f32 curTime;
    f32 percent;
    hitTime = Character_GetTagTime(gPlayers[ePlayerID].pCharacterAnim, SKATAG_BALL_HIT);
    startTime = Character_GetTagTime(gPlayers[ePlayerID].pCharacterAnim, SKATAG_SWING_START);
    topTime = Character_GetTagTime(gPlayers[ePlayerID].pCharacterAnim, SKATAG_SWING_TOP);
    curTime = gPlayers[ePlayerID].pCharacterAnim->anim.fTime;
    if (curTime < topTime) {
        percent = (curTime - startTime) / (topTime - startTime);
        pCameraController->script.fCamTime = (percent < 0.0f) ? 0.0f : ((percent > 1.0f) ? 1.0f : percent);
        pCameraController->script.fModeMeasure = 0.0f;
    } else {
        pCameraController->script.fModeMeasure = 1.0f;
        percent = (curTime - topTime) / (hitTime - topTime);
        pCameraController->script.fCamTime = (percent < 0.0f) ? 0.0f : ((percent > 1.0f) ? 1.0f : percent);
    }
}

// Whether the last replay is to be the super swing (SPECIALSWING_SUPER_SWING), with a swing animation of
// its own.
u8 GolfCamera_ChooseSuperSwing(CameraController_t* pCameraController, int ePlayerID) {
    u8 bSuperSwing = 0;
    if (pCameraController->nSpecialSwingType == SPECIALSWING_SUPER_SWING) {
        bSuperSwing = 1;
    }
    if (bSuperSwing) {
        pCameraController->script.nModeState = 1;
    }
    return bSuperSwing;
}

// The knee camera moves in towards the aim, 0.1 a frame, up to 3 short of it.
void GolfCamera_ZoomGreenCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32 playerToTarget[4];
    LLMath_Subtract3(gPlayers[ePlayerID].originalTargetPos, gPlayers[ePlayerID].Pos, playerToTarget);
    playerToTarget[1] = 0.0f;
    if (pCameraController->customShot.fDist + 0.1f < (f32)Math_Sqrt(LLMath_LengthSquared3(playerToTarget))
        - 3.0f) {
        pCameraController->customShot.fDist += 0.1f;
    } else if (pCameraController->customShot.fDist > (f32)Math_Sqrt(LLMath_LengthSquared3(playerToTarget))
               - 3.0f) {
        pCameraController->customShot.fDist = (f32)Math_Sqrt(LLMath_LengthSquared3(playerToTarget)) - 3.0f;
        if (pCameraController->customShot.fDist < 0.0f) {
            pCameraController->customShot.fDist = 0.0f;
        }
    }
}

// The knee camera moves back out, 0.1 a frame, to the ball.
void GolfCamera_UnZoomGreenCamera(CameraController_t* pCameraController, int ePlayerID) {
    pCameraController->customShot.fDist -= 0.1f;
    if (pCameraController->customShot.fDist < 0.0f) {
        pCameraController->customShot.fDist = 0.0f;
    }
}

// The reaction camera, once the ball stops: a shot paired with the golfer's animation, or from a sequence
// paired with it or picked for the ball's lie, the surface it ended on and the shot's distance. From the
// sequence it is a shot for any camera event, for the one asked for or for CAMEVENT_POST_SHOT. nUnreadEvent
// is not read.
static void GolfCamera_ChooseReactionCam(CameraController_t* pCameraController, int ePlayerID,
                                         int nUnreadEvent) {
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    f32* pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    f32 shotPath[4];
    CameraSequence_t* pairedSeq = NULL;
    CameraChainLink* newLink = NULL;
    int interp = CAMINTERP_CUT;
    f32 time = 0.0f;
    f32 speed = 100.0f;
    int timeTrigger = CAMEVENT_NONE;
    f32 timeTriggerTime = 0.0f;
    int startLie = gPlayers[ePlayerID].ball.nLie;
    int endLie;
    f32 shotDist;
    if (gPlayers[ePlayerID].ball.nSurface >= 0) {
        endLie = gSurfaceTypes[gPlayers[ePlayerID].estimatedBall.nSurface].lieID;
    } else {
        endLie = SURFCLASS_OTHER_e;
    }
    LLMath_Subtract3(gPlayers[ePlayerID].estimatedBall.vPos, gPlayers[ePlayerID].ball.vStart, shotPath);
    shotPath[1] = 0.0f;
    shotDist = Math_Sqrt(LLMath_LengthSquared3(shotPath));
    if (!DynamicCam_ChoosePairedSequenceOrCamera(ePlayerID, 1, &pairedSeq, &newLink) && newLink == NULL) {
        pairedSeq = DynamicCam_ChooseSequence(ePlayerID, startLie, endLie, CAMSTATE_REACTION, 1, shotDist);
    }
    if (pairedSeq != NULL && newLink == NULL) {
        newLink =
                DynamicCam_ChooseScriptInSequence(pairedSeq, CAMEVENT_ANY, &interp, &time, &speed,
                                                  &timeTrigger, &timeTriggerTime, ePlayerID);
        if (newLink != NULL) {
            pCameraController->pSequence = pairedSeq;
        }
    }
    if (newLink == NULL && pairedSeq != NULL) {
        pCameraController->pSequence = pairedSeq;
        newLink =
                DynamicCam_ChooseScriptInSequence(pCameraController->pSequence,
                                                  pCameraController->script.nRequestedEvent, &interp, &time,
                                                  &speed, &timeTrigger, &timeTriggerTime, ePlayerID);
        if (newLink == NULL && pCameraController->script.nRequestedEvent != CAMEVENT_POST_SHOT) {
            newLink =
                    DynamicCam_ChooseScriptInSequence(pCameraController->pSequence, CAMEVENT_POST_SHOT,
                                                      &interp, &time, &speed, &timeTrigger, &timeTriggerTime,
                                                      ePlayerID);
        }
    }
    if (newLink != NULL) {
        CameraScript_InterpToNewScript(&pCameraController->script, newLink, ePlayerID, pCameraOrigin,
                                       pCameraLookPoint, interp, time, speed, timeTrigger, timeTriggerTime);
        pCameraController->script.bFairwayFix = 0;
    }
}

// Goes to the golfer once he is done animating: to a post-shot static camera not just used, or to the
// post-shot shot of the sequence kept from before (pSavedSequence), or to any CAMSTATE_POST_SHOT shot; with
// none of them the camera stays as it is (customShot). A current shot that hides the golfer also stays.
void GolfCamera_CutToGolferDoneAnimatingCam(CameraController_t* pCameraController, int ePlayerID) {
    int interpType = CAMINTERP_CUT;
    f32 interpTime = 0.0f;
    f32 interpSpeed = 100.0f;
    int timeTrigger = CAMEVENT_NONE;
    f32 timeTriggerTime = 0.0f;
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    f32* pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    CameraChainLink* newLink;
    if (pCameraController->script.pShot != NULL && pCameraController->script.pShot->bShowGolfer == 0) {
        pCameraController->script.nModeState = 1;
        pCameraController->script.nModeStep = 1;
        return;
    }
    newLink =
            StaticCam_ChooseScript(ePlayerID, STATICCAM_EVENT_POST_SHOT, 1, pCameraController->script.pShot);
    if (newLink == NULL || newLink == pCameraController->script.pShot
        || newLink == pCameraController->script.pLastShot) {
        newLink =
                DynamicCam_ChooseScriptInSequence(pCameraController->pSavedSequence, CAMEVENT_POST_SHOT,
                                                  &interpType, &interpTime, &interpSpeed, &timeTrigger,
                                                  &timeTriggerTime, ePlayerID);
    }
    if (newLink != NULL) {
        if (pCameraController->script.pShot != NULL && pCameraController->script.pShot->bShowGolfer == 0) {
            CameraScript_InterpToNewScript(&pCameraController->script, newLink, ePlayerID, pCameraOrigin,
                                           pCameraLookPoint, CAMINTERP_CUT, 1.0f, interpSpeed, timeTrigger,
                                           timeTriggerTime);
        } else {
            CameraScript_InterpToNewScript(&pCameraController->script, newLink, ePlayerID, pCameraOrigin,
                                           pCameraLookPoint, interpType, interpTime, interpSpeed, timeTrigger,
                                           timeTriggerTime);
        }
        pCameraController->script.bFairwayFix = 0;
    } else {
        newLink = DynamicCam_ChooseScript(ePlayerID, CAMSTATE_POST_SHOT, NULL);
        if (newLink != NULL) {
            if (pCameraController->script.pShot != NULL
                && pCameraController->script.pShot->bShowGolfer == 0) {
                CameraScript_InterpToNewScript(&pCameraController->script, newLink, ePlayerID, pCameraOrigin,
                                               pCameraLookPoint, CAMINTERP_CUT, 1.0f, 50.0f, CAMEVENT_NONE,
                                               0.0f);
            } else {
                CameraScript_InterpToNewScript(&pCameraController->script, newLink, ePlayerID, pCameraOrigin,
                                               pCameraLookPoint, CAMINTERP_CUT, 0.0f, 50.0f, CAMEVENT_NONE,
                                               0.0f);
            }
            pCameraController->script.bFairwayFix = 0;
        } else if (pCameraController->script.pShot != &pCameraController->customShot) {
            pCameraController->script.pLastShot = pCameraController->script.pShot;
            pCameraController->script.pShot = NULL;
            pCameraController->script.fCamTime = 0.0f;
            pCameraController->script.bFairwayFix = 0;
            CameraScript_RecordCurrentCam(&pCameraController->customShot, pCameraOrigin, pCameraLookPoint,
                                          ePlayerID, &pCameraController->script, 0);
            pCameraController->script.pShot = &pCameraController->customShot;
            pCameraController->script.pShot->nStateType = CAMSTATE_POST_SHOT;
            pCameraController->script.pNextShot = NULL;
            pCameraController->script.fCamTime = 0.0f;
            pCameraController->script.nTimeTrigger = CAMEVENT_NONE;
            pCameraController->script.bFairwayFix = 1;
            pCameraController->script.pShot->fShakeAmount = 0.0f;
            pCameraController->script.pShot->fShakeSpeed = 0.0f;
        }
    }
    pCameraController->script.nModeState = 1;
    pCameraController->script.nModeStep = 1;
}

// Whether the post-shot or in-hole camera has gone to the golfer (GolfCamera_CutToGolferDoneAnimatingCam)
// or is to stay where it is.
u8 GolfCamera_IsPostShotCamFinalCutDone(CameraController_t* pCameraController) {
    return pCameraController->script.nModeState > 0;
}

// Picks the special swing camera for a shot about to be hit. None in split screen, in a replay, where the
// game mode allows none, from sand, for any shot but a full swing, or with an iron, wedge or putter when
// the ball is not on the tee. Nor for a CPU player away from the default swing camera whose next kind is a
// matrix camera or the super swing. Else a powerful shot may get one: the super swing above
// fSwingCamWoodPower with a driver or wood, else by chance the player's next kind in turn
// (nNextSpecialSwing), the more likely the harder the shot. When the ball is not on the tee, or the club no
// driver or wood, the matrix camera takes the super swing's place. While a scripted GameBreaker is on, the
// pick is the heartbeat camera about half the time. The staged demo has a fixed pick for each player's tee
// shot, and none for others.
void GolfCamera_ChooseSpecialSwing(CameraController_t* pCameraController, int ePlayerID) {
    u8 useSpecialSwing = 0;
    u8 driverOrWood;
    f32* pCameraOrigin;
    f32 shotPower;
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) {
        if (ePlayerID == 0 && gPlayers[ePlayerID].ball.nLie == LIE_TEE_e) {
            pCameraController->nSpecialSwingType = SPECIALSWING_3_SWINGS;
            SW_KillVibration(ePlayerID);
            Gaud_InitSpecialShot(ePlayerID);
            return;
        }
        if (ePlayerID == 1 && gPlayers[ePlayerID].ball.nLie == LIE_TEE_e) {
            pCameraController->nSpecialSwingType = SPECIALSWING_SUPER_SWING;
            SW_KillVibration(ePlayerID);
            Gaud_InitSpecialShot(ePlayerID);
            return;
        }
        pCameraController->nSpecialSwingType = SPECIALSWING_NONE;
        return;
    }
    shotPower = SW_vGetNonPowerAttributeAffectedShotPower(ePlayerID);
    if (gPlayers[ePlayerID].club <= CLUB_7WOOD_e) {
        driverOrWood = 1;
    } else {
        driverOrWood = 0;
    }
    if (gSession.nSplitScreen) {
        useSpecialSwing = 0;
    } else if (gSession.bReplay) {
        useSpecialSwing = 0;
    } else if (!gpGame->bAllowSpecialSwings) {
        useSpecialSwing = 0;
    } else if (gPlayers[ePlayerID].ball.nLie != LIE_TEE_e && gPlayers[ePlayerID].club > CLUB_7WOOD_e) {
        useSpecialSwing = 0;
    } else if (gPlayers[ePlayerID].ball.nLie == LIE_SAND_HIGH_e
               || gPlayers[ePlayerID].ball.nLie == LIE_SAND_MEDIUM_e
               || gPlayers[ePlayerID].ball.nLie == LIE_SAND_DEEP_e) {
        useSpecialSwing = 0;
    } else if (gPlayers[ePlayerID].type != SHOT_TYPE_DRIVE_e) {
        useSpecialSwing = 0;
    } else if (!CameraScript_IsDefaultSwingCam(pCameraController->script.pShot, ePlayerID, pCameraOrigin)
               && PLR_IsAIPlayer(ePlayerID)
               && (gpGolfCamManager->nNextSpecialSwing[ePlayerID] == SPECIALSWING_MATRIX
                   || gpGolfCamManager->nNextSpecialSwing[ePlayerID] == SPECIALSWING_MATRIX_REVERSE
                   || gpGolfCamManager->nNextSpecialSwing[ePlayerID] == SPECIALSWING_MATRIX_LONG
                   || gpGolfCamManager->nNextSpecialSwing[ePlayerID] == SPECIALSWING_SUPER_SWING)) {
        useSpecialSwing = 0;
    } else if (shotPower >= gpCamTuning->fSwingCamMinPower) {
        useSpecialSwing = 1;
    }
    if (useSpecialSwing) {
        if (shotPower > gpCamTuning->fSwingCamWoodPower && driverOrWood) {
            pCameraController->nSpecialSwingType = SPECIALSWING_SUPER_SWING;
        } else if (shotPower > gpCamTuning->fSwingCamHighPower) {
            if ((f32)(s32)(Misc_RandFunc(RANDOM_PRESENTATION) % 100) < gpCamTuning->fSwingCamHighChance) {
                pCameraController->nSpecialSwingType = gpGolfCamManager->nNextSpecialSwing[ePlayerID];
                gpGolfCamManager->nNextSpecialSwing[ePlayerID]++;
                if (gpGolfCamManager->nNextSpecialSwing[ePlayerID] >= SPECIALSWING_TURN_END) {
                    gpGolfCamManager->nNextSpecialSwing[ePlayerID] = SPECIALSWING_MATRIX;
                }
            }
        } else if (shotPower > gpCamTuning->fSwingCamMidPower) {
            if ((f32)(s32)(Misc_RandFunc(RANDOM_PRESENTATION) % 100) < gpCamTuning->fSwingCamMidChance) {
                pCameraController->nSpecialSwingType = gpGolfCamManager->nNextSpecialSwing[ePlayerID];
                gpGolfCamManager->nNextSpecialSwing[ePlayerID]++;
                if (gpGolfCamManager->nNextSpecialSwing[ePlayerID] >= SPECIALSWING_TURN_END) {
                    gpGolfCamManager->nNextSpecialSwing[ePlayerID] = SPECIALSWING_MATRIX;
                }
            }
        } else if (shotPower > gpCamTuning->fSwingCamMinPower) {
            if ((f32)(s32)(Misc_RandFunc(RANDOM_PRESENTATION) % 100) < gpCamTuning->fSwingCamLowChance) {
                pCameraController->nSpecialSwingType = gpGolfCamManager->nNextSpecialSwing[ePlayerID];
                gpGolfCamManager->nNextSpecialSwing[ePlayerID]++;
                if (gpGolfCamManager->nNextSpecialSwing[ePlayerID] >= SPECIALSWING_TURN_END) {
                    gpGolfCamManager->nNextSpecialSwing[ePlayerID] = SPECIALSWING_MATRIX;
                }
            }
        }
        if (pCameraController->nSpecialSwingType == SPECIALSWING_SUPER_SWING
            && (gPlayers[ePlayerID].ball.nLie != LIE_TEE_e || !driverOrWood)) {
            pCameraController->nSpecialSwingType = SPECIALSWING_MATRIX;
            gpGolfCamManager->nNextSpecialSwing[ePlayerID] = SPECIALSWING_3_SWINGS;
        }
        if (GameEffects_IsScriptedMomentOn() && Misc_RandFunc(RANDOM_PRESENTATION) % 100 > 50) {
            pCameraController->nSpecialSwingType = SPECIALSWING_HEART_BEAT;
            gpGolfCamManager->nNextSpecialSwing[ePlayerID] = SPECIALSWING_3_SWINGS_SLOW_LAST;
            if (gpGolfCamManager->nNextSpecialSwing[ePlayerID] >= SPECIALSWING_TURN_END) {
                gpGolfCamManager->nNextSpecialSwing[ePlayerID] = SPECIALSWING_MATRIX;
            }
        }
        if (pCameraController->nSpecialSwingType != SPECIALSWING_NONE) {
            SW_KillVibration(ePlayerID);
            Gaud_InitSpecialShot(ePlayerID);
        }
    } else {
        pCameraController->nSpecialSwingType = SPECIALSWING_NONE;
    }
}

// How many times GolfCamera_CreateReplayCamera replays the swing from another angle, before the last replay
// from the one it was hit in. 0 for the kinds with a camera of their own.
int GolfCamera_HowManyReplaySwings(CameraController_t* pCameraController) {
    switch (pCameraController->nSpecialSwingType) {
    case SPECIALSWING_3_SWINGS:
    case SPECIALSWING_3_SWINGS_SLOW_LAST:
    case SPECIALSWING_SUPER_SWING:
        return 2;
    case SPECIALSWING_2_SWINGS:
        return 1;
    case SPECIALSWING_SHUTTER:
    case SPECIALSWING_3SCREEN:
    case SPECIALSWING_HEART_BEAT:
    case SPECIALSWING_9SCREEN:
    case SPECIALSWING_SLOW_BACKSWING:
    case SPECIALSWING_SLOW_DOWNSWING:
        return 0;
    }
    return 0;
}

// The speed the swing is replayed at, as a share of the game's own.
f32 GolfCamera_ReplaySwingSpeed(CameraController_t* pCameraController) {
    switch (pCameraController->nSpecialSwingType) {
    case SPECIALSWING_3_SWINGS:
        return 0.5f;
    case SPECIALSWING_3_SWINGS_SLOW_LAST:
        if (GolfCamera_NumCompletedReplayCams(pCameraController) >= 2) {
            return 0.2f;
        }
        return 0.5f;
    case SPECIALSWING_SUPER_SWING:
        if (GolfCamera_NumCompletedReplayCams(pCameraController) >= 2) {
            return 0.65f;
        }
        return 0.5f;
    case SPECIALSWING_2_SWINGS:
        if (GolfCamera_NumCompletedReplayCams(pCameraController) >= 1) {
            return 0.2f;
        }
        return 0.5f;
    case SPECIALSWING_SLOW_BACKSWING:
        if (pCameraController->script.fModeMeasure > 0.0f) {
            return 1.5f;
        }
        return 0.2f;
    case SPECIALSWING_SLOW_DOWNSWING:
        if (pCameraController->script.fModeMeasure > 0.0f) {
            return 0.2f;
        }
        return 1.5f;
    case SPECIALSWING_3SCREEN:
    case SPECIALSWING_9SCREEN:
        return 1.0f;
    case SPECIALSWING_HEART_BEAT:
        if (gpGolfCamManager->bHeartBeatCam) {
            return gpGolfCamManager->fHeartBeatSlowMo;
        }
        return 1.0f;
    case SPECIALSWING_SHUTTER:
        return 1.0f;
    }
    return 1.0f;
}

// The hole starts again: turns the matrix camera and the super zoom off.
void GolfCamera_RestartHole(void) {
    GolfCamera_DisableMatrixCam();
    GolfCamera_DisableSuperZoomCam();
}

// Whether the comic camera is on.
s32 GolfCamera_bIs3ScreenCamOn(void) {
    if (gpGolfCamManager == NULL) {
        return 0;
    }
    return gpGolfCamManager->bComicCam;
}

// Whether the comic camera is between two panels, when time stops (GameEffects_AdjustTimeRate).
u8 GolfCamera_bIs3ScreenFreezeOn(void) {
    int bOn;
    if (gpGolfCamManager == NULL) {
        return 0;
    }
    bOn = 0;
    if (gpGolfCamManager->bComicCam && ComicCam_IsScreenFrozen()) {
        bOn = 1;
    }
    return bOn;
}

// Whether the matrix camera runs, or the script's shot sets the matrix mode
// (GolfCamera_SetCameraMatrixMode).
u8 GolfCamera_IsMatrixCamActive(void) {
    if (gpGolfCamManager == NULL) {
        return 0;
    }
    return gpGolfCamManager->bMatrixCam || gpGolfCamManager->bScriptMatrixMode;
}

// Whether the super zoom runs.
u8 GolfCamera_IsSuperZoomCamActive(void) {
    if (gpGolfCamManager == NULL) {
        return 0;
    }
    return gpGolfCamManager->bSuperZoomCam;
}

// Whether the slow-motion swing camera runs (GolfCamera_UpdateSwingSlowMoCamera).
u8 GolfCamera_IsSlowMoSwingCamActive(void) {
    if (gpGolfCamManager == NULL) {
        return 0;
    }
    return gpGolfCamManager->bSlowMoSwingCam;
}

// Whether time stands still for a camera: the matrix camera, the super zoom or the matrix mode.
u8 GolfCamera_IsFreezeTimeActive(void) {
    if (gpGolfCamManager == NULL) {
        return 0;
    }
    if (gpGolfCamManager->bMatrixCam || gpGolfCamManager->bSuperZoomCam
        || gpGolfCamManager->bScriptMatrixMode) {
        return 1;
    }
    return 0;
}

// Turns the matrix camera off.
void GolfCamera_DisableMatrixCam(void) {
    if (gpGolfCamManager != NULL) {
        gpGolfCamManager->bMatrixCam = 0;
    }
}

// Turns the super zoom off.
void GolfCamera_DisableSuperZoomCam(void) {
    if (gpGolfCamManager != NULL) {
        gpGolfCamManager->bSuperZoomCam = 0;
    }
}

// Turns the slow-motion swing camera off.
void GolfCamera_DisableSlowMoSingCam(void) {
    if (gpGolfCamManager != NULL) {
        gpGolfCamManager->bSlowMoSwingCam = 0;
    }
}

// Stops the heartbeat camera's beats.
static void GolfCamera_DisableHeartBeatCam(void) {
    if (gpGolfCamManager != NULL) {
        gpGolfCamManager->bHeartBeatCam = 0;
    }
}

// Whether the post-shot or in-hole camera has started (script.nModeStep) and its last shot has run its
// length.
u8 GolfCamera_IsPostShotCamDone(CameraController_t* pCameraController) {
    if (pCameraController->script.nModeStep == 1 && pCameraController->script.pNextShot == NULL
        && (pCameraController->script.pShot == NULL
            || pCameraController->script.pShot->fLength < pCameraController->script.fCamTime)) {
        return 1;
    }
    return 0;
}

// Whether the pre-shot camera still has its CAMEVENT_PRESHOT_TIMED shot to come. Not when the fancy
// pre-shot cameras are skipped.
u8 GolfCamera_IsThereACameraGoingToBeTimeTriggered(CameraController_t* pCameraController, int ePlayerID) {
    if (pCameraController->bSkipFancyPreshotCams == 1) {
        return 0;
    }
    if (DynamicCam_ChooseScriptInSequence(pCameraController->pSequence, CAMEVENT_PRESHOT_TIMED, NULL, NULL,
                                          NULL, NULL, NULL, ePlayerID) != NULL) {
        return pCameraController->script.nModeStep < 1;
    }
    return 0;
}

// Whether the sequence has a shot for the camera event the script is to ask for next (script.nTimeTrigger).
static u8 GolfCamera_IsThereAPostPreShotCamera(CameraController_t* pCameraController, int ePlayerID) {
    if (pCameraController->script.nTimeTrigger != CAMEVENT_NONE && pCameraController->pSequence != NULL
        && DynamicCam_ChooseScriptInSequence(pCameraController->pSequence,
                                             pCameraController->script.nTimeTrigger, NULL, NULL, NULL, NULL,
                                             NULL, ePlayerID) != NULL) {
        return 1;
    }
    return 0;
}

// Whether the pre-shot camera is within fadeTime of its end, so that the view can fade out. Not while it
// still has a timed shot to come. Always without a sequence or a shot, or once
// GolfCamera_ForcePreShotEnding has ended it.
u8 GolfCamera_IsPreShotCamReadyForFade(CameraController_t* pCameraController, int ePlayerID, f32 fadeTime) {
    if (pCameraController->pSequence == NULL || pCameraController->script.pShot == NULL) {
        return 1;
    }
    if (pCameraController->script.nModeState > 0) {
        return 1;
    }
    if (GolfCamera_IsThereACameraGoingToBeTimeTriggered(pCameraController, ePlayerID)) {
        return 0;
    }
    if (GolfCamera_IsThereAPostPreShotCamera(pCameraController, ePlayerID)) {
        return 0;
    }
    if (pCameraController->script.pNextShot != NULL) {
        return GolfCamera_GetTimeToNextShot(pCameraController) < fadeTime;
    }
    if (pCameraController->script.pShot->fLength - pCameraController->script.fScriptTime < fadeTime
        && pCameraController->script.fTimeTriggerTime - pCameraController->script.fScriptTime < fadeTime) {
        return 1;
    }
    return 0;
}

// End the pre-shot camera now: set script.nModeState, which GolfCamera_IsPreShotCamReadyForFade takes
// as ready (STATEFUNC_PreShotUpdate).
void GolfCamera_ForcePreShotEnding(CameraController_t* pView) {
    pView->script.nModeState = 1;
}

// Does the next shot (else the current one) look at the golfer: its nLookAtKind the ball's spot or
// one of his points (CamScript_DoesScriptTrackGolfer)? 0 with neither.
u8 GolfCamera_IsCameraTrackingPlayer(CameraController_t* pView) {
    if (pView->script.pNextShot != NULL) {
        return CamScript_DoesScriptTrackGolfer(pView->script.pNextShot) != 0;
    }
    if (pView->script.pShot != NULL) {
        return CamScript_DoesScriptTrackGolfer(pView->script.pShot) != 0;
    }
    return 0;
}

// Set bSkipFancyPreshotCams, which skips the fancy pre-shot cameras (GolfCamera_InitPreShotCamera and
// GolfCamera_IsThereACameraGoingToBeTimeTriggered read it); GM_PlayerTakeMulligan and
// STATEFUNC_PreShotUpdate set it.
void GolfCamera_SetSkipFancyPreshotCams(CameraController_t* pView, int a) {
    pView->bSkipFancyPreshotCams = a;
}

// Is the shot set-up camera done (STATEFUNC_ShotSetupUpdate): no current shot, no next shot queued,
// or more than 5 seconds on this one.
u8 GolfCamera_IsSetUpCameraDone(CameraController_t* pView) {
    if (pView->script.pShot == NULL || pView->script.pNextShot == NULL || pView->script.fCamTime > 5.0f) {
        return 1;
    }
    return 0;
}

// The special swing camera (CameraController_t.nSpecialSwingType) GolfCamera_ChooseSpecialSwing chose for
// this shot; the special-shot audio (Gaud_InitSpecialShot and the rest) asks.
int GolfCamera_GetSpecialSwingType(CameraController_t* pView) {
    return pView->nSpecialSwingType;
}

// Turn the camera script's matrix mode (bScriptMatrixMode) on or off; while on,
// GolfCamera_IsFreezeTimeActive answers yes. Unlike the other setters it does not test for the shared
// state.
void GolfCamera_SetCameraMatrixMode(int a) {
    gpGolfCamManager->bScriptMatrixMode = a;
}

// The camera script's matrix mode (bScriptMatrixMode, GolfCamera_SetCameraMatrixMode).
u8 GolfCamera_IsScriptMatrixModeOn(void) {
    return gpGolfCamManager->bScriptMatrixMode;
}

// Set bShowPostShotAnims: whether the golfer's post-shot animations are shown
// (GolfCamera_ShowPostShotAnimations reads it).
void GolfCamera_SetPostShowPostShotAnimations(CameraController_t* pView, int a) {
    pView->bShowPostShotAnims = a;
}

// Are the golfer's post-shot animations shown (bShowPostShotAnims,
// GolfCamera_SetPostShowPostShotAnimations)?
u8 GolfCamera_ShowPostShotAnimations(CameraController_t* pView) {
    return pView->bShowPostShotAnims;
}

// Set bShowRemoveBall (whether the post-shot ball removal is shown); STATEFUNC_InTheHoleUpdate sets
// it and reads it back (GolfCamera_ShowPostRemoveBall).
void GolfCamera_SetPostShowRemoveBall(CameraController_t* pView, int a) {
    pView->bShowRemoveBall = a;
}

// Is the post-shot ball removal shown (bShowRemoveBall, GolfCamera_SetPostShowRemoveBall)?
u8 GolfCamera_ShowPostRemoveBall(CameraController_t* pView) {
    return pView->bShowRemoveBall;
}

// Stop every special swing camera when a putt is conceded (STATEFUNC_ConcededInit): the comic
// camera (GolfCamera_TurnOffComicCam), the slow-motion swing, the matrix and the heart beat cameras.
void GolfCamera_AbortAllSpecialSwings(CameraController_t* pView, int nPlayer) {
    GolfCamera_TurnOffComicCam(pView, nPlayer);
    GolfCamera_DisableSlowMoSingCam();
    GolfCamera_DisableMatrixCam();
    GolfCamera_DisableHeartBeatCam();
}

// Should the ball's flight wait this frame (GM_SimulateBallMovement skips its physics steps when
// gpGame->nPostShotAnimationsMode is not GM_ANIMS_OFF): the ball is behind the camera on the flat
// (the look and to-ball directions' dot product not above 0) and the camera follows the golfer
// (GolfCamera_IsCameraTrackingPlayer). Never without a current shot, for a
// CAMSTATE_SWING shot, or once script.fScriptTime passes 5.
u8 GolfCamera_IsBallFlightPaused(CameraController_t* pView, int nPlayer) {
    f32 vLook[4];
    f32 vBall[4];
    if (pView->script.pShot == NULL) {
        return 0;
    }
    if (pView->script.pShot->nStateType == CAMSTATE_SWING) {
        return 0;
    }
    if (pView->script.fScriptTime > 5.0f) {
        return 0;
    }
    LLMath_Subtract3(pView->vLookPoint, pView->vOrigin, vLook);
    LLMath_Subtract3(gPlayers[nPlayer].ball.vPos, pView->vOrigin, vBall);
    vLook[1] = 0.0f;
    vBall[1] = 0.0f;
    if (vLook[0] != 0.0f || vLook[1] != 0.0f || vLook[2] != 0.0f) {
        LLMath_Normalize3(vLook, vLook);
    }
    if (vBall[0] != 0.0f || vBall[1] != 0.0f || vBall[2] != 0.0f) {
        LLMath_Normalize3(vBall, vBall);
    }
    if (LLMath_DotProduct3(vLook, vBall) > 0.0f) {
        return 0;
    }
    return GolfCamera_IsCameraTrackingPlayer(pView);
}

// The golfer-done-animating cut has been made (script.nModeState, set by
// GolfCamera_CutToGolferDoneAnimatingCam); CameraController_HideGolfer asks in CAMMODE_POST_SHOT and
// CAMMODE_IN_HOLE.
u8 GolfCamera_IsGolferDoneAnimating(CameraController_t* pView) {
    return pView->script.nModeState != 0;
}

// Clear the shared state's special camera flags at 0x54..0x5B (the matrix camera, the script's matrix
// mode, the comic camera, the super zoom, the slow-motion swing, the heart beat and the rest), if
// the state exists. The hole loader (HoleLoader_PostHoleInit) calls it.
void GolfCamera_ResetSpecialCameraStates(void) {
    if (gpGolfCamManager != NULL) {
        gpGolfCamManager->bMatrixCam = 0;
        gpGolfCamManager->bScriptMatrixMode = 0;
        gpGolfCamManager->bComicCam = 0;
        gpGolfCamManager->bUnread1 = 0;
        gpGolfCamManager->bSuperZoomCam = 0;
        gpGolfCamManager->bSlowMoSwingCam = 0;
        gpGolfCamManager->bHeartBeatCam = 0;
        gpGolfCamManager->bShutterCam = 0;
    }
}

// Is the zoom-to-aim camera done (STATEFUNC_ZoomUpdate): in CAMMODE_ZOOM_TO_AIM and
// CAMMODE_GREEN_ZOOM_TO_AIM once script.fModeProgress
// reaches 1; in any other mode at once.
u8 GolfCamera_IsZoomCamDone(CameraController_t* pView, int nPlayer) {
    if (pView->nCurCamera == CAMMODE_ZOOM_TO_AIM) {
        return pView->script.fModeProgress >= 1.0f;
    }
    if (pView->nCurCamera == CAMMODE_GREEN_ZOOM_TO_AIM) {
        return pView->script.fModeProgress >= 1.0f;
    }
    return 1;
}

// The time left before the camera script moves on to its next shot (script.fInterpTime less fCamTime); 0
// with no next shot queued.
static f32 GolfCamera_GetTimeToNextShot(CameraController_t* pView) {
    if (pView->script.pNextShot == NULL) {
        return 0.0f;
    }
    return pView->script.fInterpTime - pView->script.fCamTime;
}

// Adds src1 and src2 into dest: x, y and z.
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

// Subtracts src2 from src1 into dest: x, y and z.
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

// Negates src into dest: x, y and z.
static asm void LLMath_Negate3(register const f32* src, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src), 0, 0
    psq_l  f1, 8(src), 1, 0
    ps_neg f0, f0
    ps_neg f1, f1
    psq_st f0, 0(dest), 0, 0
    psq_st f1, 8(dest), 1, 0
    blr
}

// A tag's time in the character's blend tree (0 without a character).
static f32 GolfCam_GetBlendTagTime(Character* pChar, u64 tag) {
    if (pChar == NULL) {
        return 0.0f;
    }
    return SKABlender_GetTagTime(&pChar->blend, tag);
}

// Whether a GameBreaker is on and it is a predicted one (GB_PREDICTED). The ball-flight camera asks.
static u8 GameEffects_IsPredictedGameBreakerOn(void) {
    int bOn = 0;
    if (gGameEffects.bGameBreaker && gGameEffects.nGBType == GB_PREDICTED) {
        bOn = 1;
    }
    return bOn;
}
