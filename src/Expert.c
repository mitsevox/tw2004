// Expert.c: planning a shot: which clubs suit a shot kind and how far each reaches, the kind, club,
// stance, power and aim for a target, and the odds of a lucky (perfect) shot.

#include "golfer.h"
#include "ball.h"
#include "game.h"
#include "engine.h"

// The clubs each shot kind may be played with. Kinds 6 and 7 are full swings that nothing picks.
static u8 gClubsForShotType[SHOT_TYPES_MAX_e][CLUB_MAX_e] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},     // putt
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0},     // drive
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0},     // chip
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0},     // pitch
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0},     // punch
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0},     // flop
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0},
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0},
};
// How far a golfer with no POWER hits each club, in yards.
static f32 gClubMinDist[CLUB_MAX_e] = {
    245.0f, 245.0f, 245.0f, 245.0f, 245.0f, 245.0f, 225.0f, 205.0f, 190.0f, 185.0f, 180.0f, 175.0f, 170.0f,
    165.0f, 160.0f, 150.0f, 140.0f, 130.0f, 120.0f, 100.0f, 95.0f,  90.0f,  85.0f,  80.0f,  75.0f,  10.0f,
};
// The yards each point of POWER over 100 adds.
static f32 gClubDistPerPower[CLUB_MAX_e] = {
    6.0f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f, 5.0f, 4.0f, 4.0f, 3.0f, 3.0f, 3.0f, 2.0f,
    2.0f, 2.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
};

#define LUCK_ODDS_WORST 12      // at the start of a round
#define LUCK_ODDS_BEST  9

// Each player's odds of a lucky shot, "1 in n", before EXPERT_Perfect's adjustments.
static s8 gLuckOdds[NUM_PLAYER_SLOTS] = {
    LUCK_ODDS_WORST, LUCK_ODDS_WORST, LUCK_ODDS_WORST, LUCK_ODDS_WORST, LUCK_ODDS_WORST,
};

static void EXPERT_ResetAllBlingBling(void);

// The attribute a shot's accuracy depends on: PUTTING with the putter, RECOVERY from a bad lie, BALL
// STRIKING for a full swing with a wood or a long iron on a par 3, else APPROACH.
int EXPERT_AccuracyType(int nPlayer, int club, int lie, int type) {
    if (club == CLUB_PUTTER_e) {
        return ATTR_PUTTING;
    }
    if (lie == LIE_SAND_DEEP_e || lie == LIE_WATER_e || lie == LIE_CARTPATH_e || lie == LIE_ROUGH_HIGH_e
        || lie == LIE_ROUGH_e || lie == LIE_SAND_HIGH_e || lie == LIE_SAND_MEDIUM_e) {
        return ATTR_RECOVERY;
    }
    if (type == SHOT_TYPE_DRIVE_e && club < CLUB_5IRON_e && GM_GetCurrentHolePar() == 3) {
        return ATTR_BALL_STRIKING;
    }
    return ATTR_APPROACH;
}

// Whether the player can play this kind of shot with this club: the kind must allow it and the club
// must be in the bag (an empty bag counts as full). A CPU plays no wood out of sand. Four of the
// target games go by the kind alone.
u8 EXPERT_ClubAvailable(int nPlayer, int club, int type) {
    Player* pPlayer = &gPlayers[nPlayer];

    if (GM_GetModeType() == GM_SkillZoneTimed_mode || GM_GetModeType() == GM_SkillZoneCapture_mode
        || GM_GetModeType() == GM_SkillZoneTarget_mode
        || GM_GetModeType() == GM_SkillZoneTargetToTarget_mode) {
        return gClubsForShotType[type][club];
    }
    if (Controller_IsCPU(pPlayer->nController)) {
        if ((pPlayer->ball.nLie == LIE_SAND_HIGH_e || pPlayer->ball.nLie == LIE_SAND_MEDIUM_e
             || pPlayer->ball.nLie == LIE_SAND_DEEP_e)
            && club < CLUB_1IRON_e) {
            return 0;
        }
    }
    if (gPlayers[nPlayer].golfer.uBagMask != 0) {
        u32 uBagMask = gPlayers[nPlayer].golfer.uBagMask;

        return gClubsForShotType[type][club] && ((1 << club) & uBagMask);
    }
    return gClubsForShotType[type][club];
}

