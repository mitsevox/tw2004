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

static void AnimLib_ApplyCustomAnims(LibOverlay* pOv, int nSlot, s32 n);
static void AnimLib_SetLeafClipsByName(LibOverlay* pOv, int nSlot, int nGroup, int nClub, int nStyle,
                                       int nKey, char* pNames, int nNames);
static u32  SKALIB_SelectNextSlot(void);
static void SKALIB_SetBudgets(void);
static u32  AnimLib_PlanBank(u32 nSlot);
static void AnimLib_FreeCopies(void);
static void ClipBank_FreeAram(void);

TStreamData* gClipBankFiles[ANIM_SLOT_NUM];
u32          gClipBankAramSizes[ANIM_SLOT_NUM];
u32          gClipBankAram[ANIM_SLOT_NUM];
LibSlot      gLibSlots[ANIM_SLOT_NUM];
TSKALibrary* gBankLibs[ANIM_SLOT_NUM];
TSKABank*    gClipBanks[ANIM_SLOT_NUM];
SlotStats    gClipBankStats[ANIM_SLOT_NUM];
u8           gSKAAram8BitFrameSpace[0x1DC];
u8           gSKAAram16BitFrameSpace[0x1DC];
u8           gSKAAramRangesSpace[0x6290];
u8           gSKAAramKeysSpace[0x6290];

s32 gTrimMinLeafClips = 3;
s32 gClipsPerLeaf = 6;
u32 gCurLibSlot = ANIM_SLOT_FEMALE;

f32          gSlot0BankShare;
u32          gAnimLibClearedInMenus;
char       (*gLastReactionClips)[2][SKAEMOTION_NUM][CLUBCLASS_NUM][16];
u32          gLentBankAramSizes[2];
u32          gLentBankAram[2];
s16*         gBuildClubNode;
s16*         gBuildEmotionNode;
s16*         gBuildGroupNode;
s32          gWalkKey;
s32          gWalkClub;
s32          gWalkEmotion;
s32          gWalkGroup;
u8           gSacReloading;
TStreamData* gClipBankRestoreFile;
u32          gClipBankBudget;
u8           gSlotsDoubleBuffered;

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

// Starts the animation library: no library, bank or overlay in any slot, no reaction played yet, and the
// buffers clips pass through to and from ARAM at 32-byte boundaries in the space kept for them here.
void SKALIB_InitModule(void) {
    int i;
    s32 j;

    gBankLibs[0] = NULL;
    gClipBanks[0] = NULL;
    gBankLibs[1] = NULL;
    gClipBanks[1] = NULL;
    gBankLibs[2] = NULL;
    gClipBanks[2] = NULL;
    gAnimLibClearedBuffer[0] = 0;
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
        gAnimLibClearedInMenus = 0;
    }
    gLastReactionClips = Circular_MemAllocFunc(LASTREACTION_NUM_PLAYERS * sizeof(*gLastReactionClips),
                                               MEMTYPE_LOW, 0, "skalib.c", 508);
    Mem_set(gLastReactionClips, 0, LASTREACTION_NUM_PLAYERS * sizeof(*gLastReactionClips));
    gpSKAAram8BitFrame = gSKAAram8BitFrameSpace;
    gpSKAAram8BitFrame = (u8*)((((uptr)gpSKAAram8BitFrame >> 5) + 1) << 5);
    gpSKAAram16BitFrame = gSKAAram16BitFrameSpace;
    gpSKAAram16BitFrame = (u8*)((((uptr)gpSKAAram16BitFrame >> 5) + 1) << 5);
    gpSKAAramRanges = gSKAAramRangesSpace;
    gpSKAAramRanges = (u8*)((((uptr)gpSKAAramRanges >> 5) + 1) << 5);
    gpSKAAramKeys = gSKAAramKeysSpace;
    gpSKAAramKeys = (u8*)((((uptr)gpSKAAramKeys >> 5) + 1) << 5);
}

static void SKALIB_FreeBank(TSKABank* pBank);

// Shuts the animation library down and frees what it still holds: the slots' library copies, the last
// reactions, and the banks with their libraries, their ARAM and the buffer they are restored into.
void SKALIB_CloseModule(void) {
    int i;

    AnimLib_FreeCopies();
    Circular_MemFreeFunc(gLastReactionClips);
    gLastReactionClips = NULL;
    for (i = 0; i < ANIM_SLOT_NUM; i++) {
        if (gBankLibs[i] != NULL) {
            SKALIB_FreeLibrary(gBankLibs[i]);
            gBankLibs[i] = NULL;
        }
        if (gClipBanks[i] != NULL) {
            // the restore buffer goes with the bank that sits in it
            if (gClipBanks[i]->pFile == gClipBankRestoreFile) {
                gClipBankRestoreFile = NULL;
            }
            SKALIB_FreeBank(gClipBanks[i]);
            gClipBanks[i] = NULL;
        }
    }
    ClipBank_FreeAram();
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
    return gSlotsDoubleBuffered;
}

