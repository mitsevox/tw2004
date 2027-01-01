// LLDisp_Gc.c: the display. Sets up the video mode and the image buffer (both buffer slots share
// one), keeps the CPU in step with the GPU through FIFO break points, sets the viewport and copies
// each finished frame out.

#include "engine.h"
#include "game.h"
#include "core/card.h"
#include "discerror.h"
#include "core/startup.h"
#include "pad.h"

GXRenderModeObj lbl_801A2464;          // the video mode
GXTexRegion lbl_801A2364[16];          // the texture cache, in 32 KB regions
volatile DispSync gDispSync;          // volatile: the GX and VI callbacks change it
u8  lbl_80281BAC;                      // set once Displ_StopDiscAndAudio has stopped the disc and the audio
void* gDispImageBuffers[2];
struct GXFifoObj* gpGXFifo;
u32 gGXFifoPeak;
u32 lbl_80281B98;                      // bits per pixel of the frame: 16 or 24
void* lbl_80281B94;                    // GX's command FIFO memory
u32 lbl_80281B90;                      // one image buffer's size in bytes
u8  gbResetButtonPressed;
u8  lbl_80281B8D;                      // copy the frame's colour, not only its alpha
u8  lbl_80281B8C;                      // cleared when a frame ends, set when the viewport is set
s32 gDispFrameCount;

static void fn_80006A98(void);
static void fn_80006B4C(void);
static void fn_800073A8(void);

static void fn_800067E4(GXRenderModeObj* pMode);
static void fn_80006DD0(void);
static void fn_80006DF4(void);
static void fn_80006E78(u32 nRetrace);
static void fn_80006EC8(void);
static void fn_80007160(void);
static void fn_80007264(f32* pGamma);

// Resets the console with OSResetSystem's arguments, unless a memory card is busy. With
// bOnRelease, only once the reset button has been pressed and let go again.
void Displ_ResetConsole(u8 bOnRelease, s32 nReset, s32 nCode, u8 bMenu) {
    if (CARDGetResultCode(0) == -1 || CARDGetResultCode(1) == -1) return;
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
    OSResetSystem(nReset, nCode, bMenu);
}

// Picks the video mode: pMode if given, else the interlaced mode for the console's TV format,
// 512 pixels wide with 16 lines of overscan.
static void fn_800067E4(GXRenderModeObj* pMode) {
    if (pMode != NULL) {
        lbl_801A2464 = *pMode;
        return;
    }
    switch (VIGetTvFormat()) {
    case 0:
        lbl_801A2464 = GXNtsc480IntDf;
        break;
    case 1:
        lbl_801A2464 = GXPal528IntDf;
        break;
    case 2:
        lbl_801A2464 = GXMpal480IntDf;
        break;
    default:
        OSPanic("LLDisp_Gc.c", 250, "Displ_InitRenderMode: Invalid TV format\n");
        break;
    }
    lbl_801A2464.fbWidth = SCREEN_WIDTH;
    GXAdjustForOverscan(&lbl_801A2464, &lbl_801A2464, 0, 16);
}

// Takes the image buffer from the bottom of the arena (both buffer slots share it: YUV, two bytes a
// pixel, rows rounded up to 16 pixels) and gives it to the disc-error screens.
static void fn_80006A98(void) {
    void* pLo;
    u32 uSize;
    u32 uArg;

    pLo = OSGetArenaLo();
    OSGetArenaHi();
    uSize = (u16)((lbl_801A2464.fbWidth + 15) & ~15) * lbl_801A2464.xfbHeight * 2;
    gDispImageBuffers[0] = (void*)(((uptr)pLo + 31) & ~31);
    gDispImageBuffers[1] = gDispImageBuffers[0];
    gDispSync.nFramesDrawn = 0;
    gDispSync.nFramesStarted = 0;
    gDispSync.nBuf = 0;
    // fake match: uArg, a copy of uSize for the call, gives EA's mr r30 after the size's store
    uArg = lbl_80281B90 = uSize;
    OSSetArenaLo((void*)(((uptr)gDispImageBuffers[1] + uSize + 31) & ~31));
    DiscError_Init(lbl_801A2464.fbWidth, lbl_801A2464.xfbHeight, uArg);
    DiscError_SetFrameBuffer(gDispImageBuffers[0]);
}

