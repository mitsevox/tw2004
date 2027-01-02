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

// ---- golfer states: the small ones----------------------------------------------------------------
// sGolferStateEngineTable is a table of 27 (enter, update, exit) callbacks; the current state is the
// top of the player's GolferStack (gGolferStacks). Most of these drive the camera, HUD and events
// around the swing.


u8            lbl_80281E13;
u8            lbl_80281E12;
u8            lbl_80281E11;
u8            lbl_80281E10;

static void STATEFUNC_ClearTapInClip(Character* pChar);
static void STATEFUNC_ClearReactionClip(Character* pChar);
static void  fn_80062B64(int nPlayer);
static void  fn_80062B60(int nPlayer);
static u8    fn_80062B90(void);
static u8    fn_80062B88(int nPlayer);
static u8    fn_80062B7C(void);
static void  fn_80062D98(void);
static void  fn_80062DDC(f32* pA, f32* pB, f32* pOut);  // a - b
static void  fn_80062B68(int nPlayer);
static void  fn_80062B6C(int nPlayer);
static void  CameraController_SetDelayCounter(CameraController_t* pView, int bOn);
static void  CameraController_vResetDelayCounter(CameraController_t* pView);
static f32   CameraController_fGetDelayCounter(CameraController_t* pView);
static u8    CameraController_bIsDelayCounterOn(CameraController_t* pView);

#define CPU_TOLERANCE (0.05f * 0.05f)       // 0.05 yd squared: land within 1.8 in of the target

static void  STATEFUNC_PreShotInit(int nPlayer);
static void  STATEFUNC_PreShotUpdate(int nPlayer);
static void  STATEFUNC_PreShotExit(int nPlayer);
static void  STATEFUNC_ShotSetupInit(int nPlayer);
static void  STATEFUNC_ShotSetupUpdate(int nPlayer);
static void  STATEFUNC_ShotSetupExit(int nPlayer);
static void  STATEFUNC_ZoomInit(int nPlayer);
static void  STATEFUNC_ZoomUpdate(int nPlayer);
static void  STATEFUNC_ZoomExit(int nPlayer);
static void  STATEFUNC_ElevatorInit(int nPlayer);
static void  STATEFUNC_ElevatorUpdate(int nPlayer);
static void  STATEFUNC_ElevatorExit(int nPlayer);
static void  STATEFUNC_GreenInit(int nPlayer);
static void  STATEFUNC_GreenUpdate(int nPlayer);
static void  STATEFUNC_GreenExit(int nPlayer);
static void  STATEFUNC_GreenWatchRollInit(int nPlayer);
static void  STATEFUNC_GreenWatchRollUpdate(int nPlayer);
static void  STATEFUNC_GreenWatchRollExit(int nPlayer);
static void  STATEFUNC_GreenReversePuttInit(int nPlayer);
static void  STATEFUNC_GreenReversePuttUpdate(int nPlayer);
static void  STATEFUNC_GreenReversePuttExit(int nPlayer);
static void  STATEFUNC_KneeCamInit(int nPlayer);
static void  STATEFUNC_KneeCamUpdate(int nPlayer);
static void  STATEFUNC_KneeCamExit(int nPlayer);
static void  STATEFUNC_GreenMorphInit(int nPlayer);
static void  STATEFUNC_GreenMorphUpdate(int nPlayer);
static void  STATEFUNC_GreenMorphExit(int nPlayer);
static void  STATEFUNC_SwingInit(int nPlayer);
static void  STATEFUNC_SwingUpdate(int nPlayer);
static void  STATEFUNC_SwingExit(int nPlayer);
static void  STATEFUNC_ReplaySwingInit(int nPlayer);
static void  STATEFUNC_ReplaySwingUpdate(int nPlayer);
static void  STATEFUNC_ReplaySwingExit(int nPlayer);
static void  STATEFUNC_InTheHoleInit(int nPlayer);
static void  STATEFUNC_InTheHoleUpdate(int nPlayer);
static void  STATEFUNC_ShowYardageInit(int nPlayer);
static void  STATEFUNC_ShowYardageUpdate(int nPlayer);
static void  STATEFUNC_ShowYardageExit(int nPlayer);
static void  STATEFUNC_FadeToTapInInit(int nPlayer);
static void  STATEFUNC_FadeToTapInUpdate(int nPlayer);
static void  STATEFUNC_FadeToTapInExit(int nPlayer);
static void  STATEFUNC_TapInInit(int nPlayer);
static void  STATEFUNC_TapInUpdate(int nPlayer);
static void  STATEFUNC_TapInExit(int nPlayer);
static void  STATEFUNC_FadeToRemoveBallInit(int nPlayer);
static void  STATEFUNC_FadeToRemoveBallUpdate(int nPlayer);
static void  STATEFUNC_FadeToRemoveBallExit(int nPlayer);
static void  STATEFUNC_RemoveBallInit(int nPlayer);
static void  STATEFUNC_RemoveBallUpdate(int nPlayer);
static void  STATEFUNC_RemoveBallExit(int nPlayer);
static void  STATEFUNC_WaitInit(int nPlayer);
static void  STATEFUNC_WaitUpdate(int nPlayer);
static void  STATEFUNC_InitialFlyByInit(int nPlayer);
static void  STATEFUNC_InitialFlyByUpdate(int nPlayer);
static void  STATEFUNC_InitialFlyByExit(int nPlayer);
static void  STATEFUNC_MidHoleFlyByInit(int nPlayer);
static void  STATEFUNC_MidHoleFlyByUpdate(int nPlayer);
static void  STATEFUNC_MidHoleFlyByExit(int nPlayer);
static void  STATEFUNC_PlaceBallInit(int nPlayer);
static void  STATEFUNC_PlaceBallUpdate(int nPlayer);
static void  STATEFUNC_PlaceBallExit(int nPlayer);
static void  STATEFUNC_ConcededInit(int nPlayer);
static void  STATEFUNC_ConcededUpdate(int nPlayer);
static void  STATEFUNC_ConcededExit(int nPlayer);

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

// fake match: stands in for a function the original linker stripped. The file's .sdata2 pool
// starts with 1.0f, before the 0.0f STATEFUNC_PreShotInit uses first; its body is
// unknown.
static f32 stateFunc_StrippedFn(f32 x) {
    return x + 1.0f;
}

// State 1 begins: addressing the ball. CAMMODE_STILL and the game's 0x20C hook; a fresh
// AIBrain_InitialSetup when the game asks (gpGame+0x276, and it ends any replay); the glove comes off
// for a putt; both views attached; the ball teed up on the tee and kept as it lies; distanceToPin stored;
// kEventID_PlayerEmotionUpdated and kEventID_BeginTurn; GUI_ToggleUI(n, 1) for a CPU outside game type 8; and
// if GM_DoPreshotAnimation says so, the pre-shot animation - 10 with a low-IQ penalty away from the
// tee (unless Lessons_IsRunning()), else 1 - and CAMMODE_PRE_SHOT.
static void STATEFUNC_PreShotInit(int nPlayer) {
    PhysicsBall_t* pBall;
    int   nView, k;

    CameraController_ResetCameraState(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]));
    nView = gPlayers[nPlayer].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_STILL, nPlayer, nView);
    gpGame->pfnPreShotInit(nPlayer);
    fn_80062B64(nPlayer);
    fn_80062B60(nPlayer);
    GM_MovePlayerToBall(nPlayer);
    if (gpGame->bAIPreshotSetup != 0) {
        gSession.bReplay = 0;
        AIBrain_InitialSetup(nPlayer, 1);
    }
    if (gPlayers[nPlayer].club == CLUB_PUTTER_e) {
        SkinPart_ChooseBodyPartVariantByName(gPlayers[nPlayer].pCharacterAnim, "Glove", "GloveOff");
    } else {
        SkinPart_ChooseBodyPartVariantByName(gPlayers[nPlayer].pCharacterAnim, "Glove", "GloveOn");
    }
    gPlayers[nPlayer].timer = 0.0f;
    for (k = 0; k < 2; k++) {
        ViewController_SetActivePlayerNumber(gPlayers[nPlayer].viewControllerID[k], nPlayer);
    }
    EVENT_Trigger(nPlayer, kEventID_PlayerEmotionUpdated, 0, -1);
    Character_PrepareForRendering(nPlayer);
    Character_AlignShotWithTarget(nPlayer, 1, 1);
    if (gpGame->bCharacterPreshotReset != 0) {
        CharacterState_ResetSKAState(gPlayers[nPlayer].pCharacterAnim);
    }
    GameEffects_ResetGameEffectSettings();
    GM_ClearShotBonusStats(nPlayer);
    TARGET_ResetMomentums(nPlayer);
    CharacterState_ResetMorphState(gPlayers[nPlayer].pCharacterAnim, 1);
    Emotion_UpdatePlayerEmotion(nPlayer);
    if (gPlayers[nPlayer].pCharacterAnim->nMorphTargetState == CHARMORPH_NONE) {
        CharacterState_SetMorphState(gPlayers[nPlayer].pCharacterAnim, CHARMORPH_RANDOM_0);
    }
    DF_TurnOff(nPlayer);
    SW_vClearBoosts(nPlayer);
    BreakLine_Reset(gPlayers[nPlayer].viewControllerID[0]);
    GR_ResetGreenGrid(gPlayers[nPlayer].viewControllerID[0]);
    if (gPlayers[nPlayer].ball.lie == 0) {
        DynObj_TeeAdd(gPlayers[nPlayer].ball.location, nPlayer, 1);
    }
    ViewController_GetIndexedViewController(gPlayers[nPlayer].viewControllerID[0])->bFlagOut = 1;
    if (gPlayers[nPlayer].ball.lie != 10 && gPlayers[nPlayer].ball.lie != LIE_GREEN_e &&
        gPlayers[nPlayer].ball.lie != LIE_INCUP_e) {
        ViewController_GetIndexedViewController(gPlayers[nPlayer].viewControllerID[0])->bFlagOut = 0;
    }
    pBall = &gPlayers[nPlayer].ball;
    Physics_InitShotData(pBall);
    Mem_cpy(&gPlayers[nPlayer].estimatedBall, pBall, sizeof(PhysicsBall_t));
    gPlayers[nPlayer].distanceToPin = GameAnalysis_GetInitialDistanceToPin(nPlayer);
    EVENT_Trigger(nPlayer, kEventID_BeginTurn, 0, -1);
    if (gSession.nGameType != GAMESTATE_IG_SHUTDOWN && PLR_IsAIPlayer(nPlayer)) {
        GUI_ToggleUI(nPlayer, 1);
    }
    if (GM_DoPreshotAnimation(nPlayer) != 0) {
        SKATime_UnPause(&gPlayers[nPlayer].pCharacterAnim->anim);
        if (gPlayers[nPlayer].lastShotOB != 0 && gPlayers[nPlayer].ball.lie != 0
            && !Lessons_IsRunning()) {
            CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_DROP_BALL);
        } else {
            CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_PRESHOT);
        }
        CharacterState_UpdateSKAState(gPlayers[nPlayer].pCharacterAnim);
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_PRE_SHOT, nPlayer,
                                       nView);
    }
}

