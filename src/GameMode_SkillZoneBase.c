// GameMode_SkillZoneBase.c: what the target games (modes 13..17) share: the list of targets on the hole,
// aiming at them, each player's counts for the hole and the shot, the random shot multiplier, the
// drive line and the commentary.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/earnings.h"
#include "core/gameaudio.h"

// What a target's points are scaled by on the course's first three holes, nearest target first.
f32 gSkillZoneHole0TargetScale[13] = {
    1.0f, 1.0f, 1.3f, 1.1f, 1.0f, 1.1f, 1.2f, 1.3f, 1.3f, 1.4f, 1.4f, 1.3f, 1.0f,
};
f32 gSkillZoneHole1TargetScale[15] = {
    1.0f, 1.0f, 1.2f, 1.1f, 1.3f, 1.1f, 1.4f, 1.2f, 1.1f, 1.0f, 1.0f, 1.0f, 1.2f, 1.4f, 1.3f,
};
f32 gSkillZoneHole2TargetScale[15] = {
    1.1f, 1.1f, 1.0f, 1.0f, 1.0f, 1.1f, 1.2f, 1.3f, 1.0f, 1.3f, 1.4f, 1.4f, 1.3f, 1.0f, 1.0f,
};

f32 gSkillZoneCups[SKILLZONE_MAX_TARGETS][4];   // the targets' positions (w = 1)
s8  gSkillZoneNumCups;

static u8 GameModeSkillZoneBase_FirstShot(int PlayerID);

int GameModeSkillZoneBase_GetCupCount(void) {
    return gSkillZoneNumCups;
}

void GameModeSkillZoneBase_GetCupPosition(int iGreenIndex, f32* xPosition) {
    LLMath_CopyVec(gSkillZoneCups[iGreenIndex], xPosition);
}

// In a target game every pin position that loads with the hole is a target.
void GameModeSkillZoneBase_AddCup(f32 x, f32 y, f32 z) {
    gSkillZoneCups[gSkillZoneNumCups][0] = x;
    gSkillZoneCups[gSkillZoneNumCups][1] = y;
    gSkillZoneCups[gSkillZoneNumCups][2] = z;
    gSkillZoneCups[gSkillZoneNumCups][3] = 1.0f;
    gSkillZoneNumCups++;
}

// Puts the targets in order, the one nearest player 0's tee first.
void GameModeSkillZoneBase_SortCupsByDistanceFromTee(void) {
    f32 xTemp[4];
    int i;
    int j;
    f32* pTeePos = &Ter_GetTGD()->tee[gSession.nTeeSet[0]].x;
    for (i = 0; i < gSkillZoneNumCups - 1; i++) {
        for (j = i + 1; j < gSkillZoneNumCups; j++) {
            if (LLMath_DistanceBetween3(gSkillZoneCups[i], pTeePos)
                > LLMath_DistanceBetween3(gSkillZoneCups[j], pTeePos)) {
                LLMath_CopyVec(gSkillZoneCups[i], xTemp);
                LLMath_CopyVec(gSkillZoneCups[j], gSkillZoneCups[i]);
                LLMath_CopyVec(xTemp, gSkillZoneCups[j]);
            }
        }
    }
}

// Picks the target a player aims at, one past the last being the first. The hole's pin and flag move
// to it.
void GameModeSkillZoneBase_SetCup(int PlayerID, s8 cupID) {
    TCharacter* pFlagModel;
    gPlayers[PlayerID].currentCup = cupID % gSkillZoneNumCups;
    LLMath_CopyVec(gSkillZoneCups[gPlayers[PlayerID].currentCup], &Ter_GetTGD()->pin[0].x);
    pFlagModel = SkeletalObject_FindObject(SKELETALOBJECT_FLAG);
    if (pFlagModel != NULL) {
        Character_SetPosition(pFlagModel, gSkillZoneCups[gPlayers[PlayerID].currentCup], 1);
    }
}

// Picks a target and turns the golfer to it, ready for a new shot.
void GameModeSkillZoneBase_SetCup_AlignGolfer(int PlayerID, s8 cupID) {
    GameModeSkillZoneBase_SetCup(PlayerID, cupID);
    AI_DefaultTarget(PlayerID);
    AIBrain_SetupShot(PlayerID, 1);
    Character_AlignShotWithTarget(PlayerID, 1, 1);
    CharacterState_ResetSKAState(gPlayers[PlayerID].pCharacterAnim);
    CharacterState_SetSKAState(gPlayers[PlayerID].pCharacterAnim, CHARANIM_ADDRESS);
    GUI_UpdateShotUIData();
}

