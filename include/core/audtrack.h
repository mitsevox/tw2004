// audtrack.h: the sound engine's playing tracks ("perfs": Trk_AllocPerf, ResetStreamPerf), the
// voices they play on, and the streamed tracks' disc reads (hlaudtrackstm.c).

#ifndef CORE_AUDTRACK_H
#define CORE_AUDTRACK_H

#include "core/audcontainers.h"

// A voice of the sound engine (hlaudvoice.c's), wrapping one of startUp.c's hardware voices.
typedef struct AudVoice {
    TListDblLink link;          // 0x0    in one of its pool's lists (AudVoicePool.aLists)
    u16  nHwVoice;              // 0x8    the startUp.c voice it plays on
    union {
        struct {
            u8 bHalf : 1;       // 0xA    which half of its ARAM buffer the next stream block fills
            u8 bNoReverb : 1;   //        Voc_Render starts it with aux A (reverb) off
            u8 bSkipRender : 1; //        stolen: Voc_Render skips its next settings (and clears it)
            u8 bStream : 1;     //        it owns uAram, given back when it stops (Voc_Delete)
            u8 unkA_3 : 2;      //        the request's bUnreadListBit2 and bUnreadMovie
            u8 bLoops : 1;      //        its tone loops: VoiceEndCB keeps the channel's note to play
                                //        again when the voice is stolen
            u8 bStart : 1;      //        set up (Voc_Start, Voc_StartStream), started by Voc_Render
            u8 bStopped : 1;    // 0xB    Voc_Stop has stopped it and taken it off its list
            u8 bHeld : 1;       //        a stream voice Voc_PauseAll left paused; Stm_Tick resumes
                                //        it once the drive is fine
            u8 unkB : 6;
        } b;
        u16 n;                  //        the request's flags (Voc_Alloc); cleared as a whole when
                                //        the voice is freed (Voc_Cycle)
    } flags;                    // 0xA
    u32  uRate;                 // 0xC    its playback rate (Voc_Start, Voc_StartStream); Voc_Render
                                //        sends it times the track's pitch
    s32  nStealLevel;           // 0x10   the request's, and the pool list it is on (0 once it is
                                //        ending): a request with a higher one can steal it
    u8   nVolume;               // 0x14   its own volume (0-127; TrkRender3D scales it by 128)
    s8   nEndDelay;             // 0x15   frames left before Voc_Cycle checks whether it has ended
    u8   unk16[0x18 - 0x16];
    struct AudSeqTone* pTone;   // 0x18   the tone a sequenced track plays on it
    void (*pfnCallback)(struct AudVoice* pVoice, int nReason);  // 0x1C   the request's
    void* pUser;                // 0x20   the request's (the track)
    s32  nIndex;                // 0x24   the request's (the track's channel)
    u32  uAram;                 // 0x28   its ARAM buffer (two halves of 0x7F00 bytes)
    u32  uPlayPos;              // 0x2C   where it is playing in that buffer, in bytes
    u8   unk30[0x3E - 0x30];
    u8   nUnread;               // 0x3E   cleared when the voice is taken (Voc_Alloc)
    u8   unk3F;
} AudVoice;
LAYOUT_ASSERT(AudVoice, 0x40);

#define AUD_NUM_VOICES 50

// The sound engine's voices (gVocCores, a single pool).
typedef struct AudVoicePool {
    AudVoice aVoices[AUD_NUM_VOICES];   // 0x000
    TListDbl aLists[3];                 // 0xC80  the voices in use, by their nStealLevel
    TPool    free;                      // 0xCA4  the free voices
} AudVoicePool;
LAYOUT_ASSERT(AudVoicePool, 0xCAC);

extern AudVoicePool gVocCores[1];
extern u8  gVocInUse;       // the voices in use, counted by Voc_Cycle
extern s32 gVocPauseOrder;  // flipped by each pause: the order Voc_PauseAll goes through

// Settings for a voice; the flags say which fields are set. Voc_Render sets them on a voice;
// a sequenced track's events change its own copy (AudTrack 0x30), handed to Voc_Start with each
// note and cleared once it is played.
typedef struct AudVoiceParams {
    f32  fPitch;                // 0x0    an event sets it from its nValue / 65536
    s16  nVolume;               // 0x4
    u8   nPan;                  // 0x6    0 left, 0x40 centre, 0x7F right
    u8   nSPan;                 // 0x7    the surround pan: 64 + 64 times the source's fPanDepth for a placed
                                //        track, 0x7F for any other and for a movie
    u8   anAdsr[2];             // 0x8    envelope values for the tone: [0] attack, [1] decay
                                //        (event 10, OnModADSRVol)
    u8   unkA[0xC - 0xA];
    u16  nStartOffset;          // 0xC    where the note starts (event 11, OnModStartOffset); not
                                //        read
    union {
        struct {
            u8 bVolume : 1;     //        nVolume, nPan and nSPan are set
            u8 bPitch : 1;      //        fPitch is set
            u8 bAttack : 1;     //        anAdsr[0] is set (the last one set)
            u8 bDecay : 1;      //        anAdsr[1] is set (the last one set)
            u8 bStartOffset : 1; //       nStartOffset is set
            u8 unk0 : 3;
        } b;
        u8 n;                   //        cleared as a whole first
    } flags;                    // 0xE
    u8   unkF;
} AudVoiceParams;
LAYOUT_ASSERT(AudVoiceParams, 0x10);

