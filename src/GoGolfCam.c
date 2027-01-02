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
static void     GolfCamera_ChooseReactionCam(CameraController_t* pView, int nPlayer, int a);
static void     GolfCamera_ComputeSteepSlopeCamVectors(CameraController_t* pView, int nPlayer);
static void     GolfCamera_CreateReplayCamera(CameraController_t* pView, f32* pCam, f32* pSub, int nPlayer);
static void     GolfCamera_ClampLookAngle(f32* pFrom, f32* pTo, f32* pOut);
static int      GolfCamera_LimitPositionChange(f32* pFrom, f32* pTo, f32* pOut, f32 fMax);
static CameraChainLink* GolfCamera_GetAlternateSwingCamera(int nFirst, int nPlayer);
static void     GolfCamera_UpdateSwingSlowMoCamera(CameraController_t* pView, f32* pCam, f32* pSub,
                                                   int nPlayer);
static f32      GolfCamera_GetTimeToNextShot(CameraController_t* pView);
static f32      GolfCamera_UpdateMatrixCamera(CameraController_t* pView, f32* pCam, f32* pSub, int nPlayer);
static f32      GolfCamera_UpdateSuperZoomCamera(CameraController_t* pView, f32* pCam, f32* pSub,
                                                 int nPlayer);
static u8       GameEffects_IsPredictedGameBreakerOn(void);
static u8       GolfCamera_ZoomCamGetStartAndEndVecs(CameraController_t* pView, int nPlayer, f32* pSub,
                                                     f32* pAim, f32* pCam);
static u8       GolfCamera_ChooseImpactMatrixCam(CameraController_t* pView, int nPlayer);
static u8       GolfCamera_ChooseSuperZoomCam(CameraController_t* pView, int nPlayer);
static void     GolfCamera_CreateMatrixCamera(CameraController_t* pView, f32* pFrom, f32* pTo, int nPlayer);
static void     GolfCamera_CreateSuperZoomCamera(CameraController_t* pView, f32* pFrom, f32* pTo,
                                                 int nPlayer);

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

// Speed golf's run to the ball (set by GameMode8.c): as the ball-placement camera's init, a 60-degree
// lens and no shot or sequence.
void GolfCamera_InitSpeedGolfRunCamera(CameraController_t* pView, int nPlayer) {
    CameraController_GetCameraOrigin(pView);
    CameraController_GetCameraLookPoint(pView);
    CA_vSetCameraFieldOfView(
            RC_spGetRenderCtxCamera(ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                             DEG(60.0f));
    pView->script.nModeStep = 0;
    pView->script.pShot = NULL;
    pView->pSequence = NULL;
}

// Speed golf's first-person run camera's state, per player, and two axes
// GolfCamera_ZoomCamGetStartAndEndVecs uses.
f32 gSpeedGolfRunCamBob[NUM_PLAYER_SLOTS] = {0};                               // the step's bob, 0..16
f32 gSpeedGolfRunCamSway[NUM_PLAYER_SLOTS] = {8.0f, 8.0f, 8.0f, 8.0f};         // the sideways sway, 0..16
f32 gSpeedGolfRunCamEyeHeight[NUM_PLAYER_SLOTS] = {1.0f, 1.0f, 1.0f, 1.0f};    // eye height blend: 1 standing
                                                                //   (1.4 up), 0 in water (0.1 up)
s32 gSpeedGolfRunCamSwaySide[NUM_PLAYER_SLOTS] = {0};                          // which side the sway is on
s32 gSpeedGolfRunCamRumble[NUM_PLAYER_SLOTS] = {0};    // the step rumble: -1 armed for the next step, else
                                        // frames since it started (it stops at 2)
f32 gGolfCamAxisX[4] = {1.0f, 0.0f, 0.0f, 0.0f};                // the x axis
f32 gGolfCamAxisZ[4] = {0.0f, 0.0f, 1.0f, 0.0f};                // the z axis

// Speed golf's run to the ball, in first person, every frame: the eye at BPtargetPos (the running
// golfer), 1.4 over it (0.1 in water, blending by 0.1 a frame), bobbing and swaying in steps as long
// as three times vMoveStep (sideways and forward), with a rumble on each step for a human player. It
// looks ahead along BProtation, up or down with the pad's stick (BProtationX). The color fade steps on
// while the game is not paused.
void GolfCamera_ProcessSpeedGolfRunCamera(CameraController_t* pView, int nPlayer) {
    f32 vOld[4];
    f32 fAbove;
    f32* pCam;
    f32* pSub;
    const TGD_MaterialInfo* pSurface;
    u32 nClass;
    f32 fUp;
    f32 fBack;
    f32 fSin;
    f32 fCos;
    f32 fX;
    f32 fZ;
    f32 fStep;
    f32 fSway;
    f32 fY;
    f32 fDist = 10.0f;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    if (Ter_GetTGD() != NULL) {
        vec4flt_Copy3(pCam, vOld);
        Game_CurrentPinSet();
        if (gSession.nPaused == 0) {
            CamScript_Fade(&pView->script, gSession.fFrameTime);
            pView->script.fFadeTime += gSession.fFrameTime;
        }
        if (gSession.fFrameTime != 0.0f) {
            // 20 degrees (DEG(20.0f) rounds one bit lower)
            fUp = fDist * sinf(20.0f * PI / 180.0f);        // the ball-placement camera's height; unused
            fBack = fDist * cosf(20.0f * PI / 180.0f);
            fSin = sinf(gPlayers[nPlayer].BProtation);
            fCos = cosf(gPlayers[nPlayer].BProtation);
            fX = fBack * -fSin;
            fZ = fBack * fCos;
            pCam[0] = gPlayers[nPlayer].BPtargetPos[0];
            pCam[2] = gPlayers[nPlayer].BPtargetPos[2];
            pCam[1] = (1.4f + gPlayers[nPlayer].BPtargetPos[1]) * gSpeedGolfRunCamEyeHeight[nPlayer]
                      + (0.1f + gPlayers[nPlayer].BPtargetPos[1])
                            * (1.0f - gSpeedGolfRunCamEyeHeight[nPlayer]);
            CamScript_KeepAboveGround(nPlayer, pCam, vOld, 1, NULL, &fAbove, NULL,
                                      gpCamTuning->fGroundClearance);
            pSurface = Ter_GetSupportingWorldMaterial(gPlayers[nPlayer].ball.pCourse, pCam);
            if (pSurface != NULL) {
                nClass = pSurface->lieID;
            } else {
                nClass = SURFCLASS_NONE_e;
            }
            // down to the water line in water, back up out of it
            if (nClass == SURFCLASS_WATER_e || nClass == SURFCLASS_WATER_OOB_e) {
                gSpeedGolfRunCamEyeHeight[nPlayer] -= 0.1f;
            } else {
                gSpeedGolfRunCamEyeHeight[nPlayer] += 0.1f;
            }
            if (gSpeedGolfRunCamEyeHeight[nPlayer] > 1.0f) {
                gSpeedGolfRunCamEyeHeight[nPlayer] = 1.0f;
            } else if (gSpeedGolfRunCamEyeHeight[nPlayer] < 0.0f) {
                gSpeedGolfRunCamEyeHeight[nPlayer] = 0.0f;
            }
            if (gSpeedGolfRunCamRumble[nPlayer] >= 0) {
                gSpeedGolfRunCamRumble[nPlayer]++;
            }
            if ((gSpeedGolfRunCamRumble[nPlayer] >= 2 || gSpeedGolfRunCamRumble[nPlayer] < 0)
                && !PLR_IsAIPlayer(nPlayer)) {
                Input_vVibrateBuzz(gPlayers[nPlayer].Controller, 0);
            }
            if (nClass != SURFCLASS_WATER_e) {
                // the step: the length of three times vMoveStep (sideways and forward), per 60th of a second
                fStep = (f32)Math_Sqrt((f32)(pow(3.0f * gPlayers[nPlayer].vMoveStep[2], 2.0)
                                                + pow(3.0f * gPlayers[nPlayer].vMoveStep[0], 2.0)))
                        / (FRAME_RATE / 60.0f);
                gSpeedGolfRunCamBob[nPlayer] += fStep;
                gSpeedGolfRunCamSway[nPlayer] += fStep;
                if (gSpeedGolfRunCamBob[nPlayer] > 16.0f) {
                    gSpeedGolfRunCamBob[nPlayer] -= 16.0f;
                }
                if (gSpeedGolfRunCamBob[nPlayer] < 8.0f) {
                    pCam[1] += gSpeedGolfRunCamBob[nPlayer] / 16.0f;
                    if (gSpeedGolfRunCamBob[nPlayer] < 3.0f && !PLR_IsAIPlayer(nPlayer)) {
                        gSpeedGolfRunCamRumble[nPlayer] = -1;
                    }
                } else {
                    pCam[1] += 0.5f - (gSpeedGolfRunCamBob[nPlayer] - 8.0f) / 16.0f;
                    if (gSpeedGolfRunCamBob[nPlayer] > 14.0f && fStep > 0.1f
                        && gSpeedGolfRunCamRumble[nPlayer] == -1 && !PLR_IsAIPlayer(nPlayer)) {
                        Input_vVibrateBuzz(gPlayers[nPlayer].Controller, 1);
                        gSpeedGolfRunCamRumble[nPlayer] = 0;
                    }
                }
                if (gSpeedGolfRunCamSway[nPlayer] > 16.0f) {
                    gSpeedGolfRunCamSway[nPlayer] -= 16.0f;
                    gSpeedGolfRunCamSwaySide[nPlayer] ^= 1;
                }
                if (gSpeedGolfRunCamSwaySide[nPlayer] == 0) {
                    if (gSpeedGolfRunCamSway[nPlayer] < 8.0f) {
                        fSway = 0.7f * (gSpeedGolfRunCamSway[nPlayer] / 16.0f);
                    } else {
                        fSway = 0.7f * (0.5f - (gSpeedGolfRunCamSway[nPlayer] - 8.0f) / 16.0f);
                    }
                } else {
                    if (gSpeedGolfRunCamSway[nPlayer] < 8.0f) {
                        fSway = 0.7f * -(gSpeedGolfRunCamSway[nPlayer] / 16.0f);
                    } else {
                        fSway = 0.7f * -(0.5f - (gSpeedGolfRunCamSway[nPlayer] - 8.0f) / 16.0f);
                    }
                }
                pCam[0] += fSway * fCos;
                pCam[2] += fSway * fSin;
            }
            if (pView->script.nModeStep != 0) {
                CamScript_KeepAboveGround(nPlayer, pCam, vOld, 1, NULL, &fAbove, NULL,
                                          gpCamTuning->fGroundClearance);
            }
            pSub[0] = gPlayers[nPlayer].BPtargetPos[0];
            pSub[2] = gPlayers[nPlayer].BPtargetPos[2];
            fY = gPlayers[nPlayer].BPtargetPos[1];
            if (fY < pCam[1] - 5.0f) {
                fY = pCam[1] - 5.0f;
            }
            if (fY < TER_MIN_GROUND_HEIGHT) {
                fY = 0.0f;
            }
            if (pView->script.nModeStep != 0) {
                if (fY - pSub[1] < -5.0f) {
                    pSub[1] = 5.0f + fY;
                }
                pSub[1] = fY - gpCamTuning->fHeightKeepShare * (fY - pSub[1]);
            } else {
                pSub[1] = fY;
            }
            // the height just worked out is replaced: the stick tilts the view up and down
            pSub[1] = (4.0f * gPlayers[nPlayer].BProtationX + pCam[1]) * gSpeedGolfRunCamEyeHeight[nPlayer]
                      + (2.0f + pCam[1] + gPlayers[nPlayer].BProtationX)
                            * (1.0f - gSpeedGolfRunCamEyeHeight[nPlayer]);
            pSub[0] = pCam[0] - fX / 3.0f;
            pSub[2] = pCam[2] - fZ / 3.0f;
            if (pView->script.nModeStep == 0) {
                pView->script.nModeStep = 1;
            }
        }
    }
}

// The green camera (STATEFUNC_GreenInit and GreenMorphInit): the ball and the pin go into
// the script (script.vCamPos, vNextCamPos) as the two ends it turns between, the current camera and
// a point 1 along its look are kept (vGreenStartPos, vGreenStartLook) to move in from, and the lens
// goes to 30 degrees. The turn (fCamTime) starts at 2, behind the pin, with
// INPUT_GREEN_MORPH_FROM_PIN held, else at 0, behind the ball; vViewScale back to 1.
void GolfCamera_InitGreenCamera(CameraController_t* pView, int nPlayer) {
    f32 v[4];
    f32* pCam;
    f32* pSub;
    TGD_TerrainInfo* pCourse;
    int nPinSet;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    pCourse = Ter_GetTGD();
    if (pCourse != NULL) {
        pView->vViewScale[0] = 1.0f;
        pView->vViewScale[1] = 1.0f;
        pView->vViewScale[2] = 1.0f;
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_GREEN_MORPH_FROM_PIN, 1)) {
            pView->script.fCamTime = 2.0f;
        } else {
            pView->script.fCamTime = 0.0f;
        }
        nPinSet = Game_CurrentPinSet();
        LLMath_CopyVec(pCam, pView->vGreenStartPos);
        LLMath_Subtract3(pSub, pCam, v);
        if (v[0] != 0.0f || v[1] != 0.0f || v[2] != 0.0f) {
            LLMath_Normalize3(v, v);
        }
        LLMath_Add3(pCam, v, v);
        LLMath_CopyVec(v, pView->vGreenStartLook);
        LLMath_CopyVec(gPlayers[nPlayer].ball.vPos, pView->script.vCamPos);
        LLMath_CopyVec(&pCourse->pin[nPinSet].x, pView->script.vNextCamPos);
        pView->customShot.fMaxHeight = 1.0f;
        pView->customShot.fMinHeight = gPlayers[nPlayer].ball.vPos[1];
        pView->script.pShot = NULL;
        pView->script.pNextShot = NULL;
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                                 DEG(30.0f));
    }
}

// The green camera's tick. While customShot.fMaxHeight is under 1 the camera moves in from where it
// started (vGreenStartPos/vGreenStartLook to vOrigin/vLookPoint) while INPUT_GREEN_MORPH or
// INPUT_GREEN_MORPH_FROM_PIN is held, and back out without. In place, those buttons grow vViewScale[1]
// and the INPUT_GREEN_ORBIT_ buttons turn the camera round between the ball and the pin (fCamTime is its
// angle, -2..2). The camera stays above the ground and over the ball.
void GolfCamera_ProcessGreenCamera(CameraController_t* pView, int nPlayer) {
    f32 vOld[4];
    f32 vA[4];
    f32 vB[4];
    f32 fAbove;
    f32* pCam;
    f32* pSub;
    f32* pTo;
    f32* pFrom;
    f32 fT;
    f32 f;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    vec4flt_Copy3(pCam, vOld);
    if (pView->customShot.fMaxHeight < 1.0f) {
        pView->vViewScale[1] = 1.001f;
        if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_GREEN_MORPH, 1))
            || (Input_ReadControlPad(gPlayers[nPlayer].Controller)
                & Input_uiMap(INPUT_GREEN_MORPH_FROM_PIN, 1))) {
            pView->customShot.fMaxHeight += gpCamTuning->fGreenCamMoveInSpeed * gSession.fFrameTime;
        } else {
            pView->customShot.fMaxHeight -= gpCamTuning->fGreenCamMoveInSpeed * gSession.fFrameTime;
            if (pView->customShot.fMaxHeight <= 0.0f) {
                pView->customShot.fMaxHeight = 0.0f;
                pView->vViewScale[1] = 1.0f;
            }
        }
        PostFx_SetScreenDimmingPercentage(gPlayers[nPlayer].viewControllerID[0],
                                          pView->customShot.fMaxHeight);
    } else {
        if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_GREEN_MORPH, 1))
            || (Input_ReadControlPad(gPlayers[nPlayer].Controller)
                & Input_uiMap(INPUT_GREEN_MORPH_FROM_PIN, 1))) {
            if (pView->vViewScale[1] + gpCamTuning->fGreenCamScaleSpeed * gSession.fFrameTime
                < gpCamTuning->fGreenCamMaxScale) {
                pView->vViewScale[1] += gpCamTuning->fGreenCamScaleSpeed * gSession.fFrameTime;
            }
        } else {
            pView->vViewScale[1] -= gpCamTuning->fGreenCamScaleSpeed * gSession.fFrameTime;
            if (pView->vViewScale[1] < 1.0f) {
                pView->vViewScale[1] = 1.0f;
            }
        }
        PostFx_SetScreenDimmingPercentage(gPlayers[nPlayer].viewControllerID[0], 1.0f);
    }
    if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_GREEN_ORBIT_PLUS, 1)) {
        pView->script.fCamTime += gpCamTuning->fGreenCamOrbitSpeed * gSession.fFrameTime;
        if (pView->script.fCamTime >= 2.0f) {
            pView->script.fCamTime -= 4.0f;
        }
    } else if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_GREEN_ORBIT_MINUS, 1)) {
        pView->script.fCamTime -= gpCamTuning->fGreenCamOrbitSpeed * gSession.fFrameTime;
        if (pView->script.fCamTime < -2.0f) {
            pView->script.fCamTime = 4.0f + pView->script.fCamTime;
        }
    }
    if (fabsf(pView->script.fCamTime) > 0.5f && fabsf(pView->script.fCamTime) <= 1.5f) {
        // to one side: swing both the camera and its aim about the ball
        if (pView->script.fCamTime > 0.0f) {
            fT = -gpCamTuning->fGreenCamArcSide;
        } else {
            fT = gpCamTuning->fGreenCamArcSide;
        }
        CamUtils_vGetPositionBetweenTwoPoints(pView->script.vCamPos, pView->script.vNextCamPos, 1, 1, pCam,
                                              fabsf(pView->script.fCamTime) - 0.5f,
                    fT);
        CamUtils_vGetPositionBetweenTwoPoints(pView->script.vCamPos, pView->script.vNextCamPos, 1, 1, pSub,
                                              fabsf(pView->script.fCamTime) - 0.5f,
                    0.0f);
    } else {
        // behind the ball (looking at the pin) or behind the pin (looking at the ball)
        if (fabsf(pView->script.fCamTime) >= 1.5f) {
            pFrom = pView->script.vCamPos;
            pTo = pView->script.vNextCamPos;
            fT = 2.5f + pView->script.fCamTime;
            if (fT > 1.0f) {
                fT -= 4.0f;
            }
        } else {
            pFrom = pView->script.vNextCamPos;
            pTo = pView->script.vCamPos;
            fT = 0.5f + pView->script.fCamTime;
        }
        CamUtils_vGetPositionBetweenTwoPoints(pFrom, pTo, 1, 1, vA, 1.0f, -gpCamTuning->fGreenCamArcSide);
        CamUtils_vGetPositionBetweenTwoPoints(pFrom, pTo, 1, 1, vB, 1.0f, gpCamTuning->fGreenCamArcSide);
        CamUtils_vCalcArcPosition(vA, vB, pTo, CAMERA_ARC_ANGLE_UP, pCam, fT);
        LLMath_CopyVec(pTo, pSub);
    }
    CamScript_KeepAboveGround(nPlayer, pCam, vOld, 1, NULL, &fAbove, NULL, gpCamTuning->fGreenCamClearance);
    if (pCam[1] < pView->customShot.fMinHeight + gpCamTuning->fGreenCamClearance) {
        pCam[1] = pView->customShot.fMinHeight + gpCamTuning->fGreenCamClearance;
    }
    f = gpCamTuning->fGreenCamAimRaise * (gpCamTuning->fGreenCamMaxScale - 1.0f);
    if (gpCamTuning->bGreenCamLevelAim) {
        pSub[1] = pCam[1];
    } else {
        pSub[1] += f;
    }
    if (pView->customShot.fMaxHeight < 1.0f) {
        CamUtils_vGetPositionBetweenTwoPoints(pView->vGreenStartPos, pView->vOrigin, 1, 1, pCam,
                                              pView->customShot.fMaxHeight,
                                              0.0f);
        CamUtils_vGetPositionBetweenTwoPoints(pView->vGreenStartLook, pView->vLookPoint, 1, 1, pSub,
                                              pView->customShot.fMaxHeight,
                                              0.0f);
    }
    if (pView->customShot.fMaxHeight >= 1.0f) {
        pView->vViewOffset[0] = 0.0f;
        pView->vViewOffset[1] = pCam[1] - pView->customShot.fMinHeight;
        pView->vViewOffset[2] = 0.0f;
    }
}

