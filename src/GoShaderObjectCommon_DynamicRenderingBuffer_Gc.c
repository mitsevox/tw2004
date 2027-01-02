// GoShaderObjectCommon_DynamicRenderingBuffer_Gc.c: the dynamic rendering buffer, the vertices of a
// mesh its owner rewrites as it is drawn (the club trail and the shadows, for example), and the hooks of
// four static shader types: bump mapping, Lambert textured, prelit non-textured and its morph.

#include "game_types.h"
#include "engine.h"
#include "golfer.h"
#include "gx.h"
#include "core/startup.h"
#include "shaderdata.h"

static f32 gSDPrelitNonTexturedMorphWeight;    // the weight the next objects' morphs are drawn at

static void DynRenderBuffer_GXTexCoord1x16(u16 nIndex);
static void DynRenderBuffer_GXColor1x16(u16 nIndex);
static void DynRenderBuffer_GXPosition1x16(u16 nIndex);

// Draws a display list of nSize bytes and brings the record of the fullest the graphics FIFO has been
// up to date.
void SD_CallDisplayList(void* pList, u32 nSize) {
    GXCallDisplayList(pList, nSize);
    GxUtil_UpdateFifoPeak();
}

// Makes a buffer for nMaxVerts vertices (each of the position, color and texture coordinate arrays
// twice), 1.6 indices per vertex and nMaxDraws draws. Nothing checks these limits when it is filled.
DynRenderBuffer* DynRenderBuffer_Create(int nMaxVerts, int nMaxDraws) {
    DynRenderBuffer* pBuf;

    pBuf = Circular_MemAllocFunc(sizeof(DynRenderBuffer), MEMTYPE_LOW, 32,
                                 "GoShaderObjectCommon_DynamicRenderingBuffer_Gc.h", 163);
    pBuf->pIndices = Circular_MemAllocFunc((int)(1.6f * (nMaxVerts * sizeof(u16))), MEMTYPE_LOW, 32,
                                           "GoShaderObjectCommon_DynamicRenderingBuffer_Gc.h", 173);
    pBuf->apPos[0] = Circular_MemAllocFunc(nMaxVerts * (3 * sizeof(f32)), MEMTYPE_LOW, 32,
                                           "GoShaderObjectCommon_DynamicRenderingBuffer_Gc.h", 181);
    pBuf->apPos[1] = Circular_MemAllocFunc(nMaxVerts * (3 * sizeof(f32)), MEMTYPE_LOW, 32,
                                           "GoShaderObjectCommon_DynamicRenderingBuffer_Gc.h", 188);
    pBuf->apColors[0] = Circular_MemAllocFunc(nMaxVerts * sizeof(u32), MEMTYPE_LOW, 32,
                                              "GoShaderObjectCommon_DynamicRenderingBuffer_Gc.h", 195);
    pBuf->apColors[1] = Circular_MemAllocFunc(nMaxVerts * sizeof(u32), MEMTYPE_LOW, 32,
                                              "GoShaderObjectCommon_DynamicRenderingBuffer_Gc.h", 202);
    pBuf->apTexCoord[0] = Circular_MemAllocFunc(nMaxVerts * (2 * sizeof(f32)), MEMTYPE_LOW, 32,
                                                "GoShaderObjectCommon_DynamicRenderingBuffer_Gc.h", 209);
    pBuf->apTexCoord[1] = Circular_MemAllocFunc(nMaxVerts * (2 * sizeof(f32)), MEMTYPE_LOW, 32,
                                                "GoShaderObjectCommon_DynamicRenderingBuffer_Gc.h", 216);
    pBuf->pDraws = Circular_MemAllocFunc(nMaxDraws * sizeof(DynRenderDraw) + sizeof(u32), MEMTYPE_LOW, 32,
                                         "GoShaderObjectCommon_DynamicRenderingBuffer_Gc.h", 223);
    pBuf->nUnreadMaxVerts = nMaxVerts;
    pBuf->nUnreadMaxDraws = nMaxDraws;
    pBuf->nBuffer = 0;
    pBuf->nIndices = 0;
    pBuf->nVerts = 0;
    return pBuf;
}

