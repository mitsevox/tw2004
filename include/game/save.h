// save.h: the save profiles. gpSaveData points to one profile per player slot (PlayerNumber_t),
// 0x10600 bytes each: the unlocks, the awards, the saved replays and custom rounds, the challenge
// medals, the created golfer and the PGA TOUR season. Earnings.c keeps most of it. The profile is a
// memory-card record, its values big-endian.

#ifndef GAME_SAVE_H
#define GAME_SAVE_H

#include "golfer.h"
#include "game/modes/ladder.h"
#include "game/modes/rte.h"

// Course numbers (gCourseNames, game.h, has their names). 0..20 are the courses of the course table
// (gCourseInfo), 21 is no course, and from 22 on they are rounds whose 18 holes come from those courses.
typedef enum GM_CourseType_t {
    COURSE_PEBBLE = 0,
    COURSE_PRINCEVILLE = 1,
    COURSE_SAWGRASS = 2,
    COURSE_BLACK_ROCK_COVE = 3,
    COURSE_PENGUIN_FALLS = 4,
    COURSE_BETHPAGE_BLACK = 5,
    COURSE_ROYAL_BIRKDALE = 6,
    COURSE_SKILLZ = 7,              // "Skillz": the target games
    COURSE_BAY_HILL = 8,
    COURSE_THE_PREDATOR = 9,
    COURSE_SPYGLASS_HILL = 10,
    COURSE_POPPY_HILLS = 11,
    COURSE_THE_HIGHLANDS = 12,
    COURSE_SCOTTSDALE = 13,
    COURSE_TORREY_PINES = 14,
    COURSE_SAINTANDREWS = 15,
    COURSE_SAHALEE = 16,
    COURSE_JAPAN = 17,              // "Emerald Dragon"
    COURSE_WALLABY_CREEK = 18,
    COURSE_KAPALUA = 19,
    COURSE_PINEHURST = 20,
    COURSE_NA = 21,                 // "NA": no course; its unlock is GM_vIsCourseChoiceUnlocked's choice 2
    COURSE_TIGERS_DREAM_18 = 22,    // "Tiger's Dream 18": row 0 of the compilation table
    COURSE_RANDOM_18 = 23,          // "Random 18": holes drawn at random (GM_BuildRandom18)
    COURSE_COMPILATION_1 = 24,      // "Compilation 1" .. "Compilation 6": rows 1..6 of the
    COURSE_COMPILATION_2 = 25,      // compilation table
    COURSE_COMPILATION_3 = 26,
    COURSE_COMPILATION_4 = 27,
    COURSE_COMPILATION_5 = 28,
    COURSE_COMPILATION_6 = 29
} GM_CourseType_t;

// The lists of courses to draw holes from or count: all but Penguin Falls and Skillz, Pebble Beach twice.
#define COURSELIST_NUM_COURSES 20

// An award in a save profile: whether it is won, and when.
typedef struct Award {
    u8   bWon;                  // 0x0
    u8   unk1;
    u16  nDate;                 // 0x2  the day it was won (CalDate_GetToday)
} Award;

#define PGA_NUM_TOURNAMENTS 31      // a PGA TOUR season's tournaments; a season need not hold them all
#define PGA_MAX_ROUNDS      4       // the most rounds a tournament has
#define PGA_FULL_SEASON_EVENTS 15   // tournaments to start before the season's scoring lead and season
                                    // awards count

// How the player ended a tournament (PGATourSeason_EventData.nUserRankType).
typedef enum GM_PgaRankType_e {
    GM_PGA_RANKTYPE_DID_NOT_PLAY = 0,
    GM_PGA_RANKTYPE_CUT = 1,
    GM_PGA_RANKTYPE_PLACED = 2          // nUserRank is the place
} GM_PgaRankType_e;

// SaveProfile.aTourAward: the PGA TOUR season's awards (GM_PgaTourSim_CheckEndOfTournamentAward).
typedef enum TourAward {
    TOURAWARD_PLAYER_OF_MONTH = 0,      // one per month, January first
    TOURAWARD_ROOKIE_OF_YEAR = 12,      // the season's four trophies from here on
    TOURAWARD_PLAYER_OF_YEAR = 13,
    TOURAWARD_MONEY_LEADER = 14,
    TOURAWARD_SCORING_LEADER = 15,
    NUM_TOUR_AWARDS = 16
} TourAward;
#define TOURAWARD_NUM_TROPHIES 4

// SaveProfile.aMoneyListAward: the player's place in the tour's career winnings.
typedef enum MoneyListAward {
    MONEYLISTAWARD_LEADER = 0,
    MONEYLISTAWARD_TOP_5 = 1,
    MONEYLISTAWARD_TOP_25 = 2,
    SAVE_NUM_MONEY_LIST_AWARDS = 3
} MoneyListAward;

// A tournament of the season in a save profile.
typedef struct PGATourSeason_EventData {
    char szChampName[0x10];     // 0x00  the tournament's champion
    s32  nChampScore;           // 0x10
    u16  nEventPar;             // 0x14
    u16  nUserBracket;          // 0x16  the player's bracket when it was played
    s32  nUserScore;            // 0x18
    s32  nUserRank;             // 0x1C  the player's finishing place
    s32  nUserRankType;         // 0x20  GM_PgaRankType_e
} PGATourSeason_EventData;