// The putt preview camera (STATEFUNC_GreenWatchRollInit): look at the pin through a
// 30-degree lens, with no shot and the clock (fCamTime) at 0.
void GolfCamera_InitGreenRollCamera(CameraController_t* pView, int nPlayer) {
    void* pSub;
    TGD_TerrainInfo* pCourse;
    CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    pCourse = Ter_GetTGD();
    if (pCourse != NULL) {
        int nPinSet = Game_CurrentPinSet();
        vec4flt_Copy3(&pCourse->pin[nPinSet].x, pSub);
        pView->script.pShot = NULL;
        pView->script.pNextShot = NULL;
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                                 DEG(30.0f));
        pView->script.fCamTime = 0.0f;
    }
}

// The putt preview camera's tick: follow the ghost ball (estimatedBall) at the tuning's
// fGreenRollHeight over it, starting out behind it on the side away from the pin and closing in
// (by the square of the time left) over the tuning's fGreenRollTime seconds from fGreenRollDist
// out, both scaled down when the real ball is less than fGreenRollDist from the pin; it keeps
// looking at the pin. The color fade and the clock step on.
void GolfCamera_ProcessGreenRollCamera(CameraController_t* pView, int nPlayer) {
    f32 vDir[4];
    f32 vToPin[4];
    f32 vOld[4];
    f32* pCam;
    TGD_TerrainInfo* pCourse;
    int nPinSet;
    f32 fDist;
    f32 fTime;
    f32 fOut;
    f32 t;
    pCam = CameraController_GetCameraOrigin(pView);
    CameraController_GetCameraLookPoint(pView);
    pCourse = Ter_GetTGD();
    if (pCourse != NULL) {
        vec4flt_Copy3(pCam, vOld);
        nPinSet = Game_CurrentPinSet();
        LLMath_Subtract3(&pCourse->pin[nPinSet].x, gPlayers[nPlayer].Pos, vToPin);
        vToPin[1] = 0.0f;
        fDist = Math_Sqrt(LLMath_LengthSquared3(vToPin));
        if (fDist < 0.1f) {
            fDist = 0.1f;
        }
        if (fDist < gpCamTuning->fGreenRollDist) {
            fDist /= gpCamTuning->fGreenRollDist;
            fTime = gpCamTuning->fGreenRollTime * fDist;
            fOut = gpCamTuning->fGreenRollDist * fDist;
        } else {
            fTime = gpCamTuning->fGreenRollTime;
            fOut = gpCamTuning->fGreenRollDist;
        }
        if (pView->script.fCamTime < fTime) {
            LLMath_Subtract3(gPlayers[nPlayer].estimatedBall.vPos, &pCourse->pin[nPinSet].x, vDir);
            vDir[1] = 0.0f;
            if (vDir[0] != 0.0f || vDir[1] != 0.0f || vDir[2] != 0.0f) {
                LLMath_Normalize3(vDir, vDir);
            }
            t = 1.0f - pView->script.fCamTime / fTime;
            Vec3_Scale(fOut * (t * t), vDir, vDir);
            LLMath_Add3(vDir, gPlayers[nPlayer].estimatedBall.vPos, pCam);
        } else {
            vec4flt_Copy3(gPlayers[nPlayer].estimatedBall.vPos, pCam);
        }
        pCam[1] = gpCamTuning->fGreenRollHeight + gPlayers[nPlayer].estimatedBall.vPos[1];
        CamScript_Fade(&pView->script, gSession.fFrameTime);
        pView->script.fFadeTime += gSession.fFrameTime;
        pView->script.fCamTime += gSession.fFrameTime;
        CamScript_KeepAboveGround(nPlayer, pCam, vOld, 1, NULL, NULL, NULL, gpCamTuning->fGroundClearance);
    }
}

// The reverse putt view (STATEFUNC_GreenReversePuttInit, while its button is held): a cut
// to a CAMSTATE_REVERSE_PUTT shot.
void GolfCamera_InitReversePuttCamera(CameraController_t* pView, int nPlayer) {
    void* pCam;
    void* pSub;
    CameraChainLink* pShot;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    pShot = DynamicCam_ChooseScript(nPlayer, CAMSTATE_REVERSE_PUTT, NULL);
    if (pShot != NULL) {
        CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT, 0.0f,
                                       100.0f, CAMEVENT_NONE, 0.0f);
    }
}

// The reverse putt view's tick: the script's per-frame update.
void GolfCamera_ProcessReversePuttCamera(CameraController_t* pView, int nPlayer) {
    void* pCam;
    void* pSub;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    CamScript_RunScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, gSession.fFrameTime);
}

// The knee camera (STATEFUNC_KneeCamInit): a hand-made shot (customShot) with the current
// shot's lens (fFovStart) and bShowGolfer, queued as the next shot with a kind-1 blend of 0.55 s.
void GolfCamera_InitKneeCamera(CameraController_t* pView, int nPlayer) {
    CameraController_GetCameraOrigin(pView);
    CameraController_GetCameraLookPoint(pView);
    pView->customShot.pNext = NULL;
    pView->customShot.fDist = 0.0f;
    pView->customShot.fSideOffset = 0.0f;
    pView->customShot.fMinHeight = 0.5f;
    pView->customShot.fMaxHeight = 0.5f;
    pView->customShot.fLookSideOffset = 0.0f;
    pView->customShot.fLookUpOffset = 0.0f;
    pView->customShot.fFovStart = pView->script.pShot->fFovStart;
    pView->customShot.fFovEnd = pView->customShot.fFovStart;
    pView->customShot.bShowGolfer = pView->script.pShot->bShowGolfer;
    pView->customShot.fUnread = 0.0f;
    pView->customShot.bDynamic = 1;
    pView->customShot.nInterpType = CAMINTERP_LERP_FIXED_TARGET;
    pView->customShot.nLookAtKind = CAMPOINT_AIM;
    pView->customShot.nFromPoint = CAMPOINT_BALL_SPOT;
    pView->customShot.nToPoint = CAMPOINT_AIM;
    pView->customShot.nTrackMode = CAMTRACK_OFFSET_FLAT;
    pView->customShot.nHeightRef = CAMHEIGHT_NONE;
    pView->script.pNextShot = &pView->customShot;
    pView->script.fCamTime = 0.0f;
    pView->script.nInterpType = CAMINTERP_LERP_FIXED_TARGET;
    pView->script.fInterpTime = 0.55f;
}

// The knee camera's tick: the script's per-frame update.
void GolfCamera_ProcessKneeCamera(CameraController_t* pView, int nPlayer) {
    void* pCam;
    void* pSub;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    CamScript_RunScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, gSession.fFrameTime);
}

// The hole fly-by (STATEFUNC_InitialFlyByInit and MidHoleFlyByInit): the script starts
// on the first shot of fly-by route gpGolfCamManager->nFlyByRoute (StaticCam_GetFlyByCam), its
// follow-on queued; with none, no shot.
void GolfCamera_InitFlyByCamera(CameraController_t* pView, int nPlayer) {
    CameraChainLink* pShot;
    s32 n;
    n = gpGolfCamManager->nFlyByRoute;
    gpGolfCamManager->fUnread = 0.0f;
    pShot = StaticCam_GetFlyByCam(n);
    if (pShot != NULL) {
        pView->script.pShot = pShot;
        pView->script.pNextShot = pShot->pNext;
        pView->script.fInterpTime = pView->script.pShot->fInterpTime;
        pView->script.nInterpType = pView->script.pShot->nInterpType;
        pView->script.fCamTime = 0.0f;
        pView->script.fFlyByDist = 0.0f;
        pView->script.fSegmentShare = 0.0f;
    } else {
        pView->script.pShot = NULL;
        pView->script.fCamTime = 0.0f;
    }
    pView->script.bFairwayFix = 0;
}

// The hole fly-by's tick: run its script; when the next shot is the last of its group (no successor, or
// one on another route), no color fade is running and less than the tuning's fFlyByFadeTime of
// this shot is left, start a color fade (CAMFADE_OUT) to the tuning's vFlyByFadeColor over the
// time left (fFadeLength).
void GolfCamera_ProcessFlyByCamera(CameraController_t* pView, int nPlayer) {
    f32 v[4];
    void* pCam;
    void* pSub;
    f32 fLead;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    fLead = gpCamTuning->fFlyByFadeTime;
    LLMath_CopyVec(gpCamTuning->vFlyByFadeColor, v);
    CamScript_RunFlybyCamera(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, gSession.fFrameTime);
    if (pView->script.pNextShot != NULL
        && (pView->script.pNextShot->pNext == NULL
            || pView->script.pNextShot->pick.nRoute != pView->script.pNextShot->pNext->pick.nRoute)
        && pView->script.nFade == CAMFADE_NONE
        && pView->script.fInterpTime - pView->script.fCamTime < fLead) {
        pView->script.nFade = CAMFADE_OUT;
        LLMath_CopyVec(v, pView->script.vFadeColor);
        pView->script.fFadeTime = 0.0f;
        pView->script.fFadeLength = pView->script.fInterpTime - pView->script.fCamTime;
    }
}

// The pre-shot camera: a pre-shot static camera, or 49 times in 100 (or without one)
// the CAMEVENT_TIMED_FIRST shot of DynamicCam_ChoosePairedSequenceOrCamera's sequence or of a new
// pre-flight sequence.
void GolfCamera_InitPreShotCamera(CameraController_t* pView, int nPlayer) {
    int nLie;
    CameraChainLink* pShot = NULL;
    int nA = CAMINTERP_CUT;
    f32 f1 = 0.0f;
    f32 f2 = 0.0f;
    f32* pCam = CameraController_GetCameraOrigin(pView);
    f32* pSub = CameraController_GetCameraLookPoint(pView);
    int nB = CAMEVENT_NONE;
    f32 f3 = 0.0f;
    gpGolfCamManager->fUnread = 0.0f;
    pView->script.bFairwayFix = 0;
    nLie = gPlayers[nPlayer].ball.nLie;
    pView->pSequence = NULL;
    pShot = StaticCam_ChooseScript(nPlayer, STATICCAM_EVENT_PRE_SHOT, 0, pView->script.pShot);
    if (pShot == NULL || Misc_RandFunc(RANDOM_PRESENTATION) % 100 > 50) {
        if (DynamicCam_ChoosePairedSequenceOrCamera(nPlayer, 0, &pView->pSequence, &pShot)
            && pView->pSequence != NULL) {
            pShot = DynamicCam_ChooseScriptInSequence(pView->pSequence, CAMEVENT_TIMED_FIRST, &nA, &f1, &f2,
                                                      &nB,
                                                      &f3, nPlayer);
        }
        if (pShot == NULL) {
            pView->pSequence = DynamicCam_ChoosePreFlightSequence(nPlayer, nLie, CAMSTATE_PRE_SHOT);
            pShot = DynamicCam_ChooseScriptInSequence(pView->pSequence, CAMEVENT_TIMED_FIRST, &nA, &f1, &f2,
                                                      &nB,
                                                      &f3, nPlayer);
        }
        pView->script.nHandledEvent = CAMEVENT_TIMED_FIRST;
        pView->script.nRequestedEvent = CAMEVENT_TIMED_FIRST;
    }
    if (pShot != NULL) {
        CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, nA, f1, f2, nB, f3);
        if (pView->script.nFade != CAMFADE_NONE) {
            pView->script.fFadeTime = 0.0f;
            pView->script.nFade = CAMFADE_IN;
        }
        pView->script.nModeStep = 0;
        pView->script.nModeState = 0;
    }
}

// The pre-shot camera's tick: when the event asked for (script.nRequestedEvent) changes, start its
// shot; the request is dropped when the golfer's animation has less than a second left and the camera
// has not cut yet (script.nModeStep, which CAMEVENT_PRESHOT_TIMED sets).
void GolfCamera_ProcessPreShotCamera(CameraController_t* pView, int nPlayer) {
    f32* pCam;
    f32* pSub;
    u8 bStart;
    f32 f1;
    f32 f2;
    int nB;
    f32 f3;
    int nA;
    CameraChainLink* pShot;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    nB = CAMEVENT_NONE;
    bStart = 1;
    f1 = 0.0f;
    f2 = 0.0f;
    f3 = 0.0f;
    nA = CAMINTERP_CUT;
    if (pView->script.nRequestedEvent != pView->script.nHandledEvent) {
        if (pView->script.nRequestedEvent == CAMEVENT_PRESHOT_TIMED) {
            pView->script.nModeStep = 1;
            if (pView->script.nFade != CAMFADE_NONE) {
                pView->script.fFadeTime = 0.0f;
                pView->script.nFade = CAMFADE_IN;
            }
        }
        if (pView->script.nModeStep < 1 && fn_80062C28(gPlayers[nPlayer].pCharacterAnim) < 1.0f) {
            bStart = 0;
        }
        pView->script.nHandledEvent = pView->script.nRequestedEvent;
        if (bStart) {
            pShot = DynamicCam_ChooseScriptInSequence(pView->pSequence, pView->script.nRequestedEvent, &nA,
                                                      &f1,
                                                      &f2, &nB, &f3, nPlayer);
            if (pShot != NULL) {
                CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, nA, f1, f2, nB,
                                               f3);
            }
        }
    }
    CamScript_RunScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, gSession.fFrameTime);
}

// The swing camera. The special swing is cleared (CameraController_t.nSpecialSwingType SPECIALSWING_NONE,
// heartbeat and shutter off, the comic camera off) and the pre-flight sequence picked: outside a replay the
// one already saved (pSwingSequence), else the follow-on (type 3) of a type-1 or type-2 sequence, or a new
// one for the lie; outside a replay the pick is saved (pSwingSequence, pSavedSequence). The shot: outside a
// replay the saved one (pSwingShot, or alternate nAlternateSwing), else the sequence's CAMEVENT_ANY shot,
// which a human's big height difference to the target (over 10 up or down: alternates 4 and 2) or, with
// Grass_IsLoaded, lies 3..5 without club 2 (alternate 5) can replace. A shot that would hide the golfer is
// swapped for one from sequence 0x1C, split screen skips to the chain's last shot, and golfer animation 11
// takes the paired sequence or camera. It starts as a cut unless the view comes from CAMMODE_SHOT_SETUP
// with a sequence that allows a blend (nPlayerType CAMPLAYER_HUMAN).
void GolfCamera_InitSwingCamera(CameraController_t* pView, int nPlayer) {
    int nA;
    f32 f1;
    f32 f2;
    int nB;
    f32 f3;
    CameraSequence_t* pAltSeq;
    CameraChainLink* pAltShot;
    CameraChainLink* pShot = NULL;
    CameraChainLink* pClear = NULL;
    f32* pCam;
    f32* pSub;
    int nLie;
    CameraSequence_t* pOldSeq;
    CameraSequence_t* pSeq;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    pOldSeq = pView->pSequence;
    pView->script.bFairwayFix = 0;
    gpGolfCamManager->fUnread = 0.0f;
    gpGolfCamManager->bGameBreakerCamPicked = 0;
    GolfCamera_TurnOffComicCam(pView, nPlayer);
    pView->nSpecialSwingType = SPECIALSWING_NONE;
    gpGolfCamManager->bHeartBeatCam = 0;
    gpGolfCamManager->bShutterCam = 0;
    nLie = gPlayers[nPlayer].ball.nLie;
    if (pView->pSwingSequence != NULL && !gSession.bReplay) {
        pView->pSequence = pView->pSwingSequence;
    } else if (pView->pSequence != NULL && (pView->pSequence->nStateType == CAMSTATE_SHOT_SETUP
                                   || pView->pSequence->nStateType == CAMSTATE_PRE_SHOT)
               && pView->pSequence->pNext != pView->pSequence && pView->pSequence->pNext != NULL
                       && pView->pSequence->pNext->nStateType
                       == CAMSTATE_SWING) {
        pView->pSequence = pView->pSequence->pNext;
        if (!gSession.bReplay) {
            pView->pSwingSequence = pView->pSequence;
        }
    } else {
        pView->pSequence = DynamicCam_ChoosePreFlightSequence(nPlayer, nLie, CAMSTATE_SWING);
        if (!gSession.bReplay) {
            pView->pSwingSequence = pView->pSequence;
        }
    }
    if (!gSession.bReplay) {
        pView->pSwingSequence = pView->pSequence;
        pView->pSavedSequence = pView->pSequence;
    }
    if (pView->pSwingShot != NULL && !gSession.bReplay) {
        if (pView->nAlternateSwing > 0 && pView->nAlternateSwing != 3) {
            pShot = GolfCamera_GetAlternateSwingCamera(pView->nAlternateSwing, nPlayer);
        }
        if (pShot == NULL) {
            pShot = pView->pSwingShot;
        }
        f3 = 0.0f;
        nB = CAMEVENT_NONE;
        nA = CAMINTERP_CUT;
        f2 = 100.0f;
        f1 = 0.0f;
    } else {
        pShot = DynamicCam_ChooseScriptInSequence(pView->pSequence, CAMEVENT_ANY, &nA, &f1, &f2, &nB, &f3,
                                                  nPlayer);
        if (!gSession.bReplay) {
            pView->nAlternateSwing = 0;
            pView->pSwingShot = pShot;
        }
        if (!PLR_IsAIPlayer(nPlayer)) {
            f32 fRise = gPlayers[nPlayer].targetPos[1] - gPlayers[nPlayer].Pos[1];
            if (fRise > 10.0f) {
                pShot = GolfCamera_GetAlternateSwingCamera(4, nPlayer);
                if (pShot == NULL) {
                    pShot = pView->pSwingShot;
                } else {
                    pView->nAlternateSwing = 4;
                    f3 = 0.0f;
                    nB = CAMEVENT_NONE;
                    nA = CAMINTERP_CUT;
                    f2 = 100.0f;
                    f1 = 0.0f;
                }
            } else if (fRise < -10.0f) {
                pShot = GolfCamera_GetAlternateSwingCamera(2, nPlayer);
                if (pShot == NULL) {
                    pShot = pView->pSwingShot;
                } else {
                    pView->nAlternateSwing = 2;
                    f3 = 0.0f;
                    nB = CAMEVENT_NONE;
                    nA = CAMINTERP_CUT;
                    f2 = 100.0f;
                    f1 = 0.0f;
                }
            }
        }
        if (Grass_IsLoaded() && (nLie == 3 || nLie == 4 || nLie == 5) && gPlayers[nPlayer].club != 2) {
            pShot = GolfCamera_GetAlternateSwingCamera(5, nPlayer);
            if (pShot == NULL) {
                pShot = pView->pSwingShot;
            } else {
                pView->nAlternateSwing = 5;
                f3 = 0.0f;
                nB = CAMEVENT_NONE;
                nA = CAMINTERP_CUT;
                f2 = 100.0f;
                f1 = 0.0f;
            }
        }
    }
    if (pShot != NULL) {
        if (CameraScript_WillGolferBeOccludedInThisView(nPlayer, pShot, &pView->script)) {
            pSeq = DynamicCam_ChoosePreFlightSequence(nPlayer, nLie, CAMSTATE_SWING_OBSTRUCTED);
            if (pSeq != NULL) {
                pClear = DynamicCam_ChooseScriptInSequence(pSeq, CAMEVENT_ANY, &nA, &f1, &f2, &nB, &f3,
                                                           nPlayer);
            }
            if (pClear != NULL) {
                pView->pSequence = pSeq;
                pShot = pClear;
                pView->nAlternateSwing = 0;
            }
        }
        if (pView->pSwingShot != NULL) {
            // the saved shot moves on to the last shot of its chain, stopping before one whose move waits
            // for the flight or the downswing
            while (pView->pSwingShot->pNext != NULL) {
                if (pView->pSwingShot->pNext->nInterpType == CAMINTERP_LERP_IN_FLIGHT
                    || pView->pSwingShot->pNext->nInterpType == CAMINTERP_ARC_IN_FLIGHT
                    || pView->pSwingShot->pNext->nInterpType == CAMINTERP_LERP_ON_DOWNSWING
                    || pView->pSwingShot->pNext->nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
                    break;
                }
                pView->pSwingShot = pView->pSwingShot->pNext;
            }
        }
        if (gSession.nSplitScreen || pView->bSkipFancyPreshotCams) {
            while (pShot->pNext != NULL) {
                if (pShot->pNext->nInterpType == CAMINTERP_LERP_IN_FLIGHT
                    || pShot->pNext->nInterpType == CAMINTERP_ARC_IN_FLIGHT
                    || pShot->pNext->nInterpType == CAMINTERP_LERP_ON_DOWNSWING
                    || pShot->pNext->nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
                    break;
                }
                pShot = pShot->pNext;
            }
            nA = CAMINTERP_CUT;
        }
        if (pView->nCurCamera != CAMMODE_SHOT_SETUP || pOldSeq == NULL || pOldSeq->nPlayerType
            != CAMPLAYER_HUMAN) {
            nA = CAMINTERP_CUT;
            f1 = 0.0f;
        }
        if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_TAP_IN
            && DynamicCam_ChoosePairedSequenceOrCamera(nPlayer, 0, &pAltSeq, &pAltShot)) {
            if (pAltSeq != NULL) {
                pView->pSequence = pAltSeq;
                pShot = DynamicCam_ChooseScriptInSequence(pAltSeq, CAMEVENT_ANY, &nA, &f1, &f2, &nB, &f3,
                                                          nPlayer);
            } else if (pAltShot != NULL) {
                nA = CAMINTERP_CUT;
                pShot = pAltShot;
                f1 = 0.0f;
                f2 = 100.0f;
                nB = CAMEVENT_NONE;
                f3 = 0.0f;
            }
        }
        CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, nA, f1, f2, nB, f3);
        if (gSession.nSplitScreen) {
            pView->script.pNextShot = NULL;
        }
        pView->script.nModeStep = 0;
        if (pView->script.nFade == CAMFADE_OUT_DONE) {
            pView->script.nFade = CAMFADE_IN;
            pView->script.fFadeTime = 0.0f;
        }
    }
}

