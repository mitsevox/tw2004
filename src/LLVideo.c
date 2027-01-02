// LLVideo.c: the movie player: the intro, the credits, the golfers' bios and the other full-screen movies.
// The stream loader hands it the movie file's MPG2 chunks, which wait in a queue; put back together they are
// the MAD chunks, a frame each, that the decoder reads. LLPict_Gc.c makes each frame a picture to draw.

#include "ustream.h"
#include "llvideo.h"
#include "camera.h"
#include "core/audtrack.h"
#include "core/gameaudio.h"
#include "trax.h"

static VideoSlots gVideoSlots;                      // the movies being played
static VideoSlots* gpVideoSlots = &gVideoSlots;     // every use of them goes through it

static u8 gbVideoFrameWasOpen;  // a frame was started and not ended when the last movie began

static u8 LLVideo_UpdateStream(Video* pVideo, int* pnQueued);
static void LLVideo_PreloadQueue(Video* pVideo);
static void LLVideo_AddChunkBufferRef(VideoChunk* pChunk);
static void LLVideo_ReleaseChunkBufferRef(VideoChunk* pChunk);
static void LLVideo_ClearQueue(VideoQueue* pQueue);
static int LLVideo_AddToQueue(VideoQueue* pQueue, VideoChunk* pChunk);
static VideoChunk* LLVideo_RemoveFromQueue(VideoQueue* pQueue);
static int LLVideo_GetQueueCount(VideoQueue* pQueue);
static u8 LLVideo_IsQueueEmpty(VideoQueue* pQueue);
static Video* LLVideo_Create(void);
static void LLVideo_SetFrameRate(Video* pVideo, int nRate);
static void LLVideo_Destroy(Video* pVideo);
static Video* LLVideo_SetSlot(int nSlot, Video* pVideo);
static void LLVideo_Stop(Video* pVideo);
static void LLVideo_Start(Video* pVideo);
static void LLVideo_SetLastFrameTime(Video* pVideo);
static void LLVideo_UpdateAll(void);
static u8 LLVideo_IsFrameDue(Video* pVideo);
static void LLVideo_WaitBeforePlayback(void);
static void LLVideo_WaitAfterPlayback(void);
static void LLVideo_SetRenderState(void);
static void LLVideo_RestoreRenderState(void);
static int LLVideo_GetFrameNumber(Video* pVideo);
static u8 LLVideo_HasEnded(Video* pVideo);

// fake match: stands in for a function the original linker stripped. The file's constants start with 1.0f,
// before the three LLVideo_DarkenScreen uses first; its body is unknown.
static f32 LLVideo_StrippedFn(f32 x) {
    return x + 1.0f;
}

// Runs the stream loader once, which queues the movie's chunks it has read. pnQueued, if given, gets how many
// are queued now. 0 once the stream has nothing left to do: its file is read and no buffer is still in use.
static u8 LLVideo_UpdateStream(Video* pVideo, int* pnQueued) {
    u8 bBusy = Stream_Progress();
    if (pnQueued != NULL) {
        *pnQueued = LLVideo_GetQueueCount(&pVideo->queue);
    }
    return bBusy;
}

// Before a movie starts: runs the stream loader until enough chunks are queued. It waits forever for a movie
// with fewer.
static void LLVideo_PreloadQueue(Video* pVideo) {
    int nQueued;
    do {
        LLVideo_UpdateStream(pVideo, &nQueued);
    } while (nQueued < VIDEO_NUM_PRELOAD_CHUNKS);
}

// Keeps the stream buffer a chunk is in from being read into again while the chunk is queued.
static void LLVideo_AddChunkBufferRef(VideoChunk* pChunk) {
    UStream_AddBufferRef(&pChunk->pBuffer);
}

// Lets go of a chunk, and so of its stream buffer.
static void LLVideo_ReleaseChunkBufferRef(VideoChunk* pChunk) {
    UStream_ReleaseBufferRef(&pChunk->pBuffer);
}

