// AnalysisUtilities.c: reads a player's round for the situation scripts, the earnings, the records
// and the game modes: what holing this ball would do to the score, the lead and the records, the
// shot's distances, counts and runs of holes by score, and the break, wind and slope of the shot.

#include "golfer.h"
#include "game.h"
#include "breakline.h"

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
                        if (gPlayers[i].ball.nLie != LIE_INCUP_e) {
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
                if (gPlayers[i].ball.nLie != LIE_INCUP_e) {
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
                if (gPlayers[i].ball.nLie != LIE_INCUP_e) {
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
                    if (gPlayers[i].ball.nLie != LIE_INCUP_e) {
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
                if (gPlayers[i].ball.nLie != LIE_INCUP_e) {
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
                if (gPlayers[i].ball.nLie != LIE_INCUP_e) {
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
    if (gPlayers[playerID].estimatedBall.nLie == LIE_INCUP_e &&
        HighScoreRecords_GetEndOfHoleRecord(playerID, &gPlayers[playerID].estimatedBall, 0, 1, 1) != 0) {
        return 1;
    }
    return 0;
}

// Whether the look-ahead ball (Player.estimatedBall) would earn a trophy ball, for the shot or, if it
// ends in the cup, for the putt. 0 for a CPU player.
u8 GameAnalysis_IsPredictedBallTrophy(int playerID) {
    if (PLR_IsAIPlayer(playerID)) {
        return 0;
    }
    if (Earnings_CheckShotAwards(playerID, &gPlayers[playerID].estimatedBall, 1) != 0) {
        return 1;
    }
    if (gPlayers[playerID].estimatedBall.nLie == LIE_INCUP_e &&
        Earnings_CheckPuttAwards(playerID, &gPlayers[playerID].estimatedBall, 1) != 0) {
        return 1;
    }
    return 0;
}

// The course records this shot could break, a bit for each HighScoreRecord that counts now
// (HighScoreRecords_CheckRecordGameSetting). The round's strokes and putts are judged on the 18th
// hole only, as if this ball dropped; the longest drive's bit is set on every tee, par 3s too; the
// greens, fairways, eagles and birdies count one more where this shot can still make one. In a
// playoff only the longest drive and the longest putt count. 0 for a CPU player.
u32 GameAnalysis_IsShotForRecord(int playerID) {
    Player* pPlayer = &gPlayers[playerID];
    u32 result = 0;
    int score;
    int j;
    Ball* pBall = &pPlayer->ball;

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
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_LONGEST_DRIVE) && pBall->nLie == LIE_TEE_e) {
        result |= 1 << RECORD_LONGEST_DRIVE;
    }
    // yards to feet
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_LONGEST_PUTT) &&
        (pBall->nLie == LIE_GREEN_e || pBall->nLie == LIE_FRINGE_e) &&
        3.0f * gPlayers[playerID].distanceToPin >
            gSession.aCourseRecord[Game_GetCourse()].aRecord[RECORD_LONGEST_PUTT][0].nValue) {
        result |= 1 << RECORD_LONGEST_PUTT;
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_GREENS) && !gpGame->bInPlayoff &&
        pBall->nLie != LIE_GREEN_e && pBall->nLie != LIE_FRINGE_e &&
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
        if (pBall->nLie == LIE_GREEN_e || pBall->nLie == LIE_FRINGE_e) {
            score++;
        }
        if (score < gSession.aCourseRecord[Game_GetCourse()].aRecord[RECORD_FEWEST_PUTTS][0].nValue) {
            result |= 1 << RECORD_FEWEST_PUTTS;
        }
    }
    if (HighScoreRecords_CheckRecordGameSetting(RECORD_FAIRWAYS) && !gpGame->bInPlayoff &&
        pBall->nLie == LIE_TEE_e && GM_GetCurrentHolePar() >= 4) {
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
// The hole's goals are left out in a playoff.
u32 GameAnalysis_IsShotForTrophyBall(int playerID) {
    u32 result = 0;
    u32 trophyIndex;
    int i;

    GM_Earnings_CheckShotGoals(playerID, NULL, 1);
    for (i = 0; i < Earnings_GetNumAwards(); i++) {
        trophyIndex = Earnings_GetShotAwardId(i);
        if (trophyIndex <= SAVE_NUM_GAME_AWARDS - 1) {
            result |= 1 << trophyIndex;
        }
    }
    GM_Earnings_CheckPuttGoals(playerID, 1);
    for (i = 0; i < Earnings_GetNumAwards(); i++) {
        trophyIndex = Earnings_GetPuttAwardId(i);
        if (trophyIndex <= SAVE_NUM_GAME_AWARDS - 1) {
            result |= 1 << trophyIndex;
        }
    }
    if (!gpGame->bInPlayoff) {
        GM_Earnings_CheckHoleGoals(playerID, 1, 0);
        for (i = 0; i < Earnings_GetNumAwards(); i++) {
            trophyIndex = Earnings_GetHoleAwardId(i);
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
                    if (gPlayers[i].ball.nLie == LIE_INCUP_e) {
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

    saveLie = gPlayers[playerID].ball.nLie;
    gPlayers[playerID].ball.nLie = LIE_INCUP_e;
    saveScore = gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()];
    gPlayers[playerID].strokes[GM_GetCurrentHoleIndex()]++;
    gbTestingHoleEnd = 1;
    result = gpGame->pfnHoleFinished(playerID, 1) != 0;
    gbTestingHoleEnd = 0;
    gPlayers[playerID].ball.nLie = saveLie;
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
        if (gPlayers[i].ball.nLie != LIE_INCUP_e) {
            theirScore++;
        }
        bestOpponentScore = theirScore;
    } else {
        for (i = 0; i < gNumPlayersSetUp; i++) {
            if (i == playerID) {
                myScore = gPlayers[i].strokes[GM_GetCurrentHoleIndex()] + 1;
            } else {
                theirScore = gPlayers[i].strokes[GM_GetCurrentHoleIndex()];
                if (gPlayers[i].ball.nLie != LIE_INCUP_e) {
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
    f32 distanceToPin = GameAnalysis_GetPositionDistanceToPin(gPlayers[playerID].ball.vPos);
    return distanceToPin;
}

// How far from the pin the shot started, in yards along the ground.
f32 GameAnalysis_GetInitialDistanceToPin(int playerID) {
    f32 distanceToPin = GameAnalysis_GetPositionDistanceToPin(gPlayers[playerID].ball.vStart);
    return distanceToPin;
}

// How far Player.estimatedBall (the look-ahead ball, or a copy of the player's own) is from the pin, in
// yards along the ground.
f32 GameAnalysis_GetEstimatedDistanceToPin(int playerID) {
    f32 distanceToPin = GameAnalysis_GetPositionDistanceToPin(gPlayers[playerID].estimatedBall.vPos);
    return distanceToPin;
}

// The class (SurfaceClass_t) of the surface under Player.estimatedBall, -1 when it has none.
int GameAnalysis_GetEstimatedLie(int playerID) {
    int surface = gPlayers[playerID].estimatedBall.nSurface;
    if (surface >= 0) {
        return gSurfaceTypes[surface].lieID;
    }
    return -1;
}

// How far the ball is from where the shot started, in yards along the ground.
f32 GameAnalysis_GetCurrentBallFlightDistance(int playerID) {
    f32 v[3];
    LLMath_Subtract3(gPlayers[playerID].ball.vPos, gPlayers[playerID].ball.vStart, v);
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
// is never asked.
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
    LLMath_Subtract3(&gPlayers[PlayerID].ball.pCourse->pin[Game_CurrentPinSet()].x,
                     gPlayers[PlayerID].ball.vStart, ballToCup);
    ballToCup[1] = 0.0f;
    LLMath_Subtract3(endLocation, gPlayers[PlayerID].ball.vStart, ballToEnd);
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

// What the putt is for: the hole's score against par once this stroke drops (strokes so far plus
// one, minus par); -1 a birdie putt, 0 par, 1 bogey.
int GameAnalysis_IsPuttFor(int nPlayer) {
    return gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()] + 1 - GM_GetCurrentHolePar();
}

// Whether the last hole played before this one was tied: nobody took mode points or skins
// (skinwin) on it; 0 on the round's first hole.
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

// The class (TGD_MaterialInfo.lieID) of the surface the shot started from (Ball.nStartSurface),
// SURFCLASS_NONE_e when it has none or is out of range.
u32 GameAnalysis_GetInitialStartingLie(int nPlayer) {
    if (gPlayers[nPlayer].ball.nStartSurface < 0 ||
        gPlayers[nPlayer].ball.nStartSurface >= NUM_SURFACE_TYPES) {
        return SURFCLASS_NONE_e;
    }
    return gSurfaceTypes[gPlayers[nPlayer].ball.nStartSurface].lieID;
}

// The ground under Player.Pos is not the green and the hole's strokes so far are three
// under par or better (bUnder: more than three); without bAnyLie, the ball must also be on the
// green or in the cup and two under par (bUnder: more).
u8 GameAnalysis_CurrentShotGIR(int nPlayer, u8 bUnder, u8 bAnyLie) {
    const TGD_MaterialInfo* pSurface;
    int nPar;
    int nStrokes;
    int nLie;

    pSurface = Ter_GetSupportingWorldMaterial(gPlayers[nPlayer].ball.pCourse, gPlayers[nPlayer].Pos);
    if (pSurface != NULL) {
        nPar = GM_GetCurrentHolePar();
        if (bAnyLie) {
            nStrokes = gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()];
            if (bUnder) {
                if (pSurface->lieID != SURFCLASS_GREEN_e && nStrokes < nPar - 3) {
                    return 1;
                }
            } else if (pSurface->lieID != SURFCLASS_GREEN_e && nStrokes <= nPar - 3) {
                return 1;
            }
        } else {
            nLie = gPlayers[nPlayer].ball.nLie;
            nStrokes = gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()];
            if (bUnder) {
                if (pSurface->lieID != SURFCLASS_GREEN_e && (nLie == LIE_GREEN_e || nLie == LIE_INCUP_e) &&
                    nStrokes < nPar - 2) {
                    return 1;
                }
            } else if (pSurface->lieID != SURFCLASS_GREEN_e
                       && (nLie == LIE_GREEN_e || nLie == LIE_INCUP_e) &&
                       nStrokes <= nPar - 2) {
                return 1;
            }
        }
    }
    return 0;
}

// Whether the shot started from the tee box (SURFCLASS_TEE_e) and the ball now lies on the
// fairway (LIE_FAIRWAY_e), the green (LIE_GREEN_e) or in the cup (LIE_INCUP_e). Earnings.c's awards
// test it.
u8 GameAnalysis_GetFairwayDrive(int nPlayer) {
    if (GameAnalysis_GetInitialStartingLie(nPlayer) != SURFCLASS_TEE_e) return 0;
    if (gPlayers[nPlayer].ball.nLie == 1 || gPlayers[nPlayer].ball.nLie == 9 ||
        gPlayers[nPlayer].ball.nLie == 12) {
        return 1;
    }
    return 0;
}

// The round's holes the player finished nToPar or better; below -3 a hole in one always counts.
int GameAnalysis_CountHoleScoresOrBetter(int nPlayer, int nToPar) {
    int nCount = 0;
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            if (gPlayers[nPlayer].strokes[i] - GM_GetHoleIndexPar(i) <= nToPar ||
                (gPlayers[nPlayer].strokes[i] == 1 && nToPar < -3)) {
                nCount++;
            }
        }
    }
    return nCount;
}

// The round's holes the player finished over par.
int GameAnalysis_CountHolesOverPar(int nPlayer) {
    int nCount = 0;
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            if (gPlayers[nPlayer].strokes[i] - GM_GetHoleIndexPar(i) >= 1) {
                nCount++;
            }
        }
    }
    return nCount;
}

// The longest run of the round's holes finished nToPar or better (as
// GameAnalysis_CountHoleScoresOrBetter counts them).
int GameAnalysis_CountStreakHoleScores(int nPlayer, int nToPar) {
    int nRun;
    int nBest;
    int i;
    nBest = 0;
    nRun = 0;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            if (gPlayers[nPlayer].strokes[i] - GM_GetHoleIndexPar(i) <= nToPar ||
                (gPlayers[nPlayer].strokes[i] == 1 && nToPar < -3)) {
                nRun++;
            } else {
                if (nRun > nBest) {
                    nBest = nRun;
                }
                nRun = 0;
            }
        }
    }
    if (nRun > nBest) {
        nBest = nRun;
    }
    return nBest;
}

