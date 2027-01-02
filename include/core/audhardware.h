// audhardware.h: the sound's GameCube layer: the audio libraries, the hardware voices (AudHwVoice.c), the
// audio RAM (AudAram.c) and the built-in sounds (AudBootSound.c).

#ifndef CORE_AUDHARDWARE_H
#define CORE_AUDHARDWARE_H

#include "engine.h"

// ---- the GameCube libraries -------------------------------------------------------------------

// A hardware voice (AX): only the fields the game touches.
typedef struct AXVPB {
    u8   unk0[0x1C];
    u32  sync;                  // 0x1C   AX_SYNC_FLAG_*: the parts of the voice to send to the hardware
    u8   unk20[0x146 - 0x20];
    u16  state;                 // 0x146  AX_PB_STATE_*
    u8   unk148[0x1A6 - 0x148];
    u16  loopFlag;              // 0x1A6  Voice.bLoop to nLoopYn1 are copied here when it starts
    u8   unk1A8[0x1AE - 0x1A8];
    u16  endAddressHi;          // 0x1AE  } where the sound ends, in 4-bit units, as two halves
    u16  endAddressLo;          // 0x1B0  }
    u16  currentAddressHi;      // 0x1B2  } where the voice is playing, in 4-bit units, as two
    u16  currentAddressLo;      // 0x1B4  } halves (Voice.uStart is copied here when it starts)
} AXVPB;

// AXVPB.state, AXSetVoiceState
#define AX_PB_STATE_STOP 0
#define AX_PB_STATE_RUN  1

// AXVPB.sync
#define AX_SYNC_FLAG_COPYADDR      (1 << 12)    // the loop flag, format and addresses
#define AX_SYNC_FLAG_COPYADPCM     (1 << 17)    // the decoder's state
#define AX_SYNC_FLAG_COPYSRC       (1 << 18)    // the playback rate, start fraction and last samples
#define AX_SYNC_FLAG_COPYADPCMLOOP (1 << 20)    // the decoder's state to loop back to

#define AX_PRIORITY_LOWEST 1            // AXAcquireVoice: voices of a higher priority may take this one's
#define AX_SRC_TYPE_LINEAR 1            // AXSetVoiceSrcType: resample with linear interpolation
#define AX_MODE_STEREO     0            // AXSetMode

int    OSDisableInterrupts(void);       // returns whether interrupts were on
int    OSRestoreInterrupts(int bEnabled);
void   DCFlushRange(void* p, u32 uLen);         // write the CPU cache back and drop it
void   DCStoreRange(void* p, u32 uLen);         // write the CPU cache back to memory
void   DCInvalidateRange(void* p, u32 uLen);    // drop the CPU cache over a range

// The sound processor (AX) and the audio interface (AI).
AXVPB* AXAcquireVoice(u32 uPriority, void (*pfnDropped)(void* pVpb), u32 uUser);
void   AXSetVoiceSrcType(AXVPB* pVpb, u32 uType);
void   AXSetVoiceState(AXVPB* pVpb, u16 uState);

// MIX: set a new voice's input, aux A and aux B levels (dB x 10), pan, surround pan and fader.
void   MIXInitChannel(AXVPB* pVpb, u32 uMode, int nInput, int nAuxA, int nAuxB, int nPan, int nSPan,
                      int nFader);
void   AISetStreamVolLeft(u8 uVol);
void   AISetStreamVolRight(u8 uVol);
void   AIInit(u8* pStack);
void   AXInit(void);
void   MIXInit(void);
void   AXSetMode(u32 uMode);
u32    OSGetSoundMode(void);
void   MIXSetSoundMode(u32 uMode);      // the output mode (mono, stereo, surround)
void   AXRegisterCallback(void (*pfn)(void));  // the callback run after each audio frame
void   AXSetVoiceSrcRatio(AXVPB* pVpb, f32 fRatio);     // the playback rate
void   AXSetVoiceAdpcm(AXVPB* pVpb, u32* pCoefficients);    // the decoder's state, 0x28 bytes
void   AXSetVoiceAdpcmLoop(AXVPB* pVpb, u16* pLoop);    // the state to loop back to, 6 bytes
void   AXSetVoiceType(AXVPB* pVpb, u32 uType);  // 0 a whole sound, 1 a stream
void   MIXSetInput(AXVPB* pVpb, int nDb);
void   MIXSetAuxA(AXVPB* pVpb, int nDb);
void   MIXSetPan(AXVPB* pVpb, int nPan);
void   MIXSetSPan(AXVPB* pVpb, int nSPan);
void   MIXMute(AXVPB* pVpb);
void   MIXUnMute(AXVPB* pVpb);
void   MIXUpdateSettings(void);         // MIX: pass the settings to the hardware

