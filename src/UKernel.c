// UKernel.c: the kernel of the course's dynamic objects (dynobj.h). It makes an object of each 'Cact'
// actor that streams in, hands it to its own system (a tee, a sound, a camera...) or drops it, and
// keeps the list of objects: their ids and memory, messages to all of them, and freeing them.

#include "dynobj.h"
#include "terrain.h"
#include "psmgr.h"
#include "camera.h"
#include "core/audtrack.h"
#include "core/gameaudio.h"
#include "game/modes/challenge.h"

DynObjSlot gKernelOverflowSlots[KERNEL_NUM_OVERFLOW_SLOTS]; // pairs that did not fit on their object

DynObj* gKernelFirstObject;               // the object list's head
DynObj* gKernelLastObject;                // and its tail
s32 gKernelLastObjectId;                  // the last id given out (DynObj.nId)
u32 gKernelOverflowSlotMask;              // bit n: gKernelOverflowSlots[n] is taken
MemPoolPtr gKernelSmallObjectPool;        // nodes of KERNEL_SMALL_OBJECT_SIZE bytes
MemPoolPtr gKernelLargeObjectPool;        // nodes of KERNEL_LARGE_OBJECT_SIZE bytes

// Memory for an object of nSize bytes: a node of the small pool, or of the large one, if the object
// is smaller than the pool's nodes and one is free; else from the heap.
static void* Kernel_AllocObjectMem(int nSize) {
    if (nSize < KERNEL_SMALL_OBJECT_SIZE && gKernelSmallObjectPool->nFree != 0) {
        return AllocPoolMem(gKernelSmallObjectPool);
    }
    if (nSize < KERNEL_LARGE_OBJECT_SIZE && gKernelLargeObjectPool->nFree != 0) {
        return AllocPoolMem(gKernelLargeObjectPool);
    }
    return Circular_MemAllocFunc(nSize, MEMTYPE_HIGH, 16, "UKernel.c", 201);
}

// Gives an object's memory back to the pool it came from, or to the heap.
static void Kernel_FreeObjectMem(void* pMem) {
    if ((u8*)pMem > (u8*)gKernelSmallObjectPool && (u8*)pMem < gKernelSmallObjectPool->pEnd) {
        ReturnPoolMem(gKernelSmallObjectPool, pMem);
    } else if ((u8*)pMem > (u8*)gKernelLargeObjectPool && (u8*)pMem < gKernelLargeObjectPool->pEnd) {
        ReturnPoolMem(gKernelLargeObjectPool, pMem);
    } else {
        Circular_MemFreeFunc(pMem);
    }
}

