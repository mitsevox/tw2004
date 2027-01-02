// GameAudio.c: the game's side of the sound engine. It starts the engine, gives the front end and each
// hole their sounds, and plays what happens in the game: the swing and the ball, the crowd, the
// commentary, the music or the course's ambience, the weather, the GameBreaker and the target games.

#include "core/gameaudio.h"
#include "core/audtrack.h"
#include "core/startup.h"
#include "frontend/fe.h"
#include "game/modes/mode26.h"
#include "game/save.h"
#include "trax.h"

// The level of each submix channel, which the volume options are multiplied by.
f32 gGameAudioSubmixVolumes[MAS_NUM_SUBMIX_CHANS] = {
    0.3f, 0.7f, 0.8f, 1.0f, 0.7f, 0.4f, 1.0f, 1.0f,
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.7f, 0.7f, 0.4f,
    1.5f, 1.5f, 1.5f, 1.4f, 1.0f, 1.0f, 0.4f, 1.0f,
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
};

// The holes whose ambience has a sound of their own.
GameAudioCourseSound gGameAudioCourseSounds[9] = {
    { COURSE_HIGHLANDS, 3, 0 },
    { COURSE_HIGHLANDS, 4, 0 },
    { COURSE_HIGHLANDS, 9, 0 },
    { COURSE_HIGHLANDS, 10, 0 },
    { COURSE_HIGHLANDS, 11, 0 },
    { COURSE_SAINTANDREWS, 1, 1 },
    { COURSE_SAINTANDREWS, 18, 1 },
    { COURSE_WALLABY_CREEK, 2, 2 },
    { COURSE_WALLABY_CREEK, 18, 2 },
};

// The sound of the club hitting the ball: its variation set by Player.club, its variation by Ball.nLie.
const u8 gClubHitSoundSets[CLUB_MAX_e] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 3,
};
const u8 gLieHitSoundVariations[LIE_MAX_e] = {
    0, 0, 0, 1, 2, 3, 4, 4, 4, 0, 1, 0, 0, 0, 0, 0, 0, 0,
};

PlayerSound gPlayerSounds[PLAYERSOUND_NUM_VIEWS];

// Emitter ids (EMI_NONE: none).
u8 gMusicEmitter = EMI_NONE;
u8 gCommentaryEmitter = EMI_NONE;
u8 gAmbienceEmitter = EMI_NONE;
u8 gUISoundEmitter = EMI_NONE;          // the menus' sounds, or in play the game's
u8 gCrowdEmitterRight = EMI_NONE;
u8 gCrowdEmitterLeft = EMI_NONE;
u8 gUnreadEmitter1 = EMI_NONE;
u8 gUnreadEmitter2 = EMI_NONE;
u8 gFlagEmitter = EMI_NONE;             // the flag flapping at the pin

s32 gUnreadCrowdReaction = CROWD_REACTION_NONE;     // the last crowd reaction played
s32 gHeldCrowdReaction = CROWD_REACTION_NONE;       // one waiting for the GameBreaker or the special
                                        // swing camera to end
u8 gMusicRow = 0xFF;                    // the music's MUSIC_ROW_*; 0xFF until music is first picked
u8 gMusicTrack = 0xFF;                  // the last track played; 0xFF: the next is the first
f32 gCrowdVolume = 1.0f;
f32 gMusicDuckScale = 0.6f;             // the music's volume under commentary, times its option's

// The swish of the club in the swing: its pitch and volume follow the club head's speed.
f32 gSwishPitchScale = 4.0f;
f32 gSwishVolumeScale = 4.0f;
f32 gSwishMaxVolume = 0.8f;
f32 gSwishMinPitch = 0.75f;
f32 gSwishMaxPitch = 1.5f;

f32 gBounceVolumeScale = 0.03f;         // times the ball's speed; the volume is its square

// How far to the left and right of the listener the sounds that play in pairs are.
f32 gSoundActorPairOffset = 25.0f;      // the course's (Gaud_ActorDownloadCallback)
f32 gEffectsEmitterOffset = 2.0f;
f32 gCrowdEmitterOffset = 21.0f;

u32 gCommentWaitFrames;                 // frames left after Gaud_StopComment before a line may start
u8 gQueuedCommentPlayList;              // } the line waiting for them (gbCommentQueued)
u16 gQueuedCommentID;                   // }
TCommentPlayMode gQueuedCommentMode;    // }
u32 gCameraShakeSoundFrame;             // the frame the camera-shake sound last played
f32 gSwishMinVolume;
u8 gbWindRainActorAdded;                // the course's wind and rain sound is placed
u8 gbStartAmbience;                     // UpdateStreaming is to start the ambience's tracks
u8 gbCrowdInMode;                       // the game mode has a crowd
EStmContext gGameAudioStreamContext;    // what streams
u8 gbCommentQueued;
s32 gSpecialShotSoundsLeft;             // swing sounds the special swing camera still takes the place of
u8 gbCrowdFollowsBall;                  // the ball was hit, and no crowd reaction has ended its build-up
u8 gbSpecialShotHitDue;                 // a special swing camera started, its hit sound is still to come
u8 gbCommentWasPlaying;                 // commentary played in the last frame
u8 gbSuspenseReactionDone;              // the crowd has reacted to this shot's ball near the hole
u8 gbGameBreakerSoundOn;
u8 gbScoreCardSoundOff;                 // Gaud_OnScoreCard has switched the sound off
u8 gbHoleSoundOver;                     // the hole is over: the ambience is not started again
u8 gbRepickStream;                      // Gaud_Monitor is to pick what streams again
u8 gbGameSoundPaused;
u8 gbFirstFrameDue;                     // the next Gaud_Monitor is the front end's or the hole's first
u8 gbMonitorRunning;                    // FirstFrameInit has run since the last Gaud_ExitFE or ExitHole
u8 gbSoundOptionsApplied;               // the volume options were handed over once
u8 gMicRvbPresets[4];                   // each listener's reverb preset; Aud_MicInitOnce clears two
u8 gUnreadMicCount;                     // listeners in the session

static void Aud_Mute(u8 globalMuted, u8 localMuted);
static void Aud_SetOutputmode(u8 mode);
static void Aud_SetSubmixAttn(u8 chan, f32 attn);
static void Aud_SetSubmixAll(u8 nchans, f32* attns);
static u8   Aud_MicInitOnce(void);
static void Aud_MicSetRvbPreset(u8 micID, u8 presetID);
static void FirstFrameInit(void);
static void HeartBeatLoopCallback(u8 instID, u8 trkID, EAudTrkCBReason reason);
static void UpdateCommentVolDucking(void);
static void InitCrowdBuildup(u8 varRangeID);
static void UpdateCrowdBuildup(void);
static void StartBackgroundMusic(void);
static void StartAmbientStreamer(void);
static void UpdateStreaming(void);
static u8   GetAmbientStreamRange(s32 courseID, u8 holeID);
static u8   Gaud_ReInit(void);
static void Gaud_InitSlowMo(u8 playerID, u8 varID);
static void Gaud_ExitSlowMo(u8 playerID);
static void Gaud_InitWindSound(int level);
static void Gaud_ExitWindSound(void);
static void Gaud_InitTreeSound(int level);
static void Gaud_ExitTreeSound(void);
static void Gaud_InitRainSound(f32 intensity);
static void Gaud_ExitRainSound(void);
static u8   Gaud_GetAmbientStmStatus(void);
static void Aud_EmiSetTrackStream(u8 instID, u8 trackID, int listID, int stmID, s32 mode);
static void Aud_SesTmplOvrTrackRvbMode(s16 tmplID, u8 trackID, u8 reverbOn);

// Starts the sound engine one step after another, for fps updates a second; stops at the first step
// that fails and returns 0, else 1.
static u8 Aud_InitOnce(u8 fps) {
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

// Pauses or resumes all sound. With spinupDelay (DiscError_WaitForDrive passes 1, this file 0)
// resuming leaves the streamed voices paused for Stm_Tick to resume once the drive is fine.
void Aud_Pause(u8 on, u8 spinupDelay) {
    Ses_Pause(on, spinupDelay);
}

// Mutes the low 16 submix channels (globalMuted), the high 16 (localMuted), both or neither; a flag of
// 0 unmutes its half.
static void Aud_Mute(u8 globalMuted, u8 localMuted) {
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
static void Aud_SetOutputmode(u8 mode) {
    Mas_SetOutputMode(mode);
}

// Sets the volume of submix channel chan, which scales every track played through it; 1.0 leaves them
// as they are.
static void Aud_SetSubmixAttn(u8 chan, f32 attn) {
    Mas_SetSubmixChan(chan, attn);
}

// Sets the volumes of submix channels 0 to nchans - 1.
static void Aud_SetSubmixAll(u8 nchans, f32* attns) {
    Mas_SetSubmixAll(nchans, attns);
}

// The listeners' set-up at boot, the last step of Aud_InitOnce: no listeners, and reverb preset 0 for
// both views'. Always 1.
static u8 Aud_MicInitOnce(void) {
    Mem_set(gMicRvbPresets, 0, 2);
    gUnreadMicCount = 0;
    return 1;
}

// A sound session has nmics listeners, one per view. Always 1.
static u8 Aud_MicInitSession(u8 nmics) {
    gUnreadMicCount = nmics;
    return 1;
}

static void Aud_MicExitSession(void) {
    gUnreadMicCount = 0;
}

// Gives listener micID a reverb preset; passes it on to the engine, which does nothing with it, only
// when it changes.
static void Aud_MicSetRvbPreset(u8 micID, u8 presetID) {
    if (gMicRvbPresets[micID] != presetID) {
        gMicRvbPresets[micID] = presetID;
        Mic_SetRvbPreset(micID, presetID);
    }
}

// The listeners' step of each frame (Gaud_Cycle): nothing to do.
static void Aud_MicCycle(void) {
}

// The first frame of a hole or of the front end (Gaud_Monitor). On a hole it starts the course's sounds:
// the crowd's idle murmur (crowd reaction 0), the wind and the trees by the wind option, the rain
// when it rains, and the flag at the pin, flapping by the wind option too. Then it lets Gaud_Monitor do
// the rest of its work.
static void FirstFrameInit(void) {
    u8 windlevel;

    if (gSession.nGameType != GAMESTATE_FE_RUN && gSession.nGameType != GAMESTATE_STARTUP
        && gSession.nGameType != GAMESTATE_BOOT) {
        Game_GetCurHoleNum();
        windlevel = gSession.options.nWind;
        Gaud_InitCrowdReactionSound(0, 0);
        Gaud_InitWindSound(windlevel);
        Gaud_InitTreeSound(windlevel);
        if (Weather_IsRaining()) {
            Gaud_InitRainSound(Weather_GetRainStrength());
        }
        gFlagEmitter = Aud_EmiAdd(9, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_WORLD, NULL);
        Aud_EmiSet3DPos(gFlagEmitter, &gPlayers[0].ball.pCourse->pin[Game_CurrentPinSet()].x, NULL, 0);
        Aud_EmiSetTrackVarRangeTmpl(9, 0, windlevel);
    }
    gbMonitorRunning = 1;
}

// A track of view 0's left effects emitter reports: when it is the GameBreaker's heartbeat (track 2), the
// controller of view 0's player rumbles for the beat. Gaud_InitGameBreaker calls it for the first beat.
static void HeartBeatLoopCallback(u8 instID, u8 trkID, EAudTrkCBReason reason) {
    if (trkID == 2) {
        GameEffects_VibrateControllerForHeartbeat(ViewController_GetActivePlayerNumber(0));
    }
}

// Once a frame (Gaud_Monitor): as commentary starts, music that is streaming drops to gMusicDuckScale of
// its option's volume; as the commentary ends, it goes back.
static void UpdateCommentVolDucking(void) {
    if (Gaud_GetCommentStatus()) {
        if (gbCommentWasPlaying == 0) {
            if (gGameAudioStreamContext == STM_CONTEXT_MUSIC) {
                Aud_SetSubmixAttn(MAS_SUBMIX_MUSIC, gGameAudioSubmixVolumes[MAS_SUBMIX_MUSIC]
                                  * (0.2f * (s8)gSession.options.nMusicVolume * gMusicDuckScale));
            }
            gbCommentWasPlaying = 1;
        }
    } else if (gbCommentWasPlaying != 0) {
        if (gGameAudioStreamContext == STM_CONTEXT_MUSIC) {
            Aud_SetSubmixAttn(MAS_SUBMIX_MUSIC, 0.2f * (s8)gSession.options.nMusicVolume
                              * gGameAudioSubmixVolumes[MAS_SUBMIX_MUSIC]);
        }
        gbCommentWasPlaying = 0;
    }
}

// The crowd's build-up as the ball rolls near the hole: variation set varRangeID of tracks 2 and 3 of
// both crowd emitters. Not during the GameBreaker or in a mode without a crowd.
static void InitCrowdBuildup(u8 varRangeID) {
    if (gbGameBreakerSoundOn || !gbCrowdInMode) return;
    Aud_EmiSetTrackVarRange(gCrowdEmitterRight, 2, varRangeID);
    Aud_EmiSetTrackVarRange(gCrowdEmitterLeft, 2, varRangeID);
    Aud_EmiSetTrackVarRange(gCrowdEmitterRight, 3, varRangeID);
    Aud_EmiSetTrackVarRange(gCrowdEmitterLeft, 3, varRangeID);
    Aud_EmiSetTrackStatus(gCrowdEmitterRight, 2, 1);
    Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 2, 1);
    Aud_EmiSetTrackStatus(gCrowdEmitterRight, 3, 1);
    Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 3, 1);
}

