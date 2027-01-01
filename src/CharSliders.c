// CharSliders.c: the created golfer's body and face sliders. A character's file says what each slider
// does: the bones it scales, the skin's morph targets it weights, and the sliders it affects or is
// paired with.

#include "engine.h"
#include "character.h"
#include "charstate.h"
#include "golfer.h"

// The byte-swap layouts of the records in the file, each named for its record.
static SwapField gCharSliderBoneDefSwap[5] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
static SwapField gCharSliderBoneRangeSwap[4] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
static SwapField gCharSliderMorphScaleDefSwap[3] = { { 8, 8 }, { 4, 4 }, { 4, 4 } };
static SwapField gCharSliderMorphScaleRangeSwap[4] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
static SwapField gCharSliderRangeEffectSwap[6] = { { 4, 4 }, { 4, 4 }, { 4, 4 },
                                                   { 4, 4 }, { 4, 4 }, { 4, 4 } };
static SwapField gCharSliderPairedToSwap[2] = { { 4, 4 }, { 4, 4 } };
static SwapField gCharSliderGroupSwap[10] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
static SwapField gCharSliderMorphIdSwap[1] = { { 8, 8 } };

// Frees slider definitions and every table they own; NULL is ignored.
void CharSlider_Free(CharSlider_SliderDefinitions_t* pDefs) {
    int i;
    int j;

    if (pDefs != NULL) {
        if (pDefs->pGroups != NULL) {
            for (i = 0; i < pDefs->nSliders; i++) {
                if (pDefs->pGroups[i].pEffects != NULL) {
                    Circular_MemFreeFunc(pDefs->pGroups[i].pEffects);
                }
                if (pDefs->pGroups[i].pPairs != NULL) {
                    Circular_MemFreeFunc(pDefs->pGroups[i].pPairs);
                }
                if (pDefs->pGroups[i].pBoneRanges != NULL) {
                    for (j = 0; j < pDefs->pGroups[i].nBoneRanges; j++) {
                        Circular_MemFreeFunc(pDefs->pGroups[i].pBoneRanges[j].pBones);
                    }
                    Circular_MemFreeFunc(pDefs->pGroups[i].pBoneRanges);
                }
                if (pDefs->pGroups[i].pMorphRanges != NULL) {
                    for (j = 0; j < pDefs->pGroups[i].nMorphRanges; j++) {
                        Circular_MemFreeFunc(pDefs->pGroups[i].pMorphRanges[j].pMorphs);
                    }
                    Circular_MemFreeFunc(pDefs->pGroups[i].pMorphRanges);
                }
            }
            Circular_MemFreeFunc(pDefs->pGroups);
        }
        if (pDefs->pSettings != NULL) {
            Circular_MemFreeFunc(pDefs->pSettings);
        }
        if (pDefs->pMorphIds != NULL) {
            Circular_MemFreeFunc(pDefs->pMorphIds);
        }
        Circular_MemFreeFunc(pDefs);
    }
}

