// emotion.c: how each golfer feels about a shot (gPlayerEmotions), from setting it up to the reaction
// they play after it; a good feeling also stirs the crowd. The suspense meter here rates a ball
// rolling at the hole for the crowd's sound.

#include "game.h"
#include "physics.h"

EmotionStruct_t gPlayerEmotions[NUM_PLAYER_SLOTS];

static void Emotion_PreShotEmotionUpdate(int ePlayerID);
static void Emotion_SwingEmotionUpdate(int ePlayerID);
static void Emotion_SimulateUpdate(int ePlayerID);
static void Emotion_BallHitUpdate(int ePlayerID);
static void Emotion_BallCollisionUpdate(int ePlayerID);
static void Emotion_BallBounceUpdate(int ePlayerID);
static void Emotion_BallTopOfArcUpdate(int ePlayerID);
static u8   Emotion_DoesShotExceedLimit(int ePlayerID, u8 predicted);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);

int Emotion_GetEmotionType(int ePlayerID) {
    return gPlayerEmotions[ePlayerID].nEmotionType;
}

int Emotion_GetEmotionStrength(int ePlayerID) {
    return gPlayerEmotions[ePlayerID].nEmotionStrength;
}

int Emotion_GetPredictedEmotionAnimationType(int ePlayerID) {
    return gPlayerEmotions[ePlayerID].nPredictedAnimationType;
}

// Sets the golfer's reaction to the shot, and the emotion it stands for. A ball in the cup that wins
// always gets the best one (the mode is asked with the shot's stroke taken back off the count), and so
// does any ball in the cup in the Pebble Beach demo. The types a switch below leaves out keep the
// emotion, or its strength, as it was.
void Emotion_SetAnimationType(int ePlayerID, int type) {
    gPlayers[ePlayerID].strokes[gpGame->nCurHole]--;
    if (gpGame->pfnIsPuttForWin(ePlayerID) && gPlayers[ePlayerID].ball.lie == LIE_INCUP_e) {
        type = POSTSHOTANIM_BEST;
    }
    gPlayers[ePlayerID].strokes[gpGame->nCurHole]++;
    gPlayerEmotions[ePlayerID].nAnimationType = type;

    switch (type) {
    case POSTSHOTANIM_GOOD:
    case POSTSHOTANIM_VERY_GOOD:
    case POSTSHOTANIM_BEST:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_GOOD;
        break;
    case POSTSHOTANIM_BAD:
    case POSTSHOTANIM_VERY_BAD:
    case POSTSHOTANIM_BAD_2:
    case POSTSHOTANIM_BAD_3:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_BAD;
        break;
    }

    switch (type) {
    case POSTSHOTANIM_NEUTRAL:
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
        break;
    case POSTSHOTANIM_GOOD:
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
        break;
    case POSTSHOTANIM_VERY_GOOD:
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        break;
    case POSTSHOTANIM_BEST:
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGHEST;
        break;
    }

    gPlayerEmotions[ePlayerID].nPredictedAnimationType = gPlayerEmotions[ePlayerID].nAnimationType;
    gPlayerEmotions[ePlayerID].nPredictedType = gPlayerEmotions[ePlayerID].nEmotionType;
    gPlayerEmotions[ePlayerID].nPredictedStrength = gPlayerEmotions[ePlayerID].nEmotionStrength;

    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)
            && gPlayers[ePlayerID].ball.lie == LIE_INCUP_e) {
        gPlayerEmotions[ePlayerID].nAnimationType = POSTSHOTANIM_BEST;
        gPlayerEmotions[ePlayerID].nPredictedAnimationType = POSTSHOTANIM_BEST;
        gPlayerEmotions[ePlayerID].nPredictedType = EMOTION_GOOD;
        gPlayerEmotions[ePlayerID].nPredictedStrength = EMOTIONSTRENGTH_HIGHEST;
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_GOOD;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGHEST;
    }
}

