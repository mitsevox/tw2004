// char.c: the character object (character.h), for the golfers and the other skinned characters: making one
// from its 'CHR ' object, animating it, standing it on the ground and at its shot, clipping and drawing it,
// and its clubs, clothes and streamed textures. char_tex_manager.c is compiled inside it.

#include "game.h"
#include "charstate.h"
#include "lighting.h"
#include "lldyntex.h"
#include "frontend/fe.h"
#include "unsorted/cull.h"
#include "game_types.h"
#include "endian.h"
#include "ustream.h"
#include "shadow.h"
#include "sitdev.h"

// The golfer's IK chains: from the hips up the spine and right arm to the club head, and the left arm. Split
// screen has a shorter first chain, solved in half the iterations.
TIKLinkParams gIKRightArmLinksSplit[7] = {
    {SKEL_BONE_ROOT, 0.0f, -1, 0.0f, 0.0f},
    {SKEL_BONE_WAIST, 1.0f, -1, 0.0f, 0.0f},
    {SKEL_BONE_S4, 0.5f, -1, 0.0f, 0.0f},
    {SKEL_BONE_RSHLD, 1.0f, -1, 0.0f, 0.0f},
    {SKEL_BONE_RWRST, 0.25f, -1, 0.0f, 0.0f},
    {SKEL_BONE_IGDRIVER, 0.0f, -1, 0.0f, 0.0f},
    {SKEL_BONE_CLUBHEAD, 0.0f, -1, 0.0f, 0.0f},
};
TIKLinkParams gIKRightArmLinks[10] = {
    {SKEL_BONE_ROOT, 0.0f, -1, 0.0f, 0.0f},
    {SKEL_BONE_WAIST, 1.0f, -1, 0.0f, 0.0f},
    {SKEL_BONE_S1, 0.5f, -1, 0.0f, 0.0f},
    {SKEL_BONE_S4, 0.1f, -1, 0.0f, 0.0f},
    {SKEL_BONE_RCOLR, 0.25f, -1, 0.0f, 0.0f},
    {SKEL_BONE_RSHLD, 0.5f, -1, 0.0f, 0.0f},
    {SKEL_BONE_R4RM, 0.5f, -1, 0.0f, 0.0f},
    {SKEL_BONE_RWRST, 0.25f, -1, 0.0f, 0.0f},
    {SKEL_BONE_IGDRIVER, 0.0f, -1, 0.0f, 0.0f},
    {SKEL_BONE_CLUBHEAD, 0.0f, -1, 0.0f, 0.0f},
};
TIKLinkParams gIKLeftArmLinks[5] = {
    {SKEL_BONE_S4, 0.0f, -1, 0.0f, 0.0f},
    {SKEL_BONE_LCOLR, 0.25f, -1, 0.0f, 0.0f},
    {SKEL_BONE_LSHLD, 0.5f, -1, 0.0f, 0.0f},
    {SKEL_BONE_L4RM, 0.0f, -1, 0.0f, 0.0f},
    {SKEL_BONE_LWRST, 0.0f, -1, 0.0f, 0.0f},
};
TIKChainParams gIKChainParams[2] = {
    {gIKRightArmLinks, sizeof(gIKRightArmLinks) / sizeof(gIKRightArmLinks[0]), 20, 0.01f},
    {gIKLeftArmLinks, sizeof(gIKLeftArmLinks) / sizeof(gIKLeftArmLinks[0]), 20, 0.01f},
};
TIKChainParams gIKChainParamsSplit[2] = {
    {gIKRightArmLinksSplit, sizeof(gIKRightArmLinksSplit) / sizeof(gIKRightArmLinksSplit[0]), 10, 0.01f},
    {gIKLeftArmLinks, sizeof(gIKLeftArmLinks) / sizeof(gIKLeftArmLinks[0]), 20, 0.01f},
};
// Per club class, the names Character_SetClubStatesForCharacter dresses the clubs by: the part, then
// the head, shaft and grip sets, each with its variant.
char gClubPartNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1] = {
    "Drivers", "Fairwaywoods", "Putters", "3Irons", "7Irons", "Wedges"
};
char gClubShaftSetNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1] = {
    "fwd_shaft", "fwd_shaft", "pwi_shaft", "pwi_shaft", "pwi_shaft", "pwi_shaft"
};
char gClubShaftVariantNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1] = {
    "Defaults", "Defaults", "Defaults", "Defaults", "Defaults", "Defaults"
};
char gClubHeadSetNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1] = {
    "EA_Driver", "EA_Fairway", "EA_Putter", "EA_3Iron", "EA_7Iron", "EA_Wedge"
};
char gClubHeadVariantNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1] = {
    "Defaults", "Defaults", "Defaults", "Defaults", "Defaults", "Defaults"
};
char gClubGripSetNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1] = {
    "fwd_grip", "fwd_grip", "pwi_grip", "pwi_grip", "pwi_grip", "pwi_grip"
};
char gClubGripVariantNames[CLUBCLASS_NUM][SKA_NAME_LENGTH + 1] = {
    "Defaults", "Defaults", "Defaults", "Defaults", "Defaults", "Defaults"
};

#include "../src/char_tex_manager.c"

static void Character_SetClubStatesForCharacter(TCharacter* pCharacter, int nSlot, SkinChoices* pChoices);
static f32 LLMath_DotProduct(f32* A, f32* B);
static void  CharacterTex_Init(void);
static void  CharacterTex_Close(void);
static void  CharacterTex_ReleasePoolEntries(TCharacter* pCharacter);
static void  CharacterTex_PreHoleInit(void);
static void  CharacterTex_StartStreamingPlayers(int nPlayer);
static void  Character_LoadSacFromStream(TStreamData* pObject);
static void  Character_RegisterSacStreamClient(void);
static void  Character_UnregisterSacStreamClient(void);
static TCharacter* Character_CreateFromMem(u8* pData, int nUnused, int nClubSet, int nGolferId,
                                           u8 bCrAPGolfer, SkinChoices* pChoices);
static CharSkinSet* Character_CreateClubSkinSet(u8* pData);
static TCharacter* Character_Create(void);
static void  Character_SetSkin(TCharacter* pCharacter, Skin* pSkin);
static void  Character_SetPreferedPos(TCharacter* pCharacter);
static void  Character_FreeClubSkinSets(CharSkinSet* pSet);
static f32 (*Character_GetRootMatrix(TCharacter* pCharacter))[4];                  // the hips' matrix
static TCharacter* Character_Add(TCharacter* pCharacter);
static void  Character_UpdateTestPoints(TCharacter* pCharacter);
static f32   Character_GetTerrainHeightAndNormal(TCharacter* pCharacter, f32* testPoint, f32** pNormal);
static void  Character_ClubStreamCallbackIG(TStreamData* pObject);
static void  Character_ClubStreamCallbackFE(TStreamData* pObject);
static void  Character_GolferStreamCallbackIG(TStreamData* pObject);
static void  Character_GolferStreamCallbackFE(TStreamData* pObject);
static void  SkeletalObject_StreamCallback(TStreamData* pObject);
static void  Character_ResetBlenders(TCharacter* pCharacter);
static void  Character_GetBonePos_FromIndex(TCharacter* pCharacter, int boneIndex, f32* pos);
static f32   Character_ComputeMaxVisableDistance(TCharacter* pCharacter, int bSplitScreen);
static f32   Character_ComputeMaxVisableShadowDistance(TCharacter* pCharacter, int bSplitScreen);
static void  Character_KeepClubOutOfGround(TCharacter* pCharacter);
static void  Character_IKLegsToGround(TCharacter* pCharacter, u8 bRightLeg, u8 bLeftLeg);
static void  Character_IKLegToGround(TCharacter* pCharacter, TGD_TerrainInfo* pTID, int nLeg, int nHip,
                                     int nKnee, int nAnkle, int nToe, int nAnklePoint, int nToePoint);
static void  Character_CalculateClipPoints(TCharacter* pCharacter);
static void  Character_SetupForShot(TCharacter* pCharacter);
static void  LLMath_Subtract(f32* src1, f32* src2, f32* dest);
static void  Character_BeginLoadTexturesCallbackIG(void* pArg);
static void  Character_RequestClothesUpdateIG(int nPlayer);
static void  Character_GetBonePosSwapIfLefty(TCharacter* pCharacter, ReferencedBoneID boneID, f32* pos);
static void  LLMath_Add3(f32* src1, f32* src2, f32* dest);
static void  LLMath_Subtract3(f32* src1, f32* src2, f32* dest);
static void  Character_SwapTexEntries(u8* pData, int nBytes);
static void  Character_SwapTexPalettes(u8* pData, int nBytes);
static void  LLMath_Add(f32* src1, f32* src2, f32* dest);
static f32 (*Character_GetBoneMatrixSwapIfLefty(TCharacter* pCharacter, ReferencedBoneID boneID))[4];
static f32 (*Character_GetBoneMatrix_FromIndex(TCharacter* pCharacter, int boneIndex))[4];
static void  CharSkinRef_Init(Skin* pSkin, CharSkinRef* pRef, s32 nSize);
static void  CharSkinRef_Free(void* p);
static void  Character_SelectShotType(TCharacter* pCharacter, int shotType);

s32 gCharTexStreamedPlayer;     // the player Character_PrepareForRendering dressed last; -1 none
s32 gNumCharacters;             // how many characters gCharacters holds

// a golfer's IK chains
TIKInit gIKInit = { gIKChainParams, sizeof(gIKChainParams) / sizeof(gIKChainParams[0]) };
// the same in split screen
TIKInit gIKInitSplit = { gIKChainParamsSplit, sizeof(gIKChainParamsSplit) / sizeof(gIKChainParamsSplit[0]) };
s32 gMaxBlendClips = 3;         // the most clips a blend node mixes (6, 4 in split screen, in game)
// The clubs: one set, or one per view in split screen.
CharSkinSet* gClubSkinSets[VIEWCONTROLLER_NUM_COURSE_VIEWS] = { NULL, NULL };

u64 gClubBoneIds[CLUBCLASS_NUM];   // the club bones' names, each as one number ("IGdriver", -, ...)
TCharacter* gCharacters[MAX_CHARACTERS];   // every character made (Character_Add)
CharPool gCharDynTexPool;       // the characters' dynamic textures (CharacterTex_TakePoolEntries)
f32 gCharSupportingNormal[4];   // } the ground normals below and above a foot's test point
f32 gCharCoveringNormal[4];     // } (Character_GetTerrainHeightAndNormal)

// fake match: never called, puts these constants right after FrontEnd_OrderConstants' 1.0f
static void Character_OrderConstants(void) {
    sinf(1073741824.0f);
    sinf(0.0f);
    sinf(TER_MIN_GROUND_HEIGHT);
    sinf(3.0f);
}

// Clears the character's tags (TCharacter.aTags): none set, each at a time that never comes.
static void Character_ResetSKATags(TCharacter* pCharacter) {
    s32 i;

    for (i = 0; i < SKATAG_NUM; i++) {
        pCharacter->aTags[i].bSet = 0;
        pCharacter->aTags[i].fTime = 1073741824.0f;
    }
}

// Sets the character's tags for clip pSKA, which starts at time T0: the clip's own tags at T0 plus their
// time in the clip, and no others. A camera shake at the clip's very start is left out.
void Character_InitSKATags(TCharacter* pCharacter, TSkeletonAnimation* pSKA, f32 T0) {
    u32 id;
    int i;

    Character_ResetSKATags(pCharacter);
    if (pSKA->pTags != NULL) {
        for (i = 0; i < pSKA->nTags; i++) {
            id = pSKA->pTags[i].uId;
            if (id < SKATAG_SHAKE_FIRST || id > SKATAG_SHAKE_LAST || pSKA->pTags[i].fTime > 0.0f) {
                pCharacter->aTags[id].bSet = 1;
                pCharacter->aTags[id].fTime = T0 + pSKA->pTags[i].fTime;
            }
        }
    }
}

// A random morph library of group nGroup of the character's slot's 'MAL ' bank, for char_state.c to play on
// its face, or NULL when there is no bank or the group is empty.
MtaLib* Character_GetRandomMtaLib(TCharacter* pCharacter, int nGroup, int nUnused) {
    MtaLib* pLib = NULL;
    int nNum = 0;
    MalBank* pBank;

    if ((pBank = MtaLib_GetBank(pCharacter->nSlot)) != NULL) {
        pLib = MtaLib_GetRandom(pBank, nGroup, &nNum, nUnused);
    }
    return pLib;
}

// Picks the character's clip for group nGroup and emotion nStyle from its animation library, by its club
// class and clip key as well (a fairway wood has the driver's clips), and keeps it in pCurClip. pName asks
// for a clip by name (SKALIB_PickClip).
TSkeletonAnimation* Character_PickClip(TCharacter* pCharacter, int nGroup, int nStyle, const char* pName) {
    u32 uFlags = 0;
    int nClub = pCharacter->nClubClass;
    TSkeletonAnimation* pClip;

    if (nClub == CLUBCLASS_FAIRWAY_WOOD) {
        nClub = CLUBCLASS_DRIVER;
    }
    pClip = SKALIB_PickClip(pCharacter->nPlayer, pCharacter->pLib, nGroup, nStyle, nClub,
                            pCharacter->nClipKey, &uFlags, pName);
    if (uFlags & SKALIB_NO_CLIPS) {
        pCharacter->anim.uFlags |= SKATIME_UNREAD_200;
    } else {
        pCharacter->anim.uFlags &= ~SKATIME_UNREAD_200;
    }
    if (uFlags & SKALIB_NO_KEY_CLIPS) {
        pCharacter->anim.uFlags |= SKATIME_UNREAD_400;
    } else {
        pCharacter->anim.uFlags &= ~SKATIME_UNREAD_400;
    }
    pCharacter->pCurClip = pClip;
    return pClip;
}

// Starts a blend node's pose off as the character's body skin's rest pose: every bone may be blended
// (aPosBlendBits, aRotBlendBits) but none counts as set by a clip yet (aRotBits, aPosBits). Without a skin
// the pose is left alone.
void Character_InitBoneState(TCharacter* pCharacter, TSkeletonState* pState) {
    int i;
    Skin* pSkin = pCharacter->pSkin;

    if (pSkin != NULL) {
        BitArray_ClearArray(pState->aRotBits, SKEL_MAX_BONES);
        BitArray_ClearArray(pState->aPosBits, SKEL_MAX_BONES);
        BitArray_FillArray(pState->aPosBlendBits, SKEL_MAX_BONES);
        BitArray_FillArray(pState->aRotBlendBits, SKEL_MAX_BONES);
        for (i = 0; i < pCharacter->pSkeleton->nBones; i++) {
            Quat_Copy(pSkin->pose.aBones[i].qRot, pState->aBones[i].qRot);
            Quat_Copy(pSkin->pose.aBones[i].vPos, pState->aBones[i].vPos);
        }
    }
}

// Sets only the bit arrays as Character_InitBoneState does.
void Character_InitBoneStateBits(TCharacter* pCharacter, TSkeletonState* pState) {
    if (pCharacter->pSkin != NULL) {
        BitArray_FillArray(pState->aPosBlendBits, SKEL_MAX_BONES);
        BitArray_FillArray(pState->aRotBlendBits, SKEL_MAX_BONES);
        BitArray_ClearArray(pState->aRotBits, SKEL_MAX_BONES);
        BitArray_ClearArray(pState->aPosBits, SKEL_MAX_BONES);
    }
}

// Reads the ground height under the four foot test points into aGroundHeights, where there is ground, and
// with updateNormals the ground's normal into aGroundNormals (straight up where there is none).
// nFootPointStart was to do one foot per call, in turn, but it is set to -1 first, so every call does both.
void Character_UpdateFeetTerrainInfo(TCharacter* pCharacter, int updateNormals) {
    f32* pNormal;
    f32 alt;
    int i;
    int iCnt;
    int iStep;

    if (Ter_GetTGD() != NULL) {
        pCharacter->nFootPointStart = -1;
        if (pCharacter->nFootPointStart < 0) {
            pCharacter->nFootPointStart = 0;
            iCnt = CHARACTER_NUM_FOOT_POINTS - 1;
            iStep = 1;
        } else {
            iCnt = 2;
            iStep = 2;
        }
        for (i = 0; i <= iCnt; i += iStep) {
            alt = Character_GetTerrainHeightAndNormal(
                    pCharacter, pCharacter->aTestPoints[i + pCharacter->nFootPointStart], &pNormal);
            if (!(alt < TER_MIN_GROUND_HEIGHT)) {
                pCharacter->aGroundHeights[i + pCharacter->nFootPointStart] = alt;
            }
            if (updateNormals) {
                if (alt < TER_MIN_GROUND_HEIGHT) {
                    pCharacter->aGroundNormals[i + pCharacter->nFootPointStart][0] = 0.0f;
                    pCharacter->aGroundNormals[i + pCharacter->nFootPointStart][1] = 1.0f;
                    pCharacter->aGroundNormals[i + pCharacter->nFootPointStart][2] = 0.0f;
                    pCharacter->aGroundNormals[i + pCharacter->nFootPointStart][3] = 0.0f;
                } else {
                    LLMath_CopyVec(pNormal, pCharacter->aGroundNormals[i + pCharacter->nFootPointStart]);
                }
            }
        }
        pCharacter->nFootPointStart++;
        if (pCharacter->nFootPointStart >= 2) {
            pCharacter->nFootPointStart = 0;
        }
    }
}

// The height of the ground testPoint stands on, with *pNormal pointed at a static copy of its normal, or
// TER_NO_GROUND when there is none or it is the cup. The ground above the point (covering) is taken over the
// ground below it (supporting) when it is less than 1 above the point, when the two are less than 0.05 apart,
// when the one below is water or not playable, or when there is none below.
static f32 Character_GetTerrainHeightAndNormal(TCharacter* pCharacter, f32* testPoint, f32** pNormal) {
    f32 tmpPoint[4];
    f32 supportingHeight;
    f32 coveringHeight;
    const TGD_MaterialInfo* supportingSurface;
    const TGD_MaterialInfo* coveringSurface;
    TGD_TerrainInfo* pTID;

    if (pCharacter != NULL) {
        if ((pTID = Ter_GetTGD()) != NULL) {
            LLMath_CopyVec(testPoint, tmpPoint);
            tmpPoint[1] += 0.66f / 12.0f;
            Ter_GetEnclosingGroundData(pTID, tmpPoint,
                                       &supportingHeight, &supportingSurface, gCharSupportingNormal,
                                       &coveringHeight, &coveringSurface, gCharCoveringNormal);
            if (!(coveringHeight < TER_MIN_GROUND_HEIGHT)) {
                if (supportingHeight < TER_MIN_GROUND_HEIGHT ||
                    supportingSurface->lieID == SURFCLASS_WATER_e ||
                    supportingSurface->lieID == SURFCLASS_NOT_PLAYABLE_e ||
                    coveringHeight - supportingHeight < 0.05f ||
                    coveringHeight < 1.0f + testPoint[1]) {
                    if (coveringSurface->lieID == SURFCLASS_CUP_e ||
                        coveringSurface->lieID == SURFCLASS_CUP_GREEN_e) {
                        return TER_NO_GROUND;
                    }
                    *pNormal = gCharCoveringNormal;
                    return coveringHeight;
                }
            } else if (supportingHeight < TER_MIN_GROUND_HEIGHT) {
                goto none;  // fake match: puts this return after the supporting height's
            }
            if (supportingSurface->lieID == SURFCLASS_CUP_e ||
                supportingSurface->lieID == SURFCLASS_CUP_GREEN_e) {
                return TER_NO_GROUND;
            }
            *pNormal = gCharSupportingNormal;
            return supportingHeight;
        none:
            return TER_NO_GROUND;
        }
        return TER_NO_GROUND;
    }
    return TER_NO_GROUND;
}

// Moves a golfer's test points with its bones. The feet's come from the points Character_SetSkin kept in
// the skin or, before it has, are set out from the toe and ankle bones along the toe's axes by the
// skeleton's foot lengths. The club's is its class's club point, through the club bone.
static void Character_UpdateTestPoints(TCharacter* pCharacter) {
    f32 (*pClubMtx)[4];
    f32 (*pMat_LToe)[4];
    f32 (*pMat_RToe)[4];
    f32 (*pMat_LFoot)[4];
    f32 (*pMat_RFoot)[4];
    f32 rht;
    f32 lht;

    if (!Character_IsHuman(pCharacter)) {
        return;
    }
    pClubMtx = Character_GetBoneMatrix(pCharacter, SKEL_BONE_IGDRIVER);
    if (pCharacter->pSkin->bFootPoints) {
        pMat_LToe = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_LTOE);
        pMat_RToe = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_RTOE);
        pMat_LFoot = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_LANKL);
        pMat_RFoot = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_RANKL);
        LLMath_mat44fltMultiply(pMat_RToe, (Vec4*)pCharacter->pSkin->aFootPoints[TESTPOINT_RTOE],
                                (Vec4*)pCharacter->aTestPoints[TESTPOINT_RTOE]);
        LLMath_mat44fltMultiply(pMat_LToe, (Vec4*)pCharacter->pSkin->aFootPoints[TESTPOINT_LTOE],
                                (Vec4*)pCharacter->aTestPoints[TESTPOINT_LTOE]);
        LLMath_mat44fltMultiply(pMat_RFoot, (Vec4*)pCharacter->pSkin->aFootPoints[TESTPOINT_RANKLE],
                                (Vec4*)pCharacter->aTestPoints[TESTPOINT_RANKLE]);
        LLMath_mat44fltMultiply(pMat_LFoot, (Vec4*)pCharacter->pSkin->aFootPoints[TESTPOINT_LANKLE],
                                (Vec4*)pCharacter->aTestPoints[TESTPOINT_LANKLE]);
    } else {
        rht = 0.8f * pCharacter->pSkeleton->fRightFootLen;
        lht = 0.8f * pCharacter->pSkeleton->fLeftFootLen;
        pMat_LToe = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_LTOE);
        pMat_RToe = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_RTOE);
        pMat_LFoot = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_LANKL);
        pMat_RFoot = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_RANKL);
        LLMath_AddScale(pMat_RToe[3], pMat_RToe[1], pCharacter->pSkeleton->fRightFootLen,
                        pCharacter->aTestPoints[TESTPOINT_RTOE]);
        LLMath_AddScale(pMat_LToe[3], pMat_LToe[1], pCharacter->pSkeleton->fLeftFootLen,
                        pCharacter->aTestPoints[TESTPOINT_LTOE]);
        LLMath_AddScale(pMat_RFoot[3], pMat_RToe[2], rht, pCharacter->aTestPoints[TESTPOINT_RANKLE]);
        LLMath_AddScale(pMat_LFoot[3], pMat_LToe[2], lht, pCharacter->aTestPoints[TESTPOINT_LANKLE]);
        LLMath_AddScale(pCharacter->aTestPoints[TESTPOINT_RTOE], pMat_RToe[2], 0.25f * rht,
                        pCharacter->aTestPoints[TESTPOINT_RTOE]);
        LLMath_AddScale(pCharacter->aTestPoints[TESTPOINT_LTOE], pMat_LToe[2], 0.25f * lht,
                        pCharacter->aTestPoints[TESTPOINT_LTOE]);
    }
    if (pCharacter->pClubSet != NULL && pClubMtx != NULL) {
        LLMath_mat44fltMultiply(pClubMtx, (Vec4*)pCharacter->pClubSet->aClubPoints[pCharacter->nClubClass],
                                (Vec4*)pCharacter->aTestPoints[TESTPOINT_CLUB]);
    }
}

