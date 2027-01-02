// event.c: the game's event handlers. EVENT_Trigger calls the handler for an event number from the
// file's table (gEventHandlers), one EVENT_ handler per moment of the round: a hole or turn starting,
// the club, shot-kind and aim buttons, the swing, each moment of the ball's flight and landing,
// GameBreakers, unlocks. A handler moves the camera, plays audio, tells the lessons (Lessons_OnEvent
// can hold back what the handler does) and mostly passes the moment on to the commentary scripts
// (SitDev_QueueEvent).

#include "game.h"
#include "terrain.h"
#include "dynobj.h"
#include "sitdev.h"
#include "greengrid.h"
#include "core/easb.h"
#include "core/gameaudio.h"
#include "game/modes/mode26.h"
#include "psmgr.h"

u32 gEventIdleSeconds;                      // seconds counted by EVENT_Idle this round

static void NextShotType(int nPlayer);
static void EVENT_FirstBounceDefault(int nPlayer);
static void EVENT_FirstBounceOnline(int nPlayer);
static void EVENT_BallStopDefault(int nPlayer);
static void EVENT_BallStopOnline(int nPlayer);
static int  GameEffects_GetCurrentTriggerType(void);

// At the start of a round (GO_vInitIG): zeroes the count of seconds EVENT_Idle keeps.
void EVENT_InitForGame(void) {
    gEventIdleSeconds = 0;
}

// EVENT_BREAKLINE_PASSED_CUP (GoBreakLine.c: the putt's break line passed the cup): queues a situation event
// for the commentary scripts (SitDev_QueueEvent) unless a lesson blocks it.
static void EVENT_BreaklinePassedCup(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, EVENT_BREAKLINE_PASSED_CUP)) {
        SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_BREAKLINE_PASSED_CUP);
    }
}

// EVENT_BREAKLINE_DONE (GoBreakLine.c: the putt's break line is drawn to its end): does nothing.
static void EVENT_BreaklineDone(int nPlayer, int nEvent, void* pData, int nArg) {
}

// kEventID_BeginHole (GM_InitForHole: a hole begins): queues a situation event for the commentary scripts
// unless a lesson blocks it.
static void EVENT_BeginHole(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, kEventID_BeginHole)) {
        SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_BEGIN_HOLE);
    }
}

// kEventID_EndHole (a hole is over): queues a situation event for the commentary scripts unless a lesson
// blocks it, then always Gaud_EndHole.
static void EVENT_EndHole(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, kEventID_EndHole)) {
        SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_END_HOLE);
    }
    Gaud_EndHole();
}

// Event 2 (GameUICommands.c: the hole is restarted): clears the swing boosts of all five players
// (SW_vClearBoosts).
static void EVENT_RestartHole(int nPlayer, int nEvent, void* pData, int nArg) {
    int i = 0;

    do {
        SW_vClearBoosts(i);
        i++;
    } while (i < NUM_PLAYER_SLOTS);
}

// kEventID_BeginTurn (a player's turn begins): queues a situation event for the commentary scripts unless a
// lesson blocks it, then always hands out the animation stream slots (AnimStream_AssignSlots).
static void EVENT_BeginTurn(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, kEventID_BeginTurn)) {
        SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_BEGIN_TURN);
    }
    AnimStream_AssignSlots();
}

// kEventID_EndTurn (a player's turn is over): only tells the lessons (their answer is not used).
static void EVENT_EndTurn(int nPlayer, int nEvent, void* pData, int nArg) {
    Lessons_OnEvent(nPlayer, kEventID_EndTurn);
}

// kEventID_ShotSetup (the shot is set up): queues a situation event for the commentary scripts unless a
// lesson blocks it.
static void EVENT_ShotSetup(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, kEventID_ShotSetup)) {
        SitDev_QueueEvent(nPlayer, 7, SITDEV_EVENT_SHOT_SETUP);
    }
}

// kEventID_PreSwing (just before the swing): queues a situation event for the commentary scripts unless a
// lesson blocks it.
static void EVENT_PreSwing(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, kEventID_PreSwing)) {
        SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_PRE_SWING);
    }
}

// Event 8: does nothing (nothing fires it).
static void EVENT_Delay(int nPlayer, int nEvent, void* pData, int nArg) {
}

// Event 9 (Swing.c: a practice swing): queues a situation event for the commentary scripts unless a
// lesson blocks it. It asks the lessons with kEventID_MoveTargetBack, not its own number.
static void EVENT_PracticeSwing(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, kEventID_MoveTargetBack)) {
        SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_PRACTICE_SWING);
    }
}

// kEventID_HitBall (Ball.c: the ball is struck), only for the real ball (nArg 1; 0 is the AI's simulated
// ball): in the demo (SESSION_DEMO_SETUP) of mode 26 the demo's timer restarts
// (DEMO_ResetE3DemoTiming); then the mode's ball-hit hook (gpGame->pfnHitBall), the lessons (their
// crowd sound), what the swing throws up (PsBallFx_HitBall), SitDev starts watching the ball
// (SitDev_SetBallHitTime), a commentary situation event, and GameMode26's split-screen flag
// (GameMode26_NoteSplitScreenShot, which ignores the player).
static void EVENT_HitBall(int nPlayer, int nEvent, void* pData, int nArg) {
    if (nArg == 1) {
        if (GM_GetModeType() == GM_LongDriveRace_mode && (gSession.uFlags & SESSION_DEMO_SETUP)) {
            DEMO_ResetE3DemoTiming();
        }
        gpGame->pfnHitBall(nPlayer);
        Lessons_OnEvent(nPlayer, kEventID_HitBall);
        PsBallFx_HitBall(pData, nPlayer);
        SitDev_SetBallHitTime(&gPlayers[nPlayer].ball);
        SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_HIT_BALL);
        GameMode26_NoteSplitScreenShot(nPlayer);
    }
}

// kEventID_SwingDone (char_state.c: the golfer starts to hold a clip's last pose): queues a situation event
// for the commentary scripts.
static void EVENT_SwingDone(int nPlayer, int nEvent, void* pData, int nArg) {
    SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_SWING_DONE);
}

// Event 12: does nothing (nothing fires it).
static void EVENT_BallBounce(int nPlayer, int nEvent, void* pData, int nArg) {
}

