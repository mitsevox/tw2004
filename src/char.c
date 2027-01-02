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
    {gIKRightArmLinks, 10, 20, 0.01f},
    {gIKLeftArmLinks, 5, 20, 0.01f},
};
TIKChainParams gIKChainParamsSplit[2] = {
    {gIKRightArmLinksSplit, 7, 10, 0.01f},
    {gIKLeftArmLinks, 5, 20, 0.01f},
};
// Per club class, the names Character_SetClubStatesForCharacter dresses the clubs by: the part, then
// the head, shaft and grip sets, each with its variant.
char gClubPartNames[CLUBCLASS_NUM][13] = {"Drivers", "Fairwaywoods", "Putters", "3Irons", "7Irons", "Wedges"};
char gClubShaftSetNames[CLUBCLASS_NUM][13] = {"fwd_shaft", "fwd_shaft", "pwi_shaft", "pwi_shaft", "pwi_shaft",
                                  "pwi_shaft"};
char gClubShaftVariantNames[CLUBCLASS_NUM][13] = {
    "Defaults", "Defaults", "Defaults", "Defaults", "Defaults", "Defaults"
};
char gClubHeadSetNames[CLUBCLASS_NUM][13] = {
    "EA_Driver", "EA_Fairway", "EA_Putter", "EA_3Iron", "EA_7Iron", "EA_Wedge"
};
char gClubHeadVariantNames[CLUBCLASS_NUM][13] = {
    "Defaults", "Defaults", "Defaults", "Defaults", "Defaults", "Defaults"
};
char gClubGripSetNames[CLUBCLASS_NUM][13] = {
    "fwd_grip", "fwd_grip", "pwi_grip", "pwi_grip", "pwi_grip", "pwi_grip"
};
char gClubGripVariantNames[CLUBCLASS_NUM][13] = {
    "Defaults", "Defaults", "Defaults", "Defaults", "Defaults", "Defaults"
};

#include "../src/char_tex_manager.c"

static void Character_SetClubStatesForCharacter(TCharacter* pChar, int nSlot, SkinChoices* pChoices);
static f32 LLMath_DotProduct(f32* pA, f32* pB);
static void  CharacterTex_Init(void);
static void  CharacterTex_Close(void);
static void  CharacterTex_ReleasePoolEntries(TCharacter* pChar);
static void  CharacterTex_PreHoleInit(void);
static void  CharacterTex_StartStreamingPlayers(int nPlayer);
static void  Character_LoadSacFromStream(TStreamData* pObject);
static void  Character_RegisterSacStreamClient(void);
static void  Character_UnregisterSacStreamClient(void);
static TCharacter* Character_CreateFromMem(u8* pData, int nUnused, int nSet, int nId, u8 bLook,
                                           SkinChoices* pChoices);
static CharSkinSet* Character_CreateClubSkinSet(u8* pData);
static TCharacter* Character_Create(void);
static void  Character_SetSkin(TCharacter* pCharacter, Skin* pSkin);
static void  Character_SetPreferedPos(TCharacter* pCharacter);
static void  Character_FreeClubSkinSets(CharSkinSet* pSet);
f32 (*Character_GetRootMatrix(TCharacter* pChar))[4];                       // bone 1's matrix
static TCharacter* Character_Add(TCharacter* pChar);
static void  Character_UpdateTestPoints(TCharacter* pCharacter);
static f32   Character_GetTerrainHeightAndNormal(TCharacter* pCharacter, f32* testPoint, f32** pNormal);
static void  Character_ClubStreamCallbackIG(TStreamData* pObject);
static void  Character_ClubStreamCallbackFE(TStreamData* pObject);
static void  Character_GolferStreamCallbackIG(TStreamData* pObject);
static void  Character_GolferStreamCallbackFE(TStreamData* pObject);
static void  SkeletalObject_StreamCallback(TStreamData* pObject);
static void  Character_ResetBlenders(TCharacter* pChar);
static void  Character_GetBonePos_FromIndex(TCharacter* pChar, int nBone, f32* pPos);
static f32   Character_ComputeMaxVisableDistance(TCharacter* pChar, int bSplitScreen);
static f32   Character_ComputeMaxVisableShadowDistance(TCharacter* pChar, int bSplitScreen);
static void  Character_KeepClubOutOfGround(TCharacter* pCharacter);
static void  Character_IKLegsToGround(TCharacter* pCharacter, u8 bRightLeg, u8 bLeftLeg);
static void  Character_IKLegToGround(TCharacter* pCharacter, TGD_TerrainInfo* pTID, int nLeg, int nHip,
                                     int nKnee, int nAnkle, int nToe, int nAnklePoint, int nToePoint);
static void  Character_CalculateClipPoints(TCharacter* pChar);
static void  Character_SetupForShot(TCharacter* pChar);
static void  LLMath_Subtract(f32* pA, f32* pB, f32* pOut);
static void  Character_BeginLoadTexturesCallbackIG(void* pArg);
static void  Character_RequestClothesUpdateIG(int n);
static void  Character_GetBonePosSwapIfLefty(TCharacter* pChar, int nBone, f32* pPos);
static void  LLMath_Add3(f32* pA, f32* pB, f32* pOut);
static void  LLMath_Subtract3(f32* pA, f32* pB, f32* pOut);
static void  Character_SwapTexEntries(u8* pData, int nBytes);
static void  Character_SwapTexPalettes(u8* pData, int nBytes);
static void  LLMath_Add(f32* pA, f32* pB, f32* pOut);
f32 (*Character_GetBoneMatrixSwapIfLefty(TCharacter* pChar, int nBone))[4];
f32 (*Character_GetBoneMatrix_FromIndex(TCharacter* pChar, int nBone))[4];
static void  CharSkinRef_Init(Skin* pSkin, CharSkinRef* pRef, s32 n);
static void  CharSkinRef_Free(void* p);
static void  Character_SelectShotType(TCharacter* pChar, int nShotType);

s32 gCharTexStreamedPlayer;     // the player Character_PrepareForRendering dressed last; -1 none
s32 gNumCharacters;             // how many characters gCharacters holds

TIKInit gIKInit = { gIKChainParams, 2 };             // a golfer's IK chains
TIKInit gIKInitSplit = { gIKChainParamsSplit, 2 };   // the same in split screen
s32 gMaxBlendClips = 3;         // the most clips a blend node mixes (6, 4 in split screen, in game)
CharSkinSet* gClubSkinSets[2] = { NULL, NULL };  // the clubs: one set, or one per view in split screen

u64 gClubBoneIds[CLUBCLASS_NUM];   // the club bones' packed names ("IGdriver", -, "IGputter", ...)
TCharacter* gCharacters[5];      // every character made (Character_Add)
CharPool gCharDynTexPool;       // the characters' dynamic textures (CharacterTex_TakePoolEntries)
f32 gCharSupportingNormal[4];   // } the ground normals below and above a foot's test point
f32 gCharCoveringNormal[4];     // } (Character_GetTerrainHeightAndNormal)

