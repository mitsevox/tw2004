// skalib.c: the golfers' animation library: the 'SAL ' libraries and 'BNK ' clip banks of the three
// animation slots and each golfer's own overlay library. It merges them into banks that fit the memory,
// and picks the clip a golfer plays for an animation group, emotion, club class and key.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "endian.h"
#include "core/goaram.h"
#include "game/save.h"
#include "core/memcard.h"
#include "ustream.h"

TStreamData* gClipBankFiles[ANIM_SLOT_NUM];
u32          gClipBankAramSizes[ANIM_SLOT_NUM];
u32          gClipBankAram[ANIM_SLOT_NUM];
LibSlot      gLibSlots[ANIM_SLOT_NUM];
TSKALibrary* gBankLibs[ANIM_SLOT_NUM];
TSKABank*    gClipBanks[ANIM_SLOT_NUM];
SlotStats    gUnreadClipBankStats[ANIM_SLOT_NUM];
u8           gSKAAram8BitFrameSpace[SKALIB_FRAME_SPACE_BYTES];
u8           gSKAAram16BitFrameSpace[SKALIB_FRAME_SPACE_BYTES];
u8           gSKAAramRangesSpace[SKALIB_KEY_SPACE_BYTES];
u8           gSKAAramKeysSpace[SKALIB_KEY_SPACE_BYTES];

s32 gTrimMinLeafClips = SKALIB_TRIM_MIN_CLIPS;
s32 gClipsPerLeaf = 6;
u32 gCurLibSlot = ANIM_SLOT_FEMALE;

f32          gMaleBankShare;
u32          gUnreadAnimLibInMenus;
char       (*gpLastPlayedClips)[LASTPLAYED_NUM_KINDS][SKAEMOTION_NUM][CLUBCLASS_NUM][16];
u32          gLentBankAramSizes[SKALIB_NUM_LENT_BANKS];
u32          gLentBankAram[SKALIB_NUM_LENT_BANKS];
TSKALIBClub*        gpBuildClubNode;
TSKALIBEmotion*     gpBuildEmotionNode;
TSKALIBStateHeader* gpBuildGroupNode;
s32          gWalkKey;
s32          gWalkClub;
s32          gWalkEmotion;
s32          gWalkGroup;
u8           gbSacReloading;
TStreamData* gpClipBankRestoreFile;
u32          gClipBankBudget;
u8           gbSlotsDoubleBuffered;

static void  SKALIB_FreeBank(TSKABank* pBank);
static u32   SKALIB_SelectNextSlot(void);
static void  SKALIB_SetBudgets(void);
static f32   SKALIB_GetRandomFraction(void);
static void* SKALIB_CopyRecord(TSKALibrary* pLib, int nRecord, ClipRecord* pOut, u8 bStreamed);
static u32   SKALIB_PlanBank(u32 nSlot);
static void  SKALIB_FreeFileCopies(void);
static int   SKALIB_GetRandomIndex(u32 uUsed, int nCount);
static void  SKALIB_ParkBank(int nSlot);
static void  SKALIB_FreeBankAram(void);
static void  SKALIB_ApplyCustomAnims(LibOverlay* pOv, int nSlot, s32 nPlayer);

// The clip with this name, or NULL.
void* SKALIB_FindClipByName(TSKALibrary* pLib, const char* szName) {
    int i;
    for (i = 0; i < pLib->nClips; i++) {
        if (pLib->ppClips[i] != NULL
            && strcmp(((TSkeletonAnimation*)pLib->ppClips[i])->szName, szName) == 0) {
            return pLib->ppClips[i];
        }
    }
    return NULL;
}

// Starts the animation library: no library, bank or overlay in any slot, no clip remembered as played last,
// and the buffers clips pass through to and from ARAM at 32-byte boundaries in the space kept for them here.
void SKALIB_InitModule(void) {
    int i;
    s32 j;

    gBankLibs[0] = NULL;
    gClipBanks[0] = NULL;
    gBankLibs[1] = NULL;
    gClipBanks[1] = NULL;
    gBankLibs[2] = NULL;
    gClipBanks[2] = NULL;
    gUnreadAnimLibBuffer[0] = 0;
    for (i = 0; i < ANIM_SLOT_NUM; i++) {
        gLibSlots[i].nCopied   = 0;
        gLibSlots[i].nOverlays = 0;
        gLibSlots[i].pLib      = NULL;
        gLibSlots[i].pCopy     = NULL;
        for (j = 0; j < LIBSLOT_MAX_OVERLAYS; j++) {
            gLibSlots[i].aOverlays[j].bCustomAnims = 0;
            gLibSlots[i].aOverlays[j].nStreamId    = -1;
            gLibSlots[i].aOverlays[j].nGolferId    = -1;
            gLibSlots[i].aOverlays[j].pCopy        = NULL;
            gLibSlots[i].aOverlays[j].pWork        = NULL;
        }
    }
    if (gSession.nGameType == GAMESTATE_FE_RUN || gSession.nGameType == GAMESTATE_FE_SETUP) {
        gUnreadAnimLibInMenus = 0;
    }
    gpLastPlayedClips = Circular_MemAllocFunc(LASTPLAYED_NUM_PLAYERS * sizeof(*gpLastPlayedClips),
                                               MEMTYPE_LOW, 0, "skalib.c", 508);
    Mem_set(gpLastPlayedClips, 0, LASTPLAYED_NUM_PLAYERS * sizeof(*gpLastPlayedClips));
    gpSKAAram8BitFrame = gSKAAram8BitFrameSpace;
    gpSKAAram8BitFrame = (u8*)((((uptr)gpSKAAram8BitFrame >> 5) + 1) << 5);
    gpSKAAram16BitFrame = gSKAAram16BitFrameSpace;
    gpSKAAram16BitFrame = (u8*)((((uptr)gpSKAAram16BitFrame >> 5) + 1) << 5);
    gpSKAAramRanges = gSKAAramRangesSpace;
    gpSKAAramRanges = (u8*)((((uptr)gpSKAAramRanges >> 5) + 1) << 5);
    gpSKAAramKeys = gSKAAramKeysSpace;
    gpSKAAramKeys = (u8*)((((uptr)gpSKAAramKeys >> 5) + 1) << 5);
}

// Shuts the animation library down and frees what it still holds: the slots' library copies, the names of
// the clips played last, and the banks with their libraries, their ARAM and the buffer they come back to.
void SKALIB_CloseModule(void) {
    int i;

    SKALIB_FreeFileCopies();
    Circular_MemFreeFunc(gpLastPlayedClips);
    gpLastPlayedClips = NULL;
    for (i = 0; i < ANIM_SLOT_NUM; i++) {
        if (gBankLibs[i] != NULL) {
            SKALIB_FreeLibrary(gBankLibs[i]);
            gBankLibs[i] = NULL;
        }
        if (gClipBanks[i] != NULL) {
            // the restore buffer goes with the bank that sits in it
            if (gClipBanks[i]->pFile == gpClipBankRestoreFile) {
                gpClipBankRestoreFile = NULL;
            }
            SKALIB_FreeBank(gClipBanks[i]);
            gClipBanks[i] = NULL;
        }
    }
    SKALIB_FreeBankAram();
}

// Frees a library: its file and the clip table allocated for its own clips, or each of its parts when it
// has no file.
void SKALIB_FreeLibrary(TSKALibrary* pLib) {
    if (pLib->pFile != NULL) {
        if (pLib->pClipData != NULL) {
            Circular_MemFreeFunc(pLib->ppClips);
        }
        Circular_MemFreeFunc(pLib->pFile);
    } else {
        if (pLib->ppClips != NULL) {
            Circular_MemFreeFunc(pLib->ppClips);
        }
        if (pLib->pIndex != NULL) {
            Circular_MemFreeFunc(pLib->pIndex);
        }
        if (pLib->pTree != NULL) {
            Circular_MemFreeFunc(pLib->pTree);
        }
        if (pLib->pRecords != NULL) {
            Circular_MemFreeFunc(pLib->pRecords);
        }
        Circular_MemFreeFunc(pLib);
    }
}

// Frees a bank, and the ARAM its clips keep their frames in.
static void SKALIB_FreeBank(TSKABank* pBank) {
    u32 i;
    TSkeletonAnimation* pClip;

    for (i = 0; i < pBank->nClips; i++) {
        pClip = pBank->ppClips[i];
        if (pClip != NULL && (pClip->uFlags & SKA_IN_ARAM)) {
            GoARAM_Free((uptr)pClip->p16BitFrames);
        }
    }
    if (pBank->pFile != NULL) {
        Circular_MemFreeFunc(pBank->pFile);
    } else {
        Circular_MemFreeFunc(pBank);
    }
}

// An animation slot's clip bank, or NULL when it has none.
TSKABank* SKALIB_GetBank(u32 nSlot) {
    if (nSlot >= ANIM_SLOT_NUM) return NULL;
    return gClipBanks[nSlot];
}

// Steps down a library's clip tree: each gives the node or leaf one level below, or NULL when there is none
// (or no node to start from).
static inline AnimLeaf* SKALIB_GetDefaultLeaf(TSKALibrary* pLib) {
    return (pLib != NULL && pLib->nDefault >= 0) ? (AnimLeaf*)(pLib->pTree + pLib->nDefault) : NULL;
}

static inline TSKALIBStateHeader* SKALIB_GetGroupNode(TSKALibrary* pLib, int nGroup) {
    return (pLib != NULL && pLib->aGroups[nGroup] >= 0)
               ? (TSKALIBStateHeader*)(pLib->pTree + pLib->aGroups[nGroup]) : NULL;
}

static inline AnimLeaf* SKALIB_GetGroupDefaultLeaf(TSKALibrary* pLib, TSKALIBStateHeader* pGroup) {
    return (pGroup != NULL && pGroup->nDefault >= 0) ? (AnimLeaf*)(pLib->pTree + pGroup->nDefault) : NULL;
}

static inline TSKALIBEmotion* SKALIB_GetEmotionNode(TSKALibrary* pLib, TSKALIBStateHeader* pGroup,
                                                    int nEmotion) {
    return (pGroup != NULL && pGroup->aEmotions[nEmotion] >= 0)
               ? (TSKALIBEmotion*)(pLib->pTree + pGroup->aEmotions[nEmotion]) : NULL;
}

static inline TSKALIBClub* SKALIB_GetClubNode(TSKALibrary* pLib, TSKALIBEmotion* pEmotion, int nClub) {
    return (pEmotion != NULL && pEmotion->aClubs[nClub] >= 0)
               ? (TSKALIBClub*)(pLib->pTree + pEmotion->aClubs[nClub]) : NULL;
}

static inline AnimLeaf* SKALIB_GetClubDefaultLeaf(TSKALibrary* pLib, TSKALIBClub* pClub) {
    return (pClub != NULL && pClub->nDefault >= 0) ? (AnimLeaf*)(pLib->pTree + pClub->nDefault) : NULL;
}

static inline AnimLeaf* SKALIB_GetKeyLeaf(TSKALibrary* pLib, TSKALIBClub* pClub, int nKey) {
    return (pClub != NULL && pClub->aKeys[nKey] >= 0) ? (AnimLeaf*)(pLib->pTree + pClub->aKeys[nKey]) : NULL;
}

// Walks the clip trees of two libraries side by side (either may be NULL), calling pfnCallback at the top,
// at every node either of them has and for every key of a club. The callbacks also read the place from
// gWalkGroup, gWalkEmotion, gWalkClub and gWalkKey. The first result above 0 stops the walk and is returned;
// otherwise 0.
static int SKALIB_WalkLibraries(TSKALibrary* pLibA, TSKALibrary* pLibB, SKALIBWalkFn pfnCallback,
                                void* pCtx) {
    int nResult;
    int nGroup;
    int nEmotion;
    int nClub;
    int nKey;
    TSKALIBStateHeader* pGroupA;
    TSKALIBStateHeader* pGroupB;
    TSKALIBEmotion* pEmotionA;
    TSKALIBEmotion* pEmotionB;
    TSKALIBClub* pClubA;
    TSKALIBClub* pClubB;
    AnimLeaf* pLeafA;
    AnimLeaf* pLeafB;

    gWalkGroup = -1;
    gWalkEmotion = -1;
    gWalkClub = -1;
    gWalkKey = -1;
    pLeafB = SKALIB_GetDefaultLeaf(pLibB);
    pLeafA = SKALIB_GetDefaultLeaf(pLibA);
    nResult = pfnCallback(pLibA, pLibB, pLeafA, pLeafB, pCtx, SKALIBWALK_LIBRARY, 0);
    if (nResult > 0) return nResult;
    for (nGroup = 0; nGroup < IGSKA_NUM; nGroup++) {
        gWalkGroup = nGroup;
        gWalkEmotion = -1;
        gWalkClub = -1;
        gWalkKey = -1;
        pGroupA = SKALIB_GetGroupNode(pLibA, nGroup);
        pGroupB = SKALIB_GetGroupNode(pLibB, nGroup);
        if (pGroupA == NULL && pGroupB == NULL) continue;
        pLeafA = SKALIB_GetGroupDefaultLeaf(pLibA, pGroupA);
        pLeafB = SKALIB_GetGroupDefaultLeaf(pLibB, pGroupB);
        nResult = pfnCallback(pLibA, pLibB, pLeafA, pLeafB, pCtx, SKALIBWALK_GROUP, nGroup);
        if (nResult > 0) return nResult;
        for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
            gWalkEmotion = nEmotion;
            gWalkClub = -1;
            pEmotionA = SKALIB_GetEmotionNode(pLibA, pGroupA, nEmotion);
            pEmotionB = SKALIB_GetEmotionNode(pLibB, pGroupB, nEmotion);
            if (pEmotionA == NULL && pEmotionB == NULL) continue;
            nResult = pfnCallback(pLibA, pLibB, NULL, NULL, pCtx, SKALIBWALK_EMOTION, nEmotion);
            if (nResult > 0) return nResult;
            for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                gWalkClub = nClub;
                gWalkKey = -1;
                pClubA = SKALIB_GetClubNode(pLibA, pEmotionA, nClub);
                pClubB = SKALIB_GetClubNode(pLibB, pEmotionB, nClub);
                if (pClubA == NULL && pClubB == NULL) continue;
                pLeafA = SKALIB_GetClubDefaultLeaf(pLibA, pClubA);
                pLeafB = SKALIB_GetClubDefaultLeaf(pLibB, pClubB);
                nResult = pfnCallback(pLibA, pLibB, pLeafA, pLeafB, pCtx, SKALIBWALK_CLUB, nClub);
                if (nResult > 0) return nResult;
                for (nKey = 0; nKey < SKALIB_NUM_KEYS; nKey++) {
                    gWalkKey = nKey;
                    pLeafA = SKALIB_GetKeyLeaf(pLibA, pClubA, nKey);
                    pLeafB = SKALIB_GetKeyLeaf(pLibB, pClubB, nKey);
                    nResult = pfnCallback(pLibA, pLibB, pLeafA, pLeafB, pCtx, SKALIBWALK_KEY, nKey);
                    if (nResult > 0) return nResult;
                }
            }
        }
    }
    return 0;
}