// The 'Cact' stream handler: one actor of the course arrived. A type with a system of its own
// (DynObjType) is handed to it, which takes what it needs, and DYNOBJ_TYPE_IGNORED is dropped; any
// other becomes a dynamic object, set up from the actor's 'tACT' chunk (its definition) and its 'aRSL'
// chunk, whose resource ids are turned into the stream objects themselves. In every case the actor's
// stream object is freed.
static void Kernel_DownloadActors(TStreamData* pData) {
    DynObjSetup setup;
    TChunkR* pChunk;
    int i;

    setup.pDef = (DynObjDef*)((u8*)Resources_GetDataInBuffer(pData->pData, pData->uSize, 'tACT',
                                                             pData->uId) - sizeof(u32));
    switch (setup.pDef->nType) {
    case DYNOBJ_TYPE_FLYBY_CAMERA:
        StaticCam_ParseFlybyCameraActor(pData);
        return;
    case DYNOBJ_TYPE_STATIC_CAMERA:
        StaticCam_ParseStaticCameraActor(pData);
        return;
    case DYNOBJ_TYPE_TEE:
        Ter_TeeLoadCallback(pData);
        return;
    case DYNOBJ_TYPE_PIN:
        if (!Ter_PinLoadCallback(pData)) return;
        break;
    case DYNOBJ_TYPE_EMITTER:
        FstPart_StartActorEmitter((PsEmitterRecord*)pData->pData, pData->uSize);
        Circular_MemFreeFunc(pData);
        return;
    case DYNOBJ_TYPE_IGNORED:
        Circular_MemFreeFunc(pData);
        return;
    case DYNOBJ_TYPE_BALL_SPOT:
        PlayNow_LoadBallSpot(pData);
        return;
    case DYNOBJ_TYPE_SOUND:
        Gaud_ActorDownloadCallback(pData, AUD_POSTYPE_EVERY_FRAME);
        Circular_MemFreeFunc(pData);
        return;
    }
    pChunk = Resources_GetChunkInBuffer(pData->pData, pData->uSize, 'aRSL', pData->uId);
    if (pChunk != NULL) {
        setup.pModel = (DynObjModel*)&pChunk->uId;
        setup.pModel->nEntries = (pChunk->uSize - sizeof(TChunkR)) / sizeof(DynObjModelEntry);
        for (i = 0; i < setup.pModel->nEntries; i++) {
            if (setup.pModel->aEntries[i].u.nId != 0) {
                setup.pModel->aEntries[i].u.pRef = (DynObjModelRef*)Resources_Get(
                    setup.pModel->aEntries[i].uType, setup.pModel->aEntries[i].u.nId);
            }
        }
    } else {
        setup.pModel = NULL;
    }
    setup.pfnHandler = DynObj_GetTypeHandler(setup.pDef->nType);
    setup.pScripts = (DynObjScripts*)pData;
    pData->pData = (u8*)setup.pModel;
    pData->pfnFree = NULL;
    pData->uHandlerData = Kernel_CreateObjectId(&setup);
    Circular_MemFreeFunc(pData);
}

// Sets the kernel up when a round starts: the 'Cact' handler, the two node pools and an empty object
// list.
void Kernel_InitModule(void) {
    Stream_RegisterLoadChunkCallback('Cact', Kernel_DownloadActors);
    gKernelSmallObjectPool = CreateMemPool(KERNEL_NUM_POOL_NODES, KERNEL_SMALL_OBJECT_SIZE, MEMTYPE_LOW, 16);
    gKernelLargeObjectPool = CreateMemPool(KERNEL_NUM_POOL_NODES, KERNEL_LARGE_OBJECT_SIZE, MEMTYPE_LOW, 16);
    gKernelFirstObject = NULL;
    gKernelLastObject = NULL;
    gKernelLastObjectId = 0;
    gKernelOverflowSlotMask = 0;
}

DynObj* Kernel_GetFirstObject(void) {
    return gKernelFirstObject;
}

// The object with this id (one Kernel_CreateObjectId gave out); NULL when none has it.
DynObj* Kernel_FindObjectById(int nId) {
    DynObj* pObj;

    for (pObj = gKernelFirstObject; pObj != NULL; pObj = pObj->pNext) {
        if (pObj->nId == nId) {
            return pObj;
        }
    }
    return NULL;
}

// Shuts the kernel down when a round ends: every object is released, two sweeps free them
// (Kernel_SweepDeadObjects marks an object on one and frees it on the next), and the two pools go.
void Kernel_CloseModule(void) {
    DynObj* pObj;

    for (pObj = gKernelFirstObject; pObj != NULL; pObj = pObj->pNext) {
        if (pObj->nId != DYNOBJ_ID_RELEASED) {
            pObj->uFlags |= DYNOBJ_REMOVED_WITH_ALL;
            Kernel_ReleaseObject(pObj);
        }
    }
    Kernel_SweepDeadObjects();
    Kernel_SweepDeadObjects();
    gKernelLastObjectId = 0;
    DeleteMemPool(gKernelSmallObjectPool);
    DeleteMemPool(gKernelLargeObjectPool);
}

// When a hole closes, removes every object the way Kernel_CloseModule does, but keeps the pools and
// starts the list, the ids and the overflow slots over.
void Kernel_RemoveAllObjects(void) {
    DynObj* pObj;

    for (pObj = gKernelFirstObject; pObj != NULL; pObj = pObj->pNext) {
        if (pObj->nId != DYNOBJ_ID_RELEASED) {
            pObj->uFlags |= DYNOBJ_REMOVED_WITH_ALL;
            Kernel_ReleaseObject(pObj);
        }
    }
    Kernel_SweepDeadObjects();
    Kernel_SweepDeadObjects();
    gKernelFirstObject = NULL;
    gKernelLastObject = NULL;
    gKernelLastObjectId = 0;
    gKernelOverflowSlotMask = 0;
}

