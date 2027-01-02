// GameUICommands.c: the round's messages, the questions and orders the menu UI sends during a round. Most
// ask about it (the players, scores, wind, lie, leaderboard, clubs); the rest act on it: pause, restart or
// concede the hole, save a replay, leave.

#include "game.h"
#include "game/frontend.h"
#include "game/earnings.h"
#include "game/modes/pgatour.h"
#include "game/modes/pgatoursim.h"
#include "game/modes/rte.h"
#include "core/memcard.h"
#include "frontend/fe.h"
#include "breakline.h"
#include "core/gameaudio.h"
#include "game/modes/mode22.h"

#define IG_NUM_MESSAGES 214

// Message 1's answers: how the round is played.
#define IG_ROUND_ONE_VIEW              0
#define IG_ROUND_SPLIT_SCREEN          1
#define IG_ROUND_TWO_PLAYER_SPEED_GOLF 2
#define IG_ROUND_SPEED_GOLF            3

// Message 4's answers for a round that is not a course's own 18 holes.
#define IG_COURSE_COMPILATION (-1)  // Random 18, Dream 18 or a region's holes
#define IG_COURSE_CUSTOM      (-2)  // a custom round

// The scorecard's totals, which messages 3, 28, 36, 182 and 210 take in place of a hole (0 to 17).
#define IG_HOLE_FRONT_NINE 18
#define IG_HOLE_BACK_NINE  19
#define IG_HOLE_ROUND      20

// The record tables messages 124, 125, 128 and 129 take in place of the course's own.
#define IG_RECORDS_ALL_TIME     0
#define IG_RECORDS_HOLE_CONTEST 3  // the results of the hole's contest (messages 124 and 125 only)

// Message 18's answer for a ball on SURFACE_ROUGH_OWN_LIE; any other is a Lie_t.
#define IG_LIE_ROUGH_OWN_LIE 99

// The handlers by message number. Messages 0 and 119 have none.
MsgHandler gIGMessageHandlers[IG_NUM_MESSAGES];

s32 gSpeedGolfLogCycle;         // goes round from -1 to 10, a step for each GM_vGetSpeedGolfLogEntry; its
                                // value never reaches the UI
u8  gAlternateGolferUp;         // the long-drive race: the player GM_vGetCurrentGolferIndex answers next

