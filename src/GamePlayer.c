// GamePlayer.c: the players: made from the golfers' table, who controls them, the clubs in their bags.
// Also the phantom: a copy of a human player whose shot the CPU works out while the human lines up,
// for the caddie's putt tip, the putt preview and the lucky shot.

#include "golfer.h"
#include "endian.h"
#include "ball.h"
#include "game.h"
#include "engine.h"
#include "game/save.h"
#include "frontend/fe.h"

#define PHANTOM_TOLERANCE_SQ (0.05f * 0.05f)    // its ball must stop this near the target, in yards
#define PHANTOM_LAST_FRAME   599                // it gives up after this one

// The golfer records' name codes (GolferData_t, from aClubs to the end).
#define NUM_CLUB_NAME_CODES 21

static s32 gPhantomFrames;      // how long the phantom has been at it
static u8  gbPhantomActive;
static u8  gbPhantomDone;       // its shot is ready, or it gave up
u8         gNumPlayersSetUp;

GolferData_t gGolferTable[NUM_GOLFERS];
GolferData_t gCurGolferRecord;
Player       gPlayers[NUM_PLAYER_SLOTS];

static void GolferStats_StreamCallback(TStreamData* pStreamData);
static void GolferStats_PostLoad(void);
static int  GolferStats_GetBonusStatForModLevel(int modLevel);
static void GolferStats_ByteSwapClubNames(void);

// ---- the phantom --------------------------------------------------------------------------------

// Starts the phantom for a human's putt or lucky shot (Player.perfect), outside split screen: the
// player is copied into PHANTOM_SLOT as a CPU, aimed at the pin.
void AICore_CreatePhantom(int PlayerID) {
    if ((!gPlayers[PlayerID].perfect && gPlayers[PlayerID].type != SHOT_TYPE_PUTT_e) ||
        PLR_IsAIPlayer(PlayerID) || gSession.nSplitScreen) {
        return;
    }
    Mem_cpy(&gPlayers[PHANTOM_SLOT], &gPlayers[PlayerID], sizeof(Player));
    gPlayers[PHANTOM_SLOT].Controller = PLR_CONTROLLER_AI_e;
    AI_DefaultTarget(PHANTOM_SLOT);
    gPlayers[PHANTOM_SLOT].nRehearseState = REHEARSE_RESET;
    gbPhantomDone = 0;
    gbPhantomActive = 1;
    gPhantomFrames = 0;
}

// Stops the phantom: at the end of a golfer's turn, and when a lucky shot like its own is struck.
void AICore_ReleasePhantom(void) {
    gbPhantomActive = 0;
}

// One frame of the phantom's rehearsal, run while the player lines up the shot. A putt is done once
// one stops within the tolerance of the pin. A lucky shot is done once one stops within a quarter of a
// yard of it, and goes on being corrected after that.
void AICore_PhantomThink(int PlayerID) {
    f32 fDist2;

    if ((!gPlayers[PlayerID].perfect && gPlayers[PlayerID].type != SHOT_TYPE_PUTT_e) ||
        PLR_IsAIPlayer(PlayerID) || gSession.nSplitScreen) {
        return;
    }
    if (!gbPhantomActive) {
        return;
    }
    if (gPlayers[PlayerID].perfect) {
        AIBrain_Think(PHANTOM_SLOT, &fDist2, 0, PHANTOM_TOLERANCE_SQ);
        if (fDist2 < 0.25f * 0.25f) {
            gbPhantomDone = 1;
        }
    } else {
        if (gbPhantomDone) {
            return;
        }
        if (AIBrain_Think(PHANTOM_SLOT, NULL, 0, PHANTOM_TOLERANCE_SQ)) {
            gbPhantomDone = 1;
        }
    }
    gPhantomFrames++;
}

// The caddie's putt tip: the point the phantom aims at, into vec (0, 0, 0, 0 when the shot has no tip
// or the phantom gave up). Returns a CADDIE_AIM_ value.
s8 AICore_PhantomPuttMe(int PlayerID, f32* vec) {
    if (gPlayers[PlayerID].type != SHOT_TYPE_PUTT_e || PLR_IsAIPlayer(PlayerID) || gSession.nSplitScreen) {
        vec[0] = 0.0f;
        vec[1] = 0.0f;
        vec[2] = 0.0f;
        vec[3] = 0.0f;
        return CADDIE_AIM_NONE;
    }
    if (gPhantomFrames > PHANTOM_LAST_FRAME) {
        vec[0] = 0.0f;
        vec[1] = 0.0f;
        vec[2] = 0.0f;
        vec[3] = 0.0f;
        gbPhantomDone = 1;
        return CADDIE_AIM_GAVE_UP;
    }
    LLMath_CopyVec(gPlayers[PHANTOM_SLOT].targetPos, vec);
    return (s8)gbPhantomDone;
}