// Starts GX: its FIFO from the arena, sixteen 32 KB texture cache regions, the viewport, the frame
// copy for the video mode, and the pixel format (16 bits with anti-aliasing, else 24).
static void fn_80006B4C(void) {
    GXColor cClear = {0, 0, 0, 0};
    f32 aGamma[4] = {1.0f, 1.0f, 1.0f, 0.0f};
    void* pLo;
    u32 i;

    pLo = OSGetArenaLo();
    OSGetArenaHi();
    lbl_80281B94 = (void*)(((uptr)pLo + 31) & ~31);
    OSSetArenaLo((void*)(((uptr)lbl_80281B94 + 0x64000 + 31) & ~31));
    gpGXFifo = GXInit(lbl_80281B94, 0x64000);
    for (i = 0; i < 16; i++) {
        GXInitTexCacheRegion(&lbl_801A2364[i], 0, i * 0x8000, 0, 0x80000 + i * 0x8000, 0);
    }
    GXSetViewport(0.0f, 0.0f, lbl_801A2464.fbWidth, lbl_801A2464.efbHeight, 0.0f, 1.0f);
    GXSetScissor(0, 0, lbl_801A2464.fbWidth, lbl_801A2464.efbHeight);
    GXSetDispCopySrc(0, 0, lbl_801A2464.fbWidth, lbl_801A2464.efbHeight);
    GXSetDispCopyDst(lbl_801A2464.fbWidth, lbl_801A2464.xfbHeight);
    GXSetDispCopyYScale((f32)lbl_801A2464.xfbHeight / (f32)lbl_801A2464.efbHeight);
    GXSetCopyFilter(lbl_801A2464.aa, lbl_801A2464.sample_pattern, 1, lbl_801A2464.vfilter);
    GXSetZMode(1, 3, 1);
    GXSetColorUpdate(1);
    GXSetCopyClear(cClear, 0xFFFFFF);
    GXSetNumChans(1);
    GXSetCullMode(0);
    if (lbl_801A2464.aa) {
        GXSetDither(1);
        GXSetPixelFmt(2, 0);
        lbl_80281B98 = 16;
    } else {
        GXSetDither(1);
        GXSetPixelFmt(1, 1);
        lbl_80281B98 = 24;
    }
    GXCopyDisp(gDispImageBuffers[gDispSync.nBuf], 1);
    fn_80007264(aGamma);
}

// Clears the frame sync: no break points queued, the GPU not waited on.
static void fn_80006DD0(void) {
    gDispSync.bBusy = 0;
    gDispSync.nPending = 0;
    gDispSync.nNext = 0;
    gDispSync.nUnread = 0;
    gDispSync.bBreak = 0;
}

// Moves the GPU on to the next queued break point, or lets it run and ends the wait.
static void fn_80006DF4(void) {
    void* pBreak;

    if (gDispSync.nPending) {
        pBreak = gDispSync.aBreakPt[gDispSync.nNext++];
        gDispSync.nPending--;
        if (gDispSync.nNext == 3) {
            gDispSync.nNext = 0;
        }
        GXEnableBreakPt(pBreak);
        return;
    }
    GXDisableBreakPt();
    gDispSync.bBusy = 0;
}

// VI's post-retrace callback: after a break point was hit, move on to the next one.
static void fn_80006E78(u32 nRetrace) {        // nRetrace: VI's retrace count, unused
    if (gDispSync.bBreak) {
        gDispSync.nFramesDrawn++;
        fn_80006DF4();
        gDispSync.bBreak = 0;
    }
}

// GX's break-point callback.
static void fn_80006EC8(void) {
    gDispSync.bBreak = 1;
}

// Starts a frame (the flag Displ_FrameEnd checks) and sets the viewport to the whole frame, jittered
// for the field in field rendering.
void Displ_FrameStart(void) {
    lbl_80281B8C = 1;
    if (lbl_801A2464.field_rendering) {
        GXSetViewportJitter(0.0f, 0.0f, lbl_801A2464.fbWidth, lbl_801A2464.efbHeight, 0.0f, 1.0f,
                            ((gDispSync.nFramesStarted - gDispSync.nFramesDrawn) & 1) ^ VIGetNextField());
        gDispSync.nFramesStarted++;
    } else {
        GXSetViewport(0.0f, 0.0f, lbl_801A2464.fbWidth, lbl_801A2464.efbHeight, 0.0f, 1.0f);
    }
    GXInvalidateVtxCache();
}

