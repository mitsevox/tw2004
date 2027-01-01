// SKA.c: frees a skeletal animation clip. Only SKABlendData_Shutdown calls it, when told to free a
// blend tree's clips too, and it never is.

#include "character.h"

void SKA_Free(TSkeletonAnimation* pSKA) {
    if (pSKA->pMemory != NULL) {
        Circular_MemFreeFunc(pSKA->pMemory);
    }
}
