// stateFunc.c: the golfer states: the STATEFUNC_ callbacks run as a player's golfer enters, stays in
// and leaves each state of a turn.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "breakline.h"
#include "dynobj.h"
#include "greengrid.h"
#include "core/gameaudio.h"
#include "game/earnings.h"
#include "psmgr.h"
#include "sitdev.h"

#define CPU_TOLERANCE (0.05f * 0.05f)       // 0.05 yd squared: land within 1.8 in of the target

u8 gbShowYardageFirstFrame;
u8 gbInTheHoleFirstFrame;
u8 gbZoomCamMoving;             // the UI has not been told yet that the zoom camera has arrived
u8 gbReplayFromShowYardage;     // GS_SHOW_YARDAGE ends for a replay: the ball stays where it is

static void STATEFUNC_PreShotInit(int PlayerID);
static void STATEFUNC_PreShotUpdate(int PlayerID);
static void STATEFUNC_PreShotExit(int PlayerID);
static void STATEFUNC_ShotSetupInit(int PlayerID);
static void STATEFUNC_ShotSetupUpdate(int PlayerID);
static void STATEFUNC_ShotSetupExit(int PlayerID);
static void STATEFUNC_ZoomInit(int PlayerID);
static void STATEFUNC_ZoomUpdate(int PlayerID);
static void STATEFUNC_ZoomExit(int PlayerID);
static void STATEFUNC_ElevatorInit(int PlayerID);
static void STATEFUNC_ElevatorUpdate(int PlayerID);
static void STATEFUNC_ElevatorExit(int PlayerID);
static void STATEFUNC_GreenInit(int PlayerID);
static void STATEFUNC_GreenUpdate(int PlayerID);
static void STATEFUNC_GreenExit(int PlayerID);
static void STATEFUNC_GreenWatchRollInit(int PlayerID);
static void STATEFUNC_GreenWatchRollUpdate(int PlayerID);
static void STATEFUNC_GreenWatchRollExit(int PlayerID);
static void STATEFUNC_GreenReversePuttInit(int PlayerID);
static void STATEFUNC_GreenReversePuttUpdate(int PlayerID);
static void STATEFUNC_GreenReversePuttExit(int PlayerID);
static void STATEFUNC_KneeCamInit(int PlayerID);
static void STATEFUNC_KneeCamUpdate(int PlayerID);
static void STATEFUNC_KneeCamExit(int PlayerID);
static void STATEFUNC_GreenMorphInit(int PlayerID);
static void STATEFUNC_GreenMorphUpdate(int PlayerID);
static void STATEFUNC_GreenMorphExit(int PlayerID);
static void STATEFUNC_SwingInit(int PlayerID);
static void STATEFUNC_SwingUpdate(int PlayerID);
static void STATEFUNC_SwingExit(int PlayerID);
static void STATEFUNC_ReplaySwingInit(int PlayerID);
static void STATEFUNC_ReplaySwingUpdate(int PlayerID);
static void STATEFUNC_ReplaySwingExit(int PlayerID);
static void STATEFUNC_InTheHoleInit(int PlayerID);
static void STATEFUNC_InTheHoleUpdate(int PlayerID);
static void STATEFUNC_ShowYardageInit(int PlayerID);
static void STATEFUNC_ShowYardageUpdate(int PlayerID);
static void STATEFUNC_ShowYardageExit(int PlayerID);
static void STATEFUNC_FadeToTapInInit(int PlayerID);
static void STATEFUNC_FadeToTapInUpdate(int PlayerID);
static void STATEFUNC_FadeToTapInExit(int PlayerID);
static void STATEFUNC_TapInInit(int PlayerID);
static void STATEFUNC_TapInUpdate(int PlayerID);
static void STATEFUNC_TapInExit(int PlayerID);
static void STATEFUNC_FadeToRemoveBallInit(int PlayerID);
static void STATEFUNC_FadeToRemoveBallUpdate(int PlayerID);
static void STATEFUNC_FadeToRemoveBallExit(int PlayerID);
static void STATEFUNC_RemoveBallInit(int PlayerID);
static void STATEFUNC_RemoveBallUpdate(int PlayerID);
static void STATEFUNC_RemoveBallExit(int PlayerID);
static void STATEFUNC_WaitInit(int PlayerID);
static void STATEFUNC_WaitUpdate(int PlayerID);
static void STATEFUNC_InitialFlyByInit(int PlayerID);
static void STATEFUNC_InitialFlyByUpdate(int PlayerID);
static void STATEFUNC_InitialFlyByExit(int PlayerID);
static void STATEFUNC_MidHoleFlyByInit(int PlayerID);
static void STATEFUNC_MidHoleFlyByUpdate(int PlayerID);
static void STATEFUNC_MidHoleFlyByExit(int PlayerID);
static void STATEFUNC_PlaceBallInit(int PlayerID);
static void STATEFUNC_PlaceBallUpdate(int PlayerID);
static void STATEFUNC_PlaceBallExit(int PlayerID);
static void STATEFUNC_ConcededInit(int PlayerID);
static void STATEFUNC_ConcededUpdate(int PlayerID);
static void STATEFUNC_ConcededExit(int PlayerID);

MainStateFunctionList_t gMainStateTable[MAINSTATE_NUM] = {
    {NULL, NULL, NULL},
    {NULL, GOLFERSTATE_Update, NULL}
};

GolferStateFunctionList_t sGolferStateEngineTable[GS_NUM] = {
    {NULL, NULL, NULL},
    {STATEFUNC_PreShotInit, STATEFUNC_PreShotUpdate, STATEFUNC_PreShotExit},
    {STATEFUNC_ShotSetupInit, STATEFUNC_ShotSetupUpdate, STATEFUNC_ShotSetupExit},
    {STATEFUNC_ZoomInit, STATEFUNC_ZoomUpdate, STATEFUNC_ZoomExit},
    {STATEFUNC_ElevatorInit, STATEFUNC_ElevatorUpdate, STATEFUNC_ElevatorExit},
    {STATEFUNC_GreenInit, STATEFUNC_GreenUpdate, STATEFUNC_GreenExit},
    {STATEFUNC_GreenWatchRollInit, STATEFUNC_GreenWatchRollUpdate, STATEFUNC_GreenWatchRollExit},
    {STATEFUNC_GreenReversePuttInit, STATEFUNC_GreenReversePuttUpdate, STATEFUNC_GreenReversePuttExit},
    {STATEFUNC_KneeCamInit, STATEFUNC_KneeCamUpdate, STATEFUNC_KneeCamExit},
    {STATEFUNC_GreenMorphInit, STATEFUNC_GreenMorphUpdate, STATEFUNC_GreenMorphExit},
    {STATEFUNC_SwingInit, STATEFUNC_SwingUpdate, STATEFUNC_SwingExit},
    {STATEFUNC_ReplaySwingInit, STATEFUNC_ReplaySwingUpdate, STATEFUNC_ReplaySwingExit},
    {STATEFUNC_SimulateInit, STATEFUNC_SimulateUpdate, STATEFUNC_SimulateExit},
    {STATEFUNC_InTheHoleInit, STATEFUNC_InTheHoleUpdate, NULL},
    {STATEFUNC_ShowYardageInit, STATEFUNC_ShowYardageUpdate, STATEFUNC_ShowYardageExit},
    {STATEFUNC_FadeToTapInInit, STATEFUNC_FadeToTapInUpdate, STATEFUNC_FadeToTapInExit},
    {STATEFUNC_TapInInit, STATEFUNC_TapInUpdate, STATEFUNC_TapInExit},
    {STATEFUNC_FadeToRemoveBallInit, STATEFUNC_FadeToRemoveBallUpdate, STATEFUNC_FadeToRemoveBallExit},
    {STATEFUNC_RemoveBallInit, STATEFUNC_RemoveBallUpdate, STATEFUNC_RemoveBallExit},
    {STATEFUNC_WaitInit, STATEFUNC_WaitUpdate, NULL},
    {STATEFUNC_InitialFlyByInit, STATEFUNC_InitialFlyByUpdate, STATEFUNC_InitialFlyByExit},
    {STATEFUNC_MidHoleFlyByInit, STATEFUNC_MidHoleFlyByUpdate, STATEFUNC_MidHoleFlyByExit},
    {STATEFUNC_PlaceBallInit, STATEFUNC_PlaceBallUpdate, STATEFUNC_PlaceBallExit},
    {STATEFUNC_ConcededInit, STATEFUNC_ConcededUpdate, STATEFUNC_ConcededExit},
    {NULL, NULL, NULL},
    {NULL, NULL, NULL},
    {NULL, NULL, NULL}
};

static void STATEFUNC_ShotStarted2_Empty(int PlayerID);
static void STATEFUNC_ShotStarted1_Empty(int PlayerID);
static void STATEFUNC_SwingStarted_Empty(int PlayerID);
static void STATEFUNC_BallHit_Empty(int PlayerID);
static u8   STATEFUNC_CanNotifyFlyBySkip(void);
static u8   STATEFUNC_CanSkipFlyBy(int PlayerID);
static u8   STATEFUNC_IsFlyBySkipRequested(void);
static void STATEFUNC_ClearTapInClip(TCharacter* pChar);
static void STATEFUNC_ClearReactionClip(TCharacter* pChar);
static void STATEFUNC_StopBallParticles(void);
static void CameraController_SetDelayCounter(CameraController_t* pCameraController, int bOn);
static void CameraController_vResetDelayCounter(CameraController_t* pCameraController);
static f32  CameraController_fGetDelayCounter(CameraController_t* pCameraController);
static u8   CameraController_bIsDelayCounterOn(CameraController_t* pCameraController);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);

static f32 STATEFUNC_OrderConstants(f32 x) {  // fake match: never called, puts 1.0f first among the constants
    return x + 1.0f;
}

// The player's turn starts: what the last shot left is cleared, the golfer goes to the ball and the shot is
// planned, when the mode has the game do that. If there is a pre-shot animation the golfer plays it, or drops
// a new ball after a penalty stroke, and it gets its own camera.
static void STATEFUNC_PreShotInit(int PlayerID) {
    PhysicsBall_t* pBall;
    int   iViewControllerId, i;

    CameraController_ResetCameraState(
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]));
    iViewControllerId = gPlayers[PlayerID].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(iViewControllerId), CAMMODE_STILL,
                                   PlayerID, iViewControllerId);
    gpGame->pfnPreShotInit(PlayerID);
    STATEFUNC_ShotStarted1_Empty(PlayerID);
    STATEFUNC_ShotStarted2_Empty(PlayerID);
    GM_MovePlayerToBall(PlayerID);
    if (gpGame->bAIPreshotSetup != 0) {
        gSession.bReplay = 0;
        AIBrain_InitialSetup(PlayerID, 1);
    }
    if (gPlayers[PlayerID].club == CLUB_PUTTER_e) {
        SkinPart_ChooseBodyPartVariantByName(gPlayers[PlayerID].pCharacterAnim, "Glove", "GloveOff");
    } else {
        SkinPart_ChooseBodyPartVariantByName(gPlayers[PlayerID].pCharacterAnim, "Glove", "GloveOn");
    }
    gPlayers[PlayerID].timer = 0.0f;
    for (i = 0; i < PLAYER_NUM_VIEWS; i++) {
        ViewController_SetActivePlayerNumber(gPlayers[PlayerID].viewControllerID[i], PlayerID);
    }
    EVENT_Trigger(PlayerID, kEventID_PlayerEmotionUpdated, 0, -1);
    Character_PrepareForRendering(PlayerID);
    Character_AlignShotWithTarget(PlayerID, 1, 1);
    if (gpGame->bCharacterPreshotReset != 0) {
        CharacterState_ResetSKAState(gPlayers[PlayerID].pCharacterAnim);
    }
    GameEffects_ResetGameEffectSettings();
    GM_ClearShotBonusStats(PlayerID);
    TARGET_ResetMomentums(PlayerID);
    CharacterState_ResetMorphState(gPlayers[PlayerID].pCharacterAnim, 1);
    Emotion_UpdatePlayerEmotion(PlayerID);
    if (gPlayers[PlayerID].pCharacterAnim->nMorphTargetState == CHARMORPH_NONE) {
        CharacterState_SetMorphState(gPlayers[PlayerID].pCharacterAnim, CHARMORPH_RANDOM_0);
    }
    DF_TurnOff(PlayerID);
    SW_vClearBoosts(PlayerID);
    BreakLine_Reset(gPlayers[PlayerID].viewControllerID[0]);
    GR_ResetGreenGrid(gPlayers[PlayerID].viewControllerID[0]);
    if (gPlayers[PlayerID].ball.lie == LIE_TEE_e) {
        DynObj_TeeAdd(gPlayers[PlayerID].ball.location, PlayerID, 1);
    }
    ViewController_GetIndexedViewController(gPlayers[PlayerID].viewControllerID[0])->bFlagOut = 1;
    if (gPlayers[PlayerID].ball.lie != LIE_FRINGE_e && gPlayers[PlayerID].ball.lie != LIE_GREEN_e &&
        gPlayers[PlayerID].ball.lie != LIE_INCUP_e) {
        ViewController_GetIndexedViewController(gPlayers[PlayerID].viewControllerID[0])->bFlagOut = 0;
    }
    pBall = &gPlayers[PlayerID].ball;
    Physics_InitShotData(pBall);
    Mem_cpy(&gPlayers[PlayerID].estimatedBall, pBall, sizeof(PhysicsBall_t));
    gPlayers[PlayerID].distanceToPin = GameAnalysis_GetInitialDistanceToPin(PlayerID);
    EVENT_Trigger(PlayerID, kEventID_BeginTurn, 0, -1);
    if (gSession.nGameType != GAMESTATE_IG_SHUTDOWN && PLR_IsAIPlayer(PlayerID)) {
        GUI_ToggleUI(PlayerID, 1);
    }
    if (GM_DoPreshotAnimation(PlayerID) != 0) {
        SKATime_UnPause(&gPlayers[PlayerID].pCharacterAnim->anim);
        if (gPlayers[PlayerID].lastShotOB != 0 && gPlayers[PlayerID].ball.lie != LIE_TEE_e
            && !Lessons_IsRunning()) {
            CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_DROP_BALL);
        } else {
            CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_PRESHOT);
        }
        CharacterState_UpdateSKAState(gPlayers[PlayerID].pCharacterAnim);
        iViewControllerId = gPlayers[PlayerID].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(iViewControllerId), CAMMODE_PRE_SHOT,
                                       PlayerID, iViewControllerId);
    }
}

