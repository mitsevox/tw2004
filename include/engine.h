// engine.h: the services under the game code that more than one file calls: memory and strings,
// math, the random streams, the file streamer (UStream.c), controller input, events, sound and
// effects. Views and cameras are in camera.h, the golfer's character in character.h, the game
// itself in game.h.

#ifndef ENGINE_H
#define ENGINE_H

#include "game_types.h"
#include "platform.h"
#include "gx.h"

// ---- memory and strings ----------------------------------------------------------------------

// LLMem_Gc.c: the engine's memcpy, memmove, memset and memcmp.
void* Mem_cpy(void* s1, const void* s2, u32 n);                // memcpy; returns s1
void* Mem_move(void* dst, const void* src, u32 n);             // memmove: may overlap; returns dst
void* Mem_set(void* s, int c, u32 n);                          // memset; returns s
int   Mem_compare(const void* s1, const void* s2, u32 n);      // memcmp: -1, 0 or 1
// UCirc.c: the game's own heap, one big block from the system heap with blocks cut from either end
// of its free spans.

// Where Circular_MemAllocFunc takes a block from: the system heap, or the low or high end of a free
// span of the game's heap.
typedef enum TTypeAcces {
    MEMTYPE_SYSTEM        = 0,  // the system heap (Mem_AllocFunc)
    MEMTYPE_HIGH          = 1,  // the high end of the first span big enough, searching down from
                                // the cursor
    MEMTYPE_LOW           = 2,  // the low end of the first span big enough, searching up from the
                                // cursor, which then moves to that span
    MEMTYPE_HIGH_BEST_FIT = 4   // the high end of the smallest span big enough
} TTypeAcces;

void  Circular_DestroyBuffer(void);
void  Circular_InitOnce(void);
void  Circular_PreInit(void);
void  Circular_CreateBuffer(void);
void  Circular_InitBuffer(void);
void  Circular_CloseBuffer(void);
void* Circular_MemAllocFunc(int MemSize, TTypeAcces TypeMem, int align, const char* filename,
                            int lineNumber);
void  Circular_MemFreeFunc(void* Ptr);
void  Circular_SetCurrentMemType(TTypeAcces eType);
TTypeAcces Circular_GetCurrentMemType(void);
void  Circular_ClearMemorySizeRecorder(void);
void  Circular_StartMemorySizeRecorder(void);
void  Circular_StopMemorySizeRecorder(void);
s32   Circular_GetCurrentMemorySizeRecorder(void);
// The main-memory heap (LLMem.c), which Mem_InitOnce makes from the arena. Mem_AllocFunc returns a block
// aligned to align bytes (0: 16); it does not read memoryType.
typedef struct HeapBlockHead {
    void* pBlock;               // 0x0  the OS heap's block it is in
    u32   uSize;                // 0x4  the bytes asked for
} HeapBlockHead;

void  Mem_InitOnce(void);
void* Mem_AllocFunc(u32 size, u16 align, int memoryType);
void  Mem_FreeFunc(void* memPtr);       // frees what Mem_AllocFunc allocated

// The game's clock (LLTime.c): a 64-bit count of ticks since the current mode started (each mode's
// start calls TI_vInitModule), made from the 32-bit tick (TI_uiReadCP0Count) by counting its
// wraps, and five counters that time against it like stopwatches.
typedef union ClockTime {
    u64 u;
    struct {
        u32 nHi;                // in tNow, the times the tick has wrapped
        u32 nLo;                // in tNow, the tick
    } w;
} ClockTime;

// The counters the game uses; the other two are never started.
enum {
    TI_COUNTER_REALTIME = 0,    // reset and started each time a mode starts, never paused
    TI_COUNTER_GAME = 1,        // a round's time: started with the round, stopped while paused
    TI_COUNTER_FRONTEND = 2     // runs while the front end is up
};
#define TI_NUM_COUNTERS 5

typedef struct TI_SCounter {
    ClockTime tBase;            // 0x00  a running counter reads the clock minus this
    ClockTime tStop;            // 0x08  the clock when it was stopped
    u8   bRunning;              // 0x10
} TI_SCounter;
LAYOUT_ASSERT(TI_SCounter, 0x18);

typedef struct TI_STimeManager {
    ClockTime tStart;           // 0x00  the tick at TI_vInitModule, high half 0
    ClockTime tNow;             // 0x08  the clock at the last reading
    TI_SCounter aCounters[TI_NUM_COUNTERS];    // 0x10
    u8   unk88[0x110 - 0x88];   // 0x88  no code reads these
} TI_STimeManager;
LAYOUT_ASSERT(TI_STimeManager, 0x110);

extern TI_STimeManager  gTimeManager;
extern TI_STimeManager* gpTimeManager;      // always &gTimeManager

#define PARTICLE_NUM_BUFFERS   2
#define PARTICLE_MAX_PARTICLES 2500     // in a buffer, for every system together

struct ParticleVertex;

// The particles of every system (GoShaderObject_Particle_Gc.c, gpParticleBuffers), kept twice: one buffer
// is drawn while the other is brought up to date, and they change places each frame.
typedef struct ParticleBuffers {
    struct ParticleVertex* apVerts[PARTICLE_NUM_BUFFERS];   // 0x00  the particles
    f32*  apAges[PARTICLE_NUM_BUFFERS];     // 0x08  their ages in seconds
    u8    nDrawBuffer;          // 0x10  the one being drawn
    u32   nNextParticle;        // 0x14  the first particle no system holds yet
} ParticleBuffers;

extern ParticleBuffers  gParticleBuffers;
extern ParticleBuffers* gpParticleBuffers;

u32  TI_uiReadCP0Count(void);           // the hardware's 32-bit tick (urandom.c)
void TI_vInitModule(void);              // sets the clock going, every counter reset and stopped
void TI_vCloseModule(void);             // does nothing
u64  TI_sRead(void);                    // the clock, since TI_vInitModule
void TI_vStartCounter(int nCounter);    // starts, or resumes from where it stopped
u8   TI_bCounterIsRunning(int nCounter);
u64  TI_sStopCounter(int nCounter);     // stops; returns the reading
u64  TI_sReadCounter(int nCounter);     // the reading, running or not
f32  TI_fConvertTimeDifToSeconds(u64 sTimeValue1_p, u64 sTimeValue2_p);    // seconds from the second
                                        // reading to the first (gomainloop.c)
void TI_vResetCounter(int nCounter);    // the reading back to 0, running or not
#define SKA_NAME_LENGTH     12      // the characters a name code holds
#define SKA_NAME_NUM_CHARS  40      // the characters it can be made of (gSKANameChars), '\0' among them
#define SKA_NAME_NUM_CODES  128     // the characters gSKANameCodes has a digit or -1 for
// Pack up to SKA_NAME_LENGTH characters of szName into a 64-bit code (table gSKANameCodes), stored with
// its bytes reversed; returns 0, 1 for a longer name, else 2 when a character was replaced.
int   SKA_PackName(u64* pId, const char* szName);
// And back: the characters a code in this machine's byte order was made from (table gSKANameChars);
// szName takes SKA_NAME_LENGTH + 1. SKA_PackName's own codes go through SKA_UnpackSwappedName.
void  SKA_UnpackName(u64* pId, char* szName);
void  SKA_UnpackSwappedName(u64* pId, char* szName);      // for a code stored with its bytes reversed
extern char gSKANameChars[SKA_NAME_NUM_CHARS];   // the character of each digit of a name code
extern s32  gSKANameCodes[SKA_NAME_NUM_CODES];                  // each character's digit, -1 for none

// UMemPool.c: a pool of fixed-size nodes carved from one block of the game's heap: the header,
// padded to the pool's alignment, then the nodes. A free node holds the next free one in its first
// word.
typedef struct UMemPoolNode {
    struct UMemPoolNode* pNext; // 0x0  the next free node
} UMemPoolNode;

typedef struct UMemPoolS {
    u32  uNodeSize;             // 0x0  one node, rounded up to the alignment
    u8*  pEnd;                  // 0x4  the end of the pool's block: a pointer between the pool and pEnd
                                //      is one of its nodes (UKernel.c)
    u16  nNodes;                // 0x8  how many nodes the pool has
    u16  nFree;                 // 0xA  how many are on the free list
    UMemPoolNode* pFree;        // 0xC  the free list
} UMemPoolS;
LAYOUT_ASSERT(UMemPoolS, 0x10);
typedef UMemPoolS* MemPoolPtr;

MemPoolPtr CreateMemPool(int numToPreallocate, u32 sizeOfEntry, TTypeAcces memoryType, u32 alignment);
void  DeleteMemPool(MemPoolPtr memPool);                  // frees the pool and all its nodes
void* AllocPoolMem(MemPoolPtr memPool);                   // a node, NULL when none is free
void  ReturnPoolMem(MemPoolPtr memPool, void* poolEntry); // gives a node back
// Sorts nCount items of nSize bytes with pfnCompare.
void  qsort(void* pBase, u32 nCount, u32 nSize, s32 (*pfnCompare)(const void* pA, const void* pB));

// ---- time ------------------------------------------------------------------------------------

#define FRAME_RATE 59.94f               // frames a second (NTSC)
#define FRAME_TIME (1.0f / FRAME_RATE)  // one frame, in seconds

// LLRTClock_Gc.c: the console's date and time: month 1-12, day of the month, the full year, hour
// 0-23, minute, second, millisecond. Always TRUE.
int  RTClock_GetCurrentTime(s32* pMonth, s32* pDay, s32* pYear, s32* pHour, s32* pMinute, s32* pSecond,
                 s32* pMillisecond);
// LLRTClock.c: the console's date and time as "M/D/YYYY H:MM AM", into s.
void RTClock_GetDateTimeString(char* s);

// ---- math and random numbers -----------------------------------------------------------------

#define PI    3.14159265f
#define TWOPI 6.28318531f
#define DEG(x) ((x) * (PI / 180.0f))

#define MIN(a, b) ((a) <= (b) ? (a) : (b))
#define MAX(a, b) ((a) <= (b) ? (b) : (a))

void vec4flt_Copy3(const f32* src, f32* dest);
extern f32 __float_max[];               // FLT_MAX

// UMatFlt.c: 4x4 float matrices and four-float vectors. A vector is a row times a matrix, so a
// matrix's row 3 is its translation.
void LLMath_CopyMat44(f32 (*src)[4], f32 (*dest)[4]);
void LLMath_CopyMat34(f32 (*src)[4], f32 (*dest)[4]);   // rows 0-2; row 3 is left as it is
// A rotation from the yaw y (about the y axis), the pitch p (about x) and the roll r (about z),
// radians, into rows 0-2 of M; row 3 is left as it is.
void mat44flt_EulerAngles(f32 y, f32 p, f32 r, f32 (*M)[4]);
// The yaw, pitch and roll of the rotation in rows 0-2 of M, as mat44flt_EulerAngles takes them.
void mat44flt_ExtractEulerAngles(f32 (*M)[4], f32* pYaw, f32* pPitch, f32* pRoll);
void LLMath_Transpose33(f32 (*src)[4], f32 (*dst)[4]);  // the 3x3 part; dst may be src
void LLMath_Transpose44(f32 (*src)[4], f32 (*dst)[4]);  // dst may be src
// The inverse of a rotation-plus-translation matrix (no scale) into invA, which may be A.
void LLMath_InvertNormalized(f32 (*A)[4], f32 (*invA)[4]);
void mat44flt_Invert(f32 (*A)[4], f32 (*invA)[4]);     // any 4x4 inverse (Gauss-Jordan)
// The render context's projections (row vectors, w = -z): Mtx_Perspective for a perspective
// lens, else Mtx_OrthoScale's flat view times Mtx_PerspectiveDepthOverNear.
void Mtx_OrthoScale(f32 (*pDst)[4], f32 fWidth, f32 fHeight);
void Mtx_Perspective(f32 (*pDst)[4], f32 fScale, f32 fScaleX, f32 fScaleY, f32 fNear, f32 fFar);
void Mtx_PerspectiveDepthOverNear(f32 (*pDst)[4], f32 fScaleX, f32 fScaleY, f32 fNear, f32 fFar);
void LLMath_CopyVec(const f32* src, f32* dest);
f32  atan2f(f32 y, f32 x);              // atan2() rounded to a float
f32  fabsf(f32 x);                      // fabs() rounded to a float
void LLMath_IdentifyMat(f32 (*dest)[4]);
void LLMath_Scale(f32 Amul, const f32* A, f32* dest);                  // dest = A x Amul (four floats)
void LLMath_MultiplyVec(const f32* A, const f32* B, f32* dest);        // component by component
void LLMath_AddScale(const f32* A, const f32* B, f32 Bmul, f32* dest); // dest = A + B x Bmul

// UMath.c: the math module's start-up and shut-down, and the float log.
void MF_vInitOnce(void);                // makes a table of log2 (1 + i / 1024), i = 0..1023
void MF_vCloseOnce(void);               // frees it
f32  logf(f32 x);                       // log() rounded to a float

double acos(double x);
double asin(double x);
double atan2(double y, double x);
double log(double x);

// urandom.c: the game's random numbers, three independent streams.
typedef enum eRandomType {
    RANDOM_GAME = 0,            // mostly the shot, the wind, the computer golfers, the game modes, the tour
                                // simulation and the front end; a shot's replay reseeds it with the
                                // seed it kept, so the shot comes out the same
    RANDOM_PRESENTATION = 1,    // mostly cameras, effects, animation and commentary (also the holes
                                // of the "Random 18" course and of a custom round's random hole);
                                // reseeded from the session's seed at every swing
    RANDOM_AUDIO = 2            // only the choice between two sounds of the ball dropping in the cup
} eRandomType;
#define RANDOM_NUM_TYPES  3
#define RANDOM_TABLE_SIZE 20    // the words of a stream's table

extern f32 gVec4Zero[4];                // a zero vector (vec4flt_Zero copies it)

u32  Misc_RandFunc(eRandomType type);   // the next 32-bit number of a stream
void Misc_SetSeedFunc(eRandomType type, s32 seed);
s32  Misc_CreateRandomSeed(void);       // a seed from the clock
void Misc_InitModule(s32 seed);         // seeds every stream with seed
void Misc_CloseModule(void);            // drops the kept normal value (Misc_RandFuncg)
// A normally distributed number (mean 0, deviation 1), by Box-Muller on two Misc_RandFuncf; every
// other call returns the second of the pair it made.
f32  Misc_RandFuncg(eRandomType type);
f32  Misc_RandFuncf(eRandomType type);  // a float in [0, 1)

f32  sqrtf(f32 x);                     // square root (Skeleton.c); x itself when x <= 0
f32  Math_Tan(f32 x);                  // tan, as a float (GoRenderCtx_Gc.c)
f32  Math_Floor(f32 x);                // floor, as a float (GoTerrain.c)
void LLMath_AddScale3(f32* A, f32* B, f32 Bmul, f32* dest);   // dest = A + Bmul x B (x, y, z)
f32  LLMath_DotProduct3(f32* A, f32* B);   // the dot product of x, y, z
double pow(double x, double y);
f32  powf(f32 x, f32 y);                // pow rounded to a float
void LLMath_CrossProduct3W0(f32* A, f32* B, f32* dest);   // dest = the cross product, dest[3] = 0

// MathQuat.c: quaternions, four floats x, y, z, w. A quaternion turns a vector as Quat_RotateVector
// does, the same as the row vector times Quat_QuatToMatrix's matrix; Q1 x Q2 turns by Q1, then Q2.
typedef f32 Quat[4];
void Quat_Slerp(f32* Q1, f32* Q2, f32 fFactor_p);   // from Q1 to Q2 by fFactor_p, written over Q2
void Quat_BuildFromMatrix(f32 (*M)[4], f32* Q);      // the rotation in M's 3x3 part
// The turn by fYaw_p about z, then fPitch_p about y, then fRoll_p about x (radians).
void Quat_EulerAngles(f32 fYaw_p, f32 fPitch_p, f32 fRoll_p, f32* Q);
void Quat_Invert(f32* src, f32* dest);               // the inverse (any length)
void Quat_Multiply(f32* Q1, f32* Q2, f32* Q);        // Q1 x Q2; Q must not be Q1 or Q2
void Quat_Add(f32* Q1, f32* Q2, f32* Q);             // Q1 + Q2
void Quat_RotateVector(f32* Q, f32* src, f32* dest); // src (a vector or a quaternion) turned by Q
void Quat_QuatToMatrix(f32* Q, f32 (*M)[4]);         // the rotation matrix, into rows 0-2 of M
// The turn by the rotation vector v (axis times angle in radians); the identity below 0.001.
void Quat_BuildFromVector(f32* v, f32* Q);
void Quat_BuildFromVectorAndScale(f32* v, f32* Q, f32 scale);   // the same with the angle given
void Legacy_Quat_BuildFromYaw(f32 fYaw_p, f32* Q);       // the turn by fYaw_p about z (x toward y)
void Legacy_Quat_BuildFromPitch(f32 fPitch_p, f32* Q);   // the turn by fPitch_p about y (z toward x)
void Legacy_Quat_BuildFromRoll(f32 fRoll_p, f32* Q);     // the turn by fRoll_p about x (y toward z)
// Q's yaw, pitch and roll (radians; yaw and roll within -pi/2..pi/2): Quat_EulerAngles(-yaw,
// -pitch, -roll) gives Q (or -Q) back when its yaw and roll lie in that range.
void Quat_ExtractEulerAngles(f32* Q, f32* fYaw_p, f32* fPitch_p, f32* fRoll_p);
f32  sinf(f32 x);                    // sin() rounded to a float
f32  acosf(f32 x);                   // acos() rounded to a float
f32  cosf(f32 x);                    // cos() rounded to a float
f32  asinf(f32 x);                   // asin() rounded to a float
double Math_Sqrt(double x);          // square root; NaN for a negative x or +infinity
void Quat_IdentifyForMul(f32* Q);    // the identity, (0, 0, 0, 1)
f32  LLMath_LengthSquared3(const f32* A);   // A's squared length (x, y, z), at most FLT_MAX

