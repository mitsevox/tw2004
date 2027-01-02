// UFstPart.c: the particle emitters: PsBallFx.c starts one for each effect at the ball, and the hole's own
// (DYNOBJ_TYPE_EMITTER actors) start as they stream in.

#include "game_types.h"
#include "psmgr.h"
#include "camera.h"
#include "golfer.h"
#include "unsorted/cull.h"
#include "charstate.h"

PsEmitter* gPsEmitterPool[PSEMITTER_POOL_SIZE];
f32 gPsEmitterSortOrigin[4];

s32 gPsEmitterPoolNext;
PsEmitter* gpPsEmitterList;

static void FstPart_FreeEmitter(PsEmitter* pEmitter);
static void* FstPart_SortList(void* pList, int nLink, int (*pfnCompare)(void* pA, void* pB));
static int  FstPart_CompareDistance(void* pA, void* pB);
static void LLMath_Add3(const f32* src1, const f32* src2, f32* dest);

void FstPart_Init(void) {
    ParticleCreate create;
    ParticleParams params;
    int i;

    for (i = 0; i < PSEMITTER_POOL_SIZE; i++) {
        gPsEmitterPool[i] = Circular_MemAllocFunc(sizeof(PsEmitter), MEMTYPE_LOW, 64, "UFstPart.c", 408);
        gPsEmitterPool[i]->bInUse = 0;
        memset(&params, 0, sizeof(ParticleParams));
        params.nCount = PSEMITTER_POOL_PARTICLES;
        create.bAlloc = 1;
        create.pParams = &params;
        SD_InitShaderObject(&gPsEmitterPool[i]->particles, SD_TYPE_PARTICLE, &create);
    }
}

void FstPart_Shutdown(void) {
    PsEmitter* pEmitter;
    PsEmitter* pDone;
    int i;

    pEmitter = gpPsEmitterList;
    while (pEmitter != NULL) {
        pDone = pEmitter;
        pEmitter = pEmitter->pNext;
        FstPart_FreeEmitter(pDone);
    }
    gpPsEmitterList = NULL;
    for (i = 0; i < PSEMITTER_POOL_SIZE; i++) {
        SD_FreeShaderObject(&gPsEmitterPool[i]->particles);
        Circular_MemFreeFunc(gPsEmitterPool[i]);
    }
}

// A fixed emitter goes back to the pool; any other is freed.
static void FstPart_FreeEmitter(PsEmitter* pEmitter) {
    pEmitter->bInUse = 0;
    if (pEmitter->params.nParticleReservoir < 0) {
        SD_FreeShaderObject(&pEmitter->particles);
        Circular_MemFreeFunc(pEmitter);
    }
}

void FstPart_FreeAllEmitters(void) {
    PsEmitter* pEmitter;
    PsEmitter* pNext;

    pEmitter = gpPsEmitterList;
    while (pEmitter != NULL) {
        pNext = pEmitter->pNext;
        FstPart_FreeEmitter(pEmitter);
        pEmitter = pNext;
    }
    gpPsEmitterList = NULL;
}

// Ends the fixed emitters, the ones PsBallFx.c starts, and their particles with them.
void FstPart_StopPoolEmitters(void) {
    gPsEmitterPool[0]->params.uFlags |= PARTICLEPARAMS_FINISHED;
    gPsEmitterPool[1]->params.uFlags |= PARTICLEPARAMS_FINISHED;
    gPsEmitterPool[2]->params.uFlags |= PARTICLEPARAMS_FINISHED;
    gPsEmitterPool[3]->params.uFlags |= PARTICLEPARAMS_FINISHED;
    gPsEmitterPool[4]->params.uFlags |= PARTICLEPARAMS_FINISHED;
    gPsEmitterPool[5]->params.uFlags |= PARTICLEPARAMS_FINISHED;
}

