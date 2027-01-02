// gocamscripts.c: the camera scripts. A view's script (CameraScriptSettings_t) plays a camera shot
// (CameraChainLink; the shots and sequences GoDynamicCam.c picks) and blends into the next one (straight,
// turning, splined, arced or circling moves, picked by the next shot's interp type); it aims the
// camera at the ball, the golfer, the pin or the aim marker with lag and shoulder shake, keeps it
// above the ground, off the flagstick and on the fairway, and runs the view's colour fade.
// The file ends with small helpers: Vec3_Sub and Vec3_Add (paired singles), the lens's field-of-view
// setter, the GameEffects_ half-time, double-time and GameBreaker switches, and the test for a shot
// that looks at the ball (CamScript_DoesScriptTrackBall).

#include "golfer.h"
#include "game.h"
#include "camera.h"
#include "unsorted/cull.h"

static void Vec3_Sub(f32* pA, f32* pB, f32* pOut);  // pOut = pA - pB (paired singles)
static void Vec3_Add(f32* pA, f32* pB, f32* pOut);  // pOut = pA + pB (paired singles)
static void CameraScript_CalculateShoulderShake(CameraChainLink* pShot, f32* pOut, f32 f1, f32 f2);
static void CameraScript_LagBallFlight(int nPlayer, f32* pOut, f32* pCam, CameraChainLink* pShot,
                                       CameraScriptSettings_t* pScript, f32* pVec, f32 fTime);
static void CameraScript_LagTargetPoint(int nPlayer, f32* pOut, f32* pCam, f32* pTarget,
                                        CameraChainLink* pShot, CameraScriptSettings_t* pScript, f32 fTime,
                                        f32 fLag);
static f32  CameraScript_GetBallHeightWithMaxHeight(int nPlayer, CameraScriptSettings_t* pScript, f32* pPos,
                                                    f32* pCam, CameraChainLink* pShot);
static void CameraScript_KeepPointInView(int nPlayer, f32* pCam, f32* pOut, f32* pTarget,
                                         CameraScriptSettings_t* pScript, f32 fLag);
static void CameraScript_OffsetLookVector(f32* pPos, f32* pTarget, f32 fUp, f32 fSide);
static u8   CamScript_IsSecondViewShot(CameraChainLink* pShot);
static void CamScript_SmoothTerrainHeight(CameraScriptSettings_t* pScript, f32* pCam, u8 b, int nPlayer,
                                          f32 fMaxStep);
static f32  CamScript_AccelerateTime(CameraScriptSettings_t* pScript, f32 fTime);
static void CamScript_LerpCameras(int nPlayer, f32* pCam, f32* pSub, CameraScriptSettings_t* pScript,
                                  f32* pPrev, f32 fTime);
static void CamScript_LerpPercentOfFlightCameras(int nPlayer, f32* pCam, f32* pSub,
                                                 CameraScriptSettings_t* pScript, f32* pPrev,
                                                 f32 fTime);
static void CamScript_LerpPercentToPinCameras(int nPlayer, f32* pCam, f32* pSub,
                                              CameraScriptSettings_t* pScript, f32* pPrev, f32 fTime);
static void CamScript_LerpFixedTargetCameras(int nPlayer, f32* pCam, f32* pSub,
                                             CameraScriptSettings_t* pScript, f32* pPrev, f32 fTime);
static void CamScript_LerpSwingToBallFlightCameras(int nPlayer, f32* pCam, f32* pSub,
                                                   CameraScriptSettings_t* pScript, f32* pPrev, f32 fTime);
static void CamScript_SplineCameras(int nPlayer, f32* pCam, f32* pSub, CameraScriptSettings_t* pScript,
                                    f32* pPrev, f32 fTime);
static void CamScript_ArcCameras(int nPlayer, f32* pCam, f32* pSub, CameraScriptSettings_t* pScript,
                                 f32* pPrev, f32 fTime);
static void CamScript_CircleCameras(int nPlayer, f32* pCam, f32* pSub, CameraScriptSettings_t* pScript,
                                    f32* pPrev, f32 fTime);
static void CamScript_GetLookAtPoint(CameraChainLink* pShot, int nPlayer, f32* pOut, f32* pCam,
                                     CameraScriptSettings_t* pScript, f32* pVec, f32 fTime);
static void CameraScript_GoToNewScript(CameraScriptSettings_t* pScript, CameraChainLink* pShot, int nPlayer,
                                       f32* pCam, f32* pSub, CameraChainLink* pSaved);
static void CamScript_CheckOutOfBounds(CameraScriptSettings_t* pScript, f32* pCam, f32* pSub, int nPlayer,
                                       CameraChainLink* pSaved, f32* pPrev, u8 b);
static void CamScript_UpdateFairwayCam(CameraScriptSettings_t* pScript, f32* pCam, f32* pSub, int nPlayer);
static void CamScript_CheckFlagCollision(CameraScriptSettings_t* pScript, f32* pCam, f32* pSub, int nPlayer,
                                         CameraChainLink* pSaved, f32* pPrev);
static u8   CamScript_CheckObstructedCamera(f32* pCam, int nPlayer);
static u8   CameraScript_DontUpdateCameraDuringSlowMo(CameraScriptSettings_t* pScript, int nPlayer);
static void CamScript_GetNearestAIPoint(f32* pPos, f32* pOut);
// the blend's share (0..1) so far
static f32  CameraScript_GetSmoothTimeParam(CameraScriptSettings_t* pScript);
static u8   GameEffects_IsDoubleTimeOn(void);
static u8   CamScript_IngoreCameraCollisionSurface(int n);
static u8   CamScript_PlayableSurface(const TGD_MaterialInfo* pSurface);
static f32  CamScript_GetFlybyCamRate(CameraChainLink* pShot, f32 fA, f32 fB, f32 fTime);
static void CamScript_PickArcDirection(CameraScriptSettings_t* pScript, f32* pSub, int nPlayer, f32* pPrev,
                                       f32 fTime);

// fake match: stands in for a function the original linker stripped. The file's pool starts with
// 1.0f, before the constants CamScript_RunScript uses first; its body is unknown.
static f32 gocamscripts_StrippedFn(f32 x) {
    return x + 1.0f;
}

// The camera script's frame for the golf cameras (pScript is a view's &CameraController_t.script, pSaved
// its hand-built customShot, used when the camera is put back on the fairway). While paused or without time
// (b forces the frame) or while the ball holds still in slow motion
// (CameraScript_DontUpdateCameraDuringSlowMo) only the colour fade runs; otherwise it eases the ball-update
// rate fBallUpdates (1..2), places the cameras of the current and next shots (DynamicCam_ProcessScript for
// shots of bDynamic 1, else the static camera, StaticCam_ProcessScript), and either plays the current shot
// (its look-at point, field of view from fFovStart to fFovEnd over fInterpTime, depth of field
// fDepthOfField, blur fBlur and fScreenShake, roll fRoll) or blends into the next one by its interp type
// nInterpType (0, 1, 2/11/12, 3, 7, 13, 14, 15). For shots of bDynamic 1 it keeps the camera above the
// ground, on the fairway and off the flagstick; then it eases the ground height fGroundHeight, runs the
// colour fade, steps the script's clocks (CamScript_AccelerateTime), and moves on to the next shot
// (CameraScript_GoToNewScript) when the blend has run its length fInterpTime (kinds 13 and 15: when their
// share fBlendShare reaches 1).
void CamScript_RunScript(int nPlayer, f32* pCam, f32* pSub, CameraScriptSettings_t* pScript,
                         CameraChainLink* pShot, u8 b, f32 fTime) {
    f32 vPrev[4];
    f32 vMove[4];
    f32 vBall[4];
    f32 fFov;
    f32 fStep;
    f32 f88;
    f32 f8C;
    f32 f90;
    int nUpdates;
    u8 bFirstFrame;

    if (pScript->pShot == NULL) return;
    if (GolfCamera_IsScriptMatrixModeOn()) {
        fTime = FRAME_TIME;
    }
    Ter_GetTGD();  // the result is not used
    if (!b && !CameraScript_SnapToScript(pScript, pScript->pShot)
        && (gSession.nPaused != 0 || (0.0f == gSession.fFrameTime && 0.0f == fTime))) {
        if (pScript->nFade != CAMFADE_NONE) {
            CamScript_Fade(pScript, fTime);
        }
        return;
    }
    if (CameraScript_DontUpdateCameraDuringSlowMo(pScript, nPlayer)) {
        if (pScript->nFade != CAMFADE_NONE) {
            CamScript_Fade(pScript, fTime);
        }
        return;
    }
    LLMath_CopyVec(pCam, vPrev);
    nUpdates = GameEffects_BallUpdatesThisFrame(nPlayer);
    if (nUpdates > 0 && (f32)nUpdates != pScript->fBallUpdates) {
        if (pScript->fBallUpdates < (f32)nUpdates) {
            pScript->fBallUpdates += gpCamTuning->fBallUpdatesStep;
            if (pScript->fBallUpdates > (f32)nUpdates) {
                pScript->fBallUpdates = nUpdates;
            }
        } else {
            pScript->fBallUpdates -= gpCamTuning->fBallUpdatesStep;
            if (pScript->fBallUpdates < (f32)nUpdates) {
                pScript->fBallUpdates = nUpdates;
            }
        }
    }
    pScript->fBallUpdates = pScript->fBallUpdates
            < 1.0f ? 1.0f : (pScript->fBallUpdates > 2.0f ? 2.0f : pScript->fBallUpdates);
    if (pScript->pShot->bDynamic == 1) {
        DynamicCam_ProcessScript(pScript->pShot, nPlayer, pScript, pScript->vCamPos, pSub, vPrev, fTime);
    } else {
        StaticCam_ProcessScript(pScript->pShot, nPlayer, pScript->vCamPos);
    }
    if (pScript->pNextShot != NULL) {
        if (pScript->pNextShot->bDynamic == 1) {
            DynamicCam_ProcessScript(pScript->pNextShot, nPlayer, pScript, pScript->vNextCamPos, pSub, vPrev,
                                     fTime);
        } else {
            StaticCam_ProcessScript(pScript->pNextShot, nPlayer, pScript->vNextCamPos);
        }
    }
    if (pScript->pNextShot == NULL || pScript->nInterpType == CAMINTERP_CUT || pScript->nInterpType == 6
        || pScript->nInterpType == 8
        || pScript->nInterpType == 9 || pScript->nInterpType == 10 || pScript->nInterpType == 4) {
        vec4flt_Copy3(pScript->vCamPos, pCam);
        CamScript_GetLookAtPoint(pScript->pShot, nPlayer, pScript->aLookAt, pCam, pScript, vPrev, fTime);
        vec4flt_Copy3(pScript->aLookAt, pSub);
        if (pScript->pShot->fFovStart == pScript->pShot->fFovEnd) {
            fFov = pScript->pShot->fFovStart;
        } else if (pScript->fCamTime < pScript->pShot->fInterpTime) {
            fFov = pScript->fCamTime / pScript->pShot->fInterpTime
                    * (pScript->pShot->fFovEnd - pScript->pShot->fFovStart)
                   + pScript->pShot->fFovStart;
        } else {
            fFov = pScript->pShot->fFovEnd;
        }
        fFov += GameEffects_FieldOfViewChange();
        if (CamScript_IsSecondViewShot(pScript->pShot)) {
            CA_vSetCameraFieldOfView(
                    RC_spGetRenderCtxCamera(
                            ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[1])), fFov);
        } else {
            CA_vSetCameraFieldOfView(
                    RC_spGetRenderCtxCamera(
                            ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])), fFov);
        }
        f88 = pScript->pShot->fDepthOfField;
        DF_SetAmount(nPlayer, f88 + GameEffects_DepthOfFieldChange(f88));
        f8C = pScript->pShot->fBlur;
        f90 = pScript->pShot->fScreenShake;
        if (f8C > 0.0f || f90 > 0.0f) {
            if (CamScript_IsSecondViewShot(pScript->pShot)) {
                PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[1], f90, f8C);
            } else {
                PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[0], f90, f8C);
            }
        }
        pScript->fRoll = pScript->pShot->fRoll;
    } else {
        switch (pScript->nInterpType) {
        case 0:
            CamScript_LerpCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case 13:
            CamScript_LerpPercentOfFlightCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case 15:
            CamScript_LerpPercentToPinCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case 1:
            CamScript_LerpFixedTargetCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case 14:
            CamScript_LerpSwingToBallFlightCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case 2:
        case 11:
        case 12:
            CamScript_ArcCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case 7:
            CamScript_CircleCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case CAMINTERP_SPLINE:
            CamScript_SplineCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        }
    }
    if (pScript->pShot->bDynamic == 1 || (pScript->pNextShot != NULL && pScript->pNextShot->bDynamic == 1)) {
        if (pScript->pShot->nStateType != CAMSTATE_FLYBY
            && CamScript_KeepAboveGround(nPlayer, pCam, vPrev, CameraScript_SnapToScript(pScript, pScript->pShot) == 0,
                                         NULL, NULL, NULL, gpCamTuning->fGroundClearance)
            && (s8)GOLFERSTATE_GetCurrentState(nPlayer) == GS_SIMULATE && pScript->pShot->nStateType
                    != CAMSTATE_SWING) {
            CamScript_PutBackOnFairway(pScript, pCam, pSub, nPlayer, pShot, vPrev);
        }
        if (pScript->bFairwayFix) {
            if (pScript->pShot != NULL && pScript->pShot->nStateType == CAMSTATE_BALL_FLIGHT) {
                CamScript_UpdateFairwayCam(pScript, pCam, pSub, nPlayer);
            }
        }
        if ((s8)GOLFERSTATE_GetCurrentState(nPlayer) == GS_SIMULATE && CameraScript_SnapToScript(pScript, pScript->pShot)
            && pScript->pShot->nStateType != CAMSTATE_SWING && !pScript->bFairwayFix
                    && CamScript_CheckObstructedCamera(pCam, nPlayer)
                    && !GM_Currently_SkillZoneMode()) {
            CamScript_PutBackOnFairway(pScript, pCam, pSub, nPlayer, pShot, vPrev);
        }
        if ((s8)GOLFERSTATE_GetCurrentState(nPlayer) == GS_SIMULATE
            && !DynamicCam_bIsSwingCamera(pScript->pShot)) {
            CamScript_CheckFlagCollision(pScript, pCam, pSub, nPlayer, pShot, vPrev);
        }
    }
    CamScript_SmoothTerrainHeight(pScript, pCam, 1, nPlayer, -1.0f);
    if (pScript->nFade != CAMFADE_NONE) {
        CamScript_Fade(pScript, fTime);
    }
    if (CameraScript_SnapToScript(pScript, pScript->pShot)) {
        pScript->vCamMove[0] = 0.0f;
        pScript->vCamMove[1] = 0.0f;
        pScript->vCamMove[2] = 0.0f;
    } else {
        Vec3_Sub(pCam, vPrev, pScript->vCamMove);
    }
    bFirstFrame = CameraScript_SnapToScript(pScript, pScript->pShot);
    fStep = CamScript_AccelerateTime(pScript, fTime);
    pScript->fPrevCamTime = pScript->fCamTime;
    pScript->fCamTime += fStep;
    pScript->fFadeTime += fStep;
    pScript->fCutEaseTime += fStep;
    pScript->fPrevScriptTime = pScript->fScriptTime;
    pScript->fScriptTime += fStep;
    DynamicCam_GetSmoothBallLocation(pScript, pScript->pShot, nPlayer, vBall, 1);
    if (pScript->nTriggerKind != CAMEVENT_NONE && pScript->fScriptTime > pScript->fTriggerTime) {
        pScript->nRequestedEvent = pScript->nTriggerKind;
    }
    if (0.0f != fStep) {
        pScript->bBlendPending = 0;
    }
    if (pScript->pNextShot != NULL) {
        if (((pScript->nInterpType == 13 || pScript->nInterpType == 15) && pScript->fBlendShare >= 1.0f)
            || (pScript->nInterpType != 13 && pScript->nInterpType != 15
                && pScript->fCamTime > pScript->fInterpTime)) {
            if (pScript->nInterpType == 7) {
                pScript->pNextShot = NULL;
                pScript->nInterpType = CAMINTERP_CUT;
            } else {
                CameraScript_GoToNewScript(pScript, pScript->pNextShot, nPlayer, pCam, pSub, pShot);
                bFirstFrame = CameraScript_SnapToScript(pScript, pScript->pShot);
            }
            if (fStep > 0.0f) {
                Vec3_Sub(vPrev, pCam, vMove);
                pScript->fEntrySpeed = (f32)Math_Sqrt(LLMath_LengthSquared3(vMove)) / fStep;
            }
        }
    }
    if (pScript->pShot->bDynamic == 1) {
        CamScript_CheckOutOfBounds(pScript, pCam, pSub, nPlayer, pShot, vPrev, bFirstFrame);
    }
}