// What Voc_Alloc is asked for when a track takes a voice.
typedef struct AudVoiceRequest {
    s16  nPriority;             // 0x0    a sequenced note asks with its volume
    u8   nUnreadPan;            // 0x2    set to 0x40, the center
    u8   nUnreadSPan;           // 0x3    set to 0x7F
    s32  nStealLevel;           // 0x4    how hard the voice is to steal (0-2; becomes
                                //        AudVoice.nStealLevel)
    union {
        struct {
            u16 unk15 : 1;
            u16 bNoReverb : 1;  //        aux A (reverb) off: streams, movies, and notes of sounds
                                //        with EMITTER_NO_REVERB or templates with
                                //        AUDTRACKTMPL_NO_REVERB
            u16 unk13 : 1;
            u16 bStream : 1;    //        Voc_Alloc gives the voice an ARAM stream buffer
            u16 bUnreadListBit2 : 1; //   bit 2 of the play list's number
            u16 bUnreadMovie : 1; //      set for a movie's voices (Mov_Init)
            u16 bLoops : 1;     //        the tone loops (set for a movie's voices too)
            u16 unk0 : 9;
        } b;
        u16 n;                  //        cleared as a whole first; copied into AudVoice.flags
    } flags;                    // 0x8
    void (*pfnCallback)(struct AudVoice* pVoice, int nReason);  // 0xC   called when the voice ends
    void* pUser;                // 0x10   the track
    s32  nIndex;                // 0x14   the track's channel
} AudVoiceRequest;

// One stream of a play list: where it starts in the stream file and where it loops back to.
typedef struct AudStream {
    u32  uOffset;               // 0x0
    u32  uLoop;                 // 0x4    0xFFFFFFFF: it does not loop
} AudStream;

// A play list of streams (Ses_GetStreamPlayList finds one by its number).
typedef struct AudPlayList {
    u16  nStreams;              // 0x0
    u8   nId;                   // 0x2    the play list's number (bit 2 goes into the voice request)
    u8   nSubmix;               // 0x3    picks its volume curve (Mas_GetSubmix)
    u16  nSampleRate;           // 0x4
    u8   nChannels;             // 0x6    one voice each
    u8   nIndex;                // 0x7    its place in the stream file's list
    AudStream aStreams[1];      // 0x8    nStreams of them
} AudPlayList;

// The stream file's header (/AudioStm_GC.sab, read by Ses_AllocStreamFileHdr): its play lists. On disc each
// entry of apLists is an offset from the end of the array; Ses_ProcessStreamFileHdr turns them into pointers.
typedef struct AudStreamFile {
    u8   unk0[0x4];
    u32  nPlayLists;            // 0x4
    AudPlayList* apLists[1];    // 0x8    nPlayLists of them
} AudStreamFile;

// A streamed track's flags (AudTrack 0x89), cleared as a byte.
typedef union AudTrackStmFlags {
    struct {
        u8 bStarved : 1;        // its voices are paused because the reads fell behind
        u8 bHold : 1;           // when the buffer is full: hold (state 5) instead of playing; never
                                // set
        u8 unk5 : 1;
        u8 bEnded : 1;          // the stream ended and does not loop
        u8 bSilenceQueued : 1;  // the silence after the end is queued (Stm_QueueSilence); the
                                // next refill stops the voices
        u8 unk0 : 3;
    } b;
    u8 n;
} AudTrackStmFlags;

// A tone of a sequencer bank (0x14 bytes).
typedef struct AudSeqTone {
    struct SoundHeader* pHeader;    // 0x0    the sound it plays (startup.h)
    u32  uMinRate;              // 0x4    } Voc_Start picks the voice's rate at random between the two
    u32  uMaxRate;              // 0x8    }
    struct VoiceEnvelope* pEnv; // 0xC    its volume envelope (startup.h)
    s32  uFlags;                // 0x10   bit 0: it loops
} AudSeqTone;
LAYOUT_ASSERT(AudSeqTone, 0x14);

// The tones a sequenced track plays (Ses_GetInstrumentTone picks one).
typedef struct AudSeqBank {
    u8   unk0[0x3];
    u8   nSubmix;               // 0x3    picks its volume curve, as in AudPlayList
    AudSeqTone aTones[1];       // 0x4
} AudSeqBank;

// A sequencer event (8 bytes). Its handler is gSeqCmdHandlers[nType].
typedef struct AudSeqEvent {
    u16  nDelay;                // 0x0    ticks to wait before it runs (scaled by Seq_Check)
    u8   nType;                 // 0x2
    u8   nIndex;                // 0x3    which tone, track, event or envelope value the command acts on
    s32  nValue;                // 0x4    what the command sets it to, or its argument
} AudSeqEvent;
LAYOUT_ASSERT(AudSeqEvent, 0x8);

