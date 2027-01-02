// startUp.c: the memory-card checks at boot, which the start-up screens run through their messages
// (StartupMessages.c), and the legal-screen pictures, loaded from the 'LEGL' stream objects.

#include "core/startup.h"
#include "core/memcard.h"
#include "game/frontend.h"
#include "frontend/uistudio.h"
#include "frontend/fe.h"

static s32    Startup_ReadCardStatus(int nPort, int nSlot);
static void   Startup_HintCardWrongSectorSize(void);
static void   Startup_HintCardWrongDevice(void);
static void   Startup_HintCardIoError(void);
static void   Startup_HintCardBroken(void);
static void   Startup_HintCardStatus11(void);
static void   Startup_HintCardUnformatted(void);
static void   Startup_HintNoCards(void);
static void   Startup_HintSlotBEmpty(void);
static void   Startup_HintCardReady(void);
static void   Startup_HintCardFull(void);
static void   Startup_HintSaveDamaged(void);
static void   Startup_UpdateCardStatuses(void);
static u8     Startup_AreAllSlotsEmpty(void);
static void   Startup_LoadLegalPictureCallback(TStreamData* pObject);

s32 gStartupCardSlot = -1;      // } the slot and port the checks and reports reached last, with a card in
s32 gStartupCardPort = -1;      // } it or not; -1 when none
u8  gbStartupCardLoad = 1;      // Startup_LoadFromCard may load; 0 after Startup_SkipCardLoad, until a
                                // card is looked at again

// What is known about each card.
s32    gStartupCardStatus[MC_NUM_PORTS][MC_NUM_SLOTS];          // STARTUP_CARD_*
s32    gStartupCardReportedStatus[MC_NUM_PORTS][MC_NUM_SLOTS];  // the status when last read or reported
s32    gbStartupCardReported[MC_NUM_PORTS][MC_NUM_SLOTS];       // the UI has been given this status
s32    gStartupCardSlotsPerPort[MC_NUM_PORTS];                  // always MC_NUM_SLOTS

void*  gpLegalPicture;          // the first legal picture
void*  gpLegalPicture2;         // the second one, which nothing shows
u32    gLegalPictureSize;
u32    gLegalPicture2Size;
s32    gNumLegalPictures;       // how many are loaded, 0..2
u8     gbStartupUnreadUserLoaded; // a last user was loaded at boot

// Makes the next Startup_LoadFromCard load nothing, unless a card is looked at again first.
void Startup_SkipCardLoad(void) {
    gbStartupCardLoad = 0;
}

// Loads the options and then the last user from the cards at boot. After Startup_SkipCardLoad it only
// tells the UI that no save was found.
void Startup_LoadFromCard(void) {
    MsgArg arg;
    if (!gbStartupCardLoad) {
        Mem_set(&arg, 0, sizeof(arg));
        UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_NO_SAVE, 1, (s32*)&arg);
        return;
    }
    MC_Connect();
    MC_LoadOptionsFromFirstCardFound();
    gbStartupUnreadUserLoaded = MC_LoadInitialUser();
    MC_Disconnect();
}