// kEventID_NextClub (the club-change button): steps club down one at a time (toward the driver, then round
// to the putter) to the first club EXPERT_ClubAvailable allows for the shot kind, the putter after 26
// tries. The putter is kept only on the green or with the green within 1.5 yards toward the pin,
// otherwise the old club comes back. Then the target is fitted to the club (not for a chip), the
// power worked out again, the front end told (message 7 and GUI_ClubSelected), the golfer re-set
// for the club, and the club remembered for the shot kind. Nothing when a lesson blocks it, in the
// long-drive modes 22 and 26, or with the putter in hand.
static void EVENT_NextClub(int nPlayer, int nEvent, void* pData, int nArg) {
    int nOldClub;
    int nTries;
    u8 bOk;

    if (Lessons_OnEvent(nPlayer, kEventID_NextClub) || GM_GetModeType() == GM_LongDrive_mode ||
        GM_GetModeType() == GM_LongDriveRace_mode) return;
    nOldClub = gPlayers[nPlayer].club;
    if (gPlayers[nPlayer].club == CLUB_PUTTER_e) return;
    nTries = 0;
    do {
        if (gPlayers[nPlayer].club > 0) {
            gPlayers[nPlayer].club--;
        } else {
            gPlayers[nPlayer].club = CLUB_PUTTER_e;
        }
        bOk = EXPERT_ClubAvailable(nPlayer, gPlayers[nPlayer].club, gPlayers[nPlayer].type);
        nTries++;
    } while (!bOk && nTries < CLUB_MAX_e);
    if (nTries == CLUB_MAX_e) {
        gPlayers[nPlayer].club = CLUB_PUTTER_e;
    }
    if (gPlayers[nPlayer].club == CLUB_PUTTER_e) {
        if (gPlayers[nPlayer].ball.nLie == LIE_GREEN_e || EXPERT_IsPointOnGreen(nPlayer, 1.5f)) {
            gPlayers[nPlayer].type = SHOT_TYPE_PUTT_e;
        } else {
            gPlayers[nPlayer].club = nOldClub;
        }
    }
    if (gPlayers[nPlayer].type != SHOT_TYPE_CHIP_e) {
        EXPERT_AdjustTargetForClub(nPlayer);
        LLMath_CopyVec(gPlayers[nPlayer].targetPos, gPlayers[nPlayer].originalTargetPos);
    }
    gPlayers[nPlayer].strength = EXPERT_ChooseStrength(nPlayer);
    GUI_UpdateShotUIData();
    GUI_ClubSelected();
    Character_InitNewClubAndShotType(nPlayer);
    gPlayers[nPlayer].preferredClub[gPlayers[nPlayer].type] = gPlayers[nPlayer].club;
    if (gSession.nSplitScreen) {
        GUI_UpdateSplitScreenShot(gPlayers[nPlayer].nUISlot, 1);
    }
}

// kEventID_PrevClub: as EVENT_NextClub, but club steps up (toward the putter, then round to the driver). It
// asks the lessons with kEventID_NextClub, not its own; the lessons block both alike.
static void EVENT_PrevClub(int nPlayer, int nEvent, void* pData, int nArg) {
    int nOldClub;
    int nTries;
    u8 bOk;

    if (Lessons_OnEvent(nPlayer, kEventID_NextClub) || GM_GetModeType() == GM_LongDrive_mode ||
        GM_GetModeType() == GM_LongDriveRace_mode) return;
    nOldClub = gPlayers[nPlayer].club;
    if (gPlayers[nPlayer].club == CLUB_PUTTER_e) return;
    nTries = 0;
    do {
        if (gPlayers[nPlayer].club < CLUB_PUTTER_e) {
            gPlayers[nPlayer].club++;
        } else {
            gPlayers[nPlayer].club = 0;
        }
        bOk = EXPERT_ClubAvailable(nPlayer, gPlayers[nPlayer].club, gPlayers[nPlayer].type);
        nTries++;
    } while (!bOk && nTries < CLUB_MAX_e);
    if (nTries == CLUB_MAX_e) {
        gPlayers[nPlayer].club = CLUB_PUTTER_e;
    }
    if (gPlayers[nPlayer].club == CLUB_PUTTER_e) {
        if (gPlayers[nPlayer].ball.nLie == LIE_GREEN_e || EXPERT_IsPointOnGreen(nPlayer, 1.5f)) {
            gPlayers[nPlayer].type = SHOT_TYPE_PUTT_e;
        } else {
            gPlayers[nPlayer].club = nOldClub;
        }
    }
    if (gPlayers[nPlayer].type != SHOT_TYPE_CHIP_e) {
        EXPERT_AdjustTargetForClub(nPlayer);
        LLMath_CopyVec(gPlayers[nPlayer].targetPos, gPlayers[nPlayer].originalTargetPos);
    }
    gPlayers[nPlayer].strength = EXPERT_ChooseStrength(nPlayer);
    GUI_UpdateShotUIData();
    GUI_ClubSelected();
    Character_InitNewClubAndShotType(nPlayer);
    gPlayers[nPlayer].preferredClub[gPlayers[nPlayer].type] = gPlayers[nPlayer].club;
    if (gSession.nSplitScreen) {
        GUI_UpdateSplitScreenShot(gPlayers[nPlayer].nUISlot, 1);
    }
}

// kEventID_NextShotType (the shot-kind button): the next shot kind with its club (NextShotType), and in split
// screen the player's HUD is told (GUI_UpdateSplitScreenShot). Nothing when a lesson blocks it or in the
// long-drive modes 22 and 26.
static void EVENT_NextShotType(int nPlayer, int nEvent, void* pData, int nArg) {
    if (Lessons_OnEvent(nPlayer, kEventID_NextShotType) || GM_GetModeType() == GM_LongDriveRace_mode ||
        GM_GetModeType() == GM_LongDrive_mode) return;
    NextShotType(nPlayer);
    if (gSession.nSplitScreen) {
        GUI_UpdateSplitScreenShot(gPlayers[nPlayer].nUISlot, 1);
    }
}

// kEventID_PrevStance: raises the trajectory (Player.stance, up to high) and works out the power for the
// target again; front-end message 7 is sent even at the top. Nothing when a lesson blocks it. Nothing
// fires the event.
static void EVENT_PrevStance(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, kEventID_PrevStance)) {
        if (gPlayers[nPlayer].stance != STANCE_HIGH) {
            gPlayers[nPlayer].stance++;
            gPlayers[nPlayer].strength = EXPERT_ChooseStrength(nPlayer);
        }
        GUI_UpdateShotUIData();
    }
}

