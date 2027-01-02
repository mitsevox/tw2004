// FE_CrAPDB.c: the Create-A-Player database: every asset a created golfer can wear, carry or do, such as
// hair, shirts, clubs and putt reactions ('CR_A'), and their names ('CR_S'). The menus find an asset by its
// category, subcategory and place there; this file puts it on the golfer and in the save profile.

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
char gCrAPAllSubcategoryNames[CRAP_NUM_CATEGORIES][32] = {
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
char gCrAPLogoSetNames[CRAP_NUM_LOGO_PLACES][32] = {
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
FE_CrAP_EquippedSponsorshipItem* gpCrAPSponsorshipItems;
s32 gNumCrAPSponsorshipItems;
TStreamData* gpCrAPStringsObject;
TStreamData* gpCrAPAssetsObject;
FE_CrAP_DB_t* gpCrAPDB;

// This file's functions.
static void FE_CrAP_ResetLastCategoryTables(void);
static void FE_CrAP_TurnOffAsset(FE_CrAP_Asset_t* asset);
static void sTurnOnLogo(s16 category, int subCategoryIndex, int entryNum);
static void FE_CrAP_TurnOnAsset(FE_CrAP_Asset_t* asset);
static u8   FE_CrAP_IsFadeOutCategory(int category);
static int  FE_CrAP_GetAssetIndexFromAsset(FE_CrAP_Asset_t* asset);
static int  FE_CrAP_GetFirstCategoryAssetID(s16 category);
static void FE_CrAP_LoadAssetsFromStream(TStreamData* pObject);
static void FE_CrAP_LoadStringsFromStream(TStreamData* pObject);
static void FE_CrAP_PostAssetsLoad(void);
static void FE_CrAP_GetAssetVariantName(FE_CrAP_Asset_t* asset, char* pName);
static void CrAPAssetsByteSwap(void);
static void FE_CrAP_PostStringsLoad(void);
static void FE_CheckSpecialCaseConnections(FE_CrAP_Asset_t* asset);
static u8   FE_IsMatchingSubCategory(s16 category, int assetSubCategory, int matchSubCategory);
static u8   FE_CrAP_TryClubSwappingAsset(FE_CrAP_Asset_t* asset);
static int  FE_CrAP_GetClubSkinsForAsset(FE_CrAP_Asset_t* asset, Skin** apSkins);
static u8   FE_CrAP_TryBallSwappingAsset(FE_CrAP_Asset_t* asset);
static void FE_CrAP_ApplyAssetParts(FE_CrAP_Asset_t* asset, Skin* pSkin);
static void FE_CrAP_ApplyAssetSets(FE_CrAP_Asset_t* asset, Skin* pSkin);
static void FE_CrAP_ApplyAssetSetsToClubSkin(FE_CrAP_Asset_t* asset, Skin* pSkin);
static void FE_CrAP_RemoveAssetParts(FE_CrAP_Asset_t* asset, Skin* pSkin);
static void FE_CrAP_RemoveAssetSets(FE_CrAP_Asset_t* asset, Skin* pSkin);
static int  FE_SetHintString(MsgArg* pArg, char* sz);

// Allocates the database, empty until its stream objects load, and its tables.
void FE_CrAP_InitModule(void) {
    gpCrAPDB = Circular_MemAllocFunc(sizeof(FE_CrAP_DB_t), MEMTYPE_LOW, 0, "FE_CrAPDB.c", 211);
    gpCrAPDB->pAssets = NULL;
    gpCrAPDB->pStrings = NULL;
    gpCrAPDB->nAssets = 0;
    gpCrAPDB->uStringsSize = 0;
    gpCrAPDB->nGender = 0;
    gpCrAPDB->bTriggerAnims = 1;
    gpCrAPUnreadSubcategoryCounts = Circular_MemAllocFunc(CRAP_NUM_CATEGORIES * sizeof(s32), MEMTYPE_LOW, 0,
                                                          "FE_CrAPDB.c", 219);
    gpCrAPUnreadEntryCounts
            = Circular_MemAllocFunc(CRAP_NUM_CATEGORIES * CRAP_MAX_SUBCATEGORIES * sizeof(s32),
                                    MEMTYPE_LOW, 0, "FE_CrAPDB.c", 220);
    gpCrAPUnreadSubcategories
            = Circular_MemAllocFunc(CRAP_NUM_CATEGORIES * CRAP_MAX_SUBCATEGORIES * sizeof(s32),
                                    MEMTYPE_LOW, 0, "FE_CrAPDB.c", 221);
    gpCrAPFirstAssets = Circular_MemAllocFunc(CRAP_NUM_CATEGORIES * sizeof(s32), MEMTYPE_LOW, 0,
                                              "FE_CrAPDB.c", 222);
    gpCrAPSponsorshipItems
            = Circular_MemAllocFunc(CRAP_MAX_SPONSORSHIP_ITEMS * sizeof(FE_CrAP_EquippedSponsorshipItem),
                                    MEMTYPE_LOW, 0, "FE_CrAPDB.c", 224);
    gNumCrAPSponsorshipItems = 0;
    FE_CrAP_ResetLastCategoryTables();
    gpCrAPAssetsObject = NULL;
    gpCrAPStringsObject = NULL;
}

// Forgets the counts and subcategories last worked out: every entry of the three gpCrAPUnread tables that
// they can be in goes to -1.
static void FE_CrAP_ResetLastCategoryTables(void) {
    int i;
    s32 j;

    for (i = 0; i < CRAP_NUM_CATEGORIES; i++) {
        gpCrAPUnreadSubcategoryCounts[i] = -1;
        // the row, CRAP_NUM_CATEGORIES long, and some of the rows after it
        for (j = 0; j < CRAP_MAX_SUBCATEGORIES; j++) {
            gpCrAPUnreadEntryCounts[i * CRAP_NUM_CATEGORIES + j] = -1;
            gpCrAPUnreadSubcategories[i * CRAP_NUM_CATEGORIES + j] = -1;
        }
    }
}

// Frees the database, its stream objects and its tables.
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

// The asset an asset stands for: the one its gameModeLock_Value names when it is locked as
// CRAP_LOCK_LINKED, otherwise itself. That asset is the one put on, and its attributes count.
static int sGetLinkedAssetID(int assetID) {
    FE_CrAP_Asset_t* asset = &gpCrAPDB->pAssets[assetID];

    if (asset->gameModeLock_Id == CRAP_LOCK_LINKED) {
        return asset->gameModeLock_Value;
    }
    return assetID;
}

// sGetLinkedAssetID for an asset's record.
static FE_CrAP_Asset_t* sGetLinkedAsset(FE_CrAP_Asset_t* asset) {
    return FE_CrAP_GetAssetFromAssetIndex(sGetLinkedAssetID(FE_CrAP_GetAssetIndexFromAsset(asset)));
}

// Lets an asset's animation start on the menu golfer and the screen switch between him, his clubs and the
// ball (1), or not (0), as when many assets go on at once.
void FE_CrAP_SetTriggerAnims(u8 val) {
    gpCrAPDB->bTriggerAnims = val;
}

u8 FE_CrAP_GetTriggerAnims(void) {
    return gpCrAPDB->bTriggerAnims;
}

// Sets the gender of the golfer being created: only the assets that suit it are offered
// (FE_IsValidCurrentGender).
void FE_CrAP_SetCurrentGender(s8 gender) {
    gpCrAPDB->nGender = gender;
    FE_CrAP_ResetLastCategoryTables();
}

s8 FE_CrAP_GetCurrentGender(void) {
    return gpCrAPDB->nGender;
}

// The gender an asset is for, or CRAP_GENDER_EITHER.
s8 FE_CrAP_GetAssetGender(int assetID) {
    return gpCrAPDB->pAssets[assetID].gender;
}

// Empties the asset's slot of the profile, whatever it holds.
static void FE_CrAP_ClearEquippedAsset(FE_CrAP_Asset_t* asset) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s16 itemSlot = asset->itemSlot;

    if (itemSlot >= 0 && itemSlot < CRAP_NUM_ITEM_SLOTS) {
        pProfile->aEquippedAssets[itemSlot] = -1;
    }
}

// Puts the asset in its slot of the profile.
static void FE_CrAP_EquipAsset(FE_CrAP_Asset_t* asset) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s16 itemSlot = asset->itemSlot;

    if (itemSlot >= 0 && itemSlot < CRAP_NUM_ITEM_SLOTS) {
        pProfile->aEquippedAssets[itemSlot] = FE_CrAP_GetAssetIndexFromAsset(asset);
    }
}

// Whether the asset, or the one it stands for, is in its slot of the profile.
u8 FE_CrAP_IsAssetEquipped(FE_CrAP_Asset_t* asset) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    FE_CrAP_Asset_t* pLinkedAsset = sGetLinkedAsset(asset);
    s16 itemSlot = pLinkedAsset->itemSlot;

    if (itemSlot >= 0 && itemSlot < CRAP_NUM_ITEM_SLOTS) {
        return pProfile->aEquippedAssets[itemSlot] == FE_CrAP_GetAssetIndexFromAsset(pLinkedAsset);
    }
    return 0;
}

// The asset in a slot of the profile; -1 when it is empty or there is no such slot.
int FE_CrAP_GetEquippedAsset(s16 itemSlot) {
    SaveProfile* pProfile = FE_GetCurrentProfile();

    if (itemSlot >= 0 && itemSlot < CRAP_NUM_ITEM_SLOTS) {
        return pProfile->aEquippedAssets[itemSlot];
    }
    return -1;
}

