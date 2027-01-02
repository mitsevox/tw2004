// FE_TrophyRoom.c: the trophy room's menu messages. They answer whether an award of the current profile
// is won and when: the PGA TOUR season's four trophies, the real-time events' awards, the ladder's, the
// challenges' medals and the trophy balls.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "game/frontend.h"
#include "frontend/fe.h"
#include "game/save.h"
#include "game/modes/ladder.h"
#include "game/modes/rte.h"

// In the order of SaveProfile.aTourAward from TOURAWARD_ROOKIE_OF_YEAR on.
char* gTourTrophyTitles[TOURAWARD_NUM_TROPHIES] = {
    "Rookie of the Year",
    "Player of the Year",
    "PGA Tour\xAE Money Leader",
    "PGA Tour\xAE Scoring Leader",
};

// FE message 605: whether the season's trophy pArgs[0] is won, with its title in the text pArgs[1] and the
// day it was won in the text pArgs[2] (empty while it is not).
void TrophyRoom_GetTourTrophy(MsgArg* pArgs, MsgArg* pResult) {
    s32 nTrophy = pArgs[0].i;
    char* szTitle = ((MsgString*)pArgs[1].p)->pStr;
    char* szDate = ((MsgString*)pArgs[2].p)->pStr;

    pResult->i = FE_GetCurrentProfile()->aTourAward[nTrophy + TOURAWARD_ROOKIE_OF_YEAR].bWon;
    strcpy(szTitle, gTourTrophyTitles[nTrophy]);
    if (pResult->i) {
        CalDate_ToString(FE_GetCurrentProfile()->aTourAward[nTrophy + TOURAWARD_ROOKIE_OF_YEAR].nDate,
                         szDate);
        return;
    }
    szDate[0] = '\0';
}

// FE message 606: a column of the season's trophy pArgs[0] as text. Only column 0, its title, is real.
void TrophyRoom_GetTourTrophyText(MsgArg* pArgs, MsgArg* pResult) {
    s32 nTrophy = pArgs[0].i;
    s32 nColumn = pArgs[1].i;
    char* szText = ((MsgString*)pArgs[2].p)->pStr;

    switch (nColumn) {
    case 0:
        strcpy(szText, gTourTrophyTitles[nTrophy]);
        break;
    case 1:
        strcpy(szText, "some year");
        break;
    case 2:
        strcpy(szText, "amount");
        break;
    }
}

// FE message 607: how many real-time events start in month pArgs[0] (0 to 11) and have their flag set in
// the profile.
void TrophyRoom_CountEventsInMonth(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile;
    s32 nMonth;
    s32 i;
    s32 nCount;
    CalendarDate date;
    s32 nEventMonth;
    s32 nUnused;

    nCount = 0;
    nMonth = pArgs[0].i + 1;
    pProfile = FE_GetCurrentProfile();
    for (i = 0; i < RTE_NUM_EVENTS; i++) {
        date = GM_RealtimeMode_GetStartDate(i);
        CalDate_GetMDY(&date, &nEventMonth, &nUnused, &nUnused);
        if (nEventMonth == nMonth && pProfile->aRTETrophyFlags[i]) {
            nCount++;
        }
    }
    pResult->i = nCount;
}

// FE message 613: placeholder texts for a trophy's name and date, made of the two numbers asked with.
void TrophyRoom_GetPlaceholderText(MsgArg* pArgs, MsgArg* pResult) {
    s32 nFirst = pArgs[0].i;
    s32 nSecond = pArgs[1].i;
    char* szDate = ((MsgString*)pArgs[3].p)->pStr;

    sprintf(((MsgString*)pArgs[2].p)->pStr, "trophy name %d %d", nFirst, nSecond);
    sprintf(szDate, "date %d %d", nFirst, nSecond);
}

// FE message 637.
void TrophyRoom_GetIndexMod4(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = pArgs[0].i % 4;
}

// FE message 638: the day the best medal of challenge group pArgs[0] was earned, in the text pArgs[1].
// Groups count from 1; the text is empty for group 0 and for a group without a medal.
void TrophyRoom_GetMedalDate(MsgArg* pArgs, MsgArg* pResult) {
    s32 nGroup = pArgs[0].i;
    char* szDate = ((MsgString*)pArgs[1].p)->pStr;
    SaveProfile* pProfile = FE_GetCurrentProfile();

    if (nGroup == 0) {
        szDate[0] = '\0';
        return;
    }
    if (pProfile->aMedal[nGroup - 1] != CHALLENGE_MEDAL_NONE) {
        CalDate_ToString(pProfile->aMedalDate[nGroup - 1], szDate);
        return;
    }
    szDate[0] = '\0';
}

// FE message 640: the name of ladder event pArgs[0]'s course in the text pArgs[1], and the day the event
// was won in the text pArgs[2] (empty while it is not).
void TrophyRoom_GetLadderAward(MsgArg* pArgs, MsgArg* pResult) {
    s32 nEvent = pArgs[0].i;
    char* szCourse = ((MsgString*)pArgs[1].p)->pStr;
    char* szDate = ((MsgString*)pArgs[2].p)->pStr;
    SaveProfile* pProfile = FE_GetCurrentProfile();

    strcpy(szCourse, gCourseNames[GameMode4_GetEventCourse(nEvent)]);
    if (pProfile->aLadderAward[nEvent].bWon) {
        CalDate_ToString(FE_GetCurrentProfile()->aLadderAward[nEvent].nDate, szDate);
        return;
    }
    szDate[0] = '\0';
}

// FE message 641: whether ladder event pArgs[0] is won, with its course in the int pArgs[1] points to.
void TrophyRoom_GetLadderEventCourse(MsgArg* pArgs, MsgArg* pResult) {
    s32 nEvent = pArgs[0].i;
    SaveProfile* pProfile = FE_GetCurrentProfile();

    *(s32*)pArgs[1].p = GameMode4_GetEventCourse(nEvent);
    pResult->i = pProfile->aLadderAward[nEvent].bWon;
}

// FE message 670: the icon of real-time event award pArgs[0], -1 while it is not won.
void TrophyRoom_GetRTEAwardIcon(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32 nAward = pArgs[0].i;

    if (pProfile->aRTEAward[nAward].bWon) {
        pResult->i = GM_RealtimeMode_GetIconIDByTrophyGroup(nAward);
        return;
    }
    pResult->i = -1;
}

// FE message 674: the day trophy ball pArgs[0] was won, as "Earned on ..." in the text pArgs[1] (empty
// while it is not).
void TrophyRoom_GetAwardEarnedText(MsgArg* pArgs, MsgArg* pResult) {
    s32 nAward = pArgs[0].i;
    char* szText = ((MsgString*)pArgs[1].p)->pStr;
    char szDate[12];

    if (FE_GetCurrentProfile()->aAward[nAward].bWon == 1) {
        CalDate_ToString(FE_GetCurrentProfile()->aAward[nAward].nDate, szDate);
        sprintf(szText, "Earned on %s", szDate);
        return;
    }
    szText[0] = '\0';
}
