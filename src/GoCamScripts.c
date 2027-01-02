// GoCamScripts.c: the camera scripts. A view's script (CameraScriptSettings_t) plays a camera shot, blends
// into the next one, aims at the ball, the golfer or the pin, keeps the camera above the ground and off the
// flagstick, and runs the view's color fade.

#include "golfer.h"
#include "game.h"
#include "camera.h"
#include "unsorted/cull.h"

static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Add3(const f32* src1, const f32* src2, f32* dest);
static void CameraScript_CalculateShoulderShake(CameraChainLink* script, f32* shake, f32 scriptTime,
                                                f32 scriptSpeed);
static void CameraScript_LagBallFlight(int ePlayerID, f32* lookAt, f32* position, CameraChainLink* script,
                                       CameraScriptSettings_t* settings, f32* origPos, f32 timeStep);
static void CameraScript_LagTargetPoint(int ePlayerID, f32* lookAt, f32* position, f32* target,
                                        CameraChainLink* script, CameraScriptSettings_t* settings,
                                        f32 timeStep, f32 maxAngle);
static f32  CameraScript_GetBallHeightWithMaxHeight(int ePlayerID, CameraScriptSettings_t* settings,
                                                    f32* ballPos, f32* camPos, CameraChainLink* script);
static void CameraScript_KeepPointInView(int ePlayerID, f32* camPos, f32* lookAt, f32* target,
                                         CameraScriptSettings_t* settings, f32 maxAngle);
static void CameraScript_OffsetLookVector(f32* look, f32* position, f32 yOffset, f32 xOffset);
static u8   CamScript_IsSecondViewShot(CameraChainLink* pShot);
static void CamScript_SmoothTerrainHeight(CameraScriptSettings_t* settings, f32* cameraOrigin, u8 upOnly,
                                          int playerID, f32 maxHeightDiff);
static f32  CamScript_AccelerateTime(CameraScriptSettings_t* settings, f32 timeStep);
static void CamScript_LerpCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                  CameraScriptSettings_t* settings, f32* origPos, f32 timeStep);
static void CamScript_LerpPercentOfFlightCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                                 CameraScriptSettings_t* settings, f32* origPos,
                                                 f32 timeStep);
static void CamScript_LerpPercentToPinCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                              CameraScriptSettings_t* settings, f32* origPos, f32 timeStep);
static void CamScript_LerpFixedTargetCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                             CameraScriptSettings_t* settings, f32* origPos, f32 timeStep);
static void CamScript_LerpSwingToBallFlightCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                                   CameraScriptSettings_t* settings, f32* origPos,
                                                   f32 timeStep);
static void CamScript_SplineCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                    CameraScriptSettings_t* settings, f32* origPos, f32 timeStep);
static void CamScript_ArcCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                 CameraScriptSettings_t* settings, f32* origPos, f32 timeStep);
static void CamScript_CircleCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                    CameraScriptSettings_t* settings, f32* origPos, f32 timeStep);
static void CamScript_GetLookAtPoint(CameraChainLink* link, int ePlayerID, f32* lookAt, f32* position,
                                     CameraScriptSettings_t* settings, f32* origPos, f32 timeStep);
static void CameraScript_GoToNewScript(CameraScriptSettings_t* settings, CameraChainLink* newLink,
                                       int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                       CameraChainLink* linkStorage);
static void CamScript_CheckOutOfBounds(CameraScriptSettings_t* pScript, f32* pCam, f32* pSub, int nPlayer,
                                       CameraChainLink* pSaved, f32* pPrev, u8 b);
static void CamScript_UpdateFairwayCam(CameraScriptSettings_t* pScript, f32* pCam, f32* pSub, int nPlayer);
static void CamScript_CheckFlagCollision(CameraScriptSettings_t* pScript, f32* pCam, f32* pSub, int nPlayer,
                                         CameraChainLink* pSaved, f32* pPrev);
static u8   CamScript_CheckObstructedCamera(f32* pCam, int nPlayer);
static u8   CameraScript_DontUpdateCameraDuringSlowMo(CameraScriptSettings_t* pScript, int nPlayer);
static void CamScript_GetNearestAIPoint(f32* pPos, f32* pOut);
static f32  CameraScript_GetSmoothTimeParam(CameraScriptSettings_t* settings);
static u8   GameEffects_IsDoubleTimeOn(void);
static u8   CamScript_IngoreCameraCollisionSurface(int n);
static u8   CamScript_PlayableSurface(const TGD_MaterialInfo* pSurface);
static f32  CamScript_GetFlybyCamRate(CameraChainLink* link, f32 param0, f32 param1, f32 timeStep);
static void CamScript_PickArcDirection(CameraScriptSettings_t* settings, f32* lookAt, int ePlayerID,
                                       f32* origPos, f32 timeStep);

static f32 CamScript_OrderConstants(f32 x) {    // fake match: never called, puts 1.0f first in the constants
    return x + 1.0f;
}

// Places a shot's camera (position) for this frame: the dynamic camera for a shot of bDynamic 1, else the
// static one.
static inline void CamScript_ProcessScript(CameraChainLink* link, int ePlayerID,
                                           CameraScriptSettings_t* settings, f32* position, f32* lookAt,
                                           f32* origCamPos, f32 timeStep) {
    if (link->bDynamic == 1) {
        DynamicCam_ProcessScript(link, ePlayerID, settings, position, lookAt, origCamPos, timeStep);
    } else {
        StaticCam_ProcessScript(link, ePlayerID, position);
    }
}

// Runs a camera script for a frame (a camera put back on the fairway has its shot built in linkStorage: the
// view's customShot, or a spare one for a trial run): plays the current shot or blends into the next one
// (CameraInterpType_e), steps the script's clocks, and moves on to the next shot when the blend is done. A
// dynamic shot's camera is also kept above the ground, on the fairway and off the flagstick. While the game
// is paused or no time passes (unless it is the shot's first frame, or forceReset asks for it), and while
// the ball makes no step and the shot or the one blended to looks at it, only the color fade runs.
void CamScript_RunScript(int ePlayerID, f32* cameraOrigin, f32* lookAt, CameraScriptSettings_t* settings,
                         CameraChainLink* linkStorage, u8 forceReset, f32 timeStep) {
    f32 origPos[4];
    f32 posDiff[4];
    f32 smoothBallPos[4];
    f32 posDiffLength;
    f32 fieldOfView;
    f32 dof;
    f32 blur;
    f32 shake;
    u8 snapToScript;
    int iBallUpdatesThisFrame;

    if (settings->pShot == NULL) return;
    if (GolfCamera_IsScriptMatrixModeOn()) {
        timeStep = FRAME_TIME;
    }
    Ter_GetTGD();  // the result is not used
    if (!forceReset && !CameraScript_SnapToScript(settings, settings->pShot)
        && (gSession.nPaused != 0 || (0.0f == gSession.fFrameTime && 0.0f == timeStep))) {
        if (settings->nFade != CAMFADE_NONE) {
            CamScript_Fade(settings, timeStep);
        }
        return;
    }
    if (CameraScript_DontUpdateCameraDuringSlowMo(settings, ePlayerID)) {
        if (settings->nFade != CAMFADE_NONE) {
            CamScript_Fade(settings, timeStep);
        }
        return;
    }
    LLMath_CopyVec(cameraOrigin, origPos);
    iBallUpdatesThisFrame = GameEffects_BallUpdatesThisFrame(ePlayerID);
    if (iBallUpdatesThisFrame > 0 && (f32)iBallUpdatesThisFrame != settings->fBallUpdates) {
        if (settings->fBallUpdates < (f32)iBallUpdatesThisFrame) {
            settings->fBallUpdates += gpCamTuning->fBallUpdatesStep;
            if (settings->fBallUpdates > (f32)iBallUpdatesThisFrame) {
                settings->fBallUpdates = iBallUpdatesThisFrame;
            }
        } else {
            settings->fBallUpdates -= gpCamTuning->fBallUpdatesStep;
            if (settings->fBallUpdates < (f32)iBallUpdatesThisFrame) {
                settings->fBallUpdates = iBallUpdatesThisFrame;
            }
        }
    }
    settings->fBallUpdates = settings->fBallUpdates < 1.0f ? 1.0f
                           : (settings->fBallUpdates > 2.0f ? 2.0f : settings->fBallUpdates);
    CamScript_ProcessScript(settings->pShot, ePlayerID, settings, settings->vCamPos, lookAt, origPos,
                            timeStep);
    if (settings->pNextShot != NULL) {
        CamScript_ProcessScript(settings->pNextShot, ePlayerID, settings, settings->vNextCamPos, lookAt,
                                origPos, timeStep);
    }
    if (settings->pNextShot == NULL || settings->nInterpType == CAMINTERP_CUT
        || settings->nInterpType == CAMINTERP_LERP_IN_FLIGHT
        || settings->nInterpType == CAMINTERP_ARC_IN_FLIGHT
        || settings->nInterpType == CAMINTERP_LERP_ON_DOWNSWING
        || settings->nInterpType == CAMINTERP_ARC_ON_DOWNSWING
        || settings->nInterpType == CAMINTERP_EASE_IN) {
        vec4flt_Copy3(settings->vCamPos, cameraOrigin);
        CamScript_GetLookAtPoint(settings->pShot, ePlayerID, settings->vLookAt, cameraOrigin, settings,
                                 origPos, timeStep);
        vec4flt_Copy3(settings->vLookAt, lookAt);
        if (settings->pShot->fFovStart == settings->pShot->fFovEnd) {
            fieldOfView = settings->pShot->fFovStart;
        } else if (settings->fCamTime < settings->pShot->fInterpTime) {
            fieldOfView = settings->fCamTime / settings->pShot->fInterpTime
                          * (settings->pShot->fFovEnd - settings->pShot->fFovStart)
                          + settings->pShot->fFovStart;
        } else {
            fieldOfView = settings->pShot->fFovEnd;
        }
        fieldOfView += GameEffects_FieldOfViewChange();
        if (CamScript_IsSecondViewShot(settings->pShot)) {
            CA_vSetCameraFieldOfView(
                    RC_spGetRenderCtxCamera(
                            ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[1])),
                    fieldOfView);
        } else {
            CA_vSetCameraFieldOfView(
                    RC_spGetRenderCtxCamera(
                            ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                    fieldOfView);
        }
        dof = settings->pShot->fDepthOfField;
        DF_SetAmount(ePlayerID, dof + GameEffects_DepthOfFieldChange(dof));
        blur = settings->pShot->fBlur;
        shake = settings->pShot->fScreenShake;
        if (blur > 0.0f || shake > 0.0f) {
            if (CamScript_IsSecondViewShot(settings->pShot)) {
                PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[1], shake, blur);
            } else {
                PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[0], shake, blur);
            }
        }
        settings->fRoll = settings->pShot->fRoll;
    } else {
        switch (settings->nInterpType) {
        case CAMINTERP_LERP:
            CamScript_LerpCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
            break;
        case CAMINTERP_PERCENT_OF_FLIGHT:
            CamScript_LerpPercentOfFlightCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos,
                                                 timeStep);
            break;
        case CAMINTERP_PERCENT_TO_PIN:
            CamScript_LerpPercentToPinCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
            break;
        case CAMINTERP_LERP_FIXED_TARGET:
            CamScript_LerpFixedTargetCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
            break;
        case CAMINTERP_SWING_TO_BALL_FLIGHT:
            CamScript_LerpSwingToBallFlightCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos,
                                                   timeStep);
            break;
        case CAMINTERP_ARC:
        case CAMINTERP_ARC_ANGLE_UP:
        case CAMINTERP_ARC_ANGLE_DOWN:
            CamScript_ArcCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
            break;
        case CAMINTERP_CIRCLE:
            CamScript_CircleCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
            break;
        case CAMINTERP_SPLINE:
            CamScript_SplineCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
            break;
        }
    }
    if (settings->pShot->bDynamic == 1
        || (settings->pNextShot != NULL && settings->pNextShot->bDynamic == 1)) {
        if (settings->pShot->nStateType != CAMSTATE_FLYBY
            && CamScript_KeepAboveGround(ePlayerID, cameraOrigin, origPos,
                                         !CameraScript_SnapToScript(settings, settings->pShot),
                                         NULL, NULL, NULL, gpCamTuning->fGroundClearance)
            && (s8)GOLFERSTATE_GetCurrentState(ePlayerID) == GS_SIMULATE
            && settings->pShot->nStateType != CAMSTATE_SWING) {
            CamScript_PutBackOnFairway(settings, cameraOrigin, lookAt, ePlayerID, linkStorage, origPos);
        }
        if (settings->bFairwayFix) {
            if (settings->pShot != NULL && settings->pShot->nStateType == CAMSTATE_BALL_FLIGHT) {
                CamScript_UpdateFairwayCam(settings, cameraOrigin, lookAt, ePlayerID);
            }
        }
        if ((s8)GOLFERSTATE_GetCurrentState(ePlayerID) == GS_SIMULATE
            && CameraScript_SnapToScript(settings, settings->pShot)
            && settings->pShot->nStateType != CAMSTATE_SWING && !settings->bFairwayFix
            && CamScript_CheckObstructedCamera(cameraOrigin, ePlayerID) && !GM_Currently_SkillZoneMode()) {
            CamScript_PutBackOnFairway(settings, cameraOrigin, lookAt, ePlayerID, linkStorage, origPos);
        }
        if ((s8)GOLFERSTATE_GetCurrentState(ePlayerID) == GS_SIMULATE
            && !DynamicCam_bIsSwingCamera(settings->pShot)) {
            CamScript_CheckFlagCollision(settings, cameraOrigin, lookAt, ePlayerID, linkStorage, origPos);
        }
    }
    CamScript_SmoothTerrainHeight(settings, cameraOrigin, 1, ePlayerID, -1.0f);
    if (settings->nFade != CAMFADE_NONE) {
        CamScript_Fade(settings, timeStep);
    }
    if (CameraScript_SnapToScript(settings, settings->pShot)) {
        settings->vCamMove[0] = 0.0f;
        settings->vCamMove[1] = 0.0f;
        settings->vCamMove[2] = 0.0f;
    } else {
        LLMath_Subtract3(cameraOrigin, origPos, settings->vCamMove);
    }
    snapToScript = CameraScript_SnapToScript(settings, settings->pShot);
    timeStep = CamScript_AccelerateTime(settings, timeStep);
    settings->fPrevCamTime = settings->fCamTime;
    settings->fCamTime += timeStep;
    settings->fFadeTime += timeStep;
    settings->fCutEaseTime += timeStep;
    settings->fPrevScriptTime = settings->fScriptTime;
    settings->fScriptTime += timeStep;
    DynamicCam_GetSmoothBallLocation(settings, settings->pShot, ePlayerID, smoothBallPos, 1);
    if (settings->nTimeTrigger != CAMEVENT_NONE && settings->fScriptTime > settings->fTimeTriggerTime) {
        settings->nRequestedEvent = settings->nTimeTrigger;
    }
    if (0.0f != timeStep) {
        settings->bBlendPending = 0;
    }
    if (settings->pNextShot != NULL) {
        if (((settings->nInterpType == CAMINTERP_PERCENT_OF_FLIGHT
              || settings->nInterpType == CAMINTERP_PERCENT_TO_PIN)
             && settings->fBlendShare >= 1.0f)
            || (settings->nInterpType != CAMINTERP_PERCENT_OF_FLIGHT
                && settings->nInterpType != CAMINTERP_PERCENT_TO_PIN
                && settings->fCamTime > settings->fInterpTime)) {
            if (settings->nInterpType == CAMINTERP_CIRCLE) {
                settings->pNextShot = NULL;
                settings->nInterpType = CAMINTERP_CUT;
            } else {
                CameraScript_GoToNewScript(settings, settings->pNextShot, ePlayerID, cameraOrigin, lookAt,
                                           linkStorage);
                snapToScript = CameraScript_SnapToScript(settings, settings->pShot);
            }
            if (timeStep > 0.0f) {
                LLMath_Subtract3(origPos, cameraOrigin, posDiff);
                posDiffLength = Math_Sqrt(LLMath_LengthSquared3(posDiff));
                settings->fEntrySpeed = posDiffLength / timeStep;
            }
        }
    }
    if (settings->pShot->bDynamic == 1) {
        CamScript_CheckOutOfBounds(settings, cameraOrigin, lookAt, ePlayerID, linkStorage, origPos,
                                   snapToScript);
    }
}

// Runs the camera script for a frame in the front end (GolfCamera_ProcessFECamera,
// GolfCamera_SwitchCrAPCamera): plays the current shot or blends into the next one, with no test for the
// pause, no ground or fairway checks and no color fade. forceReset is not read.
void CamScript_RunFEScript(int ePlayerID, f32* cameraOrigin, f32* lookAt, CameraScriptSettings_t* settings,
                           CameraChainLink* linkStorage, int forceReset, f32 timeStep) {
    f32 origPos[4];
    f32 posDiff[4];
    f32 posDiffLength;
    f32 fieldOfView;
    u8 snapToScript;

    if (settings->pShot == NULL) return;
    settings->fGroundHeight = 0.0f;
    LLMath_CopyVec(cameraOrigin, origPos);
    CamScript_ProcessScript(settings->pShot, ePlayerID, settings, settings->vCamPos, lookAt, origPos,
                            timeStep);
    if (settings->pNextShot != NULL) {
        CamScript_ProcessScript(settings->pNextShot, ePlayerID, settings, settings->vNextCamPos, lookAt,
                                origPos, timeStep);
    }
    if (settings->pNextShot == NULL || settings->nInterpType == CAMINTERP_CUT
        || settings->nInterpType == CAMINTERP_EASE_IN) {
        vec4flt_Copy3(settings->vCamPos, cameraOrigin);
        CamScript_GetLookAtPoint(settings->pShot, ePlayerID, lookAt, cameraOrigin, settings, origPos,
                                 timeStep);
        if (settings->pShot->fFovStart == settings->pShot->fFovEnd) {
            fieldOfView = settings->pShot->fFovStart;
        } else if (settings->fCamTime < settings->pShot->fInterpTime) {
            fieldOfView = settings->fCamTime / settings->pShot->fInterpTime
                          * (settings->pShot->fFovEnd - settings->pShot->fFovStart)
                          + settings->pShot->fFovStart;
        } else {
            fieldOfView = settings->pShot->fFovEnd;
        }
        fieldOfView += GameEffects_FieldOfViewChange();
        if (CamScript_IsSecondViewShot(settings->pShot)) {
            CA_vSetCameraFieldOfView(
                    RC_spGetRenderCtxCamera(
                            ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[1])),
                    fieldOfView);
        } else {
            CA_vSetCameraFieldOfView(
                    RC_spGetRenderCtxCamera(
                            ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                    fieldOfView);
        }
        settings->fRoll = settings->pShot->fRoll;
    } else {
        switch (settings->nInterpType) {
        case CAMINTERP_LERP:
            CamScript_LerpCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
            break;
        case CAMINTERP_PERCENT_OF_FLIGHT:
            CamScript_LerpPercentOfFlightCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos,
                                                 timeStep);
            break;
        case CAMINTERP_PERCENT_TO_PIN:
            CamScript_LerpPercentToPinCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
            break;
        case CAMINTERP_LERP_FIXED_TARGET:
            CamScript_LerpFixedTargetCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
            break;
        case CAMINTERP_SWING_TO_BALL_FLIGHT:
            CamScript_LerpSwingToBallFlightCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos,
                                                   timeStep);
            break;
        case CAMINTERP_ARC:
        case CAMINTERP_ARC_ANGLE_UP:
        case CAMINTERP_ARC_ANGLE_DOWN:
            CamScript_ArcCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
            break;
        case CAMINTERP_CIRCLE:
            CamScript_CircleCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
            break;
        case CAMINTERP_SPLINE:
            CamScript_SplineCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
            break;
        }
    }
    snapToScript = CameraScript_SnapToScript(settings, settings->pShot);
    settings->fPrevCamTime = settings->fCamTime;
    settings->fCamTime += timeStep;
    settings->fFadeTime += timeStep;
    settings->fCutEaseTime += timeStep;
    settings->fPrevScriptTime = settings->fScriptTime;
    settings->fScriptTime += timeStep;
    if (settings->nTimeTrigger != CAMEVENT_NONE && settings->fScriptTime > settings->fTimeTriggerTime) {
        settings->nRequestedEvent = settings->nTimeTrigger;
    }
    if (0.0f != timeStep) {
        settings->bBlendPending = 0;
    }
    if (settings->pNextShot != NULL && settings->fCamTime > settings->fInterpTime) {
        if (settings->nInterpType == CAMINTERP_CIRCLE) {
            settings->pNextShot = NULL;
            settings->nInterpType = CAMINTERP_CUT;
        } else {
            CameraScript_GoToNewScript(settings, settings->pNextShot, ePlayerID, cameraOrigin, lookAt,
                                       linkStorage);
            snapToScript = CameraScript_SnapToScript(settings, settings->pShot);
        }
        if (timeStep > 0.0f) {
            LLMath_Subtract3(origPos, cameraOrigin, posDiff);
            posDiffLength = Math_Sqrt(LLMath_LengthSquared3(posDiff));
            settings->fEntrySpeed = posDiffLength / timeStep;
        }
    }
}

