// FE_CrAPDB.c: the Create-A-Player database, every asset a created golfer can wear or carry (hair,
// faces, shirts, hats, clubs...). The assets arrive in the 'CR_A' stream object and the names they use
// in 'CR_S'; each asset belongs to one of the CRAP_NUM_PARTS parts, has a category and a lock kind,
// and raises up to two attributes. The part picker shows each part as a list of entries (an "All ..."
// entry for some parts, then one per category), each entry holding its choices; in function names the
// part is the category, the entry the subcategory index and the choice the entry number.

#include "game_types.h"
#include "charstate.h"
#include "endian.h"
#include "dynobj.h"
#include "game/modes/pgatour.h"
#include "frontend/fe.h"
#include "game/frontend.h"
#include "frontend/uistudio.h"

SwapField gCrAPAssetSwapFields[20] = {
    { 4, 4 },
    { 36, 1 },
    { 2, 2 },
    { 2, 2 },
    { 2, 2 },
    { 2, 2 },
    { 4, 4 },
    { 4, 4 },
    { 4, 4 },
    { 1, 1 },
    { 1, 1 },
    { 1, 1 },
    { 1, 1 },
    { 1, 1 },
    { 1, 1 },
    { 2, 2 },
    { 2, 2 },
    { 2, 2 },
    { 2, 2 },
    { 6, 1 },
};
char gCrAPAllEntryNames[CRAP_NUM_PARTS][32] = {
    "All Headwear",
    "All Shirts",
    "All Pants/Shorts",
    "",
    "",
    "",
    "",
    "All Shoes",
    "All Eyewear",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "All Watches and Jewelry",
    "All Miscellaneous",
    "",
    "",
    "",
};
char gCrAPSponsorNames[CRAP_NUM_SPONSORS][32] = {
    "adidas\xAE",
    "Callaway Golf\xAE",
    "Cleveland Golf\xAE",
    "EA SPORTS\xA6",
    "GENERIC",
    "Maxfli\xAE",
    "Nike",
    "Nike TW Collection",
    "None",
    "Odyssey Golf\xAE",
    "PING\xAE",
    "Precept\xAE",
    "Rossa\xAE",
    "TAG Heuer\xA6",
    "TaylorMade\xAE",
    "TourStage\xAE",
};
char gCrAPLogoSetNames[11][32] = {
    "ushirtlogof",
    "ushirtlogoh",
    "ushirtlogoa",
    "uhatlogof",
    "uhatlogoh",
    "uglovelogol",
    "uglovelogor",
    "uarmtattool",
    "uarmtattoor",
    "ulegtattool",
    "ulegtattoor",
};

s32 gCrAPReplacedAsset = -1;
s32 gCrAPLastAppliedAsset = -1;

s32* gpCrAPUnreadSubcategoryCounts;
s32* gpCrAPUnreadEntryCounts;
s32* gpCrAPUnreadSubcategories;
s32* gpCrAPFirstAssets;
CrAPRecord* gpCrAPSponsorshipItems;
s32 gNumCrAPSponsorshipItems;
TStreamData* gpCrAPStringsObject;
TStreamData* gpCrAPAssetsObject;
CrAPDB* gpCrAPDB;

// This file's functions.
static void FE_CrAP_ResetLastCategoryTables(void);
static void FE_CrAP_TurnOffAsset(CrAPAsset* pAsset);
static void sTurnOnLogo(s16 nPart, int b, int i);
static void FE_CrAP_TurnOnAsset(CrAPAsset* pAsset);
static u8   FE_CrAP_IsFadeOutCategory(int nPart);
static int  FE_CrAP_GetAssetIndexFromAsset(CrAPAsset* pAsset);
static int  FE_CrAP_GetFirstCategoryAssetID(s16 nPart);
static void FE_CrAP_LoadAssetsFromStream(TStreamData* pObject);
static void FE_CrAP_LoadStringsFromStream(TStreamData* pObject);
static void FE_CrAP_PostAssetsLoad(void);
static void FE_CrAP_GetAssetVariantName(CrAPAsset* pAsset, char* pName);
static void CrAPAssetsByteSwap(void);
static void FE_CrAP_PostStringsLoad(void);
static void FE_CheckSpecialCaseConnections(CrAPAsset* pAsset);
static u8   FE_IsMatchingSubCategory(s16 nPart, int nCategory, int nWanted);
static u8   FE_CrAP_TryClubSwappingAsset(CrAPAsset* pAsset);
static int  FE_CrAP_GetClubSkinsForAsset(CrAPAsset* pAsset, Skin** apSkins);
static u8   FE_CrAP_TryBallSwappingAsset(CrAPAsset* pAsset);
static void FE_CrAP_ApplyAssetParts(CrAPAsset* pAsset, Skin* pSkin);
static void FE_CrAP_ApplyAssetSets(CrAPAsset* pAsset, Skin* pSkin);
static void FE_CrAP_ApplyAssetSetsToClubSkin(CrAPAsset* pAsset, Skin* pSkin);
static void FE_CrAP_RemoveAssetParts(CrAPAsset* pAsset, Skin* pSkin);
static void FE_CrAP_RemoveAssetSets(CrAPAsset* pAsset, Skin* pSkin);
static int  FE_SetHintString(MsgArg* pArg, char* sz);

// Allocate the Create-A-Player database (empty until the 'CR_A' and 'CR_S' objects load), its per-part
// first-asset table, the list caches and the 64 sponsorship records (gpCrAPSponsorshipItems), and
// clear the caches.
void FE_CrAP_InitModule(void) {
    gpCrAPDB = Circular_MemAllocFunc(sizeof(CrAPDB), MEMTYPE_LOW, 0, "FE_CrAPDB.c", 211);
    gpCrAPDB->pAssets = NULL;
    gpCrAPDB->pStrings = NULL;
    gpCrAPDB->nAssets = 0;
    gpCrAPDB->uStringsSize = 0;
    gpCrAPDB->nGender = 0;
    gpCrAPDB->bTriggerAnims = 1;
    gpCrAPUnreadSubcategoryCounts = Circular_MemAllocFunc(CRAP_NUM_PARTS * sizeof(s32), MEMTYPE_LOW, 0,
                                                          "FE_CrAPDB.c", 219);
    gpCrAPUnreadEntryCounts = Circular_MemAllocFunc(CRAP_NUM_PARTS * 64 * sizeof(s32), MEMTYPE_LOW, 0,
                                         "FE_CrAPDB.c", 220);
    gpCrAPUnreadSubcategories = Circular_MemAllocFunc(CRAP_NUM_PARTS * 64 * sizeof(s32), MEMTYPE_LOW, 0,
                                         "FE_CrAPDB.c", 221);
    gpCrAPFirstAssets = Circular_MemAllocFunc(CRAP_NUM_PARTS * sizeof(s32), MEMTYPE_LOW, 0, "FE_CrAPDB.c",
                                              222);
    gpCrAPSponsorshipItems = Circular_MemAllocFunc(64 * sizeof(CrAPRecord), MEMTYPE_LOW, 0, "FE_CrAPDB.c",
                                                   224);
    gNumCrAPSponsorshipItems = 0;
    FE_CrAP_ResetLastCategoryTables();
    gpCrAPAssetsObject = NULL;
    gpCrAPStringsObject = NULL;
}

// Forget the cached list sizes and categories: gpCrAPUnreadSubcategoryCounts, gpCrAPUnreadEntryCounts
// and gpCrAPUnreadSubcategories go to -1 (FE_CrAP_SetCurrentGender calls it, since the lists change
// with the gender).
static void FE_CrAP_ResetLastCategoryTables(void) {
    int nPart;
    s32 i;

    for (nPart = 0; nPart < CRAP_NUM_PARTS; nPart++) {
        gpCrAPUnreadSubcategoryCounts[nPart] = -1;
        // 64 entries from the row's start: the row (CRAP_NUM_PARTS long) and part of those after it
        for (i = 0; i < 64; i++) {
            gpCrAPUnreadEntryCounts[nPart * CRAP_NUM_PARTS + i] = -1;
            gpCrAPUnreadSubcategories[nPart * CRAP_NUM_PARTS + i] = -1;
        }
    }
}

// Free the database: its stream objects, the database and its tables.
void FE_CrAP_CloseModule(void) {
    if (gpCrAPAssetsObject != NULL) {
        Circular_MemFreeFunc(gpCrAPAssetsObject);
    }
    if (gpCrAPStringsObject != NULL) {
        Circular_MemFreeFunc(gpCrAPStringsObject);
    }
    gpCrAPStringsObject = NULL;
    gpCrAPAssetsObject = NULL;
    if (gpCrAPDB != NULL) {
        Circular_MemFreeFunc(gpCrAPDB);
    }
    if (gpCrAPUnreadSubcategoryCounts != NULL) {
        Circular_MemFreeFunc(gpCrAPUnreadSubcategoryCounts);
    }
    if (gpCrAPUnreadEntryCounts != NULL) {
        Circular_MemFreeFunc(gpCrAPUnreadEntryCounts);
    }
    if (gpCrAPUnreadSubcategories != NULL) {
        Circular_MemFreeFunc(gpCrAPUnreadSubcategories);
    }
    if (gpCrAPFirstAssets != NULL) {
        Circular_MemFreeFunc(gpCrAPFirstAssets);
    }
    if (gpCrAPSponsorshipItems != NULL) {
        Circular_MemFreeFunc(gpCrAPSponsorshipItems);
    }
    gpCrAPUnreadSubcategoryCounts = NULL;
    gpCrAPUnreadEntryCounts = NULL;
    gpCrAPUnreadSubcategories = NULL;
    gpCrAPFirstAssets = NULL;
    gpCrAPSponsorshipItems = NULL;
    gpCrAPDB = NULL;
}

// The asset an asset takes its attributes from: for lock kind 28 the asset its nLock names,
// otherwise itself.
static int sGetLinkedAssetID(int nAsset) {
    CrAPAsset* pAsset = &gpCrAPDB->pAssets[nAsset];

    if (pAsset->nLockKind == 28) {
        return pAsset->nLock;
    }
    return nAsset;
}

// The asset an asset takes its attributes from.
static CrAPAsset* sGetLinkedAsset(CrAPAsset* pAsset) {
    return FE_CrAP_GetAssetFromAssetIndex(sGetLinkedAssetID(FE_CrAP_GetAssetIndexFromAsset(pAsset)));
}

// Let the menu golfer's animation and camera calls (FEgolferanim.c) run (1) or do nothing (0);
// callers turn it off while putting on many parts at once.
void FE_CrAP_SetTriggerAnims(u8 b) {
    gpCrAPDB->bTriggerAnims = b;
}

// Whether putting on an asset runs the menu golfer's animation and camera calls (1) or not (0); see
// FE_CrAP_SetTriggerAnims.
u8 FE_CrAP_GetTriggerAnims(void) {
    return gpCrAPDB->bTriggerAnims;
}