// Stops the crowd's build-up, in a mode with a crowd.
static void ExitCrowdBuildup(void) {
    if (gbCrowdInMode) {
        Aud_EmiSetTrackStatus(gCrowdEmitterRight, 2, 0);
        Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 2, 0);
        Aud_EmiSetTrackStatus(gCrowdEmitterRight, 3, 0);
        Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 3, 0);
    }
}

// Once a frame (Gaud_Monitor), after a shot in a mode with a crowd: follows the current player's ball as
// it rolls near the hole. As it reaches another circle around the pin the build-up changes with it
// (level 0 for the outermost to 3 for the innermost); once it turns off line the crowd reacts
// (reaction 4 to 7, by the circle it had reached), once a shot. Not during the GameBreaker, before a
// special swing camera's hit, or with a reaction held back.
static void UpdateCrowdBuildup(void) {
    s32 level;

    if (gbCrowdInMode && gbCrowdFollowsBall && !gbSuspenseReactionDone && !gbGameBreakerSoundOn
        && !gbSpecialShotHitDue && gHeldCrowdReaction == CROWD_REACTION_NONE) {
        if (Emotion_GetSuspenseMeter(gCurrentPlayer, &level)) {
            Gaud_InitCrowdReactionSound((u8)(level + 4), 1);
            gbSuspenseReactionDone = 1;
        } else if (level >= 0) {
            // the two outer circles share the lowest build-up
            if (--level < 0) {
                level = 0;
            }
            InitCrowdBuildup(level);
        }
    }
}

// Picks what streams: the music, the course's ambience or nothing. The music and effects volumes are
// set first, from the options. In the front end the music's row is MUSIC_ROW_FRONT_END; on a hole the
// game mode picks the row, and nothing streams with more than two players or in a replay. The music
// plays when its volume is not 0 and its row is switched on (in a demo the switch counts only with
// SESSION_DEMO_SETUP). On a hole without music the ambience takes its place, if the mode allows the
// course's sounds and the effects volume is not 0; UpdateStreaming starts the chosen stream.
void SetStreamingContext(void) {
    int gameMode;
    f32 newmusicattn;
    u8 infrontend;
    u8 bDemoGame;
    EStmContext newcontext;
    s16 nSound;
    u8 music;
    u8 dostreaming;
    u8 eatraxlist;
    f32 pos[4];

    gameMode = GM_GetModeType();
    newmusicattn = 0.2f * (s8)gSession.options.nMusicVolume;
    infrontend = gSession.nGameType == GAMESTATE_FE_RUN || gSession.nGameType == GAMESTATE_FE_SETUP;
    bDemoGame = !infrontend && gSession.bDemo;
    newcontext = STM_CONTEXT_NONE;
    music = newmusicattn > 0.0f;
    Aud_SetSubmixAttn(MAS_SUBMIX_MUSIC, newmusicattn * gGameAudioSubmixVolumes[MAS_SUBMIX_MUSIC]);
    Gaud_SetSfxLevel(0.2f * (s8)gSession.options.nSfxVolume);
    if (infrontend) {
        nSound = 2;
        dostreaming = 1;
        eatraxlist = MUSIC_ROW_FRONT_END;
    } else {
        nSound = 6;
        dostreaming = gSession.nNumPlayers <= 2 && !gSession.bReplay;
        music = music && dostreaming;
        switch (gameMode) {
        case GM_Stroke_mode:
        case GM_Match_mode:
        case GM_Skins_mode:
        case GM_Practice_mode:
        case GM_Stableford_mode:
        case GM_BestBall_mode:
        case GM_FourBall_mode:
        case GM_AlternateShot_mode:
            eatraxlist = MUSIC_ROW_STANDARD;
            break;
        case GM_SpeedGolfMatch_mode:
        case GM_SpeedGolfPoints_mode:
        case GM_SpeedGolf_mode:
        case GM_StrokePoints_mode:
        case GM_SkillZoneTimed_mode:
        case GM_SkillZoneCapture_mode:
        case GM_SkillZoneHorse_mode:
        case GM_SkillZoneTarget_mode:
        case GM_SkillZoneTargetToTarget_mode:
        case GM_LongDrive_mode:
        case GM_Battle_mode:
        case GM_LongDriveRace_mode:
            eatraxlist = MUSIC_ROW_ARCADE;
            break;
        default:
            eatraxlist = MUSIC_ROW_OTHER;
            break;
        }
    }
    if (!bDemoGame || (gSession.uFlags & SESSION_DEMO_SETUP)) {
        music = music && gSession.options.abRowOn[eatraxlist];
    }
    if (music) {
        if (gGameAudioStreamContext == STM_CONTEXT_AMBIENCE) {
            Aud_EmiDel(gAmbienceEmitter);
            gAmbienceEmitter = EMI_NONE;
        }
        if (dostreaming) {
            newcontext = STM_CONTEXT_MUSIC;
            if (gMusicEmitter == EMI_NONE) {
                gMusicEmitter = Aud_EmiAdd(nSound, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME,
                                           AUD_POSMODE_VIEW, NULL);
            }
            gMusicRow = eatraxlist;
        }
    } else {
        if (gGameAudioStreamContext == STM_CONTEXT_MUSIC) {
            Aud_EmiDel(gMusicEmitter);
            gMusicEmitter = EMI_NONE;
        }
        if (dostreaming && !infrontend && gpGame->bAllowEnvironmentSounds
            && (s8)gSession.options.nSfxVolume > 0) {
            newcontext = STM_CONTEXT_AMBIENCE;
            if (gAmbienceEmitter == EMI_NONE) {
                pos[0] = 0.0f;
                pos[1] = 0.0f;
                pos[2] = 12.0f;
                gAmbienceEmitter = Aud_EmiAdd(8, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME,
                                              AUD_POSMODE_VIEW, NULL);
                Aud_EmiSet3DPos(gAmbienceEmitter, pos, NULL, 0);
            }
            if (gGameAudioStreamContext != STM_CONTEXT_AMBIENCE) {
                gbStartAmbience = 1;
            }
        }
    }
    gGameAudioStreamContext = newcontext;
}

// Plays the next track that is switched on in the options' music row gMusicRow.
static void StartBackgroundMusic(void) {
    u8 i;
    int nTracksOn = 0;                  // nothing reads the count

    if (gGameAudioStreamContext == STM_CONTEXT_MUSIC) {
        for (i = 0; i < TRAX_NUM_TRACKS; i++) {
            if (gSession.options.abTrackOn[gMusicRow][i]) {
                nTracksOn++;
            }
        }
        for (i = 0; i < TRAX_NUM_TRACKS; i++) {
            if (++gMusicTrack >= TRAX_NUM_TRACKS) {
                gMusicTrack = 0;
            }
            if (gSession.options.abTrackOn[gMusicRow][gMusicTrack]) {
                Gaud_StartMusic(13, gMusicTrack);
                return;
            }
        }
    }
}

// When the ambience is what streams: sets its track 0 to full volume (the GameBreaker silences it) and
// switches on track 1, track 2 when it rains, track 3 by course, and track 4 on the holes that have a
// sound of their own.
static void StartAmbientStreamer(void) {
    int courseID;
    u8 holeID;
    u8 rangeID;

    if (gGameAudioStreamContext == STM_CONTEXT_AMBIENCE) {
        courseID = Game_GetCourse();
        holeID = Game_GetCurHoleNum();
        Aud_EmiSetTrackAttenuation(gAmbienceEmitter, 0, 1.0f);
        Aud_EmiSetTrackStatus(gAmbienceEmitter, 1, 1);
        if (Weather_IsRaining()) {
            Aud_EmiSetTrackStatus(gAmbienceEmitter, 2, 1);
        }
        Aud_EmiSetTrackVarRange(gAmbienceEmitter, 3, courseID);
        Aud_EmiSetTrackStatus(gAmbienceEmitter, 3, 1);
        rangeID = GetAmbientStreamRange(courseID, holeID);
        if (rangeID != VARSET_NONE) {
            Aud_EmiSetTrackVarRange(gAmbienceEmitter, 4, rangeID);
            Aud_EmiSetTrackStatus(gAmbienceEmitter, 4, 1);
        }
    }
}

// Once a frame (Gaud_Monitor): starts the ambience's tracks when asked, unless the hole is over, or the
// next piece of music when none is playing.
static void UpdateStreaming(void) {
    switch (gGameAudioStreamContext) {
    case STM_CONTEXT_AMBIENCE:
        if (gbStartAmbience != 0 && gbHoleSoundOver == 0 && !Gaud_GetAmbientStmStatus()) {
            gbStartAmbience = 0;
            StartAmbientStreamer();
        }
        break;
    case STM_CONTEXT_MUSIC:
        if (!Gaud_GetMusicStatus()) {
            StartBackgroundMusic();
        }
        break;
    }
}

