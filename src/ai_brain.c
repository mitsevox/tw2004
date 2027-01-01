// ai_brain.c: planning a shot: a CPU golfer's attribute modifiers, the target, club, shot kind and
// power (Shot_Plan, Shot_Prepare), the rehearsal that corrects a CPU's aim (AI_RehearseShot) and
// the error its skill puts on the target (AI_ApplyError).

#include "golfer.h"
#include "endian.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "frontend/fe.h"

static void Golfer_ClampModifiers(Player* pPlayer);
static void fn_8002B020_OnTargetChosen(int nPlayer);

// ---- per-shot modifiers (CPU only) ------------------------------------------------------------

// Set a CPU golfer's attribute modifiers for the shot it is about to play; game mode 11 zeroes
// them. A per-player level gives +25 a level; otherwise the worse its hole is going the better it
// gets (+10 at one over, +20 per stroke beyond); in game mode 4, while player 1 leads player 0 in
// holes won, every modifier but power (random) drops 5 per hole of the lead; otherwise every
// modifier is a random -5..+4. Aggression moves the other way in the level and over-par cases.
static void AI_SetShotModifiers(int nPlayer) {
    Player* p = &gPlayers[nPlayer];
    int     nPar, nHole, nStrokes;
    s8      nLevel;
    if (GM_GetModeType() == GM_Lessons_mode) {
        p->modStats[ATTR_POWER]         = 0;
        p->modStats[ATTR_IQ]            = 0;
        p->modStats[ATTR_AGGRESSION]    = 0;
        p->modStats[ATTR_BALL_STRIKING] = 0;
        p->modStats[ATTR_APPROACH]      = 0;
        p->modStats[ATTR_PUTTING]       = 0;
        p->modStats[ATTR_RECOVERY]      = 0;
        p->modStats[ATTR_LUCK]          = 0;
        return;
    }
    nPar     = GM_GetCurrentHolePar();
    nHole    = Game_CurHoleIndex();
    nLevel   = p->OBCount;
    nStrokes = p->strokes[nHole];
    if (nLevel != 0) {
        p->modStats[ATTR_POWER]         = nLevel * 25;
        p->modStats[ATTR_IQ]            = p->OBCount * 25;
        p->modStats[ATTR_AGGRESSION]    = p->OBCount * -25;
        p->modStats[ATTR_BALL_STRIKING] = p->OBCount * 25;
        p->modStats[ATTR_APPROACH]      = p->OBCount * 25;
        p->modStats[ATTR_PUTTING]       = p->OBCount * 25;
        p->modStats[ATTR_RECOVERY]      = p->OBCount * 25;
        p->modStats[ATTR_LUCK]          = p->OBCount * 25;
    } else if (nStrokes >= nPar + 2) {
        int n = nStrokes - (nPar + 1);
        p->modStats[ATTR_POWER]         = n * 20;
        p->modStats[ATTR_IQ]            = n * 20;
        p->modStats[ATTR_AGGRESSION]    = n * -20;
        p->modStats[ATTR_BALL_STRIKING] = n * 20;
        p->modStats[ATTR_APPROACH]      = n * 20;
        p->modStats[ATTR_PUTTING]       = n * 20;
        p->modStats[ATTR_RECOVERY]      = n * 20;
        p->modStats[ATTR_LUCK]          = n * 20;
    } else if (nStrokes >= nPar + 1) {
        p->modStats[ATTR_POWER]         = 10;
        p->modStats[ATTR_IQ]            = 10;
        p->modStats[ATTR_AGGRESSION]    = -10;
        p->modStats[ATTR_BALL_STRIKING] = 10;
        p->modStats[ATTR_APPROACH]      = 10;
        p->modStats[ATTR_PUTTING]       = 10;
        p->modStats[ATTR_RECOVERY]      = 10;
        p->modStats[ATTR_LUCK]          = 10;
    } else if (GM_GetModeType() == GM_Laddered_mode) {
        int nLead = gPlayers[1].matchwins - gPlayers[0].matchwins;
        p->modStats[ATTR_POWER] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        if (nLead > 0) {
            p->modStats[ATTR_IQ]            = nLead * -5;
            p->modStats[ATTR_AGGRESSION]    = nLead * -5;
            p->modStats[ATTR_BALL_STRIKING] = nLead * -5;
            p->modStats[ATTR_APPROACH]      = nLead * -5;
            p->modStats[ATTR_PUTTING]       = nLead * -5;
            p->modStats[ATTR_RECOVERY]      = nLead * -5;
            p->modStats[ATTR_LUCK]          = nLead * -5;
        } else {
            p->modStats[ATTR_IQ]            = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
            p->modStats[ATTR_AGGRESSION]    = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
            p->modStats[ATTR_BALL_STRIKING] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
            p->modStats[ATTR_APPROACH]      = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
            p->modStats[ATTR_PUTTING]       = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
            p->modStats[ATTR_RECOVERY]      = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
            p->modStats[ATTR_LUCK]          = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        }
    } else {
        p->modStats[ATTR_POWER]         = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        p->modStats[ATTR_IQ]            = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        p->modStats[ATTR_AGGRESSION]    = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        p->modStats[ATTR_BALL_STRIKING] = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        p->modStats[ATTR_APPROACH]      = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        p->modStats[ATTR_PUTTING]       = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        p->modStats[ATTR_RECOVERY]      = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
        p->modStats[ATTR_LUCK]          = Misc_RandFunc(RANDOM_GAME) % 10 - 5;
    }
    Golfer_ClampModifiers(p);
}