static void GM_vGetRoundUIKind(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerName(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerShortName(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerFirstName(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerHoleScore(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerHolePoints(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetCourseIndex(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetCurrentHoleIndex(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetCurrentGolferIndex(MsgArg* pArgs, MsgArg* pResult);
static void GM_vExitGame(MsgArg* pArgs, MsgArg* pResult);
static void GM_vClosePauseMenu(MsgArg* pArgs, MsgArg* pResult);
static void GM_vPauseGame(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetNumberGolfersPlaying(MsgArg* pArgs, MsgArg* pResult);
static void GM_vPostShotUIFinished(MsgArg* pArgs, MsgArg* pResult);
static void GM_vPostShotUIStart(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerClubIndex(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerShotTypeIndex(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerStanceIndex(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerTargetDistance(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetClubDistance(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerCurrentLie(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerCurrentLieAngle(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerWindDirection(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerWindSpeed(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetScoringMethod(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetElapsedTimeSeconds(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetNumberMatchWins(MsgArg* pArgs, MsgArg* pResult);
static void GM_vRestartCurHole(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage131_Empty(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetGolferUserMoney(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIsPostShotCameraDone(MsgArg* pArgs, MsgArg* pResult);
static void GM_vScorecardGetPar(MsgArg* pArgs, MsgArg* pResult);
static void GM_vHoleSelected(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetMatchWins(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetSkinWins(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetGameModeType(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetSpeedGolfTotalTimeScore(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetModeValue(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetLiePercentage(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetHoleRating(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetTeeYardage(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerTee(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetCurrentSkinAmount(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetCurrentSkinNum(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetLieModifier(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetRelativeScore(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetRoundScore(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLeaderboard_LastName(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLeaderboard_Position(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLeaderboard_Tied(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLeaderboard_Score(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLeaderboard_Hole(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLeaderboard_RoundScore(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLeaderboard_PlayerPosition(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLeaderboard_PlayerTied(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLeaderboard_Entries(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetSpeedGolfHoleScore(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetGolfersUserName(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIsGolferCPU(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPuttHelp(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLeaderboard_Winnings(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLeaderboard_PlayerWinnings(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLessonStopWaiting(MsgArg* pArgs, MsgArg* pResult);
static void GM_vReturnTimer(MsgArg* pArgs, MsgArg* pResult);
static void GM_vQuickScorecard(MsgArg* pArgs, MsgArg* pResult);
static void GM_vControllerReconnected(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetSlotUserName(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetNumHolesSelected(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetDemoMode(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIsPlayNowChallenge(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIsPlayNowSpeedGolf(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayNowMedalMark(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayNowScoreToTarget(MsgArg* pArgs, MsgArg* pResult);
static void GM_vShowAnalysisTip(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetTipStat(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetOption(MsgArg* pArgs, MsgArg* pResult);
static void GM_vSetOption(MsgArg* pArgs, MsgArg* pResult);
static void GM_vConcede_Hole(MsgArg* pArgs, MsgArg* pResult);
static void GM_vReportCaddieTipWindow(MsgArg* pArgs, MsgArg* pResult);
static void GM_vDisableCaddieTips(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCMemforReplay(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCConnect(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCDisconnect(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_Multitap(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCExists(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCFormatted(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCfreeMem(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCGetNumReplays(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCfunction(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCFormat(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_SaveReplay(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_ReplaceReplay(MsgArg* pArgs, MsgArg* pResult);
static void GM_vCurrentReplayValid(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetNumHolesRemaining(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerUIZoomedIn(MsgArg* pArgs, MsgArg* pResult);
static void GM_vPracticeNextHole(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage92_Empty(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerShotSetup(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerBackSwing(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLessonsQuit(MsgArg* pArgs, MsgArg* pResult);
static void GM_vLessonsContinue(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetGolferController(MsgArg* pArgs, MsgArg* pResult);
static void GM_vTimerOut(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerUIElevator(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetSpeedGolfWinner(MsgArg* pArgs, MsgArg* pResult);
static void GM_vFullRound(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetSpeedGolfPrizeScores(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetChallengeHolesLeft(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage103_Empty(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage104_Empty(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetEventNameAndText(MsgArg* pArgs, MsgArg* pResult);
static void GM_vPlayUISound(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetSpeedGolfPoints(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGM_NextHoleDetails(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetSpeedGolfRoundScore(MsgArg* pArgs, MsgArg* pResult);
static void GM_vCanControllerUseMenu(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCLookAtCard(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_ReplaySpaceNeeded(MsgArg* pArgs, MsgArg* pResult);
static void GM_vPauseMenuClosed(MsgArg* pArgs, MsgArg* pResult);
static void GM_vQuickCheer(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage115_Return0(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetTargetShotInfo(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetTargetHoleStat(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIsDemoSetup(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIsPausedForController(MsgArg* pArgs, MsgArg* pResult);
static void GM_vShotClockOut(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage122_Empty(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetStringLength(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetRecordName(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetRecordScore(MsgArg* pArgs, MsgArg* pResult);
static void GM_vFormatWithCommas(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetWrapupData(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetRecordHolderName(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetRecordValue(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetYardsToPin(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetSpeedGolfLogEntry(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage133_Return7(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetHoleContestWon(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIsLadderEvent(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetRandInt(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage137_Return0(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage138_Empty(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage139_Return2And1(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage140_Return2(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage141_ReturnArg(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetLetter(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCGetCardErrors(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetCourseHoleName(MsgArg* pArgs, MsgArg* pResult);
static void GM_vSetMessageQueHeld(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCFreeFiles(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage147_Empty(MsgArg* pArgs, MsgArg* pResult);
static void GM_vAllowConcede(MsgArg* pArgs, MsgArg* pResult);
static void IG_vEndGameLoop(MsgArg* pArgs, MsgArg* pResult);
static void IG_vHoleContest_GetWinnerShotKind(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_GetGameName(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage153_Empty(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIsOnlineEvent(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCIsSaveCorrupt(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCDeleteSave(MsgArg* pArgs, MsgArg* pResult);
static void GM_vSetUITimeFactor(MsgArg* pArgs, MsgArg* pResult);
static void IG_vPlayCheerAndComment(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayoff(MsgArg* pArgs, MsgArg* pResult);
static void IG_vPlayTextFall(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetPlayerCut(MsgArg* pArgs, MsgArg* pResult);
static void GM_vRewardDisplayStarting(MsgArg* pArgs, MsgArg* pResult);
static void IG_vMuteForScoreCard(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_MCGetSaveNeeds(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIG_OnlineSendChat(MsgArg* pArgs, MsgArg* pResult);
static void GM_vOnlineMode(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage195_Return0(MsgArg* pArgs, MsgArg* pResult);
static void IG_vGetLongDriveStat(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage170_Empty(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage172_Empty(MsgArg* pArgs, MsgArg* pResult);
static void IG_vIsDemoSetup(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage175_Empty(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetNumberClubs(MsgArg* pArgs, MsgArg* pResult);
static void GM_vGetClubAvailable(MsgArg* pArgs, MsgArg* pResult);
static void GM_vAddRemoveClub(MsgArg* pArgs, MsgArg* pResult);
static void IG_vSwapDiscReloadHole(MsgArg* pArgs, MsgArg* pResult);
static void IG_vGetDiscDriveStatus(MsgArg* pArgs, MsgArg* pResult);
static void IG_vCloseMenuCheckDisc(MsgArg* pArgs, MsgArg* pResult);
static void IG_vResumeCheckDisc(MsgArg* pArgs, MsgArg* pResult);
static void GM_vIGMessage183_Empty(MsgArg* pArgs, MsgArg* pResult);
static void IG_vGetChallengeName(MsgArg* pArgs, MsgArg* pResult);
static void IG_vGetChallengeDescription(MsgArg* pArgs, MsgArg* pResult);
static void IG_vAcceptOnlineInput(MsgArg* pArgs, MsgArg* pResult);
static void IG_vBattle_GetNumClubsStart(MsgArg* pArgs, MsgArg* pResult);
static void IG_vBattle_GetClubAddable(MsgArg* pArgs, MsgArg* pResult);
static void IG_v_PGATourWin(MsgArg* pArgs, MsgArg* pResult);
static void IG_v_PGATour_GetCheckInfo(MsgArg* pArgs, MsgArg* pResult);
static void IG_vPgaTour_GetCurrEventName(MsgArg* pArgs, MsgArg* pResult);
static void IG_vPlayShotScoreAnimSound(MsgArg* pArgs, MsgArg* pResult);
static void IG_vPlayIngGameCommentaryRewardSound(MsgArg* pArgs, MsgArg* pResult);
static void IG_vRewardCommentaryIsPlaying(MsgArg* pArgs, MsgArg* pResult);
static void IG_vGetStringSize(MsgArg* pArgs, MsgArg* pResult);
static void IG_vGetLocalUserIndex(MsgArg* pArgs, MsgArg* pResult);
static void IG_vShow_Putting_Tip(MsgArg* pArgs, MsgArg* pResult);
static void IG_vShotClockAction(MsgArg* pArgs, MsgArg* pResult);
static void IG_vNumRemovableClubsLeft(MsgArg* pArgs, MsgArg* pResult);
static void IG_vIsGameBreakerOn(MsgArg* pArgs, MsgArg* pResult);
static void IG_vOnline_CheckPause(MsgArg* pArgs, MsgArg* pResult);
static void IG_vBattleGolf_ShowClubUI(MsgArg* pArgs, MsgArg* pResult);
static void IG_vBattleGolf_GetHoleWinner(MsgArg* pArgs, MsgArg* pResult);
static void IG_IsGamePaused(MsgArg* pArgs, MsgArg* pResult);
static void IG_vPGATour_EndofHole_message(MsgArg* pArgs, MsgArg* pResult);
static void IG_vKeypopEnabled(MsgArg* pArgs, MsgArg* pResult);
static void IG_vGetRealTimeMode(MsgArg* pArgs, MsgArg* pResult);
static void IG_vGetCurrentPlayerNumberStrokes(MsgArg* pArgs, MsgArg* pResult);
static void IG_vGetDisqualifiedGolfer(MsgArg* pArgs, MsgArg* pResult);
static void IG_vLeaderboard_WasCut(MsgArg* pArgs, MsgArg* pResult);
static void IG_vLeaderboard_PlayerWasCut(MsgArg* pArgs, MsgArg* pResult);

// This file's helpers.
static u8   IG_IsControllerInPlay(int nController);
static void OnlineGolf_OnEndOfGame_Empty(int nUnused1, int nUnused2);
static void OnlineGolf_SendChatData(PlayerNumber_t ePlayerID, char* msg);
static void Gaud_StartPlaylist14Comment(u16 commentID, TCommentPlayMode mode);
static void Gaud_StartLadderComment(u16 commentID, TCommentPlayMode mode);
static void Gaud_StartEventWonComment(u16 commentID, TCommentPlayMode mode);
static void Gaud_StartPlaylist16Comment(u16 commentID, TCommentPlayMode mode);
static void Gaud_StartPlaylist15Comment(u16 commentID, TCommentPlayMode mode);
static void Gaud_StartScenariosComment(u16 commentID, TCommentPlayMode mode);
static void Gaud_StartTourAwardComment(u16 commentID, TCommentPlayMode mode);

// Runs round message nMsg with the message's values (pArgs) and a place for its answer (pResult).
void IG_RunGameMessage(int nMsg, MsgArg* pArgs, MsgArg* pResult) {
    gIGMessageHandlers[nMsg](pArgs, pResult);
}

void IG_InitGameMessages(void) {
    int i;

    for (i = 0; i < IG_NUM_MESSAGES; i++) {
        gIGMessageHandlers[i] = NULL;
    }
    gIGMessageHandlers[1] = GM_vGetRoundUIKind;
    gIGMessageHandlers[2] = GM_vGetPlayerName;
    gIGMessageHandlers[3] = GM_vGetPlayerHoleScore;
    gIGMessageHandlers[4] = GM_vGetCourseIndex;
    gIGMessageHandlers[5] = GM_vGetCurrentHoleIndex;
    gIGMessageHandlers[6] = GM_vGetCurrentGolferIndex;
    gIGMessageHandlers[7] = GM_vExitGame;
    gIGMessageHandlers[8] = GM_vClosePauseMenu;
    gIGMessageHandlers[9] = GM_vPauseGame;
    gIGMessageHandlers[10] = GM_vGetNumberGolfersPlaying;
    gIGMessageHandlers[11] = GM_vPostShotUIFinished;
    gIGMessageHandlers[12] = GM_vPostShotUIStart;
    gIGMessageHandlers[13] = GM_vGetPlayerClubIndex;
    gIGMessageHandlers[14] = GM_vGetPlayerShotTypeIndex;
    gIGMessageHandlers[15] = GM_vGetPlayerStanceIndex;
    gIGMessageHandlers[16] = GM_vGetPlayerTargetDistance;
    gIGMessageHandlers[17] = GM_vGetClubDistance;
    gIGMessageHandlers[18] = GM_vGetPlayerCurrentLie;
    gIGMessageHandlers[19] = GM_vGetPlayerCurrentLieAngle;
    gIGMessageHandlers[20] = GM_vGetPlayerWindDirection;
    gIGMessageHandlers[21] = GM_vGetPlayerWindSpeed;
    gIGMessageHandlers[22] = GM_vGetScoringMethod;
    gIGMessageHandlers[23] = GM_vGetElapsedTimeSeconds;
    gIGMessageHandlers[24] = GM_vGetNumberMatchWins;
    gIGMessageHandlers[25] = GM_vRestartCurHole;
    gIGMessageHandlers[26] = GM_vGetGolferUserMoney;
    gIGMessageHandlers[27] = GM_vIsPostShotCameraDone;
    gIGMessageHandlers[28] = GM_vScorecardGetPar;
    gIGMessageHandlers[29] = GM_vHoleSelected;
    gIGMessageHandlers[30] = GM_vGetMatchWins;
    gIGMessageHandlers[31] = GM_vGetSkinWins;
    gIGMessageHandlers[32] = GM_vGetGameModeType;
    gIGMessageHandlers[33] = GM_vGetSpeedGolfTotalTimeScore;
    gIGMessageHandlers[34] = GM_vGetLiePercentage;
    gIGMessageHandlers[35] = GM_vGetHoleRating;
    gIGMessageHandlers[36] = GM_vGetTeeYardage;
    gIGMessageHandlers[37] = GM_vGetPlayerTee;
    gIGMessageHandlers[38] = GM_vGetCurrentSkinAmount;
    gIGMessageHandlers[39] = GM_vGetCurrentSkinNum;
    gIGMessageHandlers[40] = GM_vGetLieModifier;
    gIGMessageHandlers[41] = GM_vGetRelativeScore;
    gIGMessageHandlers[42] = GM_vGetRoundScore;
    gIGMessageHandlers[43] = GM_vLeaderboard_LastName;
    gIGMessageHandlers[44] = GM_vLeaderboard_Position;
    gIGMessageHandlers[45] = GM_vLeaderboard_Tied;
    gIGMessageHandlers[46] = GM_vLeaderboard_Score;
    gIGMessageHandlers[47] = GM_vLeaderboard_Hole;
    gIGMessageHandlers[48] = GM_vLeaderboard_RoundScore;
    gIGMessageHandlers[49] = GM_vLeaderboard_PlayerPosition;
    gIGMessageHandlers[50] = GM_vLeaderboard_PlayerTied;
    gIGMessageHandlers[51] = GM_vLeaderboard_Entries;
    gIGMessageHandlers[52] = GM_vGetSpeedGolfHoleScore;
    gIGMessageHandlers[53] = GM_vGetGolfersUserName;
    gIGMessageHandlers[54] = GM_vIsGolferCPU;
    gIGMessageHandlers[55] = GM_vGetPuttHelp;
    gIGMessageHandlers[56] = GM_vLeaderboard_Winnings;
    gIGMessageHandlers[57] = GM_vLeaderboard_PlayerWinnings;
    gIGMessageHandlers[58] = GM_vLessonStopWaiting;
    gIGMessageHandlers[59] = GM_vReturnTimer;
    gIGMessageHandlers[60] = GM_vQuickScorecard;
    gIGMessageHandlers[61] = GM_vControllerReconnected;
    gIGMessageHandlers[62] = GM_vGetSlotUserName;
    gIGMessageHandlers[63] = GM_vGetNumHolesSelected;
    gIGMessageHandlers[64] = GM_vGetDemoMode;
    gIGMessageHandlers[65] = GM_vIsPlayNowChallenge;
    gIGMessageHandlers[66] = GM_vIsPlayNowSpeedGolf;
    gIGMessageHandlers[67] = GM_vGetPlayNowMedalMark;
    gIGMessageHandlers[68] = GM_vGetPlayNowScoreToTarget;
    gIGMessageHandlers[69] = GM_vShowAnalysisTip;
    gIGMessageHandlers[70] = GM_vGetTipStat;
    gIGMessageHandlers[71] = GM_vGetOption;
    gIGMessageHandlers[72] = GM_vSetOption;
    gIGMessageHandlers[73] = GM_vConcede_Hole;
    gIGMessageHandlers[74] = GM_vReportCaddieTipWindow;
    gIGMessageHandlers[75] = GM_vDisableCaddieTips;
    gIGMessageHandlers[76] = GM_vIG_MCMemforReplay;
    gIGMessageHandlers[77] = GM_vIG_MCConnect;
    gIGMessageHandlers[78] = GM_vIG_MCDisconnect;
    gIGMessageHandlers[79] = GM_vIG_Multitap;
    gIGMessageHandlers[80] = GM_vIG_MCExists;
    gIGMessageHandlers[81] = GM_vIG_MCFormatted;
    gIGMessageHandlers[82] = GM_vIG_MCfreeMem;
    gIGMessageHandlers[83] = GM_vIG_MCGetNumReplays;
    gIGMessageHandlers[84] = GM_vIG_MCfunction;
    gIGMessageHandlers[85] = GM_vIG_MCFormat;
    gIGMessageHandlers[86] = GM_vIG_SaveReplay;
    gIGMessageHandlers[87] = GM_vIG_ReplaceReplay;
    gIGMessageHandlers[88] = GM_vCurrentReplayValid;
    gIGMessageHandlers[89] = GM_vGetNumHolesRemaining;
    gIGMessageHandlers[90] = GM_vGetPlayerUIZoomedIn;
    gIGMessageHandlers[91] = GM_vPracticeNextHole;
    gIGMessageHandlers[92] = GM_vIGMessage92_Empty;
    gIGMessageHandlers[93] = GM_vGetPlayerShotSetup;
    gIGMessageHandlers[94] = GM_vLessonsQuit;
    gIGMessageHandlers[95] = GM_vLessonsContinue;
    gIGMessageHandlers[96] = GM_vGetGolferController;
    gIGMessageHandlers[97] = GM_vTimerOut;
    gIGMessageHandlers[98] = GM_vGetPlayerUIElevator;
    gIGMessageHandlers[99] = GM_vGetSpeedGolfWinner;
    gIGMessageHandlers[100] = GM_vFullRound;
    gIGMessageHandlers[101] = GM_vGetSpeedGolfPrizeScores;
    gIGMessageHandlers[102] = GM_vGetChallengeHolesLeft;
    gIGMessageHandlers[103] = GM_vIGMessage103_Empty;
    gIGMessageHandlers[104] = GM_vIGMessage104_Empty;
    gIGMessageHandlers[105] = GM_vGetEventNameAndText;
    gIGMessageHandlers[106] = GM_vPlayUISound;
    gIGMessageHandlers[107] = GM_vGetSpeedGolfPoints;
    gIGMessageHandlers[108] = GM_vGM_NextHoleDetails;
    gIGMessageHandlers[109] = GM_vGetSpeedGolfRoundScore;
    gIGMessageHandlers[110] = GM_vCanControllerUseMenu;
    gIGMessageHandlers[111] = GM_vIG_MCLookAtCard;
    gIGMessageHandlers[112] = GM_vIG_ReplaySpaceNeeded;
    gIGMessageHandlers[113] = GM_vPauseMenuClosed;
    gIGMessageHandlers[114] = GM_vQuickCheer;
    gIGMessageHandlers[115] = GM_vIGMessage115_Return0;
    gIGMessageHandlers[116] = GM_vGetModeValue;
    gIGMessageHandlers[117] = GM_vGetTargetShotInfo;
    gIGMessageHandlers[118] = GM_vGetTargetHoleStat;
    gIGMessageHandlers[120] = GM_vIsPausedForController;
    gIGMessageHandlers[121] = GM_vShotClockOut;
    gIGMessageHandlers[122] = GM_vIGMessage122_Empty;
    gIGMessageHandlers[123] = GM_vGetStringLength;
    gIGMessageHandlers[124] = GM_vGetRecordName;
    gIGMessageHandlers[125] = GM_vGetRecordScore;
    gIGMessageHandlers[126] = GM_vFormatWithCommas;
    gIGMessageHandlers[127] = GM_vGetWrapupData;
    gIGMessageHandlers[128] = GM_vGetRecordHolderName;
    gIGMessageHandlers[129] = GM_vGetRecordValue;
    gIGMessageHandlers[130] = GM_vGetYardsToPin;
    gIGMessageHandlers[131] = GM_vIGMessage131_Empty;
    gIGMessageHandlers[132] = GM_vGetSpeedGolfLogEntry;
    gIGMessageHandlers[133] = GM_vIGMessage133_Return7;
    gIGMessageHandlers[134] = GM_vGetHoleContestWon;
    gIGMessageHandlers[135] = GM_vIsLadderEvent;
    gIGMessageHandlers[136] = GM_vGetRandInt;
    gIGMessageHandlers[137] = GM_vIGMessage137_Return0;
    gIGMessageHandlers[138] = GM_vIGMessage138_Empty;
    gIGMessageHandlers[139] = GM_vIGMessage139_Return2And1;
    gIGMessageHandlers[140] = GM_vIGMessage140_Return2;
    gIGMessageHandlers[141] = GM_vIGMessage141_ReturnArg;
    gIGMessageHandlers[142] = GM_vGetLetter;
    gIGMessageHandlers[143] = GM_vIG_MCGetCardErrors;
    gIGMessageHandlers[144] = GM_vGetCourseHoleName;
    gIGMessageHandlers[145] = GM_vSetMessageQueHeld;
    gIGMessageHandlers[146] = GM_vIG_MCFreeFiles;
    gIGMessageHandlers[147] = GM_vIGMessage147_Empty;
    gIGMessageHandlers[148] = GM_vAllowConcede;
    gIGMessageHandlers[149] = IG_vEndGameLoop;
    gIGMessageHandlers[150] = IG_vHoleContest_GetWinnerShotKind;
    gIGMessageHandlers[151] = GM_vIG_GetGameName;
    gIGMessageHandlers[152] = GM_vGetPlayerShortName;
    gIGMessageHandlers[153] = GM_vIGMessage153_Empty;
    gIGMessageHandlers[154] = GM_vIsOnlineEvent;
    gIGMessageHandlers[155] = GM_vIG_MCIsSaveCorrupt;
    gIGMessageHandlers[156] = GM_vIG_MCDeleteSave;
    gIGMessageHandlers[157] = GM_vSetUITimeFactor;
    gIGMessageHandlers[158] = IG_vPlayCheerAndComment;
    gIGMessageHandlers[159] = GM_vGetPlayoff;
    gIGMessageHandlers[160] = IG_vPlayTextFall;
    gIGMessageHandlers[161] = GM_vGetPlayerCut;
    gIGMessageHandlers[162] = GM_vRewardDisplayStarting;
    gIGMessageHandlers[163] = IG_vMuteForScoreCard;
    gIGMessageHandlers[164] = GM_vMCHadIOError;
    gIGMessageHandlers[165] = GM_vGetPlayerBackSwing;
    gIGMessageHandlers[166] = GM_vIG_MCGetSaveNeeds;
    gIGMessageHandlers[167] = GM_vIG_OnlineSendChat;
    gIGMessageHandlers[168] = GM_vOnlineMode;
    gIGMessageHandlers[169] = IG_vGetLongDriveStat;
    gIGMessageHandlers[170] = GM_vIGMessage170_Empty;
    gIGMessageHandlers[171] = GM_vIsDemoSetup;
    gIGMessageHandlers[172] = GM_vIGMessage172_Empty;
    gIGMessageHandlers[173] = IG_vIsDemoSetup;
    gIGMessageHandlers[174] = GM_vGetPlayerFirstName;
    gIGMessageHandlers[175] = GM_vIGMessage175_Empty;
    gIGMessageHandlers[176] = GM_vGetNumberClubs;
    gIGMessageHandlers[177] = GM_vGetClubAvailable;
    gIGMessageHandlers[178] = GM_vAddRemoveClub;
    gIGMessageHandlers[180] = IG_vSwapDiscReloadHole;
    gIGMessageHandlers[179] = IG_vGetDiscDriveStatus;
    gIGMessageHandlers[181] = IG_vCloseMenuCheckDisc;
    gIGMessageHandlers[197] = IG_vResumeCheckDisc;
    gIGMessageHandlers[182] = GM_vGetPlayerHolePoints;
    gIGMessageHandlers[184] = IG_vGetChallengeName;
    gIGMessageHandlers[185] = IG_vGetChallengeDescription;
    gIGMessageHandlers[183] = GM_vIGMessage183_Empty;
    gIGMessageHandlers[186] = IG_vAcceptOnlineInput;
    gIGMessageHandlers[187] = IG_vBattle_GetNumClubsStart;
    gIGMessageHandlers[188] = IG_vBattle_GetClubAddable;
    gIGMessageHandlers[189] = IG_v_PGATourWin;
    gIGMessageHandlers[190] = IG_v_PGATour_GetCheckInfo;
    gIGMessageHandlers[191] = IG_vPgaTour_GetCurrEventName;
    gIGMessageHandlers[192] = IG_vPlayShotScoreAnimSound;
    gIGMessageHandlers[193] = IG_vPlayIngGameCommentaryRewardSound;
    gIGMessageHandlers[194] = IG_vRewardCommentaryIsPlaying;
    gIGMessageHandlers[195] = GM_vIGMessage195_Return0;
    gIGMessageHandlers[196] = IG_vGetStringSize;
    gIGMessageHandlers[198] = IG_vGetLocalUserIndex;
    gIGMessageHandlers[199] = IG_vShow_Putting_Tip;
    gIGMessageHandlers[200] = IG_vShotClockAction;
    gIGMessageHandlers[201] = IG_vNumRemovableClubsLeft;
    gIGMessageHandlers[202] = IG_vIsGameBreakerOn;
    gIGMessageHandlers[203] = IG_vOnline_CheckPause;
    gIGMessageHandlers[204] = IG_vBattleGolf_ShowClubUI;
    gIGMessageHandlers[205] = IG_vBattleGolf_GetHoleWinner;
    gIGMessageHandlers[206] = IG_IsGamePaused;
    gIGMessageHandlers[207] = IG_vPGATour_EndofHole_message;
    gIGMessageHandlers[208] = IG_vKeypopEnabled;
    gIGMessageHandlers[209] = IG_vGetRealTimeMode;
    gIGMessageHandlers[210] = IG_vGetCurrentPlayerNumberStrokes;
    gIGMessageHandlers[211] = IG_vGetDisqualifiedGolfer;
    gIGMessageHandlers[212] = IG_vLeaderboard_WasCut;
    gIGMessageHandlers[213] = IG_vLeaderboard_PlayerWasCut;
}

// Whether a controller has a player in play (message 110). While a hole is played that takes a player who is
// not waiting, the controller's own or a CPU player; in speed golf on points one who waits counts too. At
// any other time every controller does.
static u8 IG_IsControllerInPlay(int nController) {
    int i;

    if (gSession.nGameType != GAMESTATE_IG_PLAY_HOLE) {
        return 1;
    }
    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (((s8)GOLFERSTATE_GetCurrentState(i) != GS_WAIT || GM_GetModeType() == GM_SpeedGolfPoints_mode) &&
            (nController == PLAYER(i)->Controller || PLR_IsAIPlayer(i))) {
            return 1;
        }
    }
    return 0;
}

// Message 1: how the round is played (IG_ROUND_*).
static void GM_vGetRoundUIKind(MsgArg* pArgs, MsgArg* pResult) {
    if (GM_GetModeType() == GM_SpeedGolf_mode) {
        pResult->i = IG_ROUND_SPEED_GOLF;
        return;
    }
    if (GM_GetModeType() == GM_SpeedGolfMatch_mode || GM_GetModeType() == GM_SpeedGolfPoints_mode) {
        pResult->i = IG_ROUND_TWO_PLAYER_SPEED_GOLF;
        return;
    }
    if (gSession.nSplitScreen != 0) {
        pResult->i = IG_ROUND_SPLIT_SCREEN;
        return;
    }
    pResult->i = IG_ROUND_ONE_VIEW;
}

// Message 2: the name player pArgs[0] goes by, into the string pArgs[1]: the nickname, or the last name of
// a golfer without one ("NA") and of a created golfer. Cedric the Entertainer's last name becomes "CEDRIC".
static void GM_vGetPlayerName(MsgArg* pArgs, MsgArg* pResult) {
    int nGolfer = gSession.nGolfer[pArgs[0].i];

    if (nGolfer >= FIRST_CREATED_GOLFER) {
        strcpy(((MsgString*)pArgs[1].p)->pStr, gGolferTable[nGolfer].lname);
        return;
    }
    if (strcmp(gPlayers[pArgs[0].i].data.nname, "NA") != 0) {
        strcpy(((MsgString*)pArgs[1].p)->pStr, gPlayers[pArgs[0].i].data.nname);
        return;
    }
    if (stricmp(gPlayers[pArgs[0].i].data.lname, "the entertainer") == 0) {
        strcpy(((MsgString*)pArgs[1].p)->pStr, "CEDRIC");
        return;
    }
    strcpy(((MsgString*)pArgs[1].p)->pStr, gPlayers[pArgs[0].i].data.lname);
}

// Message 152: the same, but a last name of more than 10 letters is cut to its first four, except a created
// golfer's, and "CEDRIC" is not used.
static void GM_vGetPlayerShortName(MsgArg* pArgs, MsgArg* pResult) {
    int nGolfer = gSession.nGolfer[pArgs[0].i];
    char szName[32];

    if (nGolfer >= FIRST_CREATED_GOLFER) {
        strcpy(((MsgString*)pArgs[1].p)->pStr, gGolferTable[nGolfer].lname);
        return;
    }
    if (strcmp(gPlayers[pArgs[0].i].data.nname, "NA") != 0) {
        strcpy(((MsgString*)pArgs[1].p)->pStr, gPlayers[pArgs[0].i].data.nname);
        return;
    }
    if (strlen(gPlayers[pArgs[0].i].data.lname) > 10) {
        strcpy(szName, gPlayers[pArgs[0].i].data.lname);
        szName[4] = '\0';
        strcpy(((MsgString*)pArgs[1].p)->pStr, szName);
        return;
    }
    strcpy(((MsgString*)pArgs[1].p)->pStr, gPlayers[pArgs[0].i].data.lname);
}

// Message 174: player pArgs[0]'s first name, into the string pArgs[1].
static void GM_vGetPlayerFirstName(MsgArg* pArgs, MsgArg* pResult) {
    int nGolfer = gSession.nGolfer[pArgs[0].i];

    if (nGolfer >= FIRST_CREATED_GOLFER) {
        strcpy(((MsgString*)pArgs[1].p)->pStr, gGolferTable[nGolfer].fname);
        return;
    }
    strcpy(((MsgString*)pArgs[1].p)->pStr, gPlayers[pArgs[0].i].data.fname);
}

// Message 3: player pArgs[0]'s strokes on hole pArgs[1], or the team's in best ball. An IG_HOLE_* total is in
// points in Stableford.
static void GM_vGetPlayerHoleScore(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[1].i == IG_HOLE_FRONT_NINE) {
        pResult->i = GM_GetPlayerRoundScoreThroughHole(pArgs[0].i, 9);
    } else if (pArgs[1].i == IG_HOLE_BACK_NINE) {
        pResult->i = GM_GetPlayerRoundScore(pArgs[0].i) - GM_GetPlayerRoundScoreThroughHole(pArgs[0].i, 9);
    } else if (pArgs[1].i == IG_HOLE_ROUND) {
        pResult->i = GM_GetPlayerRoundScore(pArgs[0].i);
    } else if (GM_GetModeType() == GM_BestBall_mode) {
        pResult->i = GM_BestBallMode_GetTeamHoleScore((u8)pArgs[0].i, pArgs[1].i);
    } else {
        pResult->i = gPlayers[pArgs[0].i].strokes[pArgs[1].i];
    }
}

// Message 182: the same with the points the mode gave the player for the hole, such as 1 for a hole won in
// match play. The totals are message 3's.
static void GM_vGetPlayerHolePoints(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[1].i == IG_HOLE_FRONT_NINE) {
        pResult->i = GM_GetPlayerRoundScoreThroughHole(pArgs[0].i, 9);
    } else if (pArgs[1].i == IG_HOLE_BACK_NINE) {
        pResult->i = GM_GetPlayerRoundScore(pArgs[0].i) - GM_GetPlayerRoundScoreThroughHole(pArgs[0].i, 9);
    } else if (pArgs[1].i == IG_HOLE_ROUND) {
        pResult->i = GM_GetPlayerRoundScore(pArgs[0].i);
    } else {
        pResult->i = gPlayers[pArgs[0].i].modepoints[pArgs[1].i];
    }
}

// Message 4: the round's course, or an IG_COURSE_* for a compilation or a custom round.
static void GM_vGetCourseIndex(MsgArg* pArgs, MsgArg* pResult) {
    if (gpGame->bRandom18 != 0 || gpGame->bDream18 != 0 || gpGame->nCompilation != 0) {
        pResult->i = IG_COURSE_COMPILATION;
        return;
    }
    if (gpGame->bCustomRound != 0) {
        pResult->i = IG_COURSE_CUSTOM;
        return;
    }
    pResult->i = Game_GetCourse();
}

// Message 5: the hole being played, from 0.
static void GM_vGetCurrentHoleIndex(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_GetCurrentHoleIndex();
}

// Message 6: the player whose turn it is. In the long-drive race both players are up, and the answer goes
// back and forth between them each time it is asked.
static void GM_vGetCurrentGolferIndex(MsgArg* pArgs, MsgArg* pResult) {
    if (GM_GetModeType() == GM_LongDriveRace_mode) {
        pResult->i = gAlternateGolferUp;
        gAlternateGolferUp = 1 - gAlternateGolferUp;
        return;
    }
    pResult->i = gCurrentPlayer;
}

// Message 7: leave the round. It ends once the screen has faded to black, or in practice when the pause menu
// closes. A PGA TOUR round is marked as quit. The online branch never runs: there is no online play.
static void GM_vExitGame(MsgArg* pArgs, MsgArg* pResult) {
    if (GM_GetModeType() == GM_Practice_mode) {
        GUI_SetEndOfGamePending();
    } else {
        gUIState.bFadeToBlack = 1;
    }
    if (GM_GetModeType() == GM_PgaTour_mode) {
        GM_PgaTourSim_SetUserQuit(0, 1);
    }
    if (OnlineGolf_bIsOnlineGame()) {
        STATEFUNC_NotifySkipOrQuit_Empty(6);
        OnlineGolf_OnEndOfGame_Empty(0, 1);
    }
}

// Message 8: close the pause menu. Unless the round is being left, a lesson starts over; when it is, a hole
// waiting to be loaded is dropped.
static void GM_vClosePauseMenu(MsgArg* pArgs, MsgArg* pResult) {
    GUI_PauseMenuClosed();
    if (gUIState.bFadeToBlack == 0) {
        Lessons_RestartLesson();
        return;
    }
    HoleLoader_ResetQueueNextHole();
}

// Message 9: pause the game and its sound and open the pause menu.
static void GM_vPauseGame(MsgArg* pArgs, MsgArg* pResult) {
    gbUnreadPausedWithoutScoreCard = GUI_ScoreCardUp() == 0;
    Gaud_Pause(1);
    GUI_OpenPauseMenu();
}

// Message 10: how many golfers play the round.
static void GM_vGetNumberGolfersPlaying(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gNumPlayersSetUp;
}

// Message 11: the message after a shot has gone from display pArgs[0].
static void GM_vPostShotUIFinished(MsgArg* pArgs, MsgArg* pResult) {
    GUI_PostShotUIFinished(pArgs[0].i);
}

// Message 12: the message after a shot has come up on display pArgs[0].
static void GM_vPostShotUIStart(MsgArg* pArgs, MsgArg* pResult) {
    GUI_PostShotUIStart(pArgs[0].i);
}

// Message 13: the club in player pArgs[0]'s hands.
static void GM_vGetPlayerClubIndex(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gPlayers[pArgs[0].i].club;
}

// Message 14: the kind of shot player pArgs[0] is set for (SHOT_TYPE_*).
static void GM_vGetPlayerShotTypeIndex(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gPlayers[pArgs[0].i].type;
}

// Message 15: player pArgs[0]'s stance (a ShotStance_t).
static void GM_vGetPlayerStanceIndex(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gPlayers[pArgs[0].i].stance;
}

// Message 16: how far player pArgs[0]'s ball is from the pin in yards, as a float.
static void GM_vGetPlayerTargetDistance(MsgArg* pArgs, MsgArg* pResult) {
    pResult->f = GM_GetGolferDistanceToPin(pArgs[0].i);
}

// Message 17: how far, in yards, player pArgs[0] hits club pArgs[2] with kind of shot pArgs[1], as a float.
static void GM_vGetClubDistance(MsgArg* pArgs, MsgArg* pResult) {
    pResult->f = EXPERT_PlrClubDistance(pArgs[0].i, pArgs[1].i, pArgs[2].i);
}

// Message 18: the lie of player pArgs[0]'s ball (a Lie_t, or IG_LIE_ROUGH_OWN_LIE).
static void GM_vGetPlayerCurrentLie(MsgArg* pArgs, MsgArg* pResult) {
    if (gPlayers[pArgs[0].i].ball.nSurface == SURFACE_ROUGH_OWN_LIE) {
        pResult->i = IG_LIE_ROUGH_OWN_LIE;
        return;
    }
    pResult->i = gPlayers[pArgs[0].i].ball.nLie;
}

// Message 19: the lie angle of player pArgs[0]'s ball, which is always 0.
static void GM_vGetPlayerCurrentLieAngle(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gPlayers[pArgs[0].i].ball.nLieAngle;
}

// Message 20: the wind's direction against player pArgs[0]'s aim, in eighths of a turn, as a float.
static void GM_vGetPlayerWindDirection(MsgArg* pArgs, MsgArg* pResult) {
    f32 plrAngle = gPlayers[pArgs[0].i].direction;
    f32 windDir[4];
    f32 fAngle;

    Wind_GetPhysicsWindVelocity(windDir);
    fAngle = atan2f(-windDir[0], windDir[2]) - plrAngle;
    while (fAngle < 0.0f) {
        fAngle += TWOPI;
    }
    while (fAngle > TWOPI) {
        fAngle -= TWOPI;
    }
    pResult->f = 8.0f * (fAngle / TWOPI);
}

// Message 21: the wind's speed in whole miles an hour.
static void GM_vGetPlayerWindSpeed(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = Wind_GetPhysicsWindVelocity(NULL);
}

// Message 22: what the round is scored by (GM_SCORING_*).
static void GM_vGetScoringMethod(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_GetScoringType();
}

// Message 23: the seconds since the last frame of play or the hole's restart, not since the hole began: 0
// during play.
static void GM_vGetElapsedTimeSeconds(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_GetElapsedHoleTime();
}

// Message 24: the points the mode gave player pArgs[0] for hole pArgs[1], such as 1 for a hole won in match
// play.
static void GM_vGetNumberMatchWins(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gPlayers[pArgs[0].i].modepoints[pArgs[1].i];
}

// Message 25: play the hole again from the tee, if the mode allows it. A Play Now challenge starts over,
// and in the long-drive modes the next music track starts.
static void GM_vRestartCurHole(MsgArg* pArgs, MsgArg* pResult) {
    gSession.bReplay = 0;
    gReplayData.bShotSaved = 0;
    EVENT_Trigger(gCurrentPlayer, kEventID_RestartHole, NULL, 0);
    GM_RestartHole();
    if (PlayNow_IsChallengeRunning()) {
        PlayNow_Restart();
    }
    if (GM_GetModeType() == GM_LongDriveRace_mode || GM_GetModeType() == GM_LongDrive_mode) {
        Gaud_RestartMusic();
    }
}

// Message 131: does nothing.
static void GM_vIGMessage131_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 26: the money in player pArgs[0]'s profile, 0 when the profile is not in use.
static void GM_vGetGolferUserMoney(MsgArg* pArgs, MsgArg* pResult) {
    if (gpSaveData[gPlayers[pArgs[0].i].PlayerID].bActive != 1) {
        pResult->i = 0;
        return;
    }
    pResult->i = gpSaveData[gPlayers[pArgs[0].i].PlayerID].nCurrentCash;
}

// Message 27: whether there is nothing more to watch after player pArgs[0]'s shot. Always so unless the
// golfer is reacting, tapping in or taking the ball out of the hole. Then the camera must have played its
// shots out and, if it is on the golfer, the golfer must be done or almost done.
static void GM_vIsPostShotCameraDone(MsgArg* pArgs, MsgArg* pResult) {
    u8 postShotCamDone;
    u8 camTrackingPlayer;
    u8 animPaused;
    u8 isNotReactionAnimation;
    u8 animAlmostDone;

    if (pArgs[0].i >= NUM_PLAYER_SLOTS) {
        pResult->i = 1;
        return;
    }
    postShotCamDone = GolfCamera_IsPostShotCamDone(
            ViewController_GetCameraControl(gPlayers[pArgs[0].i].viewControllerID[0]));
    camTrackingPlayer = GolfCamera_IsCameraTrackingPlayer(
            ViewController_GetCameraControl(gPlayers[pArgs[0].i].viewControllerID[0]));
    animPaused = Character_IsAnimationPaused(gPlayers[pArgs[0].i].pCharacterAnim);
    isNotReactionAnimation = gPlayers[pArgs[0].i].pCharacterAnim->nCurState != CHARANIM_REACTION &&
                       gPlayers[pArgs[0].i].pCharacterAnim->nCurState != CHARANIM_TAP_IN &&
                       gPlayers[pArgs[0].i].pCharacterAnim->nCurState != CHARANIM_REMOVE_BALL;
    animAlmostDone = Character_GetAnimationTimeLeft(gPlayers[pArgs[0].i].pCharacterAnim)
                     < gpCamTuning->fFadeTime;
    if ((postShotCamDone && (!camTrackingPlayer || animPaused || animAlmostDone)) || isNotReactionAnimation) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 28: the par of hole pArgs[0].
static void GM_vScorecardGetPar(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[0].i == IG_HOLE_FRONT_NINE) {
        pResult->i = GM_GetCurrentCourseFront9Par();
    } else if (pArgs[0].i == IG_HOLE_BACK_NINE) {
        pResult->i = GM_GetCurrentCourseBack9Par();
    } else if (pArgs[0].i == IG_HOLE_ROUND) {
        pResult->i = GM_GetCurrentCourseTotalPar(gSession.nTeeSet[pArgs[1].i]);
    } else {
        pResult->i = GM_GetHoleIndexPar(pArgs[0].i);
    }
}

// Message 29: whether the round plays hole pArgs[0].
static void GM_vHoleSelected(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gpGame->bHoleSelected[pArgs[0].i];
}

// Message 30: how many holes player pArgs[0] has won in match play, or skins in Skins.
static void GM_vGetMatchWins(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gPlayers[pArgs[0].i].matchwins;
}

// Message 31: the money player pArgs[0] has won in Skins.
static void GM_vGetSkinWins(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gPlayers[pArgs[0].i].skinwins;
}

// Message 32: the game mode (a GM_ModeType_t).
static void GM_vGetGameModeType(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_GetModeType();
}

// Message 33: player pArgs[0]'s time for the round in speed golf, in seconds with 30 added for each stroke.
static void GM_vGetSpeedGolfTotalTimeScore(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = SpeedGolf_GetTotalTimeScore(pArgs[0].i);
}

// Message 116: a number of a points or target game, picked by pArgs[1], for player pArgs[0]; three of them
// are about target pArgs[0] instead. Choice 13 is no question: the HUD's clock has ten seconds left.
static void GM_vGetModeValue(MsgArg* pArgs, MsgArg* pResult) {
    switch (pArgs[1].i) {
    case 0:
        pResult->i = gPlayers[pArgs[0].i].totalMoney;
        return;
    case 1:
        pResult->i = GameMode12_GetHolePoints(pArgs[0].i);
        return;
    case 2:
        pResult->i = GameMode12_GetRoundPoints(pArgs[0].i);
        return;
    case 3:
        pResult->i = GameMode12_GetShotMultiplier(pArgs[0].i);
        return;
    case 4:
        pResult->i = GameMode12_GetBonusMeter(pArgs[0].i);
        return;
    case 5:
        pResult->i = gPlayers[pArgs[0].i].totalMoney;
        return;
    case 6:
        pResult->i = gPlayers[pArgs[0].i].bonusTimeEarned;
        return;
    case 7:
        pResult->i = gPlayers[pArgs[0].i].bonusBallsHit;
        return;
    case 8:
        pResult->i = gPlayers[pArgs[0].i].ballsHit;
        return;
    case 9:
        pResult->i = GameModeSkillZoneBase_CountGreensHit(pArgs[0].i);
        return;
    case 10:
        pResult->i = gPlayers[pArgs[0].i].longestDrive;
        return;
    case 11:
        pResult->i = gPlayers[pArgs[0].i].totalTargetsHit;
        return;
    case 12:
        pResult->i = gPlayers[pArgs[0].i].bullsEyes;
        return;
    case 13:
        GameModeSkillZoneTimed_TenSecWarning();
        pResult->i = 0;
        return;
    case 14:
        pResult->i = GameModeSkillZoneCapture_GetTargettedRingOwner(pArgs[0].i);
        return;
    case 15:
        pResult->i = GameModeSkillZoneCapture_GetTargettedCapturedRing(pArgs[0].i);
        return;
    case 16:
        pResult->i = GameModeSkillZoneCapture_GetTotalTargetsHit(pArgs[0].i);
        return;
    case 17:
        pResult->i = GameModeSkillZoneCapture_GetRingOwnerFromIndex(pArgs[0].i);
        return;
    case 18:
        pResult->i = GameModeSkillZoneCapture_GetCapturedRingFromIndex(pArgs[0].i);
        return;
    case 19:
        pResult->i = GameModeSkillZoneCapture_GetMadeMoneyFromIndex(pArgs[0].i);
        return;
    case 20:
        pResult->i = gPlayers[pArgs[0].i].horseLetters;
        return;
    case 21:
        pResult->i = GameModeSkillZoneHorse_GetCurrentLeaderRing();
        return;
    case 22:
        pResult->i = gPlayers[pArgs[0].i].bestStreak;
        return;
    case 23:
        pResult->i = gPlayers[pArgs[0].i].targetsStolen;
        return;
    case 24:
        pResult->i = gPlayers[pArgs[0].i].ballsEarned;
        return;
    case 25:
        pResult->i = gPlayers[pArgs[0].i].ballsEarned + SKILLZONETARGETTOTARGET_NUM_BALLS;
        return;
    case 26:
        pResult->i = GameModeSkillZoneHorse_GetLastShotExceeded();
        return;
    case 27:
        pResult->i = GameModeSkillZoneBase_GetCupCount();
        return;
    }
}

// Message 34: how much of a shot's power the lie of player pArgs[0]'s ball leaves, in percent, as a float:
// exact at RECOVERY 100, at less nearer to the surface's average.
static void GM_vGetLiePercentage(MsgArg* pArgs, MsgArg* pResult) {
    pResult->f = 100.0f *
                 (0.01f * (gPlayers[pArgs[0].i].ball.fLieModifier *
                           PLR_GetStat(&gPlayers[pArgs[0].i], ATTR_RECOVERY, ATTR_TOTAL)) +
                  gSurfaceTypes[gPlayers[pArgs[0].i].ball.nSurface].impactV);
}

// Message 35: hole pArgs[0]'s handicap, which the scorecard shows as its rating.
static void GM_vGetHoleRating(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_GetHoleIndexHandicap(pArgs[0].i);
}

// Message 36: the length in yards of hole pArgs[0] from tee set pArgs[1].
static void GM_vGetTeeYardage(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[0].i == IG_HOLE_FRONT_NINE) {
        pResult->i = GM_GetCurrentCourseFront9Yardage(pArgs[1].i);
    } else if (pArgs[0].i == IG_HOLE_BACK_NINE) {
        pResult->i = GM_GetCurrentCourseBack9Yardage(pArgs[1].i);
    } else if (pArgs[0].i == IG_HOLE_ROUND) {
        pResult->i = GM_GetCurrentCourseTotalYardage(pArgs[1].i);
    } else {
        pResult->i = GM_GetHoleIndexTeeDistance(pArgs[0].i, pArgs[1].i);
    }
}

// Message 37: the tee set player pArgs[0] plays from.
static void GM_vGetPlayerTee(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gSession.nTeeSet[pArgs[0].i];
}

// Message 38: the money at stake in Skins.
static void GM_vGetCurrentSkinAmount(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GameModeSkins_CurrentHoleValue();
}

// Message 39: how many skins are at stake.
static void GM_vGetCurrentSkinNum(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GameModeSkins_CurrentHoleNumberSkins();
}

// Message 40: how far off message 34's answer can be, in percent, as a float: the better the golfer's
// RECOVERY, the less.
static void GM_vGetLieModifier(MsgArg* pArgs, MsgArg* pResult) {
    pResult->f = gSurfaceTypes[gPlayers[pArgs[0].i].ball.nSurface].impactV_Modifier *
                 (100.0f - PLR_GetStat(&gPlayers[pArgs[0].i], ATTR_RECOVERY, ATTR_TOTAL));
}

// Message 41: player pArgs[0]'s score against par, or the team's in best ball; in Stableford the points.
static void GM_vGetRelativeScore(MsgArg* pArgs, MsgArg* pResult) {
    switch (GM_GetModeType()) {
    case GM_Stableford_mode:
        pResult->i = GM_GetPlayerRoundScore(pArgs[0].i);
        return;
    case GM_PgaTour_mode:
        pResult->i = GM_PgaTourSim_GetRelativeScoreFromEntrantID(pArgs[0].i, PGA_USER_ENTRANT, 0);
        return;
    case GM_BestBall_mode:
        pResult->i = GM_BestBallMode_GetTeamRelativeScore(pArgs[0].i, 1);
        return;
    default:
        pResult->i = GM_GetGolferRelativeCumulativeScore(pArgs[0].i, 1);
        return;
    }
}

// Message 42: player pArgs[0]'s strokes in round pArgs[1] of the PGA TOUR event; always 0 in any other mode.
static void GM_vGetRoundScore(MsgArg* pArgs, MsgArg* pResult) {
    switch (GM_GetModeType()) {
    case GM_PgaTour_mode:
        pResult->i = GM_PgaTourSim_GetRoundScoreFromEntrantID(pArgs[0].i, PGA_USER_ENTRANT, pArgs[1].i);
        return;
    }
    pResult->i = gPlayers[pArgs[0].i].roundscore[pArgs[1].i];
}

// Message 43: the name of the golfer on row pArgs[0] of the PGA TOUR leaderboard, into the string
// pArgs[1].
static void GM_vLeaderboard_LastName(MsgArg* pArgs, MsgArg* pResult) {
    s32 entrantID = GM_PgaTourSim_GetEntrantIDFromScoreRow(0, pArgs[0].i);
    s32 golferID = GM_PgaTourSim_GetGolferIDFromEntrantID(0, entrantID);

    strcpy(((MsgString*)pArgs[1].p)->pStr, GM_PgaTourSim_GetNameFromGolferID(0, golferID));
}

// Message 44: the place of the golfer on leaderboard row pArgs[0].
static void GM_vLeaderboard_Position(MsgArg* pArgs, MsgArg* pResult) {
    s32 entrantID = GM_PgaTourSim_GetEntrantIDFromScoreRow(0, pArgs[0].i);

    pResult->i = GM_PgaTourSim_GetScoreRankFromEntrantID(0, entrantID);
}

// Message 45: whether the golfer on leaderboard row pArgs[0] shares the place.
static void GM_vLeaderboard_Tied(MsgArg* pArgs, MsgArg* pResult) {
    s32 entrantID = GM_PgaTourSim_GetEntrantIDFromScoreRow(0, pArgs[0].i);

    pResult->i = GM_PgaTourSim_IsEntrantTied(0, entrantID);
}

// Message 46: the score against par of the golfer on leaderboard row pArgs[0].
static void GM_vLeaderboard_Score(MsgArg* pArgs, MsgArg* pResult) {
    int entrantID = GM_PgaTourSim_GetEntrantIDFromScoreRow(0, pArgs[0].i);

    pResult->i = GM_PgaTourSim_GetRelativeScoreFromEntrantID(0, entrantID,
            !GM_PgaTourSim_IsEntrantUser(0, entrantID));
}

// Message 47: how many holes of the round the golfer on leaderboard row pArgs[0] has finished.
static void GM_vLeaderboard_Hole(MsgArg* pArgs, MsgArg* pResult) {
    s32 entrantID = GM_PgaTourSim_GetEntrantIDFromScoreRow(0, pArgs[0].i);

    pResult->i = GM_PgaTourSim_GetCurrentHoleFromEntrantID(0, entrantID);
}

// Message 48: the strokes of the golfer on leaderboard row pArgs[0] in round pArgs[1].
static void GM_vLeaderboard_RoundScore(MsgArg* pArgs, MsgArg* pResult) {
    s32 entrantID = GM_PgaTourSim_GetEntrantIDFromScoreRow(0, pArgs[0].i);

    pResult->i = GM_PgaTourSim_GetRoundScoreFromEntrantID(0, entrantID, pArgs[1].i);
}

// Message 49: the player's place on the leaderboard.
static void GM_vLeaderboard_PlayerPosition(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_PgaTourSim_GetScoreRankFromEntrantID(0, PGA_USER_ENTRANT);
}

// Message 50: whether the player shares that place.
static void GM_vLeaderboard_PlayerTied(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_PgaTourSim_IsEntrantTied(0, PGA_USER_ENTRANT);
}

// Message 51: how many golfers the leaderboard has, 0 outside a PGA TOUR round.
static void GM_vLeaderboard_Entries(MsgArg* pArgs, MsgArg* pResult) {
    if (GM_Currently_PgaTourMode()) {
        pResult->i = GM_PgaTourSim_GetNumEntrants(0);
        return;
    }
    pResult->i = 0;
}

// Message 52: player pArgs[0]'s speed golf score for hole pArgs[1]: the seconds plus 3 a stroke, or in the
// game on points the points after it. Whether the hole gained the player points, which only the game on
// points has, goes into *pArgs[2].
static void GM_vGetSpeedGolfHoleScore(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = SpeedGolf_GetHoleScore(pArgs[0].i, pArgs[1].i, (s32*)pArgs[2].p);
}

// Message 53: the name of player pArgs[0]'s profile, into the string pArgs[1], or "User 1" and so on when
// none is loaded.
static void GM_vGetGolfersUserName(MsgArg* pArgs, MsgArg* pResult) {
    int userID = gPlayers[pArgs[0].i].PlayerID;
    char szName[32];

    if (gFEState.bLoaded[userID] == 0) {
        sprintf(szName, "User %d", userID + 1);
        strcpy(((MsgString*)pArgs[1].p)->pStr, szName);
        return;
    }
    strcpy(((MsgString*)pArgs[1].p)->pStr, gpSaveData[userID].szName);
}

// Message 54: whether player pArgs[0] is a CPU player.
static void GM_vIsGolferCPU(MsgArg* pArgs, MsgArg* pResult) {
    if (PLR_IsAIPlayer(pArgs[0].i)) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 55: the caddie's read of player pArgs[0]'s putt, in feet: how far past or short of the cup to aim
// into *pArgs[1], how far to the side into *pArgs[2]. Both are -999 while there is none and 999 when the
// caddie gave up.
static void GM_vGetPuttHelp(MsgArg* pArgs, MsgArg* pResult) {
    BreakLine_GetCaddyTipInfo(gPlayers[pArgs[0].i].viewControllerID[0], pArgs[1].p, pArgs[2].p);
}

// Entrant nEntrant of the tournament in a player's profile.
static inline PgaTourSim_Entrant_MC_t* Tour_EntrantMC(PlayerNumber_t nPlayer, int nEntrant) {
    return &gpSaveData[nPlayer].tour.field.aEntrants[nEntrant];
}

// Message 56: the prize money of the golfer on leaderboard row pArgs[0].
static void GM_vLeaderboard_Winnings(MsgArg* pArgs, MsgArg* pResult) {
    PlayerNumber_t userID = PLR_1_e;

    pResult->i = Tour_EntrantMC(userID, GM_PgaTourSim_GetEntrantIDFromScoreRow(0, pArgs[0].i))->nWinnings;
}

// Message 57: the player's own prize money, from profile pArgs[0].
static void GM_vLeaderboard_PlayerWinnings(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = &gpSaveData[pArgs[0].i];

    pResult->i = pProfile->tour.field.aEntrants[PGA_USER_ENTRANT].nWinnings;
}

// Message 58: the lesson goes on without waiting for the coach to finish the line.
static void GM_vLessonStopWaiting(MsgArg* pArgs, MsgArg* pResult) {
    Lessons_StopWaiting();
}

// Message 59: the HUD's clock for player pArgs[0] stands at pArgs[1] frames: the time the hole took in speed
// golf, the time left in the timed target game. Other modes don't use it.
static void GM_vReturnTimer(MsgArg* pArgs, MsgArg* pResult) {
    gpGame->pfnSetTimer(pArgs[0].i, pArgs[1].i);
}

// Message 60: whether the round is the demo, as message 64.
static void GM_vQuickScorecard(MsgArg* pArgs, MsgArg* pResult) {
    if (gSession.bDemo != 0) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 61: controller pArgs[0] is plugged in again. A lesson starts over.
static void GM_vControllerReconnected(MsgArg* pArgs, MsgArg* pResult) {
    GUI_OnControllerPresent(pArgs[0].i);
    Lessons_RestartLesson();
}

// Message 62: the same as message 53 for profile slot pArgs[0].
static void GM_vGetSlotUserName(MsgArg* pArgs, MsgArg* pResult) {
    int nSlot = pArgs[0].i;
    char szName[32];

    if (gFEState.bLoaded[nSlot] == 0) {
        sprintf(szName, "User %d", nSlot + 1);
        strcpy(((MsgString*)pArgs[1].p)->pStr, szName);
        return;
    }
    strcpy(((MsgString*)pArgs[1].p)->pStr, gpSaveData[nSlot].szName);
}

// Message 63: how many holes the round plays.
static void GM_vGetNumHolesSelected(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_GetNumHolesInRound();
}

// Message 64: whether the round is the demo.
static void GM_vGetDemoMode(MsgArg* pArgs, MsgArg* pResult) {
    if (gSession.bDemo != 0) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 65: whether a Play Now challenge is being played.
static void GM_vIsPlayNowChallenge(MsgArg* pArgs, MsgArg* pResult) {
    if (PlayNow_IsChallengeRunning()) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 66: whether the game is speed golf against the clock.
static void GM_vIsPlayNowSpeedGolf(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = PlayNow_IsSpeedGolf();
}

// Message 67: the mark to reach for medal pArgs[0] of the Play Now challenge, 0 the lowest to 2 the best; -1
// when it has no such medal.
static void GM_vGetPlayNowMedalMark(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = PlayNow_GetMedalMark(pArgs[0].i);
}

// Message 68: how the player stands in the Play Now challenge, as the number shown against its target.
static void GM_vGetPlayNowScoreToTarget(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = PlayNow_GetScore();
}

// Message 69: show a statistic on the HUD, if one is worth showing.
static void GM_vShowAnalysisTip(MsgArg* pArgs, MsgArg* pResult) {
    int nStat = GUI_ChooseARelevantStatForSPUD();

    if (nStat != GUI_SPUD_NONE) {
        GUI_TriggerSpecialHUD(nStat);
    }
}

// Message 70: player pArgs[0]'s number for statistic pArgs[1] (a GUI_SpecialHudStats_t), as a float.
static void GM_vGetTipStat(MsgArg* pArgs, MsgArg* pResult) {
    pResult->f = GUI_GetSPUDStat(pArgs[0].i, pArgs[1].i);
}

// Message 71: a game option for the pause menu, picked by pArgs[0]. The commentary volume comes as the menu's
// choice: 1 the loudest, 2 off, then 3 to 6 from quiet to loud.
static void GM_vGetOption(MsgArg* pArgs, MsgArg* pResult) {
    switch (pArgs[0].i) {
    case 0:
        if (gSession.options.bVibration != 0) {
            pResult->i = 1;
            return;
        }
        pResult->i = 0;
        return;
    case 1:
        if (gSession.options.bGimmes != 0) {
            pResult->i = 1;
            return;
        }
        pResult->i = 0;
        return;
    case 2:
        pResult->i = (s8)gSession.options.nSfxVolume;
        return;
    case 3:
        switch ((s8)gSession.options.nCommentaryVolume) {
        case 0:
            pResult->i = 2;
            return;
        case 1:
            pResult->i = 3;
            return;
        case 2:
            pResult->i = 4;
            return;
        case 3:
            pResult->i = 5;
            return;
        case 4:
            pResult->i = 6;
            return;
        case 5:
            pResult->i = 1;
            return;
        }
        break;
    case 4:
        if (gSession.options.bMenuOnlyOption1 != 0) {
            pResult->i = 1;
            return;
        }
        pResult->i = 0;
        return;
    case 5:
        if (gSession.options.aOptionFlags[OPTION_NO_WINDY_TEE_PRESHOT] != 0) {
            pResult->i = 1;
            return;
        }
        pResult->i = 0;
        return;
    case 6:
        if (gSession.options.aOptionFlags[OPTION_MENU_ONLY_4] != 0) {
            pResult->i = 1;
            return;
        }
        pResult->i = 0;
        return;
    case 7:
        pResult->i = (s8)gSession.options.nMusicVolume;
        return;
    case 8:
        if (gSession.options.aOptionFlags[OPTION_PUTTING_TIP] != 0) {
            pResult->i = 1;
            return;
        }
        pResult->i = 0;
        return;
    }
}

// Message 72: set game option pArgs[0] to pArgs[1]. The commentary volume is the menu's choice, as in message
// 71. From 5 on the options are not numbered as there.
static void GM_vSetOption(MsgArg* pArgs, MsgArg* pResult) {
    switch (pArgs[0].i) {
    case 0:
        if (pArgs[1].i != 0) {
            Session_SetVibration(&gSession.options, 1);
            return;
        }
        Session_SetVibration(&gSession.options, 0);
        return;
    case 1:
        if (pArgs[1].i != 0) {
            gSession.options.bGimmes = 1;
            return;
        }
        gSession.options.bGimmes = 0;
        return;
    case 2:
        gSession.options.nSfxVolume = pArgs[1].i;
        Gaud_SetSfxLevel(0.2f * (s8)gSession.options.nSfxVolume);
        return;
    case 3:
        switch (pArgs[1].i) {
        case 1:
            gSession.options.nCommentaryVolume = 5;
            break;
        case 2:
            gSession.options.nCommentaryVolume = 0;
            break;
        case 3:
            gSession.options.nCommentaryVolume = 1;
            break;
        case 4:
            gSession.options.nCommentaryVolume = 2;
            break;
        case 5:
            gSession.options.nCommentaryVolume = 3;
            break;
        case 6:
            gSession.options.nCommentaryVolume = 4;
            break;
        }
        Gaud_SetCommentLevel(0.2f * (s8)gSession.options.nCommentaryVolume);
        return;
    case 4:
        if (pArgs[1].i != 0) {
            gSession.options.bMenuOnlyOption1 = 1;
            return;
        }
        gSession.options.bMenuOnlyOption1 = 0;
        return;
    case 5:
        gSession.options.nMusicVolume = pArgs[1].i;
        return;
    }
}

// Message 73: the player whose turn it is gives up the hole.
static void GM_vConcede_Hole(MsgArg* pArgs, MsgArg* pResult) {
    gSession.bReplay = 0;
    GM_GolferConcede_Hole(gCurrentPlayer);
}

// Message 74: the caddie tip window has closed (pArgs[0] 1) or come up (anything else). While it is up the
// HUD is hidden and the swing is held.
static void GM_vReportCaddieTipWindow(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[0].i == 1) {
        GUI_CaddieTipWindowClosed();
        return;
    }
    GUI_ToggleUI(gCurrentPlayer, 0);
    GUI_ToggleTargetInfo(gPlayers[gCurrentPlayer].nUISlot, 0);
    GUI_CaddieTipWindowIsOpen();
}

// Message 75: no more full caddie tips for the profile of the player whose turn it is.
static void GM_vDisableCaddieTips(MsgArg* pArgs, MsgArg* pResult) {
    if (gpSaveData[gPlayers[gCurrentPlayer].PlayerID].bActive != 0) {
        gpSaveData[gPlayers[gCurrentPlayer].PlayerID].bCaddieTipsOff = 1;
    }
}

// Message 76: looks at the card in port pArgs[0], slot pArgs[1] and answers how much space a saved replay
// would still take there, 0 when the card already has the save file or can't be read.
static void GM_vIG_MCMemforReplay(MsgArg* pArgs, MsgArg* pResult) {
    MC_ArgsMemoryRequiredT args;

    args.nPort = pArgs[0].i;
    args.nSlot = pArgs[1].i;
    MC_ConnectCard(args.nPort, args.nSlot);
    MC_SetCurrentFileType(MC_FILETYPE_REPLAY);
    pResult->i = MC_CallActionFnMemoryRequired(&args);
    MC_Disconnect();
}

// Message 77: begins the memory card work: looks at every card.
static void GM_vIG_MCConnect(MsgArg* pArgs, MsgArg* pResult) {
    MC_Connect();
}

// Message 78: ends the memory card work.
static void GM_vIG_MCDisconnect(MsgArg* pArgs, MsgArg* pResult) {
    MC_Disconnect();
}

// Message 79: whether port pArgs[0] has a multitap, which is always 0.
static void GM_vIG_Multitap(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = MC_IsMultitapPluggedIn(pArgs[0].i);
}

// Message 80: whether port pArgs[0], slot pArgs[1] had a memory card when it was last looked at.
static void GM_vIG_MCExists(MsgArg* pArgs, MsgArg* pResult) {
    GolfMemCard_t FEMCard;

    FEMCard = MC_GetMC(pArgs[0].i, pArgs[1].i);
    pResult->i = (FEMCard.uFlags & MC_CARD_PRESENT) != 0;
}

// Message 81: whether the card in port pArgs[0], slot pArgs[1] is formatted.
static void GM_vIG_MCFormatted(MsgArg* pArgs, MsgArg* pResult) {
    GolfMemCard_t FEMCard;

    FEMCard = MC_GetMC(pArgs[0].i, pArgs[1].i);
    pResult->i = (FEMCard.uFlags & MC_CARD_FORMATTED) != 0;
}

// Message 82: the free space on the card in port pArgs[0], slot pArgs[1], in whole sectors.
static void GM_vIG_MCfreeMem(MsgArg* pArgs, MsgArg* pResult) {
    GolfMemCard_t FEMCard;

    FEMCard = MC_GetMC(pArgs[0].i, pArgs[1].i);
    pResult->i = FEMCard.nFreeBlocks;
}

// Message 83: how many replays the card in port pArgs[0], slot pArgs[1] holds, 0 if it can't be read.
static void GM_vIG_MCGetNumReplays(MsgArg* pArgs, MsgArg* pResult) {
    GM_vMCGetNumReplays(pArgs, pResult);
}

// Message 84: send pArgs[0] back to the menu a few frames from now.
static void GM_vIG_MCfunction(MsgArg* pArgs, MsgArg* pResult) {
    gUIDelayedHint.nValue = pArgs[0].i;
    gUIDelayedHint.nFrames = 0;
}

// Message 85: format the card in port pArgs[0], slot pArgs[1]. Answers 0 or an MCError.
static void GM_vIG_MCFormat(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = MC_FormatCard(pArgs[0].i, pArgs[1].i);
}

// Message 86: save the replay to the card in port pArgs[0], slot pArgs[1] as number pArgs[2], or as the
// first free one if that is MC_FIRST_FREE_REPLAY. Answers 0 or why it failed. The ball can't be given spin
// any more.
static void GM_vIG_SaveReplay(MsgArg* pArgs, MsgArg* pResult) {
    MC_ArgsSaveT sArgs;
    s32 nPlayer;

    sArgs.nPort = pArgs[0].i;
    sArgs.nSlot = pArgs[1].i;
    sArgs.nIndex = pArgs[2].i;
    nPlayer = gCurrentPlayer;
    if (nPlayer < NUM_PLAYER_SLOTS) {
        gPlayers[nPlayer].swing.bCanSpin = 0;
    }
    pResult->i = MC_SaveReplay(&sArgs);
}

// Message 87: save the replay over number pArgs[2] on the card in port pArgs[0], slot pArgs[1]. Answers 0 or
// why it failed. The ball can't be given spin any more.
static void GM_vIG_ReplaceReplay(MsgArg* pArgs, MsgArg* pResult) {
    if (gCurrentPlayer < NUM_PLAYER_SLOTS) {
        gPlayers[gCurrentPlayer].swing.bCanSpin = 0;
    }
    pResult->i = MC_ReplaceReplay(pArgs[0].i, pArgs[1].i, pArgs[2].i);
}

// Message 88: whether there is a replay to save and it is of the hole being played.
static void GM_vCurrentReplayValid(MsgArg* pArgs, MsgArg* pResult) {
    if (gReplayData.bShotSaved != 0 && gReplayData.nHole == Game_GetCurHoleNum() &&
        gReplayData.nCourse == Game_GetCourse()) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 89: how many holes of the round are left, this one included.
static void GM_vGetNumHolesRemaining(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_GetNumHolesRemainingInRound();
}

// Message 90: whether player pArgs[0] is aiming with the camera zoomed in on the target.
static void GM_vGetPlayerUIZoomedIn(MsgArg* pArgs, MsgArg* pResult) {
    if ((s8)GOLFERSTATE_GetCurrentState(pArgs[0].i) == GS_ZOOM) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 91: the player has had enough of this practice hole and goes on to the next.
static void GM_vPracticeNextHole(MsgArg* pArgs, MsgArg* pResult) {
    GameModePractice_FinishHole();
}

// Message 92: does nothing.
static void GM_vIGMessage92_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 93: whether player pArgs[0] is setting up a shot and has not started the swing.
static void GM_vGetPlayerShotSetup(MsgArg* pArgs, MsgArg* pResult) {
    int currentState = (s8)GOLFERSTATE_GetCurrentState(pArgs[0].i);

    if ((currentState == GS_SHOT_SETUP || currentState == GS_ZOOM || currentState == GS_ELEVATOR ||
         currentState == GS_KNEE_CAM || currentState == GS_SWING) &&
        gPlayers[pArgs[0].i].swing.state == SW_IDLE_SWING) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 165: whether player pArgs[0] is swinging and has not hit the ball yet.
static void GM_vGetPlayerBackSwing(MsgArg* pArgs, MsgArg* pResult) {
    if (gPlayers[pArgs[0].i].swing.state == SW_BACK_FIGIT_SWING ||
        gPlayers[pArgs[0].i].swing.state == SW_DOWN_SWING ||
        gPlayers[pArgs[0].i].swing.state == SW_BACK_SWING) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 94: the player stops after LESSON_PUTT.
static void GM_vLessonsQuit(MsgArg* pArgs, MsgArg* pResult) {
    Lessons_ChooseQuit();
}

// Message 95: the player goes on to LESSON_HOOK after LESSON_PUTT.
static void GM_vLessonsContinue(MsgArg* pArgs, MsgArg* pResult) {
    Lessons_ChooseContinue();
}

// Message 96: who plays player pArgs[0]: a controller, or the CPU (PLR_CONTROLLER_AI_e).
static void GM_vGetGolferController(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gPlayers[pArgs[0].i].Controller;
}

// Message 97: the HUD's clock has run out, in a target game or in speed golf.
static void GM_vTimerOut(MsgArg* pArgs, MsgArg* pResult) {
    if (GM_Currently_SkillZoneMode()) {
        GameModeSkillZoneBase_TimerOut();
        return;
    }
    SpeedGolf_TimerOut();
}

// Message 98: whether player pArgs[0] has the camera raised for a look over the hole.
static void GM_vGetPlayerUIElevator(MsgArg* pArgs, MsgArg* pResult) {
    if ((s8)GOLFERSTATE_GetCurrentState(pArgs[0].i) == GS_ELEVATOR) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 99: who won the round of speed golf, or -1 for nobody, and the prize money into *pArgs[0]. Asking
// is what pays the prize.
static void GM_vGetSpeedGolfWinner(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = SpeedGolf_GetWinner((s32*)pArgs[0].p);
}

// Message 100: whether the round is all 18 holes.
static void GM_vFullRound(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_FullRoundOfGolf();
}

// Message 101: the scores to beat on this course for speed golf's $1,000, $2,500 and $5,000 prizes, into
// *pArgs[0], *pArgs[1] and *pArgs[2].
static void GM_vGetSpeedGolfPrizeScores(MsgArg* pArgs, MsgArg* pResult) {
    SpeedGolf_GetPrizeScores((s32*)pArgs[0].p, (s32*)pArgs[1].p, (s32*)pArgs[2].p);
}

// Message 102: how many holes are left after this one in the Play Now challenge and those that follow it in
// its group.
static void GM_vGetChallengeHolesLeft(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = PlayNow_GetHolesLeft();
}

// Message 103: does nothing.
static void GM_vIGMessage103_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 104: does nothing.
static void GM_vIGMessage104_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 105: the name and the description of the calendar event or Play Now challenge being played, into
// the strings pArgs[0] and pArgs[1].
static void GM_vGetEventNameAndText(MsgArg* pArgs, MsgArg* pResult) {
    s32 nDay;

    if (GM_Currently_RealtimeMode()) {
        strcpy(((MsgString*)pArgs[0].p)->pStr,
               GameModeDriverRTE_GetName(GM_RealtimeMode_GetSelectedEvent(&nDay)));
        strcpy(((MsgString*)pArgs[1].p)->pStr,
               GameModeDriverRTE_GetDescription(GM_RealtimeMode_GetSelectedEvent(&nDay)));
        return;
    }
    strcpy(((MsgString*)pArgs[0].p)->pStr, PlayNow_GetGroupName(PlayNow_GetCurrentGroup()));
    strcpy(((MsgString*)pArgs[1].p)->pStr, PlayNow_GetGroupDescription(PlayNow_GetCurrentGroup()));
}

// Message 106: play menu sound pArgs[1]. pArgs[0] makes no difference.
static void GM_vPlayUISound(MsgArg* pArgs, MsgArg* pResult) {
    Gaud_PlayGameUISound(pArgs[0].i, pArgs[1].i);
}

// Message 107: two-player speed golf's names, into the strings pArgs[0] and pArgs[2], and points, into
// *pArgs[1] and *pArgs[3]. Answers which player gained points on this hole, or -1 for neither.
static void GM_vGetSpeedGolfPoints(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = SpeedGolfPoints_GetNamesAndPoints(((MsgString*)pArgs[0].p)->pStr, (s32*)pArgs[1].p,
                             ((MsgString*)pArgs[2].p)->pStr, (s32*)pArgs[3].p);
}

// Message 108: the next hole of the round, or -1 after the last, with its par into *pArgs[0] and its length
// from player 0's tees into *pArgs[1].
static void GM_vGM_NextHoleDetails(MsgArg* pArgs, MsgArg* pResult) {
    int holeIndex;
    s32 par = 0;
    s32 yardage = 0;

    holeIndex = GM_GetNextSelectedHole();

    if (holeIndex != -1) {
        par = GM_GetHoleIndexPar(holeIndex);
        yardage = GM_GetHoleIndexTeeDistance(holeIndex, gSession.nTeeSet[0]);
    }
    pResult->i = holeIndex;
    *(s32*)pArgs[0].p = par;
    *(s32*)pArgs[1].p = yardage;
}

// Message 109: player 0's speed golf score so far, with this hole's seconds, strokes and score into
// *pArgs[1], *pArgs[2] and *pArgs[3]. The string pArgs[0] makes no difference.
static void GM_vGetSpeedGolfRoundScore(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = SpeedGolf_GetRoundScore(((MsgString*)pArgs[0].p)->pStr, (s32*)pArgs[1].p, (s32*)pArgs[2].p,
                             (s32*)pArgs[3].p);
}

// Message 110: whether controller pArgs[0] has a player in play and so may use the menu.
static void GM_vCanControllerUseMenu(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = IG_IsControllerInPlay(pArgs[0].i);
}

// Message 111: look at the card in port pArgs[0], slot pArgs[1] again, so that the answers about it are
// fresh.
static void GM_vIG_MCLookAtCard(MsgArg* pArgs, MsgArg* pResult) {
    MC_ConnectCard(pArgs[0].i, pArgs[1].i);
    MC_Disconnect();
}

// Message 112: the same as message 76.
static void GM_vIG_ReplaySpaceNeeded(MsgArg* pArgs, MsgArg* pResult) {
    MC_ArgsMemoryRequiredT pos;

    pos.nPort = pArgs[0].i;
    pos.nSlot = pArgs[1].i;
    MC_ConnectCard(pos.nPort, pos.nSlot);
    MC_SetCurrentFileType(MC_FILETYPE_REPLAY);
    pResult->i = MC_CallActionFnMemoryRequired(&pos);
    MC_Disconnect();
}

// Message 113: the pause menu has closed: the sound goes on, and unless the screen is fading out the game
// does too and a lesson starts over.
static void GM_vPauseMenuClosed(MsgArg* pArgs, MsgArg* pResult) {
    Gaud_Pause(0);
    GUI_PauseMenuClosed();
    if (gUIState.bFadeToBlack == 0) {
        Lessons_RestartLesson();
    }
}

// Message 114: a short cheer from the crowd.
static void GM_vQuickCheer(MsgArg* pArgs, MsgArg* pResult) {
    Gaud_FireQuickCheer();
}

// Message 115: always answers 0.
static void GM_vIGMessage115_Return0(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = 0;
}

// Message 117: what player pArgs[0]'s last shot hit and earned in a points or target game, picked by
// pArgs[2]. Choice 0 makes the list of surfaces hit that 1 to 3 then answer about; pArgs[1] is the entry.
static void GM_vGetTargetShotInfo(MsgArg* pArgs, MsgArg* pResult) {
    switch (pArgs[2].i) {
    case 0:
        GameMode12_ListScoredSurfaces(pArgs[0].i);
        return;
    case 1:
        pResult->i = GameMode12_GetNumScoredSurfaces(pArgs[0].i);
        return;
    case 2:
        pResult->i = GameMode12_GetScoredSurface(pArgs[0].i, pArgs[1].i);
        return;
    case 3:
        pResult->i = GameMode12_GetScoredSurfaceHits(pArgs[0].i, pArgs[1].i);
        return;
    case 4:  // the points it earned
        pResult->i = GameModeSkillZoneBase_GetShotEarned(pArgs[0].i);
        return;
    case 5:  // the seconds it earned
        pResult->i = GameModeSkillZoneBase_GetTimeEarned(pArgs[0].i);
        return;
    case 6:  // the extra balls it earned
        pResult->i = GameModeSkillZoneBase_GetExtraBallsEarned(pArgs[0].i);
        return;
    case 7:  // the bonus multiplier
        pResult->i = GameModeSkillZoneBase_GetDriveMultiplier(pArgs[0].i);
        return;
    }
}

// Message 118: how many times player pArgs[0] has scored on this hole in a points or target game (pArgs[1] 0,
// the only choice).
static void GM_vGetTargetHoleStat(MsgArg* pArgs, MsgArg* pResult) {
    switch (pArgs[1].i) {
    case 0:
        pResult->i = gPlayers[pArgs[0].i].holeCollisions[GM_GetCurrentHoleIndex()];
        return;
    }
}

// Message 171: whether the game is set up as a demo.
static void GM_vIsDemoSetup(MsgArg* pArgs, MsgArg* pResult) {
    if (gSession.uFlags & SESSION_DEMO_SETUP) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 120: whether the hole is stopped until an unplugged controller is back. It never is: nothing stops
// it that way.
static void GM_vIsPausedForController(MsgArg* pArgs, MsgArg* pResult) {
    if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE
        && (gSession.nPaused == SESSION_PAUSED_FOR_CONTROLLER || gSession.nPaused == 3)) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 121: the HUD's shot clock has run out in a target game.
static void GM_vShotClockOut(MsgArg* pArgs, MsgArg* pResult) {
    if (GM_Currently_SkillZoneMode()) {
        GameModeSkillZoneBase_ShotClockOut();
    }
}

// Message 122: does nothing.
static void GM_vIGMessage122_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 123: the length of the string pArgs[0].
static void GM_vGetStringLength(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = strlen(((MsgString*)pArgs[0].p)->pStr);
}

// Message 124: who holds place pArgs[2] (0 to 4) for record pArgs[1] (a HSR_RecordTypes_t), into the string
// pArgs[3]: in table pArgs[0], an IG_RECORDS_*, or else in the course's. The target, target-to-target and
// timed target games and the long-drive contest have the hole's own table instead of the course's.
static void GM_vGetRecordName(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[0].i == IG_RECORDS_HOLE_CONTEST) {
        sprintf(((MsgString*)pArgs[3].p)->pStr, "%s", HoleContest_GetPlaceName(pArgs[2].i));
        return;
    }
    if (pArgs[0].i == IG_RECORDS_ALL_TIME) {
        sprintf(((MsgString*)pArgs[3].p)->pStr, "%s",
                gSession.aAllTimeRecords[pArgs[1].i][pArgs[2].i].szName);
        return;
    }
    if (GM_GetModeType() == GM_SkillZoneTarget_mode) {
        sprintf(((MsgString*)pArgs[3].p)->pStr, "%s",
                gSession.aSkillZoneRecords[Game_GetCurHoleNum()][SZ_RECORDS_TARGET][pArgs[2].i].szName);
        return;
    }
    if (GM_GetModeType() == GM_SkillZoneTargetToTarget_mode) {
        sprintf(((MsgString*)pArgs[3].p)->pStr, "%s",
                gSession.aSkillZoneRecords[Game_GetCurHoleNum()][SZ_RECORDS_TARGET_TO_TARGET][pArgs[2].i]
                        .szName);
        return;
    }
    if (GM_GetModeType() == GM_SkillZoneTimed_mode) {
        sprintf(((MsgString*)pArgs[3].p)->pStr, "%s",
                gSession.aSkillZoneRecords[Game_GetCurHoleNum()][SZ_RECORDS_TIMED][pArgs[2].i].szName);
        return;
    }
    if (GM_GetModeType() == GM_LongDrive_mode && GameMode22_GetVariant() == LONGDRIVE_VARIANT_TOTAL) {
        sprintf(((MsgString*)pArgs[3].p)->pStr, "%s",
                gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                        Game_GetCurHoleNum())][LONGDRIVE_VARIANT_TOTAL][pArgs[2].i].szName);
        return;
    }
    if (GM_GetModeType() == GM_LongDrive_mode && GameMode22_GetVariant() == LONGDRIVE_VARIANT_BEST) {
        sprintf(((MsgString*)pArgs[3].p)->pStr, "%s",
                gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                        Game_GetCurHoleNum())][LONGDRIVE_VARIANT_BEST][pArgs[2].i].szName);
        return;
    }
    sprintf(((MsgString*)pArgs[3].p)->pStr, "%s",
            gSession.aCourseRecord[Game_GetCourse()].aRecord[pArgs[1].i][pArgs[2].i].szName);
}

// Message 125: the record whose holder message 124 names, asked for with the same values. For the hole
// contest it is the length of the drive or the distance to the pin, or -1 for a player without a result.
static void GM_vGetRecordScore(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[0].i == IG_RECORDS_HOLE_CONTEST) {
        pResult->i = HoleContest_GetPlaceDistance(pArgs[2].i);
        return;
    }
    if (pArgs[0].i == IG_RECORDS_ALL_TIME) {
        pResult->i = gSession.aAllTimeRecords[pArgs[1].i][pArgs[2].i].nValue;
        return;
    }
    if (GM_GetModeType() == GM_SkillZoneTarget_mode) {
        pResult->i = gSession.aSkillZoneRecords[Game_GetCurHoleNum()][SZ_RECORDS_TARGET][pArgs[2].i].nValue;
        return;
    }
    if (GM_GetModeType() == GM_SkillZoneTargetToTarget_mode) {
        pResult->i = gSession.aSkillZoneRecords[Game_GetCurHoleNum()][SZ_RECORDS_TARGET_TO_TARGET][pArgs[2].i]
                             .nValue;
        return;
    }
    if (GM_GetModeType() == GM_SkillZoneTimed_mode) {
        pResult->i = gSession.aSkillZoneRecords[Game_GetCurHoleNum()][SZ_RECORDS_TIMED][pArgs[2].i].nValue;
        return;
    }
    if (GM_GetModeType() == GM_LongDrive_mode && GameMode22_GetVariant() == LONGDRIVE_VARIANT_TOTAL) {
        pResult->i = gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                Game_GetCurHoleNum())][LONGDRIVE_VARIANT_TOTAL][pArgs[2].i].nValue;
        return;
    }
    if (GM_GetModeType() == GM_LongDrive_mode && GameMode22_GetVariant() == LONGDRIVE_VARIANT_BEST) {
        pResult->i = gSession.aLongDriveRecords[GameMode22_GetHoleRecordIndex(
                Game_GetCurHoleNum())][LONGDRIVE_VARIANT_BEST][pArgs[2].i].nValue;
        return;
    }
    pResult->i = gSession.aCourseRecord[Game_GetCourse()].aRecord[pArgs[1].i][pArgs[2].i].nValue;
}

// Message 126: the number pArgs[0] with a comma every three digits, into the string pArgs[1].
static void GM_vFormatWithCommas(MsgArg* pArgs, MsgArg* pResult) {
    UI_GetMoneyString(pArgs[0].i, ((MsgString*)pArgs[1].p)->pStr);
}

// Message 127: a number of the money screen at the end of the round for player pArgs[0], picked by pArgs[1]:
// the points, the total, what each multiplier and each kind of prize added (0 to 15), the money there was
// before (16), and the multipliers themselves (100 to 104).
static void GM_vGetWrapupData(MsgArg* pArgs, MsgArg* pResult) {
    PlayerNumber_t userID;
    int tourCard;

    switch (pArgs[1].i) {
    case 0:
        pResult->i = gPlayers[pArgs[0].i].money.baseMoneyThisCourse;
        return;
    case 2:
        pResult->i = gPlayers[pArgs[0].i].money.courseModMoneyThisCourse;
        return;
    case 4:
        pResult->i = gPlayers[pArgs[0].i].money.teeModMoneyThisCourse;
        return;
    case 3:
        pResult->i = gPlayers[pArgs[0].i].money.pinModMoneyThisCourse;
        return;
    case 6:
        pResult->i = gPlayers[pArgs[0].i].money.sideGamesMoneyThisCourse;
        return;
    case 5:
        pResult->i = gPlayers[pArgs[0].i].money.tourCardMoneyThisCourse;
        return;
    case 1:
        pResult->i = gPlayers[pArgs[0].i].money.totalMoneyThisCourse;
        return;
    case 7:
        pResult->i = gPlayers[pArgs[0].i].money.wagerMoneyThisCourse;
        return;
    case 8:
        pResult->i = gPlayers[pArgs[0].i].money.totalBonusMoneyThisCourse;
        return;
    case 9:
        pResult->i = gPlayers[pArgs[0].i].money.tournMoneyThisCourse;
        return;
    case 10:
        pResult->i = gPlayers[pArgs[0].i].money.trophyBallMoneyThisCourse;
        return;
    case 11:
        pResult->i = gPlayers[pArgs[0].i].money.worldTourPurseMoneyThisCourse;
        return;
    case 12:
        pResult->i = gPlayers[pArgs[0].i].money.marginBonusMoneyThisCourse;
        return;
    case 13:
        pResult->i = gPlayers[pArgs[0].i].money.matchPlayMoneyThisCourse;
        return;
    case 14:
        pResult->i = gPlayers[pArgs[0].i].money.skinsMoneyThisCourse;
        return;
    case 15:
        pResult->i = gPlayers[pArgs[0].i].money.specialsMoneyThisCourse;
        return;
    case 16:
        userID = gPlayers[pArgs[0].i].PlayerID;
        if (gpSaveData[userID].bActive != 1) {
            pResult->i = 0;
            return;
        }
        pResult->i = gpSaveData[userID].nCurrentCash - gPlayers[pArgs[0].i].money.totalMoneyThisCourse;
        return;
    case 100:  // the course's multiplier, less one
        pResult->i = (s32)GM_Earnings_GetCourseModifier() - 1;
        return;
    case 102:  // the tees' multiplier, as its place among the three
        switch (gSession.nTeeSet[pArgs[0].i]) {
        case 0:
            pResult->i = 2;
            return;
        case 1:
            pResult->i = 1;
            return;
        case 2:
            pResult->i = 0;
            return;
        case 3:
            pResult->i = 1;
            return;
        }
        break;
    case 101:  // the hole's pin position
        switch (gpGame->nPinSet[GM_GetCurrentHoleIndex()]) {
        case 0:
            pResult->i = 0;
            return;
        case 1:
            pResult->i = 1;
            return;
        case 2:
            pResult->i = 2;
            return;
        case 3:
            pResult->i = 3;
            return;
        }
        break;
    case 103:  // the TOUR card's multiplier, in percent
        userID = gPlayers[pArgs[0].i].PlayerID;
        if (gpSaveData[userID].bActive != 1) {
            pResult->i = 0;
            return;
        }
        switch (gpSaveData[userID].nTourCardLevel) {
        case 0:
        case 1:
            tourCard = EARN_MULT_TOUR;
            break;
        case 2:
            tourCard = EARN_MULT_TOUR + 1;
            break;
        case 3:
            tourCard = EARN_MULT_TOUR + 2;
            break;
        case 4:
            tourCard = EARN_MULT_TOUR + 3;
            break;
        case 5:
            tourCard = EARN_MULT_TOUR + 4;
            break;
        case 6:
            tourCard = EARN_MULT_TOUR + 5;
            break;
        }
        GameMode4_IsEventRunning();
        pResult->i = gEarningsTable.aMult[tourCard];
        return;
    case 104:  // the TOUR card's level, where having none counts as 1
        userID = gPlayers[pArgs[0].i].PlayerID;
        if (gpSaveData[userID].bActive != 1) {
            pResult->i = 0;
            return;
        }
        switch (gpSaveData[userID].nTourCardLevel) {
        case 0:
        case 1:
            tourCard = 1;
            break;
        case 2:
            tourCard = 2;
            break;
        case 3:
            tourCard = 3;
            break;
        case 4:
            tourCard = 4;
            break;
        case 5:
            tourCard = 5;
            break;
        case 6:
            tourCard = 6;
            break;
        }
        GameMode4_IsEventRunning();
        pResult->i = tourCard;
        return;
    case 200:  // 2 if a tournament, an event, a mode or a trophy ball paid anything, else 1
        if (gPlayers[pArgs[0].i].money.tournMoneyThisCourse != 0
            || gPlayers[pArgs[0].i].money.trophyBallMoneyThisCourse != 0 ||
            gPlayers[pArgs[0].i].money.worldTourPurseMoneyThisCourse != 0
                    || gPlayers[pArgs[0].i].money.marginBonusMoneyThisCourse != 0 ||
            gPlayers[pArgs[0].i].money.matchPlayMoneyThisCourse != 0
                    || gPlayers[pArgs[0].i].money.skinsMoneyThisCourse != 0 ||
            gPlayers[pArgs[0].i].money.specialsMoneyThisCourse != 0) {
            pResult->i = 2;
            return;
        }
        pResult->i = 1;
        break;
    }
}

// Message 128: who holds place pArgs[2] for record pArgs[1] of all time (pArgs[0] IG_RECORDS_ALL_TIME) or of
// the course, into the string pArgs[3], with its length.
static void GM_vGetRecordHolderName(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[0].i == IG_RECORDS_ALL_TIME) {
        sprintf(((MsgString*)pArgs[3].p)->pStr, "%s",
                gSession.aAllTimeRecords[pArgs[1].i][pArgs[2].i].szName);
    } else {
        sprintf(((MsgString*)pArgs[3].p)->pStr, "%s",
                gSession.aCourseRecord[Game_GetCourse()].aRecord[pArgs[1].i][pArgs[2].i]);
    }
    ((MsgString*)pArgs[3].p)->nLen = strlen(((MsgString*)pArgs[3].p)->pStr);
}

// Message 129: the record whose holder message 128 names, asked for with the same values.
static void GM_vGetRecordValue(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[0].i == IG_RECORDS_ALL_TIME) {
        pResult->i = gSession.aAllTimeRecords[pArgs[1].i][pArgs[2].i].nValue;
        return;
    }
    pResult->i = gSession.aCourseRecord[Game_GetCourse()].aRecord[pArgs[1].i][pArgs[2].i].nValue;
}

// Message 130: how far player pArgs[0]'s ball is from the pin, in yards, as a float.
static void GM_vGetYardsToPin(MsgArg* pArgs, MsgArg* pResult) {
    pResult->f = GameAnalysis_GetCurrentDistanceToPin(pArgs[0].i);
}

// Message 132: entry pArgs[0] of the list of this hole's events in speed golf on points: the player into
// *pArgs[1] and the event into *pArgs[2], which is -1 past the end of the list.
static void GM_vGetSpeedGolfLogEntry(MsgArg* pArgs, MsgArg* pResult) {
    gSpeedGolfLogCycle++;
    if (gSpeedGolfLogCycle > 10) {
        gSpeedGolfLogCycle = -1;
    }
    *(s32*)pArgs[1].p = 0;
    *(s32*)pArgs[2].p = gSpeedGolfLogCycle;
    if (pArgs[0].i < 0 || pArgs[0].i >= gSpeedGolfEventLogCount) {
        *(s32*)pArgs[1].p = 0;
        *(s32*)pArgs[2].p = -1;
        return;
    }
    *(s32*)pArgs[1].p = gSpeedGolfEventLog[pArgs[0].i].nPlayer;
    *(s32*)pArgs[2].p = gSpeedGolfEventLog[pArgs[0].i].nEvent;
}

// Message 133: always answers 7.
static void GM_vIGMessage133_Return7(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = 7;
}

// Message 134: whether anyone has won a hole contest, this round (pArgs[0] 0) or since the game was switched
// on (1).
static void GM_vGetHoleContestWon(MsgArg* pArgs, MsgArg* pResult) {
    switch (pArgs[0].i) {
    case 0:
        if (HoleContest_IsWonThisRound()) {
            pResult->i = 1;
            return;
        }
        pResult->i = 0;
        return;
    case 1:
        pResult->i = HoleContest_HasBeenWon();
        return;
    }
}

// Message 135: whether the round is a ladder event.
static void GM_vIsLadderEvent(MsgArg* pArgs, MsgArg* pResult) {
    if (GameMode4_IsEventRunning()) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 136: a random number.
static void GM_vGetRandInt(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = Misc_RandFunc(RANDOM_PRESENTATION);
}

// Message 137: always answers 0.
static void GM_vIGMessage137_Return0(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = 0;
}

// Message 138: does nothing.
static void GM_vIGMessage138_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 139: always puts 2 into *pArgs[0] and 1 into *pArgs[1].
static void GM_vIGMessage139_Return2And1(MsgArg* pArgs, MsgArg* pResult) {
    *(s32*)pArgs[0].p = 2;
    *(s32*)pArgs[1].p = 1;
}

// Message 140: always answers 2.
static void GM_vIGMessage140_Return2(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = 2;
}

// Message 141: puts pArgs[0] into *pArgs[1] and 0 into *pArgs[2].
static void GM_vIGMessage141_ReturnArg(MsgArg* pArgs, MsgArg* pResult) {
    *(s32*)pArgs[1].p = pArgs[0].i;
    *(s32*)pArgs[2].p = 0;
}

// Message 142: letter pArgs[0] of the alphabet, counted from 0, into the string pArgs[2].
static void GM_vGetLetter(MsgArg* pArgs, MsgArg* pResult) {
    GM_vFEGetLetter(pArgs, pResult);
}

// Message 143: what is wrong with the card in port pArgs[0], slot pArgs[1], 1 or 0 for each: its sectors
// aren't 8 KB (*pArgs[2]), its characters are another language's (*pArgs[3]), it isn't a memory card
// (*pArgs[4]), reading it failed (*pArgs[5]) and it must be formatted (*pArgs[6]).
static void GM_vIG_MCGetCardErrors(MsgArg* pArgs, MsgArg* pResult) {
    GolfMemCard_t FEMCard;

    FEMCard = MC_GetMC(pArgs[0].i, pArgs[1].i);
    if (FEMCard.nSectorSize != MC_SECTOR_SIZE) {
        *(s32*)pArgs[2].p = 1;
    } else {
        *(s32*)pArgs[2].p = 0;
    }
    if (FEMCard.uFlags & MC_CARD_ENCODING) {
        *(s32*)pArgs[3].p = 1;
    } else {
        *(s32*)pArgs[3].p = 0;
    }
    if (FEMCard.uFlags & MC_CARD_WRONGDEVICE) {
        *(s32*)pArgs[4].p = 1;
    } else {
        *(s32*)pArgs[4].p = 0;
    }
    if (FEMCard.uFlags & MC_CARD_IOERROR) {
        *(s32*)pArgs[5].p = 1;
    } else {
        *(s32*)pArgs[5].p = 0;
    }
    if (FEMCard.uFlags & MC_CARD_BROKEN) {
        *(s32*)pArgs[6].p = 1;
        return;
    }
    *(s32*)pArgs[6].p = 0;
}

// Message 144: the name of the course for the round's screens, into the string pArgs[1]: a custom round's own
// name, Random 18, Dream 18, a region's name, or the course's. The demo shows the course's for a custom round
// too.
static void GM_vGetCourseHoleName(MsgArg* pArgs, MsgArg* pResult) {
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && gpGame->bCustomRound != 0) {
        if (gpGame->nCurCourse == COURSE_SKILLZ || GM_GetCurrentHoleIndex() >= 15) {
            strcpy(((MsgString*)pArgs[1].p)->pStr, "Sherwood CC");
            return;
        }
        strcpy(((MsgString*)pArgs[1].p)->pStr, gCourseNames[gpGame->nCurCourse]);
        return;
    }
    if (gpGame->bCustomRound != 0) {
        strcpy(((MsgString*)pArgs[1].p)->pStr,
               gpSaveData[gpGame->nSaveSlot].aSavedRound[gpGame->nCustomRound].szName);
        return;
    }
    if (gpGame->bRandom18 != 0) {
        strcpy(((MsgString*)pArgs[1].p)->pStr, "Random 18");
        return;
    }
    if (gpGame->bDream18 != 0) {
        strcpy(((MsgString*)pArgs[1].p)->pStr, "Dream 18");
        return;
    }
    if (gpGame->nCompilation != 0) {
        switch (gpGame->nCompilation + (COURSE_COMPILATION_1 - COMPILATION_1)) {
        case COURSE_COMPILATION_1:
            strcpy(((MsgString*)pArgs[1].p)->pStr, "US Northwest");
            return;
        case COURSE_COMPILATION_2:
            strcpy(((MsgString*)pArgs[1].p)->pStr, "US Southwest");
            return;
        case COURSE_COMPILATION_3:
            strcpy(((MsgString*)pArgs[1].p)->pStr, "US East");
            return;
        case COURSE_COMPILATION_4:
            strcpy(((MsgString*)pArgs[1].p)->pStr, "Europe");
            return;
        case COURSE_COMPILATION_5:
            strcpy(((MsgString*)pArgs[1].p)->pStr, "Pacific");
            return;
        case COURSE_COMPILATION_6:
            strcpy(((MsgString*)pArgs[1].p)->pStr, "S. Hemisphere");
            return;
        default:
            strcpy(((MsgString*)pArgs[1].p)->pStr, "");
            return;
        }
    }
    if (gpGame->nCurCourse == COURSE_SKILLZ || GM_GetCurrentHoleIndex() >= 15) {
        strcpy(((MsgString*)pArgs[1].p)->pStr, "Sherwood CC");
        return;
    }
    strcpy(((MsgString*)pArgs[1].p)->pStr, gCourseNames[gpGame->nCurCourse]);
}

// Message 145: hold the HUD's waiting messages back (pArgs[0] not 0), or let them show.
static void GM_vSetMessageQueHeld(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[0].i != 0) {
        GUI_SetMessageQueHeld(1);
        return;
    }
    GUI_SetMessageQueHeld(0);
}

// Message 146: how many more files the card in port pArgs[0], slot pArgs[1] can take.
static void GM_vIG_MCFreeFiles(MsgArg* pArgs, MsgArg* pResult) {
    GolfMemCard_t card;

    card = MC_GetMC(pArgs[0].i, pArgs[1].i);
    pResult->i = card.nFreeFiles;
}

// Message 147: does nothing.
static void GM_vIGMessage147_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 148: whether the player whose turn it is may give up the hole: not while the message after the shot
// is up, and not once the hole is over or the player's ball is in the cup.
static void GM_vAllowConcede(MsgArg* pArgs, MsgArg* pResult) {
    if (GUI_IsPostShotUIAnimating(gCurrentPlayer)) {
        pResult->i = 0;
        return;
    }
    if (gpGame->pfnHoleFinished(gCurrentPlayer, 1)) {
        pResult->i = 0;
        return;
    }
    if (gPlayers[gCurrentPlayer].ball.nLie == LIE_INCUP_e) {
        pResult->i = 0;
        return;
    }
    pResult->i = 1;
}

// Message 149: end the round and reset the console.
static void IG_vEndGameLoop(MsgArg* pArgs, MsgArg* pResult) {
    gSession.nExitMode = EXITMODE_RESET;
}

// Message 150: how close to the pin the hole contest's winner is (a HOLECONTEST_SHOT_*).
static void IG_vHoleContest_GetWinnerShotKind(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = HoleContest_GetWinnerShotKind();
}

// Message 151: the game's title, which the string pArgs[0] is pointed at.
static void GM_vIG_GetGameName(MsgArg* pArgs, MsgArg* pResult) {
    ((MsgString*)pArgs[0].p)->pStr = "TIGER WOODS PGA TOUR\xAE 2004";
}

// Message 153: does nothing.
static void GM_vIGMessage153_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 154: whether the event is played online, which is always 0.
static void GM_vIsOnlineEvent(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = 0;
}

// Message 155: whether the game's save on the card in port pArgs[0], slot pArgs[1] is damaged.
static void GM_vIG_MCIsSaveCorrupt(MsgArg* pArgs, MsgArg* pResult) {
    GM_vMCIsSaveCorrupt(pArgs, pResult);
}

// Message 156: delete the game's save from the card in port pArgs[0], slot pArgs[1]. Answers 1, or an MCError
// if it failed.
static void GM_vIG_MCDeleteSave(MsgArg* pArgs, MsgArg* pResult) {
    GM_vMCDeleteSave(pArgs, pResult);
}

// Message 157: set how fast the UI's time runs to the float pArgs[0], where a negative one means 1. Nothing
// uses it.
static void GM_vSetUITimeFactor(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[0].f < 0.0f) {
        pArgs[0].f = 1.0f;
    }
    gGameEffects.fUITimeFactor = pArgs[0].f;
}

// Message 158: a short cheer from the crowd and reward commentary line pArgs[0].
static void IG_vPlayCheerAndComment(MsgArg* pArgs, MsgArg* pResult) {
    int nMsg = pArgs[0].i;

    Gaud_FireQuickCheer();
    Gaud_StartPlaylist14Comment(nMsg, COMMENT_PLAY_NEXT);
}

// Message 159: whether the players are in a playoff.
static void GM_vGetPlayoff(MsgArg* pArgs, MsgArg* pResult) {
    if (gpGame->bInPlayoff != 0) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 160: the sound of falling text.
static void IG_vPlayTextFall(MsgArg* pArgs, MsgArg* pResult) {
    Gaud_TextFall();
}

// Message 161: whether player pArgs[0] has missed the cut, which is always 0: nothing ever cuts a player.
static void GM_vGetPlayerCut(MsgArg* pArgs, MsgArg* pResult) {
    if (gPlayers[pArgs[0].i].playercut != 0) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 162: an award is about to show, so the button prompts go.
static void GM_vRewardDisplayStarting(MsgArg* pArgs, MsgArg* pResult) {
    GUI_HideAllHelpTips();
    GUI_StartAwardUI();
}

// Message 163: the scorecard is up, so the game's sounds go quiet.
static void IG_vMuteForScoreCard(MsgArg* pArgs, MsgArg* pResult) {
    GUI_ScorecardForced();
}

// Message 166: what a save of the game still needs on the card in port pArgs[0], slot pArgs[1]: new files
// into *pArgs[2] and space into *pArgs[3].
static void GM_vIG_MCGetSaveNeeds(MsgArg* pArgs, MsgArg* pResult) {
    GM_vMCGetSaveNeeds(pArgs, pResult);
}

// Message 167: send the chat text in the string pArgs[0], which goes nowhere: there is no online play.
static void GM_vIG_OnlineSendChat(MsgArg* pArgs, MsgArg* pResult) {
    OnlineGolf_SendChatData(gCurrentPlayer, ((MsgString*)pArgs[0].p)->pStr);
}

// Message 168: whether this is an online game, which is always 0.
static void GM_vOnlineMode(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = 0;
}

// Message 195: always answers 0.
static void GM_vIGMessage195_Return0(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = 0;
}

// Message 169: player pArgs[0]'s number pArgs[1] in a long-drive mode: 0 the drives taken, 1 the average and
// 2 the longest of the fair ones, how many ended 3 on the bonus fairway, 4 in sand, 5 in water and 6 with a
// penalty, 7 the points. 8 is how many players there are.
static void IG_vGetLongDriveStat(MsgArg* pArgs, MsgArg* pResult) {
    Player* pPlayer = &gPlayers[pArgs[0].i];

    switch (pArgs[1].i) {
    case 0:
        pResult->i = pPlayer->nDrivesTaken;
        return;
    case 1:
        pResult->i = pPlayer->nAverageDrive;
        return;
    case 2:
        pResult->i = pPlayer->nBestDrive;
        return;
    case 3:
        pResult->i = pPlayer->nBonusDrives;
        return;
    case 4:
        pResult->i = pPlayer->nSandDrives;
        return;
    case 5:
        pResult->i = pPlayer->nWaterDrives;
        return;
    case 6:
        pResult->i = pPlayer->nPenaltyDrives;
        return;
    case 7:
        pResult->i = pPlayer->nDriveScore;
        return;
    case 8:
        pResult->i = gSession.nNumPlayers;
        return;
    }
}

// Message 170: does nothing.
static void GM_vIGMessage170_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 172: does nothing.
static void GM_vIGMessage172_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 173: whether the game is set up as the staged demo.
static void IG_vIsDemoSetup(MsgArg* pArgs, MsgArg* pResult) {
    if ((gSession.uFlags & SESSION_DEMO_SETUP) && (gSession.uFlags & SESSION_DEMO_STAGED)) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 175: does nothing.
static void GM_vIGMessage175_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 176: how many clubs player pArgs[0] has in the bag.
static void GM_vGetNumberClubs(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = PLR_CountClubs(pArgs[0].i);
}

// Message 177: whether player pArgs[0] has club pArgs[1] in the bag.
static void GM_vGetClubAvailable(MsgArg* pArgs, MsgArg* pResult) {
    if (PLR_HasClub(pArgs[0].i, pArgs[1].i)) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 178: Battle golf: put club pArgs[2] back into player pArgs[0]'s bag (pArgs[1] not 0), or take it
// out.
static void GM_vAddRemoveClub(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[1].i != 0) {
        GameModeBattle_AddClub(pArgs[0].i, pArgs[2].i);
        return;
    }
    GameModeBattle_RemoveClub(pArgs[0].i, pArgs[2].i);
}

// Message 180: the hole is on the other disc: black the view out, ask for the disc, wait for it, and have the
// hole loaded again. Always answers 0.
static void IG_vSwapDiscReloadHole(MsgArg* pArgs, MsgArg* pResult) {
    CameraController_t* pView = ViewController_GetCameraControl(gPlayers[0].viewControllerID[0]);
    f32 vZero[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    pResult->i = 0;
    if (pResult->i == 0) {
        CameraController_HoldFadeColor(pView, vZero);
        GOLFERSTATE_Set(GS_WAIT, 0);
        DiscCheck_RequestOtherDisc();
        Character_ReopenTextureFiles();
        HoleLoader_QueueNextHole();
        pView->script.nFade = CAMFADE_NONE;
    }
}

// Message 179: how the change of disc is going, for the screen that asks for it: 0 or 1 the drive has stopped
// for the disc to be taken out, 2 or 3 the wrong disc was put in (the first of each pair while the second
// disc is the one in use), 4 the drive is busy, 5 anything else, 100 the change is done.
static void IG_vGetDiscDriveStatus(MsgArg* pArgs, MsgArg* pResult) {
    switch (DVDGetDriveStatus()) {
    case DVD_STATE_MOTOR_STOPPED:
        if (DiscCheck_IsSecondDisc() != 0) {
            pResult->i = 0;
        } else {
            pResult->i = 1;
        }
        break;
    case DVD_STATE_WRONG_DISK:
        if (DiscCheck_IsSecondDisc() != 0) {
            pResult->i = 2;
        } else {
            pResult->i = 3;
        }
        break;
    case DVD_STATE_BUSY:
        pResult->i = 4;
        break;
    default:
        pResult->i = 5;
        break;
    }
    if (DiscCheck_IsChangeDone() != 0) {
        pResult->i = 100;
    }
}

// Message 181: close the pause menu as message 8 does, and answer whether the hole to play is on this disc.
// If it isn't, it is no longer waiting to be loaded.
static void IG_vCloseMenuCheckDisc(MsgArg* pArgs, MsgArg* pResult) {
    GM_vClosePauseMenu(NULL, NULL);
    DiscCheck_SetCheckHoleFile(1);
    pResult->i = DiscCheck_IsCourseOnDisc();
    DiscCheck_SetCheckHoleFile(0);
    if (pResult->i == 0) {
        HoleLoader_ResetQueueNextHole();
    }
}

// Message 197: the pause menu has closed, as in message 113, and answer whether the hole to play is on this
// disc. Outside a Play Now challenge no hole is left waiting to be loaded.
static void IG_vResumeCheckDisc(MsgArg* pArgs, MsgArg* pResult) {
    GM_vPauseMenuClosed(NULL, NULL);
    if (!PlayNow_IsChallengeRunning()) {
        HoleLoader_ResetQueueNextHole();
    }
    DiscCheck_SetCheckHoleFile(1);
    pResult->i = DiscCheck_IsCourseOnDisc();
    DiscCheck_SetCheckHoleFile(0);
}

// Message 183: does nothing.
static void GM_vIGMessage183_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 184: the name of Play Now challenge group pArgs[1], into the string pArgs[0].
static void IG_vGetChallengeName(MsgArg* pArgs, MsgArg* pResult) {
    strcpy(((MsgString*)pArgs[0].p)->pStr, PlayNow_GetGroupName(pArgs[1].i));
}

// Message 185: the description of Play Now challenge group pArgs[1], into the string pArgs[0].
static void IG_vGetChallengeDescription(MsgArg* pArgs, MsgArg* pResult) {
    strcpy(((MsgString*)pArgs[0].p)->pStr, PlayNow_GetGroupDescription(pArgs[1].i));
}

// Message 186: an online player's menu input; does nothing, as there is no online play.
static void IG_vAcceptOnlineInput(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 187: Battle golf: how many clubs player pArgs[0] started the round with.
static void IG_vBattle_GetNumClubsStart(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GameModeBattle_GetNumberStartingClubs(pArgs[0].i);
}

// Message 188: Battle golf: whether player pArgs[0] has lost club pArgs[1] and so can put it back.
static void IG_vBattle_GetClubAddable(MsgArg* pArgs, MsgArg* pResult) {
    if (GameModeBattle_CanAddClub(pArgs[0].i, pArgs[1].i)) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 189: whether the player won money in the PGA TOUR event just finished.
static void IG_v_PGATourWin(MsgArg* pArgs, MsgArg* pResult) {
    if (GameModeDriverPGATour_GetWinInfo()->placed != 0) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 190: what the PGA TOUR prize check says, into the strings pArgs[0] to pArgs[4]: the player's name,
// the money, the event, the day it ended and the place.
static void IG_v_PGATour_GetCheckInfo(MsgArg* pArgs, MsgArg* pResult) {
    PgaTour_WinInfo* wininfo = GameModeDriverPGATour_GetWinInfo();
    int ordinalNumber;

    strcpy(((MsgString*)pArgs[0].p)->pStr, gpSaveData->szName);
    ((MsgString*)pArgs[1].p)->pStr[0] = '$';
    UI_GetMoneyString(wininfo->winnings, ((MsgString*)pArgs[1].p)->pStr + 1);
    strcpy(((MsgString*)pArgs[2].p)->pStr, GameModeDriverPGATour_GetName(gpSaveData->tour.nEvent));
    CalDate_ToString(GameModeDriverPGATour_GetEndDate(gpSaveData->tour.nEvent),
                     ((MsgString*)pArgs[3].p)->pStr);
    ordinalNumber = wininfo->position;
    if (ordinalNumber > 100) {
        ordinalNumber = wininfo->position % 100;
    }
    if (ordinalNumber > 20) {
        ordinalNumber %= 10;
    }
    if (ordinalNumber == 1) {
        sprintf(((MsgString*)pArgs[4].p)->pStr, "%dst", wininfo->position);
    } else if (ordinalNumber == 2) {
        sprintf(((MsgString*)pArgs[4].p)->pStr, "%dnd", wininfo->position);
    } else if (ordinalNumber == 3) {
        sprintf(((MsgString*)pArgs[4].p)->pStr, "%drd", wininfo->position);
    } else {
        sprintf(((MsgString*)pArgs[4].p)->pStr, "%dth", wininfo->position);
    }
    strcat(((MsgString*)pArgs[4].p)->pStr, " place");
}

// Message 191: the name of the PGA TOUR event being played, into the string pArgs[0].
static void IG_vPgaTour_GetCurrEventName(MsgArg* pArgs, MsgArg* pResult) {
    strcpy(((MsgString*)pArgs[0].p)->pStr,
           GameModeDriverPGATour_GetName(GameModeDriverPGATour_GetCurrentEventID()));
}

// Message 192: the tune for the message after a shot, pArgs[0] (a GUI_PostShotMessage): its first part
// (pArgs[1] 0) or its second (2). The long-drive modes have none.
static void IG_vPlayShotScoreAnimSound(MsgArg* pArgs, MsgArg* pResult) {
    if (GM_GetModeType() == GM_LongDriveRace_mode || GM_GetModeType() == GM_LongDrive_mode) return;
    switch (pArgs[1].i) {
    case 0:
        switch (pArgs[0].i) {
        case 0:
            Gaud_PlayTextDitty(2);
            return;
        case GUI_POST_SHOT_OUT_OF_BOUNDS:
            Gaud_PlayTextDitty(8);
            return;
        case GUI_POST_SHOT_STROKE_LIMIT:
            Gaud_PlayTextDitty(12);
            return;
        case GUI_POST_SHOT_HOLE_IN_ONE:
            Gaud_PlayTextDitty(6);
            return;
        case GUI_POST_SHOT_ALBATROSS:
            Gaud_PlayTextDitty(2);
            return;
        case GUI_POST_SHOT_EAGLE:
            Gaud_PlayTextDitty(2);
            return;
        case GUI_POST_SHOT_BIRDIE:
            Gaud_PlayTextDitty(2);
            return;
        case GUI_POST_SHOT_PAR:
            Gaud_PlayTextDitty(0);
            return;
        case GUI_POST_SHOT_BOGEY:
            Gaud_PlayTextDitty(4);
            return;
        case GUI_POST_SHOT_DOUBLE_BOGEY:
            Gaud_PlayTextDitty(4);
            return;
        case GUI_POST_SHOT_TRIPLE_BOGEY:
            Gaud_PlayTextDitty(4);
            return;
        case GUI_POST_SHOT_OVER_PAR:
            Gaud_PlayTextDitty(4);
            return;
        case GUI_POST_SHOT_WATER:
            Gaud_PlayTextDitty(10);
            return;
        }
        break;
    case 1:
        break;
    case 2:
        switch (pArgs[0].i) {
        case 0:
            Gaud_PlayTextDitty(3);
            return;
        case GUI_POST_SHOT_OUT_OF_BOUNDS:
            Gaud_PlayTextDitty(9);
            return;
        case GUI_POST_SHOT_STROKE_LIMIT:
            Gaud_PlayTextDitty(13);
            return;
        case GUI_POST_SHOT_HOLE_IN_ONE:
            Gaud_PlayTextDitty(7);
            return;
        case GUI_POST_SHOT_ALBATROSS:
            Gaud_PlayTextDitty(3);
            return;
        case GUI_POST_SHOT_EAGLE:
            Gaud_PlayTextDitty(3);
            return;
        case GUI_POST_SHOT_BIRDIE:
            Gaud_PlayTextDitty(3);
            return;
        case GUI_POST_SHOT_PAR:
            Gaud_PlayTextDitty(1);
            return;
        case GUI_POST_SHOT_BOGEY:
            Gaud_PlayTextDitty(5);
            return;
        case GUI_POST_SHOT_DOUBLE_BOGEY:
            Gaud_PlayTextDitty(5);
            return;
        case GUI_POST_SHOT_TRIPLE_BOGEY:
            Gaud_PlayTextDitty(5);
            return;
        case GUI_POST_SHOT_OVER_PAR:
            Gaud_PlayTextDitty(5);
            return;
        case GUI_POST_SHOT_WATER:
            Gaud_PlayTextDitty(11);
            break;
        }
        break;
    }
}

// Message 193: say line pArgs[1] of the commentary for a queued message of kind pArgs[0] (a
// GUI_MessageQue_t). Each kind has its own list of lines, but records and trophies share one.
static void IG_vPlayIngGameCommentaryRewardSound(MsgArg* pArgs, MsgArg* pResult) {
    switch (pArgs[0].i) {
    case GUI_QUEUE_RECORD:
    case GUI_QUEUE_TROPHY:
        Gaud_StartPlaylist14Comment(pArgs[1].i, COMMENT_PLAY_NEXT);
        return;
    case GUI_QUEUE_TOUR_AWARD:
        Gaud_StartTourAwardComment(pArgs[1].i, COMMENT_PLAY_NEXT);
        return;
    case GUI_QUEUE_MEDAL:
        Gaud_StartScenariosComment(pArgs[1].i, COMMENT_PLAY_NEXT);
        return;
    case GUI_QUEUE8:
        Gaud_StartPlaylist15Comment(pArgs[1].i, COMMENT_PLAY_NEXT);
        return;
    case GUI_QUEUE9:
        Gaud_StartPlaylist16Comment(pArgs[1].i, COMMENT_PLAY_NEXT);
        return;
    case GUI_QUEUE_EVENT_WON:
        Gaud_StartEventWonComment(pArgs[1].i, COMMENT_PLAY_NEXT);
        return;
    case GUI_QUEUE_LADDER:
        Gaud_StartLadderComment(pArgs[1].i, COMMENT_PLAY_NEXT);
        return;
    }
}

// Message 194: whether the commentary is still talking.
static void IG_vRewardCommentaryIsPlaying(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = Gaud_RewardCommentaryIsPlaying();
}

// Message 196: how wide the string pArgs[0] is on the 512-pixel screen in font 4, as a float.
static void IG_vGetStringSize(MsgArg* pArgs, MsgArg* pResult) {
    pResult->f = SCREEN_WIDTH * FO_fGetStringSize(((MsgString*)pArgs[0].p)->pStr);
}

// Message 198: the player on this console, which is always 0.
static void IG_vGetLocalUserIndex(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = 0;
}

// Message 199: whether the putting tip is on in the options.
static void IG_vShow_Putting_Tip(MsgArg* pArgs, MsgArg* pResult) {
    if (gSession.options.aOptionFlags[OPTION_PUTTING_TIP] != 0) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 200: a step of the online shot clock; does nothing, as there is no online play.
static void IG_vShotClockAction(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 201: Battle golf: how many clubs player pArgs[0] can still lose.
static void IG_vNumRemovableClubsLeft(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GameModeBattle_NumRemovableClubsLeft(pArgs[0].i);
}

// Message 202: whether a GameBreaker's black bars are up.
static void IG_vIsGameBreakerOn(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GameEffects_IsLetterboxOn();
}

// Message 203: whether an online game may pause; does nothing, as there is no online play.
static void IG_vOnline_CheckPause(MsgArg* pArgs, MsgArg* pResult) {
}

// Message 204: Battle golf: whether to show the screen where the last hole's winner takes or puts back a
// club.
static void IG_vBattleGolf_ShowClubUI(MsgArg* pArgs, MsgArg* pResult) {
    if (GameModeBattle_ShowEndOfHole_ClubAddRemove_UI() != 0) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 205: Battle golf: who won the last hole, or PLAYER_NONE.
static void IG_vBattleGolf_GetHoleWinner(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GameModeBattle_GetHoleWinner();
}

// Message 206: whether the game is paused.
static void IG_IsGamePaused(MsgArg* pArgs, MsgArg* pResult) {
    if (gSession.nPaused != 0) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 207: what the PGA TOUR has to tell the player after the hole (the cut made or missed, or the score
// to beat in a playoff), into the string pArgs[0]. Answers whether there is anything.
static void IG_vPGATour_EndofHole_message(MsgArg* pArgs, MsgArg* pResult) {
    if ((u8)GameModeDriverPGATour_DisplayEndOfHoleMessage(((MsgString*)pArgs[0].p)->pStr) != 0) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 208: turn the HUD's key pop on (pArgs[0] not 0) or off. Nothing uses it.
static void IG_vKeypopEnabled(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[0].i == 0) {
        GUI_EnableKeyPop(0);
        return;
    }
    GUI_EnableKeyPop(1);
}

// Message 209: whether the round is a calendar event.
static void IG_vGetRealTimeMode(MsgArg* pArgs, MsgArg* pResult) {
    if (GM_Currently_RealtimeMode() != 0) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Message 210: player pArgs[0]'s strokes on hole pArgs[1], or for an IG_HOLE_* the score over those holes:
// strokes, Stableford points or the best-ball team's.
static void IG_vGetCurrentPlayerNumberStrokes(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[1].i == IG_HOLE_FRONT_NINE) {
        pResult->i = GM_GetPlayerRoundScoreThroughHole(pArgs[0].i, 9);
    } else if (pArgs[1].i == IG_HOLE_BACK_NINE) {
        pResult->i = GM_GetPlayerRoundScore(pArgs[0].i) - GM_GetPlayerRoundScoreThroughHole(pArgs[0].i, 9);
    } else if (pArgs[1].i == IG_HOLE_ROUND) {
        pResult->i = GM_GetPlayerRoundScore(pArgs[0].i);
    } else {
        pResult->i = gPlayers[pArgs[0].i].strokes[pArgs[1].i];
    }
}

// Message 211: the golfer who was disqualified, which is always -1 for nobody.
static void IG_vGetDisqualifiedGolfer(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = -1;
}

// Message 212: whether the golfer on leaderboard row pArgs[0] missed the cut.
static void IG_vLeaderboard_WasCut(MsgArg* pArgs, MsgArg* pResult) {
    s32 entrantID = GM_PgaTourSim_GetEntrantIDFromScoreRow(0, pArgs[0].i);

    pResult->i = GM_PgaTourSim_GetWasCutFromEntrantID(0, entrantID);
}

// Message 213: whether player pArgs[0] missed the cut in the PGA TOUR event.
static void IG_vLeaderboard_PlayerWasCut(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_PgaTourSim_GetWasCutFromEntrantID(pArgs[0].i, PGA_USER_ENTRANT);
}

// How the round is scored (a GM_ScoringType_t).
s32 GM_GetScoringType(void) {
    return gpGame->nScoringType;
}

// How many holes the round plays.
s32 GM_GetNumHolesInRound(void) {
    s32 n = 0;
    int i;

    for (i = 0; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            n++;
        }
    }
    return n;
}

// How many of the round's holes are left, the current one included.
s32 GM_GetNumHolesRemainingInRound(void) {
    s32 n = 0;
    int i;

    for (i = gpGame->nCurHole; i < 18; i++) {
        if (gpGame->bHoleSelected[i]) {
            n++;
        }
    }
    return n;
}

// Called when the player leaves an online game. Empty: there is no online play.
static void OnlineGolf_OnEndOfGame_Empty(int nUnused1, int nUnused2) {
}

// Whether this is an online game. There is no online play.
u8 OnlineGolf_bIsOnlineGame(void) {
    return 0;
}

// Sends the chat text msg from player ePlayerID to the others. Empty: there is no online play.
static void OnlineGolf_SendChatData(PlayerNumber_t ePlayerID, char* msg) {
}

// Say a line of one of the reward commentary's lists (messages 158 and 193).
static void Gaud_StartPlaylist14Comment(u16 commentID, TCommentPlayMode mode) {
    Gaud_StartComment(14, commentID, mode);
}

static void Gaud_StartLadderComment(u16 commentID, TCommentPlayMode mode) {
    Gaud_StartComment(19, commentID, mode);
}

static void Gaud_StartEventWonComment(u16 commentID, TCommentPlayMode mode) {
    Gaud_StartComment(17, commentID, mode);
}

static void Gaud_StartPlaylist16Comment(u16 commentID, TCommentPlayMode mode) {
    Gaud_StartComment(16, commentID, mode);
}

static void Gaud_StartPlaylist15Comment(u16 commentID, TCommentPlayMode mode) {
    Gaud_StartComment(15, commentID, mode);
}

static void Gaud_StartScenariosComment(u16 commentID, TCommentPlayMode mode) {
    Gaud_StartComment(20, commentID, mode);
}

static void Gaud_StartTourAwardComment(u16 commentID, TCommentPlayMode mode) {
    Gaud_StartComment(18, commentID, mode);
}
