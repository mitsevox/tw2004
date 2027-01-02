// AudHwVoice.c: the sound engine's hardware voices: NUM_VOICES wrappers around the GameCube sound
// library's voices (gpHwVoices), which hlaudvoice.c's voices play on. The setters store a voice's settings
// and the mixer callback, run after every audio frame, hands them to the library.

#include "core/audhardware.h"
#include "core/goaram.h"
#include "core/audcontainers.h"

Voice* gpHwVoices;              // the voices, NUM_VOICES of them (HwVoice_InitModule)

static void   HwVoice_MixerCallback(void);
static void   HwVoice_DroppedCallback(void* pVpb);
static u8     HwVoice_Acquire(s16 nVoice);
static void   HwVoice_Reset(s16 nVoice);
static s16    HwVoice_VolumeToDb(s16 nVolume);

// The mixer callback (registered by HwVoice_InitModule), run after every audio frame. For each
// voice: ask for a lost hardware voice back after its wait; stop and reset a playing one whose
// position is more than 0x40000 nibbles before its end address (or past it: the difference is
// unsigned) while above nibble 0x8800; pass changed settings on to the hardware; reset one whose
// hardware voice has stopped (states 3, 4 and 6); start, release, pause and resume it; step its
// volume envelope.
static void HwVoice_MixerCallback(void) {
    s16 i;
    Voice* p;
    u8 bMoved;
    u16 nOld;
    s32 nLevel;
    u8 bStage;
    AXVPB* pVpb;
    u32* pDst;
    u32* pSrc;
    p = gpHwVoices;
    for (i = 0; i < NUM_VOICES; i++, p++) {
        bMoved = 0;
        if (p->flags.b.bLost) {
            p->flags.b.nReacquireDelay--;
            if (p->flags.b.nReacquireDelay != 0) continue;
            if (HwVoice_Acquire(i)) {
                HwVoice_Reset(i);
                p->flags.b.bLost = 0;
            } else {
                p->flags.b.nReacquireDelay = 0xFF;
            }
        }
        // both reads are a u32 at a 2-byte boundary (see HwVoice_GetPlayPos).
        pVpb = p->pVpb;
        if (pVpb->state != 0 && *(u32*)&pVpb->endAddressHi - *(u32*)&pVpb->currentAddressHi > 0x40000 &&
            *(u32*)&pVpb->currentAddressHi > 0x8800) {
            AXSetVoiceState(pVpb, 0);
            HwVoice_Reset(i);
        }
        if (p->flags.b.bSetPan) {
            p->flags.b.bSetPan = 0;
            MIXSetPan(p->pVpb, p->nPan);
            bMoved = 1;
        }
        if (p->flags.b.bSetSPan) {
            p->flags.b.bSetSPan = 0;
            MIXSetSPan(p->pVpb, p->nSPan);
            bMoved = 1;
        }
        if (p->flags.b.bSetSrc) {
            p->flags.b.bSetSrc = 0;
            AXSetVoiceSrcRatio(p->pVpb, (1.0f / 65536.0f) * p->uRate);
        }
        if (p->flags.b.bSetAuxA) {
            p->flags.b.bSetAuxA = 0;
            MIXSetAuxA(p->pVpb, p->nAuxA);
        }
        if (p->flags.b.bSetAdpcm) {
            p->flags.b.bSetAdpcm = 0;
            p->flags.b.bAdpcmSet = 1;
            AXSetVoiceAdpcm(p->pVpb, p->aCoefficients);
        }
        if (p->flags.b.bSetLoop) {
            p->flags.b.bSetLoop = 0;
            AXSetVoiceAdpcmLoop(p->pVpb, &p->nLoopPredScale);
        }
        if ((p->flags.b.nState == 3 || p->flags.b.nState == 4 || p->flags.b.nState == 6) &&
            p->pVpb->state == 0) {
            HwVoice_Reset(i);
        }
        if (p->flags.b.bStart) {
            if (!bMoved && p->uRate != 0) {
                pVpb = p->pVpb;
                if (p->flags.b.bStreamed && !p->flags.b.bAdpcmSet) {
                    HwVoice_Reset(i);
                } else {
                    // 0x4C bytes copied as words to a 2-byte boundary.
                    pDst = (u32*)&pVpb->loopFlag;
                    pSrc = (u32*)&p->bLoop;
                    pDst[0] = pSrc[0];
                    pDst[1] = pSrc[1];
                    pDst[2] = pSrc[2];
                    pDst[3] = pSrc[3];
                    pDst[4] = pSrc[4];
                    pDst[5] = pSrc[5];
                    pDst[6] = pSrc[6];
                    pDst[7] = pSrc[7];
                    pDst[8] = pSrc[8];
                    pDst[9] = pSrc[9];
                    pDst[10] = pSrc[10];
                    pDst[11] = pSrc[11];
                    pDst[12] = pSrc[12];
                    pDst[13] = pSrc[13];
                    pDst[14] = pSrc[14];
                    pDst[15] = pSrc[15];
                    pDst[16] = pSrc[16];
                    pDst[17] = pSrc[17];
                    pDst[18] = pSrc[18];
                    p->pVpb->sync |= 0x161000;
                    p->flags.b.bStart = 0;
                    p->flags.b.nState = 3;
                    p->flags.b.nEnvStage = 0;
                    p->nEnvLevel = 0;
                    p->nEnvTarget = 0xFFFF;
                    AXSetVoiceType(p->pVpb, p->flags.b.bStreamed != 0);
                    AXSetVoiceState(p->pVpb, 1);
                }
            }
        } else if (p->flags.b.bRelease) {
            p->flags.b.bRelease = 0;
            p->flags.b.nEnvStage = 3;
            p->nEnvTarget = 0;
        } else if (p->flags.b.nPausePasses != 0) {
            // a pause: the first pass mutes the voice, the next stops it
            switch (p->flags.b.nPausePasses) {
            case 2:
                p->flags.b.nState = 4;
                MIXMute(p->pVpb);
                break;
            case 1:
                AXSetVoiceState(p->pVpb, 0);
                p->flags.b.nState = 5;
                break;
            }
            p->flags.b.nPausePasses--;
        } else if (p->flags.b.bResume && !bMoved && p->flags.b.nState >= 3) {
            p->flags.b.bResume = 0;
            if (*(u32*)&p->pVpb->currentAddressHi > 0x8800) {
                if (p->flags.b.nEnvStage != 3) {
                    p->flags.b.nState = 3;
                } else {
                    p->flags.b.nState = 6;
                }
                MIXUnMute(p->pVpb);
                AXSetVoiceState(p->pVpb, 1);
            }
        }
        if (p->flags.b.nState == 3 || p->flags.b.nState == 4 || p->flags.b.nState == 6) {
            nOld = p->nEnvLevel;
            nLevel = nOld;
            bStage = 0;
            if (nOld == p->nEnvTarget) {
                if (p->flags.b.nEnvStage < 2) {
                    p->flags.b.nEnvStage++;
                    if (p->flags.b.nEnvStage == 1) {
                        p->nEnvTarget = (p->env.nSustain << 12) | 0xFFF;
                    }
                    bStage = 1;
                } else if (p->flags.b.nEnvStage == 3) {
                    AXSetVoiceState(p->pVpb, 0);
                }
            }
            switch (p->flags.b.nEnvStage) {
            case 0:
                nLevel += p->env.nAttack * 16;
                if (nLevel > 0xFFFF) {
                    nLevel = 0xFFFF;
                }
                break;
            case 1:
                nLevel -= p->env.nDecay * 0x1000;
                if (nLevel < p->nEnvTarget) {
                    nLevel = p->nEnvTarget;
                }
                break;
            case 2:
                break;
            case 3:
                nLevel -= p->env.nRelease * 16;
                if (nLevel < 0) {
                    nLevel = 0;
                }
                break;
            }
            if (bStage || nLevel != nOld || p->flags.b.bSetInput) {
                p->nEnvLevel = nLevel;
                p->flags.b.bSetInput = 0;
                // the envelope's level (0..0xFFFF) scales the voice's volume (nVolumeDb, dB x 10)
                nLevel *= p->nVolumeDb + 0x400;
                MIXSetInput(p->pVpb, nLevel / 0x10000 - 0x3FF);
            }
        }
    }
    MIXUpdateSettings();
}

