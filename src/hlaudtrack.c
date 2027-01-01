// hlaudtrack.c: the sound engine's tracks ("perfs"), each playing one track of a sound source's sound,
// sequenced (hlaudtrackseq.c) or streamed from disc (hlaudtrackstm.c). Once a frame each is run and its
// voices are set to its volume, pan and pitch. When all 32 are in use the quietest placed one is stolen.

#include "core/audtrack.h"

TListDbl gTrkPerfLists[PERFLIST_NUM];   // the tracks in use

TPerf* gpTrkPerfs;                      // the TRK_NUM_PERFS tracks
TPool gTrkPerfPool;                     // the free ones

static void Trk_Start(TPerf* pperf);
static void Trk_Stop(TPerf* pperf);
static u8 Trk_Tick(TPerf* pperf);
static void Trk_Render(TPerf* pperf);
static void Seq_SelectVariation(TPerf* pperf, u8 var);
static u8 Mas_IsChanMuted(u8 chan);

// Sets a placed track's voices: attn and its distance give the volume, the sound's place the pans, and
// the doppler pitch goes into the pitch.
static void TrkRender3D(TEmitInst* pemit, TPerf* pperf, f32 attn) {
    TVocMod vocmod;
    TVoice** ppv;
    TVoice** ppvend;
    TVoice* pv;
    f32 pitch;

    ppv = pperf->apVoices;
    ppvend = &pperf->apVoices[pperf->pTmpl->nChannels];
    attn = audfrac_Mul(pperf->fDistAttn, attn);
    pitch = audfrac_Mul(pemit->fPitch, pperf->fPitch);
    vocmod.flags.n = 0;
    vocmod.flags.b.bVolume = 1;
    vocmod.flags.b.bPitch = 1;
    vocmod.fPitch = pitch;
    for (; ppv < ppvend; ppv++) {
        pv = *ppv;
        if (pv != NULL) {
            vocmod.nVolume = audfrac_Mul(attn, pv->nVolume << 7);
            vocmod.nPan = 64.0f * pemit->fPan + 64.0f;
            vocmod.nSPan = 64.0f * pemit->fPanDepth + 64.0f;
            Voc_Render(pv, &vocmod);
        }
    }
}

// Sets the voices of a track that is not placed: a single channel in the center, more of them left and
// right in turn.
static void TrkRenderStereo(TEmitInst* pemit, TPerf* pperf, f32 attn) {
    TVocMod vocmod;
    TVoice** ppv;
    TVoice** ppvend;
    TVoice* pv;
    u8 bMono;
    s8 chan;
    u8 nChannels;

    nChannels = pperf->pTmpl->nChannels;
    vocmod.flags.n = 0;
    ppv = pperf->apVoices;
    ppvend = &pperf->apVoices[nChannels];
    vocmod.flags.b.bVolume = 1;
    chan = 0;
    bMono = nChannels == 1;
    vocmod.flags.b.bPitch = 1;
    vocmod.fPitch = pperf->fPitch;
    for (; ppv < ppvend; ppv++) {
        pv = *ppv;
        if (pv != NULL) {
            vocmod.nVolume = audfrac_Mul(pv->nVolume << 7, attn);
            vocmod.nPan = bMono ? 0x40 : chan ? 0x7F : 0;
            vocmod.nSPan = 0x7F;
            Voc_Render(pv, &vocmod);
        }
        chan ^= 1;
    }
}

// Puts a placed track into PERFLIST_WORLD, loudest by distance first: in front of the first quieter
// track, else at the end.
static void InsertSortWorldPerf(TPerf* pperf) {
    TPerf* pperfdest;
    TListDbl* pperflist;

    pperfdest = (TPerf*)gTrkPerfLists[PERFLIST_WORLD].pHead;
    pperflist = &gTrkPerfLists[PERFLIST_WORLD];
    if (pperfdest == NULL) {
        UList_PushTail(pperflist, &pperf->link);
    }
    while (pperfdest != NULL) {
        if (pperfdest->fDistAttn < pperf->fDistAttn) {
            UList_InsertAt(pperflist, &pperf->link, &pperfdest->link);
            return;
        }
        if (pperfdest->link.pNext == NULL) {
            UList_PushTail(pperflist, &pperf->link);
            return;
        }
        pperfdest = (TPerf*)pperfdest->link.pNext;
    }
}

