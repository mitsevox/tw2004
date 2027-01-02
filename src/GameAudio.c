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
    { COURSE_THE_HIGHLANDS, 3, 0 },
    { COURSE_THE_HIGHLANDS, 4, 0 },
    { COURSE_THE_HIGHLANDS, 9, 0 },
    { COURSE_THE_HIGHLANDS, 10, 0 },
    { COURSE_THE_HIGHLANDS, 11, 0 },
    { COURSE_SAINTANDREWS, 1, 1 },
    { COURSE_SAINTANDREWS, 18, 1 },
    { COURSE_WALLABY_CREEK, 2, 2 },
    { COURSE_WALLABY_CREEK, 18, 2 },
};

// The sound of the club hitting the ball: its variation set by the club, its variation by
// the ball's lie.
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
u8 gbFirstFrameDue;                     // the next Gaud_Monitor runs FirstFrameInit: set at start-up, and as
                                        // the front end or a hole is set up
u8 gbMonitorRunning;                    // FirstFrameInit has run since the last Gaud_ExitFE or ExitHole
u8 gbSoundOptionsApplied;               // the volume options were handed over once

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

// The first frame of the start-up screens, of the front end or of a hole (Gaud_Monitor). On a hole it
// starts the course's sounds: the crowd's idle murmur (crowd reaction 0), the wind and the trees by the wind
// option, the rain when it rains, and the flag at the pin, flapping by the wind option too. Then it lets
// Gaud_Monitor do the rest of its work.
static void FirstFrameInit(void) {
    u8 windlevel;

    if (gSession.nGameType != GAMESTATE_FE_RUN && gSession.nGameType != GAMESTATE_STARTUP
        && gSession.nGameType != GAMESTATE_BOOT) {
        Game_GetCurHoleNum();
        windlevel = gSession.options.nWind;
        Gaud_InitCrowdReactionSound(0, CROWD_REACSIT_KEEP_FOLLOWING);
        Gaud_InitWindSound(windlevel);
        Gaud_InitTreeSound(windlevel);
        if (Weather_IsRaining()) {
            Gaud_InitRainSound(Weather_GetRainStrength());
        }
        gFlagEmitter = Aud_EmiAdd(9, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_WORLD, NULL);
        Aud_EmiSet3DPos(gFlagEmitter, &gPlayers[0].ball.pTerrainData->pin[Game_CurrentPinSet()].x, NULL, 0);
        Aud_EmiSetTrackVarRangeTmpl(9, 0, windlevel);
    }
    gbMonitorRunning = 1;
}

// A track of a view's left effects emitter reports (Gaud_InitHole gives it to each view's): when it is the
// heartbeat (track 2) of the GameBreaker or of the heartbeat camera (SPECIALSWING_HEART_BEAT), the controller
// of view 0's player rumbles for the beat. Gaud_InitGameBreaker also calls it, for the first beat.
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
            Gaud_InitCrowdReactionSound((u8)(level + 4), CROWD_REACSIT_STOP_FOLLOWING);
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
        music = music && gSession.options.aRowsOn[eatraxlist];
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
            if (gSession.options.aTracksOn[gMusicRow][i]) {
                nTracksOn++;
            }
        }
        for (i = 0; i < TRAX_NUM_TRACKS; i++) {
            if (++gMusicTrack >= TRAX_NUM_TRACKS) {
                gMusicTrack = 0;
            }
            if (gSession.options.aTracksOn[gMusicRow][gMusicTrack]) {
                Gaud_StartMusic(AUD_PLAYLIST_MUSIC, gMusicTrack);
                return;
            }
        }
    }
}

// When the ambience is what streams: puts its track 0 back to full volume (the GameBreaker sets it to 0) and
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

// Stops the ambience's tracks; with controlOnly all but track 0 (the one caller passes 0).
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

// Once a frame, and from what holds the main loop up (streaming, the loading screen and its bar, full-screen
// pictures and their fades, clearing the screen, movies, the memory card, the GBA link): runs the sound
// engine, and plays the commentary line Gaud_StartComment queued once the frames Gaud_StopComment asked for
// have passed.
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

// Once a frame from the main loop, in the start-up screens and the front end too: FirstFrameInit on the
// first; then picks what streams again when asked (after a pause), and updates the crowd's build-up, the
// music's volume under commentary and the streams.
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

// Leaving the front end: stops the music and Gaud_Monitor's work, and forgets the emitters, which the
// next sound session frees as it starts (Aud_InitSession).
void Gaud_ExitFE(void) {
    Gaud_StopMusic();
    gUISoundEmitter = EMI_NONE;
    gMusicEmitter = EMI_NONE;
    gbMonitorRunning = 0;
}

