// SkinPart.c: the choosable looks of a golfer's body and clubs. A skin's parts (the glove) have variants
// ("GloveOn") and options that decide what is drawn; its sets (a shirt, a club's grip) have variants and
// options that swap and recolor its textures. Each skin keeps four copies of its choices (SkinChoiceCopy).

#include "charstate.h"
#include "terrain.h"
#include "camera.h"
#include "lldyntex.h"

// The morph targets SkinPart_BurnBodySkin keeps, at weight 0, for the golfer's animations to move
// (SKN_ApplyPoseMorphWeights); -1 ends the list.
s32   gBurnKeptMorphs[11] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, -1};
// The parts SkinPart_BurnBodySkin keeps every variant of, by name; NULL ends the list.
char* gBurnAllVariantParts[2] = {"Glove", NULL};
u8    gSkinChangeAllCopies;     // a new choice goes into all four copies of a skin's choices, not only
                                // into the newest

static void  SkinPart_ChooseBodyPartVariant(TCharacter* pChar, int nPart, int nVariant);
static s32   SkinPart_GetNumPartVariants(Skin* pSkin, int nPart);
static s32   SkinPart_GetNumPartOptions(Skin* pSkin, int nPart, int nVariant);
static void  SkinPart_ChoosePartOption(Skin* pSkin, int nPart, int nOption);
static u64   SkinPart_GetPartVariantId(Skin* pSkin, int nPart, int nVariant);
static s32   SkinPart_GetNumSetVariants(Skin* pSkin, int nSet);
static s32   SkinPart_GetNumSetOptions(Skin* pSkin, int nSet, int nVariant);
static s32   SkinPart_GetSetVariant(Skin* pSkin, int nSet, int nCopy);
static s32   SkinPart_GetSetVariantUVIndex(Skin* pSkin, int nSet, int nVariant);
static s32   SkinPart_GetSetOption(Skin* pSkin, int nSet, int nCopy);
static u64   SkinPart_GetSetId(Skin* pSkin, int nSet);
static u64   SkinPart_GetSetVariantId(Skin* pSkin, int nSet, int nVariant);
static s32   SkinPart_GetOptionSize(SkinDesc* pDesc, int nOption);
static s32   SkinPart_GetMaxPartOptionSize(SkinDesc* pDesc, int nPart);
static s32   SkinPart_GetMatrixListBit(Skin* pSkin, s32 nChannel);
static void  SkinPart_MarkChannelMatrices(Skin* pSkin, SkinChannel* pChannel);
static void  SkinPart_MarkOption(Skin* pSkin, int nOption);
static void  SkinPart_MarkPart(Skin* pSkin, int nPart);
static s32   SkinPart_FindSetOptionByName(Skin* pSkin, int nSet, int nVariant, const char* pName);
static s32   SkinPart_GetNumVariantLinks(Skin* pSkin, int nPart, int nVariant);
static void  SkinPart_ApplyVariantLink(Skin* pSkin, int nPart, int nVariant, int nLink);
static void  SkinPart_AddToTexList(u64 uId, SkinListEntry* aList, s32* pnList, f32 (*pRecolor)[3],
                                   s32 nRecolorMode);
static void  SkinPart_ListOptionTextures(Skin* pSkin, int nOption, SkinListEntry* aList, s32* pnList,
                                         int nCopy);
static s32   SkinPart_ListChosenTextures(Skin** apSkins, int nSkins, SkinListEntry** ppList,
                                         u64* aAllOptionParts, int nAllOptionParts, int nCopy);
static u8    SkinPart_TexListHas(u64 uId, SkinListEntry* aList, int nList);
static u64   SkinPart_TexListGetId(int i, SkinListEntry* aList, int nList);
static f32 (*SkinPart_TexListGetRecolor(int i, SkinListEntry* aList, int nList))[3];
static s32   SkinPart_TexListGetRecolorMode(int i, SkinListEntry* aList, int nList);
static void  SkinPart_DropTexture(Skin* pSkin, DynTexGroupT* pDynTex, u64 uId);
static void  SkinPart_InitChangeAllCopies(void);

// Copies a golfer's look between the body's skin and pChoices: while pChoices holds no choice yet
// (every nVariant -1) what the skin draws goes into it; otherwise its choices go into all four copies
// of the skin's.
void SkinPart_ApplyBodyChoices(TCharacter* pChar, SkinChoices* pChoices) {
    u8 bEmpty;
    int i;
    int k;
    int j;

    if (pChar == NULL || pChoices == NULL || pChar->pSkin == NULL) return;
    bEmpty = 1;
    for (i = 0; i < SKINCHOICES_MAX_PARTS; i++) {
        if (pChoices->aParts[i].nVariant != -1) {
            bEmpty = 0;
        }
    }
    for (i = 0; i < SKINCHOICES_MAX_SETS; i++) {
        if (pChoices->aSets[i].nVariant != -1) {
            bEmpty = 0;
        }
    }
    if (bEmpty) {
        Mem_cpy(pChoices->aParts, pChar->pSkin->aParts[SKINCHOICE_DRAWN],
                SkinPart_GetNumParts(pChar->pSkin) * sizeof(SkinChoice));
    } else {
        for (j = 0; j < SKINCHOICE_NUM_COPIES; j++) {
            Mem_cpy(pChar->pSkin->aParts[j], pChoices->aParts,
                    SkinPart_GetNumParts(pChar->pSkin) * sizeof(SkinChoice));
        }
    }
    if (bEmpty) {
        Mem_cpy(pChoices->aSets, pChar->pSkin->aSets[SKINCHOICE_DRAWN],
                SkinPart_GetNumSets(pChar->pSkin) * sizeof(SkinChoice));
    } else {
        for (k = 0; k < SKINCHOICE_NUM_COPIES; k++) {
            Mem_cpy(pChar->pSkin->aSets[k], pChoices->aSets,
                    SkinPart_GetNumSets(pChar->pSkin) * sizeof(SkinChoice));
        }
    }
}

// Gives the six club skins their choices from pChoices, in all four copies.
void SkinPart_ApplyClubChoices(TCharacter* pChar, SkinChoices* pChoices) {
    int i;
    int j;

    if (pChar == NULL || pChoices == NULL || pChar->pClubSet == NULL) return;
    for (i = 0; i < CLUBCLASS_NUM; i++) {
        for (j = 0; j < SKINCHOICE_NUM_COPIES; j++) {
            Mem_cpy(pChar->pClubSet->apSkins[i]->aParts[(u32)j], pChoices->aClubParts[i],
                    SkinPart_GetNumParts(pChar->pClubSet->apSkins[i]) * sizeof(SkinChoice));
            Mem_cpy(pChar->pClubSet->apSkins[i]->aSets[(u32)j], pChoices->aClubSets[i],
                    SkinPart_GetNumSets(pChar->pClubSet->apSkins[i]) * sizeof(SkinChoice));
        }
    }
}

// Burns the body's skin down to the look it has on (SkinBurn_BurnSkin). The parts named in
// gBurnAllVariantParts keep every variant, so the glove can still come off for a putt and go back on
// (stateFunc.c). char.c burns a golfer that is made with a created golfer's look.
void SkinPart_BurnBodySkin(TCharacter* pChar) {
    s32 aAllVariantParts[2];
    char** ppName;
    int nParts;
    int nPart;

    if (pChar == NULL || pChar->pSkin == NULL) return;
    nParts = 0;
    for (ppName = gBurnAllVariantParts; *ppName != NULL; ppName++) {
        nPart = SkinPart_FindPartByName(pChar->pSkin, *ppName);
        if (nPart >= 0) {
            aAllVariantParts[nParts++] = nPart;
        }
    }
    aAllVariantParts[nParts] = -1;
    SkinBurn_BurnSkin(pChar->pSkin, aAllVariantParts, gBurnKeptMorphs);
}

static void SkinPart_ChooseBodyPartVariant(TCharacter* pChar, int nPart, int nVariant) {
    if (pChar == NULL || pChar->pSkin == NULL) return;
    SkinPart_ChoosePartVariant(pChar->pSkin, nPart, nVariant);
}

