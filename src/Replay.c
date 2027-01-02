// Replay.c: the shot replay. Before a shot it saves the player and the conditions (gReplayData
// and gpReplayBuffer), keeps the spin put on the ball in flight, and puts it all back to replay the
// shot or to take it back (a mulligan).

#include "game.h"
#include "terrain.h"

REPLAY_MOMENT_t gReplayData;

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

// Saves what it takes to replay the shot nPlayer is about to hit, or to take it back: a new random
// seed, the player, their save profile, the record tables, the display queues' counts and the
// conditions. Nothing changes during a replay. A CPU's shot or a tap-in is not saved, and leaves no
// shot to replay.
void REPLAY_Save(int nPlayer) {
    s32 nWeather;

    if (gSession.bReplay) return;
    if (PLR_IsAIPlayer(nPlayer)) {
        gReplayData.bShotSaved = 0;
        return;
    }
    if (gPlayers[nPlayer].replayFlags & REPLAYFLAG_TAP_IN) {
        gReplayData.bShotSaved = 0;
        return;
    }
    gSession.nSeed = Misc_RandFunc(RANDOM_GAME);
    Misc_SetSeedFunc(RANDOM_GAME, gSession.nSeed);
    gReplayData.nSeed = gSession.nSeed;
    Mem_cpy(&gReplayData.player, &gPlayers[nPlayer], sizeof(Player));
    Mem_cpy(&gpReplayBuffer->profile, &gpSaveData[nPlayer], sizeof(SaveProfile));
    Mem_cpy(&gpReplayBuffer->records, gSession.aCourseRecord, sizeof(GAME_RECORDS_t));
    gpReplayBuffer->nNumRecordMessages = gNumRecordMessages;
    gpReplayBuffer->nNumPrizeMessages = gNumPrizeMessages;
    gpReplayBuffer->nNumTrophyMessages = gNumTrophyMessages;
    gpReplayBuffer->nNumUnlockMessages = gNumUnlockMessages;
    gpReplayBuffer->nNumGolferUnlockMessages = gNumGolferUnlockMessages;
    gpReplayBuffer->nNumMovieMessages = gNumMovieMessages;
    gpReplayBuffer->nNumTourAwardMessages = gNumTourAwardMessages;
    gpReplayBuffer->nNumMedalMessages = gNumMedalMessages;
    gpReplayBuffer->nNumQueue8Messages = gNumQueue8Messages;
    gpReplayBuffer->nNumQueue9Messages = gNumQueue9Messages;
    gpReplayBuffer->nNumEventWonMessages = gNumEventWonMessages;
    gpReplayBuffer->nNumLadderMessages = gNumLadderMessages;
    gReplayData.nCourse = Game_GetCourse();
    gReplayData.nHole = Game_GetCurHoleNum();
    gReplayData.nStrokes = gPlayers[nPlayer].strokes[GM_GetCurrentHoleIndex()];
    gReplayData.nTeeSet = gSession.nTeeSet[nPlayer];
    gReplayData.nPinSet = Game_CurrentPinSet();
    gReplayData.nWindDir = Wind_GetPhysicsDirection();
    gReplayData.nWindSpeed = Wind_GetPhysicsSpeed();
    nWeather = gSession.options.nWeather;
    gReplayData.nWeather = nWeather;
    if (nWeather == WEATHER_OPTION_CHANGING) {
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

// Gives the saved player this controller. Called after a tap-in, which is struck with PLR_CONTROLLER_AI_e set
// and so leaves no shot saved: in play this does nothing.
void REPLAY_ResetController(int nPlayer, int controller) {
    if (gReplayData.bShotSaved) {
        gReplayData.player.Controller = controller;
    }
}

// Keeps the spin the player put on the ball in flight, as of its first bounce.
void REPLAY_SaveSpin(int nPlayer, f32 forwardSpin, f32 sideSpin) {
    if (gReplayData.bShotSaved) {
        gReplayData.fForwardSpin = forwardSpin;
        gReplayData.fSideSpin = sideSpin;
    }
}

// The spin kept with the saved shot.
void REPLAY_GetSpin(int nPlayer, f32* forwardSpin, f32* sideSpin) {
    if (gReplayData.bShotSaved) {
        *forwardSpin = gReplayData.fForwardSpin;
        *sideSpin = gReplayData.fSideSpin;
    } else {
        *forwardSpin = 0.0f;
        *sideSpin = 0.0f;
    }
}

// Puts nPlayer back to just before the saved shot, so that the same shot can be hit again, and turns
// the replay on. The player keeps estimatedBall and how the golfer reacted (replayFlags,
// timedReactionDist), which the replay repeats.
void REPLAY_Play(int nPlayer) {
    PhysicsBall_t ballCopy;
    u32 oldReplayFlags;
    f32 oldReactionDist;

    if (gReplayData.bShotSaved) {
        Misc_SetSeedFunc(RANDOM_GAME, gReplayData.nSeed);
        Mem_cpy(&ballCopy, &gPlayers[nPlayer].estimatedBall, sizeof(PhysicsBall_t));
        oldReplayFlags = gPlayers[nPlayer].replayFlags;
        oldReactionDist = gPlayers[nPlayer].timedReactionDist;
        Mem_cpy(&gPlayers[nPlayer], &gReplayData.player, sizeof(Player));
        Mem_cpy(&gPlayers[nPlayer].estimatedBall, &ballCopy, sizeof(PhysicsBall_t));
        gPlayers[nPlayer].replayFlags = oldReplayFlags;
        gPlayers[nPlayer].timedReactionDist = oldReactionDist;
        gPlayers[nPlayer].replayFlags |= REPLAYFLAG_REPLAYING;
        gPlayers[nPlayer].tcsInitialized = 0;
        Mem_cpy(gSession.aCourseRecord, &gpReplayBuffer->records, sizeof(GAME_RECORDS_t));
        Mem_cpy(&gpSaveData[nPlayer], &gpReplayBuffer->profile, sizeof(SaveProfile));
        gNumRecordMessages = gpReplayBuffer->nNumRecordMessages;
        gNumPrizeMessages = gpReplayBuffer->nNumPrizeMessages;
        gNumTrophyMessages = gpReplayBuffer->nNumTrophyMessages;
        gNumUnlockMessages = gpReplayBuffer->nNumUnlockMessages;
        gNumGolferUnlockMessages = gpReplayBuffer->nNumGolferUnlockMessages;
        gNumMovieMessages = gpReplayBuffer->nNumMovieMessages;
        gNumTourAwardMessages = gpReplayBuffer->nNumTourAwardMessages;
        gNumMedalMessages = gpReplayBuffer->nNumMedalMessages;
        gNumQueue8Messages = gpReplayBuffer->nNumQueue8Messages;
        gNumQueue9Messages = gpReplayBuffer->nNumQueue9Messages;
        gNumEventWonMessages = gpReplayBuffer->nNumEventWonMessages;
        gNumLadderMessages = gpReplayBuffer->nNumLadderMessages;
        gSession.bReplay = 1;
    }
}

void REPLAY_Stop(void) {
    if (gSession.bReplay) {
        gSession.bReplay = 0;
    }
}

// Takes the saved shot back (a mulligan): nPlayer, their save profile, the record tables and the
// display queues' counts are again as they were before it, and the crowd's animation stops.
void REPLAY_Restore(int nPlayer) {
    if (gReplayData.bShotSaved) {
        Mem_cpy(&gPlayers[nPlayer], &gReplayData.player, sizeof(Player));
        Mem_cpy(&gpSaveData[nPlayer], &gpReplayBuffer->profile, sizeof(SaveProfile));
        Mem_cpy(gSession.aCourseRecord, &gpReplayBuffer->records, sizeof(GAME_RECORDS_t));
        gNumRecordMessages = gpReplayBuffer->nNumRecordMessages;
        gNumPrizeMessages = gpReplayBuffer->nNumPrizeMessages;
        gNumTrophyMessages = gpReplayBuffer->nNumTrophyMessages;
        gNumUnlockMessages = gpReplayBuffer->nNumUnlockMessages;
        gNumGolferUnlockMessages = gpReplayBuffer->nNumGolferUnlockMessages;
        gNumMovieMessages = gpReplayBuffer->nNumMovieMessages;
        gNumTourAwardMessages = gpReplayBuffer->nNumTourAwardMessages;
        gNumMedalMessages = gpReplayBuffer->nNumMedalMessages;
        gNumQueue8Messages = gpReplayBuffer->nNumQueue8Messages;
        gNumQueue9Messages = gpReplayBuffer->nNumQueue9Messages;
        gNumEventWonMessages = gpReplayBuffer->nNumEventWonMessages;
        gNumLadderMessages = gpReplayBuffer->nNumLadderMessages;
        gPlayers[nPlayer].tcsInitialized = 0;
        Ter_StopCrowdCheerAnimation(1);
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
