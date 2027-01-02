// psmgr.h: the weather's particle effects (PsMgr.c) and the particle emitters (UFstPart.c and
// PsBallFx.c).

#ifndef PSMGR_H
#define PSMGR_H

#include "engine.h"
#include "unsorted/cull.h"      // RC_SRenderCtx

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

// ---- PsBallFx.c: the ball's particle effects ----------------------

// One of UFstPart.c's particle emitters (PsBallFx.c starts them), 0x1A8 bytes. Its mesh is a
// SD_TYPE_PARTICLE shader object (the particle shader, GoShaderObject_Particle_Gc.c) made from its params.
typedef struct PsEmitter {
    f32  mtx[4][4];             // 0x00  the new particles go through it (ParticleMsg.u.emit.pMtx);
                                //       row 3 is its position (fn_800A3D6C)
    struct PsEmitter* pNext;    // 0x40  the next in the list fn_80099EA4 pushes onto
    f32  fBurstTimeLeft;        // 0x44  seconds left of this burst; -1 from fn_80099758
    f32  fTimeToNextBurst;      // 0x48  seconds to the next burst
    f32  fLastStep;             // 0x4C  the time step FstPart_UpdateAll last moved it on by
    s32  nEmitted;              // 0x50  how many particles it has emitted; fn_800A3DF4 sets 1000000
    s32  nUnread;               // 0x54  -1 from fn_80099758; not read
    s32  nFramesSinceDrawn;     // 0x58  cleared by fn_80099B74; counted up by FstPart_UpdateAll
    u8   bInUse;                // 0x5C  set by fn_80099758, cleared by fn_80098BDC
    u8   unk5D[0x60 - 0x5D];
    ParticleParams params;      // 0x60  its settings, copied from those fn_80099758 is given
    ShaderObject mesh;          // 0x180 its particle system
} PsEmitter;
LAYOUT_ASSERT(PsEmitter, 0x1A8);

// A DYNOBJ_TYPE_EMITTER actor's stream record (UKernel.c's Kernel_DownloadActors hands it to
// FstPart_StartActorEmitter): a particle emitter placed in the course. 0xF0 bytes, or 0xFC with the last
// three fields. Each field goes to the ParticleParams field of the same name.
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
    u32  uFlags;                // 0xE8  with 0x4000, or 0x40000 in split screen,
                                //       FstPart_StartActorEmitter starts nothing
    f32  fBurstPhase;           // 0xEC
    f32  fAlphaIn0;             // 0xF0  0 for a 0xF0-byte record
    f32  fAlphaInRate;          // 0xF4  512 for a 0xF0-byte record
    f32  fRotDrag;              // 0xF8  0.001 for a 0xF0-byte record
} PsEmitterRecord;
LAYOUT_ASSERT(PsEmitterRecord, 0xFC);

// One of the four queues UFstPart.c's list sort (fn_80099C50) merges between.
typedef struct PsSortRun {
    void* pHead;                // 0x0
    void* pTail;                // 0x4  the last node appended
    u32  nCount;                // 0x8  how many nodes it holds (the links past them are not cleared)
} PsSortRun;

// UFstPart.c's six fixed emitters.
extern PsEmitter* gPsEmitterPool[6];
extern s32 gPsEmitterPoolNext;  // UFstPart.c: the fixed emitter fn_80099758 hands out next
extern f32 gPsEmitterSortOrigin[4]; // UFstPart.c: the point fn_80099E34 orders emitters by distance from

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
    TX_STextureGroup* pBank;       // 0x48  the "sandtrl" texture's bank (PsBallFx_InitModule)
    TX_STextureGroupTexture* pTex; // 0x4C  and the texture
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
extern PsEmitter* gpPsEmitterList;          // UFstPart.c's list head (fn_80099EA4)

// UFstPart.c
PsEmitter* fn_80099758(ParticleParams* pParams);  // make an emitter from pParams (may return NULL)
void fn_80099EA4(PsEmitter* pEmitter);       // push pEmitter onto the list at gpPsEmitterList
// Start the emitter a stream record places.
void FstPart_StartActorEmitter(PsEmitterRecord* pRecord, u32 uSize);
void FstPart_Init(void);
void FstPart_Shutdown(void);
void fn_80098C70(void);
void FstPart_UpdateAll(f32 fTime);
void FstPart_DrawAll(struct RC_SRenderCtx* pCamera);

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