// Sends a message (DynObjMessage) and its two arguments to every object not released yet (its id is
// above 0).
void Kernel_BroadcastMessage(int nMsg, void* pArg, void* pArg2) {
    DynObj* pObj;

    for (pObj = gKernelFirstObject; pObj != NULL; pObj = pObj->pNext) {
        if (pObj->nId > 0) {
            pObj->pfnHandler(nMsg, pObj, pArg, pArg2);
        }
    }
}

// Puts a new object at the end of the list.
static void Kernel_AppendObject(DynObj* pObj) {
    if (gKernelLastObject != NULL) {
        gKernelLastObject->pNext = pObj;
        gKernelLastObject = pObj;
    } else {
        gKernelFirstObject = pObj;
        gKernelLastObject = pObj;
    }
    pObj->pNext = NULL;
}

// A new object: its handler gives its size (DYNOBJ_MSG_SIZE), it gets the next id, its handler sets it
// up (DYNOBJ_MSG_INIT), and it goes at the end of the list. NULL when there was no memory.
static DynObj* Kernel_CreateObject(DynObjSetup* pSetup) {
    DynObj* pObj = Kernel_AllocObjectMem(pSetup->pfnHandler(DYNOBJ_MSG_SIZE, NULL, NULL, NULL));

    if (pObj == NULL) {
        return NULL;
    }
    pObj->pfnHandler = pSetup->pfnHandler;
    pObj->nId = ++gKernelLastObjectId;
    pObj->pfnHandler(DYNOBJ_MSG_INIT, pObj, pSetup, NULL);
    Kernel_AppendObject(pObj);
    return pObj;
}

// Makes an object and gives its id, or KERNEL_NO_OBJECT when there was no memory for it.
s32 Kernel_CreateObjectId(DynObjSetup* pSetup) {
    DynObj* pObj = Kernel_CreateObject(pSetup);

    if (pObj != NULL) {
        return pObj->nId;
    }
    return KERNEL_NO_OBJECT;
}

// Sweeps the list: an object that was released is marked dead, and one an earlier sweep marked is told
// it goes (DYNOBJ_MSG_DESTROY), taken out of the list and freed.
void Kernel_SweepDeadObjects(void) {
    DynObj* pNext;
    DynObj* pPrev = NULL;
    DynObj* pObj;
    DynObj* pAfter;

    pNext = gKernelFirstObject;
    while (pNext != NULL) {
        pObj = pNext;
        pNext = pNext->pNext;
        if (pObj->nId <= 0) {
            if (pObj->nId == DYNOBJ_ID_DEAD) {
                if (pObj->uFlags & DYNOBJ_COUNTED) {
                    ObjCounter_UncountObject(pObj);
                }
                pObj->pfnHandler(DYNOBJ_MSG_DESTROY, pObj, NULL, NULL);
                if (pPrev != NULL) {
                    pAfter = pPrev->pNext = pObj->pNext;
                } else {
                    pAfter = gKernelFirstObject = pObj->pNext;
                }
                if (pAfter == NULL) {
                    gKernelLastObject = pPrev;
                }
                Kernel_FreeObjectMem(pObj);
            } else {
                pObj->nId = DYNOBJ_ID_DEAD;
            }
        } else {
            pPrev = pObj;
        }
    }
}

// Gives the object up: runs its release script, if it has one and DYNOBJ_NO_RELEASE_SCRIPT is not set,
// and takes its id away, for Kernel_SweepDeadObjects to free it later. The script's argument is 0 when
// all the objects are being removed, else 1.
void Kernel_ReleaseObject(DynObj* pObj) {
    if (pObj->nId != DYNOBJ_ID_RELEASED) {
        if (!(pObj->uFlags & DYNOBJ_NO_RELEASE_SCRIPT) && pObj->pReleaseScript != NULL) {
            RPN_RunScript(pObj->pReleaseScript, !(pObj->uFlags & DYNOBJ_REMOVED_WITH_ALL), -1, pObj);
        }
        pObj->nId = DYNOBJ_ID_RELEASED;
    }
}