// Keeps the look of the edited golfer's body in the profile. Copy 3 of a skin's choices is the one new
// choices go to.
static void FE_CrAP_SaveBodySkinChoices(void) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    Skin* pSkin = gpCrAPState->pShown->pChar->pSkin;

    Mem_cpy(pProfile->choices.aParts, pSkin->aParts[SKINCHOICE_NEWEST],
            SkinPart_GetNumParts(pSkin) * sizeof(SkinChoice));
    Mem_cpy(pProfile->choices.aSets, pSkin->aSets[SKINCHOICE_NEWEST],
            SkinPart_GetNumSets(pSkin) * sizeof(SkinChoice));
}

// Keeps the look of the edited golfer's clubs in the profile, one skin per club class.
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

// Takes an animation out of the profile's list for the subcategory (a CustomAnim_Category_e), if it is
// there. The asset's first swap node is the animation's name.
static void sTurnOffAnimation(FE_CrAP_Asset_t* asset, int subCategoryIndex) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    char szName[16];

    FE_CrAP_GetAssetVariantName(asset, szName);
    if (FE_CrAP_IsCustomAnimationSelected(pProfile, subCategoryIndex, szName)) {
        FE_CrAP_RemoveCustomAnimation(pProfile, subCategoryIndex, szName);
    }
}

// Takes the asset, or the one it stands for, off the edited golfer's body and empties its slot of the
// profile. An asset without a slot is left alone.
static void FE_CrAP_TurnOffAsset(FE_CrAP_Asset_t* asset) {
    Skin* pSkin;
    FE_CrAP_Asset_t* pLinkedAsset;

    FE_GetCurrentProfile();
    pLinkedAsset = sGetLinkedAsset(asset);
    if (pLinkedAsset->itemSlot != -1) {
        pSkin = gpCrAPState->pShown->pChar->pSkin;
        FE_CrAP_RemoveAssetParts(pLinkedAsset, pSkin);
        FE_CrAP_RemoveAssetSets(pLinkedAsset, pSkin);
        FE_SetDelayTextureSwap(0, 0.0f);
        Character_RequestClothesUpdateFE(gpCrAPState->pShown->nIndex);
        FE_CrAP_SaveBodySkinChoices();
        FE_CrAP_ClearEquippedAsset(pLinkedAsset);
    }
}

// Takes an entry of a subcategory off the golfer being edited. Nothing without such an entry or while the
// golfer is not made.
void FE_CrAP_TurnOffPart(s16 category, int subCategoryIndex, int entryNum) {
    FE_CrAP_Asset_t* asset;

    FE_GetCurrentProfile();
    if (gpCrAPState->pShown->pChar != NULL
        && (asset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                               entryNum))
                   != NULL) {
        if (category == CRAP_CATEGORY_ANIMATIONS) {
            sTurnOffAnimation(asset, subCategoryIndex);
        } else {
            FE_CrAP_TurnOffAsset(asset);
        }
    }
}

// Whether the asset may be picked at random: the profile owns it and it was not locked when last checked.
u8 FE_CrAP_IsAssetAvailableForUser(int assetID) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    if (!BitArray_TestBit(pProfile->aAssetLocked, assetID)
        && BitArray_TestBit(pProfile->aAssetOwned, assetID)) {
        return 1;
    }
    return 0;
}

// Adds an animation to the profile's list for the subcategory (a CustomAnim_Category_e) and plays it on
// the menu golfer, unless it is playing already. A new swing replaces the old one; a list of putt reactions
// that holds CRAP_MAX_CUSTOM_ANIMS stays as it is, though the animation still plays. An animation already in
// the list is taken out instead.
static void sTurnOnAnimation(FE_CrAP_Asset_t* asset, int subCategoryIndex) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    char szName[24];

    FE_CrAP_GetAssetVariantName(asset, szName);
    if (FE_CrAP_IsCustomAnimationSelected(pProfile, subCategoryIndex, szName)) {
        FE_CrAP_RemoveCustomAnimation(pProfile, subCategoryIndex, szName);
    } else {
        FE_CrAP_AddCustomAnimation(pProfile, subCategoryIndex, szName);
        if (FE_GetCurrentAnimName() == NULL || strcmp(FE_GetCurrentAnimName(), szName) != 0) {
            FE_QueueCrAPAnim(szName, FE_CrAP_GetStringFromTable(asset->cameraNameSymbolNdx), 1, 0);
        }
    }
    FE_SetDelayTextureSwap(0, 0.0f);
}