// A human's lucky shot is struck (SW_vImpact): it becomes the phantom's (club, stance, kind, power and
// aim) if that is done and the two are alike: clubs at most two apart, the same kind, aims within 5
// degrees. Unlike, the shot is no longer lucky. Using the phantom's puts the player's lucky-shot odds
// back to their worst.
void AICore_PhantomImpartKnowledge(int PlayerID) {
    f32 diff;

    if (gPlayers[PlayerID].perfect == 0 || PLR_IsAIPlayer(PlayerID) || gSession.nSplitScreen != 0) {
        return;
    }
    if (gPlayers[PlayerID].club > gPlayers[PHANTOM_SLOT].club + 2) {
        gPlayers[PlayerID].perfect = 0;
        return;
    }
    if (gPlayers[PHANTOM_SLOT].club > gPlayers[PlayerID].club + 2) {
        gPlayers[PlayerID].perfect = 0;
        return;
    }
    if (gPlayers[PHANTOM_SLOT].type != gPlayers[PlayerID].type) {
        gPlayers[PlayerID].perfect = 0;
        return;
    }
    diff = gPlayers[PlayerID].direction - gPlayers[PHANTOM_SLOT].direction;
    while (diff < -PI) {
        diff += 2 * PI;
    }
    while (diff > PI) {
        diff -= 2 * PI;
    }
    if (fabs(diff) > DEG(5.0f)) {
        gPlayers[PlayerID].perfect = 0;
        return;
    }
    if (gbPhantomDone) {
        EXPERT_ResetBlingBling(PlayerID);
        gPlayers[PlayerID].club = gPlayers[PHANTOM_SLOT].club;
        gPlayers[PlayerID].stance = gPlayers[PHANTOM_SLOT].stance;
        gPlayers[PlayerID].type = gPlayers[PHANTOM_SLOT].type;
        gPlayers[PlayerID].strength = gPlayers[PHANTOM_SLOT].strength;
        gPlayers[PlayerID].direction = gPlayers[PHANTOM_SLOT].direction;
    }
    AICore_ReleasePhantom();
}

// The phantom's shot as it stands becomes the player's, for the putt preview
// (STATEFUNC_GreenWatchRollInit, which puts the player's own back afterwards).
void AICore_PhantomGiveItToMeNow(int PlayerID) {
    gPlayers[PlayerID].club = gPlayers[PHANTOM_SLOT].club;
    gPlayers[PlayerID].stance = gPlayers[PHANTOM_SLOT].stance;
    gPlayers[PlayerID].type = gPlayers[PHANTOM_SLOT].type;
    gPlayers[PlayerID].strength = gPlayers[PHANTOM_SLOT].strength;
    gPlayers[PlayerID].direction = gPlayers[PHANTOM_SLOT].direction;
}

// ---- the golfers' table -------------------------------------------------------------------------

void GolferStats_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('stat', GolferStats_StreamCallback);
}

void GolferStats_UnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('stat');
}

// The golfers' records ('stat') have loaded: into gGolferTable.
static void GolferStats_StreamCallback(TStreamData* pStreamData) {
    Mem_cpy(gGolferTable, pStreamData->pData, pStreamData->uSize);
    GolferStats_ByteSwapClubNames();
    Circular_MemFreeFunc(pStreamData);
    GolferStats_PostLoad();
}

// No players yet. gCurGolferRecord would become the first created golfer, but no code fills it. The
// demo set-up, which no code turns on, would give every golfer the same attributes and bag.
static void GolferStats_PostLoad(void) {
    int i;
    int nStat;

    gNumPlayersSetUp = 0;
    if ((s8)gCurGolferRecord.available != 0) {
        Mem_cpy(&gGolferTable[FIRST_CREATED_GOLFER], &gCurGolferRecord, sizeof(GolferData_t));
    }
    if (gSession.uFlags & SESSION_DEMO_SETUP) {
        for (i = 0; i < NUM_GOLFERS; i++) {
            for (nStat = 0; nStat < NUM_ATTRS; nStat++) {
                gGolferTable[i].baseStats[nStat] = ATTR_DEMO_SETUP;
            }
            gGolferTable[i].clubAvailable = BAG_STANDARD;
        }
    }
}

