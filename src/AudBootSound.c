// AudBootSound.c: the two sounds built into the program, which the start-up screens play
// (StartupMessages.c). They need no sound bank from the disc.

#include "core/audhardware.h"

// The sounds' ADPCM data.
u8 gBootSoundData0[0x600] = {
#include "AudBootSound_sound0.inc"
};
u8 gBootSoundData1[0x858] = {
#include "AudBootSound_sound1.inc"
};

// The two sounds, played at 16000 Hz and 8000 Hz.
BootSound gBootSounds[BOOTSOUND_NUM_SOUNDS] = {
    {gBootSoundData0, (sizeof(gBootSoundData0) + 31) & ~31, 0, 0x8000,
     {2, 0xBC9, ARAM_SILENCE_LOOP, 0,
      {0x024302E8, 0x0C3BF9E6, 0x0807FE3A, 0x0E9DF887, 0x00420786, 0x0CC7FA46, 0x0A2FFD3B, 0x0E53F921},
      0x40, 0, 0, 0}},
    {gBootSoundData1, (sizeof(gBootSoundData1) + 31) & ~31, 0, 0x4000,
     {2, 0x10AA, ARAM_SILENCE_LOOP, 0,
      {0x0E77F80C, 0x0FAEF80D, 0x0F44F808, 0x0FD7F818, 0x0EABF858, 0x0FC7F813, 0x0F7FF80C, 0x0FDDF81B},
      0x37, 0, 0, 0}},
};

u16 gBootSoundVoice;            // the hardware voice the next one plays on

// The built-in sounds' step in Aud_InitOnce: nothing to do. Always 1.
u8 BootSound_InitModule(void) {
    return 1;
}

// Copies the sounds to ARAM and makes their addresses, counted from their start, ARAM addresses. They are
// in 4-bit units, two to a byte.
void BootSound_CopyToAram(void) {
    u16 i;
    for (i = 0; i < BOOTSOUND_NUM_SOUNDS; i++) {
        gBootSounds[i].uAram = AudAram_Alloc(gBootSounds[i].uSize);
        gBootSounds[i].hdr.uStart += gBootSounds[i].uAram * 2;
        gBootSounds[i].hdr.uEnd += gBootSounds[i].uAram * 2;
        AudDma_ToAram(gBootSounds[i].uAram, gBootSounds[i].pData, gBootSounds[i].uSize, NULL, 0);
    }
}

// Plays sound nSound at full volume with reverb, on each hardware voice in turn.
void BootSound_Play(u8 nSound) {
    VoiceEnvelope env;
    env.nAttack = 0x400;
    env.nSustain = 0xF;
    env.nDecay = 0;
    env.nRelease = 0x200;
    HwVoice_SetSound(gBootSoundVoice, &gBootSounds[nSound].hdr);
    HwVoice_SetVolume(gBootSoundVoice, VOLUME_MAX, 0, 0);
    HwVoice_SetRate(gBootSoundVoice, gBootSounds[nSound].uRate, 0);
    HwVoice_SetEnvelope(gBootSoundVoice, &env);
    HwVoice_StartOrRelease(gBootSoundVoice, 1);
    HwVoice_SetReverb(gBootSoundVoice, 1, 1);
    if (++gBootSoundVoice >= NUM_VOICES) {
        gBootSoundVoice = 0;
    }
}