// Builds a character's slider definitions from its file data at *pData and moves *pData past them.
// Each kind of record is stored together for all the sliders, one kind after another. NULL when the
// character has no sliders.
CharSlider_SliderDefinitions_t* CharSlider_CreateDefinitionsFromMem(u8** pData) {
    CharSlider_SliderDefinitions_t* pSliderDefs;
    void* pDest;
    int idxGroups;
    int idxEffects;
    int idxPairs;
    int idxBoneRanges;
    int idxBoneScaleDef;
    int idxMorphRanges;
    int idxMorphScaleDef;
    s32 iNumSliders;
    s32 iNumTargets;

    BYTESWAP_SWAPDATA(pData, (u8*)&iNumSliders, 4, 4);
    BYTESWAP_SWAPDATA(pData, (u8*)&iNumTargets, 4, 4);
    *pData += 8;
    if (iNumSliders <= 0) {
        return NULL;
    }

    pSliderDefs = Circular_MemAllocFunc(sizeof(CharSlider_SliderDefinitions_t), MEMTYPE_LOW, 0,
                                        "CharSliders.c", 1010);
    Mem_set(pSliderDefs, 0, sizeof(CharSlider_SliderDefinitions_t));
    pSliderDefs->nSliders = iNumSliders;
    pSliderDefs->pGroups = Circular_MemAllocFunc(pSliderDefs->nSliders * sizeof(CharSlider_SliderGroup_t),
                                                 MEMTYPE_LOW, 0, "CharSliders.c", 1014);
    Mem_set(pSliderDefs->pGroups, 0, pSliderDefs->nSliders * sizeof(CharSlider_SliderGroup_t));
    pSliderDefs->pSettings = Circular_MemAllocFunc(pSliderDefs->nSliders * sizeof(CharSlider_GameSettings_t),
                                                   MEMTYPE_LOW, 0, "CharSliders.c", 1016);
    Mem_set(pSliderDefs->pSettings, 0, pSliderDefs->nSliders * sizeof(CharSlider_GameSettings_t));
    pSliderDefs->nMorphs = iNumTargets;
    pSliderDefs->pMorphIds = Circular_MemAllocFunc(pSliderDefs->nMorphs * sizeof(u64), MEMTYPE_LOW, 0,
                                                   "CharSliders.c", 1020);
    Mem_set(pSliderDefs->pMorphIds, 0, pSliderDefs->nMorphs * sizeof(u64));

    // the sliders; the pointers stored with them mean nothing here
    for (idxGroups = 0; idxGroups < pSliderDefs->nSliders; idxGroups++) {
        pDest = &pSliderDefs->pGroups[idxGroups];
        ByteSwap_Records((void**)pData, &pDest, gCharSliderGroupSwap, 10, 1);
        pSliderDefs->pGroups[idxGroups].pBoneRanges = NULL;
        pSliderDefs->pGroups[idxGroups].pMorphRanges = NULL;
        pSliderDefs->pGroups[idxGroups].pEffects = NULL;
        pSliderDefs->pGroups[idxGroups].pPairs = NULL;
    }

    // the sliders each one affects, then the ones it is paired with
    for (idxGroups = 0; idxGroups < pSliderDefs->nSliders; idxGroups++) {
        if (pSliderDefs->pGroups[idxGroups].nEffects > 0) {
            pSliderDefs->pGroups[idxGroups].pEffects =
                Circular_MemAllocFunc(pSliderDefs->pGroups[idxGroups].nEffects *
                                          sizeof(CharSlider_RangeEffect_t),
                                      MEMTYPE_LOW, 0, "CharSliders.c", 1039);
            for (idxEffects = 0; idxEffects < pSliderDefs->pGroups[idxGroups].nEffects; idxEffects++) {
                pDest = &pSliderDefs->pGroups[idxGroups].pEffects[idxEffects];
                ByteSwap_Records((void**)pData, &pDest, gCharSliderRangeEffectSwap, 6, 1);
            }
        }
    }
    for (idxGroups = 0; idxGroups < pSliderDefs->nSliders; idxGroups++) {
        if (pSliderDefs->pGroups[idxGroups].nPairs > 0) {
            pSliderDefs->pGroups[idxGroups].pPairs =
                Circular_MemAllocFunc(pSliderDefs->pGroups[idxGroups].nPairs * sizeof(CharSlider_PairedTo_t),
                                      MEMTYPE_LOW, 0, "CharSliders.c", 1053);
            for (idxPairs = 0; idxPairs < pSliderDefs->pGroups[idxGroups].nPairs; idxPairs++) {
                pDest = &pSliderDefs->pGroups[idxGroups].pPairs[idxPairs];
                ByteSwap_Records((void**)pData, &pDest, gCharSliderPairedToSwap, 2, 1);
            }
        }
    }

    // the bone ranges, then the bones of each
    for (idxGroups = 0; idxGroups < pSliderDefs->nSliders; idxGroups++) {
        if (pSliderDefs->pGroups[idxGroups].nBoneRanges > 0) {
            pSliderDefs->pGroups[idxGroups].pBoneRanges =
                Circular_MemAllocFunc(pSliderDefs->pGroups[idxGroups].nBoneRanges *
                                          sizeof(CharSlider_BoneRange_t),
                                      MEMTYPE_LOW, 0, "CharSliders.c", 1067);
            for (idxBoneRanges = 0; idxBoneRanges < pSliderDefs->pGroups[idxGroups].nBoneRanges;
                 idxBoneRanges++) {
                pDest = &pSliderDefs->pGroups[idxGroups].pBoneRanges[idxBoneRanges];
                ByteSwap_Records((void**)pData, &pDest, gCharSliderBoneRangeSwap, 4, 1);
                pSliderDefs->pGroups[idxGroups].pBoneRanges[idxBoneRanges].pBones = NULL;
            }
        }
    }
    for (idxGroups = 0; idxGroups < pSliderDefs->nSliders; idxGroups++) {
        for (idxBoneRanges = 0; idxBoneRanges < pSliderDefs->pGroups[idxGroups].nBoneRanges;
             idxBoneRanges++) {
            if (pSliderDefs->pGroups[idxGroups].pBoneRanges[idxBoneRanges].nBones > 0) {
                pSliderDefs->pGroups[idxGroups].pBoneRanges[idxBoneRanges].pBones =
                    Circular_MemAllocFunc(pSliderDefs->pGroups[idxGroups].pBoneRanges[idxBoneRanges].nBones *
                                              sizeof(CharSlider_BoneDef_t),
                                          MEMTYPE_LOW, 0, "CharSliders.c", 1084);
                for (idxBoneScaleDef = 0;
                     idxBoneScaleDef < pSliderDefs->pGroups[idxGroups].pBoneRanges[idxBoneRanges].nBones;
                     idxBoneScaleDef++) {
                    pDest = &pSliderDefs->pGroups[idxGroups].pBoneRanges[idxBoneRanges]
                                 .pBones[idxBoneScaleDef];
                    ByteSwap_Records((void**)pData, &pDest, gCharSliderBoneDefSwap, 5, 1);
                }
            }
        }
    }

    // the morph target ranges, then the morph targets of each
    for (idxGroups = 0; idxGroups < pSliderDefs->nSliders; idxGroups++) {
        if (pSliderDefs->pGroups[idxGroups].nMorphRanges > 0) {
            pSliderDefs->pGroups[idxGroups].pMorphRanges =
                Circular_MemAllocFunc(pSliderDefs->pGroups[idxGroups].nMorphRanges *
                                          sizeof(CharSlider_MorphScaleRange_t),
                                      MEMTYPE_LOW, 0, "CharSliders.c", 1100);
            for (idxMorphRanges = 0; idxMorphRanges < pSliderDefs->pGroups[idxGroups].nMorphRanges;
                 idxMorphRanges++) {
                pDest = &pSliderDefs->pGroups[idxGroups].pMorphRanges[idxMorphRanges];
                ByteSwap_Records((void**)pData, &pDest, gCharSliderMorphScaleRangeSwap, 4, 1);
                pSliderDefs->pGroups[idxGroups].pMorphRanges[idxMorphRanges].pMorphs = NULL;
            }
        }
    }
    for (idxGroups = 0; idxGroups < pSliderDefs->nSliders; idxGroups++) {
        for (idxMorphRanges = 0; idxMorphRanges < pSliderDefs->pGroups[idxGroups].nMorphRanges;
             idxMorphRanges++) {
            if (pSliderDefs->pGroups[idxGroups].pMorphRanges[idxMorphRanges].nMorphs > 0) {
                pSliderDefs->pGroups[idxGroups].pMorphRanges[idxMorphRanges].pMorphs =
                    Circular_MemAllocFunc(pSliderDefs->pGroups[idxGroups].pMorphRanges[idxMorphRanges]
                                                  .nMorphs *
                                              sizeof(CharSlider_MorphScaleDef_t),
                                          MEMTYPE_LOW, 0, "CharSliders.c", 1117);
                for (idxMorphScaleDef = 0;
                     idxMorphScaleDef < pSliderDefs->pGroups[idxGroups].pMorphRanges[idxMorphRanges].nMorphs;
                     idxMorphScaleDef++) {
                    pDest = &pSliderDefs->pGroups[idxGroups].pMorphRanges[idxMorphRanges]
                                 .pMorphs[idxMorphScaleDef];
                    ByteSwap_Records((void**)pData, &pDest, gCharSliderMorphScaleDefSwap, 3, 1);
                }
            }
        }
    }

    // the ids of the skin's morph targets
    for (idxGroups = 0; idxGroups < pSliderDefs->nMorphs; idxGroups++) {
        pDest = &pSliderDefs->pMorphIds[idxGroups];
        ByteSwap_Records((void**)pData, &pDest, gCharSliderMorphIdSwap, 1, 1);
    }
    return pSliderDefs;
}