// The hardware dropped a voice (to play one of higher priority): mark ours lost and stop it. The
// mixer callback asks for it back after 255 passes.
static void HwVoice_DroppedCallback(void* pVpb) {
    u16 i;
    Voice* p;
    for (i = 0; i < NUM_VOICES; i++) {
        p = &gpHwVoices[i];
        if (p->pVpb == pVpb) {
            p->flags.b.bLost = 1;
            p->flags.b.nReacquireDelay = 0xFF;
            AXSetVoiceState(p->pVpb, 0);
            return;
        }
    }
}

// Take a hardware voice for voice nVoice; returns whether one was free.
static u8 HwVoice_Acquire(s16 nVoice) {
    AXVPB* pVpb = AXAcquireVoice(1, HwVoice_DroppedCallback, nVoice);
    Voice* p = &gpHwVoices[nVoice];
    if (pVpb) {
        p->pVpb = pVpb;
        AXSetVoiceSrcType(pVpb, 1);
    }
    return pVpb != NULL;
}

// Reset a voice: silent, centred, all flags clear.
static void HwVoice_Reset(s16 nVoice) {
    Voice* p = &gpHwVoices[nVoice];
    p->flags.u = 0;
    p->nVolume = 0;
    p->nVolumeDb = VOLUME_MIN;
    p->nAuxA = VOLUME_MIN;
    p->uRate = 0;
    p->nPan = 64;
    p->nSPan = 127;
    MIXInitChannel(p->pVpb, 0, VOLUME_MIN, VOLUME_MIN, VOLUME_MIN, 64, 127, 0);
}