// Records a pair for the object in a free entry of gKernelOverflowSlots. 0 when all the entries the
// kernel uses are taken: each stays taken until Kernel_RemoveAllObjects or Kernel_InitModule.
static int Kernel_PostPairToOverflowSlot(DynObj* pObj, int nFirst, int nSecond) {
    DynObjSlot* pSlot;
    u32 uBit;

    if (gKernelOverflowSlotMask == KERNEL_OVERFLOW_SLOTS_FULL) {
        return 0;
    }
    uBit = 1;
    pSlot = gKernelOverflowSlots;
    while (gKernelOverflowSlotMask & uBit) {
        uBit <<= 1;
        pSlot++;
    }
    pSlot->pObj = pObj;
    pSlot->pair.nFirst = nFirst;
    gKernelOverflowSlotMask |= uBit;
    pSlot->pair.nSecond = nSecond;
    pSlot->nId = pObj->nId;
    pSlot->nUnread = 600;
    return 1;
}

// Records a pair on the object, in its first free one; when none is free and bOverflow is set, in
// gKernelOverflowSlots instead. 0 when it could not be recorded.
static int Kernel_PostPairToObject(DynObj* pObj, int nFirst, int nSecond, int bOverflow) {
    int i = 0;

    do {
        if (pObj->aPairs[i].nFirst == 0) {
            pObj->aPairs[i].nFirst = nFirst;
            pObj->aPairs[i].nSecond = nSecond;
            return 1;
        }
    } while (++i < DYNOBJ_NUM_PAIRS);
    if (bOverflow) {
        return Kernel_PostPairToOverflowSlot(pObj, nFirst, nSecond);
    }
    return 0;
}

// Records a pair on every object made from the actor with this id, except the released ones not swept
// yet; nothing when nFirst is DYNOBJPAIR_NOT_POSTED. The byte-code scripts call it (RPN_RunScript), and
// the two below.
void Kernel_PostPairByActorId(int nActorId, int nFirst, int nSecond) {
    DynObj* pObj;

    switch (nFirst) {
    case DYNOBJPAIR_NOT_POSTED:
        return;
    default:
        for (pObj = gKernelFirstObject; pObj != NULL; pObj = pObj->pNext) {
            if (pObj->nActorId == nActorId && pObj->nId != DYNOBJ_ID_RELEASED) {
                Kernel_PostPairToObject(pObj, nFirst, nSecond, 1);
            }
        }
    }
}

// Records any pair on every object of a group, except the released ones not swept yet.
void Kernel_PostPairByGroup(int nGroup, int nFirst, int nSecond) {
    DynObj* pObj;

    for (pObj = gKernelFirstObject; pObj != NULL; pObj = pObj->pNext) {
        if (pObj->nGroup == nGroup && pObj->nId != DYNOBJ_ID_RELEASED) {
            Kernel_PostPairToObject(pObj, nFirst, nSecond, 1);
        }
    }
}

// Records any pair on every object with this key, except the released ones not swept yet. Every
// object's key is 0.
void Kernel_PostPairByKey(int nKey, int nFirst, int nSecond) {
    DynObj* pObj;

    for (pObj = gKernelFirstObject; pObj != NULL; pObj = pObj->pNext) {
        if (pObj->nKey == nKey && pObj->nId != DYNOBJ_ID_RELEASED) {
            Kernel_PostPairToObject(pObj, nFirst, nSecond, 1);
        }
    }
}

// Asks the first object made from the actor with this id for one of its values (DynObjValue); 0 when
// there is no such object.
int Kernel_QueryActorById(int nActorId, uptr nWhat) {
    DynObj* pObj;

    for (pObj = gKernelFirstObject; pObj != NULL; pObj = pObj->pNext) {
        if (pObj->nActorId == nActorId) {
            return pObj->pfnHandler(DYNOBJ_MSG_GET_VALUE, pObj, (void*)nWhat, NULL);
        }
    }
    return 0;
}