// Keeps the club out of the ground: with the feet on fairly level ground, a club whose point is under the
// ground and whose shaft points down into it is drawn shorter along the shaft, so that the point comes up to
// the surface. A club that would lose a quarter of its length or more is left as it is.
static void Character_KeepClubOutOfGround(TCharacter* pCharacter) {
    f32 vNormal[4];
    f32 (*pMtx)[4];
    TGD_TerrainInfo* pCourse;
    f32 fHeight;
    f32 fUnder;
    f32 fDot;
    f32 fLength;
    f32 fHead;

    if (pCharacter->pClubSet != NULL && pCharacter->vAvgGroundNormal[1] > 0.9f) {
        pMtx = Character_GetBoneMatrix(pCharacter, SKEL_BONE_IGDRIVER);
        if (pMtx != NULL && (pCourse = Ter_GetTGD()) != NULL) {
            fHeight = Ter_GetCoveringGroundHeightAndNormal(pCourse, pCharacter->aTestPoints[TESTPOINT_CLUB],
                                                          vNormal);
            if (!(fHeight < TER_MIN_GROUND_HEIGHT)) {
                fUnder = fHeight - pCharacter->aTestPoints[TESTPOINT_CLUB][1];
                if (fUnder < 0.0f) {
                    return;
                }
            } else {
                return;
            }
            fDot = -LLMath_DotProduct(pMtx[1], vNormal);
            if (fDot > 0.707f) {
                fHead = pCharacter->pClubSet->aHeadHeights[pCharacter->nClubClass];
                fLength = (fHead - fUnder * vNormal[1] / fDot) / fHead;
                if (fLength > 0.75f) {
                    LLMath_Scale3(fLength, pMtx[1], pMtx[1]);
                    SKEL_UpdateSkinningMatrix(pCharacter->pSkeleton, pMtx, SKEL_BONE_IGDRIVER);
                }
            }
        }
    }
}

// Advances the character's animation by dt: its animation players and blend trees, the pose (the club head at
// the club class's height), the bones, the golfer's feet and club against the ground and its swing IK, and
// the chains of its hair, chest and clothes. Without forceUpdate a golfer stands still in GS_WAIT, and any
// other character when it came no nearer to the camera than it is drawn at. A paused player
// (SKATIME_PAUSED) is held here once its pose is made, before the bones are transformed.
void Character_UpdateAnimation(TCharacter* pCharacter, int forceUpdate, f32 dt) {
    u32 boneMaskAll[4];
    int bSetupForShot = 0;
    u8 bDoRightLegIk = 0;
    u8 bDoLeftLegIk = 0;
    f32* pClubHeadPos;
    int i;

    if (pCharacter == NULL) {
        return;
    }
    if (pCharacter->anim.uFlags & SKATIME_HELD) {
        pCharacter->bPosed = 0;
        return;
    }
    if (pCharacter->uCharFlags & CHARACTER_HIDDEN) {
        return;
    }
    if (!forceUpdate) {
        if (Character_IsHuman(pCharacter)) {
            if ((s8)GOLFERSTATE_GetCurrentState(pCharacter->nPlayer) == GS_WAIT) {
                return;
            }
        } else if (pCharacter->fNearestCamDist >
                   Character_ComputeMaxVisableDistance(pCharacter, gSession.nSplitScreen)) {
            pCharacter->fNearestCamDist = 1073741824.0f;
            pCharacter->bPosed = 0;
            return;
        }
    }
    pCharacter->fNearestCamDist = 1073741824.0f;
    if (pCharacter->uCharFlags & CHARACTER_SETUP_FOR_SHOT) {
        Character_SetupForShot(pCharacter);
        bSetupForShot = 1;
    }
    if (pCharacter->nCurState == CHARANIM_HOLD_END && pCharacter->nTargetState == CHARANIM_HOLD_END) {
        SKATime_Idle(pCharacter, pCharacter->nPlayer, &pCharacter->anim, &pCharacter->blend, dt);
    } else if (pCharacter->uCharFlags & CHARACTER_FAST_ANIM) {
        SKATime_Update(&pCharacter->anim, &pCharacter->blend, 5.0f * dt);
    } else {
        SKATime_Update(&pCharacter->anim, &pCharacter->blend, dt);
        if (pCharacter->anim.uFlags & SKATIME_WRAPPED) {
            pCharacter->anim.uFlags &= ~SKATIME_WRAPPED;
            if (pCharacter->pCurClip != NULL && pCharacter->pCurClip->pMtaLib != NULL) {
                CharacterState_PlayClipMorphs(pCharacter, pCharacter->pCurClip->pMtaLib, 0, 0.5f);
            }
        }
    }
    SKA_SetLeftHanded(pCharacter->pSkeleton->bLeftHanded);
    if (!gSession.bLowDetail) {
        SKATime_Update(&pCharacter->morphAnim, &pCharacter->morphBlend, dt);
    }
    if (Character_IsHuman(pCharacter)) {
        CharacterState_UpdateSKAState(pCharacter);
        if (!gSession.bLowDetail) {
            CharacterState_UpdateMorphState(pCharacter);
        }
    }
    if (pCharacter->pSkeleton->pIKSkeleton != NULL) {
        SKEL_PreTransformIKSkeleton(pCharacter->pSkeleton);
    }
    if (pCharacter->blend.pPose != NULL) {
        SKABlender_Update(pCharacter, &pCharacter->blend, pCharacter->pSkeleton, pCharacter->anim.fTime);
        if (Character_IsHuman(pCharacter) && pCharacter->pClubSet != NULL) {
            pClubHeadPos = pCharacter->blend.pPose->aBones[pCharacter->nClubHeadBone].vPos;
            pClubHeadPos[1] = pCharacter->pClubSet->aHeadHeights[pCharacter->nClubClass];
        }
        SKEL_UpdateState(pCharacter->pSkeleton, pCharacter->blend.pPose, 0);
        if (Character_IsHuman(pCharacter)) {
            if (BitArray_TestBit(pCharacter->blend.pPose->aRotBits,
                                 SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RHIP)) ||
                BitArray_TestBit(pCharacter->blend.pPose->aRotBits,
                                 SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RKNEE)) ||
                BitArray_TestBit(pCharacter->blend.pPose->aRotBits,
                                 SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RANKL)) ||
                BitArray_TestBit(pCharacter->blend.pPose->aRotBits,
                                 SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RTOE))) {
                bDoRightLegIk = 1;
            }
            if (BitArray_TestBit(pCharacter->blend.pPose->aRotBits,
                                 SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_LHIP)) ||
                BitArray_TestBit(pCharacter->blend.pPose->aRotBits,
                                 SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_LKNEE)) ||
                BitArray_TestBit(pCharacter->blend.pPose->aRotBits,
                                 SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_LANKL)) ||
                BitArray_TestBit(pCharacter->blend.pPose->aRotBits,
                                 SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_LTOE))) {
                bDoLeftLegIk = 1;
            }
        }
    }
    if (!gSession.bLowDetail && Character_IsHuman(pCharacter) && pCharacter->morphBlend.pPose != NULL) {
        SKABlender_Update(pCharacter, &pCharacter->morphBlend, pCharacter->pSkeleton,
                          pCharacter->morphAnim.fTime);
        SKN_ApplyPoseMorphWeights(pCharacter->pSkin, pCharacter->morphBlend.pPose);
    }
    if (pCharacter->anim.uFlags & SKATIME_PAUSED) {
        pCharacter->anim.uFlags |= SKATIME_HELD;
        return;
    }
    if (pCharacter->pfnPreBones != NULL) {
        pCharacter->pfnPreBones();
    }
    BitArray_FillArray(boneMaskAll, SKEL_MAX_BONES);
    SKEL_TransformBones(pCharacter->pSkeleton, boneMaskAll);
    if (Character_IsHuman(pCharacter)) {
        Character_UpdateTestPoints(pCharacter);
        Character_UpdateFeetTerrainInfo(pCharacter, bSetupForShot ||
                                                    pCharacter->nCurState != CHARANIM_ADDRESS ||
                                                    pCharacter->bFidgeting == 1);
        if (pCharacter->nCurState == CHARANIM_PRESHOT ||
            pCharacter->nCurState == CHARANIM_NONE ||
            pCharacter->nCurState == CHARANIM_REACTION ||
            (pCharacter->nCurState == CHARANIM_TAP_IN &&
             !(pCharacter->uCharFlags & CHARACTER_STANCE_ON_SLOPE)) ||
            pCharacter->nCurState == CHARANIM_ADDRESS ||
            pCharacter->nCurState == CHARANIM_REMOVE_BALL) {
            Character_PlaceFeetOnGround(pCharacter);
        }
        Character_IKLegsToGround(pCharacter, bDoRightLegIk, bDoLeftLegIk);
    }
    if (Character_IsHuman(pCharacter)) {
        if (pCharacter->pSkeleton->pIKSkeleton != NULL) {
            SKEL_PostTransformIKSkeleton(pCharacter);
        }
        Character_KeepClubOutOfGround(pCharacter);
    }
    pCharacter->bPosed = 0;
    Character_CalculateClipPoints(pCharacter);
    if (Character_IsHuman(pCharacter)) {
        SKEL_UpdateDynChain(pCharacter->pSkeleton, pCharacter->pSkeleton->pPonytailChain, dt);
        SKEL_UpdateDynChain(pCharacter->pSkeleton, pCharacter->pSkeleton->pRightChestChain, dt);
        SKEL_UpdateDynChain(pCharacter->pSkeleton, pCharacter->pSkeleton->pLeftChestChain, dt);
        for (i = 0; i < DYNCHAIN_NUM_PANTS; i++) {
            SKEL_UpdateDynChain(pCharacter->pSkeleton, pCharacter->pSkeleton->apPantChains[i], dt);
        }
        for (i = 0; i < DYNCHAIN_NUM_SLEEVES; i++) {
            SKEL_UpdateDynChain(pCharacter->pSkeleton, pCharacter->pSkeleton->apSleeveChains[i], dt);
        }
    }
}

// Gives the character its skeleton and looks up the bones the swing needs: the club head, the grip and the
// wrist that holds the club.
void Character_SetSkeleton(TCharacter* pCharacter, TSkeleton* pSkeleton) {
    if (pCharacter != NULL) {
        pCharacter->pSkeleton = pSkeleton;
        pCharacter->nClubHeadBone = SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_CLUBHEAD);
        pCharacter->nGripBone = SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_IGDRIVER);
        pCharacter->nWristBone = SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RWRST);
    }
}

// Gives the character its body's skin and puts the skeleton in the skin's rest pose. For a golfer it then
// keeps the four foot test points in the skin, each in the frame of its bone: the toe bones' positions moved
// down to the sole (boneToToe) and the ankle bones' down and back to the heel (boneToHeel), further for a
// man.
static void Character_SetSkin(TCharacter* pCharacter, Skin* pSkin) {
    f32 pMat_LToeInv[4][4];
    f32 pMat_RToeInv[4][4];
    f32 pMat_LFootInv[4][4];
    f32 pMat_RFootInv[4][4];
    Vec4 bonePos_LToe;
    Vec4 bonePos_RToe;
    Vec4 bonePos_LFoot;
    Vec4 bonePos_RFoot;
    Vec4 boneToHeel;
    Vec4 boneToToe;
    f32 (*pMat_LToe)[4];
    f32 (*pMat_RToe)[4];
    f32 (*pMat_LFoot)[4];
    f32 (*pMat_RFoot)[4];

    if (pCharacter != NULL) {
        pCharacter->pSkin = pSkin;
        Character_SetPreferedPos(pCharacter);
        if (Character_IsHuman(pCharacter)) {
            pMat_LToe = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_LTOE);
            pMat_RToe = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_RTOE);
            pMat_LFoot = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_LANKL);
            pMat_RFoot = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_RANKL);
            mat44flt_Invert(pMat_LToe, pMat_LToeInv);
            mat44flt_Invert(pMat_RToe, pMat_RToeInv);
            mat44flt_Invert(pMat_LFoot, pMat_LFootInv);
            mat44flt_Invert(pMat_RFoot, pMat_RFootInv);
            if (pCharacter->nSlot == ANIM_SLOT_MALE) {
                boneToToe.x = 0.0f;
                boneToToe.y = -0.031f;
                boneToToe.z = 0.0f;
                boneToToe.w = 1.0f;
                boneToHeel.x = 0.0f;
                boneToHeel.y = -0.11f;
                boneToHeel.z = -0.06f;
                boneToHeel.w = 1.0f;
            } else {
                boneToToe.x = 0.0f;
                boneToToe.y = -0.025f;
                boneToToe.z = 0.0f;
                boneToToe.w = 1.0f;
                boneToHeel.x = 0.0f;
                boneToHeel.y = -0.08f;
                boneToHeel.z = -0.025f;
                boneToHeel.w = 1.0f;
            }
            Character_GetBonePosSwapIfLefty(pCharacter, SKEL_BONE_LTOE, &bonePos_LToe.x);
            Character_GetBonePosSwapIfLefty(pCharacter, SKEL_BONE_RTOE, &bonePos_RToe.x);
            Character_GetBonePosSwapIfLefty(pCharacter, SKEL_BONE_LANKL, &bonePos_LFoot.x);
            Character_GetBonePosSwapIfLefty(pCharacter, SKEL_BONE_RANKL, &bonePos_RFoot.x);
            LLMath_Add3(&bonePos_LToe.x, &boneToToe.x, &bonePos_LToe.x);
            LLMath_Add3(&bonePos_RToe.x, &boneToToe.x, &bonePos_RToe.x);
            LLMath_Add3(&bonePos_LFoot.x, &boneToHeel.x, &bonePos_LFoot.x);
            LLMath_Add3(&bonePos_RFoot.x, &boneToHeel.x, &bonePos_RFoot.x);
            LLMath_mat44fltMultiply(pMat_RToeInv, &bonePos_RToe,
                                    (Vec4*)pCharacter->pSkin->aFootPoints[TESTPOINT_RTOE]);
            LLMath_mat44fltMultiply(pMat_LToeInv, &bonePos_LToe,
                                    (Vec4*)pCharacter->pSkin->aFootPoints[TESTPOINT_LTOE]);
            LLMath_mat44fltMultiply(pMat_RFootInv, &bonePos_RFoot,
                                    (Vec4*)pCharacter->pSkin->aFootPoints[TESTPOINT_RANKLE]);
            LLMath_mat44fltMultiply(pMat_LFootInv, &bonePos_LFoot,
                                    (Vec4*)pCharacter->pSkin->aFootPoints[TESTPOINT_LANKLE]);
            pCharacter->pSkin->bFootPoints = 1;
        }
    }
}

// Puts the character's skeleton in its body skin's rest pose and, when the skin has a model, hands the
// skeleton the skin's poses and matrices to keep up to date. Nothing without a skin and a skeleton.
static void Character_SetPreferedPos(TCharacter* pCharacter) {
    if (pCharacter != NULL && pCharacter->pSkin != NULL && pCharacter->pSkeleton != NULL) {
        SKEL_UpdateState(pCharacter->pSkeleton, &pCharacter->pSkin->pose, 1);
        SKEL_InitHalfJoints(pCharacter->pSkeleton, &pCharacter->pSkin->pose);
        if (pCharacter->pSkin->pModel != NULL) {
            SKN_InitDefaultPose(pCharacter->pSkin, pCharacter->pSkeleton, 0, 0);
            SKEL_SetSkinBonePoses(pCharacter->pSkeleton, pCharacter->pSkin->pModel->pPoses);
            SKEL_SetDefaultWorld2BoneMatrices(pCharacter->pSkeleton, pCharacter->pSkin->pWorld2Bone);
            SKEL_SetSkinningMatrices(pCharacter->pSkeleton, pCharacter->pSkin->pSkinMatrices,
                                     pCharacter->pSkin->pModel->nBones);
        }
    }
}

// A bone's position relative to its parent bone; SKEL_BONE_ORIGIN's is in the world.
static inline f32* SKEL_GetBonePos(TSkeleton* pSkeleton, int nBone) {
    return pSkeleton->pBones[nBone].vLocalPos;
}

// Stands the character on the ground. A golfer goes 0.01 below the lowest ground under its feet, its test
// points with it, and gets the ground's average normal under them. Any other character goes to the ground at
// its own position: the one above it, or the one below when that is more than 1 above or there is none.
void Character_PlaceFeetOnGround(TCharacter* pCharacter) {
    TGD_TerrainInfo* pTID;
    f32 maxDepth;
    f32 fY;
    f32 dHeight;
    f32* pPos;
    int i;
    f32 h;
    f32 supportingHeight;
    f32 coveringHeight;
    const TGD_MaterialInfo* supportingSurface;
    const TGD_MaterialInfo* coveringSurface;
    f32 supportingNormal[4];
    f32 coveringNormal[4];

    if (pCharacter == NULL) {
        return;
    }
    pTID = Ter_GetTGD();
    if (pTID == NULL) {
        return;
    }
    maxDepth = 1073741824.0f;
    if (Character_IsHuman(pCharacter)) {
        pCharacter->vAvgGroundNormal[0] = 0.0f;
        pCharacter->vAvgGroundNormal[1] = 0.0f;
        pCharacter->vAvgGroundNormal[2] = 0.0f;
        pCharacter->vAvgGroundNormal[3] = 0.0f;
        for (i = 0; i < CHARACTER_NUM_FOOT_POINTS; i++) {
            LLMath_Add3(pCharacter->aGroundNormals[i], pCharacter->vAvgGroundNormal,
                        pCharacter->vAvgGroundNormal);
            if (pCharacter->aGroundHeights[i] < maxDepth) {
                maxDepth = pCharacter->aGroundHeights[i];
            }
        }
        LLMath_Normalize3(pCharacter->vAvgGroundNormal, pCharacter->vAvgGroundNormal);
        if (maxDepth < TER_MIN_GROUND_HEIGHT) {
            return;
        }
        fY = maxDepth - 0.01f;
        dHeight = fY - pCharacter->pSkeleton->pBones[SKEL_BONE_ORIGIN].vLocalPos[1];
        pCharacter->pSkeleton->pBones[SKEL_BONE_ORIGIN].vLocalPos[1] = fY;
        pCharacter->aTestPoints[TESTPOINT_RTOE][1] += dHeight;
        pCharacter->aTestPoints[TESTPOINT_LTOE][1] += dHeight;
        pCharacter->aTestPoints[TESTPOINT_RANKLE][1] += dHeight;
        pCharacter->aTestPoints[TESTPOINT_LANKLE][1] += dHeight;
        pCharacter->aTestPoints[TESTPOINT_CLUB][1] += dHeight;
        return;
    }
    pPos = SKEL_GetBonePos(pCharacter->pSkeleton, SKEL_BONE_ORIGIN);
    Ter_GetEnclosingGroundData(pTID, pPos,
                               &supportingHeight, &supportingSurface, supportingNormal,
                               &coveringHeight, &coveringSurface, coveringNormal);
    h = coveringHeight;
    if (coveringHeight < TER_MIN_GROUND_HEIGHT || coveringHeight > 1.0f + pPos[1]) {
        h = supportingHeight;
        if (h < TER_MIN_GROUND_HEIGHT) {
            h = pPos[1];
        }
    }
    fY = h;
    if (fY > 131072.25f || fY < -131072.25f) {
        return;
    }
    pCharacter->pSkeleton->pBones[SKEL_BONE_ORIGIN].vLocalPos[1] = fY;
}

// Bends a golfer's legs so its feet don't sink into the ground, the right one with bRightLeg and the left one
// with bLeftLeg, and transforms the bones that moved.
static void Character_IKLegsToGround(TCharacter* pCharacter, u8 bRightLeg, u8 bLeftLeg) {
    TGD_TerrainInfo* pTID;
    u32 aMovedBones[4];

    if (pCharacter == NULL) {
        return;
    }
    BitArray_ClearArray(aMovedBones, SKEL_MAX_BONES);
    if (!Character_IsHuman(pCharacter)) {
        return;
    }
    pTID = Ter_GetTGD();
    if (pTID == NULL) {
        return;
    }
    if (bRightLeg) {
        Character_IKLegToGround(pCharacter, pTID, 0,
                                SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RHIP),
                                SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RKNEE),
                                SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RANKL),
                                SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RTOE),
                                TESTPOINT_RANKLE, TESTPOINT_RTOE);
        BitArray_SetBit(aMovedBones, SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RKNEE));
        BitArray_SetBit(aMovedBones, SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RHIP));
        BitArray_SetBit(aMovedBones, SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_RANKL));
    }
    if (bLeftLeg) {
        Character_IKLegToGround(pCharacter, pTID, 1,
                                SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_LHIP),
                                SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_LKNEE),
                                SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_LANKL),
                                SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_LTOE),
                                TESTPOINT_LANKLE, TESTPOINT_LTOE);
        BitArray_SetBit(aMovedBones, SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_LKNEE));
        BitArray_SetBit(aMovedBones, SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_LHIP));
        BitArray_SetBit(aMovedBones, SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, SKEL_BONE_LANKL));
    }
    if (BitArray_Intersects(aMovedBones, aMovedBones, SKEL_MAX_BONES)) {
        SKEL_TransformBones(pCharacter->pSkeleton, aMovedBones);
    }
}