// Picks a variant of a part of the body's skin by their names (the glove on or off).
void SkinPart_ChooseBodyPartVariantByName(TCharacter* pChar, char* pPart, char* pVariant) {
    u64 uId;
    int nPart;
    int nVariant;

    if (pChar == NULL || pChar->pSkin == NULL) return;
    SKA_PackName(&uId, pPart);
    nPart = SkinPart_FindPart(pChar->pSkin, uId);
    SKA_PackName(&uId, pVariant);
    nVariant = SkinPart_FindPartVariant(pChar->pSkin, nPart, uId);
    SkinPart_ChooseBodyPartVariant(pChar, nPart, nVariant);
}

// Picks a set's variant and option of the body's skin by their names (char.c: the shirt and the
// glove); pOption NULL chooses no option. Does nothing while the skin has no model.
void SkinPart_ChooseBodySetByName(TCharacter* pChar, char* pSet, char* pVariant, char* pOption) {
    int nSet;
    int nVariant;
    int nOption;

    if (pChar == NULL || pChar->pSkin == NULL) return;
    if (pChar->pSkin->pModel != NULL) {
        nSet = SkinPart_FindSetByName(pChar->pSkin, pSet);
        nVariant = SkinPart_FindSetVariantByName(pChar->pSkin, nSet, pVariant);
        nOption = SkinPart_FindSetOptionByName(pChar->pSkin, nSet, nVariant, pOption);
        SkinPart_ChooseBodySet(pChar, nSet, nVariant, nOption);
    }
}

// Picks a variant of a part of a club skin (nClubClass: CLUBCLASS_DRIVER to CLUBCLASS_WEDGE) by their
// name codes; a variant not found becomes variant 0. Does nothing while the body's skin has no model.
void SkinPart_ChooseClubPartVariant(TCharacter* pChar, int nClubClass, u64 uPart, u64 uVariant) {
    int nPart;
    int nVariant;
    Skin* pSkin;

    if (pChar == NULL || pChar->pClubSet == NULL || pChar->pClubSet->apSkins == NULL || nClubClass < 0
        || nClubClass >= CLUBCLASS_NUM) {
        return;
    }
    if (pChar->pSkin->pModel != NULL) {
        pSkin = pChar->pClubSet->apSkins[nClubClass];
        nPart = SkinPart_FindPart(pSkin, uPart);
        nVariant = SkinPart_FindPartVariant(pSkin, nPart, uVariant);
        if (nVariant < 0) {
            nVariant = 0;
        }
        SkinPart_ChoosePartVariant(pSkin, nPart, nVariant);
    }
}

// Picks a set's variant and option of a club skin by their name codes: the club's head, shaft or grip. A
// variant or an option not found becomes the first. Does nothing while the body's skin has no model.
void SkinPart_ChooseClubSet(TCharacter* pChar, int nClubClass, u64 uSet, u64 uVariant, u64 uOption) {
    int nSet;
    int nVariant;
    Skin* pSkin;
    int nOption;

    if (pChar == NULL || pChar->pClubSet == NULL || pChar->pClubSet->apSkins == NULL || nClubClass < 0
        || nClubClass >= CLUBCLASS_NUM) {
        return;
    }
    if (pChar->pSkin->pModel != NULL) {
        pSkin = pChar->pClubSet->apSkins[nClubClass];
        nSet = SkinPart_FindSet(pSkin, uSet);
        nVariant = SkinPart_FindSetVariant(pSkin, nSet, uVariant);
        nOption = SkinPart_FindSetOption(pSkin, nSet, nVariant, uOption);
        if (nOption < 0) {
            nOption = 0;
        }
        SkinPart_ChooseSet(pSkin, nSet, nVariant, nOption);
    }
}

// Makes the clubs left- or right-handed: every set of the six club skins that has a "DefaultL" variant
// gets it when bOn, else its first variant. Each keeps the option last chosen for it.
void SkinPart_SetClubsLeftHanded(TCharacter* pChar, u8 bOn) {
    int i;
    int j;
    int nSets;
    int nVariant;
    int nOption;
    int nCopy;
    u8 bAll;

    if (pChar == NULL || pChar->pClubSet == NULL || pChar->pClubSet->apSkins == NULL) return;
    for (i = 0; i < CLUBCLASS_NUM; i++) {
        nSets = SkinPart_GetNumSets(pChar->pClubSet->apSkins[i]);
        for (j = 0; j < nSets; j++) {
            nVariant = SkinPart_FindSetVariantByName(pChar->pClubSet->apSkins[i], j, "DefaultL");
            if (nVariant >= 0) {
                bAll = SkinPart_GetChangeAllCopies();
                nCopy = SKINCHOICE_NEWEST;
                if (bAll) {
                    nCopy = SKINCHOICE_DRAWN;
                }
                nOption = SkinPart_GetSetOption(pChar->pClubSet->apSkins[i], j, nCopy);
                if (bOn) {
                    SkinPart_ChooseSet(pChar->pClubSet->apSkins[i], j, nVariant, nOption);
                } else {
                    SkinPart_ChooseSet(pChar->pClubSet->apSkins[i], j, 0, nOption);
                }
            }
        }
    }
}

// SkinPart_ChooseSet on the character's body skin; does nothing while the skin has no model.
void SkinPart_ChooseBodySet(TCharacter* pChar, int nSet, int nVariant, int nOption) {
    if (pChar == NULL || pChar->pSkin == NULL) return;
    if (pChar->pSkin->pModel != NULL) {
        SkinPart_ChooseSet(pChar->pSkin, nSet, nVariant, nOption);
    }
}

// Starts with new choices going into all four copies; char.c then sets what it wants
// (SkinPart_SetChangeAllCopies).
void SkinPart_Init(void) {
    SkinPart_InitChangeAllCopies();
}

// Empty: there is nothing to close down.
void SkinPart_Shutdown_Empty(void) {
}

s32 SkinPart_GetNumParts(Skin* pSkin) {
    if (pSkin->pModel == NULL) return 0;
    if (pSkin->pModel->pDesc != NULL) {
        return pSkin->pModel->pDesc->nParts;
    }
    return 0;
}

static s32 SkinPart_GetNumPartVariants(Skin* pSkin, int nPart) {
    SkinDesc* pDesc;

    if (pSkin->pModel == NULL) return 0;
    if (nPart >= 0) {
        pDesc = pSkin->pModel->pDesc;
        if (pDesc != NULL && nPart < pDesc->nParts) {
            return pDesc->pParts[nPart].nVariants;
        }
    }
    return 0;
}

static s32 SkinPart_GetNumPartOptions(Skin* pSkin, int nPart, int nVariant) {
    SkinDesc* pDesc;
    SkinVariant* pVariant;

    if (pSkin == NULL || pSkin->pModel == NULL) return 0;
    pDesc = pSkin->pModel->pDesc;
    pVariant = &pDesc->pVariants[nVariant + pDesc->pParts[nPart].nFirstVariant];
    return pVariant->nOptions;
}

// Picks a part's variant (-1, none, when out of range) in the newest copy, or in all four, what is
// drawn among them (SkinPart_SetChangeAllCopies). The variant's links then set the options of other
// parts (SkinPart_ApplyVariantLink).
void SkinPart_ChoosePartVariant(Skin* pSkin, int nPart, int nVariant) {
    SkinDesc* pDesc;
    int i;
    int nLinks;

    if (pSkin == NULL) return;
    if (pSkin->pModel != NULL && nPart >= 0) {
        pDesc = pSkin->pModel->pDesc;
        if (pDesc != NULL && nPart < pDesc->nParts) {
            if (nVariant < 0 || nVariant >= pDesc->pParts[nPart].nVariants) {
                nVariant = -1;
            }
            if (SkinPart_GetChangeAllCopies()) {
                for (i = 0; i != SKINCHOICE_NUM_COPIES; i++) {
                    pSkin->aParts[i][nPart].nVariant = nVariant;
                }
                pSkin->uFlags |= SKIN_CHOICES_CHANGED;
            } else {
                pSkin->aParts[SKINCHOICE_NEWEST][nPart].nVariant = nVariant;
            }
            if (nVariant >= 0) {
                nLinks = SkinPart_GetNumVariantLinks(pSkin, nPart, nVariant);
                for (i = 0; i < nLinks; i++) {
                    SkinPart_ApplyVariantLink(pSkin, nPart, nVariant, i);
                }
            }
        }
    }
}