// Puts variant entryNum on a logo place (gCrAPLogoSetNames). Variants 1 to SAVE_NUM_LOGOS are the
// profile's own logos, drawn square or wide to suit the logo's shape.
static void sTurnOnLogo(s16 category, int subCategoryIndex, int entryNum) {
    char szLogo[32];
    char szShape[32];
    u64 uSetId;
    u64 uVariantId;
    SaveProfile* pProfile = FE_GetCurrentProfile();
    Skin* pSkin;
    int nLogo = entryNum - 1;
    s32 nSet;
    s32 nVariant;

    FE_SetNewTexturesFlag(1);
    pSkin = gpCrAPState->pShown->pChar->pSkin;
    FE_SetDelayTextureSwap(0, 0.0f);
    SKA_PackName(&uSetId, gCrAPLogoSetNames[subCategoryIndex]);
    nSet = SkinPart_FindSet(pSkin, uSetId);
    SkinPart_ChooseSet(pSkin, nSet, entryNum, 0);
    if (entryNum > 0 && entryNum <= SAVE_NUM_LOGOS) {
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

// Shows off a slider: starts the animation that goes with it, if it is not playing, and has it play once
// more. The golfer turns to the front when the slider is not the last one shown.
static void sApplySlider(FE_CrAP_Asset_t* asset) {
    FE_SetDelayTextureSwap(0, 0.0f);
    if (asset->ID != FE_GetLastCrAPAsset()) {
        FE_SetCrapRotation(0.0f, 1);
    }
    FE_SetLastCrAPAsset(asset->ID);
    if (FE_GetCurrentAnimName() == NULL
        || strcmp(FE_GetCurrentAnimName(), FE_CrAP_GetStringFromTable(asset->animNameSymbolNdx)) != 0) {
        if (FE_vTriggerCrAPAnimAndCamera(FE_CrAP_GetStringFromTable(asset->animNameSymbolNdx),
                                         FE_CrAP_GetStringFromTable(asset->cameraNameSymbolNdx),
                                         1)) {
            FE_SetAnimRepeatCount(1);
        }
    } else {
        FE_SetAnimRepeatCount(1);
    }
}

// Puts the asset, or the one it stands for, on the golfer being edited and in its slot of the profile, and
// plays its animation. A club goes on the club skins and a ball on the ball; anything else takes the place
// of the slot's asset on the body. What the slot held is noted for FE_CrAP_RestoreLastRemovedAsset. An
// asset without a slot is not put on.
static void FE_CrAP_TurnOnAsset(FE_CrAP_Asset_t* asset) {
    int category;
    u8 bWaitForEnd;
    s8 fadeInWhenDone;
    Skin* pSkin;
    f32 delayTexSwapTime;
    int oldAssetID;

    FE_GetCurrentProfile();
    delayTexSwapTime = 0.0f;
    bWaitForEnd = 0;
    fadeInWhenDone = 1;
    pSkin = gpCrAPState->pShown->pChar->pSkin;
    asset = sGetLinkedAsset(asset);
    gCrAPReplacedAsset = FE_CrAP_GetEquippedAsset(asset->itemSlot);
    gCrAPLastAppliedAsset = FE_CrAP_GetAssetIndexFromAsset(asset);
    if (asset->itemSlot == -1) {
        return;
    }
    category = asset->category;
    FE_SetNewTexturesFlag(1);
    if (FE_CrAP_TryClubSwappingAsset(asset)) {
        FE_SetClubStatesAllowed(0);
        Character_RequestClothesUpdateFE(gpCrAPState->pShown->nIndex);
        if (stricmp(FE_CrAP_GetStringFromTable(asset->animNameSymbolNdx), "gdlcrp07") == 0 ||
            stricmp(FE_CrAP_GetStringFromTable(asset->animNameSymbolNdx), "fdlcrp07") == 0) {
            delayTexSwapTime = 4.0f;
            FE_SetCrapRenderState(CRAP_RENDER_GOLFER);
        } else if (FE_GetCrapRenderState() != CRAP_RENDER_CLUBS) {
            FE_SetTempCrapRenderState(CRAP_RENDER_CLUBS);
            if (stricmp(FE_CrAP_GetStringFromTable(asset->subCategorySymbolNdx), "Fairway Woods") == 0) {
                FE_SetTempCrapClub(CLUBCLASS_FAIRWAY_WOOD);
            } else if (stricmp(FE_CrAP_GetStringFromTable(asset->subCategorySymbolNdx), "Iron Sets") == 0) {
                FE_SetTempCrapClub(CLUBCLASS_IRON_3);
            } else if (stricmp(FE_CrAP_GetStringFromTable(asset->subCategorySymbolNdx), "Wedge Sets") == 0) {
                FE_SetTempCrapClub(CLUBCLASS_WEDGE);
            } else if (stricmp(FE_CrAP_GetStringFromTable(asset->subCategorySymbolNdx), "Putters") == 0) {
                FE_SetTempCrapClub(CLUBCLASS_PUTTER);
            }
        } else {
            FE_RestartClubIdleAnim();
            bWaitForEnd = 1;
            fadeInWhenDone = 0;
        }
        FE_CrAP_SaveClubSkinChoices();
        FE_CrAP_ClearEquippedAsset(asset);
    } else if (FE_CrAP_TryBallSwappingAsset(asset)) {
        if (FE_GetCrapRenderState() != CRAP_RENDER_BALL) {
            FE_SetTempCrapRenderState(CRAP_RENDER_BALL);
        } else {
            fadeInWhenDone = 0;
        }
        FE_CrAP_ClearEquippedAsset(asset);
    } else {
        oldAssetID = FE_CrAP_GetEquippedAsset(asset->itemSlot);
        if (oldAssetID >= 0) {
            FE_CrAP_TurnOffAsset(FE_CrAP_GetAssetFromAssetIndex(oldAssetID));
        }
        FE_CrAP_ApplyAssetParts(asset, pSkin);
        FE_CrAP_ApplyAssetSets(asset, pSkin);
        Character_RequestClothesUpdateFE(gpCrAPState->pShown->nIndex);
        FE_CrAP_SaveBodySkinChoices();
        if (FE_GetCrapRenderState() != CRAP_RENDER_GOLFER) {
            FE_SetTempCrapRenderState(CRAP_RENDER_GOLFER);
        }
    }
    if (strcmp(FE_CrAP_GetStringFromTable(asset->animNameSymbolNdx), "") == 0
        || strcmp(FE_CrAP_GetStringFromTable(asset->animNameSymbolNdx), "0") == 0 ||
        !FE_CrAP_IsFadeOutCategory(category)) {
        FE_SetDelayTextureSwap(0, 0.0f);
        if (FE_GetCurrentAnimName() == NULL
            || strcmp(FE_GetCurrentAnimName(), FE_CrAP_GetStringFromTable(asset->animNameSymbolNdx)) != 0) {
            FE_vTriggerCrAPAnimAndCamera(FE_CrAP_GetStringFromTable(asset->animNameSymbolNdx),
                                         FE_CrAP_GetStringFromTable(asset->cameraNameSymbolNdx),
                                         1);
        } else {
            FE_SetAnimRepeatCount(1);
        }
        if (category != FE_GetLastCrAPCategory()) {
            FE_SetCrapRotation(0.0f, 1);
        }
        FE_SetLastCrAPCategory(category);
    } else {
        FE_SetDelayTextureSwap(1, delayTexSwapTime);
        FE_QueueCrAPAnim(FE_CrAP_GetStringFromTable(asset->animNameSymbolNdx),
                         FE_CrAP_GetStringFromTable(asset->cameraNameSymbolNdx),
                         fadeInWhenDone, bWaitForEnd);
    }
    FE_CrAP_EquipAsset(asset);
    FE_CheckSpecialCaseConnections(asset);
}

// Puts an entry of a subcategory on the golfer being edited. An animation is added to the profile's list
// or taken out of it, a slider is only shown off. Nothing without such an entry or while the golfer is not
// made.
void FE_CrAP_TurnOnPart(s16 category, int subCategoryIndex, int entryNum) {
    int assetID;
    FE_CrAP_Asset_t* asset = NULL;

    FE_GetCurrentProfile();
    if (gpCrAPState->pShown->pChar == NULL) {
        return;
    }
    if (category != CRAP_CATEGORY_LOGOS) {
        FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(category, subCategoryIndex);
        assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                                  entryNum);
        asset = FE_CrAP_GetAssetFromAssetIndex(assetID);
    }
    if (asset == NULL && category != CRAP_CATEGORY_LOGOS) {
        return;
    }
    FE_SetAnimRepeatCount(0);
    if (category == CRAP_CATEGORY_ANIMATIONS) {
        gCrAPLastAppliedAsset = assetID;
        gCrAPReplacedAsset = -1;
        sTurnOnAnimation(asset, subCategoryIndex);
    } else if (category == CRAP_CATEGORY_LOGOS) {
        sTurnOnLogo(category, subCategoryIndex, entryNum);
    } else if (category == CRAP_CATEGORY_SLIDERS) {
        sApplySlider(asset);
    } else if (asset != NULL) {
        FE_CrAP_TurnOnAsset(asset);
    }
}

// Undoes the last asset put on, after a preview: what its slot held goes back on, without its animation.
// When the slot was empty the asset comes off the body, and an animation goes out of its list.
void FE_CrAP_RestoreLastRemovedAsset(void) {
    FE_CrAP_Asset_t* asset;
    s16 category;
    s32 subCategory;
    s32 entryNum;

    FE_GetCurrentProfile();
    if (gCrAPReplacedAsset != -1) {
        FE_CrAP_SetTriggerAnims(0);
        FE_CrAP_TurnOnAsset(FE_CrAP_GetAssetFromAssetIndex(gCrAPReplacedAsset));
        FE_CrAP_SetTriggerAnims(1);
    } else if (gCrAPLastAppliedAsset != -1) {
        asset = FE_CrAP_GetAssetFromAssetIndex(gCrAPLastAppliedAsset);
        if (asset->category == CRAP_CATEGORY_ANIMATIONS) {
            FE_CrAP_GetCategorySubcategoryAndEntryNumFromAssetID(gCrAPLastAppliedAsset, &category,
                                                                 &subCategory, &entryNum);
            sTurnOffAnimation(asset, subCategory);
        } else {
            FE_CrAP_TurnOffAsset(asset);
        }
    }
    FE_ResetCrAPGolferFromPreview();
    gCrAPReplacedAsset = -1;
    gCrAPLastAppliedAsset = -1;
}

// The categories whose new asset, when it has an animation, waits for that to start, with the golfer faded
// out. Any other shows at once.
static u8 FE_CrAP_IsFadeOutCategory(int category) {
    if (category == CRAP_CATEGORY_HEADWEAR
        || category == CRAP_CATEGORY_SHIRTS
        || category == CRAP_CATEGORY_PANTS
        || category == CRAP_CATEGORY_SHOES
        || category == CRAP_CATEGORY_EYEWEAR
        || category == CRAP_CATEGORY_EQUIPMENT
        || category == CRAP_CATEGORY_JEWELRY
        || category == CRAP_CATEGORY_MISC) {
        return 1;
    }
    return 0;
}

// How many assets a subcategory offers the current gender.
int FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(s16 category, int subCategoryIndex) {
    int i;
    int numEntries;
    int subID;
    int firsAssetID;

    firsAssetID = FE_CrAP_GetFirstCategoryAssetID(category);
    numEntries = 0;
    subID = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(category, subCategoryIndex);
    for (i = firsAssetID; i < gpCrAPDB->nAssets; i++) {
        if (category == gpCrAPDB->pAssets[i].category
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender) &&
            FE_IsMatchingSubCategory(category, gpCrAPDB->pAssets[i].subCategorySymbolNdx, subID)) {
            numEntries++;
        }
    }
    gpCrAPUnreadEntryCounts[subCategoryIndex + category * CRAP_NUM_CATEGORIES] = numEntries;
    return numEntries;
}

// How many subcategories a category offers the current gender, the one that lists them all included.
int FE_CrAP_GetNumberOfSubcategoryIndicesForCategory(s16 category) {
    int numEntries = 0;
    int i;
    int j;
    u8 subCatUsed;

    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (category == gpCrAPDB->pAssets[i].category
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender)) {
            // a subcategory is counted at its last asset
            subCatUsed = 0;
            for (j = i + 1; j < gpCrAPDB->nAssets; j++) {
                if (category == gpCrAPDB->pAssets[j].category
                    && FE_IsValidCurrentGender(gpCrAPDB->pAssets[j].gender) &&
                    gpCrAPDB->pAssets[j].subCategorySymbolNdx == gpCrAPDB->pAssets[i].subCategorySymbolNdx) {
                    subCatUsed = 1;
                    break;
                }
            }
            if (!subCatUsed) {
                numEntries++;
            }
        }
    }
    if (gCrAPAllSubcategoryNames[category][0] != '\0') {
        numEntries++;
    }
    gpCrAPUnreadSubcategoryCounts[category] = numEntries;
    return numEntries;
}

// The ID of a category's subcategory: where its name starts in the 'CR_S' strings. Only those with an
// asset for the current gender count, in the order their first assets come, after the one that lists them
// all (CRAP_SUBCATEGORY_ALL) where the category has it. CRAP_SUBCATEGORY_NONE when there is no such
// subcategory, or there are CRAP_MAX_SUBCATEGORIES of them.
int FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(s16 category, int subCategoryIndex) {
    s32 subCats[CRAP_MAX_SUBCATEGORIES];
    int i;
    int nSubCats = 0;
    int j;
    int bFoundIt;
    int firsAssetID;

    firsAssetID = FE_CrAP_GetFirstCategoryAssetID(category);
    if (gCrAPAllSubcategoryNames[category][0] != '\0') {
        if (subCategoryIndex == 0) {
            return CRAP_SUBCATEGORY_ALL;
        }
        subCategoryIndex--;
    }
    for (i = firsAssetID; i < gpCrAPDB->nAssets; i++) {
        if (category == gpCrAPDB->pAssets[i].category
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender)) {
            bFoundIt = 0;
            for (j = 0; j < nSubCats; j++) {
                if (subCats[j] == gpCrAPDB->pAssets[i].subCategorySymbolNdx) {
                    bFoundIt = 1;
                    break;
                }
            }
            if (!bFoundIt) {
                subCats[nSubCats++] = gpCrAPDB->pAssets[i].subCategorySymbolNdx;
            }
            if (nSubCats == CRAP_MAX_SUBCATEGORIES) {
                return CRAP_SUBCATEGORY_NONE;
            }
        }
    }
    if (subCategoryIndex >= 0 && subCategoryIndex < nSubCats) {
        gpCrAPUnreadSubcategories[subCategoryIndex + category * CRAP_NUM_CATEGORIES]
            = subCats[subCategoryIndex];
        return subCats[subCategoryIndex];
    }
    return CRAP_SUBCATEGORY_NONE;
}

