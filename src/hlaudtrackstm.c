// hlaudtrackstm.c: the streamed tracks of the sound engine (music and long sounds read from disc,
// /AudioStm_GC.sab). Each track reads its stream into a main-memory buffer through a queue of disc
// reads (gAudStreamReadQueue), DMAs each block into the half of its voices' ARAM buffers they are not
// playing, and keeps the reads ahead of what the voices play, pausing them when the reads fall behind.
// A stream that does not loop ends with a block of silence.

#include "core/audtrack.h"
#include "core/startup.h"

static void Stm_SendSilenceToVoices(TPerf* pTrack);
static void ResetStreamPerf(TPerf* pTrack);
static void Stm_FlushQueue(TPerf* pTrack);
static s32  Stm_GetStreamFile(void);
static void RemoveFromAudStreamQueue(TPerf* pTrack);
static void Stm_ReadDoneCB(void* pDst, int nBytes, TPerf* pTrack, u8 nId);

AudStreamQueue gAudStreamReadQueue;    // the disc reads waiting, one under way at a time
TPerf* gStmDmaTrack;                 // the track whose blocks are being DMA'd to ARAM
u8 gStmLastReadId;                      // the last read id handed out (never 0)

// Applies the play list and stream changes that came in while the track was busy (Stm_SetPlayList,
// Stm_SetStream). Returns 1 when it applied one; Stm_Tick then starts the stopped track again.
static u8 CheckQueue(TPerf* pTrack) {
    u8 bChanged;

    bChanged = 0;
    if (pTrack->u.stm.nNextPlayList != 0xFF) {
        Stm_SetPlayList(pTrack, pTrack->u.stm.nNextPlayList);
        bChanged = 1;
        pTrack->u.stm.nNextPlayList = 0xFF;
    }
    if (pTrack->u.stm.nNextStream != 0xFFFF) {
        if (pTrack->pTmpl->data.pPlayList != NULL) {
            Stm_SetStream(pTrack, pTrack->u.stm.nNextStream, COMMENT_PLAY_NEXT);
            bChanged = 1;
        }
        pTrack->u.stm.nNextStream = 0xFFFF;
    }
    return bChanged;
}

// The buffer is primed: starts each channel's voice looping over its whole ARAM buffer (both halves) at
// the play list's sample rate, with the slow release for submix channel 15, and marks the track playing.
// The submix volume it works out first is not used.
static void StartStreamVoices(TPerf* pTrack) {
    TStmPlayList* pList;
    u8 bSlowRelease;
    u8 i;

    pList = pTrack->pTmpl->data.pPlayList;
    audfrac_Mul(pTrack->fVolume, Mas_GetSubmix(pList->nSubmix));
    bSlowRelease = pList->nSubmix == 15;
    for (i = 0; i < pList->nChannels; i++) {
        Voc_StartStream(pTrack->apVoices[i], ARAM_STREAM_BUFFER_SIZE, pList->nSampleRate, bSlowRelease);
    }
    pTrack->nState = PERF_STATE_PLAYING;
}

// Queues a disc read of uLen bytes at uOffset of hFile into pDst; pfnDone gets the track and nId
// when it is done (ProcessAudStreamReadQueue starts it). Returns 0 when the queue is full.
static u8 AddToAudStreamReadQueue(s32 hFile, u8* pDst, u32 uLen, u32 uOffset,
                                  void (*pfnDone)(void* pDst, int nBytes, TPerf* pTrack, u8 nId),
                           TPerf* pTrack, u8 nId, u8 bLegacy) {
    u8 bQueued;
    AudStreamRead* pRead;

    bQueued = 0;
    AudLock_LockReadQueue("AddToAudStreamReadQueue");
    if (gAudStreamReadQueue.queue.nCount + 1 <= gAudStreamReadQueue.queue.nMax) {
        pRead = (AudStreamRead*)UQueue_Push(&gAudStreamReadQueue.queue);
        pRead->hFile = hFile;
        bQueued = 1;
        pRead->pDst = pDst;
        pRead->uLen = uLen;
        pRead->uOffset = uOffset;
        pRead->pfnDone = pfnDone;
        pRead->pTrack = pTrack;
        pRead->nId = nId;
        pRead->bLegacy = bLegacy;
        pRead->bSilence = 0;
    }
    AudLock_UnlockReadQueue("AddToAudStreamReadQueue");
    return bQueued;
}

