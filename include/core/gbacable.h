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
    GBALINK_NOT_FOUND = 0x11,       // the search passed 4 seconds (checked after each poll, even one
                                    // that found a GBA)
    GBALINK_FAILED = 0x12           // a command failed or the menus cancelled the link; Gba_Init also
                                    // leaves it, and GBALINK_START follows
} GbaLinkState;

// What a port's link does at the next poll (GbaChannel.nStep, run by Gba_StepPorts).
typedef enum GbaStep {
    GBASTEP_UNLINKED = 0,           // waits for a GBA to answer
    GBASTEP_OPEN = 1,               // a GBA answered: resets it, shakes hands and opens the link
    GBASTEP_LINKED = 2,             // reads the GBA's pad and runs the request it is given
    GBASTEP_SET_PORT = 3,           // sends the GBA the context made for it
    GBASTEP_CONTEXT_DIFFERS = 4     // the GBA's context is not ours: tells it so and unlinks
} GbaStep;

// The commands the GameCube sends and the GBA's replies. Each is one word: the command in the top byte
// (GBA_COMMAND) and a 24-bit value (GBA_VALUE_MASK), such as an amount of cash, below it. The requests
// are also what Gba_StepPorts is told to run on a linked port.
typedef enum GbaCommand {
    GBA_REQUEST_NONE = 0,               // for Gba_StepPorts: no request after the pad and the positions
    FROMGC_REQUEST_PADDATA = 0x10,      // a linked port's first command at each step
    FROMGBA_PADDATA = 0x20,
    FROMGC_SETPORT = 0x30,              // the eight words of a new context follow
    FROMGC_CONTEXT_DIFFER = 0x50,
    FROMGC_REQUEST_CONTEXT = 0x60,      // answered with the eight words of the GBA's context
    FROMGC_REQUEST_CASHDATA = 0x70,     // the cash the GBA holds
    FROMGBA_CASHDATA = 0x80,
    FROMGC_REQUEST_SAVE_CASH = 0x71,
    FROMGBA_CASH_SAVED = 0x81,
    FROMGC_REQUEST_CASHXFER = 0x90,     // cash from the GBA to the GameCube
    FROMGBA_CASHXFER_CONFIRM = 0xA0,
    FROMGC_REQUEST_STATS = 0xB0,        // plus the stat (GbaStat): the GameCube's value for the GBA's
    FROMGBA_STAT_TRANSFER = 0xC0,       // plus the stat
    FROMGC_REQUEST_CASH2GBA = 0xD0,     // cash from the GameCube to the GBA; never sent
    FROMGBA_CASH2GBA_CONFIRM = 0xE0,
    FROMGC_REQUEST_UNLOCKMASK = 0xD1,   // never sent
    FROMGBA_UNLOCKMASK = 0xD2,
    FROMGC_REQUEST_SAVE_STAT = 0xD3,
    FROMGBA_STAT_SAVED = 0xD4
} GbaCommand;
#define GBA_COMMAND(nCmd)   ((u32)(nCmd) << 24)
#define GBA_VALUE_MASK      0xFFFFFF

// The stats the link swaps, one FROMGC_REQUEST_STATS each.
typedef enum GbaStat {
    GBASTAT_BEST_ROUND = 0,
    GBASTAT_HOLES_IN_ONE = 1,
    GBASTAT_LONGEST_DRIVE = 2,
    GBASTAT_LONGEST_PUTT = 3,
    GBA_NUM_STATS = 4
} GbaStat;

// A best round from the GBA that, like 0, is not taken for a profile that has none.
#define GBA_BEST_ROUND_UNSET    0xFF

// The word a linked GBA answers FROMGC_REQUEST_PADDATA with: its d-pad's bits and, in the low byte, the
// check byte of the two bytes above it (Gba_CalcCheckByte).
#define GBA_PADWORD_RIGHT_SHIFT 20
#define GBA_PADWORD_LEFT_SHIFT  21
#define GBA_PADWORD_UP_SHIFT    22
#define GBA_PADWORD_DOWN_SHIFT  23

// The code a GBA may offer in the handshake instead of the disc's game code: the letters BTWE.
#define GBA_HANDSHAKE_BTWE  0x42545745

// The link's context block: GbaOpen makes one for a GBA that has none, and later opens the link only to
// a GBA that shows the same one.
typedef struct GbaContext {
    u8   bSkipOpen;             // 0x00  set in the GBA's: GbaOpen leaves it alone
    u8   nChan;                 // 0x01  the port
    u8   nEcho1;                // 0x02  } the GBA's values, sent back to it unchanged
    u8   bHasContext;           // 0x03  1 once a context is made; 0 in the GBA's: none yet
    u32  uStart;                // 0x04  the tick the link code started at (gGbaInitTick)
    u32  uTick;                 // 0x08  a tick, renewed each time the link is opened (GbaOpen)
    s32  nEcho2;                // 0x0C  }
    u8   unk10[0x20 - 0x10];
} GbaContext;
LAYOUT_ASSERT(GbaContext, 0x20);

