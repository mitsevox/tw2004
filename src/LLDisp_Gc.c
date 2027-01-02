// LLDisp_Gc.c: the display. Sets up the video mode, GX and the image buffer shown on the TV, keeps the
// CPU in step with the GPU through a FIFO break point, and starts and ends each frame. Also stops or
// resets the console.

#include "engine.h"
#include "game.h"
#include "core/card.h"
#include "discerror.h"
#include "core/startup.h"
#include "pad.h"

#define DISP_NUM_TEX_CACHE_REGIONS 16
#define DISP_TEX_CACHE_REGION_SIZE 0x8000
#define DISP_GX_FIFO_SIZE 0x64000           // in bytes
#define DISP_YUV_BLACK 0x10801080           // two black pixels of an image buffer
#define DISP_CACHED_TO_UNCACHED 0x40000000  // from an address to the one that bypasses the CPU cache

static GXRenderModeObj gDispRenderMode;     // the video mode
static GXTexRegion gDispTexCacheRegions[DISP_NUM_TEX_CACHE_REGIONS];  // never given to GX
static volatile DispSync gDispSync;         // volatile: the GX and VI callbacks change it
static u8 gbDispDiscAndAudioStopped;
void* gDispImageBuffers[2];
struct GXFifoObj* gpGXFifo;
u32 gGXFifoPeak;
static u32 gDispDepthBits;                  // bits per pixel of the depth buffer; 24 in every mode
static void* gpDispGXFifoMemory;
static u32 gDispImageBufferSize;            // in bytes
u8  gbResetButtonPressed;
static u8 gbDispClearColor;                 // ending a frame clears its color too; never set
static u8 gbDispFrameStarted;               // a frame is started and not yet ended
s32 gDispFrameCount;

static void Displ_InitRenderMode(GXRenderModeObj* pMode);
static void Displ_InitImageBuffers(void);
static void Displ_InitGX(void);
static void Displ_ResetFrameSync(void);
static void Displ_EnableNextBreakPoint(void);
static void Displ_PostRetraceCallback(u32 nRetrace);
static void Displ_BreakPointCallback(void);
static void Displ_ClearAllImageBuffers(void);
static void Displ_SetGamma(f32* xGamContBrite);
static void Displ_ResetFifoPeak(void);

// Blacks the screen and resets the console with OSResetSystem's arguments, unless a memory card is
// busy. With bOnRelease, only once the reset button has been pressed and let go again.
void Displ_ResetConsole(u8 bOnRelease, s32 nReset, s32 nResetCode, u8 bForceMenu) {
    if (CARDGetResultCode(0) == CARD_RESULT_BUSY || CARDGetResultCode(1) == CARD_RESULT_BUSY) return;
    if (bOnRelease) {
        if (gbResetButtonPressed) {
            if (OSGetResetButtonState()) return;
        } else {
            gbResetButtonPressed = OSGetResetButtonState();
            return;
        }
    }
    Displ_WaitForBreakPoint();
    GXDrawDone();
    VISetPostRetraceCallback(NULL);
    VISetBlack(1);
    VIFlush();
    VIWaitForRetrace();
    VISetBlack(1);
    VIFlush();
    VIWaitForRetrace();
    PADRecalibrate(PAD_CHAN0_BIT);
    PADRecalibrate(PAD_CHAN1_BIT);
    PADRecalibrate(PAD_CHAN2_BIT);
    PADRecalibrate(PAD_CHAN3_BIT);
    OSResetSystem(nReset, nResetCode, bForceMenu);
}

// Picks the video mode: the interlaced mode for the console's TV format, 512 pixels wide with 16
// lines of overscan at the top and the bottom. Its one caller gives no pMode.
static void Displ_InitRenderMode(GXRenderModeObj* pMode) {
    if (pMode != NULL) {
        gDispRenderMode = *pMode;
        return;
    }
    switch (VIGetTvFormat()) {
    case VI_NTSC:
        gDispRenderMode = GXNtsc480IntDf;
        break;
    case VI_PAL:
        gDispRenderMode = GXPal528IntDf;
        break;
    case VI_MPAL:
        gDispRenderMode = GXMpal480IntDf;
        break;
    default:
        OSPanic("LLDisp_Gc.c", 250, "Displ_InitRenderMode: Invalid TV format\n");
        break;
    }
    gDispRenderMode.fbWidth = SCREEN_WIDTH;
    GXAdjustForOverscan(&gDispRenderMode, &gDispRenderMode, 0, 16);
}