// Set the gender of the golfer being created, which picks the assets offered, and clear the cached
// list tables (FE_CrAP_ResetLastCategoryTables).
void FE_CrAP_SetCurrentGender(s8 n) {
    gpCrAPDB->nGender = n;
    FE_CrAP_ResetLastCategoryTables();
}

// The gender of the golfer being created (FE_CrAP_SetCurrentGender), which picks the assets offered
// (FE_IsValidCurrentGender).
s8 FE_CrAP_GetCurrentGender(void) {
    return gpCrAPDB->nGender;
}

// An asset's gender, as FE_IsValidCurrentGender tests it (2: suits either).
s8 FE_CrAP_GetAssetGender(int nAsset) {
    return gpCrAPDB->pAssets[nAsset].nGender;
}

// Empty the profile's slot of the asset.
static void FE_CrAP_ClearEquippedAsset(CrAPAsset* pAsset) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s16 nSlot = pAsset->itemSlot;

    if (nSlot >= 0 && nSlot < CRAP_NUM_ITEM_SLOTS) {
        pProfile->aEquippedAssets[nSlot] = -1;
    }
}

// Put the asset in its slot of the profile.
static void FE_CrAP_EquipAsset(CrAPAsset* pAsset) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s16 nSlot = pAsset->itemSlot;

    if (nSlot >= 0 && nSlot < CRAP_NUM_ITEM_SLOTS) {
        pProfile->aEquippedAssets[nSlot] = FE_CrAP_GetAssetIndexFromAsset(pAsset);
    }
}

// The asset (the one it takes its attributes from) is the one in its slot of the profile.
u8 FE_CrAP_IsAssetEquipped(CrAPAsset* pAsset) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    CrAPAsset* pBase = sGetLinkedAsset(pAsset);
    s16 nSlot = pBase->itemSlot;

    if (nSlot >= 0 && nSlot < CRAP_NUM_ITEM_SLOTS) {
        return pProfile->aEquippedAssets[nSlot] == FE_CrAP_GetAssetIndexFromAsset(pBase);
    }
    return 0;
}

// The asset index in the profile's slot nSlot (-1: empty, or nSlot is not 0..52).
int FE_CrAP_GetEquippedAsset(s16 nSlot) {
    SaveProfile* pProfile = FE_GetCurrentProfile();

    if (nSlot >= 0 && nSlot < CRAP_NUM_ITEM_SLOTS) {
        return pProfile->aEquippedAssets[nSlot];
    }
    return -1;
}

// Save the created golfer's body skin entries in the profile.
static void FE_CrAP_SaveBodySkinChoices(void) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    Skin* pSkin = gpCrAPState->pShown->pChar->pSkin;

    Mem_cpy(pProfile->choices.aParts, pSkin->aParts[SKINCHOICE_NEWEST],
            SkinPart_GetNumParts(pSkin) * sizeof(SkinChoice));
    Mem_cpy(pProfile->choices.aSets, pSkin->aSets[SKINCHOICE_NEWEST],
            SkinPart_GetNumSets(pSkin) * sizeof(SkinChoice));
}

// Save the six club skins' part and set choices of the golfer being edited in the profile
// (choices.aClubParts, aClubSets), as FE_CrAP_SaveBodySkinChoices does for the body.
static void FE_CrAP_SaveClubSkinChoices(void) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    Skin* pSkin;
    int i;

    for (i = 0; i < CLUBCLASS_NUM; i++) {
        pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[i];
        Mem_cpy(pProfile->choices.aClubParts[i], pSkin->aParts[SKINCHOICE_NEWEST],
                SkinPart_GetNumParts(pSkin) * sizeof(SkinChoice));
        Mem_cpy(pProfile->choices.aClubSets[i], pSkin->aSets[SKINCHOICE_NEWEST],
                SkinPart_GetNumSets(pSkin) * sizeof(SkinChoice));
    }
}

// Part 13 (custom animations): take the asset's animation (its first variant's name) out of the
// profile's animation list b, when it is there.
static void sTurnOffAnimation(CrAPAsset* pAsset, int b) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    char szName[16];

    FE_CrAP_GetAssetVariantName(pAsset, szName);
    if (FE_CrAP_IsCustomAnimationSelected(pProfile, b, szName)) {
        FE_CrAP_RemoveCustomAnimation(pProfile, b, szName);
    }
}

// Take the asset (the one it takes its attributes from) off the golfer being edited and out of its
// slot of the profile.
static void FE_CrAP_TurnOffAsset(CrAPAsset* pAsset) {
    Skin* pSkin;
    CrAPAsset* pBase;

    FE_GetCurrentProfile();
    pBase = sGetLinkedAsset(pAsset);
    if (pBase->itemSlot != -1) {
        pSkin = gpCrAPState->pShown->pChar->pSkin;
        FE_CrAP_RemoveAssetParts(pBase, pSkin);
        FE_CrAP_RemoveAssetSets(pBase, pSkin);
        FE_SetDelayTextureSwap(0, 0.0f);
        Character_RequestClothesUpdateFE(gpCrAPState->pShown->nIndex);
        FE_CrAP_SaveBodySkinChoices();
        FE_CrAP_ClearEquippedAsset(pBase);
    }
}

// Take choice i under entry b of a part's list off the golfer being edited: a part 13 animation
// comes out of the profile's list b, any other asset off the body skin and out of its slot. Nothing
// without a menu golfer or such a choice.
void FE_CrAP_TurnOffPart(s16 nPart, int b, int i) {
    CrAPAsset* pAsset;

    FE_GetCurrentProfile();
    if (gpCrAPState->pShown->pChar != NULL
        && (pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i)) != NULL) {
        if (nPart == 13) {
            sTurnOffAnimation(pAsset, b);
        } else {
            FE_CrAP_TurnOffAsset(pAsset);
        }
    }
}

// The player may pick the asset: it was not locked when last checked (aAssetLocked) and the profile
// owns it (aAssetOwned: set for the level 0 assets, cleared when one is sold).
u8 FE_CrAP_IsAssetAvailableForUser(int nAsset) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    if (!BitArray_TestBit(pProfile->aAssetLocked, nAsset)
        && BitArray_TestBit(pProfile->aAssetOwned, nAsset)) {
        return 1;
    }
    return 0;
}

// Part 13 (custom animations): take the asset's animation out of the profile's list b when it is
// there; otherwise add it, and the menu golfer plays it with the asset's camera shot
// cameraNameSymbolNdx unless it already plays it.
static void sTurnOnAnimation(CrAPAsset* pAsset, int b) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    char szName[24];

    FE_CrAP_GetAssetVariantName(pAsset, szName);
    if (FE_CrAP_IsCustomAnimationSelected(pProfile, b, szName)) {
        FE_CrAP_RemoveCustomAnimation(pProfile, b, szName);
    } else {
        FE_CrAP_AddCustomAnimation(pProfile, b, szName);
        if (FE_GetCurrentAnimName() == NULL || strcmp(FE_GetCurrentAnimName(), szName) != 0) {
            FE_QueueCrAPAnim(szName, FE_CrAP_GetStringFromTable(pAsset->cameraNameSymbolNdx), 1, 0);
        }
    }
    FE_SetDelayTextureSwap(0, 0.0f);
}

// Part 17 (logos and tattoos): give logo place b (gCrAPLogoSetNames: the shirt, hat and glove logos,
// the arm and leg tattoos) variant i. Variants 1..5 are the profile's user logos 0..4, whose own set
// "userlogo<n>" then gets its "square" or "wide" variant from the logo's shape. Saves the body skin
// choices.
static void sTurnOnLogo(s16 nPart, int b, int i) {
    char szLogo[32];
    char szShape[32];
    u64 uSetId;
    u64 uVariantId;
    SaveProfile* pProfile = FE_GetCurrentProfile();
    Skin* pSkin;
    int nLogo = i - 1;
    s32 nSet;
    s32 nVariant;

    FE_SetNewTexturesFlag(1);
    pSkin = gpCrAPState->pShown->pChar->pSkin;
    FE_SetDelayTextureSwap(0, 0.0f);
    SKA_PackName(&uSetId, gCrAPLogoSetNames[b]);
    nSet = SkinPart_FindSet(pSkin, uSetId);
    SkinPart_ChooseSet(pSkin, nSet, i, 0);
    if (i > 0 && i <= SAVE_NUM_LOGOS) {
        sprintf(szLogo, "%s%d", "userlogo", nLogo);
        if (pProfile->choices.aLogo[nLogo].nShape == LOGO_SQUARE) {
            strcpy(szShape, "square");
        } else {
            strcpy(szShape, "wide");
        }
        SKA_PackName(&uSetId, szLogo);
        SKA_PackName(&uVariantId, szShape);
        nSet = SkinPart_FindSet(pSkin, uSetId);
        nVariant = SkinPart_FindSetVariant(pSkin, nSet, uVariantId);
        SkinPart_ChooseSet(pSkin, nSet, nVariant, 0);
    }
    Character_RequestClothesUpdateFE(gpCrAPState->pShown->nIndex);
    FE_CrAP_SaveBodySkinChoices();
}

// Part 18 (the body sliders): show the slider asset on the menu golfer. The golfer turns to the front
// when the asset's ID differs from the last one shown (kept by FE_SetLastCrAPAsset), then plays the
// asset's animation animNameSymbolNdx with its camera shot cameraNameSymbolNdx unless that animation
// already plays.
static void sApplySlider(CrAPAsset* pAsset) {
    FE_SetDelayTextureSwap(0, 0.0f);
    if (pAsset->ID != FE_GetLastCrAPAsset()) {
        FE_SetCrapRotation(1, 0.0f);
    }
    FE_SetLastCrAPAsset(pAsset->ID);
    if (FE_GetCurrentAnimName() == NULL
        || strcmp(FE_GetCurrentAnimName(), FE_CrAP_GetStringFromTable(pAsset->animNameSymbolNdx)) != 0) {
        if (FE_vTriggerCrAPAnimAndCamera(FE_CrAP_GetStringFromTable(pAsset->animNameSymbolNdx),
                                         FE_CrAP_GetStringFromTable(pAsset->cameraNameSymbolNdx),
                        1)) {
            FE_SetAnimRepeatCount(1);
        }
    } else {
        FE_SetAnimRepeatCount(1);
    }
}