// Walks a slot's library with one of its overlays: adds what the merged tree needs here to the overlay's
// nTreeSize, takes the library's clips it replaces off the overlay's nClips, and marks the leaves the merge
// does not use. A library's leaf is not used when every overlay so far replaces it. An overlay's pool of
// custom animations is not used where the library has one too.
static int SKALIB_MarkUnusedLeavesCallback(TSKALibrary* pLib, TSKALibrary* pOverlay, AnimLeaf* pLibLeaf,
                                           AnimLeaf* pOverlayLeaf, MergeCtx* pCtx, int nLevel, int nIndex) {
    int bAnyLeaf = 0;

    if (pLibLeaf != NULL || pOverlayLeaf != NULL) {
        bAnyLeaf = 1;
    }
    if (bAnyLeaf) {
        pOverlay->nTreeSize += sizeof(AnimLeaf);
    }
    switch (nLevel) {
    case SKALIBWALK_LIBRARY:
        break;
    case SKALIBWALK_GROUP:
        pOverlay->nTreeSize += sizeof(TSKALIBStateHeader);
        break;
    case SKALIBWALK_EMOTION:
        pOverlay->nTreeSize += sizeof(TSKALIBEmotion);
        break;
    case SKALIBWALK_CLUB:
        pOverlay->nTreeSize += sizeof(TSKALIBClub);
        break;
    case SKALIBWALK_KEY:
        break;
    }
    if (pLibLeaf != NULL) {
        if (pOverlayLeaf != NULL) {
            if (AnimStream_IsStreamed(gWalkGroup, gWalkEmotion, gWalkClub, gWalkKey)) {
                pOverlayLeaf->uMask |= ANIMLEAF_UNUSED;
                pLibLeaf->uMask |= ANIMLEAF_UNUSED;
            } else if (gWalkGroup == IGSKA_CUSTOM_ANIMS) {
                pOverlayLeaf->uMask |= ANIMLEAF_UNUSED;
            } else {
                if (!(pOverlayLeaf->uMask & ANIMLEAF_KEEP_LIBRARY)) {
                    pOverlay->nClips -= pLibLeaf->nCount;
                }
                if (!(pOverlayLeaf->uMask & ANIMLEAF_KEEP_LIBRARY)
                    && !(pLibLeaf->uMask & ANIMLEAF_KEEP_LIBRARY)) {
                    pLibLeaf->uMask |= ANIMLEAF_UNUSED;
                } else {
                    pLibLeaf->uMask &= ~ANIMLEAF_UNUSED;
                    pLibLeaf->uMask |= ANIMLEAF_KEEP_LIBRARY;
                }
            }
        } else if (AnimStream_IsStreamed(gWalkGroup, gWalkEmotion, gWalkClub, gWalkKey)) {
            pLibLeaf->uMask |= ANIMLEAF_UNUSED;
        } else {
            pLibLeaf->uMask &= ~ANIMLEAF_UNUSED;
            pLibLeaf->uMask |= ANIMLEAF_KEEP_LIBRARY;
        }
    }
    return 0;
}

// Stops an unused leaf from counting as a user of its clips. A clip with no users left comes off the
// context's clip count and bytes.
static int SKALIB_ReleaseUnusedLeavesCallback(TSKALibrary* pLibA, TSKALibrary* pLibB, AnimLeaf* pLeafA,
                                              AnimLeaf* pLeafB, MergeCtx* pCtx, int nLevel, int nIndex) {
    ClipRecord* pRec;
    int i;
    s16* pIndex;

    if (pLeafA != NULL && (pLeafA->uMask & ANIMLEAF_UNUSED) && pLeafA->nCount != 0) {
        pIndex = pLibA->pIndex + pLeafA->nFirst;
        for (i = 0; i < pLeafA->nCount; pIndex++, i++) {
            pRec = &pLibA->pRecords[*pIndex];
            pRec->nUsers--;
            if (pRec->nUsers == 0) {
                (*pCtx->pCount)--;
                pCtx->nBytes -= pRec->nBytes;
            }
        }
    }
    if (pLeafB != NULL && (pLeafB->uMask & ANIMLEAF_UNUSED) && pLeafB->nCount != 0) {
        pIndex = pLibB->pIndex + pLeafB->nFirst;
        for (i = 0; i < pLeafB->nCount; pIndex++, i++) {
            pRec = &pLibB->pRecords[*pIndex];
            pRec->nUsers--;
            if (pRec->nUsers == 0) {
                (*pCtx->pCount)--;
                pCtx->nBytes -= pRec->nBytes;
            }
        }
    }
    return 0;
}

// Whether the male and female slots take turns at being reloaded between holes, and share one slot's bank
// memory.
static u8 SKALIB_IsDoubleBuffered(void) {
    return gbSlotsDoubleBuffered;
}

// Picks the slot whose libraries are reloaded for the next hole, and returns it: the other one when the two
// take turns, otherwise the male one if it has overlays, else the female one.
static u32 SKALIB_SelectNextSlot(void) {
    if (SKALIB_IsDoubleBuffered()) {
        gCurLibSlot = (gCurLibSlot == ANIM_SLOT_MALE);
    } else if (SKALIB_HasOverlays(ANIM_SLOT_MALE)) {
        gCurLibSlot = ANIM_SLOT_MALE;
    } else {
        gCurLibSlot = ANIM_SLOT_FEMALE;
    }
    return gCurLibSlot;
}

// The slot last picked for a reload; a random one of the two before that.
u32 SKALIB_GetCurSlot(void) {
    return gCurLibSlot;
}

// Sets the round's limits by its number of players: how many clips a leaf keeps, and the bytes of a slot's
// clip bank. With more than one player and overlays in both the male and the female slot, the two slots take
// turns and share one bank's bytes by the size of their clips, 44% to 56% each.
static void SKALIB_SetBudgets(void) {
    s32      aSingleClipsPerLeaf[4] = {100000, 10, 10, 10};
    s32      aDoubleClipsPerLeaf[4] = {100000, 10, 10, 10};
    s32      aBudgets[4];
    u32      nMaleBytes;
    LibSlot* pFemaleSlot;
    int      i;
    int      nPlayers;
    LibSlot* pMaleSlot;
    u32      nFemaleBytes;

    aBudgets[0] = SKALIB_BANK_BYTES;
    aBudgets[1] = SKALIB_BANK_BYTES;
    aBudgets[2] = SKALIB_BANK_BYTES;
    aBudgets[3] = SKALIB_BANK_BYTES;
    gbSlotsDoubleBuffered = 0;
    if (!SKALIB_HasOverlays(ANIM_SLOT_MALE) || !SKALIB_HasOverlays(ANIM_SLOT_FEMALE)) {
        gClipsPerLeaf = aSingleClipsPerLeaf[gSession.nNumPlayers - 1];
        gClipBankBudget = aBudgets[0];
    } else {
        nPlayers = gSession.nNumPlayers;
        if (nPlayers > 1) {
            gbSlotsDoubleBuffered = 1;
        }
        gClipsPerLeaf = aDoubleClipsPerLeaf[nPlayers - 1];
        gClipBankBudget = aBudgets[nPlayers - 1];
    }
    gCurLibSlot = (Misc_RandFunc(RANDOM_PRESENTATION) & 1) ^ 1;
    if (gbSlotsDoubleBuffered) {
        pMaleSlot = &gLibSlots[ANIM_SLOT_MALE];
        pFemaleSlot = &gLibSlots[ANIM_SLOT_FEMALE];
        nMaleBytes = pMaleSlot->pLib->nClipBytes;
        nFemaleBytes = pFemaleSlot->pLib->nClipBytes;
        for (i = 0; pMaleSlot->nOverlays > i; i++) {
            nMaleBytes += pMaleSlot->aOverlays[i].pWork->nClipBytes;
        }
        for (i = 0; pFemaleSlot->nOverlays > i; i++) {
            nFemaleBytes += pFemaleSlot->aOverlays[i].pWork->nClipBytes;
        }
        gMaleBankShare = (f32)nMaleBytes / (f32)(nMaleBytes + nFemaleBytes);
        gMaleBankShare = (gMaleBankShare < 0.44f) ? 0.44f
                                                    : ((gMaleBankShare > 0.56f) ? 0.56f : gMaleBankShare);
    }
}

// Cuts each leaf down to gClipsPerLeaf clips, a run of them from a random start; an unused leaf of pLibA
// keeps none. A clip with no users left comes off the context's clip count and bytes, when there is a
// context.
static int SKALIB_TrimLeavesCallback(TSKALibrary* pLibA, TSKALibrary* pLibB, AnimLeaf* pLeafA,
                                     AnimLeaf* pLeafB, MergeCtx* pCtx, int nLevel, int nIndex) {
    s32 nKeep;
    s32 nCountA;
    s32 nCountB;
    int nStart;
    int i;
    ClipRecord* pRec;

    if (AnimStream_IsStreamed(gWalkGroup, gWalkEmotion, gWalkClub, gWalkKey)) {
        nKeep = 10000;
    } else if (pLeafA != NULL && (pLeafA->uMask & ANIMLEAF_UNUSED)) {
        nKeep = 0;
    } else {
        nKeep = gClipsPerLeaf;
    }
    if (pLeafA != NULL && (nCountA = pLeafA->nCount) > nKeep) {
        nStart = (nCountA - nKeep) * SKALIB_GetRandomFraction();
        for (i = 0; i < nStart; i++) {
            pRec = &pLibA->pRecords[pLibA->pIndex[pLeafA->nFirst + i]];
            pRec->nUsers--;
            if (pRec->nUsers == 0 && pCtx != NULL) {
                (*pCtx->pCount)--;
                pCtx->nBytes -= pRec->nBytes;
            }
        }
        for (i = nStart + nKeep; i < pLeafA->nCount; i++) {
            pRec = &pLibA->pRecords[pLibA->pIndex[pLeafA->nFirst + i]];
            pRec->nUsers--;
            if (pRec->nUsers == 0 && pCtx != NULL) {
                (*pCtx->pCount)--;
                pCtx->nBytes -= pRec->nBytes;
            }
        }
        pLeafA->nFirst += (s16)nStart;
        pLeafA->nCount = nKeep;
    }
    if (pLeafB != NULL && (nCountB = pLeafB->nCount) > nKeep) {
        nStart = (nCountB - nKeep) * SKALIB_GetRandomFraction();
        for (i = 0; i < nStart; i++) {
            pRec = &pLibB->pRecords[pLibB->pIndex[pLeafB->nFirst + i]];
            pRec->nUsers--;
            pLibB->nClips--;
            if (pRec->nUsers == 0 && pCtx != NULL) {
                (*pCtx->pCount)--;
                pCtx->nBytes -= pRec->nBytes;
            }
        }
        for (i = nStart + nKeep; i < pLeafB->nCount; i++) {
            pRec = &pLibB->pRecords[pLibB->pIndex[pLeafB->nFirst + i]];
            pRec->nUsers--;
            pLibB->nClips--;
            if (pRec->nUsers == 0 && pCtx != NULL) {
                (*pCtx->pCount)--;
                pCtx->nBytes -= pRec->nBytes;
            }
        }
        pLeafB->nFirst += (s16)nStart;
        pLeafB->nCount = nKeep;
    }
    return 0;
}

// A random number from 0 up to 1.
static f32 SKALIB_GetRandomFraction(void) {
    return Misc_RandFuncf(RANDOM_PRESENTATION);
}

// Whether a clip can be marked to drop: not marked yet, and used, by no more leaves than the context allows.
#define CLIPRECORD_CAN_DROP(pRec, pCtx) \
    (!((pRec)->uFlags & CLIPRECORD_DROP) && (pRec)->nUsers > 0 && (pRec)->nUsers <= (pCtx)->nMaxUsers)