// Takes the image buffer from the bottom of the arena (YUV, two bytes a pixel, rows rounded up to 16
// pixels), puts it in both of the buffer slots and gives it to the disc-error screens.
static void Displ_InitImageBuffers(void) {
    void* pArenaLo;
    int nSize;

    pArenaLo = OSGetArenaLo();
    OSGetArenaHi();
    nSize = (u16)((gDispRenderMode.fbWidth + 15) & ~15) * gDispRenderMode.xfbHeight * 2;
    gDispImageBuffers[0] = (void*)(((uptr)pArenaLo + 31) & ~31);
    gDispImageBuffers[1] = gDispImageBuffers[0];
    gDispSync.nFramesDrawn = 0;
    gDispSync.nFramesStarted = 0;
    gDispSync.nImageBuffer = 0;
    gDispImageBufferSize = nSize;
    OSSetArenaLo((void*)(((uptr)gDispImageBuffers[1] + nSize + 31) & ~31));
    DiscError_Init(gDispRenderMode.fbWidth, gDispRenderMode.xfbHeight, nSize);
    DiscError_SetFrameBuffer(gDispImageBuffers[0]);
}

// Starts GX: its FIFO from the arena, the viewport, the frame copy for the video mode, and the pixel
// format with a 24-bit depth buffer (the 16-bit one is for anti-aliased modes, which none of these is).
// The texture cache regions it fills in are not given to GX.
static void Displ_InitGX(void) {
    GXColor cClear = {0, 0, 0, 0};
    f32 xGammaValues[4] = {1.0f, 1.0f, 1.0f, 0.0f};
    void* pArenaLo;
    u32 i;

    pArenaLo = OSGetArenaLo();
    OSGetArenaHi();
    gpDispGXFifoMemory = (void*)(((uptr)pArenaLo + 31) & ~31);
    OSSetArenaLo((void*)(((uptr)gpDispGXFifoMemory + DISP_GX_FIFO_SIZE + 31) & ~31));
    gpGXFifo = GXInit(gpDispGXFifoMemory, DISP_GX_FIFO_SIZE);
    for (i = 0; i < DISP_NUM_TEX_CACHE_REGIONS; i++) {
        GXInitTexCacheRegion(&gDispTexCacheRegions[i], 0, i * DISP_TEX_CACHE_REGION_SIZE, GX_TEXCACHE_32K,
                             DISP_NUM_TEX_CACHE_REGIONS * DISP_TEX_CACHE_REGION_SIZE +
                                 i * DISP_TEX_CACHE_REGION_SIZE,
                             GX_TEXCACHE_32K);
    }
    GXSetViewport(0.0f, 0.0f, gDispRenderMode.fbWidth, gDispRenderMode.efbHeight, 0.0f, 1.0f);
    GXSetScissor(0, 0, gDispRenderMode.fbWidth, gDispRenderMode.efbHeight);
    GXSetDispCopySrc(0, 0, gDispRenderMode.fbWidth, gDispRenderMode.efbHeight);
    GXSetDispCopyDst(gDispRenderMode.fbWidth, gDispRenderMode.xfbHeight);
    GXSetDispCopyYScale((f32)gDispRenderMode.xfbHeight / (f32)gDispRenderMode.efbHeight);
    GXSetCopyFilter(gDispRenderMode.aa, gDispRenderMode.sample_pattern, 1, gDispRenderMode.vfilter);
    GXSetZMode(1, GX_LEQUAL, 1);
    GXSetColorUpdate(1);
    GXSetCopyClear(cClear, GX_MAX_Z24);
    GXSetNumChans(1);
    GXSetCullMode(GX_CULL_NONE);
    if (gDispRenderMode.aa) {
        GXSetDither(1);
        GXSetPixelFmt(GX_PF_RGB565_Z16, GX_ZC_LINEAR);
        gDispDepthBits = 16;
    } else {
        GXSetDither(1);
        GXSetPixelFmt(GX_PF_RGBA6_Z24, GX_ZC_NEAR);
        gDispDepthBits = 24;
    }
    GXCopyDisp(gDispImageBuffers[gDispSync.nImageBuffer], 1);
    Displ_SetGamma(xGammaValues);
}

