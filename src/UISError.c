// UISError.c: the callback through which EA's UI Studio library, the menu screens' runtime, reports
// errors and warnings to the game.

#include "frontend/uistudio.h"

UISRuntimeErrorFncT* RuntimeErrorFnc;

void UISRegisterRuntimeErrorFnc(UISRuntimeErrorFncT* pRuntimeErrorFnc) {
    RuntimeErrorFnc = pRuntimeErrorFnc;
}
