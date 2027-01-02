// MC.c: the game side of the memory card: finding the save file on either card, loading and saving
// it, and the results the menus turn into messages. The GameCube calls are in MC_Gc.c
// (include/core/memcard.h).
//
// Each operation here mounts the card if it is not mounted yet (MC_MountCard) and unmounts it
// again after only in that case.

#include "golfer.h"
#include "charstate.h"
#include "gx.h"
#include "core/memcard.h"
#include "frontend/fe.h"
#include "game/earnings.h"
#include "game/frontend.h"
#include "frontend/uistudio.h"
#include "core/easb.h"

static u32 MC_ComputeSaveGameCheckSum(void* pData, SaveTrailer* pTrailer);
static s32 MC_LoadLastUser(s32 nPort, s32 nSlot, s32 nProfile);
static s32 fn_800A2248(s32 nPort, s32 nSlot);
static s32 MC_FindUserInSaveGame(s32 nPort, s32 nSlot, const char* szName, SaveImage* pImage);
static s32 MC_GetNextUserIndexInSaveGame(s32 nPort, s32 nSlot, const char* szName, SaveImage* pImage);
static void MC_FillCRCTable(void);
static int fn_800A1758(MCCardPos* pPos);
static s32 fn_800A2630(MCCardPos* pPos);
static s32 MC_MemoryRequiredForOptions(MCCardPos* pPos);
static s32 fn_800A26A0(MCCardPos* pPos);
static s32 fn_800A270C(MCCardPos* pPos);
static s32 fn_800A2668(MCCardPos* pPos);
static s32 fn_800A2740(MCCardPos* pPos);

u32 gDynRenderGXPrimitives[4] = {GX_TRIANGLESTRIP, GX_TRIANGLEFAN, 0, GX_LINESTRIP};

MCOpSet gMCFileTypeOps[MC_NUM_FILETYPES] = {
    {{MC_SaveOptions, MC_LoadOptions, (MCOp)fn_800A1758, fn_800A2630, MC_MemoryRequiredForOptions}},
    {{MC_SaveUser, (MCOp)MC_LoadUser, MC_GetNumUser, fn_800A26A0, fn_800A270C}},
    {{MC_SaveReplay, MC_LoadReplay, fn_800A09EC, fn_800A2668, fn_800A2740}},
    {{(MCOp)EASBio_MCSaveFile, NULL, (MCOp)EASBio_MCFileExists, (MCOp)EASBio_MCIsDataCorrupt,
      (MCOp)EASBio_MCMemoryRequired}},
};

MCCardState gMCCards[MC_NUM_PORTS][MC_NUM_SLOTS];
u32 gMCCRCTable[256];
u32 gMCUnreadEATitlesFound[4];

// At boot: no created golfer yet; try MC_LoadLastUser on each card, and at the first that succeeds mark
// player slot 0's profile loaded and return 1.
u8 MC_LoadInitialUser(void) {
    int i;
    gCurGolferRecord.available = 0;
    for (i = 0; i < MC_NUM_PORTS; i++) {
        if (MC_LoadLastUser(i, 0, 0) == 0) {
            gFEState.aLoaded[0] = 1;
            return 1;
        }
    }
    return 0;
}

// Merge a save's record tables into the game's: every entry the game's tables do not already hold
// is offered to them (HighScoreRecords_CheckRecord) as nobody's. The course and the mode are
// switched to reach each table, then put back.
static void MC_MergeRecords(SaveRecords* pRecords) {
    int nMode;
    int nCourse;
    int nHoleNum;
    // fake match: this declaration order gives the loop variables EA's registers.
    SaveRecords* pRow;
    SaveRecords* pHole3;
    int j;
    int k;
    SaveRecords* pHole;
    SaveRecords* pRow3;
    int j2;
    int nHole;
    int i;
    int k2;
    int nHole3;
    int j3;
    int k3;

    nMode = GM_GetModeType();
    nHoleNum = gpGame->nCurHoleNum;
    nCourse = Game_GetCourse();
    for (i = 0; i < NUM_COURSE_RECORDS; i++) {
        GM_SetCurrentCourse(i);
        for (j = 0; j < RECORD_NUM_COURSE_KINDS; j++) {
            for (k = 0; k < RECORD_NUM_PLACES; k++) {
                if (!HighScoreRecords_RecordExist(j,
                                                  pRecords->aCourseRecord[(u32)i].aRecord[(u32)j][k].nValue,
                                 pRecords->aCourseRecord[(u32)i].aRecord[(u32)j][k].szName, i)) {
                    HighScoreRecords_CheckRecord(j,
                                                 pRecords->aCourseRecord[(u32)i].aRecord[(u32)j][k].nValue, 1,
                                pRecords->aCourseRecord[(u32)i].aRecord[(u32)j][k].szName, PLAYER_NONE);
                }
            }
        }
    }
    // fake match: the aSkillZoneRecords and aLongDriveRecords loops walk a SaveRecords* view one
    // GLOBAL_RECORD_t at a time, so pRow->aSkillZoneRecords[0][0][0] is
    // pRecords->aSkillZoneRecords[nHole][j2][k2] and pRow3->aLongDriveRecords[0][0][0] is
    // pRecords->aLongDriveRecords[nHole3][j3][k3]. Written with indexes (as the first loop), the
    // frontend's pointer temps take their registers before the counters, and each k loop starts li,
    // add (EA: add, li; the copy into the walked pointer makes that block scheduled).
    gpGame->nMode = GM_SkillZoneTarget_mode;
    for (nHole = 0; nHole < RECORD_NUM_SKILLZONE_HOLES; nHole++) {
        gpGame->nCurHoleNum = nHole;
        pHole = (SaveRecords*)((GLOBAL_RECORD_t*)pRecords
                                 + (u32)nHole * (RECORD_NUM_SKILLZONE_TYPES * RECORD_NUM_PLACES));
        for (j2 = 0; j2 < RECORD_NUM_SKILLZONE_TYPES; j2++) {
            pRow = (SaveRecords*)((GLOBAL_RECORD_t*)pHole + (u32)j2 * RECORD_NUM_PLACES);
            for (k2 = 0; k2 < RECORD_NUM_PLACES;
                 k2++, pRow = (SaveRecords*)((GLOBAL_RECORD_t*)pRow + 1)) {
                if (!HighScoreRecords_SkillZoneRecordExist(j2, pRow->aSkillZoneRecords[0][0][0].nValue,
                                                           pRow->aSkillZoneRecords[0][0][0].szName,
                                 nHole)) {
                    HighScoreRecords_CheckRecord(j2, pRow->aSkillZoneRecords[0][0][0].nValue, 1,
                                                 pRow->aSkillZoneRecords[0][0][0].szName, PLAYER_NONE);
                }
            }
        }
    }
    gpGame->nMode = GM_LongDrive_mode;
    for (nHole3 = 0; nHole3 < RECORD_NUM_LONG_DRIVE_HOLES; nHole3++) {
        gpGame->nCurHoleNum = nHole3;
        pHole3 = (SaveRecords*)((GLOBAL_RECORD_t*)pRecords
                                  + (u32)nHole3 * (RECORD_NUM_LONG_DRIVE_TYPES * RECORD_NUM_PLACES));
        for (j3 = 0; j3 < RECORD_NUM_LONG_DRIVE_TYPES; j3++) {
            pRow3 = (SaveRecords*)((GLOBAL_RECORD_t*)pHole3 + (u32)j3 * RECORD_NUM_PLACES);
            for (k3 = 0; k3 < RECORD_NUM_PLACES;
                 k3++, pRow3 = (SaveRecords*)((GLOBAL_RECORD_t*)pRow3 + 1)) {
                if (!HighScoreRecords_LongDriveRecordExist(j3, pRow3->aLongDriveRecords[0][0][0].nValue,
                                                           pRow3->aLongDriveRecords[0][0][0].szName,
                                 nHole3)) {
                    HighScoreRecords_CheckRecord(j3, pRow3->aLongDriveRecords[0][0][0].nValue, 1,
                                                 pRow3->aLongDriveRecords[0][0][0].szName, PLAYER_NONE);
                }
            }
        }
    }
    gpGame->nMode = nMode;
    gpGame->nCurHoleNum = nHoleNum;
    GM_SetCurrentCourse(nCourse);
}

