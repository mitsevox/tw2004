// FEgolferanim.c: the golfer shown on the menu screens, above all on the create-a-player (CrAP)
// screen: loading him from the disc, animating, lighting and drawing him each frame, and what the
// menus ask of him (gpCrAPState).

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

#define FE_NUM_CYCLE_ROWS    4
#define FE_NUM_CYCLE_COLUMNS 5

// The part of the frame copied off for the golfer: its right three quarters.
#define FE_GOLFER_COPY_LEFT   (SCREEN_WIDTH - SCREENCOPY_FE_WIDTH)
#define FE_GOLFER_COPY_WIDTH  SCREENCOPY_FE_WIDTH
#define FE_GOLFER_COPY_HEIGHT SCREEN_HEIGHT

#define FE_IDLE_COUNT_SPECIAL 5     // the nIdleCount at which the special idle clip comes

// The golfers the menus show in turn when none is picked, row by row from a random row on.
s32 gFEGolferCycle[FE_NUM_CYCLE_ROWS][FE_NUM_CYCLE_COLUMNS] = {
    { 0, 5, 11, 14, 16 },
    { 1, 2, 20, 17, 10 },
    { 0, 8, 21, 24, 26 },
    { 1, 27, 4, 15, 25 },
};

f32 gFEGolferPos[4] = { 0.0f, 0.0f, 0.0f, 0.0f };     // where the menu golfer stands

// Per screen kind, the pair copied into CrAPState.vUnreadScreenVector1 and vUnreadScreenVector2.
f32 gFECycleScreenVectors[2][4] = { { 0.5f, 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 0.0f, 1.0f } };
f32 gFEGolferScreenVectors[2][4] = { { 0.5f, 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 0.0f, 1.0f } };
f32 gFEPlainScreenVectors[2][4] = { { 0.5f, 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 0.0f, 1.0f } };

static void FE_StreamFunc_IdleInit(void* pData);
static void FE_StreamFunc_IdleUpdate(void* pData);
static void FE_StreamFunc_IdleClose(void* pData);
static void FE_StreamFunc_IdleInterrupt(void* pData);
static void FE_StreamFunc_SkinInit(void* pData);
static void FE_StreamFunc_SkinUpdate(void* pData);
static void FE_StreamFunc_SkinClose(void* pData);
static void FE_StreamFunc_SkinInterrupt(void* pData);
static void FE_StreamFunc_TexturesInit(void* pData);
static void FE_StreamFunc_TexturesUpdate(void* pData);
static void FE_StreamFunc_TexturesClose(void* pData);
static void FE_StreamFunc_TexturesInterrupt(void* pData);
static void FE_StreamFunc_SwapTexturesInit(void* pData);
static void FE_StreamFunc_SwapTexturesUpdate(void* pData);
static void FE_StreamFunc_SwapTexturesClose(void* pData);
static void FE_StreamFunc_SwapTexturesInterrupt(void* pData);

// The golfer loader's states, by FE_eCharStreamState.
FEStreamState gFEStreamStates[FESTREAM_NUM_STATES] = {
    { NULL, NULL, NULL, NULL, FESTREAM_NONE },
    { FE_StreamFunc_IdleInit, FE_StreamFunc_IdleUpdate,
      FE_StreamFunc_IdleClose, FE_StreamFunc_IdleInterrupt, FESTREAM_SKIN },
    { FE_StreamFunc_SkinInit, FE_StreamFunc_SkinUpdate,
      FE_StreamFunc_SkinClose, FE_StreamFunc_SkinInterrupt, FESTREAM_TEXTURES },
    { FE_StreamFunc_TexturesInit, FE_StreamFunc_TexturesUpdate,
      FE_StreamFunc_TexturesClose, FE_StreamFunc_TexturesInterrupt, FESTREAM_IDLE },
    { FE_StreamFunc_SwapTexturesInit, FE_StreamFunc_SwapTexturesUpdate,
      FE_StreamFunc_SwapTexturesClose, FE_StreamFunc_SwapTexturesInterrupt, FESTREAM_IDLE },
};

GxTexture gFEUnreadBufferTextures[2];   // one over each of gDispImageBuffers's two image buffers
GxTexture gFEScreenCopyTex;         // the golfer copied out of the frame, to be drawn faded
FEStreamStateMgr gFEStreamStateMgr; // the golfer loader

s32 gbFEOffscreenBufferRender = 1;  // draw the golfer through gFEScreenCopyTex (FE_SetOffscreenBufferRender)
f32 gFEDimAlphaMax = 0.17f;         // the most fAlpha may be while the golfer is dimmed (bDimmed)
f32 gFEDimBrightness = 0.1f;        // fUnreadRed, fUnreadGreen and fUnreadBlue while he is dimmed
u8  gbFEGolferEnabled = 1;          // never cleared; 0 would stop animating and drawing the golfer
s32 gFELastDrawnGolfer = -1;        // } the golfer and profile slot last drawn; -1 after a load, so he
s32 gFELastDrawnSlot = -1;          // } gets his ball logo and textures
f32 gFECrAPScissorHeight = 0.918f;  // the share of the frame's height the golfer may cover on the
                                    // create-a-player screen

TCharacter* gFEGolferChars[CRAP_NUM_GOLFERS];    // per golfer slot: the character it starts with (none)
TGD_LightingData* gpFEGolferLights; // the menu golfer's lights (FE_lite_vStreamCallback)
CrAPState* gpCrAPState;             // the menu golfer's state

static void FE_StreamInitStateMgr(void);
static void FE_StreamStopForClose(void);
static void FE_StreamPopState(void);
static void FE_BeginRenderGolferPhase1_Empty(void);
static void FE_ClearGolferFrame(void);
static void FE_DrawGolferTexture(void);
static void FE_DrawGolferAlphaMask(void);
static void FE_CopyGolferToTexture(void);
static void FE_RenderGolfer(u8 bOffscreen);
static void FE_SetupCharState(void);
static void FE_CharPositionOverwrite(void);
static void FE_RotateCrAPModel(f32 rotationAmount);
static void FE_lite_vStreamCallback(TStreamData* xpStreamData_p);
static u8   FE_IsGolferInOtherSlot(int nGolfer, CrAPGolfer* pGolfer);
static void FE_vLoadNextCrAPAnim(u8 blend);
static TSkeletonAnimation* FE_CrapGetIdleAnim(void);
static void FE_ZoomCrAPModel(u8 zoom);
static void FE_CRAPSetHandednessForScreen(u8 bLefty);
static void FE_OpenGolferStream(void);
static void FE_CloseGolferStream(void);
static void LLMath_Subtract(const f32* src1, const f32* src2, f32* dest);
static void FE_CharMgrInit(void);

// Sets up the menu golfer: each slot gets a golfer of gFEGolferCycle to load, from a random row on,
// and the loader starts.
static void FE_CharMgrInit(void) {
    int i;
    int nPrev;
    int nNext;

    gpCrAPState = Circular_MemAllocFunc(sizeof(CrAPState), MEMTYPE_LOW, 0, "FEgolferanim.c", 337);
    gpCrAPState->nScreenKind = CRAP_SCREEN_CYCLE;
    gpCrAPState->nCamIdleState = CRAP_CAMERA_IDLE;
    gpCrAPState->nClub = CLUBCLASS_DRIVER;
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
    gpCrAPState->nCycleRow = Misc_RandFunc(RANDOM_GAME) & (FE_NUM_CYCLE_ROWS - 1);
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
        if (gpCrAPState->nCycleColumn >= FE_NUM_CYCLE_COLUMNS) {
            gpCrAPState->nCycleColumn = 0;
            gpCrAPState->nCycleRow++;
            if (gpCrAPState->nCycleRow >= FE_NUM_CYCLE_ROWS) {
                gpCrAPState->nCycleRow = 0;
            }
        }
    }
    gpCrAPState->pShown = &gpCrAPState->aGolfer[0];
    gPlayers[0].pCharacterAnim = gpCrAPState->pShown->pChar;
    gpCrAPState->pLoadingGolfer = &gpCrAPState->aGolfer[0];
    gpCrAPState->nUnreadLoads = 0;
    FE_StreamInitStateMgr();
    gpCrAPState->nTexSwapState = CRAP_TEXSWAP_DONE;
}

// Stops the loader and frees the menu golfer and his state, when the front end shuts down.
void FE_CharMgrClose(void) {
    FE_StreamStopForClose();
    FE_vExecuteClearGolferCache();
    FE_vFreeUnusedCharacters();
    Circular_MemFreeFunc(gpCrAPState);
    gpCrAPState = NULL;
}

