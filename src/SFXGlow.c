// SFXGlow.c: a list of glows that change size and fade with time, queued for drawing with the other
// glows. Nothing in the game adds one.

#include "glows.h"

TSFXGlow* gpSFXGlowList;

// fake match: never called, orders the float constants
static f32 SFXGlow_OrderConstants(f32 fValue) {
    return fValue * 255.0f;
}

static void SFXGlow_Free(TSFXGlow* pGlow) {
    Circular_MemFreeFunc(pGlow);
}

// Changes a glow's radii and alpha by fTime seconds; one whose alpha falls below 0 is marked to be
// freed.
static void SFXGlow_Update(TSFXGlow* pGlow, f32 fTime) {
    pGlow->fRadius = pGlow->fRadiusSpeed * fTime + pGlow->fRadius;
    pGlow->fInnerRadius = pGlow->fRadius + pGlow->fInnerOffset;
    if (pGlow->fInnerRadius < 0.0f) {
        pGlow->fInnerRadius = 0.0f;
    }
    pGlow->fAlpha = pGlow->fAlphaSpeed * fTime + pGlow->fAlpha;
    if (pGlow->fAlpha < 0.0f) {
        pGlow->fAlpha = 0.0f;
        pGlow->uFlags |= SFXGLOW_FADED;
        return;
    }
    pGlow->uColor = (pGlow->uColor & 0xFFFFFF) | ((u32)(s32)(255.0f * pGlow->fAlpha) << 24);
}

// Queues a glow's rings, each from its color at fRadius to clear at the other edge.
static void SFXGlow_Draw(TSFXGlow* pGlow) {
    f32* pPos;

    if (pGlow->pAnchor != NULL) {
        pPos = pGlow->pAnchor->vPos;
    } else {
        pPos = pGlow->vPos;
    }
    if (pGlow->uFlags & SFXGLOW_INNER_RING) {
        ColGlow_AddGlowToCurrentListWithSortingInfo(pPos, 0, pGlow->uColor, pGlow->fInnerRadius,
                                                    pGlow->fRadius, GLOW_RING_24, 0.0f, 0, 1);
        return;
    }
    if (pGlow->uFlags & SFXGLOW_BOTH_RINGS) {
        ColGlow_AddGlowToCurrentListWithSortingInfo(pPos, 0, pGlow->uColor, pGlow->fInnerRadius,
                                                    pGlow->fRadius, GLOW_RING_24, 0.0f, 0, 1);
        ColGlow_AddGlowToCurrentListWithSortingInfo(pPos, pGlow->uColor, 0, pGlow->fRadius,
                                                    pGlow->fRadius - pGlow->fInnerOffset, GLOW_RING_24, 0.0f,
                                                    0, 1);
    }
}

// Frees the glows that have faded out.
static void SFXGlow_FreeFaded(void) {
    TSFXGlow* pGlow;
    TSFXGlow* pNext;
    TSFXGlow* pPrev;

    pPrev = NULL;
    pGlow = gpSFXGlowList;
    while (pGlow != NULL) {
        pNext = pGlow->pNext;
        if (pGlow->uFlags & SFXGLOW_FADED) {
            if (pPrev != NULL) {
                pPrev->pNext = pNext;
            } else {
                gpSFXGlowList = pNext;
            }
            SFXGlow_Free(pGlow);
        } else {
            pPrev = pGlow;
        }
        pGlow = pNext;
    }
}

// Advances every glow by fTime seconds, then frees the ones that have faded out.
void SFXGlow_UpdateAll(f32 fTime) {
    TSFXGlow* pGlow;

    for (pGlow = gpSFXGlowList; pGlow != NULL; pGlow = pGlow->pNext) {
        SFXGlow_Update(pGlow, fTime);
    }
    SFXGlow_FreeFaded();
}

// Queues every glow for drawing.
void SFXGlow_DrawAll(void) {
    TSFXGlow* pGlow;

    for (pGlow = gpSFXGlowList; pGlow != NULL; pGlow = pGlow->pNext) {
        SFXGlow_Draw(pGlow);
    }
}

static void SFXGlow_FreeAll(void) {
    TSFXGlow* pGlow;
    TSFXGlow* pNext;

    pGlow = gpSFXGlowList;
    while (pGlow != NULL) {
        pNext = pGlow->pNext;
        SFXGlow_Free(pGlow);
        pGlow = pNext;
    }
    gpSFXGlowList = NULL;
}

void SFXGlow_Init(void) {
    gpSFXGlowList = NULL;
}

void SFXGlow_Shutdown(void) {
    SFXGlow_FreeAll();
}
