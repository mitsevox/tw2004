// GoShaderObject_Particle_Gc.c: the particle shader object: the buffers every particle system shares, and
// how a system's particles are emitted, aged and drawn.

#include "engine.h"
#include "gx.h"
#include "camera.h"
#include "terrain.h"
#include "psmgr.h"
#include "unsorted/cull.h"

ParticleBuffers gParticleBuffers;
ParticleBuffers* gpParticleBuffers = &gParticleBuffers;

static void Particle_GXTexCoord2f32(f32 s, f32 t);
static void Particle_GXColor4u8(int r, int g, int b, int a);
static void Particle_GXPosition3f32(f32 x, f32 y, f32 z);

void SD_vShaderObject_Particle_Type_Init(void) {
    gpParticleBuffers->apVerts[0] =
        Circular_MemAllocFunc(PARTICLE_MAX_PARTICLES * sizeof(ParticleVertex), MEMTYPE_LOW, 32,
                              "GoShaderObject_Particle_Gc.c", 109);
    gpParticleBuffers->apVerts[1] =
        Circular_MemAllocFunc(PARTICLE_MAX_PARTICLES * sizeof(ParticleVertex), MEMTYPE_LOW, 32,
                              "GoShaderObject_Particle_Gc.c", 111);
    gpParticleBuffers->apAges[0] =
        Circular_MemAllocFunc(PARTICLE_MAX_PARTICLES * sizeof(f32), MEMTYPE_LOW, 32,
                              "GoShaderObject_Particle_Gc.c", 113);
    gpParticleBuffers->apAges[1] =
        Circular_MemAllocFunc(PARTICLE_MAX_PARTICLES * sizeof(f32), MEMTYPE_LOW, 32,
                              "GoShaderObject_Particle_Gc.c", 115);
    gpParticleBuffers->nNextParticle = 0;
    gpParticleBuffers->nDrawBuffer = 0;
}

void SD_vShaderObject_Particle_Type_Close(void) {
    gpParticleBuffers->nNextParticle = 0;
    gpParticleBuffers->nDrawBuffer = 0;
    Circular_MemFreeFunc(gpParticleBuffers->apVerts[0]);
    Circular_MemFreeFunc(gpParticleBuffers->apVerts[1]);
    Circular_MemFreeFunc(gpParticleBuffers->apAges[0]);
    Circular_MemFreeFunc(gpParticleBuffers->apAges[1]);
}

void SD_vShaderObject_Particle_Type_BeginFrame(void) {
}

void SD_vShaderObject_Particle_Type_EndFrame(void) {
    gpParticleBuffers->nDrawBuffer = 1 - gpParticleBuffers->nDrawBuffer;
}