// A player's attribute stat (ATTR_). type is ATTR_BASE, the golfer's own value plus its equipment's
// bonus; ATTR_MODIFIERS, what the player has on top at the moment; or ATTR_TOTAL, both. A CPU playing
// one of the table's own golfers has crapStats for its own values in the ladder (in every mode with
// SESSION_ALT_ATTRIBUTES, but no code sets it).
s8 PLR_GetStat(Player* pPlayer, int stat, int type) {
    s8 return_value = 0;
    s8 nBase;

    if (type == ATTR_BASE || type == ATTR_TOTAL) {
        if (PLR_IsAIController(pPlayer->Controller) && pPlayer->data.ID < FIRST_CREATED_GOLFER &&
            (GM_GetModeType() == GM_Laddered_mode || (gSession.uFlags & SESSION_ALT_ATTRIBUTES))) {
            nBase = (s8)pPlayer->data.crapStats[stat]
                   + GolferStats_GetBonusStatForModLevel(pPlayer->data.modLevel[stat]);
            return_value = nBase;
        } else {
            nBase = (s8)pPlayer->data.baseStats[stat]
                   + GolferStats_GetBonusStatForModLevel(pPlayer->data.modLevel[stat]);
            return_value = nBase;
        }
    }
    if (type == ATTR_MODIFIERS || type == ATTR_TOTAL) {
        return_value += (s8)pPlayer->modStats[stat];
    }
    return return_value;
}

// ---- making the players -------------------------------------------------------------------------

void PLR_OpenONCE_Empty(void) {
}

void PLR_CloseONCE_Empty(void) {
}

// Makes the round's players from the session's golfers, controllers and bags. In split screen the even
// players have the left half, the odd ones the right.
void PLR_CreateAll(void) {
    u8 i;

    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (i % 2 != 0) {
            PLR_CreatePlayer(i, gSession.nGolfer[i], gSession.nController[i], gSession.uBag[i],
                             VIEW_PLACEMENT_RIGHT);
        } else {
            PLR_CreatePlayer(i, gSession.nGolfer[i], gSession.nController[i], gSession.uBag[i],
                             VIEW_PLACEMENT_LEFT);
        }
    }
}