// Makes up a new particle from the settings, in the emitter's own space. It starts at some distance from the
// emitter and moves straight away from it, turned at random about y and fMinDispersionAngle or more above
// its xz plane. PARTICLEPARAMS_SPREAD then moves the start, but not the velocity. pPos and pVel get four
// floats each.
void FstPart_InitParticle(ParticleParams* pParams, f32* pPos, f32* pVel, f32* pInitialAngle, f32* pRotSpeed,
                          f32* pInitialSize) {
    f32 fSpread;
    f32 fSpeed;
    f32 fDist;
    f32 fRand;
    f32 fTurn;
    f32 fSinTurn;
    f32 fCosTurn;
    f32 fPitch;
    f32 fSinPitch;
    f32 fCosPitch;
    f32 fDistXZ;
    f32 fSpeedXZ;
    f32 fRandXZ;
    f32 x;
    f32 y;
    f32 z;

    if (pParams->uFlags & PARTICLEPARAMS_RANDOM_SPEED) {
        fSpeed = pParams->fSpeedRange * Misc_RandFuncf(RANDOM_PRESENTATION) + pParams->fMinSpeed;
    } else {
        fSpeed = pParams->fMinSpeed;
    }
    if (pParams->uFlags & PARTICLEPARAMS_RANDOM_RADIUS) {
        fRand = Misc_RandFuncf(RANDOM_PRESENTATION);
        if (pParams->uFlags & PARTICLEPARAMS_EVEN_RADIUS) {
            fRand = Math_Sqrt(fRand);
        }
        fDist = pParams->fRadiusRange * fRand + pParams->fMinRadius;
    } else {
        fDist = pParams->fMinRadius;
    }
    fTurn = 2.0f * PI * Misc_RandFuncf(RANDOM_PRESENTATION);
    fSinTurn = sinf(fTurn);
    fCosTurn = cosf(fTurn);
    if (pParams->uFlags & PARTICLEPARAMS_RANDOM_DISPERSION) {
        fPitch = pParams->fDispersionAngleRange * Misc_RandFuncf(RANDOM_PRESENTATION)
                + pParams->fMinDispersionAngle;
    } else {
        fPitch = pParams->fMinDispersionAngle;
    }
    fSinPitch = sinf(fPitch);
    fCosPitch = cosf(fPitch);
    fDistXZ = fDist * fCosPitch;
    fSpeedXZ = fSpeed * fCosPitch;
    pPos[0] = fDistXZ * fCosTurn;
    pPos[1] = fDist * fSinPitch;
    pPos[2] = fDistXZ * fSinTurn;
    pPos[3] = 1.0f;
    pVel[0] = fSpeedXZ * fCosTurn;
    pVel[1] = fSpeed * fSinPitch;
    pVel[2] = fSpeedXZ * fSinTurn;
    pVel[3] = 0.0f;
    if (pParams->uFlags & PARTICLEPARAMS_SPREAD) {
        if (pParams->uFlags & PARTICLEPARAMS_SPREAD_ROUND) {
            fTurn = 2.0f * PI * Misc_RandFuncf(RANDOM_PRESENTATION);
            fSinTurn = sinf(fTurn);
            fCosTurn = cosf(fTurn);
            fPitch = 2.0f * PI * Misc_RandFuncf(RANDOM_PRESENTATION);
            fSinPitch = sinf(fPitch);
            fCosPitch = cosf(fPitch);
            if (pParams->uFlags & PARTICLEPARAMS_SPREAD_FILL) {
                fRand = Misc_RandFuncf(RANDOM_PRESENTATION);
                fRandXZ = fRand * fSinPitch;
                y = fRand * fCosPitch;
                z = fRandXZ * fSinTurn;
                x = fRandXZ * fCosTurn;
            } else if (pParams->vPositionSpread[1]) {
                x = fCosTurn;
                y = 0.0f;
                z = fSinTurn;
            } else {
                z = fSinTurn;
                x = fCosTurn;
                y = fCosPitch;
            }
            if (pParams->vPositionSpread[0]) {
                pPos[0] += pParams->vPositionSpread[0] * x;
            }
            if (pParams->vPositionSpread[1]) {
                pPos[1] += pParams->vPositionSpread[1] * y;
            }
            if (pParams->vPositionSpread[2]) {
                pPos[2] += pParams->vPositionSpread[2] * z;
            }
        } else {
            fSpread = pParams->vPositionSpread[0];
            if (fSpread) {
                pPos[0] += fSpread * (2.0f * Misc_RandFuncf(RANDOM_PRESENTATION) - 1.0f);
            }
            fSpread = pParams->vPositionSpread[1];
            if (fSpread) {
                pPos[1] += fSpread * (2.0f * Misc_RandFuncf(RANDOM_PRESENTATION) - 1.0f);
            }
            fSpread = pParams->vPositionSpread[2];
            if (fSpread) {
                pPos[2] += fSpread * (2.0f * Misc_RandFuncf(RANDOM_PRESENTATION) - 1.0f);
            }
        }
    }
    if (pParams->uFlags & PARTICLEPARAMS_RANDOM_ANGLE) {
        *pInitialAngle = 2.0f * PI * Misc_RandFuncf(RANDOM_PRESENTATION);
    } else {
        *pInitialAngle = 0.0f;
    }
    if (pParams->uFlags & PARTICLEPARAMS_RANDOM_SPIN) {
        *pRotSpeed = pParams->fRotSpeed * -(2.0f * Misc_RandFuncf(RANDOM_PRESENTATION) - 1.0f);
    } else {
        *pRotSpeed = pParams->fRotSpeed;
    }
    if (pParams->uFlags & PARTICLEPARAMS_RANDOM_SIZE) {
        *pInitialSize = pParams->fInitialSizeRange * Misc_RandFuncf(RANDOM_PRESENTATION)
                        + pParams->fInitialSize;
    } else {
        *pInitialSize = pParams->fInitialSize;
    }
}

