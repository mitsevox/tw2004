// startUp.c: the boot-time memory-card checks (a status per card, and the hint each sends the front end),
// run by the start-up screens' messages (StartupMessages.c), and the 'LEGL' stream: two legal-screen
// pictures (uiProcessPolygon.c shows the first at boot).

#include "core/startup.h"
#include "core/memcard.h"
#include "game/frontend.h"
#include "frontend/uistudio.h"
#include "frontend/fe.h"

static s32    Startup_ReadCardStatus(int nPort, int nSlot);
static void   Startup_HintCardWrongSectorSize(void);
static void   Startup_HintCardNotMemoryCard(void);
static void   Startup_HintCardIoError(void);
static void   Startup_HintCardBroken(void);
static void   Startup_HintCardStatus11(void);
static void   Startup_HintCardUnformatted(void);
static void   Startup_SendNoCardsMsg(void);
static void   Startup_SendSlotBEmptyMsg(void);
static void   Startup_SendCardReadyMsg(void);
static void   Startup_SendCardFullMsg(void);
static void   Startup_SendSaveDamagedMsg(void);
static void   Startup_UpdateCardStatuses(void);
static u8     Startup_AreAllSlotsEmpty(void);
static void   Startup_LoadLegalPicture(TStreamData* pObject);

s32 gStartupCardSlot = -1;      // } the slot and port the card checks and reports reached; -1 to
s32 gStartupCardPort = -1;      // } start again
u8  gbStartupCardLoad = 1;      // the boot-time load goes ahead: set by Startup_ReadCardStatus,
                                // cleared by Startup_SkipCardLoad, tested by Startup_LoadFromCard

// The memory-card status table: for each port, gStartupCardSlotsPerPort[port] slots (always 1),
// each with the status Startup_ReadCardStatus read (gStartupCardStatus), the status last reported
// (gStartupCardReportedStatus) and whether it has been reported (gbStartupCardReported).
s32    gStartupCardStatus[MC_NUM_PORTS][MC_NUM_SLOTS];
s32    gStartupCardReportedStatus[MC_NUM_PORTS][MC_NUM_SLOTS];
s32    gbStartupCardReported[MC_NUM_PORTS][MC_NUM_SLOTS];
s32    gStartupCardSlotsPerPort[MC_NUM_PORTS];

void*  gpLegalPicture;          // the first 'LEGL' object's copy (Startup_LoadLegalPicture keeps two)
void*  gpLegalPicture2;         // the second one's (nothing reads it)
u32    gLegalPictureSize;       // the first one's size
u32    gLegalPicture2Size;      // the second one's
s32    gNumLegalPictures;       // how many it has kept, 0..2
u8     gbStartupUnreadUserLoaded; // MC_LoadInitialUser's answer (Startup_LoadFromCard); never read

// Start-up message 19's work: skip the boot-time load (Startup_LoadFromCard then only sends hint
// 0x86) until the next card check (Startup_ReadCardStatus) sets gbStartupCardLoad again.
void Startup_SkipCardLoad(void) {
    gbStartupCardLoad = 0;
}

// Start-up message 6's work, the boot-time load: when Startup_SkipCardLoad has cleared
// gbStartupCardLoad, only send hint 0x86 (the one MC_LoadOptionsFromFirstCardFound sends when it finds
// no save); else load the options from the first card with a good save, then the last user
// (MC_LoadInitialUser; its answer goes to gbStartupUnreadUserLoaded, which nothing reads).
void Startup_LoadFromCard(void) {
    MsgArg arg;
    if (!gbStartupCardLoad) {
        Mem_set(&arg, 0, sizeof(arg));
        UISDoHint(gpFrontEnd->pHandler, 0x86, 1, (s32*)&arg);
        return;
    }
    MC_Connect();
    MC_LoadOptionsFromFirstCardFound();
    gbStartupUnreadUserLoaded = MC_LoadInitialUser();
    MC_Disconnect();
}