// Works out a card's status (STARTUP_CARD_*) from what MC_Gc.c last noted about it. A formatted card is
// ready when it has room for the files that saving the game and the EA Sports Bio would add. Its save is
// checked too, which puts a good backup in the place of a bad or missing save
// (MC_CheckSaveGame_WithRestore). Looking at a card undoes Startup_SkipCardLoad.
static s32 Startup_ReadCardStatus(int nPort, int nSlot) {
    GolfMemCard_t card;
    MC_ArgsMemoryRequiredT pos;
    s32 nStatus = STARTUP_CARD_NONE;
    s32 nBlocks;
    s32 nEASBioBlocks;
    s32 nFiles;
    gbStartupCardLoad = 1;
    card = MC_GetMC(nPort, nSlot);
    if (card.uFlags & MC_CARD_PRESENT) {
        if (card.uFlags & MC_CARD_WRONGDEVICE) {
            nStatus = STARTUP_CARD_WRONG_DEVICE;
        } else if (card.nSectorSize != MC_SECTOR_SIZE) {
            nStatus = STARTUP_CARD_WRONG_SECTOR_SIZE;
        } else if (card.uFlags & MC_CARD_IOERROR) {
            nStatus = STARTUP_CARD_IO_ERROR;
        } else if (card.uFlags & MC_CARD_BROKEN) {
            nStatus = STARTUP_CARD_BROKEN;
        } else if (card.uFlags & MC_CARD_FORMATTED) {
            if (card.uFlags & MC_CARD_ENCODING) {
                nStatus = STARTUP_CARD_UNFORMATTED;
            } else {
                pos.nPort = nPort;
                pos.nSlot = nSlot;
                MC_SetCurrentFileType(MC_FILETYPE_OPTIONS);
                nStatus = STARTUP_CARD_FULL;
                nBlocks = MC_CallActionFnMemoryRequired(&pos);
                MC_SetCurrentFileType(MC_FILETYPE_EASBIO);
                nEASBioBlocks = MC_CallActionFnMemoryRequired(&pos);
                MC_SetCurrentFileType(MC_FILETYPE_OPTIONS);
                nBlocks += nEASBioBlocks;
                nFiles = MC_GetEASBFilesNeeded(nPort, nSlot) + MC_GetSaveFilesNeeded(nPort, nSlot);
                if (MC_CheckSaveGame_WithRestore(nPort, nSlot) == MC_ERR_BADDATA) {
                    nStatus = STARTUP_CARD_SAVE_DAMAGED;
                } else if (card.nFreeBlocks >= nBlocks && card.nFreeFiles >= nFiles) {
                    nStatus = STARTUP_CARD_READY;
                }
            }
        } else {
            nStatus = STARTUP_CARD_UNFORMATTED;
        }
    }
    return nStatus;
}

// Looks at both cards afresh and tells the UI about the first one it finds: ready, or what is wrong with
// it. An empty port is passed over; when both are empty the UI is told that there is no card. A port has
// one slot whether or not a multitap is plugged in, here and in the functions below.
void Startup_CheckCards(void) {
    int i;
    int j;
    int nSlots;
    u8 bFound;
    MC_Connect();
    gStartupCardSlot = -1;
    gStartupCardPort = -1;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        gbStartupCardReported[i][0] = 0;
        if (MC_IsMultitapPluggedIn(i)) {
            gStartupCardSlotsPerPort[i] = nSlots = MC_NUM_SLOTS;
        } else {
            gStartupCardSlotsPerPort[i] = nSlots = MC_NUM_SLOTS;
        }
        for (j = 0; j < nSlots; j++) {
            gStartupCardStatus[i][j] = STARTUP_CARD_NONE;
        }
        for (j = 0; j < nSlots; j++) {
            gStartupCardStatus[i][j] = Startup_ReadCardStatus(i, j);
            gStartupCardReportedStatus[i][j] = gStartupCardStatus[i][j];
        }
    }
    bFound = 0;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        for (j = 0; j < MC_NUM_SLOTS; j++) {
            switch (gStartupCardStatus[i][j]) {
            case STARTUP_CARD_NONE:
                // Never true: the search only gets to port 1 when port 0 is empty.
                if (i == 1 && gStartupCardStatus[0][0] != STARTUP_CARD_NONE) {
                    gStartupCardSlot = j;
                    gStartupCardPort = i;
                    Startup_HintSlotBEmpty();
                    MC_Disconnect();
                    return;
                }
                break;
            case STARTUP_CARD_UNFORMATTED:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardUnformatted();
                MC_Disconnect();
                return;
            case STARTUP_CARD_SAVE_DAMAGED:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintSaveDamaged();
                MC_Disconnect();
                return;
            case STARTUP_CARD_WRONG_SECTOR_SIZE:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardWrongSectorSize();
                MC_Disconnect();
                return;
            case STARTUP_CARD_WRONG_DEVICE:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardWrongDevice();
                MC_Disconnect();
                return;
            case STARTUP_CARD_IO_ERROR:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardIoError();
                MC_Disconnect();
                return;
            case STARTUP_CARD_BROKEN:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardBroken();
                MC_Disconnect();
                return;
            case STARTUP_CARD_STATUS_11:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardStatus11();
                MC_Disconnect();
                return;
            case STARTUP_CARD_FULL:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                Startup_HintCardFull();
                MC_Disconnect();
                return;
            case STARTUP_CARD_READY:
            case STARTUP_CARD_ALL_REPORTED:
            case STARTUP_CARD_ALL_EMPTY:
            default:
                bFound = 1;
                goto done;
            }
        }
    }
