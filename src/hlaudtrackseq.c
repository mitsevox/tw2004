// hlaudtrackseq.c: the sequencer, the tracks that play events (track commands) instead of a stream. A
// template holds sets of variations of events; each frame the track waits out the next event's delay,
// then runs it through the handler table Seq_InitModule fills (gSeqCmdHandlers, OnNoOp ..
// OnRvbWetAttn). A stepped template (TRACK_STEPPED) runs only the events it is asked for
// (Seq_Step). Notes take a voice per channel, stealing one when all are busy.

#include "core/audtrack.h"

AudSeqHandler gSeqCmdHandlers[13];     // the event handlers by event type (Seq_InitModule)

static void OnKeyOn(TTrackCmd* pEvent, TPerf* pTrack);
static void ResetSequencerPerf(TPerf* pTrack);
static void SetVarCmdBounds(TPerf* pTrack, TTrackCmd** ppEvent, TTrackCmd** ppEnd);
static u8 Ses_IsFrontEndSession(void);
static TTone* Ses_GetInstrumentTone(TInstr* pInstr, u8 nTone);
static f32 Mas_GetUpdateRateScale(void);

// Picks a sequenced track's next variation the way its template's nVariationMode says: 4 and up the
// next in order, 2 at random but not the same one twice, 3 at random but not the one the template
// played last (nLastVariation), others at random; the pick wraps below nVariationsPerSet. A template
// with a single variation (nVariations 0 or 1) always plays 0. A set forced on the template (nVarSet,
// not 0xFF) becomes the track's set first.
static void AutoSelectVariation(TPerf* pTrack) {
    TTrack* pTmpl;
    u8 nNext;

    pTmpl = pTrack->pTmpl;
    if (pTmpl->nVariations <= 1) {
        pTrack->u.seq.nVariation = 0;
        return;
    }
    if (pTmpl->nVarSet != 0xFF) {
        pTrack->u.seq.nVarSet = pTmpl->nVarSet;
    }
    if (pTmpl->nVariationMode >= 4) {
        nNext = pTrack->u.seq.nVariation + 1;
    } else {
        nNext = Aud_RandomBelow(pTmpl->nVariationsPerSet);
        switch (pTmpl->nVariationMode) {
        case 2:
            if (nNext == pTrack->u.seq.nVariation) {
                nNext++;
            }
            break;
        case 3:
            if (nNext == pTmpl->nLastVariation) {
                nNext++;
            }
            break;
        }
    }
    if (nNext >= pTmpl->nVariationsPerSet) {
        nNext -= pTmpl->nVariationsPerSet;
    }
    pTrack->u.seq.nVariation = nNext;
    pTmpl->nLastVariation = nNext;
}

// The sequenced voices' end callback (OnKeyOn's): Trk_VoiceEndCB first, then the channel forgets
// its note, unless the voice was stolen (VOC_END_STOLEN, from Voc_Alloc) while playing a looping tone
// (bLoops, the request's loop flag): CheckForStolenLoopers plays that note again.
static void VoiceEndCB(TVoice* pVoice, EVocEndReason reason) {
    TPerf* pTrack;
    u8 nChannel;

    pTrack = pVoice->pUser;
    nChannel = pVoice->nIndex;
    Trk_VoiceEndCB(pVoice, reason);
    if (reason != VOC_END_STOLEN || !pVoice->flags.b.bLoops) {
        pTrack->u.seq.apEvents[nChannel] = NULL;
    }
}

// Plays again each note whose looping voice was stolen: a channel with no voice that still holds
// its note (VoiceEndCB keeps it). Seq_Tick calls it on every 16th audio frame.
static void CheckForStolenLoopers(TPerf* pTrack) {
    TVoice** ppVoice;
    TVoice** ppEnd;
    TTrackCmd** ppEvent;
    TTrackCmd* pEvent;

    ppVoice = pTrack->apVoices;
    ppEvent = pTrack->u.seq.apEvents;
    ppEnd = ppVoice + pTrack->pTmpl->nChannels;
    for (; ppVoice < ppEnd; ppVoice++, ppEvent++) {
        pEvent = *ppEvent;
        if (*ppVoice == NULL && pEvent != NULL) {
            *ppEvent = NULL;
            OnKeyOn(pEvent, pTrack);
        }
    }
}

