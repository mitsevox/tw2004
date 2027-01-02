// startup.h: the types and data of startUp.c, the boot-time systems: the sound voices (gpHwVoices,
// 50 of them, each wrapping one hardware voice) and the audio-RAM (ARAM) heap.

#ifndef CORE_STARTUP_H
#define CORE_STARTUP_H

#include "engine.h"

// ---- the GameCube libraries ---------------------------------------------

// A hardware voice (AX): only the fields this code touches.
typedef struct AXVPB {
    u8   unk0[0x1C];
    u32  sync;                  // 0x1C   which parts of the voice to send to the hardware
    u8   unk20[0x146 - 0x20];
    u16  state;                 // 0x146  nonzero while the voice plays
    u8   unk148[0x1A6 - 0x148];
    u16  loopFlag;              // 0x1A6  Voice 0x08..0x53 is copied here when it starts
    u8   unk1A8[0x1AE - 0x1A8];
    u16  endAddressHi;          // 0x1AE  } where the sound ends, in 4-bit units, as two halves
    u16  endAddressLo;          // 0x1B0  }
    u16  currentAddressHi;      // 0x1B2  } where the voice is playing, in 4-bit units, as two
    u16  currentAddressLo;      // 0x1B4  } halves (Voice.uStart is copied here when it starts)
} AXVPB;

int    OSDisableInterrupts(void);       // returns whether interrupts were on
int    OSRestoreInterrupts(int bEnabled);
void   DCFlushRange(void* p, u32 uLen);         // write the CPU cache back and drop it
void   DCStoreRange(void* p, u32 uLen);         // write the CPU cache back to memory
void   DCInvalidateRange(void* p, u32 uLen);    // drop the CPU cache over a range

// The sound processor (AX) and the audio interface (AI).
AXVPB* AXAcquireVoice(u32 uPriority, void (*pfnDropped)(void* pVpb), u32 uUser);
void   AXSetVoiceSrcType(AXVPB* pVpb, u32 uType);
void   AXSetVoiceState(AXVPB* pVpb, u16 uState);   // 0 stopped, 1 running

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
void   AXSetVoiceAdpcm(AXVPB* pVpb, u32* pCoefs);
void   AXSetVoiceAdpcmLoop(AXVPB* pVpb, u16* pLoop);
void   AXSetVoiceType(AXVPB* pVpb, u32 uType);
void   MIXSetInput(AXVPB* pVpb, int nDb);
void   MIXSetAuxA(AXVPB* pVpb, int nDb);
void   MIXSetPan(AXVPB* pVpb, int nPan);
void   MIXSetSPan(AXVPB* pVpb, int nSPan);
void   MIXMute(AXVPB* pVpb);
void   MIXUnMute(AXVPB* pVpb);
void   MIXUpdateSettings(void);         // MIX: pass the settings to the hardware

// Keeps a global the code never uses in the program (startUp.c's data has three).
#ifdef __MWERKS__
#define KEEP_UNUSED __declspec(export)
#else
#define KEEP_UNUSED
#endif

// ---- the voice table --------------------------------------------------------------------------

#define NUM_VOICES 50
#define VOLUME_MIN (-904)               // -90.4 dB: silent

// A voice's state flags (the word at 0x4). The bSet... flags ask the mixer callback (HwVoice_MixerCallback)
// to pass a changed setting on to the hardware on its next pass.
typedef struct VoiceFlags {
    u32  nState     : 3;        // 0x4  0, 1 set up (HwVoice_SetSound), 2 start asked for
                                //      (HwVoice_StartOrRelease), 3 playing, 6 released
                                //      (HwVoice_StartOrRelease)
    u32  nEnvStage  : 2;        //      the envelope's stage: 0 attack, 1 decay, 2 sustain, 3 release
    u32  bSetInput  : 1;        //      nVolumeDb changed
    u32  bSetPan    : 1;        //      nPan changed
    u32  bSetSPan   : 1;        //      nSPan changed
    u32  bSetSrc    : 1;        // 0x5  uRate changed
    u32  bSetAuxA   : 1;        //      nAuxA changed
    u32  bSetAdpcm  : 1;        //      aCoefficients..nYn2 changed
    u32  bSetLoop   : 1;        //      nLoopPredScale..nLoopYn2 changed
    u32  bStart     : 1;        //      start playing (HwVoice_StartOrRelease)
    u32  bRelease   : 1;        //      go to the envelope's release (HwVoice_StartOrRelease)
    u32  nPausePasses      : 2; //   passes left before a pause mutes, then stops, the voice
    u32  bResume    : 1;        // 0x6  undo a pause (HwVoice_Pause)
    u32  bStreamed      : 1;    //      plays from a stream or movie buffer; waits for its decoder state
    u32  bAuxA      : 1;        //      aux A (reverb) on
    u32  bAdpcmSet      : 1;    //      AXSetVoiceAdpcm was called: a streamed voice may start
    u32  bLost      : 1;        //      the hardware took the voice away (HwVoice_DroppedCallback)
    u32  nReacquireDelay     : 8; // passes to wait before asking for it back
    u32  unk7       : 3;
} VoiceFlags;