// The index of the slider whose id is index, or -1 when there is none.
static int CharSlider_GetSliderIndex(CharSlider_SliderDefinitions_t* pSliderDefs, s32 index) {
    int i;

    if (pSliderDefs == NULL) {
        return -1;
    }
    for (i = 0; i < pSliderDefs->nSliders; i++) {
        if (index == pSliderDefs->pGroups[i].nId) {
            return i;
        }
    }
    return -1;
}

// Gives every slider the value 0 and its whole travel, 0..1.
static void CharSlider_ResetGameSettings(CharSlider_SliderDefinitions_t* pSliderDefs) {
    int i;

    if (pSliderDefs != NULL) {
        for (i = 0; i < pSliderDefs->nSliders; i++) {
            pSliderDefs->pSettings[i].fLow = 0.0f;
            pSliderDefs->pSettings[i].fHigh = 1.0f;
            pSliderDefs->pSettings[i].fValue = 0.0f;
            pSliderDefs->pSettings[i].bFixed = 0;
        }
    }
}

// Sets the sliders from sliderValues: entry n is the slider with id n, in percent of its travel.
static void CharSlider_SetInitialVirtualValues(CharSlider_SliderDefinitions_t* pSliderDefs, int numSliders,
                                               s8* sliderValues) {
    int i;
    int slider;

    for (i = 0; i < numSliders; i++) {
        slider = CharSlider_GetSliderIndex(pSliderDefs, i);
        if (slider >= 0) {
            pSliderDefs->pSettings[slider].fValue = sliderValues[i] / 100.0f;
        }
    }
}