// LLMath_Gc.c: paired-single vectors and matrices. A vector is a row times a matrix, so a
// matrix's row 3 is its translation; a name ending in 3 uses only x, y and z and leaves the output's
// w as it was. The output may be the source. LLMath_mat44fltMultiply, the full four-float vector
// times a matrix, is in unsorted/cull.h beside Vec4.
void LLMath_mat44fltMultiply33(f32 (*M)[4], f32* A, f32* dest);   // a direction through a matrix
// Each of nb (at least 1) rows of Alist through M into Blist: Blist = Alist x M (33: the 3x3s only).
void LLMath_mat44fltMultiplyList(f32 (*M)[4], f32 (*Alist)[4], f32 (*Blist)[4], int nb);
void LLMath_mat44fltMultiplyList33(f32 (*M)[4], f32 (*Alist)[4], f32 (*Blist)[4], int nb);
// A scaled to length 1 into dest; one with squared length at most 2^-30 is copied as it is. The
// ReturnLength forms also return A's length (0 for a copied one).
void LLMath_Normalize(f32* A, f32* dest);
void LLMath_Normalize3(f32* A, f32* dest);
f32  LLMath_NormalizeReturnLength(f32* A, f32* dest);
f32  LLMath_NormalizeReturnLength3(f32* A, f32* dest);
f32  LLMath_SquareDistanceBetween3(f32* A, f32* B);   // squared distance between two points
f32  LLMath_DistanceBetween3(f32* A, f32* B);         // distance between two points

// ---- textures --------------------------------------------------------------------------------

#define TX_TEXTURE_MAX_MIPS 4

// One level of a texture (12 bytes).
typedef struct TX_STextureGroupMipmap {
    u32  uPixels;               // 0x0  where its pixels start in the bank's pPixels
    s16  nQuadWords;            // 0x4  its size in 16-byte blocks
    u8   unk6[0x8 - 0x6];
    s16  nUnreadVRAMAddress;    // 0x8  setting a bank up adds its nVRAMOffset to it; nothing reads it
    u8   unkA[0xC - 0xA];
} TX_STextureGroupMipmap;

// A texture in a bank (0x50 bytes; the bank's pTextures is an array of them). Only what the game code reads.
typedef struct TX_STextureGroupTexture {
    u64  uName;                 // 0x00  its name, packed (FEtm_PackName; TX_uiFindTextureIndexFromID
                                //       finds a texture by it)
    TX_STextureGroupMipmap aMips[TX_TEXTURE_MAX_MIPS]; // 0x08  its levels
    u16  nWidth;                // 0x38  (GXInitTexObj in TX_spParseTextureGroupFromStream)
    u16  nHeight;               // 0x3A
    s16  nPalette;              // 0x3C  its row in the bank's pPalettes, -1 when it has no palette
    u16  nGXObj;                // 0x3E  its row in the bank's pGXObjs and pGXTluts
    s8   nFormat;               // 0x40  its pixel format (GX_TF_*)
    s8   nMips;                 // 0x41  how many levels it has
    u8   unk42[0x46 - 0x42];
    s8   uWrapFlags;            // 0x46  TX_TEXTURE_CLAMP_*
    u8   uFlags;                // 0x47  TX_TEXTURE_*
    u8   unk48[0x50 - 0x48];
} TX_STextureGroupTexture;
LAYOUT_ASSERT(TX_STextureGroupTexture, 0x50);

// TX_STextureGroupTexture.uWrapFlags: a direction whose bit is clear repeats.
#define TX_TEXTURE_CLAMP_S 1
#define TX_TEXTURE_CLAMP_T 2
// TX_STextureGroupTexture.uFlags.
#define TX_TEXTURE_PAIRED  0x01   // the next texture goes with it (char.c Character_LoadTextures)
#define TX_TEXTURE_SWAPPED 0x40   // byte-swapped already (char.c Character_SwapTexEntries)

// A palette of a bank (12 bytes).
typedef struct TX_STextureGroupCLUT {
    u32  uColors;               // 0x0  where its colors start in the bank's pColors
    u8   unk4[0x6 - 0x4];
    s16  nUnreadVRAMAddress;    // 0x6  TX_spParseTextureGroupFromStream adds the bank's nVRAMOffset to
                                //      it; nothing reads it
    s16  nEntries;              // 0x8  (GXInitTlutObj)
    s16  nFormat;               // 0xA  (GXInitTlutObj)
} TX_STextureGroupCLUT;
LAYOUT_ASSERT(TX_STextureGroupCLUT, 0xC);

// What a texture bank's data in a stream file starts with (8 bytes); nothing reads it.
typedef struct TX_STextureGroupFileDesc {
    u32  uUnreadTag;            // 0x0  'TXG '
    u32  uUnreadVersion;        // 0x4
} TX_STextureGroupFileDesc;

// The header of a chunk of that data, followed by the chunk's nSize bytes
// (TX_spParseTextureGroupFromStream steps from one to the next).
typedef struct TX_SFileChukHeader {
    u32  uUnreadTag;            // 0x0  'HEAD', 'TXHE', 'CLHE', 'TXDA'...
    s32  nSize;                 // 0x4
} TX_SFileChukHeader;

// A row of a bank's pGXObjs (0x40 bytes): a texture's GX texture object, loaded with GXLoadTexObj
// (TX_vSetupTexture); a TX_TEXTURE_PAIRED texture uses the next row too.
typedef struct TX_STextureGroupTextureExtra {
    GXTexObj tex;               // 0x00
    u8   unk20[0x40 - 0x20];
} TX_STextureGroupTextureExtra;
LAYOUT_ASSERT(TX_STextureGroupTextureExtra, 0x40);

// A row of a bank's pGXTluts (0x18 bytes): a texture's GX palette object, loaded with GXLoadTlut when
// its nPalette is not -1 (TX_vSetupTexture).
typedef struct TX_STextureGroupCLUTExtra {
    GXTlutObj tlut;             // 0x00
    u8   unkC[0x18 - 0xC];
} TX_STextureGroupCLUTExtra;
LAYOUT_ASSERT(TX_STextureGroupCLUTExtra, 0x18);

// A TX_STextureGroup's first 8 bytes, which its data in a stream file has too
// (TX_spParseTextureGroupFromStream).
typedef struct TX_STextureGroupHeader {
    u8   unk0[2];
    s16  nTextures;             // 0x2  TX_STextureGroup.nTextures
    s16  nPalettes;             // 0x4  TX_STextureGroup.nPalettes
    u8   unk6[2];
} TX_STextureGroupHeader;
LAYOUT_ASSERT(TX_STextureGroupHeader, 0x8);

// A loaded texture bank (0x30 bytes, followed by its tables).
typedef struct TX_STextureGroup {
    s16  nUnreadNumBlocks;      // 0x00  a dynamic texture group's buffer size in 256-byte blocks
                                //       (DynTex_Create)
    s16  nTextures;             // 0x02  how many textures pTextures holds
    s16  nPalettes;             // 0x04  how many rows pPalettes holds
    u8   unk6;
    s8   nUnread;               // 0x07  DynTex_Create's last argument; nothing reads it
    TX_STextureGroupTexture* pTextures;     // 0x08  its textures
    TX_STextureGroupCLUT* pPalettes;        // 0x0C  its palettes
    TX_STextureGroupTextureExtra* pGXObjs;  // 0x10  the textures' GX objects, by a texture's nGXObj
    TX_STextureGroupCLUTExtra* pGXTluts;    // 0x14  the textures' GX palette objects, by nGXObj
    u8*  pPixels;               // 0x18  the pixel data
    s32  nUnreadPixelSize;      // 0x1C  the size of the pixel data, when the bank has its own copy; not read
    u8*  pColors;               // 0x20  the palette data
    s32  nColorsSize;           // 0x24  the size of all its palettes' colors, one palette or more
                                //       (FE_LogoDesign copies this much)
    int  nVRAMOffset;           // 0x28  the load argument; added to every level's and palette's
                                //       nUnreadVRAMAddress
    u8   bUnread;               // 0x2C  set to 0 on load; not read
    u8   bNoFree;               // 0x2D  1: pPixels and pColors are not freed with the bank
                                //       (TX_VRAMOFFSET_NO_FREE)
    u8   unk2E[2];
} TX_STextureGroup;
LAYOUT_ASSERT(TX_STextureGroup, 0x30);

struct DynObjDef;
// ObjCounter.c: a counter keeps how many course objects made from an actor are live.
typedef struct ObjCounterState {
    u8   unk0[0x10];
    u32  nUnread;               // 0x10  set to 0 when OBJCOUNTER_MSG_SET_ON clears OBJCOUNTER_OFF
    s16  nMaxLive;              // 0x14  OBJCOUNTER_MSG_COUNT_UP does nothing once nLive reaches it
    s16  uFlags;                // 0x16  OBJCOUNTER_OFF and two 4-bit counts
    s16  bCountUpAllowed;       // 0x18  0: OBJCOUNTER_MSG_COUNT_UP does nothing
    s16  nLive;                 // 0x1A  one fewer as an object goes (ObjCounter_UncountObject)
    u8   unk1C[0x2C - 0x1C];
    struct DynObjDef* pDef;     // 0x2C  its actor, and the group it answers to
} ObjCounterState;

// ObjCounterState.uFlags.
#define OBJCOUNTER_OFF          0x0001
#define OBJCOUNTER_COUNT1_MASK  0x0F00
#define OBJCOUNTER_COUNT1_SHIFT 8
#define OBJCOUNTER_COUNT2_MASK  0xF000
#define OBJCOUNTER_COUNT2_SHIFT 12

typedef struct ObjCounter {
    u8   unk0[4];
    ObjCounterState* pState;    // 0x04
} ObjCounter;

typedef struct ObjCounterList {
    s32  nCounters;             // 0x00  followed by nCounters ObjCounter pointers
} ObjCounterList;
extern ObjCounterList* gpObjCounterList;    // nothing sets it

// The messages a script sends to a counter (ObjCounter_SendMessageToActor), with a value.
typedef enum ObjCounterMessage {
    OBJCOUNTER_MSG_SET_ON = 0x46,   // 0 sets OBJCOUNTER_OFF, any other value clears it
    OBJCOUNTER_MSG_COUNT_UP = 0x47  // 0 adds one to the second count, any other value to the first
} ObjCounterMessage;

struct DynObj;
void ObjCounter_UncountObject(struct DynObj* pObj);
void ObjCounter_SendMessageToActor(int nActorId, int nMessage, int nValue);
void ObjCounter_SendMessageToGroup(int nGroup, int nMessage, int nValue);

// RPN.c: the script interpreter's stack, a flag that stops every script, and the tables its opcodes
// work on. Nothing sets the flag or the tables' pointers.
#define RPN_STACK_SIZE        8
#define RPN_LOOKUP_TABLE_SIZE 32
#define RPN_FIRST_POINTER_VAR 7     // the variables from here on are pointers to ints
extern int gRPNStack[RPN_STACK_SIZE];
extern u8 gbRPNDisabled;
extern int* gpRPNVars;
extern int* gpRPNLookupTable;
extern int* gpRPNVarsTimes5;        // each five times its value
extern int* gpRPNExtraVars;

// A script's opcodes. From RPN_OP_NOT on one takes the top value off the stack, from RPN_OP_SET_VAR on
// also the second, and from RPN_OP_POST_PAIR_TO_ACTOR on also the third. One said to push a value puts it
// on the stack; one that jumps adds the next byte to its place.
typedef enum RPNOpcode {
    RPN_OP_END = 0,                     // the script ends
    RPN_OP_PUSH_NEGATIVE = 1,           // push -1 - the next byte
    RPN_OP_PUSH_BYTE = 2,               // push 0x80 + the next byte
    RPN_OP_PUSH_SHORT = 3,              // push the next two bytes, signed
    RPN_OP_PUSH_LONG = 4,               // push the next four bytes
    RPN_OP_PUSH_ARGUMENT = 5,           // push the script's argument
    RPN_OP_JUMP = 8,                    // jump
    RPN_OP_NOT = 9,                     // push whether the top is 0
    RPN_OP_KEEP1 = 10,                  // push the top back
    RPN_OP_RANDOM = 11,                 // top below 0: push a random number from 0 to -top - 1; else
                                        // push entry top (modulo the size) of gpRPNLookupTable
    RPN_OP_KEEP2 = 14,                  // } push the top back
    RPN_OP_KEEP3 = 15,                  // }
    RPN_OP_GET_VAR = 16,                // push the variable the top gives
    RPN_OP_GET_POINTED = 17,            // push what the pointer it gives points at
    RPN_OP_GET_VAR_TIMES5 = 18,
    RPN_OP_GET_EXTRA_VAR = 19,
    RPN_OP_JUMP_IF_ZERO = 20,           // jump if the top is 0
    RPN_OP_INCREMENT_VAR = 21,          // } add 1 to the variable the top gives (or to the pointer
    RPN_OP_INCREMENT_POINTER = 22,      // } itself); push the top back
    RPN_OP_INCREMENT_VAR_TIMES5 = 23,   // }
    RPN_OP_INCREMENT_EXTRA_VAR = 24,    // }
    RPN_OP_DECREMENT_VAR = 25,          // } take 1 from it; push the top back
    RPN_OP_DECREMENT_POINTER = 26,      // }
    RPN_OP_DECREMENT_VAR_TIMES5 = 27,   // }
    RPN_OP_DECREMENT_EXTRA_VAR = 28,    // }
    RPN_OP_SET_VAR = 29,                // } set the variable the top gives (or what the pointer points
    RPN_OP_SET_POINTED = 30,            // } at) to the second
    RPN_OP_SET_VAR_TIMES5 = 31,         // }
    RPN_OP_SET_EXTRA_VAR = 32,          // }
    RPN_OP_EQUAL = 33,                  // } push whether the second compares so with the top
    RPN_OP_NOT_EQUAL = 34,              // }
    RPN_OP_GREATER = 35,                // }
    RPN_OP_GREATER_EQUAL = 36,          // }
    RPN_OP_LESS = 37,                   // }
    RPN_OP_LESS_EQUAL = 38,             // }
    RPN_OP_ADD = 39,                    // push second + top
    RPN_OP_SUBTRACT = 40,               // push second - top
    RPN_OP_MULTIPLY = 41,               // push second * top
    RPN_OP_DIVIDE = 42,                 // push second / top
    RPN_OP_MODULO = 43,                 // push second % top, or second & -top for a top of 0 or less
    RPN_OP_AND = 44,                    // push whether both are not 0
    RPN_OP_OR = 45,                     // push whether either is not 0
    RPN_OP_RETURN_IF_ZERO = 46,         // the second is 0: end the script with the top as its answer
    RPN_OP_GET_OBJECT_VALUE = 47,       // push value top (DynObjValue) of the script's own object when the
                                        // second is 0, of the first object made from actor second when it
                                        // is above 0
    RPN_OP_ADD_TO_VAR = 48,             // } add the second to the variable the top gives (or to the
    RPN_OP_ADD_TO_POINTER = 49,         // } pointer itself); push the top back
    RPN_OP_ADD_TO_VAR_TIMES5 = 50,      // }
    RPN_OP_ADD_TO_EXTRA_VAR = 51,       // }
    RPN_OP_SUBTRACT_FROM_VAR = 52,      // } take the second from it; push the top back
    RPN_OP_SUBTRACT_FROM_POINTER = 53,  // }
    RPN_OP_SUBTRACT_FROM_VAR_TIMES5 = 54,   // }
    RPN_OP_SUBTRACT_FROM_EXTRA_VAR = 55,    // }
    RPN_OP_POST_PAIR_TO_ACTOR = 56,     // } post the pair second, top to the objects made from actor
    RPN_OP_POST_PAIR_TO_GROUP = 57,     // } third (0: the script's own object's actor), of group third,
    RPN_OP_POST_PAIR_TO_KEY = 58,       // } with key third
    RPN_OP_SEND_COUNTER_MESSAGE = 60,       // } send message second with value top to the counter for
    RPN_OP_SEND_COUNTER_GROUP_MESSAGE = 61, // } actor third, or to group third's counters
    RPN_OP_PUSH_LOW_BITS = 0x80         // a bit: push the opcode's other seven bits
} RPNOpcode;

// Runs a byte-code script and returns the value left on top of the stack (1 for an empty script).
// nFirstValue, when not negative, starts on the stack; pObj is the object the script belongs to (NULL
// for a stream object's scripts).
int  RPN_RunScript(u8* pCode, int nArgument, int nFirstValue, struct DynObj* pObj);

// LLTexGrp.c: find a loaded texture by its packed name: its bank and entry (both NULL if none).
int  TG_iFindTextureGroupAndTexture(u64 uiTextureID_p, TX_STextureGroup** sppTextureGroup_p,
                                    TX_STextureGroupTexture** sppTextureGroupTexture_p);
// LLTexGrp.c: a bank's texture by its index.
TX_STextureGroupTexture* TX_spGetTextureGroupTextureFromIndex(TX_STextureGroup* spTextureGroup_p,
                                                              int uiTextureIndex_p);
// LLTex.c: makes a texture bank from a stream object's data, in spTextureGroupSrc or, when it is NULL, a
// new block. iVRAMOffset_p is added to addresses nothing reads, or is one of the two below.
#define TX_VRAMOFFSET_NO_FREE  (-1)     // the bank's pixels and colors are not freed with it; no caller
                                        // passes this
#define TX_VRAMOFFSET_IN_PLACE (-2)     // the bank points at the pixels and colors in the object's data
                                        // instead of copying them, and can't be drawn with