// The tour golfers: 174 pros (the table the 'PGST' stream object fills) and the player.
#define PGA_NUM_PROS        174
#define PGA_USER_GOLFER     174     // the player's golfer id
#define PGA_NUM_GOLFERS     175
#define PGA_USER_ENTRANT    0       // the player's entrant number, when in a tournament's field
#define PGA_MAX_ENTRANTS    128     // the table of a tournament's field
#define PGA_MIN_ENTRANTS    100     // the smallest field
#define PGA_CUT_PLACE       70      // the last place that makes the cut, ties included
#define PGA_NUM_PAID_PLACES 70      // the places with a share of the purse

// One golfer's season counts, from which each tour statistic is worked out (0x58 bytes). The
// profile keeps one per tour golfer (PGATourSimulation.c simulates the pros'); the player's round
// is counted in gPgaRoundStats and added to the player's own
// (GameModeDriverPGATour_CommitUserRoundStatCounts).
typedef struct GM_Pga_StatCounts {
    u16  nEvents;               // 0x00  tournaments started (counted in a first round)
    u16  nRounds;               // 0x02
    u16  longestDrive;          // 0x04
    u16  nDrives;               // 0x06
    u32  totalDriveDistance;    // 0x08  all drives together
    u16  longestPutt;           // 0x0C
    u16  nFairwaysHit;          // 0x0E
    u16  nFairwaysPossible;     // 0x10
    u16  nGreensHit;            // 0x12  greens in regulation
    u16  nHoles;                // 0x14
    u16  nPutts;                // 0x16
    u16  nGIRPutts;             // 0x18  putts on greens hit in regulation
    u16  nBunkerSaves;          // 0x1A
    u16  nBunkers;              // 0x1C
    u16  nNonGIRPars;           // 0x1E  pars on greens missed in regulation
    u16  nBirdiesAfterBogey;    // 0x20
    u16  nBogeysOrWorse;        // 0x22
    u16  nEagles;               // 0x24
    u16  nBirdies;              // 0x26  birdies or better
    u16  nPar3Birdies;          // 0x28
    u16  nPar3Holes;            // 0x2A
    u16  nPar4Birdies;          // 0x2C
    u16  nPar4Holes;            // 0x2E
    u16  nPar5Birdies;          // 0x30
    u16  nPar5Holes;            // 0x32
    u16  nGIRBirdies;           // 0x34  birdies on greens hit in regulation
    u16  nStrokes;              // 0x36
    u16  nPar3Strokes;          // 0x38
    u16  nPar4Strokes;          // 0x3A
    u16  nPar5Strokes;          // 0x3C
    u8   unk3E[2];
    u32  seasonWinnings;        // 0x40
    u32  monthlyWinnings;       // 0x44  at a month's end the player gets that month's award if no pro
                                //       has more, then every golfer's is cleared
                                //       (GM_PgaTourSim_CheckEndOfTournamentAward)
    u16  nSeasonWins;           // 0x48
    u8   playerOfYearPoints;    // 0x4A  1 a win, 3 more where GameModeDriverPGATour_GetEventInfo's
                                //       isAMajor is set
    u8   nCareerStatStart;      // 0x4B  the counts from here on are kept from season to season
    u16  nConsecutiveCuts;      // 0x4C
    u8   unk4E[2];
    u32  careerWinnings;        // 0x50
    u16  nCareerWins;           // 0x54  kept from season to season
    u8   unk56[2];
} GM_Pga_StatCounts;
LAYOUT_ASSERT(GM_Pga_StatCounts, 0x58);

// An entrant of the current tournament in a save profile (0x1C bytes; GetEntrantMCPtr).
typedef struct PgaTourSim_Entrant_MC_t {
    s16  nGolfer;               // 0x00  golfer id (PGA_USER_GOLFER: the player)
    s16  nTargetScore;          // 0x02  the four-round total the simulation aims at
    s32  aRoundStrokes[PGA_MAX_ROUNDS]; // 0x04  per round
    s32  bWasCut;               // 0x14  set with the golfer's consecutive-cuts count cleared
    s32  nWinnings;             // 0x18  its share of the purse (SplitWinnings)
} PgaTourSim_Entrant_MC_t;
LAYOUT_ASSERT(PgaTourSim_Entrant_MC_t, 0x1C);

// The current tournament's field in a save profile (0xE04 bytes, cleared as one).
typedef struct PgaTourSim_Tournament_MC_t {
    s16  nEntrants;             // 0x000  (GM_PgaTourSim_GetNumEntrants)
    s16  nWinner;               // 0x002  the winning entrant, -1 while the tournament is on
    PgaTourSim_Entrant_MC_t aEntrants[PGA_MAX_ENTRANTS];   // 0x004
} PgaTourSim_Tournament_MC_t;
LAYOUT_ASSERT(PgaTourSim_Tournament_MC_t, 0xE04);

