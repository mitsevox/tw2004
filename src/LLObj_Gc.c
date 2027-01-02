// LLObj_Gc.c: the models' mesh trees and their visibility. Builds a model from its stream data and
// frees it, tests a mesh's bounding sphere against the view, and runs the functions of a mesh part's
// or array set's type.

#include "unsorted/cull.h"
#include "dynobj.h"
#include "gx.h"

// This file's state: two values LLObj_InitModule sets and nothing reads.
typedef struct LLObjState {
    u8   unk0[0x10];
    s32  nUnread1;              // 0x10
    s32  nUnread2;              // 0x14
} LLObjState;

LLObjState gLLObjState;
LLObjState* gpLLObjState = &gLLObjState;

// A mesh chunk's data, a UObjMeshInfo and 4 more bytes, and what comes before the drawing commands in
// the chunk of them that may follow it.
#define MESH_CHUNK_SIZE       0x94
#define MESH_CMDS_HEADER_SIZE 0x78

static void LLObj_DestroyMesh(UObjMesh* pMesh);
static void LLObj_CreateMeshParts(UObjModelRoot* pRoot, UObjMesh* pMesh, u8* pCmds, int nCmdHalfwords,
                                  int nUnused);
static void LLObj_CopyArraySet(UObjModelRoot* pRoot, int nSet);
static void LLObj_FreeArraySet(UObjModelRoot* pRoot, int nSet);
static int  LLObj_CreateMesh(UObjModelRoot* pRoot, UObjMesh* pMesh, int nUnused, u8** ppData, u8** ppFree);
static int  LLObj_ClipObjectGetDepth(UObjMesh* pMesh, RC_SRenderCtx* pRenderCtx, f32* pDepth, int nClipView,
                                     f32 fScale);
static void RC_TransformModelToView(RC_SRenderCtx* pRenderCtx, const Vec3* pModel, Vec3* pView);
static Sphere* LLObj_GetBoundingSphere(UObjMesh* pMesh);
static void ObjArraySet_Init(UObjArraySet* pSet, int nType, void* pInitData);
static void ObjArraySet_Shutdown(UObjArraySet* pSet);
static f32  RC_GetRenderCtxWideViewCosY(RC_SRenderCtx* pRenderCtx);
static f32  RC_GetRenderCtxWideViewSinY(RC_SRenderCtx* pRenderCtx);
static f32  RC_GetRenderCtxWideViewCosX(RC_SRenderCtx* pRenderCtx);
static f32  RC_GetRenderCtxWideViewSinX(RC_SRenderCtx* pRenderCtx);
static f32  RC_fGetRenderCtxHalfFieldOfViewCosY(RC_SRenderCtx* spRenderCtx_p);
static f32  RC_fGetRenderCtxHalfFieldOfViewSinY(RC_SRenderCtx* spRenderCtx_p);
static f32  RC_fGetRenderCtxHalfFieldOfViewCosX(RC_SRenderCtx* spRenderCtx_p);
static f32  RC_fGetRenderCtxHalfFieldOfViewSinX(RC_SRenderCtx* spRenderCtx_p);

