// FE_PGATourMessages.c: the front-end messages of the PGA TOUR career: the tournament leaderboard, the
// season's schedule and wrap-up, the sponsorships (SaveProfile.aSponsor), and the trophy room's
// tournament wins and Player of the Month awards.

#include "golfer.h"
#include "game.h"
#include "game/save.h"
#include "game/frontend.h"
#include "frontend/fe.h"
#include "character.h"
#include "charstate.h"
#include "game/modes/pgatour.h"
#include "game/modes/pgatoursim.h"

s32 gPgaScheduleCount;                  // how many tournaments gPgaScheduleEvents holds
s32* gPgaScheduleEvents;                // the tournaments held this season, in order

// Writes entrant nEntrant's leaderboard row: a shared place gets a "T", a round without a score is
// left out, and the money is empty until some is won.
static void PGALeaderboard_FormatRow(char* szPlace, char* szName, char* szScore, char* szRounds,
                                     char* szMoney, int nEntrant) {
    int i;
    s32 nRoundScore;
    char szAmount[128];
    char szRound[4];
    int nPlayer = FE_GetCurrUserID();
    s32 nGolfer = GM_PgaTourSim_GetGolferIDFromEntrantID(nPlayer, nEntrant);
    s32 nMoney;

    if (GM_PgaTourSim_GetWasCutFromEntrantID(nPlayer, nEntrant)) {
        sprintf(szPlace, "CUT");
    } else if (GM_PgaTourSim_IsEntrantTied(nPlayer, nEntrant)) {
        sprintf(szPlace, "T%d", GM_PgaTourSim_GetScoreRankFromEntrantID(nPlayer, nEntrant));
    } else {
        sprintf(szPlace, "%d", GM_PgaTourSim_GetScoreRankFromEntrantID(nPlayer, nEntrant));
    }
    sprintf(szName, "%s", GM_PgaTourSim_GetNameFromGolferID(nPlayer, nGolfer));
    sprintf(szScore, "%d", GM_PgaTourSim_GetTotalScoreFromEntrantID(nPlayer, nEntrant, 1));
    szRounds[0] = '\0';
    for (i = 0; i < PGA_MAX_ROUNDS; i++) {
        nRoundScore = GM_PgaTourSim_GetRoundScoreFromEntrantID(nPlayer, nEntrant, i);
        if (nRoundScore != 0) {
            if (i > 0) {
                strcat(szRounds, " ");
            }
            sprintf(szRound, "%d", nRoundScore);
            strcat(szRounds, szRound);
        }
    }
    nMoney = GM_PgaTourSim_GetLeaderboardWinningsFromEntrantID(nPlayer, nEntrant);
    if (nMoney) {
        UI_GetMoneyString(nMoney, szAmount);
        sprintf(szMoney, "$%s", szAmount);
        return;
    }
    strcpy(szMoney, "");
}

// FE message 458: leaderboard row pArgs[0] (-1: the player's entrant) into the texts
// pArgs[1..5]: place, name, score, round scores and money; all empty for a row the field does not have.
void PGALeaderboard_GetRow(MsgArg* pArgs, MsgArg* pResult) {
    int nRow = pArgs[0].i;
    char* szPlace = ((MsgString*)pArgs[1].p)->pStr;
    char* szName = ((MsgString*)pArgs[2].p)->pStr;
    char* szScore = ((MsgString*)pArgs[3].p)->pStr;
    char* szRounds = ((MsgString*)pArgs[4].p)->pStr;
    char* szMoney = ((MsgString*)pArgs[5].p)->pStr;
    u8 bShow = 0;
    int nPlayer = FE_GetCurrUserID();
    s32 nEntrant;

    if (nRow == -1) {
        if (GM_PgaTourSim_GetNumEntrants(nPlayer) > 0) {
            nEntrant = PGA_USER_ENTRANT;
            bShow = 1;
        }
    } else if (nRow < GM_PgaTourSim_GetNumEntrants(nPlayer)) {
        nEntrant = GM_PgaTourSim_GetEntrantIDFromScoreRow(nPlayer, nRow);
        bShow = 1;
    }
    if (bShow) {
        PGALeaderboard_FormatRow(szPlace, szName, szScore, szRounds, szMoney, nEntrant);
        return;
    }
    sprintf(szPlace, "");
    sprintf(szName, "");
    sprintf(szScore, "");
    sprintf(szRounds, "");
    sprintf(szMoney, "");
}

