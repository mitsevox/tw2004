// FEgolferanim.c: the golfer shown on the menu screens, above all the create-a-player (CrAP) screen's.
// His state is CrAPState (gpCrAPState). In order:
// - the loader: a state machine (gFEStreamStateMgr, its states gFEStreamStates, FE_StreamFunc_*)
//   that streams the next golfer's file in, loads his textures, and swaps them when his clothes
//   change;
// - each frame: FE_vUpdateGolferAll animates, places and lights him and runs the CrAP
//   screen's queued animation; the render code draws him, straight into the frame or through a
//   screen-copy texture that fades him in and out (gFEOffscreenBufferRender);
// - what the menus call: the CrAP camera's idle state, the queued animation and its camera shot,
//   the club he holds, what the screen shows (the golfer, his clubs or the ball), his handedness
//   and when a texture swap is switched in.

#include "game.h"
#include "camera.h"
#include "character.h"
#include "frontend/fe.h"
#include "game/frontend.h"
#include "gx.h"
#include "lighting.h"
#include "terrain.h"
#include "charstate.h"
#include "dynobj.h"
#include "lldyntex.h"
#include "ustream.h"

// The golfers the menus show in turn when none is picked: four rows of five golfer ids, the row
// picked at random.
s32 gFEGolferCycle[4][5] = {
    { 0, 5, 11, 14, 16 },
    { 1, 2, 20, 17, 10 },
    { 0, 8, 21, 24, 26 },
    { 1, 27, 4, 15, 25 },
};

