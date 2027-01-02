// audtrack.h: the sound engine's playing tracks ("perfs": Trk_AllocPerf, ResetStreamPerf), the
// voices they play on, and the streamed tracks' disc reads (hlaudtrackstm.c).

#ifndef CORE_AUDTRACK_H
#define CORE_AUDTRACK_H

#include "core/audcontainers.h"
#include "core/audhardware.h"

// A voice's volume and pans.
typedef struct TVocVolumes {
    s16  nVolume;               // 0x0    0..VOLUME_MAX
    u8   nUnreadPan;            // 0x2    0x40, the center
    u8   nUnreadSPan;           // 0x3    0x7F
} TVocVolumes;
LAYOUT_ASSERT(TVocVolumes, 0x4);

// A voice's flags. A request (TVocAlloc) sets the ones it wants, and Voc_Alloc copies them all.
typedef union TVocFlags {
    struct {
        u8 bHalf : 1;           // 0x0    which half of its ARAM buffer the next stream block fills
        u8 bNoReverb : 1;       //        Voc_Render starts it with aux A (reverb) off: streams, movies,
                                //        and notes of sounds with EMITTER_NO_REVERB or tracks with
                                //        TRACK_NO_REVERB
        u8 bSkipRender : 1;     //        just taken over from another sound: Voc_Render skips its next
                                //        settings (and clears it)
        u8 bStream : 1;         //        it has an ARAM stream buffer of its own, uAram
        u8 bUnreadListBit2 : 1; //        bit 2 of the play list's number
        u8 bUnreadMovie : 1;    //        set for a movie's voices (Mov_Init)
        u8 bLoops : 1;          //        its tone loops: VoiceEndCB keeps the channel's note to play
                                //        again when the voice is stolen (set for a movie's voices too)
        u8 bStart : 1;          //        set up (Voc_Start, Voc_StartStream), started by Voc_Render
        u8 bStopped : 1;        // 0x1    Voc_Stop has released it
        u8 bHeld : 1;           //        a stream voice Voc_PauseAll left paused; Stm_Tick resumes
                                //        it once the drive is fine
        u8 unk0 : 6;
    } b;
    u16 n;                      //        all of them
} TVocFlags;

// How hard a voice is to steal for a new sound (Voc_Alloc). Each level in use has its list
// (TVoCore.aLists).
enum {
    VOC_STEAL_FREE   = -1,      // it is free, in no list
    VOC_STEAL_FIRST  = 0,       // notes that do not loop, and any voice that is ending
    VOC_STEAL_SECOND = 1,       // notes that loop
    VOC_STEAL_NEVER  = 2,       // streams, movies, and the track OnKeyOn singles out
    VOC_NUM_STEAL_LEVELS = 3
};

// Why a voice calls back to the track it plays for.
typedef enum EVocEndReason {
    VOC_END_DONE   = 0,         // it has ended
    VOC_END_STOLEN = 1          // another sound is taking it
} EVocEndReason;

// A voice of the sound engine (hlaudvoice.c's), wrapping one of AudHwVoice.c's hardware voices.
typedef struct TVoice {
    TListDblLink link;          // 0x0    in one of its pool's lists (TVoCore.aLists)
    u16  nHwVoice;              // 0x8    the AudHwVoice.c voice it plays on
    TVocFlags flags;            // 0xA
    u32  uRate;                 // 0xC    its playback rate, 16.16 fixed point; Voc_Render sends it
                                //        times the track's pitch
    s32  nStealLevel;           // 0x10   VOC_STEAL_*: the request's, VOC_STEAL_FIRST once it is ending
    u8   nVolume;               // 0x14   its own volume (0-127; TrkRender3D scales it by 128)
    s8   nEndDelay;             // 0x15   frames on list VOC_STEAL_FIRST before Voc_Cycle checks
                                //        whether it has ended
    u8   unk16[0x18 - 0x16];
    struct TTone* pTone;        // 0x18   the tone a sequenced track plays on it
    void (*pfnCallback)(struct TVoice* pv, EVocEndReason reason);  // 0x1C   the request's
    void* pUser;                // 0x20   the request's (the track)
    s32  nIndex;                // 0x24   the request's (the track's channel)
    u32  uAram;                 // 0x28   its ARAM buffer: a stream's (ARAM_STREAM_BUFFER_SIZE bytes) or a
                                //        movie's (a ring of MOVIE_NUM_BLOCKS blocks)
    u32  uPlayPos;              // 0x2C   where a stream is playing, an ARAM address
    u8   unk30[0x3E - 0x30];
    u8   nUnread;               // 0x3E   cleared when the voice is taken (Voc_Alloc)
    u8   unk3F;
} TVoice;
LAYOUT_ASSERT(TVoice, 0x40);

#define AUD_NUM_VOICES NUM_VOICES   // one per hardware voice
#define VOC_NUM_SPARE  8            // with no more free voices than this, Voc_Alloc steals one

// The sound engine's voices (gVocCores, a single pool).
typedef struct TVoCore {
    TVoice   aVoices[AUD_NUM_VOICES];           // 0x000
    TListDbl aLists[VOC_NUM_STEAL_LEVELS];      // 0xC80  the voices in use, by their nStealLevel
    TPool    free;                              // 0xCA4  the free voices
} TVoCore;
LAYOUT_ASSERT(TVoCore, 0xCAC);