// The template a track plays: one of a bank sound's tracks (TEmitter.aTracks, 0x1C bytes).
typedef struct AudTrackTmpl {
    u8   uFlags;                // 0x0    AUDTRACKTMPL_ bits
    u8   nVariationMode;        // 0x1    how the next variation is picked (AutoSelectVariation); 0: never
    u8   nChannels;             // 0x2    its channel count (one voice each; for a streamed track,
                                //        its play list's)
    u8   nEvents;               // 0x3    events per variation
    u16  nVariations;           // 0x4    0 or 1: a single variation
    u8   nTrack;                // 0x6    its number, passed to Emi_TrackCallback
    u8   nVariationsPerSet;     // 0x7
    u8   nVarSets;              // 0x8    the track's nVarSet picks one
    u8   nLastVariation;        // 0x9    the one AutoSelectVariation picked last; a random pick avoids it
    u8   nVarSet;               // 0xA    0xFF, or a set of variations forced on all its tracks:
                                //        AutoSelectVariation switches a track to it (set by
                                //        Emi_SetTrackVarRangeTmpl)
    u8   unkB;
    f32  fUnread;               // 0xC    copied to the track's fUnread
    f32  fDistScale;            // 0x10   a placed sound's distance is scaled by it before
                                //        Attenuation3D turns it into the track's volume
    union {
        AudPlayList* pPlayList; // 0x14   streamed tracks; its nSubmix picks the track's volume curve
        AudSeqBank* pBank;      //        sequenced tracks; the same nSubmix
    } data;                     //        on disc an offset into the bank's data, made a pointer
                                //        by Ses_ProcessArticulationData
    AudSeqEvent* pEvents;       // 0x18   [nVarSets][nVariationsPerSet][nEvents]; on disc an offset too
} AudTrackTmpl;
LAYOUT_ASSERT(AudTrackTmpl, 0x1C);

// AudTrackTmpl.uFlags
#define AUDTRACKTMPL_STEPPED      0x01  // runs only the event Seq_Step asks for (nStepEvent)
#define AUDTRACKTMPL_LOOPS        0x02  // at a variation's end event the track goes on from the event
                                        // it names (in a new variation when nVariationMode picks them)
                                        // instead of stopping
#define AUDTRACKTMPL_MANUAL       0x04  // switched on and off by hand (Trk_UpdatePerf's bOn / bOff;
                                        // not with AUDTRACKTMPL_STEPPED)
#define AUDTRACKTMPL_STREAMED     0x08  // plays a stream (Stm_), not a sequence (Seq_)
#define AUDTRACKTMPL_NO_RETRIGGER 0x10  // a switch on does not restart it while it plays
#define AUDTRACKTMPL_NO_REVERB    0x20  // its voices play without reverb (Ses_TmplOvrTrackRvbMode)
#define AUDTRACKTMPL_CB_ON_FREE   0x40  // reports to its emitter instance when the track is freed
                                        // (AUD_TRKCB_FREED)
#define AUDTRACKTMPL_CB_ON_LOOP   0x80  // reports each time the track goes on past a variation's end
                                        // (AUD_TRKCB_LOOPED)

// Why a track reports to its source's emitter instance (Emi_TrackCallback, Aud_EmiTrkCB).
enum EAudTrkCBReason {
    AUD_TRKCB_FREED = 0,        // the track was freed
    AUD_TRKCB_LOOPED = 1        // it went on past the end of a variation
};

// A sound of a bank: tracks played together, one per channel.
typedef struct TEmitter {
    u8   nTracks;               // 0x0
    u8   unk1[0x3 - 0x1];
    u8   uFlags;                // 0x3    EMITTER_ bits
    f32  fMaxDist;              // 0x4    placed sounds: the distance it is heard up to
    AudTrackTmpl aTracks[1];    // 0x8    nTracks of them
} TEmitter;

// TEmitter.uFlags
#define EMITTER_3D          0x1     // placed in the world: distance, pan and doppler; its tracks
                                    // go in the sorted list
#define EMITTER_NO_DOPPLER  0x2     // placed, but its pitch does not change with its speed
#define EMITTER_NO_REVERB   0x4     // its notes play without reverb (OnKeyOn)

// One entry of a bank's sample table (0x38 bytes). Its addresses are relative to the bank's ARAM
// block, in 4-bit units; Ses_ProcessSampleData adds the block's address.
typedef struct AudSample {
    u32  uStart;                // 0x0    } on disc counted from the start of the bank's samples;
    u32  uEnd;                  // 0x4    }   Ses_ProcessSampleData makes them ARAM addresses
    u32  uLoop;                 // 0x8    }   (uLoop 0x8002 when bLoop is 0)
    u32  bLoop;                 // 0xC
    u8   unk10[0x38 - 0x10];
} AudSample;
LAYOUT_ASSERT(AudSample, 0x38);

// An entry of a bank's group (0x14 bytes).
typedef struct AudGroupEntry {
    AudSample* pSample;         // 0x0    an offset into the sample table on disc
    u8   unk4[0x14 - 0x4];
} AudGroupEntry;

typedef struct AudGroup {
    u16  nEntries;              // 0x0
    u8   unk2[0x4 - 0x2];
    AudGroupEntry aEntries[1];  // 0x4    nEntries of them
} AudGroup;

