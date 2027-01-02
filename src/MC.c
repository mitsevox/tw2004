// MC.c: the memory card's game side: finds the save file on the cards, loads and saves the options, the
// records, the replays and the profiles in it, and keeps the list of EA's other games whose saves it knows.
// Each operation mounts the card; one that finds it mounted already leaves it mounted at the end.

#include "golfer.h"
#include "charstate.h"
#include "core/memcard.h"
#include "core/startup.h"
#include "frontend/fe.h"
#include "game/earnings.h"
#include "game/frontend.h"
#include "frontend/uistudio.h"
#include "core/easb.h"

static u32 MC_ComputeSaveGameCheckSum(void* pData, MC_CHECKSUM_INFO_t* sg);
static s32 MC_LoadLastUser(s32 port, s32 slot, s32 userID);
static s32 MC_SaveGameExists(s32 port, s32 slot);
static s32 MC_FindUserInSaveGame(s32 port, s32 slot, const char* name, MC_SAVEFILE_t* saveGame);
static s32 MC_GetNextUserIndexInSaveGame(s32 port, s32 slot, const char* name, MC_SAVEFILE_t* saveGame);
static void MC_FillCRCTable(void);
static s32 MC_GetNumOptions(MC_ArgsNumFilesOnCardT* spArgs);
static s32 MC_IsOptionsDataCorrupt(MC_ArgsDataCorruptT* spArgs);
static s32 MC_MemoryRequiredForOptions(MC_ArgsMemoryRequiredT* spArgs);
static s32 MC_IsUserDataCorrupt(MC_ArgsDataCorruptT* spArgs);
static s32 MC_MemoryRequiredForUser(MC_ArgsMemoryRequiredT* spArgs);
static s32 MC_IsReplayDataCorrupt(MC_ArgsDataCorruptT* spArgs);
static s32 MC_MemoryRequiredForReplay(MC_ArgsMemoryRequiredT* spArgs);

MC_ActionFnsT gMCFileTypeOps[MC_NUM_FILETYPES] = {
    { MC_SaveOptions, MC_LoadOptions, MC_GetNumOptions, MC_IsOptionsDataCorrupt,
      MC_MemoryRequiredForOptions },
    { MC_SaveUser, MC_LoadUser, MC_GetNumUser, MC_IsUserDataCorrupt, MC_MemoryRequiredForUser },
    { MC_SaveReplay, MC_LoadReplay, MC_GetNumReplay, MC_IsReplayDataCorrupt, MC_MemoryRequiredForReplay },
    { EASBio_MCSaveFile, NULL, EASBio_MCFileExists, EASBio_MCIsDataCorrupt, EASBio_MCMemoryRequired }
};

GolfMemCard_t gMCCards[MC_NUM_PORTS][MC_NUM_SLOTS];
u32 gMCCRCTable[MC_CRC_TABLE_SIZE];
u32 gMCUnreadEATitlesFound[4];

// Whether port has a multitap plugged in. None has on the GameCube: MC_Connect clears them all.
u8 MC_IsMultitapPluggedIn(int port) {
    return gbMCMultitapPluggedIn[port];
}

GolfMemCard_t MC_GetMC(int port, int slot) {
    return gMCCards[port][slot];
}

GolfMemCard_t* MC_pGetMC(s32 port, s32 slot) {
    return &gMCCards[port][slot];
}

// At boot: loads the profile a card's save was last saved from into slot 0, from the first card that has
// one, and marks it loaded for the menus. Returns whether a card had one.
u8 MC_LoadInitialUser(void) {
    int port;

    gCurGolferRecord.available = 0;
    for (port = 0; port < MC_NUM_PORTS; port++) {
        if (MC_LoadLastUser(port, 0, 0) == 0) {
            gFEState.bLoaded[0] = 1;
            return 1;
        }
    }
    return 0;
}

// Offers a save's course, skill-zone and long-drive records to the game's: each entry its own table does
// not already hold goes to HighScoreRecords_CheckRecord, for no player. The current course is set for each
// course's records, and one game mode and a table index as the hole for each of the other two tables; the
// round's are put back at the end.
static void MC_MergeRecords(GAME_RECORDS_t* newRecords) {
    int nSavedMode;
    int saveCourseID;
    int savedHole;
    GAME_RECORDS_t* pRow;
    GAME_RECORDS_t* pHole3;
    int recordIdx;
    int place;
    GAME_RECORDS_t* pHole;
    GAME_RECORDS_t* pRow3;
    int recordIdx2;
    int nHole;
    int courseID;
    int place2;
    int nHole3;
    int recordIdx3;
    int place3;
    GLOBAL_RECORD_t* pCurrRecord;

    nSavedMode = GM_GetModeType();
    savedHole = gpGame->nCurHoleNum;
    saveCourseID = Game_GetCourse();
    for (courseID = 0; courseID < NUM_COURSE_RECORDS; courseID++) {
        GM_SetCurrentCourse(courseID);
        for (recordIdx = 0; recordIdx < RECORD_NUM_COURSE_KINDS; recordIdx++) {
            for (place = 0; place < RECORD_NUM_PLACES; place++) {
                pCurrRecord = &newRecords->aCourseRecord[(u32)courseID].aRecord[(u32)recordIdx][place];
                if (!HighScoreRecords_RecordExist(recordIdx, pCurrRecord->nValue, pCurrRecord->szName,
                                                  courseID)) {
                    HighScoreRecords_CheckRecord(recordIdx, pCurrRecord->nValue, 1, pCurrRecord->szName,
                                                 PLAYER_NONE);
                }
            }
        }
    }
    // fake match: pRow and pRow3 walk the tables one GLOBAL_RECORD_t at a time, in place of indexes
    gpGame->nMode = GM_SkillZoneTarget_mode;
    for (nHole = 0; nHole < RECORD_NUM_SKILLZONE_HOLES; nHole++) {
        gpGame->nCurHoleNum = nHole;
        pHole = (GAME_RECORDS_t*)((GLOBAL_RECORD_t*)newRecords +
                                  (u32)nHole * (RECORD_NUM_SKILLZONE_TYPES * RECORD_NUM_PLACES));
        for (recordIdx2 = 0; recordIdx2 < RECORD_NUM_SKILLZONE_TYPES; recordIdx2++) {
            pRow = (GAME_RECORDS_t*)((GLOBAL_RECORD_t*)pHole + (u32)recordIdx2 * RECORD_NUM_PLACES);
            for (place2 = 0; place2 < RECORD_NUM_PLACES;
                 place2++, pRow = (GAME_RECORDS_t*)((GLOBAL_RECORD_t*)pRow + 1)) {
                if (!HighScoreRecords_SkillZoneRecordExist(recordIdx2,
                                                           pRow->aSkillZoneRecords[0][0][0].nValue,
                                                           pRow->aSkillZoneRecords[0][0][0].szName, nHole)) {
                    HighScoreRecords_CheckRecord(recordIdx2, pRow->aSkillZoneRecords[0][0][0].nValue, 1,
                                                 pRow->aSkillZoneRecords[0][0][0].szName, PLAYER_NONE);
                }
            }
        }
    }
    gpGame->nMode = GM_LongDrive_mode;
    for (nHole3 = 0; nHole3 < RECORD_NUM_LONG_DRIVE_HOLES; nHole3++) {
        gpGame->nCurHoleNum = nHole3;
        pHole3 = (GAME_RECORDS_t*)((GLOBAL_RECORD_t*)newRecords +
                                   (u32)nHole3 * (RECORD_NUM_LONG_DRIVE_TYPES * RECORD_NUM_PLACES));
        for (recordIdx3 = 0; recordIdx3 < RECORD_NUM_LONG_DRIVE_TYPES; recordIdx3++) {
            pRow3 = (GAME_RECORDS_t*)((GLOBAL_RECORD_t*)pHole3 + (u32)recordIdx3 * RECORD_NUM_PLACES);
            for (place3 = 0; place3 < RECORD_NUM_PLACES;
                 place3++, pRow3 = (GAME_RECORDS_t*)((GLOBAL_RECORD_t*)pRow3 + 1)) {
                if (!HighScoreRecords_LongDriveRecordExist(recordIdx3,
                                                           pRow3->aLongDriveRecords[0][0][0].nValue,
                                                           pRow3->aLongDriveRecords[0][0][0].szName,
                                                           nHole3)) {
                    HighScoreRecords_CheckRecord(recordIdx3, pRow3->aLongDriveRecords[0][0][0].nValue, 1,
                                                 pRow3->aLongDriveRecords[0][0][0].szName, PLAYER_NONE);
                }
            }
        }
    }
    gpGame->nMode = nSavedMode;
    gpGame->nCurHoleNum = savedHole;
    GM_SetCurrentCourse(saveCourseID);
}

