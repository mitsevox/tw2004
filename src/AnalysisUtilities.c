// AnalysisUtilities.c: reads a player's round for the situation scripts, the earnings, the records
// and the game modes: what holing this ball would do to the score, the lead and the records, the
// shot's distances, counts and runs of holes by score, and the break, wind and slope of the shot.

#include "golfer.h"
#include "game.h"
#include "game/earnings.h"
#include "breakline.h"
#include "sitdev.h"

// Set only while GameAnalysis_ShotWouldEndHole asks the mode whether the hole would be over. The
// match modes then don't end the hole just because the asking player's own side is done.
u8  gbTestingHoleEnd;

static f32  GameAnalysis_GetPositionDistanceToPin(f32* pos);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);

// gpGame->pfnIsPuttForLead: whether holing this ball takes the lead. A ball of the others not yet
// holed counts one more stroke. By strokes, a player who already leads alone gets 0. By holes won,
// the player has to be level with the best of the others and win the hole; by skins, level or behind,
// and win the hole with enough at stake to pass them.
u8 GameAnalysis_IsPuttForLead(int playerID) {
    int cumulativeParScore[PLR_MAX_e];
    int i;
    int scoreType;
    int myStrokes;
    int myScore;
    int bestOpponentScore;
    int theirScore;
    int numOpponentStrokes;
    int bestOpponentStrokes;

    scoreType = GM_GetScoringType();
    if (gNumPlayersSetUp == 1) {
        return 0;
    }
    if (scoreType == GM_SCORING_STROKES) {
        bestOpponentScore = 1000;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (!gPlayers[i].playercut) {
                cumulativeParScore[i] = GM_GetGolferRelativeCumulativeScore(i, 0);
                if (i == playerID) {
                    myScore = cumulativeParScore[i];
                } else if (cumulativeParScore[i] < bestOpponentScore) {
                    bestOpponentScore = cumulativeParScore[i];
                }
            }
        }
        if (myScore >= bestOpponentScore) {
            for (i = 0; i < gNumPlayersSetUp; i++) {
                if (!gPlayers[i].playercut) {
                    if (i == playerID) {
                        myStrokes = cumulativeParScore[i] +
                                    gPlayers[i].strokes[GM_GetCurrentHoleIndex()] + 1 -
                                    GM_GetCurrentHolePar();
                    } else {
                        theirScore = cumulativeParScore[i] + gPlayers[i].strokes[GM_GetCurrentHoleIndex()] -
                                     GM_GetCurrentHolePar();
                        if (gPlayers[i].ball.lie != LIE_INCUP_e) {
                            theirScore++;
                        }
                        if (theirScore < bestOpponentScore) {
                            bestOpponentScore = theirScore;
                        }
                    }
                }
            }
            return myStrokes < bestOpponentScore;
        }
        return 0;
    } else if (scoreType == GM_SCORING_HOLES_WON) {
        bestOpponentScore = -1;
        bestOpponentStrokes = 1000;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (i == playerID) {
                myScore = gPlayers[i].matchwins;
                myStrokes = gPlayers[i].strokes[GM_GetCurrentHoleIndex()];
            } else {
                if (gPlayers[i].matchwins > bestOpponentScore) {
                    bestOpponentScore = gPlayers[i].matchwins;
                }
                numOpponentStrokes = gPlayers[i].strokes[GM_GetCurrentHoleIndex()];
                if (gPlayers[i].ball.lie != LIE_INCUP_e) {
                    numOpponentStrokes++;
                }
                if (numOpponentStrokes < bestOpponentStrokes) {
                    bestOpponentStrokes = numOpponentStrokes;
                }
            }
        }
        if (myScore == bestOpponentScore && myStrokes < bestOpponentStrokes - 1) {
            return 1;
        }
        return 0;
    } else if (scoreType == GM_SCORING_SKINS) {
        bestOpponentScore = -1;
        bestOpponentStrokes = 1000;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (i == playerID) {
                myScore = gPlayers[i].skinwins;
                myStrokes = gPlayers[i].strokes[GM_GetCurrentHoleIndex()];
            } else {
                if (gPlayers[i].skinwins > bestOpponentScore) {
                    bestOpponentScore = gPlayers[i].skinwins;
                }
                numOpponentStrokes = gPlayers[i].strokes[GM_GetCurrentHoleIndex()];
                if (gPlayers[i].ball.lie != LIE_INCUP_e) {
                    numOpponentStrokes++;
                }
                if (numOpponentStrokes < bestOpponentStrokes) {
                    bestOpponentStrokes = numOpponentStrokes;
                }
            }
        }
        if (myScore <= bestOpponentScore && myStrokes < bestOpponentStrokes - 1 &&
            myScore + GameModeSkins_CurrentHoleValue() > bestOpponentScore) {
            return 1;
        }
        return 0;
    }
    return 0;
}

