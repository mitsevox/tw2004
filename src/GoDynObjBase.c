// GoDynObjBase.c: the base type of the course's dynamic objects (dynobj.h), whose handling of a
// message the turning objects and the animals fall back on; the objects that turn at a steady speed;
// and which handler each type has.

#include "dynobj.h"
#include "camera.h"
#include "golfer.h"

static int DynObjTurning_MessageHandler(int nMsg, DynObj* pObj, void* pArg, void* pArg2);

// Marks the object removed and, with bRelease, gives it up to be freed. Returns 0 if it was marked
// already.
static int DynObjBase_SetRemoved(DynObj* pObj, u8 bRelease, int nUnused) {
    u32 uFlags = pObj->uFlags;

    if (uFlags & DYNOBJ_REMOVED) {
        return 0;
    }
    pObj->uFlags = uFlags | DYNOBJ_REMOVED;
    if (bRelease) {
        Kernel_ReleaseObject(pObj);
    }
    return 1;
}

// A hit takes points off the object and runs its hit script, which gets whether the points are now
// below 0 and the low 15 bits of the hitter's actor id. For DYNOBJ_MSG_HIT_BY_OBJECT nHitter is the
// hitting object (its nHitAmount is taken off); for DYNOBJ_MSG_HIT_BY_ACTOR_ID it is the id, and the
// hit takes the message's own number, 10.
static int DynObjBase_ApplyHit(int nMsg, DynObj* pObj, int nHitter) {
    int nAmount;

    if (!(pObj->uFlags & DYNOBJ_INACTIVE)) {
        nAmount = nMsg;
        if (nMsg != DYNOBJ_MSG_HIT_BY_ACTOR_ID) {
            if (nHitter != 0) {
                nAmount = ((DynObj*)nHitter)->nHitAmount;
                nHitter = ((DynObj*)nHitter)->nActorId;
            } else {
                nAmount = 0;
                nHitter = 0;
            }
        }
        if (nAmount > 0) {
            pObj->uFlags |= DYNOBJ_UNREAD_8000000;
            pObj->nPoints -= (s16)nAmount;
            if (pObj->pHitScript != NULL) {
                RPN_RunScript(pObj->pHitScript, pObj->nPoints < 0, nHitter & 0x7FFF, pObj);
            }
        }
    }
    return 0;
}

// One of the object's values, for the actor byte-code (DynObjValue); 0 for any other nWhat.
static int DynObjBase_GetValue(DynObj* pObj, u32 nWhat) {
    switch (nWhat) {
    case DYNOBJ_VALUE_POINTS:
        return pObj->nPoints;
    case DYNOBJ_VALUE_FLOAT:
        return pObj->fValue;
    case DYNOBJ_VALUE_TYPE:
        return pObj->nType;
    case DYNOBJ_VALUE_GROUP:
        return pObj->nGroup;
    case DYNOBJ_VALUE_KEY:
        return pObj->nKey;
    default:
        return 0;
    }
}

