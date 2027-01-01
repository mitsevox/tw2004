// GoShaderObject_Particle_Gc.c: the particle shader's buffers and drawing, and at its end the
// game's main-memory heap (made from the OS arena by Mem_InitOnce) and a clock with five
// stopwatches that the main loop, golfer, UI and audio code time things with.

#include "engine.h"
#include "gx.h"
#include "camera.h"
#include "terrain.h"
#include "psmgr.h"
#include "unsorted/cull.h"

// The main-memory heap's globals (Mem_InitOnce, Mem_AllocFunc).
s32 lbl_80281F68;                       // the heap's size
int lbl_80281F64;                       // the heap
u8* lbl_80281F60;                       // the end of the last block allocated
u32 lbl_80281F5C;                       // the most ever allocated
u32 lbl_80281F58;                       // allocated now, headers and padding included

ParticleBuffers gParticleBuffers;
ParticleBuffers* gpParticleBuffers = &gParticleBuffers;

// The particles' four buffers, two of 90000 bytes and two of 10000.
void fn_8009414C(void) {
    gpParticleBuffers->apBuffers[0] = Circular_MemAllocFunc(90000, MEMTYPE_LOW, 32,
                                                       "GoShaderObject_Particle_Gc.c", 109);
    gpParticleBuffers->apBuffers[1] = Circular_MemAllocFunc(90000, MEMTYPE_LOW, 32,
                                                       "GoShaderObject_Particle_Gc.c", 111);
    gpParticleBuffers->apBuffers[2] = Circular_MemAllocFunc(10000, MEMTYPE_LOW, 32,
                                                       "GoShaderObject_Particle_Gc.c", 113);
    gpParticleBuffers->apBuffers[3] = Circular_MemAllocFunc(10000, MEMTYPE_LOW, 32,
                                                       "GoShaderObject_Particle_Gc.c", 115);
    gpParticleBuffers->nNextParticle = 0;
    gpParticleBuffers->nDrawBuffer = 0;
}

void fn_80094214(void) {
    gpParticleBuffers->nNextParticle = 0;
    gpParticleBuffers->nDrawBuffer = 0;
    Circular_MemFreeFunc(gpParticleBuffers->apBuffers[0]);
    Circular_MemFreeFunc(gpParticleBuffers->apBuffers[1]);
    Circular_MemFreeFunc(gpParticleBuffers->apBuffers[2]);
    Circular_MemFreeFunc(gpParticleBuffers->apBuffers[3]);
}

void fn_80094274(void) {
}

void fn_80094278(void) {
    gpParticleBuffers->nDrawBuffer = 1 - gpParticleBuffers->nDrawBuffer;
}

// The create callback, called twice: first to allocate the system and give it the next run of
// particles in the buffers, then to fill it in from its settings (the vectors kept / 256).
void fn_8009428C(SD_SShaderObject_Static* pObject, ParticleCreate* pCreate) {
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
    pSys->anStart[0] = 0;
    pSys->anLive[0] = 0;
    pSys->anStart[1] = 0;
    pSys->anLive[1] = 0;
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
    pSys->shape.aSin[0] = 2.0f * PI;
    pSys->shape.aSin[1] = -(2.0f * PI) * (2.0f * PI) * (2.0f * PI) / 6.0f;
    pSys->shape.aSin[2] = (2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI) / 120.0f;
    pSys->shape.aSin[3] = -(2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI)
                          * (2.0f * PI) * (2.0f * PI) / 5040.0f;
    pSys->shape.aCos[0] = 1.0f;
    pSys->shape.aCos[1] = -(2.0f * PI) * (2.0f * PI) / 2.0f;
    pSys->shape.aCos[2] = (2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI) / 24.0f;
    pSys->shape.aCos[3] = -(2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI) * (2.0f * PI)
                          * (2.0f * PI) / 720.0f;
}

