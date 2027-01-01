// psmgr.h: PsMgr.c, the manager of the weather particle effects. Its callers ask for an effect by
// kind (0-3); on the GameCube only kind 0, the rain (GoShaderObject_Rain_Gc.c), does anything.

#ifndef PSMGR_H
#define PSMGR_H

#include "engine.h"

#define PS_NUM_KINDS 4

// PsMgr.c's state, reached through gpPsMgrState (it points at gPsMgrState).
typedef struct PsMgrState {
    s32  unk0;                  // 0x0
    s32  nFrameToggle;          // 0x4  flipped by fn_800A2BA8, cleared by fn_800A2934
} PsMgrState;
LAYOUT_ASSERT(PsMgrState, 0x8);

extern PsMgrState gPsMgrState;
extern PsMgrState* gpPsMgrState;
extern void* gPsMgrEffects[PS_NUM_KINDS];   // each kind's effect object (NULL: none)
extern char gPsMgrTextureNames[20][9];      // the names listed by the 'sfxd' object (fn_800A29B4)

void fn_800A2934(void);
void fn_800A2958(void);
void PsMgr_RegisterStreamClients(void);     // register the 'sfxd' stream handler (fn_800A29B4)
void PsMgr_UnregisterStreamClients(void);   // and unregister it
// Start the effect of kind nKind; pArg points at its strength (NULL: 0.9). n3 is not used.
s32  fn_800A2A80(s32 nKind, f32* pArg, s32 n3);
void fn_800A2B34(s32 nKind);    // stop it
void fn_800A2BA8(void);
void fn_800A2BBC(int nView);    // move the rain on by a frame (the view is not used)
void fn_800A2C08(int nView);    // draw it (the view is not used)

// ---- PsBallFx.c: the ball's particle effects ----------------------

// One of UFstPart.c's particle emitters (PsBallFx.c starts them), 0x1A8 bytes. Its mesh is a row 9
// shader object (the particle shader, GoShaderObject_Particle_Gc.c) made from its params.
typedef struct PsEmitter {
    f32  mtx[4][4];             // 0x00  the new particles go through it (ParticleMsg.u.emit.pMtx);
                                //       row 3 is its position (fn_800A3D6C)
    struct PsEmitter* pNext;    // 0x40  the next in the list fn_80099EA4 pushes onto
    f32  fBurstTimeLeft;        // 0x44  -1 from fn_80099758
    f32  fTimeToNextBurst;      // 0x48
    f32  fLastStep;             // 0x4C  the time step fn_80099344 last moved it on by
    s32  nEmitted;              // 0x50  how many particles it has emitted; fn_800A3DF4 sets 1000000
    s32  nUnread;               // 0x54  -1 from fn_80099758
    s32  nFramesSinceDrawn;     // 0x58  cleared by fn_80099B74; counted up by fn_80099344
    u8   bInUse;                // 0x5C  in use: set by fn_80099758, cleared by fn_80098BDC
    u8   unk5D[0x60 - 0x5D];
    ParticleParams params;      // 0x60  its settings, copied from those fn_80099758 is given
    ShaderObject mesh;          // 0x180 its particle system
} PsEmitter;
LAYOUT_ASSERT(PsEmitter, 0x1A8);