// Called with the other modules' set-up (GO_vInitModules).
void Kernel_InitModules_Empty(void) {
}

// Called as those modules close (GO_vCloseModules).
void Kernel_CloseModules_Empty(void) {
}

// The base type's DYNOBJ_MSG_INIT, which the turning objects and the animals start with too: sets the
// object up from its definition, with the setup's first stream object as its model (or none). The
// model's radius and center are copied from its first level of detail.
void Kernel_InitObjectFromDef(DynObj* pObj, DynObjSetup* pSetup) {
    int nObjFlags = 0;
    DynObjScripts* pScripts;
    DynObjDef* pDef;
    DynObjModelRef* pRef;

    pObj->nUnread4 = 0;
    pObj->aPairs[0].nFirst = 0;
    pObj->aPairs[1].nFirst = 0;
    pObj->aPairs[2].nFirst = 0;
    pObj->aPairs[3].nFirst = 0;
    pScripts = pSetup->pScripts;
    pDef = pSetup->pDef;
    if (pScripts != NULL) {
        pObj->pHitScript = pScripts->pHitScript;
        pObj->pReleaseScript = pScripts->pReleaseScript;
        pObj->pUnreadScript = pScripts->pUnreadScript;
    } else {
        pObj->pReleaseScript = NULL;
        pObj->pHitScript = NULL;
        pObj->pUnreadScript = NULL;
    }
    pObj->nKey = 0;
    pObj->nActorId = pDef->nActorId;
    pObj->nGroup = pDef->nGroup;
    pObj->nType = pDef->nType;
    pObj->nUnread3 = 0;
    pObj->nUnread1 = 0;
    pObj->nUnread2 = pDef->nUnread;
    pObj->nPoints = 0;
    pObj->nHitAmount = 0;
    pObj->uFlags = pDef->uFlags;
    pObj->uFlags &= ~DYNOBJ_UNREAD_1000000;
    if (pObj->uFlags & DYNOBJ_INACTIVE) {
        pObj->uFlags |= DYNOBJ_REMOVED;
    }
    if (pObj->uFlags & DYNOBJ_NO_ZWRITE) {
        pObj->uFlags |= DYNOBJ_UNREAD_2000000;
    }
    if (pSetup->pModel != NULL) {
        pRef = pSetup->pModel->aEntries[0].u.pRef;
    } else {
        pRef = NULL;
    }
    if (pObj->uFlags & DYNOBJ_TOBJECT_FLAGS) {
        nObjFlags |= TOBJECT_UNREAD_1 | TOBJECT_UNREAD_10;
    }
    if (pObj->uFlags & DYNOBJ_HIDE_WITH_FLAG_OUT) {
        nObjFlags |= TOBJECT_UNREAD_40;
    }
    if (pRef != NULL) {
        pRef->pModel->fRadius = pRef->pModel->apLod[0]->pInfo->fRadius;
        Object_Init(&pObj->obj, pRef->pModel, nObjFlags);
        vec4flt_Copy3(pObj->obj.pModel->apLod[0]->pInfo->vCenter, pObj->obj.pModel->vUnreadCenter);
    } else {
        Object_Init(&pObj->obj, NULL, nObjFlags);
    }
    LLMath_IdentifyMat(pObj->obj.mRotation);
    LLMath_IdentifyMat(pObj->obj.mScale);
    Object_UpdateO2WComposed33(&pObj->obj);
    pObj->obj.mObjToWorld[3][0] = pDef->aPos[0];
    pObj->obj.mObjToWorld[3][1] = pDef->aPos[1];
    pObj->obj.mObjToWorld[3][2] = pDef->aPos[2];
    pObj->obj.mObjToWorld[3][3] = 1.0f;
    pObj->vDirection[0] = 0.0f;
    pObj->vDirection[1] = 0.0f;
    pObj->vDirection[2] = 0.0f;
    pObj->vDirection[3] = 1.0f;
    pObj->fValue = 0.0f;
}
