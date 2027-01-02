// hlaudtrackstm.c: the tracks that stream from the disc (/AudioStm_GC.sab), such as the music and the
// commentary. Each block read goes to the half of the voices' looping ARAM buffers they are not playing.
// Voices about to run out pause until more is in, and a stream that does not loop ends with silence.

#include "core/audtrack.h"
#include "core/audhardware.h"

static void Stm_SendSilenceToVoices(void* pTrack);
static void ResetStreamPerf(TPerf* pperf);
static void Stm_FlushQueue(TPerf* pperf);
static s32  Stm_GetStreamFile(void);
static void RemoveFromAudStreamQueue(TPerf* pperf);
static void Stm_ReadDoneCB(void* pDst, int nBytes, TPerf* pperf, u8 nId);

AudStreamQueue gAudStreamReadQueue;     // the disc reads waiting and the one under way
TPerf* gpStmDmaTrack;                   // the track whose blocks are on their way to ARAM
u8 gStmLastReadId;                      // the last read id handed out

// Gives a stopped track the play list and stream that were waiting for it to stop. 1 if it took either: it is
// to start again.
static u8 CheckQueue(TPerf* pperf) {
    u8 restart;

    restart = 0;
    if (pperf->u.stm.nNextPlayList != STM_PLAYLIST_NONE) {
        Stm_SetPlayList(pperf, pperf->u.stm.nNextPlayList);
        restart = 1;
        pperf->u.stm.nNextPlayList = STM_PLAYLIST_NONE;
    }
    if (pperf->u.stm.nNextStream != STM_STREAM_NONE) {
        if (pperf->pTmpl->data.pPlayList != NULL) {
            Stm_SetStream(pperf, pperf->u.stm.nNextStream, COMMENT_PLAY_NEXT);
            restart = 1;
        }
        pperf->u.stm.nNextStream = STM_STREAM_NONE;
    }
    return restart;
}

// Starts a track's voices, its first blocks being in: each plays its whole ARAM buffer round and round. The
// music fades out slower than other streams when it is stopped. The volume worked out here is not used:
// Trk_Render sets it.
static void StartStreamVoices(TPerf* pperf) {
    TStmPlayList* plist;
    u8 bSlowRelease;
    u8 i;

    plist = pperf->pTmpl->data.pPlayList;
    audfrac_Mul(pperf->fVolume, Mas_GetSubmix(plist->nSubmix));
    bSlowRelease = plist->nSubmix == MAS_SUBMIX_MUSIC;
    for (i = 0; i < plist->nChannels; i++) {
        Voc_StartStream(pperf->apVoices[i], ARAM_STREAM_BUFFER_SIZE, plist->nSampleRate, bSlowRelease);
    }
    pperf->nState = PERF_STATE_PLAYING;
}

// Queues a disc read; pfnDone gets the track and nId once it is in. 0 when the queue is full.
static u8 AddToAudStreamReadQueue(s32 hFile, u8* pDst, u32 uLen, u32 uOffset,
                                  void (*pfnDone)(void* pDst, int nBytes, TPerf* pperf, u8 nId),
                                  TPerf* pperf, u8 nId, u8 bLegacy) {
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
        pRead->pTrack = pperf;
        pRead->nId = nId;
        pRead->bLegacy = bLegacy;
        pRead->bSilence = 0;
    }
    AudLock_UnlockReadQueue("AddToAudStreamReadQueue");
    return bQueued;
}

// Queues a block of silence for a track's voices behind the reads. 0 when the queue is full.
static u8 Stm_QueueSilence(TPerf* pperf) {
    u8 bQueued;
    AudStreamRead* pRead;

    bQueued = 0;
    AudLock_LockReadQueue("AddToAudStreamReadQueue");
    if (gAudStreamReadQueue.queue.nCount + 1 <= gAudStreamReadQueue.queue.nMax) {
        pRead = (AudStreamRead*)UQueue_Push(&gAudStreamReadQueue.queue);
        memset(pRead, 0, sizeof(AudStreamRead));
        pRead->pTrack = pperf;
        bQueued = 1;
        pRead->bSilence = 1;
    }
    AudLock_UnlockReadQueue("AddToAudStreamReadQueue");
    return bQueued;
}

// The oldest request is done: the next one can start.
static void RemoveFromAudStreamQueue(TPerf* pperf) {
    AudLock_LockReadQueue("RemoveFromAudStreamQueue");
    UQueue_Pop(&gAudStreamReadQueue.queue);
    gAudStreamReadQueue.bBusy = 0;
    AudLock_UnlockReadQueue("RemoveFromAudStreamQueue");
}

