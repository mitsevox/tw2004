// globals.c: the session, the state that outlives a round: its start values, the default options, the
// courses' records as they load, and each player's golfer and style (shirt, glove, ball).

#include "golfer.h"
#include "endian.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "frontend/fe.h"

#define DRIVER_MODEL_NIKE 2     // gDriverModelNames: the one Tiger Woods plays

char gDriverModelNames[7][13] = {
    "cl_bbsd", "cv_lnchr", "nike", "ping_si3", "tm_420", "tm_r580", "ts_z350",
};

GAME_GLOBALS_t gSession;

// fake match: stands in for a function the original linker stripped. The file's pool starts with
// 1.0f, before the 0.0f Session_OpenONCE uses first; its body is unknown.
static f32 globals_StrippedFn(f32 x) {
    return x + 1.0f;
}

// The 'rcrd' handler: the courses' records into the session.
static void RECORDS_LoadFromStream(TStreamData* pObject) {
    Mem_cpy(gSession.aCourseRecord, pObject->pData, pObject->uSize);
    Circular_MemFreeFunc(pObject);
}

void Session_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('rcrd', RECORDS_LoadFromStream);
}

void Session_UnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('rcrd');
}

// Sets the vibration option and passes it to every controller.
void Session_SetVibration(GAME_OPTIONS_t* options, u8 val) {
    int i;

    options->bVibration = val;
    for (i = 0; i < INPUT_NUM_PADS; i++) {
        Input_vSetVibrationStatus(i, options->bVibration);
    }
}

// The default game options: music rows 0 and 2 on, with every EA Trax track, and vibration on. The
// SESSION_DEMO_SETUP block never runs: Session_OpenONCE, the only caller, clears the flags first.
void Session_SetDefaultOptions(GAME_OPTIONS_t* options) {
    int i, j;

    options->nSfxVolume = 4;
    options->nMusicVolume = 4;
    options->nMenuOnlyLevel = 5;
    options->nUnreadLevel = 1;
    options->nCommentaryVolume = 4;
    options->bMenuOnlyOption1 = 1;
    options->bMenuOnlyOption2 = 1;
    options->bGimmes = 1;
    options->bSkipCameras = 0;
    options->nWeather = WEATHER_OPTION_CHANGING;
    options->nWind = WIND_CALM;
    options->nMenuOnlyOption = 0;
    options->nGreenSpeed = GREEN_SPEED_MEDIUM;
    options->nRough = ROUGH_LENGTH_MEDIUM;
    for (i = 0; i < OPTION_NUM_FLAGS; i++) {
        options->aOptionFlags[i] = 1;
    }
    options->bBoostEnabled = 1;
    options->bSpinEnabled = 1;
    options->bEATraxOption = 0;
    options->nEATraxOption = 1;
    for (i = 0; i < NUM_MUSIC_ROWS; i++) {
        for (j = 0; j < TRAX_NUM_TRACKS; j++) {
            options->abTrackOn[i][j] = 1;
        }
    }
    options->abRowOn[0] = 1;
    options->abRowOn[1] = 0;
    options->abRowOn[2] = 1;
    options->abRowOn[3] = 0;
    options->bPuttingGrid = 0;
    Session_SetVibration(options, 1);
    if (gSession.uFlags & SESSION_DEMO_SETUP) {
        for (i = 0; i < NUM_MUSIC_ROWS; i++) {
            for (j = 0; j < TRAX_NUM_TRACKS; j++) {
                options->abTrackOn[i][j] = 0;
            }
        }
        options->abRowOn[0] = 1;
        options->abTrackOn[0][13] = 1;
        options->abTrackOn[0][15] = 1;
        options->abTrackOn[0][17] = 1;
        options->abTrackOn[1][0] = 1;
        Session_SetVibration(options, 0);
    }
    Physics_SetGreenSpeedByType(options->nGreenSpeed);
    Physics_SetRoughLengthByType(options->nRough);
}

