// SitDevStateVector.c: the values the situation scripts test (the round, the golfer, the shot, the ball,
// the hole), filled in at each frame's first situation event, and the test of a situation's conditions
// against them. Last come the game mode's answers, some of which other files ask for too.

#include "game_types.h"
#include "engine.h"
#include "golfer.h"
#include "sitdev.h"
#include "game.h"
#include "game/modes/pgatoursim.h"
#include "game/modes/pgatour.h"

u32 gSitDevPredictedHitClass;   // the class of what the look-ahead ball hit, kept at its first bounce

static u8 SitDev_CompareConditions(Situation* s, int condIndex, SitDevData* pData, int condNum);

// Whether every condition of a situation holds for the player: for each state value whose bit is set in
// aTestBits, in order, the situation's next test compares that value (SitDev_CompareConditions).
// SITDEV_VALUE_LAST_CLIP's test takes no operator: its argument picks a name at pNames, which must be
// that of the golfer's last animation clip.
u8 SitDev_ConditionsMatch(Situation* s, SitDevData* pData, int playerID) {
    int nWord;
    int nBit;
    int conditionIndex = 0;
    int conditionNumber = 0;
    u8 match;
    for (nWord = 0; nWord < SITDEV_NUM_VALUE_WORDS; nWord++) {
        for (nBit = 0; nBit < 32; nBit++, conditionNumber++) {
            if (s->aTestBits[nWord] & (1 << nBit)) {
                if (conditionNumber == SITDEV_VALUE_LAST_CLIP) {
                    match = strcmp(gPlayers[playerID].pCharacterAnim->szLastClip,
                                   (char*)gpSitDevScripts->pNames +
                                       s->aArguments[conditionIndex++] * SITDEV_NAME_SIZE) == 0;
                } else {
                    match = SitDev_CompareConditions(s, conditionIndex++, pData, conditionNumber);
                }
                if (!match) return 0;
            }
        }
    }
    return 1;
}

// Whether the situation's test condIndex holds for state value condNum. The values gSitDevValueIsSigned
// marks are compared as signed for greater and less. An unknown operator fails.
static u8 SitDev_CompareConditions(Situation* s, int condIndex, SitDevData* pData, int condNum) {
    if (gSitDevValueIsSigned[condNum]) {
        switch (s->aOperators[condIndex]) {
        case SITDEV_OP_ALWAYS:
            return 1;
        case SITDEV_OP_EQUAL:
            return s->aArguments[condIndex] == pData->aValues[condNum];
        case SITDEV_OP_NOT_EQUAL:
            return s->aArguments[condIndex] != pData->aValues[condNum];
        case SITDEV_OP_GREATER:
            return (s16)pData->aValues[condNum] > (s16)s->aArguments[condIndex];
        case SITDEV_OP_LESS:
            return (s16)pData->aValues[condNum] < (s16)s->aArguments[condIndex];
        case SITDEV_OP_ANY_BIT:
            return (s->aArguments[condIndex] & pData->aValues[condNum]) != 0;
        }
    } else {
        switch (s->aOperators[condIndex]) {
        case SITDEV_OP_ALWAYS:
            return 1;
        case SITDEV_OP_EQUAL:
            return s->aArguments[condIndex] == pData->aValues[condNum];
        case SITDEV_OP_NOT_EQUAL:
            return s->aArguments[condIndex] != pData->aValues[condNum];
        case SITDEV_OP_GREATER:
            return pData->aValues[condNum] > s->aArguments[condIndex];
        case SITDEV_OP_LESS:
            return pData->aValues[condNum] < s->aArguments[condIndex];
        case SITDEV_OP_ANY_BIT:
            return (s->aArguments[condIndex] & pData->aValues[condNum]) != 0;
        }
    }
    return 0;
}

// Sets the club's state value as a golfer's club is chosen (Character_SelectGameClub).
void SitDev_SetupClubCondition(int club_id) {
    _SetStateVecAndCondition(gpSitDevData->aValues, SITDEV_VALUE_CLUB, club_id,
                             gpSitDevData->aUnreadSetBits);
}

