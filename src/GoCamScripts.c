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
static u8   CamScript_IsSecondViewShot(CameraChainLink* script);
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
                                     CameraScriptSettings_t* settings, f32* origPosition, f32 timeStep);
static void CameraScript_GoToNewScript(CameraScriptSettings_t* settings, CameraChainLink* newLink,
                                       int ePlayerID, f32* cameraOrigin, f32* lookAt,
                                       CameraChainLink* linkStorage);
static void CamScript_CheckOutOfBounds(CameraScriptSettings_t* settings, f32* cameraOrigin, f32* lookAt,
                                       int ePlayerID, CameraChainLink* linkStorage, f32* origPos,
                                       u8 snapToScript);
static void CamScript_UpdateFairwayCam(CameraScriptSettings_t* settings, f32* cameraOrigin, f32* lookAt,
                                       int ePlayerID);
static void CamScript_CheckFlagCollision(CameraScriptSettings_t* settings, f32* cameraOrigin, f32* lookAt,
                                         int ePlayerID, CameraChainLink* scriptStorage, f32* origCamPos);
static u8   CamScript_CheckObstructedCamera(f32* cameraOrigin, int ePlayerID);
static u8   CameraScript_DontUpdateCameraDuringSlowMo(CameraScriptSettings_t* settings, int ePlayerID);
static void CamScript_GetNearestAIPoint(f32* fromVec, f32* point);
static f32  CameraScript_GetSmoothTimeParam(CameraScriptSettings_t* settings);
static u8   GameEffects_IsDoubleTimeOn(void);
static u8   CamScript_IngoreCameraCollisionSurface(int surfaceID);
static u8   CamScript_PlayableSurface(const TGD_MaterialInfo* pMaterialInfo);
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
        if (!upOnly || gPlayers[playerID].ball.collideCount > 0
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
    LLMath_Scale3(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vCamPos, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, cameraOrigin);
    CamScript_GetLookAtPoint(script, ePlayerID, settings->vLookAt, settings->vCamPos, settings, origPos,
                             timeStep);
    CamScript_GetLookAtPoint(nextScript, ePlayerID, settings->vNextLookAt, settings->vNextCamPos, settings,
                             origPos, timeStep);
    LLMath_Subtract3(settings->vNextLookAt, settings->vLookAt, lerpVector);
    LLMath_Scale3(timeParam, lerpVector, posAlongLerpVector);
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
    LLMath_Scale3(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vCamPos, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, cameraOrigin);
    CamScript_GetLookAtPoint(script, ePlayerID, settings->vLookAt, settings->vCamPos, settings, origPos,
                             timeStep);
    CamScript_GetLookAtPoint(nextScript, ePlayerID, settings->vNextLookAt, settings->vNextCamPos, settings,
                             origPos, timeStep);
    LLMath_Subtract3(settings->vNextLookAt, settings->vLookAt, lerpVector);
    LLMath_Scale3(timeParam, lerpVector, posAlongLerpVector);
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
    LLMath_Scale3(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vCamPos, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, cameraOrigin);
    CamScript_GetLookAtPoint(script, ePlayerID, settings->vLookAt, settings->vCamPos, settings, origPos,
                             timeStep);
    CamScript_GetLookAtPoint(nextScript, ePlayerID, settings->vNextLookAt, settings->vNextCamPos, settings,
                             origPos, timeStep);
    LLMath_Subtract3(settings->vNextLookAt, settings->vLookAt, lerpVector);
    LLMath_Scale3(timeParam, lerpVector, posAlongLerpVector);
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
    LLMath_Scale3(timeParam, lerpVector, posAlongLerpVector);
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
    LLMath_CrossProduct3W0(camToLook1, camToLook2, rotationAxis);
    if (0.0f != rotationAxis[0] || 0.0f != rotationAxis[1] || 0.0f != rotationAxis[2]) {
        LLMath_Normalize3(rotationAxis, rotationAxis);
    }
    LLMath_Scale3(rotAngle, rotationAxis, rotationAxis);
    Quat_BuildFromVector(rotationAxis, rotationQuat);
    camToLook1[3] = 0.0f;
    Quat_RotateVector(rotationQuat, camToLook1, lookAt);
    if (0.0f != lookAt[0] || 0.0f != lookAt[1] || 0.0f != lookAt[2]) {
        LLMath_Normalize3(lookAt, lookAt);
    }
    distToLook1 = Math_Sqrt(LLMath_LengthSquared3(vLookToCam1));
    distToLook2 = Math_Sqrt(LLMath_LengthSquared3(vLookToCam2));
    LLMath_Scale3(timeParam * (distToLook2 - distToLook1) + distToLook1, lookAt, lookAt);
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
    LLMath_Scale3(timeParam, lerpVector, posAlongLerpVector);
    LLMath_Add3(posAlongLerpVector, settings->vCamPos, posAlongLerpVector);
    vec4flt_Copy3(posAlongLerpVector, cameraOrigin);
    LLMath_Subtract3(settings->vCamPos, settings->vLookAt, vLookToCam1);  // not read
    CamScript_GetLookAtPoint(script, ePlayerID, settings->vLookAt, settings->vCamPos, settings, origPos,
                             timeStep);
    LLMath_Subtract3(settings->vLookAt, settings->vCamPos, camToLook1);
    if (0.0f != camToLook1[0] || 0.0f != camToLook1[1] || 0.0f != camToLook1[2]) {
        LLMath_Normalize3(camToLook1, camToLook1);
    }
    LLMath_Subtract3(gPlayers[ePlayerID].ball.location, settings->vCamPos, vCamToBall);
    vCamToBall[1] = 0.0f;
    LLMath_Scale3(Math_Sqrt(LLMath_LengthSquared3(vCamToBall)), camToLook1, camToLook1);
    LLMath_Add3(camToLook1, settings->vCamPos, camToLook1);
    CamScript_GetLookAtPoint(nextScript, ePlayerID, settings->vNextLookAt, settings->vNextCamPos, settings,
                             origPos, timeStep);
    LLMath_Subtract3(settings->vNextLookAt, camToLook1, lerpVector);
    LLMath_Scale3(timeParam, lerpVector, posAlongLerpVector);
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
    LLMath_Scale3(timeParam, lerpVector, posAlongLerpVector);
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
    LLMath_Scale3(halfwayTimeParam, lerpVector, posAlongLerpVector);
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
        LLMath_Scale3(0.5f, lerpVector, posAlongLerpVector);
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
                                     CameraScriptSettings_t* settings, f32* origPosition, f32 timeStep) {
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
            CameraScript_LagBallFlight(ePlayerID, lookAt, position, link, settings, origPosition, timeStep);
        }
        break;
    case CAMPOINT_BALL_AHEAD:
        vec4flt_Copy3(gPlayers[ePlayerID].ball.linearVelocity, xzVelocity);
        xzVelocity[1] = 0.0f;
        LLMath_Scale3(link->fLookSideOffset, xzVelocity, xzVelocity);
        xzVelocity[1] = link->fLookUpOffset * gPlayers[ePlayerID].ball.linearVelocity[1];
        LLMath_Add3(gPlayers[ePlayerID].ball.location, xzVelocity, targetPos);
        if (CameraScript_SnapToScript(settings, link)) {
            vec4flt_Copy3(targetPos, lookAt);
        } else {
            CameraScript_LagTargetPoint(ePlayerID, lookAt, position, targetPos, link, settings, timeStep,
                                        gpCamTuning->fBallLagAngle);
        }
        CameraScript_KeepPointInView(ePlayerID, position, lookAt, gPlayers[ePlayerID].ball.location, settings,
                                     gpCamTuning->fBallLagAngle);
        break;
    case CAMPOINT_BALL_EXACT:
        vec4flt_Copy3(gPlayers[ePlayerID].ball.location, lookAt);
        break;
    case CAMPOINT_BALL_GROUND:
        if (CameraScript_SnapToScript(settings, link)) {
            vec4flt_Copy3(gPlayers[ePlayerID].ball.location, lookAt);
            lookAt[1] -= gPlayers[ePlayerID].ball.altitude;
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        } else if (GameEffects_BallUpdatesThisFrame(ePlayerID) != 0) {
            vec4flt_Copy3(gPlayers[ePlayerID].ball.location, ballPosition);
            ballPosition[1] -= gPlayers[ePlayerID].ball.altitude;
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
        LLMath_Scale3(0.5f, footCenterPos, footCenterPos);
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
        LLMath_Scale3(0.5f, footCenterPos, footCenterPos);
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
        Character_GetBonePos(gPlayers[ePlayerID].pCharacterAnim, SKEL_BONE_ROOT, waistPos);
        vec4flt_Copy3(waistPos, lookAt);
        if (CameraScript_FlipCameraForLefty(ePlayerID, link)) {
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, -link->fLookSideOffset);
        } else {
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        }
        break;
    case CAMPOINT_GOLFER_WAIST_LAGGED:
        Character_GetBonePos(gPlayers[ePlayerID].pCharacterAnim, SKEL_BONE_ROOT, waistPos);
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
        Character_GetBonePos(gPlayers[ePlayerID].pCharacterAnim, SKEL_BONE_HEAD, headPos);
        vec4flt_Copy3(headPos, lookAt);
        if (CameraScript_FlipCameraForLefty(ePlayerID, link)) {
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, -link->fLookSideOffset);
        } else {
            CameraScript_OffsetLookVector(lookAt, position, link->fLookUpOffset, link->fLookSideOffset);
        }
        break;
    case CAMPOINT_GOLFER_HEAD_LAGGED:
        Character_GetBonePos(gPlayers[ePlayerID].pCharacterAnim, SKEL_BONE_HEAD, headPos);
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
        distRate = 1.0f / CA_fGetCameraFieldOfViewRatio(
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
            LLMath_Scale3(minMarkerDist, posToDest, posToDest);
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
        LLMath_CrossProduct3W0(posToLook, posToDest, rotationAxis);
        if (0.0f != rotationAxis[0] || 0.0f != rotationAxis[1] || 0.0f != rotationAxis[2]) {
            LLMath_Normalize3(rotationAxis, rotationAxis);
        }
        LLMath_Scale3(angleDiff, rotationAxis, rotationAxis);
        Quat_BuildFromVector(rotationAxis, rotationQuat);
        posToLook[3] = 0.0f;
        Quat_RotateVector(rotationQuat, posToLook, posToDest);
        if (0.0f != posToDest[0] || 0.0f != posToDest[1] || 0.0f != posToDest[2]) {
            LLMath_Normalize3(posToDest, posToDest);
        }
        LLMath_Scale3(posToDestLength, posToDest, posToDest);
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
        LLMath_Scale3((f32)(i + 1) / (f32)iBallUpdatesThisFrame, oldToNewBall, oldToNewBall);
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
            if (gPlayers[ePlayerID].ball.altitude <= 0.15f) {
                lookDiff[1] *= gpCamTuning->fBallLagLowShare;
            } else if (!(gPlayers[ePlayerID].ball.altitude > 10.0f)) {
                lookDiff[1] *= (1.0f - gpCamTuning->fBallLagLowShare)
                        * ((gPlayers[ePlayerID].ball.altitude - 0.15f) / 10.0f)
                            + gpCamTuning->fBallLagLowShare;
            }
        }
        LLMath_Scale3(scaleAmount, lookDiff, lookDiff);
        LLMath_Add3(lookDiff, lookAt, lookAt);
        vec4flt_Copy3(lookAt, origLook);
    }
    if (settings->bFairwayFix) {
        CameraScript_KeepPointInView(ePlayerID, position, lookAt, ballPosition, settings,
                                     gpCamTuning->fBallLagAngle);
    } else {
        CameraScript_KeepPointInView(ePlayerID, position, lookAt, gPlayers[ePlayerID].ball.location, settings,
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
        LLMath_Scale3(scaleAmount, lookDiff, lookDiff);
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
// When the brought-back spot has no ground, the place the line met the ground is kept. Where no ground is
// found at all the estimate stays as it was.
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
    PhysicsBall_t* bestBall;
    TGD_TerrainInfo* pTerrainGameData;
    f32 fGoUpAmount;
    f32 startToEndDist;
    f32 estimatedShotDist;
    f32 endHeight;
    f32 frictionAmount;

    vec4flt_Copy3(gPlayers[ePlayerID].bouncePos, targetPos);
    if (gSession.nSplitScreen == 0
        && (gPlayers[ePlayerID].estimatedBall.state == PHYSICS_BALLSTATE_BallDead_e
            || gPlayers[ePlayerID].estimatedBall.state == PHYSICS_BALLSTATE_BallWaiting_e
            || gPlayers[ePlayerID].estimatedBall.state == PHYSICS_BALLSTATE_BallOutOfBounds_e)) {
        vec4flt_Copy3(gPlayers[ePlayerID].estimatedBall.location, settings->vLandingEstimate);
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
    vec4flt_Copy3(bestBall->location, ballEstimate);
    if (bestBall->state == PHYSICS_BALLSTATE_BallFlying_e) {
        vec4flt_Copy3(bestBall->linearVelocity, ballVel);
        if (0.0f != ballVel[0] || 0.0f != ballVel[1] || 0.0f != ballVel[2]) {
            if (ballVel[1] >= 0.0f) {
                fGoUpAmount = bestBall->linearVelocity[1] / BALL_GRAVITY;
                LLMath_Normalize3(ballVel, estimatedLand);
                LLMath_Scale3(fGoUpAmount, estimatedLand, ballUp);
                LLMath_Add3(ballEstimate, ballUp, ballEstimate);
                ballVel[1] = 0.0f;
            }
            ballVel[1] -= powf(bestBall->altitude, 0.7f) / 1.4f;
            LLMath_Normalize3(ballVel, ballVel);
            LLMath_Scale3(200.0f, ballVel, ballVel);
            LLMath_Add3(ballEstimate, ballVel, estimatedLand);
            pTerrainGameData = Ter_GetTGD();
            if (Ter_CheckForGroundCollision(pTerrainGameData, ballEstimate, estimatedLand, estimatedCollision,
                                            surfaceNormal, &pSurfaceInfo, &pSurfaceObject)) {
                LLMath_Subtract3(estimatedCollision, bestBall->initialShotPosition, startToEnd);
                startToEndDist = Math_Sqrt(LLMath_LengthSquared3(startToEnd));
                estimatedShotDist = EXPERT_PlrClubDistance(ePlayerID, gPlayers[ePlayerID].type,
                                                           gPlayers[ePlayerID].club);
                estimatedShotDist *= Physics_GetLiePowerPercentage(&gPlayers[ePlayerID].ball);
                estimatedShotDist *= SW_vGetShotPower(ePlayerID);
                if (estimatedShotDist < startToEndDist - 50.0f) {
                    LLMath_Normalize3(startToEnd, startToEnd);
                    LLMath_Scale3(estimatedShotDist, startToEnd, startToEnd);
                    LLMath_Add3(bestBall->initialShotPosition, startToEnd, startToEnd);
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
        vec4flt_Copy3(bestBall->linearVelocity, estimatedLand);
        frictionAmount = 5.0f * Physics_GetLiePowerPercentage(&gPlayers[ePlayerID].ball);
        LLMath_Scale3(frictionAmount, estimatedLand, estimatedLand);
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
        vec4flt_Copy3(gPlayers[ePlayerID].ball.location, settings->vCamPos);
    }
    if (settings->pNextShot != NULL && settings->pShot->nToPoint == CAMPOINT_FAIRWAY_CAM) {
        vec4flt_Copy3(gPlayers[ePlayerID].ball.location, settings->vNextCamPos);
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
// with an interpTime and a current shot makes it the next shot, reached from the current one; when another
// next shot was waiting, from the camera as it is instead (pRecordShot), unless one of the three shots is
// pRecordShot. The move takes longer when it would go faster than maxSpeed. Without an interpTime or a
// current shot it starts at once, its follow-on next. timeTrigger is the event the script asks for after
// timeTriggerTime. In single view the time mode of the shot that is then current (newLink only if it
// started at once) sets half time, double time and the camera matrix mode.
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
            vec4flt_Copy3(gPlayers[ePlayerID].ball.location, settings->vNextCamPos);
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
            vec4flt_Copy3(gPlayers[ePlayerID].ball.location, settings->vCamPos);
        }
        if (settings->pNextShot != NULL && settings->pShot->nToPoint == CAMPOINT_FAIRWAY_CAM) {
            vec4flt_Copy3(gPlayers[ePlayerID].ball.location, settings->vNextCamPos);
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
        heightScale *= CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera());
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

    maxAngle *= CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera());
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
        LLMath_CrossProduct3W0(posToLookNormalized, posToTargetNormalized, rotationAxis);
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

// The swing camera (CAMSTATE_SWING) or an alternate one (CAMSTATE_ALT_SWING_1..5), looking along the aim:
// on the level, the direction from Player.Pos to the aim and the one from the camera to Player.Pos agree
// past the tuning's fDefaultSwingCamMinDot.
u8 CameraScript_IsDefaultSwingCam(CameraChainLink* link, int ePlayerID, f32* camOrigin) {
    f32 playerToAim[4];
    f32 camToPlayer[4];
    f32* pPlayerPos;

    if (link == NULL) return 0;
    if (link->nStateType != CAMSTATE_SWING
        && (link->nStateType < CAMSTATE_ALT_SWING_1 || link->nStateType > CAMSTATE_ALT_SWING_5)) {
        return 0;
    }
    pPlayerPos = gPlayers[ePlayerID].Pos;
    LLMath_Subtract3(gPlayers[ePlayerID].bouncePos, pPlayerPos, playerToAim);
    playerToAim[1] = 0.0f;
    if (0.0f != playerToAim[0] || 0.0f != playerToAim[1] || 0.0f != playerToAim[2]) {
        LLMath_Normalize3(playerToAim, playerToAim);
    }
    LLMath_Subtract3(pPlayerPos, camOrigin, camToPlayer);
    camToPlayer[1] = 0.0f;
    if (0.0f != camToPlayer[0] || 0.0f != camToPlayer[1] || 0.0f != camToPlayer[2]) {
        LLMath_Normalize3(camToPlayer, camToPlayer);
    }
    if (LLMath_DotProduct3(camToPlayer, playerToAim) > gpCamTuning->fDefaultSwingCamMinDot) return 1;
    return 0;
}

// Whether the camera holds still because the ball makes no update this frame (slow motion). Only for a
// script whose current shot, or next one while blending to it, looks at the ball (CAMPOINT_BALL,
// CAMPOINT_BALL_GROUND).
static u8 CameraScript_DontUpdateCameraDuringSlowMo(CameraScriptSettings_t* settings, int ePlayerID) {
    if (settings->pShot == NULL) {
        return 0;
    }
    if ((settings->pShot->nLookAtKind == CAMPOINT_BALL
         || settings->pShot->nLookAtKind == CAMPOINT_BALL_GROUND)
        && GameEffects_BallUpdatesThisFrame(ePlayerID) < 1) {
        return 1;
    }
    if (settings->pNextShot == NULL || settings->nInterpType == CAMINTERP_CUT) {
        return 0;
    }
    if ((settings->pNextShot->nLookAtKind == CAMPOINT_BALL
         || settings->pNextShot->nLookAtKind == CAMPOINT_BALL_GROUND)
        && GameEffects_BallUpdatesThisFrame(ePlayerID) < 1) {
        return 1;
    }
    return 0;
}

// Whether the camera is in a bad spot: at a course object or, with the flagstick in, close to the pin and
// not far above it (the tuning's fFlagClearDist and fFlagClearHeight).
static u8 CamScript_CheckObstructedCamera(f32* cameraOrigin, int ePlayerID) {
    f32 camToCup[4];
    int currentPin = Game_CurrentPinSet();
    TGD_TerrainInfo* pTerrainGameData = Ter_GetTGD();
    u8 obstructed;
    f32 camToCupDist;

    if (pTerrainGameData == NULL) return 0;
    obstructed = Ter_CheckObjectAndHazardObstruction(cameraOrigin, 0.0f, 1, 0, 0.0f, 0, 0.0f);
    if (!obstructed
        && !ViewController_GetIndexedViewController(gPlayers[ePlayerID].viewControllerID[0])->bFlagOut) {
        LLMath_Subtract3(cameraOrigin, &pTerrainGameData->pin[currentPin].x, camToCup);
        camToCup[1] = 0.0f;
        camToCupDist = Math_Sqrt(LLMath_LengthSquared3(camToCup));
        camToCupDist *= CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera());
        if (camToCupDist < gpCamTuning->fFlagClearDist
            && cameraOrigin[1] - pTerrainGameData->pin[currentPin].y < gpCamTuning->fFlagClearHeight) {
            obstructed = 1;
        }
    }
    return obstructed;
}

// Puts the camera back on the fairway (CamScript_PutBackOnFairway) when there is no ground under it
// (bNoGround), or when it is outside the hole's placement outline (PlaceBall_GetPlaceBallNetwork) and the
// ball is not heading across that outline. The outline counts only on the script's first frame
// (snapToScript) or once the camera has run the tuning's fOutOfBoundsDelay and the script half a second.
// Only for a ball-flight shot (the next one when there is one), and not while time is frozen for a camera
// (GolfCamera_IsFreezeTimeActive).
static void CamScript_CheckOutOfBounds(CameraScriptSettings_t* settings, f32* cameraOrigin, f32* lookAt,
                                       int ePlayerID, CameraChainLink* linkStorage, f32* origPos,
                                       u8 snapToScript) {
    f32 endPoint[4];
    TNetwork* network;
    u8 quickCut = 0;

    if (Ter_GetTGD() == NULL) return;
    if (!snapToScript && settings->fCamTime < gpCamTuning->fOutOfBoundsDelay) {
        quickCut = 1;  // too early to leave the shot
    }
    if (GolfCamera_IsFreezeTimeActive()) return;
    if (settings->pShot != NULL) {
        if (settings->pNextShot != NULL) {
            if (settings->pNextShot->nStateType != CAMSTATE_BALL_FLIGHT) return;
        } else if (settings->pShot->nStateType != CAMSTATE_BALL_FLIGHT) {
            return;
        }
    }
    if (!quickCut && (snapToScript || settings->fScriptTime > 0.5f)) {
        network = PlaceBall_GetPlaceBallNetwork();
        if (network != NULL && wn_PnPoly(cameraOrigin, network, network->nNumNodes) == 0) {
            LLMath_Add3(gPlayers[ePlayerID].ball.linearVelocity, gPlayers[ePlayerID].ball.location, endPoint);
            if (!Network_RayNetworkDoesIntersect(gPlayers[ePlayerID].ball.location, endPoint, network,
                                                 network->nNumNodes)) {
                CamScript_PutBackOnFairway(settings, cameraOrigin, lookAt, ePlayerID, linkStorage, origPos);
            }
        }
    }
    if (settings->bNoGround) {
        CamScript_PutBackOnFairway(settings, cameraOrigin, lookAt, ePlayerID, linkStorage, origPos);
    }
}

// Finds the camera a spot on the fairway. The choices are the AI target nearest the ball, the one nearest
// the player's target and a spot 3 past the pin (as seen from Player.Pos). The one nearest the ball comes
// first; the first that sees the ball from a direction different enough from origCamPos's (the tuning's
// fFairwaySpotMaxDot) is taken, else the AI target nearest the point halfway from the first tee to the pin.
// A spot within 2 of the pin is moved to 2 behind it, as seen from the ball. terrainHeight (unless NULL)
// gets the ground height there, and cameraOrigin the spot at the tuning's fFairwayCamHeight over it; where
// there is no ground cameraOrigin stays as it is. settings, lookAt and linkStorage are not read.
void CamScript_GetCameraOnFairwayPos(CameraScriptSettings_t* settings, f32* cameraOrigin, f32* lookAt,
                                     int ePlayerID, CameraChainLink* linkStorage, f32* origCamPos,
                                     f32* terrainHeight) {
    f32 ballCamLocation[4];
    f32 targetCamLocation[4];
    f32 pinCamLocation[4];
    f32 newCamLocation[4];
    f32 camLookDir[4];
    f32 newCamLookDir[4];
    f32 teeToPin[4];
    f32 firstChoiceCamPos[4];
    f32 secondChoiceCamPos[4];
    f32 thirdChoiceCamPos[4];
    f32 camToBall[4];
    u8 goodSpotFound = 0;
    TGD_TerrainInfo* pTerrainGameData = Ter_GetTGD();
    f32* pPin;
    int currentCup;
    f32 ballCamDist;
    f32 targetCamDist;
    f32 pinCamDist;
    f32 fGroundHeight;

    if (pTerrainGameData == NULL) return;
    currentCup = Game_CurrentPinSet();
    LLMath_Subtract3(gPlayers[ePlayerID].ball.location, origCamPos, camLookDir);
    camLookDir[1] = 0.0f;
    if (0.0f != camLookDir[0] || 0.0f != camLookDir[1] || 0.0f != camLookDir[2]) {
        LLMath_Normalize3(camLookDir, camLookDir);
    }
    CamScript_GetNearestAIPoint(gPlayers[ePlayerID].ball.location, ballCamLocation);
    CamScript_GetNearestAIPoint(gPlayers[ePlayerID].targetPos, targetCamLocation);
    pPin = &pTerrainGameData->pin[currentCup].x;
    LLMath_Subtract3(pPin, gPlayers[ePlayerID].Pos, pinCamLocation);
    newCamLocation[1] = 0.0f;
    if (0.0f != pinCamLocation[0] || 0.0f != pinCamLocation[1] || 0.0f != pinCamLocation[2]) {
        LLMath_Normalize3(pinCamLocation, pinCamLocation);
    }
    LLMath_Scale3(3.0f, pinCamLocation, pinCamLocation);
    LLMath_Add3(pPin, pinCamLocation, pinCamLocation);

    LLMath_Subtract3(gPlayers[ePlayerID].ball.location, ballCamLocation, camToBall);
    camToBall[1] = 0.0f;
    ballCamDist = Math_Sqrt(LLMath_LengthSquared3(camToBall));
    LLMath_Subtract3(gPlayers[ePlayerID].ball.location, targetCamLocation, camToBall);
    camToBall[1] = 0.0f;
    targetCamDist = Math_Sqrt(LLMath_LengthSquared3(camToBall));
    LLMath_Subtract3(gPlayers[ePlayerID].ball.location, pinCamLocation, camToBall);
    camToBall[1] = 0.0f;
    pinCamDist = Math_Sqrt(LLMath_LengthSquared3(camToBall));
    // the three spots in order of their distance from the ball
    if (ballCamDist <= targetCamDist) {
        if (ballCamDist <= pinCamDist) {
            vec4flt_Copy3(ballCamLocation, firstChoiceCamPos);
            if (pinCamDist <= targetCamDist) {
                vec4flt_Copy3(pinCamLocation, secondChoiceCamPos);
                vec4flt_Copy3(targetCamLocation, thirdChoiceCamPos);
            } else {
                vec4flt_Copy3(targetCamLocation, secondChoiceCamPos);
                vec4flt_Copy3(pinCamLocation, thirdChoiceCamPos);
            }
        } else {
            vec4flt_Copy3(pinCamLocation, firstChoiceCamPos);
            vec4flt_Copy3(ballCamLocation, secondChoiceCamPos);
            vec4flt_Copy3(targetCamLocation, thirdChoiceCamPos);
        }
    } else if (ballCamDist <= pinCamDist) {
        vec4flt_Copy3(targetCamLocation, firstChoiceCamPos);
        vec4flt_Copy3(ballCamLocation, secondChoiceCamPos);
        vec4flt_Copy3(pinCamLocation, thirdChoiceCamPos);
    } else if (pinCamDist <= targetCamDist) {
        vec4flt_Copy3(pinCamLocation, firstChoiceCamPos);
        vec4flt_Copy3(targetCamLocation, secondChoiceCamPos);
        vec4flt_Copy3(ballCamLocation, thirdChoiceCamPos);
    } else {
        vec4flt_Copy3(targetCamLocation, firstChoiceCamPos);
        vec4flt_Copy3(pinCamLocation, secondChoiceCamPos);
        vec4flt_Copy3(ballCamLocation, thirdChoiceCamPos);
    }

    vec4flt_Copy3(firstChoiceCamPos, newCamLocation);
    LLMath_Subtract3(gPlayers[ePlayerID].ball.location, newCamLocation, newCamLookDir);
    newCamLookDir[1] = 0.0f;
    if (0.0f != newCamLookDir[0] || 0.0f != newCamLookDir[1] || 0.0f != newCamLookDir[2]) {
        LLMath_Normalize3(newCamLookDir, newCamLookDir);
    }
    if (LLMath_DotProduct3(newCamLookDir, camLookDir) < gpCamTuning->fFairwaySpotMaxDot) {
        goodSpotFound = 1;
    }
    if (!goodSpotFound) {
        vec4flt_Copy3(secondChoiceCamPos, newCamLocation);
        LLMath_Subtract3(gPlayers[ePlayerID].ball.location, newCamLocation, newCamLookDir);
        newCamLookDir[1] = 0.0f;
        if (0.0f != newCamLookDir[0] || 0.0f != newCamLookDir[1] || 0.0f != newCamLookDir[2]) {
            LLMath_Normalize3(newCamLookDir, newCamLookDir);
        }
        if (LLMath_DotProduct3(newCamLookDir, camLookDir) < gpCamTuning->fFairwaySpotMaxDot) {
            goodSpotFound = 1;
        }
    }
    if (!goodSpotFound) {
        vec4flt_Copy3(thirdChoiceCamPos, newCamLocation);
        LLMath_Subtract3(gPlayers[ePlayerID].ball.location, newCamLocation, newCamLookDir);
        newCamLookDir[1] = 0.0f;
        if (0.0f != newCamLookDir[0] || 0.0f != newCamLookDir[1] || 0.0f != newCamLookDir[2]) {
            LLMath_Normalize3(newCamLookDir, newCamLookDir);
        }
        if (LLMath_DotProduct3(newCamLookDir, camLookDir) < gpCamTuning->fFairwaySpotMaxDot) {
            goodSpotFound = 1;
        }
    }
    if (!goodSpotFound) {
        LLMath_Subtract3(pPin, &pTerrainGameData->tee[0].x, teeToPin);
        LLMath_Scale3(0.5f, teeToPin, teeToPin);
        LLMath_Add3(&pTerrainGameData->tee[0].x, teeToPin, teeToPin);
        CamScript_GetNearestAIPoint(teeToPin, newCamLocation);
    }
    LLMath_Subtract3(pPin, newCamLocation, pinCamLocation);
    pinCamLocation[1] = 0.0f;
    if ((f32)Math_Sqrt(LLMath_LengthSquared3(pinCamLocation)) < 2.0f) {
        LLMath_Subtract3(pPin, gPlayers[ePlayerID].ball.location, ballCamLocation);
        ballCamLocation[1] = 0.0f;
        if (0.0f != ballCamLocation[0] || 0.0f != ballCamLocation[1] || 0.0f != ballCamLocation[2]) {
            LLMath_Normalize3(ballCamLocation, ballCamLocation);
        }
        LLMath_Scale3(2.0f, ballCamLocation, ballCamLocation);
        LLMath_Add3(pPin, ballCamLocation, newCamLocation);
    }
    fGroundHeight = CamScript_GuessBestPlayableHeight(newCamLocation, NULL);
    if (terrainHeight != NULL) {
        *terrainHeight = fGroundHeight;
    }
    if (!(fGroundHeight < TER_MIN_GROUND_HEIGHT)) {
        newCamLocation[1] = fGroundHeight + gpCamTuning->fFairwayCamHeight;
        LLMath_CopyVec(newCamLocation, cameraOrigin);
    }
}

// Raises a camera close to the pin (the level distance, scaled by the lens, under the tuning's
// fFlagClearDist) towards fFlagClearHeight above it, more the closer it is. Not with the flagstick out or
// during a fairway fix.
static void CamScript_CheckFlagCollision(CameraScriptSettings_t* settings, f32* cameraOrigin, f32* lookAt,
                                         int ePlayerID, CameraChainLink* scriptStorage, f32* origCamPos) {
    f32 camToCup[4];
    int currentPin = Game_CurrentPinSet();
    TGD_TerrainInfo* pTerrainGameData = Ter_GetTGD();
    f32 camToCupDist;
    f32 fHeightAboveCup;

    if (pTerrainGameData == NULL) return;
    if (settings->bFairwayFix) return;
    if (ViewController_GetIndexedViewController(gPlayers[ePlayerID].viewControllerID[0])->bFlagOut) return;
    LLMath_Subtract3(cameraOrigin, &pTerrainGameData->pin[currentPin].x, camToCup);
    camToCup[1] = 0.0f;
    camToCupDist = Math_Sqrt(LLMath_LengthSquared3(camToCup));
    camToCupDist *= CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera());
    if (camToCupDist < gpCamTuning->fFlagClearDist) {
        if (cameraOrigin[1] - pTerrainGameData->pin[currentPin].y < gpCamTuning->fFlagClearHeight) {
            fHeightAboveCup = cameraOrigin[1] - pTerrainGameData->pin[currentPin].y;
            cameraOrigin[1] += (gpCamTuning->fFlagClearHeight - fHeightAboveCup)
                    * (1.0f - camToCupDist / gpCamTuning->fFlagClearDist);
        }
    }
}

// Cuts the script to a still shot from a spot on the fairway (CamScript_GetCameraOnFairwayPos), made in
// linkStorage: it looks at the ball with the tuning's field of view fFairwayCamFov, at normal speed, with
// no shake, depth of field or blur. The script's fGroundHeight is the ground there, at least the course's
// floor, and bFairwayFix marks the fairway fix. The lens takes the new field of view at once.
void CamScript_PutBackOnFairway(CameraScriptSettings_t* settings, f32* cameraOrigin, f32* lookAt,
                                int ePlayerID, CameraChainLink* linkStorage, f32* origCamPos) {
    f32 terrainHeight;
    f32 fFieldOfView;

    CamScript_GetCameraOnFairwayPos(settings, cameraOrigin, lookAt, ePlayerID, linkStorage, origCamPos,
                                    &terrainHeight);
    CameraScript_RecordCurrentCam(linkStorage, cameraOrigin, lookAt, ePlayerID, settings, 0);
    settings->pShot = linkStorage;
    settings->pNextShot = NULL;
    settings->fCamTime = 0.0f;
    settings->pShot->nLookAtKind = CAMPOINT_BALL;
    settings->pShot->fMinHeight = gpCamTuning->fFairwayCamHeight;
    settings->pShot->fMaxHeight = 1000.0f;
    settings->pShot->fLength = 2.0f;
    settings->pShot->fBlur = 0.0f;
    settings->pShot->fScreenShake = 0.0f;
    settings->pShot->fDepthOfField = 0.0f;
    settings->pShot->nTimeMode = SHOTTIME_NORMAL;
    settings->pShot->nHeightRef = CAMHEIGHT_NONE;
    settings->pShot->fShakeAmount = 0.0f;
    settings->pShot->fFovStart = gpCamTuning->fFairwayCamFov;
    settings->pShot->fFovEnd = settings->pShot->fFovStart;
    settings->nTimeTrigger = CAMEVENT_NONE;
    settings->fGroundHeight = terrainHeight;
    if (settings->fGroundHeight < TER_MIN_GROUND_HEIGHT || settings->fGroundHeight < Ter_GetTGD()->fFloor) {
        settings->fGroundHeight = Ter_GetTGD()->fFloor;
    }
    CameraScript_InterpToNewScript(settings, linkStorage, ePlayerID, cameraOrigin, lookAt, CAMINTERP_CUT,
                                   0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
    CamScript_GetLookAtPoint(settings->pShot, ePlayerID, lookAt, cameraOrigin, settings, origCamPos, 0.0f);
    fFieldOfView = settings->pShot->fFovStart + GameEffects_FieldOfViewChange();
    CA_vSetCameraFieldOfView(
            RC_spGetRenderCtxCamera(ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0])),
            fFieldOfView);
    settings->bFairwayFix = 1;
    settings->fCamTime = 0.001f;
}

// The fairway camera's frame: narrows the current shot's field of view by the tuning's fFairwayCamFovStep,
// down to fFairwayCamMinFov. Once the camera has run fFairwayCamMinTime it cuts to the AI target nearest
// the ball, fFairwayCamHeight over the ground there, with the same field of view: but only when that is at
// least fFairwayCamMoveDist away on the level and the ball is not coming towards the camera
// (fFairwayCamMaxDot).
static void CamScript_UpdateFairwayCam(CameraScriptSettings_t* settings, f32* cameraOrigin, f32* lookAt,
                                       int ePlayerID) {
    f32 newCamLocation[4];
    f32 origToNew[4];
    f32 ballToCam[4];
    f32 ballToCamNormalized[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 ballVelocityNormalized[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 oldFOV;
    f32 camDist;
    f32 dotP;
    f32 fGroundHeight;

    if (settings->pShot != NULL && settings->pShot->fFovStart > gpCamTuning->fFairwayCamMinFov) {
        settings->pShot->fFovStart -= gpCamTuning->fFairwayCamFovStep;
        settings->pShot->fFovEnd = settings->pShot->fFovStart;
    }
    if (settings->fCamTime > gpCamTuning->fFairwayCamMinTime) {
        oldFOV = settings->pShot->fFovStart;
        CamScript_GetNearestAIPoint(gPlayers[ePlayerID].ball.location, newCamLocation);
        LLMath_Subtract3(cameraOrigin, newCamLocation, origToNew);
        origToNew[1] = 0.0f;
        camDist = Math_Sqrt(LLMath_LengthSquared3(origToNew));
        LLMath_Subtract3(cameraOrigin, gPlayers[ePlayerID].ball.location, ballToCam);
        ballToCam[1] = 0.0f;
        if (0.0f != ballToCam[0] || 0.0f != ballToCam[1] || 0.0f != ballToCam[2]) {
            LLMath_Normalize3(ballToCam, ballToCamNormalized);
        } else {
            ballToCamNormalized[0] = 0.0f;
            ballToCamNormalized[1] = 0.0f;
            ballToCamNormalized[2] = 0.0f;
        }
        vec4flt_Copy3(gPlayers[ePlayerID].ball.linearVelocity, ballVelocityNormalized);
        ballVelocityNormalized[1] = 0.0f;
        if (0.0f != ballVelocityNormalized[0] || 0.0f != ballVelocityNormalized[1]
            || 0.0f != ballVelocityNormalized[2]) {
            LLMath_Normalize3(ballVelocityNormalized, ballVelocityNormalized);
        }
        dotP = LLMath_DotProduct3(ballToCamNormalized, ballVelocityNormalized);
        if (camDist < gpCamTuning->fFairwayCamMoveDist) return;
        if (dotP > gpCamTuning->fFairwayCamMaxDot) return;
        fGroundHeight = CamScript_GuessBestPlayableHeight(newCamLocation, NULL);
        if (!(fGroundHeight < TER_MIN_GROUND_HEIGHT) && settings->pShot != NULL) {
            vec4flt_Copy3(newCamLocation, settings->pShot->vPos);
            settings->pShot->vPos[1] = fGroundHeight + gpCamTuning->fFairwayCamHeight;
            settings->pShot->fFovStart = oldFOV;
            settings->pShot->fFovEnd = settings->pShot->fFovStart;
            CameraScript_InterpToNewScript(settings, settings->pShot, ePlayerID, cameraOrigin, lookAt,
                                           CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
            vec4flt_Copy3(settings->pShot->vPos, cameraOrigin);
            CamScript_GetLookAtPoint(settings->pShot, ePlayerID, lookAt, cameraOrigin, settings,
                                     cameraOrigin, 0.0f);
        }
    }
}

// The AI target nearest fromVec (AI_FindNearestTarget), into point; the hole's current pin when there is
// none. Nothing without a course.
static void CamScript_GetNearestAIPoint(f32* fromVec, f32* point) {
    TGD_TerrainInfo* pTerrainGameData = Ter_GetTGD();

    if (pTerrainGameData != NULL && AI_FindNearestTarget(fromVec, point) < 0) {
        int currentCup = Game_CurrentPinSet();

        vec4flt_Copy3(&pTerrainGameData->pin[currentCup].x, point);
    }
}

// The height of the ground the camera would stand on at pos, and its surface in pMaterialInfo unless that
// is NULL; 0 with no course, TER_NO_GROUND with no ground at all. From the top layer down it takes the
// first ground to stand on (CamScript_PlayableSurface) with more than the tuning's fPlayableHeadroom above
// it. A layer of another kind is the roof of a cave until the next such layer: the last roof's height is
// the answer when no ground to stand on is found outside one. SURFACE_CAMERA_PASSES is passed over. On hole
// 3 of Skillz so is anything above 10, and when the search ends inside a cave its highest ground with the
// headroom is the answer.
f32 CamScript_GuessBestPlayableHeight(f32* pos, const TGD_MaterialInfo** pMaterialInfo) {
    f32 testPos[4];
    const TGD_MaterialInfo* pSurfaceInfo[20];
    f32 fGroundHeights[20];
    u8 insideCave = 0;
    int iLastCaveIndex = -1;
    TGD_TerrainInfo* pTerrainGameData;
    u32 numLayers;
    u32 numChecked;
    int nextIndex;
    int finalIndex;
    int surfaceID;
    int i;
    f32 fLastHighestHeight;
    f32 fCurrentHighestHeight;
    f32 fHighestHeight;
    f32 fLastCaveHeight;
    f32 fLastHighestUsedHeight = 10000000.0f;

    pTerrainGameData = Ter_GetTGD();
    if (pTerrainGameData == NULL) return 0.0f;
    vec4flt_Copy3(pos, testPos);
    numLayers = Ter_GetTerrainLayers(pTerrainGameData, testPos, pSurfaceInfo, fGroundHeights, 20);
    if (numLayers == 0) return TER_NO_GROUND;
    if (numLayers == 1) {
        fHighestHeight = fGroundHeights[0];
        finalIndex = 0;
    } else {
        fHighestHeight = fGroundHeights[0];
        nextIndex = 0;
        finalIndex = 0;
        for (i = 1; i < (int)numLayers; i++) {
            if (fGroundHeights[i] > fHighestHeight) {
                fHighestHeight = fGroundHeights[i];
                finalIndex = i;
                nextIndex = i;
            }
        }
        fLastHighestHeight = 0.1f + (fHighestHeight + gpCamTuning->fPlayableHeadroom);
        for (numChecked = 0; numChecked < numLayers; numChecked++) {
            fCurrentHighestHeight = -10000000.0f;
            for (i = 0; i < (int)numLayers; i++) {
                if (fGroundHeights[i] < fLastHighestHeight && fGroundHeights[i] > fCurrentHighestHeight) {
                    nextIndex = i;
                    fCurrentHighestHeight = fGroundHeights[i];
                }
            }
            // fake match: the addresses as unsigned integers, for two registers
            surfaceID = ((uptr)pSurfaceInfo[nextIndex] - (uptr)gSurfaceTypes) / sizeof(TGD_MaterialInfo);
            if (surfaceID != SURFACE_CAMERA_PASSES
                && !(Game_GetCourse() == COURSE_SKILLZ && Game_GetCurHoleNum() == 2
                     && fCurrentHighestHeight > 10.0f)) {
                if (CamScript_PlayableSurface(pSurfaceInfo[nextIndex])) {
                    if (!insideCave
                        && fLastHighestUsedHeight - fGroundHeights[nextIndex]
                                > gpCamTuning->fPlayableHeadroom) {
                        fHighestHeight = fGroundHeights[nextIndex];
                        finalIndex = nextIndex;
                        break;
                    }
                    if (fLastHighestUsedHeight - fGroundHeights[nextIndex] > gpCamTuning->fPlayableHeadroom
                        && fLastCaveHeight < fGroundHeights[nextIndex]) {
                        fLastCaveHeight = fGroundHeights[nextIndex];
                        iLastCaveIndex = nextIndex;
                    }
                } else if (insideCave) {
                    insideCave = 0;
                } else {
                    fLastCaveHeight = -100000000.0f;
                    fHighestHeight = fGroundHeights[nextIndex];
                    finalIndex = nextIndex;
                    insideCave = 1;
                    iLastCaveIndex = -1;
                }
                fLastHighestUsedHeight = fGroundHeights[nextIndex];
            }
            fLastHighestHeight = fGroundHeights[nextIndex];
        }
    }
    if (Game_GetCourse() == COURSE_SKILLZ && Game_GetCurHoleNum() == 2 && insideCave && iLastCaveIndex >= 0) {
        finalIndex = iLastCaveIndex;
        fHighestHeight = fLastCaveHeight;
    }
    if (pMaterialInfo != NULL) {
        *pMaterialInfo = pSurfaceInfo[finalIndex];
    }
    return fHighestHeight;
}

// The surface is ground the camera stands on: SURFCLASS_TEE_e to SURFCLASS_CUP_e but SURFCLASS_OFF_LIMITS_e
// and SURFCLASS_OTHER_e, and SURFCLASS_CUP_GREEN_e.
static u8 CamScript_PlayableSurface(const TGD_MaterialInfo* pMaterialInfo) {
    u32 nClass;

    if (pMaterialInfo == NULL) {
        return 0;
    }
    nClass = pMaterialInfo->lieID;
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

// The highest of the numHeights heights that is not above curHeight (kept in lowest), or TER_NO_GROUND.
static f32 CamScript_GetSupportingHeight(f32* heights, u32 numHeights, f32 curHeight) {
    f32 lowest = -10000000.0f;
    u8 found = 0;
    u32 i;

    if (numHeights == 0) return TER_NO_GROUND;
    for (i = 0; i < numHeights; i++) {
        if (heights[i] >= lowest && heights[i] <= curHeight) {
            lowest = heights[i];
            found = 1;
        }
    }
    if (found) return lowest;
    return TER_NO_GROUND;
}

// The lowest of the numHeights heights that is not below curHeight (kept in highest), or TER_NO_GROUND.
static f32 CamScript_GetCoveringHeight(f32* heights, u32 numHeights, f32 curHeight) {
    f32 highest = 10000000.0f;
    u8 found = 0;
    u32 i;

    if (numHeights == 0) return TER_NO_GROUND;
    for (i = 0; i < numHeights; i++) {
        if (heights[i] <= highest && heights[i] >= curHeight) {
            highest = heights[i];
            found = 1;
        }
    }
    if (found) return highest;
    return TER_NO_GROUND;
}

// Keeps camPos at least lowestHeight above the ground: the highest layer at or below it, else the lowest
// above it. With collisionTest, when the move from origCamPos crosses the ground (but not one
// CamScript_IngoreCameraCollisionSurface lets through), the layer counts that is the lowest above the
// crossing, else the highest below it. Returns 1 for such a crossing, and when there is no ground at camPos
// at all. The three answers are optional (NULL): validTerrain, there is ground at camPos; terrainHeight,
// the height that counted; raised, camPos was raised. ePlayerID is not read.
u8 CamScript_KeepAboveGround(int ePlayerID, f32* camPos, f32* origCamPos, u8 collisionTest,
                             u8* validTerrain, f32* terrainHeight, u8* raised, f32 lowestHeight) {
    f32 collisionPoint[4];
    f32 surfaceNormal[4];
    const TGD_MaterialInfo* pSurfaceInfo[20];
    f32 fGroundHeights[20];
    TGD_ObjectInstanceInfo* pSurfaceObject;
    TGD_TerrainInfo* pTerrainGameData = Ter_GetTGD();
    u8 collisionOccurred = 0;
    u32 numLayers;
    u8 collision;
    int surfaceID;
    f32 fSupportingGroundHeight;
    f32 fCoveringGroundHeight;
    f32 ourGroundHeight;

    if (raised != NULL) {
        *raised = 0;
    }
    if (pTerrainGameData == NULL) return 0;
    pTerrainGameData = Ter_GetTGD();    // fetched a second time
    numLayers = Ter_GetTerrainLayers(pTerrainGameData, camPos, pSurfaceInfo, fGroundHeights, 20);
    if (numLayers == 0) {
        if (validTerrain != NULL) {
            *validTerrain = 0;
        }
        return 1;
    }
    if (validTerrain != NULL) {
        *validTerrain = 1;
    }
    fSupportingGroundHeight = CamScript_GetSupportingHeight(fGroundHeights, numLayers, camPos[1]);
    fCoveringGroundHeight = CamScript_GetCoveringHeight(fGroundHeights, numLayers, camPos[1]);
    if (collisionTest) {
        collision = Ter_CheckForGroundCollision(pTerrainGameData, origCamPos, camPos, collisionPoint,
                                                surfaceNormal, pSurfaceInfo, &pSurfaceObject);
        if (collision) {
            surfaceID = ((u8*)pSurfaceInfo[0] - (u8*)gSurfaceTypes) / sizeof(TGD_MaterialInfo);
        }
        if (collision && !CamScript_IngoreCameraCollisionSurface(surfaceID)) {
            collisionOccurred = 1;
            if (surfaceNormal[1] > 0.0f) {
                collisionPoint[1] -= 0.001f;
                ourGroundHeight = CamScript_GetCoveringHeight(fGroundHeights, numLayers, collisionPoint[1]);
            } else {
                collisionPoint[1] += 0.1f;
                ourGroundHeight = CamScript_GetCoveringHeight(fGroundHeights, numLayers, collisionPoint[1]);
            }
            if (ourGroundHeight < TER_MIN_GROUND_HEIGHT) {
                ourGroundHeight = CamScript_GetSupportingHeight(fGroundHeights, numLayers, collisionPoint[1]);
            }
        } else {
            ourGroundHeight = fSupportingGroundHeight;
            if (fSupportingGroundHeight < TER_MIN_GROUND_HEIGHT) {
                ourGroundHeight = fCoveringGroundHeight;
            }
        }
    } else {
        ourGroundHeight = fSupportingGroundHeight;
        if (fSupportingGroundHeight < TER_MIN_GROUND_HEIGHT) {
            ourGroundHeight = fCoveringGroundHeight;
        }
    }
    if (!(ourGroundHeight < TER_MIN_GROUND_HEIGHT) && camPos[1] - ourGroundHeight < lowestHeight) {
        camPos[1] = ourGroundHeight + lowestHeight;
        if (raised != NULL) {
            *raised = 1;
        }
    }
    if (terrainHeight != NULL) {
        *terrainHeight = ourGroundHeight;
    }
    return collisionOccurred;
}

// Whether the camera may pass through a surface (a row of gSurfaceTypes): SURFACE_CAMERA_PASSES on hole 3
// of Skillz.
static u8 CamScript_IngoreCameraCollisionSurface(int surfaceID) {
    if (surfaceID == SURFACE_CAMERA_PASSES && Game_GetCourse() == COURSE_SKILLZ
        && Game_GetCurHoleNum() == 2) {
        return 1;
    }
    return 0;
}

// The shot is the second view's: its field of view and blur go to the player's second view
// (viewControllerID[1]) instead of the first. NULL is not.
static u8 CamScript_IsSecondViewShot(CameraChainLink* script) {
    if (script == NULL) return 0;
    if (script->nStateType >= CAMSTATE_SECOND_VIEW_1 && script->nStateType <= CAMSTATE_ANY_SECOND_VIEW) {
        return 1;
    }
    return 0;
}

// How much of its flight the ball has covered, by its distance to the landing estimate (vLandingEstimate):
// 0 where the shot started, 1 at the estimate, below 0 when it is farther off than the start. 1 when the
// shot starts on the estimate.
f32 CamScript_EstimateBallFlightPercent(int ePlayerID, CameraScriptSettings_t* settings) {
    f32 ballStartToEstimatedLand[4];
    f32 ballToEstimatedLand[4];
    f32 estimatedTotalDist;
    f32 estimatedDistanceLeft;

    LLMath_Subtract3(settings->vLandingEstimate, gPlayers[ePlayerID].ball.initialShotPosition,
                     ballStartToEstimatedLand);
    LLMath_Subtract3(settings->vLandingEstimate, gPlayers[ePlayerID].ball.location, ballToEstimatedLand);
    estimatedTotalDist = Math_Sqrt(LLMath_LengthSquared3(ballStartToEstimatedLand));
    estimatedDistanceLeft = Math_Sqrt(LLMath_LengthSquared3(ballToEstimatedLand));
    if (estimatedTotalDist > 0.0f) {
        return 1.0f - estimatedDistanceLeft / estimatedTotalDist;
    }
    return 1.0f;
}

// How much of the way to the pin the ball has covered, by its level distance to it: 0 where the shot
// started, 1 at the pin, below 0 when it is farther off than the start. 1 when the shot starts at the pin,
// 0 without a course. settings is not read.
f32 CamScript_GetBallToPinPercent(int ePlayerID, CameraScriptSettings_t* settings) {
    TGD_TerrainInfo* pTerrainGameData = Ter_GetTGD();
    f32* pPin;
    f32 ballStartToPin[4];
    f32 ballToPin[4];
    f32 totalDist;
    f32 distanceLeft;

    if (pTerrainGameData == NULL) return 0.0f;
    pPin = &pTerrainGameData->pin[Game_CurrentPinSet()].x;
    LLMath_Subtract3(pPin, gPlayers[ePlayerID].ball.initialShotPosition, ballStartToPin);
    LLMath_Subtract3(pPin, gPlayers[ePlayerID].ball.location, ballToPin);
    ballStartToPin[1] = 0.0f;
    ballToPin[1] = 0.0f;
    totalDist = Math_Sqrt(LLMath_LengthSquared3(ballStartToPin));
    distanceLeft = Math_Sqrt(LLMath_LengthSquared3(ballToPin));
    if (totalDist > 0.0f) {
        return 1.0f - distanceLeft / totalDist;
    }
    return 1.0f;
}

// Whether the ground would hide the golfer if the script cut to pCameraLink: a copy of the script is cut to
// a copy of the shot and run for a frame, and the line from that camera to 1 above Player.Pos is tested.
u8 CameraScript_WillGolferBeOccludedInThisView(int ePlayerID, CameraChainLink* pCameraLink,
                                               CameraScriptSettings_t* pCameraSettings) {
    TGD_TerrainInfo* pTerrainGameData = Ter_GetTGD();
    CameraScriptSettings_t localSettings;
    CameraChainLink localLink;
    CameraChainLink localLinkStorage;
    f32 collisionPoint[4];
    f32 surfaceNormal[4];
    f32 localCamOrigin[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 localCamLookPoint[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 playerPos[4];
    TGD_ObjectInstanceInfo* pSurfaceObject;
    const TGD_MaterialInfo* pSurfaceInfo;

    if (pTerrainGameData == NULL) return 0;
    Mem_cpy(&localLink, pCameraLink, sizeof(CameraChainLink));
    Mem_cpy(&localSettings, pCameraSettings, sizeof(CameraScriptSettings_t));
    CameraScript_InterpToNewScript(&localSettings, &localLink, ePlayerID, localCamOrigin, localCamLookPoint,
                                   CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
    CamScript_RunScript(ePlayerID, localCamOrigin, localCamLookPoint, &localSettings, &localLinkStorage, 0,
                        0.0f);
    LLMath_CopyVec(gPlayers[ePlayerID].Pos, playerPos);
    playerPos[1] += 1.0f;
    return Ter_CheckForGroundCollision(pTerrainGameData, localCamOrigin, playerPos, collisionPoint,
                                       surfaceNormal, &pSurfaceInfo, &pSurfaceObject) != 0;
}

// Whether a shot that looks back at the golfer (CamScript_DoesScriptTrackGolfer) is to be passed over; 0
// for any other shot and with the putter. It is for a CPU player; when the current shot does not follow the
// ball (CamScript_DoesScriptTrackBall); in double time; when the ball is coming down below 5, has landed or
// has hit something; and within 40 yards of the pin. From the tee it is shown only for a full swing with a
// wood at 0.9 power or more, aimed at the fairway on a par 4 or 5; from elsewhere only while a GameBreaker
// is on or the aim is on the green.
u8 CamScript_SkipLookBackCam(CameraScriptSettings_t* pSettings, CameraChainLink* pScript, int ePlayerID) {
    if (!CamScript_DoesScriptTrackGolfer(pScript)) return 0;
    if (gPlayers[ePlayerID].club == CLUB_PUTTER_e) return 0;
    if (PLR_IsAIPlayer(ePlayerID)) return 1;
    if (pSettings->pShot != NULL && !CamScript_DoesScriptTrackBall(pSettings->pShot)) return 1;
    if (GameEffects_IsDoubleTimeOn()) return 1;
    if (gPlayers[ePlayerID].ball.altitude < 5.0f
        && gPlayers[ePlayerID].ball.linearVelocity[1] < 0.0f) return 1;
    if (gPlayers[ePlayerID].ball.bLanded) return 1;
    if (gPlayers[ePlayerID].ball.collideCount > 0) return 1;
    if (GameAnalysis_GetCurrentDistanceToPin(ePlayerID) < 40.0f) return 1;
    if (gPlayers[ePlayerID].ball.lie == LIE_TEE_e) {
        if (GM_GetHoleIndexPar(Game_GetCurHoleNum()) != 4
            && GM_GetHoleIndexPar(Game_GetCurHoleNum()) != 5) {
            return 1;
        }
        if (gPlayers[ePlayerID].type != SHOT_TYPE_DRIVE_e) return 1;
        if (gPlayers[ePlayerID].targetedSurfaceID != SURFACE_FAIRWAY) return 1;
        if (gPlayers[ePlayerID].club >= CLUB_1IRON_e) return 1;
        if (gPlayers[ePlayerID].strength < 0.9f) return 1;
    } else if (!GameEffects_IsGameBreakerOn() && gPlayers[ePlayerID].targetedSurfaceID != SURFACE_GREEN) {
        return 1;
    }
    return 0;
}

// Whether camera offsets are mirrored for the player's golfer: a left-handed one, outside the front end
// (GAMESTATE_FE_RUN). pCameraScript is not read.
u8 CameraScript_FlipCameraForLefty(int ePlayerID, CameraChainLink* pCameraScript) {
    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        return 0;
    }
    return Character_IsLeftHanded(gPlayers[ePlayerID].pCharacterAnim) != 0;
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

// Sets the camera's field of view and what is worked out from it (CA_vUpdateInternalFieldOfViewData).
void CA_vSetCameraFieldOfView(CA_SCamera* spCamera_p, f32 fFieldOfView_p) {
    spCamera_p->fFov = fFieldOfView_p;
    CA_vUpdateInternalFieldOfViewData(spCamera_p);
}

// Turns half time, the half-speed slow motion, on or off.
void GameEffects_SetHalfTime(u8 on, int ePlayerID) {
    gGameEffects.nSlowFrameInterval = 2;
    if (on) {
        if (!gGameEffects.bHalfTime) {
            EVENT_Trigger(ePlayerID, kEventID_SlowMotionStart, gPlayers[ePlayerID].Pos, -1);
            gGameEffects.bHalfTime = on;
            gGameEffects.nSlowFrames = 0;
        }
    } else if (gGameEffects.bHalfTime) {
        EVENT_Trigger(ePlayerID, kEventID_SlowMotionEnd, gPlayers[ePlayerID].Pos, -1);
        gGameEffects.bHalfTime = on;
    }
}

// Turns double time, twice the normal speed, on or off.
void GameEffects_SetDoubleTime(u8 on, int ePlayerID) {
    if (on) {
        if (!gGameEffects.bDoubleTime) {
            EVENT_Trigger(ePlayerID, kEventID_FastMotionStart, gPlayers[ePlayerID].Pos, -1);
            gGameEffects.bDoubleTime = on;
        }
    } else if (gGameEffects.bDoubleTime) {
        EVENT_Trigger(ePlayerID, kEventID_FastMotionEnd, gPlayers[ePlayerID].Pos, -1);
        gGameEffects.bDoubleTime = on;
    }
}

u8 GameEffects_IsGameBreakerOn(void) {
    return gGameEffects.bGameBreaker;
}

static u8 GameEffects_IsDoubleTimeOn(void) {
    return gGameEffects.bDoubleTime;
}

// The shot looks at the ball or a point set by it.
u8 CamScript_DoesScriptTrackBall(CameraChainLink* script) {
    if (script->nLookAtKind == CAMPOINT_BALL || script->nLookAtKind == CAMPOINT_BALL_GROUND
        || script->nLookAtKind == CAMPOINT_BALL_LEVEL || script->nLookAtKind == CAMPOINT_BALL_EXACT
        || script->nLookAtKind == CAMPOINT_BALL_AHEAD) {
        return 1;
    }
    return 0;
}