// Stops the ambience's tracks; with controlOnly track 0 plays on (the one caller passes 0).
static void StopAmbientStreamer(u8 controlOnly) {
    if (gGameAudioStreamContext == STM_CONTEXT_AMBIENCE) {
        if (!controlOnly) {
            Aud_EmiSetTrackStatus(gAmbienceEmitter, 0, 0);
        }
        Aud_EmiSetTrackStatus(gAmbienceEmitter, 1, 0);
        Aud_EmiSetTrackStatus(gAmbienceEmitter, 2, 0);
        Aud_EmiSetTrackStatus(gAmbienceEmitter, 3, 0);
        Aud_EmiSetTrackStatus(gAmbienceEmitter, 4, 0);
    }
}

// The variation set the ambience's track 4 plays on a hole (holeID from 0), VARSET_NONE when the hole
// has no sound of its own.
static u8 GetAmbientStreamRange(s32 courseID, u8 holeID) {
    u32 mapSize;
    u8 holeNum;
    u8 ret;
    u32 iMap;

    mapSize = sizeof(gGameAudioCourseSounds) / sizeof(gGameAudioCourseSounds[0]);
    holeNum = holeID + 1;
    ret = VARSET_NONE;
    for (iMap = 0; iMap < mapSize; iMap++) {
        if (courseID == gGameAudioCourseSounds[iMap].nCourse
            && holeNum == gGameAudioCourseSounds[iMap].nHoleNumber) {
            ret = gGameAudioCourseSounds[iMap].nVarSet;
            break;
        }
    }
    return ret;
}

// Puts the game's sound back to nothing (no emitters, nothing streaming or held back, no crowd), then
// starts the sound engine, updated 60 times a second, and gives every submix channel its level. Always
// 1, whether or not the engine started.
static u8 Gaud_ReInit(void) {
    int i;

    for (i = 0; i < PLAYERSOUND_NUM_VIEWS; i++) {
        gPlayerSounds[i].nSwingEmitter = EMI_NONE;
        gPlayerSounds[i].nBallEmitter = EMI_NONE;
        gPlayerSounds[i].nEffectsEmitterLeft = EMI_NONE;
        gPlayerSounds[i].nEffectsEmitterRight = EMI_NONE;
        gPlayerSounds[i].nUnread1 = 0;
        gPlayerSounds[i].nUnread2 = 0;
        gPlayerSounds[i].fUnread = 0.0f;
        gPlayerSounds[i].fSwingFrameTime = 0.0f;
        gPlayerSounds[i].tLast = 0;
    }
    gMusicEmitter = EMI_NONE;
    gCommentaryEmitter = EMI_NONE;
    gAmbienceEmitter = EMI_NONE;
    gUISoundEmitter = EMI_NONE;
    gCrowdEmitterRight = EMI_NONE;
    gCrowdEmitterLeft = EMI_NONE;
    gUnreadEmitter1 = EMI_NONE;
    gUnreadEmitter2 = EMI_NONE;
    gFlagEmitter = EMI_NONE;
    gbSoundOptionsApplied = 0;
    gbFirstFrameDue = 1;
    gbGameSoundPaused = 0;
    gbRepickStream = 0;
    gbHoleSoundOver = 0;
    gbScoreCardSoundOff = 0;
    gbGameBreakerSoundOn = 0;
    gbSpecialShotHitDue = 0;
    gUnreadCrowdReaction = CROWD_REACTION_NONE;
    gHeldCrowdReaction = CROWD_REACTION_NONE;
    gbSuspenseReactionDone = 0;
    gbCommentWasPlaying = 0;
    gbCrowdFollowsBall = 0;
    gSpecialShotSoundsLeft = 0;
    gGameAudioStreamContext = STM_CONTEXT_NONE;
    gbCrowdInMode = 0;
    gbStartAmbience = 0;
    gCrowdVolume = 1.0f;
    gMusicDuckScale = 0.6f;
    gCrowdEmitterOffset = 21.0f;
    Aud_InitOnce(60);
    Aud_SetSubmixAll(MAS_NUM_SUBMIX_CHANS, gGameAudioSubmixVolumes);
    return 1;
}

// Sets up the game's sound at start-up.
int Gaud_InitOnce(void) {
    return Gaud_ReInit() != 0;
}

// Once a frame, and from the loops that wait for the disc, a movie or the memory card: runs the sound
// engine, and plays the commentary line Gaud_StartComment queued once the frames Gaud_StopComment asked
// for have passed.
void Gaud_Cycle(void) {
    Aud_EmiCycle();
    Aud_MicCycle();
    if (gCommentWaitFrames != 0) {
        if (--gCommentWaitFrames == 0 && gbCommentQueued) {
            Aud_EmiSetTrackStream(gCommentaryEmitter, 0, gQueuedCommentPlayList, gQueuedCommentID,
                                  gQueuedCommentMode);
            Aud_EmiSetTrackStatus(gCommentaryEmitter, 0, 1);
            gbCommentQueued = 0;
        }
    }
}

// Once a frame from the main loop, in the front end too: FirstFrameInit on the first; then picks what
// streams again when asked (after a pause), and updates the crowd's build-up, the music's volume under
// commentary and the streams.
void Gaud_Monitor(void) {
    if (gbFirstFrameDue) {
        gbFirstFrameDue = 0;
        FirstFrameInit();
    }
    if (gbMonitorRunning) {
        if (gbRepickStream) {
            SetStreamingContext();
            gbRepickStream = 0;
        }
        UpdateCrowdBuildup();
        UpdateCommentVolDucking();
        UpdateStreaming();
    }
}

// Places a sound of the course as it loads (UKernel.c Kernel_DownloadActors). Its instances share the
// alias the course gives it, by which the game drives them later. The wind and rain (only the first such
// sound), the target games' and the first of the long drive's play as a pair to the left and right of
// the listener (in split screen the left one for view 0, the right one for view 1); any other plays where
// it is placed. The wind and rain, the trees and alias 2 play only when the mode allows the course's
// sounds. nPosType is the instances' AUD_POSTYPE_*.
void Gaud_ActorDownloadCallback(TStreamData* pActorData, int nPosType) {
    TSndEmitterParam* psep;
    u32 alias;
    u8 bPlay;
    u8 postype;
    u8 instID;
    f32 pos[4];

    psep = (TSndEmitterParam*)pActorData->pData;
    alias = psep->nAlias;
    if ((alias >= EMI_ALIAS_TARGET_GAMES || gpGame->bAllowEnvironmentSounds) && psep->nSound != 0) {
        postype = nPosType;
        switch (alias) {
        case EMI_ALIAS_WIND_RAIN:
        case EMI_ALIAS_TARGET_GAMES:
        case EMI_ALIAS_LONG_DRIVE:
            bPlay = 1;
            if (alias == EMI_ALIAS_WIND_RAIN) {
                if (gbWindRainActorAdded) {
                    bPlay = 0;
                } else {
                    gbWindRainActorAdded = 1;
                }
            }
            if (bPlay) {
                instID = Aud_EmiAdd(psep->nSound, psep->nAlias, postype, AUD_POSMODE_VIEW, NULL);
                pos[0] = -gSoundActorPairOffset;
                pos[1] = 0.0f;
                pos[2] = 0.0f;
                Aud_EmiSet3DPos(instID, pos, NULL, 0);
                pos[0] = gSoundActorPairOffset;
                instID = Aud_EmiAdd(psep->nSound, psep->nAlias, postype, AUD_POSMODE_VIEW, NULL);
                Aud_EmiSet3DPos(instID, pos, NULL, gSession.nSplitScreen != 0);
            }
            break;
        default:
            instID = Aud_EmiAdd(psep->nSound, alias, postype, AUD_POSMODE_WORLD, NULL);
            pos[0] = psep->vPos[0];
            pos[1] = psep->vPos[1];
            pos[2] = psep->vPos[2];
            Aud_EmiSet3DPos(instID, pos, NULL, 0);
            break;
        }
    }
}

