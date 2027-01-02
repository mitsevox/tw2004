// ai_brain.c: planning a shot. For a CPU also how its attributes change with its fortunes, the
// rehearsal that corrects its aim (AIBrain_Think), and the error its skill then puts on the shot.

#include "golfer.h"
#include "endian.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "frontend/fe.h"

// What AIBrain_CheckStats keeps a CPU's attributes within.
#define STAT_MIN      10
#define STAT_MAX      100
#define STAT_MAX_HIGH 110       // for power, IQ and aggression

static s32  gSimClub[NUM_PLAYER_SLOTS];        // the club each player's rehearsal started with
static Ball gSimBall;                          // the rehearsal's own ball
static f32  gSimBestAim[3];                    // the target that gave the smallest miss
static f32  gSimBestDist = 1e9f;               // that miss, squared
static u8   gSimClubTries[NUM_PLAYER_SLOTS];   // how many other clubs each player's rehearsal has tried
static u8   gbSimHaveResult;                   // a rehearsed ball has stopped in play
static u8   gbSimAborted;                      // the rehearsed ball hit an object

static void AIBrain_CheckStats(Player* pPlayer);
static void AIBrain_TargetChosen_Empty(int nPlayer);

// ---- a CPU's attributes for the shot ------------------------------------------------------------

// Sets a CPU's attribute modifiers for its next shot; in a lesson they are 0. The worse its hole goes
// the more points it gets: 25 for each penalty stroke in a row, else 10 once it is one stroke over
// par, or 20 for each stroke after that one. In the ladder player 1 eases off by 5 points for each
// hole it leads by, except in power. Otherwise each is random, -5 to 4. Aggression goes down where a
// bad hole makes the rest go up.
static void AIBrain_TweekStats(int nPlayer) {
    Player* Plr_p = &gPlayers[nPlayer];
    int     par;
    int     nHole;
    int     strokes;
    s8      nPenalties;

    if (GM_GetModeType() == GM_Lessons_mode) {
        Plr_p->modStats[ATTR_POWER] = 0;
        Plr_p->modStats[ATTR_IQ] = 0;
        Plr_p->modStats[ATTR_AGGRESSION] = 0;
        Plr_p->modStats[ATTR_BALL_STRIKING] = 0;
        Plr_p->modStats[ATTR_APPROACH] = 0;
        Plr_p->modStats[ATTR_PUTTING] = 0;
        Plr_p->modStats[ATTR_RECOVERY] = 0;
        Plr_p->modStats[ATTR_LUCK] = 0;
        return;
    }
    par = GM_GetCurrentHolePar();
    nHole = GM_GetCurrentHoleIndex();
    nPenalties = Plr_p->OBCount;
    strokes = Plr_p->strokes[nHole];
    if (nPenalties != 0) {
        Plr_p->modStats[ATTR_POWER] = nPenalties * 25;
        Plr_p->modStats[ATTR_IQ] = Plr_p->OBCount * 25;
        Plr_p->modStats[ATTR_AGGRESSION] = Plr_p->OBCount * -25;
        Plr_p->modStats[ATTR_BALL_STRIKING] = Plr_p->OBCount * 25;
        Plr_p->modStats[ATTR_APPROACH] = Plr_p->OBCount * 25;
        Plr_p->modStats[ATTR_PUTTING] = Plr_p->OBCount * 25;
        Plr_p->modStats[ATTR_RECOVERY] = Plr_p->OBCount * 25;
        Plr_p->modStats[ATTR_LUCK] = Plr_p->OBCount * 25;
    } else if (strokes >= par + 2) {
        int nOver = strokes - (par + 1);

        Plr_p->modStats[ATTR_POWER] = nOver * 20;
        Plr_p->modStats[ATTR_IQ] = nOver * 20;
        Plr_p->modStats[ATTR_AGGRESSION] = nOver * -20;
        Plr_p->modStats[ATTR_BALL_STRIKING] = nOver * 20;
        Plr_p->modStats[ATTR_APPROACH] = nOver * 20;
        Plr_p->modStats[ATTR_PUTTING] = nOver * 20;
        Plr_p->modStats[ATTR_RECOVERY] = nOver * 20;
        Plr_p->modStats[ATTR_LUCK] = nOver * 20;
    } else if (strokes >= par + 1) {
        Plr_p->modStats[ATTR_POWER] = 10;
        Plr_p->modStats[ATTR_IQ] = 10;
        Plr_p->modStats[ATTR_AGGRESSION] = -10;
        Plr_p->modStats[ATTR_BALL_STRIKING] = 10;
        Plr_p->modStats[ATTR_APPROACH] = 10;
        Plr_p->modStats[ATTR_PUTTING] = 10;
        Plr_p->modStats[ATTR_RECOVERY] = 10;
        Plr_p->modStats[ATTR_LUCK] = 10;
    } else if (GM_GetModeType() == GM_Laddered_mode) {
        int nLead = gPlayers[1].matchwins - gPlayers[0].matchwins;

        Plr_p->modStats[ATTR_POWER] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        if (nLead > 0) {
            Plr_p->modStats[ATTR_IQ] = nLead * -5;
            Plr_p->modStats[ATTR_AGGRESSION] = nLead * -5;
            Plr_p->modStats[ATTR_BALL_STRIKING] = nLead * -5;
            Plr_p->modStats[ATTR_APPROACH] = nLead * -5;
            Plr_p->modStats[ATTR_PUTTING] = nLead * -5;
            Plr_p->modStats[ATTR_RECOVERY] = nLead * -5;
            Plr_p->modStats[ATTR_LUCK] = nLead * -5;
        } else {
            Plr_p->modStats[ATTR_IQ] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
            Plr_p->modStats[ATTR_AGGRESSION] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
            Plr_p->modStats[ATTR_BALL_STRIKING] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
            Plr_p->modStats[ATTR_APPROACH] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
            Plr_p->modStats[ATTR_PUTTING] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
            Plr_p->modStats[ATTR_RECOVERY] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
            Plr_p->modStats[ATTR_LUCK] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        }
    } else {
        Plr_p->modStats[ATTR_POWER] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        Plr_p->modStats[ATTR_IQ] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        Plr_p->modStats[ATTR_AGGRESSION] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        Plr_p->modStats[ATTR_BALL_STRIKING] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        Plr_p->modStats[ATTR_APPROACH] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        Plr_p->modStats[ATTR_PUTTING] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        Plr_p->modStats[ATTR_RECOVERY] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        Plr_p->modStats[ATTR_LUCK] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
    }
    AIBrain_CheckStats(Plr_p);
}