// Settings for a voice; the flags say which fields are set. Voc_Render sets them on a voice;
// a sequenced track's events change its own copy (TPerf 0x30), handed to Voc_Start with each
// note and cleared once it is played.
typedef struct TVocMod {
    f32  fPitch;                // 0x0    an event sets it from its nValue / 65536
    s16  nVolume;               // 0x4
    u8   nPan;                  // 0x6    0 left, 0x40 centre, 0x7F right
    u8   nSPan;                 // 0x7    the surround pan: 64 + 64 times the source's fPanDepth for a placed
                                //        track, 0x7F for any other and for a movie
    u8   aAdsr[2];              // 0x8    envelope values for the tone: [0] attack, [1] decay
                                //        (TRACKCMD_MOD_ADSR_VOL)
    u8   unkA[0xC - 0xA];
    u16  nUnreadStartOffset;    // 0xC    where the note starts (TRACKCMD_MOD_START_OFFSET)
    union {
        struct {
            u8 bVolume : 1;     //        nVolume, nPan and nSPan are set
            u8 bPitch : 1;      //        fPitch is set
            u8 bAttack : 1;     //        aAdsr[0] is set (the last one set)
            u8 bDecay : 1;      //        aAdsr[1] is set (the last one set)
            u8 bUnreadStartOffset : 1; // nUnreadStartOffset is set
            u8 unk0 : 3;
        } b;
        u8 n;                   //        cleared as a whole first
    } flags;                    // 0xE
    u8   unkF;
} TVocMod;
LAYOUT_ASSERT(TVocMod, 0x10);

// What Voc_Alloc is asked for when a track or a movie's sound takes a voice.
typedef struct TVocAlloc {
    TVocVolumes vols;           // 0x0    the volume the sound will play at: only quieter voices are
                                //        stolen for it
    s32  nStealLevel;           // 0x4    VOC_STEAL_*
    TVocFlags flags;            // 0x8
    void (*pfnCallback)(struct TVoice* pv, EVocEndReason reason);  // 0xC   called when the voice
                                //        ends or is stolen; NULL: none
    void* pUser;                // 0x10   the track
    s32  nIndex;                // 0x14   the track's channel
} TVocAlloc;
LAYOUT_ASSERT(TVocAlloc, 0x18);

// One stream of a play list: where it starts in the stream file and where it loops back to.
typedef struct TStmPlayListEntry {
    u32  uOffset;               // 0x0
    u32  uLoop;                 // 0x4    STM_LOOP_NONE: it does not loop
} TStmPlayListEntry;
LAYOUT_ASSERT(TStmPlayListEntry, 0x8);

#define STM_LOOP_NONE       0xFFFFFFFF

// A play list of streams (Ses_GetStreamPlayList finds one by its number).
typedef struct TStmPlayList {
    u16  nStreams;              // 0x0
    u8   nId;                   // 0x2    the play list's number (bit 2 goes into the voice request)
    u8   nSubmix;               // 0x3    the submix channel it plays through (Mas_GetSubmix)
    u16  nSampleRate;           // 0x4
    u8   nChannels;             // 0x6    one voice each
    u8   nIndex;                // 0x7    its place in the stream file's list
    TStmPlayListEntry aStreams[1];      // 0x8    nStreams of them
} TStmPlayList;

// The header of the stream file (/AudioStm_GC.sab): its play lists. UStream.c reads it into the block
// Ses_AllocStreamFileHdr takes. On disc each entry of apLists is an offset from the end of the array;
// Ses_ProcessStreamFileHdr turns them into pointers.
typedef struct TStmFileHdr {
    u8   unk0[0x4];
    u32  nPlayLists;            // 0x4
    TStmPlayList* apLists[1];   // 0x8    nPlayLists of them
} TStmFileHdr;

// A streamed track's flags (TPerf 0x89), cleared as a byte.
typedef union AudTrackStmFlags {
    struct {
        u8 bStarved : 1;        // its voices are paused because the reads fell behind
        u8 bHold : 1;           // when the buffer is full: PERF_STATE_FILLED, not playing; never
                                // set
        u8 unk5 : 1;
        u8 bEnded : 1;          // the stream ended and does not loop
        u8 bSilenceQueued : 1;  // the silence after the end is queued (Stm_QueueSilence); the
                                // next refill stops the voices
        u8 unk0 : 3;
    } b;
    u8 n;
} AudTrackStmFlags;

// A tone of an instrument (0x14 bytes).
typedef struct TTone {
    SoundHeader* pHeader;       // 0x0    the sample it plays; on disc an offset into the bank's sample
                                //        table
    u32  uMinRate;              // 0x4    } Voc_Start picks the voice's rate at random between the two
    u32  uMaxRate;              // 0x8    }
    VoiceEnvelope env;          // 0xC    its volume envelope
    s32  uFlags;                // 0x10   TONE_ bits
} TTone;
LAYOUT_ASSERT(TTone, 0x14);

// TTone.uFlags
#define TONE_LOOPS          0x1     // it loops: harder to steal (VOC_STEAL_SECOND), and played again
                                    // when its voice is stolen (CheckForStolenLoopers)

// An instrument of a sound bank: the tones a sequenced track plays (Ses_GetInstrumentTone picks one).
typedef struct TInstr {
    u16  nTones;                // 0x0
    u8   unk2;
    u8   nSubmix;               // 0x3    the submix channel it plays through, as in TStmPlayList
    TTone aTones[1];            // 0x4    nTones of them
} TInstr;

// What a sequencer event does (TTrackCmd.nType). gSeqCmdHandlers holds a handler for each.
enum {
    TRACKCMD_NO_OP = 0,
    TRACKCMD_END = 1,                   // the end of a variation: a looping track goes on from event
                                        // nIndex, any other is stopping
    TRACKCMD_KEY_ON = 2,                // plays tone nIndex at volume nValue (0-127)
    TRACKCMD_KEY_OFF = 3,               // lets tone nIndex fade out
    TRACKCMD_PITCH_BEND = 4,            // does nothing
    TRACKCMD_PITCH_RAMP = 5,            // has the pitch of track nIndex change steadily
    TRACKCMD_TRACK_STATUS = 6,          // switches track nIndex on or off
    TRACKCMD_TRACK_SET_PLAY_LIST = 7,   // gives track nIndex play list nValue
    TRACKCMD_TRACK_SET_STREAM = 8,      // gives track nIndex stream nValue
    TRACKCMD_MOD_PITCH = 9,             // } settings for the next note
    TRACKCMD_MOD_ADSR_VOL = 10,         // }
    TRACKCMD_MOD_START_OFFSET = 11,     // }
    TRACKCMD_RVB_WET_ATTN = 12,         // does nothing
    TRACKCMD_NUM = 13
};