// The camera script's frame for the front-end cameras (GolfCamera_ProcessFECamera, the CrAP
// screen): as CamScript_RunScript but plainer. a is not read; no pause or slow-motion test, no
// ball-rate easing, no ground, fairway or colour-fade handling, and a shot played outright sets no
// depth of field or blur; the look-at point goes straight to pSub and the ground height fGroundHeight is
// cleared.
void CamScript_RunFEScript(int nPlayer, f32* pCam, f32* pSub, CameraScriptSettings_t* pScript,
                           CameraChainLink* pShot, int a, f32 fTime) {
    f32 vPrev[4];
    f32 vMove[4];
    f32 fFov;

    if (pScript->pShot == NULL) return;
    pScript->fGroundHeight = 0.0f;
    LLMath_CopyVec(pCam, vPrev);
    if (pScript->pShot->bDynamic == 1) {
        DynamicCam_ProcessScript(pScript->pShot, nPlayer, pScript, pScript->vCamPos, pSub, vPrev, fTime);
    } else {
        StaticCam_ProcessScript(pScript->pShot, nPlayer, pScript->vCamPos);
    }
    if (pScript->pNextShot != NULL) {
        if (pScript->pNextShot->bDynamic == 1) {
            DynamicCam_ProcessScript(pScript->pNextShot, nPlayer, pScript, pScript->vNextCamPos, pSub, vPrev,
                                     fTime);
        } else {
            StaticCam_ProcessScript(pScript->pNextShot, nPlayer, pScript->vNextCamPos);
        }
    }
    if (pScript->pNextShot == NULL || pScript->nInterpType == CAMINTERP_CUT || pScript->nInterpType == 4) {
        vec4flt_Copy3(pScript->vCamPos, pCam);
        CamScript_GetLookAtPoint(pScript->pShot, nPlayer, pSub, pCam, pScript, vPrev, fTime);
        if (pScript->pShot->fFovStart == pScript->pShot->fFovEnd) {
            fFov = pScript->pShot->fFovStart;
        } else if (pScript->fCamTime < pScript->pShot->fInterpTime) {
            fFov = pScript->fCamTime / pScript->pShot->fInterpTime
                    * (pScript->pShot->fFovEnd - pScript->pShot->fFovStart)
                   + pScript->pShot->fFovStart;
        } else {
            fFov = pScript->pShot->fFovEnd;
        }
        fFov += GameEffects_FieldOfViewChange();
        if (CamScript_IsSecondViewShot(pScript->pShot)) {
            CA_vSetCameraFieldOfView(
                    RC_spGetRenderCtxCamera(
                            ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[1])), fFov);
        } else {
            CA_vSetCameraFieldOfView(
                    RC_spGetRenderCtxCamera(
                            ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])), fFov);
        }
        pScript->fRoll = pScript->pShot->fRoll;
    } else {
        switch (pScript->nInterpType) {
        case 0:
            CamScript_LerpCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case 13:
            CamScript_LerpPercentOfFlightCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case 15:
            CamScript_LerpPercentToPinCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case 1:
            CamScript_LerpFixedTargetCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case 14:
            CamScript_LerpSwingToBallFlightCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case 2:
        case 11:
        case 12:
            CamScript_ArcCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case 7:
            CamScript_CircleCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        case CAMINTERP_SPLINE:
            CamScript_SplineCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
            break;
        }
    }
    CameraScript_SnapToScript(pScript, pScript->pShot);   // its answer is not used
    pScript->fPrevCamTime = pScript->fCamTime;
    pScript->fCamTime += fTime;
    pScript->fFadeTime += fTime;
    pScript->fCutEaseTime += fTime;
    pScript->fPrevScriptTime = pScript->fScriptTime;
    pScript->fScriptTime += fTime;
    if (pScript->nTriggerKind != CAMEVENT_NONE && pScript->fScriptTime > pScript->fTriggerTime) {
        pScript->nRequestedEvent = pScript->nTriggerKind;
    }
    if (0.0f != fTime) {
        pScript->bBlendPending = 0;
    }
    if (pScript->pNextShot != NULL && pScript->fCamTime > pScript->fInterpTime) {
        if (pScript->nInterpType == 7) {
            pScript->pNextShot = NULL;
            pScript->nInterpType = CAMINTERP_CUT;
        } else {
            CameraScript_GoToNewScript(pScript, pScript->pNextShot, nPlayer, pCam, pSub, pShot);
            CameraScript_SnapToScript(pScript, pScript->pShot);   // its answer is not used
        }
        if (fTime > 0.0f) {
            Vec3_Sub(vPrev, pCam, vMove);
            pScript->fEntrySpeed = (f32)Math_Sqrt(LLMath_LengthSquared3(vMove)) / fTime;
        }
    }
}

// The script frame of a fly-by camera (GolfCamera_ProcessFlyByCamera and the post-shot camera;
// GoStaticCam.c's routes). When the current shot's route has a timing curve
// (StaticCam_GetFlybyTimeCurve), the camera flies along the route (StaticCam_GetFlybyInformation)
// to the point the curve (CamScript_fEvaluateCurve) gives for the share of its fDuration the time
// has reached; at the end it goes on to the next shot and its follow-on with a colour fade from the
// tuning's vFlyByFadeColor over fFlyByFadeTime, or clears the script when there is none. Without a
// curve the camera plays the shot or
// moves on the spline between the shots (CamScript_SplineCameras). Unless b, nothing moves while
// paused or without time.
void CamScript_RunFlybyCamera(int nPlayer, f32* pCam, f32* pSub, CameraScriptSettings_t* pScript,
                              CameraChainLink* pShot, u8 b, f32 fTime) {
    f32 vPrev[4];
    f32 vMove[4];
    f32 vMoveTo[4];
    f32 fFov;
    Curve* pPath;
    f32 fShare;
    f32 fStep;
    f32 fMoveTime = gpCamTuning->fFlyByFadeTime;

    if (pScript->pShot == NULL) return;
    LLMath_CopyVec(gpCamTuning->vFlyByFadeColor, vMoveTo);
    if (!b && !CameraScript_SnapToScript(pScript, pScript->pShot)
        && (gSession.nPaused != 0 || (0.0f == gSession.fFrameTime && 0.0f == fTime))) {
        if (pScript->nFade != CAMFADE_NONE) {
            CamScript_Fade(pScript, fTime);
        }
        return;
    }
    pPath = StaticCam_GetFlybyTimeCurve(pScript->pShot->pick.nRoute);
    if (pPath != NULL) {
        fShare = pScript->fCamTime / pPath->fDuration;
        if (fShare > 1.0f) {
            fShare = 1.0f;
        }
        StaticCam_GetFlybyInformation(pScript, pScript->pShot->pick.nRoute, pCam, pSub, &fFov, nPlayer,
                                      CamScript_fEvaluateCurve(pPath, fShare));
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                                 fFov);
        if (pScript->nFade != CAMFADE_NONE) {
            CamScript_Fade(pScript, fTime);
        }
        if (fShare >= 1.0f) {
            if (pScript->pNextShot != NULL && pScript->pNextShot->pNext != NULL) {
                pScript->pShot = pScript->pNextShot;
                pScript->pNextShot = pScript->pNextShot->pNext;
                pScript->fCamTime = 0.0f;
                pScript->nFade = CAMFADE_IN;
                LLMath_CopyVec(vMoveTo, pScript->vFadeColor);
                pScript->fFadeTime = 0.0f;
                pScript->fFadeLength = fMoveTime;
                pScript->fSegmentShare = 0.0f;
                pScript->fFlyByDist = 0.0f;
                return;
            }
            pScript->pShot = NULL;
            pScript->pNextShot = NULL;
            return;
        }
        pScript->fPrevCamTime = pScript->fCamTime;
        pScript->fCamTime += fTime;
        pScript->fFadeTime += fTime;
        pScript->fInterpTime = pPath->fDuration;
        return;
    }
    LLMath_CopyVec(pCam, vPrev);
    StaticCam_ProcessScript(pScript->pShot, nPlayer, pScript->vCamPos);
    if (pScript->pNextShot != NULL) {
        StaticCam_ProcessScript(pScript->pNextShot, nPlayer, pScript->vNextCamPos);
    }
    if (pScript->pNextShot == NULL || pScript->nInterpType == CAMINTERP_CUT || pScript->nInterpType == 4) {
        vec4flt_Copy3(pScript->vCamPos, pCam);
        CamScript_GetLookAtPoint(pScript->pShot, nPlayer, pSub, pCam, pScript, vPrev, fTime);
        fFov = pScript->pShot->fFovStart;
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                                 fFov);
    } else {
        CamScript_SplineCameras(nPlayer, pCam, pSub, pScript, vPrev, fTime);
    }
    if (pScript->nFade != CAMFADE_NONE) {
        CamScript_Fade(pScript, fTime);
    }
    if (CameraScript_SnapToScript(pScript, pScript->pShot)) {
        pScript->vCamMove[0] = 0.0f;
        pScript->vCamMove[1] = 0.0f;
        pScript->vCamMove[2] = 0.0f;
    } else {
        Vec3_Sub(pCam, vPrev, pScript->vCamMove);
    }
    CameraScript_SnapToScript(pScript, pScript->pShot);   // its answer is not used
    fStep = CamScript_AccelerateTime(pScript, fTime);
    pScript->fPrevCamTime = pScript->fCamTime;
    pScript->fCamTime += fStep;
    pScript->fFadeTime += fStep;
    if (0.0f != fStep) {
        pScript->bBlendPending = 0;
    }
    if (pScript->pNextShot != NULL && pScript->fCamTime > pScript->fInterpTime) {
        CameraScript_GoToNewScript(pScript, pScript->pNextShot, nPlayer, pCam, pSub, pShot);
        CameraScript_SnapToScript(pScript, pScript->pShot);   // its answer is not used
        if (fStep > 0.0f) {
            Vec3_Sub(vPrev, pCam, vMove);
            pScript->fEntrySpeed = (f32)Math_Sqrt(LLMath_LengthSquared3(vMove)) / fStep;
        }
    }
}