// Bends leg nLeg (0 right, 1 left; its bones and its two test points) when its foot is in the ground or less
// than 0.165 inches above it: the knee and the hip are turned to bring a sunken ankle up to the ground, then
// the ankle is tilted with the ground's slope, the whole way once a point is 0.165 inches under. Nothing when
// both points are higher than that, or when the ankle is a foot under the ground.
static void Character_IKLegToGround(TCharacter* pCharacter, TGD_TerrainInfo* pTID, int nLeg, int nHip,
                                    int nKnee, int nAnkle, int nToe, int nAnklePoint, int nToePoint) {
    f32 vOldAnkle[4];
    f32 vAnkle[4];
    f32 vAnklePoint[4];
    f32 vToe[4];
    f32 vHip[4];
    f32 vKnee[4];
    f32 vOldLeg[4];
    f32 vLeg[4];
    f32 vThigh[4];
    f32 vShin[4];
    f32 vFoot[4];
    f32 vTurn[4];
    f32 vSlope[4];
    f32 qTurn[4];
    f32 qNewRot[4];
    f32 qInverse[4];
    f32 qLocalTurn[4];
    f32 qHip[4];
    f32 qKneeInverse[4];
    f32 qKnee[4];
    f32 qThighTwist[4];
    f32 qAnkleLocal[4];
    f32 qAnkle[4];
    f32 qAnkleInverse[4];
    f32 qNewAnkleLocal[4];
    f32 vNormal[4];
    f32 fToeUnder;
    f32 fOldLeg;
    f32 fLeg;
    f32 fThigh;
    f32 fShin;
    f32 fTilt;
    f32 fSq;
    f32 fCos;
    f32 fOldKneeAngle;
    f32 fNewKneeAngle;
    f32 fKneeTurn;
    f32 fHipTurn;
    f32 fAnkleTurn;
    f32 fDen;
    f32 fAnkleUnder;
    f32 fLen;
    TIKSkeleton* pIKSkeleton;
    TBone* pBone;

    Character_GetBonePos_FromIndex(pCharacter, nAnkle, vAnkle);
    Character_GetBonePos_FromIndex(pCharacter, nHip, vHip);
    Character_GetBonePos_FromIndex(pCharacter, nKnee, vKnee);
    Character_GetBonePos_FromIndex(pCharacter, nToe, vToe);
    LLMath_CopyVec(pCharacter->aTestPoints[nAnklePoint], vAnklePoint);
    // how far each test point is below a height of 0.165 inches over its ground, in feet
    fAnkleUnder = 0.165f / 12.0f + (pCharacter->aGroundHeights[nAnklePoint] - vAnklePoint[1]);
    fToeUnder = 0.165f / 12.0f +
                (pCharacter->aGroundHeights[nToePoint] - pCharacter->aTestPoints[nToePoint][1]);
    if ((fAnkleUnder < 0.0f && fToeUnder < 0.0f) || fAnkleUnder > 1.0f) {
        return;
    }
    fTilt = (fAnkleUnder <= fToeUnder) ? fToeUnder : fAnkleUnder;
    if (fTilt < 0.0f) {
        return;
    }
    LLMath_Add3(pCharacter->aGroundNormals[nAnklePoint], pCharacter->aGroundNormals[nToePoint], vSlope);
    LLMath_Normalize3(vSlope, vSlope);
    if (fTilt > 0.33f / 12.0f) {
        fTilt = 1.0f;
    } else {
        fTilt = fTilt / (0.33f / 12.0f);
    }
    fAnkleUnder -= 0.165f / 12.0f;
    if (fAnkleUnder < 0.0f) {
        fAnkleUnder = 0.0f;
    }

    // the knee: the change in its angle that brings the hip within reach of the ankle raised by fAnkleUnder
    vec4flt_Copy3(vAnkle, vOldAnkle);
    vAnkle[1] += fAnkleUnder;
    LLMath_Subtract3(vHip, vOldAnkle, vOldLeg);
    LLMath_Subtract3(vHip, vAnkle, vLeg);
    LLMath_Subtract3(vKnee, vHip, vThigh);
    LLMath_Subtract3(vKnee, vOldAnkle, vShin);
    LLMath_Subtract3(vOldAnkle, vToe, vFoot);
    fOldLeg = (f32)Math_Sqrt(LLMath_LengthSquared3(vOldLeg));
    fLeg = (f32)Math_Sqrt(LLMath_LengthSquared3(vLeg));
    fThigh = (f32)Math_Sqrt(LLMath_LengthSquared3(vThigh));
    fShin = (f32)Math_Sqrt(LLMath_LengthSquared3(vShin));
    if (fLeg > fThigh + fShin) {
        fLeg = fThigh + fShin;
    }
    fDen = 2.0f * fThigh * fShin;
    if (0.0f == fDen) {
        fDen = 1.0f;
    }
    fSq = fThigh * fThigh + fShin * fShin;
    fCos = (fSq - fOldLeg * fOldLeg) / fDen;
    fOldKneeAngle = acosf((fCos < -1.0f) ? -1.0f : ((fCos > 1.0f) ? 1.0f : fCos));
    fCos = (fSq - fLeg * fLeg) / fDen;
    fNewKneeAngle = acosf((fCos < -1.0f) ? -1.0f : ((fCos > 1.0f) ? 1.0f : fCos));
    fKneeTurn = fOldKneeAngle - fNewKneeAngle;
    LLMath_CrossProduct3W0(vShin, vThigh, vNormal);
    fLen = LLMath_NormalizeReturnLength3(vNormal, vNormal);
    vNormal[3] = 0.0f;
    pIKSkeleton = pCharacter->pSkeleton->pIKSkeleton;
    if (pIKSkeleton != NULL) {
        // a straight leg bends about the last good axis
        if (fLen > 0.0001f) {
            LLMath_CopyVec(vNormal, pIKSkeleton->aLegBendAxes[nLeg]);
        } else {
            LLMath_CopyVec(pIKSkeleton->aLegBendAxes[nLeg], vNormal);
        }
    }
    if (fabsf(fKneeTurn) > 0.0001f) {
        LLMath_Scale3(fKneeTurn, vNormal, vTurn);
        Quat_BuildFromVector(vTurn, qTurn);
        Quat_Invert(pCharacter->pSkeleton->pPoses[nKnee].qRot, qInverse);
        Quat_RotateVector(qInverse, qTurn, qLocalTurn);
        Quat_Multiply(qLocalTurn, pCharacter->pSkeleton->pBones[nKnee].qLocalRot, qNewRot);
        Quat_Copy(qNewRot, pCharacter->pSkeleton->pBones[nKnee].qLocalRot);
    }

    // the hip: the change in the angle between the thigh and the line from the hip to the ankle
    fHipTurn = asinf(fShin * sinf(fOldKneeAngle) / fOldLeg);
    fHipTurn -= asinf(fShin * sinf(fNewKneeAngle) / fLeg);
    if (fabsf(fHipTurn) > 0.0001f) {
        LLMath_Scale3(fHipTurn, vNormal, vTurn);
        vTurn[3] = 0.0f;
        Quat_BuildFromVector(vTurn, qTurn);
        Quat_Invert(pCharacter->pSkeleton->pPoses[nHip].qRot, qInverse);
        Quat_RotateVector(qInverse, qTurn, qLocalTurn);
        Quat_Multiply(qLocalTurn, pCharacter->pSkeleton->pBones[nHip].qLocalRot, qNewRot);
        Quat_Copy(qNewRot, pCharacter->pSkeleton->pBones[nHip].qLocalRot);
    }

    // the ankle: its turn as it was in the world, tilted with the slope; left alone on level ground
    pBone = &pCharacter->pSkeleton->pBones[nHip];
    Quat_Multiply(pBone->qLocalRot, pCharacter->pSkeleton->pPoses[pBone->nParent].qRot, qHip);
    Quat_Multiply(pCharacter->pSkeleton->pBones[nKnee - 1].qLocalRot, qHip, qThighTwist);
    Quat_Multiply(pCharacter->pSkeleton->pBones[nKnee].qLocalRot, qThighTwist, qKnee);
    Quat_Invert(qKnee, qKneeInverse);
    Quat_Multiply(pCharacter->pSkeleton->pPoses[nAnkle].qRot, qKneeInverse, qAnkleLocal);
    vTurn[0] = vSlope[2];
    vTurn[1] = 0.0f;
    vTurn[2] = -vSlope[0];
    vTurn[3] = 0.0f;
    fLen = (f32)Math_Sqrt(vTurn[0] * vTurn[0] + vTurn[2] * vTurn[2]);
    if (fLen < 0.01f) {
        return;
    }
    vTurn[0] *= 1.0f / fLen;
    vTurn[2] *= 1.0f / fLen;
    fCos = vSlope[1];
    fAnkleTurn = acosf((fCos < -1.0f) ? -1.0f : ((fCos > 1.0f) ? 1.0f : fCos));
    fAnkleTurn *= fTilt;
    if (fabsf(fAnkleTurn) > 0.0001f) {
        LLMath_Scale3(fAnkleTurn, vTurn, vTurn);
        Quat_Multiply(qAnkleLocal, qKnee, qAnkle);
        Quat_Invert(qAnkle, qAnkleInverse);
        vTurn[3] = 0.0f;
        Quat_BuildFromVector(vTurn, qTurn);
        Quat_RotateVector(qAnkleInverse, qTurn, qNewRot);
        Quat_Multiply(qNewRot, qAnkleLocal, qNewAnkleLocal);
        Quat_Copy(qNewAnkleLocal, pCharacter->pSkeleton->pBones[nAnkle].qLocalRot);
    }
}

// Moves the character to pos; with xformSkeleton its bones are transformed there and it is stood on the
// ground.
void Character_SetPosition(TCharacter* pCharacter, f32* pos, u8 xformSkeleton) {
    u32 boneMaskAll[4];

    BitArray_FillArray(boneMaskAll, SKEL_MAX_BONES);
    if (pCharacter != NULL) {
        LLMath_CopyVec(pos, pCharacter->pSkeleton->pBones[SKEL_BONE_ORIGIN].vLocalPos);
        if (xformSkeleton) {
            SKEL_TransformBones(pCharacter->pSkeleton, boneMaskAll);
            Character_UpdateTestPoints(pCharacter);
            pCharacter->nFootPointStart = -1;
            Character_UpdateFeetTerrainInfo(pCharacter, 1);
            Character_PlaceFeetOnGround(pCharacter);
        }
    }
}

// Turns the character to face yaw (radians about y). In the menus a left-handed golfer is turned half a turn
// more.
void Character_SetOrientation(TCharacter* pCharacter, f32 yaw) {
    if (pCharacter != NULL) {
        if (gSession.nGameType == GAMESTATE_FE_RUN && Character_IsLeftHanded(pCharacter)) {
            yaw += PI;
        }
        Quat_EulerAngles(0.0f, yaw, 0.0f, pCharacter->pSkeleton->pBones[SKEL_BONE_ORIGIN].qLocalRot);
    }
}

// Turns the character to face along dir, level, plus extraYaw; a direction shorter than 0.01 is ignored.
void Character_SetOrientationVec(TCharacter* pCharacter, f32* dir, f32 extraYaw) {
    f32 len;
    f32 mat[4][4];              // row 3 is left unset (mat44flt_ExtractEulerAngles reads rows 0..2)
    f32 y;
    f32 p;
    f32 r;

    if (pCharacter != NULL) {
        len = Math_Sqrt(LLMath_LengthSquared3(dir));
        if (len < 0.01f) {
            return;
        }
        LLMath_Scale3(1.0f / len, dir, mat[0]);
        mat[0][3] = 0.0f;
        mat[1][0] = 0.0f;
        mat[1][1] = 1.0f;
        mat[1][2] = 0.0f;
        mat[1][3] = 0.0f;
        LLMath_CrossProduct3W0(mat[0], mat[1], mat[2]);
        mat[2][3] = 0.0f;
        mat44flt_ExtractEulerAngles(mat, &y, &p, &r);
        Character_SetOrientation(pCharacter, y + extraYaw);
    }
}

// Makes a character with nothing on it yet: no skeleton, skin, clubs, textures or clips.
static TCharacter* Character_Create(void) {
    TCharacter* pCharacter;
    TSKABlendData* pNode;
    int i;

    pNode = NULL;
    pCharacter = Circular_MemAllocFunc(sizeof(TCharacter), MEMTYPE_LOW, 0x40, "char.c", 2212);
    pCharacter->pfnPreBones = NULL;
    for (i = 0; i < CHARACTER_NUM_EXPANDED_FRAMES; i++) {
        pCharacter->aExpandedFrames[i].nFrame = -1;
        pCharacter->aExpandedFrames[i].pClip = NULL;
        pCharacter->aExpandedFrames[i].pFixedRots = NULL;
        pCharacter->aExpandedFrames[i].p8BitRots = NULL;
        pCharacter->aExpandedFrames[i].p16BitRots = NULL;
        pCharacter->aExpandedFrames[i].pRots =
                Circular_MemAllocFunc(CHARACTER_EXPANDED_FRAME_BYTES, MEMTYPE_LOW, 0x40, "char.c", 2223);
    }
    pNode = &pCharacter->blend;
    SKATime_Init(&pCharacter->anim);
    SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, SKABLENDFORMAT_SKELETON, SKABlender_BlendLinear, 1);
    pNode = &pCharacter->morphBlend;
    SKATime_Init(&pCharacter->morphAnim);
    SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, SKABLENDFORMAT_MORPHS, SKABlender_BlendLinear, 1);
    pCharacter->pLib = NULL;
    pCharacter->nUnreadLibOffset = 0;
    pCharacter->pCourseLights = NULL;
    pCharacter->fNearestCamDist = 0.0f;
    pCharacter->nTargetState = CHARANIM_NONE;
    pCharacter->nCurState = CHARANIM_NONE;
    pCharacter->uSKAFlags = 0;
    pCharacter->uCharFlags = CHARACTER_CLUB_ON_ORIGIN;
    pCharacter->fUnread1 = 1.0f;
    pCharacter->fUnread2 = 0.5f;
    pCharacter->fUnread3 = 0.2f;
    pCharacter->nUnread = 0;
    pCharacter->nClipResult = CLIP_OUT_OF_VIEW;
    pCharacter->nShadowClipResult = CLIP_OUT_OF_VIEW;
    pCharacter->bPosed = 0;
    pCharacter->pClubSet = NULL;
    pCharacter->nClubClass = CLUBCLASS_DRIVER;
    pCharacter->nClipKey = CLIPKEY_DRIVE;
    pCharacter->nSlot = ANIM_SLOT_MALE;
    pCharacter->nTexBankSlot = -1;
    pCharacter->fUnreadNearFade = 1.0f;
    pCharacter->nEmotion = SKAEMOTION_NEUTRAL;
    pCharacter->nPlayer = -1;
    pCharacter->uId = 0;
    pCharacter->pBlend = NULL;
    pCharacter->fBackswing = 0.0f;
    pCharacter->nGroup = -1;
    pCharacter->nClampTag = -1;
    pCharacter->pReactionClip = NULL;
    pCharacter->nFootPointStart = -1;
    pCharacter->nView = 0;
    pCharacter->pRecords = NULL;
    CharacterState_ResetFidgetState(pCharacter);
    pCharacter->nUnreadPlayerOrder = 0;
    pCharacter->fMaxShadowDist = pCharacter->fMaxVisibleDist = 1073741824.0f;
    pCharacter->pCurClip = NULL;
    pCharacter->pUnreadMorphLib = NULL;
    pCharacter->aDynTexSlot[0] = -1;
    pCharacter->apDynTex[0] = NULL;
    pCharacter->aDynTexSlot[1] = -1;
    pCharacter->apDynTex[1] = NULL;
    if (gSession.nGameType == GAMESTATE_FE_SETUP || gSession.nGameType == GAMESTATE_FE_RUN) {
        pCharacter->nDynTex = 2;
    } else {
        pCharacter->nDynTex = 1;
    }
    pCharacter->nCurDynTex = 0;
    pCharacter->bTexLoaded = 0;
    Character_ResetSKATags(pCharacter);
    pCharacter->pNeverSet = NULL;
    return pCharacter;
}

// Sets the characters up before a hole, and again when it starts over.
void Character_PreHoleInit(void) {
    CharacterSkin_PreHoleInit();
    CharacterTex_PreHoleInit();
}

// Poses the character at the moment of impact: its animation is moved to the time the club meets the ball and
// updated without going on, which also sets it up for the shot again. The IK skeleton's clip is cleared
// before, so that the set-up starts it at the hit, and after, so that the next set-up starts it over.
void Character_AlignCharacterForShotImpact(TCharacter* pCharacter) {
    if (pCharacter != NULL && pCharacter->pBlend != NULL) {
        pCharacter->uCharFlags |= CHARACTER_POSE_AT_HIT;
        pCharacter->uCharFlags |= CHARACTER_INIT_IK;
        pCharacter->uCharFlags |= CHARACTER_SETUP_FOR_SHOT;
        pCharacter->pSkeleton->pIKSkeleton->pClip = NULL;
        pCharacter->anim.fTime = pCharacter->anim.fStart +
                                 SKA_GetTagTime(pCharacter->pBlend, SKATAG_BALL_HIT) -
                                 pCharacter->swingTop.fDownswingTime;
        Character_UpdateAnimation(pCharacter, 0, 0.0f);
        pCharacter->pSkeleton->pIKSkeleton->pClip = NULL;
    }
}

// Frees the character's textures and closes its texture file.
static void Character_FreeTextures(TCharacter* pCharacter) {
    CharacterTex_ReleasePoolEntries(pCharacter);
    if (pCharacter->pTexEntries != NULL) {
        Circular_MemFreeFunc(pCharacter->pTexEntries);
    }
    if (pCharacter->pPalettes != NULL) {
        Circular_MemFreeFunc(pCharacter->pPalettes);
    }
    if (pCharacter->pGXObjs != NULL) {
        Circular_MemFreeFunc(pCharacter->pGXObjs);
    }
    if (pCharacter->pGXTluts != NULL) {
        Circular_MemFreeFunc(pCharacter->pGXTluts);
    }
    if (pCharacter->hFile >= 0) {
        File_Close(pCharacter->hFile);
    }
}

// Makes the character's texture bank (texBank) from the descriptions in its CHR object and opens its texture
// file, which holds the pixels. The menus keep every texture. A round keeps only those its skins can use,
// each with its palette and, when it is a paired one, the texture after it; a name the object lacks gets an
// empty entry.
static void Character_LoadTextures(TCharacter* pCharacter, Skin** apSkins, int nSkins) {
    TX_STextureGroupTexture* pTexData;
    TX_STextureGroupCLUT* pPalData;
    int nTex;
    int nTexBytes;
    int nPalBytes;
    u8* pData;
    SkinListEntry* pList;
    u8 bFound;
    int nPal;
    u8 bKeepAll;
    int nPairs;
    int nOut;
    int i;
    int j;
    int k;
    int m;
    int nListed;

    nPairs = 0;
    pList = NULL;
    pData = pCharacter->pTexData;
    BYTESWAP_SWAPDATA(&pData, (u8*)&nTexBytes, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&nPalBytes, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&pCharacter->nTexFileBase, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&pCharacter->nUnreadPaletteBase, 4, 4);
    if (nTexBytes != 0) {
        pTexData = (TX_STextureGroupTexture*)pData;
        Character_SwapTexEntries((u8*)pTexData, nTexBytes);
        pData += nTexBytes;
    }
    if (nPalBytes != 0) {
        pPalData = (TX_STextureGroupCLUT*)pData;
        Character_SwapTexPalettes((u8*)pPalData, nPalBytes);
    } else {
        pCharacter->nUnreadPaletteBase = 0;
    }
    bKeepAll = gSession.nGameType == GAMESTATE_FE_SETUP || gSession.nGameType == GAMESTATE_FE_RUN;
    nTex = nTexBytes / (int)sizeof(TX_STextureGroupTexture);
    nPal = nPalBytes / (int)sizeof(TX_STextureGroupCLUT);
    if (bKeepAll) {
        pCharacter->nTexEntries = nTex;
        pCharacter->nPalettes = nPal;
    } else {
        pCharacter->nTexEntries = SkinPart_ListAllTextures(apSkins, nSkins, &pList);
        nPairs = 0;
        pCharacter->nPalettes = pCharacter->nTexEntries;
        nPalBytes = pCharacter->nPalettes * sizeof(TX_STextureGroupCLUT);
        for (i = 0; i < pCharacter->nTexEntries; i++) {
            for (j = 0; j < nTex; j++) {
                if (pList[i].uId == pTexData[j].uName && (pTexData[j].uFlags & TX_TEXTURE_PAIRED)) {
                    nPairs++;
                    break;
                }
            }
        }
        pCharacter->nTexEntries += nPairs;
    }
    pCharacter->pTexEntries = NULL;
    pCharacter->pGXObjs = NULL;
    pCharacter->pPalettes = NULL;
    pCharacter->pGXTluts = NULL;
    if (pCharacter->nTexEntries != 0) {
        pCharacter->pTexEntries =
                Circular_MemAllocFunc(pCharacter->nTexEntries * sizeof(TX_STextureGroupTexture),
                                      MEMTYPE_LOW, 0x10, "char.c", 2473);
        pCharacter->pGXObjs =
                Circular_MemAllocFunc(pCharacter->nTexEntries * sizeof(TX_STextureGroupTextureExtra),
                                      MEMTYPE_LOW, 0x10, "char.c", 2478);
    }
    if (pCharacter->nPalettes != 0) {
        pCharacter->pPalettes = Circular_MemAllocFunc(nPalBytes, MEMTYPE_LOW, 0x10, "char.c", 2488);
        pCharacter->pGXTluts = Circular_MemAllocFunc(nPal, MEMTYPE_LOW, 0x10, "char.c", 2493);
    }
    if (bKeepAll) {
        if (pCharacter->nTexEntries != 0) {
            Mem_cpy(pCharacter->pTexEntries, pTexData, nTexBytes);
        }
        if (pCharacter->nPalettes != 0) {
            Mem_cpy(pCharacter->pPalettes, pPalData, nPalBytes);
        }
    } else {
        nListed = pCharacter->nTexEntries - nPairs;
        for (k = nOut = 0; k < nListed; k++) {
            bFound = 0;
            for (m = 0; m < nTex; m++) {
                if (pList[k].uId == pTexData[m].uName) {
                    Mem_cpy(&pCharacter->pTexEntries[nOut], &pTexData[m], sizeof(TX_STextureGroupTexture));
                    if (pTexData[m].nPalette != -1) {
                        Mem_cpy(&pCharacter->pPalettes[k], &pPalData[pTexData[m].nPalette],
                                sizeof(TX_STextureGroupCLUT));
                        pCharacter->pTexEntries[nOut].nPalette = k;
                    }
                    nOut++;
                    if (pTexData[m].uFlags & TX_TEXTURE_PAIRED) {
                        Mem_cpy(&pCharacter->pTexEntries[nOut], &pTexData[m + 1],
                                sizeof(TX_STextureGroupTexture));
                        nOut++;
                    }
                    bFound = 1;
                    break;
                }
            }
            if (!bFound) {
                pCharacter->pTexEntries[nOut].uName = 0;
                pCharacter->pTexEntries[nOut].nPalette = -1;
                nOut++;
            }
        }
    }
    if (pList != NULL) {
        Circular_MemFreeFunc(pList);
    }
    TX_vInitEmptyDataTextureGroup(&pCharacter->texBank, pCharacter->pTexEntries, pCharacter->pPalettes,
                                  pCharacter->pGXObjs, pCharacter->pGXTluts, pCharacter->nTexEntries,
                                  pCharacter->nPalettes);
    pCharacter->pBank = &pCharacter->texBank;
    SkinPart_InitTextures_Empty(pCharacter->pSkin, &pCharacter->texBank, 0xBF600, 0xCDA);
    sprintf(pCharacter->szTexFile, "%sdata\\CharStrm\\CharTex\\%02dalltex.fxg", "",
            pCharacter->nGolferId + 1);
    pCharacter->hFile = File_Open(pCharacter->szTexFile);
}

// Copies every skin's choices from SKINCHOICE_NEWEST down to SKINCHOICE_LOADING, as a texture load starts.
static void Character_CopySkinChoices3To2(TCharacter* pCharacter) {
    int i;

    for (i = 0; i < pCharacter->nSkins; i++) {
        SkinPart_CopyChoices(pCharacter->apSkins[i], SKINCHOICE_NEWEST, SKINCHOICE_LOADING);
    }
}

// Copies every skin's choices from SKINCHOICE_LOADING down to SKINCHOICE_LOADED, as a texture load ends.
static void Character_CopySkinChoices2To1(TCharacter* pCharacter) {
    int i;

    for (i = 0; i < pCharacter->nSkins; i++) {
        SkinPart_CopyChoices(pCharacter->apSkins[i], SKINCHOICE_LOADING, SKINCHOICE_LOADED);
    }
}

// Copies every skin's choices from SKINCHOICE_LOADED down to SKINCHOICE_DRAWN and flags them changed
// (SKIN_CHOICES_CHANGED).
static void Character_CopySkinChoices1To0(TCharacter* pCharacter) {
    int i;

    for (i = 0; i < pCharacter->nSkins; i++) {
        SkinPart_CopyChoices(pCharacter->apSkins[i], SKINCHOICE_LOADED, SKINCHOICE_DRAWN);
        pCharacter->apSkins[i]->uFlags |= SKIN_CHOICES_CHANGED;
    }
}

