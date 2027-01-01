// holeloader.h: loading a hole (GoHoleLoader.c).

#ifndef HOLELOADER_H
#define HOLELOADER_H

#include "game_types.h"

typedef struct HoleLoaderState {
    u8   bHoleLoaded;           // 0x00  a hole's files are in and set up
    u8   bHoleQueued;           // 0x01  the main loop is to load a hole
} HoleLoaderState;

extern HoleLoaderState* gpHoleLoader;      // gHoleLoader
extern HoleLoaderState  gHoleLoader;

void HoleLoader_vLoadQueuedHole(void);
void HoleLoader_QueueNextHole(void);
void HoleLoader_ResetQueueNextHole(void);
void HoleLoader_CloseCurrentHole(void);

#endif
