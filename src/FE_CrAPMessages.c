// FE_CrAPMessages.c: the Create-A-Player menus' message handlers. The menus send each one by its number
// through the front end's message table (FE_MessageTable.c), with arguments and results as MsgArgs. They name
// an asset as FE_CrAPDB.c does: by its category, its subcategory's index and its entry number there.

#include "engine.h"
#include "pad.h"
#include "camera.h"
#include "frontend/fe.h"
#include "game/frontend.h"
#include "charstate.h"
#include "game.h"
#include "core/gameaudio.h"

// The details of the created golfer that menu messages 453 and 454 set and get.
enum {
    CRAP_GOLFER_INFO_NAME = 0,
    CRAP_GOLFER_INFO_GENDER = 1,
    CRAP_GOLFER_INFO_DATE = 2,
    CRAP_GOLFER_INFO_LEFT_HANDED = 3
};

#define NUM_NEW_ITEM_LINES 5    // the lines of text of menu message 507
#define LOGO_BLANK_COLOR 0x1C   // the palette color that fills a new logo

// Menu message 381: how many entries subcategory pArgs[1] of category pArgs[0] has for the current gender.
void GM_vGetNumCrAPItems(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(pArgs[0].i, pArgs[1].i);
}

// Menu message 382: number pArgs[3] of the six that entry pArgs[2] of subcategory pArgs[1] of category
// pArgs[0] holds for the menus (FE_CrAP_GetPartValue); 0 when there is no such entry.
void GM_vGetCrAPItemValue(MsgArg* pArgs, MsgArg* pResult) {
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int numEntries = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(category, subCategory);
    int itemID = pArgs[2].i;
    int nValue = pArgs[3].i;

    if (itemID < 0 || itemID >= numEntries) {
        pResult->i = 0;
    } else {
        pResult->i = FE_CrAP_GetPartValue(category, subCategory, itemID, nValue);
    }
}

// Menu message 383: color pArgs[3] of entry pArgs[2] of subcategory pArgs[1] of category pArgs[0]
// (FE_CrAP_GetPartColorRGBA), as red, green, blue and alpha 0..255 into *pArgs[4..7]; opaque red when there
// is no such entry.
void GM_vGetCrAPItemColor(MsgArg* pArgs, MsgArg* pResult) {
    u8 aColor[4];
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int numEntries = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(category, subCategory);
    int itemID = pArgs[2].i;
    int nColor = pArgs[3].i;

    if (itemID < 0 || itemID >= numEntries || numEntries == 0) {
        *(s32*)pArgs[4].p = 0xFF;
        *(s32*)pArgs[5].p = 0;
        *(s32*)pArgs[6].p = 0;
        *(s32*)pArgs[7].p = 0xFF;
    } else {
        FE_CrAP_GetPartColorRGBA(category, subCategory, itemID, nColor, aColor);
        *(s32*)pArgs[4].p = aColor[0];
        *(s32*)pArgs[5].p = aColor[1];
        *(s32*)pArgs[6].p = aColor[2];
        *(s32*)pArgs[7].p = aColor[3];
    }
}

// Menu message 404: does nothing.
void GM_vFEMessage404_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 405: does nothing.
void GM_vFEMessage405_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 406: sets slider pArgs[0] of the created golfer to pArgs[1] percent. Once the menu golfer is
// made, its body is reshaped from all the sliders, and the slider's entry of CRAP_CATEGORY_SLIDERS shows the
// change off.
void GM_vSetCRAPSlider(MsgArg* pArgs, MsgArg* pResult) {
    SkinChoices* userCrapInfo = &FE_GetCurrentProfile()->choices;
    int sliderID = pArgs[0].i;
    TCharacter* pChar;

    userCrapInfo->aSliders[sliderID] = pArgs[1].i;
    if (gpCrAPState->pShown == NULL) {
        return;
    }
    pChar = gpCrAPState->pShown->pChar;
    if (pChar == NULL) {
        return;
    }
    CharSlider_UpdateCharacterBasedOnSliderValues(pChar->pSliderDefs, pChar->pSkeleton, pChar->pSkin,
                                                  CRAP_NUM_SLIDERS, userCrapInfo->aSliders,
                                                  &pChar->morphBlend);
    FE_CrAP_TurnOnPart(CRAP_CATEGORY_SLIDERS, 0, sliderID);
}

// Menu message 407: the entry number of what the created golfer wears of category pArgs[0], and for the
// equipment of its subcategory pArgs[1]. It is the asset's place in its own subcategory; 0 when the slot is
// empty or the category has none here (clothes and accessories, for example).
void GM_vGetCRAPItem(MsgArg* pArgs, MsgArg* pResult) {
    s16 category = pArgs[0].i;
    s32 subCategory = pArgs[1].i;
    s32 result;                 // the asset's ID, then its entry number
    s16 eSlot;

    switch (category) {
    case CRAP_CATEGORY_HAIR:
        eSlot = CRAP_SLOT_HAIR;
        break;
    case 4:
        eSlot = 19;
        break;
    case 5:
        eSlot = 18;
        break;
    case 6:
        eSlot = 17;
        break;
    case 9:
        eSlot = 24;
        break;
    case CRAP_CATEGORY_FACE:
        eSlot = CRAP_SLOT_FACE;
        break;
    case CRAP_CATEGORY_HAIR_COLOR:
        eSlot = CRAP_SLOT_HAIR_COLOR;
        break;
    case CRAP_CATEGORY_FACIAL_HAIR_COLOR:
        eSlot = CRAP_SLOT_FACIAL_HAIR_COLOR;
        break;
    case 16:
        eSlot = 20;
        break;
    case 21:
        eSlot = 21;
        break;
    case 11:
        eSlot = 26;
        break;
    case 22:
        eSlot = 15;
        break;
    default:
        eSlot = CRAP_SLOT_NONE;
        break;
    }
    if (category == CRAP_CATEGORY_EQUIPMENT) {
        switch (subCategory) {
        case CRAP_EQUIPMENT_DRIVERS:
            eSlot = CRAP_SLOT_DRIVER;
            break;
        case CRAP_EQUIPMENT_FAIRWAY_WOODS:
            eSlot = CRAP_SLOT_FAIRWAY_WOODS;
            break;
        case CRAP_EQUIPMENT_IRONS:
            eSlot = CRAP_SLOT_IRONS;
            break;
        case CRAP_EQUIPMENT_WEDGES:
            eSlot = CRAP_SLOT_WEDGES;
            break;
        case CRAP_EQUIPMENT_PUTTERS:
            eSlot = CRAP_SLOT_PUTTER;
            break;
        case CRAP_EQUIPMENT_SHAFTS:
            eSlot = CRAP_SLOT_SHAFTS;
            break;
        case CRAP_EQUIPMENT_BALLS:
            eSlot = CRAP_SLOT_BALL;
            break;
        case CRAP_EQUIPMENT_GRIPS:
            eSlot = CRAP_SLOT_GRIPS;
            break;
        }
    }
    if (eSlot == CRAP_SLOT_NONE) {
        pResult->i = 0;
    } else {
        result = FE_CrAP_GetEquippedAsset(eSlot);
        if (result < 0) {
            result = 0;
        } else {
            FE_CrAP_GetCategorySubcategoryAndEntryNumFromAssetID(result, &category, &subCategory, &result);
        }
        pResult->i = result;
    }
}