// Keep base + modifiers inside [10, cap]: 110 for power, IQ and aggression, 100 for the rest.
#define CLAMP_ATTR(pPlayer, nAttr, nCap)                                                       \
    if (Golfer_GetAttribute(pPlayer, nAttr, ATTR_TOTAL) > (nCap)) {                            \
        (pPlayer)->modStats[nAttr] = (nCap) - Golfer_GetAttribute(pPlayer, nAttr, ATTR_BASE);   \
    } else if (Golfer_GetAttribute(pPlayer, nAttr, ATTR_TOTAL) < 10) {                         \
        (pPlayer)->modStats[nAttr] = 10 - Golfer_GetAttribute(pPlayer, nAttr, ATTR_BASE);       \
    }

static void Golfer_ClampModifiers(Player* pPlayer) {
    CLAMP_ATTR(pPlayer, ATTR_POWER, 110);
    CLAMP_ATTR(pPlayer, ATTR_IQ, 110);
    CLAMP_ATTR(pPlayer, ATTR_AGGRESSION, 110);
    CLAMP_ATTR(pPlayer, ATTR_BALL_STRIKING, 100);
    CLAMP_ATTR(pPlayer, ATTR_APPROACH, 100);
    CLAMP_ATTR(pPlayer, ATTR_PUTTING, 100);
    CLAMP_ATTR(pPlayer, ATTR_RECOVERY, 100);
}

// ---- planning a shot ------------------------------------------------------------------------------

// Plan the next shot: a CPU sets its modifiers, everyone picks a target, Shot_Prepare fills in
// the rest, the rehearsal is reset, and the luck roll decides whether this shot is perfect.
void Shot_Plan(int nPlayer, u8 bNotify) {
    if (Player_IsCPU(nPlayer)) {
        AI_SetShotModifiers(nPlayer);
    }
    AI_ChooseTarget(nPlayer);
    if (Player_IsCPU(nPlayer)) {
        fn_8002B020_OnTargetChosen(nPlayer);
    }
    Shot_Prepare(nPlayer, bNotify);
    gPlayers[nPlayer].nRehearseState = 2;
    gPlayers[nPlayer].perfect = EXPERT_Perfect(nPlayer);
}