// The round's holes with fairways set.
int GameAnalysis_CountTotalFairways(int nPlayer) {
    int nCount = 0;
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i] && gPlayers[nPlayer].fairways[i]) {
            nCount++;
        }
    }
    return nCount;
}

// The longest run of the round's holes with fairways set; a par 3 does not break it.
int GameAnalysis_CountStreakFairways(int nPlayer) {
    int nRun;
    int nBest;
    int i;
    nBest = 0;
    nRun = 0;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i] && gPlayers[nPlayer].fairways[i]) {
            nRun++;
        } else if (GM_GetHoleIndexPar(i) != 3) {
            if (nRun > nBest) {
                nBest = nRun;
            }
            nRun = 0;
        }
    }
    if (nRun > nBest) {
        nBest = nRun;
    }
    return nBest;
}

// The round's holes with gir set; with bOnlyFlagged, only holes whose gpGame->bHoleCompleted entry is
// 1.
int GameAnalysis_CountTotalGIRs(int nPlayer, u8 bOnlyFlagged) {
    int nCount = 0;
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i] && gPlayers[nPlayer].gir[i] &&
            (gpGame->bHoleCompleted[nPlayer][i] == 1 || !bOnlyFlagged)) {
            nCount++;
        }
    }
    return nCount;
}

