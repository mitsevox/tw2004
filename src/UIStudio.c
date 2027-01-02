// UIStudio.c: the core of EA's UI Studio library, the menu screens' runtime. It sets the studio up in
// one block of memory, loads, activates, draws and unloads screens, steps their rate functions and
// sends events to them.

#include "frontend/uistudio.h"

// As a load's nParams: the number of arguments is itself the argument UISLOAD_COUNT_PARAM.
#define UISLOAD_COUNT_IN_PARAMS 0xFF
#define UISLOAD_COUNT_PARAM 10

// Sends FncID (UISPLUGIN_INITIALIZE or UISPLUGIN_SHUTDOWN) to the handlers of the objects of node idxControl
// and of every node below it, and notes for each whether it is set up now. First it goes through the screen
// file's static objects: each gets one UISPLUGIN_INITIALIZE, when its screen is first loaded, and never
// UISPLUGIN_SHUTDOWN.
static void _ParseInitialize(UISInfoT* pInfo, UISScreenT* pScreen, u32 idxControl, s32 FncID) {
    UISControlT* pControl;
    u32 idxLayer;
    UISLayerT* pLayer;
    u32 idxObj;
    UISObjT* pObj;
    u8 bInit;

    if (pScreen->pScrData != NULL) {
        pControl = &pScreen->pScrData->Controls[idxControl];
        bInit = FncID == UISPLUGIN_INITIALIZE;
        for (idxObj = 0; idxObj < pScreen->pScrData->NumStaticObjects; idxObj++) {
            pObj = &pScreen->pScrData->StaticObjects[idxObj];
            if (pObj->bInitialized == 0) {
                if (pObj->PluginIndex < pInfo->NumPlugins) {
                    UISPluginFncT* pfnHandler = pInfo->Plugins[pObj->PluginIndex].pFnc;
                    if (pfnHandler != NULL) {
                        pfnHandler(pObj->pData != NULL ? (u8*)pScreen->pScrData + *pObj->pData
                                                               : NULL,
                                   FncID, 0, NULL, NULL);
                    }
                }
                pObj->bInitialized = 1;
            }
        }
        for (idxLayer = 0; idxLayer < pControl->NumLayers; idxLayer++) {
            int bInitCopy = bInit;
            pLayer = pControl->Layers[idxLayer];
            for (idxObj = 0; idxObj < pLayer->NumObjs; idxObj++) {
                pObj = &pLayer->Objs[idxObj];
                if (pObj->PluginIndex == UISOBJ_LINK) {
                    _ParseInitialize(pInfo, pScreen, pObj->nNode, FncID);
                } else if (pObj->PluginIndex < pInfo->NumPlugins) {
                    UISPluginFncT* pfnHandler = pInfo->Plugins[pObj->PluginIndex].pFnc;
                    if (pfnHandler != NULL) {
                        pfnHandler((u8*)pScreen->pScrData + *pObj->pData, FncID, 0, NULL, NULL);
                        pObj->bInitialized = bInitCopy | bInit;  // fake match: bInit ORed with its copy
                    }
                }
            }
        }
    }
}

// Meant to find the node or layer whose info is *pTarget, in the node (contextType UISVISIBILITY_CONTROL) or
// layer (UISVISIBILITY_LAYER) pContext and what is shown below it, to put it in *pTarget and to return
// whether it is shown. But each info is compared with pTarget itself, so nothing is found: it returns -1.
static s32 _DetermineVisibility(UISScreenT* pScreen, void** pTarget, s32 contextType, void* pContext) {
    UISControlT* pControl;
    UISLayerT* pLayer;
    UISObjT* pObj;
    u32 uIdxItems;
    u32 uNumItems;
    s32 iResult;
    UISControlT* pLoopControl;
    UISControlT* pThisControl;
    UISLayerT* pLoopLayer;

    if (pTarget == NULL || pContext == NULL || pScreen == NULL) return -1;
    switch (contextType) {
    case UISVISIBILITY_CONTROL:
        pControl = pContext;
        if (pControl->pControlInfo == (void*)pTarget) {
            *pTarget = pControl;
            return pControl->pControlInfo->IsVisible != 0;
        }
        if (pControl->pControlInfo != NULL && pControl->pControlInfo->IsVisible != 0) {
            uNumItems = pControl->NumLayers;
            // fake match: copies of pControl carried round the loop
            pLoopControl = pControl;
            for (uIdxItems = 0; uIdxItems < uNumItems; uIdxItems++) {
                pThisControl = pLoopControl;
                pLoopControl = pControl;
                iResult = _DetermineVisibility(pScreen, pTarget, UISVISIBILITY_LAYER,
                                               pThisControl->Layers[uIdxItems]);
                iResult = (s64)((u64)(u32)iResult << 32) >> 32;  // fake match: iResult unchanged
                if (iResult != -1) return iResult;
            }
        }
        break;
    case UISVISIBILITY_LAYER:
        pLayer = pContext;
        if (pLayer->pLayerInfo == (void*)pTarget) {
            *pTarget = pLayer;
            return pLayer->pLayerInfo->IsVisible != 0;
        }
        if (pLayer->pLayerInfo != NULL && pLayer->pLayerInfo->IsVisible != 0) {
            uNumItems = pLayer->NumObjs;
            // fake match: a copy of pLayer carried round the loop
            pLoopLayer = pLayer;
            for (uIdxItems = 0; uIdxItems < uNumItems; uIdxItems++) {
                pObj = &pLoopLayer->Objs[uIdxItems];
                pLoopLayer = pLayer;
                if (pObj->PluginIndex == UISOBJ_LINK) {
                    iResult = _DetermineVisibility(pScreen, pTarget, UISVISIBILITY_CONTROL,
                                                   &pScreen->pScrData->Controls[pObj->nNode]);
                    iResult = (s64)((u64)(u32)iResult << 32) >> 32;  // fake match: iResult unchanged
                    iResult = (u32)iResult;
                    if (iResult != -1) return iResult;
                }
            }
        }
        break;
    }
    return -1;
}

// Sends UISPLUGIN_SET_VISIBILITY, with uNewVisibility as its argument, to the handlers of the objects in the
// node (uChangeType UISVISIBILITY_CONTROL) or layer (UISVISIBILITY_LAYER) pChange and below it. Hidden nodes
// and layers are left out, but for pChange itself with bFirstPass. Nothing gets here, as
// UISUpdateVisibility never finds its target.
static void _ParseVisibility(UISInfoT* pInfo, UISScreenT* pScreen, s32 uNewVisibility, s32 uChangeType,
                             void* pChange, u8 bFirstPass) {
    UISControlT* pControl;
    UISLayerT* pLayer;
    UISObjT* pObj;
    u32 uIdxItems;
    u32 uNumItems;
    UISControlT* pLoopControl;
    UISControlT* pThisControl;
    UISLayerT* pLoopLayer;

    if (pInfo == NULL) return;
    if (pScreen == NULL || pChange == NULL) return;
    switch (uChangeType) {
    case UISVISIBILITY_CONTROL:
        pControl = pChange;
        if (pControl->pControlInfo != NULL && (bFirstPass || pControl->pControlInfo->IsVisible != 0)) {
            uNumItems = pControl->NumLayers;
            // fake match: copies of pControl carried round the loop
            pLoopControl = pControl;
            for (uIdxItems = 0; uIdxItems < uNumItems; uIdxItems++) {
                pThisControl = pLoopControl;
                pLoopControl = pControl;
                _ParseVisibility(pInfo, pScreen, uNewVisibility, UISVISIBILITY_LAYER,
                                 pThisControl->Layers[uIdxItems], 0);
            }
        }
        break;
    case UISVISIBILITY_LAYER:
        pLayer = pChange;
        if (pLayer->pLayerInfo != NULL && (bFirstPass || pLayer->pLayerInfo->IsVisible != 0)) {
            uNumItems = pLayer->NumObjs;
            // fake match: a copy of pLayer carried round the loop
            pLoopLayer = pLayer;
            for (uIdxItems = 0; uIdxItems < uNumItems; uIdxItems++) {
                pObj = &pLoopLayer->Objs[uIdxItems];
                pLoopLayer = pLayer;
                if (pObj->PluginIndex == UISOBJ_LINK) {
                    _ParseVisibility(pInfo, pScreen, uNewVisibility, UISVISIBILITY_CONTROL,
                                     &pScreen->pScrData->Controls[pObj->nNode], 0);
                } else if (pObj->PluginIndex < pInfo->NumPlugins) {
                    UISPluginFncT* pfnHandler = pInfo->Plugins[pObj->PluginIndex].pFnc;
                    if (pfnHandler != NULL) {
                        pfnHandler((u8*)pScreen->pScrData + *pObj->pData, UISPLUGIN_SET_VISIBILITY, 1,
                                   &uNewVisibility, NULL);
                    }
                }
            }
        }
        break;
    }
}