// gpGame->pfnIsPuttForWin: whether holing this ball wins. A ball of the others not yet holed counts
// one more stroke. By strokes, it can only be on the round's last hole or in a playoff; by holes won,
// winning the hole, or halving it, has to leave the player more holes ahead than are still to play;
// by skins, winning the hole has to put the player ahead, whichever hole it is.
u8 GameAnalysis_IsPuttForWin(int playerID) {
    int cumulativeParScore[PLR_MAX_e];
    int myStrokes;
    int i;
    int scoreType;
    int holesRemaining;
    int myScore;
    int bestOpponentScore;
    int theirScore;
    int numOpponentStrokes;
    int bestOpponentStrokes;

    scoreType = GM_GetScoringType();
    if (gNumPlayersSetUp == 1) {
        return 0;
    }
    holesRemaining = GM_GetNumHolesRemainingInRound();
    if (scoreType == GM_SCORING_STROKES) {
        if (holesRemaining != 1 && !GM_IsPlayoff()) {
            return 0;
        }
        bestOpponentScore = 1000;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (!gPlayers[i].playercut) {
                cumulativeParScore[i] = GM_GetGolferRelativeCumulativeScore(i, 0);
                if (i != playerID && cumulativeParScore[i] < bestOpponentScore) {
                    bestOpponentScore = cumulativeParScore[i];
                }
            }
        }
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (!gPlayers[i].playercut) {
                if (i == playerID) {
                    myStrokes = cumulativeParScore[i] + gPlayers[i].strokes[GM_GetCurrentHoleIndex()] + 1 -
                                GM_GetCurrentHolePar();
                } else {
                    theirScore = cumulativeParScore[i] + gPlayers[i].strokes[GM_GetCurrentHoleIndex()] -
                                 GM_GetCurrentHolePar();
                    if (gPlayers[i].ball.lie != LIE_INCUP_e) {
                        theirScore++;
                    }
                    if (theirScore < bestOpponentScore) {
                        bestOpponentScore = theirScore;
                    }
                }
            }
        }
        return myStrokes < bestOpponentScore;
    } else if (scoreType == GM_SCORING_HOLES_WON) {
        bestOpponentScore = -1;
        bestOpponentStrokes = 1000;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (i == playerID) {
                myScore = gPlayers[i].matchwins;
                myStrokes = gPlayers[i].strokes[GM_GetCurrentHoleIndex()];
            } else {
                if (gPlayers[i].matchwins > bestOpponentScore) {
                    bestOpponentScore = gPlayers[i].matchwins;
                }
                numOpponentStrokes = gPlayers[i].strokes[GM_GetCurrentHoleIndex()];
                if (gPlayers[i].ball.lie != LIE_INCUP_e) {
                    numOpponentStrokes++;
                }
                if (numOpponentStrokes < bestOpponentStrokes) {
                    bestOpponentStrokes = numOpponentStrokes;
                }
            }
        }
        if (myStrokes < bestOpponentStrokes - 1 && myScore + 1 - bestOpponentScore > holesRemaining - 1) {
            return 1;
        }
        if (myStrokes < bestOpponentStrokes && myScore - bestOpponentScore > holesRemaining - 1) {
            return 1;
        }
        return 0;
    } else if (scoreType == GM_SCORING_SKINS) {
        bestOpponentScore = -1;
        bestOpponentStrokes = 1000;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (i == playerID) {
                myScore = gPlayers[i].skinwins;
                myStrokes = gPlayers[i].strokes[GM_GetCurrentHoleIndex()];
            } else {
                if (gPlayers[i].skinwins > bestOpponentScore) {
                    bestOpponentScore = gPlayers[i].skinwins;
                }
                numOpponentStrokes = gPlayers[i].strokes[GM_GetCurrentHoleIndex()];
                if (gPlayers[i].ball.lie != LIE_INCUP_e) {
                    numOpponentStrokes++;
                }
                if (numOpponentStrokes < bestOpponentStrokes) {
                    bestOpponentStrokes = numOpponentStrokes;
                }
            }
        }
        if (myStrokes < bestOpponentStrokes - 1 &&
            myScore + GameModeSkins_CurrentHoleValue() > bestOpponentScore) {
            return 1;
        }
        return 0;
    }
    return 0;
}

// Whether the look-ahead ball (Player.estimatedBall) would set a new best: the longest drive or, if it
// ends in the cup, the longest putt. 0 for a CPU player.
u8 GameAnalysis_IsPredictedBallRecord(int playerID) {
    if (PLR_IsAIPlayer(playerID)) {
        return 0;
    }
    if (HighScoreRecords_GetEndOfShotRecord(playerID, &gPlayers[playerID].estimatedBall, 0, 1, 1) != 0) {
        return 1;
    }
    if (gPlayers[playerID].estimatedBall.lie == LIE_INCUP_e &&
        HighScoreRecords_GetEndOfHoleRecord(playerID, &gPlayers[playerID].estimatedBall, 0, 1, 1) != 0) {
        return 1;
    }
    return 0;
}

// Whether the look-ahead ball (Player.estimatedBall) would earn a trophy ball, for the shot or, if it
// ends in the cup, for the hole. 0 for a CPU player.
u8 GameAnalysis_IsPredictedBallTrophy(int playerID) {
    if (PLR_IsAIPlayer(playerID)) {
        return 0;
    }
    if (EarningsManager_GetEndOfShotTrophyBall(playerID, &gPlayers[playerID].estimatedBall, 1) != 0) {
        return 1;
    }
    if (gPlayers[playerID].estimatedBall.lie == LIE_INCUP_e &&
        EarningsManager_GetEndOfHoleTrophyBall(playerID, &gPlayers[playerID].estimatedBall, 1) != 0) {
        return 1;
    }
    return 0;
}

