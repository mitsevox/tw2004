// hlaudtrackseq.c: the sequencer: the tracks that play notes instead of a stream. A track's template holds
// sets of variations of events (TTrackCmd), each run once its delay is over; a stepped one (TRACK_STEPPED)
// runs only the events it is asked for. A note takes a voice per channel, stealing one when all are busy.

#include "core/audtrack.h"

AudSeqHandler gSeqCmdHandlers[TRACKCMD_NUM];     // by event type, TRACKCMD_*

static void OnKeyOn(TTrackCmd* pcmd, TPerf* pperf);
static void ResetSequencerPerf(TPerf* pperf);
static void SetVarCmdBounds(TPerf* pperf, TTrackCmd** ppbeg, TTrackCmd** ppend);
static u8 Ses_IsFrontEndSession(void);
static TTone* Ses_GetInstrumentTone(TInstr* pinstr, u8 toneID);
static f32 Mas_GetUpdateRateScale(void);

// Picks a track's next variation the way its template asks (VARIATION_*), after switching the track to the
// set forced on the template, if there is one. A variation that may not come twice in a row gives way to the
// next in order.
static void AutoSelectVariation(TPerf* pperf) {
    TTrack* ptrk;
    u8 var;

    ptrk = pperf->pTmpl;
    if (ptrk->nVariations <= 1) {
        pperf->u.seq.nVariation = 0;
        return;
    }
    if (ptrk->nVarSet != VARSET_NONE) {
        pperf->u.seq.nVarSet = ptrk->nVarSet;
    }
    if (ptrk->nVariationMode >= VARIATION_IN_ORDER) {
        var = pperf->u.seq.nVariation + 1;
    } else {
        var = Aud_RandomBelow(ptrk->nVariationsPerSet);
        switch (ptrk->nVariationMode) {
        case VARIATION_RANDOM_NEW:
            if (var == pperf->u.seq.nVariation) {
                var++;
            }
            break;
        case VARIATION_RANDOM_NEW_SHARED:
            if (var == ptrk->nLastVariation) {
                var++;
            }
            break;
        }
    }
    if (var >= ptrk->nVariationsPerSet) {
        var -= ptrk->nVariationsPerSet;
    }
    pperf->u.seq.nVariation = var;
    ptrk->nLastVariation = var;
}

// A note's voice has ended or is being stolen. Its channel forgets the note, unless it is a looping one
// that is being stolen: CheckForStolenLoopers plays that again.
static void VoiceEndCB(TVoice* pv, EVocEndReason reason) {
    TPerf* pperf;
    u8 vocID;

    pperf = pv->pUser;
    vocID = pv->nIndex;
    Trk_VoiceEndCB(pv, reason);
    if (reason != VOC_END_STOLEN || !pv->flags.b.bLoops) {
        pperf->u.seq.apEvents[vocID] = NULL;
    }
}

// Plays again each looping note whose voice was stolen: one still held by a channel with no voice.
static void CheckForStolenLoopers(TPerf* pperf) {
    TVoice** ppv;
    TVoice** ppvend;
    TTrackCmd** ppcmd;
    TTrackCmd* pcmd;

    ppv = pperf->apVoices;
    ppcmd = pperf->u.seq.apEvents;
    ppvend = ppv + pperf->pTmpl->nChannels;
    for (; ppv < ppvend; ppv++, ppcmd++) {
        pcmd = *ppcmd;
        if (*ppv == NULL && pcmd != NULL) {
            *ppcmd = NULL;
            OnKeyOn(pcmd, pperf);
        }
    }
}

static void OnNoOp(TTrackCmd* pcmd, TPerf* pperf) {
}