// Changes *club to one howMany clubs longer, or the next longer one the player can use for the shot
// kind. It stays as it is with none, and for the putter.
void EXPERT_ClubUp(int nPlayer, s32* club, int howMany) {
    int tempClub;
    u8 found;

    if (howMany == 0 || *club == CLUB_PUTTER_e || *club < howMany) return;
    tempClub = *club - howMany;
    found = EXPERT_ClubAvailable(nPlayer, tempClub, gPlayers[nPlayer].nShotKind);
    while (tempClub > 0 && !found) {
        tempClub--;
        found = EXPERT_ClubAvailable(nPlayer, tempClub, gPlayers[nPlayer].nShotKind);
    }
    if (found) {
        *club = tempClub;
    }
}

// As EXPERT_ClubUp, toward the shorter clubs. It never reaches the putter.
void EXPERT_ClubDown(int nPlayer, s32* club, int howMany) {
    int tempClub;
    u8 found;

    if (howMany == 0 || *club == CLUB_PUTTER_e || *club > CLUB_PUTTER_e - 1 - howMany) return;
    tempClub = *club + howMany;
    found = EXPERT_ClubAvailable(nPlayer, tempClub, gPlayers[nPlayer].nShotKind);
    while (tempClub < CLUB_PUTTER_e - 1 && !found) {
        tempClub++;
        found = EXPERT_ClubAvailable(nPlayer, tempClub, gPlayers[nPlayer].nShotKind);
    }
    if (found) {
        *club = tempClub;
    }
}

// The longest club the player can use for this kind of shot; with none, the longest in the bag, or
// the putter from an empty bag.
int EXPERT_FindAnyClub(int nPlayer, int type) {
    int i = 0;

    do {
        if (EXPERT_ClubAvailable(nPlayer, i, type)) break;
        i++;
    } while (i < CLUB_MAX_e);
    if (i == CLUB_MAX_e) {
        int j;

        for (j = 0; j < CLUB_MAX_e; j++) {
            if ((1 << j) & gPlayers[nPlayer].golfer.uBagMask) return j;
        }
        i = CLUB_PUTTER_e;
    }
    return i;
}

// The aim angle from the ball to the target, -PI..PI: 0 is +z, positive turns left.
f32 EXPERT_Aim(int nPlayer) {
    f32 x = gPlayers[nPlayer].vTarget[0] - gPlayers[nPlayer].vBall[0];
    f32 z = gPlayers[nPlayer].vTarget[2] - gPlayers[nPlayer].vBall[2];
    f32 angle = atan2(-x, z);

    if (angle > PI) {
        angle -= 2 * PI;
    } else if (angle < -PI) {
        angle += 2 * PI;
    }
    return angle;
}

// Whether the ground this many yards from the ball toward the pin is green. Always with the ball
// right at the pin.
u8 EXPERT_IsPointOnGreen(int nPlayer, f32 distance) {
    u8 return_value = 0;
    int nPinSet = Game_CurrentPinSet();
    TGD_TerrainInfo* pTerrainGameData = Ter_GetTGD();
    f32 vec[4];
    f32 tempf;
    TGD_MaterialInfo* material;

    vec[0] = pTerrainGameData->pin[nPinSet].x - gPlayers[nPlayer].ball.vPos[0];
    vec[1] = 0.0f;
    vec[2] = pTerrainGameData->pin[nPinSet].z - gPlayers[nPlayer].ball.vPos[2];
    vec[3] = 0.0f;
    if (0.0f == vec[0] && 0.0f == vec[2]) {
        return 1;
    }
    LLMath_Normalize(vec, vec);
    vec[0] = gPlayers[nPlayer].ball.vPos[0] + vec[0] * distance;
    vec[2] = gPlayers[nPlayer].ball.vPos[2] + vec[2] * distance;
    tempf = Ter_GetHighestGroundHeight(pTerrainGameData, vec);
    if (tempf != TER_NO_GROUND) {
        vec[1] = 10.0f + tempf;
        material = Ter_GetSupportingGroundMaterial(pTerrainGameData, vec);
        if (material->nClass == SURFCLASS_GREEN_e) {
            return_value = 1;
        }
    }
    return return_value;
}

