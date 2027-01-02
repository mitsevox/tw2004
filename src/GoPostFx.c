// GoPostFx.c: the screen effects drawn over each view: a fade to a color, a motion blur made from
// the last frame's picture, a focus that colors the view's edges, and the dimming of the whole
// view.

#include "engine.h"
#include "core/gameaudio.h"
#include "golfer.h"
#include "gx.h"
#include "camera.h"
#include "unsorted/cull.h"

// The size of this file's screen copy, and in a round of the shared one (gpScreenCopy): half the screen
// each way.
#define POSTFX_COPY_WIDTH  256
#define POSTFX_COPY_HEIGHT 224
// The size gPostFxFocusTexture reads the shared screen copy at, and of the corner of the frame
// PostFx_DrawFocusScreenCopy draws in, which only a focus with bBlur does, and no caller sets it.
#define POSTFX_FOCUS_WIDTH  256
#define POSTFX_FOCUS_HEIGHT 128

// The focus effect's fan: its center, four vertices along each edge of the view, and the first
// corner again.
#define POSTFX_FAN_VERTS_PER_EDGE 4
#define POSTFX_FAN_EDGE(n) (1 + (n) * POSTFX_FAN_VERTS_PER_EDGE)     // edge n's first vertex
#define POSTFX_FAN_NUM_VERTS (1 + 4 * POSTFX_FAN_VERTS_PER_EDGE + 1)

static void PostFx_DrawFocusAllViews(void);
static void PostFx_DrawBlurAllViews(void);
static void PostFx_DrawFadeAllViews(void);
static void PostFx_DrawBlur(int nField, int nView, f32 fBlur, f32 fShake);
static void PostFx_SetUpViewForBlurring(int nField, RC_SRenderCtx* pCamera);
static void PostFx_RestoreViewForBlurring(int nField, RC_SRenderCtx* pCamera);
static void PostFx_DrawFocus(f32* pColor, f32 fCenterX, f32 fCenterY, u8 bBlur, int nView, int nField);
static void PostFx_FillFocusEdge(f32* pVerts, f32* pColors, f32* pUVs, int nVerts, f32* pColor,
                                 f32 fCenterX, f32 fCenterY, f32 fStartX, f32 fStartY, f32 fEndX,
                                 f32 fEndY, f32 fMaxDistance);
static void PostFx_DrawFocusScreenCopy(int nField, RC_SRenderCtx* pCamera);
static u8   PostFx_IsDisabled(void);

PostFxFade gPostFxFade[VIEWCONTROLLER_NUM_VIEWS];
PostFxBlur gPostFxBlur[VIEWCONTROLLER_NUM_VIEWS];
PostFxFocus gPostFxFocus[VIEWCONTROLLER_NUM_VIEWS];
f32 gPostFxDimming[VIEWCONTROLLER_NUM_VIEWS];
GxTexture gPostFxScreenTextures[2];
GxTexture gPostFxFocusTexture;

void* gpPostFxScreenCopy;

// In a round (HwsRender_InitHole, before each hole) makes room for the screen copy; the front end and the
// start-up screens go without one. Clears every effect.
void PostFx_Init(void) {
    gpPostFxScreenCopy = NULL;
    if (gSession.nGameType >= GAMESTATE_IG_SETUP && gSession.nGameType <= GAMESTATE_IG_SHUTDOWN) {
        gpPostFxScreenCopy = Circular_MemAllocFunc(
                GXGetTexBufferSize(POSTFX_COPY_WIDTH, POSTFX_COPY_HEIGHT, GX_TF_RGBA8, 0, 0), MEMTYPE_LOW, 32,
                "GoPostFx.c", 119);
    }
    PostFx_Reset();
}