// A sound bank as loaded (UStream.c reads it; Ses_ProcessArticulationData fixes its offsets up).
// Two can be loaded at once: gSesBank0 (bank 0) and gSesBank1 (bank 1).
typedef struct AudBank {
    u8   unk0[0x4];
    u32  uAram;                 // 0x4    its samples' ARAM block (Ses_AllocSampleAram), 0: none
    u8   unk8[0xC - 0x8];
    u32  nSamples;              // 0xC
    AudSample* pSamples;        // 0x10   set by Ses_ProcessArticulationData
    u32  nTrackDataSize;        // 0x14   the size of the data the tracks' data.pPlayList point into
    u32  nGroups;               // 0x18
    AudGroup** ppGroups;        // 0x1C   an offset from the bank on disc
    u8   unk20[0x24 - 0x20];
    u32  nSamplesOffset;        // 0x24   where the sample table starts after the sample data
    u8   unk28[0x2C - 0x28];
    u32  nSoundDataSize;        // 0x2C   the size of what sits between the sounds and the groups
    u32  nSounds;               // 0x30
    TEmitter* apSounds[1];      // 0x34   nSounds of them; offsets from the array's end on disc
} AudBank;

// A streamed track's own fields (AudTrack 0x64), cleared by ResetStreamPerf.
typedef struct AudTrackStm {
    AudStream* pStream;         // 0x64   the stream playing
    u8*  pBuffer;               // 0x68   the read buffer (0x8000 bytes per channel and half)
    u32  uBufferSize;           // 0x6C
    u32  uReadPos;              // 0x70   the next read's position in the stream
    u32  uRead;                 // 0x74   bytes read in all
    u32  uFilled;               // 0x78   bytes sent to ARAM
    u32  uPlayed;               // 0x7C   bytes played
    u32  uLength;               // 0x80   the stream's length
    u16  nLastStream;           // 0x84   the stream picked at random last time
    u16  nNextStream;           // 0x86   0xFFFF: none waiting
    u8   nNextPlayList;         // 0x88   0xFF: none waiting
    AudTrackStmFlags flags;     // 0x89
    u8   nReadId;               // 0x8A   tells this track's reads from an older start's
} AudTrackStm;

// A track's flags (AudTrack 0x5C), cleared as a byte when it is allocated.
typedef union AudTrackFlags {
    struct {
        u8 bNewVariation : 1;   // a looping End event moved to a new variation: Seq_Tick
                                // fetches its events (OnEnd)
        u8 bSorted : 1;         // in the second list, the one sorted on fDistAttn
        u8 bUnreadBank0 : 1;    // its source's nSound was not negative
        u8 bDetached : 1;       // taken out of its source's apTracks
        u8 bTicked : 1;         // an allocated track (state 1) is freed on its second tick
        u8 unk0 : 3;
    } b;
    u8 n;
} AudTrackFlags;

// A sequenced track's own fields (AudTrack 0x64), reset by ResetSequencerPerf.
typedef struct AudTrackSeq {
    u8   nVariation;            // 0x64   its variation
    u8   nNextChannel;          // 0x65   the channel the next note tries first
    u8   nNextEvent;            // 0x66   the next event in the variation (the template's nEvents: done)
    u8   nStepEvent;            // 0x67   0xFF, or the event to run next (AUDTRACKTMPL_STEPPED templates)
    u8   nVarSet;               // 0x68   its set of variations
    u8   nUnread;               // 0x69   only ever cleared
    u8   unk6A[0x6C - 0x6A];
    AudSeqEvent* apEvents[8];   // 0x6C   the note playing on each channel
} AudTrackSeq;

// A playing track (0x8C bytes, from a pool of 32 made by Trk_InitModule).
typedef struct AudTrack {
    TListDblLink link;          // 0x0    in one of the two track lists (gTrkPerfLists)
    AudTrackTmpl* pTmpl;        // 0x8
    AudVoice* apVoices[8];      // 0xC    one per channel (Trk_AllocPerf clears 0x20 bytes)
    struct AudSource* pSource;  // 0x2C   the sound source the track plays for
    AudVoiceParams params;      // 0x30   its flags are cleared when the track starts
    f32  fUnread;               // 0x40   from its template
    f32  fVolume;               // 0x44   its volume (Aud_EmiSetTrackAttenuation), 1 at the start
    f32  fDistAttn;             // 0x48   its distance attenuation (TrkRender3D scales by it); the
                                //        second list is sorted on it, highest first
    f32  fPitch;                // 0x4C   its pitch factor, 1 at the start
    f32  fPitchRamp;            // 0x50   added to fPitch every tick (event 5, OnPitchRamp)
    u8   nIndex;                // 0x54   its slot in the pool
    u8   nChannel;              // 0x55   its slot in its source's apTracks
    u8   unk56[2];
    s32  nState;                // 0x58   1 allocated, 2 stopped, 3 stopping, 4 filling, 5 filled,
                                //        6 playing (streamed tracks)
    AudTrackFlags bits;         // 0x5C
    u8   nVoices;               // 0x5D   its voices still playing
    u8   unk5E[0x62 - 0x5E];
    u16  nWait;                 // 0x62   sequenced tracks: ticks waited for the next event
    union {
        AudTrackStm stm;        // 0x64   streamed tracks (AUDTRACKTMPL_STREAMED)
        AudTrackSeq seq;        // 0x64   sequenced tracks
    } u;
} AudTrack;
LAYOUT_ASSERT(AudTrack, 0x8C);

#define AUDSOURCE_NUM_TRACKS 8

