// GoShaderObjectContainer_OBFData_Gc.c: copies a model's vertex arrays (obfdata.h) out of its file's
// chunks and frees them, and the static hooks of SD_TYPE_PRELIT_TEXTURED, model parts drawn from a
// display list.

#include "obfdata.h"
#include "shaderdata.h"
#include "core/startup.h"

static void SD_vContainer_OBFData_LoadArray(SD_SContainerData_OBFData* pData, OBFChunk* pChunk);

// Copies pChunk's array into memory of its own, flushed for the graphics chip, and keeps it in
// pData by its kind.
static void SD_vContainer_OBFData_LoadArray(SD_SContainerData_OBFData* pData, OBFChunk* pChunk) {
    u8 nKind;
    u32 uSize;
    void* pArray;

    uSize = pChunk->nElements * pChunk->nElementSize;
    pArray = Circular_MemAllocFunc((uSize + 31) & ~31, MEMTYPE_LOW, 32,
                                   "GoShaderObjectContainer_OBFData_Gc.c", 65);
    nKind = pChunk->nKind;
    Mem_cpy(pArray, pChunk->aData, uSize);
    DCFlushRange(pArray, uSize);
    switch (nKind) {
    case OBF_KIND_POSITIONS:
        pData->apPos[pChunk->nFrame] = pArray;
        pData->aPosCounts[pChunk->nFrame] = pChunk->nElements;
        break;
    case OBF_KIND_COLORS:
        pData->pColors = pArray;
        pData->nColors = pChunk->nElements;
        break;
    case OBF_KIND_TEXCOORDS:
        pData->pTexCoords = pArray;
        pData->nTexCoords = pChunk->nElements;
        break;
    case OBF_KIND_NORMALS:
        pData->pNormals = pArray;
        pData->nNormals = pChunk->nElements;
        break;
    }
}

void SD_vContainer_OBFData_Type_Init(void) {
}

void SD_vContainer_OBFData_Type_Close(void) {
}

void SD_vContainer_OBFData_Init(SD_SContainerData_OBFData* pData, void* pInitData) {
    SD_SContainerData_OBFData_Init* pInit = pInitData;
    s32 i;

    for (i = 0; i < pInit->nChunks; i++) {
        SD_vContainer_OBFData_LoadArray(pData, pInit->apChunks[i]);
    }
}

void SD_vContainer_OBFData_Close(SD_SContainerData_OBFData* pData) {
    s32 i;

    for (i = 0; i < OBFDATA_NUM_FRAMES; i++) {
        if (pData->apPos[i] != NULL) {
            Circular_MemFreeFunc(pData->apPos[i]);
        }
    }
    if (pData->pTexCoords != NULL) {
        Circular_MemFreeFunc(pData->pTexCoords);
    }
    if (pData->pColors != NULL) {
        Circular_MemFreeFunc(pData->pColors);
    }
    if (pData->pNormals != NULL) {
        Circular_MemFreeFunc(pData->pNormals);
    }
}

void SD_vShaderObject_PrelitTextured_Static_Init(SD_SShaderObject_Static* pObj,
                                                 SD_SCommonInitShaderObjectData_Static* pInit) {
    ShaderData_BuildDisplayList(&pObj->pSet->arrays, pObj->nType, &pObj->data.anim, pInit);
}

void SD_vShaderObject_PrelitTextured_Static_Close(SD_SShaderObject_Static* pObj) {
    ShaderData_CloseDisplayList(&pObj->data.anim);
}

// Draws the object's display list, first pointing GX at the positions of its first frame when the
// list sets no position array.
void SD_vShaderObject_PrelitTextured_Static_Render(SD_SShaderObject_Static* pObj) {
    if (pObj->data.anim.bNoPosArray != 0) {
        GXSetArray(GX_VA_POS, pObj->pSet->arrays.apPos[0], 12);
    }
    SD_CallDisplayList(pObj->data.anim.pList, pObj->data.anim.nListSize);
}
