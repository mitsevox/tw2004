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
s32 gbGbaResetPressed;            // the reset button is held: Gba_PollLink resets once it is let go
s32 gbGbaStatsUnsaved;            // makes GBALINK_FAILED restore the saved stats; only ever 0
s32 gbGbaCashUnsaved;             // makes GBALINK_FAILED take the moved cash back; only ever 0
s32 gbGbaUndoTransfer;            // makes GM_vGbaReadCashAndStats undo a finished transfer
                                  // (GBALINK_SEND_CASH, GBALINK_RESTORE_STATS); only ever 0
s32 gbGbaSaveStatsPending;        // request: the GBA saves its stats; never raised
s32 gbGbaSaveCashPending;         // request: the GBA saves its cash; never raised
s32 gbGbaReadPending;             // answered by GM_vGbaIsReadPending; only ever 0
s32 gbGbaRestoreStatsPending;     // request: the saved stats go back into the profile; never raised
s32 gbGbaSendCashPending;         // request: the cash to move goes to the GBA; never raised
s32 gbGbaRewardsUnlocked;         // set by Gba_UnlockProfileRewards; never read
s32 gbGbaUnlocksGranted;          // set by Gba_MarkUnlocksGranted; never read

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

// fake match: an inline that only steers the compiler, in place of &pChannel->uProbe
static inline u32* Gba_GetProbeSlot(GbaChannel* pChannel) {
    return &pChannel->uProbe;
}

// Reads the pads into gGbaPads, which nothing else reads, and looks for GBAs on the ports:
// - On a linked port, a new pad word from the GBA whose check byte holds replaces the port's buttons
//   with the GBA's d-pad.
// - An unlinked port with no GBA transfer running is probed: for up to 800 ms until it shows a GBA
//   while no port is in use, and once when another port is.
// - Any port but a linked one whose last probe gave SI_ERROR_NO_RESPONSE or SI_ERROR_UNKNOWN has its
//   pad reset.
static void Gba_ReadPads(void) {
    int nChan;
    u32 uReset = 0;
    GbaChannel* pChannel;
    PADStatus* pPad;
    const u32* pResetBit;
    u32 uPadWord;
    u32 uStart;
    u8 nPercent;
    u32* pProbe;

    PADRead(gGbaPads);
    PADClamp(gGbaPads);
    nChan = 0;
    do {
        pChannel = &gGbaChannels[nChan];
        pPad = &gGbaPads[nChan];
        pResetBit = &gGbaPadResetBits[nChan];
        if (pChannel->nStep == GBASTEP_LINKED) {
            if (pChannel->bNewPadWord != 0) {
                if ((u8)pChannel->uPadWord == Gba_CalcCheckByte(((pChannel->uPadWord >> 16) & 0xFF) |
                                                                (pChannel->uPadWord & 0xFF00))) {
                    uPadWord = pChannel->uPadWord;
                    pPad->button = (((uPadWord >> GBA_PADWORD_DOWN_SHIFT) & 1) ? PAD_BUTTON_DOWN : 0) |
                                   ((((uPadWord >> GBA_PADWORD_UP_SHIFT) & 1) ? PAD_BUTTON_UP : 0) |
                                    ((((uPadWord >> GBA_PADWORD_RIGHT_SHIFT) & 1) ? PAD_BUTTON_RIGHT : 0) |
                                     (((uPadWord >> GBA_PADWORD_LEFT_SHIFT) & 1) ? PAD_BUTTON_LEFT : 0)));
                }
            }
            pChannel->bNewPadWord = 0;
        } else {
            if (pChannel->nStep == GBASTEP_UNLINKED && GBAGetProcessStatus(nChan, &nPercent) != GBA_BUSY) {
                if (gGbaPortInUse == -1) {
                    uStart = OSGetTick();
                    pProbe = Gba_GetProbeSlot(pChannel);
                    do {
                        Gaud_Cycle();
                        DiscError_WaitForDrive();
                        *pProbe = SIProbe(nChan);
                    } while (*pProbe != SI_GBA && OSGetTick() - uStart < GBA_ANSWER_TIMEOUT_TICKS);
                } else if (nChan != gGbaPortInUse) {
                    pChannel->uProbe = SIProbe(nChan);
                }
            }
            if (pChannel->uProbe == SI_ERROR_NO_RESPONSE || pChannel->uProbe == SI_ERROR_UNKNOWN) {
                uReset |= *pResetBit;
            }
        }
        nChan++;
    } while (nChan < GBA_NUM_CHANNELS);
    if (uReset != 0) {
        PADReset(uReset);
    }
}

// ---- the link's setup, its poll and state, and the menus' getters and setters ----

