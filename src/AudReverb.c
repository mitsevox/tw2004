// AudReverb.c: the sound engine's reverb or echo, run by the GameCube's effects library on the aux A
// bus. Each sound session picks one of three effects: a short reverb, a long one or an echo.

#include "game_types.h"
#include "platform.h"
#include "golfer.h"
#include "game/save.h"
#include "core/audhardware.h"
#include "core/audcontainers.h"
#include "core/audtrack.h"

#define RVB_FX_MEMORY_SIZE      0x20000 // the effect memory: 128 KB
#define RVB_FX_MEMORY_ALIGN     4       // every block's alignment in the effect memory
#define RVB_NUM_MEM_BLOCKS      32      // blocks the effect memory can hand out at once

// The effects Rvb_SetMode can set up.
enum {
    RVB_MODE_NONE         = -1,         // none set up yet
    RVB_MODE_REVERB_SHORT = 0,          // gRvbReverbShort
    RVB_MODE_DELAY        = 1,          // gRvbDelay
    RVB_MODE_REVERB_LONG  = 2           // gRvbReverbLong
};

// The effects' settings: a 2.5 second reverb, an echo after about half a second (499 ms left, 501 ms
// right, the surround channel silent) that repeats at 15 percent, and a 4 second reverb.
AXFX_REVERBHI gRvbReverbShort = { {0}, 0, 0.5f, 1.0f, 2.5f, 0.6f, 0.0f, 0.5f };
AXFX_DELAY gRvbDelay = { {0}, {499, 501, 10}, {15, 15, 0}, {100, 100, 0} };
AXFX_REVERBHI gRvbReverbLong = { {0}, 0, 0.9f, 1.0f, 4.0f, 0.2f, 0.0f, 0.5f };

AudMemStack gRvbMemStack;               // the effect memory, a stack over gpRvbFxMemory
MemStackBlock gRvbMemBlocks[RVB_NUM_MEM_BLOCKS]; // its block table
s8 gRvbMode = RVB_MODE_NONE;            // the effect set up, RVB_MODE_*
void* gpRvbFxState;                     // the effect set up: one of the three above
AXAuxCallback gpfnRvbFxCallback;        // the library's callback that runs it
u8* gpRvbFxMemory;                      // the effect memory's buffer

static void* Rvb_FxAllocCallback(u32 uSize);
static void Rvb_FxFreeCallback(void* pBlock);
static void Rvb_SetMode(s8 nMode);

// The effects library's allocator: uSize bytes of the effect memory.
static void* Rvb_FxAllocCallback(u32 uSize) {
    return AudMemStack_AllocTop(&gRvbMemStack, uSize);
}

// The effects library's free: empty. Rvb_SetMode empties the whole effect memory before each effect.
static void Rvb_FxFreeCallback(void* pBlock) {
}

// Switches to effect nMode (RVB_MODE_*), unless it is the one already set up. Interrupts are off
// while the effect memory is emptied and the new effect is set up and put on the aux A bus.
static void Rvb_SetMode(s8 nMode) {
    AXFX_REVERBHI* pReverb;
    int bEnabled;
    int bOk;

    if (nMode != gRvbMode) {
        gRvbMode = nMode;
        bEnabled = OSDisableInterrupts();
        AudMemStack_Init(&gRvbMemStack, gpRvbFxMemory, RVB_FX_MEMORY_SIZE, RVB_NUM_MEM_BLOCKS, gRvbMemBlocks,
                         RVB_FX_MEMORY_ALIGN);
        if (gRvbMode == RVB_MODE_DELAY) {
            gpRvbFxState = &gRvbDelay;
            gpfnRvbFxCallback = AXFXDelayCallback;
            bOk = AXFXDelayInit(&gRvbDelay);
        } else {
            pReverb = (gRvbMode == RVB_MODE_REVERB_SHORT) ? &gRvbReverbShort : &gRvbReverbLong;
            gpRvbFxState = pReverb;
            gpfnRvbFxCallback = AXFXReverbHiCallback;
            bOk = AXFXReverbHiInit(pReverb);
        }
        if (bOk == 1) {
            AXRegisterAuxACallback(gpfnRvbFxCallback, gpRvbFxState);
        }
        OSRestoreInterrupts(bEnabled);
    }
}

// The reverb's step in Aud_InitOnce: takes the effect memory from the sound engine's memory and has
// the effects library allocate from it. Always 1.
u8 Rvb_InitModule(void) {
    gpRvbFxMemory = AudMem_Alloc(RVB_FX_MEMORY_SIZE);
    AXFXSetHooks(Rvb_FxAllocCallback, Rvb_FxFreeCallback);
    return 1;
}

// The reverb's step in Ses_Init: picks the session's effect. The front end, and a round before
// its first hole is loaded, get the short reverb. The third hole of COURSE_SKILLZ (the target games) gets
// the long reverb, every other hole the echo.
// Always 1.
u8 Rvb_InitSession(u8 nSession, u8 nSubsession) {
    s8 nHole;
    s8 nMode;

    nHole = Game_GetCurHoleNum();
    if (nSubsession == AUD_SUBSESSION_ALL) {
        nMode = RVB_MODE_REVERB_SHORT;
    } else if (nSession == AUD_SESSION_COURSE(COURSE_SKILLZ) && nHole == 2) {
        nMode = RVB_MODE_REVERB_LONG;
    } else {
        nMode = RVB_MODE_DELAY;
    }
    Rvb_SetMode(nMode);
    return 1;
}

// The reverb's step in Ses_Exit: empty.
void Rvb_ExitSession_Empty(void) {
}

// The reverb's step in Ses_Pause: takes the effect off the aux A bus (bPause 1) or puts it back.
void Rvb_Pause(u8 bPause) {
    if (bPause != 0) {
        AXRegisterAuxACallback(NULL, NULL);
        return;
    }
    AXRegisterAuxACallback(gpfnRvbFxCallback, gpRvbFxState);
}

// The reverb's step in Mic_SetRvbPreset: empty, so a listener's reverb preset changes nothing.
void Rvb_SetPreset_Empty(u8 presetID) {
}

// The reverb's per-frame step in Aud_EmiCycle: empty.
void Rvb_Cycle_Empty(void) {
}
