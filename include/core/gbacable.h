#ifndef CORE_GBACABLE_H
#define CORE_GBACABLE_H

// gbacable.c: the Game Boy Advance link cable, one state block per controller port.

#include "game_types.h"
#include "platform.h"
#include "engine.h"

#define GBA_NUM_CHANNELS 4

// The link's state (gGbaLinkState), which Gba_UpdateLinkState acts on once a frame.
typedef enum GbaLinkState {
    GBALINK_NOT_STARTED = -1,
    GBALINK_START = 0,              // the menus start the link (GM_vGbaStartLink)
    GBALINK_SEARCHING = 1,          // looking for a GBA on the ports
    GBALINK_FOUND = 2,              // a GBA answered
    GBALINK_NO_CONTEXT = 3,         // its context could not be read
    GBALINK_LINKED = 4,             // just linked
    GBALINK_IDLE = 5,               // linked: polls the GBA; the requests it would carry out
                                    // are never raised
    GBALINK_TAKE_CASH = 6,          // moves cash from the GBA to the profile, then GBALINK_CASH_TAKEN
    GBALINK_CASH_TAKEN = 7,
    GBALINK_SWAP_STATS = 8,         // swaps the four stats, then GBALINK_STATS_SWAPPED
    GBALINK_STATS_SWAPPED = 9,
    GBALINK_SEND_CASH = 0xC,        // } never reached: each would raise its request,
    GBALINK_RESTORE_STATS = 0xD,    // } then go to GBALINK_IDLE
    GBALINK_SAVE_CASH = 0xE,        // }
    GBALINK_SAVE_STATS = 0xF,       // }
    GBALINK_CONTEXT_DIFFERS = 0x10, // the GBA's context is not ours
    GBALINK_NOT_FOUND = 0x11,       // no GBA answered in 4 seconds
    GBALINK_FAILED = 0x12           // a command failed or the menus cancelled the link; Gba_Init also
                                    // leaves it, and GBALINK_START follows
} GbaLinkState;

// What Gba_StepPorts can ask of a linked GBA: each is also the top byte of the command sent, except that
// CASHXFER reads the cash first.
typedef enum GbaRequest {
    FROMGC_REQUEST_CASHDATA = 0x70,     // the cash it holds
    FROMGC_REQUEST_SAVE_CASH = 0x71,    // that it saves its cash
    FROMGC_REQUEST_CASHXFER = 0x90,     // cash from it
    FROMGC_REQUEST_STATS = 0xB0,        // swap a GbaStat, which is added to the command's byte
    FROMGC_REQUEST_CASH2GBA = 0xD0,     // cash to it
    FROMGC_REQUEST_UNLOCKMASK = 0xD1,
    FROMGC_REQUEST_SAVE_STAT = 0xD3     // that it saves its stats
} GbaRequest;

// The stats the link swaps.
typedef enum GbaStat {
    GBASTAT_BEST_ROUND = 0,
    GBASTAT_HOLES_IN_ONE = 1,
    GBASTAT_LONGEST_DRIVE = 2,
    GBASTAT_LONGEST_PUTT = 3,
    GBA_NUM_STATS
} GbaStat;

// The link's context block (0x20 bytes): the GameCube sends its own and reads the GBA's back in
// 4-byte parts (GbaOpen, "GbaOpen"; GbaReadContext, "GbaReadContext").
typedef struct GbaContext {
    u8   bLinkOpen;             // 0x00  in the GBA's: 0 before the link is opened
    u8   nChan;                 // 0x01  the port
    u8   nEcho1;                // 0x02  } the GBA's values, sent back to it unchanged
    u8   bHasContext;           // 0x03  1 once a context is made; 0 in the GBA's: none yet
    u32  uStart;                // 0x04  the tick the link code started at (gGbaInitTick)
    u32  uTick;                 // 0x08  the tick the context was made at
    s32  nEcho2;                // 0x0C  }
    u8   unk10[0x20 - 0x10];
} GbaContext;

