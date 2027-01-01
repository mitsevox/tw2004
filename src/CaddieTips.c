// CaddieTips.c: the caddie's tips as a swing starts (CTIP_ShowCaddieTip). Each trigger looks at one
// thing about the shot: the wind, the lie, the slope to the target, the rain, the hole's length, the
// club. The first time a player meets a trigger its full tip opens in a window; after that the caddie
// gives one of its short versions.

#include "game.h"
#include "game/save.h"

// Any shot but a putt in a wind over 6.
static u8 CTIP_CheckGeneralWindTrigger(int nPlayer) {
    if (gPlayers[nPlayer].nShotKind == SHOT_TYPE_PUTT_e) return 0;
    return Wind_GetPhysicsWindVelocity(NULL) > 6.0f;
}

// Any shot but a putt in a wind over 6 that blows against the aim: 135 to 225 degrees off it.
static u8 CTIP_CheckIntoWindTrigger(int nPlayer) {
    f32 plrAngle;
    f32 diff;
    f32 windDir[4];

    if (gPlayers[nPlayer].nShotKind == SHOT_TYPE_PUTT_e) return 0;
    if (Wind_GetPhysicsWindVelocity(NULL) > 6.0f) {
        plrAngle = gPlayers[nPlayer].fAim;
        Wind_GetPhysicsWindVelocity(windDir);
        diff = (f32)atan2(-windDir[0], windDir[2]) - plrAngle;
        while (diff < 0.0f) {
            diff += TWOPI;
        }
        while (diff > TWOPI) {
            diff -= TWOPI;
        }
        if (diff > PI * 0.75f && diff < PI * 1.25f) {
            return 1;
        }
        return 0;
    }
    return 0;
}

// Any shot but a putt in a wind over 6 that blows along the aim, 0 to 45 degrees off it on one side.
static u8 CTIP_CheckWithWindTrigger(int nPlayer) {
    f32 plrAngle;
    f32 diff;
    f32 windDir[4];

    if (gPlayers[nPlayer].nShotKind == SHOT_TYPE_PUTT_e) return 0;
    if (Wind_GetPhysicsWindVelocity(NULL) > 6.0f) {
        plrAngle = gPlayers[nPlayer].fAim;
        Wind_GetPhysicsWindVelocity(windDir);
        diff = (f32)atan2(-windDir[0], windDir[2]) - plrAngle;
        while (diff < 0.0f) {
            diff += TWOPI;
        }
        while (diff > TWOPI) {
            diff -= TWOPI;
        }
        // diff is 0..2 pi here, so the first test always passes
        if (diff > -PI / 4.0f && diff < PI / 4.0f) {
            return 1;
        }
        return 0;
    }
    return 0;
}

// The lie keeps less than 75% of the shot's power. At RECOVERY 100 that is the lie as it was drawn
// (fLieModifier), at 0 the best its surface can give, in between a mix of the two.
static u8 CTIP_CheckPenaltyLieTrigger(int nPlayer) {
    f32 fPower;
    f32 fSpread;

    fPower = 100.0f * (gSurfaceTypes[gPlayers[nPlayer].ball.nSurface].impactV +
                       0.01f * (gPlayers[nPlayer].ball.fLieModifier *
                                Golfer_GetAttribute(&gPlayers[nPlayer], ATTR_RECOVERY, ATTR_TOTAL)));
    fSpread = gSurfaceTypes[gPlayers[nPlayer].ball.nSurface].impactV_Modifier *
              (100.0f - Golfer_GetAttribute(&gPlayers[nPlayer], ATTR_RECOVERY, ATTR_TOTAL));
    return fPower + fSpread < 75.0f;
}

static u8 CTIP_CheckRoughLieTrigger(int nPlayer) {
    if (gPlayers[nPlayer].ball.nLie == LIE_ROUGH_HIGH_e || gPlayers[nPlayer].ball.nLie == LIE_ROUGH_e ||
        gPlayers[nPlayer].ball.nLie == LIE_THICK_ROUGH_e) {
        return 1;
    }
    return 0;
}

static u8 CTIP_CheckSandLieTrigger(int nPlayer) {
    if (gPlayers[nPlayer].ball.nLie == LIE_SAND_HIGH_e || gPlayers[nPlayer].ball.nLie == LIE_SAND_MEDIUM_e ||
        gPlayers[nPlayer].ball.nLie == LIE_SAND_DEEP_e) {
        return 1;
    }
    return 0;
}

