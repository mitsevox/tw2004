// save.h: the save profiles. gpSaveData points to one profile per player slot (PlayerNumber_t),
// 0x10600 bytes each: the unlocks, the awards, the saved replays and custom rounds, the challenge
// medals, the created golfer and the PGA TOUR season. Earnings.c keeps most of it. The profile is a
// memory-card record, its values big-endian.

#ifndef GAME_SAVE_H
#define GAME_SAVE_H

#include "golfer.h"

// Course numbers (gCourseNames, game.h, has their names). 0..20 are the courses of the course table
// (gCourseInfo); the numbers after them are rounds whose 18 holes come from those courses.
typedef enum GM_CourseType_t {
    COURSE_PEBBLE = 0,
    COURSE_PRINCEVILLE = 1,
    COURSE_SAWGRASS = 2,
    COURSE_BLACK_ROCK_COVE = 3,
    COURSE_PENGUIN_FALLS = 4,
    COURSE_ROYAL_BIRKDALE = 6,
    COURSE_SAINTANDREWS = 15,
    COURSE_TIGERS_DREAM_18 = 22,    // "Tiger's Dream 18": row 0 of the compilation table
    COURSE_RANDOM_18 = 23,          // "Random 18": holes drawn at random (GM_BuildRandom18)
    COURSE_COMPILATION_1 = 24,      // "Compilation 1" .. "Compilation 6": rows 1..6 of the
    COURSE_COMPILATION_2 = 25,      // compilation table
    COURSE_COMPILATION_3 = 26,
    COURSE_COMPILATION_4 = 27,
    COURSE_COMPILATION_5 = 28,
    COURSE_COMPILATION_6 = 29
} GM_CourseType_t;

// An award in a save profile: whether it is won, and when.
typedef struct Award {
    u8   bWon;                  // 0x0
    u8   unk1;
    u16  nDate;                 // 0x2  the day it was won (CalDate_GetToday)
} Award;

// A tournament of the season in a save profile.
typedef struct SeasonEvent {
    char szChampName[0x10];     // 0x00  the tournament's champion
    s32  nChampScore;           // 0x10
    u16  nEventPar;             // 0x14
    u16  nUserBracket;          // 0x16  the player's bracket when it was played
    s32  nUserScore;            // 0x18
    s32  nUserRank;             // 0x1C  the player's finishing place
    s32  nUserRankType;         // 0x20  0 did not play, 1 missed the cut, 2 placed
} SeasonEvent;

// The tour golfers: 174 pros (the table the 'PGST' stream object fills) and the player.
#define PGA_NUM_PROS        174
#define PGA_USER_GOLFER     174     // the player's golfer id
#define PGA_NUM_GOLFERS     175
#define PGA_MAX_ENTRANTS    128     // a tournament's field

// One golfer's season counts, from which each tour statistic is worked out (0x58 bytes). The
// profile keeps one per tour golfer (PGATourSimulation.c simulates the pros'); the player's round
// is counted in gPgaRoundStats and added to the player's own
// (GameModeDriverPGATour_CommitUserRoundStatCounts).
typedef struct PgaStatCounts {
    u16  nEvents;               // 0x00  tournaments started (counted in a first round)
    u16  nRounds;               // 0x02
    u16  nLongestDrive;         // 0x04
    u16  nDrives;               // 0x06
    u32  nDriveDistance;        // 0x08  all drives together
    u16  nLongestPutt;          // 0x0C
    u16  nFairwaysHit;          // 0x0E
    u16  nFairways;             // 0x10
    u16  nGreensHit;            // 0x12  greens in regulation
    u16  nHoles;                // 0x14
    u16  nPutts;                // 0x16
    u16  nGIRPutts;             // 0x18  putts on greens hit in regulation
    u16  nBunkerSaves;          // 0x1A
    u16  nBunkers;              // 0x1C
    u16  nNonGIRPars;           // 0x1E  pars on greens missed in regulation
    u16  nBirdiesAfterBogey;    // 0x20
    u16  nBogeys;               // 0x22  bogeys or worse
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
    u32  nSeasonWinnings;       // 0x40
    u32  nMonthWinnings;        // 0x44  the leader at a month's end gets that month's award, then
                                //       every golfer's is cleared
                                //       (GM_PgaTourSim_CheckEndOfTournamentAward)
    u16  nSeasonWins;           // 0x48
    u8   nPlayerOfYearPoints;   // 0x4A  1 a win, 3 more where GameModeDriverPGATour_GetEventInfo's
                                //       bIsAMajor is set
    u8   unk4B;
    u16  nConsecutiveCuts;      // 0x4C
    u8   unk4E[2];
    u32  nCareerWinnings;       // 0x50
    u16  nCareerWins;           // 0x54  kept from season to season
    u8   unk56[2];
} PgaStatCounts;
LAYOUT_ASSERT(PgaStatCounts, 0x58);