typedef union VoiceFlagWord {
    u32        u;
    VoiceFlags b;
} VoiceFlagWord;

// A voice's volume envelope (the word at 0x60). The level (nEnvLevel, 0..0xFFFF) climbs by
// nAttack * 16 each pass to full, falls by nDecay * 0x1000 to nSustain * 0x1000 + 0xFFF, and after
// a release falls by nRelease * 16 to silence (HwVoice_MixerCallback).
typedef struct VoiceEnvelope {
    u32  nAttack    : 12;       // 0x60
    u32  nDecay     : 4;        // 0x61
    u32  nSustain   : 4;        // 0x62
    u32  nRelease   : 12;
} VoiceEnvelope;

// A sound's header (0x38 bytes): where its data sits in ARAM (in 4-bit units) and its ADPCM
// decoder state, as HwVoice_SetSound copies it into a voice.
// A sound bank's sample table is made of these; their addresses count from
// the start of the bank's samples until Ses_ProcessSampleData moves them.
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

// 0x08..0x53 is copied word by word into the hardware voice at 0x1A6 when the voice starts
// (HwVoice_MixerCallback).
typedef struct Voice {
    AXVPB*        pVpb;         // 0x00
    VoiceFlagWord flags;        // 0x04
    u16           bLoop;        // 0x08
    u16           nFormat;      // 0x0A  always 0 (ADPCM)
    u32           uLoop;        // 0x0C
    u32           uEnd;         // 0x10
    u32           uStart;       // 0x14  the start, in 4-bit units (HwVoice_GetPlayPos halves it)
    u32           aCoefficients[8]; // 0x18  the ADPCM decoder's coefficients (copied word by word)
    u16           nGain;        // 0x38
    u16           nPredScale;   // 0x3A  the first ADPCM frame's header (predictor and scale)
    u16           nYn1;         // 0x3C  } the decoder's last two samples
    u16           nYn2;         // 0x3E  }
    u32           uRate;        // 0x40  the playback rate, 16.16 fixed point
    u8            unk44[0x50 - 0x44];
    u16           nLoopPredScale; // 0x50  the frame header to use when it loops
    u16           nLoopYn1;     // 0x52  } the last two samples to use when it loops
    u16           nLoopYn2;     // 0x54  }
    s16           nVolume;      // 0x56  0..0x3FFF
    s16           nVolumeDb;    // 0x58  nVolume in dB x 10 (HwVoice_VolumeToDb)
    s16           nAuxA;        // 0x5A  aux A level, dB x 10
    u8            nPan;         // 0x5C  0 left .. 127 right
    u8            nSPan;        // 0x5D  surround pan
    u8            unk5E[0x60 - 0x5E];
    VoiceEnvelope env;          // 0x60
    u16           nEnvLevel;    // 0x64  the envelope's level, 0..0xFFFF
    u16           nEnvTarget;   // 0x66  the level its current stage ends at
} Voice;
LAYOUT_ASSERT(Voice, 0x68);

#define STMBLOCK_DATA_SIZE 0x7F00       // one channel's ADPCM data in a block

// One 0x8000-byte chunk of a streamed sound (Stm_SendBlockToVoices): the decoder's coefficients, then the
// ADPCM data it DMAs into one half of the voice's ARAM buffer. The data's first byte is its first
// frame's header (predictor and scale).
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

// ---- the ARAM heap ----------------------------------------------------------------------------

#define ARAM_HEAP_SIZE 0x3FC000
#define ARAM_ZERO_SIZE 0x400            // the silent block at the start of the heap (AudAram_InitModule)
#define ARAM_SILENCE_LOOP 0x8002        // SoundHeader.uLoop of a sound that does not loop: in the silent
                                        // block (ARAM byte 0x4000 on), past its first frame's header
#define ARAM_HEAP_NUM_BLOCKS 32         // block records in the heap
#define ARAM_STREAM_BUFFER_SIZE (2 * STMBLOCK_DATA_SIZE)        // a streamed voice's buffer: two blocks
#define ARAM_STREAM_BUFFERS_SIZE (8 * ARAM_STREAM_BUFFER_SIZE)  // the eight of them, one block of the heap

// DMA nLen bytes from main memory to ARAM; pfnDone(n) is called when it is done. Returns 1.
int AudDma_ToAram(u32 uAram, void* pSrc, int nLen, void (*pfnDone)(u32 n), int n);
// Hand a streamed block's ADPCM header to voice nVoice (only for the buffer's first half).
void HwVoice_SetStreamDecoder(u16 nVoice, StmBlock* pChunk, u32 uSize, int nBuffer);
// Cancel the ARAM transfers queued for pOwner.
void AudDma_CancelOwner(void* pOwner);
// The CPU cache work around a DMA of uLen bytes at p (nDir an ARQ_TYPE_*); GoARAM.c uses them too.
void AudDma_CacheAfterTransfer(void* p, u32 uLen, int nDir);
void AudDma_CacheBeforeTransfer(void* p, u32 uLen, int nDir);

