// hlaudvoice.c: the sound engine's voices, each on one of AudHwVoice.c's hardware voices. A track or a
// movie's sound takes one per channel, stealing a quieter sound's when few are free; a track is called
// back when its voice ends or is stolen. The voices in use sit on lists by how hard they are to steal.

#include "core/audtrack.h"
#include "core/audhardware.h"

TVoCore gVocCores[1];                   // the voices, their lists and free pool

s32 gbVocPauseForward;                  // whether Voc_PauseAll goes through the voices first to last;
                                        // each pause flips it
u8  gVocUnreadInUse;                    // the voices in use, counted by Voc_Cycle

static void ResetModule(void);
static u8   VoicePowerCompare(TVocVolumes* pVolsA, TVocVolumes* pVolsB);
static f32  audfrac_MulU(f32 v1, f32 v2);

// Sets the voices up: all of them free, each numbered after its hardware voice.
static void ResetModule(void) {
    TVoCore* pcore = gVocCores;
    TVoCore* pcorend = gVocCores + 1;
    TListDbl* plist;
    TListDbl* plistend;
    TVoice* pv;
    TVoice* pvend;
    u16 chan;

    Mem_set(pcore, 0, sizeof(gVocCores));
    for (; pcore < pcorend; pcore++) {
        plist = pcore->aLists;
        pv = pcore->aVoices;
        pvend = pcore->aVoices + AUD_NUM_VOICES;
        plistend = plist + VOC_NUM_STEAL_LEVELS;
        for (; plist < plistend; plist++) {
            UList_Reset(plist, AUD_NUM_VOICES);
        }
        chan = 0;
        for (; pv < pvend; pv++) {
            pv->nHwVoice = chan++;
            pv->nStealLevel = VOC_STEAL_FREE;
        }
        UPool_Init(&pcore->free, pcore->aVoices, AUD_NUM_VOICES, sizeof(TVoice));
    }
}

// The voices' start-up step in Aud_InitOnce. Always 1.
u8 Voc_InitModule(void) {
    ResetModule();
    return 1;
}

// The voices' step in Ses_Init: nothing to do. Always 1.
u8 Voc_InitSession(void) {
    return 1;
}

// The voices' step in Ses_Exit: empty.
void Voc_ExitSession(void) {
}

// Takes a voice for a request; NULL for a silent one, or when none can be had. When few are free, the
// first voice found that plays more quietly and is no harder to steal goes: its track is told, and it
// fades out, or, with no free voice left at all, is taken over for the new sound. A stream's voice also
// gets an ARAM buffer.
TVoice* Voc_Alloc(TVocAlloc* pvocalloc) {
    TVoCore* pcore = gVocCores;
    TVoice* pv = NULL;
    u8 steal = 0;
    TListDbl* plist;
    TListDbl* plistEnd;
    TVoice* pvSuck;
    TVocVolumes suckVols;

    if (pvocalloc->vols.nVolume == 0) {
        return NULL;
    }
    if (pcore->free.nFree <= VOC_NUM_SPARE) {
        plist = pcore->aLists;
        plistEnd = &pcore->aLists[pvocalloc->nStealLevel] + 1;
        if (pvocalloc->nStealLevel == VOC_STEAL_NEVER) {
            plistEnd--;
        }
        for (; plist < plistEnd; plist++) {
            for (pvSuck = (TVoice*)plist->pHead; pvSuck != NULL; pvSuck = (TVoice*)pvSuck->link.pNext) {
                suckVols.nVolume = HwVoice_GetVolume(pvSuck->nHwVoice, 0);
                if (VoicePowerCompare(&pvocalloc->vols, &suckVols)) {
                    pv = pvSuck;
                    break;
                }
            }
            if (pv != NULL) {
                if (pv->pfnCallback != NULL) {
                    pv->pfnCallback(pv, VOC_END_STOLEN);
                }
                if (pcore->free.nFree != 0) {
                    Voc_Delete(pv);
                    pv = NULL;
                } else {
                    HwVoice_StartOrRelease(pv->nHwVoice, 0);
                    UList_DeleteAt(plist, &pv->link);
                    steal = 1;
                }
                break;
            }
        }
    }
    if (pcore->free.nFree != 0) {
        pv = (TVoice*)UPool_Alloc(&pcore->free);
    }
    if (pv != NULL) {
        pv->nStealLevel = pvocalloc->nStealLevel;
        pv->uRate = 0;
        pv->nVolume = 0;
        pv->nEndDelay = 4;
        pv->pTone = NULL;
        pv->pfnCallback = pvocalloc->pfnCallback;
        pv->pUser = pvocalloc->pUser;
        pv->nIndex = pvocalloc->nIndex;
        pv->flags.n = pvocalloc->flags.n;
        pv->nUnread = 0;
        pv->flags.b.bHalf = 0;
        if (steal) {
            pv->flags.b.bSkipRender = 1;
        }
        if (pvocalloc->flags.b.bStream) {
            if (pv->uAram != 0) {
                AudAram_FreeStreamBuffer(pv->uAram);
            }
            pv->uAram = AudAram_AllocStreamBuffer();
            // never so: with every buffer taken it answers the end of the buffers
            if (pv->uAram == 0) {
                Voc_Delete(pv);
                return NULL;
            }
            pv->uPlayPos = pv->uAram;
        }
        UList_PushTail(&pcore->aLists[pvocalloc->nStealLevel], &pv->link);
    }
    return pv;
}