// kEventID_NextStance: as EVENT_PrevStance, the trajectory one lower (down to low). Nothing
// fires the event.
static void EVENT_NextStance(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, kEventID_NextStance)) {
        if (gPlayers[nPlayer].stance != STANCE_LOW) {
            gPlayers[nPlayer].stance--;
            gPlayers[nPlayer].strength = EXPERT_ChooseStrength(nPlayer);
        }
        GUI_UpdateShotUIData();
    }
}

// kEventID_RotateRight (aiming): the aim point's turn input ramps toward +1 (Target_RotateRight) and the
// green grid of the player's view is laid out again; nothing when a lesson blocks it.
static void EVENT_RotateRight(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, kEventID_RotateRight)) {
        Target_RotateRight(nPlayer);
        GR_ResetGreenGrid(gPlayers[nPlayer].viewControllerID[0]);
    }
}

// kEventID_RotateLeft (aiming): the aim point's turn input ramps toward -1 (Target_RotateLeft) and the green
// grid of the player's view is laid out again; nothing when a lesson blocks it.
static void EVENT_RotateLeft(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, kEventID_RotateLeft)) {
        Target_RotateLeft(nPlayer);
        GR_ResetGreenGrid(gPlayers[nPlayer].viewControllerID[0]);
    }
}

// kEventID_MoveTargetForward (aiming): the aim point's move input ramps toward +1 (Target_MoveForward);
// nothing when a lesson blocks it.
static void EVENT_MoveTargetForward(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, kEventID_MoveTargetForward)) {
        Target_MoveForward(nPlayer);
    }
}

// kEventID_MoveTargetBack (aiming): the aim point's move input ramps toward -1 (Target_MoveBack); nothing
// when a lesson blocks it.
static void EVENT_MoveTargetBack(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, kEventID_MoveTargetBack)) {
        Target_MoveBack(nPlayer);
    }
}

// kEventID_PlaceBallRotateRight (placing the ball): the placement cursor's sideways move input
// (BPXdistanceTargetMomentum, not the turn despite the event's name) ramps toward -1 (PlaceBall_MoveRight).
static void EVENT_PlaceBallRotateRight(int nPlayer, int nEvent, void* pData, int nArg) {
    PlaceBall_MoveRight(nPlayer);
}

// kEventID_PlaceBallRotateLeft (placing the ball): the placement cursor's sideways move input
// (BPXdistanceTargetMomentum, not the turn despite the event's name) ramps toward +1 (PlaceBall_MoveLeft).
static void EVENT_PlaceBallRotateLeft(int nPlayer, int nEvent, void* pData, int nArg) {
    PlaceBall_MoveLeft(nPlayer);
}

// kEventID_PlaceBallMoveTargetForward (placing the ball): the placement cursor's move input
// (BPZdistanceTargetMomentum) ramps toward +1 (PlaceBall_MoveForward).
static void EVENT_PlaceBallMoveTargetForward(int nPlayer, int nEvent, void* pData, int nArg) {
    PlaceBall_MoveForward(nPlayer);
}

// kEventID_PlaceBallMoveTargetBack (placing the ball): the placement cursor's move input
// (BPZdistanceTargetMomentum) ramps toward -1 (PlaceBall_MoveBack).
static void EVENT_PlaceBallMoveTargetBack(int nPlayer, int nEvent, void* pData, int nArg) {
    PlaceBall_MoveBack(nPlayer);
}

// kEventID_Idle (the main loop, once a second of game time, for EVENT_NO_PLAYER): counts the second, then
// queues one commentary situation event on every 60th second and another on every other 10th.
static void EVENT_Idle(int nPlayer, int nEvent, void* pData, int nArg) {
    gEventIdleSeconds++;
    if (gEventIdleSeconds % 60 == 0) {
        SitDev_QueueEvent(nPlayer, 5, SITDEV_EVENT_IDLE_60_SECONDS);
    } else if (gEventIdleSeconds % 10 == 0) {
        SitDev_QueueEvent(nPlayer, 5, SITDEV_EVENT_IDLE_10_SECONDS);
    }
}

// kEventID_TopOfArc (Ball.c: the ball tops its arc), only for the real ball (nArg 1) and unless a lesson
// blocks it: CAMEVENT_TOP_OF_ARC for the player's view (CameraController_PostEvent), the
// golfer's emotion (Emotion_PostBallEvent), and CharacterState_SetSKAState with 13 on the golfer's
// character, which that function ignores.
static void EVENT_TopOfArc(int nPlayer, int nEvent, void* pData, int nArg) {
    if (nArg == 1 && !Lessons_OnEvent(nPlayer, kEventID_TopOfArc)) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                   CAMEVENT_TOP_OF_ARC,
                                   nPlayer);
        Emotion_PostBallEvent(nPlayer, BALLEMOTIONEVENT_TOP_OF_ARC);
        CharacterState_SetSKAState(gPlayers[nPlayer].pCharacterAnim, CHARANIM_IGNORED);
    }
}

// kEventID_FirstBounce (Ball.c: the ball's first bounce), only for the real ball (nArg 1): a commentary
// situation event unless a lesson blocks it, CAMEVENT_FIRST_BOUNCE for the player's view, the golfer's
// emotion (Emotion_PostBallEvent), then EVENT_FirstBounceOnline for an online player,
// EVENT_FirstBounceDefault otherwise (both empty), and the spin asked for with the stick (SW_vGetCurrentSpin)
// goes onto the ball (Physics_SetSpin), saved to the replay first unless a replay is playing.
static void EVENT_FirstBounce(int nPlayer, int nEvent, void* pData, int nArg) {
    f32 fSideSpin;
    f32 fForwardSpin;

    if (nArg == 1) {
        fSideSpin = 0.0f;
        fForwardSpin = 0.0f;
        if (!Lessons_OnEvent(nPlayer, kEventID_FirstBounce)) {
            SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_FIRST_BOUNCE);
        }
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                   CAMEVENT_FIRST_BOUNCE,
                                   nPlayer);
        Emotion_PostBallEvent(nPlayer, BALLEMOTIONEVENT_FIRST_BOUNCE);
        if (PLR_IsOnlinePlayer(nPlayer)) {
            EVENT_FirstBounceOnline(nPlayer);
        } else {
            EVENT_FirstBounceDefault(nPlayer);
        }
        SW_vGetCurrentSpin(nPlayer, &fSideSpin, &fForwardSpin);
        if (!gSession.bReplay) {
            REPLAY_SaveSpin(nPlayer, fForwardSpin, fSideSpin);
        }
        Physics_SetSpin(&gPlayers[nPlayer].ball, fSideSpin, fForwardSpin);
    }
}