// The PGA TOUR in a save profile (0x4E9C bytes, cleared as one): the season, every tour golfer's
// season counts, and the current tournament's field.
typedef struct SeasonInfo {
    s32  nSeason;               // 0x0000  0 = 2004
    s32  nEvent;                // 0x0004  the current tournament
    s32  nRound;                // 0x0008  its round
    PGATourSeason_EventData aEvents[PGA_NUM_TOURNAMENTS];   // 0x000C
    GM_Pga_StatCounts aStats[PGA_NUM_GOLFERS];  // 0x0468  per golfer id
    PgaTourSim_Tournament_MC_t field;           // 0x4090
    u16  nEventsStarted;        // 0x4E94  tournaments started (counted in a first round,
                                //         GameModeDriverPGATour_EndGame)
    u16  nWinStreak;            // 0x4E96  tournaments won in a row: +1 for a win, 0 when the
                                //         player plays one and does not win
                                //         (GM_PgaTourSim_CheckEndOfTournamentAward)
    u16  nParRoundStreak;       // 0x4E98  rounds in a row whose first 17 holes took no more strokes
                                //         than the par of all 18, counted on the 18th
                                //         (GameModeDriverPGATour_EndHole)
    u16  nMajorWins;            // 0x4E9A  majors won (GM_PgaTour_EventSlot_t.isAMajor;
                                //         GM_PgaTourSim_CheckEndOfTournamentAward)
} SeasonInfo;
LAYOUT_ASSERT(SeasonInfo, 0x4E9C);

// A saved custom round (0x70 bytes): 18 holes, each a hole number and the course it is from. A new
// profile has three, emptied by the profile setup.
typedef struct SavedRound {
    u8   bInUse;                // 0x00  the custom round is in use (GM_vSetSavedRoundInUse,
                                //       GM_vIsCustomRoundUsed); cleared by the setup
    char szName[0x14];          // 0x01  the round's name, shown as its course (GameUICommands.c)
    s8   nMenuOnlyValue;        // 0x15  set to 1 by the setup; only menu messages 214 and 221
                                //       set and read it
    s8   nHoleNum[18];          // 0x16  -1 = none
    s32  nCourse[18];           // 0x28
} SavedRound;

#define NUM_SAVED_ROUNDS 3      // the setup's loop count

// A PGA TOUR tournament won, in a save profile (8 bytes): filled in when the player finishes first
// (GameModeDriverPGATour_EndTournament).
typedef struct TourWin {
    Award award;                // 0x0  won, and the day (GM_Earnings_GiveAwardToUser)
    u16  nScore;                // 0x4  the player's score (GM_PgaTourSim_GetTotalScoreFromEntrantID,
                                //      as PGATourSeason_EventData.nUserScore)
    u16  nPrizeThousands;       // 0x6  the tournament's first prize in thousands of dollars
                                //      (GM_PgaTour_Winnings_t.firstWinnings; PGATourWins_GetDetails
                                //      reads it unsigned)
} TourWin;

#define PGA_NUM_SPONSORSHIPS 11 // the sponsorship slots in a save profile
#define CRAP_NUM_SPONSORS 16    // the brands a Create-A-Player asset can have (gCrAPSponsorNames)

// A sponsorship slot in a save profile (the slots' terms are the tour's GM_PgaTour_SponsorshipSlot_t). Slot
// i is signed once the game progress reaches its level (FE_PGATourMessages.c PGASponsor_SignNext),
// with a sponsor picked at random; each worn Create-A-Player asset of that sponsor then pays the
// slot's bonus cash (FE_CrAP_CollectSponsorshipItems). gStartingSponsor is one more, outside the
// profiles: the sponsor a new profile starts with (UserManager_OpenOnce clears it;
// UserInfo_ResetUserInfo copies it into slot 0).
typedef struct SponsorSlot {
    u8   bSigned;               // 0x0  the slot is signed
    u8   unk1;
    s16  nSponsor;              // 0x2  the sponsor: a Create-A-Player asset's sponsorID (one of
                                //      gPgaSponsorChoices)
} SponsorSlot;
LAYOUT_ASSERT(SponsorSlot, 4);

// A logo's shape: 64 x 64 (drawn into the texture "__LogoSquare") or 128 x 32 ("__LogoRect").
#define LOGO_SQUARE 0
#define LOGO_RECT   1
#define LOGO_SQUARE_WIDTH   64
#define LOGO_SQUARE_HEIGHT  64
#define LOGO_RECT_WIDTH     128
#define LOGO_RECT_HEIGHT    32
#define LOGO_NUM_PIXELS     0x1000      // the same for both shapes
#define LOGO_NUM_COLORS     256         // in the palette all logos share

// A saved user logo (0x1022 bytes): the profile holds five and the logo editor (FE_LogoDesign.c,
// FE_LogoDesign_GetCurrentLogo) edits the one its FE_LogoDesignMgr_t.nLogo names.
typedef struct LogoRecord {
    u8   aPixels[LOGO_NUM_PIXELS];  // 0x0000  palette indexes, row by row
    char szName[0x20];          // 0x1000
    u8   bSaved;                // 0x1020  kept by GM_vSaveLogo (clear: not made yet)
    u8   nShape;                // 0x1021  LOGO_SQUARE or LOGO_RECT
} LogoRecord;
LAYOUT_ASSERT(LogoRecord, 0x1022);
#define SAVE_NUM_LOGOS 5        // SkinChoices.aLogo: a profile's user logos

// A part's (or a set's) choice: its variant and that variant's option. For a set, the variant is
// an entry of its SkinDesc.pSetVariants run and the option one of that entry's pSetOptions run.
typedef struct SkinChoice {
    s32  nVariant;              // 0x0  -1 none
    s32  nOption;               // 0x4  -1 none
} SkinChoice;
LAYOUT_ASSERT(SkinChoice, 8);