// A sound source: a playing sound (hlaudemitter.c's table of EMI_NUM_SOURCES, gEmiSources), one
// track per channel of its sound, and where it is heard. Its first fields are the commands its
// emitter instance queues for the next Aud_EmiCycle.
typedef struct AudSource {
    u8   uTracksOn;             // 0x0    tracks to switch on, a bit each: set by the game through its
                                //        emitter instance and by the sequencer's event 6
    u8   uTracksOff;            // 0x1    tracks to switch off, a bit each, set the same ways
    u16  uChanged;              // 0x2    what was queued: bits 0-7 that track's auParams, and the
                                //        AUDSOURCE_CHANGED_ bits
    u32  auParams[AUDSOURCE_NUM_TRACKS];    // 0x4    each track's controller value, set by the game;
                                //        for a streamed track the stream in the low 16 bits, the
                                //        play list above it and the play mode in the top byte
    f32  aPos[2][3];            // 0x24   its position relative to each listener
    TEmitter* pSound;           // 0x3C   the bank sound it plays
    s16  nSound;                // 0x40   that sound's number: bank 0's from 0 up, bank 1's from -1
                                //        down
    u8   unk42[0x44 - 0x42];
    AudTrack* apTracks[AUDSOURCE_NUM_TRACKS];   // 0x44   one per track of the sound, NULL while
                                //        that track has none from the pool
    f32  fPan;                  // 0x64   -1 left to 1 right
    f32  fPanDepth;             // 0x68   -1 to 1: its z over its distance from the one listener;
                                //        1 with two listeners. Its voices' second pan comes from it
    f32  afDist[2];             // 0x6C   its distance from each listener
    f32  fDist;                 // 0x74   the nearest of them
    f32  fPitch;                // 0x78   its doppler pitch
} AudSource;
LAYOUT_ASSERT(AudSource, 0x7C);

// AudSource.uChanged, besides the tracks' own bits
#define AUDSOURCE_CHANGED_PARAMS_0_2 0x007  // tracks 0-2's bits: only these make Emi_UpdInstance
                                            // hand the controllers on (PreprocessControllers)
#define AUDSOURCE_CHANGED_STATUS     0x200  // tracks were switched on or off; nothing tests it
#define AUDSOURCE_CHANGED_POS        0x400  // a new position was queued; nothing tests it

#define EMI_NUM_SOURCES 256         // gEmiSources' entries, one per emitter instance

// The sequencer's event handlers, by event type (filled by Seq_InitModule).
typedef void (*AudSeqHandler)(AudSeqEvent* pEvent, AudTrack* pTrack);
extern AudSeqHandler gSeqCmdHandlers[13];

// One of hlaudemitterpool.c's 256 emitter instances (gAudInstances).
typedef struct AudInstance {
    AudSource* pCmd;            // 0x0    its sound source (Emi_AddInstance, the same number)
    struct AudInstance* pPrevActive;   // 0x4    the previous in AudEmitters.pActive's list
    struct AudInstance* pNextActive;   // 0x8    the next in AudEmitters.pActive's list (or pFree's)
    struct AudInstance* pNext;  // 0xC    the next instance of the same emitter (AudEmitters)
    f32  vPos[4];               // 0x10   its position (Aud_EmiSet3DPos)
    u8   nId;                   // 0x20   its number (its index in gAudInstances)
    s8   nEmitter;              // 0x21   the emitter whose list it is in (-1: none)
    u8   uTracksPlaying;        // 0x22   tracks playing, a bit each (Aud_EmiGetTrackStatus; set by
                                //        Aud_EmiSetTrackStatus, cleared by Aud_EmiTrkCB)
    u8   nUnread;               // 0x23   set to 0 by Aud_EmiAdd
    s32  nPosType;              // 0x24   1: Aud_EmiCycle sends vPos again every frame
    s32  nPosMode;              // 0x28   0: vPos is moved into each view's camera space
    u8   unk2C[0x30 - 0x2C];
    void (*pfnCallback)(u8 nId, u8 nBit, s32 n);  // 0x30
} AudInstance;
LAYOUT_ASSERT(AudInstance, 0x34);

extern AudInstance gAudInstances[256];  // the instances, by id (0xFF: none)

// hlaudemitterpool.c's emitters (gAudEmitters, 0xD8 bytes): per emitter, its list of instances and
// a sound number.
typedef struct AudEmitters {
    AudInstance* pFree;         // 0x0    the free instances, linked through pNextActive
    AudInstance* pFreeTail;     // 0x4
    AudInstance* pActive;       // 0x8    the instances in use, linked through pNextActive
    AudInstance* pActiveTail;   // 0xC
    AudInstance* apFirst[32];   // 0x10   linked through AudInstance.pNext
    s16  anSound[32];           // 0x90   Aud_EmiAliasSetTrackVarRange hands it to Aud_EmiSetTrackVarRangeTmpl
    u32  nActive;               // 0xD0   instances in use (up to 256)
    u32  uFlags;                // 0xD4   bit 0: set up (Aud_EmiInitOnce)
} AudEmitters;
LAYOUT_ASSERT(AudEmitters, 0xD8);

extern AudEmitters gAudEmitters;

// The two track lists: [0] in start order, [1] sorted on fDistAttn, highest first.
extern TListDbl gTrkPerfLists[2];
extern TPool gTrkPerfPool;   // the free tracks
extern AudTrack* gTrkPerfs;  // the pool's memory

