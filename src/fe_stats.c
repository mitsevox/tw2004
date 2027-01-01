// fe_stats.c: the front end's PGA TOUR statistics screen, FE messages 521 to 526 (the
// UIStatsRankings_ functions). It fills the menus' text for the player's own line in each category
// and for the leader board of the chosen one, from the statistics PGATourSimulation.c keeps.

#include "game/frontend.h"
#include "frontend/fe.h"
#include "game/modes/pgatoursim.h"

// Per category: the title on the screen.
char* gStatsCategoryTitles[FE_STATS_NUM_CATEGORIES] = {
    "Season Money Leaders", "Career Money Leaders", "All-Around Ranking", "Total Rounds",
    "Scoring Average", "Total Driving", "Longest Drive", "Driving Distance", "Driving Accuracy",
    "Ball Striking", "Greens In Regulation (GIR)", "Putts Per Round", "Putting Average",
    "Sand Save %", "Scrambling", "Bounce Back", "Consecutive Cuts Made", "Total Eagles",
    "Holes Per Eagle", "Total Birdies", "Birdie Average", "Par 3 Birdie Leaders",
    "Par 4 Birdie Leaders", "Par 5 Birdie Leaders", "Birdie Conversion", "Par Breakers",
    "Par 3 Performance", "Par 4 Performance", "Par 5 Performance",
};
// Per category: the statistic it shows. The longest putt and the Player of the Year points have no
// category.
GM_Pga_StatTypes_t gStatsCategoryStats[FE_STATS_NUM_CATEGORIES] = {
    GM_PGA_STAT_SEASON_WINNINGS, GM_PGA_STAT_CAREER_WINNINGS, GM_PGA_STAT_ALLAROUND, GM_PGA_STAT_ROUNDS,
    GM_PGA_STAT_SCORING, GM_PGA_STAT_TOTALDRIVING, GM_PGA_STAT_LONGESTDRIVE, GM_PGA_STAT_DRIVING,
    GM_PGA_STAT_FAIRWAYS, GM_PGA_STAT_BALLSTRIKING, GM_PGA_STAT_GIR, GM_PGA_STAT_PUTTSPERROUND,
    GM_PGA_STAT_PUTTING, GM_PGA_STAT_SAVES, GM_PGA_STAT_SCRAMBLING, GM_PGA_STAT_BOUNCEBACK,
    GM_PGA_STAT_CONSECUTIVE_CUTS, GM_PGA_STAT_TOTAL_EAGLES, GM_PGA_STAT_HOLESPEREAGLE,
    GM_PGA_STAT_TOTAL_BIRDIES, GM_PGA_STAT_BIRDIESPERROUND, GM_PGA_STAT_PAR3BIRDS,
    GM_PGA_STAT_PAR4BIRDS, GM_PGA_STAT_PAR5BIRDS, GM_PGA_STAT_BIRDIECONVERSION, GM_PGA_STAT_PARBREAKERS,
    GM_PGA_STAT_PAR3PERFORMANCE, GM_PGA_STAT_PAR4PERFORMANCE, GM_PGA_STAT_PAR5PERFORMANCE,
};
// Per category: the units its value is printed with (PrintStatsWithUnits).
StatsUnits_t gStatsCategoryUnits[FE_STATS_NUM_CATEGORIES] = {
    UNITS_MONEY, UNITS_MONEY, UNITS_NONE, UNITS_NONE, UNITS_NONE, UNITS_NONE, UNITS_YARDS,
    UNITS_YARDS, UNITS_PERCENT, UNITS_NONE, UNITS_PERCENT, UNITS_NONE, UNITS_NONE, UNITS_PERCENT,
    UNITS_PERCENT, UNITS_PERCENT, UNITS_NONE, UNITS_NONE, UNITS_NONE, UNITS_NONE, UNITS_NONE,
    UNITS_NONE, UNITS_NONE, UNITS_NONE, UNITS_PERCENT, UNITS_PERCENT, UNITS_NONE, UNITS_NONE,
    UNITS_NONE,
};

// The category the leader board shows (StatsCategory).
s32 gStatsActiveCategory;

// Prints a statistic's value text with its units into dest: as it is, as money with thousands commas
// ("$1,234,567"), with " yds", or with "%".
static void PrintStatsWithUnits(const char* value, StatsUnits_t units, char* dest) {
    int moneyValue;
    char money[128];

    switch (units) {
    case UNITS_NONE:
        strcpy(dest, value);
        break;
    case UNITS_MONEY:
        moneyValue = atoi(value);
        UI_GetMoneyString(moneyValue, money);
        sprintf(dest, "$%s", money);
        break;
    case UNITS_YARDS:
        sprintf(dest, "%s yds", value);
        break;
    case UNITS_PERCENT:
        sprintf(dest, "%s%%", value);
        break;
    }
}