// Sets up the front end's sound: no music, ambience or commentary yet, and the emitter of the menus'
// sounds. The volume options are handed over unless the front end or a hole has done it before.
void Gaud_InitFE(void) {
    f32 pos[4];

    gGameAudioStreamContext = STM_CONTEXT_NONE;
    gCommentaryEmitter = EMI_NONE;
    gAmbienceEmitter = EMI_NONE;
    gMusicEmitter = EMI_NONE;
    if (gbSoundOptionsApplied == 0) {
        // the options' volumes, 0.2 per step
        Gaud_SetSfxLevel(0.2f * (s8)gSession.options.nSfxVolume);
        Gaud_SetCommentLevel(0.2f * (s8)gSession.options.nCommentaryVolume);
        Aud_SetSubmixAttn(MAS_SUBMIX_MUSIC, 0.2f * (s8)gSession.options.nMusicVolume
                          * gGameAudioSubmixVolumes[MAS_SUBMIX_MUSIC]);
        Aud_SetOutputmode(2);
        gbSoundOptionsApplied = 1;
    }
    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;
    gUISoundEmitter = Aud_EmiAdd(1, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    Aud_EmiSet3DPos(gUISoundEmitter, pos, NULL, 0);
    Aud_EmiSetTrackStatus(gUISoundEmitter, 0, 1);
    gbGameSoundPaused = 0;
    gbRepickStream = 0;
    gbScoreCardSoundOff = 0;
    gbHoleSoundOver = 0;
    gbGameBreakerSoundOn = 0;
    gbSpecialShotHitDue = 0;
    gUnreadCrowdReaction = CROWD_REACTION_NONE;
    gHeldCrowdReaction = CROWD_REACTION_NONE;
    gbSuspenseReactionDone = 0;
    gbCommentWasPlaying = 0;
    gbCrowdFollowsBall = 0;
    gSpecialShotSoundsLeft = 0;
    gbFirstFrameDue = 1;
    gbStartAmbience = 0;
    gbCrowdInMode = 0;
}

// Leaving the front end: stops the music and Gaud_Monitor's work, and forgets the emitters, which go
// with the sound session.
void Gaud_ExitFE(void) {
    Gaud_StopMusic();
    gUISoundEmitter = EMI_NONE;
    gMusicEmitter = EMI_NONE;
    gbMonitorRunning = 0;
}

// Sets up a hole's sounds (GoEntry.c, before play): each view's emitters (the swing and the ball at
// the player, the effects pair gEffectsEmitterOffset either side, the first with HeartBeatLoopCallback), the
// in-game UI sounds (sound 10, gUISoundEmitter), the commentary (sound 5, gCommentaryEmitter), the music or
// ambience (SetStreamingContext) and the crowd pair (sound 7, gCrowdEmitterOffset either side).
// Hole 3 of Skillz gets reverb preset 17 and reverb on the ball's track 0 and the swing's
// tracks 0 to 2. Then resumes the sound and resets the flags; the crowd plays in modes 0-2, 4, 5,
// 10, 18-21 and 23-25 (gbCrowdInMode).
void Gaud_InitHole(void) {
    PlayerSound* pView;
    Player* pPlayer;
    int nViews;
    int nCourse;
    int nMode;
    u8 n;
    int i;
    f32 vPos[3];

    nViews = (gSession.nSplitScreen != 0) + 1;
    nCourse = Game_GetCourse();
    nMode = GM_GetModeType();
    n = Game_GetCurHoleNum();
    pView = gPlayerSounds;
    pPlayer = gPlayers;
    if (gbSoundOptionsApplied == 0) {
        Gaud_SetCommentLevel(0.2f * (s8)gSession.options.nCommentaryVolume);
        Aud_SetOutputmode(2);
        gbSoundOptionsApplied = 1;
    }
    vPos[0] = 0.0f;
    vPos[1] = 0.0f;
    vPos[2] = 0.0f;
    for (i = 0; i < nViews; i++, pPlayer++, pView++) {
        pView->nSwingEmitter = Aud_EmiAdd(1, EMI_ALIAS_NONE, AUD_POSTYPE_ON_SET, AUD_POSMODE_WORLD, NULL);
        Aud_EmiSet3DPos(pView->nSwingEmitter, pPlayer->Pos, NULL, 0);
        pView->nBallEmitter = Aud_EmiAdd(2, EMI_ALIAS_NONE, AUD_POSTYPE_ON_SET, AUD_POSMODE_WORLD, NULL);
        Aud_EmiSet3DPos(pView->nBallEmitter, pPlayer->ball.vPos, NULL, 0);
        Aud_EmiSetTrackStatus(pView->nBallEmitter, 0, 1);
        pView->nEffectsEmitterLeft = Aud_EmiAdd(4, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME,
                                                AUD_POSMODE_VIEW, HeartBeatLoopCallback);
        pView->nEffectsEmitterRight = Aud_EmiAdd(4, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME,
                                                 AUD_POSMODE_VIEW, NULL);
        vPos[0] = -gEffectsEmitterOffset;
        vPos[1] = 0.0f;
        vPos[2] = 0.0f;
        Aud_EmiSet3DPos(pView->nEffectsEmitterLeft, vPos, NULL, 0);
        vPos[0] = gEffectsEmitterOffset;
        Aud_EmiSet3DPos(pView->nEffectsEmitterRight, vPos, NULL, 0);
    }
    vPos[0] = 0.0f;
    vPos[1] = 0.0f;
    vPos[2] = 1.0f;
    gUISoundEmitter = Aud_EmiAdd(10, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    Aud_EmiSet3DPos(gUISoundEmitter, vPos, NULL, 0);
    gGameAudioStreamContext = STM_CONTEXT_NONE;
    gCommentaryEmitter = EMI_NONE;
    gAmbienceEmitter = EMI_NONE;
    gMusicEmitter = EMI_NONE;
    gbStartAmbience = 0;
    vPos[0] = 0.0f;
    vPos[1] = 0.0f;
    vPos[2] = 10.0f;
    gCommentaryEmitter = Aud_EmiAdd(5, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    Aud_EmiSet3DPos(gCommentaryEmitter, vPos, NULL, 0);
    Gaud_SetSfxLevel(0.2f * (s8)gSession.options.nSfxVolume);
    SetStreamingContext();
    gCrowdEmitterRight = Aud_EmiAdd(7, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    vPos[0] = gCrowdEmitterOffset;
    vPos[1] = 0.0f;
    vPos[2] = 0.0f;
    Aud_EmiSet3DPos(gCrowdEmitterRight, vPos, NULL, 0);
    gCrowdEmitterLeft = Aud_EmiAdd(7, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    vPos[0] = -gCrowdEmitterOffset;
    Aud_EmiSet3DPos(gCrowdEmitterLeft, vPos, NULL, 0);
    if (nCourse == COURSE_SKILLZ && n == 2) {
        Aud_MicSetRvbPreset(0, 17);
        Aud_SesTmplOvrTrackRvbMode(2, 0, 1);
        Aud_SesTmplOvrTrackRvbMode(1, 0, 1);
        Aud_SesTmplOvrTrackRvbMode(1, 2, 1);
        Aud_SesTmplOvrTrackRvbMode(1, 1, 1);
    }
    Aud_Pause(0, 0);
    gbFirstFrameDue = 1;
    gbGameSoundPaused = 0;
    gbRepickStream = 0;
    gbScoreCardSoundOff = 0;
    gbHoleSoundOver = 0;
    gbGameBreakerSoundOn = 0;
    gbSpecialShotHitDue = 0;
    gUnreadCrowdReaction = CROWD_REACTION_NONE;
    gHeldCrowdReaction = CROWD_REACTION_NONE;
    gbSuspenseReactionDone = 0;
    gbCommentWasPlaying = 0;
    gbCrowdFollowsBall = 0;
    gSpecialShotSoundsLeft = 0;
    gbCrowdInMode = ((1 << nMode) & (1 << GM_Stroke_mode | 1 << GM_Match_mode | 1 << GM_Skins_mode |
                                    1 << GM_Laddered_mode | 1 << GM_PlayNow_mode | 1 << GM_Replay_mode |
                                    1 << GM_Stableford_mode | 1 << GM_BestBall_mode |
                                    1 << GM_FourBall_mode | 1 << GM_AlternateShot_mode |
                                    1 << GM_PgaTour_mode | 1 << GM_Realtime_mode |
                                    1 << GM_Battle_mode)) != 0;
}

// After a hole's play (GoEntry.c): deletes the ambience emitter (or stops the music) and the
// commentary emitter; stops the crowd, the zoom, the GameBreaker, slow motion, the special shot,
// the top-of-arc build-up, the wind, the rain and the trees; forgets every other emitter
// (Aud_ExitSession frees them) and unmutes. Gaud_Monitor stops until the next hole.
void Gaud_ExitHole(void) {
    int nViews;
    int i;

    nViews = gSession.nSplitScreen ? 2 : 1;
    gbWindRainActorAdded = 0;
    if (gGameAudioStreamContext == STM_CONTEXT_AMBIENCE) {
        Aud_EmiDel(gAmbienceEmitter);
        gAmbienceEmitter = EMI_NONE;
    } else {
        Gaud_StopMusic();
    }
    Aud_EmiDel(gCommentaryEmitter);
    gCommentaryEmitter = EMI_NONE;
    Gaud_ExitCrowdReactionSound();
    Gaud_ExitCamZoom(0);
    Gaud_ExitGameBreaker(0);
    Gaud_ExitSlowMo(0);
    Gaud_ExitSpecialShot(0);
    Gaud_ExitTopOfArcBuildup();
    Gaud_ExitWindSound();
    Gaud_ExitRainSound();
    Gaud_ExitTreeSound();
    for (i = 0; i < nViews; i++) {
        gPlayerSounds[i].nSwingEmitter = EMI_NONE;
        gPlayerSounds[i].nBallEmitter = EMI_NONE;
        gPlayerSounds[i].nEffectsEmitterLeft = EMI_NONE;
        gPlayerSounds[i].nEffectsEmitterRight = EMI_NONE;
        gPlayerSounds[i].nUnread1 = 0;
        gPlayerSounds[i].nUnread2 = 0;
        gPlayerSounds[i].fUnread = 0.0f;
        gPlayerSounds[i].fSwingFrameTime = 0.0f;
        gPlayerSounds[i].tLast = 0;
    }
    gCommentaryEmitter = EMI_NONE;
    gMusicEmitter = EMI_NONE;
    gCrowdEmitterRight = EMI_NONE;
    gCrowdEmitterLeft = EMI_NONE;
    gUnreadEmitter1 = EMI_NONE;
    gUnreadEmitter2 = EMI_NONE;
    gAmbienceEmitter = EMI_NONE;
    gUISoundEmitter = EMI_NONE;
    gFlagEmitter = EMI_NONE;
    gbMonitorRunning = 0;
    Aud_Mute(0, 0);
}

// The hole is over (event 1): UpdateStreaming no longer restarts the ambience (gbHoleSoundOver).
void Gaud_EndHole(void) {
    gbHoleSoundOver = 1;
}

// A swing is about to start (STATEFUNC_SwingInit): resets the swing sound flags, stops the crowd
// reaction and the special shot's sounds, silences every track of the effects pair, deletes the
// flag's sound when the flag is out, and parks the swing emitter at the club head (bone 0x53),
// silent (step 1), for Gaud_UpdtSwing.
void Gaud_InitSwing(u8 nPlayer) {
    PlayerSound* pView;
    Player* pPlayer;
    u8 nId;
    f32 vPos[3];

    pView = &gPlayerSounds[gPlayers[nPlayer].viewControllerID[0]];
    pPlayer = &gPlayers[nPlayer];
    gbSuspenseReactionDone = 0;
    gbSpecialShotHitDue = 0;
    nId = pView->nSwingEmitter;
    gSpecialShotSoundsLeft = 0;
    gbGameBreakerSoundOn = 0;
    gUnreadCrowdReaction = CROWD_REACTION_NONE;
    Gaud_ExitCrowdReactionSound();
    Gaud_ExitSpecialShot(nPlayer);
    Aud_EmiSetAllTrackStatus(pView->nEffectsEmitterLeft, 0);
    Aud_EmiSetAllTrackStatus(pView->nEffectsEmitterRight, 0);
    if (ViewController_GetIndexedViewController(gPlayers[nPlayer].viewControllerID[0])->bFlagOut) {
        Aud_EmiDel(gFlagEmitter);
        gFlagEmitter = EMI_NONE;
    }
    Character_GetBonePos(pPlayer->pCharacterAnim, 0x53, vPos);
    Aud_EmiSet3DPos(nId, vPos, NULL, 0);
    Aud_EmiSetTrackStep(nId, 0, 1, AUD_STEP_IF_NEW);
    pView->fUnread = 0.0f;
    pView->fSwingFrameTime = 1.0f / FRAME_RATE;
    pView->nLastSwingState = 0;
}

// The swish of the club in the backswing and downswing (swing states 1 and 3): its pitch and
// volume follow how fast the club head (bone 0x53) moves.
void Gaud_UpdtSwing(u8 nPlayer) {
    Player* pPlayer;
    PlayerSound* pView;
    u8 nId;
    int nState;
    s32 nLastState;
    f32 fSpeed;
    f32 fPitch;
    f32 fVolume;
    f32 vPos[4];
    f32 vLast[4];

    pPlayer = &gPlayers[nPlayer];
    pView = &gPlayerSounds[pPlayer->viewControllerID[0]];
    nId = pView->nSwingEmitter;
    if (nId != EMI_NONE) {
        Character_GetBonePos(pPlayer->pCharacterAnim, 0x53, vPos);
        Aud_EmiSet3DPos(nId, vPos, vLast, 0);
        nState = pPlayer->swing.nState;
        if (nState == 1 || nState == 3) {
            if (pView->fSwingFrameTime > 0.0f) {
                nLastState = pView->nLastSwingState;
                if (nLastState == 1 && nLastState != nState) {
                    Aud_EmiSetTrackStep(nId, 0, 1, AUD_STEP_IF_NEW);
                } else {
                    fSpeed = LLMath_DistanceBetween3(vPos, vLast) / (FRAME_RATE * pView->fSwingFrameTime);
                    fPitch = fSpeed * gSwishPitchScale;
                    fVolume = fSpeed * gSwishVolumeScale;
                    fPitch = (fPitch <= gSwishMinPitch) ? gSwishMinPitch : fPitch;
                    fPitch = (fPitch <= gSwishMaxPitch) ? fPitch : gSwishMaxPitch;
                    fVolume = (fVolume <= gSwishMinVolume) ? gSwishMinVolume : fVolume;
                    fVolume = (fVolume <= gSwishMaxVolume) ? fVolume : gSwishMaxVolume;
                    if (pPlayer->club > 17) {
                        fVolume *= 0.35f;
                    }
                    if (pPlayer->swing.nState == 1) {
                        fVolume *= 0.35f;
                    }
                    Aud_EmiSetTrackStep(nId, 0, 0, AUD_STEP_IF_NEW);
                    Aud_EmiSetTrackAttenuation(nId, 0, fVolume);
                    Aud_EmiSetTrackPitchFactor(nId, 0, fPitch);
                }
                pView->nLastSwingState = pPlayer->swing.nState;
            }
        } else {
            Aud_EmiSetTrackStep(nId, 0, 1, AUD_STEP_IF_NEW);
        }
        if (gGameEffects.bSlowMo) {
            pView->fSwingFrameTime = gSession.fFrameTime / gGameEffects.fSlowMo;
        } else {
            pView->fSwingFrameTime = gSession.fFrameTime;
        }
    }
}

// The club hits the ball (the swing states, and Gaud_ExitSpecialShot when it was held back). While
// gSpecialShotSoundsLeft counts down after Gaud_InitSpecialShot, plays only the special camera's sound
// (track 4 of the effects pair: range 1, or by camera kind on the last count; SPECIALSWING_SUPER_SWING
// starts slow motion instead). Otherwise the hit sound, track 1 of the swing emitter at the ball: its
// variation range by club (gClubHitSoundSets), its variation by lie (gLieHitSoundVariations; variation
// 5 in modes 22 and 26 when the shot's power is over 1), twice as loud after a special swing camera,
// which adds its whoosh (track 5 of the effects pair). A scripted GameBreaker starts the slow-motion
// sound; otherwise a crowd reaction held back meanwhile plays now. Marks the swing for the crowd
// build-up (gbCrowdFollowsBall).
void Gaud_SwingBallHit(u8 nPlayer) {
    Player* pPlayer;
    PlayerSound* pView;
    TSkeletonAnimation* pClip;
    u64 uName;
    int nKind;
    int nMode;
    u8 nIdSwing;
    u8 nIdA;
    u8 nIdB;
    u8 bRestore;
    u8 n;
    u8 nCrowd;

    pPlayer = &gPlayers[nPlayer];
    pView = &gPlayerSounds[pPlayer->viewControllerID[0]];
    nIdSwing = pView->nSwingEmitter;
    nIdA = pView->nEffectsEmitterLeft;
    nIdB = pView->nEffectsEmitterRight;
    nKind = GolfCamera_GetSpecialSwingType(ViewController_GetCameraControl(pPlayer->viewControllerID[0]));
    bRestore = 1;
    nMode = GM_GetModeType();
    if (GameEffects_IsScriptedMomentOn()) {
        Gaud_InitSlowMo(nPlayer, 0);
        bRestore = 0;
    }
    if (gSpecialShotSoundsLeft > 0) {
        n = 1;
        if (gSpecialShotSoundsLeft == 1) {
            switch (nKind) {
            case SPECIALSWING_3_SWINGS:
                n = 2;
                break;
            case SPECIALSWING_2_SWINGS:
            case SPECIALSWING_3_SWINGS_SLOW_LAST:
                n = 3;
                break;
            case SPECIALSWING_SUPER_SWING:
                nCrowd = 1;
                if (gPlayers[nPlayer].pCharacterAnim != NULL) {
                    pClip = gPlayers[nPlayer].pCharacterAnim->pCurClip;
                    if (pClip != NULL) {
                        // the clip name's first 8 characters as one u64
                        uName = *(u64*)pClip->szName;
                        if (uName == 0x67646C66756C3332ULL || uName == 0x66646C66756C3332ULL) {
                            nCrowd = 2;
                        }
                    }
                }
                Gaud_InitSlowMo(nPlayer, nCrowd);
                break;
            default:
                n = 0;
                break;
            }
        }
        if (n) {
            Aud_EmiSetTrackVarRange(nIdA, 4, n);
            Aud_EmiSetTrackVarRange(nIdB, 4, n);
            Aud_EmiSetTrackStatus(nIdA, 4, 1);
            Aud_EmiSetTrackStatus(nIdB, 4, 1);
        }
        gSpecialShotSoundsLeft--;
        return;
    }
    if (gbSpecialShotHitDue) {
        if (nKind == SPECIALSWING_SUPER_SWING) {
            Aud_EmiSetTrackVarRange(nIdA, 5, 2);
            Aud_EmiSetTrackVarRange(nIdB, 5, 2);
        } else {
            Aud_EmiSetTrackVarRange(nIdA, 5, 0);
            Aud_EmiSetTrackVarRange(nIdB, 5, 0);
        }
        Aud_EmiSetTrackAttenuation(nIdSwing, 1, 2.0f);
        Aud_EmiSetTrackStatus(nIdA, 5, 1);
        Aud_EmiSetTrackStatus(nIdB, 5, 1);
        gbSpecialShotHitDue = 0;
    } else {
        Aud_EmiSetTrackAttenuation(nIdSwing, 1, 1.0f);
    }
    Aud_EmiSet3DPos(nIdSwing, pPlayer->ball.vPos, NULL, 0);
    Aud_EmiSetTrackVarRange(nIdSwing, 1, gClubHitSoundSets[pPlayer->club]);
    if ((nMode == GM_LongDrive_mode || nMode == GM_LongDriveRace_mode)
        && SW_vGetNonPowerAttributeAffectedShotPower(nPlayer) > 1.0f) {
        Aud_EmiSetTrackVariation(nIdSwing, 1, 5);
    } else {
        Aud_EmiSetTrackVariation(nIdSwing, 1, gLieHitSoundVariations[pPlayer->ball.nLie]);
    }
    Aud_EmiSetTrackStatus(nIdSwing, 1, 1);
    if (bRestore && gHeldCrowdReaction != CROWD_REACTION_NONE) {
        Gaud_InitCrowdReactionSound(gHeldCrowdReaction, 1);
        gHeldCrowdReaction = CROWD_REACTION_NONE;
        gbGameBreakerSoundOn = 0;
    }
    gbCrowdFollowsBall = 1;
    pView->tLast = TI_sReadCounter(TI_COUNTER_GAME);
}

// The ball lands or bounces (event.c's events 35 to 38): the impact sound of the surface it hit
// (its soundID, a step of the ball emitter), louder the faster the ball ((0.03 x speed) squared,
// at most 1; water always 1), none when too soft (0.1) or within 0.2 s of the last one.
// On hole 3 of Skillz a surface with a swing sound plays that instead, under EMI_ALIAS_SKILLZ_HOLE3, at
// up to twice the volume. In the long-drive modes (22, 26) the bonus fairway has a sound of its own
// too (GameMode26_PlayBonusFairwaySound). Always ends the top-of-arc build-up.
void Gaud_BallBounce(u8 nPlayer) {
    Player* pPlayer;
    PlayerSound* pView;
    const TGD_MaterialInfo* pSurface;
    u64 tNow;
    f32 fElapsed;
    f32 fSpeed;
    f32 fVolume;
    u8 nId;

    pPlayer = &gPlayers[nPlayer];
    pSurface = pPlayer->ball.pHitSurface;
    pView = &gPlayerSounds[pPlayer->viewControllerID[0]];
    tNow = TI_sReadCounter(TI_COUNTER_GAME);
    fElapsed = TI_fConvertTimeDifToSeconds(tNow, pView->tLast);
    pView->tLast = tNow;
    if ((pPlayer->ball.nCollideCount == 0
         || (pPlayer->ball.nCollideCount > 0 && fElapsed >= 0.2f))
        && pSurface != NULL) {
        fSpeed = pPlayer->ball.fSpeed;
        if (fSpeed < 0.0f) {
            fSpeed = -fSpeed;
        }
        fVolume = gBounceVolumeScale * fSpeed;
        fVolume = fVolume * fVolume;
        if (fVolume > 0.1f) {
            if (Game_GetCourse() == COURSE_SKILLZ && Game_GetCurHoleNum() == 2
                && pSurface->uiSwingSoundID != 0) {
                fVolume *= 2.0f;
                if (fVolume > 2.0f) {
                    fVolume = 2.0f;
                }
                Aud_EmiAliasSet3DPos(EMI_ALIAS_SKILLZ_HOLE3, pPlayer->ball.vPos, NULL, 0);
                Aud_EmiAliasSetTrackStep(EMI_ALIAS_SKILLZ_HOLE3, 0, pSurface->uiSwingSoundID - 1,
                                         AUD_STEP_ALWAYS);
                Aud_EmiAliasSetTrackAttenuation(EMI_ALIAS_SKILLZ_HOLE3, 0, fVolume);
            } else {
                nId = gPlayerSounds[pPlayer->viewControllerID[0]].nBallEmitter;
                if (pSurface->soundID == MATERIAL_SOUND_WATER) {
                    fVolume = 1.0f;
                }
                if (fVolume > 1.0f) {
                    fVolume = 1.0f;
                }
                Aud_EmiSet3DPos(nId, pPlayer->ball.vPos, NULL, 0);
                Aud_EmiSetTrackStep(nId, 0, pSurface->soundID, AUD_STEP_ALWAYS);
                Aud_EmiSetTrackAttenuation(nId, 0, fVolume);
            }
            if (GM_GetModeType() == GM_LongDriveRace_mode || GM_GetModeType() == GM_LongDrive_mode) {
                GameMode26_PlayBonusFairwaySound(nPlayer);
            }
        }
    }
    Gaud_ExitTopOfArcBuildup();
}

void Gaud_BallStopped(u8 nPlayer) {
    Emotion_ResetSuspenseMeter(nPlayer);
    ExitCrowdBuildup();
    Gaud_ExitTopOfArcBuildup();
}

// The ball drops in the cup (event 33): one of two cup sounds at random (steps 0x1A and 0x1C of the
// ball emitter), at twice the volume, at the ball.
void Gaud_BallInCup(u8 nPlayer) {
    Player* pPlayer;
    u8 nId;
    u8 nRand;

    pPlayer = &gPlayers[nPlayer];
    nId = gPlayerSounds[pPlayer->viewControllerID[0]].nBallEmitter;
    Aud_EmiSet3DPos(nId, pPlayer->ball.vPos, NULL, 0);
    Aud_EmiSetTrackAttenuation(nId, 0, 2.0f);
    nRand = Misc_RandFunc(RANDOM_AUDIO) & 1;   // one of two sounds at random
    Aud_EmiSetTrackStep(nId, 0, nRand == 0 ? 0x1A : 0x1C, AUD_STEP_ALWAYS);
}

// The ball hits the flagstick (event 38): step 0x17 of the ball emitter at full volume, at the
// ball.
void Gaud_BallHitPole(u8 nPlayer) {
    Player* pPlayer;
    u8 nId;

    pPlayer = &gPlayers[nPlayer];
    nId = gPlayerSounds[pPlayer->viewControllerID[0]].nBallEmitter;
    Aud_EmiSet3DPos(nId, pPlayer->ball.vPos, NULL, 0);
    Aud_EmiSetTrackAttenuation(nId, 0, 1.0f);
    Aud_EmiSetTrackStep(nId, 0, 0x17, AUD_STEP_ALWAYS);
}

// The ball hits a world object, a target game's target (event 39): the same sound as
// Gaud_BallHitPole (step 0x17 of the ball emitter, full volume).
void Gaud_BallHitMetalTarget(u8 nPlayer) {
    Player* pPlayer;
    u8 nId;

    pPlayer = &gPlayers[nPlayer];
    nId = gPlayerSounds[pPlayer->viewControllerID[0]].nBallEmitter;
    Aud_EmiSet3DPos(nId, pPlayer->ball.vPos, NULL, 0);
    Aud_EmiSetTrackAttenuation(nId, 0, 1.0f);
    Aud_EmiSetTrackStep(nId, 0, 0x17, AUD_STEP_ALWAYS);
}

// The camera-shake sound: variation range 3 of track 1 on the player's view's effects pair. With
// bLimit at most once every 300 frames.
void Gaud_CameraShake(u8 nPlayer, u8 bLimit) {
    Player* pPlayer;
    u8 nIdA;
    u8 nIdB;

    pPlayer = &gPlayers[nPlayer];
    nIdA = gPlayerSounds[pPlayer->viewControllerID[0]].nEffectsEmitterLeft;
    nIdB = gPlayerSounds[pPlayer->viewControllerID[0]].nEffectsEmitterRight;
    if (!bLimit || gCameraShakeSoundFrame == 0 || gCameraShakeSoundFrame + 300 < gSession.nFrameCount) {
        gCameraShakeSoundFrame = gSession.nFrameCount;
        Aud_EmiSetTrackVarRange(nIdA, 1, 3);
        Aud_EmiSetTrackVarRange(nIdB, 1, 3);
        Aud_EmiSetTrackStatus(nIdA, 1, 1);
        Aud_EmiSetTrackStatus(nIdB, 1, 1);
    }
}

// A UI script command's sound: the camera-shake sound (range 3 of track 1) on view 0's effects
// pair, with no limit.
void Gaud_TextFall(void) {
    u8 nIdA;
    u8 nIdB;

    nIdA = gPlayerSounds[0].nEffectsEmitterLeft;
    nIdB = gPlayerSounds[0].nEffectsEmitterRight;
    Aud_EmiSetTrackVarRange(nIdA, 1, 3);
    Aud_EmiSetTrackVarRange(nIdB, 1, 3);
    Aud_EmiSetTrackStatus(nIdA, 1, 1);
    Aud_EmiSetTrackStatus(nIdB, 1, 1);
}

// Plays text ditty n (variation range n of track 7 on view 0's two emitters); a UI script command
// picks n.
void Gaud_PlayTextDitty(int n) {
    u8 nIdA;
    u8 nIdB;

    nIdA = gPlayerSounds[0].nEffectsEmitterLeft;
    nIdB = gPlayerSounds[0].nEffectsEmitterRight;
    Aud_EmiSetTrackVarRange(nIdA, 7, n);
    Aud_EmiSetTrackVarRange(nIdB, 7, n);
    Aud_EmiSetTrackStatus(nIdA, 7, 1);
    Aud_EmiSetTrackStatus(nIdB, 7, 1);
}

// Starts the shot clock's ticking (track 1 of EMI_ALIAS_TARGET_GAMES); the timed target game starts it
// for the last 10 seconds.
void Gaud_StartShotClock(void) {
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 1, 1);
}

// Stops the shot clock's ticking (track 1 of EMI_ALIAS_TARGET_GAMES): when added time lifts a player's clock
// back above 10 seconds, when the time runs out, and when a target game ends a shot.
void Gaud_StopShotClock(void) {
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 1, 0);
}

// The target games' points sound (variation range 0 of EMI_ALIAS_TARGET_GAMES's track 0): modes 13, 16 and 17
// play it when a ball that lands off the targets (surface below 0x85) still pays points.
void Gaud_MoneyAward(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 0);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// The target games' bullseye sound (variation range 1 of EMI_ALIAS_TARGET_GAMES's track 0): a ball in a
// target's centre (modes 13 to 17).
void Gaud_BullsEye(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 1);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// The target games' multiplier sound (variation range 2 of EMI_ALIAS_TARGET_GAMES's track 0):
// GameMode_SkillZoneBase.c plays it when a player's shotmultiplier (2, 3 or 5) is above 1.
void Gaud_MultiplierBonus(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 2);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// The target games' ring sound (variation range 3 of EMI_ALIAS_TARGET_GAMES's track 0): a ball on a
// target but outside its centre (modes 13 to 17).
void Gaud_ScoreInRing(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 3);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// Mode 15 (HORSE on the targets): variation range 4 of EMI_ALIAS_TARGET_GAMES's track 0, played when a UI
// command voids the current shot (GameModeSkillZoneHorse_ShotClockOut) and the leader's opponent
// takes a letter.
void Gaud_LetterForfeit(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 4);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// The target games' closed-target sound (variation range 6 of EMI_ALIAS_TARGET_GAMES's track 0): the
// ball found a target that pays nothing any more, already paid 4 times (modes 13 and 16) or held at the
// best closeness (mode 14).
void Gaud_TargetClosedOut(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 6);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// Mode 15 (HORSE on the targets): variation range 7 of EMI_ALIAS_TARGET_GAMES's track 0, played when a player
// misses the leader's target, or matches it too far out, and takes a letter.
void Gaud_LetterGained(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 7);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// Event 45's sound, empty; nPlayer is unused.
void Gaud_Tappa(u8 nPlayer) {
}

// Event 46's sound, empty; nPlayer is unused.
void Gaud_Spina(u8 nPlayer) {
}

// The power boost's feedback (event 47, when the swing has a power boost and a club 0 to 5): track
// 2 of the player's swing emitter.
void Gaud_PlayTappaFeedback(u8 nPlayer) {
    u8 nId;

    nId = gPlayerSounds[gPlayers[nPlayer].viewControllerID[0]].nSwingEmitter;
    if (nId != EMI_NONE) {
        Aud_EmiSetTrackStatus(nId, 2, 1);
    }
}

// The GameBreaker starts: the heartbeat (track 2 of the player's view's effects pair;
// HeartBeatLoopCallback rumbles its first beat), the high half of the channels muted, and the
// flag's, crowd and ambience emitters silenced. b also starts the slow-motion
// sound. Nothing while it is already on (gbGameBreakerSoundOn) or the sound is paused (gbGameSoundPaused,
// Gaud_Pause).
void Gaud_InitGameBreaker(u8 nPlayer, u8 b) {
    PlayerSound* pView;

    pView = &gPlayerSounds[gPlayers[nPlayer].viewControllerID[0]];
    if (gbGameSoundPaused || gbGameBreakerSoundOn) return;
    HeartBeatLoopCallback(pView->nEffectsEmitterLeft, 2, AUD_TRKCB_LOOPED);
    Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 2, 1);
    Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 2, 1);
    Aud_Mute(0, 1);
    Aud_EmiSetTrackAttenuation(gFlagEmitter, 0, 0.0f);
    Aud_EmiSetTrackAttenuation(gCrowdEmitterRight, 0, 0.0f);
    Aud_EmiSetTrackAttenuation(gCrowdEmitterRight, 1, 0.0f);
    Aud_EmiSetTrackAttenuation(gCrowdEmitterRight, 2, 0.0f);
    Aud_EmiSetTrackAttenuation(gCrowdEmitterRight, 3, 0.0f);
    Aud_EmiSetTrackAttenuation(gCrowdEmitterRight, 4, 0.0f);
    Aud_EmiSetTrackAttenuation(gCrowdEmitterRight, 5, 0.0f);
    Aud_EmiSetTrackAttenuation(gCrowdEmitterLeft, 0, 0.0f);
    Aud_EmiSetTrackAttenuation(gCrowdEmitterLeft, 1, 0.0f);
    Aud_EmiSetTrackAttenuation(gCrowdEmitterLeft, 2, 0.0f);
    Aud_EmiSetTrackAttenuation(gCrowdEmitterLeft, 3, 0.0f);
    Aud_EmiSetTrackAttenuation(gCrowdEmitterLeft, 4, 0.0f);
    Aud_EmiSetTrackAttenuation(gCrowdEmitterLeft, 5, 0.0f);
    Aud_EmiSetTrackAttenuation(gAmbienceEmitter, 0, 0.0f);
    if (b) {
        Gaud_InitSlowMo(nPlayer, 0);
    }
    gbGameBreakerSoundOn = 1;
}

// The GameBreaker ends: the heartbeat stops, the channels are unmuted, the flag's and ambience
// emitters go back to full and the crowd to gCrowdVolume, and a crowd reaction held back meanwhile
// (gHeldCrowdReaction) plays. Nothing while the sound is paused (gbGameSoundPaused, Gaud_Pause).
void Gaud_ExitGameBreaker(u8 nPlayer) {
    PlayerSound* pView;

    pView = &gPlayerSounds[gPlayers[nPlayer].viewControllerID[0]];
    if (gbGameSoundPaused == 0) {
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 2, 0);
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 2, 0);
        Aud_Mute(0, 0);
        Aud_EmiSetTrackAttenuation(gFlagEmitter, 0, 1.0f);
        Aud_EmiSetTrackAttenuation(gCrowdEmitterRight, 0, gCrowdVolume);
        Aud_EmiSetTrackAttenuation(gCrowdEmitterRight, 1, gCrowdVolume);
        Aud_EmiSetTrackAttenuation(gCrowdEmitterRight, 2, gCrowdVolume);
        Aud_EmiSetTrackAttenuation(gCrowdEmitterRight, 3, gCrowdVolume);
        Aud_EmiSetTrackAttenuation(gCrowdEmitterRight, 4, gCrowdVolume);
        Aud_EmiSetTrackAttenuation(gCrowdEmitterRight, 5, gCrowdVolume);
        Aud_EmiSetTrackAttenuation(gCrowdEmitterLeft, 0, gCrowdVolume);
        Aud_EmiSetTrackAttenuation(gCrowdEmitterLeft, 1, gCrowdVolume);
        Aud_EmiSetTrackAttenuation(gCrowdEmitterLeft, 2, gCrowdVolume);
        Aud_EmiSetTrackAttenuation(gCrowdEmitterLeft, 3, gCrowdVolume);
        Aud_EmiSetTrackAttenuation(gCrowdEmitterLeft, 4, gCrowdVolume);
        Aud_EmiSetTrackAttenuation(gCrowdEmitterLeft, 5, gCrowdVolume);
        Aud_EmiSetTrackAttenuation(gAmbienceEmitter, 0, 1.0f);
        gbGameBreakerSoundOn = 0;
        if (gHeldCrowdReaction != CROWD_REACTION_NONE) {
            Gaud_InitCrowdReactionSound(gHeldCrowdReaction, 1);
            gHeldCrowdReaction = CROWD_REACTION_NONE;
        }
    }
}