// Event 30 (a later bounce), only for the real ball (nArg 1): CAMEVENT_LATER_BOUNCE for the
// player's view. Nothing fires the event.
static void EVENT_NonFirstBounce(int nPlayer, int nEvent, void* pData, int nArg) {
    if (nArg == 1) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                   CAMEVENT_LATER_BOUNCE, nPlayer);
    }
}

// Event 31 (Ball.c: the last bounce the spin can still act on), only for the real ball (nArg 1):
// CAMEVENT_LAST_SPIN_BOUNCE for the player's view, the spin window closed and the boost display hidden.
static void EVENT_LastBounceForSpinna(int nPlayer, int nEvent, void* pData, int nArg) {
    if (nArg == 1) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                   CAMEVENT_LAST_SPIN_BOUNCE, nPlayer);
        SW_vCloseSpinWindow(nPlayer);
        SW_vSetDisplayBoostUI(nPlayer, 0);
    }
}

// kEventID_BallStop (Ball.c: the ball comes to rest), only for the real ball (nArg 1): Gaud_BallStopped,
// a commentary situation event unless a lesson takes the event (a lesson judges the shot here),
// then EVENT_BallStopOnline for an online player, EVENT_BallStopDefault otherwise
// (both empty).
static void EVENT_BallStop(int nPlayer, int nEvent, void* pData, int nArg) {
    if (nArg == 1) {
        Gaud_BallStopped(nPlayer);
        if (!Lessons_OnEvent(nPlayer, kEventID_BallStop)) {
            SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_BALL_STOP);
        }
        if (PLR_IsOnlinePlayer(nPlayer)) {
            EVENT_BallStopOnline(nPlayer);
        } else {
            EVENT_BallStopDefault(nPlayer);
        }
    }
}

// Event 33 (Ball.c: the ball drops in the cup), only for the real ball (nArg 1):
// CAMEVENT_IN_HOLE for the player's view, the golfer's emotion, Gaud_BallInCup and a commentary
// situation event.
static void EVENT_InHole(int nPlayer, int nEvent, void* pData, int nArg) {
    if (nArg == 1) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                   CAMEVENT_IN_HOLE,
                                   nPlayer);
        Emotion_PostBallEvent(nPlayer, BALLEMOTIONEVENT_IN_HOLE);
        Gaud_BallInCup(nPlayer);
        SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_IN_HOLE);
    }
}

// kEventID_OutOfBounds (Ball.c: the ball is out of bounds), only for the real ball (nArg 1) and unless a
// lesson takes the event (a lesson judges the shot here): CAMEVENT_OUT_OF_BOUNDS for the player's view and a
// commentary situation event.
static void EVENT_OutOfBounds(int nPlayer, int nEvent, void* pData, int nArg) {
    if (nArg == 1 && !Lessons_OnEvent(nPlayer, kEventID_OutOfBounds)) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                   CAMEVENT_OUT_OF_BOUNDS,
                                   nPlayer);
        SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_BALL_STOP);
    }
}

static void Collision(int nPlayer, int nEvent, void* pData, int nArg);

// Event 35 (Ball.c: the ball lands on the ground): Collision.
static void EVENT_Collision(int nPlayer, int nEvent, void* pData, int nArg) {
    Collision(nPlayer, nEvent, pData, nArg);
}

// Event 36 (Ball.c: the ball hits a course object): Collision.
static void EVENT_CollisionObject(int nPlayer, int nEvent, void* pData, int nArg) {
    Collision(nPlayer, nEvent, pData, nArg);
}

// Event 37 (Ball.c: the ball hits a surface with flag 0x10, a tree): Collision.
static void EVENT_CollisionTree(int nPlayer, int nEvent, void* pData, int nArg) {
    Collision(nPlayer, nEvent, pData, nArg);
}

// Event 38 (Ball.c: the ball hits the flagstick, SURFACE_FLAGSTICK): Collision.
static void EVENT_CollisionPin(int nPlayer, int nEvent, void* pData, int nArg) {
    Collision(nPlayer, nEvent, pData, nArg);
}

// Event 73 (Ball.c: the look-ahead ball, Player.estimatedBall, first lands): queues a commentary
// situation event.
static void EVENT_EstimatedBallFirstBounce(int nPlayer, int nEvent, void* pData, int nArg) {
    SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_ESTIMATED_BALL_FIRST_BOUNCE);
}

// Event 39 (Ball.c: the ball hit a world object), for the real and the simulated ball alike: when
// ball.pHitActor is set, the game mode's hook gets the object's nActorId (gpGame->pfnCollisionActor)
// and Gaud_BallHitMetalTarget plays.
static void EVENT_CollisionActor(int nPlayer, int nEvent, void* pData, int nArg) {
    if (gPlayers[nPlayer].ball.pHitActor != NULL) {
        gpGame->pfnCollisionActor(nPlayer, gPlayers[nPlayer].ball.pHitActor->nActorId);
        Gaud_BallHitMetalTarget(nPlayer);
    }
}

