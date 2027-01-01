// Code800B7210.c: the disc-error messages: waiting for the drive (DiscError_WaitForDrive) with the
// message for its status on the screen (fn_800B7210).

#include "game_types.h"
#include "engine.h"
#include "pad.h"
#include "golfer.h"
#include "platform.h"
#include "game.h"
#include "discerror.h"
#include "core/startup.h"
#include "core/gameaudio.h"

const char* lbl_80190F6C[15] = {
    "The Disc Cover is open.",
    "If you want to continue the game,",
    "please close the Disc Cover.",
    "Please insert the",
    "Tiger Woods PGA TOUR (R) 2004 Game Disc 1",
    "The Game Disc could not be read.",
    "Please read the",
    "Nintendo GameCube\x80 Instruction Booklet",
    "for more information.",
    "An error has occurred.",
    "Turn the power off and refer to the",
    "for further instructions.",
    "Unrecognized Dvd Status",
    "This is not the",
    "Tiger Woods PGA TOUR (R) 2004 Game Disc 2",
};

const char** gppDiscErrorMessages = lbl_80190F6C;

u32  gDiscChangedTick;
u8   gbDiscJustChanged;

// Draw the message for the drive status nStatus.
static void fn_800B7210(s32 nStatus) {
    char szText[64];

    VIWaitForRetrace();
    switch (nStatus) {
    case DVD_STATE_COVER_OPEN:
        fn_800B6FCC(6);
        fn_800B70E8(1, 3, 6, gppDiscErrorMessages[0]);
        fn_800B70E8(2, 3, 6, gppDiscErrorMessages[1]);
        fn_800B70E8(3, 3, 6, gppDiscErrorMessages[2]);
        break;
    case DVD_STATE_NO_DISK:
        fn_800B6FCC(6);
        fn_800B70E8(1, 2, 6, gppDiscErrorMessages[3]);
        if (DiscCheck_GetDisc() == 0) {
            fn_800B70E8(2, 2, 6, gppDiscErrorMessages[4]);
        } else {
            fn_800B70E8(2, 2, 6, gppDiscErrorMessages[14]);
        }
        break;
    case DVD_STATE_WRONG_DISK:
        fn_800B6FCC(6);
        fn_800B70E8(1, 2, 4, gppDiscErrorMessages[3]);
        if (DiscCheck_GetDisc() == 0) {
            fn_800B70E8(2, 2, 4, gppDiscErrorMessages[4]);
        } else {
            fn_800B70E8(2, 2, 4, gppDiscErrorMessages[14]);
        }
        break;
    case DVD_STATE_RETRY:
        fn_800B6FCC(6);
        fn_800B70E8(1, 4, 6, gppDiscErrorMessages[5]);
        fn_800B70E8(2, 4, 6, gppDiscErrorMessages[6]);
        fn_800B70E8(3, 4, 6, gppDiscErrorMessages[7]);
        fn_800B70E8(4, 4, 6, gppDiscErrorMessages[8]);
        break;
    case DVD_STATE_FATAL_ERROR:
        fn_800B6FCC(6);
        fn_800B70E8(1, 4, 6, gppDiscErrorMessages[9]);
        fn_800B70E8(2, 4, 6, gppDiscErrorMessages[10]);
        fn_800B70E8(3, 4, 6, gppDiscErrorMessages[7]);
        fn_800B70E8(4, 4, 6, gppDiscErrorMessages[11]);
        break;
    default:
        sprintf(szText, "%s %d", gppDiscErrorMessages[12], nStatus);
        fn_800B6FCC(6);
        fn_800B70E8(1, 1, 6, szText);
        break;
    }
    fn_800B6924();
}

// Check the drive (and the controllers, for a reset); while it reports a problem, redraw the
// message every frame, with the audio paused unless the drive reports no disc, the wrong disc or
// a retry. Returns 1 when the screen was shown.
u8 DiscError_WaitForDrive(void) {
    u8 bShown;
    s32 nStatus;
    s32 nLast;

    bShown = 0;
    nStatus = 0;
    // 8 seconds: the bus clock (at 0x800000F8) / 4 is the timer's rate
    if (gbDiscJustChanged && OSGetTick() - gDiscChangedTick > *(u32*)0x800000F8 / 4 / 1000 * 8000) {
        gbDiscJustChanged = 0;
    }
    for (;;) {
        Input_vUpdate();
        nLast = nStatus;
        nStatus = DVDGetDriveStatus();
        if ((Input_ReadControlPad(0) & PAD_BUTTON_A << 16) ||
            (Input_ReadControlPad(1) & PAD_BUTTON_A << 16) ||
            (Input_ReadControlPad(2) & PAD_BUTTON_A << 16) ||
            (Input_ReadControlPad(3) & PAD_BUTTON_A << 16) || nStatus == DVD_STATE_WRONG_DISK
            || nStatus == DVD_STATE_CANCELED) {
            if (nStatus != DVD_STATE_FATAL_ERROR) {
                fn_800066E4(1, 1, 1, 0);
            }
        } else if (gbDiscJustChanged) {
            if (nStatus != DVD_STATE_FATAL_ERROR) {
                fn_800066E4(1, 1, 1, 0);
            }
        } else if (nStatus != DVD_STATE_FATAL_ERROR) {
            fn_800066E4(1, 0, 1, 0);
        }
        if ((nLast == DVD_STATE_COVER_OPEN && nStatus != DVD_STATE_COVER_OPEN)
            || nStatus == DVD_STATE_WRONG_DISK) {
            gDiscChangedTick = OSGetTick();
            gbDiscJustChanged = 1;
        }
        if ((u32)nStatus <= DVD_STATE_BUSY || nStatus == DVD_STATE_MOTOR_STOPPED) {
            break;
        }
        if (bShown == 0) {
            if (nStatus != DVD_STATE_NO_DISK && nStatus != DVD_STATE_WRONG_DISK
                && nStatus != DVD_STATE_RETRY) {
                Aud_Pause(1, 1);
            }
            Input_vStopAllVibration();
            bShown = 1;
        }
        fn_800B7210(nStatus);
    }
    if (bShown && gSession.nPaused == 0) {
        Aud_Pause(0, 1);
    }
    return bShown;
}

void fn_800B7684(u8 b) {
    gbDiscErrorFillBackground = b;
}

void fn_800B768C(u8 b) {
    gbDiscErrorFixedWidth = b;
}

void fn_800B7694(u8 b) {
    gbDiscErrorCellPositions = b;
}