// Put the asset (the one it takes its attributes from) on the golfer being edited and in its slot
// of the profile, and show it off. Club assets go on the club skins (the golfer takes up that
// club), balls on the ball; any other replaces its slot's asset on the body skin. Then its
// animation animNameSymbolNdx plays with its camera shot cameraNameSymbolNdx: for the fade-out parts
// (FE_CrAP_IsFadeOutCategory) with the texture swap delayed (by 4 for the "gdlcrp07" and "fdlcrp07"
// animations), otherwise at once, the golfer turning to the front when the part changes. The
// replaced asset and this one are kept for FE_CrAP_RestoreLastRemovedAsset. Nothing for an asset
// without a slot (itemSlot -1).
static void FE_CrAP_TurnOnAsset(CrAPAsset* pAsset) {
    int nPart;
    u8 bLoop;
    s8 nPlay;
    Skin* pSkin;
    f32 fAngle;
    int nOld;

    FE_GetCurrentProfile();
    fAngle = 0.0f;
    bLoop = 0;
    nPlay = 1;
    pSkin = gpCrAPState->pShown->pChar->pSkin;
    pAsset = sGetLinkedAsset(pAsset);
    gCrAPReplacedAsset = FE_CrAP_GetEquippedAsset(pAsset->itemSlot);
    gCrAPLastAppliedAsset = FE_CrAP_GetAssetIndexFromAsset(pAsset);
    if (pAsset->itemSlot == -1) {
        return;
    }
    nPart = pAsset->nPart;
    FE_SetNewTexturesFlag(1);
    if (FE_CrAP_TryClubSwappingAsset(pAsset)) {
        FE_SetClubStatesAllowed(0);
        Character_RequestClothesUpdateFE(gpCrAPState->pShown->nIndex);
        if (stricmp(FE_CrAP_GetStringFromTable(pAsset->animNameSymbolNdx), "gdlcrp07") == 0 ||
            stricmp(FE_CrAP_GetStringFromTable(pAsset->animNameSymbolNdx), "fdlcrp07") == 0) {
            fAngle = 4.0f;
            FE_SetCrapRenderState(0);
        } else if (FE_GetCrapRenderState() != 1) {
            FE_SetTempCrapRenderState(1);
            if (stricmp(FE_CrAP_GetStringFromTable(pAsset->nCategory), "Fairway Woods") == 0) {
                FE_SetTempCrapClub(1);
            } else if (stricmp(FE_CrAP_GetStringFromTable(pAsset->nCategory), "Iron Sets") == 0) {
                FE_SetTempCrapClub(3);
            } else if (stricmp(FE_CrAP_GetStringFromTable(pAsset->nCategory), "Wedge Sets") == 0) {
                FE_SetTempCrapClub(5);
            } else if (stricmp(FE_CrAP_GetStringFromTable(pAsset->nCategory), "Putters") == 0) {
                FE_SetTempCrapClub(2);
            }
        } else {
            FE_RestartClubIdleAnim();
            bLoop = 1;
            nPlay = 0;
        }
        FE_CrAP_SaveClubSkinChoices();
        FE_CrAP_ClearEquippedAsset(pAsset);
    } else if (FE_CrAP_TryBallSwappingAsset(pAsset)) {
        if (FE_GetCrapRenderState() != 2) {
            FE_SetTempCrapRenderState(2);
        } else {
            nPlay = 0;
        }
        FE_CrAP_ClearEquippedAsset(pAsset);
    } else {
        nOld = FE_CrAP_GetEquippedAsset(pAsset->itemSlot);
        if (nOld >= 0) {
            FE_CrAP_TurnOffAsset(FE_CrAP_GetAssetFromAssetIndex(nOld));
        }
        FE_CrAP_ApplyAssetParts(pAsset, pSkin);
        FE_CrAP_ApplyAssetSets(pAsset, pSkin);
        Character_RequestClothesUpdateFE(gpCrAPState->pShown->nIndex);
        FE_CrAP_SaveBodySkinChoices();
        if (FE_GetCrapRenderState() != 0) {
            FE_SetTempCrapRenderState(0);
        }
    }
    if (strcmp(FE_CrAP_GetStringFromTable(pAsset->animNameSymbolNdx), "") == 0
        || strcmp(FE_CrAP_GetStringFromTable(pAsset->animNameSymbolNdx), "0") == 0 ||
        !FE_CrAP_IsFadeOutCategory(nPart)) {
        FE_SetDelayTextureSwap(0, 0.0f);
        if (FE_GetCurrentAnimName() == NULL
            || strcmp(FE_GetCurrentAnimName(), FE_CrAP_GetStringFromTable(pAsset->animNameSymbolNdx)) != 0) {
            FE_vTriggerCrAPAnimAndCamera(FE_CrAP_GetStringFromTable(pAsset->animNameSymbolNdx),
                                         FE_CrAP_GetStringFromTable(pAsset->cameraNameSymbolNdx),
                        1);
        } else {
            FE_SetAnimRepeatCount(1);
        }
        if (nPart != FE_GetLastCrAPCategory()) {
            FE_SetCrapRotation(1, 0.0f);
        }
        FE_SetLastCrAPCategory(nPart);
    } else {
        FE_SetDelayTextureSwap(1, fAngle);
        FE_QueueCrAPAnim(FE_CrAP_GetStringFromTable(pAsset->animNameSymbolNdx),
                         FE_CrAP_GetStringFromTable(pAsset->cameraNameSymbolNdx),
                    nPlay, bLoop);
    }
    FE_CrAP_EquipAsset(pAsset);
    FE_CheckSpecialCaseConnections(pAsset);
}

// Put choice i under entry b of a part's list on the golfer being edited: part 13 toggles a custom
// animation (and is noted for FE_CrAP_RestoreLastRemovedAsset), part 17 a logo (sTurnOnLogo), part
// 18 a slider (sApplySlider), the others go through FE_CrAP_TurnOnAsset. Nothing without a menu
// golfer.
void FE_CrAP_TurnOnPart(s16 nPart, int b, int i) {
    int nAsset;
    CrAPAsset* pAsset = NULL;

    FE_GetCurrentProfile();
    if (gpCrAPState->pShown->pChar == NULL) {
        return;
    }
    if (nPart != 17) {
        FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(nPart, b);
        nAsset = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
        pAsset = FE_CrAP_GetAssetFromAssetIndex(nAsset);
    }
    if (pAsset == NULL && nPart != 17) {
        return;
    }
    FE_SetAnimRepeatCount(0);
    if (nPart == 13) {
        gCrAPLastAppliedAsset = nAsset;
        gCrAPReplacedAsset = -1;
        sTurnOnAnimation(pAsset, b);
    } else if (nPart == 17) {
        sTurnOnLogo(nPart, b, i);
    } else if (nPart == 18) {
        sApplySlider(pAsset);
    } else if (pAsset != NULL) {
        FE_CrAP_TurnOnAsset(pAsset);
    }
}

// Undo the last FE_CrAP_TurnOnAsset or part 13 FE_CrAP_TurnOnPart: put back the asset it replaced
// (gCrAPReplacedAsset, with the golfer's animations off), or when it replaced none take the new one
// (gCrAPLastAppliedAsset) off again, a part 13 animation coming out of its list. Clears both.
void FE_CrAP_RestoreLastRemovedAsset(void) {
    CrAPAsset* pAsset;
    s16 nKind;
    s32 nPart;
    s32 nChoice;

    FE_GetCurrentProfile();
    if (gCrAPReplacedAsset != -1) {
        FE_CrAP_SetTriggerAnims(0);
        FE_CrAP_TurnOnAsset(FE_CrAP_GetAssetFromAssetIndex(gCrAPReplacedAsset));
        FE_CrAP_SetTriggerAnims(1);
    } else if (gCrAPLastAppliedAsset != -1) {
        pAsset = FE_CrAP_GetAssetFromAssetIndex(gCrAPLastAppliedAsset);
        if (pAsset->nPart == 13) {
            FE_CrAP_GetCategorySubcategoryAndEntryNumFromAssetID(gCrAPLastAppliedAsset, &nKind, &nPart,
                    &nChoice);
            sTurnOffAnimation(pAsset, nPart);
        } else {
            FE_CrAP_TurnOffAsset(pAsset);
        }
    }
    FE_ResetCrAPGolferFromPreview();
    gCrAPReplacedAsset = -1;
    gCrAPLastAppliedAsset = -1;
}

// The parts whose new asset FE_CrAP_TurnOnAsset shows under its animation with the texture swap
// delayed (FE_SetDelayTextureSwap): headwear, shirts, pants and shorts (0..2), shoes and eyewear (7, 8), part
// 12, watches and jewelry, miscellaneous (19, 20).
static u8 FE_CrAP_IsFadeOutCategory(int nPart) {
    if ((u32)nPart <= 2 || (u32)(nPart - 7) <= 1 || nPart == 12 || nPart == 19 || nPart == 20) {
        return 1;
    }
    return 0;
}

// How many choices entry b of a part's list has: the part's assets offered for the current gender that
// fit the entry's category (all of them for an "All ..." entry). Also written to
// gpCrAPUnreadEntryCounts, which nothing reads.
int FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(s16 nPart, int b) {
    int nAsset;
    int nCount;
    int nWanted;
    int nFirst;

    nFirst = FE_CrAP_GetFirstCategoryAssetID(nPart);
    nCount = 0;
    nWanted = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(nPart, b);
    for (nAsset = nFirst; nAsset < gpCrAPDB->nAssets; nAsset++) {
        if (nPart == gpCrAPDB->pAssets[nAsset].nPart
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[nAsset].nGender) &&
            FE_IsMatchingSubCategory(nPart, gpCrAPDB->pAssets[nAsset].nCategory, nWanted)) {
            nCount++;
        }
    }
    gpCrAPUnreadEntryCounts[b + nPart * CRAP_NUM_PARTS] = nCount;
    return nCount;
}

// How many entries a part's list has: one per category among its offered assets, plus its "All ..."
// entry when it has one (kept in gpCrAPUnreadSubcategoryCounts).
int FE_CrAP_GetNumberOfSubcategoryIndicesForCategory(s16 nPart) {
    int nCount = 0;
    int i;
    int j;
    u8 bLater;

    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (nPart == gpCrAPDB->pAssets[i].nPart
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].nGender)) {
            // a category is counted at its last asset
            bLater = 0;
            for (j = i + 1; j < gpCrAPDB->nAssets; j++) {
                if (nPart == gpCrAPDB->pAssets[j].nPart
                    && FE_IsValidCurrentGender(gpCrAPDB->pAssets[j].nGender) &&
                    gpCrAPDB->pAssets[j].nCategory == gpCrAPDB->pAssets[i].nCategory) {
                    bLater = 1;
                    break;
                }
            }
            if (!bLater) {
                nCount++;
            }
        }
    }
    if (gCrAPAllEntryNames[nPart][0] != '\0') {
        nCount++;
    }
    gpCrAPUnreadSubcategoryCounts[nPart] = nCount;
    return nCount;
}

// The category of entry n of a part's list, as the offset of its name in 'CR_S': the part's
// categories in the order its assets offered for the current gender list them, after the "All ..."
// entry when the part has one (-1 for that entry; 0x40: no such entry, or 64 categories found).
// Also written to gpCrAPUnreadSubcategories, which nothing reads.
int FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(s16 nPart, int n) {
    s32 aCategories[64];
    int i;
    int nFound = 0;
    int j;
    int bKnown;
    int nFirst;

    nFirst = FE_CrAP_GetFirstCategoryAssetID(nPart);
    if (gCrAPAllEntryNames[nPart][0] != '\0') {
        if (n == 0) {
            return -1;
        }
        n--;
    }
    for (i = nFirst; i < gpCrAPDB->nAssets; i++) {
        if (nPart == gpCrAPDB->pAssets[i].nPart
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].nGender)) {
            bKnown = 0;
            for (j = 0; j < nFound; j++) {
                if (aCategories[j] == gpCrAPDB->pAssets[i].nCategory) {
                    bKnown = 1;
                    break;
                }
            }
            if (!bKnown) {
                aCategories[nFound++] = gpCrAPDB->pAssets[i].nCategory;
            }
            if (nFound == 64) {
                return 0x40;
            }
        }
    }
    if (n >= 0 && n < nFound) {
        gpCrAPUnreadSubcategories[n + nPart * CRAP_NUM_PARTS] = aCategories[n];
        return aCategories[n];
    }
    return 0x40;
}