void Emotion_SetPredictedAnimationType(int ePlayerID, int type) {
    gPlayerEmotions[ePlayerID].nPredictedAnimationType = type;
}

// Tells the emotion what the ball just did. A collision does not replace the first bounce. A new
// event updates the emotion at once, except the ball dropping in the cup and the start of a swing.
void Emotion_PostBallEvent(int ePlayerID, int event) {
    int prevEvent = gPlayerEmotions[ePlayerID].nBallEvent;

    if (event == BALLEMOTIONEVENT_COLLISION) {
        if (gPlayerEmotions[ePlayerID].nBallEvent != BALLEMOTIONEVENT_FIRST_BOUNCE) {
            gPlayerEmotions[ePlayerID].nBallEvent = event;
        }
    } else {
        gPlayerEmotions[ePlayerID].nBallEvent = event;
    }
    if (event != BALLEMOTIONEVENT_IN_HOLE && event != BALLEMOTIONEVENT_SWING_START
            && prevEvent != gPlayerEmotions[ePlayerID].nBallEvent) {
        Emotion_UpdatePlayerEmotion(ePlayerID);
    }
}

// Works out the golfer's emotion for the state they are in, and raises an event when the emotion or
// its strength changes. Once the ball is holed or its yardage is up the emotion stays as it was; in
// the states outside the shot it is neutral.
void Emotion_UpdatePlayerEmotion(int ePlayerID) {
    s8 state = GOLFERSTATE_GetCurrentState(ePlayerID);
    int prevType = gPlayerEmotions[ePlayerID].nEmotionType;
    int prevStrength = gPlayerEmotions[ePlayerID].nEmotionStrength;

    switch (state) {
    case GS_PRE_SHOT:
    case GS_SHOT_SETUP:
    case GS_ZOOM:
    case GS_ELEVATOR:
    case GS_GREEN:
    case GS_KNEE_CAM:
        Emotion_PreShotEmotionUpdate(ePlayerID);
        break;
    case GS_SWING:
    case GS_TAP_IN:
        Emotion_SwingEmotionUpdate(ePlayerID);
        break;
    case GS_SIMULATE:
        Emotion_SimulateUpdate(ePlayerID);
        break;
    case GS_IN_THE_HOLE:
    case GS_SHOW_YARDAGE:
    case GS_REMOVE_BALL:
        break;
    case GS_NONE:
    case GS_GREEN_WATCH_ROLL:
    case GS_GREEN_REVERSE_PUTT:
    case GS_GREEN_MORPH:
    case GS_REPLAY_SWING:
    case GS_FADE_TO_TAP_IN:
    case GS_FADE_TO_REMOVE_BALL:
    case GS_WAIT:
    case GS_INITIAL_FLY_BY:
    case GS_MID_HOLE_FLY_BY:
    case GS_PLACE_BALL:
    default:
        gPlayerEmotions[ePlayerID].nPredictedType = EMOTION_NEUTRAL;
        gPlayerEmotions[ePlayerID].nPredictedStrength = EMOTIONSTRENGTH_LOWEST;
        gPlayerEmotions[ePlayerID].nPredictedAnimationType = POSTSHOTANIM_NEUTRAL;
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_NEUTRAL;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
        gPlayerEmotions[ePlayerID].nAnimationType = POSTSHOTANIM_NEUTRAL;
        break;
    }
    if (prevType != gPlayerEmotions[ePlayerID].nEmotionType
            || prevStrength != gPlayerEmotions[ePlayerID].nEmotionStrength) {
        EVENT_Trigger(ePlayerID, kEventID_PlayerEmotionUpdated, NULL, -1);
    }
}