// At boot: find the save file on a card and read it into the second image; if it is good, take its
// options and records into the game. Message 0x85 tells the front end which card is being read,
// 0x86 that none was found.
s32 MC_LoadOptionsFromFirstCardFound(void) {
    s32 nMount;
    u8 bFound;
    int nPort;
    int nSlot;
    s32 nResult;
    MsgArg args[2];
    MsgArg arg;

    bFound = 0;
    for (nPort = 0; nPort < MC_NUM_PORTS && !bFound; nPort++) {
        for (nSlot = 0; nSlot < MC_NUM_SLOTS && !bFound; nSlot++) {
            if (fn_8009EE28(nPort, nSlot) != 0) continue;
            nMount = MC_MountCard(nPort, nSlot);
            if (nMount != 0 && nMount != MC_ERR_MOUNTED) continue;
            if (MC_CheckCardReady(nPort, nSlot) == 0) {
                nResult = MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME);
                if (nResult == 0) {
                    if (gpFrontEnd != NULL) {
                        Mem_set(args, 0, sizeof(args));
                        args[0].i = nPort;
                        args[1].i = nSlot;
                        UISDoHint(gpFrontEnd->pHandler, 0x85, 2, (s32*)args);
                    }
                    nResult = MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE);
                    if (nResult == 0) {
                        if (MC_SaveGameIsValid(gpMCWriteImage, &gpMCWriteImage->trailer)) {
                            bFound = 1;
                        } else {
                            gpMCWriteImage->uFlags = 0;
                        }
                    } else if (nResult == MC_ERR_BADDATA) {
                        gpMCWriteImage->uFlags = 0;
                    }
                }
            }
            if (nMount == 0) {
                MC_UnmountCard(nPort, nSlot);
            }
        }
    }
    if (bFound) {
        fn_8009F02C();
        Mem_cpy(gpMCWriteImage, gpMCReadImage, MC_BUFFER_SIZE);
        if (gpMCWriteImage->uFlags & MC_SAVE_OPTIONS) {
            Mem_cpy(&gSession.options, &gpMCWriteImage->options, sizeof(GAME_OPTIONS_t));
            Session_SetVibration(&gSession.options, gSession.options.bVibration);
        }
        if (gpMCWriteImage->uFlags & MC_SAVE_RECORDS) {
            MC_MergeRecords(&gpMCWriteImage->records);
        }
        MC_ParkSaveImages();
    } else if (gpFrontEnd != NULL) {
        Mem_set(&arg, 0, sizeof(arg));
        UISDoHint(gpFrontEnd->pHandler, 0x86, 1, (s32*)&arg);
    }
    return nResult;
}

// Loads the save file from the card at pPos into the first image and, if it is good, makes it the
// game's copy (the second image) and takes its options and records into the game, but only when
// MC_GotoDirectory finds no save on the card: with the save there nothing is loaded and 0 comes back.
s32 MC_LoadOptions(MCCardPos* pPos) {
    u8 bLoaded;
    s32 nPort;
    s32 nMount;
    s32 nResult;
    s32 nSlot;

    bLoaded = 0;
    nSlot = pPos->nSlot;
    nPort = pPos->nPort;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    nResult = MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME);
    if (nResult != 0) {
        nResult = MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCReadImage, MC_BUFFER_SIZE);
        if (nResult == 0) {
            if (MC_SaveGameIsValid(gpMCReadImage, &gpMCReadImage->trailer)) {
                bLoaded = 1;
                Mem_cpy(gpMCWriteImage, gpMCReadImage, MC_BUFFER_SIZE);
            } else {
                gpMCWriteImage->uFlags = 0;
            }
        } else if (nResult == MC_ERR_BADDATA) {
            gpMCWriteImage->uFlags = 0;
        }
    }
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    if (bLoaded) {
        if (gpMCWriteImage->uFlags & MC_SAVE_LAST_PROFILE) {
            gMCLastSavedProfile = gpMCWriteImage->nLastSavedProfile;
        } else {
            gMCLastSavedProfile = 0;
        }
        if (gpMCWriteImage->uFlags & MC_SAVE_OPTIONS) {
            Mem_cpy(&gSession.options, &gpMCWriteImage->options, sizeof(GAME_OPTIONS_t));
            Session_SetVibration(&gSession.options, gSession.options.bVibration);
        }
        if (gpMCWriteImage->uFlags & MC_SAVE_RECORDS) {
            MC_MergeRecords(&gpMCWriteImage->records);
        }
    }
    return nResult;
}