// A type 7 actor's stream record (UKernel.c's Kernel_DownloadActors hands it to fn_8009943C): a
// particle emitter placed in the course. 0xF0 bytes, or 0xFC with the last three fields. Each field
// goes to the ParticleParams field named after it.
typedef struct PsEmitterRecord {
    u8   unk0[8];
    s32  nActorId;              // 0x08  -> n90
    u8   unkC[4];
    f32  vPos[3];               // 0x10  -> v80: where it is
    s32  uId;                   // 0x1C  -> unk0
    s32  nTexture;              // 0x20  -> nTexture
    s32  nCount;                // 0x24  -> nCount
    f32  fPitch;                // 0x28  -> fMinRadius
    f32  fYaw;                  // 0x2C  -> fPitchRotSpeed
    f32  fRoll;                 // 0x30  -> fRadiusRange
    f32  fMinDispersionAngle;   // 0x34  -> fDispersionAngleRange
    f32  fDispersionAngleRange; // 0x38  -> fYawRotSpeed
    f32  fYawRotSpeed;          // 0x3C  -> fMinSpeed
    f32  fPitchRotSpeed;        // 0x40  -> fSpeedRange
    f32  fMinRadius;            // 0x44  -> fRoll
    f32  fRadiusRange;          // 0x48  -> fMinDispersionAngle
    f32  fMinSpeed;             // 0x4C  -> fPitch
    f32  fSpeedRange;           // 0x50  -> fYaw
    f32  fInitialSize;          // 0x54  -> f10
    f32  fInitialSizeRange;     // 0x58  -> f14
    f32  fSizeChangeRate;       // 0x5C  -> f118
    f32  fMaxSize;              // 0x60  -> f114
    f32  vStartColor[4];        // 0x64  -> vF0
    f32  vColorRate[4];         // 0x74  -> vC0
    f32  vMinColor[4];          // 0x84  -> vD0
    f32  vMaxColor[4];          // 0x94  -> vE0
    f32  fRotSpeed;             // 0xA4  -> fC
    f32  fLifetime;             // 0xA8  -> f4
    f32  vAcceleration[3];      // 0xAC  -> vB0
    f32  vWindVelocity[3];      // 0xB8  -> vA0
    f32  fDrag;                 // 0xC4  -> f110
    f32  vPositionSpread[3];    // 0xC8  -> v60
    f32  fBurstPeriod;          // 0xD4  -> f18
    f32  fBurstPeriodRange;     // 0xD8  -> f1C
    f32  fBurstDuration;        // 0xDC  -> f20
    s32  nParticlesPerFrame;    // 0xE0  -> u5C
    s32  nUnread;               // 0xE4  -> n6E
    u32  uFlags;                // 0xE8  -> u58; with 0x4000, or 0x40000 in split screen, fn_8009943C
                                //       starts nothing
    f32  fBurstPhase;           // 0xEC  -> f94
    f32  fAlphaIn0;             // 0xF0  -> f104 (0 in a 0xF0-byte record)
    f32  fAlphaInRate;          // 0xF4  -> f108 (512)
    f32  fRotDrag;              // 0xF8  -> f100 (0.001)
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
    ShaderObject mesh[1];       // 0x00  a row 0 shader object (Skin.c's SD_InitShaderObject; fn_800A2E14 frees it)
    f32* apPositions[1];        // 0x28  } freed by fn_800A2E14; PsBallFx_InitModule allocates 0x960,
    f32* apTexCoords[1];        // 0x2C  } 0x640 and 0x320 bytes: 200 vertices' positions (x, y, z),
    u8*  apColors[1];           // 0x30  } texture corners (0,0) (1,0) (0,1) (1,1) of 50 quads, colours
    s32  aNextVerts[1];         // 0x34  } the next vertex (ring of 200); cleared by fn_800A2E68
    s32  aNextIndices[1];       // 0x38  } the next index (ring of 600)
    s32  aOldestVerts[1];       // 0x3C  } the oldest vertex once the ring is full
    s32  aFirstIndices[1];      // 0x40  } the first index drawn
    s32  aVertCounts[1];        // 0x44  } the vertices in use (up to 200)
    TexBank*  pBank;            // 0x48  the "sandtrl" texture's bank (PsBallFx_InitModule)
    TexEntry* pTex;             // 0x4C  and the texture
    u16* apIndices[1];          // 0x50  the indices; freed by fn_800A2E14 (0x4B0 bytes)
    f32  aLastPositions[1][4];  // 0x54  the ball position the trail last reached; cleared by fn_800A2E68
    f32  aLastDirections[1][4]; // 0x64  the direction it last went
    PsEmitter* pBallTrailEmitter[2]; // 0x74  one per view (Player.nView[0]); fn_800A2FFC
    PsEmitter* pGrassSprinkleEmitter[(0x88 - 0x7C) / 4];    // 0x7C  one per view (Player.nView[0])
} PsBallFxState;
LAYOUT_ASSERT(PsBallFxState, 0x88);

// gPsBallFxEffectEmitters[14][5]: for each kind of ball effect, up to five emitters (fn_800A30E4).
typedef struct PsBallFxEmit {
    s32  nDef;                  // 0x0  the emitter (gPsBallFxEmitterParams index); -1: none
    f32  fMin;                  // 0x4  started only when the caller's value is at least this
} PsBallFxEmit;
extern PsBallFxEmit gPsBallFxEffectEmitters[14][5];

// Two vectors per course for emitters 0, 6 and 14 (fn_800A2E68); gPsBallFxWallabyCreekSandColors replaces
// them on
// course 18 in some modes.
extern f32 gPsBallFxSandColors[21][2][4];  // 21: NUM_COURSE_DATA (game.h)
extern f32 gPsBallFxWallabyCreekSandColors[2][4];

extern PsBallFxState* gpPsBallFxState;
extern ParticleParams gPsBallFxEmitterParams[25]; // the ball effects' emitter settings
extern PsEmitter* gpPsEmitterList;          // UFstPart.c's list head (fn_80099EA4)

// UFstPart.c
PsEmitter* fn_80099758(ParticleParams* pParams);  // make an emitter from pParams (may return NULL)
void fn_80099EA4(PsEmitter* pEmitter);       // push pEmitter onto the list at gpPsEmitterList
void fn_8009943C(PsEmitterRecord* pRecord, u32 uSize);  // start the emitter a stream record places
void fn_80098A98(void);
void fn_80098B5C(void);
void fn_80098C70(void);
void fn_80099344(f32 fTime);
void fn_80099BA0(struct Camera* pCamera);

void fn_800A3D6C(f32* pPos, int nPlayer);
void fn_800A3DF4(int nPlayer);

void fn_800A2E68(void);
void PsBallFx_InitModule(void);
void fn_800A2E14(void);
void fn_800A2FFC(int nPlayer, int bOn);
void fn_800A31E0(struct Ball* pBall, int nPlayer);
void fn_800A3348(struct Ball* pBall, int nPlayer);
void PsBallFx_TriggerTrail(struct Ball* pBall, int nPlayer);
void fn_800A3A84(void);
void fn_800A3CB0(f32* pPos, int nPlayer);

#endif