// Marks the clips a leaf (pLibA's, else pLibB's) has over the context's nKeep to be dropped, picked at
// random. When too few of the leaf's own clips can go, it also picks among those merged into another
// library's. During a lesson, a pick that lands on one of the lessons' animations is not marked.
static int SKALIB_MarkRandomClipsCallback(TSKALibrary* pLibA, TSKALibrary* pLibB, AnimLeaf* pLeafA,
                                          AnimLeaf* pLeafB, MergeCtx* pCtx, int nLevel, int nIndex) {
    AnimLeaf* pLeaf;
    TSKALibrary* pLib;
    s16* pIndex;
    ClipRecord* pRec;
    int nStart;
    int i;
    int nPicked;
    int nExtra;
    int j;

    if (pLeafA != NULL) {
        pLeaf = pLeafA;
        pLib  = pLibA;
    } else {
        pLeaf = pLeafB;
        pLib  = pLibB;
    }
    if (pLeaf != NULL && pLib != NULL) {
        if (pLeaf->uMask & ANIMLEAF_UNUSED) return 0;
        if (pLeaf->nCount > pCtx->nKeep) {
            nExtra  = pLeaf->nCount - pCtx->nKeep;
            nPicked = 0;
            pIndex  = pLib->pIndex + pLeaf->nFirst;
            for (i = 0; i < nExtra; i++) {
                // the first that can go from a random one on, else the nearest before it
                nStart = Misc_RandFunc(RANDOM_PRESENTATION) % pLeaf->nCount;
                for (j = nStart; j < pLeaf->nCount; j++) {
                    pRec = &pLib->pRecords[pIndex[j]];
                    if (!CLIPRECORD_IS_MERGED(pRec) && CLIPRECORD_CAN_DROP(pRec, pCtx)) {
                        goto found;
                    }
                }
                for (j = nStart; j >= 0; j--) {
                    pRec = &pLib->pRecords[pIndex[j]];
                    if (!CLIPRECORD_IS_MERGED(pRec) && CLIPRECORD_CAN_DROP(pRec, pCtx)) {
                        goto found;
                    }
                }
                continue;
            found:
                if (Lessons_IsRunning()) {
                    if (!Lessons_IsLessonAnim(pRec->szName)) {
                        pRec->uFlags |= CLIPRECORD_DROP;
                    }
                    nPicked++;
                } else {
                    pRec->uFlags |= CLIPRECORD_DROP;
                    nPicked++;
                }
            }
            for (i = nPicked; i < nExtra; i++) {
                nStart = Misc_RandFunc(RANDOM_PRESENTATION) % pLeaf->nCount;
                for (j = nStart; j < pLeaf->nCount; j++) {
                    pRec = &pLib->pRecords[pIndex[j]];
                    while (CLIPRECORD_IS_MERGED(pRec)) {
                        pRec = (ClipRecord*)pRec->pClip;
                    }
                    if (CLIPRECORD_CAN_DROP(pRec, pCtx)) {
                        goto foundShared;
                    }
                }
                for (j = nStart; j >= 0; j--) {
                    pRec = &pLib->pRecords[pIndex[j]];
                    while (CLIPRECORD_IS_MERGED(pRec)) {
                        pRec = (ClipRecord*)pRec->pClip;
                    }
                    if (CLIPRECORD_CAN_DROP(pRec, pCtx)) {
                        goto foundShared;
                    }
                }
                continue;
            foundShared:
                if (Lessons_IsRunning()) {
                    if (!Lessons_IsLessonAnim(pRec->szName)) {
                        pRec->uFlags |= CLIPRECORD_DROP;
                    }
                } else {
                    pRec->uFlags |= CLIPRECORD_DROP;
                }
            }
        }
    }
    return 0;
}

// Marks clips to be dropped as SKALIB_MarkRandomClipsCallback does, but picks the largest (nFileBytes) each
// time.
static int SKALIB_MarkLargestClipsCallback(TSKALibrary* pLibA, TSKALibrary* pLibB, AnimLeaf* pLeafA,
                                           AnimLeaf* pLeafB, MergeCtx* pCtx, int nLevel, int nIndex) {
    int i;
    int nPicked;
    AnimLeaf* pLeaf;
    TSKALibrary* pLib;
    s16* pIndex;
    ClipRecord* pLargest;
    int nExtra;
    int j;
    ClipRecord* pRec;

    if (pLeafA != NULL) {
        pLeaf = pLeafA;
        pLib  = pLibA;
    } else {
        pLeaf = pLeafB;
        pLib  = pLibB;
    }
    if (pLeaf != NULL && pLib != NULL) {
        if (pLeaf->uMask & ANIMLEAF_UNUSED) return 0;
        if (pLeaf->nCount > pCtx->nKeep) {
            nExtra  = pLeaf->nCount - pCtx->nKeep;
            nPicked = 0;
            pIndex  = pLib->pIndex + pLeaf->nFirst;
            for (i = 0; i < nExtra; i++) {
                pLargest = NULL;
                for (j = 0; j < pLeaf->nCount; j++) {
                    pRec = &pLib->pRecords[pIndex[j]];
                    if (!CLIPRECORD_IS_MERGED(pRec) && CLIPRECORD_CAN_DROP(pRec, pCtx)) {
                        if (pLargest == NULL || pRec->nFileBytes > pLargest->nFileBytes) {
                            pLargest = pRec;
                        }
                    }
                }
                if (pLargest != NULL) {
                    if (Lessons_IsRunning()) {
                        if (!Lessons_IsLessonAnim(pLargest->szName)) {
                            pLargest->uFlags |= CLIPRECORD_DROP;
                        }
                        nPicked++;
                    } else {
                        pLargest->uFlags |= CLIPRECORD_DROP;
                        nPicked++;
                    }
                }
            }
            for (i = nPicked; i < nExtra; i++) {
                pLargest = NULL;
                for (j = 0; j < pLeaf->nCount; j++) {
                    pRec = &pLib->pRecords[pIndex[j]];
                    while (CLIPRECORD_IS_MERGED(pRec)) {
                        pRec = (ClipRecord*)pRec->pClip;
                    }
                    if (CLIPRECORD_CAN_DROP(pRec, pCtx)) {
                        if (pLargest == NULL || pRec->nFileBytes > pLargest->nFileBytes) {
                            pLargest = pRec;
                        }
                    }
                }
                if (pLargest != NULL) {
                    if (Lessons_IsRunning()) {
                        if (!Lessons_IsLessonAnim(pLargest->szName)) {
                            pLargest->uFlags |= CLIPRECORD_DROP;
                        }
                    } else {
                        pLargest->uFlags |= CLIPRECORD_DROP;
                    }
                }
            }
        }
    }
    return 0;
}

// Raises gClipsPerLeaf to the clip count of the longest leaf in use.
static int SKALIB_FindMaxLeafClipsCallback(TSKALibrary* pLibA, TSKALibrary* pLibB, AnimLeaf* pLeafA,
                                           AnimLeaf* pLeafB, MergeCtx* pCtx, int nLevel, int nIndex) {
    AnimLeaf* pLeaf;
    TSKALibrary* pLib;

    if (pLeafA != NULL) {
        pLeaf = pLeafA;
        pLib  = pLibA;
    } else {
        pLeaf = pLeafB;
        pLib  = pLibB;
    }
    if (pLeaf != NULL && pLib != NULL) {
        if (pLeaf->uMask & ANIMLEAF_UNUSED) return 0;
        if (pLeaf->nCount > gClipsPerLeaf) {
            gClipsPerLeaf = pLeaf->nCount;
        }
    }
    return 0;
}

// Takes the clips marked to drop out of a leaf (pLibA's, else pLibB's) while it has more than
// gTrimMinLeafClips. A clip that loses its last user is dropped, and comes off the context's bytes and clip
// count. Returns 1, which ends the walk, once the bytes are under the context's nTarget.
static int SKALIB_DropMarkedClipsCallback(TSKALibrary* pLibA, TSKALibrary* pLibB, AnimLeaf* pLeafA,
                                          AnimLeaf* pLeafB, MergeCtx* pCtx, int nLevel, int nIndex) {
    int bDone = 0;
    AnimLeaf* pLeaf;
    TSKALibrary* pLib;
    s16* pEntry;
    int i;
    s16* pIndex;
    ClipRecord* pRec;
    int j;

    if (pLeafA != NULL) {
        pLeaf = pLeafA;
        pLib  = pLibA;
    } else {
        pLeaf = pLeafB;
        pLib  = pLibB;
    }
    if (pLeaf != NULL && pLib != NULL) {
        if (pLeaf->uMask & ANIMLEAF_UNUSED) return 0;
        pIndex = pLib->pIndex + pLeaf->nFirst;
        for (i = 0; i < pLeaf->nCount; i++) {
            if (pLeaf->nCount <= gTrimMinLeafClips) return 0;
            pEntry = &pIndex[i];
            pRec   = &pLib->pRecords[*pEntry];
            if (pLeaf == pLeafB) {
                while (CLIPRECORD_IS_MERGED(pRec)) {
                    pRec = (ClipRecord*)pRec->pClip;
                }
            }
            if (pRec->uFlags & CLIPRECORD_DROP) {
                pRec->nUsers--;
                if (pRec->nUsers == 0) {
                    pRec->pClip = NULL;
                    pRec->nUsers--;
                    pCtx->nBytes -= pRec->nBytes;
                    (*pCtx->pCount)--;
                    if (pCtx->nBytes < pCtx->nTarget) {
                        bDone = 1;
                    }
                }
                for (j = i; j < pLeaf->nCount - 1; j++, pEntry++) {
                    *pEntry = pEntry[1];
                }
                pLeaf->nCount = pLeaf->nCount - 1;
                i--;
                if (bDone) return bDone;
            }
        }
    }
    return 0;
}

// Takes space for a node or leaf at the end of the tree being built.
#define SKALIB_ALLOC_NODE(pLib, pNode, nSize) \
    (pNode) = (void*)((pLib)->pTree + (pLib)->nTreeSize); \
    (pLib)->nTreeSize += (nSize)

// Writes a golfer's merged library, pCtx->pLib, from its slot's library and its overlay: the nodes, and a
// leaf wherever either has one. A leaf gets the overlay's clips if it replaces the library's, otherwise the
// library's and then the overlay's. The pool of custom animations gets only the library's.
static int SKALIB_BuildMergedLibraryCallback(TSKALibrary* pLibA, TSKALibrary* pLibB, AnimLeaf* pLeafA,
                                             AnimLeaf* pLeafB, BuildCtx* pCtx, int nLevel, int nIndex) {
    TSKALibrary* pLib = pCtx->pLib;
    ClipRecord* pRecords = pCtx->pRecords;
    AnimLeaf* pSrcLeaf = NULL;
    TSKALibrary* pSrcLib = NULL;
    AnimLeaf* pNewLeaf = NULL;
    u8 bStreamed;
    int bHasLeaf = 0;
    s32 i;
    s16* pIndex;
    u8 bLibraryOnly;

    if (pLeafA != NULL || pLeafB != NULL) {
        bHasLeaf = 1;
    }
    bHasLeaf = (bHasLeaf != 0);
    bLibraryOnly = 0;
    switch (nLevel) {
    case SKALIBWALK_LIBRARY:
        for (i = 0; i < IGSKA_NUM; i++) {
            pLib->aGroups[i] = -1;
        }
        if (bHasLeaf) {
            pLib->nDefault = pLib->nTreeSize;
            SKALIB_ALLOC_NODE(pLib, pNewLeaf, sizeof(AnimLeaf));
        } else {
            pLib->nDefault = -1;
        }
        break;
    case SKALIBWALK_GROUP:
        pLib->aGroups[nIndex] = (s16)pLib->nTreeSize;
        SKALIB_ALLOC_NODE(pLib, gpBuildGroupNode, sizeof(TSKALIBStateHeader));
        if (bHasLeaf) {
            gpBuildGroupNode->nDefault = pLib->nTreeSize;
            SKALIB_ALLOC_NODE(pLib, pNewLeaf, sizeof(AnimLeaf));
        } else {
            gpBuildGroupNode->nDefault = -1;
        }
        for (i = 0; i < SKAEMOTION_NUM; i++) {
            gpBuildGroupNode->aEmotions[i] = -1;
        }
        break;
    case SKALIBWALK_EMOTION:
        gpBuildGroupNode->aEmotions[nIndex] = pLib->nTreeSize;
        SKALIB_ALLOC_NODE(pLib, gpBuildEmotionNode, sizeof(TSKALIBEmotion));
        for (i = 0; i < CLUBCLASS_NUM; i++) {
            gpBuildEmotionNode->aClubs[i] = -1;
        }
        break;
    case SKALIBWALK_CLUB:
        gpBuildEmotionNode->aClubs[nIndex] = pLib->nTreeSize;
        SKALIB_ALLOC_NODE(pLib, gpBuildClubNode, sizeof(TSKALIBClub));
        if (bHasLeaf) {
            gpBuildClubNode->nDefault = pLib->nTreeSize;
            SKALIB_ALLOC_NODE(pLib, pNewLeaf, sizeof(AnimLeaf));
        } else {
            gpBuildClubNode->nDefault = -1;
        }
        for (i = 0; i < SKALIB_NUM_KEYS; i++) {
            gpBuildClubNode->aKeys[i] = -1;
        }
        break;
    case SKALIBWALK_KEY:
        if (bHasLeaf) {
            gpBuildClubNode->aKeys[nIndex] = pLib->nTreeSize;
            SKALIB_ALLOC_NODE(pLib, pNewLeaf, sizeof(AnimLeaf));
        } else {
            gpBuildClubNode->aKeys[nIndex] = -1;
        }
        break;
    }
    if (pNewLeaf == NULL) return 0;
    bStreamed = AnimStream_IsStreamed(gWalkGroup, gWalkEmotion, gWalkClub, gWalkKey);
    if (gWalkGroup == IGSKA_CUSTOM_ANIMS) {
        pLeafB = NULL;
    }
    if (pLeafA != NULL && pLeafB == NULL) {
        pSrcLeaf = pLeafA;
        pSrcLib = pLibA;
        bLibraryOnly = 1;
    } else if (pLeafA == NULL && pLeafB != NULL) {
    useOverlay:
        pSrcLeaf = pLeafB;
        pSrcLib = pLibB;
    } else if (pLeafA != NULL && pLeafB != NULL) {
        if ((pLeafA->uMask & ANIMLEAF_UNUSED) || !(pLeafB->uMask & ANIMLEAF_KEEP_LIBRARY)) {
            if (!bStreamed || !(pLeafB->uMask & ANIMLEAF_KEEP_LIBRARY)) {
                goto useOverlay;    // fake match: a jump into the other branch
            }
        }
    } else {
        return 0;
    }
    if (pSrcLeaf != NULL) {
        pNewLeaf->nCount = pSrcLeaf->nCount;
        pNewLeaf->nFirst = pLib->nClips;
        pNewLeaf->uMask = 0;
        pIndex = pSrcLib->pIndex + pSrcLeaf->nFirst;
        for (i = 0; i < pNewLeaf->nCount; i++) {
            pLib->ppClips[pLib->nClips] =
                SKALIB_CopyRecord(pSrcLib, *pIndex, &pRecords[pLib->nClips], bStreamed);
            pIndex++;
            if (bLibraryOnly) {
                pRecords[pLib->nClips].uFlags |= CLIPRECORD_FROM_LIBRARY;
            }
            pLib->nClips++;
        }
    } else {
        pNewLeaf->nCount = pLeafA->nCount + pLeafB->nCount;
        pNewLeaf->nFirst = pLib->nClips;
        pNewLeaf->uMask = 0;
        pIndex = pLibA->pIndex + pLeafA->nFirst;
        for (i = 0; i < pLeafA->nCount; i++) {
            pLib->ppClips[pLib->nClips] =
                SKALIB_CopyRecord(pLibA, *pIndex, &pRecords[pLib->nClips], bStreamed);
            pIndex++;
            if (bLibraryOnly || bStreamed) {
                pRecords[pLib->nClips].uFlags |= CLIPRECORD_FROM_LIBRARY;
            }
            pLib->nClips++;
        }
        pIndex = pLibB->pIndex + pLeafB->nFirst;
        for (i = 0; i < pLeafB->nCount; i++) {
            pLib->ppClips[pLib->nClips] =
                SKALIB_CopyRecord(pLibB, *pIndex, &pRecords[pLib->nClips], bStreamed);
            pIndex++;
            if (bLibraryOnly) {
                pRecords[pLib->nClips].uFlags |= CLIPRECORD_FROM_LIBRARY;
            }
            pLib->nClips++;
        }
    }
    return 0;
}