// A disc read waiting in the stream read queue (gAudStreamReadQueue). bSilence marks a request
// (Stm_QueueSilence) to send a block of silence to the track's voices (Stm_SendSilenceToVoices)
// instead of a read.
typedef struct AudStreamRead {
    s32  hFile;                 // 0x0
    u8*  pDst;                  // 0x4
    u32  uLen;                  // 0x8
    u32  uOffset;               // 0xC
    void (*pfnDone)(void* pDst, int nBytes, AudTrack* pTrack, u8 nId);  // 0x10
    AudTrack* pTrack;           // 0x14
    u8   nId;                   // 0x18
    u8   bLegacy;               // 0x19  File_ReadAsyncEx's legacy: always 0 (the callback takes 4 arguments)
    u8   bSilence;              // 0x1A
} AudStreamRead;
LAYOUT_ASSERT(AudStreamRead, 0x1C);

// The stream read queue and its buffer.
typedef struct AudStreamQueue {
    TQueue        queue;        // 0x0
    u8            bBusy;        // 0x18   a read is under way
    AudStreamRead aReads[8];    // 0x1C
} AudStreamQueue;
LAYOUT_ASSERT(AudStreamQueue, 0xFC);

// The movie player's sound (hlaudmovie.c): two voices, left and right, each playing a ring of ten
// blocks in ARAM that Mov_SendSoundBlock fills as the movie's sound chunks come in.
#define MOVIE_BLOCK_SIZE 0x2FC0         // one channel's ADPCM data per block (MovieSoundBlock)
#define MOVIE_BLOCKS     10

typedef struct MovieSound {
    AudVoice* pLeft;            // 0x0
    AudVoice* pRight;           // 0x4
    u32  uPlayed;               // 0x8    bytes played, per channel
    u32  uSent;                 // 0xC    bytes sent to ARAM, per channel
    u8   nPlayBlock;            // 0x10   the block playing
    u8   nSendBlock;            // 0x11   the block the next chunk fills
    u8   nState;                // 0x12   0 off, 1 filling before the start, 2 playing
    u8   unk13[0x18 - 0x13];
} MovieSound;
LAYOUT_ASSERT(MovieSound, 0x18);

// The listeners' block (hlaudmic.c's gMicData): Mic_InitModule allocates and clears it; nothing
// reads it.
typedef struct AudMicBlock {
    u8   unk0[0x48];
} AudMicBlock;
LAYOUT_ASSERT(AudMicBlock, 0x48);

extern AudSource* gEmiSources;            // the sound sources, by entry (hlaudemitter.c)
extern u8 gMicCount;                      // the number of listeners (hlaudmic.c)
#define MAS_NUM_SUBMIX_CHANS 32           // the submix channels a play list or bank plays through
extern f32 gMasSubmixVolumes[MAS_NUM_SUBMIX_CHANS]; // each submix channel's volume, 1.0 unchanged
extern u32 gMasMuteMask;                  // bit n set: submix channel n is muted
extern f32 gMasUpdateRateScale;           // the update rate given at start-up over 60
extern s32 gSesSession;                   // Ses_IsSessionZero says whether it is 0 (hlaudsession.c)
extern AudStreamFile* gSesStreamFileHdr;  // the stream file's header (hlaudsession.c)
extern AudBank* gSesBank1;                // bank 1 (hlaudsession.c)
extern AudBank* gSesBank0;                // bank 0 (hlaudsession.c)
extern u32 gSesFlags;                     // what is loaded (hlaudsession.c): 0x01 set up, 0x04/0x08
                                          // bank 0 and its samples, 0x10/0x20 bank 1 and its samples;
                                          // the tracks tick when 0xD is set, only some when 0x40 is
extern u32 gAudFrameCount;                // the sequencer re-triggers notes when its low 4 bits are 0

// The sound engine's locks (AudLock.c). szWho is a label for the caller; it is not used.
void AudLock_Init(void);                          // set both locks up
void AudLock_Lock(const char* szWho);             // take the file and stream mutex
void AudLock_Unlock(const char* szWho);           // give it back
void AudLock_LockReadQueue(const char* szWho);    // take the read-queue lock
void AudLock_UnlockReadQueue(const char* szWho);  // give it back

// hlaudemitter.c
u8             Emi_InitModule(void);
u8             Emi_InitSession(void);
void           Emi_ExitSession(void);
AudSource*     Emi_AddInstance(u8 nEntry, s16 nSound, u8 uTracksOn, u8 uTracksOff, u32* auParams,
                               f32 (*aPos)[3], u16 uChanged);
void           Emi_UpdInstance(u8 nEntry, u8 uTracksOn, u8 uTracksOff, u32* auParams, f32 (*aPos)[3],
                               u16 uChanged);
void           Emi_DelInstance(u8 nEntry);
void           Emi_SetTrackVariation(u8 nEntry, u8 nTrack, u8 nVariation);
void           Emi_SetTrackVarRange(u8 nEntry, u8 nTrack, u8 nVarSet);
void           Emi_SetTrackVarRangeTmpl(s16 nSound, u8 nTrack, u8 nVarSet);
void           Emi_SetTrackStep(u8 nEntry, u8 nTrack, u8 nEvent, int bCheck);
void           Emi_SetTrackAttenuation(u8 nEntry, u8 nTrack, f32 fVolume);
void           Emi_SetTrackPitchFactor(u8 nEntry, u8 nTrack, f32 fPitch);
void           Emi_CheckTemplate(TEmitter* pSound, u16 nSound);
void           Emi_TrackCallback(AudSource* pSource, u8 nTrack, s32 nReason);