// The room SkinChoices has for a skin's choices.
#define SKINCHOICES_MAX_PARTS       40  // of the body's skin
#define SKINCHOICES_MAX_SETS        116
#define SKINCHOICES_MAX_CLUB_PARTS  10  // of each club skin
#define SKINCHOICES_MAX_CLUB_SETS   10

#define CRAP_NUM_SLIDERS 26     // the created golfer's body and face sliders
#define CRAP_NUM_ITEM_SLOTS 53  // where the created golfer wears an asset, one in each
#define CRAP_MAX_ASSETS 3000    // the most Create-A-Player assets a profile keeps bits for
#define CRAP_NUM_ASSET_WORDS ((CRAP_MAX_ASSETS + 31) / 32)

// What a custom animation of the created golfer is played for.
typedef enum CustomAnim_Category_e {
    CUSTOMANIM_GOOD_PUTT = 0,   // the strongest good reaction to a putt
    CUSTOMANIM_BAD_PUTT = 1,    // one of the bad ones
    CUSTOMANIM_SWING = 2        // the swing with the driver and the fairway woods
} CustomAnim_Category_e;
#define CRAP_MAX_CUSTOM_ANIMS 8     // of each kind of putt reaction

// A golfer's look as kept outside the skins: SaveProfile.choices from 0x5500 (the created golfer),
// or what Character.pChoices points at. SkinPart_ApplyBodyChoices fills it from the body's skin
// or the skin from it; SkinPart_ApplyClubChoices gives the six club skins theirs;
// char_tex_manager.c puts its logos on the model.
typedef struct SkinChoices {
    // The created golfer's custom animations, by their clips' names. They replace the golfer's own
    // (AnimLib_ApplyCustomAnims).
    s8   nGoodPuttAnims;        // 0x000
    char aGoodPuttAnims[CRAP_MAX_CUSTOM_ANIMS][0x10];   // 0x001  CUSTOMANIM_GOOD_PUTT
    s8   nBadPuttAnims;         // 0x081
    char aBadPuttAnims[CRAP_MAX_CUSTOM_ANIMS][0x10];    // 0x082  CUSTOMANIM_BAD_PUTT
    s8   nSwingAnims;           // 0x102  0 or 1
    char szSwingAnim[0x10];     // 0x103  CUSTOMANIM_SWING
    s8   bLeftHanded;           // 0x113  the created golfer is left-handed
                                //        (FE_SetProfileLeftHanded; FEgolferanim.c hands it on with
                                //        FE_CRAPSetHandednessForScreen)
    SkinChoice aParts[SKINCHOICES_MAX_PARTS];   // 0x114  the body's, per part (-1 -1 throughout: not set yet)
    SkinChoice aSets[SKINCHOICES_MAX_SETS];     // 0x254  the body's, per set
    SkinChoice aClubParts[CLUBCLASS_NUM][SKINCHOICES_MAX_CLUB_PARTS];   // 0x5F4  the club skins',
                                //        per club class (CharSkinSet.apSkins)
    SkinChoice aClubSets[CLUBCLASS_NUM][SKINCHOICES_MAX_CLUB_SETS];     // 0x7D4
    s8   aSliders[CRAP_NUM_SLIDERS];    // 0x9B4  the sliders, in percent (CharSliders.c)
    u8   unk9CE[2];
    LogoRecord aLogo[SAVE_NUM_LOGOS];   // 0x9D0  the user logos (textures "_usrtextr0".."_usrtextr4")
    u8   nGender;               // 0x5A7A  (the profile's 0xAF7A) the created golfer's gender
                                //         (GM_vSetCrAPGolferInfo, which makes it the database's
                                //         current one); read back signed
    u8   unk5A7B;
} SkinChoices;
LAYOUT_ASSERT(SkinChoices, 0x5A7C);

// A saved shot (gReplayData): the random seed, the player as the shot was struck, and the conditions.
typedef struct REPLAY_MOMENT_t {
    u32    nSeed;               // 0x000
    u8     unk4[4];
    Player player;              // 0x008  the player just before the shot
    s32    nCourse;             // 0xF00
    s16    nHole;               // 0xF04
    s8     nTeeSet;             // 0xF06
    s8     nPinSet;             // 0xF07  the session's pin set when the shot was saved
    f32    fForwardSpin;        // 0xF08  } the spin the player put on the shot in flight
    f32    fSideSpin;           // 0xF0C  } (REPLAY_SaveSpin)
    u8     bShotSaved;          // 0xF10  a shot is saved here and can be replayed
    u8     unkF11;
    s16    nWeather;            // 0xF12  the weather option (WEATHER_OPTION_*); changing weather is
                                //        saved as what it was: rain or clear
    s16    nWeatherAmount;      // 0xF14  how hard it rained (Weather_GetRainStrength) x 100
    s16    nWindDir;            // 0xF16
    s16    nWindSpeed;          // 0xF18
    s16    nGreenSpeed;         // 0xF1A  -> Physics_SetGreenSpeedByType
    s16    nFairwaySpeed;       // 0xF1C  -> Physics_SetFairwaySpeedByType
    s16    nRough;              // 0xF1E  -> Physics_SetRoughLengthByType
    s16    nStrokes;            // 0xF20  strokes on the hole before the shot
} REPLAY_MOMENT_t;
LAYOUT_ASSERT(REPLAY_MOMENT_t, 0xF28);

