// AudEngine.c: the sound engine as a whole: starts all its parts at boot, pauses it, and sets its master
// mutes, output mode and submix volumes.

#include "core/audtrack.h"
#include "core/startup.h"

u32 gAudFrameCount;                     // frames the sound engine has run

// Starts the sound engine one step after another, for fps updates a second; stops at the first step
// that fails and returns 0, else 1.
u8 Aud_InitOnce(u8 fps) {
    u8 ok;

    AudMem_Init();
    if ((ok = HwVoice_InitModule()) && (ok = AudDma_InitModule()) && (ok = AudAram_InitModule())
        && (ok = Rvb_InitModule()) && (ok = BootSound_InitModule()) && (ok = Mas_InitModule())
        && (ok = Ses_InitModule()) && (ok = Emi_InitModule()) && (ok = Trk_InitModule())
        && (ok = Seq_InitModule()) && (ok = Stm_InitModule()) && (ok = Mic_InitModule())
        && (ok = Voc_InitModule()) && (ok = Mov_InitModule()) && (ok = Aud_EmiInitOnce())
        && (ok = Aud_MicInitOnce())) {
        BootSound_CopyToAram();
        Mas_SetUpdateRate(fps);
        ok = 1;
    }
    return ok;
}

// Pauses or resumes all sound. With spinupDelay (DiscError_WaitForDrive passes 1, GameAudio.c 0)
// resuming leaves the streamed voices paused for Stm_Tick to resume once the drive is fine.
void Aud_Pause(u8 on, u8 spinupDelay) {
    Ses_Pause(on, spinupDelay);
}

// Mutes the low 16 submix channels (globalMuted), the high 16 (localMuted), both or neither; a flag of
// 0 unmutes its half.
void Aud_Mute(u8 globalMuted, u8 localMuted) {
    s32 chanmask;

    chanmask = 0;
    if (globalMuted) {
        chanmask |= 0xFFFF;
    }
    if (localMuted) {
        chanmask |= 0xFFFF0000;
    }
    Mas_SetSubmixMuteAll(chanmask);
}

// Stores the sound output mode: 2 from start-up, and every caller passes 2 again. Nothing reads it.
void Aud_SetOutputmode(u8 mode) {
    Mas_SetOutputMode(mode);
}

// Sets the volume of submix channel chan, which scales every track played through it; 1.0 leaves them
// as they are.
void Aud_SetSubmixAttn(u8 chan, f32 attn) {
    Mas_SetSubmixChan(chan, attn);
}

// Sets the volumes of submix channels 0 to nchans - 1.
void Aud_SetSubmixAll(u8 nchans, f32* attns) {
    Mas_SetSubmixAll(nchans, attns);
}
