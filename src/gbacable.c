// gbacable.c: the Game Boy Advance link through the GameCube link cable, for the menus' GBA screens:
// cash moved from the GBA game into the profile, the four stats swapped with it, and the link's
// one-time unlocks. gGbaChannels holds each controller port's link.

#include "game_types.h"
#include "platform.h"
#include "engine.h"
#include "pad.h"
#include "core/gbacable.h"
#include "frontend/fe.h"
#include "core/gba.h"

static s32  Gba_ReadHandshakeCode(s32 nChan);
static s32  Gba_SendGameCode(s32 nChan);
static s32  GbaReadOnline(s32 nChan, u32* pWord);
static s32  GbaWriteOnline(s32 nChan, u32* pCmd);
static void GbaCommunication(s32 nChan, s32 nCmd, s32 nStat);
static void GbaSetport(s32 nChan);
static void Gba_SendContextDiffer(s32 nChan);
static void Gba_ReadPads(void);
static s32  GbaReadContext(s32 nChan);
static void GbaOpen(s32 nChan);

// Each port's PADReset bit, for Gba_ReadPads.
const u32 gGbaPadResetBits[GBA_NUM_CHANNELS] = {
    PAD_CHAN0_BIT, PAD_CHAN1_BIT, PAD_CHAN2_BIT, PAD_CHAN3_BIT
};

s32 gGbaLinkState = GBALINK_NOT_STARTED;
s32 gGbaPortInUse = -1;    // the port a GBA answered on (Gba_StepPorts); -1: none

PADStatus gGbaPads[GBA_NUM_CHANNELS];         // Gba_ReadPads' pad buffer; nothing else reads it
GbaChannel gGbaChannels[GBA_NUM_CHANNELS];    // each controller port's link

u32 gGbaInitTick;                 // OSGetTick() when Gba_Init ran; new contexts carry it (uStart)
DVDDiskID* gpGbaDiscID;           // the disc's ID: the handshake checks and sends its game code
s32 gGbaSavedBestRound;           // } the profile's four stats as they were before the last swap
s32 gGbaSavedHolesInOne;          // } with the GBA (GBALINK_SWAP_STATS; Gba_SaveProfileStat,
s32 gGbaSavedLongestDrive;        // } Gba_GetSavedProfileStat)
s32 gGbaSavedLongestPutt;         // }
u32 gGbaSearchStartTick;          // OSGetTick() at GBALINK_START; the search gives up 4 s after it
u32 gGbaSearchDelayFrames;        // frames GBALINK_SEARCHING still waits before its first poll
s32 gGbaResetPressed;             // the reset button is held: Gba_PollLink resets once it is let go
s32 gGbaStatsUnsaved;             // makes GBALINK_FAILED restore the saved stats; only ever 0
s32 gGbaCashUnsaved;              // makes GBALINK_FAILED take the moved cash back; only ever 0
s32 gGbaUndoTransfer;             // makes GM_vGbaReadCashAndStats undo a finished transfer
                                  // (GBALINK_SEND_CASH, GBALINK_RESTORE_STATS); only ever 0
s32 gGbaSaveStatsPending;         // request: the GBA saves its stats; never raised
s32 gGbaSaveCashPending;          // request: the GBA saves its cash; never raised
s32 gGbaReadPending;              // answered by GM_vGbaIsReadPending; only ever 0
s32 gGbaRestoreStatsPending;      // request: the saved stats go back into the profile; never raised
s32 gGbaSendCashPending;          // request: the cash to move goes to the GBA; never raised
s32 gGbaRewardsUnlocked;          // set by Gba_UnlockProfileRewards; never read
s32 gGbaUnlocksGranted;           // set by Gba_MarkUnlocksGranted; never read

// The check byte of the two bytes in the low 16 bits of uValue: a CRC-8 with the polynomial 0xCD
// (0x1CD with its top bit), the low byte first, each byte from its top bit, then eight zero bits.
// It guards the port positions (Gba_InitChannels) and the GBA's pad words (Gba_ReadPads).
static u32 Gba_CalcCheckByte(u32 uValue) {
    u32 uSum = 0;
    u32 uBit;
    int i;

    for (uBit = 0x80; uBit != 0; uBit >>= 1) {
        uSum <<= 1;
        if (uValue & uBit) {
            if (uSum & 0x100) {
                uSum ^= 0xCC;
            } else {
                uSum += 1;
            }
        } else if (uSum & 0x100) {
            uSum ^= 0xCD;
        }
    }
    uValue >>= 8;
    for (uBit = 0x80; uBit != 0; uBit >>= 1) {
        uSum <<= 1;
        if (uValue & uBit) {
            if (uSum & 0x100) {
                uSum ^= 0xCC;
            } else {
                uSum += 1;
            }
        } else if (uSum & 0x100) {
            uSum ^= 0xCD;
        }
    }
    for (i = 0; i < 8; i++) {
        uSum <<= 1;
        if (uSum & 0x100) {
            uSum ^= 0xCD;
        }
    }
    return uSum & 0xFF;
}

// Unlinks every port and makes its position word (uPosition), which GbaCommunication sends a linked
// GBA: 0x40 + the port, x (0, or 0xDF for ports 1 and 3), y (0, or 0x8F for ports 2 and 3) and the
// check byte of x and y.
static void Gba_InitChannels(void) {
    int i;

    for (i = 0; i < GBA_NUM_CHANNELS; i++) {
        gGbaChannels[i].nStep = GBASTEP_UNLINKED;
        Gba_SetState(GBALINK_FAILED);
        gGbaChannels[i].uProbe = SI_ERROR_UNKNOWN;
        gGbaChannels[i].bNewPadWord = 0;
        gGbaChannels[i].nHandshakeCode = 0;
        gGbaChannels[i].nUnread = 0;
        gGbaChannels[i].uPosition = (i + 0x40) << 24;
        gGbaChannels[i].uPosition |= (i % 2 ? 0xDF : 0) << 16;
        gGbaChannels[i].uPosition |= (i / 2 ? 0x8F : 0) << 8;
        gGbaChannels[i].uPosition |= Gba_CalcCheckByte(((gGbaChannels[i].uPosition >> 16) & 0xFF) |
                                                        (gGbaChannels[i].uPosition & 0xFF00));
    }
}