// The end of a variation. A looping track that is not stopping goes on from event nIndex, of a new
// variation if the template picks them, and reports to its source's emitter instance if the template asks.
// Any other track is stopping.
static void OnEnd(TTrackCmd* pcmd, TPerf* pperf) {
    TTrack* ptrk;

    ptrk = pperf->pTmpl;
    if (ptrk->uFlags & TRACK_LOOPS) {
        if (pperf->nState != PERF_STATE_STOPPING) {
            if (ptrk->nVariationMode != VARIATION_FIXED) {
                AutoSelectVariation(pperf);
            }
            pperf->u.seq.nNextEvent = pcmd->nIndex;
            pperf->bits.b.bNewVariation = 1;
            if (ptrk->uFlags & TRACK_CB_ON_LOOP) {
                Emi_TrackCallback(pperf->pSource, ptrk->nTrack, AUD_TRKCB_LOOPED);
            }
        }
    } else {
        pperf->nState = PERF_STATE_STOPPING;
    }
}

// Plays tone nIndex of the track's instrument at volume nValue (0-127), lowered by the track's distance and
// the instrument's submix channel; nothing when that leaves 0. It takes the first channel, from the one
// after the last note's on, that is free or whose voice is easier to steal than the new one's or among the
// first to be stolen (VOC_STEAL_FIRST); with none, the note is lost. A channel holding a looping note whose
// voice was stolen is not free. In play, the swing sound's track 0 is never stolen. The settings other
// events made for the next note go with it.
static void OnKeyOn(TTrackCmd* pcmd, TPerf* pperf) {
    TTrack* ptrk = pperf->pTmpl;
    f32 attnCumul;
    s16 basevol;
    TTone* pTone;
    u8 looper;
    TVocAlloc vocalloc;
    u8 vocID;
    u8 i;
    TVoice* pv;
    TVocMod* pmod;
    f32 rateFactor;

    pTone = Ses_GetInstrumentTone(ptrk->data.pInstr, (u8)pcmd->nIndex);
    attnCumul = audfrac_Mul(pperf->fDistAttn, Mas_GetSubmix(ptrk->data.pInstr->nSubmix));
    basevol = audfrac_Mul((f32)(pcmd->nValue << 7), attnCumul);
    looper = pTone->uFlags & TONE_LOOPS;
    if (basevol == 0) return;
    if (pTone == NULL) return;
    vocID = pperf->u.seq.nNextChannel;
    vocalloc.nStealLevel = looper ? VOC_STEAL_SECOND : VOC_STEAL_FIRST;
    if (!Ses_IsFrontEndSession() && pperf->pSource->nSound == 1 && pperf->nTrack == 0) {
        vocalloc.nStealLevel = VOC_STEAL_NEVER;
    }
    for (i = 0; i < ptrk->nChannels;) {
        pv = pperf->apVoices[vocID];
        if (pv == NULL) {
            if (pperf->u.seq.apEvents[vocID] == NULL) break;
        } else if (vocalloc.nStealLevel > pv->nStealLevel || pv->nStealLevel == VOC_STEAL_FIRST) {
            Voc_Delete(pv);
            pperf->u.seq.apEvents[vocID] = NULL;
            pperf->apVoices[vocID] = NULL;
            pperf->nVoices--;
            break;
        }
        vocID++;
        if (vocID >= ptrk->nChannels) {
            vocID = 0;
        }
        i++;
    }
    if (i >= ptrk->nChannels) return;
    vocalloc.pfnCallback = VoiceEndCB;
    pmod = &pperf->params;
    rateFactor = 1.0f;
    vocalloc.pUser = pperf;
    vocalloc.nIndex = vocID;
    vocalloc.flags.n = 0;
    vocalloc.flags.b.bNoReverb = (pperf->pSource->pSound->uFlags & EMITTER_NO_REVERB)
                                  || (pperf->pTmpl->uFlags & TRACK_NO_REVERB);
    vocalloc.flags.b.bLoops = looper;
    vocalloc.vols.nVolume = basevol;
    vocalloc.vols.nUnreadPan = 0x40;
    vocalloc.vols.nUnreadSPan = 0x7F;
    pv = Voc_Alloc(&vocalloc);
    if (pv == NULL) return;
    pv->pTone = pTone;
    if (pmod->flags.b.bPitch) {
        rateFactor = pmod->fPitch;
    }
    Voc_Start(pv, pmod, rateFactor, pcmd->nValue);
    pperf->nVoices++;
    pperf->apVoices[vocID] = pv;
    pperf->u.seq.apEvents[vocID] = pcmd;
    pperf->u.seq.nNextChannel = vocID;
    if (++pperf->u.seq.nNextChannel >= ptrk->nChannels) {
        pperf->u.seq.nNextChannel = 0;
    }
    pmod->flags.n = 0;
}