// The tracks' start-up step: takes them from the sound engine's memory, all free, then sets up the
// sequencer and the streamer. 0 when a step fails.
u8 Trk_InitModule(void) {
    u8 ok;
    u8 iPerf;

    ok = 0;
    gpTrkPerfs = AudMem_Alloc(TRK_NUM_PERFS * sizeof(TPerf));
    if (gpTrkPerfs != NULL) {
        Mem_set(gpTrkPerfs, 0, TRK_NUM_PERFS * sizeof(TPerf));
        for (iPerf = 0; iPerf < TRK_NUM_PERFS; iPerf++) {
            gpTrkPerfs[iPerf].nUnreadIndex = iPerf;
            gpTrkPerfs[iPerf].nState = PERF_STATE_FREE;
        }
        UPool_Init(&gTrkPerfPool, gpTrkPerfs, TRK_NUM_PERFS, sizeof(TPerf));
        UList_Reset(&gTrkPerfLists[PERFLIST_PLAIN], TRK_NUM_PERFS);
        UList_Reset(&gTrkPerfLists[PERFLIST_WORLD], TRK_NUM_PERFS);
        ok = Seq_InitModule();
        if (ok) {
            ok = Stm_InitModule();
        }
    }
    return ok;
}

// The tracks' part of starting a sound session: frees every one. Always 1.
u8 Trk_InitSession(u8 sessID, u8 subsessID) {
    s32 listID;
    TListDbl* pperflist;
    TPerf* pperf;

    for (listID = 0, pperflist = gTrkPerfLists; listID < PERFLIST_NUM; listID++, pperflist++) {
        pperf = (TPerf*)pperflist->pHead;
        while (pperf != NULL) {
            Trk_FreePerf(pperf);
            // freeing overwrites the link's pPrev only
            pperf = (TPerf*)pperf->link.pNext;
        }
    }
    return 1;
}

// The tracks' part of ending a sound session: nothing to do.
void Trk_ExitSession(void) {
}

// Runs and renders every track once a frame, once the engine and bank 0 are ready, and frees the ones
// that have stopped. A track taken but never started is freed the second time it is seen. While the
// sound is paused only the tracks of submix channel 0 run, without the ambience's (sound 8).
void Trk_Cycle(void) {
    s32 listID;
    TListDbl* pperflist;
    TPerf* pperf;
    TTrack* ptrk;

    pperflist = gTrkPerfLists;
    if ((gSesFlags & SES_READY) != SES_READY) return;
    for (listID = 0; listID < PERFLIST_NUM; listID++, pperflist++) {
        pperf = (TPerf*)pperflist->pHead;
        while (pperf != NULL) {
            ptrk = pperf->pTmpl;
            if (pperf->nState == PERF_STATE_ALLOCATED) {
                if (pperf->bits.b.bSeen) {
                    Trk_FreePerf(pperf);
                } else {
                    pperf->bits.b.bSeen = 1;
                }
            } else if (!(gSesFlags & SES_PAUSED) ||
                       (ptrk->data.pPlayList->nSubmix == 0 && pperf->pSource->nSound != 8)) {
                if (Trk_Tick(pperf)) {
                    Trk_Render(pperf);
                } else {
                    Trk_FreePerf(pperf);
                }
            }
            pperf = (TPerf*)pperf->link.pNext;
        }
    }
}