// Picks the slot whose libraries are reloaded for the next hole, and returns it: the other one when the two
// take turns, otherwise the male one if it has overlays, else the female one.
static u32 SKALIB_SelectNextSlot(void) {
    if (SKALIB_IsDoubleBuffered()) {
        gCurLibSlot = (gCurLibSlot == ANIM_SLOT_MALE);
    } else if (Skalib_HasOverlays(ANIM_SLOT_MALE)) {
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
    gSlotsDoubleBuffered = 0;
    if (!Skalib_HasOverlays(ANIM_SLOT_MALE) || !Skalib_HasOverlays(ANIM_SLOT_FEMALE)) {
        gClipsPerLeaf = aSingleClipsPerLeaf[gSession.nNumPlayers - 1];
        gClipBankBudget = aBudgets[0];
    } else {
        nPlayers = gSession.nNumPlayers;
        if (nPlayers > 1) {
            gSlotsDoubleBuffered = 1;
        }
        gClipsPerLeaf = aDoubleClipsPerLeaf[nPlayers - 1];
        gClipBankBudget = aBudgets[nPlayers - 1];
    }
    gCurLibSlot = (Misc_RandFunc(RANDOM_PRESENTATION) & 1) ^ 1;
    if (gSlotsDoubleBuffered) {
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
        gSlot0BankShare = (f32)nMaleBytes / (f32)(nMaleBytes + nFemaleBytes);
        gSlot0BankShare = (gSlot0BankShare < 0.44f) ? 0.44f
                                                    : ((gSlot0BankShare > 0.56f) ? 0.56f : gSlot0BankShare);
    }
}

static f32 SKALIB_GetRandomFraction(void);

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

static void* AnimLib_ResolveRecord(TSKALibrary* pLib, int nRec, ClipRecord* pOut, u8 bLink);

// Space for a node or leaf at the end of the tree being built.
#define SKA_ALLOC(pLib, p, nSize)                  \
    (p) = (void*)((pLib)->pTree + (pLib)->nTreeSize); \
    (pLib)->nTreeSize += (nSize)

// Merge walk, build pass (AnimLib_MergeOverlay: pA the slot's library, pB the golfer's overlay):
// writes the merged clip tree into pCtx->pLib (a node for each group, style and club, kept in
// gBuildGroupNode, gBuildEmotionNode and gBuildClubNode while their children are written, and a leaf wherever
// either side has one) and fills each leaf's clips, each copied with its record into pCtx->pRecords
// (AnimLib_ResolveRecord): from the one side that has a leaf, from the overlay alone when its leaf
// replaces the library's (as SKALIB_MarkUnusedLeavesCallback marked them), or from both, the library's first.
// Group 20 takes only the library's. Copies taken from the library alone are flagged 2, as are the
// library's in a combined leaf at a streamed position. Always 0.
static int AnimLib_BuildCb(TSKALibrary* pA, TSKALibrary* pB, AnimLeaf* pLeafA, AnimLeaf* pLeafB,
                           BuildCtx* pCtx, int nLevel, int nIndex) {
    TSKALibrary*    pLib    = pCtx->pLib;
    ClipRecord* pRecs   = pCtx->pRecords;
    AnimLeaf*   pSrc    = NULL;
    TSKALibrary*    pSrcLib = NULL;
    AnimLeaf*   pNew    = NULL;
    u8          bKeep;
    int         bAny    = 0;
    s32         i;
    s16*        pIdx;
    u8          bFromA;

    if (pLeafA != NULL || pLeafB != NULL) {
        bAny = 1;
    }
    bAny   = (bAny != 0);
    bFromA = 0;
    switch (nLevel) {
    case SKALIBWALK_LIBRARY:
        for (i = 0; i < IGSKA_NUM; i++) {
            pLib->aGroups[i] = -1;
        }
        if (bAny) {
            pLib->nDefault = pLib->nTreeSize;
            SKA_ALLOC(pLib, pNew, 8);
        } else {
            pLib->nDefault = -1;
        }
        break;
    case SKALIBWALK_GROUP:
        pLib->aGroups[nIndex] = (s16)pLib->nTreeSize;
        SKA_ALLOC(pLib, gBuildGroupNode, 0x14);
        if (bAny) {
            gBuildGroupNode[0] = pLib->nTreeSize;
            SKA_ALLOC(pLib, pNew, 8);
        } else {
            gBuildGroupNode[0] = -1;
        }
        for (i = 0; i < SKAEMOTION_NUM; i++) {
            gBuildGroupNode[1 + i] = -1;
        }
        break;
    case SKALIBWALK_EMOTION:
        gBuildGroupNode[1 + nIndex] = pLib->nTreeSize;
        SKA_ALLOC(pLib, gBuildEmotionNode, 0xC);
        for (i = 0; i < CLUBCLASS_NUM; i++) {
            gBuildEmotionNode[i] = -1;
        }
        break;
    case SKALIBWALK_CLUB:
        gBuildEmotionNode[nIndex] = pLib->nTreeSize;
        SKA_ALLOC(pLib, gBuildClubNode, 0x20);
        if (bAny) {
            gBuildClubNode[1] = pLib->nTreeSize;
            SKA_ALLOC(pLib, pNew, 8);
        } else {
            gBuildClubNode[1] = -1;
        }
        for (i = 0; i < SKALIB_NUM_KEYS; i++) {
            gBuildClubNode[2 + i] = -1;
        }
        break;
    case SKALIBWALK_KEY:
        if (bAny) {
            gBuildClubNode[2 + nIndex] = pLib->nTreeSize;
            SKA_ALLOC(pLib, pNew, 8);
        } else {
            gBuildClubNode[2 + nIndex] = -1;
        }
        break;
    }
    if (pNew == NULL) return 0;
    bKeep = AnimStream_IsStreamed(gWalkGroup, gWalkEmotion, gWalkClub, gWalkKey);
    if (gWalkGroup == IGSKA_CUSTOM_ANIMS) {
        pLeafB = NULL;
    }
    if (pLeafA != NULL && pLeafB == NULL) {
        pSrc    = pLeafA;
        pSrcLib = pA;
        bFromA  = 1;
    } else if (pLeafA == NULL && pLeafB != NULL) {
    useB:
        pSrc    = pLeafB;
        pSrcLib = pB;
    } else if (pLeafA != NULL && pLeafB != NULL) {
        if ((pLeafA->uMask & ANIMLEAF_UNUSED) || !(pLeafB->uMask & ANIMLEAF_KEEP_LIBRARY)) {
            if (!bKeep || !(pLeafB->uMask & ANIMLEAF_KEEP_LIBRARY)) {
                // fake match: a jump into the other branch (without: 97.4%, not 99.8%)
                goto useB;
            }
        }
    } else {
        return 0;
    }
    if (pSrc != NULL) {
        pNew->nCount = pSrc->nCount;
        pNew->nFirst = pLib->nClips;
        pNew->uMask  = 0;
        pIdx         = pSrcLib->pIndex + pSrc->nFirst;
        for (i = 0; i < pNew->nCount; i++) {
            pLib->ppClips[pLib->nClips] = AnimLib_ResolveRecord(pSrcLib, *pIdx, &pRecs[pLib->nClips], bKeep);
            pIdx++;
            if (bFromA) {
                pRecs[pLib->nClips].uFlags |= CLIPRECORD_FROM_LIBRARY;
            }
            pLib->nClips++;
        }
    } else {
        pNew->nCount = pLeafA->nCount + pLeafB->nCount;
        pNew->nFirst = pLib->nClips;
        pNew->uMask  = 0;
        pIdx         = pA->pIndex + pLeafA->nFirst;
        for (i = 0; i < pLeafA->nCount; i++) {
            pLib->ppClips[pLib->nClips] = AnimLib_ResolveRecord(pA, *pIdx, &pRecs[pLib->nClips], bKeep);
            pIdx++;
            if (bFromA || bKeep) {
                pRecs[pLib->nClips].uFlags |= CLIPRECORD_FROM_LIBRARY;
            }
            pLib->nClips++;
        }
        pIdx = pB->pIndex + pLeafB->nFirst;
        for (i = 0; i < pLeafB->nCount; i++) {
            pLib->ppClips[pLib->nClips] = AnimLib_ResolveRecord(pB, *pIdx, &pRecs[pLib->nClips], bKeep);
            pIdx++;
            if (bFromA) {
                pRecs[pLib->nClips].uFlags |= CLIPRECORD_FROM_LIBRARY;
            }
            pLib->nClips++;
        }
    }
    return 0;
}

// Copies record nRec of a library into pOut, following it to where it was moved; flags the copy
// 2 when it was moved, 4 (keeping the original's nFileOffset unless it moved) when the original was
// linked (4) and bLink is set. Returns the clip, or NULL for a linked record.
static void* AnimLib_ResolveRecord(TSKALibrary* pLib, int nRec, ClipRecord* pOut, u8 bLink) {
    ClipRecord* pRec    = &pLib->pRecords[nRec];
    u8          bMoved  = 0;
    u8          bLinked = 0;
    s32         n20;
    s32         bMove;

    if ((pRec->uFlags & CLIPRECORD_STREAMED) && bLink) {
        bLinked = 1;
    }
    n20 = pRec->nFileOffset;
    while ((bMove = pRec->uFlags & CLIPRECORD_FROM_LIBRARY) || (pRec->uFlags & CLIPRECORD_FROM_OVERLAY)) {
        if (bMove) {
            bMoved = 1;
        }
        pRec = (ClipRecord*)pRec->pClip;
    }
    Mem_cpy(pOut, pRec, sizeof(ClipRecord));
    if (bMoved) {
        pOut->uFlags |= CLIPRECORD_FROM_LIBRARY;
    }
    if (bLinked) {
        pOut->uFlags |= CLIPRECORD_STREAMED;
    }
    if (bLinked && !bMoved) {
        pOut->nFileOffset = n20;
    }
    if (bLinked) return NULL;
    return pRec->pClip;
}

// Whether a slot has overlay libraries.
int Skalib_HasOverlays(int nSlot) {
    return gLibSlots[nSlot].nOverlays > 0;
}

// Cuts a library and its overlays down until their clips fit pCtx->nTarget: rounds of lowering
// the per-leaf limit, marking the surplus clips to drop (highest nFileBytes first, or at random), and
// dropping the marked ones from leaves longer than gTrimMinLeafClips (3 down to 1). First the overlays'
// clips are marked, then the library's. TRUE when the target was reached.
static u8 AnimLib_TrimToFit(MergeCtx* pCtx, TSKALibrary* pLib, LibOverlay* pOvs, int nOvs, u8 bBest) {
    int      nRet = 0;
    int      i;
    TSKALibrary* pOvLib;

    pCtx->nMaxUsers = 100000;
    gClipsPerLeaf    = 0;
    SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_FindMaxLeafClipsCallback, pCtx);
    for (i = 0; i < nOvs; i++) {
        SKALIB_WalkLibraries(NULL, pOvs[i].pWork, (SKALIBWalkFn)SKALIB_FindMaxLeafClipsCallback, pCtx);
    }
    pCtx->nKeep = gClipsPerLeaf;
    for (gTrimMinLeafClips = 3; gTrimMinLeafClips >= 1; gTrimMinLeafClips--) {
        while (pCtx->nKeep > gTrimMinLeafClips) {
            pCtx->nKeep--;
            for (i = 0; i < nOvs; i++) {
                pOvLib = pOvs[i].pWork;
                if (bBest) {
                    SKALIB_WalkLibraries(NULL, pOvLib, (SKALIBWalkFn)SKALIB_MarkLargestClipsCallback, pCtx);
                } else {
                    SKALIB_WalkLibraries(NULL, pOvLib, (SKALIBWalkFn)SKALIB_MarkRandomClipsCallback, pCtx);
                }
            }
            nRet = SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_DropMarkedClipsCallback, pCtx);
            if (nRet == 0) {
                for (i = 0; i < nOvs; i++) {
                    nRet = SKALIB_WalkLibraries(NULL, pOvs[i].pWork,
                                                (SKALIBWalkFn)SKALIB_DropMarkedClipsCallback, pCtx);
                    if (nRet != 0) break;
                }
            }
            if (nRet != 0) {
                // fake match: the shared exit as a jump (without: 90.9%, not 100%)
                goto done;
            }
        }
    }
    pCtx->nKeep = gClipsPerLeaf;
    for (gTrimMinLeafClips = 3; gTrimMinLeafClips >= 1; gTrimMinLeafClips--) {
        while (pCtx->nKeep > gTrimMinLeafClips) {
            pCtx->nKeep--;
            if (bBest) {
                SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_MarkLargestClipsCallback, pCtx);
            } else {
                SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_MarkRandomClipsCallback, pCtx);
            }
            nRet = SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_DropMarkedClipsCallback, pCtx);
            if (nRet != 0) {
                // fake match: the shared exit as a jump (without: 90.9%, not 100%)
                goto done;
            }
        }
    }
done:
    return nRet == 1;
}

// fake match: puts 1.0f in the constant pool ahead of AnimLib_PlanBank's 942080.0f (EA's
// order). Unused, so the linker strips it.
static f32 skalib_StrippedFn(f32 x) {
    return x + 1.0f;
}

