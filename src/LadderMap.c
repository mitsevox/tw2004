// LadderMap.c: the rules of the ladder's map screen in game mode 4 (GameMode4Menu.c holds its
// front-end messages). Each of the 25 events has a node on the map (gLadderNodeEvents); this file
// gives a node's region and state and finds the node the cursor moves to.

#include "engine.h"
#include "frontend/fe.h"
#include "game/modes/ladder.h"

char* gLadderRegionNames[LADDERMAP_NUM_REGIONS] = {
    "US Northwest", "US Southwest", "US East", "Europe", "Pacific", "Southern Hemisphere", "World",
};

s32 gLadderNodeEvents[LADDER_NUM_EVENTS] = {
    1, 0, 2, 5, 6, 4, 8, 10, 9, 13, 12, 14, 18, 16, 17, 20, 21, 22, 3, 7, 11, 15, 19, 23, 24,
};

char* gLadderHoleSetNames[LADDER_NUM_HOLE_SETS] = { "None", "All", "Front 9", "Back 9" };

char* gLadderStageNames[LADDER_NUM_STAGES + 1] = { "1/4", "2/4", "3/4", "Dominated", "World", NULL };

static int LadderMap_IsNodeShown(int nNode);

// Whether the node holds a region's fourth and last event (the "Dominated" stage).
static u8 LadderMap_IsRegionFinalNode(int nNode) {
    int bRegionFinal = 0;

    if (nNode >= LADDERMAP_FIRST_REGION_FINAL_NODE && nNode < LADDERMAP_WORLD_FINAL_NODE) {
        bRegionFinal = 1;
    }
    return bRegionFinal;
}

static u8 LadderMap_IsWorldFinalNode(int nNode) {
    return nNode == LADDERMAP_WORLD_FINAL_NODE;
}

// The World region holds only the World final.
static u8 LadderMap_IsWorldRegion(int nRegion) {
    return nRegion == LADDERMAP_REGION_WORLD;
}

// Whether the current profile has won the region: its first three events (the region final does not
// count), or the World final for the World region.
static u8 LadderMap_HasWonRegion(int nRegion) {
    int nProfile = FE_GetCurrUserID();

    if (LadderMap_IsWorldRegion(nRegion)) {
        return GameMode4_HasWonEvent(nProfile, LADDER_WORLD_FINAL_EVENT);
    }
    return GameMode4_HasWonEvent(nProfile, gLadderNodeEvents[nRegion * LADDERMAP_NODES_PER_REGION]) &&
           GameMode4_HasWonEvent(nProfile, gLadderNodeEvents[nRegion * LADDERMAP_NODES_PER_REGION + 1]) &&
           GameMode4_HasWonEvent(nProfile, gLadderNodeEvents[nRegion * LADDERMAP_NODES_PER_REGION + 2]);
}

// Whether the current profile has won every event but the World final.
static u8 LadderMap_HasWonAllButFinal(void) {
    int nProfile;
    int i;
    u8 bWonAll = 1;

    nProfile = FE_GetCurrUserID();
    for (i = 0; i < LADDER_WORLD_FINAL_EVENT; i++) {
        if (!GameMode4_HasWonEvent(nProfile, i)) {
            bWonAll = 0;
        }
    }
    return bWonAll;
}

// A node's state on the map for the current profile (LADDERMAP_NODE_*). The World final, the
// region finals and the other nodes have a branch each, but the three do the same.
int LadderMap_GetNodeState(int nNode) {
    int nProfile;
    int nEvent = gLadderNodeEvents[nNode];

    nProfile = FE_GetCurrUserID();
    if (!LadderMap_IsNodeShown(nNode)) return LADDERMAP_NODE_HIDDEN;
    if (LadderMap_IsWorldFinalNode(nNode)) {
        if (GameMode4_HasWonEvent(nProfile, nEvent)) return LADDERMAP_NODE_WON;
        return GameMode4_IsEventOpen(nProfile, nEvent) ? LADDERMAP_NODE_OPEN : LADDERMAP_NODE_LOCKED;
    }
    if (LadderMap_IsRegionFinalNode(nNode)) {
        if (GameMode4_HasWonEvent(nProfile, nEvent)) return LADDERMAP_NODE_WON;
        return GameMode4_IsEventOpen(nProfile, nEvent) ? LADDERMAP_NODE_OPEN : LADDERMAP_NODE_LOCKED;
    }
    if (GameMode4_HasWonEvent(nProfile, nEvent)) return LADDERMAP_NODE_WON;
    return GameMode4_IsEventOpen(nProfile, nEvent) ? LADDERMAP_NODE_OPEN : LADDERMAP_NODE_LOCKED;
}

// Whether a node is on the map: the World final once every other event is won; a region final once
// its region is won (LadderMap_HasWonRegion); a region's first three nodes only until then, when its
// final takes their place.
static int LadderMap_IsNodeShown(int nNode) {
    u8 bRegionWon = LadderMap_HasWonRegion(LadderMap_GetNodeRegion(nNode));

    if (LadderMap_IsWorldFinalNode(nNode)) {
        return LadderMap_HasWonAllButFinal();
    }
    if (LadderMap_IsRegionFinalNode(nNode)) {
        return bRegionWon;
    }
    return !bRegionWon;
}