// Keeps an attribute, modifier and all, between STAT_MIN and nMax by changing the modifier.
#define CLAMP_STAT(pPlayer, stat, nMax)                                               \
    if (PLR_GetStat(pPlayer, stat, ATTR_TOTAL) > (nMax)) {                            \
        (pPlayer)->modStats[stat] = (nMax) - PLR_GetStat(pPlayer, stat, ATTR_BASE);   \
    } else if (PLR_GetStat(pPlayer, stat, ATTR_TOTAL) < STAT_MIN) {                   \
        (pPlayer)->modStats[stat] = STAT_MIN - PLR_GetStat(pPlayer, stat, ATTR_BASE); \
    }

// Keeps a CPU's attributes in range once their modifiers have changed. Luck is left alone.
static void AIBrain_CheckStats(Player* pPlayer) {
    CLAMP_STAT(pPlayer, ATTR_POWER, STAT_MAX_HIGH);
    CLAMP_STAT(pPlayer, ATTR_IQ, STAT_MAX_HIGH);
    CLAMP_STAT(pPlayer, ATTR_AGGRESSION, STAT_MAX_HIGH);
    CLAMP_STAT(pPlayer, ATTR_BALL_STRIKING, STAT_MAX);
    CLAMP_STAT(pPlayer, ATTR_APPROACH, STAT_MAX);
    CLAMP_STAT(pPlayer, ATTR_PUTTING, STAT_MAX);
    CLAMP_STAT(pPlayer, ATTR_RECOVERY, STAT_MAX);
}