// Before the shot: stronger from the rough or sand than from a good lie; on the green, strongest when
// the putt would win and next when it would take the lead.
static void Emotion_PreShotEmotionUpdate(int ePlayerID) {
    switch (gPlayers[ePlayerID].ball.lie) {
    case LIE_TEE_e:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
        break;
    case LIE_FAIRWAY_e:
    case LIE_FAIRWAY_TIGHT_e:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
        break;
    case LIE_ROUGH_HIGH_e:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        break;
    case LIE_ROUGH_e:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        break;
    case LIE_THICK_ROUGH_e:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        break;
    case LIE_SAND_HIGH_e:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        break;
    case LIE_SAND_MEDIUM_e:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        break;
    case LIE_SAND_DEEP_e:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        break;
    case LIE_GREEN_e:
        if (gpGame->pfnIsPuttForWin(ePlayerID)) {
            gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGHEST;
        } else if (gpGame->pfnIsPuttForLead(ePlayerID)) {
            gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        } else {
            gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
        }
        break;
    case LIE_FRINGE_e:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
        break;
    case LIE_CARTPATH_e:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
        break;
    default:
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
        break;
    }
}

// At the swing: for a putt or a full swing, stronger the farther the target is. A chip, pitch, punch or
// flop gets the lowest, and a putt big enough for a GameBreaker a high one whatever its length.
static void Emotion_SwingEmotionUpdate(int ePlayerID) {
    f32 aimToPos[3];
    f32 aimToPosLength;

    if (GameEffects_IsScriptedGameBreaker(ePlayerID)) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        return;
    }
    LLMath_Subtract3(gPlayers[ePlayerID].Pos, gPlayers[ePlayerID].targetPos, aimToPos);
    aimToPos[1] = 0.0f;
    aimToPosLength = Math_Sqrt(LLMath_LengthSquared3(aimToPos));
    gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_PRE_SHOT;
    switch (gPlayers[ePlayerID].type) {
    case SHOT_TYPE_PUTT_e:
        if (aimToPosLength > 20.0f) {
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        } else if (aimToPosLength > 10.0f) {
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
        } else {
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
        }
        break;
    case SHOT_TYPE_DRIVE_e:
        if (aimToPosLength > 250.0f) {
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        } else if (aimToPosLength > 100.0f) {
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
        } else {
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
        }
        break;
    case SHOT_TYPE_CHIP_e:
    case SHOT_TYPE_PITCH_e:
    case SHOT_TYPE_PUNCH_e:
    case SHOT_TYPE_FLOP_e:
    case SHOT_TYPE_UNUSED1_e:
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
        break;
    case SHOT_TYPE_UNUSED2_e:
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        break;
    default:
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
        break;
    }
}

// While the ball moves: what it last did decides the emotion.
static void Emotion_SimulateUpdate(int ePlayerID) {
    switch (gPlayerEmotions[ePlayerID].nBallEvent) {
    case BALLEMOTIONEVENT_HIT:
        Emotion_BallHitUpdate(ePlayerID);
        break;
    case BALLEMOTIONEVENT_COLLISION:
        Emotion_BallCollisionUpdate(ePlayerID);
        break;
    case BALLEMOTIONEVENT_FIRST_BOUNCE:
        Emotion_BallBounceUpdate(ePlayerID);
        break;
    case BALLEMOTIONEVENT_TOP_OF_ARC:
        Emotion_BallTopOfArcUpdate(ePlayerID);
        break;
    }
}