// Clears every view's effects and sets up the textures.
void PostFx_Reset(void) {
    int i;

    for (i = 0; i < VIEWCONTROLLER_NUM_VIEWS; i++) {
        gPostFxFade[i].bOn = 0;
        gPostFxBlur[i].bOn = 0;
        gPostFxFocus[i].bOn = 0;
        gPostFxDimming[i] = 0.0f;
    }
    if (gSession.nGameType >= GAMESTATE_IG_SETUP && gSession.nGameType <= GAMESTATE_IG_SHUTDOWN) {
        GxUtil_InitTexture(&gPostFxScreenTextures[0], POSTFX_COPY_WIDTH, POSTFX_COPY_HEIGHT,
                           gpPostFxScreenCopy, NULL, GX_TF_RGBA8, GX_TL_IA8, GX_CLAMP, GX_CLAMP);
        GxUtil_InitTexture(&gPostFxScreenTextures[1], POSTFX_COPY_WIDTH, POSTFX_COPY_HEIGHT,
                           gpPostFxScreenCopy, NULL, GX_TF_RGBA8, GX_TL_IA8, GX_CLAMP, GX_CLAMP);
    }
    if ((s32)GxUtil_GetScreenCopyPixels() != 0) {
        GxUtil_InitTexture(&gPostFxFocusTexture, POSTFX_FOCUS_WIDTH, POSTFX_FOCUS_HEIGHT,
                           GxUtil_GetScreenCopyPixels(), NULL, GX_TF_RGB565, GX_TL_IA8, GX_CLAMP, GX_CLAMP);
    }
}

void PostFx_DeInit(void) {
    if (gpPostFxScreenCopy != NULL) {
        Circular_MemFreeFunc(gpPostFxScreenCopy);
        gpPostFxScreenCopy = NULL;
    }
}

// Fades every view towards pColor, or stops fading them.
void PostFx_SetFadeAllViews(u8 bOn, f32* pColor) {
    int i;

    for (i = 0; i < VIEWCONTROLLER_NUM_VIEWS; i++) {
        PostFx_SetFade(bOn, i, pColor);
    }
}

// Fades a view towards color (its alpha says how far), or stops fading it.
void PostFx_SetFade(u8 on, int viewController, f32* color) {
    gPostFxFade[viewController].bOn = on;
    if (on) {
        LLMath_CopyVec(color, gPostFxFade[viewController].vColor);
    }
}

// Blurs a view with the last frame's picture at alpha blur, shaken by shake (a fraction of the
// screen); a strong shake makes the camera-shake sound.
void PostFx_SetBlur(u8 on, int viewController, f32 shake, f32 blur) {
    gPostFxBlur[viewController].bOn = on;
    gPostFxBlur[viewController].fShake = shake;
    gPostFxBlur[viewController].fBlur = blur;
    if (shake >= 0.035f) {
        Gaud_CameraShake(0, 1);
    }
}

// Colors a view more strongly the further from (x, y), a point given as fractions of the view.
void PostFx_SetFocus(u8 on, f32* color, u8 blur, int viewController, f32 x, f32 y) {
    gPostFxFocus[viewController].bOn = on;
    LLMath_CopyVec(color, gPostFxFocus[viewController].vColor);
    gPostFxFocus[viewController].bBlur = blur;
    gPostFxFocus[viewController].fX = x;
    gPostFxFocus[viewController].fY = y;
}

