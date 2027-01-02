// platform.h: the C library and GameCube system library functions the game calls, declared once,
// and compile-time layout checks. game_types.h has the base types.
//
// Layout checks: LAYOUT_ASSERT(Type, size) states a shared struct's size. The sizes are the
// GameCube's 32-bit layouts (4-byte pointers).

#ifndef PLATFORM_H
#define PLATFORM_H

#include "game_types.h"

// A compile-time check that costs no code or data: a typedef'd array whose size is -1 when cond is
// false.
#define TW_CONCAT_(a, b) a##b
#define TW_CONCAT(a, b)  TW_CONCAT_(a, b)
#define STATIC_ASSERT(cond, name) typedef char TW_CONCAT(tw_assert_, name)[(cond) ? 1 : -1]

#define LAYOUT_ASSERT(type, size) STATIC_ASSERT(sizeof(type) == (size), type)

// Where a struct's member starts, in bytes.
#ifndef offsetof
#define offsetof(type, member) ((u32)&((type*)0)->member)
#endif

// ---- the C library --------------------------------------------------------------------

#include <stdarg.h>
void*  memcpy(void* pDst, const void* pSrc, u32 uLen);
void*  memmove(void* pDst, const void* pSrc, u32 uLen);
void*  memset(void* pDst, int nValue, u32 uLen);
int    memcmp(const void* pA, const void* pB, u32 uLen);
u32    strlen(const char* p);
char*  strcpy(char* pDst, const char* pSrc);
char*  strncpy(char* pDst, const char* pSrc, u32 uLen);
char*  strcat(char* pDst, const char* pSrc);
int    strcmp(const char* a, const char* b);
int    strncmp(const char* a, const char* b, u32 uLen);
int    stricmp(const char* a, const char* b);   // strcmp ignoring case
char*  strstr(const char* pStr, const char* pFind);
char*  strchr(const char* pStr, int c);
char*  strtok(char* pStr, const char* pDelim);
int    atoi(const char* p);
int    isspace(int c);
int    sprintf(char* pBuf, const char* pFmt, ...);
int    snprintf(char* pBuf, u32 uLen, const char* pFmt, ...);
int    vsprintf(char* pBuf, const char* pFmt, va_list args);
int    printf(const char* pFmt, ...);
int    sscanf(const char* pStr, const char* pFmt, ...);
double atan(double x);
double sin(double x);
double cos(double x);
double tan(double x);
double fabs(double x);
double floor(double x);
double fmod(double x, double m);
// MSL's NaN and infinity (one float each). fake match: declared unsized,
// as MSL does, so they are reached with lis/lfs although they live in .sdata.
extern f32 __float_nan[];
extern f32 __float_huge[];
#define TW_NAN      (__float_nan[0])
#define TW_INFINITY (__float_huge[0])

// ---- the GameCube OS library ------------------------------------------------------------------

typedef struct OSCalendarTime {
    s32 nSec;                  // 0x00  0-59
    s32 nMin;                   // 0x04  0-59
    s32 nHour;                  // 0x08  0-23
    s32 nMday;                  // 0x0C
    s32 nMon;                   // 0x10
    s32 nYear;                  // 0x14
    s32 nWday;                  // 0x18
    s32 nYday;                  // 0x1C
    s32 nMsec;                  // 0x20
    s32 nUsec;                  // 0x24
} OSCalendarTime;
LAYOUT_ASSERT(OSCalendarTime, 0x28);

s64  OSGetTime(void);           // the time base, in ticks
void OSTicksToCalendarTime(s64 nTicks, OSCalendarTime* pTime);
u32  OSGetTick(void);           // the low 32 bits of the time base
// Time-base ticks in a millisecond: the time base runs at a quarter of the bus clock.
#define OS_TICKS_PER_MS (*(u32*)0x800000F8 / 4 / 1000)
void OSReport(const char* pFmt, ...);   // debug print (nothing in the retail build)
void OSPanic(const char* pFile, int nLine, const char* pFmt, ...);   // print and halt
int  OSEnableInterrupts(void);
int  OSGetResetButtonState(void);  // the console's reset button is held
#define OS_RESET_RESTART    0   // restart the game
#define OS_RESET_HOTRESET   1   // restart the console
// Reset the console: nReset an OS_RESET_ value or 2, shut down; bForceMenu: to the system menu.
void OSResetSystem(int nReset, u32 uResetCode, int bForceMenu);

// Threads wait on a queue; a mutex is owned by one thread, a semaphore counts.
typedef struct OSThread {
    f64  unk0[0x318 / 8];       // opaque; f64 for its 8-byte alignment
} OSThread;                   // a thread (0x318 bytes; LLFileIO_Gc.c's reader is one)
#define OS_THREAD_ATTR_DETACH 0x0001    // uAttr: no other thread waits for it to end
int  OSCreateThread(OSThread* pThread, void* (*pfnMain)(void* pArg), void* pArg, void* pStackTop,
                    u32 uStackSize, s32 nPriority, u16 uAttr);
s32  OSResumeThread(OSThread* pThread);
s32  OSCheckActiveThreads(void);

typedef struct OSThreadQueue {
    struct OSThread* pHead;     // 0x00
    struct OSThread* pTail;     // 0x04
} OSThreadQueue;
LAYOUT_ASSERT(OSThreadQueue, 0x8);

typedef struct OSMutexLink {
    struct OSMutex* pNext;      // 0x00
    struct OSMutex* pPrev;      // 0x04
} OSMutexLink;
LAYOUT_ASSERT(OSMutexLink, 0x8);