// State 1 update: addressing the ball. The game's 0x238 hook can skip to state 2 (not in
// CAMMODE_SHOT_SETUP or CAMMODE_PRE_SHOT). The golfer's animation places the ball: until its
// SKATAG_BALL_RELEASED the ball rides in the hand, and then it is set down (on the tee: 2 units up and
// teed); from SKATAG_GRASS_START to SKATAG_GRASS_STOP the golfer drops grass to test the wind
// (PsBallFx_StartGrassSprinkle). A ball still moving is stepped. Any button (any pad for a CPU) starts a
// fade out; a CPU also rehearses here once its ball is still. Once CameraController_IsFadeOutDone(view)
// holds (and the camera allows) the ball is put in place and it is state 2; after 10 s on a camera it is
// state 2 anyway.
static void STATEFUNC_PreShotUpdate(int nPlayer) {
    Vec4    vOffset = {0.0f, 0.0f, 0.0f, 0.5f};
    u8      bInHand = 0;
    CameraController_t* pV;
    DynObj_sTeeMgr* pTeeMgr;
    int     nSteps, i;
    f32     vHand[4];

    pV    = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    pTeeMgr = &gpDynObjState->aTeeMgr[nPlayer];
    if (pV->nCurCamera != CAMMODE_PRE_SHOT && pV->nCurCamera != CAMMODE_SHOT_SETUP
        && gpGame->pfnOKToShoot(nPlayer)) {
        GOLFERSTATE_Switch(GS_SHOT_SETUP, nPlayer);
        return;
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_DROP_BALL) {
        if (Character_IsTagValid(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_RELEASED)) {
            if (Character_CheckTag(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_RELEASED)) {
                Character_ResetTag(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_RELEASED);
                if (!Physics_SetBallPosition(&gPlayers[nPlayer].ball, gPlayers[nPlayer].ball.location)) {
                    Physics_DropBall(&gPlayers[nPlayer].ball, gPlayers[nPlayer].ball.location);
                }
            } else {
                Character_GetBallOnFingerPosition(gPlayers[nPlayer].pCharacterAnim,
                                                  gPlayers[nPlayer].ball.location);
                bInHand = 1;
            }
        }
    } else if (Character_IsTagValid(gPlayers[nPlayer].pCharacterAnim, SKATAG_GRASS_START)) {
        if (Character_CheckTag(gPlayers[nPlayer].pCharacterAnim, SKATAG_GRASS_START)) {
            Character_GetBallOnFingerPosition(gPlayers[nPlayer].pCharacterAnim, vHand);
            Character_ResetTag(gPlayers[nPlayer].pCharacterAnim, SKATAG_GRASS_START);
            PsBallFx_StartGrassSprinkle(vHand, nPlayer);
        }
    } else if (Character_IsTagValid(gPlayers[nPlayer].pCharacterAnim, SKATAG_GRASS_STOP)) {
        if (Character_CheckTag(gPlayers[nPlayer].pCharacterAnim, SKATAG_GRASS_STOP)) {
            Character_ResetTag(gPlayers[nPlayer].pCharacterAnim, SKATAG_GRASS_STOP);
            PsBallFx_StopGrassSprinkle(nPlayer);
        } else {
            Character_GetBallOnFingerPosition(gPlayers[nPlayer].pCharacterAnim, vHand);
            PsBallFx_MoveGrassSprinkle(vHand, nPlayer);
        }
    }
    if (gPlayers[nPlayer].ball.lie == LIE_TEE_e
        && Character_IsTagValid(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_RELEASED)) {
        if (Character_CheckTag(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_RELEASED)) {
            Character_ResetTag(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_RELEASED);
            gPlayers[nPlayer].ball.location[1] += 2.0f;
            Physics_InitBall(&gPlayers[nPlayer].ball, gPlayers[nPlayer].ball.location, nPlayer);
            DynObj_TeeAdd(gPlayers[nPlayer].ball.location, nPlayer, 0);
        } else {
            Character_GetBallOnFingerPosition(gPlayers[nPlayer].pCharacterAnim,
                                              gPlayers[nPlayer].ball.location);
            Character_GetTeeInHandPositionAndRot(gPlayers[nPlayer].pCharacterAnim, pTeeMgr->vPos,
                                                 pTeeMgr->vAngles);
            bInHand = 1;
        }
    } else if (gPlayers[nPlayer].ball.lie == LIE_TEE_e) {
        DynObj_TeeAdd(gPlayers[nPlayer].ball.location, nPlayer, 0);
    }
    if (gPlayers[nPlayer].ball.state != PHYSICS_BALLSTATE_BallDead_e
        && gPlayers[nPlayer].ball.collideCount == 0) {
        nSteps = GameEffects_BallUpdatesThisFrame(nPlayer);
        Physics_SetSimulating(1);
        for (i = 0; i < nSteps; i++) {
            Physics_Simulate(&gPlayers[nPlayer].ball, BALL_STEP_SIMU_TICKS);
        }
        Physics_SetSimulating(0);
    } else if (gPlayers[nPlayer].ball.state != PHYSICS_BALLSTATE_BallDead_e) {
        Physics_DropBall(&gPlayers[nPlayer].ball, gPlayers[nPlayer].ball.location);
    }
    if (!PLR_IsAIPlayer(nPlayer)) {
        if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ANY, 0))
            && !Lessons_IsRunning()) {
            GolfCamera_SetSkipFancyPreshotCams(pV, 1);
            if (!CameraController_IsFadeOn(pV)) {
                CameraController_FadeOut(pV, 0.25f, (f32*)&vOffset);
                GolfCamera_ForcePreShotEnding(pV);
            }
        }
    } else {
        if (gPlayers[nPlayer].ball.state == PHYSICS_BALLSTATE_BallDead_e && !bInHand) {
            AIBrain_Think(nPlayer, NULL, 0, CPU_TOLERANCE);
        }
        if (!Lessons_IsRunning() && Input_AnyPadPressed(Input_uiMap(INPUT_ANY, 0))) {
            GolfCamera_SetSkipFancyPreshotCams(pV, 1);
            if (!CameraController_IsFadeOn(pV)) {
                CameraController_FadeOut(pV, 0.25f, (f32*)&vOffset);
                GolfCamera_ForcePreShotEnding(pV);
            }
        }
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) != CHARANIM_DROP_BALL
        && CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) != CHARANIM_PRESHOT &&
        GolfCamera_IsThereACameraGoingToBeTimeTriggered(pV, nPlayer)) {
        CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_ADDRESS);
        CharacterState_UpdateSKAState(gPlayers[nPlayer].pCharacterAnim);
        CameraController_PostEvent(pV, CAMEVENT_PRESHOT_TIMED, nPlayer);
    }
    if (CameraController_IsFadeOutDone(pV)
        && (GolfCamera_IsPreShotCamReadyForFade(pV, nPlayer, 0.25f)
            || !GolfCamera_IsThereACameraGoingToBeTimeTriggered(pV, nPlayer))) {
        if (bInHand) {
            if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_DROP_BALL) {
                Physics_DropBall(&gPlayers[nPlayer].ball, gPlayers[nPlayer].Pos);
            } else {
                Physics_InitBall(&gPlayers[nPlayer].ball, gPlayers[nPlayer].ball.lastLocation, nPlayer);
            }
        }
        GOLFERSTATE_Switch(GS_SHOT_SETUP, nPlayer);
        return;
    }
    if (pV->script.fCamTime > 10.0f) {
        GOLFERSTATE_Switch(GS_SHOT_SETUP, nPlayer);
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) != CHARANIM_DROP_BALL
        && CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) != CHARANIM_PRESHOT &&
        GolfCamera_IsPreShotCamReadyForFade(pV, nPlayer, 0.25f) && !CameraController_IsFadeOn(pV)) {
        CameraController_FadeOut(pV, 0.25f, (f32*)&vOffset);
    } else if ((CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_DROP_BALL
                || CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_PRESHOT) &&
               gPlayers[nPlayer].pCharacterAnim->anim.fTime >
                       gPlayers[nPlayer].pCharacterAnim->anim.fEnd - 0.25f &&
               !CameraController_IsFadeOn(pV)) {
        CameraController_FadeOut(pV, 0.25f, (f32*)&vOffset);
    }
}

// Leaving pre-shot: the ball is put back from estimatedBall; while the view's colour fade is fading
// out, held or done fading out, a quarter-second fade in.
static void STATEFUNC_PreShotExit(int nPlayer) {
    Vec4  vOffset = {0.0f, 0.0f, 0.0f, 0.5f};
    CameraController_t* pView = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    int   nFade;
    Mem_cpy(&gPlayers[nPlayer].ball, &gPlayers[nPlayer].estimatedBall, sizeof(PhysicsBall_t));
    nFade = pView->script.nFade;
    if (nFade == CAMFADE_OUT || nFade == CAMFADE_HOLD || nFade == CAMFADE_OUT_DONE) {
        CameraController_FadeIn(pView, 0.25f, (f32*)&vOffset);
    }
}

// State 2, a shot begins. A CPU takes CAMMODE_SHOT_SETUP (when the mode has pre-shot
// animations, nPreShotAnimationsMode) or CAMMODE_SWING; with them the golfer plays animation 2. The
// ball is kept as it lies and marked stopped, the live ball's state cleared, the swing reset
// (SW_vInitSwing), the target set up, distanceToPin stored and kEventID_ShotSetup fired.
static void STATEFUNC_ShotSetupInit(int nPlayer) {
    s32   nView;
    PhysicsBall_t* pBall;
    if (PLR_IsAIPlayer(nPlayer) && gpGame->nPreShotAnimationsMode != GM_ANIMS_OFF) {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SHOT_SETUP, nPlayer,
                                       nView);
    } else if (PLR_IsAIPlayer(nPlayer)) {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SWING, nPlayer, nView);
    }
    if (gpGame->nPreShotAnimationsMode != GM_ANIMS_OFF) {
        CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_STAND);
        CharacterState_UpdateSKAState(gPlayers[nPlayer].pCharacterAnim);
    }
    GUI_UpdateShotUIData();
    pBall = &gPlayers[nPlayer].ball;
    Mem_cpy(&gPlayers[nPlayer].estimatedBall, pBall, sizeof(PhysicsBall_t));
    gPlayers[nPlayer].estimatedBall.state = PHYSICS_BALLSTATE_BallWaiting_e;
    gPlayers[nPlayer].ball.state       = PHYSICS_BALLSTATE_BallDead_e;
    GameEffects_ResetGameEffectSettings();
    SW_vInitSwing(nPlayer);
    gPlayers[nPlayer].tcsInitialized = 1;
    TARGET_ResetMomentums(nPlayer);
    if (gpGame->bAIPreshotSetup != 0) {
        TARGET_SetupTarget(nPlayer);
    }
    if (gPlayers[nPlayer].pCharacterAnim->nMorphTargetState == CHARMORPH_CLIP ||
        gPlayers[nPlayer].pCharacterAnim->nMorphTargetState == CHARMORPH_ENDED) {
        CharacterState_ResetMorphState(gPlayers[nPlayer].pCharacterAnim, 1);
        CharacterState_SetMorphState(gPlayers[nPlayer].pCharacterAnim, CHARMORPH_RANDOM_0);
    }
    Physics_InitShotData(pBall);
    gPlayers[nPlayer].distanceToPin = GameAnalysis_GetInitialDistanceToPin(nPlayer);
    EVENT_Trigger(nPlayer, kEventID_ShotSetup, 0, -1);
}

// ---- state 2: thinking ----------------------------------------------------------------------------

// A human goes straight on to state 10 (the swing). A CPU rehearses its shot here, one frame at a
// time, and moves on once the rehearsal is done, more than a second has passed (3 s in mode 11) and
// GolfCamera_IsSetUpCameraDone(view) agrees - or when its time is up: 4 s; in modes 6 and 7 (which wait
// while SpeedGolfPoints_HoleFinished) 1.5 s on the hole's first stroke and 3.5 s after. Out of time, an
// unfinished rehearsal is finished (REHEARSE_FINISH); then AIBrain_ScrewItUp and state 10.
static void STATEFUNC_ShotSetupUpdate(int nPlayer) {
    CameraController_t* pView;
    u8      bDone;
    f32     fMax;
    f32     fMin;

    pView = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    if (!PLR_IsAIPlayer(nPlayer)) {
        GOLFERSTATE_Switch(GS_SWING, nPlayer);
        return;
    }
    if (PLR_IsAIPlayer(nPlayer)) {
        gPlayers[nPlayer].timer += gSession.fFrameTime;
        bDone = AIBrain_Think(nPlayer, NULL, 0, CPU_TOLERANCE);
        fMin  = 1.0f;
        switch (GM_GetModeType()) {
        case GM_SpeedGolfMatch_mode:
        case GM_SpeedGolfPoints_mode:
            if (SpeedGolfPoints_HoleFinished(0, 0)) return;
            if (gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] <= 0) {
                fMax = 1.5f;
            } else {
                fMax = 3.5f;
            }
            break;
        case GM_Lessons_mode:
            fMin = 3.0f;
            fMax = 4.0f;
            break;
        default:
            fMax = 4.0f;
            break;
        }
        if ((bDone && gPlayers[nPlayer].timer > fMin && GolfCamera_IsSetUpCameraDone(pView)) ||
            gPlayers[nPlayer].timer > fMax) {
            if (!bDone) {
                gPlayers[nPlayer].nRehearseState = REHEARSE_FINISH;
                AIBrain_Think(nPlayer, NULL, 0, CPU_TOLERANCE);
            }
            AIBrain_ScrewItUp(nPlayer);
            GOLFERSTATE_Switch(GS_SWING, nPlayer);
        }
    }
}

static void STATEFUNC_ShotSetupExit(int nPlayer) {
    if (gSession.nGameType != GAMESTATE_IG_SHUTDOWN && gPlayers[nPlayer].ball.lie != LIE_INCUP_e
        && !PLR_IsAIPlayer(nPlayer)) {
        GUI_ToggleUI(nPlayer, 1);
    }
}