// Plans the clip bank of slot nSlot from its library and overlays (nothing, 0, for a slot without
// overlays). Every leaf is trimmed to the per-leaf limit (SKALIB_TrimLeavesCallback; not in slot 2), the
// leaves the merge will not use are released (SKALIB_MarkUnusedLeavesCallback,
// SKALIB_ReleaseUnusedLeavesCallback), and
// each overlay clip is matched by name against the library's and earlier overlays' clips: a match
// shares the first one's record (flag 2 when it is the library's, 0x10 an overlay's). Outside slot
// 2, when the result is over the slot's budget (gClipBankBudget, or its share of 920 KB when double
// buffered), AnimLib_TrimToFit cuts it down with random picks; if that cannot fit, it starts again
// from saved copies with the best-ranked picks, and if even that cannot fit the budget becomes what
// is left (and slot 0's share is recomputed when both slots have overlays). What was spent goes
// into gClipBankStats. Allocates the bank (slots other than 2 keep one they already have), sets up
// its clip table and record area, and returns its size.
static u32 AnimLib_PlanBank(u32 nSlot) {
    s32         nHdr;
    s32         nIndexSize;
    LibSlot*    pSlot = &gLibSlots[nSlot];
    u32         nRet  = 0;
    u8          bBoth = 0;
    s32         nRecSize;
    ClipRecord* apRecords[LIBSLOT_MAX_OVERLAYS];
    u8*         apTree[LIBSLOT_MAX_OVERLAYS];
    s16*        apIndex[LIBSLOT_MAX_OVERLAYS];
    MergeCtx    ctx;
    MergeCtx    ctxOv;
    s32         nClips;
    s32         nLibClips;
    s32         nOvClips;
    s32         nClipsAll;
    s32         nBytesBefore2;
    s32         nBytesBefore;
    ClipRecord* pRecordsCopy;
    u8*         pTreeCopy;
    s16*        pIndexCopy;
    TSKALibrary*    pLib;
    s32         nBytes;
    LibOverlay* pOvs;
    int         nOvs;
    TSKALibrary*    pOvLib;
    ClipRecord* pRec;
    int         j;
    s32         nLeft;
    int         i;
    TSKALibrary*    pOther;
    int         k;
    ClipRecord* pRecO;
    int         m;
    TSKALibrary*    pWork;
    s32         nTotal;
    s32         nBudget;
    TSKABank*   pBank;
    int         n;

    if (gLibSlots[ANIM_SLOT_MALE].nOverlays != 0 && gLibSlots[ANIM_SLOT_FEMALE].nOverlays != 0) {
        bBoth = 1;
    }
    if (pSlot->nOverlays == 0) {
        // fake match: the shared exit as a jump (without: 88.7%, not 91.6%)
        goto done;
    }
    nOvs   = pSlot->nOverlays;
    pLib   = pSlot->pLib;
    nClips = 0;
    pOvs   = pSlot->aOverlays;
    if (pLib != NULL) {
        nLibClips = pLib->nRecords;
        nBytes    = pLib->nClipBytes;
    } else {
        nLibClips = 0;
        nBytes    = 0;
    }
    ctx.nBytes = nBytes;
    ctx.pCount = &nLibClips;
    for (i = 0; i < nOvs; i++) {
        pWork = pOvs[i].pWork;
        if (pWork != NULL) {
            pOvs[i].nTree    = pWork->nTreeSize;
            pWork->nTreeSize = 0;
            if (pLib != NULL) {
                pWork->nClips += pLib->nClips;
            }
            SKALIB_WalkLibraries(pLib, pWork, (SKALIBWalkFn)SKALIB_MarkUnusedLeavesCallback, NULL);
            if (pWork->nTreeSize & 15) {
                pWork->nTreeSize = ((pWork->nTreeSize >> 4) + 1) << 4;
            }
            pOvs[i].nGolferId = pOvs[i].nStreamId - ANIM_SLOT_NUM;
        }
    }
    if (pLib != NULL && nSlot != ANIM_SLOT_OTHER) {
        SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_TrimLeavesCallback, &ctx);
        nBytes = ctx.nBytes;
    }
    for (i = 0; i < nOvs; i++) {
        if (pOvs[i].pWork != NULL && nSlot != ANIM_SLOT_OTHER) {
            SKALIB_WalkLibraries(NULL, pOvs[i].pWork, (SKALIBWalkFn)SKALIB_TrimLeavesCallback, NULL);
        }
    }
    for (i = 0; i < nOvs; i++) {
        pOvLib       = pOvs[i].pWork;
        nOvClips     = pOvLib->nRecords;
        ctxOv.pCount = &nOvClips;
        SKALIB_WalkLibraries(NULL, pOvLib, (SKALIBWalkFn)SKALIB_ReleaseUnusedLeavesCallback, &ctxOv);
        nLeft = pOvLib->nRecords;
        for (j = 0; j < pOvLib->nRecords; j++) {
            pRec = &pOvLib->pRecords[j];
            if (pRec->nUsers != 0) {
                nBytes += pRec->nBytes;
                k      = -1;
                pOther = pLib;
                do {
                    if (pOther != NULL) {
                        for (m = 0; m < pOther->nRecords; m++) {
                            pRecO = &pOther->pRecords[m];
                            if (strcmp(pRec->szName, pRecO->szName) == 0) {
                                if (pRecO->nUsers != 0) {
                                    nLeft--;
                                    nBytes -= pRec->nBytes;
                                }
                                pRecO->nUsers += pRec->nUsers;
                                pRec->nUsers   = 0;
                                pRec->pClip = pRecO;
                                if (k != -1) {
                                    pRec->uFlags |= CLIPRECORD_FROM_OVERLAY;
                                } else {
                                    pRec->uFlags |= CLIPRECORD_FROM_LIBRARY;
                                }
                                // fake match: leaves both loops (a found flag: 635 differ, not 421)
                                goto next;
                            }
                        }
                    }
                    k++;
                    pOther = pOvs[k].pWork;
                } while (k < i);
            } else if (pRec->uFlags & CLIPRECORD_STREAMED) {
                k      = -1;
                pOther = pLib;
                do {
                    if (pOther != NULL) {
                        for (m = 0; m < pOther->nRecords; m++) {
                            pRecO = &pOther->pRecords[m];
                            if (strcmp(pRec->szName, pRecO->szName) == 0) {
                                pRecO->nUsers += pRec->nUsers;
                                nLeft--;
                                pRec->nUsers   = 0;
                                pRec->pClip = pRecO;
                                // fake match: leaves both search loops, as above
                                goto next;
                            }
                        }
                    }
                    k++;
                    pOther = pOvs[k].pWork;
                } while (k < i);
            } else {
                nLeft--;
            }
        next:;
        }
        nClips += nLeft;
    }
    ctx.nBytes = nBytes;
    ctx.pCount = &nLibClips;
    if (pLib != NULL && nClips != 0) {
        SKALIB_WalkLibraries(pLib, NULL, (SKALIBWalkFn)SKALIB_ReleaseUnusedLeavesCallback, &ctx);
    }
    for (i = 0; i < nOvs; i++) {
    }
    nClips   += nLibClips;
    nClipsAll = nClips;
    if (nClipsAll == 0) {
        // fake match: the shared exit as a jump (without: 88.7%, not 91.6%)
        goto done;
    }
    nIndexSize = ((nClipsAll * 4 >> 4) + 1) << 4;
    nRecSize   = ((nClipsAll >> 4) + 1) << 4;
    nTotal     = 0x20 + ctx.nBytes + nIndexSize + nRecSize;
    if (nSlot != ANIM_SLOT_OTHER) {
        nBudget = gClipBankBudget;
        if (gSlotsDoubleBuffered) {
            if (nSlot == ANIM_SLOT_MALE) {
                nBudget = (f32)SKALIB_BANK_BYTES * gSlot0BankShare;
            } else {
                nBudget = (f32)SKALIB_BANK_BYTES * (1.0f - gSlot0BankShare);
            }
        }
        gClipBankStats[nSlot].nKeep     = gClipsPerLeaf;
        gClipBankStats[nSlot].nTrimmed  = 0;
        gClipBankStats[nSlot].nBytes    = ctx.nBytes;
        if (nTotal > nBudget) {
            ctx.pCount   = &nClips;
            nHdr         = 0x20 + nIndexSize + nRecSize;
            ctx.nTarget  = nBudget;
            ctx.nBytes   += nHdr;
            // fake match: two locals with the same value, set again in the retry (EA keeps one
            // in r20 until the retry and spills the one read at the end; one local: 99.4%)
            nBytesBefore2 = ctx.nBytes;
            nBytesBefore  = ctx.nBytes;
            pRecordsCopy = Circular_MemAllocFunc(pLib->nRecords * sizeof(ClipRecord), MEMTYPE_HIGH, 0,
                                                 "skalib.c", 2078);
            Mem_cpy(pRecordsCopy, pLib->pRecords, pLib->nRecords * sizeof(ClipRecord));
            pIndexCopy = Circular_MemAllocFunc(pLib->nIndexEntries * 2, MEMTYPE_HIGH, 0, "skalib.c", 2080);
            Mem_cpy(pIndexCopy, pLib->pIndex, pLib->nIndexEntries * 2);
            pTreeCopy = Circular_MemAllocFunc(pLib->nTreeSize, MEMTYPE_HIGH, 0, "skalib.c", 2082);
            Mem_cpy(pTreeCopy, pLib->pTree, pLib->nTreeSize);
            for (i = 0; i < nOvs; i++) {
                apRecords[i] =
                    Circular_MemAllocFunc(pOvs[i].pWork->nRecords * sizeof(ClipRecord), MEMTYPE_HIGH, 0,
                                          "skalib.c", 2086);
                Mem_cpy(apRecords[i], pOvs[i].pWork->pRecords, pOvs[i].pWork->nRecords * sizeof(ClipRecord));
                apIndex[i] = Circular_MemAllocFunc(pOvs[i].pWork->nIndexEntries * 2, MEMTYPE_HIGH, 0,
                                                   "skalib.c", 2088);
                Mem_cpy(apIndex[i], pOvs[i].pWork->pIndex, pOvs[i].pWork->nIndexEntries * 2);
                apTree[i] = Circular_MemAllocFunc(pOvs[i].nTree, MEMTYPE_HIGH, 0, "skalib.c", 2090);
                Mem_cpy(apTree[i], pOvs[i].pWork->pTree, pOvs[i].nTree);
            }
            if (!AnimLib_TrimToFit(&ctx, pLib, pOvs, nOvs, 0)) {
                gClipBankStats[nSlot].nKeep    = gClipsPerLeaf;
                gClipBankStats[nSlot].nTrimmed = 0;
                ctx.nTarget      = nBudget;
                gClipBankStats[nSlot].nBytes   = ctx.nBytes;
                nClips           = nClipsAll;
                ctx.nBytes       = nBytesBefore;
                nBytesBefore2    = ctx.nBytes;
                Mem_cpy(pLib->pRecords, pRecordsCopy, pLib->nRecords * sizeof(ClipRecord));
                Mem_cpy(pLib->pIndex, pIndexCopy, pLib->nIndexEntries * 2);
                Mem_cpy(pLib->pTree, pTreeCopy, pLib->nTreeSize);
                for (i = 0; i < nOvs; i++) {
                    Mem_cpy(pOvs[i].pWork->pRecords, apRecords[i],
                            pOvs[i].pWork->nRecords * sizeof(ClipRecord));
                    Mem_cpy(pOvs[i].pWork->pIndex, apIndex[i], pOvs[i].pWork->nIndexEntries * 2);
                    Mem_cpy(pOvs[i].pWork->pTree, apTree[i], pOvs[i].nTree);
                }
                if (!AnimLib_TrimToFit(&ctx, pLib, pOvs, nOvs, 1)) {
                    if (nSlot == ANIM_SLOT_FEMALE || !bBoth) {
                        nBudget = ctx.nBytes;
                    } else {
                        nBudget      = ctx.nBytes;
                        gSlot0BankShare = nBudget / (f32)SKALIB_BANK_BYTES;
                    }
                }
            }
            Circular_MemFreeFunc(pRecordsCopy);
            Circular_MemFreeFunc(pIndexCopy);
            Circular_MemFreeFunc(pTreeCopy);
            for (i = 0; i < nOvs; i++) {
                Circular_MemFreeFunc(apRecords[i]);
                Circular_MemFreeFunc(apIndex[i]);
                Circular_MemFreeFunc(apTree[i]);
            }
            gClipBankStats[nSlot].nBytes    = ctx.nBytes - nHdr;
            gClipBankStats[nSlot].nKeep     = ctx.nKeep;
            gClipBankStats[nSlot].nTrimmed  = nBytesBefore2 - ctx.nBytes;
            gClipBankStats[nSlot].nMaxUsers = ctx.nMaxUsers;
        }
        gClipBankStats[nSlot].nBudget = nBudget;
        gClipBankStats[nSlot].nUnreadCopiedBytes     = 0;
        pBank = gClipBanks[nSlot];
        if (pBank == NULL) {
            pBank = Circular_MemAllocFunc(nBudget, MEMTYPE_LOW, 0x40, "skalib.c", 2159);
        }
        nRet = nBudget;
    } else {
        pBank = Circular_MemAllocFunc(nTotal, MEMTYPE_LOW, 0x40, "skalib.c", 2175);
        nRet  = nTotal;
    }
    pBank->nClips  = nClips;
    pBank->uId     = 0;
    pBank->pFile   = NULL;
    pBank->ppClips = (void**)((u8*)pBank + 0x20);
    for (n = 0; n < nClips; n++) {
        pBank->ppClips[n] = NULL;
    }
    pBank->pRecords      = (u8*)pBank->ppClips + nIndexSize;
    pSlot->pEnd          = pBank->pRecords + nRecSize;
    gClipBanks[nSlot]  = pBank;
