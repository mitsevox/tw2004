// DepthField.c: the depth-of-field blur. It copies the screen into a half-size texture and draws it
// back over the scene (DF_vDrawBufferToScreen), by the settings of five layers (gDFLayers).

#include "engine.h"
#include "gx.h"
#include "camera.h"
#include "terrain.h"
#include "charstate.h"

static void DF_vDrawBufferToScreen(int n);
static void fn_80045880(int n);
static void fn_800458B4(void);

GxTexture gDFBufferTextures[2];
GxTexture gDFScreenCopyTex;
DFBuffer gDFBuffer;
DFLayer gDFLayers[5];

DFBuffer* gpDFBuffer = &gDFBuffer;
f32 gDFPassShift = 0.011f;
f32 gDFPassDepthScale = 0.00315f;
f32 gDFPassShiftDivisor = 3.13f;
f32 gDFPassAlphaDivisor[2] = {1.0f, 0.0f};

f32 gDFUnread;
f32 gDFPassDepthOffset;

// fake match: stands in for a function the original linker stripped. The file's pool starts with
// 1.0f, before the 0.0f DF_Init uses first; its body is unknown.
static f32 DepthField_StrippedFn(f32 x) {
    return x + 1.0f;
}

// Sets up the five layers (off, grey) and the textures of the image buffers and the screen copy.
void DF_Init(void) {
    gDFUnread = 0.0f;
    gpDFBuffer->pPixels = GxUtil_GetScreenCopyPixels();
    gDFLayers[0].bOn = 0;
    gDFLayers[0].fMaxAlpha = 0.0f;
    gDFLayers[0].fAmount = 1.0f;
    gDFLayers[0].aColour[0] = 0.5f;
    gDFLayers[0].aColour[1] = 0.5f;
    gDFLayers[0].aColour[2] = 0.5f;
    gDFLayers[1].bOn = 0;
    gDFLayers[1].fMaxAlpha = 0.0f;
    gDFLayers[1].fAmount = 1.0f;
    gDFLayers[1].aColour[0] = 0.5f;
    gDFLayers[1].aColour[1] = 0.5f;
    gDFLayers[1].aColour[2] = 0.5f;
    gDFLayers[2].bOn = 0;
    gDFLayers[2].fMaxAlpha = 0.0f;
    gDFLayers[2].fAmount = 1.0f;
    gDFLayers[2].aColour[0] = 0.5f;
    gDFLayers[2].aColour[1] = 0.5f;
    gDFLayers[2].aColour[2] = 0.5f;
    gDFLayers[3].bOn = 0;
    gDFLayers[3].fMaxAlpha = 0.0f;
    gDFLayers[3].fAmount = 1.0f;
    gDFLayers[3].aColour[0] = 0.5f;
    gDFLayers[3].aColour[1] = 0.5f;
    gDFLayers[3].aColour[2] = 0.5f;
    gDFLayers[4].bOn = 0;
    gDFLayers[4].fMaxAlpha = 0.0f;
    gDFLayers[4].fAmount = 1.0f;
    gDFLayers[4].aColour[0] = 0.5f;
    gDFLayers[4].aColour[1] = 0.5f;
    gDFLayers[4].aColour[2] = 0.5f;
    GxUtil_InitTexture(&gDFBufferTextures[0], 512, 448, gDispImageBuffers[0], NULL, GX_TF_RGBA8,
                       GX_TL_IA8, GX_CLAMP, GX_CLAMP);
    GxUtil_InitTexture(&gDFBufferTextures[1], 512, 448, gDispImageBuffers[1], NULL, GX_TF_RGBA8,
                       GX_TL_IA8, GX_CLAMP, GX_CLAMP);
    GxUtil_InitTexture(&gDFScreenCopyTex, 256, 224, gpDFBuffer->pPixels, NULL, GX_TF_RGB565,
                       GX_TL_IA8, GX_CLAMP, GX_CLAMP);
}

// Turns layer n on with an amount clamped to 0..1 (off at 0).
void fn_800457B8(int n, f32 fAmount) {
    if (fAmount > 1.0f) {
        fAmount = 1.0f;
    }
    if (fAmount < 0.0f) {
        fAmount = 0.0f;
    }
    gDFLayers[n].fMaxAlpha = 0.8f;
    if (0.0f == fAmount) {
        gDFLayers[n].bOn = 0;
    } else {
        gDFLayers[n].bOn = 1;
    }
    gDFLayers[n].fAmount = fAmount;
}

