// DiscCheck.c: the game's two discs: which one is in the drive, which files each holds, and the change
// from one to the other.

#include "game_types.h"
#include "engine.h"
#include "game.h"
#include "game/frontend.h"
#include "frontend/fe.h"

#define DISCCHECK_MAX_FILES 256
#define DISCCHECK_NAME_SIZE 0x80

static char gDiscCheckFirstDiscFiles[DISCCHECK_MAX_FILES][DISCCHECK_NAME_SIZE];     // what each disc holds
static char gDiscCheckSecondDiscFiles[DISCCHECK_MAX_FILES][DISCCHECK_NAME_SIZE];
static DVDCommandBlock gDiscCheckCommandBlock;  // the disc change of DiscCheck_StartPendingChange
static DVDDiskID gDiscCheckRequestedDiscID;     // and the disc it asks for
static u8  gbDiscCheckHoleFile;         // DiscCheck_IsCourseOnDisc also looks for the hole's file
static u8  gbDiscCheckChangePending;    // a disc change waits for DiscCheck_StartPendingChange
static s32 gDiscCheckCurrentDisc;       // the disc in the drive, or the one asked for: 0 the first
static u8  gbDiscCheckListsLoaded;
static u8  gbDiscCheckOptionsLoaded;    // the options came from a memory card at start-up
static u8  gbDiscCheckChangeDone;
static s32 gDiscCheckNumSecondDiscFiles;
static s32 gDiscCheckNumFirstDiscFiles;

static u8  DiscCheck_IsFileOnDisc(char* szName);
static int DiscCheck_ChangeDiscCallback(s32 nResult, DVDCommandBlock* pBlock);

// Notes which disc is in the drive and reads each disc's list of files. The layout file holds the two
// counts (the first byte of each of two words), then the first disc's names and the second's. Each
// name's last character is cut off.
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

// Whether a file is on the disc in the drive, by that disc's list.
static u8 DiscCheck_IsFileOnDisc(char* szName) {
    int i;

    if (gDiscCheckCurrentDisc == 0) {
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

// Whether the current course is on the disc in the drive: its folder or, when asked
// for with DiscCheck_SetCheckHoleFile, the current hole's file in it.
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

// The other disc is in the drive; in the front end the players are set up again.
static int DiscCheck_ChangeDiscCallback(s32 nResult, DVDCommandBlock* pBlock) {
    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        GM_vSetupPlayers(NULL, NULL);
    }
    gbDiscCheckChangeDone = 1;
    return 0;
}

s32 DiscCheck_IsSecondDisc(void) {
    return DVDGetCurrentDiskID()->nDiskNumber != 0;
}

// Asks for the other disc and waits for it, still drawing the game. In the front end the menu
// golfers' streaming is stopped instead, and DiscCheck_StartPendingChange asks on a later frame.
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
    if (gDiscCheckCurrentDisc == 0) {
        nDisc = 1;
    } else {
        nDisc = 0;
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

// Each frame: asks for the other disc if DiscCheck_RequestOtherDisc left that for later, once the drive
// is free.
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
    if (gDiscCheckCurrentDisc == 0) {
        nDisc = 1;
    } else {
        nDisc = 0;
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

// The disc in the drive, or the one last asked for: 0 the first, 1 the second.
int DiscCheck_GetDisc(void) {
    if (gbDiscCheckListsLoaded == 0) {
        return DVDGetCurrentDiskID()->nDiskNumber;
    }
    return gDiscCheckCurrentDisc;
}

DVDCommandBlock* DiscCheck_GetCommandBlock(void) {
    return &gDiscCheckCommandBlock;
}