// Picks a part's option (0 when any of the part's variants has fewer than nOption options) in the newest
// copy, or in all four (SkinPart_SetChangeAllCopies). Does nothing for a part out of range.
static void SkinPart_ChoosePartOption(Skin* pSkin, int nPart, int nOption) {
    SkinDesc* pDesc;
    int i;

    if (pSkin->pModel != NULL && nPart >= 0 && (pDesc = pSkin->pModel->pDesc) != NULL
        && nPart < pDesc->nParts) {
        for (i = 0; i < SkinPart_GetNumPartVariants(pSkin, nPart); i++) {
            pDesc = pSkin->pModel->pDesc;
            if (pDesc->pVariants[i + pDesc->pParts[nPart].nFirstVariant].nOptions < nOption) {
                nOption = 0;
            }
        }
        if (SkinPart_GetChangeAllCopies()) {
            for (i = 0; i != SKINCHOICE_NUM_COPIES; i++) {
                pSkin->aParts[i][nPart].nOption = nOption;
            }
            pSkin->uFlags |= SKIN_CHOICES_CHANGED;
            return;
        }
        pSkin->aParts[SKINCHOICE_NEWEST][nPart].nOption = nOption;
    }
}

// A part's chosen variant in copy nCopy: -1 none or a part out of range, 0 when the skin has no model.
s32 SkinPart_GetPartVariant(Skin* pSkin, int nPart, int nCopy) {
    SkinDesc* pDesc;

    if (pSkin->pModel == NULL) return 0;
    if (nPart < 0 || (pDesc = pSkin->pModel->pDesc) == NULL || nPart >= pDesc->nParts) return -1;
    return pSkin->aParts[nCopy][nPart].nVariant;
}

// A part's chosen option in copy nCopy: -1 for a part out of range, 0 when the skin has no model.
s32 SkinPart_GetPartOption(Skin* pSkin, int nPart, int nCopy) {
    SkinDesc* pDesc;

    if (pSkin->pModel == NULL) return 0;
    if (nPart < 0 || (pDesc = pSkin->pModel->pDesc) == NULL || nPart >= pDesc->nParts) return -1;
    return pSkin->aParts[nCopy][nPart].nOption;
}

// A part's name code.
u64 SkinPart_GetPartId(Skin* pSkin, int nPart) {
    SkinDesc* pDesc;

    if (nPart < 0 || (pDesc = pSkin->pModel->pDesc) == NULL || nPart >= pDesc->nParts) return 0;
    return pDesc->pParts[nPart].uId;
}

// A variant's name code.
static u64 SkinPart_GetPartVariantId(Skin* pSkin, int nPart, int nVariant) {
    SkinDesc* pDesc;
    SkinPartDef* pPart;

    if (nPart < 0 || (pDesc = pSkin->pModel->pDesc) == NULL || nPart >= pDesc->nParts) return 0;
    if (nVariant < 0 || nVariant >= (pPart = &pDesc->pParts[nPart])->nVariants) return 0;
    return pDesc->pVariants[nVariant + pPart->nFirstVariant].uId;
}

s32 SkinPart_GetNumSets(Skin* pSkin) {
    if (pSkin->pModel == NULL) return 0;
    if (pSkin->pModel->pDesc != NULL) {
        return pSkin->pModel->pDesc->nSets;
    }
    return 0;
}

static s32 SkinPart_GetNumSetVariants(Skin* pSkin, int nSet) {
    SkinDesc* pDesc;

    if (nSet >= 0) {
        pDesc = pSkin->pModel->pDesc;
        if (pDesc != NULL && nSet < pDesc->nSets) {
            return pDesc->pSets[nSet].nVariants;
        }
    }
    return 0;
}

static s32 SkinPart_GetNumSetOptions(Skin* pSkin, int nSet, int nVariant) {
    SkinDesc* pDesc;
    SkinSetVariant* pVariant;
    s32 nFirst;

    if (pSkin != NULL && pSkin->pModel != NULL) {
        pDesc = pSkin->pModel->pDesc;
        if (pDesc != NULL && nSet < pDesc->nSets && nSet >= 0) {
            nFirst = pDesc->pSets[nSet].nFirstVariant;
            if (nFirst >= 0 && nFirst < pDesc->nSetVariants) {
                pVariant = &pDesc->pSetVariants[nFirst + nVariant];
                return pVariant->nOptions;
            }
            return 0;
        }
    }
    return 0;
}

// Picks a set's variant (0 when out of range) and option (-1, none, when out of range) in the newest
// copy, or in all four (SkinPart_SetChangeAllCopies).
void SkinPart_ChooseSet(Skin* pSkin, int nSet, int nVariant, int nOption) {
    int i;

    if (pSkin == NULL || nSet < 0 || nSet >= SkinPart_GetNumSets(pSkin)) return;
    if (nVariant < 0 || nVariant >= SkinPart_GetNumSetVariants(pSkin, nSet)) {
        nVariant = 0;
    }
    if (nOption < 0 || nOption >= SkinPart_GetNumSetOptions(pSkin, nSet, nVariant)) {
        nOption = -1;
    }
    if (SkinPart_GetChangeAllCopies()) {
        for (i = 0; i != SKINCHOICE_NUM_COPIES; i++) {
            pSkin->aSets[i][nSet].nVariant = nVariant;
            pSkin->aSets[i][nSet].nOption = nOption;
        }
        return;
    }
    pSkin->aSets[SKINCHOICE_NEWEST][nSet].nVariant = nVariant;
    pSkin->aSets[SKINCHOICE_NEWEST][nSet].nOption = nOption;
}

// A set's chosen variant in copy nCopy; -1 for a set out of range.
static s32 SkinPart_GetSetVariant(Skin* pSkin, int nSet, int nCopy) {
    if (nSet < 0 || nSet >= SkinPart_GetNumSets(pSkin)) return -1;
    return pSkin->aSets[nCopy][nSet].nVariant;
}

// Which of a material entry's texture scales and offsets a set's variant picks
// (SkinPart_ApplySetsToMaterialEntry uses it); -1 when the set or the variant is out of range.
static s32 SkinPart_GetSetVariantUVIndex(Skin* pSkin, int nSet, int nVariant) {
    SkinDesc* pDesc;
    SkinSet* pSet;

    if (pSkin->pModel->pDesc == NULL || nSet < 0 || nSet >= SkinPart_GetNumSets(pSkin)) return -1;
    if (nVariant < 0 ||
        nVariant >= (pSet = &(pDesc = pSkin->pModel->pDesc)->pSets[nSet])->nVariants) return -1;
    nVariant += pSet->nFirstVariant;
    return pDesc->pSetVariants[nVariant].nUVIndex;
}

// A set's chosen option in copy nCopy; -1 none or a set out of range.
static s32 SkinPart_GetSetOption(Skin* pSkin, int nSet, int nCopy) {
    if (nSet < 0 || nSet >= SkinPart_GetNumSets(pSkin)) return -1;
    return pSkin->aSets[nCopy][nSet].nOption;
}

// The color matrix a set's option recolors its textures with, or NULL for anything out of range.
f32 (*SkinPart_GetSetOptionRecolor(Skin* pSkin, int nSet, int nVariant, int nOption))[3] {
    SkinDesc* pDesc;
    SkinSet* pSet;
    SkinSetVariant* pVariant;

    if (pSkin == NULL || pSkin->pModel == NULL || (pDesc = pSkin->pModel->pDesc) == NULL) return NULL;
    if (nSet < 0 || nSet >= SkinPart_GetNumSets(pSkin)) return NULL;
    pSet = &pDesc->pSets[nSet];
    if (nVariant < 0 || nVariant >= SkinPart_GetNumSetVariants(pSkin, nSet)) return NULL;
    pVariant = &pDesc->pSetVariants[pSet->nFirstVariant + nVariant];
    if (nOption >= 0 && nOption < SkinPart_GetNumSetOptions(pSkin, nSet, nVariant)) {
        return pDesc->pSetOptions[pVariant->nFirstOption + nOption].mRecolor;
    }
    return NULL;
}

