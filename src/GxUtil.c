// GxUtil.c: graphics helpers. The alpha mask (a half-size copy of the screen's alpha that the next
// draws go through, used to keep the blur off the interface), the alpha clear of a rectangle, and
// the setting up of texture objects.

#include "engine.h"
#include "gx.h"

#define ALPHAMASK_WIDTH  256
#define ALPHAMASK_HEIGHT 224

GxTexture gAlphaMaskTexture;        // on the screen copy's buffer
s32 gbAlphaMaskInverted;            // draw where the mask is clear; always set while the mask is on
u8  gbAlphaMaskOn;

void GxUtil_InitAlphaMask(void) {
    GxUtil_InitTexture(&gAlphaMaskTexture, ALPHAMASK_WIDTH, ALPHAMASK_HEIGHT, GxUtil_GetScreenCopyPixels(),
                       NULL, GX_TF_I8, GX_TL_IA8, GX_CLAMP, GX_CLAMP);
    gbAlphaMaskOn = 0;
}

void GxUtil_ShutdownAlphaMask_Empty(void) {
}

// Turns alpha writes on and clears the screen's alpha inside the rectangle; its color and depth stay.
// Every caller sets bClear.
void GxUtil_ClearAlphaRect(u8 bClear, f32 fLeft, f32 fTop, f32 fRight, f32 fBottom) {
    f32 aVerts[8];
    f32 vColor[4];

    if (bClear) {
        GXSetAlphaUpdate(1);
        GXSetColorUpdate(0);
        DS_vEnableZBufferUpdate(0);
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
        RenderState_SetDrawFlags(0);
        PR_vFillVerticesWith2DRect(aVerts, NULL, fLeft, fTop, fRight, fBottom);
        vColor[0] = 0.0f;
        vColor[1] = 0.0f;
        vColor[2] = 0.0f;
        vColor[3] = 0.0f;
        PR_vSetCurrentColor(vColor);
        PR_vSetCurrentUsage(PR_USAGE_2D);
        RenderState_Flush();
        PR_vAddPrimsToDisplayList(PR_RECTANGLES, aVerts, NULL, NULL, 2);
        DS_vEnableZBufferUpdate(1);
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
        DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
        GXSetColorUpdate(1);
        RenderState_Flush();
    } else {
        GXSetAlphaUpdate(1);
    }
}

// Copies the screen's alpha into the mask and has the draws from here on go through it.
void GxUtil_StartAlphaMask(int bInverted) {
    GXSetTexCopySrc(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    GXSetTexCopyDst(ALPHAMASK_WIDTH, ALPHAMASK_HEIGHT, GX_CTF_A8, 1);
    GXCopyTex(GxUtil_GetScreenCopyPixels(), 0);
    GXPixModeSync();
    RenderState_SetTexture(&gAlphaMaskTexture);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GREATER, 0);
    RenderState_Flush();
    GXSetNumTevStages(1);
    if (bInverted == 0) {
        GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
        GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ONE);
        GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
        GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA);
        GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
    } else {
        GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
        GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ONE);
        GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
        GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_A1, GX_CA_ZERO, GX_CA_TEXA, GX_CA_ZERO);
        GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
    }
    gbAlphaMaskInverted = bInverted;
    gbAlphaMaskOn = 1;
}

// Ends the alpha mask and turns alpha writes off.
void GxUtil_StopAlphaMask(void) {
    GXSetAlphaUpdate(0);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    RenderState_Flush();
    gbAlphaMaskOn = 0;
    GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_CPREV, GX_CC_ONE, GX_CC_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
    GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
    GXSetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
}

u8 GxUtil_IsAlphaMaskOn(void) {
    return gbAlphaMaskOn;
}

// Sets up TEV stage 0 to give white with one minus the mask as its alpha (the mask is always
// inverted); with bConstantAlpha, scaled by the constant alpha.
void GxUtil_SetAlphaMaskStage(u8 bConstantAlpha) {
    GXColor color = {0, 0, 0, 255};

    GXSetTevColor(GX_TEVREG1, color);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ONE);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
    if (gbAlphaMaskInverted == 0) {
        if (bConstantAlpha) {
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_ZERO);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
        } else {
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
        }
    } else {
        if (bConstantAlpha) {
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_KONST, GX_CA_ZERO, GX_CA_TEXA, GX_CA_ZERO);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
        } else {
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_A1, GX_CA_ZERO, GX_CA_TEXA, GX_CA_ZERO);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
        }
    }
}

// Sets up pTexture for an image; without a palette (pLut NULL) nLutFormat is not used.
void GxUtil_InitTexture(GxTexture* pTexture, int nWidth, int nHeight, void* pImage, void* pLut, int nFormat,
                        int nLutFormat, int nWrapS, int nWrapT) {
    u16 nEntries;

    if (pLut != NULL) {
        GXInitTexObjCI(&pTexture->tex, pImage, nWidth, nHeight, nFormat, nWrapS, nWrapT, 0, GX_TLUT0);
        if (nFormat == GX_TF_C4) {
            nEntries = 16;
        } else if (nFormat == GX_TF_C8) {
            nEntries = 256;
        } else if (nFormat == GX_TF_C8) {
            nEntries = 128;
        } else {
            nEntries = 256;
        }
        GXInitTlutObj(&pTexture->tlut, pLut, nLutFormat, nEntries);
        pTexture->bPalette = 1;
    } else {
        GXInitTexObj(&pTexture->tex, pImage, nWidth, nHeight, nFormat, nWrapS, nWrapT, 0);
        pTexture->bPalette = 0;
    }
}

// Makes pTexture the texture of the next draw.
void RenderState_SetTexture(GxTexture* pTexture) {
    gRenderState.pTexture = pTexture;
    gRenderState.uFlags |= DS_TEXTURE_SINGLE;
}

void* GxUtil_GetScreenCopyPixels(void) {
    return gpScreenCopy->pPixels;
}
