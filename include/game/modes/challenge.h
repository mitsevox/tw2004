// challenge.h: the Play Now challenges of game mode 5 (PlayNowMode.c). The real-time events
// (GameModeDriver_RealTimeEvents.c) and the ladder (LadderedMode.c) play challenges too.

#ifndef GAME_MODES_CHALLENGE_H
#define GAME_MODES_CHALLENGE_H

#include "game_types.h"
#include "platform.h"

struct TStreamData;

#define PLAYNOW_NUM_CHALLENGES  83
#define CHALLENGE_MAX_OPPONENTS 3

// A challenge's medals, the best first: what PlayNow_GetMedal answers, and Challenge.aMedals's order.
typedef enum MedalType {
    CHALLENGE_MEDAL_GOLD = 0,
    CHALLENGE_MEDAL_SILVER = 1,
    CHALLENGE_MEDAL_BRONZE = 2,
    CHALLENGE_MEDAL_NONE = 3,
    CHALLENGE_NUM_MEDALS = CHALLENGE_MEDAL_NONE
} MedalType;

// A kind of score: the one player 0 starts a challenge with, or the one a medal asks for.
typedef enum ChallengeScoreKind {
    CHALLENGESCORE_NONE = 0,
    CHALLENGESCORE_STROKES = 1,
    CHALLENGESCORE_TO_PAR = 2,      // strokes over par
    CHALLENGESCORE_BIRDIES = 3,     // } one under par, par, or one over on each hole; a medal takes the
    CHALLENGESCORE_PARS = 4,        // } same total
    CHALLENGESCORE_BOGEYS = 5,      // }
    CHALLENGESCORE_TIME = 6,        // the time taken; only for medals, like the two last
    CHALLENGESCORE_LEAD = 7,        // against player 1: holes up in match play. In stroke play a medal
                                    // compares the strokes; the start is player 0's strokes over par, with
                                    // the opponents on par
    CHALLENGESCORE_SKINS = 8,       // more skins money than anyone else, in so many playoff holes at most
    CHALLENGESCORE_POINTS = 9       // points in a target game
} ChallengeScoreKind;

// Challenge.nMedalScope: the play whose strokes and par the medals judge (and, for the group, the time). A
// lead at match play, skins and points come from the players' totals instead.
#define CHALLENGESCOPE_GROUP 0      // the group's challenges so far, together
#define CHALLENGESCOPE_HOLE  1      // the current hole

// Challenge.uClubs: the clubs player 0 gets, besides the putter.
#define CHALLENGECLUB_DRIVER        0x1
#define CHALLENGECLUB_3WOOD         0x2
#define CHALLENGECLUB_5WOOD         0x4
#define CHALLENGECLUB_7WOOD         0x8
#define CHALLENGECLUB_1IRON         0x10
#define CHALLENGECLUB_2IRON         0x20
#define CHALLENGECLUB_3IRON         0x40
#define CHALLENGECLUB_4IRON         0x80
#define CHALLENGECLUB_5IRON         0x100
#define CHALLENGECLUB_6IRON         0x200
#define CHALLENGECLUB_7IRON         0x400
#define CHALLENGECLUB_8IRON         0x800
#define CHALLENGECLUB_9IRON         0x1000
#define CHALLENGECLUB_PITCHINGWEDGE 0x2000
#define CHALLENGECLUB_APPROACHWEDGE 0x4000
#define CHALLENGECLUB_SANDWEDGE     0x8000
#define CHALLENGECLUB_LOBWEDGE      0x10000

// What earns a medal, and what it pays.
typedef struct ChallengeMedal {
    s32 nScoreKind;             // 0x0  a ChallengeScoreKind (none: the medal can't be won)
    s32 nMark;                  // 0x4  what the score has to reach
    s32 nReward;                // 0x8  money
} ChallengeMedal;