// Lets the track's voices that play tone nIndex fade out.
static void OnKeyOff(TTrackCmd* pcmd, TPerf* pperf) {
    TTone* pTone;
    TTrack* ptrk;
    s8 vocID;
    u8 i;
    TVoice* pv;

    ptrk = pperf->pTmpl;
    pTone = Ses_GetInstrumentTone(ptrk->data.pInstr, pcmd->nIndex);
    if (pTone == NULL) return;
    vocID = (u8)(s8)pperf->u.seq.nNextChannel - 1;  // fake match: the two casts
    if (vocID < 0) {
        vocID = 0;
    }
    for (i = 0; i < ptrk->nChannels; i++, vocID++) {
        if (vocID >= ptrk->nChannels) {
            vocID -= (s8)ptrk->nChannels;
        }
        pv = pperf->apVoices[vocID];
        if (pv != NULL && pv->pTone == pTone) {
            Voc_Stop(pv);
        }
    }
}

static void OnPitchBend(TTrackCmd* pcmd, TPerf* pperf) {
}

// Has the pitch of the source's track nIndex (SEQ_TRACK_SELF: this one) change by nValue / 65536 each frame,
// taking a track from the pool for it if the source has none there.
static void OnPitchRamp(TTrackCmd* pcmd, TPerf* pperf) {
    TPerf* pdestperf;
    TEmitInst* pemit;
    u8 trkindex;

    trkindex = (u8)pcmd->nIndex;
    if (trkindex == SEQ_TRACK_SELF) {
        pdestperf = pperf;
    } else {
        pemit = pperf->pSource;
        pdestperf = pemit->apTracks[trkindex];
        if (pdestperf == NULL) {
            pdestperf = Trk_AllocPerf(pemit, &pemit->pSound->aTracks[trkindex], pperf->fDistAttn, trkindex);
        }
    }
    if (pdestperf != NULL) {
        pdestperf->fPitchRamp = (u32)pcmd->nValue / 65536.0f;
    }
}

// Asks for the source's track nIndex to be switched on (nValue not 0) or off at the next Aud_EmiCycle.
static void OnTrackStatus(TTrackCmd* pcmd, TPerf* pperf) {
    TEmitInst* pemit;
    u8 trkmask;

    pemit = pperf->pSource;
    trkmask = 1 << (s8)pcmd->nIndex;
    if ((u8)pcmd->nValue != 0) {
        pemit->uTracksOn |= trkmask;
        return;
    }
    pemit->uTracksOff |= trkmask;
}

// Gives the source's streamed track nIndex play list nValue, taking a track from the pool for it if the
// source has none there.
static void OnTrackSetPlayList(TTrackCmd* pcmd, TPerf* pperf) {
    int trkindex;
    TEmitInst* pemit;
    TPerf* pdestperf;
    u8 listID;

    trkindex = pcmd->nIndex;
    pemit = pperf->pSource;
    listID = pcmd->nValue;
    pdestperf = pemit->apTracks[trkindex];
    if (pdestperf == NULL) {
        pdestperf = Trk_AllocPerf(pemit, &pemit->pSound->aTracks[trkindex], pperf->fDistAttn, trkindex);
    }
    if (pdestperf != NULL) {
        Stm_SetPlayList(pdestperf, listID);
    }
}