done:
    return nRet;
}

// The clip bank memory lent as save image n, uSize bytes: while only one of the first two slots has
// a bank, it is carved out of that bank; otherwise it is slot n's own bank.
static inline u8* Skalib_LentMemory(int n, u32 uSize) {
    if (gClipBanks[0] != NULL && gClipBanks[1] == NULL) return (u8*)gClipBanks[0] + n * uSize;
    if (gClipBanks[0] == NULL && gClipBanks[1] != NULL) return (u8*)gClipBanks[1] + n * uSize;
    return (u8*)gClipBanks[n];
}

// Lends clip bank memory to the memory card code as save file image n (0 or 1; MC_Gc MC_UnparkSaveImages in
// game type 6): MC_GetSaveAramSize bytes at n times that size into the one bank when only
// one of slots 0 and 1 has one, otherwise slot n's bank. Its clip data is first copied to ARAM
// (allocated the first time) and comes back with Skalib_ReclaimBankMemory. Returns the memory.
u8* Skalib_LendBankMemory(int n) {
    u32 uSize = MC_GetSaveAramSize();
    u8* p;
    if (gClipBanks[0] != NULL && gClipBanks[1] == NULL) {
        p = (u8*)gClipBanks[0] + n * uSize;
    } else if (gClipBanks[0] == NULL && gClipBanks[1] != NULL) {
        p = (u8*)gClipBanks[1] + n * uSize;
    } else {
        p = (u8*)gClipBanks[n];
    }
    gLentBankAramSizes[n] = uSize;
    if (gLentBankAram[n] == 0) {
        gLentBankAram[n] = GoARAM_Alloc(gLentBankAramSizes[n]);
    }
    GoARAM_WaitTransfer(GoARAM_CopyToAram(p, gLentBankAram[n], gLentBankAramSizes[n]));
    return p;
}

// Takes back the clip bank memory lent as save file image n (MC_Gc MC_ParkSaveImages, game type 6, once
// the image is parked in ARAM): the bank's clip data is copied back from ARAM and the ARAM freed.
void Skalib_ReclaimBankMemory(int n) {
    u32 uSize = MC_GetSaveAramSize();
    GoARAM_WaitTransfer(GoARAM_CopyFromAram(Skalib_LentMemory(n, uSize), gLentBankAram[n],
                                            gLentBankAramSizes[n]));
    if (gLentBankAram[n] != 0) {
        GoARAM_Free(gLentBankAram[n]);
        gLentBankAram[n] = 0;
    }
}

