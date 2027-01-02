// UFstPart.c: the particle emitters (PsEmitter in include/psmgr.h), which PsBallFx.c and the
// course's emitter actors (DYNOBJ_TYPE_EMITTER) start.

#include "game_types.h"
#include "psmgr.h"
#include "camera.h"
#include "golfer.h"
#include "unsorted/cull.h"
#include "charstate.h"

PsEmitter* gPsEmitterPool[6];
f32 gPsEmitterSortOrigin[4];

s32 gPsEmitterPoolNext;
PsEmitter* gpPsEmitterList;

static void fn_80098BDC(PsEmitter* pEmitter);
static u32  fn_8009912C(PsEmitter* pEmitter, int n, f32 fStep, f32 fLiveStep);
static void* fn_80099C50(void* pList, int nLink, int (*pfnCompare)(void* pA, void* pB));
static int  fn_80099E34(void* pA, void* pB);
static void fn_80099EB4(f32* pA, f32* pB, f32* pOut);

// Make the six fixed emitters, each with a 128-particle system (row 9, the particle shader).
void FstPart_Init(void) {
    ParticleCreate create;
    ParticleParams params;
    int i;

    for (i = 0; i < 6; i++) {
        gPsEmitterPool[i] = Circular_MemAllocFunc(sizeof(PsEmitter), MEMTYPE_LOW, 64, "UFstPart.c", 408);
        gPsEmitterPool[i]->bInUse = 0;
        memset(&params, 0, sizeof(ParticleParams));
        params.nCount = 128;
        create.bAlloc = 1;
        create.pParams = &params;
        SD_InitShaderObject(&gPsEmitterPool[i]->mesh, SD_TYPE_PARTICLE, &create);
    }
}

// Free every emitter on the list, then the six fixed ones.
void FstPart_Shutdown(void) {
    PsEmitter* pEmitter;
    PsEmitter* pDone;
    int i;

    pEmitter = gpPsEmitterList;
    while (pEmitter != NULL) {
        pDone = pEmitter;
        pEmitter = pEmitter->pNext;
        fn_80098BDC(pDone);
    }
    gpPsEmitterList = NULL;
    for (i = 0; i < 6; i++) {
        SD_FreeShaderObject(&gPsEmitterPool[i]->mesh);
        Circular_MemFreeFunc(gPsEmitterPool[i]);
    }
}

static void fn_80098BDC(PsEmitter* pEmitter) {
    pEmitter->bInUse = 0;
    if (pEmitter->params.nParticleReservoir < 0) {
        SD_FreeShaderObject(&pEmitter->mesh);
        Circular_MemFreeFunc(pEmitter);
    }
}

// Free every emitter on the list.
void FstPart_FreeAllEmitters(void) {
    PsEmitter* pEmitter;
    PsEmitter* pNext;

    pEmitter = gpPsEmitterList;
    while (pEmitter != NULL) {
        pNext = pEmitter->pNext;
        fn_80098BDC(pEmitter);
        pEmitter = pNext;
    }
    gpPsEmitterList = NULL;
}

void fn_80098C70(void) {
    gPsEmitterPool[0]->params.uFlags |= PARTICLEPARAMS_FINISHED;
    gPsEmitterPool[1]->params.uFlags |= PARTICLEPARAMS_FINISHED;
    gPsEmitterPool[2]->params.uFlags |= PARTICLEPARAMS_FINISHED;
    gPsEmitterPool[3]->params.uFlags |= PARTICLEPARAMS_FINISHED;
    gPsEmitterPool[4]->params.uFlags |= PARTICLEPARAMS_FINISHED;
    gPsEmitterPool[5]->params.uFlags |= PARTICLEPARAMS_FINISHED;
}