// Event kEventID_PlayerEmotionUpdated (nArg -1: the emotion changed, a shot is set up or its swing
// starts, or the morph player's queue ran out): nothing in the lessons (mode 11) unless
// nArg is 1. For any emotion the golfer's character gets morph state CHARMORPH_RANDOM_0
// (CharacterState_SetMorphState); for a good one the crowd animates too, for 3, 6, 8 or 10 seconds
// by its strength.
static void EVENT_PlayerEmotionUpdated(int nPlayer, int nEvent, void* pData, int nArg) {
    int nEmotionType;
    int nEmotionStrength;
    int nAnim;

    if (GM_GetModeType() != GM_Lessons_mode || nArg == 1) {
        nEmotionType = Emotion_GetEmotionType(nPlayer);
        nEmotionStrength = Emotion_GetEmotionStrength(nPlayer);
        switch (nEmotionType) {
        case EMOTION_GOOD:
        case EMOTION_BAD:
        case EMOTION_PRE_SHOT:
        case EMOTION_UNUSED:
        case EMOTION_NEUTRAL:
            nAnim = CHARMORPH_RANDOM_0;
            break;
        default:
            nAnim = -1;
            break;
        }
        if (nAnim >= 0) {
            CharacterState_SetMorphState(gPlayers[nPlayer].pCharacterAnim, nAnim);
        }
        if (nEmotionType == EMOTION_GOOD) {
            switch (nEmotionStrength) {
            case EMOTIONSTRENGTH_LOWEST:
                Ter_StartCrowdCheerAnimation(0.3f, 3.0f, 0.0f);
                break;
            case EMOTIONSTRENGTH_LOW:
                Ter_StartCrowdCheerAnimation(0.5f, 6.0f, 0.0f);
                break;
            case EMOTIONSTRENGTH_HIGH:
                Ter_StartCrowdCheerAnimation(0.8f, 8.0f, 0.0f);
                break;
            case EMOTIONSTRENGTH_HIGHEST:
            default:
                Ter_StartCrowdCheerAnimation(1.0f, 10.0f, 0.0f);
                break;
            }
        }
    }
}

// Event 27 (the ball is moving), only for the real ball (nArg 1): queues a commentary situation event.
// Nothing fires the event.
static void EVENT_BallMoving(int nPlayer, int nEvent, void* pData, int nArg) {
    if (nArg == 1) {
        SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_BALL_MOVING);
    }
}

// Event 43 (Swing.c: the time to add spin is over): GameEffects_SpinWindowDone.
static void EVENT_SpinWindowFinished(int nPlayer, int nEvent, void* pData, int nArg) {
    GameEffects_SpinWindowDone(nPlayer);
}

// Event 44 (Swing.c: the backswing starts): the crowd stops animating and its objects go back to
// rest (Ter_StopCrowdCheerAnimation).
static void EVENT_BeganBackswing(int nPlayer, int nEvent, void* pData, int nArg) {
    Ter_StopCrowdCheerAnimation(0);
}

// kEventID_SpinnaSpinnaSpinna (Swing.c: spin is added while the ball flies): Gaud_Spina, then the lessons are
// told (they note the spin was used; their answer changes nothing).
static void EVENT_SpinnaSpinnaSpinna(int nPlayer, int nEvent, void* pData, int nArg) {
    Gaud_Spina(nPlayer);
    if (Lessons_OnEvent(nPlayer, kEventID_SpinnaSpinnaSpinna)) return;
}

// kEventID_TappaTappaTappa (Swing.c: a power boost is tapped in): Gaud_Tappa, then the lessons are told (they
// note the boost was used; their answer changes nothing).
static void EVENT_TappaTappaTappa(int nPlayer, int nEvent, void* pData, int nArg) {
    Gaud_Tappa(nPlayer);
    if (Lessons_OnEvent(nPlayer, kEventID_TappaTappaTappa)) return;
}

// Event 47 (Swing.c: the downswing starts): with a boost built up (SW_fGetBoostMagnitude above 0)
// and one of the drivers (clubs 0..5) in hand, the boost's sound (Gaud_PlayTappaFeedback).
static void EVENT_BeganDownSwing(int nPlayer, int nEvent, void* pData, int nArg) {
    if (SW_fGetBoostMagnitude(nPlayer) > 0 && gPlayers[nPlayer].club >= 0 && gPlayers[nPlayer].club <= 5) {
        Gaud_PlayTappaFeedback(nPlayer);
    }
}

// Event 48 (GoGolfCam.c: the camera zooms in on the ball): Gaud_InitCamZoom.
static void EVENT_StartCameraZoom(int nPlayer, int nEvent, void* pData, int nArg) {
    Gaud_InitCamZoom(nPlayer);
}

// Event 49 (GoGolfCam.c: the camera zoom is over): Gaud_ExitCamZoom.
static void EVENT_EndCameraZoom(int nPlayer, int nEvent, void* pData, int nArg) {
    Gaud_ExitCamZoom(nPlayer);
}

// Event 50 (GoGolfCam.c: the matrix camera starts, the golfer frozen at impact): does nothing.
static void EVENT_StartMatrixCam(int nPlayer, int nEvent, void* pData, int nArg) {
}

// Event 51 (GoGolfCam.c: the matrix camera ends): does nothing.
static void EVENT_EndMatrixCam(int nPlayer, int nEvent, void* pData, int nArg) {
}

// Event 52: does nothing (nothing fires it).
static void EVENT_3ShotSwingStarted(int nPlayer, int nEvent, void* pData, int nArg) {
}

// kEventID_SlowMotionStart (slow motion starts): does nothing.
static void EVENT_SlowMotionStart(int nPlayer, int nEvent, void* pData, int nArg) {
}

// kEventID_SlowMotionEnd (slow motion ends): does nothing.
static void EVENT_SlowMotionEnd(int nPlayer, int nEvent, void* pData, int nArg) {
}

// kEventID_FastMotionStart (fast motion starts): does nothing.
static void EVENT_FastMotionStart(int nPlayer, int nEvent, void* pData, int nArg) {
}

// kEventID_FastMotionEnd (fast motion ends): does nothing.
static void EVENT_FastMotionEnd(int nPlayer, int nEvent, void* pData, int nArg) {
}

// Event 57 (GoGolfCam.c: the super-zoom camera starts, the golfer's animation paused): does
// nothing.
static void EVENT_StartSuperZoomCam(int nPlayer, int nEvent, void* pData, int nArg) {
}

// Event 58 (GoGolfCam.c: the super-zoom camera ends): does nothing.
static void EVENT_EndSuperZoomCam(int nPlayer, int nEvent, void* pData, int nArg) {
}

// Event 59 (the special swing is over: GoGolfCam.c with nArg 1 when the matrix or super-zoom camera
// ends, stateFunc.c with 0 at the hit when neither ran): when nArg is set, an explosion at the ball and
// a trail behind it (PsBallFx_StartSpecialShotTrail), and with nArg 1 the special shot's audio ends
// (Gaud_ExitSpecialShot).
static void EVENT_SpecialSwingEnded(int nPlayer, int nEvent, void* pData, int nArg) {
    PsBallFx_StartSpecialShotTrail(nPlayer, nArg);
    if (nArg == 1) {
        Gaud_ExitSpecialShot(nPlayer);
    }
}