// Whether the first sound is louder than the second.
static u8 VoicePowerCompare(TVocVolumes* pVolsA, TVocVolumes* pVolsB) {
    return pVolsA->nVolume > pVolsB->nVolume;
}

// Sets a voice up to play its tone, for Voc_Render to start: at a random rate in the tone's range times
// initRateFactor, and volume velocity (0-127).
void Voc_Start(TVoice* pv, TVocMod* pmod, f32 initRateFactor, u8 velocity) {
    u16 chd = pv->nHwVoice;
    TTone* ptone = pv->pTone;
    VoiceEnvelope env = ptone->env;
    VoiceEnvelope* pEnv = &env;
    u32 uRate = ptone->uMinRate + Aud_RandomBelow(ptone->uMaxRate - ptone->uMinRate);

    if (pmod->flags.n != 0) {
        // the envelope itself is used as an address here
        if (pmod->flags.b.bAttack) {
            (*(VoiceEnvelope**)pEnv)->nAttack = pmod->aAdsr[0];
        }
        if (pmod->flags.b.bDecay) {
            (*(VoiceEnvelope**)pEnv)->nDecay = pmod->aAdsr[1];
        }
    }
    pv->uRate = audfrac_MulU(uRate, initRateFactor);
    pv->nVolume = velocity;
    pv->flags.b.bStart = 1;
    HwVoice_SetSound(chd, ptone->pHeader);
    HwVoice_SetEnvelope(chd, pEnv);
}

// Sets a stream's or a movie's voice up to loop over the first uLen bytes of its ARAM buffer at nRate
// Hz, for Voc_Render to start. Once released it fades out, eight times as slowly with bSlowRelease.
void Voc_StartStream(TVoice* pv, u32 uLen, u32 nRate, u8 bSlowRelease) {
    VoiceEnvelope env;
    SoundHeader hdr;
    u16 chd;

    *(u32*)&env = 0;
    chd = pv->nHwVoice;
    env.nAttack = 0x200;
    env.nDecay = 0;
    env.nSustain = 0xF;
    env.nRelease = bSlowRelease ? 0x10 : 0x80;
    pv->uRate = nRate;
    pv->nVolume = 0x7F;
    pv->flags.b.bStart = 1;
    Mem_set(&hdr, 0, sizeof(hdr));
    hdr.bLoop = 1;
    // in 4-bit units, the start past the first frame's header
    hdr.uStart = hdr.uEnd = pv->uAram;
    hdr.uStart *= 2;
    hdr.uStart += 2;
    hdr.uEnd += uLen;
    hdr.uEnd *= 2;
    hdr.uEnd -= 1;
    hdr.uLoop = hdr.uStart;
    // from Hz to 16.16 fixed point, 1.0 being 32000 Hz
    pv->uRate = (f32)pv->uRate * 2.048f;
    HwVoice_SetSound(chd, &hdr);
    HwVoice_SetEnvelope(chd, &env);
}