// A set's name code.
static u64 SkinPart_GetSetId(Skin* pSkin, int nSet) {
    SkinDesc* pDesc;

    if (nSet < 0 || (pDesc = pSkin->pModel->pDesc) == NULL || nSet >= pDesc->nSets) return 0;
    return pDesc->pSets[nSet].uId;
}

// A set variant's name code.
static u64 SkinPart_GetSetVariantId(Skin* pSkin, int nSet, int nVariant) {
    SkinDesc* pDesc;
    SkinSet* pSet;

    if (nSet < 0 || (pDesc = pSkin->pModel->pDesc) == NULL || nSet >= pDesc->nSets) return 0;
    if (nVariant < 0 || nVariant >= (pSet = &pDesc->pSets[nSet])->nVariants) return 0;
    return pDesc->pSetVariants[nVariant + pSet->nFirstVariant].uId;
}

// Allocates the four copies of the skin's choices: every part on variant 0 and option 0, every set on its
// "Defaults" variant (or the first) and option 0, or no option when the set's first variant has none.
void SkinPart_AllocChoices(Skin* pSkin) {
    int j;
    int i;
    s32 nParts;
    s32 nSets;
    u32 nBytes;
    s32 nVariant;

    nParts = SkinPart_GetNumParts(pSkin);
    SkinPart_GetNumSets(pSkin);
    nBytes = nParts * sizeof(SkinChoice);
    for (i = 0; i < SKINCHOICE_NUM_COPIES; i++) {
        if (nParts != 0) {
            pSkin->aParts[i] = Circular_MemAllocFunc(nBytes, MEMTYPE_LOW, 16, "SkinPart.c", 655);
            memset(pSkin->aParts[i], 0, nBytes);
        } else {
            pSkin->aParts[i] = NULL;
        }
        nSets = SkinPart_GetNumSets(pSkin);
        if (nSets != 0) {
            pSkin->aSets[i] = Circular_MemAllocFunc(nSets * (int)sizeof(SkinChoice), MEMTYPE_LOW, 16,
                                                     "SkinPart.c", 670);
            memset(pSkin->aSets[i], 0, nSets * sizeof(SkinChoice));
            for (j = 0; j < nSets; j++) {
                if (SkinPart_GetNumSetOptions(pSkin, j, 0) >= 1) {
                    pSkin->aSets[i][j].nOption = 0;
                } else {
                    pSkin->aSets[i][j].nOption = -1;
                }
                nVariant = SkinPart_FindSetVariantByName(pSkin, j, "Defaults");
                if (nVariant < 0) {
                    nVariant = 0;
                }
                pSkin->aSets[i][j].nVariant = nVariant;
            }
        } else {
            pSkin->aSets[i] = NULL;
        }
    }
}

// Frees the four copies of the skin's choices.
void SkinPart_FreeChoices(Skin* pSkin) {
    int i;

    for (i = 0; i < SKINCHOICE_NUM_COPIES; i++) {
        if (pSkin->aParts[i] != NULL) {
            Circular_MemFreeFunc(pSkin->aParts[i]);
        }
        if (pSkin->aSets[i] != NULL) {
            Circular_MemFreeFunc(pSkin->aSets[i]);
        }
    }
}

// The bytes of matrices (SKINCHANNEL_SKIN_MATRICES channels) SkinDesc.pOptions entry nOption draws with.
static s32 SkinPart_GetOptionSize(SkinDesc* pDesc, int nOption) {
    SkinOptionIter iterBuf;
    SkinIterArgs args;
    SkinIter* pIter;
    SkinChannel* pChannel;
    s32 nBytes;

    args.pDesc = pDesc;
    args.nEntry = nOption;
    pIter = SkinOptionChannelIter_Init(&iterBuf, &args);
    nBytes = 0;
    for (; SkinIter_IsValid(pIter); SkinIter_Next(pIter)) {
        pChannel = SkinIter_GetChannel(pIter);
        if ((pChannel->uFlags & SKINCHANNEL_SKIN_MATRICES) == SKINCHANNEL_SKIN_MATRICES) {
            nBytes += pChannel->nSize;
        }
    }
    SkinOptionChannelIter_Shutdown(pIter);
    return nBytes;
}

// The most bytes of matrices any option of any of the part's variants draws with.
static s32 SkinPart_GetMaxPartOptionSize(SkinDesc* pDesc, int nPart) {
    SkinPartDef* pPart;
    SkinVariant* pVariant;
    s32 nMax;
    int i;
    int j;
    s32 nBytes;

    nMax = 0;
    pPart = &pDesc->pParts[nPart];
    for (i = 0; i < pPart->nVariants; i++) {
        pVariant = &pDesc->pVariants[pPart->nFirstVariant + i];
        for (j = 0; j < pVariant->nOptions; j++) {
            nBytes = SkinPart_GetOptionSize(pDesc, pVariant->nFirstOption + j);
            if (nMax < nBytes) {
                nMax = nBytes;
            }
        }
    }
    return nMax;
}

// The most bytes of matrices the skin can draw with, whatever is chosen: each part's most added up, but
// no more than all the skin's matrix channels together. Skin.c calls it and ignores the result.
s32 SkinPart_GetMaxOptionsSize(Skin* pSkin) {
    SkinDesc* pDesc;
    s32 nBytes;
    int i;
    s32 nAllBytes;
    int j;

    nBytes = 0;
    pDesc = pSkin->pModel->pDesc;
    if (pDesc == NULL) return 0;
    for (i = 0; i < pDesc->nParts; i++) {
        nBytes += SkinPart_GetMaxPartOptionSize(pDesc, i);
    }
    nAllBytes = 0;
    for (j = 0; j < pDesc->nOverrideChannels; j++) {
        if ((pDesc->pChannels[j].uFlags & SKINCHANNEL_SKIN_MATRICES) == SKINCHANNEL_SKIN_MATRICES) {
            nAllBytes += pDesc->pChannels[j].nSize;
        }
    }
    if (nBytes > nAllBytes) {
        nBytes = nAllBytes;
    }
    return nBytes;
}

// The bit of Skin.aMatrixListBits that stands for a matrix channel: the channel's own number.
static s32 SkinPart_GetMatrixListBit(Skin* pSkin, s32 nChannel) {
    return nChannel;
}

// Marks in aMatrixBits the matrices that move the channel's vertices.
static void SkinPart_MarkChannelMatrices(Skin* pSkin, SkinChannel* pChannel) {
    SkinVert* pVert;
    int i;

    pVert = pChannel->pData;
    for (i = 0; i < pChannel->nItems; i++) {
        BitArray_SetBit(pSkin->aMatrixBits, pVert->nMatrix);
        pVert++;
    }
}

// Marks what SkinDesc.pOptions entry nOption draws with: its matrix channels in aMatrixListBits (when the
// skin has it) and the matrices that move its vertices in aMatrixBits. Nothing for an entry out of range.
static void SkinPart_MarkOption(Skin* pSkin, int nOption) {
    SkinOptionIter iterBuf;
    SkinIterArgs args;
    SkinChannel* pChannel;
    SkinIter* pIter;
    SkinDesc* pDesc;
    int nBit;

    pDesc = pSkin->pModel->pDesc;
    if (nOption < 0 || nOption >= pDesc->nOptions) return;
    args.nEntry = nOption;
    args.pDesc = pDesc;
    for (pIter = SkinOptionChannelIter_Init(&iterBuf, &args); SkinIter_IsValid(pIter); SkinIter_Next(pIter)) {
        pChannel = SkinIter_GetChannel(pIter);
        if ((pChannel->uFlags & SKINCHANNEL_SKIN_MATRICES) == SKINCHANNEL_SKIN_MATRICES) {
            nBit = SkinPart_GetMatrixListBit(pSkin, SkinIter_GetIndex(pIter));
            if (pSkin->aMatrixListBits != NULL) {
                BitArray_SetBit(pSkin->aMatrixListBits, nBit);
            }
        }
        if ((pChannel->uFlags & SKINCHANNEL_VERTICES) && (pChannel->uFlags & SKINCHANNEL_POSITIONS)) {
            SkinPart_MarkChannelMatrices(pSkin, pChannel);
        }
    }
    SkinOptionChannelIter_Shutdown(pIter);
}