// Emits nParticles particles, aged from fAgeSpread down (0: all new). All of them count as emitted, also
// those the particle system has no room for.
static void FstPart_EmitParticles(PsEmitter* pEmitter, int nParticles, f32 fUnreadStep, f32 fAgeSpread) {
    ParticleMsg msg;

    msg.nWhat = PARTICLEMSG_ADD_BURST;
    msg.pParams = &pEmitter->params;
    msg.u.emit.pMtx = pEmitter->mToWorld;
    msg.u.emit.nCount = nParticles;
    msg.u.emit.fUnreadStep = fUnreadStep;
    msg.u.emit.fAgeSpread = fAgeSpread;
    SD_FillShaderObject(&pEmitter->particles, &msg, 1);
    pEmitter->nEmitted += nParticles;
}

// Moves the emitter on by fStep: ages its particles (fBufferStep is this frame's time and the last one's),
// turns it, and emits what is due. Answers whether it is done: no particle is left and its reservoir is used
// up.
static u32 FstPart_UpdateEmitter(PsEmitter* pEmitter, int nUnused, f32 fStep, f32 fBufferStep) {
    u32 nLive;
    ParticleMsg msg;
    u32 bEmpty;
    f32 fLifetime;
    f32 fBursts;                    // in a lifetime
    f32 fDuration;
    u32 nCount;

    msg.nWhat = PARTICLEMSG_PASS_TIME;
    msg.pParams = &pEmitter->params;
    bEmpty = 0;
    msg.u.age.fCarried = fStep;
    msg.u.age.fStep = fBufferStep;
    msg.u.age.pnLive = &nLive;
    SD_FillShaderObject(&pEmitter->particles, &msg, 1);
    if (nLive == 0) {
        bEmpty = 1;
    }
    if (pEmitter->params.fYawRotSpeed != 0.0f) {
        pEmitter->params.fYaw += pEmitter->params.fYawRotSpeed * fStep;
        mat44flt_EulerAngles(pEmitter->params.fYaw, pEmitter->params.fPitch, pEmitter->params.fRoll,
                             pEmitter->mToWorld);
    }
    if ((pEmitter->params.uFlags & PARTICLEPARAMS_START_FULL) && pEmitter->nEmitted == 0U) {
        fLifetime = pEmitter->params.fLifetime;
        fBursts = fLifetime / (0.5f * pEmitter->params.fBurstPeriodRange + pEmitter->params.fBurstPeriod);
        fDuration = (pEmitter->params.fBurstDuration <= 1.0f / 60.0f) ? 1.0f / 60.0f
                                                                      : pEmitter->params.fBurstDuration;
        nCount = pEmitter->params.nParticlesPerFrame * (fBursts * (60.0f * fDuration));
        if (nCount != 0) {
            FstPart_EmitParticles(pEmitter, nCount, fStep, fLifetime);
            bEmpty = 0;
        }
    }
    pEmitter->fTimeToNextBurst -= fStep;
    if (pEmitter->fTimeToNextBurst < 0.0f) {
        pEmitter->fTimeToNextBurst += pEmitter->params.fBurstPeriodRange * Misc_RandFuncf(RANDOM_PRESENTATION)
                                      + pEmitter->params.fBurstPeriod;
        pEmitter->fBurstTimeLeft = pEmitter->params.fBurstDuration;
    }
    if (pEmitter->fBurstTimeLeft >= 0.0f) {
        pEmitter->fBurstTimeLeft = pEmitter->fBurstTimeLeft - fStep;
        if (pEmitter->params.nParticleReservoir < 0 ||
            pEmitter->nEmitted < pEmitter->params.nParticleReservoir) {
            FstPart_EmitParticles(pEmitter, pEmitter->params.nParticlesPerFrame, fStep, 0.0f);
            bEmpty = 0;
        }
    }
    return bEmpty && pEmitter->params.nParticleReservoir >= 0 &&
           pEmitter->nEmitted >= pEmitter->params.nParticleReservoir;
}

