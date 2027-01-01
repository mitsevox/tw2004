// emotion.c: the golfers' emotions. After each shot a player's PlayerEmotion (golfer.h) records how
// the shot turned out, and that picks the reaction the golfer plays.

#include "game.h"
#include "physics.h"

PlayerEmotion gPlayerEmotions[NUM_PLAYER_SLOTS];

static void fn_8006AE50(int nPlayer);
static void fn_8006B0B8(int nPlayer);
static void fn_8006B250(int nPlayer);
static void fn_8006B57C(int nPlayer);
static void fn_8006B6D0(int nPlayer);
static void fn_8006B6F0(int nPlayer);
static void fn_8006B87C(int nPlayer);
static u8   fn_8006BDC8(int nPlayer, u8 bBefore);
static void fn_8006BE80(f32* pA, f32* pB, f32* pOut);

int fn_8006AA70(int nPlayer) {
    return gPlayerEmotions[nPlayer].nEmotionType;
}

int fn_8006AA84(int nPlayer) {
    return gPlayerEmotions[nPlayer].nEmotionStrength;
}

int fn_8006AA9C(int nPlayer) {
    return gPlayerEmotions[nPlayer].nPredictedAnimationType;
}

// Records how a shot turned out. The mode is asked about the shot with the hole's stroke count
// one lower; if it says so and the ball is in the cup, the outcome becomes 2.
void Emotion_SetAnimationType(int nPlayer, int nResult) {
    gPlayers[nPlayer].strokes[gpGame->nCurHole]--;
    if (gpGame->pfnIsPuttForWin(nPlayer) && gPlayers[nPlayer].ball.nLie == LIE_INCUP_e) {
        nResult = 2;
    }
    gPlayers[nPlayer].strokes[gpGame->nCurHole]++;
    gPlayerEmotions[nPlayer].nAnimationType = nResult;

    switch (nResult) {
    case 0:
    case 1:
    case 2:
        gPlayerEmotions[nPlayer].nEmotionType = 0;
        break;
    case 3:
    case 4:
    case 6:
    case 7:
        gPlayerEmotions[nPlayer].nEmotionType = 1;
        break;
    }

    switch (nResult) {
    case 5:
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
        break;
    case 0:
        gPlayerEmotions[nPlayer].nEmotionStrength = 1;
        break;
    case 1:
        gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        break;
    case 2:
        gPlayerEmotions[nPlayer].nEmotionStrength = 3;
        break;
    }

    gPlayerEmotions[nPlayer].nPredictedAnimationType = gPlayerEmotions[nPlayer].nAnimationType;
    gPlayerEmotions[nPlayer].nPredictedType = gPlayerEmotions[nPlayer].nEmotionType;
    gPlayerEmotions[nPlayer].nPredictedStrength = gPlayerEmotions[nPlayer].nEmotionStrength;

    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)
            && gPlayers[nPlayer].ball.nLie == LIE_INCUP_e) {
        gPlayerEmotions[nPlayer].nAnimationType = 2;
        gPlayerEmotions[nPlayer].nPredictedAnimationType = 2;
        gPlayerEmotions[nPlayer].nPredictedType = 0;
        gPlayerEmotions[nPlayer].nPredictedStrength = 3;
        gPlayerEmotions[nPlayer].nEmotionType = 0;
        gPlayerEmotions[nPlayer].nEmotionStrength = 3;
    }
}

void Emotion_SetPredictedAnimationType(int nPlayer, int nResult) {
    gPlayerEmotions[nPlayer].nPredictedAnimationType = nResult;
}

// Sets the ball event nBallEvent (which reaction fn_8006B250 works out). Event 1 does not replace
// event 2; a change to anything but 4 or 5 updates the golfer's emotion at once.
void fn_8006ACF8(int nPlayer, int a) {
    int nOld = gPlayerEmotions[nPlayer].nBallEvent;

    if (a == 1) {
        if (gPlayerEmotions[nPlayer].nBallEvent != 2) {
            gPlayerEmotions[nPlayer].nBallEvent = a;
        }
    } else {
        gPlayerEmotions[nPlayer].nBallEvent = a;
    }
    if (a != 4 && a != 5 && nOld != gPlayerEmotions[nPlayer].nBallEvent) {
        Emotion_UpdatePlayerEmotion(nPlayer);
    }
}