// Sets up a hole's sounds once it is loaded (GoEntry.c): each view's emitters (the swing and the ball at the
// player, the effects pair gEffectsEmitterOffset to either side), the in-game UI's, the commentary's, the
// music's or the ambience's (SetStreamingContext) and the crowd's pair, gCrowdEmitterOffset to either side.
// Hole 3 of Skillz asks for reverb preset 17, with reverb on the ball's landings and on the swing's tracks.
// Then resumes the sound and resets the flags, among them whether the game mode has a crowd.
void Gaud_InitHole(void) {
    PlayerSound* ps;
    Player* plr;
    int nViews;
    int courseID;
    int gameMode;
    u8 holeID;
    int i;
    f32 pos[4];

    nViews = (gSession.nSplitScreen != 0) + 1;
    courseID = Game_GetCourse();
    gameMode = GM_GetModeType();
    holeID = Game_GetCurHoleNum();
    ps = gPlayerSounds;
    plr = gPlayers;
    if (gbSoundOptionsApplied == 0) {
        Gaud_SetCommentLevel(0.2f * (s8)gSession.options.nCommentaryVolume);
        Aud_SetOutputmode(2);
        gbSoundOptionsApplied = 1;
    }
    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;
    for (i = 0; i < nViews; i++, plr++, ps++) {
        ps->nSwingEmitter = Aud_EmiAdd(1, EMI_ALIAS_NONE, AUD_POSTYPE_ON_SET, AUD_POSMODE_WORLD, NULL);
        Aud_EmiSet3DPos(ps->nSwingEmitter, plr->Pos, NULL, 0);
        ps->nBallEmitter = Aud_EmiAdd(2, EMI_ALIAS_NONE, AUD_POSTYPE_ON_SET, AUD_POSMODE_WORLD, NULL);
        Aud_EmiSet3DPos(ps->nBallEmitter, plr->ball.location, NULL, 0);
        Aud_EmiSetTrackStatus(ps->nBallEmitter, 0, 1);
        ps->nEffectsEmitterLeft = Aud_EmiAdd(4, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW,
                                             HeartBeatLoopCallback);
        ps->nEffectsEmitterRight = Aud_EmiAdd(4, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW,
                                              NULL);
        pos[0] = -gEffectsEmitterOffset;
        pos[1] = 0.0f;
        pos[2] = 0.0f;
        Aud_EmiSet3DPos(ps->nEffectsEmitterLeft, pos, NULL, 0);
        pos[0] = gEffectsEmitterOffset;
        Aud_EmiSet3DPos(ps->nEffectsEmitterRight, pos, NULL, 0);
    }
    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 1.0f;
    gUISoundEmitter = Aud_EmiAdd(10, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    Aud_EmiSet3DPos(gUISoundEmitter, pos, NULL, 0);
    gGameAudioStreamContext = STM_CONTEXT_NONE;
    gCommentaryEmitter = EMI_NONE;
    gAmbienceEmitter = EMI_NONE;
    gMusicEmitter = EMI_NONE;
    gbStartAmbience = 0;
    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 10.0f;
    gCommentaryEmitter = Aud_EmiAdd(5, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    Aud_EmiSet3DPos(gCommentaryEmitter, pos, NULL, 0);
    Gaud_SetSfxLevel(0.2f * (s8)gSession.options.nSfxVolume);
    SetStreamingContext();
    gCrowdEmitterRight = Aud_EmiAdd(7, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    pos[0] = gCrowdEmitterOffset;
    pos[1] = 0.0f;
    pos[2] = 0.0f;
    Aud_EmiSet3DPos(gCrowdEmitterRight, pos, NULL, 0);
    gCrowdEmitterLeft = Aud_EmiAdd(7, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    pos[0] = -gCrowdEmitterOffset;
    Aud_EmiSet3DPos(gCrowdEmitterLeft, pos, NULL, 0);
    if (courseID == COURSE_SKILLZ && holeID == 2) {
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
    gbCrowdInMode = ((1 << gameMode) & (1 << GM_Stroke_mode | 1 << GM_Match_mode | 1 << GM_Skins_mode |
                                        1 << GM_Laddered_mode | 1 << GM_PlayNow_mode | 1 << GM_Replay_mode |
                                        1 << GM_Stableford_mode | 1 << GM_BestBall_mode |
                                        1 << GM_FourBall_mode | 1 << GM_AlternateShot_mode |
                                        1 << GM_PgaTour_mode | 1 << GM_Realtime_mode |
                                        1 << GM_Battle_mode)) != 0;
}

// After a hole's play (GoEntry.c): deletes the ambience's emitter, or stops the music, and deletes the
// commentary's; stops the crowd, the zoom, the GameBreaker, slow motion, the special shot, the top-of-arc
// build-up, the wind, the rain and the trees; forgets every other emitter (the next sound session frees them
// as it starts, Aud_InitSession) and unmutes. Gaud_Monitor does nothing until the next first frame.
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

// The hole is over (kEventID_EndHole): UpdateStreaming no longer starts the ambience.
void Gaud_EndHole(void) {
    gbHoleSoundOver = 1;
}

// A player is about to swing (STATEFUNC_SwingInit): stops the last shot's crowd reaction, special swing
// camera and effects sounds, deletes the flag's sound when the flag is out of the hole, and puts the swing
// emitter at the club head, without the swish (step 1), for Gaud_UpdtSwing.
void Gaud_InitSwing(u8 playerID) {
    PlayerSound* ps;
    Player* plr;
    u8 emid;
    f32 pos[4];

    ps = &gPlayerSounds[gPlayers[playerID].viewControllerID[0]];
    plr = &gPlayers[playerID];
    gbSuspenseReactionDone = 0;
    gbSpecialShotHitDue = 0;
    emid = ps->nSwingEmitter;
    gSpecialShotSoundsLeft = 0;
    gbGameBreakerSoundOn = 0;
    gUnreadCrowdReaction = CROWD_REACTION_NONE;
    Gaud_ExitCrowdReactionSound();
    Gaud_ExitSpecialShot(playerID);
    Aud_EmiSetAllTrackStatus(ps->nEffectsEmitterLeft, 0);
    Aud_EmiSetAllTrackStatus(ps->nEffectsEmitterRight, 0);
    if (ViewController_GetIndexedViewController(gPlayers[playerID].viewControllerID[0])->bFlagOut) {
        Aud_EmiDel(gFlagEmitter);
        gFlagEmitter = EMI_NONE;
    }
    Character_GetBonePos(plr->pCharacterAnim, SKEL_BONE_CLUBHEAD, pos);
    Aud_EmiSet3DPos(emid, pos, NULL, 0);
    Aud_EmiSetTrackStep(emid, 0, 1, AUD_STEP_IF_NEW);
    ps->fUnread = 0.0f;
    ps->fSwingFrameTime = FRAME_TIME;
    ps->nLastSwingState = SW_IDLE_SWING;
}

// Each frame of a swing with any club but the putter: the swish of the club (step 0 of the swing emitter's
// track 0) in the backswing and the downswing, its pitch and volume by how fast the club head moves. Quieter
// with a wedge, and in the backswing. Out of those two, and on the downswing's first frame, there is no
// swish (step 1).
void Gaud_UpdtSwing(u8 playerID) {
    Player* plr;
    PlayerSound* ps;
    u8 emid;
    int nSwingState;
    s32 nLastSwingState;
    f32 clubheadvel;
    f32 pitch;
    f32 attn;
    f32 pos[4];
    f32 lastpos[4];

    plr = &gPlayers[playerID];
    ps = &gPlayerSounds[plr->viewControllerID[0]];
    emid = ps->nSwingEmitter;
    if (emid != EMI_NONE) {
        Character_GetBonePos(plr->pCharacterAnim, SKEL_BONE_CLUBHEAD, pos);
        Aud_EmiSet3DPos(emid, pos, lastpos, 0);
        nSwingState = plr->swing.state;
        if (nSwingState == SW_BACK_SWING || nSwingState == SW_DOWN_SWING) {
            if (ps->fSwingFrameTime > 0.0f) {
                nLastSwingState = ps->nLastSwingState;
                if (nLastSwingState == SW_BACK_SWING && nLastSwingState != nSwingState) {
                    Aud_EmiSetTrackStep(emid, 0, 1, AUD_STEP_IF_NEW);
                } else {
                    clubheadvel = LLMath_DistanceBetween3(pos, lastpos) / (FRAME_RATE * ps->fSwingFrameTime);
                    pitch = clubheadvel * gSwishPitchScale;
                    attn = clubheadvel * gSwishVolumeScale;
                    pitch = (pitch <= gSwishMinPitch) ? gSwishMinPitch : pitch;
                    pitch = (pitch <= gSwishMaxPitch) ? pitch : gSwishMaxPitch;
                    attn = (attn <= gSwishMinVolume) ? gSwishMinVolume : attn;
                    attn = (attn <= gSwishMaxVolume) ? attn : gSwishMaxVolume;
                    if (plr->club > CLUB_9IRON_e) {
                        attn *= 0.35f;
                    }
                    if (plr->swing.state == SW_BACK_SWING) {
                        attn *= 0.35f;
                    }
                    Aud_EmiSetTrackStep(emid, 0, 0, AUD_STEP_IF_NEW);
                    Aud_EmiSetTrackAttenuation(emid, 0, attn);
                    Aud_EmiSetTrackPitchFactor(emid, 0, pitch);
                }
                ps->nLastSwingState = plr->swing.state;
            }
        } else {
            Aud_EmiSetTrackStep(emid, 0, 1, AUD_STEP_IF_NEW);
        }
        if (gGameEffects.bSlowMo) {
            ps->fSwingFrameTime = gSession.fFrameTime / gGameEffects.fSlowMo;
        } else {
            ps->fSwingFrameTime = gSession.fFrameTime;
        }
    }
}

// The club hits the ball, in the swing itself or in one of the special swing camera's replays of it, or that
// camera ends with the hit's sound still to come (Gaud_ExitSpecialShot).
// - For the first gSpecialShotSoundsLeft hits the camera's own sound plays in the hit's place, track 4 of the
//   effects pair: variation set 1, but at the last of them the set goes by the kind of camera, and most
//   kinds have none. The super swing's last one starts the slow-motion sound too.
// - Then the hit: track 1 of the swing emitter at the ball, by club and lie (gClubHitSoundSets,
//   gLieHitSoundVariations; variation 5 in the long-drive contests for more than full power). The first one
//   after a special swing camera was picked has track 5 of the effects pair on top and is set twice as loud.
//   It stays so for the matrix cameras, and for the shutter camera, whose first is the hit itself. With the
//   others it comes as their last replay hits, and STATEFUNC_ReplaySwingUpdate asks for another in the same
//   frame, which sets the volume back to normal. From here on the crowd follows the ball
//   (UpdateCrowdBuildup).
// A scripted GameBreaker starts the slow-motion sound at every hit. Without one, a crowd reaction held back
// until now plays with the hit, or is dropped when a predicted GameBreaker is on.
void Gaud_SwingBallHit(u8 playerID) {
    Player* plr;
    PlayerSound* ps;
    TSkeletonAnimation* pClip;
    u64 uClipName;
    int swtype;
    int gameMode;
    u8 emidswing;
    u8 emidL;
    u8 emidR;
    u8 playcrowdonhit;
    u8 rangeID;
    u8 nSlowMoVarSet;

    plr = &gPlayers[playerID];
    ps = &gPlayerSounds[plr->viewControllerID[0]];
    emidswing = ps->nSwingEmitter;
    emidL = ps->nEffectsEmitterLeft;
    emidR = ps->nEffectsEmitterRight;
    swtype = GolfCamera_GetSpecialSwingType(ViewController_GetCameraControl(plr->viewControllerID[0]));
    playcrowdonhit = 1;
    gameMode = GM_GetModeType();
    if (GameEffects_IsScriptedMomentOn()) {
        Gaud_InitSlowMo(playerID, 0);
        playcrowdonhit = 0;
    }
    if (gSpecialShotSoundsLeft > 0) {
        rangeID = 1;
        if (gSpecialShotSoundsLeft == 1) {
            switch (swtype) {
            case SPECIALSWING_3_SWINGS:
                rangeID = 2;
                break;
            case SPECIALSWING_2_SWINGS:
            case SPECIALSWING_3_SWINGS_SLOW_LAST:
                rangeID = 3;
                break;
            case SPECIALSWING_SUPER_SWING:
                nSlowMoVarSet = 1;
                if (gPlayers[playerID].pCharacterAnim != NULL) {
                    pClip = gPlayers[playerID].pCharacterAnim->pCurClip;
                    if (pClip != NULL) {
                        // two swings have another slow-motion sound, the heartbeat camera's
                        uClipName = *(u64*)pClip->szName;
                        if (uClipName == 'gdlful32' || uClipName == 'fdlful32') {
                            nSlowMoVarSet = 2;
                        }
                    }
                }
                Gaud_InitSlowMo(playerID, nSlowMoVarSet);
                break;
            default:
                rangeID = 0;
                break;
            }
        }
        if (rangeID) {
            Aud_EmiSetTrackVarRange(emidL, 4, rangeID);
            Aud_EmiSetTrackVarRange(emidR, 4, rangeID);
            Aud_EmiSetTrackStatus(emidL, 4, 1);
            Aud_EmiSetTrackStatus(emidR, 4, 1);
        }
        gSpecialShotSoundsLeft--;
        return;
    }
    if (gbSpecialShotHitDue) {
        if (swtype == SPECIALSWING_SUPER_SWING) {
            Aud_EmiSetTrackVarRange(emidL, 5, 2);
            Aud_EmiSetTrackVarRange(emidR, 5, 2);
        } else {
            Aud_EmiSetTrackVarRange(emidL, 5, 0);
            Aud_EmiSetTrackVarRange(emidR, 5, 0);
        }
        Aud_EmiSetTrackAttenuation(emidswing, 1, 2.0f);
        Aud_EmiSetTrackStatus(emidL, 5, 1);
        Aud_EmiSetTrackStatus(emidR, 5, 1);
        gbSpecialShotHitDue = 0;
    } else {
        Aud_EmiSetTrackAttenuation(emidswing, 1, 1.0f);
    }
    Aud_EmiSet3DPos(emidswing, plr->ball.location, NULL, 0);
    Aud_EmiSetTrackVarRange(emidswing, 1, gClubHitSoundSets[plr->club]);
    if ((gameMode == GM_LongDrive_mode || gameMode == GM_LongDriveRace_mode)
        && SW_vGetNonPowerAttributeAffectedShotPower(playerID) > 1.0f) {
        Aud_EmiSetTrackVariation(emidswing, 1, 5);
    } else {
        Aud_EmiSetTrackVariation(emidswing, 1, gLieHitSoundVariations[plr->ball.lie]);
    }
    Aud_EmiSetTrackStatus(emidswing, 1, 1);
    if (playcrowdonhit && gHeldCrowdReaction != CROWD_REACTION_NONE) {
        Gaud_InitCrowdReactionSound(gHeldCrowdReaction, CROWD_REACSIT_STOP_FOLLOWING);
        gHeldCrowdReaction = CROWD_REACTION_NONE;
        gbGameBreakerSoundOn = 0;
    }
    gbCrowdFollowsBall = 1;
    ps->tLast = TI_sReadCounter(TI_COUNTER_GAME);
}

// The ball lands on the ground, an object, a tree or the flagstick (kEventID_Collision to
// kEventID_CollisionPin): the landing sound of what it hit (a step of the ball emitter), louder the faster
// the ball; water always plays at full volume. A landing too soft makes none, nor does one within 0.2 s of
// the last, but for the shot's first. On hole 3 of Skillz a surface can have a sound of that hole's own
// instead (EMI_ALIAS_SKILLZ_HOLE3), up to twice as loud. In the long-drive contests the bonus fairway adds
// its sound (GameMode26_PlayBonusFairwaySound). Any landing ends the crowd's top-of-arc build-up.
void Gaud_BallBounce(u8 playerID) {
    Player* plr;
    PlayerSound* ps;
    const TGD_MaterialInfo* psurf;
    u64 thistime;
    f32 elapsedTime;
    f32 fSpeed;
    f32 attn;
    u8 emid;

    plr = &gPlayers[playerID];
    psurf = plr->ball.pLastCollisionSurface;
    ps = &gPlayerSounds[plr->viewControllerID[0]];
    thistime = TI_sReadCounter(TI_COUNTER_GAME);
    elapsedTime = TI_fConvertTimeDifToSeconds(thistime, ps->tLast);
    ps->tLast = thistime;
    if ((plr->ball.collideCount == 0
         || (plr->ball.collideCount > 0 && elapsedTime >= 0.2f))
        && psurf != NULL) {
        fSpeed = plr->ball.speed;
        if (fSpeed < 0.0f) {
            fSpeed = -fSpeed;
        }
        attn = gBounceVolumeScale * fSpeed;
        attn = attn * attn;
        if (attn > 0.1f) {
            if (Game_GetCourse() == COURSE_SKILLZ && Game_GetCurHoleNum() == 2
                && psurf->uiSwingSoundID != 0) {
                attn *= 2.0f;
                if (attn > 2.0f) {
                    attn = 2.0f;
                }
                Aud_EmiAliasSet3DPos(EMI_ALIAS_SKILLZ_HOLE3, plr->ball.location, NULL, 0);
                Aud_EmiAliasSetTrackStep(EMI_ALIAS_SKILLZ_HOLE3, 0, psurf->uiSwingSoundID - 1,
                                         AUD_STEP_ALWAYS);
                Aud_EmiAliasSetTrackAttenuation(EMI_ALIAS_SKILLZ_HOLE3, 0, attn);
            } else {
                emid = gPlayerSounds[plr->viewControllerID[0]].nBallEmitter;
                if (psurf->soundID == MATERIAL_SOUND_WATER) {
                    attn = 1.0f;
                }
                if (attn > 1.0f) {
                    attn = 1.0f;
                }
                Aud_EmiSet3DPos(emid, plr->ball.location, NULL, 0);
                Aud_EmiSetTrackStep(emid, 0, psurf->soundID, AUD_STEP_ALWAYS);
                Aud_EmiSetTrackAttenuation(emid, 0, attn);
            }
            if (GM_GetModeType() == GM_LongDriveRace_mode || GM_GetModeType() == GM_LongDrive_mode) {
                GameMode26_PlayBonusFairwaySound(playerID);
            }
        }
    }
    Gaud_ExitTopOfArcBuildup();
}

// The ball comes to rest (kEventID_BallStop): the crowd's build-ups end.
void Gaud_BallStopped(u8 playerID) {
    Emotion_ResetSuspenseMeter(playerID);
    ExitCrowdBuildup();
    Gaud_ExitTopOfArcBuildup();
}

// The ball drops in the cup (kEventID_InHole): one of two sounds at random, steps of the ball emitter, at
// twice the volume.
void Gaud_BallInCup(u8 playerID) {
    Player* plr;
    u8 emid;
    u8 which;

    plr = &gPlayers[playerID];
    emid = gPlayerSounds[plr->viewControllerID[0]].nBallEmitter;
    Aud_EmiSet3DPos(emid, plr->ball.location, NULL, 0);
    Aud_EmiSetTrackAttenuation(emid, 0, 2.0f);
    which = Misc_RandFunc(RANDOM_AUDIO) & 1;
    Aud_EmiSetTrackStep(emid, 0, which == 0 ? 26 : 28, AUD_STEP_ALWAYS);
}

// The ball hits the flagstick (kEventID_CollisionPin, after Gaud_BallBounce): a step of the ball emitter at
// full volume.
void Gaud_BallHitPole(u8 playerID) {
    Player* plr;
    u8 emid;

    plr = &gPlayers[playerID];
    emid = gPlayerSounds[plr->viewControllerID[0]].nBallEmitter;
    Aud_EmiSet3DPos(emid, plr->ball.location, NULL, 0);
    Aud_EmiSetTrackAttenuation(emid, 0, 1.0f);
    Aud_EmiSetTrackStep(emid, 0, 23, AUD_STEP_ALWAYS);
}

// The ball hits an actor on the course (kEventID_CollisionActor): the flagstick's sound.
void Gaud_BallHitMetalTarget(u8 playerID) {
    Player* plr;
    u8 emid;

    plr = &gPlayers[playerID];
    emid = gPlayerSounds[plr->viewControllerID[0]].nBallEmitter;
    Aud_EmiSet3DPos(emid, plr->ball.location, NULL, 0);
    Aud_EmiSetTrackAttenuation(emid, 0, 1.0f);
    Aud_EmiSetTrackStep(emid, 0, 23, AUD_STEP_ALWAYS);
}

// The camera shakes: variation set 3 of track 1 on the player's view's effects pair. With filter
// (PostFx_SetBlur, which can ask each frame) at most once in 300 frames.
void Gaud_CameraShake(u8 playerID, u8 filter) {
    Player* plr;
    u8 emidL;
    u8 emidR;

    plr = &gPlayers[playerID];
    emidL = gPlayerSounds[plr->viewControllerID[0]].nEffectsEmitterLeft;
    emidR = gPlayerSounds[plr->viewControllerID[0]].nEffectsEmitterRight;
    if (!filter || gCameraShakeSoundFrame == 0 || gCameraShakeSoundFrame + 300 < gSession.nFrameCount) {
        gCameraShakeSoundFrame = gSession.nFrameCount;
        Aud_EmiSetTrackVarRange(emidL, 1, 3);
        Aud_EmiSetTrackVarRange(emidR, 1, 3);
        Aud_EmiSetTrackStatus(emidL, 1, 1);
        Aud_EmiSetTrackStatus(emidR, 1, 1);
    }
}

// The UI's text-fall sound (message 160): the camera-shake sound, on view 0's effects pair.
void Gaud_TextFall(void) {
    u8 emidL;
    u8 emidR;

    emidL = gPlayerSounds[0].nEffectsEmitterLeft;
    emidR = gPlayerSounds[0].nEffectsEmitterRight;
    Aud_EmiSetTrackVarRange(emidL, 1, 3);
    Aud_EmiSetTrackVarRange(emidR, 1, 3);
    Aud_EmiSetTrackStatus(emidL, 1, 1);
    Aud_EmiSetTrackStatus(emidR, 1, 1);
}

// Plays the tune of a score animation (IG_vPlayShotScoreAnimSound picks type): variation set type of track 7
// on view 0's effects pair.
void Gaud_PlayTextDitty(int type) {
    u8 emidL;
    u8 emidR;

    emidL = gPlayerSounds[0].nEffectsEmitterLeft;
    emidR = gPlayerSounds[0].nEffectsEmitterRight;
    Aud_EmiSetTrackVarRange(emidL, 7, type);
    Aud_EmiSetTrackVarRange(emidR, 7, type);
    Aud_EmiSetTrackStatus(emidL, 7, 1);
    Aud_EmiSetTrackStatus(emidR, 7, 1);
}

// Starts the ticking of the timed target game's clock, for its last ten seconds.
void Gaud_StartShotClock(void) {
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 1, 1);
}

// Stops the clock's ticking: in the timed target game when a shot wins time enough, the time runs out or the
// hole is restarted. The capture and HORSE games ask too, when the ball is hit or the shot clock runs out,
// but they never start it.
void Gaud_StopShotClock(void) {
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 1, 0);
}

// The target games' points: the timed, the target and the target-to-target game pay for a ball that ended
// off the targets.
void Gaud_MoneyAward(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 0);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// The target games: the ball ended in the centre of a target that counts.
void Gaud_BullsEye(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 1);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// The target games: the player's next ball is a bonus ball, worth 2, 3 or 5 times the points
// (GameModeSkillZoneBase_SetupBonusBall).
void Gaud_MultiplierBonus(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 2);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// The target games: the ball ended in one of the rings round the centre of a target that counts.
void Gaud_ScoreInRing(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 3);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// The HORSE target game: the shot clock ran out with a target to match, and the leader's opponent takes a
// letter (GameModeSkillZoneHorse_ShotClockOut).
void Gaud_LetterForfeit(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 4);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// The target games: the ball ended on a target that pays nothing any more. The timed and the target game
// close one after SKILLZONE_MAX_TARGET_HITS hits by the player, the capture game after a hit in its centre.
void Gaud_TargetClosedOut(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 6);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// The HORSE target game: the player did not match the leader's shot and takes a letter.
void Gaud_LetterGained(void) {
    Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TARGET_GAMES, 0, 7);
    Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TARGET_GAMES, 0, 1);
}

// A tap of the power boost in the backswing (kEventID_TappaTappaTappa): no sound.
void Gaud_Tappa(u8 playerID) {
}

// A tap of spin while the ball flies (kEventID_SpinnaSpinnaSpinna): no sound.
void Gaud_Spina(u8 playerID) {
}

// The downswing starts with a power boost built up and a driver in hand (kEventID_BeganDownSwing): track 2
// of the player's swing emitter.
void Gaud_PlayTappaFeedback(u8 playerID) {
    u8 emid;

    emid = gPlayerSounds[gPlayers[playerID].viewControllerID[0]].nSwingEmitter;
    if (emid != EMI_NONE) {
        Aud_EmiSetTrackStatus(emid, 2, 1);
    }
}

// The GameBreaker starts (kEventID_ScriptedGameBreakerStarted and kEventID_PredictedGameBreakerStarted):
// the heartbeat on the player's view's effects pair, its first beat rumbled here, the submix channels from
// 16 up muted, and the flag, the crowd and the ambience's track 0 silenced. A predicted one starts the
// slow-motion sound as well; a scripted one leaves that to the hit (Gaud_SwingBallHit). Nothing when it is
// on already or the sound is paused.
void Gaud_InitGameBreaker(u8 playerID, u8 predicted) {
    PlayerSound* ps;

    ps = &gPlayerSounds[gPlayers[playerID].viewControllerID[0]];
    if (gbGameSoundPaused || gbGameBreakerSoundOn) return;
    HeartBeatLoopCallback(ps->nEffectsEmitterLeft, 2, AUD_TRKCB_LOOPED);
    Aud_EmiSetTrackStatus(ps->nEffectsEmitterLeft, 2, 1);
    Aud_EmiSetTrackStatus(ps->nEffectsEmitterRight, 2, 1);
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
    if (predicted) {
        Gaud_InitSlowMo(playerID, 0);
    }
    gbGameBreakerSoundOn = 1;
}

// The GameBreaker ends (kEventID_ScriptedGameBreakerEnd and kEventID_PredictedGameBreakerEnd): the
// heartbeat stops, what Gaud_InitGameBreaker muted and silenced comes back, the crowd at gCrowdVolume, and
// a crowd reaction held back meanwhile plays. Nothing while the sound is paused.
void Gaud_ExitGameBreaker(u8 playerID) {
    PlayerSound* ps;

    ps = &gPlayerSounds[gPlayers[playerID].viewControllerID[0]];
    if (gbGameSoundPaused == 0) {
        Aud_EmiSetTrackStatus(ps->nEffectsEmitterLeft, 2, 0);
        Aud_EmiSetTrackStatus(ps->nEffectsEmitterRight, 2, 0);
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
            Gaud_InitCrowdReactionSound(gHeldCrowdReaction, CROWD_REACSIT_STOP_FOLLOWING);
            gHeldCrowdReaction = CROWD_REACTION_NONE;
        }
    }
}