// The zoom camera's sound: track 0 of the player's view's emitters 2 and 3, until Gaud_ExitCamZoom.
void Gaud_InitCamZoom(u8 nPlayer) {
    PlayerSound* pView;

    pView = &gPlayerSounds[gPlayers[nPlayer].viewControllerID[0]];
    Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 0, 1);
    Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 0, 1);
}

// Stops the zoom camera's sound (track 0 of the player's view's effects pair) that Gaud_InitCamZoom
// started.
void Gaud_ExitCamZoom(u8 nPlayer) {
    PlayerSound* pView;

    pView = &gPlayerSounds[gPlayers[nPlayer].viewControllerID[0]];
    Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 0, 0);
    Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 0, 0);
}

// A special swing camera starts (view 0's, View.nSpecialSwingType). Outside speed golf (modes 6 to 8)
// it mutes the high channels and, by kind, plays a swoosh (a variation range of track 1 on view 0's
// emitters 2 and 3), the slow-motion sound or the heartbeat camera's; gSpecialShotSoundsLeft tells
// Gaud_SwingBallHit what to play on the next swing sounds.
void Gaud_InitSpecialShot(u8 nPlayer) {
    PlayerSound* pView;
    int nKind;
    u8 bPlay;
    u8 n;

    pView = &gPlayerSounds[0];
    nKind = GolfCamera_GetSpecialSwingType(ViewController_GetCameraControl(0));
    bPlay = 1;
    n = 0;
    if (GM_GetModeType() < GM_SpeedGolfMatch_mode || GM_GetModeType() > GM_SpeedGolf_mode) {
        Aud_Mute(0, 1);
        switch (nKind) {
        case SPECIALSWING_MATRIX:
        case SPECIALSWING_MATRIX_REVERSE:
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_SUPER_ZOOM:
        case SPECIALSWING_SUPER_ZOOM_REVERSE:
            n = 2;
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_SLOW_BACKSWING:
        case SPECIALSWING_SLOW_DOWNSWING:
            Gaud_InitSlowMo(nPlayer, 2);
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_3SCREEN:
            bPlay = 0;
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_HEART_BEAT:
            Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 2, 1);
            Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 2, 1);
            Aud_EmiSetTrackVarRange(pView->nEffectsEmitterLeft, 6, 5);
            Aud_EmiSetTrackVarRange(pView->nEffectsEmitterRight, 6, 5);
            Aud_EmiSetTrackVariation(pView->nEffectsEmitterLeft, 6, 0);
            Aud_EmiSetTrackVariation(pView->nEffectsEmitterRight, 6, 1);
            Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 6, 1);
            Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 6, 1);
            Gaud_InitSlowMo(nPlayer, 2);
            bPlay = 0;
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_9SCREEN:
            bPlay = 0;
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_MATRIX_LONG:
            n = 1;
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_3_SWINGS:
        case SPECIALSWING_3_SWINGS_SLOW_LAST:
        case SPECIALSWING_SUPER_SWING:
            bPlay = 0;
            gSpecialShotSoundsLeft = 3;
            break;
        case SPECIALSWING_2_SWINGS:
            bPlay = 0;
            gSpecialShotSoundsLeft = 2;
            break;
        default:
            bPlay = 0;
            gSpecialShotSoundsLeft = 0;
            break;
        }
        if (bPlay) {
            Aud_EmiSetTrackVarRange(pView->nEffectsEmitterLeft, 1, n);
            Aud_EmiSetTrackVarRange(pView->nEffectsEmitterRight, 1, n);
            Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 1, 1);
            Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 1, 1);
        }
        gbSpecialShotHitDue = 1;
    }
}