// UAudVector.c
f32            audvec3_ApproxLength(f32* v);

// HLAudMaster.c
TEmitter*    Ses_GetEmitterTemplateFromID(s16 tmplID);
f32          audfrac_Mul(f32 v1, f32 v2);
u8           Mas_InitModule(void);
u8           Mas_InitSession(void);
void         Mas_ExitSession(void);
void         Mas_SetUpdateRate(u8 nFps);
void         Mas_SetOutputMode(u8 outputMode);
void         Mas_SetSubmixChan(u8 submixChan, f32 attn);
void         Mas_SetSubmixAll(u8 nchans, f32* attns);
void         Mas_SetSubmixMuteAll(u32 chanmask);

// hlaudmic.c
u8           Mic_InitModule(void);
u8           Mic_InitSession(u8 sessID, u8 subsessID, u8 nMics);
void         Mic_ExitSession(void);
void         Mic_SetRvbPreset(u8 micID, u8 presetID);

// AudReverb.c
void         Rvb_SetPreset(u8 nPreset);         // a listener's reverb preset (empty)
u8           Rvb_InitModule(void);
u8           Rvb_InitSession(u8 nSession, u8 nSubsession);
void         Rvb_ExitSession(void);
void         Rvb_Pause(u8 bMute);
void         Rvb_Cycle(void);

// hlaudsession.c
u8*          Ses_GetStreamBuffer(u32 uSize, u8 nPlayList);                // the stream buffer
void         Ses_FreeStreamBuffer(u8* pBuffer, u32 uSize, u8 nPlayList);  // give it back
AudStream*   Ses_GetStreamFromPlayList(AudPlayList* pList, u16 nStream, u32* puLength);
void         Ses_TmplOvrTrackRvbMode(s16 nSound, u8 nTrack, u8 bOn);
u32          Ses_GetStreamBufferSize(u8 nPlayList);                       // the buffer size it needs
AudPlayList* Ses_GetStreamPlayList(u8 nPlayList);
// The sound data UStream.c loads (its 'SONO' chunks): where each header or sample block goes, and
// the step once it is in.
void*        Ses_AllocBankHdr(u32 uSize, u32 uMemory);                    // bank 0 or 1's header
void         Ses_ProcessArticulationData(u32 uMemory);
u32          Ses_AllocSampleAram(u32 uSize, u32 uMemory);                 // an ARAM address
void         Ses_ProcessSampleData(u32 uMemory);
AudStreamFile* Ses_AllocStreamFileHdr(u32 uSize);                         // NULL: one is loaded already
void         Ses_ProcessStreamFileHdr(void);

extern AudStreamQueue gAudStreamReadQueue;
extern s32 gSesStreamFile;      // the stream file (hlaudsession.c opens "/AudioStm_GC.sab")
extern u8 gStmLastReadId;       // the last read id handed out (hlaudtrackstm.c)
extern AudTrack* gStmDmaTrack;  // the track whose block is being DMA'd (hlaudtrackstm.c)

// hlaudtrack.c
void TrkRender3D(AudSource* pSource, AudTrack* pTrack, f32 fVolume);   // placed sounds
void TrkRenderStereo(AudSource* pSource, AudTrack* pTrack, f32 fVolume);   // the others
void InsertSortWorldPerf(AudTrack* pTrack);
u8   Trk_InitModule(void);
u8   Trk_InitSession(u8 nSession, u8 nSubsession);  // Ses_Init's; not read
void Trk_ExitSession(void);
void Trk_Cycle(void);
AudTrack* Trk_AllocPerf(AudSource* pSource, AudTrackTmpl* pTmpl, u8 nChannel, f32 fDistAttn);
s32  Trk_FreePerf(AudTrack* pTrack);
void Trk_UpdatePerf(AudSource* pSource, AudTrack* pTrack, AudTrackTmpl* pTmpl, u8 nChannel, u8 bOn,
                 u8 bOff, f32 fDistAttn);
void Trk_Start(AudTrack* pTrack);
void Trk_Stop(AudTrack* pTrack);
void Trk_StopAllVoices(AudTrack* pTrack, int bNow);
u8   Trk_Tick(AudTrack* pTrack);
void Trk_Step(AudTrack* pTrack, u8 n, u8 bCheck);
void Trk_SelectVariation(AudTrack* pTrack, u8 n);
void Trk_SetVariationRange(AudTrack* pTrack, u8 n);
void Trk_Render(AudTrack* pTrack);
void Trk_Check(AudTrackTmpl* pTmpl);
void Trk_VoiceEndCB(AudVoice* pVoice, int nReason);
void Seq_SelectVariation(AudTrack* pTrack, u8 n);
f32  Mas_GetSubmix(u8 nCurve);
u8   Mas_IsChanMuted(u8 nCurve);