// The profile's par 5 eagles, by GM_ConvertCourseAndHoleToPar5EagleIndex. The last four, all on Penguin
// Falls, are kept apart from the rest.
#define SAVE_NUM_FIRST_PAR5S 71
#define SAVE_NUM_EXTRA_PAR5S 4
#define SAVE_NUM_PAR5S (SAVE_NUM_FIRST_PAR5S + SAVE_NUM_EXTRA_PAR5S)

// What UserInfo_GetPar5EagleStat and UserInfo_SetPar5EagleStat get and set.
#define PAR5STAT_EAGLED 0       // the par 5 has been eagled
#define PAR5STAT_DATE   1       // when

#define SAVE_TOP_TOUR_CARD_LEVEL 6      // the highest SaveProfile.nTourCardLevel

// A bit of SaveProfile.aUserFlags.
#define USERFLAG_GBA_UNLOCKS 1  // the Game Boy Advance link's unlocks were given
#define NUM_USERFLAGS 2

// How many of each thing a profile keeps a win or an unlock for.
#define SAVE_NUM_REWARDS            18
#define SAVE_NUM_RTE_AWARDS         75  // the real-time event award ids
#define SAVE_NUM_AWARDS             39  // the trophy balls
#define SAVE_NUM_GAME_AWARDS        23  // the first of them: the rest are the PGA TOUR and career awards
#define SAVE_NUM_CHALLENGE_GROUPS   29
#define SAVE_NUM_TROPHY_REPLAYS     5   // the trophy balls whose shot is kept

#define SAVE_SECOND_NAME 10     // in SaveProfile.szName: where its second string starts
#define SAVE_START_CASH 25000   // the money a new profile starts with

// The trophy balls the code knows by number. From AWARD_HOLES_IN_ONE on they are the PGA TOUR and career
// awards (EarningsManager_CheckTrackingTigerStats); "season" ones count only tournaments played.
typedef enum TrophyBall_t {
    AWARD_ALL_MEDALS = 12,          // a medal in every Play Now challenge group and a TOUR card
    AWARD_WORLD_FINAL = 15,         // the ladder's last event won
    AWARD_FULL_PROGRESS = 22,       // given only with the game 100% complete (GM_GetGameProgress)
    AWARD_HOLES_IN_ONE = 23,        // more than 18 holes in one
    AWARD_SEASON_TOP_25 = 24,       // in the top 25 of every tournament of the season
    AWARD_STAT_LEADER = 25,         // leads the tour in at least 15 statistics at the season's end
    AWARD_BIRDIE_LEADER = 26,       // leads it in birdies on par 3s, on par 4s and on par 5s
    AWARD_BIRDIE_AVERAGE = 27,      // more than 4.25 birdies a round over the season
    AWARD_SPECIAL_CHALLENGE = 28,   // gold in the special Play Now challenge (PlayNow_IsSpecialChallenge)
    AWARD_CAREER_MONEY_LEADER = 29,
    AWARD_SEASON_UNDER_PAR = 30,    // under par in every tournament of the season
    AWARD_WIN_STREAK = 31,          // more than 11 tournaments won in a row
    AWARD_LOW_ROUND = 32,           // a round in fewer than 59 strokes
    AWARD_SCORING_AVERAGE = 33,     // under 68.17 strokes a round over the season
    AWARD_WIN_RATE = 34,            // more than 28% of the tournaments won, after more than 100
    AWARD_PAR_ROUND_STREAK = 35,    // more than 66 rounds in a row not over par
    AWARD_MAJOR_WINS = 36,          // more than 18 majors won
    AWARD_SEASON_WINS = 37,         // at least 10 tournaments won in a season
    AWARD_SEASON_WINNINGS = 38      // more than $9,188,321 won in a season
} TrophyBall_t;

// The caddie's tips (CaddieTips.c), one for each thing about a shot that brings a tip up.
typedef enum CaddieTip {
    CADDIETIP_GENERAL_WIND = 0,
    CADDIETIP_INTO_WIND,
    CADDIETIP_WITH_WIND,
    CADDIETIP_PENALTY_LIE,
    CADDIETIP_ROUGH_LIE,
    CADDIETIP_SAND_LIE,
    CADDIETIP_DOWNHILL_LIE,
    CADDIETIP_UPHILL_LIE,
    CADDIETIP_WEATHER,
    CADDIETIP_LONG_TEE_SHOT,
    CADDIETIP_MEDIUM_TEE_SHOT,
    CADDIETIP_SPIN_SHOT,
    CADDIETIP_TEE_SPIN_SHOT,
    CADDIETIP_DISABLED,         // never shown
    CADDIETIP_FLOP_SHOT,
    NUM_CADDIE_TIPS
} CaddieTip;