// With bAlloc set, allocates the system and gives it the next run of particles in the buffers; without, fills
// it in from its settings, which is done again each time one of the fixed emitters is started.
void SD_vShaderObject_Particle_Dynamic_Init(ParticleObject* pObject, ParticleCreate* pCreate) {
    ParticleSystem* pSys;

    if (pCreate->bAlloc) {
        pObject->pData = Circular_MemAllocFunc(sizeof(ParticleSystem), MEMTYPE_LOW, 32,
                                               "GoShaderObject_Particle_Gc.c", 201);
        ((ParticleSystem*)pObject->pData)->nFirst = gpParticleBuffers->nNextParticle;
        gpParticleBuffers->nNextParticle += pCreate->pParams->nCount;
        return;
    }
    pSys = pObject->pData;
    pSys->nTexture = pCreate->pParams->nTexture;
    TG_iFindTextureGroupAndTexture(FEtm_PackName(gPsMgrTextureNames[pSys->nTexture]), &pSys->pBank,
                                   &pSys->pTex);
    pSys->nCount = pCreate->pParams->nCount;
    pSys->uFlags = pCreate->pParams->uFlags;
    pSys->aStarts[0] = 0;
    pSys->aLiveCounts[0] = 0;
    pSys->aStarts[1] = 0;
    pSys->aLiveCounts[1] = 0;
    LLMath_CopyVec(pCreate->pParams->vColorRate, pSys->shape.vColorRate);
    LLMath_CopyVec(pCreate->pParams->vMinColor, pSys->shape.vMinColor);
    LLMath_CopyVec(pCreate->pParams->vMaxColor, pSys->shape.vMaxColor);
    LLMath_CopyVec(pCreate->pParams->vStartColor, pSys->shape.vStartColor);
    pSys->shape.fAlphaIn0 = pCreate->pParams->fAlphaIn0;
    pSys->shape.fAlphaInRate = pCreate->pParams->fAlphaInRate;
    LLMath_Scale(1.0f / 256.0f, pSys->shape.vColorRate, pSys->shape.vColorRate);
    LLMath_Scale(1.0f / 256.0f, pSys->shape.vMinColor, pSys->shape.vMinColor);
    LLMath_Scale(1.0f / 256.0f, pSys->shape.vMaxColor, pSys->shape.vMaxColor);
    LLMath_Scale(1.0f / 256.0f, pSys->shape.vStartColor, pSys->shape.vStartColor);
    pSys->shape.fAlphaIn0 = pSys->shape.fAlphaIn0 / 256.0f;
    pSys->shape.fAlphaInRate = pSys->shape.fAlphaInRate / 256.0f;
    pSys->shape.fSizeChangeRate = 1.4142f * pCreate->pParams->fSizeChangeRate;
    pSys->shape.fMaxSize = 1.4142f * pCreate->pParams->fMaxSize;
    pSys->shape.fQuarterDrag = 0.25f * pCreate->pParams->fDrag;
    pSys->shape.fInvDrag = 1.0f / pCreate->pParams->fDrag;
    pSys->shape.fUnreadInvTwoPi = 1.0f / (2.0f * PI);
    pSys->shape.fUnreadHalf = 0.5f;
    LLMath_AddScale(pCreate->pParams->vAcceleration, pCreate->pParams->vWindVelocity,
                    pCreate->pParams->fDrag, pSys->shape.vTerminalVelocity);
    LLMath_Scale(pSys->shape.fInvDrag, pSys->shape.vTerminalVelocity, pSys->shape.vTerminalVelocity);
    pSys->shape.vTerminalVelocity[3] = 0.0f;
    pSys->shape.aUnreadSin[0] = 2.0f * PI;
    pSys->shape.aUnreadSin[1] = -(2.0f * PI) * (2.0f * PI) * (2.0f * PI) / 6.0f;
    pSys->shape.aUnreadSin[2] = (2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI) / 120.0f;
    pSys->shape.aUnreadSin[3] = -(2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI)
                          * (2.0f * PI) * (2.0f * PI) / 5040.0f;
    pSys->shape.aUnreadCos[0] = 1.0f;
    pSys->shape.aUnreadCos[1] = -(2.0f * PI) * (2.0f * PI) / 2.0f;
    pSys->shape.aUnreadCos[2] = (2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI) / 24.0f;
    pSys->shape.aUnreadCos[3] = -(2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI)
                          * (2.0f * PI) / 720.0f;
}

// The system's run of particles is given back, and with it every run given out later.
void SD_vShaderObject_Particle_Dynamic_Close(ParticleObject* pObject) {
    ParticleSystem* pSys = pObject->pData;

    if (gpParticleBuffers->nNextParticle > pSys->nFirst) {
        gpParticleBuffers->nNextParticle = pSys->nFirst;
    }
    Circular_MemFreeFunc(pSys);
}

// A color channel, 0..1, as the vertex color's byte.
static inline u8 Particle_GetColorByte(f32 fChannel) {
    return 255.0f * fChannel;
}