// Works out the golfer's emotion for his current state; a change of nEmotionType or nEmotionStrength raises
// event 42.
void Emotion_UpdatePlayerEmotion(int nPlayer) {
    s8 nState = GOLFERSTATE_GetCurrentState(nPlayer);
    int nWas0 = gPlayerEmotions[nPlayer].nEmotionType;
    int nWas4 = gPlayerEmotions[nPlayer].nEmotionStrength;

    switch (nState) {
    case GS_PRE_SHOT:
    case GS_SHOT_SETUP:
    case GS_ZOOM:
    case GS_ELEVATOR:
    case GS_GREEN:
    case GS_KNEE_CAM:
        fn_8006AE50(nPlayer);
        break;
    case GS_SWING:
    case GS_TAP_IN:
        fn_8006B0B8(nPlayer);
        break;
    case GS_SIMULATE:
        fn_8006B250(nPlayer);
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
        gPlayerEmotions[nPlayer].nPredictedType = 4;
        gPlayerEmotions[nPlayer].nPredictedStrength = 0;
        gPlayerEmotions[nPlayer].nPredictedAnimationType = 5;
        gPlayerEmotions[nPlayer].nEmotionType = 4;
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
        gPlayerEmotions[nPlayer].nAnimationType = 5;
        break;
    }
    if (nWas0 != gPlayerEmotions[nPlayer].nEmotionType || nWas4
        != gPlayerEmotions[nPlayer].nEmotionStrength) {
        EVENT_Trigger(nPlayer, 42, NULL, -1);
    }
}

// Before the shot: the emotion from the ball's lie.
static void fn_8006AE50(int nPlayer) {
    switch (gPlayers[nPlayer].ball.nLie) {
    case LIE_TEE_e:
        gPlayerEmotions[nPlayer].nEmotionType = 2;
        gPlayerEmotions[nPlayer].nEmotionStrength = 1;
        break;
    case LIE_FAIRWAY_e:
    case LIE_FAIRWAY_TIGHT_e:
        gPlayerEmotions[nPlayer].nEmotionType = 2;
        gPlayerEmotions[nPlayer].nEmotionStrength = 1;
        break;
    case LIE_ROUGH_HIGH_e:
        gPlayerEmotions[nPlayer].nEmotionType = 2;
        gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        break;
    case LIE_ROUGH_e:
        gPlayerEmotions[nPlayer].nEmotionType = 2;
        gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        break;
    case LIE_THICK_ROUGH_e:
        gPlayerEmotions[nPlayer].nEmotionType = 2;
        gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        break;
    case LIE_SAND_HIGH_e:
        gPlayerEmotions[nPlayer].nEmotionType = 2;
        gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        break;
    case LIE_SAND_MEDIUM_e:
        gPlayerEmotions[nPlayer].nEmotionType = 2;
        gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        break;
    case LIE_SAND_DEEP_e:
        gPlayerEmotions[nPlayer].nEmotionType = 2;
        gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        break;
    case LIE_GREEN_e:
        if (gpGame->pfnIsPuttForWin(nPlayer)) {
            gPlayerEmotions[nPlayer].nEmotionType = 2;
            gPlayerEmotions[nPlayer].nEmotionStrength = 3;
        } else if (gpGame->pfnIsPuttForLead(nPlayer)) {
            gPlayerEmotions[nPlayer].nEmotionType = 2;
            gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        } else {
            gPlayerEmotions[nPlayer].nEmotionType = 2;
            gPlayerEmotions[nPlayer].nEmotionStrength = 1;
        }
        break;
    case LIE_FRINGE_e:
        gPlayerEmotions[nPlayer].nEmotionType = 2;
        gPlayerEmotions[nPlayer].nEmotionStrength = 1;
        break;
    case LIE_CARTPATH_e:
        gPlayerEmotions[nPlayer].nEmotionType = 2;
        gPlayerEmotions[nPlayer].nEmotionStrength = 1;
        break;
    default:
        gPlayerEmotions[nPlayer].nEmotionType = 2;
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
        break;
    }
}

