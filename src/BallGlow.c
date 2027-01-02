// BallGlow.c: two rings of light round each view's ball, shown in speed golf while the golfer runs to
// it. They grow, fade and start again.

#include "game.h"
#include "camera.h"
#include "golfer.h"
#include "glows.h"

BG_sBallGlowMgr gBallGlowMgr;
BG_sBallGlowMgr* gpBallGlowMgr = &gBallGlowMgr;

// The size a glow has fGrown (0..1) of the way from its starting size to its largest.
static inline f32 BallGlow_CalcSize(f32 fGrown) {
    return fGrown * (gpBallGlowMgr->fMaxSize - gpBallGlowMgr->fStartSize) + gpBallGlowMgr->fStartSize;
}

void BallGlow_Init(void) {
    gpBallGlowMgr->fUnread1 = 0.1f;
    gpBallGlowMgr->fUnread2 = 0.2f;
    gpBallGlowMgr->fUnread3 = 0.1f;
    gpBallGlowMgr->fMaxSize = 300.0f;
    gpBallGlowMgr->fFadeSize = 200.0f;
    gpBallGlowMgr->fGrowth = 4.0f;
    gpBallGlowMgr->fStartSize = 25.0f;
    gpBallGlowMgr->fDistanceScale = 0.05f;
    // the two glows start half and all the way grown, so they pulse in turn
    gpBallGlowMgr->aSizes[0][0] = BallGlow_CalcSize(0.5f);
    gpBallGlowMgr->aSizes[0][1] = BallGlow_CalcSize(1.0f);
    gpBallGlowMgr->aSizes[1][0] = BallGlow_CalcSize(0.5f);
    gpBallGlowMgr->aSizes[1][1] = BallGlow_CalcSize(1.0f);
    gpBallGlowMgr->vColor[0][0] = 1.0f;
    gpBallGlowMgr->vColor[0][1] = 1.0f;
    gpBallGlowMgr->vColor[0][2] = 0.0f;
    gpBallGlowMgr->vColor[0][3] = 0.5f;
    gpBallGlowMgr->vColor[1][0] = 0.0f;
    gpBallGlowMgr->vColor[1][1] = 1.0f;
    gpBallGlowMgr->vColor[1][2] = 1.0f;
    gpBallGlowMgr->vColor[1][3] = 0.5f;
}

void BallGlow_Shutdown_Empty(void) {
}

// Draws the two glows of the player's view and drops any other glow queued; nothing while the game is
// paused.
void BallGlow_Draw(int nPlayer) {
    u32 uColor;
    f32 fScale;
    f32 fSize;
    int nView;
    int i;

    RC_spGetRenderCtxCamera(RC_spGetCurrentRenderCtx());
    if (gSession.nPaused == 0 && gpCurrentGlowList != NULL) {
        nView = gPlayers[nPlayer].viewControllerID[0];
        ColGlow_ResetCurrentList();
        for (i = 0; i < BALLGLOW_NUM_GLOWS; i++) {
            fScale = gpBallGlowMgr->aGlows[nView][i].fScale;
            fSize = 0.005f * gpBallGlowMgr->aSizes[nView][i] * fScale;
            uColor = (gpBallGlowMgr->aColors[nView][i][3] << 24) |
                     (gpBallGlowMgr->aColors[nView][i][0] << 16) |
                     (gpBallGlowMgr->aColors[nView][i][1] << 8) | gpBallGlowMgr->aColors[nView][i][2];
            ColGlow_AddGlowToCurrentListWithSortingInfo(gpBallGlowMgr->aGlows[nView][i].vPos, uColor,
                                                        uColor, 0.1f * fScale + fSize, fSize,
                                                        GLOW_RING_32, 0.0f, 0, 0);
        }
        GO_RunViewResumeHooks();
        ColGlow_RenderAllGlowInCurrentList();
        GO_RunViewSuspendHooks();
    }
}

// Moves the glows of the player's view to the ball, sets their scale, color and alpha, and grows them;
// one past the largest size starts again.
void BallGlow_Update(int nPlayer) {
    CA_SCamera* pLens;
    PhysicsBall_t* pBall;
    f32 fScale;
    f32 fAlpha;
    int nView;
    int i;

    pLens = RC_spGetRenderCtxCamera(RC_spGetCurrentRenderCtx());
    pBall = &gPlayers[nPlayer].ball;
    nView = gPlayers[nPlayer].viewControllerID[0];
    fScale = gpBallGlowMgr->fDistanceScale * LLMath_DistanceBetween3(pLens->mViewToWorld[3], pBall->location);
    for (i = 0; i < BALLGLOW_NUM_GLOWS; i++) {
        vec4flt_Copy3(pBall->location, gpBallGlowMgr->aGlows[nView][i].vPos);
        gpBallGlowMgr->aGlows[nView][i].fScale = fScale;
        if (gpBallGlowMgr->aSizes[nView][i] < gpBallGlowMgr->fFadeSize) {
            fAlpha = 128.0f;
        } else {
            fAlpha = 128.0f * (1.0f - (gpBallGlowMgr->aSizes[nView][i] - gpBallGlowMgr->fFadeSize) /
                                          (gpBallGlowMgr->fMaxSize - gpBallGlowMgr->fFadeSize));
        }
        gpBallGlowMgr->aColors[nView][i][0] = 255.0f * gpBallGlowMgr->vColor[nView][0];
        gpBallGlowMgr->aColors[nView][i][1] = 255.0f * gpBallGlowMgr->vColor[nView][1];
        gpBallGlowMgr->aColors[nView][i][2] = 255.0f * gpBallGlowMgr->vColor[nView][2];
        gpBallGlowMgr->aColors[nView][i][3] = fAlpha;
        gpBallGlowMgr->aSizes[nView][i] = gpBallGlowMgr->aSizes[nView][i] + gpBallGlowMgr->fGrowth;
        if (gpBallGlowMgr->aSizes[nView][i] > gpBallGlowMgr->fMaxSize) {
            gpBallGlowMgr->aSizes[nView][i] = gpBallGlowMgr->fStartSize;
        }
    }
}