// Copies a library's clip record, or the one it was merged into, and returns its clip. The copy of one merged
// into the slot library's is marked CLIPRECORD_FROM_LIBRARY.
static void* SKALIB_CopyRecord(TSKALibrary* pLib, int nRecord, ClipRecord* pOut, u8 bStreamed) {
    ClipRecord* pRec = &pLib->pRecords[nRecord];
    u8 bFromLibrary = 0;
    u8 bIsStreamed = 0;
    s32 nFileOffset;

    if ((pRec->uFlags & CLIPRECORD_STREAMED) && bStreamed) {
        bIsStreamed = 1;
    }
    nFileOffset = pRec->nFileOffset;
    while (CLIPRECORD_IS_MERGED(pRec)) {
        if (pRec->uFlags & CLIPRECORD_FROM_LIBRARY) {
            bFromLibrary = 1;
        }
        pRec = (ClipRecord*)pRec->pClip;
    }
    Mem_cpy(pOut, pRec, sizeof(ClipRecord));
    if (bFromLibrary) {
        pOut->uFlags |= CLIPRECORD_FROM_LIBRARY;
    }
    if (bIsStreamed) {
        pOut->uFlags |= CLIPRECORD_STREAMED;
    }
    if (bIsStreamed && !bFromLibrary) {
        pOut->nFileOffset = nFileOffset;
    }
    if (bIsStreamed) return NULL;
    return pRec->pClip;
}

// Whether a slot has overlay libraries.
int SKALIB_HasOverlays(int nSlot) {
    return gLibSlots[nSlot].nOverlays > 0;
}

// Cuts a library and its overlays down until their clips are under pCtx->nTarget bytes. Each round leaves may
// keep one clip less, down to 1, and lose their largest clips or random ones: first only clips the overlays
// use go, then the library's too. Returns whether the clips fit.
static u8 SKALIB_TrimToFit(MergeCtx* pCtx, TSKALibrary* pLib, LibOverlay* pOverlays, int nOverlays,
                           u8 bLargest) {
    int nRet = 0;
    int i;
    TSKALibrary* pOverlay;

    pCtx->nMaxUsers = 100000;
    gClipsPerLeaf = 0;
    SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_FindMaxLeafClipsCallback, pCtx);
    for (i = 0; i < nOverlays; i++) {
        SKALIB_WalkLibraries(NULL, pOverlays[i].pWork, (SKALIBWalkFn)SKALIB_FindMaxLeafClipsCallback, pCtx);
    }
    pCtx->nKeep = gClipsPerLeaf;
    for (gTrimMinLeafClips = SKALIB_TRIM_MIN_CLIPS; gTrimMinLeafClips >= 1; gTrimMinLeafClips--) {
        while (pCtx->nKeep > gTrimMinLeafClips) {
            pCtx->nKeep--;
            for (i = 0; i < nOverlays; i++) {
                pOverlay = pOverlays[i].pWork;
                if (bLargest) {
                    SKALIB_WalkLibraries(NULL, pOverlay, (SKALIBWalkFn)SKALIB_MarkLargestClipsCallback, pCtx);
                } else {
                    SKALIB_WalkLibraries(NULL, pOverlay, (SKALIBWalkFn)SKALIB_MarkRandomClipsCallback, pCtx);
                }
            }
            nRet = SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_DropMarkedClipsCallback, pCtx);
            if (nRet == 0) {
                for (i = 0; i < nOverlays; i++) {
                    nRet = SKALIB_WalkLibraries(NULL, pOverlays[i].pWork,
                                                (SKALIBWalkFn)SKALIB_DropMarkedClipsCallback, pCtx);
                    if (nRet != 0) break;
                }
            }
            if (nRet != 0) {
                goto done;
            }
        }
    }
    pCtx->nKeep = gClipsPerLeaf;
    for (gTrimMinLeafClips = SKALIB_TRIM_MIN_CLIPS; gTrimMinLeafClips >= 1; gTrimMinLeafClips--) {
        while (pCtx->nKeep > gTrimMinLeafClips) {
            pCtx->nKeep--;
            if (bLargest) {
                SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_MarkLargestClipsCallback, pCtx);
            } else {
                SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_MarkRandomClipsCallback, pCtx);
            }
            nRet = SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_DropMarkedClipsCallback, pCtx);
            if (nRet != 0) {
                goto done;
            }
        }
    }
done:
    return nRet == 1;
}

// fake match: never called, orders the float constants
static f32 SKALIB_OrderConstants(f32 x) {
    return x + 1.0f;
}