// Sets the link code up (GM_vGbaStartLink): keeps the disc's ID and the start tick, unlinks every port
// and makes its position word, and starts the GBA library.
void Gba_Init(void) {
    gpGbaDiscID = DVDGetCurrentDiskID();
    gGbaInitTick = OSGetTick();
    Gba_InitChannels();
    GBAInit();
}

// One poll of the link with no request: reads the pads and steps the ports. It also watches the reset
// button: the first poll after it is let go restarts the game. Gba_UpdateLinkState polls, and so does
// gomainloop.c's GO_vMinimalMainLoop inside a loop that waits.
void Gba_PollLink(void) {
    Gba_ReadPads();
    Gba_StepPorts(GBA_REQUEST_NONE, 0);
    if (OSGetResetButtonState() != 0) {
        gbGbaResetPressed = 1;
        return;
    }
    if (gbGbaResetPressed != 0) {
        OSResetSystem(OS_RESET_RESTART, 1, 0);
    }
}

// Sets the link state (GbaLinkState), which Gba_UpdateLinkState acts on once a frame and the menus read
// (GM_vGbaGetLinkState).
void Gba_SetState(s32 nState) {
    gGbaLinkState = nState;
}

s32 Gba_GetState(void) {
    return gGbaLinkState;
}

// Notes that the link's unlocks were given (GM_vGbaGrantUnlocks); nothing reads it.
void Gba_MarkUnlocksGranted(void) {
    gbGbaUnlocksGranted = 1;
}

// Unlocks what the Game Boy Advance link gives the current profile: Tiger's Dream 18 and every reward.
// GM_vGbaGrantUnlocks calls it once per profile.
void Gba_UnlockProfileRewards(void) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    int i;

    pProfile->aCourseUnlocked[COURSE_TIGERS_DREAM_18] = 1;
    for (i = 0; i < SAVE_NUM_REWARDS; i++) {
        pProfile->aRewardUnlocked[i] = 1;
    }
    gbGbaRewardsUnlocked = 1;
}

// The cash to move between the GBA and the profile.
s32 Gba_GetCashToMove(void) {
    return gGbaChannels[gGbaPortInUse].nCashToMove;
}

void Gba_SetCashToMove(s32 nCash) {
    gGbaChannels[gGbaPortInUse].nCashToMove = nCash;
}

static void Gba_ClearCashToMove(void) {
    gGbaChannels[gGbaPortInUse].nCashToMove = 0;
}

// The cash the GBA holds, as last read (FROMGC_REQUEST_CASHDATA, FROMGC_REQUEST_CASHXFER).
s32 Gba_GetCashOnGba(void) {
    return gGbaChannels[gGbaPortInUse].nGbaCash;
}

// The GBA's value of the stat last swapped (FROMGC_REQUEST_STATS).
s32 Gba_GetGbaStat(void) {
    return gGbaChannels[gGbaPortInUse].nGbaStat;
}

// The request to send the cash to move to the GBA and take it off the profile, which GBALINK_IDLE
// carries out. Only GBALINK_SEND_CASH would raise it, and that state is never reached.
static void Gba_SetSendCashPending(s32 bPending) {
    gbGbaSendCashPending = bPending;
}

static s32 Gba_IsSendCashPending(void) {
    return gbGbaSendCashPending;
}

// The request to copy the four saved stats (Gba_SaveProfileStat) back into the profile, which
// GBALINK_IDLE carries out. Only GBALINK_RESTORE_STATS would raise it, and that state is never reached.
static void Gba_SetRestoreStatsPending(s32 bPending) {
    gbGbaRestoreStatsPending = bPending;
}

static s32 Gba_IsRestoreStatsPending(void) {
    return gbGbaRestoreStatsPending;
}

// What the menus ask with GM_vGbaIsReadPending. It is only ever 0: the one call that sets it
// (GM_vGbaReadCashAndStats) clears it.
s32 Gba_IsReadPending(void) {
    return gbGbaReadPending;
}

void Gba_SetReadPending(s32 bPending) {
    gbGbaReadPending = bPending;
}

// The request to have the GBA save its cash, which GBALINK_IDLE carries out. Only GBALINK_SAVE_CASH
// would raise it, and that state is never reached.
static void Gba_SetSaveCashPending(s32 bPending) {
    gbGbaSaveCashPending = bPending;
}

static s32 Gba_IsSaveCashPending(void) {
    return gbGbaSaveCashPending;
}

// The request to have the GBA save its stats, which GBALINK_IDLE carries out. Only GBALINK_SAVE_STATS
// would raise it, and that state is never reached.
static void Gba_SetSaveStatsPending(s32 bPending) {
    gbGbaSaveStatsPending = bPending;
}