// FE message 459: how many rows the leaderboard has: the field of the current profile's tournament.
void PGALeaderboard_GetNumRows(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_PgaTourSim_GetNumEntrants(FE_GetCurrUserID());
}

// FE message 466: row pArgs[0] of the schedule PGASchedule_Build made into the texts pArgs[1..4]: the
// first and last days, the tournament's name, its courses (one name when every round is on the same
// course, else a line per round) and its latest champion.
void PGASchedule_GetRow(MsgArg* pArgs, MsgArg* pResult) {
    s32 aCourses[PGA_MAX_ROUNDS];
    char szStart[8];
    char szEnd[8];
    char* szDates = ((MsgString*)pArgs[1].p)->pStr;
    char* szName = ((MsgString*)pArgs[2].p)->pStr;
    char* szCourses = ((MsgString*)pArgs[3].p)->pStr;
    char* szChamp = ((MsgString*)pArgs[4].p)->pStr;
    s32 nEvent = gPgaScheduleEvents[pArgs[0].i];
    CalendarDate nStart = GameModeDriverPGATour_GetStartDate(nEvent);
    CalendarDate nEnd = GameModeDriverPGATour_GetEndDate(nEvent);
    GM_PgaTour_EventSlot_t* pTournament;
    s32 nCourses;
    u8 bOneCourse;
    int i;

    CalDate_ToStringMD(nStart, szStart);
    CalDate_ToStringMD(nEnd, szEnd);
    sprintf(szDates, "%s\nthru\n%s", szStart, szEnd);
    pTournament = GameModeDriverPGATour_GetEventInfo(nEvent);
    sprintf(szName, "%s", GameModeDriverPGATour_GetName(nEvent));
    nCourses = GameModeDriverPGATour_GetCourses(pTournament, aCourses);
    szCourses[0] = '\0';
    bOneCourse = 1;
    for (i = 1; i < nCourses; i++) {
        if (aCourses[0] != aCourses[i]) {
            bOneCourse = 0;
            break;
        }
    }
    strcpy(szCourses, gCourseNames[aCourses[0]]);
    if (!bOneCourse) {
        for (i = 1; i < nCourses; i++) {
            strcat(szCourses, "\n");
            strcat(szCourses, gCourseNames[aCourses[i]]);
        }
    }
    GameModeDriverPGATour_GetChamp(nEvent, szChamp);
}

// FE message 467: lists the tournaments held this season (those with a start date) and answers how
// many there are. The list is allocated the first time and kept.
void PGASchedule_Build(MsgArg* pArgs, MsgArg* pResult) {
    s32 nEvents = GM_PgaTourMode_GetNEvents();
    s32 nCount = 0;
    s32 i;

    if (gPgaScheduleEvents == NULL) {
        gPgaScheduleEvents = Circular_MemAllocFunc(nEvents * sizeof(s32), MEMTYPE_HIGH, 16,
                                                   "FE_PGATourMessages.c", 263);
    }
    for (i = 0; i < nEvents; i++) {
        if (GameModeDriverPGATour_GetStartDate(i)) {
            gPgaScheduleEvents[nCount++] = i;
        }
    }
    gPgaScheduleCount = nCount;
    pResult->i = nCount;
}

// FE message 520: heading line pArgs[0] of the tournament whose field the current profile holds into
// the text pArgs[1]: 1 its name (empty without a field), 2 empty. That is the current tournament, the
// one before it when its first round is still to come, or the season's last once the season is over.
void PGATourMsg_GetLastEventLine(MsgArg* pArgs, MsgArg* pResult) {
    int nLine = pArgs[0].i;
    char* szLine = ((MsgString*)pArgs[1].p)->pStr;
    int nPlayer = FE_GetCurrUserID();
    s32 nEvent;

    switch (nLine) {
    case 1:
        if (GM_PgaTourSim_GetNumEntrants(nPlayer) > 0) {
            nEvent = GameModeDriverPGATour_GetCurrentEventID();
            if (nEvent == -1) {
                nEvent = GameModeDriverPGATour_GetFinalEventOfSeason();
            } else if (gpSaveData[nPlayer].tour.nRound == 0) {
                nEvent--;
            }
            strcpy(szLine, GameModeDriverPGATour_GetName(nEvent));
            return;
        }
        strcpy(szLine, "");
        return;
    case 2:
        strcpy(szLine, "");
        return;
    }
}