// Queues, in place of a read, a block of silence for every voice (Stm_SendSilenceToVoices), once a
// stream that does not loop has been sent in full. Returns 0 when the queue is full.
static u8 Stm_QueueSilence(TPerf* pTrack) {
    u8 bQueued;
    AudStreamRead* pRead;

    bQueued = 0;
    AudLock_LockReadQueue("AddToAudStreamReadQueue");
    if (gAudStreamReadQueue.queue.nCount + 1 <= gAudStreamReadQueue.queue.nMax) {
        pRead = (AudStreamRead*)UQueue_Push(&gAudStreamReadQueue.queue);
        memset(pRead, 0, sizeof(AudStreamRead));
        pRead->pTrack = pTrack;
        bQueued = 1;
        pRead->bSilence = 1;
    }
    AudLock_UnlockReadQueue("AddToAudStreamReadQueue");
    return bQueued;
}

// The oldest read is done: take it off the queue so the next one can start.
static void RemoveFromAudStreamQueue(TPerf* pTrack) {
    AudLock_LockReadQueue("RemoveFromAudStreamQueue");
    UQueue_Pop(&gAudStreamReadQueue.queue);
    gAudStreamReadQueue.bBusy = 0;
    AudLock_UnlockReadQueue("RemoveFromAudStreamQueue");
}

// Starts the oldest queued read, unless one is under way.
static void ProcessAudStreamReadQueue(void) {
    u8 bMore;
    AudStreamRead* pRead;

    bMore = 1;
    while (bMore) {
        AudLock_LockReadQueue("ProcessAudStreamReadQueue");
        if (gAudStreamReadQueue.queue.nCount != 0 && gAudStreamReadQueue.bBusy == 0) {
            gAudStreamReadQueue.bBusy = 1;
            pRead = (AudStreamRead*)gAudStreamReadQueue.queue.pRead;
            if (pRead->bSilence) {
                Stm_SendSilenceToVoices(pRead->pTrack);
            } else {
                File_ReadAsyncEx(pRead->hFile, pRead->pDst, pRead->uLen, pRead->uOffset,
                                 (CallbackPtrEx)pRead->pfnDone, FILE_PRIORITY_HIGH, (u32)pRead->pTrack,
                                 pRead->nId, pRead->bLegacy);
            }
        } else {
            bMore = 0;
        }
        AudLock_UnlockReadQueue("ProcessAudStreamReadQueue");
    }
}

// DMAs one 0x8000-byte chunk per channel from the track's buffer into its voice's ARAM buffer, into
// the half the voice is not playing, and flips the halves; the chunks lie uStep apart (0: all
// channels get the same one). Channels without a voice are skipped. pfnDone(1) comes with the last
// channel's DMA; the track waits for it in gStmDmaTrack.
static void Stm_SendBlockToVoices(TPerf* pTrack, void (*pfnDone)(u32 bLast), u32 uStep, u8 bSkipEmpty) {
    u8 i;
    u8* pSrc;
    TStmPlayList* pList;
    TVoice* pVoice;
    u8 nChannels;
    u32 uAram;

    i = 0;
    pSrc = pTrack->u.stm.pBuffer;
    pList = pTrack->pTmpl->data.pPlayList;
    gStmDmaTrack = pTrack;
    while (i < (nChannels = pList->nChannels)) {
        pVoice = pTrack->apVoices[i];
        if ((!bSkipEmpty || pVoice != NULL) && pVoice != NULL) {
            uAram = pVoice->uAram + pVoice->flags.b.bHalf * STMBLOCK_DATA_SIZE;
            HwVoice_SetStreamDecoder(pVoice->nHwVoice, (StmBlock*)pSrc, 0x8000, pVoice->flags.b.bHalf);
            AudDma_ToAram(uAram, pSrc + 0x100, STMBLOCK_DATA_SIZE, pfnDone, i == nChannels - 1);
            pSrc += uStep;
            pVoice->flags.b.bHalf ^= 1;
        }
        i++;
    }
}

// DMA callback of a silence block (Stm_SendSilenceToVoices): counts it as filled; after the last
// channel it frees the read queue for the next request.
static void Stm_SilenceDmaDoneCB(u32 bLast) {
    TPerf* pTrack;

    pTrack = gStmDmaTrack;
    pTrack->u.stm.uFilled += 0x8000;
    if (bLast) {
        gStmDmaTrack = NULL;
        RemoveFromAudStreamQueue(pTrack);
    }
}