// Ends the frame: waits for the last one to be drawn, sets a break point at the end of this one's
// commands and copies the frame into the current image buffer.
void Displ_FrameEnd(void) {
    void* pRead;
    void* pWrite;

    if (fn_80007258()) {
        lbl_80281B8C = 0;
        while (gDispSync.bBusy) {
        }
        GXSetDrawDone();
        GXFlush();
        GXGetFifoPtrs(GXGetCPUFifo(), &pRead, &pWrite);
        Displ_DisableInterrupts();
        gDispSync.bBusy = 1;
        GXEnableBreakPt(pWrite);
        Displ_RestoreInterrupts();
        PostFx_CopyScreen();
        GXSetZMode(1, 3, 1);
        GXSetAlphaUpdate(1);
        if (lbl_80281B8D) {
            GXSetColorUpdate(1);
        } else {
            GXSetColorUpdate(0);
        }
        GXCopyDisp(gDispImageBuffers[gDispSync.nBuf], 1);
        GXSetColorUpdate(1);
        GXSetAlphaUpdate(0);
        gDispFrameCount++;
    }
}

// Waits until the GPU has drawn up to the last break point.
void Displ_WaitForBreakPoint(void) {
    while (gDispSync.bBusy) {
    }
}

// Clears an image buffer to black (YUV 16, 128), through its uncached address.
static void fn_800070F4(void* pBuf) {
    u32* p;
    u32 n;

    p = (u32*)((uptr)pBuf + 0x40000000);
    for (n = lbl_80281B90 / 4; n != 0; n--) {
        *p++ = 0x10801080;
    }
}

// Clears both image buffers to black, then copies the frame (EFB) into each.
static void fn_80007160(void) {
    fn_800070F4(gDispImageBuffers[0]);
    if (gDispImageBuffers[0] != gDispImageBuffers[1]) {
        fn_800070F4(gDispImageBuffers[1]);
    }
    GXCopyDisp(gDispImageBuffers[0], 1);
    GXCopyDisp(gDispImageBuffers[1], 1);
}

// Starts the display: the video mode, the image buffer, GX, the frame sync and its callbacks;
// then, a retrace later (two for some TV modes), clears the image buffers and turns the picture on.
s32 Displ_OpenOnce(void) {
    VIInit();
    fn_800067E4(NULL);
    fn_80006A98();
    VIConfigure(&lbl_801A2464);
    fn_80006B4C();
    fn_80006DD0();
    VISetPostRetraceCallback(fn_80006E78);
    GXSetBreakPtCallback(fn_80006EC8);
    VISetNextFrameBuffer(gDispImageBuffers[0]);
    VIWaitForRetrace();
    if (lbl_801A2464.viTVmode & 1) {
        VIWaitForRetrace();
    }
    fn_80007160();
    VISetBlack(0);
    VIFlush();
    fn_800073A8();
    return 0;
}

s32 Displ_CloseOnce(void) {
    return 0;
}

void Displ_WaitFrameEmpty(void) {
}

u8 fn_80007258(void) {
    return lbl_80281B8C;
}

void Displ_EndFrameEmpty(void) {
}

// Picks the frame copy's gamma from the average of three values: 1.0 below 1.7, 1.7 up to 2.2,
// else 2.2 (GX's gamma 0, 1, 2).
static void fn_80007264(f32* pGamma) {
    int eGamma;
    f32 fAvg;

    eGamma = 0;
    fAvg = (pGamma[2] + (pGamma[0] + pGamma[1])) / 3.0f;
    if (fAvg >= 1.7f && fAvg < 2.2f) {
        eGamma = 1;
    } else if (fAvg >= 2.2f) {
        eGamma = 2;
    }
    GXSetDispCopyGamma(eGamma);
}

s32 Displ_GetDepthBits(void) {
    return lbl_80281B98;
}

// Before a reset: stops the disc and silences the streamed audio, then sets the flag
// Displ_IsDiscAndAudioStopped answers.
void Displ_StopDiscAndAudio(void) {
    DVDCancelAll();
    AISetStreamVolLeft(0);
    AISetStreamVolRight(0);
    lbl_80281BAC = 1;
}

u8 Displ_IsDiscAndAudioStopped(void) {
    return lbl_80281BAC;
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

// Resets the FIFO high-water mark (GxUtil_UpdateFifoPeak raises it).
static void fn_800073A8(void) {
    gGXFifoPeak = 0;
}