// Plans which clips go into a slot's bank, and sets the bank up; its size, 0 with no overlays or no clips.
// An overlay's clip with the name of one the library or an earlier overlay has is merged into it. What is
// over a golfer slot's budget is trimmed: random clips first, and if that fails the largest instead.
static u32 SKALIB_PlanBank(u32 nSlot) {
    s32 nTableBytes;
    s32 nClipTableBytes;
    LibSlot* pSlot = &gLibSlots[nSlot];
    u32 nRet = 0;
    u8 bBothSlots = 0;
    s32 nUnreadTableBytes;
    ClipRecord* apRecords[LIBSLOT_MAX_OVERLAYS];
    u8* apTree[LIBSLOT_MAX_OVERLAYS];
    s16* apIndex[LIBSLOT_MAX_OVERLAYS];
    MergeCtx ctx;
    MergeCtx ctxOverlay;
    s32 nClips;
    s32 nLibClips;
    s32 nOverlayClips;
    s32 nUntrimmedClips;
    s32 nBytesBefore;
    s32 nSavedBytes;
    ClipRecord* pRecordsCopy;
    u8* pTreeCopy;
    s16* pIndexCopy;
    TSKALibrary* pLib;
    s32 nBytes;
    LibOverlay* pOverlays;
    int nOverlays;
    TSKALibrary* pOverlay;
    ClipRecord* pRec;
    int j;
    s32 nOwnClips;
    int i;
    TSKALibrary* pOtherLib;
    int nOther;
    ClipRecord* pMatch;
    int m;
    TSKALibrary* pCurOverlay;
    s32 nTotal;
    s32 nBudget;
    TSKABank* pBank;
    int n;

    if (gLibSlots[ANIM_SLOT_MALE].nOverlays != 0 && gLibSlots[ANIM_SLOT_FEMALE].nOverlays != 0) {
        bBothSlots = 1;
    }
    if (pSlot->nOverlays == 0) {
        goto done;
    }
    nOverlays = pSlot->nOverlays;
    pLib = pSlot->pLib;
    nClips = 0;
    pOverlays = pSlot->aOverlays;
    if (pLib != NULL) {
        nLibClips = pLib->nRecords;
        nBytes = pLib->nClipBytes;
    } else {
        nLibClips = 0;
        nBytes = 0;
    }
    ctx.nBytes = nBytes;
    ctx.pCount = &nLibClips;
    // which leaves each golfer's merged library will use
    for (i = 0; i < nOverlays; i++) {
        pCurOverlay = pOverlays[i].pWork;
        if (pCurOverlay != NULL) {
            pOverlays[i].nTreeSize = pCurOverlay->nTreeSize;
            pCurOverlay->nTreeSize = 0;
            if (pLib != NULL) {
                pCurOverlay->nClips += pLib->nClips;
            }
            SKALIB_WalkLibraries(pLib, pCurOverlay, (SKALIBWalkFn)SKALIB_MarkUnusedLeavesCallback, NULL);
            if (pCurOverlay->nTreeSize & 15) {
                pCurOverlay->nTreeSize = ((pCurOverlay->nTreeSize >> 4) + 1) << 4;
            }
            pOverlays[i].nGolferId = pOverlays[i].nStreamId - ANIM_SLOT_NUM;
        }
    }
    if (pLib != NULL && nSlot != ANIM_SLOT_OTHER) {
        SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_TrimLeavesCallback, &ctx);
        nBytes = ctx.nBytes;
    }
    for (i = 0; i < nOverlays; i++) {
        if (pOverlays[i].pWork != NULL && nSlot != ANIM_SLOT_OTHER) {
            SKALIB_WalkLibraries(NULL, pOverlays[i].pWork, (SKALIBWalkFn)SKALIB_TrimLeavesCallback, NULL);
        }
    }
    // the clips each overlay adds: those in use that neither the library nor an earlier overlay has
    for (i = 0; i < nOverlays; i++) {
        pOverlay = pOverlays[i].pWork;
        nOverlayClips = pOverlay->nRecords;
        ctxOverlay.pCount = &nOverlayClips;
        SKALIB_WalkLibraries(NULL, pOverlay, (SKALIBWalkFn)SKALIB_ReleaseUnusedLeavesCallback, &ctxOverlay);
        nOwnClips = pOverlay->nRecords;
        for (j = 0; j < pOverlay->nRecords; j++) {
            pRec = &pOverlay->pRecords[j];
            if (pRec->nUsers != 0) {
                nBytes += pRec->nBytes;
                nOther = -1;
                pOtherLib = pLib;
                do {
                    if (pOtherLib != NULL) {
                        for (m = 0; m < pOtherLib->nRecords; m++) {
                            pMatch = &pOtherLib->pRecords[m];
                            if (strcmp(pRec->szName, pMatch->szName) == 0) {
                                if (pMatch->nUsers != 0) {
                                    nOwnClips--;
                                    nBytes -= pRec->nBytes;
                                }
                                pMatch->nUsers += pRec->nUsers;
                                pRec->nUsers = 0;
                                pRec->pClip = pMatch;
                                if (nOther != -1) {
                                    pRec->uFlags |= CLIPRECORD_FROM_OVERLAY;
                                } else {
                                    pRec->uFlags |= CLIPRECORD_FROM_LIBRARY;
                                }
                                goto next;
                            }
                        }
                    }
                    nOther++;
                    pOtherLib = pOverlays[nOther].pWork;
                } while (nOther < i);
            } else if (pRec->uFlags & CLIPRECORD_STREAMED) {
                nOther = -1;
                pOtherLib = pLib;
                do {
                    if (pOtherLib != NULL) {
                        for (m = 0; m < pOtherLib->nRecords; m++) {
                            pMatch = &pOtherLib->pRecords[m];
                            if (strcmp(pRec->szName, pMatch->szName) == 0) {
                                pMatch->nUsers += pRec->nUsers;
                                nOwnClips--;
                                pRec->nUsers = 0;
                                pRec->pClip = pMatch;
                                goto next;
                            }
                        }
                    }
                    nOther++;
                    pOtherLib = pOverlays[nOther].pWork;
                } while (nOther < i);
            } else {
                nOwnClips--;
            }
        next:;
        }
        nClips += nOwnClips;
    }
    ctx.nBytes = nBytes;
    ctx.pCount = &nLibClips;
    if (pLib != NULL && nClips != 0) {
        SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_ReleaseUnusedLeavesCallback, &ctx);
    }
    for (i = 0; i < nOverlays; i++) {
    }
    nClips += nLibClips;
    nUntrimmedClips = nClips;
    if (nUntrimmedClips == 0) {
        goto done;
    }
    nClipTableBytes = ((nUntrimmedClips * 4 >> 4) + 1) << 4;
    nUnreadTableBytes = ((nUntrimmedClips >> 4) + 1) << 4;
    nTotal = sizeof(TSKABank) + ctx.nBytes + nClipTableBytes + nUnreadTableBytes;
    if (nSlot != ANIM_SLOT_OTHER) {
        nBudget = gClipBankBudget;
        if (gbSlotsDoubleBuffered) {
            if (nSlot == ANIM_SLOT_MALE) {
                nBudget = (f32)SKALIB_BANK_BYTES * gMaleBankShare;
            } else {
                nBudget = (f32)SKALIB_BANK_BYTES * (1.0f - gMaleBankShare);
            }
        }
        gUnreadClipBankStats[nSlot].nKeep = gClipsPerLeaf;
        gUnreadClipBankStats[nSlot].nTrimmed = 0;
        gUnreadClipBankStats[nSlot].nBytes = ctx.nBytes;
        if (nTotal > nBudget) {
            ctx.pCount = &nClips;
            nTableBytes = sizeof(TSKABank) + nClipTableBytes + nUnreadTableBytes;
            ctx.nTarget = nBudget;
            ctx.nBytes += nTableBytes;
            nBytesBefore = ctx.nBytes;
            nSavedBytes = ctx.nBytes;
            // both tries start from the same libraries: they are saved for the second
            pRecordsCopy = Circular_MemAllocFunc(pLib->nRecords * sizeof(ClipRecord), MEMTYPE_HIGH, 0,
                                                 "skalib.c", 2078);
            Mem_cpy(pRecordsCopy, pLib->pRecords, pLib->nRecords * sizeof(ClipRecord));
            pIndexCopy = Circular_MemAllocFunc(pLib->nIndexEntries * 2, MEMTYPE_HIGH, 0, "skalib.c", 2080);
            Mem_cpy(pIndexCopy, pLib->pIndex, pLib->nIndexEntries * 2);
            pTreeCopy = Circular_MemAllocFunc(pLib->nTreeSize, MEMTYPE_HIGH, 0, "skalib.c", 2082);
            Mem_cpy(pTreeCopy, pLib->pTree, pLib->nTreeSize);
            for (i = 0; i < nOverlays; i++) {
                apRecords[i] =
                    Circular_MemAllocFunc(pOverlays[i].pWork->nRecords * sizeof(ClipRecord), MEMTYPE_HIGH, 0,
                                          "skalib.c", 2086);
                Mem_cpy(apRecords[i], pOverlays[i].pWork->pRecords,
                        pOverlays[i].pWork->nRecords * sizeof(ClipRecord));
                apIndex[i] = Circular_MemAllocFunc(pOverlays[i].pWork->nIndexEntries * 2, MEMTYPE_HIGH, 0,
                                                   "skalib.c", 2088);
                Mem_cpy(apIndex[i], pOverlays[i].pWork->pIndex, pOverlays[i].pWork->nIndexEntries * 2);
                apTree[i] = Circular_MemAllocFunc(pOverlays[i].nTreeSize, MEMTYPE_HIGH, 0, "skalib.c", 2090);
                Mem_cpy(apTree[i], pOverlays[i].pWork->pTree, pOverlays[i].nTreeSize);
            }
            if (!SKALIB_TrimToFit(&ctx, pLib, pOverlays, nOverlays, 0)) {
                gUnreadClipBankStats[nSlot].nKeep = gClipsPerLeaf;
                gUnreadClipBankStats[nSlot].nTrimmed = 0;
                ctx.nTarget = nBudget;
                gUnreadClipBankStats[nSlot].nBytes = ctx.nBytes;
                nClips = nUntrimmedClips;
                ctx.nBytes = nSavedBytes;
                nBytesBefore = ctx.nBytes;
                Mem_cpy(pLib->pRecords, pRecordsCopy, pLib->nRecords * sizeof(ClipRecord));
                Mem_cpy(pLib->pIndex, pIndexCopy, pLib->nIndexEntries * 2);
                Mem_cpy(pLib->pTree, pTreeCopy, pLib->nTreeSize);
                for (i = 0; i < nOverlays; i++) {
                    Mem_cpy(pOverlays[i].pWork->pRecords, apRecords[i],
                            pOverlays[i].pWork->nRecords * sizeof(ClipRecord));
                    Mem_cpy(pOverlays[i].pWork->pIndex, apIndex[i], pOverlays[i].pWork->nIndexEntries * 2);
                    Mem_cpy(pOverlays[i].pWork->pTree, apTree[i], pOverlays[i].nTreeSize);
                }
                if (!SKALIB_TrimToFit(&ctx, pLib, pOverlays, nOverlays, 1)) {
                    // it still does not fit: the bank is made as big as it takes
                    if (nSlot == ANIM_SLOT_FEMALE || !bBothSlots) {
                        nBudget = ctx.nBytes;
                    } else {
                        nBudget = ctx.nBytes;
                        gMaleBankShare = nBudget / (f32)SKALIB_BANK_BYTES;
                    }
                }
            }
            Circular_MemFreeFunc(pRecordsCopy);
            Circular_MemFreeFunc(pIndexCopy);
            Circular_MemFreeFunc(pTreeCopy);
            for (i = 0; i < nOverlays; i++) {
                Circular_MemFreeFunc(apRecords[i]);
                Circular_MemFreeFunc(apIndex[i]);
                Circular_MemFreeFunc(apTree[i]);
            }
            gUnreadClipBankStats[nSlot].nBytes = ctx.nBytes - nTableBytes;
            gUnreadClipBankStats[nSlot].nKeep = ctx.nKeep;
            gUnreadClipBankStats[nSlot].nTrimmed = nBytesBefore - ctx.nBytes;
            gUnreadClipBankStats[nSlot].nMaxUsers = ctx.nMaxUsers;
        }
        gUnreadClipBankStats[nSlot].nBudget = nBudget;
        gUnreadClipBankStats[nSlot].nCopiedBytes = 0;
        pBank = gClipBanks[nSlot];
        if (pBank == NULL) {
            pBank = Circular_MemAllocFunc(nBudget, MEMTYPE_LOW, 0x40, "skalib.c", 2159);
        }
        nRet = nBudget;
    } else {
        pBank = Circular_MemAllocFunc(nTotal, MEMTYPE_LOW, 0x40, "skalib.c", 2175);
        nRet = nTotal;
    }
    pBank->nClips = nClips;
    pBank->uId = 0;
    pBank->pFile = NULL;
    pBank->ppClips = (void**)((u8*)pBank + sizeof(TSKABank));
    for (n = 0; n < nClips; n++) {
        pBank->ppClips[n] = NULL;
    }
    pBank->pUnreadClipBytes = (u8*)pBank->ppClips + nClipTableBytes;
    pSlot->pEnd = pBank->pUnreadClipBytes + nUnreadTableBytes;
    gClipBanks[nSlot] = pBank;
done:
    return nRet;
}

// The clip bank memory lent for save file image nImage, of uSize bytes: in the one bank when only one of the
// golfer slots has one, otherwise in the bank of slot nImage.
static inline u8* SKALIB_GetLentMemory(int nImage, u32 uSize) {
    if (gClipBanks[ANIM_SLOT_MALE] != NULL && gClipBanks[ANIM_SLOT_FEMALE] == NULL) {
        return (u8*)gClipBanks[ANIM_SLOT_MALE] + nImage * uSize;
    }
    if (gClipBanks[ANIM_SLOT_MALE] == NULL && gClipBanks[ANIM_SLOT_FEMALE] != NULL) {
        return (u8*)gClipBanks[ANIM_SLOT_FEMALE] + nImage * uSize;
    }
    return (u8*)gClipBanks[nImage];
}

// Lends clip bank memory to the memory card code for a save file image (MC_IMAGE_), and returns it. The
// clips there wait in ARAM until SKALIB_ReclaimBankMemory.
u8* SKALIB_LendBankMemory(int nImage) {
    u32 uSize = MC_GetSaveImageSize();
    u8* pMemory;

    if (gClipBanks[ANIM_SLOT_MALE] != NULL && gClipBanks[ANIM_SLOT_FEMALE] == NULL) {
        pMemory = (u8*)gClipBanks[ANIM_SLOT_MALE] + nImage * uSize;
    } else if (gClipBanks[ANIM_SLOT_MALE] == NULL && gClipBanks[ANIM_SLOT_FEMALE] != NULL) {
        pMemory = (u8*)gClipBanks[ANIM_SLOT_FEMALE] + nImage * uSize;
    } else {
        pMemory = (u8*)gClipBanks[nImage];
    }
    gLentBankAramSizes[nImage] = uSize;
    if (gLentBankAram[nImage] == 0) {
        gLentBankAram[nImage] = GoARAM_Alloc(gLentBankAramSizes[nImage]);
    }
    GoARAM_WaitTransfer(GoARAM_CopyToAram(pMemory, gLentBankAram[nImage], gLentBankAramSizes[nImage]));
    return pMemory;
}

// Takes back the memory lent for a save file image: its clips return from ARAM, and the ARAM is freed.
void SKALIB_ReclaimBankMemory(int nImage) {
    u32 uSize = MC_GetSaveImageSize();

    GoARAM_WaitTransfer(GoARAM_CopyFromAram(SKALIB_GetLentMemory(nImage, uSize), gLentBankAram[nImage],
                                            gLentBankAramSizes[nImage]));
    if (gLentBankAram[nImage] != 0) {
        GoARAM_Free(gLentBankAram[nImage]);
        gLentBankAram[nImage] = 0;
    }
}

// Rounds a size up to the 32 bytes an ARAM transfer moves at a time.
#define ARAM_ROUND_UP(uRounded, nBytes)             \
    (uRounded) = (nBytes);                          \
    if ((nBytes) & 31) {                            \
        (uRounded) = (((nBytes) >> 5) + 1) << 5;    \
    }