// A zoom-to-aim camera flies out to where the shot is aimed (kEventID_StartCameraZoom): track 0 of the
// player's view's effects pair, until Gaud_ExitCamZoom.
void Gaud_InitCamZoom(u8 playerID) {
    PlayerSound* ps;

    ps = &gPlayerSounds[gPlayers[playerID].viewControllerID[0]];
    Aud_EmiSetTrackStatus(ps->nEffectsEmitterLeft, 0, 1);
    Aud_EmiSetTrackStatus(ps->nEffectsEmitterRight, 0, 1);
}

// The zoom is over (kEventID_EndCameraZoom), the camera there or gone back: stops its sound.
void Gaud_ExitCamZoom(u8 playerID) {
    PlayerSound* ps;

    ps = &gPlayerSounds[gPlayers[playerID].viewControllerID[0]];
    Aud_EmiSetTrackStatus(ps->nEffectsEmitterLeft, 0, 0);
    Aud_EmiSetTrackStatus(ps->nEffectsEmitterRight, 0, 0);
}

// A special swing camera was picked for the hit that follows (GolfCamera_ChooseSpecialSwing; never in split
// screen, so the view is 0). Outside speed golf: mutes the submix channels from 16 up and starts the camera's
// sound by its kind: for the matrix cameras a swoosh, track 1 of the effects pair; for the heartbeat camera
// the heartbeat, track 6 (variation set 5) and the slow-motion sound; for the others nothing. The zoom and
// slow swing kinds have sounds here too, but nothing picks them.
// Then it sets how many hits Gaud_SwingBallHit gives to the camera before the real one sounds: the hit itself
// and every replay of the swing but the last. The shutter camera gets none: its hit sounds at once, and again
// as its replay hits.
void Gaud_InitSpecialShot(u8 playerID) {
    PlayerSound* ps;
    int swtype;
    u8 swooshnow;
    u8 range;

    ps = &gPlayerSounds[0];
    swtype = GolfCamera_GetSpecialSwingType(ViewController_GetCameraControl(0));
    swooshnow = 1;
    range = 0;
    if (GM_GetModeType() < GM_SpeedGolfMatch_mode || GM_GetModeType() > GM_SpeedGolf_mode) {
        Aud_Mute(0, 1);
        switch (swtype) {
        case SPECIALSWING_MATRIX:
        case SPECIALSWING_MATRIX_REVERSE:
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_SUPER_ZOOM:
        case SPECIALSWING_SUPER_ZOOM_REVERSE:
            range = 2;
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_SLOW_BACKSWING:
        case SPECIALSWING_SLOW_DOWNSWING:
            Gaud_InitSlowMo(playerID, 2);
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_3SCREEN:
            swooshnow = 0;
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_HEART_BEAT:
            Aud_EmiSetTrackStatus(ps->nEffectsEmitterLeft, 2, 1);
            Aud_EmiSetTrackStatus(ps->nEffectsEmitterRight, 2, 1);
            Aud_EmiSetTrackVarRange(ps->nEffectsEmitterLeft, 6, 5);
            Aud_EmiSetTrackVarRange(ps->nEffectsEmitterRight, 6, 5);
            Aud_EmiSetTrackVariation(ps->nEffectsEmitterLeft, 6, 0);
            Aud_EmiSetTrackVariation(ps->nEffectsEmitterRight, 6, 1);
            Aud_EmiSetTrackStatus(ps->nEffectsEmitterLeft, 6, 1);
            Aud_EmiSetTrackStatus(ps->nEffectsEmitterRight, 6, 1);
            Gaud_InitSlowMo(playerID, 2);
            swooshnow = 0;
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_9SCREEN:
            swooshnow = 0;
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_MATRIX_LONG:
            range = 1;
            gSpecialShotSoundsLeft = 1;
            break;
        case SPECIALSWING_3_SWINGS:
        case SPECIALSWING_3_SWINGS_SLOW_LAST:
        case SPECIALSWING_SUPER_SWING:
            swooshnow = 0;
            gSpecialShotSoundsLeft = 3;
            break;
        case SPECIALSWING_2_SWINGS:
            swooshnow = 0;
            gSpecialShotSoundsLeft = 2;
            break;
        default:
            swooshnow = 0;
            gSpecialShotSoundsLeft = 0;
            break;
        }
        if (swooshnow) {
            Aud_EmiSetTrackVarRange(ps->nEffectsEmitterLeft, 1, range);
            Aud_EmiSetTrackVarRange(ps->nEffectsEmitterRight, 1, range);
            Aud_EmiSetTrackStatus(ps->nEffectsEmitterLeft, 1, 1);
            Aud_EmiSetTrackStatus(ps->nEffectsEmitterRight, 1, 1);
        }
        gbSpecialShotHitDue = 1;
    }
}