// Aud_InitOnce's first step: start the audio libraries (AI, ARQ, AX, MIX; the mixer's sound mode
// from the console's setting) and the voice table, NUM_VOICES voices, each given a hardware voice
// and reset, then register HwVoice_MixerCallback. Returns 1.
u8 HwVoice_InitModule(void) {
    s16 i;
    AIInit(NULL);
    ARQInit();
    AXInit();
    MIXInit();
    AXSetMode(0);
    MIXSetSoundMode(OSGetSoundMode());
    gpHwVoices = AudMem_Alloc(NUM_VOICES * sizeof(Voice));
    Mem_set(gpHwVoices, 0, NUM_VOICES * sizeof(Voice));
    for (i = 0; i < NUM_VOICES; i++) {
        HwVoice_Acquire(i);
        HwVoice_Reset(i);
    }
    AXRegisterCallback(HwVoice_MixerCallback);
    return 1;
}

// Ses_Init's step for the hardware voices: nothing to set up; returns 1.
u8 HwVoice_InitSession(void) {
    return 1;
}

// The sound session's exit step (hlaudsession.c) for the hardware voices: release every voice.
void HwVoice_ExitSession(void) {
    u16 i;
    for (i = 0; i < NUM_VOICES; i++) {
        HwVoice_StartOrRelease(i, 0);
    }
}

// Whether a voice is free: idle, and not waiting to get its hardware voice back.
u8 HwVoice_IsFree(u16 nVoice) {
    Voice* p = &gpHwVoices[nVoice];
    return (p->flags.b.nState == 0 || p->flags.b.nState == 1) && !p->flags.b.bLost;
}

// Start a set-up voice (bOn), or release a playing one into its envelope's release.
void HwVoice_StartOrRelease(u16 nVoice, u8 bOn) {
    Voice* p = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    if (bOn) {
        if (p->flags.b.nState == 1) {
            p->flags.b.nState = 2;
            p->flags.b.bStart = 1;
            p->flags.b.bRelease = 0;
            p->flags.b.bResume = 0;
        }
    } else if (p->flags.b.nState >= 2) {
        p->flags.b.nState = 6;
        p->flags.b.bStart = 0;
        p->flags.b.bRelease = 1;
        p->flags.b.bResume = 0;
    }
    OSRestoreInterrupts(bEnabled);
}

// Pause a started voice (a released one is silenced instead), or resume it.
void HwVoice_Pause(u16 nVoice, u8 bPause) {
    Voice* p = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    if (p->flags.b.nState >= 2) {
        if (bPause) {
            if (p->flags.b.nState == 6) {
                HwVoice_SetVolume(nVoice, 0, 0, 0);
            } else {
                p->flags.b.nPausePasses = 2;
                p->flags.b.bResume = 0;
            }
        } else {
            p->flags.b.bResume = 1;
        }
    }
    OSRestoreInterrupts(bEnabled);
}

// Where a voice is in its sound, in bytes of ARAM: from the hardware once it plays.
u32 HwVoice_GetPlayPos(u16 nVoice) {
    Voice* p = &gpHwVoices[nVoice];
    if (p->flags.b.nState <= 2) {
        return p->uStart >> 1;
    }
    // fake match: one 32-bit load across both halves (combining them in C loads each alone).
    return *(u32*)&p->pVpb->currentAddressHi >> 1;
}

