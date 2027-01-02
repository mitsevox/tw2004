// DepthField.c: the depth-of-field blur. Each player has an amount of it, which the camera scripts set
// (gDFSettings). While it is on, a half-size copy of the screen is drawn back over the view several
// times.

#include "engine.h"
#include "gx.h"
#include "camera.h"
#include "unsorted/cull.h"
#include "terrain.h"
#include "charstate.h"

static void DF_vDrawBufferToScreen(int nPlayer);
static void DF_CopyAndDraw(int nPlayer);
static void DF_CopyScreen(void);

// The screen copy's size: half the screen's.
#define DF_COPY_WIDTH  256
#define DF_COPY_HEIGHT 224

#define DF_NUM_PASSES 5                 // how many times the copy is drawn

GxTexture gDFBufferTextures[2];
GxTexture gDFScreenCopyTex;
DFBuffer gDFBuffer;
DFSettings gDFSettings[DF_NUM_PLAYERS];

DFBuffer* gpDFBuffer = &gDFBuffer;
f32 gDFPassShift = 0.011f;
f32 gDFPassDepthScale = 0.00315f;
f32 gDFPassShiftDivisor = 3.13f;
f32 gDFPassAlphaDivisor = 1.0f;

f32 gDFUnread;
f32 gDFPassDepthOffset;

static f32 DF_OrderConstants(f32 fValue) {   // fake match: never called, puts 1.0f first in the constants
    return fValue + 1.0f;
}

// Turns the blur off for every player and sets up the textures.
void DF_Init(void) {
    int i;

    gDFUnread = 0.0f;
    gpDFBuffer->pPixels = GxUtil_GetScreenCopyPixels();
    for (i = 0; i < DF_NUM_PLAYERS; i++) {
        gDFSettings[i].bOn = 0;
        gDFSettings[i].fMaxAlpha = 0.0f;
        gDFSettings[i].fAmount = 1.0f;
        gDFSettings[i].vColor[0] = 0.5f;
        gDFSettings[i].vColor[1] = 0.5f;
        gDFSettings[i].vColor[2] = 0.5f;
    }
    GxUtil_InitTexture(&gDFBufferTextures[0], SCREEN_WIDTH, SCREEN_HEIGHT, gDispImageBuffers[0], NULL,
                       GX_TF_RGBA8, GX_TL_IA8, GX_CLAMP, GX_CLAMP);
    GxUtil_InitTexture(&gDFBufferTextures[1], SCREEN_WIDTH, SCREEN_HEIGHT, gDispImageBuffers[1], NULL,
                       GX_TF_RGBA8, GX_TL_IA8, GX_CLAMP, GX_CLAMP);
    GxUtil_InitTexture(&gDFScreenCopyTex, DF_COPY_WIDTH, DF_COPY_HEIGHT, gpDFBuffer->pPixels, NULL,
                       GX_TF_RGB565, GX_TL_IA8, GX_CLAMP, GX_CLAMP);
}

// Sets how much the player's view is blurred, clamped to 0..1; 0 turns the blur off.
void DF_SetAmount(int nPlayer, f32 fAmount) {
    if (fAmount > 1.0f) {
        fAmount = 1.0f;
    }
    if (fAmount < 0.0f) {
        fAmount = 0.0f;
    }
    gDFSettings[nPlayer].fMaxAlpha = 0.8f;
    if (0.0f == fAmount) {
        gDFSettings[nPlayer].bOn = 0;
    } else {
        gDFSettings[nPlayer].bOn = 1;
    }
    gDFSettings[nPlayer].fAmount = fAmount;
}

void DF_TurnOff(int nPlayer) {
    gDFSettings[nPlayer].fMaxAlpha = 0.0f;
    gDFSettings[nPlayer].bOn = 0;
}

// Blurs the current view if the player's blur is on.
void DF_DrawIfOn(int nPlayer) {
    if (gDFSettings[nPlayer].bOn) {
        DF_CopyAndDraw(nPlayer);
    }
}

static void DF_CopyAndDraw(int nPlayer) {
    DF_CopyScreen();
    DF_vDrawBufferToScreen(nPlayer);
}