// For the comic-book camera (SPECIALSWING_3SCREEN and SPECIALSWING_9SCREEN), the sound of panel n:
// variation range n (n + 4 for three panels) of track 6 on the view's emitters 2 and 3.
void Gaud_UpdtSpecialShot(u8 nPlayer, u8 n) {
    PlayerSound* pView;

    pView = &gPlayerSounds[gPlayers[nPlayer].viewControllerID[0]];
    switch (GolfCamera_GetSpecialSwingType(ViewController_GetCameraControl(0))) {
    case SPECIALSWING_3SCREEN:
        n += 4;
        // fall through
    case SPECIALSWING_9SCREEN:
        Aud_EmiSetTrackVarRange(pView->nEffectsEmitterLeft, 6, n);
        Aud_EmiSetTrackVarRange(pView->nEffectsEmitterRight, 6, n);
        Aud_EmiSetTrackVariation(pView->nEffectsEmitterLeft, 6, 0);
        Aud_EmiSetTrackVariation(pView->nEffectsEmitterRight, 6, 1);
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 6, 1);
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 6, 1);
        break;
    }
}

// The special swing camera ends (outside speed golf): unmutes, stops track 1 (and the heartbeat
// camera's track 2) of the view's emitters 2 and 3, and plays the swing sound if it is still due
// (gbSpecialShotHitDue).
void Gaud_ExitSpecialShot(u8 nPlayer) {
    PlayerSound* pView;
    int nKind;

    pView = &gPlayerSounds[gPlayers[nPlayer].viewControllerID[0]];
    nKind = GolfCamera_GetSpecialSwingType(ViewController_GetCameraControl(0));
    if (GM_GetModeType() < GM_SpeedGolfMatch_mode || GM_GetModeType() > GM_SpeedGolf_mode) {
        Aud_Mute(0, 0);
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 1, 0);
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 1, 0);
        if (nKind == SPECIALSWING_HEART_BEAT) {
            Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 2, 0);
            Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 2, 0);
        }
        if (gbSpecialShotHitDue) {
            Gaud_SwingBallHit(nPlayer);
        }
    }
}