// Draws nParticles particles, each a textured quad that faces the camera and is worked out from the
// particle's start and its age. Drag eases its velocity from the one it started with to the terminal one,
// (1 + fQuarterDrag * age)^-4 standing in for e^(-drag * age). Its size, color and alpha change at a steady
// rate, within limits, and it turns. One behind the camera is skipped.
static void Particle_DrawParticles(f32 (*pMtx)[4], ParticleShape* pShape, ParticleVertex* pVerts, f32* pAges,
                                   u32 nParticles) {
    f32 fSin;
    f32 fDiff;
    f32 fBase;
    u8 nBlue;
    f32 fBlue;
    f32 fRed;
    f32 fAge;
    u32 i;
    f32 fSize;
    u8 uAlpha;
    f32 fEase;
    f32 fAngle;
    f32 fAlpha;
    f32 fGreen;
    f32 mQuad[3][4];
    f32 fFade;
    Vec4 vPos;
    u8 nRed;
    u8 nGreen;
    f32 fCos;

    vPos.w = 1.0f;
    mQuad[0][2] = 0.0f;
    mQuad[1][2] = 0.0f;
    mQuad[2][0] = 0.0f;
    mQuad[2][1] = 0.0f;
    mQuad[2][2] = -1.0f;
    for (i = 0; i < nParticles; i++) {
        fAge = *pAges;
        fEase = pShape->fQuarterDrag * fAge + 1.0f;
        fEase = fEase * fEase;
        fEase = fEase * fEase;
        fBase = pVerts->vVel[0] * pShape->fInvDrag;
        fDiff = fBase - pShape->vTerminalVelocity[0] * pShape->fInvDrag;
        fBase = pShape->vTerminalVelocity[0] * fAge + pVerts->vPos[0];
        vPos.x = fBase + fDiff - (1.0f / fEase) * fDiff;
        fBase = pVerts->vVel[1] * pShape->fInvDrag;
        fDiff = fBase - pShape->vTerminalVelocity[1] * pShape->fInvDrag;
        fBase = pShape->vTerminalVelocity[1] * fAge + pVerts->vPos[1];
        vPos.y = fBase + fDiff - (1.0f / fEase) * fDiff;
        fBase = pVerts->vVel[2] * pShape->fInvDrag;
        fDiff = fBase - pShape->vTerminalVelocity[2] * pShape->fInvDrag;
        fBase = pShape->vTerminalVelocity[2] * fAge + pVerts->vPos[2];
        vPos.z = fBase + fDiff - (1.0f / fEase) * fDiff;
        LLMath_mat44fltMultiply(pMtx, &vPos, &vPos);
        if (vPos.z > 0.0f) {
            fSize = pShape->fSizeChangeRate * fAge + pVerts->fInitialSize;
            fSize = MIN(fSize, pShape->fMaxSize);
            fRed = MAX(pShape->vColorRate[0] * fAge + pShape->vStartColor[0], pShape->vMinColor[0]);
            nRed = Particle_GetColorByte((fRed < pShape->vMinColor[0]) ? pShape->vMinColor[0]
                                         : (fRed > pShape->vMaxColor[0]) ? pShape->vMaxColor[0] : fRed);
            fGreen = MAX(pShape->vColorRate[1] * fAge + pShape->vStartColor[1], pShape->vMinColor[1]);
            nGreen = Particle_GetColorByte((fGreen < pShape->vMinColor[1]) ? pShape->vMinColor[1]
                                         : (fGreen > pShape->vMaxColor[1]) ? pShape->vMaxColor[1] : fGreen);
            fBlue = MAX(pShape->vColorRate[2] * fAge + pShape->vStartColor[2], pShape->vMinColor[2]);
            nBlue = Particle_GetColorByte((fBlue < pShape->vMinColor[2]) ? pShape->vMinColor[2]
                                         : (fBlue > pShape->vMaxColor[2]) ? pShape->vMaxColor[2] : fBlue);
            fAlpha = MAX(pShape->vColorRate[3] * fAge + pShape->vStartColor[3], pShape->vMinColor[3]);
            uAlpha = 128.0f * ((fAlpha < pShape->vMinColor[3]) ? pShape->vMinColor[3]
                               : (fAlpha > pShape->vMaxColor[3]) ? pShape->vMaxColor[3] : fAlpha);
            fFade = MIN(uAlpha, 128.0f * (pShape->fAlphaInRate * fAge + pShape->fAlphaIn0));
            fAngle = pVerts->fRotSpeed * fAge + pVerts->fInitialAngle;
            fAngle = fAngle / (2.0f * PI);
            fSin = sinf(fAngle);
            fCos = cosf(fAngle);
            mQuad[0][0] = -fCos;
            mQuad[0][1] = fSin;
            mQuad[0][3] = -vPos.x;
            mQuad[1][0] = fSin;
            mQuad[1][1] = fCos;
            mQuad[1][3] = vPos.y;
            mQuad[2][3] = -vPos.z;
            GXLoadPosMtxImm(mQuad, GX_PNMTX0);
            GXBegin(GX_QUADS, GX_VTXFMT4, 4);
            Particle_GXPosition3f32(-fSize, -fSize, 0.0f);
            Particle_GXColor4u8(nRed, nGreen, nBlue, (u8)fFade);
            Particle_GXTexCoord2f32(1.0f, 1.0f);
            Particle_GXPosition3f32(fSize, -fSize, 0.0f);
            Particle_GXColor4u8(nRed, nGreen, nBlue, (u8)fFade);
            Particle_GXTexCoord2f32(0.0f, 1.0f);
            Particle_GXPosition3f32(fSize, fSize, 0.0f);
            Particle_GXColor4u8(nRed, nGreen, nBlue, (u8)fFade);
            Particle_GXTexCoord2f32(0.0f, 0.0f);
            Particle_GXPosition3f32(-fSize, fSize, 0.0f);
            Particle_GXColor4u8(nRed, nGreen, nBlue, (u8)fFade);
            Particle_GXTexCoord2f32(1.0f, 0.0f);
            pVerts++;
            pAges++;
            GxUtil_End();
        } else {
            pVerts++;
            pAges++;
        }
    }
}

