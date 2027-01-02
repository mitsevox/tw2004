// AudBootSound.c: the two sounds built into the program, which the start-up screens play before any
// sound bank is loaded.

#include "core/audhardware.h"

// The two built-in sounds' ADPCM data.
u8 gBootSoundData0[0x600] = {
#include "AudBootSound_sound0.inc"
};
u8 gBootSoundData1[0x858] = {
#include "AudBootSound_sound1.inc"
};

// The two built-in sounds: where their data is, its size, its playback rate (16.16 fixed point:
// 0.5 and 0.25) and its header, with the start and end addresses counted from the data's start
// (BootSound_CopyToAram rebases them into ARAM).
BootSound gBootSounds[2] = {
    {gBootSoundData0, 0x600, 0, 0x8000,
     {2, 0xBC9, ARAM_SILENCE_LOOP, 0,
      {0x024302E8, 0x0C3BF9E6, 0x0807FE3A, 0x0E9DF887, 0x00420786, 0x0CC7FA46, 0x0A2FFD3B, 0x0E53F921},
      0x40, 0, 0, 0}},
    {gBootSoundData1, 0x860, 0, 0x4000,
     {2, 0x10AA, ARAM_SILENCE_LOOP, 0,
      {0x0E77F80C, 0x0FAEF80D, 0x0F44F808, 0x0FD7F818, 0x0EABF858, 0x0FC7F813, 0x0F7FF80C, 0x0FDDF81B},
      0x37, 0, 0, 0}},
};

u16    gBootSoundVoice;         // the voice BootSound_Play uses next

// Aud_InitOnce's step next to the built-in sounds' code: nothing to set up; returns 1
// (BootSound_CopyToAram copies the sounds once every step has succeeded).
u8 BootSound_InitModule(void) {
    return 1;
}

// Copy the two built-in sounds to ARAM and point their headers there.
void BootSound_CopyToAram(void) {
    u16 i;
    for (i = 0; i < 2; i++) {
        gBootSounds[i].uAram = AudAram_Alloc(gBootSounds[i].uSize);
        gBootSounds[i].hdr.uStart += gBootSounds[i].uAram * 2;
        gBootSounds[i].hdr.uEnd += gBootSounds[i].uAram * 2;
        AudDma_ToAram(gBootSounds[i].uAram, gBootSounds[i].pData, gBootSounds[i].uSize, NULL, 0);
    }
}

// Play built-in sound nSound on the next voice in turn, at full volume with reverb.
void BootSound_Play(u8 nSound) {
    VoiceEnvelope env;
    env.nAttack = 0x400;
    env.nSustain = 0xF;
    env.nDecay = 0;
    env.nRelease = 0x200;
    HwVoice_SetSound(gBootSoundVoice, &gBootSounds[nSound].hdr);
    HwVoice_SetVolume(gBootSoundVoice, 0x3FFF, 0, 0);
    HwVoice_SetRate(gBootSoundVoice, gBootSounds[nSound].uRate, 0);
    HwVoice_SetEnvelope(gBootSoundVoice, &env);
    HwVoice_StartOrRelease(gBootSoundVoice, 1);
    HwVoice_SetReverb(gBootSoundVoice, 1, 1);
    if (++gBootSoundVoice >= NUM_VOICES) {
        gBootSoundVoice = 0;
    }
}