// Calls the transform callback with action (UISTransformInit or UISTransformShutdown) for node idxControl and
// every node below it, hidden ones included.
static void _ParseTransforms(UISInfoT* pInfo, UISTransformAction action, UISScreenT* pScreen,
                             u32 idxControl) {
    UISControlT* pControl;
    u32 idxLayer;

    if (pScreen->pScrData != NULL) {
        pControl = &pScreen->pScrData->Controls[idxControl];
        pInfo->pTransformFnc(action, &pControl->pControlInfo->Transform);
        for (idxLayer = 0; idxLayer < pControl->NumLayers; idxLayer++) {
            UISLayerT* pLayer = pControl->Layers[idxLayer];
            if (pLayer->pLayerInfo->IsVisible != 0 || action == UISTransformInit
                || action == UISTransformShutdown) {
                u32 idxObj;
                for (idxObj = 0; idxObj < pLayer->NumObjs; idxObj++) {
                    UISObjT* pObj = &pLayer->Objs[idxObj];
                    if (pObj->PluginIndex == UISOBJ_LINK) {
                        _ParseTransforms(pInfo, action, pScreen, pObj->nNode);
                    }
                }
            }
        }
    }
}

// Sends FncID (UISPLUGIN_DRAW) to the handlers of the screen file's static objects and then, if node
// idxControl is shown, to those of the objects in its shown layers and, through this function again, to every
// node they link to. The node's transform is in force and its colors are combined with the studio's
// meanwhile.
static void _ParseObjects(UISInfoT* pInfo, UISScreenT* pScreen, u32 idxControl, s32 FncID) {
    UISControlT* pControl;
    u32 idxLayer;
    UISLayerT* pLayer;
    u32 idxObj;
    UISObjT* pObj;
    UISColorVectorT oldMultiplerVector;
    UISColorVectorT oldAdditiveVector;
    UISColorVectorT* pCurMultiplerVector;
    UISColorVectorT* pCurAdditiveVector;

    // fake match: pScreen through s64 and back
    if (((UISScreenT*)(s64)(s32)pScreen)->pScrData != NULL) {
        pControl = &pScreen->pScrData->Controls[idxControl];
        for (idxObj = 0; idxObj < pScreen->pScrData->NumStaticObjects; idxObj++) {
            pObj = &pScreen->pScrData->StaticObjects[idxObj];
            if (pObj->PluginIndex < pInfo->NumPlugins) {
                UISPluginFncT* pfnHandler = pInfo->Plugins[pObj->PluginIndex].pFnc;
                if (pfnHandler != NULL) {
                    pfnHandler(pObj->pData != NULL ? (u8*)pScreen->pScrData + *pObj->pData
                                                           : NULL,
                               FncID, 0, NULL, NULL);
                }
            }
        }
        if (pControl->pControlInfo->IsVisible != 0) {
            oldMultiplerVector = *UISGetColorMultipler();
            // fake match: the pointer through s64 and back
            oldAdditiveVector = *(UISColorVectorT*)(s64)(s32)UISGetColorAdditive();
            pCurMultiplerVector = &pControl->pControlInfo->Transform.MultiplerFactor;
            pCurAdditiveVector = &pControl->pControlInfo->Transform.AdditiveFactor;
            UISSetColorMultipler(oldMultiplerVector.r * pCurMultiplerVector->r,
                                 oldMultiplerVector.g * pCurMultiplerVector->g,
                                 oldMultiplerVector.b * pCurMultiplerVector->b,
                                 oldMultiplerVector.a * pCurMultiplerVector->a);
            UISSetColorAdditive(oldAdditiveVector.r + pCurAdditiveVector->r,
                                oldAdditiveVector.g + pCurAdditiveVector->g,
                                oldAdditiveVector.b + pCurAdditiveVector->b,
                                oldAdditiveVector.a + pCurAdditiveVector->a);
            pInfo->pTransformFnc(UISTransformPush, &pControl->pControlInfo->Transform);
            for (idxLayer = 0; idxLayer < pControl->NumLayers; idxLayer++) {
                pLayer = pControl->Layers[idxLayer];
                if (pLayer->pLayerInfo->IsVisible != 0) {
                    for (idxObj = 0; idxObj < pLayer->NumObjs; idxObj++) {
                        pObj = &pLayer->Objs[idxObj];
                        if (pObj->PluginIndex == UISOBJ_LINK) {
                            _ParseObjects(pInfo, pScreen, pObj->nNode, FncID);
                        } else if (pObj->bInitialized != 0 && pObj->PluginIndex < pInfo->NumPlugins) {
                            UISPluginFncT* pfnHandler = pInfo->Plugins[pObj->PluginIndex].pFnc;
                            if (pfnHandler != NULL) {
                                pfnHandler((u8*)pScreen->pScrData + *pObj->pData, FncID, 0, NULL, NULL);
                            }
                        }
                    }
                }
            }
            UISSetColorMultipler(oldMultiplerVector.r, oldMultiplerVector.g, oldMultiplerVector.b,
                                 oldMultiplerVector.a);
            UISSetColorAdditive(oldAdditiveVector.r, oldAdditiveVector.g, oldAdditiveVector.b,
                                oldAdditiveVector.a);
            pInfo->pTransformFnc(UISTransformPop, &pControl->pControlInfo->Transform);
        }
    }
}

// Sends controller Channel's event EventID (Channel -1: no controller), with its arguments, to every node
// below node idxControl and then to the node itself. A node that is switched off or takes no messages gets
// only some of the studio's own events, and so do the nodes below it. When a linked node is switched on, this
// node's script for that node's event runs too. *bIsControlActive gets whether this node is switched on. No
// script returns UISPROCESS_HARDABORT, which would end the function at once.
static s32 _ParseMaps(UISInfoT* pInfo, UISScreenT* pScreen, UISStackInfoT* pStackInfo, u32 idxControl,
                      u32 Channel, u32 EventID, u32 nParam, s32* pParam, s8* bIsControlActive) {
    u32 nChannelLoop;
    u32 nChannelPost;
    u32 nChannelPre;
    UISControlT* pControl;
    s32 rVal;
    u32 idxMap;
    UISMapT* pMap;
    u8* pcEvent;
    s8 bLocalProcess;
    s32 nRet;

    rVal = 0;
    if (pScreen->pScrData == NULL || idxControl >= pScreen->pScrData->NumControls) return 0;
    nChannelPost = Channel;
    pControl = &pScreen->pScrData->Controls[idxControl];
    if ((pControl->pControlInfo->IsEnabled != 0 && pControl->pControlInfo->CanHandleMessages != 0) ||
        EventID == UISEVENT_IDLE || EventID == UISEVENT_SCREEN_PATCHED || EventID == UISEVENT_UPDATE ||
        EventID == UISEVENT_SCREEN_DEACTIVATE || EventID == UISEVENT_SCREEN_ACTIVATE ||
        EventID == UISEVENT_SCREEN_UNLOAD || EventID == UISEVENT_SCREEN_LOAD || EventID == UISEVENT_UNSENT) {
        // fake match: nChannelPre is Channel; the OR only fills a high word that is dropped
        nChannelPre = Channel | ((u64)Channel << 32);
        for (idxMap = 0; idxMap < pControl->NumMaps; idxMap++) {
            pMap = &pControl->Maps[idxMap];
            nChannelPost = Channel;  // fake match: set again to the same value
            // fake match: nChannelLoop is Channel too, through two more such ORs
            nChannelLoop = nChannelPre | ((u64)idxMap << 32);
            nChannelLoop = nChannelLoop | ((u64)idxMap << 32);
            if (pMap->EventID == UISMAP_LINK) {
                bLocalProcess = 0;
                rVal = _ParseMaps(pInfo, pScreen, pStackInfo, pMap->nNode, Channel, EventID, nParam, pParam,
                                  &bLocalProcess);
                if (bLocalProcess == 1) {
                    pcEvent = UISFindSubControlEventPC(pControl, (u16)pMap->nNode, EventID);
                    if (pcEvent != NULL) {
                        nRet = UISExecuteFnc(pInfo, pScreen, pControl->pControlInfo, pStackInfo, pcEvent,
                                             nParam, pParam, 0, NULL, 1, nChannelLoop, NULL);
                        // fake match: nRet unchanged, through u64 and u32
                        nRet = (s64)((u64)(u32)nRet << 32) >> 32;
                        nRet = (u32)nRet;
                        if (nRet == UISPROCESS_HARDABORT) return nRet;
                    }
                }
            }
        }
        UISProcessThreadAction(pInfo, 1);
        pcEvent = UISFindEventPC(pControl, EventID);
        // Only a script sends these two this way; they go only to the node whose info is their third
        // argument.
        if ((EventID == UISEVENT_CONTROL_ACTIVATE || EventID == UISEVENT_CONTROL_DEACTIVATE)
            && pControl->pControlInfo != (UISControlInfoT*)pParam[2]) {
            pcEvent = NULL;
        }
        // fake match: rVal unchanged; the OR only keeps Channel in use up to here
        rVal = rVal | ((u64)Channel << 32);
        if (pcEvent != NULL) {
            rVal = UISExecuteFnc(pInfo, pScreen, pControl->pControlInfo, pStackInfo, pcEvent, nParam, pParam,
                                 0, NULL, 1, nChannelPost, NULL);
        }
        if (rVal == UISPROCESS_HARDABORT) return rVal;
    }
    *bIsControlActive = pControl->pControlInfo->IsEnabled;
    return rVal;
}