// Gives the source's streamed track nIndex stream nValue of its play list, to play once the one it is
// playing ends, taking a track from the pool for it if the source has none there.
static void OnTrackSetStream(TTrackCmd* pcmd, TPerf* pperf) {
    int trkindex;
    TEmitInst* pemit;
    TPerf* pdestperf;
    u16 streamID;

    trkindex = pcmd->nIndex;
    pemit = pperf->pSource;
    streamID = pcmd->nValue;
    pdestperf = pemit->apTracks[trkindex];
    if (pdestperf == NULL) {
        pdestperf = Trk_AllocPerf(pemit, &pemit->pSound->aTracks[trkindex], pperf->fDistAttn, trkindex);
    }
    if (pdestperf != NULL) {
        Stm_SetStream(pdestperf, streamID, COMMENT_PLAY_NEXT);
    }
}

// The next note's pitch factor: nValue / 65536.
static void OnModPitch(TTrackCmd* pcmd, TPerf* pperf) {
    pperf->params.fPitch = (u32)pcmd->nValue / 65536.0f;
    pperf->params.flags.b.bPitch = 1;
}

// The next note's attack (nIndex 0) or decay (1).
static void OnModADSRVol(TTrackCmd* pcmd, TPerf* pperf) {
    u8 nIndex;

    nIndex = pcmd->nIndex;
    pperf->params.aAdsr[nIndex] = pcmd->nValue;
    pperf->params.flags.b.bAttack = nIndex == 0;
    pperf->params.flags.b.bDecay = nIndex == 1;
}

// Where in its sample the next note starts; no voice reads it.
static void OnModStartOffset(TTrackCmd* pcmd, TPerf* pperf) {
    pperf->params.nUnreadStartOffset = pcmd->nValue;
    pperf->params.flags.b.bUnreadStartOffset = 1;
}

static void OnRvbWetAttn(TTrackCmd* pcmd, TPerf* pperf) {
}

u8 Seq_InitModule(void) {
    gSeqCmdHandlers[TRACKCMD_NO_OP] = OnNoOp;
    gSeqCmdHandlers[TRACKCMD_END] = OnEnd;
    gSeqCmdHandlers[TRACKCMD_KEY_ON] = OnKeyOn;
    gSeqCmdHandlers[TRACKCMD_KEY_OFF] = OnKeyOff;
    gSeqCmdHandlers[TRACKCMD_PITCH_BEND] = OnPitchBend;
    gSeqCmdHandlers[TRACKCMD_PITCH_RAMP] = OnPitchRamp;
    gSeqCmdHandlers[TRACKCMD_TRACK_STATUS] = OnTrackStatus;
    gSeqCmdHandlers[TRACKCMD_TRACK_SET_PLAY_LIST] = OnTrackSetPlayList;
    gSeqCmdHandlers[TRACKCMD_TRACK_SET_STREAM] = OnTrackSetStream;
    gSeqCmdHandlers[TRACKCMD_MOD_PITCH] = OnModPitch;
    gSeqCmdHandlers[TRACKCMD_MOD_ADSR_VOL] = OnModADSRVol;
    gSeqCmdHandlers[TRACKCMD_MOD_START_OFFSET] = OnModStartOffset;
    gSeqCmdHandlers[TRACKCMD_RVB_WET_ATTN] = OnRvbWetAttn;
    return 1;
}

// Sets up the sequencer's part of a track just taken from the pool.
void Seq_Init(TPerf* pperf) {
    ResetSequencerPerf(pperf);
}

// Puts a track at the start of variation 0 of set 0 with no notes playing. A stepped one waits for Seq_Step.
static void ResetSequencerPerf(TPerf* pperf) {
    TTrack* ptrk;

    ptrk = pperf->pTmpl;
    pperf->nWait = 0;
    pperf->u.seq.nVariation = 0;
    pperf->u.seq.nNextChannel = 0;
    pperf->u.seq.nNextEvent = (ptrk->uFlags & TRACK_STEPPED) ? SEQ_EVENT_NONE : 0;
    pperf->u.seq.nStepEvent = SEQ_EVENT_NONE;
    pperf->u.seq.nVarSet = 0;
    pperf->u.seq.nUnread = 0;
    Mem_set(pperf->u.seq.apEvents, 0, sizeof(pperf->u.seq.apEvents));
}