// Over the ball: the emotion from the distance to the target (ignoring height). A GameBreaker lie
// is always 2.
static void fn_8006B0B8(int nPlayer) {
    f32 vToTarget[3];
    f32 fDist;

    // fake match: the (u8), the caller tests only the low byte
    if ((u8)GameEffects_IsScriptedGameBreaker(nPlayer)) {
        gPlayerEmotions[nPlayer].nEmotionType = 2;
        gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        return;
    }
    fn_8006BE80(gPlayers[nPlayer].Pos, gPlayers[nPlayer].targetPos, vToTarget);
    vToTarget[1] = 0.0f;
    fDist = Math_Sqrt(LLMath_LengthSquared3(vToTarget));
    gPlayerEmotions[nPlayer].nEmotionType = 2;
    switch (gPlayers[nPlayer].type) {
    case SHOT_TYPE_PUTT_e:
        if (fDist > 20.0f) {
            gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        } else if (fDist > 10.0f) {
            gPlayerEmotions[nPlayer].nEmotionStrength = 1;
        } else {
            gPlayerEmotions[nPlayer].nEmotionStrength = 0;
        }
        break;
    case SHOT_TYPE_DRIVE_e:
        if (fDist > 250.0f) {
            gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        } else if (fDist > 100.0f) {
            gPlayerEmotions[nPlayer].nEmotionStrength = 1;
        } else {
            gPlayerEmotions[nPlayer].nEmotionStrength = 0;
        }
        break;
    case SHOT_TYPE_CHIP_e:
    case SHOT_TYPE_PITCH_e:
    case SHOT_TYPE_PUNCH_e:
    case SHOT_TYPE_FLOP_e:
    case SHOT_TYPE_UNUSED1_e:
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
        break;
    case SHOT_TYPE_UNUSED2_e:
        gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        break;
    default:
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
        break;
    }
}

static void fn_8006B250(int nPlayer) {
    switch (gPlayerEmotions[nPlayer].nBallEvent) {
    case 0:
        fn_8006B57C(nPlayer);
        break;
    case 1:
        fn_8006B6D0(nPlayer);
        break;
    case 2:
        fn_8006B6F0(nPlayer);
        break;
    case 3:
        fn_8006B87C(nPlayer);
        break;
    }
}

// The shot's outcome from where the ball ended (bBefore: from the look-ahead ball, and only the
// kept copy nPredictedType, nPredictedStrength, nPredictedAnimationType is set): out of bounds or
// the stroke limit 4, a GameBreaker 2 (a scripted one only when GameEffects_ScriptedGBDidIt passes
// it), anything else 5.
void fn_8006B2C4(int nPlayer, u8 bBefore) {
    Ball* pBall;

    if (GM_GetModeType() == GM_Lessons_mode) {
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
        gPlayerEmotions[nPlayer].nPredictedStrength = 0;
        gPlayerEmotions[nPlayer].nEmotionType = 4;
        gPlayerEmotions[nPlayer].nPredictedType = 4;
        gPlayerEmotions[nPlayer].nAnimationType = 5;
        gPlayerEmotions[nPlayer].nPredictedAnimationType = 5;
        return;
    }
    if (bBefore) {
        pBall = &gPlayers[nPlayer].estimatedBall;
    } else {
        pBall = &gPlayers[nPlayer].ball;
    }
    if (GM_IsBallOOB(nPlayer, pBall)) {
        if (bBefore) {
            gPlayerEmotions[nPlayer].nPredictedStrength = 3;
            gPlayerEmotions[nPlayer].nPredictedType = 1;
            gPlayerEmotions[nPlayer].nPredictedAnimationType = 4;
            return;
        }
        gPlayerEmotions[nPlayer].nEmotionStrength = 3;
        gPlayerEmotions[nPlayer].nPredictedStrength = 3;
        gPlayerEmotions[nPlayer].nEmotionType = 1;
        gPlayerEmotions[nPlayer].nPredictedType = 1;
        gPlayerEmotions[nPlayer].nAnimationType = 4;
        gPlayerEmotions[nPlayer].nPredictedAnimationType = 4;
        return;
    }
    if (fn_8006BDC8(nPlayer, bBefore)) {
        if (bBefore) {
            gPlayerEmotions[nPlayer].nPredictedStrength = 3;
            gPlayerEmotions[nPlayer].nPredictedType = 1;
            gPlayerEmotions[nPlayer].nPredictedAnimationType = 4;
            return;
        }
        gPlayerEmotions[nPlayer].nEmotionStrength = 3;
        gPlayerEmotions[nPlayer].nPredictedStrength = 3;
        gPlayerEmotions[nPlayer].nEmotionType = 1;
        gPlayerEmotions[nPlayer].nPredictedType = 1;
        gPlayerEmotions[nPlayer].nAnimationType = 4;
        gPlayerEmotions[nPlayer].nPredictedAnimationType = 4;
        return;
    }
    if (GameEffects_IsGameBreakerOn()
        && (!fn_8006BEA4() || GameEffects_ScriptedGBDidIt(pBall, nPlayer, bBefore))) {
        if (bBefore) {
            gPlayerEmotions[nPlayer].nPredictedStrength = 3;
            gPlayerEmotions[nPlayer].nPredictedType = 0;
            gPlayerEmotions[nPlayer].nPredictedAnimationType = 2;
            return;
        }
        gPlayerEmotions[nPlayer].nEmotionStrength = 3;
        gPlayerEmotions[nPlayer].nPredictedStrength = 3;
        gPlayerEmotions[nPlayer].nEmotionType = 0;
        gPlayerEmotions[nPlayer].nPredictedType = 0;
        gPlayerEmotions[nPlayer].nAnimationType = 2;
        gPlayerEmotions[nPlayer].nPredictedAnimationType = 2;
        return;
    }
    if (bBefore) {
        gPlayerEmotions[nPlayer].nPredictedStrength = 0;
        gPlayerEmotions[nPlayer].nPredictedType = 4;
        gPlayerEmotions[nPlayer].nPredictedAnimationType = 5;
        return;
    }
    gPlayerEmotions[nPlayer].nEmotionStrength = 0;
    gPlayerEmotions[nPlayer].nPredictedStrength = 0;
    gPlayerEmotions[nPlayer].nEmotionType = 4;
    gPlayerEmotions[nPlayer].nPredictedType = 4;
    gPlayerEmotions[nPlayer].nAnimationType = 5;
    gPlayerEmotions[nPlayer].nPredictedAnimationType = 5;
}

