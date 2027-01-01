// UISError.c: the error callback of EA's UI Studio library, the menu screens' runtime.

#include "frontend/uistudio.h"

UISRuntimeErrorFncT* RuntimeErrorFnc;

void UISRegisterRuntimeErrorFnc(UISRuntimeErrorFncT* pRuntimeErrorFnc) {
    RuntimeErrorFnc = pRuntimeErrorFnc;
}