// The swing camera's tick: a next shot whose move waits for the flight or the downswing is hidden while the
// script runs; in super slow motion the script steps one fixed frame (FRAME_TIME); on the downswing the
// moves that wait for it start.
void GolfCamera_ProcessSwingCamera(CameraController_t* pView, int nPlayer) {
    f32* pCam;
    f32* pSub;
    f32 fTime;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    fTime = gSession.fFrameTime;
    if (pView->script.nInterpType == CAMINTERP_LERP_IN_FLIGHT
        || pView->script.nInterpType == CAMINTERP_ARC_IN_FLIGHT
        || pView->script.nInterpType == CAMINTERP_LERP_ON_DOWNSWING
        || pView->script.nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
        pView->script.pNextShot = NULL;
    }
    if (GameEffects_IsSlowDownSwingOn(nPlayer) && gSession.nPaused == 0) {
        fTime = FRAME_TIME;
    }
    CamScript_RunScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, fTime);
    if (pView->script.nInterpType == CAMINTERP_LERP_IN_FLIGHT
        || pView->script.nInterpType == CAMINTERP_ARC_IN_FLIGHT
        || pView->script.nInterpType == CAMINTERP_LERP_ON_DOWNSWING
        || pView->script.nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
        pView->script.pNextShot = pView->script.pShot->pNext;
    }
    if (gPlayers[nPlayer].swing.nState == SW_DOWN_SWING) {
        if (pView->script.nInterpType == CAMINTERP_LERP_ON_DOWNSWING) {
            pView->script.nInterpType = CAMINTERP_LERP;
            pView->script.fCamTime = 0.0f;
            pView->script.bBlendPending = 1;
        } else if (pView->script.nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
            pView->script.nInterpType = CAMINTERP_ARC;
            pView->script.fCamTime = 0.0f;
            pView->script.bBlendPending = 1;
        }
    }
}

// The slow-motion swing replay (GS_REPLAY_SWING): the replay's counters (script.nModeStep,
// nModeState) and clock to 0, then the replay camera set up from the view's position and aim.
void GolfCamera_InitReplaySwingCamera(CameraController_t* pView, int nPlayer) {
    void* pCam;
    void* pSub;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    pView->script.nModeStep = 0;
    pView->script.nModeState = 0;
    pView->script.fCamTime = 0.0f;
    gpGolfCamManager->fUnread = 0.0f;
    GolfCamera_CreateReplayCamera(pView, pCam, pSub, nPlayer);
}

// The swing replay's tick. While the slow-motion swing camera is on, its own tick moves the camera first;
// otherwise the tuning's vReplayTint is drawn over the view, fading out over the tuning's
// fReplayTintTime seconds. After the script's update, if the slow-motion camera is on and the shot
// changed: from a shot with no follow-on the script ends (CAMINTERP_CUT, no next shot), else the
// old shot is queued again.
void GolfCamera_ProcessReplaySwingCamera(CameraController_t* pView, int nPlayer) {
    f32 v[4];
    f32* pCam;
    f32* pSub;
    CameraChainLink* pShot;
    s32 nNextKind;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    if (GolfCamera_IsSlowMoSwingCamActive()) {
        GolfCamera_UpdateSwingSlowMoCamera(pView, pCam, pSub, nPlayer);
    }
    LLMath_CopyVec(gpCamTuning->vReplayTint, v);
    if (!GolfCamera_IsSlowMoSwingCamActive() && pView->script.fCamTime < gpCamTuning->fReplayTintTime) {
        v[3] *= 1.0f - pView->script.fCamTime / gpCamTuning->fReplayTintTime;
        PostFx_SetFade(1, ViewController_GetCurrentViewControllerID(), v);
    }
    pShot = pView->script.pShot;
    nNextKind = pView->script.nInterpType;
    CamScript_RunScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, gSession.fFrameTime);
    if (GolfCamera_IsSlowMoSwingCamActive() && pShot != pView->script.pShot) {
        if (pShot != NULL && pShot->pNext == NULL) {
            pView->script.nInterpType = CAMINTERP_CUT;
            pView->script.fInterpTime = 0.0f;
            pView->script.pNextShot = NULL;
        } else {
            pView->script.pNextShot = pShot;
            pView->script.nInterpType = nNextKind;
        }
    }
}

// The 3-screen comic-book swing camera: start the comic camera (GoComicCam.c; the 3x3
// grid for SPECIALSWING_9SCREEN, else the three panels side by side) and mark it on (bComicCam).
void GolfCamera_Init3ScreenCamera(CameraController_t* pView, int nPlayer) {
    if (pView->nSpecialSwingType == SPECIALSWING_9SCREEN) {
        ComicCam_StartComicCam(COMICCAM_9SCREEN_RAPID, pView, nPlayer);
    } else {
        ComicCam_StartComicCam(COMICCAM_3SCREEN, pView, nPlayer);
    }
    gpGolfCamManager->bComicCam = 1;
}

// The 3-screen camera's tick: when the comic camera's own tick (GoComicCam) says it is done, the comic
// camera is turned off and the view goes straight on to the ball-flight camera, running its first
// tick; until then the script's update.
void GolfCamera_Process3ScreenCamera(CameraController_t* pView, int nPlayer) {
    f32* pCam;
    f32* pSub;
    int nView;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    nView = gPlayers[nPlayer].viewControllerID[0];
    if (ComicCam_UpdateComicCam(pView, nPlayer, gSession.fFrameTime)) {
        GolfCamera_TurnOffComicCam(pView, nPlayer);
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_BALL_FLIGHT, nPlayer,
                                       nView);
        GolfCamera_ProcessBallFlightCamera(pView, nPlayer);
    } else {
        CamScript_RunScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, gSession.fFrameTime);
    }
}

// When the comic camera is on (bComicCam): the view's viewport back to the whole screen (0,0-1,1), the
// render context's matrices and the render state updated, and bComicCam and bUnread1 cleared. Called
// by the swing camera's init, the 3-screen camera's tick, when the ball's flight ends
// (STATEFUNC_SimulateExit) and when the special swings are stopped.
void GolfCamera_TurnOffComicCam(CameraController_t* pView, int nPlayer) {
    int nView = gPlayers[nPlayer].viewControllerID[0];
    if (gpGolfCamManager->bComicCam) {
        VM_vSetViewportRect(RC_spGetRenderCtxViewport(ViewController_GetRenderContext(nView)), 0.0f, 0.0f,
                            1.0f, 1.0f);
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

// The heartbeat camera: a cut to a random CAMSTATE_HEARTBEAT shot (CAMSTATE_REPLAY_SWING without one) other
// than the current one, unless it would hide the golfer; a fade in, and super slow motion slowed so the
// swing up to the ball hit lasts the tuning's beats.
void GolfCamera_InitHeartBeatCamera(CameraController_t* pView, int nPlayer) {
    f32* pCam = CameraController_GetCameraOrigin(pView);
    f32* pSub = CameraController_GetCameraLookPoint(pView);
    f32 v[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    CameraChainLink* pShot;
    f32 fRate;
    f32 fStart = 0.0f;      // fake match: a variable, not the literal (x - 0.0f folds away)
    pShot = DynamicCam_ChooseScript(nPlayer, CAMSTATE_HEARTBEAT, pView->script.pShot);
    if (pShot == NULL) {
        pShot = DynamicCam_ChooseScript(nPlayer, CAMSTATE_REPLAY_SWING, pView->script.pShot);
    }
    if (pShot != NULL && !CameraScript_WillGolferBeOccludedInThisView(nPlayer, pShot, &pView->script)) {
        CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT, 0.0f,
                                       100.0f, CAMEVENT_NONE, 0.0f);
    }
    pView->script.nModeStep = 0;
    pView->script.fModeProgress = 0.0f;
    gpGolfCamManager->bHeartBeatCam = 1;
    CameraController_FadeIn(pView, gpCamTuning->fBeatFadeInTime, v);
    fRate = (FRAME_RATE *
             (GolfCam_GetBlendTagTime(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_HIT) - fStart))
          / (FRAME_RATE
             * (gpCamTuning->fBeatFadeInTime * (gpCamTuning->nBeatFrames * (gpCamTuning->nBeats + 1))
                       + (gpCamTuning->nBeats * gpCamTuning->fBeatFadeOutTime
                          + gpCamTuning->nBeats * gpCamTuning->fBeatHoldTime)));
    GameEffects_SetSuperSlowMo(1, fRate, nPlayer);
    gpGolfCamManager->fHeartBeatSlowMo = fRate;
}

// The heartbeat camera's tick. While bHeartBeatCam is set, each beat (every nBeatFrames steps of
// script.nModeStep, nBeats of them) cuts to a new angle, the last to the saved shot pSwingShot. The
// script steps one fixed frame (FRAME_TIME) at a time.
void GolfCamera_ProcessHeartBeatCamera(CameraController_t* pView, int nPlayer) {
    f32* pCam = CameraController_GetCameraOrigin(pView);
    f32* pSub = CameraController_GetCameraLookPoint(pView);
    CameraChainLink* pShot = NULL;
    f32 v[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    if (gSession.nPaused == 0) {
        if (gpGolfCamManager->bHeartBeatCam) {
            if (pView->script.nFade == CAMFADE_IN_DONE) {
                if (pView->script.nModeStep >= gpCamTuning->nBeats * gpCamTuning->nBeatFrames) {
                    gpGolfCamManager->bHeartBeatCam = 0;
                } else if ((pView->script.nModeStep + 1) % gpCamTuning->nBeatFrames == 0) {
                    CameraController_FadeOut(pView, gpCamTuning->fBeatFadeOutTime, v);
                } else {
                    CameraController_FadeIn(pView, gpCamTuning->fBeatFadeInTime, v);
                    pView->script.nModeStep++;
                }
            } else if (pView->script.fModeProgress > gpCamTuning->fBeatHoldTime) {
                if (pView->script.nModeStep >= (gpCamTuning->nBeats - 1) * gpCamTuning->nBeatFrames) {
                    pShot = pView->pSwingShot;
                }
                if (pShot == NULL) {
                    pShot = DynamicCam_ChooseScript(nPlayer, CAMSTATE_HEARTBEAT, pView->script.pShot);
                }
                if (pShot == NULL) {
                    pShot = DynamicCam_ChooseScript(nPlayer, CAMSTATE_REPLAY_SWING, pView->script.pShot);
                }
                if (pShot != NULL
                    && !CameraScript_WillGolferBeOccludedInThisView(nPlayer, pShot, &pView->script)) {
                    CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT,
                                                   0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
                }
                CameraController_FadeIn(pView, gpCamTuning->fBeatFadeInTime, v);
                pView->script.nModeStep++;
                pView->script.fModeProgress = 0.0f;
            } else if (pView->script.nFade == CAMFADE_NONE || pView->script.nFade == CAMFADE_OUT_DONE
                       || pView->script.nFade == CAMFADE_HOLD) {
                pView->script.fModeProgress += FRAME_TIME;
                CameraController_HoldFadeColor(pView, v);
            }
        }
        CamScript_RunScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, FRAME_TIME);
    }
}

// The shutter camera: a cut to a random CAMSTATE_SHUTTER_1 shot (CAMSTATE_REPLAY_SWING without one) other
// than the current one, with the game in super slow motion.
void GolfCamera_InitShutterCamera(CameraController_t* pView, int nPlayer) {
    void* pCam;
    void* pSub;
    CameraChainLink* pShot;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    pShot = DynamicCam_ChooseScript(nPlayer, CAMSTATE_SHUTTER_1, pView->script.pShot);
    if (pShot == NULL) {
        pShot = DynamicCam_ChooseScript(nPlayer, CAMSTATE_REPLAY_SWING, pView->script.pShot);
    }
    if (pShot != NULL) {
        CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT, 0.0f,
                                       100.0f, CAMEVENT_NONE, 0.0f);
    }
    pView->script.nModeStep = 0;
    pView->script.fModeProgress = 0.0f;
    pView->script.fModeMeasure = 0.0f;
    gpGolfCamManager->bShutterCam = 1;
    pView->script.fModeMeasure = 0.0f;
    GameEffects_SetSuperSlowMo(1, 1.0f, nPlayer);
}

// The shutter camera's tick: around script.fModeProgress 0 the shutter (black overlays,
// PostFx_SetFocus and PostFx_SetFade, on view 0) closes and reopens over 0.15 s either side; the script
// steps one fixed frame (FRAME_TIME). At a third and at two thirds of the swing up to the hit the
// shutter fires (script.fModeProgress back to -0.15), and when it reaches 0 the camera cuts to a
// random shot other than the current one, of CAMSTATE_SHUTTER_2 or _3 (script.nModeStep).
void GolfCamera_ProcessShutterCamera(CameraController_t* pView, int nPlayer) {
    f32* pCam = CameraController_GetCameraOrigin(pView);
    f32* pSub = CameraController_GetCameraLookPoint(pView);
    f32 v[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    f32 fTime;
    f32 fSwing;
    f32 fStart = 0.0f;      // fake match: a variable, not the literal (x - 0.0f folds away)
    CameraChainLink* pShot;
    if (gSession.nPaused == 0) {
        fTime = pView->script.fModeProgress;
        if (fTime < 0.0f) {
            v[3] = 0.5f * (1.0f - -fTime / 0.15f);
            PostFx_SetFocus(1, v, 0, 0, 0.5f, 0.5f);
            v[3] = v[3] * 2.0f;
            v[3] = v[3] * v[3];
            v[3] = v[3] / 2.0f;
            PostFx_SetFade(1, 0, v);
        } else if (fTime < 0.15f) {
            v[3] = 0.5f * (1.0f - fTime / 0.15f);
            PostFx_SetFocus(1, v, 0, 0, 0.5f, 0.5f);
            PostFx_SetFade(1, 0, v);
            v[3] = v[3] * 2.0f;     // the result is not used
            v[3] = v[3] * v[3];
            v[3] = v[3] / 2.0f;
        }
        CamScript_RunScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, FRAME_TIME);
        pView->script.fModeProgress += gSession.fFrameTime;
        pView->script.fModeMeasure += gSession.fFrameTime;
        fSwing = GolfCam_GetBlendTagTime(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_HIT) - fStart;
        if (pView->script.nModeStep == 0 && pView->script.fModeMeasure > fSwing / 3.0f) {
            pView->script.fModeProgress = -0.15f;
            pView->script.nModeStep++;
        } else if (pView->script.nModeStep == 1 && pView->script.fModeMeasure > 2.0f * (fSwing / 3.0f)) {
            pView->script.fModeProgress = -0.15f;
            pView->script.nModeStep++;
        }
        if (fTime < 0.0f && gSession.fFrameTime + fTime >= 0.0f) {
            pShot = DynamicCam_ChooseScript(nPlayer, pView->script.nModeStep + CAMSTATE_SHUTTER_1,
                                            pView->script.pShot);
            if (pShot != NULL) {
                CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT,
                                               0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
            }
        }
    }
}

// The ball-flight camera: pick the flight sequence (the pre-flight sequence's follow-on if it has
// one, else one for the shot's lie, surface class and distance), fall back on the current camera as
// a hand-made shot, and start the matrix camera or the super zoom when the swing camera asks.
void GolfCamera_InitBallFlightCamera(CameraController_t* pView, int nPlayer) {
    f32 vAim[4];
    f32 vDiff[4];
    f32* pCam;
    f32* pSub;
    int nClass;
    int nLie;
    f32 fDist;
    CameraSequence_t* pSeq;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    pView->script.bFairwayFix = 0;
    nLie = gPlayers[nPlayer].ball.nLie;
    if (gSession.bReplay && gPlayers[nPlayer].estimatedBall.nState == 0) {
        // a replay whose look-ahead ball has stopped: the distance that ball went
        if (gPlayers[nPlayer].estimatedBall.nSurface >= 0) {
            nClass = gSurfaceTypes[gPlayers[nPlayer].estimatedBall.nSurface].lieID;
        } else {
            nClass = SURFCLASS_OTHER_e;
        }
        LLMath_Subtract3(gPlayers[nPlayer].estimatedBall.vPos, gPlayers[nPlayer].ball.vStart, vDiff);
        fDist = Math_Sqrt(LLMath_LengthSquared3(vDiff));
    } else {
        fDist = EXPERT_PlrClubDistance(nPlayer, gPlayers[nPlayer].type, gPlayers[nPlayer].club);
        fDist *= Physics_GetLiePowerPercentage(&gPlayers[nPlayer].ball);
        fDist *= SW_vGetShotPower(nPlayer);
        nClass = SURFCLASS_FAIRWAY_e;
        LLMath_Subtract3(gPlayers[nPlayer].targetPos, gPlayers[nPlayer].Pos, vAim);
        LLMath_Normalize3(vAim, vAim);
        Vec3_Scale(fDist, vAim, vAim);
        LLMath_Add3(vAim, gPlayers[nPlayer].Pos, pView->script.vLandingEstimate);
    }
    if (pView->pSequence != NULL && pView->pSequence->nStateType == CAMSTATE_SWING && pView->pSequence->pNext
        != pView->pSequence
        && pView->pSequence->pNext
        != NULL
        && pView->pSequence->pNext->nStateType == CAMSTATE_BALL_FLIGHT
                && DynamicCam_IsValidFlightSequence(pView->pSequence->pNext, nPlayer)) {
        pView->pSequence = pView->pSequence->pNext;
    } else {
        pView->pSequence = DynamicCam_ChooseSequence(nPlayer, nLie, nClass, CAMSTATE_BALL_FLIGHT, 1, fDist);
    }
    if (gPlayers[nPlayer].type == SHOT_TYPE_FLOP_e
        && (pView->pSequence == NULL || pView->pSequence->nShotType != CAMSHOT_FLOP)) {
        pSeq = DynamicCam_ChooseSequence(nPlayer, nLie, nClass, CAMSTATE_BALL_FLIGHT, 0, fDist);
        if (pSeq != NULL && pSeq->nShotType == CAMSHOT_FLOP) {
            pView->pSequence = pSeq;
        }
    }
    if (pView->pSequence == NULL) {
        CameraScript_RecordCurrentCam(&pView->customShot, pCam, pSub, nPlayer, &pView->script, 0);
        pView->script.pShot = &pView->customShot;
        pView->script.pNextShot = NULL;
        pView->script.fCamTime = 0.0f;
        pView->script.pShot->fShakeSpeed = 0.0f;
    }
    if (pView->script.pShot != NULL && pView->script.pNextShot != NULL
        && pView->script.nInterpType == CAMINTERP_LERP_IN_FLIGHT) {
        pView->script.nInterpType = CAMINTERP_LERP;
        pView->script.fCamTime = 0.0f;
        pView->script.bBlendPending = 1;
    } else if (pView->script.pShot != NULL && pView->script.pNextShot != NULL
               && pView->script.nInterpType == CAMINTERP_ARC_IN_FLIGHT) {
        pView->script.nInterpType = CAMINTERP_ARC;
        pView->script.fCamTime = 0.0f;
        pView->script.bBlendPending = 1;
    } else if (pView->script.pNextShot == NULL) {
        if (GolfCamera_Choose3ScreenCam(pView, nPlayer)) {
            CameraScript_RecordCurrentCam(&pView->customShot, pCam, pSub, nPlayer, &pView->script, 0);
            pView->customShot.pPrev = pView->script.pShot;
            pView->script.pShot = &pView->customShot;
            pView->script.fCamTime = 0.0f;
            pView->script.pShot->fLength = -1.0f;
            pView->script.pNextShot = NULL;
        } else {
            CameraScript_RecordCurrentCam(&pView->customShot, pCam, pSub, nPlayer, &pView->script, 0);
            pView->customShot.pPrev = pView->script.pShot;
            pView->script.pShot = &pView->customShot;
            pView->script.fCamTime = 0.0f;
            if (pView->pSequence != NULL) {
                pView->script.pShot->fLength = pView->pSequence->fLength;
            } else {
                pView->script.pShot->fLength = 1.0f;
            }
            pView->script.pNextShot = NULL;
        }
    }
    pView->script.pLastShot = NULL;
    if (GolfCamera_ChooseImpactMatrixCam(pView, nPlayer)) {
        gpGolfCamManager->bMatrixCam = 1;
        Character_AlignCharacterForShotImpact(gPlayers[nPlayer].pCharacterAnim);
        SKATime_Pause(&gPlayers[nPlayer].pCharacterAnim->anim);
        GolfCamera_CreateMatrixCamera(pView, pCam, pSub, nPlayer);
        pView->script.fModeProgress = 0.0f;
        EVENT_Trigger(nPlayer, kEventID_StartMatrixCam, NULL, -1);
    } else if (GolfCamera_ChooseSuperZoomCam(pView, nPlayer)) {
        gpGolfCamManager->bSuperZoomCam = 1;
        SKATime_Pause(&gPlayers[nPlayer].pCharacterAnim->anim);
        GolfCamera_CreateSuperZoomCamera(pView, pCam, pSub, nPlayer);
        EVENT_Trigger(nPlayer, kEventID_StartSuperZoomCam, NULL, -1);
    } else if (pView->nSpecialSwingType == SPECIALSWING_SLOW_BACKSWING || pView->nSpecialSwingType
               == SPECIALSWING_SLOW_DOWNSWING) {
        pView->script.pShot->fLength = 1.0f;
    }
    pView->script.nRequestedEvent = CAMEVENT_FLIGHT_START;
    pView->script.nHandledEvent = CAMEVENT_ANY;
    if (pView->script.nFade != CAMFADE_NONE && pView->script.nFade != CAMFADE_IN) {
        pView->script.nFade = CAMFADE_NONE;
    }
}

// The ball-flight camera's tick: when the current shot has run its time (or, once, when
// GameEffects_IsPredictedGameBreakerOn's GameBreaker comes on), pick the next one: for a CPU player
// or in a replay a static camera for the ball's state, else the sequence's latest kind-0x18 choice
// the flight has reached, else a shot of the kind asked for. Some cuts (type 5) wait for the
// golfer's CHARANIM_WATCH_BALL, which is started first. While the matrix camera or the super zoom
// runs, its tick (GolfCamera_UpdateMatrixCamera, GolfCamera_UpdateSuperZoomCamera) gives the
// script's time step.
void GolfCamera_ProcessBallFlightCamera(CameraController_t* pView, int nPlayer) {
    f32 vOld[4];
    f32 f1;
    int nA;
    f32 f2;
    int nB;
    CameraChainLink* pAltShot;
    CameraSequence_t* pAltSeq;
    f32 f3;
    f32* pCam;
    f32* pSub;
    CameraChainLink* pShot;
    CameraSequence_t* pSeq;
    f32 fTime;
    f32 fBest;
    f32 fNow;
    f32 f;
    int nBest;
    int i;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    f1 = 0.0f;
    nA = CAMINTERP_CUT;
    nB = CAMEVENT_NONE;
    pShot = NULL;
    f3 = 0.0f;
    RC_spGetRenderCtxViewport(ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0]));
    vec4flt_Copy3(pCam, vOld);
    CameraController_CheckForEvents(pView, nPlayer);
    if (GolfCamera_IsMatrixCamActive()) {
        fTime = GolfCamera_UpdateMatrixCamera(pView, pCam, pSub, nPlayer);
    } else if (GolfCamera_IsSuperZoomCamActive()) {
        fTime = GolfCamera_UpdateSuperZoomCamera(pView, pCam, pSub, nPlayer);
    } else {
        fTime = gSession.fFrameTime;
    }
    if (gSession.fFrameTime != 0.0f && !pView->script.bFairwayFix
        && ((!gpGolfCamManager->bGameBreakerCamPicked && GameEffects_IsPredictedGameBreakerOn())
            || ((pView->script.pShot == NULL || pView->script.fCamTime > pView->script.pShot->fLength)
                && (pView->script.pNextShot == NULL || pView->pSwingShot != pView->script.pShot)))) {
        if (gSession.bReplay || PLR_IsAIPlayer(nPlayer)) {
            if (gPlayers[nPlayer].club == CLUB_PUTTER_e) {
                pShot = StaticCam_ChooseScript(nPlayer, STATICCAM_EVENT_PUTT, 0, pView->script.pShot);
            } else if (gPlayers[nPlayer].ball.nState == 2) {
                if (gPlayers[nPlayer].ball.nCollideCount > 0) {
                    pShot = StaticCam_ChooseScript(nPlayer, STATICCAM_EVENT_BALL_BOUNCED, 0,
                                                   pView->script.pShot);
                } else {
                    pShot = StaticCam_ChooseScript(nPlayer, STATICCAM_EVENT_BALL_IN_AIR, 0,
                                                   pView->script.pShot);
                }
            } else {
                pShot = StaticCam_ChooseScript(nPlayer, STATICCAM_EVENT_BALL_ON_GROUND, 0,
                                               pView->script.pShot);
            }
        }
        if (pShot == NULL) {
            // the latest CAMEVENT_FLIGHT_SHARE choice the flight has already reached
            fBest = 0.0f;
            nBest = -1;
            fNow = CamScript_EstimateBallFlightPercent(nPlayer, &pView->script);
            pSeq = pView->pSequence;
            if (pSeq != NULL) {
                for (i = 0; i < pSeq->nChoices; i++) {
                    if (pSeq->pChoices[i].nEvent == CAMEVENT_FLIGHT_SHARE && pSeq->pChoices[i].fFlightShare
                        < fNow
                        && pSeq->pChoices[i].fFlightShare > fBest) {
                        fBest = pSeq->pChoices[i].fFlightShare;
                        nBest = i;
                    }
                }
            }
            if (nBest >= 0 && pSeq != NULL && pSeq->pChoices[nBest].pShot != pView->script.pLastShot) {
                pShot = pSeq->pChoices[nBest].pShot;
                nA = pSeq->pChoices[nBest].nInterpType;
                f1 = pView->pSequence->pChoices[nBest].fInterpTime;
                f2 = pView->pSequence->pChoices[nBest].fMaxSpeed;
                nB = pView->pSequence->pChoices[nBest].nTimeTrigger;
                f3 = pView->pSequence->pChoices[nBest].fTimeTriggerTime;
            } else {
                pShot = DynamicCam_ChooseScriptInSequence(pSeq, pView->script.nRequestedEvent, &nA, &f1, &f2,
                                                          &nB, &f3, nPlayer);
            }
            if (pShot == NULL && pView->script.nHandledEvent == CAMEVENT_ANY) {
                pShot = DynamicCam_ChooseScriptInSequence(pView->pSequence, CAMEVENT_FLIGHT_START, &nA, &f1,
                                                          &f2, &nB, &f3,
                                                          nPlayer);
            }
        }
        if (pShot != NULL
            && (pView->script.bFairwayFix
                || (pShot != pView->script.pLastShot && pView->script.nHandledEvent
                    != pView->script.nRequestedEvent))) {
            if ((!CameraScript_IsDefaultSwingCam(pView->script.pShot, nPlayer, pCam)
                 && pView->script.pShot->bDynamic == 0
                 && pView->script.pShot->nStateType == CAMSTATE_BALL_FLIGHT)
                || pView->script.bFairwayFix) {
                nA = CAMINTERP_CUT;
                f1 = 0.0f;
                pView->script.bFairwayFix = 0;
            }
            pView->script.pLastShot = pShot;
            if (nA != CAMINTERP_CUT && pView->script.pShot != NULL && pView->script.pShot->nStateType
                != CAMSTATE_BALL_FLIGHT) {
                if (!CameraScript_IsDefaultSwingCam(pView->script.pShot, nPlayer, pCam)) {
                    nA = CAMINTERP_CUT;
                    f1 = 0.0f;
                } else {
                    f = GameAnalysis_GetInitialDistanceToPin(nPlayer);
                    if (f > 15.0f) {
                        f1 += 0.05f * (f - 15.0f);
                    }
                }
            }
            if (!CamScript_SkipLookBackCam(&pView->script, pShot, nPlayer)) {
                if (nA == CAMINTERP_CUT && CamScript_DoesScriptTrackGolfer(pShot)
                    && gPlayers[nPlayer].type != SHOT_TYPE_PUTT_e
                    && CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim)
                            != CHARANIM_REACTION) {
                    // a cut: only once the golfer is in CHARANIM_WATCH_BALL
                    if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim)
                        == CHARANIM_WATCH_BALL) {
                        if (pView->script.pShot->bDynamic == 0
                            || (pView->script.pShot->nFromPoint != CAMPOINT_LANDING
                                && pView->script.pShot->nToPoint != CAMPOINT_LANDING)
                            || nA == CAMINTERP_CUT) {
                            CameraScript_UpdateLandingEstimate(&pView->script, nPlayer);
                        }
                        if (f3 > fn_80062C28(gPlayers[nPlayer].pCharacterAnim)) {
                            f3 = fn_80062C28(gPlayers[nPlayer].pCharacterAnim);
                        }
                        if (DynamicCam_ChoosePairedSequenceOrCamera(nPlayer, 0, &pAltSeq, &pAltShot)) {
                            if (pAltShot == NULL) {
                                CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, nA,
                                                               f1, f2, nB, f3);
                                if (GameEffects_IsPredictedGameBreakerOn()) {
                                    gpGolfCamManager->bGameBreakerCamPicked = 1;
                                }
                            } else {
                                CameraScript_InterpToNewScript(&pView->script, pAltShot, nPlayer, pCam, pSub,
                                                               nA, f1, f2, nB, f3);
                                if (GameEffects_IsPredictedGameBreakerOn()) {
                                    gpGolfCamManager->bGameBreakerCamPicked = 1;
                                }
                            }
                        } else {
                            CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, nA, f1,
                                                           f2, nB, f3);
                            if (GameEffects_IsPredictedGameBreakerOn()) {
                                gpGolfCamManager->bGameBreakerCamPicked = 1;
                            }
                        }
                        pView->script.nHandledEvent = pView->script.nRequestedEvent;
                    } else {
                        CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_WATCH_BALL);
                        pView->script.pLastShot = pView->script.pShot;
                    }
                } else {
                    CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, nA, f1, f2,
                                                   nB, f3);
                    pView->script.nHandledEvent = pView->script.nRequestedEvent;
                    if (GameEffects_IsPredictedGameBreakerOn()) {
                        gpGolfCamManager->bGameBreakerCamPicked = 1;
                    }
                }
            } else {
                pView->script.nHandledEvent = pView->script.nRequestedEvent;
            }
        }
    }
    if (pView->script.nFade == CAMFADE_OUT_DONE) {
        pView->script.nFade = CAMFADE_IN;
        pView->script.fFadeTime = 0.0f;
    }
    CamScript_RunScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, fTime);
    if (GolfCamera_IsMatrixCamActive() && gSession.nPaused == 0) {
        PostFx_SetBlur(1, ViewController_GetCurrentViewControllerID(), 0.0f, gpCamTuning->fMatrixBlur);
    }
}