// ---- planning the shot --------------------------------------------------------------------------

// Plans a player's next shot: a CPU's attributes, the target, the rest of the shot (AIBrain_SetupShot),
// a fresh rehearsal, and the roll for a lucky shot. With updateAnimation the character takes up the
// club and the kind of shot.
void AIBrain_InitialSetup(int nPlayer, u8 updateAnimation) {
    if (PLR_IsAIPlayer(nPlayer)) {
        AIBrain_TweekStats(nPlayer);
    }
    AI_ChooseTarget(nPlayer);
    if (PLR_IsAIPlayer(nPlayer)) {
        AIBrain_TargetChosen_Empty(nPlayer);
    }
    AIBrain_SetupShot(nPlayer, updateAnimation);
    gPlayers[nPlayer].nRehearseState = REHEARSE_RESET;
    gPlayers[nPlayer].perfect = EXPERT_Perfect(nPlayer);
}

// Works out the shot to the player's target: the aim, a club for each kind of shot, then the kind for
// the distance, its club, the stance, the power, and the directions of the club face and the swing. A
// CPU takes a club that reaches, and one longer when the target is less than 30 yards above or below
// its ball.
void AIBrain_SetupShot(int nPlayer, u8 updateAnimation) {
    Player* pPlayer = &gPlayers[nPlayer];
    int     i;
    f32     fRise;
    f32     fDist;

    pPlayer->direction = EXPERT_Aim(nPlayer);
    for (i = 0; i < SHOT_TYPES_MAX_e; i++) {
        pPlayer->type = i;
        pPlayer->preferredClub[(u32)i] =
            EXPERT_ChooseClub(nPlayer, pPlayer->type, pPlayer->targetDistance, 0);
    }
    pPlayer->type = EXPERT_ChooseShotType(nPlayer, pPlayer->targetDistance);
    pPlayer->savedShotType = pPlayer->type;
    if (PLR_IsAIPlayer(nPlayer)) {
        fRise = gPlayers[nPlayer].targetPos[1] - gPlayers[nPlayer].Pos[1];
    } else {
        fRise = 0.0f;
    }
    fDist = pPlayer->targetDistance;
    if (PLR_IsAIPlayer(nPlayer)) {
        pPlayer->club = EXPERT_ChooseClub(nPlayer, pPlayer->type, fDist, 1);
        if (fRise < -30.0f) {
            // well downhill: no extra club
        } else if (fRise < 30.0f) {
            EXPERT_ClubUp(nPlayer, &pPlayer->club, 1);
        }
    } else {
        pPlayer->club = EXPERT_ChooseClub(nPlayer, pPlayer->type, fDist, 0);
    }
    EXPERT_AdjustTargetForClub(nPlayer);
    if (!PLR_IsAIPlayer(nPlayer)) {
        LLMath_CopyVec(pPlayer->targetPos, pPlayer->originalTargetPos);
        AICore_SetTarget(nPlayer, pPlayer->targetPos);
    }
    pPlayer->stance = EXPERT_ChooseStance(nPlayer);
    pPlayer->strength = EXPERT_ChooseStrength(nPlayer);
    EXPERT_SetClubDirection(nPlayer, pPlayer->clubDirection);
    EXPERT_SetStrokeDirection(nPlayer, pPlayer->strokeDirection);
    if (updateAnimation) {
        Character_SelectGameClub(gPlayers[nPlayer].pCharacterAnim, gPlayers[nPlayer].club);
        Character_SelectGameShotType(gPlayers[nPlayer].pCharacterAnim, gPlayers[nPlayer].type);
    }
}

// Empty. AIBrain_InitialSetup calls it once a CPU has its target.
static void AIBrain_TargetChosen_Empty(int nPlayer) {
}

// ---- rehearsing the shot ------------------------------------------------------------------------
// A CPU tries its shot out before it swings: a copy of the ball is hit and run through the real
// physics, without luck, a fifth of a second of its flight a frame. The target moves against the miss
// and the next ball goes, until one stops close enough to where the CPU wants it.

