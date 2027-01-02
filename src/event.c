// event.c: what the game does at each moment of a round. EVENT_Trigger calls an event's handler from
// gEventHandlers: it moves the camera, plays audio, tells the running lesson, which can block the event,
// and mostly passes the moment on to the commentary scripts (SitDev_QueueEvent).

#include "game.h"
#include "terrain.h"
#include "dynobj.h"
#include "sitdev.h"
#include "greengrid.h"
#include "core/easb.h"
#include "core/gameaudio.h"
#include "game/modes/mode26.h"
#include "psmgr.h"

u32 gEventIdleSeconds;      // seconds of game time since the round started (EVENT_Idle)

static void NextShotType(int PlayerID);
static void EVENT_FirstBounceDefault_Empty(int PlayerID);
static void EVENT_FirstBounceOnline_Empty(int PlayerID);
static void EVENT_BallStopDefault_Empty(int PlayerID);
static void EVENT_BallStopOnline_Empty(int PlayerID);
static void Collision(int PlayerID, EVENTID_e eventID, void* position_p, int value);
static GameBreakerTrigger_e GameEffects_GetCurrentTriggerType(void);

// A round starts.
void EVENT_InitForGame(void) {
    gEventIdleSeconds = 0;
}

// The ball that lays a putt's break line gets no nearer the pin, or has stopped.
static void EVENT_BreaklinePassedCup(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_BreaklinePassedCup)) {
        SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_BREAKLINE_PASSED_CUP);
    }
}

// The ball that lays a putt's break line has stopped or is at the pin.
static void EVENT_BreaklineDone(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

// A hole begins. The lessons block it.
static void EVENT_BeginHole(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_BeginHole)) {
        SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_BEGIN_HOLE);
    }
}

// The hole is over. The lessons keep it from the commentary, not from the audio.
static void EVENT_EndHole(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_EndHole)) {
        SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_END_HOLE);
    }
    Gaud_EndHole();
}

// The hole is restarted from the menu: nobody keeps a power boost or spin.
static void EVENT_RestartHole(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    int i = 0;

    do {
        SW_vClearBoosts(i);
        i++;
    } while (i < NUM_PLAYER_SLOTS);
}

// A player steps up to the ball (STATEFUNC_PreShotInit). The lessons keep it from the commentary. With
// three or more players, the next two to play are given the streamed animations' slots.
static void EVENT_BeginTurn(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_BeginTurn)) {
        SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_BEGIN_TURN);
    }
    AnimStream_AssignSlots();
}

// A player's turn is over. Nothing comes of it: a lesson only blocks it, and there is nothing to block.
static void EVENT_EndTurn(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Lessons_OnEvent(PlayerID, kEventID_EndTurn);
}

// The player's shot is set up (STATEFUNC_ShotSetupInit). The lessons block it.
static void EVENT_ShotSetup(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_ShotSetup)) {
        SitDev_QueueEvent(PlayerID, 7, SITDEV_EVENT_SHOT_SETUP);
    }
}

// The golfer is ready to swing (STATEFUNC_SwingInit). The lessons block it.
static void EVENT_PreSwing(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_PreSwing)) {
        SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_PRE_SWING);
    }
}

// Nothing fires this event.
static void EVENT_Delay(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

// The player lets the stick back to its center and gives a backswing up. It asks the lessons about another
// event, kEventID_MoveTargetBack, so they block it where they block that one: in all but the chip and putt
// lessons (6 and 7).
static void EVENT_PracticeSwing(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_MoveTargetBack)) {
        SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_PRACTICE_SWING);
    }
}

// The ball is struck (Physics_ShotImpact); a simulated one does not count. Outside a replay, a shot whose
// special swing is shown again or slowed comes here three times: as it is struck, and twice more when the
// swing shown after that reaches the ball, from STATEFUNC_ReplaySwingUpdate and from the strike it makes
// next. In the demo of the long-drive race the strike starts the demo's two minutes over.
static void EVENT_HitBall(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (value == 1) {
        if (GM_GetModeType() == GM_LongDriveRace_mode && (gSession.uFlags & SESSION_DEMO_SETUP)) {
            DEMO_ResetE3DemoTiming();
        }
        gpGame->pfnHitBall(PlayerID);
        Lessons_OnEvent(PlayerID, kEventID_HitBall);
        PsBallFx_HitBall(position_p, PlayerID);
        SitDev_SetBallHitTime(&gPlayers[PlayerID].ball);
        SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_HIT_BALL);
        GameMode26_NoteSplitScreenShot(PlayerID);
    }
}