// Draws the line between two side-by-side views: a thin blue strip down the middle of the screen,
// clear at its two edges.
void PostFx_DrawSplitScreenLine(void) {
    f32 aVerts[8][4];
    f32 aColors[8][4];

    PR_vSetCurrentUsage(PR_USAGE_2D);
    DS_vEnableZBufferUpdate(0);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetDrawFlags(DS_DRAW_BLENDED);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    RenderState_Flush();

    aVerts[0][0] = 0.495f;
    aVerts[0][1] = 0.0f;
    aVerts[0][2] = 1.0f;
    aVerts[0][3] = 1.0f;
    aVerts[1][0] = 0.495f;
    aVerts[1][1] = 1.0f;
    aVerts[1][2] = 1.0f;
    aVerts[1][3] = 1.0f;
    aVerts[2][0] = 0.5f;
    aVerts[2][1] = 0.0f;
    aVerts[2][2] = 1.0f;
    aVerts[2][3] = 1.0f;
    aVerts[3][0] = 0.5f;
    aVerts[3][1] = 1.0f;
    aVerts[3][2] = 1.0f;
    aVerts[3][3] = 1.0f;
    aVerts[4][0] = 0.5f;
    aVerts[4][1] = 0.0f;
    aVerts[4][2] = 1.0f;
    aVerts[4][3] = 1.0f;
    aVerts[5][0] = 0.5f;
    aVerts[5][1] = 1.0f;
    aVerts[5][2] = 1.0f;
    aVerts[5][3] = 1.0f;
    aVerts[6][0] = 0.505f;
    aVerts[6][1] = 0.0f;
    aVerts[6][2] = 1.0f;
    aVerts[6][3] = 1.0f;
    aVerts[7][0] = 0.505f;
    aVerts[7][1] = 1.0f;
    aVerts[7][2] = 1.0f;
    aVerts[7][3] = 1.0f;

    aColors[0][0] = 0.0f;
    aColors[0][1] = 0.0f;
    aColors[0][2] = 0.0f;
    aColors[0][3] = 0.0f;
    aColors[1][0] = 0.0f;
    aColors[1][1] = 0.0f;
    aColors[1][2] = 0.0f;
    aColors[1][3] = 0.0f;
    aColors[2][0] = 0.1f;
    aColors[2][1] = 0.2f;
    aColors[2][2] = 0.5f;
    aColors[2][3] = 0.4f;
    aColors[3][0] = 0.1f;
    aColors[3][1] = 0.2f;
    aColors[3][2] = 0.5f;
    aColors[3][3] = 0.4f;
    aColors[4][0] = 0.1f;
    aColors[4][1] = 0.2f;
    aColors[4][2] = 0.5f;
    aColors[4][3] = 0.4f;
    aColors[5][0] = 0.1f;
    aColors[5][1] = 0.2f;
    aColors[5][2] = 0.5f;
    aColors[5][3] = 0.4f;
    aColors[6][0] = 0.0f;
    aColors[6][1] = 0.0f;
    aColors[6][2] = 0.0f;
    aColors[6][3] = 0.0f;
    aColors[7][0] = 0.0f;
    aColors[7][1] = 0.0f;
    aColors[7][2] = 0.0f;
    aColors[7][3] = 0.0f;

    PR_vAddPrimsToDisplayList(GX_TRIANGLESTRIP, aVerts[0], aColors[0], NULL, 8);
    DS_vEnableZBufferUpdate(1);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    RenderState_Flush();
}

// Draws the effects set for this frame over every view.
void PostFx_DrawPostFx(void) {
    if (!PostFx_IsDisabled()) {
        PostFx_DrawFocusAllViews();
        PostFx_DrawBlurAllViews();
        PostFx_DrawFadeAllViews();
    }
}

// Draws the focus effect of each view in use that has one, for this frame only.
static void PostFx_DrawFocusAllViews(void) {
    int i;

    for (i = 0; i < VIEWCONTROLLER_NUM_VIEWS; i++) {
        if (gPostFxFocus[i].bOn && ViewController_IsActive(i)) {
            PostFx_DrawFocus(gPostFxFocus[i].vColor, gPostFxFocus[i].fX, gPostFxFocus[i].fY,
                             gPostFxFocus[i].bBlur, i, gDispFrameCount & 1);
            gPostFxFocus[i].bOn = 0;
        }
    }
}

// Draws the blur of each view in use that has one, for this frame only.
static void PostFx_DrawBlurAllViews(void) {
    int i;

    for (i = 0; i < VIEWCONTROLLER_NUM_VIEWS; i++) {
        if (gPostFxBlur[i].bOn && ViewController_IsActive(i)) {
            PostFx_DrawBlur(gDispFrameCount & 1, i, gPostFxBlur[i].fBlur, gPostFxBlur[i].fShake);
            gPostFxBlur[i].bOn = 0;
        }
    }
    GxUtil_StopAlphaMask();
}