// FE message 551: whether the season is over: no tournament is left to play.
void PGATourMsg_IsSeasonOver(MsgArg* pArgs, MsgArg* pResult) {
    s32 nRound;

    pResult->i = GameModeDriverPGATour_GetSelectedEvent(&nRound) == -1;
}

// FE message 552: line pArgs[0] of the season wrap-up into the text pArgs[1]: -1 the title, 0 the
// Player of the Year, 1 the money leader, 2 the scoring leader, 3 the player's name, then the player's
// 4 wins, 5 majors won, 6 top-ten finishes, 7 season money and 8 place in career money.
void PGASeasonWrapUp_GetLine(MsgArg* pArgs, MsgArg* pResult) {
    int nLine = pArgs[0].i;
    char* szLine = ((MsgString*)pArgs[1].p)->pStr;
    int nPlayer = FE_GetCurrUserID();
    GM_Pga_StatCounts* pStats = &gpSaveData[nPlayer].tour.aStats[PGA_USER_GOLFER];
    s32 nGolfer;
    int i;
    s32 nCount;
    PGATourSeason_EventData* pEvent;

    sprintf(szLine, "", nLine);
    switch (nLine) {
    case -1:
        sprintf(szLine, "%d Season Wrap-up", GameModeDriverPGATour_GetCurrentSeasonYear());
        return;
    case 0:
        if (GM_PgaTourSim_IsLeaderForStat(nPlayer, PGA_USER_GOLFER, GM_PGA_STAT_PLAYER_OF_YEAR_POINTS)) {
            nGolfer = PGA_USER_GOLFER;
        } else {
            nGolfer = GM_PgaTourSim_GetGolferIDFromStatRow(nPlayer, GM_PGA_STAT_PLAYER_OF_YEAR_POINTS, 0);
        }
        strcpy(szLine, GM_PgaTourSim_GetNameFromGolferID(nPlayer, nGolfer));
        return;
    case 1:
        if (GM_PgaTourSim_IsLeaderForStat(nPlayer, PGA_USER_GOLFER, GM_PGA_STAT_SEASON_WINNINGS)) {
            nGolfer = PGA_USER_GOLFER;
        } else {
            nGolfer = GM_PgaTourSim_GetGolferIDFromStatRow(nPlayer, GM_PGA_STAT_SEASON_WINNINGS, 0);
        }
        strcpy(szLine, GM_PgaTourSim_GetNameFromGolferID(nPlayer, nGolfer));
        return;
    case 2:
        nGolfer = GM_PgaTourSim_GetGolferIDFromStatRow(nPlayer, GM_PGA_STAT_SCORING, 0);
        // A player who started too few tournaments gives way to the next golfer.
        if (nGolfer == PGA_USER_GOLFER && pStats->nEvents < PGA_FULL_SEASON_EVENTS) {
            nGolfer = GM_PgaTourSim_GetGolferIDFromStatRow(nPlayer, GM_PGA_STAT_SCORING, 1);
        }
        strcpy(szLine, GM_PgaTourSim_GetNameFromGolferID(nPlayer, nGolfer));
        return;
    case 3:
        strcpy(szLine, GM_PgaTourSim_GetNameFromGolferID(nPlayer, PGA_USER_GOLFER));
        return;
    case 4:
        sprintf(szLine, "%d", pStats->nSeasonWins);
        return;
    case 5:
        nCount = 0;
        pEvent = gpSaveData[nPlayer].tour.aEvents;
        for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
            if (pEvent[i].nUserRankType == GM_PGA_RANKTYPE_PLACED && pEvent[i].nUserRank == 1
                && GameModeDriverPGATour_GetEventInfo(i)->isAMajor != 0) {
                nCount++;
            }
        }
        sprintf(szLine, "%d", nCount);
        return;
    case 6:
        nCount = 0;
        pEvent = gpSaveData[nPlayer].tour.aEvents;
        for (i = 0; i < PGA_NUM_TOURNAMENTS; i++) {
            if (pEvent[i].nUserRankType == GM_PGA_RANKTYPE_PLACED && pEvent[i].nUserRank <= 10) {
                nCount++;
            }
        }
        sprintf(szLine, "%d", nCount);
        return;
    case 7:
        sprintf(szLine, "$%d", pStats->seasonWinnings);
        return;
    case 8:
        sprintf(szLine, "%d",
                GM_PgaTourSim_GetStatRankFromGolferID(nPlayer, PGA_USER_GOLFER, GM_PGA_STAT_CAREER_WINNINGS));
        break;
    }
}