// Where the menu golfer stands: FE_vUpdateGolferAll places him
// there, char.c's front-end golfer stream callback a golfer that has just come in.
f32 gFEGolferPos[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

// Per screen kind: two vectors copied into CrAPState.vUnreadScreenVector1 and vUnreadScreenVector2
// (all three are the same).
f32 lbl_80189A40[2][4] = { { 0.5f, 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 0.0f, 1.0f } };
f32 lbl_80189A60[2][4] = { { 0.5f, 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 0.0f, 1.0f } };
f32 lbl_80189A80[2][4] = { { 0.5f, 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 0.0f, 1.0f } };

static void FE_StreamFunc_IdleInit(void);
static void FE_StreamFunc_IdleUpdate(void);
static void FE_StreamFunc_IdleClose(void);
static void FE_StreamFunc_IdleInterrupt(void);
static void FE_StreamFunc_SkinInit(void);
static void FE_StreamFunc_SkinUpdate(void);
static void FE_StreamFunc_SkinClose(void);
static void FE_StreamFunc_SkinInterrupt(void);
static void FE_StreamFunc_TexturesInit(void);
static void FE_StreamFunc_TexturesUpdate(void);
static void FE_StreamFunc_TexturesClose(void);
static void FE_StreamFunc_TexturesInterrupt(void);
static void FE_StreamFunc_SwapTexturesInit(void);
static void FE_StreamFunc_SwapTexturesUpdate(void);
static void FE_StreamFunc_SwapTexturesClose(void);
static void FE_StreamFunc_SwapTexturesInterrupt(void);

// The loader's states: 1 wait for a golfer to load, 2 stream him in, 3 set him up, 4 set up the
// golfer already loaded.
FEGolferState gFEStreamStates[FE_NUM_GOLFER_STATES] = {
    { NULL, NULL, NULL, NULL, 0 },
    { FE_StreamFunc_IdleInit, FE_StreamFunc_IdleUpdate,
      FE_StreamFunc_IdleClose, FE_StreamFunc_IdleInterrupt, 2 },
    { FE_StreamFunc_SkinInit, FE_StreamFunc_SkinUpdate,
      FE_StreamFunc_SkinClose, FE_StreamFunc_SkinInterrupt, 3 },
    { FE_StreamFunc_TexturesInit, FE_StreamFunc_TexturesUpdate,
      FE_StreamFunc_TexturesClose, FE_StreamFunc_TexturesInterrupt, 1 },
    { FE_StreamFunc_SwapTexturesInit, FE_StreamFunc_SwapTexturesUpdate,
      FE_StreamFunc_SwapTexturesClose, FE_StreamFunc_SwapTexturesInterrupt, 1 },
};

GxTexture gFEBufferTextures[2];     // over gDispImageBuffers's two image buffers (FE_InitGolferTextures)
// the golfer copied out of the frame (FE_CopyGolferToTexture), drawn faded by FE_DrawGolferTexture
GxTexture gFEScreenCopyTex;
FEGolferMachine gFEStreamStateMgr;  // the loader's state machine (FE_StreamInitStateMgr)

s32 gFEOffscreenBufferRender = 1;   // draw the golfer through gFEScreenCopyTex (FE_SetOffscreenBufferRender)
f32 gFEDimAlphaMax = 0.17f;         // while bDimmed is set: the most the display's alpha fAlpha may be
f32 lbl_80281338 = 0.1f;            // while bDimmed is set: fUnreadRed, fUnreadGreen and fUnreadBlue (written
                                    // only)
u8  gFEGolferEnabled = 1;           // never cleared; 0 would stop animating and drawing the golfer
s32 gFELastDrawnGolfer = -1;        // } the golfer and profile slot last drawn (FE_RenderGolfer); -1 after
s32 gFELastDrawnSlot = -1;          // } a load, so he is given his ball and textures again
f32 lbl_80281348 = 0.918f;          // the share of the 448-line frame FE_RenderGolfer sets for screen kind 3

TCharacter* gFEGolferChars[CRAP_NUM_GOLFERS];   // per golfer slot: its starting character (NULL)
TGD_LightingData* gFEGolferLights;  // the golfer's lights ('LITE' stream object, FE_lite_vStreamCallback)
CrAPState* gpCrAPState;             // the menu golfer's state (allocated by FE_CharMgrInit)

static void FE_StreamInitStateMgr(void);
static void FE_StreamStopForClose(void);
static void FE_StreamPopState(void);
static void FE_BeginRenderGolferPhase1(void);
static void FE_ClearGolferFrame(void);
static void FE_DrawGolferTexture(void);
static void FE_DrawGolferAlphaMask(void);
static void FE_CopyGolferToTexture(void);
static void FE_RenderGolfer(u8 bFull);
static void FE_SetupCharState(void);
static void FE_CharPositionOverwrite(void);
static void FE_RotateCrAPModel(f32 fTurn);
static void FE_lite_vStreamCallback(TStreamData* pObject);
static u8   FE_IsGolferInOtherSlot(int nGolfer, CrAPGolfer* pGolfer);
static void FE_vLoadNextCrAPAnim(u8 bNoBlend);
static TSkeletonAnimation* FE_CrapGetIdleAnim(void);
static void FE_ZoomCrAPModel(u8 bZoom);
static void FE_CRAPSetHandednessForScreen(u8 bLefty);
static void FE_OpenGolferStream(void);
static void FE_CloseGolferStream(void);
static void FE_Vec4Sub(f32* pA, f32* pB, f32* pOut);
static void FE_CharMgrInit(void);

// Allocate and set up the menu golfer's state (gpCrAPState): every golfer slot empty and given the
// next golfer of gFEGolferCycle (a random row), slot 0 shown and loading first; then the loader's
// state machine starts in its idle state.
static void FE_CharMgrInit(void) {
    int i;
    int nPrev;
    int nNext;

    gpCrAPState = Circular_MemAllocFunc(sizeof(CrAPState), MEMTYPE_LOW, 0, "FEgolferanim.c", 337);
    gpCrAPState->nScreenKind = 0;
    gpCrAPState->nCamIdleState = 0;
    gpCrAPState->nClub = 0;
    gpCrAPState->nTempClub = -1;
    gpCrAPState->nIdleCount = 0;
    gpCrAPState->szCurAnim[0] = '\0';
    gpCrAPState->bPinnedToSpot = 1;
    gpCrAPState->bHidden = 0;
    gpCrAPState->bCycleGolfers = 1;
    gpCrAPState->bDrawDisabled = 0;
    gpCrAPState->bUnread2 = 0;
    gpCrAPState->bUnread1 = 1;
    gpCrAPState->bNextClipStarted = 0;
    gpCrAPState->bDimmed = 0;
    gpCrAPState->fAlpha = 0.5f;
    gpCrAPState->nUnreadLoadingSlot = 0;
    gpCrAPState->bRefreshGolfer = 0;
    gpCrAPState->bClearCache = 0;
    gpCrAPState->nStreamingGolferId = -1;
    gpCrAPState->nCycleColumn = 0;
    gpCrAPState->nCycleRow = Misc_RandFunc(RANDOM_GAME) & 3;
    gpCrAPState->fFacing = 0.0f;
    gpCrAPState->fTargetFacing = 0.0f;
    gpCrAPState->bUnread3 = 0;
    gpCrAPState->bFreeAllBeforeLoad = 0;
    gpCrAPState->bClubStatesAllowed = 1;
    gpCrAPState->bTexSwapDue = 0;
    gpCrAPState->bZoom = 0;
    gpCrAPState->aGolfer[0].nGolferId = -1;
    for (i = 0; i < CRAP_NUM_GOLFERS; i++) {
        nPrev = i - 1;
        if (nPrev < 0) {
            nPrev = CRAP_NUM_GOLFERS - 1;
        }
        nNext = i + 1;
        if (nNext > CRAP_NUM_GOLFERS - 1) {
            nNext = 0;
        }
        gFEGolferChars[i] = NULL;
        gpCrAPState->aGolfer[i].pChar = gFEGolferChars[i];
        gpCrAPState->aGolfer[i].nIndex = i;
        gpCrAPState->aGolfer[i].nStreamedId = -1;
        gpCrAPState->aGolfer[i].nSetupKind = -1;
        gpCrAPState->aGolfer[i].bFree = 0;
        gpCrAPState->aGolfer[i].pPrev = &gpCrAPState->aGolfer[nPrev];
        gpCrAPState->aGolfer[i].pNext = &gpCrAPState->aGolfer[nNext];
        gpCrAPState->aGolfer[i].bLoaded = 0;
        gpCrAPState->aGolfer[i].nGolferId = gFEGolferCycle[gpCrAPState->nCycleRow][gpCrAPState->nCycleColumn];
        gpCrAPState->nCycleColumn++;
        if (gpCrAPState->nCycleColumn >= 5) {
            gpCrAPState->nCycleColumn = 0;
            gpCrAPState->nCycleRow++;
            if (gpCrAPState->nCycleRow >= 4) {
                gpCrAPState->nCycleRow = 0;
            }
        }
    }
    gpCrAPState->pShown = &gpCrAPState->aGolfer[0];
    gPlayers[0].pCharacterAnim = gpCrAPState->pShown->pChar;
    gpCrAPState->pLoadingGolfer = &gpCrAPState->aGolfer[0];
    gpCrAPState->nUnreadLoads = 0;
    FE_StreamInitStateMgr();
    gpCrAPState->nTexSwapState = 0;
}

// Stop the loader (FE_StreamStopForClose), free every golfer slot's character, and free the state.
void FE_CharMgrClose(void) {
    FE_StreamStopForClose();
    FE_vExecuteClearGolferCache();
    FE_vFreeUnusedCharacters();
    Circular_MemFreeFunc(gpCrAPState);
    gpCrAPState = NULL;
}

// Show golfer nGolfer (the menus' message GM_vCharStream): the loader is interrupted and sent back to
// idle; if the shown slot's pNext or pPrev holds him, that becomes the shown slot, else the shown slot
// gets his id to load. The created golfers' models (as nGolfer, nOtherA or nOtherB) set
// bFreeAllBeforeLoad: every slot's character is freed before the next load (FE_StreamManageCRaPMemory).
// On screen kind 3 his animation starts again (FE_vLoadNextCrAPAnim).
void FE_setupStreaming(int nGolfer, int nOtherA, int nOtherB) {
    FE_StreamInterruptState();
    FE_StreamSetNextState(1);
    if (nGolfer == CREATED_GOLFER_MODEL_MALE || nGolfer == CREATED_GOLFER_MODEL_FEMALE) {
        nOtherA = -1;
        nOtherB = -1;
        gpCrAPState->bFreeAllBeforeLoad = 1;
    }
    if (nOtherB == CREATED_GOLFER_MODEL_MALE || nOtherB == CREATED_GOLFER_MODEL_FEMALE) {
        gpCrAPState->bFreeAllBeforeLoad = 1;
    }
    if (nOtherA == CREATED_GOLFER_MODEL_MALE || nOtherA == CREATED_GOLFER_MODEL_FEMALE) {
        gpCrAPState->bFreeAllBeforeLoad = 1;
    }
    if (gpCrAPState->pShown->nGolferId != nGolfer) {
        if (gpCrAPState->pShown->pNext->nGolferId == nGolfer) {
            gpCrAPState->pShown = gpCrAPState->pShown->pNext;
            gPlayers[0].pCharacterAnim = gpCrAPState->pShown->pChar;
        } else if (gpCrAPState->pShown->pPrev->nGolferId == nGolfer) {
            gpCrAPState->pShown = gpCrAPState->pShown->pPrev;
            gPlayers[0].pCharacterAnim = gpCrAPState->pShown->pChar;
        } else {
            gpCrAPState->pShown->nGolferId = nGolfer;
            gpCrAPState->pShown->bLoaded = 0;
            gpCrAPState->pShown->nSetupKind = -1;
        }
    }
    gpCrAPState->bRefreshGolfer = 1;
    FE_vFreeUnusedCharacters();
    if (gpCrAPState->nScreenKind == 3) {
        FE_vLoadNextCrAPAnim(0);
    }
}

// Before a created golfer's model loads (bFreeAllBeforeLoad): flag every slot that still holds a
// character to be freed (bFree) and return 0 until none does, then clear bFreeAllBeforeLoad. Returns 1
// when loading may go on.
static u8 FE_StreamManageCRaPMemory(void) {
    u8 bAllFree;
    int i;

    if (gpCrAPState->bFreeAllBeforeLoad) {
        bAllFree = 1;
        for (i = 0; i < CRAP_NUM_GOLFERS; i++) {
            if (gpCrAPState->aGolfer[i].pChar != NULL) {
                gpCrAPState->aGolfer[i].bFree = 1;
                bAllFree = 0;
            }
        }
        if (bAllFree) {
            gpCrAPState->bFreeAllBeforeLoad = 0;
            return 1;
        }
        return 0;
    }
    return 1;
}

static void FE_StreamFunc_IdleInit(void) {
}

static void FE_StreamFunc_IdleClose(void) {
}

// The idle state's update: pick the next golfer to load, the shown one first, then its pNext and
// pPrev, skipping one already loaded (bLoaded) or with no id. The pick becomes pLoadingGolfer
// (nUnreadLoadingSlot says which); a slot that still holds a character is flagged to be freed first
// (bFree), and once the memory is free (FE_StreamManageCRaPMemory) the state finishes, on to the skin
// state. A golfer another slot already has is not loaded again (for the shown one,
// FE_vClearGolferCache stops the loader). Nothing happens while the loader is being stopped
// (bClearCache) or slot 0 waits to be freed; an interrupt finishes the state at once.
static void FE_StreamFunc_IdleUpdate(void) {
    CrAPGolfer* pGolfer;

    if (gFEStreamStateMgr.bAbort) {
        FE_StreamPopState();
        return;
    }
    if (gpCrAPState->bClearCache == 1) return;
    if (gpCrAPState->aGolfer[0].bFree == 1) return;
    pGolfer = gpCrAPState->pShown;
    if (pGolfer->bLoaded == 0 && pGolfer->nGolferId != -1) {
        if (FE_IsGolferInOtherSlot(pGolfer->nGolferId, pGolfer)) {
            FE_vClearGolferCache();
            return;
        }
        gpCrAPState->pLoadingGolfer = gpCrAPState->pShown;
        gpCrAPState->nUnreadLoadingSlot = 0;
        if (gpCrAPState->pLoadingGolfer->pChar != NULL) {
            gpCrAPState->pLoadingGolfer->bFree = 1;
            return;
        }
        if (FE_StreamManageCRaPMemory()) {
            FE_StreamPopState();
        }
    } else if (pGolfer->pNext->bLoaded == 0 && pGolfer->pNext->nGolferId != -1) {
        if (FE_IsGolferInOtherSlot(pGolfer->pNext->nGolferId, pGolfer->pNext)) return;
        gpCrAPState->pLoadingGolfer = gpCrAPState->pShown->pNext;
        gpCrAPState->nUnreadLoadingSlot = 1;
        if (gpCrAPState->pLoadingGolfer->pChar != NULL) {
            gpCrAPState->pLoadingGolfer->bFree = 1;
            return;
        }
        if (FE_StreamManageCRaPMemory()) {
            FE_StreamPopState();
        }
    } else if (pGolfer->pPrev->bLoaded == 0 && pGolfer->pPrev->nGolferId != -1) {
        if (FE_IsGolferInOtherSlot(pGolfer->pPrev->nGolferId, pGolfer->pPrev)) return;
        gpCrAPState->pLoadingGolfer = gpCrAPState->pShown->pPrev;
        gpCrAPState->nUnreadLoadingSlot = 2;
        if (gpCrAPState->pLoadingGolfer->pChar != NULL) {
            gpCrAPState->pLoadingGolfer->bFree = 1;
            return;
        }
        if (FE_StreamManageCRaPMemory()) {
            FE_StreamPopState();
        }
    }
}

static void FE_StreamFunc_IdleInterrupt(void) {
}

// The skin state's start: open the stream of the front-end character file of the golfer being
// loaded (pLoadingGolfer; StreamManagerFEChar_SetupFileStream, FE_OpenGolferStream) and note his id as
// streamed (nStreamedId, nStreamingGolferId); nUnreadLoads counts the loads.
static void FE_StreamFunc_SkinInit(void) {
    StreamManagerFEChar_SetupFileStream(gpCrAPState->pLoadingGolfer->nGolferId,
                                        gpCrAPState->pLoadingGolfer->nIndex);
    FE_OpenGolferStream();
    gpCrAPState->pLoadingGolfer->nStreamedId = gpCrAPState->pLoadingGolfer->nGolferId;
    gpCrAPState->nStreamingGolferId = gpCrAPState->pLoadingGolfer->nGolferId;
    gpCrAPState->nUnreadLoads++;
}

// Close the golfer's stream (FE_CloseGolferStream).
static void FE_StreamFunc_SkinClose(void) {
    FE_CloseGolferStream();
}

// Run the stream until it has nothing left to do, then finish the state; after an interrupt the
// golfer is marked not loaded (bLoaded).
static void FE_StreamFunc_SkinUpdate(void) {
    if (!Stream_Progress()) {
        if (gFEStreamStateMgr.bAbort) {
            gpCrAPState->pLoadingGolfer->bLoaded = 0;
        }
        FE_StreamPopState();
    }
}

static void FE_StreamFunc_SkinInterrupt(void) {
    Stream_StopLoading();
}

// The texture state's start, for the golfer just streamed in (pLoadingGolfer): profiles set up, his clubs and
// clothes set for the current profile's slot (the created golfers' models first get
// FE_CrAP_EquipDefaults's parts), his dynamic textures emptied and a texture load requested (the front
// end's load callbacks).
static void FE_StreamFunc_TexturesInit(void) {
    int nGolfer;

    Session_SetCharacterStyle();
    SkinPart_SetChangeAllCopies(1);
    nGolfer = gpCrAPState->pLoadingGolfer->pChar->nGolferId;
    if (nGolfer == CREATED_GOLFER_MODEL_MALE || nGolfer == CREATED_GOLFER_MODEL_FEMALE) {
        FE_CrAP_EquipDefaults();
    }
    Character_SetClubsAndClothes(gpCrAPState->pLoadingGolfer->pChar, gpFEProfile->nSlot);
    SkinPart_SetChangeAllCopies(0);
    DynTex_Reset(
            gpCrAPState->pLoadingGolfer->pChar->apDynTex[gpCrAPState->pLoadingGolfer->pChar->nCurDynTex]);
    Character_AddTextureLoadRequest(gpCrAPState->pLoadingGolfer->pChar, Character_BeginLoadTexturesCallbackFE,
                                    Character_EndLoadTexturesCallbackFE);
}

static void FE_StreamFunc_TexturesClose(void) {
}

// Wait for the texture load (DynTex_ProgressAsyncLoading); then the golfer is loaded (bLoaded, and
// the display draws him afresh: gFELastDrawnGolfer and gFELastDrawnSlot reset), or after an
// interrupt not, and the state finishes.
static void FE_StreamFunc_TexturesUpdate(void) {
    if (!DynTex_ProgressAsyncLoading()) {
        if (gFEStreamStateMgr.bAbort) {
            gpCrAPState->pLoadingGolfer->bLoaded = 0;
        } else {
            gpCrAPState->pLoadingGolfer->bLoaded = 1;
            gFELastDrawnSlot = -1;
            gFELastDrawnGolfer = -1;
            gpCrAPState->pLoadingGolfer->nSetupKind = -1;
        }
        gpCrAPState->nStreamingGolferId = -1;
        FE_StreamPopState();
    }
}

// Drop the texture load requests.
static void FE_StreamFunc_TexturesInterrupt(void) {
    DynTex_RemoveAllLoadRequests();
}

// The texture-swap state's start, for the golfer shown (pShown): his clubs and clothes set for the
// current profile's slot and his textures loaded again with the front end's swap callbacks (into
// his other texture set, then switched).
static void FE_StreamFunc_SwapTexturesInit(void) {
    Character_SetClubsAndClothes(gpCrAPState->pShown->pChar, gpFEProfile->nSlot);
    Character_AddTextureLoadRequest(gpCrAPState->pShown->pChar, Character_BeginSwapTexturesCallbackFE,
                                    Character_EndSwapTexturesCallbackFE);
}

// Clear the texture loader's list of textures in use (DynTex_ResetAsyncLoader).
static void FE_StreamFunc_SwapTexturesClose(void) {
    DynTex_ResetAsyncLoader();
}

// Wait for the texture load (DynTex_ProgressAsyncLoading), then finish the state; after an
// interrupt the shown golfer is marked not loaded (bLoaded).
static void FE_StreamFunc_SwapTexturesUpdate(void) {
    if (!DynTex_ProgressAsyncLoading()) {
        if (gFEStreamStateMgr.bAbort) {
            gpCrAPState->pShown->bLoaded = 0;
        }
        FE_StreamPopState();
    }
}

// Drop the texture load requests.
static void FE_StreamFunc_SwapTexturesInterrupt(void) {
    DynTex_RemoveAllLoadRequests();
}

// Interrupt the loader's running state: bAbort is set and the state's abort handler called; its
// update then finishes it early.
void FE_StreamInterruptState(void) {
    gFEStreamStateMgr.bAbort = 1;
    ((void (*)(int))gFEStreamStates[gFEStreamStateMgr.nState].pfnAbort)(0);
}

void FE_StreamSetNextState(int nNext) {
    gFEStreamStateMgr.nNext = nNext;
}

// Interrupt the loader and run it until it is back in its idle state (1).
void FE_StreamStopAllStreaming(void) {
    FE_StreamSetNextState(1);
    FE_StreamInterruptState();
    FE_StreamWaitForState(1);
}

// Start the loader's state machine in its idle state (1), not paused.
static void FE_StreamInitStateMgr(void) {
    gFEStreamStateMgr.nState = 1;
    gFEStreamStateMgr.nNext = gFEStreamStates[gFEStreamStateMgr.nState].nNext;
    gFEStreamStateMgr.bDone = 0;
    gFEStreamStateMgr.bEnter = 1;
    gFEStreamStateMgr.bAbort = 0;
    gFEStreamStateMgr.bPaused = 0;
}

// Run the golfer loader's state machine until it reaches state nState (a busy wait;
// Displ_WaitFrameEmpty, called each turn, is empty).
void FE_StreamWaitForState(int nState) {
    while (gFEStreamStateMgr.nState != nState) {
        FE_StreamUpdateState();
        Displ_WaitFrameEmpty();
    }
}

// The same as FE_StreamStopAllStreaming (interrupt the loader and wait until it is idle), in a copy
// of its own that only FE_CharMgrClose calls.
static void FE_StreamStopForClose(void) {
    FE_StreamSetNextState(1);
    FE_StreamInterruptState();
    FE_StreamWaitForState(1);
}

// Mark the loader's running state finished: FE_StreamUpdateState leaves it for the next one.
static void FE_StreamPopState(void) {
    gFEStreamStateMgr.bDone = 1;
}

// Run the golfer loader's state machine once (each front-end frame, gomainloop): enter the running
// state, update it, and when it is finished (FE_StreamPopState) leave it for the next one. Nothing
// runs while it is paused or in state 0.
void FE_StreamUpdateState(void) {
    if (gFEStreamStateMgr.bPaused == 0 && gFEStreamStateMgr.nState != 0) {
        if (gFEStreamStateMgr.bEnter) {
            ((void (*)(int))gFEStreamStates[gFEStreamStateMgr.nState].pfnEnter)(0);
            gFEStreamStateMgr.bEnter = 0;
        }
        ((void (*)(int))gFEStreamStates[gFEStreamStateMgr.nState].pfnUpdate)(0);
        if (gFEStreamStateMgr.bDone) {
            ((void (*)(int))gFEStreamStates[gFEStreamStateMgr.nState].pfnExit)(0);
            gFEStreamStateMgr.nState = gFEStreamStateMgr.nNext;
            gFEStreamStateMgr.nNext = gFEStreamStates[gFEStreamStateMgr.nState].nNext;
            gFEStreamStateMgr.bDone = 0;
            gFEStreamStateMgr.bEnter = 1;
            gFEStreamStateMgr.bAbort = 0;
        }
    }
}

// Pause the golfer loader (or let it run on); returns the old setting. SwapDisc.c pauses it.
u8 FE_PauseFECharStreaming(u8 bPaused) {
    u8 bOld = gFEStreamStateMgr.bPaused;

    gFEStreamStateMgr.bPaused = bPaused;
    return bOld;
}

// The loader's running state: 1 idle, 2 skin (streaming), 3 textures, 4 texture swap (0: stopped).
int FE_StreamGetCurrentState(void) {
    return gFEStreamStateMgr.nState;
}

// Each front-end frame, after FE_vUpdateGolferAll: update the current view and take its camera into
// the golfer display: an identity matrix in mModel, the camera's position and look point (View
// vOrigin, vLookPoint) in vUnreadCamPos and vUnreadCamLook, and the screen kind's (nScreenKind) pair
// of vectors (lbl_80189A40, 60, 80) in vUnreadScreenVector1 and vUnreadScreenVector2.
void FE_SetupCamera(void) {
    View* pView;

    pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());
    ViewController_Update(ViewController_GetCurrentViewControllerID());
    LLMath_IdentifyMat(gpCrAPState->mModel);
    LLMath_CopyVec(pView->vOrigin, gpCrAPState->vUnreadCamPos);
    LLMath_CopyVec(pView->vLookPoint, gpCrAPState->vUnreadCamLook);
    switch (gpCrAPState->nScreenKind) {
    case 0:
        LLMath_CopyVec(lbl_80189A40[0], gpCrAPState->vUnreadScreenVector1);
        LLMath_CopyVec(lbl_80189A40[1], gpCrAPState->vUnreadScreenVector2);
        break;
    case 1:
    case 3:
    case 4:
        LLMath_CopyVec(lbl_80189A60[0], gpCrAPState->vUnreadScreenVector1);
        LLMath_CopyVec(lbl_80189A60[1], gpCrAPState->vUnreadScreenVector2);
        break;
    case 2:
        LLMath_CopyVec(lbl_80189A80[0], gpCrAPState->vUnreadScreenVector1);
        LLMath_CopyVec(lbl_80189A80[1], gpCrAPState->vUnreadScreenVector2);
        break;
    }
}