// Copies a sac file's clips still in use to their slot's bank, and their frames, ranges and keys to ARAM.
// nStreamId is a slot, for its own library's clips, or ANIM_SLOT_NUM and up for a golfer's overlay's: that
// golfer's merged library is then built too, and the size of its memory returned (otherwise 0).
s32 SKALIB_LoadSacClips(u8* pData, int nStreamId) {
    TSkeletonAnimation* pSrcClip;
    LibSlot* pSlot;
    LibOverlay* pOv;
    TSKABank* pBank;
    TSKALibrary* pWork;
    TSkeletonAnimation* pClip;
    u32 uAram;
    u32 n16BitAramStride;
    u32 n8BitAramStride;
    u8* p16BitFrame;
    u8* p8BitFrame;
    int nFrame;
    u32 nCopied;
    s32 nKeyBytes;
    s32 nRangeBytes;
    u32 nHeaderBytes;
    u32 nPad;
    s32 nBytes;
    u32 uRounded;
    u8* pOut;
    TSKALibrary* pMerged;
    s32 nSize;
    ClipRecord* pRec;
    int i;
    s32 nRet = 0;
    TSKALibrary* pSlotLib;
    u32 nSlot;
    u32 uAramStart;
    s32 nKeyAramBytes;
    s32 nRangeAramBytes;
    BuildCtx ctx;
    u32 nOverlay;
    u32 nOtherSlot;
    int nPlayer;
    u8 bFound;

    if (nStreamId < ANIM_SLOT_NUM) {
        nSlot = nStreamId;
        pSlot = &gLibSlots[nSlot];
        pSlotLib = pSlot->pLib;
        pWork = pSlotLib;
    } else {
        for (nSlot = 0; nSlot < ANIM_SLOT_NUM; nSlot++) {
            pSlot = &gLibSlots[nSlot];
            for (i = 0; i < pSlot->nOverlays; i++) {
                pOv = &pSlot->aOverlays[i];
                if (pOv->nStreamId == nStreamId) {
                    nSlot = pOv->pChar->nSlot;
                    pOv->nStreamId = -1;
                    goto found;
                }
            }
        }
    found:
        pSlotLib = pSlot->pLib;
        pWork = pOv->pWork;
    }
    if (pWork != NULL && pSlot->nOverlays != 0) {
        u32 aZeros[4] = {0, 0, 0, 0};

        pBank = gClipBanks[nSlot];
        pClip = (TSkeletonAnimation*)pSlot->pEnd;
        for (i = 0; i < pWork->nRecords; i++) {
            pRec = &pWork->pRecords[i];
            if (pRec->nUsers <= 0 || pRec->nFileBytes == 0) continue;
            pBank->ppClips[pSlot->nCopied] = pClip;
            SKA_SwapClip(pData + (uptr)pWork->pRecords[i].pClip);
            pSrcClip = (TSkeletonAnimation*)(pData + (uptr)pWork->pRecords[i].pClip);

            // in the bank: the clip up to its tracks, then those, its fixed rotations and base angles on
            // 16 bytes, its morph library, and which axes its frames hold
            nHeaderBytes = (u8*)pSrcClip->pTracks - (u8*)pSrcClip;
            Mem_cpy(pClip, pSrcClip, nHeaderBytes);
            nCopied = nHeaderBytes;
            pOut = (u8*)pClip + nHeaderBytes;
            if (pSrcClip->nTrackBytes != 0) {
                Mem_cpy(pOut, pSrcClip->pTracks, pSrcClip->nTrackBytes);
                pOut += pSrcClip->nTrackBytes;
                nCopied = nHeaderBytes + pSrcClip->nTrackBytes;
            }
            nPad = 16 - ((uptr)pOut & 15);
            if (nPad == 16) {
                nPad = 0;
            }
            if (nPad != 0) {
                Mem_cpy(pOut, aZeros, nPad);
                pOut += nPad;
                nCopied += nPad;
            }
            nBytes = pSrcClip->nFixedRotBytes + pSrcClip->nBaseAngleBytes;
            Mem_cpy(pOut, pSrcClip->p16BitFrames - nBytes, nBytes);
            pOut += nBytes;
            nCopied += nBytes;
            if (pSrcClip->nMtaLibBytes != 0) {
                Mem_cpy(pOut, pSrcClip->pMtaLib, pClip->nMtaLibBytes);
                pClip->pMtaLib = (MtaLib*)pOut;
                pOut += pClip->nMtaLibBytes;
                nCopied += pClip->nMtaLibBytes;
            } else {
                pClip->pMtaLib = NULL;
            }
            nBytes = (pClip->nTracks * 2 + 31) / 32 * 4;
            Mem_cpy(pOut, pSrcClip->p8BitAxes, nBytes);
            pClip->p8BitAxes = (u32*)pOut;
            pOut += nBytes;
            nCopied += nBytes;
            Mem_cpy(pOut, pSrcClip->p16BitAxes, nBytes);
            pClip->p16BitAxes = (u32*)pOut;
            nCopied += nBytes;

            // in ARAM: its 16-bit frames, its 8-bit frames, its ranges and its keys
            ARAM_ROUND_UP(uRounded, pClip->n16BitStride * 2);
            n16BitAramStride = uRounded;
            ARAM_ROUND_UP(uRounded, pClip->n8BitStride);
            n8BitAramStride = uRounded;
            p16BitFrame = pSrcClip->p16BitFrames;
            p8BitFrame = pSrcClip->p8BitFrames;
            pClip->n16BitBytes = n16BitAramStride * pClip->nFrames;
            pClip->n8BitBytes = n8BitAramStride * pClip->nFrames;
            nSize = pClip->n16BitBytes + pClip->n8BitBytes;
            nKeyBytes = pClip->nKeyBytes;
            ARAM_ROUND_UP(uRounded, nKeyBytes);
            nKeyAramBytes = uRounded;
            nRangeBytes = pClip->nRangeBytes;
            ARAM_ROUND_UP(uRounded, nRangeBytes);
            nRangeAramBytes = uRounded;
            uAram = GoARAM_Alloc(nKeyAramBytes + nRangeAramBytes + nSize);
            uAramStart = uAram;
            if (pClip->n16BitBytes != 0) {
                for (nFrame = 0; nFrame < pClip->nFrames; nFrame++) {
                    Mem_cpy(gpSKAAram16BitFrame, p16BitFrame, pClip->n16BitStride * 2);
                    GoARAM_WaitTransfer(GoARAM_CopyToAram(gpSKAAram16BitFrame, uAram, n16BitAramStride));
                    uAram += n16BitAramStride;
                    p16BitFrame += pClip->n16BitStride * 2;
                }
            }
            if (pClip->n8BitBytes != 0) {
                for (nFrame = 0; nFrame < pClip->nFrames; nFrame++) {
                    Mem_cpy(gpSKAAram8BitFrame, p8BitFrame, pClip->n8BitStride);
                    GoARAM_WaitTransfer(GoARAM_CopyToAram(gpSKAAram8BitFrame, uAram, n8BitAramStride));
                    uAram += n8BitAramStride;
                    p8BitFrame += pClip->n8BitStride;
                }
            }
            pClip->n16BitStride = (s32)n16BitAramStride / 2;
            pClip->n8BitStride = n8BitAramStride;
            if (nRangeBytes != 0) {
                Mem_cpy(gpSKAAramRanges, pSrcClip->pRanges, pClip->nRangeBytes);
                GoARAM_WaitTransfer(GoARAM_CopyToAram(gpSKAAramRanges, uAram, nRangeAramBytes));
                uAram += nRangeAramBytes;
            }
            pClip->nRangeBytes = nRangeAramBytes;
            if (nKeyBytes != 0) {
                Mem_cpy(gpSKAAramKeys, pSrcClip->pKeys, pClip->nKeyBytes);
                GoARAM_WaitTransfer(GoARAM_CopyToAram(gpSKAAramKeys, uAram, nKeyAramBytes));
            }
            pClip->nKeyBytes = nKeyAramBytes;
            SKA_PatchMemory(pClip, uAramStart);

            pBank->uId += nCopied;
            pClip = (TSkeletonAnimation*)((u8*)pClip + nCopied);
            gUnreadClipBankStats[nSlot].nCopiedBytes += nCopied;
            pWork->pRecords[i].pClip = pBank->ppClips[pSlot->nCopied];
            pWork->pRecords[i].uFlags |= CLIPRECORD_IN_BANK;
            pSlot->nCopied++;
        }
        pSlot->pEnd = (u8*)pClip;
        if (nStreamId >= ANIM_SLOT_NUM) {
            nSize = sizeof(TSKALibrary) + pWork->nTreeSize + pWork->nClips * sizeof(void*);
            pMerged = pOv->pChar->pLib;
            nRet += SKALIB_MERGED_BYTES;
            Mem_cpy(pMerged, pWork, IGSKA_NUM * sizeof(pWork->aGroups[0]));
            pMerged->nUnread = pWork->nUnread;
            pMerged->nDefault = pWork->nDefault;
            pMerged->pTree = (u8*)pMerged + sizeof(TSKALibrary);
            pMerged->ppClips = (void**)(pMerged->pTree + pWork->nTreeSize);
            pMerged->pIndex = NULL;
            pMerged->pFile = pMerged;
            pMerged->nUnreadSize = nSize;
            pMerged->pClipData = NULL;
            pMerged->uFlags = pWork->uFlags;
            pMerged->nRecords = 0;
            pMerged->nTreeSize = 0;
            pMerged->nClips = 0;
            pMerged->pBank = pBank;
            if (pOv->pChar->pRecords == NULL) {
                pOv->pChar->pRecords = Circular_MemAllocFunc(pWork->nClips * sizeof(ClipRecord), MEMTYPE_LOW,
                                                             0, "skalib.c", 2943);
            }
            ctx.pLib = pMerged;
            ctx.pRecords = pOv->pChar->pRecords;
            SKALIB_WalkLibraries(pSlotLib, pWork, (SKALIBWalkFn)SKALIB_BuildMergedLibraryCallback, &ctx);
            if (pMerged->nTreeSize & 15) {
                pMerged->nTreeSize = ((pMerged->nTreeSize >> 4) + 1) << 4;
            }
            pOv->pChar->pLib = pMerged;
        } else {
            // looks for each player's overlay in the slot, and does nothing with it
            for (nPlayer = 0; nPlayer < gSession.nNumPlayers; nPlayer++) {
                bFound = 0;
                for (nOtherSlot = 0; nOtherSlot < ANIM_SLOT_NUM; nOtherSlot++) {
                    if (bFound) break;
                    pSlot = &gLibSlots[nSlot];
                    for (nOverlay = 0; nOverlay < pSlot->nOverlays; nOverlay++) {
                        if (pSlot->aOverlays[nOverlay].pChar == gPlayers[nPlayer].pCharacterAnim) {
                            bFound = 1;
                            break;
                        }
                    }
                }
            }
        }
    }
    return nRet;
}

// Frees each slot's library and overlays once their clips are in the banks, and lets the next sac files fill
// the bank from its start. During a reload between holes only the current slot's.
void SKALIB_FreeWorkCopies(void) {
    LibSlot* pSlot;
    int k;
    u32 i;
    LibOverlay* pOv;

    for (i = 0; i < ANIM_SLOT_NUM; i++) {
        pSlot = &gLibSlots[i];
        if (gbSacReloading != 0 && i != gCurLibSlot) continue;
        if (pSlot->nOverlays != 0) {
            for (k = 0; pSlot->nOverlays > k; k++) {
            }
            for (k = 0; k < pSlot->nOverlays; k++) {
                pOv = &pSlot->aOverlays[k];
                SKALIB_FreeLibrary(pOv->pWork);
                pOv->pWork = NULL;
                pOv->nStreamId = -1;
            }
            pSlot->nCopied = 0;
        }
        if (pSlot->pLib != NULL) {
            SKALIB_FreeLibrary(pSlot->pLib);
        }
        pSlot->pLib = NULL;
    }
}

// Frees the copies of each slot's library and overlays as they came off the disc, and empties its list of
// overlays.
static void SKALIB_FreeFileCopies(void) {
    LibSlot* pSlot;
    LibOverlay* pOv;
    u32 i;
    int j;

    for (i = 0; i < ANIM_SLOT_NUM; i++) {
        pSlot = &gLibSlots[i];
        if (pSlot->nOverlays != 0) {
            for (j = 0; j < pSlot->nOverlays; j++) {
                pOv = &pSlot->aOverlays[j];
                Circular_MemFreeFunc(pOv->pCopy);
                pOv->pCopy = NULL;
            }
        }
        pSlot->nOverlays = 0;
        if (pSlot->pCopy != NULL) {
            Circular_MemFreeFunc(pSlot->pCopy);
        }
        pSlot->pCopy = NULL;
    }
}

// Puts the custom animations of a slot's created golfers into their overlays.
void SKALIB_ApplySlotCustomAnims(int nSlot) {
    LibSlot* pSlot = &gLibSlots[nSlot];
    LibOverlay* pOv;
    int nOverlays = pSlot->nOverlays;
    int i;

    if (nOverlays != 0) {
        pOv = pSlot->aOverlays;
        for (i = 0; i < nOverlays; pOv++, i++) {
            if (pOv->bCustomAnims) {
                SKALIB_ApplyCustomAnims(pOv, nSlot, pOv->pChar->nPlayer);
            }
        }
    }
}

// Sets the round's limits and plans each slot's clip bank, before the sac files are loaded. The sizes are
// added up, and the sum not used.
void SKALIB_PlanBanks(void) {
    u32 i;
    int nTotal = 0;

    SKALIB_SetBudgets();
    for (i = 0; i < ANIM_SLOT_NUM; i++) {
        nTotal += SKALIB_PlanBank(i);
    }
}

// Between holes: makes the next slot ready for its sac files again, so the hole gets a new choice of clips.
// The library and overlays are set up afresh from the copies kept as they came off the disc, and the slot's
// bank is planned again.
void SKALIB_ReloadSlot(void) {
    u32 nSlot = SKALIB_SelectNextSlot();
    u32 i;
    LibSlot* pSlot;
    int j;
    LibOverlay* pOv;
    TSkeletonAnimation* pClip;
    TSKALibrary* pLib;

    for (i = 0; i < gClipBanks[nSlot]->nClips; i++) {
        pClip = gClipBanks[nSlot]->ppClips[i];
        if (pClip != NULL && (pClip->uFlags & SKA_IN_ARAM)) {
            GoARAM_Free((uptr)pClip->p16BitFrames);
        }
    }
    pSlot = &gLibSlots[nSlot];
    if (pSlot->nOverlays != 0) {
        pSlot->pLib = Circular_MemAllocFunc(pSlot->nSize, MEMTYPE_HIGH, 0x40, "skalib.c", 3193);
        Mem_cpy(pSlot->pLib, pSlot->pCopy, pSlot->nSize);
        pLib = SKALIB_LoadLibrary((u8*)pSlot->pLib, SKALIB_GetBank(nSlot));
        pLib->pFile = pSlot->pLib;
        for (j = 0; j < pSlot->nOverlays; j++) {
            pOv = &pSlot->aOverlays[j];
            pOv->pWork = Circular_MemAllocFunc(pOv->nSize, MEMTYPE_HIGH, 0x40, "skalib.c", 3207);
            Mem_cpy(pOv->pWork, pOv->pCopy, pOv->nSize);
            SKALIB_LoadLibrary((u8*)pOv->pWork, SKALIB_GetBank(nSlot));
            pOv->nStreamId = pOv->nGolferId + ANIM_SLOT_NUM;
        }
    }
    SKALIB_ApplySlotCustomAnims(nSlot);
    AnimStream_SizeSlotClips(nSlot);
    SKALIB_PlanBank(nSlot);
}