// The close callback: the buffers' cursor goes back to the start of the system's run (also over
// any runs given out after it, even while those are in use).
void fn_800944F8(SD_SShaderObject_Static* pObject) {
    ParticleSystem* pSys = pObject->pData;

    if (gpParticleBuffers->nNextParticle > pSys->nFirst) {
        gpParticleBuffers->nNextParticle = pSys->nFirst;
    }
    Circular_MemFreeFunc(pSys);
}

static void fn_800950CC(f32 s, f32 t);
static void fn_800950DC(int r, int g, int b, int a);
static void fn_800950F4(f32 x, f32 y, f32 z);

// fake match: an identity inline for fn_80094534's colour bytes; its parameter is a frontend
// variable numbered above the (u8) argument temps, which gives the original's registers for them
static inline u8 fn_80094534_Get(u8 x) {
    return x;
}

// fake match: an identity inline and an inline holding the lower limit test, for fn_80094534's
// colour channels. Their parameters are frontend temps: the value's copy into the second one's
// parameter survives to register allocation and is coalesced there, one more allocator neighbour
// per channel for t, the size and the constants, which gives the original's saved float
// registers.
static inline f32 fn_80094534_Read(f32 x) {
    return x;
}

static inline f32 fn_80094534_Calc(f32 x, f32 y) {
    if (x <= y) {
        x = y;
    }
    return x;
}