// Every frame of the pre-shot. Without a pre-shot camera it is over at once. Otherwise the golfer's animation
// moves the ball: one to drop or put on the tee stays in the hand until the animation lets go of it, and a
// dropped one falls until it touches something. The golfer may also let grass fall, to see the wind.
//
// It ends with a short fade to a darker screen, as the animation or its camera runs out or when a button is
// pressed (not in the lessons), or without the fade after 10 seconds on one camera shot. A CPU rehearses its
// shot meanwhile.
static void STATEFUNC_PreShotUpdate(int PlayerID) {
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    u8 ballInHand = 0;
    CameraController_t* pCameraController;
    DynObj_sTeeMgr* pTeeMgr;
    int physicsTimes, i;
    f32 vHandPos[4];

    pCameraController = ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    pTeeMgr = &gpDynObjState->aTeeMgr[PlayerID];
    if (pCameraController->nCurCamera != CAMMODE_PRE_SHOT
        && pCameraController->nCurCamera != CAMMODE_SHOT_SETUP && gpGame->pfnOKToShoot(PlayerID)) {
        GOLFERSTATE_Switch(GS_SHOT_SETUP, PlayerID);
        return;
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) == CHARANIM_DROP_BALL) {
        if (Character_IsTagValid(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_RELEASED)) {
            if (Character_CheckTag(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_RELEASED)) {
                Character_ResetTag(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_RELEASED);
                if (!Physics_SetBallPosition(&gPlayers[PlayerID].ball, gPlayers[PlayerID].ball.location)) {
                    Physics_DropBall(&gPlayers[PlayerID].ball, gPlayers[PlayerID].ball.location);
                }
            } else {
                Character_GetBallOnFingerPosition(gPlayers[PlayerID].pCharacterAnim,
                                                  gPlayers[PlayerID].ball.location);
                ballInHand = 1;
            }
        }
    } else if (Character_IsTagValid(gPlayers[PlayerID].pCharacterAnim, SKATAG_GRASS_START)) {
        if (Character_CheckTag(gPlayers[PlayerID].pCharacterAnim, SKATAG_GRASS_START)) {
            Character_GetBallOnFingerPosition(gPlayers[PlayerID].pCharacterAnim, vHandPos);
            Character_ResetTag(gPlayers[PlayerID].pCharacterAnim, SKATAG_GRASS_START);
            PsBallFx_StartGrassSprinkle(vHandPos, PlayerID);
        }
    } else if (Character_IsTagValid(gPlayers[PlayerID].pCharacterAnim, SKATAG_GRASS_STOP)) {
        if (Character_CheckTag(gPlayers[PlayerID].pCharacterAnim, SKATAG_GRASS_STOP)) {
            Character_ResetTag(gPlayers[PlayerID].pCharacterAnim, SKATAG_GRASS_STOP);
            PsBallFx_StopGrassSprinkle(PlayerID);
        } else {
            Character_GetBallOnFingerPosition(gPlayers[PlayerID].pCharacterAnim, vHandPos);
            PsBallFx_MoveGrassSprinkle(vHandPos, PlayerID);
        }
    }
    if (gPlayers[PlayerID].ball.lie == LIE_TEE_e
        && Character_IsTagValid(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_RELEASED)) {
        if (Character_CheckTag(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_RELEASED)) {
            Character_ResetTag(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_RELEASED);
            gPlayers[PlayerID].ball.location[1] += 2.0f;
            Physics_InitBall(&gPlayers[PlayerID].ball, gPlayers[PlayerID].ball.location, PlayerID);
            DynObj_TeeAdd(gPlayers[PlayerID].ball.location, PlayerID, 0);
        } else {
            Character_GetBallOnFingerPosition(gPlayers[PlayerID].pCharacterAnim,
                                              gPlayers[PlayerID].ball.location);
            Character_GetTeeInHandPositionAndRot(gPlayers[PlayerID].pCharacterAnim, pTeeMgr->vPos,
                                                 pTeeMgr->vAngles);
            ballInHand = 1;
        }
    } else if (gPlayers[PlayerID].ball.lie == LIE_TEE_e) {
        DynObj_TeeAdd(gPlayers[PlayerID].ball.location, PlayerID, 0);
    }
    if (gPlayers[PlayerID].ball.state != PHYSICS_BALLSTATE_BallDead_e
        && gPlayers[PlayerID].ball.collideCount == 0) {
        physicsTimes = GameEffects_BallUpdatesThisFrame(PlayerID);
        Physics_SetSimulating(1);
        for (i = 0; i < physicsTimes; i++) {
            Physics_Simulate(&gPlayers[PlayerID].ball, BALL_STEP_SIMU_TICKS);
        }
        Physics_SetSimulating(0);
    } else if (gPlayers[PlayerID].ball.state != PHYSICS_BALLSTATE_BallDead_e) {
        Physics_DropBall(&gPlayers[PlayerID].ball, gPlayers[PlayerID].ball.location);
    }
    if (!PLR_IsAIPlayer(PlayerID)) {
        if ((Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ANY, 0))
            && !Lessons_IsRunning()) {
            GolfCamera_SetSkipFancyPreshotCams(pCameraController, 1);
            if (!CameraController_IsFadeOn(pCameraController)) {
                CameraController_FadeOut(pCameraController, 0.25f, fadeColor);
                GolfCamera_ForcePreShotEnding(pCameraController);
            }
        }
    } else {
        if (gPlayers[PlayerID].ball.state == PHYSICS_BALLSTATE_BallDead_e && !ballInHand) {
            AIBrain_Think(PlayerID, NULL, 0, CPU_TOLERANCE);
        }
        if (!Lessons_IsRunning() && Input_AnyPadPressed(Input_uiMap(INPUT_ANY, 0))) {
            GolfCamera_SetSkipFancyPreshotCams(pCameraController, 1);
            if (!CameraController_IsFadeOn(pCameraController)) {
                CameraController_FadeOut(pCameraController, 0.25f, fadeColor);
                GolfCamera_ForcePreShotEnding(pCameraController);
            }
        }
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) != CHARANIM_DROP_BALL
        && CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) != CHARANIM_PRESHOT
        && GolfCamera_IsThereACameraGoingToBeTimeTriggered(pCameraController, PlayerID)) {
        CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_ADDRESS);
        CharacterState_UpdateSKAState(gPlayers[PlayerID].pCharacterAnim);
        CameraController_PostEvent(pCameraController, CAMEVENT_PRESHOT_TIMED, PlayerID);
    }
    if (CameraController_IsFadeOutDone(pCameraController)
        && (GolfCamera_IsPreShotCamReadyForFade(pCameraController, PlayerID, 0.25f)
            || !GolfCamera_IsThereACameraGoingToBeTimeTriggered(pCameraController, PlayerID))) {
        if (ballInHand) {
            if (CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) == CHARANIM_DROP_BALL) {
                Physics_DropBall(&gPlayers[PlayerID].ball, gPlayers[PlayerID].Pos);
            } else {
                Physics_InitBall(&gPlayers[PlayerID].ball, gPlayers[PlayerID].ball.lastLocation, PlayerID);
            }
        }
        GOLFERSTATE_Switch(GS_SHOT_SETUP, PlayerID);
        return;
    }
    if (pCameraController->script.fCamTime > 10.0f) {
        GOLFERSTATE_Switch(GS_SHOT_SETUP, PlayerID);
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) != CHARANIM_DROP_BALL
        && CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) != CHARANIM_PRESHOT
        && GolfCamera_IsPreShotCamReadyForFade(pCameraController, PlayerID, 0.25f)
        && !CameraController_IsFadeOn(pCameraController)) {
        CameraController_FadeOut(pCameraController, 0.25f, fadeColor);
    } else if ((CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) == CHARANIM_DROP_BALL
                || CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) == CHARANIM_PRESHOT)
               && gPlayers[PlayerID].pCharacterAnim->anim.fTime
                       > gPlayers[PlayerID].pCharacterAnim->anim.fEnd - 0.25f
               && !CameraController_IsFadeOn(pCameraController)) {
        CameraController_FadeOut(pCameraController, 0.25f, fadeColor);
    }
}

// The ball goes back to where it lay before the animation moved it, and a darkened view comes back.
static void STATEFUNC_PreShotExit(int PlayerID) {
    f32   fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    int   nFade;
    Mem_cpy(&gPlayers[PlayerID].ball, &gPlayers[PlayerID].estimatedBall, sizeof(PhysicsBall_t));
    nFade = pCameraController->script.nFade;
    if (nFade == CAMFADE_OUT || nFade == CAMFADE_HOLD || nFade == CAMFADE_OUT_DONE) {
        CameraController_FadeIn(pCameraController, 0.25f, fadeColor);
    }
}

// The swing is made ready, and the aim marker in a mode where the game plans the shot. With pre-shot
// animations on, the golfer starts from standing behind the ball and a CPU gets the set-up camera; with them
// off a CPU gets the swing's.
static void STATEFUNC_ShotSetupInit(int PlayerID) {
    s32   iViewControllerId;
    PhysicsBall_t* pBall;
    if (PLR_IsAIPlayer(PlayerID) && gpGame->nPreShotAnimationsMode != GM_ANIMS_OFF) {
        iViewControllerId = gPlayers[PlayerID].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(iViewControllerId), CAMMODE_SHOT_SETUP,
                                       PlayerID, iViewControllerId);
    } else if (PLR_IsAIPlayer(PlayerID)) {
        iViewControllerId = gPlayers[PlayerID].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(iViewControllerId), CAMMODE_SWING,
                                       PlayerID, iViewControllerId);
    }
    if (gpGame->nPreShotAnimationsMode != GM_ANIMS_OFF) {
        CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_STAND);
        CharacterState_UpdateSKAState(gPlayers[PlayerID].pCharacterAnim);
    }
    GUI_UpdateShotUIData();
    pBall = &gPlayers[PlayerID].ball;
    Mem_cpy(&gPlayers[PlayerID].estimatedBall, pBall, sizeof(PhysicsBall_t));
    gPlayers[PlayerID].estimatedBall.state = PHYSICS_BALLSTATE_BallWaiting_e;
    gPlayers[PlayerID].ball.state = PHYSICS_BALLSTATE_BallDead_e;
    GameEffects_ResetGameEffectSettings();
    SW_vInitSwing(PlayerID);
    gPlayers[PlayerID].tcsInitialized = 1;
    TARGET_ResetMomentums(PlayerID);
    if (gpGame->bAIPreshotSetup != 0) {
        TARGET_SetupTarget(PlayerID);
    }
    if (gPlayers[PlayerID].pCharacterAnim->nMorphTargetState == CHARMORPH_CLIP ||
        gPlayers[PlayerID].pCharacterAnim->nMorphTargetState == CHARMORPH_ENDED) {
        CharacterState_ResetMorphState(gPlayers[PlayerID].pCharacterAnim, 1);
        CharacterState_SetMorphState(gPlayers[PlayerID].pCharacterAnim, CHARMORPH_RANDOM_0);
    }
    Physics_InitShotData(pBall);
    gPlayers[PlayerID].distanceToPin = GameAnalysis_GetInitialDistanceToPin(PlayerID);
    EVENT_Trigger(PlayerID, kEventID_ShotSetup, 0, -1);
}

// A human goes straight on to the swing. A CPU rehearses its shot, a step a frame, and swings once the
// rehearsal is done, a second has passed (three in the lessons) and the set-up camera has finished, or when
// its time is up: 4 seconds, or in two-player speed golf 1.5 for a hole's first stroke and 3.5 for the rest.
// Out of time, it takes the best it has found. The shot is then spoiled as the CPU's skill deserves. In
// two-player speed golf a CPU stops here once both players have finished the hole.
static void STATEFUNC_ShotSetupUpdate(int PlayerID) {
    CameraController_t* pCameraController;
    u8      done;
    f32     aiMaxShotSetupTime;
    f32     aiMinShotSetupTime;

    pCameraController = ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    if (!PLR_IsAIPlayer(PlayerID)) {
        GOLFERSTATE_Switch(GS_SWING, PlayerID);
        return;
    }
    if (PLR_IsAIPlayer(PlayerID)) {
        gPlayers[PlayerID].timer += gSession.fFrameTime;
        done = AIBrain_Think(PlayerID, NULL, 0, CPU_TOLERANCE);
        aiMinShotSetupTime = 1.0f;
        switch (GM_GetModeType()) {
        case GM_SpeedGolfMatch_mode:
        case GM_SpeedGolfPoints_mode:
            if (SpeedGolfPoints_HoleFinished(0, 0)) return;
            if (gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()] <= 0) {
                aiMaxShotSetupTime = 1.5f;
            } else {
                aiMaxShotSetupTime = 3.5f;
            }
            break;
        case GM_Lessons_mode:
            aiMinShotSetupTime = 3.0f;
            aiMaxShotSetupTime = 4.0f;
            break;
        default:
            aiMaxShotSetupTime = 4.0f;
            break;
        }
        if ((done && gPlayers[PlayerID].timer > aiMinShotSetupTime
             && GolfCamera_IsSetUpCameraDone(pCameraController))
            || gPlayers[PlayerID].timer > aiMaxShotSetupTime) {
            if (!done) {
                gPlayers[PlayerID].nRehearseState = REHEARSE_FINISH;
                AIBrain_Think(PlayerID, NULL, 0, CPU_TOLERANCE);
            }
            AIBrain_ScrewItUp(PlayerID);
            GOLFERSTATE_Switch(GS_SWING, PlayerID);
        }
    }
}