// Keeps every value within 0..0.99999: a range that ends at 1 does not include 1 itself.
static void CharSlider_ClampVirtualValues(CharSlider_SliderDefinitions_t* pSliderDefs) {
    int i;
    CharSlider_GameSettings_t* pGameSetting;

    for (i = 0; i < pSliderDefs->nSliders; i++) {
        pGameSetting = &pSliderDefs->pSettings[i];
        if (pGameSetting->fValue <= 0.0f) {
            pGameSetting->fValue = 0.0f;
        }
        if (pGameSetting->fValue >= 0.99999f) {
            pGameSetting->fValue = 0.99999f;
        }
    }
}

// Keeps paired sliders from both being near full: when the two values, taken as a 2-D vector, are
// longer than the pair allows, both are scaled down to that length.
static void CharSlider_NormalizePairs(CharSlider_SliderDefinitions_t* pSliderDefs) {
    int normalizer;
    int pairNum;
    CharSlider_SliderGroup_t* pNormalizerGroup;
    CharSlider_GameSettings_t* pNormalizerSettings;
    CharSlider_GameSettings_t* pNormalizeeSettings;
    CharSlider_PairedTo_t* pPairInfo;
    f32 vectorLength;
    int normalizee;

    if (pSliderDefs != NULL) {
        for (normalizer = 0; normalizer < pSliderDefs->nSliders; normalizer++) {
            pNormalizerGroup = &pSliderDefs->pGroups[normalizer];
            pNormalizerSettings = &pSliderDefs->pSettings[normalizer];
            if (pNormalizerSettings->bFixed != 1 && pNormalizerGroup->nPairs > 0) {
                for (pairNum = 0; pairNum < pNormalizerGroup->nPairs; pairNum++) {
                    pPairInfo = &pNormalizerGroup->pPairs[pairNum];
                    normalizee = CharSlider_GetSliderIndex(pSliderDefs, pPairInfo->nSliderId);
                    if (normalizee >= 0) {
                        pNormalizeeSettings = &pSliderDefs->pSettings[normalizee];
                        if (pNormalizeeSettings->bFixed == 0) {
                            vectorLength =
                                Math_Sqrt(pNormalizerSettings->fValue * pNormalizerSettings->fValue +
                                          pNormalizeeSettings->fValue * pNormalizeeSettings->fValue);
                            if (!(vectorLength <= pPairInfo->fMaxLength) && vectorLength != 0.0f) {
                                pNormalizerSettings->fValue =
                                    pPairInfo->fMaxLength * (pNormalizerSettings->fValue / vectorLength);
                                pNormalizeeSettings->fValue =
                                    pPairInfo->fMaxLength * (pNormalizeeSettings->fValue / vectorLength);
                            }
                        }
                    }
                }
            }
        }
    }
}