// Builds a model from its stream data. The model, its meshes and their tables of children are one
// block; the parts and vertex arrays are allocated apart.
UObjModelRoot* LLObj_CreateModel(u8* pData, int nUnused) {
    u8* pFree;
    u8* pStart;
    SD_SContainerData_OBFData_Init init;
    UObjChunk* pChunk;
    UObjModelHead* pHead;
    UObjModelRoot* pRoot;

    pStart = pData;
    pData = pStart + sizeof(UObjChunk);
    init.nChunks = 0;
    for (;;) {
        pChunk = (UObjChunk*)pData;
        pData += sizeof(UObjChunk);
        if (pChunk->uTag == 'ARRA') {
            init.apChunks[init.nChunks++] = (OBFChunk*)pData;
            pData += pChunk->nSize;
        } else if (pChunk->uTag == 'HEAD') {
            break;
        }
    }
    pHead = (UObjModelHead*)pData;
    pData += sizeof(UObjModelHead);
    // each mesh but the root is in one table of children
    pRoot = Circular_MemAllocFunc(sizeof(UObjModelRoot) + pHead->nMeshes * sizeof(UObjMesh) +
                                      (pHead->nMeshes - 1) * sizeof(UObjMesh*),
                                  MEMTYPE_LOW, 16, "LLObj_Gc.c", 198);
    pFree = (u8*)pRoot;
    pRoot->pUnsetBlock = NULL;
    pRoot->pUnreadData = pStart;
    pRoot->pHead = pHead;
    Mem_set(pRoot, 0, sizeof(pRoot->aSets));
    pRoot->aSets[0].nType = UOBJARRAYSET_NOT_MADE;
    pRoot->aSets[1].nType = UOBJARRAYSET_NOT_MADE;
    pRoot->aSets[2].nType = UOBJARRAYSET_NOT_MADE;
    pRoot->aSets[3].nType = UOBJARRAYSET_NOT_MADE;
    ObjArraySet_Init(&pRoot->aSets[0], SD_CONTAINER_OBFDATA, &init);
    pFree += sizeof(UObjModelRoot);
    pRoot->pMesh = (UObjMesh*)pFree;
    pFree += pRoot->pHead->nMeshes * sizeof(UObjMesh);
    LLObj_CreateMesh(pRoot, pRoot->pMesh, nUnused, &pData, &pFree);
    return pRoot;
}

// Frees the parts of a mesh and of the meshes under it. The meshes themselves are in the model's block.
static void LLObj_DestroyMesh(UObjMesh* pMesh) {
    UObjMesh* pChild;
    int i;

    for (i = 0; i < UOBJ_NUM_ARRAY_SETS; i++) {
        if (pMesh->abPartUsed[i]) {
            ObjPart_Shutdown(&pMesh->pParts[i]);
        }
    }
    if (pMesh->pParts != NULL) {
        Circular_MemFreeFunc(pMesh->pParts);
    }
    pChild = pMesh->pFirstChild;
    for (i = 0; i < pMesh->pInfo->nChildren; i++) {
        LLObj_DestroyMesh(pChild);
        pChild = pChild->pNext;
    }
}

void LLObj_DestroyModel(UObjModelRoot* pRoot) {
    int i;

    ObjArraySet_Shutdown(&pRoot->aSets[0]);
    for (i = 1; i < UOBJ_NUM_ARRAY_SETS; i++) {
        if (pRoot->aSets[i].nType != UOBJARRAYSET_NOT_MADE) {
            LLObj_FreeArraySet(pRoot, i);
        }
    }
    LLObj_DestroyMesh(pRoot->pMesh);
    if (pRoot->pUnsetBlock != NULL) {
        Circular_MemFreeFunc(pRoot->pUnsetBlock);
    }
    Circular_MemFreeFunc(pRoot);
}

// Makes a mesh's parts. The first has its display list built from the drawing commands; the others are
// copies of it that draw from array sets of their own.
static void LLObj_CreateMeshParts(UObjModelRoot* pRoot, UObjMesh* pMesh, u8* pCmds, int nCmdHalfwords,
                                  int nUnused) {
    SD_SCommonInitShaderObjectData_Static desc;
    int i;

    if (nCmdHalfwords == 0) {
        return;
    }
    pMesh->pParts = Circular_MemAllocFunc(pMesh->pInfo->nParts * sizeof(SD_SShaderObject_Static),
                                          MEMTYPE_LOW, 32, "LLObj_Gc.c", 398);
    Mem_set(pMesh->pParts, 0, pMesh->pInfo->nParts * sizeof(SD_SShaderObject_Static));
    Mem_set(pMesh->abPartUsed, 0, sizeof(pMesh->abPartUsed));
    desc.nParts = pMesh->pInfo->nParts;
    desc.nCmdHalfwords = nCmdHalfwords;
    desc.uFlags = 0;
    desc.pCmds = (u16*)pCmds;
    desc.nFrame = pMesh->pInfo->nFrame;
    if (pMesh->pInfo->uDrawFlags & UOBJMESH_DRAW_CONSTANT_ALPHA) {
        desc.uFlags |= UOBJMESH_DRAW_CONSTANT_ALPHA;
    }
    ObjPart_Init(pMesh->pParts, &pRoot->aSets[0], pMesh->pInfo->nPartType, &desc);
    if (pMesh->pParts->data.anim.pList != NULL) {
        pMesh->abPartUsed[0] = 1;
        pMesh->pList = pMesh->pParts->data.anim.pList;
        pMesh->nListSize = pMesh->pParts->data.anim.nListSize;
    }
    if (pMesh->abPartUsed[0]) {
        for (i = 1; i < desc.nParts; i++) {
            if (pRoot->aSets[i].nType == UOBJARRAYSET_NOT_MADE) {
                LLObj_CopyArraySet(pRoot, i);
            }
            pMesh->pParts[i] = pMesh->pParts[0];
            pMesh->pParts[i].pSet = &pRoot->aSets[i];
            pMesh->abPartUsed[i] = 1;
        }
    }
}

