// holeloader.h: loading a hole (GoHoleLoader.c).

#ifndef HOLELOADER_H
#define HOLELOADER_H

#include "game_types.h"

typedef struct HoleLoaderState {
    u8   bHoleLoaded;           // 0x00  a hole's files are in and not yet freed
    u8   bHoleQueued;           // 0x01  a hole load is asked for: the frame loop ends to do it
} HoleLoaderState;

extern HoleLoaderState  gHoleLoader;
extern HoleLoaderState* gpHoleLoader;      // always gHoleLoader

void HoleLoader_vLoadQueuedHole(void);
void HoleLoader_QueueNextHole(void);        // asks for the current hole to be loaded
void HoleLoader_ResetQueueNextHole(void);   // takes the request back
void HoleLoader_CloseCurrentHole(void);

#endif