// State 10 begins: the swing. The address animation (5) with the club and shot kind set on the
// character; the swing reset unless the shot setup did it (tcsInitialized); CAMMODE_SWING; first-time
// tips for a human (GUI_ShowHoleContestIntro 0/1/2 or CTIP_ShowCaddieTip, with gpGame+0x281); the phantom
// starts; on the tee the tee goes in and every player's ball markers are set; the shot flags are
// cleared; kEventID_PreSwing.
static void STATEFUNC_SwingInit(int nPlayer) {
    CameraController_t* pV = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    int   nView;
    PhysicsBall_t* pBall;
    PhysicsBall_t* pOwnBall;
    int   i;

    if (pV->nCurCamera == CAMMODE_SHOT_SETUP && PLR_IsAIPlayer(nPlayer) && GM_GetModeType()
        != GM_Lessons_mode) {
        CharacterState_ResetSKAState(gPlayers[nPlayer].pCharacterAnim);
    }
    CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_ADDRESS);
    Character_SelectGameClub(gPlayers[nPlayer].pCharacterAnim, gPlayers[nPlayer].club);
    Character_SelectGameShotType(gPlayers[nPlayer].pCharacterAnim, gPlayers[nPlayer].type);
    STATEFUNC_ClearReactionClip(gPlayers[nPlayer].pCharacterAnim);
    STATEFUNC_ClearTapInClip(gPlayers[nPlayer].pCharacterAnim);
    SKATime_UnPause(&gPlayers[nPlayer].pCharacterAnim->anim);
    if (gPlayers[nPlayer].tcsInitialized == 0) {
        SW_vInitSwing(nPlayer);
        gPlayers[nPlayer].tcsInitialized = 1;
    }
    nView = gPlayers[nPlayer].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SWING, nPlayer, nView);
    GameEffects_ResetGameEffectSettings();
    Character_AlignShotWithTarget(nPlayer, 1, 1);
    TARGET_ResetMomentums(nPlayer);
    Gaud_InitSwing((u8)nPlayer);
    Emotion_ResetSuspenseMeter(nPlayer);
    EVENT_Trigger(nPlayer, kEventID_PlayerEmotionUpdated, 0, -1);
    Emotion_UpdatePlayerEmotion(nPlayer);
    Emotion_PostBallEvent(nPlayer, BALLEMOTIONEVENT_SWING_START);
    gPlayers[nPlayer].delayTime = 0.0f;
    if (gPlayers[nPlayer].usedMulligan == 0 && gpGame->bAllowCaddieTips != 0 && !PLR_IsAIPlayer(nPlayer)) {
        if (HoleContest_IsCurrentPlayerOnTee() && HoleContest_IsLongestDriveHole()) {
            GUI_ShowHoleContestIntro(GUI_HOLE_CONTEST_LONGEST_DRIVE);
            GUI_ToggleUI(nPlayer, 0);
            GUI_ToggleTargetInfo(gPlayers[nPlayer].nUISlot, 0);
        } else if (HoleContest_IsCurrentPlayerOnTee() && HoleContest_IsClosestToPinHole()) {
            GUI_ShowHoleContestIntro(GUI_HOLE_CONTEST_CLOSEST_TO_PIN);
            GUI_ToggleUI(nPlayer, 0);
            GUI_ToggleTargetInfo(gPlayers[nPlayer].nUISlot, 0);
        } else if (HoleContest_IsCurrentPlayerOnTee() && HoleContest_IsHoleInOneHole()) {
            GUI_ShowHoleContestIntro(GUI_HOLE_CONTEST_HOLE_IN_ONE);
            GUI_ToggleUI(nPlayer, 0);
            GUI_ToggleTargetInfo(gPlayers[nPlayer].nUISlot, 0);
        } else {
            CTIP_ShowCaddieTip(nPlayer);
        }
    }
    if (gPlayers[nPlayer].usedMulligan == 0 && !PLR_IsAIPlayer(nPlayer) && PlayNow_IsChallengeRunning()
        && PlayNow_IsIntroPending()) {
        if (GM_Currently_RealtimeMode()) {
            GUI_ShowRealtimeEventIntro(PlayNow_GetCurrentGroup());
        } else {
            GUI_ShowChallengeIntro(PlayNow_GetCurrentGroup());
        }
        GUI_ToggleUI(nPlayer, 0);
        GUI_ToggleTargetInfo(gPlayers[nPlayer].nUISlot, 0);
        PlayNow_ClearIntroPending();
    }
    AICore_CreatePhantom(nPlayer);
    GUI_UpdateLieUIData();
    if (gPlayers[nPlayer].ball.lie == 0) {
        DynObj_TeeAdd(gPlayers[nPlayer].ball.location, nPlayer, 1);
        for (i = 0; i < gSession.nNumPlayers; i++) {
            pBall = &PLAYER(i)->ball;
            DynObj_ShotDivotHoleHide(pBall->location, i);
            DynObj_DivotHide(pBall->location, i);
        }
    }
    pOwnBall = &gPlayers[nPlayer].ball;
    DynObj_ShotDivotHoleHide(pOwnBall->location, nPlayer);
    DynObj_DivotHide(pOwnBall->location, nPlayer);
    gPlayers[nPlayer].usedMulligan = 0;
    gPlayers[nPlayer].tapInCheat = 0;
    gPlayers[nPlayer].replayFlags = 0;
    EVENT_Trigger(nPlayer, kEventID_PreSwing, 0, -1);
    GameEffects_TargetGameBreakerTrigger(nPlayer);
    fn_80062B68(nPlayer);
}

// State 10 every frame: the swing. The swing phase runs; an idle timer (reset by Input_AnyPadPressed
// or a swing phase past 0, wraps at 10 s). When the ball is hit: GM_BallHit, RANDOM_PRESENTATION is
// reseeded from the session seed, the view told, and it is state 11 (the swing animation) on a
// special camera (with gpGame+0x283) - or state 12 straight away. Otherwise, for a human outside a
// replay before the swing starts: the phantom takes a step; INPUT_RESET_SHOT re-plans the shot (the
// 0x264 hook or a putt uses AI_DefaultTarget, else AI_ChooseTarget) with the break line and HUD redone;
// INPUT_REVERSE_PUTT on a putt pushes the reverse-putt camera (state 7); else GM_CheckForShotChanges.
static void STATEFUNC_SwingUpdate(int nPlayer) {
    int   nClub = gPlayers[nPlayer].club;
    u8    bSwung;

    if (GUI_IsCaddieTipWindowOpen()) return;
    bSwung = SW_vUpdateSwing(nPlayer);
    gPlayers[nPlayer].delayTime += gSession.fFrameTime;
    if (Input_AnyPadPressed(gPlayers[nPlayer].Controller) || gPlayers[nPlayer].swing.state != SW_IDLE_SWING) {
        gPlayers[nPlayer].delayTime = 0.0f;
    }
    if (gPlayers[nPlayer].delayTime >= 10.0f) {
        gPlayers[nPlayer].delayTime = 0.0f;
    }
    if (nClub != CLUB_PUTTER_e) {
        Gaud_UpdtSwing((u8)nPlayer);
    }
    if (gpGame->bHideUIOnSwing != 0) {
        if (GUI_UIVisible(nPlayer)) {
            if (gPlayers[nPlayer].swing.state != SW_IDLE_SWING) {
                GUI_ToggleUI(nPlayer, 0);
            }
        } else {
            if (gPlayers[nPlayer].swing.state == SW_IDLE_SWING) {
                GUI_ToggleUI(nPlayer, 1);
            }
        }
    }
    gpGame->pfnSwingUpdate(nPlayer);
    if (bSwung) {
        CameraController_t* pV;
        GM_BallHit(nPlayer);
        fn_80062B6C(nPlayer);
        Misc_SetSeedFunc(RANDOM_PRESENTATION, gSession.nSeed);
        pV = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
        GolfCamera_ChooseSpecialSwing(pV, nPlayer);
        Gaud_SwingBallHit((u8)nPlayer);
        if (GolfCamera_GetSpecialSwingType(pV) == SPECIALSWING_NONE) {
            EVENT_Trigger(nPlayer, kEventID_SpecialSwingEnded, 0, 0);
        }
        if (gpGame->bAllow3ShotCam != 0 &&
            (GolfCamera_Choose3ShotCam(pV, nPlayer) || GolfCamera_Choose3ScreenCam(pV, nPlayer) ||
             GolfCamera_ChooseHeartBeatCam(pV, nPlayer) || GolfCamera_ChooseShutterCam(pV, nPlayer))) {
            GOLFERSTATE_Switch(GS_REPLAY_SWING, nPlayer);
        } else {
            GOLFERSTATE_Switch(GS_SIMULATE, nPlayer);
        }
        return;
    }
    if (PLR_IsAIPlayer(nPlayer)) return;
    if (gSession.bReplay != 0) return;
    if (gPlayers[nPlayer].swing.state != SW_IDLE_SWING) return;
    AICore_PhantomThink(nPlayer);
    if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_RESET_SHOT, 0)) {
        if (gpGame->bAllowShotReset != 0) {
            if (gpGame->pfnPickPrevTarget(nPlayer)) {
                AI_DefaultTarget(nPlayer);
            } else if (gPlayers[nPlayer].type == SHOT_TYPE_PUTT_e) {
                AI_DefaultTarget(nPlayer);
            } else {
                AI_ChooseTarget(nPlayer);
            }
            AIBrain_SetupShot(nPlayer, 1);
            BreakLine_Reset(gPlayers[nPlayer].viewControllerID[0]);
            GR_ResetGreenGrid(gPlayers[nPlayer].viewControllerID[0]);
            Character_AlignShotWithTarget(nPlayer, 1, 1);
            CharacterState_ResetSKAState(gPlayers[nPlayer].pCharacterAnim);
            CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_ADDRESS);
            TARGET_SetupTarget(nPlayer);
            GUI_UpdateShotUIData();
            if (gSession.nSplitScreen != 0) {
                GUI_UpdateSplitScreenShot(gPlayers[nPlayer].nUISlot, 1);
            }
            TARGET_ResetMomentums(nPlayer);
            CameraController_ResetAimMarkerInSwingCamera(
                    ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                           nPlayer);
            GUI_ToggleUI(nPlayer, 1);
        } else {
            TARGET_ResetMomentums(nPlayer);
        }
        gpGame->pfnResetShot(nPlayer);
    } else {
        if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_REVERSE_PUTT, 0)) &&
            gPlayers[nPlayer].type == SHOT_TYPE_PUTT_e) {
            GOLFERSTATE_Push(GS_GREEN_REVERSE_PUTT, nPlayer);
        } else {
            GM_CheckForShotChanges(nPlayer);
        }
    }
}

static void STATEFUNC_SwingExit(int nPlayer) {
    if (gPlayers[nPlayer].tcsInitialized != 0) {
        gPlayers[nPlayer].tcsInitialized = 0;
    }
}

// State 11 begins: the swing animation. The camera is CAMMODE_SWING in a replay, else the special
// swing's own (CAMMODE_3SCREEN, CAMMODE_HEART_BEAT or CAMMODE_SHUTTER), else CAMMODE_REPLAY_SWING. A
// tap-in takes the tap-in state, anything else a swing blend (CharacterState_AddSKABlendData, two
// variants by camera) with full IK weight; the ball is teed up on the tee, super slow-mo goes on and
// the live ball's state is cleared for the launch.
static void STATEFUNC_ReplaySwingInit(int nPlayer) {
    CameraController_t* pV = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    PhysicsBall_t* pBall;

    if (gSession.bReplay != 0) {
        CameraController_SetCameraMode(pV, CAMMODE_SWING, nPlayer, gPlayers[nPlayer].viewControllerID[0]);
    } else {
        fn_80062D98();
        if (GolfCamera_Choose3ScreenCam(pV, nPlayer)) {
            CameraController_SetCameraMode(pV, CAMMODE_3SCREEN, nPlayer,
                                           gPlayers[nPlayer].viewControllerID[0]);
        } else if (GolfCamera_ChooseHeartBeatCam(pV, nPlayer)) {
            CameraController_SetCameraMode(pV, CAMMODE_HEART_BEAT, nPlayer,
                                           gPlayers[nPlayer].viewControllerID[0]);
        } else if (GolfCamera_ChooseShutterCam(pV, nPlayer)) {
            CameraController_SetCameraMode(pV, CAMMODE_SHUTTER, nPlayer,
                                           gPlayers[nPlayer].viewControllerID[0]);
        } else {
            CameraController_SetCameraMode(pV, CAMMODE_REPLAY_SWING, nPlayer,
                                           gPlayers[nPlayer].viewControllerID[0]);
        }
    }
    Character_AlignShotWithTarget(nPlayer, 1, 1);
    CharacterState_ResetSKAState(gPlayers[nPlayer].pCharacterAnim);
    gPlayers[nPlayer].pCharacterAnim->nCurState = CHARANIM_DOWNSWING;
    gPlayers[nPlayer].pCharacterAnim->nTargetState = CHARANIM_DOWNSWING;
    if (gPlayers[nPlayer].replayFlags & REPLAYFLAG_TAP_IN) {
        CharacterState_SetTapInState(gPlayers[nPlayer].pCharacterAnim);
    } else {
        if (GolfCamera_IsSlowMoSwingCamActive() || GolfCamera_Choose3ScreenCam(pV, nPlayer) ||
            GolfCamera_ChooseHeartBeatCam(pV, nPlayer) || GolfCamera_ChooseShutterCam(pV, nPlayer)) {
            CharacterState_AddSKABlendData(gPlayers[nPlayer].pCharacterAnim, 1, IGSKA_SWING,
                                           SKABlender_BlendLinear, 1,
                                           CHARANIM_HOLD_END, ANIMTIME_NOW,
                                           ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        } else {
            CharacterState_AddSKABlendData(gPlayers[nPlayer].pCharacterAnim, 1, IGSKA_SWING,
                                           SKABlender_BlendLinear, 1,
                                           CHARANIM_HOLD_END, ANIMTIME_NOW,
                                           ANIMTIME_HALFWAY_TO_HIT, ANIMTIME_END, 0.0f, ANIMTIME_END);
        }
        SKEL_SetIKSolutionWeight(gPlayers[nPlayer].pCharacterAnim->pModel->pIKSkeleton, 1.0f);
    }
    SW_vUIBlurReset(nPlayer);
    if (gPlayers[nPlayer].ball.lie == 0) {
        DynObj_TeeAdd(gPlayers[nPlayer].ball.location, nPlayer, 1);
    }
    pBall = &gPlayers[nPlayer].ball;
    DynObj_ShotDivotHoleHide(pBall->location, nPlayer);
    DynObj_DivotHide(pBall->location, nPlayer);
    if (gSession.bReplay != 0) {
        GameEffects_ResetGameEffectSettings();
    } else {
        GameEffects_ResetGameEffectTimeSettings();
    }
    GameEffects_SetSuperSlowMo(1, GolfCamera_ReplaySwingSpeed(pV), nPlayer);
    gPlayers[nPlayer].ball.state = PHYSICS_BALLSTATE_BallDead_e;
    if (gSession.bReplay != 0) {
        GUI_ShowReplayLogo(1);
    }
}

// State 11: the swing animation in slow motion. Nothing more until it passes its
// SKATAG_BALL_HIT. Then in a replay the ball launches and it is state 12; otherwise once
// GolfCamera_NumCompletedReplayCams(view) reaches GolfCamera_HowManyReplaySwings(view) kEventID_HitBall
// fires, the ball launches and it is state 12; before that the slow-mo camera advances
// (GolfCamera_PickNextSwingReplayCam) and one of two swing blends restarts.
static void STATEFUNC_ReplaySwingUpdate(int nPlayer) {
    CameraController_t* pV = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    u8    bSpecial = 0;
    GameEffects_SetSuperSlowMo(1,
                               GolfCamera_ReplaySwingSpeed(ViewController_GetCameraControl(
                                       gPlayers[nPlayer].viewControllerID[0])),
                               nPlayer);
    if (!Character_IsTagValid(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_HIT) ||
        Character_GetTagTime(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_HIT)
                < gPlayers[nPlayer].pCharacterAnim->anim.fTime) {
        if (gSession.bReplay) {
            SKEL_RelaxIK(gPlayers[nPlayer].pCharacterAnim->pModel->pIKSkeleton);
            SW_vImpact(nPlayer);
            GOLFERSTATE_Switch(GS_SIMULATE, nPlayer);
        } else if (GolfCamera_NumCompletedReplayCams(pV) >= GolfCamera_HowManyReplaySwings(pV)) {
            EVENT_Trigger(nPlayer, kEventID_HitBall, &gPlayers[nPlayer].ball, 1);
            GolfCamera_Choose3ScreenCam(pV, nPlayer);
            SKEL_RelaxIK(gPlayers[nPlayer].pCharacterAnim->pModel->pIKSkeleton);
            SW_vImpact(nPlayer);
            GOLFERSTATE_Switch(GS_SIMULATE, nPlayer);
        } else {
            GolfCamera_PickNextSwingReplayCam(pV, nPlayer);
            GameEffects_SetSuperSlowMo(1, GolfCamera_ReplaySwingSpeed(pV), nPlayer);
            if (GolfCamera_NumCompletedReplayCams(pV) >= GolfCamera_HowManyReplaySwings(pV)) {
                bSpecial = GolfCamera_ChooseSuperSwing(pV, nPlayer);
            }
            if (bSpecial) {
                CharacterState_AddSKABlendData(gPlayers[nPlayer].pCharacterAnim, 1, IGSKA_SUPER_SWING,
                                               SKABlender_BlendLinear, 1,
                                               CHARANIM_HOLD_END, ANIMTIME_NOW,
                                               ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
            } else {
                CharacterState_AddSKABlendData(gPlayers[nPlayer].pCharacterAnim, 1, IGSKA_SWING,
                                               SKABlender_BlendLinear, 1,
                                               CHARANIM_HOLD_END, ANIMTIME_NOW,
                                               ANIMTIME_HALFWAY_TO_HIT, ANIMTIME_END, 0.0f, ANIMTIME_END);
            }
            CharacterState_ResetSKAState(gPlayers[nPlayer].pCharacterAnim);
            SW_vUIBlurReset(nPlayer);
            fn_80062D98();
        }
        Gaud_SwingBallHit(nPlayer);
    }
    if (gPlayers[nPlayer].club != CLUB_PUTTER_e) {
        Gaud_UpdtSwing(nPlayer);
    }
}

static void STATEFUNC_ReplaySwingExit(int nPlayer) {
    GameEffects_SetHalfTime(0, nPlayer);
    GameEffects_SetSuperSlowMo(0, 0.0f, nPlayer);
    GolfCamera_DisableSlowMoSingCam();
    if (gSession.bReplay != 0) {
        EVENT_Trigger(nPlayer, kEventID_SpecialSwingEnded, 0, 0);
    } else {
        EVENT_Trigger(nPlayer, kEventID_SpecialSwingEnded, 0, 1);
    }
}

static void STATEFUNC_ZoomInit(int nPlayer) {
    int nView;
    if (gPlayers[nPlayer].type == SHOT_TYPE_PUTT_e) {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_GREEN_ZOOM_TO_AIM,
                                       nPlayer, nView);
    } else {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_ZOOM_TO_AIM, nPlayer,
                                       nView);
    }
    GameMsg_Send2Ints(GAMEMSG_ZOOM_CAMERA, 1, nPlayer);
    lbl_80281E11 = 1;
}