// Resets the frame sync: no break points queued, no frame being drawn.
static void Displ_ResetFrameSync(void) {
    gDispSync.bBusy = 0;
    gDispSync.nPendingBreakPoints = 0;
    gDispSync.nNextBreakPoint = 0;
    gDispSync.nUnread = 0;
    gDispSync.bBreakPointHit = 0;
}

// Lets the GPU past the break point it stopped at, and ends the wait for it. The ring of queued break
// points is always empty: with one queued, the GPU would run to that one and the wait go on.
static void Displ_EnableNextBreakPoint(void) {
    void* pBreakPoint;

    if (gDispSync.nPendingBreakPoints) {
        pBreakPoint = gDispSync.apBreakPoints[gDispSync.nNextBreakPoint++];
        gDispSync.nPendingBreakPoints--;
        if (gDispSync.nNextBreakPoint == DISPSYNC_NUM_BREAK_POINTS) {
            gDispSync.nNextBreakPoint = 0;
        }
        GXEnableBreakPt(pBreakPoint);
        return;
    }
    GXDisableBreakPt();
    gDispSync.bBusy = 0;
}

// Called after each of the TV's retraces: once the GPU has reached the break point, the frame is drawn
// and the GPU is let past it.
static void Displ_PostRetraceCallback(u32 nRetrace) {
    if (gDispSync.bBreakPointHit) {
        gDispSync.nFramesDrawn++;
        Displ_EnableNextBreakPoint();
        gDispSync.bBreakPointHit = 0;
    }
}

// Called when the GPU reaches the break point.
static void Displ_BreakPointCallback(void) {
    gDispSync.bBreakPointHit = 1;
}

// Starts a frame (Displ_FrameEnd does nothing without it) and sets the viewport to the whole frame.
// The jittered viewport is never used: none of the video modes renders by field.
void Displ_FrameStart(void) {
    gbDispFrameStarted = 1;
    if (gDispRenderMode.field_rendering) {
        GXSetViewportJitter(0.0f, 0.0f, gDispRenderMode.fbWidth, gDispRenderMode.efbHeight, 0.0f, 1.0f,
                            ((gDispSync.nFramesStarted - gDispSync.nFramesDrawn) & 1) ^ VIGetNextField());
        gDispSync.nFramesStarted++;
    } else {
        GXSetViewport(0.0f, 0.0f, gDispRenderMode.fbWidth, gDispRenderMode.efbHeight, 0.0f, 1.0f);
    }
    GXInvalidateVtxCache();
}

// Ends the frame: waits for the last one to be drawn, sets a break point at the end of this one's
// commands and copies it into the image buffer. The copy clears the depth and alpha for the next
// frame; the color stays, as gbDispClearColor is never set.
void Displ_FrameEnd(void) {
    void* pRead;
    void* pWrite;

    if (Displ_IsBetweenFrameStartAndEnd()) {
        gbDispFrameStarted = 0;
        while (gDispSync.bBusy) {
        }
        GXSetDrawDone();
        GXFlush();
        GXGetFifoPtrs(GXGetCPUFifo(), &pRead, &pWrite);
        Displ_DisableInterrupts();
        gDispSync.bBusy = 1;
        GXEnableBreakPt(pWrite);
        Displ_RestoreInterrupts();
        PostFx_CopyScreenToBuffer();
        GXSetZMode(1, GX_LEQUAL, 1);
        GXSetAlphaUpdate(1);
        if (gbDispClearColor) {
            GXSetColorUpdate(1);
        } else {
            GXSetColorUpdate(0);
        }
        GXCopyDisp(gDispImageBuffers[gDispSync.nImageBuffer], 1);
        GXSetColorUpdate(1);
        GXSetAlphaUpdate(0);
        gDispFrameCount++;
    }
}

// Waits until the GPU has drawn the last frame ended.
void Displ_WaitForBreakPoint(void) {
    while (gDispSync.bBusy) {
    }
}

