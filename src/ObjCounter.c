// ObjCounter.c: counts of the live course objects made from an actor (gpObjCounterList). Nothing makes
// the list, so there are none to keep: an object going changes nothing.

#include "engine.h"
#include "dynobj.h"

ObjCounterList* gpObjCounterList;

// An object of the kernel's is gone: the counters for its actor count one fewer.
void ObjCounter_UncountObject(DynObj* pObj) {
    ObjCounter** ppCounter;
    ObjCounterState* pState;
    int i;
    int nActorId;

    if (gpObjCounterList != NULL) {
        ppCounter = (ObjCounter**)(gpObjCounterList + 1);
        nActorId = pObj->nActorId;
        for (i = gpObjCounterList->nCounters; i > 0; i--) {
            pState = (*ppCounter++)->pState;
            if (pState->pDef->nActorId == nActorId) {
                pState->nLive--;
            }
        }
    }
}

static void ObjCounter_MessageHandler(ObjCounter* pCounter, int nMessage, int nValue) {
    ObjCounterState* pState = pCounter->pState;
    int nCount;

    switch (nMessage) {
    case OBJCOUNTER_MSG_SET_ON:
        if (nValue) {
            if (pState->uFlags & OBJCOUNTER_OFF) {
                pState->uFlags &= ~OBJCOUNTER_OFF;
                pState->nUnread = 0;
            }
        } else {
            pState->uFlags |= OBJCOUNTER_OFF;
        }
        break;
    case OBJCOUNTER_MSG_COUNT_UP:
        if (pState->nLive < pState->nMaxLive && pState->bCountUpAllowed != 0) {
            if (nValue) {
                nCount = (pState->uFlags >> OBJCOUNTER_COUNT1_SHIFT) & 0xF;
                pState->uFlags &= 0xFFFF & ~OBJCOUNTER_COUNT1_MASK;
                pState->uFlags |= (nCount + 1) << OBJCOUNTER_COUNT1_SHIFT;
            } else {
                nCount = (pState->uFlags >> OBJCOUNTER_COUNT2_SHIFT) & 0xF;
                pState->uFlags &= 0xFFFF & ~OBJCOUNTER_COUNT2_MASK;
                pState->uFlags |= (nCount + 1) << OBJCOUNTER_COUNT2_SHIFT;
            }
        }
        break;
    }
}

// Sends a message to the first counter for the actor.
void ObjCounter_SendMessageToActor(int nActorId, int nMessage, int nValue) {
    ObjCounter** ppCounter = (ObjCounter**)(gpObjCounterList + 1);
    ObjCounter* pCounter;
    int i;

    for (i = gpObjCounterList->nCounters; i > 0; i--) {
        pCounter = *ppCounter++;
        if (pCounter->pState->pDef->nActorId == nActorId) {
            ObjCounter_MessageHandler(pCounter, nMessage, nValue);
            return;
        }
    }
}

// Sends a message to every counter whose actor is in the group.
void ObjCounter_SendMessageToGroup(int nGroup, int nMessage, int nValue) {
    ObjCounter** ppCounter = (ObjCounter**)(gpObjCounterList + 1);
    ObjCounter* pCounter;
    int i;

    for (i = gpObjCounterList->nCounters; i > 0; i--) {
        pCounter = *ppCounter++;
        if (pCounter->pState->pDef->nGroup == nGroup) {
            ObjCounter_MessageHandler(pCounter, nMessage, nValue);
        }
    }
}