// Menu message 408: does nothing.
void GM_vFEMessage408_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 409: slider pArgs[0] of the created golfer, in percent.
void GM_vGetCRAPSlider(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    pResult->i = pProfile->choices.aSliders[pArgs[0].i];
}

// Menu message 410: how many different assets subcategory pArgs[1] of category pArgs[0] has for the current
// gender: those of one subcategory that share their first color count once.
void GM_vGetNumCrAPGeometries(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_CrAP_GetNumberUniqueGeometries(pArgs[0].i, pArgs[1].i);
}

// Menu message 411: always answers 0.
void GM_vFEMessage411_Return0(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = 0;
}

// Menu message 412: about entry pArgs[2] of subcategory pArgs[1] of category pArgs[0]: its name into the
// string pArgs[3], and its three color IDs, its sponsor and its level into *pArgs[4..8]. Without such an
// entry the name is "Coming Soon" in the demo setup (SESSION_DEMO_SETUP), else "No Entry Found", and the
// five numbers are 0.
void GM_vGetCrAPItemInfo(MsgArg* pArgs, MsgArg* pResult) {
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int numEntries = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(category, subCategory);
    int itemID = pArgs[2].i;

    if (itemID < 0 || itemID >= numEntries) {
        if (gSession.uFlags & SESSION_DEMO_SETUP) {
            strcpy(((MsgString*)pArgs[3].p)->pStr, "Coming Soon");
        } else {
            strcpy(((MsgString*)pArgs[3].p)->pStr, "No Entry Found");
        }
        *(s32*)pArgs[4].p = 0;
        *(s32*)pArgs[5].p = 0;
        *(s32*)pArgs[6].p = 0;
        *(s32*)pArgs[7].p = 0;
        *(s32*)pArgs[8].p = 0;
    } else {
        strcpy(((MsgString*)pArgs[3].p)->pStr, FE_CrAP_GetPartName(category, subCategory, itemID));
        *(s32*)pArgs[4].p = FE_CrAP_GetPartColor1(category, subCategory, itemID);
        *(s32*)pArgs[5].p = FE_CrAP_GetPartColor2(category, subCategory, itemID);
        *(s32*)pArgs[6].p = FE_CrAP_GetPartColor3(category, subCategory, itemID);
        *(s32*)pArgs[7].p = FE_CrAP_GetPartSponsor(category, subCategory, itemID);
        *(s32*)pArgs[8].p = FE_CrAP_GetPartLevel(category, subCategory, itemID);
    }
}

// Menu message 451: the two attributes that entry pArgs[2] of subcategory pArgs[1] of category pArgs[0]
// raises (-1: none) and the tier it raises each to: the first into *pArgs[3] and *pArgs[4], the second into
// *pArgs[5] and *pArgs[6]. All 0 when there is no such entry.
void GM_vGetCrAPItemAttributes(MsgArg* pArgs, MsgArg* pResult) {
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int numEntries = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(category, subCategory);
    int itemID = pArgs[2].i;

    if (itemID < 0 || itemID >= numEntries) {
        *(s32*)pArgs[3].p = 0;
        *(s32*)pArgs[4].p = 0;
        *(s32*)pArgs[5].p = 0;
        *(s32*)pArgs[6].p = 0;
    } else {
        *(s32*)pArgs[3].p = FE_CrAP_GetPartAttributeUpgrade1(category, subCategory, itemID);
        *(s32*)pArgs[4].p = FE_CrAP_GetPartAttributeModifier1(category, subCategory, itemID);
        *(s32*)pArgs[5].p = FE_CrAP_GetPartAttributeUpgrade2(category, subCategory, itemID);
        *(s32*)pArgs[6].p = FE_CrAP_GetPartAttributeModifier2(category, subCategory, itemID);
    }
}

// Menu message 452: about entry pArgs[2] of subcategory pArgs[1] of category pArgs[0]: its full price, its
// sale price, how it is unlocked (an FE_eCrAP_LockMode) and the number that goes with that, into
// *pArgs[3..6]. All 0 when there is no such entry.
void GM_vGetCrAPItemPriceAndLock(MsgArg* pArgs, MsgArg* pResult) {
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int numEntries = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(category, subCategory);
    int itemID = pArgs[2].i;

    if (itemID < 0 || itemID >= numEntries) {
        *(s32*)pArgs[3].p = 0;
        *(s32*)pArgs[4].p = 0;
        *(s32*)pArgs[5].p = 0;
        *(s32*)pArgs[6].p = 0;
    } else {
        *(s32*)pArgs[3].p = FE_CrAP_GetPartRetailPrice(category, subCategory, itemID);
        *(s32*)pArgs[4].p = FE_CrAP_GetPartSalePrice(category, subCategory, itemID);
        *(s32*)pArgs[5].p = FE_CrAP_GetPartGMLockID(category, subCategory, itemID);
        *(s32*)pArgs[6].p = FE_CrAP_GetPartGMLockVal(category, subCategory, itemID);
    }
}

// Menu message 413: picks entry pArgs[2] of subcategory pArgs[1] of category pArgs[0] for the created
// golfer. What is worn and can come off is taken off; anything else goes to FE_CrAP_TurnOnPart, which puts
// it on, or takes an animation that is in the profile's list out of it. Then the tiers the golfer's
// equipment raises its attributes to are worked out again, except after a logo.
void GM_vCRAPTryOnItem(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int itemID = pArgs[2].i;
    int assetID;

    if (category == CRAP_CATEGORY_LOGOS) {
        FE_CrAP_TurnOnPart(category, subCategory, itemID);
        return;
    }
    assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategory, itemID);
    if (assetID != -1) {
        if (FE_CrAP_IsAssetEquipped(FE_CrAP_GetAssetFromAssetIndex(assetID))
            && FE_CrAP_IsAssetRemovable(assetID)) {
            FE_CrAP_TurnOffPart(category, subCategory, itemID);
        } else {
            FE_CrAP_TurnOnPart(category, subCategory, itemID);
        }
        FE_CrAP_UpdateUserAttributeMods(pProfile);
    }
}

// Menu message 760: picks an entry as GM_vCRAPTryOnItem does, with the same arguments, but leaves the
// golfer's attribute tiers alone. GM_vRestoreAfterPreview puts back what it replaced.
void GM_vPreviewItem(MsgArg* pArgs, MsgArg* pResult) {
    s16 category;
    int subCategory;
    int itemID;
    int assetID;

    FE_GetCurrentProfile();
    category = pArgs[0].i;
    subCategory = pArgs[1].i;
    itemID = pArgs[2].i;
    if (category == CRAP_CATEGORY_LOGOS) {
        FE_CrAP_TurnOnPart(category, subCategory, itemID);
        return;
    }
    assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategory, itemID);
    if (assetID != -1) {
        if (FE_CrAP_IsAssetEquipped(FE_CrAP_GetAssetFromAssetIndex(assetID))
            && FE_CrAP_IsAssetRemovable(assetID)) {
            FE_CrAP_TurnOffPart(category, subCategory, itemID);
            return;
        }
        FE_CrAP_TurnOnPart(category, subCategory, itemID);
    }
}

// Menu message 441: how many subcategories category pArgs[0] has, the one that lists them all included.
void GM_vGetNumCrAPSubcategories(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_CrAP_GetNumberOfSubcategoryIndicesForCategory(pArgs[0].i);
}