// The status of the card in nPort, nSlot for the status table (gStartupCardStatus): 0 no card, 7 not a
// memory card, 6 a sector size other than 0x2000, 8 an I/O error, 9 broken, 1 unformatted or with
// an encoding error, 10 its save file is damaged (fn_8009EE28 answers MC_ERR_BADDATA), 3 when it
// has the free blocks and directory entries a save needs (the game's save and the EA Sports Bio:
// save kinds 0 and 3, and the new files MC_GetSaveFilesNeeded and fn_8009D50C count), else 2. Also
// sets gbStartupCardLoad (the boot-time load goes ahead).
static s32 Startup_ReadCardStatus(int nPort, int nSlot) {
    MCCardState card;
    CardPos pos;
    s32 nStatus = 0;
    s32 nBlocks;
    s32 nBlocks3;
    s32 nFiles;
    gbStartupCardLoad = 1;
    MC_GetMC(&card, nPort, nSlot);
    if (card.uFlags & MC_CARD_PRESENT) {
        if (card.uFlags & MC_CARD_WRONGDEVICE) {
            nStatus = 7;
        } else if (card.nSectorSize != 0x2000) {
            nStatus = 6;
        } else if (card.uFlags & MC_CARD_IOERROR) {
            nStatus = 8;
        } else if (card.uFlags & MC_CARD_BROKEN) {
            nStatus = 9;
        } else if (card.uFlags & MC_CARD_FORMATTED) {
            if (card.uFlags & MC_CARD_ENCODING) {
                nStatus = 1;
            } else {
                pos.nPort = nPort;
                pos.nSlot = nSlot;
                MC_SetCurrentFileType(MC_FILETYPE_OPTIONS);
                nStatus = 2;
                nBlocks = MC_CallActionFnMemoryRequired(&pos);
                MC_SetCurrentFileType(MC_FILETYPE_EASBIO);
                nBlocks3 = MC_CallActionFnMemoryRequired(&pos);
                MC_SetCurrentFileType(MC_FILETYPE_OPTIONS);
                nBlocks += nBlocks3;
                nFiles = fn_8009D50C(nPort, nSlot) + MC_GetSaveFilesNeeded(nPort, nSlot);
                if (fn_8009EE28(nPort, nSlot) == MC_ERR_BADDATA) {
                    nStatus = 10;
                } else if (card.nFreeBlocks >= nBlocks && card.nFreeFiles >= nFiles) {
                    nStatus = 3;
                }
            }
        } else {
            nStatus = 1;
        }
    }
    return nStatus;
}