// The longest run of the round's holes with gir set.
int GameAnalysis_CountStreakGIRs(int nPlayer) {
    int nRun;
    int nBest;
    int i;
    nBest = 0;
    nRun = 0;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i] && gPlayers[nPlayer].gir[i]) {
            nRun++;
        } else {
            if (nRun > nBest) {
                nBest = nRun;
            }
            nRun = 0;
        }
    }
    if (nRun > nBest) {
        nBest = nRun;
    }
    return nBest;
}

// The player's putts over the round's holes.
int GameAnalysis_CountTotalPutts(int nPlayer) {
    int nPutts = 0;
    int i;
    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            nPutts += gPlayers[nPlayer].putts[i];
        }
    }
    return nPutts;
}

// The wind's heading against the player's aim, by quarter: 2 within 45 degrees of the aim, 4 the
// next quarter round, 1 the opposite quarter, 3 the last; 0 when the wind is 6 or less.
int GameAnalysis_vGetPlayerWindDirection(int nPlayer) {
    f32 vWind[4];
    f32 fAim = gPlayers[nPlayer].direction;
    f32 fAngle;

    if (Wind_GetPhysicsWindVelocity(vWind) > 6.0f) {
        fAngle = atan2f(-vWind[0], vWind[2]) - fAim;
        while (fAngle < 0.0f) {
            fAngle += 2.0f * PI;
        }
        while (fAngle > 2.0f * PI) {
            fAngle -= 2.0f * PI;
        }
        if (fAngle >= 7.0f * PI / 4.0f || fAngle <= PI / 4.0f) {
            return 2;
        }
        if (fAngle >= PI / 4.0f && fAngle <= 3.0f * PI / 4.0f) {
            return 4;
        }
        if (fAngle >= 3.0f * PI / 4.0f && fAngle <= 5.0f * PI / 4.0f) {
            return 1;
        }
        if (fAngle >= 5.0f * PI / 4.0f && fAngle <= 7.0f * PI / 4.0f) {
            return 3;
        }
        return 0;
    }
    return 0;
}

