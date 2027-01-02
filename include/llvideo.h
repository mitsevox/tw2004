// llvideo.h: the movie player (LLVideo.c). A movie is a stream file whose MPG2 chunks hold, despite the tag,
// EA's MAD chunks (llpict.h), each in one or more pieces.

#ifndef LLVIDEO_H
#define LLVIDEO_H

#include "engine.h"
#include "ustream.h"
#include "llpict.h"

#define VIDEO_FRAME_RATE         33     // frames a second
#define VIDEO_QUEUE_SIZE         1024   // MPG2 chunks
#define VIDEO_NUM_PRELOAD_CHUNKS 16     // how many are queued before a movie starts
#define VIDEO_MAX_CHUNK_PIECES   32     // the most MPG2 chunks a MAD chunk can be in (not tested)

// An MPG2 chunk as UStream.c hands it to the movie player: still in the stream buffer, its tag replaced by a
// pointer to that buffer. It holds a MAD chunk or a piece of one.
typedef struct VideoChunk {
    CDBuf* pBuffer;                     // 0x00  the buffer it sits in (kept while it is queued)
    u32  uLength;                       // 0x04  header included
    u8   unk8[4];
    int  nSlot;                         // 0x0C  the slot of the movie it belongs to
    u8   unk10[4];
    u32  uSize;                         // 0x14  the data's size
    u8   unk18;
    u8   nMoreChunks;                   // 0x19  in the first piece: how many more chunks follow
    u8   unk1A[0x40 - 0x1A];
    u8   aData[4];                      // 0x40  the data (uSize bytes)
} VideoChunk;

// The chunks waiting to be decoded, a ring.
typedef struct VideoQueue {
    VideoChunk* apChunks[VIDEO_QUEUE_SIZE]; // 0x0000
    int   nHead;                        // 0x1000  where the next chunk goes
    int   nTail;                        // 0x1004  the oldest chunk
    int   nCount;                       // 0x1008  chunks queued
} VideoQueue;
LAYOUT_ASSERT(VideoQueue, 0x100C);

// A movie being played.
typedef struct Video {
    PictStream stream;                  // 0x000  the decoder and its current frame (LLPict_Gc.c)
    VideoQueue queue;                   // 0x008
    u8         unk1014[4];
    VideoChunk* pHeldChunk;             // 0x1018 a chunk given back when the movie stops; only ever
                                        //        set to NULL
    int        nSlot;                   // 0x101C its slot (VideoSlots), -1 when it has none
    u8         bRunning;                // 0x1020 set while the movie runs: chunks are queued
    u8         bPaused;                 // 0x1021 set: LLVideo_UpdateAll skips the movie (only ever
                                        //        cleared)
    u8         bEnded;                  // 0x1022 set when the movie has run out of frames
    u8         bStarved;                // 0x1023 the queue ran dry while reading
    LLPict     pict;                    // 0x1024 the picture the frames are copied into
    u64        nLastFrameTime;          // 0x1098 when the last frame was taken, or the movie started
                                        //        (the real-time counter)
    f32        fFrameTime;              // 0x10A0 seconds per frame: 1.0f / the frame rate
    int        nFrame;                  // 0x10A4 the last frame decoded, from 0; -1 before the first
    u8         bFirstFrameDecoded;      // 0x10A8 set once the first frame has been decoded
    u8         unk10A9[7];
} Video;
LAYOUT_ASSERT(Video, 0x10B0);

// The movies being played. LLVideo_PlayFile only uses slot 0.
#define VIDEO_NUM_SLOTS 8
typedef struct VideoSlots {
    Video* apVideos[VIDEO_NUM_SLOTS];   // 0x00  NULL: none
    int    nSavedAddMode;               // 0x20  the font's add mode from before the movie
    u8     unk24[4];
} VideoSlots;
LAYOUT_ASSERT(VideoSlots, 0x28);

// How LLVideo_DarkenScreen darkens the screen around a movie.
#define VIDEO_DARKEN_BEFORE 0x1     // before the movie: two frames, not one
#define VIDEO_DARKEN_FADE   0x2     // a fade to black first
#define VIDEO_DARKEN_AFTER  0x4     // after the movie (not tested)

// Play the movie file szPath; pfnStop(pVideo, nArg) nonzero stops it early. uFlags: VIDEO_DARKEN_FADE, or 0.
void LLVideo_PlayFile(const char* szPath, u8 (*pfnStop)(Video* pVideo, int nArg), int nArg, int uFlags);
void LLVideo_HandleChunk(VideoChunk* pChunk);   // UStream.c hands it each MPG2 chunk
void LLVideo_InitModule(void);

#endif