// Takes a free track to play ptrk, track trkID of a source's sound, at the volume distAttn its distance
// gives. With none free it steals a placed one, or returns NULL when there is none to steal: for a placed
// sound the last in the list that is quieter than distAttn, started and not streamed, for any other
// sound the last of all.
TPerf* Trk_AllocPerf(TEmitInst* pemit, TTrack* ptrk, f32 distAttn, u8 trkID) {
    TPool* const ppool = &gTrkPerfPool;
    EPerfList destlistID;
    TListDbl* pdestlist;
    TPerf* pperf;

    destlistID = pemit->pSound->uFlags & EMITTER_3D;
    pdestlist = &gTrkPerfLists[destlistID];
    if (ppool->nFree == 0) {
        pperf = (TPerf*)gTrkPerfLists[PERFLIST_WORLD].pTail;
        if (gTrkPerfLists[PERFLIST_WORLD].nCount == 0) return NULL;
        if (destlistID == PERFLIST_WORLD) {
            while (pperf != NULL) {
                if (pperf->nState != PERF_STATE_ALLOCATED && !(pperf->pTmpl->uFlags & TRACK_STREAMED)
                    && pperf->fDistAttn < distAttn) {
                    break;
                }
                pperf = (TPerf*)pperf->link.pPrev;
            }
        }
        if (pperf != NULL) {
            Trk_FreePerf(pperf);
        } else {
            return NULL;
        }
    }
    pperf = (TPerf*)UPool_Alloc(ppool);
    pperf->pTmpl = ptrk;
    pperf->pSource = pemit;
    pemit->apTracks[trkID] = pperf;
    pperf->fUnread = ptrk->fUnread;
    pperf->fVolume = 1.0f;
    pperf->fDistAttn = distAttn;
    pperf->fPitch = 1.0f;
    pperf->fPitchRamp = 0.0f;
    pperf->nTrack = trkID;
    pperf->nState = PERF_STATE_ALLOCATED;
    pperf->nVoices = 0;
    pperf->bits.n = 0;
    pperf->bits.b.nList = destlistID;
    pperf->bits.b.bUnreadBank0 = pemit->nSound >= 0;
    pperf->params.flags.n = 0;
    Mem_set(pperf->apVoices, 0, sizeof(pperf->apVoices));
    if (destlistID == PERFLIST_PLAIN) {
        UList_PushTail(pdestlist, &pperf->link);
    } else {
        InsertSortWorldPerf(pperf);
    }
    if (!(ptrk->uFlags & TRACK_STREAMED)) {
        Seq_Init(pperf);
    } else {
        Stm_Init(pperf);
    }
    return pperf;
}

// Frees a track (NULL: nothing), letting go of its voices (TRK_STOP_NOW), and reports it to its source's
// emitter instance when the template asks. Always NULL.
TPerf* Trk_FreePerf(TPerf* pperf) {
    TPool* ppool;
    TListDbl* pperflist;
    TTrack* ptrk;
    TEmitInst* pemit;

    ppool = &gTrkPerfPool;
    if (pperf == NULL) return NULL;
    pemit = pperf->pSource;
    pperflist = &gTrkPerfLists[pperf->bits.b.nList];
    ptrk = pperf->pTmpl;
    if (!pperf->bits.b.bDetached) {
        pperf->pSource->apTracks[pperf->nTrack] = NULL;
        pperf->bits.b.bDetached = 1;
    }
    Trk_StopAllVoices(pperf, TRK_STOP_NOW);
    if (!(pperf->pTmpl->uFlags & TRACK_STREAMED)) {
        Seq_Exit(pperf);
    } else {
        Stm_Exit(pperf);
    }
    if (ptrk->uFlags & TRACK_CB_ON_FREE) {
        Emi_TrackCallback(pemit, ptrk->nTrack, AUD_TRKCB_FREED);
    }
    pperf->pTmpl = NULL;
    pperf->nState = PERF_STATE_FREE;
    pperf->pSource = NULL;
    UList_DeleteAt(pperflist, &pperf->link);
    UPool_Free(ppool, (TListSglLink*)pperf);
    return NULL;
}