// Draws the fade color of each view in use that has one, for this frame only. The current camera is
// given the view's rectangle for it, and gets its own back after.
static void PostFx_DrawFadeAllViews(void) {
    int i;
    f32 aVerts[8];
    VM_SViewport* pRect;
    VM_SViewport* pViewRect;
    f32 fLeft;
    f32 fTop;
    f32 fHeight;
    f32 fWidth;

    PR_vSetCurrentUsage(PR_USAGE_2D);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetDrawFlags(DS_DRAW_BLENDED);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    RenderState_Flush();
    pRect = RC_spGetRenderCtxViewport(RC_spGetCurrentRenderCtx());
    fLeft = pRect->fLeft;
    fTop = pRect->fTop;
    fWidth = pRect->fWidth;
    fHeight = pRect->fHeight;
    for (i = 0; i < VIEWCONTROLLER_NUM_VIEWS; i++) {
        if (gPostFxFade[i].bOn && ViewController_IsActive(i)) {
            pViewRect = RC_spGetRenderCtxViewport(ViewController_GetRenderContext(i));
            VM_vSetViewportRect(pRect, pViewRect->fLeft, pViewRect->fTop, pViewRect->fWidth,
                                pViewRect->fHeight);
            RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
            RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
            RenderState_SetViewport(RC_spGetCurrentRenderCtx());
            RenderState_SetCameraMatrices();
            RenderState_Flush();
            PR_vFillVerticesWith2DRect(aVerts, NULL, 0.0f, 0.0f, 1.0f, 1.0f);
            PR_vSetCurrentColor(gPostFxFade[i].vColor);
            PR_vAddPrimsToDisplayList(PR_RECTANGLES, aVerts, NULL, NULL, 2);
            gPostFxFade[i].bOn = 0;
        }
    }
    VM_vSetViewportRect(pRect, fLeft, fTop, fWidth, fHeight);
    RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
    RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_SetCameraMatrices();
    DS_vEnableZBufferUpdate(1);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    RenderState_Flush();
}

// Draws a color over the whole screen at once.
void PostFx_AddTintToFullScreenNow(f32* color) {
    f32 aVerts[8];
    f32 aUVs[8];

    PR_vSetCurrentUsage(PR_USAGE_2D);
    RenderView_SetFullViewport();
    DS_vEnableZBufferUpdate(0);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetDrawFlags(DS_DRAW_BLENDED);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    RenderState_Flush();
    PR_vFillVerticesWith2DRect(aVerts, aUVs, 0.0f, 0.0f, 1.0f, 1.0f);
    PR_vSetCurrentColor(color);
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aVerts, NULL, NULL, 2);
    DS_vEnableZBufferUpdate(1);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    RenderState_Flush();
}

void PostFx_GetFadeColor(int nView, f32* pOut) {
    LLMath_CopyVec(gPostFxFade[nView].vColor, pOut);
}

// Draws the last frame's picture over a view at alpha fBlur, moved by up to half of fShake each way.
// nField picks which of the two textures of the same picture is used.
static void PostFx_DrawBlur(int nField, int nView, f32 fBlur, f32 fShake) {
    f32 vColor[4];
    f32 aVerts[8];
    f32 aUVs[8];
    VM_SViewport* pRect;
    f32 fLeft;
    f32 fTop;
    f32 fRight;
    f32 fBottom;
    f32 fOffsetX;
    f32 fOffsetY;

    pRect = ViewController_GetRenderContext(nView)->pViewport;
    fLeft = pRect->fLeft;
    fTop = pRect->fTop;
    fRight = pRect->fLeft + pRect->fWidth;
    fBottom = pRect->fTop + pRect->fHeight;
    DS_vEnableZBufferUpdate(0);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetConstantAlphaOn(1);
    RenderState_SetConstantAlpha(255.0f * fBlur);
    DS_vSetAlphaTestMode(0, DS_COMPARE_LESS, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetTexture(nField ? &gPostFxScreenTextures[0] : &gPostFxScreenTextures[1]);
    PR_vFillVerticesWith2DRect(aVerts, NULL, fLeft, fTop, fRight, fBottom);
    aUVs[0] = aVerts[0];
    aUVs[1] = aVerts[1];
    aUVs[4] = aVerts[4];
    aUVs[5] = aVerts[5];
    fOffsetX = fShake * (Misc_RandFuncf(RANDOM_PRESENTATION) - 0.5f);
    fOffsetY = fShake * (Misc_RandFuncf(RANDOM_PRESENTATION) - 0.5f);
    aVerts[0] += fOffsetX;
    aVerts[1] += fOffsetY;
    aVerts[4] += fOffsetX;
    aVerts[5] += fOffsetY;
    vColor[0] = 0.5f;
    vColor[1] = 0.5f;
    vColor[2] = 0.5f;
    vColor[3] = 1.0f;
    PR_vSetCurrentColor(vColor);
    PR_vSetCurrentUsage(PR_USAGE_2D);
    RenderState_Flush();
    // The alpha comes from the stage before: the constant alpha, less where the interface set
    // the screen's alpha; not the picture's own.
    GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aVerts, NULL, aUVs, 2);
    DS_vEnableZBufferUpdate(1);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_SetConstantAlphaOn(0);
    RenderState_Flush();
}