// One save profile (0x10600 bytes).
typedef struct SaveProfile {
    u8   bActive;               // 0x00000  1: the slot holds a profile; payouts are scaled and
                                //          awards given only then
    char szName[0x1C - 0x1];    // 0x00001  the profile's name, compared with the record holders';
                                //          a second string at SAVE_SECOND_NAME (GM_vGetProfileSecondName)
    u8   aGolferUnlocked[FIRST_CREATED_GOLFER];   // 0x0001C  per golfer (UserInfo_UnlockGolfer sets,
                                //          UserInfo_IsGolferAvailable tests)
    u8   aCourseUnlocked[23];   // 0x0003A  per course
    u8   aRewardUnlocked[SAVE_NUM_REWARDS];     // 0x00051  per reward (UserInfo_UnlockReward sets)
    u8   unk63;
    s32  nTotalCash;            // 0x00064  all the money ever won: every payout is added
                                //          (GM_Earnings_AwardMoney), and what a target game takes
                                //          back comes off, but nothing spent does; a course unlocks
                                //          when it reaches the course's price
                                //          (GM_Earnings_CheckUnlockCourses)
    s32  nUnread;               // 0x00068  cleared by the profile setup (UserInfo_ResetUserInfo)
    s32  nCurrentCash;          // 0x0006C  the money to spend: every payout and a sponsorship's
                                //          start cash are added, the menus set it (the pro shop)
    u8   bChanged;              // 0x00070  set when a statistic, an award or money changes or a
                                //          challenge starts; cleared when a round is set up
                                //          (GameModeCore.c)
    u8   unk71[3];
    // The profile's statistics (GM_RecordIndividualShotStats / HoleStats / RoundStats), shown by
    // the menus (FE_MessageTable.c); counted only with mulligans off.
    s32  nStrokeRounds;         // 0x00074  stroke-play rounds counted
    s32  nStrokeRoundStrokes;   // 0x00078  their strokes
    s32  nRounds;               // 0x0007C  full rounds counted
    s32  nPuttHoles;            // 0x00080  holes whose putts are counted (fewer than
                                //          HOLE_PUTTS_NOT_COUNTED)
    s32  nPutts;                // 0x00084  their putts
    s32  nDrives;               // 0x00088  drives counted (the tee shot of a par 4 or 5 off the tee
                                //          box)
    s32  nDriveDistance;        // 0x0008C  their yards together
    s32  nFairways;             // 0x00090  par 4 and 5 holes counted
    s32  nFairwaysHit;          // 0x00094  those where the player's fairways was set
    s32  nHoles;                // 0x00098  every hole counted
    s32  nGreensHit;            // 0x0009C  those where the player's gir was set
    s32  nLongestDrive;         // 0x000A0  the longest of those drives, in yards
    s32  nLongestPutt;          // 0x000A4  the longest putt holed, in feet
    s32  nBestRound;            // 0x000A8  the best stroke-play round (0: none yet)
    s32  nHolesInOne;           // 0x000AC  holes by their score: a hole in one
    s32  nAlbatrosses;          // 0x000B0  3 under par
    s32  nEagles;               // 0x000B4  2 under
    s32  nBirdies;              // 0x000B8  1 under
    s32  nPars;                 // 0x000BC
    s32  nBogeys;               // 0x000C0  1 over
    s32  nDoubleBogeys;         // 0x000C4  2 or more over
    TourWin aTourWins[PGA_NUM_TOURNAMENTS];     // 0x000C8  one per PGA TOUR tournament
    Award aTourAward[NUM_TOUR_AWARDS];  // 0x001C0  TourAward; the won ones count for
                                //          GM_GetBonusProgress
    Award aMoneyListAward[SAVE_NUM_MONEY_LIST_AWARDS];  // 0x00200  the player's career winnings
                                //          first, in the top 5 and in the top 25 of the tour's money list
                                //          (GM_PgaTourSim_CheckEndOfTournamentAward)
    Award aRTEAward[SAVE_NUM_RTE_AWARDS];  // 0x0020C  per real-time event award id
    Award aLadderAward[LADDER_NUM_EVENTS];  // 0x00338  per ladder event
    Award aAward[SAVE_NUM_AWARDS];  // 0x0039C  the trophy balls (GM_Earnings_AwardTrophyBall): the
                                //          first SAVE_NUM_GAME_AWARDS count in GM_GetGameProgress, the
                                //          PGA TOUR and career awards in GM_GetBonusProgress
    REPLAY_MOMENT_t aReplay[SAVE_NUM_TROPHY_REPLAYS];   // 0x00438  a saved shot each, kept with awards
                                //          0, 6, 9, 3 and 13 (GM_Earnings_AwardTrophyBall)
    s32  nTourCardLevel;        // 0x05000  0..6: level 1 comes from the lessons (GameMode11), the rest
                                //          from EarningsManager_CheckEndOfGameAwards; it scales payouts
                                //          (GM_Earnings_ComputeTOURCardModifiers)
    u8   bPar5Eagled[SAVE_NUM_FIRST_PAR5S];     // 0x05004  per par 5: the profile has eagled it
    u8   unk504B;
    s32  nPar5EagleDate[SAVE_NUM_FIRST_PAR5S];  // 0x0504C  and when (packed by FE_DateToInt)
    s32  nUnreadMedal;          // 0x05168  set to CHALLENGE_MEDAL_NONE with the medals by the profile setup
    s32  aMedal[SAVE_NUM_CHALLENGE_GROUPS];     // 0x0516C  the best medal per challenge group
                                //          (MedalType)
    u8   unk51E0[4];
    u16  aMedalDate[SAVE_NUM_CHALLENGE_GROUPS]; // 0x051E4  the day each was earned (CalDate_GetToday)
    u8   unk521E[0x5220 - 0x521E];
    u8   aTipsSeen[NUM_CADDIE_TIPS];    // 0x05220  per CaddieTip: its full tip was shown
    u8   bCaddieTipsOff;        // 0x0522F  the full caddie tips are off (UI command 75,
                                //          GM_vDisableCaddieTips): CTIP_ShowCaddieTip only shows
                                //          short tips
    SavedRound aSavedRound[NUM_SAVED_ROUNDS];   // 0x05230
    GolferData_t createdGolfer; // 0x05380  the created golfer's record (FE_spGetGolfer: golfers
                                //          from FIRST_CREATED_GOLFER on are read here)
    u8   aUnread[0x54C2 - 0x54C0]; // 0x054C0
    // The created golfer kept in this slot (golfer FIRST_CREATED_GOLFER + the slot), copied into
    // the session's TCharacterStyle by Session_SetCharacterStyle (globals.c).
    s8   nGolferGlove;          // 0x054C2  -> TCharacterStyle.nGlove (front-end messages 264, 265)
    u8   unk54C3[5];
    u64  aGolferNames[NUM_STYLE_NAMES];  // 0x054C8  -> TCharacterStyle.aUnreadNames
    s8   nGolferBallLogo;       // 0x054F8  -> TCharacterStyle.nBallLogo; FE_CrAP_TryBallSwappingAsset
                                //          stores a ball's index there (DynObj_GetGolfBallLogoIndex,
                                //          -1: none)
    u8   nGolferBallType;       // 0x054F9  -> TCharacterStyle.nUnreadBallType
    u8   unk54FA[0x5500 - 0x54FA];
    // The created golfer's look: the body's parts and sets (FE_CrAP_SaveBodySkinChoices), its six
    // other skins' (FE_CrAP_SaveClubSkinChoices), its sliders and its logos. char.c hands it to the
    // character (Character_SetClubsAndClothes passes FE_GetCurrentProfile() + 0x5500 as a
    // SkinChoices*).
    SkinChoices choices;        // 0x05500
    s8   nDateMonth;            // 0x0AF7C  } a date, set and read by menu messages packed as
    s8   nDateDay;              // 0x0AF7D  } FE_DateToInt packs it (FE_CrAPMessages.c
    s16  nDateYear;             // 0x0AF7E  } GM_vSetCrAPGolferInfo, GM_vGetCrAPGolferInfo)
    s32  aEquippedAssets[CRAP_NUM_ITEM_SLOTS];  // 0x0AF80  per slot: a Create-A-Player asset (FE_CrAPDB.c
                                //          FE_CrAP_GetEquippedAsset), -1 for none; an asset's itemSlot is its
                                //          slot
    // Four bit arrays with a bit per Create-A-Player asset (BitArray_TestBit tests a bit).
    u32  aAssetLocked[CRAP_NUM_ASSET_WORDS];    // 0x0B054  the asset was locked (FE_CrAP_IsItemLocked)
                                //          when last checked
    u32  aAssetOwned[CRAP_NUM_ASSET_WORDS];     // 0x0B1CC  owned: set for the level-0 assets and when bought
                                //          (GM_vPurchaseCrAPItem), cleared when sold; an asset of
                                //          lock mode CRAP_LOCK_OWNED stays locked until the bit its
                                //          FE_CrAP_GetPartGMLockValByAssetNum names is set
    u32  aAssetNew[CRAP_NUM_ASSET_WORDS];       // 0x0B344  unlocked since it was last seen
                                //          (GM_vCheckCrAPUnlocks)
    u32  aAssetMarkedNew[CRAP_NUM_ASSET_WORDS]; // 0x0B4BC  a new one the menus marked (GM_vMarkNewCrAPItem);
                                //          GM_vClearMarkedNewCrAPItems clears both bits
    SeasonInfo tour;            // 0x0B634
    u8   aRTETrophyFlags[RTE_NUM_EVENTS];  // 0x104D0  per real-time event, by the ids of
                                //          GM_RealtimeMode_GetStartDate (0..117). No code sets one;
                                //          TrophyRoom_CountEventsInMonth counts them in a month
    u8   unk10546[0x10548 - 0x10546];
    u32  aUserFlags[1];         // 0x10548  USERFLAG_* bits; the menus set and read bits by number too
    SponsorSlot aSponsor[PGA_NUM_SPONSORSHIPS];     // 0x1054C  the sponsorship slots; cleared by the
                                //          profile setup; FE_CrAP_IsItemLocked's CRAP_LOCK_SPONSOR (a sponsor
                                //          signed) and CRAP_LOCK_NUM_SPONSORS (so many slots) read them
    u8   bPar5EagledExtra[SAVE_NUM_EXTRA_PAR5S];    // 0x10578  } the last par 5s, as bPar5Eagled and
    s32  nPar5EagleDateExtra[SAVE_NUM_EXTRA_PAR5S]; // 0x1057C  } nPar5EagleDate
    u8   unk1058C[0x10600 - 0x1058C];
} SaveProfile;
LAYOUT_ASSERT(SaveProfile, 0x10600);