// State 3: held while INPUT_ZOOM_CAM is down (the phantom keeps working). The club, shot-type and
// aim buttons fire their events; once GolfCamera_IsZoomCamDone reports (flag from the
// enter) the UI is told, once.
static void STATEFUNC_ZoomUpdate(int nPlayer) {
    AICore_PhantomThink(nPlayer);
    if (!(Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ZOOM_CAM, 1))) {
        GOLFERSTATE_Pop(nPlayer);
    } else {
        if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_NEXT_CLUB, 0))) {
            EVENT_Trigger(nPlayer, kEventID_NextClub, 0, -1);
        } else {
            if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_PREV_CLUB, 0))) {
                EVENT_Trigger(nPlayer, kEventID_PrevClub, 0, -1);
            }
        }
        if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_SHOT_TYPE, 0))) {
            EVENT_Trigger(nPlayer, kEventID_NextShotType, 0, -1);
        }
        if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_LEFT, 1))) {
            EVENT_Trigger(nPlayer, kEventID_RotateLeft, 0, -1);
        } else {
            if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_RIGHT, 1))) {
                EVENT_Trigger(nPlayer, kEventID_RotateRight, 0, -1);
            }
        }
        if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_FORWARD, 1))) {
            EVENT_Trigger(nPlayer, kEventID_MoveTargetForward, 0, -1);
        } else {
            if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_BACK, 1))) {
                EVENT_Trigger(nPlayer, kEventID_MoveTargetBack, 0, -1);
            }
        }
    }
    TARGET_UpdateMomentums(nPlayer);
    if (lbl_80281E11 != 0) {
        if (GolfCamera_IsZoomCamDone(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                     nPlayer)) {
            GameMsg_SendInt(GAMEMSG_ZOOM_CAMERA_DONE, nPlayer);
            lbl_80281E11 = 0;
        }
    }
}

static void STATEFUNC_ZoomExit(int nPlayer) {
    int nView;
    EVENT_Trigger(nPlayer, kEventID_EndCameraZoom, 0, -1);
    if (GOLFERSTATE_GetPreviousState(nPlayer) == GS_SWING) {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SWING, nPlayer, nView);
    } else {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SHOT_SETUP, nPlayer,
                                       nView);
    }
    GameMsg_SetPending(GAMEMSG_PENDING_ZOOM_CAMERA_OFF);
    GameMsg_SetPendingValue(nPlayer);
}

static void STATEFUNC_ElevatorInit(int nPlayer) {
    int nView;
    if (gpCamTuning->bSteepSlopeCam != 0) {
        if (GolfCamera_NeedSteepSlopeCam(
                ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                         nPlayer)) {
            nView = gPlayers[nPlayer].viewControllerID[0];
            CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_STEEP_SLOPE,
                                           nPlayer, nView);
            return;
        }
    }
    nView = gPlayers[nPlayer].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_ELEVATOR, nPlayer, nView);
}

// State 4: held while INPUT_ELEVATOR_CAM is down (the phantom keeps working). The club and aim
// buttons fire their events.
static void STATEFUNC_ElevatorUpdate(int nPlayer) {
    AICore_PhantomThink(nPlayer);
    if (!(Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ELEVATOR_CAM, 1))) {
        GOLFERSTATE_Pop(nPlayer);
    } else {
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_NEXT_CLUB, 0)) {
            EVENT_Trigger(nPlayer, kEventID_NextClub, 0, -1);
        } else {
            if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_PREV_CLUB, 0)) {
                EVENT_Trigger(nPlayer, kEventID_PrevClub, 0, -1);
            }
        }
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_LEFT, 1)) {
            EVENT_Trigger(nPlayer, kEventID_RotateLeft, 0, -1);
        } else {
            if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_RIGHT, 1)) {
                EVENT_Trigger(nPlayer, kEventID_RotateRight, 0, -1);
            }
        }
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_FORWARD, 1)) {
            EVENT_Trigger(nPlayer, kEventID_MoveTargetForward, 0, -1);
        } else {
            if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_BACK, 1)) {
                EVENT_Trigger(nPlayer, kEventID_MoveTargetBack, 0, -1);
            }
        }
    }
    TARGET_UpdateMomentums(nPlayer);
}

// Leaving the aiming states 4, 5 and 7: back to CAMMODE_SWING if state 10 is underneath, else
// CAMMODE_SHOT_SETUP.
static void STATEFUNC_ElevatorExit(int nPlayer) {
    int nView;
    if (GOLFERSTATE_GetPreviousState(nPlayer) == GS_SWING) {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SWING, nPlayer, nView);
    } else {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SHOT_SETUP, nPlayer,
                                       nView);
    }
    GUI_ToggleUI(nPlayer, 1);
}

static void STATEFUNC_GreenInit(int nPlayer) {
    int nView = gPlayers[nPlayer].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_GREEN, nPlayer, nView);
    GUI_ToggleUI(nPlayer, 0);
}

// Pop the state once neither INPUT_GREEN_CAM nor INPUT_GREEN_CAM_ALT is held.
static void STATEFUNC_GreenUpdate(int nPlayer) {
    if (!(Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_GREEN_CAM, 1))) {
        if (!(Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_GREEN_CAM_ALT, 1))) {
            GOLFERSTATE_Pop(nPlayer);
        }
    }
}

static void STATEFUNC_GreenExit(int nPlayer) {
    int nView;
    if (GOLFERSTATE_GetPreviousState(nPlayer) == GS_SWING) {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SWING, nPlayer, nView);
    } else {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SHOT_SETUP, nPlayer,
                                       nView);
    }
    GUI_ToggleUI(nPlayer, 1);
}

// State 6: the putt preview. The phantom's shot is taken, the player is made a CPU for
// one call so SW_vImpact fires it clean (no error), and the launched ball is
// kept in estimatedBall as nobody's ball - the ghost that draws the preview. Everything the
// player had (shot block, ball, controller) is put back afterwards.
static void STATEFUNC_GreenWatchRollInit(int nPlayer) {
    u8    shotSaved[PLAYER_SPAN_SIZE(club, savedShotType)];
    PhysicsBall_t  ballSaved;
    PhysicsBall_t* pBall;
    u8*   pShot;
    int   nController;

    CameraController_SetCameraMode(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                   CAMMODE_GREEN_ROLL,
                                   nPlayer,
                                   gPlayers[nPlayer].viewControllerID[0]);
    pShot =(u8*)&gPlayers[nPlayer].club;
    Mem_cpy(shotSaved, pShot, PLAYER_SPAN_SIZE(club, savedShotType));
    AICore_PhantomGiveItToMeNow(nPlayer);
    pBall = &gPlayers[nPlayer].ball;
    Mem_cpy(&ballSaved, pBall, sizeof(PhysicsBall_t));
    nController  = gPlayers[nPlayer].Controller;
    gPlayers[nPlayer].Controller = PLR_CONTROLLER_AI_e;
    SW_vImpact(nPlayer);
    gPlayers[nPlayer].Controller = nController;
    Mem_cpy(&gPlayers[nPlayer].estimatedBall, pBall, sizeof(PhysicsBall_t));
    gPlayers[nPlayer].estimatedBall.playerID = -1;
    Mem_cpy(pBall, &ballSaved, sizeof(PhysicsBall_t));
    Mem_cpy(pShot, shotSaved, PLAYER_SPAN_SIZE(club, savedShotType));
    REPLAY_Save(nPlayer);
    GUI_ToggleUI(nPlayer, 0);
}

// State 6, the putt preview playing. Any button ends it (any pad for a CPU). Otherwise the ghost
// ball (in estimatedBall) is stepped GameEffects_BallUpdatesThisFrame times, 20 ticks each, with the
// simulating flag up; a quarter-second fade-out starts once the ghost has stopped, come within 0.5
// of the pin or started running away from it (0.1 past its closest), and the state pops when the
// fade completes.
static void STATEFUNC_GreenWatchRollUpdate(int nPlayer) {
    Vec4        vOffset = {0.45f, 0.45f, 0.45f, 0.5f};
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    int         nSteps;
    int         i;

    AICore_PhantomThink(nPlayer);
    if (!PLR_IsAIPlayer(nPlayer)) {
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ANY, 0)) {
            GOLFERSTATE_Pop(nPlayer);
            return;
        }
    } else {
        if (Input_AnyPadPressed(Input_uiMap(INPUT_ANY, 0))) {
            GOLFERSTATE_Pop(nPlayer);
            return;
        }
    }
    nSteps = GameEffects_BallUpdatesThisFrame(nPlayer);
    if (gPlayers[nPlayer].estimatedBall.state == PHYSICS_BALLSTATE_BallWaiting_e
        || gPlayers[nPlayer].estimatedBall.state == PHYSICS_BALLSTATE_BallOutOfBounds_e) {
        if (CameraController_IsFadeDone(
                ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]))) {
            GOLFERSTATE_Pop(nPlayer);
        }
        return;
    }
    if (CameraController_IsFadeDone(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]))) {
        GOLFERSTATE_Pop(nPlayer);
        return;
    }
    for (i = 0; i < nSteps; i++) {
        Physics_SetSimulating(1);
        Physics_Simulate(&gPlayers[nPlayer].estimatedBall, BALL_STEP_SIMU_TICKS);
        Physics_SetSimulating(0);
        if (gPlayers[nPlayer].estimatedBall.state == PHYSICS_BALLSTATE_BallWaiting_e
            || gPlayers[nPlayer].estimatedBall.state == PHYSICS_BALLSTATE_BallOutOfBounds_e) {
            if (!CameraController_IsFadeOn(
                    ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]))) {
                CameraController_FadeOut(
                        ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                         0.25f, (f32*)&vOffset);
            }
        } else if (
                !CameraController_IsFadeOn(
                        ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]))
                   && pCourse
                   != NULL) {
            int nPinSet = Game_CurrentPinSet();
            if (gPlayers[nPlayer].estimatedBall.closestToCupThisShot < 0.5f ||
                gPlayers[nPlayer].estimatedBall.closestToCupThisShot <
                    LLMath_DistanceBetween3(gPlayers[nPlayer].estimatedBall.location,
                                            &pCourse->pin[nPinSet].x)
                            - 0.1f) {
                CameraController_FadeOut(
                        ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                         0.25f, (f32*)&vOffset);
            }
        }
    }
}

