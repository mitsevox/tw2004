// GoBallShadow.c: the balls' shadows. Each player's is a small gray quad with the "shadow" texture,
// drawn on the ground under the ball and a little away from the light.

#include "engine.h"
#include "golfer.h"
#include "ball.h"
#include "camera.h"
#include "terrain.h"
#include "charstate.h"

#define BS_NUM_SHADOWS 5                // one a player

// The quad being drawn: its corners, vertex colors and texture coordinates.
f32 gBallShadowVerts[12];
u8  gBallShadowVertColors[4][4];
f32 gBallShadowTexCoords[8];
ShaderObject gBallShadowMeshes[BS_NUM_SHADOWS];
s32 gBallShadowNumVerts = 4;            // how many vertices BS_vRender colors
TX_STextureGroupTexture* gpBallShadowTex; // the "shadow" texture
TX_STextureGroup* gpBallShadowBank;       // and its bank

void BS_vInit(void) {
    DynRenderSize size;
    int i;

    TG_iFindTextureGroupAndTexture(FEtm_PackName("shadow"), &gpBallShadowBank, &gpBallShadowTex);
    size.nMaxVerts = 4;
    size.nMaxDraws = 1;
    for (i = 0; i < BS_NUM_SHADOWS; i++) {
        SD_InitShaderObject(&gBallShadowMeshes[i], SD_TYPE_PRELIT_TEXTURED, &size);
    }
}

f32 gBallShadowHalfSize = 0.07f;
f32 gBallShadowOffset = 0.01f;          // how far the shadow is moved away from the light

// Draws a player's ball shadow: a quad 0.14 across, 0.005 above the ground under the ball, moved
// 0.01 along the ground away from the light (gSession.vSunPos); nothing where
// there is no ground.
void BS_vRender(PhysicsBall_t* pBall, int iPlayer_p) {
    u16 aIndices[4] = {0, 1, 2, 3};
    f32 vAwayFromLight[4];
    DynRenderFill fill;
    f32 fGround;
    int i;

    fGround = Ter_GetSupportingWorldHeight(Ter_GetTGD(), pBall->location);
    if (TER_NO_GROUND != fGround) {
        RenderState_SetBankTexture(gpBallShadowBank, gpBallShadowTex);
        DS_vEnableZBufferUpdate(0);
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
        RenderState_SetCameraMatrices();
        RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_FOG | DS_DRAW_BLENDED);
        RenderState_SetClipMode(GX_CLIP_ENABLE);
        RenderState_Flush();
        vAwayFromLight[0] = pBall->location[0] - gSession.vSunPos[0];
        vAwayFromLight[1] = 0.0f;
        vAwayFromLight[2] = pBall->location[2] - gSession.vSunPos[2];
        vAwayFromLight[3] = 1.0f;
        LLMath_Normalize3(vAwayFromLight, vAwayFromLight);
        LLMath_Scale3(gBallShadowOffset, vAwayFromLight, vAwayFromLight);
        gBallShadowVerts[0] = vAwayFromLight[0] + (pBall->location[0] - gBallShadowHalfSize);
        gBallShadowVerts[1] = 0.005f + fGround;
        gBallShadowVerts[2] = vAwayFromLight[2] + (pBall->location[2] - gBallShadowHalfSize);
        gBallShadowVerts[3] = vAwayFromLight[0] + (pBall->location[0] - gBallShadowHalfSize);
        gBallShadowVerts[4] = 0.005f + fGround;
        gBallShadowVerts[5] = vAwayFromLight[2] + (pBall->location[2] + gBallShadowHalfSize);
        gBallShadowVerts[6] = vAwayFromLight[0] + (pBall->location[0] + gBallShadowHalfSize);
        gBallShadowVerts[7] = 0.005f + fGround;
        gBallShadowVerts[8] = vAwayFromLight[2] + (pBall->location[2] - gBallShadowHalfSize);
        gBallShadowVerts[9] = vAwayFromLight[0] + (pBall->location[0] + gBallShadowHalfSize);
        gBallShadowVerts[10] = 0.005f + fGround;
        gBallShadowVerts[11] = vAwayFromLight[2] + (pBall->location[2] + gBallShadowHalfSize);
        for (i = 0; gBallShadowNumVerts > i; i++) {
            gBallShadowVertColors[i][0] = 0x80;
            gBallShadowVertColors[i][1] = 0x80;
            gBallShadowVertColors[i][2] = 0x80;
            gBallShadowVertColors[i][3] = 0x80;
        }
        gBallShadowTexCoords[0] = 0.0f;
        gBallShadowTexCoords[1] = 0.0f;
        gBallShadowTexCoords[2] = 0.0f;
        gBallShadowTexCoords[3] = 1.0f;
        gBallShadowTexCoords[4] = 1.0f;
        gBallShadowTexCoords[5] = 0.0f;
        gBallShadowTexCoords[6] = 1.0f;
        gBallShadowTexCoords[7] = 1.0f;
        fill.nCount = 4;
        fill.nVerts = 4;
        fill.pDraws = NULL;
        fill.pIndices = aIndices;
        fill.pPos = gBallShadowVerts;
        fill.pColor = gBallShadowVertColors;
        fill.pTexCoord = gBallShadowTexCoords;
        SD_FillShaderObject(&gBallShadowMeshes[iPlayer_p], &fill, 1);
        SD_DrawShaderObject(&gBallShadowMeshes[iPlayer_p]);
        DS_vEnableZBufferUpdate(1);
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
        DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
        RenderState_Flush();
    }
}

void BS_vClose(void) {
    int i;

    for (i = 0; i < BS_NUM_SHADOWS; i++) {
        SD_FreeShaderObject(&gBallShadowMeshes[i]);
    }
}