// The entry of a part's list that shows category nCategory (-1: none), the reverse of
// FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex. For a part with an "All ..." entry,
// category j > 0 is entry j + 1 but the first category gives 0, the "All ..." entry.
static int FE_CrAP_GetSubCategoryIndexForCategoryAndSubcategoryID(s16 nPart, int nCategory) {
    s32 aCategories[64];
    int i;
    int nFound = 0;
    int j;
    int bKnown;
    int nFirst;

    nFirst = FE_CrAP_GetFirstCategoryAssetID(nPart);
    for (i = nFirst; i < gpCrAPDB->nAssets; i++) {
        if (nPart == gpCrAPDB->pAssets[i].nPart
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].nGender)) {
            bKnown = 0;
            for (j = 0; j < nFound; j++) {
                if (aCategories[j] == gpCrAPDB->pAssets[i].nCategory) {
                    bKnown = 1;
                    break;
                }
            }
            if (!bKnown) {
                aCategories[nFound++] = gpCrAPDB->pAssets[i].nCategory;
            }
            if (nFound == 64) {
                return -1;
            }
        }
    }
    for (j = 0; j < nFound; j++) {
        if (nCategory == aCategories[j]) {
            if (gCrAPAllEntryNames[nPart][0] != '\0') {
                return (j > 0) ? j + 1 : 0;
            }
            return j;
        }
    }
    return -1;
}

// Copy the name of entry n of a part's list into pDst: the "All ..." name for entry 0 of a part
// that has one, else its category's name from 'CR_S'. 0 when the names are not loaded, pDst is NULL
// or there is no such entry.
u8 FE_CrAP_GetSubCategoryNameForCategoryAndSubcategoryIndex(s16 nPart, int n, char* pDst) {
    int nCategory;

    if (gpCrAPDB->pStrings == NULL) {
        return 0;
    }
    if (pDst == NULL) {
        return 0;
    }
    if (gCrAPAllEntryNames[nPart][0] != '\0' && n == 0) {
        strcpy(pDst, gCrAPAllEntryNames[nPart]);
        return 1;
    }
    nCategory = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(nPart, n);
    if (nCategory == 0x40) {
        return 0;
    }
    if (nCategory == -1) {
        return 0;
    }
    strcpy(pDst, gpCrAPDB->pStrings + nCategory);
    return 1;
}

// A part's choice i under its list entry b: the i-th asset offered for the current gender that fits
// the entry (NULL: none).
CrAPAsset* FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(s16 nPart, int b, int i) {
    int nAsset;
    int n;
    int nWanted;
    int nFirst;

    nFirst = FE_CrAP_GetFirstCategoryAssetID(nPart);
    nWanted = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(nPart, b);
    n = 0;
    for (nAsset = nFirst; nAsset < gpCrAPDB->nAssets; nAsset++) {
        if (nPart == gpCrAPDB->pAssets[nAsset].nPart &&
            FE_IsValidCurrentGender(gpCrAPDB->pAssets[nAsset].nGender) &&
            FE_IsMatchingSubCategory(nPart, gpCrAPDB->pAssets[nAsset].nCategory, nWanted)) {
            if (n == i) {
                return &gpCrAPDB->pAssets[nAsset];
            }
            n++;
        }
    }
    return NULL;
}

// The database's asset number nAsset (no range check); FE_CrAP_GetAssetIndexFromAsset is the
// reverse.
CrAPAsset* FE_CrAP_GetAssetFromAssetIndex(int nAsset) {
    return &gpCrAPDB->pAssets[nAsset];
}

// The number of pAsset, an entry of the database's asset array (the reverse of
// FE_CrAP_GetAssetFromAssetIndex).
static int FE_CrAP_GetAssetIndexFromAsset(CrAPAsset* pAsset) {
    return pAsset - gpCrAPDB->pAssets;
}

// The asset index of a part's choice i under its list entry b: the i-th asset offered for the
// current gender that fits the entry (-1: none).
int FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(s16 nPart, int b, int i) {
    int nAsset;
    int n;
    int nWanted;
    int nFirst;

    nFirst = FE_CrAP_GetFirstCategoryAssetID(nPart);
    nWanted = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(nPart, b);
    n = 0;
    for (nAsset = nFirst; nAsset < gpCrAPDB->nAssets; nAsset++) {
        if (nPart == gpCrAPDB->pAssets[nAsset].nPart
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[nAsset].nGender) &&
            FE_IsMatchingSubCategory(nPart, gpCrAPDB->pAssets[nAsset].nCategory, nWanted)) {
            if (n == i) {
                return nAsset;
            }
            n++;
        }
    }
    // Both ways end the same.
    if (gSession.uFlags & SESSION_DEMO_SETUP) {
        return -1;
    }
    return -1;
}

// Have the stream loader hand the 'CR_A' (assets) and 'CR_S' (names) objects to
// FE_CrAP_LoadAssetsFromStream and FE_CrAP_LoadStringsFromStream as they load.
void FE_CrAP_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('CR_A', FE_CrAP_LoadAssetsFromStream);
    Stream_RegisterLoadChunkCallback('CR_S', FE_CrAP_LoadStringsFromStream);
}

// Note each part's first asset in gpCrAPFirstAssets (0 when the part has none); the list functions
// start their scans there (FE_CrAP_GetFirstCategoryAssetID).
static void FE_CrAP_SetupFirstAssetIDs(void) {
    int nPart;
    int i;
    for (nPart = 0; nPart < CRAP_NUM_PARTS; nPart++) {
        gpCrAPFirstAssets[nPart] = 0;
        for (i = 0; i < gpCrAPDB->nAssets; i++) {
            if (nPart == gpCrAPDB->pAssets[i].nPart) {
                gpCrAPFirstAssets[nPart] = i;
                break;
            }
        }
    }
}

// The index of a part's first asset, as FE_CrAP_SetupFirstAssetIDs found it (0 when the part has none).
static int FE_CrAP_GetFirstCategoryAssetID(s16 nPart) {
    return gpCrAPFirstAssets[nPart];
}

// Stop taking the database's stream objects ('CR_A' and 'CR_S').
void FE_CrAP_UnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('CR_A');
    Stream_UnregisterLoadChunkCallback('CR_S');
}

// The 'CR_A' stream handler: the object's data becomes the asset array (0x118 bytes each),
// byte-swapped; the object is kept for FE_CrAP_CloseModule to free, and FE_CrAP_PostAssetsLoad
// runs.
static void FE_CrAP_LoadAssetsFromStream(TStreamData* pObject) {
    if (pObject != NULL) {
        gpCrAPDB->pAssets = (CrAPAsset*)pObject->pData;
        gpCrAPDB->nAssets = pObject->uSize / sizeof(CrAPAsset);
        CrAPAssetsByteSwap();
        gpCrAPAssetsObject = pObject;
        FE_CrAP_PostAssetsLoad();
    }
}

// The 'CR_S' stream handler: the object's data becomes the names the assets use (categories,
// colours, animations, camera shots, unlock texts); the object is kept for FE_CrAP_CloseModule to
// free.
static void FE_CrAP_LoadStringsFromStream(TStreamData* pObject) {
    if (pObject != NULL) {
        gpCrAPDB->pStrings = (char*)pObject->pData;
        gpCrAPDB->uStringsSize = pObject->uSize;
        FE_CrAP_PostStringsLoad();
        gpCrAPStringsObject = pObject;
    }
}

// With the assets loaded: index the parts and pick the day's random assets.
static void FE_CrAP_PostAssetsLoad(void) {
    FE_CrAP_SetupFirstAssetIDs();
    FE_SetupSaleInfo();
}

// The name of choice i under entry b of a part's list, as the part picker shows it (NULL: no such
// choice).
char* FE_CrAP_GetPartName(s16 nPart, int b, int i) {
    CrAPAsset* pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
    if (pAsset == NULL) {
        return NULL;
    }
    return pAsset->szName;
}

// The first of the three colour ids of choice i under entry b of a part's list (color1); 0 when there
// is no such choice.
s16 FE_CrAP_GetPartColor1(s16 nPart, int b, int i) {
    CrAPAsset* pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
    if (pAsset == NULL) {
        return 0;
    }
    return pAsset->color1;
}

// The second colour id of choice i under entry b of a part's list (color2); 0 when there is no such
// choice.
s16 FE_CrAP_GetPartColor2(s16 nPart, int b, int i) {
    CrAPAsset* pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
    if (pAsset == NULL) {
        return 0;
    }
    return pAsset->color2;
}

// The third colour id of choice i under entry b of a part's list (color3); 0 when there is no such
// choice.
s16 FE_CrAP_GetPartColor3(s16 nPart, int b, int i) {
    CrAPAsset* pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
    if (pAsset == NULL) {
        return 0;
    }
    return pAsset->color3;
}

// A part's choice i: its sponsor, an index into the brand names (gCrAPSponsorNames); -1 when there is
// no such choice.
s16 FE_CrAP_GetPartSponsor(s16 nPart, int b, int i) {
    CrAPAsset* pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
    if (pAsset == NULL) {
        return -1;
    }
    return pAsset->sponsorID;
}

// The price of choice i under entry b of a part's list (retailPrice; -1: no such choice). Selling it
// back returns a quarter of it.
s32 FE_CrAP_GetPartRetailPrice(s16 nPart, int b, int i) {
    CrAPAsset* pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
    if (pAsset == NULL) {
        return -1;
    }
    return pAsset->retailPrice;
}

// The sale price of choice i under entry b of a part's list (salePrice; -1: no such choice).
s32 FE_CrAP_GetPartSalePrice(s16 nPart, int b, int i) {
    CrAPAsset* pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
    if (pAsset == NULL) {
        return -1;
    }
    return pAsset->salePrice;
}

// The level of choice i under entry b of a part's list (nLevel; -1: no such choice); the assets of
// level 0 are owned from the start.
s32 FE_CrAP_GetPartLevel(s16 nPart, int b, int i) {
    CrAPAsset* pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
    if (pAsset == NULL) {
        return -1;
    }
    return pAsset->nLevel;
}

// The first attribute choice i under entry b of a part's list raises (-1: none;
// FE_CrAP_GetPartAttributeUpgrade1ByAssetID). The choice must exist: for a missing one the index -1
// is used unchecked (FE_CrAPMessages.c checks first).
int FE_CrAP_GetPartAttributeUpgrade1(s16 nPart, int b, int i) {
    return FE_CrAP_GetPartAttributeUpgrade1ByAssetID(
            FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i));
}