// Copies the clips of a sac file (pData, the 'SAC ' object Character_LoadSacFromStream got) into
// its slot's clip bank, when the slot has overlays. nSlot 0..2 is the slot's own library (malesac /
// femsac); 3 and up the stream id of a golfer's overlay (LibOverlay.nStreamId: golfer id + 3; -1
// once merged). Each clip still in use (users above 0, nFileBytes not 0) is byte-swapped and its header
// and the parts kept in main memory (tracks, the pBaseAngles / pFixedRots data, its morph library,
// the tracks' two bit arrays) copied to the end of the bank's records (LibSlot.pEnd); its frame
// streams, ranges and keys go to ARAM through the staging buffers, each padded to 32 bytes. The
// copied bytes are added to the bank (TSKABank.uId) and the slot's stats, and the record then
// points at the copy (flag 8). For a golfer's overlay the merged library (AnimLib_BuildCb over the
// slot's library and the overlay) is then built into the golfer's 0x2800-byte library block, with
// its records in the character's pRecords (allocated the first time). Returns 0x2800 for a golfer's
// overlay, else 0.
s32 AnimLib_MergeOverlay(u8* pData, int nSlot) {
    u8*         pClipSrc;
    LibSlot*    pSlot;
    LibOverlay* pOv;
    TSKABank*   pBank;
    TSKALibrary*    pSrc;
    TSkeletonAnimation* pHdr;
    u32         uAram;
    u32         nStride1;
    u32         nStride2;
    u8*         pSrc1;
    u8*         pSrc2;
    int         f;
    u32         nCopied;
    s32         n4C;
    s32         n50;
    u32         nHdr;
    u32         uPad;
    s32         n;
    u32         uAl;
    u8*         pOut;
    TSKALibrary*    pNew;
    s32         nSize;
    ClipRecord* pRec;
    int         i;
    s32         nRet = 0;
    TSKALibrary*    pLibFile;
    u32         k;
    u32         uAramStart;
    s32         n4CAl;
    BuildCtx    ctx;
    u32         o;
    u32         s;
    int         p;
    u8          bFound;
    Player*     pPlayer;

    if (nSlot < ANIM_SLOT_NUM) {
        k        = nSlot;
        pSlot    = &gLibSlots[k];
        pLibFile = pSlot->pLib;
        pSrc     = pLibFile;
    } else {
        for (k = 0; k < ANIM_SLOT_NUM; k++) {
            pSlot = &gLibSlots[k];
            for (i = 0; i < pSlot->nOverlays; i++) {
                pOv = &pSlot->aOverlays[i];
                if (pOv->nStreamId == nSlot) {
                    k        = pOv->pChar->nSlot;
                    pOv->nStreamId = -1;
                    // fake match: leaves both loops (two breaks and a test: 84.8%, not 87.1%)
                    goto found;
                }
            }
        }
    found:
        pLibFile = pSlot->pLib;
        pSrc     = pOv->pWork;
    }
    if (pSrc != NULL && pSlot->nOverlays != 0) {
        u32 aPad[4] = {0, 0, 0, 0};

        pBank = gClipBanks[k];
        pHdr  = (TSkeletonAnimation*)pSlot->pEnd;
        for (i = 0; i < pSrc->nRecords; i++) {
            s32 n50Al;

            pRec = &pSrc->pRecords[i];
            if (pRec->nUsers <= 0 || pRec->nFileBytes == 0) continue;
            pBank->ppClips[pSlot->nCopied] = pHdr;
            // a clip of an overlay library ('SAL '/'SAC ') is little-endian on disc
            SKA_SwapClip(pData + (uptr)pSrc->pRecords[i].pClip);
            pClipSrc = pData + (uptr)pSrc->pRecords[i].pClip;
            nHdr     = (u8*)((TSkeletonAnimation*)pClipSrc)->pTracks - pClipSrc;
            Mem_cpy(pHdr, pClipSrc, nHdr);
            nCopied = nHdr;
            pOut    = (u8*)pHdr + nHdr;
            if (((TSkeletonAnimation*)pClipSrc)->nTrackBytes != 0) {
                Mem_cpy(pOut, ((TSkeletonAnimation*)pClipSrc)->pTracks,
                        ((TSkeletonAnimation*)pClipSrc)->nTrackBytes);
                pOut += ((TSkeletonAnimation*)pClipSrc)->nTrackBytes;
                nCopied = nHdr + ((TSkeletonAnimation*)pClipSrc)->nTrackBytes;
            }
            uPad = 16 - ((uptr)pOut & 15);
            if (uPad == 16) {
                uPad = 0;
            }
            if (uPad != 0) {
                Mem_cpy(pOut, aPad, uPad);
                pOut += uPad;
                nCopied += uPad;
            }
            n = ((TSkeletonAnimation*)pClipSrc)->nFixedRotBytes +
                ((TSkeletonAnimation*)pClipSrc)->nBaseAngleBytes;
            Mem_cpy(pOut, ((TSkeletonAnimation*)pClipSrc)->p16BitFrames - n, n);
            pOut += n;
            nCopied += n;
            if (((TSkeletonAnimation*)pClipSrc)->nMtaLibBytes != 0) {
                Mem_cpy(pOut, ((TSkeletonAnimation*)pClipSrc)->pMtaLib, pHdr->nMtaLibBytes);
                pHdr->pMtaLib = (MtaLib*)pOut;
                pOut += pHdr->nMtaLibBytes;
                nCopied += pHdr->nMtaLibBytes;
            } else {
                pHdr->pMtaLib = NULL;
            }
            n = (pHdr->nTracks * 2 + 31) / 32 * 4;
            Mem_cpy(pOut, ((TSkeletonAnimation*)pClipSrc)->p8BitAxes, n);
            pHdr->p8BitAxes = (u32*)pOut;
            pOut += n;
            nCopied += n;
            Mem_cpy(pOut, ((TSkeletonAnimation*)pClipSrc)->p16BitAxes, n);
            pHdr->p16BitAxes = (u32*)pOut;
            nCopied += n;
            // fake match: the four sizes are rounded up to 32 through one u32 scratch, tested and
            // rounded from the size itself (a local per size, or rounding the local in place, gives
            // other registers and keeps no copy of the result)
            uAl = pHdr->n16BitStride * 2;
            if (pHdr->n16BitStride * 2 & 31) {
                uAl = ((pHdr->n16BitStride * 2 >> 5) + 1) << 5;
            }
            nStride1 = uAl;
            uAl      = pHdr->n8BitStride;
            if (pHdr->n8BitStride & 31) {
                uAl = ((pHdr->n8BitStride >> 5) + 1) << 5;
            }
            nStride2   = uAl;
            pSrc1      = ((TSkeletonAnimation*)pClipSrc)->p16BitFrames;
            pSrc2      = ((TSkeletonAnimation*)pClipSrc)->p8BitFrames;
            pHdr->n16BitBytes = nStride1 * pHdr->nFrames;
            pHdr->n8BitBytes = nStride2 * pHdr->nFrames;
            nSize      = pHdr->n16BitBytes + pHdr->n8BitBytes;
            n4C        = pHdr->nKeyBytes;
            uAl        = n4C;
            if (n4C & 31) {
                uAl = ((n4C >> 5) + 1) << 5;
            }
            n4CAl = uAl;
            n50   = pHdr->nRangeBytes;
            uAl   = n50;
            if (n50 & 31) {
                uAl = ((n50 >> 5) + 1) << 5;
            }
            n50Al      = uAl;
            uAram      = GoARAM_Alloc(n4CAl + n50Al + nSize);
            uAramStart = uAram;
            if (pHdr->n16BitBytes != 0) {
                for (f = 0; f < pHdr->nFrames; f++) {
                    Mem_cpy(gpSKAAram16BitFrame, pSrc1, pHdr->n16BitStride * 2);
                    GoARAM_WaitTransfer(GoARAM_CopyToAram(gpSKAAram16BitFrame, uAram, nStride1));
                    uAram += nStride1;
                    pSrc1 += pHdr->n16BitStride * 2;
                }
            }
            if (pHdr->n8BitBytes != 0) {
                for (f = 0; f < pHdr->nFrames; f++) {
                    Mem_cpy(gpSKAAram8BitFrame, pSrc2, pHdr->n8BitStride);
                    GoARAM_WaitTransfer(GoARAM_CopyToAram(gpSKAAram8BitFrame, uAram, nStride2));
                    uAram += nStride2;
                    pSrc2 += pHdr->n8BitStride;
                }
            }
            // fake match: the strides are u32 (as s32, the ARAM calls' (u32) conversion becomes a
            // loop temp of its own); the halving is signed, as in the original
            pHdr->n16BitStride = (s32)nStride1 / 2;
            pHdr->n8BitStride = nStride2;
            if (n50 != 0) {
                Mem_cpy(gpSKAAramRanges, ((TSkeletonAnimation*)pClipSrc)->pRanges, pHdr->nRangeBytes);
                GoARAM_WaitTransfer(GoARAM_CopyToAram(gpSKAAramRanges, uAram, n50Al));
                uAram += n50Al;
            }
            pHdr->nRangeBytes = n50Al;
            if (n4C != 0) {
                Mem_cpy(gpSKAAramKeys, ((TSkeletonAnimation*)pClipSrc)->pKeys, pHdr->nKeyBytes);
                GoARAM_WaitTransfer(GoARAM_CopyToAram(gpSKAAramKeys, uAram, n4CAl));
            }
            pHdr->nKeyBytes = n4CAl;
            SKA_PatchMemory(pHdr, uAramStart);
            pBank->uId += nCopied;
            pHdr = (TSkeletonAnimation*)((u8*)pHdr + nCopied);
            gClipBankStats[k].nUnreadCopiedBytes += nCopied;
            pSrc->pRecords[i].pClip = pBank->ppClips[pSlot->nCopied];
            pSrc->pRecords[i].uFlags |= CLIPRECORD_IN_BANK;
            pSlot->nCopied++;
        }
        pSlot->pEnd = (u8*)pHdr;
        if (nSlot >= ANIM_SLOT_NUM) {
            nSize = sizeof(TSKALibrary) + pSrc->nTreeSize + pSrc->nClips * 4;
            pNew  = pOv->pChar->pLib;
            // fake match: += (nRet is still 0 here); with = the first scheduling pass issues the
            // store's li before the size's slwi, which changes the registers
            nRet += 0x2800;
            Mem_cpy(pNew, pSrc, IGSKA_NUM * sizeof(s32));
            pNew->nUnread      = pSrc->nUnread;
            pNew->nDefault  = pSrc->nDefault;
            pNew->pTree     = (u8*)pNew + sizeof(TSKALibrary);
            pNew->ppClips   = (void**)(pNew->pTree + pSrc->nTreeSize);
            pNew->pIndex    = NULL;
            pNew->pFile     = pNew;
            pNew->nBuiltSize = nSize;
            pNew->pClipData = NULL;
            pNew->uFlags    = pSrc->uFlags;
            pNew->nRecords  = 0;
            pNew->nTreeSize = 0;
            pNew->nClips    = 0;
            pNew->pBank     = pBank;
            if (pOv->pChar->pRecords == NULL) {
                pOv->pChar->pRecords = Circular_MemAllocFunc(pSrc->nClips * sizeof(ClipRecord), MEMTYPE_LOW,
                        0,
                        "skalib.c", 2943);
            }
            ctx.pLib     = pNew;
            ctx.pRecords = pOv->pChar->pRecords;
            SKALIB_WalkLibraries(pLibFile, pSrc, (SKALIBWalkFn)AnimLib_BuildCb, &ctx);
            if (pNew->nTreeSize & 15) {
                pNew->nTreeSize = ((pNew->nTreeSize >> 4) + 1) << 4;
            }
            pOv->pChar->pLib = pNew;
        } else {
            for (p = 0; p < gSession.nNumPlayers; p++) {
                bFound = 0;
                for (s = 0; s < ANIM_SLOT_NUM; s++) {
                    if (bFound) break;
                    pSlot = &gLibSlots[k];
                    for (o = 0; o < pSlot->nOverlays; o++) {
                        if (pSlot->aOverlays[o].pChar == gPlayers[p].pCharacterAnim) {
                            bFound = 1;
                            break;
                        }
                    }
                }
            }
        }
    }
done:
    return nRet;
}

// Frees the working (swapped) copies of each slot's library and overlays once the sac files are
// merged (Character_PostInit, Character_ReloadSacFiles), marking the overlays merged (stream id -1)
// and restarting the slot's bank clip count; while gSacReloading is set (a reload between holes)
// only the current slot's.
void AnimLib_FreeWorkCopies(void) {
    LibSlot*    pSlot;
    int         k;
    u32         i;
    LibOverlay* pOv;

    for (i = 0; i < ANIM_SLOT_NUM; i++) {
        pSlot = &gLibSlots[i];
        if (gSacReloading != 0 && i != gCurLibSlot) continue;
        if (pSlot->nOverlays != 0) {
            for (k = 0; pSlot->nOverlays > k; k++) {
            }
            for (k = 0; k < pSlot->nOverlays; k++) {
                pOv = &pSlot->aOverlays[k];
                SKALIB_FreeLibrary(pOv->pWork);
                pOv->pWork = NULL;
                pOv->nStreamId   = -1;
            }
            pSlot->nCopied = 0;
        }
        if (pSlot->pLib != NULL) {
            SKALIB_FreeLibrary(pSlot->pLib);
        }
        pSlot->pLib = NULL;
    }
}

