// SitDevStateVector.c: the state vector, the values the scripts test (the round, the golfer, the
// shot, the ball, the hole), filled in at each frame's first situation event, and the test of a
// situation's conditions against it. Its tail: the weather-change value and the game mode's answers
// the vector asks for.

#include "game_types.h"
#include "engine.h"
#include "golfer.h"
#include "sitdev.h"
#include "game.h"
#include "game/modes/pgatoursim.h"
#include "game/modes/pgatour.h"

u32 gSitDevPredictedHitClass;   // at the look-ahead ball's first bounce: the class of what that
                                // ball hit

static u8 SitDev_CompareConditions(Situation* pEntry, int nTest, SitDevData* pData, int nValue);

// Whether every condition of a situation holds for the player: for each state value n whose bit is
// set in aTestBits, in order, the situation's next test compares value n (SitDev_CompareConditions).
// Value 86 is special: its argument picks one of the 16-byte names at pNames, which must be the
// golfer's last animation clip (Character.szLastClip).
u8 SitDev_ConditionsMatch(Situation* pEntry, SitDevData* pData, int nPlayer) {
    int nWord;
    int nBit;
    int nTest = 0;
    int nValue = 0;
    u8 bTrue;
    for (nWord = 0; nWord < 3; nWord++) {
        for (nBit = 0; nBit < 32; nBit++, nValue++) {
            if (pEntry->aTestBits[nWord] & (1 << nBit)) {
                if (nValue == 86) {
                    bTrue = strcmp(gPlayers[nPlayer].pCharacterAnim->szLastClip,
                                   (char*)gpSitDevScripts->pNames + pEntry->aArguments[nTest++] * 16) == 0;
                } else {
                    bTrue = SitDev_CompareConditions(pEntry, nTest++, pData, nValue);
                }
                if (!bTrue) return 0;
            }
        }
    }
    return 1;
}

// Test nTest of the situation against state value nValue, by the test's operator (aOperators): 0 always
// true, 1 equal to the argument, 2 not equal, 3 the value greater, 4 the value less, 5 any bit in
// common. Values gSitDevValueIsSigned marks are compared as signed 16-bit. An unknown operator fails.
static u8 SitDev_CompareConditions(Situation* pEntry, int nTest, SitDevData* pData, int nValue) {
    if (gSitDevValueIsSigned[nValue]) {
        switch (pEntry->aOperators[nTest]) {
        case 0:
            return 1;
        case 1:
            return pEntry->aArguments[nTest] == pData->aValues[nValue];
        case 2:
            return pEntry->aArguments[nTest] != pData->aValues[nValue];
        case 3:
            return (s16)pData->aValues[nValue] > (s16)pEntry->aArguments[nTest];
        case 4:
            return (s16)pData->aValues[nValue] < (s16)pEntry->aArguments[nTest];
        case 5:
            return (pEntry->aArguments[nTest] & pData->aValues[nValue]) != 0;
        }
    } else {
        switch (pEntry->aOperators[nTest]) {
        case 0:
            return 1;
        case 1:
            return pEntry->aArguments[nTest] == pData->aValues[nValue];
        case 2:
            return pEntry->aArguments[nTest] != pData->aValues[nValue];
        case 3:
            return pData->aValues[nValue] > pEntry->aArguments[nTest];
        case 4:
            return pData->aValues[nValue] < pEntry->aArguments[nTest];
        case 5:
            return (pEntry->aArguments[nTest] & pData->aValues[nValue]) != 0;
        }
    }
    return 0;
}

// Sets state value 5, the club, as a golfer's club is chosen (Character_SelectGameClub).
void SitDev_SetupClubCondition(int nValue) {
    _SetStateVecAndCondition(gpSitDevData->aValues, 5, (u16)nValue, gpSitDevData->aSetBits);
}

// ---- the values the scripts test -----------------------------------------------------------

static void modifyFinalLie(s32* pClass, int nSurface, Ball* pBall, Player* pPlayer);
static void modifyInitialLie(s32* pClass, int nSurface);
static int  SitDev_GetWeatherChangeCondition(void);
static u8   SitDev_WeatherEffectEnded(void);
static u8   SitDev_WeatherEffectWasOn(void);
static u8   SitDev_WeatherEffectBegan(void);
static s32  GM_GetPotentialEventLead(int nPlayer);
static s32  GM_GetCurrentRound(void);