// After the views are drawn and before the interface: when any view is blurred, clears the screen's
// alpha, so that what is drawn next marks the pixels it covers.
void PostFx_SetUpViewsForBlurring(void) {
    int i;

    for (i = 0; i < VIEWCONTROLLER_NUM_VIEWS; i++) {
        if (gPostFxBlur[i].bOn) {
            PostFx_SetUpViewForBlurring(gDispFrameCount & 1, RC_spGetCurrentRenderCtx());
            return;
        }
    }
}

// After the interface is drawn: for each blurred view, copies the screen's alpha, to keep the blur
// off the interface.
void PostFx_RestoreViewsForBlurring(void) {
    int i;

    for (i = 0; i < VIEWCONTROLLER_NUM_VIEWS; i++) {
        if (gPostFxBlur[i].bOn) {
            PostFx_RestoreViewForBlurring(gDispFrameCount & 1, ViewController_GetRenderContext(i));
        }
    }
}

// Clears the screen's alpha inside the render context's viewport.
static void PostFx_SetUpViewForBlurring(int nField, RC_SRenderCtx* pCamera) {
    GxUtil_ClearAlphaRect(1, pCamera->pViewport->fLeft, pCamera->pViewport->fTop,
                          pCamera->pViewport->fLeft + pCamera->pViewport->fWidth,
                          pCamera->pViewport->fTop + pCamera->pViewport->fHeight);
}

// Copies the screen's alpha, and has the next draws go through it.
static void PostFx_RestoreViewForBlurring(int nField, RC_SRenderCtx* pCamera) {
    GxUtil_StartAlphaMask(1);
}