// Set a voice up to play the sound pHdr describes (state 1, for HwVoice_StartOrRelease to start):
// its ARAM addresses and loop settings and, for a sound whose start is at nibble 0x106800 (ARAM
// byte 0x83400) or above, its ADPCM coefficients and first frame header. One that starts below is
// flagged bStreamed instead: it plays as AX voice type 1, and the mixer resets it rather than start it
// until HwVoice_SetStreamDecoder or HwVoice_SetMovieDecoder has passed its coefficients on.
void HwVoice_SetSound(u16 nVoice, SoundHeader* pHdr) {
    Voice* p = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    p->bLoop = pHdr->bLoop;
    p->nFormat = 0;
    p->uLoop = pHdr->uLoop;
    p->uEnd = pHdr->uEnd;
    p->uStart = pHdr->uStart;
    if (pHdr->uStart < 0x106800) {
        p->flags.b.bStreamed = 1;
    } else {
        p->aCoefficients[0] = pHdr->aCoefficients[0];
        p->aCoefficients[1] = pHdr->aCoefficients[1];
        p->aCoefficients[2] = pHdr->aCoefficients[2];
        p->aCoefficients[3] = pHdr->aCoefficients[3];
        p->aCoefficients[4] = pHdr->aCoefficients[4];
        p->aCoefficients[5] = pHdr->aCoefficients[5];
        p->aCoefficients[6] = pHdr->aCoefficients[6];
        p->aCoefficients[7] = pHdr->aCoefficients[7];
        p->nPredScale = pHdr->nPredScale;
        p->flags.b.bStreamed = 0;
    }
    p->nLoopPredScale = pHdr->nLoopPredScale;
    p->nLoopYn1 = pHdr->nLoopYn1;
    p->nLoopYn2 = pHdr->nLoopYn2;
    p->flags.b.nState = 1;
    OSRestoreInterrupts(bEnabled);
}

// A voice's volume as last set (0..0x3FFF, HwVoice_SetVolume). nUnused is not read.
s16 HwVoice_GetVolume(u16 nVoice, int nUnused) {
    return gpHwVoices[nVoice].nVolume;
}

// Set a voice's volume, clamped to 0..0x3FFF; its dB value (HwVoice_VolumeToDb) goes to the mixer
// on the next pass. a and b are not used (callers pass 0, and hlaudvoice.c Voc_Render its
// bPlaying).
void HwVoice_SetVolume(u16 nVoice, s16 nVolume, int a, int b) {
    Voice* p = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    if (nVolume < 0) {
        nVolume = 0;
    } else if (nVolume > 0x3FFF) {
        nVolume = 0x3FFF;
    }
    if (p->nVolume != nVolume) {
        p->nVolume = nVolume;
        p->nVolumeDb = HwVoice_VolumeToDb(nVolume);
        p->flags.b.bSetInput = 1;
    }
    OSRestoreInterrupts(bEnabled);
}

// A volume (0..0x3FFF) in dB x 10, for the mixer: each halving takes 6 dB off, down to VOLUME_MIN.
static s16 HwVoice_VolumeToDb(s16 nVolume) {
    s16 nDb;
    f32 fDb;
    nVolume >>= 1;
    if (nVolume <= 0) return VOLUME_MIN;
    if (nVolume >= 0x3FFF) return 0;
    fDb = 16383.0f;
    fDb /= nVolume;
    fDb = logf(fDb);
    fDb *= -86.5617f;
    nDb = fDb;
    if (nDb < VOLUME_MIN) {
        nDb = VOLUME_MIN;
    }
    return nDb;
}

// Set a voice's pan; the surround pan (HWVOICE_SPAN) is not passed on. bPlaying is not used: the
// caller passes it to every voice setter.
void HwVoice_SetPan(u16 nVoice, u8 nPan, int nMode, int bPlaying) {
    Voice* p = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    if (nMode == HWVOICE_PAN) {
        p->flags.b.bSetPan = 1;
        p->nPan = nPan;
    }
    OSRestoreInterrupts(bEnabled);
}

// Set a voice's playback rate, 16.16 fixed point (0x10000 plays the sound at its own rate); 0 or
// the rate it has already is ignored. a is not used (hlaudvoice.c Voc_Render passes its bPlaying).
void HwVoice_SetRate(u16 nVoice, u32 u, int a) {
    Voice* p = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    if (p->uRate != u && u != 0) {
        p->uRate = u;
        p->flags.b.bSetSrc = 1;
    }
    OSRestoreInterrupts(bEnabled);
}