// Slow motion's sound: variation range n of track 3 on the player's view's emitters 2 and 3 (not in
// speed golf, modes 6 to 8).
static void Gaud_InitSlowMo(u8 nPlayer, u8 n) {
    PlayerSound* pView;

    pView = &gPlayerSounds[gPlayers[nPlayer].viewControllerID[0]];
    if (GM_GetModeType() < GM_SpeedGolfMatch_mode || GM_GetModeType() > GM_SpeedGolf_mode) {
        Aud_EmiSetTrackVarRange(pView->nEffectsEmitterLeft, 3, n);
        Aud_EmiSetTrackVarRange(pView->nEffectsEmitterRight, 3, n);
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 3, 1);
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 3, 1);
    }
}

// Stops the slow-motion sound (track 3 of the player's view's effects pair), outside speed golf
// (modes 6 to 8).
static void Gaud_ExitSlowMo(u8 nPlayer) {
    PlayerSound* pView;

    pView = &gPlayerSounds[gPlayers[nPlayer].viewControllerID[0]];
    if (GM_GetModeType() < GM_SpeedGolfMatch_mode || GM_GetModeType() > GM_SpeedGolf_mode) {
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 3, 0);
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 3, 0);
    }
}

// Plays crowd reaction nMusic (a variation range of tracks 0 and 1 on both crowd emitters) and
// keeps it in gUnreadCrowdReaction, after stopping both crowd build-ups (ExitCrowdBuildup,
// Gaud_ExitTopOfArcBuildup). During the GameBreaker or a special shot it is kept in gHeldCrowdReaction
// instead and played when that ends. A second argument of 1 also clears gbCrowdFollowsBall, which the
// crowd build-up needs.
void Gaud_InitCrowdReactionSound(int nMusic, int a) {
    u8 n = nMusic;

    ExitCrowdBuildup();
    Gaud_ExitTopOfArcBuildup();
    if (a == 1) {
        gbCrowdFollowsBall = 0;
    }
    if (gbGameBreakerSoundOn || gbSpecialShotHitDue) {
        gHeldCrowdReaction = nMusic;
        return;
    }
    Aud_EmiSetTrackVarRange(gCrowdEmitterRight, 0, n);
    Aud_EmiSetTrackVarRange(gCrowdEmitterRight, 1, n);
    Aud_EmiSetTrackVarRange(gCrowdEmitterLeft, 0, n);
    Aud_EmiSetTrackVarRange(gCrowdEmitterLeft, 1, n);
    Aud_EmiSetTrackStatus(gCrowdEmitterRight, 0, 1);
    Aud_EmiSetTrackStatus(gCrowdEmitterRight, 1, 1);
    Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 0, 1);
    Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 1, 1);
    gUnreadCrowdReaction = nMusic;
}

// Stops the crowd: both build-ups and the reaction (tracks 0 and 1 of both crowd emitters), in a
// mode with a crowd (gbCrowdInMode).
void Gaud_ExitCrowdReactionSound(void) {
    if (gbCrowdInMode) {
        ExitCrowdBuildup();
        Gaud_ExitTopOfArcBuildup();
        Aud_EmiSetTrackStatus(gCrowdEmitterRight, 0, 0);
        Aud_EmiSetTrackStatus(gCrowdEmitterRight, 1, 0);
        Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 0, 0);
        Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 1, 0);
    }
}

// A quick cheer from the crowd at once (UI script commands): crowd reaction 2 on tracks 0 and 1 of
// both crowd emitters, in a mode with a crowd. Unlike Gaud_InitCrowdReactionSound it is never held
// back.
void Gaud_FireQuickCheer(void) {
    if (gbCrowdInMode) {
        Aud_EmiSetTrackVarRange(gCrowdEmitterRight, 0, 2);
        Aud_EmiSetTrackVarRange(gCrowdEmitterRight, 1, 2);
        Aud_EmiSetTrackVarRange(gCrowdEmitterLeft, 0, 2);
        Aud_EmiSetTrackVarRange(gCrowdEmitterLeft, 1, 2);
        Aud_EmiSetTrackStatus(gCrowdEmitterRight, 0, 1);
        Aud_EmiSetTrackStatus(gCrowdEmitterRight, 1, 1);
        Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 0, 1);
        Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 1, 1);
    }
}

// The crowd's rising anticipation as the ball in flight comes within 40 of the pin (emotion.c
// Emotion_UpdateSuspenseMeter): tracks 4 and 5 of both crowd emitters, after stopping the crowd
// reaction unless ball.bLanded is set. Not during the GameBreaker or in a mode without a crowd.
void Gaud_InitTopOfArcBuildup(void) {
    if (gbGameBreakerSoundOn || !gbCrowdInMode) return;
    if (gPlayers[gCurrentPlayer].ball.bLanded == 0) {
        Gaud_ExitCrowdReactionSound();
    }
    Aud_EmiSetTrackStatus(gCrowdEmitterRight, 4, 1);
    Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 4, 1);
    Aud_EmiSetTrackStatus(gCrowdEmitterRight, 5, 1);
    Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 5, 1);
}

// Stops the top-of-arc build-up (tracks 4 and 5 of both crowd emitters), in a mode with a crowd:
// the ball left the pin's range, landed or stopped, or a crowd reaction starts.
void Gaud_ExitTopOfArcBuildup(void) {
    if (gbCrowdInMode) {
        Aud_EmiSetTrackStatus(gCrowdEmitterRight, 4, 0);
        Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 4, 0);
        Aud_EmiSetTrackStatus(gCrowdEmitterRight, 5, 0);
        Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 5, 0);
    }
}

// The wind, when gpGame->bAllowEnvironmentSounds: EMI_ALIAS_WIND_RAIN's track 0, and its track 1 at
// variation range n (FirstFrameInit passes the wind option).
static void Gaud_InitWindSound(int n) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_WIND_RAIN, 0, 1);
        Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_WIND_RAIN, 1, n);
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_WIND_RAIN, 1, 1);
    }
}

// Stops the wind (EMI_ALIAS_WIND_RAIN's tracks 0 and 1), when gpGame->bAllowEnvironmentSounds.
static void Gaud_ExitWindSound(void) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_WIND_RAIN, 0, 0);
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_WIND_RAIN, 1, 0);
    }
}