// Starts the oldest request unless one is under way.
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

// Sends a block from the track's buffer to each of its voices, into the half of its ARAM buffer it is not
// playing. The voices' blocks lie uStep bytes apart (0: all get the same one). pfnDone is called after each
// with whether it was the last channel's. bSkipEmpty makes no difference: a channel without a voice is always
// passed over.
static void Stm_SendBlockToVoices(TPerf* pperf, void (*pfnDone)(u32 bLast), u32 uStep, u8 bSkipEmpty) {
    u8 i;
    u8* pSrc;
    TStmPlayList* plist;
    TVoice* pv;
    u8 nChannels;
    u32 uAram;

    i = 0;
    pSrc = pperf->u.stm.pBuffer;
    plist = pperf->pTmpl->data.pPlayList;
    gpStmDmaTrack = pperf;
    while (i < (nChannels = plist->nChannels)) {
        pv = pperf->apVoices[i];
        if ((!bSkipEmpty || pv != NULL) && pv != NULL) {
            uAram = pv->uAram + pv->flags.b.bHalf * STMBLOCK_DATA_SIZE;
            HwVoice_SetStreamDecoder(pv->nHwVoice, (StmBlock*)pSrc, sizeof(StmBlock), pv->flags.b.bHalf);
            AudDma_ToAram(uAram, ((StmBlock*)pSrc)->aData, STMBLOCK_DATA_SIZE, pfnDone, i == nChannels - 1);
            pSrc += uStep;
            pv->flags.b.bHalf ^= 1;
        }
        i++;
    }
}

// A voice's silence is in ARAM; after the last one the next request can start.
static void Stm_SilenceDmaDoneCB(u32 bLast) {
    TPerf* pperf;

    pperf = gpStmDmaTrack;
    pperf->u.stm.uFilled += sizeof(StmBlock);
    if (bLast) {
        gpStmDmaTrack = NULL;
        RemoveFromAudStreamQueue(pperf);
    }
}

// Runs a request of Stm_QueueSilence: clears one block of the track's buffer and sends it to every voice.
static void Stm_SendSilenceToVoices(void* pTrack) {
    TPerf* pperf = pTrack;

    Mem_set(pperf->u.stm.pBuffer, 0, sizeof(StmBlock));
    Stm_SendBlockToVoices(pperf, Stm_SilenceDmaDoneCB, 0, 0);
}

// Once all of a stream is in ARAM, notes its end for Stm_Tick, or starts counting again if it loops.
static void Stm_CheckStreamEnd(TPerf* pperf) {
    if (pperf->u.stm.uFilled < pperf->u.stm.uLength) return;
    if (pperf->u.stm.pStream->uLoop == STM_LOOP_NONE) {
        pperf->u.stm.flags.b.bEnded = 1;
        return;
    }
    pperf->u.stm.uFilled = 0;
    pperf->u.stm.uPlayed = 0;
}

// A voice's block of the stream is in ARAM; after the last one the next request can start.
static void Stm_BlockDmaDoneCB(u32 bLast) {
    TPerf* pperf;

    pperf = gpStmDmaTrack;
    pperf->u.stm.uFilled += sizeof(StmBlock);
    if (bLast) {
        Stm_CheckStreamEnd(pperf);
        gpStmDmaTrack = NULL;
        RemoveFromAudStreamQueue(pperf);
    }
}

// Moves the read position past a block, and from the stream's end back to where it loops.
static void Stm_AdvanceReadPos(TPerf* pperf, u32 uLen) {
    u32 uLoop;

    pperf->u.stm.uRead += uLen;
    pperf->u.stm.uReadPos += uLen;
    if (pperf->u.stm.uReadPos < pperf->u.stm.uLength) return;
    uLoop = pperf->u.stm.pStream->uLoop;
    if (uLoop == STM_LOOP_NONE) return;
    pperf->u.stm.uReadPos = uLoop;
}

// A read is in the track's buffer: sends it on to the voices, unless Stm_Stop has stopped the track, or it
// has been freed or started again, since it was asked for.
static void Stm_ReadDoneCB(void* pDst, int nBytes, TPerf* pperf, u8 nId) {
    if (pperf->u.stm.nReadId != nId || pperf->pTmpl == NULL || pperf->pTmpl->data.pPlayList == NULL ||
        pperf->u.stm.pStream == NULL) {
        RemoveFromAudStreamQueue(pperf);
        return;
    }
    Stm_AdvanceReadPos(pperf, nBytes);
    Stm_SendBlockToVoices(pperf, Stm_BlockDmaDoneCB, sizeof(StmBlock), 1);
}

