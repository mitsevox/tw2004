// AudHwVoice.c: the sound engine's hardware voices: NUM_VOICES wrappers around the GameCube sound
// library's voices (gpHwVoices), which hlaudvoice.c's voices play on. The setters store a voice's settings
// and the mixer callback, run after every audio frame, hands them to the library.

#include "core/audhardware.h"
#include "core/goaram.h"
#include "core/audcontainers.h"

Voice* gpHwVoices;              // NUM_VOICES of them

static void   HwVoice_MixerCallback(void);
static void   HwVoice_DroppedCallback(void* pVpb);
static u8     HwVoice_Acquire(s16 nVoice);
static void   HwVoice_Reset(s16 nVoice);
static s16    HwVoice_VolumeToDb(s16 nVolume);

// Run after every audio frame. For each voice: hands its changed settings to the sound library, resets it
// once its sound has ended, starts, releases, pauses or resumes it, and moves its envelope on. A voice whose
// hardware voice was dropped waits until it can have one again. A playing voice that is out of bounds,
// past its end or too far before it, is stopped and reset.
static void HwVoice_MixerCallback(void) {
    s16 i;
    Voice* pVoice;
    u8 bPanChanged;
    u16 nOldLevel;
    s32 nLevel;
    u8 bNewStage;
    AXVPB* pVpb;
    u32* pDst;
    u32* pSrc;
    pVoice = gpHwVoices;
    for (i = 0; i < NUM_VOICES; i++, pVoice++) {
        bPanChanged = 0;
        if (pVoice->flags.b.bLost) {
            pVoice->flags.b.nReacquireDelay--;
            if (pVoice->flags.b.nReacquireDelay != 0) continue;
            if (HwVoice_Acquire(i)) {
                HwVoice_Reset(i);
                pVoice->flags.b.bLost = 0;
            } else {
                pVoice->flags.b.nReacquireDelay = HWVOICE_REACQUIRE_DELAY;
            }
        }
        // unsigned, so a position past the end leaves a huge number too; one in the silent block is fine
        pVpb = pVoice->pVpb;
        if (pVpb->state != AX_PB_STATE_STOP &&
            *(u32*)&pVpb->endAddressHi - *(u32*)&pVpb->currentAddressHi > HWVOICE_MAX_LEFT &&
            *(u32*)&pVpb->currentAddressHi > ARAM_STREAM_START * 2) {
            AXSetVoiceState(pVpb, AX_PB_STATE_STOP);
            HwVoice_Reset(i);
        }
        if (pVoice->flags.b.bSetPan) {
            pVoice->flags.b.bSetPan = 0;
            MIXSetPan(pVoice->pVpb, pVoice->nPan);
            bPanChanged = 1;
        }
        if (pVoice->flags.b.bSetSPan) {
            pVoice->flags.b.bSetSPan = 0;
            MIXSetSPan(pVoice->pVpb, pVoice->nSPan);
            bPanChanged = 1;
        }
        if (pVoice->flags.b.bSetSrc) {
            pVoice->flags.b.bSetSrc = 0;
            AXSetVoiceSrcRatio(pVoice->pVpb, (1.0f / 65536.0f) * pVoice->uRate);
        }
        if (pVoice->flags.b.bSetAuxA) {
            pVoice->flags.b.bSetAuxA = 0;
            MIXSetAuxA(pVoice->pVpb, pVoice->nAuxA);
        }
        if (pVoice->flags.b.bSetAdpcm) {
            pVoice->flags.b.bSetAdpcm = 0;
            pVoice->flags.b.bAdpcmSet = 1;
            AXSetVoiceAdpcm(pVoice->pVpb, pVoice->aCoefficients);
        }
        if (pVoice->flags.b.bSetLoop) {
            pVoice->flags.b.bSetLoop = 0;
            AXSetVoiceAdpcmLoop(pVoice->pVpb, &pVoice->nLoopPredScale);
        }
        if ((pVoice->flags.b.nState == HWVOICE_PLAYING || pVoice->flags.b.nState == HWVOICE_PAUSING ||
             pVoice->flags.b.nState == HWVOICE_RELEASED) && pVoice->pVpb->state == AX_PB_STATE_STOP) {
            HwVoice_Reset(i);
        }
        if (pVoice->flags.b.bStart) {
            // a changed pan puts the start off to the next pass
            if (!bPanChanged && pVoice->uRate != 0) {
                pVpb = pVoice->pVpb;
                if (pVoice->flags.b.bStreamed && !pVoice->flags.b.bAdpcmSet) {
                    HwVoice_Reset(i);
                } else {
                    // the addresses, decoder state, rate and loop state, bLoop to nLoopYn1
                    pDst = (u32*)&pVpb->loopFlag;
                    pSrc = (u32*)&pVoice->bLoop;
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
                    pVoice->pVpb->sync |= AX_SYNC_FLAG_COPYADDR | AX_SYNC_FLAG_COPYADPCM |
                                          AX_SYNC_FLAG_COPYSRC | AX_SYNC_FLAG_COPYADPCMLOOP;
                    pVoice->flags.b.bStart = 0;
                    pVoice->flags.b.nState = HWVOICE_PLAYING;
                    pVoice->flags.b.nEnvStage = ENVSTAGE_ATTACK;
                    pVoice->nEnvLevel = 0;
                    pVoice->nEnvTarget = 0xFFFF;
                    AXSetVoiceType(pVoice->pVpb, pVoice->flags.b.bStreamed != 0);
                    AXSetVoiceState(pVoice->pVpb, AX_PB_STATE_RUN);
                }
            }
        } else if (pVoice->flags.b.bRelease) {
            pVoice->flags.b.bRelease = 0;
            pVoice->flags.b.nEnvStage = ENVSTAGE_RELEASE;
            pVoice->nEnvTarget = 0;
        } else if (pVoice->flags.b.nPausePasses != 0) {
            // the first pass mutes the voice, the next stops it
            switch (pVoice->flags.b.nPausePasses) {
            case 2:
                pVoice->flags.b.nState = HWVOICE_PAUSING;
                MIXMute(pVoice->pVpb);
                break;
            case 1:
                AXSetVoiceState(pVoice->pVpb, AX_PB_STATE_STOP);
                pVoice->flags.b.nState = HWVOICE_PAUSED;
                break;
            }
            pVoice->flags.b.nPausePasses--;
        } else if (pVoice->flags.b.bResume && !bPanChanged && pVoice->flags.b.nState >= HWVOICE_PLAYING) {
            pVoice->flags.b.bResume = 0;
            if (*(u32*)&pVoice->pVpb->currentAddressHi > ARAM_STREAM_START * 2) {
                if (pVoice->flags.b.nEnvStage != ENVSTAGE_RELEASE) {
                    pVoice->flags.b.nState = HWVOICE_PLAYING;
                } else {
                    pVoice->flags.b.nState = HWVOICE_RELEASED;
                }
                MIXUnMute(pVoice->pVpb);
                AXSetVoiceState(pVoice->pVpb, AX_PB_STATE_RUN);
            }
        }
        if (pVoice->flags.b.nState == HWVOICE_PLAYING || pVoice->flags.b.nState == HWVOICE_PAUSING ||
            pVoice->flags.b.nState == HWVOICE_RELEASED) {
            nOldLevel = pVoice->nEnvLevel;
            nLevel = nOldLevel;
            bNewStage = 0;
            if (nOldLevel == pVoice->nEnvTarget) {
                if (pVoice->flags.b.nEnvStage < ENVSTAGE_SUSTAIN) {
                    pVoice->flags.b.nEnvStage++;
                    if (pVoice->flags.b.nEnvStage == ENVSTAGE_DECAY) {
                        pVoice->nEnvTarget = (pVoice->env.nSustain << 12) | 0xFFF;
                    }
                    bNewStage = 1;
                } else if (pVoice->flags.b.nEnvStage == ENVSTAGE_RELEASE) {
                    AXSetVoiceState(pVoice->pVpb, AX_PB_STATE_STOP);
                }
            }
            switch (pVoice->flags.b.nEnvStage) {
            case ENVSTAGE_ATTACK:
                nLevel += pVoice->env.nAttack * 16;
                if (nLevel > 0xFFFF) {
                    nLevel = 0xFFFF;
                }
                break;
            case ENVSTAGE_DECAY:
                nLevel -= pVoice->env.nDecay * 0x1000;
                if (nLevel < pVoice->nEnvTarget) {
                    nLevel = pVoice->nEnvTarget;
                }
                break;
            case ENVSTAGE_SUSTAIN:
                break;
            case ENVSTAGE_RELEASE:
                nLevel -= pVoice->env.nRelease * 16;
                if (nLevel < 0) {
                    nLevel = 0;
                }
                break;
            }
            if (bNewStage || nLevel != nOldLevel || pVoice->flags.b.bSetInput) {
                pVoice->nEnvLevel = nLevel;
                pVoice->flags.b.bSetInput = 0;
                // the envelope scales the volume in dB: full level gives nVolumeDb, none -102.3 dB
                nLevel *= pVoice->nVolumeDb + 0x400;
                MIXSetInput(pVoice->pVpb, nLevel / 0x10000 - 0x3FF);
            }
        }
    }
    MIXUpdateSettings();
}

