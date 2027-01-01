// UISEvent.c: the rate functions of EA's UI Studio library, the menu screens' runtime. Each moves a
// screen variable towards a target over a set time.

#include "frontend/uistudio.h"

// Returns the index of a rate function, or the count when there is none.
// The functions above it in this file (compiled after it: deferred build) have it inlined.
u32 UISFindRateFnc(UISInfoT* pInfo, UISControlInfoT* pControlInfo, u32 RateFncID) {
    u32 RateFnc;
    UISRateFncT* pRateFnc;

    for (RateFnc = 0; RateFnc < pInfo->NumRateFncs; RateFnc++) {
        pRateFnc = &pInfo->RateFncs[RateFnc];
        if (pRateFnc->RateFncID == RateFncID && pRateFnc->pControlInfo == pControlInfo) break;
    }
    return RateFnc;
}

// fake match: an identity: x goes to the high word of a u64 and back down. The backend turns
// it into a chain of word copies, and each copy-propagation pass removes only one link of a chain.
static inline u32 fn_80165E9C_Read(u32 x) {
    return (u32)((u64)(s64)((u64)x << 32) >> 32);
}

// Loads a rate function that moves a variable to targValue in MSDur, replacing one with the same
// ID. The step per tick is the distance left divided by the number of ticks.
void UISLoadAdvRateFnc(UISInfoT* pInfo, UISScreenT* pScreen, UISControlInfoT* pControlInfo,
                       UISControlInfoT* pSubControlInfo, u32 RateFncID, u8* pEndFnc, u8* pAcelFnc, u32 MSDur,
                       f32 targValue, u32 animType) {
    char szMsg[256];
    u32 RateFnc;
    UISRateFncT* pRateFnc;
    f32* p;

    // fake match: pInfo goes through six identity reads (the value is unchanged). The copies
    // they leave reach the first scheduling pass, which then puts the string pool's base ahead
    // of pInfo's saved copy (the original's addi r29 before mr r30,r3).
    pInfo = (UISInfoT*)fn_80165E9C_Read((u32)pInfo);
    pInfo = (UISInfoT*)fn_80165E9C_Read((u32)pInfo);
    pInfo = (UISInfoT*)fn_80165E9C_Read((u32)pInfo);
    pInfo = (UISInfoT*)fn_80165E9C_Read((u32)pInfo);
    pInfo = (UISInfoT*)fn_80165E9C_Read((u32)pInfo);
    pInfo = (UISInfoT*)fn_80165E9C_Read((u32)pInfo);
    if (MSDur == 0) {
        RuntimeErrorFnc(1, "UISEvent.c", 97,
                        "Attempting to load rate function with duration 0 ms.  Rate function not loaded");
        return;
    }
    if (pScreen->bWaitingToBeUnloaded) {
        sprintf(szMsg,
                "Attempt to load rate function (ID: %d) ignored.  "
                "The screen (Group: %d, Screen: %d) is being unloaded.",
                RateFncID, pScreen->GroupID, pScreen->ScreenID);
        RuntimeErrorFnc(0, "UISEvent.c", 107, szMsg);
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
    p = UISGetActionPtrValue(pRateFnc->AnimationData.iType, pRateFnc->AnimationData.pSubControlInfo);
    // fake match: p goes through s64 and back, then its word is swapped into the high half of a
    // u64 and back (the value is unchanged). The first leaves copies of the call's result that
    // reach the first scheduling pass (the original's lis r4 before lwz r0 and the load in f1);
    // the OR with the zero low word makes constant propagation run, and the load deletion after it
    // drops the unused zero words the identity reads above leave in the entry block.
    p = (f32*)(u32)(s64)(s32)p;
    p = (f32*)(u32)((((u64)(u32)p << 32) | (u64)(u32)p) >> 32);
    pRateFnc->AnimationData.fStepValue = (targValue - *p) / ((f32)MSDur / (f32)pInfo->MSPerTick);
}

// Loads a rate function with no duration, replacing one with the same ID. Refused while the
// screen is being unloaded.
void UISLoadRateFnc(UISInfoT* pInfo, UISScreenT* pScreen, UISControlInfoT* pControlInfo, u32 RateFncID,
                    u8* pFnc, u32 MSRate) {
    char szMsg[256];
    u32 RateFnc;
    UISRateFncT* pRateFnc;

    if (pScreen->bWaitingToBeUnloaded) {
        sprintf(szMsg,
                "Attempt to load rate function (ID: %d) ignored.  "
                "The screen (Group: %d, Screen: %d) is being unloaded.",
                RateFncID, pScreen->GroupID, pScreen->ScreenID);
        RuntimeErrorFnc(0, "UISEvent.c", 151, szMsg);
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
    pRateFnc->AnimationData.iType = 0;
    pRateFnc->AnimationData.fEndValue = 0.0f;
    pRateFnc->AnimationData.pEndFnc = NULL;
}

// Marks a rate function as finished.
void UISUnloadRateFnc(UISInfoT* pInfo, UISControlInfoT* pControlInfo, u32 RateFncID) {
    u32 RateFnc;
    u32 n = pInfo->NumRateFncs;

    RateFnc = UISFindRateFnc(pInfo, pControlInfo, RateFncID);
    if (RateFnc < n) {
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