// Frees the buffer and each of its arrays.
void DynRenderBuffer_Destroy(DynRenderBuffer* pBuf) {
    Circular_MemFreeFunc(pBuf->pDraws);
    Circular_MemFreeFunc(pBuf->apTexCoord[1]);
    Circular_MemFreeFunc(pBuf->apTexCoord[0]);
    Circular_MemFreeFunc(pBuf->apColors[1]);
    Circular_MemFreeFunc(pBuf->apColors[0]);
    Circular_MemFreeFunc(pBuf->apPos[1]);
    Circular_MemFreeFunc(pBuf->apPos[0]);
    Circular_MemFreeFunc(pBuf->pIndices);
    Circular_MemFreeFunc(pBuf);
}

// Draws nCount of the buffer's indices from nStart as one primitive of kind nPrim (DYNRENDER_PRIM_*),
// from the vertex arrays last filled.
void DynRenderBuffer_Draw(DynRenderBuffer* pBuf, u32 nStart, u16 nCount, int nPrim) {
    u32 i;
    u8 nBuffer = pBuf->nBuffer;

    GXInvalidateVtxCache();
    GXSetArray(GX_VA_POS, pBuf->apPos[nBuffer], 12);
    GXSetArray(GX_VA_TEX0, pBuf->apTexCoord[nBuffer], 8);
    GXSetArray(GX_VA_CLR0, pBuf->apColors[nBuffer], 4);
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_INDEX16);
    GXSetVtxDesc(GX_VA_CLR0, GX_INDEX16);
    GXSetVtxDesc(GX_VA_TEX0, GX_INDEX16);
    GxUtil_Begin(gDynRenderGXPrimitives[nPrim], GX_VTXFMT2, nCount);
    for (i = nStart; i < nStart + nCount; i++) {
        DynRenderBuffer_GXPosition1x16(pBuf->pIndices[i]);
        DynRenderBuffer_GXColor1x16(pBuf->pIndices[i]);
        DynRenderBuffer_GXTexCoord1x16(pBuf->pIndices[i]);
    }
    GxUtil_End();
}

// Appends nVerts vertices. An array that is NULL leaves those values as they were. bRestart first
// switches to the other set of arrays and starts it over.
void DynRenderBuffer_AddVertices(DynRenderBuffer* pBuf, const void* pPos, const void* pColor,
                                 const void* pTexCoord, int nVerts, u8 bRestart) {
    u8* pDst;
    int nSize;
    u8 nBuffer;

    if (bRestart) {
        pBuf->nBuffer = (pBuf->nBuffer + 1) % 2;
        pBuf->nVerts = 0;
    }
    nBuffer = pBuf->nBuffer;
    if (pPos != NULL) {
        pDst = (u8*)pBuf->apPos[nBuffer];
        nSize = nVerts * 12;
        pDst += pBuf->nVerts * 12;
        Mem_cpy(pDst, pPos, nSize);
        DCFlushRange(pDst, nSize);
    }
    if (pColor != NULL) {
        pDst = (u8*)pBuf->apColors[nBuffer];
        nSize = nVerts * 4;
        pDst += pBuf->nVerts * 4;
        Mem_cpy(pDst, pColor, nSize);
        DCFlushRange(pDst, nSize);
    }
    if (pTexCoord != NULL) {
        pDst = (u8*)pBuf->apTexCoord[nBuffer];
        nSize = nVerts * 8;
        pDst += pBuf->nVerts * 8;
        Mem_cpy(pDst, pTexCoord, nSize);
        DCFlushRange(pDst, nSize);
    }
    pBuf->nVerts += nVerts;
}