// A new particle's position and velocity (w 1 and 0) for pParams, both in the direction of a random
// turn about y at the angle fMinDispersionAngle above the plane: its distance fMinRadius and speed
// fMinSpeed, each with some random added when a flag says so. Flag 0x200 spreads the position further
// by vPositionSpread (0x400: along a random direction, else by a random -1..1 per axis). Then the
// three values after them.
void fn_80098CDC(ParticleParams* pParams, f32* pPos, f32* pVel, f32* p18, f32* p1C, f32* p20) {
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
        *p18 = 2.0f * PI * Misc_RandFuncf(RANDOM_PRESENTATION);
    } else {
        *p18 = 0.0f;
    }
    if (pParams->uFlags & PARTICLEPARAMS_RANDOM_SPIN) {
        *p1C = pParams->fRotSpeed * -(2.0f * Misc_RandFuncf(RANDOM_PRESENTATION) - 1.0f);
    } else {
        *p1C = pParams->fRotSpeed;
    }
    if (pParams->uFlags & PARTICLEPARAMS_RANDOM_SIZE) {
        *p20 = pParams->fInitialSizeRange * Misc_RandFuncf(RANDOM_PRESENTATION) + pParams->fInitialSize;
    } else {
        *p20 = pParams->fInitialSize;
    }
}

// Emit n particles through the emitter's matrix (ages spread over fAgeSpread), and add n to its
// nEmitted.
static void fn_800990BC(PsEmitter* pEmitter, int n, f32 f10, f32 fAgeSpread) {
    ParticleMsg msg;

    msg.nWhat = PARTICLEMSG_ADD_BURST;
    msg.pParams = &pEmitter->params;
    msg.u.emit.pMtx = pEmitter->mtx;
    msg.u.emit.nCount = n;
    msg.u.emit.fUnreadStep = f10;
    msg.u.emit.fAgeSpread = fAgeSpread;
    SD_FillShaderObject(&pEmitter->mesh, &msg, 1);
    pEmitter->nEmitted += n;
}

// Move the emitter on by fStep: age its particles, turn it by fYawRotSpeed, then emit what is due (a
// timed burst with flag 0x10000 on the first pass; a stream while fBurstTimeLeft runs, restarted each
// time fTimeToNextBurst runs out). Returns 1 when it has no live particles left and has emitted all it
// may (nParticleReservoir). n is not used (FstPart_UpdateAll passes the emitter's nFramesSinceDrawn).
static u32 fn_8009912C(PsEmitter* pEmitter, int n, f32 fStep, f32 fLiveStep) {
    u32 nLive;
    ParticleMsg msg;
    u32 bEmpty;
    f32 fLife;
    f32 fCycles;
    f32 fRate;
    u32 nCount;

    msg.nWhat = PARTICLEMSG_PASS_TIME;
    msg.pParams = &pEmitter->params;
    bEmpty = 0;
    msg.u.age.fCarried = fStep;
    msg.u.age.fStep = fLiveStep;
    msg.u.age.pnLive = &nLive;
    SD_FillShaderObject(&pEmitter->mesh, &msg, 1);
    if (nLive == 0) {
        bEmpty = 1;
    }
    if (pEmitter->params.fYawRotSpeed != 0.0f) {
        pEmitter->params.fYaw += pEmitter->params.fYawRotSpeed * fStep;
        mat44flt_EulerAngles(pEmitter->params.fYaw, pEmitter->params.fPitch, pEmitter->params.fRoll,
                             pEmitter->mtx);
    }
    // fake match: 0U, as EA compares nEmitted unsigned here (cmplwi) but signed against
    // nParticleReservoir below
    if ((pEmitter->params.uFlags & PARTICLEPARAMS_START_FULL) && pEmitter->nEmitted == 0U) {
        fLife = pEmitter->params.fLifetime;
        fCycles = fLife / (0.5f * pEmitter->params.fBurstPeriodRange + pEmitter->params.fBurstPeriod);
        fRate = (pEmitter->params.fBurstDuration <= 1.0f / 60.0f) ? 1.0f
                / 60.0f : pEmitter->params.fBurstDuration;
        nCount = pEmitter->params.nParticlesPerFrame * (fCycles * (60.0f * fRate));
        if (nCount != 0) {
            fn_800990BC(pEmitter, nCount, fStep, fLife);
            bEmpty = 0;
        }
    }
    pEmitter->fTimeToNextBurst -= fStep;
    if (pEmitter->fTimeToNextBurst < 0.0f) {
        pEmitter->fTimeToNextBurst += pEmitter->params.fBurstPeriodRange
                * Misc_RandFuncf(RANDOM_PRESENTATION) + pEmitter->params.fBurstPeriod;
        pEmitter->fBurstTimeLeft = pEmitter->params.fBurstDuration;
    }
    if (pEmitter->fBurstTimeLeft >= 0.0f) {
        pEmitter->fBurstTimeLeft = pEmitter->fBurstTimeLeft - fStep;
        if (pEmitter->params.nParticleReservoir < 0 || pEmitter->nEmitted
            < pEmitter->params.nParticleReservoir) {
            fn_800990BC(pEmitter, pEmitter->params.nParticlesPerFrame, fStep, 0.0f);
            bEmpty = 0;
        }
    }
    return bEmpty && pEmitter->params.nParticleReservoir >= 0 && pEmitter->nEmitted
            >= pEmitter->params.nParticleReservoir;
}