// Makes array set nSet a copy of set 0, with its own copy of the positions.
static void LLObj_CopyArraySet(UObjModelRoot* pRoot, int nSet) {
    u32 nSize;
    int i;

    pRoot->aSets[nSet] = pRoot->aSets[0];
    for (i = 0; i < OBFDATA_NUM_FRAMES; i++) {
        if (pRoot->aSets[0].arrays.aPosCounts[i] != 0) {
            nSize = (pRoot->aSets[0].arrays.aPosCounts[i] * (3 * sizeof(f32)) + 31) & ~31;
            pRoot->aSets[nSet].arrays.apPos[i] = Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 32,
                                                                       "LLObj_Gc.c", 473);
            Mem_cpy(pRoot->aSets[nSet].arrays.apPos[i], pRoot->aSets[0].arrays.apPos[i], nSize);
        }
    }
}

// Frees the positions of a set LLObj_CopyArraySet made.
static void LLObj_FreeArraySet(UObjModelRoot* pRoot, int nSet) {
    int i;

    for (i = 0; i < OBFDATA_NUM_FRAMES; i++) {
        if (pRoot->aSets[0].arrays.aPosCounts[i] != 0) {
            Circular_MemFreeFunc(pRoot->aSets[nSet].arrays.apPos[i]);
        }
    }
}

// Builds a mesh and the meshes under it, which follow it in memory, from the data at *ppData; their
// tables of children are taken from *ppFree. Both are moved past what was used. Returns how many meshes
// it built.
static int LLObj_CreateMesh(UObjModelRoot* pRoot, UObjMesh* pMesh, int nUnused, u8** ppData, u8** ppFree) {
    int nMeshes = 1;
    UObjMesh* pChild;
    int nBuilt;
    int i;
    u8* pChunk;

    *ppData += sizeof(UObjChunk);
    pChunk = *ppData;
    *ppData = pChunk + MESH_CHUNK_SIZE;
    pMesh->pInfo = (UObjMeshInfo*)pChunk;
    pMesh->pList = NULL;
    pMesh->nListSize = 0;
    pMesh->pParts = NULL;
    pMesh->nDrawPart = 0;
    Mem_set(pMesh->abPartUsed, 0, sizeof(pMesh->abPartUsed));
    if (pMesh->pInfo->nCommandWords != 0) {
        pChunk = *ppData;
        *ppData += sizeof(UObjChunk);
        *ppData += MESH_CMDS_HEADER_SIZE;
        LLObj_CreateMeshParts(pRoot, pMesh, *ppData, pMesh->pInfo->nCommandWords * 2, nUnused);
        *ppData = &(*ppData)[((UObjChunk*)pChunk)->nSize - MESH_CMDS_HEADER_SIZE];
    }
    pMesh->ppChildren = NULL;
    if (pMesh->pInfo->nChildren != 0) {
        pMesh->ppChildren = (UObjMesh**)*ppFree;
        *ppFree += pMesh->pInfo->nChildren * sizeof(UObjMesh*);
        pChild = pMesh + 1;
        for (i = 0; i < pMesh->pInfo->nChildren; i++) {
            pMesh->ppChildren[pMesh->pInfo->nChildren - i - 1] = pChild;
            if (i != 0) {
                pChild->pNext = pMesh->pFirstChild;
            } else {
                pChild->pNext = NULL;
            }
            pMesh->pFirstChild = pChild;
            pChild->pParent = pMesh;
            nBuilt = LLObj_CreateMesh(pRoot, pChild, nUnused, ppData, ppFree);
            nMeshes += nBuilt;
            pChild += nBuilt;
        }
    }
    return nMeshes;
}

