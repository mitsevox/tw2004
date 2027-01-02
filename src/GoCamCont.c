// GoCamCont.c: a view's camera controller (CameraController_t): it runs and switches the golf cameras of
// GoGolfCam.c, takes the camera events that ask for shots, and does the color fades, the camera shake, the
// on-screen tests and the golfer hidden from his own view.

#include "golfer.h"
#include "game.h"
#include "camera.h"
#include "unsorted/cull.h"
#include "core/gameaudio.h"

static u8   CameraController_PointIsOnScreen(int ePlayerID, f32* worldPoint, f32 errMargin);
static u8   CameraController_HideGolfer(int ePlayerID, int viewID);
static void CameraController_SetShakeAmount(CameraController_t* pCameraController, f32 length, f32 intensity);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void CameraController_ShakeCamera(CameraController_t* pCameraController);
static void CameraController_ComputeCurrentSideVector(CameraController_t* pCameraController);

static f32 CameraController_OrderConstants(f32 x) {     // fake match: never called, pools 1.0f before 0.0f
    return x + 1.0f;
}

// Sets up the state the golf cameras share, when the menus or a round start.
void CameraController_Init(void) {
    GolfCamera_Init();
}

// Frees that state, when the menus or a round end.
void CameraController_DeInit(void) {
    GolfCamera_DeInit();
}

// Sets up a view's camera controller: no camera yet (CAMMODE_STILL), no shots, no fade or shake, and
// nothing scaled. Shots the script records go to the view's own customShot.
void CameraController_InitOneCamera(CameraController_t* pCameraController) {
    int i;

    for (i = 0; i < 4; i++) {
        pCameraController->vOrigin[i] = 0.0f;
    }
    for (i = 0; i < 4; i++) {
        pCameraController->vLookPoint[i] = 0.0f;
    }
    pCameraController->vViewScale[0] = 1.0f;
    pCameraController->vViewScale[1] = 1.0f;
    pCameraController->vViewScale[2] = 1.0f;
    pCameraController->nCurCamera = CAMMODE_STILL;
    pCameraController->script.fCamTime = 0.0f;
    pCameraController->script.fScriptTime = 0.0f;
    pCameraController->script.fFadeTime = 0.0f;
    pCameraController->script.pShot = NULL;
    pCameraController->script.pNextShot = NULL;
    pCameraController->script.nFade = CAMFADE_NONE;
    pCameraController->script.bBlendPending = 0;
    pCameraController->script.bFairwayFix = 0;
    pCameraController->script.bNoGround = 0;
    pCameraController->script.pRecordShot = &pCameraController->customShot;
    pCameraController->script.fShakeTime = 0.0f;
    pCameraController->pSavedSequence = NULL;
    pCameraController->pSwingSequence = NULL;
    pCameraController->pSwingShot = NULL;
    pCameraController->pSequence = NULL;
    pCameraController->nSpecialSwingType = SPECIALSWING_NONE;
    pCameraController->bDelayCounterOn = 0;
    for (i = 0; i < 4; i++) {
        pCameraController->script.vCamPos[i] = 0.0f;
    }
    for (i = 0; i < 4; i++) {
        pCameraController->script.vNextCamPos[i] = 0.0f;
    }
    for (i = 0; i < 4; i++) {
        pCameraController->script.vLookAt[i] = 0.0f;
    }
    for (i = 0; i < 4; i++) {
        pCameraController->script.vNextLookAt[i] = 0.0f;
    }
    pCameraController->script.vLastBallPos[0] = 0.0f;
    pCameraController->script.vLastBallPos[1] = 0.0f;
    pCameraController->script.vLastBallPos[2] = 0.0f;
    pCameraController->script.vLastBallPos[3] = 1.0f;
}

// Forgets the view's camera sequences and the swing camera's shot, and clears bSkipFancyPreshotCams.
void CameraController_ResetCameraState(CameraController_t* pCameraController) {
    pCameraController->pSavedSequence = NULL;
    pCameraController->pSwingSequence = NULL;
    pCameraController->pSwingShot = NULL;
    pCameraController->pSequence = NULL;
    pCameraController->bSkipFancyPreshotCams = 0;
}