TX_STextureGroup* TX_spDownloadData(struct TStreamData* spStreamData_p, TX_STextureGroup* spTextureGroupSrc,
                                    int iVRAMOffset_p);
#define TX_ONE_PALETTE_SIZE 0x200       // 256 colors of two bytes
void TX_vFreeTextureDataInTextureGroup(TX_STextureGroup* spTextureGroup_p);
#define TX_NO_TEXTURE_INDEX 0x80000000
u32  TX_uiFindTextureIndexFromID(TX_STextureGroup* spTextureGroup_p, u64 uiTextureID_p);
void TX_vSetupTexture(TX_STextureGroup* spTextureGroup, TX_STextureGroupTexture* spTextureGroupTexture);
void TX_vInitModule(void);
void TX_vCloseModule(void);
void TX_vFreeTextureGroup(TX_STextureGroup* spTextureGroup_p);
void TX_vInitEmptyDataTextureGroup(TX_STextureGroup* spTextureGroup_p,
                                   TX_STextureGroupTexture* spTextureDesc_p, TX_STextureGroupCLUT* pPalettes,
                                   TX_STextureGroupTextureExtra* spTextureExtraInfo_p,
                                   TX_STextureGroupCLUTExtra* pGXTluts, int iNumTextures, int nNumPalettes);
void TX_OnMaterialsSetUp_Empty(TX_STextureGroup* spTextureGroup_p);

// FETextureMgr.c: the front end's texture banks, one per 'txf2' stream object, each in the slot of
// its object's id (modulo 100000) and found by a texture's name; the loading bar's 'txf2' object;
// the loading screen's picture, from the 'load' object.
#define FETM_NUM_BANKS 200
#define FETM_LOADING_BAR_ID 10000               // the 'txf2' object kept for the loading bar
#define FETM_LOADING_BAR_DATA_SIZE 0x8000       // how much of its data is kept
#define FETM_LOAD_SCREEN_DATA_SIZE 147700       // the loading screen's data buffer
extern TX_STextureGroup* gFEtmBanks[FETM_NUM_BANKS];
void FEtm_InitFETextureMgr(void);
void FEtm_CloseFETextureMgr(void);
void FEtm_AllocBuffers(void);
void FEtm_vRegisterStreamClients(void);
void FEtm_vUnregisterStreamClients(void);
void FEtm_StreamLoadScreen(void);
u8   FEtm_GetTexturePixels(char* pName, u8** ppPixels);
int  FEtm_FindTexture(char* pName, TX_STextureGroup** ppBank, TX_STextureGroupTexture** ppTex);
u64  FEtm_PackName(char* pName);

// What FETextureMgr.c keeps of the 'load' stream object: the size of its data, which is copied into
// gpFEtmLoadScreenData (uiProcessPolygon.c decodes the picture from the two).
typedef struct LoadObjInfo {
    u8   unk0[0x1C];
    u32  uSize;                 // 0x1C  the data's size
    u8   unk20[4];
} LoadObjInfo;
LAYOUT_ASSERT(LoadObjInfo, 0x24);
extern LoadObjInfo gFEtmLoadScreenInfo;
extern u8* gpFEtmLoadScreenData;
extern struct TStreamData* gpFEtmLoadingBarObject;

// LLTex.c: points at the flag RenderState_SetConstantAlphaActive sets. Stages set up while it is set
// take a draw's alpha from the constant color, not from its vertices.
extern u8* gpConstantAlphaActive;
void RenderState_SetConstantAlphaActive(u8 bActive);    // LLDisSt_Gc.c

// The texture group manager (LLTexGrp.c): a list of the loaded texture banks, those of 'txf ' stream
// objects and those other files add. A bank's class says what it is freed with.
typedef enum TG_ETextureGroupClass {
    TG_CLASS_DEFAULT,           // everything outside a hole's streaming
    TG_CLASS_HOLE               // what streams in for a hole (HoleLoader_vLoadQueuedHole)
} TG_ETextureGroupClass;

typedef struct TG_STextureGroupDesc {
    TX_STextureGroup* pBank;    // 0x0  NULL: a free slot
    TG_ETextureGroupClass nClass;   // 0x4  the manager's nCurrentClass when the bank came in
                                //      (TG_vFreeClassTextureGroups frees by it)
    int  nReferenceID;          // 0x8  the manager's nCurrentReferenceID when the bank came in
} TG_STextureGroupDesc;
LAYOUT_ASSERT(TG_STextureGroupDesc, 0xC);

// How to load a 'txf ' object by its associated check ref (its id modulo 100000), for check refs from
// TG_FIRST_ASSOC_CHK_REF up. Nothing makes a table of these.
#define TG_FIRST_ASSOC_CHK_REF 20000
typedef struct TG_SAssocChkRefTableEntry {
    u8   bSkip;                 // 0x00  set: the object's bank is not loaded
    u8   unk1[3];
    u32  uAssocChkRef;          // 0x04  the check ref it is for
    int  nReferenceID;          // 0x08  goes to the slot's nReferenceID
    int  nVRAMOffset;           // 0x0C  passed on to TX_spDownloadData
    int  nUnreadSlot;           // 0x10  the slot the bank went into
    u8   bUsed;                 // 0x14  set once an object took it
    u8   unk15[3];
} TG_SAssocChkRefTableEntry;
LAYOUT_ASSERT(TG_SAssocChkRefTableEntry, 0x18);

typedef struct TG_STextureGroupManager {
    TG_STextureGroupDesc* pSlots;           // 0x00
    int  nNumSlots;             // 0x04
    TG_ETextureGroupClass nCurrentClass;    // 0x08  given to each new slot
    u8   bUseAssocChkRefTable;  // 0x0C  set: objects are loaded as pAssocChkRefTable says; only ever 0
    u8   unkD[3];
    int  nCurrentReferenceID;   // 0x10  given to each new slot
    u8   bUseReferenceIDs;      // 0x14  set: TG_iFindTextureGroupAndTexture only looks in slots whose
                                //       nReferenceID is nCurrentReferenceID
    u8   unk15[3];
    int  nNumAssocChkRefTableEntries;               // 0x18
    TG_SAssocChkRefTableEntry* pAssocChkRefTable;   // 0x1C
} TG_STextureGroupManager;
LAYOUT_ASSERT(TG_STextureGroupManager, 0x20);

// Puts a bank made elsewhere in a free slot; returns the slot.
int  TG_iAddTextureGroup(TX_STextureGroup* spTextureGroup_p);
// Makes a stream object's data into a bank in a slot; returns the slot.
int  TG_iAddTextureGroupFromStreamData(struct TStreamData* xpStreamData_p, TX_STextureGroup* pTextureGroupSrc,
                                       int iVRAMOffset_p);
TX_STextureGroup* TG_spGetTextureGroup(int iTextureGroupDesc_p); // the bank in a slot
void TG_vRemoveTextureGroupID(int iTextureGroupDesc_p);     // empties a slot, the bank not freed
void TG_vFreeTextureGroupID(int iTextureGroupDesc_p);       // frees a slot's bank and empties the slot

// ---- disc reads (LLFileIO_Gc.c) ------------------------------------------------------------------

// The SDK's open disc file (0x3C bytes).
typedef struct DVDFileInfo {
    u8    unk0[0x18];
    void* pAddr;                // 0x18  the running read's buffer
    u8    unk1C[0x34 - 0x1C];
    u32   uLength;              // 0x34  the file's size in bytes
    void* pCallback;            // 0x38
} DVDFileInfo;
typedef void (*DVDCallback)(s32 nResult, DVDFileInfo* pInfo);
s32 DVDReadAsyncPrio(DVDFileInfo* pInfo, void* pBuf, s32 nLen, s32 nOffset, DVDCallback pCallback,
                     s32 nPrio);
void DVDInit(void);
s32 DVDConvertPathToEntrynum(const char* pPath);
int DVDFastOpen(s32 nEntry, DVDFileInfo* pInfo);
int DVDClose(DVDFileInfo* pInfo);

#define FILE_NUM_FILES      32      // files open at once (a handle is a slot of gDiscFiles)
#define FILE_NUM_REQUESTS   8       // reads that can wait at each priority
#define FILE_PATH_SIZE      0x80    // a path in the disc's form, its terminator included
#define DVD_SECTOR_SIZE     0x800   // the disc is read in whole sectors

// A read's priority: the reader takes the first read queued at the lowest number that has one.
#define FILE_PRIORITY_HIGH  0       // the sound streams' reads (File_ReadAsyncEx)
#define FILE_PRIORITY_LOW   1       // every File_ReadAsync
#define FILE_NUM_PRIORITIES 2

// What File_ReadAsync calls from the reader thread when a read is done: the length it asked for,
// and 0.
typedef void (*CallbackPtr)(int nBytes, int nError);
// What File_ReadAsyncEx takes: a CallbackPtr when legacy is set, else a
// void (*)(void* destAdr, int nBytes, u32 user, u8 uid) cast to this type.
typedef void (*CallbackPtrEx)(int nBytes, int nError);

// An open file, one per handle.
typedef struct DiscFile {
    DVDFileInfo info;           // 0x00
    s32  nEntry;                // 0x3C  its disc entry number; -1: a free slot
    s32  nOpens;                // 0x40  how many opens it has (File_Close closes it at 0)
    char szPath[FILE_PATH_SIZE];    // 0x44  its path in the disc's form (File_FormatFilename)
} DiscFile;
LAYOUT_ASSERT(DiscFile, 0xC4);

// A read: on its priority's free list (FileReqPool), or in its priority's queue (FileQueue) from
// File_ReadAsyncEx until the reader has finished it.
typedef struct FileReq {
    struct FileReq* pNext;      // 0x00
    struct FileReq* pPrev;      // 0x04
    s32   nFile;                // 0x08  the handle to read from
    void* pBuf;                 // 0x0C  where the bytes go
    s32   nLen;                 // 0x10  how many bytes to read
    s32   nOffset;              // 0x14  where in the file they start
    CallbackPtrEx pfnDone;      // 0x18  called when the read is done; NULL: nothing is
    u32   uUser;                // 0x1C  } handed back to pfnDone when bLegacy is 0
    u8    nUid;                 // 0x20  }
    u8    bLegacy;              // 0x21  pfnDone is a CallbackPtr
    u8    unk22[2];
} FileReq;
LAYOUT_ASSERT(FileReq, 0x24);

// A priority's queued reads, oldest first: a ring through the FileReqs with the queue itself as
// its end.
typedef struct FileQueue {
    FileReq* pNext;             // 0x00
    FileReq* pPrev;             // 0x04
    s32   nCount;               // 0x08  the reads queued, the one the reader is running included
} FileQueue;
LAYOUT_ASSERT(FileQueue, 0xC);

// A priority's free FileReqs: a ring like FileQueue's, and the requests themselves.
typedef struct FileReqPool {
    FileReq* pNext;             // 0x00
    FileReq* pPrev;             // 0x04
    FileReq  aReq[FILE_NUM_REQUESTS];   // 0x08
} FileReqPool;
LAYOUT_ASSERT(FileReqPool, 0x128);

// Sets the file reads up at start-up: the drive, no files open, the queues, the reader thread, and
// the sound engine's locks (AudLock_Init), one of which the reads share. Returns 0.
int  File_InitOnce(void);
void File_CloseOnce(void);              // empty: nothing is shut down
// Opens a file by its path: its handle, or -1 when no slot is free (even when the file is already
// open). A file already open gets one more open on its handle. Waits for the disc.
int  File_Open(const char* filename);
// One open fewer; at none the disc file is closed and its handle freed. Returns 0.
int  File_Close(int fileID);
// Queues a read of bytesToRead bytes at offsetFromStart into destAdr at FILE_PRIORITY_LOW without
// waiting for it. Returns 0, even when no request was free and the read was dropped.
int  File_ReadAsync(int fileID, void* destAdr, u32 bytesToRead, u32 offsetFromStart,
                    CallbackPtr callbackFuncPtr);
// The same read at a priority. When it is done, the reader calls callbackFuncPtr(bytesToRead, 0)
// if legacy is set, else callbackFuncPtr(destAdr, bytesToRead, user, uid).
int  File_ReadAsyncEx(int fileID, void* destAdr, u32 bytesToRead, u32 offsetFromStart,
                      CallbackPtrEx callbackFuncPtr, u8 priority, u32 user, u8 uid, u8 legacy);
u32  File_GetLength(int fileID);        // the file's size in bytes
// Reads a whole file into a new block aligned to align, waiting (and retrying) until the disc gives
// it; its size goes to *fileLength unless that is NULL. NULL if no memory is free.
void* File_ReadFileToHeap(const char* filename, u32* fileLength, int align);

// ---- the renderer ----------------------------------------------------------------------------

// The screen, in pixels.
#define SCREEN_WIDTH  512
#define SCREEN_HEIGHT 448

// LLDisp_Gc.c: reset the console (OSResetSystem's arguments) unless a memory card is busy.
void Displ_ResetConsole(u8 bOnRelease, s32 nReset, s32 nResetCode, u8 bForceMenu);
void Displ_FrameStart(void);            // LLDisp_Gc.c: start a frame, viewport on the whole frame
void Displ_FrameEnd(void);              // LLDisp_Gc.c: end the frame, copy it to the image buffer
void Displ_WaitFrameEmpty(void);        // LLDisp_Gc.c: empty; wait loops and frames outside the main
                                        //       loop call it
void Displ_EndFrameEmpty(void);         // LLDisp_Gc.c: empty; called after each main-loop frame
void DL_vWaitForEndOfDrawing(void);     // LLObj_Gc.c: wait until the GPU reaches the last break point
void LLObj_InitModule(void);            // LLObj_Gc.c: set GX's vertex formats for the meshes
void LLObj_CloseModule_Empty(void);     // LLObj_Gc.c
void LLObj_StartFrame_Empty(void);      // LLObj_Gc.c
void LLObj_EndFrame_Empty(void);        // LLObj_Gc.c
extern struct GXFifoObj* gpGXFifo; // LLDisp_Gc.c: the command FIFO (GXInit's)
extern u32 gGXFifoPeak;                 // LLDisp_Gc.c: the most the FIFO has held (GxUtil_UpdateFifoPeak)
extern void* gDispImageBuffers[2];      // LLDisp_Gc.c: the image buffer, in both slots (DepthField.c
                                        //       and FEgolferanim.c make textures of it)
extern s32* gpInterruptsOffDepth;      // the interrupts-off depth that LLDisp_Gc.c's
                                        //       Displ_DisableInterrupts and Displ_RestoreInterrupts
                                        //       count (Main.c's start-up clears it)
void Displ_RestoreInterrupts(void);     // LLDisp_Gc.c: leave one level; interrupts back on at the last
void Displ_DisableInterrupts(void);     // LLDisp_Gc.c: interrupts off, counting the levels
s32  Displ_OpenOnce(void);              // LLDisp_Gc.c: start the display; returns 0
s32  Displ_CloseOnce(void);             // LLDisp_Gc.c: does nothing; returns 0
void Displ_WaitForBreakPoint(void);     // LLDisp_Gc.c: wait until the GPU has drawn the last frame ended
u8   Displ_IsBetweenFrameStartAndEnd(void);     // LLDisp_Gc.c: a frame is started and not yet ended
s32  Displ_GetDepthBits(void);          // LLDisp_Gc.c: the depth buffer's bits per pixel
void Displ_StopDiscAndAudio(void);      // LLDisp_Gc.c: for a reset
u8   Displ_IsDiscAndAudioStopped(void); // LLDisp_Gc.c

// LLDisp_Gc.c's frame sync (gDispSync): the FIFO break point the GPU is stopped at, so the CPU knows
// when a frame's commands have been drawn.
#define DISPSYNC_NUM_BREAK_POINTS 3
typedef struct DispSync {
    void* apBreakPoints[DISPSYNC_NUM_BREAK_POINTS];     // 0x00  a ring of FIFO write pointers, for
                                //       break points to come; nothing adds to it
    s8   nNextBreakPoint;       // 0x0C  the next one to enable (0..2)
    s8   nUnread;               // 0x0D  set to 0 with the ring; not read
    s8   nPendingBreakPoints;   // 0x0E  how many are queued; only ever 0
    s8   bBusy;                 // 0x0F  set while the GPU runs to a break point (Displ_WaitForBreakPoint
                                //       waits on it)
    u8   nImageBuffer;          // 0x10  the gDispImageBuffers buffer the frame is copied to; only ever 0
    s8   nFramesDrawn;          // 0x11  counted up at each retrace with a break point hit; only
                                //       the unused jittered viewport reads it
    s8   nFramesStarted;        // 0x12  jittered viewports set; stays 0, as no mode uses them
    s8   bBreakPointHit;        // 0x13  the GPU reached the break point; cleared at the next retrace
} DispSync;
LAYOUT_ASSERT(DispSync, 0x14);

// The compare functions of the depth and alpha tests: GX's own values, handed to it unchanged.
typedef enum DS_ECompareFunctions {
    DS_COMPARE_NEVER,
    DS_COMPARE_LESS,
    DS_COMPARE_EQUAL,
    DS_COMPARE_LEQUAL,
    DS_COMPARE_GREATER,
    DS_COMPARE_NEQUAL,
    DS_COMPARE_GEQUAL,
    DS_COMPARE_ALWAYS           // for the depth test: the test is turned off
} DS_ECompareFunctions;