// fake match: never called; a function the linker stripped put these constants first.
static void char_StrippedFn(void) {
    sinf(1073741824.0f);
    sinf(0.0f);
    sinf(-60000.0f);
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
            if (!(alt < -60000.0f)) {
                pCharacter->aGroundHeights[i + pCharacter->nFootPointStart] = alt;
            }
            if (updateNormals) {
                if (alt < -60000.0f) {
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
            if (!(coveringHeight < -60000.0f)) {
                if (supportingHeight < -60000.0f ||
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
            } else if (supportingHeight < -60000.0f) {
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
            if (!(fHeight < -60000.0f)) {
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
        if (maxDepth < -60000.0f) {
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
    if (coveringHeight < -60000.0f || coveringHeight > 1.0f + pPos[1]) {
        h = supportingHeight;
        if (h < -60000.0f) {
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

// Bends leg nLeg (0 right, 1 left; its bones and its two test points) when its foot is in the ground: the
// knee and the hip are turned to bring the ankle up to the ground, then the ankle is tilted with the ground's
// slope, the whole way once a point is 0.165 inches under. Nothing when both points are clear of the ground,
// or when the ankle is a foot under it.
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
    pCharacter->fNearFade = 1.0f;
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
    pCharacter->pMorphLib = NULL;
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
// player on screen (gCharTexStreamedPlayer) is then dressed again.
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

// Fills the characters' dynamic texture pool: two entries (the game-type test gives two either
// way), each a dynamic texture (LLDynTex.c) for 0x46 textures with a 0x87000-byte pixel buffer, all
// free. Called when a round or the front end starts.
static void CharacterTex_Init(void) {
    int i;

    if (gSession.nGameType == GAMESTATE_FE_SETUP || gSession.nGameType == GAMESTATE_FE_RUN) {
        gCharDynTexPool.nEntries = 2;
    } else {
        gCharDynTexPool.nEntries = 2;
    }
    for (i = 0; i < gCharDynTexPool.nEntries; i++) {
        gCharDynTexPool.aEntries[i].pDynTex = DynTex_Create(0x46, 0x87000, 0, 0x870, 4);
        gCharDynTexPool.aEntries[i].bUsed = 0;
    }
}

// Free every pool entry's dynamic texture (DynTex_Free) and mark the entry free.
static void CharacterTex_Close(void) {
    int i;
    for (i = 0; i < gCharDynTexPool.nEntries; i++) {
        DynTex_Free(gCharDynTexPool.aEntries[i].pDynTex);
        gCharDynTexPool.aEntries[i].bUsed = 0;
    }
}

// Gives the character's dynamic texture pool entries back (apDynTex and aDynTexSlot cleared) and marks
// its textures not loaded (bTexLoaded).
static void CharacterTex_ReleasePoolEntries(TCharacter* pChar) {
    int i;
    for (i = 0; i < pChar->nDynTex; i++) {
        if (pChar->apDynTex[i] != NULL) {
            gCharDynTexPool.aEntries[pChar->aDynTexSlot[i]].bUsed = 0;
            pChar->aDynTexSlot[i] = -1;
            pChar->apDynTex[i] = NULL;
        }
    }
    pChar->bTexLoaded = 0;
}

// Takes free dynamic texture pool entries for the character until it has nDynTex of them: apDynTex
// gets each entry's dynamic texture, aDynTexSlot its index. It takes fewer when the pool runs out.
static void CharacterTex_TakePoolEntries(TCharacter* pChar) {
    int i;
    int n = 0;
    for (i = 0; i < gCharDynTexPool.nEntries; i++) {
        if (gCharDynTexPool.aEntries[i].bUsed == 0) {
            pChar->aDynTexSlot[n] = i;
            pChar->apDynTex[n] = gCharDynTexPool.aEntries[i].pDynTex;
            n++;
            gCharDynTexPool.aEntries[i].bUsed = 1;
            if (n == pChar->nDynTex) {
                return;
            }
        }
    }
}

// Empty: CharacterTex_PreHoleInit and CharacterTex_StartStreamingPlayers call it with
// a character just before that character gives its dynamic-texture pool entries back
// (CharacterTex_ReleasePoolEntries).
static void CharacterTex_PreReleasePoolEntries(TCharacter* pChar) {
}

// Runs one step of the dynamic texture loader (DynTex_ProgressAsyncLoading) each frame from the
// main loop, with more than two players (with two or fewer every character's textures are loaded at
// the start).
void CharacterTex_TextureLoader(void) {
    if (gSession.nNumPlayers > 2) {
        DynTex_ProgressAsyncLoading();
    }
}

// Before a hole: no player marked (gCharTexStreamedPlayer -1); with more than two players only the player
// with the honor keeps pool entries: every player's character gives its back, then that player's
// takes them and its dynamic textures are loaded now (DynTex_WaitEndOfTextureLoad runs the loader
// to the end).
static void CharacterTex_PreHoleInit(void) {
    TCharacter* pChar;
    int i;

    gCharTexStreamedPlayer = -1;
    if (gSession.nNumPlayers > 2) {
        for (i = 0; i < gSession.nNumPlayers; i++) {
            CharacterTex_PreReleasePoolEntries(gPlayers[i].pCharacterAnim);
            CharacterTex_ReleasePoolEntries(gPlayers[i].pCharacterAnim);
        }
        i = gpGame->pfnGetHonors(PLAYER_NONE);
        pChar = gPlayers[i].pCharacterAnim;
        CharacterTex_TakePoolEntries(pChar);
        Character_AddTextureLoadRequest(pChar, Character_BeginLoadTexturesCallbackIG,
                                        Character_EndLoadTexturesCallbackIG);
        DynTex_WaitEndOfTextureLoad();
    }
}

// With more than two players, the dynamic textures go to player nPlayer (up now) and the next to
// play (GM_GetSecondHonors). nPlayer's character loses CHARACTER_NOT_DRAWN; after the display
// finishes drawing (DL_vWaitForEndOfDrawing), every other character holding pool entries (except
// the one being loaded, the pool's pLoadingChar) gives them back and gets CHARACTER_NOT_DRAWN.
// Unless nPlayer's textures are loaded (bTexLoaded), it takes the entries (the character being
// loaded giving its back first) and its textures are loaded now (DynTex_WaitEndOfTextureLoad); when
// it is the one being loaded, the loader is just run to the end. The next player's character is
// then queued the same way, its textures left to CharacterTex_TextureLoader.
static void CharacterTex_StartStreamingPlayers(int nPlayer) {
    int i;
    TCharacter* pChar;
    TCharacter* pQueued;

    if (gSession.nNumPlayers > 2) {
        gPlayers[nPlayer].pCharacterAnim->uCharFlags &= ~CHARACTER_NOT_DRAWN;
        DL_vWaitForEndOfDrawing();
        pChar = gPlayers[nPlayer].pCharacterAnim;
        for (i = 0; i < gSession.nNumPlayers; i++) {
            if (i != nPlayer && gPlayers[i].pCharacterAnim->apDynTex[gPlayers[i].pCharacterAnim->nCurDynTex]
                != NULL &&
                gPlayers[i].pCharacterAnim != gCharDynTexPool.pLoadingChar) {
                CharacterTex_PreReleasePoolEntries(gPlayers[i].pCharacterAnim);
                CharacterTex_ReleasePoolEntries(gPlayers[i].pCharacterAnim);
                gPlayers[i].pCharacterAnim->bTexLoaded = 0;
                gPlayers[i].pCharacterAnim->uCharFlags |= CHARACTER_NOT_DRAWN;
            }
        }
        if (!pChar->bTexLoaded) {
            pQueued = gCharDynTexPool.pLoadingChar;
            if (pChar != pQueued) {
                DynTex_WaitEndOfTextureLoad();
                if (pQueued != NULL) {
                    CharacterTex_PreReleasePoolEntries(pQueued);
                    CharacterTex_ReleasePoolEntries(pQueued);
                    pQueued->bTexLoaded = 0;
                    pQueued->uCharFlags |= CHARACTER_NOT_DRAWN;
                }
                CharacterTex_TakePoolEntries(pChar);
                Character_AddTextureLoadRequest(pChar, Character_BeginLoadTexturesCallbackIG,
                                                Character_EndLoadTexturesCallbackIG);
                DynTex_WaitEndOfTextureLoad();
            } else {
                DynTex_WaitEndOfTextureLoad();
            }
        }
        i = GM_GetSecondHonors();
        if (i < gSession.nNumPlayers) {
            pChar = gPlayers[i].pCharacterAnim;
            if (!pChar->bTexLoaded && pChar != gCharDynTexPool.pLoadingChar) {
                DynTex_WaitEndOfTextureLoad();
                CharacterTex_TakePoolEntries(pChar);
                Character_AddTextureLoadRequest(pChar, Character_BeginLoadTexturesCallbackIG,
                                                Character_EndLoadTexturesCallbackIG);
            }
        }
    }
}

// Runs the dynamic texture loader until nothing is left to load (DynTex_WaitEndOfTextureLoad).
// Called at the end of each hole.
void CharacterTex_WaitEndOfTextureLoader(void) {
    DynTex_WaitEndOfTextureLoad();
}

// The 'SAC ' handler: an animation library merged over the one of the slot the object's id names.
// The overlay library is little-endian on disc; SKALIB_LoadSacClips swaps it.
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
        gSacReloading = 1;
        SKALIB_ReloadSlot();
        Character_RegisterSacStreamClient();
        StreamManagerIngame_SetupCurSlotSacFiles();
        StreamManagerIngame_StreamSacFiles();
        Character_UnregisterSacStreamClient();
        SKALIB_FreeWorkCopies();
    }
    AnimStream_AssignSlots();
}

// Reopens every player's character texture file: closes them all, then opens
// "data\CharStrm\CharTex\NNalltex.fxg" for each golfer (NN is its id + 1).
void Character_ReopenTextureFiles(void) {
    int i;
    TCharacter* pChar;

    for (i = 0; i < gSession.nNumPlayers; i++) {
        File_Close(gPlayers[i].pCharacterAnim->hFile);
    }
    for (i = 0; i < gSession.nNumPlayers; i++) {
        pChar = gPlayers[i].pCharacterAnim;
        sprintf(pChar->szTexFile, "%sdata\\CharStrm\\CharTex\\%02dalltex.fxg", "", pChar->nGolferId + 1);
        pChar->hFile = File_Open(pChar->szTexFile);
    }
}

// Sets the characters up late in a round's start, once the players are. With two players or fewer every
// golfer's textures are loaded now, and in split screen each asks to be dressed again. Then the custom
// animations of the two golfer slots are applied and the sac files loaded. The AnimStream_ calls do nothing,
// as the animation stream is always off.
void Character_PostInit(void) {
    int i;
    TCharacter* pChar;

    CharacterSkin_PostInit();
    if (gSession.nNumPlayers <= 2) {
        for (i = 0; i < gSession.nNumPlayers; i++) {
            pChar = gPlayers[i].pCharacterAnim;
            CharacterTex_TakePoolEntries(pChar);
            Character_AddTextureLoadRequest(pChar, Character_BeginLoadTexturesCallbackIG,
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

// Builds a character from its 'CHR ' object at pData: a header (its animation slot, a skin value, a
// flag for CHARACTER_UNREAD_400, a model flag and five model values), its skin, the
// pCourseLights entries, its model (SKEL_LoadFromMem; a golfer outside the front end gets the
// golfer model definitions), its own animation library (kept when its clips are its own or in a
// bank, else queued as an overlay of its slot), and its slider definitions. A golfer then gets club
// skin set nSet (gClubSkinSets), and with bLook its look from pChoices. nId: the golfer id
// (nGolferId). nUnused: not read. NULL when no character could be made. The object is little-endian
// on disc; each value is swapped as it is read.
static TCharacter* Character_CreateFromMem(u8* pData, int nUnused, int nSet, int nId, u8 bLook,
                                           SkinChoices* pChoices) {
    int nSize;
    int bLib;
    int nFlag400;
    int nModel;
    f32 fSkin;
    f32 f12C;
    f32 f130;
    f32 f134;
    f32 f138;
    f32 f13C;
    int nBank;
    u32 uLibFlags;
    u8* pPeek;
    TCharacter* pChar;
    int i;
    TIKInit* pIKInit = NULL;
    u8* pStart;
    u8* pCopy;
    TSKALibrary* pLib;
    Skin* pSkin;
    u8 bGolfer;
    int bModel;

    pChar = Character_Create();
    if (pChar == NULL) {
        return NULL;
    }
    pChar->nGolferId = nId;
    pStart = pData;
    BYTESWAP_SWAPDATA(&pData, (u8*)&pChar->nSlot, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&fSkin, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&nFlag400, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&nModel, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&f134, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&f138, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&f13C, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&f12C, 4, 4);
    BYTESWAP_SWAPDATA(&pData, (u8*)&f130, 4, 4);
    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        SKALIB_RestoreBank(pChar->nSlot);
    }
    pData += 0xC;
    if (nFlag400 == 1) {
        pChar->uCharFlags |= CHARACTER_UNREAD_400;
    }
    bGolfer = Character_IsHuman(pChar);

    // its skin
    BYTESWAP_SWAPDATA(&pData, (u8*)&nSize, 4, 4);
    pData += 0xC;
    if (nSize == 0) {
        pChar->pSkin = NULL;
    } else {
        pChar->pSkin = SKN_Create(pData, bLook);
        pChar->pSkin->fUnread1 = fSkin;
        pChar->pSkin->fUnread2 = 1.0f;
        if (gSession.nGameType != GAMESTATE_FE_SETUP && gSession.nGameType != GAMESTATE_FE_RUN
            && Character_IsHuman(pChar)) {
            SKN_FreeRenderData(pChar->pSkin);
        }
    }
    pData += nSize;

    // the pCourseLights entries
    BYTESWAP_SWAPDATA(&pData, (u8*)&pChar->nCourseLights, 4, 4);
    pData += 0xC;
    pChar->pCourseLights = Circular_MemAllocFunc(pChar->nCourseLights * sizeof(LightParams), MEMTYPE_LOW,
                                                 0x40, "char.c", 0xE04);
    for (i = 0; i < pChar->nCourseLights; i++) {
        BYTESWAP_SWAPDATA(&pData, (u8*)pChar->pCourseLights[i].vKeyLightColor, 0xC, 4);
        pChar->pCourseLights[i].fUnread = 1.0f;
        BYTESWAP_SWAPDATA(&pData, (u8*)&pChar->pCourseLights[i].fAmbientIntensity, 4, 4);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pChar->pCourseLights[i].fBounceIntensity, 4, 4);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pChar->pCourseLights[i].fFillRightIntensity, 4, 4);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pChar->pCourseLights[i].fFillLeftIntensity, 4, 4);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pChar->pCourseLights[i].fKeyIntensity, 4, 4);
        BYTESWAP_SWAPDATA(&pData, (u8*)&pChar->pCourseLights[i].fUnreadKeySetting, 4, 4);
        pData += 0xC;
    }

    // its model
    BYTESWAP_SWAPDATA(&pData, (u8*)&nSize, 4, 4);
    pData += 0xC;
    if (bGolfer && gSession.nGameType != GAMESTATE_FE_SETUP && gSession.nGameType != GAMESTATE_FE_RUN) {
        if (gSession.nSplitScreen) {
            pIKInit = &gIKInitSplit;
        } else {
            pIKInit = &gIKInit;
        }
    }
    bModel = nModel == 1;
    if (bLook && pChoices != NULL) {
        bModel = (u8)pChoices->bLeftHanded;
    }
    Character_SetSkeleton(pChar, SKEL_LoadFromMem(pData, 1, pIKInit, bModel));
    if (pChar->pSkin != NULL) {
        Character_SetSkin(pChar, pChar->pSkin);
    }
    pChar->pSkeleton->fChestSwing = f12C;
    pChar->pSkeleton->fPonytailStiffness = f130;
    pChar->pSkeleton->fPantWindEffect = f134;
    pChar->pSkeleton->fUnread = f138;
    pChar->pSkeleton->fSleeveBend = f13C;
    pData += nSize;
    pChar->nUnreadLibOffset = pData - pStart;

    // its own animation library: kept when its clips are its own or in a bank, otherwise merged over
    // its slot's library as an overlay
    BYTESWAP_SWAPDATA(&pData, (u8*)&bLib, 4, 4);
    pData += 0xC;
    if (bLib != 0) {
        BYTESWAP_SWAPDATA(&pData, (u8*)&nSize, 4, 4);
        pData += 0xC;
        pPeek = pData + 0x138;
        BYTESWAP_SWAPDATA(&pPeek, (u8*)&nBank, 4, 4);
        pPeek = pData + 0x13C;
        BYTESWAP_SWAPDATA(&pPeek, (u8*)&uLibFlags, 4, 4);
        if (pChar->nSlot == ANIM_SLOT_OTHER || nBank != 0 || (uLibFlags & SKALIB_OWN_CLIPS)) {
            pCopy = Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 0x40, "char.c", 0xE54);
        } else {
            pCopy = Circular_MemAllocFunc(nSize, MEMTYPE_HIGH, 0x40, "char.c", 0xE57);
        }
        Mem_cpy(pCopy, pData, nSize);
        pLib = SKALIB_LoadLibrary(pCopy, SKALIB_GetBank(pChar->nSlot));
        if (pLib->pBank != NULL || (pLib->uFlags & SKALIB_OWN_CLIPS)) {
            pChar->pLib = pLib;
        } else {
            gLibSlots[pChar->nSlot].aOverlays[gLibSlots[pChar->nSlot].nOverlays].pWork = pLib;
            gLibSlots[pChar->nSlot].aOverlays[gLibSlots[pChar->nSlot].nOverlays].pCopy =
                Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 0x40, "char.c", 0xE68);
            Mem_cpy(gLibSlots[pChar->nSlot].aOverlays[gLibSlots[pChar->nSlot].nOverlays].pCopy,
                    pData, nSize);
            gLibSlots[pChar->nSlot].aOverlays[gLibSlots[pChar->nSlot].nOverlays].nSize = nSize;
            gLibSlots[pChar->nSlot].aOverlays[gLibSlots[pChar->nSlot].nOverlays].pChar = pChar;
            gLibSlots[pChar->nSlot].aOverlays[gLibSlots[pChar->nSlot].nOverlays].nStreamId =
                nId + ANIM_SLOT_NUM;
            gLibSlots[pChar->nSlot].aOverlays[gLibSlots[pChar->nSlot].nOverlays].bCustomAnims = bLook;
            gLibSlots[pChar->nSlot].nOverlays++;
            pChar->pLib = Circular_MemAllocFunc(SKALIB_MERGED_BYTES, MEMTYPE_LOW, 0x40, "char.c", 0xE75);
        }
        pData += nSize;
    } else {
        pChar->pLib = NULL;
    }

    pChar->pSliderDefs = CharSlider_CreateDefinitionsFromMem(&pData);
    pChar->pTexData = pData;
    Character_SetPreferedPos(pChar);
    if (bGolfer) {
        pChar->pClubSet = gClubSkinSets[nSet];
        pChar->nClubHeadBone = SKEL_GetBoneIDIndex(pChar->pSkeleton, SKEL_BONE_CLUBHEAD);
        pChar->fMaxShadowDist = 100.0f;
        pChar->fMaxVisibleDist = 200.0f;
    } else {
        pChar->nClubHeadBone = 0;
        pChar->fMaxShadowDist = 50.0f;
        pChar->fMaxVisibleDist = 100.0f;
    }
    if (pChar->pClubSet != NULL) {
        for (i = 0; i < CLUBCLASS_NUM; i++) {
            pSkin = pChar->pClubSet->apSkins[i];
            if (pSkin != NULL) {
                SKN_InitDefaultPose(pSkin, pChar->pSkeleton,
                                    SKEL_GetBoneIDIndex(pChar->pSkeleton, SKEL_BONE_IGDRIVER) -
                                        SKEL_BONE_IGDRIVER,
                                    SKEL_BONE_IGDRIVER);
            }
        }
    }
    pChar->pChoices = pChoices;
    if (bLook) {
        Character_ApplyCrAPSettings(pChar, pChoices);
        SkinPart_BurnBodySkin(pChar);
    }
    if (gSession.nSplitScreen && Character_IsHuman(pChar)) {
        SKN_AllocRenderData(pChar->pSkin, 0);
        Character_SetPreferedPos(pChar);
    }
    return pChar;
}

// Fills a club skin's record: nUnreadSize = n (its caller passes the record's size, 8) and the skin.
static void CharSkinRef_Init(Skin* pSkin, CharSkinRef* pRef, s32 n) {
    pRef->nUnreadSize = n;
    pRef->pSkin = pSkin;
}

static void CharSkinRef_Free(void* p) {
    Circular_MemFreeFunc(p);
}

// Makes a club skin set from a 'CLB ' object: per entry its club class, that class's aHeadHeights (the
// club head bone's height), the entry's size and, 4 bytes on, its skin (SKN_Create) and a CharSkinRef
// for it; aClubPoints gets the class's fixed club point (one for drivers and fairway woods, one each
// for putters, 3 irons, 7 irons and wedges). NULL when out of memory.
static CharSkinSet* Character_CreateClubSkinSet(u8* pData) {
    CharSkinSet* pSet;
    s32 nSize;
    s32 nClass;
    int i;

    pSet = Circular_MemAllocFunc(sizeof(CharSkinSet), MEMTYPE_LOW, 0x40, "char.c", 0xF15);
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
                                                         0xF25);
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

// Frees the club skin sets (gClubSkinSets): each one's skins and apSkinRefs blocks, then the set. pSet
// is not used: Legacy_Character_CloseModule passes the set it found, but both are freed here.
static void Character_FreeClubSkinSets(CharSkinSet* pSet) {
    int j;
    int i;

    for (i = 0; i < 2; i++) {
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

// The character's bounding box (vMin / vMax: its bones from bone 1 on, grown by 0.33 each way) and
// the sphere around it that Character_ClipTest tests (vSphereCenter its centre, fSphereRadius half
// its diagonal). Nothing for a model of fewer than two bones.
static void Character_CalculateClipPoints(TCharacter* pChar) {
    f32 vCentre[4];
    f32 vDiff[4];
    int i;

    if (pChar->pSkeleton->nBones < 2) {
        return;
    }
    vec4flt_Copy3(pChar->pSkeleton->pMatrices[1][3], pChar->vMin);
    vec4flt_Copy3(pChar->pSkeleton->pMatrices[1][3], pChar->vMax);
    for (i = 2; i < pChar->pSkeleton->nBones; i++) {
        pChar->vMin[0] = MIN(pChar->pSkeleton->pMatrices[i][3][0], pChar->vMin[0]);
        pChar->vMin[1] = MIN(pChar->pSkeleton->pMatrices[i][3][1], pChar->vMin[1]);
        pChar->vMin[2] = MIN(pChar->pSkeleton->pMatrices[i][3][2], pChar->vMin[2]);
        pChar->vMax[0] = MAX(pChar->pSkeleton->pMatrices[i][3][0], pChar->vMax[0]);
        pChar->vMax[1] = MAX(pChar->pSkeleton->pMatrices[i][3][1], pChar->vMax[1]);
        pChar->vMax[2] = MAX(pChar->pSkeleton->pMatrices[i][3][2], pChar->vMax[2]);
    }
    pChar->vMin[0] -= 0.33f;
    pChar->vMin[1] -= 0.33f;
    pChar->vMin[2] -= 0.33f;
    pChar->vMax[0] += 0.33f;
    pChar->vMax[1] += 0.33f;
    pChar->vMax[2] += 0.33f;
    LLMath_Add3(pChar->vMin, pChar->vMax, vCentre);
    LLMath_Scale3(0.5f, vCentre, vCentre);
    pChar->vSphereCenter[0] = vCentre[0];
    pChar->vSphereCenter[1] = vCentre[1];
    pChar->vSphereCenter[2] = vCentre[2];
    LLMath_Subtract3(pChar->vMax, pChar->vMin, vDiff);
    pChar->fSphereRadius = (f32)Math_Sqrt(LLMath_LengthSquared3(vDiff)) / 2.0f;
}

// Tests the character against the current camera. Only for the active player of the current view
// (nPlayer 1000: any character); for another player both answers are CLIP_OUT_OF_VIEW. nClipResult
// is LLObj_ClipSphere's answer for its bounding sphere (vSphereCenter, fSphereRadius) and
// nShadowClipResult the same for a 3-unit sphere (its shadow); each is CLIP_OUT_OF_VIEW as well
// past its distance along the lens (Character_ComputeMaxVisableDistance,
// Character_ComputeMaxVisableShadowDistance; halved in split screen). fNearestCamDist keeps the
// nearest bone 1 has been to the camera; fNearFade is 1 up close, fading to 0 between 6 and 15
// units deep (scaled by the lens's field of view).
void Character_ClipTest(TCharacter* pChar, int nPlayer) {
    f32 (*pMat)[4];
    f32 fDistInViewSpace;
    f32 fDot;
    f32 fDist;
    Sphere sSphereInCamSpace;
    Vec4 xSpherePosInCamSpace;
    f32 vDir[4];

    pMat = Character_GetRootMatrix(pChar);
    if (nPlayer != 1000 && nPlayer
        != ViewController_GetActivePlayerNumber(ViewController_GetCurrentViewControllerID())) {
        pChar->nClipResult = pChar->nShadowClipResult = CLIP_OUT_OF_VIEW;
        return;
    }
    vec4flt_Copy3(pChar->vSphereCenter, &xSpherePosInCamSpace.x);
    xSpherePosInCamSpace.w = 1.0f;
    LLMath_mat44fltMultiply(RC_spGetCurrentRenderCtx()->mModelToView, &xSpherePosInCamSpace,
                            &xSpherePosInCamSpace);
    vec4flt_Copy3(&xSpherePosInCamSpace.x, &sSphereInCamSpace.x);
    sSphereInCamSpace.radius = pChar->fSphereRadius;
    fDistInViewSpace = sSphereInCamSpace.z;
    pChar->nClipResult = LLObj_ClipSphere(&sSphereInCamSpace, RC_spGetCurrentRenderCtx(), CLIP_TO_VIEW);
    sSphereInCamSpace.radius = 3.0f;
    pChar->nShadowClipResult = LLObj_ClipSphere(&sSphereInCamSpace, RC_spGetCurrentRenderCtx(), CLIP_TO_VIEW);
    LLMath_Subtract(pMat[3], RC_spGetCurrentRenderCtxCamera()->mViewToWorld[3], vDir);
    fDot = LLMath_DotProduct3(RC_spGetCurrentRenderCtxCamera()->mViewToWorld[2], vDir);
    fDist = (f32)Math_Sqrt(LLMath_LengthSquared3(vDir));
    if (fDist < pChar->fNearestCamDist) {
        pChar->fNearestCamDist = fDist;
    }
    if (fDot > Character_ComputeMaxVisableDistance(pChar, gSession.nSplitScreen)) {
        pChar->nClipResult = CLIP_OUT_OF_VIEW;
    }
    if (fDot > Character_ComputeMaxVisableShadowDistance(pChar, gSession.nSplitScreen)) {
        pChar->nShadowClipResult = CLIP_OUT_OF_VIEW;
    }
    fDistInViewSpace *= CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera());
    if (pChar->nClipResult == CLIP_OUT_OF_VIEW) {
        pChar->fNearFade = 0.0f;
    } else if (fDistInViewSpace > 15.0f) {
        pChar->fNearFade = 0.0f;
    } else if (fDistInViewSpace < 6.0f) {
        pChar->fNearFade = 1.0f;
    } else {
        pChar->fNearFade = 1.0f - (fDistInViewSpace - 6.0f) / 9.0f;
    }
}

// Each frame before drawing: every character loses CHARACTER_SKIP_POSING, and the flag
// (CHARACTER_HIDE_WITH_FLAG_OUT) is CHARACTER_HIDDEN while the current view has the flag out. Then
// every character whose body or shadow is in view (nClipResult or nShadowClipResult not
// CLIP_OUT_OF_VIEW), that is not the player CameraController_GetClippedGolfer names, has none of
// CHARACTER_SKIP_POSING, CHARACTER_NOT_DRAWN and CHARACTER_HIDDEN, and is not posed yet (bPosed 0)
// gets its skins posed on its model (SKN_PoseCharacter).
void Character_PreRenderAll(void) {
    int i;
    int iPlayer2Clip;
    u8 bPreRender;
    int bState;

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
        bState = Character_GetClipResult(gCharacters[i]) != CLIP_OUT_OF_VIEW;
        bPreRender = bState || Character_GetShadowClipResult(gCharacters[i]) != CLIP_OUT_OF_VIEW;
        bPreRender = bPreRender && iPlayer2Clip != gCharacters[i]->nPlayer;
        bPreRender = bPreRender && !(gCharacters[i]->uCharFlags
                                     & (CHARACTER_SKIP_POSING | CHARACTER_NOT_DRAWN | CHARACTER_HIDDEN));
        // fake match: the original turns bPreRender into 0/1 again (neg; or; srwi)
        bPreRender = bPreRender != 0;
        if (bPreRender && gCharacters[i]->bPosed == 0) {
            SKN_PoseCharacter(gCharacters[i], 0);
        }
    }
}

// Draws every character (SKN_DrawCharacter with uFlags) that is in view (nClipResult not
// CLIP_OUT_OF_VIEW), is not the player CameraController_GetClippedGolfer names, has neither
// CHARACTER_HIDDEN nor CHARACTER_NOT_DRAWN, and, when uFlags has SKIN_DRAW_LIGHT_SET_3, is a
// golfer. CharacterRender_RenderSetup first; nothing when no character is made.
void Character_RenderAll(u32 uFlags) {
    int i;
    int iPlayer2Clip;

    if (gNumCharacters != 0) {
        CharacterRender_RenderSetup(uFlags);
        for (i = 0; i < gNumCharacters; i++) {
            iPlayer2Clip = CameraController_GetClippedGolfer();
            if (Character_GetClipResult(gCharacters[i]) != CLIP_OUT_OF_VIEW
                && iPlayer2Clip != gCharacters[i]->nPlayer &&
                !(gCharacters[i]->uCharFlags & (CHARACTER_NOT_DRAWN | CHARACTER_HIDDEN)) &&
                (Character_IsHuman(gCharacters[i]) || (uFlags & SKIN_DRAW_LIGHT_SET_3) == 0)) {
                SKN_DrawCharacter(gCharacters[i], uFlags);
            }
        }
    }
}

// Advances every character's animation by fTime, except in game type 6 while GUI_IsPauseMenuOpen holds.
void Character_UpdateAll(f32 fTime) {
    int i;

    if (gSession.nGameType != GAMESTATE_IG_PLAY_HOLE || !GUI_IsPauseMenuOpen()) {
        for (i = 0; i < gNumCharacters; i++) {
            Character_UpdateAnimation(gCharacters[i], 0, fTime);
        }
    }
}

// Hangs the club from the hand or from the model's first bone, as the clip says. With SKA_CLUB_IN_HAND the
// club bone (nGripBone, SKEL_BONE_IGDRIVER) goes back to its parent, the right wrist (nWristBone);
// otherwise it is parented to SKEL_BONE_ORIGIN (CHARACTER_CLUB_ON_ORIGIN) and its rotation and offset
// from that bone are kept in qGripFromOrigin and vGripFromOrigin (for a left-hander turned half round and
// mirrored in z). Returns 1 when the attachment changed, 0 when it already was that way.
int Character_UpdateClubAttachment(TCharacter* pChar, TSkeletonAnimation* pClip) {
    TSkeleton* pModel;
    f32 qOriginInverse[4];
    f32 vOffset[4];
    f32 qGrip[4];
    f32 qTurn[4];

    if (pClip->uFlags & SKA_CLUB_IN_HAND) {
        if (pChar->uCharFlags & CHARACTER_CLUB_ON_ORIGIN) {
            pChar->uCharFlags &= ~CHARACTER_CLUB_ON_ORIGIN;
            pChar->pSkeleton->pBones[pChar->nGripBone].nParent = pChar->nWristBone;
            return 1;
        }
    } else if (!(pChar->uCharFlags & CHARACTER_CLUB_ON_ORIGIN)) {
        pModel = pChar->pSkeleton;
        pChar->uCharFlags |= CHARACTER_CLUB_ON_ORIGIN;
        pChar->pSkeleton->pBones[pChar->nGripBone].nParent = 0;
        Quat_Invert(pModel->pPoses[0].qRot, qOriginInverse);
        Quat_Multiply(pModel->pPoses[pChar->nGripBone].qRot, qOriginInverse, pChar->qGripFromOrigin);
        if (Character_IsLeftHanded(pChar)) {
            Legacy_Quat_BuildFromPitch(PI, qTurn);
            Quat_Multiply(pChar->qGripFromOrigin, qTurn, qGrip);
            Quat_Copy(qGrip, pChar->qGripFromOrigin);
        }
        LLMath_Subtract(pModel->pPoses[pChar->nGripBone].vPos, pModel->pPoses[0].vPos, vOffset);
        vOffset[3] = 0.0f;
        Quat_RotateVector(qOriginInverse, vOffset, pChar->vGripFromOrigin);
        pChar->vGripFromOrigin[3] = 0.0f;
        if (Character_IsLeftHanded(pChar)) {
            pChar->vGripFromOrigin[2] = -pChar->vGripFromOrigin[2];
        }
        return 1;
    }
    return 0;
}

// Plays pClip on the character (nothing for NULL); a golfer's club first follows the clip
// (Character_UpdateClubAttachment). With bNoBlend the blend tree and the animation player start
// over; otherwise the clip is blended in over its first fDuration seconds from the current time
// plus fTime. Its tags then start at the blend's start, and the clip's pMtaLib animation plays too
// (CharacterState_PlayClipMorphs).
void Character_PlayClip(TCharacter* pChar, TSkeletonAnimation* pClip, int bNoBlend, f32 fTime) {
    TSKABlendInfo info;
    TSKABlendData* pNode;
    TSKABlendData* pNew;
    TSKATime* pAnim;
    f32 fLen;

    pNode = &pChar->blend;
    pNew = NULL;
    pAnim = &pChar->anim;
    if (pClip == NULL) {
        return;
    }
    if (Character_IsHuman(pChar)) {
        Character_UpdateClubAttachment(pChar, pClip);
    }
    pChar->pMorphLib = NULL;
    if (bNoBlend) {
        SKABlendData_Shutdown(&pNode, 0);
        SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, SKABLENDFORMAT_SKELETON, SKABlender_BlendLinear, 0);
        SKABlender_SetBlender(pNode, SKABlender_BlendLinear, 0.5f);
        SKATime_SetTimeScale(pAnim, 1.0f);
        pAnim->nUnread1 = 0;
        pAnim->uFlags = 0;
        pAnim->nPlays = -1;
        pAnim->fTime = 0.0f;
    }
    SKABlendData_Init(&pNew, SKABLENDTYPE_CHANNEL, SKABLENDFORMAT_SKELETON, SKABlender_BlendLinear, 1);
    SKAChannel_SetChannel(&pChar->blend, pNew, pClip, 1.0f);
    if (!bNoBlend) {
        SKABlender_ClampT1(&pChar->blend, &pChar->anim, pChar->anim.fTime + fTime);
        info.fOffset = 0.0f;
        info.fFrom = 0.0f;
        fLen = pClip->fDuration;
        info.fTo = fLen;
        info.fTagTime = -1.0f;
        if (fLen > info.fTo) {
            info.fTo = fLen;
        }
        info.fStart = pAnim->fTime + info.fOffset;
        info.fEnd = info.fStart + (info.fTo - info.fFrom);
        SKABlender_AddBlenderData(pChar, pNew, &pNode, &info, SKABlender_BlendLinear, 1);
    } else {
        SKABlender_AddBlenderData(pChar, pNew, &pNode, NULL, SKABlender_BlendLinear, 0);
        info.fStart = 0.0f;
    }
    pAnim->fStart = pNode->fStart;
    pAnim->fEnd = pNode->fEnd;
    Character_InitSKATags(pChar, pClip, info.fStart);
    if (pClip != NULL && pClip->pMtaLib != NULL) {
        CharacterState_PlayClipMorphs(pChar, pClip->pMtaLib, bNoBlend, fTime);
    }
    pChar->pCurClip = pClip;
    DynChain_Reset(pChar->pSkeleton->pPonytailChain, pChar->pSkeleton);
    DynChain_Reset(pChar->pSkeleton->pRightChestChain, pChar->pSkeleton);
    DynChain_Reset(pChar->pSkeleton->pLeftChestChain, pChar->pSkeleton);
}

// Frees a character: its texture bank slot, both blend trees, its skin, library, model, buffers
// and the rest; in game type 3 its slot's clip bank is released too.
void Character_Free(TCharacter* pChar) {
    TSKABlendData* pNode;
    int i;
    int nSlot;

    if (pChar != NULL) {
        nSlot = pChar->nSlot;
        if (pChar->nTexBankSlot >= 0) {
            TG_vFreeTextureGroupID(pChar->nTexBankSlot);
        }
        pNode = &pChar->blend;
        SKABlendData_Shutdown(&pNode, 0);
        pNode = &pChar->morphBlend;  // a node without the root's nGroup
        SKABlendData_Shutdown(&pNode, 0);
        if (pChar->pSkin != NULL) {
            SKN_Free(pChar->pSkin);
        }
        if (pChar->pLib != NULL) {
            SKALIB_FreeLibrary(pChar->pLib);
        }
        SKEL_Free(pChar->pSkeleton);
        pChar->pSkeleton = NULL;
        for (i = 0; i < CHARACTER_NUM_EXPANDED_FRAMES; i++) {
            Circular_MemFreeFunc(pChar->aExpandedFrames[i].pRots);
        }
        if (pChar->pCourseLights != NULL) {
            Circular_MemFreeFunc(pChar->pCourseLights);
        }
        if (pChar->pRecords != NULL) {
            Circular_MemFreeFunc(pChar->pRecords);
        }
        if (Character_IsHuman(pChar)) {
            Character_FreeTextures(pChar);
        }
        if (pChar->pSliderDefs != NULL) {
            CharSlider_Free(pChar->pSliderDefs);
        }
        Circular_MemFreeFunc(pChar);
        if (gSession.nGameType == GAMESTATE_FE_RUN) {
            SKALIB_ReleaseBank(nSlot);
        }
    }
}

// Add a character to the table of characters (up to five); NULL when it is full.
static TCharacter* Character_Add(TCharacter* pChar) {
    if (gNumCharacters >= 5) {
        return NULL;
    }
    gCharacters[gNumCharacters] = pChar;
    pChar->nIndex = gNumCharacters;
    gNumCharacters++;
    return pChar;
}

// Starts the characters for a round (GO_vInitIG): the dynamic texture pool, IK on, blend trees of
// up to six clips (four in split screen, gMaxBlendClips), the animation stream, the skin parts (every
// copy changed together) and the skin meshes of each view (SKN_InitTris).
void Character_InitIG(void) {
    int n;
    CharacterSkin_Init();
    CharacterTex_Init();
    SKEL_EnableIK(1);
    n = 6;
    if (gSession.nSplitScreen) {
        n = 4;
    }
    gMaxBlendClips = n;
    AnimStream_Init();
    SkinPart_Init();
    SkinPart_SetChangeAllCopies(1);
    SKN_InitTris();
}

// Shuts down what Character_InitIG started: the skin meshes, the skin parts, the animation stream
// and the dynamic texture pool.
void Character_CloseIG(void) {
    SKN_ShutdownTris();
    SkinPart_Shutdown_Empty();
    AnimStream_Close();
    CharacterSkin_Close();
    CharacterTex_Close();
}

// The characters' step at the end of each hole: in a single view, every player's golfer's body skin
// gives back its render data (CharacterSkin_FreeAll).
void Character_ExitHole(void) {
    CharacterSkin_FreeAll();
}

// Starts the characters for the front end (GO_vInitFE): the dynamic texture pool, IK off, blend
// trees of up to three clips (gMaxBlendClips), the skin parts (each copy changed on its own) and the
// skinned-vertex buffer (HwsRender_AllocVertexBuffer).
void Character_InitFE(void) {
    CharacterTex_Init();
    SKEL_EnableIK(0);
    gMaxBlendClips = 3;
    SkinPart_Init();
    SkinPart_SetChangeAllCopies(0);
    SKN_Init_Empty(1800);
    HwsRender_AllocVertexBuffer(1);
}

// Shuts down what Character_InitFE started: the dynamic texture pool and the skin parts go, and
// SKN_Shutdown and HwsRender_FreeVertexBuffer free their buffers.
void Character_CloseFE(void) {
    CharacterTex_Close();
    SkinPart_Shutdown_Empty();
    SKN_Shutdown();
    HwsRender_FreeVertexBuffer();
}

ViewSlot gViewSlots[NUM_PLAYER_SLOTS] = { 0 };

// Starts the character module (GO_vInitModules, when the front end or a round starts): the animation
// libraries, the 'MAL ' banks and the skeleton module up, the blend tree pools made, no club skin
// sets, the club names read as 64-bit ids, no characters in the front end's or the players' slots,
// and no player marked (gCharTexStreamedPlayer).
void Legacy_Character_InitModule(void) {
    int i;

    SKALIB_InitModule();
    MtaLib_InitModule();
    SKEL_InitModule();
    AnimBlender_InitModule();
    for (i = 0; i < 2; i++) {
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
        gViewSlots[i].pChar = NULL;
    }
    gCharTexStreamedPlayer = -1;
}

// Shuts the character module down (GO_vCloseModules): frees the club skin sets and every character made,
// then shuts down the animation libraries, the 'MAL ' banks, the skeleton module and the blend tree
// pools.
void Legacy_Character_CloseModule(void) {
    int i;

    for (i = 0; i < 2; i++) {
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

// Frees the front end's golfer characters (gFEGolferChars, one per CrAP golfer slot) and clears the
// slots. FEgolferanim.c only ever sets them to NULL, so there is nothing to free in practice.
void Character_FreeFEGolfers(void) {
    int i;

    for (i = 0; i < CRAP_NUM_GOLFERS; i++) {
        Character_Free(gFEGolferChars[i]);
        gFEGolferChars[i] = NULL;
    }
}

// The model id of the player's golfer.
int Character_GetGolferModelID(int nPlayer) {
    return gGolferTable[gSession.nGolfer[nPlayer]].modelID;
}

// Whether the player's golfer is a created one (golfer table slots FIRST_CREATED_GOLFER on).
static int Character_IsCrAPGolfer(int nPlayer) {
    int b = 0;
    if (gSession.nGolfer[nPlayer] >= FIRST_CREATED_GOLFER && gSession.nGolfer[nPlayer] <= NUM_GOLFERS - 1) {
        b = 1;
    }
    return b;
}

// With a club set, sets the character's club class (0 the drivers, 1 the fairway woods, 2 the putter,
// 3 irons 1-5, 4 irons 6-9, 5 the wedges; Character_SelectGameClub maps the clubs) and moves the club
// head bone to the club's length for that class (the set's aHeadHeights, the bone's y offset).
// Nothing without a model or club set, or for a slot outside 0-2.
void Character_SelectClub(TCharacter* pChar, int nClass) {
    int nClubHeadBone;

    if (pChar == NULL || pChar->pSkeleton == NULL || pChar->nSlot < 0 || pChar->nSlot >= ANIM_SLOT_NUM) {
        return;
    }
    nClubHeadBone = SKEL_GetBoneIDIndex(pChar->pSkeleton, SKEL_BONE_CLUBHEAD);
    if (pChar->pClubSet != NULL) {
        pChar->nClubClass = nClass;
        pChar->pSkeleton->pBones[nClubHeadBone].vLocalPos[1]
                = pChar->pClubSet->aHeadHeights[pChar->nClubClass];
    }
}

// Sets the key the character's clips are looked up by (nClipKey, Character_PickClip) to nShotType, a
// ClipKey. The CLIPKEY_UNUSED2 that pNeverSet's test would store is overwritten at once
// (Character_SetupForShot's same test keeps it).
static void Character_SelectShotType(TCharacter* pChar, int nShotType) {
    // fake match: nTrackBytes is compared unsigned here
    if (pChar->pNeverSet != NULL && (u32)pChar->pNeverSet->nTrackBytes == 6 && nShotType == CLIPKEY_DRIVE) {
        pChar->nClipKey = CLIPKEY_UNUSED2;
    }
    pChar->nClipKey = nShotType;
}

// The player's golfer takes the player's shot kind and club (Character_SelectGameShotType,
// Character_SelectGameClub). When either changed, its animation restarts: nTargetState
// CHARANIM_NONE, CHARACTER_CLUB_CHANGED set, CHARANIM_ADDRESS asked for
// (CharacterState_SetSKAState), and a full set-up for the shot requested
// (Character_AlignShotWithTarget with both flags).
void Character_InitNewClubAndShotType(int nPlayer) {
    Player* pPlayer = &gPlayers[nPlayer];
    TCharacter* pChar = pPlayer->pCharacterAnim;
    int nPrevShotKind = pChar->nShotKind;
    int nPrevClub;

    Character_SelectGameShotType(pChar, pPlayer->type);
    nPrevClub = pChar->nClub;
    Character_SelectGameClub(pChar, pPlayer->club);
    if (nPrevClub != pPlayer->club || nPrevShotKind != pPlayer->type) {
        pChar->nTargetState = CHARANIM_NONE;
        pChar->uCharFlags |= CHARACTER_CLUB_CHANGED;
        CharacterState_SetSKAState(pChar, CHARANIM_ADDRESS);
        Character_AlignShotWithTarget(nPlayer, 1, 1);
    }
}

// Per shot kind, the clip key Character_SelectGameShotType sets with it.
s32 gShotKindClipKeys[SHOT_TYPES_MAX_e] = {
    CLIPKEY_PUTT, CLIPKEY_DRIVE, CLIPKEY_CHIP, CLIPKEY_PITCH, CLIPKEY_PUNCH, CLIPKEY_FLOP,
    CLIPKEY_UNUSED1, CLIPKEY_UNUSED2
};

// Per club class, where the golfer stands from the ball (Character_SetupForShot): x back along
// SKEL_BONE_ORIGIN's x axis, y up, z back along its z axis (that offset turned round for a left-hander).
f32 gClubStanceOffsets[CLUBCLASS_NUM][3] = {
    { 0.058f, 0.0f, 0.025f },
    { 0.058f, 0.0f, 0.025f },
    { 0.045f, -0.024f, 0.05f },
    { 0.04f, 0.0f, 0.075f },
    { 0.04f, 0.0f, 0.075f },
    { 0.045f, -0.0f, 0.075f },
};

// Sets the character's shot kind (Player.type) and the clip key it maps to
// (gShotKindClipKeys, through Character_SelectShotType). Nothing for NULL.
void Character_SelectGameShotType(TCharacter* pChar, int nKind) {
    if (pChar != NULL) {
        Character_SelectShotType(pChar, gShotKindClipKeys[nKind]);
        pChar->nShotKind = nKind;
    }
}

// Sets the character's club (Player.club, CLUB_DRIVER1_e to CLUB_PUTTER_e) and, through
// Character_SelectClub, its club class. The club also goes to the situation device's state
// (SitDev_SetupClubCondition). Nothing for NULL.
void Character_SelectGameClub(TCharacter* pChar, int nClub) {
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

    if (pChar != NULL) {
        SitDev_SetupClubCondition(nClub);
        pChar->nClub = nClub;
        Character_SelectClub(pChar, aClubClass[nClub]);
    }
}

// Sets the emotion the character's clips are picked with (Character_PickClip's style);
// CharacterState_UpdateGameEmotionState and CharacterState_SetTapInState set it.
void Character_SetEmotion(TCharacter* pCharacter, eSkaEmotionState Emotion) {
    pCharacter->nEmotion = Emotion;
}

// Asks for the player's golfer to be set up for its shot on its next animation update
// (CHARACTER_SETUP_FOR_SHOT): at its ball, facing the target. bInitIK sets or clears
// CHARACTER_INIT_IK; bResetPos sets CHARACTER_RESET_POS, and 0 leaves it as it was.
void Character_AlignShotWithTarget(int nPlayer, u8 bResetPos, u8 bInitIK) {
    TCharacter* pChar = gPlayers[nPlayer].pCharacterAnim;
    pChar->uCharFlags |= CHARACTER_SETUP_FOR_SHOT;
    if (bInitIK) {
        pChar->uCharFlags |= CHARACTER_INIT_IK;
    } else {
        pChar->uCharFlags &= ~CHARACTER_INIT_IK;
    }
    if (bResetPos) {
        pChar->uCharFlags |= CHARACTER_RESET_POS;
    }
}

// The position of a player's ball.
static inline f32* Player_GetBallPos(int nPlayer) {
    return gPlayers[nPlayer].ball.vPos;
}

// Puts the golfer at its player's ball, facing the target (level), and resets SKEL_BONE_ORIGIN's
// pose and matrix. With CHARACTER_INIT_IK and an IK skeleton, it then takes the stance of its swing clip for
// its emotion: the clip is started on the IK skeleton when it changed (at its ball hit with
// CHARACTER_POSE_AT_HIT), SKEL_BONE_ORIGIN is moved by the club class's offset (mirrored when the model is),
// the pose updated, the feet placed and both arm chains moved up or down with them, and the IK weight set (1
// at address and in the downswing). The four set-up flags are cleared; with CHARACTER_RESET_POS the ground
// under the feet is sampled again first.
static void Character_SetupForShot(TCharacter* pChar) {
    f32 vDir[4];
    f32 vOffsetX[4];
    f32 vOffsetZ[4];
    f32 vPos[4];
    int bInitIK;
    int bResetPos;
    int bClipTime;
    TSkeleton* pModel;
    f32* pBallPos;
    Player* pPlayer;
    TIKSkeleton* pSkel;
    TSkeletonAnimation* pOldClip;
    TSkeletonAnimation* pClip;
    f32 fY;

    pPlayer = &gPlayers[pChar->nPlayer];
    pModel = pChar->pSkeleton;
    bResetPos = pChar->uCharFlags & CHARACTER_RESET_POS;
    bInitIK = pChar->uCharFlags & CHARACTER_INIT_IK;
    bClipTime = pChar->uCharFlags & CHARACTER_POSE_AT_HIT;
    pBallPos = Player_GetBallPos(pChar->nPlayer);
    Character_SetPosition(pChar, pBallPos, 0);
    pChar->uCharFlags &= ~(CHARACTER_POSE_AT_HIT | CHARACTER_RESET_POS | CHARACTER_INIT_IK |
                           CHARACTER_SETUP_FOR_SHOT);
    // fake match: nTrackBytes is compared unsigned here
    if (pChar->pNeverSet != NULL && (u32)pChar->pNeverSet->nTrackBytes == 6 &&
        pChar->nClipKey == CLIPKEY_DRIVE) {
        pChar->nClipKey = CLIPKEY_UNUSED2;
    }
    LLMath_Subtract(pPlayer->targetPos, pBallPos, vDir);
    vDir[1] = 0.0f;
    Character_SetOrientationVec(pChar, vDir, 0.0f);
    Quat_Copy(pModel->pBones[0].qLocalRot, pModel->pPoses[0].qRot);
    Quat_Copy(pModel->pBones[0].vLocalPos, pModel->pPoses[0].vPos);
    Quat_QuatToMatrix(pModel->pPoses[0].qRot, pModel->pMatrices[0]);
    Vec4_CopyPoint(pModel->pPoses[0].vPos, pModel->pMatrices[0][3]);
    if (bInitIK && (pSkel = pChar->pSkeleton->pIKSkeleton) != NULL) {
        pOldClip = pChar->pCurClip;
        SKEL_GetBoneIDIndex(pChar->pSkeleton, SKEL_BONE_ROOT);  // the results are not used
        SKEL_GetBoneIDIndex(pChar->pSkeleton, SKEL_BONE_IGDRIVER);
        pClip = Character_PickClip(pChar, IGSKA_SWING, pChar->nEmotion, NULL);
        if (pClip->pSwingProfile == NULL) {
            SKEL_ResetIKSkeleton(pSkel);
            SKEL_SetIKSolutionWeight(pChar->pSkeleton->pIKSkeleton, 0.0f);
            pChar->pSkeleton->pIKSkeleton->fIKBlendLeft = 0.0f;
            return;
        }
        if (pSkel->pClip != pClip) {
            pSkel->pClip = pClip;
            SKA_SetLeftHanded(pChar->pSkeleton->bLeftHanded);
            if (bClipTime) {
                SKA_Update(pChar, pClip, &pSkel->pose, NULL, pClip->pTags[SKATAG_BALL_HIT].fTime);
            } else {
                SKA_Update(pChar, pClip, &pSkel->pose, NULL, 0.0f);
            }
        }
        Character_UpdateClubAttachment(pChar, pSkel->pClip);
        LLMath_Scale(-gClubStanceOffsets[pChar->nClubClass][0], pChar->pSkeleton->pMatrices[0][0], vOffsetX);
        LLMath_Scale(-gClubStanceOffsets[pChar->nClubClass][2], pChar->pSkeleton->pMatrices[0][2], vOffsetZ);
        if (pChar->pSkeleton->bLeftHanded) {
            vOffsetZ[0] = -vOffsetZ[0];
            vOffsetZ[2] = -vOffsetZ[2];
        }
        LLMath_Add(vOffsetX, pChar->pSkeleton->pBones[0].vLocalPos, pChar->pSkeleton->pBones[0].vLocalPos);
        LLMath_Add(vOffsetZ, pChar->pSkeleton->pBones[0].vLocalPos, pChar->pSkeleton->pBones[0].vLocalPos);
        Quat_Copy(pModel->pBones[0].vLocalPos, pModel->pPoses[0].vPos);
        Vec4_CopyPoint(pModel->pPoses[0].vPos, pModel->pMatrices[0][3]);
        SKEL_ResetIKSkeleton(pSkel);
        if (pChar->pClubSet != NULL) {
            pSkel->pose.aBones[pChar->nClubHeadBone].vPos[1]
                    = pChar->pClubSet->aHeadHeights[pChar->nClubClass];
        }
        SKEL_UpdateState(pChar->pSkeleton, &pSkel->pose, 1);
        Character_UpdateTestPoints(pChar);
        if (bResetPos) {
            pChar->nFootPointStart = -1;
            Character_UpdateFeetTerrainInfo(pChar, 1);
        }
        fY = pChar->pSkeleton->pBones[0].vLocalPos[1];
        Character_PlaceFeetOnGround(pChar);
        fY = pChar->pSkeleton->pBones[0].vLocalPos[1] - fY;
        SKEL_TranslateIKChainY(pChar->pSkeleton, &pChar->pSkeleton->pIKSkeleton->pChains[0], fY);
        SKEL_TranslateIKChainY(pChar->pSkeleton, &pChar->pSkeleton->pIKSkeleton->pChains[1], fY);
        LLMath_Add(gPlayers[pChar->nPlayer].ball.vPos, vOffsetX, vPos);
        LLMath_Add(vPos, vOffsetZ, vPos);
        vPos[1] += gClubStanceOffsets[pChar->nClubClass][1];
        SKEL_InitIKSkeleton(pChar, vPos, bResetPos);
        pChar->pSkeleton->pIKSkeleton->nUnreadClipKey = pChar->nClipKey;
        pChar->pSkeleton->pIKSkeleton->nUnreadClubClass = pChar->nClubClass;
        if (((pChar->nCurState == CHARANIM_ADDRESS || pChar->nTargetState == CHARANIM_ADDRESS) &&
             CharacterState_IsNotFidgeting(pChar)) ||
            pChar->nCurState == CHARANIM_DOWNSWING) {
            SKEL_SetIKSolutionWeight(pChar->pSkeleton->pIKSkeleton, 1.0f);
        } else {
            SKEL_SetIKSolutionWeight(pChar->pSkeleton->pIKSkeleton, 0.0f);
        }
        if (pOldClip != NULL) {
            Character_UpdateClubAttachment(pChar, pOldClip);
        }
    }
    if (pChar->pSkeleton->pIKSkeleton != NULL) {
        pChar->pSkeleton->pIKSkeleton->fIKBlendLeft = 0.0f;
    }
}

// The in-game 'CLB ' (club models) stream handler: unless a club skin set is loaded already
// (gClubSkinSets[0]), makes one from the object (Character_CreateClubSkinSet), and in split screen a
// second one for the second view (gClubSkinSets[1], else NULL). The object is freed either way.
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

// The front end's 'CLB ' stream handler: as Character_ClubStreamCallbackIG, with one set only.
static void Character_ClubStreamCallbackFE(TStreamData* pObject) {
    if (gClubSkinSets[0] == NULL) {
        gClubSkinSets[0] = Character_CreateClubSkinSet(pObject->pData);
        gClubSkinSets[1] = NULL;
    }
    Circular_MemFreeFunc(pObject);
}

// Registers Character_ClubStreamCallbackIG for 'CLB ' objects (the stream manager's in-game list).
void Character_RegisterClubStreamClientIG(void) {
    Stream_RegisterLoadChunkCallback('CLB ', Character_ClubStreamCallbackIG);
}

void Character_RegisterClubStreamClientFE(void) {
    Stream_RegisterLoadChunkCallback('CLB ', Character_ClubStreamCallbackFE);
}

void Character_UnregisterClubStreamClient(void) {
    Stream_UnregisterLoadChunkCallback('CLB ');
}

// The in-game 'CHR ' (golfer model) stream handler: for every player whose golfer has this model
// (the object's id) and who has no character yet, makes one (Character_CreateFromMem, with texture
// set i in split screen, else 0, and the player's saved look), texture lookups kept meanwhile to the
// banks with the player's reference ID (TG_vSetCurrentReferenceID). A golfer with a body skin is
// dressed (Character_SetClubsAndClothes), its seven skins (the body, then the club set's six) listed
// and their textures loaded. The object is freed.
static void Character_GolferStreamCallbackIG(TStreamData* pObject) {
    u32 uModel = pObject->uId;
    int i;
    int nSet;
    int nGolferModel;
    TCharacter* pChar;

    TG_vEnableReferenceIDManagement(1);
    for (i = 0; i < gSession.nNumPlayers; i++) {
        nGolferModel = Character_GetGolferModelID(i);
        if (nGolferModel == uModel && gViewSlots[i].pChar == NULL) {
            TG_vSetCurrentReferenceID(i);
            nSet = gSession.nSplitScreen ? i : 0;
            gViewSlots[i].pChar =
                Character_Add(Character_CreateFromMem(pObject->pData, 0, nSet, uModel,
                                                      Character_IsCrAPGolfer(i), &gpSaveData[i].choices));
            if (gViewSlots[i].pChar->pSkin != NULL && Character_IsHuman(gViewSlots[i].pChar)) {
                Character_SetClubsAndClothes(gViewSlots[i].pChar, i);
            }
            if (gViewSlots[i].pChar->pSkin != NULL && Character_IsHuman(gViewSlots[i].pChar)) {
                pChar = gViewSlots[i].pChar;
                pChar->apSkins[0] = pChar->pSkin;
                pChar->apSkins[1] = pChar->pClubSet->apSkins[CLUBCLASS_DRIVER];
                pChar->apSkins[2] = pChar->pClubSet->apSkins[CLUBCLASS_FAIRWAY_WOOD];
                pChar->apSkins[3] = pChar->pClubSet->apSkins[CLUBCLASS_PUTTER];
                pChar->apSkins[4] = pChar->pClubSet->apSkins[CLUBCLASS_IRON_3];
                pChar->apSkins[5] = pChar->pClubSet->apSkins[CLUBCLASS_IRON_7];
                pChar->apSkins[6] = pChar->pClubSet->apSkins[CLUBCLASS_WEDGE];
                pChar->nSkins = 1 + CLUBCLASS_NUM;
                Character_LoadTextures(pChar, pChar->apSkins, pChar->nSkins);
            }
        }
    }
    TG_vEnableReferenceIDManagement(0);
    Circular_MemFreeFunc(pObject);
}

// Registers Character_GolferStreamCallbackIG for 'CHR ' objects (the stream manager's in-game list).
void Character_RegisterGolferStreamClientIG(void) {
    Stream_RegisterLoadChunkCallback('CHR ', Character_GolferStreamCallbackIG);
}

// The front end's 'CHR ' stream handler, for the golfer the create-a-player menu is loading
// (gpCrAPState->pLoadingGolfer): the UI file is parked in ARAM so its buffer can take a copy of the
// object (header and data), and the object is freed; the character is made from the copy (the static
// heap counting what it takes) and its textures loaded, then the UI file is brought back. The
// character is placed at gFEGolferPos facing fFacing, given the profile's created-golfer look for
// the created golfers' models (Character_ApplyCrAPSettings), set to club class 5 (the wedges) and its
// first clip. When it is still the golfer the menu wants (pLoadingGolfer->nGolferId is
// nStreamingGolferId), its body and six club skins are listed on it (created golfers with one texture
// pool entry get two) and it takes its pool entries.
static void Character_GolferStreamCallbackFE(TStreamData* pObject) {
    TStreamData* pCopy;
    TCharacter* pChar;
    TSkeletonAnimation* pClip;

    Circular_ClearMemorySizeRecorder();
    Circular_StartMemorySizeRecorder();
    UI_ParkFileInAram();
    pCopy = UI_GetFileBuffer();
    Mem_cpy(pCopy, pObject, pObject->uSize + 0x80);
    Circular_MemFreeFunc(pObject);
    pCopy->pData = (u8*)pCopy + 0x80;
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
        pChar = gpCrAPState->pLoadingGolfer->pChar;
        pChar->nSkins = 1 + CLUBCLASS_NUM;
        pChar->apSkins[0] = pChar->pSkin;
        pChar->apSkins[1] = pChar->pClubSet->apSkins[CLUBCLASS_DRIVER];
        pChar->apSkins[2] = pChar->pClubSet->apSkins[CLUBCLASS_FAIRWAY_WOOD];
        pChar->apSkins[3] = pChar->pClubSet->apSkins[CLUBCLASS_PUTTER];
        pChar->apSkins[4] = pChar->pClubSet->apSkins[CLUBCLASS_IRON_3];
        pChar->apSkins[5] = pChar->pClubSet->apSkins[CLUBCLASS_IRON_7];
        pChar->apSkins[6] = pChar->pClubSet->apSkins[CLUBCLASS_WEDGE];
        if ((pChar->nGolferId == CREATED_GOLFER_MODEL_MALE || pChar->nGolferId == CREATED_GOLFER_MODEL_FEMALE)
            && pChar->nDynTex == 1) {
            pChar->nDynTex = 2;
        }
        CharacterTex_TakePoolEntries(pChar);
    }
}

void Character_RegisterGolferStreamClientFE(void) {
    Stream_RegisterLoadChunkCallback('CHR ', Character_GolferStreamCallbackFE);
}

void Character_UnregisterGolferStreamClient(void) {
    Stream_UnregisterLoadChunkCallback('CHR ');
}

// Draws the shadow of every skeletal object (a character with no player, nPlayer 1000, from a
// 'SKLO' object, such as the flag) that is neither CHARACTER_HIDDEN nor CHARACTER_NOT_DRAWN and whose
// shadow is in view (nShadowClipResult not CLIP_OUT_OF_VIEW): into the shadow texture
// (Shadow_DrawCharacterIntoTexture) and onto the ground (Shadow_DrawOnGround). gomainloop calls it in
// single view only.
void SkeletalObject_RenderShadowsAll(void) {
    int i;

    for (i = 0; i < gNumCharacters; i++) {
        if (gCharacters[i]->nPlayer == 1000 && gCharacters[i]->nShadowClipResult != CLIP_OUT_OF_VIEW &&
            !(gCharacters[i]->uCharFlags & (CHARACTER_NOT_DRAWN | CHARACTER_HIDDEN))) {
            Shadow_DrawCharacterIntoTexture(gCharacters[i], SHADOW_MESH_OBJECTS, 0);
            Shadow_DrawOnGround(gCharacters[i], SHADOW_MESH_OBJECTS, 0);
        }
    }
}

// The skeletal object (a character with no player, nPlayer 1000) built from the 'SKLO' object with
// this id, or NULL.
TCharacter* SkeletalObject_FindObject(int nId) {
    int i;
    for (i = 0; i < gNumCharacters; i++) {
        if (gCharacters[i]->nPlayer == 1000 && gCharacters[i]->uId == nId) {
            return gCharacters[i];
        }
    }
    return NULL;
}

// Run Character_ClipTest on every character with no player (the 'SKLO' ones).
void SkeletalObject_ClipTestAll(void) {
    int i;
    for (i = 0; i < gNumCharacters; i++) {
        if (gCharacters[i]->nPlayer == 1000) {
            Character_ClipTest(gCharacters[i], 1000);
        }
    }
}

// The 'SKLO' handler: a character built from the object with no player (1000), keyed by the
// object's id.
static void SkeletalObject_StreamCallback(TStreamData* pObject) {
    TCharacter* pChar =
        Character_Add(Character_CreateFromMem(pObject->pData, 0, 0, pObject->uId, 0, NULL));
    pChar->nPlayer = 1000;
    pChar->uId     = pObject->uId;
    Circular_MemFreeFunc(pObject);
}

void SkeletalObject_RegisterStreamClient(void) {
    Stream_RegisterLoadChunkCallback('SKLO', SkeletalObject_StreamCallback);
}

void SkeletalObject_UnregisterStreamClient(void) {
    Stream_UnregisterLoadChunkCallback('SKLO');
}

// Dresses the character of player slot nSlot: its club skins (in game type 3 the created golfers' models get
// the profile's created golfer's look; otherwise its own look when Character_IsCrAPGolfer says
// so), then the "shirt" set (only when Character_IsCrAPGolfer says no) and the "glove" set, as
// "shirt<n>" / "glove<n>" with n from the slot's profile (no number when it is 0 or less).
void Character_SetClubsAndClothes(TCharacter* pChar, int nSlot) {
    char szName[32];

    if (gSession.nGameType == GAMESTATE_FE_RUN) {
        if (pChar->nGolferId == CREATED_GOLFER_MODEL_MALE
            || pChar->nGolferId == CREATED_GOLFER_MODEL_FEMALE) {
            Character_SetClubStatesForCharacter(pChar, nSlot, &FE_GetCurrentProfile()->choices);
        } else {
            Character_SetClubStatesForCharacter(pChar, nSlot, NULL);
        }
    } else if (Character_IsCrAPGolfer(nSlot)) {
        Character_SetClubStatesForCharacter(pChar, nSlot, pChar->pChoices);
    } else {
        Character_SetClubStatesForCharacter(pChar, nSlot, NULL);
    }
    if (!Character_IsCrAPGolfer(nSlot)) {
        sprintf(szName, "%s", "shirt");
        if (gSession.aCharacterStyles[nSlot].nShirt > 0) {
            sprintf(szName, "%s%d", szName, gSession.aCharacterStyles[nSlot].nShirt);
        }
        SkinPart_ChooseBodySetByName(pChar, "shirt", szName, NULL);
    }
    sprintf(szName, "%s", "glove");
    if (gSession.aCharacterStyles[nSlot].nGlove > 0) {
        sprintf(szName, "%s%d", szName, gSession.aCharacterStyles[nSlot].nGlove);
    }
    SkinPart_ChooseBodySetByName(pChar, "glove", szName, NULL);
}

// Asks for the create-a-player menu's golfer to be dressed again (gSession.bClothesUpdateFE[n];
// Character_UpdateClothesFE does it). FE_CrAPDB calls it when an asset or logo is turned on or off.
void Character_RequestClothesUpdateFE(int n) {
    gSession.bClothesUpdateFE[n] = 1;
}

// Each frame in the create-a-player mode (game type 3): for every flag
// Character_RequestClothesUpdateFE set, once the shown golfer (gpCrAPState->pShown) is ready
// (bLoaded), the menu golfer's state machine is not in its texture-swap state and no swap is under way
// (FE_IsTextureSwapDone), the flag is cleared and the running state interrupted for that state, which
// dresses the shown golfer again and swaps its textures (FE_StreamFunc_SwapTexturesInit).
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

// Asks for player n's golfer to be dressed again (gSession.bClothesUpdateIG[n];
// Character_UpdateClothesIG does it).
static void Character_RequestClothesUpdateIG(int n) {
    gSession.bClothesUpdateIG[n] = 1;
}

// Each frame in game (gomainloop, outside game types 1 and 3): every player
// Character_RequestClothesUpdateIG flagged has its golfer dressed again once the GPU is idle
// (DL_vWaitForEndOfDrawing, Character_SetClubsAndClothes), its skin choices copied from
// SKINCHOICE_LOADED to SKINCHOICE_DRAWN (Character_CopySkinChoices1To0) and its skins' materials set up
// again for its current dynamic texture (SkinPart_SetupMaterials); the flag is cleared.
void Character_UpdateClothesIG(void) {
    int j;
    TCharacter* pChar;
    int i;

    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        if (gSession.bClothesUpdateIG[i]) {
            DL_vWaitForEndOfDrawing();
            pChar = gPlayers[i].pCharacterAnim;
            Character_SetClubsAndClothes(pChar, i);
            Character_CopySkinChoices1To0(pChar);
            for (j = 0; j < pChar->nSkins; j++) {
                SkinPart_SetupMaterials(pChar->apSkins[j], pChar->apDynTex[pChar->nCurDynTex]);
            }
            gSession.bClothesUpdateIG[i] = 0;
        }
    }
}

// Puts a golfer to sleep at the end of its turn (GM_EndOfGolferTurn): its animation blending reset
// (Character_ResetBlenders), the shot set-up flags dropped (CHARACTER_POSE_AT_HIT stays), and
// CHARACTER_NOT_DRAWN set, so neither it nor its shadow is drawn until Character_PrepareForRendering
// wakes it.
void Character_Sleep(TCharacter* pChar) {
    Character_ResetBlenders(pChar);
    pChar->uCharFlags = pChar->uCharFlags & ~(CHARACTER_RESET_POS | CHARACTER_INIT_IK |
                                              CHARACTER_SETUP_FOR_SHOT);
    pChar->uCharFlags = pChar->uCharFlags | CHARACTER_NOT_DRAWN;
}

// Resets the character's animation blending: each of its two blend trees (blend, morphBlend) is
// given back and rebuilt as one empty node mixing its children with SKABlender_BlendLinear at
// weight 0.5 (SKABLENDFORMAT_SKELETON for the first, SKABLENDFORMAT_MORPHS for the second), both
// animation players are set back to animation 0 at time 0, and the animation state
// (nMorphTargetState, nMorphCurState, nTargetState, nCurState, uSKAFlags, uMorphFlags) is cleared.
static void Character_ResetBlenders(TCharacter* pChar) {
    TSKABlendData* pNode;

    pNode = &pChar->blend;
    SKABlendData_Shutdown(&pNode, 0);
    SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, SKABLENDFORMAT_SKELETON, SKABlender_BlendLinear, 0);
    SKABlender_SetBlender(pNode, SKABlender_BlendLinear, 0.5f);
    pNode = &pChar->morphBlend;
    SKABlendData_Shutdown(&pNode, 0);
    SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, SKABLENDFORMAT_MORPHS, SKABlender_BlendLinear, 1);
    SKABlender_SetBlender(pNode, SKABlender_BlendLinear, 0.5f);
    CharacterState_SetTransition(&pChar->morphAnim, CHARMORPH_NONE, 0.0f);
    pChar->nMorphTargetState = CHARMORPH_NONE;
    pChar->nMorphCurState = CHARMORPH_NONE;
    CharacterState_SetTransition(&pChar->anim, CHARANIM_NONE, 0.0f);
    pChar->nTargetState = CHARANIM_NONE;
    pChar->nCurState = CHARANIM_NONE;
    pChar->uSKAFlags = 0;
    pChar->uMorphFlags = 0;
}

// Wakes the player's golfer for its turn (stateFunc's PreShot, InitialFlyBy and PlaceBall):
// CHARACTER_NOT_DRAWN cleared so it is drawn again (Character_Sleep set it), its body skin made the
// only one with render data in single view (CharacterSkin_LoadOnlyPlayer) and its textures streamed
// (CharacterTex_StartStreamingPlayers). In single view, when it is not the golfer last prepared
// (gCharTexStreamedPlayer), it is also flagged to be dressed again
// (Character_RequestClothesUpdateIG).
void Character_PrepareForRendering(int nPlayer) {
    gPlayers[nPlayer].pCharacterAnim->uCharFlags &= ~CHARACTER_NOT_DRAWN;
    CharacterSkin_LoadOnlyPlayer(nPlayer);
    CharacterTex_StartStreamingPlayers(nPlayer);
    if (!gSession.nSplitScreen && gCharTexStreamedPlayer != nPlayer) {
        Character_RequestClothesUpdateIG(nPlayer);
        gCharTexStreamedPlayer = nPlayer;
    }
}

// Where the ball sits in the golfer's fingers (pPos): the index finger bone's position
// (SKEL_BONE_RI2; the left hand's for a left-hander, Character_GetBoneMatrixSwapIfLefty) moved 0.05 against
// the bone's x axis (along it for a left-hander).
void Character_GetBallOnFingerPosition(TCharacter* pChar, f32* pPos) {
    f32 (*pMtx)[4] = Character_GetBoneMatrixSwapIfLefty(pChar, SKEL_BONE_RI2);
    f32 vAxis[3];

    LLMath_CopyVec(pMtx[3], pPos);
    vec4flt_Copy3(pMtx[0], vAxis);
    LLMath_Normalize3(vAxis, vAxis);
    if (Character_IsLeftHanded(pChar)) {
        LLMath_AddScale3(pPos, vAxis, 0.05f, pPos);
    } else {
        LLMath_AddScale3(pPos, vAxis, -0.05f, pPos);
    }
}

// Where the tee held in the golfer's hand goes (pPos) and its rotation (pAngles, three Euler angles
// in radians; stateFunc's PreShot update places the tee with them): the index finger bone's
// position (the left hand's for a left-hander) moved 0.000625 along the bone's x axis
// (against it for a left-hander), and the wrist bone's pose (SKEL_GetBoneIDSwapIfLefty) as
// angles (Quat_ExtractEulerAngles), the second turned 30 degrees more. Nothing without a character
// or model.
void Character_GetTeeInHandPositionAndRot(TCharacter* pChar, f32* pPos, f32* pAngles) {
    f32 (*pMtx)[4];
    f32 vAxis[3];

    if (pChar != NULL && pChar->pSkeleton != NULL) {
        pMtx = Character_GetBoneMatrixSwapIfLefty(pChar, SKEL_BONE_RI2);
        LLMath_CopyVec(pMtx[3], pPos);
        vec4flt_Copy3(pMtx[0], vAxis);
        LLMath_Normalize3(vAxis, vAxis);
        if (Character_IsLeftHanded(pChar)) {
            LLMath_AddScale3(pPos, vAxis, -0.000625f, pPos);
        } else {
            LLMath_AddScale3(pPos, vAxis, 0.000625f, pPos);
        }
        Quat_ExtractEulerAngles(pChar->pSkeleton->pPoses[SKEL_GetBoneIDSwapIfLefty(pChar->pSkeleton,
                                                                                   SKEL_BONE_RWRST)].qRot,
                                &pAngles[0], &pAngles[1], &pAngles[2]);
        pAngles[1] += 30.0f / 180.0f * PI;
    }
}

// Where the golfer will stand when its current clip ends (pOut): the clip's end offset (vEndOffset)
// through bone id 0's matrix; without a clip, bone id 0's position. GM_ShowPostShotAnimation checks
// the ground there.
void Character_GetEndOfAnimationPosition(TCharacter* pChar, f32* pOut) {
    Vec4 vPos;
    f32 (*pMtx)[4];

    if (pChar->pCurClip != NULL) {
        SKEL_GetBoneIDIndex(pChar->pSkeleton, SKEL_BONE_ROOT);  // the result is not used
        pMtx = Character_GetBoneMatrix(pChar, SKEL_BONE_ORIGIN);
        vec4flt_Copy3(pChar->pCurClip->vEndOffset, &vPos.x);
        vPos.w = 1.0f;
        LLMath_mat44fltMultiply(pMtx, &vPos, (Vec4*)pOut);
        return;
    }
    Character_GetBonePos(pChar, SKEL_BONE_ORIGIN, pOut);
}

// Forgets the frames the character has decoded from its clips (aExpandedFrames), so the next pose
// decodes its frames again; AnimStream calls it when it hands out the player's streamed clip data.
// The buffers' memory is kept.
void Character_ClearKeyFrameBuffers(TCharacter* pChar) {
    int i;
    for (i = 0; i < CHARACTER_NUM_EXPANDED_FRAMES; i++) {
        pChar->aExpandedFrames[i].nFrame = -1;
        pChar->aExpandedFrames[i].pClip = NULL;
        pChar->aExpandedFrames[i].pFixedRots = NULL;
        pChar->aExpandedFrames[i].p8BitRots = NULL;
        pChar->aExpandedFrames[i].p16BitRots = NULL;
    }
}

// 1 when the golfer's current clip animates the ball bone (SKEL_BONE_GBALL1): the model has that bone
// and the clip's track count (nTracks) reaches past its index. Its callers then put the ball at that
// bone (stateFunc's ball removal, the create-a-player golfer's ball in hand).
u8 Character_IsHoldingBall(TCharacter* pChar) {
    if (pChar->pCurClip != NULL && SKEL_GetBoneIDIndex(pChar->pSkeleton, SKEL_BONE_GBALL1) != SKEL_NO_BONE &&
        pChar->pCurClip->nTracks > SKEL_GetBoneIDIndex(pChar->pSkeleton, SKEL_BONE_GBALL1)) {
        return 1;
    }
    return 0;
}

// Gives the character a created golfer's look from pChoices: its skins' choices
// (SkinPart_ApplyBodyChoices), its 26 body sliders (aSliders) and its handedness (bLeftHanded non-zero:
// left-handed, the model's bLeftHanded), the handedness except in the create-a-player mode (game
// type 3) off CRAP_SCREEN_DIMMABLE and CRAP_SCREEN_NO_RELOAD; then the skeleton is set up again
// from the model (Character_SetSkeleton).
void Character_ApplyCrAPSettings(TCharacter* pChar, SkinChoices* pChoices) {
    SkinPart_ApplyBodyChoices(pChar, pChoices);
    CharSlider_UpdateCharacterBasedOnSliderValues(pChar->pSliderDefs, pChar->pSkeleton, pChar->pSkin,
                                                  CRAP_NUM_SLIDERS, pChoices->aSliders,
                                                  &pChar->morphBlend);
    if (gSession.nGameType != GAMESTATE_FE_RUN || gpCrAPState->nScreenKind == CRAP_SCREEN_DIMMABLE
        || gpCrAPState->nScreenKind == CRAP_SCREEN_NO_RELOAD) {
        if (pChoices->bLeftHanded == 0) {
            Character_SetLeftHanded(pChar, 0);
        } else {
            Character_SetLeftHanded(pChar, 1);
        }
    }
    Character_SetSkeleton(pChar, pChar->pSkeleton);
}

// Byte-swaps the character file's texture table in place (nBytes of 0x50-byte TX_STextureGroupTexture
// rows), once: TX_TEXTURE_SWAPPED on the first row marks it done. In each row the 8-byte name stays; the
// four level records (a 4-byte field, four 2-byte ones), nWidth, nHeight, nPalette and nGXObj are swapped,
// the nine single bytes after them stay and the last seven bytes are reversed as one field. A GX_TF_I4
// row with the same name as the row before, a TX_TEXTURE_PAIRED one, is marked as paired too.
static void Character_SwapTexEntries(u8* pData, int nBytes) {
    SwapField aRecord[5] = { { 4, 4 }, { 2, 2 }, { 2, 2 }, { 2, 2 }, { 2, 2 } };
    SwapField aTail[14] = { { 2, 2 }, { 2, 2 }, { 2, 2 }, { 2, 2 }, { 1, 1 }, { 1, 1 }, { 1, 1 },
                            { 1, 1 }, { 1, 1 }, { 1, 1 }, { 1, 1 }, { 1, 1 }, { 1, 1 }, { 7, 7 } };
    char szName[64];
    void* pSrc;
    void* pDst;
    TX_STextureGroupTexture* pEntry;
    int nEntries;
    int i;
    int j;

    if (!(((TX_STextureGroupTexture*)pData)->uFlags & TX_TEXTURE_SWAPPED)) {
        pEntry = (TX_STextureGroupTexture*)pData;
        nEntries = nBytes / (int)sizeof(TX_STextureGroupTexture);
        for (i = 0; i < nEntries; i++) {
            pDst = pEntry;
            pSrc = pEntry;
            pData = (u8*)pEntry->aMips;
            for (j = 0; j < 4; j++) {
                pDst = pData;
                pSrc = pData;
                ByteSwap_Records(&pSrc, &pDst, aRecord, 5, 1);
                pData += 12;
            }
            pDst = pData;
            pSrc = pData;
            ByteSwap_Records(&pSrc, &pDst, aTail, 14, 1);
            if (pEntry->nFormat == 0) {
                SKA_UnpackName(&pEntry->uName, szName);
                if (i != 0 && pEntry->uName == pEntry[-1].uName && (pEntry[-1].uFlags & TX_TEXTURE_PAIRED)) {
                    pEntry->uFlags |= TX_TEXTURE_PAIRED;
                }
            }
            pEntry->uFlags |= TX_TEXTURE_SWAPPED;
            pEntry++;
        }
    }
}

// Byte-swaps the character file's palette table in place (nBytes of 12-byte TX_STextureGroupCLUT rows): a
// 4-byte field, then four 2-byte ones.
static void Character_SwapTexPalettes(u8* pData, int nBytes) {
    SwapField aFormat[5] = { { 4, 4 }, { 2, 2 }, { 2, 2 }, { 2, 2 }, { 2, 2 } };
    void* pSrc;
    void* pDst;
    int i;

    for (i = 0; i < nBytes / 12; i++) {
        pDst = pData;
        pSrc = pData;
        ByteSwap_Records(&pSrc, &pDst, aFormat, 5, 1);
        pData += 12;
    }
}

// Dresses the character's six club skins (driver, fairway wood, putter, 3 and 7 irons, wedge: the
// gClubPartNames classes): from pChoices when given (SkinPart_ApplyClubChoices), else from the
// golfer's gGolferTable row found by its id nGolferId (row 7 itself for
// CREATED_GOLFER_MODEL_MALE in the demo set-up, SESSION_DEMO_SETUP), each class's part variant and its
// head, shaft and grip sets; then
// the clubs are mirrored for a left-handed golfer. In the front end (game type 3) a call while the
// menu's bClubStatesAllowed is clear only sets it (FE_SetClubStatesAllowed) and returns. nSlot is
// not used; nothing without a character or its club set.
static void Character_SetClubStatesForCharacter(TCharacter* pChar, int nSlot, SkinChoices* pChoices) {
    int nGolfer;
    u64 uName;
    u64 uVariant;

    if (pChar == NULL || pChar->pClubSet == NULL) return;
    if (gSession.nGameType == GAMESTATE_FE_RUN && !FE_GetClubStatesAllowed()) {
        FE_SetClubStatesAllowed(1);
        return;
    }
    if (pChoices == NULL) {
        nGolfer = GolferStats_GetStatIndexFromModelID(pChar->nGolferId);
        if ((gSession.uFlags & SESSION_DEMO_SETUP) && pChar->nGolferId == CREATED_GOLFER_MODEL_MALE) {
            nGolfer = 7;
        }
        if (nGolfer >= 0) {
            SKA_PackName(&uName, gClubPartNames[CLUBCLASS_DRIVER]);
            SkinPart_ChooseClubPartVariant(pChar, CLUBCLASS_DRIVER, uName,
                                           gGolferTable[nGolfer].aClubs[CLUBCLASS_DRIVER].uPart);
            SKA_PackName(&uName, gClubHeadSetNames[CLUBCLASS_DRIVER]);
            SKA_PackName(&uVariant, gClubHeadVariantNames[CLUBCLASS_DRIVER]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_DRIVER, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_DRIVER].uModel);
            SKA_PackName(&uName, gClubShaftSetNames[CLUBCLASS_DRIVER]);
            SKA_PackName(&uVariant, gClubShaftVariantNames[CLUBCLASS_DRIVER]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_DRIVER, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_DRIVER].uShaft);
            SKA_PackName(&uName, gClubGripSetNames[CLUBCLASS_DRIVER]);
            SKA_PackName(&uVariant, gClubGripVariantNames[CLUBCLASS_DRIVER]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_DRIVER, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_DRIVER].uGrip);

            SKA_PackName(&uName, gClubPartNames[CLUBCLASS_FAIRWAY_WOOD]);
            SkinPart_ChooseClubPartVariant(pChar, CLUBCLASS_FAIRWAY_WOOD, uName,
                                           gGolferTable[nGolfer].aClubs[CLUBCLASS_FAIRWAY_WOOD].uPart);
            SKA_PackName(&uName, gClubHeadSetNames[CLUBCLASS_FAIRWAY_WOOD]);
            SKA_PackName(&uVariant, gClubHeadVariantNames[CLUBCLASS_FAIRWAY_WOOD]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_FAIRWAY_WOOD, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_FAIRWAY_WOOD].uModel);
            SKA_PackName(&uName, gClubShaftSetNames[CLUBCLASS_FAIRWAY_WOOD]);
            SKA_PackName(&uVariant, gClubShaftVariantNames[CLUBCLASS_FAIRWAY_WOOD]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_FAIRWAY_WOOD, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_FAIRWAY_WOOD].uShaft);
            SKA_PackName(&uName, gClubGripSetNames[CLUBCLASS_FAIRWAY_WOOD]);
            SKA_PackName(&uVariant, gClubGripVariantNames[CLUBCLASS_FAIRWAY_WOOD]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_FAIRWAY_WOOD, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_FAIRWAY_WOOD].uGrip);

            SKA_PackName(&uName, gClubPartNames[CLUBCLASS_IRON_3]);
            SkinPart_ChooseClubPartVariant(pChar, CLUBCLASS_IRON_3, uName,
                                           gGolferTable[nGolfer].aIronPart[0]);
            SKA_PackName(&uName, gClubHeadSetNames[CLUBCLASS_IRON_3]);
            SKA_PackName(&uVariant, gClubHeadVariantNames[CLUBCLASS_IRON_3]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_IRON_3, uName, uVariant,
                                   gGolferTable[nGolfer].uIronModel);
            SKA_PackName(&uName, gClubShaftSetNames[CLUBCLASS_IRON_3]);
            SKA_PackName(&uVariant, gClubShaftVariantNames[CLUBCLASS_IRON_3]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_IRON_3, uName, uVariant,
                                   gGolferTable[nGolfer].uIronShaft);
            SKA_PackName(&uName, gClubGripSetNames[CLUBCLASS_IRON_3]);
            SKA_PackName(&uVariant, gClubGripVariantNames[CLUBCLASS_IRON_3]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_IRON_3, uName, uVariant, gGolferTable[nGolfer].uIronGrip);

            SKA_PackName(&uName, gClubPartNames[CLUBCLASS_IRON_7]);
            SkinPart_ChooseClubPartVariant(pChar, CLUBCLASS_IRON_7, uName,
                                           gGolferTable[nGolfer].aIronPart[1]);
            SKA_PackName(&uName, gClubHeadSetNames[CLUBCLASS_IRON_7]);
            SKA_PackName(&uVariant, gClubHeadVariantNames[CLUBCLASS_IRON_7]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_IRON_7, uName, uVariant,
                                   gGolferTable[nGolfer].uIronModel);
            SKA_PackName(&uName, gClubShaftSetNames[CLUBCLASS_IRON_7]);
            SKA_PackName(&uVariant, gClubShaftVariantNames[CLUBCLASS_IRON_7]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_IRON_7, uName, uVariant,
                                   gGolferTable[nGolfer].uIronShaft);
            SKA_PackName(&uName, gClubGripSetNames[CLUBCLASS_IRON_7]);
            SKA_PackName(&uVariant, gClubGripVariantNames[CLUBCLASS_IRON_7]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_IRON_7, uName, uVariant, gGolferTable[nGolfer].uIronGrip);

            SKA_PackName(&uName, gClubPartNames[CLUBCLASS_WEDGE]);
            SkinPart_ChooseClubPartVariant(pChar, CLUBCLASS_WEDGE, uName, gGolferTable[nGolfer].wedges.uPart);
            SKA_PackName(&uName, gClubHeadSetNames[CLUBCLASS_WEDGE]);
            SKA_PackName(&uVariant, gClubHeadVariantNames[CLUBCLASS_WEDGE]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_WEDGE, uName, uVariant,
                                   gGolferTable[nGolfer].wedges.uModel);
            SKA_PackName(&uName, gClubShaftSetNames[CLUBCLASS_WEDGE]);
            SKA_PackName(&uVariant, gClubShaftVariantNames[CLUBCLASS_WEDGE]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_WEDGE, uName, uVariant,
                                   gGolferTable[nGolfer].wedges.uShaft);
            SKA_PackName(&uName, gClubGripSetNames[CLUBCLASS_WEDGE]);
            SKA_PackName(&uVariant, gClubGripVariantNames[CLUBCLASS_WEDGE]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_WEDGE, uName, uVariant,
                                   gGolferTable[nGolfer].wedges.uGrip);

            SKA_PackName(&uName, gClubPartNames[CLUBCLASS_PUTTER]);
            SkinPart_ChooseClubPartVariant(pChar, CLUBCLASS_PUTTER, uName,
                                           gGolferTable[nGolfer].aClubs[CLUBCLASS_PUTTER].uPart);
            SKA_PackName(&uName, gClubHeadSetNames[CLUBCLASS_PUTTER]);
            SKA_PackName(&uVariant, gClubHeadVariantNames[CLUBCLASS_PUTTER]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_PUTTER, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_PUTTER].uModel);
            SKA_PackName(&uName, gClubShaftSetNames[CLUBCLASS_PUTTER]);
            SKA_PackName(&uVariant, gClubShaftVariantNames[CLUBCLASS_PUTTER]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_PUTTER, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_PUTTER].uShaft);
            SKA_PackName(&uName, gClubGripSetNames[CLUBCLASS_PUTTER]);
            SKA_PackName(&uVariant, gClubGripVariantNames[CLUBCLASS_PUTTER]);
            SkinPart_ChooseClubSet(pChar, CLUBCLASS_PUTTER, uName, uVariant,
                                   gGolferTable[nGolfer].aClubs[CLUBCLASS_PUTTER].uGrip);
        }
    } else {
        SkinPart_ApplyClubChoices(pChar, pChoices);
    }
    SkinPart_SetClubsLeftHanded(pChar, Character_IsLeftHanded(pChar));
}