// Draws the live particles of the buffer whose turn it is, in two parts when they wrap past the end of the
// system's run.
void SD_vShaderObject_Particle_Dynamic_Render(ParticleObject* pObject) {
    int nBuffer;
    u32 nLive;
    u32 nStart;
    ParticleSystem* pSys;
    RC_SRenderCtx* pCamera;
    ParticleVertex* pVerts;
    f32* pAges;
    int nFirstPart;                 // how many fit before the run's end

    pSys = pObject->pData;
    nBuffer = gpParticleBuffers->nDrawBuffer;
    nLive = pSys->aLiveCounts[nBuffer];
    nStart = pSys->aStarts[nBuffer];
    if (nLive != 0) {
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
        DS_vEnableZBufferUpdate(0);
        RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_FOG | DS_DRAW_BLENDED);
        RenderState_SetBankTexture(pSys->pBank, pSys->pTex);
        if (pSys->uFlags & PARTICLEPARAMS_BLEND_ADD) {
            RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_ONE);
        } else if (pSys->uFlags & PARTICLEPARAMS_BLEND_SUBTRACT) {
            RenderState_SetBlendFactors(GX_BL_ONE, GX_BL_ONE);
        } else {
            RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
        }
        RenderState_SetClipMode(GX_CLIP_ENABLE);
        RenderState_Flush();
        pCamera = RC_spGetCurrentRenderCtx();
        GXClearVtxDesc();
        GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
        GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
        GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
        GXInvalidateVtxCache();
        pVerts = gpParticleBuffers->apVerts[nBuffer] + pSys->nFirst + nStart;
        pAges = gpParticleBuffers->apAges[nBuffer] + pSys->nFirst + nStart;
        nFirstPart = pSys->nCount - nStart;
        nFirstPart = MIN(nLive, nFirstPart);
        Particle_DrawParticles(pCamera->mModelToView, &pSys->shape, pVerts, pAges, nFirstPart);
        nFirstPart = pSys->nCount - nStart;
        if (nLive > nFirstPart) {
            pVerts = gpParticleBuffers->apVerts[nBuffer] + pSys->nFirst;
            pAges = gpParticleBuffers->apAges[nBuffer] + pSys->nFirst;
            Particle_DrawParticles(pCamera->mModelToView, &pSys->shape, pVerts, pAges, nLive - nFirstPart);
        }
        DS_vEnableZBufferUpdate(1);
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
        RenderState_Flush();
    }
}