// At boot: looks for a good save on each card, and takes the options and the records from the first into
// the game. The start-up screens are told when a save is being read, and when no card had a good one.
s32 MC_LoadOptionsFromFirstCardFound(void) {
    s32 mountCode;
    u8 optionsLoaded;
    int port;
    int slot;
    s32 errCode;
    MsgArg args[2];
    MsgArg arg;

    optionsLoaded = 0;
    for (port = 0; port < MC_NUM_PORTS && !optionsLoaded; port++) {
        for (slot = 0; slot < MC_NUM_SLOTS && !optionsLoaded; slot++) {
            if (MC_CheckSaveGame_WithRestore(port, slot) != 0) continue;
            mountCode = MC_MountCard(port, slot);
            if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) continue;
            if (MC_CheckCardReady(port, slot) == 0) {
                errCode = MC_GotoDirectory(port, slot, MC_DIR_NAME);
                if (errCode == 0) {
                    if (gpFrontEnd != NULL) {
                        Mem_set(args, 0, sizeof(args));
                        args[0].i = port;
                        args[1].i = slot;
                        UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_LOADING_SAVE, 2, (s32*)args);
                    }
                    errCode = MC_LoadFile(port, slot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE);
                    if (errCode == 0) {
                        if (MC_SaveGameIsValid(gpMCWriteImage, &gpMCWriteImage->trailer)) {
                            optionsLoaded = 1;
                        } else {
                            gpMCWriteImage->uFlags = 0;
                        }
                    } else if (errCode == MC_ERR_BADDATA) {
                        gpMCWriteImage->uFlags = 0;
                    }
                }
            }
            if (mountCode == 0) {
                MC_UnmountCard(port, slot);
            }
        }
    }
    if (optionsLoaded) {
        // the unmount freed both images; the one that comes back is the first, which
        // MC_CheckSaveGame_WithRestore read the save into
        MC_UnparkSaveImages();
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
        UISDoHint(gpFrontEnd->pHandler, STARTUP_HINT_NO_SAVE, 1, (s32*)&arg);
    }
    return errCode;
}