// Makes player plrID from golfer who's record. clubSelection is the bag, 0 for the record's own (or
// BAG_NO_PUTTER if that is empty). In split screen both the player's views are the half where says;
// otherwise both are view 0, except that while a round is being set up the second is view 2, with a
// still camera. The player takes the character already in its slot, if there is one.
void PLR_CreatePlayer(int plrID, int who, int Controller, u32 clubSelection, int where) {
    Player* pPlayer = &gPlayers[plrID];
    s32     i;

    pPlayer->PlayerID = plrID;
    Mem_cpy(&pPlayer->data, &gGolferTable[who], sizeof(GolferData_t));
    pPlayer->data.ID = who;
    if (gSession.uFlags & SESSION_FULL_BAGS) {
        clubSelection |= BAG_ALL;
    }
    if (clubSelection != 0) {
        pPlayer->data.clubAvailable = clubSelection;
    }
    if (pPlayer->data.clubAvailable == 0) {
        pPlayer->data.clubAvailable = BAG_NO_PUTTER;
    }
    for (i = 0; i < NUM_ATTRS; i++) {
        pPlayer->modStats[i] = 0;
    }
    pPlayer->club = CLUB_DRIVER1_e;
    pPlayer->direction = 0.0f;
    pPlayer->strength = 100.0f;
    pPlayer->type = SHOT_TYPE_DRIVE_e;
    pPlayer->stance = STANCE_NORMAL;
    pPlayer->Pos[0] = 0.0f;
    pPlayer->Pos[1] = 0.0f;
    pPlayer->Pos[2] = 0.0f;
    pPlayer->Pos[3] = 0.0f;
    pPlayer->ball.nLie = LIE_TEE_e;
    pPlayer->targetPos[0] = 0.0f;
    pPlayer->targetPos[1] = 0.0f;
    pPlayer->targetPos[2] = 0.0f;
    pPlayer->targetPos[3] = 0.0f;
    Quat_IdentifyForMul(pPlayer->ballRot);
    pPlayer->Controller = Controller;
    pPlayer->mulligan = 0;
    if (gSession.nSplitScreen) {
        if (where == VIEW_PLACEMENT_LEFT) {
            if (!ViewController_IsActive(0)) {
                ViewController_Init(0, 0.0f, 0.0f, 0.5f, 1.0f);
            }
            pPlayer->viewControllerID[0] = 0;
            pPlayer->viewControllerID[1] = 0;
            ViewController_SetActivePlayerNumber(pPlayer->viewControllerID[0], plrID);
            ViewController_SetActivePlayerNumber(pPlayer->viewControllerID[1], plrID);
        } else if (where == VIEW_PLACEMENT_RIGHT) {
            if (!ViewController_IsActive(1)) {
                ViewController_Init(1, 0.5f, 0.0f, 0.5f, 1.0f);
            }
            pPlayer->viewControllerID[0] = 1;
            pPlayer->viewControllerID[1] = 1;
            ViewController_SetActivePlayerNumber(pPlayer->viewControllerID[0], plrID);
            ViewController_SetActivePlayerNumber(pPlayer->viewControllerID[1], plrID);
        }
    } else {
        if (!ViewController_IsActive(0)) {
            ViewController_Init(0, 0.0f, 0.0f, 1.0f, 1.0f);
        }
        pPlayer->viewControllerID[0] = 0;
        ViewController_SetActivePlayerNumber(pPlayer->viewControllerID[0], plrID);
        if (gSession.nGameType == GAMESTATE_IG_SETUP) {
            int nView;

            if (!ViewController_IsActive(2)) {
                ViewController_Init(2, 0.0f, 0.0f, 1.0f, 1.0f);
            }
            pPlayer->viewControllerID[1] = 2;
            ViewController_SetActivePlayerNumber(pPlayer->viewControllerID[1], plrID);
            nView = pPlayer->viewControllerID[1];
            CameraController_SetCameraMode(ViewController_GetCameraControl(nView), CAMMODE_STILL, plrID,
                                          nView);
        } else {
            pPlayer->viewControllerID[1] = 0;
            ViewController_SetActivePlayerNumber(pPlayer->viewControllerID[1], plrID);
        }
    }
    pPlayer->pCharacterAnim = gViewSlots[plrID].pChar;
    if (pPlayer->pCharacterAnim != NULL) {
        pPlayer->pCharacterAnim->nPlayer = plrID;
        if (gSession.nSplitScreen == 2) {
            pPlayer->pCharacterAnim->nUnreadPlayerOrder = gNumPlayersSetUp * 2;
        }
    }
    pPlayer->tcsInitialized = 0;
    pPlayer->lastShotOB = 0;
    pPlayer->OBCount = 0;
    pPlayer->delayTime = 0.0f;
    pPlayer->shotLimitExceeded = 0;
    pPlayer->tapInCheat = 0;
    pPlayer->tapInFound = 0;
    pPlayer->replayFlags = 0;
    gNumPlayersSetUp++;
}

// Ends every player's golfer states and lets its character go; the round's players are gone.
void PLR_DeleteAll(void) {
    int i;

    for (i = 0; i < gSession.nNumPlayers; i++) {
        GOLFERSTATE_Kill(i);
        PLAYER(i)->pCharacterAnim = NULL;
    }
    gNumPlayersSetUp = 0;
}

// ---- who the players are --------------------------------------------------------------------------

// Whether the player's ball is on the tee.
u8 PLR_OnTee(int PlayerID) {
    return gPlayers[PlayerID].ball.nLie == LIE_TEE_e;
}

// Whether the player's ball is in the cup. A conceded hole counts too (Player_IsHoledNotConceded).
u8 PLR_HoledOut(int PlayerID) {
    return gPlayers[PlayerID].ball.nLie == LIE_INCUP_e;
}

// Whether the player finished the hole by playing it out, not by conceding it.
u8 Player_IsHoledNotConceded(int PlayerID) {
    int bPlayedOut = 0;

    if (gPlayers[PlayerID].ball.nLie == LIE_INCUP_e
        && (s8)GOLFERSTATE_GetCurrentState(PlayerID) != GS_CONCEDED) {
        bPlayedOut = 1;
    }
    return bPlayedOut;
}

u8 PLR_IsAIPlayer(int PlayerID) {
    return gPlayers[PlayerID].Controller == PLR_CONTROLLER_AI_e;
}