// Appends nCount indices. Each is moved up by how many indices, not vertices, are already there, so
// they fit the appended vertices only when a mesh has one index per vertex (the ball markers, the one
// mesh that appends, do). bRestart starts the list over and copies them as they are.
void DynRenderBuffer_AddIndices(DynRenderBuffer* pBuf, u16* pIndices, u32 nCount, u8 bRestart) {
    u16* pDst = pBuf->pIndices;
    u32 i;

    if (!bRestart) {
        pDst += pBuf->nIndices;
    } else {
        pBuf->nIndices = 0;
    }
    if (!bRestart) {
        for (i = 0; i < nCount; i++) {
            pDst[i] = pBuf->nIndices + pIndices[i];
        }
    } else {
        Mem_cpy(pDst, pIndices, nCount * sizeof(u16));
    }
    pBuf->nIndices += nCount;
}

// Appends nCount draws (or, with no list, one draw of nCount indices of kind nPrim); bRestart starts
// the list over. Appended draws start after the indices already there, so this runs before
// DynRenderBuffer_AddIndices. The buffer's list (DynRenderDrawList) is written a word at a time: the
// count, then nStart, nCount and nPrim for each draw.
void DynRenderBuffer_AddDraws(DynRenderBuffer* pBuf, const DynRenderDrawIn* pDraws, u16 nCount, int nPrim,
                              u8 bRestart) {
    u32* pWord = (u32*)pBuf->pDraws;
    u32 nOldDraws;
    u32 i;
    u32 j;

    if (bRestart) {
        if (pDraws == NULL) {
            pWord[0] = 1;
            pWord[1] = 0;
            pWord[2] = nCount;
            pWord[3] = nPrim;
            return;
        }
        *pWord++ = nCount;
        for (i = 0; i < nCount; i++) {
            pWord[0] = pDraws[i].nStart;
            pWord[1] = pDraws[i].nCount;
            pWord[2] = pDraws[i].nPrim;
            pWord += 3;
        }
    } else {
        if (pDraws == NULL) {
            nOldDraws = *pWord;
            *pWord++ = nOldDraws + 1;
            for (j = 0; j < nOldDraws; j++) {
                pWord += 3;
            }
            pWord[0] = pBuf->nIndices;
            pWord[1] = nCount;
            pWord[2] = nPrim;
            return;
        }
        nOldDraws = *pWord;
        *pWord++ = nOldDraws + nCount;
        for (j = 0; j < nOldDraws; j++) {
            pWord += 3;
        }
        for (i = 0; i < nCount; i++) {
            pWord[0] = pBuf->nIndices + pDraws[i].nStart;
            pWord[1] = pDraws[i].nCount;
            pWord[2] = pDraws[i].nPrim;
            pWord += 3;
        }
    }
}

// The SDK's GXTexCoord1x16, GXColor1x16 and GXPosition1x16, compiled out of line: each writes a
// vertex's index in that array.
static void DynRenderBuffer_GXTexCoord1x16(u16 nIndex) {
    GXWGFifo.u16 = nIndex;
}

static void DynRenderBuffer_GXColor1x16(u16 nIndex) {
    GXWGFifo.u16 = nIndex;
}

static void DynRenderBuffer_GXPosition1x16(u16 nIndex) {
    GXWGFifo.u16 = nIndex;
}

// Does nothing: bump mapping takes no parameters.
void SD_vShaderObject_BumpMapping_Type_SetParameters(void* pParams) {
}

void SD_vShaderObject_BumpMapping_Static_Init(SD_SShaderObject_Static* pObj,
                                              SD_SCommonInitShaderObjectData_Static* pInit) {
    ShaderData_BuildDisplayList(&pObj->pSet->arrays, pObj->nType, &pObj->data.anim, pInit);
}

void SD_vShaderObject_BumpMapping_Static_Close(SD_SShaderObject_Static* pObj) {
    ShaderData_CloseDisplayList(&pObj->data.anim);
}