// Reaction 0: from how the swing's power compares with the power the target asked for.
static void fn_8006B57C(int nPlayer) {
    f32 fWanted = EXPERT_ChooseStrength(nPlayer);
    f32 fMiss;

    if (fWanted > 0.95f && SW_vGetShotPower(nPlayer) > 1.0f && SW_vGetShotPower(nPlayer) > 1.0f) {
        gPlayerEmotions[nPlayer].nEmotionType = 0;
        gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        return;
    }
    fMiss = fabsf(fWanted - SW_vGetShotPower(nPlayer));
    if (fMiss < 0.2f) {
        gPlayerEmotions[nPlayer].nEmotionType = 0;
        gPlayerEmotions[nPlayer].nEmotionStrength = 1;
    } else if (fMiss < 0.3f) {
        gPlayerEmotions[nPlayer].nEmotionType = 4;
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
    } else if (fMiss < 0.4f) {
        gPlayerEmotions[nPlayer].nEmotionType = 1;
        gPlayerEmotions[nPlayer].nEmotionStrength = 1;
    } else {
        gPlayerEmotions[nPlayer].nEmotionType = 1;
        gPlayerEmotions[nPlayer].nEmotionStrength = 2;
    }
}

// Reaction 1.
static void fn_8006B6D0(int nPlayer) {
    gPlayerEmotions[nPlayer].nEmotionType = 1;
    gPlayerEmotions[nPlayer].nEmotionStrength = 1;
}

// Reaction 2: from the surface class under the ball.
static void fn_8006B6F0(int nPlayer) {
    const TGD_MaterialInfo* pSurface =
        Ter_GetSupportingGroundMaterial(Ter_GetTGD(), gPlayers[nPlayer].ball.vPos);

    if (pSurface == NULL) {
        gPlayerEmotions[nPlayer].nEmotionType = 4;
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
    } else if (pSurface->lieID == SURFCLASS_ROUGH_e) {
        gPlayerEmotions[nPlayer].nEmotionType = 1;
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
    } else if (pSurface->lieID == SURFCLASS_SAND_e) {
        gPlayerEmotions[nPlayer].nEmotionType = 1;
        gPlayerEmotions[nPlayer].nEmotionStrength = 1;
    } else if (pSurface->lieID == SURFCLASS_GREEN_e) {
        gPlayerEmotions[nPlayer].nEmotionType = 0;
        gPlayerEmotions[nPlayer].nEmotionStrength = 1;
    } else if (pSurface->lieID == SURFCLASS_THICK_ROUGH_e) {
        gPlayerEmotions[nPlayer].nEmotionType = 1;
        gPlayerEmotions[nPlayer].nEmotionStrength = 1;
    } else if (pSurface->lieID == SURFCLASS_FRINGE_e) {
        gPlayerEmotions[nPlayer].nEmotionType = 0;
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
    } else if (pSurface->lieID == SURFCLASS_FAIRWAY_e) {
        gPlayerEmotions[nPlayer].nEmotionType = 0;
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
    } else {
        gPlayerEmotions[nPlayer].nEmotionType = 4;
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
    }
}

