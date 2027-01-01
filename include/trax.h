// trax.h: the EA Trax song list and the display of the song that starts (uiEATrax.c).

#ifndef TRAX_H
#define TRAX_H

#include "engine.h"

#define TRAX_NUM_TRACKS 19

// A song of the 'TRAX' stream object's list. The display shows all three lines; the menus' song list
// shows the artist and the title.
typedef struct TraxTrack {
    char szArtist[0x80];        // 0x000
    char szTitle[0x80];         // 0x080
    char szAlbum[0x80];         // 0x100
} TraxTrack;
LAYOUT_ASSERT(TraxTrack, 0x180);

// The display of the song that started.
typedef struct TraxState {
    u8   bShow;                 // 0x00
    s32  nFrames;               // 0x04  frames shown so far
    s8   nTrack;                // 0x08  the song (gEATraxSongs)
    s32  nFont;                 // 0x0C  FO_SetCurrentFont's: 2 in the menus, else 1
    s32  nLogo;                 // 0x10  the EA Trax logo's texture bank slot ('TRXT'), -1: none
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