static void LLVideo_ClearQueue(VideoQueue* pQueue) {
    s32 i;
    pQueue->nHead = 0;
    pQueue->nTail = 0;
    pQueue->nCount = 0;
    for (i = 0; i < VIDEO_QUEUE_SIZE; i++) {
        pQueue->apChunks[i] = NULL;
    }
}

// Queues a chunk and keeps its stream buffer; returns the index it went in at. Nothing tests for a full
// queue.
static int LLVideo_AddToQueue(VideoQueue* pQueue, VideoChunk* pChunk) {
    int nIndex = pQueue->nHead;
    pQueue->nHead++;
    if (pQueue->nHead == VIDEO_QUEUE_SIZE) {
        pQueue->nHead = 0;
    }
    pQueue->nCount++;
    pQueue->apChunks[nIndex] = pChunk;
    LLVideo_AddChunkBufferRef(pChunk);
    return nIndex;
}

// Takes the oldest chunk off the queue, NULL when it is empty. Its stream buffer is still kept.
static VideoChunk* LLVideo_RemoveFromQueue(VideoQueue* pQueue) {
    VideoChunk* pChunk;
    if (pQueue->nCount == 0) return NULL;
    pChunk = pQueue->apChunks[pQueue->nTail];
    pQueue->nTail++;
    if (pQueue->nTail == VIDEO_QUEUE_SIZE) {
        pQueue->nTail = 0;
    }
    pQueue->nCount--;
    return pChunk;
}

// Gives the decoder the movie's next MAD chunk: puts its pieces, one or more MPG2 chunks, together in a new
// block, which the decoder frees. When the queue runs out first, the pieces taken are dropped, the movie is
// marked starved and it returns NULL.
static MadChunk* LLVideo_ReadNextMadChunk(void* pArg) {
    Video* pVideo = pArg;
    VideoChunk* apChunks[VIDEO_MAX_CHUNK_PIECES];
    u8* pData;
    int i;
    u8* pDst;
    int nSize;
    int nChunks;
    int j;

    apChunks[0] = LLVideo_RemoveFromQueue(&pVideo->queue);
    if (apChunks[0] == NULL) {
        pVideo->bStarved = 1;
        return NULL;
    }
    nSize = apChunks[0]->uSize;
    nChunks = apChunks[0]->nMoreChunks + 1;
    for (i = 1; i < nChunks; i++) {
        apChunks[i] = LLVideo_RemoveFromQueue(&pVideo->queue);
        if (apChunks[i] == NULL) {
            pVideo->bStarved = 1;
            for (j = 0; j < i; j++) {
                LLVideo_ReleaseChunkBufferRef(apChunks[j]);
            }
            return NULL;
        }
        nSize += apChunks[i]->uSize;
    }
    pData = Circular_MemAllocFunc(nSize, MEMTYPE_HIGH, 32, "LLVideo.c", 964);
    pDst = pData;
    for (i = 0; i < nChunks; i++) {
        memcpy(pDst, apChunks[i]->aData, apChunks[i]->uSize);
        pDst += apChunks[i]->uSize;
        LLVideo_ReleaseChunkBufferRef(apChunks[i]);
    }
    return (MadChunk*)pData;
}