// Called once a frame with its time in seconds. An emitter that is done is taken off the list and freed two
// frames later.
void FstPart_UpdateAll(f32 fTime) {
    PsEmitter* pEmitter;
    PsEmitter* pPrev;
    PsEmitter* pNext;
    u32 uFlags;

    pEmitter = gpPsEmitterList;
    pPrev = NULL;
    while (pEmitter != NULL) {
        uFlags = pEmitter->params.uFlags;
        pNext = pEmitter->pNext;
        if (uFlags & PARTICLEPARAMS_FINISHED) {
            if (uFlags & PARTICLEPARAMS_FREE) {
                FstPart_FreeEmitter(pEmitter);
                if (pPrev != NULL) {
                    pPrev->pNext = pNext;
                } else {
                    gpPsEmitterList = pNext;
                }
            } else {
                pPrev = pEmitter;
                pEmitter->params.uFlags = uFlags | PARTICLEPARAMS_FREE;
            }
        } else {
            if (!(uFlags & PARTICLEPARAMS_PAUSE_UNSEEN) || pEmitter->nFramesSinceDrawn < 119) {
                if (FstPart_UpdateEmitter(pEmitter, pEmitter->nFramesSinceDrawn++, fTime,
                                          fTime + pEmitter->fLastStep)) {
                    pEmitter->params.uFlags |= PARTICLEPARAMS_FINISHED;
                }
                pEmitter->fLastStep = fTime;
            }
            pPrev = pEmitter;
        }
        pEmitter = pNext;
    }
}