// The reverse of FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex; -1 when the ID is not one of its
// subcategories, or there are CRAP_MAX_SUBCATEGORIES of them. In a category with a subcategory that lists
// them all, the first of the others gives that one's index, 0, not its own.
static int FE_CrAP_GetSubCategoryIndexForCategoryAndSubcategoryID(s16 category, int subCategoryID) {
    s32 subCats[CRAP_MAX_SUBCATEGORIES];
    int i;
    int nSubCats = 0;
    int j;
    int bFoundIt;
    int firsAssetID;

    firsAssetID = FE_CrAP_GetFirstCategoryAssetID(category);
    for (i = firsAssetID; i < gpCrAPDB->nAssets; i++) {
        if (category == gpCrAPDB->pAssets[i].category
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender)) {
            bFoundIt = 0;
            for (j = 0; j < nSubCats; j++) {
                if (subCats[j] == gpCrAPDB->pAssets[i].subCategorySymbolNdx) {
                    bFoundIt = 1;
                    break;
                }
            }
            if (!bFoundIt) {
                subCats[nSubCats++] = gpCrAPDB->pAssets[i].subCategorySymbolNdx;
            }
            if (nSubCats == CRAP_MAX_SUBCATEGORIES) {
                return -1;
            }
        }
    }
    for (j = 0; j < nSubCats; j++) {
        if (subCategoryID == subCats[j]) {
            if (gCrAPAllSubcategoryNames[category][0] != '\0') {
                return (j > 0) ? j + 1 : 0;
            }
            return j;
        }
    }
    return -1;
}

// Copies a subcategory's name. 0 when the names are not loaded, subCategoryName is NULL or there is no
// such subcategory.
u8 FE_CrAP_GetSubCategoryNameForCategoryAndSubcategoryIndex(s16 category, int subCategoryIndex,
                                                            char* subCategoryName) {
    int subID;

    if (gpCrAPDB->pStrings == NULL) {
        return 0;
    }
    if (subCategoryName == NULL) {
        return 0;
    }
    if (gCrAPAllSubcategoryNames[category][0] != '\0' && subCategoryIndex == 0) {
        strcpy(subCategoryName, gCrAPAllSubcategoryNames[category]);
        return 1;
    }
    subID = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(category, subCategoryIndex);
    if (subID == CRAP_SUBCATEGORY_NONE) {
        return 0;
    }
    if (subID == CRAP_SUBCATEGORY_ALL) {
        return 0;
    }
    strcpy(subCategoryName, gpCrAPDB->pStrings + subID);
    return 1;
}

// The asset at place entryNum among those a subcategory offers the current gender (NULL: none).
FE_CrAP_Asset_t*
FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(s16 category, int subCategoryIndex,
                                                           int entryNum) {
    int i;
    int entryCounter;
    int subID;
    int firsAssetID;

    firsAssetID = FE_CrAP_GetFirstCategoryAssetID(category);
    subID = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(category, subCategoryIndex);
    entryCounter = 0;
    for (i = firsAssetID; i < gpCrAPDB->nAssets; i++) {
        if (category == gpCrAPDB->pAssets[i].category &&
            FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender) &&
            FE_IsMatchingSubCategory(category, gpCrAPDB->pAssets[i].subCategorySymbolNdx, subID)) {
            if (entryCounter == entryNum) {
                return &gpCrAPDB->pAssets[i];
            }
            entryCounter++;
        }
    }
    return NULL;
}

// The database's asset number assetID (no range check); FE_CrAP_GetAssetIndexFromAsset is the reverse.
FE_CrAP_Asset_t* FE_CrAP_GetAssetFromAssetIndex(int assetID) {
    return &gpCrAPDB->pAssets[assetID];
}

// The number of an asset, an entry of the database's asset array (the reverse of
// FE_CrAP_GetAssetFromAssetIndex).
static int FE_CrAP_GetAssetIndexFromAsset(FE_CrAP_Asset_t* asset) {
    return asset - gpCrAPDB->pAssets;
}

// The ID of the asset at place entryNum among those a subcategory offers the current gender (-1: none).
int FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(s16 category, int subCategoryIndex,
                                                                    int entryNum) {
    int i;
    int entryCounter;
    int subID;
    int firsAssetID;

    firsAssetID = FE_CrAP_GetFirstCategoryAssetID(category);
    subID = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(category, subCategoryIndex);
    entryCounter = 0;
    for (i = firsAssetID; i < gpCrAPDB->nAssets; i++) {
        if (category == gpCrAPDB->pAssets[i].category
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender) &&
            FE_IsMatchingSubCategory(category, gpCrAPDB->pAssets[i].subCategorySymbolNdx, subID)) {
            if (entryCounter == entryNum) {
                return i;
            }
            entryCounter++;
        }
    }
    // Both ways end the same.
    if (gSession.uFlags & SESSION_DEMO_SETUP) {
        return -1;
    }
    return -1;
}

// Has the front end's streams hand over the assets ('CR_A') and their names ('CR_S') as they load.
void FE_CrAP_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('CR_A', FE_CrAP_LoadAssetsFromStream);
    Stream_RegisterLoadChunkCallback('CR_S', FE_CrAP_LoadStringsFromStream);
}

// Notes each category's first asset in gpCrAPFirstAssets (0 when the category has none); the functions
// that go through a category start there (FE_CrAP_GetFirstCategoryAssetID).
static void FE_CrAP_SetupFirstAssetIDs(void) {
    int i;
    int j;
    for (i = 0; i < CRAP_NUM_CATEGORIES; i++) {
        gpCrAPFirstAssets[i] = 0;
        for (j = 0; j < gpCrAPDB->nAssets; j++) {
            if (i == gpCrAPDB->pAssets[j].category) {
                gpCrAPFirstAssets[i] = j;
                break;
            }
        }
    }
}

// A category's first asset, as FE_CrAP_SetupFirstAssetIDs found it (0 when the category has none).
static int FE_CrAP_GetFirstCategoryAssetID(s16 category) {
    return gpCrAPFirstAssets[category];
}

// Stops taking the database's stream objects.
void FE_CrAP_UnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('CR_A');
    Stream_UnregisterLoadChunkCallback('CR_S');
}

// The 'CR_A' stream handler: the object's data, byte-swapped in place, becomes the asset array. The object is
// kept for FE_CrAP_CloseModule to free.
static void FE_CrAP_LoadAssetsFromStream(TStreamData* pObject) {
    if (pObject != NULL) {
        gpCrAPDB->pAssets = (FE_CrAP_Asset_t*)pObject->pData;
        gpCrAPDB->nAssets = pObject->uSize / sizeof(FE_CrAP_Asset_t);
        CrAPAssetsByteSwap();
        gpCrAPAssetsObject = pObject;
        FE_CrAP_PostAssetsLoad();
    }
}

// The 'CR_S' stream handler: the object's data becomes the names the assets use (subcategories, colors,
// animations, camera shots, unlock texts); the object is kept for FE_CrAP_CloseModule to free.
static void FE_CrAP_LoadStringsFromStream(TStreamData* pObject) {
    if (pObject != NULL) {
        gpCrAPDB->pStrings = (char*)pObject->pData;
        gpCrAPDB->uStringsSize = pObject->uSize;
        FE_CrAP_PostStringsLoad();
        gpCrAPStringsObject = pObject;
    }
}

// Once the assets have loaded, finds each category's first one and picks today's sale items.
static void FE_CrAP_PostAssetsLoad(void) {
    FE_CrAP_SetupFirstAssetIDs();
    FE_SetupSaleInfo();
}

// An entry's name, as the menus show it (NULL: no such entry).
char* FE_CrAP_GetPartName(s16 category, int subCategoryIndex, int entryNum) {
    FE_CrAP_Asset_t* asset
            = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                         entryNum);
    if (asset == NULL) {
        return NULL;
    }
    return asset->szName;
}

// The first of an entry's three color IDs (FE_CrAP_GetColorNameFromID names them); 0 when there is no such
// entry.
s16 FE_CrAP_GetPartColor1(s16 category, int subCategoryIndex, int entryNum) {
    FE_CrAP_Asset_t* asset
            = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                         entryNum);
    if (asset == NULL) {
        return 0;
    }
    return asset->color1;
}

// An entry's second color ID; 0 when there is no such entry.
s16 FE_CrAP_GetPartColor2(s16 category, int subCategoryIndex, int entryNum) {
    FE_CrAP_Asset_t* asset
            = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                         entryNum);
    if (asset == NULL) {
        return 0;
    }
    return asset->color2;
}

// An entry's third color ID; 0 when there is no such entry.
s16 FE_CrAP_GetPartColor3(s16 category, int subCategoryIndex, int entryNum) {
    FE_CrAP_Asset_t* asset
            = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                         entryNum);
    if (asset == NULL) {
        return 0;
    }
    return asset->color3;
}

// An entry's sponsor, an index into the brand names (gCrAPSponsorNames); -1 when there is no such entry.
s16 FE_CrAP_GetPartSponsor(s16 category, int subCategoryIndex, int entryNum) {
    FE_CrAP_Asset_t* asset
            = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                         entryNum);
    if (asset == NULL) {
        return -1;
    }
    return asset->sponsorID;
}