// ---- the values the scripts test -----------------------------------------------------------

static void modifyFinalLie(s32* lie, int ballSurfaceID, f32* ballLocation, Player* plr);
static void modifyInitialLie(s32* lie, int ballSurfaceID);
static int  SitDev_GetWeatherChangeCondition(void);
static u8   SitDev_WeatherEffectEnded(void);
static u8   SitDev_WeatherEffectWasOn(void);
static u8   SitDev_WeatherEffectBegan(void);
static s32  GM_GetPotentialEventLead(int PlayerID);
static s32  GM_GetCurrentRound(void);

// Whether a surface type is a row of gSurfaceTypes.
static inline int SurfaceType_IsValid(int nSurface) {
    int bValid = 0;
    if (nSurface >= 0 && nSurface < NUM_SURFACE_TYPES) {
        bValid = 1;
    }
    return bValid;
}

// Fills in the state values for the player at a situation event (the first one SitDev_QueueEvent queues in
// a frame), and clears which kinds of action have played this frame. Each group of events sets its own
// values and falls through to the ones every later group needs: the round and the golfer, then the
// player's standing and how the shot is set up, then the shot itself. The other values keep what an
// earlier event gave them.
void SitDev_SetupStateVector(int playerID, u8 situation) {
    Player* plr = &gPlayers[playerID];
    PhysicsBall_t* ball = &plr->ball;
    PhysicsBall_t* estBall = &plr->estimatedBall;
    int ballSurfaceID = ball->surfaceID;
    int estBallSurfaceID = estBall->surfaceID;
    u16* pStateValues = gpSitDevData->aValues;
    u32* pConditions = gpSitDevData->aUnreadSetBits;
    u16 currentRound = GM_GetCurrentRound();
    s32 value;
    u16 gameMode;
    u16 holeIndex;
    int nBreakAngle;
    f32 f;
    int i;

    for (i = 0; i < SITDEV_NUM_VALUE_WORDS; i++) {
        gpSitDevData->aUnreadSetBits[i] = 0;
    }
    for (i = 0; i < SITDEV_NUM_KINDS; i++) {
        gpSitDevData->aKindsPlayed[i] = 0;
    }
    if (situation == SITDEV_EVENT_PRE_SWING) {
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_CLUB, plr->club, pConditions);
    }
    switch (situation) {
    case SITDEV_EVENT_ANY:
    case SITDEV_EVENT_BEGIN_HOLE:
    case SITDEV_EVENT_END_HOLE:
    case SITDEV_EVENT_END_GAME:
    case SITDEV_EVENT_LEADERBOARD:
    case SITDEV_EVENT_UNLOCKED_CHARACTER:
    case SITDEV_EVENT_UNLOCKED_COURSE:
    case SITDEV_EVENT_BREAKLINE_PASSED_CUP:
    case SITDEV_EVENT_FLY_BY:
        gameMode = GM_GetModeType();
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_GAME_MODE, (int)gameMode, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_GAME_MODE_BIT,
                                 (int)SitDev_TranslateGameMode(gameMode), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_FIRST_HOLE, GM_OnFirstSelectedHole(),
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_HOLE, Game_GetCurHoleNum() + 1, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_COURSE, Game_GetCourse(), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_TOUR_EVENT,
                                 GameModeDriverPGATour_GetCurrentEventID() + 1, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ROUND, currentRound + 1, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PAR, GM_GetCurrentHolePar(), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PLAYOFF, GM_IsPlayoff(), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_NUM_HOLES, GM_GetNumHolesInRound(), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_LAST_HOLE_TIED, GameAnalysis_LastHoleWasTied(),
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PIN_SET, Game_CurrentPinSet(), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ALWAYS_0, 0, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_FAIRWAY_SPEED, gSession.options.nFairwaySpeed,
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_GREEN_SPEED, gSession.options.nGreenSpeed,
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ROUGH_LENGTH, gSession.options.nRough,
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_TEE_SET, gSession.nTeeSet[playerID], pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_WIND_OPTION, gSession.options.nWind, pConditions);
    case SITDEV_EVENT_BEGIN_TURN:
        value = currentRound != 0 ? plr->roundscore[currentRound - 1] : 0;
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_LAST_ROUND_SCORE, value, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_BIRDIE_STREAK,
                                 GameAnalysis_CurrentBirdieStreak(playerID, 0), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_EAGLE_STREAK,
                                 GameAnalysis_CurrentEagleStreak(playerID, 0), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_LONGEST_FAIRWAY_RUN,
                                 GameAnalysis_CountStreakFairways(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_LONGEST_GREEN_RUN,
                                 GameAnalysis_CountStreakGIRs(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_BIRDIES,
                                 GameAnalysis_NumBirdiesSoFarThisRound(playerID, 0, 0), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_EAGLES,
                                 GameAnalysis_NumEaglesSoFarThisRound(playerID, 0, 0), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_FAIRWAYS_HIT,
                                 GameAnalysis_CountTotalFairways(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_GREENS_HIT,
                                 GameAnalysis_CountTotalGIRs(playerID, 0), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ANIM_SLOT, plr->pCharacterAnim->nSlot,
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_HUMAN_PLAYER,
                                 PLR_IsHumanController(plr->Controller), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_CREATED_GOLFER,
                                 gSession.nGolfer[playerID] >= FIRST_CREATED_GOLFER, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_GOLFER, gSession.nGolfer[playerID], pConditions);
        if (gSession.nNumPlayers == 2) {
            if (playerID == 0) {
                _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_OPPONENT_GOLFER, gSession.nGolfer[1],
                                     pConditions);
            } else if (playerID == 1) {
                _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_OPPONENT_GOLFER, gSession.nGolfer[0],
                                     pConditions);
            }
        }
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ATTR_POWER,
                                 (s16)PLR_GetStat(plr, ATTR_POWER, ATTR_TOTAL), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ATTR_POWER_BOOST,
                                 (s16)PLR_GetStat(plr, ATTR_POWER_BOOST, ATTR_TOTAL), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ATTR_BALL_STRIKING,
                                 (s16)PLR_GetStat(plr, ATTR_BALL_STRIKING, ATTR_TOTAL), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ATTR_DRIVING_ACCURACY,
                                 (s16)PLR_GetStat(plr, ATTR_DRIVING_ACCURACY, ATTR_TOTAL),
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ATTR_APPROACH,
                                 (s16)PLR_GetStat(plr, ATTR_APPROACH, ATTR_TOTAL), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ATTR_PUTTING,
                                 (s16)PLR_GetStat(plr, ATTR_PUTTING, ATTR_TOTAL), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ATTR_RECOVERY,
                                 (s16)PLR_GetStat(plr, ATTR_RECOVERY, ATTR_TOTAL), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ATTR_SPIN,
                                 (s16)PLR_GetStat(plr, ATTR_SPIN, ATTR_TOTAL), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ATTR_LUCK,
                                 (s16)PLR_GetStat(plr, ATTR_LUCK, ATTR_TOTAL), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_CLUB_LOST,
                                 GameModeBattle_GetClubLostOnLastHole(playerID), pConditions);
    case SITDEV_EVENT_SHOT_SETUP:
    case SITDEV_EVENT_PRACTICE_SWING:
    case SITDEV_EVENT_SWING_DONE:
    case SITDEV_EVENT_BALL_STOP:
    case SITDEV_EVENT_IN_HOLE:
    case SITDEV_EVENT_IDLE_10_SECONDS:
    case SITDEV_EVENT_IDLE_60_SECONDS:
    case SITDEV_EVENT_BALL_PREDICTION_DONE:
    case SITDEV_EVENT_PRE_SWING:
    case SITDEV_EVENT_FIRST_BOUNCE:
    case SITDEV_EVENT_NEW_ANIMATION:
    case SITDEV_EVENT_SHOT_OVER:
    case SITDEV_EVENT_CUP_BEVEL:
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_CUP_BEVEL, SitDev_GetCupBevelFlag(), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_BUNKER_THIS_HOLE,
                                 plr->hitSandThisHole && !plr->mulligan, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_WATER_THIS_HOLE,
                                 plr->hitWaterThisHole && !plr->mulligan, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PUTT_FOR_WIN, GM_IsPuttForWin(playerID),
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_LEAD, GM_GetCurrentEventLead(playerID),
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PREDICTED_TROPHY_BALL,
                                 GameAnalysis_IsPredictedBallTrophy(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PREDICTED_RECORD,
                                 GameAnalysis_IsPredictedBallRecord(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_ROUND_PAR_SCORE,
                                 GM_GetGolferRelativeCurrentScore(playerID, 0), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_EVENT_PAR_SCORE,
                                 GM_GetGolferRelativeCumulativeScore(playerID, 0), pConditions);
        // radians to degrees
        nBreakAngle = 180.0f * GameAnalysis_GetPuttBreakAngle(playerID) / PI;
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_BREAK_ANGLE_1, nBreakAngle, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_BREAK_ANGLE_2, nBreakAngle, pConditions);
        // yards to inches
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_TARGET_HEIGHT,
                                 (s32)(36.0f * (plr->targetPos[1] - ball->initialShotPosition[1])),
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_WIND_DIRECTION,
                                 GameAnalysis_vGetPlayerWindDirection(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_SIDEHILL_ANGLE,
                                 GameAnalysis_GetSidehillLie(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_HOLED_4_FOOT_PUTT,
                                 (f32)plr->longestputt >= 10.0f / 3.0f, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_WATER_THIS_ROUND,
                                 plr->roundEventFlag & ROUNDEVENT_HIT_WATER, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_DROVE_GREEN,
                                 plr->roundEventFlag & ROUNDEVENT_DROVE_GREEN, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_TROPHY_BALLS_IN_REACH,
                                 GameAnalysis_IsShotForTrophyBall(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PGA_RANK, SitDev_GetPGARank(playerID),
                                 pConditions);
    case SITDEV_EVENT_HIT_BALL:
    case SITDEV_EVENT_BALL_MOVING:
    case 15:    // nothing queues it
    case SITDEV_EVENT_HIT_OBJECT:
    case SITDEV_EVENT_HIT_PIN:
    case SITDEV_EVENT_HIT_TREE:
    case SITDEV_EVENT_ESTIMATED_BALL_FIRST_BOUNCE:
    case SITDEV_EVENT_BALL_HIT_DELAYED:
        holeIndex = GM_GetCurrentHoleIndex();
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_RECORDS_IN_REACH,
                                 GameAnalysis_IsShotForRecord(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_POTENTIAL_HOLE_RESULT,
                                 GM_GetPotentialHoleResult(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_POTENTIAL_LEAD,
                                 GM_GetPotentialEventLead(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_POTENTIAL_HOLE_PAR_SCORE,
                                 GameAnalysis_IsPuttFor(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_SHOT_TYPE, plr->type, pConditions);
        if (situation == SITDEV_EVENT_SHOT_OVER) {
            // the shot is already counted
            gpSitDevData->aValues[SITDEV_VALUE_POTENTIAL_HOLE_PAR_SCORE]--;
        }
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_POTENTIAL_ROUND_PAR_SCORE,
                                 GameAnalysis_GetPotentailRoundParScore(playerID), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_STROKES, plr->strokes[holeIndex], pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PUTTS, plr->putts[holeIndex], pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_WEATHER_CHANGE,
                                 SitDev_GetWeatherChangeCondition(), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_WEATHER_OPTION, gSession.options.nWeather,
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_WIND_SPEED,
                                 (s32)Wind_GetPhysicsWindVelocity(NULL), pConditions);

        // fake match: the cast reads it again
        value = SurfaceType_IsValid(ball->initialSurfaceID) ?
                    gSurfaceTypes[*(s32*)&ball->initialSurfaceID].lieID : -1;
        modifyInitialLie(&value, ball->initialSurfaceID);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_START_CLASS, value, pConditions);
        value = 36.0f * plr->distanceToPin;
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_START_PIN_DISTANCE_1, value, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_START_PIN_DISTANCE_2, value, pConditions);
        // fake match: the cast reads it again
        value = SurfaceType_IsValid(plr->targetedSurfaceID) ?
                    gSurfaceTypes[*(s32*)&plr->targetedSurfaceID].lieID : -1;
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_TARGET_CLASS, value, pConditions);
        value = 36.0f * GameAnalysis_GetCurrentBallFlightDistance(playerID);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_BALL_DISTANCE_1, value, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_BALL_DISTANCE_2, value, pConditions);
        value = 36.0f * GameAnalysis_GetCurrentDistanceToPin(playerID);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PIN_DISTANCE_1, value, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PIN_DISTANCE_2, value, pConditions);
        value = SurfaceType_IsValid(ballSurfaceID) ? gSurfaceTypes[ball->surfaceID].lieID : -1;
        modifyFinalLie(&value, ball->surfaceID, ball->location, plr);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_BALL_CLASS, value, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PREDICTION_MISSED,
                                 gbSitDevPredictionResponded && gSitDevPredictedHitClass != value,
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_CLOSEST_TO_PIN,
                                 (s32)(36.0f * ball->closestToCupThisShot), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PREDICTED_PIN_DISTANCE,
                                 (s32)(36.0f * GameAnalysis_GetEstimatedDistanceToPin(playerID)),
                                 pConditions);
        value = GameAnalysis_GetEstimatedLie(playerID);
        modifyFinalLie(&value, estBallSurfaceID, estBall->location, plr);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PREDICTED_CLASS, value, pConditions);
        value = SurfaceType_IsValid(ball->initialSurfaceID) ?
                    (u32)(100.0f * (ball->lieModifier +
                                    // fake match: the cast reads it again
                                    gSurfaceTypes[*(s32*)&ball->initialSurfaceID].impactV)) :
                    100;
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_LIE_PERCENT_1, value, pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_LIE_PERCENT_2, value, pConditions);
        value = ball->pLastCollisionSurface == NULL ? SURFCLASS_NONE_e : ball->pLastCollisionSurface->lieID;
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_HIT_CLASS, value, pConditions);
        value = estBall->pLastCollisionSurface == NULL ? SURFCLASS_NONE_e
            : estBall->pLastCollisionSurface->lieID;
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_PREDICTED_HIT_CLASS, value, pConditions);
        if (situation == SITDEV_EVENT_ESTIMATED_BALL_FIRST_BOUNCE) {
            gSitDevPredictedHitClass = value;
        }
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_COMMENTARY_ZONES,
                                 SitDev_GetCommentaryZones(estBall->location), pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_POWER_BOOST, SW_fGetBoostMagnitude(playerID),
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_SPIN_BOOST, SW_fGetSpinMagnitude(playerID),
                                 pConditions);
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_HOOK_SLICE,
                                 (s32)(100.0f * SW_vGetHookSlice(playerID)), pConditions);
        f = 100.0f * fabsf(SW_vGetMishitAngle(playerID));
        _SetStateVecAndCondition(pStateValues, SITDEV_VALUE_MISHIT_ANGLE, (s32)(f / PI), pConditions);
        break;
    }
}