// Each front-end frame, before FE_SetupCamera and the render passes: fade the golfer display (fAlpha,
// 0..0.5) in and out with his animation; on screen kind 3 (create-a-player) run its queued animation
// (nQueuedState), and let the pad turn him (FE_RotateCrAPModel) and zoom (FE_ZoomCrAPModel); set him
// up again for a new screen kind (FE_SetupCharState) and place him (gFEGolferPos; in the club close-up
// raised by his club's offset); turn to the next golfer when his animation ends (bCycleGolfers); give
// a golfer shown afresh his ball logo and textures; then animate, pose and light him.
void FE_vUpdateGolferAll(void) {
    f32 vSaved[4];
    LightParams params;
    LightParams* pLight;
    View* pView;
    TCharacter* pChar;
    f32 fEnd;
    f32 fTime;
    f32 f180;
    f32 fStart;
    f32 fBlend;
    f32 fHalf;
    f32 fLeft;
    f32 fFade;
    int i;

    fBlend = 1.0f;
    pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());
    UI_FreeMenuPictures();
    SKN_BeginFrame();
    for (i = 0; i < CRAP_NUM_GOLFERS; i++) {
        if (gpCrAPState->aGolfer[i].bFree || gpCrAPState->bClearCache) {
            gpCrAPState->aGolfer[i].bLoaded = 0;
        }
    }
    if (gpCrAPState->bClearCache || (gpCrAPState->pShown != NULL && gpCrAPState->pShown->bFree)) {
        gpCrAPState->pShown->bLoaded = 0;
    }
    if (gpCrAPState->pShown->pChar != NULL) {
        fEnd = gpCrAPState->pShown->pChar->anim.fEnd;
        fTime = gpCrAPState->pShown->pChar->anim.fTime;
        f180 = gpCrAPState->pShown->pChar->anim.fStart;
    }
    if (gpCrAPState->nScreenKind == 0) {
        fFade = 1.0f;
        if (gpCrAPState->pShown->pChar != NULL) {
            fStart = fEnd - 1.0f;
        }
        if (fTime >= fStart) {
            gpCrAPState->fAlpha = 0.5f * ((fEnd - fTime) / fFade);
            if (gpCrAPState->fAlpha < 0.0f) {
                gpCrAPState->fAlpha = 0.0f;
            }
        } else {
            gpCrAPState->fAlpha = 0.5f * fTime / fFade;
            if (gpCrAPState->fAlpha > 0.5f) {
                gpCrAPState->fAlpha = 0.5f;
            }
        }
    } else if (gpCrAPState->nScreenKind == 3 && gpCrAPState->pShown->pChar != NULL) {
        if (gpCrAPState->bPadLocked == 1 && gpCrAPState->nIdleCount != -1
            && (gpCrAPState->nQueuedState == gpCrAPState->nUnlockState || gpCrAPState->nQueuedState == 4)) {
            gpCrAPState->bPadLocked = 0;
        }
        if (gpCrAPState->nQueuedState == 0) {
            if (fEnd - fTime < 0.6f) {
                gpCrAPState->nQueuedState = 1;
            }
        } else if (gpCrAPState->nQueuedState == 1 && gpCrAPState->szQueuedAnim[0] != '\0') {
            gpCrAPState->fAlpha = 0.5f * gpCrAPState->fFadeOutTime / 0.5f;
            gpCrAPState->fFadeOutTime -= FRAME_TIME;
            if (gpCrAPState->fFadeOutTime < 0.0f) {
                if ((gpCrAPState->nRenderState == CRAP_RENDER_BALL
                     && gpCrAPState->nTempRenderState != CRAP_RENDER_CLUBS)
                    || gpCrAPState->nTempRenderState == CRAP_RENDER_BALL) {
                    if (DynObj_GetGolfBallLogoIndex(gpCrAPState->szQueuedBall) >= 0) {
                        FEObj_UploadBallLogoTexture(gpCrAPState->szQueuedBall);
                    } else {
                        FEObj_UploadBallLogoTexture(NULL);
                    }
                    FE_SetCrapRotation(0, 0.0f);
                    FE_ResetCrAPZoom();
                    gpCrAPState->nQueuedState = 2;
                    FE_vTriggerCrAPAnimAndCamera(gpCrAPState->szQueuedAnim, gpCrAPState->szQueuedShot, 0);
                    if (gpCrAPState->bTempRenderState) {
                        gpCrAPState->nRenderState = gpCrAPState->nTempRenderState;
                        GolfCamera_SwitchCrAPCamera(pView, NULL, 4, 0, 0, 0);
                    }
                } else if (gpCrAPState->nTexSwapState == 2 || gpCrAPState->bDelayTexSwap == 0) {
                    if (gpCrAPState->fTexSwapDelay <= 0.0f) {
                        Character_ExecuteTextureSwapFE(gpCrAPState->pShown->pChar);
                        gpCrAPState->bNewTextures = 0;
                    }
                    FE_SetCrapRotation(0, 0.0f);
                    FE_ResetCrAPZoom();
                    gpCrAPState->nQueuedState = 2;
                    FE_vTriggerCrAPAnimAndCamera(gpCrAPState->szQueuedAnim, gpCrAPState->szQueuedShot, 0);
                    if (gpCrAPState->bTempRenderState) {
                        gpCrAPState->nRenderState = gpCrAPState->nTempRenderState;
                        if (gpCrAPState->nRenderState == CRAP_RENDER_CLUBS) {
                            GolfCamera_SwitchCrAPCamera(pView, NULL, 3, 0, 0, 0);
                        } else if (gpCrAPState->nRenderState == CRAP_RENDER_BALL) {
                            GolfCamera_SwitchCrAPCamera(pView, NULL, 4, 0, 0, 0);
                        }
                    }
                    if (gpCrAPState->nTempClub >= 0) {
                        Character_SelectClub(gpCrAPState->pShown->pChar, gpCrAPState->nTempClub);
                    }
                }
            }
        } else if (gpCrAPState->nQueuedState == 2) {
            if (gpCrAPState->nTexSwapState == 2
                && (gpCrAPState->bDelayTexSwap == 0 || fTime > gpCrAPState->fTexSwapDelay)) {
                gpCrAPState->fTexSwapDelay = 0.0f;
                Character_ExecuteTextureSwapFE(gpCrAPState->pShown->pChar);
                gpCrAPState->bNewTextures = 0;
            }
            if (fTime >= fEnd - 0.5f) {
                fLeft = fEnd - fTime;
                gpCrAPState->fAlpha = 0.5f * (fLeft / 0.5f);
                if (gpCrAPState->fAlpha <= 0.01f || fLeft < FRAME_TIME) {
                    gpCrAPState->fAlpha = 0.0f;
                    gpCrAPState->nQueuedState = 3;
                    if (gpCrAPState->bTempRenderState) {
                        gpCrAPState->nRenderState = CRAP_RENDER_GOLFER;
                        gpCrAPState->bTempRenderState = 0;
                    }
                    if (gpCrAPState->nTempClub >= 0) {
                        Character_SelectClub(gpCrAPState->pShown->pChar, gpCrAPState->nClub);
                        gpCrAPState->nTempClub = -1;
                    }
                    FE_vLoadNextCrAPAnim(0);
                }
                if (gpCrAPState->bFadeAtEnd == 0) {
                    gpCrAPState->fAlpha = 0.5f;
                }
            } else {
                gpCrAPState->fAlpha = 0.5f * fTime / 0.5f;
                if (gpCrAPState->fAlpha >= 0.5f) {
                    gpCrAPState->fAlpha = 0.5f;
                }
            }
        } else if (gpCrAPState->nQueuedState == 3) {
            if (gpCrAPState->nTexSwapState == 2) {
                Character_ExecuteTextureSwapFE(gpCrAPState->pShown->pChar);
                gpCrAPState->bNewTextures = 0;
            }
            gpCrAPState->fAlpha = 0.5f * fTime / 0.5f;
            if (gpCrAPState->fAlpha >= 0.5f) {
                gpCrAPState->nQueuedState = 4;
                gpCrAPState->fAlpha = 0.5f;
            }
            if (gpCrAPState->bFadeAtEnd == 0) {
                gpCrAPState->fAlpha = 0.5f;
            }
        } else {
            if (gpCrAPState->nTexSwapState == 2) {
                Character_ExecuteTextureSwapFE(gpCrAPState->pShown->pChar);
                gpCrAPState->bNewTextures = 0;
            }
            gpCrAPState->fAlpha = 0.5f;
        }
    } else {
        gpCrAPState->fAlpha = 0.5f;
    }
    gpCrAPState->fAlpha = (gpCrAPState->fAlpha < 0.0f) ? 0.0f
                       : (gpCrAPState->fAlpha > 0.5f) ? 0.5f : gpCrAPState->fAlpha;
    if (gpCrAPState->bDimmed) {
        if (gpCrAPState->fAlpha > gFEDimAlphaMax) {
            gpCrAPState->fAlpha = gFEDimAlphaMax;
        }
        gpCrAPState->fUnreadRed = lbl_80281338;
        gpCrAPState->fUnreadGreen = lbl_80281338;
        gpCrAPState->fUnreadBlue = lbl_80281338;
    } else {
        gpCrAPState->fUnreadRed = 0.5f;
        gpCrAPState->fUnreadGreen = 0.5f;
        gpCrAPState->fUnreadBlue = 0.5f;
    }
    if (fEnd - f180 < 0.5f) {
        fBlend = (fEnd - f180) / 2.0f;
    }
    fLeft = fEnd - fTime;
    fHalf = fBlend / 2.0f;
    if (fLeft > fHalf) {
        gpCrAPState->bNextClipStarted = 0;
    }
    if (gpCrAPState->pShown->pChar != NULL
        && (gpCrAPState->nScreenKind == 2 || gpCrAPState->nScreenKind == 1 || gpCrAPState->nScreenKind == 4)
        && fLeft < fHalf && gpCrAPState->bNextClipStarted == 0
        && gpCrAPState->pShown->pChar->nClubClass == CLUBCLASS_IRON_3) {
        gpCrAPState->bNextClipStarted = 1;
        Character_PlayClip(gpCrAPState->pShown->pChar, gpCrAPState->pShown->pChar->pCurClip, 0, 0.5f);
    } else if (gpCrAPState->pShown->pChar != NULL && gpCrAPState->nScreenKind == 3 && fLeft < fHalf
               && gpCrAPState->bNextClipStarted == 0 && gpCrAPState->nQueuedState == 4
                       && gpCrAPState->nRenderState == CRAP_RENDER_GOLFER) {
        gpCrAPState->bNextClipStarted = 1;
        FE_vLoadNextCrAPAnim(1);
    }
    // Screen kind 3: the pad turns the golfer (the INPUT_GOLFER_TURN_ buttons) and
    // INPUT_GOLFER_ZOOM does FE_ZoomCrAPModel.
    if (gpCrAPState->pShown->pChar != NULL && gpCrAPState->nScreenKind == 3) {
        if (gpCrAPState->bPadLocked == 0) {
            if (Input_AnyPadPressed(Input_uiMap(INPUT_GOLFER_TURN_PLUS, 0))
                || Input_AnyPadPressed(Input_uiMap(INPUT_GOLFER_TURN_PLUS, 1))) {
                FE_RotateCrAPModel(0.05f);
            } else if (Input_AnyPadPressed(Input_uiMap(INPUT_GOLFER_TURN_MINUS, 0))
                       || Input_AnyPadPressed(Input_uiMap(INPUT_GOLFER_TURN_MINUS, 1))) {
                FE_RotateCrAPModel(-0.05f);
            } else {
                FE_RotateCrAPModel(0.0f);
            }
        } else {
            FE_RotateCrAPModel(0.0f);
        }
        if (gpCrAPState->bPadLocked == 0 && gpCrAPState->nRenderState == CRAP_RENDER_GOLFER
            && (Input_AnyPadPressed(Input_uiMap(INPUT_GOLFER_ZOOM, 0))
                || Input_AnyPadPressed(Input_uiMap(INPUT_GOLFER_ZOOM, 1)))) {
            FE_ZoomCrAPModel(1);
        } else {
            FE_ZoomCrAPModel(0);
        }
    }
    if (gpCrAPState->pShown->bLoaded && gpCrAPState->bHidden == 0) {
        if (gpCrAPState->pShown->nSetupKind != gpCrAPState->nScreenKind) {
            FE_SetupCharState();
        }
        if (gpCrAPState->nRenderState == CRAP_RENDER_CLUBS) {
            // Raise him by his club class's amount while he is placed, then put the spot back.
            LLMath_CopyVec(gFEGolferPos, vSaved);
            if (gpCrAPState->pShown->pChar->nClubClass == CLUBCLASS_IRON_3) {
                gFEGolferPos[1] += 0.13166f;
            } else if (gpCrAPState->pShown->pChar->nClubClass == CLUBCLASS_IRON_7) {
                gFEGolferPos[1] += 0.19583f;
            } else if (gpCrAPState->pShown->pChar->nClubClass == CLUBCLASS_WEDGE) {
                gFEGolferPos[1] += 0.21944f;
            } else if (gpCrAPState->pShown->pChar->nClubClass == CLUBCLASS_PUTTER) {
                gFEGolferPos[1] += 0.23167f;
            }
            Character_SetPosition(gpCrAPState->pShown->pChar, gFEGolferPos, 1);
            LLMath_CopyVec(vSaved, gFEGolferPos);
        } else {
            Character_SetPosition(gpCrAPState->pShown->pChar, gFEGolferPos, 1);
        }
    }
    // His animation has ended: show the next golfer of the ring and pick the one after it from
    // gFEGolferCycle.
    if (gpCrAPState->bCycleGolfers && fLeft < FRAME_TIME) {
        if (gpCrAPState->pShown->pNext->bLoaded) {
            if (gpCrAPState->pShown->nGolferId != gpCrAPState->pShown->pNext->nGolferId) {
                gpCrAPState->pShown = gpCrAPState->pShown->pNext;
                gPlayers[0].pCharacterAnim = gpCrAPState->pShown->pChar;
            } else {
                gpCrAPState->pShown = gpCrAPState->pShown->pPrev;
                gPlayers[0].pCharacterAnim = gpCrAPState->pShown->pChar;
            }
            if (gpCrAPState->nScreenKind == 0 || gpCrAPState->nScreenKind == 2) {
                gSession.nGolfer[0] = gpCrAPState->pShown->nGolferId;
            }
        } else if (FE_StreamGetCurrentState() != 1) {
            gpCrAPState->pShown = gpCrAPState->pLoadingGolfer;
            gpCrAPState->pShown->bLoaded = 0;
        }
        gpCrAPState->pShown->pNext->nGolferId
                = gFEGolferCycle[gpCrAPState->nCycleRow][gpCrAPState->nCycleColumn];
        gpCrAPState->nCycleColumn = gpCrAPState->nCycleColumn + 1;
        if (gpCrAPState->nCycleColumn >= 5) {
            gpCrAPState->nCycleColumn = 0;
            gpCrAPState->nCycleRow = gpCrAPState->nCycleRow + 1;
            if (gpCrAPState->nCycleRow >= 4) {
                gpCrAPState->nCycleRow = 0;
            }
        }
        gpCrAPState->pShown->pNext->bLoaded = 0;
    }
    if (gFEGolferEnabled == 0) {
        return;
    }
    if (gpCrAPState->pShown->pChar != NULL) {
        gpCrAPState->pShown->pChar->pfnPreBones = FE_CharPositionOverwrite;
    }
    // Another golfer or profile slot than last drawn: give him his ball and textures.
    if ((gFELastDrawnGolfer != gpCrAPState->pShown->nGolferId || gFELastDrawnSlot != gpFEProfile->nSlot
         || gpCrAPState->bRefreshGolfer)
        && gpCrAPState->pShown->bLoaded && gpCrAPState->bHidden == 0) {
        pChar = gpCrAPState->pShown->pChar;
        if (gpCrAPState->nScreenKind == 0) {
            gSession.nGolfer[0] = gpCrAPState->pShown->nGolferId;
        }
        DL_vWaitForEndOfDrawing();
        if (gpCrAPState->pShown->nGolferId == CREATED_GOLFER_MODEL_MALE
            || gpCrAPState->pShown->nGolferId == CREATED_GOLFER_MODEL_FEMALE) {
            if (FE_GetCurrentProfile()->nGolferBallLogo >= 0) {
                FEObj_UploadBallLogoTexture(
                        DynObj_GetGolfBallLogoTextureName(FE_GetCurrentProfile()->nGolferBallLogo));
            } else {
                FEObj_UploadBallLogoTexture(NULL);
            }
        } else {
            FEObj_UploadBallLogoTexture(
                    DynObj_GetGolfBallLogoTextureName(
                            gGolferTable[gpCrAPState->pShown->nGolferId].ballID));
        }
        gpCrAPState->bRefreshGolfer = 0;
        Character_ExecuteTextureSwapFE(pChar);
        for (i = 0; i < pChar->nSkins; i++) {
            SkinPart_SetupMaterials(pChar->apSkins[i], pChar->apDynTex[pChar->nCurDynTex]);
        }
        DynTex_OnMaterialsSetUp(pChar->apDynTex[pChar->nCurDynTex]);
    }
    if (gpCrAPState->pShown->bLoaded && gpCrAPState->bHidden == 0) {
        CharacterRender_StartNewFrame();
        Character_UpdateAnimation(gpCrAPState->pShown->pChar, 1, 1.0f / 60.0f);
        if (gpCrAPState->pShown->pChar->bPosed == 0) {
            SKN_PoseCharacter(gpCrAPState->pShown->pChar, 0);
        }
        LF_vSetCurrentLightFogEnvironment(LF_ENV_CHARACTERS);
        if (gpCrAPState->pShown->pChar->pCourseLights != NULL) {
            // Screen kind 1 with bDimmed set lights him with all-zero settings; otherwise with his
            // own, which sit in pCourseLights's entry 21.
            pLight = &gpCrAPState->pShown->pChar->pCourseLights[21];
            if (gpCrAPState->nScreenKind == 1 && gpCrAPState->bDimmed) {
                Mem_set(&params, 0, sizeof(params));
                LF_vSetLightModifiers(&params);
            } else {
                LF_vSetLightModifiers(pLight);
            }
        }
        LF_vApplyLightingEnvironment();
    }
    LF_UseCurrentFogSettings();
}

