// mode26.h: game mode 26, the two-player long-drive race (GameMode26.c).

#ifndef GAME_MODES_MODE26_H
#define GAME_MODES_MODE26_H

#include "game_types.h"
#include "engine.h"

void GameMode26_Init(void);
void GameMode26_StartEvent(void);
void GameMode26_SetTargetScore(s32 nScore);     // the points that win the race
u8   GameMode26_IsActive(void);                 // game mode 26 is being played
u8   GameMode26_IsShowingWinner(void);          // somebody has won and the hole has not ended yet
void GameMode26_NoteSplitScreenShot(int nPlayer);
void GameMode26_PlayBonusFairwaySound(int nPlayer);
void GameMode26_StartComment(s32 nLine, TCommentPlayMode mode);     // a line of the long-drive commentary

#endif
