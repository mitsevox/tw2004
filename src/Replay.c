// Replay.c: the shot replay. Before a shot it saves the player as he was and the conditions
// (gReplayData, game.h, and the buffer at gpReplayBuffer), keeps the spin he put on the ball, and
// puts it all back to replay the shot or to take it back.

#include "game.h"
#include "terrain.h"

Replay gReplayData;

ReplayBuffer* gpReplayBuffer;

void REPLAY_InitModule(void) {
    gpReplayBuffer = Circular_MemAllocFunc(sizeof(ReplayBuffer), MEMTYPE_LOW, 0, "Replay.c", 77);
    gpReplayBuffer->bUnreadRecording = 0;
}

void REPLAY_CloseModule(void) {
    Circular_MemFreeFunc(gpReplayBuffer);
    gpReplayBuffer = NULL;
}

void REPLAY_Init(void) {
    gReplayData.bShotSaved = 0;
}

// Before nPlayer's shot: save everything a replay of it needs (a new random seed, the player, his
// save profile, the record tables, the UI queues and the conditions), unless a saved replay is
// playing. A CPU's shot, or one with uFlags bit 3 set, turns in-flight replays off.
void REPLAY_Save(int nPlayer) {
    s32 nMode;

    if (gSession.bReplay) return;
    if (Player_IsCPU(nPlayer)) {
        gReplayData.bShotSaved = 0;
        return;
    }
    if (gPlayers[nPlayer].uFlags & 8) {
        gReplayData.bShotSaved = 0;
        return;
    }
    gSession.nSeed = Misc_RandFunc(RANDOM_GAME);
    Misc_SetSeedFunc(RANDOM_GAME, gSession.nSeed);
    gReplayData.nSeed = gSession.nSeed;
    Mem_cpy(&gReplayData.player, &gPlayers[nPlayer], sizeof(Player));
    Mem_cpy(&gpReplayBuffer->profile, &gpSaveData[nPlayer], sizeof(SaveProfile));
    Mem_cpy(&gpReplayBuffer->records, gSession.aCourseRecord, sizeof(SaveRecords));
    gpReplayBuffer->aQueueCount[0] = gNumRecordMessages;
    gpReplayBuffer->aQueueCount[1] = gNumPrizeMessages;
    gpReplayBuffer->aQueueCount[2] = gNumTrophyMessages;
    gpReplayBuffer->aQueueCount[3] = gNumUnlockMessages;
    gpReplayBuffer->aQueueCount[4] = gNumGolferUnlockMessages;
    gpReplayBuffer->aQueueCount[5] = gNumUnshownMessages;
    gpReplayBuffer->aQueueCount[6] = gNumTourAwardMessages;
    gpReplayBuffer->aQueueCount[7] = gNumMedalMessages;
    gpReplayBuffer->aQueueCount[8] = gNumQueue8Messages;
    gpReplayBuffer->aQueueCount[9] = gNumQueue9Messages;
    gpReplayBuffer->aQueueCount[10] = gNumEventWonMessages;
    gpReplayBuffer->aQueueCount[11] = gNumLadderMessages;
    gReplayData.nCourse = Game_GetCourse();
    gReplayData.nHole = Game_GetCurHoleNum();
    gReplayData.nStrokes = gPlayers[nPlayer].nStrokes[Game_CurHoleIndex()];
    gReplayData.nTeeSet = gSession.nTeeSet[nPlayer];
    gReplayData.nPinSet = Game_CurrentPinSet();
    gReplayData.nWindDir = Wind_GetPhysicsDirection();
    gReplayData.nWindSpeed = Wind_GetPhysicsSpeed();
    nMode = gSession.options.nWeather;
    gReplayData.nWeather = nMode;
    if (nMode == WEATHER_OPTION_CHANGING) {
        if (Weather_IsRaining()) {
            gReplayData.nWeather = WEATHER_OPTION_RAIN;
        } else {
            gReplayData.nWeather = WEATHER_OPTION_MODE_CLEAR;
        }
    }
    gReplayData.nWeatherAmount = 100.0f * Weather_GetRainStrength();
    gReplayData.nGreenSpeed = Physics_GetGreenSpeedType();
    gReplayData.nFairwaySpeed = Physics_GetFairwaySpeedType();
    gReplayData.nRough = Physics_GetRoughLengthType();
    gReplayData.fForwardSpin = 0.0f;
    gReplayData.fSideSpin = 0.0f;
    gSession.bReplay = 0;
    gReplayData.bShotSaved = 1;
}

// While in-flight replays are on, the saved player uses this controller.
void REPLAY_ResetController(int nPlayer, int nController) {
    if (gReplayData.bShotSaved) {
        gReplayData.player.nController = nController;
    }
}

// While in-flight replays are on, keep the spin put on the ball.
void REPLAY_SaveSpin(int nPlayer, f32 fForwardSpin, f32 fSideSpin) {
    if (gReplayData.bShotSaved) {
        gReplayData.fForwardSpin = fForwardSpin;
        gReplayData.fSideSpin = fSideSpin;
    }
}