// Save the options and the records to the card at pPos: a new save file when there is none (if the
// card has room), else into the save already there.
s32 MC_SaveOptions(MCCardPos* pPos) {
    s32 nMount;
    s32 nResult;
    s32 nPort;
    s32 nSlot;

    nSlot = pPos->nSlot;
    nPort = pPos->nPort;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    if (MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME) != 0) {
        if (gMCCards[nPort][nSlot].nFreeBlocks
            < MC_BlocksNeededForSave(nPort, nSlot, 0, MC_FILETYPE_OPTIONS)) {
            return MC_ERR_INSSPACE;
        }
        nResult = MC_CreateDirectory(nPort, nSlot, MC_DIR_NAME, 0);
        if (nResult != 0) return nResult;
        MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME);
        fn_8009E544(gpMCWriteImage->szGameName, gpMCWriteImage->szComment, gpMCWriteImage->aIcon,
                    gpMCWriteImage->aBanner);
        gpMCWriteImage->uFlags = 0;
        gpMCWriteImage->uFlags |= MC_SAVE_OPTIONS;
        gpMCWriteImage->uFlags |= MC_SAVE_RECORDS;
        Mem_cpy(&gpMCWriteImage->options, &gSession.options, sizeof(GAME_OPTIONS_t));
        Mem_cpy(&gpMCWriteImage->records, gSession.aCourseRecord, sizeof(SaveRecords));
        gpMCWriteImage->trailer.aMagic[0] = '@';
        gpMCWriteImage->trailer.aMagic[1] = 'B';
        gpMCWriteImage->trailer.aMagic[2] = 'E';
        gpMCWriteImage->trailer.uChecksum = MC_ComputeSaveGameCheckSum(gpMCWriteImage,
                &gpMCWriteImage->trailer);
        nResult = MC_SaveFile(nPort, nSlot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE, NULL);
        if (nResult != 0) {
            MC_DeleteDirectory(nPort, nSlot, MC_DIR_NAME);
            return nResult;
        }
    } else {
        if (MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCReadImage, MC_BUFFER_SIZE) != 0) {
            gpMCReadImage->uFlags = 0;
            if (nMount == 0) {
                MC_UnmountCard(nPort, nSlot);
            }
            return MC_ERR_BADDATA;
        }
        if (!MC_SaveGameIsValid(gpMCReadImage, &gpMCReadImage->trailer)) {
            gpMCReadImage->uFlags = 0;
            if (nMount == 0) {
                MC_UnmountCard(nPort, nSlot);
            }
            return MC_ERR_BADDATA;
        }
        Mem_cpy(gpMCWriteImage, gpMCReadImage, MC_BUFFER_SIZE);
        gpMCWriteImage->uFlags |= MC_SAVE_OPTIONS;
        gpMCWriteImage->uFlags |= MC_SAVE_RECORDS;
        Mem_cpy(&gpMCWriteImage->options, &gSession.options, sizeof(GAME_OPTIONS_t));
        Mem_cpy(&gpMCWriteImage->records, gSession.aCourseRecord, sizeof(SaveRecords));
        gpMCWriteImage->trailer.aMagic[0] = '@';
        gpMCWriteImage->trailer.aMagic[1] = 'B';
        gpMCWriteImage->trailer.aMagic[2] = 'E';
        gpMCWriteImage->trailer.uChecksum = MC_ComputeSaveGameCheckSum(gpMCWriteImage,
                &gpMCWriteImage->trailer);
        nResult = MC_SaveFile(nPort, nSlot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE,
                              MC_BACKUP_NAME);
        if (nResult != 0) return nResult;
    }
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return 0;
}

// Load replay pPos->nIndex of the save on the card into gReplayData: -16 when the save has none there.
s32 MC_LoadReplay(MCCardPos* pPos) {
    s32 nMount;
    s32 nResult;
    s32 nPort;
    s32 nSlot;
    s32 nReplay;

    nSlot = pPos->nSlot;
    nPort = pPos->nPort;
    nReplay = pPos->nIndex;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    nResult = MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME);
    if (nResult != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return nResult;
    }
    nResult = MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCReplayReadImage, MC_BUFFER_SIZE);
    if (nResult == 0) {
        if (!MC_SaveGameIsValid(gpMCReplayReadImage, &gpMCReplayReadImage->trailer)) {
            nResult = MC_ERR_BADDATA;
        } else if (gpMCReplayReadImage->uFlags & MC_SAVE_REPLAY(nReplay)) {
            Mem_cpy(&gReplayData, &gpMCReplayReadImage->aReplay[nReplay], sizeof(REPLAY_MOMENT_t));
            nResult = 0;
        } else {
            nResult = -16;
        }
    }
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