// The tier choice i under entry b of a part's list raises its first attribute to; the choice must
// exist, as for FE_CrAP_GetPartAttributeUpgrade1.
int FE_CrAP_GetPartAttributeModifier1(s16 nPart, int b, int i) {
    return FE_CrAP_GetPartAttributeModifier1ByAssetID(
            FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i));
}

// The second attribute choice i under entry b of a part's list raises (-1: none); the choice must
// exist, as for FE_CrAP_GetPartAttributeUpgrade1.
int FE_CrAP_GetPartAttributeUpgrade2(s16 nPart, int b, int i) {
    return FE_CrAP_GetPartAttributeUpgrade2ByAssetID(
            FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i));
}

// The tier choice i under entry b of a part's list raises its second attribute to; the choice must
// exist, as for FE_CrAP_GetPartAttributeUpgrade1.
int FE_CrAP_GetPartAttributeModifier2(s16 nPart, int b, int i) {
    return FE_CrAP_GetPartAttributeModifier2ByAssetID(
            FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i));
}

// The first attribute an asset raises (-1: none); an asset of lock kind 28 gives that of the asset
// its nLock names (sGetLinkedAssetID).
int FE_CrAP_GetPartAttributeUpgrade1ByAssetID(int nAsset) {
    nAsset = sGetLinkedAssetID(nAsset);
    return gpCrAPDB->pAssets[nAsset].nAttrA;
}

// The tier an asset raises its first attribute to; lock kind 28 as in
// FE_CrAP_GetPartAttributeUpgrade1ByAssetID.
int FE_CrAP_GetPartAttributeModifier1ByAssetID(int nAsset) {
    nAsset = sGetLinkedAssetID(nAsset);
    return gpCrAPDB->pAssets[nAsset].nTierA;
}

// The second attribute an asset raises (-1: none); lock kind 28 as in
// FE_CrAP_GetPartAttributeUpgrade1ByAssetID.
int FE_CrAP_GetPartAttributeUpgrade2ByAssetID(int nAsset) {
    nAsset = sGetLinkedAssetID(nAsset);
    return gpCrAPDB->pAssets[nAsset].nAttrB;
}

// The tier an asset raises its second attribute to; lock kind 28 as in
// FE_CrAP_GetPartAttributeUpgrade1ByAssetID.
int FE_CrAP_GetPartAttributeModifier2ByAssetID(int nAsset) {
    nAsset = sGetLinkedAssetID(nAsset);
    return gpCrAPDB->pAssets[nAsset].nTierB;
}

// How choice i under entry b of a part's list is unlocked: its lock kind (2: a Game Boy Advance
// link, 12: an EA Sports Bio level, 17: an event's reward; 28: it shares another asset's attributes
// instead), -1 when there is no such choice. FE_CrAP_IsItemLocked tests the kinds.
s8 FE_CrAP_GetPartGMLockID(s16 nPart, int b, int i) {
    CrAPAsset* pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
    if (pAsset == NULL) {
        return -1;
    }
    return pAsset->nLockKind;
}

// The number that goes with the lock kind of choice i under entry b of a part's list (the bio
// level, the event, or for kind 28 the linked asset); -1 when there is no such choice.
s16 FE_CrAP_GetPartGMLockVal(s16 nPart, int b, int i) {
    CrAPAsset* pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
    if (pAsset == NULL) {
        return -1;
    }
    return pAsset->nLock;
}

// An asset's lock kind (see FE_CrAP_GetPartGMLockID); -1 when nAsset is not an asset.
s8 FE_CrAP_GetPartGMLockIDByAssetNum(int nAsset) {
    if (nAsset < 0 || nAsset >= gpCrAPDB->nAssets) {
        return -1;
    }
    return gpCrAPDB->pAssets[nAsset].nLockKind;
}

// The number that goes with an asset's lock kind (see FE_CrAP_GetPartGMLockVal); -1 when nAsset is
// not an asset.
s16 FE_CrAP_GetPartGMLockValByAssetNum(int nAsset) {
    if (nAsset < 0 || nAsset >= gpCrAPDB->nAssets) {
        return -1;
    }
    return gpCrAPDB->pAssets[nAsset].nLock;
}

// Value n (0..5) of a part's choice i under its list entry b: the asset's aPartValues[n]
// (FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum), or -1 when there is no such choice.
// The UI reads it through FE_CrAPMessages.c GM_vGetCrAPItemValue. What aPartValues holds is not known;
// it has six entries, like the asset's six colours.
int FE_CrAP_GetPartValue(s16 nPart, int b, int i, int n) {
    CrAPAsset* pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
    if (pAsset == NULL) {
        return -1;
    }
    return pAsset->aPartValues[n];
}

// Colour n of a part's choice i (from the list b), as RGBA bytes: the asset's own aColor[n], or for
// colour kinds 0..2 that colour of the skin option the asset picks, on the club skin its category
// uses (shafts and grips: the drivers' for the "fwd_" sets, else the irons') or the body skin.
void FE_CrAP_GetPartColorRGBA(s16 nPart, int b, int i, int n, u8* pColor) {
    char szSet[16];
    CrAPAsset* pAsset;
    char* szCategory;
    s32 nSet;
    s32 nVariant;
    s32 nOption;
    f32 (*pOption)[3];
    Skin* pSkin;

    pAsset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i);
    if (pAsset == NULL) {
        pColor[0] = 0;
        pColor[1] = 0;
        pColor[2] = 0;
        pColor[3] = 0xFF;
        return;
    }
    if (pAsset->aColorKind[n] == -1 || pAsset->aColorKind[n] > 2) {
        pColor[0] = pAsset->aColor[n][0];
        pColor[1] = pAsset->aColor[n][1];
        pColor[2] = pAsset->aColor[n][2];
        pColor[3] = pAsset->aColor[n][3];
        return;
    }
    if (gpCrAPState->pShown->pChar == NULL) {
        pColor[0] = pAsset->aColor[n][0];
        pColor[1] = pAsset->aColor[n][1];
        pColor[2] = pAsset->aColor[n][2];
        pColor[3] = pAsset->aColor[n][3];
        return;
    }
    szCategory = FE_CrAP_GetStringFromTable(pAsset->nCategory);
    if (stricmp(szCategory, "drivers") == 0) {
        pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_DRIVER];
    } else if (stricmp(szCategory, "Fairway Woods") == 0) {
        pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_FAIRWAY_WOOD];
    } else if (stricmp(szCategory, "Iron Sets") == 0) {
        pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_3];
    } else if (stricmp(szCategory, "Wedge Sets") == 0) {
        pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_WEDGE];
    } else if (stricmp(szCategory, "Putters") == 0) {
        pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_PUTTER];
    } else if (stricmp(szCategory, "shafts") == 0) {
        SKA_UnpackSwappedName(&pAsset->aSet[0], szSet);
        if (stricmp(szSet, "fwd_shaft") == 0) {
            pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_DRIVER];
        } else {
            pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_3];
        }
    } else if (stricmp(szCategory, "grips") == 0) {
        SKA_UnpackSwappedName(&pAsset->aSet[0], szSet);
        if (stricmp(szSet, "fwd_grip") == 0) {
            pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_DRIVER];
        } else {
            pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_3];
        }
    } else {
        pSkin = gpCrAPState->pShown->pChar->pSkin;
    }
    nSet = SkinPart_FindSet(pSkin, pAsset->aSet[0]);
    nVariant = SkinPart_FindSetVariant(pSkin, nSet, pAsset->aSetVariant[0]);
    if (nSet >= 0 && nVariant >= 0) {
        nOption = SkinPart_FindSetOption(pSkin, nSet, nVariant, pAsset->aSetOption[0]);
        if (nOption >= 0) {
            // the option's recoloring matrix is three RGB colors, 0..1 each
            pOption = SkinPart_GetSetOptionRecolor(pSkin, nSet, nVariant, nOption);
            if (pOption == NULL) {
                pColor[0] = pAsset->aColor[n][0];
                pColor[1] = pAsset->aColor[n][1];
                pColor[2] = pAsset->aColor[n][2];
                pColor[3] = pAsset->aColor[n][3];
                return;
            }
            if (pAsset->aColorKind[n] == 0) {
                pColor[0] = 255.0f * pOption[2][0];
                pColor[1] = 255.0f * pOption[2][1];
                pColor[2] = 255.0f * pOption[2][2];
                pColor[3] = 0xFF;
                return;
            }
            if (pAsset->aColorKind[n] == 1) {
                pColor[0] = 255.0f * pOption[1][0];
                pColor[1] = 255.0f * pOption[1][1];
                pColor[2] = 255.0f * pOption[1][2];
                pColor[3] = 0xFF;
                return;
            }
            pColor[0] = 255.0f * pOption[0][0];
            pColor[1] = 255.0f * pOption[0][1];
            pColor[2] = 255.0f * pOption[0][2];
            pColor[3] = 0xFF;
            return;
        }
        pColor[0] = pAsset->aColor[n][0];
        pColor[1] = pAsset->aColor[n][1];
        pColor[2] = pAsset->aColor[n][2];
        pColor[3] = pAsset->aColor[n][3];
        return;
    }
    pColor[0] = pAsset->aColor[n][0];
    pColor[1] = pAsset->aColor[n][1];
    pColor[2] = pAsset->aColor[n][2];
    pColor[3] = pAsset->aColor[n][3];
}

// Copy the name of a part's choice i's first variant (its animation name, for part 13) into pName.
void FE_CrAP_GetPartVariantName(s16 nPart, int b, int i, char* pName) {
    FE_CrAP_GetAssetVariantName(FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(nPart, b, i),
                                pName);
}

// Copy the name of the asset's first variant id. The ids are byte-swapped for the lookup and swapped
// back after.
static void FE_CrAP_GetAssetVariantName(CrAPAsset* pAsset, char* pName) {
    u64 nId;
    u8* pSrc;

    pSrc = (u8*)pAsset->aVariant;
    BYTESWAP_SWAPDATA(&pSrc, (u8*)pAsset->aVariant, sizeof(pAsset->aVariant), sizeof(u64));
    nId = pAsset->aVariant[0];
    SKA_UnpackName(&nId, pName);
    pSrc = (u8*)pAsset->aVariant;
    BYTESWAP_SWAPDATA(&pSrc, (u8*)pAsset->aVariant, sizeof(pAsset->aVariant), sizeof(u64));
}

// The number of assets in the database (nAssets): asset numbers run from 0 to one less.
s32 FE_CrAP_GetNumEntriesInCrAPDB(void) {
    return gpCrAPDB->nAssets;
}

// An asset's level (nLevel, as FE_CrAP_GetPartLevel); fe_craputils makes the assets of level 0
// available from the start.
s32 FE_CrAP_GetPartLevelFromAssetIndex(int nAsset) {
    CrAPAsset* pAsset = &gpCrAPDB->pAssets[nAsset];
    if (pAsset == NULL) {
        return -1;
    }
    return pAsset->nLevel;
}

