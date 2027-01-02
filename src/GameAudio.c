// GameAudio.c: the game's side of the sound engine. It sets up the front end's and each hole's emitters
// (Gaud_InitFE, Gaud_InitHole) and plays through them what happens in the game: the swing and the ball,
// the crowd, the commentary, the music or the course's ambience, the weather, the GameBreaker and the
// special swing cameras, the target and long-drive games. It also holds sound engine calls of the same
// family as hlaudemitterpool.c's: Aud_InitOnce, which starts the engine (memory stack, ARAM, sound
// table, movie sound, banks) one step after another, Aud_Pause, Aud_Mute, the listener (Aud_Mic) calls,
// Aud_EmiSetTrackStream and the movie and session calls.

#include "core/gameaudio.h"
#include "core/audtrack.h"
#include "core/startup.h"
#include "frontend/fe.h"
#include "game/modes/mode26.h"
#include "game/save.h"
#include "trax.h"

static void Gaud_ExitSlowMo(u8 nPlayer);
static void Gaud_ExitWindSound(void);
static void Gaud_ExitTreeSound(void);
static void Gaud_ExitRainSound(void);

static void Aud_SetSubmixAttn(u8 nChannel, f32 fVolume);
static void Aud_SetSubmixAll(u8 nChannels, f32* pVolumes);
static void FirstFrameInit(void);
static void UpdateCommentVolDucking(void);
static void UpdateCrowdBuildup(void);
static void StartBackgroundMusic(void);
static void StartAmbientStreamer(void);
static void UpdateStreaming(void);
static void InitCrowdBuildup(u8 n);
static void Gaud_InitRainSound(f32 fAmount);
static void Aud_Mute(u8 bLow, u8 bHigh);
static void Aud_SetOutputmode(u8 n);
static void Aud_MicSetRvbPreset(u8 nIndex, u8 nValue);
static void Aud_SesTmplOvrTrackRvbMode(s16 nSound, u8 nTrack, u8 bOn);
static void HeartBeatLoopCallback(u8 instID, u8 trkID, EAudTrkCBReason reason);
static void Gaud_InitSlowMo(u8 nPlayer, u8 n);
static u8   GetAmbientStreamRange(s32 nCourse, int n);
static u8   Gaud_ReInit(void);
static void Aud_EmiSetTrackStream(u8 nId, u8 nTrack, int a, int b, s32 c);
static u8   Gaud_GetAmbientStmStatus(void);
static void Gaud_InitWindSound(int n);
static void Gaud_InitTreeSound(int n);

// Each submix channel's volume (Gaud_ReInit hands them to HLAudMaster.c).
f32 lbl_8018E988[MAS_NUM_SUBMIX_CHANS] = {
    0.3f, 0.7f, 0.8f, 1.0f, 0.7f, 0.4f, 1.0f, 1.0f,
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.7f, 0.7f, 0.4f,
    1.5f, 1.5f, 1.5f, 1.4f, 1.0f, 1.0f, 0.4f, 1.0f,
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
};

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