// Save gReplayData as replay pPos->nIndex of the save on the card (-1: the first free one; -17 when
// none is). With no save file on the card, one is made first (MC_SaveOptions).
s32 MC_SaveReplay(MCCardPos* pPos) {
    s32 nMount;
    s32 nResult;
    u8 bNewFile;
    s32 nPort;
    s32 nSlot;
    s32 nReplay;
    int i;
    u8 bFree;

    nSlot = pPos->nSlot;
    nPort = pPos->nPort;
    nReplay = pPos->nIndex;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    bNewFile = 0;
    if (MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME) != 0) {
        bNewFile = 1;
        if (gMCCards[nPort][nSlot].nFreeBlocks
            < MC_BlocksNeededForSave(nPort, nSlot, 0, MC_FILETYPE_OPTIONS)) {
            return MC_ERR_INSSPACE;
        }
        nResult = MC_SaveOptions(pPos);
        if (nResult != 0) return nResult;
    }
    if (MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCReplayReadImage, MC_BUFFER_SIZE) != 0) {
        gpMCReplayReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    if (!MC_SaveGameIsValid(gpMCReplayReadImage, &gpMCReplayReadImage->trailer)) {
        gpMCReplayReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    Mem_cpy(gpMCReplayWriteImage, gpMCReplayReadImage, MC_BUFFER_SIZE);
    if (nReplay == -1) {
        i = 0;
        bFree = 0;
        while (i < NUM_SAVE_REPLAYS && !bFree) {
            if (!(gpMCReplayWriteImage->uFlags & MC_SAVE_REPLAY(i))) {
                bFree = 1;
            } else {
                i++;
            }
        }
        if (i == NUM_SAVE_REPLAYS) return -17;
        nReplay = i;
    }
    Mem_cpy(&gpMCReplayWriteImage->aReplay[nReplay], &gReplayData, sizeof(REPLAY_MOMENT_t));
    gpMCReplayWriteImage->uFlags |= MC_SAVE_REPLAY(nReplay);
    gpMCReplayWriteImage->trailer.aMagic[0] = '@';
    gpMCReplayWriteImage->trailer.aMagic[1] = 'B';
    gpMCReplayWriteImage->trailer.aMagic[2] = 'E';
    gpMCReplayWriteImage->trailer.uChecksum = MC_ComputeSaveGameCheckSum(gpMCReplayWriteImage,
            &gpMCReplayWriteImage->trailer);
    if (bNewFile) {
        nResult = MC_SaveFile(nPort, nSlot, MC_FILE_NAME, gpMCReplayWriteImage, MC_BUFFER_SIZE, NULL);
    } else {
        nResult = MC_SaveFile(nPort, nSlot, MC_FILE_NAME, gpMCReplayWriteImage, MC_BUFFER_SIZE,
                              MC_BACKUP_NAME);
    }
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

// Save gReplayData over replay nReplay of the save on the card (-1: into the first free one; -17
// when none is). -16 when the card has no save file.
s32 fn_800A0610(s32 nPort, s32 nSlot, s32 nReplay) {
    s32 nMount;
    s32 nResult;
    int i;
    u8 bFree;

    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    if (MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME) != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return -16;
    }
    if (MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCReplayReadImage, MC_BUFFER_SIZE) != 0) {
        gpMCReplayReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    if (!MC_SaveGameIsValid(gpMCReplayReadImage, &gpMCReplayReadImage->trailer)) {
        gpMCReplayReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    Mem_cpy(gpMCReplayWriteImage, gpMCReplayReadImage, MC_BUFFER_SIZE);
    gpMCReplayWriteImage->uFlags &= ~MC_SAVE_REPLAY(nReplay);
    if (nReplay == -1) {
        i = 0;
        bFree = 0;
        while (i < NUM_SAVE_REPLAYS && !bFree) {
            if (!(gpMCReplayReadImage->uFlags & MC_SAVE_REPLAY(i))) {
                bFree = 1;
            } else {
                i++;
            }
        }
        if (i == NUM_SAVE_REPLAYS) return -17;
        nReplay = i;
    }
    Mem_cpy(&gpMCReplayWriteImage->aReplay[nReplay], &gReplayData, sizeof(REPLAY_MOMENT_t));
    gpMCReplayWriteImage->uFlags |= MC_SAVE_REPLAY(nReplay);
    gpMCReplayWriteImage->trailer.aMagic[0] = '@';
    gpMCReplayWriteImage->trailer.aMagic[1] = 'B';
    gpMCReplayWriteImage->trailer.aMagic[2] = 'E';
    gpMCReplayWriteImage->trailer.uChecksum = MC_ComputeSaveGameCheckSum(gpMCReplayWriteImage,
            &gpMCReplayWriteImage->trailer);
    nResult = MC_SaveFile(nPort, nSlot, MC_FILE_NAME, gpMCReplayWriteImage, MC_BUFFER_SIZE, MC_BACKUP_NAME);
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

// Note in the card's MCCardState which replays the save on it holds.
static void MC_RefreshMCReplayInfo(s32 nPort, s32 nSlot) {
    MCCardState* pState;
    s32 nMount;
    int i;

    pState = MC_pGetMC(nPort, nSlot);
    BitArray_ClearArray(pState->aReplayUsed, 4);
    if (nPort >= MC_NUM_PORTS || nSlot >= MC_NUM_SLOTS) return;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return;
    if (MC_CheckCardReady(nPort, nSlot) != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return;
    }
    if (MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME) != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return;
    }
    if (MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCReplayReadImage, MC_BUFFER_SIZE) != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return;
    }
    if (!MC_SaveGameIsValid(gpMCReplayReadImage, &gpMCReplayReadImage->trailer)) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return;
    }
    for (i = 0; i < NUM_SAVE_REPLAYS; i++) {
        if (gpMCReplayReadImage->uFlags & MC_SAVE_REPLAY(i)) {
            BitArray_SetBit(pState->aReplayUsed, i);
        }
    }
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
}

// How many replays the save on the card at pPos holds.
s32 fn_800A09EC(MCCardPos* pPos) {
    MCCardState* pState;
    s32 nPort;
    s32 nSlot;
    int i;
    s32 nCount = 0;
    nSlot = pPos->nSlot;
    nPort = pPos->nPort;
    pState = MC_pGetMC(nPort, nSlot);
    MC_RefreshMCReplayInfo(nPort, nSlot);
    for (i = 0; i < NUM_SAVE_REPLAYS; i++) {
        if (BitArray_TestBit(pState->aReplayUsed, i)) {
            nCount++;
        }
    }
    return nCount;
}

// Delete the save file from the card.
s32 MC_DeleteSaveGame(s32 nPort, s32 nSlot) {
    s32 nMount;
    s32 nResult;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    nResult = MC_DeleteDirectory(nPort, nSlot, MC_DIR_NAME);
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

// The profile in pImage named szName (any case), or -15. nPort and nSlot are not used.
static s32 MC_FindUserInSaveGame(s32 nPort, s32 nSlot, const char* szName, SaveImage* pImage) {
    int i;
    int bFound;
    if (szName == NULL) return -15;
    i = 0;
    bFound = 0;
    while (i < NUM_SAVE_PROFILES && !bFound) {
        if ((pImage->uFlags & MC_SAVE_PROFILE(i)) && stricmp(pImage->aProfile[i].szName, szName) == 0) {
            bFound = 1;
        }
        if (!bFound) {
            i++;
        }
    }
    if (!bFound) return -15;
    return i;
}

// Where to save the profile named szName in pImage: its own slot, else the first free one, else -36.
static s32 MC_GetNextUserIndexInSaveGame(s32 nPort, s32 nSlot, const char* szName, SaveImage* pImage) {
    s32 nProfile;
    int i;
    nProfile = MC_FindUserInSaveGame(nPort, nSlot, szName, pImage);
    if (nProfile >= 0) return nProfile;
    for (i = 0; i < NUM_SAVE_PROFILES; i++) {
        if (!(pImage->uFlags & MC_SAVE_PROFILE(i))) return i;
    }
    return -36;
}

// Load the profile named pPos->szName from the save on the card into profile pPos->pos.nIndex, and the
// save's records into the game. A save marked "@BD" gets the profile's CrAP info reset and its
// created golfer's model set to 7 (as MC_LoadLastUser).
s32 MC_LoadUser(MCCardPosStr* pPos) {
    s32 nMount;
    s32 nResult;
    s32 nRead;
    s32 nPort;
    s32 nSlot;
    s32 nProfile;
    s32 nFound;
    char* szName;

    nSlot = pPos->pos.nSlot;
    nPort = pPos->pos.nPort;
    nProfile = pPos->pos.nIndex;
    szName = pPos->szName;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return nResult;
    }
    nResult = MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME);
    if (nResult != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return nResult;
    }
    nRead = MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCUserReadImage, MC_BUFFER_SIZE);
    if (nRead == MC_ERR_BADDATA) return MC_ERR_BADDATA;
    if (nRead != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return -15;
    }
    if (!MC_SaveGameIsValid(gpMCUserReadImage, &gpMCUserReadImage->trailer)) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return MC_ERR_BADDATA;
    }
    Mem_cpy(gpMCUserWriteImage, gpMCUserReadImage, MC_BUFFER_SIZE);
    nFound = MC_FindUserInSaveGame(nPort, nSlot, szName, gpMCUserWriteImage);
    if (nFound < 0) return nFound;
    if (gpMCUserWriteImage->uFlags & MC_SAVE_RECORDS) {
        MC_MergeRecords(&gpMCUserWriteImage->records);
    }
    Mem_cpy(&gpSaveData[nProfile], &gpMCUserWriteImage->aProfile[nFound], sizeof(SaveProfile));
    if (gpMCUserReadImage->trailer.aMagic[2] != 'E') {
        FE_CrAP_InitCrAPInfo(&gpSaveData[nProfile]);
        gpSaveData[nProfile].createdGolfer.modelID = 7;
    }
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nRead;
}

