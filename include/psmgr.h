// psmgr.h: the weather's particle effects (PsMgr.c) and the particle emitters (UFstPart.c and
// PsBallFx.c).

#ifndef PSMGR_H
#define PSMGR_H

#include "engine.h"
#include "unsorted/cull.h"      // Camera

// The kinds of weather effect, by the weather weather.c starts them for. Only PS_KIND_RAIN, the rain
// shader object (rain.h), is ever made; the others do nothing.
enum {
    PS_KIND_RAIN = 0,
    PS_KIND_RAIN_1 = 1,         // } started and stopped with the rain
    PS_KIND_RAIN_2 = 2,         // }
    PS_KIND_WIND = 3,           // a windy day
    PS_NUM_KINDS = 4
};

#define PS_MAX_TEXTURES       20
#define PS_TEXTURE_NAME_SIZE  9     // eight letters and the 0

// PsMgr.c's state, reached through gpPsMgrState (it points at gPsMgrState).
typedef struct PsMgrState {
    s32  unk0;                  // 0x0
    s32  nFrameToggle;          // 0x4  0 or 1 in turn, a frame each; nothing else uses it
} PsMgrState;
LAYOUT_ASSERT(PsMgrState, 0x8);

extern PsMgrState gPsMgrState;
extern PsMgrState* gpPsMgrState;
extern void* gPsMgrEffects[PS_NUM_KINDS];   // each kind's effect object (NULL: none)
// The particle emitters' textures, by number (ParticleParams.nTexture), from the 'sfxd' stream object.
extern char gPsMgrTextureNames[PS_MAX_TEXTURES][PS_TEXTURE_NAME_SIZE];

void PsMgr_Init(void);
void PsMgr_Shutdown_Empty(void);
void PsMgr_RegisterStreamClients(void);     // start and stop taking 'sfxd' objects from the streams
void PsMgr_UnregisterStreamClients(void);
// Starts an effect. For the rain, *pStrength is how hard it rains (weather.c gives 0.1 to 1): it sets how
// the hole is relit, and the streaks look the same at any strength. Always returns 0.
s32  PsMgr_StartEffect(s32 nKind, f32* pStrength, s32 nUnused);
void PsMgr_StopEffect(s32 nKind);
void PsMgr_StartFrame(void);
void PsMgr_Update(int nView);   // moves the rain on by a frame; nView is not read
void PsMgr_Draw(int nView);     // draws it; nView is not read

// ---- UFstPart.c: the particle emitters -----------------------------

// The fixed emitters, which effects with a limited number of particles share.
#define PSEMITTER_POOL_SIZE       6
#define PSEMITTER_POOL_PARTICLES  128   // the particles each has room for
#define PSEMITTER_MIN_PARTICLES   16    // the least any emitter has room for

// A particle emitter. It emits in bursts, each of some particles a frame for fBurstDuration.
typedef struct PsEmitter {
    f32  mToWorld[4][4];        // 0x00  where the new particles go; row 3 is its position
    struct PsEmitter* pNext;    // 0x40  the next on the list (gpPsEmitterList)
    f32  fBurstTimeLeft;        // 0x44  seconds left of this burst; below 0 between bursts
    f32  fTimeToNextBurst;      // 0x48  seconds to the next burst
    f32  fLastStep;             // 0x4C  the last frame's time
    s32  nEmitted;              // 0x50  how many particles it has emitted, compared with its reservoir
    s32  nUnread;               // 0x54  set to -1; not read
    s32  nFramesSinceDrawn;     // 0x58  counted up to 119 with PARTICLEPARAMS_PAUSE_UNSEEN
    u8   bInUse;                // 0x5C  a fixed one is taken until this is 0
    u8   unk5D[0x60 - 0x5D];
    ParticleParams params;      // 0x60  its settings, a copy of those it was made from
    ShaderObject particles;     // 0x180 its particle system (SD_TYPE_PARTICLE)
} PsEmitter;
LAYOUT_ASSERT(PsEmitter, 0x1A8);
#define PSEMITTER_NEXT_WORD 16          // pNext's place, counted in words (FstPart_SortList)