// The target is more than 17 feet below the ball.
static u8 CTIP_CheckDownhillLieTrigger(int nPlayer) {
    f32 elevft = 3.0f * (gPlayers[nPlayer].vTargetCopy[1] - gPlayers[nPlayer].vBall[1]);

    return elevft < -17.0f;
}

// The target is more than 17 feet above the ball.
static u8 CTIP_CheckUphillLieTrigger(int nPlayer) {
    f32 elevft = 3.0f * (gPlayers[nPlayer].vTargetCopy[1] - gPlayers[nPlayer].vBall[1]);

    return elevft > 17.0f;
}

static u8 CTIP_CheckWeatherTrigger(int nPlayer) {
    return Weather_IsRaining() != 0;
}

// The first shot on a par 5 of 500 yards or more.
static u8 CTIP_LongDistanceTeeShotTrigger(int nPlayer) {
    s32 strokes = gPlayers[nPlayer].nStrokes[Game_CurHoleIndex()];
    int par = GM_GetCurrentHolePar();
    s32 holeyardage = GM_GetCurrentHoleTeeDistance(gSession.nTeeSet[nPlayer]);

    if (par == 5 && strokes == 0 && holeyardage >= 500) {
        return 1;
    }
    return 0;
}

// The first shot on a par 4 of 325 yards or less.
static u8 CTIP_MediumDistanceTeeShotTrigger(int nPlayer) {
    s32 strokes = gPlayers[nPlayer].nStrokes[Game_CurHoleIndex()];
    int par = GM_GetCurrentHolePar();
    s32 holeyardage = GM_GetCurrentHoleTeeDistance(gSession.nTeeSet[nPlayer]);

    if (par == 4 && strokes == 0 && holeyardage <= 325) {
        return 1;
    }
    return 0;
}

// The club hits this kind of shot farther than the pin is.
static u8 CTIP_SpinnaShotTrigger(int nPlayer) {
    f32 clubdistance = EXPERT_PlrClubDistance(nPlayer, gPlayers[nPlayer].nShotKind, gPlayers[nPlayer].nClub);
    f32 pindistance = GameAnalysis_GetCurrentDistanceToPin(nPlayer);

    return clubdistance > pindistance;
}

// The first shot on a par 4 of 425 yards or more.
static u8 CTIP_TeeSpinnaShotTrigger(int nPlayer) {
    s32 strokes = gPlayers[nPlayer].nStrokes[Game_CurHoleIndex()];
    int par = GM_GetCurrentHolePar();
    s32 holeyardage = GM_GetCurrentHoleTeeDistance(gSession.nTeeSet[nPlayer]);

    if (par == 4 && strokes == 0 && holeyardage >= 425) {
        return 1;
    }
    return 0;
}

// Never: its tip is not shown.
static u8 CTIP_CheckDisabledTrigger(int nPlayer) {
    return 0;
}

// The target is 25 to 33 yards away and within 3 feet of the ball's height.
static u8 CTIP_FlopShotTrigger(int nPlayer) {
    f32 targetHeight = 3.0f * (gPlayers[nPlayer].vTarget[1] - gPlayers[nPlayer].vBall[1]);

    if (gPlayers[nPlayer].fDistance >= 25.0f && gPlayers[nPlayer].fDistance <= 33.0f &&
        targetHeight >= -3.0f && targetHeight <= 3.0f) {
        return 1;
    }
    return 0;
}