#define SEQ_TRACK_SELF      0xFF    // TRACKCMD_PITCH_RAMP's nIndex: the track that runs the event

// A sequencer event.
typedef struct TTrackCmd {
    u16  nDelay;                // 0x0    ticks to wait before it runs (scaled by Seq_Check)
    u8   nType;                 // 0x2
    u8   nIndex;                // 0x3    which tone, track, event or envelope value the command acts on
    s32  nValue;                // 0x4    what the command sets it to, or its argument
} TTrackCmd;
LAYOUT_ASSERT(TTrackCmd, 0x8);

// How a sequenced track's next variation is picked (TTrack.nVariationMode, AutoSelectVariation).
enum {
    VARIATION_FIXED = 0,                // it is not: it changes only when it is set (Trk_SelectVariation)
    VARIATION_RANDOM = 1,
    VARIATION_RANDOM_NEW = 2,           // at random, but not the one the track played last
    VARIATION_RANDOM_NEW_SHARED = 3,    // at random, but not the one picked last by whichever track
                                        // plays the template
    VARIATION_IN_ORDER = 4              // the next one; higher values do the same
};

#define VARSET_NONE         0xFF    // no set of variations (TTrack.nVarSet: none is forced)

// The template a track plays: one of a bank sound's tracks (TEmitter.aTracks, 0x1C bytes).
typedef struct TTrack {
    u8   uFlags;                // 0x0    TRACK_ bits
    u8   nVariationMode;        // 0x1    VARIATION_*
    u8   nChannels;             // 0x2    its channel count (one voice each; for a streamed track,
                                //        its play list's)
    u8   nEvents;               // 0x3    events per variation
    u16  nVariations;           // 0x4    0 or 1: a single variation
    u8   nTrack;                // 0x6    its number, passed to Emi_TrackCallback
    u8   nVariationsPerSet;     // 0x7
    u8   nVarSets;              // 0x8    the track's nVarSet picks one
    u8   nLastVariation;        // 0x9    the last one picked (VARIATION_RANDOM_NEW_SHARED)
    u8   nVarSet;               // 0xA    VARSET_NONE, or a set of variations forced on all its tracks:
                                //        AutoSelectVariation switches a track to it (set by
                                //        Emi_SetTrackVarRangeTmpl)
    u8   unkB;
    f32  fUnread;               // 0xC    copied to the track's fUnread
    f32  fDistScale;            // 0x10   a placed sound's distance is scaled by it before
                                //        Attenuation3D turns it into the track's volume
    union {
        TStmPlayList* pPlayList; // 0x14   streamed tracks; Stm_SetPlayList sets it
        TInstr* pInstr;         //        sequenced tracks; its nSubmix is at the same place
    } data;                     //        on disc an offset into the bank's data, made a pointer
                                //        by Ses_ProcessArticulationData
    TTrackCmd* pEvents;         // 0x18   [nVarSets][nVariationsPerSet][nEvents]; on disc an offset too
} TTrack;
LAYOUT_ASSERT(TTrack, 0x1C);

// TTrack.uFlags
#define TRACK_STEPPED      0x01  // runs only the event Seq_Step asks for (nStepEvent)
#define TRACK_LOOPS        0x02  // at a variation's end event the track goes on from the event
                                 // it names (in a new variation when nVariationMode picks them)
                                 // instead of stopping
#define TRACK_MANUAL       0x04  // switched on and off by hand (Trk_UpdatePerf;
                                 // not with TRACK_STEPPED)
#define TRACK_STREAMED     0x08  // plays a stream (Stm_), not a sequence (Seq_)
#define TRACK_NO_RETRIGGER 0x10  // a switch on does not restart it while it plays
#define TRACK_NO_REVERB    0x20  // its voices play without reverb (Ses_TmplOvrTrackRvbMode)
#define TRACK_CB_ON_FREE   0x40  // reports to its emitter instance when the track is freed
                                 // (AUD_TRKCB_FREED)
#define TRACK_CB_ON_LOOP   0x80  // reports each time the track goes on past a variation's end
                                 // (AUD_TRKCB_LOOPED)

// Why a track reports to its source's emitter instance (Emi_TrackCallback, Aud_EmiTrkCB).
typedef enum eAudTrkCBReason {
    AUD_TRKCB_FREED = 0,        // the track was freed
    AUD_TRKCB_LOOPED = 1        // it went on past the end of a variation
} EAudTrkCBReason;

// A sound of a bank: tracks played together, one per channel.
typedef struct TEmitter {
    u8   nTracks;               // 0x0
    u8   unk1[0x3 - 0x1];
    u8   uFlags;                // 0x3    EMITTER_ bits
    f32  fMaxDist;              // 0x4    placed sounds: the distance it is heard up to
    TTrack aTracks[1];          // 0x8    nTracks of them
} TEmitter;

// TEmitter.uFlags
#define EMITTER_3D          0x1     // placed in the world: distance, pan and doppler; its tracks
                                    // go in PERFLIST_WORLD
#define EMITTER_NO_DOPPLER  0x2     // placed, but its pitch does not change with its speed
#define EMITTER_NO_REVERB   0x4     // its notes play without reverb (OnKeyOn)

