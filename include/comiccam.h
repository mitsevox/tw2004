// comiccam.h: GoComicCam.c's state, the comic-book camera that splits the screen into panels
// (gpComicCam, 0x204 bytes, allocated by ComicCam_InitComicCam).

#ifndef COMICCAM_H
#define COMICCAM_H

#include "camera.h"

// A panel on screen (0x28 bytes).
typedef struct ComicPanel {
    s32  nEndKind;              // 0x00  what ends its turn: 0 the top of the backswing, 1 the ball being hit,
                                //       2 fEndTime (ComicCam_IsFrameOver)
    f32  fEndTime;              // 0x04  how long its turn lasts when nEndKind is 2
    s32  nNext;                 // 0x08  the panel shown after this one, -1 for the last
    f32  fTop;                  // 0x0C  } where it sits on screen, in fractions of the screen
    f32  fLeft;                 // 0x10  } (ComicCam_SetViewportToSize hands them to VM_vSetViewportRect as x,
    f32  fWidth;                // 0x14  } y, w, h)
    f32  fHeight;               // 0x18  }
    f32  fUnread;               // 0x1C
    f32  fFadeTime;             // 0x20  how long it takes to darken once its turn is over (copied to
                                //       ComicCam.aFadeTimesLeft/aFadeTimes; -1: no fade)
    s32  nUnread;               // 0x24
} ComicPanel;
LAYOUT_ASSERT(ComicPanel, 0x28);

typedef struct ComicCam {
    s32  nPanel;                // 0x000  the current panel
    s32  nPlayer;               // 0x004
    s32  nBackdropFrames;       // 0x008  counts to 2: until then ComicCam_UpdateComicCam draws the whole
                                //        screen behind the panels
    f32  fTime;                 // 0x00C  time on the current panel
    s32  nFrozenFrames;         // 0x010  frames into the move to the next panel
    u8   bScreenFrozen;         // 0x014  moving on to the next panel (ComicCam_IsScreenFrozen)
    u8   bDone;                 // 0x015  the last panel has been reached (kind 0)
    u8   unk16[2];
    s32  nKind;                 // 0x018  0 or 1: which layout ComicCam_StartComicCam set up
    s32  nShown;                // 0x01C  panels moved on to so far
    s32  nPanels;               // 0x020
    f32  aFadeTimesLeft[10];    // 0x024  per panel: what is left of its fade to dark (-1: not shown)
    f32  aFadeTimes[10];        // 0x04C  per panel: how long the whole fade takes
    ComicPanel aPanel[10];      // 0x074
} ComicCam;
LAYOUT_ASSERT(ComicCam, 0x204);

extern ComicCam* gpComicCam;

void ComicCam_InitComicCam(void);                                         // allocate the state
void ComicCam_CloseComicCam(void);                                         // free it
void ComicCam_StartComicCam(int nKind, View* pView, int nPlayer);          // start with layout nKind
u8   ComicCam_UpdateComicCam(View* pView, int nPlayer, f32 fFrameTime);     // a frame; 1 when finished
u8   ComicCam_HasBallBeenHit(void);
u8   ComicCam_IsScreenFrozen(void);

#endif