// Start-up message 1's work: check both cards from scratch, every status marked not yet reported
// (the multitap test gives a port one slot either way), and send the front end the hint for the
// first card that needs one, keeping its port and slot in gStartupCardPort and gStartupCardSlot: status 1
// hint 0x83, 2 0x82, 6 0x87, 7 0x88, 8 0x89, 9 0x8A, 10 and 11 0x8C. Status 0 is passed over (its
// hint 0x8B is never sent). Any other status (3: a card ready for the save)
// ends the search with hint 0x80; when no card stops it, hint 0x81, and the port and slot go back
// to -1.
void Startup_CheckCards(void) {
    int i;
    int j;
    int n;
    u8 bFound;
    MC_Connect();
    gStartupCardSlot = -1;
    gStartupCardPort = -1;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        gbStartupCardReported[i][0] = 0;
        if (MC_IsMultitapPluggedIn(i)) {
            gStartupCardSlotsPerPort[i] = n = 1;
        } else {
            gStartupCardSlotsPerPort[i] = n = 1;
        }
        for (j = 0; j < n; j++) {
            gStartupCardStatus[i][j] = 0;
        }
        for (j = 0; j < n; j++) {
            gStartupCardStatus[i][j] = Startup_ReadCardStatus(i, j);
            gStartupCardReportedStatus[i][j] = gStartupCardStatus[i][j];
        }
    }
    bFound = 0;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        for (j = 0; j < MC_NUM_SLOTS; j++) {
            switch (gStartupCardStatus[i][j]) {
            case 0:
                // never true: the search gets to port 1 only when port 0's status is 0 (every other
                // port-0 status returns or jumps out first)
                if (i == 1 && gStartupCardStatus[0][0] != 0) {
                    gStartupCardSlot = j;
                    gStartupCardPort = i;
                    Startup_SendSlotBEmptyMsg();
                    MC_Disconnect();
                    return;
                }
                break;
            case 1:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardUnformatted();
                MC_Disconnect();
                return;
            case 10:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_SendSaveDamagedMsg();
                MC_Disconnect();
                return;
            case 6:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardWrongSectorSize();
                MC_Disconnect();
                return;
            case 7:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardNotMemoryCard();
                MC_Disconnect();
                return;
            case 8:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardIoError();
                MC_Disconnect();
                return;
            case 9:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardBroken();
                MC_Disconnect();
                return;
            case 11:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardStatus11();
                MC_Disconnect();
                return;
            case 2:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_SendCardFullMsg();
                MC_Disconnect();
                return;
            case 3:
            case 4:
            case 5:
            default:
                bFound = 1;
                // fake match: leaves both loops in one jump (a flag test after each loop adds code)
                goto done;
            }
        }
    }
done:
    MC_Disconnect();
    gStartupCardSlot = j;
    gStartupCardPort = i;
    if (bFound) {
        Startup_SendCardReadyMsg();
    } else {
        gStartupCardSlot = -1;
        gStartupCardPort = -1;
        Startup_SendNoCardsMsg();
    }
}

// The messages below have no values: their one value is cleared and not counted.

// Hint 0x87 to the front end: the card's sector size is not 0x2000 (status 6).
static void Startup_HintCardWrongSectorSize(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, 0x87, 0, (s32*)&arg);
}

// Hint 0x88 to the front end: the device in the slot is not a memory card (status 7).
static void Startup_HintCardNotMemoryCard(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, 0x88, 0, (s32*)&arg);
}

// Hint 0x89 to the front end: the card has an I/O error (status 8).
static void Startup_HintCardIoError(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, 0x89, 0, (s32*)&arg);
}

// Hint 0x8A to the front end: the card is broken (status 9).
static void Startup_HintCardBroken(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, 0x8A, 0, (s32*)&arg);
}

// Hint 0x8C to the front end for status 11, the hint status 10 (a damaged save) also sends.
// Startup_ReadCardStatus never answers 11, so nothing reaches this.
static void Startup_HintCardStatus11(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, 0x8C, 0, (s32*)&arg);
}

// Hint 0x83 to the front end: the card is unformatted or has an encoding error (status 1).
static void Startup_HintCardUnformatted(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, 0x83, 0, (s32*)&arg);
}

// The start-up card check's message 0x81 to the front end: no card in either slot (Startup_CheckCards
// sends it when every card status is 0).
static void Startup_SendNoCardsMsg(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, 0x81, 0, (s32*)&arg);
}

// The start-up card check's message 0x8B to the front end, meant for port 1 (slot B) empty while
// port 0 has a card. Never sent: Startup_CheckCards tests for it only after port 0's status was found to
// be 0 (every other status of port 0 returns or leaves the loops first).
static void Startup_SendSlotBEmptyMsg(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, 0x8B, 0, (s32*)&arg);
}

// The start-up card check's message 0x80 to the front end: a card is ready for the save
// (Startup_CheckCards: status 3, formatted with room for the game's save and the EA Sports Bio; also 4, 5
// or out of range, which Startup_ReadCardStatus never gives).
static void Startup_SendCardReadyMsg(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, 0x80, 0, (s32*)&arg);
}

