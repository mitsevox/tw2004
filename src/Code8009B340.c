// Code8009B340.c: the fading glows, rings of light that grow and fade out, kept in a list
// and queued for drawing with the other glows. Nothing in the game adds one.

#include "glows.h"

static void FadeGlow_Free(FadeGlow* pGlow);

FadeGlow* gpFadeGlowList;

// fake match: never called, orders the float constants
static f32 FadeGlow_OrderConstants(f32 x) {
    return x * 255.0f;
}

static void FadeGlow_Free(FadeGlow* pGlow) {
    Circular_MemFreeFunc(pGlow);
}

// Grows and fades a glow by fTime seconds; one that has faded out is marked to be freed.
static void FadeGlow_Update(FadeGlow* pGlow, f32 fTime) {
    pGlow->fRadius = pGlow->fRadiusSpeed * fTime + pGlow->fRadius;
    pGlow->fInnerRadius = pGlow->fRadius + pGlow->fInnerOffset;
    if (pGlow->fInnerRadius < 0.0f) {
        pGlow->fInnerRadius = 0.0f;
    }
    pGlow->fAlpha = pGlow->fAlphaSpeed * fTime + pGlow->fAlpha;
    if (pGlow->fAlpha < 0.0f) {
        pGlow->fAlpha = 0.0f;
        pGlow->uFlags |= FADEGLOW_FADED;
        return;
    }
    pGlow->uColor = (pGlow->uColor & 0xFFFFFF) | ((u32)(s32)(255.0f * pGlow->fAlpha) << 24);
}

// Queues a glow's rings: full color at its radius, clear at the other edge.
static void FadeGlow_Draw(FadeGlow* pGlow) {
    f32* pPos;

    if (pGlow->pAnchor != NULL) {
        pPos = pGlow->pAnchor->vPos;
    } else {
        pPos = pGlow->vPos;
    }
    if (pGlow->uFlags & FADEGLOW_INNER_RING) {
        ColGlow_AddGlowToCurrentListWithSortingInfo(pPos, 0, pGlow->uColor, pGlow->fInnerRadius,
                                                    pGlow->fRadius, GLOW_RING_24, 0.0f, 0, 1);
        return;
    }
    if (pGlow->uFlags & FADEGLOW_BOTH_RINGS) {
        ColGlow_AddGlowToCurrentListWithSortingInfo(pPos, 0, pGlow->uColor, pGlow->fInnerRadius,
                                                    pGlow->fRadius, GLOW_RING_24, 0.0f, 0, 1);
        ColGlow_AddGlowToCurrentListWithSortingInfo(pPos, pGlow->uColor, 0, pGlow->fRadius,
                                                    pGlow->fRadius - pGlow->fInnerOffset, GLOW_RING_24, 0.0f,
                                                    0, 1);
    }
}

// Frees the glows that have faded out.
static void FadeGlow_FreeFaded(void) {
    FadeGlow* pGlow;
    FadeGlow* pNext;
    FadeGlow* pPrev;

    pPrev = NULL;
    pGlow = gpFadeGlowList;
    while (pGlow != NULL) {
        pNext = pGlow->pNext;
        if (pGlow->uFlags & FADEGLOW_FADED) {
            if (pPrev != NULL) {
                pPrev->pNext = pNext;
            } else {
                gpFadeGlowList = pNext;
            }
            FadeGlow_Free(pGlow);
        } else {
            pPrev = pGlow;
        }
        pGlow = pNext;
    }
}

// Advances every glow by fTime seconds, then frees the ones that have faded out.
void FadeGlow_UpdateAll(f32 fTime) {
    FadeGlow* pGlow;

    for (pGlow = gpFadeGlowList; pGlow != NULL; pGlow = pGlow->pNext) {
        FadeGlow_Update(pGlow, fTime);
    }
    FadeGlow_FreeFaded();
}

// Queues every glow for drawing.
void FadeGlow_DrawAll(void) {
    FadeGlow* pGlow;

    for (pGlow = gpFadeGlowList; pGlow != NULL; pGlow = pGlow->pNext) {
        FadeGlow_Draw(pGlow);
    }
}

static void FadeGlow_FreeAll(void) {
    FadeGlow* pGlow;
    FadeGlow* pNext;

    pGlow = gpFadeGlowList;
    while (pGlow != NULL) {
        pNext = pGlow->pNext;
        FadeGlow_Free(pGlow);
        pGlow = pNext;
    }
    gpFadeGlowList = NULL;
}

void FadeGlow_Init(void) {
    gpFadeGlowList = NULL;
}

void FadeGlow_Shutdown(void) {
    FadeGlow_FreeAll();
}
