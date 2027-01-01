// AI_Core.c: where a golfer aims. It loads the hole's aim points (gAITargets), chooses a player's
// target among them, and sets, turns and lengthens a player's target.

#include "golfer.h"
#include "endian.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"

static void AI_TargetsLoad(TNetwork* netPtr);
static void AI_TargetsInitForHole_Empty(void);

static AITarget gAITargets[NUM_AI_TARGETS];
static s32      gNumAITargets;
static u8       gAITargetsLoaded;   // set when a hole's aim points are in; never read

// When a game is set up: registers the loader of the aim points and empties the table.
void AI_TargetsInit(void) {
    gAITargetsLoaded = 0;
    Network_RegisterLoadNetworkCallback(NETWORK_TYPE_AI_TARGETS, AI_TargetsLoad);
    AI_TargetsClear();
}

// Empties the table: no points, and every row open to any tee set and pin position.
void AI_TargetsClear(void) {
    int i;

    for (i = 0; i < NUM_AI_TARGETS; i++) {
        Mem_set(&gAITargets[i], 0, sizeof(AITarget));
        gAITargets[i].nPinSet = -1;
        gAITargets[i].nTeeSet = -1;
        gAITargets[i].bEnabled = 1;
    }
    gAITargetsLoaded = 0;
}

// After a hole loads: nothing to do.
void AI_InitForHole(void) {
    AI_TargetsInitForHole_Empty();
}

// The loader of the hole's aim points (NETWORK_TYPE_AI_TARGETS): the nodes, one a point, then one
// AITargetRules for each. Any of a node's links that names the node itself is cleared.
static void AI_TargetsLoad(TNetwork* netPtr) {
    int i;
    int j;
    TNode* pNode;
    AITargetRules* pRules;

    gNumAITargets = 0;
    pNode = netPtr->aNodes;
    for (i = 0; i < BES16(&netPtr->nNumNodes); pNode++, i++) {
        gAITargets[i].pNode = pNode;
        for (j = 0; j < NUM_NODE_LINKS; j++) {
            if (pNode->aLinks[j] == i) {
                pNode->aLinks[j] = -1;
            }
        }
        gNumAITargets++;
    }
    pRules = (AITargetRules*)pNode;
    for (i = 0; i < BES16(&netPtr->nNumNodes); i++, pRules++) {
        gAITargets[i].nTeeSet = pRules->nTeeSet;
        gAITargets[i].nPinSet = pRules->nPinSet;
        gAITargets[i].nSkill = pRules->nSkill;
        gAITargets[i].nAggression = pRules->nAggression;
        gAITargets[i].bPriority = pRules->bPriority;
        gAITargets[i].nShape = pRules->nShape;
        gAITargets[i].nPower = pRules->nPower;
        gAITargets[i].bEnabled = 1;
    }
    gAITargetsLoaded = 1;
}

