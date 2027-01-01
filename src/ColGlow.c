// ColGlow.c: the glow list's shader object, and the drawing of the glows queued on the current list.

#include "glows.h"
#include "gx.h"
#include "unsorted/cull.h"
#include "terrain.h"

TGlowRenderList gGlowLists[GLOW_NUM_LISTS];
static ShaderObject gGlowShaderObject;
TGlowRenderList* gpCurrentGlowList;

void ColGlow_InitModule(void) {
    SD_InitShaderObject(&gGlowShaderObject, SD_TYPE_GLOWS, NULL);
    gpCurrentGlowList = NULL;
}

void ColGlow_CloseModule(void) {
    SD_FreeShaderObject(&gGlowShaderObject);
}

// Draws the queued glows in two passes, the depth-tested ones and then those over everything, adding
// their color to the picture and leaving the depth buffer alone. They are drawn in camera space; the
// model matrix ends as the identity.
void ColGlow_RenderAllGlowInCurrentList(void) {
    GlowDrawDesc desc;
    Camera* pCamera = RC_spGetCurrentRenderCtx();
    CamLens* pLens = RC_spGetRenderCtxCamera(pCamera);
    f32 (*pMtx)[4];

    if (gpCurrentGlowList != NULL && gpCurrentGlowList->nCount > 0) {
        pMtx = pLens->mWorldToView;
        RC_vSetRenderCtxTransformationMatrix(pCamera, pLens->mViewToWorld);
        RenderState_SetViewport(RC_spGetCurrentRenderCtx());
        RenderState_SetCameraMatrices();
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_ONE);
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        DS_vEnableZBufferUpdate(0);
        RenderState_SetDrawFlags(DS_DRAW_BLENDED);
        DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
        RenderState_Flush();
        desc.pList = gpCurrentGlowList;
        desc.bZTest = 1;
        desc.pMtx = pMtx;
        SD_FillShaderObject(&gGlowShaderObject, &desc, 1);
        SD_DrawShaderObject(&gGlowShaderObject);
        DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
        RenderState_Flush();
        desc.pList = gpCurrentGlowList;
        desc.bZTest = 0;
        desc.pMtx = pMtx;
        SD_FillShaderObject(&gGlowShaderObject, &desc, 1);
        SD_DrawShaderObject(&gGlowShaderObject);
        RC_vSetRenderCtxTransformationMatrix(pCamera, NULL);
        RenderState_SetViewport(RC_spGetCurrentRenderCtx());
        DS_vEnableZBufferUpdate(1);
        DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
        RenderState_Flush();
    }
}
