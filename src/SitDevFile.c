// SitDevFile.c: loading the situation scripts, the hole stream's 'sscr' chunk: a header
// (SitDevHeader) and its tables of situations, actions, responses and names. The chunk is
// little-endian, so the first load byte-swaps the header and every table but the names in place.

#include "game_types.h"
#include "endian.h"
#include "sitdev.h"

#define SITDEV_NUM_HEADER_FIELDS    9
#define SITDEV_NUM_SITUATION_FIELDS 7
#define SITDEV_NUM_ACTION_FIELDS    5
#define SITDEV_NUM_RESPONSE_FIELDS  4

// The byte-swap layouts (ByteSwap_Records) of the header, a situation, an action and a response.
static SwapField gSitDevHeaderSwap[SITDEV_NUM_HEADER_FIELDS] = {
    {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4},
};
static SwapField gSitDevSituationSwap[SITDEV_NUM_SITUATION_FIELDS] = {
    {1, 1}, {1, 1}, {2, 2}, {12, 4}, {8, 1}, {16, 2}, {8, 2},
};
static SwapField gSitDevActionSwap[SITDEV_NUM_ACTION_FIELDS] = {
    {1, 1}, {1, 1}, {1, 1}, {1, 1}, {100, 2},
};
static SwapField gSitDevResponseSwap[SITDEV_NUM_RESPONSE_FIELDS] = {
    {1, 1}, {1, 1}, {2, 2}, {4, 4},
};

SitDevHeader* gpSitDevScripts;    // the loaded scripts; NULL until the first load and again after
                                  // SitDev_vCloseModule

static void SitDev_LoadScripts_Empty(void);
static void SitDev_SwapHeader(void);
static void BindHeader(SitDevHeader* pHeader);
static void SitDev_SwapTables(void);

// The handler of the hole stream's 'sscr' chunks. The first chunk of a round becomes the scripts;
// the data of a later one is not used. Every chunk makes new group flags, all clear.
void SitDev_LoadScripts(TStreamData* pStream) {
    SitDev_LoadScripts_Empty();
    gpSitDevData->pScriptObject = pStream;
    if (gpSitDevScripts == NULL) {
        gpSitDevScripts = (SitDevHeader*)pStream->pData;
        SitDev_SwapHeader();
        BindHeader(gpSitDevScripts);
        SitDev_SwapTables();
    }
    gpSitDevData->pGroupFlags = Circular_MemAllocFunc(gpSitDevScripts->nGroups, MEMTYPE_LOW, 16,
                                                      "SitDevFile.c", 105);
    SitDev_ClearGroupFlags();
}

static void SitDev_LoadScripts_Empty(void) {
}

// Turns the header's four table offsets, counted from the header's start, into pointers.
static void BindHeader(SitDevHeader* pHeader) {
    pHeader->pSituations = (Situation*)((u8*)pHeader->pSituations + (uptr)pHeader);
    pHeader->pActions = (Action*)((u8*)pHeader->pActions + (uptr)pHeader);
    pHeader->pResponses = (Response*)((u8*)pHeader->pResponses + (uptr)pHeader);
    pHeader->pNames = pHeader->pNames + (uptr)pHeader;
}

// Byte-swaps the scripts' header in place.
static void SitDev_SwapHeader(void) {
    void* pSrc = gpSitDevScripts;
    void* pDst = gpSitDevScripts;
    ByteSwap_Records(&pSrc, &pDst, gSitDevHeaderSwap, SITDEV_NUM_HEADER_FIELDS, 1);
}

// Byte-swaps the situations, the actions and the responses in place, then stores each situation's
// and response's source halfword back as its two bit-fields. The names stay as they are in the
// chunk: their call copies a single byte, into pDst itself.
static void SitDev_SwapTables(void) {
    void* pSrc;
    void* pDst;
    Situation* pSituation;
    Action* pAction;
    Response* pResponse;
    u32 i;
    u16 uRaw;

    if (gpSitDevScripts->nSituations != 0) {
        pSituation = gpSitDevScripts->pSituations;
        pSrc = pSituation;
        pDst = gpSitDevScripts->pSituations;
        ByteSwap_Records(&pSrc, &pDst, gSitDevSituationSwap, SITDEV_NUM_SITUATION_FIELDS,
                         gpSitDevScripts->nSituations);
    }
    if (gpSitDevScripts->nActions != 0) {
        pAction = gpSitDevScripts->pActions;
        pSrc = pAction;
        pDst = gpSitDevScripts->pActions;
        ByteSwap_Records(&pSrc, &pDst, gSitDevActionSwap, SITDEV_NUM_ACTION_FIELDS,
                         gpSitDevScripts->nActions);
    }
    if (gpSitDevScripts->nResponses != 0) {
        pResponse = gpSitDevScripts->pResponses;
        pSrc = pResponse;
        pDst = gpSitDevScripts->pResponses;
        ByteSwap_Records(&pSrc, &pDst, gSitDevResponseSwap, SITDEV_NUM_RESPONSE_FIELDS,
                         gpSitDevScripts->nResponses);
    }
    if (gpSitDevScripts->nNameWords != 0) {
        pSrc = gpSitDevScripts->pNames;
        pDst = gpSitDevScripts->pNames;
        BYTESWAP_SWAPDATA((u8**)&pSrc, (u8*)&pDst, 4, gpSitDevScripts->nNameWords * 4);
    }
    for (i = 0; i < gpSitDevScripts->nSituations; i++) {
        pSituation = &gpSitDevScripts->pSituations[i];
        uRaw = pSituation->source.uRaw;
        pSituation->source.s.nUnread = uRaw & 0x7FF;
        gpSitDevScripts->pSituations[i].source.s.nFileIndex = (uRaw >> 11) & 0x1F;
    }
    for (i = 0; i < gpSitDevScripts->nResponses; i++) {
        pResponse = &gpSitDevScripts->pResponses[i];
        uRaw = pResponse->source.uRaw;
        pResponse->source.s.nUnread = uRaw & 0x7FF;
        gpSitDevScripts->pResponses[i].source.s.nFileIndex = (uRaw >> 11) & 0x1F;
    }
}