// Takes a voice per channel for the track's stream and queues the read of its first block for each; the
// voices start once those are in (Stm_Tick). Does nothing without a play list or a stream. When a voice can't
// be had it gives up, keeping those it took.
static void PrimeStreamer(TPerf* pperf) {
    TStmPlayList* plist;
    s32 hFile;
    TVocAlloc vocalloc;
    u8 i;
    TVoice* pv;

    plist = pperf->pTmpl->data.pPlayList;
    hFile = Stm_GetStreamFile();
    if (plist == NULL || pperf->nState == PERF_STATE_FILLED) return;
    if (pperf->u.stm.pStream == NULL) return;
    vocalloc.flags.n = 0;
    vocalloc.vols.nVolume = VOLUME_MAX;
    vocalloc.nStealLevel = VOC_STEAL_NEVER;
    vocalloc.pfnCallback = Trk_VoiceEndCB;
    vocalloc.flags.b.bNoReverb = 1;
    i = 0;
    vocalloc.pUser = pperf;
    vocalloc.flags.b.bStream = 1;
    vocalloc.flags.b.bUnreadListBit2 = (plist->nId >> 2) & 1;
    for (; i < plist->nChannels; i++) {
        vocalloc.nIndex = i;
        pv = Voc_Alloc(&vocalloc);
        if (pv == NULL) return;
        pperf->apVoices[i] = pv;
    }
    if (++gStmLastReadId == STM_READ_NONE) {
        gStmLastReadId = 1;
    }
    pperf->u.stm.uReadPos = 0;
    pperf->u.stm.uRead = 0;
    pperf->u.stm.uFilled = 0;
    pperf->u.stm.uPlayed = 0;
    pperf->bits.b.bNewVariation = 0;
    pperf->nState = PERF_STATE_FILLING;
    pperf->u.stm.nReadId = gStmLastReadId;
    pperf->nVoices += plist->nChannels;
    pperf->u.stm.flags.n = 0;
    AddToAudStreamReadQueue(hFile, pperf->u.stm.pBuffer,
                            (pperf->u.stm.uBufferSize >> 1) * plist->nChannels,
                            pperf->u.stm.pStream->uOffset, Stm_ReadDoneCB, pperf,
                            pperf->u.stm.nReadId, 0);
}

// The streamer's start-up step: empties the read queue.
u8 Stm_InitModule(void) {
    Mem_set(gAudStreamReadQueue.aReads, 0, sizeof(gAudStreamReadQueue.aReads));
    UQueue_Reset(&gAudStreamReadQueue.queue, gAudStreamReadQueue.aReads, STM_NUM_READS,
                 sizeof(AudStreamRead));
    gAudStreamReadQueue.bBusy = 0;
    return 1;
}

// Sets up the streamer's part of a track just taken from the pool.
void Stm_Init(TPerf* pperf) {
    ResetStreamPerf(pperf);
}

static void ResetStreamPerf(TPerf* pperf) {
    pperf->u.stm.pStream = NULL;
    pperf->u.stm.pBuffer = NULL;
    pperf->u.stm.uBufferSize = 0;
    pperf->u.stm.uReadPos = 0;
    pperf->u.stm.uRead = 0;
    pperf->u.stm.uFilled = 0;
    pperf->u.stm.uPlayed = 0;
    pperf->u.stm.uLength = 0;
    pperf->u.stm.nLastStream = STM_STREAM_NONE;
    pperf->u.stm.nNextStream = STM_STREAM_NONE;
    pperf->u.stm.nNextPlayList = STM_PLAYLIST_NONE;
    pperf->u.stm.nReadId = STM_READ_NONE;
    pperf->u.stm.flags.n = 0;
}

// Clears the streamer's part of a track being freed, and gives its buffer back.
void Stm_Exit(TPerf* pperf) {
    AudLock_Lock("Stm_Exit");
    AudDma_CancelOwner(pperf);
    if (pperf->u.stm.pBuffer != NULL) {
        Ses_FreeStreamBuffer_Empty(pperf->u.stm.pBuffer, pperf->u.stm.uBufferSize,
                                   pperf->pTmpl->data.pPlayList->nId);
    }
    ResetStreamPerf(pperf);
    AudLock_Unlock("Stm_Exit");
}

// Starts a track's stream: it plays once its first blocks are in.
void Stm_Start(TPerf* pperf) {
    if (pperf->pTmpl->data.pPlayList == NULL) return;
    AudLock_Lock("Stm_Start");
    if (pperf->nState != PERF_STATE_FILLED) {
        PrimeStreamer(pperf);
    } else {
        StartStreamVoices(pperf);
    }
    AudLock_Unlock("Stm_Start");
}