// The comic camera shows a panel (GoComicCam.c): its sound, track 6 of the player's view's effects pair, by
// the panel's column, frameID 0 to 2. For the nine panels the variation set is the column, or 3 for the last
// panel shown; for the three it is the column + 4.
void Gaud_UpdtSpecialShot(u8 playerID, u8 frameID) {
    PlayerSound* ps;

    ps = &gPlayerSounds[gPlayers[playerID].viewControllerID[0]];
    switch (GolfCamera_GetSpecialSwingType(ViewController_GetCameraControl(0))) {
    case SPECIALSWING_3SCREEN:
        frameID += 4;
        // fall through
    case SPECIALSWING_9SCREEN:
        Aud_EmiSetTrackVarRange(ps->nEffectsEmitterLeft, 6, frameID);
        Aud_EmiSetTrackVarRange(ps->nEffectsEmitterRight, 6, frameID);
        Aud_EmiSetTrackVariation(ps->nEffectsEmitterLeft, 6, 0);
        Aud_EmiSetTrackVariation(ps->nEffectsEmitterRight, 6, 1);
        Aud_EmiSetTrackStatus(ps->nEffectsEmitterLeft, 6, 1);
        Aud_EmiSetTrackStatus(ps->nEffectsEmitterRight, 6, 1);
        break;
    }
}