// Run by ProcessAudStreamReadQueue for Stm_QueueSilence's request: clears one chunk of the buffer
// and DMAs it (silence) into the free half of every voice.
static void Stm_SendSilenceToVoices(TPerf* pTrack) {
    TPerf* pCopy = (TPerf*)(void*)pTrack;  // fake match: a redundant copy

    Mem_set(pCopy->u.stm.pBuffer, 0, sizeof(StmBlock));
    Stm_SendBlockToVoices(pCopy, Stm_SilenceDmaDoneCB, 0, 0);
}

// Once the whole stream has been sent to ARAM (uFilled up to uLength): a stream that does not loop
// is marked ended (bEnded, for Stm_Tick), a looping one counts its sent and played bytes from 0
// again.
static void Stm_CheckStreamEnd(TPerf* pTrack) {
    if (pTrack->u.stm.uFilled < pTrack->u.stm.uLength) return;
    if (pTrack->u.stm.pStream->uLoop == 0xFFFFFFFF) {
        pTrack->u.stm.flags.b.bEnded = 1;
        return;
    }
    pTrack->u.stm.uFilled = 0;
    pTrack->u.stm.uPlayed = 0;
}

// DMA callback of a stream block (Stm_ReadDoneCB): counts it as filled; after the last channel it
// checks for the stream's end (Stm_CheckStreamEnd) and frees the read queue for the next read.
static void Stm_BlockDmaDoneCB(u32 bLast) {
    TPerf* pTrack;

    pTrack = gStmDmaTrack;
    pTrack->u.stm.uFilled += 0x8000;
    if (bLast) {
        Stm_CheckStreamEnd(pTrack);
        gStmDmaTrack = NULL;
        RemoveFromAudStreamQueue(pTrack);
    }
}

// Moves the read position past a block, back to the loop point at the stream's end.
static void Stm_AdvanceReadPos(TPerf* pTrack, u32 uLen) {
    u32 uLoop;

    pTrack->u.stm.uRead += uLen;
    pTrack->u.stm.uReadPos += uLen;
    if (pTrack->u.stm.uReadPos < pTrack->u.stm.uLength) return;
    uLoop = pTrack->u.stm.pStream->uLoop;
    if (uLoop == 0xFFFFFFFF) return;
    pTrack->u.stm.uReadPos = uLoop;
}

// A disc read of nBytes into pDst is done: DMA it to the voices, unless the track moved on
// meanwhile. The file reader calls it with the request's buffer, length, track and id.
static void Stm_ReadDoneCB(void* pDst, int nBytes, TPerf* pTrack, u8 nId) {
    if (pTrack->u.stm.nReadId != nId || pTrack->pTmpl == NULL || pTrack->pTmpl->data.pPlayList == NULL ||
        pTrack->u.stm.pStream == NULL) {
        RemoveFromAudStreamQueue(pTrack);
        return;
    }
    Stm_AdvanceReadPos(pTrack, nBytes);
    Stm_SendBlockToVoices(pTrack, Stm_BlockDmaDoneCB, 0x8000, 1);
}

// Primes a streamed track (Stm_Start): takes a voice per channel (never stolen, the stream flags,
// Trk_VoiceEndCB), gives the track a new read id (never 0), clears its counts, marks it filling
// and queues the read of the stream's first half-buffer per channel. Nothing without a
// play list or stream, or when it is primed already; when a voice cannot be had it stops
// there, keeping the voices it took.
static void PrimeStreamer(TPerf* pTrack) {
    TStmPlayList* pList;
    s32 hFile;
    TVocAlloc request;
    u8 i;
    TVoice* pVoice;

    pList = pTrack->pTmpl->data.pPlayList;
    hFile = Stm_GetStreamFile();
    if (pList == NULL || pTrack->nState == PERF_STATE_FILLED) return;
    if (pTrack->u.stm.pStream == NULL) return;
    request.flags.n = 0;
    request.vols.nVolume = 0x3FFF;
    request.nStealLevel = VOC_STEAL_NEVER;
    request.pfnCallback = Trk_VoiceEndCB;
    request.flags.b.bNoReverb = 1;
    i = 0;
    request.pUser = pTrack;
    request.flags.b.bStream = 1;
    request.flags.b.bUnreadListBit2 = (pList->nId >> 2) & 1;
    for (; i < pList->nChannels; i++) {
        request.nIndex = i;
        pVoice = Voc_Alloc(&request);
        if (pVoice == NULL) return;
        pTrack->apVoices[i] = pVoice;
    }
    if (++gStmLastReadId == 0) {
        gStmLastReadId = 1;
    }
    pTrack->u.stm.uReadPos = 0;
    pTrack->u.stm.uRead = 0;
    pTrack->u.stm.uFilled = 0;
    pTrack->u.stm.uPlayed = 0;
    pTrack->bits.b.bNewVariation = 0;
    pTrack->nState = PERF_STATE_FILLING;
    pTrack->u.stm.nReadId = gStmLastReadId;
    pTrack->nVoices += pList->nChannels;
    pTrack->u.stm.flags.n = 0;
    AddToAudStreamReadQueue(hFile, pTrack->u.stm.pBuffer,
                            (pTrack->u.stm.uBufferSize >> 1) * pList->nChannels,
                            pTrack->u.stm.pStream->uOffset, Stm_ReadDoneCB, pTrack,
                            pTrack->u.stm.nReadId, 0);
}