// Runs the rate functions for MSElapsed ms, a step every MSRate ms. A step runs the function's script, if it
// has one, and, if it drives a float, adds fStepValue to the float, times what the script returned (1 when
// that is negative). At fEndValue the function is finished: its end script runs or, without one, the script
// the screen's first node has for UISEVENT_RATEFNC_DONE.
static void _ParseRateFncs(UISInfoT* pInfo, u32 MSElapsed) {
    u32 nMSCopy;
    u32 numRateFncs;
    s32* pArg1;
    s32* pArg2;
    UISRateFncT* pRateFnc;
    u32 idxRateFnc;
    UISScreenT* pScreen;
    UISStackInfoT* pStackInfo;
    s32 iElapse;
    u32 nParam;
    u8* pEndRateFncPC;
    f32 fAcel;
    f32* pfModVal;
    f32 toTarg;
    f32 newVal;
    UISParamT ReturnParam;
    s32 RateParams[3];

    // fake match: nMSCopy is MSElapsed; the three ORs only fill a high word that is dropped
    nMSCopy = MSElapsed | ((u64)MSElapsed << 32);
    nMSCopy = nMSCopy | ((u64)nMSCopy << 32);
    nMSCopy = nMSCopy | ((u64)nMSCopy << 32);
    UISRemoveUnNessaryRateFncs(pInfo);
    pStackInfo = &pInfo->RateStack;
    pInfo->CriticalRegions |= UISINFO_RUNNING_RATEFNCS;
    numRateFncs = pInfo->NumRateFncs;
    for (idxRateFnc = 0; idxRateFnc < numRateFncs; idxRateFnc++) {
        pRateFnc = &pInfo->RateFncs[idxRateFnc];
        if (pRateFnc->State != UISRATE_ACTIVE) continue;
        pScreen = pRateFnc->pScreen;
        if (pRateFnc->MSRate == 0) continue;
        // fake match: both arms are the same, and MSRate is not 0 here
        if (pRateFnc->MSRate) {
            pArg1 = &RateParams[1];
            pArg2 = &RateParams[2];
        } else {
            pArg1 = &RateParams[1];
            pArg2 = &RateParams[2];
        }
        pRateFnc->MSCount += nMSCopy;
        iElapse = pRateFnc->MSCount - pRateFnc->MSLastCount;
        while (iElapse >= (s32)pRateFnc->MSRate) {
            iElapse -= pRateFnc->MSRate;
            pRateFnc->MSLastCount += pRateFnc->MSRate;
            if (pRateFnc->pFnc != NULL) {
                if (pRateFnc->State != UISRATE_ACTIVE) break;
                ReturnParam.fValue = 1.0f;
                RateParams[0] = pRateFnc->RateFncID;
                *pArg1 = pRateFnc->MSLastCount;
                if (pRateFnc->AnimationData.iType == UIS_ACTION_NONE) {
                    nParam = 3;
                    *pArg2 = pRateFnc->MSRate;
                } else {
                    nParam = 2;
                }
                UISExecuteFnc(pInfo, pScreen, pRateFnc->pControlInfo, pStackInfo, pRateFnc->pFnc, nParam,
                              RateParams, 0, NULL, 0, -1, &ReturnParam.iValue);
                fAcel = ReturnParam.fValue;
            } else {
                fAcel = 1.0f;
            }
            if (pRateFnc->AnimationData.iType != UIS_ACTION_NONE) {
                pfModVal = UISGetActionPtrValue(pRateFnc->AnimationData.iType,
                                                pRateFnc->AnimationData.pSubControlInfo);
                // fake match: pfModVal unchanged, through s64
                pfModVal = (f32*)(u32)(((s64)(u32)pfModVal << 32) >> 32);
                toTarg = pRateFnc->AnimationData.fStepValue;
                if (fAcel < 0.0f) {
                    fAcel = 1.0f;
                }
                newVal = toTarg * fAcel + *pfModVal;
                if ((toTarg > 0.0f && newVal < pRateFnc->AnimationData.fEndValue)
                    || (toTarg < 0.0f && newVal > pRateFnc->AnimationData.fEndValue)) {
                    *pfModVal = newVal;
                } else {
                    *pfModVal = pRateFnc->AnimationData.fEndValue;
                    pRateFnc->State = UISRATE_UNLOAD;
                    if (pRateFnc->AnimationData.pEndFnc != NULL) {
                        RateParams[0] = pRateFnc->RateFncID;
                        UISExecuteFnc(pInfo, pScreen, pRateFnc->pControlInfo, pStackInfo,
                                      pRateFnc->AnimationData.pEndFnc, 1, RateParams, 0, NULL, 0, -1, NULL);
                    } else {
                        pEndRateFncPC = UISFindEventPC(pScreen->pScrData->Controls, UISEVENT_RATEFNC_DONE);
                        if (pEndRateFncPC != NULL) {
                            RateParams[0] = pRateFnc->RateFncID;
                            UISExecuteFnc(pInfo, pScreen, pRateFnc->pControlInfo, pStackInfo, pEndRateFncPC,
                                          1, RateParams, 0, NULL, 0, -1, NULL);
                        }
                    }
                }
            }
        }
    }
    pInfo->CriticalRegions &= ~UISINFO_RUNNING_RATEFNCS;
    UISRemoveUnNessaryRateFncs(pInfo);
}

// The pointer for a screen file's pointer field that still holds an offset from the file's start.
static inline void* UISScrData_GetPointer(UISScrDataT* pScrData, void* pOffset) {
    return (u8*)pScrData + (u32)pOffset;
}