// Draws the object's display list, first pointing GX at its first frame's positions when the list
// sets no position array. The other types' static render hooks below do the same.
void SD_vShaderObject_BumpMapping_Static_Render(SD_SShaderObject_Static* pObj) {
    if (pObj->data.anim.bNoPosArray != 0) {
        GXSetArray(GX_VA_POS, pObj->pSet->arrays.apPos[0], 12);
    }
    SD_CallDisplayList(pObj->data.anim.pList, pObj->data.anim.nListSize);
}

void SD_vShaderObject_LambertTextured_Static_Init(SD_SShaderObject_Static* pObj,
                                                  SD_SCommonInitShaderObjectData_Static* pInit) {
    ShaderData_BuildDisplayList(&pObj->pSet->arrays, pObj->nType, &pObj->data.anim, pInit);
}

void SD_vShaderObject_LambertTextured_Static_Close(SD_SShaderObject_Static* pObj) {
    ShaderData_CloseDisplayList(&pObj->data.anim);
}

void SD_vShaderObject_LambertTextured_Static_Render(SD_SShaderObject_Static* pObj) {
    if (pObj->data.anim.bNoPosArray != 0) {
        GXSetArray(GX_VA_POS, pObj->pSet->arrays.apPos[0], 12);
    }
    SD_CallDisplayList(pObj->data.anim.pList, pObj->data.anim.nListSize);
}

void SD_vShaderObject_PrelitNonTextured_Static_Init(SD_SShaderObject_Static* pObj,
                                                    SD_SCommonInitShaderObjectData_Static* pInit) {
    ShaderData_BuildDisplayList(&pObj->pSet->arrays, pObj->nType, &pObj->data.anim, pInit);
}

void SD_vShaderObject_PrelitNonTextured_Static_Close(SD_SShaderObject_Static* pObj) {
    ShaderData_CloseDisplayList(&pObj->data.anim);
}

void SD_vShaderObject_PrelitNonTextured_Static_Render(SD_SShaderObject_Static* pObj) {
    if (pObj->data.anim.bNoPosArray != 0) {
        GXSetArray(GX_VA_POS, pObj->pSet->arrays.apPos[0], 12);
    }
    SD_CallDisplayList(pObj->data.anim.pList, pObj->data.anim.nListSize);
}

void SD_vShaderObject_PrelitNonTexturedMorph_Type_SetParameters(f32* pfWeight) {
    gSDPrelitNonTexturedMorphWeight = *pfWeight;
}

void SD_vShaderObject_PrelitNonTexturedMorph_Static_Init(SD_SShaderObject_Static* pObj,
                                                         SD_SCommonInitShaderObjectData_Static* pInit) {
    ShaderData_BuildDisplayList(&pObj->pSet->arrays, pObj->nType, &pObj->data.anim, pInit);
}

void SD_vShaderObject_PrelitNonTexturedMorph_Static_Close(SD_SShaderObject_Static* pObj) {
    MorphAnim_Free(&pObj->data.anim);
    ShaderData_CloseDisplayList(&pObj->data.anim);
}

// As the other render hooks, but while any morph animation exists the object's vertices are first
// morphed to gSDPrelitNonTexturedMorphWeight: in one frame of every three, each animation on its own
// frame of the cycle, and at most once a frame.
void SD_vShaderObject_PrelitNonTexturedMorph_Static_Render(SD_SShaderObject_Static* pObj) {
    MorphAnim* pAnim = &pObj->data.anim;

    if (pObj->data.anim.bNoPosArray != 0) {
        GXSetArray(GX_VA_POS, pObj->pSet->arrays.apPos[0], 12);
    }
    if (MorphAnim_GetCount() != 0 && (u32)gSession.nFrameCount % 3 == pAnim->nIndex % 3 &&
        (u32)gSession.nFrameCount > MorphAnim_GetLastUpdateFrame(pAnim->nIndex)) {
        MorphAnim_Update(pAnim, gSDPrelitNonTexturedMorphWeight);
    }
    SD_CallDisplayList(pAnim->pList, pAnim->nListSize);
}
