// UObject3D.c: a model made from a stream object's data, and a display list of the renderer's state
// that the file records at startup into a block of the buffer pool (engine.h BufferPool). Each
// display-list step has a portable wrapper (fn_80045E3C..fn_80045EA0) over its GameCube version
// (fn_80045EC0..fn_80045F38).

#include "dynobj.h"
#include "core/startup.h"

static int UObjMesh_GetNumChildren(UObjMesh* pMesh);
static UObjMesh* UObjMesh_GetChild(UObjMesh* pMesh, int i);
static UObjMesh* UObjModelRoot_GetMesh(UObjModelRoot* pRoot);
static void fn_80045E3C(int a);
static void fn_80045E40(BufferPoolBlock* pBlock);
static void fn_80045E60(BufferPoolBlock* pBlock);
static BufferPoolBlock* fn_80045E80(void);
static void fn_80045EA0(BufferPoolBlock* pBlock);
static void fn_80045EC0(BufferPoolBlock* pBlock);
static void fn_80045F14(BufferPoolBlock* pBlock);
static BufferPoolBlock* fn_80045F18(void);
static void fn_80045F38(BufferPoolBlock* pBlock);

BufferPoolBlock* lbl_80281D98;      // the block holding the display list

// Startup (the game's startup, GO_vInitModules): takes a free pool block and records into it the
// display list that hands GX the renderer's state, after setting that state's bDepthWrite to 1.
void fn_80045D18(void) {
    lbl_80281D98 = fn_80045E80();
    DS_vEnableZBufferUpdate(1);
    fn_80045E60(lbl_80281D98);
    fn_80045E40(lbl_80281D98);
    fn_80045E3C(0);
}

// Shutdown (GO_vCloseModules): gives the block back to the pool.
void fn_80045D5C(void) {
    fn_80045EA0(lbl_80281D98);
}

// Builds a model from pData: its mesh tree, and up to three levels of detail from the tree's
// first mesh group.
UObjModel* Object_CreateModel(u8* pData) {
    UObjMesh* pGroup;
    UObjModel* pModel;
    int nLods;
    int i;

    pModel = Circular_MemAllocFunc(sizeof(UObjModel), MEMTYPE_LOW, 0x80, "UObject3D.c", 506);
    pModel->pRoot = LLObj_CreateModel(pData, 0);
    pGroup = UObjMesh_GetChild(UObjModelRoot_GetMesh(pModel->pRoot), 0);
    nLods = UObjMesh_GetNumChildren(pGroup);
    for (i = 0; i < 3; i++) {
        if (nLods > i) {
            pModel->apLod[i] = UObjMesh_GetChild(pGroup, i);
        } else {
            pModel->apLod[i] = NULL;
        }
        pModel->apLod[i + 3] = NULL;
    }
    return pModel;
}

// fn_80045D18 passes 0; the GameCube version does nothing here.
static void fn_80045E3C(int a) {
}

static void fn_80045E40(BufferPoolBlock* pBlock) {
    fn_80045EC0(pBlock);
}

static void fn_80045E60(BufferPoolBlock* pBlock) {
    fn_80045F14(pBlock);
}

static BufferPoolBlock* fn_80045E80(void) {
    return fn_80045F18();
}

static void fn_80045EA0(BufferPoolBlock* pBlock) {
    fn_80045F38(pBlock);
}

// Records RenderState_Apply's GX commands (the renderer state groups that changed) as a display list
// in the block, and keeps the list's size, which also marks the block as in use.
static void fn_80045EC0(BufferPoolBlock* pBlock) {
    DCInvalidateRange(pBlock->aData, sizeof(pBlock->aData));
    GXBeginDisplayList(pBlock->aData, sizeof(pBlock->aData));
    RenderState_Apply();
    pBlock->nSize = GXEndDisplayList();
    DCFlushRange(pBlock->aData, pBlock->nSize);
}

static void fn_80045F14(BufferPoolBlock* pBlock) {
}

static BufferPoolBlock* fn_80045F18(void) {
    return BufferPool_GetFreeBlock();
}

// Frees the block: a zero size marks it unused.
static void fn_80045F38(BufferPoolBlock* pBlock) {
    if (pBlock->nSize != 0) {
        pBlock->nSize = 0;
    }
}

// How many child meshes pMesh has.
static int UObjMesh_GetNumChildren(UObjMesh* pMesh) {
    return pMesh->pInfo->nChildren;
}

// pMesh's child mesh i.
static UObjMesh* UObjMesh_GetChild(UObjMesh* pMesh, int i) {
    return pMesh->ppChildren[i];
}

// The root's mesh.
static UObjMesh* UObjModelRoot_GetMesh(UObjModelRoot* pRoot) {
    return pRoot->pMesh;
}