// Turns the offsets in a screen file into pointers, once: afterwards Controls is a pointer past the file's
// start. A word that StringPatchTable names gets the address of the Strings entry whose index it holds, or 0
// when there is no such entry. Returns 1, or -1 when the file had been patched before.
// fake match: Controls is stepped by a byte offset, and nBase1 to nBase6 are all the file's address, through
// ORs with itself and 64-bit casts.
static s32 PatchScrData(UISScrDataT* pNewBase) {
    u32 nOffset;
    u32 nBase1;
    u32 idxControl;
    UISControlT* pControl;
    u32 idxLayer;
    UISLayerT* pLayer;
    u32 idxObj;
    UISObjT* pObj;
    u32 idxMap;
    UISMapT* pMap;
    u32 idxStr;
    u32 idxPatch;
    u32 nBase4;
    long nBase5;
    int nBase6;
    u32 nBase2;
    int nBase3;

    if ((u8*)pNewBase->Controls < (u8*)pNewBase) {
        pNewBase->Controls = (UISControlT*)UISScrData_GetPointer(pNewBase, pNewBase->Controls);
        nBase1 = (u32)pNewBase;
        for (idxControl = 0, nOffset = 0; idxControl < pNewBase->NumControls;
             nOffset += sizeof(UISControlT), idxControl++) {
            pControl = (UISControlT*)((u8*)pNewBase->Controls + nOffset);
            nBase2 = (int)(s64)nBase1 | nBase1;
            nBase3 = (int)(s64)nBase1;
            pControl->pControlInfo = (UISControlInfoT*)(nBase1 + (u32)pControl->pControlInfo);
            pControl->Layers = (UISLayerT**)(nBase1 + (u32)pControl->Layers);
            idxLayer = pControl->NumLayers;
            while (idxLayer-- != 0) {
                pControl->Layers[idxLayer] = (UISLayerT*)(nBase1 + (u32)pControl->Layers[idxLayer]);
                pLayer = pControl->Layers[idxLayer];
                pLayer->pLayerInfo = (UISLayerInfoT*)(nBase1 + (u32)pLayer->pLayerInfo);
                pLayer->Objs = (UISObjT*)(nBase1 + (u32)pLayer->Objs);
                idxObj = pLayer->NumObjs;
                while (idxObj-- != 0) {
                    pObj = &pLayer->Objs[idxObj];
                    if (pObj->PluginIndex != UISOBJ_LINK) {
                        pObj->bInitialized = 0;
                        pObj->pData = (u32*)(nBase2 + (u32)pObj->pData);
                    }
                }
            }
            pControl->Maps = (UISMapT*)(nBase1 + (u32)pControl->Maps);
            idxMap = pControl->NumMaps;
            while (idxMap-- != 0) {
                pMap = &pControl->Maps[idxMap];
                if (pMap->EventID != UISMAP_LINK) {
                    pMap->pFnc = (u8*)(nBase3 + (u32)pMap->pFnc);
                }
            }
        }
        nBase4 = (u32)pNewBase;
        pNewBase->Strings = (UISStringT*)UISScrData_GetPointer(pNewBase, pNewBase->Strings);
        idxStr = pNewBase->NumStrings;
        while (idxStr-- != 0) {
            pNewBase->Strings[idxStr].ptr =
                (void*)((nBase4 | (u32)pNewBase) + (u32)pNewBase->Strings[idxStr].ptr);
        }
        nBase5 = (long)pNewBase;
        pNewBase->StringPatchTable = (u32*)UISScrData_GetPointer(pNewBase, pNewBase->StringPatchTable);
        idxPatch = pNewBase->NumPatchStrings;
        while (idxPatch-- != 0) {
            UISStringT** patchAddr = (UISStringT**)((u8*)(nBase5 | (long)pNewBase)
                                                     + pNewBase->StringPatchTable[idxPatch]);
            if ((u32)*patchAddr < pNewBase->NumStrings) {
                *patchAddr = &pNewBase->Strings[(u32)*patchAddr];
            } else {
                *patchAddr = NULL;
            }
        }
        nBase6 = (int)pNewBase;
        pNewBase->StaticObjects = (UISObjT*)UISScrData_GetPointer(pNewBase, pNewBase->StaticObjects);
        idxControl = pNewBase->NumStaticObjects;
        while (idxControl-- != 0) {
            if (pNewBase->StaticObjects[idxControl].pData != NULL) {
                pNewBase->StaticObjects[idxControl].pData =
                    (u32*)((nBase6 | (int)pNewBase) + (u32)pNewBase->StaticObjects[idxControl].pData);
            }
        }
        return 1;
    }
    return -1;
}

// The size of the block UISInit sets up, for the given table sizes. The one screen more is the global
// script's.
// fake match: a 64-bit product for the screen table's size.
u32 UISGetMemSize(u32 MaxScreens, u32 MaxPlugins, u32 MaxRateFncs, u32 MaxModals, u32 StackSize,
                  u32 RateStackSize) {
    return sizeof(UISInfoT) + (u32)((MaxScreens + 1) * (s64)sizeof(UISScreenT)) +
           MaxPlugins * sizeof(UISPluginT) + MaxRateFncs * sizeof(UISRateFncT) +
           MaxModals * sizeof(UISModalStackT) + (RateStackSize + StackSize) * sizeof(s32);
}

// Sets the studio up in the block at pInfo (UISGetMemSize bytes): the UISInfoT, then the tables, the global
// script's screen and the two stacks. The registered functions start as NULL, the error callback too.
// fake match: optimization level 2 for this function only, copies of four parameters, three 64-bit products.
#pragma optimization_level 2
void UISInit(UISInfoT* pInfo, u32 MaxScreens, u32 MaxPlugins, u32 MaxRateFncs, u32 MaxModals, u32 StackSize,
             u32 RateStackSize, u32 MSPerTick) {
    u32 Offset;
    u32 nScreens = MaxScreens;
    u32 nPlugins = MaxPlugins;
    u32 nRateFncs = MaxRateFncs;
    u32 nModalRecords = MaxModals;

    Offset = sizeof(UISInfoT) + (u32)(nScreens * (u64)sizeof(UISScreenT));
    pInfo->InfoID = UIS_MAGIC;
    pInfo->CriticalRegions = 0;
    pInfo->bShuttingDown = 0;
    pInfo->MaxScreens = nScreens;
    pInfo->NumScreens = 0;
    pInfo->Screens = (UISScreenT*)(pInfo + 1);
    pInfo->MaxPlugins = nPlugins;
    pInfo->NumPlugins = 0;
    pInfo->Plugins = (UISPluginT*)((u8*)pInfo + Offset);
    Offset += nPlugins * sizeof(UISPluginT);
    pInfo->MaxRateFncs = nRateFncs;
    pInfo->NumRateFncs = 0;
    pInfo->RateFncs = (UISRateFncT*)((u8*)pInfo + Offset);
    Offset += (u32)(nRateFncs * (u64)sizeof(UISRateFncT));
    pInfo->MaxModals = nModalRecords;
    pInfo->NumModals = 0;
    pInfo->ModalStack = (UISModalStackT*)((u8*)pInfo + Offset);
    Offset += (u32)(nModalRecords * (u64)sizeof(UISModalStackT));
    pInfo->pGlobalScript = (UISScreenT*)((u8*)pInfo + Offset);
    Offset += sizeof(UISScreenT);
    pInfo->pGlobalScript->bWaitingToBeUnloaded = 0;
    pInfo->pGlobalScript->ControllerDisable = UISSCREEN_ALL_CONTROLLERS;
    pInfo->pGlobalScript->GroupID = UISSCREEN_NONE;
    pInfo->pGlobalScript->ScreenID = UISSCREEN_NONE;
    pInfo->pGlobalScript->ParentGroupID = UISSCREEN_NONE;
    pInfo->pGlobalScript->ParentScreenID = UISSCREEN_NONE;
    pInfo->pGlobalScript->pScrData = NULL;
    pInfo->EventStack.pStackStart = pInfo->EventStack.pStackCurrent = pInfo->EventStack.pStack =
        (s32*)((u8*)pInfo + Offset);
    pInfo->EventStack.pStackEnd = pInfo->EventStack.pStackCurrent + StackSize;
    pInfo->ThreadInfo.pBeginParams = pInfo->EventStack.pStackEnd - 1;
    pInfo->ThreadInfo.pCurrentParams = pInfo->EventStack.pStackEnd - 1;
    pInfo->ThreadInfo.ppEndParams = &pInfo->EventStack.pStackCurrent;
    Offset += StackSize * sizeof(s32);
    pInfo->RateStack.pStackStart = pInfo->RateStack.pStackCurrent = pInfo->RateStack.pStack =
        (s32*)((u8*)pInfo + Offset);
    pInfo->RateStack.pStackEnd = pInfo->RateStack.pStackCurrent + RateStackSize;
    pInfo->MSPerTick = MSPerTick;
    pInfo->ActiveScreenIdx = -1;
    pInfo->pMessageFnc = NULL;
    pInfo->pShutdownScreenFnc = NULL;
    pInfo->pTransformFnc = NULL;
    pInfo->pLocalizeFnc = NULL;
    pInfo->pLoadFnc = NULL;
    pInfo->pUnloadFnc = NULL;
    pInfo->pScreenActivatedFnc = NULL;
    pInfo->pScreenDrawDebugFnc = NULL;
    RuntimeErrorFnc = NULL;
}
#pragma optimization_level reset