// Runs the camera script of a fly-by for a frame (GolfCamera_ProcessFlyByCamera and the post-shot camera). A
// shot whose route has a timing curve flies along the route by it, then goes on to the next shot with a color
// fade, or ends the script when no shot follows that one. A shot without a curve stays at its own position or
// moves on the spline to the next shot. While the game is paused or no time passes (unless it is the shot's
// first frame, or forceReset asks for it) only the color fade runs.
void CamScript_RunFlybyCamera(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                              CameraScriptSettings_t* settings, CameraChainLink* linkStorage,
                              u8 forceReset, f32 timeStep) {
    f32 origPos[4];
    f32 posDiff[4];
    f32 posDiffLength;
    f32 fieldOfView;
    u8 snapToScript;
    Curve* flybyCurve;
    f32 curvePosition;
    f32 time;
    f32 fadeColor[4];
    f32 fadeLength = gpCamTuning->fFlyByFadeTime;

    if (settings->pShot == NULL) return;
    LLMath_CopyVec(gpCamTuning->vFlyByFadeColor, fadeColor);
    if (!forceReset && !CameraScript_SnapToScript(settings, settings->pShot)
        && (gSession.nPaused != 0 || (0.0f == gSession.fFrameTime && 0.0f == timeStep))) {
        if (settings->nFade != CAMFADE_NONE) {
            CamScript_Fade(settings, timeStep);
        }
        return;
    }
    flybyCurve = StaticCam_GetFlybyTimeCurve(settings->pShot->pick.nRoute);
    if (flybyCurve != NULL) {
        time = settings->fCamTime / flybyCurve->fDuration;
        if (time > 1.0f) {
            time = 1.0f;
        }
        curvePosition = CamScript_fEvaluateCurve(flybyCurve, time);
        StaticCam_GetFlybyInformation(settings, settings->pShot->pick.nRoute, cameraOrigin, lookAt,
                                      &fieldOfView, ePlayerID, curvePosition);
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                fieldOfView);
        if (settings->nFade != CAMFADE_NONE) {
            CamScript_Fade(settings, timeStep);
        }
        if (time >= 1.0f) {
            if (settings->pNextShot != NULL && settings->pNextShot->pNext != NULL) {
                settings->pShot = settings->pNextShot;
                settings->pNextShot = settings->pNextShot->pNext;
                settings->fCamTime = 0.0f;
                settings->nFade = CAMFADE_IN;
                LLMath_CopyVec(fadeColor, settings->vFadeColor);
                settings->fFadeTime = 0.0f;
                settings->fFadeLength = fadeLength;
                settings->fSegmentShare = 0.0f;
                settings->fFlyByDist = 0.0f;
                return;
            }
            settings->pShot = NULL;
            settings->pNextShot = NULL;
            return;
        }
        settings->fPrevCamTime = settings->fCamTime;
        settings->fCamTime += timeStep;
        settings->fFadeTime += timeStep;
        settings->fInterpTime = flybyCurve->fDuration;
        return;
    }
    LLMath_CopyVec(cameraOrigin, origPos);
    StaticCam_ProcessScript(settings->pShot, ePlayerID, settings->vCamPos);
    if (settings->pNextShot != NULL) {
        StaticCam_ProcessScript(settings->pNextShot, ePlayerID, settings->vNextCamPos);
    }
    if (settings->pNextShot == NULL || settings->nInterpType == CAMINTERP_CUT
        || settings->nInterpType == CAMINTERP_EASE_IN) {
        vec4flt_Copy3(settings->vCamPos, cameraOrigin);
        CamScript_GetLookAtPoint(settings->pShot, ePlayerID, lookAt, cameraOrigin, settings, origPos,
                                 timeStep);
        fieldOfView = settings->pShot->fFovStart;
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                fieldOfView);
    } else {
        CamScript_SplineCameras(ePlayerID, cameraOrigin, lookAt, settings, origPos, timeStep);
    }
    if (settings->nFade != CAMFADE_NONE) {
        CamScript_Fade(settings, timeStep);
    }
    if (CameraScript_SnapToScript(settings, settings->pShot)) {
        settings->vCamMove[0] = 0.0f;
        settings->vCamMove[1] = 0.0f;
        settings->vCamMove[2] = 0.0f;
    } else {
        LLMath_Subtract3(cameraOrigin, origPos, settings->vCamMove);
    }
    snapToScript = CameraScript_SnapToScript(settings, settings->pShot);
    timeStep = CamScript_AccelerateTime(settings, timeStep);
    settings->fPrevCamTime = settings->fCamTime;
    settings->fCamTime += timeStep;
    settings->fFadeTime += timeStep;
    if (0.0f != timeStep) {
        settings->bBlendPending = 0;
    }
    if (settings->pNextShot != NULL && settings->fCamTime > settings->fInterpTime) {
        CameraScript_GoToNewScript(settings, settings->pNextShot, ePlayerID, cameraOrigin, lookAt,
                                   linkStorage);
        snapToScript = CameraScript_SnapToScript(settings, settings->pShot);
        if (timeStep > 0.0f) {
            LLMath_Subtract3(origPos, cameraOrigin, posDiff);
            posDiffLength = Math_Sqrt(LLMath_LengthSquared3(posDiff));
            settings->fEntrySpeed = posDiffLength / timeStep;
        }
    }
}

// Eases the script's ground height (fGroundHeight) a share of the way to the ground under the camera, never
// below the course's floor; with no ground there it stays and bNoGround is set. Not on a dynamic shot's first
// frame. upOnly makes no difference. maxHeightDiff caps how far it may be from the ground; below 0: no cap.
static void CamScript_SmoothTerrainHeight(CameraScriptSettings_t* settings, f32* cameraOrigin, u8 upOnly,
                                          int playerID, f32 maxHeightDiff) {
    TGD_TerrainInfo* pTerrainGameData = Ter_GetTGD();
    f32 fGroundHeight;
    f32 fSmoothAmount;
    f32 fHeightDiff;

    settings->bNoGround = 0;
    if (!CameraScript_SnapToScript(settings, settings->pShot) || settings->pShot->bDynamic != 1) {
        if (pTerrainGameData != NULL) {
            fGroundHeight = Ter_GetSupportingGroundHeight(pTerrainGameData, cameraOrigin);
        } else {
            fGroundHeight = settings->fGroundHeight;
        }
        if (fGroundHeight < TER_MIN_GROUND_HEIGHT) {
            fGroundHeight = Ter_GetLowestGroundHeight(pTerrainGameData, cameraOrigin);
            if (fGroundHeight < TER_MIN_GROUND_HEIGHT) {
                fGroundHeight = settings->fGroundHeight;
                settings->bNoGround = 1;
            }
        }
        fSmoothAmount = gpCamTuning->fGroundHeightShare;
        if (!upOnly || gPlayers[playerID].ball.nCollideCount > 0
            || (s8)GOLFERSTATE_GetCurrentState(playerID) != GS_SIMULATE) {
            fHeightDiff = fGroundHeight - settings->fGroundHeight;
            fHeightDiff *= fSmoothAmount;
            settings->fGroundHeight += fHeightDiff;
        } else if (fGroundHeight > settings->fGroundHeight) {
            fHeightDiff = fGroundHeight - settings->fGroundHeight;
            fHeightDiff *= fSmoothAmount;
            settings->fGroundHeight += fHeightDiff;
        } else if (fGroundHeight < settings->fGroundHeight) {
            fHeightDiff = fGroundHeight - settings->fGroundHeight;
            fHeightDiff *= fSmoothAmount;
            settings->fGroundHeight += fHeightDiff;
        }
        if (maxHeightDiff >= 0.0f) {
            if (fGroundHeight > settings->fGroundHeight
                && fGroundHeight - settings->fGroundHeight > maxHeightDiff) {
                settings->fGroundHeight = fGroundHeight - maxHeightDiff;
            } else if (fGroundHeight < settings->fGroundHeight && settings->fGroundHeight - fGroundHeight
                       > maxHeightDiff) {
                settings->fGroundHeight = fGroundHeight + maxHeightDiff;
            }
        }
        if (settings->fGroundHeight < TER_MIN_GROUND_HEIGHT
            || settings->fGroundHeight < Ter_GetTGD()->fFloor) {
            settings->fGroundHeight = Ter_GetTGD()->fFloor;
        }
    }
}

// The script's time step this frame: timeStep, but on a fly-by shot with shots before and after it, whose
// entry speed (fEntrySpeed) is not between the spline's speeds at the start of the move and now, a step
// that eases the speed from the entry speed to the spline's (CamScript_GetFlybyTimeStep).
static f32 CamScript_AccelerateTime(CameraScriptSettings_t* settings, f32 timeStep) {
    f32 prevCamRate;
    f32 curCamRate;
    f32 origCurCamRate;

    if (settings == NULL || settings->pShot == NULL
        || settings->pShot->nStateType != CAMSTATE_FLYBY) return timeStep;
    if (settings->pShot->pPrev == NULL || settings->pShot->pNext == NULL) return timeStep;
    prevCamRate = settings->fEntrySpeed;
    curCamRate = CamScript_GetFlybyCamRate(settings->pShot, settings->fCamTime / settings->fInterpTime,
                                           (settings->fCamTime + timeStep) / settings->fInterpTime,
                                           timeStep);
    origCurCamRate = CamScript_GetFlybyCamRate(settings->pShot, 0.0f, timeStep / settings->fInterpTime,
                                               timeStep);
    if (prevCamRate < origCurCamRate && prevCamRate > curCamRate) return timeStep;
    if (prevCamRate > origCurCamRate && prevCamRate < curCamRate) return timeStep;
    return CamScript_GetFlybyTimeStep(prevCamRate, curCamRate, settings->pShot->fInterpTime,
                                      settings->pShot->fLength, settings->fCamTime, timeStep);
}

// The camera's speed along the spline from a fly-by shot to the next one, between the shares param0 and
// param1 of the way, over timeStep; 0 when there is no next shot. The shots before and after the two bend
// the spline, a missing one's place taken by its neighbor.
static f32 CamScript_GetFlybyCamRate(CameraChainLink* link, f32 param0, f32 param1, f32 timeStep) {
    f32 pos0[4];
    f32 pos1[4];
    f32 pos2[4];
    f32 pos3[4];
    f32 finalPos0[4];
    f32 finalPos1[4];
    f32 posDiff[4];
    f32 posDiffLength;
    CameraChainLink* nextLink = link->pNext;

    if (nextLink == NULL) return 0.0f;
    vec4flt_Copy3(link->vPos, pos1);
    vec4flt_Copy3(link->pNext->vPos, pos2);
    if (link->pPrev == NULL) {
        vec4flt_Copy3(link->vPos, pos0);
    } else {
        vec4flt_Copy3(link->pPrev->vPos, pos0);
    }
    if (nextLink->pNext == NULL) {
        vec4flt_Copy3(link->pNext->vPos, pos3);
    } else {
        vec4flt_Copy3(nextLink->pNext->vPos, pos3);
    }
    CamScript_SplineCamerasByPosition(pos0, pos1, pos2, pos3, finalPos0, param0);
    CamScript_SplineCamerasByPosition(pos0, pos1, pos2, pos3, finalPos1, param1);
    LLMath_Subtract3(finalPos1, finalPos0, posDiff);
    posDiffLength = Math_Sqrt(LLMath_LengthSquared3(posDiff));
    return posDiffLength / timeStep;
}

// Draws the script's color fade (nFade, a CameraFadeType_e) over the view and, when time passes, steps it: a
// fade out or in past its length (fFadeLength) is done, and a done one ends at the next step.
void CamScript_Fade(CameraScriptSettings_t* settings, f32 timeStep) {
    f32 color[4];
    f32 fAlpha;

    vec4flt_Copy3(settings->vFadeColor, color);
    switch (settings->nFade) {
    case CAMFADE_OUT:
        color[3] = settings->vFadeColor[3] * (settings->fFadeTime / settings->fFadeLength);
        color[3] = color[3] < 0.0f ? 0.0f
                 : (color[3] > settings->vFadeColor[3] ? settings->vFadeColor[3] : color[3]);
        PostFx_SetFade(1, ViewController_GetCurrentViewControllerID(), color);
        break;
    case CAMFADE_IN:
        if (settings->fFadeLength > 0.0f) {
            fAlpha = settings->vFadeColor[3]
                     - settings->vFadeColor[3] * (settings->fFadeTime / settings->fFadeLength);
        } else {
            fAlpha = 0.0f;
        }
        color[3] = fAlpha;
        color[3] = color[3] < 0.0f ? 0.0f
                 : (color[3] > settings->vFadeColor[3] ? settings->vFadeColor[3] : color[3]);
        PostFx_SetFade(1, ViewController_GetCurrentViewControllerID(), color);
        break;
    case CAMFADE_HOLD:
        color[3] = settings->vFadeColor[3];
        color[3] = color[3] < 0.0f ? 0.0f
                 : (color[3] > settings->vFadeColor[3] ? settings->vFadeColor[3] : color[3]);
        PostFx_SetFade(1, ViewController_GetCurrentViewControllerID(), color);
        break;
    case CAMFADE_OUT_DONE:
        PostFx_GetFadeColor(ViewController_GetCurrentViewControllerID(), color);
        fAlpha = color[3];
        color[3] = fAlpha < 0.0f ? 0.0f
                 : (fAlpha > settings->vFadeColor[3] ? settings->vFadeColor[3] : fAlpha);
        PostFx_SetFade(1, ViewController_GetCurrentViewControllerID(), color);
        break;
    case CAMFADE_IN_DONE:
        break;
    }
    if (timeStep > 0.0f) {
        if (settings->nFade == CAMFADE_OUT_DONE || settings->nFade == CAMFADE_IN_DONE) {
            settings->nFade = CAMFADE_NONE;
        } else if (settings->nFade == CAMFADE_IN && settings->fFadeTime > settings->fFadeLength) {
            settings->nFade = CAMFADE_IN_DONE;
        } else if (settings->nFade == CAMFADE_OUT && settings->fFadeTime > settings->fFadeLength) {
            settings->nFade = CAMFADE_OUT_DONE;
        }
    }
}

// CAMINTERP_LERP: the camera and the point it looks at move on straight lines from the current shot's to the
// next one's, by CameraScript_GetSmoothTimeParam's share; the field of view, depth of field, blur, shake and
// roll blend by the same share.
static void CamScript_LerpCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                  CameraScriptSettings_t* settings, f32* origPos, f32 timeStep) {
    f32 lerpVector[4];
    f32 posAlongLerpVector[4];
    CameraChainLink* script = settings->pShot;
    CameraChainLink* nextScript = settings->pNextShot;
    f32 timeParam = CameraScript_GetSmoothTimeParam(settings);
    f32 fieldOfView;
    f32 dof;
    f32 blur;
    f32 shake;

    LLMath_Subtract3(settings->vNextCamPos, settings->vCamPos, lerpVector);
    Vec3_Scale(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vCamPos, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, cameraOrigin);
    CamScript_GetLookAtPoint(script, ePlayerID, settings->vLookAt, settings->vCamPos, settings, origPos,
                             timeStep);
    CamScript_GetLookAtPoint(nextScript, ePlayerID, settings->vNextLookAt, settings->vNextCamPos, settings,
                             origPos, timeStep);
    LLMath_Subtract3(settings->vNextLookAt, settings->vLookAt, lerpVector);
    Vec3_Scale(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vLookAt, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, lookAt);
    fieldOfView = timeParam * (nextScript->fFovStart - script->fFovStart) + script->fFovStart;
    fieldOfView += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(settings->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[1])),
                fieldOfView);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                fieldOfView);
    }
    dof = timeParam * (nextScript->fDepthOfField - script->fDepthOfField) + script->fDepthOfField;
    dof += GameEffects_DepthOfFieldChange(dof);
    DF_SetAmount(ePlayerID, dof);
    blur = timeParam * (nextScript->fBlur - script->fBlur) + script->fBlur;
    shake = timeParam * (nextScript->fScreenShake - script->fScreenShake) + script->fScreenShake;
    if (blur > 0.0f || shake > 0.0f) {
        if (CamScript_IsSecondViewShot(script)) {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[1], shake, blur);
        } else {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[0], shake, blur);
        }
    }
    settings->fRoll = timeParam * (nextScript->fRoll - script->fRoll) + script->fRoll;
}

// The share of the blend done so far: fCamTime over fInterpTime, eased to (1 - cos(pi t)) / 2 when
// bSmoothBlend is set or past half way.
static f32 CameraScript_GetSmoothTimeParam(CameraScriptSettings_t* settings) {
    f32 newTime = settings->fCamTime / settings->fInterpTime;

    if (settings->bSmoothBlend || newTime > 0.5f) {
        newTime = 1.0f - (0.5f * cosf(PI * newTime) + 0.5f);
    }
    return newTime;
}

// CAMINTERP_PERCENT_OF_FLIGHT: as CamScript_LerpCameras, but the share is how much of its flight the ball has
// covered (CamScript_EstimateBallFlightPercent) over the script's fInterpTime, kept to 0..1 and never going
// back (fBlendShare).
static void CamScript_LerpPercentOfFlightCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                                 CameraScriptSettings_t* settings, f32* origPos,
                                                 f32 timeStep) {
    f32 lerpVector[4];
    f32 posAlongLerpVector[4];
    CameraChainLink* script = settings->pShot;
    CameraChainLink* nextScript = settings->pNextShot;
    f32 timeParam = CamScript_EstimateBallFlightPercent(ePlayerID, settings) / settings->fInterpTime;
    f32 fieldOfView;
    f32 dof;
    f32 blur;
    f32 shake;

    if (timeParam < 0.0f) {
        timeParam = 0.0f;
    } else if (timeParam > 1.0f) {
        timeParam = 1.0f;
    }
    if (timeParam < settings->fBlendShare) {
        timeParam = settings->fBlendShare;
    }
    settings->fBlendShare = timeParam;
    LLMath_Subtract3(settings->vNextCamPos, settings->vCamPos, lerpVector);
    Vec3_Scale(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vCamPos, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, cameraOrigin);
    CamScript_GetLookAtPoint(script, ePlayerID, settings->vLookAt, settings->vCamPos, settings, origPos,
                             timeStep);
    CamScript_GetLookAtPoint(nextScript, ePlayerID, settings->vNextLookAt, settings->vNextCamPos, settings,
                             origPos, timeStep);
    LLMath_Subtract3(settings->vNextLookAt, settings->vLookAt, lerpVector);
    Vec3_Scale(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vLookAt, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, lookAt);
    fieldOfView = timeParam * (nextScript->fFovStart - script->fFovStart) + script->fFovStart;
    fieldOfView += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(settings->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[1])),
                fieldOfView);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                fieldOfView);
    }
    dof = timeParam * (nextScript->fDepthOfField - script->fDepthOfField) + script->fDepthOfField;
    dof += GameEffects_DepthOfFieldChange(dof);
    DF_SetAmount(ePlayerID, dof);
    blur = timeParam * (nextScript->fBlur - script->fBlur) + script->fBlur;
    shake = timeParam * (nextScript->fScreenShake - script->fScreenShake) + script->fScreenShake;
    if (blur > 0.0f || shake > 0.0f) {
        if (CamScript_IsSecondViewShot(script)) {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[1], shake, blur);
        } else {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[0], shake, blur);
        }
    }
    settings->fRoll = timeParam * (nextScript->fRoll - script->fRoll) + script->fRoll;
}