// Marks what a part is drawn with (SkinPart_MarkOption): nothing while it has no variant or option.
static void SkinPart_MarkPart(Skin* pSkin, int nPart) {
    SkinDesc* pDesc;
    s32 nVariant;
    s32 nOption;

    nVariant = SkinPart_GetPartVariant(pSkin, nPart, SKINCHOICE_DRAWN);
    nOption = SkinPart_GetPartOption(pSkin, nPart, SKINCHOICE_DRAWN);
    pDesc = pSkin->pModel->pDesc;
    if (nVariant < 0 || nOption < 0) return;
    SkinPart_MarkOption(
        pSkin, nOption + pDesc->pVariants[nVariant + pDesc->pParts[nPart].nFirstVariant].nFirstOption);
}

// Marks what every option of the skin draws with, chosen or not: a burn then drops the matrices none of
// them uses (SkinBurn_DropUnusedMatrices).
void SkinPart_MarkAllOptions(Skin* pSkin) {
    SkinDesc* pDesc;
    int i;
    s32 nOptions;

    if (pSkin == NULL || pSkin->pModel == NULL || (pDesc = pSkin->pModel->pDesc) == NULL) return;
    nOptions = pDesc->nOptions;
    for (i = 0; i < nOptions; i++) {
        SkinPart_MarkOption(pSkin, i);
    }
}

// Once the choices changed, marks afresh what the skin's parts are drawn with; Skin.c then blends only
// the matrices marked.
void SkinPart_UpdateMarks(Skin* pSkin) {
    int i;

    if (pSkin->uFlags & SKIN_CHOICES_CHANGED) {
        pSkin->uFlags &= ~SKIN_CHOICES_CHANGED;
        BitArray_ClearArray(pSkin->aMatrixBits, pSkin->pModel->nMatrices);
        if (pSkin->aMatrixListBits != NULL) {
            BitArray_ClearArray(pSkin->aMatrixListBits, pSkin->pModel->nMatrixLists);
        }
        for (i = 0; i < SkinPart_GetNumParts(pSkin); i++) {
            SkinPart_MarkPart(pSkin, i);
        }
    }
}

// The part with this name code, or -1.
s32 SkinPart_FindPart(Skin* pSkin, u64 uId) {
    s32 nParts;
    int i;

    nParts = SkinPart_GetNumParts(pSkin);
    for (i = 0; i < nParts; i++) {
        if (SkinPart_GetPartId(pSkin, i) == uId) {
            return i;
        }
    }
    return -1;
}

// The part with this name, or -1.
s32 SkinPart_FindPartByName(Skin* pSkin, const char* pName) {
    u64 uId;

    SKA_PackName(&uId, pName);
    return SkinPart_FindPart(pSkin, uId);
}

// The part's variant with this name code, or -1.
s32 SkinPart_FindPartVariant(Skin* pSkin, int nPart, u64 uId) {
    s32 nVariants;
    int i;

    nVariants = SkinPart_GetNumPartVariants(pSkin, nPart);
    for (i = 0; i < nVariants; i++) {
        if (SkinPart_GetPartVariantId(pSkin, nPart, i) == uId) {
            return i;
        }
    }
    return -1;
}

// The set with this name code, or -1.
s32 SkinPart_FindSet(Skin* pSkin, u64 uId) {
    s32 nSets;
    int i;

    nSets = SkinPart_GetNumSets(pSkin);
    for (i = 0; i < nSets; i++) {
        if (SkinPart_GetSetId(pSkin, i) == uId) {
            return i;
        }
    }
    return -1;
}

// The set with this name, or -1.
s32 SkinPart_FindSetByName(Skin* pSkin, const char* pName) {
    u64 uId;

    SKA_PackName(&uId, pName);
    return SkinPart_FindSet(pSkin, uId);
}

// The set's variant with this name code, or -1.
s32 SkinPart_FindSetVariant(Skin* pSkin, int nSet, u64 uId) {
    s32 nVariants;
    int i;

    nVariants = SkinPart_GetNumSetVariants(pSkin, nSet);
    for (i = 0; i < nVariants; i++) {
        if (SkinPart_GetSetVariantId(pSkin, nSet, i) == uId) {
            return i;
        }
    }
    return -1;
}

// The set's variant with this name, or -1.
s32 SkinPart_FindSetVariantByName(Skin* pSkin, int nSet, const char* pName) {
    u64 uId;

    SKA_PackName(&uId, pName);
    return SkinPart_FindSetVariant(pSkin, nSet, uId);
}

// The option of a set's variant with this name code, or -1; 0 when the skin has no description or the set
// or the variant is out of range.
s32 SkinPart_FindSetOption(Skin* pSkin, int nSet, int nVariant, u64 uId) {
    SkinDesc* pDesc;
    SkinSet* pSet;
    SkinSetVariant* pVariant;
    int i;
    s32 nFirst;

    if (nSet < 0 || pSkin == NULL || pSkin->pModel == NULL || (pDesc = pSkin->pModel->pDesc) == NULL
        || nSet >= pDesc->nSets || nSet < 0) {
        return 0;
    }
    if (nVariant < 0 || nVariant >= (pSet = &pDesc->pSets[nSet])->nVariants) return 0;
    pVariant = &pDesc->pSetVariants[nVariant + pSet->nFirstVariant];
    nFirst = pVariant->nFirstOption;
    for (i = 0; i < pVariant->nOptions; i++) {
        if (pDesc->pSetOptions[nFirst + i].uId == uId) {
            return i;
        }
    }
    return -1;
}

// The option of a set's variant with this name, or -1 (also for no name); 0 when the set or the variant is
// out of range.
static s32 SkinPart_FindSetOptionByName(Skin* pSkin, int nSet, int nVariant, const char* pName) {
    u64 uId;

    if (pName == NULL) return -1;
    SKA_PackName(&uId, pName);
    return SkinPart_FindSetOption(pSkin, nSet, nVariant, uId);
}

// How many links a part's variant has: the other parts' options it sets when it is chosen.
static s32 SkinPart_GetNumVariantLinks(Skin* pSkin, int nPart, int nVariant) {
    SkinDesc* pDesc;

    if (pSkin == NULL || nVariant < 0 || nVariant >= SkinPart_GetNumPartVariants(pSkin, nPart)) return 0;
    pDesc = pSkin->pModel->pDesc;
    return pDesc->pVariants[nVariant + pDesc->pParts[nPart].nFirstVariant].nLinks;
}

// Applies a variant's link: the part it names, when the skin has it, gets the link's option. Choosing one
// part's variant can so change another part.
static void SkinPart_ApplyVariantLink(Skin* pSkin, int nPart, int nVariant, int nLink) {
    SkinDesc* pDesc;
    SkinVariant* pVariant;
    SkinLink* pLink;
    s32 nLinkedPart;

    if (pSkin == NULL) return;
    pDesc = pSkin->pModel->pDesc;
    pVariant = &pDesc->pVariants[nVariant + pDesc->pParts[nPart].nFirstVariant];
    pLink = &pDesc->pLinks[pVariant->nFirstLink + nLink];
    nLinkedPart = SkinPart_FindPart(pSkin, pLink->uPart);
    if (nLinkedPart >= 0 && nLinkedPart < SkinPart_GetNumParts(pSkin)) {
        SkinPart_ChoosePartOption(pSkin, nLinkedPart, pLink->nOption);
    }
}

// Starts drawing a skin for a view: sets the render state (clipping off, the camera's matrices) and hands
// the skin renderer the skin's description and the view's channel overrides. CharRend.c then draws the
// parts with SkinPart_DrawPart. Nothing without a description or render data.
void SkinPart_BeginDraw(Skin* pSkin, int nView) {
    if (pSkin->pModel->pDesc != NULL && (pSkin->uFlags & SKIN_HAS_RENDER_DATA)) {
        RenderState_SetClipMode(GX_CLIP_DISABLE);
        RenderState_SetCameraMatrices();
        RenderState_Flush();
        HwsRender_Begin(0x400);
        HwsRender_SetDesc(pSkin->pModel->pDesc);
        HwsRender_SetOverrideTable(pSkin->apOverride[nView]);
    }
}