// Event 0: does nothing.
static void OnNoOp(TTrackCmd* pEvent, TPerf* pTrack) {
}

// Event 1, the end of a variation. A looping template (TRACK_LOOPS) goes on, unless the track
// is stopping: a new variation when it picks them (nVariationMode, AutoSelectVariation), from event
// nIndex of it, bNewVariation telling Seq_Tick to fetch the new events, and Emi_TrackCallback
// (AUD_TRKCB_LOOPED) when the template asks (TRACK_CB_ON_LOOP). Any other template's track
// is stopping.
static void OnEnd(TTrackCmd* pEvent, TPerf* pTrack) {
    TTrack* pTmpl;

    pTmpl = pTrack->pTmpl;
    if (pTmpl->uFlags & TRACK_LOOPS) {
        if (pTrack->nState != PERF_STATE_STOPPING) {
            if (pTmpl->nVariationMode != 0) {
                AutoSelectVariation(pTrack);
            }
            pTrack->u.seq.nNextEvent = pEvent->nIndex;
            pTrack->bits.b.bNewVariation = 1;
            if (pTmpl->uFlags & TRACK_CB_ON_LOOP) {
                Emi_TrackCallback(pTrack->pSource, pTmpl->nTrack, AUD_TRKCB_LOOPED);
            }
        }
    } else {
        pTrack->nState = PERF_STATE_STOPPING;
    }
}

// Event 2, a note: tone nIndex of the instrument at velocity nValue, its volume nValue << 7 through the
// track's distance attenuation (fDistAttn) and the instrument's submix; nothing when that is 0. From the
// channel after the last note's, it takes the first channel that is free (no voice, and no stolen
// looping note waiting to be played again) or whose voice is easier to steal than the new one will be
// or is ending, deleting that voice; none, no note. Looping tones are harder to steal; outside the
// front end, sound 1's track 0 is never stolen. The voice starts with the track's pending settings
// (pitch 1 unless one is set), which are then cleared.
static void OnKeyOn(TTrackCmd* pEvent, TPerf* pTrack) {
    TTrack* pTmpl = pTrack->pTmpl;
    f32 fAttn;
    s16 nVolume;
    TTone* pTone;
    u8 bLoops;
    TVocAlloc request;
    u8 nChannel;
    u8 i;
    TVoice* pVoice;
    TVocMod* pParams;
    f32 f;

    pTone = Ses_GetInstrumentTone(pTmpl->data.pInstr, (u8)pEvent->nIndex);
    fAttn = audfrac_Mul(pTrack->fDistAttn, Mas_GetSubmix(pTmpl->data.pInstr->nSubmix));
    nVolume = audfrac_Mul((f32)(pEvent->nValue << 7), fAttn);
    bLoops = pTone->uFlags & 1;
    if (nVolume == 0) return;
    if (pTone == NULL) return;
    nChannel = pTrack->u.seq.nNextChannel;
    request.nStealLevel = bLoops ? VOC_STEAL_SECOND : VOC_STEAL_FIRST;
    if (!Ses_IsFrontEndSession() && pTrack->pSource->nSound == 1 && pTrack->nTrack == 0) {
        request.nStealLevel = VOC_STEAL_NEVER;
    }
    for (i = 0; i < pTmpl->nChannels;) {
        pVoice = pTrack->apVoices[nChannel];
        if (pVoice == NULL) {
            if (pTrack->u.seq.apEvents[nChannel] == NULL) break;
        } else if (request.nStealLevel > pVoice->nStealLevel || pVoice->nStealLevel == VOC_STEAL_FIRST) {
            Voc_Delete(pVoice);
            pTrack->u.seq.apEvents[nChannel] = NULL;
            pTrack->apVoices[nChannel] = NULL;
            pTrack->nVoices--;
            break;
        }
        nChannel++;
        if (nChannel >= pTmpl->nChannels) {
            nChannel = 0;
        }
        i++;
    }
    if (i >= pTmpl->nChannels) return;
    request.pfnCallback = VoiceEndCB;
    pParams = &pTrack->params;
    f = 1.0f;
    request.pUser = pTrack;
    request.nIndex = nChannel;
    request.flags.n = 0;
    request.flags.b.bNoReverb = (pTrack->pSource->pSound->uFlags & EMITTER_NO_REVERB)
                                || (pTrack->pTmpl->uFlags & TRACK_NO_REVERB);
    request.flags.b.bLoops = bLoops;
    request.vols.nVolume = nVolume;
    request.vols.nUnreadPan = 0x40;
    request.vols.nUnreadSPan = 0x7F;
    pVoice = Voc_Alloc(&request);
    if (pVoice == NULL) return;
    pVoice->pTone = pTone;
    if (pParams->flags.b.bPitch) {
        f = pParams->fPitch;
    }
    Voc_Start(pVoice, pParams, f, pEvent->nValue);
    pTrack->nVoices++;
    pTrack->apVoices[nChannel] = pVoice;
    pTrack->u.seq.apEvents[nChannel] = pEvent;
    pTrack->u.seq.nNextChannel = nChannel;
    if (++pTrack->u.seq.nNextChannel >= pTmpl->nChannels) {
        pTrack->u.seq.nNextChannel = 0;
    }
    pParams->flags.n = 0;
}