// Save profile pPos->nIndex (gpSaveData) to the card, over the saved profile of the same name or into a
// free slot, with the options and the records; the save then remembers it as the last one saved
// (nLastSavedProfile). With no save file on the card, one is made first (MC_SaveOptions).
s32 MC_SaveUser(MCCardPos* pPos) {
    s32 nProfile;
    s32 nMount;
    u8 bNewFile;
    s32 nPort;
    s32 nSlot;
    s32 nResult;

    nSlot = pPos->nSlot;
    nPort = pPos->nPort;
    nProfile = pPos->nIndex;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    bNewFile = 0;
    if (MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME) != 0) {
        bNewFile = 1;
        if (gMCCards[nPort][nSlot].nFreeBlocks
            < MC_BlocksNeededForSave(nPort, nSlot, 0, MC_FILETYPE_OPTIONS)) {
            return MC_ERR_INSSPACE;
        }
        nResult = MC_SaveOptions(pPos);
        if (nResult != 0) return nResult;
    }
    if (MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCReadImage, MC_BUFFER_SIZE) != 0) {
        gpMCReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    if (!MC_SaveGameIsValid(gpMCReadImage, &gpMCReadImage->trailer)) {
        gpMCReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    Mem_cpy(gpMCWriteImage, gpMCReadImage, MC_BUFFER_SIZE);
    gpMCWriteImage->uFlags |= MC_SAVE_OPTIONS;
    gpMCWriteImage->uFlags |= MC_SAVE_RECORDS;
    Mem_cpy(&gpMCWriteImage->options, &gSession.options, sizeof(GAME_OPTIONS_t));
    Mem_cpy(&gpMCWriteImage->records, gSession.aCourseRecord, sizeof(SaveRecords));
    nResult = MC_GetNextUserIndexInSaveGame(nPort, nSlot, gpSaveData[nProfile].szName, gpMCWriteImage);
    if (nResult < 0) return nResult;
    gpMCWriteImage->uFlags |= MC_SAVE_PROFILE(nResult);
    Mem_cpy(&gpMCWriteImage->aProfile[nResult], &gpSaveData[nProfile], sizeof(SaveProfile));
    gpMCWriteImage->nLastSavedProfile = nResult;
    gpMCWriteImage->uFlags |= MC_SAVE_LAST_PROFILE;
    gpMCWriteImage->trailer.aMagic[0] = '@';
    gpMCWriteImage->trailer.aMagic[1] = 'B';
    gpMCWriteImage->trailer.aMagic[2] = 'E';
    gpMCWriteImage->trailer.uChecksum = MC_ComputeSaveGameCheckSum(gpMCWriteImage, &gpMCWriteImage->trailer);
    if (bNewFile) {
        nResult = MC_SaveFile(nPort, nSlot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE, NULL);
    } else {
        nResult = MC_SaveFile(nPort, nSlot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE,
                              MC_BACKUP_NAME);
    }
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

// Save profile nProfile (gpSaveData) over the saved profile named szName, with the options and the
// records; the save then remembers it as the last one saved (nLastSavedProfile).
s32 fn_800A1164(s32 nPort, s32 nSlot, const char* szName, s32 nProfile) {
    s32 nMount;
    s32 nResult;
    s32 nFound;

    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    if (MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME) != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return -15;
    }
    if (MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCReadImage, MC_BUFFER_SIZE) != 0) {
        gpMCReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    if (!MC_SaveGameIsValid(gpMCReadImage, &gpMCReadImage->trailer)) {
        gpMCReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    Mem_cpy(gpMCWriteImage, gpMCReadImage, MC_BUFFER_SIZE);
    nFound = MC_FindUserInSaveGame(nPort, nSlot, szName, gpMCWriteImage);
    if (nFound < 0) return nFound;
    gpMCUserWriteImage->uFlags &= ~MC_SAVE_PROFILE(nFound);
    gpMCUserWriteImage->uFlags |= MC_SAVE_PROFILE(nFound);
    Mem_cpy(&gpMCUserWriteImage->aProfile[nFound], &gpSaveData[nProfile], sizeof(SaveProfile));
    gpMCWriteImage->nLastSavedProfile = nFound;
    gpMCWriteImage->uFlags |= MC_SAVE_LAST_PROFILE;
    gpMCWriteImage->uFlags |= MC_SAVE_OPTIONS;
    gpMCWriteImage->uFlags |= MC_SAVE_RECORDS;
    Mem_cpy(&gpMCWriteImage->options, &gSession.options, sizeof(GAME_OPTIONS_t));
    Mem_cpy(&gpMCWriteImage->records, gSession.aCourseRecord, sizeof(SaveRecords));
    gpMCWriteImage->trailer.aMagic[0] = '@';
    gpMCWriteImage->trailer.aMagic[1] = 'B';
    gpMCWriteImage->trailer.aMagic[2] = 'E';
    gpMCWriteImage->trailer.uChecksum = MC_ComputeSaveGameCheckSum(gpMCWriteImage, &gpMCWriteImage->trailer);
    nResult = MC_SaveFile(nPort, nSlot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE, MC_BACKUP_NAME);
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

// Load the save on the card and take the profile it was last saved from (nLastSavedProfile) into
// profile nProfile, and the save's records into the game. A save marked "@BD" (older than "@BE") gets
// its CrAP info reset and its created golfer's model set to 7.
static s32 MC_LoadLastUser(s32 nPort, s32 nSlot, s32 nProfile) {
    s32 nMount;
    s32 nResult;

    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) return nResult;
    nResult = MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME);
    if (nResult == 0) {
        nResult = MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCReadImage, MC_BUFFER_SIZE);
        if (nResult != 0) {
            return (nResult == MC_ERR_BADDATA) ? MC_ERR_BADDATA : -15;
        }
        if (!MC_SaveGameIsValid(gpMCReadImage, &gpMCReadImage->trailer)) return MC_ERR_BADDATA;
        Mem_cpy(gpMCWriteImage, gpMCReadImage, MC_BUFFER_SIZE);
        if (!(gpMCWriteImage->uFlags & MC_SAVE_LAST_PROFILE)) return -15;
        if (!(gpMCWriteImage->uFlags & MC_SAVE_PROFILE(gpMCWriteImage->nLastSavedProfile))) return -15;
        if (gpMCWriteImage->uFlags & MC_SAVE_RECORDS) {
            MC_MergeRecords(&gpMCWriteImage->records);
        }
        Mem_cpy(&gpSaveData[nProfile], &gpMCWriteImage->aProfile[gpMCWriteImage->nLastSavedProfile],
                sizeof(SaveProfile));
        if (gpMCUserReadImage->trailer.aMagic[2] != 'E') {
            FE_CrAP_InitCrAPInfo(&gpSaveData[nProfile]);
            gpSaveData[nProfile].createdGolfer.modelID = 7;
        }
    }
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

// The name of profile nProfile in the save on the card, into szName ("" and -15 when there is none).
s32 MC_GetUser(s32 nPort, s32 nSlot, s32 nProfile, char* szName) {
    s32 nMount;
    s32 nResult;

    if (nPort >= MC_NUM_PORTS || nSlot >= MC_NUM_SLOTS) return -15;
    szName[0] = 0;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return nResult;
    }
    nResult = MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME);
    if (nResult != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return nResult;
    }
    nResult = MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCUserReadImage, MC_BUFFER_SIZE);
    if (nResult != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return nResult;
    }
    if (!MC_SaveGameIsValid(gpMCUserReadImage, &gpMCUserReadImage->trailer)) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return MC_ERR_BADDATA;
    }
    Mem_cpy(gpMCUserWriteImage, gpMCUserReadImage, MC_BUFFER_SIZE);
    if (gpMCUserWriteImage->uFlags & MC_SAVE_PROFILE(nProfile)) {
        strncpy(szName, gpMCUserWriteImage->aProfile[nProfile].szName, 0x1D);
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return 0;
    }
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return -15;
}