// Queues a load of the character's textures, with the callbacks run as it begins and as it ends. When no
// request is free nothing is queued.
void Character_AddTextureLoadRequest(TCharacter* pCharacter, LLDynTex_fnLoadCallbackT pBeginCallbackFunc,
                                     LLDynTex_fnLoadCallbackT pEndCallbackFunc) {
    DynTexLoadRequestT* pRequest = DynTex_GetFreeLoadRequest();

    if (pRequest != NULL) {
        gCharDynTexPool.pLoadingChar = pCharacter;
        pRequest->pfnBegin = pBeginCallbackFunc;
        pRequest->pCharacter = pCharacter;
        pRequest->pfnEnd = pEndCallbackFunc;
        pRequest->pLoadInfo = (DynTexLoadInfoT*)&pCharacter->pBank;
        DynTex_AddLoadRequestToQueue(pRequest);
    } else {
        gCharDynTexPool.pLoadingChar = NULL;
    }
}

// The menus' textures of a golfer just streamed in start to load: from its current texture group the ones its
// newest choices don't use are dropped, and the ones they lack are queued.
void Character_BeginLoadTexturesCallbackFE(void* pArg) {
    TCharacter* pCharacter = pArg;
    DynTexGroupT* pDynTex = pCharacter->apDynTex[pCharacter->nCurDynTex];

    FE_SetTextureSwapDue(0);
    pCharacter->pDynTex = pDynTex;
    DynTex_SetTexLoadInfo((DynTexLoadInfoT*)&pCharacter->pBank);
    DynTex_ResetAsyncLoader(pDynTex);
    Character_CopySkinChoices3To2(pCharacter);
    SkinPart_DropUnusedTextures(pCharacter->apSkins, pCharacter->nSkins, pDynTex);
    SkinPart_QueueMissingTextures(pCharacter->apSkins, pCharacter->nSkins, pDynTex, NULL, 0);
    DynTex_BeginAsyncLoading(pDynTex);
}

// The textures of the menus' golfer just streamed in are loaded: the choices they were loaded for are the
// ones drawn now, with the profile's logos.
void Character_EndLoadTexturesCallbackFE(void* pArg) {
    TCharacter* pCharacter = pArg;

    Character_CopySkinChoices2To1(pCharacter);
    Character_CopySkinChoices1To0(pCharacter);
    sApplyUserLogos(pCharacter, pCharacter->apDynTex[pCharacter->nCurDynTex],
                    &FE_GetCurrentProfile()->choices);
    DynTex_InitGXTextures(pCharacter->apDynTex[pCharacter->nCurDynTex]);
    FE_SetNewTexturesFlag(1);
}

// The menus' textures of the golfer shown start to load for a new look. They go into its other texture group,
// made a copy of the current one without the textures of each set whose choice changed, so the golfer is
// drawn as before until Character_ExecuteTextureSwapFE switches the groups.
void Character_BeginSwapTexturesCallbackFE(void* pArg) {
    int i;
    int j;
    Skin* pSkin;
    TCharacter* pCharacter = pArg;
    DynTexGroupT* pDynTex;

    FE_SetTextureSwapState(CRAP_TEXSWAP_LOADING);
    pDynTex = pCharacter->apDynTex[1 - pCharacter->nCurDynTex];
    DynTex_Copy(pCharacter->apDynTex[pCharacter->nCurDynTex], pDynTex);
    pCharacter->pDynTex = pDynTex;
    DynTex_SetTexLoadInfo((DynTexLoadInfoT*)&pCharacter->pBank);
    DynTex_ResetAsyncLoader(pDynTex);
    for (i = 0; i < pCharacter->nSkins; i++) {
        pSkin = pCharacter->apSkins[i];
        for (j = 0; j < SkinPart_GetNumSets(pSkin); j++) {
            if (memcmp(&pSkin->aSets[SKINCHOICE_LOADING][j], &pSkin->aSets[SKINCHOICE_NEWEST][j],
                       sizeof(SkinChoice)) != 0) {
                SkinPart_DropSetVariantTextures(pSkin, j, pSkin->aSets[SKINCHOICE_NEWEST][j].nVariant,
                                                pSkin->aSets[SKINCHOICE_NEWEST][j].nOption, pDynTex);
            }
        }
    }
    Character_CopySkinChoices3To2(pCharacter);
    SkinPart_DropUnusedTextures(pCharacter->apSkins, pCharacter->nSkins, pDynTex);
    SkinPart_QueueMissingTextures(pCharacter->apSkins, pCharacter->nSkins, pDynTex, NULL, 0);
    DynTex_BeginAsyncLoading(pDynTex);
}

// Switches the menu golfer to the texture group a swap has loaded, when one is due: the choices it was loaded
// for are the ones drawn now, with the profile's logos.
void Character_ExecuteTextureSwapFE(TCharacter* pCharacter) {
    SaveProfile* pProfile = FE_GetCurrentProfile();
    int i;
    DynTexGroupT* pDynTex;

    if (FE_IsTextureSwapDue()) {
        FE_SetTextureSwapDue(0);
        FE_SetTextureSwapState(CRAP_TEXSWAP_DONE);
        pCharacter->nCurDynTex = 1 - pCharacter->nCurDynTex;
        pDynTex = pCharacter->apDynTex[pCharacter->nCurDynTex];
        Character_CopySkinChoices1To0(pCharacter);
        sApplyUserLogos(pCharacter, pDynTex, &pProfile->choices);
        DynTex_InitGXTextures(pDynTex);
        DL_vWaitForEndOfDrawing();
        for (i = 0; i < pCharacter->nSkins; i++) {
            SkinPart_SetupMaterials(pCharacter->apSkins[i], pDynTex);
        }
        DynTex_OnMaterialsSetUp(pDynTex);
    }
}

// The textures of the shown golfer's new look are loaded: the swap is due, and is made now unless the menu
// delays it until the queued animation plays.
void Character_EndSwapTexturesCallbackFE(void* pArg) {
    TCharacter* pCharacter = pArg;

    Character_CopySkinChoices2To1(pCharacter);
    FE_SetTextureSwapState(CRAP_TEXSWAP_LOADED);
    FE_SetTextureSwapDue(1);
    if (FE_GetDelayTextureSwap() == 0) {
        Character_ExecuteTextureSwapFE(pCharacter);
    }
}

// A golfer's textures start to load in a round: it is dressed, its emptied texture group gets the textures of
// its choices queued, and of every option of its glove, so that the glove can come off and go back on. The
// player last prepared for drawing (gCharTexStreamedPlayer), if any, is then dressed again.
static void Character_BeginLoadTexturesCallbackIG(void* pArg) {
    TCharacter* pCharacter = pArg;
    u64 uGlove;
    DynTexGroupT* pDynTex;

    pDynTex = pCharacter->apDynTex[pCharacter->nCurDynTex];
    pCharacter->pDynTex = pDynTex;
    DynTex_SetTexLoadInfo((DynTexLoadInfoT*)&pCharacter->pBank);
    DynTex_Reset(pDynTex);
    DynTex_ResetAsyncLoader(pDynTex);
    Character_SetClubsAndClothes(pCharacter, pCharacter->nPlayer);
    Character_CopySkinChoices3To2(pCharacter);
    SKA_PackName(&uGlove, "Glove");
    SkinPart_QueueMissingTextures(pCharacter->apSkins, pCharacter->nSkins, pDynTex, &uGlove, 1);
    if (gCharTexStreamedPlayer >= 0) {
        Character_SetClubsAndClothes(gPlayers[gCharTexStreamedPlayer].pCharacterAnim, gCharTexStreamedPlayer);
    }
    DynTex_BeginAsyncLoading(pDynTex);
}

// A golfer's textures are loaded in a round: the choices they were loaded for are the ones drawn now, with
// the created golfer's logos.
static void Character_EndLoadTexturesCallbackIG(void* pArg) {
    TCharacter* pCharacter = pArg;

    Character_CopySkinChoices2To1(pCharacter);
    Character_CopySkinChoices1To0(pCharacter);
    sApplyUserLogos(pCharacter, pCharacter->apDynTex[pCharacter->nCurDynTex], pCharacter->pChoices);
    DynTex_InitGXTextures(pCharacter->apDynTex[pCharacter->nCurDynTex]);
    pCharacter->bTexLoaded = 1;
    gCharDynTexPool.pLoadingChar = NULL;
}

// Makes the characters' pool of dynamic texture groups (LLDynTex.c): two, in the front end as in a round, all
// free.
static void CharacterTex_Init(void) {
    int i;

    if (gSession.nGameType == GAMESTATE_FE_SETUP || gSession.nGameType == GAMESTATE_FE_RUN) {
        gCharDynTexPool.nEntries = 2;
    } else {
        gCharDynTexPool.nEntries = 2;
    }
    for (i = 0; i < gCharDynTexPool.nEntries; i++) {
        gCharDynTexPool.aEntries[i].pDynTex = DynTex_Create(CHARPOOL_MAX_TEXTURES, CHARPOOL_BUFFER_BYTES, 0,
                                                             CHARPOOL_BUFFER_BYTES / 256, 4);
        gCharDynTexPool.aEntries[i].bUsed = 0;
    }
}

// Frees the pool's texture groups.
static void CharacterTex_Close(void) {
    int i;

    for (i = 0; i < gCharDynTexPool.nEntries; i++) {
        DynTex_Free(gCharDynTexPool.aEntries[i].pDynTex);
        gCharDynTexPool.aEntries[i].bUsed = 0;
    }
}

// Gives the character's texture groups back to the pool: it has no textures loaded any more.
static void CharacterTex_ReleasePoolEntries(TCharacter* pCharacter) {
    int i;

    for (i = 0; i < pCharacter->nDynTex; i++) {
        if (pCharacter->apDynTex[i] != NULL) {
            gCharDynTexPool.aEntries[pCharacter->aDynTexSlot[i]].bUsed = 0;
            pCharacter->aDynTexSlot[i] = -1;
            pCharacter->apDynTex[i] = NULL;
        }
    }
    pCharacter->bTexLoaded = 0;
}

// Takes free texture groups from the pool for the character until it has the nDynTex it uses, or fewer when
// the pool runs out.
static void CharacterTex_TakePoolEntries(TCharacter* pCharacter) {
    int i;
    int nTaken = 0;

    for (i = 0; i < gCharDynTexPool.nEntries; i++) {
        if (gCharDynTexPool.aEntries[i].bUsed == 0) {
            pCharacter->aDynTexSlot[nTaken] = i;
            pCharacter->apDynTex[nTaken] = gCharDynTexPool.aEntries[i].pDynTex;
            nTaken++;
            gCharDynTexPool.aEntries[i].bUsed = 1;
            if (nTaken == pCharacter->nDynTex) {
                return;
            }
        }
    }
}

// Empty: called for a character just before it gives its texture groups back.
static void CharacterTex_PreReleasePoolEntries(TCharacter* pCharacter) {
}

// Each frame of a round: goes on with the texture load in progress. With two players or fewer every golfer's
// textures stay loaded from the start (Character_PostInit).
void CharacterTex_TextureLoader(void) {
    if (gSession.nNumPlayers > 2) {
        DynTex_ProgressAsyncLoading();
    }
}

// Before a hole with more than two players: every golfer gives its texture groups back, and the one with the
// honor has its textures loaded at once.
static void CharacterTex_PreHoleInit(void) {
    TCharacter* pCharacter;
    int i;

    gCharTexStreamedPlayer = -1;
    if (gSession.nNumPlayers > 2) {
        for (i = 0; i < gSession.nNumPlayers; i++) {
            CharacterTex_PreReleasePoolEntries(gPlayers[i].pCharacterAnim);
            CharacterTex_ReleasePoolEntries(gPlayers[i].pCharacterAnim);
        }
        i = gpGame->pfnGetHonors(PLAYER_NONE);
        pCharacter = gPlayers[i].pCharacterAnim;
        CharacterTex_TakePoolEntries(pCharacter);
        Character_AddTextureLoadRequest(pCharacter, Character_BeginLoadTexturesCallbackIG,
                                        Character_EndLoadTexturesCallbackIG);
        DynTex_WaitEndOfTextureLoad();
    }
}

// With more than two players there are texture groups for two golfers only: player nPlayer, up now, and the
// one to play after (GM_GetSecondHonors). Every golfer but nPlayer's gives its group back and is not drawn
// until its turn, even the next player's, which then loads again; one whose textures are still loading gives
// it back only when nPlayer needs it. nPlayer's textures are loaded at once if they are not in yet; the next
// player's load is only queued, and goes on while nPlayer plays (CharacterTex_TextureLoader). Waits for the
// GPU first, which may still be drawing with the textures given back.
static void CharacterTex_StartStreamingPlayers(int nPlayer) {
    int i;
    TCharacter* pCharacter;
    TCharacter* pLoading;

    if (gSession.nNumPlayers > 2) {
        gPlayers[nPlayer].pCharacterAnim->uCharFlags &= ~CHARACTER_NOT_DRAWN;
        DL_vWaitForEndOfDrawing();
        pCharacter = gPlayers[nPlayer].pCharacterAnim;
        for (i = 0; i < gSession.nNumPlayers; i++) {
            if (i != nPlayer &&
                gPlayers[i].pCharacterAnim->apDynTex[gPlayers[i].pCharacterAnim->nCurDynTex] != NULL &&
                gPlayers[i].pCharacterAnim != gCharDynTexPool.pLoadingChar) {
                CharacterTex_PreReleasePoolEntries(gPlayers[i].pCharacterAnim);
                CharacterTex_ReleasePoolEntries(gPlayers[i].pCharacterAnim);
                gPlayers[i].pCharacterAnim->bTexLoaded = 0;
                gPlayers[i].pCharacterAnim->uCharFlags |= CHARACTER_NOT_DRAWN;
            }
        }
        if (!pCharacter->bTexLoaded) {
            pLoading = gCharDynTexPool.pLoadingChar;
            if (pCharacter != pLoading) {
                DynTex_WaitEndOfTextureLoad();
                if (pLoading != NULL) {
                    CharacterTex_PreReleasePoolEntries(pLoading);
                    CharacterTex_ReleasePoolEntries(pLoading);
                    pLoading->bTexLoaded = 0;
                    pLoading->uCharFlags |= CHARACTER_NOT_DRAWN;
                }
                CharacterTex_TakePoolEntries(pCharacter);
                Character_AddTextureLoadRequest(pCharacter, Character_BeginLoadTexturesCallbackIG,
                                                Character_EndLoadTexturesCallbackIG);
                DynTex_WaitEndOfTextureLoad();
            } else {
                DynTex_WaitEndOfTextureLoad();
            }
        }
        i = GM_GetSecondHonors();
        if (i < gSession.nNumPlayers) {
            pCharacter = gPlayers[i].pCharacterAnim;
            if (!pCharacter->bTexLoaded && pCharacter != gCharDynTexPool.pLoadingChar) {
                DynTex_WaitEndOfTextureLoad();
                CharacterTex_TakePoolEntries(pCharacter);
                Character_AddTextureLoadRequest(pCharacter, Character_BeginLoadTexturesCallbackIG,
                                                Character_EndLoadTexturesCallbackIG);
            }
        }
    }
}

// At the end of a hole: finishes every texture load still waiting.
void CharacterTex_WaitEndOfTextureLoader(void) {
    DynTex_WaitEndOfTextureLoad();
}

// The 'SAC ' stream handler: adds a golfer's or a slot's own clips, which the object holds, to the animation
// library they belong to (SKALIB_LoadSacClips, by the object's id).
static void Character_LoadSacFromStream(TStreamData* pObject) {
    SKALIB_LoadSacClips(pObject->pData, pObject->uId);
    Circular_MemFreeFunc(pObject);
}

static void Character_RegisterSacStreamClient(void) {
    Stream_RegisterLoadChunkCallback('SAC ', Character_LoadSacFromStream);
}

static void Character_UnregisterSacStreamClient(void) {
    Stream_UnregisterLoadChunkCallback('SAC ');
}

// Loads the round's sac animation files, merging each as it arrives (Character_LoadSacFromStream):
// StreamManagerIngame_SetupSacFiles fills stream list 0 with the slots' malesac / femsac and every
// player's CharSac file, StreamManagerIngame_StreamSacFiles loads until done.
static void Character_LoadSacFiles(void) {
    Character_RegisterSacStreamClient();
    StreamManagerIngame_SetupSacFiles();
    StreamManagerIngame_StreamSacFiles();
    Character_UnregisterSacStreamClient();
}

// Before each hole after the first: with more than one player, the next animation slot's libraries are made
// again from their copies and its sac files streamed in and merged, and the work copies are freed.
// AnimStream_AssignSlots does nothing, as the animation stream is always off.
void Character_ReloadSacFiles(void) {
    if (gSession.nNumPlayers > 1) {
        gbSacReloading = 1;
        SKALIB_ReloadSlot();
        Character_RegisterSacStreamClient();
        StreamManagerIngame_SetupCurSlotSacFiles();
        StreamManagerIngame_StreamSacFiles();
        Character_UnregisterSacStreamClient();
        SKALIB_FreeWorkCopies();
    }
    AnimStream_AssignSlots();
}

// Closes every player's golfer's texture file and opens it again.
void Character_ReopenTextureFiles(void) {
    int i;
    TCharacter* pCharacter;

    for (i = 0; i < gSession.nNumPlayers; i++) {
        File_Close(gPlayers[i].pCharacterAnim->hFile);
    }
    for (i = 0; i < gSession.nNumPlayers; i++) {
        pCharacter = gPlayers[i].pCharacterAnim;
        sprintf(pCharacter->szTexFile, "%sdata\\CharStrm\\CharTex\\%02dalltex.fxg", "",
                pCharacter->nGolferId + 1);
        pCharacter->hFile = File_Open(pCharacter->szTexFile);
    }
}

// Sets the characters up late in a round's start, once the players are. With two players or fewer every
// golfer's textures are loaded now, and in split screen each asks to be dressed again. Then the custom
// animations of the two golfer slots are applied and the sac files loaded. The AnimStream_ calls do nothing,
// as the animation stream is always off.
void Character_PostInit(void) {
    int i;
    TCharacter* pCharacter;

    CharacterSkin_PostInit();
    if (gSession.nNumPlayers <= 2) {
        for (i = 0; i < gSession.nNumPlayers; i++) {
            pCharacter = gPlayers[i].pCharacterAnim;
            CharacterTex_TakePoolEntries(pCharacter);
            Character_AddTextureLoadRequest(pCharacter, Character_BeginLoadTexturesCallbackIG,
                                            Character_EndLoadTexturesCallbackIG);
            DynTex_WaitEndOfTextureLoad();
            if (gSession.nSplitScreen) {
                Character_RequestClothesUpdateIG(i);
            }
        }
    }
    SKALIB_ApplySlotCustomAnims(ANIM_SLOT_MALE);
    SKALIB_ApplySlotCustomAnims(ANIM_SLOT_FEMALE);
    AnimStream_SizeSlotClips(-1);
    AnimStream_AllocBuffers();
    SKALIB_PlanBanks();
    Character_LoadSacFiles();
    SKALIB_FreeWorkCopies();
    AnimStream_RandomizeClips();
    AnimStream_ReadFirstClips();
}