// Everything that follows from the target and the club choice: aim angle, the club for each shot
// kind, the shot kind for the distance, the club (a CPU's by reach, one longer when the target is
// within 30 of its own height), power, and the two launch parameter blocks.
void Shot_Prepare(int nPlayer, u8 bNotify) {
    Player* p = &gPlayers[nPlayer];
    int     i;
    f32     fRise, fDist;

    p->direction = EXPERT_Aim(nPlayer);
    for (i = 0; i < SHOT_TYPES_MAX_e; i++) {
        p->type = i;
        p->preferredClub[(u32)i] = EXPERT_ChooseClub(nPlayer, p->type, p->targetDistance, 0);
    }
    p->type = EXPERT_ChooseShotType(nPlayer, p->targetDistance);
    p->savedShotType = p->type;
    if (Player_IsCPU(nPlayer)) {
        fRise = gPlayers[nPlayer].targetPos[1] - gPlayers[nPlayer].Pos[1];
    } else {
        fRise = 0.0f;
    }
    fDist = p->targetDistance;
    if (Player_IsCPU(nPlayer)) {
        p->club = EXPERT_ChooseClub(nPlayer, p->type, fDist, 1);
        if (fRise < -30.0f) {
        } else if (fRise < 30.0f) {
            EXPERT_ClubUp(nPlayer, &p->club, 1);
        }
    } else {
        p->club = EXPERT_ChooseClub(nPlayer, p->type, fDist, 0);
    }
    EXPERT_AdjustTargetForClub(nPlayer);
    if (!Player_IsCPU(nPlayer)) {
        LLMath_CopyVec(p->targetPos, p->originalTargetPos);
        AICore_SetTarget(nPlayer, p->targetPos);
    }
    p->stance = EXPERT_ChooseStance(nPlayer);
    p->strength = EXPERT_ChooseStrength(nPlayer);
    EXPERT_SetClubDirection(nPlayer, p->clubDirection);
    EXPERT_SetStrokeDirection(nPlayer, p->strokeDirection);
    if (bNotify) {
        Character_SelectGameClub(gPlayers[nPlayer].pCharacterAnim, gPlayers[nPlayer].club);
        Character_SelectGameShotType(gPlayers[nPlayer].pCharacterAnim, gPlayers[nPlayer].type);
    }
}

// Empty; Shot_Plan calls it for a CPU after its target choice.
static void fn_8002B020_OnTargetChosen(int nPlayer) {
}

// ---- the CPU's shot rehearsal ---------------------------------------------------------------------
// Before a CPU golfer swings (and for the caddie, on a copy of the human in slot 4) the planned shot
// is rehearsed on a private ball with the real physics, randomness off, one coarse step per frame.
// When the ball stops, the aim is moved by 45% of the miss and it goes again, until the miss is
// under the tolerance. When the ball hits an object (AI_SimAbort), the best aim so far is taken
// if a rehearsal has landed, else the golfer gets +5 on its modifiers and a nudge (the shot shape
// says which way); when it ends in a hazard, +5 and, until one lands, a club swap: longer by one,
// shorter by one, longer by two... from the club it started with. The caller can force state 3
// to make it stop: the best aim found so far, or +25 and a fresh target.

s32  gSimClub[6];                   // per player: club the rehearsal started with
Ball gSimBall;                      // the rehearsal's own ball
f32  gSimBestAim[3];                // the aim that gave the best miss
f32  gSimBestDist = 1e9f;           // best miss squared
u8   gSimClubTries[8];              // per player: club swaps tried
u8   gSimHaveResult;                // at least one rehearsal landed
u8   gSimAborted;                   // raised by AI_SimAbort (the ball hit an object)

// +n on every modifier the rehearsal cares about (not LUCK), aggression the other way.
#define BUMP_MODIFIERS(p, n)                                                                       \
    (p)->modStats[ATTR_POWER]         += (n);                                                       \
    (p)->modStats[ATTR_IQ]            += (n);                                                       \
    (p)->modStats[ATTR_AGGRESSION]    -= (n);                                                       \
    (p)->modStats[ATTR_BALL_STRIKING] += (n);                                                       \
    (p)->modStats[ATTR_APPROACH]      += (n);                                                       \
    (p)->modStats[ATTR_PUTTING]       += (n);                                                       \
    (p)->modStats[ATTR_RECOVERY]      += (n);

// event.c calls this when a simulated ball hits an object (event 36).
void AI_SimAbort(void) {
    gSimAborted = 1;
}