// Whether the card at pPos holds the save file (one of the file functions in gMCFileTypeOps).
static int fn_800A1758(MCCardPos* pPos) {
    return fn_800A2248(pPos->nPort, pPos->nSlot) == 0;
}

// Read the names of the profiles saved on the card into its MCCardState, for the menus.
static void MC_RefreshMCUserInfo(s32 nPort, s32 nSlot) {
    MCCardState* pState;
    s32 nMount;
    int i;

    pState = MC_pGetMC(nPort, nSlot);
    BitArray_ClearArray(pState->aNameUsed, 4);
    pState->aszName[0][0] = 0;
    pState->aszName[1][0] = 0;
    pState->aszName[2][0] = 0;
    pState->aszName[3][0] = 0;
    if (nPort >= MC_NUM_PORTS || nSlot >= MC_NUM_SLOTS) return;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return;
    if (MC_CheckCardReady(nPort, nSlot) != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return;
    }
    if (MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME) != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return;
    }
    if (MC_LoadFile(nPort, nSlot, MC_FILE_NAME, gpMCUserReadImage, MC_BUFFER_SIZE) != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return;
    }
    if (!MC_SaveGameIsValid(gpMCUserReadImage, &gpMCUserReadImage->trailer)) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return;
    }
    Mem_cpy(gpMCUserWriteImage, gpMCUserReadImage, MC_BUFFER_SIZE);
    for (i = 0; i < NUM_SAVE_PROFILES; i++) {
        if (gpMCUserWriteImage->uFlags & MC_SAVE_PROFILE(i)) {
            BitArray_SetBit(pState->aNameUsed, i);
            strncpy(pState->aszName[i], gpMCUserWriteImage->aProfile[i].szName, 0x1D);
        }
    }
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
}

// How many profiles the card at pPos holds (MC_RefreshMCUserInfo reads their names).
s32 MC_GetNumUser(MCCardPos* pPos) {
    MCCardState* pState;
    s32 nPort;
    s32 nSlot;
    int i;
    s32 nCount = 0;
    nSlot = pPos->nSlot;
    nPort = pPos->nPort;
    pState = MC_pGetMC(nPort, nSlot);
    MC_RefreshMCUserInfo(nPort, nSlot);
    for (i = 0; i < 4; i++) {
        if (BitArray_TestBit(pState->aNameUsed, i)) {
            nCount++;
        }
    }
    return nCount;
}

static void fn_800A19F4(void) {
}

// ---- reading the 'eagm' text: lines end in '\r\n', the buffer ends in 0xFF (-1 as a char) ----

// The length of the line at p.
static s32 MC_StringLength(const char* p) {
    s32 nLen = 0;
    while (*p != '\r' && *p != -1) {
        nLen++;
        p++;
    }
    return nLen;
}

// Skip white space; NULL at the end of the buffer.
static char* MC_SkipLeadingSpaces(char* p) {
    while (*p != -1 && isspace(*p)) {
        p++;
    }
    if (*p == -1) {
        return NULL;
    }
    return p;
}

// The next line's text, past its white space; NULL at the end of the buffer or at the line
// "END_OF_FILE".
static char* MC_SkipToNextLine(char* p) {
    char* pLine;
    while (*p != '\n' && *p != -1) {
        p++;
    }
    if (*p == -1) {
        return NULL;
    }
    pLine = MC_SkipLeadingSpaces(p);
    if (strncmp("END_OF_FILE", pLine, strlen("END_OF_FILE")) != 0) {
        return pLine;
    }
    return NULL;
}

