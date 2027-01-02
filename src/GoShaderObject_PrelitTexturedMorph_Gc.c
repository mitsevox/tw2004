// GoShaderObject_PrelitTexturedMorph_Gc.c: the static hooks of SD_TYPE_PRELIT_TEXTURED_MORPH,
// textured model parts drawn from a display list whose vertices morph (morphanim.h) by a
// weight Ter_DrawObjectList hands in.

#include "shaderdata.h"
#include "golfer.h"

static f32 gSDPrelitTexturedMorphWeight;     // the weight the next objects' morphs are drawn at

// Keep the morph weight; Ter_DrawObjectList hands one in before it draws each animated course
// object of this type.
void SD_vShaderObject_PrelitTexturedMorph_Type_SetParameters(f32* pfWeight) {
    gSDPrelitTexturedMorphWeight = *pfWeight;
}

// Build the object's display list and its morph animation from pInit's commands.
void SD_vShaderObject_PrelitTexturedMorph_Static_Init(SD_SShaderObject_Static* pObj,
                                                      SD_SCommonInitShaderObjectData_Static* pInit) {
    ShaderData_BuildDisplayList(&pObj->pSet->arrays, pObj->nType, &pObj->data.anim, pInit);
}

// Free the object's morph animation and close the object.
void SD_vShaderObject_PrelitTexturedMorph_Static_Close(SD_SShaderObject_Static* pObj) {
    MorphAnim_Free(&pObj->data.anim);
    ShaderData_CloseDisplayList(&pObj->data.anim);
}

// Draw the object's display list, first pointing GX at its first frame's positions when the list
// sets no position array. While any morph animation exists, the object's vertices are first morphed
// to gSDPrelitTexturedMorphWeight: in one frame of every two (three in split screen), each
// animation on its own frame of the cycle, and at most once a frame.
void SD_vShaderObject_PrelitTexturedMorph_Static_Render(SD_SShaderObject_Static* pObj) {
    MorphAnim* pAnim = &pObj->data.anim;
    int nEvery = (gSession.nSplitScreen != 0) + 2;

    if (pAnim->bNoPosArray != 0) {
        GXSetArray(GX_VA_POS, pObj->pSet->arrays.apPos[0], 12);
    }
    if (MorphAnim_GetCount() != 0 && (u32)gSession.nFrameCount % nEvery == pAnim->nIndex % nEvery &&
        (u32)gSession.nFrameCount > MorphAnim_GetLastUpdateFrame(pAnim->nIndex)) {
        MorphAnim_Update(pAnim, gSDPrelitTexturedMorphWeight);
    }
    SD_CallDisplayList(pObj->data.anim.pList, pObj->data.anim.nListSize);
}