static s32 Gba_IsSaveStatsPending(void) {
    return gbGbaSaveStatsPending;
}

// Whether GBALINK_FAILED takes the cash to move back off the profile. Every call clears it, so that
// undo never runs.
static void Gba_SetCashUnsaved(s32 bUnsaved) {
    gbGbaCashUnsaved = bUnsaved;
}

static s32 Gba_IsCashUnsaved(void) {
    return gbGbaCashUnsaved;
}

// Whether GBALINK_FAILED copies the four saved stats back into the profile. Every call clears it, so
// that undo never runs.
static void Gba_SetStatsUnsaved(s32 bUnsaved) {
    gbGbaStatsUnsaved = bUnsaved;
}

static s32 Gba_IsStatsUnsaved(void) {
    return gbGbaStatsUnsaved;
}

// Whether GM_vGbaReadCashAndStats undoes a finished transfer: GBALINK_CASH_TAKEN becomes
// GBALINK_SEND_CASH, and GBALINK_STATS_SWAPPED becomes GBALINK_RESTORE_STATS. The only call clears it.
void Gba_SetUndoTransfer(s32 bUndo) {
    gbGbaUndoTransfer = bUndo;
}

s32 Gba_IsUndoTransfer(void) {
    return gbGbaUndoTransfer;
}

// Leaves no port in use, so a GBA is looked for on every port again.
static void Gba_ClearPortInUse(void) {
    gGbaPortInUse = -1;
}

// Keeps nValue as the profile's stat nStat (GbaStat) from before a swap with the GBA.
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

// The profile's stat nStat (GbaStat) as Gba_SaveProfileStat kept it.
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

// Acts on the link state (GbaLinkState), once a frame from GO_vRenderFE:
// - GBALINK_START leaves no port in use and starts the search. GBALINK_SEARCHING waits 15 frames, then
//   polls, and ends as GBALINK_NOT_FOUND once 4 seconds have passed.
// - GBALINK_LINKED polls, zeroes the cash to move and goes to GBALINK_IDLE, which polls and would carry
//   out a pending request, but none is ever raised.
// - GBALINK_TAKE_CASH takes the cash to move (the menus set it, GM_vGbaAddCashToMove) from the GBA into
//   the profile and has the GBA save its cash.
// - GBALINK_SWAP_STATS saves the profile's four stats and swaps each with the GBA's: the profile gets
//   the lower best round (the GBA's when it has none itself), the GBA's holes in one on top of its own,
//   and the longer drive and putt. If no swap failed, the GBA saves its stats.
// - GBALINK_FOUND, GBALINK_CASH_TAKEN and GBALINK_STATS_SWAPPED only poll.
// - GBALINK_FAILED would undo an unsaved transfer, but none is ever marked as one.
// - GBALINK_SEND_CASH to GBALINK_SAVE_STATS, never reached, would raise a request and go to GBALINK_IDLE.
void Gba_UpdateLinkState(void) {
    SaveProfile* pProfile;
    s32 bFailed;
    s32 nSavedBestRound;
    s32 nGbaBestRound;

    if (Gba_GetState() == GBALINK_START) {
        gGbaSearchStartTick = OSGetTick();
        Gba_ClearPortInUse();
        gGbaSearchDelayFrames = GBA_SEARCH_DELAY_FRAMES;
        Gba_SetState(GBALINK_SEARCHING);
    } else if (Gba_GetState() == GBALINK_SEARCHING) {
        if (gGbaSearchDelayFrames == 0) {
            Gba_PollLink();
        } else {
            gGbaSearchDelayFrames--;
        }
        if (OSGetTick() - gGbaSearchStartTick > GBA_SEARCH_TIMEOUT_TICKS) {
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

        // the best round: when the profile has none, the GBA's if it has one;
        // else the lower of the two
        Gba_StepPorts(FROMGC_REQUEST_STATS, GBASTAT_BEST_ROUND);
        if (Gba_GetState() == GBALINK_FAILED) {
            bFailed = 1;
        }
        nSavedBestRound = Gba_GetSavedProfileStat(GBASTAT_BEST_ROUND);
        nGbaBestRound = Gba_GetGbaStat();
        if (nSavedBestRound <= 0) {
            if (nGbaBestRound != 0 && nGbaBestRound != GBA_BEST_ROUND_UNSET) {
                pProfile->nBestRound = nGbaBestRound;
            }
        } else if (nSavedBestRound > nGbaBestRound) {
            pProfile->nBestRound = nGbaBestRound;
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
        // the other states have nothing to do
        Gba_GetState();
    }
}
