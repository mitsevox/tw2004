// goballfx.c: the ball markers. Each player's is a small quad with the "marker" texture, in the
// player's color, drawn on the ground where the player's ball lies.

#include "camera.h"
#include "ball.h"
#include "charstate.h"

#define BFX_NUM_MARKERS NUM_PLAYER_SLOTS    // one a player

// Each marker's corners, vertex colors and texture coordinates.
f32       gBallMarkerVerts[BFX_NUM_MARKERS][12];
u8        gBallMarkerVertColors[BFX_NUM_MARKERS][4][4];
f32       gBallMarkerTexCoords[BFX_NUM_MARKERS][8];
ShaderObject gBallMarkerMesh;           // all the markers are drawn through it
TX_STextureGroupTexture* gpBallMarkerTex; // the "marker" texture
TX_STextureGroup* gpBallMarkerBank;       // and its bank
u8        gbBallMarkerRestartBuffer;    // the next marker drawn is the frame's first: it replaces what
                                        // the mesh holds

u8 gBallMarkerPlayerColors[6][4] = {
    {0x32, 0x80, 0x32, 0x80}, {0x80, 0x32, 0x32, 0x80}, {0x80, 0x80, 0x32, 0x80}, {0x32, 0x80, 0x80, 0x80},
};

void BFX_vInit(void) {
    DynRenderSize size;

    TG_iFindTextureGroupAndTexture(FEtm_PackName("marker"), &gpBallMarkerBank, &gpBallMarkerTex);
    size.nMaxVerts = 16;
    size.nMaxDraws = 4;
    SD_InitShaderObject(&gBallMarkerMesh, SD_TYPE_PRELIT_TEXTURED, &size);
}

void BFX_StartFrame(void) {
    gbBallMarkerRestartBuffer = 1;
}

// Draws a player's ball marker: a quad 0.04 across in the player's color, 0.01 above the ground
// under the ball; nothing where there is no ground.
void BFX_vRender(PhysicsBall_t* pBall, int id) {
    u16 aIndices[4] = {0, 1, 2, 3};
    DynRenderFill fill;
    f32 fGround;
    f32 fHalfSize;
    int i;

    fGround = Ter_GetSupportingWorldHeight(Ter_GetTGD(), pBall->location);
    if (TER_NO_GROUND != fGround) {
        RenderState_SetBankTexture(gpBallMarkerBank, gpBallMarkerTex);
        RenderState_SetCameraMatrices();
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
        fHalfSize = 0.02f;
        gBallMarkerVerts[id][0] = pBall->location[0] - fHalfSize;
        gBallMarkerVerts[id][1] = 0.01f + fGround;
        gBallMarkerVerts[id][2] = pBall->location[2] - fHalfSize;
        gBallMarkerVerts[id][3] = pBall->location[0] - fHalfSize;
        gBallMarkerVerts[id][4] = 0.01f + fGround;
        gBallMarkerVerts[id][5] = pBall->location[2] + fHalfSize;
        gBallMarkerVerts[id][6] = pBall->location[0] + fHalfSize;
        gBallMarkerVerts[id][7] = 0.01f + fGround;
        gBallMarkerVerts[id][8] = pBall->location[2] - fHalfSize;
        gBallMarkerVerts[id][9] = pBall->location[0] + fHalfSize;
        gBallMarkerVerts[id][10] = 0.01f + fGround;
        gBallMarkerVerts[id][11] = pBall->location[2] + fHalfSize;
        for (i = 0; i < 4; i++) {
            gBallMarkerVertColors[id][i][0] = gBallMarkerPlayerColors[id][0];
            gBallMarkerVertColors[id][i][1] = gBallMarkerPlayerColors[id][1];
            gBallMarkerVertColors[id][i][2] = gBallMarkerPlayerColors[id][2];
            gBallMarkerVertColors[id][i][3] = gBallMarkerPlayerColors[id][3];
        }
        gBallMarkerTexCoords[id][0] = 0.0f;
        gBallMarkerTexCoords[id][1] = 0.0f;
        gBallMarkerTexCoords[id][2] = 0.0f;
        gBallMarkerTexCoords[id][3] = 1.0f;
        gBallMarkerTexCoords[id][4] = 1.0f;
        gBallMarkerTexCoords[id][5] = 0.0f;
        gBallMarkerTexCoords[id][6] = 1.0f;
        gBallMarkerTexCoords[id][7] = 1.0f;
        RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_FOG | DS_DRAW_BLENDED);
        RenderState_SetClipMode(GX_CLIP_ENABLE);
        RenderState_Flush();
        fill.nCount = 4;
        fill.nVerts = 4;
        fill.pDraws = NULL;
        fill.pIndices = aIndices;
        fill.pPos = gBallMarkerVerts[id];
        fill.pColor = gBallMarkerVertColors[id];
        fill.pTexCoord = gBallMarkerTexCoords[id];
        SD_FillShaderObject(&gBallMarkerMesh, &fill, gbBallMarkerRestartBuffer);
        SD_DrawShaderObject(&gBallMarkerMesh);
        gbBallMarkerRestartBuffer = 0;
    }
}

void BFX_vClose(void) {
    SD_FreeShaderObject(&gBallMarkerMesh);
}