// The base type's message handler, which also takes the messages the turning objects and the animals
// don't handle themselves. -1: an unknown message.
int DynObjBase_MessageHandler(int nMsg, DynObj* pObj, void* pArg, void* pArg2) {
    switch (nMsg) {
    case DYNOBJ_MSG_SIZE:
        return sizeof(DynObj);
    case DYNOBJ_MSG_INIT:
        Kernel_InitObjectFromDef(pObj, pArg);
        return 0;
    case DYNOBJ_MSG_DRAW:
        if (pObj->obj.pModel != NULL &&
            (!(pObj->uFlags & DYNOBJ_HIDE_WITH_FLAG_OUT) ||
             !ViewController_GetCurrentViewController()->bFlagOut)) {
            if (pObj->uFlags & DYNOBJ_NO_ZWRITE) {
                DS_vEnableZBufferUpdate(0);
            }
            if (pObj->uFlags & DYNOBJ_NO_ALPHA_TEST) {
                DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
            }
            Object_Draw(&pObj->obj);
            if (pObj->uFlags & DYNOBJ_NO_ZWRITE) {
                DS_vEnableZBufferUpdate(1);
                RenderState_Flush();
            }
            if (pObj->uFlags & DYNOBJ_NO_ALPHA_TEST) {
                DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
            }
            if ((pObj->uFlags & DYNOBJ_NO_ZWRITE) || (pObj->uFlags & DYNOBJ_NO_ALPHA_TEST)) {
                RenderState_Flush();
            }
        }
        return 0;
    case DYNOBJ_MSG_DESTROY:
        Object_Destroy(&pObj->obj);
        return 0;
    case DYNOBJ_MSG_REMOVE:
        return DynObjBase_SetRemoved(pObj, 1, 1);
    case DYNOBJ_MSG_UPDATE:
        return 0;
    case DYNOBJ_MSG_UNSENT_7:
        return 1;
    case DYNOBJ_MSG_HIT_BY_OBJECT:
    case DYNOBJ_MSG_HIT_BY_ACTOR_ID:
        return DynObjBase_ApplyHit(nMsg, pObj, (int)pArg);
    case DYNOBJ_MSG_GET_VALUE:
        return DynObjBase_GetValue(pObj, (uptr)pArg);
    case DYNOBJ_MSG_GET_HEADING:
        return atan2f(pObj->vDirection[2], pObj->vDirection[0]);
    case DYNOBJ_MSG_BALL_HIT:
        return 0;
    default:
        return -1;
    }
}

// The message handler of an object type (DynObjType), or NULL for a type that has none.
DynObjHandler DynObj_GetTypeHandler(int nType) {
    switch (nType) {
    case DYNOBJ_TYPE_BASE:
        return DynObjBase_MessageHandler;
    case DYNOBJ_TYPE_TURNING:
        return DynObjTurning_MessageHandler;
    case DYNOBJ_TYPE_PIN:
        return DynObjPin_MessageHandler;
    case DYNOBJ_TYPE_SOUND:
        return DynObjSound_MessageHandler;
    case DYNOBJ_TYPE_ANIMAL:
        return ActAnimal_MessageHandler;
    default:
        return NULL;
    }
}

// Sets a turning object up as the base type is, then takes its speed from its definition.
static void DynObjTurning_Init(DynObjTurning* pObj, DynObjSetup* pSetup) {
    DynObjTurningDef* pDef = (DynObjTurningDef*)pSetup->pDef;

    Kernel_InitObjectFromDef(&pObj->base, pSetup);
    pObj->fSpeed = pDef->fSpeed;
}

// Turns the object one frame's worth (1/60 of a second) about its vertical axis. pArg, the frame time,
// is not used.
static void DynObjTurning_Update(DynObjTurning* pObj, void* pArg) {
    f32 mTurn[4][4];

    LLMath_IdentifyMat(mTurn);
    mat44flt_EulerAngles(2.0f * PI * (pObj->fSpeed / 360.0f) / 60.0f, 0.0f, 0.0f, mTurn);
    LLMath_mat44fltMultiplyList(pObj->base.obj.mRotation, mTurn, pObj->base.obj.mRotation, 4);
    Object_UpdateO2WComposed33(&pObj->base.obj);
}

// A turning object's message handler: its own size, setup and update, and the base type's for the rest.
static int DynObjTurning_MessageHandler(int nMsg, DynObj* pObj, void* pArg, void* pArg2) {
    switch (nMsg) {
    case DYNOBJ_MSG_SIZE:
        return sizeof(DynObjTurning);
    case DYNOBJ_MSG_INIT:
        DynObjTurning_Init((DynObjTurning*)pObj, pArg);
        return 0;
    case DYNOBJ_MSG_UPDATE:
        DynObjTurning_Update((DynObjTurning*)pObj, pArg);
        return 0;
    default:
        return DynObjBase_MessageHandler(nMsg, pObj, pArg, pArg2);
    }
}