// One frame of the rehearsal. Returns 1 once the aim is settled. pOutDist2, when given, receives
// the miss squared on a frame where a rehearsal lands, else 1e10.
u8 AI_RehearseShot(int nPlayer, f32* pOutDist2, u8 bFast, f32 fTolerance) {
    Player* p     = &gPlayers[nPlayer];
    u8      bDone = 0;
    f32     fPower;
    f32     fDX, fDZ, fDist2;
    int     nState;
    s8      nTries;

    if (pOutDist2 != NULL) {
        *pOutDist2 = 1e10f;
    }

    switch (p->nRehearseState) {
    case 2:     // reset
        gSimHaveResult          = 0;
        gSimBestDist            = 1e9f;
        gSimAborted             = 0;
        gSimClubTries[nPlayer]  = 0;
        gSimClub[nPlayer]       = gPlayers[nPlayer].club;
        p->nRehearseState       = 0;
        break;

    case 0:     // launch
        Mem_cpy(&gSimBall, &p->ball, sizeof(gSimBall));
        fPower = p->strength * EXPERT_StrengthMultiplier(nPlayer);
        if (fPower > 1.5f) {
            fPower = 1.5f;
        }
        Physics_SetSimulating(1);
        // Always the normal trajectory.
        Physics_ShotImpact(&gSimBall, p->club, p->type, fPower, p->direction, STANCE_NORMAL,
                           p->clubDirection, p->strokeDirection);
        Physics_SetSimulating(0);
        p->nRehearseState = 1;
        break;

    case 1:     // step
        gSimAborted = 0;
        Physics_SetSimulating(1);
        if (bFast) {
            Physics_TimedSimulation(&gSimBall, 0.1f, 1.0f);
        } else {
            Physics_TimedSimulation(&gSimBall, 0.2f, 1.0f);
        }
        Physics_SetSimulating(0);
        if (gSimAborted) {
            if (gSimHaveResult) {
                p->targetPos[0]     = gSimBestAim[0];
                p->targetPos[2]     = gSimBestAim[2];
                p->nRehearseState = 0;
                break;
            }
            BUMP_MODIFIERS(p, 5);
            Golfer_ClampModifiers(p);
            switch (p->shape) {
            case AI_SHOT_SHAPE_NORMAL:   break;
            case AI_SHOT_SHAPE_FADE:     AI_NudgeAim(nPlayer, DEG(-1.0f)); break;
            case AI_SHOT_SHAPE_DRAW:     AI_NudgeAim(nPlayer, DEG(1.0f)); break;
            case AI_SHOT_SHAPE_HI:     AI_NudgeDistance(nPlayer, -5.0f); break;
            case AI_SHOT_SHAPE_LOW:      AI_NudgeDistance(nPlayer, 5.0f); break;
            case AI_SHOT_SHAPE_SLICE:    AI_NudgeAim(nPlayer, DEG(-2.0f)); break;
            case AI_SHOT_SHAPE_HOOK:     AI_NudgeAim(nPlayer, DEG(2.0f)); break;
            }
            Shot_Prepare(nPlayer, 0);
            p->nRehearseState = 0;
            break;
        }
        nState = gSimBall.nState;        // 2..4 in motion, 5 in a hazard, 1 stopped
        if (nState == 2) break;
        if (nState == 3 || nState == 4) break;
        if (nState != 5) {
            // Landed: measure the miss from where the CPU wanted the ball.
            fDX    = gSimBall.vPos[0] - p->originalTargetPos[0];
            fDZ    = gSimBall.vPos[2] - p->originalTargetPos[2];
            fDist2 = fDX * fDX + fDZ * fDZ;
            if (pOutDist2 != NULL) {
                *pOutDist2 = fDist2;
            }
            gSimHaveResult = 1;
            if (fDist2 < gSimBestDist) {
                gSimBestAim[0] = p->targetPos[0];
                gSimBestDist   = fDist2;
                gSimBestAim[2] = p->targetPos[2];
            }
            if (fDist2 > fTolerance) {
                p->targetPos[0] = p->targetPos[0] - 0.45f * fDX;
                p->targetPos[2] = p->targetPos[2] - 0.45f * fDZ;
            } else {
                p->nRehearseState = 4;
                bDone = 1;
            }
            AICore_SetTarget(nPlayer, p->targetPos);
            Shot_Prepare(nPlayer, 0);
        } else {
            // Stopped in a hazard: try another club, from the one it started with, alternating
            // longer and shorter by a growing step.
            if (!gSimHaveResult) {
                gSimClubTries[nPlayer]++;
                nTries = gSimClubTries[nPlayer];
                gPlayers[nPlayer].club = gSimClub[nPlayer];
                if (nTries % 2 != 0) {
                    EXPERT_ClubUp(nPlayer, &p->club, (nTries + 1) / 2);
                } else {
                    EXPERT_ClubDown(nPlayer, &p->club, (nTries + 1) / 2);
                }
            }
            BUMP_MODIFIERS(p, 5);
            AICore_SetTarget(nPlayer, p->targetPos);
            Shot_Prepare(nPlayer, 0);
        }
        if (!bDone) {
            p->nRehearseState = 0;
        }
        break;

    case 3:     // told to stop: settle for the best, or start over with a fresh target
        if (gSimHaveResult) {
            p->targetPos[0] = gSimBestAim[0];
            p->targetPos[2] = gSimBestAim[2];
            AICore_SetTarget(nPlayer, p->targetPos);
            p->nRehearseState = 4;
            bDone = 1;
        } else {
            BUMP_MODIFIERS(p, 25);
            Golfer_ClampModifiers(p);
            AI_ChooseTarget(nPlayer);
        }
        Shot_Prepare(nPlayer, 0);
        break;

    case 4:
        return 1;
    }
    return bDone;
}