// Drops a track's waiting changes and has any read still under way ignored.
void Stm_Stop(TPerf* pperf) {
    Stm_FlushQueue(pperf);
    pperf->u.stm.nReadId = STM_READ_NONE;
}

// Runs a streamed track for one frame. It resumes voices left paused by Voc_PauseAll once the disc drive
// is fine, and starts them once their first blocks are in. While they play it pauses them when they have
// almost caught up with what has been read. As they start, and each time a half of their buffers has been
// played, it queues the next read, unless the track is stopping; at the stream's end it queues silence
// instead, and the time after that it stops the voices. A stopped track with a play list or stream waiting
// is started again. Returns 0 once it has stopped for good.
u8 Stm_Tick(TPerf* pperf) {
    u8 bFeed;
    TStmPlayList* plist;
    TVoice** ppv;
    int i;
    u32 uOld;
    u32 uFull;
    u32 uLen;
    u8 bBehind;
    u32 uPos;
    u32 uThreshold;

    bFeed = 0;
    AudLock_Lock("Stm_Tick");
    plist = pperf->pTmpl->data.pPlayList;
    if (DVDGetDriveStatus() == DVD_STATE_END) {
        for (i = 0; i < plist->nChannels; i++) {
            if (pperf->apVoices[i] != NULL && pperf->apVoices[i]->flags.b.bHeld) {
                pperf->apVoices[i]->flags.b.bHeld = 0;
                Voc_Pause(pperf->apVoices[i], 0);
            }
        }
    }
    switch (pperf->nState) {
    case PERF_STATE_FILLING:
        uFull = plist->nChannels * STMBLOCK_DATA_SIZE;
        uFull = pperf->u.stm.uLength <= uFull ? pperf->u.stm.uLength : uFull;
        if (pperf->u.stm.uFilled != 0 && pperf->u.stm.uFilled >= uFull) {
            if (pperf->u.stm.flags.b.bHold) {
                bFeed = 1;
                pperf->u.stm.flags.b.bHold = 0;
                pperf->nState = PERF_STATE_FILLED;
            } else {
                bFeed = 1;
                StartStreamVoices(pperf);
            }
        }
        break;
    case PERF_STATE_STOPPING:
    case PERF_STATE_PLAYING:
        ppv = pperf->apVoices;
        if (*ppv == NULL) break;
        uOld = (*ppv)->uPlayPos;
        bFeed = Voc_CheckStreamHalfDone(*ppv, &uPos);
        if (uOld != 0) {
            pperf->u.stm.uPlayed += (*ppv)->uPlayPos - uOld;
            if ((*ppv)->uPlayPos < uOld) {
                pperf->u.stm.uPlayed += ARAM_STREAM_BUFFER_SIZE;
            }
        }
        if (bFeed) break;
        uThreshold = pperf->u.stm.uFilled / sizeof(StmBlock);
        uThreshold /= plist->nChannels;
        bBehind = 0;
        if (pperf->u.stm.uPlayed > uThreshold * STMBLOCK_DATA_SIZE - 0xCB3) {
            bBehind = 1;
        }
        if (bBehind) {
            if (!pperf->u.stm.flags.b.bStarved) {
                pperf->u.stm.flags.b.bStarved = 1;
                for (i = 0; i < plist->nChannels; i++) {
                    Voc_Pause(ppv[i], 1);
                }
            }
        } else if (pperf->u.stm.flags.b.bStarved) {
            pperf->u.stm.flags.b.bStarved = 0;
            for (i = 0; i < plist->nChannels; i++) {
                Voc_Pause(ppv[i], 0);
            }
        }
        break;
    }
    if (bFeed) {
        if (pperf->u.stm.flags.b.bEnded) {
            if (Stm_QueueSilence(pperf)) {
                pperf->u.stm.flags.b.bEnded = 0;
                pperf->u.stm.flags.b.bSilenceQueued = 1;
            }
        } else if (pperf->u.stm.flags.b.bSilenceQueued) {
            pperf->u.stm.flags.b.bSilenceQueued = 0;
            if (pperf->u.stm.pStream->uLoop == STM_LOOP_NONE) {
                Trk_StopAllVoices(pperf, TRK_STOP_NOW);
            } else {
                pperf->u.stm.uFilled = 0;
            }
        } else if (pperf->nState != PERF_STATE_STOPPING) {
            s32 hFile = Stm_GetStreamFile();
            // fake match: volatile on the next three reads, for their order
            u32 uCap = plist->nChannels * sizeof(StmBlock);
            TStmPlayListEntry* pStream = ((volatile TPerf*)pperf)->u.stm.pStream;
            u32 uReadPos = ((volatile TPerf*)pperf)->u.stm.uReadPos;
            u32 uOffset = ((volatile TStmPlayListEntry*)pStream)->uOffset + uReadPos;
            u8* pBuffer = pperf->u.stm.pBuffer;
            uLen = pperf->u.stm.uLength - uReadPos;
            uLen = MIN(uCap, uLen);
            AddToAudStreamReadQueue(hFile, pBuffer, uLen, uOffset, Stm_ReadDoneCB, pperf,
                                    pperf->u.stm.nReadId, 0);
        }
    }
    ProcessAudStreamReadQueue();
    AudLock_Unlock("Stm_Tick");
    if (pperf->nState == PERF_STATE_STOPPED && CheckQueue(pperf)) {
        Stm_Start(pperf);
    }
    return pperf->nState != PERF_STATE_STOPPED;
}