// Reaction 3: from how straight the ball is going, the cosine between the aim and where the ball
// is now (both flat): straighter moves nEmotionStrength up, wider moves it down and may flip nEmotionType
// between 0 and 1.
static void fn_8006B87C(int nPlayer) {
    f32 vAim[4];
    f32 vShot[4];
    f32 fDot;
    int nLevel;

    fn_8006BE80(gPlayers[nPlayer].targetPos, gPlayers[nPlayer].Pos, vAim);
    fn_8006BE80(gPlayers[nPlayer].ball.vPos, gPlayers[nPlayer].Pos, vShot);
    vAim[1] = 0.0f;
    vShot[1] = 0.0f;
    if (0.0f != vAim[0] && 0.0f != vAim[2]) {
        LLMath_Normalize3(vAim, vAim);
    }
    if (0.0f != vShot[0] && 0.0f != vShot[2]) {
        LLMath_Normalize3(vShot, vShot);
    }
    fDot = LLMath_DotProduct3(vAim, vShot);
    nLevel = gPlayerEmotions[nPlayer].nEmotionStrength;
    if (gPlayerEmotions[nPlayer].nEmotionType == 0) {
        if (fDot > 0.9f) {
            nLevel++;
        } else if (!(fDot > 0.8f)) {
            if (fDot > 0.7f) {
                nLevel--;
            } else {
                nLevel -= 2;
            }
        }
        if (nLevel > 2) {
            gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        } else if (nLevel < 0) {
            gPlayerEmotions[nPlayer].nEmotionType = 1;
            gPlayerEmotions[nPlayer].nEmotionStrength = -nLevel;
        } else {
            gPlayerEmotions[nPlayer].nEmotionStrength = nLevel;
        }
    } else if (gPlayerEmotions[nPlayer].nEmotionType == 1) {
        if (fDot > 0.9f) {
            nLevel++;
        } else if (!(fDot > 0.8f)) {
            if (fDot > 0.7f) {
                nLevel--;
            } else {
                nLevel -= 2;
            }
        }
        if (nLevel > 2) {
            gPlayerEmotions[nPlayer].nEmotionStrength = 2;
        } else if (nLevel < 0) {
            gPlayerEmotions[nPlayer].nEmotionType = 0;
            gPlayerEmotions[nPlayer].nEmotionStrength = -nLevel;
        } else {
            gPlayerEmotions[nPlayer].nEmotionStrength = nLevel;
        }
    } else if (fDot > 0.9f) {
        gPlayerEmotions[nPlayer].nEmotionType = 0;
        gPlayerEmotions[nPlayer].nEmotionStrength = 0;
    } else if (!(fDot > 0.8f)) {
        if (fDot > 0.7f) {
            gPlayerEmotions[nPlayer].nEmotionType = 1;
            gPlayerEmotions[nPlayer].nEmotionStrength = 0;
        } else {
            gPlayerEmotions[nPlayer].nEmotionType = 1;
            gPlayerEmotions[nPlayer].nEmotionStrength = 1;
        }
    }
}

void fn_8006BAA8(int nPlayer) {
    gPlayerEmotions[nPlayer].bSuspenseActive = 0;
    gPlayerEmotions[nPlayer].bPuttOffLine = 0;
    gPlayerEmotions[nPlayer].bSuspenseChanged = 0;
    gPlayerEmotions[nPlayer].bTopOfArcBuildup = 0;
    gPlayerEmotions[nPlayer].nSuspenseBand = -1;
}