// Runs the view's camera for a frame: the current camera mode's own function, then what every mode
// shares. At each shake tag of the golfer's animation (not in the menus) the camera starts to shake,
// with a sound. A mode that leaves the side vector vSide at zero gets one worked out from where it
// looks.
void CameraController_Idle(CameraController_t* pCameraController, int ePlayerID) {
    int i;
    int oldFadeType;

    if (pCameraController->nCurCamera != CAMMODE_GREEN_ZOOM_TO_AIM) {
        pCameraController->vSide[0] = 0.0f;
        pCameraController->vSide[1] = 0.0f;
        pCameraController->vSide[2] = 0.0f;
        pCameraController->vSide[3] = 0.0f;
    }
    switch (pCameraController->nCurCamera) {
    case CAMMODE_FLY_BY:
        GolfCamera_ProcessFlyByCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_SHOT_SETUP:
        GolfCamera_ProcessShotSetupCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_PRE_SHOT:
        GolfCamera_ProcessPreShotCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_ZOOM_TO_AIM:
        GolfCamera_ProcessZoomToAimCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_GREEN_ZOOM_TO_AIM:
        GolfCamera_ProcessGreenZoomToAimCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_ELEVATOR:
        GolfCamera_ProcessElevatorCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_GREEN:
        GolfCamera_ProcessGreenCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_GREEN_ROLL:
        GolfCamera_ProcessGreenRollCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_REVERSE_PUTT:
        GolfCamera_ProcessReversePuttCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_KNEE:
        GolfCamera_ProcessKneeCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_PLACE_BALL:
        GolfCamera_ProcessPlaceBallCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_SPEED_GOLF_RUN:
        GolfCamera_ProcessSpeedGolfRunCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_SWING:
        GolfCamera_ProcessSwingCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_REPLAY_SWING:
        GolfCamera_ProcessReplaySwingCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_BALL_FLIGHT:
        GolfCamera_ProcessBallFlightCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_POST_SHOT:
        GolfCamera_ProcessPostShotCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_IN_HOLE:
        GolfCamera_ProcessInHoleCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_SCORE_CARD:
        GolfCamera_ProcessScoreCardCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_TUTORIAL_WAIT:
        GolfCamera_ProcessTutorialWaitCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_FRONT_END:
        GolfCamera_ProcessFECamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_GOLFER_BONE:
        GolfCamera_ProcessGolferBoneCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_STEEP_SLOPE:
        GolfCamera_ProcessSteepSlopeCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_3SCREEN:
        GolfCamera_Process3ScreenCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_HEART_BEAT:
        GolfCamera_ProcessHeartBeatCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_SHUTTER:
        GolfCamera_ProcessShutterCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_STILL:
        oldFadeType = pCameraController->script.nFade;
        if (gSession.nPaused == 0) {
            CamScript_Fade(&pCameraController->script, FRAME_TIME);
            // a view that has faded out stays covered
            if (oldFadeType == CAMFADE_OUT_DONE && pCameraController->script.nFade == CAMFADE_NONE) {
                pCameraController->script.nFade = CAMFADE_OUT_DONE;
            }
            pCameraController->script.fFadeTime += FRAME_TIME;
        }
        break;
    }
    if (gPlayers[ePlayerID].pCharacterAnim != NULL && gSession.nGameType != GAMESTATE_FE_RUN) {
        for (i = 0; i <= SKATAG_SHAKE_LAST - SKATAG_SHAKE_FIRST; i++) {
            if (Character_IsTagValid(gPlayers[ePlayerID].pCharacterAnim, i + SKATAG_SHAKE_FIRST)
                && Character_CheckTag(gPlayers[ePlayerID].pCharacterAnim, i + SKATAG_SHAKE_FIRST)) {
                Character_ResetTag(gPlayers[ePlayerID].pCharacterAnim, i + SKATAG_SHAKE_FIRST);
                CameraController_SetShakeAmount(pCameraController, gpCamTuning->fSwingShakeTime,
                                                gpCamTuning->fSwingShakeAmount);
                Gaud_CameraShake(ePlayerID, 0);
            }
        }
    }
    if (pCameraController->script.fShakeTime > 0.0f && gSession.fFrameTime > 0.0f) {
        CameraController_ShakeCamera(pCameraController);
        pCameraController->script.fShakeTime -= gSession.fFrameTime;
    }
    if ((f32)Math_Sqrt(Vec4_LengthSqClamped(pCameraController->vSide)) == 0.0f) {
        CameraController_ComputeCurrentSideVector(pCameraController);
        if ((f32)Math_Sqrt(Vec4_LengthSqClamped(pCameraController->vSide)) == 0.0f) {
            pCameraController->vSide[0] = 1.0f;
            pCameraController->vSide[1] = 0.0f;
            pCameraController->vSide[2] = 0.0f;
        }
    }
    if (pCameraController->bDelayCounterOn) {
        pCameraController->fDelayCounter += gSession.fFrameTime;
    }
}