static void STATEFUNC_ShotSetupExit(int PlayerID) {
    if (gSession.nGameType != GAMESTATE_IG_SHUTDOWN && gPlayers[PlayerID].ball.lie != LIE_INCUP_e
        && !PLR_IsAIPlayer(PlayerID)) {
        GUI_ToggleUI(PlayerID, 1);
    }
}

// The golfer stands over the ball, ready to swing. A human first sees what there is to announce: the hole's
// contest before a tee shot, else a caddie tip, and a challenge's intro. The HUD is hidden meanwhile, except
// for a short tip. After a mulligan nothing is announced.
static void STATEFUNC_SwingInit(int PlayerID) {
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    int   iViewControllerId;
    PhysicsBall_t* pBall;
    PhysicsBall_t* pOwnBall;
    int   i;

    if (pCameraController->nCurCamera == CAMMODE_SHOT_SETUP && PLR_IsAIPlayer(PlayerID)
        && GM_GetModeType() != GM_Lessons_mode) {
        CharacterState_ResetSKAState(gPlayers[PlayerID].pCharacterAnim);
    }
    CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_ADDRESS);
    Character_SelectGameClub(gPlayers[PlayerID].pCharacterAnim, gPlayers[PlayerID].club);
    Character_SelectGameShotType(gPlayers[PlayerID].pCharacterAnim, gPlayers[PlayerID].type);
    STATEFUNC_ClearReactionClip(gPlayers[PlayerID].pCharacterAnim);
    STATEFUNC_ClearTapInClip(gPlayers[PlayerID].pCharacterAnim);
    SKATime_UnPause(&gPlayers[PlayerID].pCharacterAnim->anim);
    if (gPlayers[PlayerID].tcsInitialized == 0) {
        SW_vInitSwing(PlayerID);
        gPlayers[PlayerID].tcsInitialized = 1;
    }
    iViewControllerId = gPlayers[PlayerID].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(iViewControllerId), CAMMODE_SWING,
                                   PlayerID, iViewControllerId);
    GameEffects_ResetGameEffectSettings();
    Character_AlignShotWithTarget(PlayerID, 1, 1);
    TARGET_ResetMomentums(PlayerID);
    Gaud_InitSwing((u8)PlayerID);
    Emotion_ResetSuspenseMeter(PlayerID);
    EVENT_Trigger(PlayerID, kEventID_PlayerEmotionUpdated, 0, -1);
    Emotion_UpdatePlayerEmotion(PlayerID);
    Emotion_PostBallEvent(PlayerID, BALLEMOTIONEVENT_SWING_START);
    gPlayers[PlayerID].delayTime = 0.0f;
    if (gPlayers[PlayerID].usedMulligan == 0 && gpGame->bAllowCaddieTips != 0 && !PLR_IsAIPlayer(PlayerID)) {
        if (HoleContest_IsCurrentPlayerOnTee() && HoleContest_IsLongestDriveHole()) {
            GUI_ShowHoleContestIntro(GUI_HOLE_CONTEST_LONGEST_DRIVE);
            GUI_ToggleUI(PlayerID, 0);
            GUI_ToggleTargetInfo(gPlayers[PlayerID].nUISlot, 0);
        } else if (HoleContest_IsCurrentPlayerOnTee() && HoleContest_IsClosestToPinHole()) {
            GUI_ShowHoleContestIntro(GUI_HOLE_CONTEST_CLOSEST_TO_PIN);
            GUI_ToggleUI(PlayerID, 0);
            GUI_ToggleTargetInfo(gPlayers[PlayerID].nUISlot, 0);
        } else if (HoleContest_IsCurrentPlayerOnTee() && HoleContest_IsHoleInOneHole()) {
            GUI_ShowHoleContestIntro(GUI_HOLE_CONTEST_HOLE_IN_ONE);
            GUI_ToggleUI(PlayerID, 0);
            GUI_ToggleTargetInfo(gPlayers[PlayerID].nUISlot, 0);
        } else {
            CTIP_ShowCaddieTip(PlayerID);
        }
    }
    if (gPlayers[PlayerID].usedMulligan == 0 && !PLR_IsAIPlayer(PlayerID) && PlayNow_IsChallengeRunning()
        && PlayNow_IsIntroPending()) {
        if (GM_Currently_RealtimeMode()) {
            GUI_ShowRealtimeEventIntro(PlayNow_GetCurrentGroup());
        } else {
            GUI_ShowChallengeIntro(PlayNow_GetCurrentGroup());
        }
        GUI_ToggleUI(PlayerID, 0);
        GUI_ToggleTargetInfo(gPlayers[PlayerID].nUISlot, 0);
        PlayNow_ClearIntroPending();
    }
    AICore_CreatePhantom(PlayerID);
    GUI_UpdateLieUIData();
    if (gPlayers[PlayerID].ball.lie == LIE_TEE_e) {
        DynObj_TeeAdd(gPlayers[PlayerID].ball.location, PlayerID, 1);
        for (i = 0; i < gSession.nNumPlayers; i++) {
            pBall = &PLAYER(i)->ball;
            DynObj_ShotDivotHoleHide(pBall->location, i);
            DynObj_DivotHide(pBall->location, i);
        }
    }
    pOwnBall = &gPlayers[PlayerID].ball;
    DynObj_ShotDivotHoleHide(pOwnBall->location, PlayerID);
    DynObj_DivotHide(pOwnBall->location, PlayerID);
    gPlayers[PlayerID].usedMulligan = 0;
    gPlayers[PlayerID].tapInCheat = 0;
    gPlayers[PlayerID].replayFlags = 0;
    EVENT_Trigger(PlayerID, kEventID_PreSwing, 0, -1);
    GameEffects_TargetGameBreakerTrigger(PlayerID);
    STATEFUNC_SwingStarted_Empty(PlayerID);
}

// Every frame of the swing, except while a caddie tip is up. When the ball is struck a special swing camera
// may be chosen: the kinds that show the swing again go on to GS_REPLAY_SWING, if the mode allows them, and
// every other shot to the ball's flight. Until the swing starts a human may still change the shot, have it
// planned again, or look at a putt from the other side.
static void STATEFUNC_SwingUpdate(int PlayerID) {
    int   prevClub = gPlayers[PlayerID].club;
    u8    ballHit;

    if (GUI_IsCaddieTipWindowOpen()) return;
    ballHit = SW_vUpdateSwing(PlayerID);
    gPlayers[PlayerID].delayTime += gSession.fFrameTime;
    if (Input_AnyPadPressed(gPlayers[PlayerID].Controller)
        || gPlayers[PlayerID].swing.state != SW_IDLE_SWING) {
        gPlayers[PlayerID].delayTime = 0.0f;
    }
    if (gPlayers[PlayerID].delayTime >= 10.0f) {
        gPlayers[PlayerID].delayTime = 0.0f;
    }
    if (prevClub != CLUB_PUTTER_e) {
        Gaud_UpdtSwing((u8)PlayerID);
    }
    if (gpGame->bHideUIOnSwing != 0) {
        if (GUI_UIVisible(PlayerID)) {
            if (gPlayers[PlayerID].swing.state != SW_IDLE_SWING) {
                GUI_ToggleUI(PlayerID, 0);
            }
        } else {
            if (gPlayers[PlayerID].swing.state == SW_IDLE_SWING) {
                GUI_ToggleUI(PlayerID, 1);
            }
        }
    }
    gpGame->pfnSwingUpdate(PlayerID);
    if (ballHit) {
        CameraController_t* pCameraController;
        GM_BallHit(PlayerID);
        STATEFUNC_BallHit_Empty(PlayerID);
        Misc_SetSeedFunc(RANDOM_PRESENTATION, gSession.nSeed);
        pCameraController = ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
        GolfCamera_ChooseSpecialSwing(pCameraController, PlayerID);
        Gaud_SwingBallHit((u8)PlayerID);
        if (GolfCamera_GetSpecialSwingType(pCameraController) == SPECIALSWING_NONE) {
            EVENT_Trigger(PlayerID, kEventID_SpecialSwingEnded, 0, 0);
        }
        if (gpGame->bAllow3ShotCam != 0
            && (GolfCamera_Choose3ShotCam(pCameraController, PlayerID)
                || GolfCamera_Choose3ScreenCam(pCameraController, PlayerID)
                || GolfCamera_ChooseHeartBeatCam(pCameraController, PlayerID)
                || GolfCamera_ChooseShutterCam(pCameraController, PlayerID))) {
            GOLFERSTATE_Switch(GS_REPLAY_SWING, PlayerID);
        } else {
            GOLFERSTATE_Switch(GS_SIMULATE, PlayerID);
        }
        return;
    }
    if (PLR_IsAIPlayer(PlayerID)) return;
    if (gSession.bReplay != 0) return;
    if (gPlayers[PlayerID].swing.state != SW_IDLE_SWING) return;
    AICore_PhantomThink(PlayerID);
    if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_RESET_SHOT, 0)) {
        if (gpGame->bAllowShotReset != 0) {
            if (gpGame->pfnPickPrevTarget(PlayerID)) {
                AI_DefaultTarget(PlayerID);
            } else if (gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e) {
                AI_DefaultTarget(PlayerID);
            } else {
                AI_ChooseTarget(PlayerID);
            }
            AIBrain_SetupShot(PlayerID, 1);
            BreakLine_Reset(gPlayers[PlayerID].viewControllerID[0]);
            GR_ResetGreenGrid(gPlayers[PlayerID].viewControllerID[0]);
            Character_AlignShotWithTarget(PlayerID, 1, 1);
            CharacterState_ResetSKAState(gPlayers[PlayerID].pCharacterAnim);
            CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_ADDRESS);
            TARGET_SetupTarget(PlayerID);
            GUI_UpdateShotUIData();
            if (gSession.nSplitScreen != 0) {
                GUI_UpdateSplitScreenShot(gPlayers[PlayerID].nUISlot, 1);
            }
            TARGET_ResetMomentums(PlayerID);
            CameraController_ResetAimMarkerInSwingCamera(
                    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), PlayerID);
            GUI_ToggleUI(PlayerID, 1);
        } else {
            TARGET_ResetMomentums(PlayerID);
        }
        gpGame->pfnResetShot(PlayerID);
    } else {
        if ((Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_REVERSE_PUTT, 0)) &&
            gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e) {
            GOLFERSTATE_Push(GS_GREEN_REVERSE_PUTT, PlayerID);
        } else {
            GM_CheckForShotChanges(PlayerID);
        }
    }
}

static void STATEFUNC_SwingExit(int PlayerID) {
    if (gPlayers[PlayerID].tcsInitialized != 0) {
        gPlayers[PlayerID].tcsInitialized = 0;
    }
}

