// SwapDisc.c: the game's two discs: which one is in the drive, which courses and holes each holds, and
// the change from one to the other.

#include "game_types.h"
#include "engine.h"
#include "game.h"
#include "core/audtrack.h"
#include "game/frontend.h"
#include "frontend/fe.h"

#define DISCCHECK_MAX_FILES 256
#define DISCCHECK_NAME_SIZE 128

static char gDiscCheckFirstDiscFiles[DISCCHECK_MAX_FILES][DISCCHECK_NAME_SIZE];     // what each disc holds
static char gDiscCheckSecondDiscFiles[DISCCHECK_MAX_FILES][DISCCHECK_NAME_SIZE];
static DVDCommandBlock gDiscCheckCommandBlock;  // the disc change DiscCheck_StartPendingChange asks for
static DVDDiskID gDiscCheckRequestedDiscID;     // and the ID of the disc it waits for
static u8  gbDiscCheckHoleFile;         // DiscCheck_IsCourseOnDisc also looks for the hole's file
static u8  gbDiscCheckChangePending;    // a disc change waits for DiscCheck_StartPendingChange
static s32 gDiscCheckCurrentDisc;       // GAME_DISC_1 or 2: the one in the drive, or the one asked for
static u8  gbDiscCheckListsLoaded;
static u8  gbDiscCheckOptionsLoaded;    // the options came from a memory card at start-up
static u8  gbDiscCheckChangeDone;       // the last disc change is over
static s32 gDiscCheckNumSecondDiscFiles;
static s32 gDiscCheckNumFirstDiscFiles;

static u8  DiscCheck_IsFileOnDisc(char* szName);
static int DiscCheck_ChangeDiscCallback(s32 nResult, DVDCommandBlock* pBlock);

// Notes which disc is in the drive and reads the list of what each disc holds: course folders and hole
// files, as DiscCheck_IsCourseOnDisc looks them up. The layout file starts with the two counts (the
// first byte of each of two words), then has the first disc's names and the second's. Each name's last
// character is cut off.
void DiscCheck_LoadFileLists(void) {
    u32 uSize;
    char* pData;
    char* pName;
    int i;

    gDiscCheckCurrentDisc = DVDGetCurrentDiskID()->nDiskNumber;
    pData = File_ReadFileToHeap("data/fend/d_layout.bin", &uSize, 32);
    gDiscCheckNumFirstDiscFiles = pData[0];
    gDiscCheckNumSecondDiscFiles = pData[4];
    pName = pData + 8;
    for (i = 0; i < gDiscCheckNumFirstDiscFiles; i++) {
        strcpy(gDiscCheckFirstDiscFiles[i], pName);
        pName += DISCCHECK_NAME_SIZE;
        gDiscCheckFirstDiscFiles[i][strlen(gDiscCheckFirstDiscFiles[i]) - 1] = '\0';
    }
    for (i = 0; i < gDiscCheckNumSecondDiscFiles; i++) {
        strcpy(gDiscCheckSecondDiscFiles[i], pName);
        pName += DISCCHECK_NAME_SIZE;
        gDiscCheckSecondDiscFiles[i][strlen(gDiscCheckSecondDiscFiles[i]) - 1] = '\0';
    }
    gbDiscCheckListsLoaded = 1;
}

// Whether the list of the current disc (gDiscCheckCurrentDisc) has a name.
static u8 DiscCheck_IsFileOnDisc(char* szName) {
    int i;

    if (gDiscCheckCurrentDisc == GAME_DISC_1) {
        for (i = 0; i < gDiscCheckNumFirstDiscFiles; i++) {
            if (stricmp(szName, gDiscCheckFirstDiscFiles[i]) == 0) {
                return 1;
            }
        }
    } else {
        for (i = 0; i < gDiscCheckNumSecondDiscFiles; i++) {
            if (stricmp(szName, gDiscCheckSecondDiscFiles[i]) == 0) {
                return 1;
            }
        }
    }
    return 0;
}

void DiscCheck_SetCheckHoleFile(u8 bCheckHoleFile) {
    gbDiscCheckHoleFile = bCheckHoleFile;
}

// Whether the current course is on the current disc: its folder is in the disc's list or, when asked for
// with DiscCheck_SetCheckHoleFile, the current hole's file is.
int DiscCheck_IsCourseOnDisc(void) {
    char szPath[128];
    char* szCourse = GM_GetCourseName();
    char* szHole = GameManager_GetHoleName(Game_GetCurHoleNum());

    sprintf(szPath, "data\\%s", szCourse);
    if (DiscCheck_IsFileOnDisc(szPath)) {
        return 1;
    }
    if (gbDiscCheckHoleFile) {
        strcat(szPath, "\\");
        strcat(szPath, szHole);
        strcat(szPath, "\\hole.hog");
        if (DiscCheck_IsFileOnDisc(szPath)) {
            return 1;
        }
    }
    return 0;
}

