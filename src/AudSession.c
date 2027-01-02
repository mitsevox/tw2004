// AudSession.c: the game's calls into the sound engine for what is not one emitter's: which stream a track
// plays, a movie's sound, the built-in sounds, and the sound sessions.

#include "core/audtrack.h"
#include "core/startup.h"

// Picks what a streamed track of instance nId plays: play list a, stream b, play mode c (EStmPlayMode),
// packed into the track's controller value (mode in the top byte, list in the next, stream in the low 16
// bits) for hlaudemitter.c to hand to the streamer.
void Aud_EmiSetTrackStream(u8 nId, u8 nTrack, int a, int b, s32 c) {
    Aud_EmiSetControllerInt(nId, nTrack, (c << 24) | ((u8)a << 16) | (u16)b);
}

// Sets up a movie's sound when LLVideo.c starts one: its two voices and their ARAM blocks
// (Mov_Init).
void Aud_InitMovie(void) {
    Mov_Init();
}

// Releases the movie's sound (Mov_Exit) when LLVideo.c stops the movie.
void Aud_ExitMovie(void) {
    Mov_Exit();
}

// Starts the movie's two voices (Mov_Start), at its first decoded frame.
void Aud_StartMovie(void) {
    Mov_Start();
}

// Once per LLVideo.c movie update: counts off each block of the movie's sound ring the voices have
// played past (Mov_Tick).
void Aud_CycleMovie(void) {
    Mov_Tick();
}

// Plays built-in sound nSound (startUp.c's BootSound_Play; start-up command 10 plays 0 or 1).
void Aud_PlayBuiltInSound(u8 nSound) {
    BootSound_Play(nSound);
}

// Starts a sound session (the front end, a round, or a hole; GoEntry.c starts one for each hole,
// with one listener per view): frees every emitter instance, sets the listener count and starts the
// session in hlaudsession.c (Ses_Init). sessionID is an AUD_SESSION_*, subsessID an AUD_SUBSESSION_*;
// options is not read. Always 1.
s32 Aud_InitSession(u8 sessionID, u8 subsessID, u8 nListeners, int options) {
    Aud_EmiInitSession();
    Aud_MicInitSession(nListeners);
    Ses_Init(sessionID, subsessID, nListeners, 0);
    return 1;
}

// Ends a sound session: the emitters' and listeners' session end, then hlaudsession.c's
// (Ses_Exit). Nothing reads subsessID (AUD_SUBSESSION_*).
void Aud_ExitSession(u8 subsessID) {
    Aud_EmiExitSession();
    Aud_MicExitSession();
    Ses_Exit(subsessID);
}

// Turns reverb on (bOn 1) or off for track nTrack of sound nSound's template, so for every instance
// of that sound.
void Aud_SesTmplOvrTrackRvbMode(s16 nSound, u8 nTrack, u8 bOn) {
    Ses_TmplOvrTrackRvbMode(nSound, nTrack, bOn);
}