// hlaudtrackseq.c
void AutoSelectVariation(AudTrack* pTrack);
void VoiceEndCB(AudVoice* pVoice, int nReason);
void CheckForStolenLoopers(AudTrack* pTrack);
void OnKeyOn(AudSeqEvent* pEvent, AudTrack* pTrack);
void ResetSequencerPerf(AudTrack* pTrack);
void SetVarCmdBounds(AudTrack* pTrack, AudSeqEvent** ppEvent, AudSeqEvent** ppEnd);
AudSeqTone* Ses_GetInstrumentTone(AudSeqBank* pBank, u8 nTone);
u8   Seq_InitModule(void);
void Seq_Init(AudTrack* pTrack);
void Seq_Exit(AudTrack* pTrack);
void Seq_Start(AudTrack* pTrack);
void Seq_Stop(AudTrack* pTrack);
u8   Seq_Tick(AudTrack* pTrack);
void Seq_Step(AudTrack* pTrack, u8 n, u8 bCheck);
void Seq_SetVariationRange(AudTrack* pTrack, u8 n);
void Seq_Check(AudTrackTmpl* pTmpl);
u32  Aud_RandomBelow(u32 nRange);           // a random number below nRange
u8   Ses_IsSessionZero(void);
f32  Mas_GetUpdateRateScale(void);

// hlaudtrackstm.c
u8   Stm_InitModule(void);
void Stm_Init(AudTrack* pTrack);
void Stm_Exit(AudTrack* pTrack);
void Stm_Start(AudTrack* pTrack);
void Stm_Stop(AudTrack* pTrack);
u8   Stm_Tick(AudTrack* pTrack);
void Stm_SetPlayList(AudTrack* pTrack, u8 nPlayList);
void Stm_SetStream(AudTrack* pTrack, u16 nStream, int nMode);

// hlaudvoice.c
u8   Voc_InitSession(void);
void Voc_ExitSession(void);
AudVoice* Voc_Alloc(AudVoiceRequest* pRequest);
void Voc_Start(AudVoice* pVoice, AudVoiceParams* pParams, u8 nVolume, f32 fPitch);
void Voc_StartStream(AudVoice* pVoice, u32 uLen, u32 nRate, u8 bLoud);
void Voc_Render(AudVoice* pVoice, AudVoiceParams* pParams);
void Voc_Pause(AudVoice* pVoice, u8 bPause);
void Voc_Stop(AudVoice* pVoice);    // let it end
void Voc_Delete(AudVoice* pVoice);  // stop it now
u8   Voc_CheckStreamHalfDone(AudVoice* pVoice, u32* puPos);
u8   Voc_InitModule(void);
void Voc_Cycle(void);
void Voc_PauseAll(u8 bPause, u8 bStreams);

// hlaudemitterpool.c
u8   Aud_EmiInitOnce(void);         // always 1
void Aud_EmiCycle(void);
void Aud_EmiExitSession(void);
void Aud_EmiTrkCB(u8 nId, u8 nBit, s32 n);
int  Aud_EmiInitSession(void);      // Aud_EmiDel on every instance in use, emitters emptied
void Aud_EmiDel(u8 nId);
// For every instance of an emitter: Aud_EmiSetTrackStatus, Aud_EmiSetTrackVarRange,
// Aud_EmiSetTrackStep, Aud_EmiSetTrackAttenuation.
void Aud_EmiAliasSetTrackStatus(s16 nEmitter, u8 nTrack, u8 bOn);
void Aud_EmiAliasSetTrackVarRange(s16 nEmitter, u8 nTrack, u8 n);
void Aud_EmiAliasSetTrackStep(s16 nEmitter, u8 nTrack, u8 n, int bCheck);
void Aud_EmiAliasSetTrackAttenuation(s16 nEmitter, u8 nTrack, f32 fVolume);
u8   Aud_EmiAdd(s16 nSound, s16 nEmitter, int n24, int n28, void (*pfnCallback)(u8 nId, u8 nBit,
                s32 n));
u8   Aud_EmiGetTrackStatus(u8 nId, u8 nTrack);
void Aud_EmiSetTrackStatus(u8 nId, u8 nTrack, u8 bOn);
void Aud_EmiSetAllTrackStatus(u8 nId, int n);
void Aud_EmiSetControllerInt(u8 nId, u8 nTrack, u32 uParams);
void Aud_EmiSet3DPos(u8 nId, f32* pPos, f32* pLast, u8 nView);
void Aud_EmiSetTrackVariation(u8 nId, u8 nTrack, u8 n);
void Aud_EmiSetTrackVarRange(u8 nId, u8 nTrack, u8 n);
void Aud_EmiSetTrackVarRangeTmpl(s16 nSound, u8 nTrack, u8 n);
void Aud_EmiSetTrackStep(u8 nId, u8 nTrack, u8 n, int bCheck);
void Aud_EmiSetTrackAttenuation(u8 nId, u8 nTrack, f32 fVolume);
void Aud_EmiSetTrackPitchFactor(u8 nId, u8 nTrack, f32 fPitch);
void Aud_EmiAliasSet3DPos(s16 nEmitter, f32* pPos, f32* pLast, u8 nView);

// hlaudmovie.c, hlaudsession.c: module start-up and GameAudio.c's controls
u8   Ses_InitModule(void);
u8   Ses_Init(u8 nSession, u8 nSubsession, u8 nListeners);
void Ses_Exit(void);
void Ses_Pause(u8 bPause, u8 bSpinupDelay);
u8   Mov_InitModule(void);
void Mov_Init(void);
void Mov_Exit(void);
void Mov_Start(void);
void Mov_Tick(void);
struct MovieSoundBlock;
void Mov_SendSoundBlock(struct MovieSoundBlock* pBlock);    // UStream.c: a DSPM / VAGM / XADP chunk

#endif