// ---- the hardware voices (AudHwVoice.c) --------------------------------------------------------

#define NUM_VOICES 50
#define VOLUME_MIN (-904)               // -90.4 dB: silent
#define VOLUME_MAX 0x3FFF               // full volume, on the scale the volumes are set in (from 0)
#define HWVOICE_REACQUIRE_DELAY 0xFF    // mixer passes before a lost voice asks for a new hardware voice
#define HWVOICE_MAX_LEFT 0x40000        // a playing voice with more 4-bit units than this to its end is out
                                        // of bounds; a movie's ring, the longest buffer, is 0x3BB00

// VoiceFlags.nState
enum {
    HWVOICE_IDLE     = 0,
    HWVOICE_SET_UP   = 1,       // has a sound (HwVoice_SetSound)
    HWVOICE_STARTING = 2,       // the mixer callback is to start it
    HWVOICE_PLAYING  = 3,
    HWVOICE_PAUSING  = 4,       // muted, to be stopped on the next pass
    HWVOICE_PAUSED   = 5,
    HWVOICE_RELEASED = 6        // fading out
};

// VoiceFlags.nEnvStage
enum {
    ENVSTAGE_ATTACK  = 0,
    ENVSTAGE_DECAY   = 1,
    ENVSTAGE_SUSTAIN = 2,
    ENVSTAGE_RELEASE = 3
};

// A voice's state flags. The bSet... flags ask the mixer callback (HwVoice_MixerCallback) to hand a
// changed setting to the sound library on its next pass.
typedef struct VoiceFlags {
    u32  nState : 3;            // 0x0  HWVOICE_IDLE and on
    u32  nEnvStage : 2;         //      ENVSTAGE_*
    u32  bSetInput : 1;         //      nVolumeDb changed
    u32  bSetPan : 1;           //      nPan changed
    u32  bSetSPan : 1;          //      nSPan changed; nothing sets it
    u32  bSetSrc : 1;           // 0x1  uRate changed
    u32  bSetAuxA : 1;          //      nAuxA changed
    u32  bSetAdpcm : 1;         //      the decoder's state changed (aCoefficients to nYn2)
    u32  bSetLoop : 1;          //      the loop's state changed (nLoopPredScale to nLoopYn2)
    u32  bStart : 1;            //      start playing
    u32  bRelease : 1;          //      go to the envelope's release
    u32  nPausePasses : 2;      //      passes left in which a pause mutes, then stops, the voice
    u32  bResume : 1;           // 0x2  undo a pause
    u32  bStreamed : 1;         //      plays from a stream or movie buffer, its decoder set from the data
    u32  bUnreadAuxA : 1;       //      aux A (reverb) is on
    u32  bAdpcmSet : 1;         //      the decoder's state has been sent: a streamed voice may start
    u32  bLost : 1;             //      the sound library took the hardware voice back
    u32  nReacquireDelay : 8;   //      passes to wait before asking for another
    u32  unk3 : 3;
} VoiceFlags;
LAYOUT_ASSERT(VoiceFlags, 0x4);

typedef union VoiceFlagWord {
    u32        u;               // all of them
    VoiceFlags b;
} VoiceFlagWord;

// A voice's volume envelope, in steps for each mixer pass. The level (Voice.nEnvLevel, 0..0xFFFF) climbs by
// nAttack * 16 to full, falls by nDecay * 0x1000 to nSustain * 0x1000 + 0xFFF, and after a release falls
// by nRelease * 16 to silence.
typedef struct VoiceEnvelope {
    u32  nAttack  : 12;         // 0x0
    u32  nDecay   : 4;
    u32  nSustain : 4;          // 0x2
    u32  nRelease : 12;
} VoiceEnvelope;
LAYOUT_ASSERT(VoiceEnvelope, 0x4);

// A sound's header: where its data sits in ARAM (in 4-bit units) and its ADPCM decoder state, as
// HwVoice_SetSound copies it into a voice. A sound bank's sample table is made of these; their addresses
// count from the start of the bank's samples until Ses_ProcessSampleData moves them.
typedef struct SoundHeader {
    u32  uStart;                // 0x00  -> Voice.uStart: where it starts playing
    u32  uEnd;                  // 0x04  -> Voice.uEnd: its last 4-bit unit
    u32  uLoop;                 // 0x08  -> Voice.uLoop: where it loops back to
    u32  bLoop;                 // 0x0C  -> Voice.bLoop: it loops
    u32  aCoefficients[8];      // 0x10  -> Voice.aCoefficients
    u16  nPredScale;            // 0x30  -> Voice.nPredScale
    u16  nLoopPredScale;        // 0x32  -> Voice.nLoopPredScale
    u16  nLoopYn1;              // 0x34  -> Voice.nLoopYn1
    u16  nLoopYn2;              // 0x36  -> Voice.nLoopYn2
} SoundHeader;
LAYOUT_ASSERT(SoundHeader, 0x38);