done:
    MC_Disconnect();
    gStartupCardSlot = j;
    gStartupCardPort = i;
    if (bFound) {
        Startup_HintCardReady();
    } else {
        gStartupCardSlot = -1;
        gStartupCardPort = -1;
        Startup_HintNoCards();
    }
}

// The hints Startup_CheckCards sends the UI. None has a value: the one passed is cleared and not counted.

static void Startup_HintCardWrongSectorSize(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_CARD_WRONG_SECTOR_SIZE, 0, (s32*)&arg);
}

static void Startup_HintCardWrongDevice(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_CARD_WRONG_DEVICE, 0, (s32*)&arg);
}

static void Startup_HintCardIoError(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_CARD_IO_ERROR, 0, (s32*)&arg);
}

static void Startup_HintCardBroken(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_CARD_BROKEN, 0, (s32*)&arg);
}

// Tells the UI what Startup_HintSaveDamaged does. No card ever gets status 11.
static void Startup_HintCardStatus11(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_SAVE_DAMAGED, 0, (s32*)&arg);
}

static void Startup_HintCardUnformatted(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_CARD_UNFORMATTED, 0, (s32*)&arg);
}

static void Startup_HintNoCards(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_NO_CARDS, 0, (s32*)&arg);
}

// Meant for a card in slot A and none in slot B, but Startup_CheckCards never gets to send it.
static void Startup_HintSlotBEmpty(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_SLOT_B_EMPTY, 0, (s32*)&arg);
}

static void Startup_HintCardReady(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_CARD_READY, 0, (s32*)&arg);
}

static void Startup_HintCardFull(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_CARD_FULL, 0, (s32*)&arg);
}

static void Startup_HintSaveDamaged(void) {
    MsgArg arg;
    Mem_set(&arg, 0, sizeof(arg));
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_SAVE_DAMAGED, 0, (s32*)&arg);
}

// Reads every card's status again. One that changed counts as not reported yet.
static void Startup_UpdateCardStatuses(void) {
    int j;
    int i;
    s32 nSlots;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        if (MC_IsMultitapPluggedIn(i)) {
            nSlots = MC_NUM_SLOTS;
        } else {
            nSlots = MC_NUM_SLOTS;
        }
        if (gStartupCardSlotsPerPort[i] != nSlots) {
            gStartupCardSlotsPerPort[i] = nSlots;
            gStartupCardStatus[i][0] = STARTUP_CARD_NONE;
            gStartupCardReportedStatus[i][0] = STARTUP_CARD_NONE;
            gbStartupCardReported[i][0] = 0;
        }
        for (j = 0; j < nSlots; j++) {
            gStartupCardStatus[i][j] = Startup_ReadCardStatus(i, j);
            if (gStartupCardReportedStatus[i][j] != gStartupCardStatus[i][j]) {
                gStartupCardReportedStatus[i][j] = gStartupCardStatus[i][j];
                gbStartupCardReported[i][j] = 0;
            }
        }
    }
}