// The clips a library has for an animation group, emotion, club class and key: *pCount of them, with their
// played mask in *ppUsed and the first one's index in *pFirst (each if asked for). An emotion the group lacks
// gets the neutral one's. Anything else that is missing gets the nearest default's, and a SKALIB_NO_ flag in
// *pFlags. NULL when a number is invalid, or when a group the library has leads to no clips and no default.
void** SKALIB_FindClips(TSKALibrary* pLib, int nGroup, int nEmotion, int nClub, int nKey, s32* pCount,
                        u32* pFlags, u32** ppUsed, s32* pFirst) {
    TSKALIBStateHeader* pGroupNode;
    TSKALIBClub* pClubNode;
    s32 nOffset;
    AnimLeaf* pLeaf;

    if (ppUsed != NULL) {
        *ppUsed = NULL;
    }
    if (nGroup >= 0 && nGroup < IGSKA_NUM && nEmotion >= 0 && nEmotion < SKAEMOTION_NUM &&
        nClub >= 0 && nClub < CLUBCLASS_NUM && nKey >= 0 && nKey < SKALIB_NUM_KEYS) {
        *pCount = 1;
        nOffset = pLib->aGroups[nGroup];
        if (nOffset < 0) {
            *pFlags |= SKALIB_NO_CLIPS;
            nOffset = pLib->nDefault;
        } else {
            pGroupNode = (TSKALIBStateHeader*)(pLib->pTree + nOffset);
            nOffset = pGroupNode->aEmotions[nEmotion];
            if (nOffset < 0 && nEmotion != SKAEMOTION_NEUTRAL) {
                nOffset = pGroupNode->aEmotions[SKAEMOTION_NEUTRAL];
            }
            if (nOffset < 0) {
                *pFlags |= SKALIB_NO_CLIPS;
                nOffset = pGroupNode->nDefault;
                if (nOffset < 0) {
                    nOffset = pLib->nDefault;
                    if (nOffset < 0) return NULL;
                }
            } else {
                nOffset = ((TSKALIBEmotion*)(pLib->pTree + nOffset))->aClubs[nClub];
                if (nOffset < 0) {
                    *pFlags |= SKALIB_NO_CLIPS;
                    nOffset = pGroupNode->nDefault;
                    if (nOffset < 0) {
                        nOffset = pLib->nDefault;
                        if (nOffset < 0) return NULL;
                    }
                } else {
                    pClubNode = (TSKALIBClub*)(pLib->pTree + nOffset);
                    nOffset = pClubNode->aKeys[nKey];
                    if (nOffset < 0) {
                        *pFlags |= SKALIB_NO_KEY_CLIPS;
                        nOffset = pClubNode->nDefault;
                        if (nOffset < 0) {
                            nOffset = pGroupNode->nDefault;
                            if (nOffset < 0) {
                                nOffset = pLib->nDefault;
                                if (nOffset < 0) return NULL;
                            }
                        }
                    }
                }
            }
        }
        pLeaf = (AnimLeaf*)(pLib->pTree + nOffset);
        *pCount = pLeaf->nCount;
        if (ppUsed != NULL) {
            *ppUsed = &pLeaf->uMask;
        }
        if (pFirst != NULL) {
            *pFirst = pLeaf->nFirst;
        }
        return pLib->ppClips + pLeaf->nFirst;
    }
    return NULL;
}

// Whether the clip named szName is the reaction or pre-shot routine the player did last with this emotion and
// club class. *ppLastName gets where that name is kept, NULL for the other groups.
static u8 SKALIB_WasLastPlayed(int nPlayer, const char* szName, char** ppLastName, int nGroup, int nEmotion,
                               int nClub) {
    int nKind;
    int nOffset;

    *ppLastName = NULL;
    switch (nGroup) {
    case IGSKA_REACTION:
        nKind = LASTPLAYED_REACTION;
        break;
    case IGSKA_PRESHOT:
        nKind = LASTPLAYED_PRESHOT;
        break;
    default:
        return 0;
    }
    if (nPlayer < 0 || nPlayer >= LASTPLAYED_NUM_PLAYERS) return 0;
    // fake match: the name's place is added up as a byte offset
    nOffset = nPlayer * sizeof(gpLastPlayedClips[0]) + nKind * sizeof(gpLastPlayedClips[0][0]);
    nOffset += nEmotion * sizeof(gpLastPlayedClips[0][0][0]);
    nOffset += nClub * sizeof(gpLastPlayedClips[0][0][0][0]);
    *ppLastName = (char*)gpLastPlayedClips + nOffset;
    return strcmp(szName, (char*)gpLastPlayedClips + nOffset) == 0;
}

// Picks the clip a player's golfer plays for an animation group, emotion, club class and key: the one named
// szName, or one at random, if possible not played yet and not the last reaction or pre-shot routine again.
// NULL when there is none.
void* SKALIB_PickClip(int nPlayer, TSKALibrary* pLib, int nGroup, int nEmotion, int nClub, int nKey,
                      u32* pFlags, const char* szName) {
    s32 nCount;
    u32* pUsed;
    char* szLastName;
    void** ppClips;
    int nPick;
    u32 uUsed;
    u32 uBit;
    u32 uAll;
    void* pClip;

    SKALIB_FindClips(pLib, nGroup, nEmotion, nClub, nKey, &nCount, pFlags, &pUsed, NULL);
    if (AnimStream_IsStreamed(nGroup, nEmotion, nClub, (*pFlags & SKALIB_NO_KEY_CLIPS) ? -1 : nKey)) {
        pClip = AnimStream_GetClip(nPlayer, nGroup, nEmotion, nClub);
        if (pClip != NULL) return pClip;
    }
    if (nGroup >= 0 && nGroup < IGSKA_NUM) {
        ppClips = SKALIB_FindClips(pLib, nGroup, nEmotion, nClub, nKey, &nCount, pFlags, &pUsed, NULL);
        if (ppClips != NULL && nCount > 0) {
            if (szName == NULL) {
                szLastName = NULL;
                nPick = SKALIB_GetRandomIndex(*pUsed, nCount);
                if (nCount > 1
                    && SKALIB_WasLastPlayed(nPlayer, ((TSkeletonAnimation*)ppClips[nPick])->szName,
                                            &szLastName, nGroup, nEmotion, nClub)) {
                    if (++nPick >= nCount) {
                        nPick = 0;
                    }
                }
                if (nPick < 32 && pUsed != NULL) {
                    uUsed = *pUsed;
                    uAll = (1 << nCount) - 1;
                    if ((uAll & uUsed) == uAll) {
                        uUsed = 1 << nPick;
                    } else {
                        uBit = 1 << nPick;
                        while (uUsed & uBit) {
                            if (++nPick >= nCount) {
                                nPick = 0;
                            }
                            uBit = 1 << nPick;
                        }
                        uUsed |= uBit;
                        if ((uAll & uUsed) == uAll) {
                            uUsed = 1 << nPick;
                        }
                    }
                    if (szLastName != NULL) {
                        strcpy(szLastName, ((TSkeletonAnimation*)ppClips[nPick])->szName);
                    }
                    *pUsed |= uUsed;
                }
                return ppClips[nPick];
            }
            return SKALIB_FindClipByName(pLib, szName);
        }
    }
    return NULL;
}

// A random index below nCount: the first of up to three tries that is not in the played mask uUsed, or the
// third.
static int SKALIB_GetRandomIndex(u32 uUsed, int nCount) {
    int nTries = 0;
    u32 nPick;

    do {
        nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nCount;
        if (!((1 << nPick) & uUsed)) break;
    } while (++nTries < 3);
    return nPick;
}

// Byte-swaps a clip bank file's header in place, up to pFile. The id stays as it is on disc, as a
// library's does.
static void SKALIB_SwapBankHeader(void* pHeader) {
    SwapField aFields[5] = {{8, -8}, {4, 4}, {4, 4}, {4, 4}, {4, 4}};
    void* pSrc = pHeader;
    void* pDst = pHeader;

    ByteSwap_Records(&pSrc, &pDst, aFields, 5, 1);
}

// These four byte-swap one node or leaf of a library's clip tree: a TSKALIBStateHeader, a TSKALIBEmotion, a
// TSKALIBClub and an AnimLeaf.
static void SKALIB_SwapGroupNode(void* pSrc, void* pDst) {
    SwapField aFields[3] = {{2, 2}, {0x10, 2}, {2, 1}};

    ByteSwap_Records(&pSrc, &pDst, aFields, 3, 1);
}

static void SKALIB_SwapEmotionNode(void* pSrc, void* pDst) {
    SwapField aFields[2] = {{12, 2}, {2, 1}};

    ByteSwap_Records(&pSrc, &pDst, aFields, 2, 1);
}

static void SKALIB_SwapClubNode(void* pSrc, void* pDst) {
    SwapField aFields[5] = {{2, 2}, {2, 2}, {0x16, 2}, {2, 2}, {4, 4}};

    ByteSwap_Records(&pSrc, &pDst, aFields, 5, 1);
}

static void SKALIB_SwapLeaf(void* pSrc, void* pDst) {
    SwapField aFields[3] = {{2, 2}, {2, 2}, {4, 4}};

    ByteSwap_Records(&pSrc, &pDst, aFields, 3, 1);
}

// Byte-swaps a library's clip tree, each node before what it leads to.
static void SKALIB_SwapTree(TSKALibrary* pLib, u8* pSrc, u8* pDst) {
    int nGroup;
    int nEmotion;
    int nClub;
    int nKey;
    s32 nOffset;
    TSKALIBStateHeader* pGroupNode;
    TSKALIBEmotion* pEmotionNode;
    TSKALIBClub* pClubNode;

    if (pLib->nDefault >= 0) {
        SKALIB_SwapLeaf(pSrc + pLib->nDefault, pDst + pLib->nDefault);
    }
    for (nGroup = 0; nGroup < IGSKA_NUM; nGroup++) {
        nOffset = pLib->aGroups[nGroup];
        if (nOffset < 0) continue;
        pGroupNode = (TSKALIBStateHeader*)(pDst + nOffset);
        SKALIB_SwapGroupNode(pSrc + nOffset, pGroupNode);
        if (pGroupNode->nDefault >= 0) {
            SKALIB_SwapLeaf(pSrc + pGroupNode->nDefault, pDst + pGroupNode->nDefault);
        }
        for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
            nOffset = pGroupNode->aEmotions[nEmotion];
            if (nOffset <= 0) continue;
            pEmotionNode = (TSKALIBEmotion*)(pDst + nOffset);
            SKALIB_SwapEmotionNode(pSrc + nOffset, pEmotionNode);
            for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                nOffset = pEmotionNode->aClubs[nClub];
                if (nOffset <= 0) continue;
                pClubNode = (TSKALIBClub*)(pDst + nOffset);
                SKALIB_SwapClubNode(pSrc + nOffset, pClubNode);
                if (pClubNode->nDefault >= 0) {
                    SKALIB_SwapLeaf(pSrc + pClubNode->nDefault, pDst + pClubNode->nDefault);
                }
                for (nKey = 0; nKey < SKALIB_NUM_KEYS; nKey++) {
                    nOffset = pClubNode->aKeys[nKey];
                    if (nOffset > 0) {
                        SKALIB_SwapLeaf(pSrc + nOffset, pDst + nOffset);
                    }
                }
            }
        }
    }
}

// Makes an animation library file ready to use, in place. A library whose clips are in a bank takes them from
// pBank (NULL if there is none), and one with SKALIB_OWN_CLIPS loads its own. Any other gets no clip table:
// its clips come in a sac file.
TSKALibrary* SKALIB_LoadLibrary(u8* pData, TSKABank* pBank) {
    SwapField aLibFields[19] = {{0x100, 4}, {8, -8}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4},
                                {4, 4},     {4, 4},  {4, 4}, {4, -4}, {4, 4}, {4, 4}, {4, 4},
                                {4, 4},     {4, 4},  {4, 4}, {2, 2}, {2, 2}};
    SwapField aRecordFields[7] = {{0x10, -1}, {2, 2}, {2, 2}, {4, 4}, {4, 4}, {4, 4}, {4, 4}};
    void* pDst;
    void* pSrc;
    u32 nPad;
    TSKALibrary* pLib;
    int i;

    nPad = 16 - ((uptr)pData & 15);
    if (nPad == 16) {
        nPad = 0;
    }
    pLib = (TSKALibrary*)(pData + nPad);
    pLib->pFile = pData;
    pData = (u8*)pLib;
    pData = pData + sizeof(TSKALibrary);
    pDst = pSrc = pLib;
    ByteSwap_Records(&pSrc, &pDst, aLibFields, 19, 1);
    if (pLib->pBank != NULL) {
        if (pBank == NULL) return NULL;
        // the clip table holds the clips' numbers in the bank
        pLib->pClipData = NULL;
        pLib->ppClips = (void**)pData;
        pData += pLib->nClips * 4;
        pLib->nIndexEntries = pLib->nClips;
        pLib->pTree = pData;
        pDst = pSrc = pLib->ppClips;
        BYTESWAP_SWAPDATA((u8**)&pSrc, pDst, pLib->nClips * 4, 4);
        if (pLib->uId != pBank->uId) {
            // the wrong bank: every clip is its first
            for (i = 0; i < pLib->nClips; i++) {
                pLib->ppClips[i] = pBank->ppClips[0];
            }
        } else {
            for (i = 0; i < pLib->nClips; i++) {
                pLib->ppClips[i] = pBank->ppClips[(uptr)pLib->ppClips[i]];
            }
        }
        pLib->pBank = pBank;
    } else {
        // the index, the records, the tree and then the library's own clips
        pLib->pIndex = (s16*)pData;
        pData += pLib->nClips * 2;
        pLib->nIndexEntries = pLib->nClips;
        if ((uptr)pData & 15) {
            pData = (u8*)((((uptr)pData >> 4) + 1) << 4);
        }
        pLib->pRecords = (ClipRecord*)pData;
        pData += pLib->nRecords * sizeof(ClipRecord);
        pLib->pTree = pData;
        pData += pLib->nTreeSize;
        pDst = pSrc = pLib->pIndex;
        BYTESWAP_SWAPDATA((u8**)&pSrc, pDst, pLib->nClips * 2, 2);
        pDst = pSrc = pLib->pRecords;
        ByteSwap_Records(&pSrc, &pDst, aRecordFields, 7, pLib->nRecords);
        if (pLib->uFlags & SKALIB_OWN_CLIPS) {
            if ((uptr)pData & 15) {
                pData = (u8*)((((uptr)pData >> 4) + 1) << 4);
            }
            pLib->pClipData = pData;
            pLib->ppClips = Circular_MemAllocFunc(pLib->nClips * 4, MEMTYPE_LOW, 0x40, "skalib.c", 4164);
            for (i = 0; i < pLib->nRecords; i++) {
                pLib->pRecords[i].pClip =
                    SKA_LoadFromMem(pLib->pClipData + (uptr)pLib->pRecords[i].pClip, NULL, 16);
            }
            for (i = 0; i < pLib->nClips; i++) {
                pLib->ppClips[i] = pLib->pRecords[pLib->pIndex[i]].pClip;
            }
        } else {
            pLib->pClipData = NULL;
            pLib->ppClips = NULL;
        }
        pLib->pBank = NULL;
    }
    pDst = pSrc = pLib->pTree;
    SKALIB_SwapTree(pLib, pSrc, pDst);
    return pLib;
}