#define SAVE_NUM_SLOTS 5        // gpSaveData's profiles, one per player slot

// The session's record tables as the save file keeps them: a copy of gSession from aCourseRecord
// to aLongDriveRecords (0xF00..0x5B2C, the same layout). The replay recorder (Replay.c) keeps one too.
typedef struct GAME_RECORDS_t {
    CourseRecord aCourseRecord[NUM_COURSE_RECORDS];    // 0x0000
    GLOBAL_RECORD_t aAllTimeRecords[RECORD_NUM_COURSE_KINDS][RECORD_NUM_PLACES];    // 0x41A0
    GLOBAL_RECORD_t aSkillZoneRecords[RECORD_NUM_SKILLZONE_HOLES][RECORD_NUM_SKILLZONE_TYPES]
                                     [RECORD_NUM_PLACES];   // 0x44C0
    GLOBAL_RECORD_t aLongDriveRecords[RECORD_NUM_LONG_DRIVE_HOLES][RECORD_NUM_LONG_DRIVE_TYPES]
                                     [RECORD_NUM_PLACES];   // 0x4844
} GAME_RECORDS_t;
LAYOUT_ASSERT(GAME_RECORDS_t, 0x4C2C);

extern SaveProfile* gpSaveData;         // the save profiles, SAVE_NUM_SLOTS of them (PlayerNumber_t)
extern SaveProfile* gpPasswordUnlocks;  // unlocks that hold for every profile: the starting ones
                                        // (PasswordManager_SetDefaults) and the cheat codes'