// The golfer's first render pass, before the menu is drawn, when he is shown (bLoaded, not hidden
// by bHidden) and drawn off screen (gFEOffscreenBufferRender): clear the frame
// (FE_ClearGolferFrame), draw him and the ball he holds, set the frame's alpha
// (FE_DrawGolferAlphaMask), copy him into the screen-copy texture (FE_CopyGolferToTexture) and
// clear the frame again. bUnreadDrawnOffscreen notes that this pass drew him.
void FE_vRenderGolferAllPhase1(void) {
    if (gpCrAPState->pShown->bLoaded && gpCrAPState->bHidden == 0 && gpCrAPState->bDrawDisabled == 0
        && gFEOffscreenBufferRender != 0) {
        gpCrAPState->bUnreadDrawnOffscreen = 1;
        FE_BeginRenderGolferPhase1();
        FE_ClearGolferFrame();
        FE_RenderGolfer(0);
        FEObj_ObjectRender(0);
        FE_DrawGolferAlphaMask();
        FE_CopyGolferToTexture();
        FE_ClearGolferFrame();
    }
}

// The golfer's second render pass, after the menu is drawn: lay his copy from
// FE_vRenderGolferAllPhase1 over the menu (FE_DrawGolferTexture) or, when he is not drawn off
// screen (gFEOffscreenBufferRender), draw him and his ball straight into the frame.
void FE_vRenderGolferAllPhase2(void) {
    if (gpCrAPState->pShown->bLoaded && gpCrAPState->bHidden == 0 && gpCrAPState->bDrawDisabled == 0) {
        if (gFEOffscreenBufferRender != 0) {
            FE_DrawGolferTexture();
            return;
        }
        gpCrAPState->bUnreadDrawnOffscreen = 0;
        FE_RenderGolfer(0);
        FEObj_ObjectRender(0);
    }
}