// Once a frame for each track of a source (pperf NULL: it has none from the pool): starts, stops or
// restarts it. At a distAttn of 0 it is out of earshot and stops. In earshot it always plays, unless it
// is switched by hand (TRACK_MANUAL, not TRACK_STEPPED) with manualstart and manualstop; a start while it
// plays begins it anew, unless it has TRACK_NO_RETRIGGER. A sequenced track begun anew keeps its
// variation and set. A stopped track waiting to be freed is left alone.
void Trk_UpdatePerf(TEmitInst* pemit, TPerf* pperf, TTrack* ptrk, u8 trkID, u8 manualstart,
                    u8 manualstop, f32 distAttn) {
    u8 playing;
    u8 manual;
    u8 retrig;
    u8 shouldupdate;
    u8 shouldplay3D;
    u8 shouldstart;
    u8 shouldstop;
    u8 carryOver;
    u8 carryVar;
    u8 carryRange;

    carryOver = 0;
    if (pperf != NULL && pperf->nState == PERF_STATE_STOPPED) return;
    playing = pperf != NULL && pperf->nState > PERF_STATE_STOPPED;
    manual = (ptrk->uFlags & TRACK_MANUAL) && !(ptrk->uFlags & TRACK_STEPPED);
    retrig = (ptrk->uFlags & TRACK_NO_RETRIGGER) == 0;
    shouldupdate = playing;
    shouldplay3D = distAttn > 0.0f;
    shouldstart = shouldplay3D &&
                  ((!playing && ((!retrig && (!manual || (manual && manualstart && !manualstop))) ||
                                 (retrig && (!manual || (manual && manualstart))))) ||
                   (playing && retrig && manual && manualstart));
    shouldstop = (!shouldplay3D && playing) ||
                 (shouldplay3D && playing && manual &&
                  ((!retrig && manualstop && !manualstart) || (retrig && (manualstart || manualstop))));
    if (shouldstop && shouldstart && !(ptrk->uFlags & TRACK_STREAMED)) {
        carryVar = pperf->u.seq.nVariation;
        carryOver = 1;
        carryRange = pperf->u.seq.nVarSet;
    }
    if (shouldstop) {
        // the old one fades out on its own; a restart takes a new one
        Trk_Stop(pperf);
        pperf = NULL;
        shouldupdate = 0;
    }
    if (shouldstart) {
        shouldupdate = 0;
        if (pperf == NULL) {
            pperf = Trk_AllocPerf(pemit, ptrk, distAttn, trkID);
        }
        if (pperf != NULL) {
            Trk_Start(pperf);
        }
    }
    if (carryOver && pperf != NULL) {
        pperf->u.seq.nVariation = carryVar;
        pperf->u.seq.nVarSet = carryRange;
    }
    if (shouldupdate && pperf->bits.b.nList == PERFLIST_WORLD) {
        pperf->fDistAttn = distAttn;
        UList_DeleteAt(&gTrkPerfLists[PERFLIST_WORLD], &pperf->link);
        InsertSortWorldPerf(pperf);
    }
}

static void Trk_Start(TPerf* pperf) {
    pperf->params.flags.n = 0;
    if (!(pperf->pTmpl->uFlags & TRACK_STREAMED)) {
        Seq_Start(pperf);
        return;
    }
    Stm_Start(pperf);
}

// Stops a track, letting its voices fade out, and takes it out of its source, which can start the same
// track anew meanwhile. Trk_Cycle frees it once it has stopped.
static void Trk_Stop(TPerf* pperf) {
    if (pperf->nState > PERF_STATE_STOPPING) {
        Trk_StopAllVoices(pperf, TRK_STOP_RELEASE);
    } else {
        pperf->nState = PERF_STATE_STOPPED;
    }
    if (!pperf->bits.b.bDetached) {
        pperf->pSource->apTracks[pperf->nTrack] = NULL;
        pperf->bits.b.bDetached = 1;
    }
    if (!(pperf->pTmpl->uFlags & TRACK_STREAMED)) {
        Seq_Stop(pperf);
        return;
    }
    Stm_Stop(pperf);
}