// The saved spin, or none when in-flight replays are off.
void REPLAY_GetSpin(int nPlayer, f32* pForwardSpin, f32* pSideSpin) {
    if (gReplayData.bShotSaved) {
        *pForwardSpin = gReplayData.fForwardSpin;
        *pSideSpin = gReplayData.fSideSpin;
    } else {
        *pForwardSpin = 0.0f;
        *pSideSpin = 0.0f;
    }
}

// Starts replaying nPlayer's saved shot: the seed, the player (keeping his ball, uFlags and
// timedReactionDist, and setting uFlags bit 0), the record tables, his save profile and the UI queues
// come back.
void REPLAY_Play(int nPlayer) {
    Ball ball;
    u32 uFlags;
    f32 fEEC;

    if (gReplayData.bShotSaved) {
        Misc_SetSeedFunc(RANDOM_GAME, gReplayData.nSeed);
        Mem_cpy(&ball, &gPlayers[nPlayer].ballBefore, sizeof(Ball));
        uFlags = gPlayers[nPlayer].uFlags;
        fEEC = gPlayers[nPlayer].timedReactionDist;
        Mem_cpy(&gPlayers[nPlayer], &gReplayData.player, sizeof(Player));
        Mem_cpy(&gPlayers[nPlayer].ballBefore, &ball, sizeof(Ball));
        gPlayers[nPlayer].uFlags = uFlags;
        gPlayers[nPlayer].timedReactionDist = fEEC;
        gPlayers[nPlayer].uFlags |= 1;
        gPlayers[nPlayer].swing.tcsInitialized = 0;
        Mem_cpy(gSession.aCourseRecord, &gpReplayBuffer->records, sizeof(SaveRecords));
        Mem_cpy(&gpSaveData[nPlayer], &gpReplayBuffer->profile, sizeof(SaveProfile));
        gNumRecordMessages = gpReplayBuffer->aQueueCount[0];
        gNumPrizeMessages = gpReplayBuffer->aQueueCount[1];
        gNumTrophyMessages = gpReplayBuffer->aQueueCount[2];
        gNumUnlockMessages = gpReplayBuffer->aQueueCount[3];
        gNumGolferUnlockMessages = gpReplayBuffer->aQueueCount[4];
        gNumUnshownMessages = gpReplayBuffer->aQueueCount[5];
        gNumTourAwardMessages = gpReplayBuffer->aQueueCount[6];
        gNumMedalMessages = gpReplayBuffer->aQueueCount[7];
        gNumQueue8Messages = gpReplayBuffer->aQueueCount[8];
        gNumQueue9Messages = gpReplayBuffer->aQueueCount[9];
        gNumEventWonMessages = gpReplayBuffer->aQueueCount[10];
        gNumLadderMessages = gpReplayBuffer->aQueueCount[11];
        gSession.bReplay = 1;
    }
}

// Ends a saved replay's playback.
void REPLAY_Stop(void) {
    if (gSession.bReplay) {
        gSession.bReplay = 0;
    }
}

// Puts back what REPLAY_Save saved before nPlayer's shot (the player whole, his save profile, the
// record tables and the UI queues), then Ter_StopCrowdAnimation(1).
void REPLAY_Restore(int nPlayer) {
    if (gReplayData.bShotSaved) {
        Mem_cpy(&gPlayers[nPlayer], &gReplayData.player, sizeof(Player));
        Mem_cpy(&gpSaveData[nPlayer], &gpReplayBuffer->profile, sizeof(SaveProfile));
        Mem_cpy(gSession.aCourseRecord, &gpReplayBuffer->records, sizeof(SaveRecords));
        gNumRecordMessages = gpReplayBuffer->aQueueCount[0];
        gNumPrizeMessages = gpReplayBuffer->aQueueCount[1];
        gNumTrophyMessages = gpReplayBuffer->aQueueCount[2];
        gNumUnlockMessages = gpReplayBuffer->aQueueCount[3];
        gNumGolferUnlockMessages = gpReplayBuffer->aQueueCount[4];
        gNumUnshownMessages = gpReplayBuffer->aQueueCount[5];
        gNumTourAwardMessages = gpReplayBuffer->aQueueCount[6];
        gNumMedalMessages = gpReplayBuffer->aQueueCount[7];
        gNumQueue8Messages = gpReplayBuffer->aQueueCount[8];
        gNumQueue9Messages = gpReplayBuffer->aQueueCount[9];
        gNumEventWonMessages = gpReplayBuffer->aQueueCount[10];
        gNumLadderMessages = gpReplayBuffer->aQueueCount[11];
        gPlayers[nPlayer].swing.tcsInitialized = 0;
        Ter_StopCrowdAnimation(1);
    }
}

void REPLAY_RecordStart(void) {
    if (!gSession.bReplay) {
        gpReplayBuffer->bUnreadRecording = 1;
    }
}

void REPLAY_RecordStop(void) {
    if (!gSession.bReplay) {
        gpReplayBuffer->bUnreadRecording = 0;
    }
}