// Gaud_SwingBallHit: the swing sound per club (Player.club) and per lie (Ball.nLie).
const u8 lbl_80183AD8[28] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 3, 0, 0,
};
const u8 lbl_80183AF4[20] = {
    0, 0, 0, 1, 2, 3, 4, 4, 4, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

GameAudioView gGameAudioViews[2];

u8 lbl_80281418 = EMI_NONE;
u8 lbl_80281419 = EMI_NONE;
u8 lbl_8028141A = EMI_NONE;
u8 lbl_8028141B = EMI_NONE;
u8 lbl_8028141C = EMI_NONE;
u8 lbl_8028141D = EMI_NONE;
u8 lbl_8028141E = EMI_NONE;
u8 lbl_8028141F = EMI_NONE;
u8 lbl_80281420 = EMI_NONE;
s32 lbl_80281424 = -1;
s32 lbl_80281428 = -1;
u8 lbl_8028142C = 0xFF;
u8 lbl_8028142D = 0xFF;
f32 lbl_80281430 = 1.0f;
f32 lbl_80281434 = 0.6f;
f32 lbl_80281438 = 4.0f;
f32 lbl_8028143C = 4.0f;
f32 lbl_80281440 = 0.8f;
f32 lbl_80281444 = 0.75f;
f32 lbl_80281448 = 1.5f;
f32 lbl_8028144C = 0.03f;
f32 lbl_80281450 = 25.0f;
f32 lbl_80281454 = 2.0f;
f32 lbl_80281458 = 21.0f;

u32 lbl_80282054;                       // frames left before the queued sound starts (Gaud_Cycle)
u8 lbl_80282052;                        // } the queued sound: Aud_EmiSetTrackStream's arguments
u16 lbl_80282050;                       // }
s32 lbl_8028204C;                       // }
u32 lbl_80282048;                       // Gaud_CameraShake: the frame it last played
f32 lbl_80282044;
u8 lbl_80282042;
u8 lbl_80282041;
u8 lbl_80282040;
s32 gGameAudioStreamContext;            // what Gaud_SetStreamingContext plays: 0 nothing, 1 music, 2 ambience
u8 lbl_80282038;                        // a sound is queued
s32 lbl_80282034;
u8 lbl_80282033;
u8 lbl_80282032;
u8 lbl_80282031;
u8 lbl_80282030;
u8 lbl_8028202F;
u8 lbl_8028202E;
u8 lbl_8028202D;
u8 lbl_8028202C;
u8 lbl_8028202B;
u8 lbl_8028202A;
u8 lbl_80282029;
u8 lbl_80282028;
u8 lbl_80282024[4];                     // Aud_MicInitOnce clears only two
u8 lbl_80282020;

static u8   Aud_MicInitOnce(void);

// Starts the sound engine one step after another; stops at the first step that fails and
// returns 0, else 1.
static u8 Aud_InitOnce(u8 nRate) {
    u8 bOk;

    AudMem_Init();
    if ((bOk = HwVoice_InitModule()) && (bOk = AudDma_InitModule()) && (bOk = AudAram_InitModule())
        && (bOk = Rvb_InitModule()) && (bOk = BootSound_InitModule()) && (bOk = Mas_InitModule())
        && (bOk = Ses_InitModule()) && (bOk = Emi_InitModule()) && (bOk = Trk_InitModule())
        && (bOk = Seq_InitModule()) && (bOk = Stm_InitModule()) && (bOk = Mic_InitModule())
        && (bOk = Voc_InitModule()) && (bOk = Mov_InitModule()) && (bOk = Aud_EmiInitOnce())
        && (bOk = Aud_MicInitOnce())) {
        BootSound_CopyToAram();
        Mas_SetUpdateRate(nRate);
        bOk = 1;
    }
    return bOk;
}

// Pauses (b 1) or resumes (b 0) all sound. b2 is the disc's spin-up delay: the disc-error check
// (DiscErrorMessages.c's DiscError_WaitForDrive) passes 1, this file 0; with it, resuming leaves the
// streamed voices paused for Stm_Tick to resume once the drive is fine (Voc_PauseAll).
void Aud_Pause(u8 b, u8 b2) {
    Ses_Pause(b, b2);
}

// Sets the master mute mask: bLow mutes the low 16 channels, bHigh the high 16; a flag of 0 unmutes
// its half.
static void Aud_Mute(u8 bLow, u8 bHigh) {
    s32 nMask;

    nMask = 0;
    if (bLow) {
        nMask |= 0xFFFF;
    }
    if (bHigh) {
        nMask |= 0xFFFF0000;
    }
    Mas_SetSubmixMuteAll(nMask);
}

// Stores sound output mode n (HLAudMaster.c's gMasOutputMode: 2 from start-up, and GameAudio passes 2
// again). Nothing reads it.
static void Aud_SetOutputmode(u8 n) {
    Mas_SetOutputMode(n);
}

// Sets the volume of submix channel nChannel, 0..31, 1.0 being full (Mas_SetSubmixChan); every track
// played through that channel is scaled by it (Mas_GetSubmix). GameAudio sets them from the options'
// volume levels times the start-up table lbl_8018E988.
static void Aud_SetSubmixAttn(u8 nChannel, f32 fVolume) {
    Mas_SetSubmixChan(nChannel, fVolume);
}

// Sets the volumes of submix channels 0..nChannels-1 from pVolumes (Mas_SetSubmixAll); at start-up all 32
// from the table lbl_8018E988.
static void Aud_SetSubmixAll(u8 nChannels, f32* pVolumes) {
    Mas_SetSubmixAll(nChannels, pVolumes);
}

// The listeners' (microphones') set-up at boot, the last step of Aud_InitOnce: no listeners and
// reverb preset 0 for both. Always 1.
static u8 Aud_MicInitOnce(void) {
    Mem_set(lbl_80282024, 0, 2);
    lbl_80282020 = 0;
    return 1;
}

// A session (the front end, a round or a hole) has n listeners, one per view (Aud_InitSession). Always 1.
static s32 Aud_MicInitSession(u8 n) {
    lbl_80282020 = n;
    return 1;
}

static void Aud_MicExitSession(void) {
    lbl_80282020 = 0;
}

// Gives listener nIndex reverb preset nValue, passing it on to hlaudmic.c (Mic_SetRvbPreset) only when
// it changes. Gaud_InitHole uses preset 17 on hole 3 of Skillz.
static void Aud_MicSetRvbPreset(u8 nIndex, u8 nValue) {
    if (lbl_80282024[nIndex] != nValue) {
        lbl_80282024[nIndex] = nValue;
        Mic_SetRvbPreset(nIndex, nValue);
    }
}

static void Aud_MicCycle(void) {
}

// On a hole's first frame (Gaud_Monitor): outside start-up and the front end (game types 0, 1, 3)
// starts the course's ambient sounds: the crowd's idle murmur (crowd reaction 0), the wind and the
// trees at the wind option's strength, the rain when Weather_IsRaining (at
// Weather_GetRainStrength's strength), and the flag flapping at the pin (sound 9, lbl_80281420, by
// the wind). Then lets Gaud_Monitor run the rest (lbl_80282029).
static void FirstFrameInit(void) {
    u8 nWind;

    if (gSession.nGameType != GAMESTATE_FE_RUN && gSession.nGameType != GAMESTATE_STARTUP
        && gSession.nGameType != GAMESTATE_BOOT) {
        Game_GetCurHoleNum();
        nWind = gSession.options.nWind;
        Gaud_InitCrowdReactionSound(0, 0);
        Gaud_InitWindSound(nWind);
        Gaud_InitTreeSound(nWind);
        if (Weather_IsRaining()) {
            Gaud_InitRainSound(Weather_GetRainStrength());
        }
        lbl_80281420 = Aud_EmiAdd(9, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_WORLD, NULL);
        Aud_EmiSet3DPos(lbl_80281420, &gPlayers[0].ball.pCourse->pin[Game_CurrentPinSet()].x, NULL, 0);
        Aud_EmiSetTrackVarRangeTmpl(9, 0, nWind);
    }
    lbl_80282029 = 1;
}

// The GameBreaker heartbeat's emitter callback (Gaud_InitHole hands it to Aud_EmiAdd): each report
// of track 2, the heartbeat, rumbles the controller of view 0's player once (GameEffects.c
// GameEffects_VibrateControllerForHeartbeat, up to 40 beats). Gaud_InitGameBreaker calls it for the
// first beat.
static void HeartBeatLoopCallback(u8 instID, u8 trkID, EAudTrkCBReason reason) {
    if (trkID == 2) {
        GameEffects_VibrateControllerForHeartbeat(ViewController_GetActivePlayerNumber(0));
    }
}

// Once a frame (Gaud_Monitor): while commentary plays, the music drops to lbl_80281434
// (0.6) of its option volume, and goes back when it ends. The volume only changes while music is
// what streams (gGameAudioStreamContext 1).
static void UpdateCommentVolDucking(void) {
    if (Gaud_GetCommentStatus()) {
        if (lbl_80282031 == 0) {
            if (gGameAudioStreamContext == 1) {
                Aud_SetSubmixAttn(MAS_SUBMIX_MUSIC, lbl_8018E988[MAS_SUBMIX_MUSIC]
                                  * (0.2f * (s8)gSession.options.nMusicVolume * lbl_80281434));
            }
            lbl_80282031 = 1;
        }
    } else if (lbl_80282031 != 0) {
        if (gGameAudioStreamContext == 1) {
            Aud_SetSubmixAttn(MAS_SUBMIX_MUSIC,
                              0.2f * (s8)gSession.options.nMusicVolume * lbl_8018E988[MAS_SUBMIX_MUSIC]);
        }
        lbl_80282031 = 0;
    }
}

// The crowd's build-up as the ball nears the hole: variation range n on tracks 2 and 3 of both
// crowd emitters (lbl_8028141C / lbl_8028141D). Not during the GameBreaker (lbl_8028202F) or in a
// mode without a crowd (lbl_80282040 0).
static void InitCrowdBuildup(u8 n) {
    if (lbl_8028202F || !lbl_80282040) return;
    Aud_EmiSetTrackVarRange(lbl_8028141C, 2, n);
    Aud_EmiSetTrackVarRange(lbl_8028141D, 2, n);
    Aud_EmiSetTrackVarRange(lbl_8028141C, 3, n);
    Aud_EmiSetTrackVarRange(lbl_8028141D, 3, n);
    Aud_EmiSetTrackStatus(lbl_8028141C, 2, 1);
    Aud_EmiSetTrackStatus(lbl_8028141D, 2, 1);
    Aud_EmiSetTrackStatus(lbl_8028141C, 3, 1);
    Aud_EmiSetTrackStatus(lbl_8028141D, 3, 1);
}

// Stops the crowd's build-up (tracks 2 and 3 of both crowd emitters), in a mode with a crowd.
static void ExitCrowdBuildup(void) {
    if (lbl_80282040) {
        Aud_EmiSetTrackStatus(lbl_8028141C, 2, 0);
        Aud_EmiSetTrackStatus(lbl_8028141D, 2, 0);
        Aud_EmiSetTrackStatus(lbl_8028141C, 3, 0);
        Aud_EmiSetTrackStatus(lbl_8028141D, 3, 0);
    }
}

// Once a frame (Gaud_Monitor), after a swing (lbl_80282033), in a mode with a crowd and while no
// crowd reaction is due or held: asks Emotion_GetSuspenseMeter how the current player's ball is
// doing near the hole. When it has the result, plays crowd reaction n + 4 (once a shot,
// lbl_80282030); else, when the closeness n changed, raises the build-up to n - 1 (at least 0).
static void UpdateCrowdBuildup(void) {
    s32 n;

    if (lbl_80282040 && lbl_80282033 && !lbl_80282030 && !lbl_8028202F && !lbl_80282032
        && lbl_80281428 == -1) {
        if (Emotion_GetSuspenseMeter(gCurrentPlayer, &n)) {
            Gaud_InitCrowdReactionSound((u8)(n + 4), 1);
            lbl_80282030 = 1;
        } else if (n >= 0) {
            if (--n < 0) {
                n = 0;
            }
            InitCrowdBuildup(n);
        }
    }
}

// Picks what streams, and records it in gGameAudioStreamContext (0 nothing, 1 music, 2 ambience). Sets
// the music volume (option nMusicVolume) and the SFX level first. In the front end (game
// types 3 and 10) the music is sound 2 on the options' row 0; in play, sound 6 on the game mode's row
// (1 to 3), and only with two players at most and outside replays. The music plays when its volume is
// above 0 and its row is on (the row is not asked when gSession.bDemo is set outside the demo
// set-up, SESSION_DEMO_SETUP). When in-game music does not play, the course ambience (sound 8,
// placed at (0, 0, 12)) streams instead if gpGame->bAllowEnvironmentSounds and the SFX volume is
// above 0; UpdateStreaming starts it.
void Gaud_SetStreamingContext(void) {
    int nMode;
    f32 fVolume;
    u8 bFixed;
    u8 bNoBreaker;
    s32 nState;
    s16 nSound;
    u8 bOn;
    u8 bMusic;
    u8 nRow;
    f32 vPos[3];

    nMode = GM_GetModeType();
    fVolume = 0.2f * (s8)gSession.options.nMusicVolume;
    bFixed = gSession.nGameType == GAMESTATE_FE_RUN || gSession.nGameType == GAMESTATE_FE_SETUP;
    bNoBreaker = !bFixed && gSession.bDemo;
    nState = 0;
    bOn = fVolume > 0.0f;
    Aud_SetSubmixAttn(MAS_SUBMIX_MUSIC, fVolume * lbl_8018E988[MAS_SUBMIX_MUSIC]);
    Gaud_SetSfxLevel(0.2f * (s8)gSession.options.nSfxVolume);
    if (bFixed) {
        nSound = 2;
        bMusic = 1;
        nRow = 0;
    } else {
        nSound = 6;
        bMusic = gSession.nNumPlayers <= 2 && !gSession.bReplay;
        bOn = bOn && bMusic;
        switch (nMode) {
        case GM_Stroke_mode:
        case GM_Match_mode:
        case GM_Skins_mode:
        case GM_Practice_mode:
        case GM_Stableford_mode:
        case GM_BestBall_mode:
        case GM_FourBall_mode:
        case GM_AlternateShot_mode:
            nRow = 1;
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
            nRow = 2;
            break;
        default:
            nRow = 3;
            break;
        }
    }
    if (!bNoBreaker || (gSession.uFlags & SESSION_DEMO_SETUP)) {
        bOn = bOn && gSession.options.abRowOn[nRow];
    }
    if (bOn) {
        if (gGameAudioStreamContext == 2) {
            Aud_EmiDel(lbl_8028141A);
            lbl_8028141A = EMI_NONE;
        }
        if (bMusic) {
            nState = 1;
            if (lbl_80281418 == EMI_NONE) {
                lbl_80281418 = Aud_EmiAdd(nSound, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME,
                                          AUD_POSMODE_VIEW, NULL);
            }
            lbl_8028142C = nRow;
        }
    } else {
        if (gGameAudioStreamContext == 1) {
            Aud_EmiDel(lbl_80281418);
            lbl_80281418 = EMI_NONE;
        }
        if (bMusic && !bFixed && gpGame->bAllowEnvironmentSounds && (s8)gSession.options.nSfxVolume
            > 0) {
            nState = 2;
            if (lbl_8028141A == EMI_NONE) {
                vPos[0] = 0.0f;
                vPos[1] = 0.0f;
                vPos[2] = 12.0f;
                lbl_8028141A = Aud_EmiAdd(8, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
                Aud_EmiSet3DPos(lbl_8028141A, vPos, NULL, 0);
            }
            if (gGameAudioStreamContext != 2) {
                lbl_80282041 = 1;
            }
        }
    }
    gGameAudioStreamContext = nState;
}

// Steps to the next track switched on in the options' row lbl_8028142C and plays it.
static void StartBackgroundMusic(void) {
    u8 i;
    int nCount = 0;

    if (gGameAudioStreamContext == 1) {
        // fake match: counts the tracks switched on, which nothing reads
        for (i = 0; i < TRAX_NUM_TRACKS; i++) {
            if (gSession.options.abTrackOn[lbl_8028142C][i]) {
                nCount++;
            }
        }
        for (i = 0; i < TRAX_NUM_TRACKS; i++) {
            if (++lbl_8028142D >= TRAX_NUM_TRACKS) {
                lbl_8028142D = 0;
            }
            if (gSession.options.abTrackOn[lbl_8028142C][lbl_8028142D]) {
                Gaud_StartMusic(13, lbl_8028142D);
                return;
            }
        }
    }
}

// When ambience is what streams (gGameAudioStreamContext 2): starts the ambience emitter's tracks 0
// and 1, track 2 when Weather_IsRaining (the course flag that also starts the rain sound), track 3 by
// course and track 4 by course and hole (GetAmbientStreamRange).
static void StartAmbientStreamer(void) {
    int nCourse;
    u8 n;
    u8 nSound;

    if (gGameAudioStreamContext == 2) {
        nCourse = Game_GetCourse();
        n = Game_GetCurHoleNum();
        Aud_EmiSetTrackAttenuation(lbl_8028141A, 0, 1.0f);
        Aud_EmiSetTrackStatus(lbl_8028141A, 1, 1);
        if (Weather_IsRaining()) {
            Aud_EmiSetTrackStatus(lbl_8028141A, 2, 1);
        }
        Aud_EmiSetTrackVarRange(lbl_8028141A, 3, nCourse);
        Aud_EmiSetTrackStatus(lbl_8028141A, 3, 1);
        nSound = GetAmbientStreamRange(nCourse, n);
        if (nSound != 0xFF) {
            Aud_EmiSetTrackVarRange(lbl_8028141A, 4, nSound);
            Aud_EmiSetTrackStatus(lbl_8028141A, 4, 1);
        }
    }
}

// Once a frame: for ambience, starts its tracks when asked (lbl_80282041) and no ambient stream is
// playing; for music, starts the next track when the current one has ended.
static void UpdateStreaming(void) {
    switch (gGameAudioStreamContext) {
    case 2:
        if (lbl_80282041 != 0 && lbl_8028202D == 0 && !Gaud_GetAmbientStmStatus()) {
            lbl_80282041 = 0;
            StartAmbientStreamer();
        }
        break;
    case 1:
        if (!Gaud_GetMusicStatus()) {
            StartBackgroundMusic();
        }
        break;
    }
}

// Stops the ambience's tracks; track 0 too unless bKeepFirst.
static void StopAmbientStreamer(u8 bKeepFirst) {
    if (gGameAudioStreamContext == 2) {
        if (!bKeepFirst) {
            Aud_EmiSetTrackStatus(lbl_8028141A, 0, 0);
        }
        Aud_EmiSetTrackStatus(lbl_8028141A, 1, 0);
        Aud_EmiSetTrackStatus(lbl_8028141A, 2, 0);
        Aud_EmiSetTrackStatus(lbl_8028141A, 3, 0);
        Aud_EmiSetTrackStatus(lbl_8028141A, 4, 0);
    }
}

// The variation range the ambience's track 4 plays on course nCourse, hole index n
// (StartAmbientStreamer passes Game_GetCurHoleNum(); the table gGameAudioCourseSounds lists hole
// numbers, n + 1), or 0xFF when the hole has none.
static u8 GetAmbientStreamRange(s32 nCourse, int n) {
    u8 nSound;
    int i;

    nSound = 0xFF;
    for (i = 0; i < 9; i++) {
        if (nCourse == gGameAudioCourseSounds[i].nCourse && (u8)(n + 1)
            == gGameAudioCourseSounds[i].nHoleNumber) {
            nSound = gGameAudioCourseSounds[i].nSound;
            break;
        }
    }
    return nSound;
}

// Sets the game's sound back to nothing (no emitters, both views' emitters cleared, every flag off,
// crowd volume 1, music ducking 0.6, crowd pair 21 either side), then starts the sound engine
// (Aud_InitOnce, 60 frames a second) and gives every submix channel its level (lbl_8018E988). Always
// 1.
static u8 Gaud_ReInit(void) {
    int i;

    for (i = 0; i < 2; i++) {
        gGameAudioViews[i].nSwingEmitter = EMI_NONE;
        gGameAudioViews[i].nBallEmitter = EMI_NONE;
        gGameAudioViews[i].nEffectsEmitterLeft = EMI_NONE;
        gGameAudioViews[i].nEffectsEmitterRight = EMI_NONE;
        gGameAudioViews[i].nUnread1 = 0;
        gGameAudioViews[i].nUnread2 = 0;
        gGameAudioViews[i].fUnread = 0.0f;
        gGameAudioViews[i].fSwingFrameTime = 0.0f;
        gGameAudioViews[i].tLast = 0;
    }
    lbl_80281418 = EMI_NONE;
    lbl_80281419 = EMI_NONE;
    lbl_8028141A = EMI_NONE;
    lbl_8028141B = EMI_NONE;
    lbl_8028141C = EMI_NONE;
    lbl_8028141D = EMI_NONE;
    lbl_8028141E = EMI_NONE;
    lbl_8028141F = EMI_NONE;
    lbl_80281420 = EMI_NONE;
    lbl_80282028 = 0;
    lbl_8028202A = 1;
    lbl_8028202B = 0;
    lbl_8028202C = 0;
    lbl_8028202D = 0;
    lbl_8028202E = 0;
    lbl_8028202F = 0;
    lbl_80282032 = 0;
    lbl_80281424 = -1;
    lbl_80281428 = -1;
    lbl_80282030 = 0;
    lbl_80282031 = 0;
    lbl_80282033 = 0;
    lbl_80282034 = 0;
    gGameAudioStreamContext = 0;
    lbl_80282040 = 0;
    lbl_80282041 = 0;
    lbl_80281430 = 1.0f;
    lbl_80281434 = 0.6f;
    lbl_80281458 = 21.0f;
    Aud_InitOnce(60);
    Aud_SetSubmixAll(MAS_NUM_SUBMIX_CHANS, lbl_8018E988);
    return 1;
}

int Gaud_InitOnce(void) {
    return Gaud_ReInit() != 0;
}

// Once a frame, also from the loading, movie and memory-card loops: runs the sound engine
// (Aud_EmiCycle) and, when the 15 frames after Gaud_StopComment run out, plays the commentary line
// Gaud_StartComment queued meanwhile.
void Gaud_Cycle(void) {
    Aud_EmiCycle();
    Aud_MicCycle();
    if (lbl_80282054 != 0) {
        if (--lbl_80282054 == 0 && lbl_80282038) {
            Aud_EmiSetTrackStream(lbl_80281419, 0, lbl_80282052, lbl_80282050, lbl_8028204C);
            Aud_EmiSetTrackStatus(lbl_80281419, 0, 1);
            lbl_80282038 = 0;
        }
    }
}

// Once a frame in play (gomainloop): on a hole's first frame FirstFrameInit; after it, re-picks the
// stream when asked (lbl_8028202C: Gaud_Pause on resuming), and updates the crowd build-up, the
// music ducking under commentary and the streams (UpdateStreaming).
void Gaud_Monitor(void) {
    if (lbl_8028202A) {
        lbl_8028202A = 0;
        FirstFrameInit();
    }
    if (lbl_80282029) {
        if (lbl_8028202C) {
            Gaud_SetStreamingContext();
            lbl_8028202C = 0;
        }
        UpdateCrowdBuildup();
        UpdateCommentVolDucking();
        UpdateStreaming();
    }
}

// Starts a sound actor of the course as it loads (UKernel.c Kernel_DownloadActors). Its nKind is also
// the alias its instances share, so the Aud_EmiAlias calls drive them together (0 the wind and rain,
// 1 the trees); n is the instances' AUD_POSTYPE_*. Kinds 0, 3 and 5 play as a pair of
// instances lbl_80281450 either side of the listener (kind 0 only once, lbl_80282042), the others at
// the object. Kinds below 3 need gpGame->bAllowEnvironmentSounds.
void Gaud_ActorDownloadCallback(TStreamData* pObject, int n) {
    GameAudioSource* pSource;
    u32 nKind;
    u8 bPlay;
    u8 nParam;
    u8 nId;
    f32 vPos[3];

    pSource = (GameAudioSource*)pObject->pData;
    nKind = pSource->nKind;
    if ((nKind >= 3 || gpGame->bAllowEnvironmentSounds) && pSource->nSound != 0) {
        nParam = n;
        switch (nKind) {
        case 0:
        case 3:
        case 5:
            bPlay = 1;
            if (nKind == 0) {
                if (lbl_80282042) {
                    bPlay = 0;
                } else {
                    lbl_80282042 = 1;
                }
            }
            if (bPlay) {
                nId = Aud_EmiAdd(pSource->nSound, pSource->nKind, nParam, AUD_POSMODE_VIEW, NULL);
                vPos[0] = -lbl_80281450;
                vPos[1] = 0.0f;
                vPos[2] = 0.0f;
                Aud_EmiSet3DPos(nId, vPos, NULL, 0);
                vPos[0] = lbl_80281450;
                nId = Aud_EmiAdd(pSource->nSound, pSource->nKind, nParam, AUD_POSMODE_VIEW, NULL);
                Aud_EmiSet3DPos(nId, vPos, NULL, gSession.nSplitScreen != 0);
            }
            break;
        default:
            nId = Aud_EmiAdd(pSource->nSound, nKind, nParam, AUD_POSMODE_WORLD, NULL);
            vPos[0] = pSource->vPos[0];
            vPos[1] = pSource->vPos[1];
            vPos[2] = pSource->vPos[2];
            Aud_EmiSet3DPos(nId, vPos, NULL, 0);
            break;
        }
    }
}

// Sets up the front end's sound (GO_vInitFE): no music, ambience or commentary yet; the first time
// only (lbl_80282028), the SFX, commentary and music volumes from the options and output mode 2;
// the menus' UI sound emitter (sound 1, lbl_8028141B) with its track 0 on; every flag off, with
// FirstFrameInit due.
void Gaud_InitFE(void) {
    f32 vPos[3];

    gGameAudioStreamContext = 0;
    lbl_80281419 = EMI_NONE;
    lbl_8028141A = EMI_NONE;
    lbl_80281418 = EMI_NONE;
    if (lbl_80282028 == 0) {
        // the options' volumes, 0.2 per step
        Gaud_SetSfxLevel(0.2f * (s8)gSession.options.nSfxVolume);
        Gaud_SetCommentLevel(0.2f * (s8)gSession.options.nCommentaryVolume);
        Aud_SetSubmixAttn(MAS_SUBMIX_MUSIC,
                          0.2f * (s8)gSession.options.nMusicVolume * lbl_8018E988[MAS_SUBMIX_MUSIC]);
        Aud_SetOutputmode(2);
        lbl_80282028 = 1;
    }
    vPos[0] = 0.0f;
    vPos[1] = 0.0f;
    vPos[2] = 0.0f;
    lbl_8028141B = Aud_EmiAdd(1, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    Aud_EmiSet3DPos(lbl_8028141B, vPos, NULL, 0);
    Aud_EmiSetTrackStatus(lbl_8028141B, 0, 1);
    lbl_8028202B = 0;
    lbl_8028202C = 0;
    lbl_8028202E = 0;
    lbl_8028202D = 0;
    lbl_8028202F = 0;
    lbl_80282032 = 0;
    lbl_80281424 = -1;
    lbl_80281428 = -1;
    lbl_80282030 = 0;
    lbl_80282031 = 0;
    lbl_80282033 = 0;
    lbl_80282034 = 0;
    lbl_8028202A = 1;
    lbl_80282041 = 0;
    lbl_80282040 = 0;
}

// Leaving the front end: stops the music, forgets the UI sound and music emitters, and stops
// Gaud_Monitor's work (lbl_80282029).
void Gaud_ExitFE(void) {
    Gaud_StopMusic();
    lbl_8028141B = EMI_NONE;
    lbl_80281418 = EMI_NONE;
    lbl_80282029 = 0;
}

// Sets up a hole's sounds (GoEntry.c, before play): each view's emitters (the swing and the ball at
// the player, the effects pair lbl_80281454 either side, the first with HeartBeatLoopCallback), the
// in-game UI sounds (sound 10, lbl_8028141B), the commentary (sound 5, lbl_80281419), the music or
// ambience (Gaud_SetStreamingContext) and the crowd pair (sound 7, lbl_80281458 either side).
// Hole 3 of Skillz gets reverb preset 17 and reverb on the ball's track 0 and the swing's
// tracks 0 to 2. Then resumes the sound and resets the flags; the crowd plays in modes 0-2, 4, 5,
// 10, 18-21 and 23-25 (lbl_80282040).
void Gaud_InitHole(void) {
    GameAudioView* pView;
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
    pView = gGameAudioViews;
    pPlayer = gPlayers;
    if (lbl_80282028 == 0) {
        Gaud_SetCommentLevel(0.2f * (s8)gSession.options.nCommentaryVolume);
        Aud_SetOutputmode(2);
        lbl_80282028 = 1;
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
        vPos[0] = -lbl_80281454;
        vPos[1] = 0.0f;
        vPos[2] = 0.0f;
        Aud_EmiSet3DPos(pView->nEffectsEmitterLeft, vPos, NULL, 0);
        vPos[0] = lbl_80281454;
        Aud_EmiSet3DPos(pView->nEffectsEmitterRight, vPos, NULL, 0);
    }
    vPos[0] = 0.0f;
    vPos[1] = 0.0f;
    vPos[2] = 1.0f;
    lbl_8028141B = Aud_EmiAdd(10, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    Aud_EmiSet3DPos(lbl_8028141B, vPos, NULL, 0);
    gGameAudioStreamContext = 0;
    lbl_80281419 = EMI_NONE;
    lbl_8028141A = EMI_NONE;
    lbl_80281418 = EMI_NONE;
    lbl_80282041 = 0;
    vPos[0] = 0.0f;
    vPos[1] = 0.0f;
    vPos[2] = 10.0f;
    lbl_80281419 = Aud_EmiAdd(5, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    Aud_EmiSet3DPos(lbl_80281419, vPos, NULL, 0);
    Gaud_SetSfxLevel(0.2f * (s8)gSession.options.nSfxVolume);
    Gaud_SetStreamingContext();
    lbl_8028141C = Aud_EmiAdd(7, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    vPos[0] = lbl_80281458;
    vPos[1] = 0.0f;
    vPos[2] = 0.0f;
    Aud_EmiSet3DPos(lbl_8028141C, vPos, NULL, 0);
    lbl_8028141D = Aud_EmiAdd(7, EMI_ALIAS_NONE, AUD_POSTYPE_EVERY_FRAME, AUD_POSMODE_VIEW, NULL);
    vPos[0] = -lbl_80281458;
    Aud_EmiSet3DPos(lbl_8028141D, vPos, NULL, 0);
    if (nCourse == COURSE_SKILLZ && n == 2) {
        Aud_MicSetRvbPreset(0, 17);
        Aud_SesTmplOvrTrackRvbMode(2, 0, 1);
        Aud_SesTmplOvrTrackRvbMode(1, 0, 1);
        Aud_SesTmplOvrTrackRvbMode(1, 2, 1);
        Aud_SesTmplOvrTrackRvbMode(1, 1, 1);
    }
    Aud_Pause(0, 0);
    lbl_8028202A = 1;
    lbl_8028202B = 0;
    lbl_8028202C = 0;
    lbl_8028202E = 0;
    lbl_8028202D = 0;
    lbl_8028202F = 0;
    lbl_80282032 = 0;
    lbl_80281424 = -1;
    lbl_80281428 = -1;
    lbl_80282030 = 0;
    lbl_80282031 = 0;
    lbl_80282033 = 0;
    lbl_80282034 = 0;
    lbl_80282040 = ((1 << nMode) & (1 << GM_Stroke_mode | 1 << GM_Match_mode | 1 << GM_Skins_mode |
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
    lbl_80282042 = 0;
    if (gGameAudioStreamContext == 2) {
        Aud_EmiDel(lbl_8028141A);
        lbl_8028141A = EMI_NONE;
    } else {
        Gaud_StopMusic();
    }
    Aud_EmiDel(lbl_80281419);
    lbl_80281419 = EMI_NONE;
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
        gGameAudioViews[i].nSwingEmitter = EMI_NONE;
        gGameAudioViews[i].nBallEmitter = EMI_NONE;
        gGameAudioViews[i].nEffectsEmitterLeft = EMI_NONE;
        gGameAudioViews[i].nEffectsEmitterRight = EMI_NONE;
        gGameAudioViews[i].nUnread1 = 0;
        gGameAudioViews[i].nUnread2 = 0;
        gGameAudioViews[i].fUnread = 0.0f;
        gGameAudioViews[i].fSwingFrameTime = 0.0f;
        gGameAudioViews[i].tLast = 0;
    }
    lbl_80281419 = EMI_NONE;
    lbl_80281418 = EMI_NONE;
    lbl_8028141C = EMI_NONE;
    lbl_8028141D = EMI_NONE;
    lbl_8028141E = EMI_NONE;
    lbl_8028141F = EMI_NONE;
    lbl_8028141A = EMI_NONE;
    lbl_8028141B = EMI_NONE;
    lbl_80281420 = EMI_NONE;
    lbl_80282029 = 0;
    Aud_Mute(0, 0);
}

// The hole is over (kEventID_EndHole): UpdateStreaming no longer restarts the ambience (lbl_8028202D).
void Gaud_EndHole(void) {
    lbl_8028202D = 1;
}

// A swing is about to start (STATEFUNC_SwingInit): resets the swing sound flags, stops the crowd
// reaction and the special shot's sounds, silences every track of the effects pair, deletes the
// flag's sound when the flag is out, and parks the swing emitter at the club head (SKEL_BONE_CLUBHEAD),
// silent (step 1), for Gaud_UpdtSwing.
void Gaud_InitSwing(u8 nPlayer) {
    GameAudioView* pView;
    Player* pPlayer;
    u8 nId;
    f32 vPos[3];

    pView = &gGameAudioViews[gPlayers[nPlayer].viewControllerID[0]];
    pPlayer = &gPlayers[nPlayer];
    lbl_80282030 = 0;
    lbl_80282032 = 0;
    nId = pView->nSwingEmitter;
    lbl_80282034 = 0;
    lbl_8028202F = 0;
    lbl_80281424 = -1;
    Gaud_ExitCrowdReactionSound();
    Gaud_ExitSpecialShot(nPlayer);
    Aud_EmiSetAllTrackStatus(pView->nEffectsEmitterLeft, 0);
    Aud_EmiSetAllTrackStatus(pView->nEffectsEmitterRight, 0);
    if (ViewController_GetIndexedViewController(gPlayers[nPlayer].viewControllerID[0])->bFlagOut) {
        Aud_EmiDel(lbl_80281420);
        lbl_80281420 = EMI_NONE;
    }
    Character_GetBonePos(pPlayer->pCharacterAnim, SKEL_BONE_CLUBHEAD, vPos);
    Aud_EmiSet3DPos(nId, vPos, NULL, 0);
    Aud_EmiSetTrackStep(nId, 0, 1, AUD_STEP_IF_NEW);
    pView->fUnread = 0.0f;
    pView->fSwingFrameTime = 1.0f / FRAME_RATE;
    pView->nLastSwingState = SW_IDLE_SWING;
}

// The swish of the club in the backswing and downswing (SW_BACK_SWING, SW_DOWN_SWING): its pitch and
// volume follow how fast the club head (SKEL_BONE_CLUBHEAD) moves.
void Gaud_UpdtSwing(u8 nPlayer) {
    Player* pPlayer;
    GameAudioView* pView;
    u8 nId;
    int nState;
    s32 nLastState;
    f32 fSpeed;
    f32 fPitch;
    f32 fVolume;
    f32 vPos[4];
    f32 vLast[4];

    pPlayer = &gPlayers[nPlayer];
    pView = &gGameAudioViews[pPlayer->viewControllerID[0]];
    nId = pView->nSwingEmitter;
    if (nId != EMI_NONE) {
        Character_GetBonePos(pPlayer->pCharacterAnim, SKEL_BONE_CLUBHEAD, vPos);
        Aud_EmiSet3DPos(nId, vPos, vLast, 0);
        nState = pPlayer->swing.state;
        if (nState == SW_BACK_SWING || nState == SW_DOWN_SWING) {
            if (pView->fSwingFrameTime > 0.0f) {
                nLastState = pView->nLastSwingState;
                if (nLastState == SW_BACK_SWING && nLastState != nState) {
                    Aud_EmiSetTrackStep(nId, 0, 1, AUD_STEP_IF_NEW);
                } else {
                    fSpeed = LLMath_DistanceBetween3(vPos, vLast) / (FRAME_RATE * pView->fSwingFrameTime);
                    fPitch = fSpeed * lbl_80281438;
                    fVolume = fSpeed * lbl_8028143C;
                    fPitch = (fPitch <= lbl_80281444) ? lbl_80281444 : fPitch;
                    fPitch = (fPitch <= lbl_80281448) ? fPitch : lbl_80281448;
                    fVolume = (fVolume <= lbl_80282044) ? lbl_80282044 : fVolume;
                    fVolume = (fVolume <= lbl_80281440) ? fVolume : lbl_80281440;
                    if (pPlayer->club > 17) {
                        fVolume *= 0.35f;
                    }
                    if (pPlayer->swing.state == SW_BACK_SWING) {
                        fVolume *= 0.35f;
                    }
                    Aud_EmiSetTrackStep(nId, 0, 0, AUD_STEP_IF_NEW);
                    Aud_EmiSetTrackAttenuation(nId, 0, fVolume);
                    Aud_EmiSetTrackPitchFactor(nId, 0, fPitch);
                }
                pView->nLastSwingState = pPlayer->swing.state;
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
// lbl_80282034 counts down after Gaud_InitSpecialShot, plays only the special camera's sound (track
// 4 of the effects pair: range 1, or by camera kind on the last count;
// SPECIALSWING_SUPER_SWING starts slow motion instead). Otherwise the hit sound, track 1 of the swing
// emitter at the ball: its variation range by club (lbl_80183AD8), its variation by lie (lbl_80183AF4;
// variation 5 in modes 22 and 26 when the shot's power is over 1), twice as loud after a special swing
// camera, which adds its whoosh (track 5 of the effects pair). A scripted GameBreaker starts the
// slow-motion sound; otherwise a crowd reaction held back meanwhile plays now. Marks the swing for the
// crowd build-up (lbl_80282033).
void Gaud_SwingBallHit(u8 nPlayer) {
    Player* pPlayer;
    GameAudioView* pView;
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
    pView = &gGameAudioViews[pPlayer->viewControllerID[0]];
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
    if (lbl_80282034 > 0) {
        n = 1;
        if (lbl_80282034 == 1) {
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
        lbl_80282034--;
        return;
    }
    if (lbl_80282032) {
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
        lbl_80282032 = 0;
    } else {
        Aud_EmiSetTrackAttenuation(nIdSwing, 1, 1.0f);
    }
    Aud_EmiSet3DPos(nIdSwing, pPlayer->ball.vPos, NULL, 0);
    Aud_EmiSetTrackVarRange(nIdSwing, 1, lbl_80183AD8[pPlayer->club]);
    if ((nMode == GM_LongDrive_mode || nMode == GM_LongDriveRace_mode)
        && SW_vGetNonPowerAttributeAffectedShotPower(nPlayer) > 1.0f) {
        Aud_EmiSetTrackVariation(nIdSwing, 1, 5);
    } else {
        Aud_EmiSetTrackVariation(nIdSwing, 1, lbl_80183AF4[pPlayer->ball.nLie]);
    }
    Aud_EmiSetTrackStatus(nIdSwing, 1, 1);
    if (bRestore && lbl_80281428 != -1) {
        Gaud_InitCrowdReactionSound(lbl_80281428, 1);
        lbl_80281428 = -1;
        lbl_8028202F = 0;
    }
    lbl_80282033 = 1;
    pView->tLast = TI_sReadCounter(TI_COUNTER_GAME);
}

// The ball lands or bounces (kEventID_Collision to kEventID_CollisionPin): the impact sound of the surface
// it hit (its soundID, a step of the ball emitter), louder the faster the ball ((0.03 x speed) squared, at
// most 1; water always 1), none when too soft (0.1) or within 0.2 s of the last one. On hole 3 of Skillz a
// surface with a swing sound plays that instead, under alias 4, at up to twice the volume. In the
// long-drive modes (22, 26) the bonus fairway has a sound of its own too
// (GameMode26_PlayBonusFairwaySound). Always ends the top-of-arc build-up.
void Gaud_BallBounce(u8 nPlayer) {
    Player* pPlayer;
    GameAudioView* pView;
    const TGD_MaterialInfo* pSurface;
    u64 tNow;
    f32 fElapsed;
    f32 fSpeed;
    f32 fVolume;
    u8 nId;

    pPlayer = &gPlayers[nPlayer];
    pSurface = pPlayer->ball.pHitSurface;
    pView = &gGameAudioViews[pPlayer->viewControllerID[0]];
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
        fVolume = lbl_8028144C * fSpeed;
        fVolume = fVolume * fVolume;
        if (fVolume > 0.1f) {
            if (Game_GetCourse() == COURSE_SKILLZ && Game_GetCurHoleNum() == 2
                && pSurface->uiSwingSoundID != 0) {
                fVolume *= 2.0f;
                if (fVolume > 2.0f) {
                    fVolume = 2.0f;
                }
                Aud_EmiAliasSet3DPos(4, pPlayer->ball.vPos, NULL, 0);
                Aud_EmiAliasSetTrackStep(4, 0, pSurface->uiSwingSoundID - 1, AUD_STEP_ALWAYS);
                Aud_EmiAliasSetTrackAttenuation(4, 0, fVolume);
            } else {
                nId = gGameAudioViews[pPlayer->viewControllerID[0]].nBallEmitter;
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

// The ball drops in the cup (kEventID_InHole): one of two cup sounds at random (steps 0x1A and 0x1C of the
// ball emitter), at twice the volume, at the ball.
void Gaud_BallInCup(u8 nPlayer) {
    Player* pPlayer;
    u8 nId;
    u8 nRand;

    pPlayer = &gPlayers[nPlayer];
    nId = gGameAudioViews[pPlayer->viewControllerID[0]].nBallEmitter;
    Aud_EmiSet3DPos(nId, pPlayer->ball.vPos, NULL, 0);
    Aud_EmiSetTrackAttenuation(nId, 0, 2.0f);
    nRand = Misc_RandFunc(RANDOM_AUDIO) & 1;   // one of two sounds at random
    Aud_EmiSetTrackStep(nId, 0, nRand == 0 ? 0x1A : 0x1C, AUD_STEP_ALWAYS);
}

// The ball hits the flagstick (kEventID_CollisionPin): step 0x17 of the ball emitter at full volume, at the
// ball.
void Gaud_BallHitPole(u8 nPlayer) {
    Player* pPlayer;
    u8 nId;

    pPlayer = &gPlayers[nPlayer];
    nId = gGameAudioViews[pPlayer->viewControllerID[0]].nBallEmitter;
    Aud_EmiSet3DPos(nId, pPlayer->ball.vPos, NULL, 0);
    Aud_EmiSetTrackAttenuation(nId, 0, 1.0f);
    Aud_EmiSetTrackStep(nId, 0, 0x17, AUD_STEP_ALWAYS);
}

// The ball hits a world object, a target game's target (kEventID_CollisionActor): the same sound as
// Gaud_BallHitPole (step 0x17 of the ball emitter, full volume).
void Gaud_BallHitMetalTarget(u8 nPlayer) {
    Player* pPlayer;
    u8 nId;

    pPlayer = &gPlayers[nPlayer];
    nId = gGameAudioViews[pPlayer->viewControllerID[0]].nBallEmitter;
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
    nIdA = gGameAudioViews[pPlayer->viewControllerID[0]].nEffectsEmitterLeft;
    nIdB = gGameAudioViews[pPlayer->viewControllerID[0]].nEffectsEmitterRight;
    if (!bLimit || lbl_80282048 == 0 || lbl_80282048 + 300 < gSession.nFrameCount) {
        lbl_80282048 = gSession.nFrameCount;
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

    nIdA = gGameAudioViews[0].nEffectsEmitterLeft;
    nIdB = gGameAudioViews[0].nEffectsEmitterRight;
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

    nIdA = gGameAudioViews[0].nEffectsEmitterLeft;
    nIdB = gGameAudioViews[0].nEffectsEmitterRight;
    Aud_EmiSetTrackVarRange(nIdA, 7, n);
    Aud_EmiSetTrackVarRange(nIdB, 7, n);
    Aud_EmiSetTrackStatus(nIdA, 7, 1);
    Aud_EmiSetTrackStatus(nIdB, 7, 1);
}

// Starts the shot clock's ticking (track 1 of alias 3); the timed target game starts it for the
// last 10 seconds.
void Gaud_StartShotClock(void) {
    Aud_EmiAliasSetTrackStatus(3, 1, 1);
}

// Stops the shot clock's ticking (track 1 of alias 3): when added time lifts a player's clock
// back above 10 seconds, when the time runs out, and when a target game ends a shot.
void Gaud_StopShotClock(void) {
    Aud_EmiAliasSetTrackStatus(3, 1, 0);
}

// The target games' points sound (variation range 0 of alias 3's track 0): modes 13, 16 and 17
// play it when a ball that lands off the targets (surface below 0x85) still pays points.
void Gaud_MoneyAward(void) {
    Aud_EmiAliasSetTrackVarRange(3, 0, 0);
    Aud_EmiAliasSetTrackStatus(3, 0, 1);
}

// The target games' bullseye sound (variation range 1 of alias 3's track 0): a ball in a target's
// centre (modes 13 to 17).
void Gaud_BullsEye(void) {
    Aud_EmiAliasSetTrackVarRange(3, 0, 1);
    Aud_EmiAliasSetTrackStatus(3, 0, 1);
}

// The target games' multiplier sound (variation range 2 of alias 3's track 0): GameMode_SkillZoneBase.c
// plays it when a player's shotmultiplier (2, 3 or 5) is above 1.
void Gaud_MultiplierBonus(void) {
    Aud_EmiAliasSetTrackVarRange(3, 0, 2);
    Aud_EmiAliasSetTrackStatus(3, 0, 1);
}

// The target games' ring sound (variation range 3 of alias 3's track 0): a ball on a target but
// outside its centre (modes 13 to 17).
void Gaud_ScoreInRing(void) {
    Aud_EmiAliasSetTrackVarRange(3, 0, 3);
    Aud_EmiAliasSetTrackStatus(3, 0, 1);
}

// Mode 15 (HORSE on the targets): variation range 4 of alias 3's track 0, played when a UI
// command voids the current shot (GameModeSkillZoneHorse_ShotClockOut) and the leader's opponent
// takes a letter.
void Gaud_LetterForfeit(void) {
    Aud_EmiAliasSetTrackVarRange(3, 0, 4);
    Aud_EmiAliasSetTrackStatus(3, 0, 1);
}

// The target games' closed-target sound (variation range 6 of alias 3's track 0): the ball found
// a target that pays nothing any more, already paid 4 times (modes 13 and 16) or held at the best
// closeness (mode 14).
void Gaud_TargetClosedOut(void) {
    Aud_EmiAliasSetTrackVarRange(3, 0, 6);
    Aud_EmiAliasSetTrackStatus(3, 0, 1);
}

// Mode 15 (HORSE on the targets): variation range 7 of alias 3's track 0, played when a player
// misses the leader's target, or matches it too far out, and takes a letter.
void Gaud_LetterGained(void) {
    Aud_EmiAliasSetTrackVarRange(3, 0, 7);
    Aud_EmiAliasSetTrackStatus(3, 0, 1);
}

// kEventID_TappaTappaTappa's sound, empty; nPlayer is unused.
void Gaud_Tappa(u8 nPlayer) {
}

// kEventID_SpinnaSpinnaSpinna's sound, empty; nPlayer is unused.
void Gaud_Spina(u8 nPlayer) {
}

// The power boost's feedback (kEventID_BeganDownSwing, when the swing has a power boost and a club 0 to 5):
// track 2 of the player's swing emitter.
void Gaud_PlayTappaFeedback(u8 nPlayer) {
    u8 nId;

    nId = gGameAudioViews[gPlayers[nPlayer].viewControllerID[0]].nSwingEmitter;
    if (nId != EMI_NONE) {
        Aud_EmiSetTrackStatus(nId, 2, 1);
    }
}

// The GameBreaker starts: the heartbeat (track 2 of the player's view's effects pair;
// HeartBeatLoopCallback rumbles its first beat), the high half of the channels muted, and the
// flag's, crowd and ambience emitters silenced. b also starts the slow-motion
// sound. Nothing while it is already on (lbl_8028202F) or the sound is paused (lbl_8028202B,
// Gaud_Pause).
void Gaud_InitGameBreaker(u8 nPlayer, u8 b) {
    GameAudioView* pView;

    pView = &gGameAudioViews[gPlayers[nPlayer].viewControllerID[0]];
    if (lbl_8028202B || lbl_8028202F) return;
    HeartBeatLoopCallback(pView->nEffectsEmitterLeft, 2, AUD_TRKCB_LOOPED);
    Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 2, 1);
    Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 2, 1);
    Aud_Mute(0, 1);
    Aud_EmiSetTrackAttenuation(lbl_80281420, 0, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141C, 0, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141C, 1, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141C, 2, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141C, 3, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141C, 4, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141C, 5, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141D, 0, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141D, 1, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141D, 2, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141D, 3, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141D, 4, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141D, 5, 0.0f);
    Aud_EmiSetTrackAttenuation(lbl_8028141A, 0, 0.0f);
    if (b) {
        Gaud_InitSlowMo(nPlayer, 0);
    }
    lbl_8028202F = 1;
}

// The GameBreaker ends: the heartbeat stops, the channels are unmuted, the flag's and ambience
// emitters go back to full and the crowd to lbl_80281430, and a crowd reaction held back meanwhile
// (lbl_80281428) plays. Nothing while the sound is paused (lbl_8028202B, Gaud_Pause).
void Gaud_ExitGameBreaker(u8 nPlayer) {
    GameAudioView* pView;

    pView = &gGameAudioViews[gPlayers[nPlayer].viewControllerID[0]];
    if (lbl_8028202B == 0) {
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 2, 0);
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 2, 0);
        Aud_Mute(0, 0);
        Aud_EmiSetTrackAttenuation(lbl_80281420, 0, 1.0f);
        Aud_EmiSetTrackAttenuation(lbl_8028141C, 0, lbl_80281430);
        Aud_EmiSetTrackAttenuation(lbl_8028141C, 1, lbl_80281430);
        Aud_EmiSetTrackAttenuation(lbl_8028141C, 2, lbl_80281430);
        Aud_EmiSetTrackAttenuation(lbl_8028141C, 3, lbl_80281430);
        Aud_EmiSetTrackAttenuation(lbl_8028141C, 4, lbl_80281430);
        Aud_EmiSetTrackAttenuation(lbl_8028141C, 5, lbl_80281430);
        Aud_EmiSetTrackAttenuation(lbl_8028141D, 0, lbl_80281430);
        Aud_EmiSetTrackAttenuation(lbl_8028141D, 1, lbl_80281430);
        Aud_EmiSetTrackAttenuation(lbl_8028141D, 2, lbl_80281430);
        Aud_EmiSetTrackAttenuation(lbl_8028141D, 3, lbl_80281430);
        Aud_EmiSetTrackAttenuation(lbl_8028141D, 4, lbl_80281430);
        Aud_EmiSetTrackAttenuation(lbl_8028141D, 5, lbl_80281430);
        Aud_EmiSetTrackAttenuation(lbl_8028141A, 0, 1.0f);
        lbl_8028202F = 0;
        if (lbl_80281428 != -1) {
            Gaud_InitCrowdReactionSound(lbl_80281428, 1);
            lbl_80281428 = -1;
        }
    }
}

// The zoom camera's sound: track 0 of the player's view's emitters 2 and 3, until Gaud_ExitCamZoom.
void Gaud_InitCamZoom(u8 nPlayer) {
    GameAudioView* pView;

    pView = &gGameAudioViews[gPlayers[nPlayer].viewControllerID[0]];
    Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 0, 1);
    Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 0, 1);
}

// Stops the zoom camera's sound (track 0 of the player's view's effects pair) that Gaud_InitCamZoom
// started.
void Gaud_ExitCamZoom(u8 nPlayer) {
    GameAudioView* pView;

    pView = &gGameAudioViews[gPlayers[nPlayer].viewControllerID[0]];
    Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 0, 0);
    Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 0, 0);
}

// A special swing camera starts (view 0's, View.nSpecialSwingType). Outside speed golf
// (modes 6 to 8) it mutes the high channels and, by kind, plays a swoosh (a variation range of
// track 1 on view 0's emitters 2 and 3), the slow-motion sound or the heartbeat camera's; lbl_80282034
// tells Gaud_SwingBallHit what to play on the next swing sounds.
void Gaud_InitSpecialShot(u8 nPlayer) {
    GameAudioView* pView;
    int nKind;
    u8 bPlay;
    u8 n;

    pView = &gGameAudioViews[0];
    nKind = GolfCamera_GetSpecialSwingType(ViewController_GetCameraControl(0));
    bPlay = 1;
    n = 0;
    if (GM_GetModeType() < GM_SpeedGolfMatch_mode || GM_GetModeType() > GM_SpeedGolf_mode) {
        Aud_Mute(0, 1);
        switch (nKind) {
        case SPECIALSWING_MATRIX:
        case SPECIALSWING_MATRIX_REVERSE:
            lbl_80282034 = 1;
            break;
        case SPECIALSWING_SUPER_ZOOM:
        case SPECIALSWING_SUPER_ZOOM_REVERSE:
            n = 2;
            lbl_80282034 = 1;
            break;
        case SPECIALSWING_SLOW_BACKSWING:
        case SPECIALSWING_SLOW_DOWNSWING:
            Gaud_InitSlowMo(nPlayer, 2);
            lbl_80282034 = 1;
            break;
        case SPECIALSWING_3SCREEN:
            bPlay = 0;
            lbl_80282034 = 1;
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
            lbl_80282034 = 1;
            break;
        case SPECIALSWING_9SCREEN:
            bPlay = 0;
            lbl_80282034 = 1;
            break;
        case SPECIALSWING_MATRIX_LONG:
            n = 1;
            lbl_80282034 = 1;
            break;
        case SPECIALSWING_3_SWINGS:
        case SPECIALSWING_3_SWINGS_SLOW_LAST:
        case SPECIALSWING_SUPER_SWING:
            bPlay = 0;
            lbl_80282034 = 3;
            break;
        case SPECIALSWING_2_SWINGS:
            bPlay = 0;
            lbl_80282034 = 2;
            break;
        default:
            bPlay = 0;
            lbl_80282034 = 0;
            break;
        }
        if (bPlay) {
            Aud_EmiSetTrackVarRange(pView->nEffectsEmitterLeft, 1, n);
            Aud_EmiSetTrackVarRange(pView->nEffectsEmitterRight, 1, n);
            Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 1, 1);
            Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 1, 1);
        }
        lbl_80282032 = 1;
    }
}

// For the comic-book camera (SPECIALSWING_3SCREEN and SPECIALSWING_9SCREEN), the sound of panel n:
// variation range n (n + 4 for three panels) of track 6 on the view's emitters 2 and 3.
void Gaud_UpdtSpecialShot(u8 nPlayer, u8 n) {
    GameAudioView* pView;

    pView = &gGameAudioViews[gPlayers[nPlayer].viewControllerID[0]];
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
// (lbl_80282032).
void Gaud_ExitSpecialShot(u8 nPlayer) {
    GameAudioView* pView;
    int nKind;

    pView = &gGameAudioViews[gPlayers[nPlayer].viewControllerID[0]];
    nKind = GolfCamera_GetSpecialSwingType(ViewController_GetCameraControl(0));
    if (GM_GetModeType() < GM_SpeedGolfMatch_mode || GM_GetModeType() > GM_SpeedGolf_mode) {
        Aud_Mute(0, 0);
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 1, 0);
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 1, 0);
        if (nKind == SPECIALSWING_HEART_BEAT) {
            Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 2, 0);
            Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 2, 0);
        }
        if (lbl_80282032) {
            Gaud_SwingBallHit(nPlayer);
        }
    }
}

// Slow motion's sound: variation range n of track 3 on the player's view's emitters 2 and 3 (not in
// speed golf, modes 6 to 8).
static void Gaud_InitSlowMo(u8 nPlayer, u8 n) {
    GameAudioView* pView;

    pView = &gGameAudioViews[gPlayers[nPlayer].viewControllerID[0]];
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
    GameAudioView* pView;

    pView = &gGameAudioViews[gPlayers[nPlayer].viewControllerID[0]];
    if (GM_GetModeType() < GM_SpeedGolfMatch_mode || GM_GetModeType() > GM_SpeedGolf_mode) {
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterLeft, 3, 0);
        Aud_EmiSetTrackStatus(pView->nEffectsEmitterRight, 3, 0);
    }
}

// Plays crowd reaction nMusic (a variation range of tracks 0 and 1 on both crowd emitters) and
// keeps it in lbl_80281424, after stopping both crowd build-ups (ExitCrowdBuildup,
// Gaud_ExitTopOfArcBuildup). During the GameBreaker or a special shot it is kept in lbl_80281428
// instead and played when that ends. A second argument of 1 also clears lbl_80282033, which the
// crowd build-up needs.
void Gaud_InitCrowdReactionSound(int nMusic, int a) {
    u8 n = nMusic;

    ExitCrowdBuildup();
    Gaud_ExitTopOfArcBuildup();
    if (a == 1) {
        lbl_80282033 = 0;
    }
    if (lbl_8028202F || lbl_80282032) {
        lbl_80281428 = nMusic;
        return;
    }
    Aud_EmiSetTrackVarRange(lbl_8028141C, 0, n);
    Aud_EmiSetTrackVarRange(lbl_8028141C, 1, n);
    Aud_EmiSetTrackVarRange(lbl_8028141D, 0, n);
    Aud_EmiSetTrackVarRange(lbl_8028141D, 1, n);
    Aud_EmiSetTrackStatus(lbl_8028141C, 0, 1);
    Aud_EmiSetTrackStatus(lbl_8028141C, 1, 1);
    Aud_EmiSetTrackStatus(lbl_8028141D, 0, 1);
    Aud_EmiSetTrackStatus(lbl_8028141D, 1, 1);
    lbl_80281424 = nMusic;
}

// Stops the crowd: both build-ups and the reaction (tracks 0 and 1 of both crowd emitters), in a
// mode with a crowd (lbl_80282040).
void Gaud_ExitCrowdReactionSound(void) {
    if (lbl_80282040) {
        ExitCrowdBuildup();
        Gaud_ExitTopOfArcBuildup();
        Aud_EmiSetTrackStatus(lbl_8028141C, 0, 0);
        Aud_EmiSetTrackStatus(lbl_8028141C, 1, 0);
        Aud_EmiSetTrackStatus(lbl_8028141D, 0, 0);
        Aud_EmiSetTrackStatus(lbl_8028141D, 1, 0);
    }
}

// A quick cheer from the crowd at once (UI script commands): crowd reaction 2 on tracks 0 and 1 of
// both crowd emitters, in a mode with a crowd. Unlike Gaud_InitCrowdReactionSound it is never held
// back.
void Gaud_FireQuickCheer(void) {
    if (lbl_80282040) {
        Aud_EmiSetTrackVarRange(lbl_8028141C, 0, 2);
        Aud_EmiSetTrackVarRange(lbl_8028141C, 1, 2);
        Aud_EmiSetTrackVarRange(lbl_8028141D, 0, 2);
        Aud_EmiSetTrackVarRange(lbl_8028141D, 1, 2);
        Aud_EmiSetTrackStatus(lbl_8028141C, 0, 1);
        Aud_EmiSetTrackStatus(lbl_8028141C, 1, 1);
        Aud_EmiSetTrackStatus(lbl_8028141D, 0, 1);
        Aud_EmiSetTrackStatus(lbl_8028141D, 1, 1);
    }
}

// The crowd's rising anticipation as the ball in flight comes within 40 of the pin (emotion.c
// Emotion_UpdateSuspenseMeter): tracks 4 and 5 of both crowd emitters, after stopping the crowd
// reaction unless ball.bLanded is set. Not during the GameBreaker or in a mode without a crowd.
void Gaud_InitTopOfArcBuildup(void) {
    if (lbl_8028202F || !lbl_80282040) return;
    if (gPlayers[gCurrentPlayer].ball.bLanded == 0) {
        Gaud_ExitCrowdReactionSound();
    }
    Aud_EmiSetTrackStatus(lbl_8028141C, 4, 1);
    Aud_EmiSetTrackStatus(lbl_8028141D, 4, 1);
    Aud_EmiSetTrackStatus(lbl_8028141C, 5, 1);
    Aud_EmiSetTrackStatus(lbl_8028141D, 5, 1);
}

// Stops the top-of-arc build-up (tracks 4 and 5 of both crowd emitters), in a mode with a crowd:
// the ball left the pin's range, landed or stopped, or a crowd reaction starts.
void Gaud_ExitTopOfArcBuildup(void) {
    if (lbl_80282040) {
        Aud_EmiSetTrackStatus(lbl_8028141C, 4, 0);
        Aud_EmiSetTrackStatus(lbl_8028141D, 4, 0);
        Aud_EmiSetTrackStatus(lbl_8028141C, 5, 0);
        Aud_EmiSetTrackStatus(lbl_8028141D, 5, 0);
    }
}

// The wind, when gpGame->bAllowEnvironmentSounds: alias 0's track 0, and its track 1 at variation range n
// (FirstFrameInit passes the wind option).
static void Gaud_InitWindSound(int n) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackStatus(0, 0, 1);
        Aud_EmiAliasSetTrackVarRange(0, 1, n);
        Aud_EmiAliasSetTrackStatus(0, 1, 1);
    }
}