// RenderState.uChanged: the groups a setter changed, for RenderState_Apply to hand to GX.
typedef enum DS_FChangeFlag {
    DS_CHANGED_ZBUFFER_MODE = 0x1,      // eDepthCompare (DS_vSetZBufferMode)
    DS_CHANGED_ZBUFFER_UPDATE = 0x2,    // bDepthWrite (DS_vEnableZBufferUpdate)
    DS_CHANGED_ALPHA_TEST_MODE = 0x4,   // eAlphaCompare, nAlphaRef, bAlphaTest (DS_vSetAlphaTestMode)
    DS_CHANGED_FOG = 0x8,               // the fog's type, distances and color
    DS_CHANGED_BLEND = 0x10,            // nBlendSrc, nBlendDst
    DS_CHANGED_DRAW_FLAGS = 0x20,       // uDrawFlags
    DS_CHANGED_CONSTANT_ALPHA = 0x80,   // nConstantAlpha, bConstantAlpha
    DS_CHANGED_MATRICES = 0x100,        // mView, mProjection
    DS_CHANGED_SCISSOR = 0x200,         // nScissorLeft..nScissorBottom
    DS_CHANGED_CLIP_MODE = 0x400,       // nClipMode
    DS_CHANGED_VIEWPORT = 0x800,        // fViewportLeft..fViewportFar
    DS_CHANGED_SURFACE = 0x1000         // nSurface..nSurfacePixelFormat
} DS_FChangeFlag;

// RenderState.uDrawFlags: how the next draws use the pixels they cover.
#define DS_DRAW_TEXTURED 0x10
#define DS_DRAW_FOG      0x20
#define DS_DRAW_BLENDED  0x40

// RenderState.uFlags: where the next draw's texture comes from.
#define DS_TEXTURE_BANK    0x1          // pTexBank, pTexEntry
#define DS_TEXTURE_SINGLE  0x2          // pTexture
#define DS_TEXTURE_PICTURE 0x4          // pPicture

// RenderState.uSurfaceWrites: what drawing writes to the surface.
#define DS_WRITE_ALL     0x1
#define DS_WRITE_NOTHING 0x2
#define DS_WRITE_ALPHA   0x4            // alpha only
#define DS_WRITE_COLOR   0x8            // color only

// The renderer's state (gRenderState, 0x118 bytes): only what the game code writes. Most
// setters (the DS_v... and RenderState_Set... functions) write one group of fields and set that
// group's bit in uChanged, and the texture setters set a DS_TEXTURE_* bit in uFlags instead;
// RenderState_Apply hands the changed groups and the texture to GX. The starting values are
// DS_vInitModule's. Enumerated values are GX's (gx.h).
typedef struct RenderState {
    DS_ECompareFunctions eDepthCompare;   // 0x000  the depth test; DS_COMPARE_LEQUAL at reset
    u8   bDepthWrite;           // 0x004  depth-buffer writes on; 1 at reset
    u8   unk5[0x8 - 0x5];
    DS_ECompareFunctions eAlphaCompare;   // 0x008  } the alpha test: compare function, reference
    u8   nAlphaRef;             // 0x00C  } 0..255, on; DS_COMPARE_GEQUAL, 100 and 0 (off) at
    u8   bAlphaTest;            // 0x00D  } reset
    u8   unkE[0x10 - 0xE];
    s32  nBlendSrc;             // 0x010  } blend source and destination factors (GX_BL_*): source
    s32  nBlendDst;             // 0x014  } alpha over inverse source alpha at reset
    s32  nBlendMode;            // 0x018  GX_BM_*: BLEND at reset, then chosen by RenderState_Apply
                                //        from uDrawFlags and nBlendSrc
    u8   nConstantAlpha;        // 0x01C  } the constant alpha 0..255, used while bConstantAlpha
    u8   bConstantAlpha;        // 0x01D  } is on
    u8   unk1E[0x20 - 0x1E];
    u32  uDrawFlags;            // 0x020  DS_DRAW_*; all three at reset (RenderState_SetDrawFlags,
                                //        RenderState_ChangeDrawFlags)
    s32  nFogType;              // 0x024  } the fog: GX_FOG_*, and where it starts and ends (100 and
    f32  fFogStart;             // 0x028  } 2048 at reset; LF_ApplyFogToRenderState sets them and the
    f32  fFogEnd;               // 0x02C  } color from gpFogEnvironment)
    GXColor fogColor;           // 0x030  its alpha is 0x80 once set; white at reset
    f32  mView[4][4];           // 0x034  } GX position matrix 0 and the projection: the current
    f32  mProjection[4][4];     // 0x074  } render context's mModelToViewTransposed (rows 0 and 2
                                //          negated) and mViewToScreenTransposed
                                //          (RenderState_SetCameraMatrices); identity at reset
    f32  fNearZ;                // 0x0B4  } a render camera's near and far distances, the fog's nearz
    f32  fFarZ;                 // 0x0B8  } and farz (GoRenderCtx_Gc.c RenderState_SetClipZFromRenderCtx)
    s32  nScissorLeft;          // 0x0BC  } the scissor rectangle in 512 x 448 screen pixels, both
    s32  nScissorRight;         // 0x0C0  } ends inclusive (RenderState_SetViewport;
    s32  nScissorTop;           // 0x0C4  } LLVideo.c RenderState_SetScissor takes left, top, right,
    s32  nScissorBottom;        // 0x0C8  } bottom)
    f32  fViewportLeft;         // 0x0CC  } a render camera's screen rectangle in frame buffer
    f32  fViewportTop;          // 0x0D0  } units, then the depth range 0 to 1
    f32  fViewportWidth;        // 0x0D4  } (GoRenderCtx_Gc.c RenderState_SetViewport)
    f32  fViewportHeight;       // 0x0D8  }
    f32  fViewportNear;         // 0x0DC  }
    f32  fViewportFar;          // 0x0E0  }
    s32  nSurface;              // 0x0E4  } RenderState_SetRenderSurface's six arguments, handed
    s32  nSurfaceWidth;         // 0x0E8  } to RenderSurface_Select: the render surface (GoRenderSurface.c),
    s32  nSurfaceHeight;        // 0x0EC  } its width, height and video field, what drawing writes
    s32  nSurfaceField;         // 0x0F0  } (DS_WRITE_*) and the surface's pixel format
    s32  uSurfaceWrites;        // 0x0F4  }
    s32  nSurfacePixelFormat;   // 0x0F8  }
    s32  nClipMode;             // 0x0FC  GX_CLIP_*; GX_CLIP_ENABLE at reset
    TX_STextureGroup* pTexBank;         // 0x100  } the texture of the next draw
    TX_STextureGroupTexture* pTexEntry; // 0x104  } (RenderState_SetBankTexture)
    struct GxTexture* pTexture; // 0x108  or this texture (RenderState_SetTexture)
    struct LLPict* pPicture;    // 0x10C  or this picture (LLVideo.c RenderState_SetPicture): a
                                //        movie's frame or a menu picture
    u32  uChanged;              // 0x110  which groups changed (DS_CHANGED_*)
    u32  uFlags;                // 0x114  DS_TEXTURE_*: which of the textures above is set
} RenderState;
LAYOUT_ASSERT(RenderState, 0x118);

// LLDisSt_Gc.c
extern RenderState gRenderState;
void DS_vInitModule(void);
void DS_vCloseModule(void);
void RenderState_Apply(void);   // hand GX the groups of gRenderState that changed, and the next texture
// Use render surface nSurface from now on (GoRenderCtx_Gc.c).
void RenderState_SetRenderSurface(int nSurface, int nWidth, int nHeight, int nField, int uWrites,
                                  int nPixelFormat);

// LLDisSt_Gc.c: the pool of blocks UObject3D.c records display lists into (gBufferPool, reached
// through gpBufferPool).
#define BUFFERPOOL_NUM_BLOCKS 20

typedef struct BufferPoolBlock {
    u8   aData[0x1000];         // 0x0000  the display list
    u32  nSize;                 // 0x1000  the list's size; 0: the block is free
} BufferPoolBlock;
LAYOUT_ASSERT(BufferPoolBlock, 0x1004);

typedef struct BufferPool {
    s32  nNext;                 // 0x00  where the search for a free block starts; freeing a block
                                //       does not move it back
    s32  nUnreadCount;          // 0x04  how many blocks have been handed out
    u8   unk8[0x20 - 0x8];
    BufferPoolBlock aBlocks[BUFFERPOOL_NUM_BLOCKS];     // 0x20
    u8   unk14070[0x14080 - 0x14070];
} BufferPool;
LAYOUT_ASSERT(BufferPool, 0x14080);

extern BufferPool* gpBufferPool;
BufferPoolBlock* BufferPool_GetFreeBlock(void);

// What primitives are drawn for (ViewState.nUsage).
typedef enum PR_EUsage {
    PR_USAGE_2D = 0,            // in the 2D view: its own viewport and matrices
    PR_USAGE_3D = 1             // with the viewport and matrices the renderer already has
} PR_EUsage;

// The 2D view primitives are drawn in (gRenderView, reached through gpRenderView).
typedef struct ViewState {
    f32  mProjection[4][4];     // 0x000  positions run from 0 to 1 across and down the viewport
    f32  mView[3][4];           // 0x040  scales by fScaleX and fScaleY
    s32  nLeft;                 // 0x070  } the viewport in pixels
    s32  nTop;                  // 0x074  }
    s32  nWidth;                // 0x078  }
    s32  nHeight;               // 0x07C  }
    f32  mUnreadViewport[4][4]; // 0x080  from a position in the view to pixels
    u8   unkC0[0xD0 - 0xC0];
    s32  nUsage;                // 0x0D0  PR_EUsage (PR_vSetCurrentUsage)
    f32  fLeft;                 // 0x0D4  } the viewport as fractions of the screen
    f32  fTop;                  // 0x0D8  }
    f32  fWidth;                // 0x0DC  }
    f32  fHeight;               // 0x0E0  }
    s32  nScreenWidth;          // 0x0E4  } the screen's size in pixels, and the two values
    s32  nScreenHeight;         // 0x0E8  } RenderView_SetScreenSize takes with it (always 1)
    f32  fUnreadX;              // 0x0EC  }
    f32  fUnreadY;              // 0x0F0  }
    f32  fScaleX;               // 0x0F4
    f32  fScaleY;               // 0x0F8
    f32  vColor[4];             // 0x0FC  the color of vertices drawn without one (0..1 per channel)
    u8   unk10C[0x110 - 0x10C];
} ViewState;
LAYOUT_ASSERT(ViewState, 0x110);

extern ViewState* gpRenderView;

// LLPrims_Gc.c
void PR_vInitModule(void);
void PR_vCloseModule(void);
void RenderView_SetField_Empty(int nField);
void RenderView_FrameStart_Empty(void);
void RenderView_SetViewport(f32 fLeft, f32 fTop, f32 fWidth, f32 fHeight);  // fractions of the screen
void RenderView_SetFullViewport(void);
void RenderView_UpdateViewport(void);       // after the screen's size changed
void RenderView_SetScreenSize(int nWidth, int nHeight, f32 fUnreadX, f32 fUnreadY);
void RenderView_SetScale(f32 fX, f32 fY);

// PR_vAddPrimsToDisplayList's own primitive, beside GXBegin's (gx.h): each pair of vertices is two
// opposite corners of a rectangle.
#define PR_RECTANGLES 0xA1

// Draw in the view: four floats a vertex in each array. Without xpColors_p the view's color is used
// (PR_vSetCurrentColor); without xpUVs_p nothing is textured.
void PR_vAddPrimsToDisplayList(int ePrim_p, f32* xpVertices_p, f32* xpColors_p, f32* xpUVs_p,
                               int iNumberOfVertices_p);

// Swing.c: the texture of the next draw.
void RenderState_SetBankTexture(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex);

// ---- shader objects ----------------------------------------------------------------------------

// The particle shader object as its type's hooks see it.
typedef struct ParticleObject {
    s32   nType;                // 0x0
    void* pData;                // 0x4  its particle system
} ParticleObject;

// The settings of a particle system and of the emitter that feeds it (PsEmitter.params, psmgr.h). The names
// in capitals are PARTICLEPARAMS_ flags.
typedef struct ParticleParams {
    s32  uUnreadId;             // 0x00  a four-letter name; not read
    f32  fLifetime;             // 0x04  how long a particle lasts, in seconds
    u8   unk8[4];
    f32  fRotSpeed;             // 0x0C  how fast a particle turns, in radians a second before the division by
                                //       2 pi in Particle_DrawParticles; the most, either way, with
                                //       RANDOM_SPIN
    f32  fInitialSize;          // 0x10  its size when new, plus up to fInitialSizeRange with RANDOM_SIZE
    f32  fInitialSizeRange;     // 0x14
    f32  fBurstPeriod;          // 0x18  seconds from the start of one burst to the next, at least 1/60,
                                //       plus up to fBurstPeriodRange at random
    f32  fBurstPeriodRange;     // 0x1C
    f32  fBurstDuration;        // 0x20  how long a burst lasts, in seconds
    f32  fBoundingRadius;       // 0x24  the radius its particles are taken to stay in, for FstPart_DrawAll:
                                //       FstPart_CreateEmitter works it out, when fLifetime is not 0
    f32  fMinSpeed;             // 0x28  a new particle's speed, plus up to fSpeedRange with RANDOM_SPEED
    f32  fSpeedRange;           // 0x2C
    f32  fMinRadius;            // 0x30  a new particle's distance from the emitter, plus up to
                                //       fRadiusRange with RANDOM_RADIUS
    f32  fRadiusRange;          // 0x34
    f32  fMinDispersionAngle;   // 0x38  the angle it leaves at, plus up to fDispersionAngleRange with
                                //       RANDOM_DISPERSION. An emitter's is measured up from the ground plane,
                                //       the settings' down from straight up (FstPart_CreateEmitter turns it)
    f32  fDispersionAngleRange; // 0x3C
    f32  fYaw;                  // 0x40  } how the emitter is turned, in radians
    f32  fPitch;                // 0x44  }
    f32  fRoll;                 // 0x48  }
    f32  fYawRotSpeed;          // 0x4C  added to fYaw each second
    f32  fUnreadPitchRotSpeed;  // 0x50  not read
    s32  nParticleReservoir;    // 0x54  the emitter stops once it has emitted this many; below 0 it never
                                //       does, and it is not one of the fixed emitters (gPsEmitterPool)
    u32  uFlags;                // 0x58  PARTICLEPARAMS_*
    u16  nParticlesPerFrame;    // 0x5C  how many an emitter emits each frame of a burst
    s16  nCount;                // 0x5E  how many particles
    f32  vPositionSpread[3];    // 0x60  with SPREAD, how far on each axis a new particle's position may be
                                //       moved (SPREAD_ROUND without SPREAD_FILL leaves the height alone)
    s16  nTexture;              // 0x6C  the texture: its name in gPsMgrTextureNames
    s16  nUnread;               // 0x6E  not read
    f32  vBoundingCenter[4];    // 0x70  the center of fBoundingRadius's sphere: where the emitter started
    f32  vPos[4];               // 0x80  where the emitter is
    s32  nUnreadActorId;        // 0x90  not read
    f32  fBurstPhase;           // 0x94  when its bursts start, as a time into each fBurstPeriod of the game's
                                //       clock; 0: at once
    u8   unk98[0xA0 - 0x98];
    f32  vWindVelocity[4];      // 0xA0  the velocity drag pulls the particles toward
    f32  vAcceleration[4];      // 0xB0
    f32  vColorRate[4];         // 0xC0  } red, green, blue and alpha, 256 being full:
    f32  vMinColor[4];          // 0xD0  }   the change a second, the least, the most
    f32  vMaxColor[4];          // 0xE0  }
    f32  vStartColor[4];        // 0xF0  }   and where they start
    f32  fRotDrag;              // 0x100  never 0 for the hole's own emitters (FstPart_StartActorEmitter); has
                                //        no effect
    f32  fAlphaIn0;             // 0x104  } the fade-in's limit on alpha, 256 being full: at age 0,
    f32  fAlphaInRate;          // 0x108  }   and how fast it rises
    f32  fUnreadInvRotDrag;     // 0x10C  1 / fRotDrag for the hole's own emitters; not read
    f32  fDrag;                 // 0x110  how fast a particle's velocity decays to the terminal one, per
                                //        second; never 0 (FstPart_StartActorEmitter)
    f32  fMaxSize;              // 0x114  a particle stops growing at it
    f32  fSizeChangeRate;       // 0x118  a second
    f32  fUnreadInvDrag;        // 0x11C  1 / fDrag for the hole's own emitters; not read
} ParticleParams;
LAYOUT_ASSERT(ParticleParams, 0x120);

// ParticleParams.uFlags
#define PARTICLEPARAMS_RANDOM_ANGLE      0x1    // a particle starts turned at random, not upright
#define PARTICLEPARAMS_RANDOM_SPIN       0x2    // fRotSpeed is the most it turns, either way
#define PARTICLEPARAMS_RANDOM_SIZE       0x4
#define PARTICLEPARAMS_RANDOM_SPEED      0x8
#define PARTICLEPARAMS_EVEN_RADIUS       0x10   // the random radius spreads particles evenly over the disc
#define PARTICLEPARAMS_RANDOM_RADIUS     0x20
#define PARTICLEPARAMS_RANDOM_DISPERSION 0x40
#define PARTICLEPARAMS_RANDOM_ALL        0x7F   // all of the above
#define PARTICLEPARAMS_BLEND_ADD         0x80   // times its alpha, added to what is drawn there
#define PARTICLEPARAMS_BLEND_SUBTRACT    0x100  // taken off what is drawn there, whatever its alpha
#define PARTICLEPARAMS_SPREAD            0x200  // vPositionSpread moves new particles at random: on each axis
#define PARTICLEPARAMS_SPREAD_ROUND      0x400  //   by itself, or around it, in a random direction
#define PARTICLEPARAMS_SPREAD_FILL       0x800  //   and by a random part of the way
#define PARTICLEPARAMS_KEEP_PARTICLES    0x1000 // emit the particle its slot last held, not a new one
#define PARTICLEPARAMS_PAUSE_UNSEEN      0x2000 // the emitter stops after 119 frames out of view
#define PARTICLEPARAMS_OFF               0x4000 // an emitter on the course that is never started
#define PARTICLEPARAMS_UNREAD_8000       0x8000
#define PARTICLEPARAMS_START_FULL        0x10000    // the first burst is a lifetime's worth
#define PARTICLEPARAMS_MOVES             0x20000    // PsBallFx.c moves it: with the ball, or a hand
#define PARTICLEPARAMS_NOT_IN_SPLIT_SCREEN 0x40000
#define PARTICLEPARAMS_FREE              0x40000000 // } set on an emitter that is done: FINISHED first,
#define PARTICLEPARAMS_FINISHED          0x80000000 // } FREE on the next frame; the one after frees it

