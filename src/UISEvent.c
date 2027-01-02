// UISEvent.c: the rate functions of EA's UI Studio library, the menu screens' runtime. Each one moves
// a control's placement or color to a target over a set time, or only runs a script at a set rate.

#include "frontend/uistudio.h"

// The index of the rate function with this control info and ID, or NumRateFncs when there is none.
u32 UISFindRateFnc(UISInfoT* pInfo, UISControlInfoT* pControlInfo, u32 RateFncID) {
    u32 RateFnc;
    UISRateFncT* pRateFnc;

    for (RateFnc = 0; RateFnc < pInfo->NumRateFncs; RateFnc++) {
        pRateFnc = &pInfo->RateFncs[RateFnc];
        if (pRateFnc->RateFncID == RateFncID && pRateFnc->pControlInfo == pControlInfo) break;
    }
    return RateFnc;
}

// fake match: an identity: uWord goes to the high word of a u64 and back down
static inline u32 _SameWord(u32 uWord) {
    return (u32)((u64)(s64)((u64)uWord << 32) >> 32);
}

// Loads a rate function that moves one float of pSubControlInfo (animType, a UIS_ACTION_ value) to
// targValue in MSDur ms, one step per tick, in place of any pControlInfo already has with this ID. The
// script pAcelFnc can scale each step; the script pEndFnc runs at the end. Refused when MSDur is 0 or
// the screen waits to be unloaded.
void UISLoadAdvRateFnc(UISInfoT* pInfo, UISScreenT* pScreen, UISControlInfoT* pControlInfo,
                       UISControlInfoT* pSubControlInfo, u32 RateFncID, u8* pEndFnc, u8* pAcelFnc, u32 MSDur,
                       f32 targValue, u32 animType) {
    char strBuffer[256];
    u32 RateFnc;
    UISRateFncT* pRateFnc;
    f32* pfModVal;

    // fake match: pInfo goes through six identity reads (the value is unchanged)
    pInfo = (UISInfoT*)_SameWord((u32)pInfo);
    pInfo = (UISInfoT*)_SameWord((u32)pInfo);
    pInfo = (UISInfoT*)_SameWord((u32)pInfo);
    pInfo = (UISInfoT*)_SameWord((u32)pInfo);
    pInfo = (UISInfoT*)_SameWord((u32)pInfo);
    pInfo = (UISInfoT*)_SameWord((u32)pInfo);
    if (MSDur == 0) {
        RuntimeErrorFnc(1, "UISEvent.c", 97,
                        "Attempting to load rate function with duration 0 ms.  Rate function not loaded");
        return;
    }
    if (pScreen->bWaitingToBeUnloaded) {
        sprintf(strBuffer,
                "Attempt to load rate function (ID: %d) ignored.  "
                "The screen (Group: %d, Screen: %d) is being unloaded.",
                RateFncID, pScreen->GroupID, pScreen->ScreenID);
        RuntimeErrorFnc(0, "UISEvent.c", 107, strBuffer);
        return;
    }
    RateFnc = UISFindRateFnc(pInfo, pControlInfo, RateFncID);
    if (RateFnc == pInfo->NumRateFncs) {
        pInfo->NumRateFncs++;
    }
    pRateFnc = &pInfo->RateFncs[RateFnc];
    pRateFnc->pControlInfo = pControlInfo;
    pRateFnc->AnimationData.pSubControlInfo = pSubControlInfo;
    pRateFnc->pScreen = pScreen;
    pRateFnc->RateFncID = RateFncID;
    pRateFnc->pFnc = pAcelFnc;
    pRateFnc->MSRate = pInfo->MSPerTick;
    pRateFnc->MSCount = 0;
    pRateFnc->MSLastCount = 0;
    pRateFnc->State = UISRATE_LOAD;
    pRateFnc->AnimationData.iType = animType;
    pRateFnc->AnimationData.fEndValue = targValue;
    pRateFnc->AnimationData.pEndFnc = pEndFnc;
    pfModVal = UISGetActionPtrValue(pRateFnc->AnimationData.iType, pRateFnc->AnimationData.pSubControlInfo);
    // fake match: pfModVal goes through s64 and back, then through the high half of a u64 and back
    pfModVal = (f32*)(u32)(s64)(s32)pfModVal;
    pfModVal = (f32*)(u32)((((u64)(u32)pfModVal << 32) | (u64)(u32)pfModVal) >> 32);
    pRateFnc->AnimationData.fStepValue = (targValue - *pfModVal) / ((f32)MSDur / (f32)pInfo->MSPerTick);
}