u8 GameModeSkillZoneBase_PickPrevTarget(int PlayerID) {
    if (gPlayers[PlayerID].currentCup == 0) {
        GameModeSkillZoneBase_SetCup(PlayerID, gSkillZoneNumCups - 1);
    } else {
        GameModeSkillZoneBase_SetCup(PlayerID, gPlayers[PlayerID].currentCup - 1);
    }
    return 1;
}

u8 GameModeSkillZoneBase_PickTarget(int PlayerID) {
    GameModeSkillZoneBase_SetCup(PlayerID, gPlayers[PlayerID].currentCup + 1);
    return 1;
}

// The target nearest the player's ball.
s8 GameModeSkillZoneBase_GetGreenIndexHit(int PlayerID) {
    f32* pBallPos = gPlayers[PlayerID].ball.vPos;
    s8 i;
    s8 bestCup = 0;
    f32 bestDist = LLMath_DistanceBetween3(gSkillZoneCups[0], pBallPos);
    for (i = 1; i < gSkillZoneNumCups; i++) {
        f32 cupDist = LLMath_DistanceBetween3(gSkillZoneCups[i], pBallPos);
        if (cupDist < bestDist) {
            bestDist = cupDist;
            bestCup = i;
        }
    }
    return bestCup;
}

// The target nearest the point the player aims at.
int GameModeSkillZoneBase_GetGreenTargetted(int PlayerID) {
    f32* pTargetPos = gPlayers[PlayerID].targetPos;
    int i;
    int bestCup = 0;
    f32 bestDist = LLMath_DistanceBetween3(gSkillZoneCups[0], pTargetPos);
    for (i = 1; i < gSkillZoneNumCups; i++) {
        f32 cupDist = LLMath_DistanceBetween3(gSkillZoneCups[i], pTargetPos);
        if (cupDist < bestDist) {
            bestDist = cupDist;
            bestCup = i;
        }
    }
    return bestCup;
}

// The HUD's clock has run out. Of the target games only the timed one has it.
void GameModeSkillZoneBase_TimerOut(void) {
    if (GM_GetModeType() == GM_SkillZoneTimed_mode) {
        GameModeSkillZoneTimed_TimerOut();
    }
}

// The HUD's shot clock has run out. Of the target games only modes 14 and 15 have one.
void GameModeSkillZoneBase_ShotClockOut(void) {
    if (GM_GetModeType() == GM_SkillZoneCapture_mode) {
        GameModeSkillZoneCapture_ShotClockOut();
    }
    if (GM_GetModeType() == GM_SkillZoneHorse_mode) {
        GameModeSkillZoneHorse_ShotClockOut();
    }
}

// Which ring of a target a surface is, counted out from the bullseye. Targets have three, four or five
// parts.
SZ_BullsEyeColors_t GameModeSkillZoneBase_GetBullsEyeColor(s32 surfaceID) {
    switch (surfaceID) {
    case SURFACE_TARGET3_BULLSEYE: return SKILLZONE_RING_BULLSEYE;
    case SURFACE_TARGET3_RING_1: return SKILLZONE_RING_1;
    case SURFACE_TARGET3_RING_2: return SKILLZONE_RING_2;
    case SURFACE_TARGET4_BULLSEYE: return SKILLZONE_RING_BULLSEYE;
    case SURFACE_TARGET4_RING_1: return SKILLZONE_RING_1;
    case SURFACE_TARGET4_RING_2: return SKILLZONE_RING_2;
    case SURFACE_TARGET4_RING_3: return SKILLZONE_RING_3;
    case SURFACE_TARGET5_BULLSEYE: return SKILLZONE_RING_BULLSEYE;
    case SURFACE_TARGET5_RING_1: return SKILLZONE_RING_1;
    case SURFACE_TARGET5_RING_2: return SKILLZONE_RING_2;
    case SURFACE_TARGET5_RING_3: return SKILLZONE_RING_3;
    case SURFACE_TARGET5_RING_4: return SKILLZONE_RING_4;
    default: return SKILLZONE_RING_NONE;
    }
}

// Every player starts the hole with nothing scored, aimed at the nearest target.
void GameModeSkillZoneBase_ClearPerHoleData(void) {
    int i;
    int j;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        Player* pPlayer = PLAYER(i);
        pPlayer->ballsHit = 0;
        pPlayer->bonusBallsHit = 0;
        pPlayer->ballsEarned = 0;
        pPlayer->targetsHit = 0;
        pPlayer->totalTargetsHit = 0;
        pPlayer->bonusTimeEarned = 0;
        pPlayer->totalMoney = 0;
        pPlayer->longestDrive = 0;
        pPlayer->bullsEyes = 0;
        pPlayer->horseLetters = 0;
        pPlayer->bestStreak = 0;
        pPlayer->currentStreak = 0;
        pPlayer->targetsStolen = 0;
        pPlayer->lastbonuscounter = 0;
        pPlayer->timerOut = 0;
        pPlayer->allTargetsHit = 0;
        for (j = 0; j < SKILLZONE_MAX_TARGETS; j++) {
            pPlayer->greensHit[j] = 0;
        }
        GameModeSkillZoneBase_SetCup(i, 0);
    }
    GameModeSkillZoneBase_ClearPerShotData();
}