// Passes a voice's volume, pans and pitch on to its hardware voice, starting one that has just been
// set up. The first call on a voice taken over from another sound does nothing.
void Voc_Render(TVoice* pv, TVocMod* pmod) {
    u16 chd = pv->nHwVoice;
    u32 pitch;
    u8 dopitch;
    int bPlaying;
    u8 reverbon;

    if (!pv->flags.b.bSkipRender) {
        pitch = pv->uRate;
        if (pv->flags.b.bStart) {
            reverbon = !pv->flags.b.bNoReverb;
            HwVoice_StartOrRelease(chd, 1);
            HwVoice_SetReverb(chd, reverbon, reverbon);
            bPlaying = 0;
            pv->flags.b.bStart = 0;
            dopitch = 1;
        } else {
            bPlaying = 1;
            dopitch = 0;
        }
        if (pmod->flags.b.bVolume) {
            HwVoice_SetVolume(chd, pmod->nVolume, 0, bPlaying);
            HwVoice_SetPan(chd, pmod->nPan, HWVOICE_PAN, bPlaying);
            HwVoice_SetPan(chd, pmod->nSPan, HWVOICE_SPAN, bPlaying);
        }
        if (pmod->flags.b.bPitch) {
            pitch = audfrac_MulU(pv->uRate, pmod->fPitch);
            dopitch = 1;
        }
        if (dopitch) {
            HwVoice_SetRate(chd, pitch, bPlaying);
        }
    } else {
        pv->flags.b.bSkipRender = 0;
    }
}

// Pauses or resumes a voice. Nothing for NULL, or for a stream's voice Voc_PauseAll left paused.
void Voc_Pause(TVoice* pv, u8 on) {
    if (pv != NULL && !pv->flags.b.bHeld) {
        HwVoice_Pause(pv->nHwVoice, on);
    }
}

// Lets a voice fade out. It is now among the first to be stolen; Voc_Cycle frees it once it is silent.
void Voc_Stop(TVoice* pv) {
    if (!pv->flags.b.bStopped) {
        HwVoice_StartOrRelease(pv->nHwVoice, 0);
        if (pv->nStealLevel > VOC_STEAL_FIRST) {
            UList_DeleteAt(&gVocCores->aLists[pv->nStealLevel], &pv->link);
            UList_PushHead(&gVocCores->aLists[VOC_STEAL_FIRST], &pv->link);
            pv->nStealLevel = VOC_STEAL_FIRST;
        }
        pv->flags.b.bStopped = 1;
    }
}

// Lets a voice fade out, its track done with it: nothing is called back when it ends. A stream's voice
// is silenced at once and gives its ARAM buffer back.
void Voc_Delete(TVoice* pv) {
    Voc_Stop(pv);
    pv->pfnCallback = NULL;
    pv->pUser = NULL;
    pv->nIndex = 0;
    if (pv->flags.b.bStream) {
        Voc_Pause(pv, 1);
        if (pv->uAram != 0) {
            AudAram_FreeStreamBuffer(pv->uAram);
            pv->uAram = 0;
            pv->uPlayPos = 0;
        }
    }
}