// Whether the player can chip: not out of sand.
u8 EXPERT_IsChipShotAvailable(int nPlayer) {
    Player* pPlayer = &gPlayers[nPlayer];

    if (pPlayer->ball.nLie == LIE_SAND_HIGH_e || pPlayer->ball.nLie == LIE_SAND_MEDIUM_e
        || pPlayer->ball.nLie == LIE_SAND_DEEP_e) return 0;
    return 1;
}

// The kind of shot for a distance in yards (more out of a bad lie): a putt on the green or within 1.5
// yards of it, a chip from near it, a pitch when a wedge in the bag is enough, else a full swing. A
// lesson can set the kind.
int EXPERT_ChooseShotType(int nPlayer, f32 distance) {
    int nLessonType = Lessons_GetShotKind();

    switch (nLessonType) {
    case SHOT_TYPES_MAX_e: {
        int return_value = SHOT_TYPE_DRIVE_e;
        Player* pPlayer = &gPlayers[nPlayer];

        distance /= Physics_GetLiePowerPercentage(&pPlayer->ball);
        if (pPlayer->ball.nLie == LIE_GREEN_e || EXPERT_IsPointOnGreen(nPlayer, 1.5f)) {
            return_value = SHOT_TYPE_PUTT_e;
        } else if ((pPlayer->golfer.uBagMask & (1 << CLUB_SANDWEDGE_e)) && distance < 15.0f
                   && EXPERT_IsPointOnGreen(nPlayer, 5.0f) && EXPERT_IsChipShotAvailable(nPlayer)) {
            return_value = SHOT_TYPE_CHIP_e;
        } else if ((pPlayer->golfer.uBagMask & (1 << CLUB_LOBWEDGE_e)) && distance < 20.0f) {
            return_value = SHOT_TYPE_PITCH_e;
        } else if ((pPlayer->golfer.uBagMask & (1 << CLUB_SANDWEDGE_e)) && distance < 35.0f) {
            return_value = SHOT_TYPE_PITCH_e;
        } else if ((pPlayer->golfer.uBagMask & (1 << CLUB_APPROACHWEDGE_e)) && distance < 50.0f) {
            return_value = SHOT_TYPE_PITCH_e;
        } else if ((pPlayer->golfer.uBagMask & (1 << CLUB_PITCHINGWEDGE_e)) && distance < 65.0f) {
            return_value = SHOT_TYPE_PITCH_e;
        }
        return return_value;
    }
    }
    return nLessonType;
}

// How far the player hits this club with this kind of shot, in yards: 30 for a chip, 60 for a putt,
// else the club's distance, which the golfer's POWER changes for the full swings and the punch.
f32 EXPERT_PlrClubDistance(int nPlayer, int type, int club) {
    f32 return_value;

    if (type == SHOT_TYPE_CHIP_e) {
        return_value = 30.0f;
    } else if (type == SHOT_TYPE_PUTT_e) {
        return_value = 60.0f;
    } else {
        Player* pPlayer = &gPlayers[nPlayer];

        return_value = Physics_EstimateShotDistance100(type, club);
        if (type == SHOT_TYPE_DRIVE_e || type == SHOT_TYPE_UNUSED2_e || type == SHOT_TYPE_PUNCH_e
            || type == SHOT_TYPE_UNUSED1_e) {
            f32 power = (f32)Golfer_GetAttribute(pPlayer, ATTR_POWER, ATTR_TOTAL);

            if (power < 100.0f) {
                f32 diff = return_value - gClubDistPerPower[club] - gClubMinDist[club];

                return_value = gClubMinDist[club] + diff * power / 100.0f;
            } else if (power > 100.0f) {
                return_value = (power - 100.0f) * gClubDistPerPower[club] + return_value;
            }
        }
    }
    return return_value;
}