// The swing is shown again, for a replay or for a special swing camera. The slow-motion, comic, heartbeat and
// shutter cameras show the whole clip; the others start halfway from the top of the backswing to the hit. A
// tap-in has its own clip.
static void STATEFUNC_ReplaySwingInit(int PlayerID) {
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    PhysicsBall_t* pBall;

    if (gSession.bReplay != 0) {
        CameraController_SetCameraMode(pCameraController, CAMMODE_SWING, PlayerID,
                                       gPlayers[PlayerID].viewControllerID[0]);
    } else {
        STATEFUNC_StopBallParticles();
        if (GolfCamera_Choose3ScreenCam(pCameraController, PlayerID)) {
            CameraController_SetCameraMode(pCameraController, CAMMODE_3SCREEN, PlayerID,
                                           gPlayers[PlayerID].viewControllerID[0]);
        } else if (GolfCamera_ChooseHeartBeatCam(pCameraController, PlayerID)) {
            CameraController_SetCameraMode(pCameraController, CAMMODE_HEART_BEAT, PlayerID,
                                           gPlayers[PlayerID].viewControllerID[0]);
        } else if (GolfCamera_ChooseShutterCam(pCameraController, PlayerID)) {
            CameraController_SetCameraMode(pCameraController, CAMMODE_SHUTTER, PlayerID,
                                           gPlayers[PlayerID].viewControllerID[0]);
        } else {
            CameraController_SetCameraMode(pCameraController, CAMMODE_REPLAY_SWING, PlayerID,
                                           gPlayers[PlayerID].viewControllerID[0]);
        }
    }
    Character_AlignShotWithTarget(PlayerID, 1, 1);
    CharacterState_ResetSKAState(gPlayers[PlayerID].pCharacterAnim);
    gPlayers[PlayerID].pCharacterAnim->nCurState = CHARANIM_DOWNSWING;
    gPlayers[PlayerID].pCharacterAnim->nTargetState = CHARANIM_DOWNSWING;
    if (gPlayers[PlayerID].replayFlags & REPLAYFLAG_TAP_IN) {
        CharacterState_SetTapInState(gPlayers[PlayerID].pCharacterAnim);
    } else {
        if (GolfCamera_IsSlowMoSwingCamActive() || GolfCamera_Choose3ScreenCam(pCameraController, PlayerID)
            || GolfCamera_ChooseHeartBeatCam(pCameraController, PlayerID)
            || GolfCamera_ChooseShutterCam(pCameraController, PlayerID)) {
            CharacterState_AddSKABlendData(gPlayers[PlayerID].pCharacterAnim, 1, IGSKA_SWING,
                                           SKABlender_BlendLinear, 1, CHARANIM_HOLD_END, ANIMTIME_NOW,
                                           ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        } else {
            CharacterState_AddSKABlendData(gPlayers[PlayerID].pCharacterAnim, 1, IGSKA_SWING,
                                           SKABlender_BlendLinear, 1, CHARANIM_HOLD_END, ANIMTIME_NOW,
                                           ANIMTIME_HALFWAY_TO_HIT, ANIMTIME_END, 0.0f, ANIMTIME_END);
        }
        SKEL_SetIKSolutionWeight(gPlayers[PlayerID].pCharacterAnim->pSkeleton->pIKSkeleton, 1.0f);
    }
    SW_vUIBlurReset(PlayerID);
    if (gPlayers[PlayerID].ball.lie == LIE_TEE_e) {
        DynObj_TeeAdd(gPlayers[PlayerID].ball.location, PlayerID, 1);
    }
    pBall = &gPlayers[PlayerID].ball;
    DynObj_ShotDivotHoleHide(pBall->location, PlayerID);
    DynObj_DivotHide(pBall->location, PlayerID);
    if (gSession.bReplay != 0) {
        GameEffects_ResetGameEffectSettings();
    } else {
        GameEffects_ResetGameEffectTimeSettings();
    }
    GameEffects_SetSuperSlowMo(1, GolfCamera_ReplaySwingSpeed(pCameraController), PlayerID);
    gPlayers[PlayerID].ball.state = PHYSICS_BALLSTATE_BallDead_e;
    if (gSession.bReplay != 0) {
        GUI_ShowReplayLogo(1);
    }
}

// Every frame of the swing shown again. Each time the club reaches the ball, a special swing camera with an
// angle left to show starts the swing over from that angle, with a clip of its own for the super swing's last
// one. After the last angle, or the first time in a replay, the ball is launched.
static void STATEFUNC_ReplaySwingUpdate(int PlayerID) {
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    u8    superSwing = 0;
    GameEffects_SetSuperSlowMo(1,
                               GolfCamera_ReplaySwingSpeed(ViewController_GetCameraControl(
                                       gPlayers[PlayerID].viewControllerID[0])),
                               PlayerID);
    if (!Character_IsTagValid(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_HIT) ||
        Character_GetTagTime(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_HIT)
                < gPlayers[PlayerID].pCharacterAnim->anim.fTime) {
        if (gSession.bReplay) {
            SKEL_RelaxIK(gPlayers[PlayerID].pCharacterAnim->pSkeleton->pIKSkeleton);
            SW_vImpact(PlayerID);
            GOLFERSTATE_Switch(GS_SIMULATE, PlayerID);
        } else if (GolfCamera_NumCompletedReplayCams(pCameraController)
                   >= GolfCamera_HowManyReplaySwings(pCameraController)) {
            EVENT_Trigger(PlayerID, kEventID_HitBall, &gPlayers[PlayerID].ball, 1);
            GolfCamera_Choose3ScreenCam(pCameraController, PlayerID);
            SKEL_RelaxIK(gPlayers[PlayerID].pCharacterAnim->pSkeleton->pIKSkeleton);
            SW_vImpact(PlayerID);
            GOLFERSTATE_Switch(GS_SIMULATE, PlayerID);
        } else {
            GolfCamera_PickNextSwingReplayCam(pCameraController, PlayerID);
            GameEffects_SetSuperSlowMo(1, GolfCamera_ReplaySwingSpeed(pCameraController), PlayerID);
            if (GolfCamera_NumCompletedReplayCams(pCameraController)
                >= GolfCamera_HowManyReplaySwings(pCameraController)) {
                superSwing = GolfCamera_ChooseSuperSwing(pCameraController, PlayerID);
            }
            if (superSwing) {
                CharacterState_AddSKABlendData(gPlayers[PlayerID].pCharacterAnim, 1, IGSKA_SUPER_SWING,
                                               SKABlender_BlendLinear, 1, CHARANIM_HOLD_END, ANIMTIME_NOW,
                                               ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
            } else {
                CharacterState_AddSKABlendData(gPlayers[PlayerID].pCharacterAnim, 1, IGSKA_SWING,
                                               SKABlender_BlendLinear, 1, CHARANIM_HOLD_END, ANIMTIME_NOW,
                                               ANIMTIME_HALFWAY_TO_HIT, ANIMTIME_END, 0.0f, ANIMTIME_END);
            }
            CharacterState_ResetSKAState(gPlayers[PlayerID].pCharacterAnim);
            SW_vUIBlurReset(PlayerID);
            STATEFUNC_StopBallParticles();
        }
        Gaud_SwingBallHit(PlayerID);
    }
    if (gPlayers[PlayerID].club != CLUB_PUTTER_e) {
        Gaud_UpdtSwing(PlayerID);
    }
}

static void STATEFUNC_ReplaySwingExit(int PlayerID) {
    GameEffects_SetHalfTime(0, PlayerID);
    GameEffects_SetSuperSlowMo(0, 0.0f, PlayerID);
    GolfCamera_DisableSlowMoSingCam();
    if (gSession.bReplay != 0) {
        EVENT_Trigger(PlayerID, kEventID_SpecialSwingEnded, 0, 0);
    } else {
        EVENT_Trigger(PlayerID, kEventID_SpecialSwingEnded, 0, 1);
    }
}

static void STATEFUNC_ZoomInit(int PlayerID) {
    if (gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e) {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                CAMMODE_GREEN_ZOOM_TO_AIM, PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    } else {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_ZOOM_TO_AIM,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    }
    GameMsg_Send2Ints(GAMEMSG_ZOOM_CAMERA, 1, PlayerID);
    gbZoomCamMoving = 1;
}

// The zoom camera, for as long as its button is held: it flies out to the aim point. The club, the shot type
// and the aim can still be changed. The UI is told once when the camera has arrived.
static void STATEFUNC_ZoomUpdate(int PlayerID) {
    AICore_PhantomThink(PlayerID);
    if (!(Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ZOOM_CAM, 1))) {
        GOLFERSTATE_Pop(PlayerID);
    } else {
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_NEXT_CLUB, 0)) {
            EVENT_Trigger(PlayerID, kEventID_NextClub, 0, -1);
        } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_PREV_CLUB, 0)) {
            EVENT_Trigger(PlayerID, kEventID_PrevClub, 0, -1);
        }
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_SHOT_TYPE, 0)) {
            EVENT_Trigger(PlayerID, kEventID_NextShotType, 0, -1);
        }
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_LEFT, 1)) {
            EVENT_Trigger(PlayerID, kEventID_RotateLeft, 0, -1);
        } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_RIGHT, 1)) {
            EVENT_Trigger(PlayerID, kEventID_RotateRight, 0, -1);
        }
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_FORWARD, 1)) {
            EVENT_Trigger(PlayerID, kEventID_MoveTargetForward, 0, -1);
        } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_BACK, 1)) {
            EVENT_Trigger(PlayerID, kEventID_MoveTargetBack, 0, -1);
        }
    }
    TARGET_UpdateMomentums(PlayerID);
    if (gbZoomCamMoving != 0) {
        if (GolfCamera_IsZoomCamDone(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                     PlayerID)) {
            GameMsg_SendInt(GAMEMSG_ZOOM_CAMERA_DONE, PlayerID);
            gbZoomCamMoving = 0;
        }
    }
}

// Back to the swing's camera. The zoom starts only from GS_SWING, so the shot setup's camera is never picked;
// the same goes for the raised camera and the reverse putt view below.
static void STATEFUNC_ZoomExit(int PlayerID) {
    EVENT_Trigger(PlayerID, kEventID_EndCameraZoom, 0, -1);
    if (GOLFERSTATE_GetPreviousState(PlayerID) == GS_SWING) {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SWING,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    } else {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SHOT_SETUP,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    }
    GameMsg_SetPending(GAMEMSG_PENDING_ZOOM_CAMERA_OFF);
    GameMsg_SetPendingValue(PlayerID);
}

// The camera rises to look at the aim point from above, or the steep-slope camera takes its place where
// GolfCamera_NeedSteepSlopeCam asks for it.
static void STATEFUNC_ElevatorInit(int PlayerID) {
    if (gpCamTuning->bSteepSlopeCam != 0) {
        if (GolfCamera_NeedSteepSlopeCam(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), PlayerID)) {
            CameraController_SetCameraMode(
                    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                    CAMMODE_STEEP_SLOPE, PlayerID, gPlayers[PlayerID].viewControllerID[0]);
            return;
        }
    }
    CameraController_SetCameraMode(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMMODE_ELEVATOR, PlayerID, gPlayers[PlayerID].viewControllerID[0]);
}

// The raised camera, for as long as its button is held. The club and the aim can still be changed.
static void STATEFUNC_ElevatorUpdate(int PlayerID) {
    AICore_PhantomThink(PlayerID);
    if (!(Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ELEVATOR_CAM, 1))) {
        GOLFERSTATE_Pop(PlayerID);
    } else {
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_NEXT_CLUB, 0)) {
            EVENT_Trigger(PlayerID, kEventID_NextClub, 0, -1);
        } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_PREV_CLUB, 0)) {
            EVENT_Trigger(PlayerID, kEventID_PrevClub, 0, -1);
        }
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_LEFT, 1)) {
            EVENT_Trigger(PlayerID, kEventID_RotateLeft, 0, -1);
        } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_RIGHT, 1)) {
            EVENT_Trigger(PlayerID, kEventID_RotateRight, 0, -1);
        }
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_FORWARD, 1)) {
            EVENT_Trigger(PlayerID, kEventID_MoveTargetForward, 0, -1);
        } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_BACK, 1)) {
            EVENT_Trigger(PlayerID, kEventID_MoveTargetBack, 0, -1);
        }
    }
    TARGET_UpdateMomentums(PlayerID);
}

static void STATEFUNC_ElevatorExit(int PlayerID) {
    if (GOLFERSTATE_GetPreviousState(PlayerID) == GS_SWING) {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SWING,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    } else {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SHOT_SETUP,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    }
    GUI_ToggleUI(PlayerID, 1);
}

static void STATEFUNC_GreenInit(int PlayerID) {
    CameraController_SetCameraMode(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMMODE_GREEN, PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    GUI_ToggleUI(PlayerID, 0);
}

// The green camera, while either of its buttons is held. Nothing starts this state.
static void STATEFUNC_GreenUpdate(int PlayerID) {
    if (!(Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_GREEN_CAM, 1))) {
        if (!(Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_GREEN_CAM_ALT, 1))) {
            GOLFERSTATE_Pop(PlayerID);
        }
    }
}

static void STATEFUNC_GreenExit(int PlayerID) {
    if (GOLFERSTATE_GetPreviousState(PlayerID) == GS_SWING) {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SWING,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    } else {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SHOT_SETUP,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    }
    GUI_ToggleUI(PlayerID, 1);
}

// The putt preview; nothing starts this state. The phantom's shot, as far as it has been worked out, is hit
// for the player, who counts as a CPU for it and so doesn't mishit. The ball it sets off goes into
// estimatedBall, and the player gets their own shot, ball and controller back.
static void STATEFUNC_GreenWatchRollInit(int PlayerID) {
    u8   coreShotInfo[PLAYER_SPAN_SIZE(club, savedShotType)];
    PhysicsBall_t ball;
    u8*  pShot;
    int  controller;

    CameraController_SetCameraMode(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMMODE_GREEN_ROLL, PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    pShot = (u8*)&gPlayers[PlayerID].club;
    Mem_cpy(coreShotInfo, pShot, PLAYER_SPAN_SIZE(club, savedShotType));
    AICore_PhantomGiveItToMeNow(PlayerID);
    Mem_cpy(&ball, &gPlayers[PlayerID].ball, sizeof(PhysicsBall_t));
    controller = gPlayers[PlayerID].Controller;
    gPlayers[PlayerID].Controller = PLR_CONTROLLER_AI_e;
    SW_vImpact(PlayerID);
    gPlayers[PlayerID].Controller = controller;
    Mem_cpy(&gPlayers[PlayerID].estimatedBall, &gPlayers[PlayerID].ball, sizeof(PhysicsBall_t));
    gPlayers[PlayerID].estimatedBall.playerID = -1;
    Mem_cpy(&gPlayers[PlayerID].ball, &ball, sizeof(PhysicsBall_t));
    Mem_cpy(pShot, coreShotInfo, PLAYER_SPAN_SIZE(club, savedShotType));
    REPLAY_Save(PlayerID);
    GUI_ToggleUI(PlayerID, 0);
}

// The preview's ball rolls until it stops, comes within half a yard of the pin or starts to leave it. A
// gray fade then ends the preview; any button does so at once (on any pad for a CPU).
static void STATEFUNC_GreenWatchRollUpdate(int PlayerID) {
    f32 fadeColor[4] = {0.45f, 0.45f, 0.45f, 0.5f};
    TGD_TerrainInfo* pTerrainData = Ter_GetTGD();
    int physicsTimes;
    int i;

    AICore_PhantomThink(PlayerID);
    if (!PLR_IsAIPlayer(PlayerID)) {
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ANY, 0)) {
            GOLFERSTATE_Pop(PlayerID);
            return;
        }
    } else if (Input_AnyPadPressed(Input_uiMap(INPUT_ANY, 0))) {
        GOLFERSTATE_Pop(PlayerID);
        return;
    }
    physicsTimes = GameEffects_BallUpdatesThisFrame(PlayerID);
    if (gPlayers[PlayerID].estimatedBall.state == PHYSICS_BALLSTATE_BallWaiting_e
        || gPlayers[PlayerID].estimatedBall.state == PHYSICS_BALLSTATE_BallOutOfBounds_e) {
        if (CameraController_IsFadeDone(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]))) {
            GOLFERSTATE_Pop(PlayerID);
        }
        return;
    }
    if (CameraController_IsFadeDone(
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]))) {
        GOLFERSTATE_Pop(PlayerID);
        return;
    }
    for (i = 0; i < physicsTimes; i++) {
        Physics_SetSimulating(1);
        Physics_Simulate(&gPlayers[PlayerID].estimatedBall, BALL_STEP_SIMU_TICKS);
        Physics_SetSimulating(0);
        if (gPlayers[PlayerID].estimatedBall.state == PHYSICS_BALLSTATE_BallWaiting_e
            || gPlayers[PlayerID].estimatedBall.state == PHYSICS_BALLSTATE_BallOutOfBounds_e) {
            if (!CameraController_IsFadeOn(
                    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]))) {
                CameraController_FadeOut(
                        ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), 0.25f,
                        fadeColor);
            }
        } else if (!CameraController_IsFadeOn(
                           ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]))
                   && pTerrainData != NULL) {
            int nPinSet = Game_CurrentPinSet();
            if (gPlayers[PlayerID].estimatedBall.closestToCupThisShot < 0.5f
                || gPlayers[PlayerID].estimatedBall.closestToCupThisShot
                           < LLMath_DistanceBetween3(gPlayers[PlayerID].estimatedBall.location,
                                                     &pTerrainData->pin[nPinSet].x) - 0.1f) {
                CameraController_FadeOut(
                        ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), 0.25f,
                        fadeColor);
            }
        }
    }
}