// A DYNOBJ_TYPE_EMITTER actor's stream record: a particle emitter placed on the hole. Some have only the
// first PSEMITTERRECORD_SHORT_SIZE bytes. Each field goes to the ParticleParams field of the same name.
typedef struct PsEmitterRecord {
    u8   unk0[8];
    s32  nActorId;              // 0x08  not read
    u8   unkC[4];
    f32  vPos[3];               // 0x10  where it is
    s32  uId;                   // 0x1C  a four-letter name; not read
    s32  nTexture;              // 0x20
    s32  nCount;                // 0x24
    f32  fPitch;                // 0x28
    f32  fYaw;                  // 0x2C
    f32  fRoll;                 // 0x30
    f32  fMinDispersionAngle;   // 0x34
    f32  fDispersionAngleRange; // 0x38
    f32  fYawRotSpeed;          // 0x3C
    f32  fPitchRotSpeed;        // 0x40  not read
    f32  fMinRadius;            // 0x44
    f32  fRadiusRange;          // 0x48
    f32  fMinSpeed;             // 0x4C
    f32  fSpeedRange;           // 0x50
    f32  fInitialSize;          // 0x54
    f32  fInitialSizeRange;     // 0x58
    f32  fSizeChangeRate;       // 0x5C
    f32  fMaxSize;              // 0x60
    f32  vStartColor[4];        // 0x64
    f32  vColorRate[4];         // 0x74
    f32  vMinColor[4];          // 0x84
    f32  vMaxColor[4];          // 0x94
    f32  fRotSpeed;             // 0xA4
    f32  fLifetime;             // 0xA8
    f32  vAcceleration[3];      // 0xAC
    f32  vWindVelocity[3];      // 0xB8
    f32  fDrag;                 // 0xC4
    f32  vPositionSpread[3];    // 0xC8
    f32  fBurstPeriod;          // 0xD4
    f32  fBurstPeriodRange;     // 0xD8
    f32  fBurstDuration;        // 0xDC
    s32  nParticlesPerFrame;    // 0xE0
    s32  nUnread;               // 0xE4  not read
    u32  uFlags;                // 0xE8  PARTICLEPARAMS_*
    f32  fBurstPhase;           // 0xEC
    f32  fAlphaIn0;             // 0xF0  0 in a short record
    f32  fAlphaInRate;          // 0xF4  512 in a short record
    f32  fRotDrag;              // 0xF8  0.001 in a short record
} PsEmitterRecord;
LAYOUT_ASSERT(PsEmitterRecord, 0xFC);
#define PSEMITTERRECORD_SHORT_SIZE 0xF0     // without the last three fields

// One of the four queues FstPart_SortList merges between.
typedef struct PsSortRun {
    void* pHead;                // 0x0
    void* pTail;                // 0x4  the last node appended
    u32  nCount;                // 0x8  how many nodes it holds (the links past them are not cleared)
} PsSortRun;

extern PsEmitter* gPsEmitterPool[PSEMITTER_POOL_SIZE];  // the fixed emitters
extern s32 gPsEmitterPoolNext;          // the one the next effect gets
extern PsEmitter* gpPsEmitterList;      // the emitters that have been started
extern f32 gPsEmitterSortOrigin[4];     // where they are seen from: the view's eye

void FstPart_Init(void);
void FstPart_Shutdown(void);
void FstPart_FreeAllEmitters(void);
void FstPart_StopPoolEmitters(void);
void FstPart_InitParticle(ParticleParams* pParams, f32* pPos, f32* pVel, f32* pInitialAngle, f32* pRotSpeed,
                          f32* pInitialSize);
void FstPart_UpdateAll(f32 fTime);
void FstPart_StartActorEmitter(PsEmitterRecord* pRecord, u32 uSize);
PsEmitter* FstPart_CreateEmitter(ParticleParams* pParams);
void FstPart_DrawAll(struct Camera* pCamera);
void FstPart_AddEmitter(PsEmitter* pEmitter);