// The course records this shot could break, a bit for each HSR_RecordTypes_t that counts now
// (HighScoreRecords_CheckRecordGameSetting). The round's strokes and putts are judged on the 18th
// hole only, as if this ball dropped; the longest drive's bit is set on every tee, par 3s too; the
// greens, fairways, eagles and birdies count one more where this shot can still make one. In a
// playoff only the longest drive and the longest putt count. 0 for a CPU player.
u32 GameAnalysis_IsShotForRecord(int playerID) {
    Player* pPlayer = &gPlayers[playerID];
    u32 result = 0;
    int score;
    int j;
    PhysicsBall_t* pBall = &pPlayer->ball;

    if (PLR_IsAIPlayer(playerID)) {
        return 0;
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_LOW_ROUND) && !gpGame->bInPlayoff &&
        GM_GetCurrentHoleIndex() == 17) {
        if (GM_GetPlayerRoundStrokes(playerID) + 1 <
            gSession.aCourseRecord[Game_GetCourse()].aRecord[RECORD_LOW_ROUND][0].nValue) {
            result |= 1 << RECORD_LOW_ROUND;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_LONGEST_DRIVE) && pBall->lie == LIE_TEE_e) {
        result |= 1 << RECORD_LONGEST_DRIVE;
    }
    // yards to feet
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_LONGEST_PUTT) &&
        (pBall->lie == LIE_GREEN_e || pBall->lie == LIE_FRINGE_e) &&
        3.0f * gPlayers[playerID].distanceToPin >
            gSession.aCourseRecord[Game_GetCourse()].aRecord[RECORD_LONGEST_PUTT][0].nValue) {
        result |= 1 << RECORD_LONGEST_PUTT;
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_GREENS) && !gpGame->bInPlayoff &&
        pBall->lie != LIE_GREEN_e && pBall->lie != LIE_FRINGE_e &&
        gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()] + 1 <= GM_GetCurrentHolePar() - 2) {
        if (GameAnalysis_CountTotalGIRs(playerID, 0) + 1 >
            gSession.aCourseRecord[Game_GetCourse()].aRecord[RECORD_GREENS][0].nValue) {
            result |= 1 << RECORD_GREENS;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_FEWEST_PUTTS) && !gpGame->bInPlayoff &&
        GM_GetCurrentHoleIndex() == 17) {
        score = 0;
        for (j = 0; j < 18; j++) {
            score += pPlayer->putts[j];
        }
        if (pBall->lie == LIE_GREEN_e || pBall->lie == LIE_FRINGE_e) {
            score++;
        }
        if (score < gSession.aCourseRecord[Game_GetCourse()].aRecord[RECORD_FEWEST_PUTTS][0].nValue) {
            result |= 1 << RECORD_FEWEST_PUTTS;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_FAIRWAYS) && !gpGame->bInPlayoff &&
        pBall->lie == LIE_TEE_e && GM_GetCurrentHolePar() >= 4) {
        if (GameAnalysis_CountTotalFairways(playerID) + 1 >
            gSession.aCourseRecord[Game_GetCourse()].aRecord[RECORD_FAIRWAYS][0].nValue) {
            result |= 1 << RECORD_FAIRWAYS;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_EAGLES) && !gpGame->bInPlayoff &&
        gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()] + 1 <= GM_GetCurrentHolePar() - 2) {
        if (GameAnalysis_NumEaglesSoFarThisRound(playerID, 0, 0) + 1 >
            gSession.aCourseRecord[Game_GetCourse()].aRecord[RECORD_EAGLES][0].nValue) {
            result |= 1 << RECORD_EAGLES;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_BIRDIES) && !gpGame->bInPlayoff &&
        gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()] + 1 <= GM_GetCurrentHolePar() - 1) {
        if (GameAnalysis_NumBirdiesSoFarThisRound(playerID, 0, 0) + 1 >
            gSession.aCourseRecord[Game_GetCourse()].aRecord[RECORD_BIRDIES][0].nValue) {
            result |= 1 << RECORD_BIRDIES;
        }
    }
    return result;
}

// The trophy balls this shot could earn, a bit for each of the first SAVE_NUM_GAME_AWARDS of them.
// The game rules are left out in a playoff.
u32 GameAnalysis_IsShotForTrophyBall(int playerID) {
    u32 result = 0;
    u32 trophyIndex;
    int i;

    EarningsManager_GetEndOfShotBonus(playerID, NULL, 1);
    for (i = 0; i < EarningsManager_GetNumTrophies(); i++) {
        trophyIndex = EarningsManager_GetShotTrophyIndex(i);
        if (trophyIndex <= SAVE_NUM_GAME_AWARDS - 1) {
            result |= 1 << trophyIndex;
        }
    }
    EarningsManager_GetEndOfHoleBonus(playerID, 1);
    for (i = 0; i < EarningsManager_GetNumTrophies(); i++) {
        trophyIndex = EarningsManager_GetHoleTrophyIndex(i);
        if (trophyIndex <= SAVE_NUM_GAME_AWARDS - 1) {
            result |= 1 << trophyIndex;
        }
    }
    if (!gpGame->bInPlayoff) {
        EarningsManager_GetEndOfGameBonus(playerID, 1, 0);
        for (i = 0; i < EarningsManager_GetNumTrophies(); i++) {
            trophyIndex = EarningsManager_GetGameTrophyIndex(i);
            if (trophyIndex <= SAVE_NUM_GAME_AWARDS - 1) {
                result |= 1 << trophyIndex;
            }
        }
    }
    return result;
}