// FE message 521: the player's line in a category of the statistics screen (arguments: the category,
// then the title, value and place strings to fill): the category's title, the player's value with its
// units and the player's place in the statistic. "TODO" is never shown: every category has a statistic.
void UIStatsRankings_GetRow(MsgArg* pArgs, MsgArg* pResult) {
    int row = pArgs[0].i;
    char* name = ((MsgString*)pArgs[1].p)->pStr;
    char* valuestr = ((MsgString*)pArgs[2].p)->pStr;
    char* rankstr = ((MsgString*)pArgs[3].p)->pStr;
    GM_Pga_StatTypes_t mappedStat = gStatsCategoryStats[row];
    StatsUnits_t units = gStatsCategoryUnits[row];
    int userID = FE_GetCurrUserID();
    f32 value;
    char tempStr[17];

    strcpy(name, gStatsCategoryTitles[row]);
    if (mappedStat != GM_PGA_STAT_NONE) {
        value = GM_PgaTourSim_GetStatValueFromGolferID(userID, PGA_USER_GOLFER, mappedStat);
        GM_PgaTourSim_GetStatValString(mappedStat, value, tempStr);
        PrintStatsWithUnits(tempStr, units, valuestr);
        sprintf(rankstr, "%d", GM_PgaTourSim_GetStatRankFromGolferID(userID, PGA_USER_GOLFER, mappedStat));
    } else {
        sprintf(valuestr, "TODO");
        sprintf(rankstr, "TODO");
    }
}

// FE message 522: copies the name of the profile being worked on into the string argument, for the
// statistics screen.
void UIStatsRankings_GetProfileName(MsgArg* pArgs, MsgArg* pResult) {
    char* szOut = ((MsgString*)pArgs[0].p)->pStr;

    strcpy(szOut, FE_GetCurrentProfile()->szName);
}

// FE message 523: picks the category (a row of the statistics screen, not a statistic number) that the
// leader board shows.
void UIStatsRankings_SetActiveStat(MsgArg* pArgs, MsgArg* pResult) {
    gStatsActiveCategory = pArgs[0].i;
}

// FE message 524: a line of the chosen category's leader board (arguments: the row, FE_STATS_USER_ROW
// for the player's own line, then the place, name, played and value strings to fill): the golfer's
// place, name, tournaments or rounds played this season (blank for career money) and value with its
// units, percentages without the sign. "TODO" is never shown: every category has a statistic.
void UIStatsRankings_GetIndStatsRow(MsgArg* pArgs, MsgArg* pResult) {
    StatsUnits_t units;
    GM_Pga_StatTypes_t mappedStat;
    int userID;
    int golferID;
    int row = pArgs[0].i;
    char* rankstr = ((MsgString*)pArgs[1].p)->pStr;
    char* name = ((MsgString*)pArgs[2].p)->pStr;
    char* roundsEvents = ((MsgString*)pArgs[3].p)->pStr;
    char* valuestr = ((MsgString*)pArgs[4].p)->pStr;
    f32 value;
    char tempStr[17];

    userID = FE_GetCurrUserID();
    mappedStat = gStatsCategoryStats[gStatsActiveCategory];
    if (row == FE_STATS_USER_ROW) {
        golferID = PGA_USER_GOLFER;
    } else {
        golferID = GM_PgaTourSim_GetGolferIDFromStatRow(userID, mappedStat, row);
    }
    if (mappedStat != GM_PGA_STAT_NONE) {
        sprintf(rankstr, "%d", GM_PgaTourSim_GetStatRankFromGolferID(userID, golferID, mappedStat));
        strcpy(name, GM_PgaTourSim_GetNameFromGolferID(userID, golferID));
        if (gStatsActiveCategory == FE_STATS_CAREER_MONEY) {
            roundsEvents[0] = '\0';
        } else if (GM_PgaTourSim_GetStatView(mappedStat) == GM_PGA_STATVIEW_EVENTS) {
            sprintf(roundsEvents, "%d", GM_PgaTourSim_GetNEventsFromGolferID(userID, golferID));
        } else {
            sprintf(roundsEvents, "%d", GM_PgaTourSim_GetNRoundsFromGolferID(userID, golferID));
        }
        value = GM_PgaTourSim_GetStatValueFromGolferID(userID, golferID, mappedStat);
        GM_PgaTourSim_GetStatValString(mappedStat, value, tempStr);
        units = gStatsCategoryUnits[gStatsActiveCategory];
        if (units == UNITS_PERCENT) {
            units = UNITS_NONE;
        }
        PrintStatsWithUnits(tempStr, units, valuestr);
    } else {
        sprintf(rankstr, "TODO");
        sprintf(name, "TODO");
        sprintf(roundsEvents, "TODO");
        sprintf(valuestr, "TODO");
    }
}

// FE message 525: the leader board has a line for every tour golfer, the player included.
void UIStatsRankings_GetIndStatsNumRows(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = PGA_NUM_GOLFERS;
}

// FE message 526: the statistics screen has a line for every category.
void UIStatsRankings_GetNumRows(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_STATS_NUM_CATEGORIES;
}
