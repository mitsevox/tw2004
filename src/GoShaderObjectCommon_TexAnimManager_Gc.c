// GoShaderObjectCommon_TexAnimManager_Gc.c: the texture animation manager (engine.h's
// TexAnimManager), scrolling textures on course objects. Each animation owns a 2x4 texture matrix;
// every frame the matrices are moved along by the clock and handed to GX as its texture matrix
// array.

#include "game_types.h"
#include "engine.h"
#include "gx.h"
#include "core/startup.h"

f32 lbl_80281EC4;                   // the frame count the clock was last set from
TexAnimManager* gpTexAnimManager;   // the manager

// Make the manager, empty.
void TexAnim_Init(void) {
    TexAnimManager* pMgr;

    pMgr = Circular_MemAllocFunc(sizeof(TexAnimManager), MEMTYPE_LOW, 32,
                                 "GoShaderObjectCommon_TexAnimManager_Gc.c", 100);
    gpTexAnimManager = pMgr;
    Mem_set(pMgr, 0, sizeof(TexAnimManager));
}

// Free the manager.
void TexAnim_Shutdown(void) {
    Circular_MemFreeFunc(gpTexAnimManager);
    gpTexAnimManager = 0;
}

// Point GX's texture matrix array at the animations' matrices.
void fn_80076BF0(void) {
    GXSetArray(23, gpTexAnimManager->aMtx, 32);
}

// Set the clock from the frame count and move every animation's matrix: the fraction of rate times
// clock, snapped to fScale steps.
void TexAnim_Update(f32 fFrame) {
    TexAnim* pAnim;
    int i;
    f32 fU;
    f32 fV;
    f32 fStepU;
    f32 fStepV;
    f32 fScale;
    f32 fTime;

    if (fFrame != lbl_80281EC4) {
        lbl_80281EC4 = fFrame;
        fTime = fFrame;
        fTime *= 0.00001f;      // fake match: a copy, then the multiply, keeps fFrame first in fmuls
        gpTexAnimManager->fTime = fTime;
        for (i = 0; i < gpTexAnimManager->nAnims; i++) {
            pAnim = &gpTexAnimManager->aAnims[i];
            fU = pAnim->fU * fTime;
            fV = pAnim->fV * fTime;
            fStepU = fU - (s32)fU;
            fStepV = fV - (s32)fV;
            fScale = pAnim->fScale;
            fStepU = fStepU * fScale;
            fStepV = fStepV * fScale;
            gpTexAnimManager->aMtx[i][0][3] = (s32)fStepU * pAnim->fInv;
            gpTexAnimManager->aMtx[i][1][3] = (s32)fStepV * pAnim->fInv;
        }
        DCStoreRange(gpTexAnimManager->aMtx, gpTexAnimManager->nAnims * sizeof(gpTexAnimManager->aMtx[0]));
    }
}

// The animation with these values: an existing one, or a new one with an unmoved matrix.
u16 fn_80076D68(f32 fU, f32 fV, f32 fScale, f32 fInv) {
    int i;
    TexAnimManager* pMgr = gpTexAnimManager;
    TexAnim* pAnim;

    for (i = 0; i < pMgr->nAnims; i++) {
        pAnim = &pMgr->aAnims[i];
        if (pAnim->fU == fU && pAnim->fV == fV && pAnim->fScale == fScale && pAnim->fInv == fInv) {
            return i;
        }
    }
    pAnim = &pMgr->aAnims[i];
    pAnim->fU = fU;
    pAnim->fV = fV;
    pAnim->fScale = fScale;
    pAnim->fInv = fInv;
    gpTexAnimManager->nAnims++;
    gpTexAnimManager->aMtx[i][0][0] = 1.0f;
    gpTexAnimManager->aMtx[i][1][1] = 1.0f;
    return i;
}

// The clock.
f32 TexAnim_GetTime(void) {
    return gpTexAnimManager->fTime;
}

// Forget every animation.
void TexAnim_RemoveAll(void) {
    if (gpTexAnimManager != NULL) {
        gpTexAnimManager->nAnims = 0;
        gpTexAnimManager->fTime = 0.0f;
    }
}