// Clears an image buffer to black, straight into memory and not through the CPU cache.
static void Displ_ClearImageBuffer(void* pImageBuffer) {
    u32* pPixels;
    u32 nWordsLeft;

    pPixels = (u32*)((uptr)pImageBuffer + DISP_CACHED_TO_UNCACHED);
    for (nWordsLeft = gDispImageBufferSize / 4; nWordsLeft != 0; nWordsLeft--) {
        *pPixels++ = DISP_YUV_BLACK;
    }
}

// Clears the image buffer to black, then copies the GPU's frame into it, twice as both slots hold the
// same buffer.
static void Displ_ClearAllImageBuffers(void) {
    Displ_ClearImageBuffer(gDispImageBuffers[0]);
    if (gDispImageBuffers[0] != gDispImageBuffers[1]) {
        Displ_ClearImageBuffer(gDispImageBuffers[1]);
    }
    GXCopyDisp(gDispImageBuffers[0], 1);
    GXCopyDisp(gDispImageBuffers[1], 1);
}

// Starts the display: the video mode, the image buffer, GX, the frame sync and its callbacks;
// then, a retrace later, clears the image buffer and turns the picture on. Returns 0.
s32 Displ_OpenOnce(void) {
    VIInit();
    Displ_InitRenderMode(NULL);
    Displ_InitImageBuffers();
    VIConfigure(&gDispRenderMode);
    Displ_InitGX();
    Displ_ResetFrameSync();
    VISetPostRetraceCallback(Displ_PostRetraceCallback);
    GXSetBreakPtCallback(Displ_BreakPointCallback);
    VISetNextFrameBuffer(gDispImageBuffers[0]);
    VIWaitForRetrace();
    if (gDispRenderMode.viTVmode & VI_NON_INTERLACE) {
        VIWaitForRetrace();
    }
    Displ_ClearAllImageBuffers();
    VISetBlack(0);
    VIFlush();
    Displ_ResetFifoPeak();
    return 0;
}

s32 Displ_CloseOnce(void) {
    return 0;
}

void Displ_WaitFrameEmpty(void) {
}

u8 Displ_IsBetweenFrameStartAndEnd(void) {
    return gbDispFrameStarted;
}

void Displ_EndFrameEmpty(void) {
}

// Sets the gamma frames are copied out with, from the average of the first three values: 1.0 below
// 1.7, 1.7 up to 2.2, else 2.2.
static void Displ_SetGamma(f32* xGamContBrite) {
    int nGamma;
    f32 fAverage;

    nGamma = GX_GM_1_0;
    fAverage = (xGamContBrite[2] + (xGamContBrite[0] + xGamContBrite[1])) / 3.0f;
    if (fAverage >= 1.7f && fAverage < 2.2f) {
        nGamma = GX_GM_1_7;
    } else if (fAverage >= 2.2f) {
        nGamma = GX_GM_2_2;
    }
    GXSetDispCopyGamma(nGamma);
}

s32 Displ_GetDepthBits(void) {
    return gDispDepthBits;
}

// Cancels every disc read and silences the audio streamed from the disc; Displ_IsDiscAndAudioStopped
// answers 1 after it.
void Displ_StopDiscAndAudio(void) {
    DVDCancelAll();
    AISetStreamVolLeft(0);
    AISetStreamVolRight(0);
    gbDispDiscAndAudioStopped = 1;
}

u8 Displ_IsDiscAndAudioStopped(void) {
    return gbDispDiscAndAudioStopped;
}

// Leaves one level of Displ_DisableInterrupts: interrupts come back on when the last level is left.
void Displ_RestoreInterrupts(void) {
    *gpInterruptsOffDepth -= 1;
    if (*gpInterruptsOffDepth == 0) {
        OSEnableInterrupts();
    }
}

// Turns interrupts off, counting the levels so that calls can nest.
void Displ_DisableInterrupts(void) {
    if (*gpInterruptsOffDepth == 0) {
        OSDisableInterrupts();
    }
    *gpInterruptsOffDepth += 1;
}

// Clears the most the command FIFO has held (GxUtil_UpdateFifoPeak raises it).
static void Displ_ResetFifoPeak(void) {
    gGXFifoPeak = 0;
}