static void STATEFUNC_GreenWatchRollExit(int PlayerID) {
    Mem_cpy(&gPlayers[PlayerID].estimatedBall, &gPlayers[PlayerID].ball, sizeof(PhysicsBall_t));
    gPlayers[PlayerID].estimatedBall.playerID = -1;
    gPlayers[PlayerID].estimatedBall.state = PHYSICS_BALLSTATE_BallWaiting_e;
    if (GOLFERSTATE_GetPreviousState(PlayerID) == GS_SWING) {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SWING,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    } else {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SHOT_SETUP,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    }
    GUI_ToggleUI(PlayerID, 1);
}

static void STATEFUNC_GreenReversePuttInit(int PlayerID) {
    CameraController_SetCameraMode(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMMODE_REVERSE_PUTT, PlayerID, gPlayers[PlayerID].viewControllerID[0]);
}

// The reverse putt view, without the HUD, for as long as its button is held.
static void STATEFUNC_GreenReversePuttUpdate(int PlayerID) {
    if (!PLR_IsAIPlayer(PlayerID)
        && !(Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_REVERSE_PUTT, 1))) {
        GOLFERSTATE_Pop(PlayerID);
    } else {
        GUI_ToggleUI(PlayerID, 0);
    }
}

static void STATEFUNC_GreenReversePuttExit(int PlayerID) {
    if (GOLFERSTATE_GetPreviousState(PlayerID) == GS_SWING) {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SWING,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    } else {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SHOT_SETUP,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    }
    GUI_ToggleUI(PlayerID, 1);
}

static void STATEFUNC_KneeCamInit(int PlayerID) {
    CameraController_SetCameraMode(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMMODE_KNEE, PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    Emotion_UpdatePlayerEmotion(PlayerID);
}

// The camera low behind the ball, while its button is held: the aim can still be changed, and another button
// moves the camera in. Nothing starts this state.
static void STATEFUNC_KneeCamUpdate(int PlayerID) {
    if (!(Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_KNEE_CAM, 1))) {
        GOLFERSTATE_Pop(PlayerID);
    } else {
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_LEFT, 1)) {
            EVENT_Trigger(PlayerID, kEventID_RotateLeft, 0, -1);
        } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_RIGHT, 1)) {
            EVENT_Trigger(PlayerID, kEventID_RotateRight, 0, -1);
        }
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_FORWARD, 1)) {
            EVENT_Trigger(PlayerID, kEventID_MoveTargetForward, 0, -1);
        } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_AIM_BACK, 1)) {
            EVENT_Trigger(PlayerID, kEventID_MoveTargetBack, 0, -1);
        }
    }
    if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_KNEE_CAM_ZOOM, 1)) {
        GolfCamera_ZoomGreenCamera(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   PlayerID);
    } else {
        GolfCamera_UnZoomGreenCamera(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                     PlayerID);
    }
    TARGET_UpdateMomentums(PlayerID);
}

static void STATEFUNC_KneeCamExit(int PlayerID) {
    if (GOLFERSTATE_GetPreviousState(PlayerID) == GS_SWING) {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SWING,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    } else {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SHOT_SETUP,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    }
}

static void STATEFUNC_GreenMorphInit(int PlayerID) {
    CameraController_SetCameraMode(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMMODE_GREEN, PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    GUI_ToggleUI(PlayerID, 0);
}

// The green with its rise and fall exaggerated, for reading a putt; nothing starts this state. It lasts
// until both its buttons are up and the green is back to its own shape. Meanwhile a human who has not started
// to swing can move the aim or have the shot planned again.
static void STATEFUNC_GreenMorphUpdate(int PlayerID) {
    if (!(Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_GREEN_MORPH, 1))) {
        if (!(Input_ReadControlPad(gPlayers[PlayerID].Controller)
              & Input_uiMap(INPUT_GREEN_MORPH_FROM_PIN, 1))) {
            if (1.0f
                == ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0])->vViewScale[1]) {
                GOLFERSTATE_Pop(PlayerID);
                return;
            }
        }
    }
    if (PLR_IsAIPlayer(PlayerID)) return;
    if (gSession.bReplay != 0) return;
    if (gPlayers[PlayerID].swing.state != SW_IDLE_SWING) return;
    AICore_PhantomThink(PlayerID);
    if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_RESET_SHOT, 0)) {
        if (gpGame->bAllowShotReset != 0) {
            if (gpGame->pfnPickPrevTarget(PlayerID)) {
                AI_DefaultTarget(PlayerID);
            } else if (gPlayers[PlayerID].type == SHOT_TYPE_PUTT_e) {
                AI_DefaultTarget(PlayerID);
            } else {
                AI_ChooseTarget(PlayerID);
            }
            AIBrain_SetupShot(PlayerID, 1);
            BreakLine_Reset(gPlayers[PlayerID].viewControllerID[0]);
            Character_AlignShotWithTarget(PlayerID, 1, 1);
            CharacterState_ResetSKAState(gPlayers[PlayerID].pCharacterAnim);
            CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_ADDRESS);
            GUI_UpdateShotUIData();
            if (gSession.nSplitScreen != 0) {
                GUI_UpdateSplitScreenShot(gPlayers[PlayerID].nUISlot, 1);
            }
        }
        gpGame->pfnResetShot(PlayerID);
    } else {
        GM_CheckForShotChanges(PlayerID);
    }
}

static void STATEFUNC_GreenMorphExit(int PlayerID) {
    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0])->vViewScale[0] = 1.0f;
    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0])->vViewScale[1] = 1.0f;
    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0])->vViewScale[2] = 1.0f;
    PostFx_SetScreenDimmingPercentage(gPlayers[PlayerID].viewControllerID[0], 0.0f);
    if (GOLFERSTATE_GetPreviousState(PlayerID) == GS_SWING) {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SWING,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    } else {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_SHOT_SETUP,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    }
    GUI_ToggleUI(PlayerID, 1);
}

// The ball is away. The camera follows it, except for a tap-in, the lessons' tee shots while they are
// demonstrated, and the comic camera. A copy of the ball (estimatedBall) sets off with it and runs ahead, to
// tell how the shot will end; in a replay whose shot had already ended, the copy stays where it lies.
void STATEFUNC_SimulateInit(int PlayerID) {
    Player* pPlayer;
    CameraController_t* pCameraController;

    pCameraController = ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    pPlayer = &gPlayers[PlayerID];
    if (gSession.bReplay != 0 && pPlayer->estimatedBall.state == PHYSICS_BALLSTATE_BallDead_e) {
        Emotion_PostShotUpdate(PlayerID, 1);
    } else {
        Mem_cpy(&pPlayer->estimatedBall, &pPlayer->ball, sizeof(PhysicsBall_t));
    }
    pPlayer->estimatedBall.playerID = -1;
    if (CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) != CHARANIM_TAP_IN
        && Lessons_AllowFlightCamera() && !(u8)GolfCamera_bIs3ScreenCamOn()) {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_BALL_FLIGHT,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    }
    Emotion_PostBallEvent(PlayerID, BALLEMOTIONEVENT_HIT);
    GameEffects_ScriptedGameBreakerBallHitTrigger(PlayerID);
    gPlayers[PlayerID].tapInFound = 0;
    SW_UpdateVibration(PlayerID);
    CameraController_vResetDelayCounter(pCameraController);
    CameraController_SetDelayCounter(pCameraController, 0);
}

// The ball is moving; nothing happens while a camera has time frozen. Half a second after the ball has
// stopped the shot is counted, and the golfer goes on to GS_IN_THE_HOLE or GS_SHOW_YARDAGE. A gimme's tap-in
// counts as holed wherever it stops. Until then buttons run the game faster or slower where the mode allows
// it, and a human can watch the shot again or take it back, but not in split screen or the lessons.
void STATEFUNC_SimulateUpdate(int PlayerID) {
    u8    doubleTime = 0;
    u8    halfTime = 0;
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);

    if (GolfCamera_IsFreezeTimeActive()) return;
    GM_SimulateBallMovement(PlayerID);
    SW_UpdateVibration(PlayerID);
    if (CameraController_bIsDelayCounterOn(pCameraController)
        && CameraController_fGetDelayCounter(pCameraController) > 0.5f) {
        GM_PlayerTookShot(PlayerID);
        REPLAY_Stop();
        GameEffects_EndGameBreaker(PlayerID);
        if (gPlayers[PlayerID].ball.lie == LIE_INCUP_e) {
            GOLFERSTATE_Switch(GS_IN_THE_HOLE, PlayerID);
        } else {
            GOLFERSTATE_Switch(GS_SHOW_YARDAGE, PlayerID);
        }
        return;
    }
    if (!CameraController_bIsDelayCounterOn(pCameraController)) {
        if (gPlayers[PlayerID].ball.state == PHYSICS_BALLSTATE_BallWaiting_e
            || gPlayers[PlayerID].ball.state == PHYSICS_BALLSTATE_BallOutOfBounds_e
            || gPlayers[PlayerID].ball.state == PHYSICS_BALLSTATE_BallDead_e) {
            if (gPlayers[PlayerID].ball.state != PHYSICS_BALLSTATE_BallOutOfBounds_e) {
                gPlayers[PlayerID].ball.state = PHYSICS_BALLSTATE_BallDead_e;
            }
            if (gPlayers[PlayerID].replayFlags & REPLAYFLAG_TAP_IN) {
                gPlayers[PlayerID].ball.lie = LIE_INCUP_e;
            }
            CameraController_SetDelayCounter(pCameraController, 1);
            return;
        }
    }
    SW_vUpdateSwing(PlayerID);
    Emotion_UpdateSuspenseMeter(PlayerID);
    if (gpGame->bAllowSpeedSlowButtons != 0 && !GameEffects_IsGameBreakerOn()) {
        if (PLR_IsAIPlayer(PlayerID)) {
            if (Input_AnyPadPressed(Input_uiMap(INPUT_DOUBLE_TIME, 1))) {
                doubleTime = 1;
            } else if (Input_AnyPadPressed(Input_uiMap(INPUT_HALF_TIME, 1))) {
                halfTime = 1;
            }
        } else {
            if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_DOUBLE_TIME, 1)) {
                doubleTime = 1;
            } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller)
                       & Input_uiMap(INPUT_HALF_TIME, 1)) {
                halfTime = 1;
            }
        }
        GameEffects_SetDoubleTime(doubleTime, PlayerID);
        if (doubleTime) {
            halfTime = 0;
        }
        GameEffects_SetHalfTime(halfTime, PlayerID);
    }
    if (PLR_IsAIPlayer(PlayerID)) return;
    if (gSession.nSplitScreen != 0) return;
    if (GUI_IsPausedOrPostShotUIAnimating(PlayerID)) return;
    if (Lessons_IsRunning()) return;
    if (gReplayData.bShotSaved != 0 && gpGame->bAllowReplays != 0) {
        if ((Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_REPLAY, 0)) &&
            !(gPlayers[PlayerID].replayFlags & REPLAYFLAG_TAP_IN) &&
            (s8)GOLFERSTATE_GetCurrentState(PlayerID) != GS_CONCEDED && !GUI_IsAwardUIAnimating() &&
            !(gPlayers[PlayerID].pCharacterAnim->uCharFlags & CHARACTER_NOT_DRAWN)) {
            if (gPlayers[PlayerID].estimatedBall.state != PHYSICS_BALLSTATE_BallDead_e) {
                gPlayers[PlayerID].estimatedBall.state = PHYSICS_BALLSTATE_BallWaiting_e;
            }
            if (GolfCamera_IsMatrixCamActive()) {
                GolfCamera_DisableMatrixCam();
            }
            if (GolfCamera_IsSuperZoomCamActive()) {
                GolfCamera_DisableSuperZoomCam();
            }
            REPLAY_Play(PlayerID);
            GOLFERSTATE_Switch(GS_REPLAY_SWING, PlayerID);
            return;
        }
    }
    if ((Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_MULLIGAN, 0)) &&
        !(gPlayers[PlayerID].replayFlags & REPLAYFLAG_TAP_IN) && GM_PlayerTakeMulligan(PlayerID)) {
        REPLAY_Stop();
        if (GolfCamera_IsMatrixCamActive()) {
            GolfCamera_DisableMatrixCam();
        }
        if (GolfCamera_IsSuperZoomCamActive()) {
            GolfCamera_DisableSuperZoomCam();
        }
    }
}

void STATEFUNC_SimulateExit(int PlayerID) {
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    GameEffects_SetDoubleTime(0, PlayerID);
    GameEffects_SetHalfTime(0, PlayerID);
    REPLAY_RecordStop();
    GUI_ShowReplayLogo(0);
    SW_KillVibration(PlayerID);
    GolfCamera_TurnOffComicCam(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                               PlayerID);
    CameraController_SetDelayCounter(pCameraController, 0);
}

