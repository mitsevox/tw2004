// GoHoleLoader.c: loading a hole. The game queues a hole load (a new hole, a playoff, a disc swap);
// the main loop then closes the current hole, streams the new hole's files in and runs every
// system's per-hole set-up.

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
static void HoleLoader_OnLoadQueuedHole(void);
static void HoleLoader_OnQueueNextHole(void);
static void HoleLoader_OnPreHoleInit(void);
static void HoleLoader_OnPostHoleInit(void);

void HoleLoader_vLoadQueuedHole(void) {
    HoleLoader_OnLoadQueuedHole();
    if (gpHoleLoader->bHoleQueued != 0) {
        HoleLoader_PreHoleInit();
        fn_800106A0(1);
        Resources_vSetCurrentResourceClass(RESOURCES_CLASS_HOLE);
        StreamManagerHole_RegisterStreamClients();
        StreamManagerHole_StreamFiles();
        StreamManagerHole_UnregisterStreamClients();
        fn_800106A0(0);
        Resources_vSetCurrentResourceClass(RESOURCES_CLASS_DEFAULT);
        gpHoleLoader->bHoleLoaded = 1;
        HoleLoader_PostHoleInit();
        gpHoleLoader->bHoleQueued = 0;
    }
}

void HoleLoader_QueueNextHole(void) {
    HoleLoader_OnQueueNextHole();
    gpHoleLoader->bHoleQueued = 1;
}

void HoleLoader_ResetQueueNextHole(void) {
    gpHoleLoader->bHoleQueued = 0;
}

static void HoleLoader_PreHoleInit(void) {
    HoleLoader_OnPreHoleInit();
    SitDev_vInitBeforeHole();
    PlaceBall_ResetPBNetwork();
}

static void HoleLoader_PostHoleInit(void) {
    GR_vInitForHole();
    BreakLine_InitForHole();
    AI_TargetsInitForHole();
    Character_PreHoleInit();
    DynObj_InitForHole();
    Weather_StartForHole();
    GM_InitForHole();
    fn_800A2E68();
    UI_InitForHole();
    PostFx_Reset();
    fn_800B26DC();
    GolfCamera_ResetSpecialCameraStates();
    HoleLoader_OnPostHoleInit();
}

// Closes the hole: stops what runs on it, and when one is loaded, frees its terrain, objects and
// cameras and stops every weather effect.
void HoleLoader_CloseCurrentHole(void) {
    s32 i;

    Weather_StopForHole();
    BreakLine_CloseAfterHole();
    SW_vDeInitForHole();
    AnimStream_WaitForRead();
    if (gpHoleLoader->bHoleLoaded != 0) {
        Grass_DeInitForHole();
        Ter_UnloadHole();
        DynObj_DeInitForHole();
        StaticCam_Reset();
        fn_80098C28();
        for (i = 0; i < PS_NUM_KINDS; i++) {
            PsMgr_StopEffect(i);
        }
        Kernel_RemoveAllObjects();
        fn_80010608(1);
        Resources_DelAllClassResources(RESOURCES_CLASS_HOLE);
        gpHoleLoader->bHoleLoaded = 0;
    }
}

static void HoleLoader_OnLoadQueuedHole(void) {
}

static void HoleLoader_OnQueueNextHole(void) {
}

static void HoleLoader_OnPreHoleInit(void) {
}

static void HoleLoader_OnPostHoleInit(void) {
}
