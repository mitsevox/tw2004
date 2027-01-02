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
    Character* pChar;

    userCrapInfo->aSliders[sliderID] = pArgs[1].i;
    if (gpCrAPState->pShown == NULL) {
        return;
    }
    pChar = gpCrAPState->pShown->pChar;
    if (pChar == NULL) {
        return;
    }
    CharSlider_UpdateCharacterBasedOnSliderValues(pChar->pSliderDefs, pChar->pModel, pChar->pSkin,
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

// Menu message 475: today's sale items of sale category pArgs[0] (-1 clothes, -2 accessories, -3 equipment)
// for the current gender. They are all of one asset category, which goes into *pArgs[1], and their five entry
// numbers into *pArgs[2..6] (-1: none). GM_vGetCrAPSaleSubcategories gives their subcategories.
void GM_vGetCrAPSaleItems(MsgArg* pArgs, MsgArg* pResult) {
    int saleID = FE_GetSaleIDFromSaleCategory(pArgs[0].i);
    s8 gender = FE_CrAP_GetCurrentGender();

    *(s32*)pArgs[1].p = gpFEProfile->aSalePart[gender][saleID];
    *(s32*)pArgs[2].p = gpFEProfile->aSaleChoice[gender][saleID][0];
    *(s32*)pArgs[3].p = gpFEProfile->aSaleChoice[gender][saleID][1];
    *(s32*)pArgs[4].p = gpFEProfile->aSaleChoice[gender][saleID][2];
    *(s32*)pArgs[5].p = gpFEProfile->aSaleChoice[gender][saleID][3];
    *(s32*)pArgs[6].p = gpFEProfile->aSaleChoice[gender][saleID][4];
}

// Menu message 476: the subcategories of the five sale items that GM_vGetCrAPSaleItems gives for sale
// category pArgs[0], into *pArgs[1..5] (-1: none).
void GM_vGetCrAPSaleSubcategories(MsgArg* pArgs, MsgArg* pResult) {
    int saleID = FE_GetSaleIDFromSaleCategory(pArgs[0].i);
    s8 gender = FE_CrAP_GetCurrentGender();

    *(s32*)pArgs[1].p = gpFEProfile->aSaleEntry[gender][saleID][0];
    *(s32*)pArgs[2].p = gpFEProfile->aSaleEntry[gender][saleID][1];
    *(s32*)pArgs[3].p = gpFEProfile->aSaleEntry[gender][saleID][2];
    *(s32*)pArgs[4].p = gpFEProfile->aSaleEntry[gender][saleID][3];
    *(s32*)pArgs[5].p = gpFEProfile->aSaleEntry[gender][saleID][4];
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
        saleCategory = -1;
        break;
    case CRAP_CATEGORY_EYEWEAR:
    case CRAP_CATEGORY_JEWELRY:
    case CRAP_CATEGORY_MISC:
        saleCategory = -2;
        break;
    case CRAP_CATEGORY_EQUIPMENT:
        saleCategory = -3;
        break;
    default:
        pResult->i = 0;
        return;
    }
    saleID = FE_GetSaleIDFromSaleCategory(saleCategory);
    if (gpFEProfile->aSalePart[gender][saleID] != category) {
        pResult->i = 0;
        return;
    }
    for (i = 0; i < 5; i++) {
        if (assetID
            == FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(
                    gpFEProfile->aSalePart[gender][saleID], gpFEProfile->aSaleEntry[gender][saleID][i],
                    gpFEProfile->aSaleChoice[gender][saleID][i])) {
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

// Menu message 509: today's date from the console clock: month, day and year into *pArgs[0..2].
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

// Menu message 512: a random whole number from 1 to 99 (a 0 is drawn again), handed back as a
// float.
void GM_vGetRandom1To99(MsgArg* pArgs, MsgArg* pResult) {
    u32 n = 0;

    while (n == 0) {
        n = (u32)(100.0f * Misc_RandFuncg(RANDOM_GAME)) % 100;
    }
    pResult->f = n;
}

// Menu message 513: the name of the logo being edited into the string pArgs[1]; the result is its
// bSaved (1 once it has been kept by GM_vSaveLogo).
void GM_vGetLogoName(MsgArg* pArgs, MsgArg* pResult) {
    LogoRecord* pLogo = FE_LogoDesign_GetCurrentLogo();
    strcpy(((MsgString*)pArgs[1].p)->pStr, pLogo->szName);
    pResult->i = pLogo->bSaved;
}

// Menu message 514: name the logo being edited after the string pArgs[1].
void GM_vSetLogoName(MsgArg* pArgs, MsgArg* pResult) {
    strcpy(FE_LogoDesign_GetCurrentLogo()->szName, ((MsgString*)pArgs[1].p)->pStr);
}

// Menu message 621: the profile's logo pArgs[0] (0..4) has been made and kept (its bSaved;
// GM_vSaveLogo sets it).
void GM_vIsProfileLogoMade(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    pResult->i = pProfile->choices.aLogo[pArgs[0].i].bSaved;
}

// Menu message 622: keep the logo just edited: the menus' copy (FEProfile.logoCopy) is marked made
// (bSaved) and copied over the profile's logo the editor works on
// (FE_LogoDesign_GetCurrentLogoNumber), and the editor goes back to working on the profile's logo
// (bEditingCopy cleared).
void GM_vSaveLogo(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32 nLogo = FE_LogoDesign_GetCurrentLogoNumber();

    gpFEProfile->logoCopy.bSaved = 1;
    Mem_cpy(&pProfile->choices.aLogo[nLogo], &gpFEProfile->logoCopy, sizeof(LogoRecord));
    gpFEProfile->bEditingCopy = 0;
}

// Menu message 515: golfer pArgs[0]'s equipment tier for attribute pArgs[1] (a created golfer's
// comes from what it wears, FE_CrAP_UpdateUserAttributeMods).
void GM_vGetGolferAttributeTier(MsgArg* pArgs, MsgArg* pResult) {
    GolferData_t* pRecord = FE_spGetGolfer(pArgs[0].i);
    pResult->i = pRecord->modLevel[pArgs[1].i];
}

// Menu message 527: the name of entry pArgs[1] of part pArgs[0]'s list into the string pArgs[2]
// (for entry 0 the part's "All ..." entry when it has one).
void GM_vGetCrAPSubcategoryName(MsgArg* pArgs, MsgArg* pResult) {
    FE_CrAP_GetSubCategoryNameForCategoryAndSubcategoryIndex(pArgs[0].i, pArgs[1].i,
                                                             ((MsgString*)pArgs[2].p)->pStr);
}

// Menu message 528: the name of colour id pArgs[0] (an offset into the 'CR_S' names, as
// GM_vGetCrAPItemInfo gives them) into the string pArgs[1]; "" for "NONE".
void GM_vGetCrAPColorName(MsgArg* pArgs, MsgArg* pResult) {
    FE_CrAP_GetColorNameFromID(pArgs[0].i, ((MsgString*)pArgs[1].p)->pStr);
}

// Menu message 529: how choice pArgs[2] under entry pArgs[1] of part pArgs[0] is unlocked, into the
// string pArgs[3] (FE_CrAP_GetUnlockMessageFrom); the string is left alone when there is no such
// choice.
void GM_vGetCrAPItemUnlockText(MsgArg* pArgs, MsgArg* pResult) {
    s16 nPart = pArgs[0].i;
    int nEntry = pArgs[1].i;
    int nChoices = FE_CrAP_GetNumberOfEntriesForCategoryAndSubcategoryIndex(nPart, nEntry);
    int nChoice = pArgs[2].i;

    if (nChoice < 0 || nChoice >= nChoices) {
        return;
    }
    FE_CrAP_GetUnlockMessageFrom(nPart, nEntry, nChoice, ((MsgString*)pArgs[3].p)->pStr);
}

// Menu message 534: does nothing.
void GM_vFEMessage534_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 535: the Create-A-Player camera's idle state (FE_SetCrAPCameraIdleState): 0 the
// "Crap Idle" shot, 1 the "Crap Face" shot.
void GM_vSetCrAPCameraIdleState(MsgArg* pArgs, MsgArg* pResult) {
    FE_SetCrAPCameraIdleState(pArgs[0].i);
}

// Menu message 538: 1 when the menu golfer's character has been made (FE_HasGolferCharacter), else
// 0.
void GM_vHasMenuGolfer(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = (u8)FE_HasGolferCharacter();
}

// Menu message 562: 1 when the menu golfer is loaded and ready to show (FE_IsGolferReady), else 0.
void GM_vIsMenuGolferReady(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = (u8)FE_IsGolferReady();
}

// Menu message 687: 1 when the menu golfer loader is idle (FE_StreamGetCurrentState is 1), else 0.
void GM_vIsGolferLoaderIdle(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_StreamGetCurrentState() == 1;
}

// Menu message 539: does nothing.
void GM_vFEMessage539_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 542: 1 while the menus work on their own copy of the profile, 0 while on the player
// slot's saved one (FEProfile.bCopy; GM_vSetUseProfileCopy sets it).
void GM_vGetUseProfileCopy(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = gpFEProfile->bCopy;
}

// Menu message 543: start (pArgs[0] nonzero) or stop creating the profile's logo the editor works
// on (FE_LogoDesign_GetCurrentLogoNumber). Starting copies that logo into the menus' copy
// (FEProfile.logoCopy), or for a logo not made yet (bSaved clear) makes a blank one there: every
// pixel palette colour 0x1C, square, named "MyLogo <n>" with n counted from 1. The editor then
// works on the copy (bEditingCopy set) until GM_vSaveLogo keeps it; stopping goes back to the
// profile's logo and drops the copy.
void GM_vCRAPCreatingLogo(MsgArg* pArgs, MsgArg* pResult) {
    char szName[32];
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s32 bStart = pArgs[0].i;
    s32 nLogo = FE_LogoDesign_GetCurrentLogoNumber();

    if (bStart == 0) {
        gpFEProfile->bEditingCopy = 0;
        return;
    }
    if (pProfile->choices.aLogo[nLogo].bSaved) {
        Mem_cpy(&gpFEProfile->logoCopy, &pProfile->choices.aLogo[nLogo], sizeof(LogoRecord));
    } else {
        sprintf(szName, "MyLogo %d", nLogo + 1);
        strcpy(gpFEProfile->logoCopy.szName, szName);
        gpFEProfile->logoCopy.bSaved = 0;
        gpFEProfile->logoCopy.nShape = LOGO_SQUARE;
        memset(gpFEProfile->logoCopy.aPixels, 0x1C, sizeof(gpFEProfile->logoCopy.aPixels));
    }
    gpFEProfile->bEditingCopy = 1;
}

// Menu message 583: the same as GM_vGetLogoPaletteColor (message 491): logo palette colour pArgs[0]
// as red, green, blue and alpha into *pArgs[1..4], 0..255 each (alpha 0 or 255).
void GM_vGetLogoPaletteEntry(MsgArg* pArgs, MsgArg* pResult) {
    FE_LogoDesign_GetClutEntry(pArgs[0].i, pArgs[1].p, pArgs[2].p, pArgs[3].p, pArgs[4].p);
}

// Menu message 584: pixel pArgs[0], pArgs[1] (x, y) of the logo being edited: the result is its
// palette colour index, and its red, green, blue and alpha go into *pArgs[2..5]
// (FE_LogoDesign_GetPixelColor). A pixel off the logo reads the byte before it.
void GM_vGetLogoPixel(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_LogoDesign_GetPixelColor(pArgs[0].i, pArgs[1].i, pArgs[2].p, pArgs[3].p, pArgs[4].p,
                                             pArgs[5].p);
}

// Menu message 587: the logo being edited becomes square or rectangular (pArgs[1], LOGO_SQUARE or
// LOGO_RECT; another value leaves the logo's own shape alone) and the editor takes the shape too
// (FE_LogoDesign_SetCurrentLogoMode).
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

// Menu message 588: the shape of the logo being edited (LOGO_SQUARE or LOGO_RECT).
void GM_vGetLogoShape(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_LogoDesign_GetCurrentLogo()->nShape;
}

// Menu message 609: does nothing.
void GM_vFEMessage609_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 657: let the menu golfer's animation and camera calls run (pArgs[0] 1) or do nothing
// (0) (FE_CrAP_SetTriggerAnims).
void GM_vSetCrAPTriggerAnims(MsgArg* pArgs, MsgArg* pResult) {
    FE_CrAP_SetTriggerAnims(pArgs[0].i);
}

// Menu message 663: start the menu golfer's next animation at once and drop the repeats and queued
// animation (FE_RestartCrAPAnim).
void GM_vRestartCrAPAnim(MsgArg* pArgs, MsgArg* pResult) {
    FE_RestartCrAPAnim();
}

// Menu message 664: what the Create-A-Player screen shows for subcategory pArgs[1] of category pArgs[0]
// (FE_SetCrapRenderState): the clubs or the ball for those subcategories of the equipment, and the golfer
// for its shafts and grips and for every other category.
void GM_vSetCrAPRenderStateForSubcategory(MsgArg* pArgs, MsgArg* pResult) {
    s32 nPart = pArgs[0].i;
    s32 n = pArgs[1].i;

    if (nPart == CRAP_CATEGORY_EQUIPMENT) {
        switch (n) {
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

// Menu message 665: the club the menu golfer holds (FE_SetCrapClub): pArgs[0] 0 a driver, 1 a
// fairway wood, 2 a 7-iron, 3 a wedge, 4 the putter; anything else a driver.
void GM_vSetCrAPClub(MsgArg* pArgs, MsgArg* pResult) {
    switch (pArgs[0].i) {
    case 0:
        FE_SetCrapClub(CLUBCLASS_DRIVER);
        return;
    case 1:
        FE_SetCrapClub(CLUBCLASS_FAIRWAY_WOOD);
        return;
    case 2:
        FE_SetCrapClub(CLUBCLASS_IRON_7);
        return;
    case 3:
        FE_SetCrapClub(CLUBCLASS_WEDGE);
        return;
    case 4:
        FE_SetCrapClub(CLUBCLASS_PUTTER);
        return;
    default:
        FE_SetCrapClub(CLUBCLASS_DRIVER);
        return;
    }
}

// Menu message 685: drop the golfers loaded for the menus (FE_vClearGolferCache).
void GM_vClearGolferCache(MsgArg* pArgs, MsgArg* pResult) {
    FE_vClearGolferCache();
}

// Menu message 598: does nothing.
void GM_vFEMessage598_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 689: dress and shape the created golfer at random. The assets in slots 2, 5..8 and
// 11..14 come off and parts 4, 5 and 6 go to their first choice. Then each part gets a random owned
// choice (FE_CrAP_RandomizeCrAPCategoryInOneSubcategory), except that it is left alone with the
// chance given: headwear (0) and part 4 80%, parts 5 and 6 90%, eyewear (8), watches and jewelry
// (19) and miscellaneous (20) 70%; hair (3), parts 15 and 16, shirts (1), pants (2), shoes (7) and
// part 14 always change. Part 15 then takes part 14's choice 95% of the time, part 9 is one of
// choices 0..2 (75%), 6 (10%), 4 (10%) or 8 (5%), part 10 a desirable choice 95% of the time
// (FE_CrAP_RandomizeCategoryWithUndesirableTest), the shoes come from entry 1 or 2, and the
// equipment tiers are worked out again (FE_CrAP_UpdateUserAttributeMods).
void GM_vRandomizeCrAPGolfer(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    int nRoll = Misc_RandFunc(RANDOM_GAME) % 100;
    int nChoice;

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
    nChoice = FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_HAIR_COLOR, 0);
    if (Misc_RandFunc(RANDOM_GAME) % 100 < 95) {
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0, nChoice);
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

// Menu message 690: dress the created golfer at random: the assets in slots 2, 5..8 and 11..14 come
// off, then random owned choices go on (FE_CrAP_RandomizeCrAPCategoryInOneSubcategory) for shirts
// (1), pants (2) and shoes (7), and with a chance of 20% for headwear (0) and 30% each for watches
// and jewelry (19), miscellaneous (20) and eyewear (8); the shoes come from entry 1 or 2, and the
// equipment tiers are worked out again (FE_CrAP_UpdateUserAttributeMods).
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

// Menu message 547: play one of UI sounds 11..18 at random, put the Create-A-Player camera back to
// the "Crap Idle" shot (zoom reset, idle state 0), turn the menu golfer's animation calls off and
// make a random created golfer (FE_CrAP_RandomizeAll: the equipment but the putter at its first entries,
// a driver in hand, a random shirt, pants and shoes, then a random look, FE_CrAP_RandomizeFace), then work
// out its equipment tiers again (FE_CrAP_UpdateUserAttributeMods).
void GM_vRandomizeCrAPGolferInIdleShot(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    View* pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());
    Gaud_PlayUISound((Misc_RandFunc(RANDOM_GAME) & 7) + 11);
    FE_ResetCrAPZoom();
    FE_SetCrAPCameraIdleState(0);
    GolfCamera_SwitchCrAPCamera(pView, "Crap Idle", gpCrAPState->nCamIdleState, 0, 0, 0);
    FE_CrAP_SetTriggerAnims(0);
    FE_CrAP_RandomizeAll(pProfile);
    FE_CrAP_UpdateUserAttributeMods(pProfile);
}

// Menu message 554: put the Create-A-Player camera on the "Crap Face" shot (zoom reset, idle state
// 1), turn the menu golfer's animation calls off and give the created golfer a random look
// (FE_CrAP_RandomizeFace: face, hair and its colours, a hat now and then, a few accessories). The equipment
// tiers are not worked out again.
void GM_vRandomizeCrAPLookInFaceShot(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    View* pView = ViewController_GetCameraControl(ViewController_GetCurrentViewControllerID());
    FE_ResetCrAPZoom();
    FE_SetCrAPCameraIdleState(1);
    GolfCamera_SwitchCrAPCamera(pView, "Crap Face", gpCrAPState->nCamIdleState, 0, 0, 0);
    FE_CrAP_SetTriggerAnims(0);
    FE_CrAP_RandomizeFace(pProfile);
}

// Menu message 566: does nothing.
void GM_vFEMessage566_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 711: sell choice pArgs[2] under entry pArgs[1] of part pArgs[0] back: a quarter of
// its full price (not its sale price) goes into the profile's money and it is no longer owned
// (aAssetOwned). It is not taken off the golfer, and nothing checks that it was owned.
void GM_vSellCrAPItem(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    s16 nPart = pArgs[0].i;
    int nEntry = pArgs[1].i;
    int nChoice = pArgs[2].i;
    int nAsset = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(nPart, nEntry, nChoice);

    pProfile->nCurrentCash += (s32)(0.25f * FE_CrAP_GetPartRetailPrice(nPart, nEntry, nChoice));
    BitArray_ClearBit(pProfile->aAssetOwned, nAsset);
}

// Menu message 712: count part pArgs[0]'s assets offered for the current gender
// (FE_CrAP_GetCategoryInfo): all of them into *pArgs[1], the owned ones (aAssetOwned) into
// *pArgs[2], the locked ones into *pArgs[3], the new ones (aAssetNew) into *pArgs[4].
void GM_vGetCrAPCategoryCounts(MsgArg* pArgs, MsgArg* pResult) {
    FE_CrAP_GetCategoryInfo(pArgs[0].i, pArgs[3].p, pArgs[2].p, pArgs[4].p, pArgs[1].p);
}

// Menu message 713: how many of the day's five sale items in sale category pArgs[0] (-1, -2, -3;
// see GM_vGetCrAPSaleItems) the profile owns (aAssetOwned), into *pArgs[1].
void GM_vGetNumCrAPSaleItemsOwned(MsgArg* pArgs, MsgArg* pResult) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    int i;
    s32* pnBought = pArgs[1].p;
    int nSale = FE_GetSaleIDFromSaleCategory(pArgs[0].i);
    s8 nGender = FE_CrAP_GetCurrentGender();
    int nAsset;

    *pnBought = 0;
    for (i = 0; i < 5; i++) {
        nAsset = FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(
                gpFEProfile->aSalePart[nGender][nSale], gpFEProfile->aSaleEntry[nGender][nSale][i],
                gpFEProfile->aSaleChoice[nGender][nSale][i]);
        if (BitArray_TestBit(pProfile->aAssetOwned, nAsset)) {
            (*pnBought)++;
        }
    }
}

// Menu message 714: give the created golfer a random body, hair and face, clothes left alone. Parts
// 4, 5, 6 and 22 go to their first choice, then random owned choices go on
// (FE_CrAP_RandomizeCrAPCategoryInOneSubcategory): always for hair (3) and parts 11, 14, 15, 16 and
// 21, and for parts 4 and 22 (left alone 80% of the time) and 5 and 6 (left alone 90%). Part 15
// takes part 14's choice 95% of the time, part 9 is one of choices 0..2 (75%), 6 (10%), 4 (10%) or
// 8 (5%), and part 10 gets a desirable choice 95% of the time
// (FE_CrAP_RandomizeCategoryWithUndesirableTest). The equipment tiers are not worked out again.
void GM_vRandomizeCrAPBody(MsgArg* pArgs, MsgArg* pResult) {
    int nRoll = Misc_RandFunc(RANDOM_GAME) % 100;
    int nChoice;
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
    nChoice = FE_CrAP_RandomizeCrAPCategoryInOneSubcategory(pProfile, CRAP_CATEGORY_HAIR_COLOR, 0);
    if (Misc_RandFunc(RANDOM_GAME) % 100 < 95) {
        FE_CrAP_TurnOnPart(CRAP_CATEGORY_FACIAL_HAIR_COLOR, 0, nChoice);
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

// Menu message 725: drop the menu golfer's queued animation (FE_QueueCrAPAnim with no animation).
void GM_vClearQueuedCrAPAnim(MsgArg* pArgs, MsgArg* pResult) {
    FE_QueueCrAPAnim(NULL, NULL, 0, 0);
}

// Menu message 728: which choice of entry pArgs[1] of part pArgs[0] the created golfer wears: the
// asset in the first of the profile's slots that is of the part and fits the entry, as its place in
// the entry's list (FE_CrAP_GetEntryNumFromAssetIDCategorySubcategory); 0 when none is worn or the
// part is not 0..23.
void GM_vGetEquippedCrAPItemInSubcategory(MsgArg* pArgs, MsgArg* pResult) {
    s16 nPart;
    int nEntry;
    s32 nResult = 0;
    s32 nPlace;
    int nAsset;

    nPart = pArgs[0].i;
    nEntry = pArgs[1].i;
    nPlace = 0;
    if (nPart >= 0 && nPart < CRAP_NUM_CATEGORIES
        && (nAsset = FE_CrAP_GetFirstEquippedIndexForCategoryAndSubcategory(nPart, nEntry)) != -1) {
        FE_CrAP_GetEntryNumFromAssetIDCategorySubcategory(nAsset, nPart, nEntry, &nPlace);
        nResult = nPlace;
    }
    pResult->i = nResult;
}

// Menu message 730: for part 13 (custom animations), whether the animation of choice pArgs[2] under
// entry pArgs[1] is in the menu golfer's animation library (SKALIB_FindClipByName); always 1 for other
// parts, and when there is no menu golfer slot.
void GM_vIsCrAPAnimInGolferLib(MsgArg* pArgs, MsgArg* pResult) {
    char szName[64];
    u8 bFound = 1;
    s16 nPart = pArgs[0].i;
    int nEntry = pArgs[1].i;
    int nChoice = pArgs[2].i;

    if (gpCrAPState->pShown != NULL && nPart == CRAP_CATEGORY_ANIMATIONS) {
        FE_CrAP_GetPartVariantName(nPart, nEntry, nChoice, szName);
        if (SKALIB_FindClipByName(gpCrAPState->pShown->pChar->pLib, szName) == NULL) {
            bFound = 0;
        }
    }
    pResult->i = bFound;
}

// Menu message 739: the profile slot (0..52, -1: none) choice pArgs[2] under entry pArgs[1] of part
// pArgs[0] goes into when worn (the asset's itemSlot). No range check: a missing choice reads the
// record before the first asset.
void GM_vGetCrAPItemSlot(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_CrAP_GetAssetFromAssetIndex(
            FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(pArgs[0].i, pArgs[1].i,
                    pArgs[2].i))->itemSlot;
}

// Menu message 740: undo the last asset put on the created golfer
// (FE_CrAP_RestoreLastRemovedAsset): the asset it replaced goes back on, or when it replaced none
// it comes off again.
void GM_vRestoreAfterPreview(MsgArg* pArgs, MsgArg* pResult) {
    FE_CrAP_RestoreLastRemovedAsset();
}

// Menu message 741: does nothing.
void GM_vFEMessage741_Empty(MsgArg* pArgs, MsgArg* pResult) {
}

// Menu message 756: whether year pArgs[0] is a leap year (IsLeapYear; 1900 counts as one).
void GM_vIsLeapYear(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = IsLeapYear(pArgs[0].i);
}

// Menu message 757: whether picking choice pArgs[2] under entry pArgs[1] of part pArgs[0] again,
// once worn, takes it off (FE_CrAP_IsAssetRemovable: animations and the assets of slots 2 and
// 4..14).
void GM_vIsCrAPItemRemovable(MsgArg* pArgs, MsgArg* pResult) {
    pResult->i = FE_CrAP_IsAssetRemovable(
            FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum(pArgs[0].i, pArgs[1].i,
                                                                            pArgs[2].i));
}