// The golfer starts to hold a clip's last pose, such as the end of a swing (CHARANIM_HOLD_END).
static void EVENT_SwingDone(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_SWING_DONE);
}

// Nothing fires this event.
static void EVENT_BallBounce(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

// The next club, toward the driver and then round to the putter, that the player has and that plays this
// kind of shot; the putter when there is none. Only on the green, or with green 1.5 yards on toward the
// pin, is the putter kept, for a putt; elsewhere the old club comes back. Then the aim point moves to the
// club's distance (not for a chip, and for a putt only when it is out of reach), and the power, the HUD and
// the golfer follow. The player's choice is kept for this kind of shot. Nothing in the lessons and the
// long-drive modes, or with the putter in hand.
static void EVENT_NextClub(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    int saveClub;
    int count;
    u8 found;

    if (Lessons_OnEvent(PlayerID, kEventID_NextClub) || GM_GetModeType() == GM_LongDrive_mode
        || GM_GetModeType() == GM_LongDriveRace_mode) return;
    saveClub = gPlayers[PlayerID].club;
    if (gPlayers[PlayerID].club == CLUB_PUTTER_e) return;
    count = 0;
    do {
        if (gPlayers[PlayerID].club > CLUB_DRIVER1_e) {
            gPlayers[PlayerID].club--;
        } else {
            gPlayers[PlayerID].club = CLUB_PUTTER_e;
        }
        found = EXPERT_ClubAvailable(PlayerID, gPlayers[PlayerID].club, gPlayers[PlayerID].type);
        count++;
    } while (!found && count < CLUB_MAX_e);
    if (count == CLUB_MAX_e) {
        gPlayers[PlayerID].club = CLUB_PUTTER_e;
    }
    if (gPlayers[PlayerID].club == CLUB_PUTTER_e) {
        if (gPlayers[PlayerID].ball.lie == LIE_GREEN_e || EXPERT_IsPointOnGreen(PlayerID, 1.5f)) {
            gPlayers[PlayerID].type = SHOT_TYPE_PUTT_e;
        } else {
            gPlayers[PlayerID].club = saveClub;
        }
    }
    if (gPlayers[PlayerID].type != SHOT_TYPE_CHIP_e) {
        EXPERT_AdjustTargetForClub(PlayerID);
        LLMath_CopyVec(gPlayers[PlayerID].targetPos, gPlayers[PlayerID].originalTargetPos);
    }
    gPlayers[PlayerID].strength = EXPERT_ChooseStrength(PlayerID);
    GUI_UpdateShotUIData();
    GUI_ClubSelected();
    Character_InitNewClubAndShotType(PlayerID);
    gPlayers[PlayerID].preferredClub[gPlayers[PlayerID].type] = gPlayers[PlayerID].club;
    if (gSession.nSplitScreen) {
        GUI_UpdateSplitScreenShot(gPlayers[PlayerID].nUISlot, 1);
    }
}

// As EVENT_NextClub, the other way: toward the putter, then round to the driver. It asks the lessons about
// kEventID_NextClub, which they block like its own.
static void EVENT_PrevClub(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    int saveClub;
    int count;
    u8 found;

    if (Lessons_OnEvent(PlayerID, kEventID_NextClub) || GM_GetModeType() == GM_LongDrive_mode
        || GM_GetModeType() == GM_LongDriveRace_mode) return;
    saveClub = gPlayers[PlayerID].club;
    if (gPlayers[PlayerID].club == CLUB_PUTTER_e) return;
    count = 0;
    do {
        if (gPlayers[PlayerID].club < CLUB_PUTTER_e) {
            gPlayers[PlayerID].club++;
        } else {
            gPlayers[PlayerID].club = CLUB_DRIVER1_e;
        }
        found = EXPERT_ClubAvailable(PlayerID, gPlayers[PlayerID].club, gPlayers[PlayerID].type);
        count++;
    } while (!found && count < CLUB_MAX_e);
    if (count == CLUB_MAX_e) {
        gPlayers[PlayerID].club = CLUB_PUTTER_e;
    }
    if (gPlayers[PlayerID].club == CLUB_PUTTER_e) {
        if (gPlayers[PlayerID].ball.lie == LIE_GREEN_e || EXPERT_IsPointOnGreen(PlayerID, 1.5f)) {
            gPlayers[PlayerID].type = SHOT_TYPE_PUTT_e;
        } else {
            gPlayers[PlayerID].club = saveClub;
        }
    }
    if (gPlayers[PlayerID].type != SHOT_TYPE_CHIP_e) {
        EXPERT_AdjustTargetForClub(PlayerID);
        LLMath_CopyVec(gPlayers[PlayerID].targetPos, gPlayers[PlayerID].originalTargetPos);
    }
    gPlayers[PlayerID].strength = EXPERT_ChooseStrength(PlayerID);
    GUI_UpdateShotUIData();
    GUI_ClubSelected();
    Character_InitNewClubAndShotType(PlayerID);
    gPlayers[PlayerID].preferredClub[gPlayers[PlayerID].type] = gPlayers[PlayerID].club;
    if (gSession.nSplitScreen) {
        GUI_UpdateSplitScreenShot(gPlayers[PlayerID].nUISlot, 1);
    }
}

// The next kind of shot, with its club. Nothing in the lessons and the long-drive modes.
static void EVENT_NextShotType(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (Lessons_OnEvent(PlayerID, kEventID_NextShotType) || GM_GetModeType() == GM_LongDriveRace_mode
        || GM_GetModeType() == GM_LongDrive_mode) return;
    NextShotType(PlayerID);
    if (gSession.nSplitScreen) {
        GUI_UpdateSplitScreenShot(gPlayers[PlayerID].nUISlot, 1);
    }
}

// A higher trajectory, and the power to reach the target with it. Nothing fires this event.
static void EVENT_PrevStance(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_PrevStance)) {
        if (gPlayers[PlayerID].stance != STANCE_HIGH) {
            gPlayers[PlayerID].stance++;
            gPlayers[PlayerID].strength = EXPERT_ChooseStrength(PlayerID);
        }
        GUI_UpdateShotUIData();
    }
}