// kEventID_BallPredictionDone (GameMode.c: the look-ahead ball, Player.estimatedBall, has been worked
// out): queues a commentary situation event, and when that ball ends in the cup,
// CAMEVENT_PREDICTED_IN_HOLE for the player's view.
static void EVENT_BallPredictionDone(int nPlayer, int nEvent, void* pData, int nArg) {
    SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_BALL_PREDICTION_DONE);
    if (gPlayers[nPlayer].estimatedBall.nLie == LIE_INCUP_e) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                   CAMEVENT_PREDICTED_IN_HOLE, nPlayer);
    }
}

// kEventID_ScriptedGameBreakerStarted (GameEffects.c: a GameBreaker starts): its audio (Gaud_InitGameBreaker,
// kind 0), and for any reason but 0 (GameEffects_GetCurrentTriggerType) the special HUD entry for that reason
// (GUI_TriggerSpecialHUD).
static void EVENT_ScriptedGameBreakerStarted(int nPlayer, int nEvent, void* pData, int nArg) {
    Gaud_InitGameBreaker(nPlayer, 0);
    if (GameEffects_GetCurrentTriggerType()) {
        GUI_TriggerSpecialHUD((u8)(GameEffects_GetCurrentTriggerType() + GUI_SPUD_GAMEBREAKER));
    }
}

// kEventID_ScriptedGameBreakerEnd (GameEffects.c: a GameBreaker of type 0 ends): Gaud_ExitGameBreaker.
static void EVENT_ScriptedGameBreakerEnd(int nPlayer, int nEvent, void* pData, int nArg) {
    Gaud_ExitGameBreaker(nPlayer);
}

// kEventID_PredictedGameBreakerStarted (GameEffects.c: a GameBreaker of the predicted kind starts): its audio
// (Gaud_InitGameBreaker, kind 1).
static void EVENT_PredictedGameBreakerStarted(int nPlayer, int nEvent, void* pData, int nArg) {
    Gaud_InitGameBreaker(nPlayer, 1);
}

// kEventID_PredictedGameBreakerEnd (GameEffects.c: a GameBreaker of the predicted kind ends):
// Gaud_ExitGameBreaker.
static void EVENT_PredictedGameBreakerEnd(int nPlayer, int nEvent, void* pData, int nArg) {
    Gaud_ExitGameBreaker(nPlayer);
}

// Event kEventID_EndGame (GameMode.c, GameMode11.c: the round is over): counts a game played in the player's
// stats (EASBio_IncrementGamesPlayed) unless the session is the demo (gSession.bDemo), and queues
// a commentary situation event.
static void EVENT_EndGame(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!gSession.bDemo) {
        EASBio_IncrementGamesPlayed(1);
    }
    SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_END_GAME);
}

// kEventID_LeaderboardDisplay (GameUI.c: the leaderboard is shown): queues a commentary situation event.
static void EVENT_LeaderboardDisplay(int nPlayer, int nEvent, void* pData, int nArg) {
    SitDev_QueueEvent(nPlayer, 4, SITDEV_EVENT_LEADERBOARD);
}

// EVENT_UNLOCKED_NEW_CHARACTER (fe_craputils.c: a profile unlocks a golfer): queues a commentary situation
// event.
static void EVENT_UnlockedNewCharacter(int nPlayer, int nEvent, void* pData, int nArg) {
    SitDev_QueueEvent(nPlayer, 8, SITDEV_EVENT_UNLOCKED_CHARACTER);
}

// EVENT_UNLOCKED_NEW_COURSE (fe_craputils.c: a profile unlocks a course): queues a commentary situation
// event.
static void EVENT_UnlockedNewCourse(int nPlayer, int nEvent, void* pData, int nArg) {
    SitDev_QueueEvent(nPlayer, 8, SITDEV_EVENT_UNLOCKED_COURSE);
}

// kEventID_SpeedgolfReady: does nothing.
static void EVENT_SpeedgolfReady(int nPlayer, int nEvent, void* pData, int nArg) {
}

// kEventID_SpeedgolfGo: does nothing.
static void EVENT_SpeedgolfGo(int nPlayer, int nEvent, void* pData, int nArg) {
}

// kEventID_ScoreCardDone (GameUI.c: the scorecard is closed): does nothing.
static void EVENT_ScoreCardDone(int nPlayer, int nEvent, void* pData, int nArg) {
}

// Event 71: only calls Weather_IsRaining and drops the answer. Nothing fires the event.
static void EVENT_AnimationSkinReset(int nPlayer, int nEvent, void* pData, int nArg) {
    Weather_IsRaining();
}

// kEventID_NewAnimationPlayed (char_state.c: a golfer's clip starts; nArg is its eIGSkaStates): for
// IGSKA_REACTION, queues a commentary situation event.
static void EVENT_NewAnimationPlayed(int nPlayer, int nEvent, void* pData, int nArg) {
    if (nArg == IGSKA_REACTION) {
        SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_NEW_ANIMATION);
    }
}

// Event 74 (stateFunc.c: a hole flyover starts): queues a commentary situation event.
static void EVENT_FlyByEvent(int nPlayer, int nEvent, void* pData, int nArg) {
    SitDev_QueueEvent(nPlayer, 9, SITDEV_EVENT_FLY_BY);
}

// EVENT_BALL_HIT_DELAYED (SitDevMisc.c: 48 frames after the hit, the ball still moving): queues
// commentary situation event SITDEV_EVENT_BALL_HIT_DELAYED unless a lesson blocks it.
static void EVENT_BallHitDelayed(int nPlayer, int nEvent, void* pData, int nArg) {
    if (!Lessons_OnEvent(nPlayer, EVENT_BALL_HIT_DELAYED)) {
        SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_BALL_HIT_DELAYED);
    }
}