// Eases the script's ground height fGroundHeight towards the ground under pCam (by the tuning's
// fGroundHeightShare a frame; with no ground found, fGroundHeight stays and bNoGround asks for the fairway
// fix). With fMaxStep 0 or more, fGroundHeight is kept within it of the ground; never below the course's
// floor. Not on the first frame (CameraScript_SnapToScript) of a shot of bDynamic 1.
static void CamScript_SmoothTerrainHeight(CameraScriptSettings_t* pScript, f32* pCam, u8 b, int nPlayer,
                                          f32 fMaxStep) {
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    f32 fGround;
    f32 fRate;
    f32 fStep;

    pScript->bNoGround = 0;
    if (!CameraScript_SnapToScript(pScript, pScript->pShot) || pScript->pShot->bDynamic != 1) {
        if (pCourse != NULL) {
            fGround = Ter_GetSupportingGroundHeight(pCourse, pCam);
        } else {
            fGround = pScript->fGroundHeight;
        }
        if (fGround < -60000.0f) {
            fGround = Ter_GetLowestGroundHeight(pCourse, pCam);
            if (fGround < -60000.0f) {
                fGround = pScript->fGroundHeight;
                pScript->bNoGround = 1;
            }
        }
        fRate = gpCamTuning->fGroundHeightShare;
        // All three cases ease the same way (only a level fGroundHeight is left alone in golfer state 12).
        if (!b || gPlayers[nPlayer].ball.nCollideCount > 0
            || (s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_SIMULATE) {
            fStep = fGround - pScript->fGroundHeight;
            fStep *= fRate;
            pScript->fGroundHeight += fStep;
        } else if (fGround > pScript->fGroundHeight) {
            fStep = fGround - pScript->fGroundHeight;
            fStep *= fRate;
            pScript->fGroundHeight += fStep;
        } else if (fGround < pScript->fGroundHeight) {
            fStep = fGround - pScript->fGroundHeight;
            fStep *= fRate;
            pScript->fGroundHeight += fStep;
        }
        if (fMaxStep >= 0.0f) {
            if (fGround > pScript->fGroundHeight && fGround - pScript->fGroundHeight > fMaxStep) {
                pScript->fGroundHeight = fGround - fMaxStep;
            } else if (fGround < pScript->fGroundHeight && pScript->fGroundHeight - fGround > fMaxStep) {
                pScript->fGroundHeight = fGround + fMaxStep;
            }
        }
        if (pScript->fGroundHeight < -60000.0f || pScript->fGroundHeight < Ter_GetTGD()->fFloor) {
            pScript->fGroundHeight = Ter_GetTGD()->fFloor;
        }
    }
}

// The script's time step this frame: fTime, except on a fly-by shot (nStateType 0) with shots before
// and after it (pPrev, pNext) when the camera's speed fEntrySpeed is not between the spline speeds
// (CamScript_GetFlybyCamRate) at the start of the move and this frame; then CamScript_GetFlybyTimeStep
// gives a step that eases the speed from fEntrySpeed towards the spline's (with the shot's fInterpTime
// and fLength).
static f32 CamScript_AccelerateTime(CameraScriptSettings_t* pScript, f32 fTime) {
    f32 fSpeed;
    f32 fNow;
    f32 fStart;

    if (pScript == NULL || pScript->pShot == NULL
        || pScript->pShot->nStateType != CAMSTATE_FLYBY) return fTime;
    if (pScript->pShot->pPrev == NULL || pScript->pShot->pNext == NULL) return fTime;
    fSpeed = pScript->fEntrySpeed;
    fNow = CamScript_GetFlybyCamRate(pScript->pShot, pScript->fCamTime / pScript->fInterpTime,
                       (pScript->fCamTime + fTime) / pScript->fInterpTime, fTime);
    fStart = CamScript_GetFlybyCamRate(pScript->pShot, 0.0f, fTime / pScript->fInterpTime, fTime);
    if (fSpeed < fStart && fSpeed > fNow) return fTime;
    if (fSpeed > fStart && fSpeed < fNow) return fTime;
    return CamScript_GetFlybyTimeStep(fSpeed, fNow, pScript->pShot->fInterpTime, pScript->pShot->fLength,
                                      pScript->fCamTime, fTime);
}

// The camera's speed along the spline through a fly-by shot's chain (the shot before, pPrev; the
// shot; its pNext; and that one's pNext, a missing end repeating its neighbour) between the shares fA
// and fB of the way to the next shot, over fTime. 0 when the shot has no next shot.
static f32 CamScript_GetFlybyCamRate(CameraChainLink* pShot, f32 fA, f32 fB, f32 fTime) {
    f32 vPrev[4];
    f32 vFrom[4];
    f32 vTo[4];
    f32 vNext[4];
    f32 vA[4];
    f32 vB[4];
    f32 vDiff[4];
    CameraChainLink* pNext = pShot->pNext;

    if (pNext == NULL) return 0.0f;
    vec4flt_Copy3(pShot->vPos, vFrom);
    vec4flt_Copy3(pShot->pNext->vPos, vTo);
    if (pShot->pPrev == NULL) {
        vec4flt_Copy3(pShot->vPos, vPrev);
    } else {
        vec4flt_Copy3(pShot->pPrev->vPos, vPrev);
    }
    if (pNext->pNext == NULL) {
        vec4flt_Copy3(pShot->pNext->vPos, vNext);
    } else {
        vec4flt_Copy3(pNext->pNext->vPos, vNext);
    }
    CamScript_SplineCamerasByPosition(vPrev, vFrom, vTo, vNext, vA, fA);
    CamScript_SplineCamerasByPosition(vPrev, vFrom, vTo, vNext, vB, fB);
    Vec3_Sub(vB, vA, vDiff);
    return (f32)Math_Sqrt(LLMath_LengthSquared3(vDiff)) / fTime;
}

// The script's colour fade over the view (nFade; CameraController_FadeIn and
// CameraController_FadeOut start it), drawn as the view's colour (GoPostFx.c PostFx_SetFade):
// vFadeColor with its alpha rising from 0 to vFadeColor[3] over fFadeLength (1), falling from it to
// 0 (2), held at it (3), or the view's current colour kept (4, PostFx_GetFadeColor); 5 draws nothing. Once
// fFadeTime passes fFadeLength, 1 turns into 4 and 2 into 5; 4 and 5 end (0) on the next frame that
// has time in it.
void CamScript_Fade(CameraScriptSettings_t* pScript, f32 fTime) {
    f32 v[4];

    vec4flt_Copy3(pScript->vFadeColor, v);
    switch (pScript->nFade) {
    case CAMFADE_OUT:
        v[3] = pScript->vFadeColor[3] * (pScript->fFadeTime / pScript->fFadeLength);
        v[3] = v[3] < 0.0f ? 0.0f : (v[3] > pScript->vFadeColor[3] ? pScript->vFadeColor[3] : v[3]);
        PostFx_SetFade(1, ViewController_GetCurrentViewControllerID(), v);
        break;
    case CAMFADE_IN:
        {
            f32 f;

            if (pScript->fFadeLength > 0.0f) {
                f = pScript->vFadeColor[3] - pScript->vFadeColor[3]
                        * (pScript->fFadeTime / pScript->fFadeLength);
            } else {
                f = 0.0f;
            }
            v[3] = f;
        }
        v[3] = v[3] < 0.0f ? 0.0f : (v[3] > pScript->vFadeColor[3] ? pScript->vFadeColor[3] : v[3]);
        PostFx_SetFade(1, ViewController_GetCurrentViewControllerID(), v);
        break;
    case CAMFADE_HOLD:
        v[3] = pScript->vFadeColor[3];
        v[3] = v[3] < 0.0f ? 0.0f : (v[3] > pScript->vFadeColor[3] ? pScript->vFadeColor[3] : v[3]);
        PostFx_SetFade(1, ViewController_GetCurrentViewControllerID(), v);
        break;
    case CAMFADE_OUT_DONE:
        PostFx_GetFadeColor(ViewController_GetCurrentViewControllerID(), v);
        {
            f32 f = v[3];
            v[3] = f < 0.0f ? 0.0f : (f > pScript->vFadeColor[3] ? pScript->vFadeColor[3] : f);
        }
        PostFx_SetFade(1, ViewController_GetCurrentViewControllerID(), v);
        break;
    case CAMFADE_IN_DONE:
        break;
    }
    if (fTime > 0.0f) {
        if (pScript->nFade == CAMFADE_OUT_DONE || pScript->nFade == CAMFADE_IN_DONE) {
            pScript->nFade = CAMFADE_NONE;
        } else if (pScript->nFade == CAMFADE_IN && pScript->fFadeTime > pScript->fFadeLength) {
            pScript->nFade = CAMFADE_IN_DONE;
        } else if (pScript->nFade == CAMFADE_OUT && pScript->fFadeTime > pScript->fFadeLength) {
            pScript->nFade = CAMFADE_OUT_DONE;
        }
    }
}

// Interp type 0: the camera and the point it looks at move on straight lines from the current shot's
// to the next one's, by CameraScript_GetSmoothTimeParam's share; the field of view (fFovStart), the
// depth of field (fDepthOfField, DepthField.c DF_SetAmount), the blur (fBlur and fScreenShake,
// GoPostFx.c PostFx_SetBlur) and the roll (fRoll, into the script's fRoll) blend the same.
static void CamScript_LerpCameras(int nPlayer, f32* pCam, f32* pSub, CameraScriptSettings_t* pScript,
                                  f32* pPrev, f32 fTime) {
    f32 vMove[4];
    f32 vPos[4];
    CameraChainLink* pShot = pScript->pShot;
    CameraChainLink* pNext = pScript->pNextShot;
    f32 fT = CameraScript_GetSmoothTimeParam(pScript);
    f32 f;
    f32 f90;

    Vec3_Sub(pScript->vNextCamPos, pScript->vCamPos, vMove);
    Vec3_Scale(fT, vMove, vPos);
    Vec3_Add(vPos, pScript->vCamPos, vPos);
    vec4flt_Copy3(vPos, pCam);
    CamScript_GetLookAtPoint(pShot, nPlayer, pScript->aLookAt, pScript->vCamPos, pScript, pPrev, fTime);
    CamScript_GetLookAtPoint(pNext, nPlayer, &pScript->aLookAt[4], pScript->vNextCamPos, pScript, pPrev,
                             fTime);
    Vec3_Sub(&pScript->aLookAt[4], pScript->aLookAt, vMove);
    Vec3_Scale(fT, vMove, vPos);
    Vec3_Add(vPos, pScript->aLookAt, vPos);
    vec4flt_Copy3(vPos, pSub);
    f = fT * (pNext->fFovStart - pShot->fFovStart) + pShot->fFovStart;
    f += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(pScript->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[1])),
                                 f);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                                 f);
    }
    f = fT * (pNext->fDepthOfField - pShot->fDepthOfField) + pShot->fDepthOfField;
    f += GameEffects_DepthOfFieldChange(f);
    DF_SetAmount(nPlayer, f);
    f = fT * (pNext->fBlur - pShot->fBlur) + pShot->fBlur;
    f90 = fT * (pNext->fScreenShake - pShot->fScreenShake) + pShot->fScreenShake;
    if (f > 0.0f || f90 > 0.0f) {
        if (CamScript_IsSecondViewShot(pShot)) {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[1], f90, f);
        } else {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[0], f90, f);
        }
    }
    pScript->fRoll = fT * (pNext->fRoll - pShot->fRoll) + pShot->fRoll;
}

// The blend's share so far: fCamTime over the blend's length fInterpTime, eased to (1 - cos(pi t)) / 2 when
// bSmoothBlend is set or past the middle.
static f32 CameraScript_GetSmoothTimeParam(CameraScriptSettings_t* pScript) {
    f32 fT = pScript->fCamTime / pScript->fInterpTime;

    if (pScript->bSmoothBlend || fT > 0.5f) {
        fT = 1.0f - (0.5f * cosf(PI * fT) + 0.5f);
    }
    return fT;
}

// Interp type 13: as CamScript_LerpCameras, but the share is how much of its flight the ball has
// covered (CamScript_EstimateBallFlightPercent) over the blend's length fInterpTime, kept to 0..1 and never
// going back (kept in fBlendShare).
static void CamScript_LerpPercentOfFlightCameras(int nPlayer, f32* pCam, f32* pSub,
                                                 CameraScriptSettings_t* pScript, f32* pPrev,
                                                 f32 fTime) {
    f32 vMove[4];
    f32 vPos[4];
    CameraChainLink* pShot = pScript->pShot;
    CameraChainLink* pNext = pScript->pNextShot;
    f32 fT = CamScript_EstimateBallFlightPercent(nPlayer, pScript) / pScript->fInterpTime;
    f32 f;
    f32 f90;

    if (fT < 0.0f) {
        fT = 0.0f;
    } else if (fT > 1.0f) {
        fT = 1.0f;
    }
    if (fT < pScript->fBlendShare) {
        fT = pScript->fBlendShare;
    }
    pScript->fBlendShare = fT;
    Vec3_Sub(pScript->vNextCamPos, pScript->vCamPos, vMove);
    Vec3_Scale(fT, vMove, vPos);
    Vec3_Add(vPos, pScript->vCamPos, vPos);
    vec4flt_Copy3(vPos, pCam);
    CamScript_GetLookAtPoint(pShot, nPlayer, pScript->aLookAt, pScript->vCamPos, pScript, pPrev, fTime);
    CamScript_GetLookAtPoint(pNext, nPlayer, &pScript->aLookAt[4], pScript->vNextCamPos, pScript, pPrev,
                             fTime);
    Vec3_Sub(&pScript->aLookAt[4], pScript->aLookAt, vMove);
    Vec3_Scale(fT, vMove, vPos);
    Vec3_Add(vPos, pScript->aLookAt, vPos);
    vec4flt_Copy3(vPos, pSub);
    f = fT * (pNext->fFovStart - pShot->fFovStart) + pShot->fFovStart;
    f += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(pScript->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[1])),
                                 f);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                                 f);
    }
    f = fT * (pNext->fDepthOfField - pShot->fDepthOfField) + pShot->fDepthOfField;
    f += GameEffects_DepthOfFieldChange(f);
    DF_SetAmount(nPlayer, f);
    f = fT * (pNext->fBlur - pShot->fBlur) + pShot->fBlur;
    f90 = fT * (pNext->fScreenShake - pShot->fScreenShake) + pShot->fScreenShake;
    if (f > 0.0f || f90 > 0.0f) {
        if (CamScript_IsSecondViewShot(pShot)) {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[1], f90, f);
        } else {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[0], f90, f);
        }
    }
    pScript->fRoll = fT * (pNext->fRoll - pShot->fRoll) + pShot->fRoll;
}

// Interp type 15: as CamScript_LerpPercentOfFlightCameras, with the share of the way to the pin the
// ball has covered (CamScript_GetBallToPinPercent).
static void CamScript_LerpPercentToPinCameras(int nPlayer, f32* pCam, f32* pSub,
                                              CameraScriptSettings_t* pScript, f32* pPrev, f32 fTime) {
    f32 vMove[4];
    f32 vPos[4];
    CameraChainLink* pShot = pScript->pShot;
    CameraChainLink* pNext = pScript->pNextShot;
    f32 fT = CamScript_GetBallToPinPercent(nPlayer, pScript) / pScript->fInterpTime;
    f32 f;
    f32 f90;

    if (fT < 0.0f) {
        fT = 0.0f;
    } else if (fT > 1.0f) {
        fT = 1.0f;
    }
    if (fT < pScript->fBlendShare) {
        fT = pScript->fBlendShare;
    }
    pScript->fBlendShare = fT;
    Vec3_Sub(pScript->vNextCamPos, pScript->vCamPos, vMove);
    Vec3_Scale(fT, vMove, vPos);
    Vec3_Add(vPos, pScript->vCamPos, vPos);
    vec4flt_Copy3(vPos, pCam);
    CamScript_GetLookAtPoint(pShot, nPlayer, pScript->aLookAt, pScript->vCamPos, pScript, pPrev, fTime);
    CamScript_GetLookAtPoint(pNext, nPlayer, &pScript->aLookAt[4], pScript->vNextCamPos, pScript, pPrev,
                             fTime);
    Vec3_Sub(&pScript->aLookAt[4], pScript->aLookAt, vMove);
    Vec3_Scale(fT, vMove, vPos);
    Vec3_Add(vPos, pScript->aLookAt, vPos);
    vec4flt_Copy3(vPos, pSub);
    f = fT * (pNext->fFovStart - pShot->fFovStart) + pShot->fFovStart;
    f += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(pScript->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[1])),
                                 f);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                                 f);
    }
    f = fT * (pNext->fDepthOfField - pShot->fDepthOfField) + pShot->fDepthOfField;
    f += GameEffects_DepthOfFieldChange(f);
    DF_SetAmount(nPlayer, f);
    f = fT * (pNext->fBlur - pShot->fBlur) + pShot->fBlur;
    f90 = fT * (pNext->fScreenShake - pShot->fScreenShake) + pShot->fScreenShake;
    if (f > 0.0f || f90 > 0.0f) {
        if (CamScript_IsSecondViewShot(pShot)) {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[1], f90, f);
        } else {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[0], f90, f);
        }
    }
    pScript->fRoll = fT * (pNext->fRoll - pShot->fRoll) + pShot->fRoll;
}

// Interp type 1: the camera moves on the straight line from the current shot's position to the next
// one's (by CameraScript_GetSmoothTimeParam's share); its view direction turns from the one shot's
// to the other's about their common axis, and the distance to the point looked at blends between
// the two shots' (as they were before this frame); field of view, depth of field, blur and roll
// blend the same.
static void CamScript_LerpFixedTargetCameras(int nPlayer, f32* pCam, f32* pSub,
                                             CameraScriptSettings_t* pScript, f32* pPrev, f32 fTime) {
    f32 vDir0[4];
    f32 vDir1[4];
    f32 vFromAim[4];
    f32 vToAim[4];
    f32 vMove[4];
    f32 vPos[4];
    f32 vAxis[4];
    f32 qTurn[4];
    CameraChainLink* pShot = pScript->pShot;
    CameraChainLink* pNext = pScript->pNextShot;
    f32 fT = CameraScript_GetSmoothTimeParam(pScript);
    f32 fDot;
    f32 fAngle;
    f32 fDist;
    f32 f;
    f32 f90;

    Vec3_Sub(pScript->vNextCamPos, pScript->vCamPos, vMove);
    Vec3_Scale(fT, vMove, vPos);
    Vec3_Add(vPos, pScript->vCamPos, vPos);
    vec4flt_Copy3(vPos, pCam);
    Vec3_Sub(pScript->vCamPos, pScript->aLookAt, vFromAim);
    CamScript_GetLookAtPoint(pShot, nPlayer, pScript->aLookAt, pScript->vCamPos, pScript, pPrev, fTime);
    Vec3_Sub(pScript->aLookAt, pScript->vCamPos, vDir0);
    if (0.0f != vDir0[0] || 0.0f != vDir0[1] || 0.0f != vDir0[2]) {
        LLMath_Normalize3(vDir0, vDir0);
    }
    Vec3_Sub(pScript->vNextCamPos, &pScript->aLookAt[4], vToAim);
    CamScript_GetLookAtPoint(pNext, nPlayer, &pScript->aLookAt[4], pScript->vNextCamPos, pScript, pPrev,
                             fTime);
    Vec3_Sub(&pScript->aLookAt[4], pScript->vNextCamPos, vDir1);
    if (0.0f != vDir1[0] || 0.0f != vDir1[1] || 0.0f != vDir1[2]) {
        LLMath_Normalize3(vDir1, vDir1);
    }
    // the dot product clamped to -1..1 (worked out again for each test)
    fDot = LLMath_DotProduct3(vDir0, vDir1) < -1.0f ? -1.0f
         : (LLMath_DotProduct3(vDir0, vDir1) > 1.0f ? 1.0f : LLMath_DotProduct3(vDir0, vDir1));
    fAngle = acosf(fDot);
    fAngle *= fT;
    vec4flt_CrossProduct(vDir0, vDir1, vAxis);
    if (0.0f != vAxis[0] || 0.0f != vAxis[1] || 0.0f != vAxis[2]) {
        LLMath_Normalize3(vAxis, vAxis);
    }
    Vec3_Scale(fAngle, vAxis, vAxis);
    Quat_BuildFromVector(vAxis, qTurn);
    vDir0[3] = 0.0f;
    Quat_RotateVector(qTurn, vDir0, pSub);
    if (0.0f != pSub[0] || 0.0f != pSub[1] || 0.0f != pSub[2]) {
        LLMath_Normalize3(pSub, pSub);
    }
    fDist = Math_Sqrt(LLMath_LengthSquared3(vFromAim));
    Vec3_Scale(fT * ((f32)Math_Sqrt(LLMath_LengthSquared3(vToAim)) - fDist) + fDist, pSub, pSub);
    Vec3_Add(pCam, pSub, pSub);
    f = fT * (pNext->fFovStart - pShot->fFovStart) + pShot->fFovStart;
    f += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(pScript->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[1])),
                                 f);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                                 f);
    }
    f = fT * (pNext->fDepthOfField - pShot->fDepthOfField) + pShot->fDepthOfField;
    f += GameEffects_DepthOfFieldChange(f);
    DF_SetAmount(nPlayer, f);
    f = fT * (pNext->fBlur - pShot->fBlur) + pShot->fBlur;
    f90 = fT * (pNext->fScreenShake - pShot->fScreenShake) + pShot->fScreenShake;
    if (f > 0.0f || f90 > 0.0f) {
        if (CamScript_IsSecondViewShot(pShot)) {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[1], f90, f);
        } else {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[0], f90, f);
        }
    }
    pScript->fRoll = fT * (pNext->fRoll - pShot->fRoll) + pShot->fRoll;
}