// The club for this kind of shot and a distance in yards: the one whose distance is closest to it, or,
// with longest, the closest of those that reach it. It is the putter for a putt and the sand wedge
// for a chip, and a lesson can set it. In speed golf and for a CPU a bad lie counts as more distance.
int EXPERT_ChooseClub(int nPlayer, int type, f32 distance, u8 longest) {
    Player* pPlayer;
    int return_value;
    int i;
    f32 closest;
    f32 check;

    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_PEBBLE_18)
        && gPlayers[nPlayer].ball.nLie == LIE_TEE_e) {
        return CLUB_DRIVER3_e;
    }
    return_value = Lessons_GetClub(nPlayer);
    if (return_value != CLUB_MAX_e) {
        return return_value;
    }
    closest = longest ? 0.0f : 10000.0f;
    pPlayer = &gPlayers[nPlayer];
    if (type == SHOT_TYPE_PUTT_e) {
        return_value = CLUB_PUTTER_e;
    } else if (type == SHOT_TYPE_CHIP_e) {
        return_value = CLUB_SANDWEDGE_e;
        if (!EXPERT_ClubAvailable(nPlayer, CLUB_SANDWEDGE_e, type)) {
            return_value = EXPERT_FindAnyClub(nPlayer, type);
        }
    } else {
        return_value = EXPERT_FindAnyClub(nPlayer, type);
        if (GM_GetModeType() == GM_SpeedGolfMatch_mode || GM_GetModeType() == GM_SpeedGolfPoints_mode
            || GM_GetModeType() == GM_SpeedGolf_mode || Controller_IsCPU(pPlayer->nController)) {
            distance /= Physics_GetLiePowerPercentage(&pPlayer->ball);
        }
        for (i = 0; i < CLUB_MAX_e; i++) {
            if (i == CLUB_PUTTER_e) continue;
            if (!EXPERT_ClubAvailable(nPlayer, i, type)) continue;
            if (longest) {
                check = distance / EXPERT_PlrClubDistance(nPlayer, type, i);
                if (check > 1.0f) continue;
                if (check == 1.0f) {
                    return_value = i;
                    break;
                }
                if (check > closest) {
                    closest = check;
                    return_value = i;
                }
            } else {
                check = EXPERT_PlrClubDistance(nPlayer, type, i) / distance;
                if (check > 1.0f) {
                    if (check - 1.0f < closest) {
                        closest = check - 1.0f;
                        return_value = i;
                    }
                } else if (check == 1.0f) {
                    return_value = i;
                    break;
                } else if (1.0f - check < closest) {
                    closest = 1.0f - check;
                    return_value = i;
                }
            }
        }
    }
    return return_value;
}

// The stance (the shot's trajectory) for the player's shot shape: high, low, or normal for the rest.
int EXPERT_ChooseStance(int nPlayer) {
    Player* pPlayer = &gPlayers[nPlayer];
    int return_value;

    if (pPlayer->shape == AI_SHOT_SHAPE_HI) {
        return_value = STANCE_HIGH;
    } else if (pPlayer->shape == AI_SHOT_SHAPE_LOW) {
        return_value = STANCE_LOW;
    } else {
        return_value = STANCE_NORMAL;
    }
    return return_value;
}

// The power that reaches the target with the player's club: for a full swing, the share of the club's
// distance.
f32 EXPERT_ChooseStrength(int nPlayer) {
    Player* pPlayer = &gPlayers[nPlayer];

    if (pPlayer->nShotKind == SHOT_TYPE_PUTT_e) {
        return Physics_EstimatePuttPower(pPlayer->fDistance);
    }
    if (pPlayer->nShotKind == SHOT_TYPE_CHIP_e) {
        return Physics_EstimateShotPower(pPlayer->fDistance, &pPlayer->ball, SHOT_TYPE_CHIP_e,
                                         pPlayer->nClub);
    }
    return pPlayer->fDistance / EXPERT_PlrClubDistance(nPlayer, pPlayer->nShotKind, pPlayer->nClub);
}

// What the golfer's POWER multiplies the shot's power by: how far this player hits the club over how
// far the club goes, for the full swings and the punch; 1 for the rest.
f32 EXPERT_StrengthMultiplier(int nPlayer) {
    Player* pPlayer = &gPlayers[nPlayer];
    f32 fClubDistance;

    if (pPlayer->nShotKind == SHOT_TYPE_DRIVE_e || pPlayer->nShotKind == SHOT_TYPE_UNUSED2_e
        || pPlayer->nShotKind == SHOT_TYPE_PUNCH_e || pPlayer->nShotKind == SHOT_TYPE_UNUSED1_e) {
        fClubDistance = Physics_EstimateShotDistance100(pPlayer->nShotKind, pPlayer->nClub);
        return EXPERT_PlrClubDistance(nPlayer, pPlayer->nShotKind, pPlayer->nClub) / fClubDistance;
    }
    return 1.0f;
}