// Builds a character from its 'CHR ' or 'SKLO' object: a header, its skin, its lighting on each course, its
// skeleton (with the swing IK, for a golfer in a round), its own animation library and its sliders; its
// textures, which come last, are left where they are (pTexData). A golfer gets club skin set nClubSet. With
// bCrAPGolfer it is a created golfer, dressed and shaped as pChoices says. The object is little-endian, and
// each part of it starts on 16 bytes.
static TCharacter* Character_CreateFromMem(u8* pData, int nUnused, int nClubSet, int nGolferId,
                                           u8 bCrAPGolfer, SkinChoices* pChoices) {
    int nSize;
    int bHasLib;
    int nUnreadFlag;
    int nLeftHanded;
    f32 fUnreadSkin;
    f32 fChestSwing;
    f32 fPonytailStiffness;
    f32 fPantWindEffect;
    f32 fUnreadSkeleton;
    f32 fSleeveBend;
    int nBank;
    u32 uLibFlags;
    u8* pField;
    TCharacter* pCharacter;
    int i;
    TIKInit* pIKInit = NULL;
    u8* pStart;
    u8* pCopy;
    TSKALibrary* pLib;
    Skin* pSkin;
    u8 bGolfer;
    int bLeftHanded;

    pCharacter = Character_Create();
    if (pCharacter == NULL) {
        return NULL;
    }
    pCharacter->nGolferId = nGolferId;
    pStart = pData;
    BYTESWAP_SWAPDATA(&pData, (u8*)&pCharacter->nSlot, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&fUnreadSkin, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&nUnreadFlag, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&nLeftHanded, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&fPantWindEffect, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&fUnreadSkeleton, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&fSleeveBend, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&fChestSwing, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&fPonytailStiffness, 4, 4);
    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        SKALIB_RestoreBank(pCharacter->nSlot);
    }
    pData += 0xC;
    if (nUnreadFlag == 1) {
        pCharacter->uCharFlags |= CHARACTER_UNREAD_400;
    }
    bGolfer = Character_IsHuman(pCharacter);

    // the skin
    BYTESWAP_SWAPDATA(&pData, (u8*)&nSize, 4, 4);
    pData += 0xC;
    if (nSize == 0) {
        pCharacter->pSkin = NULL;
    } else {
        pCharacter->pSkin = SKN_Create(pData, bCrAPGolfer);
        pCharacter->pSkin->fUnread1 = fUnreadSkin;
        pCharacter->pSkin->fUnread2 = 1.0f;
        if (gSession.nGameType != GAMESTATE_FE_SETUP && gSession.nGameType != GAMESTATE_FE_RUN
            && Character_IsHuman(pCharacter)) {
            SKN_FreeRenderData(pCharacter->pSkin);
        }
    }
    pData += nSize;

    // the lighting, an entry per course
    BYTESWAP_SWAPDATA(&pData, (u8*)&pCharacter->nCourseLights, 4, 4);
    pData += 0xC;
    pCharacter->pCourseLights = Circular_MemAllocFunc(pCharacter->nCourseLights * sizeof(LightParams),
                                                      MEMTYPE_LOW, 0x40, "char.c", 3588);
    for (i = 0; i < pCharacter->nCourseLights; i++) {
        BYTESWAP_SWAPDATA(&pData, (u8*)pCharacter->pCourseLights[i].vKeyLightColor, 0xC, 4);
        pCharacter->pCourseLights[i].fUnread = 1.0f;
        BYTESWAP_SWAPDATA(&pData, (u8*)&pCharacter->pCourseLights[i].fAmbientIntensity, 4, 4);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pCharacter->pCourseLights[i].fBounceIntensity, 4, 4);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pCharacter->pCourseLights[i].fFillRightIntensity, 4, 4);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pCharacter->pCourseLights[i].fFillLeftIntensity, 4, 4);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pCharacter->pCourseLights[i].fKeyIntensity, 4, 4);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pCharacter->pCourseLights[i].fUnreadKeySetting, 4, 4);
        pData += 0xC;
    }

    // the skeleton
    BYTESWAP_SWAPDATA(&pData, (u8*)&nSize, 4, 4);
    pData += 0xC;
    if (bGolfer && gSession.nGameType != GAMESTATE_FE_SETUP && gSession.nGameType != GAMESTATE_FE_RUN) {
        if (gSession.nSplitScreen) {
            pIKInit = &gIKInitSplit;
        } else {
            pIKInit = &gIKInit;
        }
    }
    bLeftHanded = nLeftHanded == 1;
    if (bCrAPGolfer && pChoices != NULL) {
        bLeftHanded = (u8)pChoices->bLeftHanded;
    }
    Character_SetSkeleton(pCharacter, SKEL_LoadFromMem(pData, 1, pIKInit, bLeftHanded));
    if (pCharacter->pSkin != NULL) {
        Character_SetSkin(pCharacter, pCharacter->pSkin);
    }
    pCharacter->pSkeleton->fChestSwing = fChestSwing;
    pCharacter->pSkeleton->fPonytailStiffness = fPonytailStiffness;
    pCharacter->pSkeleton->fPantWindEffect = fPantWindEffect;
    pCharacter->pSkeleton->fUnread = fUnreadSkeleton;
    pCharacter->pSkeleton->fSleeveBend = fSleeveBend;
    pData += nSize;
    pCharacter->nUnreadLibOffset = pData - pStart;

    // the animation library: used as it is when its clips come with it or are in a bank; otherwise it waits
    // as an overlay of the slot's library, to be merged with it once its clips are loaded
    // (SKALIB_LoadSacClips)
    BYTESWAP_SWAPDATA(&pData, (u8*)&bHasLib, 4, 4);
    pData += 0xC;
    if (bHasLib != 0) {
        BYTESWAP_SWAPDATA(&pData, (u8*)&nSize, 4, 4);
        pData += 0xC;
        pField = pData + offsetof(TSKALibrary, pBank);
        BYTESWAP_SWAPDATA(&pField, (u8*)&nBank, 4, 4);
        pField = pData + offsetof(TSKALibrary, uFlags);
        BYTESWAP_SWAPDATA(&pField, (u8*)&uLibFlags, 4, 4);
        if (pCharacter->nSlot == ANIM_SLOT_OTHER || nBank != 0 || (uLibFlags & SKALIB_OWN_CLIPS)) {
            pCopy = Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 0x40, "char.c", 3668);
        } else {
            pCopy = Circular_MemAllocFunc(nSize, MEMTYPE_HIGH, 0x40, "char.c", 3671);
        }
        Mem_cpy(pCopy, pData, nSize);
        pLib = SKALIB_LoadLibrary(pCopy, SKALIB_GetBank(pCharacter->nSlot));
        if (pLib->pBank != NULL || (pLib->uFlags & SKALIB_OWN_CLIPS)) {
            pCharacter->pLib = pLib;
        } else {
            gLibSlots[pCharacter->nSlot].aOverlays[gLibSlots[pCharacter->nSlot].nOverlays].pWork = pLib;
            gLibSlots[pCharacter->nSlot].aOverlays[gLibSlots[pCharacter->nSlot].nOverlays].pCopy =
                Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 0x40, "char.c", 3688);
            Mem_cpy(gLibSlots[pCharacter->nSlot].aOverlays[gLibSlots[pCharacter->nSlot].nOverlays].pCopy,
                    pData, nSize);
            gLibSlots[pCharacter->nSlot].aOverlays[gLibSlots[pCharacter->nSlot].nOverlays].nSize = nSize;
            gLibSlots[pCharacter->nSlot].aOverlays[gLibSlots[pCharacter->nSlot].nOverlays].pChar = pCharacter;
            gLibSlots[pCharacter->nSlot].aOverlays[gLibSlots[pCharacter->nSlot].nOverlays].nStreamId =
                nGolferId + ANIM_SLOT_NUM;
            gLibSlots[pCharacter->nSlot].aOverlays[gLibSlots[pCharacter->nSlot].nOverlays].bCustomAnims =
                bCrAPGolfer;
            gLibSlots[pCharacter->nSlot].nOverlays++;
            pCharacter->pLib = Circular_MemAllocFunc(SKALIB_MERGED_BYTES, MEMTYPE_LOW, 0x40, "char.c", 3701);
        }
        pData += nSize;
    } else {
        pCharacter->pLib = NULL;
    }

    pCharacter->pSliderDefs = CharSlider_CreateDefinitionsFromMem(&pData);
    pCharacter->pTexData = pData;
    Character_SetPreferedPos(pCharacter);
    if (bGolfer) {
        pCharacter->pClubSet = gClubSkinSets[nClubSet];
        pCharacter->nClubHeadBone = SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_CLUBHEAD);
        pCharacter->fMaxShadowDist = 100.0f;
        pCharacter->fMaxVisibleDist = 200.0f;
    } else {
        pCharacter->nClubHeadBone = 0;
        pCharacter->fMaxShadowDist = 50.0f;
        pCharacter->fMaxVisibleDist = 100.0f;
    }
    if (pCharacter->pClubSet != NULL) {
        for (i = 0; i < CLUBCLASS_NUM; i++) {
            pSkin = pCharacter->pClubSet->apSkins[i];
            if (pSkin != NULL) {
                SKN_InitDefaultPose(pSkin, pCharacter->pSkeleton,
                                    SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_IGDRIVER) -
                                        SKEL_BONE_IGDRIVER,
                                    SKEL_BONE_IGDRIVER);
            }
        }
    }
    pCharacter->pChoices = pChoices;
    if (bCrAPGolfer) {
        Character_ApplyCrAPSettings(pCharacter, pChoices);
        SkinPart_BurnBodySkin(pCharacter);
    }
    if (gSession.nSplitScreen && Character_IsHuman(pCharacter)) {
        SKN_AllocRenderData(pCharacter->pSkin, 0);
        Character_SetPreferedPos(pCharacter);
    }
    return pCharacter;
}

static void CharSkinRef_Init(Skin* pSkin, CharSkinRef* pRef, s32 nSize) {
    pRef->nUnreadSize = nSize;
    pRef->pUnreadSkin = pSkin;
}

static void CharSkinRef_Free(void* p) {
    Circular_MemFreeFunc(p);
}

// Makes a set of club skins from a 'CLB ' object, which holds for each club class the height of the club head
// and the skin. Each class also gets its fixed point on the club (aClubPoints), the same for drivers and
// fairway woods. NULL when there is no memory for it.
static CharSkinSet* Character_CreateClubSkinSet(u8* pData) {
    CharSkinSet* pSet;
    s32 nSize;
    s32 nClass;
    int i;

    pSet = Circular_MemAllocFunc(sizeof(CharSkinSet), MEMTYPE_LOW, 0x40, "char.c", 3861);
    if (pSet == NULL) {
        return NULL;
    }
    pSet->apSkins[CLUBCLASS_DRIVER] = NULL;
    pSet->apSkins[CLUBCLASS_FAIRWAY_WOOD] = NULL;
    pSet->apSkins[CLUBCLASS_PUTTER] = NULL;
    pSet->apSkins[CLUBCLASS_IRON_3] = NULL;
    pSet->apSkins[CLUBCLASS_IRON_7] = NULL;
    pSet->apSkins[CLUBCLASS_WEDGE] = NULL;
    BYTESWAP_SWAPDATA(&pData, (u8*)&pSet->nCount, 4, 4);
    pData += 0xC;
    for (i = 0; i < pSet->nCount; i++) {
        BYTESWAP_SWAPDATA(&pData, (u8*)&nClass, 4, 4);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pSet->aHeadHeights[nClass], 4, 4);
        BYTESWAP_SWAPDATA(&pData, (u8*)&nSize, 4, 4);
        pData += 4;
        pSet->apSkins[nClass] = SKN_Create(pData, 0);
        pSet->apSkinRefs[nClass] = Circular_MemAllocFunc(sizeof(CharSkinRef), MEMTYPE_LOW, 0x40, "char.c",
                                                         3877);
        CharSkinRef_Init(pSet->apSkins[nClass], pSet->apSkinRefs[nClass], sizeof(CharSkinRef));
        if (nClass == CLUBCLASS_DRIVER || nClass == CLUBCLASS_FAIRWAY_WOOD) {
            pSet->aClubPoints[nClass][0] = 0.065f;
            pSet->aClubPoints[nClass][1] = 1.117f;
            pSet->aClubPoints[nClass][2] = -0.013f;
            pSet->aClubPoints[nClass][3] = 1.0f;
        } else if (nClass == CLUBCLASS_IRON_3) {
            pSet->aClubPoints[nClass][0] = 0.087f;
            pSet->aClubPoints[nClass][1] = 0.986f;
            pSet->aClubPoints[nClass][2] = 0.02f;
            pSet->aClubPoints[nClass][3] = 1.0f;
        } else if (nClass == CLUBCLASS_IRON_7) {
            pSet->aClubPoints[nClass][0] = 0.089f;
            pSet->aClubPoints[nClass][1] = 0.926f;
            pSet->aClubPoints[nClass][2] = 0.017f;
            pSet->aClubPoints[nClass][3] = 1.0f;
        } else if (nClass == CLUBCLASS_PUTTER) {
            pSet->aClubPoints[nClass][0] = 0.115f;
            pSet->aClubPoints[nClass][1] = 0.852f;
            pSet->aClubPoints[nClass][2] = -0.015f;
            pSet->aClubPoints[nClass][3] = 1.0f;
        } else if (nClass == CLUBCLASS_WEDGE) {
            pSet->aClubPoints[nClass][0] = 0.099f;
            pSet->aClubPoints[nClass][1] = 0.94f;
            pSet->aClubPoints[nClass][2] = 0.031f;
            pSet->aClubPoints[nClass][3] = 1.0f;
        } else {
            pSet->aClubPoints[nClass][0] = 0.0f;
            pSet->aClubPoints[nClass][1] = 0.0f;
            pSet->aClubPoints[nClass][2] = 0.0f;
            pSet->aClubPoints[nClass][3] = 1.0f;
        }
        pData += nSize;
    }
    pSet->nUnread = 0;
    return pSet;
}

// Frees every club skin set, not only the one it is given: pSet is not used.
static void Character_FreeClubSkinSets(CharSkinSet* pSet) {
    int j;
    int i;

    for (i = 0; i < VIEWCONTROLLER_NUM_COURSE_VIEWS; i++) {
        if (gClubSkinSets[i] != NULL) {
            for (j = 0; j < CLUBCLASS_NUM; j++) {
                if (gClubSkinSets[i]->apSkins[j] != NULL) {
                    SKN_Free(gClubSkinSets[i]->apSkins[j]);
                }
                if (gClubSkinSets[i]->apSkinRefs[j] != NULL) {
                    CharSkinRef_Free(gClubSkinSets[i]->apSkinRefs[j]);
                }
            }
            Circular_MemFreeFunc(gClubSkinSets[i]);
            gClubSkinSets[i] = NULL;
        }
    }
}

// Works out the box around the character's bones from the hips on (SKEL_BONE_ROOT; SKEL_BONE_ORIGIN is left
// out), grown by 0.33 each way, and the sphere around that box, which Character_ClipTest tests.
static void Character_CalculateClipPoints(TCharacter* pCharacter) {
    f32 center[4];
    f32 radius[4];
    int i;

    if (pCharacter->pSkeleton->nBones < 2) {
        return;
    }
    vec4flt_Copy3(pCharacter->pSkeleton->pMatrices[SKEL_BONE_ROOT][3], pCharacter->vMin);
    vec4flt_Copy3(pCharacter->pSkeleton->pMatrices[SKEL_BONE_ROOT][3], pCharacter->vMax);
    for (i = SKEL_BONE_ROOT + 1; i < pCharacter->pSkeleton->nBones; i++) {
        pCharacter->vMin[0] = MIN(pCharacter->pSkeleton->pMatrices[i][3][0], pCharacter->vMin[0]);
        pCharacter->vMin[1] = MIN(pCharacter->pSkeleton->pMatrices[i][3][1], pCharacter->vMin[1]);
        pCharacter->vMin[2] = MIN(pCharacter->pSkeleton->pMatrices[i][3][2], pCharacter->vMin[2]);
        pCharacter->vMax[0] = MAX(pCharacter->pSkeleton->pMatrices[i][3][0], pCharacter->vMax[0]);
        pCharacter->vMax[1] = MAX(pCharacter->pSkeleton->pMatrices[i][3][1], pCharacter->vMax[1]);
        pCharacter->vMax[2] = MAX(pCharacter->pSkeleton->pMatrices[i][3][2], pCharacter->vMax[2]);
    }
    pCharacter->vMin[0] -= 0.33f;
    pCharacter->vMin[1] -= 0.33f;
    pCharacter->vMin[2] -= 0.33f;
    pCharacter->vMax[0] += 0.33f;
    pCharacter->vMax[1] += 0.33f;
    pCharacter->vMax[2] += 0.33f;
    LLMath_Add3(pCharacter->vMin, pCharacter->vMax, center);
    LLMath_Scale3(0.5f, center, center);
    pCharacter->vSphereCenter[0] = center[0];
    pCharacter->vSphereCenter[1] = center[1];
    pCharacter->vSphereCenter[2] = center[2];
    LLMath_Subtract3(pCharacter->vMax, pCharacter->vMin, radius);
    pCharacter->fSphereRadius = (f32)Math_Sqrt(LLMath_LengthSquared3(radius)) / 2.0f;
}

// Tests whether the character's body (its bounding sphere) and shadow (a sphere of radius 3) are in the
// current view and near enough to be drawn. A golfer counts as out of view except in the view of its own
// player, PlayerID; with CHARACTER_NO_PLAYER any view will do. Also keeps the nearest the hips have come to
// the camera (fNearestCamDist) and how near the body is, 1 up to 6 units deep and falling to 0 at 15
// (fUnreadNearFade).
void Character_ClipTest(TCharacter* pCharacter, int PlayerID) {
    f32 (*pMat)[4];
    f32 fDistInViewSpace;
    f32 fDot;
    f32 fDist;
    Sphere sSphereInCamSpace;
    Vec4 xSpherePosInCamSpace;
    f32 tmpV[4];

    pMat = Character_GetRootMatrix(pCharacter);
    if (PlayerID != CHARACTER_NO_PLAYER &&
        PlayerID != ViewController_GetActivePlayerNumber(ViewController_GetCurrentViewControllerID())) {
        pCharacter->nClipResult = pCharacter->nShadowClipResult = CLIP_OUT_OF_VIEW;
        return;
    }
    vec4flt_Copy3(pCharacter->vSphereCenter, &xSpherePosInCamSpace.x);
    xSpherePosInCamSpace.w = 1.0f;
    LLMath_mat44fltMultiply(RC_spGetCurrentRenderCtx()->mModelToView, &xSpherePosInCamSpace,
                            &xSpherePosInCamSpace);
    vec4flt_Copy3(&xSpherePosInCamSpace.x, &sSphereInCamSpace.x);
    sSphereInCamSpace.radius = pCharacter->fSphereRadius;
    fDistInViewSpace = sSphereInCamSpace.z;
    pCharacter->nClipResult = LLObj_ClipSphere(&sSphereInCamSpace, RC_spGetCurrentRenderCtx(), CLIP_TO_VIEW);
    sSphereInCamSpace.radius = 3.0f;
    pCharacter->nShadowClipResult =
        LLObj_ClipSphere(&sSphereInCamSpace, RC_spGetCurrentRenderCtx(), CLIP_TO_VIEW);
    LLMath_Subtract(pMat[3], RC_spGetCurrentRenderCtxCamera()->mViewToWorld[3], tmpV);
    fDot = LLMath_DotProduct3(RC_spGetCurrentRenderCtxCamera()->mViewToWorld[2], tmpV);
    fDist = (f32)Math_Sqrt(LLMath_LengthSquared3(tmpV));
    if (fDist < pCharacter->fNearestCamDist) {
        pCharacter->fNearestCamDist = fDist;
    }
    if (fDot > Character_ComputeMaxVisableDistance(pCharacter, gSession.nSplitScreen)) {
        pCharacter->nClipResult = CLIP_OUT_OF_VIEW;
    }
    if (fDot > Character_ComputeMaxVisableShadowDistance(pCharacter, gSession.nSplitScreen)) {
        pCharacter->nShadowClipResult = CLIP_OUT_OF_VIEW;
    }
    fDistInViewSpace *= CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera());
    if (pCharacter->nClipResult == CLIP_OUT_OF_VIEW) {
        pCharacter->fUnreadNearFade = 0.0f;
    } else if (fDistInViewSpace > 15.0f) {
        pCharacter->fUnreadNearFade = 0.0f;
    } else if (fDistInViewSpace < 6.0f) {
        pCharacter->fUnreadNearFade = 1.0f;
    } else {
        pCharacter->fUnreadNearFade = 1.0f - (fDistInViewSpace - 6.0f) / 9.0f;
    }
}

// Before a view is drawn: poses the skins of every character whose body or shadow is in view and that is not
// posed yet, but for the golfer the view hides (CameraController_GetClippedGolfer) and those not drawn. The
// flag (CHARACTER_HIDE_WITH_FLAG_OUT) is hidden while the view has it out of the cup.
void Character_PreRenderAll(void) {
    int i;
    int iPlayer2Clip;
    u8 bPreRender;
    int bBodyInView;

    CharacterRender_StartNewFrame();
    SKN_BeginFrame();
    for (i = 0; i < gNumCharacters; i++) {
        iPlayer2Clip = CameraController_GetClippedGolfer();
        gCharacters[i]->uCharFlags &= ~CHARACTER_SKIP_POSING;
        if (gCharacters[i]->uCharFlags & CHARACTER_HIDE_WITH_FLAG_OUT) {
            if (ViewController_GetCurrentViewController()->bFlagOut) {
                gCharacters[i]->uCharFlags |= CHARACTER_HIDDEN;
            } else {
                gCharacters[i]->uCharFlags &= ~CHARACTER_HIDDEN;
            }
        }
        bBodyInView = Character_GetClipResult(gCharacters[i]) != CLIP_OUT_OF_VIEW;
        bPreRender = bBodyInView || Character_GetShadowClipResult(gCharacters[i]) != CLIP_OUT_OF_VIEW;
        bPreRender = bPreRender && iPlayer2Clip != gCharacters[i]->nPlayer;
        bPreRender = bPreRender && !(gCharacters[i]->uCharFlags &
                                     (CHARACTER_SKIP_POSING | CHARACTER_NOT_DRAWN | CHARACTER_HIDDEN));
        // fake match: bPreRender is 0 or 1 already
        bPreRender = bPreRender != 0;
        if (bPreRender && gCharacters[i]->bPosed == 0) {
            CharacterRender_PreRender(gCharacters[i], 0);
        }
    }
}

// Draws every character in view (CharacterRender_Render, with the SKIN_DRAW_ flags), but for the golfer the
// view hides (CameraController_GetClippedGolfer) and those not drawn. With SKIN_DRAW_LIGHT_SET_3, golfers
// only.
void Character_RenderAll(u32 flags) {
    int i;
    int iPlayer2Clip;

    if (gNumCharacters != 0) {
        CharacterRender_RenderSetup(flags);
        for (i = 0; i < gNumCharacters; i++) {
            iPlayer2Clip = CameraController_GetClippedGolfer();
            if (Character_GetClipResult(gCharacters[i]) != CLIP_OUT_OF_VIEW &&
                iPlayer2Clip != gCharacters[i]->nPlayer &&
                !(gCharacters[i]->uCharFlags & (CHARACTER_NOT_DRAWN | CHARACTER_HIDDEN)) &&
                (Character_IsHuman(gCharacters[i]) || !(flags & SKIN_DRAW_LIGHT_SET_3))) {
                CharacterRender_Render(gCharacters[i], flags);
            }
        }
    }
}

// Each frame: moves every character's animation on by dt, except while the pause menu is open on a hole.
void Character_UpdateAll(f32 dt) {
    int i;

    if (gSession.nGameType != GAMESTATE_IG_PLAY_HOLE || !GUI_IsPauseMenuOpen()) {
        for (i = 0; i < gNumCharacters; i++) {
            Character_UpdateAnimation(gCharacters[i], 0, dt);
        }
    }
}

// Hangs the club from the golfer's hand or not, as the clip says (SKA_CLUB_IN_HAND). In the hand, the club
// bone is a child of the wrist again. Otherwise it becomes a child of SKEL_BONE_ORIGIN, where the golfer
// stands, and where it was held is kept relative to that bone (qGripFromOrigin, vGripFromOrigin; for a
// left-hander turned half round and mirrored in z). Returns 1 when this changed, else 0.
int Character_UpdateClubAttachment(TCharacter* pCharacter, TSkeletonAnimation* pClip) {
    TSkeleton* pSkeleton;
    f32 qOriginInverse[4];
    f32 vOffset[4];
    f32 qGrip[4];
    f32 qTurn[4];

    if (pClip->uFlags & SKA_CLUB_IN_HAND) {
        if (pCharacter->uCharFlags & CHARACTER_CLUB_ON_ORIGIN) {
            pCharacter->uCharFlags &= ~CHARACTER_CLUB_ON_ORIGIN;
            pCharacter->pSkeleton->pBones[pCharacter->nGripBone].nParent = pCharacter->nWristBone;
            return 1;
        }
    } else if (!(pCharacter->uCharFlags & CHARACTER_CLUB_ON_ORIGIN)) {
        pSkeleton = pCharacter->pSkeleton;
        pCharacter->uCharFlags |= CHARACTER_CLUB_ON_ORIGIN;
        pCharacter->pSkeleton->pBones[pCharacter->nGripBone].nParent = SKEL_BONE_ORIGIN;
        Quat_Invert(pSkeleton->pPoses[SKEL_BONE_ORIGIN].qRot, qOriginInverse);
        Quat_Multiply(pSkeleton->pPoses[pCharacter->nGripBone].qRot, qOriginInverse,
                      pCharacter->qGripFromOrigin);
        if (Character_IsLeftHanded(pCharacter)) {
            Legacy_Quat_BuildFromPitch(PI, qTurn);
            Quat_Multiply(pCharacter->qGripFromOrigin, qTurn, qGrip);
            Quat_Copy(qGrip, pCharacter->qGripFromOrigin);
        }
        LLMath_Subtract(pSkeleton->pPoses[pCharacter->nGripBone].vPos,
                        pSkeleton->pPoses[SKEL_BONE_ORIGIN].vPos, vOffset);
        vOffset[3] = 0.0f;
        Quat_RotateVector(qOriginInverse, vOffset, pCharacter->vGripFromOrigin);
        pCharacter->vGripFromOrigin[3] = 0.0f;
        if (Character_IsLeftHanded(pCharacter)) {
            pCharacter->vGripFromOrigin[2] = -pCharacter->vGripFromOrigin[2];
        }
        return 1;
    }
    return 0;
}