u8 fn_8006BAD8(int nPlayer, s32* pOut) {
    PlayerEmotion* pEmotion = &gPlayerEmotions[nPlayer];
    u8 bResult = 0;
    int n;

    if (!pEmotion->bSuspenseActive) {
        *pOut = -1;
    } else {
        if (pEmotion->nSuspenseBand != -1) {
            n = 3 - pEmotion->nSuspenseBand;
        } else {
            n = 0;
        }
        if (pEmotion->bPuttOffLine) {
            *pOut = n;
            bResult = 1;
        } else if (pEmotion->bSuspenseChanged) {
            *pOut = n;
            pEmotion->bSuspenseChanged = 0;
        } else {
            *pOut = -1;
        }
    }
    return bResult;
}

// Every frame of the shot: while the ball flies, Gaud_InitTopOfArcBuildup runs once it comes within 40 of the
// pin and Gaud_ExitTopOfArcBuildup once it is out again; while it rolls near the pin it rates the putt by its
// closest approach (nSuspenseBand, a band from aBands) and notes when it stops heading for the hole.
void fn_8006BB5C(int nPlayer) {
    PlayerEmotion* pEmotion = &gPlayerEmotions[nPlayer];
    Ball* pBall = &gPlayers[nPlayer].ball;
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    f32 vToPin[4];
    f32 aBands[4] = {0.5f, 2.0f, 4.5f, 9.3f};
    f32 vVel[4];
    f32 fClosest;
    u8 bNoBreak;
    int nBand;

    if (pCourse == NULL || pEmotion->bPuttOffLine) return;

    fn_8006BE80(&pCourse->pin[Game_CurrentPinSet()].x, pBall->vPos, vToPin);
    pEmotion->bSuspenseActive = 0;
    fClosest = pBall->fClosest;
    switch (pBall->nState) {
    case PHYSICS_BALLSTATE_BallRollingAndSlipping_e:
    case PHYSICS_BALLSTATE_BallPureRolling_e:
        if (fClosest < 9.3f && fClosest > 3.5f / 36.0f && pBall->fSpeed > 0.0f) {
            bNoBreak = pEmotion->nPredictedType == 0 && pEmotion->nPredictedStrength >= 1;
            pEmotion->bSuspenseActive = 1;
            Vec3_Scale(1.0f / fClosest, vToPin, vToPin);
            Vec3_Scale(1.0f / ((12.0f * (3.0f * pBall->fSpeed)) / 60.0f), pBall->vVel, vVel);
            if (vToPin[0] * vVel[0] + vToPin[2] * vVel[2] < 0.866f && !bNoBreak) {
                pEmotion->bPuttOffLine = 1;
                return;
            }
            nBand = 3;
            if (fClosest < aBands[0]) {
                nBand = 0;
            } else if (fClosest < aBands[1]) {
                nBand = 1;
            } else if (fClosest < aBands[2]) {
                nBand = 2;
            }
            if (nBand < 0) {
                nBand = 0;
            }
            if (nBand > 3) {
                nBand = 3;
            }
            if (nBand != pEmotion->nSuspenseBand) {
                pEmotion->bSuspenseChanged = 1;
            }
            pEmotion->nSuspenseBand = nBand;
        }
        break;
    case PHYSICS_BALLSTATE_BallFlying_e:
        if (!pEmotion->bTopOfArcBuildup) {
            if (fClosest < 40.0f) {
                pEmotion->bTopOfArcBuildup = 1;
                Gaud_InitTopOfArcBuildup();
            }
        } else if (fClosest >= 40.0f) {
            Gaud_ExitTopOfArcBuildup();
            pEmotion->bTopOfArcBuildup = 0;
        }
        break;
    }
}

// With bBefore, whether one more stroke reaches the hole's stroke limit (GM_IsShotOverLimit), unless the
// ball is already in the cup; without it, the player's shotLimitExceeded.
static u8 fn_8006BDC8(int nPlayer, u8 bBefore) {
    if (bBefore) {
        if (gPlayers[nPlayer].estimatedBall.nLie != LIE_INCUP_e) {
            return GM_IsShotOverLimit(nPlayer, gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] + 1) != 0;
        }
        return 0;
    }
    return gPlayers[nPlayer].shotLimitExceeded != 0;
}

// a - b into out (three floats)
static asm void fn_8006BE80(register f32* pA, register f32* pB, register f32* pOut) {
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

// A scripted GameBreaker is on screen.
u8 fn_8006BEA4(void) {
    return gGameEffects.bGameBreaker && gGameEffects.nGBType == GB_SCRIPTED;
}