// The special swing camera is over (kEventID_SpecialSwingEnded), a swing starts or the hole ends. Outside
// speed golf: unmutes, stops the swoosh (track 1 of the player's view's effects pair) and the heartbeat
// camera's heartbeat. With the hit still to come it calls Gaud_SwingBallHit: the hit, or the camera's own
// sound if one is still due.
void Gaud_ExitSpecialShot(u8 playerID) {
    PlayerSound* ps;
    int swtype;

    ps = &gPlayerSounds[gPlayers[playerID].viewControllerID[0]];
    swtype = GolfCamera_GetSpecialSwingType(ViewController_GetCameraControl(0));
    if (GM_GetModeType() < GM_SpeedGolfMatch_mode || GM_GetModeType() > GM_SpeedGolf_mode) {
        Aud_Mute(0, 0);
        Aud_EmiSetTrackStatus(ps->nEffectsEmitterLeft, 1, 0);
        Aud_EmiSetTrackStatus(ps->nEffectsEmitterRight, 1, 0);
        if (swtype == SPECIALSWING_HEART_BEAT) {
            Aud_EmiSetTrackStatus(ps->nEffectsEmitterLeft, 2, 0);
            Aud_EmiSetTrackStatus(ps->nEffectsEmitterRight, 2, 0);
        }
        if (gbSpecialShotHitDue) {
            Gaud_SwingBallHit(playerID);
        }
    }
}