// The clubface direction of a planned shot (Player.clubDirection): square, (0, 0, 1).
void EXPERT_SetClubDirection(int nPlayer, f32* normal) {
    normal[0] = 0.0f;
    normal[1] = 0.0f;
    normal[2] = 1.0f;
    normal[3] = 0.0f;
}

// The swing path direction, a unit vector, for the player's shot shape (a lesson can set the shape): a
// little to the side for a fade or a draw, twice that for a slice or a hook, else straight.
void EXPERT_SetAIStrokeDirection(int nPlayer, f32* vec) {
    Player* pPlayer = &gPlayers[nPlayer];
    int nLessonShape = Lessons_GetShape(nPlayer);

    if (nLessonShape != AI_SHOT_SHAPE_MAX) {
        pPlayer->shape = nLessonShape;
    }
    vec[0] = 0.0f;
    vec[1] = 0.0f;
    vec[2] = 1.0f;
    vec[3] = 0.0f;
    if (pPlayer->shape == AI_SHOT_SHAPE_NORMAL) {
        vec[0] = 0.0f;
        vec[1] = 0.0f;
        vec[2] = 1.0f;
        vec[3] = 0.0f;
    } else if (pPlayer->shape == AI_SHOT_SHAPE_FADE) {
        vec[0] = 0.02f;
        vec[1] = 0.0f;
        vec[2] = 0.98f;
        vec[3] = 0.0f;
    } else if (pPlayer->shape == AI_SHOT_SHAPE_DRAW) {
        vec[0] = -0.02f;
        vec[1] = 0.0f;
        vec[2] = 0.98f;
        vec[3] = 0.0f;
    } else if (pPlayer->shape == AI_SHOT_SHAPE_SLICE) {
        vec[0] = 0.04f;
        vec[1] = 0.0f;
        vec[2] = 0.96f;
        vec[3] = 0.0f;
    } else if (pPlayer->shape == AI_SHOT_SHAPE_HOOK) {
        vec[0] = -0.04f;
        vec[1] = 0.0f;
        vec[2] = 0.96f;
        vec[3] = 0.0f;
    }
    LLMath_Normalize(vec, vec);
}

// The swing path direction of a planned shot (Player.strokeDirection): a CPU's has its shot shape, a
// human's is straight.
void EXPERT_SetStrokeDirection(int nPlayer, f32* normal) {
    Player* pPlayer = &gPlayers[nPlayer];

    if (Controller_IsCPU(pPlayer->nController)) {
        EXPERT_SetAIStrokeDirection(nPlayer, normal);
    } else {
        normal[0] = 0.0f;
        normal[1] = 0.0f;
        normal[2] = 1.0f;
        normal[3] = 0.0f;
    }
}

// Targets the pin, keeping the shot shape and originalTargetPos.
void EXPERT_ResetTargetToTargetLocation(int nPlayer) {
    Player* pPlayer = &gPlayers[nPlayer];
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    int nPinSet = Game_CurrentPinSet();

    pPlayer->vTarget[0] = pCourse->pin[nPinSet].x;
    pPlayer->vTarget[2] = pCourse->pin[nPinSet].z;
    AICore_SetTarget(nPlayer, pPlayer->vTarget);
}

// Moves the target along the aim to the club's distance. A target out of reach always comes in to it;
// a nearer one goes out to it only for a human, and not for the putter or a chip.
void EXPERT_AdjustTargetForClub(int nPlayer) {
    Player* pPlayer = &gPlayers[nPlayer];
    f32 distance = EXPERT_PlrClubDistance(nPlayer, pPlayer->nShotKind, pPlayer->nClub);
    f32 sinp;
    f32 cosp;
    f32 fDX;
    f32 fDZ;

    if (pPlayer->fDistance > distance) {
        sinp = sinf(pPlayer->fAim);
        cosp = cosf(pPlayer->fAim);
        fDZ = distance * cosp;
        fDX = distance * -sinp;
        pPlayer->vTarget[0] = pPlayer->vBall[0] + fDX;
        pPlayer->vTarget[2] = pPlayer->vBall[2] + fDZ;
        AICore_SetTarget(nPlayer, pPlayer->vTarget);
    } else if (pPlayer->fDistance < distance) {
        if (Controller_IsCPU(pPlayer->nController)) return;
        if (pPlayer->nClub == CLUB_PUTTER_e) return;
        if (pPlayer->nShotKind == SHOT_TYPE_CHIP_e) return;
        sinp = sinf(pPlayer->fAim);
        cosp = cosf(pPlayer->fAim);
        fDZ = distance * cosp;
        fDX = distance * -sinp;
        pPlayer->vTarget[0] = pPlayer->vBall[0] + fDX;
        pPlayer->vTarget[2] = pPlayer->vBall[2] + fDZ;
        AICore_SetTarget(nPlayer, pPlayer->vTarget);
    }
}