// Sets up the stream read queue at start-up: 8 empty requests, none under way. Always returns 1.
u8 Stm_InitModule(void) {
    Mem_set(gAudStreamReadQueue.aReads, 0, sizeof(gAudStreamReadQueue.aReads));
    UQueue_Reset(&gAudStreamReadQueue.queue, gAudStreamReadQueue.aReads, 8, sizeof(AudStreamRead));
    gAudStreamReadQueue.bBusy = 0;
    return 1;
}

// A new streamed track (Trk_AllocPerf): clears its stream state (ResetStreamPerf).
void Stm_Init(TPerf* pTrack) {
    ResetStreamPerf(pTrack);
}

// Clears a track's stream state: no stream, no buffer, every count 0, no play list or stream change
// waiting (0xFF / 0xFFFF), read id 0.
static void ResetStreamPerf(TPerf* pTrack) {
    pTrack->u.stm.pStream = NULL;
    pTrack->u.stm.pBuffer = NULL;
    pTrack->u.stm.uBufferSize = 0;
    pTrack->u.stm.uReadPos = 0;
    pTrack->u.stm.uRead = 0;
    pTrack->u.stm.uFilled = 0;
    pTrack->u.stm.uPlayed = 0;
    pTrack->u.stm.uLength = 0;
    pTrack->u.stm.nLastStream = 0xFFFF;
    pTrack->u.stm.nNextStream = 0xFFFF;
    pTrack->u.stm.nNextPlayList = 0xFF;
    pTrack->u.stm.nReadId = 0;
    pTrack->u.stm.flags.n = 0;
}

// A freed streamed track (Trk_FreePerf): under the stream lock, asks for its ARAM transfers to be
// cancelled (none ever is: every transfer's owner is 0 or 1, never the track), gives its buffer back
// and clears its stream state (ResetStreamPerf).
void Stm_Exit(TPerf* pTrack) {
    AudLock_Lock("Stm_Exit");
    AudDma_CancelOwner(pTrack);
    if (pTrack->u.stm.pBuffer != NULL) {
        Ses_FreeStreamBuffer_Empty(pTrack->u.stm.pBuffer, pTrack->u.stm.uBufferSize,
                                   pTrack->pTmpl->data.pPlayList->nId);
    }
    ResetStreamPerf(pTrack);
    AudLock_Unlock("Stm_Exit");
}

// Starts a streamed track (Trk_Start), under the stream lock: primes it (PrimeStreamer) or, when it
// is primed already, starts its voices. Nothing without a play list.
void Stm_Start(TPerf* pTrack) {
    if (pTrack->pTmpl->data.pPlayList == NULL) return;
    AudLock_Lock("Stm_Start");
    if (pTrack->nState != PERF_STATE_FILLED) {
        PrimeStreamer(pTrack);
    } else {
        StartStreamVoices(pTrack);
    }
    AudLock_Unlock("Stm_Start");
}

// Stops a streamed track (Trk_Stop): drops its waiting changes, and read id 0 makes the reads still
// under way be ignored (Stm_ReadDoneCB).
void Stm_Stop(TPerf* pTrack) {
    Stm_FlushQueue(pTrack);
    pTrack->u.stm.nReadId = 0;
}