// One port's link state (gGbaChannels[4], 0x78 bytes each).
typedef struct GbaChannel {
    s32  nStep;                 // 0x00  the port's link step (Gba_StepPorts): 0 wait for a GBA,
                                //       1 handshake and open, 2 linked, 3 send our context, 4 the
                                //       contexts differ; back to 0 when a command fails
    u8   uStatus;               // 0x04  the GBA library's status byte for the port (every
                                //       GBAGetStatus / GBARead / GBAWrite / GBAReset writes it)
    u8   unk5[0x8 - 0x5];
    GbaContext sent;            // 0x08  the GameCube's context
    GbaContext got;             // 0x28  the GBA's, as read
    u32  uContextTick;          // 0x48  the tick of the context in use
    s32  nHandshakeCode;        // 0x4C  the word the GBA answers the handshake with
    s32  nUnread;               // 0x50  only cleared
    u32  uKey;                  // 0x54  0x40 + port, two port bits and their check byte (Gba_CalcCheckByte)
    u32  uPadWord;              // 0x58  from the GBA: four d-pad bits (20-23) and a check byte
    u32  uProbe;                // 0x5C  what SIProbe finds on the port (0x40000 SI_GBA: a GBA; 8 or
                                //       0x40: an SI error); 0x40 at start
    u8   unk60[0x64 - 0x60];
    s32  bNewPadWord;           // 0x64  set when uPadWord is new
    u32  uGbaCash;              // 0x68  the cash the GBA holds (GbaCommunication, "FROMGBA_CASHDATA")
    s32  nCashToMove;           // 0x6C  cash to move between GBA and GameCube (GbaCommunication)
    s32  nGbaStat;              // 0x70  the GBA's answer to a stats request (GbaCommunication)
    s32  nUnlockMask;           // 0x74  the GBA's unlock mask (GbaCommunication,
                                //       "FROMGBA_UNLOCKMASK"); nothing reads it
} GbaChannel;
LAYOUT_ASSERT(GbaChannel, 0x78);

extern GbaChannel gGbaChannels[GBA_NUM_CHANNELS];
extern DVDDiskID* gGbaDiscID;  // the disc's ID: its game code goes to the GBA in the handshake
extern u32 gGbaInitTick;        // the tick the link code started at (Gba_Init)
extern PADStatus gGbaPads[GBA_NUM_CHANNELS];   // the pads as Gba_ReadPads reads them
extern const u32 gGbaPadResetBits[GBA_NUM_CHANNELS];   // each port's PADReset bit (PAD_CHANn_BIT)

// A GBA command waits 100 ms for the GBA.
#define GBA_TIMEOUT_TICKS (OS_TICKS_PER_MS * 100)
extern s32 gGbaPortInUse;        // the port being worked on (-1: none, Gba_ClearPortInUse)
extern u32 gGbaSearchDelayFrames;        // frames left before the link is first polled (Gba_UpdateLinkState)
extern u32 gGbaSearchStartTick;        // OSGetTick() at link state 0; state 1 gives up 4 s after it

// The link's setup, poll and state (gomainloop.c runs them) and the menus' getters and setters
// (FE_MessageTable.c's GM_vGba* handlers).
void Gba_Init(void);                    // start the link code (GM_vGbaStartLink)
void Gba_PollLink(void);                // read the pads and step the ports; the reset button resets
void Gba_SetState(s32 v);               // set the link state (GbaLinkState)
s32  Gba_GetState(void);
void Gba_UpdateLinkState(void);         // run the link state, once a frame
void Gba_StepPorts(s32 nCmd, s32 nArg); // move each port's link on one step, a linked one running nCmd
void Gba_MarkUnlocksGranted(void);      // set gGbaUnlocksGranted (nothing reads it)
void Gba_UnlockProfileRewards(void);    // the link's unlocks in the current profile
s32  Gba_GetCashToMove(void);           // } nCashToMove of the port in use
void Gba_SetCashToMove(s32 n);          // }
s32  Gba_GetCashOnGba(void);            // uGbaCash of the port in use
s32  Gba_GetGbaStat(void);              // nGbaStat of the port in use
s32  Gba_IsReadPending(void);           // } gGbaReadPending: only ever 0
void Gba_SetReadPending(s32 v);         // }
void Gba_SetUndoTransfer(s32 v);        // } gGbaUndoTransfer: only ever 0
s32  Gba_IsUndoTransfer(void);          // }

#endif
