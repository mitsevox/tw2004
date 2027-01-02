// comiccam.h: the comic-book camera (GoComicCam.c), which shows the swing in panels on screen.

#ifndef COMICCAM_H
#define COMICCAM_H

#include "camera.h"

#define COMICCAM_MAX_PANELS 10
#define COMICCAM_NUM_GRID_PANELS 9      // the panels of the 3x3 grid (COMICCAM_9SCREEN_RAPID)
#define COMICCAM_LAST_PANEL (-1)        // sComicCamFrame.nNext: no panel comes after this one

// How the comic camera lays out its panels (sComicCamMgr.nMode).
typedef enum eComicCamModes {
    COMICCAM_3SCREEN = 0,       // three tall panels side by side, in step with the swing
    COMICCAM_9SCREEN_RAPID = 1  // a 3x3 grid in a random order, a few frames each
} eComicCamModes;

// What ends a panel's turn (sComicCamFrame.nEndEvent; ComicCam_IsFrameOver).
typedef enum eComicCamEvents {
    COMICCAM_EVENT_SWING_TOP = 0,   // the golfer passes the top of the backswing
    COMICCAM_EVENT_BALL_HIT = 1,    // the golfer hits the ball
    COMICCAM_EVENT_TIME_UP = 2      // the panel has been shown for its fEndTime
} eComicCamEvents;

// A panel on screen.
typedef struct sComicCamFrame {
    s32  nEndEvent;             // 0x00  what ends its turn (eComicCamEvents)
    f32  fEndTime;              // 0x04  how long its turn lasts for COMICCAM_EVENT_TIME_UP, in seconds
    s32  nNext;                 // 0x08  the panel shown after this one, or COMICCAM_LAST_PANEL
    f32  fTop;                  // 0x0C  } its rectangle, in fractions of the screen
    f32  fLeft;                 // 0x10  }
    f32  fWidth;                // 0x14  }
    f32  fHeight;               // 0x18  }
    f32  fUnread;               // 0x1C
    f32  fFadeTime;             // 0x20  how long it darkens once its turn is over, in seconds (-1: it
                                //       does not)
    s32  nUnread;               // 0x24
} sComicCamFrame;
LAYOUT_ASSERT(sComicCamFrame, 0x28);

// The comic camera's state.
typedef struct sComicCamMgr {
    s32  nPanel;                // 0x000  the current panel
    s32  nPlayer;               // 0x004  the player whose swing it shows
    s32  nBackdropFrames;       // 0x008  the screen behind the panels is darkened each frame while this
                                //        is under 2; counts up from 0, from -1 after a pause
    f32  fTime;                 // 0x00C  how long the current panel has been shown, in seconds
    s32  nFrozenFrames;         // 0x010  frames the screen has been frozen; counts up from 0, from -2
                                //        after a pause
    u8   bScreenFrozen;         // 0x014  the screen is frozen: the next panel is about to take over
    u8   bDone;                 // 0x015  the last panel's turn is over (ends COMICCAM_3SCREEN)
    u8   unk16[2];
    s32  nMode;                 // 0x018  how the panels are laid out (eComicCamModes)
    s32  nPanelChanges;         // 0x01C  how many times the next panel has taken over
    s32  nPanelsToShow;         // 0x020  panels shown in all: COMICCAM_9SCREEN_RAPID's last one is the
                                //        one after nPanelsToShow - 1 changes
    f32  aFadeTimesLeft[COMICCAM_MAX_PANELS];   // 0x024  per panel: what is left of its fade (0 or
                                                //        less: it is not fading)
    f32  aFadeTimes[COMICCAM_MAX_PANELS];       // 0x04C  per panel: how long its whole fade takes
    sComicCamFrame aPanels[COMICCAM_MAX_PANELS];    // 0x074
} sComicCamMgr;
LAYOUT_ASSERT(sComicCamMgr, 0x204);

extern sComicCamMgr* gpComicCam;

void ComicCam_InitComicCam(void);
void ComicCam_CloseComicCam(void);
void ComicCam_StartComicCam(eComicCamModes eMode, CameraController_t* pCameraController, int ePlayerID);
// 1 when finished.
u8   ComicCam_UpdateComicCam(CameraController_t* pCameraController, int ePlayerID, f32 fTimeStep);
u8   ComicCam_HasBallBeenHit(void);
u8   ComicCam_IsScreenFrozen(void);

#endif