// One of our voices. bLoop to nLoopYn1 is copied word by word into the hardware voice, from AXVPB.loopFlag
// on, when the voice starts.
typedef struct Voice {
    AXVPB*        pVpb;         // 0x00  its hardware voice
    VoiceFlagWord flags;        // 0x04
    u16           bLoop;        // 0x08
    u16           nFormat;      // 0x0A  always 0 (ADPCM)
    u32           uLoop;        // 0x0C  } in 4-bit units
    u32           uEnd;         // 0x10  }
    u32           uStart;       // 0x14  }
    u32           aCoefficients[8]; // 0x18  the ADPCM decoder's 16 coefficients, two to a word
    u16           nGain;        // 0x38  always 0
    u16           nPredScale;   // 0x3A  the frame header (predictor and scale) it starts with: the first
                                //       ADPCM frame's, but in a movie that of the last block sent
    u16           nYn1;         // 0x3C  } the decoder's last two samples, always 0
    u16           nYn2;         // 0x3E  }
    u32           uRate;        // 0x40  the playback rate, 16.16 fixed point, 1.0 being 32000 Hz
    u16           nStartFraction;   // 0x44  the start's fraction of a sample, always 0
    u16           aLastSamples[4];  // 0x46  the resampler's last samples, always 0
    u16           nStartLoopPredScale;  // 0x4E  never set, always 0; the copy at the start puts it where
                                //       the hardware has the loop's frame header
    u16           nLoopPredScale;   // 0x50  the frame header to use when it loops
    u16           nLoopYn1;     // 0x52  } the last two samples to use when it loops
    u16           nLoopYn2;     // 0x54  }
    s16           nVolume;      // 0x56  0..VOLUME_MAX
    s16           nVolumeDb;    // 0x58  nVolume in dB x 10
    s16           nAuxA;        // 0x5A  aux A (reverb) level, dB x 10
    u8            nPan;         // 0x5C  0 left .. 127 right
    u8            nSPan;        // 0x5D  surround pan, always 127 (the front)
    u8            unk5E[0x60 - 0x5E];
    VoiceEnvelope env;          // 0x60
    u16           nEnvLevel;    // 0x64  the envelope's level, 0..0xFFFF
    u16           nEnvTarget;   // 0x66  the level its current stage ends at
} Voice;
LAYOUT_ASSERT(Voice, 0x68);

#define STMBLOCK_DATA_SIZE 0x7F00       // one channel's ADPCM data in a block

// One block of a streamed sound (Stm_SendBlockToVoices): the decoder's coefficients, then the ADPCM data
// for one half of the voice's ARAM buffer. The data's first byte is its first frame's header (predictor
// and scale).
typedef struct StmBlock {
    u32  aCoefficients[8];      // 0x000  -> Voice.aCoefficients
    u8   unk20[0x100 - 0x20];
    u8   aData[STMBLOCK_DATA_SIZE]; // 0x100
} StmBlock;
LAYOUT_ASSERT(StmBlock, 0x8000);

// A movie's sound channels.
enum {
    MOVIE_CHANNEL_LEFT  = 0,
    MOVIE_CHANNEL_RIGHT = 1
};

// Where a block goes in its channel's ring (HwVoice_SetMovieDecoder's nPlace).
enum {
    MOVIE_PLACE_FIRST  = 0,
    MOVIE_PLACE_LAST   = 1,
    MOVIE_PLACE_MIDDLE = 2
};

#define MOVIE_BLOCK_SIZE 0x2FC0         // one channel's ADPCM data in a block

// One block of a movie's stereo sound (Mov_SendSoundBlock): each channel's coefficients, then each
// channel's ADPCM data.
typedef struct MovieSoundBlock {
    u8   unk0[0x1A];
    u16  aCoefficientsL[16];    // 0x1A  the left channel's coefficients -> Voice.aCoefficients
    u8   unk3A[0x3C - 0x3A];
    u16  aCoefficientsR[16];    // 0x3C  the right channel's
    u8   unk5C[0x60 - 0x5C];
    u8   aDataL[MOVIE_BLOCK_SIZE];  // 0x60
    u8   aDataR[MOVIE_BLOCK_SIZE];  // 0x3020
} MovieSoundBlock;
LAYOUT_ASSERT(MovieSoundBlock, 0x5FE0);

// HwVoice_SetPan's nMode: which pan to set.
#define HWVOICE_PAN     2               // left to right
#define HWVOICE_SPAN    3               // front to back: does nothing

// The sound engine's steps: start-up, a session's start and end, each frame.
u8   HwVoice_InitModule(void);
u8   HwVoice_InitSession(void);
void HwVoice_ExitSession(void);
void HwVoice_Cycle_Empty(void);