// A lower trajectory, and the power to reach the target with it. Nothing fires this event.
static void EVENT_NextStance(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_NextStance)) {
        if (gPlayers[PlayerID].stance != STANCE_LOW) {
            gPlayers[PlayerID].stance--;
            gPlayers[PlayerID].strength = EXPERT_ChooseStrength(PlayerID);
        }
        GUI_UpdateShotUIData();
    }
}

// The aim turns right while the button is held, and the green grid is laid out for it again.
static void EVENT_RotateRight(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_RotateRight)) {
        Target_RotateRight(PlayerID);
        GR_ResetGreenGrid(gPlayers[PlayerID].viewControllerID[0]);
    }
}

// The aim turns left while the button is held, and the green grid is laid out for it again.
static void EVENT_RotateLeft(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_RotateLeft)) {
        Target_RotateLeft(PlayerID);
        GR_ResetGreenGrid(gPlayers[PlayerID].viewControllerID[0]);
    }
}

// The aim point moves away while the button is held. Of the lessons only the chip and the putt (6 and 7)
// allow it.
static void EVENT_MoveTargetForward(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_MoveTargetForward)) {
        Target_MoveForward(PlayerID);
    }
}

// The aim point moves closer while the button is held. Of the lessons only the chip and the putt (6 and 7)
// allow it.
static void EVENT_MoveTargetBack(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_MoveTargetBack)) {
        Target_MoveBack(PlayerID);
    }
}

// The point the ball is placed at is pushed right. Nothing turns, whatever the event's name says.
static void EVENT_PlaceBallRotateRight(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    PlaceBall_MoveRight(PlayerID);
}

// The point the ball is placed at is pushed left.
static void EVENT_PlaceBallRotateLeft(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    PlaceBall_MoveLeft(PlayerID);
}

static void EVENT_PlaceBallMoveTargetForward(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    PlaceBall_MoveForward(PlayerID);
}

static void EVENT_PlaceBallMoveTargetBack(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    PlaceBall_MoveBack(PlayerID);
}

// Another second of game time has gone by, for no player in particular.
static void EVENT_Idle(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    gEventIdleSeconds++;
    if (gEventIdleSeconds % 60 == 0) {
        SitDev_QueueEvent(PlayerID, 5, SITDEV_EVENT_IDLE_60_SECONDS);
    } else if (gEventIdleSeconds % 10 == 0) {
        SitDev_QueueEvent(PlayerID, 5, SITDEV_EVENT_IDLE_10_SECONDS);
    }
}