// The post-shot camera: with bShowPostShotAnims set (GolfCamera_ShowPostShotAnimations) the
// GolfCamera_ChooseReactionCam shot; else the crowd flyby, else a post-shot static camera or
// the sequence's CAMEVENT_POST_SHOT shot. For a ball in sand (lies 6..8) or CAMEVENT_WATER asked for,
// only once fCamTime reaches the tuning's fPostShotSandWait.
void GolfCamera_InitPostShotCamera(CameraController_t* pView, int nPlayer) {
    CameraChainLink* pShot = NULL;
    f32* pCam = CameraController_GetCameraOrigin(pView);
    f32* pSub = CameraController_GetCameraLookPoint(pView);
    int nA = CAMINTERP_CUT;
    f32 f1 = 0.0f;
    f32 f2 = 0.0f;
    int nB = CAMEVENT_NONE;
    f32 f3 = 0.0f;
    pView->script.nModeStep = 0;
    pView->pSavedSequence = pView->pSequence;
    if (pView->script.nRequestedEvent != CAMEVENT_OUT_OF_BOUNDS && pView->script.nRequestedEvent
        != CAMEVENT_IN_HOLE
        && pView->script.nRequestedEvent != CAMEVENT_WATER) {
        CameraController_PostEvent(pView, CAMEVENT_POST_SHOT, nPlayer);
    }
    pView->script.nModeState = 0;
    if ((pView->script.nRequestedEvent != CAMEVENT_WATER && gPlayers[nPlayer].ball.nLie != 6
         && gPlayers[nPlayer].ball.nLie != 7
         && gPlayers[nPlayer].ball.nLie != 8)
        || pView->script.fCamTime >= gpCamTuning->fPostShotSandWait) {
        if (GolfCamera_ShowPostShotAnimations(pView)) {
            GolfCamera_ChooseReactionCam(pView, nPlayer, 0x40);
        } else {
            if (GM_ShowPostShotCrowdFlyby()) {
                pShot = StaticCam_GetFlyByCam(STATICCAM_CROWD_ROUTE);
            }
            if (pShot != NULL) {
                pView->script.pShot = pShot;
                pView->script.pNextShot = pShot->pNext;
                pView->script.fInterpTime = pView->script.pShot->fInterpTime;
                pView->script.nInterpType = pView->script.pShot->nInterpType;
                pView->script.fCamTime = 0.0f;
                pView->script.fSegmentShare = 0.0f;
                pView->script.fFlyByDist = 0.0f;
            } else {
                pShot = StaticCam_ChooseScript(nPlayer, STATICCAM_EVENT_POST_SHOT, 1, pView->script.pShot);
                if (pShot != NULL && fn_80062C28(gPlayers[nPlayer].pCharacterAnim) < 1.0f) {
                    pView->script.nModeState = 1;
                }
                if (pShot == NULL || pShot->nLookAtKind == CAMPOINT_GOLFER_WAIST_LAGGED) {
                    pShot = DynamicCam_ChooseScriptInSequence(pView->pSequence, CAMEVENT_POST_SHOT, &nA, &f1,
                            &f2, &nB, &f3,
                            nPlayer);
                    if (pShot != NULL && pShot->bShowGolfer == 0) {
                        pView->script.nModeState = 1;
                    }
                }
                if (pShot != NULL) {
                    CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, nA, f1, f2, nB,
                                                   f3);
                    pView->script.bFairwayFix = 0;
                }
            }
        }
        pView->script.nModeStep = 1;
    }
}

// The post-shot camera's tick. For a held hand-made shot (script.bFairwayFix) of a kind
// CamScript_DoesScriptTrackBall accepts, fLookUpOffset eases (1 in 100 a frame) towards the camera's flat
// distance to the ball / 30, kept to 0.5..5; for CAMEVENT_WATER the shot's height creeps up while it is
// less than 1 over the ground at the ball. Once the golfer's animation 9 is under way, the crowd
// flyby or the cut to the golfer. When a fly-by shot (nStateType 0) runs out, hold the camera as a
// hand-made shot looking along m's z axis (m built from pSub's three values).
void GolfCamera_ProcessPostShotCamera(CameraController_t* pView, int nPlayer) {
    f32 m[4][4];
    f32 vDelta[4];
    f32* pCam = CameraController_GetCameraOrigin(pView);
    f32* pSub = CameraController_GetCameraLookPoint(pView);
    CameraChainLink* pShot = NULL;
    f32 v[4] = {0.0f, 0.0f, 1.0f, 0.0f};
    f32 fDist;
    if (pView->script.nModeStep != 1) {
        GolfCamera_InitPostShotCamera(pView, nPlayer);
    }
    if (pView->script.bFairwayFix && CamScript_DoesScriptTrackBall(pView->script.pShot)) {
        LLMath_Subtract3(pCam, gPlayers[nPlayer].ball.vPos, vDelta);
        vDelta[1] = 0.0f;
        fDist = (f32)Math_Sqrt(LLMath_LengthSquared3(vDelta)) / 30.0f;
        fDist = (fDist < 0.5f) ? 0.5f : ((fDist > 5.0f) ? 5.0f : fDist);
        // one local for the target and the step
        fDist = 0.01f * (fDist - pView->script.pShot->fLookUpOffset);
        pView->script.pShot->fLookUpOffset += fDist;
    } else if (pView->script.nRequestedEvent == CAMEVENT_WATER) {
        if (pView->script.pShot->vPos[1]
            - Ter_GetSupportingGroundHeight(Ter_GetTGD(), gPlayers[nPlayer].Pos) < 1.0f) {
            pView->script.pShot->vPos[1] += 0.01f;
        }
    }
    if ((fn_80062C1C(gPlayers[nPlayer].pCharacterAnim) || fn_80062C10(gPlayers[nPlayer].pCharacterAnim))
        && CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_REACTION
        && (pView->script.pShot == NULL
            || (pView->script.pShot->bShowGolfer && pView->script.pShot->nStateType && nPlayer
                != CameraController_GetClippedGolfer()))) {
        if (GM_ShowPostShotCrowdFlyby()) {
            pShot = StaticCam_GetFlyByCam(STATICCAM_CROWD_ROUTE);
        }
        if (pShot != NULL) {
            pView->script.pShot = pShot;
            pView->script.pNextShot = pShot->pNext;
            pView->script.fInterpTime = pView->script.pShot->fInterpTime;
            pView->script.nInterpType = pView->script.pShot->nInterpType;
            pView->script.fCamTime = 0.0f;
            pView->script.fFlyByDist = 0.0f;
            pView->script.fSegmentShare = 0.0f;
        } else {
            GolfCamera_CutToGolferDoneAnimatingCam(pView, nPlayer);
            pView->script.nModeState = 1;
        }
    }
    if (pView->script.pShot != NULL && pView->script.pShot->nStateType == CAMSTATE_FLYBY) {
        CamScript_RunFlybyCamera(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0,
                                 gSession.fFrameTime);
        if (pView->script.pShot == NULL) {
            pView->script.fCamTime = 0.0f;
            pView->script.bFairwayFix = 0;
            mat44flt_EulerAngles(pSub[1], pSub[0], pSub[2], m);
            LLMath_mat44fltMultiply33(m, v, pSub);
            LLMath_Add3(pSub, pCam, pSub);
            CameraScript_RecordCurrentCam(&pView->customShot, pCam, pSub, nPlayer, &pView->script, 0);
            pView->script.pShot = &pView->customShot;
            pView->script.pShot->nStateType = CAMSTATE_POST_SHOT;
            pView->script.pNextShot = NULL;
            pView->script.fCamTime = 0.0f;
            pView->script.nTimeTrigger = CAMEVENT_NONE;
            pView->script.bFairwayFix = 1;
            pView->script.pShot->fShakeAmount = 0.0f;
            pView->script.pShot->fShakeSpeed = 0.0f;
            pView->script.pShot->bShowGolfer = 0;
        }
    } else {
        CamScript_RunScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, gSession.fFrameTime);
    }
}