// Draws a part as it is chosen, between SkinPart_BeginDraw and SkinPart_EndDraw; nothing when it has no
// variant chosen.
void SkinPart_DrawPart(Skin* pSkin, int nPart, int nView) {
    s32 nVariant;
    s32 nOption;

    if (pSkin->uFlags & SKIN_HAS_RENDER_DATA) {
        nVariant = SkinPart_GetPartVariant(pSkin, nPart, SKINCHOICE_DRAWN);
        nOption = SkinPart_GetPartOption(pSkin, nPart, SKINCHOICE_DRAWN);
        if (nVariant != -1) {
            HwsRender_DrawOption(nPart, nVariant, nOption);
        }
    }
}

void SkinPart_EndDraw(Skin* pSkin) {
    if (pSkin->pModel->pDesc != NULL && (pSkin->uFlags & SKIN_HAS_RENDER_DATA)) {
        HwsRender_End();
    }
}

// Empty: the skin of the golfer readied for its turn is being given its render data (char_skin.c).
void SkinPart_InitSkin_Empty(Skin* pSkin) {
}

// Empty: a skin's render data is being freed.
void SkinPart_ShutdownSkin_Empty(Skin* pSkin) {
}

// Empty: a character's body skin has been posed for a view.
void SkinPart_UpdateSkin_Empty(Skin* pSkin, int nView) {
}

// Sets up the skin's materials anew for the sets that are drawn, with textures from the character's
// dynamic texture group. It is called for each of a golfer's skins: in the menus when new textures are
// swapped in or another golfer or profile comes on show, in a round when the golfer is dressed again.
void SkinPart_SetupMaterials(Skin* pSkin, DynTexGroupT* pDynTex) {
    SkinDesc* pDesc;
    SkinMaterialEntry entry;
    int i;

    if (pSkin == NULL || pSkin->pModel == NULL) return;
    pDesc = pSkin->pModel->pDesc;
    if (pDesc != NULL) {
        for (i = 0; i < pDesc->nMaterials; i++) {
            Mem_cpy(&entry, &pDesc->pMaterialEntries[i], sizeof(SkinMaterialEntry));
            SkinPart_ApplySetsToMaterialEntry(pSkin, &entry, NULL, NULL, SKINCHOICE_DRAWN);
            HwsMaterial_SetupMaterial(&entry, &pDesc->pMaterials[i], pDynTex->pTextureGroup);
        }
    }
}

// Patches a copy of a material entry for the sets as copy nCopy chooses them. Each variant of a set names
// the same number of textures: an entry with one of the first variant's names takes the name in that place
// of the chosen variant, and the chosen option (-1 none). With SKINMATERIALENTRY_UV_FROM_SETS it also takes
// the texture scale and offset the variant picks (the entry's first when that is out of range). ppRecolor
// and pnRecolorMode, unless NULL, get the option's recoloring; with no option *ppRecolor is NULL and
// *pnRecolorMode is left alone. Returns whether the name changed or a recoloring was given.
s32 SkinPart_ApplySetsToMaterialEntry(Skin* pSkin, SkinMaterialEntry* pEntry, f32 (**ppRecolor)[3],
                                      s32* pnRecolorMode, int nCopy) {
    SkinDesc* pDesc;
    int j;
    int nVariant;
    SkinSet* pSet;
    s32 bChanged;
    s32 nUVIndex;
    SkinUVTransform* pUVTransform;
    s32 i;
    SkinSetVariant* pVariant;
    s32 nOption;
    s32 nVariantUVIndex;

    bChanged = 0;
    if (pSkin == NULL || pSkin->pModel == NULL || (pDesc = pSkin->pModel->pDesc) == NULL || pEntry == NULL) {
        return 0;
    }
    nUVIndex = 0;
    for (i = 0; i < pDesc->nSets; i++) {
        pSet = &pDesc->pSets[i];
        for (j = 0; j < pSet->nTexIdsPerVariant; j++) {
            if (pEntry->uId == pDesc->pSetTexIds[pSet->nFirstTexId + j]) {
                nVariant = SkinPart_GetSetVariant(pSkin, i, nCopy);
                nOption = SkinPart_GetSetOption(pSkin, i, nCopy);
                nVariantUVIndex = SkinPart_GetSetVariantUVIndex(pSkin, i, nVariant);
                if (nVariantUVIndex >= 0) {
                    nUVIndex = nVariantUVIndex;
                }
                if (nVariant >= 0 && nVariant < SkinPart_GetNumSetVariants(pSkin, i)) {
                    pVariant = &pDesc->pSetVariants[pSet->nFirstVariant + nVariant];
                    if (nOption >= 0 && nOption < SkinPart_GetNumSetOptions(pSkin, i, nVariant)) {
                        pEntry->nSetOption = pVariant->nFirstOption + nOption;
                    } else {
                        pEntry->nSetOption = -1;
                    }
                    if (nVariant > 0) {
                        bChanged = 1;
                        pEntry->uId = pDesc->pSetTexIds[nVariant * pSet->nTexIdsPerVariant + j
                                                        + pSet->nFirstTexId];
                    }
                }
            }
        }
    }
    if (pEntry->uFlags & SKINMATERIALENTRY_UV_FROM_SETS) {
        if (pEntry->nUVTransforms > 0) {
            if (nUVIndex < 0 || nUVIndex >= pEntry->nUVTransforms) {
                nUVIndex = 0;
            }
            pUVTransform = &pDesc->pUVTransforms[pEntry->nFirstUVTransform + nUVIndex];
            pEntry->uvScaleOffset = *pUVTransform;
        }
    }
    if (ppRecolor != NULL && pnRecolorMode != NULL) {
        if (pEntry->nSetOption >= 0 && pEntry->nSetOption < pDesc->nSetOptions) {
            bChanged = 1;
            *ppRecolor = pDesc->pSetOptions[pEntry->nSetOption].mRecolor;
            *pnRecolorMode = pDesc->pSetOptions[pEntry->nSetOption].nRecolorMode;
        } else {
            *ppRecolor = NULL;
        }
    }
    return bChanged;
}

// Adds a texture to a texture list, with the recoloring it is to be loaded with, unless the list has one
// of that name already.
static void SkinPart_AddToTexList(u64 uId, SkinListEntry* aList, s32* pnList, f32 (*pRecolor)[3],
                                  s32 nRecolorMode) {
    int i;

    for (i = 0; i < *pnList; i++) {
        if (aList[i].uId == uId) return;
    }
    aList[*pnList].uId = uId;
    aList[*pnList].pRecolor = pRecolor;
    aList[*pnList].nRecolorMode = nRecolorMode;
    (*pnList)++;
}

// Adds to a texture list the textures SkinDesc.pOptions entry nOption draws with: one for each pass of
// each of its geoms that is textured, as the sets copy nCopy chooses make it.
static void SkinPart_ListOptionTextures(Skin* pSkin, int nOption, SkinListEntry* aList, s32* pnList,
                                        int nCopy) {
    SkinMaterialEntry entry;
    f32 (*pRecolor)[3];
    s32 nRecolorMode;
    SkinGeom* pGeom;
    s32 nFirstGeomIndex;
    int i;
    int j;
    s32* pMaterialIndex;
    s32 nPasses;
    s32 nGeom;
    SkinDesc* pDesc;

    pDesc = pSkin->pModel->pDesc;
    nFirstGeomIndex = pDesc->pOptions[nOption].nFirstGeomIndex;
    for (i = 0; i < pDesc->pOptions[nOption].nGeoms; i++) {
        nGeom = pDesc->pGeomIndexes[nFirstGeomIndex + i];
        if (nGeom >= 0) {
            pGeom = &pDesc->pGeoms[nGeom];
            if (pGeom->nDraws != 0) {
                nPasses = pDesc->pPassLists[pGeom->nPassList].nPasses;
                pMaterialIndex = &pDesc->pMaterialIndexes[pGeom->nFirstMaterialIndex];
                for (j = 0; j < nPasses; j++) {
                    if (!(pDesc->pMaterialEntries[pMaterialIndex[j]].uFlags & SKINMATERIALENTRY_UNTEXTURED)) {
                        Mem_cpy(&entry, &pDesc->pMaterialEntries[pMaterialIndex[j]],
                                sizeof(SkinMaterialEntry));
                        pRecolor = NULL;
                        SkinPart_ApplySetsToMaterialEntry(pSkin, &entry, &pRecolor, &nRecolorMode, nCopy);
                        SkinPart_AddToTexList(entry.uId, aList, pnList, pRecolor, nRecolorMode);
                    }
                }
            }
        }
    }
}