// The database is allocated (FE_CrAP_InitModule has run); its assets may still be on their way.
u8 FE_CrAP_IsCrAPDBLoaded(void) {
    return gpCrAPDB != NULL;
}

// How many different choices fit a part's entry b: assets of the same category and the same first
// colour count once.
int FE_CrAP_GetNumberUniqueGeometries(s16 nPart, int b) {
    int nCount = 0;
    int i;
    int j;
    int nWanted;
    u8 bEarlier;

    nWanted = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(nPart, b);
    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (nPart == gpCrAPDB->pAssets[i].nPart
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].nGender) &&
            FE_IsMatchingSubCategory(nPart, gpCrAPDB->pAssets[i].nCategory, nWanted)) {
            bEarlier = 0;
            for (j = i - 1; j >= 0; j--) {
                if (nPart == gpCrAPDB->pAssets[j].nPart
                    && FE_IsValidCurrentGender(gpCrAPDB->pAssets[j].nGender) &&
                    gpCrAPDB->pAssets[j].nCategory == gpCrAPDB->pAssets[i].nCategory &&
                    gpCrAPDB->pAssets[j].aColor[0][0] == gpCrAPDB->pAssets[i].aColor[0][0] &&
                    gpCrAPDB->pAssets[j].aColor[0][1] == gpCrAPDB->pAssets[i].aColor[0][1] &&
                    gpCrAPDB->pAssets[j].aColor[0][2] == gpCrAPDB->pAssets[i].aColor[0][2] &&
                    gpCrAPDB->pAssets[j].aColor[0][3] == gpCrAPDB->pAssets[i].aColor[0][3]) {
                    bEarlier = 1;
                    break;
                }
            }
            if (!bEarlier) {
                nCount++;
            }
        }
    }
    return nCount;
}

// Swap every asset from the disc's byte order.
static void CrAPAssetsByteSwap(void) {
    u8* pSrc;
    u8* pDst;
    u32 i;

    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        pSrc = (u8*)&gpCrAPDB->pAssets[i];
        pDst = (u8*)&gpCrAPDB->pAssets[i];
        ByteSwap_Records((void**)&pSrc, (void**)&pDst, gCrAPAssetSwapFields, 20, 1);
        pSrc = (u8*)&gpCrAPDB->pAssets[i].nUnlockText;
        pDst = (u8*)&gpCrAPDB->pAssets[i].nUnlockText;
        BYTESWAP_SWAPDATA(&pSrc, pDst, sizeof(s16), sizeof(s16));
        pSrc = (u8*)&gpCrAPDB->pAssets[i].animNameSymbolNdx;
        pDst = (u8*)&gpCrAPDB->pAssets[i].animNameSymbolNdx;
        BYTESWAP_SWAPDATA(&pSrc, pDst, sizeof(s16), sizeof(s16));
        pSrc = (u8*)&gpCrAPDB->pAssets[i].cameraNameSymbolNdx;
        pDst = (u8*)&gpCrAPDB->pAssets[i].cameraNameSymbolNdx;
        BYTESWAP_SWAPDATA(&pSrc, pDst, sizeof(s16), sizeof(s16));
        pSrc = (u8*)&gpCrAPDB->pAssets[i].animGroupID;
        pDst = (u8*)&gpCrAPDB->pAssets[i].animGroupID;
        BYTESWAP_SWAPDATA(&pSrc, pDst, sizeof(s16), sizeof(s16));
    }
}

// Run when the 'CR_S' names have loaded, as FE_CrAP_PostAssetsLoad is for the assets; empty in this
// build.
static void FE_CrAP_PostStringsLoad(void) {
}

// After putting on a part 9 or part 1 asset, switch the body skin's set "wire" (part 9) or "hands"
// (part 1) to its "nowire" variant.
static void FE_CheckSpecialCaseConnections(CrAPAsset* pAsset) {
    s16 nPart = pAsset->nPart;
    s32 nSet;
    Skin* pSkin;
    s32 nVariant;

    if (gpCrAPState->pShown->pChar != NULL) {
        pSkin = gpCrAPState->pShown->pChar->pSkin;
        if (nPart == 9) {
            nSet = SkinPart_FindSetByName(pSkin, "wire");
            nVariant = SkinPart_FindSetVariantByName(pSkin, nSet, "nowire");
            if (nSet >= 0 && nVariant >= 0) {
                SkinPart_ChooseBodySet(gpCrAPState->pShown->pChar, nSet, nVariant, 0);
            }
        } else if (nPart == 1) {
            nSet = SkinPart_FindSetByName(pSkin, "hands");
            nVariant = SkinPart_FindSetVariantByName(pSkin, nSet, "nowire");
            if (nSet >= 0 && nVariant >= 0) {
                SkinPart_ChooseBodySet(gpCrAPState->pShown->pChar, nSet, nVariant, 0);
            }
        }
    }
}

// Where an asset sits in the menus: its part, the part's list entry for its category, and its place
// among that entry's offered assets.
void FE_CrAP_GetCategorySubcategoryAndEntryNumFromAssetID(int nAsset, s16* pnPart, s32* pnEntry,
                                                          s32* pnPlace) {
    int i;
    int nCount = 0;
    int nFirst;

    nFirst = FE_CrAP_GetFirstCategoryAssetID(gpCrAPDB->pAssets[nAsset].nPart);
    *pnPart = gpCrAPDB->pAssets[nAsset].nPart;
    *pnEntry = FE_CrAP_GetSubCategoryIndexForCategoryAndSubcategoryID(*pnPart,
                                                                      gpCrAPDB->pAssets[nAsset].nCategory);
    for (i = nFirst; i < nAsset; i++) {
        if (*pnPart == gpCrAPDB->pAssets[i].nPart
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].nGender)) {
            if (FE_IsMatchingSubCategory(*pnPart, gpCrAPDB->pAssets[i].nCategory,
                            gpCrAPDB->pAssets[nAsset].nCategory)) {
                nCount++;
            }
        }
    }
    *pnPlace = nCount;
}

// How many offered assets of the part that fit its entry n come before the asset in the part's
// list: the asset's place in that list.
void FE_CrAP_GetEntryNumFromAssetIDCategorySubcategory(int nAsset, s16 nPart, int n, s32* pnPlace) {
    int i;
    int nCount = 0;
    int nFirst;
    int nWanted;

    nFirst = FE_CrAP_GetFirstCategoryAssetID(gpCrAPDB->pAssets[nAsset].nPart);
    nWanted = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(nPart, n);

    for (i = nFirst; i < nAsset; i++) {
        if (nPart == gpCrAPDB->pAssets[i].nPart
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].nGender) &&
            FE_IsMatchingSubCategory(nPart, gpCrAPDB->pAssets[i].nCategory, nWanted)) {
            nCount++;
        }
    }
    *pnPlace = nCount;
}

// An asset of gender n is offered for the golfer being created: n is the current gender
// (FE_CrAP_SetCurrentGender) or 2, either.
u8 FE_IsValidCurrentGender(s8 n) {
    if (n == gpCrAPDB->nGender || n == 2) {
        return 1;
    }
    return 0;
}

// An asset of category nCategory fits the category a part's list shows (nWanted); a part with an
// "All ..." entry shows every category for -1.
static u8 FE_IsMatchingSubCategory(s16 nPart, int nCategory, int nWanted) {
    if (gCrAPAllEntryNames[nPart][0] != '\0') {
        return nWanted == -1 || nCategory == nWanted;
    }
    return nCategory == nWanted;
}

// The asset in the first of the profile's slots whose asset is of the part (-1: none).
int FE_CrAP_GetFirstEquippedIndexForCategory(s16 nPart) {
    s16 i;
    int nAsset;

    FE_GetCurrentProfile();
    for (i = 0; i < CRAP_NUM_ITEM_SLOTS; i++) {
        nAsset = FE_CrAP_GetEquippedAsset(i);
        if (nAsset >= 0 && nPart == gpCrAPDB->pAssets[nAsset].nPart) {
            return nAsset;
        }
    }
    return -1;
}

// The asset in the first of the profile's slots whose asset is of the part and fits the part's
// entry n (-1: none).
int FE_CrAP_GetFirstEquippedIndexForCategoryAndSubcategory(s16 nPart, int n) {
    s16 i;
    int nAsset;
    int nWanted;
    CrAPAsset* pAsset;

    FE_GetCurrentProfile();
    nWanted = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(nPart, n);
    for (i = 0; i < CRAP_NUM_ITEM_SLOTS; i++) {
        nAsset = FE_CrAP_GetEquippedAsset(i);
        if (nAsset >= 0) {
            pAsset = &gpCrAPDB->pAssets[nAsset];
            if (nPart == pAsset->nPart && FE_IsMatchingSubCategory(nPart, pAsset->nCategory, nWanted)) {
                return nAsset;
            }
        }
    }
    return -1;
}

// A part's choice i is the asset in its slot of the profile.
u8 FE_CrAP_IsItemEquipped(s16 nPart, int b, int i) {
    int nWanted;
    int nAsset;
    int n;
    int nFirst;

    FE_GetCurrentProfile();
    nFirst = FE_CrAP_GetFirstCategoryAssetID(nPart);
    nWanted = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(nPart, b);
    n = -1;
    for (nAsset = nFirst; nAsset < gpCrAPDB->nAssets; nAsset++) {
        if (nPart == gpCrAPDB->pAssets[nAsset].nPart &&
            FE_IsMatchingSubCategory(nPart, gpCrAPDB->pAssets[nAsset].nCategory, nWanted) &&
            FE_IsValidCurrentGender(gpCrAPDB->pAssets[nAsset].nGender)) {
            n++;
            if (n == i) {
                return FE_CrAP_IsAssetEquipped(FE_CrAP_GetAssetFromAssetIndex(nAsset));
            }
        }
    }
    return 0;
}

// Copy the colour name at offset nOffset of the 'CR_S' names into pDst ("NONE" gives ""). 0 when
// the names are not loaded, pDst is NULL or nOffset is -1.
u8 FE_CrAP_GetColorNameFromID(int nOffset, char* pDst) {
    char* pStrings = gpCrAPDB->pStrings;
    if (pStrings == NULL) {
        return 0;
    }
    if (pDst == NULL) {
        return 0;
    }
    if (nOffset == -1) {
        return 0;
    }
    strcpy(pDst, pStrings + nOffset);
    if (stricmp(pDst, "NONE") == 0) {
        *pDst = '\0';
    }
    return 1;
}

// The string at offset nCategory of the 'CR_S' names (any of the names the assets use: categories,
// colours, animations, camera shots, unlock texts); NULL when they are not loaded or the offset is
// -1.
char* FE_CrAP_GetStringFromTable(int nCategory) {
    if (gpCrAPDB->pStrings == NULL) {
        return NULL;
    }
    if (nCategory == -1) {
        return NULL;
    }
    return gpCrAPDB->pStrings + nCategory;
}