// Move every emitter on the list on by fTime (one with flag 0x2000 only while it was drawn in the
// last 119 passes). One that fn_8009912C reports (flag 0x80000000) is marked 0x40000000 on the
// next pass and freed and unlinked on the one after.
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
                fn_80098BDC(pEmitter);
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
                if (fn_8009912C(pEmitter, pEmitter->nFramesSinceDrawn++, fTime, fTime
                                + pEmitter->fLastStep)) {
                    pEmitter->params.uFlags |= PARTICLEPARAMS_FINISHED;
                }
                pEmitter->fLastStep = fTime;
            }
            pPrev = pEmitter;
        }
        pEmitter = pNext;
    }
}

// Start the emitter a stream record (uSize bytes: 0xFC, or 0xF0 without fAlphaIn0..fRotDrag) places,
// unless its flags keep it out of this view mode.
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
    if (uSize != 0xFC && uSize != 0xF0) {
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
    if (uSize == 0xFC) {
        params.fAlphaIn0 = pRecord->fAlphaIn0;
        params.fAlphaInRate = pRecord->fAlphaInRate;
        params.fRotDrag = pRecord->fRotDrag ? pRecord->fRotDrag : 0.001f;
    } else {
        params.fAlphaIn0 = 0.0f;
        params.fAlphaInRate = 512.0f;
        params.fRotDrag = 0.001f;
    }
    params.fUnreadInvRotDrag = params.fRotDrag ? 1.0f / params.fRotDrag : 1.0f / 0.001f;
    pEmitter = fn_80099758(&params);
    if (pEmitter != NULL) {
        fn_80099EA4(pEmitter);
    }
}