// Stops the wind (alias 0's tracks 0 and 1), when gpGame->bAllowEnvironmentSounds.
static void Gaud_ExitWindSound(void) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackStatus(0, 0, 0);
        Aud_EmiAliasSetTrackStatus(0, 1, 0);
    }
}

// The trees in the wind, when gpGame->bAllowEnvironmentSounds: sets alias 1's track 0 to variation
// range n (FirstFrameInit passes the wind option) and switches its track 1 on.
static void Gaud_InitTreeSound(int n) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackVarRange(1, 0, n);
        Aud_EmiAliasSetTrackStatus(1, 1, 1);
    }
}

// Stops the trees (alias 1's track 1), when gpGame->bAllowEnvironmentSounds.
static void Gaud_ExitTreeSound(void) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackStatus(1, 1, 0);
    }
}

// The rain, when gpGame->bAllowEnvironmentSounds: alias 0's track 2 at variation range
// 3 x fAmount (the course's rain strength, Weather_GetRainStrength), at most 2.
static void Gaud_InitRainSound(f32 fAmount) {
    u32 n;

    n = (u8)(int)(3.0f * fAmount);
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackVarRange(0, 2, (n <= 2) ? n : 2);
        Aud_EmiAliasSetTrackStatus(0, 2, 1);
    }
}

