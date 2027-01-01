// Code800BA940.c: glows around each view's ball. BallGlow_Init fills the settings when the game objects
// are initialised (the block gpBallGlowState points at), BallGlow_Update moves and grows the glows each frame
// and BallGlow_Draw queues and draws them.

#include "game_types.h"
#include "engine.h"
#include "game.h"
#include "camera.h"
#include "unsorted/cull.h"
#include "golfer.h"
#include "glows.h"
#include "game.h"

BallGlowState gBallGlowState;
BallGlowState* gpBallGlowState = &gBallGlowState;

// The size fT of the way from the start size to the largest.
static inline f32 GlowSize(f32 fT) {
    return fT * (gpBallGlowState->fMaxSize - gpBallGlowState->fStartSize) + gpBallGlowState->fStartSize;
}

void BallGlow_Init(void) {
    gpBallGlowState->fUnread1 = 0.1f;
    gpBallGlowState->fUnread2 = 0.2f;
    gpBallGlowState->fUnread3 = 0.1f;
    gpBallGlowState->fMaxSize = 300.0f;
    gpBallGlowState->fFadeSize = 200.0f;
    gpBallGlowState->fGrowth = 4.0f;
    gpBallGlowState->fStartSize = 25.0f;
    gpBallGlowState->fDistScale = 0.05f;
    // the two glows start half and all the way grown, so they pulse in turn
    gpBallGlowState->aSize[0][0] = GlowSize(0.5f);
    gpBallGlowState->aSize[0][1] = GlowSize(1.0f);
    gpBallGlowState->aSize[1][0] = GlowSize(0.5f);
    gpBallGlowState->aSize[1][1] = GlowSize(1.0f);
    gpBallGlowState->aColour[0][0] = 1.0f;
    gpBallGlowState->aColour[0][1] = 1.0f;
    gpBallGlowState->aColour[0][2] = 0.0f;
    gpBallGlowState->aColour[0][3] = 0.5f;
    gpBallGlowState->aColour[1][0] = 0.0f;
    gpBallGlowState->aColour[1][1] = 1.0f;
    gpBallGlowState->aColour[1][2] = 1.0f;
    gpBallGlowState->aColour[1][3] = 0.5f;
}

void BallGlow_Shutdown_Empty(void) {
}

// Queue and draw the player's two glows, unless the game is paused.
void BallGlow_Draw(int nPlayer) {
    u32 uColour;
    f32 fScale;
    f32 fSize;
    int nView;
    int i;

    RC_spGetRenderCtxCamera(RC_spGetCurrentRenderCtx());
    if (gSession.nPaused == 0 && gpCurrentGlowList != NULL) {
        nView = gPlayers[nPlayer].nView[0];
        ColGlow_ResetCurrentList();
        for (i = 0; i < 2; i++) {
            fScale = gpBallGlowState->aGlow[nView][i].fScale;
            fSize = 0.005f * gpBallGlowState->aSize[nView][i] * fScale;
            uColour = (gpBallGlowState->aRGBA[nView][i][3] << 24) |
                      (gpBallGlowState->aRGBA[nView][i][0] << 16) |
                      (gpBallGlowState->aRGBA[nView][i][1] << 8) | gpBallGlowState->aRGBA[nView][i][2];
            ColGlow_AddGlowToCurrentListWithSortingInfo(gpBallGlowState->aGlow[nView][i].vPos, uColour,
                                                        uColour,
                                                        0.1f * fScale + fSize, fSize, GLOW_RING_32, 0.0f,
                                                        0, 0);
        }
        GO_RunViewResumeHooks();
        ColGlow_RenderAllGlowInCurrentList();
        GO_RunViewSuspendHooks();
    }
}

// Move the player's glows to the ball, set their colour and fade, and grow them.
void BallGlow_Update(int nPlayer) {
    CamLens* pLens;
    Ball* pBall;
    f32 fScale;
    f32 fAlpha;
    int nView;
    int i;

    pLens = RC_spGetRenderCtxCamera(RC_spGetCurrentRenderCtx());
    pBall = &gPlayers[nPlayer].ball;
    nView = gPlayers[nPlayer].nView[0];
    fScale = gpBallGlowState->fDistScale * LLMath_DistanceBetween3(pLens->mViewToWorld[3], pBall->vPos);
    for (i = 0; i < 2; i++) {
        Vec3Copy(pBall->vPos, gpBallGlowState->aGlow[nView][i].vPos);
        gpBallGlowState->aGlow[nView][i].fScale = fScale;
        if (gpBallGlowState->aSize[nView][i] < gpBallGlowState->fFadeSize) {
            fAlpha = 128.0f;
        } else {
            fAlpha = 128.0f * (1.0f - (gpBallGlowState->aSize[nView][i] - gpBallGlowState->fFadeSize) /
                                          (gpBallGlowState->fMaxSize - gpBallGlowState->fFadeSize));
        }
        gpBallGlowState->aRGBA[nView][i][0] = 255.0f * gpBallGlowState->aColour[nView][0];
        gpBallGlowState->aRGBA[nView][i][1] = 255.0f * gpBallGlowState->aColour[nView][1];
        gpBallGlowState->aRGBA[nView][i][2] = 255.0f * gpBallGlowState->aColour[nView][2];
        gpBallGlowState->aRGBA[nView][i][3] = fAlpha;
        gpBallGlowState->aSize[nView][i] = gpBallGlowState->aSize[nView][i] + gpBallGlowState->fGrowth;
        if (gpBallGlowState->aSize[nView][i] > gpBallGlowState->fMaxSize) {
            gpBallGlowState->aSize[nView][i] = gpBallGlowState->fStartSize;
        }
    }
}