// Starts the slow-motion sound, outside speed golf: variation set varID of track 3 of the player's view's
// effects pair.
static void Gaud_InitSlowMo(u8 playerID, u8 varID) {
    PlayerSound* ps;

    ps = &gPlayerSounds[gPlayers[playerID].viewControllerID[0]];
    if (GM_GetModeType() < GM_SpeedGolfMatch_mode || GM_GetModeType() > GM_SpeedGolf_mode) {
        Aud_EmiSetTrackVarRange(ps->nEffectsEmitterLeft, 3, varID);
        Aud_EmiSetTrackVarRange(ps->nEffectsEmitterRight, 3, varID);
        Aud_EmiSetTrackStatus(ps->nEffectsEmitterLeft, 3, 1);
        Aud_EmiSetTrackStatus(ps->nEffectsEmitterRight, 3, 1);
    }
}

// Stops the slow-motion sound as the hole ends, outside speed golf.
static void Gaud_ExitSlowMo(u8 playerID) {
    PlayerSound* ps;

    ps = &gPlayerSounds[gPlayers[playerID].viewControllerID[0]];
    if (GM_GetModeType() < GM_SpeedGolfMatch_mode || GM_GetModeType() > GM_SpeedGolf_mode) {
        Aud_EmiSetTrackStatus(ps->nEffectsEmitterLeft, 3, 0);
        Aud_EmiSetTrackStatus(ps->nEffectsEmitterRight, 3, 0);
    }
}