// How to draw a mesh whose bounding sphere, scaled by fScale, is where it is in the view. One that is
// only a little out of view at the sides is not worth clipping. fDist and fHalfFovTan are not used.
int LLObj_GetMeshClipMethod(UObjMesh* pMesh, RC_SRenderCtx* pRenderCtx, f32 fDist, f32 fHalfFovTan,
                            f32 fScale) {
    int nClip;
    int nMethod;

    nClip = LLObj_ClipObjectGetDepth(pMesh, pRenderCtx, NULL, CLIP_TO_VIEW, fScale);
    if (nClip == CLIP_OUT_OF_VIEW) {
        return DC_CLIP_OUT_OF_VIEW;
    }
    if (nClip == CLIP_IN_VIEW) {
        return DC_CLIP_IN_VIEW;
    }
    nClip = LLObj_ClipObjectGetDepth(pMesh, pRenderCtx, NULL, CLIP_TO_WIDE_VIEW, fScale);
    nMethod = DC_CLIP_PARTLY_IN_VIEW;
    if (nClip == CLIP_IN_VIEW) {
        nMethod = DC_CLIP_IN_VIEW;
    }
    return nMethod;
}

// LLObj_ClipObject, which also gives how far in front of the camera the sphere's center is (pDepth may
// be NULL).
static int LLObj_ClipObjectGetDepth(UObjMesh* pMesh, RC_SRenderCtx* pRenderCtx, f32* pDepth, int nClipView,
                                    f32 fScale) {
    Sphere sphere;
    Vec4 vPos;
    Sphere* pBounds = LLObj_GetBoundingSphere(pMesh);

    vec4flt_Copy3(&pBounds->x, &vPos.x);
    vPos.w = 1.0f;
    LLMath_mat44fltMultiply(pRenderCtx->mModelToView, &vPos, &vPos);
    vec4flt_Copy3(&vPos.x, &sphere.x);
    if (pDepth != NULL) {
        *pDepth = sphere.z;
    }
    sphere.radius = pBounds->radius * fScale;
    return LLObj_ClipSphere(&sphere, pRenderCtx, nClipView);
}

static void RC_TransformModelToView(RC_SRenderCtx* pRenderCtx, const Vec3* pModel, Vec3* pView) {
    Vec4 vPos;

    vec4flt_Copy3(&pModel->x, &vPos.x);
    vPos.w = 1.0f;
    LLMath_mat44fltMultiply(pRenderCtx->mModelToView, &vPos, &vPos);
    vec4flt_Copy3(&vPos.x, &pView->x);
}

// Where a mesh's bounding sphere, scaled by fScale, is in the view: LLObj_ClipSphere's answer.
int LLObj_ClipObject(UObjMesh* pMesh, RC_SRenderCtx* pRenderCtx, int nClipView, f32 fScale) {
    Sphere sphere;

    RC_TransformModelToView(pRenderCtx, (Vec3*)LLObj_GetBoundingSphere(pMesh), (Vec3*)&sphere);
    sphere.radius = fScale * LLObj_GetBoundingSphere(pMesh)->radius;
    return LLObj_ClipSphere(&sphere, pRenderCtx, nClipView);
}