// Set a voice's envelope; a zero attack, decay or release becomes the fastest.
void HwVoice_SetEnvelope(u16 nVoice, VoiceEnvelope* pEnv) {
    Voice* p = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    p->env = *pEnv;
    // fake match: each test is on the step the mixer takes (the field times 16 or 0x1000), and
    // each field is filled with all ones of a u16 or u8 (unsigned bit-fields keep the low bits).
    if (p->env.nAttack * 16 == 0) {
        p->env.nAttack = 0xFFFF;
    }
    if (p->env.nDecay * 0x1000 == 0) {
        p->env.nDecay = 0xFF;
    }
    if (p->env.nRelease * 16 == 0) {
        p->env.nRelease = 0xFFFF;
    }
    OSRestoreInterrupts(bEnabled);
}

// Turn a voice's reverb send (aux A) on at -15 dB when either flag is set, else off. The callers
// pass one flag twice.
void HwVoice_SetReverb(u16 nVoice, u8 bA, u8 bB) {
    Voice* p = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    if (bA || bB) {
        p->nAuxA = -150;
        p->flags.b.bSetAuxA = 1;
        p->flags.b.bAuxA = 1;
    } else {
        p->nAuxA = VOLUME_MIN;
        p->flags.b.bSetAuxA = 1;
        p->flags.b.bAuxA = 0;
    }
    OSRestoreInterrupts(bEnabled);
}

// A streamed sound's first chunk (nBuffer 0, the first half of its ARAM buffer) sets the voice's
// decoder: the chunk's coefficients and its first frame's header, also used when it loops.
void HwVoice_SetStreamDecoder(u16 nVoice, StmBlock* pChunk, u32 uSize, int nBuffer) {
    Voice* p = &gpHwVoices[nVoice];
    if (nBuffer == 0) {
        u8 nHeader = pChunk->aData[0];
        int bEnabled = OSDisableInterrupts();
        p->aCoefficients[0] = pChunk->aCoefficients[0];
        p->aCoefficients[1] = pChunk->aCoefficients[1];
        p->aCoefficients[2] = pChunk->aCoefficients[2];
        p->aCoefficients[3] = pChunk->aCoefficients[3];
        p->aCoefficients[4] = pChunk->aCoefficients[4];
        p->aCoefficients[5] = pChunk->aCoefficients[5];
        p->aCoefficients[6] = pChunk->aCoefficients[6];
        p->aCoefficients[7] = pChunk->aCoefficients[7];
        p->nPredScale = nHeader;
        p->nLoopPredScale = nHeader;
        if (!p->flags.b.bAdpcmSet) {
            p->flags.b.bSetAdpcm = 1;
        }
        p->flags.b.bSetLoop = 1;
        OSRestoreInterrupts(bEnabled);
    }
}

// Set a movie voice's decoder from a block of the movie's sound, for channel nChannel
// (MOVIE_CHANNEL_*). The ring's first block (nPlace MOVIE_PLACE_FIRST) also sets the header used when
// it loops.
void HwVoice_SetMovieDecoder(u16 nVoice, MovieSoundBlock* pBlock, int nChannel, int nPlace) {
    Voice* p = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    u32* pCoefs;
    u16 nHeader;
    // the coefficients are copied as words from a 2-byte boundary
    if (nChannel == MOVIE_CHANNEL_LEFT) {
        pCoefs = (u32*)pBlock->aCoefficientsL;
        nHeader = pBlock->aDataL[0];
    } else {
        pCoefs = (u32*)pBlock->aCoefficientsR;
        nHeader = pBlock->aDataR[0];
    }
    p->aCoefficients[0] = pCoefs[0];
    p->aCoefficients[1] = pCoefs[1];
    p->aCoefficients[2] = pCoefs[2];
    p->aCoefficients[3] = pCoefs[3];
    p->aCoefficients[4] = pCoefs[4];
    p->aCoefficients[5] = pCoefs[5];
    p->aCoefficients[6] = pCoefs[6];
    p->aCoefficients[7] = pCoefs[7];
    if (!p->flags.b.bAdpcmSet) {
        p->flags.b.bSetAdpcm = 1;
    }
    p->nPredScale = nHeader;
    if (nPlace == MOVIE_PLACE_FIRST) {
        p->nLoopPredScale = nHeader;
        p->flags.b.bSetLoop = 1;
    }
    OSRestoreInterrupts(bEnabled);
}

// Called by Voc_Cycle for each voice it frees, with its hardware voice and whether it looped; empty.
void HwVoice_OnVoiceFreed(u16 nVoice, int bLoops) {
}

// Once a frame, from Aud_EmiCycle after Voc_Cycle; empty.
void HwVoice_Cycle(void) {
}