// An entrant of the current tournament in a save profile (0x1C bytes; GetEntrantMCPtr).
typedef struct PgaEntrantMC {
    s16  nGolfer;               // 0x00  golfer id (PGA_USER_GOLFER: the player)
    s16  nTargetScore;          // 0x02  the four-round total the simulation aims at
    s32  aRoundStrokes[4];      // 0x04  per round
    s32  bWasCut;               // 0x14  set with the golfer's consecutive-cuts count cleared
    s32  nWinnings;             // 0x18  its share of the purse (SplitWinnings)
} PgaEntrantMC;
LAYOUT_ASSERT(PgaEntrantMC, 0x1C);

// The current tournament's field in a save profile (0xE04 bytes, cleared as one).
typedef struct PgaField {
    s16  nEntrants;             // 0x000  (GM_PgaTourSim_GetNumEntrants)
    s16  nWinner;               // 0x002  the winning entrant, -1 while the tournament is on
    PgaEntrantMC aEntrant[PGA_MAX_ENTRANTS];    // 0x004
} PgaField;
LAYOUT_ASSERT(PgaField, 0xE04);

// The PGA TOUR in a save profile (0x4E9C bytes, cleared as one): the season, every tour golfer's
// season counts, and the current tournament's field.
typedef struct TourSeason {
    s32  nSeason;               // 0x0000  0 = 2004
    s32  nEvent;                // 0x0004  the current tournament
    s32  nRound;                // 0x0008  its round
    SeasonEvent aEvent[31];     // 0x000C
    PgaStatCounts aStats[PGA_NUM_GOLFERS];      // 0x0468  per golfer id
    PgaField field;             // 0x4090
    u16  nEventsStarted;        // 0x4E94  tournaments started (counted in a first round,
                                //         GameModeDriverPGATour_EndGame)
    u16  nWinStreak;            // 0x4E96  tournaments won in a row: +1 for a win, 0 when the
                                //         player plays one and does not win
                                //         (GM_PgaTourSim_CheckEndOfTournamentAward)
    u16  nParRoundStreak;       // 0x4E98  rounds in a row at or under the course's par, counted
                                //         on each 18th hole (GameModeDriverPGATour_EndHole); 0
                                //         after a round over par
    u16  nMajorWins;            // 0x4E9A  majors won (Tournament.bIsAMajor;
                                //         GM_PgaTourSim_CheckEndOfTournamentAward)
} TourSeason;
LAYOUT_ASSERT(TourSeason, 0x4E9C);

// A saved custom round (0x70 bytes): 18 holes, each a hole number and the course it is from. A new
// profile has three, emptied by the profile setup.
typedef struct SavedRound {
    u8   bInUse;                // 0x00  the custom round is in use (GM_vSetSavedRoundInUse,
                                //       GM_vIsCustomRoundUsed); cleared by the setup
    char szName[0x14];          // 0x01  the round's name, shown as its course (GameUICommands.c)
    s8   nMenuOnlyValue;        // 0x15  set to 1 by the setup; menu messages set and read it
                                //       (read signed: GM_vGetCustomRoundN15)
    s8   nHoleNum[18];          // 0x16  -1 = none
    s32  nCourse[18];           // 0x28
} SavedRound;

#define NUM_SAVED_ROUNDS 3      // the setup's loop count

// A PGA TOUR tournament won, in a save profile (8 bytes): filled in when the player finishes first
// (GameModeDriverPGATour_EndTournament).
typedef struct TourWin {
    Award award;                // 0x0  won, and the day (GM_Earnings_GiveAwardToUser)
    u16  nScore;                // 0x4  the player's score (GM_PgaTourSim_GetTotalScoreFromEntrantID,
                                //      as SeasonEvent.nUserScore)
    u16  nPrizeThousands;       // 0x6  the tournament's aPrize[bracket][1] (thousands of dollars:
                                //      PGATourWins_GetDetails reads it unsigned)
} TourWin;