// Event 3: lets the voices playing tone nIndex end, starting from the channel of the last note.
static void OnKeyOff(TTrackCmd* pEvent, TPerf* pTrack) {
    TTone* pTone;
    TTrack* pTmpl;
    s8 nChannel;
    u8 i;
    TVoice* pVoice;

    pTmpl = pTrack->pTmpl;
    pTone = Ses_GetInstrumentTone(pTmpl->data.pInstr, pEvent->nIndex);
    if (pTone == NULL) return;
    nChannel = (u8)(s8)pTrack->u.seq.nNextChannel - 1;     // fake match: the two casts
    if (nChannel < 0) {
        nChannel = 0;
    }
    for (i = 0; i < pTmpl->nChannels; i++, nChannel++) {
        if (nChannel >= pTmpl->nChannels) {
            nChannel -= (s8)pTmpl->nChannels;
        }
        pVoice = pTrack->apVoices[nChannel];
        if (pVoice != NULL && pVoice->pTone == pTone) {
            Voc_Stop(pVoice);
        }
    }
}

// Event 4: empty.
static void OnPitchBend(TTrackCmd* pEvent, TPerf* pTrack) {
}

// Event 5: sets the pitch ramp (fPitchRamp, added to the pitch every frame) of the source's track
// nIndex (0xFF: this track) to nValue / 65536, allocating that track when the source has none.
static void OnPitchRamp(TTrackCmd* pEvent, TPerf* pTrack) {
    TPerf* pTarget;
    TEmitInst* pSource;
    u8 n;

    n = (u8)pEvent->nIndex;
    if (n == 0xFF) {
        pTarget = pTrack;
    } else {
        pSource = pTrack->pSource;
        pTarget = pSource->apTracks[n];
        if (pTarget == NULL) {
            pTarget = Trk_AllocPerf(pSource, &pSource->pSound->aTracks[n], pTrack->fDistAttn, n);
        }
    }
    if (pTarget != NULL) {
        pTarget->fPitchRamp = (u32)pEvent->nValue / 65536.0f;
    }
}

// Event 6: switches the source's track nIndex on (nValue non-zero: its bit in uTracksOn) or off (its
// bit in uTracksOff), for the next Aud_EmiCycle to apply.
static void OnTrackStatus(TTrackCmd* pEvent, TPerf* pTrack) {
    TEmitInst* pSource;
    u8 uBit;

    pSource = pTrack->pSource;
    uBit = 1 << (s8)pEvent->nIndex;
    if ((u8)pEvent->nValue != 0) {
        pSource->uTracksOn |= uBit;
        return;
    }
    pSource->uTracksOff |= uBit;
}

// Event 7: gives the source's streamed track nIndex play list nValue (Stm_SetPlayList), allocating that
// track when the source has none.
static void OnTrackSetPlayList(TTrackCmd* pEvent, TPerf* pTrack) {
    int n;
    TEmitInst* pSource;
    TPerf* pTarget;
    u8 nPlayList;

    n = pEvent->nIndex;
    pSource = pTrack->pSource;
    nPlayList = pEvent->nValue;
    pTarget = pSource->apTracks[n];
    if (pTarget == NULL) {
        pTarget = Trk_AllocPerf(pSource, &pSource->pSound->aTracks[n], pTrack->fDistAttn, n);
    }
    if (pTarget != NULL) {
        Stm_SetPlayList(pTarget, nPlayList);
    }
}