// The crowd's build-ups stop, and its reaction varRangeID (a variation set of tracks 0 and 1) plays on both
// crowd emitters, in a mode without a crowd too. During the GameBreaker, or with a special swing camera's hit
// still to come, it is held back for the end of that, in place of any other (gHeldCrowdReaction).
void Gaud_InitCrowdReactionSound(int varRangeID, ECrowdReacSit sit) {
    u8 range = varRangeID;

    ExitCrowdBuildup();
    Gaud_ExitTopOfArcBuildup();
    if (sit == CROWD_REACSIT_STOP_FOLLOWING) {
        gbCrowdFollowsBall = 0;
    }
    if (gbGameBreakerSoundOn || gbSpecialShotHitDue) {
        gHeldCrowdReaction = varRangeID;
        return;
    }
    Aud_EmiSetTrackVarRange(gCrowdEmitterRight, 0, range);
    Aud_EmiSetTrackVarRange(gCrowdEmitterRight, 1, range);
    Aud_EmiSetTrackVarRange(gCrowdEmitterLeft, 0, range);
    Aud_EmiSetTrackVarRange(gCrowdEmitterLeft, 1, range);
    Aud_EmiSetTrackStatus(gCrowdEmitterRight, 0, 1);
    Aud_EmiSetTrackStatus(gCrowdEmitterRight, 1, 1);
    Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 0, 1);
    Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 1, 1);
    gUnreadCrowdReaction = varRangeID;
}

// Quiets the crowd, in a mode with one: its build-ups and its reaction.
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

// The UI asks for a quick cheer (messages 114 and 158): crowd reaction 2 at once, in a mode with a crowd.
// It is never held back, and the crowd's build-ups go on.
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

// The crowd's build-up for a ball in the air that has come within 40 yards of the pin, or was hit from there
// (Emotion_UpdateSuspenseMeter), once a shot: tracks 4 and 5 of both crowd emitters. Before the ball's first
// bounce it takes the place of the crowd's reaction. Not during the GameBreaker or in a mode without a crowd.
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

// Stops the top-of-arc build-up, in a mode with a crowd: the ball has landed or stopped, the crowd reacts or
// is quieted, or the hole ends.
void Gaud_ExitTopOfArcBuildup(void) {
    if (gbCrowdInMode) {
        Aud_EmiSetTrackStatus(gCrowdEmitterRight, 4, 0);
        Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 4, 0);
        Aud_EmiSetTrackStatus(gCrowdEmitterRight, 5, 0);
        Aud_EmiSetTrackStatus(gCrowdEmitterLeft, 5, 0);
    }
}

// Starts the course's wind (tracks 0 and 1 of EMI_ALIAS_WIND_RAIN), when the mode allows the course's sounds.
// level, the wind option, is track 1's variation set.
static void Gaud_InitWindSound(int level) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_WIND_RAIN, 0, 1);
        Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_WIND_RAIN, 1, level);
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_WIND_RAIN, 1, 1);
    }
}

static void Gaud_ExitWindSound(void) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_WIND_RAIN, 0, 0);
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_WIND_RAIN, 1, 0);
    }
}

// Starts the course's trees in the wind (track 1 of EMI_ALIAS_TREES), when the mode allows the course's
// sounds. level, the wind option, is the variation set of track 0, which is not switched on here.
static void Gaud_InitTreeSound(int level) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_TREES, 0, level);
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TREES, 1, 1);
    }
}

static void Gaud_ExitTreeSound(void) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_TREES, 1, 0);
    }
}

// Starts the course's rain (track 2 of EMI_ALIAS_WIND_RAIN), when the mode allows the course's sounds: one of
// three variation sets by how hard it rains (Weather_GetRainStrength), the last from two thirds up.
static void Gaud_InitRainSound(f32 intensity) {
    u32 level;

    level = (u8)(int)(3.0f * intensity);
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_WIND_RAIN, 2, (level <= 2) ? level : 2);
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_WIND_RAIN, 2, 1);
    }
}

// Stops the course's rain and, when the ambience streams, the rain in it.
static void Gaud_ExitRainSound(void) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_WIND_RAIN, 2, 0);
        if (gGameAudioStreamContext == STM_CONTEXT_AMBIENCE) {
            Aud_EmiSetTrackStatus(gAmbienceEmitter, 2, 0);
        }
    }
}