// A sound bank as loaded (UStream.c reads it; Ses_ProcessArticulationData turns its offsets into
// pointers). Two can be loaded at once. Starting a hole's sound session keeps bank 0; starting any
// drops bank 1 (Ses_Init). After apSounds come, in this order, the sounds themselves, the table
// ppInstrs points to, the data the tracks play, their events, and the sample table.
typedef struct TSesHdr {
    u8   unk0[0x4];
    u32  uAram;                 // 0x4    its samples' ARAM block (Ses_AllocSampleAram), 0: none
    u8   unk8[0xC - 0x8];
    u32  nSamples;              // 0xC
    SoundHeader* pSamples;      // 0x10   the sample table, set by Ses_ProcessArticulationData
    u32  nInstrDataSize;        // 0x14   the size of the data the tracks' TTrack.data point into
    u32  nInstrs;               // 0x18
    TInstr** ppInstrs;          // 0x1C   its instruments; on disc the table's offset from the bank,
                                //        and offsets into the tracks' data in it
    u8   unk20[0x24 - 0x20];
    u32  nSamplesOffset;        // 0x24   where the sample table starts, from the start of the events
    u8   unk28[0x2C - 0x28];
    u32  nSoundDataSize;        // 0x2C   the size of the sounds
    u32  nSounds;               // 0x30
    TEmitter* apSounds[1];      // 0x34   nSounds of them; offsets from the array's end on disc
} TSesHdr;

#define STM_STREAM_NONE     0xFFFF      // nNextStream, nLastStream: none
#define STM_STREAM_RANDOM   0xFFFE      // Stm_SetStream: one of the play list's at random
#define STM_PLAYLIST_NONE   0xFF        // nNextPlayList: none waiting
#define STM_READ_NONE       0           // nReadId: reads still under way are ignored

// A streamed track's own fields (TPerf 0x64), cleared by ResetStreamPerf.
typedef struct AudTrackStm {
    TStmPlayListEntry* pStream; // 0x64   the stream playing
    u8*  pBuffer;               // 0x68   the read buffer: a StmBlock per channel
    u32  uBufferSize;           // 0x6C
    u32  uReadPos;              // 0x70   the next read's position in the stream
    u32  uRead;                 // 0x74   bytes read in all
    u32  uFilled;               // 0x78   bytes sent to ARAM, for all its channels
    u32  uPlayed;               // 0x7C   bytes each channel has played
    u32  uLength;               // 0x80   the stream's length
    u16  nLastStream;           // 0x84   the stream picked at random last time, or STM_STREAM_NONE
    u16  nNextStream;           // 0x86   the stream waiting, or STM_STREAM_NONE
    u8   nNextPlayList;         // 0x88   the play list waiting, or STM_PLAYLIST_NONE
    AudTrackStmFlags flags;     // 0x89
    u8   nReadId;               // 0x8A   the id of this start's reads: one with another id is ignored.
                                //        STM_READ_NONE when it has not started or was stopped (Stm_Stop)
} AudTrackStm;

// The lists of the tracks in use (gTrkPerfLists).
typedef enum EPerfList {
    PERFLIST_PLAIN = 0,         // of sounds that are not placed, oldest first
    PERFLIST_WORLD = 1,         // of placed sounds (EMITTER_3D), sorted on fDistAttn, loudest first
    PERFLIST_NUM = 2
} EPerfList;

// What a track is doing.
typedef enum EPerfState_E {
    PERF_STATE_FREE = 0,        // in the pool
    PERF_STATE_ALLOCATED = 1,   // taken, not started
    PERF_STATE_STOPPED = 2,     // done: Trk_Cycle frees it, unless a streamed one has a
                                // new stream or play list waiting, which starts it again
    PERF_STATE_STOPPING = 3,    // waiting for its last voices to end
    PERF_STATE_FILLING = 4,     // streamed: waiting for its first blocks
    PERF_STATE_FILLED = 5,      // streamed: the blocks are in and the track is held; never reached
    PERF_STATE_PLAYING = 6
} EPerfState_E;

// How Trk_StopAllVoices stops a track's voices.
typedef enum eTrkStopMode {
    TRK_STOP_RELEASE = 0,       // they fade out and the track waits for them to end
    TRK_STOP_NOW = 1            // the track lets go of them and has stopped: a stream's go silent,
                                // a sequenced track's fade out on their own
} ETrkStopMode;

// A track's flags (TPerf 0x5C), cleared as a byte when it is allocated.
typedef union AudTrackFlags {
    struct {
        u8 bNewVariation : 1;   // a looping End event moved to a new variation: Seq_Tick
                                // fetches its events (OnEnd)
        u8 nList : 1;           // the list it is in, PERFLIST_*
        u8 bUnreadBank0 : 1;    // its source's nSound was not negative
        u8 bDetached : 1;       // taken out of its source's apTracks
        u8 bSeen : 1;           // Trk_Cycle has seen it once, allocated but not started
        u8 unk0 : 3;
    } b;
    u8 n;
} AudTrackFlags;

#define TRK_NUM_PERFS   32      // the tracks that can be in use at once
#define PERF_NUM_VOICES 8       // a track's channels, one voice each, at most

#define SEQ_EVENT_NONE  0xFF    // nStepEvent: no event is asked for; nNextEvent: a stepped track has run
                                // none yet

// A sequenced track's own fields (TPerf 0x64), reset by ResetSequencerPerf.
typedef struct AudTrackSeq {
    u8   nVariation;            // 0x64   its variation
    u8   nNextChannel;          // 0x65   the channel the next note tries first
    u8   nNextEvent;            // 0x66   the next event in the variation (the template's nEvents: done);
                                //        for a stepped track the one it ran last
    u8   nStepEvent;            // 0x67   SEQ_EVENT_NONE, or the event to run next (TRACK_STEPPED templates)
    u8   nVarSet;               // 0x68   its set of variations
    u8   nUnread;               // 0x69   only ever cleared
    u8   unk6A[0x6C - 0x6A];
    TTrackCmd* apEvents[PERF_NUM_VOICES];   // 0x6C   the note playing on each channel
} AudTrackSeq;

