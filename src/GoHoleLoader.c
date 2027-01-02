// GoHoleLoader.c: loading a hole. A hole load is queued at the start of a round, after a hole's
// scorecard or for a disc swap. The game's outer loop (MA_vMain) then streams the hole's files in and
// sets the systems up for it, and closes the hole once its play ends.

#include "game.h"
#include "engine.h"
#include "golfer.h"
#include "character.h"
#include "camera.h"
#include "terrain.h"
#include "dynobj.h"
#include "breakline.h"
#include "greengrid.h"
#include "grassshader.h"
#include "shadow.h"
#include "sitdev.h"
#include "psmgr.h"
#include "ustream.h"
#include "holeloader.h"

HoleLoaderState  gHoleLoader;
HoleLoaderState* gpHoleLoader = &gHoleLoader;

static void HoleLoader_PreHoleInit(void);
static void HoleLoader_PostHoleInit(void);
static void HoleLoader_OnLoadQueuedHole_Empty(void);
static void HoleLoader_OnQueueNextHole_Empty(void);
static void HoleLoader_OnPreHoleInit_Empty(void);
static void HoleLoader_OnPostHoleInit_Empty(void);

// Loads the current hole if a load is queued. What streams in meanwhile is marked as the hole's
// (resources and textures), so that HoleLoader_CloseCurrentHole can free them.
void HoleLoader_vLoadQueuedHole(void) {
    HoleLoader_OnLoadQueuedHole_Empty();
    if (gpHoleLoader->bHoleQueued != 0) {
        HoleLoader_PreHoleInit();
        TG_vSetCurrentTextureGroupClass(TG_CLASS_HOLE);
        Resources_vSetCurrentResourceClass(RESOURCES_CLASS_HOLE);
        StreamManagerHole_RegisterStreamClients();
        StreamManagerHole_StreamFiles();
        StreamManagerHole_UnregisterStreamClients();
        TG_vSetCurrentTextureGroupClass(TG_CLASS_DEFAULT);
        Resources_vSetCurrentResourceClass(RESOURCES_CLASS_DEFAULT);
        gpHoleLoader->bHoleLoaded = 1;
        HoleLoader_PostHoleInit();
        gpHoleLoader->bHoleQueued = 0;
    }
}

void HoleLoader_QueueNextHole(void) {
    HoleLoader_OnQueueNextHole_Empty();
    gpHoleLoader->bHoleQueued = 1;
}

void HoleLoader_ResetQueueNextHole(void) {
    gpHoleLoader->bHoleQueued = 0;
}

// Before the hole's files: forgets the last hole's commentary zones and ball placement outline.
static void HoleLoader_PreHoleInit(void) {
    HoleLoader_OnPreHoleInit_Empty();
    SitDev_vInitBeforeHole();
    PlaceBall_ResetPBNetwork();
}

static void HoleLoader_PostHoleInit(void) {
    GR_vInitForHole();
    BreakLine_InitForHole();
    AI_InitForHole();
    Character_PreHoleInit();
    DynObj_InitForHole();
    Weather_StartForHole();
    GM_InitForHole();
    PsBallFx_InitForHole();
    UI_InitForHole_Empty();
    PostFx_Reset();
    Shadow_InitTexture();
    GolfCamera_ResetSpecialCameraStates();
    HoleLoader_OnPostHoleInit_Empty();
}

// Closes the hole: ends its weather, its break line and the players' boost displays. When a hole is
// loaded, clears away its grass, terrain, models, cameras, particle emitters and dynamic objects, then
// frees the textures and resources that streamed in with it.
void HoleLoader_CloseCurrentHole(void) {
    s32 i;

    Weather_StopForHole();
    BreakLine_CloseAfterHole();
    SW_vDeInitForHole();
    AnimStream_WaitForRead();
    if (gpHoleLoader->bHoleLoaded != 0) {
        Grass_DeInitForHole();
        Ter_DeInitForHole();
        DynObj_DeInitForHole();
        StaticCam_Reset();
        FstPart_FreeAllEmitters();
        for (i = 0; i < PS_NUM_KINDS; i++) {
            PsMgr_StopEffect(i);
        }
        Kernel_RemoveAllObjects();
        TG_vFreeClassTextureGroups(TG_CLASS_HOLE);
        Resources_DelAllClassResources(RESOURCES_CLASS_HOLE);
        gpHoleLoader->bHoleLoaded = 0;
    }
}

static void HoleLoader_OnLoadQueuedHole_Empty(void) {
}

static void HoleLoader_OnQueueNextHole_Empty(void) {
}

static void HoleLoader_OnPreHoleInit_Empty(void) {
}

static void HoleLoader_OnPostHoleInit_Empty(void) {
}