// Stops the rain, when gpGame->bAllowEnvironmentSounds: alias 0's track 2, and the ambience's
// track 2 when the ambience streams.
static void Gaud_ExitRainSound(void) {
    if (gpGame->bAllowEnvironmentSounds) {
        Aud_EmiAliasSetTrackStatus(0, 2, 0);
        if (gGameAudioStreamContext == 2) {
            Aud_EmiSetTrackStatus(lbl_8028141A, 2, 0);
        }
    }
}

// Switches the game's sounds off while the scorecard shows (bOff 1: GUI_BetweenHolesScorecard,
// GUI_EndOfGameScorecard) and back on (GUI_PauseMenuClosed). Off stops the ambience's tracks, the
// music, the crowd and the GameBreaker; on only re-picks and restarts the music, and only with
// bMusic. Nothing when it is already in that state.
void Gaud_OnScoreCard(u8 bOff, u8 bMusic) {
    if (lbl_8028202E ^ bOff) {
        lbl_8028202E = bOff;
        if (bOff) {
            StopAmbientStreamer(0);
            Gaud_StopMusic();
            Gaud_ExitCrowdReactionSound();
            Gaud_ExitGameBreaker(0);
            return;
        }
        if (bMusic) {
            Gaud_SetStreamingContext();
            StartBackgroundMusic();
        }
    }
}