// The slope of the ground under the ball across the player's aim, in whole degrees (+-90 when the
// ground's normal has no upward part); 0 with no ground or a normal not of length 1.
int GameAnalysis_GetSidehillLie(int nPlayer) {
    f32 vNormal[4];
    f32 vTurned[4];
    f32 fLength;
    f32 fAim;
    f32 fSin;
    f32 fCos;
    f32 fDegrees;
    f32 fEpsilon;

    if (!Ter_GetSupportingGroundNormal(Ter_GetTGD(), gPlayers[nPlayer].ball.vPos, vNormal)) {
        return 0;
    }
    fLength = LLMath_LengthSquared3(vNormal);
    if (fLength > 1.01f || fLength < 0.99f) {
        return 0;
    }
    fAim = gPlayers[nPlayer].direction;
    fSin = sinf(fAim);
    fCos = cosf(fAim);
    vec4flt_Copy3(vNormal, vTurned);
    Ball_RotatePair(&vTurned[2], &vTurned[0], fSin, fCos);
    fEpsilon = 0.000001f;
    if (vTurned[1] < fEpsilon && vTurned[1] > -fEpsilon) {
        if (vTurned[0] < 0.0f) {
            fDegrees = -90.0f;
        } else {
            fDegrees = 90.0f;
        }
    } else {
        fDegrees = atan2f(vTurned[0], vTurned[1]) * (180.0f / PI);
    }
    return (int)fDegrees;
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