// What a particle system is made from (SD_vShaderObject_Particle_Dynamic_Init).
typedef struct ParticleCreate {
    u8   bAlloc;                // 0x0  allocate the system; else fill it in
    u8   unk1[3];
    ParticleParams* pParams;    // 0x4
} ParticleCreate;

// The part of a particle system Particle_DrawParticles draws from (ParticleSystem.shape).
typedef struct ParticleShape {
    f32  vStartColor[4];        // 0x00  } ParticleParams's, divided by 256
    f32  vColorRate[4];         // 0x10  }
    f32  vMinColor[4];          // 0x20  }
    f32  vMaxColor[4];          // 0x30  }
    f32  fAlphaIn0;             // 0x40  }
    f32  fAlphaInRate;          // 0x44  }
    f32  fSizeChangeRate;       // 0x48  } ParticleParams's, times the square root of 2
    f32  fMaxSize;              // 0x4C  }
    f32  fQuarterDrag;          // 0x50  a quarter of ParticleParams.fDrag: (1 + this * age)^-4 stands in for
                                //       e^(-fDrag * age)
    f32  fInvDrag;              // 0x54  1 / ParticleParams.fDrag
    f32  fUnreadInvTwoPi;       // 0x58  1 / (2 pi); not read
    f32  fUnreadHalf;           // 0x5C  0.5; not read
    f32  vTerminalVelocity[4];  // 0x60  ParticleParams.vWindVelocity + vAcceleration / fDrag
    f32  aUnreadSin[4];         // 0x70  } the factors of sin(2 pi t)'s series (t, t^3, t^5,
    f32  aUnreadCos[4];         // 0x80  }   t^7) and cos(2 pi t)'s (1, t^2, t^4, t^6); not read
} ParticleShape;

// A particle as it was emitted (ParticleBuffers.apVerts).
typedef struct ParticleVertex {
    f32  vPos[3];               // 0x00  where it started
    f32  vVel[3];               // 0x0C  its velocity at the start
    f32  fInitialAngle;         // 0x18  radians, divided by 2 pi when drawn; or PARTICLEVERTEX_NEW_ANGLE
    f32  fRotSpeed;             // 0x1C  radians a second, divided likewise
    f32  fInitialSize;          // 0x20
} ParticleVertex;
LAYOUT_ASSERT(ParticleVertex, 0x24);

// A particle that PARTICLEPARAMS_KEEP_PARTICLES replaces all the same. Nothing sets it.
#define PARTICLEVERTEX_NEW_ANGLE 1024.0f

// ParticleMsg.nWhat
enum {
    PARTICLEMSG_PASS_TIME = 0,  // age the particles (u.age)
    PARTICLEMSG_ADD_BURST = 1   // emit new ones (u.emit)
};

// What a particle system is refreshed with (SD_vShaderObject_Particle_Dynamic_Refresh).
typedef struct ParticleMsg {
    s32  nWhat;                 // 0x00  PARTICLEMSG_*
    ParticleParams* pParams;    // 0x04
    union {
        struct {
            f32  fCarried;      // 0x08  this frame's time, for the particles copied from the other buffer
            f32  fStep;         // 0x0C  this frame's and the last one's, for the buffer's own, which was last
                                //       brought up to date two frames ago
            u32* pnLive;        // 0x10  gets how many are live after
        } age;
        struct {
            f32 (*pMtx)[4];     // 0x08  the new particles' positions and velocities go through it
            u32  nCount;        // 0x0C  how many to emit: Particle_AddBurst limits it, then counts it down
            f32  fUnreadStep;   // 0x10  the frame's time; not read
            f32  fAgeSpread;    // 0x14  the new particles' ages are spread evenly from this down; 0: all new
        } emit;
    } u;
} ParticleMsg;

// GoShaderObject_Particle_Gc.c: SD_TYPE_PARTICLE's hooks.
void SD_vShaderObject_Particle_Type_Init(void);
void SD_vShaderObject_Particle_Type_Close(void);
void SD_vShaderObject_Particle_Type_BeginFrame(void);
void SD_vShaderObject_Particle_Type_EndFrame(void);
void SD_vShaderObject_Particle_Dynamic_Init(ParticleObject* pObject, ParticleCreate* pCreate);
void SD_vShaderObject_Particle_Dynamic_Close(ParticleObject* pObject);
void SD_vShaderObject_Particle_Dynamic_Render(ParticleObject* pObject);
void SD_vShaderObject_Particle_Dynamic_Refresh(ParticleObject* pObject, ParticleMsg* pMsg);

// A particle system (ParticleObject.pData): its run of particles in the buffers and what it is drawn with.
// The run is a ring: new particles go in after the live ones and wrap from its end to its start.
typedef struct ParticleSystem {
    TX_STextureGroup* pBank;       // 0x00  } its texture (TG_iFindTextureGroupAndTexture)
    TX_STextureGroupTexture* pTex; // 0x04  }
    u16  nFirst;                // 0x08  its first particle in the buffers
    u16  nCount;                // 0x0A  how many
    u16  aStarts[PARTICLE_NUM_BUFFERS];     // 0x0C  the first live one in each buffer, counted from nFirst
    u16  aLiveCounts[PARTICLE_NUM_BUFFERS]; // 0x10  how many are live in each
    s16  nTexture;              // 0x14  ParticleParams.nTexture
    u8   unk16[2];
    u32  uFlags;                // 0x18  ParticleParams.uFlags
    ParticleShape shape;        // 0x1C
} ParticleSystem;
LAYOUT_ASSERT(ParticleSystem, 0xAC);

// A shader object: a mesh a module fills and draws each frame through the
// dynamic hooks of its type (gSDShaderObjectInterfaces; CharRend.c's SD_InitShaderObject sets it up,
// SD_FreeShaderObject frees it, SD_FillShaderObject fills it, SD_DrawShaderObject draws it).
typedef struct ShaderObject ShaderObject;

typedef struct ShaderObjectHooks {
    void  (*pfnInit)(ShaderObject* pObj, const void* pDesc);        // 0x00
    void  (*pfnFree)(ShaderObject* pObj);                           // 0x04  may be NULL
    void  (*pfnDraw)(ShaderObject* pObj);                           // 0x08
    void  (*pfnFill)(ShaderObject* pObj, const void* pData, int n); // 0x0C
} ShaderObjectHooks;

struct ShaderObject {
    s32   nType;                // 0x00  its type (SD_EShaderObjectType)
    u8    aData[0x20];          // 0x04  the type's own data (DynRenderObject, PrelitUVObject, GlowObject,
                                //       RainObject)
    ShaderObjectHooks* pHooks;  // 0x24  the type's hooks
};
LAYOUT_ASSERT(ShaderObject, 0x28);

// CharRend.c: a dynamic shader object of type nType (a row of gSDShaderObjectInterfaces), made from what its
// type's hook reads from pDesc, drawn and freed.
void SD_InitShaderObject(ShaderObject* pObj, int nType, const void* pDesc);
void SD_FillShaderObject(ShaderObject* pObj, const void* pData, int n);     // data through its fill hook
void SD_DrawShaderObject(ShaderObject* pObj);
void SD_FreeShaderObject(ShaderObject* pObj);

struct SD_SShaderObject_Static;
struct UObjArraySet;

// A shader type's model-part functions (SD_SShaderObjectInterface.part; LLObj_Gc.c calls them for a
// shaderdata.h SD_SShaderObject_Static of that type).
typedef struct UObjPartFuncs {
    void (*pfnInit)(struct SD_SShaderObject_Static* pPart, void* pArg); // 0x0  sets the part up
                                                            //      (ObjPart_Init)
    void (*pfnShutdown)(struct SD_SShaderObject_Static* pPart); // 0x4  ObjPart_Shutdown, when not NULL
    void (*pfnDraw)(struct SD_SShaderObject_Static* pPart); // 0x8  draws the part (ObjPart_Draw)
} UObjPartFuncs;

// A container type's array-set functions (SD_SContainerInterface.set; LLObj_Gc.c calls them for a
// shaderdata.h UObjArraySet of that type).
typedef struct UObjSetFuncs {
    void (*pfnInit)(struct UObjArraySet* pSet, void* pArg); // 0x0  sets the set up (ObjArraySet_Init)
    void (*pfnShutdown)(struct UObjArraySet* pSet);        // 0x4  ObjArraySet_Shutdown, when not NULL
} UObjSetFuncs;

// The shader object types, the rows of gSDShaderObjectInterfaces. Types 13 to 16 and 18 have no
// hooks.
typedef enum SD_EShaderObjectType {
    SD_TYPE_PRELIT_TEXTURED = 0,
    SD_TYPE_PRELIT_NON_TEXTURED = 1,
    SD_TYPE_PRELIT_TEXTURED_MORPH = 2,
    SD_TYPE_PRELIT_NON_TEXTURED_MORPH = 3,
    SD_TYPE_PRELIT_RGBA_UV_ANIMATION = 4,
    SD_TYPE_PRELIT_UV_ANIMATION = 5,
    SD_TYPE_SPECULAR_MAPPING = 6,
    SD_TYPE_BUMP_MAPPING = 7,
    SD_TYPE_LAMBERT_TEXTURED = 8,
    SD_TYPE_PARTICLE = 9,
    SD_TYPE_SHADOW_MASK = 10,
    SD_TYPE_GLOWS = 11,
    SD_TYPE_RAIN = 12,
    SD_TYPE_GRASS = 17,
    SD_TYPE_PRELIT_TEXTURED_LINE = 19,
    SD_NUM_TYPES = 20
} SD_EShaderObjectType;

// A shader object type's hooks, each NULL when the type has nothing to do there. The main loop
// (gomainloop.c) runs every type's at the marked points of a frame.
typedef struct SD_SShaderObjectInterface {
    void  (*pfnTypeInit)(void);             // 0x00  starts the type
    void  (*pfnTypeClose)(void);            // 0x04
    void  (*pfnSetParameters)(void* pData); // 0x08  what the type's next objects are drawn with
                                            //       (SD_SetShaderTypeParameters)
    void  (*pfnBeginFrame)(void);           // 0x0C
    void  (*pfnEndFrame)(void);             // 0x10
    void  (*pfnBeginView)(void);            // 0x14  before each active view is drawn
    void  (*pfnEndView)(void);              // 0x18  after it
    void  (*pfnSuspendView)(void);          // 0x1C  } around four parts of a view's drawing (depth of
    void  (*pfnResumeView)(void);           // 0x20  } field, rain, the aim marker and an empty one);
                                            //       the ball glows resume for their own drawing. No type has
                                            //       either
    UObjPartFuncs part;                     // 0x24  its static objects, the parts of models
    u8    unk30[0x34 - 0x30];
    ShaderObjectHooks shader;               // 0x34  its dynamic objects
} SD_SShaderObjectInterface;
LAYOUT_ASSERT(SD_SShaderObjectInterface, 0x44);

// GoTerrain.c: hands pData to type nType's pfnSetParameters.
void SD_SetShaderTypeParameters(int nType, void* pData);

extern SD_SShaderObjectInterface gSDShaderObjectInterfaces[SD_NUM_TYPES];

// The container types, the rows of gSDContainerInterfaces: how a model keeps its vertex arrays.
typedef enum SD_EContainerType {
    SD_CONTAINER_OBFDATA = 0,               // obfdata.h
    SD_NUM_CONTAINER_TYPES = 1
} SD_EContainerType;

// A container type's hooks.
typedef struct SD_SContainerInterface {
    void  (*pfnTypeInit)(void);             // 0x00
    void  (*pfnTypeClose)(void);            // 0x04
    UObjSetFuncs set;                       // 0x08  its containers, the array sets of models
} SD_SContainerInterface;

extern SD_SContainerInterface gSDContainerInterfaces[SD_NUM_CONTAINER_TYPES];

// A dynamic rendering buffer (GoShaderObjectCommon_DynamicRenderingBuffer_Gc.c): the vertices a
// shader object is refilled with. The vertex arrays are double-buffered (nBuffer picks the set
// being filled and drawn); the indices and the list of draws are single.
typedef struct DynRenderDraw {
    s32   nStart;               // 0x00  first index
    s32   nCount;               // 0x04  indices
    s32   nPrim;                // 0x08  DYNRENDER_PRIM_*
} DynRenderDraw;                // 0x0C

// A draw's primitive kind: its row of gDynRenderGXPrimitives, which holds the GX primitive it is drawn as.
enum {
    DYNRENDER_PRIM_TRIANGLE_STRIP = 0,  // GX_TRIANGLESTRIP
    DYNRENDER_PRIM_TRIANGLE_FAN = 1,    // GX_TRIANGLEFAN
    DYNRENDER_PRIM_LINE_STRIP = 3       // GX_LINESTRIP
};

typedef struct DynRenderDrawList {
    u32           nDraws;       // 0x00
    DynRenderDraw aDraws[1];    // 0x04  really as many as the buffer was made for
} DynRenderDrawList;

// A draw as callers hand it in (8 bytes).
typedef struct DynRenderDrawIn {
    s32   nPrim;                // 0x00  DYNRENDER_PRIM_*
    u16   nStart;               // 0x04
    u16   nCount;               // 0x06
} DynRenderDrawIn;

typedef struct DynRenderBuffer {
    DynRenderDrawList* pDraws;      // 0x00
    u16*  pIndices;                 // 0x04
    f32*  apPos[2];                 // 0x08  3 floats per vertex
    u32*  apColors[2];              // 0x10  4 bytes per vertex: red, green, blue, alpha
    f32*  apTexCoord[2];            // 0x18  2 floats per vertex
    s32   nUnreadMaxVerts;          // 0x20
    s32   nUnreadMaxDraws;          // 0x24
    s32   nIndices;                 // 0x28  indices written so far
    s32   nVerts;                   // 0x2C  vertices written so far
    u8    nBuffer;                  // 0x30  0 or 1
} DynRenderBuffer;
LAYOUT_ASSERT(DynRenderBuffer, 0x34);

extern u32 gDynRenderGXPrimitives[4]; // the GX primitive for each DynRenderDraw nPrim

DynRenderBuffer* DynRenderBuffer_Create(int nMaxVerts, int nMaxDraws);
void DynRenderBuffer_Destroy(DynRenderBuffer* pBuf);
void DynRenderBuffer_Draw(DynRenderBuffer* pBuf, u32 nStart, u16 nCount, int nPrim);
void DynRenderBuffer_AddVertices(DynRenderBuffer* pBuf, const void* pPos, const void* pColor,
                                 const void* pTexCoord, int nVerts, u8 bRestart);
void DynRenderBuffer_AddIndices(DynRenderBuffer* pBuf, u16* pIndices, u32 nCount, u8 bRestart);
void DynRenderBuffer_AddDraws(DynRenderBuffer* pBuf, const DynRenderDrawIn* pDraws, u16 nCount, int nPrim,
                              u8 bRestart);
void SD_CallDisplayList(void* pList, u32 nSize);

// A shader object of SD_TYPE_PRELIT_TEXTURED or SD_TYPE_PRELIT_TEXTURED_LINE as its type's hooks see it:
// it draws through a dynamic rendering buffer.
typedef struct DynRenderObject {
    s32   nType;                    // 0x00  its type
    DynRenderBuffer* pBuf;          // 0x04
} DynRenderObject;

// The sizes a DynRenderObject's buffer is made with (NULL: 50 vertices, 1 draw).
typedef struct DynRenderSize {
    s32   nMaxVerts;                // 0x00
    s32   nMaxDraws;                // 0x04
} DynRenderSize;

// One frame's geometry handed to a DynRenderObject.
typedef struct DynRenderFill {
    u16   nCount;                   // 0x00  draws; with no draws, the index count
    u16   nVerts;                   // 0x02
    const DynRenderDrawIn* pDraws;  // 0x04  NULL: one draw of all nCount indices
    u16*  pIndices;                 // 0x08
    const void* pPos;               // 0x0C
    const void* pColor;             // 0x10
    const void* pTexCoord;          // 0x14
} DynRenderFill;

// GoShaderObject_PrelitTextured_Gc.c: SD_TYPE_PRELIT_TEXTURED's dynamic hooks, a prelit, textured mesh that
// is drawn through a dynamic rendering buffer and refilled every frame.
void SD_vShaderObject_PrelitTextured_Dynamic_Init(DynRenderObject* pObj, const DynRenderSize* pSize);
void SD_vShaderObject_PrelitTextured_Dynamic_Close(DynRenderObject* pObj);
void SD_vShaderObject_PrelitTextured_Dynamic_Render(DynRenderObject* pObj);
void SD_vShaderObject_PrelitTextured_Dynamic_Refresh(DynRenderObject* pObj, DynRenderFill* pFill,
                                                     u8 bRestart);

// GoShaderObject_PrelitTexturedLine_Gc.c: SD_TYPE_PRELIT_TEXTURED_LINE's dynamic hooks, the same mesh
// drawn as lines.
void SD_vShaderObject_PrelitTexturedLine_Dynamic_Init(DynRenderObject* pObj, const DynRenderSize* pSize);
void SD_vShaderObject_PrelitTexturedLine_Dynamic_Close(DynRenderObject* pObj);
void SD_vShaderObject_PrelitTexturedLine_Dynamic_Render(DynRenderObject* pObj);
void SD_vShaderObject_PrelitTexturedLine_Dynamic_Refresh(DynRenderObject* pObj, DynRenderFill* pFill,
                                                         u8 bRestart);