// A track of a sound source while it is in use (gpTrkPerfs).
typedef struct TPerf {
    TListDblLink link;          // 0x0    in one of gTrkPerfLists
    TTrack* pTmpl;              // 0x8
    TVoice* apVoices[PERF_NUM_VOICES];  // 0xC    one per channel
    struct TEmitInst* pSource;  // 0x2C   the sound source the track plays for
    TVocMod params;             // 0x30   settings the sequencer's events made for the next note
    f32  fUnread;               // 0x40   from its template
    f32  fVolume;               // 0x44   its volume (Aud_EmiSetTrackAttenuation), 1 at the start
    f32  fDistAttn;             // 0x48   the volume its distance gives, 1 for a sound not placed
    f32  fPitch;                // 0x4C   its pitch factor, 1 at the start
    f32  fPitchRamp;            // 0x50   added to fPitch every tick (TRACKCMD_PITCH_RAMP)
    u8   nUnreadIndex;          // 0x54   its slot in the pool
    u8   nTrack;                // 0x55   its slot in its source's apTracks
    u8   unk56[2];
    EPerfState_E nState;        // 0x58
    AudTrackFlags bits;         // 0x5C
    u8   nVoices;               // 0x5D   its voices still playing
    u8   unk5E[0x62 - 0x5E];
    u16  nWait;                 // 0x62   sequenced tracks: ticks waited for the next event
    union {
        AudTrackStm stm;        // 0x64   streamed tracks (TRACK_STREAMED)
        AudTrackSeq seq;        // 0x64   sequenced tracks
    } u;
} TPerf;
LAYOUT_ASSERT(TPerf, 0x8C);

#define EMITINST_NUM_TRACKS 8
#define EMITINST_NUM_MICS   2             // listeners a source is heard by: one per view

// A sound source: a playing sound (hlaudemitter.c's table of EMI_NUM_INSTANCES, gEmiSources), one
// track per channel of its sound, and where it is heard. Its first fields are the commands its
// emitter instance queues for the next Aud_EmiCycle.
typedef struct TEmitInst {
    u8   uTracksOn;             // 0x0    tracks to switch on, a bit each: set by the game through its
                                //        emitter instance and by TRACKCMD_TRACK_STATUS
    u8   uTracksOff;            // 0x1    tracks to switch off, a bit each, set the same ways
    u16  uChanged;              // 0x2    what was queued: bits 0-7 that track's auParams, and the
                                //        EMITINST_CHANGED_ bits
    u32  auParams[EMITINST_NUM_TRACKS]; // 0x4    each track's controller value, set by the game;
                                //        for a streamed track the stream in the low 16 bits, the
                                //        play list above it and the play mode in the top byte
    f32  aPos[EMITINST_NUM_MICS][3];    // 0x24   its position relative to each listener
    TEmitter* pSound;           // 0x3C   the bank sound it plays
    s16  nSound;                // 0x40   that sound's number: bank 0's from 0 up, bank 1's from -1
                                //        down
    u8   unk42[0x44 - 0x42];
    TPerf* apTracks[EMITINST_NUM_TRACKS];   // 0x44   one per track of the sound, NULL while
                                //        that track has none from the pool
    f32  fPan;                  // 0x64   -1 left to 1 right
    f32  fPanDepth;             // 0x68   -1 to 1: its z over its distance from the one listener;
                                //        1 with two listeners. Its voices' second pan comes from it
    f32  afDist[EMITINST_NUM_MICS];     // 0x6C   its distance from each listener
    f32  fDist;                 // 0x74   the nearest of them
    f32  fPitch;                // 0x78   its doppler pitch
} TEmitInst;
LAYOUT_ASSERT(TEmitInst, 0x7C);

// TEmitInst.uChanged, besides the tracks' own bits
#define EMITINST_CHANGED_PARAMS_0_2 0x007  // tracks 0-2's bits: only these make Emi_UpdInstance
                                           // hand the controllers on (PreprocessControllers)
#define EMITINST_CHANGED_STATUS     0x200  // tracks were switched on or off; nothing tests it
#define EMITINST_CHANGED_POS        0x400  // a new position was queued; nothing tests it

#define EMI_NUM_INSTANCES   256         // emitter instances, and sound sources: one each (gEmiSources)

// The sequencer's event handlers, by event type (filled by Seq_InitModule).
typedef void (*AudSeqHandler)(TTrackCmd* pcmd, TPerf* pperf);
extern AudSeqHandler gSeqCmdHandlers[TRACKCMD_NUM];

#define EMI_NONE            0xFF        // no instance: Aud_EmiAdd found none free
#define EMI_NUM_ALIASES     32          // names a group of instances can share
#define EMI_ALIAS_NONE      (-1)        // an instance on its own

// When an instance's place is worked out for the listeners (Aud_EmiAdd).
typedef enum eAudPosType {
    AUD_POSTYPE_ON_SET = 0,             // only when the game sets it
    AUD_POSTYPE_EVERY_FRAME = 1         // again every frame: a world position is heard from
                                        // elsewhere as the camera moves
} EAudPosType;

// What an instance's position is measured in (Aud_EmiAdd).
typedef enum eAudPosMode {
    AUD_POSMODE_WORLD = 0,
    AUD_POSMODE_VIEW = 1                // one view's camera space: a place around its listener
} EAudPosMode;

// Whether a track is asked again for the step it is on (Aud_EmiSetTrackStep).
typedef enum eAudStepMode {
    AUD_STEP_ALWAYS = 0,
    AUD_STEP_IF_NEW = 1                 // not when the track is on that step already
} EAudStepMode;

// An instance's own callback: a track of it reports.
typedef void (*FAudEmiTrkCB)(u8 instID, u8 trkID, EAudTrkCBReason reason);

