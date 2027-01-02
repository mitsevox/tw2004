// AudAram.c: the sound engine's audio RAM (ARAM): the DMA into it and its heap, which holds a silent block,
// the eight streamed voices' buffers and the sound banks' samples.

#include "core/audhardware.h"
#include "core/goaram.h"
#include "core/audcontainers.h"

// The sound's ARAM heap (AudAram_InitModule).
u8     gbAudAramZeroDone;       // set when the silent block's DMA is done
void*  gpAudAramHeapRecords;    // the heap's bookkeeping: its ARAMHeap and its ARAMBlock records
u32    gAudAramStreamBuffers;   // the ARAM address of the eight stream buffers
void*  gpAudAramZeroBuffer;     // the zeroes DMA'd into the silent block, freed once it is done
u32    gAudAramZeroBlock;       // the silent block's ARAM address
u32    gAudAramBase;            // the heap's ARAM address
ARAMHeap* gpAudAramHeap;        // the heap
s32    gnAudAramStreamBuffersUsed;  // how many of the eight stream buffers are taken
u32    gAudAramStreamBufferMask;    // which of them are taken (bit n: buffer n)

static void   AudAram_ZeroBlockDone(u32 n);

// Aud_InitOnce's step between the voices and the ARAM heap, next to the DMA functions: nothing to
// set up; returns 1.
u8 AudDma_InitModule(void) {
    return 1;
}

// Ses_Init's step between the voices and the ARAM heap: nothing to set up; returns 1.
u8 AudDma_InitSession(void) {
    return 1;
}

// The sound session exit's step between the ARAM heap and the voices; empty.
void AudDma_ExitSession(void) {
}

// DMA nLen bytes at pSrc into ARAM at uAram, the CPU cache written back first; pfnDone(n) is called
// when it is done (NULL: no call), and n is also the transfer's owner for AudDma_CancelOwner.
// Returns 1.
int AudDma_ToAram(u32 uAram, void* pSrc, int nLen, void (*pfnDone)(u32 n), int n) {
    AudDma_CacheBeforeTransfer(pSrc, nLen, ARQ_TYPE_MRAM_TO_ARAM);
    GoARAM_QueueTransfer((u32)pSrc, uAram, nLen, ARQ_TYPE_MRAM_TO_ARAM, ARQ_PRIORITY_HIGH, pfnDone, n,
                         ARAM_TRANSFER_RELEASE_WHEN_DONE | ARAM_TRANSFER_CANCELLABLE);
    AudDma_CacheAfterTransfer(pSrc, nLen, ARQ_TYPE_MRAM_TO_ARAM);
    return 1;
}

// Cancel the queued ARAM transfers whose owner is pOwner (AudDma_ToAram's n).
void AudDma_CancelOwner(void* pOwner) {
    GoARAM_CancelTransfers((u32)pOwner);
}

// After a DMA between main memory and ARAM: when the data came into main memory, drop the CPU
// cache over it so the CPU reads the new bytes.
void AudDma_CacheAfterTransfer(void* p, u32 uLen, int nDir) {
    switch (nDir) {
    case ARQ_TYPE_MRAM_TO_ARAM:
        break;
    case ARQ_TYPE_ARAM_TO_MRAM:
        DCInvalidateRange(p, uLen);
        break;
    }
}

// Before a DMA: going out, write the cache back so the DMA sees the data; coming in, drop the
// cache over the destination.
void AudDma_CacheBeforeTransfer(void* p, u32 uLen, int nDir) {
    switch (nDir) {
    case ARQ_TYPE_MRAM_TO_ARAM:
        DCStoreRange(p, uLen);
        break;
    case ARQ_TYPE_ARAM_TO_MRAM:
        DCInvalidateRange(p, uLen);
        break;
    }
}

// AudAram_InitModule's DMA callback: the silent block is filled, its zero buffer can go.
static void AudAram_ZeroBlockDone(u32 n) {
    gbAudAramZeroDone = 1;
}