// An entry's price (-1: no such entry). Selling it back returns a quarter of it.
s32 FE_CrAP_GetPartRetailPrice(s16 category, int subCategoryIndex, int entryNum) {
    FE_CrAP_Asset_t* asset
            = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                         entryNum);
    if (asset == NULL) {
        return -1;
    }
    return asset->retailPrice;
}

// An entry's sale price (-1: no such entry).
s32 FE_CrAP_GetPartSalePrice(s16 category, int subCategoryIndex, int entryNum) {
    FE_CrAP_Asset_t* asset
            = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                         entryNum);
    if (asset == NULL) {
        return -1;
    }
    return asset->salePrice;
}

// An entry's level (-1: no such entry); the assets of level 0 are owned from the start.
s32 FE_CrAP_GetPartLevel(s16 category, int subCategoryIndex, int entryNum) {
    FE_CrAP_Asset_t* asset
            = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                         entryNum);
    if (asset == NULL) {
        return -1;
    }
    return asset->level;
}

// The first attribute an entry raises (-1: none). The entry must exist: for a missing one the index -1 is
// used unchecked (FE_CrAPMessages.c checks first).
int FE_CrAP_GetPartAttributeUpgrade1(s16 category, int subCategoryIndex, int entryNum) {
    int assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                                  entryNum);

    return FE_CrAP_GetPartAttributeUpgrade1ByAssetID(assetID);
}

// The tier an entry raises its first attribute to; the entry must exist, as for
// FE_CrAP_GetPartAttributeUpgrade1.
int FE_CrAP_GetPartAttributeModifier1(s16 category, int subCategoryIndex, int entryNum) {
    int assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                                  entryNum);

    return FE_CrAP_GetPartAttributeModifier1ByAssetID(assetID);
}

// The second attribute an entry raises (-1: none); the entry must exist, as for
// FE_CrAP_GetPartAttributeUpgrade1.
int FE_CrAP_GetPartAttributeUpgrade2(s16 category, int subCategoryIndex, int entryNum) {
    int assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                                  entryNum);

    return FE_CrAP_GetPartAttributeUpgrade2ByAssetID(assetID);
}

// The tier an entry raises its second attribute to; the entry must exist, as for
// FE_CrAP_GetPartAttributeUpgrade1.
int FE_CrAP_GetPartAttributeModifier2(s16 category, int subCategoryIndex, int entryNum) {
    int assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                                  entryNum);

    return FE_CrAP_GetPartAttributeModifier2ByAssetID(assetID);
}

// The first attribute an asset, or the one it stands for (sGetLinkedAssetID), raises (-1: none).
int FE_CrAP_GetPartAttributeUpgrade1ByAssetID(int assetID) {
    assetID = sGetLinkedAssetID(assetID);
    return gpCrAPDB->pAssets[assetID].attributeUpgrade1;
}

// The tier an asset, or the one it stands for, raises its first attribute to.
int FE_CrAP_GetPartAttributeModifier1ByAssetID(int assetID) {
    assetID = sGetLinkedAssetID(assetID);
    return gpCrAPDB->pAssets[assetID].attributeModifier1;
}

// The second attribute an asset, or the one it stands for, raises (-1: none).
int FE_CrAP_GetPartAttributeUpgrade2ByAssetID(int assetID) {
    assetID = sGetLinkedAssetID(assetID);
    return gpCrAPDB->pAssets[assetID].attributeUpgrade2;
}

// The tier an asset, or the one it stands for, raises its second attribute to.
int FE_CrAP_GetPartAttributeModifier2ByAssetID(int assetID) {
    assetID = sGetLinkedAssetID(assetID);
    return gpCrAPDB->pAssets[assetID].attributeModifier2;
}

// How an entry is unlocked, an FE_eCrAP_LockMode (-1: no such entry).
s8 FE_CrAP_GetPartGMLockID(s16 category, int subCategoryIndex, int entryNum) {
    FE_CrAP_Asset_t* asset
            = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                         entryNum);
    if (asset == NULL) {
        return -1;
    }
    return asset->gameModeLock_Id;
}

// The number that goes with an entry's lock: which award, what level and so on (-1: no such entry).
s16 FE_CrAP_GetPartGMLockVal(s16 category, int subCategoryIndex, int entryNum) {
    FE_CrAP_Asset_t* asset
            = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                         entryNum);
    if (asset == NULL) {
        return -1;
    }
    return asset->gameModeLock_Value;
}

// An asset's lock (see FE_CrAP_GetPartGMLockID); -1 when assetNum is not an asset.
s8 FE_CrAP_GetPartGMLockIDByAssetNum(int assetNum) {
    if (assetNum < 0 || assetNum >= gpCrAPDB->nAssets) {
        return -1;
    }
    return gpCrAPDB->pAssets[assetNum].gameModeLock_Id;
}

// The number that goes with an asset's lock (see FE_CrAP_GetPartGMLockVal); -1 when assetNum is not an
// asset.
s16 FE_CrAP_GetPartGMLockValByAssetNum(int assetNum) {
    if (assetNum < 0 || assetNum >= gpCrAPDB->nAssets) {
        return -1;
    }
    return gpCrAPDB->pAssets[assetNum].gameModeLock_Value;
}

// One of the six numbers an entry holds for the menus (aPartValues, menu message 382); nothing else in the
// game uses them. -1 when there is no such entry.
int FE_CrAP_GetPartValue(s16 category, int subCategoryIndex, int entryNum, int nValue) {
    FE_CrAP_Asset_t* asset
            = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex,
                                                                         entryNum);
    if (asset == NULL) {
        return -1;
    }
    return asset->aPartValues[nValue];
}

// One of an entry's six colors, as RGBA bytes, for the menus (opaque black: no such entry). A color kind of
// 0, 1 or 2 asks for the third, second or first color of the entry's first tint, looked up on a club's skin
// (shafts and grips: the driver's for the "fwd_" sets, else the irons') or on the body's. Other kinds, a skin
// without that tint and a golfer not made yet give the asset's own color.
void FE_CrAP_GetPartColorRGBA(s16 category, int subCategoryIndex, int entryNum, int nColor, u8* pColor) {
    char szSet[16];
    FE_CrAP_Asset_t* asset;
    char* szSubCategory;
    s32 nSet;
    s32 nVariant;
    s32 nOption;
    f32 (*pOption)[3];
    Skin* pSkin;

    asset = FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex, entryNum);
    if (asset == NULL) {
        pColor[0] = 0;
        pColor[1] = 0;
        pColor[2] = 0;
        pColor[3] = 0xFF;
        return;
    }
    if (asset->aColorKind[nColor] == -1 || asset->aColorKind[nColor] > 2) {
        pColor[0] = asset->aColor[nColor][0];
        pColor[1] = asset->aColor[nColor][1];
        pColor[2] = asset->aColor[nColor][2];
        pColor[3] = asset->aColor[nColor][3];
        return;
    }
    if (gpCrAPState->pShown->pChar == NULL) {
        pColor[0] = asset->aColor[nColor][0];
        pColor[1] = asset->aColor[nColor][1];
        pColor[2] = asset->aColor[nColor][2];
        pColor[3] = asset->aColor[nColor][3];
        return;
    }
    szSubCategory = FE_CrAP_GetStringFromTable(asset->subCategorySymbolNdx);
    if (stricmp(szSubCategory, "drivers") == 0) {
        pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_DRIVER];
    } else if (stricmp(szSubCategory, "Fairway Woods") == 0) {
        pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_FAIRWAY_WOOD];
    } else if (stricmp(szSubCategory, "Iron Sets") == 0) {
        pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_3];
    } else if (stricmp(szSubCategory, "Wedge Sets") == 0) {
        pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_WEDGE];
    } else if (stricmp(szSubCategory, "Putters") == 0) {
        pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_PUTTER];
    } else if (stricmp(szSubCategory, "shafts") == 0) {
        SKA_UnpackSwappedName(&asset->swapTextures[0], szSet);
        if (stricmp(szSet, "fwd_shaft") == 0) {
            pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_DRIVER];
        } else {
            pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_3];
        }
    } else if (stricmp(szSubCategory, "grips") == 0) {
        SKA_UnpackSwappedName(&asset->swapTextures[0], szSet);
        if (stricmp(szSet, "fwd_grip") == 0) {
            pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_DRIVER];
        } else {
            pSkin = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_3];
        }
    } else {
        pSkin = gpCrAPState->pShown->pChar->pSkin;
    }
    nSet = SkinPart_FindSet(pSkin, asset->swapTextures[0]);
    nVariant = SkinPart_FindSetVariant(pSkin, nSet, asset->swapTextureNodes[0]);
    if (nSet >= 0 && nVariant >= 0) {
        nOption = SkinPart_FindSetOption(pSkin, nSet, nVariant, asset->swapTints[0]);
        if (nOption >= 0) {
            // the tint's data is three RGB colors, 0..1 each
            pOption = SkinPart_GetSetOptionRecolor(pSkin, nSet, nVariant, nOption);
            if (pOption == NULL) {
                pColor[0] = asset->aColor[nColor][0];
                pColor[1] = asset->aColor[nColor][1];
                pColor[2] = asset->aColor[nColor][2];
                pColor[3] = asset->aColor[nColor][3];
                return;
            }
            if (asset->aColorKind[nColor] == 0) {
                pColor[0] = 255.0f * pOption[2][0];
                pColor[1] = 255.0f * pOption[2][1];
                pColor[2] = 255.0f * pOption[2][2];
                pColor[3] = 0xFF;
                return;
            }
            if (asset->aColorKind[nColor] == 1) {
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
        pColor[0] = asset->aColor[nColor][0];
        pColor[1] = asset->aColor[nColor][1];
        pColor[2] = asset->aColor[nColor][2];
        pColor[3] = asset->aColor[nColor][3];
        return;
    }
    pColor[0] = asset->aColor[nColor][0];
    pColor[1] = asset->aColor[nColor][1];
    pColor[2] = asset->aColor[nColor][2];
    pColor[3] = asset->aColor[nColor][3];
}

// Copies the name of an entry's first swap node (its animation, for CRAP_CATEGORY_ANIMATIONS) into pName.
void FE_CrAP_GetPartVariantName(s16 category, int subCategoryIndex, int entryNum, char* pName) {
    FE_CrAP_GetAssetVariantName(
            FE_CrAP_GetAssetFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategoryIndex, entryNum),
            pName);
}