// Pauses (bOn 1) or resumes the game's sound for the pause menu; pausing plays the pause sound
// (Gaud_PlayGameUISound, step 1), resuming re-picks the stream at the next Gaud_Monitor (lbl_8028202C).
// The engine is left alone while Gaud_OnScoreCard has the sound off. Nothing when it is already in that
// state.
void Gaud_Pause(u8 bOn) {
    if ((lbl_8028202B ^ bOn) != 0) {
        lbl_8028202B = bOn;
        if (lbl_8028202E == 0) {
            Aud_Pause(bOn, 0);
            if (bOn) {
                Gaud_PlayGameUISound(0, 1);
            } else {
                lbl_8028202C = 1;
            }
        }
    }
}

// Plays UI sound n: step n of the UI sound emitter's track 0 (lbl_8028141B). a is unused. A UI
// script command (GameUICommands.c GM_vPlayUISound) and Gaud_Pause (n 1, the pause sound) call it.
void Gaud_PlayGameUISound(u8 a, int n) {
    Aud_EmiSetTrackStep(lbl_8028141B, 0, n, AUD_STEP_ALWAYS);
}

// Plays menu sound n on the UI sound emitter (lbl_8028141B): n 1 and 6 are steps 0 and 1 of its
// track 1, the others steps of its track 0 (callers pick 11 to 18 at random for a random one).
void Gaud_PlayUISound(s32 n) {
    switch (n) {
    case 1:
        Aud_EmiSetTrackStep(lbl_8028141B, 1, 0, AUD_STEP_ALWAYS);
        break;
    case 6:
        Aud_EmiSetTrackStep(lbl_8028141B, 1, 1, AUD_STEP_ALWAYS);
        break;
    default:
        Aud_EmiSetTrackStep(lbl_8028141B, 0, n, AUD_STEP_ALWAYS);
        break;
    }
}

