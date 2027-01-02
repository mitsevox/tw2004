// AudSession.c: the game's calls into the sound engine for what is not one emitter's: which stream a track
// plays, a movie's sound, the built-in sounds, and the sound sessions (the front end's, a round's, a hole's).

#include "core/audtrack.h"
#include "core/startup.h"

// Picks what a streamed track of an emitter instance plays: stream stmID of play list listID, by mode. All
// three go into the track's one controller value, which hlaudemitter.c (PreprocessControllers) takes apart.
void Aud_EmiSetTrackStream(u8 instID, u8 trackID, int listID, int stmID, EStmPlayMode mode) {
    Aud_EmiSetControllerInt(instID, trackID, (mode << 24) | ((u8)listID << 16) | (u16)stmID);
}

// A movie starts (LLVideo_Start): takes its sound's two voices.
void Aud_InitMovie(void) {
    Mov_Init();
}

// The movie is over (LLVideo_Stop): gives its voices back.
void Aud_ExitMovie(void) {
    Mov_Exit();
}

// The movie's first frame is decoded (LLVideo_UpdateAll): its sound starts.
void Aud_StartMovie(void) {
    Mov_Start();
}

// Each time the movies are updated (LLVideo_UpdateAll): keeps count of the blocks of sound played.
void Aud_CycleMovie(void) {
    Mov_Tick();
}

// Plays built-in sound nSound, 0 or 1, for the start-up screens (start-up message 10).
void Aud_PlayBuiltInSound(u8 nSound) {
    BootSound_Play(nSound);
}

// Starts a sound session, the front end's, a round's or a hole's, with a listener for each of nLocalPlayers
// views: frees the emitters the last one left, and starts every part of the sound engine (Ses_Init).
// sessionID is an AUD_SESSION_*, subsessID an AUD_SUBSESSION_*; options is not read. Always 1.
u8 Aud_InitSession(u8 sessionID, u8 subsessID, u8 nLocalPlayers, int options) {
    Aud_EmiInitSession();
    Aud_MicInitSession(nLocalPlayers);
    Ses_Init(sessionID, subsessID, nLocalPlayers, 0);
    return 1;
}

// Ends the sound session. The emitters stay until the next one starts; every hardware voice is released
// (Ses_Exit). Nothing reads subsessID (AUD_SUBSESSION_*).
void Aud_ExitSession(u8 subsessID) {
    Aud_EmiExitSession();
    Aud_MicExitSession();
    Ses_Exit(subsessID);
}

// Turns reverb on or off for a track of sound tmplID, for every emitter that plays the sound.
void Aud_SesTmplOvrTrackRvbMode(s16 tmplID, u8 trackID, u8 reverbOn) {
    Ses_TmplOvrTrackRvbMode(tmplID, trackID, reverbOn);
}