static u8 Startup_AreAllSlotsEmpty(void) {
    int i;
    int j;
    s32 nSlots;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        if (MC_IsMultitapPluggedIn(i)) {
            nSlots = MC_NUM_SLOTS;
        } else {
            nSlots = MC_NUM_SLOTS;
        }
        for (j = 0; j < nSlots; j++) {
            if (gStartupCardStatus[i][j] != STARTUP_CARD_NONE) return 0;
        }
    }
    return 1;
}

// Reads the statuses again and returns the one of the port reached last, with the port and its slot (both
// from 0), and marks it reported. Returns STARTUP_CARD_ALL_EMPTY when there is no card; when no port is
// reached (-1), it does what Startup_GetNextCardStatus does.
s32 Startup_GetCurrentCardStatus(s32* pnPort, s32* pnSlot) {
    Startup_UpdateCardStatuses();
    if (Startup_AreAllSlotsEmpty()) return STARTUP_CARD_ALL_EMPTY;
    if (gStartupCardPort == -1 || gStartupCardSlot == -1) {
        return Startup_GetNextCardStatus(pnPort, pnSlot);
    }
    gbStartupCardReported[gStartupCardPort][gStartupCardSlot] = 1;
    gStartupCardReportedStatus[gStartupCardPort][gStartupCardSlot] =
        gStartupCardStatus[gStartupCardPort][gStartupCardSlot];
    *pnPort = gStartupCardPort;
    *pnSlot = gStartupCardSlot;
    if (gStartupCardStatus[gStartupCardPort][gStartupCardPort] == STARTUP_CARD_NONE &&
        Startup_AreAllSlotsEmpty()) {
        return STARTUP_CARD_ALL_EMPTY;
    }
    return gStartupCardStatus[gStartupCardPort][gStartupCardSlot];
}

// Reads the statuses again and returns the first one not reported yet, with its port and slot (from 0),
// and marks it reported; an empty port has its turn too. Returns STARTUP_CARD_ALL_EMPTY when there is no
// card, and STARTUP_CARD_ALL_REPORTED when no port is left, which goes back to none reached (-1).
s32 Startup_GetNextCardStatus(s32* pnPort, s32* pnSlot) {
    s32 nSlots;
    int i;
    int j;
    Startup_UpdateCardStatuses();
    if (Startup_AreAllSlotsEmpty()) return STARTUP_CARD_ALL_EMPTY;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        nSlots = gStartupCardSlotsPerPort[i];
        for (j = 0; j < nSlots; j++) {
            if (gbStartupCardReported[i][j] == 0) {
                gStartupCardPort = i;
                gStartupCardSlot = j;
                gbStartupCardReported[i][j] = 1;
                gStartupCardReportedStatus[i][j] = gStartupCardStatus[i][j];
                *pnPort = i;
                *pnSlot = j;
                if (nSlots > 1) {
                    (*pnSlot)++;
                }
                return gStartupCardStatus[i][j];
            }
        }
    }
    gStartupCardSlot = -1;
    gStartupCardPort = -1;
    return STARTUP_CARD_ALL_REPORTED;
}