// Plays pClip on the character, with the face morphs that go with it. With bNoBlend it starts on its own;
// otherwise it starts now and what was playing ends fBlendTime seconds later, blending into it. A golfer's
// club goes where the clip has it. Does nothing for NULL.
void Character_PlayClip(TCharacter* pCharacter, TSkeletonAnimation* pClip, int bNoBlend, f32 fBlendTime) {
    TSKABlendInfo info;
    TSKABlendData* pNode;
    TSKABlendData* pNew;
    TSKATime* pSkaTime;
    f32 fLength;

    pNode = &pCharacter->blend;
    pNew = NULL;
    pSkaTime = &pCharacter->anim;
    if (pClip == NULL) {
        return;
    }
    if (Character_IsHuman(pCharacter)) {
        Character_UpdateClubAttachment(pCharacter, pClip);
    }
    pCharacter->pUnreadMorphLib = NULL;
    if (bNoBlend) {
        SKABlendData_Shutdown(&pNode, 0);
        SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, SKABLENDFORMAT_SKELETON, SKABlender_BlendLinear, 0);
        SKABlender_SetBlender(pNode, SKABlender_BlendLinear, 0.5f);
        SKATime_SetTimeScale(pSkaTime, 1.0f);
        pSkaTime->nUnread1 = 0;
        pSkaTime->uFlags = 0;
        pSkaTime->nPlays = -1;
        pSkaTime->fTime = 0.0f;
    }
    SKABlendData_Init(&pNew, SKABLENDTYPE_CHANNEL, SKABLENDFORMAT_SKELETON, SKABlender_BlendLinear, 1);
    SKAChannel_SetChannel(&pCharacter->blend, pNew, pClip, 1.0f);
    if (!bNoBlend) {
        SKABlender_ClampT1(&pCharacter->blend, &pCharacter->anim, pCharacter->anim.fTime + fBlendTime);
        info.fOffset = 0.0f;
        info.fFrom = 0.0f;
        fLength = pClip->fDuration;
        info.fTo = fLength;
        info.fTagTime = -1.0f;
        if (fLength > info.fTo) {
            info.fTo = fLength;
        }
        info.fStart = pSkaTime->fTime + info.fOffset;
        info.fEnd = info.fStart + (info.fTo - info.fFrom);
        SKABlender_AddBlenderData(pCharacter, pNew, &pNode, &info, SKABlender_BlendLinear, 1);
    } else {
        SKABlender_AddBlenderData(pCharacter, pNew, &pNode, NULL, SKABlender_BlendLinear, 0);
        info.fStart = 0.0f;
    }
    pSkaTime->fStart = pNode->fStart;
    pSkaTime->fEnd = pNode->fEnd;
    Character_InitSKATags(pCharacter, pClip, info.fStart);
    if (pClip != NULL && pClip->pMtaLib != NULL) {
        CharacterState_PlayClipMorphs(pCharacter, pClip->pMtaLib, bNoBlend, fBlendTime);
    }
    pCharacter->pCurClip = pClip;
    DynChain_Reset(pCharacter->pSkeleton->pPonytailChain, pCharacter->pSkeleton);
    DynChain_Reset(pCharacter->pSkeleton->pRightChestChain, pCharacter->pSkeleton);
    DynChain_Reset(pCharacter->pSkeleton->pLeftChestChain, pCharacter->pSkeleton);
}

// Frees a character and what it owns; the clubs are shared (gClubSkinSets) and stay. In the menus its slot's
// clip bank is let go too, for the next golfer's.
void Character_Free(TCharacter* pCharacter) {
    TSKABlendData* pNode;
    int i;
    int nSlot;

    if (pCharacter != NULL) {
        nSlot = pCharacter->nSlot;
        if (pCharacter->nTexBankSlot >= 0) {
            TG_vFreeTextureGroupID(pCharacter->nTexBankSlot);
        }
        pNode = &pCharacter->blend;
        SKABlendData_Shutdown(&pNode, 0);
        pNode = &pCharacter->morphBlend;
        SKABlendData_Shutdown(&pNode, 0);
        if (pCharacter->pSkin != NULL) {
            SKN_Free(pCharacter->pSkin);
        }
        if (pCharacter->pLib != NULL) {
            SKALIB_FreeLibrary(pCharacter->pLib);
        }
        SKEL_Free(pCharacter->pSkeleton);
        pCharacter->pSkeleton = NULL;
        for (i = 0; i < CHARACTER_NUM_EXPANDED_FRAMES; i++) {
            Circular_MemFreeFunc(pCharacter->aExpandedFrames[i].pRots);
        }
        if (pCharacter->pCourseLights != NULL) {
            Circular_MemFreeFunc(pCharacter->pCourseLights);
        }
        if (pCharacter->pRecords != NULL) {
            Circular_MemFreeFunc(pCharacter->pRecords);
        }
        if (Character_IsHuman(pCharacter)) {
            Character_FreeTextures(pCharacter);
        }
        if (pCharacter->pSliderDefs != NULL) {
            CharSlider_Free(pCharacter->pSliderDefs);
        }
        Circular_MemFreeFunc(pCharacter);
        if (gSession.nGameType == GAMESTATE_FE_RUN) {
            SKALIB_ReleaseBank(nSlot);
        }
    }
}

// Adds a character to the table of characters; NULL when it is full.
static TCharacter* Character_Add(TCharacter* pCharacter) {
    if (gNumCharacters >= MAX_CHARACTERS) {
        return NULL;
    }
    gCharacters[gNumCharacters] = pCharacter;
    pCharacter->nIndex = gNumCharacters;
    gNumCharacters++;
    return pCharacter;
}

// Starts the characters for a round: the swing IK on, blend trees of up to six clips (four in split screen),
// and a change to what a skin wears goes into all four copies of its choices.
void Character_InitIG(void) {
    int nMaxClips;
    CharacterSkin_Init();
    CharacterTex_Init();
    SKEL_EnableIK(1);
    nMaxClips = 6;
    if (gSession.nSplitScreen) {
        nMaxClips = 4;
    }
    gMaxBlendClips = nMaxClips;
    AnimStream_Init();
    SkinPart_Init();
    SkinPart_SetChangeAllCopies(1);
    CharacterRender_InitModule();
}

void Character_CloseIG(void) {
    CharacterRender_CloseModule();
    SkinPart_Shutdown_Empty();
    AnimStream_Close();
    CharacterSkin_Close();
    CharacterTex_Close();
}

// In a single view, the golfers' body skins give up their render data as a hole closes.
void Character_ExitHole(void) {
    CharacterSkin_FreeAll();
}

// Starts the characters for the menus: no swing IK, blend trees of up to three clips, and a change to what a
// skin wears goes only into the newest copy of its choices.
void Character_InitFE(void) {
    CharacterTex_Init();
    SKEL_EnableIK(0);
    gMaxBlendClips = 3;
    SkinPart_Init();
    SkinPart_SetChangeAllCopies(0);
    SKN_Init_Empty(1800);
    HwsRender_AllocVertexBuffer(1);
}

void Character_CloseFE(void) {
    CharacterTex_Close();
    SkinPart_Shutdown_Empty();
    SKN_Shutdown();
    HwsRender_FreeVertexBuffer();
}

PlayerChar gPlayerChars[NUM_PLAYER_SLOTS] = { 0 };

// Starts the character system as the menus or a round load. The club bones' ids are their names, eight
// characters as one number.
void Legacy_Character_InitModule(void) {
    int i;

    SKALIB_InitModule();
    MtaLib_InitModule();
    SKEL_InitModule();
    AnimBlender_InitModule();
    for (i = 0; i < VIEWCONTROLLER_NUM_COURSE_VIEWS; i++) {
        gClubSkinSets[i] = NULL;
    }
    gClubBoneIds[CLUBCLASS_DRIVER] = *(u64*)"IGdriver";
    gClubBoneIds[CLUBCLASS_PUTTER] = *(u64*)"IGputter";
    gClubBoneIds[CLUBCLASS_IRON_3] = *(u64*)"IGiron3";
    gClubBoneIds[CLUBCLASS_IRON_7] = *(u64*)"IGiron7";
    gClubBoneIds[CLUBCLASS_WEDGE] = *(u64*)"IGwedge";
    for (i = 0; i < CRAP_NUM_GOLFERS; i++) {
        gFEGolferChars[i] = NULL;
    }
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        gPlayerChars[i].pChar = NULL;
    }
    gCharTexStreamedPlayer = -1;
}

// Frees the clubs and every character in gCharacters, and shuts the character system down.
void Legacy_Character_CloseModule(void) {
    int i;

    for (i = 0; i < VIEWCONTROLLER_NUM_COURSE_VIEWS; i++) {
        if (gClubSkinSets[i] != NULL) {
            Character_FreeClubSkinSets(gClubSkinSets[i]);
        }
        gClubSkinSets[i] = NULL;
    }
    for (i = 0; i < gNumCharacters; i++) {
        Character_Free(gCharacters[i]);
        gCharacters[i] = NULL;
    }
    gNumCharacters = 0;
    SKALIB_CloseModule();
    MtaLib_CloseModule();
    SKEL_CloseModule();
    AnimBlender_CloseModule();
}

// Frees the characters in gFEGolferChars. Nothing puts one there, so there is never any to free.
void Character_FreeFEGolfers(void) {
    int i;

    for (i = 0; i < CRAP_NUM_GOLFERS; i++) {
        Character_Free(gFEGolferChars[i]);
        gFEGolferChars[i] = NULL;
    }
}

int Character_GetGolferModelID(int nPlayer) {
    return gGolferTable[gSession.nGolfer[nPlayer]].modelID;
}

// Whether the player's golfer is one made in create-a-player.
static int Character_IsCrAPGolfer(int nPlayer) {
    int b = 0;
    if (gSession.nGolfer[nPlayer] >= FIRST_CREATED_GOLFER && gSession.nGolfer[nPlayer] <= NUM_GOLFERS - 1) {
        b = 1;
    }
    return b;
}

// Puts a club in the character's hands: sets its club class (ClubClass), and moves the club head bone to
// where that club's head is. Does nothing for a character without clubs.
void Character_SelectClub(TCharacter* pCharacter, int club) {
    int nClubHeadBone;

    if (pCharacter == NULL || pCharacter->pSkeleton == NULL || pCharacter->nSlot < 0 ||
        pCharacter->nSlot >= ANIM_SLOT_NUM) {
        return;
    }
    nClubHeadBone = SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_CLUBHEAD);
    if (pCharacter->pClubSet != NULL) {
        pCharacter->nClubClass = club;
        pCharacter->pSkeleton->pBones[nClubHeadBone].vLocalPos[1]
                = pCharacter->pClubSet->aHeadHeights[pCharacter->nClubClass];
    }
}

// Sets the shot the character's clips are picked for (a ClipKey). Whatever pNeverSet were, the
// CLIPKEY_UNUSED2 would be written over at once.
static void Character_SelectShotType(TCharacter* pCharacter, int shotType) {
    if (pCharacter->pNeverSet != NULL && pCharacter->pNeverSet->uValue == 6 && shotType == CLIPKEY_DRIVE) {
        pCharacter->nClipKey = CLIPKEY_UNUSED2;
    }
    pCharacter->nClipKey = shotType;
}

// Gives the player's golfer the player's shot kind and club. When either is new, the golfer goes back to
// addressing the ball, set up for the shot from the start.
void Character_InitNewClubAndShotType(int PlayerID) {
    Player* Plr_p = &gPlayers[PlayerID];
    TCharacter* pCharacter = Plr_p->pCharacterAnim;
    int prevShotType = pCharacter->nShotKind;
    int prevClubType;

    Character_SelectGameShotType(pCharacter, Plr_p->type);
    prevClubType = pCharacter->nClub;
    Character_SelectGameClub(pCharacter, Plr_p->club);
    if (prevClubType != Plr_p->club || prevShotType != Plr_p->type) {
        pCharacter->nTargetState = CHARANIM_NONE;
        pCharacter->uCharFlags |= CHARACTER_CLUB_CHANGED;
        CharacterState_SetSKAState(pCharacter, CHARANIM_ADDRESS);
        Character_AlignShotWithTarget(PlayerID, 1, 1);
    }
}

// Per shot kind (Player.type), the clips for it.
s32 gShotKindClipKeys[SHOT_TYPES_MAX_e] = {
    CLIPKEY_PUTT, CLIPKEY_DRIVE, CLIPKEY_CHIP, CLIPKEY_PITCH, CLIPKEY_PUNCH, CLIPKEY_FLOP,
    CLIPKEY_UNUSED1, CLIPKEY_UNUSED2
};

// Per club class, how far back from the ball the golfer stands (Character_SetupForShot), in the directions
// of SKEL_BONE_ORIGIN's x and z axes (z the other way for a left-hander). The point the club head is set to
// moves back with the golfer, and by y up.
f32 gClubStanceOffsets[CLUBCLASS_NUM][3] = {
    { 0.058f, 0.0f, 0.025f },
    { 0.058f, 0.0f, 0.025f },
    { 0.045f, -0.024f, 0.05f },
    { 0.04f, 0.0f, 0.075f },
    { 0.04f, 0.0f, 0.075f },
    { 0.045f, -0.0f, 0.075f },
};

// Gives the character a shot kind (Player.type), and the clips that go with it.
void Character_SelectGameShotType(TCharacter* pCharacter, int shot) {
    if (pCharacter != NULL) {
        Character_SelectShotType(pCharacter, gShotKindClipKeys[shot]);
        pCharacter->nShotKind = shot;
    }
}

// Gives the character a club (Player.club) and the club class it belongs to. The situation scripts are told
// of the club.
void Character_SelectGameClub(TCharacter* pCharacter, int clubType) {
    int aClubClass[CLUB_MAX_e] = {
        CLUBCLASS_DRIVER, CLUBCLASS_DRIVER, CLUBCLASS_DRIVER,
        CLUBCLASS_DRIVER, CLUBCLASS_DRIVER, CLUBCLASS_DRIVER,
        CLUBCLASS_FAIRWAY_WOOD, CLUBCLASS_FAIRWAY_WOOD, CLUBCLASS_FAIRWAY_WOOD,
        CLUBCLASS_IRON_3, CLUBCLASS_IRON_3, CLUBCLASS_IRON_3, CLUBCLASS_IRON_3, CLUBCLASS_IRON_3,
        CLUBCLASS_IRON_7, CLUBCLASS_IRON_7, CLUBCLASS_IRON_7, CLUBCLASS_IRON_7,
        CLUBCLASS_WEDGE, CLUBCLASS_WEDGE, CLUBCLASS_WEDGE, CLUBCLASS_WEDGE,
        CLUBCLASS_WEDGE, CLUBCLASS_WEDGE, CLUBCLASS_WEDGE,
        CLUBCLASS_PUTTER
    };

    if (pCharacter != NULL) {
        SitDev_SetupClubCondition(clubType);
        pCharacter->nClub = clubType;
        Character_SelectClub(pCharacter, aClubClass[clubType]);
    }
}

// Sets the emotion the golfer's clips are picked for.
void Character_SetEmotion(TCharacter* pCharacter, eSkaEmotionState Emotion) {
    pCharacter->nEmotion = Emotion;
}

// Has the player's golfer set up for the shot on its next update: at the ball, facing the target
// (Character_SetupForShot). initIK also has it take its stance with the club head at the ball, and resetPos
// has the ground under its feet sampled again.
void Character_AlignShotWithTarget(int PlayerID, u8 resetPos, u8 initIK) {
    TCharacter* pCharacter = gPlayers[PlayerID].pCharacterAnim;
    pCharacter->uCharFlags |= CHARACTER_SETUP_FOR_SHOT;
    if (initIK) {
        pCharacter->uCharFlags |= CHARACTER_INIT_IK;
    } else {
        pCharacter->uCharFlags &= ~CHARACTER_INIT_IK;
    }
    if (resetPos) {
        pCharacter->uCharFlags |= CHARACTER_RESET_POS;
    }
}

static inline f32* Player_GetBallPos(int PlayerID) {
    return gPlayers[PlayerID].ball.location;
}

// Puts the golfer at its player's ball, facing the target. With CHARACTER_INIT_IK it then takes its stance:
// the pose its swing clip starts in (or hits the ball in, with CHARACTER_POSE_AT_HIT), moved back from the
// ball by the club's offset, feet on the ground, and the IK solved so that the club head comes to the ball.
// The solution is used at address, while the golfer is not fidgeting, and in the downswing; otherwise its
// weight is 0.
static void Character_SetupForShot(TCharacter* pCharacter) {
    f32 dir[4];
    f32 dX[4];
    f32 dZ[4];
    f32 targetPos[4];
    int initIK;
    int resetPos;
    int bPoseAtHit;
    TSkeleton* pSkeleton;
    f32* pBallPos;
    Player* Plr_p;
    TIKSkeleton* pIKSkeleton;
    TSkeletonAnimation* pOldClip;
    TSkeletonAnimation* pClip;
    f32 y;
    f32 dy;
    int iWaistID;
    int iClubID;

    Plr_p = &gPlayers[pCharacter->nPlayer];
    pSkeleton = pCharacter->pSkeleton;
    resetPos = pCharacter->uCharFlags & CHARACTER_RESET_POS;
    initIK = pCharacter->uCharFlags & CHARACTER_INIT_IK;
    bPoseAtHit = pCharacter->uCharFlags & CHARACTER_POSE_AT_HIT;
    pBallPos = Player_GetBallPos(pCharacter->nPlayer);
    Character_SetPosition(pCharacter, pBallPos, 0);
    pCharacter->uCharFlags &= ~(CHARACTER_POSE_AT_HIT | CHARACTER_RESET_POS | CHARACTER_INIT_IK |
                                CHARACTER_SETUP_FOR_SHOT);
    if (pCharacter->pNeverSet != NULL && pCharacter->pNeverSet->uValue == 6 &&
        pCharacter->nClipKey == CLIPKEY_DRIVE) {
        pCharacter->nClipKey = CLIPKEY_UNUSED2;
    }
    LLMath_Subtract(Plr_p->targetPos, pBallPos, dir);
    dir[1] = 0.0f;
    Character_SetOrientationVec(pCharacter, dir, 0.0f);
    Quat_Copy(pSkeleton->pBones[SKEL_BONE_ORIGIN].qLocalRot, pSkeleton->pPoses[SKEL_BONE_ORIGIN].qRot);
    Quat_Copy(pSkeleton->pBones[SKEL_BONE_ORIGIN].vLocalPos, pSkeleton->pPoses[SKEL_BONE_ORIGIN].vPos);
    Quat_QuatToMatrix(pSkeleton->pPoses[SKEL_BONE_ORIGIN].qRot, pSkeleton->pMatrices[SKEL_BONE_ORIGIN]);
    Vec4_CopyPoint(pSkeleton->pPoses[SKEL_BONE_ORIGIN].vPos, pSkeleton->pMatrices[SKEL_BONE_ORIGIN][3]);
    if (initIK && (pIKSkeleton = pCharacter->pSkeleton->pIKSkeleton) != NULL) {
        pOldClip = pCharacter->pCurClip;
        iWaistID = SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_ROOT);      // } not used
        iClubID = SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_IGDRIVER);   // }
        pClip = Character_PickClip(pCharacter, IGSKA_SWING, pCharacter->nEmotion, NULL);
        if (pClip->pSwingProfile == NULL) {
            SKEL_ResetIKSkeleton(pIKSkeleton);
            SKEL_SetIKSolutionWeight(pCharacter->pSkeleton->pIKSkeleton, 0.0f);
            pCharacter->pSkeleton->pIKSkeleton->fIKBlendLeft = 0.0f;
            return;
        }
        if (pIKSkeleton->pClip != pClip) {
            pIKSkeleton->pClip = pClip;
            SKA_SetLeftHanded(pCharacter->pSkeleton->bLeftHanded);
            if (bPoseAtHit) {
                SKA_Update(pCharacter, pClip, &pIKSkeleton->pose, NULL, pClip->pTags[SKATAG_BALL_HIT].fTime);
            } else {
                SKA_Update(pCharacter, pClip, &pIKSkeleton->pose, NULL, 0.0f);
            }
        }
        Character_UpdateClubAttachment(pCharacter, pIKSkeleton->pClip);
        LLMath_Scale(-gClubStanceOffsets[pCharacter->nClubClass][0],
                     pCharacter->pSkeleton->pMatrices[SKEL_BONE_ORIGIN][0], dX);
        LLMath_Scale(-gClubStanceOffsets[pCharacter->nClubClass][2],
                     pCharacter->pSkeleton->pMatrices[SKEL_BONE_ORIGIN][2], dZ);
        if (pCharacter->pSkeleton->bLeftHanded) {
            dZ[0] = -dZ[0];
            dZ[2] = -dZ[2];
        }
        LLMath_Add(dX, pCharacter->pSkeleton->pBones[SKEL_BONE_ORIGIN].vLocalPos,
                   pCharacter->pSkeleton->pBones[SKEL_BONE_ORIGIN].vLocalPos);
        LLMath_Add(dZ, pCharacter->pSkeleton->pBones[SKEL_BONE_ORIGIN].vLocalPos,
                   pCharacter->pSkeleton->pBones[SKEL_BONE_ORIGIN].vLocalPos);
        Quat_Copy(pSkeleton->pBones[SKEL_BONE_ORIGIN].vLocalPos, pSkeleton->pPoses[SKEL_BONE_ORIGIN].vPos);
        Vec4_CopyPoint(pSkeleton->pPoses[SKEL_BONE_ORIGIN].vPos, pSkeleton->pMatrices[SKEL_BONE_ORIGIN][3]);
        SKEL_ResetIKSkeleton(pIKSkeleton);
        if (pCharacter->pClubSet != NULL) {
            pIKSkeleton->pose.aBones[pCharacter->nClubHeadBone].vPos[1]
                    = pCharacter->pClubSet->aHeadHeights[pCharacter->nClubClass];
        }
        SKEL_UpdateState(pCharacter->pSkeleton, &pIKSkeleton->pose, 1);
        Character_UpdateTestPoints(pCharacter);
        if (resetPos) {
            pCharacter->nFootPointStart = -1;
            Character_UpdateFeetTerrainInfo(pCharacter, 1);
        }
        y = pCharacter->pSkeleton->pBones[SKEL_BONE_ORIGIN].vLocalPos[1];
        Character_PlaceFeetOnGround(pCharacter);
        dy = pCharacter->pSkeleton->pBones[SKEL_BONE_ORIGIN].vLocalPos[1] - y;
        SKEL_TranslateIKChainY(pCharacter->pSkeleton, &pCharacter->pSkeleton->pIKSkeleton->pChains[0], dy);
        SKEL_TranslateIKChainY(pCharacter->pSkeleton, &pCharacter->pSkeleton->pIKSkeleton->pChains[1], dy);
        LLMath_Add(gPlayers[pCharacter->nPlayer].ball.location, dX, targetPos);
        LLMath_Add(targetPos, dZ, targetPos);
        targetPos[1] += gClubStanceOffsets[pCharacter->nClubClass][1];
        SKEL_InitIKSkeleton(pCharacter, targetPos, resetPos);
        pCharacter->pSkeleton->pIKSkeleton->nUnreadClipKey = pCharacter->nClipKey;
        pCharacter->pSkeleton->pIKSkeleton->nUnreadClubClass = pCharacter->nClubClass;
        if (((pCharacter->nCurState == CHARANIM_ADDRESS || pCharacter->nTargetState == CHARANIM_ADDRESS) &&
             CharacterState_IsNotFidgeting(pCharacter)) ||
            pCharacter->nCurState == CHARANIM_DOWNSWING) {
            SKEL_SetIKSolutionWeight(pCharacter->pSkeleton->pIKSkeleton, 1.0f);
        } else {
            SKEL_SetIKSolutionWeight(pCharacter->pSkeleton->pIKSkeleton, 0.0f);
        }
        if (pOldClip != NULL) {
            Character_UpdateClubAttachment(pCharacter, pOldClip);
        }
    }
    if (pCharacter->pSkeleton->pIKSkeleton != NULL) {
        pCharacter->pSkeleton->pIKSkeleton->fIKBlendLeft = 0.0f;
    }
}