// Unloads every screen, the last one in the table first, and marks the studio as no longer set up. Meanwhile
// no screen is activated.
void UISShutdown(UISInfoT* pInfo) {
    s32 idxScreen;
    UISScreenT* pScreen;
    s32 iValue;
    UISThreadGroupInfoT ThreadInfo;
    u16 nGroup;
    u16 nScreen;

    pInfo->bShuttingDown = 1;
    for (idxScreen = pInfo->NumScreens - 1; idxScreen >= 0; idxScreen--) {
        pScreen = &pInfo->Screens[idxScreen];
        nScreen = pScreen->ScreenID;
        nGroup = pScreen->GroupID;
        iValue = 0;
        ThreadInfo.ScreenInfo.GroupID = nGroup;
        ThreadInfo.ScreenInfo.ScreenID = nScreen;
        UISAddThreadAction(nGroup, nScreen, pInfo, UISThreadAction_Unload, &ThreadInfo, 1, &iValue);
        UISProcessThreadAction(pInfo, 0);
    }
    pInfo->InfoID = 0;
    pInfo->bShuttingDown = 0;
}

void UISRegisterMessageFnc(UISInfoT* pInfo, UISMessageFncT* pMessageFnc) {
    pInfo->pMessageFnc = pMessageFnc;
}

void UISRegisterScreenDrawDebugFnc(UISInfoT* pInfo, UISScreenDrawDebugFncT* pScreenDrawDebugFnc) {
    pInfo->pScreenDrawDebugFnc = pScreenDrawDebugFnc;
}

void UISRegisterResourceFncs(UISInfoT* pInfo, UISResLoadFncT* pLoadFnc, UISResUnloadFncT* pUnloadFnc) {
    pInfo->pLoadFnc = pLoadFnc;
    pInfo->pUnloadFnc = pUnloadFnc;
}

void UISRegisterTransformFncs(UISInfoT* pInfo, UISTransformFncT* pTransformFnc) {
    pInfo->pTransformFnc = pTransformFnc;
}

void UISRegisterPluginFnc(UISInfoT* pInfo, u32 PluginIndex, UISPluginFncT* pPluginFnc) {
    UISPluginT* pPlugin;

    pPlugin = &pInfo->Plugins[PluginIndex];
    pPlugin->pFnc = pPluginFnc;
    pInfo->NumPlugins++;
}

// Restarts a screen that is already loaded: ends its rate functions, switches its first node on and sends
// it UISEVENT_SCREEN_LOAD with the arguments. Returns 0: nothing was loaded.
static inline s32 _UISInternalReInitScreen(UISInfoT* pInfo, u16 GroupID, u16 ScreenID, u8 nParams,
                                           s32* pParams) {
    UISScreenT* pScreen;
    u32 idx;
    u32 numRateFncs;
    s8 bProcess;

    idx = UISFindScreen(pInfo, GroupID, ScreenID);
    pScreen = &pInfo->Screens[idx];
    UISRemoveUnNessaryRateFncs(pInfo);
    pInfo->CriticalRegions |= UISINFO_RUNNING_RATEFNCS;
    numRateFncs = pInfo->NumRateFncs;
    for (idx = 0; idx < numRateFncs; idx++) {
        if (pInfo->RateFncs[idx].pScreen == pScreen) {
            pInfo->RateFncs[idx].State = UISRATE_UNLOAD;
        }
    }
    pInfo->CriticalRegions &= ~UISINFO_RUNNING_RATEFNCS;
    UISRemoveUnNessaryRateFncs(pInfo);
    pScreen->pScrData->Controls[0].pControlInfo->IsEnabled = 1;
    bProcess = 0;
    if (nParams == UISLOAD_COUNT_IN_PARAMS) {
        nParams = pParams[UISLOAD_COUNT_PARAM];
    }
    pInfo->CriticalRegions |= UISINFO_SENDING_EVENT;
    _ParseMaps(pInfo, pScreen, &pInfo->EventStack, 0, -1, UISEVENT_SCREEN_LOAD, nParams, pParams, &bProcess);
    pInfo->CriticalRegions &= ~UISINFO_SENDING_EVENT;
    return 0;
}

// Loads a screen at the end of the table, with ParentGroupID and ParentScreenID as the screen to go back to
// when it is unloaded. The load callback gives its file, which is patched on its first load; then the objects
// are set up, the first node is switched on and gets UISEVENT_SCREEN_PATCHED, and after the transforms
// UISEVENT_SCREEN_LOAD with the arguments. A loaded screen is started again instead. Returns whether a screen
// was loaded.
s32 UISInternalLoadScreen(UISInfoT* pInfo, u16 GroupID, u16 ScreenID, u16 ParentGroupID, u16 ParentScreenID,
                          u8 nParams, s32* pParams) {
    u32 idxScreen;
    UISScrDataT* pLoadScreen;
    UISScreenT* pScreen;
    s32 bNotLoaded;
    s8 bProcess;

    // fake match: NumScreens and idxScreen go through s64 and back, here and below
    idxScreen = UISFindScreen(pInfo, GroupID, ScreenID);
    if (idxScreen < (u32)(s64)(s32)pInfo->NumScreens) {
        return _UISInternalReInitScreen(pInfo, GroupID, ScreenID, nParams, pParams);
    }
    pLoadScreen = pInfo->pLoadFnc(GroupID, ScreenID);
    if (pLoadScreen == NULL) return 0;
    pInfo->NumScreens = (s64)(s32)(pInfo->NumScreens + 1);
    pScreen = &pInfo->Screens[(s64)(s32)idxScreen];
    pScreen->GroupID = GroupID;
    pScreen->ScreenID = ScreenID;
    pScreen->ParentGroupID = ParentGroupID;
    pScreen->ParentScreenID = ParentScreenID;
    pScreen->ControllerDisable = 0;
    pScreen->bWaitingToBeUnloaded = 0;
    pScreen->pScrData = pLoadScreen;
    bNotLoaded = PatchScrData(pScreen->pScrData);
    bNotLoaded = ((s64)bNotLoaded << 32) >> 32;  // fake match: bNotLoaded unchanged
    _ParseInitialize(pInfo, pScreen, 0, UISPLUGIN_INITIALIZE);
    pScreen->pScrData->Controls[0].pControlInfo->IsEnabled = 1;
    if (bNotLoaded) {
        bProcess = 0;
        pInfo->CriticalRegions |= UISINFO_SENDING_EVENT;
        _ParseMaps(pInfo, pScreen, &pInfo->EventStack, 0, -1, UISEVENT_SCREEN_PATCHED, 0, NULL, &bProcess);
        pInfo->CriticalRegions &= ~UISINFO_SENDING_EVENT;
    }
    _ParseTransforms(pInfo, UISTransformInit, pScreen, 0);
    bProcess = 0;
    if (nParams == UISLOAD_COUNT_IN_PARAMS) {
        nParams = pParams[UISLOAD_COUNT_PARAM];
    }
    pInfo->CriticalRegions |= UISINFO_SENDING_EVENT;
    _ParseMaps(pInfo, pScreen, &pInfo->EventStack, 0, -1, UISEVENT_SCREEN_LOAD, nParams, pParams, &bProcess);
    pInfo->CriticalRegions &= ~UISINFO_SENDING_EVENT;
    return 1;
}