// Draws n particles as camera-facing quads. Each one's position runs from its start (vPos) along
// vTerminalVelocity with time, plus its own velocity's difference from vTerminalVelocity eased out by
// 1 / (1 + fQuarterDrag t)^4; it is skipped when it ends up behind the camera. Its size, colour and
// alpha run linearly with time within limits, and it spins by fInitialAngle + fRotSpeed t turns.
static void fn_80094534(f32 (*pMtx)[4], ParticleShape* pShape, ParticleVertex* pVerts, f32* pTimes,
                        u32 n) {
    // fake match: this declaration order (found by search) sets the float register allocation
    f32 fSin;
    f32 fDiff;
    f32 fA;
    u8 nBlue;
    f32 fBlue;
    f32 fRed;
    f32 t;
    u32 i;
    f32 fSize;
    u8 uAlpha;
    f32 fEase;
    f32 fAngle;
    f32 fAlpha;
    f32 fGreen;
    f32 m[3][4];
    f32 fFade;
    Vec4 v;
    u8 nRed;
    u8 nGreen;
    f32 fCos;

    v.w = 1.0f;
    m[0][2] = 0.0f;
    m[1][2] = 0.0f;
    m[2][0] = 0.0f;
    m[2][1] = 0.0f;
    m[2][2] = -1.0f;
    for (i = 0; i < n; i++) {
        t = *pTimes;
        fEase = pShape->fQuarterDrag * t + 1.0f;
        fEase = fEase * fEase;
        fEase = fEase * fEase;
        // fake match: fA holds each product and each base term, and the reciprocal is written in
        // every axis (computed once): this gives the original's operand order and registers
        fA = pVerts->vVel[0] * pShape->fInvDrag;
        fDiff = fA - pShape->vTerminalVelocity[0] * pShape->fInvDrag;
        fA = pShape->vTerminalVelocity[0] * t + pVerts->vPos[0];
        v.x = fA + fDiff - (1.0f / fEase) * fDiff;
        fA = pVerts->vVel[1] * pShape->fInvDrag;
        fDiff = fA - pShape->vTerminalVelocity[1] * pShape->fInvDrag;
        fA = pShape->vTerminalVelocity[1] * t + pVerts->vPos[1];
        v.y = fA + fDiff - (1.0f / fEase) * fDiff;
        fA = pVerts->vVel[2] * pShape->fInvDrag;
        fDiff = fA - pShape->vTerminalVelocity[2] * pShape->fInvDrag;
        fA = pShape->vTerminalVelocity[2] * t + pVerts->vPos[2];
        v.z = fA + fDiff - (1.0f / fEase) * fDiff;
        LLMath_mat44fltMultiply(pMtx, &v, &v);
        if (v.z > 0.0f) {
            fSize = pShape->fSizeChangeRate * t + pVerts->fInitialSize;
            fSize = (fSize <= pShape->fMaxSize) ? fSize : pShape->fMaxSize;
            fRed = fn_80094534_Calc(fn_80094534_Read(pShape->vColorRate[0] * t + pShape->vStartColor[0]),
                                    pShape->vMinColor[0]);
            nRed = fn_80094534_Get(255.0f * ((fRed < pShape->vMinColor[0]) ? pShape->vMinColor[0]
                                             : (fRed > pShape->vMaxColor[0]) ? pShape->vMaxColor[0] : fRed));
            fGreen = fn_80094534_Calc(fn_80094534_Read(pShape->vColorRate[1] * t + pShape->vStartColor[1]),
                                      pShape->vMinColor[1]);
            nGreen = fn_80094534_Get(255.0f * ((fGreen < pShape->vMinColor[1]) ? pShape->vMinColor[1]
                                               : (fGreen
                                                  > pShape->vMaxColor[1]) ? pShape->vMaxColor[1] : fGreen));
            fBlue = fn_80094534_Calc(fn_80094534_Read(pShape->vColorRate[2] * t + pShape->vStartColor[2]),
                                     pShape->vMinColor[2]);
            nBlue = fn_80094534_Get(255.0f * ((fBlue < pShape->vMinColor[2]) ? pShape->vMinColor[2]
                                              : (fBlue
                                                 > pShape->vMaxColor[2]) ? pShape->vMaxColor[2] : fBlue));
            fAlpha = fn_80094534_Calc(fn_80094534_Read(pShape->vColorRate[3] * t + pShape->vStartColor[3]),
                                      pShape->vMinColor[3]);
            uAlpha = 128.0f * ((fAlpha < pShape->vMinColor[3]) ? pShape->vMinColor[3]
                               : (fAlpha > pShape->vMaxColor[3]) ? pShape->vMaxColor[3] : fAlpha);
            fFade = 128.0f * (pShape->fAlphaInRate * t + pShape->fAlphaIn0);
            if (uAlpha <= fFade) {
                fFade = uAlpha;
            }
            fAngle = pVerts->fRotSpeed * t + pVerts->fInitialAngle;
            fAngle = fAngle / (2.0f * PI);
            fSin = sinf(fAngle);
            fCos = cosf(fAngle);
            m[0][0] = -fCos;
            m[0][1] = fSin;
            m[0][3] = -v.x;
            m[1][0] = fSin;
            m[1][1] = fCos;
            m[1][3] = v.y;
            m[2][3] = -v.z;
            GXLoadPosMtxImm(m, 0);
            GXBegin(0x80, 4, 4);                // quads, vertex format 4
            fn_800950F4(-fSize, -fSize, 0.0f);
            fn_800950DC(nRed, nGreen, nBlue, (u8)fFade);
            fn_800950CC(1.0f, 1.0f);
            fn_800950F4(fSize, -fSize, 0.0f);
            fn_800950DC(nRed, nGreen, nBlue, (u8)fFade);
            fn_800950CC(0.0f, 1.0f);
            fn_800950F4(fSize, fSize, 0.0f);
            fn_800950DC(nRed, nGreen, nBlue, (u8)fFade);
            fn_800950CC(0.0f, 0.0f);
            fn_800950F4(-fSize, fSize, 0.0f);
            fn_800950DC(nRed, nGreen, nBlue, (u8)fFade);
            fn_800950CC(1.0f, 0.0f);
            // fake match: the step written in both branches
            pVerts++;
            pTimes++;
            fn_800124A8();
        } else {
            pVerts++;
            pTimes++;
        }
    }
}

