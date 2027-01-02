#ifndef COMMON_TIBEXTMEM_H
#define COMMON_TIBEXTMEM_H

// The game's allocator as EA's shared file library calls it, with the calling file and line. TibExt.c
// defines the pair without them (core/easb.h declares it for the game's own calls). Only the library's
// files include this header.

#include "game_types.h"

void* TibExtMemAlloc(u32 uMemID, u32 uSize, u32 uAlign, const char* pFile, int nLine);
void  TibExtMemFree(u32 uMemID, void* pBlock, u32 uSize, u32 uAlign);

#endif
