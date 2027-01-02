// mode22.h: game mode 22, the long-drive contest (GameMode22.c).

#ifndef GAME_MODES_MODE22_H
#define GAME_MODES_MODE22_H

#include "game_types.h"
#include "platform.h"

// What the contest's score is. The long-drive records (aLongDriveRecords) are kept for each.
typedef enum LongDriveVariant {
    LONGDRIVE_VARIANT_TOTAL = 0,    // every drive's points, added up
    LONGDRIVE_VARIANT_BEST = 1      // the longest fair drive
} LongDriveVariant;

void GameMode22_Init(void);
void GameMode22_StartEvent(void);
void GameMode22_SetNumDrives(s32 nDrives);      // how many drives each player gets
void GameMode22_SetVariant(s32 nVariant);
s32  GameMode22_GetVariant(void);
u8   GameMode22_IsActive(void);                 // game mode 22 is being played
u8   GameMode22_IsShowingWinner(void);          // somebody has won and the hole has not ended yet
s32  GameMode22_GetHoleRecordIndex(s32 nHole);

#endif