// How many lines follow p before the next one that starts with a quote.
static s32 MC_CountSlusNumbers(char* p) {
    s32 nLines = 0;
    u8 bFound;
    p = MC_SkipToNextLine(p);
    bFound = 0;
    while (!bFound && p != NULL) {
        if (*p != '"') {
            nLines++;
            p = MC_SkipToNextLine(p);
        } else {
            bFound = 1;
        }
    }
    return nLines;
}

// How many lines from p on start with a quote.
static s32 MC_CountTitles(char* p) {
    s32 nQuoted = 0;
    while (p != NULL) {
        if (*p == '"') {
            nQuoted++;
        }
        p = MC_SkipToNextLine(p);
    }
    return nQuoted;
}

// Free the 'eagm' list.
void MC_FreeEAGameList(void) {
    int i;
    if (gpMCEATitles != NULL) {
        for (i = 0; i < gMCNumEATitles; i++) {
            Circular_MemFreeFunc(gpMCEATitles[i].pSlusNumbers);
        }
        Circular_MemFreeFunc(gpMCEATitles);
        gpMCEATitles = NULL;
    }
}

// Trim szText in place: the white space at both ends, a final 0xFF, and every quote.
static void MC_CleanGameString(char* szText) {
    char aBuf[0x40];
    s32 nLen;
    char* pStart;
    char* pEnd;
    s32 n;

    nLen = strlen(szText);
    pStart = szText;
    while (isspace(*pStart)) {
        pStart++;
    }
    pEnd = &szText[nLen - 1];
    if (*pEnd == -1) {
        pEnd--;
    }
    while (isspace(*pEnd)) {
        pEnd--;
    }
    n = 0;
    for (; *pStart != 0 && pStart != pEnd + 1 && *pStart != -1; pStart++) {
        if (*pStart != '"') {
            aBuf[n++] = *pStart;
        }
    }
    aBuf[n] = 0;
    strcpy(szText, aBuf);
}

// The 'eagm' handler: build the 'eagm' list from the object's text, then free the object. The text
// is a list of entries, each a quoted line with the entry's name followed by its names, one a line.
void MC_LoadEAGameListfromStream(TStreamData* pObject) {
    char* p;
    int i;
    int j;
    s32 nLen;

    if (gpMCEATitles != NULL) {
        Circular_MemFreeFunc(pObject);
        return;
    }
    p = (char*)pObject->pData;
    gMCNumEATitles = MC_CountTitles(p);
    if (gMCNumEATitles == 0) {
        Circular_MemFreeFunc(pObject);
        return;
    }
    gpMCEATitles = Circular_MemAllocFunc(gMCNumEATitles * sizeof(MCEagmEntry), MEMTYPE_LOW, 0x10, "MC.c",
                                         3336);
    for (i = 0; i < gMCNumEATitles; i++) {
        gpMCEATitles[i].nNumSlusNumbers = MC_CountSlusNumbers(p);
        gpMCEATitles[i].pSlusNumbers = Circular_MemAllocFunc(gpMCEATitles[i].nNumSlusNumbers * 16,
                MEMTYPE_LOW, 0x10, "MC.c", 3349);
        for (j = 0; j < gpMCEATitles[i].nNumSlusNumbers + 1; j++) {
            p = MC_SkipToNextLine(p);
        }
    }
    p = (char*)pObject->pData;
    for (i = 0; i < gMCNumEATitles; i++) {
        gpMCEATitles[i].bFound = 0;
        nLen = MC_StringLength(p);
        strncpy(gpMCEATitles[i].szName, p, nLen);
        gpMCEATitles[i].szName[nLen] = 0;
        MC_CleanGameString(gpMCEATitles[i].szName);
        p = MC_SkipToNextLine(p);
        for (j = 0; j < gpMCEATitles[i].nNumSlusNumbers; j++) {
            nLen = MC_StringLength(p);
            strncpy(gpMCEATitles[i].pSlusNumbers + j * 16, p, nLen);
            (gpMCEATitles[i].pSlusNumbers + j * 16)[nLen] = 0;
            MC_CleanGameString(gpMCEATitles[i].pSlusNumbers + j * 16);
            p = MC_SkipToNextLine(p);
        }
    }
    Circular_MemFreeFunc(pObject);
}

// Find the first 'eagm' entry holding a name that szGameCode starts with: mark it and set its bit
// in gMCUnreadEATitlesFound.
void MC_RecordEATitleByName(const char* szGameCode) {
    int i;
    int j;
    for (i = 0; i < gMCNumEATitles; i++) {
        for (j = 0; j < gpMCEATitles[i].nNumSlusNumbers; j++) {
            if (strncmp(gpMCEATitles[i].pSlusNumbers + j * 16, szGameCode,
                        strlen(gpMCEATitles[i].pSlusNumbers + j * 16)) == 0) {
                gpMCEATitles[i].bFound = 1;
                BitArray_SetBit(gMCUnreadEATitlesFound, i);
                return;
            }
        }
    }
}

// How many 'eagm' entries are marked.
s32 MC_TalleyEATitlesFound(void) {
    s32 nMarked = 0;
    MCEagmEntry* pEntry = gpMCEATitles;
    int i;
    for (i = 0; i < gMCNumEATitles; i++) {
        if (pEntry->bFound) {
            nMarked++;
        }
        pEntry++;
    }
    return nMarked;
}

// At start-up: point the images' spare pointers at the second image, build the CRC table, start the
// CARD library and clear the per-card format failures and the 'eagm' bits.
void MC_OpenONCE(void) {
    int nPort;
    int nSlot;
    fn_800A19F4();
    if (gpMCWriteImage == NULL) {
        gpMCWriteImage = NULL;
        gpMCUserWriteImage = NULL;
        gpMCReplayWriteImage = NULL;
    }
    if (gpMCUserWriteImage == NULL) {
        gpMCUserWriteImage = gpMCWriteImage;
    }
    if (gpMCReplayWriteImage == NULL) {
        gpMCReplayWriteImage = gpMCWriteImage;
    }
    MC_FillCRCTable();
    CARDInit();
    for (nPort = 0; nPort < MC_NUM_PORTS; nPort++) {
        for (nSlot = 0; nSlot < 2; nSlot++) {
            gMCCards[nPort][nSlot].bFormatIOError = 0;
        }
    }
    BitArray_ClearArray(gMCUnreadEATitlesFound, 0x80);
}