// Interp type 14, from the swing camera to the ball-flight camera: the camera moves on the straight
// line between the two shots' positions. The point it looks at is the current shot's look-at point
// plus the share of the way from a point along the current view direction (at the ball's level
// distance from the camera) to the next shot's look-at point; field of view, depth of field, blur
// and roll blend by the share (CameraScript_GetSmoothTimeParam).
static void CamScript_LerpSwingToBallFlightCameras(int nPlayer, f32* pCam, f32* pSub,
                                                   CameraScriptSettings_t* pScript, f32* pPrev, f32 fTime) {
    f32 vDir[4];
    f32 vFromAim[4];
    f32 vMove[4];
    f32 vPos[4];
    f32 vBall[4];
    CameraChainLink* pShot = pScript->pShot;
    CameraChainLink* pNext = pScript->pNextShot;
    f32 fT = CameraScript_GetSmoothTimeParam(pScript);
    f32 f;
    f32 f90;

    Vec3_Sub(pScript->vNextCamPos, pScript->vCamPos, vMove);
    Vec3_Scale(fT, vMove, vPos);
    Vec3_Add(vPos, pScript->vCamPos, vPos);
    vec4flt_Copy3(vPos, pCam);
    Vec3_Sub(pScript->vCamPos, pScript->aLookAt, vFromAim);
    CamScript_GetLookAtPoint(pShot, nPlayer, pScript->aLookAt, pScript->vCamPos, pScript, pPrev, fTime);
    Vec3_Sub(pScript->aLookAt, pScript->vCamPos, vDir);
    if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
        LLMath_Normalize3(vDir, vDir);
    }
    Vec3_Sub(gPlayers[nPlayer].ball.vPos, pScript->vCamPos, vBall);
    vBall[1] = 0.0f;
    Vec3_Scale(Math_Sqrt(LLMath_LengthSquared3(vBall)), vDir, vDir);
    Vec3_Add(vDir, pScript->vCamPos, vDir);
    CamScript_GetLookAtPoint(pNext, nPlayer, &pScript->aLookAt[4], pScript->vNextCamPos, pScript, pPrev,
                             fTime);
    Vec3_Sub(&pScript->aLookAt[4], vDir, vMove);
    Vec3_Scale(fT, vMove, vPos);
    Vec3_Add(vPos, pScript->aLookAt, vPos);
    vec4flt_Copy3(vPos, pSub);
    f = fT * (pNext->fFovStart - pShot->fFovStart) + pShot->fFovStart;
    f += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(pScript->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[1])),
                                 f);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                                 f);
    }
    f = fT * (pNext->fDepthOfField - pShot->fDepthOfField) + pShot->fDepthOfField;
    f += GameEffects_DepthOfFieldChange(f);
    DF_SetAmount(nPlayer, f);
    f = fT * (pNext->fBlur - pShot->fBlur) + pShot->fBlur;
    f90 = fT * (pNext->fScreenShake - pShot->fScreenShake) + pShot->fScreenShake;
    if (f > 0.0f || f90 > 0.0f) {
        if (CamScript_IsSecondViewShot(pShot)) {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[1], f90, f);
        } else {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[0], f90, f);
        }
    }
    pScript->fRoll = fT * (pNext->fRoll - pShot->fRoll) + pShot->fRoll;
}

// Interp type 3: the camera, the point it looks at and the field of view follow splines
// (CamScript_SplineCamerasByPositionAndLook) through the current and next shots, with the shot
// before the current one (pPrev) and the one after the next (pNext) as the outer points (the shots' own
// when there are none); depth of field, blur and roll blend by the camera's time over the blend's length
// fInterpTime.
static void CamScript_SplineCameras(int nPlayer, f32* pCam, f32* pSub, CameraScriptSettings_t* pScript,
                                    f32* pPrev, f32 fTime) {
    f32 vPrevPos[4];
    f32 vPos0[4];
    f32 vPos1[4];
    f32 vNextPos[4];
    f32 vPrevLook[4];
    f32 vLook0[4];
    f32 vLook1[4];
    f32 vNextLook[4];
    f32 fFov;
    f32 f;
    f32 f90;
    f32 fT = pScript->fCamTime / pScript->fInterpTime;
    CameraChainLink* pShot = pScript->pShot;
    CameraChainLink* pNext = pScript->pNextShot;

    vec4flt_Copy3(pScript->vCamPos, vPos0);
    vec4flt_Copy3(pScript->vNextCamPos, vPos1);
    if (pShot->pPrev == NULL) {
        vec4flt_Copy3(pScript->vCamPos, vPrevPos);
    } else {
        vec4flt_Copy3(pShot->pPrev->vPos, vPrevPos);
    }
    if (pNext->pNext == NULL) {
        vec4flt_Copy3(pScript->vNextCamPos, vNextPos);
    } else {
        vec4flt_Copy3(pNext->pNext->vPos, vNextPos);
    }
    vec4flt_Copy3(pSub, vLook0);
    CamScript_GetLookAtPoint(pShot, nPlayer, vLook0, pScript->vCamPos, pScript, pPrev, fTime);
    vec4flt_Copy3(pSub, vLook1);
    CamScript_GetLookAtPoint(pNext, nPlayer, vLook1, pScript->vNextCamPos, pScript, pPrev, fTime);
    if (pShot->pPrev == NULL) {
        vec4flt_Copy3(vLook0, vPrevLook);
    } else {
        vec4flt_Copy3(pSub, vPrevLook);
        CamScript_GetLookAtPoint(pShot->pPrev, nPlayer, vPrevLook, pCam, pScript, pPrev, fTime);
    }
    if (pNext->pNext == NULL) {
        vec4flt_Copy3(vLook1, vNextLook);
    } else {
        vec4flt_Copy3(pSub, vNextLook);
        CamScript_GetLookAtPoint(pNext->pNext, nPlayer, vNextLook, pCam, pScript, pPrev, fTime);
    }
    CamScript_SplineCamerasByPositionAndLook(vPrevPos, vPos0, vPos1, vNextPos, vPrevLook, vLook0, vLook1,
                                             vNextLook, pCam, pSub, &fFov,
                pShot->fFovStart, pNext->fFovStart, fT);
    fFov += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(pScript->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[1])),
                                 fFov);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                                 fFov);
    }
    f = fT * (pNext->fDepthOfField - pShot->fDepthOfField) + pShot->fDepthOfField;
    f += GameEffects_DepthOfFieldChange(f);
    DF_SetAmount(nPlayer, f);
    f = fT * (pNext->fBlur - pShot->fBlur) + pShot->fBlur;
    f90 = fT * (pNext->fScreenShake - pShot->fScreenShake) + pShot->fScreenShake;
    if (f > 0.0f || f90 > 0.0f) {
        if (CamScript_IsSecondViewShot(pShot)) {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[1], f90, f);
        } else {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[0], f90, f);
        }
    }
    pScript->fRoll = fT * (pNext->fRoll - pShot->fRoll) + pShot->fRoll;
}

// Interp types 2, 11 and 12: the point looked at moves on the straight line between the two shots'
// look-at points; the camera swings round it from the one position to the other
// (CamUtils_vCalcArcPosition, the way round nArcDir that CamScript_PickArcDirection picks on the
// blend's first frame); field of view, depth of field, blur and roll blend by the share
// (CameraScript_GetSmoothTimeParam).
static void CamScript_ArcCameras(int nPlayer, f32* pCam, f32* pSub, CameraScriptSettings_t* pScript,
                                 f32* pPrev, f32 fTime) {
    f32 vMove[4];
    f32 vPos[4];
    CameraChainLink* pShot = pScript->pShot;
    CameraChainLink* pNext = pScript->pNextShot;
    f32 fT = CameraScript_GetSmoothTimeParam(pScript);
    f32 f;
    f32 f90;

    CamScript_GetLookAtPoint(pShot, nPlayer, pScript->aLookAt, pScript->vCamPos, pScript, pPrev, fTime);
    CamScript_GetLookAtPoint(pNext, nPlayer, &pScript->aLookAt[4], pScript->vNextCamPos, pScript, pPrev,
                             fTime);
    Vec3_Sub(&pScript->aLookAt[4], pScript->aLookAt, vMove);
    Vec3_Scale(fT, vMove, vPos);
    Vec3_Add(vPos, pScript->aLookAt, vPos);
    vec4flt_Copy3(vPos, pSub);
    if (0.0f == pScript->fCamTime) {
        CamScript_PickArcDirection(pScript, pSub, nPlayer, pPrev, fTime);
    }
    CamUtils_vCalcArcPosition(pScript->vCamPos, pScript->vNextCamPos, pSub, pScript->nArcDir, pCam, fT);
    f = fT * (pNext->fFovStart - pShot->fFovStart) + pShot->fFovStart;
    f += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(pScript->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[1])),
                                 f);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                                 f);
    }
    f = fT * (pNext->fDepthOfField - pShot->fDepthOfField) + pShot->fDepthOfField;
    f += GameEffects_DepthOfFieldChange(f);
    DF_SetAmount(nPlayer, f);
    f = fT * (pNext->fBlur - pShot->fBlur) + pShot->fBlur;
    f90 = fT * (pNext->fScreenShake - pShot->fScreenShake) + pShot->fScreenShake;
    if (f > 0.0f || f90 > 0.0f) {
        if (CamScript_IsSecondViewShot(pShot)) {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[1], f90, f);
        } else {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[0], f90, f);
        }
    }
    pScript->fRoll = fT * (pNext->fRoll - pShot->fRoll) + pShot->fRoll;
}

// Interp type 7: there and back. The share runs to 1 at the blend's middle and back to 0; the point
// looked at, the camera's swing (CamUtils_vCalcArcPosition, way round nArcDir: CAMERA_ARC_ANGLE_DOWN
// going, CAMERA_ARC_ANGLE_UP coming back), the field of view, depth of field and blur follow it; the
// roll (fRoll) blends by the doubled share instead.
static void CamScript_CircleCameras(int nPlayer, f32* pCam, f32* pSub, CameraScriptSettings_t* pScript,
                                    f32* pPrev, f32 fTime) {
    f32 vMove[4];
    f32 vPos[4];
    CameraChainLink* pShot = pScript->pShot;
    CameraChainLink* pNext = pScript->pNextShot;
    f32 fT = CameraScript_GetSmoothTimeParam(pScript);
    f32 f;
    f32 fShare;
    f32 f90;

    fT *= 2.0f;
    if (fT > 1.0f) {
        fShare = 1.0f - (fT - 1.0f);
    } else {
        fShare = fT;
    }
    CamScript_GetLookAtPoint(pShot, nPlayer, pScript->aLookAt, pScript->vCamPos, pScript, pPrev, fTime);
    CamScript_GetLookAtPoint(pNext, nPlayer, &pScript->aLookAt[4], pScript->vNextCamPos, pScript, pPrev,
                             fTime);
    Vec3_Sub(&pScript->aLookAt[4], pScript->aLookAt, vMove);
    Vec3_Scale(fShare, vMove, vPos);
    Vec3_Add(vPos, pScript->aLookAt, vPos);
    vec4flt_Copy3(vPos, pSub);
    if (fT < 1.0f) {
        pScript->nArcDir = CAMERA_ARC_ANGLE_DOWN;
    } else {
        pScript->nArcDir = CAMERA_ARC_ANGLE_UP;
    }
    CamUtils_vCalcArcPosition(pScript->vCamPos, pScript->vNextCamPos, pSub, pScript->nArcDir, pCam, fShare);
    f = fShare * (pNext->fFovStart - pShot->fFovStart) + pShot->fFovStart;
    f += GameEffects_FieldOfViewChange();
    if (CamScript_IsSecondViewShot(pScript->pShot)) {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[1])),
                                 f);
    } else {
        CA_vSetCameraFieldOfView(
                RC_spGetRenderCtxCamera(
                        ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])),
                                 f);
    }
    f = fShare * (pNext->fDepthOfField - pShot->fDepthOfField) + pShot->fDepthOfField;
    f += GameEffects_DepthOfFieldChange(f);
    DF_SetAmount(nPlayer, f);
    f = fShare * (pNext->fBlur - pShot->fBlur) + pShot->fBlur;
    f90 = fShare * (pNext->fScreenShake - pShot->fScreenShake) + pShot->fScreenShake;
    if (f > 0.0f || f90 > 0.0f) {
        if (CamScript_IsSecondViewShot(pShot)) {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[1], f90, f);
        } else {
            PostFx_SetBlur(1, gPlayers[nPlayer].viewControllerID[0], f90, f);
        }
    }
    // the roll blends by fT (0..2), the rest by fShare
    pScript->fRoll = fT * (pNext->fRoll - pShot->fRoll) + pShot->fRoll;
}