// The first step of the handshake (GbaReadContext): waits up to 100 ms for the GBA's status to be
// PSF1 with a word waiting and nothing else, then reads that word, the code the GBA answers with,
// into nHandshakeCode. 1: read; 0: a call failed or the wait ran out.
static s32 Gba_ReadHandshakeCode(s32 nChan) {
    u32 uWord;
    u32 uStart = OSGetTick();

    for (;;) {
        if (GBAGetStatus(nChan, &gGbaChannels[nChan].uStatus) != GBA_READY) {
            return 0;
        }
        if (OSGetTick() - uStart > GBA_TIMEOUT_TICKS) {
            return 0;
        }
        if (gGbaChannels[nChan].uStatus == (GBA_JSTAT_PSF1 | GBA_JSTAT_SEND)) {
            break;
        }
    }
    if (GBARead(nChan, (u8*)&uWord, &gGbaChannels[nChan].uStatus) != GBA_READY) {
        return 0;
    }
    gGbaChannels[nChan].nHandshakeCode = uWord;
    return 1;
}

// The second step of the handshake (GbaReadContext): waits up to 100 ms for the GBA's status to be
// PSF1 alone, sends it the first word of the disc's ID (its game code), then waits up to 100 ms for
// the status to be PSF1 and PSF0. 1: done; 0: a call failed or a wait ran out.
static s32 Gba_SendGameCode(s32 nChan) {
    u32 uStart = OSGetTick();

    for (;;) {
        if (GBAGetStatus(nChan, &gGbaChannels[nChan].uStatus) != GBA_READY) {
            return 0;
        }
        if (OSGetTick() - uStart > GBA_TIMEOUT_TICKS) {
            return 0;
        }
        if (gGbaChannels[nChan].uStatus == GBA_JSTAT_PSF1) {
            break;
        }
    }
    if (GBAWrite(nChan, (u8*)gpGbaDiscID, &gGbaChannels[nChan].uStatus) != GBA_READY) {
        return 0;
    }
    uStart = OSGetTick();
    for (;;) {
        if (GBAGetStatus(nChan, &gGbaChannels[nChan].uStatus) != GBA_READY) {
            return 0;
        }
        if (OSGetTick() - uStart > GBA_TIMEOUT_TICKS) {
            return 0;
        }
        if (gGbaChannels[nChan].uStatus == (GBA_JSTAT_PSF1 | GBA_JSTAT_PSF0)) {
            return 1;
        }
    }
}

// Sends a GBA that is online one word, *pCmd. It waits up to 100 ms for the GBA to have taken the
// last word (GBA_JSTAT_RECV clear), writes the word and checks the link again: a GBA that is online
// keeps both general flags (PSF1 and PSF0) up. 1: sent; 0: a call failed, a flag dropped or the wait
// ran out.
static s32 GbaWriteOnline(s32 nChan, u32* pCmd) {
    u32 uStart = OSGetTick();

    for (;;) {
        if (GBAGetStatus(nChan, &gGbaChannels[nChan].uStatus) != GBA_READY) {
            OSReport("GbaWriteOnline: Failed to get status from GBA (chan=%d).\n", nChan);
            return 0;
        }
        if ((gGbaChannels[nChan].uStatus & GBA_JSTAT_FLAGS_MASK) != GBA_JSTAT_FLAGS_MASK) {
            OSReport("GbaWriteOnline: Lost connection with GBA while waiting to write (chan=%d).\n", nChan);
            return 0;
        }
        if (OSGetTick() - uStart > GBA_TIMEOUT_TICKS) {
            OSReport("GbaWriteOnline: Timeout to wait to change GBA status (chan=%d).\n", nChan);
            return 0;
        }
        if (!(gGbaChannels[nChan].uStatus & GBA_JSTAT_RECV)) {
            break;
        }
    }
    if (GBAWrite(nChan, (u8*)pCmd, &gGbaChannels[nChan].uStatus) != GBA_READY) {
        OSReport("GbaWriteOnline: Failed to write data to GBA (chan=%d).\n", nChan);
        return 0;
    }
    if ((gGbaChannels[nChan].uStatus & GBA_JSTAT_FLAGS_MASK) != GBA_JSTAT_FLAGS_MASK) {
        OSReport("GbaWriteOnline: Lost connection with GBA while writing (chan=%d).\n", nChan);
        return 0;
    }
    return 1;
}

// Reads one word from a GBA that is online into *pWord. It waits up to 100 ms for the GBA to have a
// word waiting (GBA_JSTAT_SEND), reads it and checks the link again: a GBA that is online keeps both
// general flags (PSF1 and PSF0) up. 1: read; 0: a call failed, a flag dropped or the wait ran out.
static s32 GbaReadOnline(s32 nChan, u32* pWord) {
    u32 uStart = OSGetTick();

    for (;;) {
        if (GBAGetStatus(nChan, &gGbaChannels[nChan].uStatus) != GBA_READY) {
            OSReport("GbaReadOnline: Failed to get status from GBA (chan=%d).\n", nChan);
            return 0;
        }
        if ((gGbaChannels[nChan].uStatus & GBA_JSTAT_FLAGS_MASK) != GBA_JSTAT_FLAGS_MASK) {
            OSReport("GbaReadOnline: Lost connection with GBA while waiting to read (chan=%d).\n", nChan);
            return 0;
        }
        if (OSGetTick() - uStart > GBA_TIMEOUT_TICKS) {
            OSReport("GbaReadOnline: Timeout to wait to change GBA status (chan=%d).\n", nChan);
            return 0;
        }
        if ((gGbaChannels[nChan].uStatus & GBA_JSTAT_SEND) == GBA_JSTAT_SEND) {
            break;
        }
    }
    if (GBARead(nChan, (u8*)pWord, &gGbaChannels[nChan].uStatus) != GBA_READY) {
        OSReport("GbaReadOnline: Failed to read data to GBA (chan=%d).\n", nChan);
        return 0;
    }
    if ((gGbaChannels[nChan].uStatus & GBA_JSTAT_FLAGS_MASK) != GBA_JSTAT_FLAGS_MASK) {
        OSReport("GbaReadOnline: Lost connection with GBA while reading (chan=%d).\n", nChan);
        return 0;
    }
    return 1;
}

// The handshake with a GBA that answered: the code it offers must be the disc's game code or 'BTWE',
// it is sent the game code, and its context is asked for and read into got. 1: read; 0: a step
// failed or the code was another.
static s32 GbaReadContext(s32 nChan) {
    u32* pWord;
    u32 uCmd;
    GbaChannel* pChannel;
    u32 i;

    if (Gba_ReadHandshakeCode(nChan) == 0) {
        return 0;
    }
    pChannel = &gGbaChannels[nChan];
    if (memcmp(&pChannel->nHandshakeCode, gpGbaDiscID, 4) != 0
        && gGbaChannels[nChan].nHandshakeCode != GBA_HANDSHAKE_BTWE) {
        return 0;
    }
    if (Gba_SendGameCode(nChan) == 0) {
        return 0;
    }
    uCmd = GBA_COMMAND(FROMGC_REQUEST_CONTEXT);
    if (GbaWriteOnline(nChan, &uCmd) == 0) {
        OSReport("GbaReadContext: An error occurred to command 'FROMGC_REQUEST_CONTEXT' (chan=%d).\n", nChan);
        return 0;
    }
    for (i = 0, pWord = (u32*)&pChannel->got; i < sizeof(GbaContext); i += 4) {
        if (GbaReadOnline(nChan, pWord) == 0) {
            OSReport("GbaReadContext: An error occurred in reading the %d(th) part of %d (chan=%d).\n", i + 1,
                     sizeof(GbaContext), nChan);
            return 0;
        }
        pWord++;
    }
    return 1;
}