// Gives a CPU n more points of each attribute its modifiers cover but luck; it loses n of aggression.
#define BUMP_STATS(pPlayer, n)                      \
    (pPlayer)->modStats[ATTR_POWER] += (n);         \
    (pPlayer)->modStats[ATTR_IQ] += (n);            \
    (pPlayer)->modStats[ATTR_AGGRESSION] -= (n);    \
    (pPlayer)->modStats[ATTR_BALL_STRIKING] += (n); \
    (pPlayer)->modStats[ATTR_APPROACH] += (n);      \
    (pPlayer)->modStats[ATTR_PUTTING] += (n);       \
    (pPlayer)->modStats[ATTR_RECOVERY] += (n);

// A simulated ball hit an object: the rehearsal gives the ball up.
void AIBrain_HandleCollision(void) {
    gbSimAborted = 1;
}

// One frame of a player's rehearsal. Returns whether it is finished: a ball stopped within the
// tolerance (fToleranceSq, squared) of the target first chosen, or, told to finish (REHEARSE_FINISH),
// it took the best target so far. With bHalfSpeed the ball goes a tenth of a second a frame.
// pOutDist2, if given, gets the squared miss on the frame a ball stops in play, else 1e10.
//
// A ball that hits an object sends the CPU back to its best target. With none yet, it gains 5 points
// and turns its aim, or moves its target, as its shot shape says. One that ends out of bounds also
// gains it 5 points.
u8 AIBrain_Think(int nPlayer, f32* pOutDist2, u8 bHalfSpeed, f32 fToleranceSq) {
    Player* pPlayer = &gPlayers[nPlayer];
    u8      bDone = 0;
    f32     fPower;
    f32     fDX;
    f32     fDZ;
    f32     fDist2;
    int     nState;
    s8      nTries;

    if (pOutDist2 != NULL) {
        *pOutDist2 = 1e10f;
    }

    switch (pPlayer->nRehearseState) {
    case REHEARSE_RESET:
        gbSimHaveResult = 0;
        gSimBestDist = 1e9f;
        gbSimAborted = 0;
        gSimClubTries[nPlayer] = 0;
        gSimClub[nPlayer] = gPlayers[nPlayer].club;
        pPlayer->nRehearseState = REHEARSE_LAUNCH;
        break;

    case REHEARSE_LAUNCH:
        Mem_cpy(&gSimBall, &pPlayer->ball, sizeof(gSimBall));
        fPower = pPlayer->strength * EXPERT_StrengthMultiplier(nPlayer);
        if (fPower > 1.5f) {
            fPower = 1.5f;
        }
        Physics_SetSimulating(1);
        // Always with the normal stance, whatever the shot's is.
        Physics_ShotImpact(&gSimBall, pPlayer->club, pPlayer->type, fPower, pPlayer->direction, STANCE_NORMAL,
                           pPlayer->clubDirection, pPlayer->strokeDirection);
        Physics_SetSimulating(0);
        pPlayer->nRehearseState = REHEARSE_FLIGHT;
        break;

    case REHEARSE_FLIGHT:
        gbSimAborted = 0;
        Physics_SetSimulating(1);
        if (bHalfSpeed) {
            Physics_TimedSimulation(&gSimBall, 0.1f, 1.0f);
        } else {
            Physics_TimedSimulation(&gSimBall, 0.2f, 1.0f);
        }
        Physics_SetSimulating(0);
        if (gbSimAborted) {
            if (gbSimHaveResult) {
                pPlayer->targetPos[0] = gSimBestAim[0];
                pPlayer->targetPos[2] = gSimBestAim[2];
                pPlayer->nRehearseState = REHEARSE_LAUNCH;
                break;
            }
            BUMP_STATS(pPlayer, 5);
            AIBrain_CheckStats(pPlayer);
            switch (pPlayer->shape) {
            case AI_SHOT_SHAPE_NORMAL:
                break;
            case AI_SHOT_SHAPE_FADE:
                AI_NudgeAim(nPlayer, DEG(-1.0f));
                break;
            case AI_SHOT_SHAPE_DRAW:
                AI_NudgeAim(nPlayer, DEG(1.0f));
                break;
            case AI_SHOT_SHAPE_HI:
                AI_NudgeDistance(nPlayer, -5.0f);
                break;
            case AI_SHOT_SHAPE_LOW:
                AI_NudgeDistance(nPlayer, 5.0f);
                break;
            case AI_SHOT_SHAPE_SLICE:
                AI_NudgeAim(nPlayer, DEG(-2.0f));
                break;
            case AI_SHOT_SHAPE_HOOK:
                AI_NudgeAim(nPlayer, DEG(2.0f));
                break;
            }
            AIBrain_SetupShot(nPlayer, 0);
            pPlayer->nRehearseState = REHEARSE_LAUNCH;
            break;
        }
        nState = gSimBall.nState;
        if (nState == PHYSICS_BALLSTATE_BallFlying_e) {
            break;
        }
        if (nState == PHYSICS_BALLSTATE_BallRollingAndSlipping_e
            || nState == PHYSICS_BALLSTATE_BallPureRolling_e) {
            break;
        }
        if (nState != PHYSICS_BALLSTATE_BallOutOfBounds_e) {
            fDX = gSimBall.vPos[0] - pPlayer->originalTargetPos[0];
            fDZ = gSimBall.vPos[2] - pPlayer->originalTargetPos[2];
            fDist2 = fDX * fDX + fDZ * fDZ;
            if (pOutDist2 != NULL) {
                *pOutDist2 = fDist2;
            }
            gbSimHaveResult = 1;
            if (fDist2 < gSimBestDist) {
                gSimBestAim[0] = pPlayer->targetPos[0];
                gSimBestDist = fDist2;
                gSimBestAim[2] = pPlayer->targetPos[2];
            }
            if (fDist2 > fToleranceSq) {
                pPlayer->targetPos[0] = pPlayer->targetPos[0] - 0.45f * fDX;
                pPlayer->targetPos[2] = pPlayer->targetPos[2] - 0.45f * fDZ;
            } else {
                pPlayer->nRehearseState = REHEARSE_DONE;
                bDone = 1;
            }
            AICore_SetTarget(nPlayer, pPlayer->targetPos);
            AIBrain_SetupShot(nPlayer, 0);
        } else {
            // Until a ball has stopped in play: one club longer than the first, one shorter, two longer
            // and so on. AIBrain_SetupShot below then picks the club again, so the swap never lasts.
            if (!gbSimHaveResult) {
                gSimClubTries[nPlayer]++;
                nTries = gSimClubTries[nPlayer];
                gPlayers[nPlayer].club = gSimClub[nPlayer];
                if (nTries % 2 != 0) {
                    EXPERT_ClubUp(nPlayer, &pPlayer->club, (nTries + 1) / 2);
                } else {
                    EXPERT_ClubDown(nPlayer, &pPlayer->club, (nTries + 1) / 2);
                }
            }
            BUMP_STATS(pPlayer, 5);
            AICore_SetTarget(nPlayer, pPlayer->targetPos);
            AIBrain_SetupShot(nPlayer, 0);
        }
        if (!bDone) {
            pPlayer->nRehearseState = REHEARSE_LAUNCH;
        }
        break;

    case REHEARSE_FINISH:
        // With no ball stopped in play yet, 25 more points and a target chosen again.
        if (gbSimHaveResult) {
            pPlayer->targetPos[0] = gSimBestAim[0];
            pPlayer->targetPos[2] = gSimBestAim[2];
            AICore_SetTarget(nPlayer, pPlayer->targetPos);
            pPlayer->nRehearseState = REHEARSE_DONE;
            bDone = 1;
        } else {
            BUMP_STATS(pPlayer, 25);
            AIBrain_CheckStats(pPlayer);
            AI_ChooseTarget(nPlayer);
        }
        AIBrain_SetupShot(nPlayer, 0);
        break;

    case REHEARSE_DONE:
        return 1;
    }
    return bDone;
}