// Picks the way round (nArcDir, a CameraArcMode_e) of an arced move between the two shots. For blend
// kind 12 it is CAMERA_ARC_ANGLE_UP for a left-handed golfer (CameraScript_FlipCameraForLefty), else
// CAMERA_ARC_ANGLE_DOWN; kind 11 the other way. Otherwise each way's curve midpoint
// (CamUtils_vCalcArcPosition, round the halfway point of the two look-at points) is tested against
// the in-bounds outlines (Ter_PointInOOBNetwork), and the way whose point alone is inside is taken;
// when both or neither are, CAMERA_ARC_EITHER_WAY.
static void CamScript_PickArcDirection(CameraScriptSettings_t* pScript, f32* pSub, int nPlayer, f32* pPrev,
                                       f32 fTime) {
    f32 vSide1[4];
    f32 vSide2[4];
    f32 vLook[4];
    f32 vNextLook[4];
    f32 vMid[4];
    f32 vHalf[4];
    f32 vPoint[4];
    u8 bIn1;
    u8 bIn2;

    if (pScript->nInterpType == 12) {
        if (CameraScript_FlipCameraForLefty(nPlayer, NULL)) {
            pScript->nArcDir = CAMERA_ARC_ANGLE_UP;
        } else {
            pScript->nArcDir = CAMERA_ARC_ANGLE_DOWN;
        }
    } else if (pScript->nInterpType == 11) {
        if (CameraScript_FlipCameraForLefty(nPlayer, NULL)) {
            pScript->nArcDir = CAMERA_ARC_ANGLE_DOWN;
        } else {
            pScript->nArcDir = CAMERA_ARC_ANGLE_UP;
        }
    } else {
        vec4flt_Copy3(pSub, vLook);
        CamScript_GetLookAtPoint(pScript->pShot, nPlayer, vLook, pScript->vCamPos, pScript, pPrev, fTime);
        vec4flt_Copy3(pSub, vNextLook);
        CamScript_GetLookAtPoint(pScript->pNextShot, nPlayer, vNextLook, pScript->vNextCamPos, pScript,
                                 pPrev, fTime);
        Vec3_Sub(vNextLook, vLook, vHalf);
        Vec3_Scale(0.5f, vHalf, vPoint);
        Vec3_Add(vPoint, vLook, vPoint);
        vec4flt_Copy3(vPoint, vMid);
        pScript->nArcDir = CAMERA_ARC_ANGLE_DOWN;
        CamUtils_vCalcArcPosition(pScript->vCamPos, pScript->vNextCamPos, vMid, CAMERA_ARC_ANGLE_DOWN,
                                  vSide1, 0.5f);
        pScript->nArcDir = CAMERA_ARC_ANGLE_UP;
        CamUtils_vCalcArcPosition(pScript->vCamPos, pScript->vNextCamPos, vMid, CAMERA_ARC_ANGLE_UP,
                                  vSide2, 0.5f);
        bIn1 = Ter_PointInOOBNetwork(vSide1);
        bIn2 = Ter_PointInOOBNetwork(vSide2);
        if (!bIn1) {
            if (!bIn2) {
                pScript->nArcDir = CAMERA_ARC_EITHER_WAY;
            } else {
                pScript->nArcDir = CAMERA_ARC_ANGLE_UP;
            }
        } else if (!bIn2) {
            pScript->nArcDir = CAMERA_ARC_ANGLE_DOWN;
        } else {
            pScript->nArcDir = CAMERA_ARC_EITHER_WAY;
        }
    }
}

// Where the camera looks, by the shot's look-at kind nLookAtKind, into pOut: 0 the ball in flight
// (lagged by CameraScript_LagBallFlight after the first frame; the pin in golfer state 18), 23
// ahead of the ball along its velocity (fLookSideOffset level, fLookUpOffset up), 13 and 15 the
// ball (13 the ground under it, its height eased), 14 the ball at the camera's height, 1
// Player.Pos, 2 and 3 halfway between the golfer's ankles, 4 and 5 bone 1, 6 and 7 bone 10
// (3, 5 and 7 lagged by CameraScript_LagTargetPoint), 9 the aim (Player.bouncePos, lagged
// by CameraScript_LagAimMarker), 10 the pin, 11 the player's tee, 22 and 24 the shot's vLook. Most
// points are raised by the shot's fLookUpOffset and moved fLookSideOffset sideways
// (CameraScript_OffsetLookVector; the other way for a lefty where CameraScript_FlipCameraForLefty
// says so). The shoulder shake (CameraScript_CalculateShoulderShake) at the script's time
// fPrevScriptTime is taken off first (not on the shot's first frame) and the one at fScriptTime
// added last. On the first frame (CameraScript_SnapToScript) points are set outright rather than
// eased.
static void CamScript_GetLookAtPoint(CameraChainLink* pShot, int nPlayer, f32* pOut, f32* pCam,
                                     CameraScriptSettings_t* pScript, f32* pVec, f32 fTime) {
    f32 vPos[4];
    f32 vDiff[4];
    f32 vBone47[4];
    f32 vBone39[4];
    f32 vMid[4];
    f32 vBone1[4];
    f32 vBone10[4];
    f32 vVel[4];
    f32 vAim[4];
    f32 vOffset[4];
    f32 fY;
    f32 fLen;
    f32 fStep;
    TGD_TerrainInfo* pCourse;
    int nPin;
    int nTee;

    if (!CameraScript_SnapToScript(pScript, pShot)) {
        CameraScript_CalculateShoulderShake(pShot, vOffset, pScript->fPrevScriptTime, pShot->fShakeSpeed);
        Vec3_Sub(pOut, vOffset, pOut);
    }
    switch (pShot->nLookAtKind) {
    case CAMPOINT_BALL:
        if ((s8)GOLFERSTATE_GetCurrentState(nPlayer) == GS_REMOVE_BALL) {
            pCourse = Ter_GetTGD();
            nPin = Game_CurrentPinSet();
            vec4flt_Copy3(&pCourse->pin[nPin].x, pOut);
        } else if (CameraScript_SnapToScript(pScript, pShot)) {
            DynamicCam_GetSmoothBallLocation(pScript, pShot, nPlayer, vPos, 0);
            if (pScript->bFairwayFix) {
                // not steeper than 1 in 5 down to the camera, once it is far enough out
                Vec3_Sub(vPos, pCam, vDiff);
                fY = vDiff[1];
                vDiff[1] = 0.0f;
                fLen = Math_Sqrt(LLMath_LengthSquared3(vDiff));
                if (fY / fLen < -0.2f && fLen > gpCamTuning->fSteepAimMinDist) {
                    vPos[1] = pCam[1] - 0.2f * fLen;
                }
            }
            vec4flt_Copy3(vPos, pOut);
            pOut[1] = CameraScript_GetBallHeightWithMaxHeight(nPlayer, pScript, vPos, pCam, pShot);
            CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
            pScript->fLagAngle = gpCamTuning->fBallLagAngle;
        } else {
            CameraScript_LagBallFlight(nPlayer, pOut, pCam, pShot, pScript, pVec, fTime);
        }
        break;
    case CAMPOINT_BALL_AHEAD:
        vec4flt_Copy3(gPlayers[nPlayer].ball.vVel, vVel);
        vVel[1] = 0.0f;
        Vec3_Scale(pShot->fLookSideOffset, vVel, vVel);
        vVel[1] = pShot->fLookUpOffset * gPlayers[nPlayer].ball.vVel[1];
        Vec3_Add(gPlayers[nPlayer].ball.vPos, vVel, vAim);
        if (CameraScript_SnapToScript(pScript, pShot)) {
            vec4flt_Copy3(vAim, pOut);
        } else {
            CameraScript_LagTargetPoint(nPlayer, pOut, pCam, vAim, pShot, pScript, fTime,
                                        gpCamTuning->fBallLagAngle);
        }
        CameraScript_KeepPointInView(nPlayer, pCam, pOut, gPlayers[nPlayer].ball.vPos, pScript,
                                     gpCamTuning->fBallLagAngle);
        break;
    case CAMPOINT_BALL_EXACT:
        vec4flt_Copy3(gPlayers[nPlayer].ball.vPos, pOut);
        break;
    case CAMPOINT_BALL_GROUND:
        if (CameraScript_SnapToScript(pScript, pShot)) {
            vec4flt_Copy3(gPlayers[nPlayer].ball.vPos, pOut);
            pOut[1] -= gPlayers[nPlayer].ball.fHeight;
            CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        } else if (GameEffects_BallUpdatesThisFrame(nPlayer) != 0) {
            vec4flt_Copy3(gPlayers[nPlayer].ball.vPos, vPos);
            vPos[1] -= gPlayers[nPlayer].ball.fHeight;
            CameraScript_OffsetLookVector(vPos, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
            fStep = vPos[1] - pOut[1];
            fStep *= gpCamTuning->fGroundLookHeightShare;
            pOut[0] = vPos[0];
            pOut[1] += fStep;
            pOut[2] = vPos[2];
            CameraScript_KeepPointInView(nPlayer, pCam, pOut, pOut, pScript, gpCamTuning->fBallLagAngle);
        }
        break;
    case CAMPOINT_BALL_SPOT:
        vec4flt_Copy3(gPlayers[nPlayer].Pos, pOut);
        if (CameraScript_FlipCameraForLefty(nPlayer, pShot)) {
            CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, -pShot->fLookSideOffset);
        } else {
            CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        }
        break;
    case CAMPOINT_GOLFER_FEET:
        Character_GetBonePos(gPlayers[nPlayer].pCharacterAnim, SKEL_BONE_RANKL, vBone39);
        Character_GetBonePos(gPlayers[nPlayer].pCharacterAnim, SKEL_BONE_LANKL, vBone47);
        Vec3_Add(vBone39, vBone47, vMid);
        Vec3_Scale(0.5f, vMid, vMid);
        vec4flt_Copy3(vMid, pOut);
        if (CameraScript_FlipCameraForLefty(nPlayer, pShot)) {
            CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, -pShot->fLookSideOffset);
        } else {
            CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        }
        break;
    case CAMPOINT_GOLFER_FEET_LAGGED:
        Character_GetBonePos(gPlayers[nPlayer].pCharacterAnim, SKEL_BONE_RANKL, vBone39);
        Character_GetBonePos(gPlayers[nPlayer].pCharacterAnim, SKEL_BONE_LANKL, vBone47);
        Vec3_Add(vBone39, vBone47, vMid);
        Vec3_Scale(0.5f, vMid, vMid);
        if (CameraScript_SnapToScript(pScript, pShot)) {
            vec4flt_Copy3(vMid, pOut);
            if (CameraScript_FlipCameraForLefty(nPlayer, pShot)) {
                CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, -pShot->fLookSideOffset);
            } else {
                CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
            }
        } else {
            CameraScript_LagTargetPoint(nPlayer, pOut, pCam, vMid, pShot, pScript, fTime,
                                        gpCamTuning->fGolferLagAngle);
        }
        break;
    case CAMPOINT_GOLFER_WAIST:
        Character_GetBonePos(gPlayers[nPlayer].pCharacterAnim, 1, vBone1);
        vec4flt_Copy3(vBone1, pOut);
        if (CameraScript_FlipCameraForLefty(nPlayer, pShot)) {
            CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, -pShot->fLookSideOffset);
        } else {
            CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        }
        break;
    case CAMPOINT_GOLFER_WAIST_LAGGED:
        Character_GetBonePos(gPlayers[nPlayer].pCharacterAnim, 1, vBone1);
        if (CameraScript_SnapToScript(pScript, pShot)) {
            vec4flt_Copy3(vBone1, pOut);
            if (CameraScript_FlipCameraForLefty(nPlayer, pShot)) {
                CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, -pShot->fLookSideOffset);
            } else {
                CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
            }
        } else {
            CameraScript_LagTargetPoint(nPlayer, pOut, pCam, vBone1, pShot, pScript, fTime,
                                        gpCamTuning->fGolferLagAngle);
        }
        break;
    case CAMPOINT_GOLFER_HEAD:
        Character_GetBonePos(gPlayers[nPlayer].pCharacterAnim, 10, vBone10);
        vec4flt_Copy3(vBone10, pOut);
        if (CameraScript_FlipCameraForLefty(nPlayer, pShot)) {
            CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, -pShot->fLookSideOffset);
        } else {
            CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        }
        break;
    case CAMPOINT_GOLFER_HEAD_LAGGED:
        Character_GetBonePos(gPlayers[nPlayer].pCharacterAnim, 10, vBone10);
        if (CameraScript_SnapToScript(pScript, pShot)) {
            vec4flt_Copy3(vBone10, pOut);
            if (CameraScript_FlipCameraForLefty(nPlayer, pShot)) {
                CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, -pShot->fLookSideOffset);
            } else {
                CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
            }
        } else {
            CameraScript_LagTargetPoint(nPlayer, pOut, pCam, vBone10, pShot, pScript, fTime,
                                        gpCamTuning->fGolferLagAngle);
        }
        break;
    case CAMPOINT_PIN:
        nPin = Game_CurrentPinSet();
        pCourse = Ter_GetTGD();
        vec4flt_Copy3(&pCourse->pin[nPin].x, pOut);
        CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        break;
    case CAMPOINT_TEE:
        nTee = gSession.nTeeSet[nPlayer];
        pCourse = Ter_GetTGD();
        vec4flt_Copy3(&pCourse->tee[nTee].x, pOut);
        CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        break;
    case CAMPOINT_AIM:
        if (CameraScript_SnapToScript(pScript, pShot) || pScript->pNextShot != NULL) {
            vec4flt_Copy3(gPlayers[nPlayer].bouncePos, pOut);
            CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        } else {
            CameraScript_LagAimMarker(nPlayer, pOut, pCam, pShot, 1, 0, gpCamTuning->fAimMarkerLag, 0.0f,
                                      gpCamTuning->fAimMarkerHeightShare);
        }
        break;
    case CAMPOINT_BALL_LEVEL:
        DynamicCam_GetSmoothBallLocation(pScript, pShot, nPlayer, pOut, 0);
        pOut[1] = pCam[1];
        CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        break;
    case CAMPOINT_SHOT_TARGET:
    case CAMPOINT_SHOT_POINT:
        vec4flt_Copy3(pShot->vLook, pOut);
        CameraScript_OffsetLookVector(pOut, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        break;
    }
    CameraScript_SnapToScript(pScript, pShot);    // its answer is not used
    CameraScript_CalculateShoulderShake(pShot, vOffset, pScript->fScriptTime, pShot->fShakeSpeed);
    Vec3_Add(pOut, vOffset, pOut);
}

// The shot's wobble at time fTime (at speed fSpeed, 0.1 at least): three sums of cosines at
// unrelated rates, each 0..1 less a half, scaled by the shot's fShakeAmount over the tuning's
// fShoulderShakeScale. Nothing without fShakeAmount.
static void CameraScript_CalculateShoulderShake(CameraChainLink* pShot, f32* pOut, f32 fTime, f32 fSpeed) {
    f32 fX;
    f32 fY;
    f32 fT;
    f32 fZ;

    if (pShot->fShakeAmount > 0.0f) {
        if (fSpeed < 0.1f) {
            fT = 0.1f * fTime;
        } else {
            fT = fTime * fSpeed;
        }
        fX = (cosf(5.0f * fT) + cosf(7.0f * fT / 3.0f) + cosf(fT / 5.0f) + 3.0f) / 6.0f;
        fY = (fX + cosf(9.0f * fT)) / 2.0f;
        fZ = (fY + cosf(11.0f * fT)) / 2.0f;
        fX -= 0.5f;
        fY -= 0.5f;
        fZ -= 0.5f;
        pOut[0] = fX * (pShot->fShakeAmount / gpCamTuning->fShoulderShakeScale);
        pOut[1] = fY * (pShot->fShakeAmount / gpCamTuning->fShoulderShakeScale);
        pOut[2] = fZ * (pShot->fShakeAmount / gpCamTuning->fShoulderShakeScale);
        pOut[3] = 0.0f;
    } else {
        pOut[0] = 0.0f;
        pOut[1] = 0.0f;
        pOut[2] = 0.0f;
        pOut[3] = 0.0f;
    }
}