// Lets each slider raise the low end of the travel of the sliders it affects. While its value is
// within an effect's span, how far along the span it is, times the span's length, is added to the
// other slider's low end; the other slider then keeps its place within its new travel. An effect on
// the high end changes nothing: that is at its limit, 1, from the start.
static void CharSlider_PropogateEffects(CharSlider_SliderDefinitions_t* pSliderDefs) {
    int effector;
    int effectNum;
    CharSlider_SliderGroup_t* pEffectorGroup;
    CharSlider_GameSettings_t* pEffectorSettings;
    CharSlider_RangeEffect_t* pEffector;
    CharSlider_GameSettings_t* pEffecteeSettings;
    f32 percent;
    f32 range;
    f32 oldVirtual;
    u8 inRange;
    int effectee;

    if (pSliderDefs != NULL) {
        for (effector = 0; effector < pSliderDefs->nSliders; effector++) {
            pEffectorGroup = &pSliderDefs->pGroups[effector];
            pEffectorSettings = &pSliderDefs->pSettings[effector];
            if (pEffectorGroup->nEffects > 0) {
                for (effectNum = 0; effectNum < pEffectorGroup->nEffects; effectNum++) {
                    pEffector = &pEffectorGroup->pEffects[effectNum];
                    effectee = CharSlider_GetSliderIndex(pSliderDefs, pEffector->nSliderId);
                    if (effectee >= 0) {
                        percent = 0.0f;
                        inRange = 0;
                        range = percent;
                        if (pEffector->fStart < pEffector->fEnd) {
                            if (pEffectorSettings->fValue <= pEffector->fEnd &&
                                pEffectorSettings->fValue >= pEffector->fStart) {
                                range = pEffector->fEnd - pEffector->fStart;
                                inRange = 1;
                                percent = (pEffectorSettings->fValue - pEffector->fStart) / range;
                            }
                        } else if (pEffector->fStart > pEffector->fEnd) {
                            if (pEffectorSettings->fValue <= pEffector->fStart &&
                                pEffectorSettings->fValue >= pEffector->fEnd) {
                                range = pEffector->fStart - pEffector->fEnd;
                                inRange = 1;
                                percent = 1.0f - (pEffectorSettings->fValue - pEffector->fEnd) / range;
                            }
                        }
                        if (inRange) {
                            pEffecteeSettings = &pSliderDefs->pSettings[effectee];
                            if (pEffecteeSettings->fHigh != pEffecteeSettings->fLow) {
                                oldVirtual = (pEffecteeSettings->fValue - pEffecteeSettings->fLow) /
                                             (pEffecteeSettings->fHigh - pEffecteeSettings->fLow);
                            } else {
                                oldVirtual = pEffecteeSettings->fValue;
                            }
                            if (pEffector->uFlags & CHARSLIDER_RANGEEFFECT_LOW) {
                                pEffecteeSettings->fLow += percent * range;
                                pEffecteeSettings->fLow = pEffecteeSettings->fLow < 0.0f ? 0.0f
                                                        : pEffecteeSettings->fLow > 1.0f ? 1.0f
                                                        : pEffecteeSettings->fLow;
                            } else if (pEffector->uFlags & CHARSLIDER_RANGEEFFECT_HIGH) {
                                pEffecteeSettings->fHigh += percent * range;
                                pEffecteeSettings->fHigh = pEffecteeSettings->fHigh < 0.0f ? 0.0f
                                                         : pEffecteeSettings->fHigh > 1.0f ? 1.0f
                                                         : pEffecteeSettings->fHigh;
                            }
                            pEffecteeSettings->fValue =
                                oldVirtual * (pEffecteeSettings->fHigh - pEffecteeSettings->fLow) +
                                pEffecteeSettings->fLow;
                        }
                    }
                }
            }
        }
    }
}

// The scale for a slider at setting: minScale at start, maxScale at end and in between by how far
// along it is; 0 when start equals end. Both callers only pass start < end.
static f32 CharSlider_CalculateActualModAmount(f32 start, f32 end, f32 setting, f32 minScale,
                                               f32 maxScale) {
    f32 percent;

    if (start == end) {
        return 0.0f;
    }
    if (end > start) {
        percent = (setting - start) / (end - start);
        percent = percent < 0.0f ? 0.0f : percent > 1.0f ? 1.0f : percent;
    } else {
        percent = 1.0f - (setting - start) / (start - end);
        percent = percent < 0.0f ? 0.0f : percent > 1.0f ? 1.0f : percent;
    }
    return percent * (maxScale - minScale) + minScale;
}