// The ball starts to come down. The demonstration of a tee-shot lesson ends here instead.
static void EVENT_TopOfArc(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (value == 1 && !Lessons_OnEvent(PlayerID, kEventID_TopOfArc)) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMEVENT_TOP_OF_ARC,
                                   PlayerID);
        Emotion_PostBallEvent(PlayerID, BALLEMOTIONEVENT_TOP_OF_ARC);
        CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_IGNORED);
    }
}

// The ball in flight has its first bounce on a solid surface: the spin the player has put on it in the air
// goes onto the ball, and into the replay unless one is playing.
static void EVENT_FirstBounce(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    f32 fSideSpin;
    f32 fForwardSpin;

    if (value == 1) {
        fSideSpin = 0.0f;
        fForwardSpin = 0.0f;
        if (!Lessons_OnEvent(PlayerID, kEventID_FirstBounce)) {
            SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_FIRST_BOUNCE);
        }
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMEVENT_FIRST_BOUNCE,
                                   PlayerID);
        Emotion_PostBallEvent(PlayerID, BALLEMOTIONEVENT_FIRST_BOUNCE);
        if (PLR_IsOnlinePlayer(PlayerID)) {
            EVENT_FirstBounceOnline_Empty(PlayerID);
        } else {
            EVENT_FirstBounceDefault_Empty(PlayerID);
        }
        SW_vGetCurrentSpin(PlayerID, &fSideSpin, &fForwardSpin);
        if (!gSession.bReplay) {
            REPLAY_SaveSpin(PlayerID, fForwardSpin, fSideSpin);
        }
        Physics_SetSpin(&gPlayers[PlayerID].ball, fSideSpin, fForwardSpin);
    }
}

// Nothing fires this event.
static void EVENT_NonFirstBounce(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (value == 1) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMEVENT_LATER_BOUNCE, PlayerID);
    }
}

// Any spin the player put on has gone into the ball's own. That is at the first bounce, straight after
// EVENT_FirstBounce: no more can be put on this shot, and the boost display goes.
static void EVENT_LastBounceForSpinna(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (value == 1) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMEVENT_LAST_SPIN_BOUNCE, PlayerID);
        SW_vCloseSpinWindow(PlayerID);
        SW_vSetDisplayBoostUI(PlayerID, 0);
    }
}

// The ball has come to rest, in the cup or not. A lesson judges the shot here, and keeps it from the
// commentary.
static void EVENT_BallStop(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (value == 1) {
        Gaud_BallStopped(PlayerID);
        if (!Lessons_OnEvent(PlayerID, kEventID_BallStop)) {
            SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_BALL_STOP);
        }
        if (PLR_IsOnlinePlayer(PlayerID)) {
            EVENT_BallStopOnline_Empty(PlayerID);
        } else {
            EVENT_BallStopDefault_Empty(PlayerID);
        }
    }
}

// The ball drops in the cup.
static void EVENT_InHole(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (value == 1) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMEVENT_IN_HOLE,
                                   PlayerID);
        Emotion_PostBallEvent(PlayerID, BALLEMOTIONEVENT_IN_HOLE);
        Gaud_BallInCup(PlayerID);
        SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_IN_HOLE);
    }
}

// The ball is out of bounds or in water; for the commentary it has stopped. A lesson judges the shot here
// instead.
static void EVENT_OutOfBounds(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (value == 1 && !Lessons_OnEvent(PlayerID, kEventID_OutOfBounds)) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMEVENT_OUT_OF_BOUNDS,
                                   PlayerID);
        SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_BALL_STOP);
    }
}

// The ball hits the ground.
static void EVENT_Collision(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Collision(PlayerID, eventID, position_p, value);
}

// The ball hits an object of the course.
static void EVENT_CollisionObject(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Collision(PlayerID, eventID, position_p, value);
}

// The ball hits a part of a tree (MATERIAL_TREE). The event for an object or the ground follows for the same
// hit.
static void EVENT_CollisionTree(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Collision(PlayerID, eventID, position_p, value);
}

// The ball hits the flagstick.
static void EVENT_CollisionPin(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Collision(PlayerID, eventID, position_p, value);
}

// The look-ahead ball (Player.estimatedBall) hits something for the first time.
static void EVENT_EstimatedBallFirstBounce(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_ESTIMATED_BALL_FIRST_BOUNCE);
}