// A scrolling texture. It moves with the texture animation clock (TexAnim_GetTime), a whole step at a
// time.
typedef struct TexAnim {
    f32   fSpeedU;                  // 0x00  } how far it scrolls across and down in a clock unit, in
    f32   fSpeedV;                  // 0x04  }   repeats of the texture
    f32   fSteps;                   // 0x08  the steps in one repeat
    f32   fStepSize;                // 0x0C  a step's length in repeats: 1 / fSteps, or its negative to
                                    //       scroll the other way; 0 when fSteps is 0
} TexAnim;

#define TEXANIM_MAX_ANIMS 32

// The texture animation manager.
typedef struct TexAnimManager {
    TexAnim aAnims[TEXANIM_MAX_ANIMS]; // 0x000
    f32   aMatrices[TEXANIM_MAX_ANIMS][2][4]; // 0x200  each animation's texture matrix
    s32   nAnims;                   // 0x600
    f32   fTime;                    // 0x604  the clock: the frame count / 100000
    u8    unk608[8];
} TexAnimManager;
LAYOUT_ASSERT(TexAnimManager, 0x610);

// GoShaderObjectCommon_TexAnimManager_Gc.c
void TexAnim_Init(void);
void TexAnim_Shutdown(void);
void TexAnim_SetMatrixArray(void);
void TexAnim_Update(f32 fFrame);
u16  TexAnim_FindOrAdd(f32 fSpeedU, f32 fSpeedV, f32 fSteps, f32 fStepSize);
f32  TexAnim_GetTime(void);
void TexAnim_RemoveAll(void);

// What a shader object of SD_TYPE_PRELIT_UV_ANIMATION (GoShaderObject_PrelitUVAnimation_Gc.c), which scrolls
// its texture, keeps: a dynamic rendering buffer and a texture matrix of its own.
typedef struct SD_SShaderObjectData_PrelitUVAnimation_Dynamic {
    DynRenderBuffer* pBuf;          // 0x0
    f32   (*pMtx)[4];               // 0x4  2x4
} SD_SShaderObjectData_PrelitUVAnimation_Dynamic;

// The object as its type's hooks see it.
typedef struct PrelitUVObject {
    s32   nType;                    // 0x00  its type
    SD_SShaderObjectData_PrelitUVAnimation_Dynamic data;    // 0x04
} PrelitUVObject;

// One frame's geometry for a PrelitUVObject, and how its texture scrolls.
typedef struct SD_SShaderObjectRefreshData_PrelitUVAnimation_Dynamic {
    DynRenderFill fill;             // 0x00
    TexAnim anim;                   // 0x18
} SD_SShaderObjectRefreshData_PrelitUVAnimation_Dynamic;

// A render surface's type: its slot is free, it is the screen, or it has a buffer of its own.
#define RENDERSURFACE_TYPE_FREE   0
#define RENDERSURFACE_TYPE_SCREEN 1
#define RENDERSURFACE_TYPE_BUFFER 2

// A render surface's pixel format, which sets the size of its buffer.
#define RENDERSURFACE_FORMAT_32BIT   1
#define RENDERSURFACE_FORMAT_32BIT_2 2
#define RENDERSURFACE_FORMAT_16BIT   4
#define RENDERSURFACE_FORMAT_8BIT    8
#define RENDERSURFACE_FORMAT_8BIT_2  16

// A render surface (GoRenderSurface.c): one slot of gRenderSurfaces.
typedef struct RS_SRenderSurface {
    s32   nType;                // 0x00  RENDERSURFACE_TYPE_*
    s32   nWidth;               // 0x04  } in pixels
    s32   nHeight;              // 0x08  }
    s32   nUnreadSelectedWidth; // 0x0C  } what RenderSurface_Select last selected it with (made as nWidth,
    s32   nUnreadSelectedHeight; // 0x10  }   nHeight, 0 and nPixelFormat); not read
    s32   nUnreadField;         // 0x14  }
    s32   nUnreadPixelFormat;   // 0x18  }
    s32   nPixelFormat;         // 0x1C  RENDERSURFACE_FORMAT_*
    s32   nUnread;              // 0x20
    void* pBuffer;              // 0x24  NULL for the screen
    s32   nSize;                // 0x28  width x height x bytes a pixel
} RS_SRenderSurface;
LAYOUT_ASSERT(RS_SRenderSurface, 0x2C);

#define RENDERSURFACE_NUM_SURFACES 5
#define RENDERSURFACE_SCREEN       0    // the slots that are used: the screen,
#define RENDERSURFACE_OFFSCREEN    1    // and the screen copy's buffer

extern RS_SRenderSurface gRenderSurfaces[RENDERSURFACE_NUM_SURFACES];
extern s32 gCurrentRenderSurface;       // the surface selected last; nothing reads it

// GoRenderSurface.c
void RenderSurface_InitOnce(void);      // start-up: every slot cleared, the screen's surface made
int  RenderSurface_Create(s32 nType, s32 nWidth, s32 nHeight, s32 nPixelFormat, s32 nUnread,
                          s32 nSurface);      // 0: no memory
void RenderSurface_Select(s32 nSurface, s32 nWidth, s32 nHeight, s32 nField, u32 uWrites, s32 nPixelFormat);
s32  RenderSurface_GetSize(s32 nSurface);     // the surface's size in bytes, 0 if the slot is free
void RenderSurface_Destroy(s32 nSurface);

// The screen copy (gScreenCopy, reached through gpScreenCopy): render surface 1, set up by gomainloop
// GO_CreateScreenCopy for each game type. GxUtil_StartAlphaMask, DepthField.c, FEgolferanim.c and
// shadow.c copy what is drawn into it.
typedef struct ScreenCopy {
    void* pPixels;              // 0x00  surface 1's buffer, NULL without a size
    s32   nWidth;               // 0x04
    s32   nHeight;              // 0x08
    s32   nUnreadBytesPerPixel; // 0x0C  0 without a buffer
    s32   nSize;                // 0x10  the buffer's size in bytes (RenderSurface_GetSize)
} ScreenCopy;

#define SCREENCOPY_FE_WIDTH  384    // the front end's, with 32-bit pixels
#define SCREENCOPY_FE_HEIGHT 528
#define SCREENCOPY_IG_WIDTH  256    // a round's, with 16-bit pixels: half the screen each way
#define SCREENCOPY_IG_HEIGHT 224

extern ScreenCopy  gScreenCopy;
extern ScreenCopy* gpScreenCopy;
extern s32 gDispFrameCount;    // frames ended (Displ_FrameEnd); bit 0 tells odd frames from even

// ---- the depth-of-field blur (DepthField.c) -------------------------------------------------

#define DF_NUM_PLAYERS 5

// A player's blur (gDFSettings[nPlayer]).
typedef struct DFSettings {
    u8   bOn;                   // 0x00  the blur is drawn (DF_DrawIfOn)
    u8   unk1[3];
    f32  fMaxAlpha;             // 0x04  the first pass's alpha at an fAmount of 1
    f32  vColor[3];             // 0x08  what the screen copy is drawn in: red, green and blue
    f32  fAmount;               // 0x14  0..1, how strong the blur is
} DFSettings;
LAYOUT_ASSERT(DFSettings, 0x18);

// What gpDFBuffer points at (gDFBuffer).
typedef struct DFBuffer {
    u8    unk0[8];
    void* pPixels;              // 0x08  the screen copy's pixels (GxUtil_GetScreenCopyPixels)
    u8    unkC[4];
} DFBuffer;
LAYOUT_ASSERT(DFBuffer, 0x10);

extern DFSettings gDFSettings[DF_NUM_PLAYERS];
extern DFBuffer gDFBuffer;
extern DFBuffer* gpDFBuffer;
extern f32 gDFUnread;           // set to 0 by DF_Init; not read
// Pass i (0..4) of DF_vDrawBufferToScreen is shifted by gDFPassShift * (5 - i) /
// (gDFPassShiftDivisor * (i + 1)), drawn at depth 1 - (gDFPassDepthScale * i^3 + gDFPassDepthOffset)
// and faded by 1 / (gDFPassAlphaDivisor * (i + 1)).
extern f32 gDFPassShift;
extern f32 gDFPassDepthScale;
extern f32 gDFPassDepthOffset;  // never set, so 0
extern f32 gDFPassShiftDivisor;
extern f32 gDFPassAlphaDivisor;
void DF_Init(void);
void DF_SetAmount(int nPlayer, f32 fAmount);
void DF_TurnOff(int nPlayer);
void DF_DrawIfOn(int nPlayer);

// ---- the screen effects (GoPostFx.c) ---------------------------------------------------------

// Three effects for each view, each drawn once when set, then cleared.
// A color drawn over the view.
typedef struct PostFxFade {
    u8   bOn;                   // 0x00
    u8   unk1[3];
    f32  vColor[4];             // 0x04  red, green, blue and alpha, 0..1
} PostFxFade;
LAYOUT_ASSERT(PostFxFade, 0x14);

// The last frame's picture drawn over the view, for motion blur.
typedef struct PostFxBlur {
    u8   bOn;                   // 0x00
    u8   unk1[3];
    f32  fShake;                // 0x04  how far the picture jumps about, as a fraction of the screen
    f32  fBlur;                 // 0x08  its alpha
} PostFxBlur;
LAYOUT_ASSERT(PostFxBlur, 0xC);

// A color that is clear at a point and thickens towards the view's edges.
typedef struct PostFxFocus {
    u8   bOn;                   // 0x00
    u8   bBlur;                 // 0x01  draw over a small copy of the screen; no caller sets it
    u8   unk2[2];
    f32  vColor[4];             // 0x04  the alpha is the one at the screen's farthest corner
    f32  fX;                    // 0x14  } the clear point, as fractions of the view
    f32  fY;                    // 0x18  }
} PostFxFocus;
LAYOUT_ASSERT(PostFxFocus, 0x1C);

extern f32 gPostFxDimming[];            // per view: the share of the tuning's darkening in use
extern PostFxFocus gPostFxFocus[];      // these three per view too
extern PostFxBlur gPostFxBlur[];
extern PostFxFade gPostFxFade[];
extern void* gpPostFxScreenCopy;        // a 256 x 224 screen copy, only while a hole is played

void PostFx_Init(void);
void PostFx_Reset(void);
void PostFx_DeInit(void);
void PostFx_SetFadeAllViews(u8 bOn, f32* pColor);
void PostFx_SetFade(u8 on, int viewController, f32* color);
void PostFx_SetBlur(u8 on, int viewController, f32 shake, f32 blur);
void PostFx_SetFocus(u8 on, f32* color, u8 blur, int viewController, f32 x, f32 y);
void PostFx_GetFadeColor(int nView, f32* pOut);
void PostFx_DrawSplitScreenLine(void);
void PostFx_DrawPostFx(void);
void PostFx_AddTintToFullScreenNow(f32* color);
void PostFx_SetUpViewsForBlurring(void);
void PostFx_RestoreViewsForBlurring(void);
void PostFx_CopyScreenToBuffer(void);
void PostFx_SetScreenDimmingPercentage(int viewController, f32 fPercent);
void PostFx_DrawScreenDimming(int nView);

// ---- the file streamer (UStream.c) -----------------------------------------------------------

// An object built from SHOC chunks (loadStreamChunk). The header is 0x34 bytes (FETextureMgr.c
// copies one, the loading bar's; URes.c's divider gResDivider is one); from uFlags on it holds the
// SHDR chunk's fields from its uFlags on. A 'Csac' keeps more of its SHDR chunk after the header:
// from StreamChunk.unk30 on, 8 bytes plus nScriptLen + nKeepLen rounded up to a word. Then, at
// USTREAM_DATA_ALIGN, the data.
typedef struct TStreamData {
    u8*   pData;                  // 0x00
    u32   uHandlerData;           // 0x04  0 when made; what its handler made of it, kept here (a
                                  //       'TEO ' model, a 'Cact' object's kernel id)
    void (*pfnFree)(struct TStreamData* pObject);     // 0x08  its handler's clean-up, which
                                  //       Resources_Del calls before it frees the object
    struct TStreamData* pPrev;    // 0x0C  finished-object queue: toward the newest; resource list:
                                  //       toward the tail
    struct TStreamData* pNext;    // 0x10  finished-object queue: toward the oldest; resource list:
                                  //       toward the head
    int   nUnread;                // 0x14  cleared when the object is made; nothing reads it
    u32   uFlags;                 // 0x18  where its block came from (a TTypeAcces; MEMTYPE_HIGH
                                  //       for txf / Cpyr / Cact / txf2)
    u32   uType;                  // 0x1C  e.g. 'ter '
    u32   uId;                    // 0x20  the object's id within its type (Resources_Get
                                  //       finds objects by type and id); for skalib's SAL and BNK
                                  //       objects, the animation slot
    u32   uSize;                  // 0x24  the data's (unpacked) size
    u32   aScriptRefs[3];         // 0x28  three byte-code scripts (RPN_RunScript), offsets
                                  //       into the last 'RPNS' object's data until Stream_Progress
                                  //       makes them pointers (DynObjScripts reads them so)
} TStreamData;
LAYOUT_ASSERT(TStreamData, 0x34);

// A type's handler: Stream_Progress hands it each finished object of its type, which it then owns.
typedef void (*LoadChunkCallbackPtr)(TStreamData* pStreamData);

int  Stream_RegisterLoadChunkCallback(int chunkType, LoadChunkCallbackPtr callbackPtr);
int  Stream_UnregisterLoadChunkCallback(int chunkType);
// Copies the object's data out and frees the object.
u32  Stream_StreamLoadFixedSize(TStreamData* pStreamData, u32 expectedSize, void* pInFillBuffer);
u32  Stream_StreamLoadVariableSize(TStreamData* pStreamData, void** ppFileData);    // the data, its size

// ---- the resource list (URes.c) ---------------------------------------------------------------

// The stream objects the game keeps once they are delivered (its resources), found by type and id.
// A fixed divider splits the list: default resources go on the head's side of it, a hole's on the
// tail's side, so the hole's can all be freed when it unloads.
typedef enum Resources_EResourceClass {
    RESOURCES_CLASS_DEFAULT,    // everything outside a hole's streaming
    RESOURCES_CLASS_HOLE        // what streams in for a hole (HoleLoader_vLoadQueuedHole)
} Resources_EResourceClass;

void Resources_InitModule(void);
// Sets the class Resources_Add adds under.
void Resources_vSetCurrentResourceClass(Resources_EResourceClass eClass);
void Resources_Add(TStreamData* pRes);
u8   Resources_IsAlreadyThere(TStreamData* pRes);
u8   Resources_IsIDRefAlreadyThere(u32 uType, u32 uId);
void Resources_Del(TStreamData* pRes);
void Resources_CloseModule(void);
void Resources_DelAllClassResources(Resources_EResourceClass eClass);
TStreamData* Resources_Get(u32 uType, u32 uId);     // NULL: none

// A chunk in a buffer of chunks (Resources_GetDataInBuffer): this header, then the data, then
// padding to 4 bytes.
typedef struct TChunkR {
    u32  uTag;                  // 0x0
    u32  uSize;                 // 0x4  the chunk's size, header included (before the padding)
    u32  uId;                   // 0x8
} TChunkR;
LAYOUT_ASSERT(TChunkR, 0xC);

void* Resources_GetDataInBuffer(u8* pBuffer, u32 uBuffSize, u32 uTag, u32 uId);
TChunkR* Resources_GetChunkInBuffer(u8* pBuffer, u32 uBuffSize, u32 uTag, u32 uId);   // NULL: none
void Resources_UpdateOldResourceTime(TStreamData* pRes);

// ---- fonts -----------------------------------------------------------------------------------


// A stop of a text color gradient (FO_CalcGradientColor).
typedef struct UFontStop {
    f32     fPos;                 // 0x00  where along the gradient (0..1) this color is reached
    GXColor color;                // 0x04
    f32     fInvSpan;             // 0x08  1 / the distance to the next stop
} UFontStop;                      // 0x0C

