// AudAram.c: the sound engine's audio RAM (ARAM): the DMA into it and its heap, which holds a silent block,
// the streamed voices' buffers and the sounds' samples.

#include "core/audhardware.h"
#include "core/goaram.h"
#include "core/audcontainers.h"

u8     gbAudAramSilenceSent;        // the silent block is in ARAM and its zeroes can be freed
void*  gpAudAramHeapRecords;        // the heap's memory: its ARAMHeap, then its block records
u32    gAudAramStreamBuffers;       // the ARAM address of the first stream buffer
void*  gpAudAramZeroBuffer;         // the zeroes sent to the silent block, in main memory
u32    gAudAramSilence;             // the silent block's ARAM address
u32    gAudAramBase;                // the heap's ARAM address
ARAMHeap* gpAudAramHeap;
s32    gAudAramUnreadBuffersUsed;   // how many stream buffers are taken
u32    gAudAramStreamBufferMask;    // which ones are taken (bit n: buffer n)

static void   AudAram_SilenceSentCallback(u32 uOwner);

// The DMA's start-up step in Aud_InitOnce: nothing to do. Always 1.
u8 AudDma_InitModule(void) {
    return 1;
}

// The DMA's step in Ses_Init: nothing to do. Always 1.
u8 AudDma_InitSession(void) {
    return 1;
}

// The DMA's step in Ses_Exit.
void AudDma_ExitSession_Empty(void) {
}

// Queues a DMA of nLen bytes at pSrc to ARAM address uAram. pfnDone (or NULL) is called with nOwner once it
// is done; AudDma_CancelOwner cancels by nOwner. Always 1.
int AudDma_ToAram(u32 uAram, void* pSrc, int nLen, void (*pfnDone)(u32 uOwner), int nOwner) {
    AudDma_CacheBeforeTransfer(pSrc, nLen, ARQ_TYPE_MRAM_TO_ARAM);
    GoARAM_QueueTransfer((u32)pSrc, uAram, nLen, ARQ_TYPE_MRAM_TO_ARAM, ARQ_PRIORITY_HIGH, pfnDone, nOwner,
                         ARAM_TRANSFER_RELEASE_WHEN_DONE | ARAM_TRANSFER_CANCELLABLE);
    AudDma_CacheAfterTransfer(pSrc, nLen, ARQ_TYPE_MRAM_TO_ARAM);
    return 1;
}

// Cancels the DMAs queued with pOwner as their owner.
void AudDma_CancelOwner(void* pOwner) {
    GoARAM_CancelTransfers((u32)pOwner);
}

// The CPU cache's part after a DMA: drops it over data that came in from ARAM, so that the CPU reads the
// new bytes.
void AudDma_CacheAfterTransfer(void* pData, u32 uLen, int nType) {
    switch (nType) {
    case ARQ_TYPE_MRAM_TO_ARAM:
        break;
    case ARQ_TYPE_ARAM_TO_MRAM:
        DCInvalidateRange(pData, uLen);
        break;
    }
}

// The CPU cache's part before a DMA: writes it back over data going out, so that the DMA sees it, and drops
// it where data is to come in.
void AudDma_CacheBeforeTransfer(void* pData, u32 uLen, int nType) {
    switch (nType) {
    case ARQ_TYPE_MRAM_TO_ARAM:
        DCStoreRange(pData, uLen);
        break;
    case ARQ_TYPE_ARAM_TO_MRAM:
        DCInvalidateRange(pData, uLen);
        break;
    }
}

// The silent block's zeroes have reached ARAM.
static void AudAram_SilenceSentCallback(u32 uOwner) {
    gbAudAramSilenceSent = 1;
}

// The ARAM's start-up step in Aud_InitOnce: sets the heap up, with the silent block and the stream buffers
// at its start. Always 1.
u8 AudAram_InitModule(void) {
    gAudAramBase = GoARAM_Alloc(ARAM_HEAP_SIZE);
    gpAudAramHeapRecords = AudMem_Alloc(sizeof(ARAMHeap) + ARAM_HEAP_NUM_BLOCKS * sizeof(ARAMBlock));
    gpAudAramHeap = GoARAM_HeapInit(ARAM_HEAP_SIZE, gAudAramBase, ARAM_HEAP_NUM_BLOCKS, gpAudAramHeapRecords);
    gAudAramSilence = GoARAM_HeapAlloc(gpAudAramHeap, ARAM_SILENCE_SIZE, 32);
    gpAudAramZeroBuffer = Mem_AllocFunc(ARAM_SILENCE_SIZE, 32, 1);
    Mem_set(gpAudAramZeroBuffer, 0, ARAM_SILENCE_SIZE);
    AudDma_ToAram(gAudAramSilence, gpAudAramZeroBuffer, ARAM_SILENCE_SIZE, AudAram_SilenceSentCallback, 0);
    gAudAramStreamBuffers = GoARAM_HeapAlloc(gpAudAramHeap, ARAM_STREAM_BUFFERS_SIZE, 32);
    return 1;
}

// The ARAM's step in Ses_Init: frees the silent block's zeroes once they have been sent. Always 1.
u8 AudAram_InitSession(void) {
    if (gbAudAramSilenceSent) {
        gbAudAramSilenceSent = 0;
        Mem_FreeFunc(gpAudAramZeroBuffer);
    }
    return 1;
}

// The ARAM's step in Ses_Exit: the same.
void AudAram_ExitSession(void) {
    if (gbAudAramSilenceSent) {
        gbAudAramSilenceSent = 0;
        Mem_FreeFunc(gpAudAramZeroBuffer);
    }
}

// Takes uSize bytes of the heap, rounded up to a multiple of 32, and returns their ARAM address.
u32 AudAram_Alloc(u32 uSize) {
    return GoARAM_HeapAlloc(gpAudAramHeap, (uSize + 31) & ~31, 32);
}

// Gives back a block AudAram_Alloc took.
void AudAram_Free(u32 uAddr) {
    GoARAM_HeapFree(gpAudAramHeap, uAddr);
}

// Takes the first free stream buffer and returns its ARAM address; with all of them taken, the address of
// their end.
u32 AudAram_AllocStreamBuffer(void) {
    u32 uAddr;
    u32 uBit = 1;
    for (uAddr = gAudAramStreamBuffers; uAddr < gAudAramStreamBuffers + ARAM_STREAM_BUFFERS_SIZE;
         uAddr += ARAM_STREAM_BUFFER_SIZE) {
        if (!(gAudAramStreamBufferMask & uBit)) {
            gAudAramStreamBufferMask |= uBit;
            gAudAramUnreadBuffersUsed++;
            return uAddr;
        }
        uBit <<= 1;
    }
    return uAddr;
}

// Gives back the stream buffer at uAddr.
void AudAram_FreeStreamBuffer(u32 uAddr) {
    u32 uBit = uAddr - gAudAramStreamBuffers;
    uBit /= ARAM_STREAM_BUFFER_SIZE;
    uBit = 1 << uBit;
    gAudAramStreamBufferMask &= ~uBit;
    gAudAramUnreadBuffersUsed--;
}

// The ARAM address of a movie's sound (Mov_Init puts the left channel's ring there, then the right one's):
// the start of the stream buffers, which are not marked as taken.
int AudAram_GetMovieBuffer(void) {
    return ARAM_STREAM_START;
}
