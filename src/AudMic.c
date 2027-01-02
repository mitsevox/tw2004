// AudMic.c: the game's side of the sound engine's listeners, one per view: how many the sound session
// has, and the reverb preset of each.

#include "core/audtrack.h"

u8 gMicRvbPresets[EMITINST_NUM_MICS];   // each listener's reverb preset
u8 gUnreadMicCount;                     // listeners in the session

// The listeners' set-up at boot, the last step of Aud_InitOnce: none in a session yet, and reverb preset 0
// for each. Always 1.
u8 Aud_MicInitOnce(void) {
    Mem_set(gMicRvbPresets, 0, sizeof(gMicRvbPresets));
    gUnreadMicCount = 0;
    return 1;
}

// A sound session has nmics listeners, one per view. Always 1.
u8 Aud_MicInitSession(u8 nmics) {
    gUnreadMicCount = nmics;
    return 1;
}

void Aud_MicExitSession(void) {
    gUnreadMicCount = 0;
}

// Gives listener micID a reverb preset; passes it on to the engine, which does nothing with it, only
// when it changes.
void Aud_MicSetRvbPreset(u8 micID, u8 presetID) {
    if (gMicRvbPresets[micID] != presetID) {
        gMicRvbPresets[micID] = presetID;
        Mic_SetRvbPreset(micID, presetID);
    }
}

// The listeners' step of each frame (Gaud_Cycle): nothing to do.
void Aud_MicCycle(void) {
}
