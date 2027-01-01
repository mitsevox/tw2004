// Code8002EE1C.c: the session: its start values, the players' profiles, and the setters for the number
// of players and their golfers.

#include "golfer.h"
#include "endian.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "frontend/fe.h"

// ---- the session and its options ---------------------------------------------------------------

char gszEmpty[8] = "";
// Seven club model names; entry 2 ("nike") is the default.
char lbl_80187650[7][13] = {
    "cl_bbsd", "cv_lnchr", "nike", "ping_si3", "tm_420", "tm_r580", "ts_z350",
};

Session gSession;

// fake match: stands in for a function the original linker stripped. The file's pool starts with
// 1.0f, before the 0.0f Session_Init uses first; its body is unknown.
static f32 Code8002EE1C_StrippedFn(f32 x) {
    return x + 1.0f;
}

// A fresh session: one player, every slot a CPU on tee set 2 with an empty profile.
void Session_Init(void) {
    Session* pSession = &gSession;
    int      i, j;

    pSession->uFlags      = 0;
    pSession->nGameType   = GAMESTATE_BOOT;
    pSession->bDemo     = 0;
    pSession->nExitMode          = 0;
    pSession->nSplitScreen = 0;
    pSession->bLowDetail         = 0;
    pSession->bEndLoop    = 0;
    pSession->bReplay     = 0;
    pSession->nPaused   = 0;
    pSession->uFlags     &= ~0x40;
    pSession->fFrameTime  = 0.0f;
    pSession->fSecondTimer         = 0.0f;
    pSession->nFrameCount16ths         = 0;
    pSession->nFrameCount = 0;
    pSession->nRoundsStarted         = 0;
    Options_SetDefaults(&gSession.options);
    gSession.nSeed = Misc_RandFunc(RANDOM_GAME);
    Misc_SetSeedFunc(RANDOM_GAME, gSession.nSeed);
    gSession.nNumPlayers = 1;
    gSession.nPinSet     = -1;
    gSession.bStrokeLimit = 1;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gSession.nController[i] = CONTROLLER_CPU;
        gSession.nGolfer[i]     = 0;
        gSession.nTeeSet[i]     = 2;
        gSession.uBag[i]        = 0;
        gSession.aProfile[i].nShirt = 0;
        gSession.aProfile[i].nUnread = 0;
        gSession.aProfile[i].nGlove = 0;
        for (j = 0; j < 6; j++) {
            SKA_PackName(&gSession.aProfile[i].aNames[j], gszEmpty);
        }
    }
    gSession.fShadowLightX = 0.0f;
    gSession.fShadowLightY = 150.0f;
    gSession.fShadowLightZ = -400.0f;
    gSession.fUnreadShadowLightW = 1.0f;
}

// Fill each player's profile from their golfer: a created golfer's from the save, the two
// default golfers' from a fixed name, a pro's ball type from their SPIN rating (0 for the golfers
// FE_bIsLicensedGolfer picks).
void Session_SetupProfiles(void) {
    Session* pSession = &gSession;
    int      i, j;
    s8       nSpin;

    for (i = 0; i < pSession->nNumPlayers; i++) {
        int            nGolfer;
        nSpin = gGolferTable[pSession->nGolfer[i]].attr[ATTR_SPIN];
        gSession.aProfile[i].nUnread = 0;
        for (j = 0; j < 6; j++) {
            SKA_PackName(&gSession.aProfile[i].aNames[j], gszEmpty);
        }
        gSession.aProfile[i].nBallLogo = gGolferTable[pSession->nGolfer[i]].nBallLogo;
        nGolfer = pSession->nGolfer[i];
        if (nGolfer >= FIRST_CREATED_GOLFER) {
            for (j = 0; j < 6; j++) {
                gSession.aProfile[i].aNames[j] = gpSaveData[nGolfer - FIRST_CREATED_GOLFER].aGolferNames[j];
            }
            gSession.aProfile[i].nGlove    = gpSaveData[nGolfer - FIRST_CREATED_GOLFER].nGolferGlove;
            gSession.aProfile[i].nBallType = gpSaveData[nGolfer - FIRST_CREATED_GOLFER].nGolferBallType;
            gSession.aProfile[i].nBallLogo   = gpSaveData[nGolfer - FIRST_CREATED_GOLFER].nGolferBallLogo;
        } else if (nGolfer == 0 || nGolfer == 1) {
            SKA_PackName(&gSession.aProfile[i].aNames[0], lbl_80187650[2]);
            gSession.aProfile[i].nGlove    = 0;
            gSession.aProfile[i].nBallType = 0;
        } else if (FE_bIsLicensedGolfer(nGolfer)) {
            gSession.aProfile[i].nGlove    = 0;
            gSession.aProfile[i].nBallType = 0;
        } else {
            gSession.aProfile[i].nGlove = 0;
            gSession.aProfile[i].nBallType = (nSpin >= 100) ? 3 : ((nSpin >= 75) ? 2 : (nSpin >= 50));
        }
    }
}

void Session_StartRealTimeCounter(void) {
    TI_vResetCounter(TI_COUNTER_REALTIME);
    TI_vStartCounter(TI_COUNTER_REALTIME);
}

void Session_SetNumPlayers(int n) {
    gSession.nNumPlayers = n;
}

void Session_SetGolfer(int nGolfer, int nPlayer) {
    gSession.nGolfer[nPlayer] = nGolfer;
}
