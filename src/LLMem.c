// LLMem.c: the main-memory heap, made from the OS arena when the game starts. The big buffers come from
// it, among them the one the game's own heap (UCirc.c) is cut from.

#include "engine.h"

s32 gMemHeapSize;                       // the memory it was made from
int gMemHeap;                           // its OS handle
u8* gpMemUnreadLastEnd;                 // the last block's address plus all it took; nothing reads it
u32 gMemPeakAllocated;                  // the most ever allocated at once
u32 gMemAllocated;                      // allocated now, headers and padding included

// Makes the heap from the arena: all of it but the top 4 MB when there is more than 24 MB, else all but
// the top 16 KB. What is left above the heap stays the arena.
void Mem_InitOnce(void) {
    u8* pLow;
    u8* pHigh;
    u8* pEnd;

    pLow = OSGetArenaLo();
    pHigh = OSGetArenaHi();
    gMemHeapSize = pHigh - pLow;
    if (gMemHeapSize > 0x1800000) {
        pEnd = pHigh - 0x400000;
    } else {
        pEnd = pHigh - 0x4000;
    }
    gMemHeapSize = pEnd - pLow;
    pLow = OSInitAlloc(pLow, pEnd, 1);
    OSSetArenaLo(pLow);
    // the heap's bounds, each brought in to a multiple of 32 bytes
    gMemHeap = OSCreateHeap((void*)(((uptr)pLow + 0x1F) & ~0x1F), (void*)((uptr)pEnd & ~0x1F));
    OSSetCurrentHeap(gMemHeap);
    OSSetArenaLo(pEnd);
}

// A HeapBlockHead sits just before the block handed out, and the byte after the block holds the most
// padding its alignment can need, which Mem_FreeFunc takes off the count again.
void* Mem_AllocFunc(u32 size, u16 align, int memoryType) {
    u32 uPad;
    u32 uTotal;
    void* pBlock;
    u32 uOffset;
    u8* result;
    u32 uPeak;

    if (size == 0) return NULL;
    if (align == 0) {
        align = 16;
    }
    uPad = align - 1;
    uTotal = sizeof(HeapBlockHead) + 1 + uPad + size;
    result = OSAllocFromHeap(__OSCurrHeap, uTotal);
    if (result == NULL) return NULL;
    pBlock = result;
    uOffset = ((uptr)pBlock + sizeof(HeapBlockHead)) % align;
    if (uOffset != 0) {
        uOffset = align - uOffset;
    }
    result += uOffset;
    ((HeapBlockHead*)result)->pBlock = pBlock;
    ((HeapBlockHead*)result)->uSize = size;
    (result += sizeof(HeapBlockHead))[size] = uPad;
    uPeak = gMemPeakAllocated;
    gMemAllocated += uTotal;
    if (gMemAllocated > uPeak) {
        uPeak = gMemAllocated;
    }
    gMemPeakAllocated = uPeak;
    gpMemUnreadLastEnd = result + uTotal;
    return result;
}

void Mem_FreeFunc(void* memPtr) {
    HeapBlockHead* pHead;
    u32 uSize;
    u8 uPad;

    if (memPtr != NULL) {
        pHead = (HeapBlockHead*)memPtr - 1;
        uSize = pHead->uSize;
        uPad = ((u8*)memPtr)[uSize];
        OSFreeToHeap(__OSCurrHeap, pHead->pBlock);
        gMemAllocated = gMemAllocated - uSize - (sizeof(HeapBlockHead) + 1) - uPad;
    }
}