// CAMINTERP_PERCENT_TO_PIN: as CamScript_LerpPercentOfFlightCameras, with the share of the way to the pin
// the ball has covered (CamScript_GetBallToPinPercent).
static void CamScript_LerpPercentToPinCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                              CameraScriptSettings_t* settings, f32* origPos, f32 timeStep) {
    f32 lerpVector[4];
    f32 posAlongLerpVector[4];
    CameraChainLink* script = settings->pShot;
    CameraChainLink* nextScript = settings->pNextShot;
    f32 timeParam = CamScript_GetBallToPinPercent(ePlayerID, settings) / settings->fInterpTime;
    f32 fieldOfView;
    f32 dof;
    f32 blur;
    f32 shake;

    if (timeParam < 0.0f) {
        timeParam = 0.0f;
    } else if (timeParam > 1.0f) {
        timeParam = 1.0f;
    }
    if (timeParam < settings->fBlendShare) {
        timeParam = settings->fBlendShare;
    }
    settings->fBlendShare = timeParam;
    LLMath_Subtract3(settings->vNextCamPos, settings->vCamPos, lerpVector);
    Vec3_Scale(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vCamPos, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, cameraOrigin);
    CamScript_GetLookAtPoint(script, ePlayerID, settings->vLookAt, settings->vCamPos, settings, origPos,
                             timeStep);
    CamScript_GetLookAtPoint(nextScript, ePlayerID, settings->vNextLookAt, settings->vNextCamPos, settings,
                             origPos, timeStep);
    LLMath_Subtract3(settings->vNextLookAt, settings->vLookAt, lerpVector);
    Vec3_Scale(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vLookAt, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, lookAt);
    fieldOfView = timeParam * (nextScript->fFovStart - script->fFovStart) + script->fFovStart;
    fieldOfView += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(settings->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[1])),
                fieldOfView);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                fieldOfView);
    }
    dof = timeParam * (nextScript->fDepthOfField - script->fDepthOfField) + script->fDepthOfField;
    dof += GameEffects_DepthOfFieldChange(dof);
    DF_SetAmount(ePlayerID, dof);
    blur = timeParam * (nextScript->fBlur - script->fBlur) + script->fBlur;
    shake = timeParam * (nextScript->fScreenShake - script->fScreenShake) + script->fScreenShake;
    if (blur > 0.0f || shake > 0.0f) {
        if (CamScript_IsSecondViewShot(script)) {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[1], shake, blur);
        } else {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[0], shake, blur);
        }
    }
    settings->fRoll = timeParam * (nextScript->fRoll - script->fRoll) + script->fRoll;
}

// CAMINTERP_LERP_FIXED_TARGET: the camera moves on a straight line from the current shot's position to the
// next one's, while its view direction turns from the one shot's to the other's. The distance to the point
// looked at goes from the one shot's to the other's, each measured from the shot's position this frame to
// its point of the frame before.
static void CamScript_LerpFixedTargetCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                             CameraScriptSettings_t* settings, f32* origPos, f32 timeStep) {
    f32 camToLook1[4];
    f32 camToLook2[4];
    f32 vLookToCam1[4];
    f32 vLookToCam2[4];
    f32 lerpVector[4];
    f32 posAlongLerpVector[4];
    f32 rotationAxis[4];
    f32 rotationQuat[4];
    CameraChainLink* script = settings->pShot;
    CameraChainLink* nextScript = settings->pNextShot;
    f32 timeParam = CameraScript_GetSmoothTimeParam(settings);
    f32 fDot;
    f32 rotAngle;
    f32 distToLook1;
    f32 distToLook2;
    f32 fieldOfView;
    f32 dof;
    f32 blur;
    f32 shake;

    LLMath_Subtract3(settings->vNextCamPos, settings->vCamPos, lerpVector);
    Vec3_Scale(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vCamPos, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, cameraOrigin);
    LLMath_Subtract3(settings->vCamPos, settings->vLookAt, vLookToCam1);
    CamScript_GetLookAtPoint(script, ePlayerID, settings->vLookAt, settings->vCamPos, settings, origPos,
                             timeStep);
    LLMath_Subtract3(settings->vLookAt, settings->vCamPos, camToLook1);
    if (0.0f != camToLook1[0] || 0.0f != camToLook1[1] || 0.0f != camToLook1[2]) {
        LLMath_Normalize3(camToLook1, camToLook1);
    }
    LLMath_Subtract3(settings->vNextCamPos, settings->vNextLookAt, vLookToCam2);
    CamScript_GetLookAtPoint(nextScript, ePlayerID, settings->vNextLookAt, settings->vNextCamPos, settings,
                             origPos, timeStep);
    LLMath_Subtract3(settings->vNextLookAt, settings->vNextCamPos, camToLook2);
    if (0.0f != camToLook2[0] || 0.0f != camToLook2[1] || 0.0f != camToLook2[2]) {
        LLMath_Normalize3(camToLook2, camToLook2);
    }
    fDot = LLMath_DotProduct3(camToLook1, camToLook2) < -1.0f ? -1.0f
         : (LLMath_DotProduct3(camToLook1, camToLook2) > 1.0f ? 1.0f
            : LLMath_DotProduct3(camToLook1, camToLook2));
    rotAngle = acosf(fDot);
    rotAngle *= timeParam;
    vec4flt_CrossProduct(camToLook1, camToLook2, rotationAxis);
    if (0.0f != rotationAxis[0] || 0.0f != rotationAxis[1] || 0.0f != rotationAxis[2]) {
        LLMath_Normalize3(rotationAxis, rotationAxis);
    }
    Vec3_Scale(rotAngle, rotationAxis, rotationAxis);
    Quat_BuildFromVector(rotationAxis, rotationQuat);
    camToLook1[3] = 0.0f;
    Quat_RotateVector(rotationQuat, camToLook1, lookAt);
    if (0.0f != lookAt[0] || 0.0f != lookAt[1] || 0.0f != lookAt[2]) {
        LLMath_Normalize3(lookAt, lookAt);
    }
    distToLook1 = Math_Sqrt(LLMath_LengthSquared3(vLookToCam1));
    distToLook2 = Math_Sqrt(LLMath_LengthSquared3(vLookToCam2));
    Vec3_Scale(timeParam * (distToLook2 - distToLook1) + distToLook1, lookAt, lookAt);
    LLMath_Add3(cameraOrigin, lookAt, lookAt);
    fieldOfView = timeParam * (nextScript->fFovStart - script->fFovStart) + script->fFovStart;
    fieldOfView += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(settings->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[1])),
                fieldOfView);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                fieldOfView);
    }
    dof = timeParam * (nextScript->fDepthOfField - script->fDepthOfField) + script->fDepthOfField;
    dof += GameEffects_DepthOfFieldChange(dof);
    DF_SetAmount(ePlayerID, dof);
    blur = timeParam * (nextScript->fBlur - script->fBlur) + script->fBlur;
    shake = timeParam * (nextScript->fScreenShake - script->fScreenShake) + script->fScreenShake;
    if (blur > 0.0f || shake > 0.0f) {
        if (CamScript_IsSecondViewShot(script)) {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[1], shake, blur);
        } else {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[0], shake, blur);
        }
    }
    settings->fRoll = timeParam * (nextScript->fRoll - script->fRoll) + script->fRoll;
}

// CAMINTERP_SWING_TO_BALL_FLIGHT: the camera moves on a straight line between the two shots' positions. The
// point it looks at starts at the current shot's and is moved by the blend's share of the way to the next
// shot's, measured from the point as far along the view as the ball is from the camera on the level.
static void CamScript_LerpSwingToBallFlightCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                                   CameraScriptSettings_t* settings, f32* origPos,
                                                   f32 timeStep) {
    f32 camToLook1[4];
    f32 vLookToCam1[4];
    f32 lerpVector[4];
    f32 posAlongLerpVector[4];
    f32 vCamToBall[4];
    CameraChainLink* script = settings->pShot;
    CameraChainLink* nextScript = settings->pNextShot;
    f32 timeParam = CameraScript_GetSmoothTimeParam(settings);
    f32 fieldOfView;
    f32 dof;
    f32 blur;
    f32 shake;

    LLMath_Subtract3(settings->vNextCamPos, settings->vCamPos, lerpVector);
    Vec3_Scale(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vCamPos, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, cameraOrigin);
    LLMath_Subtract3(settings->vCamPos, settings->vLookAt, vLookToCam1);  // not read
    CamScript_GetLookAtPoint(script, ePlayerID, settings->vLookAt, settings->vCamPos, settings, origPos,
                             timeStep);
    LLMath_Subtract3(settings->vLookAt, settings->vCamPos, camToLook1);
    if (0.0f != camToLook1[0] || 0.0f != camToLook1[1] || 0.0f != camToLook1[2]) {
        LLMath_Normalize3(camToLook1, camToLook1);
    }
    LLMath_Subtract3(gPlayers[ePlayerID].ball.vPos, settings->vCamPos, vCamToBall);
    vCamToBall[1] = 0.0f;
    Vec3_Scale(Math_Sqrt(LLMath_LengthSquared3(vCamToBall)), camToLook1, camToLook1);
    LLMath_Add3(camToLook1, settings->vCamPos, camToLook1);
    CamScript_GetLookAtPoint(nextScript, ePlayerID, settings->vNextLookAt, settings->vNextCamPos, settings,
                             origPos, timeStep);
    LLMath_Subtract3(settings->vNextLookAt, camToLook1, lerpVector);
    Vec3_Scale(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vLookAt, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, lookAt);
    fieldOfView = timeParam * (nextScript->fFovStart - script->fFovStart) + script->fFovStart;
    fieldOfView += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(settings->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[1])),
                fieldOfView);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                fieldOfView);
    }
    dof = timeParam * (nextScript->fDepthOfField - script->fDepthOfField) + script->fDepthOfField;
    dof += GameEffects_DepthOfFieldChange(dof);
    DF_SetAmount(ePlayerID, dof);
    blur = timeParam * (nextScript->fBlur - script->fBlur) + script->fBlur;
    shake = timeParam * (nextScript->fScreenShake - script->fScreenShake) + script->fScreenShake;
    if (blur > 0.0f || shake > 0.0f) {
        if (CamScript_IsSecondViewShot(script)) {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[1], shake, blur);
        } else {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[0], shake, blur);
        }
    }
    settings->fRoll = timeParam * (nextScript->fRoll - script->fRoll) + script->fRoll;
}

// CAMINTERP_SPLINE, which a fly-by's shots use: the camera's position and its look angles (a fly-by's
// vLook) follow splines through the current and next shots (CamScript_SplineCamerasByPositionAndLook), bent
// by the shots before and after the two; a missing one's place is taken by its neighbor. The field of view
// goes straight from the one shot's to the other's.
static void CamScript_SplineCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                    CameraScriptSettings_t* settings, f32* origPos, f32 timeStep) {
    f32 pos0[4];
    f32 pos1[4];
    f32 pos2[4];
    f32 pos3[4];
    f32 look0[4];
    f32 look1[4];
    f32 look2[4];
    f32 look3[4];
    f32 finalFOV;
    f32 dof;
    f32 blur;
    f32 shake;
    f32 param = settings->fCamTime / settings->fInterpTime;
    CameraChainLink* script = settings->pShot;
    CameraChainLink* nextLink = settings->pNextShot;

    vec4flt_Copy3(settings->vCamPos, pos1);
    vec4flt_Copy3(settings->vNextCamPos, pos2);
    if (script->pPrev == NULL) {
        vec4flt_Copy3(settings->vCamPos, pos0);
    } else {
        vec4flt_Copy3(script->pPrev->vPos, pos0);
    }
    if (nextLink->pNext == NULL) {
        vec4flt_Copy3(settings->vNextCamPos, pos3);
    } else {
        vec4flt_Copy3(nextLink->pNext->vPos, pos3);
    }
    vec4flt_Copy3(lookAt, look1);
    CamScript_GetLookAtPoint(script, ePlayerID, look1, settings->vCamPos, settings, origPos, timeStep);
    vec4flt_Copy3(lookAt, look2);
    CamScript_GetLookAtPoint(nextLink, ePlayerID, look2, settings->vNextCamPos, settings, origPos, timeStep);
    if (script->pPrev == NULL) {
        vec4flt_Copy3(look1, look0);
    } else {
        vec4flt_Copy3(lookAt, look0);
        CamScript_GetLookAtPoint(script->pPrev, ePlayerID, look0, cameraOrigin, settings, origPos, timeStep);
    }
    if (nextLink->pNext == NULL) {
        vec4flt_Copy3(look2, look3);
    } else {
        vec4flt_Copy3(lookAt, look3);
        CamScript_GetLookAtPoint(nextLink->pNext, ePlayerID, look3, cameraOrigin, settings, origPos,
                                 timeStep);
    }
    CamScript_SplineCamerasByPositionAndLook(pos0, pos1, pos2, pos3, look0, look1, look2, look3,
                                             cameraOrigin, lookAt, &finalFOV, script->fFovStart,
                                             nextLink->fFovStart, param);
    finalFOV += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(settings->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[1])),
                finalFOV);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                finalFOV);
    }
    dof = param * (nextLink->fDepthOfField - script->fDepthOfField) + script->fDepthOfField;
    dof += GameEffects_DepthOfFieldChange(dof);
    DF_SetAmount(ePlayerID, dof);
    blur = param * (nextLink->fBlur - script->fBlur) + script->fBlur;
    shake = param * (nextLink->fScreenShake - script->fScreenShake) + script->fScreenShake;
    if (blur > 0.0f || shake > 0.0f) {
        if (CamScript_IsSecondViewShot(script)) {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[1], shake, blur);
        } else {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[0], shake, blur);
        }
    }
    settings->fRoll = param * (nextLink->fRoll - script->fRoll) + script->fRoll;
}

// CAMINTERP_ARC, CAMINTERP_ARC_ANGLE_UP and CAMINTERP_ARC_ANGLE_DOWN: the point looked at moves on a straight
// line between the two shots' and the camera swings round it from the one position to the other, the way
// round picked on the blend's first frame (CamScript_PickArcDirection).
static void CamScript_ArcCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                 CameraScriptSettings_t* settings, f32* origPos, f32 timeStep) {
    f32 lerpVector[4];
    f32 posAlongLerpVector[4];
    CameraChainLink* script = settings->pShot;
    CameraChainLink* nextScript = settings->pNextShot;
    f32 timeParam = CameraScript_GetSmoothTimeParam(settings);
    f32 fieldOfView;
    f32 dof;
    f32 blur;
    f32 shake;

    CamScript_GetLookAtPoint(script, ePlayerID, settings->vLookAt, settings->vCamPos, settings, origPos,
                             timeStep);
    CamScript_GetLookAtPoint(nextScript, ePlayerID, settings->vNextLookAt, settings->vNextCamPos, settings,
                             origPos, timeStep);
    LLMath_Subtract3(settings->vNextLookAt, settings->vLookAt, lerpVector);
    Vec3_Scale(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vLookAt, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, lookAt);
    if (0.0f == settings->fCamTime) {
        CamScript_PickArcDirection(settings, lookAt, ePlayerID, origPos, timeStep);
    }
    CamUtils_vCalcArcPosition(settings->vCamPos, settings->vNextCamPos, lookAt, settings->nArcDir,
                              cameraOrigin, timeParam);
    fieldOfView = timeParam * (nextScript->fFovStart - script->fFovStart) + script->fFovStart;
    fieldOfView += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(settings->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[1])),
                fieldOfView);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                fieldOfView);
    }
    dof = timeParam * (nextScript->fDepthOfField - script->fDepthOfField) + script->fDepthOfField;
    dof += GameEffects_DepthOfFieldChange(dof);
    DF_SetAmount(ePlayerID, dof);
    blur = timeParam * (nextScript->fBlur - script->fBlur) + script->fBlur;
    shake = timeParam * (nextScript->fScreenShake - script->fScreenShake) + script->fScreenShake;
    if (blur > 0.0f || shake > 0.0f) {
        if (CamScript_IsSecondViewShot(script)) {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[1], shake, blur);
        } else {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[0], shake, blur);
        }
    }
    settings->fRoll = timeParam * (nextScript->fRoll - script->fRoll) + script->fRoll;
}

// CAMINTERP_CIRCLE: the camera goes a full turn round the point looked at: to the next shot's position by
// the blend's middle, then on round the other side to where it started. The point looked at goes to the
// next shot's and comes back. The roll does not come back: it goes on to twice the way.
static void CamScript_CircleCameras(int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                    CameraScriptSettings_t* settings, f32* origPos, f32 timeStep) {
    f32 lerpVector[4];
    f32 posAlongLerpVector[4];
    CameraChainLink* script = settings->pShot;
    CameraChainLink* nextLink = settings->pNextShot;
    f32 timeParam = CameraScript_GetSmoothTimeParam(settings);
    f32 fieldOfView;
    f32 dof;
    f32 blur;
    f32 halfwayTimeParam;
    f32 shake;

    timeParam *= 2.0f;
    if (timeParam > 1.0f) {
        halfwayTimeParam = 1.0f - (timeParam - 1.0f);
    } else {
        halfwayTimeParam = timeParam;
    }
    CamScript_GetLookAtPoint(script, ePlayerID, settings->vLookAt, settings->vCamPos, settings, origPos,
                             timeStep);
    CamScript_GetLookAtPoint(nextLink, ePlayerID, settings->vNextLookAt, settings->vNextCamPos, settings,
                             origPos, timeStep);
    LLMath_Subtract3(settings->vNextLookAt, settings->vLookAt, lerpVector);
    Vec3_Scale(halfwayTimeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vLookAt, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, lookAt);
    if (timeParam < 1.0f) {
        settings->nArcDir = CAMERA_ARC_ANGLE_DOWN;
    } else {
        settings->nArcDir = CAMERA_ARC_ANGLE_UP;
    }
    CamUtils_vCalcArcPosition(settings->vCamPos, settings->vNextCamPos, lookAt, settings->nArcDir,
                              cameraOrigin, halfwayTimeParam);
    fieldOfView = halfwayTimeParam * (nextLink->fFovStart - script->fFovStart) + script->fFovStart;
    fieldOfView += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(settings->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[1])),
                fieldOfView);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
                fieldOfView);
    }
    dof = halfwayTimeParam * (nextLink->fDepthOfField - script->fDepthOfField) + script->fDepthOfField;
    dof += GameEffects_DepthOfFieldChange(dof);
    DF_SetAmount(ePlayerID, dof);
    blur = halfwayTimeParam * (nextLink->fBlur - script->fBlur) + script->fBlur;
    shake = halfwayTimeParam * (nextLink->fScreenShake - script->fScreenShake) + script->fScreenShake;
    if (blur > 0.0f || shake > 0.0f) {
        if (CamScript_IsSecondViewShot(script)) {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[1], shake, blur);
        } else {
            PostFx_SetBlur(1, gPlayers[ePlayerID].viewControllerID[0], shake, blur);
        }
    }
    settings->fRoll = timeParam * (nextLink->fRoll - script->fRoll) + script->fRoll;
}