// Makes the clubs from the 'CLB ' object (the club models), twice in split screen, one set per view. Does
// nothing while there are clubs already.
static void Character_ClubStreamCallbackIG(TStreamData* pObject) {
    if (gClubSkinSets[0] == NULL) {
        if (gSession.nSplitScreen) {
            gClubSkinSets[0] = Character_CreateClubSkinSet(pObject->pData);
            gClubSkinSets[1] = Character_CreateClubSkinSet(pObject->pData);
        } else {
            gClubSkinSets[0] = Character_CreateClubSkinSet(pObject->pData);
            gClubSkinSets[1] = NULL;
        }
    }
    Circular_MemFreeFunc(pObject);
}

// The same for the menus, where there is only one view.
static void Character_ClubStreamCallbackFE(TStreamData* pObject) {
    if (gClubSkinSets[0] == NULL) {
        gClubSkinSets[0] = Character_CreateClubSkinSet(pObject->pData);
        gClubSkinSets[1] = NULL;
    }
    Circular_MemFreeFunc(pObject);
}

void Character_RegisterClubStreamClientIG(void) {
    Stream_RegisterLoadChunkCallback('CLB ', Character_ClubStreamCallbackIG);
}

void Character_RegisterClubStreamClientFE(void) {
    Stream_RegisterLoadChunkCallback('CLB ', Character_ClubStreamCallbackFE);
}

void Character_UnregisterClubStreamClient(void) {
    Stream_UnregisterLoadChunkCallback('CLB ');
}

// Makes the characters of a 'CHR ' object (a golfer's model): one for each player with that golfer who has
// none yet. A created golfer gets its player's saved look. Each is then dressed, and its textures and its
// clubs' loaded. Texture lookups meanwhile keep to the banks with the player's reference ID.
static void Character_GolferStreamCallbackIG(TStreamData* pObject) {
    u32 uModel = pObject->uId;
    int i;
    int nSet;
    int nGolferModel;
    TCharacter* pCharacter;

    TG_vEnableReferenceIDManagement(1);
    for (i = 0; i < gSession.nNumPlayers; i++) {
        nGolferModel = Character_GetGolferModelID(i);
        if (nGolferModel == uModel && gPlayerChars[i].pChar == NULL) {
            TG_vSetCurrentReferenceID(i);
            nSet = gSession.nSplitScreen ? i : 0;
            gPlayerChars[i].pChar =
                Character_Add(Character_CreateFromMem(pObject->pData, 0, nSet, uModel,
                                                      Character_IsCrAPGolfer(i), &gpSaveData[i].choices));
            if (gPlayerChars[i].pChar->pSkin != NULL && Character_IsHuman(gPlayerChars[i].pChar)) {
                Character_SetClubsAndClothes(gPlayerChars[i].pChar, i);
            }
            if (gPlayerChars[i].pChar->pSkin != NULL && Character_IsHuman(gPlayerChars[i].pChar)) {
                pCharacter = gPlayerChars[i].pChar;
                pCharacter->apSkins[0] = pCharacter->pSkin;
                pCharacter->apSkins[1 + CLUBCLASS_DRIVER] = pCharacter->pClubSet->apSkins[CLUBCLASS_DRIVER];
                pCharacter->apSkins[1 + CLUBCLASS_FAIRWAY_WOOD] =
                    pCharacter->pClubSet->apSkins[CLUBCLASS_FAIRWAY_WOOD];
                pCharacter->apSkins[1 + CLUBCLASS_PUTTER] = pCharacter->pClubSet->apSkins[CLUBCLASS_PUTTER];
                pCharacter->apSkins[1 + CLUBCLASS_IRON_3] = pCharacter->pClubSet->apSkins[CLUBCLASS_IRON_3];
                pCharacter->apSkins[1 + CLUBCLASS_IRON_7] = pCharacter->pClubSet->apSkins[CLUBCLASS_IRON_7];
                pCharacter->apSkins[1 + CLUBCLASS_WEDGE] = pCharacter->pClubSet->apSkins[CLUBCLASS_WEDGE];
                pCharacter->nSkins = 1 + CLUBCLASS_NUM;
                Character_LoadTextures(pCharacter, pCharacter->apSkins, pCharacter->nSkins);
            }
        }
    }
    TG_vEnableReferenceIDManagement(0);
    Circular_MemFreeFunc(pObject);
}

void Character_RegisterGolferStreamClientIG(void) {
    Stream_RegisterLoadChunkCallback('CHR ', Character_GolferStreamCallbackIG);
}

// Makes the menus' golfer (gpCrAPState->pLoadingGolfer) from its 'CHR ' object. The UI file goes to ARAM
// meanwhile, so that the object can be copied into its buffer and freed first. The golfer is put in its
// place with a wedge, playing a clip of FESKA_DISPLAY, and the created golfers' models get the profile's
// look. Unless the menus want another golfer by now, it also takes its dynamic textures: two groups, as
// every golfer made in the menus has (Character_Create).
static void Character_GolferStreamCallbackFE(TStreamData* pObject) {
    TStreamData* pCopy;
    TCharacter* pCharacter;
    TSkeletonAnimation* pClip;

    Circular_ClearMemorySizeRecorder();
    Circular_StartMemorySizeRecorder();
    UI_ParkFileInAram();
    pCopy = UI_GetFileBuffer();
    Mem_cpy(pCopy, pObject, pObject->uSize + USTREAM_DATA_ALIGN);
    Circular_MemFreeFunc(pObject);
    pCopy->pData = (u8*)pCopy + USTREAM_DATA_ALIGN;
    gpCrAPState->pLoadingGolfer->pChar = Character_CreateFromMem(pCopy->pData, 0, 0, pCopy->uId, 0, NULL);
    Circular_StopMemorySizeRecorder();
    Circular_GetCurrentMemorySizeRecorder();
    Character_LoadTextures(gpCrAPState->pLoadingGolfer->pChar, NULL, 0);
    UI_RestoreFileFromAram();
    gpCrAPState->pLoadingGolfer->pChar->anim.nPlays = -1;
    Character_SetPosition(gpCrAPState->pLoadingGolfer->pChar, gFEGolferPos, 1);
    Character_SetOrientation(gpCrAPState->pLoadingGolfer->pChar, gpCrAPState->fFacing);
    if (gpCrAPState->pLoadingGolfer->pChar->nGolferId == CREATED_GOLFER_MODEL_MALE
        || gpCrAPState->pLoadingGolfer->pChar->nGolferId == CREATED_GOLFER_MODEL_FEMALE) {
        Character_ApplyCrAPSettings(gpCrAPState->pLoadingGolfer->pChar, &FE_GetCurrentProfile()->choices);
    }
    Character_SelectClub(gpCrAPState->pLoadingGolfer->pChar, CLUBCLASS_WEDGE);
    pClip = Character_PickClip(gpCrAPState->pLoadingGolfer->pChar, FESKA_DISPLAY, SKAEMOTION_NEUTRAL, NULL);
    Character_PlayClip(gpCrAPState->pLoadingGolfer->pChar, pClip, 1, 0.0f);
    if (gpCrAPState->pLoadingGolfer->nGolferId == gpCrAPState->nStreamingGolferId) {
        pCharacter = gpCrAPState->pLoadingGolfer->pChar;
        pCharacter->nSkins = 1 + CLUBCLASS_NUM;
        pCharacter->apSkins[0] = pCharacter->pSkin;
        pCharacter->apSkins[1 + CLUBCLASS_DRIVER] = pCharacter->pClubSet->apSkins[CLUBCLASS_DRIVER];
        pCharacter->apSkins[1 + CLUBCLASS_FAIRWAY_WOOD] =
            pCharacter->pClubSet->apSkins[CLUBCLASS_FAIRWAY_WOOD];
        pCharacter->apSkins[1 + CLUBCLASS_PUTTER] = pCharacter->pClubSet->apSkins[CLUBCLASS_PUTTER];
        pCharacter->apSkins[1 + CLUBCLASS_IRON_3] = pCharacter->pClubSet->apSkins[CLUBCLASS_IRON_3];
        pCharacter->apSkins[1 + CLUBCLASS_IRON_7] = pCharacter->pClubSet->apSkins[CLUBCLASS_IRON_7];
        pCharacter->apSkins[1 + CLUBCLASS_WEDGE] = pCharacter->pClubSet->apSkins[CLUBCLASS_WEDGE];
        if ((pCharacter->nGolferId == CREATED_GOLFER_MODEL_MALE ||
             pCharacter->nGolferId == CREATED_GOLFER_MODEL_FEMALE)
            && pCharacter->nDynTex == 1) {
            pCharacter->nDynTex = 2;
        }
        CharacterTex_TakePoolEntries(pCharacter);
    }
}

void Character_RegisterGolferStreamClientFE(void) {
    Stream_RegisterLoadChunkCallback('CHR ', Character_GolferStreamCallbackFE);
}

void Character_UnregisterGolferStreamClient(void) {
    Stream_UnregisterLoadChunkCallback('CHR ');
}

// Draws the shadow of every skeletal object (CHARACTER_NO_PLAYER) in view: into the shadow texture, then
// from there onto the ground.
void SkeletalObject_RenderShadowsAll(void) {
    int i;

    for (i = 0; i < gNumCharacters; i++) {
        if (gCharacters[i]->nPlayer == CHARACTER_NO_PLAYER &&
            gCharacters[i]->nShadowClipResult != CLIP_OUT_OF_VIEW &&
            !(gCharacters[i]->uCharFlags & (CHARACTER_NOT_DRAWN | CHARACTER_HIDDEN))) {
            Shadow_DrawCharacterIntoTexture(gCharacters[i], SHADOW_MESH_OBJECTS, 0);
            Shadow_DrawOnGround(gCharacters[i], SHADOW_MESH_OBJECTS, 0);
        }
    }
}

// The skeletal object made from the 'SKLO' object with this id, or NULL.
TCharacter* SkeletalObject_FindObject(u32 iObjectID) {
    int i;
    for (i = 0; i < gNumCharacters; i++) {
        if (gCharacters[i]->nPlayer == CHARACTER_NO_PLAYER && gCharacters[i]->uId == iObjectID) {
            return gCharacters[i];
        }
    }
    return NULL;
}

void SkeletalObject_ClipTestAll(void) {
    int i;
    for (i = 0; i < gNumCharacters; i++) {
        if (gCharacters[i]->nPlayer == CHARACTER_NO_PLAYER) {
            Character_ClipTest(gCharacters[i], CHARACTER_NO_PLAYER);
        }
    }
}

static void SkeletalObject_StreamCallback(TStreamData* pObject) {
    TCharacter* pCharacter =
        Character_Add(Character_CreateFromMem(pObject->pData, 0, 0, pObject->uId, 0, NULL));
    pCharacter->nPlayer = CHARACTER_NO_PLAYER;
    pCharacter->uId = pObject->uId;
    Circular_MemFreeFunc(pObject);
}

void SkeletalObject_RegisterStreamClient(void) {
    Stream_RegisterLoadChunkCallback('SKLO', SkeletalObject_StreamCallback);
}

void SkeletalObject_UnregisterStreamClient(void) {
    Stream_UnregisterLoadChunkCallback('SKLO');
}

// Dresses player slot nSlot's golfer: the clubs, the shirt and the glove. A created golfer's clubs come from
// its skin choices, and its shirt is left as those have it; the others wear the slot's shirt ("shirt2"). A
// number of 0 is the plain "shirt" or "glove".
void Character_SetClubsAndClothes(TCharacter* pCharacter, int nSlot) {
    char szName[32];

    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        if (pCharacter->nGolferId == CREATED_GOLFER_MODEL_MALE
            || pCharacter->nGolferId == CREATED_GOLFER_MODEL_FEMALE) {
            Character_SetClubStatesForCharacter(pCharacter, nSlot, &FE_GetCurrentProfile()->choices);
        } else {
            Character_SetClubStatesForCharacter(pCharacter, nSlot, NULL);
        }
    } else if (Character_IsCrAPGolfer(nSlot)) {
        Character_SetClubStatesForCharacter(pCharacter, nSlot, pCharacter->pChoices);
    } else {
        Character_SetClubStatesForCharacter(pCharacter, nSlot, NULL);
    }
    if (!Character_IsCrAPGolfer(nSlot)) {
        sprintf(szName, "%s", "shirt");
        if (gSession.aCharacterStyles[nSlot].nShirt > 0) {
            sprintf(szName, "%s%d", szName, gSession.aCharacterStyles[nSlot].nShirt);
        }
        SkinPart_ChooseBodySetByName(pCharacter, "shirt", szName, NULL);
    }
    sprintf(szName, "%s", "glove");
    if (gSession.aCharacterStyles[nSlot].nGlove > 0) {
        sprintf(szName, "%s%d", szName, gSession.aCharacterStyles[nSlot].nGlove);
    }
    SkinPart_ChooseBodySetByName(pCharacter, "glove", szName, NULL);
}

// Asks for the golfer on the menus to be dressed again. nIndex is its place among the menus' golfers
// (CrAPGolfer.nIndex).
void Character_RequestClothesUpdateFE(int nIndex) {
    gSession.bClothesUpdateFE[nIndex] = 1;
}

// On the menus, every frame: if a golfer is to be dressed again, sends the golfer loader to the state that
// dresses the golfer shown and loads its new textures. A request waits until the golfer shown has loaded and
// no swap of textures is under way.
void Character_UpdateClothesFE(void) {
    int i;

    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        if (gSession.bClothesUpdateFE[i] && gpCrAPState->pShown != NULL && gpCrAPState->pShown->bLoaded &&
            FE_StreamGetCurrentState() != FESTREAM_SWAP_TEXTURES && FE_IsTextureSwapDone()) {
            gSession.bClothesUpdateFE[i] = 0;
            FE_StreamInterruptState();
            FE_StreamSetNextState(FESTREAM_SWAP_TEXTURES);
        }
    }
}

// Asks for the player's golfer to be dressed again, at the end of the frame.
static void Character_RequestClothesUpdateIG(int nPlayer) {
    gSession.bClothesUpdateIG[nPlayer] = 1;
}

// In a round, at the end of every frame: dresses again the golfers that are to be, now that nothing is being
// drawn, and sets their skins' materials up for the textures they have.
void Character_UpdateClothesIG(void) {
    int j;
    TCharacter* pCharacter;
    int i;

    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        if (gSession.bClothesUpdateIG[i]) {
            DL_vWaitForEndOfDrawing();
            pCharacter = gPlayers[i].pCharacterAnim;
            Character_SetClubsAndClothes(pCharacter, i);
            Character_CopySkinChoices1To0(pCharacter);
            for (j = 0; j < pCharacter->nSkins; j++) {
                SkinPart_SetupMaterials(pCharacter->apSkins[j], pCharacter->apDynTex[pCharacter->nCurDynTex]);
            }
            gSession.bClothesUpdateIG[i] = 0;
        }
    }
}

// Puts a golfer whose turn is over to sleep: it plays nothing, and neither it nor its shadow is drawn until
// Character_PrepareForRendering wakes it.
void Character_Sleep(TCharacter* pCharacter) {
    Character_ResetBlenders(pCharacter);
    pCharacter->uCharFlags &= ~(CHARACTER_RESET_POS | CHARACTER_INIT_IK | CHARACTER_SETUP_FOR_SHOT);
    pCharacter->uCharFlags |= CHARACTER_NOT_DRAWN;
}

// Stops everything the character plays: its body's and its face's blend trees become one empty blender
// each, and both animation players and states go back to none.
static void Character_ResetBlenders(TCharacter* pCharacter) {
    TSKABlendData* pNode;

    pNode = &pCharacter->blend;
    SKABlendData_Shutdown(&pNode, 0);
    SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, SKABLENDFORMAT_SKELETON, SKABlender_BlendLinear, 0);
    SKABlender_SetBlender(pNode, SKABlender_BlendLinear, 0.5f);
    pNode = &pCharacter->morphBlend;
    SKABlendData_Shutdown(&pNode, 0);
    SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, SKABLENDFORMAT_MORPHS, SKABlender_BlendLinear, 1);
    SKABlender_SetBlender(pNode, SKABlender_BlendLinear, 0.5f);
    CharacterState_SetTransition(&pCharacter->morphAnim, CHARMORPH_NONE, 0.0f);
    pCharacter->nMorphTargetState = CHARMORPH_NONE;
    pCharacter->nMorphCurState = CHARMORPH_NONE;
    CharacterState_SetTransition(&pCharacter->anim, CHARANIM_NONE, 0.0f);
    pCharacter->nTargetState = CHARANIM_NONE;
    pCharacter->nCurState = CHARANIM_NONE;
    pCharacter->uSKAFlags = 0;
    pCharacter->uMorphFlags = 0;
}

// Wakes the player's golfer for its turn: it is drawn again, and its skin and textures are loaded if they
// are not. In a single view a golfer other than the last one prepared is also dressed again.
void Character_PrepareForRendering(int whichPlayer) {
    gPlayers[whichPlayer].pCharacterAnim->uCharFlags &= ~CHARACTER_NOT_DRAWN;
    CharacterSkin_LoadOnlyPlayer(whichPlayer);
    CharacterTex_StartStreamingPlayers(whichPlayer);
    if (!gSession.nSplitScreen && gCharTexStreamedPlayer != whichPlayer) {
        Character_RequestClothesUpdateIG(whichPlayer);
        gCharTexStreamedPlayer = whichPlayer;
    }
}

// Where the center of a ball held in the golfer's fingers is: beside the index finger's middle bone.
void Character_GetBallOnFingerPosition(TCharacter* pCharacter, f32* pos) {
    f32 (*pMat)[4] = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_RI2);
    f32 xAxis[3];

    LLMath_CopyVec(pMat[3], pos);
    vec4flt_Copy3(pMat[0], xAxis);
    LLMath_Normalize3(xAxis, xAxis);
    if (Character_IsLeftHanded(pCharacter)) {
        LLMath_AddScale3(pos, xAxis, 0.05f, pos);
    } else {
        LLMath_AddScale3(pos, xAxis, -0.05f, pos);
    }
}

// Where the tee held in the golfer's fingers is, and its angles, which follow the wrist.
void Character_GetTeeInHandPositionAndRot(TCharacter* pCharacter, f32* pos, f32* rot) {
    f32 (*pMat)[4];
    f32 xAxis[3];

    if (pCharacter != NULL && pCharacter->pSkeleton != NULL) {
        pMat = Character_GetBoneMatrixSwapIfLefty(pCharacter, SKEL_BONE_RI2);
        LLMath_CopyVec(pMat[3], pos);
        vec4flt_Copy3(pMat[0], xAxis);
        LLMath_Normalize3(xAxis, xAxis);
        if (Character_IsLeftHanded(pCharacter)) {
            LLMath_AddScale3(pos, xAxis, -0.000625f, pos);
        } else {
            LLMath_AddScale3(pos, xAxis, 0.000625f, pos);
        }
        Quat_ExtractEulerAngles(
            pCharacter->pSkeleton->pPoses[SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton,
                                                                    SKEL_BONE_RWRST)].qRot,
            &rot[0], &rot[1], &rot[2]);
        rot[1] += 30.0f / 180.0f * PI;
    }
}

// Where the golfer will stand when its clip ends, or where it stands now without one.
void Character_GetEndOfAnimationPosition(TCharacter* pCharacter, f32* pos) {
    Vec4 vEndOffset;
    f32 (*pMat)[4];

    if (pCharacter->pCurClip != NULL) {
        SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_ROOT);  // the answer is not used
        pMat = Character_GetBoneMatrix(pCharacter, SKEL_BONE_ORIGIN);
        vec4flt_Copy3(pCharacter->pCurClip->vEndOffset, &vEndOffset.x);
        vEndOffset.w = 1.0f;
        LLMath_mat44fltMultiply(pMat, &vEndOffset, (Vec4*)pos);
    } else {
        Character_GetBonePos(pCharacter, SKEL_BONE_ORIGIN, pos);
    }
}

// Forgets the frames the character has decoded from its clips, so that its next pose decodes them again.
// Only the animation stream, which is off, calls it: its buffers hold one clip after another.
void Character_ClearKeyFrameBuffers(TCharacter* pCharacter) {
    int i;

    for (i = 0; i < CHARACTER_NUM_EXPANDED_FRAMES; i++) {
        pCharacter->aExpandedFrames[i].nFrame = -1;
        pCharacter->aExpandedFrames[i].pClip = NULL;
        pCharacter->aExpandedFrames[i].pFixedRots = NULL;
        pCharacter->aExpandedFrames[i].p8BitRots = NULL;
        pCharacter->aExpandedFrames[i].p16BitRots = NULL;
    }
}

// Whether the golfer's clip moves the ball too: the model has a bone for the ball, and the clip has a track
// for that bone.
u8 Character_IsHoldingBall(TCharacter* pCharacter) {
    if (pCharacter->pCurClip != NULL &&
        SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_GBALL1) != SKEL_NO_BONE &&
        pCharacter->pCurClip->nTracks > SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_GBALL1)) {
        return 1;
    }
    return 0;
}

// Gives the character a created golfer's look: what it wears, the shape of its body and face, and the hand
// it plays with. On the menus only two of the screens set the hand.
void Character_ApplyCrAPSettings(TCharacter* pCharacter, SkinChoices* pChoices) {
    SkinPart_ApplyBodyChoices(pCharacter, pChoices);
    CharSlider_UpdateCharacterBasedOnSliderValues(pCharacter->pSliderDefs, pCharacter->pSkeleton,
                                                  pCharacter->pSkin, CRAP_NUM_SLIDERS, pChoices->aSliders,
                                                  &pCharacter->morphBlend);
    if (gSession.nGameType != GAMESTATE_FE_RUN || gpCrAPState->nScreenKind == CRAP_SCREEN_DIMMABLE
        || gpCrAPState->nScreenKind == CRAP_SCREEN_NO_RELOAD) {
        if (pChoices->bLeftHanded == 0) {
            Character_SetLeftHanded(pCharacter, 0);
        } else {
            Character_SetLeftHanded(pCharacter, 1);
        }
    }
    Character_SetSkeleton(pCharacter, pCharacter->pSkeleton);
}

// Turns the texture descriptions of a character's file, which are little-endian, to the GameCube's byte
// order, once. A GX_TF_I4 texture with the name of the one before it is paired if that one is.
static void Character_SwapTexEntries(u8* pData, int nBytes) {
    SwapField aMipFields[5] = { { 4, 4 }, { 2, 2 }, { 2, 2 }, { 2, 2 }, { 2, 2 } };
    SwapField aTextureFields[14] = { { 2, 2 }, { 2, 2 }, { 2, 2 }, { 2, 2 }, { 1, 1 }, { 1, 1 }, { 1, 1 },
                                     { 1, 1 }, { 1, 1 }, { 1, 1 }, { 1, 1 }, { 1, 1 }, { 1, 1 }, { 7, 7 } };
    char szName[64];
    void* pSrc;
    void* pDst;
    TX_STextureGroupTexture* pTexture;
    int nTextures;
    int i;
    int j;

    if (!(((TX_STextureGroupTexture*)pData)->uFlags & TX_TEXTURE_SWAPPED)) {
        pTexture = (TX_STextureGroupTexture*)pData;
        nTextures = nBytes / (int)sizeof(TX_STextureGroupTexture);
        for (i = 0; i < nTextures; i++) {
            pDst = pTexture;
            pSrc = pTexture;
            pData = (u8*)pTexture->aMips;
            for (j = 0; j < TX_TEXTURE_MAX_MIPS; j++) {
                pDst = pData;
                pSrc = pData;
                ByteSwap_Records(&pSrc, &pDst, aMipFields, sizeof(aMipFields) / sizeof(aMipFields[0]), 1);
                pData += sizeof(TX_STextureGroupMipmap);
            }
            pDst = pData;
            pSrc = pData;
            ByteSwap_Records(&pSrc, &pDst, aTextureFields, sizeof(aTextureFields) / sizeof(aTextureFields[0]),
                             1);
            if (pTexture->nFormat == GX_TF_I4) {
                SKA_UnpackName(&pTexture->uName, szName);  // the answer is not used
                if (i != 0 && pTexture->uName == pTexture[-1].uName
                    && (pTexture[-1].uFlags & TX_TEXTURE_PAIRED)) {
                    pTexture->uFlags |= TX_TEXTURE_PAIRED;
                }
            }
            pTexture->uFlags |= TX_TEXTURE_SWAPPED;
            pTexture++;
        }
    }
}