extern SponsorSlot gStartingSponsor;    // a new profile's first sponsor (see SponsorSlot)

// The cheats that only set a bit, by their bit in gPasswordEnteredBits.
typedef enum PasswordType {
    PASSWORD_ALL_FREE = 0,      // a billion in cash in a new profile, and every Create-A-Player item
                                // unlocked; no code sets it
    PASSWORD_A,                 // the codes "A" to "E" each unlock the Create-A-Player items that ask
    PASSWORD_B,                 // for them (FE_CrAP_IsItemLocked)
    PASSWORD_C,
    PASSWORD_D,
    PASSWORD_E,
    PASSWORD_SHERWOOD_TARGET,   // "SHERWOOD TARGET"
    NUM_PASSWORDS
} PasswordType;
#define NUM_ITEM_PASSWORDS 5    // PASSWORD_A to PASSWORD_E

extern u32 gPasswordEnteredBits[8];     // the cheats entered, a bit per PasswordType
extern u32 gSponsorPasswordBits[CRAP_NUM_SPONSORS];     // the sponsors whose code was entered, a bit each

#define NUM_START_UNLOCKED_GOLFERS 16
#define NUM_START_LOCKED_GOLFERS 14
#define NUM_START_LOCKED_COURSES 6
extern s32 gStartUnlockedGolfers[NUM_START_UNLOCKED_GOLFERS];   // the golfers a new profile has
extern s32 gStartLockedGolfers[NUM_START_LOCKED_GOLFERS];   // } the golfers and the courses it lacks
extern s32 gStartLockedCourses[NUM_START_LOCKED_COURSES];   // } (GM_GetGameProgress counts them)

// user.c
void UserManager_OpenOnce(void);
void UserManager_CloseOnce(void);
u8   PasswordManager_IsPasswordEntered(PasswordType passwordType);
u8   PasswordManager_IsSponsorshipPasswordEntered(int index);
u8   PasswordManager_TestPassword(char* password);
void PasswordManager_SetDefaults(void);
void UserInfo_InitSlot(int nSlot);
void UserInfo_CreateDummyUserInfo(void);
void UserInfo_ResetUserInfo(SaveProfile* pProfile);
void UserInfo_SetUserName(SaveProfile* pProfile, const char* szName);

// GameMode.c: the profile's completion score (EarningsManager_CheckEndOfGameAwards raises the TOUR
// card level with it)
f32  GM_GetGameProgress(SaveProfile* pProfile);

// fe_craputils.c
void FE_CrAP_InitCrAPInfo(SaveProfile* pProfile);
void UserInfo_UnlockGolfer(int nProfile, int golferID);
void UserInfo_SetUserFlag(SaveProfile* pProfile, int flagType, u8 bVal);    // flagType is a USERFLAG_*
u8   UserInfo_GetUserFlag(SaveProfile* pProfile, int flagType);
u8   UserInfo_IsGolferAvailable(int nProfile, int golferID);
void UserInfo_UnlockCourse(int nProfile, int courseID);
u8   UserInfo_IsCourseUnlocked(int nProfile, int courseID);
void UserInfo_UnlockReward(int nProfile, int nReward);
void UserInfo_UnlockCourseSlot21(int nProfile);
u8   UserInfo_IsCourseSlot21Unlocked(int nProfile);
void UserInfo_UnlockTigersDream18(int nProfile);
u8   UserInfo_IsTigersDream18Unlocked(int nProfile);
int  UserInfo_GetNumLadderEventsWon(int nProfile);
// category is a CustomAnim_Category_e.
void FE_CrAP_AddCustomAnimation(SaveProfile* pProfile, int category, char* animName);
void FE_CrAP_RemoveCustomAnimation(SaveProfile* pProfile, int category, char* animName);
u8   FE_CrAP_IsCustomAnimationSelected(SaveProfile* pProfile, int category, char* animName);
void FE_SetStartingSponsor(s16 nSponsor);
int  FE_GetStartingSponsor(void);
// statType is a PAR5STAT_*; any other gets -1 and sets nothing.
int  UserInfo_GetPar5EagleStat(SaveProfile* pProfile, int statType, int courseAndHole);
void UserInfo_SetPar5EagleStat(SaveProfile* pProfile, int statType, int courseAndHole, int iValue);

#endif