// The ball-in-the-hole camera: the sequence is kept (pSavedSequence) and CAMEVENT_IN_HOLE asked
// for (CameraController_PostEvent). Once the golfer's plan is ready (tapInCheat 1): the reaction
// camera when the post-shot animations show, else after 2 s of the current shot the cut to the golfer,
// else it tries again on the next tick (script.nModeStep 0: the process calls this until it has run).
// Before that, the reaction camera only with the animations shown or the golfer taking the ball out
// (GS_REMOVE_BALL).
void GolfCamera_InitInHoleCamera(CameraController_t* pView, int nPlayer) {
    CameraController_GetCameraOrigin(pView);
    CameraController_GetCameraLookPoint(pView);
    GOLFERSTATE_GetCurrentState(nPlayer);
    pView->pSavedSequence = pView->pSequence;
    pView->script.nModeStep = 0;
    pView->script.nModeStep = 1;
    CameraController_PostEvent(pView, CAMEVENT_IN_HOLE, nPlayer);
    if (gPlayers[nPlayer].tapInCheat == 1) {
        if (GolfCamera_ShowPostShotAnimations(pView)) {
            GolfCamera_ChooseReactionCam(pView, nPlayer, 1);
            pView->script.nModeState = 0;
        } else if (pView->script.fCamTime > 2.0f) {
            GolfCamera_CutToGolferDoneAnimatingCam(pView, nPlayer);
        } else {
            pView->script.nModeStep = 0;
        }
    } else {
        if (GolfCamera_ShowPostShotAnimations(pView) || GOLFERSTATE_GetCurrentState(nPlayer) == GS_REMOVE_BALL) {
            GolfCamera_ChooseReactionCam(pView, nPlayer, 1);
        }
        pView->script.nModeState = 0;
    }
}

// The ball-in-the-hole camera's tick: once the golfer's animation 9 or 12 is under way, cut to the
// golfer (once).
void GolfCamera_ProcessInHoleCamera(CameraController_t* pView, int nPlayer) {
    f32* pCam;
    f32* pSub;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    if (pView->script.nModeStep != 1) {
        GolfCamera_InitInHoleCamera(pView, nPlayer);
    }
    if ((fn_80062C1C(gPlayers[nPlayer].pCharacterAnim) || fn_80062C10(gPlayers[nPlayer].pCharacterAnim))
        && (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_REACTION
            || CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_REMOVE_BALL)
        && (pView->script.pShot == NULL || pView->script.pShot->bShowGolfer) && pView->script.nModeState < 1) {
        GolfCamera_CutToGolferDoneAnimatingCam(pView, nPlayer);
        pView->script.nModeState = 1;
    }
    CamScript_RunScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, gSession.fFrameTime);
}

// The scorecard camera (the hole or the game is over: GameMode.c): fade in, over the
// tuning's fFadeTime, when a color fade is running or held (CameraController_IsFadeOutDone,
// CameraController_IsFadeOn).
void GolfCamera_InitScoreCardCamera(CameraController_t* pView, int nPlayer) {
    f32 v[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    if (CameraController_IsFadeOutDone(pView) || CameraController_IsFadeOn(pView)) {
        CameraController_FadeIn(pView, gpCamTuning->fFadeTime, v);
    }
}

// The scorecard camera's tick: the camera stays put; only the color fade (CamScript_Fade) steps on,
// one fixed frame (FRAME_TIME) a call, paused or not.
void GolfCamera_ProcessScoreCardCamera(CameraController_t* pView, int nPlayer) {
    CamScript_Fade(&pView->script, FRAME_TIME);
    pView->script.fFadeTime += FRAME_TIME;
}

// The tutorial wait: the flagstick back in, and two hand-made "TUTORIAL WAIT" shots in the
// shared state, the current one (fDist 15, its pNext pointing back at itself) and the next (fDist -15),
// with 40 s on the current one.
void GolfCamera_InitTutorialWaitCamera(CameraController_t* pView, int nPlayer) {
    f32 v[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    char szName[] = "TUTORIAL WAIT";
    if (CameraController_IsFadeOutDone(pView)) {
        CameraController_FadeIn(pView, gpCamTuning->fFadeTime, v);
    }
    ViewController_GetIndexedViewController(gPlayers[nPlayer].viewControllerID[0])->bFlagOut = 0;
    strcpy(gpGolfCamManager->customShotA.szName, szName);
    gpGolfCamManager->customShotA.pNext = &gpGolfCamManager->customShotA;
    gpGolfCamManager->customShotA.fDist = 15.0f;
    gpGolfCamManager->customShotA.fSideOffset = 0.0f;
    gpGolfCamManager->customShotA.fLookSideOffset = 0.0f;
    gpGolfCamManager->customShotA.fLookUpOffset = 2.0f;
    gpGolfCamManager->customShotA.fMinHeight = 2.0f;
    gpGolfCamManager->customShotA.fMaxHeight = 20.0f;
    gpGolfCamManager->customShotA.fFovStart = 40.0f * PI / 180.0f;    // not DEG(40.0f): that rounds one bit
                                                                   // lower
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
    strcpy(gpGolfCamManager->customShotB.szName, szName);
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
    pView->script.pShot = &gpGolfCamManager->customShotA;
    pView->script.pNextShot = &gpGolfCamManager->customShotB;
    pView->script.nInterpType = CAMINTERP_CIRCLE;
    pView->script.fInterpTime = 40.0f;
    pView->script.nArcDir = CAMERA_ARC_ANGLE_DOWN;
    pView->script.fCamTime = 0.00001f;
}

// The tutorial wait's tick: with no shot to go to, fall back on the state's own two shots.
void GolfCamera_ProcessTutorialWaitCamera(CameraController_t* pView, int nPlayer) {
    void* pCam;
    void* pSub;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    CamScript_RunScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, gSession.fFrameTime);
    if (pView->script.pNextShot == NULL) {
        pView->script.pShot = &gpGolfCamManager->customShotA;
        pView->script.pNextShot = &gpGolfCamManager->customShotB;
        pView->script.nInterpType = CAMINTERP_CIRCLE;
        pView->script.fInterpTime = 40.0f;
        pView->script.nArcDir = CAMERA_ARC_ANGLE_DOWN;
        pView->script.fCamTime = 0.00001f;
    }
}

// The menus' camera: from over the ball at height 1.5, looking along -x, a cut to a random
// CAMSTATE_FE_GOLFER shot (kept in pSwingShot).
void GolfCamera_InitFECamera(CameraController_t* pView, int nPlayer) {
    f32* pCam;
    f32* pSub;
    CameraChainLink* pShot;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    pView->script.pShot = NULL;
    pCam[0] = gPlayers[nPlayer].Pos[0];
    pCam[2] = gPlayers[nPlayer].Pos[2];
    pCam[1] = 1.5f;
    pSub[0] = pCam[0] - 1.0f;
    pSub[1] = pCam[1];
    pSub[2] = pCam[2];
    pShot = DynamicCam_ChooseScript(0, CAMSTATE_FE_GOLFER, NULL);
    if (pShot != NULL) {
        CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT, 0.0f,
                                       100.0f, CAMEVENT_NONE, 0.0f);
        pView->pSwingShot = pShot;
        pView->script.nModeStep = -1;
        pView->script.nModeState = CAMSTATE_FE_GOLFER;
    }
}

// The menus' camera's tick: on the create-a-player screen, when the part being edited changes, a cut to a
// random shot for it (by page, gpCrAPState->nScreenKind), other than the last one (pSwingShot) if it
// can.
void GolfCamera_ProcessFECamera(CameraController_t* pView, int nPlayer) {
    f32* pCam;
    f32* pSub;
    CameraChainLink* pShot;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    pShot = NULL;
    if (gpCrAPState->pShown != NULL && gpCrAPState->pShown->bLoaded
        && (pView->script.nModeStep != gpCrAPState->pShown->nGolferId || (f32)pView->script.nModeState
            != gpCrAPState->nScreenKind)) {
        switch (gpCrAPState->nScreenKind) {
        case 0:
            pShot = DynamicCam_ChooseScript(0, CAMSTATE_FE_GOLFER, pView->pSwingShot);
            if (pShot == NULL) {
                pShot = DynamicCam_ChooseScript(0, CAMSTATE_FE_GOLFER, NULL);
            }
            break;
        case 1:
            if (Character_IsLeftHanded(gpCrAPState->pShown->pChar)) {
                pShot = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_1_LEFTY, pView->pSwingShot);
                if (pShot == NULL) {
                    pShot = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_1_LEFTY, NULL);
                }
            } else {
                pShot = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_1, pView->pSwingShot);
                if (pShot == NULL) {
                    pShot = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_1, NULL);
                }
            }
            break;
        case 2:
            pShot = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_2, pView->pSwingShot);
            if (pShot == NULL) {
                pShot = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_2, NULL);
            }
            break;
        case 3:
            pShot = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_IDLE, pView->pSwingShot);
            if (pShot == NULL) {
                pShot = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_IDLE, NULL);
            }
            break;
        case 4:
            pShot = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_4, pView->pSwingShot);
            if (pShot == NULL) {
                pShot = DynamicCam_ChooseScript(0, CAMSTATE_FE_SCREEN_4, NULL);
            }
            break;
        }
        pView->script.nModeState = gpCrAPState->nScreenKind;
        if (pShot == NULL) {
            return;
        }
        CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT, 0.0f,
                                       100.0f, CAMEVENT_NONE, 0.0f);
        pView->pSwingShot = pShot;
        pView->script.nModeStep = gpCrAPState->pShown->nGolferId;
    }
    if (gpCrAPState->pShown->bLoaded) {
        CamScript_RunFEScript(nPlayer, pCam, pSub, &pView->script, &pView->customShot, 0, FRAME_TIME);
    }
}

// Switch the CrAP camera to a named shot (with an 'f' in front for some models), else to the shot nShot
// asks for (CAMSTATE_CRAP_IDLE, _FACE, _2, _CLUBS, _BALL); bBlend records the current camera and blends
// from it. The callers pass a sixth argument, n6 (0 or 1), that is not read.
void GolfCamera_SwitchCrAPCamera(CameraController_t* pView, char* szName, int nShot, u8 bBlend, u8 bForce,
                                 int n6) {
    f32* pCam;
    f32* pSub;
    CameraChainLink* pShot;
    char c;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    if (bForce && (nShot == 0 || nShot == 2)) {
        nShot = 1;
    }
    pShot = NULL;
    if (szName != NULL) {
        pShot = DynamicCam_ChooseScriptByName(szName);
        if (pShot == NULL && gpCrAPState->pShown != NULL && gpCrAPState->pShown->pChar != NULL
            && gpCrAPState->pShown->pChar->nSlot == ANIM_SLOT_FEMALE) {
            c = szName[0];
            szName[0] = 'f';
            pShot = DynamicCam_ChooseScriptByName(szName);
            szName[0] = c;
        }
    }
    if (pShot == NULL) {
        if (nShot == 0) {
            pShot = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_IDLE, NULL);
        } else if (nShot == 1) {
            pShot = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_FACE, NULL);
        } else if (nShot == 2) {
            pShot = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_2, NULL);
        } else if (nShot == 3) {
            pShot = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_CLUBS, NULL);
        } else if (nShot == 4) {
            pShot = DynamicCam_ChooseScript(0, CAMSTATE_CRAP_BALL, NULL);
        } else {
            pShot = NULL;
        }
    }
    if (pShot != NULL && pShot != pView->script.pShot && pShot != pView->script.pNextShot) {
        if (bBlend) {
            CameraScript_RecordCurrentCam(pView->script.pRecordShot, pCam, pSub, 0, &pView->script, 0);
            pView->script.pShot = pView->script.pRecordShot;
            pView->script.pNextShot = NULL;
            CameraScript_InterpToNewScript(&pView->script, pShot, 0, pCam, pSub, CAMINTERP_LERP,
                                           pShot->fInterpTime, 1000.0f, CAMEVENT_NONE, 0.0f);
        } else {
            CameraScript_InterpToNewScript(&pView->script, pShot, 0, pCam, pSub, CAMINTERP_CUT, 0.0f, 1000.0f,
                                           CAMEVENT_NONE, 0.0f);
        }
    }
    pView->script.nModeStep = gpCrAPState->pShown->nGolferId;
    pView->script.nModeState = gpCrAPState->nScreenKind;
    if (gpCrAPState->pShown->bLoaded) {
        CamScript_RunFEScript(0, pCam, pSub, &pView->script, &pView->customShot, 0, FRAME_TIME);
    }
}

// The golfer bone camera (nothing switches to it): a CAMSTATE_ANY_SECOND_VIEW shot
// started from its beginning (CameraController_StartScriptOfKind).
void GolfCamera_InitGolferBoneCamera(CameraController_t* pView, int nPlayer) {
    CameraController_StartScriptOfKind(pView, nPlayer, CAMSTATE_ANY_SECOND_VIEW);
}

// The golfer bone camera's tick: the camera 0.5 out along the golfer's bone 10's z axis and 0.1 up its
// y axis, looking at the bone (0.1 up its y axis); the view's vSide is the bone's x axis, negated. The
// script is not run.
void GolfCamera_ProcessGolferBoneCamera(CameraController_t* pView, int nPlayer) {
    f32* pCam;
    f32* pSub;
    f32 (*m)[4];
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    m = Character_GetBoneMatrix(gPlayers[nPlayer].pCharacterAnim, 10);
    LLMath_CopyVec(m[3], pSub);
    LLMath_AddScale3(pSub, m[1], 0.1f, pSub);
    Vec3_Scale(0.5f, m[2], pCam);
    LLMath_Add3(m[3], pCam, pCam);
    LLMath_AddScale3(pCam, m[1], 0.1f, pCam);
    pCam[3] = 1.0f;
    LLMath_Negate3(m[0], pView->vSide);
}

// The zoom-to-aim camera's positions. pAim: out from the ball towards the target by the shot's
// fDist, then across by fSideOffset, at customShot's vLook height. pCam: back from the target
// through pAim, by the tuning's distance (fZoomToAimBack, or fZoomToAimPuttBack on a putt) scaled
// for the lens, closer in when the ball is near the target (fZoomToAimNearRange). When pCam is out
// of bounds it is pulled in to the boundary, or mirrored through the ball (returns 1). pCam never
// ends up past pAim.
static u8 GolfCamera_ZoomCamGetStartAndEndVecs(CameraController_t* pView, int nPlayer, f32* pSub, f32* pAim,
                                               f32* pCam) {
    f32 vTarget[4];
    f32 vDir[4];
    f32 vOff[4];
    f32 vBack[4];
    f32 v[4];
    f32 vHit[4];
    f32* pBall;
    u8 bMoved;
    f32 fDist;
    f32 fBack;
    f32 fNear;
    TNetwork* pNet;
    bMoved = 0;
    Ter_GetTGD();
    LLMath_CopyVec(gPlayers[nPlayer].bouncePos, vTarget);
    pBall = gPlayers[nPlayer].Pos;
    LLMath_Subtract3(vTarget, pBall, vDir);
    vDir[1] = 0.0f;
    fDist = Math_Sqrt(LLMath_LengthSquared3(vDir));
    if (vDir[0] != 0.0f || vDir[1] != 0.0f || vDir[2] != 0.0f) {
        LLMath_Normalize3(vDir, vDir);
    }
    Vec3_Scale(pView->customShot.fDist, vDir, vOff);
    LLMath_Add3(pBall, vOff, pAim);
    pAim[0] += pView->customShot.fSideOffset * -LLMath_DotProduct3(vDir, gGolfCamAxisZ);
    pAim[2] += pView->customShot.fSideOffset * LLMath_DotProduct3(vDir, gGolfCamAxisX);
    pAim[1] = pView->customShot.vLook[1];
    LLMath_Subtract3(vTarget, pAim, vBack);
    vBack[1] = 0.0f;
    if (vBack[0] != 0.0f || vBack[1] != 0.0f || vBack[2] != 0.0f) {
        LLMath_Normalize3(vBack, vBack);
    }
    if (gPlayers[nPlayer].type != SHOT_TYPE_PUTT_e) {
        fBack = gpCamTuning->fZoomToAimBack;
    } else {
        fBack = gpCamTuning->fZoomToAimPuttBack;
    }
    fBack *= 1.0f / Camera_GetLensFovScale(
                        RC_spGetRenderCtxCamera(
                                ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])));
    if (fBack + gpCamTuning->fZoomToAimNearRange > fDist && gPlayers[nPlayer].type != SHOT_TYPE_PUTT_e) {
        if (fBack > fDist) {
            fBack = gpCamTuning->fZoomToAimNearShare * fDist;
        } else {
            fNear = gpCamTuning->fZoomToAimNearShare * fDist;
            fBack = ((fDist - fBack) / gpCamTuning->fZoomToAimNearRange) * (fBack - fNear) + fNear;
        }
    }
    pCam[0] = vTarget[0] - vBack[0] * fBack;
    pCam[2] = vTarget[2] - vBack[2] * fBack;
    pCam[1] = 0.0f;
    if (!PlaceBall_CheckInBounds(pCam)) {
        pNet = PlaceBall_GetPlaceBallNetwork();
        if (pNet != NULL) {
            if (Network_LineNetworkIntersection(pCam, pAim, pNet, pNet->nNumNodes, vHit)) {
                bMoved = 1;
                pCam[0] = vHit[0];
                pCam[2] = vHit[2];
            } else if (Ter_CollisionWithOOBNetwork(pCam, pAim, vHit)) {
                bMoved = 1;
                pCam[0] = vHit[0];
                pCam[2] = vHit[2];
            } else {
                bMoved = 1;
                pCam[0] = gPlayers[nPlayer].Pos[0] + (gPlayers[nPlayer].Pos[0] - pAim[0]);
                pCam[2] = gPlayers[nPlayer].Pos[2] + (gPlayers[nPlayer].Pos[2] - pAim[2]);
            }
        } else if (Ter_CollisionWithOOBNetwork(pCam, pAim, vHit)) {
            bMoved = 1;
            pCam[0] = vHit[0];
            pCam[2] = vHit[2];
        } else {
            bMoved = 1;
            pCam[0] = gPlayers[nPlayer].Pos[0] + (gPlayers[nPlayer].Pos[0] - pAim[0]);
            pCam[2] = gPlayers[nPlayer].Pos[2] + (gPlayers[nPlayer].Pos[2] - pAim[2]);
        }
    }
    LLMath_Subtract3(pCam, pSub, vBack);
    vBack[1] = 0.0f;
    LLMath_Subtract3(vTarget, pAim, vDir);
    LLMath_Subtract3(pCam, pAim, v);
    v[1] = 0.0f;
    vDir[1] = 0.0f;
    if (LLMath_DotProduct3(vDir, v) < 0.0f) {
        pCam[0] = pAim[0];
        pCam[2] = pAim[2];
        LLMath_Subtract3(pCam, pSub, vBack);
        vBack[1] = 0.0f;
    }
    return bMoved;
}

// Is the special swing camera (CameraController_t.nSpecialSwingType) one of the matrix camera's kinds?
// The ball-flight camera then starts the matrix camera at impact.
static u8 GolfCamera_ChooseImpactMatrixCam(CameraController_t* pView, int nPlayer) {
    CameraController_GetCameraOrigin(pView);
    if (pView->nSpecialSwingType == SPECIALSWING_MATRIX) {
        return 1;
    }
    if (pView->nSpecialSwingType == SPECIALSWING_MATRIX_REVERSE) {
        return 1;
    }
    return pView->nSpecialSwingType == SPECIALSWING_MATRIX_LONG;
}

// Is the special swing camera (CameraController_t.nSpecialSwingType) one of the swing-replay kinds? After
// the hit, these (like the 3-screen, heartbeat and shutter kinds) send the golfer to the slow-motion swing
// replay (GS_REPLAY_SWING).
u8 GolfCamera_Choose3ShotCam(CameraController_t* pView, int nPlayer) {
    CameraController_GetCameraOrigin(pView);
    if (pView->nSpecialSwingType == SPECIALSWING_3_SWINGS) {
        return 1;
    }
    if (pView->nSpecialSwingType == SPECIALSWING_2_SWINGS) {
        return 1;
    }
    if (pView->nSpecialSwingType == SPECIALSWING_3_SWINGS_SLOW_LAST) {
        return 1;
    }
    if (pView->nSpecialSwingType == SPECIALSWING_SUPER_SWING) {
        return 1;
    }
    if (pView->nSpecialSwingType == SPECIALSWING_SLOW_BACKSWING) {
        return 1;
    }
    return pView->nSpecialSwingType == SPECIALSWING_SLOW_DOWNSWING;
}

// Is the special swing camera (CameraController_t.nSpecialSwingType) the comic camera (SPECIALSWING_3SCREEN
// or SPECIALSWING_9SCREEN)?
u8 GolfCamera_Choose3ScreenCam(CameraController_t* pView, int nPlayer) {
    if (pView->nSpecialSwingType == SPECIALSWING_3SCREEN) {
        return 1;
    }
    return pView->nSpecialSwingType == SPECIALSWING_9SCREEN;
}

