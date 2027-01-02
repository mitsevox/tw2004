// startup.h: startUp.c, the boot-time memory-card checks and the legal-screen pictures.

#ifndef CORE_STARTUP_H
#define CORE_STARTUP_H

#include "core/audhardware.h"

// ---- the memory-card status table -------------------------------------------------------------

// A card port and slot (core/memcard.h), as the save-kind functions (MC_CallActionFnMemoryRequired)
// take them (12 bytes).
typedef struct CardPos {
    s32  nPort;                 // 0x0
    s32  nSlot;                 // 0x4
    u8   unk8[4];
} CardPos;
LAYOUT_ASSERT(CardPos, 0xC);

// The card checks, run by the start-up screens' messages (StartupMessages.c).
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

// ---- the 'LEGL' pictures Startup_LoadLegalPicture keeps -----------------------------------------

extern void* gpLegalPicture;              // the first one's copy (uiProcessPolygon.c
                                        // UI_PlayStartUpMovies shows and frees it)
extern u32   gLegalPictureSize;              // its size
void startup_RegisterStreamClients(void);
void startup_UnregisterStreamClients(void);
void Startup_Update(void);

#endif