// Turns layer n off.
void fn_80045824(int n) {
    gDFLayers[n].fMaxAlpha = 0.0f;
    gDFLayers[n].bOn = 0;
}

// Draws layer n if it is on.
void DF_DrawLayerIfOn(int n) {
    if (gDFLayers[n].bOn) {
        fn_80045880(n);
    }
}

static void fn_80045880(int n) {
    fn_800458B4();
    DF_vDrawBufferToScreen(n);
}

// Copies the 512 x 448 screen into the 256 x 224 screen-copy texture.
static void fn_800458B4(void) {
    GXSetTexCopySrc(0, 0, 512, 448);
    GXSetTexCopyDst(256, 224, 4, 1);
    GXCopyTex(GxUtil_GetScreenCopyPixels(), 0);
    GXInvalidateTexAll();
}

// Clamps f to fLo..fHi. fake match: the f64 parameter gives the original's frsp before
// the compares.
static inline f32 DF_Clamp(f64 f, f32 fLo, f32 fHi) {
    return ((f32)f < fLo) ? fLo : (((f32)f > fHi) ? fHi : (f32)f);
}

// Draws the screen copy back over the camera's rectangle five times in layer n's colour, each
// pass shifted less than the one before (alternately left and right) and fainter.
static void DF_vDrawBufferToScreen(int n) {
    int i;
    int j;
    int bOdd;
    f32 fZ;
    f32 fOffset;
    f32 aXY[8];
    f32 aUV[8];
    f32 aColour[4];
    VM_SViewport* pRect;
    f32 fX0;
    f32 fY0;
    f32 fX1;
    f32 fY1;

    aColour[0] = gDFLayers[n].aColour[0];
    aColour[1] = gDFLayers[n].aColour[1];
    aColour[2] = gDFLayers[n].aColour[2];
    aColour[3] = gDFLayers[n].fMaxAlpha * gDFLayers[n].fAmount;
    pRect = ((RenderCamera*)RC_spGetCurrentRenderCtx())->pRect;
    fX0 = pRect->fLeft;
    fY0 = pRect->fTop;
    fX1 = fX0 + pRect->fWidth;
    fY1 = fY0 + pRect->fHeight;
    RenderState_SetTexture(&gDFScreenCopyTex);
    RenderView_SetUseCurrentMatrices(0);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetBlendFactors(4, 5);
    RenderState_SetConstantAlphaOn(1);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    for (i = 0; i < 5; i++) {
        RenderView_MakeQuad(aXY, aUV, 0.0f, 0.0f, 1.0f, 1.0f);
        bOdd = i % 2;
        aUV[0] = fX0;
        fOffset = gDFPassShift * ((f32)(5 - i) / (gDFPassShiftDivisor * (f32)(i + 1)));
        aUV[1] = fY0;
        aUV[4] = fX1;
        aUV[5] = fY1;
        fZ = 1.0f - ((f32)i * ((f32)i * (gDFPassDepthScale * (f32)i)) + gDFPassDepthOffset);

        for (j = 0; j < 2; j++) {
            aXY[j * 4 + 2] = fZ;
            aXY[j * 4 + 2] = DF_Clamp(aXY[j * 4 + 2], 0.0f, 1.0f);
            if (bOdd) {
                aXY[j * 4 + 0] += fOffset;
                aXY[j * 4 + 1] -= fOffset;
            } else {
                aXY[j * 4 + 0] -= fOffset;
                aXY[j * 4 + 1] -= fOffset;
            }
        }

        aColour[0] = gDFLayers[n].aColour[0];
        aColour[1] = gDFLayers[n].aColour[1];
        aColour[2] = gDFLayers[n].aColour[2];
        aColour[3] = gDFLayers[n].fMaxAlpha * gDFLayers[n].fAmount / (gDFPassAlphaDivisor[0] * (f32)(i + 1));
        RenderView_SetColor(aColour);
        RenderState_SetConstantAlpha(255.0f * aColour[3]);
        RenderState_Flush();
        PR_vAddPrimsToDisplayList(PR_RECTANGLES, aXY, NULL, aUV, 2);
    }
    DS_vEnableZBufferUpdate(1);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderView_SetScreenSize(512, 448, 1.0f, 1.0f);
    RC_ApplyCurrentViewport();
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    RenderState_SetConstantAlphaOn(0);
    RenderState_Flush();
}