// The long-drive contests' sounds: script 0 plays variation range n on track nTrack of alias 5,
// script 1 steps track 0 of alias 6 to n. bLoop and nPan are not read.
void Gaud_LongDriveUi_Play(s32 nKind, int nTrack, int n, int bLoop, int nPan) {
    switch (nKind) {
    case 0:
        Aud_EmiAliasSetTrackVarRange(5, nTrack, n);
        Aud_EmiAliasSetTrackStatus(5, nTrack, 1);
        break;
    case 1:
        Aud_EmiAliasSetTrackStep(6, 0, n, AUD_STEP_ALWAYS);
        break;
    }
}

// Stops what Gaud_LongDriveUi_Play started with script 0; script 1 has nothing to stop. n
// (the range) is not read.
void Gaud_LongDriveUi_Stop(s32 nKind, int nTrack, int n) {
    switch (nKind) {
    case 0:
        Aud_EmiAliasSetTrackStatus(5, nTrack, 0);
        break;
    case 1:
        break;
    }
}

s32 Gaud_RewardCommentaryIsPlaying(void) {
    return Gaud_GetCommentStatus();
}

// Plays track b of music play list a on the music emitter (track 0, streamed) and shows the song's
// names; only while music is what streams (gGameAudioStreamContext 1).
void Gaud_StartMusic(int a, int b) {
    if (gGameAudioStreamContext == 1) {
        Aud_EmiSetTrackStream(lbl_80281418, 0, a, b, COMMENT_PLAY_NOW);
        Aud_EmiSetTrackStatus(lbl_80281418, 0, 1);
        UI_EATraxShowSong(1, b);
    }
}