// Clears the sequencer's part of a track being freed.
void Seq_Exit(TPerf* pperf) {
    ResetSequencerPerf(pperf);
}

// Starts a track from its first event, in a new variation if the template picks them. A stepped one waits
// for Seq_Step.
void Seq_Start(TPerf* pperf) {
    TTrack* ptrk;

    ptrk = pperf->pTmpl;
    pperf->nWait = 0;
    pperf->u.seq.nNextEvent = (ptrk->uFlags & TRACK_STEPPED) ? SEQ_EVENT_NONE : 0;
    pperf->nState = PERF_STATE_PLAYING;
    pperf->u.seq.nUnread = 0;
    if (ptrk->nVariationMode != VARIATION_FIXED) {
        AutoSelectVariation(pperf);
    }
}

// Moves a track being stopped past its last event.
void Seq_Stop(TPerf* pperf) {
    pperf->u.seq.nNextEvent = pperf->pTmpl->nEvents;
}

// Runs a track's events for one frame. A stepped track runs the one Seq_Step asked for, if any, in a new
// variation if the template picks them. Any other runs each event once its delay is over, and is stopping
// after its variation's last one. Every 16th frame it also plays stolen looping notes again. Returns 0 once
// the track has stopped.
u8 Seq_Tick(TPerf* pperf) {
    TTrack* ptrk;

    ptrk = pperf->pTmpl;
    if (pperf->nState == PERF_STATE_STOPPING) return 1;
    if (pperf->nState == PERF_STATE_STOPPED) return 0;
    if (ptrk->uFlags & TRACK_STEPPED) {
        TTrackCmd* pcmd;
        u8 step;

        step = pperf->u.seq.nStepEvent;
        if (step != SEQ_EVENT_NONE) {
            if (ptrk->nVariationMode != VARIATION_FIXED) {
                AutoSelectVariation(pperf);
            }
            pperf->u.seq.nNextEvent = step;
            pcmd = ptrk->pEvents + pperf->u.seq.nVariation * ptrk->nEvents + pperf->u.seq.nNextEvent;
            gSeqCmdHandlers[pcmd->nType](pcmd, pperf);
            pperf->u.seq.nStepEvent = SEQ_EVENT_NONE;
        }
    } else {
        TTrackCmd* pcmd;
        TTrackCmd* pend;

        SetVarCmdBounds(pperf, &pcmd, &pend);
        while (pcmd < pend) {
            if (pperf->nWait < pcmd->nDelay) {
                pperf->nWait++;
                break;
            }
            gSeqCmdHandlers[pcmd->nType](pcmd, pperf);
            if (pperf->bits.b.bNewVariation) {
                pperf->bits.b.bNewVariation = 0;
                SetVarCmdBounds(pperf, &pcmd, &pend);
                pperf->nWait = pcmd->nDelay;
            } else {
                pperf->nWait = 0;
                pperf->u.seq.nNextEvent++;
                pcmd++;
            }
            if (pperf->u.seq.nNextEvent == ptrk->nEvents) {
                pperf->nState = PERF_STATE_STOPPING;
            }
        }
    }
    if (!(gAudFrameCount & 0xF)) {
        CheckForStolenLoopers(pperf);
    }
    return pperf->nState != PERF_STATE_STOPPED;
}