// Starts the emitter a hole's stream record places, one that never runs out. uSize tells whether the record
// has its last three fields.
void FstPart_StartActorEmitter(PsEmitterRecord* pRecord, u32 uSize) {
    ParticleParams params;
    PsEmitter* pEmitter;

    if (gSession.nSplitScreen != 0
        && (pRecord->uFlags & (PARTICLEPARAMS_OFF | PARTICLEPARAMS_NOT_IN_SPLIT_SCREEN))) {
        return;
    }
    if (gSession.nSplitScreen == 0 && (pRecord->uFlags & PARTICLEPARAMS_OFF)) {
        return;
    }
    if (uSize != sizeof(PsEmitterRecord) && uSize != PSEMITTERRECORD_SHORT_SIZE) {
        return;
    }
    params.uUnreadId = pRecord->uId;
    params.fLifetime = pRecord->fLifetime;
    params.fRotSpeed = pRecord->fRotSpeed;
    params.fInitialSize = pRecord->fInitialSize;
    params.fInitialSizeRange = pRecord->fInitialSizeRange;
    params.fBurstPeriod = pRecord->fBurstPeriod;
    params.fBurstPeriodRange = pRecord->fBurstPeriodRange;
    params.fBurstDuration = pRecord->fBurstDuration;
    params.fBoundingRadius = 0.0f;
    params.fMinSpeed = pRecord->fMinSpeed;
    params.fSpeedRange = pRecord->fSpeedRange;
    params.fMinRadius = pRecord->fMinRadius;
    params.fRadiusRange = pRecord->fRadiusRange;
    params.fMinDispersionAngle = pRecord->fMinDispersionAngle;
    params.fDispersionAngleRange = pRecord->fDispersionAngleRange;
    params.fYaw = pRecord->fYaw;
    params.fPitch = pRecord->fPitch;
    params.fRoll = pRecord->fRoll;
    params.fYawRotSpeed = pRecord->fYawRotSpeed;
    params.fUnreadPitchRotSpeed = pRecord->fPitchRotSpeed;
    params.nParticleReservoir = -1;
    params.uFlags = pRecord->uFlags;
    params.nParticlesPerFrame = pRecord->nParticlesPerFrame;
    params.nCount = pRecord->nCount;
    params.vPositionSpread[0] = pRecord->vPositionSpread[0];
    params.vPositionSpread[1] = pRecord->vPositionSpread[1];
    params.vPositionSpread[2] = pRecord->vPositionSpread[2];
    params.nTexture = pRecord->nTexture;
    params.nUnread = pRecord->nUnread;
    params.vBoundingCenter[0] = 0.0f;
    params.vBoundingCenter[1] = 0.0f;
    params.vBoundingCenter[2] = 0.0f;
    params.vBoundingCenter[3] = 1.0f;
    params.vPos[0] = pRecord->vPos[0];
    params.vPos[1] = pRecord->vPos[1];
    params.vPos[2] = pRecord->vPos[2];
    params.vPos[3] = 1.0f;
    params.nUnreadActorId = pRecord->nActorId;
    params.fBurstPhase = pRecord->fBurstPhase;
    params.vWindVelocity[0] = pRecord->vWindVelocity[0];
    params.vWindVelocity[1] = pRecord->vWindVelocity[1];
    params.vWindVelocity[2] = pRecord->vWindVelocity[2];
    params.vWindVelocity[3] = 1.0f;
    params.vAcceleration[0] = pRecord->vAcceleration[0];
    params.vAcceleration[1] = pRecord->vAcceleration[1];
    params.vAcceleration[2] = pRecord->vAcceleration[2];
    params.vAcceleration[3] = 1.0f;
    params.vColorRate[0] = pRecord->vColorRate[0];
    params.vColorRate[1] = pRecord->vColorRate[1];
    params.vColorRate[2] = pRecord->vColorRate[2];
    params.vColorRate[3] = pRecord->vColorRate[3];
    params.vMinColor[0] = pRecord->vMinColor[0];
    params.vMinColor[1] = pRecord->vMinColor[1];
    params.vMinColor[2] = pRecord->vMinColor[2];
    params.vMinColor[3] = pRecord->vMinColor[3];
    params.vMaxColor[0] = pRecord->vMaxColor[0];
    params.vMaxColor[1] = pRecord->vMaxColor[1];
    params.vMaxColor[2] = pRecord->vMaxColor[2];
    params.vMaxColor[3] = pRecord->vMaxColor[3];
    params.vStartColor[0] = pRecord->vStartColor[0];
    params.vStartColor[1] = pRecord->vStartColor[1];
    params.vStartColor[2] = pRecord->vStartColor[2];
    params.vStartColor[3] = pRecord->vStartColor[3];
    params.fDrag = pRecord->fDrag ? pRecord->fDrag : 0.001f;
    params.fMaxSize = pRecord->fMaxSize;
    params.fSizeChangeRate = pRecord->fSizeChangeRate;
    params.fUnreadInvDrag = pRecord->fDrag ? 1.0f / pRecord->fDrag : 1.0f / 0.001f;
    if (uSize == sizeof(PsEmitterRecord)) {
        params.fAlphaIn0 = pRecord->fAlphaIn0;
        params.fAlphaInRate = pRecord->fAlphaInRate;
        params.fRotDrag = pRecord->fRotDrag ? pRecord->fRotDrag : 0.001f;
    } else {
        params.fAlphaIn0 = 0.0f;
        params.fAlphaInRate = 512.0f;
        params.fRotDrag = 0.001f;
    }
    params.fUnreadInvRotDrag = params.fRotDrag ? 1.0f / params.fRotDrag : 1.0f / 0.001f;
    pEmitter = FstPart_CreateEmitter(&params);
    if (pEmitter != NULL) {
        FstPart_AddEmitter(pEmitter);
    }
}