// Makes a clip bank file ready to use, in place: its header, its table of clips and the clips themselves.
static TSKABank* SKALIB_LoadBank(u8* pFile, u32 uAlign) {
    u32 uUnused;
    u8* pSrc;
    u32 nPad;
    TSKABank* pBank;
    int i;
    u8* pData;

    pData = pFile;
    nPad = uAlign - ((uptr)pData & (uAlign - 1));
    if (nPad == uAlign) {
        nPad = 0;
    }
    pBank = (TSKABank*)(pData + nPad);
    SKALIB_SwapBankHeader(pData + nPad);
    pBank->pFile = NULL;
    pData += sizeof(TSKABank);
    pBank->ppClips = (void**)pData;
    pSrc = (u8*)pBank->ppClips;
    BYTESWAP_SWAPDATA(&pSrc, (u8*)pBank->ppClips, pBank->nClips * 4, 4);
    pData += pBank->nClips * 4;
    nPad = 16 - ((uptr)pData & 15);
    if (nPad == 16) {
        nPad = 0;
    }
    pData += nPad;
    for (i = 0; i < pBank->nClips; i++) {
        pBank->ppClips[i] = SKA_LoadFromMem(pData + (uptr)pBank->ppClips[i], &uUnused, 16);
    }
    return pBank;
}

// The 'SAL ' handler: a slot's animation library, the object's id being the slot. It becomes the library of
// the slot's bank if its clips are there, otherwise the one the golfers' overlays are merged with. An object
// for no slot, or for one with a library of its bank, is freed.
static void SKALIB_LibraryStreamCallback(TStreamData* pObject) {
    u8 bFree = 1;
    u32 nSlot = pObject->uId;
    TSKALibrary* pLib;

    if (nSlot < ANIM_SLOT_NUM && gBankLibs[nSlot] == NULL) {
        gLibSlots[nSlot].pCopy = Circular_MemAllocFunc(pObject->uSize, MEMTYPE_LOW, 0x40, "skalib.c", 4520);
        Mem_cpy(gLibSlots[nSlot].pCopy, pObject->pData, pObject->uSize);
        gLibSlots[nSlot].nSize = pObject->uSize;
        pLib = SKALIB_LoadLibrary(pObject->pData, SKALIB_GetBank(nSlot));
        pLib->pFile = pObject;
        if (pLib->pBank != NULL) {
            gBankLibs[nSlot] = pLib;
        } else {
            gLibSlots[nSlot].pLib = pLib;
        }
        bFree = 0;
    }
    if (bFree) {
        Circular_MemFreeFunc(pObject);
    }
}

// The 'BNK ' handler: a slot's clip bank, the object's id being the slot. It waits in ARAM until
// SKALIB_RestoreBank.
static void SKALIB_BankStreamCallback(TStreamData* pObject) {
    u32 nSlot = pObject->uId;

    gClipBankFiles[nSlot] = pObject;
    SKALIB_ParkBank(nSlot);
}

// Makes a clip bank file the bank of its slot, or frees it when the slot has one.
static void SKALIB_InstallBank(TStreamData* pObject) {
    u8 bFree = 1;
    u32 nSlot = pObject->uId;

    if (nSlot < ANIM_SLOT_NUM && gClipBanks[nSlot] == NULL) {
        gClipBanks[nSlot] = SKALIB_LoadBank(pObject->pData, 16);
        bFree = 0;
        gClipBanks[nSlot]->pFile = pObject;
    }
    if (bFree) {
        Circular_MemFreeFunc(pObject);
    }
}

// Lets go of a slot's clip bank without freeing anything: in the menus, when a golfer is freed, its bank sits
// in the restore buffer, which the next golfer's then goes into.
void SKALIB_ReleaseBank(int nSlot) {
    if (gClipBanks[nSlot] != NULL) {
        if (gClipBanks[nSlot]->pFile != NULL) {
            gClipBanks[nSlot]->pFile = NULL;
            gClipBanks[nSlot] = NULL;
            gClipBankFiles[nSlot] = NULL;
        } else {
            gClipBanks[nSlot] = NULL;
        }
    }
    if (gClipBankFiles[nSlot] != NULL) {
        gClipBankFiles[nSlot] = NULL;
    }
}

// Moves a slot's clip bank file to ARAM, out of main memory. The male slot's also sets the size of the buffer
// the banks are restored into.
static void SKALIB_ParkBank(int nSlot) {
    if (gClipBankFiles[nSlot] != NULL) {
        gClipBankAramSizes[nSlot] = ((gClipBankFiles[nSlot]->uSize + USTREAM_DATA_ALIGN) / 32 + 1) * 32;
        if (gClipBankAram[nSlot] == 0) {
            gClipBankAram[nSlot] = GoARAM_Alloc(gClipBankAramSizes[nSlot]);
        }
        GoARAM_WaitTransfer(GoARAM_CopyToAram(gClipBankFiles[nSlot], gClipBankAram[nSlot],
                                              gClipBankAramSizes[nSlot]));
        if (gClipBankFiles[nSlot] != gpClipBankRestoreFile) {
            Circular_MemFreeFunc(gClipBankFiles[nSlot]);
        }
        gClipBankFiles[nSlot] = NULL;
        if (nSlot == ANIM_SLOT_MALE && gpClipBankRestoreFile == NULL) {
            gpClipBankRestoreFile = Circular_MemAllocFunc(gClipBankAramSizes[nSlot], MEMTYPE_LOW, 0x20,
                                                         "skalib.c", 4671);
        }
    }
}

// Brings a slot's clip bank back from ARAM for a golfer in the menus, unless it is in main memory already.
void SKALIB_RestoreBank(int nSlot) {
    if (gClipBankFiles[nSlot] == NULL) {
        gClipBankFiles[nSlot] = gpClipBankRestoreFile;
        GoARAM_WaitTransfer(GoARAM_CopyFromAram(gClipBankFiles[nSlot], gClipBankAram[nSlot],
                                                gClipBankAramSizes[nSlot]));
        gClipBankFiles[nSlot]->pData = (u8*)gClipBankFiles[nSlot] + USTREAM_DATA_ALIGN;
        SKALIB_InstallBank(gClipBankFiles[nSlot]);
    }
}

// Frees the ARAM the clip bank files wait in, and the buffer they are restored into.
static void SKALIB_FreeBankAram(void) {
    int i;

    for (i = 0; i < ANIM_SLOT_NUM; i++) {
        if (gClipBankAram[i] != 0) {
            GoARAM_Free(gClipBankAram[i]);
            gClipBankAram[i] = 0;
        }
    }
    if (gpClipBankRestoreFile != NULL) {
        Circular_MemFreeFunc(gpClipBankRestoreFile);
        gpClipBankRestoreFile = NULL;
    }
}

// Takes the animation libraries and clip banks out of the files being streamed.
void SKALIB_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('SAL ', SKALIB_LibraryStreamCallback);
    Stream_RegisterLoadChunkCallback('BNK ', SKALIB_BankStreamCallback);
}

void SKALIB_UnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('SAL ');
    Stream_UnregisterLoadChunkCallback('BNK ');
}

// Replaces the clips of an overlay's leaf with the ones named in aNames, over and over until the leaf is
// full. They come from the overlay's pool of custom animations (IGSKA_CUSTOM_ANIMS); a name that is not there
// leaves the clip it would replace. nKey below 0 is the club class's default leaf; nSlot is not used.
static void SKALIB_SetLeafClipsByName(LibOverlay* pOv, int nSlot, int nGroup, int nClub, int nEmotion,
                                      int nKey, char (*aNames)[16], int nNames) {
    int i;
    int j;
    s16* pToIndex;
    s16* pPoolIndex;
    AnimLeaf* pTo;
    AnimLeaf* pPool;
    ClipRecord* pRec;
    TSKALIBClub* pClubNode;
    s16 nOffset;
    int nGroupOffset;
    u8* pTree;
    u8* pPoolNode;
    s16* pEmotions;

    if (nNames == 0) return;
    nGroupOffset = pOv->pWork->aGroups[IGSKA_CUSTOM_ANIMS];
    if (nGroupOffset < 0) return;
    pTree = pOv->pWork->pTree;
    pPoolNode = pTree;
    pPoolNode += nGroupOffset;
    nOffset = ((TSKALIBStateHeader*)pPoolNode)->aEmotions[SKAEMOTION_NEUTRAL];
    if (nOffset < 0) return;
    nOffset = ((TSKALIBEmotion*)(pTree + nOffset))->aClubs[CLUBCLASS_DRIVER];
    if (nOffset < 0) return;
    nOffset = ((TSKALIBClub*)(pTree + nOffset))->nDefault;
    if (nOffset < 0) return;
    pPool = (AnimLeaf*)(pTree + nOffset);

    nGroupOffset = pOv->pWork->aGroups[nGroup];
    if (nGroupOffset < 0) return;
    pEmotions = ((TSKALIBStateHeader*)(pTree + nGroupOffset))->aEmotions;
    nOffset = pEmotions[nEmotion];
    if (nOffset < 0) return;
    nOffset = ((TSKALIBEmotion*)(pTree + nOffset))->aClubs[nClub];
    if (nOffset < 0) return;
    pClubNode = (TSKALIBClub*)(pTree + nOffset);
    if (nKey < 0) {
        nOffset = pClubNode->nDefault;
        if (nOffset < 0) return;
        pTo = (AnimLeaf*)(pTree + nOffset);
    } else {
        nOffset = pClubNode->aKeys[nKey];
        if (nOffset < 0) return;
        pTo = (AnimLeaf*)(pTree + nOffset);
    }

    for (i = 0; i < pTo->nCount; i++) {
        pToIndex = pOv->pWork->pIndex + pTo->nFirst;
        pPoolIndex = pOv->pWork->pIndex + pPool->nFirst;
        for (j = 0; j < pPool->nCount; j++) {
            pRec = &pOv->pWork->pRecords[pPoolIndex[j]];
            if (strcmp(pRec->szName, aNames[i % nNames]) == 0) {
                pToIndex[i] = pPoolIndex[j];
                pRec->nUsers++;
                break;
            }
        }
    }
}

// Puts the custom animations a player chose for the created golfer in place of the overlay's own: two of the
// reactions to a putt, and the swing with the driver and the fairway woods.
static void SKALIB_ApplyCustomAnims(LibOverlay* pOv, int nSlot, s32 nPlayer) {
    SKALIB_SetLeafClipsByName(pOv, nSlot, IGSKA_REACTION, CLUBCLASS_PUTTER, SKAEMOTION_BEST, -1,
                              gpSaveData[nPlayer].choices.aGoodPuttAnims,
                              gpSaveData[nPlayer].choices.nGoodPuttAnims);
    SKALIB_SetLeafClipsByName(pOv, nSlot, IGSKA_REACTION, CLUBCLASS_PUTTER, SKAEMOTION_VERY_BAD, -1,
                              gpSaveData[nPlayer].choices.aBadPuttAnims,
                              gpSaveData[nPlayer].choices.nBadPuttAnims);
    SKALIB_SetLeafClipsByName(pOv, nSlot, IGSKA_SWING, CLUBCLASS_DRIVER, SKAEMOTION_NEUTRAL, CLIPKEY_DRIVE,
                              &gpSaveData[nPlayer].choices.szSwingAnim,
                              gpSaveData[nPlayer].choices.nSwingAnims);
}

// The library of a golfer's overlay, or NULL when it has none or once it is merged.
TSKALibrary* SKALIB_GetCharacterOverlay(TCharacter* pCharacter) {
    int i;
    int nSlot;

    for (nSlot = ANIM_SLOT_MALE; nSlot <= ANIM_SLOT_FEMALE; nSlot++) {
        for (i = 0; i < gLibSlots[nSlot].nOverlays; i++) {
            if (gLibSlots[nSlot].aOverlays[i].pChar == pCharacter) {
                return gLibSlots[nSlot].aOverlays[i].pWork;
            }
        }
    }
    return NULL;
}

// The library of a character's slot that overlays are merged with; NULL once they are merged.
TSKALibrary* SKALIB_GetCharacterSlotLibrary(TCharacter* pCharacter) {
    return gLibSlots[pCharacter->nSlot].pLib;
}