// The start-up card check's message 0x82 to the front end: a formatted card without the free blocks
// or directory entries the game's save and the EA Sports Bio need (status 2).
static void Startup_SendCardFullMsg(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, 0x82, 0, (s32*)&arg);
}

// The start-up card check's message 0x8C to the front end: the card's save file is damaged (status
// 10: neither the save file nor its backup is a good save, MC_ERR_BADDATA).
// Startup_HintCardStatus11 sends the same message for status 11.
static void Startup_SendSaveDamagedMsg(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, 0x8C, 0, (s32*)&arg);
}

// Re-read every card's status (Startup_ReadCardStatus) into the status table; a status that changed is marked
// not yet reported, and a port whose slot count changed has its entries cleared first. Here and in
// Startup_AreAllSlotsEmpty and Startup_FindNextCardWithStatus the code tests for a multitap
// (MC_IsMultitapPluggedIn) but gives the port one slot either way.
static void Startup_UpdateCardStatuses(void) {
    int j;
    int i;
    s32 n;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        if (MC_IsMultitapPluggedIn(i)) {
            n = 1;
        } else {
            n = 1;
        }
        if (gStartupCardSlotsPerPort[i] != n) {
            gStartupCardSlotsPerPort[i] = n;
            gStartupCardStatus[i][0] = 0;
            gStartupCardReportedStatus[i][0] = 0;
            gbStartupCardReported[i][0] = 0;
        }
        for (j = 0; j < n; j++) {
            gStartupCardStatus[i][j] = Startup_ReadCardStatus(i, j);
            if (gStartupCardReportedStatus[i][j] != gStartupCardStatus[i][j]) {
                gStartupCardReportedStatus[i][j] = gStartupCardStatus[i][j];
                gbStartupCardReported[i][j] = 0;
            }
        }
    }
}

// Whether every card status is 0: no card in any port.
static u8 Startup_AreAllSlotsEmpty(void) {
    int i;
    int j;
    s32 n;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        if (MC_IsMultitapPluggedIn(i)) {
            n = 1;
        } else {
            n = 1;
        }
        for (j = 0; j < n; j++) {
            if (gStartupCardStatus[i][j] != 0) return 0;
        }
    }
    return 1;
}

// Re-read the statuses, then report again the card the reports reached (port gStartupCardPort, slot
// gStartupCardSlot): mark it reported, answer its port and slot (the slot from 0) and return its
// status. 5 when every status is 0; when no card has been reported yet, Startup_GetNextCardStatus's
// answer. Start-up command 9.
s32 Startup_GetCurrentCardStatus(s32* pnPort, s32* pnSlot) {
    Startup_UpdateCardStatuses();
    if (Startup_AreAllSlotsEmpty()) return 5;
    if (gStartupCardPort == -1 || gStartupCardSlot == -1) {
        return Startup_GetNextCardStatus(pnPort, pnSlot);
    }
    gbStartupCardReported[gStartupCardPort][gStartupCardSlot] = 1;
    gStartupCardReportedStatus[gStartupCardPort][gStartupCardSlot] =
        gStartupCardStatus[gStartupCardPort][gStartupCardSlot];
    *pnPort = gStartupCardPort;
    *pnSlot = gStartupCardSlot;
    // the port is used for both indexes
    if (gStartupCardStatus[gStartupCardPort][gStartupCardPort] == 0 && Startup_AreAllSlotsEmpty()) return 5;
    return gStartupCardStatus[gStartupCardPort][gStartupCardSlot];
}