// The handlers, by event number.
EventHandler gEventHandlers[76] = {
    EVENT_BeginHole,                   // 0
    EVENT_EndHole,                     // 1
    EVENT_RestartHole,                 // 2
    EVENT_BeginTurn,                   // 3
    EVENT_EndTurn,                     // 4
    EVENT_EndGame,                     // 5
    EVENT_ShotSetup,                   // 6
    EVENT_PreSwing,                    // 7
    EVENT_Delay,                       // 8
    EVENT_PracticeSwing,               // 9
    EVENT_HitBall,                     // 10
    EVENT_SwingDone,                   // 11
    EVENT_BallBounce,                  // 12
    EVENT_NextClub,                    // 13
    EVENT_PrevClub,                    // 14
    EVENT_NextShotType,                // 15
    EVENT_PrevStance,                  // 16
    EVENT_NextStance,                  // 17
    EVENT_RotateLeft,                  // 18
    EVENT_RotateRight,                 // 19
    EVENT_MoveTargetForward,           // 20
    EVENT_MoveTargetBack,              // 21
    EVENT_PlaceBallRotateLeft,         // 22
    EVENT_PlaceBallRotateRight,        // 23
    EVENT_PlaceBallMoveTargetForward,  // 24
    EVENT_PlaceBallMoveTargetBack,     // 25
    EVENT_Idle,                        // 26
    EVENT_BallMoving,                  // 27
    EVENT_TopOfArc,                    // 28
    EVENT_FirstBounce,                 // 29
    EVENT_NonFirstBounce,              // 30
    EVENT_LastBounceForSpinna,         // 31
    EVENT_BallStop,                    // 32
    EVENT_InHole,                      // 33
    EVENT_OutOfBounds,                 // 34
    EVENT_Collision,                   // 35
    EVENT_CollisionObject,             // 36
    EVENT_CollisionTree,               // 37
    EVENT_CollisionPin,                // 38
    EVENT_CollisionActor,              // 39
    EVENT_BreaklineDone,               // 40
    EVENT_BreaklinePassedCup,          // 41
    EVENT_PlayerEmotionUpdated,        // 42
    EVENT_SpinWindowFinished,          // 43
    EVENT_BeganBackswing,              // 44
    EVENT_TappaTappaTappa,             // 45
    EVENT_SpinnaSpinnaSpinna,          // 46
    EVENT_BeganDownSwing,              // 47
    EVENT_StartCameraZoom,             // 48
    EVENT_EndCameraZoom,               // 49
    EVENT_StartMatrixCam,              // 50
    EVENT_EndMatrixCam,                // 51
    EVENT_3ShotSwingStarted,           // 52
    EVENT_SlowMotionStart,             // 53
    EVENT_SlowMotionEnd,               // 54
    EVENT_FastMotionStart,             // 55
    EVENT_FastMotionEnd,               // 56
    EVENT_StartSuperZoomCam,           // 57
    EVENT_EndSuperZoomCam,             // 58
    EVENT_SpecialSwingEnded,           // 59
    EVENT_BallPredictionDone,          // 60
    EVENT_ScriptedGameBreakerStarted,  // 61
    EVENT_ScriptedGameBreakerEnd,      // 62
    EVENT_PredictedGameBreakerStarted, // 63
    EVENT_PredictedGameBreakerEnd,     // 64
    EVENT_LeaderboardDisplay,          // 65
    EVENT_UnlockedNewCharacter,        // 66
    EVENT_UnlockedNewCourse,           // 67
    EVENT_SpeedgolfReady,              // 68
    EVENT_SpeedgolfGo,                 // 69
    EVENT_ScoreCardDone,               // 70
    EVENT_AnimationSkinReset,          // 71
    EVENT_NewAnimationPlayed,          // 72
    EVENT_EstimatedBallFirstBounce,    // 73
    EVENT_FlyByEvent,                  // 74
    EVENT_BallHitDelayed,              // 75
};

// Calls event nEvent's handler from the table above (0..75, not checked) with the player
// (EVENT_NO_PLAYER from the main loop, the hole start and the leaderboard: SitDev_QueueEvent takes it as
// player 0), pData (the ball, a position, or NULL) and the last argument (for ball events 1 for the real
// ball, 0 for the AI's simulated one; -1 when there is no value).
void EVENT_Trigger(int nPlayer, int nEvent, void* pData, int nArg) {
    gEventHandlers[nEvent](nPlayer, nEvent, pData, nArg);
}

// The landings, events 35..38 (EVENT_Collision the ground, EVENT_CollisionObject a course object,
// EVENT_CollisionTree a tree, EVENT_CollisionPin the flagstick). For the real ball (nArg 1):
// CAMEVENT_COLLISION for the player's view, Gaud_BallBounce, the surface's collision effect
// (PsBallFx_BallCollision), the golfer's emotion; on an object that object's nTargetPose
// (Ter_UpdateObjectRenderStateForCollision) and Player.hitObstacle set; on the flagstick
// Player.hitFlag set and Gaud_BallHitPole; a commentary situation event for a tree, one for an
// object or a tree, one for the flagstick; then the game mode's landing hook
// (gpGame->pfnBallCollision). For the AI's simulated ball, hitting an object aborts the simulation
// (AIBrain_HandleCollision).
static void Collision(int nPlayer, int nEvent, void* pData, int nArg) {
    if (nArg == 1) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[nPlayer].viewControllerID[0]),
                                   CAMEVENT_COLLISION,
                                   nPlayer);
        Gaud_BallBounce(nPlayer);
        PsBallFx_BallCollision(pData, nPlayer);
        Emotion_PostBallEvent(nPlayer, BALLEMOTIONEVENT_COLLISION);
        if (nEvent == 36 && gPlayers[nPlayer].ball.pHitObject != NULL) {
            Ter_UpdateObjectRenderStateForCollision(gPlayers[nPlayer].ball.pHitObject->nPatch,
                        gPlayers[nPlayer].ball.pHitObject->nObjList);
        }
        if (nEvent == 38) {
            gPlayers[nPlayer].hitFlag = 1;
            Gaud_BallHitPole(nPlayer);
        }
        if (nEvent == 36) {
            gPlayers[nPlayer].hitObstacle = 1;
        }
        if (nEvent == 37) {
            SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_HIT_TREE);
        }
        if (nEvent == 36 || nEvent == 37) {
            SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_HIT_OBJECT);
        } else if (nEvent == 38) {
            SitDev_QueueEvent(nPlayer, 2, SITDEV_EVENT_HIT_PIN);
        }
        gpGame->pfnBallCollision(nPlayer);
    } else if (nEvent == 36) {
        AIBrain_HandleCollision();
    }
}

