// endian.h: reading the disc's and the memory card's data, which is big-endian (see
// docs/game/formats/byte-order.md for every format and the ones that are little-endian and
// swapped).
//
// BE16(p), BES16(p) (signed), BE32(p) and BEF32(p) read a big-endian value at p.

#ifndef ENDIAN_H
#define ENDIAN_H

#include "game_types.h"

// UByteSwap.c: copy nBytes from *pSrc to pDest as values elmSize bytes wide (2, 4 or 8), reversing
// each value's bytes, and move *pSrc past them; a negative elmSize copies without swapping. For
// the files that are little-endian on disc.
void BYTESWAP_SWAPDATA(u8** pSrc, u8* pDest, int nBytes, int elmSize);

// One field of a byte-swap description: nBytes bytes made of nSize-byte values (negative: not
// swapped).
typedef struct SwapField {
    s32 nBytes;                 // 0x0
    s32 nSize;                  // 0x4
} SwapField;

// Byte-swap nCount records laid out as pFormat's nFields fields from *ppSrc to *ppDst.
void ByteSwap_Records(void** ppSrc, void** ppDst, SwapField* pFormat, int nFields, int nCount);

#define BE16(p)  (*(u16*)(p))
#define BES16(p) (*(s16*)(p))
#define BE32(p)  (*(u32*)(p))
#define BEF32(p) (*(f32*)(p))

#endif