static void STATEFUNC_GreenWatchRollExit(int nPlayer) {
    int nView;
    Mem_cpy(&gPlayers[nPlayer].estimatedBall, &gPlayers[nPlayer].ball, sizeof(PhysicsBall_t));
    gPlayers[nPlayer].estimatedBall.playerID = -1;     // nobody's ball
    gPlayers[nPlayer].estimatedBall.state = PHYSICS_BALLSTATE_BallWaiting_e;
    if (GOLFERSTATE_GetPreviousState(nPlayer) == GS_SWING) {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SWING, nPlayer, nView);
    } else {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SHOT_SETUP, nPlayer,
                                       nView);
    }
    GUI_ToggleUI(nPlayer, 1);
}

static void STATEFUNC_GreenReversePuttInit(int nPlayer) {
    int nView = gPlayers[nPlayer].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_REVERSE_PUTT, nPlayer,
                                   nView);
}

static void STATEFUNC_GreenReversePuttUpdate(int nPlayer) {
    if (!PLR_IsAIPlayer(nPlayer)
        && !(Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_REVERSE_PUTT, 1))) {
        GOLFERSTATE_Pop(nPlayer);
    } else {
        GUI_ToggleUI(nPlayer, 0);
    }
}

static void STATEFUNC_GreenReversePuttExit(int nPlayer) {
    int nView;
    if (GOLFERSTATE_GetPreviousState(nPlayer) == GS_SWING) {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SWING, nPlayer, nView);
    } else {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SHOT_SETUP, nPlayer,
                                       nView);
    }
    GUI_ToggleUI(nPlayer, 1);
}

static void STATEFUNC_KneeCamInit(int nPlayer) {
    int nView = gPlayers[nPlayer].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_KNEE, nPlayer, nView);
    Emotion_UpdatePlayerEmotion(nPlayer);
}

// State 8 (CAMMODE_KNEE): pops once INPUT_KNEE_CAM is released; while it is held, the aim buttons fire
// their events. INPUT_KNEE_CAM_ZOOM held calls GolfCamera_ZoomGreenCamera, else
// GolfCamera_UnZoomGreenCamera.
static void STATEFUNC_KneeCamUpdate(int nPlayer) {
    if (!(Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_KNEE_CAM, 1))) {
        GOLFERSTATE_Pop(nPlayer);
    } else {
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_LEFT, 1)) {
            EVENT_Trigger(nPlayer, kEventID_RotateLeft, 0, -1);
        } else {
            if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_RIGHT, 1)) {
                EVENT_Trigger(nPlayer, kEventID_RotateRight, 0, -1);
            }
        }
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_FORWARD, 1)) {
            EVENT_Trigger(nPlayer, kEventID_MoveTargetForward, 0, -1);
        } else {
            if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_AIM_BACK, 1)) {
                EVENT_Trigger(nPlayer, kEventID_MoveTargetBack, 0, -1);
            }
        }
    }
    if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_KNEE_CAM_ZOOM, 1)) {
        GolfCamera_ZoomGreenCamera(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                   nPlayer);
    } else {
        GolfCamera_UnZoomGreenCamera(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                     nPlayer);
    }
    TARGET_UpdateMomentums(nPlayer);
}

static void STATEFUNC_KneeCamExit(int nPlayer) {
    int nView;
    if (GOLFERSTATE_GetPreviousState(nPlayer) == GS_SWING) {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SWING, nPlayer, nView);
    } else {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SHOT_SETUP, nPlayer,
                                       nView);
    }
}

static void STATEFUNC_GreenMorphInit(int nPlayer) {
    int nView = gPlayers[nPlayer].viewControllerID[0];
    CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_GREEN, nPlayer, nView);
    GUI_ToggleUI(nPlayer, 0);
}

// State 9: the putt-line view. Pops when neither INPUT_GREEN_MORPH nor INPUT_GREEN_MORPH_FROM_PIN is
// held and the view's vViewScale[1] is 1.0. For a human outside a replay, before the swing starts,
// the phantom takes a step and INPUT_RESET_SHOT re-plans: the game's 0x264 callback (with gpGame+0x284)
// or a putt aims at the pin, anything else re-chooses a target; then AIBrain_SetupShot, the break line,
// CHARANIM_ADDRESS.
static void STATEFUNC_GreenMorphUpdate(int nPlayer) {
    if (!(Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_GREEN_MORPH, 1))) {
        if (!(Input_ReadControlPad(gPlayers[nPlayer].Controller)
              & Input_uiMap(INPUT_GREEN_MORPH_FROM_PIN, 1))) {
            if (1.0f
                == ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0])->vViewScale[1]) {
                GOLFERSTATE_Pop(nPlayer);
                return;
            }
        }
    }
    if (PLR_IsAIPlayer(nPlayer)) return;
    if (gSession.bReplay != 0) return;
    if (gPlayers[nPlayer].swing.state != SW_IDLE_SWING) return;
    AICore_PhantomThink(nPlayer);
    if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_RESET_SHOT, 0)) {
        if (gpGame->bAllowShotReset != 0) {
            if (gpGame->pfnPickPrevTarget(nPlayer)) {
                AI_DefaultTarget(nPlayer);
            } else if (gPlayers[nPlayer].type == SHOT_TYPE_PUTT_e) {
                AI_DefaultTarget(nPlayer);
            } else {
                AI_ChooseTarget(nPlayer);
            }
            AIBrain_SetupShot(nPlayer, 1);
            BreakLine_Reset(gPlayers[nPlayer].viewControllerID[0]);
            Character_AlignShotWithTarget(nPlayer, 1, 1);
            CharacterState_ResetSKAState(gPlayers[nPlayer].pCharacterAnim);
            CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_ADDRESS);
            GUI_UpdateShotUIData();
            if (gSession.nSplitScreen != 0) {
                GUI_UpdateSplitScreenShot(gPlayers[nPlayer].nUISlot, 1);
            }
        }
        gpGame->pfnResetShot(nPlayer);
    } else {
        GM_CheckForShotChanges(nPlayer);
    }
}

static void STATEFUNC_GreenMorphExit(int nPlayer) {
    int  nView;
    ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0])->vViewScale[0] = 1.0f;
    ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0])->vViewScale[1] = 1.0f;
    ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0])->vViewScale[2] = 1.0f;
    PostFx_SetScreenDimmingPercentage(gPlayers[nPlayer].viewControllerID[0], 0.0f);
    if (GOLFERSTATE_GetPreviousState(nPlayer) == GS_SWING) {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SWING, nPlayer, nView);
    } else {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_SHOT_SETUP, nPlayer,
                                       nView);
    }
    GUI_ToggleUI(nPlayer, 1);
}

// State 12: the ball is away. In a replay with the kept ball unset, a special path; otherwise
// the ball as it lies is kept. CAMMODE_BALL_FLIGHT unless the golfer taps in, the
// lesson has no flight camera or the swing is in comic-book panels.
void STATEFUNC_SimulateInit(int nPlayer) {
    int     nView;
    Player* p;
    CameraController_t* pV;

    pV = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    p  = &gPlayers[nPlayer];
    if (gSession.bReplay != 0 && p->estimatedBall.state == PHYSICS_BALLSTATE_BallDead_e) {
        Emotion_PostShotUpdate(nPlayer, 1);
    } else {
        Mem_cpy(&p->estimatedBall, &p->ball, sizeof(PhysicsBall_t));
    }
    p->estimatedBall.playerID = -1;
    if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) != CHARANIM_TAP_IN &&
        Lessons_AllowFlightCamera()
        && !(u8)GolfCamera_bIs3ScreenCamOn()) {
        nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_BALL_FLIGHT, nPlayer,
                                       nView);
    }
    Emotion_PostBallEvent(nPlayer, BALLEMOTIONEVENT_HIT);
    GameEffects_ScriptedGameBreakerBallHitTrigger(nPlayer);
    gPlayers[nPlayer].tapInFound = 0;
    SW_UpdateVibration(nPlayer);
    CameraController_vResetDelayCounter(pV);
    CameraController_SetDelayCounter(pV, 0);
}

// State 12: the ball is in flight. Half a second after it stops (the view's delay counter,
// started here when the ball comes to rest): GM_PlayerTookShot, the replay stops, holed -> state 13,
// else state 14. A tap-in that stops becomes LIE_INCUP_e. The swing phase keeps running (the spin
// window); INPUT_DOUBLE_TIME and INPUT_HALF_TIME (any pad for a CPU) drive
// GameEffects_SetDoubleTime/GameEffects_SetHalfTime. A live human outside split screen (and not while
// GUI_IsPausedOrPostShotUIAnimating or Lessons_IsRunning): INPUT_REPLAY with a replay recorded (and the
// game allowing it) replays the shot (REPLAY_Play, state 11); INPUT_MULLIGAN with the mulligan allowed
// takes the shot back.
void STATEFUNC_SimulateUpdate(int nPlayer) {
    u8    bA = 0;
    u8    bB = 0;
    CameraController_t* pV;

    pV = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    if (GolfCamera_IsFreezeTimeActive()) return;
    GM_SimulateBallMovement(nPlayer);
    SW_UpdateVibration(nPlayer);
    if (CameraController_bIsDelayCounterOn(pV) && CameraController_fGetDelayCounter(pV) > 0.5f) {
        GM_PlayerTookShot(nPlayer);
        REPLAY_Stop();
        GameEffects_EndGameBreaker(nPlayer);
        if (gPlayers[nPlayer].ball.lie == LIE_INCUP_e) {
            GOLFERSTATE_Switch(GS_IN_THE_HOLE, nPlayer);
        } else {
            GOLFERSTATE_Switch(GS_SHOW_YARDAGE, nPlayer);
        }
        return;
    }
    if (!CameraController_bIsDelayCounterOn(pV)) {
        s32* pState = &gPlayers[nPlayer].ball.state;
        if (*pState == PHYSICS_BALLSTATE_BallWaiting_e || *pState == PHYSICS_BALLSTATE_BallOutOfBounds_e
            || *pState == PHYSICS_BALLSTATE_BallDead_e) {
            if (*pState != PHYSICS_BALLSTATE_BallOutOfBounds_e) {
                *pState = PHYSICS_BALLSTATE_BallDead_e;
            }
            if (gPlayers[nPlayer].replayFlags & REPLAYFLAG_TAP_IN) {
                gPlayers[nPlayer].ball.lie = LIE_INCUP_e;
            }
            CameraController_SetDelayCounter(pV, 1);
            return;
        }
    }
    SW_vUpdateSwing(nPlayer);
    Emotion_UpdateSuspenseMeter(nPlayer);
    if (gpGame->bAllowSpeedSlowButtons != 0 && !GameEffects_IsGameBreakerOn()) {
        if (PLR_IsAIPlayer(nPlayer)) {
            if (Input_AnyPadPressed(Input_uiMap(INPUT_DOUBLE_TIME, 1))) {
                bA = 1;
            } else if (Input_AnyPadPressed(Input_uiMap(INPUT_HALF_TIME, 1))) {
                bB = 1;
            }
        } else {
            if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_DOUBLE_TIME, 1)) {
                bA = 1;
            } else {
                if (Input_ReadControlPad(gPlayers[nPlayer].Controller)
                    & Input_uiMap(INPUT_HALF_TIME, 1)) {
                    bB = 1;
                }
            }
        }
        GameEffects_SetDoubleTime(bA, nPlayer);
        if (bA) {
            bB = 0;
        }
        GameEffects_SetHalfTime(bB, nPlayer);
    }
    if (PLR_IsAIPlayer(nPlayer)) return;
    if (gSession.nSplitScreen != 0) return;
    if (GUI_IsPausedOrPostShotUIAnimating(nPlayer)) return;
    if (Lessons_IsRunning()) return;
    if (gReplayData.bShotSaved != 0 && gpGame->bAllowReplays != 0) {
        if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_REPLAY, 0)) &&
            !(gPlayers[nPlayer].replayFlags & REPLAYFLAG_TAP_IN) &&
            (s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_CONCEDED && !GUI_IsAwardUIAnimating() &&
            !(gPlayers[nPlayer].pCharacterAnim->uCharFlags & CHARACTER_NOT_DRAWN)) {
            if (gPlayers[nPlayer].estimatedBall.state != PHYSICS_BALLSTATE_BallDead_e) {
                gPlayers[nPlayer].estimatedBall.state = PHYSICS_BALLSTATE_BallWaiting_e;
            }
            if (GolfCamera_IsMatrixCamActive()) {
                GolfCamera_DisableMatrixCam();
            }
            if (GolfCamera_IsSuperZoomCamActive()) {
                GolfCamera_DisableSuperZoomCam();
            }
            REPLAY_Play(nPlayer);
            GOLFERSTATE_Switch(GS_REPLAY_SWING, nPlayer);
            return;
        }
    }
    if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_MULLIGAN, 0)) &&
        !(gPlayers[nPlayer].replayFlags & REPLAYFLAG_TAP_IN) && GM_PlayerTakeMulligan(nPlayer)) {
        REPLAY_Stop();
        if (GolfCamera_IsMatrixCamActive()) {
            GolfCamera_DisableMatrixCam();
        }
        if (GolfCamera_IsSuperZoomCamActive()) {
            GolfCamera_DisableSuperZoomCam();
        }
    }
}

void STATEFUNC_SimulateExit(int nPlayer) {
    CameraController_t* pViewObj = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    GameEffects_SetDoubleTime(0, nPlayer);
    GameEffects_SetHalfTime(0, nPlayer);
    REPLAY_RecordStop();
    GUI_ShowReplayLogo(0);
    SW_KillVibration(nPlayer);
    GolfCamera_TurnOffComicCam(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                               nPlayer);
    CameraController_SetDelayCounter(pViewObj, 0);
}