// Makes an emitter from pParams, for FstPart_AddEmitter to start: a new one when its reservoir never runs
// out, else the next of the fixed ones, or NULL when that one is still in use. Changes pParams too: a new
// one's count is cut to the particles it can have alive at once, but not below PSEMITTER_MIN_PARTICLES.
PsEmitter* FstPart_CreateEmitter(ParticleParams* pParams) {
    PsEmitter* pEmitter;
    ParticleCreate create;
    int nBursts;                    // in a lifetime, at most
    f32 fDuration;
    int nCount;

    if (pParams->fBurstPeriod < 1.0f / 60.0f) {
        pParams->fBurstPeriod = 1.0f / 60.0f;
    }
    nBursts = 1.0f + pParams->fLifetime / pParams->fBurstPeriod;
    fDuration = (pParams->fBurstDuration <= 1.0f / 60.0f) ? 1.0f / 60.0f : pParams->fBurstDuration;
    nCount = (int)(pParams->nParticlesPerFrame * (nBursts * (60.0f * fDuration + 1.0f))) + 1;
    if (pParams->nParticleReservoir < 0 && nCount < pParams->nCount) {
        pParams->nCount = nCount;
    }
    if (pParams->nCount < PSEMITTER_MIN_PARTICLES) {
        pParams->nCount = PSEMITTER_MIN_PARTICLES;
    }
    if (pParams->nParticleReservoir >= 0) {
        pParams->nCount = PSEMITTER_POOL_PARTICLES;
    }
    if (pParams->nParticleReservoir < 0) {
        pEmitter = Circular_MemAllocFunc(sizeof(PsEmitter), MEMTYPE_LOW, 64, "UFstPart.c", 967);
        create.bAlloc = 1;
        create.pParams = pParams;
        SD_InitShaderObject(&pEmitter->particles, SD_TYPE_PARTICLE, &create);
    } else {
        if (gPsEmitterPool[gPsEmitterPoolNext]->bInUse != 0) {
            return NULL;
        }
        pEmitter = gPsEmitterPool[gPsEmitterPoolNext];
        if (++gPsEmitterPoolNext == PSEMITTER_POOL_SIZE) {
            gPsEmitterPoolNext = 0;
        }
    }
    if (pEmitter == NULL) {
        return NULL;
    }
    pEmitter->params = *pParams;
    pEmitter->bInUse = 1;
    pEmitter->params.vBoundingCenter[0] = 0.0f;
    pEmitter->params.vBoundingCenter[1] = 0.0f;
    pEmitter->params.vBoundingCenter[2] = 0.0f;
    pEmitter->params.vBoundingCenter[3] = 1.0f;
    if (pEmitter->params.fLifetime) {
        // where a particle can start, and how far its speed, the wind and the acceleration can take it
        pEmitter->params.fBoundingRadius =
            pParams->fMaxSize + (pEmitter->params.fMinRadius + pEmitter->params.fRadiusRange);
        pEmitter->params.fBoundingRadius +=
            (f32)Math_Sqrt(pEmitter->params.vPositionSpread[0] * pEmitter->params.vPositionSpread[0] +
                           pEmitter->params.vPositionSpread[1] * pEmitter->params.vPositionSpread[1] +
                           pEmitter->params.vPositionSpread[2] * pEmitter->params.vPositionSpread[2]);
        pEmitter->params.fBoundingRadius +=
            pEmitter->params.fLifetime *
            (pEmitter->params.fMinSpeed + pEmitter->params.fSpeedRange +
             (f32)Math_Sqrt(LLMath_LengthSquared3(pEmitter->params.vWindVelocity)));
        pEmitter->params.fBoundingRadius += 0.5f * pEmitter->params.fLifetime * pEmitter->params.fLifetime *
                                            (f32)Math_Sqrt(LLMath_LengthSquared3(pParams->vAcceleration));
    }
    pEmitter->pNext = NULL;
    mat44flt_EulerAngles(pEmitter->params.fYaw, pEmitter->params.fPitch, pEmitter->params.fRoll,
                         pEmitter->mToWorld);
    LLMath_CopyVec(pEmitter->params.vPos, pEmitter->mToWorld[3]);
    pEmitter->fLastStep = 0.0f;
    pEmitter->nEmitted = 0;
    if (pEmitter->params.fBurstPhase) {
        pEmitter->fTimeToNextBurst = pEmitter->params.fBurstPhase -
                                     Ter_GetTimeInCycle(gSession.nFrameCount, pEmitter->params.fBurstPeriod);
        if (pEmitter->fTimeToNextBurst < 0.0f) {
            pEmitter->fTimeToNextBurst += pEmitter->params.fBurstPeriod;
        }
    } else {
        pEmitter->fTimeToNextBurst = pEmitter->params.fBurstPhase;
    }
    pEmitter->fBurstTimeLeft = -1.0f;
    LLMath_Add3(pEmitter->mToWorld[3], pEmitter->params.vBoundingCenter, pEmitter->params.vBoundingCenter);
    pEmitter->nUnread = -1;
    pEmitter->params.fMinDispersionAngle = PI / 2 - pEmitter->params.fMinDispersionAngle;
    create.bAlloc = 0;
    create.pParams = pParams;
    SD_InitShaderObject(&pEmitter->particles, SD_TYPE_PARTICLE, &create);
    return pEmitter;
}