// Every frame in game type 6 (the main loop): each player whose pad holds Start, X and Y together
// (SpeedGolf_IsStartXYHeld) gets its golfer's animation back to normal speed (time scale 1), undoing a slowed
// or held animation such as the swing's hold at the top (0.008).
void Character_ResetTimeScalesOnCombo(void) {
    int i;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (SpeedGolf_IsStartXYHeld(i)) {
            SKATime_SetTimeScale(&gPlayers[i].pCharacterAnim->anim, 1.0f);
        }
    }
}

// Copies a quaternion (four floats; w is copied first).
void Quat_Copy(f32* pSrc, f32* pDst) {
    pDst[3] = pSrc[3];
    pDst[0] = pSrc[0];
    pDst[1] = pSrc[1];
    pDst[2] = pSrc[2];
}

// Copies the point pSrc (x, y, z) into the four-float pDst, with w = 1.
void Vec4_CopyPoint(f32* pSrc, f32* pDst) {
    pDst[0] = pSrc[0];
    pDst[1] = pSrc[1];
    pDst[2] = pSrc[2];
    pDst[3] = 1.0f;
}

// Sets every bit of a bit array of nBits bits.
void BitArray_FillArray(u32* aBits, u32 nBits) {
    u32 i;

    for (i = 0; i < (nBits + 31) >> 5; i++) {
        aBits[i] = 0xFFFFFFFF;
    }
}

