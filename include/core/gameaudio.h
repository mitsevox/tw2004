// gameaudio.h: GameAudio.c's types and functions, the game's side of the sound engine.

#ifndef CORE_GAMEAUDIO_H
#define CORE_GAMEAUDIO_H

#include "game.h"

#define PLAYERSOUND_NUM_VIEWS 2          // one PlayerSound per view

// A view's emitters (gPlayerSounds, by the player's viewControllerID[0]) and what the swing and the ball
// sounds remember from frame to frame.
typedef struct PlayerSound {
    u8   nSwingEmitter;         // 0x0    emitter id (EMI_NONE: none), sound 1: the swing (track 0 the
                                //        club's swish, track 1 the club hitting the ball, track 2 the
                                //        power boost)
    u8   nBallEmitter;          // 0x1    emitter id, sound 2: the ball (bounces, the cup, the pole)
    u8   nEffectsEmitterLeft;   // 0x2    } emitter ids, sound 4 left and right of the listener: the
    u8   nEffectsEmitterRight;  // 0x3    } effects (zoom, heartbeat, slow motion, special shots,
                                //        camera shake, text ditties)
    u8   nUnread1;              // 0x4
    u8   nUnread2;              // 0x5
    u8   unk6[0x8 - 0x6];
    f32  fUnread;               // 0x8    only ever cleared
    f32  fSwingFrameTime;       // 0xC    the last frame's time, for the swish's club speed
    u64  tLast;                 // 0x10   the game's counter at the ball's last hit or bounce
    s32  nLastSwingState;       // 0x18   the swing state Gaud_UpdtSwing last saw
    u8   unk1C[0x20 - 0x1C];
} PlayerSound;
LAYOUT_ASSERT(PlayerSound, 0x20);

// An entry of gGameAudioCourseSounds: a hole whose ambience plays an extra track (GetAmbientStreamRange).
typedef struct GameAudioCourseSound {
    s32  nCourse;               // 0x0    a GM_CourseType_t (Game_GetCourse)
    u8   nHoleNumber;           // 0x4    the hole index + 1
    u8   nVarSet;               // 0x5    the variation set of the ambience's track 4
    u8   unk6[0x8 - 0x6];
} GameAudioCourseSound;
LAYOUT_ASSERT(GameAudioCourseSound, 0x8);

// The aliases the course's sounds share (TSndEmitterParam.nAlias), by which the game drives them.
enum {
    EMI_ALIAS_WIND_RAIN = 0,            // the wind (tracks 0 and 1) and the rain (track 2)
    EMI_ALIAS_TREES = 1,                // the trees in the wind
    EMI_ALIAS_TARGET_GAMES = 3,         // the target games' points (track 0) and shot clock (track 1)
    EMI_ALIAS_SKILLZ_HOLE3 = 4,         // the surfaces the ball lands on at hole 3 of Skillz
    EMI_ALIAS_LONG_DRIVE = 5,           // } the long-drive contests' (Gaud_LongDriveUi_Play), the
    EMI_ALIAS_LONG_DRIVE_STEPPED = 6    // } second one's track a stepped one
};

// A sound placed on the course: the data of the stream object Gaud_ActorDownloadCallback is handed.
typedef struct TSndEmitterParam {
    u8   unk0[0x10];
    f32  vPos[3];               // 0x10   where it plays, unless its alias plays as a pair
    u8   unk1C[0x22 - 0x1C];
    s16  nSound;                // 0x22   the sound, 0 for none
    u32  nAlias;                // 0x24   EMI_ALIAS_*
} TSndEmitterParam;

// What streams in the background (gGameAudioStreamContext).
typedef enum EStmContext {
    STM_CONTEXT_NONE = 0,
    STM_CONTEXT_MUSIC = 1,
    STM_CONTEXT_AMBIENCE = 2            // the course's
} EStmContext;

#define CROWD_REACTION_NONE (-1)        // no crowd reaction (Gaud_InitCrowdReactionSound's numbers)

// Called from other files: music by the menus (FE_MessageTable.c GM_vControlMusic); startUp.c's sound.
void SetStreamingContext(void);                      // picks music or ambience and records it in
                                                     // gGameAudioStreamContext
void Gaud_StartMusic(int a, int b);
u8   Gaud_GetMusicStatus(void);
void Gaud_RestartMusic(void);
void Aud_PlayBuiltInSound(u8 nSound);
// Menu sound n: a step of the UI sound emitter's track 0, or for 1 and 6 of its track 1.
void Gaud_PlayUISound(s32 n);
void Gaud_Monitor(void);
void Gaud_ActorDownloadCallback(TStreamData* pActorData, int nPosType);
void Gaud_InitFE(void);
void Gaud_ExitFE(void);
void Gaud_InitHole(void);
void Gaud_ExitHole(void);
void Gaud_EndHole(void);
void Gaud_InitSwing(u8 playerID);
void Gaud_UpdtSwing(u8 playerID);
void Gaud_SwingBallHit(u8 playerID);
void Gaud_BallBounce(u8 playerID);
void Gaud_BallStopped(u8 playerID);
void Gaud_BallInCup(u8 playerID);
void Gaud_BallHitPole(u8 playerID);
void Gaud_BallHitMetalTarget(u8 playerID);
void Gaud_CameraShake(u8 playerID, u8 filter);
void Gaud_TextFall(void);
void Gaud_PlayTextDitty(int type);
void Gaud_StartShotClock(void);
void Gaud_MultiplierBonus(void);
void Gaud_LetterForfeit(void);
void Gaud_LetterGained(void);
void Gaud_Tappa(u8 playerID);
void Gaud_Spina(u8 playerID);
void Gaud_PlayTappaFeedback(u8 playerID);
void Gaud_InitGameBreaker(u8 playerID, u8 predicted);
void Gaud_ExitGameBreaker(u8 playerID);
void Gaud_InitCamZoom(u8 playerID);
void Gaud_ExitCamZoom(u8 playerID);
void Gaud_InitSpecialShot(u8 playerID);
void Gaud_UpdtSpecialShot(u8 nPlayer, u8 n);
void Gaud_ExitSpecialShot(u8 nPlayer);
void Gaud_ExitCrowdReactionSound(void);
void Gaud_FireQuickCheer(void);
void Gaud_Pause(u8 bOn);
void Gaud_PlayGameUISound(u8 a, int n);
s32  Gaud_RewardCommentaryIsPlaying(void);
void Gaud_StartFEMusic(int bFirstTime);
u8   Gaud_GetCommentStatus(void);
u8   Gaud_GetStreamingStatus(void);
void Aud_InitMovie(void);
void Aud_ExitMovie(void);
void Aud_StartMovie(void);
void Aud_CycleMovie(void);
s32  Aud_InitSession(u8 sessionID, u8 subsessID, u8 nListeners, int options);

#endif