// Menu message 453: sets the created golfer's detail pArgs[0], a CRAP_GOLFER_INFO value: the name, which is
// also the profile's, from the string pArgs[1]; the others from pArgs[2], the date packed as FE_DateToInt
// packs it. The gender becomes the database's current one too.
void GM_vSetCrAPGolferInfo(MsgArg* pArgs, MsgArg* pResult) {
    int nMonth;
    int nDay;
    int nYear;
    SaveProfile* pProfile = FE_GetCurrentProfile();

    switch (pArgs[0].i) {
    case CRAP_GOLFER_INFO_NAME:
        UserInfo_SetUserName(pProfile, ((MsgString*)pArgs[1].p)->pStr);
        break;
    case CRAP_GOLFER_INFO_GENDER:
        pProfile->choices.nGender = pArgs[2].i;
        FE_CrAP_SetCurrentGender(pProfile->choices.nGender);
        break;
    case CRAP_GOLFER_INFO_DATE:
        FE_IntToDate(pArgs[2].i, &nMonth, &nDay, &nYear);
        pProfile->nDateDay = nDay;
        pProfile->nDateMonth = nMonth;
        pProfile->nDateYear = nYear;
        break;
    case CRAP_GOLFER_INFO_LEFT_HANDED:
        pProfile->choices.bLeftHanded = pArgs[2].i;
        break;
    }
}

// Menu message 454: the created golfer's detail pArgs[0], as GM_vSetCrAPGolferInfo sets it: the name into
// the string pArgs[1], the others into *pArgs[2].
void GM_vGetCrAPGolferInfo(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();

    switch (pArgs[0].i) {
    case CRAP_GOLFER_INFO_NAME:
        strcpy(((MsgString*)pArgs[1].p)->pStr, pProfile->szName);
        break;
    case CRAP_GOLFER_INFO_GENDER:
        *(s32*)pArgs[2].p = (s8)pProfile->choices.nGender;
        break;
    case CRAP_GOLFER_INFO_DATE:
        *(s32*)pArgs[2].p = FE_DateToInt(pProfile->nDateMonth, pProfile->nDateDay, pProfile->nDateYear);
        break;
    case CRAP_GOLFER_INFO_LEFT_HANDED:
        *(s32*)pArgs[2].p = pProfile->choices.bLeftHanded;
        break;
    }
}

// Menu message 457: has the menus work on their own copy of the profile (pArgs[0] 1) or on the player slot's
// saved one (0); FE_GetCurrentProfile gives the one in use.
void GM_vSetUseProfileCopy(MsgArg* pArgs, MsgArg* pResult) {
    gpFEProfile->bCopy = pArgs[0].i;
}

// Menu message 460: whether entry pArgs[2] of subcategory pArgs[1] of category pArgs[0] is still locked for
// the profile; nothing is in the demo setup (SESSION_DEMO_SETUP).
void GM_vIsCrAPItemLocked(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int itemID = pArgs[2].i;

    if (gSession.uFlags & SESSION_DEMO_SETUP) {
        pResult->i = 0;
    } else {
        pResult->i = FE_CrAP_IsItemLocked(
                FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategory,
                                                                                itemID),
                pProfile);
    }
}

// Menu message 461: whether the profile owns entry pArgs[2] of subcategory pArgs[1] of category pArgs[0].
void GM_vIsCrAPItemOwned(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    int assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(pArgs[0].i, pArgs[1].i,
                                                                                  pArgs[2].i);
    pResult->i = BitArray_TestBit(pProfile->aAssetOwned, assetID);
}

// Menu message 462: buys entry pArgs[2] of subcategory pArgs[1] of category pArgs[0]. The price pArgs[3]
// comes off the profile's money, with no check that it is there, and the golfer puts the asset on; then the
// tiers the equipment raises its attributes to are worked out again.
void GM_vPurchaseCrAPItem(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int itemID = pArgs[2].i;
    s32 cost = pArgs[3].i;
    int assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategory,
                                                                                  itemID);

    pProfile->nCurrentCash -= cost;
    BitArray_SetBit(pProfile->aAssetOwned, assetID);
    FE_CrAP_TurnOnPart(category, subCategory, itemID);
    FE_CrAP_UpdateUserAttributeMods(pProfile);
}

// Menu message 470: whether the created golfer wears any asset of category pArgs[0].
void GM_vIsCrAPCategoryWorn(MsgArg* pArgs, MsgArg* pResult) {
    FE_GetCurrentProfile();
    if (FE_CrAP_GetFirstEquippedIndexForCategory(pArgs[0].i) >= 0) {
        pResult->i = 1;
        return;
    }
    pResult->i = 0;
}

// Menu message 474: whether the created golfer uses entry pArgs[2] of subcategory pArgs[1] of category
// pArgs[0]: an animation is in the profile's list for its subcategory, anything else is worn.
void GM_vIsCrAPItemEquipped(MsgArg* pArgs, MsgArg* pResult) {
    char szName[16];
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int itemID = pArgs[2].i;

    FE_CrAP_GetSubCategoryIDForCategoryAndSubcategoryIndex(category, subCategory);
    if (category == CRAP_CATEGORY_ANIMATIONS) {
        FE_CrAP_GetPartVariantName(category, subCategory, itemID, szName);
        pResult->i = FE_CrAP_IsCustomAnimationSelected(pProfile, subCategory, szName);
    } else {
        pResult->i = FE_CrAP_IsItemEquipped(category, subCategory, itemID);
    }
}

// Menu message 475: today's sale items of sale category pArgs[0] (CRAP_SALE_*) for the current gender. They
// are all of one asset category, which goes into *pArgs[1], and their five entry numbers go into
// *pArgs[2..6] (-1: none). GM_vGetCrAPSaleSubcategories gives their subcategories.
void GM_vGetCrAPSaleItems(MsgArg* pArgs, MsgArg* pResult) {
    int saleID = FE_GetSaleIDFromSaleCategory(pArgs[0].i);
    s8 gender = FE_CrAP_GetCurrentGender();

    *(s32*)pArgs[1].p = gpFEProfile->aSaleAssetCategories[gender][saleID];
    *(s32*)pArgs[2].p = gpFEProfile->aSaleEntryNums[gender][saleID][0];
    *(s32*)pArgs[3].p = gpFEProfile->aSaleEntryNums[gender][saleID][1];
    *(s32*)pArgs[4].p = gpFEProfile->aSaleEntryNums[gender][saleID][2];
    *(s32*)pArgs[5].p = gpFEProfile->aSaleEntryNums[gender][saleID][3];
    *(s32*)pArgs[6].p = gpFEProfile->aSaleEntryNums[gender][saleID][4];
}

// Menu message 476: the subcategories of the five sale items that GM_vGetCrAPSaleItems gives for sale
// category pArgs[0], into *pArgs[1..5] (-1: none).
void GM_vGetCrAPSaleSubcategories(MsgArg* pArgs, MsgArg* pResult) {
    int saleID = FE_GetSaleIDFromSaleCategory(pArgs[0].i);
    s8 gender = FE_CrAP_GetCurrentGender();

    *(s32*)pArgs[1].p = gpFEProfile->aSaleSubcategories[gender][saleID][0];
    *(s32*)pArgs[2].p = gpFEProfile->aSaleSubcategories[gender][saleID][1];
    *(s32*)pArgs[3].p = gpFEProfile->aSaleSubcategories[gender][saleID][2];
    *(s32*)pArgs[4].p = gpFEProfile->aSaleSubcategories[gender][saleID][3];
    *(s32*)pArgs[5].p = gpFEProfile->aSaleSubcategories[gender][saleID][4];
}