// Draws a color over a view as a fan from (fCenterX, fCenterY), given as fractions of the view, to
// its edges: clear at the center and thicker with the distance from it, up to the color's own alpha at
// the corner of the screen farthest away. No caller sets bBlur, so the screen copy
// under the fan is never drawn.
static void PostFx_DrawFocus(f32* pColor, f32 fCenterX, f32 fCenterY, u8 bBlur, int nView, int nField) {
    f32 aVerts[POSTFX_FAN_NUM_VERTS][4];
    f32 aUVs[POSTFX_FAN_NUM_VERTS][4];
    f32 aColors[POSTFX_FAN_NUM_VERTS][4];
    RC_SRenderCtx* pCamera;
    VM_SViewport* pRect;
    f32 fLeft;
    f32 fRight;
    f32 fTop;
    f32 fBottom;
    f32 fMaxDistance;
    f32 fDistanceXSquared;
    f32 fDistanceYSquared;
    f32 fAlpha;

    pCamera = ViewController_GetRenderContext(nView);
    pRect = pCamera->pViewport;
    if (bBlur) {
        PostFx_DrawFocusScreenCopy(nField, pCamera);
    }
    fLeft = pRect->fLeft;
    fTop = pRect->fTop;
    fRight = fLeft + pRect->fWidth;
    fBottom = fTop + pRect->fHeight;
    fCenterX = fCenterX * pRect->fWidth + pRect->fLeft;
    fCenterY = fCenterY * pRect->fHeight + pRect->fTop;
    DS_vEnableZBufferUpdate(0);
    if (bBlur) {
        RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    } else {
        RenderState_SetDrawFlags(DS_DRAW_BLENDED);
    }
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(0, DS_COMPARE_LESS, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetTexture(&gPostFxFocusTexture);
    PR_vSetCurrentUsage(PR_USAGE_2D);
    RenderState_Flush();

    // The distance to the farthest corner of the screen.
    if (fCenterX < 0.5f) {
        if (fCenterY < 0.5f) {
            fMaxDistance = Math_Sqrt((1.0f - fCenterY) * (1.0f - fCenterY) +
                                     (1.0f - fCenterX) * (1.0f - fCenterX));
        } else {
            fMaxDistance = Math_Sqrt(fCenterY * fCenterY + (1.0f - fCenterX) * (1.0f - fCenterX));
        }
    } else if (fCenterY < 0.5f) {
        fMaxDistance = Math_Sqrt(fCenterX * fCenterX + (1.0f - fCenterY) * (1.0f - fCenterY));
    } else {
        fMaxDistance = Math_Sqrt(fCenterY * fCenterY + fCenterX * fCenterX);
    }

    aVerts[0][0] = fCenterX;
    aVerts[0][1] = fCenterY;
    aVerts[0][2] = 1.0f;
    aVerts[0][3] = 1.0f;
    aUVs[0][0] = fCenterX;
    aUVs[0][1] = (f32)POSTFX_COPY_HEIGHT * fCenterY / (f32)POSTFX_FOCUS_HEIGHT;
    aUVs[0][2] = 1.0f;
    aUVs[0][3] = 1.0f;
    aColors[0][0] = pColor[0];
    aColors[0][1] = pColor[1];
    aColors[0][2] = pColor[2];
    aColors[0][3] = 0.0f;
    PostFx_FillFocusEdge(aVerts[POSTFX_FAN_EDGE(0)], aColors[POSTFX_FAN_EDGE(0)], aUVs[POSTFX_FAN_EDGE(0)],
                         POSTFX_FAN_VERTS_PER_EDGE, pColor, fCenterX, fCenterY, fLeft, fTop,
                         fRight, fTop, fMaxDistance);
    PostFx_FillFocusEdge(aVerts[POSTFX_FAN_EDGE(1)], aColors[POSTFX_FAN_EDGE(1)], aUVs[POSTFX_FAN_EDGE(1)],
                         POSTFX_FAN_VERTS_PER_EDGE, pColor, fCenterX, fCenterY, fRight, fTop,
                         fRight, fBottom, fMaxDistance);
    PostFx_FillFocusEdge(aVerts[POSTFX_FAN_EDGE(2)], aColors[POSTFX_FAN_EDGE(2)], aUVs[POSTFX_FAN_EDGE(2)],
                         POSTFX_FAN_VERTS_PER_EDGE, pColor, fCenterX, fCenterY, fRight, fBottom,
                         fLeft, fBottom, fMaxDistance);
    PostFx_FillFocusEdge(aVerts[POSTFX_FAN_EDGE(3)], aColors[POSTFX_FAN_EDGE(3)], aUVs[POSTFX_FAN_EDGE(3)],
                         POSTFX_FAN_VERTS_PER_EDGE, pColor, fCenterX, fCenterY, fLeft, fBottom,
                         fLeft, fTop, fMaxDistance);

    // The fan closes at the first corner.
    fDistanceXSquared = (fLeft - fCenterX) * (fLeft - fCenterX);
    fDistanceYSquared = (fTop - fCenterY) * (fTop - fCenterY);
    aVerts[POSTFX_FAN_NUM_VERTS - 1][0] = fLeft;
    aVerts[POSTFX_FAN_NUM_VERTS - 1][1] = fTop;
    aVerts[POSTFX_FAN_NUM_VERTS - 1][2] = 1.0f;
    aVerts[POSTFX_FAN_NUM_VERTS - 1][3] = 1.0f;
    aUVs[POSTFX_FAN_NUM_VERTS - 1][0] = fLeft;
    aUVs[POSTFX_FAN_NUM_VERTS - 1][1] = (f32)POSTFX_COPY_HEIGHT * fTop / (f32)POSTFX_FOCUS_HEIGHT;
    aUVs[POSTFX_FAN_NUM_VERTS - 1][2] = 1.0f;
    aUVs[POSTFX_FAN_NUM_VERTS - 1][3] = 1.0f;
    fAlpha = pColor[3] * ((f32)Math_Sqrt(fDistanceXSquared + fDistanceYSquared) / fMaxDistance);
    fAlpha = (fAlpha < 0.0f) ? 0.0f : ((fAlpha > pColor[3]) ? pColor[3] : fAlpha);
    aColors[POSTFX_FAN_NUM_VERTS - 1][0] = pColor[0];
    aColors[POSTFX_FAN_NUM_VERTS - 1][1] = pColor[1];
    aColors[POSTFX_FAN_NUM_VERTS - 1][2] = pColor[2];
    aColors[POSTFX_FAN_NUM_VERTS - 1][3] = fAlpha;
    PR_vAddPrimsToDisplayList(GX_TRIANGLEFAN, aVerts[0], aColors[0], aUVs[0], POSTFX_FAN_NUM_VERTS);
    DS_vEnableZBufferUpdate(1);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_Flush();
}

// Fills a fan edge's vertices, spaced evenly from (fStartX, fStartY) towards the end point. Each gets
// pColor with its alpha scaled by the vertex's distance from the center, and the same point of the
// screen copy as its texture coordinates.
static void PostFx_FillFocusEdge(f32* pVerts, f32* pColors, f32* pUVs, int nVerts, f32* pColor,
                                 f32 fCenterX, f32 fCenterY, f32 fStartX, f32 fStartY, f32 fEndX,
                                 f32 fEndY, f32 fMaxDistance) {
    f32* pOutVert;
    f32* pOutUV;
    f32* pOutColor;
    f32* pInColor;
    int nCount;
    int i;
    f32 fX;
    f32 fY;
    f32 fDistanceXSquared;
    f32 fDistanceYSquared;
    f32 fAlpha;

    pOutVert = pVerts;
    pOutUV = pUVs;
    pOutColor = pColors;
    pInColor = pColor;
    nCount = nVerts;
    for (i = 0; i < nCount; i++) {
        fX = (f32)i * ((fEndX - fStartX) / (f32)nCount) + fStartX;
        fY = (f32)i * ((fEndY - fStartY) / (f32)nCount) + fStartY;
        fDistanceXSquared = (fX - fCenterX) * (fX - fCenterX);
        fDistanceYSquared = (fY - fCenterY) * (fY - fCenterY);
        fAlpha = pInColor[3] * ((f32)Math_Sqrt(fDistanceXSquared + fDistanceYSquared) / fMaxDistance);
        fAlpha = (fAlpha < 0.0f) ? 0.0f : ((fAlpha > pInColor[3]) ? pInColor[3] : fAlpha);
        pOutVert[0] = fX;
        pOutVert[1] = fY;
        pOutVert[2] = 1.0f;
        pOutVert[3] = 1.0f;
        pOutVert += 4;
        pOutUV[0] = fX;
        pOutUV[1] = (f32)POSTFX_COPY_HEIGHT * fY / (f32)POSTFX_FOCUS_HEIGHT;
        pOutUV[2] = 1.0f;
        pOutUV[3] = 1.0f;
        pOutUV += 4;
        pOutColor[0] = pInColor[0];
        pOutColor[1] = pInColor[1];
        pOutColor[2] = pInColor[2];
        pOutColor[3] = fAlpha;
        pOutColor += 4;
    }
}

// Never runs, as no caller sets bBlur: draws the last frame's picture into a POSTFX_FOCUS_WIDTH by
// POSTFX_FOCUS_HEIGHT corner of the frame, across the view's width and from its top to twice its bottom.
// nField picks which of the two textures of the same picture is used.
static void PostFx_DrawFocusScreenCopy(int nField, RC_SRenderCtx* pCamera) {
    f32 vColor[4];
    f32 aVerts[8];
    f32 aUVs[8];
    VM_SViewport* pRect;
    f32 fLeft;
    f32 fTop;
    f32 fRight;
    f32 fBottom;

    pRect = pCamera->pViewport;
    fLeft = pRect->fLeft;
    fTop = pRect->fTop;
    fRight = pRect->fLeft + pRect->fWidth;
    fBottom = pRect->fTop + pRect->fHeight;
    DS_vEnableZBufferUpdate(0);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED);
    DS_vSetAlphaTestMode(0, DS_COMPARE_LESS, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetTexture(nField ? &gPostFxScreenTextures[1] : &gPostFxScreenTextures[0]);
    RenderState_SetRenderSurface(RENDERSURFACE_OFFSCREEN, POSTFX_COPY_WIDTH, POSTFX_COPY_HEIGHT, 0,
                                 DS_WRITE_ALL, RENDERSURFACE_FORMAT_32BIT);
    RenderView_SetScreenSize(POSTFX_FOCUS_WIDTH, POSTFX_FOCUS_HEIGHT, 1.0f, 1.0f);
    RenderView_SetViewport(0.0f, 0.0f, 1.0f, 1.0f);
    RenderView_UpdateViewport();
    PR_vFillVerticesWith2DRect(aVerts, NULL, fLeft, fTop, fRight, 2.0f * fBottom);
    aUVs[0] = aVerts[0];
    aUVs[1] = aVerts[1];
    aUVs[4] = aVerts[4];
    aUVs[5] = aVerts[5];
    vColor[0] = 0.5f;
    vColor[1] = 0.5f;
    vColor[2] = 0.5f;
    vColor[3] = 1.0f;
    PR_vSetCurrentColor(vColor);
    PR_vSetCurrentUsage(PR_USAGE_2D);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aVerts, NULL, aUVs, 2);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    DS_vEnableZBufferUpdate(1);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderView_SetScreenSize(SCREEN_WIDTH, SCREEN_HEIGHT, 1.0f, 1.0f);
    RC_ApplyViewport(pCamera);
    RenderState_Flush();
}