// Copy how choice i under entry b of a part's list is unlocked into pDst: "Game Boy Advance Link
// Required" for lock kind 2, otherwise its unlock text from 'CR_S' (nUnlockText; pDst is left as it
// is when it has none). 0 when the names are not loaded, pDst is NULL or there is no such choice.
u8 FE_CrAP_GetUnlockMessageFrom(s16 nPart, int b, int i, char* pDst) {
    int nAsset;
    int nWanted = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(nPart, b);
    int n;
    CrAPAsset* pAsset;

    if (gpCrAPDB->pStrings == NULL) {
        return 0;
    }
    if (pDst == NULL) {
        return 0;
    }
    n = 0;
    for (nAsset = 0; nAsset < gpCrAPDB->nAssets; nAsset++) {
        if (nPart == gpCrAPDB->pAssets[nAsset].nPart &&
            FE_IsValidCurrentGender(gpCrAPDB->pAssets[nAsset].nGender) &&
            FE_IsMatchingSubCategory(nPart, gpCrAPDB->pAssets[nAsset].nCategory, nWanted)) {
            if (n == i) {
                CrAPDB* pDB = gpCrAPDB;
                pAsset = &pDB->pAssets[nAsset];
                if (pAsset->nLockKind == 2) {
                    strcpy(pDst, "Game Boy\xAE Advance Link Required");
                    return 1;
                }
                if (pAsset->nUnlockText != -1) {
                    strcpy(pDst, pDB->pStrings + pAsset->nUnlockText);
                }
                return 1;
            }
            n++;
        }
    }
    return 0;
}

// A club asset (a category FE_CrAP_GetClubSkinsForAsset knows): put it on all six club skins, not only
// the ones its category uses. 0 when it is not a club asset or the golfer has no club skins.
static u8 FE_CrAP_TryClubSwappingAsset(CrAPAsset* pAsset) {
    Skin* apSkins[CLUBCLASS_NUM];
    int nSkins;
    int i;

    if (gpCrAPState->pShown == NULL || gpCrAPState->pShown->pChar == NULL ||
        gpCrAPState->pShown->pChar->pClubSet == NULL) {
        return 0;
    }
    nSkins = FE_CrAP_GetClubSkinsForAsset(pAsset, apSkins);
    if (nSkins <= 0) {
        return 0;
    }
    for (i = 0; i < nSkins; i++) {
        // i is the outer loop's too, so this runs once whatever nSkins is
        for (i = 0; i < CLUBCLASS_NUM; i++) {
            FE_CrAP_ApplyAssetParts(pAsset, gpCrAPState->pShown->pChar->pClubSet->apSkins[i]);
            FE_CrAP_ApplyAssetSetsToClubSkin(pAsset, gpCrAPState->pShown->pChar->pClubSet->apSkins[i]);
        }
    }
    return 1;
}

// Put the club skins an asset's category goes on into apSkins; how many (0: not a club category, or
// no menu golfer with club skins). Of the six skins (0 drivers, 1 fairway woods, 2 putters, 3 and 4
// irons, 5 wedges), shafts and grips go on all six.
static int FE_CrAP_GetClubSkinsForAsset(CrAPAsset* pAsset, Skin** apSkins) {
    char* szCategory = FE_CrAP_GetStringFromTable(pAsset->nCategory);

    if (gpCrAPState->pShown == NULL || gpCrAPState->pShown->pChar == NULL ||
        gpCrAPState->pShown->pChar->pClubSet == NULL || apSkins == NULL) {
        return 0;
    }
    if (stricmp(szCategory, "shafts") == 0 || stricmp(szCategory, "grips") == 0) {
        apSkins[0] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_DRIVER];
        apSkins[1] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_FAIRWAY_WOOD];
        apSkins[2] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_PUTTER];
        apSkins[3] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_3];
        apSkins[4] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_7];
        apSkins[5] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_WEDGE];
        return CLUBCLASS_NUM;
    }
    if (stricmp(szCategory, "drivers") == 0) {
        apSkins[0] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_DRIVER];
        return 1;
    }
    if (stricmp(szCategory, "Fairway Woods") == 0) {
        apSkins[0] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_FAIRWAY_WOOD];
        return 1;
    }
    if (stricmp(szCategory, "Iron Sets") == 0) {
        apSkins[0] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_3];
        apSkins[1] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_7];
        return 2;
    }
    if (stricmp(szCategory, "Wedge Sets") == 0) {
        apSkins[0] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_WEDGE];
        return 1;
    }
    if (stricmp(szCategory, "Putters") == 0) {
        apSkins[0] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_PUTTER];
        return 1;
    }
    return 0;
}

// A part 12 asset of the category "balls": pass its ball's name (its first set variant) to
// FE_QueueBallChange and store the ball's index (DynObj_GetGolfBallLogoIndex) in the profile's
// nGolferBallLogo; 1 when done. 0 for any other asset, or when there is no menu golfer with club skins.
static u8 FE_CrAP_TryBallSwappingAsset(CrAPAsset* pAsset) {
    char szName[16];
    char* szCategory;
    s8 nBall;

    if (pAsset->nPart != 12) {
        return 0;
    }
    szCategory = FE_CrAP_GetStringFromTable(pAsset->nCategory);
    if (gpCrAPState->pShown == NULL || gpCrAPState->pShown->pChar == NULL ||
        gpCrAPState->pShown->pChar->pClubSet == NULL) {
        return 0;
    }
    if (stricmp(szCategory, "balls") == 0) {
        SKA_UnpackSwappedName(&pAsset->aSetVariant[0], szName);
        FE_QueueBallChange(szName);
        nBall = DynObj_GetGolfBallLogoIndex(szName);
        FE_GetCurrentProfile()->nGolferBallLogo = nBall;
        return 1;
    }
    return 0;
}

// Put the asset on a skin: each of its parts the skin has gets the asset's variant.
static void FE_CrAP_ApplyAssetParts(CrAPAsset* pAsset, Skin* pSkin) {
    int i;
    s32 nPart;
    s32 nVariant;

    for (i = 0; i < 4; i++) {
        nPart = SkinPart_FindPart(pSkin, pAsset->aPart[i]);
        nVariant = SkinPart_FindPartVariant(pSkin, nPart, pAsset->aVariant[i]);
        if (nPart >= 0 && nVariant >= 0) {
            SkinPart_ChoosePartVariant(pSkin, nPart, nVariant);
        }
    }
}

// Put the asset's sets on a skin: each of its four sets the skin has gets the asset's variant and
// option; SkinPart_DropSetVariantTextures gets them too when SkinPart_GetChangeAllCopies is set.
static void FE_CrAP_ApplyAssetSets(CrAPAsset* pAsset, Skin* pSkin) {
    s32 nSet;
    s32 nVariant;
    s32 nOption;
    int i;

    for (i = 0; i < 4; i++) {
        nSet =SkinPart_FindSet(pSkin, pAsset->aSet[i]);
        nVariant = SkinPart_FindSetVariant(pSkin, nSet, pAsset->aSetVariant[i]);
        if (nSet >= 0 && nVariant >= 0) {
            nOption = SkinPart_FindSetOption(pSkin, nSet, nVariant, pAsset->aSetOption[i]);
            SkinPart_ChooseSet(pSkin, nSet, nVariant, nOption);
            if (SkinPart_GetChangeAllCopies() && nOption >= 0) {
                SkinPart_DropSetVariantTextures(pSkin, nSet, nVariant, nOption,
                            gpCrAPState->pShown->pChar->apDynTex[gpCrAPState->pShown->pChar->nCurDynTex]);
            }
        }
    }
}

// FE_CrAP_ApplyAssetSets for a club skin: a set that has a "DefaultL" variant gets that one instead
// when the profile's choices.bLeftHanded is 1.
static void FE_CrAP_ApplyAssetSetsToClubSkin(CrAPAsset* pAsset, Skin* pSkin) {
    s32 nSet;
    s32 nVariant;
    s32 nDefaultL;
    s32 nOption;
    int i;

    for (i = 0; i < 4; i++) {
        nSet = SkinPart_FindSet(pSkin, pAsset->aSet[i]);
        nVariant = SkinPart_FindSetVariant(pSkin, nSet, pAsset->aSetVariant[i]);
        nDefaultL = SkinPart_FindSetVariantByName(pSkin, nSet, "DefaultL");
        if (nDefaultL >= 0 && FE_GetCurrentProfile()->choices.bLeftHanded == 1) {
            nVariant = nDefaultL;
        }
        if (nSet >= 0 && nVariant >= 0) {
            nOption = SkinPart_FindSetOption(pSkin, nSet, nVariant, pAsset->aSetOption[i]);
            SkinPart_ChooseSet(pSkin, nSet, nVariant, nOption);
            if (SkinPart_GetChangeAllCopies() && nOption >= 0) {
                SkinPart_DropSetVariantTextures(pSkin, nSet, nVariant, nOption,
                            gpCrAPState->pShown->pChar->apDynTex[gpCrAPState->pShown->pChar->nCurDynTex]);
            }
        }
    }
}

// Take the asset's parts off a skin: each goes back to variant 0.
static void FE_CrAP_RemoveAssetParts(CrAPAsset* pAsset, Skin* pSkin) {
    int i;
    s32 nPart;

    if (pAsset != NULL) {
        for (i = 0; i < 4; i++) {
            nPart = SkinPart_FindPart(pSkin, pAsset->aPart[i]);
            if (nPart >= 0) {
                SkinPart_ChoosePartVariant(pSkin, nPart, 0);
            }
        }
    }
}

// Take the asset's sets off a skin: each goes back to its "Defaults" variant (or variant 0 when it
// has none). Nothing for a NULL asset.
static void FE_CrAP_RemoveAssetSets(CrAPAsset* pAsset, Skin* pSkin) {
    int i;
    int nSet;
    s32 nVariant;

    if (pAsset != NULL) {
        for (i = 0; i < 4; i++) {
            nSet = SkinPart_FindSet(pSkin, pAsset->aSet[i]);
            if (nSet >= 0) {
                nVariant = SkinPart_FindSetVariantByName(pSkin, nSet, "Defaults");
                if (nVariant < 0) {
                    nVariant = 0;
                }
                SkinPart_ChooseSet(pSkin, nSet, nVariant, 0);
            }
        }
    }
}

// How many of the assets in the profile's 53 slots carry sponsor n's brand (sponsorID;
// gCrAPSponsorNames names the brands).
int FE_CrAP_GetNumEquippedItemsWithSponsor(s16 n) {
    s16 i;
    int nAsset;
    int nCount = 0;

    FE_GetCurrentProfile();
    for (i = 0; i < CRAP_NUM_ITEM_SLOTS; i++) {
        nAsset = FE_CrAP_GetEquippedAsset(i);
        if (nAsset >= 0 && n == gpCrAPDB->pAssets[nAsset].sponsorID) {
            nCount++;
        }
    }
    return nCount;
}

// How many assets offered for the current gender unlock with lock kind nKind and number nLock:
// EASportsBio.c asks how many an EA Sports Bio level unlocks.
s32 FE_CrAP_GetNumItemsWithLockModeAndLockVal(s32 nKind, s32 nLock) {
    int i;
    int nCount = 0;

    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (nKind == gpCrAPDB->pAssets[i].nLockKind && nLock == gpCrAPDB->pAssets[i].nLock &&
            FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].nGender)) {
            nCount++;
        }
    }
    return nCount;
}