// Picks which way round an arced move swings (nArcDir). CAMINTERP_ARC_ANGLE_DOWN and CAMINTERP_ARC_ANGLE_UP
// name it, the other way round for a left-handed golfer. Otherwise it is the one way whose halfway point is
// in bounds, or CAMERA_ARC_EITHER_WAY when both or neither are. endPos1OOB and endPos2OOB are set when the
// point is in bounds.
static void CamScript_PickArcDirection(CameraScriptSettings_t* settings, f32* lookAt, int ePlayerID,
                                       f32* origPos, f32 timeStep) {
    f32 endPos1[4];
    f32 endPos2[4];
    f32 look1[4];
    f32 look2[4];
    f32 midLook[4];
    f32 lerpVector[4];
    f32 posAlongLerpVector[4];
    u8 endPos1OOB;
    u8 endPos2OOB;

    if (settings->nInterpType == CAMINTERP_ARC_ANGLE_DOWN) {
        if (CameraScript_FlipCameraForLefty(ePlayerID, NULL)) {
            settings->nArcDir = CAMERA_ARC_ANGLE_UP;
        } else {
            settings->nArcDir = CAMERA_ARC_ANGLE_DOWN;
        }
    } else if (settings->nInterpType == CAMINTERP_ARC_ANGLE_UP) {
        if (CameraScript_FlipCameraForLefty(ePlayerID, NULL)) {
            settings->nArcDir = CAMERA_ARC_ANGLE_DOWN;
        } else {
            settings->nArcDir = CAMERA_ARC_ANGLE_UP;
        }
    } else {
        vec4flt_Copy3(lookAt, look1);
        CamScript_GetLookAtPoint(settings->pShot, ePlayerID, look1, settings->vCamPos, settings, origPos,
                                 timeStep);
        vec4flt_Copy3(lookAt, look2);
        CamScript_GetLookAtPoint(settings->pNextShot, ePlayerID, look2, settings->vNextCamPos, settings,
                                 origPos, timeStep);
        LLMath_Subtract3(look2, look1, lerpVector);
        Vec3_Scale(0.5f, lerpVector, posAlongLerpVector);
        LLMath_Add3(posAlongLerpVector, look1, posAlongLerpVector);
        vec4flt_Copy3(posAlongLerpVector, midLook);
        settings->nArcDir = CAMERA_ARC_ANGLE_DOWN;
        CamUtils_vCalcArcPosition(settings->vCamPos, settings->vNextCamPos, midLook, CAMERA_ARC_ANGLE_DOWN,
                                  endPos1, 0.5f);
        settings->nArcDir = CAMERA_ARC_ANGLE_UP;
        CamUtils_vCalcArcPosition(settings->vCamPos, settings->vNextCamPos, midLook, CAMERA_ARC_ANGLE_UP,
                                  endPos2, 0.5f);
        endPos1OOB = Ter_PointInOOBNetwork(endPos1);
        endPos2OOB = Ter_PointInOOBNetwork(endPos2);
        if (!endPos1OOB) {
            if (!endPos2OOB) {
                settings->nArcDir = CAMERA_ARC_EITHER_WAY;
            } else {
                settings->nArcDir = CAMERA_ARC_ANGLE_UP;
            }
        } else if (!endPos2OOB) {
            settings->nArcDir = CAMERA_ARC_ANGLE_DOWN;
        } else {
            settings->nArcDir = CAMERA_ARC_EITHER_WAY;
        }
    }
}

// Moves lookAt to the point a shot's camera at position looks at (nLookAtKind, a CameraTracking_e). On the
// shot's first frame (CameraScript_SnapToScript) the point is set outright; after that the trailed kinds
// ease towards it. Most points are raised by the shot's fLookUpOffset and moved fLookSideOffset sideways,
// the other way for the ball's spot and the golfer's points with a left-handed golfer
// (CameraScript_FlipCameraForLefty). The shoulder shake of the last frame is taken off first, and this
// frame's added last.
static void CamScript_GetLookAtPoint(CameraChainLink* link, int ePlayerID, f32* lookAt, f32* position,
                                     CameraScriptSettings_t* settings, f32* origPos, f32 timeStep) {
    f32 ballPosition[4];
    f32 camToDest[4];
    f32 leftFootPos[4];
    f32 rightFootPos[4];
    f32 footCenterPos[4];
    f32 waistPos[4];
    f32 headPos[4];
    f32 xzVelocity[4];
    f32 targetPos[4];
    f32 shake[4];
    f32 yDist;
    f32 xzDist;
    f32 heightDiff;
    TGD_TerrainInfo* pTerrainGameData;
    int nPin;
    int currentTee;

    if (!CameraScript_SnapToScript(settings, link)) {
        CameraScript_CalculateShoulderShake(link, shake, settings->fPrevScriptTime, link->fShakeSpeed);
        LLMath_Subtract3(lookAt, shake, lookAt);
    }
    switch (link->nLookAtKind) {
    case CAMPOINT_BALL:
        if ((s8)GOLFERSTATE_GetCurrentState(ePlayerID) == GS_REMOVE_BALL) {
            pTerrainGameData = Ter_GetTGD();
            nPin = Game_CurrentPinSet();
            vec4flt_Copy3(&pTerrainGameData->pin[nPin].x, lookAt);
        } else if (CameraScript_SnapToScript(settings, link)) {
            DynamicCam_GetSmoothBallLocation(settings, link, ePlayerID, ballPosition, 0);
            if (settings->bFairwayFix) {
                // the camera looks down no steeper than 1 in 5 at a ball far enough away
                LLMath_Subtract3(ballPosition, position, camToDest);
                yDist = camToDest[1];
                camToDest[1] = 0.0f;
                xzDist = Math_Sqrt(LLMath_LengthSquared3(camToDest));
                if (yDist / xzDist < -0.2f && xzDist > gpCamTuning->fSteepAimMinDist) {
                    ballPosition[1] = position[1] - 0.2f * xzDist;
                }
            }
            vec4flt_Copy3(ballPosition, lookAt);
            lookAt[1] = CameraScript_GetBallHeightWithMaxHeight(ePlayerID, settings, ballPosition, position,
                                                                link);
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
            settings->fLagAngle = gpCamTuning->fBallLagAngle;
        } else {
            CameraScript_LagBallFlight(ePlayerID, lookAt, position, link, settings, origPos, timeStep);
        }
        break;
    case CAMPOINT_BALL_AHEAD:
        vec4flt_Copy3(gPlayers[ePlayerID].ball.vVel, xzVelocity);
        xzVelocity[1] = 0.0f;
        Vec3_Scale(link->fLookSideOffset, xzVelocity, xzVelocity);
        xzVelocity[1] = link->fLookUpOffset * gPlayers[ePlayerID].ball.vVel[1];
        LLMath_Add3(gPlayers[ePlayerID].ball.vPos, xzVelocity, targetPos);
        if (CameraScript_SnapToScript(settings, link)) {
            vec4flt_Copy3(targetPos, lookAt);
        } else {
            CameraScript_LagTargetPoint(ePlayerID, lookAt, position, targetPos, link, settings, timeStep,
                                        gpCamTuning->fBallLagAngle);
        }
        CameraScript_KeepPointInView(ePlayerID, position, lookAt, gPlayers[ePlayerID].ball.vPos, settings,
                                     gpCamTuning->fBallLagAngle);
        break;
    case CAMPOINT_BALL_EXACT:
        vec4flt_Copy3(gPlayers[ePlayerID].ball.vPos, lookAt);
        break;
    case CAMPOINT_BALL_GROUND:
        if (CameraScript_SnapToScript(settings, link)) {
            vec4flt_Copy3(gPlayers[ePlayerID].ball.vPos, lookAt);
            lookAt[1] -= gPlayers[ePlayerID].ball.fHeight;
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        } else if (GameEffects_BallUpdatesThisFrame(ePlayerID) != 0) {
            vec4flt_Copy3(gPlayers[ePlayerID].ball.vPos, ballPosition);
            ballPosition[1] -= gPlayers[ePlayerID].ball.fHeight;
            CameraScript_OffsetLookVector(ballPosition, position, link->fLookUpOffset, link->fLookSideOffset);
            heightDiff = ballPosition[1] - lookAt[1];
            heightDiff *= gpCamTuning->fGroundLookHeightShare;
            lookAt[0] = ballPosition[0];
            lookAt[1] += heightDiff;
            lookAt[2] = ballPosition[2];
            CameraScript_KeepPointInView(ePlayerID, position, lookAt, lookAt, settings,
                                         gpCamTuning->fBallLagAngle);
        }
        break;
    case CAMPOINT_BALL_SPOT:
        vec4flt_Copy3(gPlayers[ePlayerID].Pos, lookAt);
        if (CameraScript_FlipCameraForLefty(ePlayerID, link)) {
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, -link->fLookSideOffset);
        } else {
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        }
        break;
    case CAMPOINT_GOLFER_FEET:
        Character_GetBonePos(gPlayers[ePlayerID].pCharacterAnim, SKEL_BONE_RANKL, rightFootPos);
        Character_GetBonePos(gPlayers[ePlayerID].pCharacterAnim, SKEL_BONE_LANKL, leftFootPos);
        LLMath_Add3(rightFootPos, leftFootPos, footCenterPos);
        Vec3_Scale(0.5f, footCenterPos, footCenterPos);
        vec4flt_Copy3(footCenterPos, lookAt);
        if (CameraScript_FlipCameraForLefty(ePlayerID, link)) {
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, -link->fLookSideOffset);
        } else {
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        }
        break;
    case CAMPOINT_GOLFER_FEET_LAGGED:
        Character_GetBonePos(gPlayers[ePlayerID].pCharacterAnim, SKEL_BONE_RANKL, rightFootPos);
        Character_GetBonePos(gPlayers[ePlayerID].pCharacterAnim, SKEL_BONE_LANKL, leftFootPos);
        LLMath_Add3(rightFootPos, leftFootPos, footCenterPos);
        Vec3_Scale(0.5f, footCenterPos, footCenterPos);
        if (CameraScript_SnapToScript(settings, link)) {
            vec4flt_Copy3(footCenterPos, lookAt);
            if (CameraScript_FlipCameraForLefty(ePlayerID, link)) {
                CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, -link->fLookSideOffset);
            } else {
                CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
            }
        } else {
            CameraScript_LagTargetPoint(ePlayerID, lookAt, position, footCenterPos, link, settings, timeStep,
                                        gpCamTuning->fGolferLagAngle);
        }
        break;
    case CAMPOINT_GOLFER_WAIST:
        Character_GetBonePos(gPlayers[ePlayerID].pCharacterAnim, 1, waistPos);
        vec4flt_Copy3(waistPos, lookAt);
        if (CameraScript_FlipCameraForLefty(ePlayerID, link)) {
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, -link->fLookSideOffset);
        } else {
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        }
        break;
    case CAMPOINT_GOLFER_WAIST_LAGGED:
        Character_GetBonePos(gPlayers[ePlayerID].pCharacterAnim, 1, waistPos);
        if (CameraScript_SnapToScript(settings, link)) {
            vec4flt_Copy3(waistPos, lookAt);
            if (CameraScript_FlipCameraForLefty(ePlayerID, link)) {
                CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, -link->fLookSideOffset);
            } else {
                CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
            }
        } else {
            CameraScript_LagTargetPoint(ePlayerID, lookAt, position, waistPos, link, settings, timeStep,
                                        gpCamTuning->fGolferLagAngle);
        }
        break;
    case CAMPOINT_GOLFER_HEAD:
        Character_GetBonePos(gPlayers[ePlayerID].pCharacterAnim, 10, headPos);
        vec4flt_Copy3(headPos, lookAt);
        if (CameraScript_FlipCameraForLefty(ePlayerID, link)) {
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, -link->fLookSideOffset);
        } else {
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        }
        break;
    case CAMPOINT_GOLFER_HEAD_LAGGED:
        Character_GetBonePos(gPlayers[ePlayerID].pCharacterAnim, 10, headPos);
        if (CameraScript_SnapToScript(settings, link)) {
            vec4flt_Copy3(headPos, lookAt);
            if (CameraScript_FlipCameraForLefty(ePlayerID, link)) {
                CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, -link->fLookSideOffset);
            } else {
                CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
            }
        } else {
            CameraScript_LagTargetPoint(ePlayerID, lookAt, position, headPos, link, settings, timeStep,
                                        gpCamTuning->fGolferLagAngle);
        }
        break;
    case CAMPOINT_PIN:
        nPin = Game_CurrentPinSet();
        pTerrainGameData = Ter_GetTGD();
        vec4flt_Copy3(&pTerrainGameData->pin[nPin].x, lookAt);
        CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        break;
    case CAMPOINT_TEE:
        currentTee = gSession.nTeeSet[ePlayerID];
        pTerrainGameData = Ter_GetTGD();
        vec4flt_Copy3(&pTerrainGameData->tee[currentTee].x, lookAt);
        CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        break;
    case CAMPOINT_AIM:
        if (CameraScript_SnapToScript(settings, link) || settings->pNextShot != NULL) {
            vec4flt_Copy3(gPlayers[ePlayerID].bouncePos, lookAt);
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        } else {
            CameraScript_LagAimMarker(ePlayerID, lookAt, position, link, 1, 0, gpCamTuning->fAimMarkerLag,
                                      0.0f, gpCamTuning->fAimMarkerHeightShare);
        }
        break;
    case CAMPOINT_BALL_LEVEL:
        DynamicCam_GetSmoothBallLocation(settings, link, ePlayerID, lookAt, 0);
        lookAt[1] = position[1];
        CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        break;
    case CAMPOINT_SHOT_TARGET:
    case CAMPOINT_SHOT_POINT:
        vec4flt_Copy3(link->vLook, lookAt);
        CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        break;
    }
    CameraScript_SnapToScript(settings, link);    // its answer is not used
    CameraScript_CalculateShoulderShake(link, shake, settings->fScriptTime, link->fShakeSpeed);
    LLMath_Add3(lookAt, shake, lookAt);
}

// The shot's shoulder shake at scriptTime: an offset mixed from cosines of unrelated rates, scaled by the
// shot's fShakeAmount over the tuning's fShoulderShakeScale; none when the shot has no fShakeAmount.
// scriptSpeed sets its pace, 0.1 at least.
static void CameraScript_CalculateShoulderShake(CameraChainLink* script, f32* shake, f32 scriptTime,
                                                f32 scriptSpeed) {
    f32 smoothRandX;
    f32 smoothRandY;
    f32 time;
    f32 smoothRandZ;

    if (script->fShakeAmount > 0.0f) {
        if (scriptSpeed < 0.1f) {
            time = 0.1f * scriptTime;
        } else {
            time = scriptTime * scriptSpeed;
        }
        smoothRandX = (cosf(5.0f * time) + cosf(7.0f * time / 3.0f) + cosf(time / 5.0f) + 3.0f) / 6.0f;
        smoothRandY = (smoothRandX + cosf(9.0f * time)) / 2.0f;
        smoothRandZ = (smoothRandY + cosf(11.0f * time)) / 2.0f;
        smoothRandX -= 0.5f;
        smoothRandY -= 0.5f;
        smoothRandZ -= 0.5f;
        shake[0] = smoothRandX * (script->fShakeAmount / gpCamTuning->fShoulderShakeScale);
        shake[1] = smoothRandY * (script->fShakeAmount / gpCamTuning->fShoulderShakeScale);
        shake[2] = smoothRandZ * (script->fShakeAmount / gpCamTuning->fShoulderShakeScale);
        shake[3] = 0.0f;
    } else {
        shake[0] = 0.0f;
        shake[1] = 0.0f;
        shake[2] = 0.0f;
        shake[3] = 0.0f;
    }
}

// Turns lookAt round the camera towards the aim marker (Player.bouncePos, moved by the shot's look offsets
// when there is a shot), by the angle between them over lagAmount frames' worth; its level distance is the
// marker's at once, its height goes heightLagAmount of the way. With adjustForHeight a marker too near for
// the camera's height over it (the tuning's fAimMarkerMinDist) is pushed out; with keepFlat one farther
// than distFromCamKeepFlat is aimed at no lower than fAimMarkerMaxDrop below the camera. Nothing while
// paused.
void CameraScript_LagAimMarker(int ePlayerID, f32* lookAt, f32* position, CameraChainLink* script,
                               u8 adjustForHeight, u8 keepFlat, f32 lagAmount,
                               f32 distFromCamKeepFlat, f32 heightLagAmount) {
    f32 offsetDest[4];
    f32 posToLook[4];
    f32 posToDest[4];
    f32 lookToDest[4];
    f32 camToDest[4];
    f32 rotationQuat[4];
    f32 rotationAxis[4];
    f32 targetPos[4];
    f32 fLagFrames;
    f32 fLagDivisor;
    f32 posToDestLength;
    f32 origHeight;
    f32 destHeight;
    f32 angleDiff;
    f32 minMarkerDist;
    f32 adjustedHeight;
    f32 camToDestLength;
    f32 distRate;

    fLagFrames = 0.0f;
    if (0.0f != gSession.fFrameTime) {
        fLagFrames = lagAmount * (1.0f / (FRAME_RATE * gSession.fFrameTime));
    }
    fLagDivisor = MAX(1.0f, fLagFrames);
    if (0.0f != fLagDivisor && gSession.nPaused == 0) {
        vec4flt_Copy3(gPlayers[ePlayerID].bouncePos, targetPos);
        origHeight = lookAt[1];
        vec4flt_Copy3(targetPos, offsetDest);
        if (script != NULL) {
            CameraScript_OffsetLookVector(offsetDest, position, script->fLookUpOffset,
                                          script->fLookSideOffset);
        }
        LLMath_Subtract3(offsetDest, position, posToDest);
        minMarkerDist = gpCamTuning->fAimMarkerMinDist;
        distRate = 1.0f / Camera_GetLensFovScale(
                        RC_spGetRenderCtxCamera(
                                ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])));
        minMarkerDist *= distRate;
        minMarkerDist *= -posToDest[1];
        posToDest[1] = 0.0f;
        camToDestLength = Math_Sqrt(LLMath_LengthSquared3(posToDest));
        if (camToDestLength < minMarkerDist && adjustForHeight) {
            if (0.0f != posToDest[0] || 0.0f != posToDest[1] || 0.0f != posToDest[2]) {
                LLMath_Normalize3(posToDest, posToDest);
            }
            Vec3_Scale(minMarkerDist, posToDest, posToDest);
            destHeight = targetPos[1];
            adjustedHeight = (offsetDest[1] - destHeight)
                             * ((f32)Math_Sqrt(LLMath_LengthSquared3(posToDest)) / minMarkerDist)
                             + destHeight;
            posToDest[1] = adjustedHeight - position[1];
            LLMath_Add3(posToDest, position, offsetDest);
        }
        if (keepFlat) {
            LLMath_Subtract3(offsetDest, position, camToDest);
            camToDest[1] = 0.0f;
            if ((f32)Math_Sqrt(LLMath_LengthSquared3(camToDest)) > distFromCamKeepFlat
                && position[1] - offsetDest[1] > gpCamTuning->fAimMarkerMaxDrop) {
                offsetDest[1] = position[1] - gpCamTuning->fAimMarkerMaxDrop;
            }
        }
        LLMath_Subtract3(lookAt, position, posToLook);
        posToLook[1] = 0.0f;
        LLMath_Subtract3(offsetDest, position, posToDest);
        posToDest[1] = 0.0f;
        posToDestLength = Math_Sqrt(LLMath_LengthSquared3(posToDest));
        LLMath_Subtract3(offsetDest, lookAt, lookToDest);  // not read
        if (0.0f != posToLook[0] || 0.0f != posToLook[1] || 0.0f != posToLook[2]) {
            LLMath_Normalize3(posToLook, posToLook);
        }
        if (0.0f != posToDest[0] || 0.0f != posToDest[1] || 0.0f != posToDest[2]) {
            LLMath_Normalize3(posToDest, posToDest);
        }
        angleDiff = acosf(LLMath_DotProduct3(posToLook, posToDest) < -1.0f
                                  ? -1.0f
                                  : (LLMath_DotProduct3(posToLook, posToDest) > 1.0f
                                             ? 1.0f
                                             : LLMath_DotProduct3(posToLook, posToDest)))
                    / fLagDivisor;
        vec4flt_CrossProduct(posToLook, posToDest, rotationAxis);
        if (0.0f != rotationAxis[0] || 0.0f != rotationAxis[1] || 0.0f != rotationAxis[2]) {
            LLMath_Normalize3(rotationAxis, rotationAxis);
        }
        Vec3_Scale(angleDiff, rotationAxis, rotationAxis);
        Quat_BuildFromVector(rotationAxis, rotationQuat);
        posToLook[3] = 0.0f;
        Quat_RotateVector(rotationQuat, posToLook, posToDest);
        if (0.0f != posToDest[0] || 0.0f != posToDest[1] || 0.0f != posToDest[2]) {
            LLMath_Normalize3(posToDest, posToDest);
        }
        Vec3_Scale(posToDestLength, posToDest, posToDest);
        LLMath_Add3(position, posToDest, lookAt);
        lookAt[1] = heightLagAmount * (offsetDest[1] - origHeight) + origHeight;
    }
}