// Empty: FE_vRenderGolferAllPhase1 calls it first when it draws the menu golfer off
// screen, before FE_ClearGolferFrame.
static void FE_BeginRenderGolferPhase1(void) {
}

// Clear the 512 x 448 frame to transparent black: a full-frame quad of (0, 0, 0, 0) with colour and
// alpha written and the depth test always passing (and writing). Then the frame is set up again the
// usual way (colour writes only, as gomainloop.c does).
static void FE_ClearGolferFrame(void) {
    f32 xy[8] = { 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    f32 colour[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    DS_vEnableZBufferUpdate(1);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_ALL, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    PR_vSetCurrentUsage(PR_USAGE_2D);
    PR_vSetCurrentColor(colour);
    RenderState_SetDrawFlags(0);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, xy, NULL, NULL, 2);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_Flush();
}

// Draw the golfer's screen copy (gFEScreenCopyTex) over the menu as a textured quad, grey with alpha
// fAlpha (the display's fade, 0..0.5).
static void FE_DrawGolferTexture(void) {
    f32 xy[8] = { 0.25f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f };
    f32 colour[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
    f32 uv[8] = { 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };

    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetConstantAlphaOn(0);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    PR_vSetCurrentUsage(PR_USAGE_2D);
    colour[3] = gpCrAPState->fAlpha;
    PR_vSetCurrentColor(colour);
    RenderView_SetViewport(0.0f, 0.0f, 1.0f, 1.0f);
    RenderState_SetTexture(&gFEScreenCopyTex);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, xy, NULL, uv, 2);
    RenderView_SetScreenSize(SCREEN_WIDTH, SCREEN_HEIGHT, 1.0f, 1.0f);
    RenderState_Flush();
}

// Set the frame's alpha before the golfer is copied to his texture (FE_vRenderGolferAllPhase1):
// with only alpha written, draw a quad of black at half alpha with the depth test off, then a
// full-frame one of (0, 0, 0, 0) tested against the depth he left (less or equal). Then the frame is
// set up again the usual way.
static void FE_DrawGolferAlphaMask(void) {
    f32 xy2[8] = { 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    f32 xy1[8] = { 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f };
    f32 colour1[4] = { 0.0f, 0.0f, 0.0f, 0.5f };
    f32 colour2[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetConstantAlphaOn(0);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_ALPHA, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    PR_vSetCurrentUsage(PR_USAGE_2D);
    PR_vSetCurrentColor(colour1);
    RenderState_SetDrawFlags(0);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, xy1, NULL, NULL, 2);
    PR_vSetCurrentColor(colour2);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, xy2, NULL, NULL, 2);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_Flush();
}

// Copy the frame buffer's golfer (from (128, 0), 384 x 448) into the screen-copy texture.
static void FE_CopyGolferToTexture(void) {
    GXPixModeSync();
    GXSetTexCopySrc(128, 0, 384, 448);
    GXSetTexCopyDst(384, 448, 6, 0);           // RGBA8, no mipmap
    GXCopyTex(GxUtil_GetScreenCopyPixels(), 0);
    GXPixModeSync();
    GXInvalidateTexAll();
}

// Draw the golfer shown (loaded, bLoaded, and not hidden, bHidden) with the display's camera (mModel):
// his body, or only his club in the club close-up (CRAP_RENDER_CLUBS); on screen kind 3 the scissor
// keeps the top lbl_80281348 of the frame. bFull: into a 384 x 528 surface instead of the 512 x 448
// frame (both passes pass 0). Then note which golfer and profile slot were drawn
// (gFELastDrawnGolfer, gFELastDrawnSlot).
static void FE_RenderGolfer(u8 bFull) {
    if (gFEGolferEnabled == 0) {
        return;
    }
    if (gpCrAPState->pShown->bLoaded && gpCrAPState->bHidden == 0) {
        LI_SetObjectLights(NULL);
        RC_vSetCurrentRenderCtxTransformationMatrix(gpCrAPState->mModel);
        RC_UpdateCurrentScreenMatrices();
        RC_vUpdateRenderCtxTransformationMatrices(RC_spGetCurrentRenderCtx());
        RenderState_SetCameraMatrices();
        RenderState_SetClipMode(GX_CLIP_DISABLE);
        DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 1);
        if (bFull) {
            RenderState_SetRenderSurface(RENDERSURFACE_OFFSCREEN, SCREENCOPY_FE_WIDTH, SCREENCOPY_FE_HEIGHT,
                                         0, DS_WRITE_ALL, RENDERSURFACE_FORMAT_32BIT);
        } else {
            RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT,
                                         gDispFrameCount & 1, DS_WRITE_ALL, RENDERSURFACE_FORMAT_32BIT);
        }
        RenderState_SetViewport(RC_spGetCurrentRenderCtx());
        RenderState_Flush();
        DS_vEnableZBufferUpdate(1);
        DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
        RenderState_Flush();
        if (gpCrAPState->nScreenKind == 3) {
            RenderState_SetScissor(0, 0, SCREEN_WIDTH, (f32)SCREEN_HEIGHT * lbl_80281348);
        }
        RenderState_Flush();
        if (gpCrAPState->nRenderState == CRAP_RENDER_GOLFER) {
            SKN_DrawCharacterParts(gpCrAPState->pShown->pChar);
        } else if (gpCrAPState->nRenderState == CRAP_RENDER_CLUBS) {
            SKN_DrawClubParts(gpCrAPState->pShown->pChar);
        }
        LI_ResetLights();
        RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                     DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
        RenderState_SetViewport(RC_spGetCurrentRenderCtx());
        RenderState_Flush();
    }
    if (gpCrAPState->pShown->bLoaded && gpCrAPState->bHidden == 0) {
        gFELastDrawnGolfer = gpCrAPState->pShown->nGolferId;
        gFELastDrawnSlot = gpFEProfile->nSlot;
    }
}

// Set the golfer shown up for the screen kind (nScreenKind; nSetupKind notes the kind he was set up
// for): facing front, and on kinds 0, 1, 2 and 4 his morph state reset, a club selected (5 or 3), his
// first clip (Character_PickClip 0) played and the club switched to the one that clip holds (its uClubBoneId
// in gClubBoneIds; 0 if none); kinds 1 and 4 take the profile's handedness
// (FE_CRAPSetHandednessForScreen). Kind 3 (create-a-player) clears its queued animation and close-up
// state and starts his idle animation (FE_vLoadNextCrAPAnim). The display then fades in from 0
// (fAlpha).
static void FE_SetupCharState(void) {
    TSkeletonAnimation* pClip;
    int i;

    gpCrAPState->pShown->nSetupKind = gpCrAPState->nScreenKind;
    gpCrAPState->nRenderState = CRAP_RENDER_GOLFER;
    gpCrAPState->bTempRenderState = 0;
    gpCrAPState->nTexSwapState = 0;
    gpCrAPState->bDelayTexSwap = 0;
    gpCrAPState->bNewTextures = 0;
    gpCrAPState->bClubStatesAllowed = 1;
    switch (gpCrAPState->nScreenKind) {
    case 0:
        gpCrAPState->fFacing = 0.0f;
        gpCrAPState->fTargetFacing = 0.0f;
        CharacterState_ResetMorphState(gpCrAPState->pShown->pChar, 1);
        CharacterState_SetMorphState(gpCrAPState->pShown->pChar, CHARMORPH_RANDOM_0);
        Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_WEDGE);
        pClip = Character_PickClip(gpCrAPState->pShown->pChar, 0, SKAEMOTION_NEUTRAL, NULL);
        Character_PlayClip(gpCrAPState->pShown->pChar, pClip, 1, 0.0f);
        for (i = 0; i < CLUBCLASS_NUM; i++) {
            if (pClip->uClubBoneId == gClubBoneIds[i]) {
                break;
            }
        }
        if (i == CLUBCLASS_NUM) {
            i = 0;
        }
        Character_SelectClub(gpCrAPState->pShown->pChar, i);
        Character_SetOrientation(gpCrAPState->pShown->pChar, gpCrAPState->fFacing);
        gpCrAPState->bPinnedToSpot = 1;
        gpCrAPState->bCycleGolfers = 1;
        gpCrAPState->bUnread1 = 1;
        gpCrAPState->bDimmed = 0;
        break;
    case 1:
    case 4:
        gpCrAPState->fFacing = 0.0f;
        gpCrAPState->fTargetFacing = 0.0f;
        FE_CRAPSetHandednessForScreen(FE_GetCurrentProfile()->choices.bLeftHanded);
        CharacterState_ResetMorphState(gpCrAPState->pShown->pChar, 1);
        CharacterState_SetMorphState(gpCrAPState->pShown->pChar, CHARMORPH_RANDOM_0);
        Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_IRON_3);
        pClip = Character_PickClip(gpCrAPState->pShown->pChar, 0, SKAEMOTION_NEUTRAL, NULL);
        Character_PlayClip(gpCrAPState->pShown->pChar, pClip, 1, 0.0f);
        for (i = 0; i < CLUBCLASS_NUM; i++) {
            if (pClip->uClubBoneId == gClubBoneIds[i]) {
                break;
            }
        }
        if (i == CLUBCLASS_NUM) {
            i = 0;
        }
        Character_SelectClub(gpCrAPState->pShown->pChar, i);
        Character_SetOrientation(gpCrAPState->pShown->pChar, gpCrAPState->fFacing);
        gpCrAPState->bPinnedToSpot = 0;
        gpCrAPState->bCycleGolfers = 0;
        gpCrAPState->bUnread1 = 0;
        break;
    case 3:
        gpCrAPState->bDelayTexSwap = 1;
        gpCrAPState->fTexSwapDelay = 0.0f;
        gpCrAPState->bPinnedToSpot = 0;
        gpCrAPState->bCycleGolfers = 0;
        gpCrAPState->bUnread1 = 0;
        gpCrAPState->nIdleCount = 0;
        gpCrAPState->nClub = 0;
        gpCrAPState->nTempClub = -1;
        gpCrAPState->szQueuedAnim[0] = '\0';
        gpCrAPState->szQueuedShot[0] = '\0';
        gpCrAPState->bFadeAtEnd = 0;
        gpCrAPState->nQueuedState = 4;
        gpCrAPState->bPadLocked = 0;
        gpCrAPState->nAnimRepeats = 0;
        gpCrAPState->bZoom = 0;
        FE_SetLastCrAPAsset(-1);
        FE_SetLastCrAPCategory(-1);
        FE_CRAPSetHandednessForScreen(0);
        gpCrAPState->fFacing = 0.0f;
        gpCrAPState->fTargetFacing = 0.0f;
        FE_vLoadNextCrAPAnim(0);
        Character_SetOrientation(gpCrAPState->pShown->pChar, gpCrAPState->fFacing);
        break;
    case 2:
        gpCrAPState->fFacing = 0.0f;
        gpCrAPState->fTargetFacing = 0.0f;
        CharacterState_ResetMorphState(gpCrAPState->pShown->pChar, 1);
        CharacterState_SetMorphState(gpCrAPState->pShown->pChar, CHARMORPH_RANDOM_0);
        Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_IRON_3);
        pClip = Character_PickClip(gpCrAPState->pShown->pChar, 0, SKAEMOTION_NEUTRAL, NULL);
        Character_PlayClip(gpCrAPState->pShown->pChar, pClip, 1, 0.0f);
        for (i = 0; i < CLUBCLASS_NUM; i++) {
            if (pClip->uClubBoneId == gClubBoneIds[i]) {
                break;
            }
        }
        if (i == CLUBCLASS_NUM) {
            i = 0;
        }
        Character_SelectClub(gpCrAPState->pShown->pChar, i);
        Character_SetOrientation(gpCrAPState->pShown->pChar, gpCrAPState->fFacing);
        gpCrAPState->bPinnedToSpot = 0;
        gpCrAPState->bCycleGolfers = 0;
        gpCrAPState->bUnread1 = 0;
        gpCrAPState->bDimmed = 0;
        break;
    }
    gpCrAPState->fAlpha = 0.0f;
}