static void STATEFUNC_InTheHoleInit(int nPlayer) {
    ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    Mem_cpy(&gPlayers[nPlayer].estimatedBall, &gPlayers[nPlayer].ball, sizeof(PhysicsBall_t));
    Emotion_UpdatePlayerEmotion(nPlayer);
    SitDev_QueueEvent(nPlayer, 0, SITDEV_EVENT_SHOT_OVER);
    lbl_80281E12 = 1;
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) {
        Emotion_SetAnimationType(nPlayer, POSTSHOTANIM_BEST);
    }
}

// State 13: holed out, the golfer reacts. On the first frame the view gets the remove-ball choice
// (GM_ChooseRemoveBallState) and the post-shot animation choice; with gpGame+0x294 (not
// while the view fades out) CHARANIM_REACTION plays or CAMMODE_IN_HOLE is cut to. When the remove-ball
// choice is set and the camera is not CAMMODE_IN_HOLE, flag bit 2 is set and it is state 17 (fade to
// remove ball). While CHARANIM_REACTION plays, CAMMODE_IN_HOLE is taken once the animation allows, and
// the reaction shot lines up.
static void STATEFUNC_InTheHoleUpdate(int nPlayer) {
    CameraController_t* pV = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);

    if (lbl_80281E12 != 0) {
        lbl_80281E12 = 0;
        GolfCamera_SetPostShowRemoveBall(pV, GM_ChooseRemoveBallState(nPlayer));
        if (GolfCamera_ShowPostRemoveBall(pV)) {
            GolfCamera_SetPostShowPostShotAnimations(pV, 1);
            return;
        }
        GolfCamera_SetPostShowPostShotAnimations(pV, GM_ShowPostShotAnimation(nPlayer));
        if (gpGame->nPostShotAnimationsMode != GM_ANIMS_OFF && pV->script.nFade != CAMFADE_OUT &&
            pV->script.nFade != CAMFADE_OUT_DONE) {
            if (!(gPlayers[nPlayer].replayFlags & REPLAYFLAG_TAP_IN)
                || Emotion_GetPredictedEmotionAnimationType(nPlayer) == POSTSHOTANIM_BEST) {
                if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) != CHARANIM_REACTION
                    && CharacterState_GetTargetSKAState(gPlayers[nPlayer].pCharacterAnim)
                            != CHARANIM_REACTION &&
                    GolfCamera_ShowPostShotAnimations(pV)) {
                    CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_REACTION);
                } else {
                    CameraController_SetCameraMode(pV, CAMMODE_IN_HOLE, nPlayer,
                                                   gPlayers[nPlayer].viewControllerID[0]);
                }
            }
        }
    }
    if (GolfCamera_ShowPostRemoveBall(pV) && pV->nCurCamera != CAMMODE_IN_HOLE && pV->script.nFade
        != CAMFADE_OUT
        && pV->script.nFade != CAMFADE_OUT_DONE) {
        gPlayers[nPlayer].replayFlags |= REPLAYFLAG_REMOVE_BALL;
        GOLFERSTATE_Switch(GS_FADE_TO_REMOVE_BALL, nPlayer);
        return;
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_REACTION &&
        pV->nCurCamera != CAMMODE_IN_HOLE
        && GM_GetModeType()
        != GM_Lessons_mode &&
        !SKABlender_IsNotSingleSKA(&gPlayers[nPlayer].pCharacterAnim->blend)) {
        CameraController_SetCameraMode(pV, CAMMODE_IN_HOLE, nPlayer, gPlayers[nPlayer].viewControllerID[0]);
    }
    if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_REACTION) {
        if ((Character_IsAnimationPaused(gPlayers[nPlayer].pCharacterAnim) != 0
             || Character_IsAnimationDone(gPlayers[nPlayer].pCharacterAnim) != 0) &&
            !GolfCamera_IsPostShotCamFinalCutDone(pV)) {
            GolfCamera_CutToGolferDoneAnimatingCam(pV, nPlayer);
        }
    }
    GM_DoPostShotInHoleUI(nPlayer);
}

static void STATEFUNC_ConcededInit(int nPlayer) {
    Vec4  vOffset = {0.0f, 0.0f, 0.0f, 0.5f};
    CameraController_t* pV = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    GolfCamera_AbortAllSpecialSwings(pV, nPlayer);
    CameraController_SetCameraMode(pV, CAMMODE_STILL, nPlayer, gPlayers[nPlayer].viewControllerID[0]);
    if (pV->script.nFade == CAMFADE_OUT || pV->script.nFade == CAMFADE_HOLD || pV->script.nFade
        == CAMFADE_OUT_DONE) {
        CameraController_FadeIn(pV, 0.25f, (f32*)&vOffset);
    }
}

static void STATEFUNC_ConcededUpdate(int nPlayer) {
    GM_DoPostShotInHoleUI(nPlayer);
}

static void STATEFUNC_ConcededExit(int nPlayer) {
}

// Show-yardage enter: keep a copy of the ball where it came to rest, update the emotion and raise
// the first-frame flag (lbl_80281E13).
static void STATEFUNC_ShowYardageInit(int nPlayer) {
    ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    Mem_cpy(&gPlayers[nPlayer].estimatedBall, &gPlayers[nPlayer].ball, sizeof(PhysicsBall_t));
    Emotion_UpdatePlayerEmotion(nPlayer);
    SitDev_QueueEvent(nPlayer, 0, SITDEV_EVENT_SHOT_OVER);
    lbl_80281E13 = 1;
}

const Vec4    lbl_80183620 = {0.0f, 0.0f, 0.0f, 0.5f};

// State 14: the ball has come to rest, not holed. First frame: the post-shot animation choice to
// the view, the reaction (CHARANIM_REACTION or CAMMODE_POST_SHOT) and a rumble tick. CAMMODE_POST_SHOT
// once the animation allows; the reaction shot lines up. Then, unless GUI_CheckMessageQue: without
// GUI_IsPostShotUIAnimating, once the fade has completed an OOB ball is replaced (low-IQ penalty)
// and the golfer's turn ends; before that, when the reaction animation is far enough along, it is
// state 15 (fade to tap-in) if a gimme is allowed, else a fade out starts. With
// GUI_IsPostShotUIAnimating: a human outside split screen can take a mulligan
// (INPUT_MULLIGAN, if allowed), watch the replay (INPUT_REPLAY, if recorded and allowed) or continue
// (any button, GUI_AdvancePostShotUI); a CPU continues on any button of any pad.
static void STATEFUNC_ShowYardageUpdate(int nPlayer) {
    CameraController_t* pV = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    Vec4  vOffset;

    if (lbl_80281E13 != 0) {
        GolfCamera_SetPostShowPostShotAnimations(pV, GM_ShowPostShotAnimation(nPlayer));
        if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) != CHARANIM_REACTION
            && CharacterState_GetTargetSKAState(gPlayers[nPlayer].pCharacterAnim) != CHARANIM_REACTION &&
            GolfCamera_ShowPostShotAnimations(pV)) {
            CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_REACTION);
        } else {
            CameraController_SetCameraMode(pV, CAMMODE_POST_SHOT, nPlayer,
                                           gPlayers[nPlayer].viewControllerID[0]);
        }
        SW_UpdateVibration(nPlayer);
        lbl_80281E13 = 0;
    }
    vOffset = lbl_80183620;
    if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_REACTION &&
        pV->nCurCamera != CAMMODE_POST_SHOT
        && GM_GetModeType()
        != GM_Lessons_mode &&
        !SKABlender_IsNotSingleSKA(&gPlayers[nPlayer].pCharacterAnim->blend)) {
        CameraController_SetCameraMode(pV, CAMMODE_POST_SHOT, nPlayer, gPlayers[nPlayer].viewControllerID[0]);
    }
    if ((Character_IsAnimationPaused(gPlayers[nPlayer].pCharacterAnim) != 0
         || Character_IsAnimationDone(gPlayers[nPlayer].pCharacterAnim) != 0) &&
        CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_REACTION
                && !GolfCamera_IsPostShotCamFinalCutDone(pV)) {
        GolfCamera_CutToGolferDoneAnimatingCam(pV, nPlayer);
    }
    if (GUI_CheckMessageQue()) return;
    if (!GUI_IsPostShotUIAnimating(nPlayer)) {
        if (CameraController_IsFadeOutDone(pV)) {
            if (gPlayers[nPlayer].lastShotOB != 0) {
                GM_ReplaceOOBBall(nPlayer);
            }
            GM_EndOfGolferTurn(nPlayer);
            return;
        }
        if (CameraController_IsFadeOn(pV)) return;
        if (!GolfCamera_IsPostShotCamFinalCutDone(pV)
            && CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_REACTION) {
            if (!(Character_GetAnimationTimeLeft(gPlayers[nPlayer].pCharacterAnim)
                      >= gpCamTuning->fFadeTime / 2.0f ||
                  pV->script.fScriptTime > 1.0f)) {
                return;
            }
        }
        STATEFUNC_OnPostShotUIDone_Empty(nPlayer);
        STATEFUNC_OnPostShotUIDone2_Empty(nPlayer);
        STATEFUNC_OnPostShotUIDone3_Empty();
        if (GM_CanPlayerTapIn(nPlayer)) {
            GOLFERSTATE_Switch(GS_FADE_TO_TAP_IN, nPlayer);
        } else {
            CameraController_FadeOut(pV, gpCamTuning->fFadeTime, (f32*)&vOffset);
        }
        return;
    }
    if (!PLR_IsAIPlayer(nPlayer) && gSession.nSplitScreen == 0) {
        if (gSession.bReplay == 0) {
            if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_MULLIGAN, 0)) {
                if (!GM_PlayerTakeMulligan(nPlayer)) return;
                GUI_HidePostShotUI(nPlayer);
                return;
            }
        }
        if (gReplayData.bShotSaved != 0) {
            if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_REPLAY, 0))
                && gpGame->bAllowReplays != 0 &&
                !(gPlayers[nPlayer].replayFlags & REPLAYFLAG_TAP_IN) &&
                (s8)GOLFERSTATE_GetCurrentState(nPlayer) != GS_CONCEDED &&
                !GUI_IsAwardUIAnimating() &&
                !(gPlayers[nPlayer].pCharacterAnim->uCharFlags & CHARACTER_NOT_DRAWN)) {
                lbl_80281E10 = 1;
                GUI_HidePostShotUI(nPlayer);
                REPLAY_Play(nPlayer);
                GOLFERSTATE_Switch(GS_REPLAY_SWING, nPlayer);
                return;
            }
        }
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ANY, 0)) {
            GUI_AdvancePostShotUI(nPlayer);
        }
    } else if (!PLR_IsAIPlayer(nPlayer)) {
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ANY, 0)) {
            GUI_AdvancePostShotUI(nPlayer);
        }
    } else {
        if (Input_AnyPadPressed(Input_uiMap(INPUT_ANY, 0))) {
            GUI_AdvancePostShotUI(nPlayer);
        }
    }
}

static void STATEFUNC_ShowYardageExit(int nPlayer) {
    if (gPlayers[nPlayer].usedMulligan == 0 && lbl_80281E10 == 0) {
        GM_BumpBallForObstructions(nPlayer);
    }
    lbl_80281E10 = 0;
}

// State 15 (fade to tap-in), entered only when a gimme is allowed: plan the tap-in from where the
// ball lies. The ball position is saved, the player's ball is moved to the lie, AIBrain_InitialSetup
// runs, and the ball position is put back.
static void STATEFUNC_FadeToTapInInit(int nPlayer) {
    Vec4 vOffset = {0.0f, 0.0f, 0.0f, 0.5f};
    f32  vSaved[4];
    fn_80062B64(nPlayer);
    fn_80062B60(nPlayer);
    CameraController_FadeOut(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]), 0.75f,
                             (f32*)&vOffset);
    vec4flt_Copy3(gPlayers[nPlayer].Pos, vSaved);
    vec4flt_Copy3(gPlayers[nPlayer].ball.location, gPlayers[nPlayer].Pos);
    AIBrain_InitialSetup(nPlayer, 0);
    vec4flt_Copy3(vSaved, gPlayers[nPlayer].Pos);
    gPlayers[nPlayer].tapInCheat = 0;
    gPlayers[nPlayer].tapInFound = 0;
}

// State 15 (fade to tap-in): while the camera moves, the CPU's rehearsal runs on the player -
// human or not, made a CPU for the call, with Physics_SetSimFullCup on - until it solves the tap-in.
// When the camera finishes: solved -> camera move and state 16 (the tap-in is played for the player);
// not yet -> the turn ends (GM_EndOfGolferTurn) unless it had been solved before.
static void STATEFUNC_FadeToTapInUpdate(int nPlayer) {
    Vec4  vOffset = {0.0f, 0.0f, 0.0f, 0.5f};
    f32   vSaved[4];

    Physics_SetSimFullCup(1);
    if (gPlayers[nPlayer].tapInFound == 0) {
        int  nController = gPlayers[nPlayer].Controller;
        gPlayers[nPlayer].Controller = PLR_CONTROLLER_AI_e;
        vec4flt_Copy3(gPlayers[nPlayer].Pos, vSaved);
        vec4flt_Copy3(gPlayers[nPlayer].ball.location, gPlayers[nPlayer].Pos);
        gPlayers[nPlayer].tapInFound = AIBrain_Think(nPlayer, NULL, 1, CPU_TOLERANCE);
        vec4flt_Copy3(vSaved, gPlayers[nPlayer].Pos);
        gPlayers[nPlayer].Controller = nController;
    }
    if (CameraController_IsFadeDone(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]))) {
        if (gPlayers[nPlayer].tapInFound != 0) {
            CameraController_HoldFadeColor(
                    ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                           (f32*)&vOffset);
            GOLFERSTATE_Switch(GS_TAP_IN, nPlayer);
            gPlayers[nPlayer].tapInCheat = 1;
        } else {
            if (gPlayers[nPlayer].tapInCheat == 0) {
                GM_EndOfGolferTurn(nPlayer);
            }
            CameraController_HoldFadeColor(
                    ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                           (f32*)&vOffset);
        }
    }
    Physics_SetSimFullCup(0);
}