// An emitter instance, the game's handle on a playing sound (hlaudemitterpool.c).
typedef struct TAudEmitInst {
    TEmitInst* pSource;         // 0x0    its sound source (the same number), which holds the changes
                                //        queued for the next Aud_EmiCycle
    struct TAudEmitInst* pPrev; // 0x4    } its neighbors in the list of instances in use, or of
    struct TAudEmitInst* pNext; // 0x8    } free ones
    struct TAudEmitInst* pNextAlias;    // 0xC    the next instance that shares its alias
    f32  vPos[4];               // 0x10   its position, as the game set it
    u8   nId;                   // 0x20   its number (its index in gAudInstances)
    s8   nAlias;                // 0x21   the alias it shares, or EMI_ALIAS_NONE
    u8   uTracksPlaying;        // 0x22   a bit per track: switched on by the game and not
                                //        reported back since, nor switched off by
                                //        Aud_EmiSetAllTrackStatus
    u8   nUnread;               // 0x23   set to 0 by Aud_EmiAdd
    EAudPosType nPosType;       // 0x24
    EAudPosMode nPosMode;       // 0x28
    u8   unk2C[0x30 - 0x2C];
    FAudEmiTrkCB pfnCallback;   // 0x30   or NULL
} TAudEmitInst;
LAYOUT_ASSERT(TAudEmitInst, 0x34);

extern TAudEmitInst gAudInstances[EMI_NUM_INSTANCES];   // by id

// The lists of emitter instances, free, in use and by alias.
typedef struct AudEmitters {
    TAudEmitInst* pFree;        // 0x0
    TAudEmitInst* pFreeTail;    // 0x4
    TAudEmitInst* pActive;      // 0x8    the ones in use, oldest first
    TAudEmitInst* pActiveTail;  // 0xC
    TAudEmitInst* apAliases[EMI_NUM_ALIASES];   // 0x10   each alias's first instance, or NULL
    s16  aAliasSounds[EMI_NUM_ALIASES];     // 0x90   each alias's bank sound: that of the instance
                                //        that started its list
    u32  nActive;               // 0xD0   instances in use
    u32  uFlags;                // 0xD4   AUDEMITTERS_SET_UP
} AudEmitters;
LAYOUT_ASSERT(AudEmitters, 0xD8);

#define AUDEMITTERS_SET_UP  0x1         // AudEmitters.uFlags: Aud_EmiInitOnce has run

extern AudEmitters gAudEmitters;

extern TListDbl gTrkPerfLists[PERFLIST_NUM];    // the tracks in use (hlaudtrack.c)
extern TPool gTrkPerfPool;                      // the free tracks
extern TPerf* gpTrkPerfs;                       // all TRK_NUM_PERFS of them

// A disc read waiting in the stream read queue (gAudStreamReadQueue). bSilence marks a request
// (Stm_QueueSilence) to send a block of silence to the track's voices (Stm_SendSilenceToVoices)
// instead of a read.
typedef struct AudStreamRead {
    s32  hFile;                 // 0x0
    u8*  pDst;                  // 0x4
    u32  uLen;                  // 0x8
    u32  uOffset;               // 0xC
    void (*pfnDone)(void* pDst, int nBytes, TPerf* pperf, u8 nId);   // 0x10
    TPerf* pTrack;              // 0x14
    u8   nId;                   // 0x18
    u8   bLegacy;               // 0x19  File_ReadAsyncEx's legacy: always 0 (the callback takes 4 arguments)
    u8   bSilence;              // 0x1A
} AudStreamRead;
LAYOUT_ASSERT(AudStreamRead, 0x1C);

#define STM_NUM_READS 8                 // the requests the queue holds

// The stream read queue and its buffer.
typedef struct AudStreamQueue {
    TQueue        queue;        // 0x0
    u8            bBusy;        // 0x18   a read or a block of silence is under way
    AudStreamRead aReads[STM_NUM_READS];    // 0x1C
} AudStreamQueue;
LAYOUT_ASSERT(AudStreamQueue, 0xFC);

// The movie player's sound (hlaudmovie.c): two voices, left and right, each playing a ring of
// blocks in ARAM that Mov_SendSoundBlock fills as the movie's sound chunks come in.
#define MOVIE_NUM_BLOCKS 10             // blocks in each ring

// MovieSound.nState
enum {
    MOVIESOUND_OFF     = 0,
    MOVIESOUND_FILLING = 1,             // filling the rings before the movie's first frame
    MOVIESOUND_PLAYING = 2
};

typedef struct MovieSound {
    TVoice* pLeft;              // 0x0
    TVoice* pRight;             // 0x4
    u32  nUnreadPlayed;         // 0x8    bytes played, per channel
    u32  nUnreadSent;           // 0xC    bytes sent to ARAM, per channel
    u8   nPlayBlock;            // 0x10   the block playing
    u8   nSendBlock;            // 0x11   the block the next chunk fills
    u8   nState;                // 0x12   MOVIESOUND_*
    u8   unk13[0x18 - 0x13];
} MovieSound;
LAYOUT_ASSERT(MovieSound, 0x18);

// gSesFlags: what the sound session has ready.
#define SES_SET_UP          0x01    // Ses_Init has succeeded
#define SES_BANK0_HDR       0x04    // bank 0's header is loaded and its pointers are set
#define SES_BANK0_SAMPLES   0x08    // bank 0's samples are loaded
#define SES_BANK1_HDR       0x10    // the same for bank 1; nothing tests these two
#define SES_BANK1_SAMPLES   0x20
#define SES_PAUSED          0x40    // the sound is paused: Trk_Cycle ticks only some tracks
// all Trk_Cycle needs to run the tracks
#define SES_READY           (SES_SET_UP | SES_BANK0_HDR | SES_BANK0_SAMPLES)

// The listeners' block (hlaudmic.c's gMicData): Mic_InitModule allocates and clears it; nothing
// reads it.
typedef struct AudMicBlock {
    u8   unk0[0x48];
} AudMicBlock;
LAYOUT_ASSERT(AudMicBlock, 0x48);