// FE message 553: starts the next season (there is none after the tenth), opens the calendar on it
// and backs up profile 0.
void PGADriver_ShowCalendar_AdvanceSeason(MsgArg* pArgs, MsgArg* pResult) {
    CalendarState.bSeasonOver = 0;
    GameModeDriverPGATour_AdvanceSeason();
    ResetCalendarState();
    FE_BackupProfileClaimRow(0);
}

// FE message 559: placeholder texts made from the number pArgs[0] into pArgs[1..3], and the number
// itself into *pArgs[4].
void PGATourMsg_GetTestText(MsgArg* pArgs, MsgArg* pResult) {
    s32 nValue = pArgs[0].i;
    char* szTextI = ((MsgString*)pArgs[2].p)->pStr;
    char* szCash = ((MsgString*)pArgs[3].p)->pStr;
    s32* pValue = (s32*)pArgs[4].p;

    sprintf(((MsgString*)pArgs[1].p)->pStr, "S %d", nValue);
    sprintf(szTextI, "I %d", nValue);
    sprintf(szCash, "$ %d00,000", nValue);
    *pValue = nValue;
}

// The sponsors a sponsorship can be with, as indexes into gCrAPSponsorNames.
#define PGA_NUM_SPONSOR_CHOICES 11
s16 gPgaSponsorChoices[PGA_NUM_SPONSOR_CHOICES] = { 0, 1, 2, 5, 6, 9, 10, 11, 13, 14, 15 };

// FE message 560: always answers 25.
void GM_vFEMessage560_Return25(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = 25;
}