// Judges the shot by where the ball ended: out of bounds or picked up at the stroke limit is very bad;
// with a GameBreaker on it is the best, if a scripted one got what it was up for; anything else is
// neutral, and so is every shot of the lessons. Outside the lessons predicted judges the look-ahead
// ball and sets only the predicted emotion; both callers ask for that, so the other half never runs.
void Emotion_PostShotUpdate(int ePlayerID, u8 predicted) {
    PhysicsBall_t* ball;

    if (GM_GetModeType() == GM_Lessons_mode) {
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
        gPlayerEmotions[ePlayerID].nPredictedStrength = EMOTIONSTRENGTH_LOWEST;
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_NEUTRAL;
        gPlayerEmotions[ePlayerID].nPredictedType = EMOTION_NEUTRAL;
        gPlayerEmotions[ePlayerID].nAnimationType = POSTSHOTANIM_NEUTRAL;
        gPlayerEmotions[ePlayerID].nPredictedAnimationType = POSTSHOTANIM_NEUTRAL;
        return;
    }
    if (predicted) {
        ball = &gPlayers[ePlayerID].estimatedBall;
    } else {
        ball = &gPlayers[ePlayerID].ball;
    }
    if (GM_IsBallOOB(ePlayerID, ball)) {
        if (predicted) {
            gPlayerEmotions[ePlayerID].nPredictedStrength = EMOTIONSTRENGTH_HIGHEST;
            gPlayerEmotions[ePlayerID].nPredictedType = EMOTION_BAD;
            gPlayerEmotions[ePlayerID].nPredictedAnimationType = POSTSHOTANIM_VERY_BAD;
            return;
        }
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGHEST;
        gPlayerEmotions[ePlayerID].nPredictedStrength = EMOTIONSTRENGTH_HIGHEST;
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_BAD;
        gPlayerEmotions[ePlayerID].nPredictedType = EMOTION_BAD;
        gPlayerEmotions[ePlayerID].nAnimationType = POSTSHOTANIM_VERY_BAD;
        gPlayerEmotions[ePlayerID].nPredictedAnimationType = POSTSHOTANIM_VERY_BAD;
        return;
    }
    if (Emotion_DoesShotExceedLimit(ePlayerID, predicted)) {
        if (predicted) {
            gPlayerEmotions[ePlayerID].nPredictedStrength = EMOTIONSTRENGTH_HIGHEST;
            gPlayerEmotions[ePlayerID].nPredictedType = EMOTION_BAD;
            gPlayerEmotions[ePlayerID].nPredictedAnimationType = POSTSHOTANIM_VERY_BAD;
            return;
        }
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGHEST;
        gPlayerEmotions[ePlayerID].nPredictedStrength = EMOTIONSTRENGTH_HIGHEST;
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_BAD;
        gPlayerEmotions[ePlayerID].nPredictedType = EMOTION_BAD;
        gPlayerEmotions[ePlayerID].nAnimationType = POSTSHOTANIM_VERY_BAD;
        gPlayerEmotions[ePlayerID].nPredictedAnimationType = POSTSHOTANIM_VERY_BAD;
        return;
    }
    if (GameEffects_IsGameBreakerOn()
        && (!GameEffects_IsScriptedMomentOn() || GameEffects_ScriptedGBDidIt(ball, ePlayerID, predicted))) {
        if (predicted) {
            gPlayerEmotions[ePlayerID].nPredictedStrength = EMOTIONSTRENGTH_HIGHEST;
            gPlayerEmotions[ePlayerID].nPredictedType = EMOTION_GOOD;
            gPlayerEmotions[ePlayerID].nPredictedAnimationType = POSTSHOTANIM_BEST;
            return;
        }
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGHEST;
        gPlayerEmotions[ePlayerID].nPredictedStrength = EMOTIONSTRENGTH_HIGHEST;
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_GOOD;
        gPlayerEmotions[ePlayerID].nPredictedType = EMOTION_GOOD;
        gPlayerEmotions[ePlayerID].nAnimationType = POSTSHOTANIM_BEST;
        gPlayerEmotions[ePlayerID].nPredictedAnimationType = POSTSHOTANIM_BEST;
        return;
    }
    if (predicted) {
        gPlayerEmotions[ePlayerID].nPredictedStrength = EMOTIONSTRENGTH_LOWEST;
        gPlayerEmotions[ePlayerID].nPredictedType = EMOTION_NEUTRAL;
        gPlayerEmotions[ePlayerID].nPredictedAnimationType = POSTSHOTANIM_NEUTRAL;
        return;
    }
    gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
    gPlayerEmotions[ePlayerID].nPredictedStrength = EMOTIONSTRENGTH_LOWEST;
    gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_NEUTRAL;
    gPlayerEmotions[ePlayerID].nPredictedType = EMOTION_NEUTRAL;
    gPlayerEmotions[ePlayerID].nAnimationType = POSTSHOTANIM_NEUTRAL;
    gPlayerEmotions[ePlayerID].nPredictedAnimationType = POSTSHOTANIM_NEUTRAL;
}