// Stops the background music; nothing when the ambience is what is streaming.
void Gaud_StopMusic(void) {
    if (gGameAudioStreamContext == 1) {
        Aud_EmiSetTrackStatus(lbl_80281418, 0, 0);
        gGameAudioStreamContext = 0;
    }
}

// Whether music plays: music is what streams (gGameAudioStreamContext 1) and the music emitter's track
// 0 is on.
u8 Gaud_GetMusicStatus(void) {
    int bResult;

    bResult = 0;
    if (gGameAudioStreamContext == 1 && Aud_EmiGetTrackStatus(lbl_80281418, 0)) {
        bResult = 1;
    }
    return bResult;
}

// Starts the front end's music again: re-picks the stream (Gaud_SetStreamingContext). bFirstTime
// is not read.
void Gaud_StartFEMusic(int bFirstTime) {
    Gaud_SetStreamingContext();
}

// Plays commentary line nMsg of playlist nKind on the commentary emitter (lbl_80281419), unless the
// commentary volume option is 0. Within 15 frames of Gaud_StopComment the line is queued, and
// Gaud_Cycle plays it when the wait runs out.
void Gaud_StartComment(int nKind, int nMsg, TCommentPlayMode mode) {
    if ((s8)gSession.options.nCommentaryVolume != 0) {
        if (lbl_80282054 != 0) {
            lbl_80282052 = nKind;
            lbl_80282038 = 1;
            lbl_80282050 = nMsg;
            lbl_8028204C = mode;
            return;
        }
        Aud_EmiSetTrackStream(lbl_80281419, 0, nKind, nMsg, mode);
        Aud_EmiSetTrackStatus(lbl_80281419, 0, 1);
    }
}