// Menu message 477: whether entry pArgs[2] of subcategory pArgs[1] of category pArgs[0] is one of today's
// sale items for the current gender. Only the categories below are ever on sale.
void GM_vIsCrAPItemOnSale(MsgArg* pArgs, MsgArg* pResult) {
    int i;
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int itemID = pArgs[2].i;
    s8 gender = FE_CrAP_GetCurrentGender();
    int assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategory,
                                                                                  itemID);
    int saleCategory;
    int saleID;

    switch (category) {
    case CRAP_CATEGORY_HEADWEAR:
    case CRAP_CATEGORY_SHIRTS:
    case CRAP_CATEGORY_PANTS:
    case CRAP_CATEGORY_SHOES:
        saleCategory = CRAP_SALE_CLOTHES;
        break;
    case CRAP_CATEGORY_EYEWEAR:
    case CRAP_CATEGORY_JEWELRY:
    case CRAP_CATEGORY_MISC:
        saleCategory = CRAP_SALE_ACCESSORIES;
        break;
    case CRAP_CATEGORY_EQUIPMENT:
        saleCategory = CRAP_SALE_CLUBS;
        break;
    default:
        pResult->i = 0;
        return;
    }
    saleID = FE_GetSaleIDFromSaleCategory(saleCategory);
    if (gpFEProfile->aSaleAssetCategories[gender][saleID] != category) {
        pResult->i = 0;
        return;
    }
    for (i = 0; i < CRAP_NUM_SALE_ITEMS; i++) {
        if (assetID
            == FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(
                    gpFEProfile->aSaleAssetCategories[gender][saleID],
                    gpFEProfile->aSaleSubcategories[gender][saleID][i],
                    gpFEProfile->aSaleEntryNums[gender][saleID][i])) {
            pResult->i = 1;
            return;
        }
    }
    pResult->i = 0;
}

// Menu message 489: has the logo editor work on the profile's logo pArgs[0], from 0.
void GM_vSelectLogo(MsgArg* pArgs, MsgArg* pResult) {
    FE_LogoDesign_SetCurrentLogoNumber(pArgs[0].i);
}

// Menu message 490: has the logo editor work in the square shape (pArgs[0] LOGO_SQUARE) or the rectangular
// one (anything else). The logo's own shape stays as it is; GM_vSetLogoShape sets both.
void GM_vSetLogoEditorShape(MsgArg* pArgs, MsgArg* pResult) {
    if (pArgs[0].i == LOGO_SQUARE) {
        FE_LogoDesign_SetCurrentLogoMode(LOGO_SQUARE);
        return;
    }
    FE_LogoDesign_SetCurrentLogoMode(LOGO_RECT);
}

// Menu message 491: color pArgs[0] of the logo palette, as red, green, blue and alpha into *pArgs[1..4]
// (FE_LogoDesign_GetClutEntry).
void GM_vGetLogoPaletteColor(MsgArg* pArgs, MsgArg* pResult) {
    FE_LogoDesign_GetClutEntry(pArgs[0].i, pArgs[1].p, pArgs[2].p, pArgs[3].p, pArgs[4].p);
}

// Menu message 492: replaces the logo being edited with a ready-made one, the texture the string pArgs[0]
// names; nothing happens when that texture is not loaded.
void GM_vLoadLogoFromTexture(MsgArg* pArgs, MsgArg* pResult) {
    char szName[32] = "";

    strcpy(szName, ((MsgString*)pArgs[0].p)->pStr);
    FE_LogoDesign_SetLogoToPremadeTexture(szName);
}

// Menu message 493: marks the logo being edited changed, which has it copied into its texture again.
void GM_vMarkLogoChanged(MsgArg* pArgs, MsgArg* pResult) {
    FE_LogoDesign_RefreshLogo();
}

// Menu message 494: paints the pixel at x pArgs[0], y pArgs[1] of the logo being edited in palette color
// pArgs[2].
void GM_vSetLogoPixel(MsgArg* pArgs, MsgArg* pResult) {
    FE_LogoDesign_SetPixel(pArgs[0].i, pArgs[1].i, pArgs[2].i);
}

// Menu message 498: checks every asset's lock again. Each one the current gender can use that was locked and
// no longer is counts as new from now on; the result is how many there are.
void GM_vCheckCrAPUnlocks(MsgArg* pArgs, MsgArg* pResult) {
    u32 aWasLocked[CRAP_NUM_ASSET_WORDS];
    int nUnlocked = 0;
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32 nAssets = FE_CrAP_GetNumEntriesInCrAPDB();
    int i;

    BitArray_ClearArray(aWasLocked, CRAP_MAX_ASSETS);
    for (i = 0; i < nAssets; i++) {
        if (BitArray_TestBit(pProfile->aAssetLocked, i)) {
            BitArray_SetBit(aWasLocked, i);
        } else {
            BitArray_ClearBit(aWasLocked, i);
        }
    }
    FE_CrAP_SetupLockedAssets(pProfile);
    for (i = 0; i < nAssets; i++) {
        if (!BitArray_TestBit(pProfile->aAssetLocked, i) && BitArray_TestBit(aWasLocked, i)) {
            if (FE_IsValidCurrentGender(FE_CrAP_GetAssetGender(i))) {
                nUnlocked++;
                BitArray_SetBit(pProfile->aAssetNew, i);
            }
        }
    }
    pResult->i = nUnlocked;
}

// Menu message 499: whether entry pArgs[2] of subcategory pArgs[1] of category pArgs[0] is newly unlocked
// (GM_vCheckCrAPUnlocks).
void GM_vIsCrAPItemNew(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    int assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(pArgs[0].i, pArgs[1].i,
                                                                                  pArgs[2].i);
    pResult->i = BitArray_TestBit(pProfile->aAssetNew, assetID);
}

// Menu message 500: marks entry pArgs[2] of subcategory pArgs[1] of category pArgs[0], if it is newly
// unlocked: GM_vClearMarkedNewCrAPItems then ends its being new.
void GM_vMarkNewCrAPItem(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    int assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(pArgs[0].i, pArgs[1].i,
                                                                                  pArgs[2].i);
    if (BitArray_TestBit(pProfile->aAssetNew, assetID)) {
        BitArray_SetBit(pProfile->aAssetMarkedNew, assetID);
    }
}

// Menu message 501: the new assets that GM_vMarkNewCrAPItem marked are no longer new, and lose their mark.
void GM_vClearMarkedNewCrAPItems(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32 nAssets = FE_CrAP_GetNumEntriesInCrAPDB();
    u32 i;

    for (i = 0; i < nAssets; i++) {
        if (BitArray_TestBit(pProfile->aAssetNew, i) && BitArray_TestBit(pProfile->aAssetMarkedNew, i)) {
            BitArray_ClearBit(pProfile->aAssetNew, i);
            BitArray_ClearBit(pProfile->aAssetMarkedNew, i);
        }
    }
}

// Menu message 502: whether the A button is held on any controller.
void GM_vIsAnyPadHoldingA(MsgArg* pArgs, MsgArg* pResult) {
    int i;

    for (i = 0; i < INPUT_NUM_PADS; i++) {
        if (Input_bDoesPadExist(i) && (Input_ReadControlPad(i) & PAD_BUTTON_A << 16)) {
            pResult->i = 1;
            return;
        }
    }
    pResult->i = 0;
}