// At the hit: good when the swing's power is close to the power that reaches the target, or when a
// shot that needs nearly all of it was hit past full power; bad when it is far off.
static void Emotion_BallHitUpdate(int ePlayerID) {
    f32 estimatedStrength = EXPERT_ChooseStrength(ePlayerID);
    f32 strengthDiff;

    if (estimatedStrength > 0.95f && SW_vGetShotPower(ePlayerID) > 1.0f
            && SW_vGetShotPower(ePlayerID) > 1.0f) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_GOOD;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        return;
    }
    strengthDiff = fabsf(estimatedStrength - SW_vGetShotPower(ePlayerID));
    if (strengthDiff < 0.2f) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_GOOD;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
    } else if (strengthDiff < 0.3f) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_NEUTRAL;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
    } else if (strengthDiff < 0.4f) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_BAD;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
    } else {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_BAD;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
    }
}

// At a collision with no first bounce before it: bad.
static void Emotion_BallCollisionUpdate(int ePlayerID) {
    gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_BAD;
    gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
}

// At the first bounce: good on the green, the fringe or the fairway, bad in the rough or sand, neutral
// anywhere else.
static void Emotion_BallBounceUpdate(int ePlayerID) {
    const TGD_MaterialInfo* lie =
        Ter_GetSupportingGroundMaterial(Ter_GetTGD(), gPlayers[ePlayerID].ball.location);

    if (lie == NULL) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_NEUTRAL;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
    } else if (lie->lieID == SURFCLASS_ROUGH_e) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_BAD;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
    } else if (lie->lieID == SURFCLASS_SAND_e) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_BAD;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
    } else if (lie->lieID == SURFCLASS_GREEN_e) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_GOOD;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
    } else if (lie->lieID == SURFCLASS_THICK_ROUGH_e) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_BAD;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
    } else if (lie->lieID == SURFCLASS_FRINGE_e) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_GOOD;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
    } else if (lie->lieID == SURFCLASS_FAIRWAY_e) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_GOOD;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
    } else {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_NEUTRAL;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
    }
}