// Frees the pristine (as-loaded, unswapped) copies of each slot's library and overlays that
// AnimLib_ReloadSlot rebuilds from, and empties every slot's overlay list.
static void AnimLib_FreeCopies(void) {
    LibSlot*    pSlot;
    LibOverlay* pOv;
    u32         i;
    int         j;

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

// Applies each active overlay's golfer's custom animations (AnimLib_ApplyCustomAnims, from the
// player's save profile) to the overlay in slot nSlot: Character_PostInit for slots 0 and 1,
// AnimLib_ReloadSlot for the slot it reloads.
void AnimLib_ApplySlotCustomAnims(int nSlot) {
    LibSlot*    pSlot = &gLibSlots[nSlot];
    LibOverlay* pOv;
    int         n     = pSlot->nOverlays;
    int         i;

    if (n != 0) {
        pOv = pSlot->aOverlays;
        for (i = 0; i < n; pOv++, i++) {
            if (pOv->bCustomAnims) {
                AnimLib_ApplyCustomAnims(pOv, nSlot, pOv->pChar->nPlayer);
            }
        }
    }
}

// Sets the round's clip bank budgets (SKALIB_SetBudgets) and plans the bank of each of the three
// slots (AnimLib_PlanBank), before Character_PostInit loads the sac files into them. The sizes it
// adds up are not used.
void Skalib_PlanBanks(void) {
    u32 i;
    int nTotal = 0;
    SKALIB_SetBudgets();
    for (i = 0; i < ANIM_SLOT_NUM; i++) {
        nTotal += AnimLib_PlanBank(i);
    }
}

// Before a hole (Character_ReloadSacFiles): rebuilds the libraries of the next slot
// (SKALIB_SelectNextSlot) so its sac files can be merged again. The ARAM of the slot's bank clips is
// freed; when the slot has overlays its library and overlays are copied again from their pristine
// copies (they were swapped in place, so a reload starts from the file) and set up (AnimLib_Load),
// each overlay waiting for its sac file again (stream id golfer id + 3). Then the golfers' custom
// animations are applied, the animation stream set up for the slot's players
// (AnimStream_SizeSlotClips) and the bank planned (AnimLib_PlanBank).
void AnimLib_ReloadSlot(void) {
    u32         nSlot = SKALIB_SelectNextSlot();
    u32         i;
    LibSlot*    pSlot;
    int         j;
    LibOverlay* pOv;
    TSkeletonAnimation* pClip;
    TSKALibrary*    pLib;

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
        pLib = AnimLib_Load((u8*)pSlot->pLib, SKALIB_GetBank(nSlot));
        pLib->pFile = pSlot->pLib;
        for (j = 0; j < pSlot->nOverlays; j++) {
            pOv        = &pSlot->aOverlays[j];
            pOv->pWork = Circular_MemAllocFunc(pOv->nSize, MEMTYPE_HIGH, 0x40, "skalib.c", 3207);
            Mem_cpy(pOv->pWork, pOv->pCopy, pOv->nSize);
            AnimLib_Load((u8*)pOv->pWork, SKALIB_GetBank(nSlot));
            pOv->nStreamId = pOv->nGolferId + ANIM_SLOT_NUM;
        }
    }
    AnimLib_ApplySlotCustomAnims(nSlot);
    AnimStream_SizeSlotClips(nSlot);
    AnimLib_PlanBank(nSlot);
}

// The clips of a library for an animation group (0..20), style (eSkaEmotionState), club class (0..5) and key
// (0..10): returns the leaf's first entry in ppClips, with its clip count in *pCount, its played
// mask in *ppUsed and its first index in *pFirst (each when given). A missing style tries style 0;
// a missing group, style or club falls back to the group's default leaf, then the library's, and
// sets ANIMLIB_NO_CLIPS in *pFlags; a missing key falls back to the club's default leaf, then the group's,
// then the library's, and sets ANIMLIB_NO_KEY_CLIPS. NULL for arguments out of range or when no
// default is left.
void** AnimLib_Find(TSKALibrary* pLib, int nGroup, int nStyle, int nClub, int nKey, s32* pCount,
                    u32* pFlags, u32** ppUsed, s32* pFirst) {
    s16* pNode;
    s16* pClub;
    s32  nOff;
    s16* pLeaf;

    if (ppUsed != NULL) {
        *ppUsed = NULL;
    }
    if (nGroup >= 0 && nGroup < IGSKA_NUM && nStyle >= 0 && nStyle < SKAEMOTION_NUM &&
        nClub >= 0 && nClub < CLUBCLASS_NUM && nKey >= 0 && nKey < SKALIB_NUM_KEYS) {
        *pCount = 1;
        nOff = pLib->aGroups[nGroup];
        if (nOff < 0) {
            *pFlags |= ANIMLIB_NO_CLIPS;
            nOff = pLib->nDefault;
        } else {
            pNode = (s16*)(pLib->pTree + nOff);
            nOff  = pNode[1 + nStyle];
            if (nOff < 0 && nStyle != SKAEMOTION_NEUTRAL) {
                nOff = pNode[1];
            }
            if (nOff < 0) {
                *pFlags |= ANIMLIB_NO_CLIPS;
                nOff = pNode[0];
                if (nOff < 0) {
                    nOff = pLib->nDefault;
                    if (nOff < 0) return NULL;
                }
            } else {
                nOff = *(s16*)(pLib->pTree + nOff + nClub * 2);
                if (nOff < 0) {
                    *pFlags |= ANIMLIB_NO_CLIPS;
                    nOff = pNode[0];
                    if (nOff < 0) {
                        nOff = pLib->nDefault;
                        if (nOff < 0) return NULL;
                    }
                } else {
                    pClub = (s16*)(pLib->pTree + nOff);
                    nOff  = pClub[2 + nKey];
                    if (nOff < 0) {
                        *pFlags |= ANIMLIB_NO_KEY_CLIPS;
                        nOff = pClub[1];
                        if (nOff < 0) {
                            nOff = pNode[0];
                            if (nOff < 0) {
                                nOff = pLib->nDefault;
                                if (nOff < 0) return NULL;
                            }
                        }
                    }
                }
            }
        }
        pLeaf   = (s16*)(pLib->pTree + nOff);
        *pCount = pLeaf[0];
        if (ppUsed != NULL) {
            *ppUsed = (u32*)(pLeaf + 2);
        }
        if (pFirst != NULL) {
            *pFirst = pLeaf[1];
        }
        return pLib->ppClips + pLeaf[1];
    }
    return NULL;
}

// For reactions (groups 1 and 5): whether this clip is the one the player last played for this
// group, style and club class; *ppSlot gets that slot so the caller can record the new one.
static u8 AnimLib_WasLastPlayed(int nPlayer, const char* pName, char** ppSlot, int nGroup, int nStyle,
                                int nClub) {
    int nKind;
    int nOff;
    *ppSlot = NULL;
    switch (nGroup) {
    case 5:
        nKind = 0;
        break;
    case 1:
        nKind = 1;
        break;
    default:
        return 0;
    }
    if (nPlayer < 0 || nPlayer >= LASTREACTION_NUM_PLAYERS) return 0;
    // fake match: the slot's byte offset summed in one local, player and kind first, and added to
    // the table's base: the same element as gLastReactionClips[nPlayer][nKind][nStyle][nClub], whose
    // index form colours the sum and the base differently
    nOff = nPlayer * sizeof(gLastReactionClips[0]) + nKind * sizeof(gLastReactionClips[0][0]);
    nOff += nStyle * sizeof(gLastReactionClips[0][0][0]);
    nOff += nClub * sizeof(gLastReactionClips[0][0][0][0]);
    *ppSlot = (char*)gLastReactionClips + nOff;
    return strcmp(pName, (char*)gLastReactionClips + nOff) == 0;
}

static int   AnimLib_RandomIndex(u32 uUsed, int nCount);

// The clip a player plays for an animation group, style, club class and key (NULL when the group is
// out of range or the leaf is empty). At a streamed position (AnimStream_IsStreamed, the key taken as the
// default when the leaf came from a key default) it is the animation stream's clip (AnimStream_GetClip)
// when there is one; with pName the library's clip of that name; otherwise one of the leaf's clips
// at random, never the reaction the player played last (the next one instead), and, through the
// leaf's played mask, none again until all of them have been played. A reaction's pick is recorded
// as the player's last.
void* AnimLib_Pick(int nPlayer, TSKALibrary* pLib, int nGroup, int nStyle, int nClub, int nKey, u32* pFlags,
                   const char* pName) {
    s32    nCount;
    u32*   pUsed;
    char*  pSlot;
    void** ppClips;
    int    nPick;
    u32    uUsed;
    u32    uBit;
    u32    uAll;
    void*  pClip;

    AnimLib_Find(pLib, nGroup, nStyle, nClub, nKey, &nCount, pFlags, &pUsed, NULL);
    if (AnimStream_IsStreamed(nGroup, nStyle, nClub, (*pFlags & ANIMLIB_NO_KEY_CLIPS) ? -1 : nKey)) {
        pClip = AnimStream_GetClip(nPlayer, nGroup, nStyle, nClub);
        if (pClip != NULL) return pClip;
    }
    if (nGroup >= 0 && nGroup < IGSKA_NUM) {
        ppClips = AnimLib_Find(pLib, nGroup, nStyle, nClub, nKey, &nCount, pFlags, &pUsed, NULL);
        if (ppClips != NULL && nCount > 0) {
            if (pName == NULL) {
                pSlot = NULL;
                nPick = AnimLib_RandomIndex(*pUsed, nCount);
                if (nCount > 1
                    && AnimLib_WasLastPlayed(nPlayer, ((TSkeletonAnimation*)ppClips[nPick])->szName, &pSlot,
                                                        nGroup, nStyle, nClub)) {
                    if (++nPick >= nCount) {
                        nPick = 0;
                    }
                }
                if (nPick < 32 && pUsed != NULL) {
                    uUsed = *pUsed;
                    uAll  = (1 << nCount) - 1;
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
                    if (pSlot != NULL) {
                        strcpy(pSlot, ((TSkeletonAnimation*)ppClips[nPick])->szName);
                    }
                    *pUsed |= uUsed;
                }
                return ppClips[nPick];
            }
            return SKALIB_FindClipByName(pLib, pName);
        }
    }
    return NULL;
}

// A random clip index under nCount, re-rolled up to twice when it has been played already.
static int AnimLib_RandomIndex(u32 uUsed, int nCount) {
    int nTries = 0;
    u32 nPick;
    do {
        nPick = Misc_RandFunc(RANDOM_PRESENTATION) % nCount;
        if (!((1 << nPick) & uUsed)) break;
    } while (++nTries < 3);
    return nPick;
}

// Byte-swaps a clip bank file's header in place: its 64-bit id, then the next four words (clip
// count onwards).
static void ClipBank_SwapHeader(void* p) {
    SwapField fmt[5] = {{8, -8}, {4, 4}, {4, 4}, {4, 4}, {4, 4}};
    void*     pSrc = p;
    void*     pDst = p;
    ByteSwap_Records(&pSrc, &pDst, fmt, 5, 1);
}

// Byte-swaps a group node of a library's clip tree from pSrc into pDst: its default leaf and eight
// style node offsets (halfwords), then two bytes left as they are.
static void AnimLib_SwapGroupNode(void* pSrc, void* pDst) {
    SwapField fmt[3] = {{2, 2}, {0x10, 2}, {2, 1}};
    ByteSwap_Records(&pSrc, &pDst, fmt, 3, 1);
}

