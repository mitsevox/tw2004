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

static u32 MC_ComputeSaveGameCheckSum(void* pData, MC_CHECKSUM_INFO_t* pTrailer);
static s32 MC_LoadLastUser(s32 nPort, s32 nSlot, s32 nProfile);
static s32 fn_800A2248(s32 nPort, s32 nSlot);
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
u32 gMCCRCTable[256];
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
            gFEState.aLoaded[0] = 1;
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

// Save profile nProfile (gpSaveData) over the saved profile named szName, with the options and the
// records; the save then remembers it as the last one saved (nLastSavedProfile).
s32 MC_ReplaceUser(s32 nPort, s32 nSlot, const char* szName, s32 nProfile) {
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
        return MC_ERR_NOUSER;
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
    Mem_cpy(&gpMCWriteImage->records, gSession.aCourseRecord, sizeof(GAME_RECORDS_t));
    gpMCWriteImage->trailer.aMagic[0] = '@';
    gpMCWriteImage->trailer.aMagic[1] = 'B';
    gpMCWriteImage->trailer.aMagic[2] = MC_SAVE_VERSION;
    gpMCWriteImage->trailer.uChecksum = MC_ComputeSaveGameCheckSum(gpMCWriteImage, &gpMCWriteImage->trailer);
    nResult = MC_SaveFile(nPort, nSlot, MC_FILE_NAME, gpMCWriteImage, MC_BUFFER_SIZE, MC_BACKUP_NAME);
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

// Load the save on the card and take the profile it was last saved from (nLastSavedProfile) into
// profile nProfile, and the save's records into the game. A save marked "@BD" (older than "@BE") gets
// its CrAP info reset and its created golfer's model set to the male one.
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
            return (nResult == MC_ERR_BADDATA) ? MC_ERR_BADDATA : MC_ERR_NOUSER;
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
        Mem_cpy(&gpSaveData[nProfile], &gpMCWriteImage->aProfile[gpMCWriteImage->nLastSavedProfile],
                sizeof(SaveProfile));
        if (gpMCUserReadImage->trailer.aMagic[2] != MC_SAVE_VERSION) {
            FE_CrAP_InitCrAPInfo(&gpSaveData[nProfile]);
            gpSaveData[nProfile].createdGolfer.modelID = CREATED_GOLFER_MODEL_MALE;
        }
    }
    if (nMount == 0) {
        MC_UnmountCard(nPort, nSlot);
    }
    return nResult;
}

// The name of profile nProfile in the save on the card, into szName ("" and MC_ERR_NOUSER when there is
// none).
s32 MC_GetUser(s32 nPort, s32 nSlot, s32 nProfile, char* szName) {
    s32 nMount;
    s32 nResult;

    if (nPort >= MC_NUM_PORTS || nSlot >= MC_NUM_SLOTS) return MC_ERR_NOUSER;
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
    return MC_ERR_NOUSER;
}

// Whether the card holds the save file, which always has the options in it.
static s32 MC_GetNumOptions(MC_ArgsNumFilesOnCardT* spArgs) {
    return fn_800A2248(spArgs->nPort, spArgs->nSlot) == 0;
}

// Read the names of the profiles saved on the card into its GolfMemCard_t, for the menus.
static void MC_RefreshMCUserInfo(s32 nPort, s32 nSlot) {
    GolfMemCard_t* pState;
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

// How many profiles the card holds (MC_RefreshMCUserInfo reads their names).
s32 MC_GetNumUser(MC_ArgsNumFilesOnCardT* spArgs) {
    GolfMemCard_t* pState;
    s32 nPort;
    s32 nSlot;
    int i;
    s32 nCount = 0;
    nSlot = spArgs->nSlot;
    nPort = spArgs->nPort;
    pState = MC_pGetMC(nPort, nSlot);
    MC_RefreshMCUserInfo(nPort, nSlot);
    for (i = 0; i < NUM_SAVE_PROFILES; i++) {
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
u8 MC_SaveGameIsValid(void* pData, MC_CHECKSUM_INFO_t* pTrailer) {
    u32 uSum;
    if (pTrailer->aMagic[0] != '@' || pTrailer->aMagic[1] != 'B'
        || (pTrailer->aMagic[2] != MC_SAVE_VERSION_OLD && pTrailer->aMagic[2] != MC_SAVE_VERSION)) {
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
static u32 MC_ComputeSaveGameCheckSum(void* pData, MC_CHECKSUM_INFO_t* pTrailer) {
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