static void STATEFUNC_FadeToTapInExit(int nPlayer) {
}

static void STATEFUNC_TapInInit(int nPlayer) {
    GM_MovePlayerToBall(nPlayer);
    CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_TAP_IN);
    STATEFUNC_ClearReactionClip(gPlayers[nPlayer].pCharacterAnim);
    STATEFUNC_ClearTapInClip(gPlayers[nPlayer].pCharacterAnim);
    Character_SelectGameClub(gPlayers[nPlayer].pCharacterAnim, gPlayers[nPlayer].club);
    Character_SelectGameShotType(gPlayers[nPlayer].pCharacterAnim, gPlayers[nPlayer].type);
    Character_AlignShotWithTarget(nPlayer, 1, 1);
    gPlayers[nPlayer].replayFlags |= REPLAYFLAG_TAP_IN;
    gPlayers[nPlayer].distanceToPin = GameAnalysis_GetCurrentDistanceToPin(nPlayer);
    GUI_HideAllHelpTips();
    ViewController_GetIndexedViewController(gPlayers[nPlayer].viewControllerID[0])->bFlagOut = 1;
}

// State 16: a shot the game plays for the player. With CHARANIM_TAP_IN running and CAMMODE_SWING
// set (not while the view fades or is covered), at the ball hit (SKATAG_BALL_HIT; at once if there is
// none) the launch is made with the controller set to the CPU for the call (so no error), then it is
// state 12.
static void STATEFUNC_TapInUpdate(int nPlayer) {
    int        nController;
    Vec4       vOffset = {0.0f, 0.0f, 0.0f, 0.5f};
    CameraController_t* pV = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    Character* pChar   = gPlayers[nPlayer].pCharacterAnim;

    if (CharacterState_GetCurrentSKAState(pChar) != CHARANIM_TAP_IN) return;
    if (pV->nCurCamera != CAMMODE_SWING) {
        CameraController_SetCameraMode(pV, CAMMODE_SWING, nPlayer, gPlayers[nPlayer].viewControllerID[0]);
        CameraController_FadeIn(pV, 0.75f, (f32*)&vOffset);
    }
    if (pV->script.nFade == CAMFADE_OUT) return;
    if (pV->script.nFade == CAMFADE_OUT_DONE) return;
    if (pV->script.nFade == CAMFADE_HOLD) return;
    if (Character_IsTagValid(pChar, SKATAG_BALL_HIT)) {
        if (!Character_CheckTag(pChar, SKATAG_BALL_HIT)) return;
        Character_ResetTag(pChar, SKATAG_BALL_HIT);
        nController  = gPlayers[nPlayer].Controller;
        gPlayers[nPlayer].Controller = PLR_CONTROLLER_AI_e;
        SW_vImpact(nPlayer);
        gPlayers[nPlayer].Controller = nController;
        Gaud_SwingBallHit((u8)nPlayer);
        REPLAY_ResetController(nPlayer, nController);
        GOLFERSTATE_Switch(GS_SIMULATE, nPlayer);
    } else {
        nController  = gPlayers[nPlayer].Controller;
        gPlayers[nPlayer].Controller = PLR_CONTROLLER_AI_e;
        SW_vImpact(nPlayer);
        gPlayers[nPlayer].Controller = nController;
        Gaud_SwingBallHit((u8)nPlayer);
        REPLAY_ResetController(nPlayer, nController);
        GOLFERSTATE_Switch(GS_SIMULATE, nPlayer);
    }
}

static void STATEFUNC_TapInExit(int nPlayer) {
}

static void STATEFUNC_FadeToRemoveBallInit(int nPlayer) {
    Vec4 vOffset = {0.0f, 0.0f, 0.0f, 0.5f};
    CameraController_FadeOut(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]), 0.5f,
                             (f32*)&vOffset);
}

static void STATEFUNC_FadeToRemoveBallUpdate(int nPlayer) {
    Vec4 vOffset = {0.0f, 0.0f, 0.0f, 0.5f};
    if (CameraController_IsFadeDone(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]))) {
        CameraController_HoldFadeColor(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                       (f32*)&vOffset);
        GOLFERSTATE_Switch(GS_REMOVE_BALL, nPlayer);
    }
}

static void STATEFUNC_FadeToRemoveBallExit(int nPlayer) {
}

// State 18: holed out. The ball goes to the pin, the lie becomes LIE_INCUP_e, CHARANIM_REMOVE_BALL.
static void STATEFUNC_RemoveBallInit(int nPlayer) {
    PhysicsBall_t* pBall       = &gPlayers[nPlayer].ball;
    PhysicsBall_t* pBallBefore = &gPlayers[nPlayer].estimatedBall;
    int  nPinSet;
    TGD_TerrainInfo* pCourse;
    Mem_cpy(pBallBefore, pBall, sizeof(PhysicsBall_t));
    Emotion_UpdatePlayerEmotion(nPlayer);
    nPinSet = Game_CurrentPinSet();
    pCourse = Ter_GetTGD();
    if (pCourse != NULL) {
        Character_SetPosition(gPlayers[nPlayer].pCharacterAnim, &pCourse->pin[nPinSet].x, 1);
        Physics_DropBall(pBall, &pCourse->pin[nPinSet].x);
        gPlayers[nPlayer].ball.lie = LIE_INCUP_e;
        vec4flt_Copy3(pBall->location, pBallBefore->location);
    }
    CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_REMOVE_BALL);
}

// State 18, holed out: CHARANIM_REMOVE_BALL, the golfer picks the ball out of the cup and tosses it.
// While the ball is in the hand it follows the hand bone (kept at least a real ball's radius,
// 0.84 in, above the ground). From the animation's SKATAG_BALL_PICKED_UP it follows the hand, and at a
// later SKATAG_BALL_RELEASED it is thrown: a real launch of the kept ball along the hand's motion, at
// 0.5 x 60 x 60 x FRAME_RATE x (yards moved / 1760) - the hand's speed in miles per hour, halved. Then
// the thrown ball is stepped 20 ticks a frame and the live ball follows it. CAMMODE_IN_HOLE (with a fade
// in) once CHARANIM_REMOVE_BALL runs.
static void STATEFUNC_RemoveBallUpdate(int nPlayer) {
    CameraController_t* pV = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    Vec4  vOffset = {0.0f, 0.0f, 0.0f, 0.5f};
    PhysicsBall_t* pBall;
    f32   vDir[4];
    f32   vPos[4];
    f32   fGround, fSpeed;

    if (CharacterState_GetCurrentSKAState(gPlayers[nPlayer].pCharacterAnim) == CHARANIM_REMOVE_BALL &&
        pV->nCurCamera != CAMMODE_IN_HOLE) {
        int nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_IN_HOLE, nPlayer,
                                       nView);
        CameraController_FadeIn(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]), 0.75f,
                                (f32*)&vOffset);
    }
    if (Character_IsHoldingBall(gPlayers[nPlayer].pCharacterAnim)) {
        pBall = &gPlayers[nPlayer].ball;
        vec4flt_Copy3(
                gPlayers[nPlayer].pCharacterAnim->pModel->pMatrices[SKEL_GetBoneIDIndex(
                             gPlayers[nPlayer].pCharacterAnim->pModel,
                                                                              SKEL_BONE_GBALL1)][3],
                      gPlayers[nPlayer].ball.location);
        vec4flt_Copy3(pBall->location, vPos);
        vPos[1] += 30.0f;
        fGround = Ter_GetSupportingGroundHeight(Ter_GetTGD(), vPos);
        if (!(fGround < TER_MIN_GROUND_HEIGHT)) {
            if (gPlayers[nPlayer].ball.location[1] - gRealBallRadiusInches / 36.0f < fGround) {
                gPlayers[nPlayer].ball.location[1] = fGround + gRealBallRadiusInches / 36.0f;
            }
        }
    } else if (gSession.fFrameTime > 0.0f) {
        if (Character_IsTagValid(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_PICKED_UP)
            && Character_CheckTag(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_PICKED_UP)) {
            Player* p     = &gPlayers[nPlayer];
            PhysicsBall_t*   pB    = &p->ball;
            f32*    pPrev = p->ball.lastLocation;
            vec4flt_Copy3(pB->location, pPrev);
            Character_GetBallOnFingerPosition(gPlayers[nPlayer].pCharacterAnim, pB->location);
            if (Character_CheckTag(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_RELEASED)) {
                f32 fT4 = Character_GetTagTime(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_PICKED_UP);
                if (Character_GetTagTime(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_RELEASED) > fT4) {
                    fn_80062DDC(pB->location, pPrev, vDir);
                    fSpeed = (f32)Math_Sqrt(LLMath_LengthSquared3(vDir));
                    if (0.0f != vDir[0] || 0.0f != vDir[1] || 0.0f != vDir[2]) {
                        LLMath_Normalize3(vDir, vDir);
                    }
                    fSpeed = 60.0f * (60.0f * (FRAME_RATE * (fSpeed / 1760.0f)));
                    fSpeed = fSpeed / 2.0f;
                    Character_ResetTag(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_PICKED_UP);
                    gPlayers[nPlayer].estimatedBall.bHoled = 0;
                    Physics_ThrowBall(&p->estimatedBall, fSpeed, vDir, pB->location);
                }
            }
        }
        if (Character_IsTagValid(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_RELEASED)
            && Character_CheckTag(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_RELEASED)) {
            f32 fT4 = Character_GetTagTime(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_PICKED_UP);
            if (Character_GetTagTime(gPlayers[nPlayer].pCharacterAnim, SKATAG_BALL_RELEASED) > fT4) {
                s32 nState = gPlayers[nPlayer].estimatedBall.state;
                if (nState != PHYSICS_BALLSTATE_BallWaiting_e
                    && nState != PHYSICS_BALLSTATE_BallOutOfBounds_e
                    && nState != PHYSICS_BALLSTATE_BallDead_e) {
                    Player* p;
                    PhysicsBall_t*   pKept;
                    Physics_SetSimulating(1);
                    p     = &gPlayers[nPlayer];
                    pKept = &p->estimatedBall;
                    Physics_Simulate(pKept, BALL_STEP_SIMU_TICKS);
                    vec4flt_Copy3(pKept->location, p->ball.location);
                    Physics_SetSimulating(0);
                }
            }
        }
    }
    GM_DoPostShotInHoleUI(nPlayer);
}

const Vec4    lbl_80183690 = {0.0f, 0.0f, 0.0f, 0.5f};

static void STATEFUNC_RemoveBallExit(int nPlayer) {
    CameraController_t* pV;
    Vec4  vOffset;
    pV      = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    vOffset = lbl_80183690;
    Mem_cpy(&gPlayers[nPlayer].estimatedBall, &gPlayers[nPlayer].ball, sizeof(PhysicsBall_t));
    if (pV->script.nFade == CAMFADE_HOLD) {
        CameraController_FadeIn(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]), 0.75f,
                                (f32*)&vOffset);
    }
}

static void STATEFUNC_WaitInit(int nPlayer) {
    if (ViewController_GetActivePlayerNumber(gPlayers[nPlayer].viewControllerID[0]) == nPlayer) {
        int nView = gPlayers[nPlayer].viewControllerID[0];
        CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_STILL, nPlayer, nView);
    }
    Emotion_UpdatePlayerEmotion(nPlayer);
}

static void STATEFUNC_WaitUpdate(int nPlayer) {
    CameraController_IsFadeOn(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]));
}

// State 20: the hole flyover. kEventID_FlyByEvent, CAMMODE_FLY_BY full screen with a fade in on this
// player's view, every other player's views detached, this player attached to both of its views, moved to
// the ball, AIBrain_InitialSetup with the character updated, animation 1.
static void STATEFUNC_InitialFlyByInit(int nPlayer) {
    Vec4  vOffset = {0.0f, 0.0f, 0.0f, 0.5f};
    int   i, k;

    EVENT_Trigger(nPlayer, kEventID_FlyByEvent, 0, -1);
    ViewController_TurnOnViewController(gPlayers[nPlayer].viewControllerID[0], 1);
    CameraController_SetCameraMode(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                   CAMMODE_FLY_BY,
                                   nPlayer,
                                   gPlayers[nPlayer].viewControllerID[0]);
    CameraController_FadeIn(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]), 0.5f,
                            (f32*)&vOffset);
    GolfCamera_SetCameraMatrixMode(0);
    ViewController_SaveViewportRect(gPlayers[nPlayer].viewControllerID[0]);
    VM_vSetViewportRect(
            RC_spGetRenderCtxViewport(
                    ViewController_GetRenderContext(gPlayers[nPlayer].viewControllerID[0])), 0.0f, 0.0f,
                1.0f, 1.0f);
    for (i = 0; i < gNumPlayersSetUp; i++) {
        for (k = 0; k < 2; k++) {
            if (gPlayers[i].viewControllerID[k] != gPlayers[nPlayer].viewControllerID[0]) {
                ViewController_TurnOnViewController(gPlayers[i].viewControllerID[k], 0);
            }
        }
    }
    for (k = 0; k < 2; k++) {
        ViewController_SetActivePlayerNumber(gPlayers[nPlayer].viewControllerID[k], nPlayer);
    }
    DF_TurnOff(nPlayer);
    GM_MovePlayerToBall(nPlayer);
    AIBrain_InitialSetup(nPlayer, 1);
    Character_PrepareForRendering(nPlayer);
    Character_AlignShotWithTarget(nPlayer, 1, 1);
    CharacterState_ResetSKAState(gPlayers[nPlayer].pCharacterAnim);
    CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_PRESHOT);
    Ter_StartCrowdCheerAnimation(1.0f, 12.0f, 0.1f);
    GameEffects_ResetGameEffectSettings();
    for (i = 0; i < gNumPlayersSetUp; i++) {
        ViewController_GetIndexedViewController(gPlayers[i].viewControllerID[0])->bFlagOut = 0;
    }
}