// Keeps a half-size copy of the finished frame for the next frame's effects.
void PostFx_CopyScreenToBuffer(void) {
    if (gpPostFxScreenCopy != NULL) {
        GXSetZMode(0, GX_LEQUAL, 0);
        GXSetTexCopySrc(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
        GXSetTexCopyDst(POSTFX_COPY_WIDTH, POSTFX_COPY_HEIGHT, GX_TF_RGBA8, 1);
        GXCopyTex(gpPostFxScreenCopy, 0);
        GXPixModeSync();
        GXInvalidateTexAll();
    }
}

void PostFx_SetScreenDimmingPercentage(int viewController, f32 fPercent) {
    gPostFxDimming[viewController] = fPercent;
}

// Covers the view being drawn in black, by its share (0..1) of the tuning's darkening.
void PostFx_DrawScreenDimming(int nView) {
    f32 vColor[4];
    f32 aVerts[16];    // only the first 8 are used
    f32 fPercent;

    fPercent = gPostFxDimming[nView];
    if (fPercent) {
        vColor[0] = 0.0f;
        vColor[1] = 0.0f;
        vColor[2] = 0.0f;
        vColor[3] = gpCamTuning->fScreenDarkenAlpha * fPercent;
        PR_vSetCurrentUsage(PR_USAGE_2D);
        RenderState_SetDrawFlags(DS_DRAW_BLENDED);
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
        DS_vEnableZBufferUpdate(0);
        DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        PR_vSetCurrentColor(vColor);
        RenderState_Flush();
        PR_vFillVerticesWith2DRect(aVerts, NULL, 0.0f, 0.0f, 1.0f, 1.0f);
        PR_vAddPrimsToDisplayList(PR_RECTANGLES, aVerts, NULL, NULL, 2);
        DS_vEnableZBufferUpdate(1);
        DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
        RenderState_Flush();
    }
}

// The effects are always on.
static u8 PostFx_IsDisabled(void) {
    return 0;
}