// Clears every bit of a bit array of nBits bits.
void BitArray_ClearArray(u32* aBits, u32 nBits) {
    u32 i;

    for (i = 0; i < (nBits + 31) >> 5; i++) {
        aBits[i] = 0;
    }
}

u8 BitArray_TestBit(u32* aBits, u32 n) {
    return (aBits[n >> 5] & (1 << (n & 31))) != 0;
}

// True when the two bit arrays of nBits bits have any bit set in both.
u8 BitArray_Intersects(u32* aA, u32* aB, u32 nBits) {
    u32 i;
    for (i = 0; i < (nBits + 31) >> 5; i++) {
        if (aA[i] & aB[i]) {
            return 1;
        }
    }
    return 0;
}

void BitArray_SetBit(u32* aBits, u32 n) {
    aBits[n >> 5] |= 1 << (n & 31);
}

// Each bit of aOut is set where both aA and aB have it (bit arrays of nBits bits).
void BitArray_MergeArrayWithAnd(u32* aA, u32* aB, u32* aOut, u32 nBits) {
    u32 i;

    for (i = 0; i < (nBits + 31) >> 5; i++) {
        aOut[i] = aA[i] & aB[i];
    }
}

void BitArray_ClearBit(u32* aBits, u32 n) {
    aBits[n >> 5] &= ~(1 << (n & 31));
}