// The sound library has taken a hardware voice back: marks ours lost and stops it. The mixer callback
// asks for another HWVOICE_REACQUIRE_DELAY passes later.
static void HwVoice_DroppedCallback(void* pVpb) {
    u16 i;
    Voice* pVoice;
    for (i = 0; i < NUM_VOICES; i++) {
        pVoice = &gpHwVoices[i];
        if (pVoice->pVpb == pVpb) {
            pVoice->flags.b.bLost = 1;
            pVoice->flags.b.nReacquireDelay = HWVOICE_REACQUIRE_DELAY;
            AXSetVoiceState(pVoice->pVpb, AX_PB_STATE_STOP);
            return;
        }
    }
}

// Takes one of the sound library's voices for voice nVoice; returns whether it got one.
static u8 HwVoice_Acquire(s16 nVoice) {
    AXVPB* pVpb = AXAcquireVoice(AX_PRIORITY_LOWEST, HwVoice_DroppedCallback, nVoice);
    Voice* pVoice = &gpHwVoices[nVoice];
    if (pVpb) {
        pVoice->pVpb = pVpb;
        AXSetVoiceSrcType(pVpb, AX_SRC_TYPE_LINEAR);
    }
    return pVpb != NULL;
}

// Puts a voice back to idle: silent, panned to the middle and the front, all its flags clear.
static void HwVoice_Reset(s16 nVoice) {
    Voice* pVoice = &gpHwVoices[nVoice];
    pVoice->flags.u = 0;
    pVoice->nVolume = 0;
    pVoice->nVolumeDb = VOLUME_MIN;
    pVoice->nAuxA = VOLUME_MIN;
    pVoice->uRate = 0;
    pVoice->nPan = 64;
    pVoice->nSPan = 127;
    MIXInitChannel(pVoice->pVpb, 0, VOLUME_MIN, VOLUME_MIN, VOLUME_MIN, 64, 127, 0);
}