// The draw callback: the live particles of the buffer in use, in two runs when they wrap past the
// end of the system's run.
void fn_800949D0(SD_SShaderObject_Static* pObject) {
    int nBuf;
    u16 nLive;
    u32 nStart;
    ParticleSystem* pSys;
    Camera* pCamera;
    ParticleVertex* pVerts;
    f32* pAges;
    u32 n;

    pSys = pObject->pData;
    nBuf = gpParticleBuffers->nDrawBuffer;
    nLive = pSys->anLive[nBuf];
    nStart = pSys->anStart[nBuf];
    if (nLive != 0) {
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
        DS_vEnableZBufferUpdate(0);
        RenderState_SetDrawFlags(0x70);
        RenderState_SetBankTexture(pSys->pBank, pSys->pTex);
        if (pSys->uFlags & 0x80) {
            RenderState_SetBlendFactors(4, 1);
        } else if (pSys->uFlags & 0x100) {
            RenderState_SetBlendFactors(1, 1);
        } else {
            RenderState_SetBlendFactors(4, 5);
        }
        RenderState_SetClipMode(GX_CLIP_ENABLE);
        RenderState_Flush();
        pCamera = RC_spGetCurrentRenderCtx();
        GXClearVtxDesc();
        GXSetVtxDesc(GX_VA_POS, 1);             // position, colour, texture coordinates: direct
        GXSetVtxDesc(11, 1);
        GXSetVtxDesc(13, 1);
        GXInvalidateVtxCache();
        pVerts = (ParticleVertex*)gpParticleBuffers->apBuffers[nBuf] + pSys->nFirst + nStart;
        pAges = (f32*)gpParticleBuffers->apBuffers[nBuf + 2] + pSys->nFirst + nStart;
        n = pSys->nCount - nStart;
        // fake match: n compared through a dead 64-bit round trip (the low word is n itself); the
        // dead sign word, deleted after allocation, moves the first scheduling pass to the
        // original's order.
        if (nLive <= (u32)(s64)(s32)n) {
            n = nLive;
        }
        fn_80094534(pCamera->viewMtx, &pSys->shape, pVerts, pAges, n);
        n = pSys->nCount - nStart;
        if (nLive > n) {
            pVerts = (ParticleVertex*)gpParticleBuffers->apBuffers[nBuf] + pSys->nFirst;
            pAges = (f32*)gpParticleBuffers->apBuffers[nBuf + 2] + pSys->nFirst;
            fn_80094534(pCamera->viewMtx, &pSys->shape, pVerts, pAges, nLive - n);
        }
        DS_vEnableZBufferUpdate(1);
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
        RenderState_Flush();
    }
}