// One port's link state.
typedef struct GbaChannel {
    s32  nStep;                 // 0x00  GbaStep
    u8   uStatus;               // 0x04  the GBA's status byte (GBA_JSTAT_ bits), from the library's
                                //       last call on the port
    u8   unk5[0x8 - 0x5];
    GbaContext sent;            // 0x08  the GameCube's context
    GbaContext got;             // 0x28  the GBA's, as read
    u32  uContextTick;          // 0x48  the tick last agreed with the GBA: a new context's, or
                                //       one it echoed
    s32  nHandshakeCode;        // 0x4C  the word the GBA offers in the handshake
    s32  nUnread;               // 0x50  only cleared
    u32  uPosition;             // 0x54  the port's position word: 0x40 + the port, x, y and their
                                //       check byte (Gba_InitChannels)
    u32  uPadWord;              // 0x58  the GBA's last pad word (GBA_PADWORD_ bits)
    u32  uProbe;                // 0x5C  what SIProbe last found on the port (SI_GBA: a GBA)
    u8   unk60[0x64 - 0x60];
    s32  bNewPadWord;           // 0x64  uPadWord is new
    u32  nGbaCash;              // 0x68  the cash the GBA holds
    s32  nCashToMove;           // 0x6C  the cash to move between the GBA and the profile
    s32  nGbaStat;              // 0x70  the GBA's value of the stat last swapped
    s32  uUnreadUnlockMask;     // 0x74  the GBA's unlock mask (never asked for)
} GbaChannel;
LAYOUT_ASSERT(GbaChannel, 0x78);

extern GbaChannel gGbaChannels[GBA_NUM_CHANNELS];
extern DVDDiskID* gpGbaDiscID;  // the disc's ID: its game code goes to the GBA in the handshake
extern u32 gGbaInitTick;        // the tick the link code started at (Gba_Init)
extern PADStatus gGbaPads[GBA_NUM_CHANNELS];   // the pads as Gba_ReadPads reads them
extern const u32 gGbaPadResetBits[GBA_NUM_CHANNELS];   // each port's PADReset bit (PAD_CHANn_BIT)

// How long a command waits for the GBA, and how long a poll waits for a port to show a GBA or for a
// GBA to answer.
#define GBA_TIMEOUT_TICKS           (OS_TICKS_PER_MS * 100)
#define GBA_ANSWER_TIMEOUT_TICKS    (OS_TICKS_PER_MS * 800)

// The search for a GBA: the frames before its first poll, and when it gives up.
#define GBA_SEARCH_DELAY_FRAMES     15
#define GBA_SEARCH_TIMEOUT_TICKS    (OS_TICKS_PER_MS * 4000)

extern s32 gGbaPortInUse;        // the port being worked on (-1: none, Gba_ClearPortInUse)
extern u32 gGbaSearchDelayFrames;       // frames left before the link is first polled (Gba_UpdateLinkState)
extern u32 gGbaSearchStartTick;         // OSGetTick() at GBALINK_START; the search gives up 4 s after it

// The link's setup, poll and state (gomainloop.c runs them) and the menus' getters and setters
// (FE_MessageTable.c's GM_vGba* handlers).
void Gba_Init(void);                    // start the link code (GM_vGbaStartLink)
void Gba_PollLink(void);                // read the pads and step the ports; the reset button resets
void Gba_SetState(s32 nState);          // set the link state (GbaLinkState)
s32  Gba_GetState(void);
void Gba_UpdateLinkState(void);         // run the link state, once a frame
void Gba_StepPorts(s32 nCmd, s32 nStat);    // move each port's link on one step, a linked one
                                        // running request nCmd (GbaCommand, GbaStat)
void Gba_MarkUnlocksGranted(void);      // set gbGbaUnlocksGranted (nothing reads it)
void Gba_UnlockProfileRewards(void);    // the link's unlocks in the current profile
s32  Gba_GetCashToMove(void);           // } nCashToMove of the port in use
void Gba_SetCashToMove(s32 nCash);      // }
s32  Gba_GetCashOnGba(void);            // nGbaCash of the port in use
s32  Gba_GetGbaStat(void);              // nGbaStat of the port in use
s32  Gba_IsReadPending(void);           // } gbGbaReadPending: only ever 0
void Gba_SetReadPending(s32 bPending);  // }
void Gba_SetUndoTransfer(s32 bUndo);    // } gbGbaUndoTransfer: only ever 0
s32  Gba_IsUndoTransfer(void);          // }

#endif