// Aud_InitOnce's step for the sound's ARAM: take ARAM_HEAP_SIZE bytes for its heap, put a silent
// block of ARAM_ZERO_SIZE bytes at the start (DMA'd from a zeroed buffer; AudAram_ZeroBlockDone),
// then the eight stream buffers (AudAram_AllocStreamBuffer). Returns 1.
u8 AudAram_InitModule(void) {
    gAudAramBase = GoARAM_Alloc(ARAM_HEAP_SIZE);
    gpAudAramHeapRecords = AudMem_Alloc(sizeof(ARAMHeap) + ARAM_HEAP_NUM_BLOCKS * sizeof(ARAMBlock));
    gpAudAramHeap = GoARAM_HeapInit(ARAM_HEAP_SIZE, gAudAramBase, ARAM_HEAP_NUM_BLOCKS, gpAudAramHeapRecords);
    gAudAramZeroBlock = GoARAM_HeapAlloc(gpAudAramHeap, ARAM_ZERO_SIZE, 32);
    gpAudAramZeroBuffer = Mem_AllocFunc(ARAM_ZERO_SIZE, 32, 1);
    Mem_set(gpAudAramZeroBuffer, 0, ARAM_ZERO_SIZE);
    AudDma_ToAram(gAudAramZeroBlock, gpAudAramZeroBuffer, ARAM_ZERO_SIZE, AudAram_ZeroBlockDone, 0);
    gAudAramStreamBuffers = GoARAM_HeapAlloc(gpAudAramHeap, ARAM_STREAM_BUFFERS_SIZE, 32);
    return 1;
}

// Ses_Init's step for the ARAM heap: free the silent block's zero buffer if its DMA is done.
// Returns 1.
u8 AudAram_InitSession(void) {
    if (gbAudAramZeroDone) {
        gbAudAramZeroDone = 0;
        Mem_FreeFunc(gpAudAramZeroBuffer);
    }
    return 1;
}

// The sound session exit's step for the ARAM heap: the same as AudAram_InitSession.
void AudAram_ExitSession(void) {
    if (gbAudAramZeroDone) {
        gbAudAramZeroDone = 0;
        Mem_FreeFunc(gpAudAramZeroBuffer);
    }
}

// Take uSize bytes (rounded up to 32) from the sound's ARAM heap, 32-byte aligned; returns the ARAM
// address.
u32 AudAram_Alloc(u32 uSize) {
    return GoARAM_HeapAlloc(gpAudAramHeap, (uSize + 31) & ~31, 32);
}

// Give an AudAram_Alloc block back.
void AudAram_Free(u32 uAddr) {
    GoARAM_HeapFree(gpAudAramHeap, uAddr);
}

// Take the first free one of the eight stream buffers (Voc_Alloc, for a streamed
// voice); returns its ARAM address.
u32 AudAram_AllocStreamBuffer(void) {
    u32 uAddr;
    u32 uBit = 1;
    for (uAddr = gAudAramStreamBuffers; uAddr < gAudAramStreamBuffers + ARAM_STREAM_BUFFERS_SIZE;
         uAddr += ARAM_STREAM_BUFFER_SIZE) {
        if (!(gAudAramStreamBufferMask & uBit)) {
            gAudAramStreamBufferMask |= uBit;
            gnAudAramStreamBuffersUsed++;
            return uAddr;
        }
        uBit <<= 1;
    }
    // all eight are taken: the answer is the end of the buffers, not 0
    return uAddr;
}

// Give a stream buffer (AudAram_AllocStreamBuffer) back.
void AudAram_FreeStreamBuffer(u32 uAddr) {
    u32 uBit = uAddr - gAudAramStreamBuffers;
    uBit /= ARAM_STREAM_BUFFER_SIZE;
    uBit = 1 << uBit;
    gAudAramStreamBufferMask &= ~uBit;
    gnAudAramStreamBuffersUsed--;
}

// The ARAM address of the movie sound's buffers, a fixed 0x4400 (not from the heap): Mov_Init puts
// the left channel there and the right after it.
int AudAram_GetMovieBuffer(void) {
    return 0x4400;
}