// gpGame->pfnGetCurrentLead: how far the player is ahead of the best of the others so far (negative
// when behind), in strokes, holes won or skins money, as the mode is scored. 0 when playing alone or
// by Stableford points.
s32 GameAnalysis_GetCurrentEventLead(int playerID) {
    int cumulativeParScore[PLR_MAX_e];
    int i;
    int scoreType;
    int myScore;
    int bestOpponentScore;

    scoreType = GM_GetScoringType();
    if (gNumPlayersSetUp == 1) {
        return 0;
    }
    if (scoreType == GM_SCORING_STROKES) {
        bestOpponentScore = 1000;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (!gPlayers[i].playercut) {
                cumulativeParScore[i] = GM_GetGolferRelativeCumulativeScore(i, 0);
                if (i == playerID) {
                    myScore = cumulativeParScore[i];
                } else if (cumulativeParScore[i] < bestOpponentScore) {
                    bestOpponentScore = cumulativeParScore[i];
                }
            }
        }
        return bestOpponentScore - myScore;
    } else if (scoreType == GM_SCORING_HOLES_WON) {
        bestOpponentScore = 0;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (i == playerID) {
                myScore = gPlayers[i].matchwins;
            } else if (gPlayers[i].matchwins > bestOpponentScore) {
                bestOpponentScore = gPlayers[i].matchwins;
            }
        }
        return myScore - bestOpponentScore;
    } else if (scoreType == GM_SCORING_SKINS) {
        bestOpponentScore = 0;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (i == playerID) {
                myScore = gPlayers[i].skinwins;
            } else if (gPlayers[i].skinwins > bestOpponentScore) {
                bestOpponentScore = gPlayers[i].skinwins;
            }
        }
        return myScore - bestOpponentScore;
    }
    return 0;
}

// The player's score against par for the round if this ball drops; 0 unless the mode is scored by
// strokes.
int GameAnalysis_GetPotentailRoundParScore(int playerID) {
    int totalpar = 0;
    int totalscore = 0;
    int i;
    if (GM_GetScoringType() != GM_SCORING_STROKES) {
        return 0;
    }
    for (i = 0; i < GM_GetCurrentHoleIndex(); i++) {
        totalpar += GM_GetHoleIndexPar(i);
        totalscore += gPlayers[playerID].strokes[i];
    }
    return (totalscore - totalpar) + gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()] + 1 -
           GM_GetCurrentHolePar();
}

// gpGame->pfnGetPotentialLead: the player's lead (GameAnalysis_GetCurrentEventLead) if this ball
// drops. By strokes, an opponent still playing the hole counts without it. By holes won or skins, the
// lead moves by one, or by the money at stake, when GameAnalysis_GetPotentialHoleResult says the hole
// would be won or lost.
s32 GameAnalysis_GetPotentialEventLead(int playerID) {
    int cumulativeParScore[PLR_MAX_e];
    int i;
    int scoreType;
    int myScore;
    int bestOpponentScore;
    int theirScore;
    int currentLead;
    int potentialHoleResult;

    scoreType = GM_GetScoringType();
    if (gNumPlayersSetUp == 1) {
        return 0;
    }
    if (scoreType == GM_SCORING_STROKES) {
        bestOpponentScore = 1000;
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (!gPlayers[i].playercut) {
                cumulativeParScore[i] = GM_GetGolferRelativeCumulativeScore(i, 0);
                if (i == playerID) {
                    myScore = cumulativeParScore[i];
                    myScore += gPlayers[i].strokes[GM_GetCurrentHoleIndex()] + 1 - GM_GetCurrentHolePar();
                } else {
                    theirScore = cumulativeParScore[i];
                    if (gPlayers[i].ball.lie == LIE_INCUP_e) {
                        theirScore += gPlayers[i].strokes[GM_GetCurrentHoleIndex()] - GM_GetCurrentHolePar();
                    }
                    if (theirScore < bestOpponentScore) {
                        bestOpponentScore = theirScore;
                    }
                }
            }
        }
        return bestOpponentScore - myScore;
    } else if (scoreType == GM_SCORING_HOLES_WON) {
        currentLead = GM_GetCurrentEventLead(playerID);
        potentialHoleResult = GM_GetPotentialHoleResult(playerID);
        if (potentialHoleResult == kGolferHoleResultUnknown) {
            return currentLead;
        }
        if (potentialHoleResult == kGolferWinsHole) {
            return currentLead + 1;
        }
        if (potentialHoleResult == kGolferLosesHole) {
            return currentLead - 1;
        }
        return currentLead;
    } else if (scoreType == GM_SCORING_SKINS) {
        currentLead = GM_GetCurrentEventLead(playerID);
        potentialHoleResult = GM_GetPotentialHoleResult(playerID);
        if (potentialHoleResult == kGolferHoleResultUnknown) {
            return currentLead;
        }
        if (potentialHoleResult == kGolferWinsHole) {
            return currentLead + GameModeSkins_CurrentHoleValue();
        }
        if (potentialHoleResult == kGolferLosesHole) {
            currentLead -= GameModeSkins_CurrentHoleValue();
        }
        return currentLead;
    }
    return 0;
}