static void STATEFUNC_InTheHoleInit(int PlayerID) {
    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    Mem_cpy(&gPlayers[PlayerID].estimatedBall, &gPlayers[PlayerID].ball, sizeof(PhysicsBall_t));
    Emotion_UpdatePlayerEmotion(PlayerID);
    SitDev_QueueEvent(PlayerID, 0, SITDEV_EVENT_SHOT_OVER);
    gbInTheHoleFirstFrame = 1;
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) {
        Emotion_SetAnimationType(PlayerID, POSTSHOTANIM_BEST);
    }
}

// The ball is in the hole. The first frame decides what the golfer does: take the ball out of the cup, which
// has a state of its own (GS_FADE_TO_REMOVE_BALL), react, or neither. After a tap-in only the best reaction
// is shown; without it the camera stays as it is, as it does in a mode without reactions. Otherwise the
// in-hole camera takes over at once when there is no reaction to show or one is already playing, else once
// the reaction plays on its own, except in the lessons. When the reaction is over the camera cuts to the
// golfer.
static void STATEFUNC_InTheHoleUpdate(int PlayerID) {
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);

    if (gbInTheHoleFirstFrame != 0) {
        gbInTheHoleFirstFrame = 0;
        GolfCamera_SetPostShowRemoveBall(pCameraController, GM_ChooseRemoveBallState(PlayerID));
        if (GolfCamera_ShowPostRemoveBall(pCameraController)) {
            GolfCamera_SetPostShowPostShotAnimations(pCameraController, 1);
            return;
        }
        GolfCamera_SetPostShowPostShotAnimations(pCameraController, GM_ShowPostShotAnimation(PlayerID));
        if (gpGame->nPostShotAnimationsMode != GM_ANIMS_OFF
            && pCameraController->script.nFade != CAMFADE_OUT
            && pCameraController->script.nFade != CAMFADE_OUT_DONE) {
            if (!(gPlayers[PlayerID].replayFlags & REPLAYFLAG_TAP_IN)
                || Emotion_GetPredictedEmotionAnimationType(PlayerID) == POSTSHOTANIM_BEST) {
                if (CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) != CHARANIM_REACTION
                    && CharacterState_GetTargetSKAState(gPlayers[PlayerID].pCharacterAnim)
                            != CHARANIM_REACTION &&
                    GolfCamera_ShowPostShotAnimations(pCameraController)) {
                    CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_REACTION);
                } else {
                    CameraController_SetCameraMode(pCameraController, CAMMODE_IN_HOLE, PlayerID,
                                                   gPlayers[PlayerID].viewControllerID[0]);
                }
            }
        }
    }
    if (GolfCamera_ShowPostRemoveBall(pCameraController) && pCameraController->nCurCamera != CAMMODE_IN_HOLE
        && pCameraController->script.nFade != CAMFADE_OUT
        && pCameraController->script.nFade != CAMFADE_OUT_DONE) {
        gPlayers[PlayerID].replayFlags |= REPLAYFLAG_REMOVE_BALL;
        GOLFERSTATE_Switch(GS_FADE_TO_REMOVE_BALL, PlayerID);
        return;
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) == CHARANIM_REACTION
        && pCameraController->nCurCamera != CAMMODE_IN_HOLE && GM_GetModeType() != GM_Lessons_mode
        && !SKABlender_IsNotSingleSKA(&gPlayers[PlayerID].pCharacterAnim->blend)) {
        CameraController_SetCameraMode(pCameraController, CAMMODE_IN_HOLE, PlayerID,
                                       gPlayers[PlayerID].viewControllerID[0]);
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) == CHARANIM_REACTION) {
        if ((Character_IsAnimationPaused(gPlayers[PlayerID].pCharacterAnim) != 0
             || Character_IsAnimationDone(gPlayers[PlayerID].pCharacterAnim) != 0)
            && !GolfCamera_IsPostShotCamFinalCutDone(pCameraController)) {
            GolfCamera_CutToGolferDoneAnimatingCam(pCameraController, PlayerID);
        }
    }
    GM_DoPostShotInHoleUI(PlayerID);
}

// The hole has been given up: the camera stays where it is, and a view that was fading out comes back.
static void STATEFUNC_ConcededInit(int PlayerID) {
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    GolfCamera_AbortAllSpecialSwings(pCameraController, PlayerID);
    CameraController_SetCameraMode(pCameraController, CAMMODE_STILL, PlayerID,
                                   gPlayers[PlayerID].viewControllerID[0]);
    if (pCameraController->script.nFade == CAMFADE_OUT || pCameraController->script.nFade == CAMFADE_HOLD
        || pCameraController->script.nFade == CAMFADE_OUT_DONE) {
        CameraController_FadeIn(pCameraController, 0.25f, fadeColor);
    }
}

static void STATEFUNC_ConcededUpdate(int PlayerID) {
    GM_DoPostShotInHoleUI(PlayerID);
}

static void STATEFUNC_ConcededExit(int PlayerID) {
}

static void STATEFUNC_ShowYardageInit(int PlayerID) {
    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    Mem_cpy(&gPlayers[PlayerID].estimatedBall, &gPlayers[PlayerID].ball, sizeof(PhysicsBall_t));
    Emotion_UpdatePlayerEmotion(PlayerID);
    SitDev_QueueEvent(PlayerID, 0, SITDEV_EVENT_SHOT_OVER);
    gbShowYardageFirstFrame = 1;
}

// The ball lies still, but not in the hole. On the first frame the golfer starts to react; with no reaction
// to show, or one already playing, the post-shot camera starts at once. Otherwise that camera takes over once
// the reaction plays on its own, except in the lessons. When the reaction is over the camera cuts to the
// golfer. While the message after the shot is up, a human can take the shot back or watch it again, but not
// in split screen, and any button (on any pad for a CPU) moves the message on. After it the view fades out
// and the turn ends, with the ball put back in play after a penalty; a ball close enough for a gimme goes to
// the tap-in instead.
static void STATEFUNC_ShowYardageUpdate(int PlayerID) {
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);

    if (gbShowYardageFirstFrame != 0) {
        GolfCamera_SetPostShowPostShotAnimations(pCameraController, GM_ShowPostShotAnimation(PlayerID));
        if (CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) != CHARANIM_REACTION
            && CharacterState_GetTargetSKAState(gPlayers[PlayerID].pCharacterAnim) != CHARANIM_REACTION &&
            GolfCamera_ShowPostShotAnimations(pCameraController)) {
            CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_REACTION);
        } else {
            CameraController_SetCameraMode(pCameraController, CAMMODE_POST_SHOT, PlayerID,
                                           gPlayers[PlayerID].viewControllerID[0]);
        }
        SW_UpdateVibration(PlayerID);
        gbShowYardageFirstFrame = 0;
    }
    {
        f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};

        if (CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) == CHARANIM_REACTION
            && pCameraController->nCurCamera != CAMMODE_POST_SHOT && GM_GetModeType() != GM_Lessons_mode
            && !SKABlender_IsNotSingleSKA(&gPlayers[PlayerID].pCharacterAnim->blend)) {
            CameraController_SetCameraMode(pCameraController, CAMMODE_POST_SHOT, PlayerID,
                                           gPlayers[PlayerID].viewControllerID[0]);
        }
        if ((Character_IsAnimationPaused(gPlayers[PlayerID].pCharacterAnim) != 0
             || Character_IsAnimationDone(gPlayers[PlayerID].pCharacterAnim) != 0)
            && CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) == CHARANIM_REACTION
            && !GolfCamera_IsPostShotCamFinalCutDone(pCameraController)) {
            GolfCamera_CutToGolferDoneAnimatingCam(pCameraController, PlayerID);
        }
        if (GUI_CheckMessageQue()) return;
        if (!GUI_IsPostShotUIAnimating(PlayerID)) {
            if (CameraController_IsFadeOutDone(pCameraController)) {
                if (gPlayers[PlayerID].lastShotOB != 0) {
                    GM_ReplaceOOBBall(PlayerID);
                }
                GM_EndOfGolferTurn(PlayerID);
                return;
            }
            if (CameraController_IsFadeOn(pCameraController)) return;
            // a reaction about to end waits for that cut, unless this camera shot has been up for a second
            if (!GolfCamera_IsPostShotCamFinalCutDone(pCameraController)
                && CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim)
                           == CHARANIM_REACTION) {
                if (!(Character_GetAnimationTimeLeft(gPlayers[PlayerID].pCharacterAnim)
                              >= gpCamTuning->fFadeTime / 2.0f
                      || pCameraController->script.fScriptTime > 1.0f)) {
                    return;
                }
            }
            STATEFUNC_OnPostShotUIDone_Empty(PlayerID);
            STATEFUNC_OnPostShotUIDone2_Empty(PlayerID);
            STATEFUNC_OnPostShotUIDone3_Empty();
            if (GM_CanPlayerTapIn(PlayerID)) {
                GOLFERSTATE_Switch(GS_FADE_TO_TAP_IN, PlayerID);
            } else {
                CameraController_FadeOut(pCameraController, gpCamTuning->fFadeTime, fadeColor);
            }
            return;
        }
    }
    if (!PLR_IsAIPlayer(PlayerID) && gSession.nSplitScreen == 0) {
        if (gSession.bReplay == 0) {
            if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_MULLIGAN, 0)) {
                if (!GM_PlayerTakeMulligan(PlayerID)) return;
                GUI_HidePostShotUI(PlayerID);
                return;
            }
        }
        if (gReplayData.bShotSaved != 0) {
            if ((Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_REPLAY, 0))
                && gpGame->bAllowReplays != 0 &&
                !(gPlayers[PlayerID].replayFlags & REPLAYFLAG_TAP_IN) &&
                (s8)GOLFERSTATE_GetCurrentState(PlayerID) != GS_CONCEDED &&
                !GUI_IsAwardUIAnimating() &&
                !(gPlayers[PlayerID].pCharacterAnim->uCharFlags & CHARACTER_NOT_DRAWN)) {
                gbReplayFromShowYardage = 1;
                GUI_HidePostShotUI(PlayerID);
                REPLAY_Play(PlayerID);
                GOLFERSTATE_Switch(GS_REPLAY_SWING, PlayerID);
                return;
            }
        }
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ANY, 0)) {
            GUI_AdvancePostShotUI(PlayerID);
        }
    } else if (!PLR_IsAIPlayer(PlayerID)) {
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ANY, 0)) {
            GUI_AdvancePostShotUI(PlayerID);
        }
    } else if (Input_AnyPadPressed(Input_uiMap(INPUT_ANY, 0))) {
        GUI_AdvancePostShotUI(PlayerID);
    }
}

// The ball is moved clear of what it lies against, but not when the shot was taken back or is about to be
// replayed.
static void STATEFUNC_ShowYardageExit(int PlayerID) {
    if (gPlayers[PlayerID].usedMulligan == 0 && gbReplayFromShowYardage == 0) {
        GM_BumpBallForObstructions(PlayerID);
    }
    gbReplayFromShowYardage = 0;
}

// A gimme: the view fades out while the tap-in is worked out (STATEFUNC_FadeToTapInUpdate). It is planned as
// if the golfer already stood at the ball.
static void STATEFUNC_FadeToTapInInit(int PlayerID) {
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    f32 location[4];
    STATEFUNC_ShotStarted1_Empty(PlayerID);
    STATEFUNC_ShotStarted2_Empty(PlayerID);
    CameraController_FadeOut(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), 0.75f,
                             fadeColor);
    vec4flt_Copy3(gPlayers[PlayerID].Pos, location);
    vec4flt_Copy3(gPlayers[PlayerID].ball.location, gPlayers[PlayerID].Pos);
    AIBrain_InitialSetup(PlayerID, 0);
    vec4flt_Copy3(location, gPlayers[PlayerID].Pos);
    gPlayers[PlayerID].tapInCheat = 0;
    gPlayers[PlayerID].tapInFound = 0;
}

// While the view fades the tap-in is rehearsed from where the ball lies, for a human too, who counts as a CPU
// meanwhile. If it has been worked out by the end of the fade it is played, else the turn just ends.
static void STATEFUNC_FadeToTapInUpdate(int PlayerID) {
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    f32 location[4];

    Physics_SetSimFullCup(1);
    if (gPlayers[PlayerID].tapInFound == 0) {
        int controller = gPlayers[PlayerID].Controller;
        gPlayers[PlayerID].Controller = PLR_CONTROLLER_AI_e;
        vec4flt_Copy3(gPlayers[PlayerID].Pos, location);
        vec4flt_Copy3(gPlayers[PlayerID].ball.location, gPlayers[PlayerID].Pos);
        gPlayers[PlayerID].tapInFound = AIBrain_Think(PlayerID, NULL, 1, CPU_TOLERANCE);
        vec4flt_Copy3(location, gPlayers[PlayerID].Pos);
        gPlayers[PlayerID].Controller = controller;
    }
    if (CameraController_IsFadeDone(
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]))) {
        if (gPlayers[PlayerID].tapInFound != 0) {
            CameraController_HoldFadeColor(
                    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), fadeColor);
            GOLFERSTATE_Switch(GS_TAP_IN, PlayerID);
            gPlayers[PlayerID].tapInCheat = 1;
        } else {
            if (gPlayers[PlayerID].tapInCheat == 0) {
                GM_EndOfGolferTurn(PlayerID);
            }
            CameraController_HoldFadeColor(
                    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), fadeColor);
        }
    }
    Physics_SetSimFullCup(0);
}

static void STATEFUNC_FadeToTapInExit(int PlayerID) {
}

