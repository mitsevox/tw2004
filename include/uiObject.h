#ifndef UIOBJECT_H
#define UIOBJECT_H

// uiObject.h: the power boost and spin display (uiObject.c).

#include "camera.h"
#include "dynobj.h"
#include "golfer.h"
#include "lighting.h"

#define UIOBJ_NUM_VIEWS 2       // the second is for split screen

// How the display looks in a view (gUIObjSettings). A ring's size is a factor of the ball's.
typedef struct UIObjSettings {
    f32  vPosition[3];          // 0x00  in the world of the display's own camera
    f32  fUnread1;              // 0x0C
    f32  fUnread2;              // 0x10
    f32  fSpinAngle;            // 0x14  the way of the spin: the model's turn about z, radians
    f32  fModelScale;           // 0x18
    f32  fUnread3;              // 0x1C
    f32  fUnread4;              // 0x20
    f32  fRoll;                 // 0x24  how far the model has rolled about its x, radians
    f32  fBoostRingMaxSize;     // 0x28  } only view 0's are set, and they serve both views: a ring past
    f32  fBoostRingFadeSize;    // 0x2C  } the largest size is not drawn, and past the fade size it fades;
    f32  fBoostRingGrowth;      // 0x30  } the growth is per frame
    f32  fBoostRingStartSize;   // 0x34  }
} UIObjSettings;
LAYOUT_ASSERT(UIObjSettings, 0x38);

extern f32 gBoostLevelColors[SWING_MAX_POWER_BOOST][4];     // Swing.c

void UI_Obj_InitModule(void);
void UI_Obj_CloseModule(void);
void UI_Obj_ResetBoostRings(PlayerNumber_t PlayerID);
void UI_Obj_RenderBoostUI(int viewport);

#endif