// Format the card. A card that is broken or has the wrong encoding can still be formatted.
s32 MC_FormatCard(s32 nPort, s32 nSlot) {
    s32 nMount;
    s32 nResult;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED && nMount != MC_ERR_ENCODING &&
        nMount != MC_ERR_BROKEN) {
        return nMount;
    }
    nResult = fn_8009E918(nPort, nSlot);
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

s32 fn_800A218C(s32 nPort, s32 nSlot) {
    return MC_ERR_NOFILE;
}

// Look on the card for a file whose name holds "BASLUS-20572" (fn_8009F6A0): 0 when there is one.
s32 fn_800A2194(s32 nPort, s32 nSlot) {
    s32 nMount;
    s32 nResult;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return nResult;
    }
    nResult = fn_8009F6A0(nPort, nSlot);
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

// Whether the card holds the save file (0), or why not.
static s32 fn_800A2248(s32 nPort, s32 nSlot) {
    s32 nMount;
    s32 nResult;
    nMount = MC_MountCard(nPort, nSlot);
    if (nMount != 0 && nMount != MC_ERR_MOUNTED) return nMount;
    nResult = MC_CheckCardReady(nPort, nSlot);
    if (nResult != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return nResult;
    }
    nResult = MC_GotoDirectory(nPort, nSlot, MC_DIR_NAME);
    if (nResult != 0) {
        if (nMount == 0) {
            MC_UnmountCard(nPort, nSlot);
        }
        return nResult;
    }
    nResult = MC_FileExists(nPort, nSlot, MC_FILE_NAME);
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

// Whether the data from pData up to pTrailer is a good save: the mark "@BD" or "@BE", then the
// checksum.
u8 MC_SaveGameIsValid(void* pData, SaveTrailer* pTrailer) {
    u32 uSum;
    if (pTrailer->aMagic[0] != '@' || pTrailer->aMagic[1] != 'B'
        || (pTrailer->aMagic[2] != 'D' && pTrailer->aMagic[2] != 'E')) {
        return 0;
    }
    uSum = MC_ComputeSaveGameCheckSum(pData, pTrailer);
    if (uSum != pTrailer->uChecksum) {
        return 0;
    }
    return 1;
}

// The save's CRC-32, over the table MC_FillCRCTable builds: pData up to pTrailer's uChecksum, the
// mark included. uChecksum is set to 0 while it runs and put back after, though the sum stops
// short of it.
static u32 MC_ComputeSaveGameCheckSum(void* pData, SaveTrailer* pTrailer) {
    u32 i;
    u8* p = pData;
    u32 nLen = (u8*)&pTrailer->uChecksum - p;
    u32 uCrc = 0xFFFFFFFF;
    u32 uSaved = pTrailer->uChecksum;
    pTrailer->uChecksum = 0;
    for (i = 0; i < nLen; i++) {
        uCrc = (uCrc >> 8) ^ gMCCRCTable[(uCrc ^ *p++) & 0xFF];
    }
    pTrailer->uChecksum = uSaved;
    return uCrc ^ 0xFFFFFFFF;
}

// Build the CRC table, at start-up (MC_OpenONCE). It shifts right but uses the polynomial's
// unreflected form 0x04C11DB7 (the usual table takes 0xEDB88320), so this is not the standard
// CRC-32; the game only ever checks its own sums with it.
static void MC_FillCRCTable(void) {
    u32 i;
    u32 uCrc;
    int k;
    for (i = 0; i < 256; i++) {
        uCrc = i;
        for (k = 0; k < 8; k++) {
            if (uCrc & 1) {
                uCrc = (uCrc >> 1) ^ 0x04C11DB7;
            } else {
                uCrc >>= 1;
            }
        }
        gMCCRCTable[i] = uCrc;
    }
}

u8 MC_EASaveExists(s32 nEntry) {
    return gpMCEATitles[nEntry].bFound;
}

char* MC_GetEASaveName(s32 nEntry) {
    return gpMCEATitles[nEntry].szName;
}

s32 MC_GetNumEATitles(void) {
    return gMCNumEATitles;
}

// Op 3 of this file's gMCFileTypeOps, one per save kind (fn_800A2630 options, fn_800A26A0 user,
// fn_800A2668 replay), all three the same test: whether the save file on the card is bad data
// (MC_ERR_BADDATA from fn_8009EE28, which mounts the card and checks the file and its backup).
static s32 fn_800A2630(MCCardPos* pPos) {
    return fn_8009EE28(pPos->nPort, pPos->nSlot) == MC_ERR_BADDATA;
}

static s32 fn_800A2668(MCCardPos* pPos) {
    return fn_8009EE28(pPos->nPort, pPos->nSlot) == MC_ERR_BADDATA;
}

static s32 fn_800A26A0(MCCardPos* pPos) {
    return fn_8009EE28(pPos->nPort, pPos->nSlot) == MC_ERR_BADDATA;
}

// Op 4 of this file's gMCFileTypeOps, one per save kind: the blocks that kind of save needs on the card.
// MC_CallActionFnMemoryRequired hands it to startUp.c.
static s32 MC_MemoryRequiredForOptions(MCCardPos* pPos) {
    return MC_BlocksNeededForSave(pPos->nPort, pPos->nSlot, 0, MC_FILETYPE_OPTIONS);
}

static s32 fn_800A270C(MCCardPos* pPos) {
    return MC_BlocksNeededForSave(pPos->nPort, pPos->nSlot, 0, MC_FILETYPE_USER);
}

static s32 fn_800A2740(MCCardPos* pPos) {
    return MC_BlocksNeededForSave(pPos->nPort, pPos->nSlot, 0, MC_FILETYPE_REPLAY);
}

void MC_ConvertWideCharToChar(const u16* szSrc, char* szDst, s32 nMax) {
    while (*szSrc != 0 && nMax > 1) {
        if (*szSrc > 0xFF) {
            *szDst = '\xAC';
        } else {
            *szDst = *szSrc;
        }
        szSrc++;
        szDst++;
        nMax--;
    }
    *szDst = 0;
}

void MC_ConvertCharToWideChar(const char* szSrc, u16* szDst, s32 nMax) {
    while (*szSrc != 0 && nMax > 1) {
        *szDst = *szSrc;
        szSrc++;
        nMax--;
        szDst++;
    }
    *szDst = 0;
}

s32 fn_800A27F4(void) {
    return gMCLastSavedProfile;
}