// Moves lookAt after the ball in flight, one step for each update the ball makes this frame. It aims at the
// ball (CameraScript_GetBallHeightWithMaxHeight's height, moved by the shot's look offsets), but during a
// fairway fix looks down no steeper than 1 in 5 at a ball far enough away. Each step goes a share of the
// way that grows with the distance; it is larger while the script is young, smaller just after easing out
// of the default swing camera, and the height moves slower near the ground once the ball is coming down.
// Then CameraScript_KeepPointInView limits how far it trails. origPos is not read.
static void CameraScript_LagBallFlight(int ePlayerID, f32* lookAt, f32* position, CameraChainLink* script,
                                       CameraScriptSettings_t* settings, f32* origPos, f32 timeStep) {
    f32 lookDiff[4];
    f32 ballPosition[4];
    f32 smoothBallPosition[4];
    f32 origLook[4];
    f32 camToDest[4];
    f32 oldToNewBall[4];
    int iBallUpdatesThisFrame;
    int i;
    f32 yCamPos;
    f32 yDist;
    f32 xzDist;
    f32 fLowestLook;
    f32 fLagShare;
    f32 scaleAmount;
    f32 lookLength;
    f32 easeScale;

    vec4flt_Copy3(lookAt, origLook);  // not read
    iBallUpdatesThisFrame = GameEffects_BallUpdatesThisFrame(ePlayerID);
    if (iBallUpdatesThisFrame == 0) return;
    DynamicCam_GetSmoothBallLocation(settings, script, ePlayerID, smoothBallPosition, 0);
    for (i = 0; i < iBallUpdatesThisFrame; i++) {
        LLMath_Subtract3(smoothBallPosition, settings->vLastBallPos, oldToNewBall);
        Vec3_Scale((f32)(i + 1) / (f32)iBallUpdatesThisFrame, oldToNewBall, oldToNewBall);
        LLMath_Add3(settings->vLastBallPos, oldToNewBall, ballPosition);
        ballPosition[1] = CameraScript_GetBallHeightWithMaxHeight(ePlayerID, settings, ballPosition,
                position, script);
        CameraScript_OffsetLookVector(ballPosition, position, script->fLookUpOffset, script->fLookSideOffset);
        if (settings->bFairwayFix) {
            LLMath_Subtract3(ballPosition, position, camToDest);
            yCamPos = position[1];
            if (settings->pShot != NULL) {
                yDist = camToDest[1] + settings->pShot->fMinHeight;
                yCamPos = position[1] - settings->pShot->fMinHeight;
            }
            camToDest[1] = 0.0f;
            xzDist = Math_Sqrt(LLMath_LengthSquared3(camToDest));
            if (0.0f != xzDist && yDist / xzDist < -0.2f) {
                fLowestLook = yCamPos - 0.2f * xzDist;
                if (xzDist > gpCamTuning->fSteepAimMinDist) {
                    ballPosition[1] = fLowestLook;
                } else {
                    ballPosition[1] = ballPosition[1] + xzDist * (fLowestLook - ballPosition[1])
                            / gpCamTuning->fSteepAimMinDist;
                }
            }
        }
        LLMath_Subtract3(ballPosition, lookAt, lookDiff);
        lookLength = Math_Sqrt(LLMath_LengthSquared3(lookDiff));
        scaleAmount = gpCamTuning->fBallLagMaxShare * (lookLength / gpCamTuning->fBallLagFullDist);
        fLagShare = scaleAmount < 0.0f ? 0.0f : (scaleAmount > 1.0f ? 1.0f : scaleAmount);
        if (settings->fScriptTime < gpCamTuning->fScriptEaseInTime) {
            scaleAmount = (f32)Math_Sqrt(settings->fScriptTime / gpCamTuning->fScriptEaseInTime);
            scaleAmount = 1.0f - scaleAmount * (1.0f - fLagShare);
        } else {
            scaleAmount = fLagShare < 0.0f ? 0.0f
                          : (fLagShare > gpCamTuning->fBallLagMaxShare ? gpCamTuning->fBallLagMaxShare
                                                                       : fLagShare);
        }
        if (settings->fCutEaseTime < gpCamTuning->fCutEaseInTime) {
            scaleAmount *= settings->fCutEaseTime / gpCamTuning->fCutEaseInTime;
        }
        if (settings->fCutEaseTime < gpCamTuning->fCutHeightEaseTime) {
            easeScale = powf(settings->fCutEaseTime / gpCamTuning->fCutHeightEaseTime,
                             gpCamTuning->fCutHeightEasePower);
            easeScale *= timeStep / FRAME_TIME;
            lookDiff[1] = easeScale * lookDiff[1];
        }
        if (gPlayers[ePlayerID].ball.bHitTopArc) {
            if (gPlayers[ePlayerID].ball.fHeight <= 0.15f) {
                lookDiff[1] *= gpCamTuning->fBallLagLowShare;
            } else if (!(gPlayers[ePlayerID].ball.fHeight > 10.0f)) {
                lookDiff[1] *= (1.0f - gpCamTuning->fBallLagLowShare)
                        * ((gPlayers[ePlayerID].ball.fHeight - 0.15f) / 10.0f)
                            + gpCamTuning->fBallLagLowShare;
            }
        }
        Vec3_Scale(scaleAmount, lookDiff, lookDiff);
        LLMath_Add3(lookDiff, lookAt, lookAt);
        vec4flt_Copy3(lookAt, origLook);
    }
    if (settings->bFairwayFix) {
        CameraScript_KeepPointInView(ePlayerID, position, lookAt, ballPosition, settings,
                                     gpCamTuning->fBallLagAngle);
    } else {
        CameraScript_KeepPointInView(ePlayerID, position, lookAt, gPlayers[ePlayerID].ball.vPos, settings,
                                     gpCamTuning->fBallLagAngle);
    }
}

// Eases lookAt towards target (moved by the shot's look offsets, sideways the other way for a left-handed
// golfer), on the level and in height apart, slower in height when close. On the first frame of a blend
// into this shot it jumps there. While no blend runs, CameraScript_KeepPointInView limits how far it
// trails. Nothing on a frame without a ball update, unless the script's matrix mode is on.
static void CameraScript_LagTargetPoint(int ePlayerID, f32* lookAt, f32* position, f32* target,
                                        CameraChainLink* script, CameraScriptSettings_t* settings,
                                        f32 timeStep, f32 maxAngle) {
    f32 lookDiff[4];
    f32 targetPosition[4];
    f32 targetToCam[4];
    f32 fFrames;
    f32 lookLength;
    f32 targetToCamDist;
    f32 fHeightDiff;
    f32 scaleAmount;
    f32 fNearDist;

    if (GameEffects_BallUpdatesThisFrame(ePlayerID) != 0 || GolfCamera_IsScriptMatrixModeOn()) {
        vec4flt_Copy3(target, targetPosition);
        if (CameraScript_FlipCameraForLefty(ePlayerID, script)) {
            CameraScript_OffsetLookVector(targetPosition, position, script->fLookUpOffset,
                                          -script->fLookSideOffset);
        } else {
            CameraScript_OffsetLookVector(targetPosition, position, script->fLookUpOffset,
                                          script->fLookSideOffset);
        }
        LLMath_Subtract3(targetPosition, lookAt, lookDiff);
        lookDiff[1] = 0.0f;
        lookLength = Math_Sqrt(LLMath_LengthSquared3(lookDiff));
        fFrames = timeStep / FRAME_TIME;
        scaleAmount = gpCamTuning->fLookLevelShare * fFrames;
        LLMath_Subtract3(targetPosition, position, targetToCam);
        targetToCamDist = Math_Sqrt(LLMath_LengthSquared3(targetToCam));
        targetToCamDist *= script->fFovStart / DEG(60.0f);
        fNearDist = gpCamTuning->fLookNearScale * targetToCamDist;
        if (lookLength < fNearDist) {
            scaleAmount *= targetToCamDist / fNearDist;
        }
        if (settings->pNextShot != NULL && settings->nInterpType != CAMINTERP_CUT
            && script == settings->pNextShot && 0.0f == settings->fCamTime) {
            scaleAmount = 1.0f;
        }
        Vec3_Scale(scaleAmount, lookDiff, lookDiff);
        LLMath_Add3(lookDiff, lookAt, lookAt);
        LLMath_Subtract3(targetPosition, lookAt, lookDiff);
        fHeightDiff = targetPosition[1] - lookAt[1];
        scaleAmount = gpCamTuning->fLookHeightShare * fFrames;
        if (fabsf(fHeightDiff) < fNearDist) {
            scaleAmount *= fabsf(fHeightDiff) / fNearDist;
        }
        if (settings->pNextShot != NULL && settings->nInterpType != CAMINTERP_CUT
            && script == settings->pNextShot && 0.0f == settings->fCamTime) {
            scaleAmount = 1.0f;
        }
        fHeightDiff *= scaleAmount;
        lookAt[1] += fHeightDiff;
        if (settings->pNextShot == NULL || settings->nInterpType == CAMINTERP_CUT) {
            CameraScript_KeepPointInView(ePlayerID, position, lookAt, targetPosition, settings, maxAngle);
        }
    }
}

// Raises look by yOffset and moves it xOffset sideways, square to the line from position to it.
static void CameraScript_OffsetLookVector(f32* look, f32* position, f32 yOffset, f32 xOffset) {
    f32 lookDiff[4];

    look[1] += yOffset;
    LLMath_Subtract3(look, position, lookDiff);
    if (0.0f != lookDiff[0] || 0.0f != lookDiff[1] || 0.0f != lookDiff[2]) {
        LLMath_Normalize3(lookDiff, lookDiff);
    }
    look[0] += xOffset * -lookDiff[2];
    look[2] += xOffset * lookDiff[0];
}

// Records the camera as it is now into link, as a still shot ("ON THE FLY CAM") to blend from: its
// position, the point it looks at, its roll and the lens's field of view (PIP: the player's second view's),
// with the current shot's state, time mode, depth of field and blur. The script is left with no next shot.
void CameraScript_RecordCurrentCam(CameraChainLink* link, f32* origin, f32* lookat, int ePlayerID,
                                   CameraScriptSettings_t* settings, u8 PIP) {
    char szName[] = "ON THE FLY CAM";

    strcpy(link->szName, szName);
    link->bDynamic = 0;
    vec4flt_Copy3(origin, link->vPos);
    link->pNext = NULL;
    settings->pNextShot = NULL;
    settings->fInterpTime = 0.0f;
    link->fLength = 2.0f;
    settings->nInterpType = CAMINTERP_LERP;
    link->nStateType = CAMSTATE_BALL_FLIGHT;
    link->nLookAtKind = CAMPOINT_SHOT_POINT;
    vec4flt_Copy3(lookat, link->vLook);
    link->fLookSideOffset = 0.0f;
    link->fLookUpOffset = 0.0f;
    link->bShowGolfer = 1;
    if (PIP) {
        link->fFovStart
                = CA_fGetCameraFieldOfView(
                        RC_spGetRenderCtxCamera(
                                ViewController_GetIndexedViewController(
                                        gPlayers[ePlayerID].viewControllerID[1])->pRenderContext));
    } else {
        link->fFovStart
                = CA_fGetCameraFieldOfView(
                        RC_spGetRenderCtxCamera(
                                ViewController_GetIndexedViewController(
                                        gPlayers[ePlayerID].viewControllerID[0])->pRenderContext));
        link->fFovStart -= GameEffects_FieldOfViewChange();
    }
    link->fFovEnd = link->fFovStart;
    link->fRoll = settings->fRoll;
    if (settings->pShot != NULL) {
        link->nStateType = settings->pShot->nStateType;
        link->fBlur = settings->pShot->fBlur;
        link->fScreenShake = settings->pShot->fScreenShake;
        link->fDepthOfField = settings->pShot->fDepthOfField;
        link->nTimeMode = settings->pShot->nTimeMode;
        link->fMinHeight = settings->pShot->fMinHeight;
        link->fMinHeight = settings->pShot->fMaxHeight;
    } else {
        link->fBlur = 0.0f;
        link->fScreenShake = 0.0f;
        link->fDepthOfField = 0.0f;
        link->nTimeMode = SHOTTIME_NORMAL;
        link->fMinHeight = 0.0f;
        link->fMinHeight = 1000.0f;
    }
    link->fShakeAmount = 0.0f;
    link->fShakeSpeed = 0.0f;
}