// Switches the view to another camera mode (CameraMode_t) for the player. The mode's init runs with
// viewControllerID as the current view, and the player's depth-of-field blur is turned off.
void CameraController_SetCameraMode(CameraController_t* pCameraController, int eCameraMode, int ePlayerID,
                                    int viewControllerID) {
    int oldId;

    CameraController_GetCameraOrigin(pCameraController);
    CameraController_GetCameraLookPoint(pCameraController);
    if (pCameraController->nCurCamera == eCameraMode) {
        return;
    }
    oldId = ViewController_GetCurrentViewControllerID();
    ViewController_SetCurrentViewController(viewControllerID);
    switch (eCameraMode) {
    case CAMMODE_FLY_BY:
        GolfCamera_InitFlyByCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_SHOT_SETUP:
        GolfCamera_InitShotSetupCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_PRE_SHOT:
        GolfCamera_InitPreShotCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_ZOOM_TO_AIM:
        GolfCamera_InitZoomToAimCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_GREEN_ZOOM_TO_AIM:
        GolfCamera_InitGreenZoomToAimCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_ELEVATOR:
        GolfCamera_InitElevatorCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_PLACE_BALL:
        GolfCamera_InitPlaceBallCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_SPEED_GOLF_RUN:
        GolfCamera_InitSpeedGolfRunCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_GREEN:
        GolfCamera_InitGreenCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_GREEN_ROLL:
        GolfCamera_InitGreenRollCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_REVERSE_PUTT:
        GolfCamera_InitReversePuttCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_KNEE:
        GolfCamera_InitKneeCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_SWING:
        GolfCamera_InitSwingCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_REPLAY_SWING:
        GolfCamera_InitReplaySwingCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_BALL_FLIGHT:
        GolfCamera_InitBallFlightCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_POST_SHOT:
        GolfCamera_InitPostShotCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_IN_HOLE:
        GolfCamera_InitInHoleCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_SCORE_CARD:
        GolfCamera_InitScoreCardCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_TUTORIAL_WAIT:
        GolfCamera_InitTutorialWaitCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_FRONT_END:
        GolfCamera_InitFECamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_GOLFER_BONE:
        GolfCamera_InitGolferBoneCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_STEEP_SLOPE:
        GolfCamera_InitSteepSlopeCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_3SCREEN:
        GolfCamera_Init3ScreenCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_HEART_BEAT:
        GolfCamera_InitHeartBeatCamera(pCameraController, ePlayerID);
        break;
    case CAMMODE_SHUTTER:
        GolfCamera_InitShutterCamera(pCameraController, ePlayerID);
        break;
    }
    pCameraController->nCurCamera = eCameraMode;
    DF_TurnOff(ePlayerID);
    ViewController_SetCurrentViewController(oldId);
}