// One challenge: a round set up in another game mode.
typedef struct Challenge {
    s32 nGroupName;             // 0x00  } offsets of its group's name and description in the 'PLYs' text
    s32 nGroupDescription;      // 0x04  }
    s32 nGroup;                 // 0x08  challenges of one group are played in a row
    s32 nMode;                  // 0x0C  the game mode it is played in (GM_ModeType_t)
    s32 nCourse;                // 0x10
    s32 nHoles;                 // 0x14  GM_HoleSelectType_t; GM_HOLES_NONE: only nHole
    s32 nHole;                  // 0x18  the challenge's hole, from 1: those before it are not selected. The
                                //       round starts on it, but with the sets from GM_HOLES_PAR5S on it
                                //       starts on the set's first hole, even one before this
    s32 nTeeSet;                // 0x1C  for every player
    s32 nPins;                  // 0x20  the pin set plus 1 (0: none chosen)
    s32 uClubs;                 // 0x24  CHALLENGECLUB_* (0: player 0's own bag)
    s32 nOpponents;             // 0x28  how many computer players, 0 to CHALLENGE_MAX_OPPONENTS
    s32 aOpponents[CHALLENGE_MAX_OPPONENTS];    // 0x2C  their golfers
    u8  unk38[0x3C - 0x38];
    s32 nStartKind;             // 0x3C  } player 0's score on the holes before nHole, a
    s32 nStartScore;            // 0x40  } ChallengeScoreKind and its number
    s32 nHoleStartKind;         // 0x44  } the same for the strokes already taken on nHole
    s32 nHoleStartScore;        // 0x48  }
    u8  bPlaceBall;             // 0x4C  the ball starts on the challenge's ball spot, not the tee
    u8  bRain;                  // 0x4D  played in rain; otherwise it is clear
    u8  unk4E[2];
    s32 nWind;                  // 0x50  the wind option
    f32 fRainStrength;          // 0x54
    s32 nMedalScope;            // 0x58  CHALLENGESCOPE_*
    ChallengeMedal aMedals[CHALLENGE_NUM_MEDALS];   // 0x5C  by MedalType
} Challenge;
LAYOUT_ASSERT(Challenge, 0x80);

// PlayNowMode.c
s32   PlayNow_GetCurrentGroup(void);
int   PlayNow_GetGroupFirstChallenge(int nGroup);
void  PlayNow_DeInit_Empty(void);
void  PlayNow_LoadBallSpot(struct TStreamData* pStreamData);
void  PlayNow_SelectChallenge(s32 nChallenge);
void  PlayNow_SelectGroup(int nGroup);
s32   PlayNow_GetNumGroups(void);
void  PlayNow_RegisterStreamClients(void);
void  PlayNow_UnregisterStreamClients(void);
void  PlayNow_StartChallenge(void);
void  PlayNow_SetChallengeList(Challenge* pChallenges, s32 nNumChallenges);
u8    PlayNow_IsChallengeRunning(void);
int   PlayNow_GetMedal(void);
u8    PlayNow_IsSpeedGolf(void);
s32   PlayNow_GetMedalMark(int nRank);
void  PlayNow_OnPause(void);
int   PlayNow_GetScore(void);
char* PlayNow_GetGroupName(int nGroup);
char* PlayNow_GetGroupDescription(int nGroup);
int   PlayNow_GetHolesLeft(void);
u8    PlayNow_IsIntroPending(void);
void  PlayNow_ClearIntroPending(void);
void  PlayNow_Restart(void);
void  PlayNow_GetRewards(int nChallenge, s32* pBronze, s32* pSilver, s32* pGold);
s32   PlayNow_GetNumOpponents(int nChallenge);
s32   PlayNow_GetOpponent(int nChallenge, int nOpponent);
void  PlayNow_SetSpecialChallenge(u8 bOn);
u8    PlayNow_IsSpecialChallenge(void);
void  PlayNow_ForceRain(f32 fStrength);
void  PlayNow_RequestTimer(s32 nPlayer);

#endif