// Estimates where the ball will land, for the ball-flight camera (vLandingEstimate): in single view the
// look-ahead ball's place when that is dead, waiting or out of bounds; with the putter the aim. For a ball
// in flight it is where a straight line from it (from further along its velocity while it climbs), bent
// down by its height, meets the ground, brought back to the shot's reach (club, lie and power) when more
// than 50 past it. For a ball in any other state it is a little way along its velocity, on the ground.
// Where there is no ground the estimate stays as it was.
void CameraScript_UpdateLandingEstimate(CameraScriptSettings_t* settings, int ePlayerID) {
    f32 estimatedCollision[4];
    f32 surfaceNormal[4];
    f32 ballVel[4];
    f32 estimatedLand[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 ballEstimate[4];
    f32 startToEnd[4];
    f32 ballUp[4];
    f32 targetPos[4];
    const TGD_MaterialInfo* pSurfaceInfo;
    TGD_ObjectInstanceInfo* pSurfaceObject;
    Ball* bestBall;
    TGD_TerrainInfo* pTerrainGameData;
    f32 fGoUpAmount;
    f32 startToEndDist;
    f32 estimatedShotDist;
    f32 endHeight;
    f32 frictionAmount;

    vec4flt_Copy3(gPlayers[ePlayerID].bouncePos, targetPos);
    if (gSession.nSplitScreen == 0
        && (gPlayers[ePlayerID].estimatedBall.nState == PHYSICS_BALLSTATE_BallDead_e
            || gPlayers[ePlayerID].estimatedBall.nState == PHYSICS_BALLSTATE_BallWaiting_e
            || gPlayers[ePlayerID].estimatedBall.nState == PHYSICS_BALLSTATE_BallOutOfBounds_e)) {
        vec4flt_Copy3(gPlayers[ePlayerID].estimatedBall.vPos, settings->vLandingEstimate);
        return;
    }
    if (gPlayers[ePlayerID].club == CLUB_PUTTER_e) {
        vec4flt_Copy3(targetPos, settings->vLandingEstimate);
        return;
    }
    if (gSession.nSplitScreen != 0) {
        bestBall = &gPlayers[ePlayerID].ball;
    } else if (GameEffects_SimulateBall(ePlayerID)) {
        bestBall = &gPlayers[ePlayerID].estimatedBall;
    } else {
        bestBall = &gPlayers[ePlayerID].ball;
    }
    vec4flt_Copy3(bestBall->vPos, ballEstimate);
    if (bestBall->nState == PHYSICS_BALLSTATE_BallFlying_e) {
        vec4flt_Copy3(bestBall->vVel, ballVel);
        if (0.0f != ballVel[0] || 0.0f != ballVel[1] || 0.0f != ballVel[2]) {
            if (ballVel[1] >= 0.0f) {
                fGoUpAmount = bestBall->vVel[1] / 0.10717f;  // over the gravity of one step
                LLMath_Normalize3(ballVel, estimatedLand);
                Vec3_Scale(fGoUpAmount, estimatedLand, ballUp);
                LLMath_Add3(ballEstimate, ballUp, ballEstimate);
                ballVel[1] = 0.0f;
            }
            ballVel[1] -= powf(bestBall->fHeight, 0.7f) / 1.4f;
            LLMath_Normalize3(ballVel, ballVel);
            Vec3_Scale(200.0f, ballVel, ballVel);
            LLMath_Add3(ballEstimate, ballVel, estimatedLand);
            pTerrainGameData = Ter_GetTGD();
            if (Ter_CheckForGroundCollision(pTerrainGameData, ballEstimate, estimatedLand, estimatedCollision,
                                            surfaceNormal, &pSurfaceInfo, &pSurfaceObject)) {
                LLMath_Subtract3(estimatedCollision, bestBall->vStart, startToEnd);
                startToEndDist = Math_Sqrt(LLMath_LengthSquared3(startToEnd));
                estimatedShotDist = EXPERT_PlrClubDistance(ePlayerID, gPlayers[ePlayerID].type,
                                                           gPlayers[ePlayerID].club);
                estimatedShotDist *= Physics_GetLiePowerPercentage(&gPlayers[ePlayerID].ball);
                estimatedShotDist *= SW_vGetShotPower(ePlayerID);
                if (estimatedShotDist < startToEndDist - 50.0f) {
                    LLMath_Normalize3(startToEnd, startToEnd);
                    Vec3_Scale(estimatedShotDist, startToEnd, startToEnd);
                    LLMath_Add3(bestBall->vStart, startToEnd, startToEnd);
                    endHeight = CamScript_GuessBestPlayableHeight(startToEnd, NULL);
                    if (!(endHeight < TER_MIN_GROUND_HEIGHT)) {
                        startToEnd[1] = endHeight;
                        vec4flt_Copy3(startToEnd, settings->vLandingEstimate);
                        return;
                    }
                    vec4flt_Copy3(estimatedCollision, settings->vLandingEstimate);
                    return;
                }
                vec4flt_Copy3(estimatedCollision, settings->vLandingEstimate);
            }
        }
    } else {
        vec4flt_Copy3(bestBall->vVel, estimatedLand);
        frictionAmount = 5.0f * Physics_GetLiePowerPercentage(&gPlayers[ePlayerID].ball);
        Vec3_Scale(frictionAmount, estimatedLand, estimatedLand);
        LLMath_Add3(ballEstimate, estimatedLand, estimatedLand);
        endHeight = CamScript_GuessBestPlayableHeight(estimatedLand, NULL);
        if (!(endHeight < TER_MIN_GROUND_HEIGHT)) {
            estimatedLand[1] = endHeight;
            vec4flt_Copy3(estimatedLand, settings->vLandingEstimate);
        }
    }
}

// Moves the script on to newLink, its next shot, whose follow-on becomes the next one. After a fly-by shot
// the time past its end carries over. When no blend led to newLink, the landing estimate is refreshed and
// the script runs a frame at once. A follow-on whose move waits for the flight or the downswing is dropped
// outside GS_SWING and GS_REPLAY_SWING. In single view a change of time mode sets half time, double time
// and the camera matrix mode.
static void CameraScript_GoToNewScript(CameraScriptSettings_t* settings, CameraChainLink* newLink,
                                       int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                       CameraChainLink* linkStorage) {
    s32 oldSpeed = settings->pShot->nTimeMode;

    if (settings->pShot->nStateType == CAMSTATE_FLYBY) {
        settings->fCamTime -= settings->fInterpTime;
    } else {
        settings->fCutEaseTime = gpCamTuning->fCutHeightEaseTime;
        settings->fCamTime = 0.0f;
    }
    if (settings->pNextShot->nLookAtKind == CAMPOINT_BALL) {
        if (settings->nInterpType != CAMINTERP_CUT) {
            settings->bUnreadBallCut = 0;
        } else {
            settings->bUnreadBallCut = 1;
        }
    } else {
        settings->bUnreadBallCut = 0;
    }
    if (settings->nInterpType != CAMINTERP_CUT
        && (settings->nInterpType != CAMINTERP_EASE_IN || newLink->nInterpType == CAMINTERP_EASE_IN)) {
        settings->bBlendPending = 1;
    } else {
        settings->fLagAngle = PI;
    }
    settings->pShot = newLink;
    settings->pNextShot = settings->pShot->pNext;
    if (settings->pNextShot != NULL) {
        if (settings->pShot->nStateType == CAMSTATE_FLYBY) {
            settings->fInterpTime = settings->pShot->fInterpTime;
            settings->nInterpType = settings->pShot->nInterpType;
        } else {
            settings->fInterpTime = settings->pNextShot->fInterpTime;
            settings->nInterpType = settings->pNextShot->nInterpType;
        }
    } else {
        settings->nInterpType = CAMINTERP_CUT;
    }
    vec4flt_Copy3(settings->vNextCamPos, settings->vCamPos);
    vec4flt_Copy3(settings->vNextLookAt, settings->vLookAt);
    if (settings->pShot->nFromPoint == CAMPOINT_FAIRWAY_CAM && settings->bBlendPending == 0) {
        vec4flt_Copy3(gPlayers[ePlayerID].ball.vPos, settings->vCamPos);
    }
    if (settings->pNextShot != NULL && settings->pShot->nToPoint == CAMPOINT_FAIRWAY_CAM) {
        vec4flt_Copy3(gPlayers[ePlayerID].ball.vPos, settings->vNextCamPos);
    }
    if (settings->bBlendPending == 0) {
        CameraScript_UpdateLandingEstimate(settings, ePlayerID);
        CamScript_RunScript(ePlayerID, cameraOrigin, lookAt, settings, linkStorage, 0, 0.0f);
        settings->fCamTime += 0.001f;
        settings->fCutEaseTime += 0.001f;
        settings->fScriptTime = 0.0f;
    }
    settings->bSmoothBlend = 1;
    if ((settings->nInterpType == CAMINTERP_LERP_IN_FLIGHT
         || settings->nInterpType == CAMINTERP_ARC_IN_FLIGHT
         || settings->nInterpType == CAMINTERP_LERP_ON_DOWNSWING
         || settings->nInterpType == CAMINTERP_ARC_ON_DOWNSWING)
        && (s8)GOLFERSTATE_GetCurrentState(ePlayerID) != GS_SWING
        && (s8)GOLFERSTATE_GetCurrentState(ePlayerID) != GS_REPLAY_SWING) {
        settings->nInterpType = CAMINTERP_CUT;
        settings->pNextShot = NULL;
    }
    if (gSession.nSplitScreen == 0 && settings->pShot != NULL && oldSpeed != settings->pShot->nTimeMode) {
        if (settings->pShot->nTimeMode == SHOTTIME_HALF) {
            GameEffects_SetDoubleTime(0, ePlayerID);
            GameEffects_SetHalfTime(1, ePlayerID);
        } else if (settings->pShot->nTimeMode == SHOTTIME_DOUBLE) {
            GameEffects_SetDoubleTime(1, ePlayerID);
            GameEffects_SetHalfTime(0, ePlayerID);
        } else {
            GameEffects_SetDoubleTime(0, ePlayerID);
            GameEffects_SetHalfTime(0, ePlayerID);
        }
        if (settings->pShot->nTimeMode == SHOTTIME_MATRIX) {
            GolfCamera_SetCameraMatrixMode(1);
        } else {
            GolfCamera_SetCameraMatrixMode(0);
        }
    }
    if (settings->bBlendPending == 0) {
        settings->fBallUpdates = GameEffects_BallUpdatesThisFrame(ePlayerID);
    }
}

// Starts newLink on the script. CAMINTERP_EASE_IN starts it at once, but counts as CAMINTERP_CUT when there
// is no current shot or a swing shot that has no pPrev or is not the default swing camera. Any other move
// with an interpTime makes it the next shot, reached from the current one; when another next shot was
// waiting, from the camera as it is instead (pRecordShot), unless one of the three shots is pRecordShot.
// The move takes longer when it would go faster than maxSpeed. Without an interpTime it starts at once, its
// follow-on next. timeTrigger is the event the script asks for after timeTriggerTime. In single view the
// shot's time mode sets half time, double time and the camera matrix mode.
void CameraScript_InterpToNewScript(CameraScriptSettings_t* settings, CameraChainLink* newLink,
                                    int ePlayerID, f32* cameraOrigin, f32* lookAt, int interpType,
                                    f32 interpTime, f32 maxSpeed, int timeTrigger,
                                    f32 timeTriggerTime) {
    f32 oldToNewCam[4];
    f32 newCam[4];
    f32 oldToNewLength;
    f32 oldToNewSpeed;

    if (newLink == NULL) return;
    if (interpType == CAMINTERP_EASE_IN) {
        if (settings->pShot == NULL) {
            interpType = CAMINTERP_CUT;
            settings->fCutEaseTime = gpCamTuning->fCutHeightEaseTime;
        } else if (settings->pShot->nStateType == CAMSTATE_SWING) {
            if (settings->pShot->pPrev == NULL) {
                interpType = CAMINTERP_CUT;
                settings->fCutEaseTime = gpCamTuning->fCutHeightEaseTime;
            } else if (CameraScript_IsDefaultSwingCam(settings->pShot, ePlayerID, cameraOrigin)) {
                settings->fCutEaseTime = 0.0f;
            } else {
                interpType = CAMINTERP_CUT;
                settings->fCutEaseTime = gpCamTuning->fCutHeightEaseTime;
            }
        }
    } else {
        settings->fCutEaseTime = gpCamTuning->fCutHeightEaseTime;
    }
    if (newLink->nLookAtKind == CAMPOINT_BALL) {
        if (interpType != CAMINTERP_CUT || newLink->nFromPoint == CAMPOINT_BALL
            || newLink->nToPoint == CAMPOINT_BALL) {
            settings->bUnreadBallCut = 0;
        } else {
            settings->bUnreadBallCut = 1;
        }
    } else {
        settings->bUnreadBallCut = 0;
    }
    if (interpType == CAMINTERP_EASE_IN) {
        settings->pShot = newLink;
        settings->fLagAngle = PI;
        settings->pNextShot = newLink->pNext;
        if (newLink->pNext != NULL) {
            interpTime = newLink->pNext->fInterpTime;
        }
        if (settings->nInterpType == CAMINTERP_EASE_IN) {
            settings->fCamTime = 0.01f;
            settings->nInterpType = interpType;
            settings->fInterpTime = interpTime;
        } else {
            settings->fCamTime = 0.01f;
            settings->nInterpType = interpType;
            settings->fInterpTime = interpTime;
        }
    } else if (interpTime > 0.0f && settings->pShot != NULL) {
        if (settings->pNextShot != NULL && settings->pShot != settings->pRecordShot
            && settings->pNextShot != settings->pRecordShot && newLink != settings->pRecordShot) {
            CameraScript_RecordCurrentCam(settings->pRecordShot, cameraOrigin, lookAt, ePlayerID, settings,
                                          0);
            settings->pShot = settings->pRecordShot;
        }
        settings->pNextShot = newLink;
        settings->fCamTime = 0.0f;
        settings->nInterpType = interpType;
        settings->fInterpTime = interpTime;
        settings->bBlendPending = 1;
        if (newLink->nTrackMode == CAMTRACK_BALL_LAG) {
            if (settings->pShot->nTrackMode == CAMTRACK_BALL_LAG) {
                vec4flt_Copy3(settings->vCamPos, settings->vNextCamPos);
            } else {
                vec4flt_Copy3(cameraOrigin, settings->vNextCamPos);
            }
        } else if (newLink->nFromPoint == CAMPOINT_FAIRWAY_CAM) {
            vec4flt_Copy3(gPlayers[ePlayerID].ball.vPos, settings->vNextCamPos);
        } else {
            vec4flt_Copy3(cameraOrigin, settings->vNextCamPos);
        }
        if (interpType != CAMINTERP_CUT) {
            LLMath_CopyVec(settings->vNextCamPos, newCam);
            DynamicCam_ProcessScript(settings->pNextShot, ePlayerID, settings, newCam, lookAt, cameraOrigin,
                                     0.0f);
            LLMath_Subtract3(newCam, cameraOrigin, oldToNewCam);
            oldToNewLength = Math_Sqrt(LLMath_LengthSquared3(oldToNewCam));
            oldToNewSpeed = oldToNewLength / interpTime;
            if (oldToNewSpeed > maxSpeed) {
                settings->fInterpTime = oldToNewLength / maxSpeed;
            }
        }
    } else {
        settings->fLagAngle = PI;
        settings->pShot = newLink;
        settings->pNextShot = newLink->pNext;
        settings->fScriptTime = 0.0f;
        if (newLink->pNext != NULL) {
            interpType = newLink->pNext->nInterpType;
            interpTime = newLink->pNext->fInterpTime;
        }
        if (newLink->nFromPoint == CAMPOINT_FAIRWAY_CAM) {
            vec4flt_Copy3(gPlayers[ePlayerID].ball.vPos, settings->vCamPos);
        }
        if (settings->pNextShot != NULL && settings->pShot->nToPoint == CAMPOINT_FAIRWAY_CAM) {
            vec4flt_Copy3(gPlayers[ePlayerID].ball.vPos, settings->vNextCamPos);
        }
        settings->fCamTime = 0.0f;
        settings->nInterpType = interpType;
        settings->fInterpTime = interpTime;
        settings->bBlendPending = 0;
        settings->fBallUpdates = GameEffects_BallUpdatesThisFrame(ePlayerID);
    }
    settings->bSmoothBlend = 1;
    settings->nTimeTrigger = timeTrigger;
    settings->fTimeTriggerTime = timeTriggerTime;
    if (gSession.nSplitScreen == 0 && settings->pShot != NULL) {
        if (settings->pShot->nTimeMode == SHOTTIME_HALF) {
            GameEffects_SetDoubleTime(0, ePlayerID);
            GameEffects_SetHalfTime(1, ePlayerID);
        } else if (settings->pShot->nTimeMode == SHOTTIME_DOUBLE) {
            GameEffects_SetDoubleTime(1, ePlayerID);
            GameEffects_SetHalfTime(0, ePlayerID);
        } else {
            GameEffects_SetDoubleTime(0, ePlayerID);
            GameEffects_SetHalfTime(0, ePlayerID);
        }
        if (settings->pShot->nTimeMode == SHOTTIME_MATRIX) {
            GolfCamera_SetCameraMatrixMode(1);
        } else {
            GolfCamera_SetCameraMatrixMode(0);
        }
    }
    settings->fBlendShare = 0.0f;
}

// Whether the script is on its first frame (fCamTime 0, no blend started) for link, so that the camera is
// set outright. Not for the current shot while a next shot other than its follow-on waits, nor for that
// next shot when both have the same nTrackMode.
u8 CameraScript_SnapToScript(CameraScriptSettings_t* settings, CameraChainLink* link) {
    if (0.0f != settings->fCamTime) return 0;
    if (settings->bBlendPending) return 0;
    if (settings->pNextShot != NULL && settings->pShot->pNext != settings->pNextShot
        && settings->pShot == link) {
        return 0;
    }
    if (settings->pNextShot != NULL && settings->pNextShot == link
        && settings->pShot->pNext != settings->pNextShot
        && settings->pShot->nTrackMode == settings->pNextShot->nTrackMode) {
        return 0;
    }
    return 1;
}

// The height to look at for a ball at ballPos: its own, brought down by a share (the tuning's
// fAboveMaxHeightShare) of how far it is above the shot's fMaxHeight over the ground, scaled by the lens.
static f32 CameraScript_GetBallHeightWithMaxHeight(int ePlayerID, CameraScriptSettings_t* settings,
                                                   f32* ballPos, f32* camPos, CameraChainLink* script) {
    f32 ballHeight = ballPos[1];
    f32 smoothedBallAltitude = ballPos[1] - settings->fGroundHeight;
    f32 heightScale;

    if (smoothedBallAltitude > script->fMaxHeight) {
        heightScale = gpCamTuning->fAboveMaxHeightShare * (smoothedBallAltitude - script->fMaxHeight);
        heightScale *= Camera_GetLensFovScale(Camera_GetCurrentLens());
        ballHeight -= heightScale;
    }
    return ballHeight;
}

// Keeps the direction from the camera to lookAt within an angle of the direction to target: past the
// script's fLagAngle, lookAt is turned towards target until it is that far off. Within it, fLagAngle closes
// in on the angle as long as that is over maxAngle (scaled by the lens).
static void CameraScript_KeepPointInView(int ePlayerID, f32* camPos, f32* lookAt, f32* target,
                                         CameraScriptSettings_t* settings, f32 maxAngle) {
    f32 posToTarget[4];
    f32 posToTargetNormalized[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 posToLook[4];
    f32 posToLookNormalized[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 posToDest[4];
    f32 rotationAxis[4];
    f32 worldRotation[4][4];
    f32 worldRotationTranspose[4][4];
    f32 localRotation[4][4];
    f32 dotProduct;
    f32 angleDiffInRad;
    f32 rotAngle;
    f32 yzsqrt;
    f32 yzsqrtinv;
    f32 cosRotAngle;
    f32 sinRotAngle;

    maxAngle *= Camera_GetLensFovScale(Camera_GetCurrentLens());
    LLMath_Subtract3(target, camPos, posToTarget);
    LLMath_Subtract3(lookAt, camPos, posToLook);
    if ((0.0f == posToTarget[0] && 0.0f == posToTarget[1] && 0.0f == posToTarget[2]) ||
        (0.0f == posToLook[0] && 0.0f == posToLook[1] && 0.0f == posToLook[2])) {
        return;
    }
    LLMath_Normalize3(posToTarget, posToTargetNormalized);
    LLMath_Normalize3(posToLook, posToLookNormalized);
    dotProduct = LLMath_DotProduct3(posToTargetNormalized, posToLookNormalized);
    if (dotProduct < -1.0f) {
        dotProduct = -1.0f;
    } else if (dotProduct > 1.0f) {
        dotProduct = 1.0f;
    }
    angleDiffInRad = acosf(dotProduct);
    if (fabsf(angleDiffInRad) > settings->fLagAngle) {
        rotAngle = angleDiffInRad - settings->fLagAngle;
        vec4flt_CrossProduct(posToLookNormalized, posToTargetNormalized, rotationAxis);
        if (0.0f == rotationAxis[0] && 0.0f == rotationAxis[1] && 0.0f == rotationAxis[2]) return;
        LLMath_Normalize3(rotationAxis, rotationAxis);
        yzsqrt = Math_Sqrt(rotationAxis[1] * rotationAxis[1] + rotationAxis[2] * rotationAxis[2]);
        if (0.0f == yzsqrt) return;
        // worldRotation turns the axis onto z, localRotation turns about it there, worldRotationTranspose
        // turns it back
        yzsqrtinv = 1.0f / yzsqrt;
        worldRotation[0][0] = yzsqrt;
        worldRotation[0][1] = 0.0f;
        worldRotation[0][2] = rotationAxis[0];
        worldRotation[0][3] = 0.0f;
        worldRotation[1][0] = yzsqrtinv * -(rotationAxis[0] * rotationAxis[1]);
        worldRotation[1][1] = rotationAxis[2] * yzsqrtinv;
        worldRotation[1][2] = rotationAxis[1];
        worldRotation[1][3] = 0.0f;
        worldRotation[2][0] = yzsqrtinv * -(rotationAxis[0] * rotationAxis[2]);
        worldRotation[2][1] = -rotationAxis[1] * yzsqrtinv;
        worldRotation[2][2] = rotationAxis[2];
        worldRotation[2][3] = 0.0f;
        worldRotation[3][0] = 0.0f;
        worldRotation[3][1] = 0.0f;
        worldRotation[3][2] = 0.0f;
        worldRotation[3][3] = 1.0f;
        cosRotAngle = cosf(rotAngle);
        sinRotAngle = Math_Sqrt(1.0f - cosRotAngle * cosRotAngle);
        localRotation[0][0] = cosRotAngle;
        localRotation[0][1] = sinRotAngle;
        localRotation[0][2] = 0.0f;
        localRotation[0][3] = 0.0f;
        localRotation[1][0] = -sinRotAngle;
        localRotation[1][1] = cosRotAngle;
        localRotation[1][2] = 0.0f;
        localRotation[1][3] = 0.0f;
        localRotation[2][0] = 0.0f;
        localRotation[2][1] = 0.0f;
        localRotation[2][2] = 1.0f;
        localRotation[2][3] = 0.0f;
        localRotation[3][0] = 0.0f;
        localRotation[3][1] = 0.0f;
        localRotation[3][2] = 0.0f;
        localRotation[3][3] = 1.0f;
        LLMath_IdentifyMat(worldRotationTranspose);
        LLMath_Transpose33(worldRotation, worldRotationTranspose);
        LLMath_mat44fltMultiply33(worldRotation, posToLook, posToDest);
        LLMath_mat44fltMultiply33(localRotation, posToDest, posToDest);
        LLMath_mat44fltMultiply33(worldRotationTranspose, posToDest, posToDest);
        LLMath_Add3(camPos, posToDest, lookAt);
    } else if (fabsf(angleDiffInRad) > maxAngle) {
        settings->fLagAngle = angleDiffInRad;
    }
}

// The shot is the default swing camera: kind (nStateType) 3 or 29..33, and the camera looks along the aim
// (the level directions from Player.Pos to the aim and from the camera to the ball agree past
// the tuning's fDefaultSwingCamMinDot).
u8 CameraScript_IsDefaultSwingCam(CameraChainLink* pShot, int nPlayer, f32* pCam) {
    f32 vAim[4];
    f32 vCam[4];
    f32* pBall;

    if (pShot == NULL) return 0;
    if (pShot->nStateType != CAMSTATE_SWING
        && (pShot->nStateType < CAMSTATE_ALT_SWING_1 || pShot->nStateType > CAMSTATE_ALT_SWING_5)) {
        return 0;
    }
    pBall = gPlayers[nPlayer].Pos;
    LLMath_Subtract3(gPlayers[nPlayer].bouncePos, pBall, vAim);
    vAim[1] = 0.0f;
    if (0.0f != vAim[0] || 0.0f != vAim[1] || 0.0f != vAim[2]) {
        LLMath_Normalize3(vAim, vAim);
    }
    LLMath_Subtract3(pBall, pCam, vCam);
    vCam[1] = 0.0f;
    if (0.0f != vCam[0] || 0.0f != vCam[1] || 0.0f != vCam[2]) {
        LLMath_Normalize3(vCam, vCam);
    }
    if (LLMath_DotProduct3(vCam, vAim) > gpCamTuning->fDefaultSwingCamMinDot) return 1;
    return 0;
}

// The camera holds still this frame: the ball makes no update this frame (slow motion) and the
// current shot, or the next one being blended to (not CAMINTERP_CUT), looks at the ball (nLookAtKind
// CAMPOINT_BALL or CAMPOINT_BALL_GROUND). 0 without a current shot.
static u8 CameraScript_DontUpdateCameraDuringSlowMo(CameraScriptSettings_t* pScript, int nPlayer) {
    if (pScript->pShot == NULL) {
        return 0;
    }
    if ((pScript->pShot->nLookAtKind == CAMPOINT_BALL || pScript->pShot->nLookAtKind == CAMPOINT_BALL_GROUND)
        && GameEffects_BallUpdatesThisFrame(nPlayer) < 1) {
        return 1;
    }
    if (pScript->pNextShot == NULL || pScript->nInterpType == CAMINTERP_CUT) {
        return 0;
    }
    if ((pScript->pNextShot->nLookAtKind == CAMPOINT_BALL
         || pScript->pNextShot->nLookAtKind == CAMPOINT_BALL_GROUND)
        && GameEffects_BallUpdatesThisFrame(nPlayer) < 1) {
        return 1;
    }
    return 0;
}

// The camera at pCam is in the way: inside an object, or (with the flagstick in) close to the pin
// and not far above it (the tuning's fFlagClearDist, fFlagClearHeight).
static u8 CamScript_CheckObstructedCamera(f32* pCam, int nPlayer) {
    f32 vDiff[4];
    int nPin = Game_CurrentPinSet();
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    u8 bBlocked;
    f32 fDist;

    if (pCourse == NULL) return 0;
    bBlocked = Ter_CheckObjectAndHazardObstruction(pCam, 0.0f, 1, 0, 0.0f, 0, 0.0f);
    if (!bBlocked
        && !ViewController_GetIndexedViewController(gPlayers[nPlayer].viewControllerID[0])->bFlagOut) {
        LLMath_Subtract3(pCam, &pCourse->pin[nPin].x, vDiff);
        vDiff[1] = 0.0f;
        fDist = Math_Sqrt(LLMath_LengthSquared3(vDiff));
        fDist *= Camera_GetLensFovScale(Camera_GetCurrentLens());
        if (fDist < gpCamTuning->fFlagClearDist
            && pCam[1] - pCourse->pin[nPin].y < gpCamTuning->fFlagClearHeight) {
            bBlocked = 1;
        }
    }
    return bBlocked;
}

// Puts the camera back on the fairway (CamScript_PutBackOnFairway) when the script asks for it
// (bNoGround), or, once the camera has run the tuning's fOutOfBoundsDelay (or b) and the move is
// past half way (fScriptTime), when the camera has left the hole's outline
// (PlaceBall_GetPlaceBallNetwork) while the ball's next step stays inside it. Only for a next shot
// (or, without one, a current shot) of nStateType 4, and not while GolfCamera_IsFreezeTimeActive
// holds.
static void CamScript_CheckOutOfBounds(CameraScriptSettings_t* pScript, f32* pCam, f32* pSub, int nPlayer,
                                       CameraChainLink* pSaved, f32* pPrev, u8 b) {
    f32 vNext[4];
    TNetwork* pNet;
    u8 bEarly = 0;

    if (Ter_GetTGD() == NULL) return;
    if (!b && pScript->fCamTime < gpCamTuning->fOutOfBoundsDelay) {
        bEarly = 1;
    }
    if (GolfCamera_IsFreezeTimeActive()) return;
    if (pScript->pShot != NULL) {
        if (pScript->pNextShot != NULL) {
            if (pScript->pNextShot->nStateType != CAMSTATE_BALL_FLIGHT) return;
        } else if (pScript->pShot->nStateType != CAMSTATE_BALL_FLIGHT) {
            return;
        }
    }
    if (!bEarly && (b || pScript->fScriptTime > 0.5f)) {
        pNet = PlaceBall_GetPlaceBallNetwork();
        if (pNet != NULL && wn_PnPoly(pCam, pNet, pNet->nNumNodes) == 0) {
            LLMath_Add3(gPlayers[nPlayer].ball.vVel, gPlayers[nPlayer].ball.vPos, vNext);
            if (!Network_RayNetworkDoesIntersect(gPlayers[nPlayer].ball.vPos, vNext, pNet, pNet->nNumNodes)) {
                CamScript_PutBackOnFairway(pScript, pCam, pSub, nPlayer, pSaved, pPrev);
            }
        }
    }
    if (pScript->bNoGround) {
        CamScript_PutBackOnFairway(pScript, pCam, pSub, nPlayer, pSaved, pPrev);
    }
}

// A spot for the camera on the fairway: of the AI targets nearest the ball, nearest the player's
// target and 3 past the pin (as seen from Player.Pos), taken nearest the ball first, the first
// whose level direction to the ball is far enough from the camera's (pSub to the ball); else the
// target nearest the point halfway from tee 0 to the pin. Kept at least 2 from the pin, raised the
// tuning's fFairwayCamHeight over the ground there into pOut (not when there is no ground); the
// ground height goes to *pHeight when it is not NULL.
void CamScript_GetCameraOnFairwayPos(CameraScriptSettings_t* pScript, f32* pOut, f32* pCam, int nPlayer,
                                     CameraChainLink* pShot, f32* pSub, f32* pHeight) {
    f32 vNearBall[4];
    f32 vNearTarget[4];
    f32 vPastPin[4];
    f32 vSpot[4];
    f32 vCamDir[4];
    f32 vDir[4];
    f32 vHalf[4];
    f32 vFirst[4];
    f32 vSecond[4];
    f32 vThird[4];
    f32 vDiff[4];
    u8 bFound = 0;
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    f32* pPin;
    int nPin;
    f32 fBall;
    f32 fTarget;
    f32 fPin;
    f32 fHeight;

    if (pCourse == NULL) return;
    nPin = Game_CurrentPinSet();
    LLMath_Subtract3(gPlayers[nPlayer].ball.vPos, pSub, vCamDir);
    vCamDir[1] = 0.0f;
    if (0.0f != vCamDir[0] || 0.0f != vCamDir[1] || 0.0f != vCamDir[2]) {
        LLMath_Normalize3(vCamDir, vCamDir);
    }
    CamScript_GetNearestAIPoint(gPlayers[nPlayer].ball.vPos, vNearBall);
    CamScript_GetNearestAIPoint(gPlayers[nPlayer].targetPos, vNearTarget);
    pPin = &pCourse->pin[nPin].x;
    LLMath_Subtract3(pPin, gPlayers[nPlayer].Pos, vPastPin);
    vSpot[1] = 0.0f;    // the direction past the pin is not levelled
    if (0.0f != vPastPin[0] || 0.0f != vPastPin[1] || 0.0f != vPastPin[2]) {
        LLMath_Normalize3(vPastPin, vPastPin);
    }
    Vec3_Scale(3.0f, vPastPin, vPastPin);
    LLMath_Add3(pPin, vPastPin, vPastPin);

    LLMath_Subtract3(gPlayers[nPlayer].ball.vPos, vNearBall, vDiff);
    vDiff[1] = 0.0f;
    fBall = Math_Sqrt(LLMath_LengthSquared3(vDiff));
    LLMath_Subtract3(gPlayers[nPlayer].ball.vPos, vNearTarget, vDiff);
    vDiff[1] = 0.0f;
    fTarget = Math_Sqrt(LLMath_LengthSquared3(vDiff));
    LLMath_Subtract3(gPlayers[nPlayer].ball.vPos, vPastPin, vDiff);
    vDiff[1] = 0.0f;
    fPin = Math_Sqrt(LLMath_LengthSquared3(vDiff));
    // the three spots in order of their distance from the ball
    if (fBall <= fTarget) {
        if (fBall <= fPin) {
            vec4flt_Copy3(vNearBall, vFirst);
            if (fPin <= fTarget) {
                vec4flt_Copy3(vPastPin, vSecond);
                vec4flt_Copy3(vNearTarget, vThird);
            } else {
                vec4flt_Copy3(vNearTarget, vSecond);
                vec4flt_Copy3(vPastPin, vThird);
            }
        } else {
            vec4flt_Copy3(vPastPin, vFirst);
            vec4flt_Copy3(vNearBall, vSecond);
            vec4flt_Copy3(vNearTarget, vThird);
        }
    } else if (fBall <= fPin) {
        vec4flt_Copy3(vNearTarget, vFirst);
        vec4flt_Copy3(vNearBall, vSecond);
        vec4flt_Copy3(vPastPin, vThird);
    } else if (fPin <= fTarget) {
        vec4flt_Copy3(vPastPin, vFirst);
        vec4flt_Copy3(vNearTarget, vSecond);
        vec4flt_Copy3(vNearBall, vThird);
    } else {
        vec4flt_Copy3(vNearTarget, vFirst);
        vec4flt_Copy3(vPastPin, vSecond);
        vec4flt_Copy3(vNearBall, vThird);
    }

    vec4flt_Copy3(vFirst, vSpot);
    LLMath_Subtract3(gPlayers[nPlayer].ball.vPos, vSpot, vDir);
    vDir[1] = 0.0f;
    if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
        LLMath_Normalize3(vDir, vDir);
    }
    if (LLMath_DotProduct3(vDir, vCamDir) < gpCamTuning->fFairwaySpotMaxDot) {
        bFound = 1;
    }
    if (!bFound) {
        vec4flt_Copy3(vSecond, vSpot);
        LLMath_Subtract3(gPlayers[nPlayer].ball.vPos, vSpot, vDir);
        vDir[1] = 0.0f;
        if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
            LLMath_Normalize3(vDir, vDir);
        }
        if (LLMath_DotProduct3(vDir, vCamDir) < gpCamTuning->fFairwaySpotMaxDot) {
            bFound = 1;
        }
    }
    if (!bFound) {
        vec4flt_Copy3(vThird, vSpot);
        LLMath_Subtract3(gPlayers[nPlayer].ball.vPos, vSpot, vDir);
        vDir[1] = 0.0f;
        if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
            LLMath_Normalize3(vDir, vDir);
        }
        if (LLMath_DotProduct3(vDir, vCamDir) < gpCamTuning->fFairwaySpotMaxDot) {
            bFound = 1;
        }
    }
    if (!bFound) {
        LLMath_Subtract3(pPin, &pCourse->tee[0].x, vHalf);
        Vec3_Scale(0.5f, vHalf, vHalf);
        LLMath_Add3(&pCourse->tee[0].x, vHalf, vHalf);
        CamScript_GetNearestAIPoint(vHalf, vSpot);
    }
    LLMath_Subtract3(pPin, vSpot, vPastPin);
    vPastPin[1] = 0.0f;
    if ((f32)Math_Sqrt(LLMath_LengthSquared3(vPastPin)) < 2.0f) {
        LLMath_Subtract3(pPin, gPlayers[nPlayer].ball.vPos, vNearBall);
        vNearBall[1] = 0.0f;
        if (0.0f != vNearBall[0] || 0.0f != vNearBall[1] || 0.0f != vNearBall[2]) {
            LLMath_Normalize3(vNearBall, vNearBall);
        }
        Vec3_Scale(2.0f, vNearBall, vNearBall);
        LLMath_Add3(pPin, vNearBall, vSpot);
    }
    fHeight = CamScript_GuessBestPlayableHeight(vSpot, NULL);
    if (pHeight != NULL) {
        *pHeight = fHeight;
    }
    if (!(fHeight < TER_MIN_GROUND_HEIGHT)) {
        vSpot[1] = fHeight + gpCamTuning->fFairwayCamHeight;
        LLMath_CopyVec(vSpot, pOut);
    }
}