// Sets a player's target to the point target, at the height of the ground there, with the surface
// under it and its distance from the ball. A target on the cup takes the height of the pin. A human's
// distance a hair short of the club's reach becomes the full reach.
void AICore_SetTarget(int nPlayer, f32* target) {
    const TGD_MaterialInfo* pMaterialInfo = NULL;
    f32 fHeight;
    f32 fDX;
    f32 fDZ;
    int matSurf;

    LLMath_CopyVec(target, gPlayers[nPlayer].targetPos);
    fHeight = CamScript_GuessBestPlayableHeight(gPlayers[nPlayer].targetPos, &pMaterialInfo);
    gPlayers[nPlayer].BPtargetFlags &= ~BPTARGET_ON_CUP;
    if (pMaterialInfo != NULL) {
        matSurf = pMaterialInfo - gSurfaceTypes;
        if (matSurf == SURFACE_CUP || matSurf == SURFACE_CUP_BEVEL) {
            fHeight = Ter_GetTGD()->pin[Game_CurrentPinSet()].y;
            gPlayers[nPlayer].targetedSurfaceID = SURFACE_GREEN;
            gPlayers[nPlayer].BPtargetFlags |= BPTARGET_ON_CUP;
        } else {
            gPlayers[nPlayer].targetedSurfaceID = matSurf;
        }
    } else {
        gPlayers[nPlayer].targetedSurfaceID = -1;
    }
    if (fHeight != TER_NO_GROUND) {
        gPlayers[nPlayer].targetPos[1] = fHeight + 0.001f;
    }
    fDX = gPlayers[nPlayer].targetPos[0] - gPlayers[nPlayer].Pos[0];
    fDZ = gPlayers[nPlayer].targetPos[2] - gPlayers[nPlayer].Pos[2];
    if (0.0f == fDX && 0.0f == fDZ) {
        gPlayers[nPlayer].targetDistance = 10.0f;
    } else {
        gPlayers[nPlayer].targetDistance = Math_Sqrt(fDX * fDX + fDZ * fDZ);
    }
    if (!Player_IsCPU(nPlayer)) {
        f32 fMaxClubDistance = EXPERT_PlrClubDistance(nPlayer, gPlayers[nPlayer].type,
                                                      gPlayers[nPlayer].club);
        f32 fPercentOfMaxClubDistance = gPlayers[nPlayer].targetDistance / fMaxClubDistance;

        if (fPercentOfMaxClubDistance > 0.999f && fPercentOfMaxClubDistance < 1.0f) {
            gPlayers[nPlayer].targetDistance = fMaxClubDistance;
        }
    }
    gPlayers[nPlayer].bounceDistance = gPlayers[nPlayer].targetDistance;
    LLMath_CopyVec(gPlayers[nPlayer].targetPos, gPlayers[nPlayer].bouncePos);
}

// Turns the aim by fAngle radians (positive is left), keeping the target's distance.
void AI_NudgeAim(int nPlayer, f32 fAngle) {
    f32 vTarget[4];
    f32 sinp;
    f32 cosp;

    gPlayers[nPlayer].direction += fAngle;
    if (gPlayers[nPlayer].direction < -PI) {
        gPlayers[nPlayer].direction += 2 * PI;
    } else if (gPlayers[nPlayer].direction > PI) {
        gPlayers[nPlayer].direction -= 2 * PI;
    }
    sinp = sinf(gPlayers[nPlayer].direction);
    cosp = cosf(gPlayers[nPlayer].direction);
    vTarget[0] = gPlayers[nPlayer].Pos[0] + -sinp * gPlayers[nPlayer].targetDistance;
    vTarget[2] = gPlayers[nPlayer].Pos[2] + cosp * gPlayers[nPlayer].targetDistance;
    AICore_SetTarget(nPlayer, vTarget);
}

// Moves the target fYards farther along the same line (nearer when negative).
void AI_NudgeDistance(int nPlayer, f32 fYards) {
    f32 vTarget[4];
    f32 sinp;
    f32 cosp;

    gPlayers[nPlayer].targetDistance += fYards;
    sinp = sinf(gPlayers[nPlayer].direction);
    cosp = cosf(gPlayers[nPlayer].direction);
    vTarget[0] = gPlayers[nPlayer].Pos[0] + -sinp * gPlayers[nPlayer].targetDistance;
    vTarget[2] = gPlayers[nPlayer].Pos[2] + cosp * gPlayers[nPlayer].targetDistance;
    AICore_SetTarget(nPlayer, vTarget);
}

// Targets the pin, with a straight shot.
void AI_DefaultTarget(int nPlayer) {
    int nPinSet = Game_CurrentPinSet();
    TGD_TerrainInfo* pCourse = Ter_GetTGD();
    Player* pPlayer = &gPlayers[nPlayer];
    f32* pTarget;

    pPlayer->targetPos[0] = pCourse->pin[nPinSet].x;
    pTarget = pPlayer->targetPos;
    pPlayer->targetPos[2] = pCourse->pin[nPinSet].z;
    pPlayer->shape = AI_SHOT_SHAPE_NORMAL;
    AICore_SetTarget(nPlayer, pTarget);
    LLMath_CopyVec(pTarget, pPlayer->originalTargetPos);
}