// Copies the name of the asset's first swap node. The asset keeps its packed names in the disc's byte order,
// so they are swapped for this and swapped back.
static void FE_CrAP_GetAssetVariantName(FE_CrAP_Asset_t* asset, char* pName) {
    u64 nId;
    u8* pSrc;

    pSrc = (u8*)asset->swapNodes;
    BYTESWAP_SWAPDATA(&pSrc, (u8*)asset->swapNodes, sizeof(asset->swapNodes), sizeof(u64));
    nId = asset->swapNodes[0];
    SKA_UnpackName(&nId, pName);
    pSrc = (u8*)asset->swapNodes;
    BYTESWAP_SWAPDATA(&pSrc, (u8*)asset->swapNodes, sizeof(asset->swapNodes), sizeof(u64));
}

// The number of assets in the database: asset numbers run from 0 to one less.
s32 FE_CrAP_GetNumEntriesInCrAPDB(void) {
    return gpCrAPDB->nAssets;
}

// An asset's level; a new profile owns every asset of level 0.
s32 FE_CrAP_GetPartLevelFromAssetIndex(int index) {
    FE_CrAP_Asset_t* asset = &gpCrAPDB->pAssets[index];
    if (asset == NULL) {
        return -1;
    }
    return asset->level;
}

// The database is allocated (FE_CrAP_InitModule has run); its assets may still be on their way.
u8 FE_CrAP_IsCrAPDBLoaded(void) {
    return gpCrAPDB != NULL;
}

// How many different assets a subcategory offers the current gender: those of the same subcategory and the
// same first color count once.
int FE_CrAP_GetNumberUniqueGeometries(s16 category, int subCategoryIndex) {
    int nCount = 0;
    int i;
    int j;
    int subID;
    u8 bEarlier;

    subID = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(category, subCategoryIndex);
    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (category == gpCrAPDB->pAssets[i].category
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender) &&
            FE_IsMatchingSubCategory(category, gpCrAPDB->pAssets[i].subCategorySymbolNdx, subID)) {
            bEarlier = 0;
            for (j = i - 1; j >= 0; j--) {
                if (category == gpCrAPDB->pAssets[j].category
                    && FE_IsValidCurrentGender(gpCrAPDB->pAssets[j].gender) &&
                    gpCrAPDB->pAssets[j].subCategorySymbolNdx == gpCrAPDB->pAssets[i].subCategorySymbolNdx &&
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

// Swaps the numbers of every asset from the disc's byte order. The packed names stay in it, as the skin
// lookups (SkinPart_FindPart) want them.
static void CrAPAssetsByteSwap(void) {
    u8* pSrc;
    u8* pDst;
    u32 i;

    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        pSrc = (u8*)&gpCrAPDB->pAssets[i];
        pDst = (u8*)&gpCrAPDB->pAssets[i];
        ByteSwap_Records((void**)&pSrc, (void**)&pDst, gCrAPAssetSwapFields,
                         sizeof(gCrAPAssetSwapFields) / sizeof(gCrAPAssetSwapFields[0]), 1);
        pSrc = (u8*)&gpCrAPDB->pAssets[i].unlockDescSymbolNdx;
        pDst = (u8*)&gpCrAPDB->pAssets[i].unlockDescSymbolNdx;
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

// Called once the names have loaded; nothing is left to do.
static void FE_CrAP_PostStringsLoad(void) {
}

// After putting on an asset of category 9 or a shirt, switches the body skin's set "wire" (category 9) or
// "hands" (a shirt) to its "nowire" variant.
static void FE_CheckSpecialCaseConnections(FE_CrAP_Asset_t* asset) {
    s16 category = asset->category;
    s32 nSet;
    Skin* pSkin;
    s32 nVariant;

    if (gpCrAPState->pShown->pChar != NULL) {
        pSkin = gpCrAPState->pShown->pChar->pSkin;
        if (category == 9) {
            nSet = SkinPart_FindSetByName(pSkin, "wire");
            nVariant = SkinPart_FindSetVariantByName(pSkin, nSet, "nowire");
            if (nSet >= 0 && nVariant >= 0) {
                SkinPart_ChooseBodySet(gpCrAPState->pShown->pChar, nSet, nVariant, 0);
            }
        } else if (category == CRAP_CATEGORY_SHIRTS) {
            nSet = SkinPart_FindSetByName(pSkin, "hands");
            nVariant = SkinPart_FindSetVariantByName(pSkin, nSet, "nowire");
            if (nSet >= 0 && nVariant >= 0) {
                SkinPart_ChooseBodySet(gpCrAPState->pShown->pChar, nSet, nVariant, 0);
            }
        }
    }
}

// Where an asset sits in the menus: its category, subcategory and place among the assets that one offers
// the current gender.
void FE_CrAP_GetCategorySubcategoryAndEntryNumFromAssetID(int assetID, s16* category, s32* subcategory,
                                                          s32* entryNum) {
    int i;
    int entryCounter = 0;
    int firsAssetID;

    firsAssetID = FE_CrAP_GetFirstCategoryAssetID(gpCrAPDB->pAssets[assetID].category);
    *category = gpCrAPDB->pAssets[assetID].category;
    *subcategory = FE_CrAP_GetSubCategoryIndexForCategoryAndSubcategoryID(
            *category, gpCrAPDB->pAssets[assetID].subCategorySymbolNdx);
    for (i = firsAssetID; i < assetID; i++) {
        if (*category == gpCrAPDB->pAssets[i].category
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender)) {
            if (FE_IsMatchingSubCategory(*category, gpCrAPDB->pAssets[i].subCategorySymbolNdx,
                                         gpCrAPDB->pAssets[assetID].subCategorySymbolNdx)) {
                entryCounter++;
            }
        }
    }
    *entryNum = entryCounter;
}

// An asset's place in a subcategory: how many of the assets it offers the current gender come before this
// one.
void FE_CrAP_GetEntryNumFromAssetIDCategorySubcategory(int assetID, s16 category, int subcategory,
                                                       s32* entryNum) {
    int i;
    int entryCounter = 0;
    int firsAssetID;
    int subCat;

    firsAssetID = FE_CrAP_GetFirstCategoryAssetID(gpCrAPDB->pAssets[assetID].category);
    subCat = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(category, subcategory);

    for (i = firsAssetID; i < assetID; i++) {
        if (category == gpCrAPDB->pAssets[i].category
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender) &&
            FE_IsMatchingSubCategory(category, gpCrAPDB->pAssets[i].subCategorySymbolNdx, subCat)) {
            entryCounter++;
        }
    }
    *entryNum = entryCounter;
}

// An asset of gender eGender is offered for the golfer being created: it is the current gender
// (FE_CrAP_SetCurrentGender), or the asset suits either.
u8 FE_IsValidCurrentGender(s8 eGender) {
    if (eGender == gpCrAPDB->nGender || eGender == CRAP_GENDER_EITHER) {
        return 1;
    }
    return 0;
}

// An asset of subcategory assetSubCategory fits the subcategory matchSubCategory; the one that lists them
// all (CRAP_SUBCATEGORY_ALL) fits every asset, in a category that has it.
static u8 FE_IsMatchingSubCategory(s16 category, int assetSubCategory, int matchSubCategory) {
    if (gCrAPAllSubcategoryNames[category][0] != '\0') {
        return matchSubCategory == CRAP_SUBCATEGORY_ALL || assetSubCategory == matchSubCategory;
    }
    return assetSubCategory == matchSubCategory;
}

// The asset in the first of the profile's slots whose asset is of the category (-1: none).
int FE_CrAP_GetFirstEquippedIndexForCategory(s16 category) {
    s16 i;
    int assetID;

    FE_GetCurrentProfile();
    for (i = 0; i < CRAP_NUM_ITEM_SLOTS; i++) {
        assetID = FE_CrAP_GetEquippedAsset(i);
        if (assetID >= 0 && category == gpCrAPDB->pAssets[assetID].category) {
            return assetID;
        }
    }
    return -1;
}

// The asset in the first of the profile's slots whose asset is of the category and fits the subcategory
// (-1: none).
int FE_CrAP_GetFirstEquippedIndexForCategoryAndSubcategory(s16 category, int subcategory) {
    s16 i;
    int assetID;
    int subCat;
    FE_CrAP_Asset_t* asset;

    FE_GetCurrentProfile();
    subCat = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(category, subcategory);
    for (i = 0; i < CRAP_NUM_ITEM_SLOTS; i++) {
        assetID = FE_CrAP_GetEquippedAsset(i);
        if (assetID >= 0) {
            asset = &gpCrAPDB->pAssets[assetID];
            if (category == asset->category
                && FE_IsMatchingSubCategory(category, asset->subCategorySymbolNdx, subCat)) {
                return assetID;
            }
        }
    }
    return -1;
}

// An entry's asset is the one in its slot of the profile.
u8 FE_CrAP_IsItemEquipped(s16 category, int subCategoryIndex, int entryNum) {
    int subCat;
    int i;
    int curEntry;
    int firsAssetID;

    FE_GetCurrentProfile();
    firsAssetID = FE_CrAP_GetFirstCategoryAssetID(category);
    subCat = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(category, subCategoryIndex);
    curEntry = -1;
    for (i = firsAssetID; i < gpCrAPDB->nAssets; i++) {
        if (category == gpCrAPDB->pAssets[i].category &&
            FE_IsMatchingSubCategory(category, gpCrAPDB->pAssets[i].subCategorySymbolNdx, subCat) &&
            FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender)) {
            curEntry++;
            if (curEntry == entryNum) {
                return FE_CrAP_IsAssetEquipped(FE_CrAP_GetAssetFromAssetIndex(i));
            }
        }
    }
    return 0;
}

// Copies the color name at offset colorID of the 'CR_S' names into colorName ("NONE" gives ""). 0 when the
// names are not loaded, colorName is NULL or colorID is -1.
u8 FE_CrAP_GetColorNameFromID(int colorID, char* colorName) {
    char* pStrings = gpCrAPDB->pStrings;
    if (pStrings == NULL) {
        return 0;
    }
    if (colorName == NULL) {
        return 0;
    }
    if (colorID == -1) {
        return 0;
    }
    strcpy(colorName, pStrings + colorID);
    if (stricmp(colorName, "NONE") == 0) {
        *colorName = '\0';
    }
    return 1;
}

// The string at offset id of the 'CR_S' names (any of the names the assets use: subcategories, colors,
// animations, camera shots, unlock texts); NULL when they are not loaded or the offset is -1.
char* FE_CrAP_GetStringFromTable(int id) {
    if (gpCrAPDB->pStrings == NULL) {
        return NULL;
    }
    if (id == -1) {
        return NULL;
    }
    return gpCrAPDB->pStrings + id;
}

// Copies how an entry is unlocked into unlockMsg: "Game Boy Advance Link Required" for CRAP_LOCK_GBA_LINK,
// otherwise its unlock text (unlockMsg is left as it is when it has none). 0 when the names are not loaded,
// unlockMsg is NULL or there is no such entry.
u8 FE_CrAP_GetUnlockMessageFrom(s16 category, int subCategory, int entryNum, char* unlockMsg) {
    int i;
    int entryCounter;
    int subID = FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(category, subCategory);
    int symbolNdx;

    if (gpCrAPDB->pStrings == NULL) {
        return 0;
    }
    if (unlockMsg == NULL) {
        return 0;
    }
    entryCounter = 0;
    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (category == gpCrAPDB->pAssets[i].category &&
            FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender) &&
            FE_IsMatchingSubCategory(category, gpCrAPDB->pAssets[i].subCategorySymbolNdx, subID)) {
            if (entryCounter == entryNum) {
                if (gpCrAPDB->pAssets[i].gameModeLock_Id == CRAP_LOCK_GBA_LINK) {
                    strcpy(unlockMsg, "Game Boy\xAE Advance Link Required");
                    return 1;
                }
                symbolNdx = gpCrAPDB->pAssets[i].unlockDescSymbolNdx;
                if (symbolNdx != -1) {
                    strcpy(unlockMsg, gpCrAPDB->pStrings + symbolNdx);
                }
                return 1;
            }
            entryCounter++;
        }
    }
    return 0;
}