// Scales the model's bones: each slider scales the bones of the ranges its value is in.
static void CharSlider_SetBoneModifiers(CharSlider_SliderDefinitions_t* pSliderDefs, CharModel* pModel) {
    int i;
    int boneRange;
    int boneDef;
    CharSlider_SliderGroup_t* pGroup;
    CharSlider_GameSettings_t* pSettings;
    CharSlider_BoneRange_t* pRange;
    CharSlider_BoneDef_t* pDef;
    f32 scale;
    int boneID;

    if (pSliderDefs == NULL || pModel == NULL) {
        return;
    }
    for (i = 0; i < pSliderDefs->nSliders; i++) {
        pGroup = &pSliderDefs->pGroups[i];
        pSettings = &pSliderDefs->pSettings[i];
        for (boneRange = 0; boneRange < pGroup->nBoneRanges; boneRange++) {
            pRange = &pGroup->pBoneRanges[boneRange];
            if (pRange->fStart <= pSettings->fValue && pRange->fEnd > pSettings->fValue) {
                for (boneDef = 0; boneDef < pRange->nBones; boneDef++) {
                    pDef = &pRange->pBones[boneDef];
                    scale = CharSlider_CalculateActualModAmount(pRange->fStart, pRange->fEnd,
                                                                pSettings->fValue, pDef->fMinScale,
                                                                pDef->fMaxScale);
                    boneID = SKEL_GetBoneIDFromNameID(pModel, pDef->uId);
                    if (boneID >= 0) {
                        SKEL_ScaleBone(pModel, boneID, pDef->uAxes, scale);
                    }
                }
            }
        }
    }
}

// Weights the skin's morph targets: each slider weights the targets of the ranges its value is in.
// The pose morphs with the same numbers as the targets it sets are unmarked in the blend tree at pNode.
static void CharSlider_SetMorphTargets(CharSlider_SliderDefinitions_t* pSliderDefs, Skin* pSkin,
                                       SKABlendNode* pNode) {
    int i;
    int morphRange;
    int morphDef;
    CharSlider_SliderGroup_t* pGroup;
    CharSlider_GameSettings_t* pSettings;
    CharSlider_MorphScaleRange_t* pRange;
    CharSlider_MorphScaleDef_t* pDef;
    int iTarget;
    f32 scale;

    if (pSliderDefs == NULL || pSkin == NULL) {
        return;
    }
    for (i = 0; i < pSliderDefs->nSliders; i++) {
        pGroup = &pSliderDefs->pGroups[i];
        pSettings = &pSliderDefs->pSettings[i];
        for (morphRange = 0; morphRange < pGroup->nMorphRanges; morphRange++) {
            pRange = &pGroup->pMorphRanges[morphRange];
            if (pRange->fStart <= pSettings->fValue && pRange->fEnd > pSettings->fValue) {
                for (morphDef = 0; morphDef < pRange->nMorphs; morphDef++) {
                    pDef = &pRange->pMorphs[morphDef];
                    scale = CharSlider_CalculateActualModAmount(pRange->fStart, pRange->fEnd,
                                                                pSettings->fValue, pDef->fMinWeight,
                                                                pDef->fMaxWeight);
                    for (iTarget = 0; iTarget < pSliderDefs->nMorphs; iTarget++) {
                        if (pDef->uId == pSliderDefs->pMorphIds[iTarget]) {
                            SkinMorph_SetTargetWeight(pSkin, iTarget, scale);
                            if (iTarget < SKELPOSE_NUM_MORPHS) {
                                SKABlender_ClearMorph(pNode, iTarget);
                            }
                        }
                    }
                }
            }
        }
    }
}

// Reshapes a character's model and skin from numSliders slider values, in percent (the created
// golfer's SkinChoices.aSliders).
void CharSlider_UpdateCharacterBasedOnSliderValues(CharSlider_SliderDefinitions_t* pSliderDefs,
                                                   CharModel* pModel, Skin* pSkin, int numSliders,
                                                   s8* sliderValues, SKABlendNode* pNode) {
    if (pModel == NULL || pSkin == NULL || sliderValues == NULL || pSliderDefs == NULL) {
        return;
    }
    SKEL_ResetBoneScales(pModel);
    CharSlider_ResetGameSettings(pSliderDefs);
    CharSlider_SetInitialVirtualValues(pSliderDefs, numSliders, sliderValues);
    CharSlider_NormalizePairs(pSliderDefs);
    CharSlider_PropogateEffects(pSliderDefs);
    CharSlider_ClampVirtualValues(pSliderDefs);
    CharSlider_SetBoneModifiers(pSliderDefs, pModel);
    CharSlider_SetMorphTargets(pSliderDefs, pSkin, pNode);
}