// Stops a track's voices. TRK_STOP_RELEASE lets them fade out, and the track is stopping until the last
// one ends (Trk_VoiceEndCB). With TRK_STOP_NOW the track lets go of them and has stopped at once: a
// stream's go silent, a sequenced track's still fade out on their own.
void Trk_StopAllVoices(TPerf* pperf, ETrkStopMode mode) {
    TVoice** ppv;
    TVoice** ppvend;
    u8 alldone;

    ppv = pperf->apVoices;
    ppvend = &pperf->apVoices[pperf->pTmpl->nChannels];
    if (mode == TRK_STOP_NOW) {
        for (; ppv < ppvend; ppv++) {
            if (*ppv != NULL) {
                Voc_Delete(*ppv);
                *ppv = NULL;
            }
        }
        pperf->nState = PERF_STATE_STOPPED;
        pperf->nVoices = 0;
        return;
    }
    if (pperf->nState != PERF_STATE_STOPPING) {
        alldone = 1;
        for (; ppv < ppvend; ppv++) {
            if (*ppv != NULL) {
                Voc_Stop(*ppv);
                alldone = 0;
            }
        }
        if (alldone) {
            pperf->nState = PERF_STATE_STOPPED;
        } else {
            pperf->nState = PERF_STATE_STOPPING;
        }
    }
}

// Advances a track by one frame. 0 once it has stopped.
static u8 Trk_Tick(TPerf* pperf) {
    pperf->fPitch += pperf->fPitchRamp;
    return !(pperf->pTmpl->uFlags & TRACK_STREAMED) ? Seq_Tick(pperf) : Stm_Tick(pperf);
}

// Asks a TRACK_STEPPED track to run event step of its variation next; with debounce (AUD_STEP_IF_NEW),
// not when it is on that one already. Other sequenced tracks take no notice.
void Trk_Step(TPerf* pperf, u8 step, u8 debounce) {
    Seq_Step(pperf, step, debounce);
}

// Sets a sequenced track's variation.
void Trk_SelectVariation(TPerf* pperf, u8 var) {
    Seq_SelectVariation(pperf, var);
}

// Switches a sequenced track to set rangeID of its variations.
void Trk_SetVariationRange(TPerf* pperf, u8 rangeID) {
    Seq_SetVariationRange(pperf, rangeID);
}

// Sets a track's voices for the frame, its volume scaled by its submix channel's.
static void Trk_Render(TPerf* pperf) {
    TEmitInst* pemit;
    TStmPlayList* plist;
    f32 fSubmixAttn;
    f32 attn;

    pemit = pperf->pSource;
    plist = pperf->pTmpl->data.pPlayList;
    if (plist == NULL) return;
    fSubmixAttn = Mas_GetSubmix(plist->nSubmix);
    attn = audfrac_Mul(pperf->fVolume, fSubmixAttn);
    if (pperf->bits.b.nList == PERFLIST_WORLD) {
        TrkRender3D(pemit, pperf, attn);
        return;
    }
    TrkRenderStereo(pemit, pperf, attn);
}

// Prepares a track template of a sound just loaded: a sequenced one's events. A streamed one needs
// nothing.
void Trk_Check(TTrack* ptrk) {
    if (!(ptrk->uFlags & TRACK_STREAMED)) {
        Seq_Check(ptrk);
    }
}

// A track's voice has ended or is being stolen: it leaves the track, which has stopped if it was only
// waiting for its last one.
void Trk_VoiceEndCB(TVoice* pv, EVocEndReason reason) {
    TPerf* pperf;

    pperf = pv->pUser;
    pperf->apVoices[(u8)pv->nIndex] = NULL;
    if (--pperf->nVoices == 0 && pperf->nState == PERF_STATE_STOPPING) {
        pperf->nState = PERF_STATE_STOPPED;
    }
}

static void Seq_SelectVariation(TPerf* pperf, u8 var) {
    pperf->u.seq.nVariation = var;
}

// Submix channel chan's volume, 0 while it is muted.
f32 Mas_GetSubmix(u8 chan) {
    if (Mas_IsChanMuted(chan)) {
        return 0.0f;
    }
    return gMasSubmixVolumes[chan];
}

static u8 Mas_IsChanMuted(u8 chan) {
    return (gMasMuteMask & (1 << chan)) != 0;
}