void GameModeSkillZoneBase_ClearPerShotData(void) {
    int i;
    int j;
    for (i = 0; i < gNumPlayersSetUp; i++) {
        PLAYER(i)->collisionCount = 0;
        PLAYER(i)->shotmultiplier = 1;
        PLAYER(i)->currentshotcash = 0;
        for (j = 0; j < MAX_SHOT_SURFACES; j++) {
            PLAYER(i)->collision[j] = 0;
        }
    }
}

// How many different targets the player has hit.
s32 GameModeSkillZoneBase_CountGreensHit(int PlayerID) {
    int i;
    s32 greens = 0;
    for (i = 0; i < SKILLZONE_MAX_TARGETS; i++) {
        if (gPlayers[PlayerID].greensHit[i] != 0) {
            greens++;
        }
    }
    return greens;
}

// Gives the coming shot a chance of a multiplier of 2, 3 or 5: about one shot in five gets one, but
// never the player's first. After 10 shots in a row without one the next is certain to.
void GameModeSkillZoneBase_SetupBonusBall(int PlayerID) {
    s32 commentID = -1;
    s32 bonusball;
    if (!GameModeSkillZoneBase_FirstShot(PlayerID)) {
        if (gPlayers[PlayerID].lastbonuscounter >= 10) {
            bonusball = Misc_RandFunc(RANDOM_GAME) % 20;
        } else {
            bonusball = Misc_RandFunc(RANDOM_GAME) % 100;
        }
        if (bonusball <= 5) {
            gPlayers[PlayerID].shotmultiplier = 5;
        } else if (bonusball <= 10) {
            gPlayers[PlayerID].shotmultiplier = 3;
        } else if (bonusball <= 20) {
            gPlayers[PlayerID].shotmultiplier = 2;
        }
    }
    if (gPlayers[PlayerID].shotmultiplier > 1) {
        gPlayers[PlayerID].lastbonuscounter = 0;
    } else {
        gPlayers[PlayerID].lastbonuscounter++;
    }
    if (gPlayers[PlayerID].shotmultiplier > 1) {
        Gaud_MultiplierBonus();
        switch (gPlayers[PlayerID].shotmultiplier) {
        case 2:
            commentID = 0x3A;
            break;
        case 3:
            commentID = 0x3B;
            break;
        case 4:
            break;
        case 5:
            commentID = 0x3D;
            break;
        }
    }
    if (commentID != -1) {
        GameModeSkillZoneBase_PlayComment((u16)commentID, COMMENT_PLAY_NEXT);
    }
}

// Whether the player has yet to take a shot. Only modes 13 and 16 ask: 13 counts the shots taken, 16 the
// balls left.
static u8 GameModeSkillZoneBase_FirstShot(int PlayerID) {
    if (GM_GetModeType() == GM_SkillZoneTarget_mode) {
        if (gPlayers[PlayerID].ballsHit == SKILLZONETARGET_NUM_BALLS) {
            return 1;
        }
    } else if (GM_GetModeType() == GM_SkillZoneTargetToTarget_mode) {
        if (gPlayers[PlayerID].ballsHit == SKILLZONETARGETTOTARGET_NUM_BALLS) {
            return 1;
        }
    } else if (gPlayers[PlayerID].ballsHit == 0) {
        return 1;
    }
    return 0;
}

// What the last shot earned, for the HUD. The all-targets prize and, in mode 13, a target's first hit are
// back to 0 once paid. Mode 14 gives the last claim's points. Mode 15's shots earn points too, but this
// gives 0 for them.
s32 GameModeSkillZoneBase_GetShotEarned(s32 PlayerID) {
    if (GM_GetModeType() == GM_SkillZoneTimed_mode) {
        return GameModeSkillZoneTimed_GetShotEarned(PlayerID);
    }
    if (GM_GetModeType() == GM_SkillZoneCapture_mode) {
        return GameModeSkillZoneCapture_GetShotEarned(PlayerID);
    }
    if (GM_GetModeType() == GM_SkillZoneTarget_mode) {
        return GameModeSkillZoneTarget_GetShotEarned(PlayerID);
    }
    if (GM_GetModeType() == GM_SkillZoneTargetToTarget_mode) {
        return GameModeSkillZoneTargetToTarget_GetShotEarned(PlayerID);
    }
    return 0;
}

// The seconds the last shot earned; a target's first hit is back to 0 once its time is added. 0 outside
// mode 13.
s32 GameModeSkillZoneBase_GetTimeEarned(s32 PlayerID) {
    if (GM_GetModeType() == GM_SkillZoneTimed_mode) {
        return GameModeSkillZoneTimed_GetTimeEarned(PlayerID);
    }
    return 0;
}