// Once a frame (Trk_Tick), under the stream lock: resumes the voices paused by a disc error once
// the drive is fine; a filling track starts its voices once its first blocks are in ARAM;
// a playing or stopping one counts the bytes played and pauses its voices while playing is about to
// catch up with the data sent (bStarved), resuming them after. When the voices start and each time
// a half of their ARAM buffers is free, it queues silence after a stream that has ended, stops the
// voices once that silence is in (a stream that does not loop), or, unless stopping, queues the
// next read. Then it starts the queued reads, and a stopped track with a waiting change
// (CheckQueue) is started again. Returns 0 once the track has stopped.
u8 Stm_Tick(TPerf* pTrack) {
    u8 bFeed;
    TStmPlayList* pList;
    TVoice** ppVoice;
    int i;
    u32 uOld;
    u32 uFull;
    u32 uLen;
    u8 bBehind;
    u32 uPos;
    u32 uThreshold;

    bFeed = 0;
    AudLock_Lock("Stm_Tick");
    pList = pTrack->pTmpl->data.pPlayList;
    if (DVDGetDriveStatus() == DVD_STATE_END) {
        for (i = 0; i < pList->nChannels; i++) {
            if (pTrack->apVoices[i] != NULL && pTrack->apVoices[i]->flags.b.bHeld) {
                pTrack->apVoices[i]->flags.b.bHeld = 0;
                Voc_Pause(pTrack->apVoices[i], 0);
            }
        }
    }
    switch (pTrack->nState) {
    case PERF_STATE_FILLING:
        uFull = pList->nChannels * STMBLOCK_DATA_SIZE;
        uFull = pTrack->u.stm.uLength <= uFull ? pTrack->u.stm.uLength : uFull;
        if (pTrack->u.stm.uFilled != 0 && pTrack->u.stm.uFilled >= uFull) {
            if (pTrack->u.stm.flags.b.bHold) {
                bFeed = 1;
                pTrack->u.stm.flags.b.bHold = 0;
                pTrack->nState = PERF_STATE_FILLED;
            } else {
                bFeed = 1;
                StartStreamVoices(pTrack);
            }
        }
        break;
    case PERF_STATE_STOPPING:
    case PERF_STATE_PLAYING:
        ppVoice = pTrack->apVoices;
        if (*ppVoice == NULL) break;
        uOld = (*ppVoice)->uPlayPos;
        bFeed = Voc_CheckStreamHalfDone(*ppVoice, &uPos);
        if (uOld != 0) {
            pTrack->u.stm.uPlayed += (*ppVoice)->uPlayPos - uOld;
            if ((*ppVoice)->uPlayPos < uOld) {
                pTrack->u.stm.uPlayed += ARAM_STREAM_BUFFER_SIZE;
            }
        }
        if (bFeed) break;
        uThreshold = pTrack->u.stm.uFilled >> 15;
        uThreshold /= pList->nChannels;
        bBehind = 0;
        if (pTrack->u.stm.uPlayed > uThreshold * STMBLOCK_DATA_SIZE - 0xCB3) {
            bBehind = 1;
        }
        if (bBehind) {
            if (!pTrack->u.stm.flags.b.bStarved) {
                pTrack->u.stm.flags.b.bStarved = 1;
                for (i = 0; i < pList->nChannels; i++) {
                    Voc_Pause(ppVoice[i], 1);
                }
            }
        } else if (pTrack->u.stm.flags.b.bStarved) {
            pTrack->u.stm.flags.b.bStarved = 0;
            for (i = 0; i < pList->nChannels; i++) {
                Voc_Pause(ppVoice[i], 0);
            }
        }
        break;
    }
    if (bFeed) {
        if (pTrack->u.stm.flags.b.bEnded) {
            if (Stm_QueueSilence(pTrack)) {
                pTrack->u.stm.flags.b.bEnded = 0;
                pTrack->u.stm.flags.b.bSilenceQueued = 1;
            }
        } else if (pTrack->u.stm.flags.b.bSilenceQueued) {
            pTrack->u.stm.flags.b.bSilenceQueued = 0;
            if (pTrack->u.stm.pStream->uLoop == 0xFFFFFFFF) {
                Trk_StopAllVoices(pTrack, TRK_STOP_NOW);
            } else {
                pTrack->u.stm.uFilled = 0;
            }
        } else if (pTrack->nState != PERF_STATE_STOPPING) {
            s32 hFile = Stm_GetStreamFile();
            // fake match: volatile on the three reads below, for the original's load order
            u32 uCap = pList->nChannels << 15;
            TStmPlayListEntry* pStream = ((volatile TPerf*)pTrack)->u.stm.pStream;
            u32 uReadPos = ((volatile TPerf*)pTrack)->u.stm.uReadPos;
            u32 uOffset = ((volatile TStmPlayListEntry*)pStream)->uOffset + uReadPos;
            u8* pBuffer = pTrack->u.stm.pBuffer;
            uLen = pTrack->u.stm.uLength - uReadPos;
            uLen = MIN(uCap, uLen);
            AddToAudStreamReadQueue(hFile, pBuffer, uLen, uOffset, Stm_ReadDoneCB, pTrack,
                                    pTrack->u.stm.nReadId, 0);
        }
    }
    ProcessAudStreamReadQueue();
    AudLock_Unlock("Stm_Tick");
    if (pTrack->nState == PERF_STATE_STOPPED && CheckQueue(pTrack)) {
        Stm_Start(pTrack);
    }
    return pTrack->nState != PERF_STATE_STOPPED;
}