// The next shot kind for EVENT_NextShotType, with the club remembered for it (preferredClub): putt to
// pitch; drive to punch; punch to pitch; pitch to a chip aimed at the pin on or near the green (the
// green within 1.5 yards toward the pin), otherwise flop; flop to a putt with the putter aimed at the
// pin on or near the green, otherwise out of sand a chip aimed at the pin, in sand a drive; chip to a
// putt on the green, otherwise a drive; anything else to a drive. Then the target is set up again with
// its move input (distanceTargetMomentum) zeroed, fitted to the club, the power worked out, front-end
// message 7 sent and the golfer re-set for the club and shot.
// fake match: EA reads a few fields as gPlayers[nPlayer] beside pPlayer (the asm recomputes the
// address there), so those stay in that form.
static void NextShotType(int nPlayer) {
    Player* pPlayer = &gPlayers[nPlayer];

    switch (pPlayer->type) {
    case SHOT_TYPE_PUTT_e:
        pPlayer->type = SHOT_TYPE_PITCH_e;
        pPlayer->club = pPlayer->preferredClub[pPlayer->type];
        break;
    case SHOT_TYPE_DRIVE_e:
        pPlayer->type = SHOT_TYPE_PUNCH_e;
        pPlayer->club = pPlayer->preferredClub[pPlayer->type];
        pPlayer->savedShotType = pPlayer->type;
        break;
    case SHOT_TYPE_PUNCH_e:
        pPlayer->type = SHOT_TYPE_PITCH_e;
        pPlayer->club = pPlayer->preferredClub[pPlayer->type];
        pPlayer->savedShotType = pPlayer->type;
        break;
    case SHOT_TYPE_PITCH_e:
        if (pPlayer->ball.nLie == LIE_GREEN_e || EXPERT_IsPointOnGreen(nPlayer, 1.5f)) {
            EXPERT_ResetTargetToTargetLocation(nPlayer);
            pPlayer->direction = EXPERT_Aim(nPlayer);
            pPlayer->type = SHOT_TYPE_CHIP_e;
            pPlayer->club = pPlayer->club =
                pPlayer->preferredClub[pPlayer->type];
            EXPERT_AdjustTargetForClub(nPlayer);
        } else {
            pPlayer->type = SHOT_TYPE_FLOP_e;
            pPlayer->club = pPlayer->preferredClub[pPlayer->type];
            pPlayer->savedShotType = pPlayer->type;
        }
        break;
    case SHOT_TYPE_FLOP_e:
        if (pPlayer->ball.nLie == LIE_GREEN_e || EXPERT_IsPointOnGreen(nPlayer, 1.5f)) {
            EXPERT_ResetTargetToTargetLocation(nPlayer);
            pPlayer->direction = EXPERT_Aim(nPlayer);
            pPlayer->type = SHOT_TYPE_PUTT_e;
            pPlayer->club = CLUB_PUTTER_e;
            EXPERT_AdjustTargetForClub(nPlayer);
        } else if (EXPERT_IsChipShotAvailable(nPlayer)) {
            EXPERT_ResetTargetToTargetLocation(nPlayer);
            pPlayer->direction = EXPERT_Aim(nPlayer);
            pPlayer->type = SHOT_TYPE_CHIP_e;
            pPlayer->club = pPlayer->preferredClub[pPlayer->type];
            pPlayer->savedShotType = gPlayers[nPlayer].type;
            EXPERT_AdjustTargetForClub(nPlayer);
        } else {
            pPlayer->type = SHOT_TYPE_DRIVE_e;
            pPlayer->club = pPlayer->preferredClub[pPlayer->type];
            pPlayer->savedShotType = gPlayers[nPlayer].type;
        }
        break;
    case SHOT_TYPE_CHIP_e:
        if (pPlayer->ball.nLie == LIE_GREEN_e) {
            EXPERT_ResetTargetToTargetLocation(nPlayer);
            pPlayer->direction = EXPERT_Aim(nPlayer);
            pPlayer->type = SHOT_TYPE_PUTT_e;
            pPlayer->club = CLUB_PUTTER_e;
            EXPERT_AdjustTargetForClub(nPlayer);
        } else {
            pPlayer->type = SHOT_TYPE_DRIVE_e;
            pPlayer->club = pPlayer->preferredClub[pPlayer->type];
            pPlayer->savedShotType = pPlayer->type;
        }
        break;
    case SHOT_TYPE_UNUSED1_e:
    case SHOT_TYPE_UNUSED2_e:
    default:
        pPlayer->type = SHOT_TYPE_DRIVE_e;
        pPlayer->club = pPlayer->preferredClub[pPlayer->type];
        pPlayer->savedShotType = pPlayer->type;
        break;
    }
    TARGET_SetupTarget(nPlayer);
    pPlayer->distanceTargetMomentum = 0.0f;
    EXPERT_AdjustTargetForClub(nPlayer);
    LLMath_CopyVec(pPlayer->targetPos, pPlayer->originalTargetPos);
    gPlayers[nPlayer].strength = EXPERT_ChooseStrength(nPlayer);
    GUI_UpdateShotUIData();
    Character_InitNewClubAndShotType(nPlayer);
}

// Tells the front end the player's club changed (front-end message 58). Called by EVENT_NextClub,
// EVENT_PrevClub and TARGET_UpdateMomentums.
void GUI_ClubSelected(void) {
    GameMsg_Send(GAMEMSG_CLUB_SELECTED);
}

// Empty. EVENT_FirstBounce calls it for a player who is not online.
static void EVENT_FirstBounceDefault(int nPlayer) {
}

// Empty. EVENT_FirstBounce calls it for an online player.
static void EVENT_FirstBounceOnline(int nPlayer) {
}

// Empty. EVENT_BallStop calls it for a player who is not online.
static void EVENT_BallStopDefault(int nPlayer) {
}

// Empty. EVENT_BallStop calls it for an online player.
static void EVENT_BallStopOnline(int nPlayer) {
}

// What the scripted GameBreaker that is up is for (GameBreakerTrigger_e), 0 if none.
static int GameEffects_GetCurrentTriggerType(void) {
    int i;

    for (i = 0; i < NUM_GB_TRIGGERS; i++) {
        if (gGameEffects.uTriggers & (1 << i)) {
            return i;
        }
    }
    return 0;
}