// Turns the file's palettes to the GameCube's byte order. Nothing marks them as done, so a second call turns
// them back.
static void Character_SwapTexPalettes(u8* pData, int nBytes) {
    SwapField aPaletteFields[5] = { { 4, 4 }, { 2, 2 }, { 2, 2 }, { 2, 2 }, { 2, 2 } };
    void* pSrc;
    void* pDst;
    int i;

    for (i = 0; i < nBytes / (int)sizeof(TX_STextureGroupCLUT); i++) {
        pDst = pData;
        pSrc = pData;
        ByteSwap_Records(&pSrc, &pDst, aPaletteFields, sizeof(aPaletteFields) / sizeof(aPaletteFields[0]), 1);
        pData += sizeof(TX_STextureGroupCLUT);
    }
}

// Dresses the golfer's six clubs: from pChoices, a created golfer's, or else as its record in gGolferTable
// has them (golfer 7's for the created man in the demo set-up). Then the clubs are turned for a left-hander.
// On the menus it may be told to leave the clubs alone once (FE_SetClubStatesAllowed). nSlot is not read.
static void Character_SetClubStatesForCharacter(TCharacter* pCharacter, int nSlot, SkinChoices* pChoices) {
    int nGolfer;
    u64 uName;
    u64 uVariant;

    if (pCharacter == NULL || pCharacter->pClubSet == NULL) return;
    if (gSession.nGameType == GAMESTATE_FE_RUN && !FE_GetClubStatesAllowed()) {
        FE_SetClubStatesAllowed(1);
        return;
    }
    if (pChoices == NULL) {
        nGolfer = GolferStats_GetStatIndexFromModelID(pCharacter->nGolferId);
        if ((gSession.uFlags & SESSION_DEMO_SETUP) && pCharacter->nGolferId == CREATED_GOLFER_MODEL_MALE) {
            nGolfer = 7;
        }
        if (nGolfer >= 0) {
            SKA_PackName(&uName, gClubPartNames[CLUBCLASS_DRIVER]);
            SkinPart_ChooseClubPartVariant(pCharacter, CLUBCLASS_DRIVER, uName,
                                           gGolferTable[nGolfer].aClubs[CLUBCLASS_DRIVER].uPart);
            SKA_PackName(&uName, gClubHeadSetNames[CLUBCLASS_DRIVER]);
            SKA_PackName(&uVariant, gClubHeadVariantNames[CLUBCLASS_DRIVER]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_DRIVER, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_DRIVER].uModel);
            SKA_PackName(&uName, gClubShaftSetNames[CLUBCLASS_DRIVER]);
            SKA_PackName(&uVariant, gClubShaftVariantNames[CLUBCLASS_DRIVER]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_DRIVER, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_DRIVER].uShaft);
            SKA_PackName(&uName, gClubGripSetNames[CLUBCLASS_DRIVER]);
            SKA_PackName(&uVariant, gClubGripVariantNames[CLUBCLASS_DRIVER]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_DRIVER, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_DRIVER].uGrip);

            SKA_PackName(&uName, gClubPartNames[CLUBCLASS_FAIRWAY_WOOD]);
            SkinPart_ChooseClubPartVariant(pCharacter, CLUBCLASS_FAIRWAY_WOOD, uName,
                                           gGolferTable[nGolfer].aClubs[CLUBCLASS_FAIRWAY_WOOD].uPart);
            SKA_PackName(&uName, gClubHeadSetNames[CLUBCLASS_FAIRWAY_WOOD]);
            SKA_PackName(&uVariant, gClubHeadVariantNames[CLUBCLASS_FAIRWAY_WOOD]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_FAIRWAY_WOOD, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_FAIRWAY_WOOD].uModel);
            SKA_PackName(&uName, gClubShaftSetNames[CLUBCLASS_FAIRWAY_WOOD]);
            SKA_PackName(&uVariant, gClubShaftVariantNames[CLUBCLASS_FAIRWAY_WOOD]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_FAIRWAY_WOOD, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_FAIRWAY_WOOD].uShaft);
            SKA_PackName(&uName, gClubGripSetNames[CLUBCLASS_FAIRWAY_WOOD]);
            SKA_PackName(&uVariant, gClubGripVariantNames[CLUBCLASS_FAIRWAY_WOOD]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_FAIRWAY_WOOD, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_FAIRWAY_WOOD].uGrip);

            SKA_PackName(&uName, gClubPartNames[CLUBCLASS_IRON_3]);
            SkinPart_ChooseClubPartVariant(pCharacter, CLUBCLASS_IRON_3, uName,
                                           gGolferTable[nGolfer].aIronPart[0]);
            SKA_PackName(&uName, gClubHeadSetNames[CLUBCLASS_IRON_3]);
            SKA_PackName(&uVariant, gClubHeadVariantNames[CLUBCLASS_IRON_3]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_IRON_3, uName, uVariant,
                                   gGolferTable[nGolfer].uIronModel);
            SKA_PackName(&uName, gClubShaftSetNames[CLUBCLASS_IRON_3]);
            SKA_PackName(&uVariant, gClubShaftVariantNames[CLUBCLASS_IRON_3]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_IRON_3, uName, uVariant,
                                   gGolferTable[nGolfer].uIronShaft);
            SKA_PackName(&uName, gClubGripSetNames[CLUBCLASS_IRON_3]);
            SKA_PackName(&uVariant, gClubGripVariantNames[CLUBCLASS_IRON_3]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_IRON_3, uName, uVariant,
                                   gGolferTable[nGolfer].uIronGrip);

            SKA_PackName(&uName, gClubPartNames[CLUBCLASS_IRON_7]);
            SkinPart_ChooseClubPartVariant(pCharacter, CLUBCLASS_IRON_7, uName,
                                           gGolferTable[nGolfer].aIronPart[1]);
            SKA_PackName(&uName, gClubHeadSetNames[CLUBCLASS_IRON_7]);
            SKA_PackName(&uVariant, gClubHeadVariantNames[CLUBCLASS_IRON_7]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_IRON_7, uName, uVariant,
                                   gGolferTable[nGolfer].uIronModel);
            SKA_PackName(&uName, gClubShaftSetNames[CLUBCLASS_IRON_7]);
            SKA_PackName(&uVariant, gClubShaftVariantNames[CLUBCLASS_IRON_7]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_IRON_7, uName, uVariant,
                                   gGolferTable[nGolfer].uIronShaft);
            SKA_PackName(&uName, gClubGripSetNames[CLUBCLASS_IRON_7]);
            SKA_PackName(&uVariant, gClubGripVariantNames[CLUBCLASS_IRON_7]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_IRON_7, uName, uVariant,
                                   gGolferTable[nGolfer].uIronGrip);

            SKA_PackName(&uName, gClubPartNames[CLUBCLASS_WEDGE]);
            SkinPart_ChooseClubPartVariant(pCharacter, CLUBCLASS_WEDGE, uName,
                                           gGolferTable[nGolfer].wedges.uPart);
            SKA_PackName(&uName, gClubHeadSetNames[CLUBCLASS_WEDGE]);
            SKA_PackName(&uVariant, gClubHeadVariantNames[CLUBCLASS_WEDGE]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_WEDGE, uName, uVariant,
                                   gGolferTable[nGolfer].wedges.uModel);
            SKA_PackName(&uName, gClubShaftSetNames[CLUBCLASS_WEDGE]);
            SKA_PackName(&uVariant, gClubShaftVariantNames[CLUBCLASS_WEDGE]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_WEDGE, uName, uVariant,
                                   gGolferTable[nGolfer].wedges.uShaft);
            SKA_PackName(&uName, gClubGripSetNames[CLUBCLASS_WEDGE]);
            SKA_PackName(&uVariant, gClubGripVariantNames[CLUBCLASS_WEDGE]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_WEDGE, uName, uVariant,
                                   gGolferTable[nGolfer].wedges.uGrip);

            SKA_PackName(&uName, gClubPartNames[CLUBCLASS_PUTTER]);
            SkinPart_ChooseClubPartVariant(pCharacter, CLUBCLASS_PUTTER, uName,
                                           gGolferTable[nGolfer].aClubs[CLUBCLASS_PUTTER].uPart);
            SKA_PackName(&uName, gClubHeadSetNames[CLUBCLASS_PUTTER]);
            SKA_PackName(&uVariant, gClubHeadVariantNames[CLUBCLASS_PUTTER]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_PUTTER, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_PUTTER].uModel);
            SKA_PackName(&uName, gClubShaftSetNames[CLUBCLASS_PUTTER]);
            SKA_PackName(&uVariant, gClubShaftVariantNames[CLUBCLASS_PUTTER]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_PUTTER, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_PUTTER].uShaft);
            SKA_PackName(&uName, gClubGripSetNames[CLUBCLASS_PUTTER]);
            SKA_PackName(&uVariant, gClubGripVariantNames[CLUBCLASS_PUTTER]);
            SkinPart_ChooseClubSet(pCharacter, CLUBCLASS_PUTTER, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_PUTTER].uGrip);
        }
    } else {
        SkinPart_ApplyClubChoices(pCharacter, pChoices);
    }
    SkinPart_SetClubsLeftHanded(pCharacter, Character_IsLeftHanded(pCharacter));
}

// In a round, every frame: a player who holds Start, X and Y together gets their golfer's animation back to
// its normal speed.
void Character_ResetTimeScalesOnCombo(void) {
    int i;

    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (SpeedGolf_IsStartXYHeld(i)) {
            SKATime_SetTimeScale(&gPlayers[i].pCharacterAnim->anim, 1.0f);
        }
    }
}

void Quat_Copy(f32* src, f32* dest) {
    dest[3] = src[3];
    dest[0] = src[0];
    dest[1] = src[1];
    dest[2] = src[2];
}

// Copies a point (x, y, z) to a 4-vector, with w = 1 so that a matrix moves it.
void Vec4_CopyPoint(f32* src, f32* dest) {
    dest[0] = src[0];
    dest[1] = src[1];
    dest[2] = src[2];
    dest[3] = 1.0f;
}

// Sets every bit.
void BitArray_FillArray(u32* bitArray, u32 numBits) {
    u32 i;

    for (i = 0; i < (numBits + 31) >> 5; i++) {
        bitArray[i] = 0xFFFFFFFF;
    }
}

// Clears every bit.
void BitArray_ClearArray(u32* bitArray, u32 numBits) {
    u32 i;

    for (i = 0; i < (numBits + 31) >> 5; i++) {
        bitArray[i] = 0;
    }
}

u8 BitArray_TestBit(u32* bitArray, u32 bit) {
    return (bitArray[bit >> 5] & (1 << (bit & 31))) != 0;
}

// Whether any bit is set in both arrays.
u8 BitArray_Intersects(u32* sourceArray1, u32* sourceArray2, u32 numBits) {
    u32 i;

    for (i = 0; i < (numBits + 31) >> 5; i++) {
        if (sourceArray1[i] & sourceArray2[i]) {
            return 1;
        }
    }
    return 0;
}

void BitArray_SetBit(u32* bitArray, u32 bit) {
    bitArray[bit >> 5] |= 1 << (bit & 31);
}

// Keeps in destArray the bits that are set in both source arrays.
void BitArray_MergeArrayWithAnd(u32* sourceArray1, u32* sourceArray2, u32* destArray, u32 numBits) {
    u32 i;

    for (i = 0; i < (numBits + 31) >> 5; i++) {
        destArray[i] = sourceArray1[i] & sourceArray2[i];
    }
}

void BitArray_ClearBit(u32* bitArray, u32 bit) {
    bitArray[bit >> 5] &= ~(1 << (bit & 31));
}

void Character_GetBonePos(TCharacter* pCharacter, ReferencedBoneID boneID, f32* pos) {
    Character_GetBonePos_FromIndex(pCharacter, SKEL_GetBoneIDIndex(pCharacter->pSkeleton, boneID), pos);
}

// The position of one of the model's bones. Anything but a golfer gives its bone 1 whichever is asked for.
static void Character_GetBonePos_FromIndex(TCharacter* pCharacter, int boneIndex, f32* pos) {
    if (pCharacter != NULL) {
        if (!Character_IsHuman(pCharacter)) {
            boneIndex = 1;
        }
        LLMath_CopyVec(pCharacter->pSkeleton->pMatrices[boneIndex][3], pos);
    }
}

// Whether the character is a golfer, by the library its clips come from, and not the flag or another object.
u8 Character_IsHuman(TCharacter* pCharacter) {
    if (pCharacter->nSlot >= 0 && pCharacter->nSlot < ANIM_SLOT_OTHER) {
        return 1;
    }
    return 0;
}

// The matrix of a bone, or for a left-hander of the same bone on the body's other side.
static f32 (*Character_GetBoneMatrixSwapIfLefty(TCharacter* pCharacter, ReferencedBoneID boneID))[4] {
    return Character_GetBoneMatrix_FromIndex(pCharacter,
                                             SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, boneID));
}

// The matrix of one of the model's bones. Anything but a golfer gives its bone 1 whichever is asked for.
static f32 (*Character_GetBoneMatrix_FromIndex(TCharacter* pCharacter, int boneIndex))[4] {
    if (pCharacter == NULL) {
        return NULL;
    }
    if (!Character_IsHuman(pCharacter)) {
        boneIndex = 1;
    }
    return pCharacter->pSkeleton->pMatrices[boneIndex];
}

f32 (*Character_GetBoneMatrix(TCharacter* pCharacter, ReferencedBoneID boneID))[4] {
    return Character_GetBoneMatrix_FromIndex(pCharacter, SKEL_GetBoneIDIndex(pCharacter->pSkeleton, boneID));
}

// How far along the camera's view the character is drawn: farther when zoomed in, half as far in split
// screen.
static f32 Character_ComputeMaxVisableDistance(TCharacter* pCharacter, int bSplitScreen) {
    if (bSplitScreen) {
        return pCharacter->fMaxVisibleDist *
               (0.5f / CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera()));
    }
    return pCharacter->fMaxVisibleDist *
           (1.0f / CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera()));
}

// The position of a bone, or for a left-hander of the same bone on the body's other side.
static void Character_GetBonePosSwapIfLefty(TCharacter* pCharacter, ReferencedBoneID boneID, f32* pos) {
    Character_GetBonePos_FromIndex(pCharacter, SKEL_GetBoneIDSwapIfLefty(pCharacter->pSkeleton, boneID), pos);
}

u8 Character_IsLeftHanded(TCharacter* pCharacter) {
    return pCharacter->pSkeleton->bLeftHanded;
}

// How far along the camera's view the character's shadow is drawn, scaled as the character's distance is.
static f32 Character_ComputeMaxVisableShadowDistance(TCharacter* pCharacter, int bSplitScreen) {
    if (bSplitScreen) {
        return pCharacter->fMaxShadowDist *
               (0.5f / CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera()));
    }
    return pCharacter->fMaxShadowDist *
           (1.0f / CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera()));
}

static f32 (*Character_GetRootMatrix(TCharacter* pCharacter))[4] {
    return Character_GetBoneMatrix(pCharacter, SKEL_BONE_ROOT);
}

// Where its shadow is in the camera's view, a CLIP_* value (Character_ClipTest).
int Character_GetShadowClipResult(TCharacter* pCharacter) {
    return pCharacter->nShadowClipResult;
}

// Where it is in the camera's view, a CLIP_* value (Character_ClipTest).
int Character_GetClipResult(TCharacter* pCharacter) {
    return pCharacter->nClipResult;
}

// Makes the golfer left- or right-handed. The caller sets its skeleton up again after it
// (Character_SetSkeleton).
void Character_SetLeftHanded(TCharacter* pCharacter, u8 bLeftHanded) {
    pCharacter->pSkeleton->bLeftHanded = bLeftHanded;
}

static f32 LLMath_DotProduct(f32* A, f32* B) {
    return A[0] * B[0] + A[1] * B[1] + A[2] * B[2] + A[3] * B[3];
}

// A bone's place in the model, or SKEL_NO_BONE if the model lacks it.
int SKEL_GetBoneIDIndex(TSkeleton* pSkeleton, ReferencedBoneID refID) {
    return pSkeleton->aBoneIndex[refID];
}

// The same, but for a left-hander the same bone on the body's other side.
int SKEL_GetBoneIDSwapIfLefty(TSkeleton* pSkeleton, ReferencedBoneID refID) {
    if (pSkeleton->bLeftHanded) {
        return pSkeleton->aSwapIndex[pSkeleton->aBoneIndex[refID]];
    }
    return pSkeleton->aBoneIndex[refID];
}

// Takes src2 from src1 (x, y, z).
static asm void LLMath_Subtract3(register f32* src1, register f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}

// Scales A by Amul (x, y, z).
asm void LLMath_Scale3(register f32 Amul, register f32* A, register f32* dest) {
    nofralloc
    fmr      f2, Amul
    psq_l    f0, 0(A), 0, 0
    psq_l    f1, 8(A), 1, 0
    ps_muls0 f0, f0, f2
    ps_muls0 f1, f1, f2
    psq_st   f0, 0(dest), 0, 0
    psq_st   f1, 8(dest), 1, 0
    blr
}

// Adds two vectors (x, y, z).
static asm void LLMath_Add3(register f32* src1, register f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}

// The cross product of A and B; the result's w is set to 0.
asm void LLMath_CrossProduct3W0(register f32* A, register f32* B, register f32* dest) {
    nofralloc
    psq_l      f0, 0(A), 0, 0
    psq_l      f1, 4(A), 0, 0
    psq_l      f3, 0(B), 0, 0
    psq_l      f5, 4(B), 0, 0
    ps_merge10 f2, f1, f0
    ps_merge10 f4, f3, f3
    ps_merge10 f3, f5, f3
    ps_mul     f4, f0, f4
    ps_mul     f0, f2, f5
    ps_merge11 f2, f4, f4
    ps_msub    f0, f1, f3, f0
    ps_sub     f4, f4, f2
    psq_st     f0, 0(dest), 0, 0
    psq_st     f4, 8(dest), 0, 0
    blr
}

// Takes src2 from src1 (all four floats).
static asm void LLMath_Subtract(register f32* src1, register f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 0, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 0, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 0, 0
    blr
}

// Adds two vectors (all four floats).
static asm void LLMath_Add(register f32* src1, register f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 0, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 0, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 0, 0
    blr
}

// How wide the lens sees next to one of 60 degrees: 1 for that one, less when zoomed in.
f32 CA_fGetCameraFieldOfViewRatio(CA_SCamera* spCamera_p) {
    return spCamera_p->fFovScale;
}

CA_SCamera* RC_spGetCurrentRenderCtxCamera(void) {
    return RC_spGetRenderCtxCamera(*gppCurrentRenderCtx);
}

// When in the clip a tag comes, or 0 if the clip lacks it.
f32 SKA_GetTagTime(TSkeletonAnimation* pSKA, u64 tag) {
    int i;

    for (i = 0; i < pSKA->nTags; i++) {
        if (pSKA->pTags[i].uId == tag) {
            return pSKA->pTags[i].fTime;
        }
    }
    return 0.0f;
}

// 1 is normal speed.
void SKATime_SetTimeScale(TSKATime* pTime, f32 scale) {
    pTime->fTimeScale = scale;
}

// Copies nCount records from *ppSrc to *ppDst, reversing the bytes of each of their values, and moves both
// past them. pFormat has the nFields fields of a record.
void ByteSwap_Records(void** ppSrc, void** ppDst, SwapField* pFormat, int nFields, int nCount) {
    SwapField* pField;
    int i;

    if (nCount > 0) {
        do {
            pField = pFormat;
            for (i = 0; i < nFields; i++) {
                BYTESWAP_SWAPDATA((u8**)ppSrc, *ppDst, pField->nBytes, pField->nSize);
                *ppDst = (u8*)*ppDst + pField->nBytes;
                pField++;
            }
        } while (--nCount > 0);
    }
}

// Turns a little-endian morph library to the GameCube's byte order, in place, and sets the pointers inside
// it (MtaLib_Link, in mtalib.c, sets those of one that is already in that order). *pnSize gets its size.
MtaLib* MtaLib_SwapAndLink(MtaLib* pData, s32* pnSize) {
    MtaLib* pLib;
    SwapField aLibFields[10] = {
        { 16, 1 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 2, 2 }, { 6, 1 },
        { 4, 4 },
    };
    SwapField aRecordFields[5] = {
        { 16, 1 }, { 16, 1 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
    };
    SwapField aEntryFields[11] = {
        { 16, 1 }, { 16, 1 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
        { 4, 4 }, { 8, 4 },
    };
    void* pSrc;
    void* pDst;
    s32 nOffset;
    MtaRecord* pRecords;
    int i;
    MtaRecord* pRecord;
    int j;
    MtaEntry* pEntry;
    int nPad;
    MtaRecord* pLinkedRecord;

    pSrc = pDst = pData;
    ByteSwap_Records(&pSrc, &pDst, aLibFields, sizeof(aLibFields) / sizeof(aLibFields[0]), 1);
    pRecords = (MtaRecord*)(pData + 1);
    pSrc = pDst = pRecords;
    ByteSwap_Records(&pSrc, &pDst, aRecordFields, sizeof(aRecordFields) / sizeof(aRecordFields[0]),
                     pData->nRecords);
    pData->pRecords = pRecords;
    nOffset = sizeof(MtaLib) + pData->nRecords * sizeof(MtaRecord);
    // fake match: pLib is set in the loop's condition, to the same value every time
    for (i = 0; i < (pLib = (MtaLib*)(void*)pData)->nRecords; i++) {
        pRecord = &pLib->pRecords[i];
        pSrc = pDst = (u8*)pLib + nOffset;
        ByteSwap_Records(&pSrc, &pDst, aEntryFields, sizeof(aEntryFields) / sizeof(aEntryFields[0]),
                         pRecord->nEntries);
        pRecord->pEntries = (MtaEntry*)((u8*)pLib + nOffset);
        nOffset += pRecord->nEntries * sizeof(MtaEntry);
    }
    for (i = 0; i < pLib->nRecords; i++) {
        pLinkedRecord = &pLib->pRecords[i];
        for (j = 0; j < pLinkedRecord->nEntries; j++) {
            pEntry = &pLinkedRecord->pEntries[j];
            pEntry->pData = (u8*)pLib + nOffset;
            nOffset += pEntry->nBytes;
            nPad = nOffset % 4;
            if (nPad != 0) {
                nOffset += 4 - nPad;
            }
        }
    }
    if (pnSize != NULL) {
        *pnSize = nOffset;
    }
    return pLib;
}