// Brings the buffer not being drawn up to date. Its own live particles age, and those past the lifetime
// (the first of them, as they are in the order they were emitted) are dropped. Those emitted into the other
// buffer since are then copied over and aged.
static void Particle_PassTime(ParticleObject* pObject, ParticleMsg* pMsg) {
    f32* pAge;
    u32 nStart;
    u32 i;
    u32 nEnd;
    ParticleSystem* pSys;
    ParticleVertex* pSrc;
    int nOther;
    f32 fAge;
    u32 nLeft;
    ParticleVertex* pDst;
    u32 nLive;
    int nBuffer;
    u32 nDead;

    nDead = 0;
    pSys = pObject->pData;
    nBuffer = 1 - gpParticleBuffers->nDrawBuffer;
    nStart = pSys->aStarts[nBuffer];
    nLive = pSys->aLiveCounts[nBuffer];
    i = nStart;
    for (nLeft = nLive; nLeft != 0; nLeft--) {
        pAge = gpParticleBuffers->apAges[nBuffer] + pSys->nFirst + i;
        fAge = *pAge + pMsg->u.age.fStep;
        if (fAge > pMsg->pParams->fLifetime) {
            nDead++;
        } else {
            *pAge = fAge;
        }
        if (++i == pSys->nCount) {
            i = 0;
        }
    }
    if (nDead != 0) {
        nStart += nDead;
        if (nStart >= pSys->nCount) {
            nStart -= pSys->nCount;
        }
        nLive -= nDead;
    }
    nOther = 1 - nBuffer;
    nEnd = pSys->aStarts[nOther] + pSys->aLiveCounts[nOther];
    if (nEnd >= pSys->nCount) {
        nEnd -= pSys->nCount;
    }
    while (i != nEnd) {
        pAge = gpParticleBuffers->apAges[nOther] + pSys->nFirst + i;
        *(gpParticleBuffers->apAges[nBuffer] + pSys->nFirst + i) = *pAge + pMsg->u.age.fCarried;
        // four slots for each particle, its own and the next three
        pSrc = gpParticleBuffers->apVerts[nOther] + pSys->nFirst + i;
        pDst = gpParticleBuffers->apVerts[nBuffer] + pSys->nFirst + i;
        pDst[0] = pSrc[0];
        pDst[1] = pSrc[1];
        pDst[2] = pSrc[2];
        pDst[3] = pSrc[3];
        if (++i == pSys->nCount) {
            i = 0;
        }
        nLive++;
    }
    pSys->aStarts[nBuffer] = nStart;
    pSys->aLiveCounts[nBuffer] = nLive;
    *pMsg->u.age.pnLive = nLive;
}