// A bone's position, by bone id.
void Character_GetBonePos(TCharacter* pChar, int nBone, f32* pPos) {
    Character_GetBonePos_FromIndex(pChar, SKEL_GetBoneIDIndex(pChar->pSkeleton, nBone), pPos);
}

// The position of the bone at index nBone of the model (row 3 of its matrix) into pPos; a character
// that is not a golfer (Character_IsHuman) gives index 1's instead. Nothing without a character.
static void Character_GetBonePos_FromIndex(TCharacter* pChar, int nBone, f32* pPos) {
    if (pChar != NULL) {
        if (Character_IsHuman(pChar) == 0) {
            nBone = 1;
        }
        LLMath_CopyVec(pChar->pSkeleton->pMatrices[nBone][3], pPos);
    }
}

// True for a golfer: a character playing from animation slot 0 or 1 (skalib's clip banks). For the
// other characters (the flagstick and the like) the bone getters give bone index 1's matrix
// whatever bone is asked for (Character_GetBoneMatrix_FromIndex).
u8 Character_IsHuman(TCharacter* pChar) {
    if (pChar->nSlot >= 0 && pChar->nSlot < ANIM_SLOT_OTHER) {
        return 1;
    }
    return 0;
}

// A bone's matrix by bone id; for a left-handed golfer the bone of the other side
// (SKEL_GetBoneIDSwapIfLefty).
f32 (*Character_GetBoneMatrixSwapIfLefty(TCharacter* pChar, int nBone))[4] {
    return Character_GetBoneMatrix_FromIndex(pChar, SKEL_GetBoneIDSwapIfLefty(pChar->pSkeleton, nBone));
}