// Starts a shot for the script state nStateType (CameraShotState_e), with its follow-on as the next
// shot, and runs the script's first frame at once. With no such shot the script is left without one.
void CameraController_StartScriptOfKind(CameraController_t* pCameraController, int ePlayerID,
                                        int nStateType) {
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    f32* pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    CameraChainLink* pShot = DynamicCam_ChooseScript(ePlayerID, nStateType, NULL);

    if (pShot != NULL) {
        pCameraController->script.pNextShot = pShot->pNext;
        if (pShot->pNext != NULL) {
            pCameraController->script.nInterpType = pShot->pNext->nInterpType;
            pCameraController->script.fInterpTime = pShot->pNext->fInterpTime;
        }
    }
    pCameraController->script.fCamTime = 0.0f;
    pCameraController->script.pShot = pShot;
    CamScript_RunScript(ePlayerID, pCameraOrigin, pCameraLookPoint, &pCameraController->script,
                        &pCameraController->customShot, 0, 0.0f);
}

// Whether the player's target is on his screen, at least a tenth of the screen in from the edges.
u8 CameraController_TargetIsOnScreen(int ePlayerID) {
    return CameraController_PointIsOnScreen(ePlayerID, gPlayers[ePlayerID].targetPos, 0.1f);
}

// fake match: never called, pools RC_vComputeRenderCtxWorldToPrimitiveCoordinate's constants here
static f32 CameraController_OrderScreenConstants(f32 x) {
    if (x < -0.0001f || x > 0.0001f) {
        return 1.0f / x;
    }
    if (x < 0.0f) {
        return -10000.0f;
    }
    return 10000.0f;
}

// Whether a point is on the player's screen, at least errMargin of the screen in from every edge.
static u8 CameraController_PointIsOnScreen(int ePlayerID, f32* worldPoint, f32 errMargin) {
    f32 textX;
    f32 textY;
    f32 textZ;

    if (RC_vComputeRenderCtxWorldToPrimitiveCoordinate(
            ViewController_GetRenderContext(gPlayers[ePlayerID].viewControllerID[0]), worldPoint, &textX,
            &textY, &textZ)) {
        if (textX < 1.0f - errMargin && textX > errMargin && textY < 1.0f - errMargin && textY > errMargin) {
            return 1;
        }
    }
    return 0;
}

// Whether the player's ball is on his screen, at least a tenth of the screen in from the edges.
u8 CameraController_BallIsOnScreen(int ePlayerID) {
    return CameraController_PointIsOnScreen(ePlayerID, gPlayers[ePlayerID].ball.location, 0.1f);
}

// The player whose golfer the current view does not draw (CameraController_HideGolfer), or -2.
int CameraController_GetClippedGolfer(void) {
    int currentView = ViewController_GetCurrentViewControllerID();
    int i = 0;

    while (i < gNumPlayersSetUp) {
        if (CameraController_HideGolfer(i, currentView)) {
            return i;
        }
        i++;
    }
    return -2;
}

// The player whose golfer's shadow the current view does not draw, or -2: the same player as
// CameraController_GetClippedGolfer's.
int CameraController_GetClippedShadow(void) {
    int currentView = ViewController_GetCurrentViewControllerID();
    int i = 0;

    while (i < gNumPlayersSetUp) {
        if (CameraController_HideGolfer(i, currentView)) {
            return i;
        }
        i++;
    }
    return -2;
}

// Whether the view does not draw the player's golfer. Only the player's own view hides him: when its shot
// does not show him and nor does the next one it blends to, once the post-shot or in-hole camera has made
// its last cut, and in the green camera while it has no shot.
static u8 CameraController_HideGolfer(int ePlayerID, int viewID) {
    CameraController_t* camCont;

    if (gPlayers[ePlayerID].viewControllerID[0] == viewID
        && ViewController_GetActivePlayerNumber(viewID) == ePlayerID) {
        camCont = ViewController_GetCameraControl(gPlayers[ePlayerID].viewControllerID[0]);
        if (camCont->script.pShot != NULL) {
            if ((camCont->nCurCamera == CAMMODE_POST_SHOT || camCont->nCurCamera == CAMMODE_IN_HOLE)
                && GolfCamera_IsGolferDoneAnimating(camCont)) {
                return 1;
            }
            if (camCont->script.pShot->bShowGolfer == 0) {
                if (camCont->script.pNextShot == NULL || camCont->script.pNextShot->bShowGolfer == 0
                    || camCont->script.nInterpType == CAMINTERP_CUT) {
                    return 1;
                }
            }
        } else if (camCont->nCurCamera == CAMMODE_GREEN) {
            return 1;
        }
    }
    return 0;
}