// Corrects the surface class of where a ball lies for the scripts. Out of bounds, or on ground that a
// ball may not stay on and that costs a penalty, it is SURFCLASS_NOT_PLAYABLE_e, unless that is water;
// SURFCLASS_WATER_e once the player's ball has touched water this shot; SURFCLASS_ROUGH_OWN_LIE_e on
// SURFACE_ROUGH_OWN_LIE, whatever came before; and SURFCLASS_CUP_e for SURFCLASS_CUP_GREEN_e.
static void modifyFinalLie(s32* lie, int ballSurfaceID, f32* ballLocation, Player* plr) {
    u8 bLieIsWater;
    u8 bLieIsPenalized;
    bLieIsWater = ballSurfaceID >= 0 && ballSurfaceID < NUM_SURFACE_TYPES &&
                  (gSurfaceTypes[ballSurfaceID].lieID == SURFCLASS_WATER_e ||
                   gSurfaceTypes[ballSurfaceID].lieID == SURFCLASS_WATER_OOB_e);
    bLieIsPenalized = ballSurfaceID >= 0 && ballSurfaceID < NUM_SURFACE_TYPES &&
                      !(gSurfaceTypes[ballSurfaceID].flags & MATERIAL_BALL_CAN_LIE) &&
                      (gSurfaceTypes[ballSurfaceID].flags & MATERIAL_PENALTY);
    if ((!Ter_PointInOOBNetwork(ballLocation) && !bLieIsWater) || (bLieIsPenalized && !bLieIsWater)) {
        *lie = SURFCLASS_NOT_PLAYABLE_e;
    }
    if (plr->hitWaterThisShot) {
        *lie = SURFCLASS_WATER_e;
    }
    if (ballSurfaceID == SURFACE_ROUGH_OWN_LIE) {
        *lie = SURFCLASS_ROUGH_OWN_LIE_e;
    }
    if (*lie == SURFCLASS_CUP_GREEN_e) {
        *lie = SURFCLASS_CUP_e;
    }
}