// The matrix of the bone at index nBone of the model; a character that is not a golfer
// (Character_IsHuman) gives index 1's instead. NULL without a character.
f32 (*Character_GetBoneMatrix_FromIndex(TCharacter* pChar, int nBone))[4] {
    int n = nBone;
    if (pChar == NULL) {
        return NULL;
    }
    if (Character_IsHuman(pChar) == 0) {
        n = 1;
    }
    return pChar->pSkeleton->pMatrices[n];
}

// A bone's matrix, by bone id.
f32 (*Character_GetBoneMatrix(TCharacter* pChar, int nBone))[4] {
    return Character_GetBoneMatrix_FromIndex(pChar, SKEL_GetBoneIDIndex(pChar->pSkeleton, nBone));
}

// How far along the camera's view the character is still drawn: fMaxVisibleDist (200, or 100 for a
// non-golfer) over the lens's field-of-view scale, so farther when zoomed in, and half that when
// bSplitScreen. Past it Character_ClipTest marks the body out of view, and
// Character_UpdateAnimation stops animating a character that is not a golfer.
static f32 Character_ComputeMaxVisableDistance(TCharacter* pChar, int bSplitScreen) {
    if (bSplitScreen != 0) {
        return pChar->fMaxVisibleDist *
               (0.5f / CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera()));
    }
    return pChar->fMaxVisibleDist * (1.0f / CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera()));
}