// Where a sphere, already in camera space, is in the view (CLIP_*). One that reaches past the far clip
// distance counts as out of view. A flat camera tells only whether it is in view at all, as
// CLIP_CROSSES_SIDE, and ignores nClipView.
int LLObj_ClipSphere(Sphere* pSphere, RC_SRenderCtx* pRenderCtx, int nClipView) {
    f32 fSinX, fCosX, fSinY, fCosY;
    f32 fAcross, fAlong, fDist;
    int nClip;

    if (CA_GetCameraProjectionMode(RC_spGetRenderCtxCamera(pRenderCtx)) == CA_PROJECTION_PERSPECTIVE) {
        if (pSphere->z + pSphere->radius > RC_fGetRenderCtxFarZClip(pRenderCtx)) {
            return CLIP_OUT_OF_VIEW;
        }
        if (pSphere->z + pSphere->radius < RC_fGetRenderCtxNearZClip(pRenderCtx)) {
            return CLIP_OUT_OF_VIEW;
        }

        nClip = CLIP_IN_VIEW;
        switch (nClipView) {
        case CLIP_TO_VIEW:
            fSinX = RC_fGetRenderCtxHalfFieldOfViewSinX(pRenderCtx);
            fCosX = RC_fGetRenderCtxHalfFieldOfViewCosX(pRenderCtx);
            fSinY = RC_fGetRenderCtxHalfFieldOfViewSinY(pRenderCtx);
            fCosY = RC_fGetRenderCtxHalfFieldOfViewCosY(pRenderCtx);
            break;
        case CLIP_TO_WIDE_VIEW:
            fSinX = RC_GetRenderCtxWideViewSinX(pRenderCtx);
            fCosX = RC_GetRenderCtxWideViewCosX(pRenderCtx);
            fSinY = RC_GetRenderCtxWideViewSinY(pRenderCtx);
            fCosY = RC_GetRenderCtxWideViewCosY(pRenderCtx);
            break;
        }

        // How far the center is outside each of the view's four sides.
        fAcross = pSphere->x * fCosX;
        fAlong = pSphere->z * -fSinX;
        fDist = fAcross + fAlong;
        if (fDist >= pSphere->radius) {
            nClip = CLIP_OUT_OF_VIEW;
        } else {
            if (-fDist <= pSphere->radius) {
                nClip = CLIP_CROSSES_SIDE;
            }
            fDist = -fAcross + fAlong;
            if (fDist >= pSphere->radius) {
                nClip = CLIP_OUT_OF_VIEW;
            } else {
                if (-fDist <= pSphere->radius) {
                    nClip = CLIP_CROSSES_SIDE;
                }
                fAcross = pSphere->y * fCosY;
                fAlong = pSphere->z * -fSinY;
                fDist = fAcross + fAlong;
                if (fDist >= pSphere->radius) {
                    nClip = CLIP_OUT_OF_VIEW;
                } else {
                    if (-fDist <= pSphere->radius) {
                        nClip = CLIP_CROSSES_SIDE;
                    }
                    fDist = -fAcross + fAlong;
                    if (fDist >= pSphere->radius) {
                        nClip = CLIP_OUT_OF_VIEW;
                    } else if (-fDist <= pSphere->radius) {
                        nClip = CLIP_CROSSES_SIDE;
                    }
                }
            }
        }
        if (nClip != CLIP_OUT_OF_VIEW) {
            if (pSphere->z - pSphere->radius <= RC_fGetRenderCtxNearZClip(pRenderCtx)) {
                nClip = CLIP_CROSSES_NEAR;
            }
        }
        return nClip;
    } else {
        f32 fTop = RC_spGetRenderCtxCamera(pRenderCtx)->fFlatHeight / 2.0f;
        f32 fBottom = -RC_spGetRenderCtxCamera(pRenderCtx)->fFlatHeight / 2.0f;
        f32 fRight = RC_spGetRenderCtxCamera(pRenderCtx)->fFlatWidth / 2.0f;
        f32 fLeft = -RC_spGetRenderCtxCamera(pRenderCtx)->fFlatWidth / 2.0f;

        if (pSphere->z + pSphere->radius > RC_fGetRenderCtxFarZClip(pRenderCtx)) {
            return CLIP_OUT_OF_VIEW;
        }
        if (pSphere->z + pSphere->radius < RC_fGetRenderCtxNearZClip(pRenderCtx)) {
            return CLIP_OUT_OF_VIEW;
        }
        if (pSphere->x - pSphere->radius > fRight || pSphere->x + pSphere->radius < fLeft
            || pSphere->y - pSphere->radius > fTop || pSphere->y + pSphere->radius < fBottom) {
            return CLIP_OUT_OF_VIEW;
        }
        return CLIP_CROSSES_SIDE;
    }
}

void LLObj_StartFrame_Empty(void) {
}