// Sets up a round: everyone's lucky-shot odds at their worst.
void EXPERT_Init(void) {
    EXPERT_ResetAllBlingBling();
}

static void EXPERT_ResetAllBlingBling(void) {
    int i;

    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        EXPERT_ResetBlingBling((u8)i);
    }
}

// Puts a player's lucky-shot odds back to their worst, as after a lucky shot.
void EXPERT_ResetBlingBling(int nPlayer) {
    gLuckOdds[nPlayer] = LUCK_ODDS_WORST;
}

// After each hole: everyone's lucky-shot odds get one better, down to 1 in LUCK_ODDS_BEST.
void EXPERT_UpdateBlingBling(void) {
    int i;

    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        if (gLuckOdds[i] > LUCK_ODDS_BEST) {
            gLuckOdds[i]--;
        }
    }
}

// Rolls whether the player's next shot is the lucky, perfect one (Player.perfect). The shot must be
// from off the green, and be on a par 3, be a pitch, or lie on the fairway within 250 yards of the
// pin. The odds are 1 in gLuckOdds; that number halves in a ladder match that player 0 is losing by
// five or more holes, or on the hole-in-one prize's hole, and the golfer's LUCK takes up to 55% off
// it. A CPU never gets a lucky shot, except in most lessons, where it always does; nor does anyone
// in split screen. A putt never qualifies, from any lie.
u8 EXPERT_Perfect(int nPlayer) {
    u8 bLucky = 0;
    u32 uOdds;
    u32 uRoll;

    if (Lessons_IsLucky(nPlayer)) {
        return 1;
    }
    if (Player_IsCPU(nPlayer) || gSession.nSplitScreen) {
        return 0;
    }
    uOdds = gLuckOdds[nPlayer];
    if (GM_GetModeType() == GM_Laddered_mode && gPlayers[1].nHolesWon - gPlayers[0].nHolesWon > 4) {
        uOdds >>= 1;
    } else if (HoleContest_IsHoleInOneHole()) {
        uOdds >>= 1;
    }
    if (nPlayer >= PLR_1_e && nPlayer <= PLR_4_e) {
        int nLuck = Golfer_GetAttribute(&gPlayers[nPlayer], ATTR_LUCK, ATTR_TOTAL);

        nLuck = nLuck < 0 ? 0 : (nLuck > 110 ? 110 : nLuck);
        uOdds -= uOdds * (nLuck >> 1) / 100;
        if (uOdds < 1) {
            uOdds = 1;
        }
    }
    uRoll = Misc_RandFunc(RANDOM_GAME) % uOdds;
    if (gPlayers[nPlayer].ball.nLie != LIE_GREEN_e && gPlayers[nPlayer].nShotKind != SHOT_TYPE_PUTT_e
        && !gSession.nSplitScreen) {
        Game_CurrentPinSet();
        Ter_GetTGD();
        if (GM_GetCurrentHolePar() == 3) {
            bLucky = 1;
        } else if (gPlayers[nPlayer].nShotKind == SHOT_TYPE_PITCH_e) {
            bLucky = 1;
        } else if ((gPlayers[nPlayer].ball.nLie == LIE_FAIRWAY_e
                    || gPlayers[nPlayer].ball.nLie == LIE_FAIRWAY_TIGHT_e)
                   && GameAnalysis_GetCurrentDistanceToPin(nPlayer) < 250.0f) {
            bLucky = 1;
        }
    }
    if (bLucky && uRoll != 0) {
        bLucky = 0;
    }
    return bLucky;
}