// The shown golfer's pre-bones callback (pfnPreBones, set by FE_vUpdateGolferAll), with bPinnedToSpot
// set: pins him to his spot by zeroing the x, z and w of his hips (SKEL_BONE_ROOT), and moves the
// club bone (with CHARACTER_CLUB_ON_ORIGIN) and the ball bone (when he holds the ball:
// Character_IsHoldingBall) with them, keeping their offsets from them.
static void FE_CharPositionOverwrite(void) {
    f32 vClubPos[4];
    f32 vBallPos[4];
    TSkeleton* pModel;
    TBone* pWaistBone;
    TBone* pClubBone;
    TBone* pBallBone;
    u8 bBallExists;

    pModel = gpCrAPState->pShown->pChar->pSkeleton;
    pWaistBone = &pModel->pBones[SKEL_GetBoneIDIndex(pModel, SKEL_BONE_ROOT)];
    pClubBone = &pModel->pBones[SKEL_GetBoneIDIndex(pModel, SKEL_BONE_IGDRIVER)];
    SKEL_GetBoneIDIndex(pModel, SKEL_BONE_GBALL1);  // the bone found is not used
    bBallExists = Character_IsHoldingBall(gpCrAPState->pShown->pChar);
    if (gpCrAPState->bPinnedToSpot == 0) {
        return;
    }
    if (bBallExists) {
        pBallBone = &pModel->pBones[SKEL_GetBoneIDIndex(pModel, SKEL_BONE_GBALL1)];
    }
    if (gpCrAPState->pShown->pChar->uCharFlags & CHARACTER_CLUB_ON_ORIGIN) {
        FE_Vec4Sub(pClubBone->vLocalPos, pWaistBone->vLocalPos, vClubPos);
    }
    if (bBallExists) {
        FE_Vec4Sub(pBallBone->vLocalPos, pWaistBone->vLocalPos, vBallPos);
    }
    // Each value minus itself: zero.
    if (gpCrAPState->pShown->pChar->uCharFlags & CHARACTER_CLUB_ON_ORIGIN) {
        pClubBone->vLocalPos[0] -= pClubBone->vLocalPos[0];
        pClubBone->vLocalPos[2] -= pClubBone->vLocalPos[2];
        pClubBone->vLocalPos[3] -= pClubBone->vLocalPos[3];
    }
    if (bBallExists) {
        pBallBone->vLocalPos[0] -= pBallBone->vLocalPos[0];
        pBallBone->vLocalPos[2] -= pBallBone->vLocalPos[2];
        pBallBone->vLocalPos[3] -= pBallBone->vLocalPos[3];
    }
    pWaistBone->vLocalPos[0] -= pWaistBone->vLocalPos[0];
    pWaistBone->vLocalPos[2] -= pWaistBone->vLocalPos[2];
    pWaistBone->vLocalPos[3] -= pWaistBone->vLocalPos[3];
    if (gpCrAPState->pShown->pChar->uCharFlags & CHARACTER_CLUB_ON_ORIGIN) {
        pClubBone->vLocalPos[0] += vClubPos[0];
        pClubBone->vLocalPos[2] += vClubPos[2];
        pClubBone->vLocalPos[3] += vClubPos[3];
    }
    if (bBallExists) {
        pBallBone->vLocalPos[0] += vBallPos[0];
        pBallBone->vLocalPos[2] += vBallPos[2];
        pBallBone->vLocalPos[3] += vBallPos[3];
    }
}

// Set up the menu golfer when the front end starts (FE_Manager): register the golfer stream client,
// set up the golfer's state and its loader (FE_CharMgrInit) and make the display's textures
// (FE_InitGolferTextures).
void FE_vInitFECharModule(void) {
    Character_RegisterGolferStreamClientFE();
    FE_CharMgrInit();
    FE_InitGolferTextures();
}

// Make the golfer display's textures, all 384 x 448 RGBA8: one on each of gDispImageBuffers's two
// buffers and the screen copy (gFEScreenCopyTex). Made again after a movie (FE_Manager) and when the
// create-a-player screen loads (uiProcessInterface.c).
void FE_InitGolferTextures(void) {
    GxUtil_InitTexture(&gFEBufferTextures[0], 384, 448, gDispImageBuffers[0], NULL, GX_TF_RGBA8, GX_TL_IA8,
                       GX_CLAMP, GX_CLAMP);
    GxUtil_InitTexture(&gFEBufferTextures[1], 384, 448, gDispImageBuffers[1], NULL, GX_TF_RGBA8, GX_TL_IA8,
                       GX_CLAMP, GX_CLAMP);
    GxUtil_InitTexture(&gFEScreenCopyTex, 384, 448, GxUtil_GetScreenCopyPixels(), NULL, GX_TF_RGBA8,
                       GX_TL_IA8, GX_CLAMP, GX_CLAMP);
}

// Register the 'LITE' stream handler (FE_lite_vStreamCallback): the golfer display's lights.
void FE_lite_vRegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('LITE', FE_lite_vStreamCallback);
}

// A 'LITE' object: copy its lights (little-endian) into gFEGolferLights, swapping each value's
// bytes, and make them the characters' lights (LF_ENV_CHARACTERS).
static void FE_lite_vStreamCallback(TStreamData* pObject) {
    SwapField aLightHeaderDef[] = {
        { 4, 4 },                                           // nLights
        { 12, 4 },
    };
    SwapField aLightElemDef[] = {
        { 1, 1 },                                           // nType
        { 15, 1 },
        { 16, 4 },                                          // vColor
        { 16, 4 },                                          // vDirection
    };
    void* pSrc;
    void* pDst;

    gFEGolferLights = Circular_MemAllocFunc(pObject->uSize, MEMTYPE_LOW, 16, "FEgolferanim.c", 3143);
    pSrc = pObject->pData;
    pDst = gFEGolferLights;
    ByteSwap_Records(&pSrc, &pDst,
                     aLightHeaderDef, sizeof(aLightHeaderDef) / sizeof(aLightHeaderDef[0]), 1);
    ByteSwap_Records(&pSrc, &pDst,
                     aLightElemDef, sizeof(aLightElemDef) / sizeof(aLightElemDef[0]), gFEGolferLights->nLights);
    LF_vSetCurrentLightFogEnvironment(LF_ENV_CHARACTERS);
    LF_vSetLightingEnvironment(gFEGolferLights);
    LF_ResetCurrentFogSettings();
    Circular_MemFreeFunc(pObject);
}

// Drop the golfers loaded for the menus: bClearCache has FE_vFreeUnusedCharacters free them once
// the loader is idle, and meanwhile the loader is interrupted and sent back to idle, the load count
// (nUnreadLoads) cleared and the golfer shown marked not loaded. On screen kind 0 slot 0 gets the next
// golfer of gFEGolferCycle to load, on kind 4 none. The menus call it when the screen kind changes
// to 0 or 3, and before a movie.
void FE_vClearGolferCache(void) {
    gpCrAPState->bClearCache = 1;
    FE_StreamInterruptState();
    FE_StreamSetNextState(1);
    gpCrAPState->nUnreadLoads = 0;
    gpCrAPState->pShown->bLoaded = 0;
    if (gpCrAPState->nScreenKind == 0) {
        gpCrAPState->aGolfer[0].nGolferId
                = gFEGolferCycle[gpCrAPState->nCycleRow][gpCrAPState->nCycleColumn % 5];
        gpCrAPState->nCycleColumn++;
        if (gpCrAPState->nCycleColumn >= 5) {
            gpCrAPState->nCycleColumn = 0;
            gpCrAPState->nCycleRow++;
            if (gpCrAPState->nCycleRow >= 4) {
                gpCrAPState->nCycleRow = 0;
            }
        }
    } else if (gpCrAPState->nScreenKind == 4) {
        gpCrAPState->aGolfer[0].nGolferId = -1;
    }
}

// Flag every golfer slot's character to be freed (bFree; FE_vFreeUnusedCharacters frees it) and
// mark the golfer shown not loaded (bLoaded).
void FE_vExecuteClearGolferCache(void) {
    int i;

    for (i = 0; i < CRAP_NUM_GOLFERS; i++) {
        gpCrAPState->aGolfer[i].bFree = 1;
        if (gpCrAPState->pShown != NULL) {
            gpCrAPState->pShown->bLoaded = 0;
        }
    }
}

// Each frame (the main loop), while the loader is idle: finish a cache clear (bClearCache:
// FE_vExecuteClearGolferCache), else free slot 0's character when it is flagged (bFree) and is not
// the golfer shown and loaded, and mark the slot empty.
void FE_vFreeUnusedCharacters(void) {
    if (FE_StreamGetCurrentState() == 1) {
        if (gpCrAPState->bClearCache && FE_StreamGetCurrentState() == 1) {
            FE_vExecuteClearGolferCache();
            gpCrAPState->bClearCache = 0;
            return;
        }
        if (gpCrAPState->aGolfer[0].bFree
            && (gpCrAPState->pShown->bLoaded == 0 || &gpCrAPState->aGolfer[0] != gpCrAPState->pShown)
            && (FE_StreamGetCurrentState() == 1 || &gpCrAPState->aGolfer[0] != gpCrAPState->pLoadingGolfer)) {
            if (gpCrAPState->aGolfer[0].pChar != NULL) {
                DL_vWaitForEndOfDrawing();
                Character_Free(gpCrAPState->aGolfer[0].pChar);
            }
            gpCrAPState->aGolfer[0].bLoaded = 0;
            gpCrAPState->aGolfer[0].bFree = 0;
            gpCrAPState->aGolfer[0].pChar = NULL;
        }
    }
}

// Whether a golfer slot other than pGolfer holds golfer nGolfer, loaded (bLoaded) or streamed
// (nStreamedId). Only slot 0 is looked at; with the game's one slot (CRAP_NUM_GOLFERS) every caller
// passes slot 0, so it returns 0.
static u8 FE_IsGolferInOtherSlot(int nGolfer, CrAPGolfer* pGolfer) {
    if (&gpCrAPState->aGolfer[0] != pGolfer
        && ((gpCrAPState->aGolfer[0].nGolferId == nGolfer && gpCrAPState->aGolfer[0].bLoaded)
            || gpCrAPState->aGolfer[0].nStreamedId == nGolfer)) {
        return 1;
    }
    return 0;
}

// Store whether profile nProfile's created golfer is left-handed (choices.bLeftHanded); a
// create-a-player menu message sets it for the current profile.
void FE_SetProfileLeftHanded(int nProfile, int bLeftHanded) {
    gpSaveData[nProfile].choices.bLeftHanded = bLeftHanded;
}