// The trees in the wind, when gpGame->bAllowEnvironmentSounds: sets EMI_ALIAS_TREES's track 0 to variation
// range n (FirstFrameInit passes the wind option) and switches its track 1 on.
static void Gaud_InitTreeSound(int n) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TREES, 0, n);
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TREES, 1, 1);
    }
}

// Stops the trees (EMI_ALIAS_TREES's track 1), when gpGame->bAllowEnvironmentSounds.
static void Gaud_ExitTreeSound(void) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TREES, 1, 0);
    }
}

// The rain, when gpGame->bAllowEnvironmentSounds: EMI_ALIAS_WIND_RAIN's track 2 at variation range
// 3 x fAmount (the course's rain strength, Weather_GetRainStrength), at most 2.
static void Gaud_InitRainSound(f32 fAmount) {
    u32 n;

    n = (u8)(int)(3.0f * fAmount);
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_WIND_RAIN, 2, (n <= 2) ? n : 2);
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_WIND_RAIN, 2, 1);
    }
}

// Stops the rain, when gpGame->bAllowEnvironmentSounds: EMI_ALIAS_WIND_RAIN's track 2, and the ambience's
// track 2 when the ambience streams.
static void Gaud_ExitRainSound(void) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_WIND_RAIN, 2, 0);
        if (gGameAudioStreamContext == STM_CONTEXT_AMBIENCE) {
            Aud_EmiSetTrackStatus(gAmbienceEmitter, 2, 0);
        }
    }
}

// Switches the game's sounds off while the scorecard shows (bOff 1: GUI_BetweenHolesScorecard,
// GUI_EndOfGameScorecard) and back on (GUI_PauseMenuClosed). Off stops the ambience's tracks, the
// music, the crowd and the GameBreaker; on only re-picks and restarts the music, and only with
// bMusic. Nothing when it is already in that state.
void Gaud_OnScoreCard(u8 bOff, u8 bMusic) {
    if (gbScoreCardSoundOff ^ bOff) {
        gbScoreCardSoundOff = bOff;
        if (bOff) {
            StopAmbientStreamer(0);
            Gaud_StopMusic();
            Gaud_ExitCrowdReactionSound();
            Gaud_ExitGameBreaker(0);
            return;
        }
        if (bMusic) {
            SetStreamingContext();
            StartBackgroundMusic();
        }
    }
}

// Pauses (bOn 1) or resumes the game's sound for the pause menu; pausing plays the pause sound
// (Gaud_PlayGameUISound, step 1), resuming re-picks the stream at the next Gaud_Monitor (gbRepickStream).
// The engine is left alone while Gaud_OnScoreCard has the sound off. Nothing when it is already in that
// state.
void Gaud_Pause(u8 bOn) {
    if ((gbGameSoundPaused ^ bOn) != 0) {
        gbGameSoundPaused = bOn;
        if (gbScoreCardSoundOff == 0) {
            Aud_Pause(bOn, 0);
            if (bOn) {
                Gaud_PlayGameUISound(0, 1);
            } else {
                gbRepickStream = 1;
            }
        }
    }
}

// Plays UI sound n: step n of the UI sound emitter's track 0 (gUISoundEmitter). a is unused. A UI
// script command (GameUICommands.c GM_vPlayUISound) and Gaud_Pause (n 1, the pause sound) call it.
void Gaud_PlayGameUISound(u8 a, int n) {
    Aud_EmiSetTrackStep(gUISoundEmitter, 0, n, AUD_STEP_ALWAYS);
}

// Plays menu sound n on the UI sound emitter (gUISoundEmitter): n 1 and 6 are steps 0 and 1 of its
// track 1, the others steps of its track 0 (callers pick 11 to 18 at random for a random one).
void Gaud_PlayUISound(s32 n) {
    switch (n) {
    case 1:
        Aud_EmiSetTrackStep(gUISoundEmitter, 1, 0, AUD_STEP_ALWAYS);
        break;
    case 6:
        Aud_EmiSetTrackStep(gUISoundEmitter, 1, 1, AUD_STEP_ALWAYS);
        break;
    default:
        Aud_EmiSetTrackStep(gUISoundEmitter, 0, n, AUD_STEP_ALWAYS);
        break;
    }
}

// The long-drive contests' sounds: script 0 plays variation range n on track nTrack of EMI_ALIAS_LONG_DRIVE,
// script 1 steps track 0 of EMI_ALIAS_LONG_DRIVE_STEPPED to n. bLoop and nPan are not read.
void Gaud_LongDriveUi_Play(s32 nKind, int nTrack, int n, int bLoop, int nPan) {
    switch (nKind) {
    case 0:
        Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_LONG_DRIVE, nTrack, n);
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_LONG_DRIVE, nTrack, 1);
        break;
    case 1:
        Aud_EmiAliasSetTrackStep(EMI_ALIAS_LONG_DRIVE_STEPPED, 0, n, AUD_STEP_ALWAYS);
        break;
    }
}

// Stops what Gaud_LongDriveUi_Play started with script 0; script 1 has nothing to stop. n
// (the range) is not read.
void Gaud_LongDriveUi_Stop(s32 nKind, int nTrack, int n) {
    switch (nKind) {
    case 0:
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_LONG_DRIVE, nTrack, 0);
        break;
    case 1:
        break;
    }
}

s32 Gaud_RewardCommentaryIsPlaying(void) {
    return Gaud_GetCommentStatus();
}

// Plays track b of music play list a on the music emitter (track 0, streamed) and shows the song's
// names; only while music is what streams (STM_CONTEXT_MUSIC).
void Gaud_StartMusic(int a, int b) {
    if (gGameAudioStreamContext == STM_CONTEXT_MUSIC) {
        Aud_EmiSetTrackStream(gMusicEmitter, 0, a, b, COMMENT_PLAY_NOW);
        Aud_EmiSetTrackStatus(gMusicEmitter, 0, 1);
        UI_EATraxShowSong(1, b);
    }
}

// Stops the background music; nothing when the ambience is what is streaming.
void Gaud_StopMusic(void) {
    if (gGameAudioStreamContext == STM_CONTEXT_MUSIC) {
        Aud_EmiSetTrackStatus(gMusicEmitter, 0, 0);
        gGameAudioStreamContext = STM_CONTEXT_NONE;
    }
}

// Whether music plays: music is what streams (STM_CONTEXT_MUSIC) and the music emitter's track
// 0 is on.
u8 Gaud_GetMusicStatus(void) {
    int bResult;

    bResult = 0;
    if (gGameAudioStreamContext == STM_CONTEXT_MUSIC && Aud_EmiGetTrackStatus(gMusicEmitter, 0)) {
        bResult = 1;
    }
    return bResult;
}

// Starts the front end's music again: re-picks the stream (SetStreamingContext). bFirstTime
// is not read.
void Gaud_StartFEMusic(int bFirstTime) {
    SetStreamingContext();
}

// Plays commentary line nMsg of playlist nKind on the commentary emitter (gCommentaryEmitter), unless the
// commentary volume option is 0. Within 15 frames of Gaud_StopComment the line is queued, and
// Gaud_Cycle plays it when the wait runs out.
void Gaud_StartComment(int nKind, int nMsg, TCommentPlayMode mode) {
    if ((s8)gSession.options.nCommentaryVolume != 0) {
        if (gCommentWaitFrames != 0) {
            gQueuedCommentPlayList = nKind;
            gbCommentQueued = 1;
            gQueuedCommentID = nMsg;
            gQueuedCommentMode = mode;
            return;
        }
        Aud_EmiSetTrackStream(gCommentaryEmitter, 0, nKind, nMsg, mode);
        Aud_EmiSetTrackStatus(gCommentaryEmitter, 0, 1);
    }
}

// Stops the commentary and drops a queued line; for the next 15 frames a new line waits
// (Gaud_StartComment queues it).
void Gaud_StopComment(void) {
    Aud_EmiSetTrackStatus(gCommentaryEmitter, 0, 0);
    gCommentWaitFrames = 15;
    gbCommentQueued = 0;
}

// Whether a commentary line is playing (track 0 of the commentary emitter is on).
u8 Gaud_GetCommentStatus(void) {
    return Aud_EmiGetTrackStatus(gCommentaryEmitter, 0);
}

static u8 Gaud_GetAmbientStmStatus(void) {
    return Aud_EmiGetTrackStatus(gAmbienceEmitter, 0);
}

// Whether anything streams: the music, and outside the front end (game type 3) also the commentary
// or the ambience. LLVideo.c asks before it plays a movie.
u8 Gaud_GetStreamingStatus(void) {
    int bResult;

    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        return Gaud_GetMusicStatus();
    }
    bResult = 0;
    if (Gaud_GetCommentStatus() || Gaud_GetAmbientStmStatus() || Gaud_GetMusicStatus()) {
        bResult = 1;
    }
    return bResult;
}

// Scales the submix channels 1-6, 13 and 16-31 and emitter gUISoundEmitter's tracks 0 and 1 (the
// options menu passes 0.2 x options.nSfxVolume).
void Gaud_SetSfxLevel(f32 fVolume) {
    u8 i;

    for (i = 1; i < 5; i++) {
        Aud_SetSubmixAttn(i, fVolume * gGameAudioSubmixVolumes[i]);
    }
    Aud_SetSubmixAttn(13, gGameAudioSubmixVolumes[13] * fVolume);
    Aud_SetSubmixAttn(5, gGameAudioSubmixVolumes[5] * fVolume);
    Aud_SetSubmixAttn(6, gGameAudioSubmixVolumes[6] * fVolume);
    Aud_EmiSetTrackAttenuation(gUISoundEmitter, 0, fVolume);
    Aud_EmiSetTrackAttenuation(gUISoundEmitter, 1, fVolume);
    for (i = 16; i < MAS_NUM_SUBMIX_CHANS; i++) {
        Aud_SetSubmixAttn(i, fVolume * gGameAudioSubmixVolumes[i]);
    }
}

// The commentary volume: its submix channel at fVolume (the options pass 0.2 x
// options.nCommentaryVolume) times its level.
void Gaud_SetCommentLevel(f32 fVolume) {
    fVolume *= gGameAudioSubmixVolumes[MAS_SUBMIX_COMMENTARY];
    Aud_SetSubmixAttn(MAS_SUBMIX_COMMENTARY, fVolume);
}

// The music volume. f (the options pass 0.2 x options.nMusicVolume) is not used:
// SetStreamingContext reads the option itself, and starts or stops the music by it.
void Gaud_SetMusicLevel(f32 f) {
    SetStreamingContext();
}

// Restarts the music: re-picks the stream and starts the next track that is switched on.
void Gaud_RestartMusic(void) {
    SetStreamingContext();
    StartBackgroundMusic();
}

// Picks what a streamed track of instance nId plays: play list a, stream b, play mode c (EStmPlayMode),
// packed into the track's controller value (mode in the top byte, list in the next, stream in the low 16
// bits) for hlaudemitter.c to hand to the streamer.
static void Aud_EmiSetTrackStream(u8 nId, u8 nTrack, int a, int b, s32 c) {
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
static void Aud_SesTmplOvrTrackRvbMode(s16 nSound, u8 nTrack, u8 bOn) {
    Ses_TmplOvrTrackRvbMode(nSound, nTrack, bOn);
}