// Re-read the statuses, then report the first card not yet reported: mark it reported, note it as
// the card the reports reached, answer its port and slot (the slot from 0; from 1 only on a port
// with more than one slot, which never happens here) and return its status
// (Startup_ReadCardStatus's numbers). 4 when every card has been reported (the reports start again
// from the top), 5 when every status is 0. Start-up command 8.
s32 Startup_GetNextCardStatus(s32* pnPort, s32* pnSlot) {
    s32 n;
    int i;
    int j;
    Startup_UpdateCardStatuses();
    if (Startup_AreAllSlotsEmpty()) return 5;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        n = gStartupCardSlotsPerPort[i];
        for (j = 0; j < n; j++) {
            if (gbStartupCardReported[i][j] == 0) {
                gStartupCardPort = i;
                gStartupCardSlot = j;
                gbStartupCardReported[i][j] = 1;
                gStartupCardReportedStatus[i][j] = gStartupCardStatus[i][j];
                *pnPort = i;
                *pnSlot = j;
                if (n > 1) {
                    (*pnSlot)++;
                }
                return gStartupCardStatus[i][j];
            }
        }
    }
    gStartupCardSlot = -1;
    gStartupCardPort = -1;
    return 4;
}

// Continue the card search: find the next port and slot after the one found last (gStartupCardPort,
// gStartupCardSlot) whose status is not 0, note it, and answer its port and slot (the slot counts from
// 1 here). Returns whether there is one. It also sets every port's slot count to 1 again. Start-up
// command 3.
int Startup_FindNextCardWithStatus(s32* pnPort, s32* pnSlot) {
    int i;
    int j;
    s32 n;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        if (MC_IsMultitapPluggedIn(i)) {
            gStartupCardSlotsPerPort[i] = n = 1;
        } else {
            gStartupCardSlotsPerPort[i] = n = 1;
        }
        for (j = 0; j < n; j++) {
            if (gStartupCardStatus[i][j] != 0 &&
                (i > gStartupCardPort || (i == gStartupCardPort && j > gStartupCardSlot))) {
                *pnPort = i;
                *pnSlot = j;
                if (n == 1) {
                    (*pnSlot)++;
                }
                gStartupCardPort = i;
                gStartupCardSlot = j;
                return 1;
            }
        }
    }
    return 0;
}

// Start the card search from the top: the first port and slot whose status is not 0
// (Startup_FindNextCardWithStatus, which continues it). Returns whether there is one. Start-up
// command 2.
int Startup_FindFirstCardWithStatus(s32* pnPort, s32* pnSlot) {
    gStartupCardSlot = -1;
    gStartupCardPort = -1;
    return Startup_FindNextCardWithStatus(pnPort, pnSlot);
}

// Format the card at a port and slot (MC_FormatCard), look at it again (fn_8009DCEC) and send the
// result to the start-up UI as message 0x84 (0 when it worked, else a negative error code).
// Start-up command 7.
void Startup_FormatCard(s32 nPort, s32 nSlot) {
    MsgArg arg;
    s32 nResult = MC_FormatCard(nPort, nSlot);
    fn_8009DCEC(nPort, nSlot);
    Mem_set(&arg, 0, sizeof(arg));
    arg.i = nResult;
    UISDoHint(gpFrontEnd->pHandler, 0x84, 1, (s32*)&arg);
}

// Delete the game's save from the card at a port and slot (MC_DeleteSaveGame), look at the card
// again (fn_8009DCEC) and send the result to the start-up UI as message 0x8D (0 when it worked,
// else a negative error code). Start-up command 17.
void Startup_DeleteSaveGame(s32 nPort, s32 nSlot) {
    MsgArg arg;
    s32 nResult = MC_DeleteSaveGame(nPort, nSlot);
    fn_8009DCEC(nPort, nSlot);
    Mem_set(&arg, 0, sizeof(arg));
    arg.i = nResult;
    UISDoHint(gpFrontEnd->pHandler, 0x8D, 1, (s32*)&arg);
}

// Start-up's per-frame update: the main loop (gomainloop.c GO_vRunMainLoop) calls it each frame of game
// type 1, in place of STATEMAIN_Update. Empty.
void Startup_Update(void) {
}

