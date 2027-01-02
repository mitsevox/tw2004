// DiscErrorMessages.c: what the player is told when the disc drive reports a problem ("The Disc Cover is
// open.", "Please insert the ... Game Disc 1"), and the wait that keeps the message up until the
// drive is fine again. DiscError.c draws the text.

#include "game_types.h"
#include "engine.h"
#include "pad.h"
#include "golfer.h"
#include "platform.h"
#include "game.h"
#include "discerror.h"
#include "core/gameaudio.h"

static const char* gDiscErrorMessages[DISCERROR_NUM_TEXTS] = {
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

static const char** gppDiscErrorMessages = gDiscErrorMessages;

static u32  gDiscChangedTick;       // when gbDiscJustChanged was last set
static u8   gbDiscJustChanged;      // the cover was closed or the wrong disc was in; cleared after 8 seconds

// Draws the message for a drive status (DVD_STATE_...) over the picture on the screen.
static void DiscError_DrawStatusMessage(s32 nStatus) {
    char szText[64];

    VIWaitForRetrace();
    switch (nStatus) {
    case DVD_STATE_COVER_OPEN:
        DiscError_DrawFrame(6);
        DiscError_DrawTextLine(1, 3, 6, gppDiscErrorMessages[DISCERROR_TEXT_COVER_OPEN]);
        DiscError_DrawTextLine(2, 3, 6, gppDiscErrorMessages[DISCERROR_TEXT_TO_CONTINUE]);
        DiscError_DrawTextLine(3, 3, 6, gppDiscErrorMessages[DISCERROR_TEXT_CLOSE_COVER]);
        break;
    case DVD_STATE_NO_DISK:
        DiscError_DrawFrame(6);
        DiscError_DrawTextLine(1, 2, 6, gppDiscErrorMessages[DISCERROR_TEXT_INSERT_THE]);
        if (DiscCheck_GetDisc() == GAME_DISC_1) {
            DiscError_DrawTextLine(2, 2, 6, gppDiscErrorMessages[DISCERROR_TEXT_GAME_DISC_1]);
        } else {
            DiscError_DrawTextLine(2, 2, 6, gppDiscErrorMessages[DISCERROR_TEXT_GAME_DISC_2]);
        }
        break;
    case DVD_STATE_WRONG_DISK:
        DiscError_DrawFrame(6);
        DiscError_DrawTextLine(1, 2, 4, gppDiscErrorMessages[DISCERROR_TEXT_INSERT_THE]);
        if (DiscCheck_GetDisc() == GAME_DISC_1) {
            DiscError_DrawTextLine(2, 2, 4, gppDiscErrorMessages[DISCERROR_TEXT_GAME_DISC_1]);
        } else {
            DiscError_DrawTextLine(2, 2, 4, gppDiscErrorMessages[DISCERROR_TEXT_GAME_DISC_2]);
        }
        break;
    case DVD_STATE_RETRY:
        DiscError_DrawFrame(6);
        DiscError_DrawTextLine(1, 4, 6, gppDiscErrorMessages[DISCERROR_TEXT_DISC_NOT_READ]);
        DiscError_DrawTextLine(2, 4, 6, gppDiscErrorMessages[DISCERROR_TEXT_READ_THE]);
        DiscError_DrawTextLine(3, 4, 6, gppDiscErrorMessages[DISCERROR_TEXT_INSTRUCTION_BOOKLET]);
        DiscError_DrawTextLine(4, 4, 6, gppDiscErrorMessages[DISCERROR_TEXT_FOR_INFORMATION]);
        break;
    case DVD_STATE_FATAL_ERROR:
        DiscError_DrawFrame(6);
        DiscError_DrawTextLine(1, 4, 6, gppDiscErrorMessages[DISCERROR_TEXT_ERROR_OCCURRED]);
        DiscError_DrawTextLine(2, 4, 6, gppDiscErrorMessages[DISCERROR_TEXT_TURN_POWER_OFF]);
        DiscError_DrawTextLine(3, 4, 6, gppDiscErrorMessages[DISCERROR_TEXT_INSTRUCTION_BOOKLET]);
        DiscError_DrawTextLine(4, 4, 6, gppDiscErrorMessages[DISCERROR_TEXT_FOR_INSTRUCTIONS]);
        break;
    default:
        sprintf(szText, "%s %d", gppDiscErrorMessages[DISCERROR_TEXT_UNRECOGNIZED_STATUS], nStatus);
        DiscError_DrawFrame(6);
        DiscError_DrawTextLine(1, 1, 6, szText);
        break;
    }
    DiscError_StoreFrameBuffer();
}

// Returns at once if the drive is fine; otherwise redraws the message for its status until it is, and
// returns 1. The sound is paused meanwhile, unless the first problem is a missing, wrong or unreadable
// disc, and the controllers' rumble is stopped. The console's reset button works here except after a
// fatal error or while a memory card is busy: it restarts the game, or the whole console if A is held
// on any controller, the disc is wrong, the drive's last request was canceled, or gbDiscJustChanged
// is set.
u8 DiscError_WaitForDrive(void) {
    u8 bShown;
    s32 nStatus;
    s32 nLastStatus;

    bShown = 0;
    nStatus = DVD_STATE_END;
    if (gbDiscJustChanged && OSGetTick() - gDiscChangedTick > OS_TICKS_PER_MS * 8000) {
        gbDiscJustChanged = 0;
    }
    for (;;) {
        Input_vUpdate();
        nLastStatus = nStatus;
        nStatus = DVDGetDriveStatus();
        if ((Input_ReadControlPad(0) & PAD_BUTTON_A << 16) ||
            (Input_ReadControlPad(1) & PAD_BUTTON_A << 16) ||
            (Input_ReadControlPad(2) & PAD_BUTTON_A << 16) ||
            (Input_ReadControlPad(3) & PAD_BUTTON_A << 16) ||
            nStatus == DVD_STATE_WRONG_DISK || nStatus == DVD_STATE_CANCELED) {
            if (nStatus != DVD_STATE_FATAL_ERROR) {
                Displ_ResetConsole(1, OS_RESET_HOTRESET, 1, 0);
            }
        } else if (gbDiscJustChanged) {
            if (nStatus != DVD_STATE_FATAL_ERROR) {
                Displ_ResetConsole(1, OS_RESET_HOTRESET, 1, 0);
            }
        } else if (nStatus != DVD_STATE_FATAL_ERROR) {
            Displ_ResetConsole(1, OS_RESET_RESTART, 1, 0);
        }
        if ((nLastStatus == DVD_STATE_COVER_OPEN && nStatus != DVD_STATE_COVER_OPEN) ||
            nStatus == DVD_STATE_WRONG_DISK) {
            gDiscChangedTick = OSGetTick();
            gbDiscJustChanged = 1;
        }
        if ((u32)nStatus <= DVD_STATE_BUSY || nStatus == DVD_STATE_MOTOR_STOPPED) {
            break;
        }
        if (bShown == 0) {
            if (nStatus != DVD_STATE_NO_DISK && nStatus != DVD_STATE_WRONG_DISK &&
                nStatus != DVD_STATE_RETRY) {
                Aud_Pause(1, 1);
            }
            Input_vStopAllVibration();
            bShown = 1;
        }
        DiscError_DrawStatusMessage(nStatus);
    }
    if (bShown && gSession.nPaused == 0) {
        Aud_Pause(0, 1);
    }
    return bShown;
}

void DiscError_SetFillBackground(u8 bFill) {
    gbDiscErrorFillBackground = bFill;
}

void DiscError_SetFixedWidth(u8 bFixedWidth) {
    gbDiscErrorFixedWidth = bFixedWidth;
}

void DiscError_SetCellPositions(u8 bCellPositions) {
    gbDiscErrorCellPositions = bCellPositions;
}