// Whether the emitter's sphere is in view. One with a radius over 1000 always counts as in view.
static u32 FstPart_IsEmitterInView(PsEmitter* pEmitter, RC_SRenderCtx* pCamera) {
    Vec4 vCenter;                   // in view space
    Sphere sphere;

    if (pEmitter->params.fBoundingRadius > 1000.0f) {
        return 1;
    }
    LLMath_mat44fltMultiply(pCamera->mModelToView, (Vec4*)pEmitter->params.vBoundingCenter, &vCenter);
    vec4flt_Copy3(&vCenter.x, &sphere.x);
    sphere.radius = pEmitter->params.fBoundingRadius;
    return LLObj_ClipSphere(&sphere, pCamera, CLIP_TO_VIEW) != CLIP_OUT_OF_VIEW;
}

static void FstPart_DrawEmitter(PsEmitter* pEmitter) {
    pEmitter->nFramesSinceDrawn = 0;
    SD_DrawShaderObject(&pEmitter->particles);
}

// Draws the emitters in view, the farthest first, as their particles are blended over what is behind them.
void FstPart_DrawAll(RC_SRenderCtx* pCamera) {
    CA_SCamera* pLens = RC_spGetRenderCtxCamera(pCamera);
    PsEmitter* pEmitter;

    gPsEmitterSortOrigin[0] = pLens->mViewToWorld[3][0];
    gPsEmitterSortOrigin[1] = pLens->mViewToWorld[3][1];
    gPsEmitterSortOrigin[2] = pLens->mViewToWorld[3][2];
    gPsEmitterSortOrigin[3] = 1.0f;
    gpPsEmitterList = FstPart_SortList(gpPsEmitterList, PSEMITTER_NEXT_WORD, FstPart_CompareDistance);
    for (pEmitter = gpPsEmitterList; pEmitter != NULL; pEmitter = pEmitter->pNext) {
        if (!(pEmitter->params.uFlags & PARTICLEPARAMS_FINISHED)
            && FstPart_IsEmitterInView(pEmitter, pCamera)) {
            FstPart_DrawEmitter(pEmitter);
        }
    }
}