// Lists the textures the skins' parts need as copy nCopy chooses them, in a new *ppList (the caller frees
// it); for the parts whose name codes are in aAllOptionParts, those of every option of every variant.
// Returns the list's length.
static s32 SkinPart_ListChosenTextures(Skin** apSkins, int nSkins, SkinListEntry** ppList,
                                       u64* aAllOptionParts, int nAllOptionParts, int nCopy) {
    int j;
    s32 nList;
    Skin* pSkin;
    SkinDesc* pDesc;
    u8 bAllOptions;
    int m;
    int i;
    int k;
    int v;
    s32 nMaterials;
    s32 nVariant;
    s32 nOption;

    nMaterials = 0;
    for (i = 0; i < nSkins; i++) {
        if (apSkins[i] != NULL && apSkins[i]->pModel != NULL && apSkins[i]->pModel->pDesc != NULL) {
            nMaterials += apSkins[i]->pModel->pDesc->nMaterials;
        }
    }
    nList = 0;
    *ppList = Circular_MemAllocFunc(nMaterials * sizeof(SkinListEntry), MEMTYPE_HIGH, 0, "SkinPart.c", 1980);
    for (i = 0; i < nSkins; i++) {
        if (apSkins[i] != NULL && apSkins[i]->pModel != NULL && apSkins[i]->pModel->pDesc != NULL) {
            pSkin = apSkins[i];
            pDesc = pSkin->pModel->pDesc;
            for (j = 0; j < SkinPart_GetNumParts(pSkin); j++) {
                bAllOptions = 0;
                nVariant = SkinPart_GetPartVariant(pSkin, j, nCopy);
                nOption = SkinPart_GetPartOption(pSkin, j, nCopy);
                if (aAllOptionParts != NULL) {
                    for (k = 0; k < nAllOptionParts; k++) {
                        if (aAllOptionParts[k] == SkinPart_GetPartId(pSkin, j)) {
                            bAllOptions = 1;
                            break;
                        }
                    }
                }
                if (bAllOptions == 1) {
                    for (v = 0; v < SkinPart_GetNumPartVariants(pSkin, j); v++) {
                        for (m = 0; m < SkinPart_GetNumPartOptions(pSkin, j, v); m++) {
                            SkinPart_ListOptionTextures(
                                pSkin, m + pDesc->pVariants[v + pDesc->pParts[j].nFirstVariant].nFirstOption,
                                *ppList, &nList, nCopy);
                        }
                    }
                } else if (nVariant >= 0 && nOption >= 0) {
                    SkinPart_ListOptionTextures(
                        pSkin,
                        nOption + pDesc->pVariants[nVariant + pDesc->pParts[j].nFirstVariant].nFirstOption,
                        *ppList, &nList, nCopy);
                }
            }
        }
    }
    return nList;
}

// Lists the textures of every option of every variant of the skins' parts, with the sets that are drawn,
// in a new *ppList (the caller frees it). Returns the list's length. Outside the front end char.c keeps
// only these of a character's textures.
s32 SkinPart_ListAllTextures(Skin** apSkins, int nSkins, SkinListEntry** ppList) {
    s32 nList;
    int i;
    int j;
    int k;
    int m;
    Skin* pSkin;
    SkinDesc* pDesc;
    s32 nMaterials;
    s32 nVariant;

    nMaterials = 0;
    for (i = 0; i < nSkins; i++) {
        if (apSkins[i] != NULL && apSkins[i]->pModel != NULL && apSkins[i]->pModel->pDesc != NULL) {
            nMaterials += apSkins[i]->pModel->pDesc->nMaterials;
        }
    }
    *ppList = Circular_MemAllocFunc(nMaterials * sizeof(SkinListEntry), MEMTYPE_HIGH, 0, "SkinPart.c", 2068);
    nList = 0;
    for (i = 0; i < nSkins; i++) {
        if (apSkins[i] != NULL && apSkins[i]->pModel != NULL && apSkins[i]->pModel->pDesc != NULL) {
            pSkin = apSkins[i];
            pDesc = pSkin->pModel->pDesc;
            for (j = 0; j < SkinPart_GetNumParts(pSkin); j++) {
                for (k = 0; k < SkinPart_GetNumPartVariants(pSkin, j); k++) {
                    nVariant = k + pDesc->pParts[j].nFirstVariant;
                    for (m = 0; m < pDesc->pVariants[nVariant].nOptions; m++) {
                        SkinPart_ListOptionTextures(pSkin, m + pDesc->pVariants[nVariant].nFirstOption,
                                                    *ppList, &nList, SKINCHOICE_DRAWN);
                    }
                }
            }
        }
    }
    return nList;
}

// Whether the texture list holds the name code.
static u8 SkinPart_TexListHas(u64 uId, SkinListEntry* aList, int nList) {
    int i;

    for (i = 0; i < nList; i++) {
        if (aList[i].uId == uId) return 1;
    }
    return 0;
}

static u64 SkinPart_TexListGetId(int i, SkinListEntry* aList, int nList) {
    if (nList <= 0 || aList == NULL || i < 0 || i >= nList) return 0;
    return aList[i].uId;
}

// The color matrix entry i's texture is recolored with, or NULL for none.
static f32 (*SkinPart_TexListGetRecolor(int i, SkinListEntry* aList, int nList))[3] {
    if (nList <= 0 || aList == NULL || i < 0 || i >= nList) return NULL;
    return aList[i].pRecolor;
}

static s32 SkinPart_TexListGetRecolorMode(int i, SkinListEntry* aList, int nList) {
    if (nList <= 0 || aList == NULL || i < 0 || i >= nList) return 0;
    return aList[i].nRecolorMode;
}

// Drops from pDynTex every texture the skins don't need for the choices being loaded
// (SKINCHOICE_LOADING). The front end calls it as a texture load starts.
void SkinPart_DropUnusedTextures(Skin** apSkins, int nSkins, DynTexGroupT* pDynTex) {
    int i;
    SkinListEntry* pList;
    int nList;
    s32 nTextures;
    u64 uId;

    if (pDynTex == NULL) return;
    nList = SkinPart_ListChosenTextures(apSkins, nSkins, &pList, NULL, 0, SKINCHOICE_LOADING);
    nTextures = DynTex_GetNumTextures(pDynTex);
    for (i = 0; i < nTextures; i++) {
        uId = DynTex_GetTexIDByIndex(pDynTex, i);
        if (uId != 0 && !SkinPart_TexListHas(uId, pList, nList)) {
            DynTex_Remove(pDynTex, uId);
        }
    }
    DynTex_Compact(pDynTex);
    if (pList != NULL) {
        Circular_MemFreeFunc(pList);
    }
}

// Queues for loading, with its recoloring, each texture the skins need for the choices being loaded
// (SKINCHOICE_LOADING) that pDynTex doesn't hold yet. The parts whose name codes are in aAllOptionParts get
// every option's textures: in a round that is the glove, so it can come off and go back on.
void SkinPart_QueueMissingTextures(Skin** apSkins, int nSkins, DynTexGroupT* pDynTex, u64* aAllOptionParts,
                                   int nAllOptionParts) {
    SkinListEntry* pList;
    s32 nRecolorMode;
    int i;
    int nList;
    u64 uId;
    TX_STextureGroup* pBank;

    pList = NULL;
    if (pDynTex == NULL) return;
    nList = SkinPart_ListChosenTextures(apSkins, nSkins, &pList, aAllOptionParts, nAllOptionParts,
                                        SKINCHOICE_LOADING);
    pBank = DynTex_GetTextureGroup(pDynTex);
    for (i = 0; i < nList; i++) {
        uId = SkinPart_TexListGetId(i, pList, nList);
        if (uId != 0 && TX_uiFindTextureIndexFromID(pBank, uId) == TX_NO_TEXTURE_INDEX) {
            nRecolorMode = SkinPart_TexListGetRecolorMode(i, pList, nList);
            DynTex_AddTextureToAsyncLoadList(uId, SkinPart_TexListGetRecolor(i, pList, nList), nRecolorMode);
        }
    }
    if (pList != NULL) {
        Circular_MemFreeFunc(pList);
    }
}