// Byte-swaps a style node of a library's clip tree from pSrc into pDst: its six club node offsets
// (halfwords), then two bytes left as they are.
static void AnimLib_SwapStyleNode(void* pSrc, void* pDst) {
    SwapField fmt[2] = {{12, 2}, {2, 1}};
    ByteSwap_Records(&pSrc, &pDst, fmt, 2, 1);
}

// Byte-swaps a club node of a library's clip tree (TSKALIBClub, 0x20 bytes) from pSrc into pDst:
// its halfwords (the default leaf and the eleven keys' leaves among them), then its flags word.
static void AnimLib_SwapClubNode(void* pSrc, void* pDst) {
    SwapField fmt[5] = {{2, 2}, {2, 2}, {0x16, 2}, {2, 2}, {4, 4}};
    ByteSwap_Records(&pSrc, &pDst, fmt, 5, 1);
}

// Byte-swaps a leaf of a library's clip tree (AnimLeaf) from pSrc into pDst: clip count, first
// entry, played mask.
static void AnimLib_SwapLeaf(void* pSrc, void* pDst) {
    SwapField fmt[3] = {{2, 2}, {2, 2}, {4, 4}};
    ByteSwap_Records(&pSrc, &pDst, fmt, 3, 1);
}

// Swaps the whole clip tree, walking it the way AnimLib_Find does.
static void AnimLib_SwapTree(TSKALibrary* pLib, u8* pSrc, u8* pDst) {
    int  nGroup;
    int  nStyle;
    int  nClub;
    int  nKey;
    s32  nOff;
    s16* pNode;
    s16* pStyle;
    s16* pClub;

    if (pLib->nDefault >= 0) {
        AnimLib_SwapLeaf(pSrc + pLib->nDefault, pDst + pLib->nDefault);
    }
    for (nGroup = 0; nGroup < IGSKA_NUM; nGroup++) {
        nOff = pLib->aGroups[nGroup];
        if (nOff < 0) continue;
        pNode = (s16*)(pDst + nOff);
        AnimLib_SwapGroupNode(pSrc + nOff, pNode);
        if (pNode[0] >= 0) {
            AnimLib_SwapLeaf(pSrc + pNode[0], pDst + pNode[0]);
        }
        for (nStyle = 0; nStyle < SKAEMOTION_NUM; nStyle++) {
            nOff = pNode[1 + nStyle];
            if (nOff <= 0) continue;
            pStyle = (s16*)(pDst + nOff);
            AnimLib_SwapStyleNode(pSrc + nOff, pStyle);
            for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                nOff = pStyle[nClub];
                if (nOff <= 0) continue;
                pClub = (s16*)(pDst + nOff);
                AnimLib_SwapClubNode(pSrc + nOff, pClub);
                if (pClub[1] >= 0) {
                    AnimLib_SwapLeaf(pSrc + pClub[1], pDst + pClub[1]);
                }
                for (nKey = 0; nKey < SKALIB_NUM_KEYS; nKey++) {
                    nOff = pClub[2 + nKey];
                    if (nOff > 0) {
                        AnimLib_SwapLeaf(pSrc + nOff, pDst + nOff);
                    }
                }
            }
        }
    }
}