// The ball hits a dynamic object, such as a bonus object of the target games. value is not tested, so a
// simulated ball's hit counts too, as another one on the object the player's own ball last hit.
static void EVENT_CollisionActor(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (gPlayers[PlayerID].ball.pLastCollisionActor != NULL) {
        gpGame->pfnCollisionActor(PlayerID, gPlayers[PlayerID].ball.pLastCollisionActor->nActorId);
        Gaud_BallHitMetalTarget(PlayerID);
    }
}

// The golfer's emotion has changed, or their face needs a new look: it gets the same one for every emotion.
// For a good emotion the crowd cheers too, longer the stronger it is. Nothing in the lessons, as no caller
// passes a value of 1.
static void EVENT_PlayerEmotionUpdated(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    int nEmotionType;
    int nEmotionStrength;
    int nMorphState;

    if (GM_GetModeType() != GM_Lessons_mode || value == 1) {
        nEmotionType = Emotion_GetEmotionType(PlayerID);
        nEmotionStrength = Emotion_GetEmotionStrength(PlayerID);
        switch (nEmotionType) {
        case EMOTION_GOOD:
        case EMOTION_BAD:
        case EMOTION_PRE_SHOT:
        case EMOTION_UNUSED:
        case EMOTION_NEUTRAL:
            nMorphState = CHARMORPH_RANDOM_0;
            break;
        default:
            nMorphState = -1;
            break;
        }
        if (nMorphState >= 0) {
            CharacterState_SetMorphState(gPlayers[PlayerID].pCharacterAnim, nMorphState);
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

// Nothing fires this event.
static void EVENT_BallMoving(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (value == 1) {
        SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_BALL_MOVING);
    }
}

// A putt is struck. It takes no spin, so the look-ahead ball starts over from the real one.
static void EVENT_SpinWindowFinished(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    GameEffects_SpinWindowDone(PlayerID);
}

// A human starts the backswing: the crowd stops cheering.
static void EVENT_BeganBackswing(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Ter_StopCrowdCheerAnimation(0);
}

// The player taps the spin button after the hit. A lesson notes that they did.
static void EVENT_SpinnaSpinnaSpinna(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Gaud_Spina(PlayerID);
    if (Lessons_OnEvent(PlayerID, kEventID_SpinnaSpinnaSpinna)) return;
}

// The player taps a power boost in during the backswing. A lesson notes that they did.
static void EVENT_TappaTappaTappa(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Gaud_Tappa(PlayerID);
    if (Lessons_OnEvent(PlayerID, kEventID_TappaTappaTappa)) return;
}

// The downswing starts: a boosted swing with a driver has a sound of its own.
static void EVENT_BeganDownSwing(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (SW_fGetBoostMagnitude(PlayerID) > 0 && gPlayers[PlayerID].club >= CLUB_DRIVER1_e
        && gPlayers[PlayerID].club <= CLUB_DRIVER6_e) {
        Gaud_PlayTappaFeedback(PlayerID);
    }
}

// The camera starts to zoom to the aim point.
static void EVENT_StartCameraZoom(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Gaud_InitCamZoom(PlayerID);
}

// The camera has reached the aim point, or the zoom is over.
static void EVENT_EndCameraZoom(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Gaud_ExitCamZoom(PlayerID);
}

// The matrix camera starts, the golfer frozen at impact.
static void EVENT_StartMatrixCam(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

static void EVENT_EndMatrixCam(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

// Nothing fires this event.
static void EVENT_3ShotSwingStarted(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

static void EVENT_SlowMotionStart(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

static void EVENT_SlowMotionEnd(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

static void EVENT_FastMotionStart(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

static void EVENT_FastMotionEnd(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

// The super-zoom camera starts, the golfer frozen at impact.
static void EVENT_StartSuperZoomCam(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

static void EVENT_EndSuperZoomCam(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

// A special swing's cameras are done (value 1), or there was none (0): the ball is hit without, or a replay's
// swing is over. After a special swing with a driver or a wood the ball explodes off and leaves a trail.
static void EVENT_SpecialSwingEnded(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    PsBallFx_StartSpecialShotTrail(PlayerID, value);
    if (value == 1) {
        Gaud_ExitSpecialShot(PlayerID);
    }
}

// The look-ahead ball (Player.estimatedBall) has come to the end of the shot; the camera is told when that
// is in the cup.
static void EVENT_BallPredictionDone(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_BALL_PREDICTION_DONE);
    if (gPlayers[PlayerID].estimatedBall.lie == LIE_INCUP_e) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMEVENT_PREDICTED_IN_HOLE, PlayerID);
    }
}

// A scripted GameBreaker starts, or goes on after a pause. The HUD shows what it is for, if anything.
static void EVENT_ScriptedGameBreakerStarted(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Gaud_InitGameBreaker(PlayerID, GB_SCRIPTED);
    if (GameEffects_GetCurrentTriggerType()) {
        GUI_TriggerSpecialHUD((u8)(GameEffects_GetCurrentTriggerType() + GUI_SPUD_GAMEBREAKER));
    }
}

// A scripted GameBreaker ends or is paused.
static void EVENT_ScriptedGameBreakerEnd(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Gaud_ExitGameBreaker(PlayerID);
}

// A predicted GameBreaker starts, or goes on after a pause.
static void EVENT_PredictedGameBreakerStarted(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Gaud_InitGameBreaker(PlayerID, GB_PREDICTED);
}

// A predicted GameBreaker ends or is paused.
static void EVENT_PredictedGameBreakerEnd(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Gaud_ExitGameBreaker(PlayerID);
}

// The game is over: one more played in the EA SPORTS Bio, unless it is the demo.
static void EVENT_EndGame(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!gSession.bDemo) {
        EASBio_IncrementGamesPlayed(1);
    }
    SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_END_GAME);
}

// A mode's own scorecard is shown.
static void EVENT_LeaderboardDisplay(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    SitDev_QueueEvent(PlayerID, 4, SITDEV_EVENT_LEADERBOARD);
}

// A profile unlocks a golfer. PlayerID is the profile's number.
static void EVENT_UnlockedNewCharacter(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    SitDev_QueueEvent(PlayerID, 8, SITDEV_EVENT_UNLOCKED_CHARACTER);
}

// A profile unlocks a course. PlayerID is the profile's number.
static void EVENT_UnlockedNewCourse(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    SitDev_QueueEvent(PlayerID, 8, SITDEV_EVENT_UNLOCKED_COURSE);
}

static void EVENT_SpeedgolfReady(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

static void EVENT_SpeedgolfGo(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

static void EVENT_ScoreCardDone(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
}

// Asks for the weather and does nothing with it. Nothing fires this event.
static void EVENT_AnimationSkinReset(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    Weather_IsRaining();
}

// A golfer starts a clip of the kind in value (eIGSkaStates). Only a reaction goes to the commentary.
static void EVENT_NewAnimationPlayed(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (value == IGSKA_REACTION) {
        SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_NEW_ANIMATION);
    }
}

// A flyover of the hole starts: the opening one, or one the player asks for.
static void EVENT_FlyByEvent(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    SitDev_QueueEvent(PlayerID, 9, SITDEV_EVENT_FLY_BY);
}

// 48 frames after the hit the ball is still moving.
static void EVENT_BallHitDelayed(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (!Lessons_OnEvent(PlayerID, kEventID_BallHitDelayed)) {
        SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_BALL_HIT_DELAYED);
    }
}

// The handlers, in the order of EVENTID_e.
EventHandler gEventHandlers[kEventID_NUMEVENTS] = {
    EVENT_BeginHole,
    EVENT_EndHole,
    EVENT_RestartHole,
    EVENT_BeginTurn,
    EVENT_EndTurn,
    EVENT_EndGame,
    EVENT_ShotSetup,
    EVENT_PreSwing,
    EVENT_Delay,
    EVENT_PracticeSwing,
    EVENT_HitBall,
    EVENT_SwingDone,
    EVENT_BallBounce,
    EVENT_NextClub,
    EVENT_PrevClub,
    EVENT_NextShotType,
    EVENT_PrevStance,
    EVENT_NextStance,
    EVENT_RotateLeft,
    EVENT_RotateRight,
    EVENT_MoveTargetForward,
    EVENT_MoveTargetBack,
    EVENT_PlaceBallRotateLeft,
    EVENT_PlaceBallRotateRight,
    EVENT_PlaceBallMoveTargetForward,
    EVENT_PlaceBallMoveTargetBack,
    EVENT_Idle,
    EVENT_BallMoving,
    EVENT_TopOfArc,
    EVENT_FirstBounce,
    EVENT_NonFirstBounce,
    EVENT_LastBounceForSpinna,
    EVENT_BallStop,
    EVENT_InHole,
    EVENT_OutOfBounds,
    EVENT_Collision,
    EVENT_CollisionObject,
    EVENT_CollisionTree,
    EVENT_CollisionPin,
    EVENT_CollisionActor,
    EVENT_BreaklineDone,
    EVENT_BreaklinePassedCup,
    EVENT_PlayerEmotionUpdated,
    EVENT_SpinWindowFinished,
    EVENT_BeganBackswing,
    EVENT_TappaTappaTappa,
    EVENT_SpinnaSpinnaSpinna,
    EVENT_BeganDownSwing,
    EVENT_StartCameraZoom,
    EVENT_EndCameraZoom,
    EVENT_StartMatrixCam,
    EVENT_EndMatrixCam,
    EVENT_3ShotSwingStarted,
    EVENT_SlowMotionStart,
    EVENT_SlowMotionEnd,
    EVENT_FastMotionStart,
    EVENT_FastMotionEnd,
    EVENT_StartSuperZoomCam,
    EVENT_EndSuperZoomCam,
    EVENT_SpecialSwingEnded,
    EVENT_BallPredictionDone,
    EVENT_ScriptedGameBreakerStarted,
    EVENT_ScriptedGameBreakerEnd,
    EVENT_PredictedGameBreakerStarted,
    EVENT_PredictedGameBreakerEnd,
    EVENT_LeaderboardDisplay,
    EVENT_UnlockedNewCharacter,
    EVENT_UnlockedNewCourse,
    EVENT_SpeedgolfReady,
    EVENT_SpeedgolfGo,
    EVENT_ScoreCardDone,
    EVENT_AnimationSkinReset,
    EVENT_NewAnimationPlayed,
    EVENT_EstimatedBallFirstBounce,
    EVENT_FlyByEvent,
    EVENT_BallHitDelayed,
};

// Runs an event's handler. Whether eventID is in the table is not checked. PlayerID can be EVENT_NO_PLAYER.
void EVENT_Trigger(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    gEventHandlers[eventID](PlayerID, eventID, position_p, value);
}

// The ball has hit something. In play: the camera, the audio, the surface's effect and the golfer's emotion
// follow, an object that moves when hit starts to, the shot is marked as having hit an object or the
// flagstick, the commentary is told of a tree, an object or the flagstick, and the mode's landing hook runs.
// A simulated ball only counts when it hits an object: the rehearsal of a shot (AIBrain_Think) gives the ball
// up.
static void Collision(int PlayerID, EVENTID_e eventID, void* position_p, int value) {
    if (value == 1) {
        CameraController_PostEvent(ViewController_GetCameraControl(gPlayers[PlayerID].viewControllerID[0]),
                                   CAMEVENT_COLLISION,
                                   PlayerID);
        Gaud_BallBounce(PlayerID);
        PsBallFx_BallCollision(position_p, PlayerID);
        Emotion_PostBallEvent(PlayerID, BALLEMOTIONEVENT_COLLISION);
        if (eventID == kEventID_CollisionObject && gPlayers[PlayerID].ball.pLastCollisionObject != NULL) {
            Ter_UpdateObjectRenderStateForCollision(gPlayers[PlayerID].ball.pLastCollisionObject->nPatch,
                        gPlayers[PlayerID].ball.pLastCollisionObject->nObjList);
        }
        if (eventID == kEventID_CollisionPin) {
            gPlayers[PlayerID].hitFlag = 1;
            Gaud_BallHitPole(PlayerID);
        }
        if (eventID == kEventID_CollisionObject) {
            gPlayers[PlayerID].hitObstacle = 1;
        }
        if (eventID == kEventID_CollisionTree) {
            SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_HIT_TREE);
        }
        if (eventID == kEventID_CollisionObject || eventID == kEventID_CollisionTree) {
            SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_HIT_OBJECT);
        } else if (eventID == kEventID_CollisionPin) {
            SitDev_QueueEvent(PlayerID, 2, SITDEV_EVENT_HIT_PIN);
        }
        gpGame->pfnBallCollision(PlayerID);
    } else if (eventID == kEventID_CollisionObject) {
        AIBrain_HandleCollision();
    }
}

// The player's next kind of shot, with the club kept for it (Player.preferredClub):
// - on the green: putt, pitch, chip, and round again;
// - with the green within 1.5 yards, toward the pin: drive, punch, pitch, chip, and round again; a putt goes
//   on to the pitch;
// - elsewhere: drive, punch, pitch, flop, chip (not out of sand), and round again.
// A chip, or a putt reached from another kind, is aimed at the pin. The aim point stops moving in or out and
// is put at the club's distance (a chip's or a putt's only when it is out of reach), and the power, the aim
// marker, the HUD and the golfer follow.
static void NextShotType(int PlayerID) {
    Player* pPlayer = &gPlayers[PlayerID];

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
        if (pPlayer->ball.lie == LIE_GREEN_e || EXPERT_IsPointOnGreen(PlayerID, 1.5f)) {
            EXPERT_ResetTargetToTargetLocation(PlayerID);
            pPlayer->direction = EXPERT_Aim(PlayerID);
            pPlayer->type = SHOT_TYPE_CHIP_e;
            pPlayer->club = pPlayer->club = pPlayer->preferredClub[pPlayer->type];
            EXPERT_AdjustTargetForClub(PlayerID);
        } else {
            pPlayer->type = SHOT_TYPE_FLOP_e;
            pPlayer->club = pPlayer->preferredClub[pPlayer->type];
            pPlayer->savedShotType = pPlayer->type;
        }
        break;
    case SHOT_TYPE_FLOP_e:
        if (pPlayer->ball.lie == LIE_GREEN_e || EXPERT_IsPointOnGreen(PlayerID, 1.5f)) {
            EXPERT_ResetTargetToTargetLocation(PlayerID);
            pPlayer->direction = EXPERT_Aim(PlayerID);
            pPlayer->type = SHOT_TYPE_PUTT_e;
            pPlayer->club = CLUB_PUTTER_e;
            EXPERT_AdjustTargetForClub(PlayerID);
        } else if (EXPERT_IsChipShotAvailable(PlayerID)) {
            EXPERT_ResetTargetToTargetLocation(PlayerID);
            pPlayer->direction = EXPERT_Aim(PlayerID);
            pPlayer->type = SHOT_TYPE_CHIP_e;
            pPlayer->club = pPlayer->preferredClub[pPlayer->type];
            pPlayer->savedShotType = gPlayers[PlayerID].type;
            EXPERT_AdjustTargetForClub(PlayerID);
        } else {
            pPlayer->type = SHOT_TYPE_DRIVE_e;
            pPlayer->club = pPlayer->preferredClub[pPlayer->type];
            pPlayer->savedShotType = gPlayers[PlayerID].type;
        }
        break;
    case SHOT_TYPE_CHIP_e:
        if (pPlayer->ball.lie == LIE_GREEN_e) {
            EXPERT_ResetTargetToTargetLocation(PlayerID);
            pPlayer->direction = EXPERT_Aim(PlayerID);
            pPlayer->type = SHOT_TYPE_PUTT_e;
            pPlayer->club = CLUB_PUTTER_e;
            EXPERT_AdjustTargetForClub(PlayerID);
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
    TARGET_SetupTarget(PlayerID);
    pPlayer->distanceTargetMomentum = 0.0f;
    EXPERT_AdjustTargetForClub(PlayerID);
    LLMath_CopyVec(pPlayer->targetPos, pPlayer->originalTargetPos);
    gPlayers[PlayerID].strength = EXPERT_ChooseStrength(PlayerID);
    GUI_UpdateShotUIData();
    Character_InitNewClubAndShotType(PlayerID);
}

// Tells the HUD that a club has been picked, which may be the one the player already had.
void GUI_ClubSelected(void) {
    GameMsg_Send(GAMEMSG_CLUB_SELECTED);
}

static void EVENT_FirstBounceDefault_Empty(int PlayerID) {
}

static void EVENT_FirstBounceOnline_Empty(int PlayerID) {
}

static void EVENT_BallStopDefault_Empty(int PlayerID) {
}

static void EVENT_BallStopOnline_Empty(int PlayerID) {
}

// What the scripted GameBreaker that is up is for, 0 for nothing.
static GameBreakerTrigger_e GameEffects_GetCurrentTriggerType(void) {
    int i;

    for (i = 0; i < NUM_GB_TRIGGERS; i++) {
        if (gGameEffects.uTriggers & (1 << i)) {
            return i;
        }
    }
    return 0;
}