// Loads a rate function that moves nothing and runs the script pFnc every MSRate ms until it is
// unloaded, in place of any pControlInfo already has with this ID. Refused when the screen waits to be
// unloaded.
void UISLoadRateFnc(UISInfoT* pInfo, UISScreenT* pScreen, UISControlInfoT* pControlInfo, u32 RateFncID,
                    u8* pFnc, u32 MSRate) {
    char strBuffer[256];
    u32 RateFnc;
    UISRateFncT* pRateFnc;

    if (pScreen->bWaitingToBeUnloaded) {
        sprintf(strBuffer,
                "Attempt to load rate function (ID: %d) ignored.  "
                "The screen (Group: %d, Screen: %d) is being unloaded.",
                RateFncID, pScreen->GroupID, pScreen->ScreenID);
        RuntimeErrorFnc(0, "UISEvent.c", 151, strBuffer);
        return;
    }
    RateFnc = UISFindRateFnc(pInfo, pControlInfo, RateFncID);
    if (RateFnc == pInfo->NumRateFncs) {
        pInfo->NumRateFncs++;
    }
    pRateFnc = &pInfo->RateFncs[RateFnc];
    pRateFnc->pControlInfo = pControlInfo;
    pRateFnc->RateFncID = RateFncID;
    pRateFnc->pFnc = pFnc;
    pRateFnc->MSRate = MSRate;
    pRateFnc->MSCount = 0;
    pRateFnc->MSLastCount = 0;
    pRateFnc->pScreen = pScreen;
    pRateFnc->State = UISRATE_LOAD;
    pRateFnc->AnimationData.iType = UIS_ACTION_NONE;
    pRateFnc->AnimationData.fEndValue = 0.0f;
    pRateFnc->AnimationData.pEndFnc = NULL;
}

// Marks a rate function as finished; UISRemoveUnNessaryRateFncs then drops it.
void UISUnloadRateFnc(UISInfoT* pInfo, UISControlInfoT* pControlInfo, u32 RateFncID) {
    u32 RateFnc;

    RateFnc = UISFindRateFnc(pInfo, pControlInfo, RateFncID);
    if (RateFnc < pInfo->NumRateFncs) {
        pInfo->RateFncs[RateFnc].State = UISRATE_UNLOAD;
    }
}

// Drops the rate functions that have finished and marks the new ones as running.
void UISRemoveUnNessaryRateFncs(UISInfoT* pInfo) {
    int nRateFnc;
    int nSlideFnc;

    nRateFnc = pInfo->NumRateFncs;
    while (nRateFnc-- != 0) {
        if (pInfo->RateFncs[nRateFnc].State == UISRATE_UNLOAD) {
            pInfo->NumRateFncs--;
            for (nSlideFnc = nRateFnc; nSlideFnc < pInfo->NumRateFncs; nSlideFnc++) {
                memmove(&pInfo->RateFncs[nSlideFnc], &pInfo->RateFncs[nSlideFnc + 1], sizeof(UISRateFncT));
            }
        } else if (pInfo->RateFncs[nRateFnc].State == UISRATE_LOAD) {
            pInfo->RateFncs[nRateFnc].State = UISRATE_ACTIVE;
        }
    }
}