// Turns the look-at point pSub (level, about the camera pCam) towards the aim marker
// (Player.bouncePos, moved by pShot's fLookUpOffset and fLookSideOffset when there is one) by the
// angle between them over fRate frames' worth (at least 1), keeping the goal's level distance; its
// height moves by fYShare of the way. With bClose an aim nearer than the tuning's fAimMarkerMinDist
// is pushed out; with bLimit, one farther than fMinDist sits at most fAimMarkerMaxDrop below the
// camera. Nothing while paused.
void CameraScript_LagAimMarker(int nPlayer, f32* pSub, f32* pCam, CameraChainLink* pShot, u8 bClose,
                               u8 bLimit, f32 fRate, f32 fMinDist, f32 fYShare) {
    f32 vGoal[4];
    f32 vCur[4];
    f32 vDir[4];
    f32 vToGoal[4];
    f32 vFlat[4];
    f32 qTurn[4];
    f32 vAxis[4];
    f32 vAim[4];
    f32 fFrames;
    f32 fDiv;
    f32 fDist;
    f32 fOldY;
    f32 fAimY;
    f32 fAngle;
    f32 fMin;
    f32 fA;
    f32 fB;

    fFrames = 0.0f;
    if (0.0f != gSession.fFrameTime) {
        fFrames = fRate * (1.0f / (FRAME_RATE * gSession.fFrameTime));
    }
    fDiv = 1.0f;
    if (fDiv <= fFrames) {
        fDiv = fFrames;
    }
    if (0.0f != fDiv && gSession.nPaused == 0) {
        vec4flt_Copy3(gPlayers[nPlayer].bouncePos, vAim);
        fOldY = pSub[1];
        vec4flt_Copy3(vAim, vGoal);
        if (pShot != NULL) {
            CameraScript_OffsetLookVector(vGoal, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        }
        Vec3_Sub(vGoal, pCam, vDir);
        fMin = gpCamTuning->fAimMarkerMinDist;
        fB = 1.0f / Camera_GetLensFovScale(
                        RC_spGetRenderCtxCamera(
                                ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])));
        fMin *= fB;
        fMin *= -vDir[1];
        vDir[1] = 0.0f;
        fA = Math_Sqrt(LLMath_LengthSquared3(vDir));
        if (fA < fMin && bClose) {
            if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
                LLMath_Normalize3(vDir, vDir);
            }
            Vec3_Scale(fMin, vDir, vDir);
            fAimY = vAim[1];
            vDir[1] = (vGoal[1] - fAimY) * ((f32)Math_Sqrt(LLMath_LengthSquared3(vDir)) / fMin) + fAimY
                    - pCam[1];
            Vec3_Add(vDir, pCam, vGoal);
        }
        if (bLimit) {
            Vec3_Sub(vGoal, pCam, vFlat);
            vFlat[1] = 0.0f;
            if ((f32)Math_Sqrt(LLMath_LengthSquared3(vFlat)) > fMinDist
                && pCam[1] - vGoal[1] > gpCamTuning->fAimMarkerMaxDrop) {
                vGoal[1] = pCam[1] - gpCamTuning->fAimMarkerMaxDrop;
            }
        }
        Vec3_Sub(pSub, pCam, vCur);
        vCur[1] = 0.0f;
        Vec3_Sub(vGoal, pCam, vDir);
        vDir[1] = 0.0f;
        fDist = Math_Sqrt(LLMath_LengthSquared3(vDir));
        Vec3_Sub(vGoal, pSub, vToGoal);  // vToGoal is not read
        if (0.0f != vCur[0] || 0.0f != vCur[1] || 0.0f != vCur[2]) {
            LLMath_Normalize3(vCur, vCur);
        }
        if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
            LLMath_Normalize3(vDir, vDir);
        }
        // the dot product is taken up to three times, as a clamp macro would
        fAngle = acosf(LLMath_DotProduct3(vCur, vDir) < -1.0f ? -1.0f
                       : (LLMath_DotProduct3(vCur, vDir) > 1.0f ? 1.0f : LLMath_DotProduct3(vCur, vDir)))
                 / fDiv;
        vec4flt_CrossProduct(vCur, vDir, vAxis);
        if (0.0f != vAxis[0] || 0.0f != vAxis[1] || 0.0f != vAxis[2]) {
            LLMath_Normalize3(vAxis, vAxis);
        }
        Vec3_Scale(fAngle, vAxis, vAxis);
        Quat_BuildFromVector(vAxis, qTurn);
        vCur[3] = 0.0f;
        Quat_RotateVector(qTurn, vCur, vDir);
        if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
            LLMath_Normalize3(vDir, vDir);
        }
        Vec3_Scale(fDist, vDir, vDir);
        Vec3_Add(pCam, vDir, pSub);
        pSub[1] = fYShare * (vGoal[1] - fOldY) + fOldY;
    }
}

// The look-at point following the ball in flight, one step per ball update this frame: the aim
// moves from the script's vLastBallPos towards the ball (DynamicCam_GetSmoothBallLocation) at its
// CameraScript_GetBallHeightWithMaxHeight height, raised by the shot's fLookUpOffset and moved
// fLookSideOffset sideways; during a fairway fix (bFairwayFix) a steep look down (more than 1 in 5)
// is limited, as in CamScript_GetLookAtPoint. pOut eases towards the aim by a share that grows with
// the distance (the tuning's fBallLagMaxShare, reached at fBallLagFullDist), starts at 1 and
// settles over the tuning's fScriptEaseInTime of fScriptTime, and grows in over fCutEaseInTime of
// fCutEaseTime; its height eases in over fCutHeightEaseTime of it (power fCutHeightEasePower) and slows
// near the ground once the ball has passed the top of its arc (fBallLagLowShare). Then the aim lags
// by the tuning's fBallLagAngle (CameraScript_KeepPointInView). pVec is not read.
static void CameraScript_LagBallFlight(int nPlayer, f32* pOut, f32* pCam, CameraChainLink* pShot,
                                       CameraScriptSettings_t* pScript, f32* pVec, f32 fTime) {
    f32 vMove[4];
    f32 vAim[4];
    f32 vBall[4];
    f32 vLast[4];
    f32 vDir[4];
    f32 vStep[4];
    int nUpdates;
    int i;
    f32 fBase;
    f32 fDrop;
    f32 fLen;
    f32 fLimit;
    f32 fShare;
    f32 fRate;

    vec4flt_Copy3(pOut, vLast); // vLast is not read
    nUpdates = GameEffects_BallUpdatesThisFrame(nPlayer);
    if (nUpdates == 0) return;
    DynamicCam_GetSmoothBallLocation(pScript, pShot, nPlayer, vBall, 0);
    for (i = 0; i < nUpdates; i++) {
        Vec3_Sub(vBall, pScript->vLastBallPos, vStep);
        Vec3_Scale((f32)(i + 1) / (f32)nUpdates, vStep, vStep);
        Vec3_Add(pScript->vLastBallPos, vStep, vAim);
        vAim[1] = CameraScript_GetBallHeightWithMaxHeight(nPlayer, pScript, vAim, pCam, pShot);
        CameraScript_OffsetLookVector(vAim, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        if (pScript->bFairwayFix) {
            Vec3_Sub(vAim, pCam, vDir);
            fBase = pCam[1];
            if (pScript->pShot != NULL) {
                fDrop = vDir[1] + pScript->pShot->fMinHeight;
                fBase = pCam[1] - pScript->pShot->fMinHeight;
            }
            vDir[1] = 0.0f;
            fLen = Math_Sqrt(LLMath_LengthSquared3(vDir));
            if (0.0f != fLen && fDrop / fLen < -0.2f) {
                fLimit = fBase - 0.2f * fLen;
                if (fLen > gpCamTuning->fSteepAimMinDist) {
                    vAim[1] = fLimit;
                } else {
                    vAim[1] = vAim[1] + fLen * (fLimit - vAim[1]) / gpCamTuning->fSteepAimMinDist;
                }
            }
        }
        Vec3_Sub(vAim, pOut, vMove);
        fRate = Math_Sqrt(LLMath_LengthSquared3(vMove));
        fRate = gpCamTuning->fBallLagMaxShare * (fRate / gpCamTuning->fBallLagFullDist);
        fShare = fRate < 0.0f ? 0.0f : (fRate > 1.0f ? 1.0f : fRate);
        if (pScript->fScriptTime < gpCamTuning->fScriptEaseInTime) {
            fRate = (f32)Math_Sqrt(pScript->fScriptTime / gpCamTuning->fScriptEaseInTime);
            fRate = 1.0f - fRate * (1.0f - fShare);
        } else {
            fRate = fShare < 0.0f ? 0.0f
                                  : (fShare > gpCamTuning->fBallLagMaxShare ? gpCamTuning->fBallLagMaxShare
                                                                            : fShare);
        }
        if (pScript->fCutEaseTime < gpCamTuning->fCutEaseInTime) {
            fRate *= pScript->fCutEaseTime / gpCamTuning->fCutEaseInTime;
        }
        if (pScript->fCutEaseTime < gpCamTuning->fCutHeightEaseTime) {
            f32 fScale = powf(pScript->fCutEaseTime / gpCamTuning->fCutHeightEaseTime,
                              gpCamTuning->fCutHeightEasePower);

            fScale *= fTime / (1.0f / FRAME_RATE);
            vMove[1] = fScale * vMove[1];
        }
        if (gPlayers[nPlayer].ball.bHitTopArc) {
            if (gPlayers[nPlayer].ball.fHeight <= 0.15f) {
                vMove[1] *= gpCamTuning->fBallLagLowShare;
            } else if (!(gPlayers[nPlayer].ball.fHeight > 10.0f)) {
                vMove[1] *= (1.0f - gpCamTuning->fBallLagLowShare)
                        * ((gPlayers[nPlayer].ball.fHeight - 0.15f) / 10.0f)
                            + gpCamTuning->fBallLagLowShare;
            }
        }
        Vec3_Scale(fRate, vMove, vMove);
        Vec3_Add(vMove, pOut, pOut);
        vec4flt_Copy3(pOut, vLast);
    }
    if (pScript->bFairwayFix) {
        CameraScript_KeepPointInView(nPlayer, pCam, pOut, vAim, pScript, gpCamTuning->fBallLagAngle);
    } else {
        CameraScript_KeepPointInView(nPlayer, pCam, pOut, gPlayers[nPlayer].ball.vPos, pScript,
                                     gpCamTuning->fBallLagAngle);
    }
}

// Eases the look-at point pOut towards pTarget (moved by the shot's fLookUpOffset up and
// fLookSideOffset sideways, the other way round for CameraScript_FlipCameraForLefty), level and in
// height separately, by the tuning's fLookLevelShare and fLookHeightShare a frame; slower within
// fLookNearScale times the camera distance. Right after a cut to the next shot it jumps there.
// Without a next shot (or with blend 5) the aim lags by fLag (CameraScript_KeepPointInView). Only
// on frames with ball updates or with GolfCamera_IsScriptMatrixModeOn.
static void CameraScript_LagTargetPoint(int nPlayer, f32* pOut, f32* pCam, f32* pTarget,
                                        CameraChainLink* pShot, CameraScriptSettings_t* pScript, f32 fTime,
                                        f32 fLag) {
    f32 vMove[4];
    f32 vAim[4];
    f32 vSpan[4];
    f32 fFrames;
    f32 fDist;
    f32 fRange;
    f32 fDy;
    f32 fRate;
    f32 fNear;

    if (GameEffects_BallUpdatesThisFrame(nPlayer) != 0 || GolfCamera_IsScriptMatrixModeOn()) {
        vec4flt_Copy3(pTarget, vAim);
        if (CameraScript_FlipCameraForLefty(nPlayer, pShot)) {
            CameraScript_OffsetLookVector(vAim, pCam, pShot->fLookUpOffset, -pShot->fLookSideOffset);
        } else {
            CameraScript_OffsetLookVector(vAim, pCam, pShot->fLookUpOffset, pShot->fLookSideOffset);
        }
        Vec3_Sub(vAim, pOut, vMove);
        vMove[1] = 0.0f;
        fDist = Math_Sqrt(LLMath_LengthSquared3(vMove));
        fFrames = fTime / (1.0f / FRAME_RATE);
        fRate = gpCamTuning->fLookLevelShare * fFrames;
        Vec3_Sub(vAim, pCam, vSpan);
        fRange = Math_Sqrt(LLMath_LengthSquared3(vSpan));
        fRange *= pShot->fFovStart / DEG(60.0f);
        fNear = gpCamTuning->fLookNearScale * fRange;
        if (fDist < fNear) {
            fRate *= fRange / fNear;    // always 1 / fLookNearScale
        }
        if (pScript->pNextShot != NULL && pScript->nInterpType != CAMINTERP_CUT && pShot == pScript->pNextShot
            && 0.0f == pScript->fCamTime) {
            fRate = 1.0f;
        }
        Vec3_Scale(fRate, vMove, vMove);
        Vec3_Add(vMove, pOut, pOut);
        Vec3_Sub(vAim, pOut, vMove);
        fDy = vAim[1] - pOut[1];
        fRate = gpCamTuning->fLookHeightShare * fFrames;
        if (fabsf(fDy) < fNear) {
            fRate *= fabsf(fDy) / fNear;
        }
        if (pScript->pNextShot != NULL && pScript->nInterpType != CAMINTERP_CUT && pShot == pScript->pNextShot
            && 0.0f == pScript->fCamTime) {
            fRate = 1.0f;
        }
        fDy *= fRate;
        pOut[1] += fDy;
        if (pScript->pNextShot == NULL || pScript->nInterpType == CAMINTERP_CUT) {
            CameraScript_KeepPointInView(nPlayer, pCam, pOut, vAim, pScript, fLag);
        }
    }
}

// Raises pPos by fUp and moves it fSide sideways, square to the line from pTarget to it.
static void CameraScript_OffsetLookVector(f32* pPos, f32* pTarget, f32 fUp, f32 fSide) {
    f32 vDir[4];

    pPos[1] += fUp;
    Vec3_Sub(pPos, pTarget, vDir);
    if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
        LLMath_Normalize3(vDir, vDir);
    }
    pPos[0] += fSide * -vDir[2];
    pPos[2] += fSide * vDir[0];
}

// Records the camera as it is now into pShot ("ON THE FLY CAM"): placed at pCam, looking at pSub
// (nLookAtKind CAMPOINT_SHOT_POINT, nStateType CAMSTATE_BALL_FLIGHT), with the lens's field of view
// (less GameEffects_FieldOfViewChange, except with bView1: the player's second view,
// viewControllerID[1]), the script's roll fRoll, and the current shot's kind nStateType, nTimeMode,
// depth of field fDepthOfField and blur fBlur and fScreenShake (none without a current shot). The
// script is left with no next shot.
void CameraScript_RecordCurrentCam(CameraChainLink* pShot, f32* pCam, f32* pSub, int nPlayer,
                                   CameraScriptSettings_t* pScript, u8 bView1) {
    char szName[] = "ON THE FLY CAM";

    strcpy(pShot->szName, szName);
    pShot->bDynamic = 0;
    vec4flt_Copy3(pCam, pShot->vPos);
    pShot->pNext = NULL;
    pScript->pNextShot = NULL;
    pScript->fInterpTime = 0.0f;
    pShot->fLength = 2.0f;
    pScript->nInterpType = 0;
    pShot->nStateType = CAMSTATE_BALL_FLIGHT;
    pShot->nLookAtKind = CAMPOINT_SHOT_POINT;
    vec4flt_Copy3(pSub, pShot->vLook);
    pShot->fLookSideOffset = 0.0f;
    pShot->fLookUpOffset = 0.0f;
    pShot->bShowGolfer = 1;
    if (bView1) {
        pShot->fFovStart
                = CA_fGetCameraFieldOfView(
                        RC_spGetRenderCtxCamera(
                                ViewController_GetIndexedViewController(
                                        gPlayers[nPlayer].viewControllerID[1])->pRenderContext));
    } else {
        pShot->fFovStart
                = CA_fGetCameraFieldOfView(
                        RC_spGetRenderCtxCamera(
                                ViewController_GetIndexedViewController(
                                        gPlayers[nPlayer].viewControllerID[0])->pRenderContext));
        pShot->fFovStart -= GameEffects_FieldOfViewChange();
    }
    pShot->fFovEnd = pShot->fFovStart;
    pShot->fRoll = pScript->fRoll;
    if (pScript->pShot != NULL) {
        pShot->nStateType = pScript->pShot->nStateType;
        pShot->fBlur = pScript->pShot->fBlur;
        pShot->fScreenShake = pScript->pShot->fScreenShake;
        pShot->fDepthOfField = pScript->pShot->fDepthOfField;
        pShot->nTimeMode = pScript->pShot->nTimeMode;
        pShot->fMinHeight = pScript->pShot->fMinHeight;
        pShot->fMinHeight = pScript->pShot->fMaxHeight;
    } else {
        pShot->fBlur = 0.0f;
        pShot->fScreenShake = 0.0f;
        pShot->fDepthOfField = 0.0f;
        pShot->nTimeMode = SHOTTIME_NORMAL;
        pShot->fMinHeight = 0.0f;
        pShot->fMinHeight = 1000.0f;
    }
    pShot->fShakeAmount = 0.0f;
    pShot->fShakeSpeed = 0.0f;
}