// Whether the mode calls the hole over with this ball holed: puts the ball in the cup with one more
// stroke, asks (gpGame->pfnHoleFinished), then puts both back. In match play, four-ball and alternate
// shot the other side has to be done with the hole too, even when this ball would win it at once
// (gbTestingHoleEnd).
static u8 GameAnalysis_ShotWouldEndHole(int playerID) {
    int saveLie;
    int saveScore;
    int result;

    saveLie = gPlayers[playerID].ball.lie;
    gPlayers[playerID].ball.lie = LIE_INCUP_e;
    saveScore = gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()];
    gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()]++;
    gbTestingHoleEnd = 1;
    result = gpGame->pfnHoleFinished(playerID, 1) != 0;
    gbTestingHoleEnd = 0;
    gPlayers[playerID].ball.lie = saveLie;
    gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()] = saveScore;
    return result;
}

// gpGame->pfnGetPotentialHoleResult: how the hole ends for the player if this ball drops, a
// GM_HoleResult_t, against the best of the others; a ball not yet holed counts one more stroke. In
// alternate shot, where partners share a ball, the other team's first player stands for it. Unknown
// when playing alone or when GameAnalysis_ShotWouldEndHole says no.
s32 GameAnalysis_GetPotentialHoleResult(int playerID) {
    int i;
    int myScore;
    int bestOpponentScore;
    int theirScore;

    GM_GetScoringType();
    if (gNumPlayersSetUp == 1) {
        return kGolferHoleResultUnknown;
    }
    if (!GameAnalysis_ShotWouldEndHole(playerID)) {
        return kGolferHoleResultUnknown;
    }
    bestOpponentScore = 1000;
    if (GM_GetModeType() == GM_AlternateShot_mode) {
        myScore = gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()] + 1;
        if (playerID == PLR_1_e || playerID == PLR_2_e) {
            i = PLR_3_e;
        } else {
            i = PLR_1_e;
        }
        theirScore = gPlayers[i].strokes[GM_GetCurrentHoleIndex()];
        if (gPlayers[i].ball.lie != LIE_INCUP_e) {
            theirScore++;
        }
        bestOpponentScore = theirScore;
    } else {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (i == playerID) {
                myScore = gPlayers[i].strokes[GM_GetCurrentHoleIndex()] + 1;
            } else {
                theirScore = gPlayers[i].strokes[GM_GetCurrentHoleIndex()];
                if (gPlayers[i].ball.lie != LIE_INCUP_e) {
                    theirScore++;
                }
                if (theirScore < bestOpponentScore) {
                    bestOpponentScore = theirScore;
                }
            }
        }
    }
    if (myScore < bestOpponentScore) {
        return kGolferWinsHole;
    }
    return myScore == bestOpponentScore ? kGolferTiesHole : kGolferLosesHole;
}

// How far the player's ball is from the pin, in yards along the ground.
f32 GameAnalysis_GetCurrentDistanceToPin(PlayerNumber_t playerID) {
    f32 distanceToPin = GameAnalysis_GetPositionDistanceToPin(gPlayers[playerID].ball.location);
    return distanceToPin;
}

// How far from the pin the shot started, in yards along the ground.
f32 GameAnalysis_GetInitialDistanceToPin(int playerID) {
    f32 distanceToPin = GameAnalysis_GetPositionDistanceToPin(gPlayers[playerID].ball.initialShotPosition);
    return distanceToPin;
}

// How far Player.estimatedBall (the look-ahead ball, or a copy of the player's own) is from the pin, in
// yards along the ground.
f32 GameAnalysis_GetEstimatedDistanceToPin(int playerID) {
    f32 distanceToPin = GameAnalysis_GetPositionDistanceToPin(gPlayers[playerID].estimatedBall.location);
    return distanceToPin;
}

// The class (SurfaceClass_t) of the surface under Player.estimatedBall, -1 when it has none.
int GameAnalysis_GetEstimatedLie(int playerID) {
    int surface = gPlayers[playerID].estimatedBall.surfaceID;
    if (surface >= 0) {
        return gSurfaceTypes[surface].lieID;
    }
    return -1;
}

// How far the ball is from where the shot started, in yards along the ground.
f32 GameAnalysis_GetCurrentBallFlightDistance(int playerID) {
    f32 v[3];
    LLMath_Subtract3(gPlayers[playerID].ball.location, gPlayers[playerID].ball.initialShotPosition, v);
    v[1] = 0.0f;
    return Math_Sqrt(LLMath_LengthSquared3(v));
}

// The distance along the ground from a point to the current hole's pin; 0 with no hole loaded.
static f32 GameAnalysis_GetPositionDistanceToPin(f32* pos) {
    f32 ballToPin[3];
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    int nPinSet;
    if (pCourse == NULL) return 0.0f;
    nPinSet = Game_CurrentPinSet();
    LLMath_Subtract3(pos, &pCourse->pin[nPinSet].x, ballToPin);
    ballToPin[1] = 0.0f;
    return Math_Sqrt(LLMath_LengthSquared3(ballToPin));
}