// Sets up an animation library file at pData in place and returns it: the header, at the first
// 16-byte boundary in pData, is byte-swapped (its pFile then points at pData), the parts after it
// are swapped and its offsets turned into pointers. A library whose header names a bank takes its
// clips from pBank by number (all of them the bank's first clip when the ids differ; NULL when
// there is no bank). Otherwise it has a clip index and records: with flag 1 its clips follow them
// in the file (SKA_LoadFromMem, into a clip table allocated here); without, it is an overlay
// library whose clips a sac file brings into a bank later (no clip table).
TSKALibrary* AnimLib_Load(u8* pData, TSKABank* pBank) {

    SwapField hdrFmt[19] = {{0x100, 4}, {8, -8}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4},
                            {4, 4},     {4, -4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {2, 2},
                            {2, 2}};
    SwapField recFmt[7]  = {{0x10, -1}, {2, 2}, {2, 2}, {4, 4}, {4, 4}, {4, 4}, {4, 4}};
    void*     pDst;
    void*     pSrc;
    u32       uPad;
    TSKALibrary*  pLib;
    int       i;

    uPad = 16 - ((uptr)pData & 15);
    if (uPad == 16) {
        uPad = 0;
    }
    pLib        = (TSKALibrary*)(pData + uPad);
    pLib->pFile = pData;
    pData       = (u8*)pLib;
    pData       = pData + sizeof(TSKALibrary);   // from here on, where the next part of the file is
    pDst = pSrc = pLib;
    // the file ('SAL ', or 'SAC ' for an overlay) is little-endian on disc; it is used in place, its
    // offsets becoming pointers
    ByteSwap_Records(&pSrc, &pDst, hdrFmt, 19, 1);
    if (pLib->pBank != NULL) {
        if (pBank == NULL) return NULL;
        pLib->pClipData = NULL;
        pLib->ppClips   = (void**)pData;
        pData += pLib->nClips * 4;
        pLib->nIndexEntries   = pLib->nClips;
        pLib->pTree = pData;
        pDst = pSrc = pLib->ppClips;
        // the library's clip numbers into its bank
        BYTESWAP_SWAPDATA((u8**)&pSrc, pDst, pLib->nClips * 4, 4);
        if (pLib->uId != pBank->uId) {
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
        pLib->pIndex  = (s16*)pData;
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
        // the library's clip index
        BYTESWAP_SWAPDATA((u8**)&pSrc, pDst, pLib->nClips * 2, 2);
        pDst = pSrc = pLib->pRecords;
        // the library's clip records
        ByteSwap_Records(&pSrc, &pDst, recFmt, 7, pLib->nRecords);
        if (pLib->uFlags & 1) {
            if ((uptr)pData & 15) {
                pData = (u8*)((((uptr)pData >> 4) + 1) << 4);
            }
            pLib->pClipData = pData;
            pLib->ppClips   = Circular_MemAllocFunc(pLib->nClips * 4, MEMTYPE_LOW, 0x40, "skalib.c", 4164);
            for (i = 0; i < pLib->nRecords; i++) {
                pLib->pRecords[i].pClip =
                    SKA_LoadFromMem(pLib->pClipData + (uptr)pLib->pRecords[i].pClip, NULL, 16);
            }
            for (i = 0; i < pLib->nClips; i++) {
                pLib->ppClips[i] = pLib->pRecords[pLib->pIndex[i]].pClip;
            }
        } else {
            pLib->pClipData = NULL;
            pLib->ppClips   = NULL;
        }
        pLib->pBank = NULL;
    }
    pDst = pSrc = pLib->pTree;
    AnimLib_SwapTree(pLib, pSrc, pDst);
    return pLib;
}

// Sets up a clip bank file at pFile in place and returns it: the header at the first uAlign
// boundary is byte-swapped, and each clip offset of the table after it turned into its clip
// (SKA_LoadFromMem, from the 16-aligned data after the table).
static TSKABank* ClipBank_Load(u8* pFile, u32 uAlign) {
    u32       uUnused;
    u8*       pSrc;
    u32       uPad;
    TSKABank* pBank;
    int       i;
    u8*       pData;

    pData = pFile;
    uPad = uAlign - ((uptr)pData & (uAlign - 1));
    if (uPad == uAlign) {
        uPad = 0;
    }
    pBank = (TSKABank*)(pData + uPad);
    // the file ('BNK ') is little-endian on disc; it is used in place, its clip offsets becoming pointers
    ClipBank_SwapHeader(pData + uPad);
    pBank->pFile   = NULL;
    // The clip offsets are found from the file's start, not the aligned bank: this is only right for a
    // file that is already aligned (ClipBank_Restore's buffer is).
    pData += 0x20;
    pBank->ppClips = (void**)pData;
    pSrc = (u8*)pBank->ppClips;
    // the bank's clip offsets
    BYTESWAP_SWAPDATA(&pSrc, (u8*)pBank->ppClips, pBank->nClips * 4, 4);
    pData += pBank->nClips * 4;
    uPad = 16 - ((uptr)pData & 15);
    if (uPad == 16) {
        uPad = 0;
    }
    pData += uPad;
    for (i = 0; i < pBank->nClips; i++) {
        pBank->ppClips[i] = SKA_LoadFromMem(pData + (uptr)pBank->ppClips[i], &uUnused, 16);
    }
    return pBank;
}

// The 'SAL ' stream chunk handler (Skalib_Register). For slot uId (0..2) without a bank library
// yet: keeps a pristine copy of the file (for AnimLib_ReloadSlot), sets it up (AnimLib_Load against
// the slot's bank) and files it as the slot's bank library when its clips are in the bank, else as
// the slot's own library that overlays are merged over. Any other object is freed.
static void AnimLib_OnLoaded(TStreamData* pFile) {
    u8       bFree = 1;
    u32      nSlot = pFile->uId;
    TSKALibrary* pLib;

    if (nSlot < ANIM_SLOT_NUM && gBankLibs[nSlot] == NULL) {
        gLibSlots[nSlot].pCopy = Circular_MemAllocFunc(pFile->uSize, MEMTYPE_LOW, 0x40, "skalib.c", 4520);
        Mem_cpy(gLibSlots[nSlot].pCopy, pFile->pData, pFile->uSize);
        gLibSlots[nSlot].nSize = pFile->uSize;
        pLib = AnimLib_Load(pFile->pData, SKALIB_GetBank(nSlot));
        pLib->pFile = pFile;
        if (pLib->pBank != NULL) {
            gBankLibs[nSlot] = pLib;
        } else {
            gLibSlots[nSlot].pLib = pLib;
        }
        bFree = 0;
    }
    if (bFree) {
        Circular_MemFreeFunc(pFile);
    }
}

static void ClipBank_Stash(int nSlot);

// The 'BNK ' stream chunk handler (Skalib_Register): the clip bank file of slot uId goes to ARAM
// (ClipBank_Stash) until a character needs it (ClipBank_Restore).
static void ClipBank_OnLoaded(TStreamData* pFile) {
    u32 nSlot = pFile->uId;
    gClipBankFiles[nSlot] = pFile;
    ClipBank_Stash(nSlot);
}

// Makes a clip bank file the bank of slot uId (ClipBank_Load), the bank owning the file; when the
// slot is out of range or already has a bank the file is freed instead.
static void ClipBank_Install(TStreamData* pFile) {
    u8  bFree = 1;
    u32 nSlot = pFile->uId;

    if (nSlot < ANIM_SLOT_NUM && gClipBanks[nSlot] == NULL) {
        gClipBanks[nSlot]        = ClipBank_Load(pFile->pData, 16);
        bFree                      = 0;
        gClipBanks[nSlot]->pFile = pFile;
    }
    if (bFree) {
        Circular_MemFreeFunc(pFile);
    }
}

// Forgets slot nSlot's clip bank and bank file without freeing them: in the front end (game type 3)
// the bank lives in the restore buffer, and Character_Free lets it go so the next character brings
// it back from ARAM (ClipBank_Restore).
void ClipBank_Release(int nSlot) {
    if (gClipBanks[nSlot] != NULL) {
        if (gClipBanks[nSlot]->pFile != NULL) {
            gClipBanks[nSlot]->pFile = NULL;
            gClipBanks[nSlot]        = NULL;
            gClipBankFiles[nSlot]        = NULL;
        } else {
            gClipBanks[nSlot] = NULL;
        }
    }
    if (gClipBankFiles[nSlot] != NULL) {
        gClipBankFiles[nSlot] = NULL;
    }
}

// Copies slot nSlot's clip bank file (the stream object with its 0x80-byte header) to ARAM,
// allocated the first time, and frees it unless it is the restore buffer; for slot 0, when there is
// no restore buffer yet, allocates it at the file's size. Nothing without a file.
static void ClipBank_Stash(int nSlot) {
    if (gClipBankFiles[nSlot] != NULL) {
        gClipBankAramSizes[nSlot] = ((gClipBankFiles[nSlot]->uSize + 0x80) / 32 + 1) * 32;
        if (gClipBankAram[nSlot] == 0) {
            gClipBankAram[nSlot] = GoARAM_Alloc(gClipBankAramSizes[nSlot]);
        }
        GoARAM_WaitTransfer(GoARAM_CopyToAram(gClipBankFiles[nSlot], gClipBankAram[nSlot],
                                              gClipBankAramSizes[nSlot]));
        if (gClipBankFiles[nSlot] != gClipBankRestoreFile) {
            Circular_MemFreeFunc(gClipBankFiles[nSlot]);
        }
        gClipBankFiles[nSlot] = NULL;
        if (nSlot == ANIM_SLOT_MALE && gClipBankRestoreFile == NULL) {
            gClipBankRestoreFile = Circular_MemAllocFunc(gClipBankAramSizes[nSlot], MEMTYPE_LOW, 0x20,
                                                         "skalib.c", 4671);
        }
    }
}

// Brings slot nSlot's clip bank file back from ARAM into the restore buffer and installs it
// (ClipBank_Install), unless the file is already in memory. Character_CreateFromMem calls it in the
// front end (game type 3).
void ClipBank_Restore(int nSlot) {
    if (gClipBankFiles[nSlot] == NULL) {
        gClipBankFiles[nSlot] = gClipBankRestoreFile;
        GoARAM_WaitTransfer(GoARAM_CopyFromAram(gClipBankFiles[nSlot], gClipBankAram[nSlot],
                                                gClipBankAramSizes[nSlot]));
        gClipBankFiles[nSlot]->pData = (u8*)gClipBankFiles[nSlot] + 0x80;
        ClipBank_Install(gClipBankFiles[nSlot]);
    }
}

// Frees the banks' ARAM and the restore buffer.
static void ClipBank_FreeAram(void) {
    int i;
    for (i = 0; i < ANIM_SLOT_NUM; i++) {
        if (gClipBankAram[i] != 0) {
            GoARAM_Free(gClipBankAram[i]);
            gClipBankAram[i] = 0;
        }
    }
    if (gClipBankRestoreFile != NULL) {
        Circular_MemFreeFunc(gClipBankRestoreFile);
        gClipBankRestoreFile = NULL;
    }
}

// Hooks the loaders up to the file streamer: 'SAL ' animation libraries and 'BNK ' clip banks.
// A stream object's uId says which of the three animation slots it is for.
void Skalib_Register(void) {
    Stream_RegisterLoadChunkCallback('SAL ', AnimLib_OnLoaded);
    Stream_RegisterLoadChunkCallback('BNK ', ClipBank_OnLoaded);
}

// Unhooks the 'SAL ' and 'BNK ' loaders from the file streamer (Skalib_Register's undo).
void Skalib_Unregister(void) {
    Stream_UnregisterLoadChunkCallback('SAL ');
    Stream_UnregisterLoadChunkCallback('BNK ');
}

// Makes one leaf of an overlay's clip tree play chosen clips: each of its entries in turn is
// pointed at the clip named pNames[i % nNames] (16 characters each) among the clips of group 20's
// pool (style 0, club 0, the default leaf), which gains a user; an entry whose name is not in the
// pool is left. The leaf is group nGroup, style nStyle, club class nClub and key nKey (the club's
// default leaf when nKey < 0). Nothing when there are no names or a node on either path is missing;
// nSlot is not used.
static void AnimLib_SetLeafClipsByName(LibOverlay* pOv, int nSlot, int nGroup, int nClub, int nStyle,
                                       int nKey, char* pNames, int nNames) {
    int i;
    int j;
    s16* pToIdx;
    s16* pFromIdx;
    AnimLeaf* pTo;
    AnimLeaf* pFrom;
    ClipRecord* pRec;
    TSKALIBClub* pNode;
    s16 nOff;
    int nGroupOff;
    u8* pTree;
    u8* pGroup;

    if (nNames == 0) return;
    nGroupOff = pOv->pWork->aGroups[IGSKA_CUSTOM_ANIMS];
    if (nGroupOff < 0) return;
    pTree = pOv->pWork->pTree;
    pGroup = pTree;
    pGroup += nGroupOff;
    nOff = *(s16*)(pGroup + 2);
    if (nOff < 0) return;
    nOff = *(s16*)(pTree + nOff);
    if (nOff < 0) return;
    nOff = *(s16*)(pTree + nOff + 2);
    if (nOff < 0) return;
    pFrom = (AnimLeaf*)(pTree + nOff);

    nGroupOff = pOv->pWork->aGroups[nGroup];
    if (nGroupOff < 0) return;
    nOff = ((s16*)(pTree + nGroupOff + 2))[nStyle];
    if (nOff < 0) return;
    nOff = *(s16*)(pTree + nOff + nClub * 2);
    if (nOff < 0) return;
    pNode = (TSKALIBClub*)(pTree + nOff);
    if (nKey < 0) {
        nOff = pNode->nDefault;
        if (nOff < 0) return;
        pTo = (AnimLeaf*)(pTree + nOff);
    } else {
        nOff = pNode->aKeys[nKey];
        if (nOff < 0) return;
        pTo = (AnimLeaf*)(pTree + nOff);
    }

    for (i = 0; i < pTo->nCount; i++) {
        pToIdx = pOv->pWork->pIndex + pTo->nFirst;
        pFromIdx = pOv->pWork->pIndex + pFrom->nFirst;
        for (j = 0; j < pFrom->nCount; j++) {
            pRec = &pOv->pWork->pRecords[pFromIdx[j]];
            if (strcmp(pRec->szName, &pNames[(i % nNames) * 16]) == 0) {
                pToIdx[i] = pFromIdx[j];
                pRec->nUsers++;
                break;
            }
        }
    }
}

// Puts player n's custom animations (SaveProfile.choices, chosen in Create-A-Player) in place of the
// overlay's own: two of the reactions to a putt, and the swing with the driver and the fairway woods.
static void AnimLib_ApplyCustomAnims(LibOverlay* pOv, int nSlot, s32 n) {
    AnimLib_SetLeafClipsByName(pOv, nSlot, IGSKA_REACTION, CLUBCLASS_PUTTER, SKAEMOTION_BEST, -1,
                               gpSaveData[n].choices.aGoodPuttAnims[0], gpSaveData[n].choices.nGoodPuttAnims);
    AnimLib_SetLeafClipsByName(pOv, nSlot, IGSKA_REACTION, CLUBCLASS_PUTTER, SKAEMOTION_VERY_BAD, -1,
                               gpSaveData[n].choices.aBadPuttAnims[0], gpSaveData[n].choices.nBadPuttAnims);
    AnimLib_SetLeafClipsByName(pOv, nSlot, IGSKA_SWING, CLUBCLASS_DRIVER, SKAEMOTION_NEUTRAL, 0,
                               gpSaveData[n].choices.szSwingAnim, gpSaveData[n].choices.nSwingAnims);
}

// The working overlay library loaded for the character in slot 0 or 1, or NULL (AnimStream sets up
// a player's streamed clips from it).
TSKALibrary* AnimLib_GetCharOverlay(Character* pChar) {
    int i;
    int nSlot;

    for (nSlot = 0; nSlot <= 1; nSlot++) {
        for (i = 0; i < gLibSlots[nSlot].nOverlays; i++) {
            if (gLibSlots[nSlot].aOverlays[i].pChar == pChar) {
                return gLibSlots[nSlot].aOverlays[i].pWork;
            }
        }
    }
    return NULL;
}

// The own library (LibSlot.pLib, the one overlays merge over) of the character's animation slot;
// NULL once the work copies are freed.
TSKALibrary* AnimLib_GetCharSlotLib(Character* pChar) {
    return gLibSlots[pChar->nSlot].pLib;
}