// Is the special swing camera (CameraController_t.nSpecialSwingType) the heartbeat camera?
u8 GolfCamera_ChooseHeartBeatCam(CameraController_t* pView, int nPlayer) {
    return pView->nSpecialSwingType == SPECIALSWING_HEART_BEAT;
}

// Is the special swing camera (CameraController_t.nSpecialSwingType) the shutter camera?
u8 GolfCamera_ChooseShutterCam(CameraController_t* pView, int nPlayer) {
    return pView->nSpecialSwingType == SPECIALSWING_SHUTTER;
}

// Is the special swing camera (CameraController_t.nSpecialSwingType) the super zoom, from either side? The
// ball-flight camera then starts it at impact.
static u8 GolfCamera_ChooseSuperZoomCam(CameraController_t* pView, int nPlayer) {
    if (pView->nSpecialSwingType == SPECIALSWING_SUPER_ZOOM) {
        return 1;
    }
    return pView->nSpecialSwingType == SPECIALSWING_SUPER_ZOOM_REVERSE;
}

// How many shots of the slow-motion swing replay have run (script.nModeStep);
// STATEFUNC_ReplaySwingUpdate launches the ball once it reaches the replay's planned count.
int GolfCamera_NumCompletedReplayCams(CameraController_t* pView) {
    return pView->script.nModeStep;
}

// Is the player's target steep from the ball: the slope |dy / dx| (the height change over the x
// difference alone, not the flat distance) at least fUp when the target is higher, fDown when it is
// lower. 0 when the x difference is under 1e-6.
static u8 GolfCamera_SteepSlopeCamCheckSlope(CameraController_t* pView, int nPlayer, f32 fUp, f32 fDown) {
    f32 dx = gPlayers[nPlayer].targetPos[0] - gPlayers[nPlayer].ball.vPos[0];
    f32 dy = gPlayers[nPlayer].targetPos[1] - gPlayers[nPlayer].ball.vPos[1];
    f32 fSlope;
    if (fabs(dx) < 1e-6f) {
        return 0;
    }
    fSlope = fabs(dy / dx);
    if (dy > 0.0f) {
        if (fSlope < fUp) {
            return 0;
        }
    } else {
        if (fSlope < fDown) {
            return 0;
        }
    }
    return 1;
}

// Does the ground (Ter_CheckForGroundCollision) lie between the view's camera position (vOrigin) and the
// player's target?
static u8 GolfCamera_SteepSlopeCamCheckCollision(CameraController_t* pView, int nPlayer) {
    f32 vHit[4];
    f32 vNormal[4];
    const TGD_MaterialInfo* pSurface;
    TGD_ObjectInstanceInfo* pObj;
    return Ter_CheckForGroundCollision(gPlayers[nPlayer].ball.pCourse, pView->vOrigin,
                                       gPlayers[nPlayer].targetPos,
                                       vHit, vNormal, &pSurface, &pObj);
}

// Does the aim view need the steep-slope camera (CAMMODE_STEEP_SLOPE) instead of the elevator camera
// (STATEFUNC_ElevatorInit asks)? Never with the putter. With the tuning's bCheckSlope on: only when
// the target is steep from the ball (GolfCamera_SteepSlopeCamCheckSlope), and then yes. Otherwise
// yes when the tuning's bCheckTerrain finds the ground in the way
// (GolfCamera_SteepSlopeCamCheckCollision) or the target is off screen
// (CameraController_TargetIsOnScreen: not 0.1 in from the edges).
u8 GolfCamera_NeedSteepSlopeCam(CameraController_t* pView, int nPlayer) {
    u8 bMove;
    if (gPlayers[nPlayer].club == CLUB_PUTTER_e) {
        return 0;
    }
    bMove = 0;
    if (gpCamTuning->bCheckSlope) {
        bMove = GolfCamera_SteepSlopeCamCheckSlope(pView, nPlayer, gpCamTuning->fSlopeUp,
                                                   gpCamTuning->fSlopeDown);
        if (!bMove) {
            return 0;
        }
    }
    if (!bMove && gpCamTuning->bCheckTerrain) {
        bMove = GolfCamera_SteepSlopeCamCheckCollision(pView, nPlayer);
    }
    if (!bMove) {
        bMove = CameraController_TargetIsOnScreen(nPlayer) == 0;
    }
    return bMove;
}

// The steep-slope camera: from a base point by the ball, back away from the target (and down when
// looking up, up when looking down) until the ground no longer hides the target, up to
// nSteepSlopeMaxTries tries (at least 2; fewer when the target has not moved). The view moves
// there, looking at the target, no faster than the tuning allows, and not steeper than
// GolfCamera_ClampLookAngle allows.
static void GolfCamera_ComputeSteepSlopeCamVectors(CameraController_t* pView, int nPlayer) {
    f32 vTarget[4];
    f32 vOldCam[4];
    f32 vOldSub[4];
    f32 vPrevCam[4];
    f32 vPrevSub[4];
    f32 vCam[4];
    f32 vBase[4];
    f32 vDelta[4];
    f32 vDir[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 vHit[4];
    f32 vNormal[4];
    const TGD_MaterialInfo* pSurface;
    TGD_ObjectInstanceInfo* pObj;
    int nMax;
    int nTries;
    u8 bUp;
    Ball* pBall;
    int i;
    u8 bDone;
    u8 bClear;
    f32* pTarget;
    u8 bHit;
    f32 fBack;
    pTarget = gPlayers[nPlayer].targetPos;
    LLMath_CopyVec(pTarget, vTarget);
    pBall = &gPlayers[nPlayer].ball;
    if (gSteepSlopeCamLastTries == -1) {
        LLMath_CopyVec3(pTarget, gSteepSlopeCamLastTarget);
        nMax = gpCamTuning->nSteepSlopeMaxTries;
    } else if (LLMath_SquareDistanceBetween3(gSteepSlopeCamLastTarget, pTarget) > 0.1f) {
        LLMath_CopyVec3(pTarget, gSteepSlopeCamLastTarget);
        nMax = (gSteepSlopeCamLastTries + 1 <= gpCamTuning->nSteepSlopeMaxTries) ? gSteepSlopeCamLastTries + 1
                                                                   : gpCamTuning->nSteepSlopeMaxTries;
    } else {
        nMax = gSteepSlopeCamLastTries;
    }
    nTries = (nMax > 2) ? nMax : 2;
    vBase[0] = gpCamTuning->fSteepSlopeOffsetX + gPlayers[nPlayer].ball.vPos[0];
    vBase[1] = gpCamTuning->fSteepSlopeHeight + gPlayers[nPlayer].ball.vPos[1];
    vBase[2] = gPlayers[nPlayer].ball.vPos[2];
    vBase[3] = 0.0f;
    LLMath_Subtract3(vTarget, vBase, vDelta);
    if (vDelta[0] != 0.0f || vDelta[1] != 0.0f || vDelta[2] != 0.0f) {
        LLMath_Normalize3(vDelta, vDir);
    } else {
        vDir[0] = 0.0f;
        vDir[1] = 0.0f;
        vDir[2] = 0.0f;
    }
    if (vDelta[1] > 0.0f) {
        bUp = 1;
    } else {
        bUp = 0;
    }
    fBack = gpCamTuning->fSteepSlopeBack;
    LLMath_AddScale3(vBase, vDir, -fBack, vCam);
    LLMath_CopyVec3(pView->vOrigin, vOldCam);
    LLMath_CopyVec3(pView->vLookPoint, vOldSub);
    i = 0;
    bDone = 0;
    bClear = 0;
    while (!bDone && i < nTries) {
        vCam[1] = (pBall->vPos[1] + 0.1f <= vCam[1]) ? vCam[1] : pBall->vPos[1] + 0.1f;
        LLMath_CopyVec3(pView->vOrigin, vPrevCam);
        LLMath_CopyVec3(pView->vLookPoint, vPrevSub);
        LLMath_CopyVec3(vCam, pView->vOrigin);
        LLMath_CopyVec3(vTarget, pView->vLookPoint);
        RC_UpdateCurrentScreenMatrices();
        RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
        bHit = Ter_CheckForGroundCollision(pBall->pCourse, vCam, vTarget, vHit, vNormal, &pSurface, &pObj);
        CameraController_BallIsOnScreen(nPlayer);
        if (bHit || bClear) {
            fBack += gpCamTuning->fSteepSlopeBackStep;
            LLMath_AddScale3(vBase, vDir, -fBack, vCam);
            if (bUp) {
                vCam[1] -= gpCamTuning->fSteepSlopeHeightStep;
            } else {
                vCam[1] += gpCamTuning->fSteepSlopeHeightStep;
            }
        } else {
            bClear = 1;
        }
        if (bClear && i >= gSteepSlopeCamLastTries - 2) {
            bDone = 1;
        }
        i++;
    }
    gSteepSlopeCamLastTries = i;
    GolfCamera_LimitPositionChange(vOldCam, pView->vOrigin, pView->vOrigin,
                                   gpCamTuning->fSteepSlopeMaxCamMove);
    GolfCamera_LimitPositionChange(vOldSub, pView->vLookPoint, pView->vLookPoint,
                                   gpCamTuning->fSteepSlopeMaxAimMove);
    GolfCamera_ClampLookAngle(pView->vOrigin, pView->vLookPoint, pView->vLookPoint);
}

// The point pTo as seen from pFrom, but with the direction turned back towards the horizontal when
// it is steeper than the tuning's fMaxPitchUp (going up) or fMaxPitchDown (going down); into pOut.
// Nothing is written when the direction is within the limits.
static void GolfCamera_ClampLookAngle(f32* pFrom, f32* pTo, f32* pOut) {
    f32 vQuat[4];
    f32 vAxis[4];
    f32 vFlat[4];
    f32 vFlatDir[4];
    f32 v[4];
    f32 vDir[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 vOut[4];
    f32 fOver;
    f32 fMaxUp = PI * gpCamTuning->fMaxPitchUp / 180.0f;
    f32 fMaxDown = PI * gpCamTuning->fMaxPitchDown / 180.0f;
    f32 fAngle;
    u8 bClamp;
    LLMath_Subtract3(pTo, pFrom, v);
    vFlat[0] = v[0];
    vFlat[1] = 0.0f;
    vFlat[2] = v[2];
    vFlat[3] = 0.0f;
    if (v[0] != 0.0f || v[1] != 0.0f || v[2] != 0.0f) {
        LLMath_Normalize3(v, vDir);
    } else {
        vDir[0] = 0.0f;
        vDir[1] = 0.0f;
        vDir[2] = 0.0f;
    }
    if (vFlat[0] != 0.0f || vFlat[1] != 0.0f || vFlat[2] != 0.0f) {
        LLMath_Normalize3(vFlat, vFlatDir);
    } else {
        vFlatDir[0] = 0.0f;
        vFlatDir[1] = 0.0f;
        vFlatDir[2] = 0.0f;
    }
    fAngle = acosf((LLMath_DotProduct3(vDir, vFlatDir) < -1.0f) ? -1.0f
                   : ((LLMath_DotProduct3(vDir, vFlatDir) > 1.0f) ? 1.0f
                      : LLMath_DotProduct3(vDir, vFlatDir)));
    bClamp = 0;
    if (v[1] > 0.0f && fAngle > fMaxUp) {
        fOver = fAngle - fMaxUp;
        bClamp = 1;
    } else if (v[1] < 0.0f && fAngle > fMaxDown) {
        bClamp = 1;
        fOver = fAngle - fMaxDown;
    }
    if (bClamp) {
        vec4flt_CrossProduct(vDir, vFlatDir, vAxis);
        if (vAxis[0] != 0.0f || vAxis[1] != 0.0f || vAxis[2] != 0.0f) {
            LLMath_Normalize3(vAxis, vAxis);
        }
        LLMath_Scale(fOver, vAxis, vAxis);
        Quat_BuildFromVector(vAxis, vQuat);
        v[3] = 0.0f;
        Quat_RotateVector(vQuat, v, vOut);
        LLMath_Add3(pFrom, vOut, pOut);
    }
}

// Move pOut from pFrom towards pTo by at most fMax; nonzero if it had to stop short.
static int GolfCamera_LimitPositionChange(f32* pFrom, f32* pTo, f32* pOut, f32 fMax) {
    int bClamped = 0;
    f32 v[4];
    f32 vStep[4];
    f32 fDist;
    LLMath_Subtract3(pTo, pFrom, v);
    fDist = Math_Sqrt(LLMath_LengthSquared3(v));
    if (fDist > fMax && fDist > 1e-6f) {
        Vec3_Scale(fMax / fDist, v, vStep);
        LLMath_Add3(pFrom, vStep, pOut);
        bClamped = 1;
    } else {
        vec4flt_Copy3(pTo, pOut);
    }
    return bClamped;
}

// A shot of the first state from CAMSTATE_ALT_SWING_1 - 1 + nFirst to CAMSTATE_ALT_SWING_5 that has one
// (none in modes 6, 7 and 8).
static CameraChainLink* GolfCamera_GetAlternateSwingCamera(int nFirst, int nPlayer) {
    int i;
    CameraChainLink* pShot;
    if (GM_GetModeType() != GM_SpeedGolfMatch_mode && GM_GetModeType() != GM_SpeedGolfPoints_mode
        && GM_GetModeType() != GM_SpeedGolf_mode) {
        for (i = nFirst; i <= 5; i++) {
            pShot = DynamicCam_ChooseScript(nPlayer, i + (CAMSTATE_ALT_SWING_1 - 1), NULL);
            if (pShot != NULL) {
                return pShot;
            }
        }
    }
    return NULL;
}

// The alternate-swing button (GM_CheckForShotChanges): when no blend to a next shot is under way, or
// it waits for the flight or the downswing, step nAlternateSwing through 1..5 and cut to that alternate
// swing camera (GolfCamera_GetAlternateSwingCamera); at 3, or with none, go back to the saved shot
// pSwingShot.
void GolfCamera_vSwitchToNextAlternateSwingCamera(CameraController_t* pView, int nPlayer) {
    f32* pCam;
    f32* pSub;
    CameraChainLink* pShot;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    // fake match: the constant first in one compare keeps two of the tests from becoming a range test
    if (pView->script.pNextShot == NULL
        || CAMINTERP_LERP_IN_FLIGHT == pView->script.nInterpType
        || pView->script.nInterpType == CAMINTERP_LERP_ON_DOWNSWING
        || pView->script.nInterpType == CAMINTERP_ARC_IN_FLIGHT
        || pView->script.nInterpType == CAMINTERP_ARC_ON_DOWNSWING) {
        pView->nAlternateSwing++;
        if (pView->nAlternateSwing > 5) {
            pView->nAlternateSwing = 1;
        }
        pShot = GolfCamera_GetAlternateSwingCamera(pView->nAlternateSwing, nPlayer);
        if (pShot != NULL && pView->nAlternateSwing != 3) {
            CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, pShot->nInterpType,
                                           pShot->fInterpTime, 1000.0f, CAMEVENT_NONE, 0.0f);
        } else if (pView->pSwingShot != NULL && pView->pSwingShot != pView->script.pShot) {
            if (pView->script.pShot != NULL) {
                CameraScript_InterpToNewScript(&pView->script, pView->pSwingShot, nPlayer, pCam, pSub,
                                               pView->script.pShot->nInterpType,
                                               pView->script.pShot->fInterpTime, 1000.0f, CAMEVENT_NONE,
                                               0.0f);
            } else {
                CameraScript_InterpToNewScript(&pView->script, pView->pSwingShot, nPlayer, pCam, pSub,
                                               CAMINTERP_CUT,
                                               0.0f, 1000.0f, CAMEVENT_NONE, 0.0f);
            }
        }
    }
}

// The matrix camera: two hand-made "MATRIX CAM" shots in the shared state, both looking at pTo, one from
// pFrom and one from the far side of pTo at pFrom's height (a CAMSTATE_MATRIX_SWING shot instead, if there
// is one). The lens zooms to the view's field of view less the letterbox's change.
// SPECIALSWING_MATRIX_REVERSE starts on the far side; SPECIALSWING_MATRIX_LONG holds the first shot twice
// as long, with blend mode 7.
static void GolfCamera_CreateMatrixCamera(CameraController_t* pView, f32* pFrom, f32* pTo, int nPlayer) {
    f32 v[4];
    f32 vFrom[4];
    char szName[] = "MATRIX CAM";
    f32 fChange;
    CameraChainLink* pShot;
    int nOrder;
    LLMath_CopyVec(pFrom, vFrom);
    LLMath_Subtract3(pTo, vFrom, v);
    v[1] = 0.0f;
    LLMath_Add3(pTo, v, v);
    v[1] = vFrom[1];
    Mem_set(&gpGolfCamManager->customShotA, 0, sizeof(CameraChainLink) * 2);
    strcpy(gpGolfCamManager->customShotA.szName, szName);
    vec4flt_Copy3(vFrom, gpGolfCamManager->customShotA.vPos);
    vec4flt_Copy3(pTo, gpGolfCamManager->customShotA.vLook);
    gpGolfCamManager->customShotA.pNext = NULL;
    gpGolfCamManager->customShotA.fDist = 0.0f;
    gpGolfCamManager->customShotA.fSideOffset = 0.0f;
    gpGolfCamManager->customShotA.fLookSideOffset = 0.0f;
    gpGolfCamManager->customShotA.fLookUpOffset = 0.0f;
    gpGolfCamManager->customShotA.fMinHeight = 0.2f;
    gpGolfCamManager->customShotA.fMaxHeight = 20.0f;
    fChange = GameEffects_FieldOfViewChange();
    gpGolfCamManager->customShotA.fFovStart =
        CA_fGetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetIndexedViewController(
                                gPlayers[nPlayer].viewControllerID[0])->pRenderContext))
                        - fChange;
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
    gpGolfCamManager->customShotA.pPrev = pView->script.pShot;
    gpGolfCamManager->customShotA.fBlur = 0.0f;
    pShot = DynamicCam_ChooseScript(nPlayer, CAMSTATE_MATRIX_SWING, NULL);
    if (pShot != NULL) {
        Mem_cpy(&gpGolfCamManager->customShotB, pShot, sizeof(CameraChainLink));
        gpGolfCamManager->customShotB.pNext = NULL;
        gpGolfCamManager->customShotB.pPrev = pView->script.pShot;
        gpGolfCamManager->customShotB.nStateType = CAMSTATE_SWING;
        gpGolfCamManager->customShotB.fBlur = 0.0f;
        gpGolfCamManager->customShotB.fLength = 1.0f;
    } else {
        strcpy(gpGolfCamManager->customShotB.szName, szName);
        vec4flt_Copy3(v, gpGolfCamManager->customShotB.vPos);
        vec4flt_Copy3(pTo, gpGolfCamManager->customShotB.vLook);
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
        gpGolfCamManager->customShotB.pPrev = pView->script.pShot;
        gpGolfCamManager->customShotB.fBlur = 0.0f;
    }
    switch (pView->nSpecialSwingType) {
    case SPECIALSWING_MATRIX:
        nOrder = 0;
        break;
    case SPECIALSWING_MATRIX_REVERSE:
        nOrder = 1;
        break;
    case SPECIALSWING_MATRIX_LONG:
    default:
        nOrder = 2;
        break;
    }
    if (nOrder == 0) {
        pView->script.pShot = &gpGolfCamManager->customShotA;
        pView->script.pNextShot = &gpGolfCamManager->customShotB;
        pView->script.fInterpTime = gpCamTuning->fMatrixBlendTime;
        pView->script.nInterpType = CAMINTERP_ARC;
        if (CameraScript_FlipCameraForLefty(nPlayer, NULL)) {
            pView->script.nArcDir = CAMERA_ARC_ANGLE_UP;
        } else {
            pView->script.nArcDir = CAMERA_ARC_ANGLE_DOWN;
        }
    } else if (nOrder == 1) {
        pView->script.pShot = &gpGolfCamManager->customShotB;
        pView->script.pNextShot = &gpGolfCamManager->customShotA;
        pView->script.fInterpTime = gpCamTuning->fMatrixBlendTime;
        pView->script.nInterpType = CAMINTERP_ARC;
        if (CameraScript_FlipCameraForLefty(nPlayer, NULL)) {
            pView->script.nArcDir = CAMERA_ARC_ANGLE_DOWN;
        } else {
            pView->script.nArcDir = CAMERA_ARC_ANGLE_DOWN;
        }
    } else {
        pView->script.pShot = &gpGolfCamManager->customShotA;
        pView->script.pNextShot = &gpGolfCamManager->customShotB;
        pView->script.nInterpType = CAMINTERP_CIRCLE;
        pView->script.fInterpTime = 2.0f * gpCamTuning->fMatrixBlendTime;
        if (CameraScript_FlipCameraForLefty(nPlayer, NULL)) {
            pView->script.nArcDir = CAMERA_ARC_ANGLE_UP;
        } else {
            pView->script.nArcDir = CAMERA_ARC_ANGLE_DOWN;
        }
    }
    pView->script.fCamTime = 0.00001f;
    if (pView->pSequence != NULL) {
        pView->script.pNextShot->fLength = pView->pSequence->fLength;
    } else {
        pView->script.pNextShot->fLength = 0.5f;
    }
    pView->script.pNextShot->fLength = 1.0f;    // replaces the length set just above
}