// At the top of the flight, by how straight the ball is going: the cosine of the angle across the
// ground between the aim and the ball, seen from the golfer. A good or bad emotion gets one stronger
// within 26 degrees, one weaker past 37 and two weaker past 45; going below the lowest turns good
// into bad and bad into good. Any other emotion becomes good or bad by the same angles.
static void Emotion_BallTopOfArcUpdate(int ePlayerID) {
    f32 playerToAim[4];
    f32 playerToBall[4];
    f32 angle;
    int curStrength;

    LLMath_Subtract3(gPlayers[ePlayerID].targetPos, gPlayers[ePlayerID].Pos, playerToAim);
    LLMath_Subtract3(gPlayers[ePlayerID].ball.location, gPlayers[ePlayerID].Pos, playerToBall);
    playerToAim[1] = 0.0f;
    playerToBall[1] = 0.0f;
    if (0.0f != playerToAim[0] && 0.0f != playerToAim[2]) {
        LLMath_Normalize3(playerToAim, playerToAim);
    }
    if (0.0f != playerToBall[0] && 0.0f != playerToBall[2]) {
        LLMath_Normalize3(playerToBall, playerToBall);
    }
    angle = LLMath_DotProduct3(playerToAim, playerToBall);
    curStrength = gPlayerEmotions[ePlayerID].nEmotionStrength;
    if (gPlayerEmotions[ePlayerID].nEmotionType == EMOTION_GOOD) {
        if (angle > 0.9f) {
            curStrength++;
        } else if (!(angle > 0.8f)) {
            if (angle > 0.7f) {
                curStrength--;
            } else {
                curStrength -= 2;
            }
        }
        if (curStrength > EMOTIONSTRENGTH_HIGH) {
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        } else if (curStrength < EMOTIONSTRENGTH_LOWEST) {
            gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_BAD;
            gPlayerEmotions[ePlayerID].nEmotionStrength = -curStrength;
        } else {
            gPlayerEmotions[ePlayerID].nEmotionStrength = curStrength;
        }
    } else if (gPlayerEmotions[ePlayerID].nEmotionType == EMOTION_BAD) {
        if (angle > 0.9f) {
            curStrength++;
        } else if (!(angle > 0.8f)) {
            if (angle > 0.7f) {
                curStrength--;
            } else {
                curStrength -= 2;
            }
        }
        if (curStrength > EMOTIONSTRENGTH_HIGH) {
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_HIGH;
        } else if (curStrength < EMOTIONSTRENGTH_LOWEST) {
            gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_GOOD;
            gPlayerEmotions[ePlayerID].nEmotionStrength = -curStrength;
        } else {
            gPlayerEmotions[ePlayerID].nEmotionStrength = curStrength;
        }
    } else if (angle > 0.9f) {
        gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_GOOD;
        gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
    } else if (!(angle > 0.8f)) {
        if (angle > 0.7f) {
            gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_BAD;
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOWEST;
        } else {
            gPlayerEmotions[ePlayerID].nEmotionType = EMOTION_BAD;
            gPlayerEmotions[ePlayerID].nEmotionStrength = EMOTIONSTRENGTH_LOW;
        }
    }
}

// Empties the suspense meter: as a swing starts, when the ball stops, and as a speed golf shot or run
// starts.
void Emotion_ResetSuspenseMeter(int ePlayerID) {
    gPlayerEmotions[ePlayerID].bSuspenseActive = 0;
    gPlayerEmotions[ePlayerID].bBallOffLine = 0;
    gPlayerEmotions[ePlayerID].bSuspenseChanged = 0;
    gPlayerEmotions[ePlayerID].bTopOfArcBuildup = 0;
    gPlayerEmotions[ePlayerID].nSuspenseCircle = -1;
}

// Reads the suspense meter: pLevel gets how near the ball has come, 0 to 3 (the nearest), or -1 when
// the meter is off or the level has already been read. Answers 1 once the ball has gone off line.
u8 Emotion_GetSuspenseMeter(int ePlayerID, s32* pLevel) {
    EmotionStruct_t* pem = &gPlayerEmotions[ePlayerID];
    u8 ret = 0;
    int level;

    if (!pem->bSuspenseActive) {
        *pLevel = -1;
    } else {
        if (pem->nSuspenseCircle != -1) {
            level = SUSPENSE_NUM_CIRCLES - 1 - pem->nSuspenseCircle;
        } else {
            level = 0;
        }
        if (pem->bBallOffLine) {
            *pLevel = level;
            ret = 1;
        } else if (pem->bSuspenseChanged) {
            *pLevel = level;
            pem->bSuspenseChanged = 0;
        } else {
            *pLevel = -1;
        }
    }
    return ret;
}