// Event 8: gives the source's streamed track nIndex stream nValue (Stm_SetStream, mode 0), allocating
// that track when the source has none.
static void OnTrackSetStream(TTrackCmd* pEvent, TPerf* pTrack) {
    int n;
    TEmitInst* pSource;
    TPerf* pTarget;
    u16 nStream;

    n = pEvent->nIndex;
    pSource = pTrack->pSource;
    nStream = pEvent->nValue;
    pTarget = pSource->apTracks[n];
    if (pTarget == NULL) {
        pTarget = Trk_AllocPerf(pSource, &pSource->pSound->aTracks[n], pTrack->fDistAttn, n);
    }
    if (pTarget != NULL) {
        Stm_SetStream(pTarget, nStream, 0);
    }
}

// Event 9: the next note's pitch, nValue / 65536.
static void OnModPitch(TTrackCmd* pEvent, TPerf* pTrack) {
    pTrack->params.fPitch = (u32)pEvent->nValue / 65536.0f;
    pTrack->params.flags.b.bPitch = 1;
}

// Event 10: the next note's envelope value aAdsr[nIndex] (nIndex 0 attack, 1 decay) = nValue; bAttack
// or bDecay says which was set.
static void OnModADSRVol(TTrackCmd* pEvent, TPerf* pTrack) {
    u8 n;

    n = pEvent->nIndex;
    pTrack->params.aAdsr[n] = pEvent->nValue;
    pTrack->params.flags.b.bAttack = n == 0;
    pTrack->params.flags.b.bDecay = n == 1;
}

// Event 11: the next note's start offset (nUnreadStartOffset) = nValue.
static void OnModStartOffset(TTrackCmd* pEvent, TPerf* pTrack) {
    pTrack->params.nUnreadStartOffset = pEvent->nValue;
    pTrack->params.flags.b.bUnreadStartOffset = 1;
}

// Event 12: empty.
static void OnRvbWetAttn(TTrackCmd* pEvent, TPerf* pTrack) {
}

// Fills the sequencer's event handler table, by event type (0 OnNoOp .. 12 OnRvbWetAttn). Always
// returns 1. Trk_InitModule and Aud_InitOnce both call it.
u8 Seq_InitModule(void) {
    gSeqCmdHandlers[0] = OnNoOp;
    gSeqCmdHandlers[1] = OnEnd;
    gSeqCmdHandlers[2] = OnKeyOn;
    gSeqCmdHandlers[3] = OnKeyOff;
    gSeqCmdHandlers[4] = OnPitchBend;
    gSeqCmdHandlers[5] = OnPitchRamp;
    gSeqCmdHandlers[6] = OnTrackStatus;
    gSeqCmdHandlers[7] = OnTrackSetPlayList;
    gSeqCmdHandlers[8] = OnTrackSetStream;
    gSeqCmdHandlers[9] = OnModPitch;
    gSeqCmdHandlers[10] = OnModADSRVol;
    gSeqCmdHandlers[11] = OnModStartOffset;
    gSeqCmdHandlers[12] = OnRvbWetAttn;
    return 1;
}

// A new sequenced track (Trk_AllocPerf): resets its sequencer fields (ResetSequencerPerf).
void Seq_Init(TPerf* pTrack) {
    ResetSequencerPerf(pTrack);
}

// Clears a track's sequencer fields: no wait, variation 0 of set 0, the first channel, the first
// event (0xFF for a stepped template: it waits for Seq_Step), no step asked for, no notes
// held.
static void ResetSequencerPerf(TPerf* pTrack) {
    TTrack* pTmpl;

    pTmpl = pTrack->pTmpl;
    pTrack->nWait = 0;
    pTrack->u.seq.nVariation = 0;
    pTrack->u.seq.nNextChannel = 0;
    pTrack->u.seq.nNextEvent = (pTmpl->uFlags & TRACK_STEPPED) ? 0xFF : 0;
    pTrack->u.seq.nStepEvent = 0xFF;
    pTrack->u.seq.nVarSet = 0;
    pTrack->u.seq.nUnread = 0;
    Mem_set(pTrack->u.seq.apEvents, 0, sizeof(pTrack->u.seq.apEvents));
}