// Darkens the screen before and after a movie: draws a half transparent black quad over all of it, for two
// frames before a movie and one after. With VIDEO_DARKEN_FADE it first fades to black over 30 frames.
static void LLVideo_DarkenScreen(int uFlags) {
    f32 aCorners[8];
    f32 vColor[4];
    int bFade;
    int bBefore;
    int i;
    int nFrames;

    bFade = uFlags & VIDEO_DARKEN_FADE;
    vColor[0] = 0.0f;
    vColor[1] = 0.0f;
    vColor[2] = 0.0f;
    vColor[3] = bFade ? 0.1f : 0.5f;
    PR_vSetCurrentColor(vColor);
    PR_vFillVerticesWith2DRect(aCorners, NULL, 0.0f, 0.0f, 1.0f, 1.0f);
    RenderView_SetViewport(0.0f, 0.0f, 1.0f, 1.0f);
    DL_vWaitForEndOfDrawing();
    if (bFade) {
        nFrames = 30;
    } else {
        nFrames = (uFlags & VIDEO_DARKEN_BEFORE) ? 2 : 1;
    }
    bBefore = uFlags & VIDEO_DARKEN_BEFORE;
    for (i = 0; i < nFrames; i++) {
        if (bFade && i >= nFrames - 2) {
            vColor[3] = 0.5f;
            PR_vSetCurrentColor(vColor);
        }
        RenderView_FrameStart_Empty();
        Displ_FrameStart();
        RC_ApplyRenderCtxToRenderState(RC_spGetCurrentRenderCtx());
        if (bBefore) {
            RenderState_SetScissor(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
        } else {
            RenderState_SetScissor(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
        }
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
        PR_vSetCurrentUsage(PR_USAGE_2D);
        RenderState_SetDrawFlags(DS_DRAW_BLENDED);
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
        RenderState_Flush();
        PR_vAddPrimsToDisplayList(PR_RECTANGLES, aCorners, NULL, NULL, 2);
        Input_vUpdate();
        Displ_FrameEnd();
        DL_vWaitForEndOfDrawing();
        if (!bBefore) {
            Displ_WaitFrameEmpty();
        }
        if (bBefore) {
            Displ_EndFrameEmpty();
        }
        LLObj_EndFrame_Empty();
    }
    if (bFade) {
        LLVideo_DarkenScreen(bBefore);
    }
}

// At boot: no movie is playing.
void LLVideo_InitModule(void) {
    s32 i;
    for (i = 0; i < VIDEO_NUM_SLOTS; i++) {
        gpVideoSlots->apVideos[i] = NULL;
    }
}

// Makes a movie, with its picture and decoder; it is in no slot and not running yet.
static Video* LLVideo_Create(void) {
    Video* pVideo = Circular_MemAllocFunc(sizeof(Video), MEMTYPE_LOW, 64, "LLVideo.c", 1473);
    Pict_OpenMovie(&pVideo->pict, &pVideo->stream, LLVideo_ReadNextMadChunk, pVideo);
    pVideo->nSlot = -1;
    pVideo->bRunning = 0;
    pVideo->bFirstFrameDecoded = 0;
    LLVideo_SetFrameRate(pVideo, VIDEO_FRAME_RATE);
    return pVideo;
}

// Sets how many frames a second the movie shows. The rate the movie file gives is not used.
static void LLVideo_SetFrameRate(Video* pVideo, int nRate) {
    pVideo->fFrameTime = 1.0f / nRate;
}

// Frees a movie, with its picture and decoder, and empties its slot.
static void LLVideo_Destroy(Video* pVideo) {
    if (pVideo->nSlot != -1) {
        LLVideo_SetSlot(pVideo->nSlot, NULL);
    }
    Pict_CloseMovie(&pVideo->pict, &pVideo->stream);
    Circular_MemFreeFunc(pVideo);
}

// Puts a movie, or NULL, in a slot, where its chunks find it, and returns the one that was there, which now
// has none.
static Video* LLVideo_SetSlot(int nSlot, Video* pVideo) {
    Video* pOld = gpVideoSlots->apVideos[nSlot];
    if (pOld != NULL) {
        pOld->nSlot = -1;
    }
    gpVideoSlots->apVideos[nSlot] = pVideo;
    if (pVideo != NULL) {
        pVideo->nSlot = nSlot;
    }
    return pOld;
}

// The stream loader hands over an MPG2 chunk: it is queued if its movie is running, else dropped. The
// loader's own hold on the chunk's buffer ends here.
void LLVideo_HandleChunk(VideoChunk* pChunk) {
    Video* pVideo = gpVideoSlots->apVideos[pChunk->nSlot];
    if (pVideo != NULL && pVideo->bRunning) {
        LLVideo_AddToQueue(&pVideo->queue, pChunk);
    }
    LLVideo_ReleaseChunkBufferRef(pChunk);
}

// Stops a movie, if it is running: ends its sound and drops every chunk still queued.
static void LLVideo_Stop(Video* pVideo) {
    if (pVideo->bRunning) {
        Aud_ExitMovie();
        pVideo->bRunning = 0;
        if (pVideo->pHeldChunk != NULL) {
            LLVideo_ReleaseChunkBufferRef(pVideo->pHeldChunk);
            pVideo->pHeldChunk = NULL;
        }
        while (!LLVideo_IsQueueEmpty(&pVideo->queue)) {
            LLVideo_ReleaseChunkBufferRef(LLVideo_RemoveFromQueue(&pVideo->queue));
        }
    }
}

// Starts a movie once the music and, outside the front end, the commentary have stopped: sets up its sound,
// empties the queue and reads ahead. Its first frame is not decoded yet.
static void LLVideo_Start(Video* pVideo) {
    do {
        Gaud_Cycle();
    } while (Gaud_GetStreamingStatus());
    Aud_InitMovie();
    LLVideo_ClearQueue(&pVideo->queue);
    pVideo->pHeldChunk = NULL;
    pVideo->bRunning = 1;
    pVideo->bPaused = 0;
    pVideo->nFrame = -1;
    pVideo->bEnded = 0;
    pVideo->bStarved = 0;
    Pict_StartMovie_Empty(&pVideo->pict, &pVideo->stream);
    LLVideo_SetLastFrameTime(pVideo);
    LLVideo_PreloadQueue(pVideo);
}

// The movie's next frame is timed from now.
static void LLVideo_SetLastFrameTime(Video* pVideo) {
    pVideo->nLastFrameTime = TI_sReadCounter(TI_COUNTER_REALTIME);
}

// Decodes the next frame of each running movie that is due one into its picture. The first frame gives the
// picture its size and starts the movie's sound. A movie ends when its queue has run out, which is how the
// end of its file shows: the decoder's own test for the end always answers no.
static void LLVideo_UpdateAll(void) {
    Video* pVideo;
    s32 i;
    Aud_CycleMovie();
    for (i = 0; i < VIDEO_NUM_SLOTS; i++) {
        pVideo = gpVideoSlots->apVideos[i];
        if (pVideo != NULL && pVideo->bRunning && !pVideo->bPaused && LLVideo_IsFrameDue(pVideo)) {
            LLVideo_SetLastFrameTime(pVideo);
            if (pVideo->bStarved || Pict_IsMovieAtEnd(&pVideo->pict, &pVideo->stream)) {
                pVideo->bEnded = 1;
                LLVideo_Stop(pVideo);
            } else if (Pict_DecodeNextMovieFrame(&pVideo->pict, &pVideo->stream)) {
                pVideo->nFrame++;
                if (!pVideo->bFirstFrameDecoded) {
                    Pict_SizeToMovie(&pVideo->pict, &pVideo->stream);
                    pVideo->bFirstFrameDecoded = 1;
                    Pict_FirstMovieFrame_Empty(&pVideo->pict, &pVideo->stream, 0);
                    Aud_StartMovie();
                }
                Pict_CopyMovieFrame(&pVideo->pict, &pVideo->stream);
            }
        }
    }
}

// Whether a frame's time has passed since the movie's last one.
static u8 LLVideo_IsFrameDue(Video* pVideo) {
    if (TI_fConvertTimeDifToSeconds(TI_sReadCounter(TI_COUNTER_REALTIME), pVideo->nLastFrameTime)
        < pVideo->fFrameTime) {
        return 0;
    }
    return 1;
}

// The first step of playing a movie; does nothing, as the wait it calls is empty.
static void LLVideo_WaitBeforePlayback(void) {
    Displ_WaitFrameEmpty();
}

// The last step of playing a movie; does nothing either.
static void LLVideo_WaitAfterPlayback(void) {
    Displ_WaitFrameEmpty();
}

// Sets the renderer up for a movie: textured draws over the whole screen with no depth test, in the default
// color. Strings would be drawn at once, in gray; the font's add mode is saved.
static void LLVideo_SetRenderState(void) {
    DL_vWaitForEndOfDrawing();
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, 0, DS_WRITE_COLOR,
                                 RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED);
    DS_vEnableZBufferUpdate(0);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetScissor(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    RenderView_SetScreenSize(SCREEN_WIDTH, SCREEN_HEIGHT, 1.0f, 1.0f);
    RenderView_SetViewport(0.0f, 0.0f, 1.0f, 1.0f);
    PR_vSetCurrentColor(NULL);
    gpVideoSlots->nSavedAddMode = FO_eGetCurrentAddMode();
    FO_vSetCurrentAddMode(FO_ADD_AT_ONCE);
    FO_SetScreenScale(1.0f, 1.0f);
    FO_vSetCurrentColor(FO_COLOR_GRAY);
}

// After a movie, in a frame of its own: puts the font's add mode back and turns depth writes and the depth
// test back on.
static void LLVideo_RestoreRenderState(void) {
    DL_vWaitForEndOfDrawing();
    Displ_FrameStart();
    FO_SetScreenScale(1.0f, 1.0f);
    FO_vSetCurrentAddMode(gpVideoSlots->nSavedAddMode);
    DS_vEnableZBufferUpdate(1);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderView_SetScreenSize(SCREEN_WIDTH, SCREEN_HEIGHT, 1.0f, 1.0f);
    RenderView_SetViewport(0.0f, 0.0f, 1.0f, 1.0f);
    RenderState_Flush();
    Displ_FrameEnd();
    LLObj_EndFrame_Empty();
    DL_vWaitForEndOfDrawing();
}

// Plays a movie from start to end: each new frame is drawn over the whole screen, VIDEO_FRAME_RATE a second
// at most. pfnStop(pVideo, nArg), if given, is asked each turn whether to stop early. Once the movie has
// ended or been stopped, it goes on until the stream loader is done, then fades to black.
static void LLVideo_RunPlayback(Video* pVideo, u8 (*pfnStop)(Video* pVideo, int nArg), int nArg) {
    f32 aCorners[8];
    f32 aUVs[8];
    u64 nFrameTime;
    u8 bFirstDraw;
    u8 bDone;
    int nLastFrame;

    LLVideo_WaitBeforePlayback();
    LLVideo_SetRenderState();
    LLVideo_Start(pVideo);
    nFrameTime = TI_sReadCounter(TI_COUNTER_REALTIME);
    nLastFrame = -1;
    bFirstDraw = 1;
    bDone = 0;
    do {
        if (!LLVideo_UpdateStream(pVideo, NULL)) {
            bDone = 1;
        } else {
            LLVideo_UpdateAll();
            if (pfnStop != NULL && pfnStop(pVideo, nArg)) {
                Stream_StopLoading();
                LLVideo_Stop(pVideo);
            }
            if (LLVideo_HasEnded(pVideo)) {
                Stream_StopLoading();
                LLVideo_Stop(pVideo);
            }
            if (nLastFrame == LLVideo_GetFrameNumber(pVideo)) {
                continue;
            }
            nLastFrame = LLVideo_GetFrameNumber(pVideo);
            Displ_FrameStart();
            RenderView_FrameStart_Empty();
            RenderState_SetScissor(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
            RenderState_Flush();
            if (bFirstDraw) {
                PR_vFillVerticesWith2DRect(aCorners, NULL, 0.0f, 0.0f, 1.0f, 1.0f);
                RenderView_MakePictUV(aUVs, &pVideo->pict);
                bFirstDraw = 0;
            }
        }
        RenderState_SetPicture(&pVideo->pict);
        RenderState_Flush();
        PR_vAddPrimsToDisplayList(PR_RECTANGLES, aCorners, NULL, aUVs, 2);
        while (TI_fConvertTimeDifToSeconds(TI_sReadCounter(TI_COUNTER_REALTIME), nFrameTime)
               < 1.0f / VIDEO_FRAME_RATE) {
        }
        Displ_FrameEnd();
        VIWaitForRetrace();
        nFrameTime = TI_sReadCounter(TI_COUNTER_REALTIME);
        LLObj_EndFrame_Empty();
        DL_vWaitForEndOfDrawing();
    } while (!bDone);
    LLVideo_Stop(pVideo);
    LLVideo_DarkenScreen(VIDEO_DARKEN_FADE | VIDEO_DARKEN_AFTER);
    LLVideo_RestoreRenderState();
    LLVideo_WaitAfterPlayback();
}

// Plays the movie file szPath full screen until it ends or pfnStop(pVideo, nArg), if given, says so.
// uFlags is VIDEO_DARKEN_FADE to fade the screen out first, or 0.
void LLVideo_PlayFile(const char* szPath, u8 (*pfnStop)(Video* pVideo, int nArg), int nArg, int uFlags) {
    int nStream;
    Video* pVideo;

    gbVideoFrameWasOpen = Displ_IsBetweenFrameStartAndEnd();
    if (gbVideoFrameWasOpen) {
        Displ_FrameEnd();
    }
    UI_EATraxShowSong(0, 0);
    LLVideo_DarkenScreen(uFlags | VIDEO_DARKEN_BEFORE);
    nStream = Stream_OpenStreamFile(szPath);
    if (nStream != -1) {
        UStream_SetAutoRead(1);
        pVideo = LLVideo_Create();
        LLVideo_SetSlot(0, pVideo);
        LLVideo_RunPlayback(pVideo, pfnStop, nArg);
        UStream_SetAutoRead(0);
        LLVideo_Destroy(pVideo);
        Stream_CloseStreamFile(nStream);
    }
}

static int LLVideo_GetQueueCount(VideoQueue* pQueue) {
    return pQueue->nCount;
}

static u8 LLVideo_IsQueueEmpty(VideoQueue* pQueue) {
    return pQueue->nCount == 0;
}

// The number of the last frame decoded, from 0; -1 before the first.
static int LLVideo_GetFrameNumber(Video* pVideo) {
    return pVideo->nFrame;
}

// Whether the movie ran out of frames (not when it was stopped early).
static u8 LLVideo_HasEnded(Video* pVideo) {
    return pVideo->bEnded;
}

// Limits drawing to a rectangle, in pixels; its right and bottom edges are inside it.
void RenderState_SetScissor(int nLeft, int nTop, int nRight, int nBottom) {
    gRenderState.nScissorLeft = nLeft;
    gRenderState.nScissorTop = nTop;
    gRenderState.nScissorRight = nRight;
    gRenderState.nScissorBottom = nBottom;
    gRenderState.uChanged |= DS_CHANGED_SCISSOR;
}

// Textures the next draw with a picture: a movie's frame or a menu picture.
void RenderState_SetPicture(LLPict* pPict) {
    gRenderState.pPicture = pPict;
    gRenderState.uFlags |= DS_TEXTURE_PICTURE;
}

// Fills the texture coordinates of a rectangle's two corners, four floats each, so that it shows all of
// pPict (PR_vFillVerticesWith2DRect fills the corners).
void RenderView_MakePictUV(f32* pUV, LLPict* pPict) {
    pUV[0] = 0.0f;
    pUV[1] = 0.0f;
    pUV[2] = 0.0f;
    pUV[3] = 1.0f;
    pUV[4] = pPict->fMaxU;
    pUV[5] = pPict->fMaxV;
    pUV[6] = 0.0f;
    pUV[7] = 1.0f;
}

// Sets the color the next strings are drawn in: an index into the font's colors, or FO_COLOR_CUSTOM for the
// one FO_vSetCurrentColorRGB set.
void FO_vSetCurrentColor(FO_EColors eColorID_p) {
    FO_SFontPacket* spCurPacket;
    spCurPacket = FO_spGetCurrentPacket();
    spCurPacket->nColor = eColorID_p;
}