// With the flagstick in and no fairway fix running (bFairwayFix), a camera close to the pin (level
// distance times the lens's fFovScale under the tuning's fFlagClearDist) is raised towards
// fFlagClearHeight above it, more the closer it is.
static void CamScript_CheckFlagCollision(CameraScriptSettings_t* pScript, f32* pCam, f32* pSub, int nPlayer,
                                         CameraChainLink* pSaved, f32* pPrev) {
    f32 vDiff[4];
    int nPin = Game_CurrentPinSet();
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    f32 fDist;
    f32 fAbove;

    if (pCourse == NULL) return;
    if (pScript->bFairwayFix) return;
    if (ViewController_GetIndexedViewController(gPlayers[nPlayer].viewControllerID[0])->bFlagOut) return;
    LLMath_Subtract3(pCam, &pCourse->pin[nPin].x, vDiff);
    vDiff[1] = 0.0f;
    fDist = Math_Sqrt(LLMath_LengthSquared3(vDiff));
    fDist *= Camera_GetLensFovScale(Camera_GetCurrentLens());
    if (fDist < gpCamTuning->fFlagClearDist) {
        if (pCam[1] - pCourse->pin[nPin].y < gpCamTuning->fFlagClearHeight) {
            fAbove = pCam[1] - pCourse->pin[nPin].y;
            pCam[1] += (gpCamTuning->fFlagClearHeight - fAbove)
                    * (1.0f - fDist / gpCamTuning->fFlagClearDist);
        }
    }
}