// Register the stream handler for the 'LEGL' (legal screen) pictures, Startup_LoadLegalPicture, and
// start its count again.
void startup_RegisterStreamClients(void) {
    gNumLegalPictures = 0;
    Stream_RegisterLoadChunkCallback('LEGL', Startup_LoadLegalPicture);
}

void startup_UnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('LEGL');
}

// The 'LEGL' stream handler: keep a copy of the first two objects (the legal screen pictures;
// uiProcessPolygon.c UI_PlayStartUpMovies shows the first after the start-up movies and frees it)
// and free each object. A copy's size is rounded up to 128 bytes (a size already a multiple of 128
// gets 128 more).
static void Startup_LoadLegalPicture(TStreamData* pObject) {
    s32 nPad = 128 - (s32)pObject->uSize % 128;
    if (gNumLegalPictures == 0) {
        gLegalPictureSize = pObject->uSize + nPad;
        gpLegalPicture = Circular_MemAllocFunc(gLegalPictureSize, MEMTYPE_LOW, 16, "startUp.c", 882);
        Mem_cpy(gpLegalPicture, pObject->pData, gLegalPictureSize);
        gNumLegalPictures++;
    } else if (gNumLegalPictures == 1) {
        gLegalPicture2Size = pObject->uSize + nPad;
        gpLegalPicture2 = Circular_MemAllocFunc(gLegalPicture2Size, MEMTYPE_LOW, 16, "startUp.c", 891);
        Mem_cpy(gpLegalPicture2, pObject->pData, gLegalPicture2Size);
        gNumLegalPictures++;
    }
    Circular_MemFreeFunc(pObject);
}

// Build the card status table from scratch (as Startup_CheckCards does, without its messages), then look
// for a card with status 3 (formatted, room for the saves) or out of range. Found: load the options
// from the first card with a good save (MC_LoadOptionsFromFirstCardFound) and note in SwapDisc.c
// (DiscCheck_SetOptionsLoaded) whether that worked, 1 or 0. Each card passed on the way notes 0
// first. Not found: the reports start again from the top. Start-up command 20.
void Startup_LoadOptionsFromCard(void) {
    int i;
    int j;
    int n;
    u8 bFound;
    MC_Connect();
    gStartupCardSlot = -1;
    gStartupCardPort = -1;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        gbStartupCardReported[i][0] = 0;
        if (MC_IsMultitapPluggedIn(i)) {
            gStartupCardSlotsPerPort[i] = n = 1;
        } else {
            gStartupCardSlotsPerPort[i] = n = 1;
        }
        for (j = 0; j < n; j++) {
            gStartupCardStatus[i][j] = 0;
        }
        for (j = 0; j < n; j++) {
            gStartupCardStatus[i][j] = Startup_ReadCardStatus(i, j);
            gStartupCardReportedStatus[i][j] = gStartupCardStatus[i][j];
        }
    }
    bFound = 0;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        for (j = 0; j < MC_NUM_SLOTS; j++) {
            switch (gStartupCardStatus[i][j]) {
            case 0:
            case 1:
            case 2:
            case 6:
            case 7:
            case 8:
            case 9:
            case 10:
            case 11:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                DiscCheck_SetOptionsLoaded(0);
                MC_Disconnect();
                break;
            case 3:     // fake match: listed although default covers it; it sets the compare order
            default:
                bFound = 1;
                // fake match: leaves both loops in one jump (a flag test after each loop adds code)
                goto done;
            }
        }
    }
done:
    MC_Disconnect();
    gStartupCardSlot = j;
    gStartupCardPort = i;
    if (bFound) {
        MC_Connect();
        if (MC_LoadOptionsFromFirstCardFound() == 0) {
            DiscCheck_SetOptionsLoaded(1);
        } else {
            DiscCheck_SetOptionsLoaded(0);
        }
        MC_Disconnect();
    } else {
        gStartupCardSlot = -1;
        gStartupCardPort = -1;
    }
}