// Menu message 557: whether controller pArgs[0] holds the D-pad (or the main stick, while it stands in for
// it: Input_vEmulateDPad) up, down, left and right, into *pArgs[1..4]. They are left alone when there is no
// such controller.
void GM_vGetDPadHeld(MsgArg* pArgs, MsgArg* pResult) {
    int joyPad = pArgs[0].i;
    s32* pUp = pArgs[1].p;
    s32* pDown = pArgs[2].p;
    s32* pLeft = pArgs[3].p;
    s32* pRight = pArgs[4].p;

    if (Input_bDoesPadExist(joyPad)) {
        if (Input_ReadControlPad(joyPad) & PAD_BUTTON_UP << 16) {
            *pUp = 1;
        } else {
            *pUp = 0;
        }
        if (Input_ReadControlPad(joyPad) & PAD_BUTTON_DOWN << 16) {
            *pDown = 1;
        } else {
            *pDown = 0;
        }
        if (Input_ReadControlPad(joyPad) & PAD_BUTTON_LEFT << 16) {
            *pLeft = 1;
        } else {
            *pLeft = 0;
        }
        if (Input_ReadControlPad(joyPad) & PAD_BUTTON_RIGHT << 16) {
            *pRight = 1;
        } else {
            *pRight = 0;
        }
    }
}

// Menu message 503: sets (pArgs[1] nonzero) or clears bit pArgs[0] (a USERFLAG_*) of the profile's flags.
void GM_vSetProfileFlag(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32 bSet = pArgs[1].i;
    s32 flagType = pArgs[0].i;

    if (bSet) {
        BitArray_SetBit(pProfile->aUserFlags, flagType);
    } else {
        BitArray_ClearBit(pProfile->aUserFlags, flagType);
    }
}

// Menu message 504: whether bit pArgs[0] (a USERFLAG_*) of the profile's flags is set.
void GM_vGetProfileFlag(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    pResult->i = BitArray_TestBit(pProfile->aUserFlags, pArgs[0].i);
}

// Menu message 507: names the newly unlocked assets the current gender can use, a line each in the strings
// pArgs[0..4]; lines left over are " ". When there are too many for that, the lines name their subcategories
// instead, and when those are too many as well the last one is "And more...".
void GM_vGetNewCrAPItemsText(MsgArg* pArgs, MsgArg* pResult) {
    char aNames[NUM_NEW_ITEM_LINES][64];
    char aSubCategories[NUM_NEW_ITEM_LINES][64];
    char szSubCategory[64];
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32 nAssets = FE_CrAP_GetNumEntriesInCrAPDB();
    int nNames = 0;
    int nSubCategories = 0;
    int i;
    int j;
    u8 bFound;

    for (i = 0; i < NUM_NEW_ITEM_LINES; i++) {
        strcpy(aNames[i], " ");
        strcpy(aSubCategories[i], " ");
    }
    for (i = 0; i < nAssets; i++) {
        if (BitArray_TestBit(pProfile->aAssetNew, i) && FE_IsValidCurrentGender(FE_CrAP_GetAssetGender(i))) {
            FE_CrAP_GetSubcategoryNameFromAssetID(i, szSubCategory);
            if (nSubCategories < NUM_NEW_ITEM_LINES) {
                bFound = 0;
                for (j = 0; j < nSubCategories; j++) {
                    if (strcmp(szSubCategory, aSubCategories[j]) == 0) {
                        bFound = 1;
                    }
                }
                if (!bFound) {
                    strcpy(aSubCategories[nSubCategories], szSubCategory);
                    nSubCategories++;
                }
            } else if (nSubCategories == NUM_NEW_ITEM_LINES) {
                bFound = 0;
                for (j = 0; j < nSubCategories; j++) {
                    if (strcmp(szSubCategory, aSubCategories[j]) == 0) {
                        bFound = 1;
                    }
                }
                if (!bFound) {
                    strcpy(aSubCategories[NUM_NEW_ITEM_LINES - 1], "And more...");
                    nSubCategories++;
                }
            }
            if (nNames < NUM_NEW_ITEM_LINES) {
                FE_CrAP_GetAssetNameFromAssetID(i, aNames[nNames]);
            }
            nNames++;
        }
    }
    if (nNames <= NUM_NEW_ITEM_LINES) {
        for (i = 0; i < NUM_NEW_ITEM_LINES; i++) {
            strcpy(((MsgString*)pArgs[i].p)->pStr, aNames[i]);
        }
    } else {
        for (i = 0; i < NUM_NEW_ITEM_LINES; i++) {
            strcpy(((MsgString*)pArgs[i].p)->pStr, aSubCategories[i]);
        }
    }
}

// Menu message 509: today's date by the console's clock: the month, day and year into *pArgs[0..2].
void GM_vGetTodaysDate(MsgArg* pArgs, MsgArg* pResult) {
    s32 nMonth;
    s32 nDay;
    s32 nYear;
    s32 nHour;
    s32 nMinute;
    s32 nSecond;
    s32 nMsec;

    RTClock_GetCurrentTime(&nMonth, &nDay, &nYear, &nHour, &nMinute, &nSecond, &nMsec);
    *(s32*)pArgs[0].p = nMonth;
    *(s32*)pArgs[1].p = nDay;
    *(s32*)pArgs[2].p = nYear;
}

// Menu message 512: a random whole number from 1 to 99, as a float.
void GM_vGetRandom1To99(MsgArg* pArgs, MsgArg* pResult) {
    u32 nRandom = 0;

    while (nRandom == 0) {
        nRandom = (u32)(100.0f * Misc_RandFuncg(RANDOM_GAME)) % 100;
    }
    pResult->f = nRandom;
}

// Menu message 513: the name of the logo being edited, into the string pArgs[1]. The result is whether the
// logo has been made and kept (GM_vSaveLogo).
void GM_vGetLogoName(MsgArg* pArgs, MsgArg* pResult) {
    LogoRecord* pLogo = FE_LogoDesign_GetCurrentLogo();
    strcpy(((MsgString*)pArgs[1].p)->pStr, pLogo->szName);
    pResult->i = pLogo->bSaved;
}

// Menu message 514: names the logo being edited after the string pArgs[1].
void GM_vSetLogoName(MsgArg* pArgs, MsgArg* pResult) {
    strcpy(FE_LogoDesign_GetCurrentLogo()->szName, ((MsgString*)pArgs[1].p)->pStr);
}

// Menu message 621: whether the profile's logo pArgs[0], from 0, has been made and kept (GM_vSaveLogo).
void GM_vIsProfileLogoMade(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    pResult->i = pProfile->choices.aLogo[pArgs[0].i].bSaved;
}

// Menu message 622: keeps the logo being created: the menus' copy, now marked made, replaces the profile's
// logo that the editor is on, and the editor goes back to working on the profile's.
void GM_vSaveLogo(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32 currLogo = FE_LogoDesign_GetCurrentLogoNumber();

    gpFEProfile->logoCopy.bSaved = 1;
    Mem_cpy(&pProfile->choices.aLogo[currLogo], &gpFEProfile->logoCopy, sizeof(LogoRecord));
    gpFEProfile->bEditingCopy = 0;
}

// Menu message 515: the tier that golfer pArgs[0]'s equipment raises attribute pArgs[1] to. A created
// golfer's comes from what is worn (FE_CrAP_UpdateUserAttributeMods).
void GM_vGetGolferAttributeTier(MsgArg* pArgs, MsgArg* pResult) {
    GolferData_t* pRecord = FE_spGetGolfer(pArgs[0].i);
    pResult->i = pRecord->modLevel[pArgs[1].i];
}