// Copies the screen into the screen-copy texture at half size.
static void DF_CopyScreen(void) {
    GXSetTexCopySrc(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    GXSetTexCopyDst(DF_COPY_WIDTH, DF_COPY_HEIGHT, GX_TF_RGB565, 1);
    GXCopyTex(GxUtil_GetScreenCopyPixels(), 0);
    GXInvalidateTexAll();
}

// Draws the screen copy back over the current view in several passes. Each is fainter than the one
// before and shifted less, by turns left and right and always up. Each also lies nearer to the
// camera, so with a less-or-equal depth test fewer of them cover what is close.
static void DF_vDrawBufferToScreen(int nPlayer) {
    int i;
    int j;
    int bOdd;
    f32 fDepth;
    f32 fOffset;
    f32 aVerts[8];
    f32 aUVs[8];
    f32 vColor[4];
    VM_SViewport* pRect;
    f32 fLeft;
    f32 fTop;
    f32 fRight;
    f32 fBottom;

    vColor[0] = gDFSettings[nPlayer].vColor[0];
    vColor[1] = gDFSettings[nPlayer].vColor[1];
    vColor[2] = gDFSettings[nPlayer].vColor[2];
    vColor[3] = gDFSettings[nPlayer].fMaxAlpha * gDFSettings[nPlayer].fAmount;
    pRect = RC_spGetCurrentRenderCtx()->pViewport;
    fLeft = pRect->fLeft;
    fTop = pRect->fTop;
    fRight = fLeft + pRect->fWidth;
    fBottom = fTop + pRect->fHeight;
    RenderState_SetTexture(&gDFScreenCopyTex);
    PR_vSetCurrentUsage(PR_USAGE_2D);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetConstantAlphaOn(1);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    for (i = 0; i < DF_NUM_PASSES; i++) {
        PR_vFillVerticesWith2DRect(aVerts, aUVs, 0.0f, 0.0f, 1.0f, 1.0f);
        bOdd = i % 2;
        aUVs[0] = fLeft;
        fOffset = gDFPassShift * ((f32)(DF_NUM_PASSES - i) / (gDFPassShiftDivisor * (f32)(i + 1)));
        aUVs[1] = fTop;
        aUVs[4] = fRight;
        aUVs[5] = fBottom;
        fDepth = 1.0f - ((f32)i * ((f32)i * (gDFPassDepthScale * (f32)i)) + gDFPassDepthOffset);

        // the quad's two corners
        for (j = 0; j < 2; j++) {
            aVerts[j * 4 + 2] = fDepth;
            aVerts[j * 4 + 2] = (aVerts[j * 4 + 2] < 0.0f)
                                    ? 0.0f
                                    : ((aVerts[j * 4 + 2] > 1.0f) ? 1.0f : aVerts[j * 4 + 2]);
            if (bOdd) {
                aVerts[j * 4 + 0] += fOffset;
                aVerts[j * 4 + 1] -= fOffset;
            } else {
                aVerts[j * 4 + 0] -= fOffset;
                aVerts[j * 4 + 1] -= fOffset;
            }
        }

        vColor[0] = gDFSettings[nPlayer].vColor[0];
        vColor[1] = gDFSettings[nPlayer].vColor[1];
        vColor[2] = gDFSettings[nPlayer].vColor[2];
        vColor[3] = gDFSettings[nPlayer].fMaxAlpha * gDFSettings[nPlayer].fAmount /
                    (gDFPassAlphaDivisor * (f32)(i + 1));
        PR_vSetCurrentColor(vColor);
        RenderState_SetConstantAlpha(255.0f * vColor[3]);
        RenderState_Flush();
        PR_vAddPrimsToDisplayList(PR_RECTANGLES, aVerts, NULL, aUVs, 2);
    }
    DS_vEnableZBufferUpdate(1);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderView_SetScreenSize(SCREEN_WIDTH, SCREEN_HEIGHT, 1.0f, 1.0f);
    RC_ApplyCurrentViewport();
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    RenderState_SetConstantAlphaOn(0);
    RenderState_Flush();
}