// How many of the round's holes before the current one the player made in one under par or better.
// Every caller passes 0 for both flags, so the current hole never counts and gpGame->bHoleCompleted
// makes no difference.
int GameAnalysis_NumBirdiesSoFarThisRound(int playerID, u8 includeCurrentHole,
                                          u8 onlyCompletedHoles) {
    int numBirdies = 0;
    int startHole;
    int i;
    if (includeCurrentHole) {
        startHole = GM_GetCurrentHoleIndex();
    } else {
        startHole = GM_GetCurrentHoleIndex() - 1;
    }
    for (i = startHole; i >= 0; i--) {
        if (gpGame->bHoleSelected[i] && gPlayers[playerID].strokes[i] > 0 &&
            gPlayers[playerID].strokes[i] <= GM_GetHoleIndexPar(i) - 1 &&
            (gpGame->bHoleCompleted[playerID][i] == 1 || !onlyCompletedHoles)) {
            numBirdies++;
        }
    }
    return numBirdies;
}

// The same for holes made in two under par or better.
int GameAnalysis_NumEaglesSoFarThisRound(int playerID, u8 includeCurrentHole,
                                         u8 onlyCompletedHoles) {
    int numEagles = 0;
    int startHole;
    int i;
    if (includeCurrentHole) {
        startHole = GM_GetCurrentHoleIndex();
    } else {
        startHole = GM_GetCurrentHoleIndex() - 1;
    }
    for (i = startHole; i >= 0; i--) {
        if (gpGame->bHoleSelected[i] && gPlayers[playerID].strokes[i] > 0 &&
            gPlayers[playerID].strokes[i] <= GM_GetHoleIndexPar(i) - 2 &&
            (gpGame->bHoleCompleted[playerID][i] == 1 || !onlyCompletedHoles)) {
            numEagles++;
        }
    }
    return numEagles;
}

// How many holes in a row, up to the one before the current, the player has made in one under par or
// better. Holes the round doesn't play are skipped. Every caller passes 0 for includeCurrentHole.
int GameAnalysis_CurrentBirdieStreak(int playerID, u8 includeCurrentHole) {
    int i;
    int startHole;
    int currentStreak = 0;
    if (includeCurrentHole) {
        startHole = GM_GetCurrentHoleIndex();
    } else {
        startHole = GM_GetCurrentHoleIndex() - 1;
    }
    for (i = startHole; i >= 0; i--) {
        if (gpGame->bHoleSelected[i]) {
            if (gPlayers[playerID].strokes[i] <= 0 ||
                gPlayers[playerID].strokes[i] > GM_GetHoleIndexPar(i) - 1) {
                break;
            }
            currentStreak++;
        }
    }
    return currentStreak;
}

// The same for holes made in two under par or better.
int GameAnalysis_CurrentEagleStreak(int playerID, u8 includeCurrentHole) {
    int i;
    int startHole;
    int currentStreak = 0;
    if (includeCurrentHole) {
        startHole = GM_GetCurrentHoleIndex();
    } else {
        startHole = GM_GetCurrentHoleIndex() - 1;
    }
    for (i = startHole; i >= 0; i--) {
        if (gpGame->bHoleSelected[i]) {
            if (gPlayers[playerID].strokes[i] <= 0 ||
                gPlayers[playerID].strokes[i] > GM_GetHoleIndexPar(i) - 2) {
                break;
            }
            currentStreak++;
        }
    }
    return currentStreak;
}

// How much the putt breaks, in radians: the angle along the ground, from where the shot started,
// between the pin and the point where the break line's ball came nearest the cup. Its sign tells
// which side of the pin that point is.
f32 GameAnalysis_GetPuttBreakAngle(int PlayerID) {
    f32 endLocation[4];
    f32 ballToCup[4];
    f32 ballToEnd[4];
    f32 dot;
    f32 angle;
    f32 crossProductY;

    BreakLine_GetClosestPointToCupPos(gPlayers[PlayerID].viewControllerID[0], endLocation);
    LLMath_Subtract3(&gPlayers[PlayerID].ball.pTerrainData->pin[Game_CurrentPinSet()].x,
                     gPlayers[PlayerID].ball.initialShotPosition, ballToCup);
    ballToCup[1] = 0.0f;
    LLMath_Subtract3(endLocation, gPlayers[PlayerID].ball.initialShotPosition, ballToEnd);
    ballToEnd[1] = 0.0f;
    if ((f32)Math_Sqrt(LLMath_LengthSquared3(ballToCup)) > 0.0f) {
        LLMath_Normalize3(ballToCup, ballToCup);
    }
    if ((f32)Math_Sqrt(LLMath_LengthSquared3(ballToEnd)) > 0.0f) {
        LLMath_Normalize3(ballToEnd, ballToEnd);
    }
    dot = LLMath_DotProduct3(ballToEnd, ballToCup);
    if (dot < -1.0f) {
        dot = -1.0f;
    } else if (dot > 1.0f) {
        dot = 1.0f;
    }
    angle = acosf(dot);
    crossProductY = ballToEnd[2] * ballToCup[0] - ballToEnd[0] * ballToCup[2];
    if (crossProductY < 0.0f) {
        angle *= -1.0f;
    }
    return angle;
}

// The player's score against par for this hole if this ball drops: RELATIVESCORE_BIRDIE for a birdie putt.
int GameAnalysis_IsPuttFor(int playerID) {
    return gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()] + 1 - GM_GetCurrentHolePar();
}