// Make an emitter from pParams (not yet listed): a new one when pParams->nParticleReservoir is below
// 0, else the next of the six fixed ones (NULL when that one is still in use). Its particle count is
// capped to what its settings can have alive at once, but kept at 16 or more (a fixed one's is always
// 128).
PsEmitter* fn_80099758(ParticleParams* pParams) {
    PsEmitter* pEmitter;
    ParticleCreate create;
    int nFrames;
    f32 fRate;
    int nCount;

    if (pParams->fBurstPeriod < 1.0f / 60.0f) {
        pParams->fBurstPeriod = 1.0f / 60.0f;
    }
    nFrames = 1.0f + pParams->fLifetime / pParams->fBurstPeriod;
    fRate = (pParams->fBurstDuration <= 1.0f / 60.0f) ? 1.0f / 60.0f : pParams->fBurstDuration;
    nCount = (int)(pParams->nParticlesPerFrame * (nFrames * (60.0f * fRate + 1.0f))) + 1;
    if (pParams->nParticleReservoir < 0 && nCount < pParams->nCount) {
        pParams->nCount = nCount;
    }
    if (pParams->nCount < 16) {
        pParams->nCount = 16;
    }
    if (pParams->nParticleReservoir >= 0) {
        pParams->nCount = 128;
    }
    if (pParams->nParticleReservoir < 0) {
        pEmitter = Circular_MemAllocFunc(sizeof(PsEmitter), MEMTYPE_LOW, 64, "UFstPart.c", 967);
        create.bAlloc = 1;
        create.pParams = pParams;
        SD_InitShaderObject(&pEmitter->mesh, SD_TYPE_PARTICLE, &create);
    } else {
        if (gPsEmitterPool[gPsEmitterPoolNext]->bInUse != 0) {
            return NULL;
        }
        pEmitter = gPsEmitterPool[gPsEmitterPoolNext];
        if (++gPsEmitterPoolNext == 6) {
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
        pEmitter->params.fBoundingRadius = pParams->fMaxSize
                + (pEmitter->params.fMinRadius + pEmitter->params.fRadiusRange);
        pEmitter->params.fBoundingRadius += (f32)Math_Sqrt(pEmitter->params.vPositionSpread[0]
                                                           * pEmitter->params.vPositionSpread[0]
                                                 + pEmitter->params.vPositionSpread[1]
                                                         * pEmitter->params.vPositionSpread[1]
                                                 + pEmitter->params.vPositionSpread[2]
                                                         * pEmitter->params.vPositionSpread[2]);
        pEmitter->params.fBoundingRadius += pEmitter->params.fLifetime
                              * (pEmitter->params.fMinSpeed + pEmitter->params.fSpeedRange
                                 + (f32)Math_Sqrt(LLMath_LengthSquared3(pEmitter->params.vWindVelocity)));
        pEmitter->params.fBoundingRadius += 0.5f * pEmitter->params.fLifetime * pEmitter->params.fLifetime
                              * (f32)Math_Sqrt(LLMath_LengthSquared3(pParams->vAcceleration));
    }
    pEmitter->pNext = NULL;
    mat44flt_EulerAngles(pEmitter->params.fYaw, pEmitter->params.fPitch, pEmitter->params.fRoll,
                         pEmitter->mtx);
    LLMath_CopyVec(pEmitter->params.vPos, pEmitter->mtx[3]);
    pEmitter->fLastStep = 0.0f;
    pEmitter->nEmitted = 0;
    if (pEmitter->params.fBurstPhase) {
        pEmitter->fTimeToNextBurst = pEmitter->params.fBurstPhase
                - Ter_GetTimeInCycle(gSession.nFrameCount, pEmitter->params.fBurstPeriod);
        if (pEmitter->fTimeToNextBurst < 0.0f) {
            pEmitter->fTimeToNextBurst += pEmitter->params.fBurstPeriod;
        }
    } else {
        pEmitter->fTimeToNextBurst = pEmitter->params.fBurstPhase;
    }
    pEmitter->fBurstTimeLeft = -1.0f;
    fn_80099EB4(pEmitter->mtx[3], pEmitter->params.vBoundingCenter, pEmitter->params.vBoundingCenter);
    pEmitter->nUnread = -1;
    pEmitter->params.fMinDispersionAngle = PI / 2 - pEmitter->params.fMinDispersionAngle;
    create.bAlloc = 0;
    create.pParams = pParams;
    SD_InitShaderObject(&pEmitter->mesh, SD_TYPE_PARTICLE, &create);
    return pEmitter;
}

// Whether FstPart_DrawAll passes the emitter: always with a radius over 1000, else unless LLObj_ClipSphere
// gives 2 for its sphere (params.vBoundingCenter in view space, radius params.fBoundingRadius).
static u32 fn_80099AE4(PsEmitter* pEmitter, Camera* pCamera) {
    Vec4 vView;
    Sphere sphere;

    if (pEmitter->params.fBoundingRadius > 1000.0f) {
        return 1;
    }
    LLMath_mat44fltMultiply(pCamera->mModelToView, (Vec4*)pEmitter->params.vBoundingCenter, &vView);
    Vec3Copy(&vView.x, &sphere.x);
    sphere.radius = pEmitter->params.fBoundingRadius;
    return LLObj_ClipSphere(&sphere, pCamera, CLIP_TO_VIEW) != CLIP_OUT_OF_VIEW;
}

static void fn_80099B74(PsEmitter* pEmitter) {
    pEmitter->nFramesSinceDrawn = 0;
    SD_DrawShaderObject(&pEmitter->mesh);
}

// Sort the emitters by their distance from pCamera's lens (fn_80099E34), then fn_80099B74 each
// one fn_80099AE4 passes (skipping those with flag 0x80000000).
void FstPart_DrawAll(Camera* pCamera) {
    CA_SCamera* pLens = RC_spGetRenderCtxCamera(pCamera);
    PsEmitter* pEmitter;

    gPsEmitterSortOrigin[0] = pLens->mViewToWorld[3][0];
    gPsEmitterSortOrigin[1] = pLens->mViewToWorld[3][1];
    gPsEmitterSortOrigin[2] = pLens->mViewToWorld[3][2];
    gPsEmitterSortOrigin[3] = 1.0f;
    // 16 is pNext's index in words
    gpPsEmitterList = fn_80099C50(gpPsEmitterList, 16, fn_80099E34);
    for (pEmitter = gpPsEmitterList; pEmitter != NULL; pEmitter = pEmitter->pNext) {
        if (!(pEmitter->params.uFlags & PARTICLEPARAMS_FINISHED) && fn_80099AE4(pEmitter, pCamera)) {
            fn_80099B74(pEmitter);
        }
    }
}

// Sort a list whose nodes link through their word nLink, in pfnCompare's order (a node goes after
// one it compares above 0 with): a merge sort that deals the nodes out to two queues, then merges
// runs of 1, 2, 4... between the pairs of queues until one queue holds them all.
static void* fn_80099C50(void* pList, int nLink, int (*pfnCompare)(void* pA, void* pB)) {
    PsSortRun aRun[4];
    int iFrom;
    u32 nSize;
    int iTo;
    PsSortRun* pA;
    PsSortRun* pB;
    u32 nA;
    u32 nB;
    PsSortRun* pOut;
    PsSortRun* pRun;
    int iRun;
    void* pNode;

    // Deal the nodes out to queues 0 and 1. Queue 1's head is never set: only the counts are
    // trusted, so the first node dealt to it keeps a stale link.
    iRun = 0;
    aRun[1].nCount = 0;
    aRun[0].nCount = 0;
    aRun[0].pHead = NULL;
    while (pList != NULL) {
        pRun = &aRun[iRun];
        pNode = ((void**)pList)[nLink];
        iRun ^= 1;
        ((void**)pList)[nLink] = pRun->pHead;
        pRun->pHead = pList;
        pList = pNode;
        pRun->nCount++;
    }
    iFrom = 0;
    nSize = 1;
    while (aRun[iFrom + 1].nCount != 0) {
        iTo = iFrom ^ 2;
        pA = &aRun[iFrom];
        pB = pA + 1;
        aRun[iTo].nCount = aRun[iTo + 1].nCount = 0;
        while (pA->nCount != 0) {
            pOut = &aRun[iTo];
            nB = nSize;
            nA = nSize;
            for (;;) {
                if (nA == 0 || pA->nCount == 0) {
                    if (nB == 0 || pB->nCount == 0) {
                        break;
                    }
                    pRun = pB;
                    nB--;
                } else if (nB == 0 || pB->nCount == 0) {
                    pRun = pA;
                    nA--;
                } else if (pfnCompare(pA->pHead, pB->pHead) > 0) {
                    pRun = pB;
                    nB--;
                } else {
                    pRun = pA;
                    nA--;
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
            iTo ^= 1;
        }
        iFrom ^= 2;
        nSize *= 2;
    }
    if (aRun[iFrom].nCount > 1) {
        ((void**)aRun[iFrom].pTail)[nLink] = NULL;
    }
    return aRun[iFrom].pHead;
}

// FstPart_DrawAll's sort order: pB's squared distance from gPsEmitterSortOrigin minus pA's.
static int fn_80099E34(void* pA, void* pB) {
    f32 fA = LLMath_SquareDistanceBetween3(gPsEmitterSortOrigin, ((PsEmitter*)pA)->params.vPos);
    return LLMath_SquareDistanceBetween3(gPsEmitterSortOrigin, ((PsEmitter*)pB)->params.vPos) - fA;
}

void fn_80099EA4(PsEmitter* pEmitter) {
    pEmitter->pNext = gpPsEmitterList;
    gpPsEmitterList = pEmitter;
}

// b + a into out (three floats); the same as Ball.c's Ball_Vec3Add.
static asm void fn_80099EB4(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 1, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 1, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 1, 0
    blr
}