// Opens the link on a port from the context the GBA sent (got):
// - bSkipOpen set: nothing is done, and the port stays in GBASTEP_OPEN.
// - A GBA with no context yet: a new one is made for it, which GBASTEP_SET_PORT then sends.
// - A context that is the one we sent, with the tick we last sent or the one last agreed on: the GBA
//   is sent a new tick, and the port is linked if it echoes it. If not, the port stays in
//   GBASTEP_OPEN.
// - Any other context: the GBA is sent its own tick back, and GBASTEP_CONTEXT_DIFFERS follows.
static void GbaOpen(s32 nChan) {
    GbaChannel* pChannel;
    u32* pSentTick;
    u32 uGbaTick;
    int bContextMatches = 0;
    int bContextDiffers = 0;
    u32 uTick;
    u32 uEcho;

    pChannel = gGbaChannels;
    pChannel += nChan;
    pSentTick = &pChannel->sent.uTick;
    uGbaTick = pChannel->got.uTick;
    pChannel->got.uTick = *pSentTick;
    if (pChannel->got.bSkipOpen == 0) {
        if (pChannel->got.bHasContext == 0) {
            memset(&pChannel->sent, 0, sizeof(GbaContext));
            gGbaChannels[nChan].sent.nChan = nChan;
            gGbaChannels[nChan].sent.bHasContext = 1;
            gGbaChannels[nChan].sent.uStart = gGbaInitTick;
            gGbaChannels[nChan].sent.nEcho1 = gGbaChannels[nChan].got.nEcho1;
            gGbaChannels[nChan].sent.nEcho2 = gGbaChannels[nChan].got.nEcho2;
            gGbaChannels[nChan].uContextTick = OSGetTick();
            *pSentTick = gGbaChannels[nChan].uContextTick;
            pChannel->nStep = GBASTEP_SET_PORT;
        } else {
            if (memcmp(&pChannel->got, &pChannel->sent, sizeof(GbaContext)) == 0 &&
                (uGbaTick == *pSentTick || uGbaTick == gGbaChannels[nChan].uContextTick)) {
                *pSentTick = uGbaTick;
                bContextMatches = 1;
                gGbaChannels[nChan].uContextTick = uGbaTick;
            }
            if (!bContextMatches) {
                bContextDiffers = 1;
                pChannel->nStep = GBASTEP_CONTEXT_DIFFERS;
            }
        }
    }
    if (bContextMatches || bContextDiffers) {
        if (bContextDiffers) {
            uTick = uGbaTick;
        } else {
            uTick = OSGetTick();
            *pSentTick = uTick;
        }
        if (GbaWriteOnline(nChan, &uTick) == 0) {
            OSReport("GbaOpen: An error occurred in writing (chan=%d).\n", nChan);
            return;
        }
        if (GbaReadOnline(nChan, &uEcho) == 0 || bContextDiffers || uTick != uEcho) {
            if (!bContextDiffers) {
                OSReport("GbaOpen: An error occurred in reading (chan=%d).\n", nChan);
            }
        } else {
            gGbaChannels[nChan].uContextTick = uTick;
            gGbaChannels[nChan].nStep = GBASTEP_LINKED;
            OSReport("GbaOpen: Channel %d is connected!\n", nChan);
            Gba_SetState(GBALINK_LINKED);
        }
    }
}

// GBASTEP_OPEN: resets the GBA, runs the handshake and opens the link. A failed reset leaves the port
// and the link state as they are, so the next poll tries again. A failed handshake also leaves the
// port in this step, but Gba_UpdateLinkState does not poll in GBALINK_NO_CONTEXT: in that state only a
// loop that waits (GO_vMinimalMainLoop) or the menus' read (GM_vGbaReadCashAndStats) tries again.
static void Gba_ResetAndOpen(s32 nChan) {
    if (GBAReset(nChan, &gGbaChannels[nChan].uStatus) == GBA_READY) {
        if (GbaReadContext(nChan)) {
            GbaOpen(nChan);
        } else {
            Gba_SetState(GBALINK_NO_CONTEXT);
        }
    }
}