typedef struct OSMutex {
    OSThreadQueue    queue;     // 0x00  threads waiting for it
    struct OSThread* pThread;   // 0x08  the owner
    s32              nCount;    // 0x0C  how many times the owner has locked it
    OSMutexLink      link;      // 0x10
} OSMutex;
LAYOUT_ASSERT(OSMutex, 0x18);

typedef struct OSSemaphore {
    s32           nCount;       // 0x00
    OSThreadQueue queue;        // 0x04
} OSSemaphore;
LAYOUT_ASSERT(OSSemaphore, 0xC);

void OSInitMutex(OSMutex* pMutex);
void OSLockMutex(OSMutex* pMutex);
void OSUnlockMutex(OSMutex* pMutex);
void OSInitSemaphore(OSSemaphore* pSem, s32 nCount);
s32  OSWaitSemaphore(OSSemaphore* pSem);
s32  OSSignalSemaphore(OSSemaphore* pSem);

// ---- the GameCube video interface (VI) --------------------------------------------------------

struct GXRenderModeObj;
void VIInit(void);
void VIConfigure(struct GXRenderModeObj* pMode);
void VISetNextFrameBuffer(void* pBuf);
void VISetPostRetraceCallback(void (*pCallback)(u32 nRetrace));
u32  VIGetNextField(void);
// The console's TV format.
#define VI_NTSC 0
#define VI_PAL  1
#define VI_MPAL 2
int  VIGetTvFormat(void);
void VISetBlack(int bBlack);
void VIFlush(void);
void VIWaitForRetrace(void);

// ---- the GameCube audio library (AX) and its effects (AXFX) ------------------------------------
// An effect is its settings after the library's working state; the game fills in the settings
// (AudReverb.c) and hands the whole block to the library.

typedef void (*AXAuxCallback)(void* pData, void* pContext);

typedef struct AXFX_DELAY {
    u8   work[0x3C];            // 0x00  the library's working state
    u32  auDelay[3];            // 0x3C  per channel (left, right, surround): the delay, ms
    u32  auFeedback[3];         // 0x48  per channel: the feedback, percent
    u32  auOutput[3];           // 0x54  per channel: the output level, percent
} AXFX_DELAY;
LAYOUT_ASSERT(AXFX_DELAY, 0x60);

typedef struct AXFX_REVERBHI {
    u8   work[0x1C4];           // 0x000 the library's working state
    u8   bTempDisable;          // 0x1C4
    f32  fColoration;           // 0x1C8
    f32  fMix;                  // 0x1CC
    f32  fTime;                 // 0x1D0 the reverb's length, seconds
    f32  fDamping;              // 0x1D4
    f32  fPreDelay;             // 0x1D8 seconds
    f32  fCrosstalk;            // 0x1DC
} AXFX_REVERBHI;
LAYOUT_ASSERT(AXFX_REVERBHI, 0x1E0);

void AXRegisterAuxACallback(AXAuxCallback cb, void* pContext);
void AXFXSetHooks(void* (*pAlloc)(u32 uSize), void (*pFree)(void* p));
int  AXFXDelayInit(AXFX_DELAY* pDelay);         // 1: set up
void AXFXDelayCallback(void* pData, void* pContext);
int  AXFXReverbHiInit(AXFX_REVERBHI* pReverb);  // 1: set up
void AXFXReverbHiCallback(void* pData, void* pContext);

// ---- the GameCube DVD library -----------------------------------------------------------------

// The disc's ID (the first bytes of the disc).
typedef struct DVDDiskID {
    char szGameName[4];         // 0x00
    char szCompany[2];          // 0x04
    u8   nDiskNumber;           // 0x06  counted from 0
    u8   nGameVersion;          // 0x07
    u8   bStreaming;            // 0x08
    u8   nStreamingBufSize;     // 0x09
    u8   unkA[0x20 - 0xA];
} DVDDiskID;
LAYOUT_ASSERT(DVDDiskID, 0x20);

DVDDiskID* DVDGetCurrentDiskID(void);
s32  DVDGetDriveStatus(void);

// A DVD request (0x30 bytes); the game only passes one to the library.
typedef struct DVDCommandBlock {
    u8   unk0[0x30];
} DVDCommandBlock;
LAYOUT_ASSERT(DVDCommandBlock, 0x30);

// What DVDGetDriveStatus and DVDGetCommandBlockStatus answer.
enum {
    DVD_STATE_FATAL_ERROR   = -1,
    DVD_STATE_END           = 0,
    DVD_STATE_BUSY          = 1,
    DVD_STATE_NO_DISK       = 4,
    DVD_STATE_COVER_OPEN    = 5,
    DVD_STATE_WRONG_DISK    = 6,
    DVD_STATE_MOTOR_STOPPED = 7,
    DVD_STATE_CANCELED      = 10,
    DVD_STATE_RETRY         = 11
};

typedef void (*DVDCBCallback)(s32 nResult, DVDCommandBlock* pBlock);

// Ask for the disc pId; cb is called once it is in.
int  DVDChangeDiskAsync(DVDCommandBlock* pBlock, DVDDiskID* pId, DVDCBCallback cb);
s32  DVDGetCommandBlockStatus(DVDCommandBlock* pBlock);
int  DVDCancelAll(void);

// The OS arena and heaps.
void* OSGetArenaLo(void);
void* OSGetArenaHi(void);
void  OSSetArenaLo(void* pLo);
void* OSInitAlloc(void* pStart, void* pEnd, int nMaxHeaps);    // returns the arena's new start
int   OSCreateHeap(void* pStart, void* pEnd);
int   OSSetCurrentHeap(int hHeap);
void* OSAllocFromHeap(int hHeap, u32 uSize);
void  OSFreeToHeap(int hHeap, void* p);
extern volatile int __OSCurrHeap;

#endif