// Gives the track's next event and the end of the variation it is in.
static void SetVarCmdBounds(TPerf* pperf, TTrackCmd** ppbeg, TTrackCmd** ppend) {
    TTrackCmd* pcmd;
    TTrackCmd* pend;
    u8 nEvents;
    TTrack* ptrk;

    ptrk = pperf->pTmpl;
    nEvents = ptrk->nEvents;
    pcmd = &ptrk->pEvents[nEvents * (pperf->u.seq.nVariation
                                     + pperf->u.seq.nVarSet * ptrk->nVariationsPerSet)];
    pend = pcmd + nEvents;
    pcmd += pperf->u.seq.nNextEvent;
    *ppbeg = pcmd;
    *ppend = pend;
}

// Asks a stepped track to run event step of its variation next; with debounce, not when it is on that one
// already.
void Seq_Step(TPerf* pperf, u8 step, u8 debounce) {
    TTrack* ptrk;

    ptrk = pperf->pTmpl;
    if (debounce && step == pperf->u.seq.nNextEvent) return;
    if (step < ptrk->nEvents) {
        pperf->u.seq.nStepEvent = step;
    }
}

// Switches a track to set rangeID of its variations. If the template picks variations it picks one there,
// and the track starts over from its first event; a set forced on the template then takes rangeID's place.
void Seq_SetVariationRange(TPerf* pperf, u8 rangeID) {
    TTrack* ptrk;

    ptrk = pperf->pTmpl;
    pperf->u.seq.nVarSet = rangeID;
    if (ptrk->nVariationMode != VARIATION_FIXED) {
        AutoSelectVariation(pperf);
        pperf->nWait = 0;
        pperf->u.seq.nNextEvent = (ptrk->uFlags & TRACK_STEPPED) ? SEQ_EVENT_NONE : 0;
        pperf->u.seq.nStepEvent = SEQ_EVENT_NONE;
    }
}

// Prepares the events of a template just loaded: scales their delays by the update rate, and gives a looping
// track's end event with no delay one of 60 frames. It also looks up each stream an event names, in the
// play list of the event before it that set one, but does nothing with what it finds.
void Seq_Check(TTrack* ptrk) {
    s8 i;
    s8 j;
    s8 r;
    TStmPlayList* pList;
    TTrackCmd* pcmd;
    f32 fRateScale;

    pList = NULL;
    fRateScale = Mas_GetUpdateRateScale();
    for (r = 0; r < ptrk->nVarSets; r++) {
        for (j = 0; j < ptrk->nVariationsPerSet; j++) {
            pcmd = &ptrk->pEvents[ptrk->nEvents * (j + r * ptrk->nVariationsPerSet)];
            for (i = 0; i < ptrk->nEvents; i++, pcmd++) {
                pcmd->nDelay = audfrac_Mul(pcmd->nDelay, fRateScale);
                switch (pcmd->nType) {
                case TRACKCMD_TRACK_STATUS:
                    break;
                case TRACKCMD_END:
                    if ((ptrk->uFlags & TRACK_LOOPS) && pcmd->nDelay == 0) {
                        pcmd->nDelay = 60;
                    }
                    break;
                case TRACKCMD_TRACK_SET_PLAY_LIST:
                    pList = Ses_GetStreamPlayList(pcmd->nValue);
                    break;
                case TRACKCMD_TRACK_SET_STREAM:
                    Ses_GetStreamFromPlayList(pList, pcmd->nValue, NULL);
                    break;
                }
            }
        }
    }
}

// A random number from 0 to nRange - 1; 0 when nRange is 0.
u32 Aud_RandomBelow(u32 nRange) {
    if (nRange != 0) {
        return Misc_RandFunc(RANDOM_PRESENTATION) % nRange;
    }
    return 0;
}

static u8 Ses_IsFrontEndSession(void) {
    return gSesSession == AUD_SESSION_FRONT_END;
}

static TTone* Ses_GetInstrumentTone(TInstr* pinstr, u8 toneID) {
    return &pinstr->aTones[toneID];
}

// The sound engine's update rate over 60 a second.
static f32 Mas_GetUpdateRateScale(void) {
    return gMasUpdateRateScale;
}