// The multiplier from the bonus objects the ball has hit; 0 outside modes 13 and 16.
s32 GameModeSkillZoneBase_GetDriveMultiplier(s32 PlayerID) {
    if (GM_GetModeType() == GM_SkillZoneTimed_mode) {
        return GameModeSkillZoneTimed_GetDriveMultiplier(PlayerID);
    }
    if (GM_GetModeType() == GM_SkillZoneTarget_mode) {
        return GameModeSkillZoneTarget_GetDriveMultiplier(PlayerID);
    }
    return 0;
}

// The extra balls the last shot earned; 0 outside mode 17.
s32 GameModeSkillZoneBase_GetExtraBallsEarned(s32 PlayerID) {
    if (GM_GetModeType() == GM_SkillZoneTargetToTarget_mode) {
        return GameModeSkillZoneTargetToTarget_GetExtraBallsEarned(PlayerID);
    }
    return 0;
}

// The prize for hitting every target, from the prize table; only modes 13, 16 and 17 have one.
s32 GameModeSkillZoneBase_GetHitAllTargetsBonus(void) {
    int i;
    for (i = 0; i < NUM_MINI_PRIZES; i++) {
        if (gEarningsTable.aMini[i].nId == MINI_PRIZE_ALL_TARGETS) {
            if (GM_GetModeType() == GM_SkillZoneTimed_mode) {
                return gEarningsTable.aMini[i].nTimedPoints;
            }
            if (GM_GetModeType() == GM_SkillZoneTarget_mode) {
                return gEarningsTable.aMini[i].nTargetPoints;
            }
            if (GM_GetModeType() == GM_SkillZoneTargetToTarget_mode) {
                return gEarningsTable.aMini[i].nTargetToTargetPoints;
            }
        }
    }
    return 0;
}

// Plays a line of the target games' commentary, unless one is already playing.
void GameModeSkillZoneBase_StartComment(s32 commentID) {
    GameModeSkillZoneBase_PlayComment((commentID & 0xFFFF), COMMENT_PLAY_IF_IDLE);
}

// Modes 13, 16 and 17 call these two once a shot is scored.
void GameModeSkillZoneBase_PostShotAwards1_Empty(int nPlayer) {
}

void GameModeSkillZoneBase_PostShotAwards2_Empty(int nPlayer) {
}

// A target's points on the current hole: some targets are worth up to 1.4 times as much as others.
s32 GameModeSkillZoneBase_ScaleTargetPoints(s32 nPoints, int nTarget) {
    if (Game_GetCurHoleNum() == 0) {
        return nPoints * gSkillZoneHole0TargetScale[nTarget];
    }
    if (Game_GetCurHoleNum() == 1) {
        return nPoints * gSkillZoneHole1TargetScale[nTarget];
    }
    if (Game_GetCurHoleNum() == 2) {
        return nPoints * gSkillZoneHole2TargetScale[nTarget];
    }
    return nPoints;
}

// Whether a shot of fLength yards reaches the drive line, which depends on the player's tees. A shot
// that does never counts as hitting a target.
u8 GameModeSkillZoneBase_IsLongDrive(int nPlayer, f32 fLength) {
    switch (gSession.nTeeSet[nPlayer]) {
    case 0:
        if (fLength >= 313.0f) {
            return 1;
        }
        break;
    case 1:
        if (fLength >= 300.0f) {
            return 1;
        }
        break;
    case 2:
    case 3:
        if (fLength >= 293.0f) {
            return 1;
        }
        break;
    }
    return 0;
}

// Which of the hole's five bonus objects has this actor id; 4 for any other object too.
s32 GameModeSkillZoneBase_GetBonusIndex(s32 nActorId) {
    if (Game_GetCurHoleNum() == 0) {
        switch (nActorId) {
        case 0xD7: return 0;
        case 0xD5: return 1;
        case 0xD4: return 2;
        case 0xD6: return 3;
        case 0xD8: return 4;
        }
    } else if (Game_GetCurHoleNum() == 1) {
        switch (nActorId) {
        case 0x3B: return 0;
        case 0x3C: return 1;
        case 0x3D: return 2;
        case 0x3E: return 3;
        case 0x3F: return 4;
        }
    } else if (Game_GetCurHoleNum() == 2) {
        switch (nActorId) {
        case 24: return 0;
        case 25: return 1;
        case 26: return 2;
        case 27: return 3;
        case 28: return 4;
        }
    }
    return 4;
}

void GameModeSkillZoneBase_PlayComment(s32 commentID, TCommentPlayMode mode) {
    Gaud_StartComment(7, commentID, mode);
}