// Copy the names of the first three assets offered for the current gender with lock kind nKind and
// number nLock into szFirst, szSecond, szThird; how many there are, up to 3. FE_CalendarPopups.c lists an
// event's rewards (kind 17) this way.
s32 FE_CrAP_GetFirstThreeItemsWithLockModeAndVal(s32 nKind, s32 nLock, char* szFirst, char* szSecond, char* szThird) {
    int i;
    int nCount = 0;

    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (nKind == gpCrAPDB->pAssets[i].nLockKind && nLock == gpCrAPDB->pAssets[i].nLock &&
            FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].nGender)) {
            nCount++;
            switch (nCount) {
            case 1:
                strcpy(szFirst, gpCrAPDB->pAssets[i].szName);
                break;
            case 2:
                strcpy(szSecond, gpCrAPDB->pAssets[i].szName);
                break;
            case 3:
                strcpy(szThird, gpCrAPDB->pAssets[i].szName);
                return nCount;
            }
        }
    }
    return nCount;
}

// The lowest lock number above nAfter among the assets of lock kind nKind, whatever their gender
// (-1: none): EASportsBio.c's next bio level that unlocks something.
s32 FE_CrAP_GetNextUnlockVal(s32 nKind, s32 nAfter) {
    int i;
    int nBest = 999999999;

    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (nKind == gpCrAPDB->pAssets[i].nLockKind) {
            if (gpCrAPDB->pAssets[i].nLock > nAfter && gpCrAPDB->pAssets[i].nLock < nBest) {
                nBest = gpCrAPDB->pAssets[i].nLock;
            }
        }
    }
    if (nBest == 999999999) {
        return -1;
    }
    return nBest;
}

// Fill the sponsorship records (gpCrAPSponsorshipItems, their count in gNumCrAPSponsorshipItems): for
// each of the profile's 11 sponsorship slots (aSponsor) that is signed, one record per worn asset of
// its sponsor, holding the sponsor, GameModeDriverPGATour_GetSponsorshipBonusCash of the slot and the
// asset's name. Returns how many records there are.
s32 FE_CrAP_CollectSponsorshipItems(void) {
    s32 aAssets[64];
    s16 nSlot;
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32* pBase = aAssets;
    int nAsset;
    int i;
    int j;
    int nAssets = 0;

    for (nSlot = 0; nSlot < CRAP_NUM_ITEM_SLOTS; nSlot++) {
        nAsset = FE_CrAP_GetEquippedAsset(nSlot);
        if (nAsset >= 0 && nAssets < 64) {
            pBase[nAssets] = nAsset;
            nAssets++;
        }
    }
    gNumCrAPSponsorshipItems = 0;
    for (i = 0; i < PGA_NUM_SPONSORSHIPS; i++) {
        if (pProfile->aSponsor[i].bSigned) {
            for (j = 0; j < nAssets; j++) {
                if (pProfile->aSponsor[i].nSponsor == gpCrAPDB->pAssets[pBase[j]].sponsorID) {
                    gpCrAPSponsorshipItems[gNumCrAPSponsorshipItems].nSponsor
                            = pProfile->aSponsor[i].nSponsor;
                    gpCrAPSponsorshipItems[gNumCrAPSponsorshipItems].nBonusCash
                            = GameModeDriverPGATour_GetSponsorshipBonusCash(i);
                    strcpy(gpCrAPSponsorshipItems[gNumCrAPSponsorshipItems].szItemName,
                           gpCrAPDB->pAssets[pBase[j]].szName);
                    gNumCrAPSponsorshipItems++;
                }
            }
        }
    }
    return gNumCrAPSponsorshipItems;
}

// Copy sponsorship record n (FE_CrAP_CollectSponsorshipItems): its sponsor, its bonus and the
// asset's name.
void FE_CrAP_GetSponsorshipItemInfo(int n, s16* pN0, s32* pN4, char* pDst) {
    *pN0 = gpCrAPSponsorshipItems[n].nSponsor;
    *pN4 = gpCrAPSponsorshipItems[n].nBonusCash;
    strcpy(pDst, gpCrAPSponsorshipItems[n].szItemName);
}

// Copy sponsor n's brand name ("adidas", "Callaway Golf"...) into pDst.
void FE_CrAP_GetSponsorName(s16 n, char* pDst) {
    strcpy(pDst, gCrAPSponsorNames[n]);
}

// Count a part's assets offered for the current gender: the locked ones (FE_CrAP_IsItemLocked), the owned
// ones (aAssetOwned), those with their aAssetNew bit set and all of them.
void FE_CrAP_GetCategoryInfo(s16 nPart, s32* pLocked, s32* pOwned, s32* pNew, s32* pAll) {
    int i;
    SaveProfile* pProfile = FE_GetCurrentProfile();

    *pLocked = 0;
    *pOwned = 0;
    *pNew = 0;
    *pAll = 0;
    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (nPart == gpCrAPDB->pAssets[i].nPart
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].nGender)) {
            if (BitArray_TestBit(pProfile->aAssetOwned, i)) {
                *pOwned += 1;
            }
            if (BitArray_TestBit(pProfile->aAssetNew, i)) {
                *pNew += 1;
            }
            if (FE_CrAP_IsItemLocked(i, pProfile)) {
                *pLocked += 1;
            }
            *pAll += 1;
        }
    }
}

// Take the asset in the profile's slot nSlot off the golfer being edited.
void FE_CrAP_UnequipSlot(s16 nSlot) {
    int nAsset;

    if (gpCrAPState->pShown == NULL || gpCrAPState->pShown->pChar == NULL) {
        return;
    }
    nAsset = FE_CrAP_GetEquippedAsset(nSlot);
    if (nAsset >= 0) {
        FE_CrAP_TurnOffAsset(FE_CrAP_GetAssetFromAssetIndex(nAsset));
    }
}

// The part an asset is a choice for.
s16 FE_CrAP_GetCategoryFromAssetID(int nAsset) {
    return gpCrAPDB->pAssets[nAsset].nPart;
}

// An asset's level (its nLevel, as FE_CrAP_GetPartLevelFromAssetIndex returns it); level 0 assets
// are owned from the start. No range check on nAsset.
int FE_CrAP_GetLevelFromAssetID(int nAsset) {
    return gpCrAPDB->pAssets[nAsset].nLevel;
}

// Copy the name of an asset's category into pDst.
void FE_CrAP_GetSubcategoryNameFromAssetID(int nAsset, char* pDst) {
    strcpy(pDst, gpCrAPDB->pStrings + gpCrAPDB->pAssets[nAsset].nCategory);
}

// Copy an asset's name into pDst.
void FE_CrAP_GetAssetNameFromAssetID(int nAsset, char* pDst) {
    strcpy(pDst, gpCrAPDB->pAssets[nAsset].szName);
}

// Whether picking the equipped asset again takes it off (FE_CrAPMessages): yes for animations (part
// 13) and the assets of slots 2 and 4..14, no for the other slots.
u8 FE_CrAP_IsAssetRemovable(int nAsset) {
    s16 n2E = FE_CrAP_GetAssetFromAssetIndex(nAsset)->itemSlot;

    if (FE_CrAP_GetCategoryFromAssetID(nAsset) == 13) {
        return 1;
    }
    switch (n2E) {
    case 2:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
        return 1;
    }
    return 0;
}

// Send message nMsg with the value nA to the front end's handler (gpFrontEnd), when there is a
// front end. The EA Sports Bio screens (EASportsBio.c) use this file's FE_SendHint senders; a
// string value goes as a MsgString (FE_SetHintString).
void FE_SendHintInt(int nMsg, s32 nA) {
    MsgArg arg;

    if (gpFrontEnd != NULL) {
        arg.i = nA;
        UISProcessHint(gpFrontEnd->pHandler, nMsg, 1, (s32*)&arg);
    }
}

// Send message nMsg with the value nA and the string szB to the front end's handler (gpFrontEnd),
// when there is a front end.
void FE_SendHintIntString(int nMsg, s32 nA, char* szB) {
    MsgString str;
    MsgArg args[2];

    if (gpFrontEnd != NULL) {
        args[0].i = nA;
        args[1].p = &str;
        FE_SetHintString(&args[1], szB);
        UISProcessHint(gpFrontEnd->pHandler, nMsg, 2, (s32*)args);
    }
}

// Send message nMsg with the value nA, the string szB and the value nC to the front end's handler
// (gpFrontEnd), when there is a front end.
void FE_SendHintIntStringInt(int nMsg, s32 nA, char* szB, s32 nC) {
    MsgArg args[3];
    MsgString str;

    if (gpFrontEnd != NULL) {
        args[0].i = nA;
        args[1].p = &str;
        FE_SetHintString(&args[1], szB);
        args[2].i = nC;
        UISProcessHint(gpFrontEnd->pHandler, nMsg, 3, (s32*)args);
    }
}

// Point the string value pArg holds at sz.
static int FE_SetHintString(MsgArg* pArg, char* sz) {
    ((MsgString*)pArg->p)->pStr = sz;
    ((MsgString*)pArg->p)->nLen = strlen(sz);
    return 0;
}

// Send message nMsg with the string sz to the front end's handler (note the string comes first); -1
// when there is no front end, else 0.
int FE_SendHintString(char* sz, int nMsg) {
    MsgArg arg;
    MsgString str;

    if (gpFrontEnd == NULL) {
        return -1;
    }
    arg.p = &str;
    FE_SetHintString(&arg, sz);
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 1, (s32*)&arg);
    return 0;
}

// Send message nMsg with the six values nA..nF and the float fG to the front end's handler
// (gpFrontEnd), when there is a front end.
void FE_SendHint7Args(int nMsg, s32 nA, s32 nB, s32 nC, s32 nD, s32 nE, s32 nF, f32 fG) {
    MsgArg args[7];

    if (gpFrontEnd != NULL) {
        args[0].i = nA;
        args[1].i = nB;
        args[2].i = nC;
        args[3].i = nD;
        args[4].i = nE;
        args[5].i = nF;
        args[6].f = fG;
        UISProcessHint(gpFrontEnd->pHandler, nMsg, 7, (s32*)args);
    }
}

// Send message nMsg with the ten values nA..nJ to the front end's handler (gpFrontEnd), when
// there is a front end.
void FE_SendHint10Args(int nMsg, s32 nA, s32 nB, s32 nC, s32 nD, s32 nE, s32 nF, s32 nG, s32 nH, s32 nI,
                 s32 nJ) {
    MsgArg args[10];

    if (gpFrontEnd != NULL) {
        args[0].i = nA;
        args[1].i = nB;
        args[2].i = nC;
        args[3].i = nD;
        args[4].i = nE;
        args[5].i = nF;
        args[6].i = nG;
        args[7].i = nH;
        args[8].i = nI;
        args[9].i = nJ;
        UISProcessHint(gpFrontEnd->pHandler, nMsg, 10, (s32*)args);
    }
}
