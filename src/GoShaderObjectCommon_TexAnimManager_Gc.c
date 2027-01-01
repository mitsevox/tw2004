// GoShaderObjectCommon_TexAnimManager_Gc.c: the manager of the shader objects' texture animations,
// which scroll the textures of model parts. Each animation has a texture matrix, moved along with the
// frame count; the parts' display lists load it by its index.

#include "game_types.h"
#include "engine.h"
#include "gx.h"
#include "core/startup.h"

static f32 gTexAnimLastUpdateFrame;         // the frame count TexAnim_Update last moved the matrices for
static TexAnimManager* gpTexAnimManager;

void TexAnim_Init(void) {
    gpTexAnimManager = Circular_MemAllocFunc(sizeof(TexAnimManager), MEMTYPE_LOW, 32,
                                             "GoShaderObjectCommon_TexAnimManager_Gc.c", 100);
    Mem_set(gpTexAnimManager, 0, sizeof(TexAnimManager));
}

void TexAnim_Shutdown(void) {
    Circular_MemFreeFunc(gpTexAnimManager);
    gpTexAnimManager = NULL;
}

// Point GX at the animations' matrices, for the display lists that load one by its index.
void TexAnim_SetMatrixArray(void) {
    GXSetArray(GX_TEX_MTX_ARRAY, gpTexAnimManager->aMatrices, sizeof(gpTexAnimManager->aMatrices[0]));
}

// Set the clock from the frame count and scroll every animation to it, in whole steps. Nothing when
// the frame count has not changed.
void TexAnim_Update(f32 fFrame) {
    TexAnim* pAnim;
    int i;
    f32 fScrollU;
    f32 fScrollV;
    f32 fStepU;
    f32 fStepV;
    f32 fSteps;
    f32 fTime;

    if (fFrame != gTexAnimLastUpdateFrame) {
        gTexAnimLastUpdateFrame = fFrame;
        fTime = fFrame;
        fTime *= 0.00001f;
        gpTexAnimManager->fTime = fTime;
        for (i = 0; i < gpTexAnimManager->nAnims; i++) {
            pAnim = &gpTexAnimManager->aAnims[i];
            fScrollU = pAnim->fSpeedU * fTime;
            fScrollV = pAnim->fSpeedV * fTime;
            fStepU = fScrollU - (s32)fScrollU;      // whole repeats look the same: only the fraction counts
            fStepV = fScrollV - (s32)fScrollV;
            fSteps = pAnim->fSteps;
            fStepU = fStepU * fSteps;
            fStepV = fStepV * fSteps;
            gpTexAnimManager->aMatrices[i][0][3] = (s32)fStepU * pAnim->fStepSize;
            gpTexAnimManager->aMatrices[i][1][3] = (s32)fStepV * pAnim->fStepSize;
        }
        DCStoreRange(gpTexAnimManager->aMatrices,
                     gpTexAnimManager->nAnims * sizeof(gpTexAnimManager->aMatrices[0]));
    }
}

// The index of the animation with these values, added when there is none yet: parts that scroll alike
// share one.
u16 TexAnim_FindOrAdd(f32 fSpeedU, f32 fSpeedV, f32 fSteps, f32 fStepSize) {
    int i;
    TexAnimManager* pMgr = gpTexAnimManager;
    TexAnim* pAnim;

    for (i = 0; i < pMgr->nAnims; i++) {
        pAnim = &pMgr->aAnims[i];
        if (pAnim->fSpeedU == fSpeedU && pAnim->fSpeedV == fSpeedV && pAnim->fSteps == fSteps
            && pAnim->fStepSize == fStepSize) {
            return i;
        }
    }
    pAnim = &pMgr->aAnims[i];
    pAnim->fSpeedU = fSpeedU;
    pAnim->fSpeedV = fSpeedV;
    pAnim->fSteps = fSteps;
    pAnim->fStepSize = fStepSize;
    gpTexAnimManager->nAnims++;
    gpTexAnimManager->aMatrices[i][0][0] = 1.0f;
    gpTexAnimManager->aMatrices[i][1][1] = 1.0f;
    return i;
}

f32 TexAnim_GetTime(void) {
    return gpTexAnimManager->fTime;
}

// Forget every animation and set the clock back to 0.
void TexAnim_RemoveAll(void) {
    if (gpTexAnimManager != NULL) {
        gpTexAnimManager->nAnims = 0;
        gpTexAnimManager->fTime = 0.0f;
    }
}