// A node's region (LADDERMAP_REGION_*). The finals come in the order of the regions, the World's last.
int LadderMap_GetNodeRegion(int nNode) {
    if (nNode < LADDERMAP_FIRST_REGION_FINAL_NODE) {
        return nNode / LADDERMAP_NODES_PER_REGION;
    }
    return nNode <= LADDERMAP_WORLD_FINAL_NODE ? nNode - LADDERMAP_FIRST_REGION_FINAL_NODE
                                               : LADDERMAP_REGION_US_NORTHWEST;
}

// An event's stage within its region (LADDER_STAGE_*), which indexes gLadderStageNames. It takes an
// event, not a node.
int LadderMap_GetEventStage(int nEvent) {
    if (nEvent < LADDER_WORLD_FINAL_EVENT) {
        return nEvent % LADDER_EVENTS_PER_REGION;
    }
    return nEvent == LADDER_WORLD_FINAL_EVENT ? LADDER_STAGE_WORLD : LADDER_STAGE_ONE_QUARTER;
}

// Sets aCandidates[i] for each node that lies in direction nDir (LADDERMAP_DIR_UP to
// LADDERMAP_DIR_RIGHT; y grows downwards) from the cursor's node, within 45 degrees either side, and
// clears it for the others. The cursor's own entry is left as it was, and so is every entry for any
// other nDir.
void LadderMap_MarkNodesInDirection(int nDir, u8* aCandidates) {
    f32 fDX;
    f32 fDY;
    f32 fCursorX = gLadderMap.aNodes[gLadderMap.nNode].fX;
    f32 fCursorY = gLadderMap.aNodes[gLadderMap.nNode].fY;
    int i;
    u8 bInDirection;

    for (i = 0; i < LADDER_NUM_EVENTS; i++) {
        if (i != gLadderMap.nNode) {
            fDX = gLadderMap.aNodes[i].fX - fCursorX;
            fDY = gLadderMap.aNodes[i].fY - fCursorY;
            switch (nDir) {
            case LADDERMAP_DIR_UP:
                bInDirection = 0;
                if (fDY < 0.0f && -fDY > fabsf(fDX)) {
                    bInDirection = 1;
                }
                aCandidates[i] = bInDirection;
                break;
            case LADDERMAP_DIR_DOWN:
                bInDirection = 0;
                if (fDY > 0.0f && fDY > fabsf(fDX)) {
                    bInDirection = 1;
                }
                aCandidates[i] = bInDirection;
                break;
            case LADDERMAP_DIR_LEFT:
                bInDirection = 0;
                if (fDX < 0.0f && -fDX > fabsf(fDY)) {
                    bInDirection = 1;
                }
                aCandidates[i] = bInDirection;
                break;
            case LADDERMAP_DIR_RIGHT:
                bInDirection = 0;
                if (fDX > 0.0f && fDX > fabsf(fDY)) {
                    bInDirection = 1;
                }
                aCandidates[i] = bInDirection;
                break;
            }
        }
    }
}

// The node marked in aCandidates that lies nearest the cursor's node in a straight line,
// LADDERMAP_NO_NODE when none is marked.
int LadderMap_FindNearestMarkedNode(u8* aCandidates) {
    f32 fCursorX = gLadderMap.aNodes[gLadderMap.nNode].fX;
    f32 fCursorY = gLadderMap.aNodes[gLadderMap.nNode].fY;
    f32 fNearest = 3.4028235e38f;   // the largest f32
    f32 fDX;
    f32 fDY;
    f32 fDistance;
    int i;
    int nNearest = LADDERMAP_NO_NODE;

    for (i = 0; i < LADDER_NUM_EVENTS; i++) {
        if (aCandidates[i]) {
            fDX = fCursorX - gLadderMap.aNodes[i].fX;
            fDY = fCursorY - gLadderMap.aNodes[i].fY;
            fDX *= fDX;
            fDY *= fDY;
            fDistance = Math_Sqrt(fDX + fDY);
            if (fDistance < fNearest) {
                nNearest = i;
                fNearest = fDistance;
            }
        }
    }
    return nNearest;
}

// Whether the current profile has the event still to win and has won every event it needs.
static u8 LadderMap_IsEventPlayable(int nEvent) {
    int bPlayable;
    int nProfile = FE_GetCurrUserID();

    bPlayable = 0;
    if (!GameMode4_HasWonEvent(nProfile, nEvent) && GameMode4_IsEventOpen(nProfile, nEvent)) {
        bPlayable = 1;
    }
    return bPlayable;
}

static int LadderMap_FindEventNode(int nEvent) {
    int i;

    for (i = 0; i < LADDER_NUM_EVENTS; i++) {
        if (nEvent == gLadderNodeEvents[i]) return i;
    }
    return LADDERMAP_NO_NODE;
}

// The node of the lowest-numbered event the current profile may play and has not won, else the
// World final's.
int LadderMap_FindFirstPlayableNode(void) {
    int i;

    for (i = 0; i < LADDER_NUM_EVENTS; i++) {
        if (LadderMap_IsEventPlayable(i)) {
            return LadderMap_FindEventNode(i);
        }
    }
    return LadderMap_FindEventNode(LADDER_WORLD_FINAL_EVENT);
}

// Clears aCandidates for every node that is not on the map, so a move in a direction never picks one.
void LadderMap_UnmarkHiddenNodes(u8* aCandidates) {
    int i;

    for (i = 0; i < LADDER_NUM_EVENTS; i++) {
        if (!LadderMap_IsNodeShown(i)) {
            aCandidates[i] = 0;
        }
    }
}