// A freed sequenced track (Trk_FreePerf): resets its sequencer fields (ResetSequencerPerf).
void Seq_Exit(TPerf* pTrack) {
    ResetSequencerPerf(pTrack);
}

// Starts a sequenced track (Trk_Start): from its first event (none for a stepped template,
// which waits for Seq_Step), playing, with a new variation when the template picks them
// (nVariationMode).
void Seq_Start(TPerf* pTrack) {
    TTrack* pTmpl;

    pTmpl = pTrack->pTmpl;
    pTrack->nWait = 0;
    pTrack->u.seq.nNextEvent = (pTmpl->uFlags & TRACK_STEPPED) ? 0xFF : 0;
    pTrack->nState = PERF_STATE_PLAYING;
    pTrack->u.seq.nUnread = 0;
    if (pTmpl->nVariationMode != 0) {
        AutoSelectVariation(pTrack);
    }
}

// Stops a sequenced track's events (Trk_Stop): it moves past its last one.
void Seq_Stop(TPerf* pTrack) {
    pTrack->u.seq.nNextEvent = pTrack->pTmpl->nEvents;
}

// Ticks a sequenced track once a frame (Trk_Tick). A stopping track runs nothing and returns
// 1, a stopped one returns 0. A stepped template (TRACK_STEPPED) runs only the event Seq_Step
// asked for, at once, after picking a new variation when it picks them (nVariationMode). Any other
// waits out each event's delay (nWait counts the frames) and runs the ones that are due; after a
// looping End event (bNewVariation) it fetches the new variation's events, and past the variation's
// last event the track is stopping. On every 16th audio frame it plays stolen looping notes again
// (CheckForStolenLoopers). Returns 0 once the track has stopped.
u8 Seq_Tick(TPerf* pTrack) {
    TTrack* pTmpl;
    u8 nNext;
    TTrackCmd* pEvent;
    TTrackCmd* pEnd;

    pTmpl = pTrack->pTmpl;
    if (pTrack->nState == PERF_STATE_STOPPING) return 1;
    if (pTrack->nState == PERF_STATE_STOPPED) return 0;
    if (pTmpl->uFlags & TRACK_STEPPED) {
        nNext = pTrack->u.seq.nStepEvent;
        if (nNext != 0xFF) {
            if (pTmpl->nVariationMode != 0) {
                AutoSelectVariation(pTrack);
            }
            pTrack->u.seq.nNextEvent = nNext;
            {
                // fake match: its own local (pEvent's address is taken below, so it lives on the stack)
                TTrackCmd* pNext = pTmpl->pEvents + pTrack->u.seq.nVariation * pTmpl->nEvents
                        + pTrack->u.seq.nNextEvent;

                gSeqCmdHandlers[pNext->nType](pNext, pTrack);
            }
            pTrack->u.seq.nStepEvent = 0xFF;
        }
    } else {
        SetVarCmdBounds(pTrack, &pEvent, &pEnd);
        while (pEvent < pEnd) {
            if (pTrack->nWait < pEvent->nDelay) {
                pTrack->nWait++;
                break;
            }
            gSeqCmdHandlers[pEvent->nType](pEvent, pTrack);
            if (pTrack->bits.b.bNewVariation) {
                pTrack->bits.b.bNewVariation = 0;
                SetVarCmdBounds(pTrack, &pEvent, &pEnd);
                pTrack->nWait = pEvent->nDelay;
            } else {
                pTrack->nWait = 0;
                pTrack->u.seq.nNextEvent++;
                pEvent++;
            }
            if (pTrack->u.seq.nNextEvent == pTmpl->nEvents) {
                pTrack->nState = PERF_STATE_STOPPING;
            }
        }
    }
    if (!(gAudFrameCount & 0xF)) {
        CheckForStolenLoopers(pTrack);
    }
    return pTrack->nState != PERF_STATE_STOPPED;
}

