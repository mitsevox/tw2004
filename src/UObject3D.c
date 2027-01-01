// UObject3D.c: the model a stream object's data is made into (UObjModel), and a display list of the
// renderer's state recorded at startup, which nothing draws.

#include "dynobj.h"
#include "core/startup.h"

static int UObjMesh_GetNumChildren(UObjMesh* pMesh);
static UObjMesh* UObjMesh_GetChild(UObjMesh* pMesh, int nChild);
static UObjMesh* UObjModelRoot_GetMesh(UObjModelRoot* pRoot);
static void Object_InitStateList_Empty(int nUnused);
static void Object_RecordStateList(BufferPoolBlock* pBlock);
static void Object_PrepareStateList(BufferPoolBlock* pBlock);
static BufferPoolBlock* Object_AllocStateList(void);
static void Object_FreeStateList(BufferPoolBlock* pBlock);
static void BufferPool_RecordBlock(BufferPoolBlock* pBlock);
static void BufferPool_PrepareBlock_Empty(BufferPoolBlock* pBlock);
static BufferPoolBlock* BufferPool_AllocBlock(void);
static void BufferPool_FreeBlock(BufferPoolBlock* pBlock);

BufferPoolBlock* gpObjectStateList; // the block holding the display list

// Takes a block of the buffer pool and records into it the GX commands for what has changed in the
// renderer's state, with depth writes on.
void Object_InitStateList(void) {
    gpObjectStateList = Object_AllocStateList();
    DS_vEnableZBufferUpdate(1);
    Object_PrepareStateList(gpObjectStateList);
    Object_RecordStateList(gpObjectStateList);
    Object_InitStateList_Empty(0);
}

// Gives the block back to the pool.
void Object_ShutdownStateList(void) {
    Object_FreeStateList(gpObjectStateList);
}

// Builds a model from pData: its mesh tree, and its levels of detail, which are the first meshes of
// the group that is the root mesh's first child.
UObjModel* Object_CreateModel(u8* pData) {
    UObjMesh* pGroup;
    UObjModel* pModel;
    int nLods;
    int i;

    pModel = Circular_MemAllocFunc(sizeof(UObjModel), MEMTYPE_LOW, 0x80, "UObject3D.c", 506);
    pModel->pRoot = LLObj_CreateModel(pData, 0);
    pGroup = UObjMesh_GetChild(UObjModelRoot_GetMesh(pModel->pRoot), 0);
    nLods = UObjMesh_GetNumChildren(pGroup);
    for (i = 0; i < UOBJ_NUM_LODS; i++) {
        if (nLods > i) {
            pModel->apLod[i] = UObjMesh_GetChild(pGroup, i);
        } else {
            pModel->apLod[i] = NULL;
        }
        pModel->apLod[i + UOBJ_NUM_LODS] = NULL;
    }
    return pModel;
}

static void Object_InitStateList_Empty(int nUnused) {
}

static void Object_RecordStateList(BufferPoolBlock* pBlock) {
    BufferPool_RecordBlock(pBlock);
}

static void Object_PrepareStateList(BufferPoolBlock* pBlock) {
    BufferPool_PrepareBlock_Empty(pBlock);
}

static BufferPoolBlock* Object_AllocStateList(void) {
    return BufferPool_AllocBlock();
}

static void Object_FreeStateList(BufferPoolBlock* pBlock) {
    BufferPool_FreeBlock(pBlock);
}

// Records into the block the GX commands RenderState_Apply sends, instead of sending them, and keeps
// their size, which also marks the block as in use.
static void BufferPool_RecordBlock(BufferPoolBlock* pBlock) {
    DCInvalidateRange(pBlock->aData, sizeof(pBlock->aData));
    GXBeginDisplayList(pBlock->aData, sizeof(pBlock->aData));
    RenderState_Apply();
    pBlock->nSize = GXEndDisplayList();
    DCFlushRange(pBlock->aData, pBlock->nSize);
}

static void BufferPool_PrepareBlock_Empty(BufferPoolBlock* pBlock) {
}

static BufferPoolBlock* BufferPool_AllocBlock(void) {
    return BufferPool_GetFreeBlock();
}

// Frees the block: a zero size marks it unused.
static void BufferPool_FreeBlock(BufferPoolBlock* pBlock) {
    if (pBlock->nSize != 0) {
        pBlock->nSize = 0;
    }
}

static int UObjMesh_GetNumChildren(UObjMesh* pMesh) {
    return pMesh->pInfo->nChildren;
}

static UObjMesh* UObjMesh_GetChild(UObjMesh* pMesh, int nChild) {
    return pMesh->ppChildren[nChild];
}

static UObjMesh* UObjModelRoot_GetMesh(UObjModelRoot* pRoot) {
    return pRoot->pMesh;
}