// Posts CAMEVENT_BALL_LOW while the player's ball is coming down, near the ground and has not hit
// anything yet.
void CameraController_CheckForEvents(CameraController_t* pCameraController, int ePlayerID) {
    if (gPlayers[ePlayerID].ball.linearVelocity[1] < 0.0f
        && gPlayers[ePlayerID].ball.altitude < gpCamTuning->fBallLowEventHeight
        && gPlayers[ePlayerID].ball.collideCount < 1) {
        CameraController_PostEvent(pCameraController, CAMEVENT_BALL_LOW, ePlayerID);
    }
}

// The view's camera is inside the bounds of an object of the course (GoTerrain.c). If the ball is in
// flight, and the camera has been on its shot for half a second and is moving and looking towards the
// object's center, the camera is put back over the fairway.
void CameraController_CameraCollision(int viewID, f32* centerPos) {
    CameraController_t* pCameraController = ViewController_GetCameraControl(viewID);
    int plr = ViewController_GetActivePlayerNumber(viewID);
    f32 objectPos[4];
    f32 camToObj[4];
    f32 camToLook[4];
    f32 xzCamVel[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32* pCameraOrigin;
    f32* pCameraLookPoint;
    f32 fVelocity;
    f32 dotP;
    f32 lookDotP;

    if (pCameraController == NULL) {
        return;
    }
    if (!gpGame->bAllowCameraCollision) {
        return;
    }
    pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    if ((s8)GOLFERSTATE_GetCurrentState(plr) != GS_SIMULATE) {
        return;
    }
    if (pCameraController->script.pShot != NULL && pCameraController->script.pShot->nStateType
        == CAMSTATE_SWING) {
        return;
    }
    if (pCameraController->script.pNextShot != NULL) {
        return;
    }
    if (pCameraController->script.fCamTime < 0.5f) {
        return;
    }
    objectPos[0] = centerPos[0];
    objectPos[1] = 0.0f;
    objectPos[2] = centerPos[2];
    xzCamVel[0] = pCameraController->script.vCamMove[0];
    xzCamVel[1] = 0.0f;
    xzCamVel[2] = pCameraController->script.vCamMove[2];
    fVelocity = Math_Sqrt(LLMath_LengthSquared3(xzCamVel));
    LLMath_Subtract3(objectPos, pCameraOrigin, camToObj);
    camToObj[1] = 0.0f;
    if (camToObj[0] != 0.0f || camToObj[1] != 0.0f || camToObj[2] != 0.0f) {
        LLMath_Normalize3(camToObj, camToObj);
    }
    if (xzCamVel[0] != 0.0f || xzCamVel[1] != 0.0f || xzCamVel[2] != 0.0f) {
        LLMath_Normalize3(xzCamVel, xzCamVel);
    }
    dotP = LLMath_DotProduct3(xzCamVel, camToObj);
    LLMath_Subtract3(pCameraLookPoint, pCameraOrigin, camToLook);
    camToLook[1] = 0.0f;
    if (camToLook[0] != 0.0f || camToLook[1] != 0.0f || camToLook[2] != 0.0f) {
        LLMath_Normalize3(camToLook, camToLook);
    }
    lookDotP = LLMath_DotProduct3(camToLook, camToObj);
    if (fVelocity <= 0.0f) {
        return;
    }
    if (fVelocity > gpCamTuning->fCollideMaxMove) {
        return;
    }
    if (dotP < gpCamTuning->fCollideMinMoveCos || lookDotP < gpCamTuning->fCollideMinLookCos) {
        return;
    }
    CamScript_PutBackOnFairway(&pCameraController->script, pCameraOrigin, pCameraLookPoint, plr,
                               &pCameraController->customShot, pCameraOrigin);
}

// Fades the view in: a color over it whose alpha falls from color[3] to 0 in time seconds.
void CameraController_FadeIn(CameraController_t* pCameraController, f32 time, f32* color) {
    pCameraController->script.nFade = CAMFADE_IN;
    LLMath_CopyVec(color, pCameraController->script.vFadeColor);
    pCameraController->script.fFadeTime = 0.0f;
    pCameraController->script.fFadeLength = time;
}

// Fades the view out: a color over it whose alpha rises from 0 to color[3] in time seconds.
void CameraController_FadeOut(CameraController_t* pCameraController, f32 time, f32* color) {
    pCameraController->script.nFade = CAMFADE_OUT;
    LLMath_CopyVec(color, pCameraController->script.vFadeColor);
    pCameraController->script.fFadeTime = 0.0f;
    pCameraController->script.fFadeLength = time;
}

// Whether the view's fade has just ended or is held.
u8 CameraController_IsFadeDone(CameraController_t* pCameraController) {
    if (pCameraController->script.nFade == CAMFADE_IN_DONE
        || pCameraController->script.nFade == CAMFADE_OUT_DONE
        || pCameraController->script.nFade == CAMFADE_HOLD) {
        return 1;
    }
    return 0;
}

// Whether the view has just faded out.
u8 CameraController_IsFadeOutDone(CameraController_t* pCameraController) {
    return pCameraController->script.nFade == CAMFADE_OUT_DONE;
}

// Whether the view is fading, or has just faded out.
u8 CameraController_IsFadeOn(CameraController_t* pCameraController) {
    if (pCameraController->script.nFade == CAMFADE_IN || pCameraController->script.nFade == CAMFADE_OUT
        || pCameraController->script.nFade == CAMFADE_OUT_DONE) {
        return 1;
    }
    return 0;
}

// Covers the view with a color until another fade starts.
void CameraController_HoldFadeColor(CameraController_t* pCameraController, f32* color) {
    pCameraController->script.nFade = CAMFADE_HOLD;
    LLMath_CopyVec(color, pCameraController->script.vFadeColor);
}

// Asks the view's camera for the shot that goes with an event (CameraEvent_e). On a putt only the start
// of the flight, the cup (made or predicted), the post-shot camera and the timed pre-shot event count.
// The first bounce and the falling ball (CAMEVENT_BALL_LOW) do not replace a collision, nor a collision
// them. The code for CAMEVENT_GAMEBREAKER_HIT is never reached: nothing posts that event.
void CameraController_PostEvent(CameraController_t* pCameraController, int event, int ePlayerID) {
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);
    f32* pCameraLookPoint = CameraController_GetCameraLookPoint(pCameraController);
    f32 vNormal[4];
    f32 vGray[4] = {0.1f, 0.1f, 0.1f, 0.5f};
    const TGD_MaterialInfo* pSurface;
    CameraChainLink* pShot;
    int nOldEvent;

    if (gPlayers[ePlayerID].club == CLUB_PUTTER_e && event != CAMEVENT_FLIGHT_START
        && event != CAMEVENT_IN_HOLE && event != CAMEVENT_POST_SHOT && event != CAMEVENT_PREDICTED_IN_HOLE
        && event != CAMEVENT_PRESHOT_TIMED) {
        return;
    }
    if (event == CAMEVENT_GAMEBREAKER_HIT
        && pCameraController->script.nRequestedEvent != CAMEVENT_GAMEBREAKER_HIT) {
        pShot = DynamicCam_ChooseScript(ePlayerID, CAMSTATE_GAMEBREAKER_HIT, NULL);
        if (pShot != NULL) {
            CameraScript_RecordCurrentCam(&pCameraController->customShot, pCameraOrigin, pCameraLookPoint,
                                          ePlayerID, &pCameraController->script, 0);
            pCameraController->customShot.pNext = pShot;
            CameraScript_InterpToNewScript(&pCameraController->script, &pCameraController->customShot,
                                           ePlayerID, pCameraOrigin, pCameraLookPoint,
                                           CAMINTERP_CUT, 0.0f, 100.0f, CAMEVENT_NONE, 0.0f);
            pCameraController->script.nInterpType = CAMINTERP_CUT;
            pCameraController->script.fInterpTime = 0.3f;
            CameraController_FadeOut(pCameraController, 0.3f, vGray);
        }
    }
    if (event == CAMEVENT_COLLISION) {
        if (!(Ter_GetSupportingWorldData(Ter_GetTGD(), gPlayers[ePlayerID].ball.location, &pSurface, vNormal)
              < TER_MIN_GROUND_HEIGHT)
            && pSurface != NULL
            && (pSurface->lieID == SURFCLASS_WATER_e || pSurface->lieID == SURFCLASS_WATER_OOB_e)) {
            event = CAMEVENT_WATER;
        }
    }
    nOldEvent = pCameraController->script.nRequestedEvent;
    if (nOldEvent == CAMEVENT_GAMEBREAKER_HIT && event != CAMEVENT_IN_HOLE && event != CAMEVENT_POST_SHOT
        && event != CAMEVENT_OUT_OF_BOUNDS && event != CAMEVENT_WATER) {
        return;
    }
    if (event == CAMEVENT_OUT_OF_BOUNDS) {
        return;
    }
    if (event == CAMEVENT_FIRST_BOUNCE || event == CAMEVENT_BALL_LOW) {
        if (nOldEvent != CAMEVENT_COLLISION) {
            pCameraController->script.nRequestedEvent = event;
        }
    } else if (event == CAMEVENT_COLLISION) {
        if (nOldEvent != CAMEVENT_FIRST_BOUNCE && nOldEvent != CAMEVENT_BALL_LOW) {
            pCameraController->script.nRequestedEvent = event;
        }
    } else {
        pCameraController->script.nRequestedEvent = event;
    }
}