// Finds the next port after the one reached last that had something in it when the statuses were read.
// Gives the port (from 0) and its slot (from 1) and returns 1, or returns 0 when there is none.
int Startup_FindNextCardWithStatus(s32* pnPort, s32* pnSlot) {
    int i;
    int j;
    s32 nSlots;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        if (MC_IsMultitapPluggedIn(i)) {
            gStartupCardSlotsPerPort[i] = nSlots = MC_NUM_SLOTS;
        } else {
            gStartupCardSlotsPerPort[i] = nSlots = MC_NUM_SLOTS;
        }
        for (j = 0; j < nSlots; j++) {
            if (gStartupCardStatus[i][j] != STARTUP_CARD_NONE &&
                (i > gStartupCardPort || (i == gStartupCardPort && j > gStartupCardSlot))) {
                *pnPort = i;
                *pnSlot = j;
                if (nSlots == 1) {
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

// The same from the first port on.
int Startup_FindFirstCardWithStatus(s32* pnPort, s32* pnSlot) {
    gStartupCardSlot = -1;
    gStartupCardPort = -1;
    return Startup_FindNextCardWithStatus(pnPort, pnSlot);
}

// Formats a card, looks at it again and sends the UI the result: 0, or a negative error code.
void Startup_FormatCard(s32 nPort, s32 nSlot) {
    MsgArg arg;
    s32 nResult = MC_FormatCard(nPort, nSlot);
    MC_RefreshCardState(nPort, nSlot);
    Mem_set(&arg, 0, sizeof(arg));
    arg.i = nResult;
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_FORMAT_RESULT, 1, (s32*)&arg);
}

// Deletes the game's save from a card, looks at it again and sends the UI the result: 0, or a
// negative error code.
void Startup_DeleteSaveGame(s32 nPort, s32 nSlot) {
    MsgArg arg;
    s32 nResult = MC_DeleteSaveGame(nPort, nSlot);
    MC_RefreshCardState(nPort, nSlot);
    Mem_set(&arg, 0, sizeof(arg));
    arg.i = nResult;
    UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_DELETE_RESULT, 1, (s32*)&arg);
}

// Called every frame of the start-up screens.
void Startup_Update_Empty(void) {
}

void startup_RegisterStreamClients(void) {
    gNumLegalPictures = 0;
    Stream_RegisterLoadChunkCallback('LEGL', Startup_LoadLegalPictureCallback);
}

void startup_UnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('LEGL');
}

// Takes a 'LEGL' object: copies the first two, which hold the legal pictures, and frees the object. The
// copy's size is rounded up to 128 bytes, and is 128 more when it was a multiple already. The start-up
// movies' player shows the first picture and frees it (UI_PlayStartUpMovies).
static void Startup_LoadLegalPictureCallback(TStreamData* pObject) {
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

// Looks at both cards afresh and, when one is ready, loads the options from the first card with a good
// save. Notes for the disc check (SwapDisc.c) whether they were loaded.
void Startup_LoadOptionsFromCard(void) {
    int i;
    int j;
    int nSlots;
    u8 bFound;
    MC_Connect();
    gStartupCardSlot = -1;
    gStartupCardPort = -1;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        gbStartupCardReported[i][0] = 0;
        if (MC_IsMultitapPluggedIn(i)) {
            gStartupCardSlotsPerPort[i] = nSlots = MC_NUM_SLOTS;
        } else {
            gStartupCardSlotsPerPort[i] = nSlots = MC_NUM_SLOTS;
        }
        for (j = 0; j < nSlots; j++) {
            gStartupCardStatus[i][j] = STARTUP_CARD_NONE;
        }
        for (j = 0; j < nSlots; j++) {
            gStartupCardStatus[i][j] = Startup_ReadCardStatus(i, j);
            gStartupCardReportedStatus[i][j] = gStartupCardStatus[i][j];
        }
    }
    bFound = 0;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        for (j = 0; j < MC_NUM_SLOTS; j++) {
            switch (gStartupCardStatus[i][j]) {
            case STARTUP_CARD_NONE:
            case STARTUP_CARD_UNFORMATTED:
            case STARTUP_CARD_FULL:
            case STARTUP_CARD_WRONG_SECTOR_SIZE:
            case STARTUP_CARD_WRONG_DEVICE:
            case STARTUP_CARD_IO_ERROR:
            case STARTUP_CARD_BROKEN:
            case STARTUP_CARD_SAVE_DAMAGED:
            case STARTUP_CARD_STATUS_11:
                gStartupCardSlot = j;
                gStartupCardPort = i;
                DiscCheck_SetOptionsLoaded(0);
                MC_Disconnect();
                break;
            case STARTUP_CARD_READY:
            default:
                bFound = 1;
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