// Has the menus show golfer midModel (message GM_vCharStream): what is loading is given up, and when
// he is not the one there already he takes his place and is loaded next. When he or one of the other
// two is a created golfer, every slot is to be emptied before the load, which one slot always is.
void FE_setupStreaming(int midModel, int nOtherModelA, int nOtherModelB) {
    FE_StreamInterruptState();
    FE_StreamSetNextState(FESTREAM_IDLE);
    if (midModel == CREATED_GOLFER_MODEL_MALE || midModel == CREATED_GOLFER_MODEL_FEMALE) {
        nOtherModelA = -1;
        nOtherModelB = -1;
        gpCrAPState->bFreeAllBeforeLoad = 1;
    }
    if (nOtherModelB == CREATED_GOLFER_MODEL_MALE || nOtherModelB == CREATED_GOLFER_MODEL_FEMALE) {
        gpCrAPState->bFreeAllBeforeLoad = 1;
    }
    if (nOtherModelA == CREATED_GOLFER_MODEL_MALE || nOtherModelA == CREATED_GOLFER_MODEL_FEMALE) {
        gpCrAPState->bFreeAllBeforeLoad = 1;
    }
    if (gpCrAPState->pShown->nGolferId != midModel) {
        if (gpCrAPState->pShown->pNext->nGolferId == midModel) {
            gpCrAPState->pShown = gpCrAPState->pShown->pNext;
            gPlayers[0].pCharacterAnim = gpCrAPState->pShown->pChar;
        } else if (gpCrAPState->pShown->pPrev->nGolferId == midModel) {
            gpCrAPState->pShown = gpCrAPState->pShown->pPrev;
            gPlayers[0].pCharacterAnim = gpCrAPState->pShown->pChar;
        } else {
            gpCrAPState->pShown->nGolferId = midModel;
            gpCrAPState->pShown->bLoaded = 0;
            gpCrAPState->pShown->nSetupKind = -1;
        }
    }
    gpCrAPState->bRefreshGolfer = 1;
    FE_vFreeUnusedCharacters();
    if (gpCrAPState->nScreenKind == CRAP_SCREEN_EDIT) {
        FE_vLoadNextCrAPAnim(0);
    }
}

// Whether the next golfer may load: not while bFreeAllBeforeLoad waits for the slots to empty. The
// game's one slot is empty by the time the loader asks, so it always may.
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

static void FE_StreamFunc_IdleInit(void* pData) {
}

static void FE_StreamFunc_IdleClose(void* pData) {
}