// Once a frame: frees the voices on list VOC_STEAL_FIRST that have ended and tells their tracks.
void Voc_Cycle(void) {
    TVoCore* pcore = gVocCores;
    TVoCore* pend = gVocCores + 1;
    TVoice* pv;
    TVoice* pnext;

    gVocUnreadInUse = AUD_NUM_VOICES;
    for (; pcore < pend; pcore++) {
        for (pv = (TVoice*)pcore->aLists[VOC_STEAL_FIRST].pHead; pv != NULL; pv = pnext) {
            pnext = (TVoice*)pv->link.pNext;
            if (pv->nEndDelay <= 0) {
                if (HwVoice_IsFree(pv->nHwVoice)) {
                    UList_DeleteAt(&pcore->aLists[VOC_STEAL_FIRST], &pv->link);
                    UPool_Free(&pcore->free, (TListSglLink*)pv);
                    HwVoice_OnVoiceFreed_Empty(pv->nHwVoice, pv->flags.b.bLoops != 0);
                    if (pv->flags.b.bStream) {
                        pv->flags.b.bHalf = 0;
                        if (pv->uAram != 0) {
                            AudAram_FreeStreamBuffer(pv->uAram);
                            pv->uAram = 0;
                            pv->uPlayPos = 0;
                        }
                    }
                    pv->nStealLevel = VOC_STEAL_FREE;
                    pv->flags.n = 0;
                    if (pv->pfnCallback != NULL) {
                        pv->pfnCallback(pv, VOC_END_DONE);
                        pv->pfnCallback = NULL;
                        pv->pUser = NULL;
                        pv->nIndex = 0;
                    }
                }
            } else {
                pv->nEndDelay--;
            }
        }
        gVocUnreadInUse -= (u8)pcore->free.nFree;
    }
}

// Pauses or resumes every voice. With spinupDelay (a disc error) resuming leaves the streams' voices
// paused for Stm_Tick to resume once the drive is fine.
void Voc_PauseAll(u8 on, u8 spinupDelay) {
    TVoCore* pcore = gVocCores;
    TVoCore* pend = gVocCores + 1;
    TVoice* pv;
    TVoice* pvend;

    if (on) {
        gbVocPauseForward = 1 - gbVocPauseForward;
    }
    for (; pcore < pend; pcore++) {
        pv = pcore->aVoices;
        pvend = pcore->aVoices + AUD_NUM_VOICES;
        if (gbVocPauseForward != 0) {
            for (; pv < pvend; pv++) {
                if (on) {
                    HwVoice_Pause(pv->nHwVoice, 1);
                } else if (spinupDelay && pv->flags.b.bStream) {
                    pv->flags.b.bHeld = 1;
                } else {
                    HwVoice_Pause(pv->nHwVoice, 0);
                }
            }
        } else {
            for (pvend--; pcore->aVoices <= pvend; pvend--) {
                if (on) {
                    HwVoice_Pause(pvend->nHwVoice, 1);
                } else if (spinupDelay && pvend->flags.b.bStream) {
                    pvend->flags.b.bHeld = 1;
                } else {
                    HwVoice_Pause(pvend->nHwVoice, 0);
                }
            }
        }
    }
}

// Whether a stream's voice has crossed into the other half of its ARAM buffer since the last call. Then
// *puDoneHalf gets the half it has left, free to be refilled.
u8 Voc_CheckStreamHalfDone(TVoice* pv, u32* puDoneHalf) {
    u32 uPos = HwVoice_GetPlayPos(pv->nHwVoice);
    u32 uAram = pv->uAram;
    u32 uHalf;
    u8 bCrossed = 0;

    uHalf = uAram + STMBLOCK_DATA_SIZE;

    if (uPos < uHalf && pv->uPlayPos >= uHalf) {
        *puDoneHalf = uHalf;
        bCrossed = 1;
    } else if (uPos >= uHalf && pv->uPlayPos < uHalf) {
        bCrossed = 1;
        *puDoneHalf = uAram;
    }
    pv->uPlayPos = uPos;
    return bCrossed;
}

// The sound engine's product of two unsigned fractions: here a rate and a pitch factor.
static f32 audfrac_MulU(f32 v1, f32 v2) {
    return v1 * v2;
}