// A sponsorship slot in a save profile (the slots' terms are the tour table's PgaSponsorship). Slot
// i is signed once the game progress reaches its level (FE_PGATourMessages.c PGASponsor_SignNext),
// with a sponsor picked at random; each worn Create-A-Player asset of that sponsor then pays the
// slot's bonus cash (FE_CrAP_CollectSponsorshipItems). gStartingSponsor is one more, outside the
// profiles: the sponsor a new profile starts with (UserManager_OpenOnce clears it;
// SaveProfile_InitNew copies it into slot 0).
typedef struct SponsorSlot {
    u8   bSigned;               // 0x0  the slot is signed
    u8   unk1;
    s16  nSponsor;              // 0x2  the sponsor: a Create-A-Player asset's sponsorID (one of
                                //      lbl_80193CFC's 11)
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

#define CRAP_NUM_SLIDERS 26     // the created golfer's body and face sliders

// A golfer's look as kept outside the skins: SaveProfile.choices from 0x5500 (the created golfer),
// or what Character.pChoices points at. SkinPart_ApplyBodyChoices fills it from the body's skin
// or the skin from it; SkinPart_ApplyClubChoices gives the other six skins theirs;
// char_tex_manager.c puts its logos on the model.
typedef struct SkinChoices {
    // The created golfer's three custom animation lists (fe_craputils.c FE_CrAP_AddCustomAnimation,
    // FE_CrAP_RemoveCustomAnimation, FE_CrAP_IsCustomAnimationSelected; skalib.c
    // AnimLib_ApplyCustomAnims plays them): lists 0 and 1 hold up to 8 animation names with a
    // count, list 2 one name (its count is 0 or 1).
    s8   nCustomAnims0;         // 0x000  names in aszCustomAnims0
    char aszCustomAnims0[8][0x10];  // 0x001  list 0: group 5 style 7's reactions
    s8   nCustomAnims1;         // 0x081  names in aszCustomAnims1
    char aszCustomAnims1[8][0x10];  // 0x082  list 1: group 5 style 1's reactions
    s8   nCustomAnims2;         // 0x102  1: szCustomAnim2 is set
    char szCustomAnim2[0x10];   // 0x103  list 2: group 0's clip
    s8   bLeftHanded;           // 0x113  the created golfer is left-handed
                                //        (FE_SetProfileLeftHanded; FEgolferanim.c hands it on with
                                //        FE_CRAPSetHandednessForScreen)
    SkinChoice aParts[40];      // 0x114  the body's, per part (-1 -1 throughout: not set yet)
    SkinChoice aSets[116];      // 0x254  the body's, per set
    SkinChoice aSkinParts[6][10];   // 0x5F4  the six skins' of CharSkinSet
    SkinChoice aSkinSets[6][10];    // 0x7D4
    s8   aSliders[CRAP_NUM_SLIDERS];    // 0x9B4  the sliders, in percent (CharSliders.c); set to 50 each when
                                //        FE_CrAP_InitCrAPInfo clears the profile's 0x5500..0xB634
                                //        (FE_CrAP_ResetSliders)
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

#define SAVE_NUM_RTE_AWARDS 75  // SaveProfile.aRTEAward: the real-time event award ids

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
    char szName[0x1C - 0x1];    // 0x00001  the profile's name, compared with the record holders'
    u8   aGolferUnlocked[FIRST_CREATED_GOLFER];   // 0x0001C  per golfer (UserInfo_UnlockGolfer sets,
                                //          UserInfo_IsGolferAvailable tests)
    u8   aCourseUnlocked[23];   // 0x0003A  per course
    u8   aRewardUnlocked[0x64 - 0x51];  // 0x00051  per reward (UserInfo_UnlockReward sets); the
                                //          "THEKITCHENSINK" code sets the first 18
    s32  nTotalCash;            // 0x00064  all the money ever won: every payout is added
                                //          (GM_Earnings_AwardMoney), nothing taken off; a course
                                //          unlocks when it reaches the course's price
                                //          (GM_Earnings_CheckUnlockCourses)
    s32  nUnread;               // 0x00068  cleared by the profile setup (SaveProfile_InitNew)
    s32  nCurrentCash;          // 0x0006C  the money to spend: every payout and a sponsorship's
                                //          start cash are added, the menus set it (the pro shop)
    u8   bChanged;              // 0x00070  set when a statistic, an award or money changes or a
                                //          challenge starts; cleared when a round is set up
                                //          (GameRound.c)
    u8   unk71[3];
    // The profile's statistics (GM_RecordIndividualShotStats / HoleStats / RoundStats), shown by
    // the menus (FE_MessageTable.c); counted only with mulligans off.
    s32  nStrokeRounds;         // 0x00074  stroke-play rounds counted
    s32  nStrokeRoundStrokes;   // 0x00078  their strokes
    s32  nRounds;               // 0x0007C  full rounds counted
    s32  nPuttHoles;            // 0x00080  holes whose putts are counted (fewer than 10)
    s32  nPutts;                // 0x00084  their putts
    s32  nDrives;               // 0x00088  drives counted (the tee shot of a par 4 or 5 off the tee
                                //          box)
    s32  nDriveDistance;        // 0x0008C  their yards together
    s32  nFairways;             // 0x00090  par 4 and 5 holes counted
    s32  nFairwaysHit;          // 0x00094  those where the player's bFairwayHit was set
    s32  nHoles;                // 0x00098  every hole counted
    s32  nGreensHit;            // 0x0009C  those where the player's bGreenInReg was set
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
    TourWin aTourWins[31];      // 0x000C8  one per PGA TOUR tournament
    Award aTourAward[16];       // 0x001C0  the won ones count for GM_GetBonusProgress. 0..11: Player
                                //          of the Month, per month (the tour's month money leader,
                                //          nMonthWinnings; FE_PGATourMessages.c
                                //          TrophyRoom_GetPlayerOfMonthStatus); 12..15: the four
                                //          trophies (both awarded by
                                //          GM_PgaTourSim_CheckEndOfTournamentAward;
                                //          TrophyRoom_GetTourTrophy reads their days)
    Award aMoneyListAward[3];   // 0x00200  the player's career winnings first, in the top 5 and in
                                //          the top 25 of the tour's money list
                                //          (GM_PgaTourSim_CheckEndOfTournamentAward)
    Award aRTEAward[SAVE_NUM_RTE_AWARDS];  // 0x0020C  per real-time event award id
    Award aLadderAward[25];     // 0x00338  per ladder event (LadderedMode.c);
                                //          UserInfo_GetNumLadderEventsWon's earnings rating counts
                                //          the won ones
    Award aAward[39];           // 0x0039C  the trophy balls (GM_Earnings_AwardTrophyBall): 0..22
                                //          count in GM_GetGameProgress, 23..38 (the PGA TOUR and
                                //          career awards) in GM_GetBonusProgress
    REPLAY_MOMENT_t aReplay[5]; // 0x00438  a saved shot each, kept with awards 0, 6, 9, 3 and 13
    s32  nTourCardLevel;        // 0x05000  0..6: level 1 comes from the lessons (GameMode11), the rest
                                //          from GM_Earnings_PayRoundGoals; it scales payouts
                                //          (GM_Earnings_ComputeTOURCardModifiers)
    u8   bPar5Eagled[71];       // 0x05004  per par-5 hole 0..70 (GM_ConvertCourseAndHoleToPar5EagleIndex):
                                //          1 once the profile has eagled it (Earnings.c);
                                //          UserInfo_GetPar5EagleStat's kind 0
    u8   unk504B;
    s32  nPar5EagleDate[71];    // 0x0504C  the same holes: the date of that eagle (packed by FE_DateToInt);
                                //          UserInfo_GetPar5EagleStat's kind 1
    s32  nUnreadMedal;          // 0x05168  set to 3 with the medals by the profile setup
    s32  aMedal[29];           // 0x0516C  the best medal per challenge group (0 best, 3 none)
    u8   unk51E0[4];
    u16  aMedalDate[29];        // 0x051E4  the day each was earned (CalDate_GetToday)
    u8   unk521E[0x5220 - 0x521E];
    u8   aTipsSeen[NUM_CADDIE_TIPS];    // 0x05220  per CaddieTip: its full tip was shown
    u8   bCaddieTipsOff;        // 0x0522F  the full caddie tips are off (UI command 75,
                                //          GM_vDisableCaddieTips): CTIP_ShowCaddieTip only shows
                                //          short tips
    SavedRound aSavedRound[NUM_SAVED_ROUNDS];   // 0x05230
    GolferRecord createdGolfer; // 0x05380  the created golfer's record (FE_spGetGolfer: golfers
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
    s32  aEquippedAssets[53];   // 0x0AF80  per slot: a Create-A-Player asset (FE_CrAPDB.c
                                //          FE_CrAP_GetEquippedAsset), -1 for none; an asset's itemSlot is its
                                //          slot
    // Four bit arrays with a bit per Create-A-Player asset (BitArray_TestBit tests a bit).
    u32  aAssetLocked[94];      // 0x0B054  the asset was locked (FE_CrAP_IsItemLocked) when last checked
    u32  aAssetOwned[94];       // 0x0B1CC  owned: set for the level-0 assets and when bought
                                //          (GM_vPurchaseCrAPItem), cleared when sold; an asset of
                                //          lock kind 0 stays locked until the bit its
                                //          FE_CrAP_GetPartGMLockValByAssetNum names is set
    u32  aAssetNew[94];         // 0x0B344  unlocked since it was last seen (GM_vCheckCrAPUnlocks)
    u32  aAssetMarkedNew[94];   // 0x0B4BC  a new one the menus marked (GM_vMarkNewCrAPItem);
                                //          GM_vClearMarkedNewCrAPItems clears both bits
    TourSeason tour;            // 0x0B634
    u8   aRTETrophyFlags[118];  // 0x104D0  per real-time event, by the ids of
                                //          GM_RealtimeMode_GetStartDate (0..117):
                                //          TrophyRoom_CountEventsInMonth counts the nonzero ones in
                                //          a month
    u8   unk10546[0x10548 - 0x10546];
    u32  aUserFlags[1];         // 0x10548  flag bits (UserInfo_SetUserFlag / UserInfo_GetUserFlag;
                                //          menu messages 503 / 504); bit 1: the Game Boy Advance
                                //          link's unlocks were given (GM_vGbaGrantUnlocks)
    SponsorSlot aSponsor[11];   // 0x1054C  the sponsorship slots; cleared by the profile setup;
                                //          FE_CrAP_IsItemLocked's lock kinds 10 (a sponsor signed) and 11
                                //          (so many slots signed) read them
    u8   bPar5EagledExtra[4];   // 0x10578  par-5 holes 71..74, as bPar5Eagled: eagled
                                //          (UserInfo_GetPar5EagleStat's kind 0)
    s32  nPar5EagleDateExtra[4]; // 0x1057C  and their eagle dates, as nPar5EagleDate (kind 1)
    u8   unk1058C[0x10600 - 0x1058C];
} SaveProfile;
LAYOUT_ASSERT(SaveProfile, 0x10600);

#define SAVE_NUM_SLOTS 5        // gpSaveData's profiles, one per player slot

// The session's record tables as the save file keeps them: a copy of gSession from aCourseRecord
// to aLongDriveRecords (0xF00..0x5B2C, the same layout). The replay recorder (Replay.c) keeps one too.
typedef struct SaveRecords {
    CourseRecord aCourseRecord[NUM_COURSE_RECORDS];    // 0x0000
    GLOBAL_RECORD_t aAllTimeRecords[8][5];      // 0x41A0
    GLOBAL_RECORD_t aSkillZoneRecords[3][3][5]; // 0x44C0
    GLOBAL_RECORD_t aLongDriveRecords[5][2][5]; // 0x4844
} SaveRecords;
LAYOUT_ASSERT(SaveRecords, 0x4C2C);

extern SaveProfile* gpSaveData;         // the save profiles, SAVE_NUM_SLOTS of them (PlayerNumber_t)
extern SaveProfile* gpPasswordUnlocks;  // unlocks that hold for every profile: the starting ones
                                        // (PasswordManager_SetDefaults) and the cheat codes'
extern SponsorSlot gStartingSponsor;    // a new profile's first sponsor (see SponsorSlot)
// The cheat codes' bits in gPasswordEnteredBits.
enum {
    PASSWORD_SHERWOOD_TARGET = 6            // "SHERWOOD TARGET"
};
extern u32 gPasswordEnteredBits[8];     // the cheat codes entered, one bit each (0..6;
                                        // PasswordManager_IsPasswordEntered);
                                        // FE_CrAP_IsItemLocked's lock kind 6 tests bits 1..5
extern u32 gSponsorPasswordBits[16];    // the sponsors' cheat codes entered, one bit each
                                        // (gSponsorPasswords;
                                        // PasswordManager_IsSponsorshipPasswordEntered)
extern s32 gStartLockedGolfers[14];     // the golfers GM_GetGameProgress counts as unlockable
extern s32 gStartLockedCourses[6];      // the courses GM_GetGameProgress counts as unlockable

// user.c: the save profiles' memory, allocated at start-up and freed once the game's outer loop ends
void UserManager_OpenOnce(void);
void UserManager_CloseOnce(void);

// The password manager (PasswordManager.c)
void PasswordManager_SetDefaults(void);
void SaveProfile_InitSlot(int nSlot);    // sets up save profile nSlot
void SaveProfile_SetName(SaveProfile* pProfile, const char* pName);     // PasswordManager.c: name it
u8   PasswordManager_IsPasswordEntered(int n);
u8   PasswordManager_IsSponsorshipPasswordEntered(int n);
u8   PasswordManager_TestPassword(char* szCode);
void SaveProfile_SetupDummy(void);
void SaveProfile_InitNew(SaveProfile* pProfile);

// GameMode.c: the profile's completion score (GM_Earnings_PayRoundGoals raises the TOUR card level with it)
f32  GM_GetGameProgress(SaveProfile* pProfile);

// Earnings.c: the awards
// Mark an award won today; 1 if it was not won before.
u8   GM_Earnings_GiveAwardToUser(int nPlayer, Award* pAward);

// fe_craputils.c
extern char gszNoLogoName[];     // "NoLogoName": a user logo's name until one is given
void FE_CrAP_InitCrAPInfo(SaveProfile* pProfile);
void UserInfo_UnlockGolfer(int nProfile, int nGolfer);        // unlock a golfer for the profile
void UserInfo_SetUserFlag(SaveProfile* pProfile, int nBit, u8 bSet);    // set or clear bit nBit of aUserFlags
u8   UserInfo_GetUserFlag(SaveProfile* pProfile, int nBit);  // bit nBit of pProfile->aUserFlags
u8   UserInfo_IsGolferAvailable(int nProfile, int nGolfer);        // the golfer is unlocked for the profile
void UserInfo_UnlockCourse(int nProfile, int nCourse);        // unlock a course (aCourseUnlocked)
u8   UserInfo_IsCourseUnlocked(int nProfile, int nCourse);        // whether a course is unlocked
void UserInfo_UnlockReward(int nProfile, int nReward);        // unlock a reward
void UserInfo_UnlockCourseSlot21(int nProfile);     // set aCourseUnlocked[21] (no event)
u8   UserInfo_IsCourseSlot21Unlocked(int nProfile);
void UserInfo_UnlockCourseSlot22(int nProfile);     // and for aCourseUnlocked[22]
u8   UserInfo_IsCourseSlot22Unlocked(int nProfile);
int  UserInfo_GetNumLadderEventsWon(int nProfile);  // how many ladder events the profile has won
// Add pName to list nKind
void FE_CrAP_AddCustomAnimation(SaveProfile* pProfile, int nKind, char* pName);
// Take pName out of list nKind
void FE_CrAP_RemoveCustomAnimation(SaveProfile* pProfile, int nKind, char* pName);
// pName is in list nKind (0..2)
u8   FE_CrAP_IsCustomAnimationSelected(SaveProfile* pProfile, int nKind, char* pName);
void FE_SetStartingSponsor(s16 n);            // sign gStartingSponsor with sponsor n
int  FE_GetStartingSponsor(void);             // gStartingSponsor's sponsor

// par-5 eagle record i: kind 0 whether that hole is eagled (bPar5Eagled/bPar5EagledExtra), kind 1 the eagle's
// date (nPar5EagleDate/nPar5EagleDateExtra); -1 for another kind.
int  UserInfo_GetPar5EagleStat(SaveProfile* pProfile, int nKind, int i);
void UserInfo_SetPar5EagleStat(SaveProfile* pProfile, int nKind, int i, int nValue);  // and set it

#endif