// The aim point nearest pPos along the ground: its index in gAITargets, or -1 with none. Its x and z
// go in pOut unless that is NULL.
s8 AI_FindNearestTarget(f32* pPos, f32* pOut) {
    f32 fBestDistSq = 100000000.0f;
    s8 i;
    s8 nBest = -1;

    for (i = 0; i < gNumAITargets; i++) {
        if (gAITargets[i].pNode != NULL) {
            f32 fDX = pPos[0] - gAITargets[i].pNode->vPos[0];
            f32 fDZ = pPos[2] - gAITargets[i].pNode->vPos[2];
            f32 fDistSq = fDX * fDX + fDZ * fDZ;

            if (fDistSq < fBestDistSq) {
                fBestDistSq = fDistSq;
                nBest = i;
            }
        }
    }
    if (pOut != NULL && nBest != -1) {
        pOut[0] = gAITargets[nBest].pNode->vPos[0];
        pOut[2] = gAITargets[nBest].pNode->vPos[2];
    }
    return nBest;
}

// Chooses a player's target among the aim points linked to the one nearest the ball. A CPU gets the
// most demanding one its attributes and clubs allow, a human only a point marked as a priority. With
// none, or with the ball already nearer the pin than the point, the target is the pin.
void AI_ChooseTarget(int nPlayer) {
    s8 i;
    s8 nBest;
    s8 nCandidate;
    int nClub;
    f32 fOverconfidence;        // 100 - IQ
    s8 nIQ;
    f32 fDistToPinSq;           // from the aim point
    s8 nSkill;
    int nAttribute;
    f32 fDist;                  // from the ball to the aim point
    f32 fBestDistToPinSq;
    Player* pPlayer;
    AITarget* pTarget;
    int nShotKind;
    TGD_TerrainInfo* pCourse;
    s8 nNearest;
    s8 nPower;
    int nPinSet;
    s8 nAggression;
    f32 fDX;
    f32 fDZ;

    nPinSet = Game_CurrentPinSet();
    pCourse = Ter_GetTGD();
    pPlayer = &gPlayers[nPlayer];
    nAggression = Golfer_GetAttribute(pPlayer, ATTR_AGGRESSION, ATTR_TOTAL);
    nIQ = Golfer_GetAttribute(pPlayer, ATTR_IQ, ATTR_TOTAL);
    nPower = Golfer_GetAttribute(pPlayer, ATTR_POWER, ATTR_TOTAL);
    nNearest = AI_FindNearestTarget(pPlayer->Pos, NULL);
    if (nNearest == -1) {
        AI_DefaultTarget(nPlayer);
        return;
    }
    nBest = -1;
    fBestDistToPinSq = 100000000.0f;
    if (gAITargets[nNearest].pNode != NULL) {
        for (i = 0; i < NUM_NODE_LINKS; i++) {
            nCandidate = gAITargets[nNearest].pNode->aLinks[i];
            pTarget = &gAITargets[nCandidate];
            if (nCandidate == -1) continue;
            if (!pTarget->bEnabled) continue;
            fDX = pCourse->pin[nPinSet].x - pTarget->pNode->vPos[0];
            fDZ = pCourse->pin[nPinSet].z - pTarget->pNode->vPos[2];
            fDistToPinSq = fDX * fDX + fDZ * fDZ;
            if (pTarget->nTeeSet != -1 && pTarget->nTeeSet != gSession.nTeeSet[nPlayer]) continue;
            if (pTarget->nPinSet != -1 && pTarget->nPinSet != nPinSet) continue;
            fOverconfidence = 100.0f - (f32)nIQ;
            if (nBest == -1 && pTarget->bPriority) {
                fBestDistToPinSq = fDistToPinSq;
                nBest = nCandidate;
                continue;
            }
            if (!Player_IsCPU(nPlayer)) continue;

            fDX = pPlayer->Pos[0] - pTarget->pNode->vPos[0];
            fDZ = pPlayer->Pos[2] - pTarget->pNode->vPos[2];
            fDist = Math_Sqrt(fDX * fDX + fDZ * fDZ);
            nShotKind = EXPERT_ChooseShotType(nPlayer, fDist);
            nClub = EXPERT_ChooseClub(nPlayer, nShotKind, fDist, 0);
            nAttribute = EXPERT_AccuracyType(nPlayer, nClub, pPlayer->ball.nLie, nShotKind);
            nSkill = Golfer_GetAttribute(pPlayer, nAttribute, ATTR_TOTAL);
            if (Player_IsCPU(nPlayer)) {
                // A golfer with a low IQ thinks itself better than it is, by up to 40 points, or 10
                // after a penalty stroke.
                if (pPlayer->bPenaltyShot) {
                    nSkill += (s8)(10.0f * (powf(fOverconfidence, 2.0f) / 100.0f) / 100.0f);
                    if (nSkill > 100) {
                        nSkill = 100;
                    }
                } else {
                    nSkill += (s8)(40.0f * (powf(fOverconfidence, 2.0f) / 100.0f) / 100.0f);
                    if (nSkill > 100) {
                        nSkill = 100;
                    }
                }
            }
            if (pTarget->nSkill < 0 && nSkill > __abs(pTarget->nSkill)) continue;
            if (nSkill < pTarget->nSkill) continue;
            if (pTarget->nAggression < 0 && nAggression > __abs(pTarget->nAggression)) continue;
            if (nAggression < pTarget->nAggression) continue;
            if (pTarget->nPower < 0 && nPower > __abs(pTarget->nPower)) continue;
            if (nPower < pTarget->nPower) continue;
            if (fDist
                > EXPERT_PlrClubDistance(nPlayer, nShotKind,
                                         EXPERT_FindAnyClub(nPlayer, nShotKind))) continue;

            if (nBest == -1) {
                fBestDistToPinSq = fDistToPinSq;
                nBest = nCandidate;
                continue;
            }
            if (gAITargets[nBest].bPriority) {
                fBestDistToPinSq = fDistToPinSq;
                nBest = nCandidate;
                continue;
            }
            // The point that asks for more power wins, then more aggression, then more skill, then
            // the one nearer the pin.
            if (pTarget->nPower > gAITargets[nBest].nPower) {
                fBestDistToPinSq = fDistToPinSq;
                nBest = nCandidate;
                continue;
            }
            if (gAITargets[nBest].nPower != __abs(pTarget->nPower)) continue;
            if (pTarget->nAggression > gAITargets[nBest].nAggression) {
                fBestDistToPinSq = fDistToPinSq;
                nBest = nCandidate;
                continue;
            }
            if (gAITargets[nBest].nAggression != __abs(pTarget->nAggression)) continue;
            if (pTarget->nSkill > gAITargets[nBest].nSkill) {
                fBestDistToPinSq = fDistToPinSq;
                nBest = nCandidate;
                continue;
            }
            if (gAITargets[nBest].nSkill != __abs(pTarget->nSkill)) continue;
            if (fDistToPinSq < fBestDistToPinSq) {
                nBest = nCandidate;
                fBestDistToPinSq = fDistToPinSq;
            }
        }
    }
    if (nBest == -1) {
        AI_DefaultTarget(nPlayer);
        return;
    }
    // On Black Rock Cove's 18th the point stands even when the ball is nearer the pin.
    fDX = pPlayer->Pos[0] - pCourse->pin[nPinSet].x;
    fDZ = pPlayer->Pos[2] - pCourse->pin[nPinSet].z;
    if (fDX * fDX + fDZ * fDZ < fBestDistToPinSq
        && !(gpGame->nCurCourse == COURSE_BLACK_ROCK_COVE && Game_GetCurHoleNum() == 17)) {
        AI_DefaultTarget(nPlayer);
        return;
    }
    pPlayer->targetPos[0] = gAITargets[nBest].pNode->vPos[0];
    pPlayer->targetPos[2] = gAITargets[nBest].pNode->vPos[2];
    pPlayer->shape = gAITargets[nBest].nShape;
    AICore_SetTarget(nPlayer, pPlayer->targetPos);
    LLMath_CopyVec(pPlayer->targetPos, pPlayer->originalTargetPos);
}

static void AI_TargetsInitForHole_Empty(void) {
}

// The current hole's pin position, 0..3: which of TGD_TerrainInfo.pin it uses.
int Game_CurrentPinSet(void) {
    return gpGame->nPinSet[gpGame->nCurHole];
}

// x to the power y.
f32 powf(f32 x, f32 y) {
    return pow(x, y);
}