// Shows nPlayer's caddie tips as a swing starts, one for every trigger that fires. None come up with the
// option off, in the demo, for a putt, without an active save profile, or while a player's controller is
// unplugged. Each full tip is given once per profile, and none once the player has turned them off
// (bCaddieTipsOff); the HUD and the target info are hidden while one is up.
void CTIP_ShowCaddieTip(int nPlayer) {
    u8 bTipShown;
    u8 bControllerIsPulled;
    int i;
    int j;
    int userID;
    int numtips;
    int randomnum;

    bControllerIsPulled = 0;
    if (gSession.uFlags & SESSION_DEMO_SETUP) {
        return;
    }
    if (!gSession.options.aOnOffOptions[GAMEOPTIONS_CADDIE_TIPS]) {
        return;
    }
    if (gPlayers[nPlayer].nShotKind == SHOT_TYPE_PUTT_e) {
        return;
    }
    userID = gPlayers[nPlayer].nIndex;
    bTipShown = 0;
    if (gpSaveData[userID].bActive != 1) {
        return;
    }
    for (i = 0; i < INPUT_NUM_PADS; i++) {
        for (j = 0; j < gSession.nNumPlayers; j++) {
            if (!Input_bDoesPadExist(i) && i == gSession.nController[j]) {
                bControllerIsPulled = 1;
            }
        }
    }
    if (bControllerIsPulled) {
        return;
    }
    if (CTIP_CheckGeneralWindTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_GENERAL_WIND]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_GENERAL_WIND);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_GENERAL_WIND] = 1;
        } else {
            numtips = 2;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_GENERAL_WIND);
        }
    }
    if (CTIP_CheckIntoWindTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_INTO_WIND]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_INTO_WIND);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_INTO_WIND] = 1;
        } else {
            numtips = 4;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_INTO_WIND);
        }
    }
    if (CTIP_CheckWithWindTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_WITH_WIND]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_WITH_WIND);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_WITH_WIND] = 1;
        } else {
            numtips = 2;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_WITH_WIND);
        }
    }
    if (CTIP_CheckPenaltyLieTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_PENALTY_LIE]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_PENALTY_LIE);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_PENALTY_LIE] = 1;
        } else {
            numtips = 3;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_PENALTY_LIE);
        }
    }
    if (CTIP_CheckRoughLieTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_ROUGH_LIE]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_ROUGH_LIE);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_ROUGH_LIE] = 1;
        } else {
            numtips = 2;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_ROUGH_LIE);
        }
    }
    if (CTIP_CheckSandLieTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_SAND_LIE]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_SAND_LIE);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_SAND_LIE] = 1;
        } else {
            numtips = 2;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_SAND_LIE);
        }
    }
    if (CTIP_CheckDownhillLieTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_DOWNHILL_LIE]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_DOWNHILL_LIE);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_DOWNHILL_LIE] = 1;
        } else {
            numtips = 2;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_DOWNHILL_LIE);
        }
    }
    if (CTIP_CheckUphillLieTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_UPHILL_LIE]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_UPHILL_LIE);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_UPHILL_LIE] = 1;
        } else {
            numtips = 2;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_UPHILL_LIE);
        }
    }
    if (CTIP_CheckWeatherTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_WEATHER]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_WEATHER);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_WEATHER] = 1;
        } else {
            numtips = 3;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_WEATHER);
        }
    }
    if (CTIP_LongDistanceTeeShotTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_LONG_TEE_SHOT]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_LONG_TEE_SHOT);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_LONG_TEE_SHOT] = 1;
        } else {
            numtips = 3;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_LONG_TEE_SHOT);
        }
    }
    if (CTIP_MediumDistanceTeeShotTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_MEDIUM_TEE_SHOT]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_MEDIUM_TEE_SHOT);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_MEDIUM_TEE_SHOT] = 1;
        } else {
            numtips = 1;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_MEDIUM_TEE_SHOT);
        }
    }
    if (CTIP_SpinnaShotTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_SPIN_SHOT]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_SPIN_SHOT);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_SPIN_SHOT] = 1;
        } else {
            numtips = 2;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_SPIN_SHOT);
        }
    }
    if (CTIP_TeeSpinnaShotTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_TEE_SPIN_SHOT]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_TEE_SPIN_SHOT);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_TEE_SPIN_SHOT] = 1;
        } else {
            numtips = 1;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_TEE_SPIN_SHOT);
        }
    }
    if (CTIP_CheckDisabledTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_DISABLED]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_DISABLED);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_DISABLED] = 1;
        } else {
            numtips = 1;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_DISABLED);
        }
    }
    if (CTIP_FlopShotTrigger(nPlayer)) {
        if (!gpSaveData[userID].bCaddieTipsOff && !gpSaveData[userID].aTipsSeen[CADDIETIP_FLOP_SHOT]) {
            GUI_ShowCaddieTipWindow(CADDIETIP_FULL, CADDIETIP_TEXT_FLOP_SHOT);
            bTipShown = 1;
            gpSaveData[userID].aTipsSeen[CADDIETIP_FLOP_SHOT] = 1;
        } else {
            numtips = 2;
            randomnum = Misc_RandFunc(RANDOM_GAME) % numtips;
            GUI_ShowCaddieTipWindow(CADDIETIP_SHORT, randomnum + CADDIETIP_TEXT_FLOP_SHOT);
        }
    }
    if (bTipShown) {
        GUI_ToggleUI(nPlayer, 0);
        GUI_ToggleTargetInfo(gPlayers[nPlayer].nUISlot, 0);
    }
}