// Menu message 527: the name of subcategory pArgs[1] of category pArgs[0], into the string pArgs[2]; "All
// Headwear" and the like for the one that lists them all.
void GM_vGetCrAPSubcategoryName(MsgArg* pArgs, MsgArg* pResult) {
    FE_CrAP_GetSubCategoryNameForCategoryAndSubcategoryIndex(pArgs[0].i, pArgs[1].i,
                                                             ((MsgString*)pArgs[2].p)->pStr);
}

// Menu message 528: the name of the color whose ID is pArgs[0], as GM_vGetCrAPItemInfo gives it, into the
// string pArgs[1]; empty for the color "NONE", and left alone for ID -1.
void GM_vGetCrAPColorName(MsgArg* pArgs, MsgArg* pResult) {
    FE_CrAP_GetColorNameFromID(pArgs[0].i, ((MsgString*)pArgs[1].p)->pStr);
}

// Menu message 529: how entry pArgs[2] of subcategory pArgs[1] of category pArgs[0] is unlocked, into the
// string pArgs[3], which is left alone when there is no such entry or it has no such text.
void GM_vGetCrAPItemUnlockText(MsgArg* pArgs, MsgArg* pResult) {
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int numEntries = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(category, subCategory);
    int itemID = pArgs[2].i;

    if (itemID < 0 || itemID >= numEntries) {
        return;
    }
    FE_CrAP_GetUnlockMessageFrom(category, subCategory, itemID, ((MsgString*)pArgs[3].p)->pStr);
}

// Menu message 534: does nothing.
void GM_vFEMessage534_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 535: sets the shot that the Create-A-Player camera rests on, CRAP_CAMERA_IDLE, _FACE or
// _IDLE_2.
void GM_vSetCrAPCameraIdleState(MsgArg* pArgs, MsgArg* pResult) {
    FE_SetCrAPCameraIdleState(pArgs[0].i);
}

// Menu message 538: whether the menu golfer has been made.
void GM_vHasMenuGolfer(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_HasGolferCharacter();
}

// Menu message 562: whether the menu golfer is loaded and ready to show.
void GM_vIsMenuGolferReady(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_IsGolferReady();
}

// Menu message 687: whether the menu golfer's loader has nothing to do.
void GM_vIsGolferLoaderIdle(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_StreamGetCurrentState() == FESTREAM_IDLE;
}

// Menu message 539: does nothing.
void GM_vFEMessage539_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 542: whether the menus work on their own copy of the profile (GM_vSetUseProfileCopy).
void GM_vGetUseProfileCopy(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gpFEProfile->bCopy;
}

// Menu message 543: starts (pArgs[0] nonzero) or stops creating the profile's logo that the editor is on.
// Starting has the editor work on a copy, until GM_vSaveLogo keeps it: of that logo, or of a blank square
// one named "MyLogo 1" and so on when it has not been made yet. Stopping drops the copy.
void GM_vCRAPCreatingLogo(MsgArg* pArgs, MsgArg* pResult) {
    char logoName[32];
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32 iCreatingLogo = pArgs[0].i;
    s32 currLogo = FE_LogoDesign_GetCurrentLogoNumber();

    if (iCreatingLogo == 0) {
        gpFEProfile->bEditingCopy = 0;
        return;
    }
    if (pProfile->choices.aLogo[currLogo].bSaved) {
        Mem_cpy(&gpFEProfile->logoCopy, &pProfile->choices.aLogo[currLogo], sizeof(LogoRecord));
    } else {
        sprintf(logoName, "MyLogo %d", currLogo + 1);
        strcpy(gpFEProfile->logoCopy.szName, logoName);
        gpFEProfile->logoCopy.bSaved = 0;
        gpFEProfile->logoCopy.nShape = LOGO_SQUARE;
        memset(gpFEProfile->logoCopy.aPixels, LOGO_BLANK_COLOR, sizeof(gpFEProfile->logoCopy.aPixels));
    }
    gpFEProfile->bEditingCopy = 1;
}

// Menu message 583: the same as message 491, GM_vGetLogoPaletteColor.
void GM_vGetLogoPaletteEntry(MsgArg* pArgs, MsgArg* pResult) {
    FE_LogoDesign_GetClutEntry(pArgs[0].i, pArgs[1].p, pArgs[2].p, pArgs[3].p, pArgs[4].p);
}

// Menu message 584: the pixel at x pArgs[0], y pArgs[1] of the logo being edited: its palette color as the
// result, and that color's red, green, blue and alpha into *pArgs[2..5].
void GM_vGetLogoPixel(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_LogoDesign_GetPixelColor(pArgs[0].i, pArgs[1].i, pArgs[2].p, pArgs[3].p, pArgs[4].p,
                                             pArgs[5].p);
}

// Menu message 587: makes the logo being edited square or rectangular (pArgs[1], LOGO_SQUARE or LOGO_RECT),
// and has the editor work in that shape. Any other value goes to the editor alone.
void GM_vSetLogoShape(MsgArg* pArgs, MsgArg* pResult) {
    LogoRecord* pLogo = FE_LogoDesign_GetCurrentLogo();
    s32 nShape = pArgs[1].i;
    switch (nShape) {
    case LOGO_SQUARE:
        pLogo->nShape = LOGO_SQUARE;
        break;
    case LOGO_RECT:
        pLogo->nShape = LOGO_RECT;
        break;
    }
    FE_LogoDesign_SetCurrentLogoMode(nShape);
}

// Menu message 588: the shape of the logo being edited, LOGO_SQUARE or LOGO_RECT.
void GM_vGetLogoShape(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_LogoDesign_GetCurrentLogo()->nShape;
}

// Menu message 609: does nothing.
void GM_vFEMessage609_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 657: lets an asset that is put on start its animation on the menu golfer, and the screen
// switch between the golfer, the clubs and the ball (pArgs[0] 1), or not (0).
void GM_vSetCrAPTriggerAnims(MsgArg* pArgs, MsgArg* pResult) {
    FE_CrAP_SetTriggerAnims(pArgs[0].i);
}

// Menu message 663: starts the menu golfer's next animation at once, and drops the one that is queued.
void GM_vRestartCrAPAnim(MsgArg* pArgs, MsgArg* pResult) {
    FE_RestartCrAPAnim();
}

// Menu message 664: shows what subcategory pArgs[1] of category pArgs[0] is about on the Create-A-Player
// screen: a close-up of the club or the ball for those of the equipment, and the golfer for its shafts and
// grips and for every other category. Nothing changes while GM_vSetCrAPTriggerAnims has the animations off.
void GM_vSetCrAPRenderStateForSubcategory(MsgArg* pArgs, MsgArg* pResult) {
    s32 category = pArgs[0].i;
    s32 subCategory = pArgs[1].i;

    if (category == CRAP_CATEGORY_EQUIPMENT) {
        switch (subCategory) {
        case CRAP_EQUIPMENT_DRIVERS:
        case CRAP_EQUIPMENT_FAIRWAY_WOODS:
        case CRAP_EQUIPMENT_IRONS:
        case CRAP_EQUIPMENT_WEDGES:
        case CRAP_EQUIPMENT_PUTTERS:
            FE_SetCrapRenderState(CRAP_RENDER_CLUBS);
            break;
        case CRAP_EQUIPMENT_BALLS:
            FE_SetCrapRenderState(CRAP_RENDER_BALL);
            break;
        default:
            FE_SetCrapRenderState(CRAP_RENDER_GOLFER);
            break;
        }
    } else {
        FE_SetCrapRenderState(CRAP_RENDER_GOLFER);
    }
}