// GBASTEP_LINKED: reads the GBA's pad word (uPadWord), sends it every port's position,
// then runs request nCmd:
// - FROMGC_REQUEST_CASHDATA reads the cash on the GBA into nGbaCash.
// - FROMGC_REQUEST_CASHXFER does that too and, if there is some, asks the GBA to hand over
//   nCashToMove of it; nCashToMove becomes the amount the GBA confirms.
// - FROMGC_REQUEST_STATS sends the current profile's stat nStat (GbaStat) and reads the GBA's value
//   of it into nGbaStat.
// - FROMGC_REQUEST_SAVE_CASH and FROMGC_REQUEST_SAVE_STAT have the GBA save its cash and its stats.
// - Nothing sends the other two: FROMGC_REQUEST_CASH2GBA gives the GBA nCashToMove of cash, and
//   FROMGC_REQUEST_UNLOCKMASK reads its unlock mask.
// A failed command, or a reply of the wrong kind, unlinks the port (GBALINK_FAILED).
static void GbaCommunication(s32 nChan, s32 nCmd, s32 nStat) {
    u32 uCmd = GBA_COMMAND(FROMGC_REQUEST_PADDATA);
    u32 uWord;
    s32 i;
    s32 nStatID;

    if (GbaWriteOnline(nChan, &uCmd) == 0) {
        OSReport("GbaCommunication: An error occurred to command 'FROMGC_REQUEST_PADDATA' (chan=%d).\n",
                 nChan);
        gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
        Gba_SetState(GBALINK_FAILED);
        return;
    }
    if (GbaReadOnline(nChan, &uWord) == 0 || uWord >> 24 != FROMGBA_PADDATA) {
        OSReport("GbaCommunication: An error occurred in reading 'FROMGBA_PADDATA' (chan=%d).\n", nChan);
        gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
        Gba_SetState(GBALINK_FAILED);
        return;
    }
    gGbaChannels[nChan].bNewPadWord = 0;
    gGbaChannels[nChan].uPadWord = uWord;
    gGbaChannels[nChan].bNewPadWord = 1;
    for (i = 0; i < GBA_NUM_CHANNELS; i++) {
        if (GbaWriteOnline(nChan, &gGbaChannels[i].uPosition) == 0) {
            OSReport("GbaCommunication: POSITION DATA: An error occurred in writing the %d(th) part of %d "
                     "(chan=%d).\n",
                     i + 1, GBA_NUM_CHANNELS, nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
    }

    switch (nCmd) {
    case GBA_REQUEST_NONE:
        break;
    case FROMGC_REQUEST_CASHDATA:
    case FROMGC_REQUEST_CASHXFER:
        uCmd = GBA_COMMAND(FROMGC_REQUEST_CASHDATA);
        if (GbaWriteOnline(nChan, &uCmd) == 0) {
            OSReport("GbaCommunication: An error occurred to command 'FROMGC_REQUEST_CASHDATA' (chan=%d).\n",
                     nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        if (GbaReadOnline(nChan, &uWord) == 0 || uWord >> 24 != FROMGBA_CASHDATA) {
            OSReport("GbaCommunication: An error occurred in reading 'FROMGBA_CASHDATA' (chan=%d).\n", nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        gGbaChannels[nChan].nGbaCash = uWord & GBA_VALUE_MASK;
        if (nCmd == (u32)FROMGC_REQUEST_CASHDATA) {
            break;
        }
        if (gGbaChannels[nChan].nGbaCash == 0) {
            OSReport("No cash available for transfer from GBA.\n");
            break;
        }
        uCmd = gGbaChannels[nChan].nCashToMove | GBA_COMMAND(FROMGC_REQUEST_CASHXFER);
        if (GbaWriteOnline(nChan, &uCmd) == 0) {
            OSReport("GbaCommunication: An error occurred to command 'FROMGC_REQUEST_CASHXFER' (chan=%d).\n",
                     nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        if (GbaReadOnline(nChan, &uWord) == 0 || uWord >> 24 != FROMGBA_CASHXFER_CONFIRM) {
            OSReport("GbaCommunication: An error occurred in reading 'FROMGBA_CASHXFER_CONFIRM' (chan=%d).\n",
                     nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        gGbaChannels[nChan].nCashToMove = uWord & GBA_VALUE_MASK;
        break;
    case FROMGC_REQUEST_CASH2GBA:
        uCmd = gGbaChannels[nChan].nCashToMove | GBA_COMMAND(FROMGC_REQUEST_CASH2GBA);
        if (GbaWriteOnline(nChan, &uCmd) == 0) {
            OSReport("GbaCommunication: An error occurred to command 'FROMGC_REQUEST_CASH2GBA' (chan=%d).\n",
                     nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        if (GbaReadOnline(nChan, &uWord) == 0 || uWord >> 24 != FROMGBA_CASH2GBA_CONFIRM) {
            OSReport("GbaCommunication: An error occurred in reading 'FROMGBA_CASH2GBA_CONFIRM' (chan=%d).\n",
                     nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        gGbaChannels[nChan].nCashToMove = uWord & GBA_VALUE_MASK;
        break;
    case FROMGC_REQUEST_STATS:
        // nStatID keeps which stat it is; nStat is reused for the stat's value.
        nStatID = nStat;
        switch (nStat) {
        case GBASTAT_BEST_ROUND:
            nStat = FE_GetCurrentProfile()->nBestRound;
            break;
        case GBASTAT_HOLES_IN_ONE:
            nStat = FE_GetCurrentProfile()->nHolesInOne;
            break;
        case GBASTAT_LONGEST_DRIVE:
            nStat = FE_GetCurrentProfile()->nLongestDrive;
            break;
        case GBASTAT_LONGEST_PUTT:
            nStat = FE_GetCurrentProfile()->nLongestPutt;
            break;
        default:
            nStat = 0;
            break;
        }
        uCmd = GBA_COMMAND(nStatID + FROMGC_REQUEST_STATS) | nStat;
        if (GbaWriteOnline(nChan, &uCmd) == 0) {
            OSReport("GbaCommunication: An error occurred to command 'FROMGC_REQUEST_STATS' (chan=%d).\n",
                     nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        if (GbaReadOnline(nChan, &uWord) == 0 || uWord >> 24 != nStatID + FROMGBA_STAT_TRANSFER) {
            OSReport("GbaCommunication: An error occurred in reading 'FROMGBA_STAT_TRANSFER' (chan=%d).\n",
                     nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        gGbaChannels[nChan].nGbaStat = uWord & GBA_VALUE_MASK;
        break;
    case FROMGC_REQUEST_SAVE_CASH:
        uCmd = GBA_COMMAND(FROMGC_REQUEST_SAVE_CASH);
        if (GbaWriteOnline(nChan, &uCmd) == 0) {
            OSReport("GbaCommunication: An error occurred to command 'FROMGC_REQUEST_SAVE_CASH' (chan=%d).\n",
                     nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        if (GbaReadOnline(nChan, &uWord) == 0 || uWord >> 24 != FROMGBA_CASH_SAVED) {
            OSReport("GbaCommunication: An error occurred in reading 'FROMGBA_CASH_SAVED' (chan=%d).\n",
                     nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        break;
    case FROMGC_REQUEST_SAVE_STAT:
        uCmd = GBA_COMMAND(FROMGC_REQUEST_SAVE_STAT);
        if (GbaWriteOnline(nChan, &uCmd) == 0) {
            OSReport("GbaCommunication: An error occurred to command 'FROMGC_REQUEST_SAVE_STAT' (chan=%d).\n",
                     nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        if (GbaReadOnline(nChan, &uWord) == 0 || uWord >> 24 != FROMGBA_STAT_SAVED) {
            OSReport("GbaCommunication: An error occurred in reading 'FROMGBA_STAT_SAVED' (chan=%d).\n",
                     nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        break;
    case FROMGC_REQUEST_UNLOCKMASK:
        uCmd = GBA_COMMAND(FROMGC_REQUEST_UNLOCKMASK) | 0xABCDEF;
        if (GbaWriteOnline(nChan, &uCmd) == 0) {
            OSReport(
                "GbaCommunication: An error occurred to command 'FROMGC_REQUEST_UNLOCKMASK' (chan=%d).\n",
                nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        if (GbaReadOnline(nChan, &uWord) == 0 || uWord >> 24 != FROMGBA_UNLOCKMASK) {
            OSReport("GbaCommunication: An error occurred in reading 'FROMGBA_UNLOCKMASK' (chan=%d).\n",
                     nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
        gGbaChannels[nChan].uUnreadUnlockMask = uWord & GBA_VALUE_MASK;
        break;
    }
}

// GBASTEP_SET_PORT: sends the GBA the context GbaOpen made for it (sent) and reads its context back
// into got, which links the port. A failed command unlinks it (GBALINK_FAILED).
static void GbaSetport(s32 nChan) {
    u32 uCmd = GBA_COMMAND(FROMGC_SETPORT);
    u32 i;

    if (GbaWriteOnline(nChan, &uCmd) == 0) {
        OSReport("GbaSetport: An error occurred to command 'FROMGC_SETPORT' (chan=%d).\n", nChan);
        gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
        Gba_SetState(GBALINK_FAILED);
        return;
    }
    for (i = 0; i < sizeof(GbaContext); i += 4) {
        if (GbaWriteOnline(nChan, (u32*)((u8*)&gGbaChannels[nChan].sent + i)) == 0) {
            OSReport("GbaSetport: An error occurred in writing  the %d(th) part of %d (chan=%d).\n", i + 1,
                     sizeof(GbaContext), nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
    }
    for (i = 0; i < sizeof(GbaContext); i += 4) {
        if (GbaReadOnline(nChan, (u32*)((u8*)&gGbaChannels[nChan].got + i)) == 0) {
            OSReport("GbaSetport: An error occurred in reading (chan=%d).\n", nChan);
            gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
            Gba_SetState(GBALINK_FAILED);
            return;
        }
    }
    gGbaChannels[nChan].nStep = GBASTEP_LINKED;
    OSReport("GbaSetPort: Channel %d is connected!\n", nChan);
    Gba_SetState(GBALINK_LINKED);
}

// GBASTEP_CONTEXT_DIFFERS: tells the GBA its context is not ours and unlinks the port
// (GBALINK_CONTEXT_DIFFERS), whether the command went through or not.
static void Gba_SendContextDiffer(s32 nChan) {
    u32 uCmd = GBA_COMMAND(FROMGC_CONTEXT_DIFFER);

    if (GbaWriteOnline(nChan, &uCmd) == 0) {
        OSReport("GbaSetport: An error occurred to command 'FROMGC_CONTEXT_DIFFER' (chan=%d).\n", nChan);
        gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
        Gba_SetState(GBALINK_CONTEXT_DIFFERS);
    } else {
        gGbaChannels[nChan].nStep = GBASTEP_UNLINKED;
        Gba_SetState(GBALINK_CONTEXT_DIFFERS);
    }
}

// Moves each port's link on one step (GbaStep); a linked port runs request nCmd, for the stat nStat
// when that is FROMGC_REQUEST_STATS. An unlinked port with a GBA on it waits up to 800 ms for the GBA
// to answer, keeping the sound and the disc-error screen going; the first to answer becomes
// gGbaPortInUse (GBALINK_FOUND). While there is one, the other ports stay unlinked, as does any port
// whose last probe (uProbe) found no GBA.
void Gba_StepPorts(s32 nCmd, s32 nStat) {
    GbaChannel* pChannel;
    s32 nChan = 0;
    u32 uStart;
    s32 nResult;
    u8* pStatus;

    do {
        pChannel = &gGbaChannels[nChan];
        if (pChannel->uProbe != SI_GBA || (gGbaPortInUse != -1 && gGbaPortInUse != nChan)) {
            pChannel->nHandshakeCode = 0;
            pChannel->nStep = GBASTEP_UNLINKED;
        } else {
            switch (pChannel->nStep) {
            case GBASTEP_UNLINKED:
                uStart = OSGetTick();
                pStatus = &pChannel->uStatus;
                do {
                    Gaud_Cycle();
                    DiscError_WaitForDrive();
                    nResult = GBAGetStatus(nChan, pStatus);
                } while (nResult != GBA_READY && OSGetTick() - uStart < GBA_ANSWER_TIMEOUT_TICKS);
                if (nResult == GBA_READY) {
                    pChannel->nStep = GBASTEP_OPEN;
                    Gba_SetState(GBALINK_FOUND);
                    gGbaPortInUse = nChan;
                }
                break;
            case GBASTEP_OPEN:
                Gba_ResetAndOpen(nChan);
                break;
            case GBASTEP_LINKED:
                GbaCommunication(nChan, nCmd, nStat);
                break;
            case GBASTEP_SET_PORT:
                GbaSetport(nChan);
                break;
            case GBASTEP_CONTEXT_DIFFERS:
                Gba_SendContextDiffer(nChan);
                break;
            default:
                OSPanic("gbacable.c", 903, "Unkonwn status.\n");
                break;
            }
        }
        nChan++;
    } while (nChan < GBA_NUM_CHANNELS);
}

// fake match: EA takes the probe's slot through an inline; &pCh->uProbe in place allocates pType
// r25, not r30
static inline u32* fn_80123E34_Read(GbaChannel* pCh) {
    return &pCh->uProbe;
}

// Reads the pads into gGbaPads (nothing else reads them). On a linked port, a new pad word from the
// GBA (uPadWord, bNewPadWord set) whose check byte holds replaces the port's buttons with the GBA's
// d-pad (bits 20-23: right, left, up, down, as the pad's right, left, up and down bits). A port in
// step 0 with no GBA transfer running (GBAGetProcessStatus not GBA_BUSY) is probed (SIProbe into
// uProbe): with no port in use the probe is repeated for up to 800 ms until it finds a GBA
// (SI_GBA), else ports other than the one in use are probed once. Unlinked ports whose last probe
// gave SI_ERROR_NO_RESPONSE (8) or SI_ERROR_UNKNOWN (0x40) are reset (PADReset).
static void Gba_ReadPads(void) {
    int nChan;
    u32 uReset = 0;
    GbaChannel* pCh;
    PADStatus* pPad;
    const u32* pMask;
    u32 uKey;
    u32 uStart;
    u8 uProc;
    u32* pType;

    PADRead(gGbaPads);
    PADClamp(gGbaPads);
    nChan = 0;
    do {
        pCh = &gGbaChannels[nChan];
        pPad = &gGbaPads[nChan];
        pMask = &gGbaPadResetBits[nChan];
        if (pCh->nStep == GBASTEP_LINKED) {
            if (pCh->bNewPadWord != 0) {
                if ((u8)pCh->uPadWord
                    == Gba_CalcCheckByte(((pCh->uPadWord >> 16) & 0xFF) | (pCh->uPadWord & 0xFF00))) {
                    uKey = pCh->uPadWord;
                    pPad->button = (((uKey >> 23) & 1) ? PAD_BUTTON_DOWN : 0) |
                                   ((((uKey >> 22) & 1) ? PAD_BUTTON_UP : 0) |
                                    ((((uKey >> 20) & 1) ? PAD_BUTTON_RIGHT : 0) | ((uKey >> 21) & 1)));
                }
            }
            pCh->bNewPadWord = 0;
        } else {
            if (pCh->nStep == GBASTEP_UNLINKED && GBAGetProcessStatus(nChan, &uProc) != GBA_BUSY) {
                if (gGbaPortInUse == -1) {
                    uStart = OSGetTick();
                    pType = fn_80123E34_Read(pCh);
                    do {
                        Gaud_Cycle();
                        DiscError_WaitForDrive();
                        *pType = SIProbe(nChan);
                    } while (*pType != SI_GBA && OSGetTick() - uStart < GBA_ANSWER_TIMEOUT_TICKS);
                } else if (nChan != gGbaPortInUse) {
                    pCh->uProbe = SIProbe(nChan);
                }
            }
            if (pCh->uProbe == SI_ERROR_NO_RESPONSE || pCh->uProbe == SI_ERROR_UNKNOWN) {
                uReset |= *pMask;
            }
        }
        nChan++;
    } while (nChan < GBA_NUM_CHANNELS);
    if (uReset != 0) {
        PADReset(uReset);
    }
}

// ---- the link's setup, its poll and state, and the menus' getters and setters ----

// Sets the link code up (GM_vGbaStartLink): keeps the disc's ID (gpGbaDiscID) and the start tick
// (gGbaInitTick), unlinks every port and makes its position word (Gba_InitChannels), and starts the
// GBA library (GBAInit).
void Gba_Init(void) {
    gpGbaDiscID = DVDGetCurrentDiskID();
    gGbaInitTick = OSGetTick();
    Gba_InitChannels();
    GBAInit();
}

// One poll of the link with no request: reads the pads (Gba_ReadPads) and steps the ports
// (Gba_StepPorts(0, 0)). It also watches the reset button: while it is held gGbaResetPressed is
// set, and the first poll after it is let go restarts the game (OSResetSystem). Called by
// Gba_UpdateLinkState and, inside wait loops, gomainloop.c's GO_vMinimalMainLoop.
void Gba_PollLink(void) {
    Gba_ReadPads();
    Gba_StepPorts(GBA_REQUEST_NONE, 0);
    if (OSGetResetButtonState() != 0) {
        gGbaResetPressed = 1;
        return;
    }
    if ((s32) gGbaResetPressed != 0) {
        OSResetSystem(OS_RESET_RESTART, 1, 0);
    }
}

// Sets the GBA link state (gGbaLinkState), which Gba_UpdateLinkState runs once a frame and the
// menus read (GM_vGbaGetLinkState): a GbaLinkState.
void Gba_SetState(s32 v) {
    gGbaLinkState = v;
}

// The GBA link state set by Gba_SetState.
s32 Gba_GetState(void) {
    return gGbaLinkState;
}

// Sets gGbaUnlocksGranted (GM_vGbaGrantUnlocks); nothing reads it.
void Gba_MarkUnlocksGranted(void) {
    gGbaUnlocksGranted = 1;
}

// The Game Boy Advance link's unlocks in the current profile: Tiger's Dream 18 and rewards 0-17.
// Sets gGbaRewardsUnlocked, which nothing reads. GM_vGbaGrantUnlocks calls it
// once per profile.
void Gba_UnlockProfileRewards(void) {
    SaveProfile* pProfile = FE_GetCurrentProfile();

    // Tiger's Dream 18 and the first 18 rewards
    pProfile->aCourseUnlocked[COURSE_TIGERS_DREAM_18] = 1;
    pProfile->aRewardUnlocked[0] = 1;
    pProfile->aRewardUnlocked[1] = 1;
    pProfile->aRewardUnlocked[2] = 1;
    pProfile->aRewardUnlocked[3] = 1;
    pProfile->aRewardUnlocked[4] = 1;
    pProfile->aRewardUnlocked[5] = 1;
    pProfile->aRewardUnlocked[6] = 1;
    pProfile->aRewardUnlocked[7] = 1;
    pProfile->aRewardUnlocked[8] = 1;
    pProfile->aRewardUnlocked[9] = 1;
    pProfile->aRewardUnlocked[10] = 1;
    pProfile->aRewardUnlocked[11] = 1;
    pProfile->aRewardUnlocked[12] = 1;
    pProfile->aRewardUnlocked[13] = 1;
    pProfile->aRewardUnlocked[14] = 1;
    pProfile->aRewardUnlocked[15] = 1;
    pProfile->aRewardUnlocked[16] = 1;
    pProfile->aRewardUnlocked[17] = 1;
    gGbaRewardsUnlocked = 1;
}

// The cash to move between the GBA and the profile: nCashToMove of the port in use. With no port in
// use (gGbaPortInUse -1) it indexes gGbaChannels[-1]: the bytes before the array
// (szFilename in SharedFileIOCallbacks.c's card state).
s32 Gba_GetCashToMove(void) {
    return gGbaChannels[gGbaPortInUse].nCashToMove;
}

// Sets the cash to move (nCashToMove of the port in use). With no port in use (gGbaPortInUse -1) it
// indexes gGbaChannels[-1]: it writes into szFilename in SharedFileIOCallbacks.c's card
// state.
void Gba_SetCashToMove(s32 n) {
    gGbaChannels[gGbaPortInUse].nCashToMove = n;
}

// Zeroes the cash to move (nCashToMove of the port in use). With no port in use (gGbaPortInUse -1)
// it indexes gGbaChannels[-1]: it writes into SharedFileIOCallbacks.c's card state.
static void Gba_ClearCashToMove(void) {
    gGbaChannels[gGbaPortInUse].nCashToMove = 0;
}

// The cash the GBA holds, as last read (nGbaCash of the port in use, request 0x70 or 0x90). With no
// port in use (gGbaPortInUse -1) it indexes gGbaChannels[-1]: SharedFileIOCallbacks.c's card state.
s32 Gba_GetCashOnGba(void) {
    return gGbaChannels[gGbaPortInUse].nGbaCash;
}

// The GBA's value of the stat last sent (nGbaStat of the port in use, request 0xB0). With no port
// in use (gGbaPortInUse -1) it indexes gGbaChannels[-1]: SharedFileIOCallbacks.c's card state.
s32 Gba_GetGbaStat(void) {
    return gGbaChannels[gGbaPortInUse].nGbaStat;
}

// Raises (1, link state 0xC) or clears the request that Gba_UpdateLinkState's state 5 sends: the
// cash to move goes to the GBA (0xD0) and off the profile.
static void Gba_SetSendCashPending(s32 v) {
    gGbaSendCashPending = v;
}

static s32 Gba_IsSendCashPending(void) {
    return gGbaSendCashPending;
}

// Raises (1, link state 0xD) or clears the request that Gba_UpdateLinkState's state 5 carries out:
// the four stats saved before the last swap (Gba_SaveProfileStat) are copied back into the profile.
static void Gba_SetRestoreStatsPending(s32 v) {
    gGbaRestoreStatsPending = v;
}

static s32 Gba_IsRestoreStatsPending(void) {
    return gGbaRestoreStatsPending;
}

// gGbaReadPending, which the menus ask for (GM_vGbaIsReadPending). Only ever 0: nothing sets it
// non-zero.
s32 Gba_IsReadPending(void) {
    return gGbaReadPending;
}

// Sets gGbaReadPending; the only call (GM_vGbaReadCashAndStats) clears it.
void Gba_SetReadPending(s32 v) {
    gGbaReadPending = v;
}

// Raises (1, link state 0xE) or clears the request that Gba_UpdateLinkState's state 5 sends: the
// GBA saves its cash (0x71).
static void Gba_SetSaveCashPending(s32 v) {
    gGbaSaveCashPending = v;
}

static s32 Gba_IsSaveCashPending(void) {
    return gGbaSaveCashPending;
}

// Raises (1, link state 0xF) or clears the request that Gba_UpdateLinkState's state 5 sends: the
// GBA saves its stats (0xD3).
static void Gba_SetSaveStatsPending(s32 v) {
    gGbaSaveStatsPending = v;
}

static s32 Gba_IsSaveStatsPending(void) {
    return gGbaSaveStatsPending;
}

// Sets gGbaCashUnsaved: while it is set, link state 0x12 takes the cash to move back off the
// profile. Every call clears it, so that undo never runs.
static void Gba_SetCashUnsaved(s32 v) {
    gGbaCashUnsaved = v;
}

static s32 Gba_IsCashUnsaved(void) {
    return gGbaCashUnsaved;
}

// Sets gGbaStatsUnsaved: while it is set, link state 0x12 copies the stats saved before the swap
// back into the profile. Every call clears it, so that undo never runs.
static void Gba_SetStatsUnsaved(s32 v) {
    gGbaStatsUnsaved = v;
}

static s32 Gba_IsStatsUnsaved(void) {
    return gGbaStatsUnsaved;
}

// Sets gGbaUndoTransfer: while it is set, GM_vGbaReadCashAndStats turns link state 7 into 0xC (send
// the cash back) and 9 into 0xD (restore the stats). The only call clears it.
void Gba_SetUndoTransfer(s32 v) {
    gGbaUndoTransfer = v;
}

// gGbaUndoTransfer (GM_vGbaReadCashAndStats); only ever 0.
s32 Gba_IsUndoTransfer(void) {
    return gGbaUndoTransfer;
}

// No port in use (gGbaPortInUse -1): every port may be searched for a GBA again. Link state 0 calls
// it.
static void Gba_ClearPortInUse(void) {
    gGbaPortInUse = -1;
}

// Keeps nValue as the profile's stat nStat (0 best round, 1 holes in one, 2 longest drive, 3
// longest putt) as it was before a stat swap with the GBA; other numbers are ignored.
static void Gba_SaveProfileStat(s32 nStat, s32 nValue) {
    switch (nStat) {
    case GBASTAT_BEST_ROUND:
        gGbaSavedBestRound = nValue;
        return;
    case GBASTAT_HOLES_IN_ONE:
        gGbaSavedHolesInOne = nValue;
        return;
    case GBASTAT_LONGEST_DRIVE:
        gGbaSavedLongestDrive = nValue;
        return;
    case GBASTAT_LONGEST_PUTT:
        gGbaSavedLongestPutt = nValue;
        return;
    }
}

// The profile's stat nStat (0 best round, 1 holes in one, 2 longest drive, 3 longest putt) as
// Gba_SaveProfileStat kept it; 0 for other numbers.
static s32 Gba_GetSavedProfileStat(s32 nStat) {
    switch (nStat) {
    case GBASTAT_BEST_ROUND:
        return gGbaSavedBestRound;
    case GBASTAT_HOLES_IN_ONE:
        return gGbaSavedHolesInOne;
    case GBASTAT_LONGEST_DRIVE:
        return gGbaSavedLongestDrive;
    case GBASTAT_LONGEST_PUTT:
        return gGbaSavedLongestPutt;
    default:
        return 0;
    }
}

// The GBA link's state machine, run once a frame (gomainloop.c's GO_vRenderFE) by the state
// Gba_SetState sets. 0 frees the port in use, waits 15 frames and goes to 1; 1 polls (Gba_PollLink)
// and gives up (0x11) after 4 s; 2, 7 and 9 poll; 4 (just linked) polls, zeroes the cash to move
// and goes to 5; 5 polls and carries out one pending request: cash to the GBA (0xD0, taken off the
// profile), the stats saved before a swap copied back into the profile, or the save-cash /
// save-stats requests (0x71 / 0xD3). 6 takes the cash to move (the menus set it,
// GM_vGbaAddCashToMove) from the GBA (0x90) into the profile, has the GBA save its cash (0x71) and
// goes to 7. 8 keeps a copy of the profile's four stats and swaps each with the GBA (0xB0), keeping
// for the best round the lower one that is set (0 and 0xFF from the GBA mean unset only while the
// profile has none), adding the GBA's holes in one, and keeping the longer drive and putt; when no
// command failed it has the GBA save them (0xD3) and goes to 9. 0x12 undoes what gGbaCashUnsaved
// and gGbaStatsUnsaved mark (neither is set). 0xC-0xF raise the send-cash,
// restore-stats, save-cash and save-stats requests and go back to 5; only 0xC and 0xD are ever set
// (GM_vGbaReadCashAndStats), and only while gGbaUndoTransfer is set, which it never is.
void Gba_UpdateLinkState(void) {
    SaveProfile* pProfile;
    s32 bFailed;
    s32 nOld;
    s32 nGot;

    if (Gba_GetState() == GBALINK_START) {
        gGbaSearchStartTick = OSGetTick();
        Gba_ClearPortInUse();
        gGbaSearchDelayFrames = 15;
        Gba_SetState(GBALINK_SEARCHING);
    } else if (Gba_GetState() == GBALINK_SEARCHING) {
        if (gGbaSearchDelayFrames == 0) {
            Gba_PollLink();
        } else {
            gGbaSearchDelayFrames--;
        }
        if (OSGetTick() - gGbaSearchStartTick > OS_TICKS_PER_MS * 4000) {
            Gba_SetState(GBALINK_NOT_FOUND);
        }
    } else if (Gba_GetState() == GBALINK_FOUND) {
        Gba_PollLink();
    } else if (Gba_GetState() == GBALINK_LINKED) {
        Gba_PollLink();
        Gba_SetCashToMove(0);
        Gba_SetState(GBALINK_IDLE);
    } else if (Gba_GetState() == GBALINK_IDLE) {
        Gba_PollLink();
        if (Gba_IsSendCashPending()) {
            Gba_StepPorts(FROMGC_REQUEST_CASH2GBA, 0);
            pProfile = FE_GetCurrentProfile();
            pProfile->nCurrentCash -= Gba_GetCashToMove();
            Gba_ClearCashToMove();
            Gba_SetSendCashPending(0);
        } else if (Gba_IsRestoreStatsPending()) {
            pProfile = FE_GetCurrentProfile();
            pProfile->nBestRound = Gba_GetSavedProfileStat(GBASTAT_BEST_ROUND);
            pProfile->nHolesInOne = Gba_GetSavedProfileStat(GBASTAT_HOLES_IN_ONE);
            pProfile->nLongestDrive = Gba_GetSavedProfileStat(GBASTAT_LONGEST_DRIVE);
            pProfile->nLongestPutt = Gba_GetSavedProfileStat(GBASTAT_LONGEST_PUTT);
            Gba_SetRestoreStatsPending(0);
        } else if (Gba_IsSaveCashPending()) {
            Gba_StepPorts(FROMGC_REQUEST_SAVE_CASH, 0);
            Gba_SetCashUnsaved(0);
            Gba_SetSaveCashPending(0);
        } else if (Gba_IsSaveStatsPending()) {
            Gba_StepPorts(FROMGC_REQUEST_SAVE_STAT, 0);
            Gba_SetStatsUnsaved(0);
            Gba_SetSaveStatsPending(0);
        }
    } else if (Gba_GetState() == GBALINK_FAILED) {
        if (Gba_IsCashUnsaved()) {
            pProfile = FE_GetCurrentProfile();
            pProfile->nCurrentCash -= Gba_GetCashToMove();
            Gba_ClearCashToMove();
            Gba_SetCashUnsaved(0);
        }
        if (Gba_IsStatsUnsaved()) {
            pProfile = FE_GetCurrentProfile();
            pProfile->nBestRound = Gba_GetSavedProfileStat(GBASTAT_BEST_ROUND);
            pProfile->nHolesInOne = Gba_GetSavedProfileStat(GBASTAT_HOLES_IN_ONE);
            pProfile->nLongestDrive = Gba_GetSavedProfileStat(GBASTAT_LONGEST_DRIVE);
            pProfile->nLongestPutt = Gba_GetSavedProfileStat(GBASTAT_LONGEST_PUTT);
            Gba_SetStatsUnsaved(0);
        }
    } else if (Gba_GetState() == GBALINK_TAKE_CASH) {
        Gba_StepPorts(FROMGC_REQUEST_CASHXFER, 0);
        if (Gba_GetState() != GBALINK_FAILED) {
            pProfile = FE_GetCurrentProfile();
            pProfile->nCurrentCash += Gba_GetCashToMove();
            Gba_StepPorts(FROMGC_REQUEST_SAVE_CASH, 0);
            Gba_SetCashToMove(0);
            Gba_SetState(GBALINK_CASH_TAKEN);
        }
    } else if (Gba_GetState() == GBALINK_SWAP_STATS) {
        bFailed = 0;
        pProfile = FE_GetCurrentProfile();
        Gba_SaveProfileStat(GBASTAT_BEST_ROUND, pProfile->nBestRound);
        Gba_SaveProfileStat(GBASTAT_HOLES_IN_ONE, pProfile->nHolesInOne);
        Gba_SaveProfileStat(GBASTAT_LONGEST_DRIVE, pProfile->nLongestDrive);
        Gba_SaveProfileStat(GBASTAT_LONGEST_PUTT, pProfile->nLongestPutt);

        // the best round: when ours is unset (<= 0), the GBA's if it is set (not 0 or 0xFF);
        // else the lower of the two
        Gba_StepPorts(FROMGC_REQUEST_STATS, GBASTAT_BEST_ROUND);
        if (Gba_GetState() == GBALINK_FAILED) {
            bFailed = 1;
        }
        nOld = Gba_GetSavedProfileStat(GBASTAT_BEST_ROUND);
        nGot = Gba_GetGbaStat();
        if (nOld <= 0) {
            if (nGot != 0 && nGot != 0xFF) {
                pProfile->nBestRound = nGot;
            }
        } else if (nOld > nGot) {
            pProfile->nBestRound = nGot;
        }

        // the GBA's count is added
        Gba_StepPorts(FROMGC_REQUEST_STATS, GBASTAT_HOLES_IN_ONE);
        if (Gba_GetState() == GBALINK_FAILED) {
            bFailed = 1;
        }
        pProfile->nHolesInOne += Gba_GetGbaStat();

        // the longest drive and the longest putt: the higher
        Gba_StepPorts(FROMGC_REQUEST_STATS, GBASTAT_LONGEST_DRIVE);
        if (Gba_GetState() == GBALINK_FAILED) {
            bFailed = 1;
        }
        if (Gba_GetSavedProfileStat(GBASTAT_LONGEST_DRIVE) < Gba_GetGbaStat()) {
            pProfile->nLongestDrive = Gba_GetGbaStat();
        }
        Gba_StepPorts(FROMGC_REQUEST_STATS, GBASTAT_LONGEST_PUTT);
        if (Gba_GetState() == GBALINK_FAILED) {
            bFailed = 1;
        }
        if (Gba_GetSavedProfileStat(GBASTAT_LONGEST_PUTT) < Gba_GetGbaStat()) {
            pProfile->nLongestPutt = Gba_GetGbaStat();
        }
        if (bFailed == 0) {
            Gba_StepPorts(FROMGC_REQUEST_SAVE_STAT, 0);
            Gba_SetState(GBALINK_STATS_SWAPPED);
        }
    } else if (Gba_GetState() == GBALINK_CASH_TAKEN) {
        Gba_PollLink();
    } else if (Gba_GetState() == GBALINK_STATS_SWAPPED) {
        Gba_PollLink();
    } else if (Gba_GetState() == GBALINK_SEND_CASH) {
        Gba_SetSendCashPending(1);
        Gba_SetState(GBALINK_IDLE);
    } else if (Gba_GetState() == GBALINK_RESTORE_STATS) {
        Gba_SetRestoreStatsPending(1);
        Gba_SetState(GBALINK_IDLE);
    } else if (Gba_GetState() == GBALINK_SAVE_CASH) {
        Gba_SetSaveCashPending(1);
        Gba_SetState(GBALINK_IDLE);
    } else if (Gba_GetState() == GBALINK_SAVE_STATS) {
        Gba_SetSaveStatsPending(1);
        Gba_SetState(GBALINK_IDLE);
    } else {
        // the state is read once more with nothing done
        Gba_GetState();
    }
}