extern TEmitInst* gEmiSources;            // the sound sources, by entry (hlaudemitter.c)
extern u8 gMicCount;                      // the number of listeners (hlaudmic.c)
#define MAS_NUM_SUBMIX_CHANS 32           // the submix channels a play list or instrument plays through
#define MAS_SUBMIX_COMMENTARY 14          // } the ones the volume options of their names set
#define MAS_SUBMIX_MUSIC     15           // }
extern f32 gMasSubmixVolumes[MAS_NUM_SUBMIX_CHANS]; // each submix channel's volume, 1.0 unchanged
extern u32 gMasMuteMask;                  // bit n set: submix channel n is muted
extern f32 gMasUpdateRateScale;           // the update rate given at start-up over 60
extern s32 gSesSession;                   // the sound session, AUD_SESSION_* (hlaudsession.c)
extern TSesHdr* gpSesBank0;               // bank 0, NULL: not loaded (hlaudsession.c)
extern TSesHdr* gpSesBank1;               // bank 1, NULL: not loaded (hlaudsession.c)
extern u32 gSesFlags;                     // SES_* (hlaudsession.c)
extern u32 gAudFrameCount;                // the engine's frames (AudEngine.c); the sequencer re-triggers
                                          // notes when its low 4 bits are 0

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
TEmitInst*     Emi_AddInstance(u8 nEntry, s16 nSound, u8 uTracksOn, u8 uTracksOff, u32* auParams,
                               f32 (*aPos)[3], u16 uChanged);
void           Emi_UpdInstance(u8 nEntry, u8 uTracksOn, u8 uTracksOff, u32* auParams, f32 (*aPos)[3],
                               u16 uChanged);
void           Emi_DelInstance(u8 nEntry);
void           Emi_SetTrackVariation(u8 nEntry, u8 nTrack, u8 nVariation);
void           Emi_SetTrackVarRange(u8 nEntry, u8 nTrack, u8 nVarSet);
void           Emi_SetTrackVarRangeTmpl(s16 nSound, u8 nTrack, u8 nVarSet);
void           Emi_SetTrackStep(u8 nEntry, u8 nTrack, u8 nEvent, EAudStepMode mode);
void           Emi_SetTrackAttenuation(u8 nEntry, u8 nTrack, f32 fVolume);
void           Emi_SetTrackPitchFactor(u8 nEntry, u8 nTrack, f32 fPitch);
void           Emi_CheckTemplate(TEmitter* pSound, u16 nSound);
void           Emi_TrackCallback(TEmitInst* pSource, u8 nTrack, EAudTrkCBReason reason);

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

// AudEngine.c
u8           Aud_InitOnce(u8 fps);
void         Aud_Pause(u8 on, u8 spinupDelay);
void         Aud_Mute(u8 globalMuted, u8 localMuted);
void         Aud_SetOutputmode(u8 mode);
void         Aud_SetSubmixAttn(u8 chan, f32 attn);
void         Aud_SetSubmixAll(u8 nchans, f32* attns);

// AudMic.c
u8           Aud_MicInitOnce(void);               // always 1
u8           Aud_MicInitSession(u8 nmics);        // always 1
void         Aud_MicExitSession(void);
void         Aud_MicSetRvbPreset(u8 micID, u8 presetID);
void         Aud_MicCycle(void);

// AudSession.c
void         Aud_EmiSetTrackStream(u8 instID, u8 trackID, u8 listID, u16 stmID, EStmPlayMode mode);
void         Aud_InitMovie(void);
void         Aud_ExitMovie(void);
void         Aud_StartMovie(void);
void         Aud_CycleMovie(void);
void         Aud_PlayBuiltInSound(u8 nSound);
u8           Aud_InitSession(u8 sessionID, u8 subsessID, u8 nLocalPlayers, u8 options);  // always 1
void         Aud_ExitSession(u8 subsessID);
void         Aud_SesTmplOvrTrackRvbMode(s16 tmplID, u8 trackID, u8 reverbOn);

// hlaudmic.c
u8           Mic_InitModule(void);
u8           Mic_InitSession(u8 sessID, u8 subsessID, u8 nMics);
void         Mic_ExitSession(void);
void         Mic_SetRvbPreset(u8 micID, u8 presetID);

// AudReverb.c
u8           Rvb_InitModule(void);
u8           Rvb_InitSession(u8 nSession, u8 nSubsession);
void         Rvb_ExitSession_Empty(void);
void         Rvb_Pause(u8 bPause);
void         Rvb_SetPreset_Empty(u8 presetID);
void         Rvb_Cycle_Empty(void);

// hlaudsession.c
u8           Ses_InitModule(void);
u8           Ses_Init(u8 sessionID, u8 subsessID, u8 nmics, int nUnused);
void         Ses_Exit(u8 subsessID);
void         Ses_Pause(u8 on, u8 spinupDelay);
void         Ses_TmplOvrTrackRvbMode(s16 tmplID, u8 trackID, u8 reverbOn);
u8*          Ses_GetStreamBuffer(u32 uSize, u8 playlistID);
void         Ses_FreeStreamBuffer_Empty(u8* pBuffer, u32 uSize, u8 playlistID);
u32          Ses_GetStreamBufferSize(u8 playlistID);
TStmPlayList* Ses_GetStreamPlayList(u8 playlistID);
TStmPlayListEntry* Ses_GetStreamFromPlayList(TStmPlayList* plist, u16 streamID, u32* psize);
// The sound data UStream.c loads (its 'SONO' chunks): where each header or sample block goes, and
// the step once it is in. restype is the chunk's id: bank 0 or 1.
void*        Ses_AllocBankHdr(u32 uSize, u32 restype);
void         Ses_ProcessArticulationData(u32 restype);
u32          Ses_AllocSampleAram(u32 uSize, u32 restype);                 // an ARAM address
void         Ses_ProcessSampleData(u32 restype);
TStmFileHdr* Ses_AllocStreamFileHdr(u32 uSize);                           // NULL: one is loaded already
void         Ses_ProcessStreamFileHdr(void);

