// goballfx.c: the scene's light sets and the ball marker (include/lighting.h). It keeps four sets of
// five lights (four directional lights and an ambient one), fills the current set from the hole's
// lights (LF_vSetLightingEnvironment) or from a caller's settings (LF_vSetLightModifiers), and draws a
// small marker quad on the ground under the ball.

#include "lighting.h"
#include "camera.h"
#include "ball.h"
#include "charstate.h"

f32       gBallMarkerVerts[5][12];
u8        gBallMarkerVertColors[5][16];
f32       gBallMarkerTexCoords[5][8];
ShaderObject gBallMarkerMesh;
TexEntry* gpBallMarkerTex;
TexBank*  gpBallMarkerBank;
u8        gbBallMarkerRestartBuffer;

u8 gBallMarkerPlayerColors[6][4] = {
    {0x32, 0x80, 0x32, 0x80}, {0x80, 0x32, 0x32, 0x80}, {0x80, 0x80, 0x32, 0x80}, {0x32, 0x80, 0x80, 0x80},
};

void BFX_vInit(void) {
    s32 desc[2];
    TG_iFindTextureGroupAndTexture(FEtm_PackName("marker"), &gpBallMarkerBank, &gpBallMarkerTex);
    desc[0] = 0x10;
    desc[1] = 4;
    SD_InitShaderObject(&gBallMarkerMesh, 0, desc);
}

void fn_80093AD4(void) {
    gbBallMarkerRestartBuffer = 1;
}

// Draws the player's ball marker: a quad 0.04 across in the player's colour, just above the ground
// under the ball; nothing where there is no ground.
void BFX_vRender(Ball* pBall, int nPlayer) {
    u16 aIndex[4] = {0, 1, 2, 3};
    DynRenderFill desc;
    f32* pPos;
    f32 fGround;
    f32 fSize;
    fGround = Ter_GetSupportingWorldHeight(Ter_GetTGD(), pBall->vPos);
    if (-65536.125f != fGround) {
        RenderState_SetBankTexture(gpBallMarkerBank, gpBallMarkerTex);
        RenderState_SetCameraMatrices();
        RenderState_SetBlendFactors(4, 5);
        pPos = gBallMarkerVerts[nPlayer];
        fSize = 0.02f;
        pPos[0] = pBall->vPos[0] - fSize;
        pPos[1] = 0.01f + fGround;
        pPos[2] = pBall->vPos[2] - fSize;
        pPos[3] = pBall->vPos[0] - fSize;
        pPos[4] = 0.01f + fGround;
        pPos[5] = pBall->vPos[2] + fSize;
        pPos[6] = pBall->vPos[0] + fSize;
        pPos[7] = 0.01f + fGround;
        pPos[8] = pBall->vPos[2] - fSize;
        pPos[9] = pBall->vPos[0] + fSize;
        pPos[10] = 0.01f + fGround;
        pPos[11] = pBall->vPos[2] + fSize;
        gBallMarkerVertColors[nPlayer][0] = gBallMarkerPlayerColors[nPlayer][0];
        gBallMarkerVertColors[nPlayer][1] = gBallMarkerPlayerColors[nPlayer][1];
        gBallMarkerVertColors[nPlayer][2] = gBallMarkerPlayerColors[nPlayer][2];
        gBallMarkerVertColors[nPlayer][3] = gBallMarkerPlayerColors[nPlayer][3];
        // fake match: these three assignments leave pPos unchanged: each ORs a value into the high
        // word of a 64-bit copy of pPos and keeps the low word. Only the sign extensions (srawi)
        // of that dead high word survive to register allocation, and they are deleted after it:
        // the first moves the red load / UV row setup to the original's order, the second keeps
        // nPlayer * 4 and the sign word of (s64)nPlayer live past the UV row setup (blue in r8,
        // nPlayer * 32 in r10), and the third's (s64)nPlayer makes that sign word a late-coloured
        // frontend temp (r9 in the original, where nothing else uses r9).
        pPos = (f32*)(s32)((u64)(u32)pPos | (((u64)(s64)(s32)gBallMarkerVertColors[nPlayer] >> 32 |
                                               (u64)(u32)gBallMarkerTexCoords[nPlayer]) << 32));
        pPos = (f32*)(s32)((u64)(u32)pPos | (((u64)(s64)(nPlayer * 4 | (s32)((s64)nPlayer >> 32)) >> 32 |
                                               (u64)(u32)nPlayer) << 32));
        gBallMarkerVertColors[nPlayer][4] = gBallMarkerPlayerColors[nPlayer][0];
        gBallMarkerVertColors[nPlayer][5] = gBallMarkerPlayerColors[nPlayer][1];
        gBallMarkerVertColors[nPlayer][6] = gBallMarkerPlayerColors[nPlayer][2];
        gBallMarkerVertColors[nPlayer][7] = gBallMarkerPlayerColors[nPlayer][3];
        gBallMarkerVertColors[nPlayer][8] = gBallMarkerPlayerColors[nPlayer][0];
        gBallMarkerVertColors[nPlayer][9] = gBallMarkerPlayerColors[nPlayer][1];
        gBallMarkerVertColors[nPlayer][10] = gBallMarkerPlayerColors[nPlayer][2];
        gBallMarkerVertColors[nPlayer][11] = gBallMarkerPlayerColors[nPlayer][3];
        gBallMarkerVertColors[nPlayer][12] = gBallMarkerPlayerColors[nPlayer][0];
        gBallMarkerVertColors[nPlayer][13] = gBallMarkerPlayerColors[nPlayer][1];
        gBallMarkerVertColors[nPlayer][14] = gBallMarkerPlayerColors[nPlayer][2];
        gBallMarkerVertColors[nPlayer][15] = gBallMarkerPlayerColors[nPlayer][3];
        gBallMarkerTexCoords[nPlayer][0] = 0.0f;
        // fake match: pPos unchanged (see above).
        pPos = (f32*)(s32)((u64)(u32)pPos | (((u64)(s64)nPlayer >> 32 | (u64)(u32)nPlayer) << 32));
        gBallMarkerTexCoords[nPlayer][1] = 0.0f;
        gBallMarkerTexCoords[nPlayer][2] = 0.0f;
        gBallMarkerTexCoords[nPlayer][3] = 1.0f;
        gBallMarkerTexCoords[nPlayer][4] = 1.0f;
        gBallMarkerTexCoords[nPlayer][5] = 0.0f;
        gBallMarkerTexCoords[nPlayer][6] = 1.0f;
        gBallMarkerTexCoords[nPlayer][7] = 1.0f;
        RenderState_SetDrawFlags(0x70);
        RenderState_SetClipMode(GX_CLIP_ENABLE);
        RenderState_Flush();
        desc.nCount = 4;
        desc.nVerts = 4;
        desc.pDraws = NULL;
        desc.pIndices = aIndex;
        desc.pPos = pPos;
        desc.pColour = gBallMarkerVertColors[nPlayer];
        desc.pTexCoord = gBallMarkerTexCoords[nPlayer];
        SD_FillShaderObject(&gBallMarkerMesh, &desc, gbBallMarkerRestartBuffer);
        SD_DrawShaderObject(&gBallMarkerMesh);
        gbBallMarkerRestartBuffer = 0;
    }
}

void fn_80093D14(void) {
    SD_FreeShaderObject(&gBallMarkerMesh);
}