// Menu message 665: gives the menu golfer a club of equipment subcategory pArgs[0] to hold, a 7-iron for the
// irons; a driver when it is not one of the clubs.
void GM_vSetCrAPClub(MsgArg* pArgs, MsgArg* pResult) {
    switch (pArgs[0].i) {
    case CRAP_EQUIPMENT_DRIVERS:
        FE_SetCrapClub(CLUBCLASS_DRIVER);
        return;
    case CRAP_EQUIPMENT_FAIRWAY_WOODS:
        FE_SetCrapClub(CLUBCLASS_FAIRWAY_WOOD);
        return;
    case CRAP_EQUIPMENT_IRONS:
        FE_SetCrapClub(CLUBCLASS_IRON_7);
        return;
    case CRAP_EQUIPMENT_WEDGES:
        FE_SetCrapClub(CLUBCLASS_WEDGE);
        return;
    case CRAP_EQUIPMENT_PUTTERS:
        FE_SetCrapClub(CLUBCLASS_PUTTER);
        return;
    default:
        FE_SetCrapClub(CLUBCLASS_DRIVER);
        return;
    }
}

// Menu message 685: drops the golfer loaded for the menus, and has one loaded again on every kind of screen
// but CRAP_SCREEN_NO_RELOAD.
void GM_vClearGolferCache(MsgArg* pArgs, MsgArg* pResult) {
    FE_vClearGolferCache();
}

// Menu message 598: does nothing.
void GM_vFEMessage598_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 689: gives the created golfer a random look and random clothes, and leaves the assets'
// animations off. What is worn in the headwear and eyewear slots and in seven more that can be empty (5 to
// 8, 11, 12 and 14) comes off first, and categories 4, 5 and 6 go back to their first entries. The last
// number of most calls below is the chance in percent that the category is left as it is (in the demo setup,
// put on its first entry). The facial hair takes the hair color's entry 95% of the time, and the face is a
// desirable one as often. The shoes are picked a second time, from subcategory 1 or 2.
void GM_vRandomizeCrAPGolfer(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    int nRoll = Misc_RandFunc(RANDOM_GAME) % 100;
    int hairColorItemID;

    Misc_RandFunc(RANDOM_GAME);                       // drawn, not used
    FE_CrAP_SetTriggerAnims(0);
    FE_CrAP_UnequipSlot(CRAP_SLOT_HEADWEAR);
    FE_CrAP_UnequipSlot(5);
    FE_CrAP_UnequipSlot(6);
    FE_CrAP_UnequipSlot(7);
    FE_CrAP_UnequipSlot(8);
    FE_CrAP_UnequipSlot(11);
    FE_CrAP_UnequipSlot(12);
    FE_CrAP_UnequipSlot(CRAP_SLOT_EYEWEAR);
    FE_CrAP_UnequipSlot(14);
    FE_CrAP_TurnOnPart(5, 0, 0);
    FE_CrAP_TurnOnPart(6, 0, 0);
    FE_CrAP_TurnOnPart(4, 0, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_HEADWEAR, 80);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_HAIR, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 4, 80);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 5, 90);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 6, 90);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_SHIRTS, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_PANTS, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_SHOES, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 16, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_JEWELRY, 70);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_MISC, 70);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_EYEWEAR, 70);
    hairColorItemID = FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_HAIR_COLOR, 0);
    if (Misc_RandFunc(RANDOM_GAME) % 100 < 95) {
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0, hairColorItemID);
    } else {
        FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0);
    }
    if (nRoll < 75) {
        FE_CrAP_TurnOnPart(9, 0, Misc_RandFunc(RANDOM_GAME) % 3);
    } else if (nRoll >= 75 && nRoll < 85) {
        Misc_RandFunc(RANDOM_GAME);                   // drawn, not used
        FE_CrAP_TurnOnPart(9, 0, 6);
    } else if (nRoll >= 85 && nRoll < 95) {
        Misc_RandFunc(RANDOM_GAME);                   // drawn, not used
        FE_CrAP_TurnOnPart(9, 0, 4);
    } else {
        Misc_RandFunc(RANDOM_GAME);                   // drawn, not used
        FE_CrAP_TurnOnPart(9, 0, 8);
    }
    FE_CrAP_RandomizeCategoryWithUndesirableTest(CRAP_CATEGORY_FACE, 95);
    FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem(pProfile, CRAP_CATEGORY_SHOES,
                                                    (Misc_RandFunc(RANDOM_GAME) & 1) + 1, 0);
    FE_CrAP_UpdateUserAttributeMods(pProfile);
}

// Menu message 690: gives the created golfer random clothes, as GM_vRandomizeCrAPGolfer does, and leaves the
// rest of the look alone.
void GM_vRandomizeCrAPOutfit(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    FE_CrAP_SetTriggerAnims(0);
    FE_CrAP_UnequipSlot(CRAP_SLOT_HEADWEAR);
    FE_CrAP_UnequipSlot(5);
    FE_CrAP_UnequipSlot(6);
    FE_CrAP_UnequipSlot(7);
    FE_CrAP_UnequipSlot(8);
    FE_CrAP_UnequipSlot(11);
    FE_CrAP_UnequipSlot(12);
    FE_CrAP_UnequipSlot(CRAP_SLOT_EYEWEAR);
    FE_CrAP_UnequipSlot(14);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_HEADWEAR, 80);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_SHIRTS, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_PANTS, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_SHOES, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_JEWELRY, 70);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_MISC, 70);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_EYEWEAR, 70);
    FE_CrAP_RandomizeCrAPCategoryAndSubcategoryItem(pProfile, CRAP_CATEGORY_SHOES,
                                                    (Misc_RandFunc(RANDOM_GAME) & 1) + 1, 0);
    FE_CrAP_UpdateUserAttributeMods(pProfile);
}

// Menu message 547: makes a random created golfer (FE_CrAP_RandomizeAll), with one of UI sounds 11 to 18 and
// the Create-A-Player camera on its idle shot, zoomed out. The assets' animations are left off.
void GM_vRandomizeCrAPGolferInIdleShot(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    CameraController_t* pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());
    Gaud_PlayUISound((Misc_RandFunc(RANDOM_GAME) & 7) + 11);
    FE_ResetCrAPZoom();
    FE_SetCrAPCameraIdleState(CRAP_CAMERA_IDLE);
    GolfCamera_SwitchCrAPCamera(pView, "Crap Idle", gpCrAPState->nCamIdleState, 0, 0, 0);
    FE_CrAP_SetTriggerAnims(0);
    FE_CrAP_RandomizeAll(pProfile);
    FE_CrAP_UpdateUserAttributeMods(pProfile);
}

// Menu message 554: gives the created golfer a random head, with new headwear, eyewear and jewelry too
// (FE_CrAP_RandomizeFace), and puts the Create-A-Player camera on its face shot, zoomed out. The assets'
// animations are left off, and the golfer's attribute tiers are not worked out again.
void GM_vRandomizeCrAPLookInFaceShot(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    CameraController_t* pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());
    FE_ResetCrAPZoom();
    FE_SetCrAPCameraIdleState(CRAP_CAMERA_FACE);
    GolfCamera_SwitchCrAPCamera(pView, "Crap Face", gpCrAPState->nCamIdleState, 0, 0, 0);
    FE_CrAP_SetTriggerAnims(0);
    FE_CrAP_RandomizeFace(pProfile);
}