// Corrects the surface class of where a shot started for the scripts.
static void modifyInitialLie(s32* lie, int ballSurfaceID) {
    if (ballSurfaceID == SURFACE_ROUGH_OWN_LIE) {
        *lie = SURFCLASS_ROUGH_OWN_LIE_e;
    }
}

// How the rain changed from the last hole (SitDevWeatherChange).
static int SitDev_GetWeatherChangeCondition(void) {
    int nResult;
    u8 bRaining;
    if (SitDev_WeatherEffectBegan()) {
        nResult = SITDEV_WEATHER_RAIN_BEGAN;
    } else if (SitDev_WeatherEffectEnded()) {
        nResult = SITDEV_WEATHER_RAIN_ENDED;
    } else {
        bRaining = Weather_IsRaining();
        nResult = SITDEV_WEATHER_DRY;
        if (bRaining) {
            nResult = SITDEV_WEATHER_RAIN_GOES_ON;
        }
    }
    return nResult;
}

// Whether the rain has ended: the last hole had it, this one does not, and weather has been picked since the
// round began.
static u8 SitDev_WeatherEffectEnded(void) {
    int bResult = 0;
    if (!Weather_IsRaining() && !gpWeatherMgr->bNewRound && SitDev_WeatherEffectWasOn()) {
        bResult = 1;
    }
    return bResult;
}