// The matrix camera's tick (the ball-flight camera runs it while GolfCamera_IsMatrixCamActive): the
// motion blur PostFx_SetBlur (the tuning's fMatrixBlur); with no next shot, clear bMatrixCam (a
// freeze-time flag: GolfCamera_IsFreezeTimeActive tests it), release the golfer's animation
// (SKATime_UnPause) and queue the shot from before (the current shot's pPrev) as a hand-made shot
// (script.fInterpTime the tuning's fReturnBlendTime). Returns the time to run the script by: with
// the tuning's fMatrixStepTime set, that once every that many seconds and 0 in between, else one frame
// (FRAME_TIME); 0 while paused.
static f32 GolfCamera_UpdateMatrixCamera(CameraController_t* pView, f32* pCam, f32* pSub, int nPlayer) {
    f32 fTime = 0.0f;
    CameraChainLink* pShot;
    if (gSession.nPaused == 0) {
        PostFx_SetBlur(1, ViewController_GetCurrentViewControllerID(), 0.0f, gpCamTuning->fMatrixBlur);
    }
    if (pView->script.pNextShot == NULL) {
        gpGolfCamManager->bMatrixCam = 0;
        SKATime_UnPause(&gPlayers[nPlayer].pCharacterAnim->anim);
        EVENT_Trigger(nPlayer, kEventID_EndMatrixCam, NULL, -1);
        EVENT_Trigger(nPlayer, kEventID_SpecialSwingEnded, NULL, 1);
        pShot = pView->script.pShot->pPrev;
        if (pShot != NULL) {
            Mem_cpy(&pView->customShot, pShot, sizeof(CameraChainLink));
            pView->customShot.pPrev = pShot;
            pView->script.pNextShot = &pView->customShot;
            pView->script.fCamTime = 0.0f;
            pView->script.fInterpTime = gpCamTuning->fReturnBlendTime;
            pView->script.nInterpType = CAMINTERP_CUT;
            if (pView->pSequence != NULL) {
                pView->script.pNextShot->fLength = pView->pSequence->fLength - gpCamTuning->fReturnBlendTime;
            } else {
                pView->script.pNextShot->fLength = gpCamTuning->fReturnBlendTime;
            }
            pView->script.pNextShot->pPrev = pShot;
        }
    }
    if (gSession.nPaused == 0) {
        if (gpCamTuning->fMatrixStepTime) {
            if (pView->script.fModeProgress > gpCamTuning->fMatrixStepTime) {
                fTime = gpCamTuning->fMatrixStepTime;
                pView->script.fModeProgress = 0.0f;
            } else {
                fTime = 0.0f;
                pView->script.fModeProgress += FRAME_TIME;
            }
        } else {
            fTime = FRAME_TIME;
        }
    }
    return fTime;
}

// The super zoom: two hand-made "SUPER ZOOM" shots in the shared state, both looking at pTo; from
// pFrom for SPECIALSWING_SUPER_ZOOM, else from the far side of pTo at pFrom's height. The first, with
// the tuning's fSuperZoomStartFov lens, blends into the second over the tuning's fSuperZoomBlendTime
// seconds; the second has the view's field of view less the letterbox's change (stored in the tuning's
// fSuperZoomEndFov). Both keep the current shot (pPrev) to go back to; the screen effect
// PostFx_SetBlur starts with the tuning's fSuperZoomShake and fSuperZoomBlur.
static void GolfCamera_CreateSuperZoomCamera(CameraController_t* pView, f32* pFrom, f32* pTo, int nPlayer) {
    f32 v[4];
    f32 vFrom[4];
    char szName[] = "SUPER ZOOM";
    f32 fChange;
    sCameraTuningVars* pTune;
    LLMath_CopyVec(pFrom, vFrom);
    LLMath_Subtract3(pTo, vFrom, v);
    v[1] = 0.0f;
    LLMath_Add3(pTo, v, v);
    v[1] = vFrom[1];
    strcpy(gpGolfCamManager->customShotA.szName, szName);
    if (pView->nSpecialSwingType == SPECIALSWING_SUPER_ZOOM) {
        vec4flt_Copy3(pFrom, gpGolfCamManager->customShotA.vPos);
    } else {
        vec4flt_Copy3(v, gpGolfCamManager->customShotA.vPos);
    }
    vec4flt_Copy3(pTo, gpGolfCamManager->customShotA.vLook);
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
    gpGolfCamManager->customShotA.pPrev = pView->script.pShot;
    strcpy(gpGolfCamManager->customShotB.szName, szName);
    vec4flt_Copy3(gpGolfCamManager->customShotA.vPos, gpGolfCamManager->customShotB.vPos);
    vec4flt_Copy3(pTo, gpGolfCamManager->customShotB.vLook);
    gpGolfCamManager->customShotB.pNext = NULL;
    gpGolfCamManager->customShotB.fDist = 0.0f;
    gpGolfCamManager->customShotB.fSideOffset = 0.0f;
    gpGolfCamManager->customShotB.fLookSideOffset = 0.0f;
    gpGolfCamManager->customShotB.fLookUpOffset = 0.0f;
    gpGolfCamManager->customShotB.fMinHeight = 0.2f;
    gpGolfCamManager->customShotB.fMaxHeight = 20.0f;
    fChange = GameEffects_FieldOfViewChange();
    gpCamTuning->fSuperZoomEndFov
            = CA_fGetCameraFieldOfView(
                    RC_spGetRenderCtxCamera(
                            ViewController_GetIndexedViewController(
                                    gPlayers[nPlayer].viewControllerID[0])->pRenderContext))
            - fChange;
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
    gpGolfCamManager->customShotB.pPrev = pView->script.pShot;
    pTune = gpCamTuning;
    PostFx_SetBlur(1, ViewController_GetCurrentViewControllerID(), pTune->fSuperZoomShake,
                pTune->fSuperZoomBlur);
    pView->script.pShot = &gpGolfCamManager->customShotA;
    pView->script.pNextShot = &gpGolfCamManager->customShotB;
    pView->script.fInterpTime = gpCamTuning->fSuperZoomBlendTime;
    pView->script.nInterpType = CAMINTERP_LERP_FIXED_TARGET;
    pView->script.fCamTime = 0.0f;
    if (pView->pSequence != NULL) {
        pView->script.pNextShot->fLength = pView->pSequence->fLength;
    } else {
        pView->script.pNextShot->fLength = 0.5f;
    }
    pView->script.pNextShot->nStateType = CAMSTATE_BALL_FLIGHT;
    pView->script.pNextShot->fLength = 1.0f;    // replaces the length set just above
}

// The super zoom's tick (the ball-flight camera runs it while GolfCamera_IsSuperZoomCamActive):
// with no next shot and 0.05 s gone, clear bSuperZoomCam (a freeze-time flag:
// GolfCamera_IsFreezeTimeActive tests it), release the golfer's animation (SKATime_UnPause) and
// queue the shot from before (the current shot's pPrev) as a hand-made shot; while a next shot is
// pending, ease the two super-zoom shots' lens (fFovStart/fFovEnd) from the tuning's
// fSuperZoomStartFov to fSuperZoomEndFov. Returns one frame (FRAME_TIME), 0 paused.
static f32 GolfCamera_UpdateSuperZoomCamera(CameraController_t* pView, f32* pCam, f32* pSub, int nPlayer) {
    f32 fTime = 0.0f;
    CameraChainLink* pShot;
    sCameraTuningVars* pTune;
    f32 t;
    f32 f;
    if (gSession.nPaused == 0) {
        pTune = gpCamTuning;
        PostFx_SetBlur(1, ViewController_GetCurrentViewControllerID(), pTune->fSuperZoomShake,
                    pTune->fSuperZoomBlur);
    }
    if (pView->script.pNextShot == NULL && pView->script.fCamTime > 0.05f) {
        gpGolfCamManager->bSuperZoomCam = 0;
        SKATime_UnPause(&gPlayers[nPlayer].pCharacterAnim->anim);
        EVENT_Trigger(nPlayer, kEventID_EndSuperZoomCam, NULL, -1);
        EVENT_Trigger(nPlayer, kEventID_SpecialSwingEnded, NULL, 1);
        if (pView->script.pShot != NULL) {
            gpGolfCamManager->customShotA.fFovStart = gpCamTuning->fSuperZoomEndFov;
            gpGolfCamManager->customShotA.fFovEnd = gpCamTuning->fSuperZoomEndFov;
            gpGolfCamManager->customShotB.fFovStart = gpCamTuning->fSuperZoomEndFov;
            gpGolfCamManager->customShotB.fFovEnd = gpCamTuning->fSuperZoomEndFov;
        }
        pShot = pView->script.pShot->pPrev;
        if (pShot != NULL) {
            Mem_cpy(&pView->customShot, pShot, sizeof(CameraChainLink));
            pView->customShot.pPrev = pShot;
            pView->script.pNextShot = &pView->customShot;
            pView->script.fCamTime = 0.0f;
            pView->script.fInterpTime = gpCamTuning->fReturnBlendTime;
            pView->script.nInterpType = CAMINTERP_CUT;
            if (pView->pSequence != NULL) {
                pView->script.pNextShot->fLength = pView->pSequence->fLength - gpCamTuning->fReturnBlendTime;
            } else {
                pView->script.pNextShot->fLength = gpCamTuning->fReturnBlendTime;
            }
            pView->script.pNextShot->pPrev = pShot;
        }
    } else if (pView->script.pNextShot != NULL) {
        t = pView->script.fCamTime / pView->script.fInterpTime;
        t *= t;
        f = t * (gpCamTuning->fSuperZoomEndFov - gpCamTuning->fSuperZoomStartFov)
                + gpCamTuning->fSuperZoomStartFov;
        gpGolfCamManager->customShotA.fFovStart = f;
        gpGolfCamManager->customShotA.fFovEnd = f;
        gpGolfCamManager->customShotB.fFovStart = f;
        gpGolfCamManager->customShotB.fFovEnd = f;
    } else if (pView->script.pShot != NULL) {
        gpGolfCamManager->customShotA.fFovStart = gpCamTuning->fSuperZoomEndFov;
        gpGolfCamManager->customShotA.fFovEnd = gpCamTuning->fSuperZoomEndFov;
        gpGolfCamManager->customShotB.fFovStart = gpCamTuning->fSuperZoomEndFov;
        gpGolfCamManager->customShotB.fFovEnd = gpCamTuning->fSuperZoomEndFov;
    }
    if (gSession.nPaused == 0) {
        fTime = FRAME_TIME;
    }
    return fTime;
}

// Move the replay swing camera to its next angle (STATEFUNC_ReplaySwingUpdate, each time the
// replayed swing reaches the ball): count it in script.nModeStep, restart the camera clock and let
// GolfCamera_CreateReplayCamera choose the shot.
void GolfCamera_PickNextSwingReplayCam(CameraController_t* pView, int nPlayer) {
    void* pCam;
    void* pSub;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    pView->script.nModeStep++;
    pView->script.fCamTime = 0.0f;
    GolfCamera_CreateReplayCamera(pView, pCam, pSub, nPlayer);
}

// The replay swing camera's next shot, from its init (GolfCamera_InitReplaySwingCamera) and
// GolfCamera_PickNextSwingReplayCam: while script.nModeStep is under GolfCamera_HowManyReplaySwings,
// cut to another CAMSTATE_REPLAY_SWING shot (DynamicCam_ChooseScript, passing the current one) unless
// it would hide the golfer; after that, back to the shot it started from (kept in customShot.pPrev).
// SPECIALSWING_SLOW_BACKSWING and SPECIALSWING_SLOW_DOWNSWING cut to a CAMSTATE_MATRIX_SWING shot
// instead and turn the slow-motion swing camera on (bSlowMoSwingCam). The callers pass the view's
// position and aim, but it fetches them again.
static void GolfCamera_CreateReplayCamera(CameraController_t* pView, f32* pViewCam, f32* pViewSub,
                                          int nPlayer) {
    CameraChainLink* pShot;
    f32* pCam;
    f32* pSub;
    pCam = CameraController_GetCameraOrigin(pView);
    pSub = CameraController_GetCameraLookPoint(pView);
    if (pView->nSpecialSwingType == SPECIALSWING_SLOW_BACKSWING || pView->nSpecialSwingType
        == SPECIALSWING_SLOW_DOWNSWING) {
        pShot = DynamicCam_ChooseScript(nPlayer, CAMSTATE_MATRIX_SWING, NULL);
        if (pShot != NULL) {
            CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT, 0.0f,
                                           100.0f, CAMEVENT_NONE, 0.0f);
            pView->script.fInterpTime = 1.0f;
        }
        pView->script.fModeMeasure = 0.0f;
        gpGolfCamManager->bSlowMoSwingCam = 1;
    } else {
        if (pView->script.nModeStep == 0) {
            pView->customShot.pPrev = pView->script.pShot;
        }
        if (pView->script.nModeStep >= GolfCamera_HowManyReplaySwings(pView)) {
            pView->script.pShot = pView->customShot.pPrev;
            pView->script.pNextShot = NULL;
            pView->script.fCamTime = 0.0f;
        } else {
            pShot = DynamicCam_ChooseScript(nPlayer, CAMSTATE_REPLAY_SWING, pView->script.pShot);
            if (pShot != NULL
                && !CameraScript_WillGolferBeOccludedInThisView(nPlayer, pShot, &pView->script)) {
                CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT,
                                               0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
            }
        }
    }
}

// The replay swing camera's clock follows the swing (GolfCamera_ProcessReplaySwingCamera): fCamTime
// is the share 0..1 from the swing's start (SKATAG_SWING_START) to its top (SKATAG_SWING_TOP),
// with script.fModeMeasure 0, then from the top to SKATAG_BALL_HIT, with fModeMeasure 1.
static void GolfCamera_UpdateSwingSlowMoCamera(CameraController_t* pView, f32* pCam, f32* pSub, int nPlayer) {
    f32 fEnd;
    f32 fStart;
    f32 fTop;
    f32 fTime;
    f32 t;
    fEnd = Character_GetTagTime(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_HIT);
    fStart = Character_GetTagTime(gPlayers[nPlayer].pCharacterAnim, SKATAG_SWING_START);
    fTop = Character_GetTagTime(gPlayers[nPlayer].pCharacterAnim, SKATAG_SWING_TOP);
    fTime = gPlayers[nPlayer].pCharacterAnim->anim.fTime;
    if (fTime < fTop) {
        t = (fTime - fStart) / (fTop - fStart);
        pView->script.fCamTime = (t < 0.0f) ? 0.0f : ((t > 1.0f) ? 1.0f : t);
        pView->script.fModeMeasure = 0.0f;
    } else {
        pView->script.fModeMeasure = 1.0f;
        t = (fTime - fTop) / (fEnd - fTop);
        pView->script.fCamTime = (t < 0.0f) ? 0.0f : ((t > 1.0f) ? 1.0f : t);
    }
}

// On the replay swing's last angle (STATEFUNC_ReplaySwingUpdate): is this the super swing
// (SPECIALSWING_SUPER_SWING)? Then script.nModeState is set and it answers 1, and the swing is replayed
// with blend 0x12.
u8 GolfCamera_ChooseSuperSwing(CameraController_t* pView, int nPlayer) {
    u8 bOn = 0;
    if (pView->nSpecialSwingType == SPECIALSWING_SUPER_SWING) {
        bOn = 1;
    }
    if (bOn) {
        pView->script.nModeState = 1;
    }
    return bOn;
}

// The knee (green-reading) camera zooming in while INPUT_KNEE_CAM_ZOOM is held
// (STATEFUNC_KneeCamUpdate):
// customShot.fDist steps up by 0.1 a frame, but stays at most 3 short of the flat distance from the
// ball (Pos) to the aim point (originalTargetPos), and not below 0.
void GolfCamera_ZoomGreenCamera(CameraController_t* pView, int nPlayer) {
    f32 v[4];
    LLMath_Subtract3(gPlayers[nPlayer].originalTargetPos, gPlayers[nPlayer].Pos, v);
    v[1] = 0.0f;
    if (pView->customShot.fDist + 0.1f < (f32)Math_Sqrt(LLMath_LengthSquared3(v)) - 3.0f) {
        pView->customShot.fDist += 0.1f;
    } else if (pView->customShot.fDist > (f32)Math_Sqrt(LLMath_LengthSquared3(v)) - 3.0f) {
        pView->customShot.fDist = (f32)Math_Sqrt(LLMath_LengthSquared3(v)) - 3.0f;
        if (pView->customShot.fDist < 0.0f) {
            pView->customShot.fDist = 0.0f;
        }
    }
}

// The knee camera zooming back out while INPUT_KNEE_CAM_ZOOM is up (STATEFUNC_KneeCamUpdate):
// customShot.fDist steps down by 0.1 a frame, not below 0.
void GolfCamera_UnZoomGreenCamera(CameraController_t* pView, int nPlayer) {
    pView->customShot.fDist -= 0.1f;
    if (pView->customShot.fDist < 0.0f) {
        pView->customShot.fDist = 0.0f;
    }
}

// The reaction camera once the ball stops (GolfCamera_InitPostShotCamera,
// GolfCamera_InitInHoleCamera): the paired sequence or camera
// (DynamicCam_ChoosePairedSequenceOrCamera), else a sequence for the ball's lie, the surface class
// and the shot's flat distance (DynamicCam_ChooseSequence); from the sequence its CAMEVENT_ANY shot, else
// the one for the event asked for (script.nRequestedEvent), else for CAMEVENT_POST_SHOT, and the
// sequence becomes the view's pSequence. The camera cuts to the shot with the blend the sequence gives.
// a is not used.
static void GolfCamera_ChooseReactionCam(CameraController_t* pView, int nPlayer, int a) {
    f32* pCam = CameraController_GetCameraOrigin(pView);
    f32* pSub = CameraController_GetCameraLookPoint(pView);
    f32 v[4];
    CameraSequence_t* pSeq = NULL;
    CameraChainLink* pShot = NULL;
    int nA = CAMINTERP_CUT;
    f32 f1 = 0.0f;
    f32 f2 = 100.0f;
    int nB = CAMEVENT_NONE;
    f32 f3 = 0.0f;
    int nLie = gPlayers[nPlayer].ball.nLie;
    int nClass;
    f32 fDist;
    // the class of the surface under estimatedBall (the look-ahead ball, or the ball where it stopped)
    if (gPlayers[nPlayer].ball.nSurface >= 0) {
        nClass = gSurfaceTypes[gPlayers[nPlayer].estimatedBall.nSurface].lieID;
    } else {
        nClass = SURFCLASS_OTHER_e;
    }
    LLMath_Subtract3(gPlayers[nPlayer].estimatedBall.vPos, gPlayers[nPlayer].ball.vStart, v);
    v[1] = 0.0f;
    fDist = Math_Sqrt(LLMath_LengthSquared3(v));
    if (!DynamicCam_ChoosePairedSequenceOrCamera(nPlayer, 1, &pSeq, &pShot) && pShot == NULL) {
        pSeq = DynamicCam_ChooseSequence(nPlayer, nLie, nClass, CAMSTATE_REACTION, 1, fDist);
    }
    if (pSeq != NULL && pShot == NULL) {
        pShot = DynamicCam_ChooseScriptInSequence(pSeq, CAMEVENT_ANY, &nA, &f1, &f2, &nB, &f3, nPlayer);
        if (pShot != NULL) {
            pView->pSequence = pSeq;
        }
    }
    if (pShot == NULL && pSeq != NULL) {
        pView->pSequence = pSeq;
        pShot = DynamicCam_ChooseScriptInSequence(pView->pSequence, pView->script.nRequestedEvent, &nA, &f1,
                                                  &f2,
                                                  &nB, &f3, nPlayer);
        if (pShot == NULL && pView->script.nRequestedEvent != CAMEVENT_POST_SHOT) {
            pShot = DynamicCam_ChooseScriptInSequence(pView->pSequence, CAMEVENT_POST_SHOT, &nA, &f1, &f2,
                                                      &nB, &f3, nPlayer);
        }
    }
    if (pShot != NULL) {
        CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, nA, f1, f2, nB, f3);
        pView->script.bFairwayFix = 0;
    }
}