// Sets GX's vertex formats 0, for the meshes, and 4, which differs in having f32 texture coordinates and
// no normal or second texture coordinate.
void LLObj_InitModule(void) {
    gpLLObjState->nUnread2 = 0;
    gpLLObjState->nUnread1 = 0;
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_S16, 9);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX1, GX_TEX_ST, GX_S16, 9);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_NRM, GX_NRM_XYZ, GX_F32, 0);
    GXSetVtxAttrFmt(GX_VTXFMT4, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetVtxAttrFmt(GX_VTXFMT4, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GXSetVtxAttrFmt(GX_VTXFMT4, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
}

void LLObj_CloseModule_Empty(void) {
}

static void ObjArraySet_Init(UObjArraySet* pSet, int nType, void* pInitData) {
    pSet->nType = nType;
    pSet->pFuncs = &gSDContainerInterfaces[nType].set;
    pSet->pFuncs->pfnInit(pSet, pInitData);
}

static void ObjArraySet_Shutdown(UObjArraySet* pSet) {
    if (pSet->pFuncs->pfnShutdown != NULL) {
        pSet->pFuncs->pfnShutdown(pSet);
    }
}

void ObjPart_Shutdown(SD_SShaderObject_Static* pPart) {
    if (pPart->pFuncs->pfnShutdown != NULL) {
        pPart->pFuncs->pfnShutdown(pPart);
    }
}

void ObjPart_Init(SD_SShaderObject_Static* pPart, UObjArraySet* pSet, int nType, void* pDesc) {
    pPart->nType = nType;
    pPart->pSet = pSet;
    pPart->pFuncs = &gSDShaderObjectInterfaces[nType].part;
    pPart->pFuncs->pfnInit(pPart, pDesc);
}

void ObjPart_Draw(SD_SShaderObject_Static* pPart) {
    pPart->pFuncs->pfnDraw(pPart);
}

static Sphere* LLObj_GetBoundingSphere(UObjMesh* pMesh) {
    return (Sphere*)pMesh->pInfo->vCenter;
}

void vec4flt_Copy3(const f32* src, f32* dest) {
    dest[0] = src[0];
    dest[1] = src[1];
    dest[2] = src[2];
}

static f32 RC_GetRenderCtxWideViewCosY(RC_SRenderCtx* pRenderCtx) {
    return pRenderCtx->fCosWideViewY;
}

static f32 RC_GetRenderCtxWideViewSinY(RC_SRenderCtx* pRenderCtx) {
    return pRenderCtx->fSinWideViewY;
}

static f32 RC_GetRenderCtxWideViewCosX(RC_SRenderCtx* pRenderCtx) {
    return pRenderCtx->fCosWideViewX;
}

static f32 RC_GetRenderCtxWideViewSinX(RC_SRenderCtx* pRenderCtx) {
    return pRenderCtx->fSinWideViewX;
}

static f32 RC_fGetRenderCtxHalfFieldOfViewCosY(RC_SRenderCtx* spRenderCtx_p) {
    return spRenderCtx_p->fCosHalfViewY;
}

static f32 RC_fGetRenderCtxHalfFieldOfViewSinY(RC_SRenderCtx* spRenderCtx_p) {
    return spRenderCtx_p->fSinHalfViewY;
}

static f32 RC_fGetRenderCtxHalfFieldOfViewCosX(RC_SRenderCtx* spRenderCtx_p) {
    return spRenderCtx_p->fCosHalfViewX;
}

static f32 RC_fGetRenderCtxHalfFieldOfViewSinX(RC_SRenderCtx* spRenderCtx_p) {
    return spRenderCtx_p->fSinHalfViewX;
}

f32 RC_fGetRenderCtxNearZClip(RC_SRenderCtx* spRenderCtx_p) {
    return spRenderCtx_p->fNearZ;
}

f32 RC_fGetRenderCtxFarZClip(RC_SRenderCtx* spRenderCtx_p) {
    return spRenderCtx_p->fFarZ;
}

CA_SCamera* RC_spGetRenderCtxCamera(RC_SRenderCtx* spRenderCtx_p) {
    return spRenderCtx_p->pLens;
}

CA_EProjectionMode CA_GetCameraProjectionMode(CA_SCamera* pLens) {
    return pLens->nProjectionMode;
}

void DL_vWaitForEndOfDrawing(void) {
    Displ_WaitForBreakPoint();
}

void LLObj_EndFrame_Empty(void) {
}