// Loads a screen. In this game that is only the UI's first screen, with no other screen loaded and bModal 0:
// the parts for a current screen, a loaded one and a modal one never run. Returns whether a screen was
// loaded.
static s32 _UISInternalLoad(UISInfoT* pInfo, u16 GroupID, u16 ScreenID, u8 bModal, u8 nParams, s32* pParams) {
    s16 iActiveGroup;
    UISModalStackT* pModal;
    s16 iActiveScreen;
    UISScreenT* pScreen;
    s32 rVal;
    u32 bScreenLoaded;
    u32 idxModal;
    u16 idxScreen;
    s32* pArgs;

    // fake match: pArgs is pParams, through u64
    pArgs = (s32*)(u32)((u64)((u64)(u32)pParams << 32) >> 32);
    idxModal = 0;
    if (pInfo->NumScreens == 0 || pInfo->ActiveScreenIdx == -1) {
        iActiveGroup = UISSCREEN_NONE;
        iActiveScreen = UISSCREEN_NONE;
    } else {
        iActiveGroup = pInfo->Screens[pInfo->ActiveScreenIdx].GroupID;
        iActiveScreen = pInfo->Screens[pInfo->ActiveScreenIdx].ScreenID;
    }
    bScreenLoaded = UISFindScreen(pInfo, GroupID, ScreenID) < pInfo->NumScreens;
    if (bScreenLoaded == 1) {
        return _UISInternalReInitScreen(pInfo, GroupID, ScreenID, nParams, pArgs);
    }
    if (pInfo->NumModals != 0 && !bScreenLoaded) {
        bModal = 1;
    }
    if (bModal) {
        idxModal = pInfo->NumModals;
        pModal = &pInfo->ModalStack[idxModal];
        memset(pModal, 0, sizeof(UISModalStackT));
        pModal->GroupID = GroupID;
        pModal->ScreenID = ScreenID;
        pInfo->NumModals++;
    }
    rVal = UISInternalLoadScreen(pInfo, GroupID, ScreenID, iActiveGroup, iActiveScreen, nParams, pArgs);
    if (bModal) {
        idxScreen = UISFindScreen(pInfo, GroupID, ScreenID);
        if (idxScreen < (s32)pInfo->NumScreens) {
            pModal = &pInfo->ModalStack[idxModal];
            pScreen = &pInfo->Screens[idxScreen];
            pModal->pControlInfo = pScreen->pScrData->Controls[0].pControlInfo;
            idxScreen = UISFindScreen(pInfo, iActiveGroup, iActiveScreen);
            if (idxScreen < (s32)pInfo->NumScreens) {
                pModal->pScreen = &pInfo->Screens[idxScreen];
            }
        } else {
            pInfo->NumModals--;
        }
    }
    return rVal;
}

// Sets the file of the global script, whose scripts every screen's scripts can call, and patches it. Returns
// whether there is one.
u8 UISSetGlobalScript(UISInfoT* pInfo, UISScrDataT* pGlobalScriptData) {
    u8 bLoaded;

    bLoaded = 0;
    if (pGlobalScriptData != NULL) {
        if (pGlobalScriptData != pInfo->pGlobalScript->pScrData) {
            bLoaded = PatchScrData(pGlobalScriptData);
            if (!bLoaded) {
                pGlobalScriptData = NULL;
            }
        } else {
            bLoaded = 1;
        }
    }
    pInfo->pGlobalScript->pScrData = pGlobalScriptData;
    return bLoaded;
}

// Loads a screen. The game calls it only for the UI's first screen, as the UI opens, when no event is being
// sent: the load is never queued. Returns whether a screen was loaded.
// fake match: optimization level 2 for this function only, and copies of GroupID and ScreenID.
#pragma optimization_level 2
s32 UISLoadScreen(UISInfoT* pInfo, u16 GroupID, u16 ScreenID, u8 nParams, s32* pParams) {
    UISThreadGroupInfoT ThreadInfo;
    u16 nGroup;
    u16 nScreen;

    nGroup = GroupID;
    nScreen = ScreenID;
    if (pInfo->CriticalRegions & UISINFO_SENDING_EVENT) {
        ThreadInfo.ScreenInfo.GroupID = nGroup;
        ThreadInfo.ScreenInfo.ScreenID = nScreen;
        ThreadInfo.ScreenInfo.ParentGroupID = UISSCREEN_NONE;
        ThreadInfo.ScreenInfo.ParentScreenID = UISSCREEN_NONE;
        UISAddThreadAction(nGroup, nScreen, pInfo, UISThreadAction_Load, &ThreadInfo, nParams, pParams);
    } else {
        return _UISInternalLoad(pInfo, nGroup, nScreen, 0, nParams, pParams);
    }
    return 1;
}
#pragma optimization_level reset

