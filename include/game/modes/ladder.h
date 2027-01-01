// ladder.h: game mode 4's ladder of 25 events (LadderedMode.c) and the map screen the player picks
// them on (GameMode4Menu.c, LadderMap.c).

#ifndef GAME_MODES_LADDER_H
#define GAME_MODES_LADDER_H

#include "game_types.h"
#include "platform.h"

#define LADDER_NUM_EVENTS    25
#define LADDER_NUM_HOLE_SETS 4   // the hole-selection presets gLadderHoleSetNames covers

// LadderedMode.c
int  GameMode4_GetEventOpponent(int nEvent);           // the event's opponent (a golfer id)
int  GameMode4_GetEventCourse(int nEvent);             // its course
int  GameMode4_GetEventHoles(int nEvent);              // its hole-selection preset
u8   GameMode4_HasWonEvent(int nProfile, int nEvent);  // the profile has won it
u8   GameMode4_IsEventOpen(int nProfile, int nEvent);  // the profile has won every event it needs
u8   GameMode4_SelectEvent(int nProfile, int nEvent);  // makes it the current event if it may be played
void GameMode4_StartEvent(void);                       // sets the session up for the current event
int  GameMode4_GetEventMenuOnlyValue(int nEvent);      // its nMenuOnlyValue, which only the menus read
void GameMode4_GetEventName(int nEvent, char* szOut);  // its name
int  GameMode4_GetEventTourStop(int nEvent);           // its tour stop number
void GameMode4_RegisterStreamClients(void);
void GameMode4_UnregisterStreamClients(void);
void GameMode4_CloseFE(void);
int  GameMode4_GetNumEventsWon(void);
int  GameMode4_GetCurrentEventHoles(void);
int  GameMode4_GetCurrentEvent(void);
void GameMode4_SetEventBonus(s32 n);
void GameMode4_WinSkinsEvent(void);
void GameMode4_WinEvent(void);
void GameMode4_ExitFE(void);

// GameMode4Menu.c and LadderMap.c: the map. Each event has a node on it; the menus place the
// nodes, and the cursor jumps to the nearest node in the direction pressed. The first 18 nodes are
// six regions of three, then come the six region finals (one node each) and the World final.
typedef struct LadderMapNode {
    f32 fX;                     // 0x0
    f32 fY;                     // 0x4
} LadderMapNode;

typedef struct LadderMap {
    s32 nNode;                  // 0x00  the node under the cursor
    s32 nEvent;                 // 0x04  its event
    LadderMapNode aNodes[LADDER_NUM_EVENTS];    // 0x08
} LadderMap;
LAYOUT_ASSERT(LadderMap, 0xD0);

// The ways the map's cursor moves (LadderMenu_MoveCursor).
enum {
    LADDERMAP_DIR_FIRST_PLAYABLE = -1,  // to the first event open to the player and not won yet
    LADDERMAP_DIR_UP    = 0,
    LADDERMAP_DIR_DOWN  = 1,
    LADDERMAP_DIR_LEFT  = 2,
    LADDERMAP_DIR_RIGHT = 3
};

extern LadderMap gLadderMap;
extern s32 gLadderNodeEvents[LADDER_NUM_EVENTS];  // the event at each node
extern char* gLadderRegionNames[7];               // each region's name
extern char* gLadderHoleSetNames[LADDER_NUM_HOLE_SETS];  // each hole-selection preset's name ("All"...)
extern char* gLadderStageNames[6];                // the stages, "1/4" .. "World" (LadderMap_GetEventStage)

// LadderMap.c
int  LadderMap_GetNodeState(int nNode);                          // -1 not shown, 0 open, 1 won, 2 locked
int  LadderMap_GetNodeRegion(int nNode);                         // the node's region
int  LadderMap_GetEventStage(int nEvent);                        // the event's stage (gLadderStageNames)
void LadderMap_MarkNodesInDirection(int nDir, u8* aCandidates);  // marks the nodes in that direction
int  LadderMap_FindNearestMarkedNode(u8* aCandidates);           // the marked node nearest the cursor's
int  LadderMap_GetFirstPlayableNode(void);                       // the first playable event's node
void LadderMap_UnmarkHiddenNodes(u8* aCandidates);               // unmarks the nodes not shown

#endif