// Make the CPU miss: move its aim and distance by up to a shot-type limit scaled by
// (100 - skill), then re-plan for the moved target. Putts under 1.5 are never missed.
void AI_ApplyError(int nPlayer) {
    Player* p = &gPlayers[nPlayer];
    f32 fCos;
    f32 fMiss;
    f32 fAimErr;
    f32 fDistErr;
    f32 fSkill;
    f32 fMaxAngle;
    f32 fDist1;
    f32 fDist2;
    f32 fSin;
    f32 fRand;
    s8 nSpin;
    int nAttr;

    p->swing.fForwardSpin = 0.0f;
    p->swing.fSideSpin = 0.0f;
    if (p->targetDistance < 1.0f) return;
    if (p->perfect) return;

    nAttr = EXPERT_AccuracyType(nPlayer, p->club, p->ball.nLie, p->type);
    if (nAttr == ATTR_PUTTING) {
        fSkill    = (f32)Golfer_GetAttribute(p, ATTR_PUTTING, ATTR_TOTAL);
        nSpin     = 0;
        fMaxAngle = DEG(8.0f);
        fDist1    = 20.0f;
        fDist2    = 10.0f;
        if (p->targetDistance < 1.5f) return;
        if (p->targetDistance < 5.0f) {
            fMaxAngle *= 0.5f;
        }
    } else if (nAttr == ATTR_RECOVERY) {
        fSkill = (f32)Golfer_GetAttribute(p, ATTR_RECOVERY, ATTR_TOTAL);
        nSpin  = Golfer_GetAttribute(p, ATTR_SPIN, ATTR_TOTAL);
        if (p->targetDistance > 200.0f) {
            fMaxAngle = DEG(2.5f); fDist1 = 6.25f; fDist2 = 2.5f;
        } else if (p->targetDistance > 100.0f) {
            fMaxAngle = DEG(5.0f);  fDist1 = 12.5f; fDist2 = 5.0f;
        } else {
            fMaxAngle = DEG(10.0f); fDist1 = 25.0f; fDist2 = 10.0f;
        }
    } else if (nAttr == ATTR_BALL_STRIKING) {
        fSkill    = (f32)Golfer_GetAttribute(p, ATTR_BALL_STRIKING, ATTR_TOTAL);
        nSpin     = Golfer_GetAttribute(p, ATTR_SPIN, ATTR_TOTAL);
        fMaxAngle = DEG(2.75f);
        fDist1    = 4.5f;
        fDist2    = 1.0f;
        if (p->targetDistance < 150.0f) {
            fMaxAngle *= 2.0f;
            fDist2    *= 2.0f;
        }
    } else {
        fSkill = (f32)Golfer_GetAttribute(p, ATTR_APPROACH, ATTR_TOTAL);
        nSpin  = Golfer_GetAttribute(p, ATTR_SPIN, ATTR_TOTAL);
        if (p->targetDistance > 100.0f) {
            fMaxAngle = DEG(3.75f); fDist1 = 7.5f; fDist2 = 5.25f;
        } else if (p->targetDistance > 50.0f) {
            fMaxAngle = DEG(4.25f); fDist1 = 8.5f; fDist2 = 7.0f * 0.85f;
        } else {
            fMaxAngle = DEG(5.0f);  fDist1 = 10.0f; fDist2 = 7.0f;
        }
        // Even a good golfer occasionally blows an approach.
        if (fSkill > 80.0f) {
            if (Misc_RandFunc(RANDOM_GAME) % 20 == 0) {
                fMaxAngle *= 4.0f; fDist1 *= 4.0f; fDist2 *= 4.0f; fSkill *= 0.25f;
            } else if (Misc_RandFunc(RANDOM_GAME) % 10 == 0) {
                fMaxAngle *= 2.0f; fDist1 *= 2.0f; fDist2 *= 2.0f; fSkill *= 0.5f;
            }
        } else if (fSkill > 60.0f) {
            if (Misc_RandFunc(RANDOM_GAME) % 20 == 0) {
                fMaxAngle *= 2.0f; fDist1 *= 2.0f; fDist2 *= 2.0f; fSkill *= 0.5f;
            }
        }
    }

    if (fSkill > 98.0f) {
        fSkill = 98.0f;
    }
    if (fSkill < 100.0f) {
        f32 fDX, fDZ;
        if (fSkill < 15.0f) {
            fSkill = 15.0f;
        }

        // Aim: up to the angle limit, at least a quarter of a degree, either side.
        fRand   = Misc_RandFuncf(RANDOM_GAME);
        fMiss   = 100.0f - fSkill;
        fAimErr = fMaxAngle * (fMiss * fRand) / 100.0f;
        if (fAimErr < DEG(0.25f)) {
            fAimErr += DEG(0.25f);
        }
        if (Misc_RandFunc(RANDOM_GAME) & 1) {
            fAimErr *= -1.0f;
        }
        p->direction += fAimErr;
        if (p->direction < -PI) {
            p->direction += TWOPI;
        } else if (p->direction > PI) {
            p->direction -= TWOPI;
        }
        fSin = sinf(p->direction);
        fCos = cosf(p->direction);

        // Distance error: two percentage terms, either side; one shot kind always comes up
        // short.
        fRand   = Misc_RandFuncf(RANDOM_GAME);
        fDistErr  = fDist1 * (fMiss * fRand) / 100.0f;
        fRand     = Misc_RandFuncf(RANDOM_GAME);
        fDistErr += fDist2 * (fMiss * fRand) / 100.0f;
        // (A full swing on anything but a par 3 always comes up short; otherwise a coin flip.)
        if ((p->type == SHOT_TYPE_DRIVE_e && GM_GetCurrentHolePar() != 3)
            || (Misc_RandFunc(RANDOM_GAME) & 1)) {
            fDistErr *= -1.0f;
        }
        p->targetDistance = p->targetDistance * ((100.0f + fDistErr) / 100.0f);
        fDX = p->targetDistance * -fSin;
        fDZ = p->targetDistance * fCos;
        p->targetPos[0] = p->Pos[0] + fDX;
        p->targetPos[2] = p->Pos[2] + fDZ;
        AICore_SetTarget(nPlayer, p->targetPos);
        p->strength = EXPERT_ChooseStrength(nPlayer);

        // Spin in proportion to the error, scaled by the SPIN attribute. (Both clamps store +1.)
        if (nSpin != 0 && Lessons_AllowCPUSpin()) {
            f32 fScale = SW_GetSpinScale(nSpin);
            p->swing.fForwardSpin  = fDistErr / fDist1;
            p->swing.fForwardSpin *= fScale;
            p->swing.fSideSpin  = fAimErr / fMaxAngle;
            p->swing.fSideSpin *= fScale;
            p->swing.fSideSpin *= -1.0f;
            if (p->swing.fForwardSpin > 1.0f) {
                p->swing.fForwardSpin = 1.0f;
            } else if (p->swing.fForwardSpin < -1.0f) {
                p->swing.fForwardSpin = 1.0f;
            }
            if (p->swing.fSideSpin > 1.0f) {
                p->swing.fSideSpin = 1.0f;
            } else if (p->swing.fSideSpin < -1.0f) {
                p->swing.fSideSpin = 1.0f;
            }
        }
    }
}

// The hole of the round being played, 0..17.
int Game_CurHoleIndex(void) {
    return gpGame->nCurHole;
}