// Start the shown golfer's next animation and switch the CrAP camera to it (bNoBlend: cut instead
// of blending). In a club or ball close-up (nRenderState) that is his close-up clip
// (Character_PickClip 8) with camera 3 or 4. Otherwise it is his current clip again while nAnimRepeats
// repeats are left, else the camera kind's idle clip (FE_CrapGetIdleAnim); nIdleCount counts the
// idles, and after the fifth (not zoomed) the clip is picked with club 2 instead of 0, the zoom is
// reset and on camera kinds 0 and 2 he turns back to face front (bPadLocked keeps the pad from
// turning him meanwhile). A clip with pSwingProfile set takes the profile's handedness
// (FE_CRAPSetHandednessForScreen; he is turned to face PI when he becomes left-handed), any other
// is played right-handed.
static void FE_vLoadNextCrAPAnim(u8 bNoBlend) {
    View* pView;
    TSkeletonAnimation* pClip;

    pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());
    if (gpCrAPState->pShown == NULL || gpCrAPState->pShown->pChar == NULL) return;
    if (gpCrAPState->nRenderState != CRAP_RENDER_GOLFER) {
        if (gpCrAPState->nRenderState == CRAP_RENDER_CLUBS) {
            Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_DRIVER);
        } else {
            Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_PUTTER);
        }
        pClip = Character_PickClip(gpCrAPState->pShown->pChar, 8, SKAEMOTION_NEUTRAL, NULL);
        gpCrAPState->szCurAnim[0] = '\0';
        Character_PlayClip(gpCrAPState->pShown->pChar, pClip, !bNoBlend, 0.5f);
        Character_SelectClub(gpCrAPState->pShown->pChar, gpCrAPState->nClub);
        if (gpCrAPState->nRenderState == CRAP_RENDER_CLUBS) {
            GolfCamera_SwitchCrAPCamera(pView, NULL, 3, bNoBlend, 0, 0);
            return;
        }
        GolfCamera_SwitchCrAPCamera(pView, NULL, 4, bNoBlend, 0, 0);
        return;
    }
    if (gpCrAPState->nIdleCount == 5 && gpCrAPState->bZoom == 0) {
        Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_PUTTER);
        gpCrAPState->nIdleCount = -1;
        if (gpCrAPState->nCamIdleState == 0 || gpCrAPState->nCamIdleState == 2) {
            gpCrAPState->bPadLocked = 1;
            FE_SetCrapRotation(1, 0.0f);
        }
        FE_ZoomCrAPModel(0);
    } else {
        Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_DRIVER);
        gpCrAPState->nIdleCount++;
        gpCrAPState->bPadLocked = 0;
    }
    if (gpCrAPState->nAnimRepeats > 0 && (pClip = gpCrAPState->pShown->pChar->pCurClip) != NULL) {
        gpCrAPState->nAnimRepeats--;
    } else {
        pClip = FE_CrapGetIdleAnim();
    }
    if (pClip->pSwingProfile != NULL) {
        if (!Character_IsLeftHanded(gpCrAPState->pShown->pChar) && FE_GetCurrentProfile()->choices.bLeftHanded
            != 0) {
            FE_SetCrapRotation(0, PI);
        }
        FE_CRAPSetHandednessForScreen(FE_GetCurrentProfile()->choices.bLeftHanded);
    } else {
        if (Character_IsLeftHanded(gpCrAPState->pShown->pChar)) {
            FE_SetCrapRotation(0, 0.0f);
        }
        FE_CRAPSetHandednessForScreen(0);
    }
    gpCrAPState->szCurAnim[0] = '\0';
    Character_PlayClip(gpCrAPState->pShown->pChar, pClip, !bNoBlend, 0.5f);
    Character_SelectClub(gpCrAPState->pShown->pChar, gpCrAPState->nClub);
    GolfCamera_SwitchCrAPCamera(pView, NULL, gpCrAPState->nCamIdleState, bNoBlend, gpCrAPState->bZoom, 0);
}

// The shown golfer's idle clip for the CrAP camera kind (nCamIdleState): clip 11 for kind 1, 7 for
// kind 2, else 1 (Character_PickClip).
static TSkeletonAnimation* FE_CrapGetIdleAnim(void) {
    if (gpCrAPState->nCamIdleState == 1) {
        return Character_PickClip(gpCrAPState->pShown->pChar, 11, SKAEMOTION_NEUTRAL, NULL);
    }
    if (gpCrAPState->nCamIdleState == 2) {
        return Character_PickClip(gpCrAPState->pShown->pChar, 7, SKAEMOTION_NEUTRAL, NULL);
    }
    return Character_PickClip(gpCrAPState->pShown->pChar, 1, SKAEMOTION_NEUTRAL, NULL);
}

// Turn the golfer by fTurn radians: fTargetFacing is where he should face, fFacing where he faces;
// fFacing follows it 0.05 a frame, the short way round.
static void FE_RotateCrAPModel(f32 fTurn) {
    f32 fDiff;

    gpCrAPState->fFacing += fTurn;
    gpCrAPState->fTargetFacing += fTurn;
    if (gpCrAPState->fFacing < 0.0f) {
        gpCrAPState->fFacing = 2.0f * PI + gpCrAPState->fFacing;
    } else if (gpCrAPState->fFacing > 2.0f * PI) {
        gpCrAPState->fFacing = gpCrAPState->fFacing - 2.0f * PI;
    }
    if (gpCrAPState->fTargetFacing < 0.0f) {
        gpCrAPState->fTargetFacing = 2.0f * PI + gpCrAPState->fTargetFacing;
    } else if (gpCrAPState->fTargetFacing > 2.0f * PI) {
        gpCrAPState->fTargetFacing = gpCrAPState->fTargetFacing - 2.0f * PI;
    }
    fDiff = fabsf(gpCrAPState->fTargetFacing - gpCrAPState->fFacing);
    if (fDiff < 2.0f * PI - fDiff) {
        if (gpCrAPState->fFacing < gpCrAPState->fTargetFacing - 0.05f) {
            gpCrAPState->fFacing += 0.05f;
        } else if (gpCrAPState->fFacing > 0.05f + gpCrAPState->fTargetFacing) {
            gpCrAPState->fFacing -= 0.05f;
        }
    } else if (gpCrAPState->fFacing < gpCrAPState->fTargetFacing) {
        gpCrAPState->fFacing = gpCrAPState->fFacing - 0.05f;
        if (gpCrAPState->fFacing < 0.0f) {
            gpCrAPState->fFacing = 2.0f * PI + gpCrAPState->fFacing;
        }
    } else if (gpCrAPState->fFacing > gpCrAPState->fTargetFacing) {
        gpCrAPState->fFacing += 0.05f;
        if (gpCrAPState->fFacing > 2.0f * PI) {
            gpCrAPState->fFacing = gpCrAPState->fFacing - 2.0f * PI;
        }
    }
    if (gpCrAPState->pShown->pChar != NULL) {
        Character_SetOrientation(gpCrAPState->pShown->pChar, gpCrAPState->fFacing);
    }
}

// Forget the zoom (bZoom) without switching the camera.
void FE_ResetCrAPZoom(void) {
    gpCrAPState->bZoom = 0;
}

// Zoom the CrAP camera in (bZoom) or out: on a change, bZoom follows it and the camera is switched,
// blending.
static void FE_ZoomCrAPModel(u8 bZoom) {
    View* pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());

    if (bZoom) {
        if (gpCrAPState->bZoom != 1) {
            gpCrAPState->bZoom = 1;
            GolfCamera_SwitchCrAPCamera(pView, NULL, gpCrAPState->nCamIdleState, 1, gpCrAPState->bZoom, 1);
        }
    } else if (gpCrAPState->bZoom != 0) {
        gpCrAPState->bZoom = 0;
        GolfCamera_SwitchCrAPCamera(pView, NULL, gpCrAPState->nCamIdleState, 1, gpCrAPState->bZoom, 1);
    }
}

// Face the golfer fAngle radians round: at once, or (bTarget) over time (FE_RotateCrAPModel).
void FE_SetCrapRotation(u8 bTarget, f32 fAngle) {
    if (bTarget) {
        gpCrAPState->fTargetFacing = fAngle;
        return;
    }
    gpCrAPState->fFacing = fAngle;
    gpCrAPState->fTargetFacing = fAngle;
    if (gpCrAPState->pShown->pChar != NULL) {
        Character_SetOrientation(gpCrAPState->pShown->pChar, gpCrAPState->fFacing);
    }
}

// Empty: the menu message FE_MessageTable.c GM_vHideCharacter calls it when it changes
// gpCrAPState->bHidden (the golfer is not drawn while it is set) while the CrAP screen kind
// nScreenKind is 3.
void FE_OnGolferHiddenChanged(void) {
}

// bOn: the menu golfer is drawn off screen, copied into the screen-copy texture
// (FE_vRenderGolferAllPhase1) and that is drawn faded by fAlpha (FE_vRenderGolferAllPhase2); 0
// draws him straight into the frame. The CrAP screen-state message turns it on for screen kind 0
// only.
void FE_SetOffscreenBufferRender(u8 bOn) {
    gFEOffscreenBufferRender = bOn;
}

// Set the CrAP camera's idle state (nCamIdleState: 0 the "Crap Idle" shot, 1 the "Crap Face" shot,
// as the menu messages pass it). On a change the idle clip for the new state (FE_CrapGetIdleAnim)
// becomes the queued animation, due now with no fade at its end and the texture-swap delay off
// (FE_QueueCrAPAnim, FE_SetDelayTextureSwap), unless a queued animation is still waiting to start,
// whose name it then takes; the queued camera shot is dropped either way.
void FE_SetCrAPCameraIdleState(int nState) {
    TSkeletonAnimation* pClip;

    if (nState != gpCrAPState->nCamIdleState) {
        pClip = FE_CrapGetIdleAnim();
        if (pClip != NULL) {
            if (gpCrAPState->nQueuedState != 1 && gpCrAPState->nQueuedState != 0) {
                FE_QueueCrAPAnim(pClip->szName, NULL, 0, 0);
                FE_SetDelayTextureSwap(0, 0.0f);
                gpCrAPState->nUnlockState = 2;
            } else {
                strncpy(gpCrAPState->szQueuedAnim, pClip->szName, sizeof(gpCrAPState->szQueuedAnim));
                gpCrAPState->nUnlockState = 2;
            }
        }
        gpCrAPState->szQueuedShot[0] = '\0';
    }
    gpCrAPState->nCamIdleState = nState;
}

// 1 when the menu has a golfer slot (gpCrAPState->pShown) and that slot has its character made; 0
// otherwise.
int FE_HasGolferCharacter(void) {
    if (gpCrAPState->pShown != NULL && gpCrAPState->pShown->pChar != NULL) {
        return 1;
    }
    return 0;
}

// Whether the golfer shown is loaded and ready to show (CrAPGolfer.bLoaded, set once his textures
// are in).
int FE_IsGolferReady(void) {
    return gpCrAPState->pShown->bLoaded != 0;
}

// Play animation szAnim on the golfer shown and switch the CrAP camera to shot szShot, both blended in
// when bBlend (else cut). The camera takes the club or ball screen's shot kind 3
// or 4, else the idle state's (nCamIdleState) with the zoom (bZoom). The female created
// golfer falls back to the 'f' version of an animation he lacks. A clip with pSwingProfile set plays
// with the profile's handedness (choices.bLeftHanded; a right-hander is turned round to PI for a
// left-handed profile), any other right-handed. Returns 1 when the animation started (its name is kept
// in szCurAnim); 0 when asset animations are off (FE_CrAP_GetTriggerAnims: the camera does not switch
// either), or without a character, szAnim or such a clip.
u8 FE_vTriggerCrAPAnimAndCamera(char* szAnim, char* szShot, u8 bBlend) {
    char szName[0x20];
    View* pView;
    TSkeletonAnimation* pClip;

    pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());
    if (!FE_CrAP_GetTriggerAnims()) {
        return 0;
    }
    if (gpCrAPState->nRenderState == CRAP_RENDER_CLUBS) {
        GolfCamera_SwitchCrAPCamera(pView, szShot, 3, bBlend, 0, 0);
    } else if (gpCrAPState->nRenderState == CRAP_RENDER_BALL) {
        GolfCamera_SwitchCrAPCamera(pView, szShot, 4, bBlend, 0, 0);
    } else {
        GolfCamera_SwitchCrAPCamera(pView, szShot, gpCrAPState->nCamIdleState, bBlend, gpCrAPState->bZoom, 0);
    }
    if (gpCrAPState->pShown != NULL && gpCrAPState->pShown->pChar != NULL && szAnim != NULL) {
        strncpy(szName, szAnim, sizeof(szName));
        szName[sizeof(szName) - 1] = '\0';
        pClip = SKALIB_FindClipByName(gpCrAPState->pShown->pChar->pLib, szName);
        if (pClip == NULL && gpCrAPState->pShown->pChar->nGolferId == CREATED_GOLFER_MODEL_FEMALE
            && szName != NULL && szName[0]
            != '\0') {
            szName[0] = 'f';
            pClip = SKALIB_FindClipByName(gpCrAPState->pShown->pChar->pLib, szName);
        }
        if (pClip == NULL) {
            return 0;
        }
        if (pClip->pSwingProfile != NULL) {
            if (!Character_IsLeftHanded(gpCrAPState->pShown->pChar)
                && FE_GetCurrentProfile()->choices.bLeftHanded
                != 0) {
                FE_SetCrapRotation(0, PI);
            }
            FE_CRAPSetHandednessForScreen(FE_GetCurrentProfile()->choices.bLeftHanded);
        } else {
            if (Character_IsLeftHanded(gpCrAPState->pShown->pChar)) {
                FE_SetCrapRotation(0, 0.0f);
            }
            FE_CRAPSetHandednessForScreen(0);
        }
        Character_PlayClip(gpCrAPState->pShown->pChar, pClip, !bBlend, 0.5f);
        strcpy(gpCrAPState->szCurAnim, szAnim);
        gpCrAPState->nIdleCount = 0;
        return 1;
    }
    return 0;
}

