// gba.h: the parts of Nintendo's GBA library (the Game Boy Advance link cable) that EA's code
// calls: gbacable.c (core/gbacable.h).

#ifndef CORE_GBA_H
#define CORE_GBA_H

#include "game_types.h"

// What the calls return: GBA_READY, or another value when they fail.
#define GBA_READY               0
#define GBA_BUSY                2       // a transfer is running (GBAGetProcessStatus)

// The bits of a GBA's status byte.
#define GBA_JSTAT_PSF1          0x20    // } the general flags, which the GBA's program sets
#define GBA_JSTAT_PSF0          0x10    // }
#define GBA_JSTAT_FLAGS_MASK    0x30    // both
#define GBA_JSTAT_SEND          0x08    // the GBA has a word waiting to be read
#define GBA_JSTAT_RECV          0x02    // the GBA has not taken the last word written yet

void GBAInit(void);
s32  GBAGetStatus(s32 nChan, u8* pStatus);
s32  GBAReset(s32 nChan, u8* pStatus);
s32  GBAGetProcessStatus(s32 nChan, u8* pPercent);
s32  GBARead(s32 nChan, u8* pDst, u8* pStatus);
s32  GBAWrite(s32 nChan, u8* pSrc, u8* pStatus);

#endif
