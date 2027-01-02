// GoShaderObject_PrelitRGBAUVAnimation_Gc.c: the static hooks of SD_TYPE_PRELIT_RGBA_UV_ANIMATION,
// model parts drawn from a display list whose texture coordinates go through a texture
// animation's matrix, so the texture scrolls.

#include "shaderdata.h"
#include "terrain.h"

// Move every texture animation to the frame count Ter_SetDrawState hands in; the four waves beside
// it are not read.
void SD_vShaderObject_PrelitRGBAUVAnimation_Type_SetParameters(TerWaveData* pWave) {
    TexAnim_Update(pWave->nFrame);
}

// Build the object's display list from pInit's commands.
void SD_vShaderObject_PrelitRGBAUVAnimation_Static_Init(SD_SShaderObject_Static* pObj,
                                                        SD_SCommonInitShaderObjectData_Static* pInit) {
    ShaderData_BuildDisplayList(&pObj->pSet->arrays, pObj->nType, &pObj->data.anim, pInit);
}

// Close the object, forget every texture animation (every object's, not only this one's) and set
// the texture animation clock back to 0.
void SD_vShaderObject_PrelitRGBAUVAnimation_Static_Close(SD_SShaderObject_Static* pObj) {
    ShaderData_CloseDisplayList(&pObj->data.anim);
    TexAnim_RemoveAll();
}

// Draw the object's display list, first pointing GX at its first frame's positions when the list
// sets no position array.
void SD_vShaderObject_PrelitRGBAUVAnimation_Static_Render(SD_SShaderObject_Static* pObj) {
    if (pObj->data.anim.bNoPosArray != 0) {
        GXSetArray(GX_VA_POS, pObj->pSet->arrays.apPos[0], 12);
    }
    SD_CallDisplayList(pObj->data.anim.pList, pObj->data.anim.nListSize);
}