// The name of the animation FE_vTriggerCrAPAnimAndCamera last started (szCurAnim), or NULL once the
// idle animation has taken over (FE_vLoadNextCrAPAnim).
char* FE_GetCurrentAnimName(void) {
    if (gpCrAPState->szCurAnim[0] == '\0') {
        return NULL;
    }
    return gpCrAPState->szCurAnim;
}

// Give the golfer shown club nClub to hold (nClub, a gClubPartNames class: 0 driver, 1 fairway
// wood, 2 putter, 3 3-iron, 4 7-iron, 5 wedge) and drop any temporary club (FE_SetTempCrapClub).
void FE_SetCrapClub(int nClub) {
    gpCrAPState->nClub = nClub;
    gpCrAPState->nTempClub = -1;
    Character_SelectClub(gpCrAPState->pShown->pChar, gpCrAPState->nClub);
}

// The club (a gClubPartNames class) the golfer holds while the queued animation plays (nTempClub;
// -1: his own, FE_SetCrapClub's); he gets his own back when it ends. FE_CrAP_TurnOnAsset sets it
// for fairway woods, irons, wedges and putters.
void FE_SetTempCrapClub(int nClub) {
    gpCrAPState->nTempClub = nClub;
}

// Queue animation szAnim with camera shot szShot (NULL: the idle state's) for the golfer on the
// CrAP screen (screen kind 3), run by FE_vUpdateGolferAll. With bWaitForEnd it waits
// until the current animation is within 0.6 s of its end, else it starts now: the golfer fades out
// over 0.5 s, the animation plays (FE_vTriggerCrAPAnimAndCamera), and with bFade he fades out at
// its end and back in (0: he stays in full view). The pad cannot turn him until it has played.
// szAnim NULL drops the queued animation.
void FE_QueueCrAPAnim(char* szAnim, char* szShot, s8 bFade, u8 bWaitForEnd) {
    if (szAnim == NULL) {
        gpCrAPState->szQueuedAnim[0] = '\0';
        gpCrAPState->nQueuedState = 4;
    } else {
        strncpy(gpCrAPState->szQueuedAnim, szAnim, sizeof(gpCrAPState->szQueuedAnim));
        gpCrAPState->fFadeOutTime = 0.5f;
        if (bWaitForEnd) {
            gpCrAPState->nQueuedState = 0;
        } else {
            gpCrAPState->nQueuedState = 1;
        }
        gpCrAPState->bPadLocked = 1;
        gpCrAPState->nUnlockState = 3;
    }
    if (szShot == NULL) {
        gpCrAPState->szQueuedShot[0] = '\0';
    } else {
        strncpy(gpCrAPState->szQueuedShot, szShot, sizeof(gpCrAPState->szQueuedShot));
    }
    gpCrAPState->bFadeAtEnd = bFade;
}

// How many more times the golfer's current animation plays before the idle one comes back
// (nAnimRepeats; FE_vLoadNextCrAPAnim counts it down).
void FE_SetAnimRepeatCount(int nCount) {
    gpCrAPState->nAnimRepeats = nCount;
}

// Start the golfer's next animation at once, cut in (FE_vLoadNextCrAPAnim: the idle one, or the
// current one again while repeats are left), then drop the repeats left (FE_SetAnimRepeatCount) and
// the queued animation.
void FE_RestartCrAPAnim(void) {
    FE_vLoadNextCrAPAnim(0);
    gpCrAPState->nAnimRepeats = 0;
    gpCrAPState->nQueuedState = 4;
}

// Set what the CrAP screen shows (nRenderState, a CRAP_RENDER value) and drop a
// temporary state (FE_SetTempCrapRenderState). On a change the zoom is reset (FE_ResetCrAPZoom) and
// the next animation starts with its camera (FE_vLoadNextCrAPAnim). Nothing while asset animations
// are off (FE_CrAP_GetTriggerAnims).
void FE_SetCrapRenderState(int nState) {
    int nOld;

    if (FE_CrAP_GetTriggerAnims()) {
        nOld = gpCrAPState->nRenderState;
        gpCrAPState->nRenderState = nState;
        gpCrAPState->nTempRenderState = CRAP_RENDER_GOLFER;
        gpCrAPState->bTempRenderState = 0;
        if (nOld != gpCrAPState->nRenderState) {
            FE_ResetCrAPZoom();
            FE_vLoadNextCrAPAnim(0);
        }
    }
}

// Show render state nState (as FE_SetCrapRenderState) for the queued animation only: it takes over
// when that animation starts, and the screen goes back to the golfer when it ends. Nothing
// while asset animations are off (FE_CrAP_GetTriggerAnims).
void FE_SetTempCrapRenderState(int nState) {
    if (FE_CrAP_GetTriggerAnims()) {
        gpCrAPState->nTempRenderState = nState;
        gpCrAPState->bTempRenderState = 1;
    }
}

// How far the golfer's texture swap has got (nTexSwapState): 1 the new textures are loading, 2 they
// are loaded and wait to be switched in, 0 done (char.c's front-end swap callbacks set it).
void FE_SetTextureSwapState(int nState) {
    gpCrAPState->nTexSwapState = nState;
}

u8 FE_IsTextureSwapDone(void) {
    return gpCrAPState->nTexSwapState == 0;
}

// Whether a texture swap waits for the queued animation instead of being switched in at once
// (FE_SetDelayTextureSwap).
u8 FE_GetDelayTextureSwap(void) {
    return gpCrAPState->bDelayTexSwap;
}

// bDelay: a texture swap that has loaded is not switched in at once
// (Character_EndSwapTexturesCallbackFE) but by the queued animation, fTime seconds into it (0: as
// it starts). Returns the old setting. FE_CrAP_TurnOnAsset delays the swap for the categories that fade
// out (FE_CrAP_IsFadeOutCategory).
u8 FE_SetDelayTextureSwap(u8 bDelay, f32 fTime) {
    u8 bOld = gpCrAPState->bDelayTexSwap;

    gpCrAPState->bDelayTexSwap = bDelay;
    gpCrAPState->fTexSwapDelay = fTime;
    return bOld;
}

// Queue ball texture szTex (NULL: none) for the ball screen: it goes on the ball
// (FEObj_UploadBallLogoTexture, or none when the ball list lacks it) when the queued animation
// starts with the ball shown.
void FE_QueueBallChange(char* szTex) {
    if (szTex == NULL) {
        gpCrAPState->szQueuedBall[0] = '\0';
        return;
    }
    strncpy(gpCrAPState->szQueuedBall, szTex, sizeof(gpCrAPState->szQueuedBall));
}

int FE_GetCrapRenderState(void) {
    return gpCrAPState->nRenderState;
}

// Blend the club screen's idle clip (clip state 8, looked up with the wedge in hand) in again from
// its start; the golfer keeps his club (nClub, FE_SetCrapClub). FE_CrAP_TurnOnAsset uses it when a
// club asset goes on while the clubs are shown.
void FE_RestartClubIdleAnim(void) {
    TSkeletonAnimation* pClip;

    Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_WEDGE);
    pClip = Character_PickClip(gpCrAPState->pShown->pChar, 8, SKAEMOTION_NEUTRAL, NULL);
    if (pClip != NULL) {
        Character_PlayClip(gpCrAPState->pShown->pChar, pClip, 0, 0.5f);
    }
    Character_SelectClub(gpCrAPState->pShown->pChar, gpCrAPState->nClub);
}

// Set bNewTextures, the flag for new textures on the golfer: a texture load's end and a new asset
// or logo set it, switching a swap in clears it. Nothing reads it.
void FE_SetNewTexturesFlag(u8 bNew) {
    gpCrAPState->bNewTextures = bNew;
}

// Make the golfer shown left-handed (bLefty) or right-handed and rebuild his skeleton to match;
// only the created golfers change hands.
static void FE_CRAPSetHandednessForScreen(u8 bLefty) {
    if (gpCrAPState->pShown != NULL && gpCrAPState->pShown->pChar != NULL) {
        if (gpCrAPState->pShown->pChar->nGolferId != CREATED_GOLFER_MODEL_MALE) {
            // fake match: a one-case switch keeps the original's branch over a branch
            switch (gpCrAPState->pShown->pChar->nGolferId) {
            case CREATED_GOLFER_MODEL_FEMALE:
                break;
            default:
                return;
            }
        }
        Character_SetLeftHanded(gpCrAPState->pShown->pChar, bLefty);
        Character_SetSkeleton(gpCrAPState->pShown->pChar, gpCrAPState->pShown->pChar->pSkeleton);
    }
}

u8 FE_GetClubStatesAllowed(void) {
    return gpCrAPState->bClubStatesAllowed;
}

// 0: the next Character_SetClubStatesForCharacter in the front end leaves the golfer's clubs as
// they are and sets it back to 1; FE_CrAP_TurnOnAsset clears it when a club asset goes on, so the
// new club skin is kept.
void FE_SetClubStatesAllowed(u8 bAllowed) {
    gpCrAPState->bClubStatesAllowed = bAllowed;
}

// 1 once a texture swap has loaded and waits to be switched in
// (Character_EndSwapTexturesCallbackFE); Character_ExecuteTextureSwapFE switches only then, and
// clears it.
void FE_SetTextureSwapDue(u8 bDue) {
    gpCrAPState->bTexSwapDue = bDue;
}

u8 FE_IsTextureSwapDue(void) {
    return gpCrAPState->bTexSwapDue;
}

// The slider asset last shown (its ID; -1: none): sApplySlider turns the golfer to the front when
// another comes.
void FE_SetLastCrAPAsset(int nAsset) {
    gpCrAPState->nLastAsset = nAsset;
}

int FE_GetLastCrAPAsset(void) {
    return gpCrAPState->nLastAsset;
}

// The category of the asset last put on (-1: none): FE_CrAP_TurnOnAsset turns the
// golfer to the front when it changes.
void FE_SetLastCrAPCategory(int category) {
    gpCrAPState->nLastCategory = category;
}

int FE_GetLastCrAPCategory(void) {
    return gpCrAPState->nLastCategory;
}

// Whether the menu golfer is updated and drawn this frame (gomainloop): the golfer shown is ready
// (bLoaded) and bHidden, bDrawDisabled, gbUICloseRequested, gUIState.bFadeToBlack and .bHideMenuGolfer
// are all 0.
u8 FE_IsGolferRenderAllowed(void) {
    u8 bResult = 0;

    if (gpCrAPState->pShown->bLoaded && gpCrAPState->bHidden == 0 && gpCrAPState->bDrawDisabled == 0
        && gbUICloseRequested == 0 && gUIState.bFadeToBlack == 0 && gUIState.bHideMenuGolfer == 0) {
        bResult = 1;
    }
    return bResult;
}

// After an asset preview is undone (FE_CrAP_RestoreLastRemovedAsset): drop the queued animation,
// start the golfer's next animation at once, cut in (FE_vLoadNextCrAPAnim), and stop delaying
// texture swaps.
void FE_ResetCrAPGolferFromPreview(void) {
    FE_QueueCrAPAnim(NULL, NULL, 0, 0);
    FE_vLoadNextCrAPAnim(0);
    FE_SetDelayTextureSwap(0, 0.0f);
}

// Open the stream of the FE character list, the front-end golfer file
// StreamManagerFEChar_SetupFileStream puts there, and keep it in gpStreamManagerLists->nStream.
static void FE_OpenGolferStream(void) {
    gpStreamManagerLists->nStream =
        Stream_OpenStreamFiles(&STREAM_LIST(STREAM_FILE_FECHAR));
}

static void FE_CloseGolferStream(void) {
    Stream_CloseStreamFile(gpStreamManagerLists->nStream);
}

// Four floats: pOut gets pA minus pB.
static asm void FE_Vec4Sub(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 0, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 0, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 0, 0
    blr
}