// Switches a streamed track to play list nPlayList; once it has started, and until it has stopped, the
// change waits (CheckQueue). A new play list takes a new buffer and is written into the template itself,
// with its channel count, so it holds for every track of that sound.
void Stm_SetPlayList(TPerf* pTrack, u8 nPlayList) {
    TTrack* pTmpl;
    u8 nOld;
    TStmPlayList* pList;
    TStmPlayList* pOld;
    u32 uSize;
    u8* pBuffer;

    nOld = 0;
    pTmpl = pTrack->pTmpl;
    AudLock_Lock("Stm_SetPlayList");
    if (pTrack->nState > PERF_STATE_STOPPED) {
        pTrack->u.stm.nNextPlayList = nPlayList;
    } else {
        pList = Ses_GetStreamPlayList(nPlayList);
        if (pTrack->nState == PERF_STATE_STOPPED) {
            pOld = pTmpl->data.pPlayList;
            nOld = pOld->nId;
        } else {
            pOld = NULL;
        }
        if (pList != pOld) {
            uSize = Ses_GetStreamBufferSize(pList->nId);
            if (pTrack->u.stm.pBuffer != NULL) {
                Ses_FreeStreamBuffer_Empty(pTrack->u.stm.pBuffer, pTrack->u.stm.uBufferSize, nOld);
            }
            pBuffer = Ses_GetStreamBuffer(uSize, pList->nId);
            pTmpl->data.pPlayList = pList;
            pTrack->u.stm.pBuffer = pBuffer;
            pTrack->u.stm.uBufferSize = uSize;
            pTmpl->nChannels = pList->nChannels;
        }
    }
    AudLock_Unlock("Stm_SetPlayList");
}

// Picks the stream to play (0xFFFE: a random one, not the last one again) and its length. Once the track
// has started, and until it has stopped, the stream waits for the next start; COMMENT_PLAY_NOW lets the
// voices fade out to bring that on, and COMMENT_PLAY_IF_IDLE cancels every waiting change instead.
void Stm_SetStream(TPerf* pTrack, u16 nStream, EStmPlayMode mode) {
    TTrack* pTmpl;
    TStmPlayList* pList;

    pTmpl = pTrack->pTmpl;
    AudLock_Lock("Stm_SetStream");
    if (pTrack->nState > PERF_STATE_STOPPED) {
        if (mode != COMMENT_PLAY_IF_IDLE) {
            if (mode == COMMENT_PLAY_NOW) {
                Trk_StopAllVoices(pTrack, TRK_STOP_RELEASE);
            }
            pTrack->u.stm.nNextStream = nStream;
        } else {
            pTrack->u.stm.nNextStream = 0xFFFF;
            pTrack->u.stm.nNextPlayList = 0xFF;
        }
    } else {
        pList = pTmpl->data.pPlayList;
        if (pList != NULL) {
            if (nStream == 0xFFFE) {
                nStream = Aud_RandomBelow(pList->nStreams);
                if (nStream == pTrack->u.stm.nLastStream) {
                    nStream++;
                    if (nStream >= pList->nStreams) {
                        nStream = 0;
                    }
                }
                pTrack->u.stm.nLastStream = nStream;
            }
            pTrack->u.stm.pStream = Ses_GetStreamFromPlayList(pList, nStream, &pTrack->u.stm.uLength);
        }
    }
    AudLock_Unlock("Stm_SetStream");
}

// Drops a streamed track's waiting play list and stream changes.
static void Stm_FlushQueue(TPerf* pTrack) {
    pTrack->u.stm.nNextPlayList = 0xFF;
    pTrack->u.stm.nNextStream = 0xFFFF;
}

// The stream file's handle (hlaudsession.c opens /AudioStm_GC.sab).
static s32 Stm_GetStreamFile(void) {
    return gSesStreamFile;
}