// ---- PsBallFx.c: the ball's particle effects ----------------------

// PsBallFx.c's state (gPsBallFxState, 0x88 bytes), reached through gpPsBallFxState. The sand trail's
// fields (0x28-0x74) are arrays of one, indexed by the trail number (fn_800A34C0).
typedef struct PsBallFxState {
    ShaderObject mesh[1];       // 0x00  an SD_TYPE_PRELIT_TEXTURED shader object
    f32* apPositions[1];        // 0x28  } freed by PsBallFx_CloseModule; PsBallFx_InitModule allocates 0x960,
    f32* apTexCoords[1];        // 0x2C  } 0x640 and 0x320 bytes: 200 vertices' positions (x, y, z),
    u8*  apColors[1];           // 0x30  } texture corners (0,0) (1,0) (0,1) (1,1) of 50 quads, colours
    s32  aNextVerts[1];         // 0x34  } the next vertex (ring of 200); cleared by PsBallFx_InitForHole
    s32  aNextIndices[1];       // 0x38  } the next index (ring of 600)
    s32  aOldestVerts[1];       // 0x3C  } the oldest vertex once the ring is full
    s32  aFirstIndices[1];      // 0x40  } the first index drawn
    s32  aVertCounts[1];        // 0x44  } the vertices in use (up to 200)
    TexBank*  pBank;            // 0x48  the "sandtrl" texture's bank (PsBallFx_InitModule)
    TexEntry* pTex;             // 0x4C  and the texture
    u16* apIndices[1];          // 0x50  the indices; freed by PsBallFx_CloseModule (0x4B0 bytes)
    f32  aLastPositions[1][4];  // 0x54  the ball position the trail last reached; cleared by
                                //       PsBallFx_InitForHole
    f32  aLastDirections[1][4]; // 0x64  the direction it last went
    PsEmitter* pBallTrailEmitter[2]; // 0x74  one per view (Player.viewControllerID[0]); fn_800A2FFC
    PsEmitter* pGrassSprinkleEmitter[(0x88 - 0x7C) / 4];    // 0x7C  one per view (Player.viewControllerID[0])
} PsBallFxState;
LAYOUT_ASSERT(PsBallFxState, 0x88);

// gPsBallFxEffectEmitters[14][5]: for each kind of ball effect, up to five emitters (PsBallFx_PlayEffect).
typedef struct PsBallFxEmit {
    s32  nDef;                  // 0x0  the emitter (gPsBallFxEmitterParams index); -1: none
    f32  fMin;                  // 0x4  started only when the caller's value is at least this
} PsBallFxEmit;
extern PsBallFxEmit gPsBallFxEffectEmitters[14][5];

// Two vectors per course for emitters 0, 6 and 14 (PsBallFx_InitForHole); gPsBallFxWallabyCreekSandColors
// replaces them on course 18 in some modes.
extern f32 gPsBallFxSandColors[21][2][4];  // 21: NUM_COURSE_DATA (game.h)
extern f32 gPsBallFxWallabyCreekSandColors[2][4];

extern PsBallFxState* gpPsBallFxState;
extern ParticleParams gPsBallFxEmitterParams[25]; // the ball effects' emitter settings

void fn_800A3D6C(f32* pPos, int nPlayer);
void fn_800A3DF4(int nPlayer);

void PsBallFx_InitForHole(void);
void PsBallFx_InitModule(void);
void PsBallFx_CloseModule(void);
void fn_800A2FFC(int nPlayer, int bOn);
void fn_800A31E0(struct Ball* pBall, int nPlayer);
void fn_800A3348(struct Ball* pBall, int nPlayer);
void PsBallFx_TriggerTrail(struct Ball* pBall, int nPlayer);
void PsBallFx_Draw(void);
void fn_800A3CB0(f32* pPos, int nPlayer);

#endif