// A bone's position by bone id; for a left-handed golfer the bone of the other side
// (SKEL_GetBoneIDSwapIfLefty).
static void Character_GetBonePosSwapIfLefty(TCharacter* pChar, int nBone, f32* pPos) {
    Character_GetBonePos_FromIndex(pChar, SKEL_GetBoneIDSwapIfLefty(pChar->pSkeleton, nBone), pPos);
}

// True for a left-handed golfer: its model is mirrored, and bone ids looked up through
// SKEL_GetBoneIDSwapIfLefty go through its second bone table.
u8 Character_IsLeftHanded(TCharacter* pChar) {
    return pChar->pSkeleton->bLeftHanded;
}

// How far along the camera's view the character's shadow is still drawn: fMaxShadowDist (100, or 50
// for a non-golfer) over the lens's field-of-view scale, and half that when bSplitScreen. Past it
// Character_ClipTest marks the shadow out of view.
static f32 Character_ComputeMaxVisableShadowDistance(TCharacter* pChar, int bSplitScreen) {
    if (bSplitScreen != 0) {
        return pChar->fMaxShadowDist *
               (0.5f / CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera()));
    }
    return pChar->fMaxShadowDist * (1.0f / CA_fGetCameraFieldOfViewRatio(RC_spGetCurrentRenderCtxCamera()));
}