// *ppEvent: the track's next event (nNextEvent) in its variation (nVariation of set
// nVarSet); *ppEnd: the end of that
// variation.
static void SetVarCmdBounds(TPerf* pTrack, TTrackCmd** ppEvent, TTrackCmd** ppEnd) {
    TTrackCmd* pVariation;
    TTrackCmd* pEnd;
    u8 nEvents;
    TTrack* pTmpl;

    pTmpl = pTrack->pTmpl;
    nEvents = pTmpl->nEvents;
    pVariation = &pTmpl->pEvents[nEvents * (
            pTrack->u.seq.nVariation + pTrack->u.seq.nVarSet * pTmpl->nVariationsPerSet)];
    pEnd = pVariation + nEvents;
    pVariation += pTrack->u.seq.nNextEvent;
    *ppEvent = pVariation;
    *ppEnd = pEnd;
}

// Asks a stepped template's track to run event n of its variation next (n below nEvents); with
// bCheck, not when it is on that event already.
void Seq_Step(TPerf* pTrack, u8 n, u8 bCheck) {
    TTrack* pTmpl;

    pTmpl = pTrack->pTmpl;
    if (bCheck && n == pTrack->u.seq.nNextEvent) return;
    if (n < pTmpl->nEvents) {
        pTrack->u.seq.nStepEvent = n;
    }
}

// Switches a sequenced track to set n of its variations. A template that picks its variations
// (nVariationMode) picks one in the new set and starts it over from its first event, with no step
// waiting.
void Seq_SetVariationRange(TPerf* pTrack, u8 n) {
    TTrack* pTmpl;

    pTmpl = pTrack->pTmpl;
    pTrack->u.seq.nVarSet = n;
    if (pTmpl->nVariationMode != 0) {
        AutoSelectVariation(pTrack);
        pTrack->nWait = 0;
        pTrack->u.seq.nNextEvent = (pTmpl->uFlags & TRACK_STEPPED) ? 0xFF : 0;
        pTrack->u.seq.nStepEvent = 0xFF;
    }
}

// Prepares a loaded template's events once (Trk_Check): every event's delay is scaled by the update
// rate (Mas_GetUpdateRateScale), a looping template's End events without a delay get 60,
// and each stream event's stream is looked up in the play list of the play list event before it
// (the result is not kept).
void Seq_Check(TTrack* pTmpl) {
    s8 k;
    s8 j;
    s8 i;
    TStmPlayList* pList;
    TTrackCmd* pEvent;
    f32 fRateScale;

    pList = NULL;
    fRateScale = Mas_GetUpdateRateScale();
    for (i = 0; i < pTmpl->nVarSets; i++) {
        for (j = 0; j < pTmpl->nVariationsPerSet; j++) {
            pEvent = &pTmpl->pEvents[pTmpl->nEvents * (j + i * pTmpl->nVariationsPerSet)];
            for (k = 0; k < pTmpl->nEvents; k++, pEvent++) {
                pEvent->nDelay = audfrac_Mul(pEvent->nDelay, fRateScale);
                switch (pEvent->nType) {
                case 6:
                    break;
                case 1:
                    if ((pTmpl->uFlags & TRACK_LOOPS) && pEvent->nDelay == 0) {
                        pEvent->nDelay = 60;
                    }
                    break;
                case 7:
                    pList = Ses_GetStreamPlayList(pEvent->nValue);
                    break;
                case 8:
                    Ses_GetStreamFromPlayList(pList, pEvent->nValue, NULL);
                    break;
                }
            }
        }
    }
}

// A random number from 0 to nRange - 1 (Misc_RandFunc(RANDOM_PRESENTATION)); 0 when nRange is 0.
u32 Aud_RandomBelow(u32 nRange) {
    if (nRange != 0) {
        return Misc_RandFunc(RANDOM_PRESENTATION) % nRange;
    }
    return 0;
}

// Whether the sound session is the front end's.
static u8 Ses_IsFrontEndSession(void) {
    return gSesSession == AUD_SESSION_FRONT_END;
}

// Tone nTone of an instrument.
static TTone* Ses_GetInstrumentTone(TInstr* pInstr, u8 nTone) {
    return &pInstr->aTones[nTone];
}

// The audio update rate given at start-up over 60 (Aud_InitOnce is passed 60, so 1): Seq_Check
// scales event delays by it.
static f32 Mas_GetUpdateRateScale(void) {
    return gMasUpdateRateScale;
}