// A club asset (a subcategory FE_CrAP_GetClubSkinsForAsset knows): put it on all six club skins, not only
// the ones its subcategory uses. 0 when it is not a club asset or the golfer has no club skins.
static u8 FE_CrAP_TryClubSwappingAsset(FE_CrAP_Asset_t* asset) {
    Skin* apSkins[CLUBCLASS_NUM];
    int nSkins;
    int i;

    if (gpCrAPState->pShown == NULL || gpCrAPState->pShown->pChar == NULL ||
        gpCrAPState->pShown->pChar->pClubSet == NULL) {
        return 0;
    }
    nSkins = FE_CrAP_GetClubSkinsForAsset(asset, apSkins);
    if (nSkins <= 0) {
        return 0;
    }
    for (i = 0; i < nSkins; i++) {
        // i is the outer loop's too, so this runs once whatever nSkins is
        for (i = 0; i < CLUBCLASS_NUM; i++) {
            FE_CrAP_ApplyAssetParts(asset, gpCrAPState->pShown->pChar->pClubSet->apSkins[i]);
            FE_CrAP_ApplyAssetSetsToClubSkin(asset, gpCrAPState->pShown->pChar->pClubSet->apSkins[i]);
        }
    }
    return 1;
}

// Puts the club skins an asset's subcategory goes on into apSkins; how many (0: not a club subcategory, or
// no menu golfer with club skins). Shafts and grips go on all six.
static int FE_CrAP_GetClubSkinsForAsset(FE_CrAP_Asset_t* asset, Skin** apSkins) {
    char* szSubCategory = FE_CrAP_GetStringFromTable(asset->subCategorySymbolNdx);

    if (gpCrAPState->pShown == NULL || gpCrAPState->pShown->pChar == NULL ||
        gpCrAPState->pShown->pChar->pClubSet == NULL || apSkins == NULL) {
        return 0;
    }
    if (stricmp(szSubCategory, "shafts") == 0 || stricmp(szSubCategory, "grips") == 0) {
        apSkins[0] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_DRIVER];
        apSkins[1] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_FAIRWAY_WOOD];
        apSkins[2] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_PUTTER];
        apSkins[3] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_3];
        apSkins[4] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_7];
        apSkins[5] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_WEDGE];
        return CLUBCLASS_NUM;
    }
    if (stricmp(szSubCategory, "drivers") == 0) {
        apSkins[0] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_DRIVER];
        return 1;
    }
    if (stricmp(szSubCategory, "Fairway Woods") == 0) {
        apSkins[0] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_FAIRWAY_WOOD];
        return 1;
    }
    if (stricmp(szSubCategory, "Iron Sets") == 0) {
        apSkins[0] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_3];
        apSkins[1] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_IRON_7];
        return 2;
    }
    if (stricmp(szSubCategory, "Wedge Sets") == 0) {
        apSkins[0] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_WEDGE];
        return 1;
    }
    if (stricmp(szSubCategory, "Putters") == 0) {
        apSkins[0] = gpCrAPState->pShown->pChar->pClubSet->apSkins[CLUBCLASS_PUTTER];
        return 1;
    }
    return 0;
}

// A CRAP_CATEGORY_EQUIPMENT asset of the subcategory "balls": pass its ball's name (its first swap texture
// node) to FE_QueueBallChange and store the ball's index (DynObj_GetGolfBallLogoIndex) in the profile's
// nGolferBallLogo; 1 when done. 0 for any other asset, or when there is no menu golfer with club skins.
static u8 FE_CrAP_TryBallSwappingAsset(FE_CrAP_Asset_t* asset) {
    char szName[16];
    char* szSubCategory;
    s8 nBall;

    if (asset->category != CRAP_CATEGORY_EQUIPMENT) {
        return 0;
    }
    szSubCategory = FE_CrAP_GetStringFromTable(asset->subCategorySymbolNdx);
    if (gpCrAPState->pShown == NULL || gpCrAPState->pShown->pChar == NULL ||
        gpCrAPState->pShown->pChar->pClubSet == NULL) {
        return 0;
    }
    if (stricmp(szSubCategory, "balls") == 0) {
        SKA_UnpackSwappedName(&asset->swapTextureNodes[0], szName);
        FE_QueueBallChange(szName);
        nBall = DynObj_GetGolfBallLogoIndex(szName);
        FE_GetCurrentProfile()->nGolferBallLogo = nBall;
        return 1;
    }
    return 0;
}

// Put the asset on a skin: each of its parts the skin has gets the asset's variant.
static void FE_CrAP_ApplyAssetParts(FE_CrAP_Asset_t* asset, Skin* pSkin) {
    int i;
    s32 nPart;
    s32 nVariant;

    for (i = 0; i < 4; i++) {
        nPart = SkinPart_FindPart(pSkin, asset->swapParts[i]);
        nVariant = SkinPart_FindPartVariant(pSkin, nPart, asset->swapNodes[i]);
        if (nPart >= 0 && nVariant >= 0) {
            SkinPart_ChoosePartVariant(pSkin, nPart, nVariant);
        }
    }
}