// The menus' load of the options and the records. It reads the save only when MC_GotoDirectory finds none,
// so the read fails too and its error comes back; with a save on the card nothing is read and 0 comes
// back. The game's options and records never change.
s32 MC_LoadOptions(MC_ArgsLoadT* spArgs) {
    u8 optionsLoaded;
    s32 port;
    s32 mountCode;
    s32 errCode;
    s32 slot;

    optionsLoaded = 0;
    slot = spArgs->nSlot;
    port = spArgs->nPort;
    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    errCode = MC_CheckCardReady(port, slot);
    if (errCode != 0) return errCode;
    errCode = MC_GotoDirectory(port, slot, MC_DIR_NAME);
    if (errCode != 0) {
        errCode = MC_LoadFile(port, slot, MC_FILE_NAME, gpMCReadImage, MC_BUFFER_SIZE);
        if (errCode == 0) {
            if (MC_SaveGameIsValid(gpMCReadImage, &gpMCReadImage->trailer)) {
                optionsLoaded = 1;
                Mem_cpy(gpMCWriteImage, gpMCReadImage, MC_BUFFER_SIZE);
            } else {
                gpMCWriteImage->uFlags = 0;
            }
        } else if (errCode == MC_ERR_BADDATA) {
            gpMCWriteImage->uFlags = 0;
        }
    }
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    if (optionsLoaded) {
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
    return errCode;
}

// Saves the options and the records: into the save on the card, or as a new one when there is none and the
// card has room.
s32 MC_SaveOptions(MC_ArgsSaveT* spArgs) {
    s32 mountCode;
    s32 return_value;
    s32 port;
    s32 slot;

    slot = spArgs->nSlot;
    port = spArgs->nPort;
    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    return_value = MC_CheckCardReady(port, slot);
    if (return_value != 0) return return_value;
    if (MC_GotoDirectory(port, slot, MC_DIR_NAME) != 0) {
        if (gMCCards[port][slot].nFreeBlocks < MC_BlocksNeededForSave(port, slot, 0, MC_FILETYPE_OPTIONS)) {
            return MC_ERR_INSSPACE;
        }
        return_value = MC_CreateDirectory(port, slot, MC_DIR_NAME, 0);
        if (return_value != 0) return return_value;
        MC_GotoDirectory(port, slot, MC_DIR_NAME);
        MC_FillSaveFileHeader(gpMCWriteImage->szGameName, gpMCWriteImage->szComment, gpMCWriteImage->aIcon,
                              gpMCWriteImage->aBanner);
        gpMCWriteImage->uFlags = 0;
        gpMCWriteImage->uFlags |= MC_SAVE_OPTIONS;
        gpMCWriteImage->uFlags |= MC_SAVE_RECORDS;
        Mem_cpy(&gpMCWriteImage->options, &gSession.options, sizeof(GAME_OPTIONS_t));
        Mem_cpy(&gpMCWriteImage->records, gSession.aCourseRecord, sizeof(GAME_RECORDS_t));
        gpMCWriteImage->trailer.aMagic[0] = '@';
        gpMCWriteImage->trailer.aMagic[1] = 'B';
        gpMCWriteImage->trailer.aMagic[2] = MC_SAVE_VERSION;
        gpMCWriteImage->trailer.uChecksum =
            MC_ComputeSaveGameCheckSum(gpMCWriteImage, &gpMCWriteImage->trailer);
        return_value = MC_SaveFile(port, slot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE, NULL);
        if (return_value != 0) {
            MC_DeleteDirectory(port, slot, MC_DIR_NAME);
            return return_value;
        }
    } else {
        if (MC_LoadFile(port, slot, MC_FILE_NAME, gpMCReadImage, MC_BUFFER_SIZE) != 0) {
            gpMCReadImage->uFlags = 0;
            if (mountCode == 0) {
                MC_UnmountCard(port, slot);
            }
            return MC_ERR_BADDATA;
        }
        if (!MC_SaveGameIsValid(gpMCReadImage, &gpMCReadImage->trailer)) {
            gpMCReadImage->uFlags = 0;
            if (mountCode == 0) {
                MC_UnmountCard(port, slot);
            }
            return MC_ERR_BADDATA;
        }
        Mem_cpy(gpMCWriteImage, gpMCReadImage, MC_BUFFER_SIZE);
        gpMCWriteImage->uFlags |= MC_SAVE_OPTIONS;
        gpMCWriteImage->uFlags |= MC_SAVE_RECORDS;
        Mem_cpy(&gpMCWriteImage->options, &gSession.options, sizeof(GAME_OPTIONS_t));
        Mem_cpy(&gpMCWriteImage->records, gSession.aCourseRecord, sizeof(GAME_RECORDS_t));
        gpMCWriteImage->trailer.aMagic[0] = '@';
        gpMCWriteImage->trailer.aMagic[1] = 'B';
        gpMCWriteImage->trailer.aMagic[2] = MC_SAVE_VERSION;
        gpMCWriteImage->trailer.uChecksum =
            MC_ComputeSaveGameCheckSum(gpMCWriteImage, &gpMCWriteImage->trailer);
        return_value = MC_SaveFile(port, slot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE, MC_BACKUP_NAME);
        if (return_value != 0) return return_value;
    }
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return 0;
}

// Loads replay spArgs->nIndex of the save on the card into gReplayData.
s32 MC_LoadReplay(MC_ArgsLoadT* spArgs) {
    s32 mountCode;
    s32 return_value;
    s32 port;
    s32 slot;
    s32 replayID;

    slot = spArgs->nSlot;
    port = spArgs->nPort;
    replayID = spArgs->nIndex;
    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    return_value = MC_CheckCardReady(port, slot);
    if (return_value != 0) return return_value;
    return_value = MC_GotoDirectory(port, slot, MC_DIR_NAME);
    if (return_value != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return return_value;
    }
    return_value = MC_LoadFile(port, slot, MC_FILE_NAME, gpMCReplayReadImage, MC_BUFFER_SIZE);
    if (return_value == 0) {
        if (!MC_SaveGameIsValid(gpMCReplayReadImage, &gpMCReplayReadImage->trailer)) {
            return_value = MC_ERR_BADDATA;
        } else if (gpMCReplayReadImage->uFlags & MC_SAVE_REPLAY(replayID)) {
            Mem_cpy(&gReplayData, &gpMCReplayReadImage->aReplay[replayID], sizeof(REPLAY_MOMENT_t));
            return_value = 0;
        } else {
            return_value = MC_ERR_NOREPLAY;
        }
    }
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return return_value;
}

// Saves gReplayData as replay spArgs->nIndex of the save on the card. With no save on the card, one is made
// first, with the options and the records.
s32 MC_SaveReplay(MC_ArgsSaveT* spArgs) {
    s32 mountCode;
    s32 return_value;
    u8 firstSave;
    s32 port;
    s32 slot;
    s32 replayID;
    int i;
    u8 bFoundFree;

    slot = spArgs->nSlot;
    port = spArgs->nPort;
    replayID = spArgs->nIndex;
    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    return_value = MC_CheckCardReady(port, slot);
    if (return_value != 0) return return_value;
    firstSave = 0;
    if (MC_GotoDirectory(port, slot, MC_DIR_NAME) != 0) {
        firstSave = 1;
        if (gMCCards[port][slot].nFreeBlocks < MC_BlocksNeededForSave(port, slot, 0, MC_FILETYPE_OPTIONS)) {
            return MC_ERR_INSSPACE;
        }
        return_value = MC_SaveOptions(spArgs);
        if (return_value != 0) return return_value;
    }
    if (MC_LoadFile(port, slot, MC_FILE_NAME, gpMCReplayReadImage, MC_BUFFER_SIZE) != 0) {
        gpMCReplayReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    if (!MC_SaveGameIsValid(gpMCReplayReadImage, &gpMCReplayReadImage->trailer)) {
        gpMCReplayReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    Mem_cpy(gpMCReplayWriteImage, gpMCReplayReadImage, MC_BUFFER_SIZE);
    if (replayID == MC_FIRST_FREE_REPLAY) {
        i = 0;
        bFoundFree = 0;
        while (i < NUM_SAVE_REPLAYS && !bFoundFree) {
            if (!(gpMCReplayWriteImage->uFlags & MC_SAVE_REPLAY(i))) {
                bFoundFree = 1;
            } else {
                i++;
            }
        }
        if (i == NUM_SAVE_REPLAYS) return MC_ERR_REPLAYSFULL;
        replayID = i;
    }
    Mem_cpy(&gpMCReplayWriteImage->aReplay[replayID], &gReplayData, sizeof(REPLAY_MOMENT_t));
    gpMCReplayWriteImage->uFlags |= MC_SAVE_REPLAY(replayID);
    gpMCReplayWriteImage->trailer.aMagic[0] = '@';
    gpMCReplayWriteImage->trailer.aMagic[1] = 'B';
    gpMCReplayWriteImage->trailer.aMagic[2] = MC_SAVE_VERSION;
    gpMCReplayWriteImage->trailer.uChecksum =
        MC_ComputeSaveGameCheckSum(gpMCReplayWriteImage, &gpMCReplayWriteImage->trailer);
    if (firstSave) {
        return_value = MC_SaveFile(port, slot, MC_FILE_NAME, gpMCReplayWriteImage, MC_BUFFER_SIZE, NULL);
    } else {
        return_value = MC_SaveFile(port, slot, MC_FILE_NAME, gpMCReplayWriteImage, MC_BUFFER_SIZE,
                                   MC_BACKUP_NAME);
    }
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return return_value;
}

// Saves gReplayData over replay replayID of the save on the card, which must have a save.
s32 MC_ReplaceReplay(s32 port, s32 slot, s32 replayID) {
    s32 mountCode;
    s32 return_value;
    int i;
    u8 bFoundFree;

    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    return_value = MC_CheckCardReady(port, slot);
    if (return_value != 0) return return_value;
    if (MC_GotoDirectory(port, slot, MC_DIR_NAME) != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return MC_ERR_NOREPLAY;
    }
    if (MC_LoadFile(port, slot, MC_FILE_NAME, gpMCReplayReadImage, MC_BUFFER_SIZE) != 0) {
        gpMCReplayReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    if (!MC_SaveGameIsValid(gpMCReplayReadImage, &gpMCReplayReadImage->trailer)) {
        gpMCReplayReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    Mem_cpy(gpMCReplayWriteImage, gpMCReplayReadImage, MC_BUFFER_SIZE);
    gpMCReplayWriteImage->uFlags &= ~MC_SAVE_REPLAY(replayID);
    if (replayID == MC_FIRST_FREE_REPLAY) {
        i = 0;
        bFoundFree = 0;
        while (i < NUM_SAVE_REPLAYS && !bFoundFree) {
            if (!(gpMCReplayReadImage->uFlags & MC_SAVE_REPLAY(i))) {
                bFoundFree = 1;
            } else {
                i++;
            }
        }
        if (i == NUM_SAVE_REPLAYS) return MC_ERR_REPLAYSFULL;
        replayID = i;
    }
    Mem_cpy(&gpMCReplayWriteImage->aReplay[replayID], &gReplayData, sizeof(REPLAY_MOMENT_t));
    gpMCReplayWriteImage->uFlags |= MC_SAVE_REPLAY(replayID);
    gpMCReplayWriteImage->trailer.aMagic[0] = '@';
    gpMCReplayWriteImage->trailer.aMagic[1] = 'B';
    gpMCReplayWriteImage->trailer.aMagic[2] = MC_SAVE_VERSION;
    gpMCReplayWriteImage->trailer.uChecksum =
        MC_ComputeSaveGameCheckSum(gpMCReplayWriteImage, &gpMCReplayWriteImage->trailer);
    return_value = MC_SaveFile(port, slot, MC_FILE_NAME, gpMCReplayWriteImage, MC_BUFFER_SIZE,
                               MC_BACKUP_NAME);
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return return_value;
}

// Notes in the card's aReplayUsed which replays the save on it holds: none when it can't be read.
static void MC_RefreshMCReplayInfo(s32 port, s32 slot) {
    GolfMemCard_t* memCardInfo;
    s32 mountCode;
    int replayID;

    memCardInfo = MC_pGetMC(port, slot);
    BitArray_ClearArray(memCardInfo->aReplayUsed, sizeof(memCardInfo->aReplayUsed));
    if (port >= MC_NUM_PORTS || slot >= MC_NUM_SLOTS) return;
    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return;
    if (MC_CheckCardReady(port, slot) != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return;
    }
    if (MC_GotoDirectory(port, slot, MC_DIR_NAME) != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return;
    }
    if (MC_LoadFile(port, slot, MC_FILE_NAME, gpMCReplayReadImage, MC_BUFFER_SIZE) != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return;
    }
    if (!MC_SaveGameIsValid(gpMCReplayReadImage, &gpMCReplayReadImage->trailer)) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return;
    }
    for (replayID = 0; replayID < NUM_SAVE_REPLAYS; replayID++) {
        if (gpMCReplayReadImage->uFlags & MC_SAVE_REPLAY(replayID)) {
            BitArray_SetBit(memCardInfo->aReplayUsed, replayID);
        }
    }
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
}

// How many replays the save on the card holds: 0 when there is none or it can't be read.
s32 MC_GetNumReplay(MC_ArgsNumFilesOnCardT* spArgs) {
    GolfMemCard_t* memCardInfo;
    s32 port;
    s32 slot;
    int replayID;
    s32 numReplays = 0;

    slot = spArgs->nSlot;
    port = spArgs->nPort;
    memCardInfo = MC_pGetMC(port, slot);
    MC_RefreshMCReplayInfo(port, slot);
    for (replayID = 0; replayID < NUM_SAVE_REPLAYS; replayID++) {
        if (BitArray_TestBit(memCardInfo->aReplayUsed, replayID)) {
            numReplays++;
        }
    }
    return numReplays;
}

// Deletes the save file from the card; having none there counts as done.
s32 MC_DeleteSaveGame(s32 port, s32 slot) {
    s32 mountCode;
    s32 errCode;

    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    errCode = MC_CheckCardReady(port, slot);
    if (errCode != 0) return errCode;
    errCode = MC_DeleteDirectory(port, slot, MC_DIR_NAME);
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return errCode;
}

// The number of the save's profile with this name, upper and lower case alike, or MC_ERR_NOUSER.
static s32 MC_FindUserInSaveGame(s32 port, s32 slot, const char* name, MC_SAVEFILE_t* saveGame) {
    int i;
    int bFound;

    if (name == NULL) return MC_ERR_NOUSER;
    i = 0;
    bFound = 0;
    while (i < NUM_SAVE_PROFILES && !bFound) {
        if ((saveGame->uFlags & MC_SAVE_PROFILE(i)) && stricmp(saveGame->aProfile[i].szName, name) == 0) {
            bFound = 1;
        }
        if (!bFound) {
            i++;
        }
    }
    if (!bFound) return MC_ERR_NOUSER;
    return i;
}

// Where a profile with this name goes in the save: over the one of the same name, else the first free place.
static s32 MC_GetNextUserIndexInSaveGame(s32 port, s32 slot, const char* name, MC_SAVEFILE_t* saveGame) {
    s32 nProfile;
    int i;

    nProfile = MC_FindUserInSaveGame(port, slot, name, saveGame);
    if (nProfile >= 0) return nProfile;
    for (i = 0; i < NUM_SAVE_PROFILES; i++) {
        if (!(saveGame->uFlags & MC_SAVE_PROFILE(i))) return i;
    }
    return MC_ERR_USERSFULL;
}

// Loads the save's profile named spArgs->szName into profile slot spArgs->nIndex, and offers the save's
// records to the game's. From a save of the old version the profile starts its Create-A-Player data
// afresh.
s32 MC_LoadUser(MC_ArgsLoadT* spArgs) {
    s32 mountCode;
    s32 errCode;
    s32 return_value;
    s32 port;
    s32 slot;
    s32 destUserMgrSlot;
    s32 savedGameFileIndex;
    char* name;

    slot = spArgs->nSlot;
    port = spArgs->nPort;
    destUserMgrSlot = spArgs->nIndex;
    name = spArgs->szName;
    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    errCode = MC_CheckCardReady(port, slot);
    if (errCode != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return errCode;
    }
    errCode = MC_GotoDirectory(port, slot, MC_DIR_NAME);
    if (errCode != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return errCode;
    }
    return_value = MC_LoadFile(port, slot, MC_FILE_NAME, gpMCUserReadImage, MC_BUFFER_SIZE);
    if (return_value == MC_ERR_BADDATA) return MC_ERR_BADDATA;
    if (return_value != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return MC_ERR_NOUSER;
    }
    if (!MC_SaveGameIsValid(gpMCUserReadImage, &gpMCUserReadImage->trailer)) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return MC_ERR_BADDATA;
    }
    Mem_cpy(gpMCUserWriteImage, gpMCUserReadImage, MC_BUFFER_SIZE);
    savedGameFileIndex = MC_FindUserInSaveGame(port, slot, name, gpMCUserWriteImage);
    if (savedGameFileIndex < 0) return savedGameFileIndex;
    if (gpMCUserWriteImage->uFlags & MC_SAVE_RECORDS) {
        MC_MergeRecords(&gpMCUserWriteImage->records);
    }
    Mem_cpy(&gpSaveData[destUserMgrSlot], &gpMCUserWriteImage->aProfile[savedGameFileIndex],
            sizeof(SaveProfile));
    if (gpMCUserReadImage->trailer.aMagic[2] != MC_SAVE_VERSION) {
        FE_CrAP_InitCrAPInfo(&gpSaveData[destUserMgrSlot]);
        gpSaveData[destUserMgrSlot].createdGolfer.modelID = CREATED_GOLFER_MODEL_MALE;
    }
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return return_value;
}

// Saves profile slot spArgs->nIndex, over the save's profile of the same name or in a free place, with the
// options and the records, and notes it as the profile to load at the next boot. With no save on the card,
// one is made first.
s32 MC_SaveUser(MC_ArgsSaveT* spArgs) {
    s32 nSaveUser;
    s32 mountCode;
    u8 firstSave;
    s32 port;
    s32 slot;
    s32 return_value;

    slot = spArgs->nSlot;
    port = spArgs->nPort;
    nSaveUser = spArgs->nIndex;
    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    return_value = MC_CheckCardReady(port, slot);
    if (return_value != 0) return return_value;
    firstSave = 0;
    if (MC_GotoDirectory(port, slot, MC_DIR_NAME) != 0) {
        firstSave = 1;
        if (gMCCards[port][slot].nFreeBlocks < MC_BlocksNeededForSave(port, slot, 0, MC_FILETYPE_OPTIONS)) {
            return MC_ERR_INSSPACE;
        }
        return_value = MC_SaveOptions(spArgs);
        if (return_value != 0) return return_value;
    }
    if (MC_LoadFile(port, slot, MC_FILE_NAME, gpMCReadImage, MC_BUFFER_SIZE) != 0) {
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
    Mem_cpy(&gpMCWriteImage->records, gSession.aCourseRecord, sizeof(GAME_RECORDS_t));
    return_value = MC_GetNextUserIndexInSaveGame(port, slot, gpSaveData[nSaveUser].szName, gpMCWriteImage);
    if (return_value < 0) return return_value;
    gpMCWriteImage->uFlags |= MC_SAVE_PROFILE(return_value);
    Mem_cpy(&gpMCWriteImage->aProfile[return_value], &gpSaveData[nSaveUser], sizeof(SaveProfile));
    gpMCWriteImage->nLastSavedProfile = return_value;
    gpMCWriteImage->uFlags |= MC_SAVE_LAST_PROFILE;
    gpMCWriteImage->trailer.aMagic[0] = '@';
    gpMCWriteImage->trailer.aMagic[1] = 'B';
    gpMCWriteImage->trailer.aMagic[2] = MC_SAVE_VERSION;
    gpMCWriteImage->trailer.uChecksum = MC_ComputeSaveGameCheckSum(gpMCWriteImage, &gpMCWriteImage->trailer);
    if (firstSave) {
        return_value = MC_SaveFile(port, slot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE, NULL);
    } else {
        return_value = MC_SaveFile(port, slot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE, MC_BACKUP_NAME);
    }
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return return_value;
}

// Saves profile slot nSaveUser over the save's profile with this name, with the options and the records, and
// notes it as the profile to load at the next boot. The card must have a save with that profile.
s32 MC_ReplaceUser(s32 port, s32 slot, const char* name, s32 nSaveUser) {
    s32 mountCode;
    s32 return_value;
    s32 savedGameFileIndex;

    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    return_value = MC_CheckCardReady(port, slot);
    if (return_value != 0) return return_value;
    if (MC_GotoDirectory(port, slot, MC_DIR_NAME) != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return MC_ERR_NOUSER;
    }
    if (MC_LoadFile(port, slot, MC_FILE_NAME, gpMCReadImage, MC_BUFFER_SIZE) != 0) {
        gpMCReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    if (!MC_SaveGameIsValid(gpMCReadImage, &gpMCReadImage->trailer)) {
        gpMCReadImage->uFlags = 0;
        return MC_ERR_BADDATA;
    }
    Mem_cpy(gpMCWriteImage, gpMCReadImage, MC_BUFFER_SIZE);
    savedGameFileIndex = MC_FindUserInSaveGame(port, slot, name, gpMCWriteImage);
    if (savedGameFileIndex < 0) return savedGameFileIndex;
    gpMCUserWriteImage->uFlags &= ~MC_SAVE_PROFILE(savedGameFileIndex);
    gpMCUserWriteImage->uFlags |= MC_SAVE_PROFILE(savedGameFileIndex);
    Mem_cpy(&gpMCUserWriteImage->aProfile[savedGameFileIndex], &gpSaveData[nSaveUser], sizeof(SaveProfile));
    gpMCWriteImage->nLastSavedProfile = savedGameFileIndex;
    gpMCWriteImage->uFlags |= MC_SAVE_LAST_PROFILE;
    gpMCWriteImage->uFlags |= MC_SAVE_OPTIONS;
    gpMCWriteImage->uFlags |= MC_SAVE_RECORDS;
    Mem_cpy(&gpMCWriteImage->options, &gSession.options, sizeof(GAME_OPTIONS_t));
    Mem_cpy(&gpMCWriteImage->records, gSession.aCourseRecord, sizeof(GAME_RECORDS_t));
    gpMCWriteImage->trailer.aMagic[0] = '@';
    gpMCWriteImage->trailer.aMagic[1] = 'B';
    gpMCWriteImage->trailer.aMagic[2] = MC_SAVE_VERSION;
    gpMCWriteImage->trailer.uChecksum = MC_ComputeSaveGameCheckSum(gpMCWriteImage, &gpMCWriteImage->trailer);
    return_value = MC_SaveFile(port, slot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE, MC_BACKUP_NAME);
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return return_value;
}

// Loads the profile saved last on the card into profile slot userID, and offers the save's records to the
// game's. From a save of the old version the profile starts its Create-A-Player data afresh.
static s32 MC_LoadLastUser(s32 port, s32 slot, s32 userID) {
    s32 mountCode;
    s32 return_value;

    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    return_value = MC_CheckCardReady(port, slot);
    if (return_value != 0) return return_value;
    return_value = MC_GotoDirectory(port, slot, MC_DIR_NAME);
    if (return_value == 0) {
        return_value = MC_LoadFile(port, slot, MC_FILE_NAME, gpMCReadImage, MC_BUFFER_SIZE);
        if (return_value != 0) {
            return (return_value == MC_ERR_BADDATA) ? MC_ERR_BADDATA : MC_ERR_NOUSER;
        }
        if (!MC_SaveGameIsValid(gpMCReadImage, &gpMCReadImage->trailer)) return MC_ERR_BADDATA;
        Mem_cpy(gpMCWriteImage, gpMCReadImage, MC_BUFFER_SIZE);
        if (!(gpMCWriteImage->uFlags & MC_SAVE_LAST_PROFILE)) return MC_ERR_NOUSER;
        if (!(gpMCWriteImage->uFlags & MC_SAVE_PROFILE(gpMCWriteImage->nLastSavedProfile))) {
            return MC_ERR_NOUSER;
        }
        if (gpMCWriteImage->uFlags & MC_SAVE_RECORDS) {
            MC_MergeRecords(&gpMCWriteImage->records);
        }
        Mem_cpy(&gpSaveData[userID], &gpMCWriteImage->aProfile[gpMCWriteImage->nLastSavedProfile],
                sizeof(SaveProfile));
        if (gpMCUserReadImage->trailer.aMagic[2] != MC_SAVE_VERSION) {
            FE_CrAP_InitCrAPInfo(&gpSaveData[userID]);
            gpSaveData[userID].createdGolfer.modelID = CREATED_GOLFER_MODEL_MALE;
        }
    }
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return return_value;
}

// Copies the name of the save's profile number userID into username: 0, or an MCError with the name empty.
// For a port or slot that does not exist username is left as it was.
s32 MC_GetUser(s32 port, s32 slot, s32 userID, char* username) {
    s32 mountCode;
    s32 return_value;

    if (port >= MC_NUM_PORTS || slot >= MC_NUM_SLOTS) return MC_ERR_NOUSER;
    username[0] = 0;
    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    return_value = MC_CheckCardReady(port, slot);
    if (return_value != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return return_value;
    }
    return_value = MC_GotoDirectory(port, slot, MC_DIR_NAME);
    if (return_value != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return return_value;
    }
    return_value = MC_LoadFile(port, slot, MC_FILE_NAME, gpMCUserReadImage, MC_BUFFER_SIZE);
    if (return_value != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return return_value;
    }
    if (!MC_SaveGameIsValid(gpMCUserReadImage, &gpMCUserReadImage->trailer)) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return MC_ERR_BADDATA;
    }
    Mem_cpy(gpMCUserWriteImage, gpMCUserReadImage, MC_BUFFER_SIZE);
    if (gpMCUserWriteImage->uFlags & MC_SAVE_PROFILE(userID)) {
        strncpy(username, gpMCUserWriteImage->aProfile[userID].szName, MC_USER_NAME_SIZE);
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return 0;
    }
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return MC_ERR_NOUSER;
}

// Whether the card holds the save file, which always has the options in it.
static s32 MC_GetNumOptions(MC_ArgsNumFilesOnCardT* spArgs) {
    return MC_SaveGameExists(spArgs->nPort, spArgs->nSlot) == 0;
}

// Notes in the card's aNameUsed and aszName which profiles the save on it holds: none when it can't be read.
static void MC_RefreshMCUserInfo(s32 port, s32 slot) {
    GolfMemCard_t* memCardInfo;
    s32 mountCode;
    int userID;

    memCardInfo = MC_pGetMC(port, slot);
    BitArray_ClearArray(memCardInfo->aNameUsed, NUM_SAVE_PROFILES);
    memCardInfo->aszName[0][0] = 0;
    memCardInfo->aszName[1][0] = 0;
    memCardInfo->aszName[2][0] = 0;
    memCardInfo->aszName[3][0] = 0;
    if (port >= MC_NUM_PORTS || slot >= MC_NUM_SLOTS) return;
    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return;
    if (MC_CheckCardReady(port, slot) != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return;
    }
    if (MC_GotoDirectory(port, slot, MC_DIR_NAME) != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return;
    }
    if (MC_LoadFile(port, slot, MC_FILE_NAME, gpMCUserReadImage, MC_BUFFER_SIZE) != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return;
    }
    if (!MC_SaveGameIsValid(gpMCUserReadImage, &gpMCUserReadImage->trailer)) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return;
    }
    Mem_cpy(gpMCUserWriteImage, gpMCUserReadImage, MC_BUFFER_SIZE);
    for (userID = 0; userID < NUM_SAVE_PROFILES; userID++) {
        if (gpMCUserWriteImage->uFlags & MC_SAVE_PROFILE(userID)) {
            BitArray_SetBit(memCardInfo->aNameUsed, userID);
            strncpy(memCardInfo->aszName[userID], gpMCUserWriteImage->aProfile[userID].szName,
                    MC_USER_NAME_SIZE);
        }
    }
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
}

// How many profiles the save on the card holds: 0 when there is none or it can't be read.
s32 MC_GetNumUser(MC_ArgsNumFilesOnCardT* spArgs) {
    GolfMemCard_t* memCardInfo;
    s32 port;
    s32 slot;
    int userID;
    s32 numUsersFound = 0;

    slot = spArgs->nSlot;
    port = spArgs->nPort;
    memCardInfo = MC_pGetMC(port, slot);
    MC_RefreshMCUserInfo(port, slot);
    for (userID = 0; userID < NUM_SAVE_PROFILES; userID++) {
        if (BitArray_TestBit(memCardInfo->aNameUsed, userID)) {
            numUsersFound++;
        }
    }
    return numUsersFound;
}

static void MC_OpenONCE_Empty(void) {
}

// ---- reading the 'eagm' text: lines end in '\r\n', the text ends in 0xFF (-1 as a char) ----

// The length of the line from dataPtr on.
static s32 MC_StringLength(const char* dataPtr) {
    s32 i = 0;
    while (*dataPtr != '\r' && *dataPtr != -1) {
        i++;
        dataPtr++;
    }
    return i;
}

// Skips white space; NULL at the end of the text.
static char* MC_SkipLeadingSpaces(char* dataPtr) {
    while (*dataPtr != -1 && isspace(*dataPtr)) {
        dataPtr++;
    }
    if (*dataPtr == -1) {
        return NULL;
    }
    return dataPtr;
}

// The start of the next line that is not blank, past its leading white space; NULL at the end of the text or
// at the line "END_OF_FILE".
static char* MC_SkipToNextLine(char* dataPtr) {
    char* ptr;

    while (*dataPtr != '\n' && *dataPtr != -1) {
        dataPtr++;
    }
    if (*dataPtr == -1) {
        return NULL;
    }
    ptr = MC_SkipLeadingSpaces(dataPtr);
    if (strncmp("END_OF_FILE", ptr, strlen("END_OF_FILE")) != 0) {
        return ptr;
    }
    return NULL;
}

// How many lines follow the one at inputData before the next title, a line that starts with a quote.
static s32 MC_CountSlusNumbers(char* inputData) {
    char* dataPtr;
    s32 count = 0;
    u8 foundTitle;

    dataPtr = MC_SkipToNextLine(inputData);
    foundTitle = 0;
    while (!foundTitle && dataPtr != NULL) {
        if (*dataPtr != '"') {
            count++;
            dataPtr = MC_SkipToNextLine(dataPtr);
        } else {
            foundTitle = 1;
        }
    }
    return count;
}

// How many titles, lines that start with a quote, there are from inputData on.
static s32 MC_CountTitles(char* inputData) {
    char* dataPtr = inputData;
    s32 count = 0;
    while (dataPtr != NULL) {
        if (*dataPtr == '"') {
            count++;
        }
        dataPtr = MC_SkipToNextLine(dataPtr);
    }
    return count;
}

// Frees the list of EA's games.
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

// Trims string in place: takes off the white space at both ends, a final 0xFF, and every quote.
static void MC_CleanGameString(char* string) {
    char tempStr[MC_EA_TITLE_NAME_SIZE];
    s32 len;
    char* ptr;
    char* endPtr;
    s32 i;

    len = strlen(string);
    ptr = string;
    while (isspace(*ptr)) {
        ptr++;
    }
    endPtr = &string[len - 1];
    if (*endPtr == -1) {
        endPtr--;
    }
    while (isspace(*endPtr)) {
        endPtr--;
    }
    i = 0;
    for (; *ptr != 0 && ptr != endPtr + 1 && *ptr != -1; ptr++) {
        if (*ptr != '"') {
            tempStr[i++] = *ptr;
        }
    }
    tempStr[i] = 0;
    strcpy(string, tempStr);
}

// The 'eagm' handler: builds the list of EA's games from the object's text, unless there is one already, then
// frees the object. In the text a quoted line with each game's title is followed by its game codes, one a
// line.
void MC_LoadEAGameListfromStream(TStreamData* pStreamData) {
    char* dataPtr;
    int i;
    int j;
    s32 len;

    if (gpMCEATitles != NULL) {
        Circular_MemFreeFunc(pStreamData);
        return;
    }
    dataPtr = (char*)pStreamData->pData;
    gMCNumEATitles = MC_CountTitles(dataPtr);
    if (gMCNumEATitles == 0) {
        Circular_MemFreeFunc(pStreamData);
        return;
    }
    gpMCEATitles = Circular_MemAllocFunc(gMCNumEATitles * sizeof(MC_EATITLEINFO_t), MEMTYPE_LOW,
                                         0x10, "MC.c", 3336);
    for (i = 0; i < gMCNumEATitles; i++) {
        gpMCEATitles[i].nNumSlusNumbers = MC_CountSlusNumbers(dataPtr);
        gpMCEATitles[i].pSlusNumbers = Circular_MemAllocFunc(
            gpMCEATitles[i].nNumSlusNumbers * sizeof(MC_SLUSSTRING_t), MEMTYPE_LOW, 0x10, "MC.c", 3349);
        for (j = 0; j < gpMCEATitles[i].nNumSlusNumbers + 1; j++) {
            dataPtr = MC_SkipToNextLine(dataPtr);
        }
    }
    dataPtr = (char*)pStreamData->pData;
    for (i = 0; i < gMCNumEATitles; i++) {
        gpMCEATitles[i].bFound = 0;
        len = MC_StringLength(dataPtr);
        strncpy(gpMCEATitles[i].szName, dataPtr, len);
        gpMCEATitles[i].szName[len] = 0;
        MC_CleanGameString(gpMCEATitles[i].szName);
        dataPtr = MC_SkipToNextLine(dataPtr);
        for (j = 0; j < gpMCEATitles[i].nNumSlusNumbers; j++) {
            len = MC_StringLength(dataPtr);
            strncpy(gpMCEATitles[i].pSlusNumbers[j].szCode, dataPtr, len);
            gpMCEATitles[i].pSlusNumbers[j].szCode[len] = 0;
            MC_CleanGameString(gpMCEATitles[i].pSlusNumbers[j].szCode);
            dataPtr = MC_SkipToNextLine(dataPtr);
        }
    }
    Circular_MemFreeFunc(pStreamData);
}

// Marks the first of EA's games that has a code slusStr starts with as having a save on the card.
void MC_RecordEATitleByName(const char* slusStr) {
    int i;
    int j;

    for (i = 0; i < gMCNumEATitles; i++) {
        for (j = 0; j < gpMCEATitles[i].nNumSlusNumbers; j++) {
            if (strncmp(gpMCEATitles[i].pSlusNumbers[j].szCode, slusStr,
                        strlen(gpMCEATitles[i].pSlusNumbers[j].szCode)) == 0) {
                gpMCEATitles[i].bFound = 1;
                BitArray_SetBit(gMCUnreadEATitlesFound, i);
                return;
            }
        }
    }
}

// How many of EA's games are marked as having a save.
s32 MC_TalleyEATitlesFound(void) {
    s32 count = 0;
    MC_EATITLEINFO_t* pEntry = gpMCEATitles;
    int i;

    for (i = 0; i < gMCNumEATitles; i++) {
        if (pEntry->bFound) {
            count++;
        }
        pEntry++;
    }
    return count;
}

// At boot: builds the checksum table, starts the CARD library, and clears the cards' format errors and the
// bits of the EA games found. There are no save file images yet, so their pointers stay NULL.
void MC_OpenONCE(void) {
    int port;
    int slot;

    MC_OpenONCE_Empty();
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
    for (port = 0; port < MC_NUM_PORTS; port++) {
        for (slot = 0; slot < MC_NUM_PORTS; slot++) {
            gMCCards[port][slot].bFormatIOError = 0;
        }
    }
    BitArray_ClearArray(gMCUnreadEATitlesFound, sizeof(gMCUnreadEATitlesFound) * 8);
}

// Formats the card, even one that mounts as broken or with the wrong encoding.
s32 MC_FormatCard(s32 port, s32 slot) {
    s32 mountCode;
    s32 return_value;

    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED && mountCode != MC_ERR_ENCODING &&
        mountCode != MC_ERR_BROKEN) {
        return mountCode;
    }
    return_value = MC_FormatCard_Gc(port, slot);
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return return_value;
}

// Called like MC_TW2003SaveGameExists, but looks for nothing: always MC_ERR_NOFILE.
s32 MC_OldSaveGameExists_ReturnNoFile(s32 port, s32 slot) {
    return MC_ERR_NOFILE;
}

// Whether the card holds a save of the game of the year before, TW2003 (0), or why not.
s32 MC_TW2003SaveGameExists(s32 port, s32 slot) {
    s32 mountCode;
    s32 errCode;

    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    errCode = MC_CheckCardReady(port, slot);
    if (errCode != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return errCode;
    }
    errCode = MC_TW2003SaveGameExists_Gc(port, slot);
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return errCode;
}

// Whether the card holds this game's save file (0), or why not.
static s32 MC_SaveGameExists(s32 port, s32 slot) {
    s32 mountCode;
    s32 errCode;

    mountCode = MC_MountCard(port, slot);
    if (mountCode != 0 && mountCode != MC_ERR_MOUNTED) return mountCode;
    errCode = MC_CheckCardReady(port, slot);
    if (errCode != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return errCode;
    }
    errCode = MC_GotoDirectory(port, slot, MC_DIR_NAME);
    if (errCode != 0) {
        if (mountCode == 0) {
            MC_UnmountCard(port, slot);
        }
        return errCode;
    }
    errCode = MC_FileExists(port, slot, MC_FILE_NAME);
    if (mountCode == 0) {
        MC_UnmountCard(port, slot);
    }
    return errCode;
}

// Whether the data from pData up to info is a good save: it has the mark, of this version or the old one,
// and the right checksum.
u8 MC_SaveGameIsValid(void* pData, MC_CHECKSUM_INFO_t* info) {
    u32 cs;

    if (info->aMagic[0] != '@' || info->aMagic[1] != 'B'
        || (info->aMagic[2] != MC_SAVE_VERSION_OLD && info->aMagic[2] != MC_SAVE_VERSION)) {
        return 0;
    }
    cs = MC_ComputeSaveGameCheckSum(pData, info);
    if (cs != info->uChecksum) {
        return 0;
    }
    return 1;
}

// The checksum of the save from pData up to sg's uChecksum, the mark included. uChecksum is set to 0 while it
// runs and put back after, though the sum stops short of it.
static u32 MC_ComputeSaveGameCheckSum(void* pData, MC_CHECKSUM_INFO_t* sg) {
    u32 i;
    u8* ptr = pData;
    u32 len = (u8*)&sg->uChecksum - ptr;
    u32 crc = 0xFFFFFFFF;
    u32 backupChecksum = sg->uChecksum;

    sg->uChecksum = 0;
    for (i = 0; i < len; i++) {
        crc = (crc >> 8) ^ gMCCRCTable[(crc ^ *ptr++) & 0xFF];
    }
    sg->uChecksum = backupChecksum;
    return crc ^ 0xFFFFFFFF;
}

// Builds the checksum's table. It shifts right but takes the CRC-32 polynomial in the form meant for
// shifting left, so the sums are not the standard CRC-32's; the game only checks its own with them.
static void MC_FillCRCTable(void) {
    u32 num;
    u32 crc;
    int i;

    for (num = 0; num < MC_CRC_TABLE_SIZE; num++) {
        crc = num;
        for (i = 0; i < 8; i++) {
            if (crc & 1) {
                crc = (crc >> 1) ^ MC_CRC_POLYNOMIAL;
            } else {
                crc >>= 1;
            }
        }
        gMCCRCTable[num] = crc;
    }
}

u8 MC_EASaveExists(s32 id) {
    return gpMCEATitles[id].bFound;
}

char* MC_GetEASaveName(s32 id) {
    return gpMCEATitles[id].szName;
}

s32 MC_GetNumEATitles(void) {
    return gMCNumEATitles;
}

// MC_ACTION_DATA_CORRUPT for the three kinds of save in the save file, all the same test: whether the save
// file on the card is bad data (MC_CheckSaveGame_WithRestore mounts the card and checks the file and its
// backup).
static s32 MC_IsOptionsDataCorrupt(MC_ArgsDataCorruptT* spArgs) {
    return MC_CheckSaveGame_WithRestore(spArgs->nPort, spArgs->nSlot) == MC_ERR_BADDATA;
}

static s32 MC_IsReplayDataCorrupt(MC_ArgsDataCorruptT* spArgs) {
    return MC_CheckSaveGame_WithRestore(spArgs->nPort, spArgs->nSlot) == MC_ERR_BADDATA;
}

static s32 MC_IsUserDataCorrupt(MC_ArgsDataCorruptT* spArgs) {
    return MC_CheckSaveGame_WithRestore(spArgs->nPort, spArgs->nSlot) == MC_ERR_BADDATA;
}

// MC_ACTION_MEMORY_REQUIRED for the same three: the blocks that kind of save still needs on the card.
static s32 MC_MemoryRequiredForOptions(MC_ArgsMemoryRequiredT* spArgs) {
    return MC_BlocksNeededForSave(spArgs->nPort, spArgs->nSlot, 0, MC_FILETYPE_OPTIONS);
}

static s32 MC_MemoryRequiredForUser(MC_ArgsMemoryRequiredT* spArgs) {
    return MC_BlocksNeededForSave(spArgs->nPort, spArgs->nSlot, 0, MC_FILETYPE_USER);
}

static s32 MC_MemoryRequiredForReplay(MC_ArgsMemoryRequiredT* spArgs) {
    return MC_BlocksNeededForSave(spArgs->nPort, spArgs->nSlot, 0, MC_FILETYPE_REPLAY);
}

void MC_ConvertWideCharToChar(const u16* wCharStrIn, char* charStrOut, s32 nChars) {
    while (*wCharStrIn != 0 && nChars > 1) {
        if (*wCharStrIn > 0xFF) {
            *charStrOut = MC_REPLACEMENT_CHAR;
        } else {
            *charStrOut = *wCharStrIn;
        }
        wCharStrIn++;
        charStrOut++;
        nChars--;
    }
    *charStrOut = 0;
}

void MC_ConvertCharToWideChar(const char* charStrIn, u16* wCharStrOut, s32 nChars) {
    while (*charStrIn != 0 && nChars > 1) {
        *wCharStrOut = *charStrIn;
        charStrIn++;
        nChars--;
        wCharStrOut++;
    }
    *wCharStrOut = 0;
}

s32 MC_LastSavedUserFileIndex(void) {
    return gMCLastSavedProfile;
}