// Turns a side vector a fifth of the way towards the one wanted, so that the view rolls smoothly.
// While the game is paused it does not turn.
void CameraController_LagSideVector(f32* current, f32* desired, f32* result) {
    f32 rotationQuat[4];
    f32 rotationAxis[4];
    f32 currentNorm[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 desiredNorm[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    f32 angleDiff;

    if (gSession.nPaused != 0) {
        vec4flt_Copy3(current, result);
        return;
    }
    if (current[0] != 0.0f || current[1] != 0.0f || current[2] != 0.0f) {
        LLMath_Normalize3(current, currentNorm);
    } else {
        currentNorm[0] = 0.0f;
        currentNorm[1] = 0.0f;
        currentNorm[2] = 0.0f;
    }
    if (desired[0] != 0.0f || desired[1] != 0.0f || desired[2] != 0.0f) {
        LLMath_Normalize3(desired, desiredNorm);
    } else {
        desiredNorm[0] = 0.0f;
        desiredNorm[1] = 0.0f;
        desiredNorm[2] = 0.0f;
    }
    angleDiff = acosf(LLMath_DotProduct3(currentNorm, desiredNorm) < -1.0f  ? -1.0f
                      : LLMath_DotProduct3(currentNorm, desiredNorm) > 1.0f ? 1.0f
                      : LLMath_DotProduct3(currentNorm, desiredNorm));
    angleDiff *= 0.2f;
    LLMath_CrossProduct3W0(currentNorm, desiredNorm, rotationAxis);
    if (rotationAxis[0] != 0.0f || rotationAxis[1] != 0.0f || rotationAxis[2] != 0.0f) {
        LLMath_Normalize3(rotationAxis, rotationAxis);
    }
    LLMath_Scale3(angleDiff, rotationAxis, rotationAxis);
    Quat_BuildFromVector(rotationAxis, rotationQuat);
    currentNorm[3] = 0.0f;
    Quat_RotateVector(rotationQuat, currentNorm, result);
}

// Works out the view's side vector from where it looks: level, then turned about the look direction by
// the script's roll (none without a shot).
static void CameraController_ComputeCurrentSideVector(CameraController_t* pCameraController) {
    f32 targetToPos[4];
    f32 upVector[4] = {0.0f, 1.0f, 0.0f, 0.0f};
    f32 crossP[4];
    f32 rotationQuat[4];

    LLMath_Subtract3(pCameraController->vLookPoint, pCameraController->vOrigin, targetToPos);
    targetToPos[1] = 0.0f;
    if (targetToPos[0] == 0.0f && targetToPos[2] == 0.0f) {
        targetToPos[0] = 0.01f;
    }
    if (targetToPos[0] != 0.0f || targetToPos[1] != 0.0f || targetToPos[2] != 0.0f) {
        LLMath_Normalize3(targetToPos, targetToPos);
    }
    LLMath_CrossProduct3W0(upVector, targetToPos, crossP);
    if (pCameraController->script.pShot == NULL) {
        pCameraController->script.fRoll = 0.0f;
    }
    LLMath_Scale3(pCameraController->script.fRoll, targetToPos, targetToPos);
    Quat_BuildFromVector(targetToPos, rotationQuat);
    crossP[3] = 0.0f;
    Quat_RotateVector(rotationQuat, crossP, pCameraController->vSide);
}

// Moves the camera a random amount along each axis, up to half the shake's strength each way.
static void CameraController_ShakeCamera(CameraController_t* pCameraController) {
    pCameraController->vOrigin[0] += pCameraController->script.fShakeAmount
            * (Misc_RandFuncf(RANDOM_GAME) - 0.5f);
    pCameraController->vOrigin[1] += pCameraController->script.fShakeAmount
            * (Misc_RandFuncf(RANDOM_GAME) - 0.5f);
    pCameraController->vOrigin[2] += pCameraController->script.fShakeAmount
            * (Misc_RandFuncf(RANDOM_GAME) - 0.5f);
}

// Starts a camera shake of length seconds.
static void CameraController_SetShakeAmount(CameraController_t* pCameraController, f32 length,
                                            f32 intensity) {
    pCameraController->script.fShakeTime = length;
    pCameraController->script.fShakeAmount = intensity;
}

// Whether the last frame's picture is kept under the new one: while the comic camera is on, its other
// panels must stay on the screen.
s32 CameraController_bDontClearFrameBuffer(void) {
    return GolfCamera_bIs3ScreenCamOn();
}

// Cuts to the view's current shot again, so that the lag of its look-at point starts over: the player has
// pressed the button that plans the shot again, before swinging (STATEFUNC_SwingUpdate).
void CameraController_ResetAimMarkerInSwingCamera(CameraController_t* pCameraController, int ePlayerID) {
    f32* pCameraOrigin = CameraController_GetCameraOrigin(pCameraController);

    CameraScript_InterpToNewScript(&pCameraController->script, pCameraController->script.pShot, ePlayerID,
                                   pCameraOrigin,
                                   CameraController_GetCameraLookPoint(
                                           pCameraController), CAMINTERP_CUT, 0.0f, 100.0f,
                                   CAMEVENT_NONE, 0.0f);
}

// Where a point in the world is on the screen: x and y from 0 to 1 across it, z its depth (each may be
// NULL). Returns 0 when the point is behind the camera.
u8 RC_vComputeRenderCtxWorldToPrimitiveCoordinate(RC_SRenderCtx* spRenderCtx_p, f32* worldVec, f32* x,
                                                  f32* y, f32* z) {
    f32 pointInScreenSpace[4];
    u8 onscreen = 1;

    worldVec[3] = 1.0f;
    LLMath_mat44fltMultiply(spRenderCtx_p->mWorldToScreen, (Vec4*)worldVec, (Vec4*)pointInScreenSpace);
    if (pointInScreenSpace[3] >= 0.0f) {
        onscreen = 0;
    }
    if (pointInScreenSpace[3] < -0.0001f || pointInScreenSpace[3] > 0.0001f) {
        LLMath_Scale(1.0f / pointInScreenSpace[3], pointInScreenSpace, pointInScreenSpace);
    } else if (pointInScreenSpace[3] < 0.0f) {
        LLMath_Scale(-10000.0f, pointInScreenSpace, pointInScreenSpace);
    } else {
        LLMath_Scale(10000.0f, pointInScreenSpace, pointInScreenSpace);
    }
    if (x != NULL) {
        *x = 0.5f * (1.0f + pointInScreenSpace[0]);
    }
    if (y != NULL) {
        *y = 0.5f * (1.0f + pointInScreenSpace[1]);
    }
    if (z != NULL) {
        *z = pointInScreenSpace[2];
    }
    return onscreen;
}

// src1 - src2 into dest, three floats.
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