// Put the asset's sets on a skin: each of its four sets the skin has gets the asset's variant and tint;
// SkinPart_DropSetVariantTextures gets them too when SkinPart_GetChangeAllCopies is set.
static void FE_CrAP_ApplyAssetSets(FE_CrAP_Asset_t* asset, Skin* pSkin) {
    s32 nSet;
    s32 nVariant;
    s32 nOption;
    int i;

    for (i = 0; i < 4; i++) {
        nSet =SkinPart_FindSet(pSkin, asset->swapTextures[i]);
        nVariant = SkinPart_FindSetVariant(pSkin, nSet, asset->swapTextureNodes[i]);
        if (nSet >= 0 && nVariant >= 0) {
            nOption = SkinPart_FindSetOption(pSkin, nSet, nVariant, asset->swapTints[i]);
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
static void FE_CrAP_ApplyAssetSetsToClubSkin(FE_CrAP_Asset_t* asset, Skin* pSkin) {
    s32 nSet;
    s32 nVariant;
    s32 nDefaultL;
    s32 nOption;
    int i;

    for (i = 0; i < 4; i++) {
        nSet = SkinPart_FindSet(pSkin, asset->swapTextures[i]);
        nVariant = SkinPart_FindSetVariant(pSkin, nSet, asset->swapTextureNodes[i]);
        nDefaultL = SkinPart_FindSetVariantByName(pSkin, nSet, "DefaultL");
        if (nDefaultL >= 0 && FE_GetCurrentProfile()->choices.bLeftHanded == 1) {
            nVariant = nDefaultL;
        }
        if (nSet >= 0 && nVariant >= 0) {
            nOption = SkinPart_FindSetOption(pSkin, nSet, nVariant, asset->swapTints[i]);
            SkinPart_ChooseSet(pSkin, nSet, nVariant, nOption);
            if (SkinPart_GetChangeAllCopies() && nOption >= 0) {
                SkinPart_DropSetVariantTextures(pSkin, nSet, nVariant, nOption,
                            gpCrAPState->pShown->pChar->apDynTex[gpCrAPState->pShown->pChar->nCurDynTex]);
            }
        }
    }
}

// Take the asset's parts off a skin: each goes back to variant 0.
static void FE_CrAP_RemoveAssetParts(FE_CrAP_Asset_t* asset, Skin* pSkin) {
    int i;
    s32 nPart;

    if (asset != NULL) {
        for (i = 0; i < 4; i++) {
            nPart = SkinPart_FindPart(pSkin, asset->swapParts[i]);
            if (nPart >= 0) {
                SkinPart_ChoosePartVariant(pSkin, nPart, 0);
            }
        }
    }
}

// Take the asset's sets off a skin: each goes back to its "Defaults" variant (or variant 0 when it
// has none). Nothing for a NULL asset.
static void FE_CrAP_RemoveAssetSets(FE_CrAP_Asset_t* asset, Skin* pSkin) {
    int i;
    int nSet;
    s32 nVariant;

    if (asset != NULL) {
        for (i = 0; i < 4; i++) {
            nSet = SkinPart_FindSet(pSkin, asset->swapTextures[i]);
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

// How many of the assets in the profile's slots carry the sponsor's brand (gCrAPSponsorNames names the
// brands).
int FE_CrAP_GetNumEquippedItemsWithSponsor(s16 sponsor) {
    s16 iSlot;
    int assetID;
    int numItems = 0;

    FE_GetCurrentProfile();
    for (iSlot = 0; iSlot < CRAP_NUM_ITEM_SLOTS; iSlot++) {
        assetID = FE_CrAP_GetEquippedAsset(iSlot);
        if (assetID >= 0 && sponsor == gpCrAPDB->pAssets[assetID].sponsorID) {
            numItems++;
        }
    }
    return numItems;
}

// How many assets offered for the current gender unlock with lock mode (an FE_eCrAP_LockMode) and number
// val: EASportsBio.c asks how many an EA Sports Bio level unlocks.
s32 FE_CrAP_GetNumItemsWithLockModeAndLockVal(s32 mode, s32 val) {
    int i;
    int numItems = 0;

    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (mode == gpCrAPDB->pAssets[i].gameModeLock_Id && val == gpCrAPDB->pAssets[i].gameModeLock_Value &&
            FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender)) {
            numItems++;
        }
    }
    return numItems;
}

// Copies the names of the first three assets offered for the current gender with lock mode and number val;
// how many there are, up to 3. FE_CalendarPopups.c lists an event's rewards (CRAP_LOCK_RTE_AWARD) this
// way.
s32 FE_CrAP_GetFirstThreeItemsWithLockModeAndVal(s32 mode, s32 val, char* itemName1, char* itemName2,
                                                 char* itemName3) {
    int i;
    int numItems = 0;

    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (mode == gpCrAPDB->pAssets[i].gameModeLock_Id && val == gpCrAPDB->pAssets[i].gameModeLock_Value &&
            FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender)) {
            numItems++;
            switch (numItems) {
            case 1:
                strcpy(itemName1, gpCrAPDB->pAssets[i].szName);
                break;
            case 2:
                strcpy(itemName2, gpCrAPDB->pAssets[i].szName);
                break;
            case 3:
                strcpy(itemName3, gpCrAPDB->pAssets[i].szName);
                return numItems;
            }
        }
    }
    return numItems;
}

// The lowest lock number above val among the assets with lock mode, whatever their gender (-1: none):
// EASportsBio.c's next bio level that unlocks something.
s32 FE_CrAP_GetNextUnlockVal(s32 mode, s32 val) {
    int i;
    int nextVal = 999999999;

    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (mode == gpCrAPDB->pAssets[i].gameModeLock_Id) {
            if (gpCrAPDB->pAssets[i].gameModeLock_Value > val
                && gpCrAPDB->pAssets[i].gameModeLock_Value < nextVal) {
                nextVal = gpCrAPDB->pAssets[i].gameModeLock_Value;
            }
        }
    }
    if (nextVal == 999999999) {
        return -1;
    }
    return nextVal;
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
    int assetID;
    int i;
    int j;
    int nAssets = 0;

    for (nSlot = 0; nSlot < CRAP_NUM_ITEM_SLOTS; nSlot++) {
        assetID = FE_CrAP_GetEquippedAsset(nSlot);
        if (assetID >= 0 && nAssets < 64) {
            pBase[nAssets] = assetID;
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

// Copies sponsorship record itemID (FE_CrAP_CollectSponsorshipItems): its sponsor, its bonus and the
// asset's name.
void FE_CrAP_GetSponsorshipItemInfo(int itemID, s16* sponsorID, s32* cashBonus, char* itemName) {
    *sponsorID = gpCrAPSponsorshipItems[itemID].nSponsor;
    *cashBonus = gpCrAPSponsorshipItems[itemID].nBonusCash;
    strcpy(itemName, gpCrAPSponsorshipItems[itemID].szItemName);
}

// Copies a sponsor's brand name ("adidas", "Callaway Golf"...) into name.
void FE_CrAP_GetSponsorName(s16 sponsorID, char* name) {
    strcpy(name, gCrAPSponsorNames[sponsorID]);
}

// Counts a category's assets offered for the current gender: the locked ones (FE_CrAP_IsItemLocked), the
// owned ones (aAssetOwned), those with their aAssetNew bit set and all of them.
void FE_CrAP_GetCategoryInfo(s16 category, s32* numLocked, s32* numOwned, s32* numNew, s32* numTotal) {
    int i;
    SaveProfile* pProfile = FE_GetCurrentProfile();

    *numLocked = 0;
    *numOwned = 0;
    *numNew = 0;
    *numTotal = 0;
    for (i = 0; i < gpCrAPDB->nAssets; i++) {
        if (category == gpCrAPDB->pAssets[i].category
            && FE_IsValidCurrentGender(gpCrAPDB->pAssets[i].gender)) {
            if (BitArray_TestBit(pProfile->aAssetOwned, i)) {
                *numOwned += 1;
            }
            if (BitArray_TestBit(pProfile->aAssetNew, i)) {
                *numNew += 1;
            }
            if (FE_CrAP_IsItemLocked(i, pProfile)) {
                *numLocked += 1;
            }
            *numTotal += 1;
        }
    }
}

// Takes the asset in the profile's slot iSlot off the golfer being edited.
void FE_CrAP_UnequipSlot(s16 iSlot) {
    int assetNum;

    if (gpCrAPState->pShown == NULL || gpCrAPState->pShown->pChar == NULL) {
        return;
    }
    assetNum = FE_CrAP_GetEquippedAsset(iSlot);
    if (assetNum >= 0) {
        FE_CrAP_TurnOffAsset(FE_CrAP_GetAssetFromAssetIndex(assetNum));
    }
}

s16 FE_CrAP_GetCategoryFromAssetID(int assetID) {
    return gpCrAPDB->pAssets[assetID].category;
}

// An asset's level, as FE_CrAP_GetPartLevelFromAssetIndex returns it; level 0 assets are owned from the
// start. No range check on assetID.
int FE_CrAP_GetLevelFromAssetID(int assetID) {
    return gpCrAPDB->pAssets[assetID].level;
}

// Copies the name of an asset's subcategory into subcatName.
void FE_CrAP_GetSubcategoryNameFromAssetID(int assetID, char* subcatName) {
    strcpy(subcatName, gpCrAPDB->pStrings + gpCrAPDB->pAssets[assetID].subCategorySymbolNdx);
}

// Copies an asset's name into assetName.
void FE_CrAP_GetAssetNameFromAssetID(int assetID, char* assetName) {
    strcpy(assetName, gpCrAPDB->pAssets[assetID].szName);
}

// Whether picking the equipped asset again takes it off (FE_CrAPMessages): yes for animations and the
// assets of slots 2 and 4..14, no for the other slots.
u8 FE_CrAP_IsAssetRemovable(int assetID) {
    s16 itemSlot = FE_CrAP_GetAssetFromAssetIndex(assetID)->itemSlot;

    if (FE_CrAP_GetCategoryFromAssetID(assetID) == CRAP_CATEGORY_ANIMATIONS) {
        return 1;
    }
    switch (itemSlot) {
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