// Whether the CPU plays both of a team's players. Team 0 is players 0 and 1; any other number is
// players 2 and 3.
u8 PLR_IsAITeam(int teamID) {
    s32 i;
    int plr = PLR_3_e;

    if (teamID == 0) {
        plr = PLR_1_e;
    }
    for (i = 0; i < 2; i++) {
        if (gPlayers[plr + i].Controller != PLR_CONTROLLER_AI_e) {
            return 0;
        }
    }
    return 1;
}

// Whether humans play both of a team's players.
u8 PLR_IsHumanTeam(int teamID) {
    s32 i;
    int plr = PLR_3_e;

    if (teamID == 0) {
        plr = PLR_1_e;
    }
    for (i = 0; i < 2; i++) {
        if (gPlayers[plr + i].Controller == PLR_CONTROLLER_AI_e) {
            return 0;
        }
    }
    return 1;
}

u8 PLR_IsAIController(int controller) {
    return controller == PLR_CONTROLLER_AI_e;
}

u8 PLR_IsOnlinePlayer(int PlayerID) {
    return gPlayers[PlayerID].Controller == PLR_CONTROLLER_ONLINE_e;
}

u8 PLR_IsLocalHumanPlayer(int PlayerID) {
    if (gPlayers[PlayerID].Controller <= PLR_CONTROLLER_2d_e) {
        return 1;
    }
    return 0;
}

u8 PLR_IsLocalHumanController(int controller) {
    return controller <= PLR_CONTROLLER_2d_e;
}

u8 PLR_IsHumanPlayer(int PlayerID) {
    if (gPlayers[PlayerID].Controller <= PLR_CONTROLLER_ONLINE_e) {
        return 1;
    }
    return 0;
}

u8 PLR_IsHumanController(int controller) {
    return controller <= PLR_CONTROLLER_ONLINE_e;
}

// ---- the bag ------------------------------------------------------------------------------------

// Puts a club in the player's bag. Returns 0 if it was there already.
u8 PLR_AddClub(int PlayerID, int club) {
    Player* pPlayer = &gPlayers[PlayerID];
    u32     clubMask = 1 << club;
    u8      retval = 0;

    if (!(pPlayer->data.clubAvailable & clubMask)) {
        pPlayer->data.clubAvailable |= clubMask;
        retval = 1;
    }
    return retval;
}

// Takes a club out of the player's bag. Returns 0 if it was not there.
u8 PLR_RemoveClub(int PlayerID, int club) {
    Player* pPlayer = &gPlayers[PlayerID];
    u32     clubMask = 1 << club;
    u8      retval = 0;

    if (pPlayer->data.clubAvailable & clubMask) {
        pPlayer->data.clubAvailable &= ~clubMask;
        retval = 1;
    }
    return retval;
}

u8 PLR_HasClub(int PlayerID, int club) {
    Player* pPlayer = &gPlayers[PlayerID];
    u32     clubMask = 1 << club;
    u8      retval = 0;

    if (pPlayer->data.clubAvailable & clubMask) {
        retval = 1;
    }
    return retval;
}

int PLR_CountClubs(int PlayerID) {
    Player* pPlayer = &gPlayers[PlayerID];
    int     clubcount = 0;
    int     i;

    for (i = 0; i < CLUB_MAX_e; i++) {
        if (pPlayer->data.clubAvailable & (1 << i)) {
            clubcount++;
        }
    }
    return clubcount;
}

// ---- the golfers' table: lookups and byte order -------------------------------------------------

// The attribute points a level of equipment adds: the level itself for 1 to 4, else 0.
static int GolferStats_GetBonusStatForModLevel(int modLevel) {
    int retVal = 0;

    switch (modLevel) {
    case 1:
        retVal = 1;
        break;
    case 2:
        retVal = 2;
        break;
    case 3:
        retVal = 3;
        break;
    case 4:
        retVal = 4;
        break;
    }
    return retVal;
}

// The first golfer in the table that looks like character modelID, or -1.
int GolferStats_GetStatIndexFromModelID(int modelID) {
    int i;

    for (i = 0; i < NUM_GOLFERS; i++) {
        if (modelID == gGolferTable[i].modelID) {
            return i;
        }
    }
    return -1;
}

// The records' club name codes come little-endian.
static void GolferStats_ByteSwapClubNames(void) {
    u8* pSrc;
    int i;

    for (i = 0; i < NUM_GOLFERS; i++) {
        pSrc = (u8*)gGolferTable[i].aClubs;
        BYTESWAP_SWAPDATA(&pSrc, (u8*)gGolferTable[i].aClubs, NUM_CLUB_NAME_CODES * sizeof(u64),
                          sizeof(u64));
    }
}