// Whether it rained on the last hole.
static u8 SitDev_WeatherEffectWasOn(void) {
    return gpWeatherMgr->uLastHoleFlags & WEATHER_RAIN;
}

// Whether the rain has begun: it rains, and the last hole was dry or no weather has been picked since the
// round began (the rain is forced).
static u8 SitDev_WeatherEffectBegan(void) {
    int bResult = 0;
    if (Weather_IsRaining() && (!SitDev_WeatherEffectWasOn() || gpWeatherMgr->bNewRound)) {
        bResult = 1;
    }
    return bResult;
}

// What the player's lead becomes if this ball drops (GameState.pfnGetPotentialLead).
static s32 GM_GetPotentialEventLead(int PlayerID) {
    return gpGame->pfnGetPotentialLead(PlayerID);
}

// How the hole ends for the player if this ball drops, a GM_HoleResult_t.
s32 GM_GetPotentialHoleResult(int PlayerID) {
    return gpGame->pfnGetPotentialHoleResult(PlayerID);
}

// The player's lead so far (GameState.pfnGetCurrentLead).
s32 GM_GetCurrentEventLead(int PlayerID) {
    return gpGame->pfnGetCurrentLead(PlayerID);
}

// Whether holing this ball wins.
u8 GM_IsPuttForWin(int PlayerID) {
    return gpGame->pfnIsPuttForWin(PlayerID);
}

u8 GM_IsPlayoff(void) {
    return gpGame->bInPlayoff;
}

// The tour event's current round, from 0; 0 outside a tour event.
static s32 GM_GetCurrentRound(void) {
    return gpGame->nCurrentRound;
}