// FE message 563: signs the current profile's first open sponsorship its game progress has reached,
// with a random sponsor no earlier slot has, and pays its start cash. Answers whether one was signed;
// if so, sets *pArgs[0] to 0, *pArgs[1] to the sponsor, *pArgs[2] to its bonus cash and *pArgs[3] to
// its start cash.
void PGASponsor_SignNext(MsgArg* pArgs, MsgArg* pResult) {
    s32 nBonusCash;
    s32 nStartCash;
    int i;
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32* pZero = (s32*)pArgs[0].p;
    s32* pSponsor = (s32*)pArgs[1].p;
    s32* pBonusCash = (s32*)pArgs[2].p;
    s32* pStartCash = (s32*)pArgs[3].p;
    u8 bFound;
    s32 nProgress;
    s16 nSponsor;
    int j;

    i = 0;
    bFound = 0;

    do {
        nProgress = GameModeDriverPGATour_GetSponsorshipGameCompletion(i);
        nStartCash = GameModeDriverPGATour_GetSponsorshipStartCashBonus(i);
        nBonusCash = GameModeDriverPGATour_GetSponsorshipCashBonusPerRound(i);
        if (!pProfile->aSponsor[i].bSigned && nProgress <= (s32)GM_GetGameProgress(pProfile)) {
        retry:
            nSponsor = gPgaSponsorChoices[Misc_RandFunc(RANDOM_GAME) % PGA_NUM_SPONSOR_CHOICES];
            for (j = 0; j < i; j++) {
                if (pProfile->aSponsor[j].nSponsor == nSponsor && pProfile->aSponsor[j].bSigned) {
                    goto retry;
                }
            }
            pProfile->aSponsor[i].nSponsor = nSponsor;
            bFound = 1;
            pProfile->aSponsor[i].bSigned = 1;
            break;
        }
        i++;
    } while (i < PGA_NUM_SPONSORSHIPS);
    if (bFound) {
        *pZero = 0;
        *pBonusCash = nBonusCash;
        *pStartCash = nStartCash;
        *pSponsor = pProfile->aSponsor[i].nSponsor;
        pProfile->nCurrentCash += nStartCash;
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// FE message 683: whether sponsorship slot pArgs[0] is signed and the player wears items of its
// sponsor; if so, what they pay together goes into *pArgs[1] and the sponsor into *pArgs[2].
void PGASponsor_GetItemBonus(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32 nSlot = pArgs[0].i;
    s32* pTotalCash = (s32*)pArgs[1].p;
    s32* pSponsor = (s32*)pArgs[2].p;
    int nItems = 0;
    s32 nBonusCash = GameModeDriverPGATour_GetSponsorshipCashBonusPerRound(nSlot);

    if (pProfile->aSponsor[nSlot].bSigned) {
        nItems = FE_CrAP_GetNumEquippedItemsWithSponsor(pProfile->aSponsor[nSlot].nSponsor);
    }
    if (nItems) {
        *pTotalCash = nItems * nBonusCash;
        *pSponsor = pProfile->aSponsor[nSlot].nSponsor;
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// FE message 697: draws the sponsor new profiles start with (gStartingSponsor) into *pArgs[0], and
// gives the first sponsorship slot's start cash in *pArgs[1] and bonus cash in *pArgs[2].
void PGASponsor_PickStartingSponsor(MsgArg* pArgs, MsgArg* pResult) {
    s32* pSponsor = (s32*)pArgs[0].p;
    s32* pStartCash = (s32*)pArgs[1].p;
    s32* pBonusCash = (s32*)pArgs[2].p;

    FE_SetStartingSponsor(gPgaSponsorChoices[Misc_RandFunc(RANDOM_GAME) % PGA_NUM_SPONSOR_CHOICES]);
    *pSponsor = FE_GetStartingSponsor();
    *pStartCash = GameModeDriverPGATour_GetSponsorshipStartCashBonus(0);
    *pBonusCash = GameModeDriverPGATour_GetSponsorshipCashBonusPerRound(0);
}

// FE message 698: lists the worn items of signed sponsors and answers how many there are.
void PGASponsor_CollectItems(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_CrAP_CollectSponsorshipItems();
}

// FE message 699: item pArgs[0] of PGASponsor_CollectItems' list: its sponsor into *pArgs[1], its bonus
// cash into *pArgs[2] and its name into the text pArgs[3].
void PGASponsor_GetItem(MsgArg* pArgs, MsgArg* pResult) {
    s16 nSponsor;
    char* szName = ((MsgString*)pArgs[3].p)->pStr;
    s32* pBonusCash = (s32*)pArgs[2].p;
    int nItem = pArgs[0].i;
    s32* pSponsor = (s32*)pArgs[1].p;

    nSponsor = 0;
    FE_CrAP_GetSponsorshipItemInfo(nItem, &nSponsor, pBonusCash, szName);
    *pSponsor = nSponsor;
}

// FE message 700: sponsor pArgs[0]'s brand name into the text pArgs[1].
void PGASponsor_GetName(MsgArg* pArgs, MsgArg* pResult) {
    FE_CrAP_GetSponsorName(pArgs[0].i, ((MsgString*)pArgs[1].p)->pStr);
}

// Trophy room: whether profile slot pArgs[1] has won tournament pArgs[2]. The day won goes into the text
// pArgs[3] (empty when not won), the tournament's name into the text pArgs[4], its icon into *pArgs[5].
void TrophyRoom_GetTourWinStatus(MsgArg* pArgs, MsgArg* pResult) {
    int nPlayer = pArgs[1].i;
    s32 nEvent = pArgs[2].i;
    char* szDate = ((MsgString*)pArgs[3].p)->pStr;
    char* szName = ((MsgString*)pArgs[4].p)->pStr;
    s32* pIcon = (s32*)pArgs[5].p;
    u8 bWon;

    strcpy(szName, GameModeDriverPGATour_GetName(nEvent));
    *pIcon = GameModeDriverPGATour_GetTextureID(nEvent);
    bWon = gpSaveData[nPlayer].aTourWins[nEvent].award.bWon;
    if (bWon) {
        CalDate_ToString(gpSaveData[nPlayer].aTourWins[nEvent].award.nDate, szDate);
    } else {
        szDate[0] = '\0';
    }
    pResult->i = bWon;
}

// Trophy room: whether profile slot pArgs[1] has won the Player of the Month award of month pArgs[2]
// (from 0). The day won goes into the text pArgs[3] (empty when not won), the award's name into the
// text pArgs[4], icon 0 into *pArgs[5].
void TrophyRoom_GetPlayerOfMonthStatus(MsgArg* pArgs, MsgArg* pResult) {
    int nPlayer = pArgs[1].i;
    s32 nMonth = pArgs[2].i;
    char* szDate = ((MsgString*)pArgs[3].p)->pStr;
    s32* pIcon = (s32*)pArgs[5].p;
    u8 bWon;

    strcpy(((MsgString*)pArgs[4].p)->pStr, "Player of the Month");
    *pIcon = 0;
    bWon = gpSaveData[nPlayer].aTourAward[nMonth].bWon;
    if (bWon) {
        CalDate_ToString(gpSaveData[nPlayer].aTourAward[nMonth].nDate, szDate);
    } else {
        szDate[0] = '\0';
    }
    pResult->i = bWon;
}

// FE message 701: the current profile's win in tournament pArgs[0]: the day, the profile's name, the
// tournament's purse and the prize into the texts pArgs[1..4], the score into *pArgs[5].
void PGATourWins_GetDetails(MsgArg* pArgs, MsgArg* pResult) {
    s32 nEvent = pArgs[0].i;
    char* szName = ((MsgString*)pArgs[2].p)->pStr;
    char* szPurse = ((MsgString*)pArgs[3].p)->pStr;
    char* szPrize = ((MsgString*)pArgs[4].p)->pStr;
    s32* pScore = (s32*)pArgs[5].p;

    CalDate_ToString(FE_GetCurrentProfile()->aTourWins[nEvent].award.nDate, ((MsgString*)pArgs[1].p)->pStr);
    strcpy(szName, FE_GetCurrentProfile()->szName);
    GameModeDriverPGATour_GetPurseString(nEvent, szPurse);
    UI_GetMoneyString(FE_GetCurrentProfile()->aTourWins[nEvent].nPrizeThousands * 1000, szPrize);
    *pScore = FE_GetCurrentProfile()->aTourWins[nEvent].nScore;
}

// FE message 718: after a tour round, counts it and moves the tournament on, or drops the round when
// the player quit it. With a movie queued the screen goes black at once.
void PGATourMsg_CheckAdvanceTournament(MsgArg* pArgs, MsgArg* pResult) {
    GameModeDriverPGATour_CheckAdvanceTournament(0);
    if (!FE_movieIsQueueEmpty()) {
        gUIState.fFade = 1.0f;
    }
}

// FE message 742: the tour statistics need working out again.
void PGATourMsg_SetStatsDirty(MsgArg* pArgs, MsgArg* pResult) {
    GM_PgaTourSim_SetStatsDirty(1);
}

// FE message 743: the tour's score ranking needs sorting again.
void PGATourMsg_SetScoresDirty(MsgArg* pArgs, MsgArg* pResult) {
    GM_PgaTourSim_SetScoresDirty(1);
}

// FE message 749: whether the player quit the tour round.
void PGATourMsg_DidUserQuit(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = GM_PgaTourSim_DidUserQuit(0);
}

// FE message 754: sponsorship slot pArgs[0] of the current profile: its sponsor into *pArgs[1] (-1 when
// not signed), its bonus cash into *pArgs[2] (0 when not signed) and 0 into *pArgs[3].
void PGASponsor_GetSlot(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32 nSlot = pArgs[0].i;
    s32* pSponsor = (s32*)pArgs[1].p;
    s32* pBonusCash = (s32*)pArgs[2].p;
    s32* pZero = (s32*)pArgs[3].p;

    if (pProfile->aSponsor[nSlot].bSigned) {
        *pSponsor = pProfile->aSponsor[nSlot].nSponsor;
        *pBonusCash = GameModeDriverPGATour_GetSponsorshipCashBonusPerRound(nSlot);
        *pZero = 0;
        return;
    }
    *pSponsor = -1;
    *pBonusCash = 0;
    *pZero = 0;
}

// FE message 755: what all the worn items of signed sponsors pay together.
void PGASponsor_GetTotalItemBonus(MsgArg* pArgs, MsgArg* pResult) {
    char szName[0x34];
    s32 nBonusCash;
    s16 nSponsor;
    s32 nItems = FE_CrAP_CollectSponsorshipItems();
    int i;
    s32 nTotal;

    nSponsor = 0;
    nTotal = 0;
    nBonusCash = 0;
    for (i = 0; i < nItems; i++) {
        FE_CrAP_GetSponsorshipItemInfo(i, &nSponsor, &nBonusCash, szName);
        nTotal += nBonusCash;
    }
    pResult->i = nTotal;
}