// The hardware voices' start-up step in Aud_InitOnce: starts the GameCube's sound libraries, takes a
// hardware voice for each of ours and sets the mixer callback going. Always 1.
u8 HwVoice_InitModule(void) {
    s16 i;
    AIInit(NULL);
    ARQInit();
    AXInit();
    MIXInit();
    AXSetMode(AX_MODE_STEREO);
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

// The hardware voices' step in Ses_Init: nothing to do. Always 1.
u8 HwVoice_InitSession(void) {
    return 1;
}

// The hardware voices' step in Ses_Exit: lets every voice fade out.
void HwVoice_ExitSession(void) {
    u16 i;
    for (i = 0; i < NUM_VOICES; i++) {
        HwVoice_StartOrRelease(i, 0);
    }
}

// Whether a voice can take a new sound: not started, and its hardware voice not lost.
u8 HwVoice_IsFree(u16 nVoice) {
    Voice* pVoice = &gpHwVoices[nVoice];
    return (pVoice->flags.b.nState == HWVOICE_IDLE || pVoice->flags.b.nState == HWVOICE_SET_UP) &&
           !pVoice->flags.b.bLost;
}

// With bOn starts a voice that has been set up; without, lets a started one fade out. One that is
// paused or has not begun to play is reset on the next pass instead. A pause still under way is not
// called off, and can leave the voice paused before it has faded out.
void HwVoice_StartOrRelease(u16 nVoice, u8 bOn) {
    Voice* pVoice = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    if (bOn) {
        if (pVoice->flags.b.nState == HWVOICE_SET_UP) {
            pVoice->flags.b.nState = HWVOICE_STARTING;
            pVoice->flags.b.bStart = 1;
            pVoice->flags.b.bRelease = 0;
            pVoice->flags.b.bResume = 0;
        }
    } else if (pVoice->flags.b.nState >= HWVOICE_STARTING) {
        pVoice->flags.b.nState = HWVOICE_RELEASED;
        pVoice->flags.b.bStart = 0;
        pVoice->flags.b.bRelease = 1;
        pVoice->flags.b.bResume = 0;
    }
    OSRestoreInterrupts(bEnabled);
}

// Pauses or resumes a started voice. One that is fading out is silenced instead of paused.
void HwVoice_Pause(u16 nVoice, u8 bPause) {
    Voice* pVoice = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    if (pVoice->flags.b.nState >= HWVOICE_STARTING) {
        if (bPause) {
            if (pVoice->flags.b.nState == HWVOICE_RELEASED) {
                HwVoice_SetVolume(nVoice, 0, 0, 0);
            } else {
                pVoice->flags.b.nPausePasses = 2;
                pVoice->flags.b.bResume = 0;
            }
        } else {
            pVoice->flags.b.bResume = 1;
        }
    }
    OSRestoreInterrupts(bEnabled);
}

// The ARAM address (in bytes) a voice is playing at, or will start from when it has not started.
u32 HwVoice_GetPlayPos(u16 nVoice) {
    Voice* pVoice = &gpHwVoices[nVoice];
    if (pVoice->flags.b.nState <= HWVOICE_STARTING) {
        return pVoice->uStart >> 1;
    }
    return *(u32*)&pVoice->pVpb->currentAddressHi >> 1;
}

// Sets a voice up to play a sound, for HwVoice_StartOrRelease to start. A sound in the stream or movie
// buffers brings no decoder state: HwVoice_SetStreamDecoder or HwVoice_SetMovieDecoder sets it from the
// data, and the mixer callback resets such a voice if it is started without.
void HwVoice_SetSound(u16 nVoice, SoundHeader* pHdr) {
    Voice* pVoice = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    pVoice->bLoop = pHdr->bLoop;
    pVoice->nFormat = 0;
    pVoice->uLoop = pHdr->uLoop;
    pVoice->uEnd = pHdr->uEnd;
    pVoice->uStart = pHdr->uStart;
    if (pHdr->uStart < ARAM_SAMPLES_START * 2) {
        pVoice->flags.b.bStreamed = 1;
    } else {
        pVoice->aCoefficients[0] = pHdr->aCoefficients[0];
        pVoice->aCoefficients[1] = pHdr->aCoefficients[1];
        pVoice->aCoefficients[2] = pHdr->aCoefficients[2];
        pVoice->aCoefficients[3] = pHdr->aCoefficients[3];
        pVoice->aCoefficients[4] = pHdr->aCoefficients[4];
        pVoice->aCoefficients[5] = pHdr->aCoefficients[5];
        pVoice->aCoefficients[6] = pHdr->aCoefficients[6];
        pVoice->aCoefficients[7] = pHdr->aCoefficients[7];
        pVoice->nPredScale = pHdr->nPredScale;
        pVoice->flags.b.bStreamed = 0;
    }
    pVoice->nLoopPredScale = pHdr->nLoopPredScale;
    pVoice->nLoopYn1 = pHdr->nLoopYn1;
    pVoice->nLoopYn2 = pHdr->nLoopYn2;
    pVoice->flags.b.nState = HWVOICE_SET_UP;
    OSRestoreInterrupts(bEnabled);
}

// A voice's volume as last set (0..VOLUME_MAX). nUnused is not read.
s16 HwVoice_GetVolume(u16 nVoice, int nUnused) {
    return gpHwVoices[nVoice].nVolume;
}

// Sets a voice's volume (0..VOLUME_MAX, clamped). nUnused and bPlaying are not read.
void HwVoice_SetVolume(u16 nVoice, s16 nVolume, int nUnused, int bPlaying) {
    Voice* pVoice = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    if (nVolume < 0) {
        nVolume = 0;
    } else if (nVolume > VOLUME_MAX) {
        nVolume = VOLUME_MAX;
    }
    if (pVoice->nVolume != nVolume) {
        pVoice->nVolume = nVolume;
        pVoice->nVolumeDb = HwVoice_VolumeToDb(nVolume);
        pVoice->flags.b.bSetInput = 1;
    }
    OSRestoreInterrupts(bEnabled);
}

// A volume (0..VOLUME_MAX) in tenths of a dB, for the mixer: 6 dB down for each halving, full volume
// itself at -6 dB. 0 and 1 give VOLUME_MIN.
static s16 HwVoice_VolumeToDb(s16 nVolume) {
    s16 nDb;
    f32 fDb;
    nVolume >>= 1;
    if (nVolume <= 0) return VOLUME_MIN;
    if (nVolume >= VOLUME_MAX) return 0;
    fDb = VOLUME_MAX;
    fDb /= nVolume;
    fDb = logf(fDb);
    fDb *= -86.5617f;
    nDb = fDb;
    if (nDb < VOLUME_MIN) {
        nDb = VOLUME_MIN;
    }
    return nDb;
}

// Sets a voice's pan (0 left, 64 the middle, 127 right) for nMode HWVOICE_PAN; any other mode does nothing.
// bPlaying is not read.
void HwVoice_SetPan(u16 nVoice, u8 nPan, int nMode, int bPlaying) {
    Voice* pVoice = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    if (nMode == HWVOICE_PAN) {
        pVoice->flags.b.bSetPan = 1;
        pVoice->nPan = nPan;
    }
    OSRestoreInterrupts(bEnabled);
}

// Sets a voice's playback rate, 16.16 fixed point, 1.0 being 32000 Hz; 0 is ignored. bPlaying is not read.
void HwVoice_SetRate(u16 nVoice, u32 uRate, int bPlaying) {
    Voice* pVoice = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    if (pVoice->uRate != uRate && uRate != 0) {
        pVoice->uRate = uRate;
        pVoice->flags.b.bSetSrc = 1;
    }
    OSRestoreInterrupts(bEnabled);
}

// Sets a voice's envelope; an attack, decay or release of 0 becomes the fastest there is.
void HwVoice_SetEnvelope(u16 nVoice, VoiceEnvelope* pEnv) {
    Voice* pVoice = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    pVoice->env = *pEnv;
    if (pVoice->env.nAttack * 16 == 0) {
        pVoice->env.nAttack = 0xFFFF;
    }
    if (pVoice->env.nDecay * 0x1000 == 0) {
        pVoice->env.nDecay = 0xFF;
    }
    if (pVoice->env.nRelease * 16 == 0) {
        pVoice->env.nRelease = 0xFFFF;
    }
    OSRestoreInterrupts(bEnabled);
}

// Sends a voice to the reverb (aux A) at -15 dB when either flag is set, else not at all. Every caller
// passes the same value for both.
void HwVoice_SetReverb(u16 nVoice, u8 bReverb1, u8 bReverb2) {
    Voice* pVoice = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    if (bReverb1 || bReverb2) {
        pVoice->nAuxA = -150;
        pVoice->flags.b.bSetAuxA = 1;
        pVoice->flags.b.bUnreadAuxA = 1;
    } else {
        pVoice->nAuxA = VOLUME_MIN;
        pVoice->flags.b.bSetAuxA = 1;
        pVoice->flags.b.bUnreadAuxA = 0;
    }
    OSRestoreInterrupts(bEnabled);
}

// Sets a streamed voice's decoder from a block for the first half of its ARAM buffer (nHalf 0), where the
// voice starts and loops back to; a block for the second half changes nothing. The mixer callback sends
// the coefficients when a sound's first such block comes and again as the voice starts, not for the blocks
// after that. uSize is not read.
void HwVoice_SetStreamDecoder(u16 nVoice, StmBlock* pBlock, u32 uSize, int nHalf) {
    Voice* pVoice = &gpHwVoices[nVoice];
    if (nHalf == 0) {
        u8 nHeader = pBlock->aData[0];
        int bEnabled = OSDisableInterrupts();
        pVoice->aCoefficients[0] = pBlock->aCoefficients[0];
        pVoice->aCoefficients[1] = pBlock->aCoefficients[1];
        pVoice->aCoefficients[2] = pBlock->aCoefficients[2];
        pVoice->aCoefficients[3] = pBlock->aCoefficients[3];
        pVoice->aCoefficients[4] = pBlock->aCoefficients[4];
        pVoice->aCoefficients[5] = pBlock->aCoefficients[5];
        pVoice->aCoefficients[6] = pBlock->aCoefficients[6];
        pVoice->aCoefficients[7] = pBlock->aCoefficients[7];
        pVoice->nPredScale = nHeader;
        pVoice->nLoopPredScale = nHeader;
        if (!pVoice->flags.b.bAdpcmSet) {
            pVoice->flags.b.bSetAdpcm = 1;
        }
        pVoice->flags.b.bSetLoop = 1;
        OSRestoreInterrupts(bEnabled);
    }
}

// Sets a movie voice's decoder from channel nChannel (MOVIE_CHANNEL_*) of a block of the movie's sound:
// its coefficients and the frame header the voice starts with. The ring's first block (nPlace
// MOVIE_PLACE_FIRST) also sets the frame header the voice loops back to.
void HwVoice_SetMovieDecoder(u16 nVoice, MovieSoundBlock* pBlock, int nChannel, int nPlace) {
    Voice* pVoice = &gpHwVoices[nVoice];
    int bEnabled = OSDisableInterrupts();
    u32* pCoefficients;
    u16 nHeader;
    if (nChannel == MOVIE_CHANNEL_LEFT) {
        pCoefficients = (u32*)pBlock->aCoefficientsL;
        nHeader = pBlock->aDataL[0];
    } else {
        pCoefficients = (u32*)pBlock->aCoefficientsR;
        nHeader = pBlock->aDataR[0];
    }
    pVoice->aCoefficients[0] = pCoefficients[0];
    pVoice->aCoefficients[1] = pCoefficients[1];
    pVoice->aCoefficients[2] = pCoefficients[2];
    pVoice->aCoefficients[3] = pCoefficients[3];
    pVoice->aCoefficients[4] = pCoefficients[4];
    pVoice->aCoefficients[5] = pCoefficients[5];
    pVoice->aCoefficients[6] = pCoefficients[6];
    pVoice->aCoefficients[7] = pCoefficients[7];
    if (!pVoice->flags.b.bAdpcmSet) {
        pVoice->flags.b.bSetAdpcm = 1;
    }
    pVoice->nPredScale = nHeader;
    if (nPlace == MOVIE_PLACE_FIRST) {
        pVoice->nLoopPredScale = nHeader;
        pVoice->flags.b.bSetLoop = 1;
    }
    OSRestoreInterrupts(bEnabled);
}

// Voc_Cycle calls this for each voice it frees, with whether its tone looped. Empty.
void HwVoice_OnVoiceFreed_Empty(u16 nVoice, int bLoops) {
}

// Once a frame, after Voc_Cycle. Empty.
void HwVoice_Cycle_Empty(void) {
}