// The text settings: how the next string is drawn. Each queued string keeps its own copy
// (FO_vAddStringToDisplayList), linked through pNext. Positions and sizes are fractions of the text area.
typedef struct FO_SFontPacket {
    struct FO_SFontPacket* pNext; // 0x00  the next string queued on the same font
    f32   fGradientStart;         // 0x04  where the gradient across the text starts ...
    f32   fGradientEnd;           // 0x08  ... and ends
    f32   fGradientInvSpan;       // 0x0C  1 / (fGradientEnd - fGradientStart)
    s32   uGradientFlags;         // 0x10  FO_GRADIENT_*, 0: one color
    UFontStop aGradientStops[6];  // 0x14  the first five for the gradient across, the last two for
                                  //       the one down
    GXColor color;                // 0x5C  the color when nColor is FO_COLOR_CUSTOM
    s32   nAreaLeft;              // 0x60  } the part of the screen text is placed in, in whole
    s32   nAreaTop;               // 0x64  } screens (0, 0, 1, 1: all of it)
    s32   nAreaWidth;             // 0x68  }
    s32   nAreaHeight;            // 0x6C  }
    f32   fX;                     // 0x70  where the string is drawn
    f32   fY;                     // 0x74
    f32   fSpacingScale;          // 0x78  scales how far apart the characters are
    f32   fWidthScale;            // 0x7C
    f32   fHeightScale;           // 0x80
    f32   fUnreadScreenScaleX;    // 0x84
    f32   fScreenScaleY;          // 0x88  squeezes the text's whole area about the screen's middle
    f32   aWrapBox[4];            // 0x8C  the box word wrap fits text into: x, y, width, height
    s32   uTextFlags;             // 0x9C  FO_TEXT_*
    s32   nFont;                  // 0xA0  the font slot strings are drawn with
    s32   nColor;                 // 0xA4  the text color: an index into gFontColors or
                                  //       FO_COLOR_CUSTOM
    u8    bWordWrap;              // 0xA8  wrap the text in aWrapBox
    u8    unkA9[3];
    s32   bFixedPitch;            // 0xAC  every character is fFixedAdvance wide
    f32   fFixedAdvance;          // 0xB0
    f32   fLineSpacing;           // 0xB4  word-wrapped lines are this many font heights apart
                                  //       (1 normal; UI_SetTextLineSpacing)
    f32   fAngle;                 // 0xB8  turns the text about fX, fY (radians); 0: not turned
    f32   fAlignPointX;           // 0xBC  the point of the text, as fractions of its size, that
    f32   fAlignPointY;           // 0xC0  } FO_TEXT_ALIGN_POINT_X and _Y put at fX, fY
    s32   nShadowColor;           // 0xC4  the shadow's nColor
    GXColor shadowColor;          // 0xC8  the shadow's color
    f32   fShadowOffsetX;         // 0xCC  how far the shadow is moved from the text
    f32   fShadowOffsetY;         // 0xD0
    char* szText;                 // 0xD4  a queued string's copy of its text
} FO_SFontPacket;
LAYOUT_ASSERT(FO_SFontPacket, 0xD8);

// FO_SFontPacket.uGradientFlags.
#define FO_GRADIENT_ACROSS     1
#define FO_GRADIENT_DOWN       2
#define FO_GRADIENT_PER_GLYPH  4    // one color a character, the gradient's at its middle

// FO_SFontPacket.uTextFlags: how the text is drawn about fX, fY. Its left and top edges are on the
// point unless one of these says otherwise.
typedef enum FO_FTextMode {
    FO_TEXT_RIGHT = 0x1,            // the right edge on the point
    FO_TEXT_CENTER_X = 0x2,
    FO_TEXT_ALIGN_POINT_X = 0x4,    // the fraction fAlignPointX of the width on the point
    FO_TEXT_X_MASK = 0xFF,
    FO_TEXT_BOTTOM = 0x100,         // the bottom edge on the point
    FO_TEXT_CENTER_Y = 0x200,
    FO_TEXT_ALIGN_POINT_Y = 0x400,  // the fraction fAlignPointY of the height on the point
    FO_TEXT_Y_MASK = 0xFF00,
    FO_TEXT_SHADOW = 0x10000,       // a shadow drawn first
} FO_FTextMode;

// FO_SFontPacket.nColor: the packet's own color; the values below it pick one of gFontColors.
typedef enum FO_EColors {
    FO_COLOR_GRAY = 10,
    FO_COLOR_WHITE = 11,
    FO_COLOR_CUSTOM = 18,
    FO_NUM_COLORS
} FO_EColors;

// What FO_vAddStringToDisplayList does with a string (UFontState.nAddMode).
typedef enum FO_EAddMode {
    FO_ADD_QUEUED = 0,            // queues it for FO_vAddAllToDisplayList
    FO_ADD_AT_ONCE = 1            // draws it
} FO_EAddMode;

// UFont.c: the fonts' slots, the current text settings, and the calls that draw strings with them.
void FO_vInitModule(void);
void FO_vCloseModule(void);
s32  FO_FindFreeFontSlot(void);                 // the first free font slot, or -1
void FO_LoadFontIntoSlot(u32 uSlot, void* pData, s32 bUnused);
void FO_FreeFontInSlot(int nSlot);
FO_SFontPacket* FO_spGetCurrentPacket(void);    // the current text settings
void FO_vSetDefaultStates(void);
void FO_SetCurrentFont(s32 nFont);              // the slot of the font the next strings are drawn with
void FO_vSetCurrentAddMode(FO_EAddMode eAddMode_p);
FO_EAddMode FO_eGetCurrentAddMode(void);
void FO_SetScreenScale(f32 fScaleX, f32 fScaleY);
void FO_vSetCurrentSpacingScaleFactor(f32 fSpacingScaleFactor_p);
void FO_vSetCurrentScaleFactor(f32 fWidthScaleFactor_p, f32 fHeightScaleFactor_p);
void FO_SetWordWrap(s32 bWordWrap);
void FO_SetWordWrapBox(f32 fX, f32 fY, f32 fWidth, f32 fHeight);
void FO_vSetCurrentTextMode(FO_FTextMode flTextMode_p); // how the next strings are drawn
f32  FO_fGetStringSize(char* chpString_p);      // a string's width in the font of slot 4
void FO_vAddStringToDisplayList(f32 fPositionX_p, f32 fPositionY_p, char* chpString_p);
void FO_vAddAllToDisplayList(void);             // draws the queued strings
void FO_PackColor(const f32* vColor, u8* pOut); // packs an RGBA color into four bytes
void FO_vSetCurrentColorRGB(const f32* xColorVector_p);    // Target.c: draw text in this color

// The header of an 'sfn ' font stream object. A stream whose uFlags reads above 100 is stored
// little-endian; FO_spLoadFontFromStream swaps it in place.
typedef struct FO_SFontFileHeader {
    s32   nUnread1;               // 0x00
    u32   nUnread2;               // 0x04
    u16   nVersion;               // 0x08  200 and up: 12-byte glyph records, else 11
    u16   nGlyphs;                // 0x0A
    s32   uFlags;                 // 0x0C  FO_FONTFILE_*
    u8    unk10[3];
    s8    nLineHeight;            // 0x13  in 1/448ths of the text area's height
    s32   nGlyphsOffset;          // 0x14  where the glyph records are
    s32   nUnread3;               // 0x18
    s32   nBitmapOffset;          // 0x1C  where the bitmap is (an FO_SFontShape, then 4-bit texels)
} FO_SFontFileHeader;
LAYOUT_ASSERT(FO_SFontFileHeader, 0x20);

// FO_SFontFileHeader.uFlags: which glyph palette the font is drawn with (neither: 0).
#define FO_FONTFILE_PALETTE2     2
#define FO_FONTFILE_PALETTE1     4
#define FO_FONTFILE_PALETTE_MASK 6

// The glyph palettes (gFontPaletteColors), and the values of a texel.
#define FO_NUM_PALETTES       3
#define FO_NUM_PALETTE_COLORS 16

// A glyph record as the stream stores it, copied 0x10 bytes at a time.
// Multi-byte values are little-endian bytes.
typedef struct FO_SFontCharacter {
    u8    aCode[2];               // 0x00  the character code
    u8    nWidth;                 // 0x02  in texels
    u8    nHeight;                // 0x03
    u8    aX[2];                  // 0x04  where it sits in the bitmap
    u8    aY[2];                  // 0x06
    s8    nAdvance;               // 0x08  how far on the next character is (1/512ths)
    s8    nOffsetX;               // 0x09  where the glyph sits from its character's place (1/512ths)
    s8    nOffsetY;               // 0x0A  (1/448ths)
    u8    unkB[0x10 - 0xB];
} FO_SFontCharacter;
LAYOUT_ASSERT(FO_SFontCharacter, 0x10);

// The bitmap's header in the stream. Little-endian.
typedef struct FO_SFontShape {
    u8    unk0[4];
    s16   nWidth;                 // 0x04  in texels
    s16   nHeight;                // 0x06
    s16   nUnread1;               // 0x08
    s16   nUnread2;               // 0x0A
    s16   nUnread3;               // 0x0C
    s16   nUnread4;               // 0x0E
} FO_SFontShape;
LAYOUT_ASSERT(FO_SFontShape, 0x10);

// Two 4-bit texels of a C4 texture.
typedef struct FO_SFontTexturePixel {
    u8    nFirst : 4;
    u8    nSecond : 4;
} FO_SFontTexturePixel;

// A glyph of a loaded font. Sizes are fractions of the text area (a 512 x 448 screen).
typedef struct FO_SFontCharacterExtra {
    f32   fWidth;                 // 0x00
    f32   fHeight;                // 0x04
    f32   fU0;                    // 0x08  its texture coordinates in the font's bitmap
    f32   fU1;                    // 0x0C
    f32   fV0;                    // 0x10
    f32   fV1;                    // 0x14
    f32   fAdvance;               // 0x18  how far on the next character is
    f32   fOffsetX;               // 0x1C  where it sits from its character's place
    f32   fOffsetY;               // 0x20
    FO_SFontCharacter* pRec;      // 0x24  its record
} FO_SFontCharacterExtra;
LAYOUT_ASSERT(FO_SFontCharacterExtra, 0x28);

// A loaded font, from an 'sfn ' stream object (FO_spLoadFontFromStream). Its glyph records and
// glyphs follow it in the same block.
typedef struct FO_SFont {
    f32   fLineHeight;            // 0x00  as a fraction of the text area's height
    s32   nUnread1;               // 0x04
    u8    unk8[0xC - 0x8];
    FO_SFontCharacterExtra* apGlyphs[256]; // 0x0C  by character code; NULL: the font has no such glyph
    FO_SFontCharacter* pRecs;              // 0x40C
    FO_SFontCharacterExtra* pGlyphs;       // 0x410
    u8    unk414[0x418 - 0x414];
    s32   nSaved;                 // 0x418  drawing a string saves it and puts it back; nothing else
                                  //        touches it
    FO_SFontShape bitmap;         // 0x41C
    s32   nUnread2;               // 0x42C
    s32   nUnread3;               // 0x430
    s32   nUnreadWidth1;          // 0x434
    s32   nUnreadWidth2;          // 0x438
    s32   nUnreadHeight;          // 0x43C
    GXTexObj tex;                 // 0x440
    s32   nPalette;               // 0x460  its glyph palette
    u32   uUnread;                // 0x464  UFontState.aUnreadPaletteWords's value for its palette
    u8    unk468[0x46C - 0x468];
    s32   nUnreadGlyphsDrawn;     // 0x46C  glyphs drawn since FO_InitFontTexture
    void* pTexels;                // 0x470  the texture's 4-bit texels, freed with the font
    s32   nDrawMode;              // 0x474  FO_DrawMode
} FO_SFont;
LAYOUT_ASSERT(FO_SFont, 0x478);

// How a font's glyphs are drawn (FO_SFont.nDrawMode).
typedef enum FO_DrawMode {
    FO_DRAW_PLAIN = 0,
    FO_DRAW_TURNED = 1            // the text is turned or has a gradient
} FO_DrawMode;

// UFont.c's state.
#define UFONT_NUM_FONTS 6           // font slots
#define UFONT_MAX_QUEUED_STRINGS 50
#define UFONT_QUEUED_TEXT_SIZE 500  // room for the queued strings' text, in bytes
typedef struct UFontState {
    u32   aUnreadPaletteWords[FO_NUM_PALETTES]; // 0x00  one per palette; nothing sets them
    GXTlutObj aTluts[FO_NUM_PALETTES];      // 0x0C  the glyph palettes' GX objects
    u8    unk30[0x40 - 0x30];
    u16   aaPalettes[FO_NUM_PALETTES][FO_NUM_PALETTE_COLORS];   // 0x40  GX_TL_IA8 (alpha << 8 |
                                                                //       intensity)
    FO_SFont* apFonts[UFONT_NUM_FONTS];     // 0xA0  loaded fonts; NULL: a free slot
    FO_SFontPacket* apQueue[UFONT_NUM_FONTS];   // 0xB8  each font's queued strings, newest first
    FO_SFontPacket* pQueuePool;   // 0xD0  room for UFONT_MAX_QUEUED_STRINGS queued strings
    FO_SFontPacket* pQueueNext;   // 0xD4  the pool's next free entry
    u8    unkD8[0xE0 - 0xD8];
    FO_SFontPacket ctx;           // 0xE0  the current settings
    FO_EAddMode nAddMode;         // 0x1B8
    char* pStrings;               // 0x1BC  the queued strings' text
    char* pStringNext;            // 0x1C0  where the next one's text goes
    u8    unk1C4[0x1E0 - 0x1C4];
} UFontState;
LAYOUT_ASSERT(UFontState, 0x1E0);

extern UFontState* gpUFontState;

// LLFont.c: the font renderer UFont.c draws through. A font is a loaded 'sfn ' stream object.
FO_SFont* FO_spLoadFontFromStream(void* pData, UFontState* pState);
void FO_InitPalettes(UFontState* pState);
void FO_ClosePalettes_Empty(UFontState* pState);
void FO_vFreeFont(FO_SFont* spFont_p);
void FO_SetGXFontContext(void);         // set GX up for text (saves the viewport and projection)
void FO_RestoreGXFontContext(void);     // put the saved viewport and projection back
void FO_InitFontTexture(FO_SFont* pFont, UFontState* pState);
void FO_vAddPacketToFontSequence(FO_SFont* spFont_p, FO_SFontPacket* spPacket_p, char* chpOverString_p);
void FO_vFlushText(FO_SFont* spFont);   // once a font's strings are drawn: empty
f32  FO_fComputeStringSize(FO_SFont* spFont_p, FO_SFontPacket* spPacket_p, char* chpString_p); // the width
extern u32 gFontColors[FO_NUM_COLORS];  // the text colors, a GXColor's bytes, by FO_SFontPacket.nColor
void FO_ResetDrawMode(FO_SFont* pFont);

// ---- controller input ------------------------------------------------------------------------

// One controller as the pad library reads it (12 bytes a pad, filled by PADRead). The sticks are
// -128..127 with y growing upwards, the triggers and analog buttons 0..255.
typedef struct PADStatus {
    u16 button;                   // 0x00  the buttons held (PAD_BUTTON_* in pad.h)
    s8  stickX;                   // 0x02  the main stick
    s8  stickY;                   // 0x03
    s8  substickX;                // 0x04  the C stick
    s8  substickY;                // 0x05
    u8  triggerLeft;              // 0x06
    u8  triggerRight;             // 0x07
    u8  analogA;                  // 0x08
    u8  analogB;                  // 0x09
    s8  err;                      // 0x0A  PAD_ERR_* (pad.h)
} PADStatus;
LAYOUT_ASSERT(PADStatus, 0xC);

#define INPUT_NUM_PADS 4          // the controller ports

#define INPUT_STICK_CENTER 0x80   // a stick axis at rest (Controller_StickInfo)

// A pad's sticks and triggers rescaled to 0-255 with a dead zone of 15 (Input_vUpdate). A stick's y
// grows as it is pulled back.
typedef struct Controller_StickInfo {
    u8  nSubStickX;               // 0x00  the C stick
    u8  nSubStickY;               // 0x01
    u8  nStickX;                  // 0x02  the main stick
    u8  nStickY;                  // 0x03
    u8  nTriggerL;                // 0x04
    u8  nTriggerR;                // 0x05
} Controller_StickInfo;

// A pad's rumble.
typedef struct PadRumble {
    u8  bOn;                      // 0x00  the pad may rumble: the game options' vibration setting
                                  //       (Input_vSetVibrationStatus)
    u8  bAllowed;                 // 0x01  also needed to rumble; set for every pad at start-up and
                                  //       never cleared
    s16 nFrames;                  // 0x02  0 while the motor is off, else frames since it started
                                  //       plus 1; Input_vUpdate stops it past 60
} PadRumble;

// LLInput_Gc.c's state (gControllers): the four pads.
typedef struct Controllers {
    u8  bStickAsDpad;             // 0x00  the main stick also presses the D-pad (Input_vEmulateDPad)
    u32 uConnected;               // 0x04  the pads plugged in, one bit a pad: PAD_CHAN0_BIT >> n
    PADStatus aStatus[INPUT_NUM_PADS];   // 0x08  what PADRead last read
    Controller_StickInfo aStickInfo[INPUT_NUM_PADS];   // 0x38
    u32 auButtons[INPUT_NUM_PADS];       // 0x50  held << 16 | pressed this frame (Input_ReadControlPad)
    u32 auHeld[INPUT_NUM_PADS];          // 0x60  the buttons held at the last read
    PadRumble aRumble[INPUT_NUM_PADS];   // 0x70
    s8  uRead;                    // 0x80  the pads this frame's read settled (read, or found
                                  //       unplugged), one bit a pad: 1 << n
} Controllers;
LAYOUT_ASSERT(Controllers, 0x84);

// RenderAccessors.c: the depth and alpha test setters and the call that hands them to GX (its
// viewport getters are in camera.h).
void RenderState_Flush(void);
void DS_vSetZBufferMode(DS_ECompareFunctions eZBufferMode);
void DS_vEnableZBufferUpdate(int bZBufferUpdate);
void DS_vSetAlphaTestMode(int bAlphaTestEnable, DS_ECompareFunctions eAlphaMode, int nAlphaRefValue);

// GoTerrain.c: more setters, whose values RenderState_Flush hands to GX.
void RenderState_SetConstantAlphaOn(u8 bOn);
void RenderState_SetConstantAlpha(u8 nAlpha);
void RenderState_SetBlendFactors(int nBlendSrc, int nBlendDst);     // GX_BL_*
void RenderState_SetClipMode(int nClipMode);    // GX_CLIP_*
void RenderState_SetFogStart(f32 fStart);
void RenderState_SetFogEnd(f32 fEnd);
void RenderState_SetFogColor(u8 nRed, u8 nGreen, u8 nBlue);