// startUp.c, called by the sound engine (hlaudsession.c, hlaudmovie.c).
u8   HwVoice_InitSession(void);
void HwVoice_ExitSession(void);
u32  HwVoice_GetPlayPos(u16 nVoice);                   // where the voice is playing in ARAM
void HwVoice_SetMovieDecoder(u16 nVoice, MovieSoundBlock* pBlock, int nChannel, int nPlace);
u8   AudDma_InitSession(void);
void AudDma_ExitSession(void);
u8   AudAram_InitSession(void);
void AudAram_ExitSession(void);
u32  AudAram_Alloc(u32 uSize);                    // take an ARAM block
void AudAram_Free(u32 uAddr);                    // give it back
int  AudAram_GetMovieBuffer(void);

// ---- the built-in sounds ----------------------------------------------------------------------

// One of the two sounds in startUp.c's own data, copied to ARAM at boot (BootSound_CopyToAram).
typedef struct BootSound {
    void*       pData;          // 0x00  in main memory
    u32         uSize;          // 0x04
    u32         uAram;          // 0x08  where BootSound_CopyToAram put it
    u32         uRate;          // 0x0C  -> Voice.uRate
    SoundHeader hdr;            // 0x10  uStart and uEnd count from uAram until BootSound_CopyToAram
                                //       rebases them
} BootSound;
LAYOUT_ASSERT(BootSound, 0x48);

extern u8    gBootSoundData0[0x600]; // } the two sounds' ADPCM data
extern u8    gBootSoundData1[0x858]; // }

// ---- the memory-card status table -------------------------------------------------------------

// A card port and slot (core/memcard.h), as the save-kind functions (MC_CallActionFnMemoryRequired)
// take them (12 bytes).
typedef struct CardPos {
    s32  nPort;                 // 0x0
    s32  nSlot;                 // 0x4
    u8   unk8[4];
} CardPos;
LAYOUT_ASSERT(CardPos, 0xC);

// The card checks, run by the start-up screens' messages (StartupMessages.c).
void Startup_SkipCardLoad(void);
void Startup_LoadFromCard(void);
void Startup_CheckCards(void);
s32  Startup_GetCurrentCardStatus(s32* pnPort, s32* pnSlot);
s32  Startup_GetNextCardStatus(s32* pnPort, s32* pnSlot);
int  Startup_FindNextCardWithStatus(s32* pnPort, s32* pnSlot);
int  Startup_FindFirstCardWithStatus(s32* pnPort, s32* pnSlot);
void Startup_FormatCard(s32 nPort, s32 nSlot);
void Startup_DeleteSaveGame(s32 nPort, s32 nSlot);
void Startup_LoadOptionsFromCard(void);

// ---- the 'LEGL' pictures Startup_LoadLegalPicture keeps -----------------------------------------

extern void* gpLegalPicture;              // the first one's copy (uiProcessPolygon.c
                                        // UI_PlayStartUpMovies shows and frees it)
extern u32   gLegalPictureSize;              // its size

// ---- the hardware voices, as the sound engine (hlaudvoice.c) uses them -----------------------------

void HwVoice_Pause(u16 nVoice, u8 bPause);
void HwVoice_StartOrRelease(u16 nVoice, u8 bOn);
void HwVoice_SetSound(u16 nVoice, SoundHeader* pHdr);
void HwVoice_SetEnvelope(u16 nVoice, VoiceEnvelope* pEnv);
void HwVoice_SetVolume(u16 nVoice, s16 nVolume, int a, int b);
// HwVoice_SetPan's nMode: which pan to set.
#define HWVOICE_PAN     2               // left to right
#define HWVOICE_SPAN    3               // front to back: does nothing
void HwVoice_SetPan(u16 nVoice, u8 nPan, int nMode, int bPlaying);
void HwVoice_SetRate(u16 nVoice, u32 u, int a);
void HwVoice_SetReverb(u16 nVoice, u8 bA, u8 bB);
u8   HwVoice_IsFree(u16 nVoice);
void HwVoice_OnVoiceFreed(u16 nVoice, int bLoops);
s16  HwVoice_GetVolume(u16 nVoice, int nUnused);
u32  AudAram_AllocStreamBuffer(void);                // an ARAM stream buffer
void AudAram_FreeStreamBuffer(u32 uAddr);            // give an ARAM buffer back
void startup_RegisterStreamClients(void);
void startup_UnregisterStreamClients(void);
u8   HwVoice_InitModule(void);
void HwVoice_Cycle(void);
u8   AudDma_InitModule(void);
u8   AudAram_InitModule(void);
u8   BootSound_InitModule(void);
void BootSound_CopyToAram(void);
void BootSound_Play(u8 nSound);
void Startup_Update(void);

#endif