// Sorts a linked list of any kind of node and answers its new head. nLink is where a node keeps the next
// one, counted in words; pfnCompare answers above 0 when pA goes after pB. A merge sort: the nodes are dealt
// out to two queues, then runs of 1, 2, 4... are merged between the two pairs of queues until one holds them
// all.
static void* FstPart_SortList(void* pList, int nLink, int (*pfnCompare)(void* pA, void* pB)) {
    PsSortRun aRuns[4];
    int nFrom;
    u32 nSize;
    int nTo;
    PsSortRun* pA;
    PsSortRun* pB;
    u32 nLeftA;                     // what is left of each queue's current run
    u32 nLeftB;
    PsSortRun* pOut;
    PsSortRun* pRun;
    int nRun;
    void* pNode;

    // only the counts say where a queue ends, and queue 1's head is left unset
    nRun = 0;
    aRuns[1].nCount = 0;
    aRuns[0].nCount = 0;
    aRuns[0].pHead = NULL;
    while (pList != NULL) {
        pRun = &aRuns[nRun];
        pNode = ((void**)pList)[nLink];
        nRun ^= 1;
        ((void**)pList)[nLink] = pRun->pHead;
        pRun->pHead = pList;
        pList = pNode;
        pRun->nCount++;
    }
    nFrom = 0;
    nSize = 1;
    while (aRuns[nFrom + 1].nCount != 0) {
        nTo = nFrom ^ 2;
        pA = &aRuns[nFrom];
        pB = pA + 1;
        aRuns[nTo].nCount = aRuns[nTo + 1].nCount = 0;
        while (pA->nCount != 0) {
            pOut = &aRuns[nTo];
            nLeftB = nSize;
            nLeftA = nSize;
            for (;;) {
                if (nLeftA == 0 || pA->nCount == 0) {
                    if (nLeftB == 0 || pB->nCount == 0) {
                        break;
                    }
                    pRun = pB;
                    nLeftB--;
                } else if (nLeftB == 0 || pB->nCount == 0) {
                    pRun = pA;
                    nLeftA--;
                } else if (pfnCompare(pA->pHead, pB->pHead) > 0) {
                    pRun = pB;
                    nLeftB--;
                } else {
                    pRun = pA;
                    nLeftA--;
                }
                pRun->nCount--;
                pNode = pRun->pHead;
                pRun->pHead = ((void**)pNode)[nLink];
                if (pOut->nCount == 0) {
                    pOut->pHead = pNode;
                } else {
                    ((void**)pOut->pTail)[nLink] = pNode;
                }
                pOut->pTail = pNode;
                pOut->nCount++;
            }
            nTo ^= 1;
        }
        nFrom ^= 2;
        nSize *= 2;
    }
    if (aRuns[nFrom].nCount > 1) {
        ((void**)aRuns[nFrom].pTail)[nLink] = NULL;
    }
    return aRuns[nFrom].pHead;
}

// Above 0 when pB is farther from gPsEmitterSortOrigin than pA.
static int FstPart_CompareDistance(void* pA, void* pB) {
    f32 fDistanceA = LLMath_SquareDistanceBetween3(gPsEmitterSortOrigin, ((PsEmitter*)pA)->params.vPos);
    return LLMath_SquareDistanceBetween3(gPsEmitterSortOrigin, ((PsEmitter*)pB)->params.vPos) - fDistanceA;
}

// Puts the emitter on the list, which starts it.
void FstPart_AddEmitter(PsEmitter* pEmitter) {
    pEmitter->pNext = gpPsEmitterList;
    gpPsEmitterList = pEmitter;
}

// src1 plus src2 into dest (x, y and z)
static asm void LLMath_Add3(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}