// Called before a screen is unloaded. If the last ModalStack record is the screen's, it is dropped: the
// screen it holds is current again, and the script that waited there runs on with iRetVal as the answer.
// Otherwise returns 0 when an older record names the screen or any record holds it: it must stay loaded for
// now.
static u8 UISInternalUnloadModal(UISInfoT* pInfo, u16 GroupID, u16 ScreenID, s32 iRetVal) {
    s32 nModals;
    UISModalStackT* pModalStack;
    UISStackInfoT* pStackInfo;
    s32* pStackBase;

    nModals = pInfo->NumModals;
    if (nModals > 0) {
        pModalStack = &pInfo->ModalStack[nModals - 1];
        if (pModalStack->ScreenID == ScreenID && pModalStack->GroupID == GroupID) {
            // fake match: nModals - 1 goes through s64
            pInfo->NumModals = (s64)(nModals - 1);
            if (pModalStack->pScreen != NULL) {
                pInfo->ActiveScreenIdx = UISFindScreen(pInfo, pModalStack->pScreen->GroupID,
                                                       pModalStack->pScreen->ScreenID);
            } else {
                pInfo->ActiveScreenIdx = -1;
                return 1;
            }
            if (pInfo->ActiveScreenIdx < pInfo->NumScreens) {
                pStackBase = pModalStack->pRestoreStack;
                if (pStackBase != NULL) {
                    pStackInfo = pModalStack->pRestoreState;
                    *pStackInfo = pModalStack->StackState;
                    pStackInfo->pStack[-1] = iRetVal;
                    if (UISStackProcess(pInfo, pModalStack->pRestoreStack, pStackInfo, pModalStack->pScreen,
                                        pModalStack->pControlInfo) != UISPROCESS_DOMODAL) {
                        pStackInfo->pStack = pStackBase;
                    }
                }
            }
        } else {
            while (nModals-- != 0) {
                pModalStack = &pInfo->ModalStack[nModals];
                if (pModalStack->ScreenID == ScreenID && pModalStack->GroupID == GroupID) return 0;
                if (pModalStack->pScreen != NULL && pModalStack->pScreen->ScreenID == ScreenID
                    && pModalStack->pScreen->GroupID == GroupID) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

// Unloads a screen, unless UISInternalUnloadModal says it must stay (the result is then 0). Screens that
// would go back to it now go back to its own parent. It gets UISEVENT_SCREEN_UNLOAD, the hints queued under
// it are sent, its objects, transforms and rate functions are closed down, the unload callback gets its file
// and the table closes up. With no current screen left, its parent, or else the last screen, is the next one.
u8 UISInternalUnloadScreen(UISInfoT* pInfo, u16 GroupID, u16 ScreenID, s32 iRetVal) {
    UISScreenT* pScreen;
    UISScreenT* pBeforeScreen;
    UISScreenT* pAfterScreen;
    UISScreenT* pOther;
    u32 idxScreen;
    u16 idxParentScreenID;
    u16 idxParentGroupID;
    u32 idx;
    UISThreadGroupInfoT ThreadInfo;
    s8 bProcess;
    u32 nRateFnc;

    idxScreen = UISFindScreen(pInfo, GroupID, ScreenID);
    if (idxScreen < pInfo->NumScreens) {
        pScreen = &pInfo->Screens[idxScreen];
        idxParentGroupID = pScreen->ParentGroupID;
        idxParentScreenID = pScreen->ParentScreenID;
        if (!UISInternalUnloadModal(pInfo, GroupID, ScreenID, iRetVal)) return 0;
        if (idxScreen == pInfo->ActiveScreenIdx) {
            pInfo->ActiveScreenIdx = -1;
        }
        for (idx = 0; idx < pInfo->NumScreens; idx++) {
            pOther = &pInfo->Screens[idx];
            if (pOther->ParentGroupID == GroupID && pOther->ParentScreenID == ScreenID) {
                pOther->ParentGroupID = idxParentGroupID;
                pOther->ParentScreenID = idxParentScreenID;
            }
        }
        bProcess = 0;
        pInfo->CriticalRegions |= UISINFO_SENDING_EVENT;
        _ParseMaps(pInfo, pScreen, &pInfo->EventStack, 0, -1, UISEVENT_SCREEN_UNLOAD, 0, NULL, &bProcess);
        pInfo->CriticalRegions &= ~UISINFO_SENDING_EVENT;
        UISThreadProcessHints(pInfo, GroupID, ScreenID);
        _ParseInitialize(pInfo, pScreen, 0, UISPLUGIN_SHUTDOWN);
        _ParseTransforms(pInfo, UISTransformShutdown, pScreen, 0);
        nRateFnc = pInfo->NumRateFncs;
        while (nRateFnc-- != 0) {
            if (pInfo->RateFncs[nRateFnc].pScreen == pScreen) {
                pInfo->RateFncs[nRateFnc].State = UISRATE_UNLOAD;
            }
        }
        UISRemoveUnNessaryRateFncs(pInfo);
        pInfo->pUnloadFnc(pScreen->GroupID, pScreen->ScreenID, pScreen->pScrData);
        pScreen->pScrData = NULL;
        pInfo->NumScreens--;
        for (; idxScreen < pInfo->NumScreens; idxScreen++) {
            pBeforeScreen = &pInfo->Screens[idxScreen];
            pAfterScreen = &pInfo->Screens[idxScreen + 1];
            memmove(pBeforeScreen, pAfterScreen, sizeof(UISScreenT));
            idx = pInfo->NumModals;
            while (idx-- != 0) {
                if (pInfo->ModalStack[idx].pScreen == pAfterScreen) {
                    pInfo->ModalStack[idx].pScreen = pBeforeScreen;
                }
            }
            idx = pInfo->MaxRateFncs;
            while (idx-- != 0) {
                if (pInfo->RateFncs[idx].pScreen == pAfterScreen) {
                    pInfo->RateFncs[idx].pScreen = pBeforeScreen;
                }
            }
            if (idxScreen + 1 == pInfo->ActiveScreenIdx) {
                pInfo->ActiveScreenIdx = idxScreen;
            }
        }
        if (pInfo->ActiveScreenIdx == -1) {
            if (pInfo->NumScreens != 0) {
                pInfo->ActiveScreenIdx = UISFindScreen(pInfo, idxParentGroupID, idxParentScreenID);
                if (pInfo->ActiveScreenIdx < pInfo->NumScreens) {
                    pScreen = &pInfo->Screens[pInfo->ActiveScreenIdx];
                } else {
                    pInfo->ActiveScreenIdx = pInfo->NumScreens - 1;
                    pScreen = &pInfo->Screens[pInfo->ActiveScreenIdx];
                }
                if (pScreen != NULL) {
                    ThreadInfo.ScreenInfo.GroupID = pScreen->GroupID;
                    ThreadInfo.ScreenInfo.ScreenID = pScreen->ScreenID;
                    UISAddThreadAction(ThreadInfo.ScreenInfo.GroupID, ThreadInfo.ScreenInfo.ScreenID, pInfo,
                                       UISThreadAction_ScreenActivate, &ThreadInfo, 0, NULL);
                }
            } else {
                pInfo->ActiveScreenIdx = -1;
            }
        }
    }
    return 1;
}

// Queues a screen to become the current one and runs the queue. The game calls it only for the UI's first
// screen, as the UI opens, when no event is being sent.
// fake match: optimization level 1 for this function only.
#pragma optimization_level 1
void UISSetScreenActive(UISInfoT* pInfo, u16 GroupID, u16 ScreenID) {
    UISThreadGroupInfoT ThreadInfo;

    ThreadInfo.ScreenInfo.GroupID = GroupID;
    ThreadInfo.ScreenInfo.ScreenID = ScreenID;
    UISAddThreadAction(GroupID, ScreenID, pInfo, UISThreadAction_ScreenActivate, &ThreadInfo, 0, NULL);
    if (!(pInfo->CriticalRegions & UISINFO_SENDING_EVENT)) {
        UISProcessThreadAction(pInfo, 0);
    }
}
#pragma optimization_level reset

// Gives the current screen's group and screen IDs, UISSCREEN_NONE when there is no current screen.
void UISGetActiveScreen(UISInfoT* pInfo, u16* pGroupID, u16* pScreenID) {
    if (pGroupID != NULL) {
        *pGroupID = UISSCREEN_NONE;
        if (pInfo->ActiveScreenIdx != -1) {
            *pGroupID = pInfo->Screens[pInfo->ActiveScreenIdx].GroupID;
        }
    }
    if (pScreenID != NULL) {
        *pScreenID = UISSCREEN_NONE;
        if (pInfo->ActiveScreenIdx != -1) {
            *pScreenID = pInfo->Screens[pInfo->ActiveScreenIdx].ScreenID;
        }
    }
}

// Runs the queued actions, makes the last modal screen, if there is one, the current screen, then sends the
// current screen controller Channel's event Message, unless it ignores the controller (ControllerDisable).
// The game sends only button events, which are not negative, and never to all screens.
void UISProcessEvent(UISInfoT* pInfo, s32 Channel, s32 Message, u32 nParam, void* pParam, u8 AllScreens) {
    s32 idxModals;
    u32 idxScreen;
    u32 numScreens;
    UISScreenT* pScreen;
    s32 bDontProcessEvent;
    s8 bProcess;

    UISProcessThreadAction(pInfo, 0);
    idxModals = pInfo->NumModals - 1;
    if (idxModals >= 0) {
        pInfo->ActiveScreenIdx = UISFindScreen(pInfo, pInfo->ModalStack[idxModals].GroupID,
                                               pInfo->ModalStack[idxModals].ScreenID);
    }
    if (AllScreens) {
        numScreens = pInfo->NumScreens;
        idxScreen = 0;
    } else {
        idxScreen = pInfo->ActiveScreenIdx;
        numScreens = idxScreen + 1;
        if (idxScreen == -1) return;
    }
    for (; idxScreen < numScreens; idxScreen++) {
        pScreen = &pInfo->Screens[idxScreen];
        bDontProcessEvent = pScreen->ControllerDisable & (1 << Channel);
        if ((bDontProcessEvent == 1 && Message < 0) || bDontProcessEvent == 0) {
            bProcess = 0;
            pInfo->CriticalRegions |= UISINFO_SENDING_EVENT;
            _ParseMaps(pInfo, pScreen, &pInfo->EventStack, 0, Channel, Message, nParam, pParam, &bProcess);
            pInfo->CriticalRegions &= ~UISINFO_SENDING_EVENT;
        }
    }
}

// Sends Message to the current screen, or to every screen with AllScreens, whether or not it ignores the
// controller. UISEVENT_UPDATE leaves out a screen that waits to be unloaded.
void UISProcessInternalEvents(UISInfoT* pInfo, UISStackInfoT* pStackInfo, int Channel, u32 Message,
                              u32 nParam, void* pParam, u8 AllScreens) {
    u32 idxScreen;
    u32 numScreens;
    UISScreenT* pScreen;
    s8 bProcess;

    // fake match: AllScreens goes through s8 and back
    if ((u8)(s32)(s8)AllScreens) {
        numScreens = pInfo->NumScreens;
        idxScreen = 0;
    } else {
        idxScreen = pInfo->ActiveScreenIdx;
        numScreens = idxScreen + 1;
        if (idxScreen == -1) return;
    }
    for (; idxScreen < numScreens; idxScreen++) {
        pScreen = &pInfo->Screens[idxScreen];
        if (Message != UISEVENT_UPDATE || pScreen->bWaitingToBeUnloaded != 1) {
            bProcess = 0;
            _ParseMaps(pInfo, pScreen, pStackInfo, 0, Channel, Message, nParam, pParam, &bProcess);
        }
    }
}

// Runs the rate functions for NumTicks ticks, then draws every screen in the table's order.
void UISDrawObjects(UISInfoT* pInfo, u32 NumTicks) {
    u32 ticks;
    u32 idxScreen;
    u32 numScreens;

    ticks = pInfo->MSPerTick * NumTicks;
    UISSetColorMultipler(1.0f, 1.0f, 1.0f, 1.0f);
    UISSetColorAdditive(0.0f, 0.0f, 0.0f, 0.0f);
    _ParseRateFncs(pInfo, ticks);
    numScreens = pInfo->NumScreens;
    for (idxScreen = 0; idxScreen < numScreens; idxScreen++) {
        _ParseObjects(pInfo, &pInfo->Screens[idxScreen], 0, UISPLUGIN_DRAW);
    }
}

// Runs the queued actions, then sends UISEVENT_IDLE to every screen, with NumTicks where other events have
// their controller.
void UISIdleProcess(UISInfoT* pInfo, u32 NumTicks) {
    s32 idxScreen;
    s32 numScreens;
    UISScreenT* pScreen;
    s8 bProcess;

    UISProcessThreadAction(pInfo, 0);
    numScreens = pInfo->NumScreens;
    for (idxScreen = 0; idxScreen < numScreens; idxScreen++) {
        pScreen = &pInfo->Screens[idxScreen];
        bProcess = 0;
        pInfo->CriticalRegions |= UISINFO_SENDING_EVENT;
        _ParseMaps(pInfo, pScreen, &pInfo->EventStack, 0, NumTicks, UISEVENT_IDLE, 0, NULL, &bProcess);
        pInfo->CriticalRegions &= ~UISINFO_SENDING_EVENT;
    }
}

// Switches the node with info pControlInfo on (bActivate 1) or off and runs its script for that, and the
// script of the node that has handlers for it. Before one is switched on, the first of its siblings that is
// on, itself included, is switched off. The scripts get iDir and the node's place in the list pTableEntry (-1
// without a list).
void UISInternalActivateControl(UISInfoT* pInfo, u8 bActivate, s32 iDir, UISControlInfoT* pControlInfo,
                                UISControlListT* pTableEntry, u16 ScreenID, u16 GroupID) {
    u32 idxControl;
    UISScreenT* pScreen;
    UISControlT* pParentControls;
    UISControlT* pTarget;
    s32 nSlot;
    u32 uInfo;
    u32 idxEvent;
    s32 nEvent;
    u32 idxScreen;
    UISControlInfoT* pOldEnabled;
    UISControlT* pControls;
    UISMapT* pMap;
    s32 idxMap;
    s32 nControl;
    void* pcEvent;
    u32 nControls;
    s32 aArgs[2];

    nSlot = -1;
    idxScreen = UISFindScreen(pInfo, GroupID, ScreenID);
    pTarget = NULL;
    if (idxScreen >= pInfo->NumScreens) {
        return;
    }
    pScreen = &pInfo->Screens[idxScreen];
    if (bActivate == 1) {
        nEvent = UISEVENT_CONTROL_ACTIVATE;
    } else {
        nEvent = UISEVENT_CONTROL_DEACTIVATE;
    }
    idxControl = pScreen->pScrData->NumControls;
    while (idxControl-- != 0) {
        pControls = &pScreen->pScrData->Controls[idxControl];
        if (pControls->pControlInfo == pControlInfo) {
            pTarget = pControls;
            break;
        }
    }
    pParentControls = NULL;
    nControls = pScreen->pScrData->NumControls;
    // fake match: nControl is idxControl, set through s64 here and again in the inner loop's step
    nControl = (s16)(s64)idxControl;
    while (nControls-- != 0) {
        pControls = &pScreen->pScrData->Controls[nControls];
        for (idxMap = 0; idxMap < (s32)pControls->NumMaps; idxMap++, nControl = (s16)idxControl) {
            pMap = &pControls->Maps[idxMap];
            if (!(pMap->ControlIndex & (UISMAP_EVENT | UISMAP_HINT))
                && (pMap->ControlIndex & UISMAP_CONTROL_MASK) == nControl) {
                pParentControls = pControls;
                break;
            }
        }
    }
    if (bActivate == 1) {
        pOldEnabled = UISFindSiblingEnableControl(pScreen, pControlInfo);
        if (pOldEnabled != NULL) {
            UISInternalActivateControl(pInfo, 0, 0, pOldEnabled, NULL, ScreenID, GroupID);
        }
    }
    idxEvent = nEvent;
    pcEvent = UISFindEventPC(pTarget, idxEvent);
    pTarget->pControlInfo->IsEnabled = bActivate;
    uInfo = (u32)pControlInfo;
    if (pTableEntry != NULL) {
        uInfo |= (u32)pControlInfo;  // fake match: uInfo is unchanged
        nSlot = pTableEntry->nList;
        while (nSlot-- != 0) {
            if (uInfo == pTableEntry->Offsets[nSlot] + (u32)pScreen->pScrData) {
                break;
            }
        }
    }
    aArgs[0] = iDir;
    aArgs[1] = nSlot;
    if (pcEvent != NULL) {
        UISExecuteFnc(pInfo, pScreen, pTarget->pControlInfo, &pInfo->EventStack, pcEvent, 2, aArgs, 0, NULL,
                      0, 0, NULL);
    }
    if (pParentControls != NULL) {
        pcEvent = UISFindSubControlEventPC(pParentControls, idxControl, idxEvent);
        if (pcEvent != NULL) {
            UISExecuteFnc(pInfo, pScreen, pParentControls->pControlInfo, &pInfo->EventStack, pcEvent, 2,
                          aArgs, 0, NULL, 0, 0, NULL);
        }
    }
}

// Makes a screen the current one. First, unless a modal screen is open, the screen that is current gets
// UISEVENT_SCREEN_DEACTIVATE; while the studio shuts down, that is all. The new one's first node is shown and
// switched on, and it gets UISEVENT_SCREEN_ACTIVATE. A screen that waits to be unloaded is refused with a
// warning. bActivate is always 1, as nothing queues UISThreadAction_ScreenDeactivate.
void UISInternalActivateScreen(UISInfoT* pInfo, u8 bActivate, u16 GroupID, u16 ScreenID) {
    char strBuffer[512];
    UISScreenT* pScreen;
    u32 idxActiveScreen;

    if (pInfo->NumModals == 0) {
        pInfo->CriticalRegions |= UISINFO_SENDING_EVENT;
        UISProcessInternalEvents(pInfo, &pInfo->EventStack, 0, UISEVENT_SCREEN_DEACTIVATE, 0, NULL, 0);
        pInfo->CriticalRegions &= ~UISINFO_SENDING_EVENT;
    }
    if (bActivate && !(u8)pInfo->bShuttingDown) {
        idxActiveScreen = UISFindScreen(pInfo, GroupID, ScreenID);
        if (idxActiveScreen < pInfo->NumScreens) {
            pScreen = &pInfo->Screens[idxActiveScreen];
            if (pScreen->bWaitingToBeUnloaded == 0) {
                pScreen->pScrData->Controls[0].pControlInfo->IsEnabled = 1;
                pScreen->pScrData->Controls[0].pControlInfo->IsVisible = 1;
                pInfo->ActiveScreenIdx = idxActiveScreen;
                if (pInfo->pScreenActivatedFnc != NULL) {
                    pInfo->pScreenActivatedFnc(pScreen->GroupID, pScreen->ScreenID);
                }
                pInfo->CriticalRegions |= UISINFO_SENDING_EVENT;
                UISProcessInternalEvents(pInfo, &pInfo->EventStack, 0, UISEVENT_SCREEN_ACTIVATE, 0, NULL, 0);
                pInfo->CriticalRegions &= ~UISINFO_SENDING_EVENT;
            } else {
                sprintf(strBuffer,
                        "Attempting to activate screen (Group ID: %d, Screen ID: %d) which is waiting to be "
                        "unloaded.\n",
                        GroupID, ScreenID);
                RuntimeErrorFnc(0, "UIStudio.c", 2942, strBuffer);
                return;
            }
        }
    }
}

// Meant to tell the objects in a control or layer (targType, a UISVISIBILITY_ value; pTarget, its info) that
// it is shown or hidden when that changes. _DetermineVisibility never finds pTarget, so this does nothing.
void UISUpdateVisibility(UISInfoT* pInfo, UISScreenT* pScreen, s32 targType, void* pTarget,
                         s32 uNewVisibility) {
    s32 iOldVisiblity;
    s32 bShow;

    if (pScreen == NULL || pScreen->pScrData == NULL || pTarget == NULL) {
        return;
    }
    iOldVisiblity = _DetermineVisibility(pScreen, &pTarget, UISVISIBILITY_CONTROL,
                                         pScreen->pScrData->Controls);
    bShow = uNewVisibility != 0;
    if (iOldVisiblity != -1 && iOldVisiblity != bShow) {
        _ParseVisibility(pInfo, pScreen, bShow, targType, pTarget, 1);
    }
}