// The scorecard comes up (on): the ambience, the music, the crowd and the GameBreaker's sound stop. As it
// goes, only the music comes back, and only with bMusic (the target games, as the pause menu closes). Nothing
// when the scorecard is that way already.
void Gaud_OnScoreCard(u8 on, u8 bMusic) {
    if (gbScoreCardSoundOff ^ on) {
        gbScoreCardSoundOff = on;
        if (on) {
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

// The game pauses or goes on: so does all sound, unless the scorecard has it off (Gaud_OnScoreCard). Pausing
// plays the pause sound; going on has Gaud_Monitor pick again what streams. Nothing when it is that way
// already.
void Gaud_Pause(u8 on) {
    if ((gbGameSoundPaused ^ on) != 0) {
        gbGameSoundPaused = on;
        if (gbScoreCardSoundOff == 0) {
            Aud_Pause(on, 0);
            if (on) {
                Gaud_PlayGameUISound(0, 1);
            } else {
                gbRepickStream = 1;
            }
        }
    }
}

// Plays one of the in-game UI's sounds: step sndID of the UI sound emitter's track 0. Message 106 passes
// nUnused as it gets it.
void Gaud_PlayGameUISound(u8 nUnused, int sndID) {
    Aud_EmiSetTrackStep(gUISoundEmitter, 0, sndID, AUD_STEP_ALWAYS);
}

// Plays one of the menus' sounds: 1 and 6 are the two steps of the UI sound emitter's track 1, any other is
// step sndID of its track 0.
void Gaud_PlayUISound(s32 sndID) {
    switch (sndID) {
    case 1:
        Aud_EmiSetTrackStep(gUISoundEmitter, 1, 0, AUD_STEP_ALWAYS);
        break;
    case 6:
        Aud_EmiSetTrackStep(gUISoundEmitter, 1, 1, AUD_STEP_ALWAYS);
        break;
    default:
        Aud_EmiSetTrackStep(gUISoundEmitter, 0, sndID, AUD_STEP_ALWAYS);
        break;
    }
}

// Plays a sound of the long-drive contests: variation set range of a track of EMI_ALIAS_LONG_DRIVE
// (LONGDRIVEUI_TRACK), or step range of EMI_ALIAS_LONG_DRIVE_STEPPED's one track (LONGDRIVEUI_STEP). loop and
// pan are not read.
void Gaud_LongDriveUi_Play(s32 script, int track, int range, int loop, int pan) {
    switch (script) {
    case LONGDRIVEUI_TRACK:
        Aud_EmiAliasSetTrackVarRange(EMI_ALIAS_LONG_DRIVE, track, range);
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_LONG_DRIVE, track, 1);
        break;
    case LONGDRIVEUI_STEP:
        Aud_EmiAliasSetTrackStep(EMI_ALIAS_LONG_DRIVE_STEPPED, 0, range, AUD_STEP_ALWAYS);
        break;
    }
}

// Stops a track Gaud_LongDriveUi_Play started; a stepped sound is not stopped. range is not read.
void Gaud_LongDriveUi_Stop(s32 script, int track, int range) {
    switch (script) {
    case LONGDRIVEUI_TRACK:
        Aud_EmiAliasSetTrackStatus(EMI_ALIAS_LONG_DRIVE, track, 0);
        break;
    case LONGDRIVEUI_STEP:
        break;
    }
}

s32 Gaud_RewardCommentaryIsPlaying(void) {
    return Gaud_GetCommentStatus();
}

// Plays track trackID of a play list, when it is the music that streams, and shows the song's name. Both
// callers pass AUD_PLAYLIST_MUSIC.
void Gaud_StartMusic(u8 playlist, u16 trackID) {
    if (gGameAudioStreamContext == STM_CONTEXT_MUSIC) {
        Aud_EmiSetTrackStream(gMusicEmitter, 0, playlist, trackID, COMMENT_PLAY_NOW);
        Aud_EmiSetTrackStatus(gMusicEmitter, 0, 1);
        UI_EATraxShowSong(1, trackID);
    }
}

// Stops the music, when it is what streams; then nothing streams until SetStreamingContext picks again.
void Gaud_StopMusic(void) {
    if (gGameAudioStreamContext == STM_CONTEXT_MUSIC) {
        Aud_EmiSetTrackStatus(gMusicEmitter, 0, 0);
        gGameAudioStreamContext = STM_CONTEXT_NONE;
    }
}

// Whether a piece of music plays.
u8 Gaud_GetMusicStatus(void) {
    int bResult;

    bResult = 0;
    if (gGameAudioStreamContext == STM_CONTEXT_MUSIC && Aud_EmiGetTrackStatus(gMusicEmitter, 0)) {
        bResult = 1;
    }
    return bResult;
}

// The front end starts, or goes on after a movie: picks what streams; Gaud_Monitor starts it. firstTime (the
// front end's first time since the boot) is not read.
void Gaud_StartFEMusic(int firstTime) {
    SetStreamingContext();
}

// Plays line commentID of a commentary play list, unless the commentary volume option is 0. In the frames
// after Gaud_StopComment the line waits, in place of any other waiting, and Gaud_Cycle starts it.
void Gaud_StartComment(u8 playlist, u16 commentID, TCommentPlayMode mode) {
    if ((s8)gSession.options.nCommentaryVolume != 0) {
        if (gCommentWaitFrames != 0) {
            gQueuedCommentPlayList = playlist;
            gbCommentQueued = 1;
            gQueuedCommentID = commentID;
            gQueuedCommentMode = mode;
            return;
        }
        Aud_EmiSetTrackStream(gCommentaryEmitter, 0, playlist, commentID, mode);
        Aud_EmiSetTrackStatus(gCommentaryEmitter, 0, 1);
    }
}

// Stops the commentary and drops a line waiting; a line asked for in the next 15 frames waits for their end.
void Gaud_StopComment(void) {
    Aud_EmiSetTrackStatus(gCommentaryEmitter, 0, 0);
    gCommentWaitFrames = 15;
    gbCommentQueued = 0;
}

// Whether a line of commentary plays. One waiting (Gaud_StartComment) does not count.
u8 Gaud_GetCommentStatus(void) {
    return Aud_EmiGetTrackStatus(gCommentaryEmitter, 0);
}

// Whether the game has switched on track 0 of the ambience. It never does, so the answer is always 0.
static u8 Gaud_GetAmbientStmStatus(void) {
    return Aud_EmiGetTrackStatus(gAmbienceEmitter, 0);
}

// Whether the music plays or, outside the front end, the commentary. LLVideo_Start waits for both to end
// before a movie. The ambience is asked about too, but Gaud_GetAmbientStmStatus always answers 0.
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

// The sound effects' volume, attn (0.2 x the option): sets submix channels 1 to 6, 13 and 16 up, each to its
// own level times attn, and the two tracks of the UI sound emitter to attn.
void Gaud_SetSfxLevel(f32 attn) {
    u8 chan;

    for (chan = 1; chan < 5; chan++) {
        Aud_SetSubmixAttn(chan, attn * gGameAudioSubmixVolumes[chan]);
    }
    Aud_SetSubmixAttn(13, gGameAudioSubmixVolumes[13] * attn);
    Aud_SetSubmixAttn(5, gGameAudioSubmixVolumes[5] * attn);
    Aud_SetSubmixAttn(6, gGameAudioSubmixVolumes[6] * attn);
    Aud_EmiSetTrackAttenuation(gUISoundEmitter, 0, attn);
    Aud_EmiSetTrackAttenuation(gUISoundEmitter, 1, attn);
    for (chan = 16; chan < MAS_NUM_SUBMIX_CHANS; chan++) {
        Aud_SetSubmixAttn(chan, attn * gGameAudioSubmixVolumes[chan]);
    }
}

// The commentary's volume, attn (0.2 x the option), times its submix channel's own level.
void Gaud_SetCommentLevel(f32 attn) {
    attn *= gGameAudioSubmixVolumes[MAS_SUBMIX_COMMENTARY];
    Aud_SetSubmixAttn(MAS_SUBMIX_COMMENTARY, attn);
}

// The music's volume option has changed: SetStreamingContext reads it, and turns the music on or off by it.
// attn (0.2 x the option) is not read.
void Gaud_SetMusicLevel(f32 attn) {
    SetStreamingContext();
}

// Picks again what streams and, when that is the music, plays the next track that is switched on.
void Gaud_RestartMusic(void) {
    SetStreamingContext();
    StartBackgroundMusic();
}
