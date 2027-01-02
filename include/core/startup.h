// startup.h: startUp.c, the memory-card checks at boot and the legal-screen pictures.

#ifndef CORE_STARTUP_H
#define CORE_STARTUP_H

#include "core/audhardware.h"

// ---- the memory-card checks ---------------------------------------------------------------------

// What a memory-card slot holds, as the start-up screens are told it.
typedef enum StartupCardStatus {
    STARTUP_CARD_NONE = 0,
    STARTUP_CARD_UNFORMATTED = 1,       // not formatted, or for another character set
    STARTUP_CARD_FULL = 2,              // no room for the game's save and the EA Sports Bio
    STARTUP_CARD_READY = 3,
    STARTUP_CARD_ALL_REPORTED = 4,      // Startup_GetNextCardStatus: every port has had its turn
    STARTUP_CARD_ALL_EMPTY = 5,         // no card in any port
    STARTUP_CARD_WRONG_SECTOR_SIZE = 6, // not MC_SECTOR_SIZE
    STARTUP_CARD_WRONG_DEVICE = 7,      // not a memory card
    STARTUP_CARD_IO_ERROR = 8,
    STARTUP_CARD_BROKEN = 9,
    STARTUP_CARD_SAVE_DAMAGED = 10,     // a save is there, but neither it nor the backup is good
    STARTUP_CARD_STATUS_11 = 11         // never given; the UI would be told the save is damaged
} StartupCardStatus;

// The hints about the memory cards that the start-up screens are sent (UISDoHint).
typedef enum StartupHint {
    STARTUP_HINT_CARD_READY = 0x80,
    STARTUP_HINT_NO_CARDS = 0x81,
    STARTUP_HINT_CARD_FULL = 0x82,
    STARTUP_HINT_CARD_UNFORMATTED = 0x83,
    STARTUP_HINT_FORMAT_RESULT = 0x84,      // 0 or a negative error code
    STARTUP_HINT_LOADING = 0x85,            // the options are being loaded from this port and slot
    STARTUP_HINT_NO_SAVE = 0x86,            // no options were loaded
    STARTUP_HINT_CARD_WRONG_SECTOR_SIZE = 0x87,
    STARTUP_HINT_CARD_WRONG_DEVICE = 0x88,
    STARTUP_HINT_CARD_IO_ERROR = 0x89,
    STARTUP_HINT_CARD_BROKEN = 0x8A,
    STARTUP_HINT_SLOT_B_EMPTY = 0x8B,       // never sent
    STARTUP_HINT_SAVE_DAMAGED = 0x8C,
    STARTUP_HINT_DELETE_RESULT = 0x8D       // 0 or a negative error code
} StartupHint;

void Startup_SkipCardLoad(void);
void Startup_LoadFromCard(void);
void Startup_CheckCards(void);
s32  Startup_GetCurrentCardStatus(s32* pnPort, s32* pnSlot);
s32  Startup_GetNextCardStatus(s32* pnPort, s32* pnSlot);
int  Startup_FindNextCardWithStatus(s32* pnPort, s32* pnSlot);
int  Startup_FindFirstCardWithStatus(s32* pnPort, s32* pnSlot);
void Startup_FormatCard(s32 nPort, s32 nSlot);
void Startup_DeleteSaveGame(s32 nPort, s32 nSlot);
void Startup_LoadOptionsFromCard(void);

// ---- the legal pictures -------------------------------------------------------------------------

extern void* gpLegalPicture;            // the first one; UI_PlayStartUpMovies shows and frees it
extern u32   gLegalPictureSize;

void startup_RegisterStreamClients(void);
void startup_UnregisterStreamClients(void);

void Startup_Update_Empty(void);

#endif