// Drops from pDynTex the textures a set's variant names, so that they load again with the recoloring of a
// newly chosen option, nOption. Nothing when the set, the variant or the option is out of range.
void SkinPart_DropSetVariantTextures(Skin* pSkin, int nSet, int nVariant, int nOption,
                                     DynTexGroupT* pDynTex) {
    int i;
    SkinSet* pSet;
    SkinDesc* pDesc;

    if (pSkin == NULL || pSkin->pModel == NULL || nSet < 0 || nSet >= SkinPart_GetNumSets(pSkin)) return;
    if (nVariant < 0 || nVariant >= SkinPart_GetNumSetVariants(pSkin, nSet)) return;
    if (nOption < 0 || nOption >= SkinPart_GetNumSetOptions(pSkin, nSet, nVariant)) return;
    pDesc = pSkin->pModel->pDesc;
    pSet = &pDesc->pSets[nSet];
    for (i = 0; i < pSet->nTexIdsPerVariant; i++) {
        SkinPart_DropTexture(pSkin, pDynTex,
                             pDesc->pSetTexIds[i + nVariant * pSet->nTexIdsPerVariant + pSet->nFirstTexId]);
    }
}

static void SkinPart_DropTexture(Skin* pSkin, DynTexGroupT* pDynTex, u64 uId) {
    DynTex_Remove(pDynTex, uId);
}

// Copies one copy of the skin's choices over another (SkinChoiceCopy).
void SkinPart_CopyChoices(Skin* pSkin, int nFrom, int nTo) {
    Mem_cpy(pSkin->aParts[nTo], pSkin->aParts[nFrom], SkinPart_GetNumParts(pSkin) * sizeof(SkinChoice));
    Mem_cpy(pSkin->aSets[nTo], pSkin->aSets[nFrom], SkinPart_GetNumSets(pSkin) * sizeof(SkinChoice));
}

// Sets whether a new choice goes into all four copies of a skin's choices at once, or only into the newest
// (SkinChoiceCopy).
void SkinPart_SetChangeAllCopies(u8 bAll) {
    gSkinChangeAllCopies = bAll;
}

u8 SkinPart_GetChangeAllCopies(void) {
    return gSkinChangeAllCopies;
}

static void SkinPart_InitChangeAllCopies(void) {
    SkinPart_SetChangeAllCopies(1);
}

// Empty: a character's texture bank has been set up.
void SkinPart_InitTextures_Empty(Skin* pSkin, TX_STextureGroup* pBank, int nUnused1, int nUnused2) {
}

// Whether the iterator is on an entry: not once it has stepped past the last one.
u8 SkinIter_IsValid(SkinIter* pIter) {
    return pIter->bValid;
}

void SkinIter_Next(SkinIter* pIter) {
    (*pIter->ppfnNext)(pIter);
}

SkinChannel* SkinIter_GetChannel(SkinIter* pIter) {
    return pIter->pCur;
}

// The number of the channel or geom the iterator is on, in the description's table of them.
s32 SkinIter_GetIndex(SkinIter* pIter) {
    return pIter->nCur;
}

// Makes a description from a file usable: its offsets become pointers, once. One of another version is
// cleared instead, leaving a skin with no parts or sets.
void SkinPart_FixupDesc(SkinDesc* pDesc) {
    if (pDesc->uFlags & SKINDESC_FIXED_UP) return;
    if (pDesc->nVersion != SKINDESC_VERSION) {
        memset(pDesc, 0, sizeof(SkinDesc));
        pDesc->nVersion = SKINDESC_VERSION;
        pDesc->nMinorVersion = SKINDESC_MINOR_VERSION;
        pDesc->uFlags = SKINDESC_FIXED_UP;
        return;
    }
    if (pDesc->pMaterialEntries != NULL) {
        pDesc->pMaterialEntries = (SkinMaterialEntry*)((u8*)pDesc + (uptr)pDesc->pMaterialEntries);
    }
    if (pDesc->pMaterials != NULL) {
        pDesc->pMaterials = (SkinMaterial*)((u8*)pDesc + (uptr)pDesc->pMaterials);
    }
    if (pDesc->pMaterialIndexes != NULL) {
        pDesc->pMaterialIndexes = (s32*)((u8*)pDesc + (uptr)pDesc->pMaterialIndexes);
    }
    if (pDesc->pPassLists != NULL) {
        pDesc->pPassLists = (SkinPassList*)((u8*)pDesc + (uptr)pDesc->pPassLists);
    }
    if (pDesc->pChannels != NULL) {
        pDesc->pChannels = (SkinChannel*)((u8*)pDesc + (uptr)pDesc->pChannels);
    }
    if (pDesc->pChannelIndexes != NULL) {
        pDesc->pChannelIndexes = (s32*)((u8*)pDesc + (uptr)pDesc->pChannelIndexes);
    }
    if (pDesc->pGeoms != NULL) {
        pDesc->pGeoms = (SkinGeom*)((u8*)pDesc + (uptr)pDesc->pGeoms);
    }
    if (pDesc->pParts != NULL) {
        pDesc->pParts = (SkinPartDef*)((u8*)pDesc + (uptr)pDesc->pParts);
    }
    if (pDesc->pVariants != NULL) {
        pDesc->pVariants = (SkinVariant*)((u8*)pDesc + (uptr)pDesc->pVariants);
    }
    if (pDesc->pOptions != NULL) {
        pDesc->pOptions = (SkinOption*)((u8*)pDesc + (uptr)pDesc->pOptions);
    }
    if (pDesc->pLinks != NULL) {
        pDesc->pLinks = (SkinLink*)((u8*)pDesc + (uptr)pDesc->pLinks);
    }
    if (pDesc->pGeomIndexes != NULL) {
        pDesc->pGeomIndexes = (s32*)((u8*)pDesc + (uptr)pDesc->pGeomIndexes);
    }
    if (pDesc->pSets != NULL) {
        pDesc->pSets = (SkinSet*)((u8*)pDesc + (uptr)pDesc->pSets);
    }
    if (pDesc->pSetVariants != NULL) {
        pDesc->pSetVariants = (SkinSetVariant*)((u8*)pDesc + (uptr)pDesc->pSetVariants);
    }
    if (pDesc->pSetTexIds != NULL) {
        pDesc->pSetTexIds = (u64*)((u8*)pDesc + (uptr)pDesc->pSetTexIds);
    }
    if (pDesc->pUnread != NULL) {
        pDesc->pUnread = (u8*)pDesc + (uptr)pDesc->pUnread;
    }
    if (pDesc->pSetOptions != NULL) {
        pDesc->pSetOptions = (SkinSetOption*)((u8*)pDesc + (uptr)pDesc->pSetOptions);
    }
    if (pDesc->pDrawStarts != NULL) {
        pDesc->pDrawStarts = (s16*)((u8*)pDesc + (uptr)pDesc->pDrawStarts);
    }
    if (pDesc->pDrawCounts != NULL) {
        pDesc->pDrawCounts = (s16*)((u8*)pDesc + (uptr)pDesc->pDrawCounts);
    }
    if (pDesc->pUVTransforms != NULL) {
        pDesc->pUVTransforms = (SkinUVTransform*)((u8*)pDesc + (uptr)pDesc->pUVTransforms);
    }
    pDesc->uFlags |= SKINDESC_FIXED_UP;
}

// The description's part with this name code, or -1.
s32 SkinPart_FindDescPart(SkinDesc* pDesc, u64 uId) {
    int i;

    for (i = 0; i < pDesc->nParts; i++) {
        if (pDesc->pParts[i].uId == uId) {
            return i;
        }
    }
    return -1;
}