// Where the ball-flight camera expects the ball to land, into the script's vLandingEstimate: the
// ball as it lay before the shot while it has not been hit (single view), the target without a
// club (25); in flight, where the line of its velocity (lifted while rising, bent down by its
// height) meets the ground, pulled back to the club's reach; at rest, 5 x
// Physics_GetLiePowerPercentage along its velocity, on the ground.
void CameraScript_UpdateLandingEstimate(CameraScriptSettings_t* pScript, int nPlayer) {
    f32 vHit[4];
    f32 vNormal[4];
    f32 vVel[4];
    f32 vStep[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 vPos[4];
    f32 vLand[4];
    f32 vUp[4];
    f32 vTarget[4];
    const TGD_MaterialInfo* pSurface;
    TGD_ObjectInstanceInfo* pObj;
    Ball* pBall;
    TGD_TerrainInfo* pCourse;
    f32 fRise;
    f32 fDist;
    f32 fReach;
    f32 fHeight;

    vec4flt_Copy3(gPlayers[nPlayer].bouncePos, vTarget);
    if (gSession.nSplitScreen == 0
        && (gPlayers[nPlayer].estimatedBall.nState == 0 || gPlayers[nPlayer].estimatedBall.nState == 1
            || gPlayers[nPlayer].estimatedBall.nState == 5)) {
        vec4flt_Copy3(gPlayers[nPlayer].estimatedBall.vPos, pScript->vLandingEstimate);
        return;
    }
    if (gPlayers[nPlayer].club == 25) {
        vec4flt_Copy3(vTarget, pScript->vLandingEstimate);
        return;
    }
    if (gSession.nSplitScreen != 0) {
        pBall = &gPlayers[nPlayer].ball;
    } else if (GameEffects_SimulateBall(nPlayer)) {
        pBall = &gPlayers[nPlayer].estimatedBall;
    } else {
        pBall = &gPlayers[nPlayer].ball;
    }
    vec4flt_Copy3(pBall->vPos, vPos);
    if (pBall->nState == 2) {
        vec4flt_Copy3(pBall->vVel, vVel);
        if (0.0f != vVel[0] || 0.0f != vVel[1] || 0.0f != vVel[2]) {
            if (vVel[1] >= 0.0f) {
                fRise = pBall->vVel[1] / 0.10717f;
                LLMath_Normalize3(vVel, vStep);
                Vec3_Scale(fRise, vStep, vUp);
                Vec3_Add(vPos, vUp, vPos);
                vVel[1] = 0.0f;
            }
            vVel[1] -= powf(pBall->fHeight, 0.7f) / 1.4f;
            LLMath_Normalize3(vVel, vVel);
            Vec3_Scale(200.0f, vVel, vVel);
            Vec3_Add(vPos, vVel, vStep);
            pCourse = Ter_GetTGD();
            if (Ter_CheckForGroundCollision(pCourse, vPos, vStep, vHit, vNormal, &pSurface, &pObj)) {
                Vec3_Sub(vHit, pBall->vStart, vLand);
                fDist = Math_Sqrt(LLMath_LengthSquared3(vLand));
                fReach = EXPERT_PlrClubDistance(nPlayer, gPlayers[nPlayer].type,
                                                gPlayers[nPlayer].club);
                fReach *= Physics_GetLiePowerPercentage(&gPlayers[nPlayer].ball);
                fReach *= SW_vGetShotPower(nPlayer);
                if (fReach < fDist - 50.0f) {
                    LLMath_Normalize3(vLand, vLand);
                    Vec3_Scale(fReach, vLand, vLand);
                    Vec3_Add(pBall->vStart, vLand, vLand);
                    fHeight = CamScript_GuessBestPlayableHeight(vLand, NULL);
                    if (!(fHeight < -60000.0f)) {
                        vLand[1] = fHeight;
                        vec4flt_Copy3(vLand, pScript->vLandingEstimate);
                        return;
                    }
                    vec4flt_Copy3(vHit, pScript->vLandingEstimate);
                    return;
                }
                vec4flt_Copy3(vHit, pScript->vLandingEstimate);
            }
        }
    } else {
        vec4flt_Copy3(pBall->vVel, vStep);
        Vec3_Scale(5.0f * Physics_GetLiePowerPercentage(&gPlayers[nPlayer].ball), vStep, vStep);
        Vec3_Add(vPos, vStep, vStep);
        fHeight = CamScript_GuessBestPlayableHeight(vStep, NULL);
        if (!(fHeight < -60000.0f)) {
            vStep[1] = fHeight;
            vec4flt_Copy3(vStep, pScript->vLandingEstimate);
        }
    }
}

// Moves the script on to pShot (its next shot): the next shot's camera and look-at positions become
// the current ones, pShot's follow-on (pNext) the next shot, with its length and interp type (pShot's
// own when pShot is a fly-by shot, nStateType 0, whose time carries over); shots with a
// CAMPOINT_FAIRWAY_CAM point (nFromPoint, nToPoint) start or end at the ball. Unless the move is a
// blend (bBlendPending), the landing estimate is refreshed and the script runs one frame at once.
// Interp types 6, 8, 9 and 10
// are dropped outside golfer states 10 and 11. In single-view play a change of the shot's nTimeMode sets
// half time, double time and the camera matrix mode as CameraScript_InterpToNewScript does.
static void CameraScript_GoToNewScript(CameraScriptSettings_t* pScript, CameraChainLink* pShot, int nPlayer,
                                       f32* pCam, f32* pSub, CameraChainLink* pSaved) {
    s32 nOldA0 = pScript->pShot->nTimeMode;

    if (pScript->pShot->nStateType == CAMSTATE_FLYBY) {
        pScript->fCamTime -= pScript->fInterpTime;
    } else {
        pScript->fCutEaseTime = gpCamTuning->fCutHeightEaseTime;
        pScript->fCamTime = 0.0f;
    }
    if (pScript->pNextShot->nLookAtKind == CAMPOINT_BALL) {
        if (pScript->nInterpType != CAMINTERP_CUT) {
            pScript->bUnreadBallCut = 0;
        } else {
            pScript->bUnreadBallCut = 1;
        }
    } else {
        pScript->bUnreadBallCut = 0;
    }
    if (pScript->nInterpType != CAMINTERP_CUT && (pScript->nInterpType != 4 || pShot->nInterpType == 4)) {
        pScript->bBlendPending = 1;
    } else {
        pScript->fLagAngle = PI;
    }
    pScript->pShot = pShot;
    pScript->pNextShot = pScript->pShot->pNext;
    if (pScript->pNextShot != NULL) {
        if (pScript->pShot->nStateType == CAMSTATE_FLYBY) {
            pScript->fInterpTime = pScript->pShot->fInterpTime;
            pScript->nInterpType = pScript->pShot->nInterpType;
        } else {
            pScript->fInterpTime = pScript->pNextShot->fInterpTime;
            pScript->nInterpType = pScript->pNextShot->nInterpType;
        }
    } else {
        pScript->nInterpType = CAMINTERP_CUT;
    }
    vec4flt_Copy3(pScript->vNextCamPos, pScript->vCamPos);
    vec4flt_Copy3(&pScript->aLookAt[4], pScript->aLookAt);
    if (pScript->pShot->nFromPoint == CAMPOINT_FAIRWAY_CAM && pScript->bBlendPending == 0) {
        vec4flt_Copy3(gPlayers[nPlayer].ball.vPos, pScript->vCamPos);
    }
    if (pScript->pNextShot != NULL && pScript->pShot->nToPoint == CAMPOINT_FAIRWAY_CAM) {
        vec4flt_Copy3(gPlayers[nPlayer].ball.vPos, pScript->vNextCamPos);
    }
    if (pScript->bBlendPending == 0) {
        CameraScript_UpdateLandingEstimate(pScript, nPlayer);
        CamScript_RunScript(nPlayer, pCam, pSub, pScript, pSaved, 0, 0.0f);
        pScript->fCamTime += 0.001f;
        pScript->fCutEaseTime += 0.001f;
        pScript->fScriptTime = 0.0f;
    }
    pScript->bSmoothBlend = 1;
    if ((pScript->nInterpType == 6 || pScript->nInterpType == 8 || pScript->nInterpType == 9
         || pScript->nInterpType == 10)
        && (s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_SWING
        && (s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_REPLAY_SWING) {
        pScript->nInterpType = CAMINTERP_CUT;
        pScript->pNextShot = NULL;
    }
    if (gSession.nSplitScreen == 0 && pScript->pShot != NULL && nOldA0 != pScript->pShot->nTimeMode) {
        if (pScript->pShot->nTimeMode == SHOTTIME_HALF) {
            GameEffects_SetDoubleTime(0, nPlayer);
            GameEffects_SetHalfTime(1, nPlayer);
        } else if (pScript->pShot->nTimeMode == SHOTTIME_DOUBLE) {
            GameEffects_SetDoubleTime(1, nPlayer);
            GameEffects_SetHalfTime(0, nPlayer);
        } else {
            GameEffects_SetDoubleTime(0, nPlayer);
            GameEffects_SetHalfTime(0, nPlayer);
        }
        if (pScript->pShot->nTimeMode == SHOTTIME_MATRIX) {
            GolfCamera_SetCameraMatrixMode(1);
        } else {
            GolfCamera_SetCameraMatrixMode(0);
        }
    }
    if (pScript->bBlendPending == 0) {
        pScript->fBallUpdates = GameEffects_BallUpdatesThisFrame(nPlayer);
    }
}

// Starts pShot on the script with interp type nInterpType over time fInterpTime at speed fMaxSpeed
// at most. Kind 4 (the swing camera's cut) takes it outright unless the
// current shot is a kind-3 shot that is not the default swing camera; a blend with a time makes
// pShot the next shot (when a blend is already running, the current camera is first recorded into
// pRecordShot and the blend starts from there), its length fInterpTime at least the move's distance over
// fMaxSpeed; otherwise pShot and its follow-on start at once. The camera event nTimeTrigger and its
// time fTimeTriggerTime go to nTriggerKind and fTriggerTime; in single-view play the shot's nTimeMode
// sets half time (0), double time (2) or neither, and camera matrix mode for 3.
void CameraScript_InterpToNewScript(CameraScriptSettings_t* pScript, CameraChainLink* pShot, int nPlayer,
                                    f32* pCam, f32* pSub, int nInterpType, f32 fInterpTime, f32 fMaxSpeed,
                                    int nTimeTrigger, f32 fTimeTriggerTime) {
    f32 vDiff[4];
    f32 vPos[4];
    f32 fDist;

    if (pShot == NULL) return;
    if (nInterpType == 4) {
        if (pScript->pShot == NULL) {
            nInterpType = CAMINTERP_CUT;
            pScript->fCutEaseTime = gpCamTuning->fCutHeightEaseTime;
        } else if (pScript->pShot->nStateType == CAMSTATE_SWING) {
            if (pScript->pShot->pPrev == NULL) {
                nInterpType = CAMINTERP_CUT;
                pScript->fCutEaseTime = gpCamTuning->fCutHeightEaseTime;
            } else if (CameraScript_IsDefaultSwingCam(pScript->pShot, nPlayer, pCam)) {
                pScript->fCutEaseTime = 0.0f;
            } else {
                nInterpType = CAMINTERP_CUT;
                pScript->fCutEaseTime = gpCamTuning->fCutHeightEaseTime;
            }
        }
    } else {
        pScript->fCutEaseTime = gpCamTuning->fCutHeightEaseTime;
    }
    if (pShot->nLookAtKind == CAMPOINT_BALL) {
        if (nInterpType != CAMINTERP_CUT || pShot->nFromPoint == CAMPOINT_BALL || pShot->nToPoint
            == CAMPOINT_BALL) {
            pScript->bUnreadBallCut = 0;
        } else {
            pScript->bUnreadBallCut = 1;
        }
    } else {
        pScript->bUnreadBallCut = 0;
    }
    if (nInterpType == 4) {
        pScript->pShot = pShot;
        pScript->fLagAngle = PI;
        pScript->pNextShot = pShot->pNext;
        if (pShot->pNext != NULL) {
            fInterpTime = pShot->pNext->fInterpTime;
        }
        // both branches are the same
        if (pScript->nInterpType == 4) {
            pScript->fCamTime = 0.01f;
            pScript->nInterpType = nInterpType;
            pScript->fInterpTime = fInterpTime;
        } else {
            pScript->fCamTime = 0.01f;
            pScript->nInterpType = nInterpType;
            pScript->fInterpTime = fInterpTime;
        }
    } else if (fInterpTime > 0.0f && pScript->pShot != NULL) {
        if (pScript->pNextShot != NULL && pScript->pShot != pScript->pRecordShot
            && pScript->pNextShot != pScript->pRecordShot && pShot != pScript->pRecordShot) {
            CameraScript_RecordCurrentCam(pScript->pRecordShot, pCam, pSub, nPlayer, pScript, 0);
            pScript->pShot = pScript->pRecordShot;
        }
        pScript->pNextShot = pShot;
        pScript->fCamTime = 0.0f;
        pScript->nInterpType = nInterpType;
        pScript->fInterpTime = fInterpTime;
        pScript->bBlendPending = 1;
        if (pShot->nTrackMode == CAMTRACK_BALL_LAG) {
            if (pScript->pShot->nTrackMode == CAMTRACK_BALL_LAG) {
                vec4flt_Copy3(pScript->vCamPos, pScript->vNextCamPos);
            } else {
                vec4flt_Copy3(pCam, pScript->vNextCamPos);
            }
        } else if (pShot->nFromPoint == CAMPOINT_FAIRWAY_CAM) {
            vec4flt_Copy3(gPlayers[nPlayer].ball.vPos, pScript->vNextCamPos);
        } else {
            vec4flt_Copy3(pCam, pScript->vNextCamPos);
        }
        if (nInterpType != CAMINTERP_CUT) {
            LLMath_CopyVec(pScript->vNextCamPos, vPos);
            DynamicCam_ProcessScript(pScript->pNextShot, nPlayer, pScript, vPos, pSub, pCam, 0.0f);
            Vec3_Sub(vPos, pCam, vDiff);
            fDist = Math_Sqrt(LLMath_LengthSquared3(vDiff));
            if (fDist / fInterpTime > fMaxSpeed) {
                pScript->fInterpTime = fDist / fMaxSpeed;
            }
        }
    } else {
        pScript->fLagAngle = PI;
        pScript->pShot = pShot;
        pScript->pNextShot = pShot->pNext;
        pScript->fScriptTime = 0.0f;
        if (pShot->pNext != NULL) {
            nInterpType = pShot->pNext->nInterpType;
            fInterpTime = pShot->pNext->fInterpTime;
        }
        if (pShot->nFromPoint == CAMPOINT_FAIRWAY_CAM) {
            vec4flt_Copy3(gPlayers[nPlayer].ball.vPos, pScript->vCamPos);
        }
        if (pScript->pNextShot != NULL && pScript->pShot->nToPoint == CAMPOINT_FAIRWAY_CAM) {
            vec4flt_Copy3(gPlayers[nPlayer].ball.vPos, pScript->vNextCamPos);
        }
        pScript->fCamTime = 0.0f;
        pScript->nInterpType = nInterpType;
        pScript->fInterpTime = fInterpTime;
        pScript->bBlendPending = 0;
        pScript->fBallUpdates = GameEffects_BallUpdatesThisFrame(nPlayer);
    }
    pScript->bSmoothBlend = 1;
    pScript->nTriggerKind = nTimeTrigger;
    pScript->fTriggerTime = fTimeTriggerTime;
    if (gSession.nSplitScreen == 0 && pScript->pShot != NULL) {
        if (pScript->pShot->nTimeMode == SHOTTIME_HALF) {
            GameEffects_SetDoubleTime(0, nPlayer);
            GameEffects_SetHalfTime(1, nPlayer);
        } else if (pScript->pShot->nTimeMode == SHOTTIME_DOUBLE) {
            GameEffects_SetDoubleTime(1, nPlayer);
            GameEffects_SetHalfTime(0, nPlayer);
        } else {
            GameEffects_SetDoubleTime(0, nPlayer);
            GameEffects_SetHalfTime(0, nPlayer);
        }
        if (pScript->pShot->nTimeMode == SHOTTIME_MATRIX) {
            GolfCamera_SetCameraMatrixMode(1);
        } else {
            GolfCamera_SetCameraMatrixMode(0);
        }
    }
    pScript->fBlendShare = 0.0f;
}

// The script is on its first frame (fCamTime 0, no blend running) for pShot: not for the current
// shot while a next shot waits that is not its follow-on, nor for that next shot when it shares
// the current shot's nTrackMode.
u8 CameraScript_SnapToScript(CameraScriptSettings_t* pScript, CameraChainLink* pShot) {
    if (0.0f != pScript->fCamTime) return 0;
    if (pScript->bBlendPending) return 0;
    if (pScript->pNextShot != NULL && pScript->pShot->pNext != pScript->pNextShot
        && pScript->pShot == pShot) {
        return 0;
    }
    if (pScript->pNextShot != NULL && pScript->pNextShot == pShot
        && pScript->pShot->pNext != pScript->pNextShot
        && pScript->pShot->nTrackMode == pScript->pNextShot->nTrackMode) {
        return 0;
    }
    return 1;
}

// pPos's height, brought down by the tuning's fAboveMaxHeightShare times how far it is above the
// shot's fMaxHeight over the script's ground height fGroundHeight (times the lens's fFovScale).
static f32 CameraScript_GetBallHeightWithMaxHeight(int nPlayer, CameraScriptSettings_t* pScript, f32* pPos,
                                                   f32* pCam, CameraChainLink* pShot) {
    f32 fY = pPos[1];
    f32 fAbove = pPos[1] - pScript->fGroundHeight;
    f32 fDrop;

    if (fAbove > pShot->fMaxHeight) {
        fDrop = gpCamTuning->fAboveMaxHeightShare * (fAbove - pShot->fMaxHeight);
        fDrop *= Camera_GetLensFovScale(Camera_GetCurrentLens());
        fY -= fDrop;
    }
    return fY;
}

// Lags the look-at point pOut behind pTarget as seen from pCam: when the angle between the two
// directions is more than the script's lag angle fLagAngle, pOut is turned towards pTarget (about their
// common perpendicular) until it is fLagAngle away; otherwise fLagAngle takes the angle once it passes fLag
// (scaled by the lens's fFovScale). nPlayer is not read.
static void CameraScript_KeepPointInView(int nPlayer, f32* pCam, f32* pOut, f32* pTarget,
                                         CameraScriptSettings_t* pScript, f32 fLag) {
    f32 vToTarget[4];
    f32 vTargetDir[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 vToOut[4];
    f32 vOutDir[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 vTurned[4];
    f32 vAxis[4];
    f32 mAlign[4][4];
    f32 mBack[4][4];
    f32 mTurn[4][4];
    f32 fDot;
    f32 fAngle;
    f32 fLen;
    f32 fInv;
    f32 fCos;
    f32 fSin;

    fLag *= Camera_GetLensFovScale(Camera_GetCurrentLens());
    Vec3_Sub(pTarget, pCam, vToTarget);
    Vec3_Sub(pOut, pCam, vToOut);
    if ((0.0f == vToTarget[0] && 0.0f == vToTarget[1] && 0.0f == vToTarget[2]) ||
        (0.0f == vToOut[0] && 0.0f == vToOut[1] && 0.0f == vToOut[2])) {
        return;
    }
    LLMath_Normalize3(vToTarget, vTargetDir);
    LLMath_Normalize3(vToOut, vOutDir);
    fDot = LLMath_DotProduct3(vTargetDir, vOutDir);
    if (fDot < -1.0f) {
        fDot = -1.0f;
    } else if (fDot > 1.0f) {
        fDot = 1.0f;
    }
    fAngle = acosf(fDot);
    if (fabsf(fAngle) > pScript->fLagAngle) {
        fAngle -= pScript->fLagAngle;
        vec4flt_CrossProduct(vOutDir, vTargetDir, vAxis);
        if (0.0f == vAxis[0] && 0.0f == vAxis[1] && 0.0f == vAxis[2]) return;
        LLMath_Normalize3(vAxis, vAxis);
        fLen = Math_Sqrt(vAxis[1] * vAxis[1] + vAxis[2] * vAxis[2]);
        if (0.0f == fLen) return;
        // mAlign turns the axis onto x; mTurn turns by fAngle about it there; mBack turns back
        fInv = 1.0f / fLen;
        mAlign[0][0] = fLen;
        mAlign[0][1] = 0.0f;
        mAlign[0][2] = vAxis[0];
        mAlign[0][3] = 0.0f;
        mAlign[1][0] = fInv * -(vAxis[0] * vAxis[1]);
        mAlign[1][1] = vAxis[2] * fInv;
        mAlign[1][2] = vAxis[1];
        mAlign[1][3] = 0.0f;
        mAlign[2][0] = fInv * -(vAxis[0] * vAxis[2]);
        mAlign[2][1] = -vAxis[1] * fInv;
        mAlign[2][2] = vAxis[2];
        mAlign[2][3] = 0.0f;
        mAlign[3][0] = 0.0f;
        mAlign[3][1] = 0.0f;
        mAlign[3][2] = 0.0f;
        mAlign[3][3] = 1.0f;
        fCos = cosf(fAngle);
        fSin = Math_Sqrt(1.0f - fCos * fCos);
        mTurn[0][0] = fCos;
        mTurn[0][1] = fSin;
        mTurn[0][2] = 0.0f;
        mTurn[0][3] = 0.0f;
        mTurn[1][0] = -fSin;
        mTurn[1][1] = fCos;
        mTurn[1][2] = 0.0f;
        mTurn[1][3] = 0.0f;
        mTurn[2][0] = 0.0f;
        mTurn[2][1] = 0.0f;
        mTurn[2][2] = 1.0f;
        mTurn[2][3] = 0.0f;
        mTurn[3][0] = 0.0f;
        mTurn[3][1] = 0.0f;
        mTurn[3][2] = 0.0f;
        mTurn[3][3] = 1.0f;
        LLMath_IdentifyMat(mBack);
        LLMath_Transpose33(mAlign, mBack);
        LLMath_mat44fltMultiply33(mAlign, vToOut, vTurned);
        LLMath_mat44fltMultiply33(mTurn, vTurned, vTurned);
        LLMath_mat44fltMultiply33(mBack, vTurned, vTurned);
        Vec3_Add(pCam, vTurned, pOut);
    } else if (fabsf(fAngle) > fLag) {
        pScript->fLagAngle = fAngle;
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
    Vec3_Sub(gPlayers[nPlayer].bouncePos, pBall, vAim);
    vAim[1] = 0.0f;
    if (0.0f != vAim[0] || 0.0f != vAim[1] || 0.0f != vAim[2]) {
        LLMath_Normalize3(vAim, vAim);
    }
    Vec3_Sub(pBall, pCam, vCam);
    vCam[1] = 0.0f;
    if (0.0f != vCam[0] || 0.0f != vCam[1] || 0.0f != vCam[2]) {
        LLMath_Normalize3(vCam, vCam);
    }
    if (LLMath_DotProduct3(vCam, vAim) > gpCamTuning->fDefaultSwingCamMinDot) return 1;
    return 0;
}

// The camera holds still this frame: the ball makes no update this frame (slow motion) and the
// current shot, or the next one being blended to (not interp type 5), looks at the ball (nLookAtKind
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
        Vec3_Sub(pCam, &pCourse->pin[nPin].x, vDiff);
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
            Vec3_Add(gPlayers[nPlayer].ball.vVel, gPlayers[nPlayer].ball.vPos, vNext);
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
    Vec3_Sub(gPlayers[nPlayer].ball.vPos, pSub, vCamDir);
    vCamDir[1] = 0.0f;
    if (0.0f != vCamDir[0] || 0.0f != vCamDir[1] || 0.0f != vCamDir[2]) {
        LLMath_Normalize3(vCamDir, vCamDir);
    }
    CamScript_GetNearestAIPoint(gPlayers[nPlayer].ball.vPos, vNearBall);
    CamScript_GetNearestAIPoint(gPlayers[nPlayer].targetPos, vNearTarget);
    pPin = &pCourse->pin[nPin].x;
    Vec3_Sub(pPin, gPlayers[nPlayer].Pos, vPastPin);
    vSpot[1] = 0.0f;    // the direction past the pin is not levelled
    if (0.0f != vPastPin[0] || 0.0f != vPastPin[1] || 0.0f != vPastPin[2]) {
        LLMath_Normalize3(vPastPin, vPastPin);
    }
    Vec3_Scale(3.0f, vPastPin, vPastPin);
    Vec3_Add(pPin, vPastPin, vPastPin);

    Vec3_Sub(gPlayers[nPlayer].ball.vPos, vNearBall, vDiff);
    vDiff[1] = 0.0f;
    fBall = Math_Sqrt(LLMath_LengthSquared3(vDiff));
    Vec3_Sub(gPlayers[nPlayer].ball.vPos, vNearTarget, vDiff);
    vDiff[1] = 0.0f;
    fTarget = Math_Sqrt(LLMath_LengthSquared3(vDiff));
    Vec3_Sub(gPlayers[nPlayer].ball.vPos, vPastPin, vDiff);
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
    Vec3_Sub(gPlayers[nPlayer].ball.vPos, vSpot, vDir);
    vDir[1] = 0.0f;
    if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
        LLMath_Normalize3(vDir, vDir);
    }
    if (LLMath_DotProduct3(vDir, vCamDir) < gpCamTuning->fFairwaySpotMaxDot) {
        bFound = 1;
    }
    if (!bFound) {
        vec4flt_Copy3(vSecond, vSpot);
        Vec3_Sub(gPlayers[nPlayer].ball.vPos, vSpot, vDir);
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
        Vec3_Sub(gPlayers[nPlayer].ball.vPos, vSpot, vDir);
        vDir[1] = 0.0f;
        if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
            LLMath_Normalize3(vDir, vDir);
        }
        if (LLMath_DotProduct3(vDir, vCamDir) < gpCamTuning->fFairwaySpotMaxDot) {
            bFound = 1;
        }
    }
    if (!bFound) {
        Vec3_Sub(pPin, &pCourse->tee[0].x, vHalf);
        Vec3_Scale(0.5f, vHalf, vHalf);
        Vec3_Add(&pCourse->tee[0].x, vHalf, vHalf);
        CamScript_GetNearestAIPoint(vHalf, vSpot);
    }
    Vec3_Sub(pPin, vSpot, vPastPin);
    vPastPin[1] = 0.0f;
    if ((f32)Math_Sqrt(LLMath_LengthSquared3(vPastPin)) < 2.0f) {
        Vec3_Sub(pPin, gPlayers[nPlayer].ball.vPos, vNearBall);
        vNearBall[1] = 0.0f;
        if (0.0f != vNearBall[0] || 0.0f != vNearBall[1] || 0.0f != vNearBall[2]) {
            LLMath_Normalize3(vNearBall, vNearBall);
        }
        Vec3_Scale(2.0f, vNearBall, vNearBall);
        Vec3_Add(pPin, vNearBall, vSpot);
    }
    fHeight = CamScript_GuessBestPlayableHeight(vSpot, NULL);
    if (pHeight != NULL) {
        *pHeight = fHeight;
    }
    if (!(fHeight < -60000.0f)) {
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
    Vec3_Sub(pCam, &pCourse->pin[nPin].x, vDiff);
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
    pScript->nTriggerKind = CAMEVENT_NONE;
    pScript->fGroundHeight = fHeight;
    if (pScript->fGroundHeight < -60000.0f || pScript->fGroundHeight < Ter_GetTGD()->fFloor) {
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
        Vec3_Sub(pCam, vSpot, vToSpot);
        vToSpot[1] = 0.0f;
        fDist = Math_Sqrt(LLMath_LengthSquared3(vToSpot));
        Vec3_Sub(pCam, gPlayers[nPlayer].ball.vPos, vFromBall);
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
        if (!(fHeight < -60000.0f) && pScript->pShot != NULL) {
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
            if (fGround < -60000.0f) {
                fGround = CamScript_GetSupportingHeight(aHeights, nHeights, vHit[1]);
            }
        } else {
            fGround = fBelow;
            if (fBelow < -60000.0f) {
                fGround = fAbove;
            }
        }
    } else {
        fGround = fBelow;
        if (fBelow < -60000.0f) {
            fGround = fAbove;
        }
    }
    if (!(fGround < -60000.0f) && pNew[1] - fGround < fClearance) {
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

    Vec3_Sub(pScript->vLandingEstimate, gPlayers[nPlayer].ball.vStart, vStart);
    Vec3_Sub(pScript->vLandingEstimate, gPlayers[nPlayer].ball.vPos, vBall);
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
    Vec3_Sub(pPin, gPlayers[nPlayer].ball.vStart, vStart);
    Vec3_Sub(pPin, gPlayers[nPlayer].ball.vPos, vBall);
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
// one of his points) must be passed over for the player (1); 0 for any other shot and without a club (25).
// Passed over for a CPU player, when the current shot does not follow the ball
// (CamScript_DoesScriptTrackBall), in double time, when the ball is coming down below 5, has
// bLanded set or has collided, or is within 40 of the pin (GameAnalysis_GetCurrentDistanceToPin).
// From the tee (lie 0) it is shown only for a full swing at 0.9 power or more with a club below 9
// aimed at the fairway on a par 4 or 5; from elsewhere only while GameBreaker is on or the aim is on
// SURFACE_GREEN, which is what the cup counts as.
u8 CamScript_SkipLookBackCam(CameraScriptSettings_t* pScript, CameraChainLink* pShot, int nPlayer) {
    if (!CamScript_DoesScriptTrackGolfer(pShot)) return 0;
    if (gPlayers[nPlayer].club == 25) return 0;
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
static asm void Vec3_Sub(register f32* pA, register f32* pB, register f32* pOut) {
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

// a + b into out (three floats)
static asm void Vec3_Add(register f32* pA, register f32* pB, register f32* pOut) {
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
