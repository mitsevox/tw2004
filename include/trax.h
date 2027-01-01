// trax.h: uiEATrax.c's data, the EA Trax music display.

#ifndef TRAX_H
#define TRAX_H

#include "engine.h"

#define TRAX_NUM_TRACKS 19

// A song of the 'TRAX' stream object (0x180 bytes; FE_MessageTable.c reads szArtist and szSong too).
typedef struct TraxTrack {
    char szArtist[0x80];        // 0x000  the first line shown, above the song's name (the menus
                                //        list it with the name, GM_vGetEATraxTrack)
    char szSong[0x80];          // 0x080  the song's name, shown in quotes
    char szAlbum[0x80];         // 0x100  the third line shown, below the song's name
} TraxTrack;
LAYOUT_ASSERT(TraxTrack, 0x180);

// The display of the song playing (0x14 bytes).
typedef struct TraxState {
    u8   bShow;                 // 0x00
    s32  nFrames;               // 0x04  frames shown; it goes at 240
    s8   nTrack;                // 0x08
    s32  nFont;                 // 0x0C  2 in game type 10, else 1
    s32  nLogo;                 // 0x10  the 'TRXT' texture's slot (-1: none)
} TraxState;
LAYOUT_ASSERT(TraxState, 0x14);

extern TraxState gEATraxDisplay;
extern TraxTrack gEATraxSongs[TRAX_NUM_TRACKS];

void UI_vEATraxRegisterStreamClients(void);
void UI_vEATraxUnRegisterStreamClients(void);
void UI_EATraxReset(void);
void UI_EATraxFreeLogo(void);
void UI_EATraxDraw(void);
void UI_EATraxShowSong(int bShow, s8 nTrack);

#endif