// Waits for a golfer that has still to be loaded, the one shown first, then his neighbours in the
// ring. When the slot and the memory are free he becomes pLoadingGolfer and his load starts. With one
// slot he has no neighbours but himself, and no other slot can hold him already.
static void FE_StreamFunc_IdleUpdate(void* pData) {
    CrAPGolfer* pGolfer;

    if (gFEStreamStateMgr.bInterrupted) {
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

static void FE_StreamFunc_IdleInterrupt(void* pData) {
}

// Opens the golfer's front-end character file.
static void FE_StreamFunc_SkinInit(void* pData) {
    StreamManagerFEChar_SetupFileStream(gpCrAPState->pLoadingGolfer->nGolferId,
                                        gpCrAPState->pLoadingGolfer->nIndex);
    FE_OpenGolferStream();
    gpCrAPState->pLoadingGolfer->nStreamedId = gpCrAPState->pLoadingGolfer->nGolferId;
    gpCrAPState->nStreamingGolferId = gpCrAPState->pLoadingGolfer->nGolferId;
    gpCrAPState->nUnreadLoads++;
}

static void FE_StreamFunc_SkinClose(void* pData) {
    FE_CloseGolferStream();
}

// Streams the file in; its character is made as it arrives (Character_GolferStreamCallbackFE).
static void FE_StreamFunc_SkinUpdate(void* pData) {
    if (!Stream_Progress()) {
        if (gFEStreamStateMgr.bInterrupted) {
            gpCrAPState->pLoadingGolfer->bLoaded = 0;
        }
        FE_StreamPopState();
    }
}

static void FE_StreamFunc_SkinInterrupt(void* pData) {
    Stream_StopLoading();
}

// Dresses the golfer just streamed in for the current profile (FE_CrAP_EquipDefaults
// first for a created golfer) and asks for the textures that takes.
static void FE_StreamFunc_TexturesInit(void* pData) {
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

static void FE_StreamFunc_TexturesClose(void* pData) {
}

// Waits for the textures; then the golfer is ready to show, unless he was interrupted.
static void FE_StreamFunc_TexturesUpdate(void* pData) {
    if (!DynTex_ProgressAsyncLoading()) {
        if (gFEStreamStateMgr.bInterrupted) {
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

static void FE_StreamFunc_TexturesInterrupt(void* pData) {
    DynTex_RemoveAllLoadRequests();
}

// Dresses the golfer shown again after a change to what he wears or carries. The new textures load
// beside the ones he is drawn with; Character_ExecuteTextureSwapFE switches them in.
static void FE_StreamFunc_SwapTexturesInit(void* pData) {
    Character_SetClubsAndClothes(gpCrAPState->pShown->pChar, gpFEProfile->nSlot);
    Character_AddTextureLoadRequest(gpCrAPState->pShown->pChar, Character_BeginSwapTexturesCallbackFE,
                                    Character_EndSwapTexturesCallbackFE);
}

static void FE_StreamFunc_SwapTexturesClose(void* pData) {
    DynTex_ResetAsyncLoader();
}

// Waits for the textures. After an interrupt the golfer shown has to be loaded again.
static void FE_StreamFunc_SwapTexturesUpdate(void* pData) {
    if (!DynTex_ProgressAsyncLoading()) {
        if (gFEStreamStateMgr.bInterrupted) {
            gpCrAPState->pShown->bLoaded = 0;
        }
        FE_StreamPopState();
    }
}

static void FE_StreamFunc_SwapTexturesInterrupt(void* pData) {
    DynTex_RemoveAllLoadRequests();
}

// Has the loader give up what it is loading; its state ends at a later update.
void FE_StreamInterruptState(void) {
    gFEStreamStateMgr.bInterrupted = 1;
    gFEStreamStates[gFEStreamStateMgr.nState].pfnInterrupt(NULL);
}

// Picks the state the loader goes to when the running one ends, in place of the usual next one.
void FE_StreamSetNextState(FE_eCharStreamState eState) {
    gFEStreamStateMgr.nNext = eState;
}

// Gives up what is loading and waits until the loader is idle.
void FE_StreamStopAllStreaming(void) {
    FE_StreamSetNextState(FESTREAM_IDLE);
    FE_StreamInterruptState();
    FE_StreamWaitForState(FESTREAM_IDLE);
}

static void FE_StreamInitStateMgr(void) {
    gFEStreamStateMgr.nState = FESTREAM_IDLE;
    gFEStreamStateMgr.nNext = gFEStreamStates[gFEStreamStateMgr.nState].nNext;
    gFEStreamStateMgr.bDone = 0;
    gFEStreamStateMgr.bInitPending = 1;
    gFEStreamStateMgr.bInterrupted = 0;
    gFEStreamStateMgr.bPaused = 0;
}

// Runs the loader until it reaches state eState, holding everything else up.
void FE_StreamWaitForState(FE_eCharStreamState eState) {
    while (gFEStreamStateMgr.nState != eState) {
        FE_StreamUpdateState();
        Displ_WaitFrameEmpty();
    }
}

// The same as FE_StreamStopAllStreaming, for FE_CharMgrClose.
static void FE_StreamStopForClose(void) {
    FE_StreamSetNextState(FESTREAM_IDLE);
    FE_StreamInterruptState();
    FE_StreamWaitForState(FESTREAM_IDLE);
}

// Ends the loader's running state: the next one takes over at the end of this update.
static void FE_StreamPopState(void) {
    gFEStreamStateMgr.bDone = 1;
}

// One step of the golfer loader, run each front-end frame.
void FE_StreamUpdateState(void) {
    if (gFEStreamStateMgr.bPaused == 0 && gFEStreamStateMgr.nState != FESTREAM_NONE) {
        if (gFEStreamStateMgr.bInitPending) {
            gFEStreamStates[gFEStreamStateMgr.nState].pfnInit(NULL);
            gFEStreamStateMgr.bInitPending = 0;
        }
        gFEStreamStates[gFEStreamStateMgr.nState].pfnUpdate(NULL);
        if (gFEStreamStateMgr.bDone) {
            gFEStreamStates[gFEStreamStateMgr.nState].pfnClose(NULL);
            gFEStreamStateMgr.nState = gFEStreamStateMgr.nNext;
            gFEStreamStateMgr.nNext = gFEStreamStates[gFEStreamStateMgr.nState].nNext;
            gFEStreamStateMgr.bDone = 0;
            gFEStreamStateMgr.bInitPending = 1;
            gFEStreamStateMgr.bInterrupted = 0;
        }
    }
}

// Pauses the golfer loader (SwapDisc.c). Returns the old setting.
u8 FE_PauseFECharStreaming(u8 pause) {
    u8 old = gFEStreamStateMgr.bPaused;

    gFEStreamStateMgr.bPaused = pause;
    return old;
}

FE_eCharStreamState FE_StreamGetCurrentState(void) {
    return gFEStreamStateMgr.nState;
}

// Runs the menus' camera for a frame and resets the golfer's model matrix, after
// FE_vUpdateGolferAll. Nothing reads the camera's place or the screen vectors kept here.
void FE_SetupCamera(void) {
    CameraController_t* pView;

    pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());
    ViewController_Update(ViewController_GetCurrentViewControllerID());
    LLMath_IdentifyMat(gpCrAPState->mModel);
    LLMath_CopyVec(pView->vOrigin, gpCrAPState->vUnreadCamPos);
    LLMath_CopyVec(pView->vLookPoint, gpCrAPState->vUnreadCamLook);
    switch (gpCrAPState->nScreenKind) {
    case CRAP_SCREEN_CYCLE:
        LLMath_CopyVec(gFECycleScreenVectors[0], gpCrAPState->vUnreadScreenVector1);
        LLMath_CopyVec(gFECycleScreenVectors[1], gpCrAPState->vUnreadScreenVector2);
        break;
    case CRAP_SCREEN_DIMMABLE:
    case CRAP_SCREEN_EDIT:
    case CRAP_SCREEN_NO_RELOAD:
        LLMath_CopyVec(gFEGolferScreenVectors[0], gpCrAPState->vUnreadScreenVector1);
        LLMath_CopyVec(gFEGolferScreenVectors[1], gpCrAPState->vUnreadScreenVector2);
        break;
    case CRAP_SCREEN_PLAIN:
        LLMath_CopyVec(gFEPlainScreenVectors[0], gpCrAPState->vUnreadScreenVector1);
        LLMath_CopyVec(gFEPlainScreenVectors[1], gpCrAPState->vUnreadScreenVector2);
        break;
    }
}

// The menu golfer's frame, while he is ready to show. On CRAP_SCREEN_CYCLE each golfer fades in and
// out and makes way for the next; on the create-a-player screen the queued animation runs and the pad
// turns him and zooms in. Then he is animated, posed and lit.
void FE_vUpdateGolferAll(void) {
    f32 defaultPos[4];
    LightParams unlit;
    LightParams* pLight;
    CameraController_t* pView;
    TCharacter* pChar;
    f32 endTime;
    f32 currTime;
    f32 startTime;
    f32 fFadeOutStart;
    f32 fBlendTime;
    f32 fHalfBlend;
    f32 fLeft;
    f32 fFadeTime;
    int i;

    fBlendTime = 1.0f;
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
        endTime = gpCrAPState->pShown->pChar->anim.fEnd;
        currTime = gpCrAPState->pShown->pChar->anim.fTime;
        startTime = gpCrAPState->pShown->pChar->anim.fStart;
    }
    if (gpCrAPState->nScreenKind == CRAP_SCREEN_CYCLE) {
        fFadeTime = 1.0f;
        if (gpCrAPState->pShown->pChar != NULL) {
            fFadeOutStart = endTime - 1.0f;
        }
        if (currTime >= fFadeOutStart) {
            gpCrAPState->fAlpha = 0.5f * ((endTime - currTime) / fFadeTime);
            if (gpCrAPState->fAlpha < 0.0f) {
                gpCrAPState->fAlpha = 0.0f;
            }
        } else {
            gpCrAPState->fAlpha = 0.5f * currTime / fFadeTime;
            if (gpCrAPState->fAlpha > 0.5f) {
                gpCrAPState->fAlpha = 0.5f;
            }
        }
    } else if (gpCrAPState->nScreenKind == CRAP_SCREEN_EDIT && gpCrAPState->pShown->pChar != NULL) {
        if (gpCrAPState->bPadLocked == 1 && gpCrAPState->nIdleCount != -1
            && (gpCrAPState->nQueuedState == gpCrAPState->nUnlockState
                || gpCrAPState->nQueuedState == CRAP_QUEUE_NONE)) {
            gpCrAPState->bPadLocked = 0;
        }
        if (gpCrAPState->nQueuedState == CRAP_QUEUE_WAITING) {
            if (endTime - currTime < 0.6f) {
                gpCrAPState->nQueuedState = CRAP_QUEUE_FADE_OUT;
            }
        } else if (gpCrAPState->nQueuedState == CRAP_QUEUE_FADE_OUT && gpCrAPState->szQueuedAnim[0] != '\0') {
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
                    FE_SetCrapRotation(0.0f, 0);
                    FE_ResetCrAPZoom();
                    gpCrAPState->nQueuedState = CRAP_QUEUE_PLAYING;
                    FE_vTriggerCrAPAnimAndCamera(gpCrAPState->szQueuedAnim, gpCrAPState->szQueuedShot, 0);
                    if (gpCrAPState->bTempRenderState) {
                        gpCrAPState->nRenderState = gpCrAPState->nTempRenderState;
                        GolfCamera_SwitchCrAPCamera(pView, NULL, CRAP_CAMERA_BALL, 0, 0, 0);
                    }
                } else if (gpCrAPState->nTexSwapState == CRAP_TEXSWAP_LOADED
                           || gpCrAPState->bDelayTexSwap == 0) {
                    if (gpCrAPState->fTexSwapDelay <= 0.0f) {
                        Character_ExecuteTextureSwapFE(gpCrAPState->pShown->pChar);
                        gpCrAPState->bUnreadNewTextures = 0;
                    }
                    FE_SetCrapRotation(0.0f, 0);
                    FE_ResetCrAPZoom();
                    gpCrAPState->nQueuedState = CRAP_QUEUE_PLAYING;
                    FE_vTriggerCrAPAnimAndCamera(gpCrAPState->szQueuedAnim, gpCrAPState->szQueuedShot, 0);
                    if (gpCrAPState->bTempRenderState) {
                        gpCrAPState->nRenderState = gpCrAPState->nTempRenderState;
                        if (gpCrAPState->nRenderState == CRAP_RENDER_CLUBS) {
                            GolfCamera_SwitchCrAPCamera(pView, NULL, CRAP_CAMERA_CLUBS, 0, 0, 0);
                        } else if (gpCrAPState->nRenderState == CRAP_RENDER_BALL) {
                            GolfCamera_SwitchCrAPCamera(pView, NULL, CRAP_CAMERA_BALL, 0, 0, 0);
                        }
                    }
                    if (gpCrAPState->nTempClub >= 0) {
                        Character_SelectClub(gpCrAPState->pShown->pChar, gpCrAPState->nTempClub);
                    }
                }
            }
        } else if (gpCrAPState->nQueuedState == CRAP_QUEUE_PLAYING) {
            if (gpCrAPState->nTexSwapState == CRAP_TEXSWAP_LOADED
                && (gpCrAPState->bDelayTexSwap == 0 || currTime > gpCrAPState->fTexSwapDelay)) {
                gpCrAPState->fTexSwapDelay = 0.0f;
                Character_ExecuteTextureSwapFE(gpCrAPState->pShown->pChar);
                gpCrAPState->bUnreadNewTextures = 0;
            }
            if (currTime >= endTime - 0.5f) {
                fLeft = endTime - currTime;
                gpCrAPState->fAlpha = 0.5f * (fLeft / 0.5f);
                if (gpCrAPState->fAlpha <= 0.01f || fLeft < FRAME_TIME) {
                    gpCrAPState->fAlpha = 0.0f;
                    gpCrAPState->nQueuedState = CRAP_QUEUE_FADE_IN;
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
                gpCrAPState->fAlpha = 0.5f * currTime / 0.5f;
                if (gpCrAPState->fAlpha >= 0.5f) {
                    gpCrAPState->fAlpha = 0.5f;
                }
            }
        } else if (gpCrAPState->nQueuedState == CRAP_QUEUE_FADE_IN) {
            if (gpCrAPState->nTexSwapState == CRAP_TEXSWAP_LOADED) {
                Character_ExecuteTextureSwapFE(gpCrAPState->pShown->pChar);
                gpCrAPState->bUnreadNewTextures = 0;
            }
            gpCrAPState->fAlpha = 0.5f * currTime / 0.5f;
            if (gpCrAPState->fAlpha >= 0.5f) {
                gpCrAPState->nQueuedState = CRAP_QUEUE_NONE;
                gpCrAPState->fAlpha = 0.5f;
            }
            if (gpCrAPState->bFadeAtEnd == 0) {
                gpCrAPState->fAlpha = 0.5f;
            }
        } else {
            if (gpCrAPState->nTexSwapState == CRAP_TEXSWAP_LOADED) {
                Character_ExecuteTextureSwapFE(gpCrAPState->pShown->pChar);
                gpCrAPState->bUnreadNewTextures = 0;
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
        gpCrAPState->fUnreadRed = gFEDimBrightness;
        gpCrAPState->fUnreadGreen = gFEDimBrightness;
        gpCrAPState->fUnreadBlue = gFEDimBrightness;
    } else {
        gpCrAPState->fUnreadRed = 0.5f;
        gpCrAPState->fUnreadGreen = 0.5f;
        gpCrAPState->fUnreadBlue = 0.5f;
    }
    if (endTime - startTime < 0.5f) {
        fBlendTime = (endTime - startTime) / 2.0f;
    }
    fLeft = endTime - currTime;
    fHalfBlend = fBlendTime / 2.0f;
    if (fLeft > fHalfBlend) {
        gpCrAPState->bNextClipStarted = 0;
    }
    if (gpCrAPState->pShown->pChar != NULL
        && (gpCrAPState->nScreenKind == CRAP_SCREEN_PLAIN || gpCrAPState->nScreenKind == CRAP_SCREEN_DIMMABLE
            || gpCrAPState->nScreenKind == CRAP_SCREEN_NO_RELOAD)
        && fLeft < fHalfBlend && gpCrAPState->bNextClipStarted == 0
        && gpCrAPState->pShown->pChar->nClubClass == CLUBCLASS_IRON_3) {
        gpCrAPState->bNextClipStarted = 1;
        Character_PlayClip(gpCrAPState->pShown->pChar, gpCrAPState->pShown->pChar->pCurClip, 0, 0.5f);
    } else if (gpCrAPState->pShown->pChar != NULL && gpCrAPState->nScreenKind == CRAP_SCREEN_EDIT
               && fLeft < fHalfBlend && gpCrAPState->bNextClipStarted == 0
               && gpCrAPState->nQueuedState == CRAP_QUEUE_NONE
               && gpCrAPState->nRenderState == CRAP_RENDER_GOLFER) {
        gpCrAPState->bNextClipStarted = 1;
        FE_vLoadNextCrAPAnim(1);
    }
    // The create-a-player screen: the pad turns the golfer and zooms in on him.
    if (gpCrAPState->pShown->pChar != NULL && gpCrAPState->nScreenKind == CRAP_SCREEN_EDIT) {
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
            // The club close-up: he is raised by an amount that suits the club he holds.
            LLMath_CopyVec(gFEGolferPos, defaultPos);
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
            LLMath_CopyVec(defaultPos, gFEGolferPos);
        } else {
            Character_SetPosition(gpCrAPState->pShown->pChar, gFEGolferPos, 1);
        }
    }
    // His animation has ended: the next golfer of gFEGolferCycle is loaded.
    if (gpCrAPState->bCycleGolfers && fLeft < FRAME_TIME) {
        if (gpCrAPState->pShown->pNext->bLoaded) {
            if (gpCrAPState->pShown->nGolferId != gpCrAPState->pShown->pNext->nGolferId) {
                gpCrAPState->pShown = gpCrAPState->pShown->pNext;
                gPlayers[0].pCharacterAnim = gpCrAPState->pShown->pChar;
            } else {
                gpCrAPState->pShown = gpCrAPState->pShown->pPrev;
                gPlayers[0].pCharacterAnim = gpCrAPState->pShown->pChar;
            }
            if (gpCrAPState->nScreenKind == CRAP_SCREEN_CYCLE
                || gpCrAPState->nScreenKind == CRAP_SCREEN_PLAIN) {
                gSession.nGolfer[0] = gpCrAPState->pShown->nGolferId;
            }
        } else if (FE_StreamGetCurrentState() != FESTREAM_IDLE) {
            gpCrAPState->pShown = gpCrAPState->pLoadingGolfer;
            gpCrAPState->pShown->bLoaded = 0;
        }
        gpCrAPState->pShown->pNext->nGolferId
                = gFEGolferCycle[gpCrAPState->nCycleRow][gpCrAPState->nCycleColumn];
        gpCrAPState->nCycleColumn = gpCrAPState->nCycleColumn + 1;
        if (gpCrAPState->nCycleColumn >= FE_NUM_CYCLE_COLUMNS) {
            gpCrAPState->nCycleColumn = 0;
            gpCrAPState->nCycleRow = gpCrAPState->nCycleRow + 1;
            if (gpCrAPState->nCycleRow >= FE_NUM_CYCLE_ROWS) {
                gpCrAPState->nCycleRow = 0;
            }
        }
        gpCrAPState->pShown->pNext->bLoaded = 0;
    }
    if (gbFEGolferEnabled == 0) {
        return;
    }
    if (gpCrAPState->pShown->pChar != NULL) {
        gpCrAPState->pShown->pChar->pfnPreBones = FE_CharPositionOverwrite;
    }
    // Another golfer or profile than last drawn: he gets his ball logo and textures.
    if ((gFELastDrawnGolfer != gpCrAPState->pShown->nGolferId || gFELastDrawnSlot != gpFEProfile->nSlot
         || gpCrAPState->bRefreshGolfer)
        && gpCrAPState->pShown->bLoaded && gpCrAPState->bHidden == 0) {
        pChar = gpCrAPState->pShown->pChar;
        if (gpCrAPState->nScreenKind == CRAP_SCREEN_CYCLE) {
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
            CharacterRender_PreRender(gpCrAPState->pShown->pChar, 0);
        }
        LF_vSetCurrentLightFogEnvironment(LF_ENV_CHARACTERS);
        if (gpCrAPState->pShown->pChar->pCourseLights != NULL) {
            pLight = &gpCrAPState->pShown->pChar->pCourseLights[LIGHTPARAMS_FRONT_END];
            if (gpCrAPState->nScreenKind == CRAP_SCREEN_DIMMABLE && gpCrAPState->bDimmed) {
                Mem_set(&unlit, 0, sizeof(unlit));
                LF_vSetLightModifiers(&unlit);
            } else {
                LF_vSetLightModifiers(pLight);
            }
        }
        LF_vApplyLightingEnvironment();
    }
    LF_UseCurrentFogSettings();
}

// The golfer's first render pass, before the menu is drawn: on the screens that fade him he is drawn
// with his ball and copied into a texture, and the frame is cleared for the menu.
void FE_vRenderGolferAllPhase1(void) {
    if (gpCrAPState->pShown->bLoaded && gpCrAPState->bHidden == 0 && gpCrAPState->bDrawDisabled == 0
        && gbFEOffscreenBufferRender != 0) {
        gpCrAPState->bUnreadDrawnOffscreen = 1;
        FE_BeginRenderGolferPhase1_Empty();
        FE_ClearGolferFrame();
        FE_RenderGolfer(0);
        FEObj_ObjectRender(0);
        FE_DrawGolferAlphaMask();
        FE_CopyGolferToTexture();
        FE_ClearGolferFrame();
    }
}

// The second pass, over the finished menu: the copy of him from the first pass, or on the other
// screens the golfer and his ball themselves.
void FE_vRenderGolferAllPhase2(void) {
    if (gpCrAPState->pShown->bLoaded && gpCrAPState->bHidden == 0 && gpCrAPState->bDrawDisabled == 0) {
        if (gbFEOffscreenBufferRender != 0) {
            FE_DrawGolferTexture();
            return;
        }
        gpCrAPState->bUnreadDrawnOffscreen = 0;
        FE_RenderGolfer(0);
        FEObj_ObjectRender(0);
    }
}

static void FE_BeginRenderGolferPhase1_Empty(void) {
}

// Clears the whole frame to transparent black and its depth to the farthest.
static void FE_ClearGolferFrame(void) {
    f32 aVerts[8] = { 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    f32 vColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    DS_vEnableZBufferUpdate(1);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_ALL, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    PR_vSetCurrentUsage(PR_USAGE_2D);
    PR_vSetCurrentColor(vColor);
    RenderState_SetDrawFlags(0);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aVerts, NULL, NULL, 2);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_Flush();
}

// Draws the golfer's copy where it was taken from, faded by fAlpha.
static void FE_DrawGolferTexture(void) {
    f32 aVerts[8] = { 0.25f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f };
    f32 vColor[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
    f32 aTexCoords[8] = { 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };

    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_SetConstantAlphaOn(0);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    PR_vSetCurrentUsage(PR_USAGE_2D);
    vColor[3] = gpCrAPState->fAlpha;
    PR_vSetCurrentColor(vColor);
    RenderView_SetViewport(0.0f, 0.0f, 1.0f, 1.0f);
    RenderState_SetTexture(&gFEScreenCopyTex);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aVerts, NULL, aTexCoords, 2);
    RenderView_SetScreenSize(SCREEN_WIDTH, SCREEN_HEIGHT, 1.0f, 1.0f);
    RenderState_Flush();
}

// Cuts the golfer out for his copy: the frame's alpha becomes half where he was drawn and zero where
// the depth is still the cleared one.
static void FE_DrawGolferAlphaMask(void) {
    f32 aFarVerts[8] = { 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    f32 aNearVerts[8] = { 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f };
    f32 vHalfAlpha[4] = { 0.0f, 0.0f, 0.0f, 0.5f };
    f32 vNoAlpha[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetConstantAlphaOn(0);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_ALPHA, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    PR_vSetCurrentUsage(PR_USAGE_2D);
    PR_vSetCurrentColor(vHalfAlpha);
    RenderState_SetDrawFlags(0);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aNearVerts, NULL, NULL, 2);
    PR_vSetCurrentColor(vNoAlpha);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    RenderState_Flush();
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aFarVerts, NULL, NULL, 2);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    DS_vEnableZBufferUpdate(1);
    RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                 DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_Flush();
}

static void FE_CopyGolferToTexture(void) {
    GXPixModeSync();
    GXSetTexCopySrc(FE_GOLFER_COPY_LEFT, 0, FE_GOLFER_COPY_WIDTH, FE_GOLFER_COPY_HEIGHT);
    GXSetTexCopyDst(FE_GOLFER_COPY_WIDTH, FE_GOLFER_COPY_HEIGHT, GX_TF_RGBA8, 0);
    GXCopyTex(GxUtil_GetScreenCopyPixels(), 0);
    GXPixModeSync();
    GXInvalidateTexAll();
}

// Draws the golfer shown, or only his club in the club close-up, and notes whom it drew for
// FE_vUpdateGolferAll. In the ball close-up he is left out. bOffscreen would draw into the offscreen
// surface instead of the frame; both passes give 0.
static void FE_RenderGolfer(u8 bOffscreen) {
    if (gbFEGolferEnabled == 0) {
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
        if (bOffscreen) {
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
        if (gpCrAPState->nScreenKind == CRAP_SCREEN_EDIT) {
            RenderState_SetScissor(0, 0, SCREEN_WIDTH, (f32)SCREEN_HEIGHT * gFECrAPScissorHeight);
        }
        RenderState_Flush();
        if (gpCrAPState->nRenderState == CRAP_RENDER_GOLFER) {
            CharacterRender_DrawParts(gpCrAPState->pShown->pChar);
        } else if (gpCrAPState->nRenderState == CRAP_RENDER_CLUBS) {
            CharacterRender_DrawClubParts(gpCrAPState->pShown->pChar);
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

// Sets the golfer shown up for the kind of screen that is up, when he has just loaded or the kind has
// changed: facing front and playing a clip, with the club that clip is for. On the create-a-player
// screen that is an idle clip and he holds the driver.
static void FE_SetupCharState(void) {
    TSkeletonAnimation* pClip;
    int i;

    gpCrAPState->pShown->nSetupKind = gpCrAPState->nScreenKind;
    gpCrAPState->nRenderState = CRAP_RENDER_GOLFER;
    gpCrAPState->bTempRenderState = 0;
    gpCrAPState->nTexSwapState = CRAP_TEXSWAP_DONE;
    gpCrAPState->bDelayTexSwap = 0;
    gpCrAPState->bUnreadNewTextures = 0;
    gpCrAPState->bClubStatesAllowed = 1;
    switch (gpCrAPState->nScreenKind) {
    case CRAP_SCREEN_CYCLE:
        gpCrAPState->fFacing = 0.0f;
        gpCrAPState->fTargetFacing = 0.0f;
        CharacterState_ResetMorphState(gpCrAPState->pShown->pChar, 1);
        CharacterState_SetMorphState(gpCrAPState->pShown->pChar, CHARMORPH_RANDOM_0);
        Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_WEDGE);
        pClip = Character_PickClip(gpCrAPState->pShown->pChar, FESKA_DISPLAY, SKAEMOTION_NEUTRAL, NULL);
        Character_PlayClip(gpCrAPState->pShown->pChar, pClip, 1, 0.0f);
        for (i = 0; i < CLUBCLASS_NUM; i++) {
            if (pClip->uClubBoneId == gClubBoneIds[i]) {
                break;
            }
        }
        if (i == CLUBCLASS_NUM) {
            i = CLUBCLASS_DRIVER;
        }
        Character_SelectClub(gpCrAPState->pShown->pChar, i);
        Character_SetOrientation(gpCrAPState->pShown->pChar, gpCrAPState->fFacing);
        gpCrAPState->bPinnedToSpot = 1;
        gpCrAPState->bCycleGolfers = 1;
        gpCrAPState->bUnread1 = 1;
        gpCrAPState->bDimmed = 0;
        break;
    case CRAP_SCREEN_DIMMABLE:
    case CRAP_SCREEN_NO_RELOAD:
        gpCrAPState->fFacing = 0.0f;
        gpCrAPState->fTargetFacing = 0.0f;
        FE_CRAPSetHandednessForScreen(FE_GetCurrentProfile()->choices.bLeftHanded);
        CharacterState_ResetMorphState(gpCrAPState->pShown->pChar, 1);
        CharacterState_SetMorphState(gpCrAPState->pShown->pChar, CHARMORPH_RANDOM_0);
        Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_IRON_3);
        pClip = Character_PickClip(gpCrAPState->pShown->pChar, FESKA_DISPLAY, SKAEMOTION_NEUTRAL, NULL);
        Character_PlayClip(gpCrAPState->pShown->pChar, pClip, 1, 0.0f);
        for (i = 0; i < CLUBCLASS_NUM; i++) {
            if (pClip->uClubBoneId == gClubBoneIds[i]) {
                break;
            }
        }
        if (i == CLUBCLASS_NUM) {
            i = CLUBCLASS_DRIVER;
        }
        Character_SelectClub(gpCrAPState->pShown->pChar, i);
        Character_SetOrientation(gpCrAPState->pShown->pChar, gpCrAPState->fFacing);
        gpCrAPState->bPinnedToSpot = 0;
        gpCrAPState->bCycleGolfers = 0;
        gpCrAPState->bUnread1 = 0;
        break;
    case CRAP_SCREEN_EDIT:
        gpCrAPState->bDelayTexSwap = 1;
        gpCrAPState->fTexSwapDelay = 0.0f;
        gpCrAPState->bPinnedToSpot = 0;
        gpCrAPState->bCycleGolfers = 0;
        gpCrAPState->bUnread1 = 0;
        gpCrAPState->nIdleCount = 0;
        gpCrAPState->nClub = CLUBCLASS_DRIVER;
        gpCrAPState->nTempClub = -1;
        gpCrAPState->szQueuedAnim[0] = '\0';
        gpCrAPState->szQueuedShot[0] = '\0';
        gpCrAPState->bFadeAtEnd = 0;
        gpCrAPState->nQueuedState = CRAP_QUEUE_NONE;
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
    case CRAP_SCREEN_PLAIN:
        gpCrAPState->fFacing = 0.0f;
        gpCrAPState->fTargetFacing = 0.0f;
        CharacterState_ResetMorphState(gpCrAPState->pShown->pChar, 1);
        CharacterState_SetMorphState(gpCrAPState->pShown->pChar, CHARMORPH_RANDOM_0);
        Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_IRON_3);
        pClip = Character_PickClip(gpCrAPState->pShown->pChar, FESKA_DISPLAY, SKAEMOTION_NEUTRAL, NULL);
        Character_PlayClip(gpCrAPState->pShown->pChar, pClip, 1, 0.0f);
        for (i = 0; i < CLUBCLASS_NUM; i++) {
            if (pClip->uClubBoneId == gClubBoneIds[i]) {
                break;
            }
        }
        if (i == CLUBCLASS_NUM) {
            i = CLUBCLASS_DRIVER;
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

// Runs before the golfer's bones are worked out (TCharacter.pfnPreBones). On CRAP_SCREEN_CYCLE his
// hips are kept over his spot, however the clip moves him, and a club the clip places
// (CHARACTER_CLUB_ON_ORIGIN) and the ball in his hand are shifted with them.
static void FE_CharPositionOverwrite(void) {
    f32 clubPos[4];
    f32 ballPos[4];
    TSkeleton* pSkeleton;
    TBone* waistBone;
    TBone* clubBone;
    TBone* ballBone;
    u8 ballExists;

    pSkeleton = gpCrAPState->pShown->pChar->pSkeleton;
    waistBone = &pSkeleton->pBones[SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_ROOT)];
    clubBone = &pSkeleton->pBones[SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_IGDRIVER)];
    SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_GBALL1);  // the bone found is not used
    ballExists = Character_IsHoldingBall(gpCrAPState->pShown->pChar);
    if (gpCrAPState->bPinnedToSpot == 0) {
        return;
    }
    if (ballExists) {
        ballBone = &pSkeleton->pBones[SKEL_GetBoneIDIndex(pSkeleton, SKEL_BONE_GBALL1)];
    }
    if (gpCrAPState->pShown->pChar->uCharFlags & CHARACTER_CLUB_ON_ORIGIN) {
        LLMath_Subtract(clubBone->vLocalPos, waistBone->vLocalPos, clubPos);
    }
    if (ballExists) {
        LLMath_Subtract(ballBone->vLocalPos, waistBone->vLocalPos, ballPos);
    }
    if (gpCrAPState->pShown->pChar->uCharFlags & CHARACTER_CLUB_ON_ORIGIN) {
        clubBone->vLocalPos[0] -= clubBone->vLocalPos[0];
        clubBone->vLocalPos[2] -= clubBone->vLocalPos[2];
        clubBone->vLocalPos[3] -= clubBone->vLocalPos[3];
    }
    if (ballExists) {
        ballBone->vLocalPos[0] -= ballBone->vLocalPos[0];
        ballBone->vLocalPos[2] -= ballBone->vLocalPos[2];
        ballBone->vLocalPos[3] -= ballBone->vLocalPos[3];
    }
    waistBone->vLocalPos[0] -= waistBone->vLocalPos[0];
    waistBone->vLocalPos[2] -= waistBone->vLocalPos[2];
    waistBone->vLocalPos[3] -= waistBone->vLocalPos[3];
    if (gpCrAPState->pShown->pChar->uCharFlags & CHARACTER_CLUB_ON_ORIGIN) {
        clubBone->vLocalPos[0] += clubPos[0];
        clubBone->vLocalPos[2] += clubPos[2];
        clubBone->vLocalPos[3] += clubPos[3];
    }
    if (ballExists) {
        ballBone->vLocalPos[0] += ballPos[0];
        ballBone->vLocalPos[2] += ballPos[2];
        ballBone->vLocalPos[3] += ballPos[3];
    }
}

// Sets the menu golfer up when the front end starts.
void FE_vInitFECharModule(void) {
    Character_RegisterGolferStreamClientFE();
    FE_CharMgrInit();
    FE_InitGolferTextures();
}

// Sets up the textures the golfer is copied through: when the front end starts, again after a movie
// and when the front end's interface is loaded.
void FE_InitGolferTextures(void) {
    GxUtil_InitTexture(&gFEUnreadBufferTextures[0], FE_GOLFER_COPY_WIDTH, FE_GOLFER_COPY_HEIGHT,
                       gDispImageBuffers[0], NULL, GX_TF_RGBA8, GX_TL_IA8, GX_CLAMP, GX_CLAMP);
    GxUtil_InitTexture(&gFEUnreadBufferTextures[1], FE_GOLFER_COPY_WIDTH, FE_GOLFER_COPY_HEIGHT,
                       gDispImageBuffers[1], NULL, GX_TF_RGBA8, GX_TL_IA8, GX_CLAMP, GX_CLAMP);
    GxUtil_InitTexture(&gFEScreenCopyTex, FE_GOLFER_COPY_WIDTH, FE_GOLFER_COPY_HEIGHT,
                       GxUtil_GetScreenCopyPixels(), NULL, GX_TF_RGBA8, GX_TL_IA8, GX_CLAMP, GX_CLAMP);
}

void FE_lite_vRegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('LITE', FE_lite_vStreamCallback);
}

// The 'LITE' stream handler: the lights of the file, which is little-endian, become the characters'.
static void FE_lite_vStreamCallback(TStreamData* xpStreamData_p) {
    SwapField lightHeaderDef[] = {
        { 4, 4 },                                           // nLights
        { 12, 4 },
    };
    SwapField lightElemDef[] = {
        { 1, 1 },                                           // nType
        { 15, 1 },
        { 16, 4 },                                          // vColor
        { 16, 4 },                                          // vDirection
    };
    void* src;
    void* dest;

    gpFEGolferLights = Circular_MemAllocFunc(xpStreamData_p->uSize, MEMTYPE_LOW, 16, "FEgolferanim.c", 3143);
    src = xpStreamData_p->pData;
    dest = gpFEGolferLights;
    ByteSwap_Records(&src, &dest,
                     lightHeaderDef, sizeof(lightHeaderDef) / sizeof(lightHeaderDef[0]), 1);
    ByteSwap_Records(&src, &dest,
                     lightElemDef, sizeof(lightElemDef) / sizeof(lightElemDef[0]),
                     gpFEGolferLights->nLights);
    LF_vSetCurrentLightFogEnvironment(LF_ENV_CHARACTERS);
    LF_vSetLightingEnvironment(gpFEGolferLights);
    LF_ResetCurrentFogSettings();
    Circular_MemFreeFunc(xpStreamData_p);
}

// Drops the golfer loaded for the menus: what is loading is given up, and FE_vFreeUnusedCharacters
// frees him once the loader is idle. Then he is loaded again, except on CRAP_SCREEN_CYCLE, where the
// next golfer of gFEGolferCycle is, and on CRAP_SCREEN_NO_RELOAD, where nobody is.
void FE_vClearGolferCache(void) {
    gpCrAPState->bClearCache = 1;
    FE_StreamInterruptState();
    FE_StreamSetNextState(FESTREAM_IDLE);
    gpCrAPState->nUnreadLoads = 0;
    gpCrAPState->pShown->bLoaded = 0;
    if (gpCrAPState->nScreenKind == CRAP_SCREEN_CYCLE) {
        gpCrAPState->aGolfer[0].nGolferId
                = gFEGolferCycle[gpCrAPState->nCycleRow][gpCrAPState->nCycleColumn % FE_NUM_CYCLE_COLUMNS];
        gpCrAPState->nCycleColumn++;
        if (gpCrAPState->nCycleColumn >= FE_NUM_CYCLE_COLUMNS) {
            gpCrAPState->nCycleColumn = 0;
            gpCrAPState->nCycleRow++;
            if (gpCrAPState->nCycleRow >= FE_NUM_CYCLE_ROWS) {
                gpCrAPState->nCycleRow = 0;
            }
        }
    } else if (gpCrAPState->nScreenKind == CRAP_SCREEN_NO_RELOAD) {
        gpCrAPState->aGolfer[0].nGolferId = -1;
    }
}

// Marks every golfer to be freed and the one shown not loaded.
void FE_vExecuteClearGolferCache(void) {
    int i;

    for (i = 0; i < CRAP_NUM_GOLFERS; i++) {
        gpCrAPState->aGolfer[i].bFree = 1;
        if (gpCrAPState->pShown != NULL) {
            gpCrAPState->pShown->bLoaded = 0;
        }
    }
}

// Frees the golfer marked to be freed, once the loader is idle and he is no longer shown as loaded;
// run each front-end frame. A cache clear that is waiting is only turned into that mark here.
void FE_vFreeUnusedCharacters(void) {
    int charI;

    if (FE_StreamGetCurrentState() == FESTREAM_IDLE) {
        if (gpCrAPState->bClearCache && FE_StreamGetCurrentState() == FESTREAM_IDLE) {
            FE_vExecuteClearGolferCache();
            gpCrAPState->bClearCache = 0;
            return;
        }
        for (charI = 0; charI < CRAP_NUM_GOLFERS; charI++) {
            if (gpCrAPState->aGolfer[charI].bFree
                && (gpCrAPState->pShown->bLoaded == 0 || &gpCrAPState->aGolfer[charI] != gpCrAPState->pShown)
                && (FE_StreamGetCurrentState() == FESTREAM_IDLE
                    || &gpCrAPState->aGolfer[charI] != gpCrAPState->pLoadingGolfer)) {
                if (gpCrAPState->aGolfer[charI].pChar != NULL) {
                    DL_vWaitForEndOfDrawing();
                    Character_Free(gpCrAPState->aGolfer[charI].pChar);
                }
                gpCrAPState->aGolfer[charI].bLoaded = 0;
                gpCrAPState->aGolfer[charI].bFree = 0;
                gpCrAPState->aGolfer[charI].pChar = NULL;
            }
        }
    }
}

// Whether a slot other than pGolfer's holds golfer nGolfer or is loading him. The game has one slot, so
// none does.
static u8 FE_IsGolferInOtherSlot(int nGolfer, CrAPGolfer* pGolfer) {
    int i;

    for (i = 0; i < CRAP_NUM_GOLFERS; i++) {
        if (&gpCrAPState->aGolfer[i] != pGolfer
            && ((gpCrAPState->aGolfer[i].nGolferId == nGolfer && gpCrAPState->aGolfer[i].bLoaded)
                || gpCrAPState->aGolfer[i].nStreamedId == nGolfer)) {
            return 1;
        }
    }
    return 0;
}

// Makes profile nProfile's created golfer left- or right-handed.
void FE_SetProfileLeftHanded(int nProfile, int bLeftHanded) {
    gpSaveData[nProfile].choices.bLeftHanded = bLeftHanded;
}

// Starts the create-a-player golfer's next animation and its camera shot (blend: blended in, else cut
// to): his close-up's idle clip in a club or ball close-up, his current clip again while repeats are
// left, else an idle clip. After a run of clips comes a special one, looked up under the putter; except
// in the face shot he turns to the front for it and the pad is locked. Swings are played in the
// profile's hand, all else right-handed.
static void FE_vLoadNextCrAPAnim(u8 blend) {
    CameraController_t* pView;
    TSkeletonAnimation* pClip;

    pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());
    if (gpCrAPState->pShown == NULL || gpCrAPState->pShown->pChar == NULL) return;
    if (gpCrAPState->nRenderState != CRAP_RENDER_GOLFER) {
        if (gpCrAPState->nRenderState == CRAP_RENDER_CLUBS) {
            Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_DRIVER);
        } else {
            Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_PUTTER);
        }
        pClip = Character_PickClip(gpCrAPState->pShown->pChar, FESKA_CLOSE_UP_IDLE, SKAEMOTION_NEUTRAL, NULL);
        gpCrAPState->szCurAnim[0] = '\0';
        Character_PlayClip(gpCrAPState->pShown->pChar, pClip, !blend, 0.5f);
        Character_SelectClub(gpCrAPState->pShown->pChar, gpCrAPState->nClub);
        if (gpCrAPState->nRenderState == CRAP_RENDER_CLUBS) {
            GolfCamera_SwitchCrAPCamera(pView, NULL, CRAP_CAMERA_CLUBS, blend, 0, 0);
            return;
        }
        GolfCamera_SwitchCrAPCamera(pView, NULL, CRAP_CAMERA_BALL, blend, 0, 0);
        return;
    }
    if (gpCrAPState->nIdleCount == FE_IDLE_COUNT_SPECIAL && gpCrAPState->bZoom == 0) {
        Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_PUTTER);
        gpCrAPState->nIdleCount = -1;
        if (gpCrAPState->nCamIdleState == CRAP_CAMERA_IDLE
            || gpCrAPState->nCamIdleState == CRAP_CAMERA_IDLE_2) {
            gpCrAPState->bPadLocked = 1;
            FE_SetCrapRotation(0.0f, 1);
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
        if (!Character_IsLeftHanded(gpCrAPState->pShown->pChar)
            && FE_GetCurrentProfile()->choices.bLeftHanded != 0) {
            FE_SetCrapRotation(PI, 0);
        }
        FE_CRAPSetHandednessForScreen(FE_GetCurrentProfile()->choices.bLeftHanded);
    } else {
        if (Character_IsLeftHanded(gpCrAPState->pShown->pChar)) {
            FE_SetCrapRotation(0.0f, 0);
        }
        FE_CRAPSetHandednessForScreen(0);
    }
    gpCrAPState->szCurAnim[0] = '\0';
    Character_PlayClip(gpCrAPState->pShown->pChar, pClip, !blend, 0.5f);
    Character_SelectClub(gpCrAPState->pShown->pChar, gpCrAPState->nClub);
    GolfCamera_SwitchCrAPCamera(pView, NULL, gpCrAPState->nCamIdleState, blend, gpCrAPState->bZoom, 0);
}

// Picks an idle clip to go with the camera's idle state.
static TSkeletonAnimation* FE_CrapGetIdleAnim(void) {
    if (gpCrAPState->nCamIdleState == CRAP_CAMERA_FACE) {
        return Character_PickClip(gpCrAPState->pShown->pChar, FESKA_FACE_IDLE, SKAEMOTION_NEUTRAL, NULL);
    }
    if (gpCrAPState->nCamIdleState == CRAP_CAMERA_IDLE_2) {
        return Character_PickClip(gpCrAPState->pShown->pChar, FESKA_IDLE_2, SKAEMOTION_NEUTRAL, NULL);
    }
    return Character_PickClip(gpCrAPState->pShown->pChar, FESKA_IDLE, SKAEMOTION_NEUTRAL, NULL);
}

// Turns the golfer by rotationAmount radians, and a step of 0.05 the short way round towards where
// FE_SetCrapRotation has him face.
static void FE_RotateCrAPModel(f32 rotationAmount) {
    f32 diff;

    gpCrAPState->fFacing += rotationAmount;
    gpCrAPState->fTargetFacing += rotationAmount;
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
    diff = fabsf(gpCrAPState->fTargetFacing - gpCrAPState->fFacing);
    if (diff < 2.0f * PI - diff) {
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

// Drops the zoom, leaving the camera where it is until its next switch.
void FE_ResetCrAPZoom(void) {
    gpCrAPState->bZoom = 0;
}

// Moves the camera in on the golfer or back out, when that is a change.
static void FE_ZoomCrAPModel(u8 zoom) {
    CameraController_t* pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());

    if (zoom) {
        if (gpCrAPState->bZoom != 1) {
            gpCrAPState->bZoom = 1;
            GolfCamera_SwitchCrAPCamera(pView, NULL, gpCrAPState->nCamIdleState, 1, gpCrAPState->bZoom, 1);
        }
    } else if (gpCrAPState->bZoom != 0) {
        gpCrAPState->bZoom = 0;
        GolfCamera_SwitchCrAPCamera(pView, NULL, gpCrAPState->nCamIdleState, 1, gpCrAPState->bZoom, 1);
    }
}

// Turns the golfer to face rotAmount radians round from the front: bit by bit (blend), or at once.
void FE_SetCrapRotation(f32 rotAmount, u8 blend) {
    if (blend) {
        gpCrAPState->fTargetFacing = rotAmount;
        return;
    }
    gpCrAPState->fFacing = rotAmount;
    gpCrAPState->fTargetFacing = rotAmount;
    if (gpCrAPState->pShown->pChar != NULL) {
        Character_SetOrientation(gpCrAPState->pShown->pChar, gpCrAPState->fFacing);
    }
}

void FE_OnGolferHiddenChanged_Empty(void) {
}

// Has the golfer drawn by way of a texture, so that he can be faded as a whole, or straight into the
// frame. The menus turn it on for CRAP_SCREEN_CYCLE only.
void FE_SetOffscreenBufferRender(u8 bOn) {
    gbFEOffscreenBufferRender = bOn;
}

// Sets the create-a-player camera's idle state. On a change an idle clip is queued, in place of any
// animation still waiting to start; it is picked before the change, so it goes with the old state.
void FE_SetCrAPCameraIdleState(FE_eCrAPCameraState state) {
    TSkeletonAnimation* pClip;

    if (state != gpCrAPState->nCamIdleState) {
        pClip = FE_CrapGetIdleAnim();
        if (pClip != NULL) {
            if (gpCrAPState->nQueuedState != CRAP_QUEUE_FADE_OUT
                && gpCrAPState->nQueuedState != CRAP_QUEUE_WAITING) {
                FE_QueueCrAPAnim(pClip->szName, NULL, 0, 0);
                FE_SetDelayTextureSwap(0, 0.0f);
                gpCrAPState->nUnlockState = CRAP_QUEUE_PLAYING;
            } else {
                strncpy(gpCrAPState->szQueuedAnim, pClip->szName, sizeof(gpCrAPState->szQueuedAnim));
                gpCrAPState->nUnlockState = CRAP_QUEUE_PLAYING;
            }
        }
        gpCrAPState->szQueuedShot[0] = '\0';
    }
    gpCrAPState->nCamIdleState = state;
}

// Whether the menu golfer's character has been made.
u8 FE_HasGolferCharacter(void) {
    if (gpCrAPState->pShown != NULL && gpCrAPState->pShown->pChar != NULL) {
        return 1;
    }
    return 0;
}

// Whether the golfer shown has his textures and can be drawn.
u8 FE_IsGolferReady(void) {
    return gpCrAPState->pShown->bLoaded != 0;
}

// Plays animation anim on the create-a-player golfer, with camera shot camera or else the one for what
// the screen shows; blend: blended in, else cut to. The female created golfer takes her own version of
// a clip she has not got by that name. Swings are played in the profile's hand, all else right-handed.
// Returns 1 when it started. While asset animations are off the camera is left alone too.
u8 FE_vTriggerCrAPAnimAndCamera(char* anim, char* camera, u8 blend) {
    char szName[0x20];
    CameraController_t* pView;
    TSkeletonAnimation* pClip;

    pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());
    if (!FE_CrAP_GetTriggerAnims()) {
        return 0;
    }
    if (gpCrAPState->nRenderState == CRAP_RENDER_CLUBS) {
        GolfCamera_SwitchCrAPCamera(pView, camera, CRAP_CAMERA_CLUBS, blend, 0, 0);
    } else if (gpCrAPState->nRenderState == CRAP_RENDER_BALL) {
        GolfCamera_SwitchCrAPCamera(pView, camera, CRAP_CAMERA_BALL, blend, 0, 0);
    } else {
        GolfCamera_SwitchCrAPCamera(pView, camera, gpCrAPState->nCamIdleState, blend, gpCrAPState->bZoom, 0);
    }
    if (gpCrAPState->pShown != NULL && gpCrAPState->pShown->pChar != NULL && anim != NULL) {
        strncpy(szName, anim, sizeof(szName));
        szName[sizeof(szName) - 1] = '\0';
        pClip = SKALIB_FindClipByName(gpCrAPState->pShown->pChar->pLib, szName);
        if (pClip == NULL && gpCrAPState->pShown->pChar->nGolferId == CREATED_GOLFER_MODEL_FEMALE
            && szName != NULL && szName[0] != '\0') {
            szName[0] = 'f';
            pClip = SKALIB_FindClipByName(gpCrAPState->pShown->pChar->pLib, szName);
        }
        if (pClip == NULL) {
            return 0;
        }
        if (pClip->pSwingProfile != NULL) {
            if (!Character_IsLeftHanded(gpCrAPState->pShown->pChar)
                && FE_GetCurrentProfile()->choices.bLeftHanded != 0) {
                FE_SetCrapRotation(PI, 0);
            }
            FE_CRAPSetHandednessForScreen(FE_GetCurrentProfile()->choices.bLeftHanded);
        } else {
            if (Character_IsLeftHanded(gpCrAPState->pShown->pChar)) {
                FE_SetCrapRotation(0.0f, 0);
            }
            FE_CRAPSetHandednessForScreen(0);
        }
        Character_PlayClip(gpCrAPState->pShown->pChar, pClip, !blend, 0.5f);
        strcpy(gpCrAPState->szCurAnim, anim);
        gpCrAPState->nIdleCount = 0;
        return 1;
    }
    return 0;
}

// The name of the animation last started for an asset or from the queue, or NULL once
// FE_vLoadNextCrAPAnim has started another.
char* FE_GetCurrentAnimName(void) {
    if (gpCrAPState->szCurAnim[0] == '\0') {
        return NULL;
    }
    return gpCrAPState->szCurAnim;
}

// Has the golfer hold club class club from now on, and drops a temporary one.
void FE_SetCrapClub(int club) {
    gpCrAPState->nClub = club;
    gpCrAPState->nTempClub = -1;
    Character_SelectClub(gpCrAPState->pShown->pChar, gpCrAPState->nClub);
}

// Has the golfer hold club class club while the queued animation plays.
void FE_SetTempCrapClub(int club) {
    gpCrAPState->nTempClub = club;
}

// Queues anim (NULL: drops the one queued) with camera shot camera, or else the one for what the screen
// shows. It starts in half a second, or with waitForFinish near the current one's end; the pad is
// locked until it has played. bFade: fAlpha goes down at its end and back up.
void FE_QueueCrAPAnim(char* anim, char* camera, s8 bFade, u8 waitForFinish) {
    if (anim == NULL) {
        gpCrAPState->szQueuedAnim[0] = '\0';
        gpCrAPState->nQueuedState = CRAP_QUEUE_NONE;
    } else {
        strncpy(gpCrAPState->szQueuedAnim, anim, sizeof(gpCrAPState->szQueuedAnim));
        gpCrAPState->fFadeOutTime = 0.5f;
        if (waitForFinish) {
            gpCrAPState->nQueuedState = CRAP_QUEUE_WAITING;
        } else {
            gpCrAPState->nQueuedState = CRAP_QUEUE_FADE_OUT;
        }
        gpCrAPState->bPadLocked = 1;
        gpCrAPState->nUnlockState = CRAP_QUEUE_FADE_IN;
    }
    if (camera == NULL) {
        gpCrAPState->szQueuedShot[0] = '\0';
    } else {
        strncpy(gpCrAPState->szQueuedShot, camera, sizeof(gpCrAPState->szQueuedShot));
    }
    gpCrAPState->bFadeAtEnd = bFade;
}

// How many more times the current animation plays before an idle one.
void FE_SetAnimRepeatCount(int nCount) {
    gpCrAPState->nAnimRepeats = nCount;
}

// Cuts to the golfer's next animation now and drops the repeats left and the queued animation.
void FE_RestartCrAPAnim(void) {
    FE_vLoadNextCrAPAnim(0);
    gpCrAPState->nAnimRepeats = 0;
    gpCrAPState->nQueuedState = CRAP_QUEUE_NONE;
}

// Has the create-a-player screen show the golfer, his club or the ball, and on a change cuts to the
// animation and camera shot for it. Nothing while asset animations are off.
void FE_SetCrapRenderState(FE_eCrapRenderState eState) {
    int nOldState;

    if (FE_CrAP_GetTriggerAnims()) {
        nOldState = gpCrAPState->nRenderState;
        gpCrAPState->nRenderState = eState;
        gpCrAPState->nTempRenderState = CRAP_RENDER_GOLFER;
        gpCrAPState->bTempRenderState = 0;
        if (nOldState != gpCrAPState->nRenderState) {
            FE_ResetCrAPZoom();
            FE_vLoadNextCrAPAnim(0);
        }
    }
}

// Has the screen show eState while the queued animation plays; the golfer comes back after it. Nothing
// while asset animations are off.
void FE_SetTempCrapRenderState(FE_eCrapRenderState eState) {
    if (FE_CrAP_GetTriggerAnims()) {
        gpCrAPState->nTempRenderState = eState;
        gpCrAPState->bTempRenderState = 1;
    }
}

void FE_SetTextureSwapState(FE_CrapTextureSwap_e swapState) {
    gpCrAPState->nTexSwapState = swapState;
}

u8 FE_IsTextureSwapDone(void) {
    return gpCrAPState->nTexSwapState == CRAP_TEXSWAP_DONE;
}

u8 FE_GetDelayTextureSwap(void) {
    return gpCrAPState->bDelayTexSwap;
}

// delay: new textures wait for the queued animation and are switched in time seconds into it, so that
// it shows the change; otherwise they are switched in as soon as they have loaded. Returns the old
// setting.
u8 FE_SetDelayTextureSwap(u8 delay, f32 time) {
    u8 old = gpCrAPState->bDelayTexSwap;

    gpCrAPState->bDelayTexSwap = delay;
    gpCrAPState->fTexSwapDelay = time;
    return old;
}

// Has logo texName put on the ball when the next queued animation that shows the ball starts.
void FE_QueueBallChange(char* texName) {
    if (texName == NULL) {
        gpCrAPState->szQueuedBall[0] = '\0';
        return;
    }
    strncpy(gpCrAPState->szQueuedBall, texName, sizeof(gpCrAPState->szQueuedBall));
}

FE_eCrapRenderState FE_GetCrapRenderState(void) {
    return gpCrAPState->nRenderState;
}

// Plays the close-up idle clip kept under the wedge, when a new club goes on in the club close-up.
void FE_RestartClubIdleAnim(void) {
    TSkeletonAnimation* pClip;

    Character_SelectClub(gpCrAPState->pShown->pChar, CLUBCLASS_WEDGE);
    pClip = Character_PickClip(gpCrAPState->pShown->pChar, FESKA_CLOSE_UP_IDLE, SKAEMOTION_NEUTRAL, NULL);
    if (pClip != NULL) {
        Character_PlayClip(gpCrAPState->pShown->pChar, pClip, 0, 0.5f);
    }
    Character_SelectClub(gpCrAPState->pShown->pChar, gpCrAPState->nClub);
}

// Notes that the golfer has new textures. Nothing reads it.
void FE_SetNewTexturesFlag(u8 bNew) {
    gpCrAPState->bUnreadNewTextures = bNew;
}

// Makes the golfer shown left- or right-handed, if he is a created one.
static void FE_CRAPSetHandednessForScreen(u8 bLefty) {
    if (gpCrAPState->pShown != NULL && gpCrAPState->pShown->pChar != NULL) {
        if (gpCrAPState->pShown->pChar->nGolferId != CREATED_GOLFER_MODEL_MALE) {
            // fake match: a one-case switch, for a branch over a branch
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

// bAllowed 0: the next time the golfer is dressed his clubs are left as they are, which keeps a club
// the player has just put on. Character_SetClubStatesForCharacter sets it back to 1.
void FE_SetClubStatesAllowed(u8 bAllowed) {
    gpCrAPState->bClubStatesAllowed = bAllowed;
}

// Notes that new textures have loaded and wait to be switched in, or that they no longer do.
void FE_SetTextureSwapDue(u8 bDue) {
    gpCrAPState->bTexSwapDue = bDue;
}

u8 FE_IsTextureSwapDue(void) {
    return gpCrAPState->bTexSwapDue;
}

// The slider the player last moved (its asset ID): the golfer turns to the front for another one.
void FE_SetLastCrAPAsset(int lastCrapAssetUsed) {
    gpCrAPState->nLastAsset = lastCrapAssetUsed;
}

int FE_GetLastCrAPAsset(void) {
    return gpCrAPState->nLastAsset;
}

// The category of the last asset shown without queuing its animation: the golfer turns to the front for
// another one.
void FE_SetLastCrAPCategory(int lastCrapCategoryUsed) {
    gpCrAPState->nLastCategory = lastCrapCategoryUsed;
}

int FE_GetLastCrAPCategory(void) {
    return gpCrAPState->nLastCategory;
}

// Whether the menu golfer is updated and drawn this frame: he is loaded, and neither the menus nor a
// fade that closes them hide him.
u8 FE_IsGolferRenderAllowed(void) {
    u8 result = 0;

    if (gpCrAPState->pShown->bLoaded && gpCrAPState->bHidden == 0 && gpCrAPState->bDrawDisabled == 0
        && gbUICloseRequested == 0 && gUIState.bFadeToBlack == 0 && gUIState.bHideMenuGolfer == 0) {
        result = 1;
    }
    return result;
}

// After the last asset put on is undone: cuts to his next animation, with nothing queued or delayed.
void FE_ResetCrAPGolferFromPreview(void) {
    FE_QueueCrAPAnim(NULL, NULL, 0, 0);
    FE_vLoadNextCrAPAnim(0);
    FE_SetDelayTextureSwap(0, 0.0f);
}

static void FE_OpenGolferStream(void) {
    gpStreamManagerLists->nStream =
        Stream_OpenStreamFiles(&STREAM_LIST(STREAM_FILE_FECHAR));
}

static void FE_CloseGolferStream(void) {
    Stream_CloseStreamFile(gpStreamManagerLists->nStream);
}

// dest becomes src1 - src2 (x, y, z and w).
static asm void LLMath_Subtract(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 0, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 0, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 0, 0
    blr
}