f32 (*Character_GetRootMatrix(TCharacter* pChar))[4] {
    return Character_GetBoneMatrix(pChar, SKEL_BONE_ROOT);
}

// Character_ClipTest's answer for the character's shadow (a 3-unit sphere): 2 = out of view.
int Character_GetShadowClipResult(TCharacter* pChar) {
    return pChar->nShadowClipResult;
}

// Character_ClipTest's answer for the character's body (its bounding sphere): 2 = out of view.
int Character_GetClipResult(TCharacter* pChar) {
    return pChar->nClipResult;
}

// Makes the golfer left-handed (bLeftHanded 1) or right-handed; the callers set the skeleton again
// after it (Character_SetSkeleton).
void Character_SetLeftHanded(TCharacter* pChar, u8 bLeftHanded) {
    pChar->pSkeleton->bLeftHanded = bLeftHanded;
}

// The dot product of two 4-vectors.
static f32 LLMath_DotProduct(f32* pA, f32* pB) {
    return pA[0] * pB[0] + pA[1] * pB[1] + pA[2] * pB[2] + pA[3] * pB[3];
}

// A bone id's index in the model's skeleton (SKEL_NO_BONE: the model has no such bone).
// SKEL_GetBoneIDSwapIfLefty is the form that swaps sides for a left-hander.
int SKEL_GetBoneIDIndex(TSkeleton* pModel, int nBone) {
    return pModel->aBoneIndex[nBone];
}

// A bone id's index in the model's skeleton; while the model is left-handed (bLeftHanded) it goes
// through aSwapIndex to the bone of the other side, so right-hand bone ids find the left hand's bones.
int SKEL_GetBoneIDSwapIfLefty(TSkeleton* pModel, int nBone) {
    if (pModel->bLeftHanded) {
        return pModel->aSwapIndex[pModel->aBoneIndex[nBone]];
    }
    return pModel->aBoneIndex[nBone];
}

// a - b into out (three floats)
static asm void LLMath_Subtract3(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 1, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 1, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 1, 0
    blr
}

// in scaled by f into out (three floats)
asm void LLMath_Scale3(register f32 f, register f32* pIn, register f32* pOut) {
    nofralloc
    fmr      f2, f
    psq_l    f0, 0(pIn), 0, 0
    psq_l    f1, 8(pIn), 1, 0
    ps_muls0 f0, f0, f2
    ps_muls0 f1, f1, f2
    psq_st   f0, 0(pOut), 0, 0
    psq_st   f1, 8(pOut), 1, 0
    blr
}

// b + a into out (three floats)
static asm void LLMath_Add3(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 1, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 1, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 1, 0
    blr
}

// a x b into out; out's fourth float is set to 0.
asm void LLMath_CrossProduct3W0(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l      f0, 0(pA), 0, 0
    psq_l      f1, 4(pA), 0, 0
    psq_l      f3, 0(pB), 0, 0
    psq_l      f5, 4(pB), 0, 0
    ps_merge10 f2, f1, f0
    ps_merge10 f4, f3, f3
    ps_merge10 f3, f5, f3
    ps_mul     f4, f0, f4
    ps_mul     f0, f2, f5
    ps_merge11 f2, f4, f4
    ps_msub    f0, f1, f3, f0
    ps_sub     f4, f4, f2
    psq_st     f0, 0(pOut), 0, 0
    psq_st     f4, 8(pOut), 0, 0
    blr
}

// a - b into out (four floats)
static asm void LLMath_Subtract(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 0, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 0, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 0, 0
    blr
}

// b + a into out (four floats)
static asm void LLMath_Add(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 0, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 0, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 0, 0
    blr
}

// The lens's field-of-view scale, tan(fov / 2) / tan(30 degrees) (GoCamera.c): 1 for a 60-degree
// lens, smaller when zoomed in. Visibility and camera distances are scaled by it.
f32 CA_fGetCameraFieldOfViewRatio(CA_SCamera* pLens) {
    return pLens->fFovScale;
}

// The current render camera's lens.
CA_SCamera* RC_spGetCurrentRenderCtxCamera(void) {
    return RC_spGetRenderCtxCamera(*gppCurrentRenderCtx);
}

// The time into the clip of the given tag, 0 when the clip has none.
f32 SKA_GetTagTime(TSkeletonAnimation* pBlend, u64 tag) {
    int i;

    for (i = 0; i < pBlend->nTags; i++) {
        if (pBlend->pTags[i].uId == tag) {
            return pBlend->pTags[i].fTime;
        }
    }
    return 0.0f;
}

// Sets an animation player's time scale (TSKATime.fTimeScale): 1 plays at normal speed, the
// swing's hold at the top uses 0.008.
void SKATime_SetTimeScale(TSKATime* pTime, f32 fTimeScale) {
    pTime->fTimeScale = fTimeScale;
}

// Byte-swaps nCount records laid out as pFormat's nFields fields from *ppSrc to *ppDst; both
// pointers are left after the last record.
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

// Byte-swaps an animation library in place and links it: the header, the records after it, each
// record's entries after those, then each entry's data (each start rounded up to 4 bytes).
// *pnSize gets the library's size.
MtaLib* MtaLib_SwapAndLink(MtaLib* pArg, s32* pnSize) {
    MtaLib* pLib;
    SwapField aHeader[10] = {
        { 16, 1 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 2, 2 }, { 6, 1 },
        { 4, 4 },
    };
    SwapField aRecord[5] = {
        { 16, 1 }, { 16, 1 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
    };
    SwapField aEntry[11] = {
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
    MtaRecord* pRecord2;

    pSrc = pDst = pArg;
    ByteSwap_Records(&pSrc, &pDst, aHeader, 10, 1);
    pRecords = (MtaRecord*)(pArg + 1);
    pSrc = pDst = pRecords;
    ByteSwap_Records(&pSrc, &pDst, aRecord, 5, pArg->nRecords);
    pArg->pRecords = pRecords;
    nOffset = sizeof(MtaLib) + pArg->nRecords * sizeof(MtaRecord);
    // fake match: pLib is set in the loop's condition, to the same value every time
    for (i = 0; i < (pLib = (MtaLib*)(void*)pArg)->nRecords; i++) {
        pRecord = &pLib->pRecords[i];
        pSrc = pDst = (u8*)pLib + nOffset;
        ByteSwap_Records(&pSrc, &pDst, aEntry, 11, pRecord->nEntries);
        pRecord->pEntries = (MtaEntry*)((u8*)pLib + nOffset);
        nOffset += pRecord->nEntries * sizeof(MtaEntry);
    }
    for (i = 0; i < pLib->nRecords; i++) {
        pRecord2 = &pLib->pRecords[i];
        for (j = 0; j < pRecord2->nEntries; j++) {
            pEntry = &pRecord2->pEntries[j];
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