// Spoils a CPU's planned shot as its skill deserves. The aim and the distance are off by up to a limit
// for the attribute the shot depends on, times how far that attribute is from 100, and if the CPU may
// spin the ball its spin follows the errors. A lucky shot, a shot of under a yard and a putt of under
// 1.5 yards are left alone.
void AIBrain_ScrewItUp(int nPlayer) {
    Player* Plr_p = &gPlayers[nPlayer];
    f32 fCos;
    f32 fMissing;               // the points the attribute is short of 100
    f32 fAngleError;
    f32 fDistError;             // in percent of the distance, as are its two limits
    f32 accuracy;
    f32 maxAngleError;
    f32 maxDistError;           // } each limits an error of its own; the two are added
    f32 fMaxDistError2;         // }
    f32 fSin;
    f32 fRand;
    s8 nSpin;
    int statType;

    Plr_p->swing.fForwardSpin = 0.0f;
    Plr_p->swing.fSideSpin = 0.0f;
    if (Plr_p->targetDistance < 1.0f) {
        return;
    }
    if (Plr_p->perfect) {
        return;
    }

    statType = EXPERT_AccuracyType(nPlayer, Plr_p->club, Plr_p->ball.nLie, Plr_p->type);
    if (statType == ATTR_PUTTING) {
        accuracy = (f32)PLR_GetStat(Plr_p, ATTR_PUTTING, ATTR_TOTAL);
        nSpin = 0;
        maxAngleError = DEG(8.0f);
        maxDistError = 20.0f;
        fMaxDistError2 = 10.0f;
        if (Plr_p->targetDistance < 1.5f) {
            return;
        }
        if (Plr_p->targetDistance < 5.0f) {
            maxAngleError *= 0.5f;
        }
    } else if (statType == ATTR_RECOVERY) {
        accuracy = (f32)PLR_GetStat(Plr_p, ATTR_RECOVERY, ATTR_TOTAL);
        nSpin = PLR_GetStat(Plr_p, ATTR_SPIN, ATTR_TOTAL);
        if (Plr_p->targetDistance > 200.0f) {
            maxAngleError = DEG(2.5f);
            maxDistError = 6.25f;
            fMaxDistError2 = 2.5f;
        } else if (Plr_p->targetDistance > 100.0f) {
            maxAngleError = DEG(5.0f);
            maxDistError = 12.5f;
            fMaxDistError2 = 5.0f;
        } else {
            maxAngleError = DEG(10.0f);
            maxDistError = 25.0f;
            fMaxDistError2 = 10.0f;
        }
    } else if (statType == ATTR_BALL_STRIKING) {
        accuracy = (f32)PLR_GetStat(Plr_p, ATTR_BALL_STRIKING, ATTR_TOTAL);
        nSpin = PLR_GetStat(Plr_p, ATTR_SPIN, ATTR_TOTAL);
        maxAngleError = DEG(2.75f);
        maxDistError = 4.5f;
        fMaxDistError2 = 1.0f;
        if (Plr_p->targetDistance < 150.0f) {
            maxAngleError *= 2.0f;
            fMaxDistError2 *= 2.0f;
        }
    } else {
        accuracy = (f32)PLR_GetStat(Plr_p, ATTR_APPROACH, ATTR_TOTAL);
        nSpin = PLR_GetStat(Plr_p, ATTR_SPIN, ATTR_TOTAL);
        if (Plr_p->targetDistance > 100.0f) {
            maxAngleError = DEG(3.75f);
            maxDistError = 7.5f;
            fMaxDistError2 = 5.25f;
        } else if (Plr_p->targetDistance > 50.0f) {
            maxAngleError = DEG(4.25f);
            maxDistError = 8.5f;
            fMaxDistError2 = 7.0f * 0.85f;
        } else {
            maxAngleError = DEG(5.0f);
            maxDistError = 10.0f;
            fMaxDistError2 = 7.0f;
        }
        // Now and then a good golfer makes a bad approach.
        if (accuracy > 80.0f) {
            if (Misc_RandFunc(RANDOM_GAME) % 20 == 0) {
                maxAngleError *= 4.0f;
                maxDistError *= 4.0f;
                fMaxDistError2 *= 4.0f;
                accuracy *= 0.25f;
            } else if (Misc_RandFunc(RANDOM_GAME) % 10 == 0) {
                maxAngleError *= 2.0f;
                maxDistError *= 2.0f;
                fMaxDistError2 *= 2.0f;
                accuracy *= 0.5f;
            }
        } else if (accuracy > 60.0f) {
            if (Misc_RandFunc(RANDOM_GAME) % 20 == 0) {
                maxAngleError *= 2.0f;
                maxDistError *= 2.0f;
                fMaxDistError2 *= 2.0f;
                accuracy *= 0.5f;
            }
        }
    }

    if (accuracy > 98.0f) {
        accuracy = 98.0f;
    }
    if (accuracy < 100.0f) {
        f32 fDX;
        f32 fDZ;

        if (accuracy < 15.0f) {
            accuracy = 15.0f;
        }

        // The aim is off to either side, by a quarter of a degree at the least.
        fRand = Misc_RandFuncf(RANDOM_GAME);
        fMissing = 100.0f - accuracy;
        fAngleError = maxAngleError * (fMissing * fRand) / 100.0f;
        if (fAngleError < DEG(0.25f)) {
            fAngleError += DEG(0.25f);
        }
        if (Misc_RandFunc(RANDOM_GAME) & 1) {
            fAngleError *= -1.0f;
        }
        Plr_p->direction += fAngleError;
        if (Plr_p->direction < -PI) {
            Plr_p->direction += TWOPI;
        } else if (Plr_p->direction > PI) {
            Plr_p->direction -= TWOPI;
        }
        fSin = sinf(Plr_p->direction);
        fCos = cosf(Plr_p->direction);

        // A full swing on a par 4 or 5 comes up short; any other shot is as likely to go long.
        fRand = Misc_RandFuncf(RANDOM_GAME);
        fDistError = maxDistError * (fMissing * fRand) / 100.0f;
        fRand = Misc_RandFuncf(RANDOM_GAME);
        fDistError += fMaxDistError2 * (fMissing * fRand) / 100.0f;
        if ((Plr_p->type == SHOT_TYPE_DRIVE_e && GM_GetCurrentHolePar() != 3)
            || (Misc_RandFunc(RANDOM_GAME) & 1)) {
            fDistError *= -1.0f;
        }
        Plr_p->targetDistance = Plr_p->targetDistance * ((100.0f + fDistError) / 100.0f);
        fDX = Plr_p->targetDistance * -fSin;
        fDZ = Plr_p->targetDistance * fCos;
        Plr_p->targetPos[0] = Plr_p->Pos[0] + fDX;
        Plr_p->targetPos[2] = Plr_p->Pos[2] + fDZ;
        AICore_SetTarget(nPlayer, Plr_p->targetPos);
        Plr_p->strength = EXPERT_ChooseStrength(nPlayer);

        // Backspin for a short ball, forward spin for a long one, and side spin against the aim's error.
        if (nSpin != 0 && Lessons_AllowCPUSpin()) {
            f32 fScale = SW_GetSpinScale(nSpin);

            Plr_p->swing.fForwardSpin = fDistError / maxDistError;
            Plr_p->swing.fForwardSpin *= fScale;
            Plr_p->swing.fSideSpin = fAngleError / maxAngleError;
            Plr_p->swing.fSideSpin *= fScale;
            Plr_p->swing.fSideSpin *= -1.0f;
            if (Plr_p->swing.fForwardSpin > 1.0f) {
                Plr_p->swing.fForwardSpin = 1.0f;
            } else if (Plr_p->swing.fForwardSpin < -1.0f) {
                Plr_p->swing.fForwardSpin = 1.0f;
            }
            if (Plr_p->swing.fSideSpin > 1.0f) {
                Plr_p->swing.fSideSpin = 1.0f;
            } else if (Plr_p->swing.fSideSpin < -1.0f) {
                Plr_p->swing.fSideSpin = 1.0f;
            }
        }
    }
}

// The index of the hole being played in the round, 0 to 17.
int GM_GetCurrentHoleIndex(void) {
    return gpGame->nCurHole;
}