// Moves the camera to a spot on the fairway (CamScript_GetCameraOnFairwayPos) and makes pShot a still
// shot there, recorded from the camera (CameraScript_RecordCurrentCam): it looks at the ball
// (CAMPOINT_BALL) at the tuning's field of view fFairwayCamFov, at least the tuning's
// fFairwayCamHeight over the ground (fMinHeight; fMaxHeight 1000), with no shake (fShakeAmount), depth
// of field (fDepthOfField) or blur (fBlur, fScreenShake). The script cuts to it (blend 5) with the
// ground height fGroundHeight at the spot (the course's floor at least) and marks the fairway fix
// (bFairwayFix); the lens takes the new field of view at once.
void CamScript_PutBackOnFairway(CameraScriptSettings_t* pScript, f32* pCam, f32* pSub, int nPlayer,
                                CameraChainLink* pShot, f32* pPrev) {
    f32 fHeight;
    f32 fFov;

    CamScript_GetCameraOnFairwayPos(pScript, pCam, pSub, nPlayer, pShot, pPrev, &fHeight);
    CameraScript_RecordCurrentCam(pShot, pCam, pSub, nPlayer, pScript, 0);
    pScript->pShot = pShot;
    pScript->pNextShot = NULL;
    pScript->fCamTime = 0.0f;
    pScript->pShot->nLookAtKind = CAMPOINT_BALL;
    pScript->pShot->fMinHeight = gpCamTuning->fFairwayCamHeight;
    pScript->pShot->fMaxHeight = 1000.0f;
    pScript->pShot->fLength = 2.0f;
    pScript->pShot->fBlur = 0.0f;
    pScript->pShot->fScreenShake = 0.0f;
    pScript->pShot->fDepthOfField = 0.0f;
    pScript->pShot->nTimeMode = SHOTTIME_NORMAL;
    pScript->pShot->nHeightRef = CAMHEIGHT_NONE;
    pScript->pShot->fShakeAmount = 0.0f;
    pScript->pShot->fFovStart = gpCamTuning->fFairwayCamFov;
    pScript->pShot->fFovEnd = pScript->pShot->fFovStart;
    pScript->nTimeTrigger = CAMEVENT_NONE;
    pScript->fGroundHeight = fHeight;
    if (pScript->fGroundHeight < TER_MIN_GROUND_HEIGHT || pScript->fGroundHeight < Ter_GetTGD()->fFloor) {
        pScript->fGroundHeight = Ter_GetTGD()->fFloor;
    }
    CameraScript_InterpToNewScript(pScript, pShot, nPlayer, pCam, pSub, CAMINTERP_CUT, 0.0f, 100.0f,
                                   CAMEVENT_NONE,
                                   0.0f);
    CamScript_GetLookAtPoint(pScript->pShot, nPlayer, pSub, pCam, pScript, pPrev, 0.0f);
    fFov = pScript->pShot->fFovStart + GameEffects_FieldOfViewChange();
    CA_vSetCameraFieldOfView(
            RC_spGetRenderCtxCamera(ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                             fFov);
    pScript->bFairwayFix = 1;
    pScript->fCamTime = 0.001f;
}

// The fairway camera: narrows the current shot's field of view down to the tuning's
// fFairwayCamMinFov (by fFairwayCamFovStep a frame), and once the camera has run
// fFairwayCamMinTime, is at least fFairwayCamMoveDist (level) from the spot
// CamScript_GetNearestAIPoint picks by the ball, and the ball is not heading back past it
// (fFairwayCamMaxDot), cuts the shot to that spot (fFairwayCamHeight above the ground there) with
// the same field of view.
static void CamScript_UpdateFairwayCam(CameraScriptSettings_t* pScript, f32* pCam, f32* pSub, int nPlayer) {
    f32 vSpot[4];
    f32 vToSpot[4];
    f32 vFromBall[4];
    f32 vDir[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 vVel[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 fFov;
    f32 fDist;
    f32 fDot;
    f32 fHeight;

    if (pScript->pShot != NULL && pScript->pShot->fFovStart > gpCamTuning->fFairwayCamMinFov) {
        pScript->pShot->fFovStart -= gpCamTuning->fFairwayCamFovStep;
        pScript->pShot->fFovEnd = pScript->pShot->fFovStart;
    }
    if (pScript->fCamTime > gpCamTuning->fFairwayCamMinTime) {
        fFov = pScript->pShot->fFovStart;
        CamScript_GetNearestAIPoint(gPlayers[nPlayer].ball.vPos, vSpot);
        LLMath_Subtract3(pCam, vSpot, vToSpot);
        vToSpot[1] = 0.0f;
        fDist = Math_Sqrt(LLMath_LengthSquared3(vToSpot));
        LLMath_Subtract3(pCam, gPlayers[nPlayer].ball.vPos, vFromBall);
        vFromBall[1] = 0.0f;
        if (0.0f != vFromBall[0] || 0.0f != vFromBall[1] || 0.0f != vFromBall[2]) {
            LLMath_Normalize3(vFromBall, vDir);
        } else {
            vDir[0] = 0.0f;
            vDir[1] = 0.0f;
            vDir[2] = 0.0f;
        }
        vec4flt_Copy3(gPlayers[nPlayer].ball.vVel, vVel);
        vVel[1] = 0.0f;
        if (0.0f != vVel[0] || 0.0f != vVel[1] || 0.0f != vVel[2]) {
            LLMath_Normalize3(vVel, vVel);
        }
        fDot = LLMath_DotProduct3(vDir, vVel);
        if (fDist < gpCamTuning->fFairwayCamMoveDist) return;
        if (fDot > gpCamTuning->fFairwayCamMaxDot) return;
        fHeight = CamScript_GuessBestPlayableHeight(vSpot, NULL);
        if (!(fHeight < TER_MIN_GROUND_HEIGHT) && pScript->pShot != NULL) {
            vec4flt_Copy3(vSpot, pScript->pShot->vPos);
            pScript->pShot->vPos[1] = fHeight + gpCamTuning->fFairwayCamHeight;
            pScript->pShot->fFovStart = fFov;
            pScript->pShot->fFovEnd = pScript->pShot->fFovStart;
            CameraScript_InterpToNewScript(pScript, pScript->pShot, nPlayer, pCam, pSub, CAMINTERP_CUT, 0.0f,
                                           100.0f, CAMEVENT_NONE, 0.0f);
            vec4flt_Copy3(pScript->pShot->vPos, pCam);
            CamScript_GetLookAtPoint(pScript->pShot, nPlayer, pSub, pCam, pScript, pCam, 0.0f);
        }
    }
}

// The AI target point nearest pPos (AI_FindNearestTarget) into pOut; the hole's current pin when there
// is none. Nothing without a course.
static void CamScript_GetNearestAIPoint(f32* pPos, f32* pOut) {
    TGD_TerrainInfo* pCourse = Ter_GetTGD();

    if (pCourse != NULL && AI_FindNearestTarget(pPos, pOut) < 0) {
        int nPin = Game_CurrentPinSet();

        vec4flt_Copy3(&pCourse->pin[nPin].x, pOut);
    }
}

// The height of the ground the camera would stand on at pPos (0 with no course, TER_NO_GROUND with
// no ground at all), and its surface in ppSurface. From the top down (starting just above the
// highest layer), it takes the first standing surface (CamScript_PlayableSurface) with a gap of
// more than the tuning's fPlayableHeadroom above it; a layer under another kind of surface (water,
// say) starts a region whose top counts unless a standing surface is found below it.
// SURFACE_CAMERA_PASSES and, on hole 3 of Skillz, anything above 10 are passed over; there a
// region's lower standing surface wins.
f32 CamScript_GuessBestPlayableHeight(f32* pPos, const TGD_MaterialInfo** ppSurface) {
    f32 vPos[4];
    const TGD_MaterialInfo* aSurfaces[20];
    f32 aHeights[20];
    u8 bRegion = 0;
    int nLower = -1;
    TGD_TerrainInfo* pCourse;
    u32 nHeights;
    u32 i;
    int nIdx;
    int nTop;
    int j;
    f32 fCeiling;
    f32 fBest;
    f32 fTop;
    f32 fLower;
    f32 fLast = 10000000.0f;

    pCourse = Ter_GetTGD();
    if (pCourse == NULL) return 0.0f;
    vec4flt_Copy3(pPos, vPos);
    nHeights = Ter_GetTerrainLayers(pCourse, vPos, aSurfaces, aHeights, 20);
    if (nHeights == 0) return TER_NO_GROUND;
    if (nHeights == 1) {
        fTop = aHeights[0];
        nTop = 0;
    } else {
        fTop = aHeights[0];
        nIdx = 0;
        nTop = 0;
        for (j = 1; j < (int)nHeights; j++) {
            if (aHeights[j] > fTop) {
                fTop = aHeights[j];
                nTop = j;
                nIdx = j;
            }
        }
        fCeiling = 0.1f + (fTop + gpCamTuning->fPlayableHeadroom);
        for (i = 0; i < nHeights; i++) {
            fBest = -10000000.0f;
            for (j = 0; j < (int)nHeights; j++) {
                if (aHeights[j] < fCeiling && aHeights[j] > fBest) {
                    nIdx = j;
                    fBest = aHeights[j];
                }
            }
            // fake match: the row number from the addresses as unsigned integers; pointer
            // subtraction (or the u8* spelling) swaps two registers
            if ((int)(((uptr)aSurfaces[nIdx] - (uptr)gSurfaceTypes) / sizeof(TGD_MaterialInfo))
                    != SURFACE_CAMERA_PASSES
                && !(Game_GetCourse() == COURSE_SKILLZ && Game_GetCurHoleNum() == 2 && fBest > 10.0f)) {
                if (CamScript_PlayableSurface(aSurfaces[nIdx])) {
                    if (!bRegion && fLast - aHeights[nIdx] > gpCamTuning->fPlayableHeadroom) {
                        fTop = aHeights[nIdx];
                        nTop = nIdx;
                        break;
                    }
                    if (fLast - aHeights[nIdx] > gpCamTuning->fPlayableHeadroom && fLower < aHeights[nIdx]) {
                        fLower = aHeights[nIdx];
                        nLower = nIdx;
                    }
                } else if (bRegion) {
                    bRegion = 0;
                } else {
                    fLower = -100000000.0f;
                    fTop = aHeights[nIdx];
                    nTop = nIdx;
                    bRegion = 1;
                    nLower = -1;
                }
                fLast = aHeights[nIdx];
            }
            fCeiling = aHeights[nIdx];
        }
    }
    if (Game_GetCourse() == COURSE_SKILLZ && Game_GetCurHoleNum() == 2 && bRegion && nLower >= 0) {
        nTop = nLower;
        fTop = fLower;
    }
    if (ppSurface != NULL) {
        *ppSurface = aSurfaces[nTop];
    }
    return fTop;
}

// The surface is ground the camera stands on: SURFCLASS_TEE_e to SURFCLASS_CUP_e but
// SURFCLASS_OFF_LIMITS_e and SURFCLASS_OTHER_e, and SURFCLASS_CUP_GREEN_e.
static u8 CamScript_PlayableSurface(const TGD_MaterialInfo* pSurface) {
    u32 nClass;

    if (pSurface == NULL) {
        return 0;
    }
    nClass = pSurface->lieID;
    if (nClass == SURFCLASS_OTHER_e) {
        return 0;
    }
    if (nClass == SURFCLASS_OFF_LIMITS_e) {
        return 0;
    }
    if (nClass >= SURFCLASS_TEE_e && nClass <= SURFCLASS_CUP_e) {
        return 1;
    }
    if (nClass == SURFCLASS_CUP_GREEN_e) {
        return 1;
    }
    return 0;
}

// The highest of the nCount heights that is not above fMax, or TER_NO_GROUND.
static f32 CamScript_GetSupportingHeight(f32* pHeights, u32 nCount, f32 fMax) {
    f32 fBest = -10000000.0f;
    u8 bFound = 0;
    u32 i;

    if (nCount == 0) return TER_NO_GROUND;
    for (i = 0; i < nCount; i++) {
        if (pHeights[i] >= fBest && pHeights[i] <= fMax) {
            fBest = pHeights[i];
            bFound = 1;
        }
    }
    if (bFound) return fBest;
    return TER_NO_GROUND;
}

// The lowest of the nCount heights that is not below fMin, or TER_NO_GROUND.
static f32 CamScript_GetCoveringHeight(f32* pHeights, u32 nCount, f32 fMin) {
    f32 fBest = 10000000.0f;
    u8 bFound = 0;
    u32 i;

    if (nCount == 0) return TER_NO_GROUND;
    for (i = 0; i < nCount; i++) {
        if (pHeights[i] <= fBest && pHeights[i] >= fMin) {
            fBest = pHeights[i];
            bFound = 1;
        }
    }
    if (bFound) return fBest;
    return TER_NO_GROUND;
}

// Keeps the camera at pNew at least fClearance above the ground under it (the highest ground below
// it, else the lowest above). With bCheckPath, when the move from pOld crosses the ground (other
// than the one surface CamScript_IngoreCameraCollisionSurface excuses), the ground just under or
// over the crossing counts instead, and the answer is 1. pbFound: any ground under pNew at all
// (none answers 1); pfGround: the ground height used; pbRaised: pNew was raised. nPlayer is not read.
u8 CamScript_KeepAboveGround(int nPlayer, f32* pNew, f32* pOld, u8 bCheckPath, u8* pbFound, f32* pfGround,
                             u8* pbRaised, f32 fClearance) {
    f32 vHit[4];
    f32 vNormal[4];
    const TGD_MaterialInfo* aSurfaces[20];
    f32 aHeights[20];
    TGD_ObjectInstanceInfo* pObj;
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    u8 bCrossed = 0;
    u32 nHeights;
    u8 bHit;
    int nSurface;
    f32 fBelow;
    f32 fAbove;
    f32 fGround;

    if (pbRaised != NULL) {
        *pbRaised = 0;
    }
    if (pCourse == NULL) return 0;
    pCourse = Ter_GetTGD();    // fetched a second time
    nHeights = Ter_GetTerrainLayers(pCourse, pNew, aSurfaces, aHeights, 20);
    if (nHeights == 0) {
        if (pbFound != NULL) {
            *pbFound = 0;
        }
        return 1;
    }
    if (pbFound != NULL) {
        *pbFound = 1;
    }
    fBelow = CamScript_GetSupportingHeight(aHeights, nHeights, pNew[1]);
    fAbove = CamScript_GetCoveringHeight(aHeights, nHeights, pNew[1]);
    if (bCheckPath) {
        bHit = Ter_CheckForGroundCollision(pCourse, pOld, pNew, vHit, vNormal, aSurfaces, &pObj);
        if (bHit) {
            nSurface = ((u8*)aSurfaces[0] - (u8*)gSurfaceTypes) / sizeof(TGD_MaterialInfo);
        }
        if (bHit && !CamScript_IngoreCameraCollisionSurface(nSurface)) {
            bCrossed = 1;
            if (vNormal[1] > 0.0f) {
                vHit[1] -= 0.001f;
                fGround = CamScript_GetCoveringHeight(aHeights, nHeights, vHit[1]);
            } else {
                vHit[1] += 0.1f;
                fGround = CamScript_GetCoveringHeight(aHeights, nHeights, vHit[1]);
            }
            if (fGround < TER_MIN_GROUND_HEIGHT) {
                fGround = CamScript_GetSupportingHeight(aHeights, nHeights, vHit[1]);
            }
        } else {
            fGround = fBelow;
            if (fBelow < TER_MIN_GROUND_HEIGHT) {
                fGround = fAbove;
            }
        }
    } else {
        fGround = fBelow;
        if (fBelow < TER_MIN_GROUND_HEIGHT) {
            fGround = fAbove;
        }
    }
    if (!(fGround < TER_MIN_GROUND_HEIGHT) && pNew[1] - fGround < fClearance) {
        pNew[1] = fGround + fClearance;
        if (pbRaised != NULL) {
            *pbRaised = 1;
        }
    }
    if (pfGround != NULL) {
        *pfGround = fGround;
    }
    return bCrossed;
}

// Whether the camera may pass through surface n (a row of gSurfaceTypes) when
// CamScript_KeepAboveGround tests its path: only SURFACE_CAMERA_PASSES on hole 3 of Skillz.
static u8 CamScript_IngoreCameraCollisionSurface(int n) {
    if (n == SURFACE_CAMERA_PASSES && Game_GetCourse() == COURSE_SKILLZ && Game_GetCurHoleNum() == 2) {
        return 1;
    }
    return 0;
}

// The shot is of kind (nStateType) 6..10: the camera script sends those shots' field of view and blur to
// the player's second view (viewControllerID[1]) instead of the first. NULL is not.
static u8 CamScript_IsSecondViewShot(CameraChainLink* pShot) {
    if (pShot == NULL) return 0;
    if (pShot->nStateType >= 6 && pShot->nStateType <= 10) {
        return 1;
    }
    return 0;
}

// How much of its flight the ball has covered: 1 less its distance to the landing estimate (the
// script's vLandingEstimate) over the distance from the shot's start to it (0 at the start, 1 at
// the estimate); 1 when the start is on it.
f32 CamScript_EstimateBallFlightPercent(int nPlayer, CameraScriptSettings_t* pScript) {
    f32 vStart[4];
    f32 vBall[4];
    f32 fStart;
    f32 fBall;

    LLMath_Subtract3(pScript->vLandingEstimate, gPlayers[nPlayer].ball.vStart, vStart);
    LLMath_Subtract3(pScript->vLandingEstimate, gPlayers[nPlayer].ball.vPos, vBall);
    fStart = Math_Sqrt(LLMath_LengthSquared3(vStart));
    fBall = Math_Sqrt(LLMath_LengthSquared3(vBall));
    if (fStart > 0.0f) {
        return 1.0f - fBall / fStart;
    }
    return 1.0f;
}

// How much of the way from the shot's start to the pin the ball has covered, over the ground
// (0 at the start, 1 at the pin); 0 without a hole loaded. The script is not read
// (CamScript_LerpPercentToPinCameras passes it, as it does to CamScript_EstimateBallFlightPercent).
f32 CamScript_GetBallToPinPercent(int nPlayer, CameraScriptSettings_t* pScript) {
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    f32* pPin;
    f32 vStart[4];
    f32 vBall[4];
    f32 fStart;
    f32 fBall;

    if (pCourse == NULL) return 0.0f;
    pPin = &pCourse->pin[Game_CurrentPinSet()].x;
    LLMath_Subtract3(pPin, gPlayers[nPlayer].ball.vStart, vStart);
    LLMath_Subtract3(pPin, gPlayers[nPlayer].ball.vPos, vBall);
    vStart[1] = 0.0f;
    vBall[1] = 0.0f;
    fStart = Math_Sqrt(LLMath_LengthSquared3(vStart));
    fBall = Math_Sqrt(LLMath_LengthSquared3(vBall));
    if (fStart > 0.0f) {
        return 1.0f - fBall / fStart;
    }
    return 1.0f;
}

// Whether something would stand between the camera and the golfer if the script cut to pShot: a
// copy of the script is cut to it and run one frame, and the ground is tested from that camera to
// 1 above Player.Pos.
u8 CameraScript_WillGolferBeOccludedInThisView(int nPlayer, CameraChainLink* pShot,
                                               CameraScriptSettings_t* pScript) {
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    CameraScriptSettings_t script;
    CameraChainLink shot;
    CameraChainLink shotSaved;
    f32 vHit[4];
    f32 vNormal[4];
    f32 vCam[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 vSub[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 vGolfer[4];
    TGD_ObjectInstanceInfo* pObj;
    const TGD_MaterialInfo* pSurface;

    if (pCourse == NULL) return 0;
    Mem_cpy(&shot, pShot, sizeof(CameraChainLink));
    Mem_cpy(&script, pScript, sizeof(CameraScriptSettings_t));
    CameraScript_InterpToNewScript(&script, &shot, nPlayer, vCam, vSub, CAMINTERP_CUT, 0.0f, 100.0f,
                                   CAMEVENT_NONE,
                                   0.0f);
    CamScript_RunScript(nPlayer, vCam, vSub, &script, &shotSaved, 0, 0.0f);
    LLMath_CopyVec(gPlayers[nPlayer].Pos, vGolfer);
    vGolfer[1] += 1.0f;
    return Ter_CheckForGroundCollision(pCourse, vCam, vGolfer, vHit, vNormal, &pSurface, &pObj) != 0;
}

// Whether a shot that looks back at the golfer (CamScript_DoesScriptTrackGolfer: the ball's spot or
// one of his points) must be passed over for the player (1); 0 for any other shot and with the putter.
// Passed over for a CPU player, when the current shot does not follow the ball
// (CamScript_DoesScriptTrackBall), in double time, when the ball is coming down below 5, has
// bLanded set or has collided, or is within 40 of the pin (GameAnalysis_GetCurrentDistanceToPin).
// From the tee (lie 0) it is shown only for a full swing at 0.9 power or more with a club below 9
// aimed at the fairway on a par 4 or 5; from elsewhere only while GameBreaker is on or the aim is on
// SURFACE_GREEN, which is what the cup counts as.
u8 CamScript_SkipLookBackCam(CameraScriptSettings_t* pScript, CameraChainLink* pShot, int nPlayer) {
    if (!CamScript_DoesScriptTrackGolfer(pShot)) return 0;
    if (gPlayers[nPlayer].club == CLUB_PUTTER_e) return 0;
    if (PLR_IsAIPlayer(nPlayer)) return 1;
    if (pScript->pShot != NULL && !CamScript_DoesScriptTrackBall(pScript->pShot)) return 1;
    if (GameEffects_IsDoubleTimeOn()) return 1;
    if (gPlayers[nPlayer].ball.fHeight < 5.0f && gPlayers[nPlayer].ball.vVel[1] < 0.0f) return 1;
    if (gPlayers[nPlayer].ball.bLanded) return 1;
    if (gPlayers[nPlayer].ball.nCollideCount > 0) return 1;
    if (GameAnalysis_GetCurrentDistanceToPin(nPlayer) < 40.0f) return 1;
    if (gPlayers[nPlayer].ball.nLie == 0) {
        if (GM_GetHoleIndexPar(Game_GetCurHoleNum()) != 4 && GM_GetHoleIndexPar(Game_GetCurHoleNum())
            != 5) return 1;
        if (gPlayers[nPlayer].type != SHOT_TYPE_DRIVE_e) return 1;
        if (gPlayers[nPlayer].targetedSurfaceID != SURFACE_FAIRWAY) return 1;
        if (gPlayers[nPlayer].club >= 9) return 1;
        if (gPlayers[nPlayer].strength < 0.9f) return 1;
    } else if (!GameEffects_IsGameBreakerOn() && gPlayers[nPlayer].targetedSurfaceID != SURFACE_GREEN) {
        return 1;
    }
    return 0;
}

// Whether the player's camera offsets are mirrored for a left-handed golfer
// (Character_IsLeftHanded); never on the CrAP screen (game type 3). pShot is not read.
u8 CameraScript_FlipCameraForLefty(int nPlayer, CameraChainLink* pShot) {
    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        return 0;
    }
    return Character_IsLeftHanded(gPlayers[nPlayer].pCharacterAnim) != 0;
}

// a - b into out (three floats)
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

// a + b into out (three floats)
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

// Sets the camera's field of view and updates what is derived from it
// (CA_vUpdateInternalFieldOfViewData).
void CA_vSetCameraFieldOfView(CA_SCamera* pLens, f32 fFov) {
    pLens->fFov = fFov;
    CA_vUpdateInternalFieldOfViewData(pLens);
}

// Turns half time, the half-speed slow motion, on or off.
void GameEffects_SetHalfTime(u8 bOn, int nPlayer) {
    gGameEffects.nSlowFrameInterval = 2;
    if (bOn) {
        if (!gGameEffects.bHalfTime) {
            EVENT_Trigger(nPlayer, kEventID_SlowMotionStart, gPlayers[nPlayer].Pos, -1);
            gGameEffects.bHalfTime = bOn;
            gGameEffects.nSlowFrames = 0;
        }
    } else if (gGameEffects.bHalfTime) {
        EVENT_Trigger(nPlayer, kEventID_SlowMotionEnd, gPlayers[nPlayer].Pos, -1);
        gGameEffects.bHalfTime = bOn;
    }
}

// Turns double time, twice the normal speed, on or off.
void GameEffects_SetDoubleTime(u8 bOn, int nPlayer) {
    if (bOn) {
        if (!gGameEffects.bDoubleTime) {
            EVENT_Trigger(nPlayer, kEventID_FastMotionStart, gPlayers[nPlayer].Pos, -1);
            gGameEffects.bDoubleTime = bOn;
        }
    } else if (gGameEffects.bDoubleTime) {
        EVENT_Trigger(nPlayer, kEventID_FastMotionEnd, gPlayers[nPlayer].Pos, -1);
        gGameEffects.bDoubleTime = bOn;
    }
}

u8 GameEffects_IsGameBreakerOn(void) {
    return gGameEffects.bGameBreaker;
}

static u8 GameEffects_IsDoubleTimeOn(void) {
    return gGameEffects.bDoubleTime;
}

// The shot looks at the ball: its nLookAtKind is CAMPOINT_BALL, CAMPOINT_BALL_GROUND..CAMPOINT_BALL_EXACT
// or CAMPOINT_BALL_AHEAD (see CamScript_GetLookAtPoint).
u8 CamScript_DoesScriptTrackBall(CameraChainLink* pShot) {
    u8 nKind = pShot->nLookAtKind;

    if (nKind == CAMPOINT_BALL
        || (u8)(nKind - CAMPOINT_BALL_GROUND) <= CAMPOINT_BALL_EXACT - CAMPOINT_BALL_GROUND
        || nKind == CAMPOINT_BALL_AHEAD) {
        return 1;
    }
    return 0;
}