// Gives a track play list playlistID, with a buffer for it. The list goes into the template, so it is every
// track's that plays it. A track that has started takes the list once it has stopped.
void Stm_SetPlayList(TPerf* pperf, u8 playlistID) {
    TTrack* ptrk;
    u8 nOldID;
    TStmPlayList* pnewlist;
    TStmPlayList* poldlist;
    u32 uSize;
    u8* pBuffer;

    nOldID = 0;
    ptrk = pperf->pTmpl;
    AudLock_Lock("Stm_SetPlayList");
    if (pperf->nState > PERF_STATE_STOPPED) {
        pperf->u.stm.nNextPlayList = playlistID;
    } else {
        pnewlist = Ses_GetStreamPlayList(playlistID);
        if (pperf->nState == PERF_STATE_STOPPED) {
            poldlist = ptrk->data.pPlayList;
            nOldID = poldlist->nId;
        } else {
            poldlist = NULL;
        }
        if (pnewlist != poldlist) {
            uSize = Ses_GetStreamBufferSize(pnewlist->nId);
            if (pperf->u.stm.pBuffer != NULL) {
                Ses_FreeStreamBuffer_Empty(pperf->u.stm.pBuffer, pperf->u.stm.uBufferSize, nOldID);
            }
            pBuffer = Ses_GetStreamBuffer(uSize, pnewlist->nId);
            ptrk->data.pPlayList = pnewlist;
            pperf->u.stm.pBuffer = pBuffer;
            pperf->u.stm.uBufferSize = uSize;
            ptrk->nChannels = pnewlist->nChannels;
        }
    }
    AudLock_Unlock("Stm_SetPlayList");
}

// Gives a track stream streamID of its play list; STM_STREAM_RANDOM picks one, and not the last
// one again if the list has others. A track that has started plays it once it has stopped. COMMENT_PLAY_NOW
// has its voices fade out to bring that on, and COMMENT_PLAY_IF_IDLE drops the stream and whatever else was
// waiting.
void Stm_SetStream(TPerf* pperf, u16 streamID, EStmPlayMode mode) {
    TTrack* ptrk;
    TStmPlayList* plist;

    ptrk = pperf->pTmpl;
    AudLock_Lock("Stm_SetStream");
    if (pperf->nState > PERF_STATE_STOPPED) {
        if (mode != COMMENT_PLAY_IF_IDLE) {
            if (mode == COMMENT_PLAY_NOW) {
                Trk_StopAllVoices(pperf, TRK_STOP_RELEASE);
            }
            pperf->u.stm.nNextStream = streamID;
        } else {
            pperf->u.stm.nNextStream = STM_STREAM_NONE;
            pperf->u.stm.nNextPlayList = STM_PLAYLIST_NONE;
        }
    } else {
        plist = ptrk->data.pPlayList;
        if (plist != NULL) {
            if (streamID == STM_STREAM_RANDOM) {
                streamID = Aud_RandomBelow(plist->nStreams);
                if (streamID == pperf->u.stm.nLastStream) {
                    streamID++;
                    if (streamID >= plist->nStreams) {
                        streamID = 0;
                    }
                }
                pperf->u.stm.nLastStream = streamID;
            }
            pperf->u.stm.pStream = Ses_GetStreamFromPlayList(plist, streamID, &pperf->u.stm.uLength);
        }
    }
    AudLock_Unlock("Stm_SetStream");
}

// Drops a track's waiting play list and stream.
static void Stm_FlushQueue(TPerf* pperf) {
    pperf->u.stm.nNextPlayList = STM_PLAYLIST_NONE;
    pperf->u.stm.nNextStream = STM_STREAM_NONE;
}

static s32 Stm_GetStreamFile(void) {
    return gSesStreamFile;
}