// Stops the commentary and drops a queued line; for the next 15 frames a new line waits
// (Gaud_StartComment queues it).
void Gaud_StopComment(void) {
    Aud_EmiSetTrackStatus(lbl_80281419, 0, 0);
    lbl_80282054 = 15;
    lbl_80282038 = 0;
}

// Whether a commentary line is playing (track 0 of the commentary emitter is on).
u8 Gaud_GetCommentStatus(void) {
    return Aud_EmiGetTrackStatus(lbl_80281419, 0);
}

static u8 Gaud_GetAmbientStmStatus(void) {
    return Aud_EmiGetTrackStatus(lbl_8028141A, 0);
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

// Scales the submix channels 1-6, 13 and 16-31 and emitter lbl_8028141B's tracks 0 and 1 (the
// options menu passes 0.2 x options.nSfxVolume).
void Gaud_SetSfxLevel(f32 fVolume) {
    u8 i;

    for (i = 1; i < 5; i++) {
        Aud_SetSubmixAttn(i, fVolume * lbl_8018E988[i]);
    }
    Aud_SetSubmixAttn(13, lbl_8018E988[13] * fVolume);
    Aud_SetSubmixAttn(5, lbl_8018E988[5] * fVolume);
    Aud_SetSubmixAttn(6, lbl_8018E988[6] * fVolume);
    Aud_EmiSetTrackAttenuation(lbl_8028141B, 0, fVolume);
    Aud_EmiSetTrackAttenuation(lbl_8028141B, 1, fVolume);
    for (i = 16; i < MAS_NUM_SUBMIX_CHANS; i++) {
        Aud_SetSubmixAttn(i, fVolume * lbl_8018E988[i]);
    }
}

// The commentary volume: its submix channel at fVolume (the options pass 0.2 x
// options.nCommentaryVolume) times its level.
void Gaud_SetCommentLevel(f32 fVolume) {
    fVolume *= lbl_8018E988[MAS_SUBMIX_COMMENTARY];
    Aud_SetSubmixAttn(MAS_SUBMIX_COMMENTARY, fVolume);
}

// The music volume. f (the options pass 0.2 x options.nMusicVolume) is not used:
// Gaud_SetStreamingContext reads the option itself, and starts or stops the music by it.
void Gaud_SetMusicLevel(f32 f) {
    Gaud_SetStreamingContext();
}

// Restarts the music: re-picks the stream and starts the next track that is switched on.
void Gaud_RestartMusic(void) {
    Gaud_SetStreamingContext();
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

// Plays built-in sound nSound (AudBootSound.c's BootSound_Play; start-up command 10 plays 0 or 1).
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