// Whether nobody took mode points (Player.modepoints) or skins on the last hole played before this
// one; 0 on the round's first hole.
u8 GameAnalysis_LastHoleWasTied(void) {
    int i;
    int j;
    if (GM_OnFirstSelectedHole()) {
        return 0;
    }
    for (i = GM_GetCurrentHoleIndex() - 1; i >= 0; i--) {
        if (gpGame->bHoleSelected[i]) {
            for (j = 0; j < gNumPlayersSetUp; j++) {
                if (gPlayers[j].modepoints[i] != 0 || gPlayers[j].skinwin[i] != 0) {
                    return 0;
                }
            }
            return 1;
        }
    }
    return 0;
}

// The class (SurfaceClass_t) of the surface the shot started from.
u32 GameAnalysis_GetInitialStartingLie(int PlayerID) {
    if (gPlayers[PlayerID].ball.initialSurfaceID < 0 ||
        gPlayers[PlayerID].ball.initialSurfaceID >= NUM_SURFACE_TYPES) {
        return SURFCLASS_NONE_e;
    }
    return gSurfaceTypes[gPlayers[PlayerID].ball.initialSurfaceID].lieID;
}

// Whether this shot, played from off the green, makes the green in regulation: on it or in the cup
// with par - 2 strokes taken or fewer, or only fewer with underGIR. With predicted the shot isn't
// counted yet, so it takes one stroke less, and where the ball ends isn't asked.
u8 GameAnalysis_CurrentShotGIR(int PlayerID, u8 underGIR, u8 predicted) {
    const TGD_MaterialInfo* playerSurface;
    int par;
    int strokesAfterHit;
    int strokesBeforeHit;
    int ballLie;

    playerSurface = Ter_GetSupportingWorldMaterial(gPlayers[PlayerID].ball.pTerrainData,
                                                   gPlayers[PlayerID].Pos);
    if (playerSurface != NULL) {
        par = GM_GetCurrentHolePar();
        if (predicted) {
            strokesBeforeHit = gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()];
            if (underGIR) {
                if (playerSurface->lieID != SURFCLASS_GREEN_e && strokesBeforeHit < par - 3) {
                    return 1;
                }
            } else if (playerSurface->lieID != SURFCLASS_GREEN_e && strokesBeforeHit <= par - 3) {
                return 1;
            }
        } else {
            ballLie = gPlayers[PlayerID].ball.lie;
            strokesAfterHit = gPlayers[PlayerID].strokes[GM_GetCurrentHoleIndex()];
            if (underGIR) {
                if (playerSurface->lieID != SURFCLASS_GREEN_e &&
                    (ballLie == LIE_GREEN_e || ballLie == LIE_INCUP_e) && strokesAfterHit < par - 2) {
                    return 1;
                }
            } else if (playerSurface->lieID != SURFCLASS_GREEN_e &&
                       (ballLie == LIE_GREEN_e || ballLie == LIE_INCUP_e) && strokesAfterHit <= par - 2) {
                return 1;
            }
        }
    }
    return 0;
}

// Whether a shot from the tee box ended on the fairway, on the green or in the cup. It doesn't ask the
// hole's par.
u8 GameAnalysis_GetFairwayDrive(int PlayerID) {
    if (GameAnalysis_GetInitialStartingLie(PlayerID) != SURFCLASS_TEE_e) return 0;
    if (gPlayers[PlayerID].ball.lie == LIE_FAIRWAY_e || gPlayers[PlayerID].ball.lie == LIE_GREEN_e ||
        gPlayers[PlayerID].ball.lie == LIE_INCUP_e) {
        return 1;
    }
    return 0;
}

// How many of the round's holes the player made in relativeScore against par or better.
// RELATIVESCORE_HOLE_IN_ONE counts the holes in one, whatever the par. Holes not played yet have to
// hold a high stroke count, as the earnings checks see to.
int GameAnalysis_CountTotalHoleScores(int PlayerID, int relativeScore) {
    int scorecount = 0;
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            if (gPlayers[PlayerID].strokes[i] - GM_GetHoleIndexPar(i) <= relativeScore ||
                (gPlayers[PlayerID].strokes[i] == 1 && relativeScore < RELATIVESCORE_ALBATROSS)) {
                scorecount++;
            }
        }
    }
    return scorecount;
}

// How many of the round's holes the player made in over par.
int GameAnalysis_CountBogeysOrWorse(int PlayerID) {
    int scorecount = 0;
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            if (gPlayers[PlayerID].strokes[i] - GM_GetHoleIndexPar(i) >= RELATIVESCORE_BOGEY) {
                scorecount++;
            }
        }
    }
    return scorecount;
}

// The longest run of the holes GameAnalysis_CountTotalHoleScores counts. Holes the round doesn't play
// are skipped.
int GameAnalysis_CountStreakHoleScores(int PlayerID, int relativeScore) {
    int streak;
    int bestStreak;
    int i;
    bestStreak = 0;
    streak = 0;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            if (gPlayers[PlayerID].strokes[i] - GM_GetHoleIndexPar(i) <= relativeScore ||
                (gPlayers[PlayerID].strokes[i] == 1 && relativeScore < RELATIVESCORE_ALBATROSS)) {
                streak++;
            } else {
                if (streak > bestStreak) {
                    bestStreak = streak;
                }
                streak = 0;
            }
        }
    }
    if (streak > bestStreak) {
        bestStreak = streak;
    }
    return bestStreak;
}