// Emits pMsg's particles after the live ones of the buffer not being drawn, or as many as leave one slot
// free. Their ages are spread evenly from fAgeSpread down. Each starts at a new position and velocity,
// unless PARTICLEPARAMS_KEEP_PARTICLES leaves it what its slot held before.
static void Particle_AddBurst(ParticleObject* pObject, ParticleMsg* pMsg) {
    u32 i;
    u32 nTotal;
    ParticleSystem* pSys;
    ParticleVertex* pVert;
    int nBuffer;
    int nFree;
    f32 fAge;
    Vec4 vTemp;

    pSys = pObject->pData;
    nBuffer = 1 - gpParticleBuffers->nDrawBuffer;
    nFree = pSys->nCount - pSys->aLiveCounts[nBuffer];
    if (nFree <= 1 || pMsg->u.emit.nCount == 0) {
        return;
    }
    if (pMsg->u.emit.nCount > nFree - 1) {
        pMsg->u.emit.nCount = nFree - 1;
    }
    i = pSys->aStarts[nBuffer] + pSys->aLiveCounts[nBuffer];
    if (i >= pSys->nCount) {
        i -= pSys->nCount;
    }
    pSys->aLiveCounts[nBuffer] += (u16)pMsg->u.emit.nCount;
    nTotal = pMsg->u.emit.nCount;
    do {
        if (pMsg->u.emit.fAgeSpread) {
            fAge = pMsg->u.emit.fAgeSpread * ((f32)pMsg->u.emit.nCount / (f32)nTotal);
        } else {
            fAge = 0.0f;
        }
        *(gpParticleBuffers->apAges[nBuffer] + pSys->nFirst + i) = fAge;
        pVert = gpParticleBuffers->apVerts[nBuffer] + pSys->nFirst + i;
        if (!(pMsg->pParams->uFlags & PARTICLEPARAMS_KEEP_PARTICLES) ||
            pVert->fInitialAngle == PARTICLEVERTEX_NEW_ANGLE) {
            FstPart_InitParticle(pMsg->pParams, pVert->vPos, pVert->vVel, &pVert->fInitialAngle,
                                 &pVert->fRotSpeed, &pVert->fInitialSize);
            pVert->fInitialSize *= 1.4142f;
            vTemp.x = pVert->vPos[0];
            vTemp.y = pVert->vPos[1];
            vTemp.z = pVert->vPos[2];
            vTemp.w = 1.0f;
            LLMath_mat44fltMultiply(pMsg->u.emit.pMtx, &vTemp, &vTemp);
            vec4flt_Copy3(&vTemp.x, pVert->vPos);
            vTemp.x = pVert->vVel[0];
            vTemp.y = pVert->vVel[1];
            vTemp.z = pVert->vVel[2];
            vTemp.w = 1.0f;
            LLMath_mat44fltMultiply33(pMsg->u.emit.pMtx, &vTemp.x, &vTemp.x);
            vec4flt_Copy3(&vTemp.x, pVert->vVel);
            // copies for the next three slots
            Mem_cpy(pVert + 1, pVert, sizeof(ParticleVertex));
            Mem_cpy(pVert + 2, pVert, 2 * sizeof(ParticleVertex));
        }
        if (++i == pSys->nCount) {
            i = 0;
        }
        pMsg->u.emit.nCount--;
    } while (pMsg->u.emit.nCount != 0);
}

void SD_vShaderObject_Particle_Dynamic_Refresh(ParticleObject* pObject, ParticleMsg* pMsg) {
    switch (pMsg->nWhat) {
    case PARTICLEMSG_PASS_TIME:
        Particle_PassTime(pObject, pMsg);
        break;
    case PARTICLEMSG_ADD_BURST:
        Particle_AddBurst(pObject, pMsg);
        break;
    }
}

// The SDK's GXTexCoord2f32, GXColor4u8 and GXPosition3f32 inlines compiled out of line: each writes one
// part of a vertex.
static void Particle_GXTexCoord2f32(f32 s, f32 t) {
    GXWGFifo.f32 = s;
    GXWGFifo.f32 = t;
}

static void Particle_GXColor4u8(int r, int g, int b, int a) {
    GXWGFifo.u8 = r;
    GXWGFifo.u8 = g;
    GXWGFifo.u8 = b;
    GXWGFifo.u8 = a;
}

static void Particle_GXPosition3f32(f32 x, f32 y, f32 z) {
    GXWGFifo.f32 = x;
    GXWGFifo.f32 = y;
    GXWGFifo.f32 = z;
}