// LLInput_Gc.c: the four controllers.
extern Controllers gControllers;
void Input_vInitOnce(void);
int  Input_iInitModule(void);                   // start the pad library, clear the pads' state
void Input_vCloseOnce(void);                    // stop every pad's rumble
u32  Input_iGetPadType(int joyPad);             // the device type on a port (SI_GC_* in pad.h)
u8   Input_bDoesPadExist(int joyPad);           // a controller the game takes is plugged in
void Input_vEmulateDPad(u8 emulate);            // the main stick also presses the D-pad
void Input_vVibrateBuzz(int joyPad, int vibOn);         // rumble at full strength, or off
void Input_vVibrateWave(int joyPad, int vibRate);       // rumble at a strength 0-255
void Input_vStopVibration(int joyPad);                  // rumble off
void Input_vSetVibrationStatus(int joyPad, int vibOn);  // the pad may rumble or not
void Input_vUpdate(void);                       // read the controllers, once a frame
Controller_StickInfo* Input_sGetStickInfo(int joyPad);  // the pad's sticks and triggers, 0-255
u32  Input_ReadControlPad(int joyPad);          // buttons: held << 16 | pressed this frame
void RenderState_SetDrawFlags(int uFlags);     // DS_DRAW_*
// A screen quad: PR_vFillVerticesWith2DRect fills its corners, PR_vSetCurrentColor sets
// its color (four floats), PR_vAddPrimsToDisplayList draws it as PR_RECTANGLES.
void PR_vSetCurrentColor(const f32* xColor_p);
void PR_vSetDefaultCurrentColor(void);  // GoRenderCtx_Gc.c: the default vertex color
void PR_vFillVerticesWith2DRect(f32* xpVertices_p, f32* xpUVs_p, f32 fRectLeft_p, f32 fRectTop_p,
                                f32 fRectRight_p, f32 fRectBottom_p);
void PR_vSetCurrentUsage(PR_EUsage eUsage_p);
// LLVideo.c's render helpers (the movies and the menus draw pictures with them).
void RenderState_SetScissor(int nLeft, int nTop, int nRight, int nBottom);  // both edges inclusive
void RenderState_SetPicture(struct LLPict* pPict);           // texture the next draw with pPict
void RenderView_MakePictUV(f32* pUV, struct LLPict* pPict);  // a quad's UVs covering pPict
void FO_vSetCurrentColor(FO_EColors eColorID_p);   // the next strings' color
void ScreenClear_DarkenScreen(u8 bFade);    // ScreenClear.c: a black quad over 1, 2 or 30 frames

// LLInput.c: the game's own buttons, each with a pad button mask in gInputButtonMap (Input_uiMap). The
// numbers missing here are in the table too, but no code asks for them. Nothing starts GS_GREEN,
// GS_KNEE_CAM or GS_GREEN_MORPH, so the buttons marked with them do nothing in play.
typedef enum InputButton {
    INPUT_ANY = 0,              // any button
    INPUT_GREEN_CAM = 2,        // } GS_GREEN: either one held keeps the green camera
    INPUT_GREEN_CAM_ALT = 3,    // }
    INPUT_KNEE_CAM_ZOOM = 4,    // GS_KNEE_CAM: held, the camera zooms in
    INPUT_REVERSE_PUTT = 5,     // held: the reverse putt view, on a putt
    INPUT_RESET_SHOT = 6,       // plan the shot again
    INPUT_ELEVATOR_CAM = 7,     // held: stay in the elevator camera
    INPUT_ZOOM_CAM = 8,         // held: the zoom camera; tapped: the mid-hole flyover
    INPUT_NEXT_CLUB = 9,        // the next club
    INPUT_PREV_CLUB = 10,       // the previous club
    INPUT_AIM_LEFT = 11,        // } move the aim point
    INPUT_AIM_RIGHT = 12,       // }
    INPUT_AIM_FORWARD = 13,     // }
    INPUT_AIM_BACK = 14,        // }
    INPUT_KNEE_CAM = 19,        // GS_KNEE_CAM: held, the knee camera stays
    INPUT_DOUBLE_TIME = 22,     // } held while the ball flies: the game runs faster or slower
    INPUT_HALF_TIME = 23,       // }
    INPUT_REPLAY = 24,          // watch the shot again
    INPUT_MULLIGAN = 25,        // take the shot back
    INPUT_PLACE_BALL_LEFT = 26, // } move the spot the ball is placed at (nothing in speed golf's run)
    INPUT_PLACE_BALL_RIGHT = 27,    // }
    INPUT_PLACE_BALL_FORWARD = 28,  // }
    INPUT_PLACE_BALL_BACK = 29, // }
    INPUT_SHOT_TYPE = 30,       // the next shot type
    INPUT_POWER_BOOST = 31,     // tapped in the backswing: more power
    INPUT_SPIN = 32,            // tapped after impact: more spin; held in play: GUI_SendButtonHeld
    INPUT_DROP_BALL = 35,       // place the ball; in speed golf, stop it
    INPUT_RUN_PACE = 36,        // tapped in speed golf: run faster
    INPUT_BACK_TO_TEE = 37,     // in speed golf: start the hole again
    INPUT_GREEN_MORPH = 46,     // GS_GREEN_MORPH: held, the putt-line view from behind the ball
    INPUT_ALT_SWING_CAM = 47,   // tapped: the next swing camera; held: the elevator camera. With
                                // bTargetCycling: the next target
    INPUT_GREEN_MORPH_FROM_PIN = 48,    // GS_GREEN_MORPH: held, the same from behind the pin
    INPUT_GREEN_ORBIT_PLUS = 49,    // } GS_GREEN_MORPH: turn the view round
    INPUT_GREEN_ORBIT_MINUS = 50,   // }
    INPUT_GOLFER_TURN_PLUS = 51,    // } turn the golfer on the create-a-player screen
    INPUT_GOLFER_TURN_MINUS = 52,   // }
    INPUT_GOLFER_ZOOM = 53,     // held: move in on the golfer
    INPUT_NUM_BUTTONS = 58
} InputButton;

void Input_vSelectControlSet(s8 set);                   // the row of gInputButtonMap to use
// The pad mask of button Button (InputButton), for the held or the pressed half of Input_ReadControlPad.
u32  Input_uiMap(u32 Button, u8 held);
extern s8   gInputControlSet;           // the row of gInputButtonMap in use
extern u32  gInputButtonMap[][INPUT_NUM_BUTTONS];
u8   Input_AnyPadPressed(u32 whichbutton);              // any pad has one of these buttons (0: any)
void Input_vStopAllVibration(void);                     // every pad's rumble off

// ---- events, sound, effects ------------------------------------------------------------------

// A sound session's numbers (AudSession.c Aud_InitSession, Aud_ExitSession). AUD_SESSION_ROUND and
// AUD_SESSION_COURSE(0) are both 1: only the subsession tells them apart.
#define AUD_SESSION_FRONT_END   0
#define AUD_SESSION_ROUND       1           // a round starting, before its first hole is loaded
#define AUD_SESSION_COURSE(nCourse) ((nCourse) + 1)     // a hole of that course
// Its subsession: how much of the sound starts or ends with it. Nothing reads it as one ends.
#define AUD_SUBSESSION_ALL      0           // everything: starting one drops bank 0 too
#define AUD_SUBSESSION_PART     1           // part of it (a hole): starting one keeps bank 0

int  Gaud_InitOnce(void);              // GameAudio.c: start-up, through Gaud_ReInit; returns 1
void Gaud_Cycle(void);                 // GameAudio.c: once a frame, the engine and the queued commentary
u8   DiscError_WaitForDrive(void);      // DiscErrorMessages.c: show the disc-error screen while the
                                        // drive reports a problem; 1: it was shown

void Character_PrepareForRendering(int whichPlayer);
void LLMath_Scale3(f32 Amul, f32* A, f32* dest);    // dest = A x Amul (x, y, z)

void GameEffects_SetHalfTime(u8 on, int ePlayerID);
void GameEffects_SetDoubleTime(u8 on, int ePlayerID);
u8   GameEffects_IsGameBreakerOn(void);
// The events EVENT_Trigger takes, rows of event.c's table.
typedef enum EVENTID_e {
    kEventID_BeginHole = 0,                     // GM_InitForHole; for EVENT_NO_PLAYER
    kEventID_EndHole = 1,                       // GM_EndOfGolferTurn_HoleFinished
    kEventID_RestartHole = 2,                   // from the menu
    kEventID_BeginTurn = 3,                     // a player steps up to the ball (STATEFUNC_PreShotInit)
    kEventID_EndTurn = 4,                       // GM_EndOfGolferTurn
    kEventID_EndGame = 5,                       // the game is over, or the lessons are left
    kEventID_ShotSetup = 6,                     // STATEFUNC_ShotSetupInit
    kEventID_PreSwing = 7,                      // STATEFUNC_SwingInit
    kEventID_Delay = 8,                         // never fired
    kEventID_PracticeSwing = 9,                 // a backswing is given up (Swing.c)
    kEventID_HitBall = 10,                      // the ball is struck
    kEventID_SwingDone = 11,                    // the golfer starts to hold a clip's last pose
    kEventID_BallBounce = 12,                   // never fired
    kEventID_NextClub = 13,                     // the next club, toward the driver
    kEventID_PrevClub = 14,                     // toward the putter
    kEventID_NextShotType = 15,
    kEventID_PrevStance = 16,                   // never fired
    kEventID_NextStance = 17,                   // never fired
    kEventID_RotateLeft = 18,
    kEventID_RotateRight = 19,
    kEventID_MoveTargetForward = 20,
    kEventID_MoveTargetBack = 21,
    kEventID_PlaceBallRotateLeft = 22,          // } the ball is being placed: its point moves left,
    kEventID_PlaceBallRotateRight = 23,         // } right,
    kEventID_PlaceBallMoveTargetForward = 24,   // } forward
    kEventID_PlaceBallMoveTargetBack = 25,      // } or back
    kEventID_Idle = 26,                         // once a second of game time; for EVENT_NO_PLAYER
    kEventID_BallMoving = 27,                   // never fired
    kEventID_TopOfArc = 28,                     // the ball starts to come down
    kEventID_FirstBounce = 29,                  // the first bounce of a ball in flight on a solid surface
    kEventID_NonFirstBounce = 30,               // never fired
    kEventID_LastBounceForSpinna = 31,          // straight after that: the player's spin is used up
    kEventID_BallStop = 32,                     // the ball has come to rest, in the cup or not
    kEventID_InHole = 33,                       // the ball is in the cup
    kEventID_OutOfBounds = 34,                  // the ball is out of bounds or in water
    kEventID_Collision = 35,                    // the ball hits the ground
    kEventID_CollisionObject = 36,              // the ball hits a course object
    kEventID_CollisionTree = 37,                // the ball hits part of a tree; one of the two above follows
    kEventID_CollisionPin = 38,                 // the ball hits the flagstick
    kEventID_CollisionActor = 39,               // the ball hits a dynamic object
    kEventID_BreaklineDone = 40,                // the ball laying a break line has stopped or is at the pin
    kEventID_BreaklinePassedCup = 41,           // that ball gets no nearer the pin, or has stopped
    kEventID_PlayerEmotionUpdated = 42,         // the golfer's morph state and the crowd follow the emotion
    kEventID_SpinWindowFinished = 43,           // a putt is struck
    kEventID_BeganBackswing = 44,               // a human starts the backswing
    kEventID_TappaTappaTappa = 45,              // a power boost is tapped in
    kEventID_SpinnaSpinnaSpinna = 46,           // the spin button is tapped after the hit
    kEventID_BeganDownSwing = 47,               // the downswing starts
    kEventID_StartCameraZoom = 48,              // the camera zooms to the aim point
    kEventID_EndCameraZoom = 49,                // it is there, or the zoom is over
    kEventID_StartMatrixCam = 50,               // the golfer is frozen at impact
    kEventID_EndMatrixCam = 51,
    kEventID_3ShotSwingStarted = 52,            // never fired
    kEventID_SlowMotionStart = 53,              // half time, or super slow motion at a rate below 1
    kEventID_SlowMotionEnd = 54,
    kEventID_FastMotionStart = 55,              // double time, or super slow motion at 1 or above
    kEventID_FastMotionEnd = 56,
    kEventID_StartSuperZoomCam = 57,            // the golfer is frozen at impact
    kEventID_EndSuperZoomCam = 58,
    kEventID_SpecialSwingEnded = 59,            // value 1: a special swing is over; 0: there was none (the
                                                // ball is hit without, or a replay's swing is over)
    kEventID_BallPredictionDone = 60,           // the look-ahead ball has come to the end of the shot
    kEventID_ScriptedGameBreakerStarted = 61,   // also as a pause of one ends (GameEffects.c)
    kEventID_ScriptedGameBreakerEnd = 62,       // also as it is paused
    kEventID_PredictedGameBreakerStarted = 63,
    kEventID_PredictedGameBreakerEnd = 64,
    kEventID_LeaderboardDisplay = 65,           // a mode's own scorecard is shown; for EVENT_NO_PLAYER
    kEventID_UnlockedNewCharacter = 66,         // } for the number of the profile
    kEventID_UnlockedNewCourse = 67,            // }
    kEventID_SpeedgolfReady = 68,               // the countdown to speed golf starts
    kEventID_SpeedgolfGo = 69,                  // speed golf starts
    kEventID_ScoreCardDone = 70,                // the end-of-hole scorecard was closed
    kEventID_AnimationSkinReset = 71,           // never fired
    kEventID_NewAnimationPlayed = 72,           // a golfer starts a clip; value: an eIGSkaStates
    kEventID_EstimatedBallFirstBounce = 73,     // the look-ahead ball hits something for the first time;
                                                // value: always 1
    kEventID_FlyByEvent = 74,                   // a flyover of the hole starts
    kEventID_BallHitDelayed = 75,               // 48 frames after the hit, the ball still moving
    kEventID_NUMEVENTS = 76
} EVENTID_e;
#define EVENT_NO_PLAYER 0xFF    // the player of an event that is no one player's (SitDev_QueueEvent takes
                                // it as player 0)
// A row of event.c's table. position_p: the ball, a position, or NULL. value: for the events of a player's
// ball (kEventID_HitBall, kEventID_TopOfArc to kEventID_CollisionActor) 1 in play, 0 for a ball that is only
// simulated (Physics_SetSimulating); for other events -1 or 0, unless the event says more.
typedef void (*EventHandler)(int PlayerID, EVENTID_e eventID, void* position_p, int value);
// Runs the event's handler (gEventHandlers) with the same arguments.
void EVENT_Trigger(int PlayerID, EVENTID_e eventID, void* position_p, int value);
void EVENT_InitForGame(void);
void GUI_ClubSelected(void);

void Gaud_StopShotClock(void);
void Gaud_InitTopOfArcBuildup(void);
void Gaud_ExitTopOfArcBuildup(void);
void Gaud_MoneyAward(void);
void Gaud_BullsEye(void);
void Gaud_ScoreInRing(void);
void Gaud_TargetClosedOut(void);
// Whether the crowd goes on following the ball after a reaction (Gaud_InitCrowdReactionSound), with its
// build-up as the ball rolls near the hole.
typedef enum ECrowdReacSit {
    CROWD_REACSIT_KEEP_FOLLOWING = 0,   // as a hole starts or the ball is hit
    CROWD_REACSIT_STOP_FOLLOWING = 1    // any other reaction
} ECrowdReacSit;
void Gaud_InitCrowdReactionSound(int varRangeID, ECrowdReacSit sit);
void Gaud_OnScoreCard(u8 on, u8 bMusic);
// The two kinds of sound the long-drive contests have (Gaud_LongDriveUi_Play's script).
enum {
    LONGDRIVEUI_TRACK = 0,      // a variation set of one of the tracks; Gaud_LongDriveUi_Stop stops it
    LONGDRIVEUI_STEP = 1        // a step of the stepped sound
};
void Gaud_LongDriveUi_Play(s32 script, int track, int range, int loop, int pan);
void Gaud_LongDriveUi_Stop(s32 script, int track, int range);
// What a new commentary line does when one is already playing (Gaud_StartComment's mode). The sound
// engine plays any stream by these modes, the music too.
typedef enum TCommentPlayMode {
    COMMENT_PLAY_NEXT = 0,      // plays when the other ends
    COMMENT_PLAY_IF_IDLE = 1,   // is dropped, and so is any line waiting
    COMMENT_PLAY_NOW = 2        // cuts the other off
} TCommentPlayMode;
typedef TCommentPlayMode EStmPlayMode;      // the same modes for any stream (Stm_SetStream)
void Gaud_StartComment(u8 playlist, u16 commentID, TCommentPlayMode mode);
void Gaud_StopComment(void);
void Gaud_SetSfxLevel(f32 attn);            // } attn: 0.2 x the option's level
void Gaud_SetCommentLevel(f32 attn);        // }
void Gaud_SetMusicLevel(f32 attn);          // }
void LLMath_CopyVec3(const f32* src, f32* dest); // GoShaderObject_Rain_Gc.c: copy three floats
void Gaud_StartRegularComment(u16 commentID, TCommentPlayMode mode);    // SitDevTrigger.c
// The EA Sports Bio, game side (EASportsBio.c)
void EASBio_SetGamePlayState(u8 bInGamePlay);
void EASBio_IncrementGamesWon(u32 nCount);
void EASBio_SetCurrentGameWon(u8 bWon);
u8   EASBio_IsCurrentGameWon(void);
void EASBio_RegisterStreamClients(void);
void EASBio_UnregisterStreamClients(void);

// LLTexGrp.c
void TG_vSetCurrentTextureGroupClass(TG_ETextureGroupClass eClass);
void TG_vFreeClassTextureGroups(TG_ETextureGroupClass eClass);
void TG_vRegisterStreamClients(void);
void TG_vUnregisterStreamClients(void);
void TG_vInitModule(void);
void TG_vCloseModule(void);
void TG_vFreeAllTextureGroups(void);
void TG_vSetCurrentReferenceID(int iCurrentReferenceID_p);
void TG_vEnableReferenceIDManagement(u8 boEnableReferenceIDMgt_p);

#endif