// How many of the round's fairways the player has hit (Player.fairways).
int GameAnalysis_CountTotalFairways(int PlayerID) {
    int fairwaycount = 0;
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i] && gPlayers[PlayerID].fairways[i]) {
            fairwaycount++;
        }
    }
    return fairwaycount;
}

// The longest run of fairways hit. A par 3 doesn't break it; a par 4 or 5 the round doesn't play does.
int GameAnalysis_CountStreakFairways(int PlayerID) {
    int streak;
    int bestStreak;
    int i;
    bestStreak = 0;
    streak = 0;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i] && gPlayers[PlayerID].fairways[i]) {
            streak++;
        } else if (GM_GetHoleIndexPar(i) != 3) {
            if (streak > bestStreak) {
                bestStreak = streak;
            }
            streak = 0;
        }
    }
    if (streak > bestStreak) {
        bestStreak = streak;
    }
    return bestStreak;
}

// How many of the round's greens the player has hit in regulation (Player.gir). Every caller passes 0
// for onlyCompletedHoles, so gpGame->bHoleCompleted makes no difference.
int GameAnalysis_CountTotalGIRs(int PlayerID, u8 onlyCompletedHoles) {
    int gircount = 0;
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i] && gPlayers[PlayerID].gir[i] &&
            (gpGame->bHoleCompleted[PlayerID][i] == 1 || !onlyCompletedHoles)) {
            gircount++;
        }
    }
    return gircount;
}

// The longest run of greens hit in regulation. A hole the round doesn't play breaks it.
int GameAnalysis_CountStreakGIRs(int PlayerID) {
    int streak;
    int bestStreak;
    int i;
    bestStreak = 0;
    streak = 0;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i] && gPlayers[PlayerID].gir[i]) {
            streak++;
        } else {
            if (streak > bestStreak) {
                bestStreak = streak;
            }
            streak = 0;
        }
    }
    if (streak > bestStreak) {
        bestStreak = streak;
    }
    return bestStreak;
}

// The player's putts over the round.
int GameAnalysis_CountTotalPutts(int PlayerID) {
    int puttcount = 0;
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            puttcount += gPlayers[PlayerID].putts[i];
        }
    }
    return puttcount;
}

// Which way the wind blows, seen along the player's aim, a SitDev_WindDirections_t. Each of the four ways
// takes in 45 degrees to either side; a wind of 6 mph or less has none.
int GameAnalysis_vGetPlayerWindDirection(int PlayerID) {
    f32 windDir[4];
    f32 plrAngle = gPlayers[PlayerID].direction;
    f32 windMag = Wind_GetPhysicsWindVelocity(windDir);
    f32 windAngle;
    f32 diff;

    if (windMag > 6.0f) {
        windAngle = atan2f(-windDir[0], windDir[2]);
        diff = windAngle - plrAngle;
        while (diff < 0.0f) {
            diff += 2.0f * PI;
        }
        while (diff > 2.0f * PI) {
            diff -= 2.0f * PI;
        }
        if (diff >= 7.0f * PI / 4.0f || diff <= PI / 4.0f) {
            return SITDEV_WIND_WITH_AIM;
        }
        if (diff >= PI / 4.0f && diff <= 3.0f * PI / 4.0f) {
            return SITDEV_WIND_TO_RIGHT;
        }
        if (diff >= 3.0f * PI / 4.0f && diff <= 5.0f * PI / 4.0f) {
            return SITDEV_WIND_AGAINST_AIM;
        }
        if (diff >= 5.0f * PI / 4.0f && diff <= 7.0f * PI / 4.0f) {
            return SITDEV_WIND_TO_LEFT;
        }
        return SITDEV_WIND_LIGHT;
    }
    return SITDEV_WIND_LIGHT;
}

// The slope of the ground under the ball across the player's aim, in whole degrees: positive when it
// rises to the right, negative when it rises to the left. 0 with no ground under the ball.
int GameAnalysis_GetSidehillLie(int PlayerID) {
    f32 normalAtBall[4];
    f32 tempNormal[4];
    f32 normalMag;
    f32 shotDirection;
    f32 tempSin;
    f32 tempCos;
    f32 uphillAngle;
    f32 epsilon;

    if (!Ter_GetSupportingGroundNormal(Ter_GetTGD(), gPlayers[PlayerID].ball.location, normalAtBall)) {
        return 0;
    }
    normalMag = LLMath_LengthSquared3(normalAtBall);
    if (normalMag > 1.01f || normalMag < 0.99f) {
        return 0;
    }
    shotDirection = gPlayers[PlayerID].direction;
    tempSin = sinf(shotDirection);
    tempCos = cosf(shotDirection);
    vec4flt_Copy3(normalAtBall, tempNormal);
    RotateXY(&tempNormal[2], &tempNormal[0], tempSin, tempCos);
    epsilon = 0.000001f;
    if (tempNormal[1] < epsilon && tempNormal[1] > -epsilon) {
        if (tempNormal[0] < 0.0f) {
            uphillAngle = -90.0f;
        } else {
            uphillAngle = 90.0f;
        }
    } else {
        uphillAngle = atan2f(tempNormal[0], tempNormal[1]) * (180.0f / PI);
    }
    return (int)uphillAngle;
}

// src1 minus src2 into dest (x, y and z)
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