// The buffer not being drawn is rebuilt from the one drawn last: its own live particles age by
// fStep and those past the lifetime are dropped; then the particles the other buffer has beyond
// them are carried over, aged by fCarried.
static void fn_80094B84(SD_SShaderObject_Static* pObject, ParticleMsg* pMsg) {
    f32* pAge;
    u32 nStart;
    u32 i;
    u32 nEnd;
    ParticleSystem* pSys;
    ParticleVertex* pSrc;
    int nOther;
    f32 fAge;
    u32 n;
    ParticleVertex* pDst;
    u32 nLive;
    int nBuf;
    u32 nDead;

    nDead = 0;
    pSys = pObject->pData;
    nBuf = 1 - gpParticleBuffers->nDrawBuffer;
    nStart = pSys->anStart[nBuf];
    nLive = pSys->anLive[nBuf];
    i = nStart;
    for (n = nLive; n != 0; n--) {
        pAge = (f32*)gpParticleBuffers->apBuffers[nBuf + 2] + pSys->nFirst + i;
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
    nOther = 1 - nBuf;
    nEnd = pSys->anStart[nOther] + pSys->anLive[nOther];
    if (nEnd >= pSys->nCount) {
        nEnd -= pSys->nCount;
    }
    while (i != nEnd) {
        pAge = (f32*)gpParticleBuffers->apBuffers[nOther + 2] + pSys->nFirst + i;
        *((f32*)gpParticleBuffers->apBuffers[nBuf + 2] + pSys->nFirst + i) = *pAge + pMsg->u.age.fCarried;
        // Copies four slots from each particle's on; the next three are other particles'
        pSrc = (ParticleVertex*)gpParticleBuffers->apBuffers[nOther] + pSys->nFirst + i;
        pDst = (ParticleVertex*)gpParticleBuffers->apBuffers[nBuf] + pSys->nFirst + i;
        pDst[0] = pSrc[0];
        pDst[1] = pSrc[1];
        pDst[2] = pSrc[2];
        pDst[3] = pSrc[3];
        if (++i == pSys->nCount) {
            i = 0;
        }
        nLive++;
    }
    pSys->anStart[nBuf] = nStart;
    pSys->anLive[nBuf] = nLive;
    *pMsg->u.age.pnLive = nLive;
}

// Emits pMsg's particles after the live ones of the buffer not being drawn (at most as many as
// fit, less one). Their ages run from fAgeSpread down; unless the settings' flag 0x1000 keeps a
// slot whose fInitialAngle is not 1024, each gets a new position and velocity through the matrix.
static void fn_80094E34(SD_SShaderObject_Static* pObject, ParticleMsg* pMsg) {
    u32 i;
    u32 nTotal;
    ParticleSystem* pSys;
    ParticleVertex* pVert;
    int nBuf;
    int nFree;
    f32 fAge;
    Vec4 v;

    pSys = pObject->pData;
    nBuf = 1 - gpParticleBuffers->nDrawBuffer;
    nFree = pSys->nCount - pSys->anLive[nBuf];
    if (nFree <= 1 || pMsg->u.emit.nCount == 0) {
        return;
    }
    if (pMsg->u.emit.nCount > nFree - 1) {
        pMsg->u.emit.nCount = nFree - 1;
    }
    i = pSys->anStart[nBuf] + pSys->anLive[nBuf];
    if (i >= pSys->nCount) {
        i -= pSys->nCount;
    }
    pSys->anLive[nBuf] += (u16)pMsg->u.emit.nCount;
    nTotal = pMsg->u.emit.nCount;
    do {
        if (pMsg->u.emit.fAgeSpread) {
            fAge = pMsg->u.emit.fAgeSpread * ((f32)pMsg->u.emit.nCount / (f32)nTotal);
        } else {
            fAge = 0.0f;
        }
        *((f32*)gpParticleBuffers->apBuffers[nBuf + 2] + pSys->nFirst + i) = fAge;
        pVert = (ParticleVertex*)gpParticleBuffers->apBuffers[nBuf] + pSys->nFirst + i;
        if (!(pMsg->pParams->uFlags & 0x1000) || pVert->fInitialAngle == 1024.0f) {
            fn_80098CDC(pMsg->pParams, pVert->vPos, pVert->vVel, &pVert->fInitialAngle, &pVert->fRotSpeed,
                        &pVert->fInitialSize);
            pVert->fInitialSize *= 1.4142f;
            v.x = pVert->vPos[0];
            v.y = pVert->vPos[1];
            v.z = pVert->vPos[2];
            v.w = 1.0f;
            LLMath_mat44fltMultiply(pMsg->u.emit.pMtx, &v, &v);
            Vec3Copy(&v.x, pVert->vPos);
            v.x = pVert->vVel[0];
            v.y = pVert->vVel[1];
            v.z = pVert->vVel[2];
            v.w = 1.0f;
            LLMath_mat44fltMultiply33(pMsg->u.emit.pMtx, &v.x, &v.x);
            Vec3Copy(&v.x, pVert->vVel);
            // the next three slots get copies of it
            Mem_cpy(pVert + 1, pVert, sizeof(ParticleVertex));
            Mem_cpy(pVert + 2, pVert, 2 * sizeof(ParticleVertex));
        }
        if (++i == pSys->nCount) {
            i = 0;
        }
        pMsg->u.emit.nCount--;
    } while (pMsg->u.emit.nCount != 0);
}

// The message callback: pMsg->nWhat 0 ages the particles, 1 emits new ones.
void fn_80095088(SD_SShaderObject_Static* pObject, ParticleMsg* pMsg) {
    switch (pMsg->nWhat) {
    case 0:
        fn_80094B84(pObject, pMsg);
        break;
    case 1:
        fn_80094E34(pObject, pMsg);
        break;
    }
}

// The vertex writes for fn_80094534's quads, straight to the GX FIFO: a texture coordinate, a
// colour and a position.
static void fn_800950CC(f32 s, f32 t) {
    *(f32*)0xCC008000 = s;
    *(f32*)0xCC008000 = t;
}

static void fn_800950DC(int r, int g, int b, int a) {
    *(volatile u8*)0xCC008000 = r;
    *(volatile u8*)0xCC008000 = g;
    *(volatile u8*)0xCC008000 = b;
    *(volatile u8*)0xCC008000 = a;
}

static void fn_800950F4(f32 x, f32 y, f32 z) {
    *(f32*)0xCC008000 = x;
    *(f32*)0xCC008000 = y;
    *(f32*)0xCC008000 = z;
}

// Makes the main-memory heap from the arena: all of it but the top 4 MB when there is more than
// 24 MB, else all but the top 16 KB (the arena then starts at the heap's end).
void Mem_InitOnce(void) {
    u8* pLo;
    u8* pHi;
    u8* pEnd;

    pLo = OSGetArenaLo();
    pHi = OSGetArenaHi();
    lbl_80281F68 = pHi - pLo;
    if (lbl_80281F68 > 0x1800000) {
        pEnd = pHi - 0x400000;
    } else {
        pEnd = pHi - 0x4000;
    }
    lbl_80281F68 = pEnd - pLo;
    pLo = OSInitAlloc(pLo, pEnd, 1);
    OSSetArenaLo(pLo);
    // the heap's bounds, each brought in to a multiple of 32 bytes
    lbl_80281F64 = OSCreateHeap((void*)(((uptr)pLo + 0x1F) & ~0x1F), (void*)((uptr)pEnd & ~0x1F));
    OSSetCurrentHeap(lbl_80281F64);
    OSSetArenaLo(pEnd);
}

// Allocates uSize bytes aligned to nAlign (0: 16). A HeapBlockHead sits just before the result,
// and the padding's size in the byte after it (for Mem_FreeFunc).
void* Mem_AllocFunc(u32 uSize, u16 nAlign, int n) {
    u32 uPad;
    u32 uTotal;
    void* pBlock;
    u32 uOff;
    u8* pData;
    u32 uPeak;

    if (uSize == 0) return NULL;
    if (nAlign == 0) {
        nAlign = 16;
    }
    uPad = nAlign - 1;
    uTotal = sizeof(HeapBlockHead) + 1 + uPad + uSize;
    pData = OSAllocFromHeap(__OSCurrHeap, uTotal);
    if (pData == NULL) return NULL;
    pBlock = pData;
    uOff = ((uptr)pBlock + sizeof(HeapBlockHead)) % nAlign;
    if (uOff != 0) {
        uOff = nAlign - uOff;
    }
    pData += uOff;
    ((HeapBlockHead*)pData)->pBlock = pBlock;
    ((HeapBlockHead*)pData)->uSize = uSize;
    (pData += sizeof(HeapBlockHead))[uSize] = uPad;
    uPeak = lbl_80281F5C;
    lbl_80281F58 += uTotal;
    if (lbl_80281F58 > uPeak) {
        uPeak = lbl_80281F58;
    }
    lbl_80281F5C = uPeak;
    lbl_80281F60 = pData + uTotal;
    return pData;
}

void Mem_FreeFunc(void* p) {
    HeapBlockHead* pHead;
    u32 uSize;
    u8 uPad;

    if (p != NULL) {
        pHead = (HeapBlockHead*)p - 1;
        uSize = pHead->uSize;
        uPad = ((u8*)p)[uSize];
        OSFreeToHeap(__OSCurrHeap, pHead->pBlock);
        lbl_80281F58 = lbl_80281F58 - uSize - (sizeof(HeapBlockHead) + 1) - uPad;
    }
}
