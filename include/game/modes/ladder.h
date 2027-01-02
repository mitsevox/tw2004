// ladder.h: game mode 4's ladder of 25 events (LadderedMode.c) and the map screen the player picks
// them on (GameMode4Menu.c, LadderMap.c).

#ifndef GAME_MODES_LADDER_H
#define GAME_MODES_LADDER_H

#include "game_types.h"
#include "platform.h"

#define LADDER_NUM_EVENTS        25
#define LADDER_WORLD_FINAL_EVENT 24  // the last event
#define LADDER_EVENTS_PER_REGION 4   // events 0 to 23: four a region in turn, the fourth its final
#define LADDER_NUM_HOLE_SETS     4   // the hole-selection presets gLadderHoleSetNames covers

// How far along its region an event is (LadderMap_GetEventStage).
#define LADDER_STAGE_ONE_QUARTER    0
#define LADDER_STAGE_TWO_QUARTERS   1
#define LADDER_STAGE_THREE_QUARTERS 2
#define LADDER_STAGE_DOMINATED      3  // the region final
#define LADDER_STAGE_WORLD          4  // the World final
#define LADDER_NUM_STAGES           5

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
void GameMode4_CloseFE_Empty(void);
int  GameMode4_GetNumEventsWon(void);
int  GameMode4_GetCurrentEventHoles(void);
int  GameMode4_GetCurrentEvent(void);
void GameMode4_SetEventBonus(s32 nBonus);          // extra money for winning (paid double)
void GameMode4_WinSkinsEvent(void);
void GameMode4_WinEvent(void);
void GameMode4_ExitFE_Empty(void);

// GameMode4Menu.c and LadderMap.c: the map. Each event has a node on it; the menus place the
// nodes, and the cursor jumps to the nearest node in the direction pressed. First come six regions of
// three nodes, then the six region finals (one node each) and the World final.
#define LADDERMAP_NODES_PER_REGION        3   // without the region's final
#define LADDERMAP_FIRST_REGION_FINAL_NODE 18
#define LADDERMAP_WORLD_FINAL_NODE        24
#define LADDERMAP_NO_NODE                 -1  // a search of the map found none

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
    LADDERMAP_DIR_UP             = 0,
    LADDERMAP_DIR_DOWN           = 1,
    LADDERMAP_DIR_LEFT           = 2,
    LADDERMAP_DIR_RIGHT          = 3
};

// The map's regions (LadderMap_GetNodeRegion).
#define LADDERMAP_REGION_US_NORTHWEST        0
#define LADDERMAP_REGION_US_SOUTHWEST        1
#define LADDERMAP_REGION_US_EAST             2
#define LADDERMAP_REGION_EUROPE              3
#define LADDERMAP_REGION_PACIFIC             4
#define LADDERMAP_REGION_SOUTHERN_HEMISPHERE 5
#define LADDERMAP_REGION_WORLD               6
#define LADDERMAP_NUM_REGIONS                7

// A node's state on the map (LadderMap_GetNodeState).
#define LADDERMAP_NODE_HIDDEN -1  // not on the map (LadderMap_IsNodeShown)
#define LADDERMAP_NODE_OPEN   0   // not won yet; every event it needs is won
#define LADDERMAP_NODE_WON    1
#define LADDERMAP_NODE_LOCKED 2   // not won yet; an event it needs is not won either

extern LadderMap gLadderMap;
extern s32 gLadderNodeEvents[LADDER_NUM_EVENTS];  // the event at each node
extern char* gLadderRegionNames[LADDERMAP_NUM_REGIONS];  // each region's name
extern char* gLadderHoleSetNames[LADDER_NUM_HOLE_SETS];  // each hole-selection preset's name ("All"...)
extern char* gLadderStageNames[LADDER_NUM_STAGES + 1];   // each stage's name, then NULL

// LadderMap.c
int  LadderMap_GetNodeState(int nNode);                          // its LADDERMAP_NODE_*
int  LadderMap_GetNodeRegion(int nNode);                         // its LADDERMAP_REGION_*
int  LadderMap_GetEventStage(int nEvent);                        // its LADDER_STAGE_*
void LadderMap_MarkNodesInDirection(int nDir, u8* aCandidates);  // marks the nodes in that direction
int  LadderMap_FindNearestMarkedNode(u8* aCandidates);           // the marked node nearest the cursor's
int  LadderMap_FindFirstPlayableNode(void);                      // the first playable event's node
void LadderMap_UnmarkHiddenNodes(u8* aCandidates);               // unmarks the nodes not shown

#endif