// Every frame of the shot. A rolling ball that has come within 9.3 yards of the pin, but not 3.5
// inches, runs the meter: the circle around the pin it has reached. It stops for good once the ball
// heads more than 30 degrees off the pin, unless the shot is expected to end well. A ball in flight
// starts the crowd's build-up once it is within 40 yards; the distance is the nearest the ball has
// come, which only falls during a shot, so the branch that stops the build-up never runs.
void Emotion_UpdateSuspenseMeter(int ePlayerID) {
    EmotionStruct_t* pem = &gPlayerEmotions[ePlayerID];
    PhysicsBall_t* pball = &gPlayers[ePlayerID].ball;
    TGD_TerrainInfo* pTerrainGameData = Ter_GetTGD();
    f32 vecBallToCup[4];
    f32 circleRadii[SUSPENSE_NUM_CIRCLES] = {0.5f, 2.0f, 4.5f, 9.3f};   // yards
    f32 vecBallVel[4];
    f32 dist;
    u8 estimateGood;
    int thiscircle;

    if (pTerrainGameData == NULL || pem->bBallOffLine) return;

    LLMath_Subtract3(&pTerrainGameData->pin[Game_CurrentPinSet()].x, pball->location, vecBallToCup);
    pem->bSuspenseActive = 0;
    dist = pball->closestToCupThisShot;
    switch (pball->state) {
    case PHYSICS_BALLSTATE_BallRollingAndSlipping_e:
    case PHYSICS_BALLSTATE_BallPureRolling_e:
        if (dist < 9.3f && dist > 3.5f / 36.0f && pball->speed > 0.0f) {
            estimateGood = pem->nPredictedType == EMOTION_GOOD
                           && pem->nPredictedStrength >= EMOTIONSTRENGTH_LOW;
            pem->bSuspenseActive = 1;
            LLMath_Scale3(1.0f / dist, vecBallToCup, vecBallToCup);
            // speed is in yards a second and linearVelocity in inches a 60th of one
            LLMath_Scale3(1.0f / ((12.0f * (3.0f * pball->speed)) / 60.0f), pball->linearVelocity,
                          vecBallVel);
            if (vecBallToCup[0] * vecBallVel[0] + vecBallToCup[2] * vecBallVel[2] < 0.866f
                    && !estimateGood) {
                pem->bBallOffLine = 1;
                return;
            }
            thiscircle = SUSPENSE_NUM_CIRCLES - 1;
            if (dist < circleRadii[0]) {
                thiscircle = 0;
            } else if (dist < circleRadii[1]) {
                thiscircle = 1;
            } else if (dist < circleRadii[2]) {
                thiscircle = 2;
            }
            if (thiscircle < 0) {
                thiscircle = 0;
            }
            if (thiscircle > SUSPENSE_NUM_CIRCLES - 1) {
                thiscircle = SUSPENSE_NUM_CIRCLES - 1;
            }
            if (thiscircle != pem->nSuspenseCircle) {
                pem->bSuspenseChanged = 1;
            }
            pem->nSuspenseCircle = thiscircle;
        }
        break;
    case PHYSICS_BALLSTATE_BallFlying_e:
        if (!pem->bTopOfArcBuildup) {
            if (dist < 40.0f) {
                pem->bTopOfArcBuildup = 1;
                Gaud_InitTopOfArcBuildup();
            }
        } else if (dist >= 40.0f) {
            Gaud_ExitTopOfArcBuildup();
            pem->bTopOfArcBuildup = 0;
        }
        break;
    }
}

// Whether the shot ends the hole at the stroke limit. predicted: counting this shot, and not when the
// look-ahead ball is in the cup; otherwise, whether the ball has been picked up.
static u8 Emotion_DoesShotExceedLimit(int ePlayerID, u8 predicted) {
    if (predicted) {
        if (gPlayers[ePlayerID].estimatedBall.lie != LIE_INCUP_e) {
            return GM_IsShotOverLimit(ePlayerID,
                                      gPlayers[ePlayerID].strokes[GM_GetCurrentHoleIndex()] + 1) != 0;
        }
        return 0;
    }
    return gPlayers[ePlayerID].shotLimitExceeded != 0;
}

// The difference of two points: src1 less src2.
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

// A scripted GameBreaker is up.
u8 GameEffects_IsScriptedMomentOn(void) {
    return gGameEffects.bGameBreaker && gGameEffects.nGBType == GB_SCRIPTED;
}