static void STATEFUNC_TapInInit(int PlayerID) {
    GM_MovePlayerToBall(PlayerID);
    CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_TAP_IN);
    STATEFUNC_ClearReactionClip(gPlayers[PlayerID].pCharacterAnim);
    STATEFUNC_ClearTapInClip(gPlayers[PlayerID].pCharacterAnim);
    Character_SelectGameClub(gPlayers[PlayerID].pCharacterAnim, gPlayers[PlayerID].club);
    Character_SelectGameShotType(gPlayers[PlayerID].pCharacterAnim, gPlayers[PlayerID].type);
    Character_AlignShotWithTarget(PlayerID, 1, 1);
    gPlayers[PlayerID].replayFlags |= REPLAYFLAG_TAP_IN;
    gPlayers[PlayerID].distanceToPin = GameAnalysis_GetCurrentDistanceToPin(PlayerID);
    GUI_HideAllHelpTips();
    ViewController_GetIndexedViewController(gPlayers[PlayerID].viewControllerID[0])->bFlagOut = 1;
}

// The tap-in is played for the player. Once its animation runs the view fades in on the swing's camera, and
// the ball is hit when the club reaches it, or at once if the clip doesn't say when that is. The player
// counts as a CPU for the hit, and so doesn't mishit.
static void STATEFUNC_TapInUpdate(int PlayerID) {
    int         controller;
    f32         fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    TCharacter* pCharacter = gPlayers[PlayerID].pCharacterAnim;

    if (CharacterState_GetCurrentSKAState(pCharacter) != CHARANIM_TAP_IN) return;
    if (pCameraController->nCurCamera != CAMMODE_SWING) {
        CameraController_SetCameraMode(pCameraController, CAMMODE_SWING, PlayerID,
                                       gPlayers[PlayerID].viewControllerID[0]);
        CameraController_FadeIn(pCameraController, 0.75f, fadeColor);
    }
    if (pCameraController->script.nFade == CAMFADE_OUT) return;
    if (pCameraController->script.nFade == CAMFADE_OUT_DONE) return;
    if (pCameraController->script.nFade == CAMFADE_HOLD) return;
    if (Character_IsTagValid(pCharacter, SKATAG_BALL_HIT)) {
        if (!Character_CheckTag(pCharacter, SKATAG_BALL_HIT)) return;
        Character_ResetTag(pCharacter, SKATAG_BALL_HIT);
        controller = gPlayers[PlayerID].Controller;
        gPlayers[PlayerID].Controller = PLR_CONTROLLER_AI_e;
        SW_vImpact(PlayerID);
        gPlayers[PlayerID].Controller = controller;
        Gaud_SwingBallHit((u8)PlayerID);
        REPLAY_ResetController(PlayerID, controller);
        GOLFERSTATE_Switch(GS_SIMULATE, PlayerID);
    } else {
        controller = gPlayers[PlayerID].Controller;
        gPlayers[PlayerID].Controller = PLR_CONTROLLER_AI_e;
        SW_vImpact(PlayerID);
        gPlayers[PlayerID].Controller = controller;
        Gaud_SwingBallHit((u8)PlayerID);
        REPLAY_ResetController(PlayerID, controller);
        GOLFERSTATE_Switch(GS_SIMULATE, PlayerID);
    }
}

static void STATEFUNC_TapInExit(int PlayerID) {
}

static void STATEFUNC_FadeToRemoveBallInit(int PlayerID) {
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    CameraController_FadeOut(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), 0.5f,
                             fadeColor);
}

static void STATEFUNC_FadeToRemoveBallUpdate(int PlayerID) {
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    if (CameraController_IsFadeDone(
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]))) {
        CameraController_HoldFadeColor(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), fadeColor);
        GOLFERSTATE_Switch(GS_REMOVE_BALL, PlayerID);
    }
}

static void STATEFUNC_FadeToRemoveBallExit(int PlayerID) {
}

// The golfer and the ball are put at the pin, where the golfer takes the ball out of the cup.
static void STATEFUNC_RemoveBallInit(int PlayerID) {
    PhysicsBall_t* pBall = &gPlayers[PlayerID].ball;
    PhysicsBall_t* pEstimatedBall = &gPlayers[PlayerID].estimatedBall;
    int   nPinSet;
    TGD_TerrainInfo* pTerrainData;
    Mem_cpy(pEstimatedBall, pBall, sizeof(PhysicsBall_t));
    Emotion_UpdatePlayerEmotion(PlayerID);
    nPinSet = Game_CurrentPinSet();
    pTerrainData = Ter_GetTGD();
    if (pTerrainData != NULL) {
        Character_SetPosition(gPlayers[PlayerID].pCharacterAnim, &pTerrainData->pin[nPinSet].x, 1);
        Physics_DropBall(pBall, &pTerrainData->pin[nPinSet].x);
        gPlayers[PlayerID].ball.lie = LIE_INCUP_e;
        vec4flt_Copy3(pBall->location, pEstimatedBall->location);
    }
    CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_REMOVE_BALL);
}

// The golfer takes the ball out of the cup and throws it. The view fades in on the in-hole camera once the
// animation runs. A clip that moves the ball's own bone carries the ball with it, above the ground. With any
// other the ball is in the golfer's fingers from SKATAG_BALL_PICKED_UP to SKATAG_BALL_RELEASED, and then
// flies off the way the hand was moving, at half its speed. estimatedBall is the thrown ball, which the
// player's own follows.
static void STATEFUNC_RemoveBallUpdate(int PlayerID) {
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    f32   fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    PhysicsBall_t* ball;
    f32   vDir[4];
    f32   vPos[4];
    f32   fGround, fSpeed;

    if (CharacterState_GetCurrentSKAState(gPlayers[PlayerID].pCharacterAnim) == CHARANIM_REMOVE_BALL
        && pCameraController->nCurCamera != CAMMODE_IN_HOLE) {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_IN_HOLE,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
        CameraController_FadeIn(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                0.75f, fadeColor);
    }
    if (Character_IsHoldingBall(gPlayers[PlayerID].pCharacterAnim)) {
        ball = &gPlayers[PlayerID].ball;
        vec4flt_Copy3(gPlayers[PlayerID].pCharacterAnim->pSkeleton->pMatrices[SKEL_GetBoneIDIndex(
                              gPlayers[PlayerID].pCharacterAnim->pSkeleton, SKEL_BONE_GBALL1)][3],
                      gPlayers[PlayerID].ball.location);
        vec4flt_Copy3(ball->location, vPos);
        vPos[1] += 30.0f;
        fGround = Ter_GetSupportingGroundHeight(Ter_GetTGD(), vPos);
        if (!(fGround < TER_MIN_GROUND_HEIGHT)) {
            if (gPlayers[PlayerID].ball.location[1] - gRealBallRadiusInches / 36.0f < fGround) {
                gPlayers[PlayerID].ball.location[1] = fGround + gRealBallRadiusInches / 36.0f;
            }
        }
    } else if (gSession.fFrameTime > 0.0f) {
        if (Character_IsTagValid(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_PICKED_UP)
            && Character_CheckTag(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_PICKED_UP)) {
            Player* pPlayer = &gPlayers[PlayerID];
            PhysicsBall_t* pBall = &pPlayer->ball;
            f32* pPrevPos = pPlayer->ball.lastLocation;
            vec4flt_Copy3(pBall->location, pPrevPos);
            Character_GetBallOnFingerPosition(gPlayers[PlayerID].pCharacterAnim, pBall->location);
            if (Character_CheckTag(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_RELEASED)) {
                f32 fPickedUpTime = Character_GetTagTime(gPlayers[PlayerID].pCharacterAnim,
                                                         SKATAG_BALL_PICKED_UP);
                if (Character_GetTagTime(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_RELEASED)
                    > fPickedUpTime) {
                    LLMath_Subtract3(pBall->location, pPrevPos, vDir);
                    fSpeed = (f32)Math_Sqrt(LLMath_LengthSquared3(vDir));
                    if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
                        LLMath_Normalize3(vDir, vDir);
                    }
                    // from yards a frame to miles an hour
                    fSpeed = 60.0f * (60.0f * (FRAME_RATE * (fSpeed / 1760.0f)));
                    fSpeed = fSpeed / 2.0f;
                    Character_ResetTag(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_PICKED_UP);
                    gPlayers[PlayerID].estimatedBall.bHoled = 0;
                    Physics_ThrowBall(&pPlayer->estimatedBall, fSpeed, vDir, pBall->location);
                }
            }
        }
        if (Character_IsTagValid(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_RELEASED)
            && Character_CheckTag(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_RELEASED)) {
            f32 fPickedUpTime = Character_GetTagTime(gPlayers[PlayerID].pCharacterAnim,
                                                     SKATAG_BALL_PICKED_UP);
            if (Character_GetTagTime(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_RELEASED)
                > fPickedUpTime) {
                s32 nState = gPlayers[PlayerID].estimatedBall.state;
                if (nState != PHYSICS_BALLSTATE_BallWaiting_e && nState != PHYSICS_BALLSTATE_BallOutOfBounds_e
                    && nState != PHYSICS_BALLSTATE_BallDead_e) {
                    Player* pPlayer;
                    PhysicsBall_t* pThrownBall;
                    Physics_SetSimulating(1);
                    pPlayer = &gPlayers[PlayerID];
                    pThrownBall = &pPlayer->estimatedBall;
                    Physics_Simulate(pThrownBall, BALL_STEP_SIMU_TICKS);
                    vec4flt_Copy3(pThrownBall->location, pPlayer->ball.location);
                    Physics_SetSimulating(0);
                }
            }
        }
    }
    GM_DoPostShotInHoleUI(PlayerID);
}

static void STATEFUNC_RemoveBallExit(int PlayerID) {
    CameraController_t* pCameraController =
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    f32   fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    Mem_cpy(&gPlayers[PlayerID].estimatedBall, &gPlayers[PlayerID].ball, sizeof(PhysicsBall_t));
    if (pCameraController->script.nFade == CAMFADE_HOLD) {
        CameraController_FadeIn(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                0.75f, fadeColor);
    }
}

// The player waits for the next turn. A view that still shows this player keeps still.
static void STATEFUNC_WaitInit(int PlayerID) {
    if (ViewController_GetActivePlayerNumber(gPlayers[PlayerID].viewControllerID[0]) == PlayerID) {
        CameraController_SetCameraMode(
                ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), CAMMODE_STILL,
                PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    }
    Emotion_UpdatePlayerEmotion(PlayerID);
}

static void STATEFUNC_WaitUpdate(int PlayerID) {
    CameraController_IsFadeOn(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]));
}

// A hole starts with the flyover, in this player's view, which fills the screen while the others are off. The
// golfer goes to the ball and the shot is planned.
static void STATEFUNC_InitialFlyByInit(int PlayerID) {
    f32 fadeColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    int i, j;

    EVENT_Trigger(PlayerID, kEventID_FlyByEvent, 0, -1);
    ViewController_TurnOnViewController(gPlayers[PlayerID].viewControllerID[0], 1);
    CameraController_SetCameraMode(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMMODE_FLY_BY, PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    CameraController_FadeIn(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]), 0.5f,
                            fadeColor);
    GolfCamera_SetCameraMatrixMode(0);
    ViewController_SaveViewportRect(gPlayers[PlayerID].viewControllerID[0]);
    VM_vSetViewportRect(RC_spGetRenderCtxViewport(
                                ViewController_GetRenderContext(gPlayers[PlayerID].viewControllerID[0])),
                        0.0f, 0.0f, 1.0f, 1.0f);
    for (i = 0; i < gNumPlayersSetUp; i++) {
        for (j = 0; j < PLAYER_NUM_VIEWS; j++) {
            if (gPlayers[i].viewControllerID[j] != gPlayers[PlayerID].viewControllerID[0]) {
                ViewController_TurnOnViewController(gPlayers[i].viewControllerID[j], 0);
            }
        }
    }
    for (j = 0; j < PLAYER_NUM_VIEWS; j++) {
        ViewController_SetActivePlayerNumber(gPlayers[PlayerID].viewControllerID[j], PlayerID);
    }
    DF_TurnOff(PlayerID);
    GM_MovePlayerToBall(PlayerID);
    AIBrain_InitialSetup(PlayerID, 1);
    Character_PrepareForRendering(PlayerID);
    Character_AlignShotWithTarget(PlayerID, 1, 1);
    CharacterState_ResetSKAState(gPlayers[PlayerID].pCharacterAnim);
    CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_PRESHOT);
    Ter_StartCrowdCheerAnimation(1.0f, 12.0f, 0.1f);
    GameEffects_ResetGameEffectSettings();
    for (i = 0; i < gNumPlayersSetUp; i++) {
        ViewController_GetIndexedViewController(gPlayers[i].viewControllerID[0])->bFlagOut = 0;
    }
}

// The flyover is over when its camera is done or cameras are skipped, or at a button on any pad, except in
// the lessons. In the demo a button ends the whole round instead.
static void STATEFUNC_InitialFlyByUpdate(int PlayerID) {
    u8 skipIt = 0;
    if (gSession.bDemo == 0 || !Input_AnyPadPressed(0)) {
        if (gSession.options.bSkipCameras) {
            skipIt = 1;
        } else if (CameraController_IsFlybyDone(
                       ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]))) {
            skipIt = 1;
        } else if (!Lessons_IsRunning()) {
            if (Input_AnyPadPressed(Input_uiMap(INPUT_ANY, 0)) || STATEFUNC_IsFlyBySkipRequested()) {
                if (STATEFUNC_CanSkipFlyBy(PlayerID)) {
                    skipIt = 1;
                    STATEFUNC_NotifySkipOrQuit_Empty(0);
                    Gaud_StopComment();
                } else if (STATEFUNC_CanNotifyFlyBySkip()) {
                    STATEFUNC_NotifySkipOrQuit_Empty(0);
                }
            }
        }
    }
    if (skipIt) {
        GOLFERSTATE_Pop(PlayerID);
    }
}