// A fresh session: default options, a new random seed, one player, and every slot a CPU playing Tiger
// Woods from tee set 2 in a plain style.
void Session_OpenONCE(void) {
    GAME_GLOBALS_t* pSession = &gSession;
    int i, j;

    pSession->uFlags = 0;
    pSession->nGameType = GAMESTATE_BOOT;
    pSession->bDemo = 0;
    pSession->nExitMode = EXITMODE_NORMAL;
    pSession->nSplitScreen = 0;
    pSession->bLowDetail = 0;
    pSession->bEndLoop = 0;
    pSession->bReplay = 0;
    pSession->nPaused = 0;
    pSession->uFlags &= ~SESSION_UNREAD;
    pSession->fFrameTime = 0.0f;
    pSession->fSecondTimer = 0.0f;
    pSession->nFrameCount16ths = 0;
    pSession->nFrameCount = 0;
    pSession->nRoundsStarted = 0;
    Session_SetDefaultOptions(&gSession.options);
    gSession.nSeed = Misc_RandFunc(RANDOM_GAME);
    Misc_SetSeedFunc(RANDOM_GAME, gSession.nSeed);
    gSession.nNumPlayers = 1;
    gSession.nPinSet = PIN_SET_NONE;
    gSession.bStrokeLimit = 1;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gSession.nController[i] = PLR_CONTROLLER_AI_e;
        gSession.nGolfer[i] = GOLFER_WOODS_e;
        gSession.nTeeSet[i] = 2;
        gSession.uBag[i] = 0;
        gSession.aCharacterStyles[i].nShirt = 0;
        gSession.aCharacterStyles[i].nUnread = 0;
        gSession.aCharacterStyles[i].nGlove = 0;
        for (j = 0; j < NUM_STYLE_NAMES; j++) {
            SKA_PackName(&gSession.aCharacterStyles[i].aUnreadNames[j], "");
        }
    }
    gSession.vSunPos[0] = 0.0f;
    gSession.vSunPos[1] = 150.0f;
    gSession.vSunPos[2] = -400.0f;
    gSession.vSunPos[3] = 1.0f;
}

// Each player's glove, ball type and ball logo from their golfer: a created golfer's are the save
// profile's. The others wear no glove and have their record's logo; their ball type is 0 for the two Tiger
// Woods golfers and the licensed ones, and goes up with the SPIN rating for the rest.
void Session_SetCharacterStyle(void) {
    GAME_GLOBALS_t* pSession = &gSession;
    int i, j;
    s8 spin;

    for (i = 0; i < pSession->nNumPlayers; i++) {
        int nGolfer;

        spin = gGolferTable[pSession->nGolfer[i]].baseStats[ATTR_SPIN];
        gSession.aCharacterStyles[i].nUnread = 0;
        for (j = 0; j < NUM_STYLE_NAMES; j++) {
            SKA_PackName(&gSession.aCharacterStyles[i].aUnreadNames[j], "");
        }
        gSession.aCharacterStyles[i].nBallLogo = gGolferTable[pSession->nGolfer[i]].ballID;
        nGolfer = pSession->nGolfer[i];
        if (nGolfer >= FIRST_CREATED_GOLFER) {
            for (j = 0; j < NUM_STYLE_NAMES; j++) {
                gSession.aCharacterStyles[i].aUnreadNames[j] =
                    gpSaveData[nGolfer - FIRST_CREATED_GOLFER].aGolferNames[j];
            }
            gSession.aCharacterStyles[i].nGlove =
                gpSaveData[nGolfer - FIRST_CREATED_GOLFER].nGolferGlove;
            gSession.aCharacterStyles[i].nUnreadBallType =
                gpSaveData[nGolfer - FIRST_CREATED_GOLFER].nGolferBallType;
            gSession.aCharacterStyles[i].nBallLogo =
                gpSaveData[nGolfer - FIRST_CREATED_GOLFER].nGolferBallLogo;
        } else if (nGolfer == GOLFER_WOODS_e || nGolfer == GOLFER_SUPERTIGER_e) {
            SKA_PackName(&gSession.aCharacterStyles[i].aUnreadNames[0], gDriverModelNames[DRIVER_MODEL_NIKE]);
            gSession.aCharacterStyles[i].nGlove = 0;
            gSession.aCharacterStyles[i].nUnreadBallType = 0;
        } else if (FE_bIsLicensedGolfer(nGolfer)) {
            gSession.aCharacterStyles[i].nGlove = 0;
            gSession.aCharacterStyles[i].nUnreadBallType = 0;
        } else {
            gSession.aCharacterStyles[i].nGlove = 0;
            gSession.aCharacterStyles[i].nUnreadBallType =
                (spin >= 100) ? 3 : ((spin >= 75) ? 2 : (spin >= 50));
        }
    }
}

// Starts the real-time counter from zero.
void Session_Init(void) {
    TI_vResetCounter(TI_COUNTER_REALTIME);
    TI_vStartCounter(TI_COUNTER_REALTIME);
}

void Session_SetNumberOfPlayers(int numPlayers) {
    gSession.nNumPlayers = numPlayers;
}

void Session_SetGolfer(int nGolfer, int nPlayer) {
    gSession.nGolfer[nPlayer] = nGolfer;
}