// Menu message 566: does nothing.
void GM_vFEMessage566_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 711: sells entry pArgs[2] of subcategory pArgs[1] of category pArgs[0] back for a quarter of
// its full price, also when it was bought on sale. Nothing checks that the profile owned it, and a golfer
// who wears it keeps it on.
void GM_vSellCrAPItem(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int itemID = pArgs[2].i;
    int assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(category, subCategory,
                                                                                  itemID);

    pProfile->nCurrentCash += (s32)(0.25f * FE_CrAP_GetPartRetailPrice(category, subCategory, itemID));
    BitArray_ClearBit(pProfile->aAssetOwned, assetID);
}

// Menu message 712: counts the assets of category pArgs[0] that suit the current gender: all of them into
// *pArgs[1], the ones the profile owns into *pArgs[2], the locked ones into *pArgs[3] and the new ones into
// *pArgs[4].
void GM_vGetCrAPCategoryCounts(MsgArg* pArgs, MsgArg* pResult) {
    FE_CrAP_GetCategoryInfo(pArgs[0].i, pArgs[3].p, pArgs[2].p, pArgs[4].p, pArgs[1].p);
}

// Menu message 713: how many of today's sale items of sale category pArgs[0] (CRAP_SALE_*) for the current
// gender the profile owns, into *pArgs[1].
void GM_vGetNumCrAPSaleItemsOwned(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    int i;
    s32* pNumOwned = pArgs[1].p;
    int saleID = FE_GetSaleIDFromSaleCategory(pArgs[0].i);
    s8 gender = FE_CrAP_GetCurrentGender();
    int assetID;

    *pNumOwned = 0;
    for (i = 0; i < CRAP_NUM_SALE_ITEMS; i++) {
        assetID = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(
                gpFEProfile->aSaleAssetCategories[gender][saleID],
                gpFEProfile->aSaleSubcategories[gender][saleID][i],
                gpFEProfile->aSaleEntryNums[gender][saleID][i]);
        if (BitArray_TestBit(pProfile->aAssetOwned, assetID)) {
            (*pNumOwned)++;
        }
    }
}

// Menu message 714: gives the created golfer a random look and leaves the clothes alone. Categories 4, 5, 6
// and 22 go back to their first entries first, and the chances are as in GM_vRandomizeCrAPGolfer. The
// assets' animations are left off, and the golfer's attribute tiers are not worked out again.
void GM_vRandomizeCrAPBody(MsgArg* pArgs, MsgArg* pResult) {
    int nRoll = Misc_RandFunc(RANDOM_GAME) % 100;
    int hairColorItemID;
    SaveProfile* pProfile;

    Misc_RandFunc(RANDOM_GAME);                       // drawn, not used
    pProfile = FE_GetCurrentProfile();
    FE_CrAP_SetTriggerAnims(0);
    FE_CrAP_TurnOnPart(5, 0, 0);
    FE_CrAP_TurnOnPart(6, 0, 0);
    FE_CrAP_TurnOnPart(4, 0, 0);
    FE_CrAP_TurnOnPart(22, 0, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_HAIR, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 4, 80);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 5, 90);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 6, 90);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 16, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 22, 80);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 21, 0);
    FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, 11, 0);
    hairColorItemID = FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_HAIR_COLOR, 0);
    if (Misc_RandFunc(RANDOM_GAME) % 100 < 95) {
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0, hairColorItemID);
    } else {
        FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0);
    }
    if (nRoll < 75) {
        FE_CrAP_TurnOnPart(9, 0, Misc_RandFunc(RANDOM_GAME) % 3);
    } else if (nRoll >= 75 && nRoll < 85) {
        Misc_RandFunc(RANDOM_GAME);                   // drawn, not used
        FE_CrAP_TurnOnPart(9, 0, 6);
    } else if (nRoll >= 85 && nRoll < 95) {
        Misc_RandFunc(RANDOM_GAME);                   // drawn, not used
        FE_CrAP_TurnOnPart(9, 0, 4);
    } else {
        Misc_RandFunc(RANDOM_GAME);                   // drawn, not used
        FE_CrAP_TurnOnPart(9, 0, 8);
    }
    FE_CrAP_RandomizeCategoryWithUndesirableTest(CRAP_CATEGORY_FACE, 95);
}

// Menu message 725: drops the menu golfer's queued animation.
void GM_vClearQueuedCrAPAnim(MsgArg* pArgs, MsgArg* pResult) {
    FE_QueueCrAPAnim(NULL, NULL, 0, 0);
}

// Menu message 728: the entry number in subcategory pArgs[1] of category pArgs[0] of what the created golfer
// wears of it, the first one found; 0 when nothing of it is worn.
void GM_vGetEquippedCrAPItemInSubcategory(MsgArg* pArgs, MsgArg* pResult) {
    s16 category;
    int subCategory;
    s32 result = 0;
    s32 entryNum;
    int assetID;

    category = pArgs[0].i;
    subCategory = pArgs[1].i;
    entryNum = 0;
    if (category >= 0 && category < CRAP_NUM_CATEGORIES
        && (assetID = FE_CrAP_GetFirstEquippedIndexForCategoryAndSubcategory(category, subCategory)) != -1) {
        FE_CrAP_GetEntryNumFromAssetIDCategorySubcategory(assetID, category, subCategory, &entryNum);
        result = entryNum;
    }
    pResult->i = result;
}

// Menu message 730: whether the menu golfer has the animation of entry pArgs[2] of subcategory pArgs[1],
// when category pArgs[0] is the animations; always 1 for any other category, and when no golfer is shown.
void GM_vIsCrAPAnimInGolferLib(MsgArg* pArgs, MsgArg* pResult) {
    char szName[64];
    u8 bFound = 1;
    s16 category = pArgs[0].i;
    int subCategory = pArgs[1].i;
    int itemID = pArgs[2].i;

    if (gpCrAPState->pShown != NULL && category == CRAP_CATEGORY_ANIMATIONS) {
        FE_CrAP_GetPartVariantName(category, subCategory, itemID, szName);
        if (SKALIB_FindClipByName(gpCrAPState->pShown->pChar->pLib, szName) == NULL) {
            bFound = 0;
        }
    }
    pResult->i = bFound;
}

// Menu message 739: where entry pArgs[2] of subcategory pArgs[1] of category pArgs[0] is worn, a
// CRAP_SLOT_*.
void GM_vGetCrAPItemSlot(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_CrAP_GetAssetFromAssetIndex(
            FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(pArgs[0].i, pArgs[1].i,
                    pArgs[2].i))->itemSlot;
}

// Menu message 740: undoes the last asset put on (FE_CrAP_RestoreLastRemovedAsset): what it replaced goes
// back on, or it comes off when it replaced nothing.
void GM_vRestoreAfterPreview(MsgArg* pArgs, MsgArg* pResult) {
    FE_CrAP_RestoreLastRemovedAsset();
}

// Menu message 741: does nothing.
void GM_vFEMessage741_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 756: whether year pArgs[0] is a leap year.
void GM_vIsLeapYear(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = IsLeapYear(pArgs[0].i);
}

// Menu message 757: whether picking entry pArgs[2] of subcategory pArgs[1] of category pArgs[0] while it is
// worn takes it off.
void GM_vIsCrAPItemRemovable(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_CrAP_IsAssetRemovable(
            FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(pArgs[0].i, pArgs[1].i,
                                                                            pArgs[2].i));
}