// Whether n is a row of gSurfaceTypes.
static inline int SurfaceType_IsValid(int n) {
    int bValid = 0;
    if (n >= 0 && n < NUM_SURFACE_TYPES) {
        bValid = 1;
    }
    return bValid;
}

// Fills in the state values the scripts test, for the player at situation event nKind (the first
// event SitDev_QueueEvent queues in a frame). Every value's set bit and the per-kind played bytes
// (aKindsPlayed) are cleared first. Each group of events sets its own values and falls through to the
// ones every later group needs: the round and the golfer, then the shot so far, then the ball and
// the hole.
void SitDev_SetupStateVector(int nPlayer, u8 nKind) {
    Player* pPlayer = &gPlayers[nPlayer];
    Ball* pBall = &pPlayer->ball;
    Ball* pBefore = &pPlayer->estimatedBall;
    int nSurface = pBall->nSurface;
    int nBeforeSurface = pBefore->nSurface;
    u16* pValues = gpSitDevData->aValues;
    u32* pSetBits = gpSitDevData->aSetBits;
    u16 nRound = GM_GetCurrentRound();
    s32 nValue;
    u16 nMode;
    u16 nHole;
    int nDeg;
    f32 fAngle;
    int i;

    for (i = 0; i < 3; i++) {
        gpSitDevData->aSetBits[i] = 0;
    }
    for (i = 0; i < SITDEV_NUM_KINDS; i++) {
        gpSitDevData->aKindsPlayed[i] = 0;
    }
    if (nKind == SITDEV_EVENT_PRE_SWING) {
        _SetStateVecAndCondition(pValues, 5, pPlayer->club, pSetBits);
    }
    switch (nKind) {
    case SITDEV_EVENT_ANY:
    case SITDEV_EVENT_BEGIN_HOLE:
    case SITDEV_EVENT_END_HOLE:
    case SITDEV_EVENT_END_GAME:
    case SITDEV_EVENT_LEADERBOARD:
    case SITDEV_EVENT_UNLOCKED_CHARACTER:
    case SITDEV_EVENT_UNLOCKED_COURSE:
    case SITDEV_EVENT_BREAKLINE_PASSED_CUP:
    case SITDEV_EVENT_FLY_BY:
        nMode = GM_GetModeType();
        _SetStateVecAndCondition(pValues, 1, (int)nMode, pSetBits);
        _SetStateVecAndCondition(pValues, SITDEV_VALUE_GAME_MODE_BIT, (int)SitDev_TranslateGameMode(nMode),
                                 pSetBits);
        _SetStateVecAndCondition(pValues, 60, GM_OnFirstSelectedHole(), pSetBits);
        _SetStateVecAndCondition(pValues, SITDEV_VALUE_HOLE, Game_GetCurHoleNum() + 1, pSetBits);
        _SetStateVecAndCondition(pValues, 30, Game_GetCourse(), pSetBits);
        _SetStateVecAndCondition(pValues, 83, GameModeDriverPGATour_GetCurrentEventID() + 1, pSetBits);
        _SetStateVecAndCondition(pValues, 62, nRound + 1, pSetBits);
        _SetStateVecAndCondition(pValues, 7, GM_GetCurrentHolePar(), pSetBits);
        _SetStateVecAndCondition(pValues, 29, GM_IsPlayoff(), pSetBits);
        _SetStateVecAndCondition(pValues, 28, GM_GetNumHolesInRound(), pSetBits);
        _SetStateVecAndCondition(pValues, 31, GameAnalysis_LastHoleWasTied(), pSetBits);
        _SetStateVecAndCondition(pValues, 65, Game_CurrentPinSet(), pSetBits);
        _SetStateVecAndCondition(pValues, 85, 0, pSetBits);
        _SetStateVecAndCondition(pValues, 88, gSession.options.nFairwaySpeed, pSetBits);
        _SetStateVecAndCondition(pValues, 89, gSession.options.nGreenSpeed, pSetBits);
        _SetStateVecAndCondition(pValues, 90, gSession.options.nRough, pSetBits);
        _SetStateVecAndCondition(pValues, 91, gSession.nTeeSet[nPlayer], pSetBits);
        _SetStateVecAndCondition(pValues, 92, gSession.options.nWind, pSetBits);
    case SITDEV_EVENT_BEGIN_TURN:
        nValue = nRound != 0 ? pPlayer->roundscore[nRound - 1] : 0;
        _SetStateVecAndCondition(pValues, 14, nValue, pSetBits);
        _SetStateVecAndCondition(pValues, 33, GameAnalysis_CurrentBirdieStreak(nPlayer, 0), pSetBits);
        _SetStateVecAndCondition(pValues, 34, GameAnalysis_CurrentEagleStreak(nPlayer, 0), pSetBits);
        _SetStateVecAndCondition(pValues, 35, GameAnalysis_CountStreakFairways(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 36, GameAnalysis_CountStreakGIRs(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 39, GameAnalysis_NumBirdiesSoFarThisRound(nPlayer, 0, 0), pSetBits);
        _SetStateVecAndCondition(pValues, 40, GameAnalysis_NumEaglesSoFarThisRound(nPlayer, 0, 0), pSetBits);
        _SetStateVecAndCondition(pValues, 41, GameAnalysis_CountTotalFairways(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 42, GameAnalysis_CountTotalGIRs(nPlayer, 0), pSetBits);
        _SetStateVecAndCondition(pValues, 6, pPlayer->pCharacterAnim->nSlot, pSetBits);
        _SetStateVecAndCondition(pValues, 13, PLR_IsHumanController(pPlayer->Controller), pSetBits);
        _SetStateVecAndCondition(pValues, 84, gSession.nGolfer[nPlayer] >= FIRST_CREATED_GOLFER, pSetBits);
        _SetStateVecAndCondition(pValues, 61, gSession.nGolfer[nPlayer], pSetBits);
        if (gSession.nNumPlayers == 2) {
            // the other golfer
            if (nPlayer == 0) {
                _SetStateVecAndCondition(pValues, 45, gSession.nGolfer[1], pSetBits);
            } else if (nPlayer == 1) {
                _SetStateVecAndCondition(pValues, 45, gSession.nGolfer[0], pSetBits);
            }
        }
        // the attributes as signed bytes
        _SetStateVecAndCondition(pValues, 68, (s16)PLR_GetStat(pPlayer, ATTR_POWER, ATTR_TOTAL), pSetBits);
        _SetStateVecAndCondition(pValues, 69, (s16)PLR_GetStat(pPlayer, ATTR_POWER_BOOST, ATTR_TOTAL),
                                 pSetBits);
        _SetStateVecAndCondition(pValues, 70, (s16)PLR_GetStat(pPlayer, ATTR_BALL_STRIKING, ATTR_TOTAL),
                                 pSetBits);
        _SetStateVecAndCondition(pValues, 71, (s16)PLR_GetStat(pPlayer, ATTR_DRIVING_ACCURACY, ATTR_TOTAL),
                                 pSetBits);
        _SetStateVecAndCondition(pValues, 72, (s16)PLR_GetStat(pPlayer, ATTR_APPROACH, ATTR_TOTAL), pSetBits);
        _SetStateVecAndCondition(pValues, 73, (s16)PLR_GetStat(pPlayer, ATTR_PUTTING, ATTR_TOTAL), pSetBits);
        _SetStateVecAndCondition(pValues, 74, (s16)PLR_GetStat(pPlayer, ATTR_RECOVERY, ATTR_TOTAL), pSetBits);
        _SetStateVecAndCondition(pValues, 77, (s16)PLR_GetStat(pPlayer, ATTR_SPIN, ATTR_TOTAL), pSetBits);
        _SetStateVecAndCondition(pValues, 78, (s16)PLR_GetStat(pPlayer, ATTR_LUCK, ATTR_TOTAL), pSetBits);
        _SetStateVecAndCondition(pValues, 93, GameModeBattle_GetClubLostOnLastHole(nPlayer), pSetBits);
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
        _SetStateVecAndCondition(pValues, SITDEV_VALUE_CUP_BEVEL, SitDev_GetCupBevelFlag(), pSetBits);
        _SetStateVecAndCondition(pValues, 43, pPlayer->hitSandThisHole && !pPlayer->mulligan, pSetBits);
        _SetStateVecAndCondition(pValues, 44, pPlayer->hitWaterThisHole && !pPlayer->mulligan, pSetBits);
        _SetStateVecAndCondition(pValues, 49, GM_IsPuttForWin(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 38, GM_GetCurrentEventLead(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 51, GameAnalysis_IsPredictedBallTrophy(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 52, GameAnalysis_IsPredictedBallRecord(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 37, GM_GetGolferRelativeCurrentScore(nPlayer, 0), pSetBits);
        _SetStateVecAndCondition(pValues, 55, GM_GetGolferRelativeCumulativeScore(nPlayer, 0), pSetBits);
        // radians to degrees
        nDeg = 180.0f * GameAnalysis_GetPuttBreakAngle(nPlayer) / PI;
        _SetStateVecAndCondition(pValues, 17, nDeg, pSetBits);
        _SetStateVecAndCondition(pValues, 57, nDeg, pSetBits);
        // yards to inches
        _SetStateVecAndCondition(pValues, 16, (s32)(36.0f * (pPlayer->targetPos[1] - pBall->vStart[1])),
                                 pSetBits);
        _SetStateVecAndCondition(pValues, 66, GameAnalysis_vGetPlayerWindDirection(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 67, GameAnalysis_GetSidehillLie(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 80, (f32)pPlayer->longestputt >= 10.0f / 3.0f, pSetBits);
        _SetStateVecAndCondition(pValues, 81, pPlayer->roundEventFlag & 2, pSetBits);
        _SetStateVecAndCondition(pValues, 82, pPlayer->roundEventFlag & 1, pSetBits);
        _SetStateVecAndCondition(pValues, 47, GameAnalysis_IsShotForTrophyBall(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, SITDEV_VALUE_PGA_RANK, SitDev_GetPGARank(nPlayer), pSetBits);
    case SITDEV_EVENT_HIT_BALL:
    case SITDEV_EVENT_BALL_MOVING:
    case 15:
    case SITDEV_EVENT_HIT_OBJECT:
    case SITDEV_EVENT_HIT_PIN:
    case SITDEV_EVENT_HIT_TREE:
    case SITDEV_EVENT_ESTIMATED_BALL_FIRST_BOUNCE:
    case SITDEV_EVENT_BALL_HIT_DELAYED:
        nHole = GM_GetCurrentHoleIndex();
        _SetStateVecAndCondition(pValues, 46, GameAnalysis_IsShotForRecord(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 48, GM_GetPotentialHoleResult(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 50, GM_GetPotentialEventLead(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 53, GameAnalysis_IsPuttFor(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 10, pPlayer->type, pSetBits);
        if (nKind == SITDEV_EVENT_SHOT_OVER) {
            gpSitDevData->aValues[53]--;
        }
        _SetStateVecAndCondition(pValues, 56, GameAnalysis_GetPotentailRoundParScore(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 8, pPlayer->strokes[nHole], pSetBits);
        _SetStateVecAndCondition(pValues, 9, pPlayer->putts[nHole], pSetBits);
        _SetStateVecAndCondition(pValues, 32, SitDev_GetWeatherChangeCondition(), pSetBits);
        _SetStateVecAndCondition(pValues, 11, gSession.options.nWeather, pSetBits);
        _SetStateVecAndCondition(pValues, 12, (s32)Wind_GetPhysicsWindVelocity(NULL), pSetBits);

        // the class of where the shot started
        nValue = SurfaceType_IsValid(pBall->nStartSurface) ?
                 gSurfaceTypes[*(s32*)&pBall->nStartSurface].lieID : -1;  // fake match: reload
        modifyInitialLie(&nValue, pBall->nStartSurface);
        _SetStateVecAndCondition(pValues, 2, nValue, pSetBits);
        nValue = 36.0f * pPlayer->distanceToPin;
        _SetStateVecAndCondition(pValues, 3, nValue, pSetBits);
        _SetStateVecAndCondition(pValues, 4, nValue, pSetBits);
        // the class of the ground aimed at
        nValue = SurfaceType_IsValid(pPlayer->targetedSurfaceID) ?
                 gSurfaceTypes[*(s32*)&pPlayer->targetedSurfaceID].lieID : -1;  // fake match: reload
        _SetStateVecAndCondition(pValues, 15, nValue, pSetBits);
        nValue = 36.0f * GameAnalysis_GetCurrentBallFlightDistance(nPlayer);
        _SetStateVecAndCondition(pValues, SITDEV_VALUE_BALL_DISTANCE_1, nValue, pSetBits);
        _SetStateVecAndCondition(pValues, SITDEV_VALUE_BALL_DISTANCE_2, nValue, pSetBits);
        nValue = 36.0f * GameAnalysis_GetCurrentDistanceToPin(nPlayer);
        _SetStateVecAndCondition(pValues, 20, nValue, pSetBits);
        _SetStateVecAndCondition(pValues, 21, nValue, pSetBits);
        // the class of where the ball lies
        nValue = SurfaceType_IsValid(nSurface) ? gSurfaceTypes[pBall->nSurface].lieID : -1;
        modifyFinalLie(&nValue, pBall->nSurface, pBall, pPlayer);
        _SetStateVecAndCondition(pValues, 22, nValue, pSetBits);
        _SetStateVecAndCondition(pValues, 87,
                                 gbSitDevPredictionResponded && gSitDevPredictedHitClass != nValue, pSetBits);
        _SetStateVecAndCondition(pValues, 25, (s32)(36.0f * pBall->fClosest), pSetBits);
        _SetStateVecAndCondition(pValues, 26, (s32)(36.0f * GameAnalysis_GetEstimatedDistanceToPin(nPlayer)),
                                 pSetBits);
        nValue = GameAnalysis_GetEstimatedLie(nPlayer);
        modifyFinalLie(&nValue, nBeforeSurface, pBefore, pPlayer);
        _SetStateVecAndCondition(pValues, 27, nValue, pSetBits);
        // the lie, in percent
        nValue = SurfaceType_IsValid(pBall->nStartSurface) ?
                 (u32)(100.0f
                       * (pBall->fLieModifier + gSurfaceTypes[*(s32*)&pBall->nStartSurface].impactV)) :
                 100;  // fake match: reload
        _SetStateVecAndCondition(pValues, 58, nValue, pSetBits);
        _SetStateVecAndCondition(pValues, 59, nValue, pSetBits);
        nValue = pBall->pHitSurface == NULL ? SURFCLASS_NONE_e : pBall->pHitSurface->lieID;
        _SetStateVecAndCondition(pValues, 63, nValue, pSetBits);
        nValue = pBefore->pHitSurface == NULL ? SURFCLASS_NONE_e : pBefore->pHitSurface->lieID;
        _SetStateVecAndCondition(pValues, SITDEV_VALUE_PREDICTED_HIT_CLASS, nValue, pSetBits);
        if (nKind == SITDEV_EVENT_ESTIMATED_BALL_FIRST_BOUNCE) {
            gSitDevPredictedHitClass = nValue;
        }
        _SetStateVecAndCondition(pValues, SITDEV_VALUE_COMMENTARY_ZONES,
                                 SitDev_GetCommentaryZones(pBefore->vPos), pSetBits);
        _SetStateVecAndCondition(pValues, 75, SW_fGetBoostMagnitude(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 76, SW_fGetSpinMagnitude(nPlayer), pSetBits);
        _SetStateVecAndCondition(pValues, 23, (s32)(100.0f * SW_vGetHookSlice(nPlayer)), pSetBits);
        fAngle = 100.0f * fabsf(SW_vGetMishitAngle(nPlayer));
        _SetStateVecAndCondition(pValues, 24, (s32)(fAngle / PI), pSetBits);
        break;
    }
}

// Correct the surface class of where a ball lies (TGD_MaterialInfo.lieID) for the scripts: outside the
// course outline, or on ground a ball may not stay on, is SURFCLASS_NOT_PLAYABLE_e unless it is
// water; a ball that must be dropped counts as SURFCLASS_WATER_e; SURFACE_ROUGH_OWN_LIE is 21, a
// class only the scripts see; SURFCLASS_CUP_GREEN_e reads as SURFCLASS_CUP_e.
static void modifyFinalLie(s32* pClass, int nSurface, Ball* pBall, Player* pPlayer) {
    u8 bWater;
    u8 bNoLie;
    bWater = nSurface >= 0 && nSurface < NUM_SURFACE_TYPES &&
             (gSurfaceTypes[nSurface].lieID == SURFCLASS_WATER_e
                 || gSurfaceTypes[nSurface].lieID == SURFCLASS_WATER_OOB_e);
    bNoLie = nSurface >= 0 && nSurface < NUM_SURFACE_TYPES &&
             !(gSurfaceTypes[nSurface].flags & MATERIAL_BALL_CAN_LIE) &&
             (gSurfaceTypes[nSurface].flags & MATERIAL_PENALTY);
    if ((!Ter_PointInOOBNetwork(pBall->vPos) && !bWater) || (bNoLie && !bWater)) {
        *pClass = SURFCLASS_NOT_PLAYABLE_e;
    }
    if (pPlayer->hitWaterThisShot) {
        *pClass = SURFCLASS_WATER_e;
    }
    if (nSurface == SURFACE_ROUGH_OWN_LIE) {
        *pClass = 21;
    }
    if (*pClass == SURFCLASS_CUP_GREEN_e) {
        *pClass = SURFCLASS_CUP_e;
    }
}

// The start-of-shot counterpart of modifyFinalLie: SURFACE_ROUGH_OWN_LIE is class 21.
static void modifyInitialLie(s32* pClass, int nSurface) {
    if (nSurface == SURFACE_ROUGH_OWN_LIE) {
        *pClass = 21;
    }
}

// State value 32: how the rain changed from the last hole: 1 it began (SitDev_WeatherEffectBegan), 3
// it ended (SitDev_WeatherEffectEnded), 2 it goes on, 0 there is none.
static int SitDev_GetWeatherChangeCondition(void) {
    int nResult;
    u8 bFlag;
    if (SitDev_WeatherEffectBegan()) {
        nResult = 1;
    } else if (SitDev_WeatherEffectEnded()) {
        nResult = 3;
    } else {
        bFlag = Weather_IsRaining();
        nResult = 0;
        if (bFlag) {
            nResult = 2;
        }
    }
    return nResult;
}

// Whether the rain ended with this hole: the last hole had it, this one does not, and weather has
// been picked since the round began.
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

// Whether the rain began with this hole: it rains, and the last hole was dry or the round has just
// begun.
static u8 SitDev_WeatherEffectBegan(void) {
    int bResult = 0;
    if (Weather_IsRaining() && (!SitDev_WeatherEffectWasOn() || gpWeatherMgr->bNewRound)) {
        bResult = 1;
    }
    return bResult;
}

// The mode's lead for the player if this ball drops (gpGame->pfnGetPotentialLead): state value 50.
static s32 GM_GetPotentialEventLead(int nPlayer) {
    return gpGame->pfnGetPotentialLead(nPlayer);
}

// How the hole ends for the player if this ball drops (gpGame->pfnGetPotentialHoleResult): state
// value 48; HoleScore.c asks it too.
s32 GM_GetPotentialHoleResult(int nPlayer) {
    return gpGame->pfnGetPotentialHoleResult(nPlayer);
}

// The mode's lead for the player so far (gpGame->pfnGetCurrentLead): state value 38; HoleScore.c
// asks it too.
s32 GM_GetCurrentEventLead(int nPlayer) {
    return gpGame->pfnGetCurrentLead(nPlayer);
}

// Whether holing this ball wins (gpGame->pfnIsPuttForWin): state value 49, and a GameBreaker test
// in GameEffects.c.
u8 GM_IsPuttForWin(int nPlayer) {
    return gpGame->pfnIsPuttForWin(nPlayer);
}

// Whether a playoff is being played (gpGame->bInPlayoff): state value 29; HoleScore.c asks it too.
u8 GM_IsPlayoff(void) {
    return gpGame->bInPlayoff;
}

// The tour event's current round, from 0 (gpGame->nCurrentRound): SitDev_SetupStateVector sets value 62 to it
// plus 1 and value 14 to the score of the round before.
static s32 GM_GetCurrentRound(void) {
    return gpGame->nCurrentRound;
}