// Cut to the golfer once he is done animating: a post-shot static camera (not the current or the previous
// one), else the CAMEVENT_POST_SHOT shot of the sequence kept from before the post-shot cameras
// (pSavedSequence), else a CAMSTATE_POST_SHOT shot; with none, hold the current camera as a hand-made shot
// (customShot). No cut when the current shot has bShowGolfer clear. Either way script.nModeState and
// nModeStep become 1 (GolfCamera_IsPostShotCamFinalCutDone, GolfCamera_IsGolferDoneAnimating).
void GolfCamera_CutToGolferDoneAnimatingCam(CameraController_t* pView, int nPlayer) {
    int nA = CAMINTERP_CUT;
    f32 f1 = 0.0f;
    f32 f2 = 100.0f;
    int nB = CAMEVENT_NONE;
    f32 f3 = 0.0f;
    f32* pCam = CameraController_GetCameraOrigin(pView);
    f32* pSub = CameraController_GetCameraLookPoint(pView);
    CameraChainLink* pShot;
    if (pView->script.pShot != NULL && pView->script.pShot->bShowGolfer == 0) {
        pView->script.nModeState = 1;
        pView->script.nModeStep = 1;
        return;
    }
    pShot = StaticCam_ChooseScript(nPlayer, STATICCAM_EVENT_POST_SHOT, 1, pView->script.pShot);
    if (pShot == NULL || pShot == pView->script.pShot || pShot == pView->script.pLastShot) {
        pShot = DynamicCam_ChooseScriptInSequence(pView->pSavedSequence, CAMEVENT_POST_SHOT, &nA, &f1, &f2,
                                                  &nB, &f3, nPlayer);
    }
    if (pShot != NULL) {
        if (pView->script.pShot != NULL && pView->script.pShot->bShowGolfer == 0) {
            CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT, 1.0f,
                                           f2, nB, f3);
        } else {
            CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, nA, f1, f2, nB, f3);
        }
        pView->script.bFairwayFix = 0;
    } else {
        pShot = DynamicCam_ChooseScript(nPlayer, CAMSTATE_POST_SHOT, NULL);
        if (pShot != NULL) {
            if (pView->script.pShot != NULL && pView->script.pShot->bShowGolfer == 0) {
                CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT,
                                               1.0f, 50.0f, CAMEVENT_NONE, 0.0f);
            } else {
                CameraScript_InterpToNewScript(&pView->script, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT,
                                               0.0f, 50.0f, CAMEVENT_NONE, 0.0f);
            }
            pView->script.bFairwayFix = 0;
        } else if (pView->script.pShot != &pView->customShot) {
            pView->script.pLastShot = pView->script.pShot;
            pView->script.pShot = NULL;
            pView->script.fCamTime = 0.0f;
            pView->script.bFairwayFix = 0;
            CameraScript_RecordCurrentCam(&pView->customShot, pCam, pSub, nPlayer, &pView->script, 0);
            pView->script.pShot = &pView->customShot;
            pView->script.pShot->nStateType = CAMSTATE_POST_SHOT;
            pView->script.pNextShot = NULL;
            pView->script.fCamTime = 0.0f;
            pView->script.nTimeTrigger = CAMEVENT_NONE;
            pView->script.bFairwayFix = 1;
            pView->script.pShot->fShakeAmount = 0.0f;
            pView->script.pShot->fShakeSpeed = 0.0f;
        }
    }
    pView->script.nModeState = 1;
    pView->script.nModeStep = 1;
}

// The post-shot camera's final cut has been made (script.nModeState, set by
// GolfCamera_CutToGolferDoneAnimatingCam).
u8 GolfCamera_IsPostShotCamFinalCutDone(CameraController_t* pView) {
    return pView->script.nModeState > 0;
}

// Pick the special swing camera (CameraController_t.nSpecialSwingType) for the shot about to be hit
// (STATEFUNC_SwingUpdate). In the demo of Pebble Beach's 18th (SESSION_DEMO_STAGED): player 0
// gets SPECIALSWING_3_SWINGS and player 1 SPECIALSWING_SUPER_SWING on the tee, any other shot none.
// Otherwise none in split screen, in a replay, with gpGame->bAllowSpecialSwings clear, off the tee with
// a long club (over 8), from lies 6..8, for any shot but a full swing, or for a CPU player not on the
// default swing camera whose next kind is a matrix camera or the super swing. Else a shot powered at
// least the tuning's fSwingCamMinPower gets one: SPECIALSWING_SUPER_SWING above fSwingCamShortClubPower
// with a short club; else, by chance (fSwingCamHighChance, fSwingCamMidChance or fSwingCamLowChance
// percent above fSwingCamHighPower, fSwingCamMidPower or fSwingCamMinPower), the player's next kind in
// turn (nNextSpecialSwing). SPECIALSWING_SUPER_SWING falls back to SPECIALSWING_MATRIX off the tee or
// with a long club; a scripted GameBreaker (GameEffects_IsScriptedMomentOn) makes it
// SPECIALSWING_HEART_BEAT about half the time. A kind chosen stops the pad's rumble and starts the
// special-shot audio.
void GolfCamera_ChooseSpecialSwing(CameraController_t* pView, int nPlayer) {
    u8 bSwingCam = 0;
    int bShortClub;     // fake match: int, tested as (u8); a u8 local truncates it where it is set
    f32* pCam;
    f32 fPower;
    pCam = CameraController_GetCameraOrigin(pView);
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) {
        if (nPlayer == 0 && gPlayers[nPlayer].ball.nLie == 0) {
            pView->nSpecialSwingType = SPECIALSWING_3_SWINGS;
            SW_KillVibration(nPlayer);
            Gaud_InitSpecialShot(nPlayer);
            return;
        }
        if (nPlayer == 1 && gPlayers[nPlayer].ball.nLie == 0) {
            pView->nSpecialSwingType = SPECIALSWING_SUPER_SWING;
            SW_KillVibration(nPlayer);
            Gaud_InitSpecialShot(nPlayer);
            return;
        }
        pView->nSpecialSwingType = SPECIALSWING_NONE;
        return;
    }
    fPower = SW_vGetNonPowerAttributeAffectedShotPower(nPlayer);
    bShortClub = gPlayers[nPlayer].club <= 8;
    if (gSession.nSplitScreen) {
        bSwingCam = 0;
    } else if (gSession.bReplay) {
        bSwingCam = 0;
    } else if (!gpGame->bAllowSpecialSwings) {
        bSwingCam = 0;
    } else if (gPlayers[nPlayer].ball.nLie != 0 && gPlayers[nPlayer].club > 8) {
        bSwingCam = 0;
    } else if (gPlayers[nPlayer].ball.nLie == 6 || gPlayers[nPlayer].ball.nLie == 7
               || gPlayers[nPlayer].ball.nLie == 8) {
        bSwingCam = 0;
    } else if (gPlayers[nPlayer].type != SHOT_TYPE_DRIVE_e) {
        bSwingCam = 0;
    } else if (!CameraScript_IsDefaultSwingCam(pView->script.pShot, nPlayer, pCam) && PLR_IsAIPlayer(nPlayer)
               && (gpGolfCamManager->nNextSpecialSwing[nPlayer] == SPECIALSWING_MATRIX
                   || gpGolfCamManager->nNextSpecialSwing[nPlayer] == SPECIALSWING_MATRIX_REVERSE
                   || gpGolfCamManager->nNextSpecialSwing[nPlayer] == SPECIALSWING_MATRIX_LONG
                           || gpGolfCamManager->nNextSpecialSwing[nPlayer] == SPECIALSWING_SUPER_SWING)) {
        bSwingCam = 0;
    } else if (fPower >= gpCamTuning->fSwingCamMinPower) {
        bSwingCam = 1;
    }
    if (bSwingCam) {
        if (fPower > gpCamTuning->fSwingCamShortClubPower && (u8)bShortClub) {
            pView->nSpecialSwingType = SPECIALSWING_SUPER_SWING;
        } else if (fPower > gpCamTuning->fSwingCamHighPower) {
            if ((f32)(s32)(Misc_RandFunc(RANDOM_PRESENTATION) % 100) < gpCamTuning->fSwingCamHighChance) {
                pView->nSpecialSwingType = gpGolfCamManager->nNextSpecialSwing[nPlayer];
                gpGolfCamManager->nNextSpecialSwing[nPlayer]++;
                if (gpGolfCamManager->nNextSpecialSwing[nPlayer] >= SPECIALSWING_TURN_END) {
                    gpGolfCamManager->nNextSpecialSwing[nPlayer] = SPECIALSWING_MATRIX;
                }
            }
        } else if (fPower > gpCamTuning->fSwingCamMidPower) {
            if ((f32)(s32)(Misc_RandFunc(RANDOM_PRESENTATION) % 100) < gpCamTuning->fSwingCamMidChance) {
                pView->nSpecialSwingType = gpGolfCamManager->nNextSpecialSwing[nPlayer];
                gpGolfCamManager->nNextSpecialSwing[nPlayer]++;
                if (gpGolfCamManager->nNextSpecialSwing[nPlayer] >= SPECIALSWING_TURN_END) {
                    gpGolfCamManager->nNextSpecialSwing[nPlayer] = SPECIALSWING_MATRIX;
                }
            }
        } else if (fPower > gpCamTuning->fSwingCamMinPower) {
            if ((f32)(s32)(Misc_RandFunc(RANDOM_PRESENTATION) % 100) < gpCamTuning->fSwingCamLowChance) {
                pView->nSpecialSwingType = gpGolfCamManager->nNextSpecialSwing[nPlayer];
                gpGolfCamManager->nNextSpecialSwing[nPlayer]++;
                if (gpGolfCamManager->nNextSpecialSwing[nPlayer] >= SPECIALSWING_TURN_END) {
                    gpGolfCamManager->nNextSpecialSwing[nPlayer] = SPECIALSWING_MATRIX;
                }
            }
        }
        if (pView->nSpecialSwingType == SPECIALSWING_SUPER_SWING
            && (gPlayers[nPlayer].ball.nLie != 0 || !(u8)bShortClub)) {
            pView->nSpecialSwingType = SPECIALSWING_MATRIX;
            gpGolfCamManager->nNextSpecialSwing[nPlayer] = SPECIALSWING_3_SWINGS;
        }
        if (GameEffects_IsScriptedMomentOn() && Misc_RandFunc(RANDOM_PRESENTATION) % 100 > 50) {
            pView->nSpecialSwingType = SPECIALSWING_HEART_BEAT;
            gpGolfCamManager->nNextSpecialSwing[nPlayer] = SPECIALSWING_3_SWINGS_SLOW_LAST;
            if (gpGolfCamManager->nNextSpecialSwing[nPlayer] >= SPECIALSWING_TURN_END) {
                gpGolfCamManager->nNextSpecialSwing[nPlayer] = SPECIALSWING_MATRIX;
            }
        }
        if (pView->nSpecialSwingType != SPECIALSWING_NONE) {
            SW_KillVibration(nPlayer);
            Gaud_InitSpecialShot(nPlayer);
        }
    } else {
        pView->nSpecialSwingType = SPECIALSWING_NONE;
    }
}

// How many more replay angles the replay swing camera cuts to for the special swing camera
// (CameraController_t.nSpecialSwingType).
// STATEFUNC_ReplaySwingUpdate replays the swing until script.nModeStep reaches it.
int GolfCamera_HowManyReplaySwings(CameraController_t* pView) {
    switch (pView->nSpecialSwingType) {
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

// The time rate the replay swing plays at (STATEFUNC_ReplaySwingInit and Update hand it to
// GameEffects_SetSuperSlowMo), by the special swing camera (CameraController_t.nSpecialSwingType): the replay
// kinds play at 0.5, all but SPECIALSWING_3_SWINGS with another rate for the last swing
// (GolfCamera_NumCompletedReplayCams); the slow backswing and
// downswing change speed at the top of the backswing (script.fModeMeasure); the heartbeat camera plays
// at the shared state's fHeartBeatSlowMo while it beats (bHeartBeatCam).
f32 GolfCamera_ReplaySwingSpeed(CameraController_t* pView) {
    switch (pView->nSpecialSwingType) {
    case SPECIALSWING_3_SWINGS:
        return 0.5f;
    case SPECIALSWING_3_SWINGS_SLOW_LAST:
        if (GolfCamera_NumCompletedReplayCams(pView) >= 2) {
            return 0.2f;
        }
        return 0.5f;
    case SPECIALSWING_SUPER_SWING:
        if (GolfCamera_NumCompletedReplayCams(pView) >= 2) {
            return 0.65f;
        }
        return 0.5f;
    case SPECIALSWING_2_SWINGS:
        if (GolfCamera_NumCompletedReplayCams(pView) >= 1) {
            return 0.2f;
        }
        return 0.5f;
    case SPECIALSWING_SLOW_BACKSWING:
        if (pView->script.fModeMeasure > 0.0f) {
            return 1.5f;
        }
        return 0.2f;
    case SPECIALSWING_SLOW_DOWNSWING:
        if (pView->script.fModeMeasure > 0.0f) {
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

// Called when the hole is restarted (GM_RestartHole): turns the matrix camera and the super zoom
// off (GolfCamera_DisableMatrixCam, GolfCamera_DisableSuperZoomCam).
void GolfCamera_RestartHole(void) {
    GolfCamera_DisableMatrixCam();
    GolfCamera_DisableSuperZoomCam();
}

// The comic (3-screen) camera is on (the shared state's bComicCam); 0 before the state exists.
s32 GolfCamera_bIs3ScreenCamOn(void) {
    if (gpGolfCamManager == NULL) {
        return 0;
    }
    return gpGolfCamManager->bComicCam;
}

// The comic camera is on (bComicCam) and moving between panels (ComicCam_IsScreenFrozen); 0 before the
// shared state exists. GameEffects_AdjustTimeRate stops time for it.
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

// The matrix camera is running (bMatrixCam) or the camera script's matrix mode is on (bScriptMatrixMode,
// GolfCamera_SetCameraMatrixMode); 0 before the shared state exists. The ball-flight camera then
// takes its time step from the matrix camera's tick.
u8 GolfCamera_IsMatrixCamActive(void) {
    if (gpGolfCamManager == NULL) {
        return 0;
    }
    return gpGolfCamManager->bMatrixCam || gpGolfCamManager->bScriptMatrixMode;
}

// The super zoom is running (bSuperZoomCam); 0 before the shared state exists.
u8 GolfCamera_IsSuperZoomCamActive(void) {
    if (gpGolfCamManager == NULL) {
        return 0;
    }
    return gpGolfCamManager->bSuperZoomCam;
}

// The slow-motion swing camera is on (bSlowMoSwingCam, set when the replay camera starts
// SPECIALSWING_SLOW_BACKSWING or SPECIALSWING_SLOW_DOWNSWING); 0 before the shared state exists.
u8 GolfCamera_IsSlowMoSwingCamActive(void) {
    if (gpGolfCamManager == NULL) {
        return 0;
    }
    return gpGolfCamManager->bSlowMoSwingCam;
}

// Time is frozen for a camera: the matrix camera (bMatrixCam), the super zoom (bSuperZoomCam) or
// the camera script's matrix mode (bScriptMatrixMode) is on; 0 before the shared state exists.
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

// Clear bMatrixCam (the matrix camera is running), if the shared state exists.
void GolfCamera_DisableMatrixCam(void) {
    if (gpGolfCamManager != NULL) {
        gpGolfCamManager->bMatrixCam = 0;
    }
}

// Clear bSuperZoomCam (the super zoom is running), if the shared state exists.
void GolfCamera_DisableSuperZoomCam(void) {
    if (gpGolfCamManager != NULL) {
        gpGolfCamManager->bSuperZoomCam = 0;
    }
}

// Clear bSlowMoSwingCam (the slow-motion swing camera is on), if the shared state exists.
void GolfCamera_DisableSlowMoSingCam(void) {
    if (gpGolfCamManager != NULL) {
        gpGolfCamManager->bSlowMoSwingCam = 0;
    }
}

// Clear bHeartBeatCam (the heart beat camera is beating), if the shared state exists.
static void GolfCamera_DisableHeartBeatCam(void) {
    if (gpGolfCamManager != NULL) {
        gpGolfCamManager->bHeartBeatCam = 0;
    }
}

// Is the post-shot camera done (GM_vIsPostShotCameraDone): its one cut made (script.nModeStep is 1), no
// next shot queued, and no current shot or one past its length (fLength).
u8 GolfCamera_IsPostShotCamDone(CameraController_t* pView) {
    if (pView->script.nModeStep == 1 && pView->script.pNextShot == NULL
        && (pView->script.pShot == NULL || pView->script.pShot->fLength < pView->script.fCamTime)) {
        return 1;
    }
    return 0;
}

// Is a time-triggered camera still to come in the pre-shot sequence: the sequence (pSequence) has a
// shot for CAMEVENT_PRESHOT_TIMED and it has not started yet (script.nModeStep under 1;
// GolfCamera_ProcessPreShotCamera sets it when CAMEVENT_PRESHOT_TIMED starts). Never with the fancy
// pre-shot cameras skipped (bSkipFancyPreshotCams is 1, GolfCamera_SetSkipFancyPreshotCams).
u8 GolfCamera_IsThereACameraGoingToBeTimeTriggered(CameraController_t* pView, int nPlayer) {
    if (pView->bSkipFancyPreshotCams == 1) {
        return 0;
    }
    if (DynamicCam_ChooseScriptInSequence(pView->pSequence, CAMEVENT_PRESHOT_TIMED, NULL, NULL, NULL, NULL,
                                          NULL,
                                          nPlayer) != NULL) {
        return pView->script.nModeStep < 1;
    }
    return 0;
}

// Does the pre-shot sequence (pSequence) have a shot of the kind queued in script.nTimeTrigger
// (CAMEVENT_NONE means none)?
static u8 GolfCamera_IsThereAPostPreShotCamera(CameraController_t* pView, int nPlayer) {
    if (pView->script.nTimeTrigger != CAMEVENT_NONE && pView->pSequence != NULL
        && DynamicCam_ChooseScriptInSequence(pView->pSequence, pView->script.nTimeTrigger, NULL, NULL, NULL,
                                             NULL,
                                             NULL, nPlayer) != NULL) {
        return 1;
    }
    return 0;
}

// Can the pre-shot camera start its fade, fLeft seconds before it ends (STATEFUNC_PreShotUpdate):
// yes with no sequence or no current shot, or once script.nModeState is set
// (GolfCamera_ForcePreShotEnding); no while a time-triggered camera
// (GolfCamera_IsThereACameraGoingToBeTimeTriggered) or a queued one
// (GolfCamera_IsThereAPostPreShotCamera) is still to come; else when less than fLeft is left before
// the next shot (GolfCamera_GetTimeToNextShot), or with none queued, when both the current shot's
// length fLength and script.fTimeTriggerTime are within fLeft of script.fScriptTime.
u8 GolfCamera_IsPreShotCamReadyForFade(CameraController_t* pView, int nPlayer, f32 fLeft) {
    if (pView->pSequence == NULL || pView->script.pShot == NULL) {
        return 1;
    }
    if (pView->script.nModeState > 0) {
        return 1;
    }
    if (GolfCamera_IsThereACameraGoingToBeTimeTriggered(pView, nPlayer)) {
        return 0;
    }
    if (GolfCamera_IsThereAPostPreShotCamera(pView, nPlayer)) {
        return 0;
    }
    if (pView->script.pNextShot != NULL) {
        return GolfCamera_GetTimeToNextShot(pView) < fLeft;
    }
    if (pView->script.pShot->fLength - pView->script.fScriptTime < fLeft
        && pView->script.fTimeTriggerTime - pView->script.fScriptTime < fLeft) {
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