// The disc change is over (nResult, which tells a failure, is not looked at). If the front end is
// running, it now leaves the menus for the game.
static int DiscCheck_ChangeDiscCallback(s32 nResult, DVDCommandBlock* pBlock) {
    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        GM_vSetupPlayers(NULL, NULL);
    }
    gbDiscCheckChangeDone = 1;
    return 0;
}

s32 DiscCheck_IsSecondDisc(void) {
    return DVDGetCurrentDiskID()->nDiskNumber != GAME_DISC_1;
}

// Asks for the other disc and waits until the drive has finished with the change, still drawing the game.
// In the front end it only stops the menu golfers' streaming: DiscCheck_StartPendingChange asks for the
// disc on a later frame.
void DiscCheck_RequestOtherDisc(void) {
    DVDDiskID id;
    DVDCommandBlock block;
    u8 nDisc;
    s32 nStatus;

    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        FE_StreamStopAllStreaming();
        FE_PauseFECharStreaming(1);
        gbDiscCheckChangePending = 1;
        return;
    }
    gbDiscCheckChangePending = 0;
    gbDiscCheckChangeDone = 0;
    if (gDiscCheckCurrentDisc == GAME_DISC_1) {
        nDisc = GAME_DISC_2;
    } else {
        nDisc = GAME_DISC_1;
    }
    memcpy(&id, DVDGetCurrentDiskID(), sizeof(DVDDiskID));
    id.nDiskNumber = nDisc;
    gDiscCheckCurrentDisc = nDisc;
    DVDChangeDiskAsync(&block, &id, (DVDCBCallback)DiscCheck_ChangeDiscCallback);
    Displ_FrameEnd();
    Aud_ExitSession(AUD_SUBSESSION_PART);
    do {
        nStatus = DVDGetDriveStatus();
        Displ_FrameStart();
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            GUI_ShowToggleFullScreenUI(0);
        }
        GO_DrawGameTypeFrame();
        Displ_FrameEnd();
        DiscError_WaitForDrive();
    } while (nStatus != DVD_STATE_END);
}

// Each frame: asks for the other disc if DiscCheck_RequestOtherDisc left that for later, but not while
// the drive is busy, empty or has the wrong disc in it.
void DiscCheck_StartPendingChange(void) {
    u8 nDisc;
    s32 nStatus;

    if (gbDiscCheckChangePending == 0) {
        return;
    }
    nStatus = DVDGetDriveStatus();
    if (nStatus == DVD_STATE_WRONG_DISK || nStatus == DVD_STATE_NO_DISK || nStatus == DVD_STATE_BUSY) {
        return;
    }
    gbDiscCheckChangeDone = 0;
    if (gDiscCheckCurrentDisc == GAME_DISC_1) {
        nDisc = GAME_DISC_2;
    } else {
        nDisc = GAME_DISC_1;
    }
    memcpy(&gDiscCheckRequestedDiscID, DVDGetCurrentDiskID(), sizeof(DVDDiskID));
    gDiscCheckCurrentDisc = nDisc;
    gDiscCheckRequestedDiscID.nDiskNumber = nDisc;
    Aud_ExitSession(AUD_SUBSESSION_PART);
    DVDChangeDiskAsync(&gDiscCheckCommandBlock, &gDiscCheckRequestedDiscID,
                       (DVDCBCallback)DiscCheck_ChangeDiscCallback);
    DVDGetDriveStatus();
    gbDiscCheckChangePending = 0;
}

int DiscCheck_IsChangeDone(void) {
    return gbDiscCheckChangeDone;
}

void DiscCheck_SetOptionsLoaded(u8 bLoaded) {
    gbDiscCheckOptionsLoaded = bLoaded;
}

int DiscCheck_AreOptionsLoaded(void) {
    return gbDiscCheckOptionsLoaded;
}

// The disc in the drive or, once the lists are loaded, the one last asked for: GAME_DISC_1 or 2.
int DiscCheck_GetDisc(void) {
    if (gbDiscCheckListsLoaded == 0) {
        return DVDGetCurrentDiskID()->nDiskNumber;
    }
    return gDiscCheckCurrentDisc;
}

DVDCommandBlock* DiscCheck_GetCommandBlock(void) {
    return &gDiscCheckCommandBlock;
}