// The voices, as hlaudvoice.c uses them.
u8   HwVoice_IsFree(u16 nVoice);
void HwVoice_StartOrRelease(u16 nVoice, u8 bOn);
void HwVoice_Pause(u16 nVoice, u8 bPause);
u32  HwVoice_GetPlayPos(u16 nVoice);                    // the ARAM address it is playing at
void HwVoice_SetSound(u16 nVoice, SoundHeader* pHdr);
s16  HwVoice_GetVolume(u16 nVoice, int nUnused);
void HwVoice_SetVolume(u16 nVoice, s16 nVolume, int nUnused, int bPlaying);
void HwVoice_SetPan(u16 nVoice, u8 nPan, int nMode, int bPlaying);
void HwVoice_SetRate(u16 nVoice, u32 uRate, int bPlaying);
void HwVoice_SetEnvelope(u16 nVoice, VoiceEnvelope* pEnv);
void HwVoice_SetReverb(u16 nVoice, u8 bReverb1, u8 bReverb2);
void HwVoice_OnVoiceFreed_Empty(u16 nVoice, int bLoops);

// The decoder of a voice whose sound arrives in blocks.
void HwVoice_SetStreamDecoder(u16 nVoice, StmBlock* pBlock, u32 uSize, int nHalf);
void HwVoice_SetMovieDecoder(u16 nVoice, MovieSoundBlock* pBlock, int nChannel, int nPlace);

// ---- the audio RAM (AudAram.c) -----------------------------------------------------------------

#define ARAM_HEAP_SIZE 0x3FC000
#define ARAM_HEAP_NUM_BLOCKS 32         // block records in the heap
#define ARAM_SILENCE_SIZE 0x400         // the silent block at the start of the heap
#define ARAM_NUM_STREAM_BUFFERS 8
#define ARAM_STREAM_BUFFER_SIZE (2 * STMBLOCK_DATA_SIZE)        // a streamed voice's buffer: two blocks
#define ARAM_STREAM_BUFFERS_SIZE (ARAM_NUM_STREAM_BUFFERS * ARAM_STREAM_BUFFER_SIZE) // one heap block

// Where the heap's first blocks sit in ARAM, in bytes. The heap is the first ARAM the game takes, so it
// starts right after what the ARAM library keeps.
#define ARAM_HEAP_START    0x4000                                           // the silent block
#define ARAM_STREAM_START  (ARAM_HEAP_START + ARAM_SILENCE_SIZE)            // the stream buffers
#define ARAM_SAMPLES_START (ARAM_STREAM_START + ARAM_STREAM_BUFFERS_SIZE)   // the sounds' samples

// SoundHeader.uLoop of a sound that does not loop: in the silent block, past its first frame's header.
#define ARAM_SILENCE_LOOP (ARAM_HEAP_START * 2 + 2)

// DMA between main memory and ARAM. nType is an ARQ_TYPE_* (core/goaram.h); GoARAM.c uses the cache
// functions too.
u8   AudDma_InitModule(void);
u8   AudDma_InitSession(void);
void AudDma_ExitSession_Empty(void);
int  AudDma_ToAram(u32 uAram, void* pSrc, int nLen, void (*pfnDone)(u32 uOwner), int nOwner);
void AudDma_CancelOwner(void* pOwner);
void AudDma_CacheAfterTransfer(void* pData, u32 uLen, int nType);
void AudDma_CacheBeforeTransfer(void* pData, u32 uLen, int nType);

// The sound engine's ARAM heap.
u8   AudAram_InitModule(void);
u8   AudAram_InitSession(void);
void AudAram_ExitSession(void);
u32  AudAram_Alloc(u32 uSize);
void AudAram_Free(u32 uAddr);
u32  AudAram_AllocStreamBuffer(void);
void AudAram_FreeStreamBuffer(u32 uAddr);
int  AudAram_GetMovieBuffer(void);

// ---- the built-in sounds (AudBootSound.c) ------------------------------------------------------

#define BOOTSOUND_NUM_SOUNDS 2

// A built-in sound.
typedef struct BootSound {
    void*       pData;          // 0x00  in main memory
    u32         uSize;          // 0x04  in bytes, a multiple of 32 for the DMA
    u32         uAram;          // 0x08  where BootSound_CopyToAram put it
    u32         uRate;          // 0x0C  -> Voice.uRate
    SoundHeader hdr;            // 0x10  its addresses count from uAram until BootSound_CopyToAram
                                //       moves them
} BootSound;
LAYOUT_ASSERT(BootSound, 0x48);

u8   BootSound_InitModule(void);
void BootSound_CopyToAram(void);
void BootSound_Play(u8 nSound);

#endif