// Every player's view comes on again, and the flyover's fade goes on in all of them.
static void STATEFUNC_InitialFlyByExit(int PlayerID) {
    int   i;
    CameraController_t* pFlyByView;
    CameraController_t* pView;
    ViewController_RestoreViewportRect(gPlayers[PlayerID].viewControllerID[0]);
    pFlyByView = ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]);
    for (i = 0; i < gNumPlayersSetUp; i++) {
        pView = ViewController_GetCameraControl(gPlayers[i].viewControllerID[0]);
        ViewController_TurnOnViewController(gPlayers[i].viewControllerID[0], 1);
        pView->script.nFade = pFlyByView->script.nFade;
        pView->script.fFadeLength = pFlyByView->script.fFadeLength;
        LLMath_CopyVec(pFlyByView->script.vFadeColor, pView->script.vFadeColor);
        pView->script.fFadeTime = pFlyByView->script.fFadeTime;
    }
    gpGame->pfnInitialFlyByDone(PlayerID);
}

// The flyover again, asked for while setting up a shot. Each of the player's views (once, if both are the
// same) remembers the camera to go back to. The HUD is hidden, and a GameBreaker pauses.
static void STATEFUNC_MidHoleFlyByInit(int PlayerID) {
    CameraController_t* cam;
    int   i, j;
    u8    bShared;
    EVENT_Trigger(PlayerID, kEventID_FlyByEvent, 0, -1);
    for (i = 0; i < PLAYER_NUM_VIEWS; i++) {
        cam = ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[i]);
        bShared = 0;
        for (j = 0; j < i; j++) {
            if (cam == ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[j])) {
                bShared = 1;
            }
        }
        if (!bShared) {
            cam->nSavedCamera = cam->nCurCamera;
            CameraController_SetCameraMode(
                    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[i]), CAMMODE_FLY_BY,
                    PlayerID, gPlayers[PlayerID].viewControllerID[i]);
        }
    }
    GolfCamera_SetCameraMatrixMode(0);
    GUI_ToggleUI(PlayerID, 0);
    DF_TurnOff(PlayerID);
    GameEffects_Pause(1);
}

// It is over when its camera is done or cameras are skipped, or at a button. Only a human can ask for it, so
// the test for a CPU never runs. The lessons have no such flyover.
static void STATEFUNC_MidHoleFlyByUpdate(int PlayerID) {
    u8 skipIt = 0;
    if (gSession.options.bSkipCameras) {
        skipIt = 1;
    } else if (Lessons_IsRunning()) {
        return;
    }
    if (CameraController_IsFlybyDone(
            ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]))) {
        skipIt = 1;
    } else if (!PLR_IsAIPlayer(PlayerID)) {
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_ANY, 0)) {
            skipIt = 1;
            Gaud_StopComment();
        }
    } else if (Input_AnyPadPressed(Input_uiMap(INPUT_ANY, 0))) {
        skipIt = 1;
        Gaud_StopComment();
    }
    if (skipIt) {
        GOLFERSTATE_Pop(PlayerID);
    }
}

static void STATEFUNC_MidHoleFlyByExit(int PlayerID) {
    CameraController_t* cam;
    int   i, j;
    u8    bShared;
    for (i = 0; i < PLAYER_NUM_VIEWS; i++) {
        cam = ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[i]);
        bShared = 0;
        for (j = 0; j < i; j++) {
            if (cam == ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[j])) {
                bShared = 1;
            }
        }
        if (!bShared) {
            CameraController_SetCameraMode(
                    ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[i]),
                    cam->nSavedCamera, PlayerID, gPlayers[PlayerID].viewControllerID[i]);
        }
    }
    GUI_ToggleUI(PlayerID, 1);
    GameEffects_Pause(0);
}

// In practice the player picks the spot to play the ball from, starting at where it lies. The golfer goes
// there, to the ground just above the ball if that is within a quarter of a yard, else to the ground below.
// The flagstick is put back unless every player who shares the view is on the green, on the fringe or holed
// out.
static void STATEFUNC_PlaceBallInit(int PlayerID) {
    f32 pos[4];
    f32 fSupportingGroundHeight, fCoveringGroundHeight;
    int i;
    TGD_TerrainInfo* pTID;

    gSession.bReplay = 0;
    vec4flt_Copy3(gPlayers[PlayerID].ball.location, gPlayers[PlayerID].Pos);
    pTID = Ter_GetTGD();
    if (pTID != NULL) {
        f32 h;
        Ter_GetEnclosingGroundHeight(pTID, gPlayers[PlayerID].Pos, &fSupportingGroundHeight,
                                     &fCoveringGroundHeight);
        h = fCoveringGroundHeight;
        if (TER_NO_GROUND == fCoveringGroundHeight
            || fCoveringGroundHeight > 0.25f + gPlayers[PlayerID].Pos[1]) {
            h = fSupportingGroundHeight;
            if (TER_NO_GROUND == fSupportingGroundHeight) {
                h = gPlayers[PlayerID].Pos[1];
            }
        }
        gPlayers[PlayerID].Pos[1] = h;
    }
    AIBrain_InitialSetup(PlayerID, 1);
    gPlayers[PlayerID].timer = 0.0f;
    Character_AlignShotWithTarget(PlayerID, 1, 1);
    CharacterState_ResetSKAState(gPlayers[PlayerID].pCharacterAnim);
    GameEffects_ResetGameEffectSettings();
    GM_ClearShotBonusStats(PlayerID);
    PlaceBall_ResetMomentums(PlayerID);
    Emotion_UpdatePlayerEmotion(PlayerID);
    ViewController_GetIndexedViewController(gPlayers[PlayerID].viewControllerID[0])->bFlagOut = 1;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (gPlayers[i].playercut == 0
            && gPlayers[i].viewControllerID[0] == gPlayers[PlayerID].viewControllerID[0]
            && gPlayers[i].ball.lie != LIE_FRINGE_e && gPlayers[i].ball.lie != LIE_GREEN_e
            && gPlayers[i].ball.lie != LIE_INCUP_e) {
            ViewController_GetIndexedViewController(gPlayers[PlayerID].viewControllerID[0])->bFlagOut = 0;
        }
    }
    DF_TurnOff(PlayerID);
    CameraController_SetCameraMode(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMMODE_PLACE_BALL, PlayerID, gPlayers[PlayerID].viewControllerID[0]);
    LLMath_CopyVec(gPlayers[PlayerID].Pos, pos);
    PlaceBall_Set(PlayerID, pos);
    PlaceBall_SetupTarget(PlayerID);
    SW_vClearBoosts(PlayerID);
}

// The drop button puts the ball down at the placement point, if it can lie there, and the golfer gets ready
// for the shot. Until then the sticks and the buttons move the point, and the mulligan button takes the last
// shot back, unless the ball is on the tee.
static void STATEFUNC_PlaceBallUpdate(int PlayerID) {
    if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_DROP_BALL, 0)) {
        PhysicsBall_t* pBall;
        Player* pPlayer = &gPlayers[PlayerID];
        if (pPlayer->BPtargetFlags & BPTARGET_CAN_PLACE) {
            pBall = &pPlayer->ball;
            if (Physics_DropBall(pBall, pPlayer->BPtargetPos)) {
                if (gSurfaceTypes[gPlayers[PlayerID].ball.surfaceID].lieID == SURFCLASS_TEE_e) {
                    Physics_InitBall(pBall, pBall->location, PlayerID);
                }
                LLMath_CopyVec(pBall->location, pPlayer->Pos);
                GOLFERSTATE_Switch(GS_PRE_SHOT, PlayerID);
            }
        }
    } else {
        GameModePractice_ReadPlaceBallSticks(PlayerID);
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_PLACE_BALL_LEFT, 1)) {
            EVENT_Trigger(PlayerID, kEventID_PlaceBallRotateLeft, 0, -1);
        } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller)
                   & Input_uiMap(INPUT_PLACE_BALL_RIGHT, 1)) {
            EVENT_Trigger(PlayerID, kEventID_PlaceBallRotateRight, 0, -1);
        }
        if (Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_PLACE_BALL_FORWARD, 1)) {
            EVENT_Trigger(PlayerID, kEventID_PlaceBallMoveTargetForward, 0, -1);
        } else if (Input_ReadControlPad(gPlayers[PlayerID].Controller)
                   & Input_uiMap(INPUT_PLACE_BALL_BACK, 1)) {
            EVENT_Trigger(PlayerID, kEventID_PlaceBallMoveTargetBack, 0, -1);
        }
        if ((Input_ReadControlPad(gPlayers[PlayerID].Controller) & Input_uiMap(INPUT_MULLIGAN, 0))
            && gPlayers[PlayerID].ball.lie != LIE_TEE_e && GM_PlayerTakeMulligan(PlayerID)) {
            Character_PrepareForRendering(PlayerID);
            TARGET_SetupTarget(PlayerID);
        }
    }
    PlaceBall_UpdateMomentums(PlayerID, 1.0f);
}

static void STATEFUNC_PlaceBallExit(int PlayerID) {
    GUI_ShowToggleFullScreenUI(1);
}

static void STATEFUNC_ShotStarted2_Empty(int PlayerID) {
}

static void STATEFUNC_ShotStarted1_Empty(int PlayerID) {
}

static void STATEFUNC_SwingStarted_Empty(int PlayerID) {
}

static void STATEFUNC_BallHit_Empty(int PlayerID) {
}

void STATEFUNC_OnPostShotUIDone3_Empty(void) {
}

void STATEFUNC_OnPostShotUIDone2_Empty(int PlayerID) {
}

void STATEFUNC_OnPostShotUIDone_Empty(int PlayerID) {
}

// Whether the press of a player who may not skip the hole's flyover is passed on. Never asked, as every
// player may.
static u8 STATEFUNC_CanNotifyFlyBySkip(void) {
    return 1;
}

// Does nothing. Called with 0 when a button is pressed during the hole flyover. The call with 6, for a
// player who leaves an online round, never runs: there is no online play.
void STATEFUNC_NotifySkipOrQuit_Empty(int nReason) {
}

// Whether the player may skip the hole's flyover: always.
static u8 STATEFUNC_CanSkipFlyBy(int PlayerID) {
    return 1;
}

// Whether the hole's flyover is to be skipped though no button is pressed: never.
static u8 STATEFUNC_IsFlyBySkipRequested(void) {
    return 0;
}

// Marks a tag of the character's clip as not set, so that Character_CheckTag no longer finds it.
int Character_ResetTag(TCharacter* pChar, u64 tag) {
    pChar->aTags[(int)tag].bSet = 0;
    return 0;
}

// Whether the clip has reached a tag: the tag is set and the animation is at or past its time.
int Character_CheckTag(TCharacter* pChar, u64 tag) {
    if (pChar->aTags[(int)tag].bSet != 0 && pChar->anim.fTime >= pChar->aTags[(int)tag].fTime) {
        return 1;
    }
    return 0;
}

// Forgets the character's tap-in clip, so the next tap-in picks one again.
static void STATEFUNC_ClearTapInClip(TCharacter* pChar) {
    if (pChar != NULL) {
        pChar->pTapInClip = NULL;
    }
}

// Forgets the character's reaction clip, so the next reaction picks one again.
static void STATEFUNC_ClearReactionClip(TCharacter* pChar) {
    if (pChar != NULL) {
        pChar->pReactionClip = NULL;
    }
}

int Character_IsAnimationDone(TCharacter* pChar) {
    return pChar->anim.uFlags & SKATIME_AT_END;
}

int Character_IsAnimationPaused(TCharacter* pChar) {
    return pChar->anim.uFlags & SKATIME_HELD;
}

// How far the animation still has to run.
f32 Character_GetAnimationTimeLeft(TCharacter* pChar) {
    return pChar->anim.fEnd - pChar->anim.fTime;
}

void GUI_UpdateShotUIData(void) {
    GameMsg_Send(GAMEMSG_UPDATE_SHOT);
}

void GUI_UpdateLieUIData(void) {
    GameMsg_Send(GAMEMSG_UPDATE_LIE);
}

void GUI_ToggleTargetInfo(int screen, u8 show) {
    GameMsg_Send2Ints(GAMEMSG_TOGGLE_TARGET_INFO, screen, show);
}

// Tells a player's HUD (Player.nUISlot) that the shot was set up, or its club or kind changed; sent in split
// screen and by speed golf's countdown, always with 1.
void GUI_UpdateSplitScreenShot(int nSlot, u8 bUpdate) {
    GameMsg_Send2Ints(GAMEMSG_SPLIT_SCREEN_SHOT, nSlot, bUpdate);
}

void GUI_ShowReplayLogo(u8 show) {
    GameMsg_SendInt(GAMEMSG_REPLAY_LOGO, show);
}

void GUI_HidePostShotUI(int PlayerID) {
    GameMsg_SendInt(GAMEMSG_HIDE_POST_SHOT, PlayerID + 1);
}

void GameMsg_Send2Ints(int nMsg, int nValue1, int nValue2) {
    GameMsg_Send2(nMsg, 0, &nValue1, &nValue2);
}

void GameMsg_SendInt(int nMsg, int nValue) {
    GameMsg_Send1(nMsg, 0, &nValue);
}

static void STATEFUNC_StopBallParticles(void) {
    FstPart_StopPoolEmitters();
}

static void CameraController_SetDelayCounter(CameraController_t* pCameraController, int bOn) {
    pCameraController->bDelayCounterOn = bOn;
}

static void CameraController_vResetDelayCounter(CameraController_t* pCameraController) {
    pCameraController->fDelayCounter = 0.0f;
}

static f32 CameraController_fGetDelayCounter(CameraController_t* pCameraController) {
    return pCameraController->fDelayCounter;
}

static u8 CameraController_bIsDelayCounterOn(CameraController_t* pCameraController) {
    return pCameraController->bDelayCounterOn;
}

// dest becomes src1 - src2 (x, y and z).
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