// State 20 (the hole flyover): pops when the option skips cameras, the camera finishes, or any button
// is pressed on any pad (Input_AnyPadPressed); the confirm hooks (fn_80062B88, fn_80062B7C) return 1.
static void STATEFUNC_InitialFlyByUpdate(int nPlayer) {
    u8 bDone = 0;
    if (gSession.bDemo == 0 || !Input_AnyPadPressed(0)) {
        if (gSession.options.bSkipCameras) {
            bDone = 1;
        } else if (CameraController_IsFlybyDone(
                       ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]))) {
            bDone = 1;
        } else if (!Lessons_IsRunning()) {
            if (Input_AnyPadPressed(Input_uiMap(INPUT_ANY, 0)) || fn_80062B90()) {
                if (fn_80062B88(nPlayer)) {
                    bDone = 1;
                    STATEFUNC_NotifySkipOrQuit_Empty(0);
                    Gaud_StopComment();
                } else if (fn_80062B7C()) {
                    STATEFUNC_NotifySkipOrQuit_Empty(0);
                }
            }
        }
    }
    if (bDone) {
        GOLFERSTATE_Pop(nPlayer);
    }
}

// Leaving state 20: every set-up player's view takes this view's camera.
static void STATEFUNC_InitialFlyByExit(int nPlayer) {
    int   i;
    CameraController_t* pSrc;
    CameraController_t* pDst;
    ViewController_RestoreViewportRect(gPlayers[nPlayer].viewControllerID[0]);
    pSrc = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]);
    for (i = 0; i < gNumPlayersSetUp; i++) {
        pDst = ViewController_GetCameraControl(gPlayers[i].viewControllerID[0]);
        ViewController_TurnOnViewController(gPlayers[i].viewControllerID[0], 1);
        pDst->script.nFade       = pSrc->script.nFade;
        pDst->script.fFadeLength = pSrc->script.fFadeLength;
        LLMath_CopyVec(pSrc->script.vFadeColor, pDst->script.vFadeColor);
        pDst->script.fFadeTime   = pSrc->script.fFadeTime;
    }
    gpGame->pfnInitialFlyByDone(nPlayer);
}

// State 21: each of the player's views saves its camera mode and takes CAMMODE_FLY_BY.
static void STATEFUNC_MidHoleFlyByInit(int nPlayer) {
    CameraController_t* pV;
    int   nView;
    int   k, j;
    u8    bShared;
    EVENT_Trigger(nPlayer, kEventID_FlyByEvent, 0, -1);
    for (k = 0; k < 2; k++) {
        pV      = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[k]);
        bShared = 0;
        for (j = 0; j < k; j++) {
            if (pV == ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[j])) {
                bShared = 1;
            }
        }
        if (!bShared) {
            pV->nSavedCamera = pV->nCurCamera;
            nView = gPlayers[nPlayer].viewControllerID[k];
            CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_FLY_BY, nPlayer,
                                           nView);
        }
    }
    GolfCamera_SetCameraMatrixMode(0);
    GUI_ToggleUI(nPlayer, 0);
    DF_TurnOff(nPlayer);
    GameEffects_Pause(1);
}

// State 21 (a camera flyover): over when the option skips cameras, the camera finishes, or a
// button is pressed (any pad for a CPU's shot). While Lessons_IsRunning() it waits
// for the camera unless cameras are skipped.
static void STATEFUNC_MidHoleFlyByUpdate(int nPlayer) {
    u8  bDone = 0;
    u32 uMask;
    if (gSession.options.bSkipCameras) {
        bDone = 1;
    } else if (Lessons_IsRunning()) {
        return;
    }
    if (CameraController_IsFlybyDone(
            ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]))) {
        bDone = 1;
    } else if (!PLR_IsAIPlayer(nPlayer)) {
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_ANY, 0)) {
            bDone = 1;
            Gaud_StopComment();
        }
    } else {
        if (Input_AnyPadPressed(Input_uiMap(INPUT_ANY, 0))) {
            bDone = 1;
            Gaud_StopComment();
        }
    }
    if (bDone) {
        GOLFERSTATE_Pop(nPlayer);
    }
}

// Each of the player's two views goes back to its saved camera, unless an earlier view of the
// player's is the same view.
static void STATEFUNC_MidHoleFlyByExit(int nPlayer) {
    CameraController_t* pV;
    int   nView;
    int   k, j;
    u8    bShared;
    for (k = 0; k < 2; k++) {
        pV      = ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[k]);
        bShared = 0;
        for (j = 0; j < k; j++) {
            if (pV == ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[j])) {
                bShared = 1;
            }
        }
        if (!bShared) {
            nView = gPlayers[nPlayer].viewControllerID[k];
            CameraController_SetCameraMode(ViewController_GetCameraControl(nView), pV->nSavedCamera,
                                           nPlayer, nView);
        }
    }
    GUI_ToggleUI(nPlayer, 1);
    GameEffects_Pause(0);
}

// State 22: placing the ball (a drop). Pos is put on the ground: the upper of the two ground
// heights under it, unless there is none or it is more than 0.25 above the ball; then the lower one
// (or the ball's own height if that is missing too). Then AIBrain_InitialSetup with the character
// told, the think timer cleared, CAMMODE_PLACE_BALL, boost and spin reset.
static void STATEFUNC_PlaceBallInit(int nPlayer) {
    f32         fTmp[4];
    f32         fLow, fHigh;
    int         i;
    TGD_TerrainInfo* pCourse;

    gSession.bReplay = 0;
    vec4flt_Copy3(gPlayers[nPlayer].ball.location, gPlayers[nPlayer].Pos);
    pCourse = Ter_GetTGD();
    if (pCourse != NULL) {
        f32 fY;
        Ter_GetEnclosingGroundHeight(pCourse, gPlayers[nPlayer].Pos, &fLow, &fHigh);
        fY = fHigh;
        if (TER_NO_GROUND == fHigh || fHigh > 0.25f + gPlayers[nPlayer].Pos[1]) {
            fY = fLow;
            if (TER_NO_GROUND == fLow) {
                fY = gPlayers[nPlayer].Pos[1];
            }
        }
        gPlayers[nPlayer].Pos[1] = fY;
    }
    AIBrain_InitialSetup(nPlayer, 1);
    gPlayers[nPlayer].timer = 0.0f;
    Character_AlignShotWithTarget(nPlayer, 1, 1);
    CharacterState_ResetSKAState(gPlayers[nPlayer].pCharacterAnim);
    GameEffects_ResetGameEffectSettings();
    GM_ClearShotBonusStats(nPlayer);
    PlaceBall_ResetMomentums(nPlayer);
    Emotion_UpdatePlayerEmotion(nPlayer);
    ViewController_GetIndexedViewController(gPlayers[nPlayer].viewControllerID[0])->bFlagOut = 1;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (gPlayers[i].playercut == 0 && gPlayers[i].viewControllerID[0]
            == gPlayers[nPlayer].viewControllerID[0] &&
            gPlayers[i].ball.lie != 10 && gPlayers[i].ball.lie != LIE_GREEN_e &&
            gPlayers[i].ball.lie != LIE_INCUP_e) {
            ViewController_GetIndexedViewController(gPlayers[nPlayer].viewControllerID[0])->bFlagOut = 0;
        }
    }
    DF_TurnOff(nPlayer);
    CameraController_SetCameraMode(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                   CAMMODE_PLACE_BALL,
                                   nPlayer,
                                   gPlayers[nPlayer].viewControllerID[0]);
    LLMath_CopyVec(gPlayers[nPlayer].Pos, fTmp);
    PlaceBall_Set(nPlayer, fTmp);
    PlaceBall_SetupTarget(nPlayer);
    SW_vClearBoosts(nPlayer);
}

// State 22 every frame. INPUT_DROP_BALL with the "ball can be placed" flag: the ball is dropped at the
// placement point (the tee box gets Physics_InitBall too), Pos follows it, and it is state
// 1 (pre-shot). Otherwise the cursor moves, the INPUT_PLACE_BALL_ buttons fire the kEventID_PlaceBall
// events, and INPUT_MULLIGAN off the tee takes a mulligan (if allowed).
static void STATEFUNC_PlaceBallUpdate(int nPlayer) {
    if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_DROP_BALL, 0)) {
        PhysicsBall_t*   pBall;
        Player* p = &gPlayers[nPlayer];
        if (p->BPtargetFlags & BPTARGET_CAN_PLACE) {
            pBall = &p->ball;
            if (Physics_DropBall(pBall, p->BPtargetPos)) {
                if (gSurfaceTypes[gPlayers[nPlayer].ball.surfaceID].lieID == SURFCLASS_TEE_e) {
                    Physics_InitBall(pBall, pBall->location, nPlayer);
                }
                LLMath_CopyVec(pBall->location, p->Pos);
                GOLFERSTATE_Switch(GS_PRE_SHOT, nPlayer);
            }
        }
    } else {
        GameModePractice_ReadPlaceBallSticks(nPlayer);
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_PLACE_BALL_LEFT, 1)) {
            EVENT_Trigger(nPlayer, kEventID_PlaceBallRotateLeft, 0, -1);
        } else {
            if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_PLACE_BALL_RIGHT, 1)) {
                EVENT_Trigger(nPlayer, kEventID_PlaceBallRotateRight, 0, -1);
            }
        }
        if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_PLACE_BALL_FORWARD, 1)) {
            EVENT_Trigger(nPlayer, kEventID_PlaceBallMoveTargetForward, 0, -1);
        } else {
            if (Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_PLACE_BALL_BACK, 1)) {
                EVENT_Trigger(nPlayer, kEventID_PlaceBallMoveTargetBack, 0, -1);
            }
        }
        if ((Input_ReadControlPad(gPlayers[nPlayer].Controller) & Input_uiMap(INPUT_MULLIGAN, 0)) &&
            gPlayers[nPlayer].ball.lie != 0 && GM_PlayerTakeMulligan(nPlayer)) {
            Character_PrepareForRendering(nPlayer);
            TARGET_SetupTarget(nPlayer);
        }
    }
    PlaceBall_UpdateMomentums(nPlayer, 1.0f);
}

static void STATEFUNC_PlaceBallExit(int nPlayer) {
    GUI_ShowToggleFullScreenUI(1);
}

static void fn_80062B60(int nPlayer) {
}

static void fn_80062B64(int nPlayer) {
}

static void fn_80062B68(int nPlayer) {
}

static void fn_80062B6C(int nPlayer) {
}

void STATEFUNC_OnPostShotUIDone3_Empty(void) {
}

void STATEFUNC_OnPostShotUIDone2_Empty(int nPlayer) {
}

void STATEFUNC_OnPostShotUIDone_Empty(int nPlayer) {
}

static u8 fn_80062B7C(void) {
    return 1;
}

// Does nothing. Called with 0 when a button is pressed during the hole flyover, and with 6 when a
// player leaves an online round.
void STATEFUNC_NotifySkipOrQuit_Empty(int a) {
}

static u8 fn_80062B88(int nPlayer) {
    return 1;
}

static u8 fn_80062B90(void) {
    return 0;
}

// Marks a tag of the character's clip as not set, so that Character_CheckTag no longer finds it.
int Character_ResetTag(Character* pChar, u64 tag) {
    pChar->aTags[(int)tag].bSet = 0;
    return 0;
}

// Whether the clip has reached a tag: the tag is set and the animation is at or past its time.
int Character_CheckTag(Character* pChar, u64 tag) {
    if (pChar->aTags[(int)tag].bSet != 0 && pChar->anim.fTime >= pChar->aTags[(int)tag].fTime) {
        return 1;
    }
    return 0;
}

// Forgets the character's tap-in clip, so the next tap-in picks one again.
static void STATEFUNC_ClearTapInClip(Character* pChar) {
    if (pChar != NULL) {
        pChar->pTapInClip = NULL;
    }
}

// Forgets the character's reaction clip, so the next reaction picks one again.
static void STATEFUNC_ClearReactionClip(Character* pChar) {
    if (pChar != NULL) {
        pChar->pReactionClip = NULL;
    }
}

// Whether the animation has reached its end.
int Character_IsAnimationDone(Character* pChar) {
    return pChar->anim.uFlags & SKATIME_AT_END;
}

// Whether the animation is held where it is.
int Character_IsAnimationPaused(Character* pChar) {
    return pChar->anim.uFlags & SKATIME_HELD;
}

// How far the animation still has to run.
f32 Character_GetAnimationTimeLeft(Character* pChar) {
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

static void fn_80062D98(void) {
    FstPart_StopPoolEmitters();
}

static void CameraController_SetDelayCounter(CameraController_t* pView, int bOn) {
    pView->bDelayCounterOn = bOn;
}

static void CameraController_vResetDelayCounter(CameraController_t* pView) {
    pView->fDelayCounter = 0.0f;
}

static f32 CameraController_fGetDelayCounter(CameraController_t* pView) {
    return pView->fDelayCounter;
}

static u8 CameraController_bIsDelayCounterOn(CameraController_t* pView) {
    return pView->bDelayCounterOn;
}

// a - b over three floats (paired singles; the third is a single).
static asm void fn_80062DDC(register f32* pA, register f32* pB, register f32* pOut) {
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