extern AudStreamQueue gAudStreamReadQueue;
extern s32 gSesStreamFile;      // the stream file (hlaudsession.c opens "/AudioStm_GC.sab")
extern u8 gStmLastReadId;       // the last read id handed out (hlaudtrackstm.c)
extern TPerf* gpStmDmaTrack;    // the track whose blocks are on their way to ARAM

// hlaudtrack.c
u8   Trk_InitModule(void);
u8   Trk_InitSession(u8 sessID, u8 subsessID);      // always 1
void Trk_ExitSession(void);
void Trk_Cycle(void);
TPerf* Trk_AllocPerf(TEmitInst* pemit, TTrack* ptrk, f32 distAttn, u8 trkID);
TPerf* Trk_FreePerf(TPerf* pperf);                  // always NULL
void Trk_UpdatePerf(TEmitInst* pemit, TPerf* pperf, TTrack* ptrk, u8 trkID, u8 manualstart,
                    u8 manualstop, f32 distAttn);
void Trk_StopAllVoices(TPerf* pperf, ETrkStopMode mode);
void Trk_Step(TPerf* pperf, u8 step, u8 debounce);
void Trk_SelectVariation(TPerf* pperf, u8 var);
void Trk_SetVariationRange(TPerf* pperf, u8 rangeID);
void Trk_Check(TTrack* ptrk);
void Trk_VoiceEndCB(TVoice* pv, EVocEndReason reason);
f32  Mas_GetSubmix(u8 chan);

// hlaudtrackseq.c
u8   Seq_InitModule(void);                  // always 1
void Seq_Init(TPerf* pperf);
void Seq_Exit(TPerf* pperf);
void Seq_Start(TPerf* pperf);
void Seq_Stop(TPerf* pperf);
u8   Seq_Tick(TPerf* pperf);
void Seq_Step(TPerf* pperf, u8 step, u8 debounce);
void Seq_SetVariationRange(TPerf* pperf, u8 rangeID);
void Seq_Check(TTrack* ptrk);
u32  Aud_RandomBelow(u32 nRange);           // a random number below nRange

// hlaudtrackstm.c
u8   Stm_InitModule(void);                  // always 1
void Stm_Init(TPerf* pperf);
void Stm_Exit(TPerf* pperf);
void Stm_Start(TPerf* pperf);
void Stm_Stop(TPerf* pperf);
u8   Stm_Tick(TPerf* pperf);
void Stm_SetPlayList(TPerf* pperf, u8 playlistID);
void Stm_SetStream(TPerf* pperf, u16 streamID, EStmPlayMode mode);

// hlaudvoice.c
u8   Voc_InitModule(void);
u8   Voc_InitSession(void);
void Voc_ExitSession(void);
TVoice* Voc_Alloc(TVocAlloc* pvocalloc);
void Voc_Start(TVoice* pv, TVocMod* pmod, f32 initRateFactor, u8 velocity);
void Voc_StartStream(TVoice* pv, u32 uLen, u32 nRate, u8 bSlowRelease);
void Voc_Render(TVoice* pv, TVocMod* pmod);
void Voc_Pause(TVoice* pv, u8 on);
void Voc_Stop(TVoice* pv);          // let it fade out; its track is told when it has ended
void Voc_Delete(TVoice* pv);        // the same, but its track has done with it
void Voc_Cycle(void);
void Voc_PauseAll(u8 on, u8 spinupDelay);
u8   Voc_CheckStreamHalfDone(TVoice* pv, u32* puDoneHalf);

// hlaudemitterpool.c
u8   Aud_EmiInitOnce(void);         // always 1
u8   Aud_EmiInitSession(void);      // always 1
void Aud_EmiExitSession(void);
void Aud_EmiCycle(void);
u8   Aud_EmiAdd(s16 tmplID, s16 alias, EAudPosType type, EAudPosMode mode, FAudEmiTrkCB cb);
void Aud_EmiDel(u8 instID);
u8   Aud_EmiGetTrackStatus(u8 instID, u8 trackID);
void Aud_EmiSetTrackStatus(u8 instID, u8 trackID, u8 status);
void Aud_EmiSetAllTrackStatus(u8 instID, u8 trackStatus);
void Aud_EmiSetControllerInt(u8 instID, u8 ctrlID, s32 val);
void Aud_EmiSet3DPos(u8 instID, const f32* pos, f32* lastpos, u8 micID);
void Aud_EmiSetTrackVariation(u8 instID, u8 trackID, u8 varID);
void Aud_EmiSetTrackVarRange(u8 instID, u8 trackID, u8 rangeID);
void Aud_EmiSetTrackVarRangeTmpl(s16 tmplID, u8 trackID, u8 rangeID);
void Aud_EmiSetTrackStep(u8 instID, u8 trackID, u8 step, EAudStepMode mode);
void Aud_EmiSetTrackAttenuation(u8 instID, u8 trackID, f32 attn);
void Aud_EmiSetTrackPitchFactor(u8 instID, u8 trackID, f32 pitch);
// The same for every instance that shares an alias.
void Aud_EmiAliasSetTrackStatus(s16 alias, u8 trackID, u8 status);
void Aud_EmiAliasSet3DPos(s16 alias, f32* pos, f32* lastpos, u8 micID);
void Aud_EmiAliasSetTrackVarRange(s16 alias, u8 trackID, u8 rangeID);
void Aud_EmiAliasSetTrackStep(s16 alias, u8 trackID, u8 step, EAudStepMode mode);
void Aud_EmiAliasSetTrackAttenuation(s16 alias, u8 trackID, f32 attn);
void Aud_EmiTrkCB(u8 instID, u8 trkID, EAudTrkCBReason reason);

// hlaudmovie.c
u8   Mov_InitModule(void);
void Mov_Init(void);
void Mov_Exit(void);
void Mov_Start(void);
void Mov_Tick(void);
struct MovieSoundBlock;
void Mov_SendSoundBlock(struct MovieSoundBlock* pBlock);    // UStream.c: a DSPM / VAGM / XADP chunk

#endif
