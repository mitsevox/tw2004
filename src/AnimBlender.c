// AnimBlender.c: a character's animations, blended from one into the next. Its skeleton and its face each
// have a tree of the animations they are playing (TSKABlendData), and a player that moves the time on
// (TSKATime).

#include "character.h"
#include "charstate.h"
#include "golfer.h"

static int  SKABlender_FindOldestChannel(TSKABlendData* pNode, TSKABlendData*** pppOldest);
static int  SKABlender_GetCurrentChannel(TSKABlendData* pNode, f32 fTime);
static f32  SKABlender_GetStartTime(TSKABlendData* pNode);
static f32  SKATime_MapTime(f32 srcT, f32 currT, f32 startT, f32 endT);
static int  SKABlender_NumSKAsInBlender(TSKABlendData* pNode);
static f32  SKATime_CalcStep(TSKATime* pTime, f32 dt);

MemPoolPtr gpSKAChannelPool;
MemPoolPtr gpSKABlenderPool;
MemPoolPtr gpSKABlendDataPool;
MemPoolPtr gpSkelPosePool;
MemPoolPtr gpMorphPosePool;

// Creates the pools the trees are built from: small ones in the menus, which show few characters.
void AnimBlender_InitModule(void) {
    int numEntries;

    if (gSession.nGameType == GAMESTATE_FE_RUN || gSession.nGameType == GAMESTATE_FE_SETUP) {
        numEntries = 10;
    } else {
        numEntries = 50;
    }
    gpSKAChannelPool = CreateMemPool(numEntries, sizeof(TSKAChannel), MEMTYPE_LOW, 16);
    gpSKABlenderPool = CreateMemPool(numEntries, sizeof(TSKABlendData), MEMTYPE_LOW, 16);
    gpSKABlendDataPool = CreateMemPool(numEntries, sizeof(TSKABlendData) - sizeof(((TSKABlendData*)0)->u),
                                       MEMTYPE_LOW, 16);
    gpSkelPosePool = CreateMemPool(numEntries, sizeof(TSkeletonState), MEMTYPE_LOW, 16);
    gpMorphPosePool = CreateMemPool(numEntries, sizeof(SkelPose1), MEMTYPE_LOW, 16);
}

void AnimBlender_CloseModule(void) {
    if (gpSKAChannelPool != NULL) {
        DeleteMemPool(gpSKAChannelPool);
        gpSKAChannelPool = NULL;
    }
    if (gpSKABlenderPool != NULL) {
        DeleteMemPool(gpSKABlenderPool);
        gpSKABlenderPool = NULL;
    }
    if (gpSKABlendDataPool != NULL) {
        DeleteMemPool(gpSKABlendDataPool);
        gpSKABlendDataPool = NULL;
    }
    if (gpSkelPosePool != NULL) {
        DeleteMemPool(gpSkelPosePool);
        gpSkelPosePool = NULL;
    }
    if (gpMorphPosePool != NULL) {
        DeleteMemPool(gpMorphPosePool);
        gpMorphPosePool = NULL;
    }
}

// Sets up *ppNode as a node that plays nothing yet, with a pose of its own; pfnBlend is for a blender.
// When *ppNode is NULL the node comes from a pool. With bFreeASAP the tree gives the node back as soon as
// it has ended. When a pool is empty the node is left without a pose, or *ppNode NULL.
void SKABlendData_Init(TSKABlendData** ppNode, int nType, int nFormat, SKABlendFn pfnBlend,
                       int bFreeASAP) {
    TSKABlendData* pNode;
    s32 i;
    s32 j;

    if (ppNode == NULL) return;
    if (*ppNode == NULL) {
        switch (nType) {
        case SKABLENDTYPE_CHANNEL:
            *ppNode = AllocPoolMem(gpSKAChannelPool);
            break;
        case SKABLENDTYPE_BLENDER:
            *ppNode = AllocPoolMem(gpSKABlenderPool);
            break;
        default:
            *ppNode = AllocPoolMem(gpSKABlendDataPool);
            break;
        }
        if (*ppNode == NULL) return;
        (*ppNode)->bPooled = 1;
    } else {
        (*ppNode)->bPooled = 0;
    }
    (*ppNode)->nType = nType;
    (*ppNode)->nFormat = nFormat;
    (*ppNode)->bFreeASAP = bFreeASAP;
    (*ppNode)->fStart = (*ppNode)->fEnd = 0.0f;
    (*ppNode)->fWeight = 0.5f;
    if ((*ppNode)->nFormat == SKABLENDFORMAT_SKELETON) {
        (*ppNode)->pPose = AllocPoolMem(gpSkelPosePool);
        if ((*ppNode)->pPose == NULL) return;
        BitArray_ClearArray((*ppNode)->pPose->aRotBits, SKEL_MAX_BONES);
        BitArray_ClearArray((*ppNode)->pPose->aPosBits, SKEL_MAX_BONES);
        BitArray_FillArray((*ppNode)->pPose->aPosBlendBits, SKEL_MAX_BONES);
        BitArray_FillArray((*ppNode)->pPose->aRotBlendBits, SKEL_MAX_BONES);
    } else if ((*ppNode)->nFormat == SKABLENDFORMAT_MORPHS) {
        (*ppNode)->pPose = AllocPoolMem(gpMorphPosePool);
        if ((*ppNode)->pPose == NULL) return;
        BitArray_ClearArray(((SkelPose1*)(*ppNode)->pPose)->pose.aRotBits, SKEL_MAX_BONES);
        BitArray_ClearArray(((SkelPose1*)(*ppNode)->pPose)->pose.aPosBits, SKEL_MAX_BONES);
        BitArray_FillArray(((SkelPose1*)(*ppNode)->pPose)->pose.aPosBlendBits, SKEL_MAX_BONES);
        BitArray_FillArray(((SkelPose1*)(*ppNode)->pPose)->pose.aRotBlendBits, SKEL_MAX_BONES);
        for (i = 0; i < SKELPOSE_NUM_BLOCKS; i++) {
            BitArray_FillArray(((SkelPose1*)(*ppNode)->pPose)->aBlocks[i].aBits, SKELPOSE_NUM_MORPHS);
            for (j = 0; j < SKELPOSE_NUM_MORPHS; j++) {
                ((SkelPose1*)(*ppNode)->pPose)->aBlocks[i].aMorphWeights[j] = 0.0f;
            }
        }
    }
    pNode = *ppNode;
    if (pNode->nType == SKABLENDTYPE_CHANNEL) {
        pNode->u.channel.pAnim = NULL;
        ((TSKAChannel*)pNode)->nUnread = 0;
        pNode->u.channel.fFrom = pNode->u.channel.fTo = 0.0f;
    } else if (pNode->nType == SKABLENDTYPE_BLENDER) {
        pNode->u.blender.pfnBlend = pfnBlend;
        pNode->u.blender.apChild[0] = NULL;
        pNode->u.blender.apChild[1] = NULL;
    }
}

// Gives back the tree at *ppNode: every pose, every node that came from a pool (*ppNode is then NULL), and
// with bFreeAnims the animations its channels play.
void SKABlendData_Shutdown(TSKABlendData** ppNode, u8 bFreeAnims) {
    int i;

    if (ppNode == NULL) return;
    if (*ppNode == NULL) return;
    if ((*ppNode)->nFormat == SKABLENDFORMAT_SKELETON) {
        if ((*ppNode)->pPose != NULL) {
            ReturnPoolMem(gpSkelPosePool, (*ppNode)->pPose);
        }
    } else if ((*ppNode)->nFormat == SKABLENDFORMAT_MORPHS) {
        if ((*ppNode)->pPose != NULL) {
            ReturnPoolMem(gpMorphPosePool, (*ppNode)->pPose);
        }
    }
    (*ppNode)->pPose = NULL;
    if ((*ppNode)->nType == SKABLENDTYPE_BLENDER) {
        for (i = 0; i < SKABLENDER_NUM_CHILDREN; i++) {
            SKABlendData_Shutdown(&(*ppNode)->u.blender.apChild[i], bFreeAnims);
        }
    } else if ((*ppNode)->nType == SKABLENDTYPE_CHANNEL) {
        if ((*ppNode)->nFormat == SKABLENDFORMAT_SKELETON) {
            if (bFreeAnims) {
                SKA_Free((*ppNode)->u.channel.pAnim);
            }
        } else if ((*ppNode)->nFormat == SKABLENDFORMAT_MORPHS) {
            if (bFreeAnims) {
                MtaLib_Free((*ppNode)->u.channel.pAnim);
            }
        }
    }
    if ((*ppNode)->bPooled == 1) {
        switch ((*ppNode)->nType) {
        case SKABLENDTYPE_CHANNEL:
            ReturnPoolMem(gpSKAChannelPool, *ppNode);
            break;
        case SKABLENDTYPE_BLENDER:
            ReturnPoolMem(gpSKABlenderPool, *ppNode);
            break;
        default:
            ReturnPoolMem(gpSKABlendDataPool, *ppNode);
            break;
        }
        *ppNode = NULL;
    }
}

// Adds pNew to the blender *ppNode, to play as pInfo says, or without a pInfo from when the tree ends. A
// blender has room for two children: when it has both, they move into a new blender that is a copy of
// *ppNode, blend function and bFreeASAP too; the copy becomes its first child and pNew its second. pChar,
// when given, is who a new channel's pose starts out as.
void SKABlender_AddBlenderData(TCharacter* pChar, TSKABlendData* pNew, TSKABlendData** ppNode,
                               TSKABlendInfo* pInfo, SKABlendFn pfnBlend, int bFreeASAP) {
    s32 iFreeNode = 0;
    u8 bFree = 0;
    TSKABlendData* pNewBlend = NULL;
    s32 i;
    TSKABlendInfo info;
    TSkeletonState* pPose;

    if (ppNode == NULL) return;
    if (*ppNode != NULL) {
        if (pNew != NULL) {
            if (pInfo == NULL) {
                pNew->fEnd -= pNew->fStart;
                pNew->fStart = SKABlender_GetEndTime(*ppNode);
                pNew->fEnd += pNew->fStart;
            } else {
                pNew->fStart = pInfo->fStart;
                pNew->fEnd = pInfo->fEnd;
                if (pNew->nType == SKABLENDTYPE_CHANNEL) {
                    pNew->u.channel.fFrom = pInfo->fFrom;
                    pNew->u.channel.fTo = pInfo->fTo;
                }
            }
            if (pChar != NULL && pNew->nType == SKABLENDTYPE_CHANNEL) {
                if (pNew->nFormat == SKABLENDFORMAT_SKELETON) {
                    Character_InitBoneState(pChar, pNew->pPose);
                } else if (pNew->nFormat == SKABLENDFORMAT_MORPHS) {
                    Character_InitBoneStateBits(pChar, &((SkelPose1*)pNew->pPose)->pose);
                    for (i = 0; i < SKELPOSE_NUM_BLOCKS; i++) {
                        memset(&((SkelPose1*)pNew->pPose)->aBlocks[i], 0, sizeof(SkelPoseBlock));
                        BitArray_FillArray(((SkelPose1*)pNew->pPose)->aBlocks[i].aBits, SKELPOSE_NUM_MORPHS);
                    }
                }
            }
        }
        while (iFreeNode < SKABLENDER_NUM_CHILDREN && !bFree) {
            if ((*ppNode)->u.blender.apChild[iFreeNode] != NULL) {
                iFreeNode++;
            } else {
                bFree = 1;
            }
        }
        if (bFree) {
            (*ppNode)->u.blender.apChild[iFreeNode] = pNew;
            if (!pNew->bFreeASAP) {
                (*ppNode)->bFreeASAP = 0;
            }
        } else {
            SKABlendData_Init(&pNewBlend, SKABLENDTYPE_BLENDER, (*ppNode)->nFormat, pfnBlend, bFreeASAP);
            if ((*ppNode)->nFormat == SKABLENDFORMAT_SKELETON) {
                memcpy(pNewBlend->pPose, (*ppNode)->pPose, sizeof(TSkeletonState));
            } else {
                memcpy(pNewBlend->pPose, (*ppNode)->pPose, sizeof(SkelPose1));
            }
            pPose = pNewBlend->pPose;
            memcpy(pNewBlend, *ppNode, sizeof(TSKABlendData));
            pNewBlend->bPooled = 1;
            pNewBlend->pPose = pPose;
            (*ppNode)->u.blender.apChild[0] = NULL;
            (*ppNode)->u.blender.apChild[1] = NULL;
            info.fStart = pNewBlend->fStart;
            info.fEnd = pNewBlend->fEnd;
            info.fOffset = 0.0f;
            SKABlender_AddBlenderData(NULL, pNewBlend, ppNode, &info, pfnBlend, bFreeASAP);
            SKABlender_AddBlenderData(NULL, pNew, ppNode, pInfo, pfnBlend, pNew->bFreeASAP);
        }
    } else {
        SKABlendData_Init((TSKABlendData**)&ppNode, SKABLENDTYPE_BLENDER, (*ppNode)->nFormat, pfnBlend,
                          bFreeASAP);
        (*ppNode)->u.blender.apChild[0] = pNew;
    }
    (*ppNode)->fStart = SKABlender_GetStartTime(*ppNode);
    (*ppNode)->fEnd = SKABlender_GetEndTime(*ppNode);
}

// Points *pppOldest (NULL to begin with) at the child pointer to the channel under pNode that ends first,
// and returns how many channels there are.
static int SKABlender_FindOldestChannel(TSKABlendData* pNode, TSKABlendData*** pppOldest) {
    int i = 0;
    int nChannels = 0;
    TSKABlendData* pChild;

    if (pNode == NULL) return 0;
    do {
        pChild = pNode->u.blender.apChild[i];
        if (pChild != NULL) {
            if (pChild->nType == SKABLENDTYPE_BLENDER) {
                nChannels += SKABlender_FindOldestChannel(pChild, pppOldest);
            } else if (pChild->nType == SKABLENDTYPE_CHANNEL) {
                if (*pppOldest == NULL) {
                    *pppOldest = &pNode->u.blender.apChild[i];
                } else if (pChild->fEnd < (**pppOldest)->fEnd) {
                    *pppOldest = &pNode->u.blender.apChild[i];
                }
                nChannels++;
            }
        }
        i++;
    } while (i < SKABLENDER_NUM_CHILDREN);
    return nChannels;
}

// Makes pNew a channel that plays the whole of pAnim, a clip or a morph library by pNew's format. It is for
// the tree at pNode: when that plays as many animations as it may (gMaxBlendClips) it is emptied first.
void SKAChannel_SetChannel(TSKABlendData* pNode, TSKABlendData* pNew, void* pAnim, f32 fWeight) {
    TSKABlendData** ppOldest = NULL;

    if (pNew == NULL) return;
    if (SKABlender_FindOldestChannel(pNode, &ppOldest) >= gMaxBlendClips) {
        SKABlendData_Shutdown(&pNode, 0);
        SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, pNode->nFormat, SKABlender_BlendLinear, 1);
        SKABlender_SetBlender(pNode, SKABlender_BlendLinear, 0.5f);
    }
    pNew->nType = SKABLENDTYPE_CHANNEL;
    pNew->u.channel.pAnim = pAnim;
    ((TSKAChannel*)pNew)->fUnreadLocalTime = 0.0f;
    pNew->u.channel.fFrom = 0.0f;
    pNew->fStart = 0.0f;
    if (pNew->nFormat == SKABLENDFORMAT_SKELETON) {
        pNew->fEnd = pNew->u.channel.fTo = ((TSkeletonAnimation*)pAnim)->fDuration;
    } else if (pNew->nFormat == SKABLENDFORMAT_MORPHS) {
        pNew->fEnd = pNew->u.channel.fTo = ((MtaLib*)pAnim)->fDuration;
    }
    pNew->fWeight = fWeight;
}

// Makes pNode a blender that blends the children it has with pfnBlend.
void SKABlender_SetBlender(TSKABlendData* pNode, SKABlendFn pfnBlend, f32 fWeight) {
    if (pNode != NULL) {
        pNode->nType = SKABLENDTYPE_BLENDER;
        pNode->fWeight = fWeight;
        pNode->u.blender.pfnBlend = pfnBlend;
        pNode->fStart = SKABlender_GetStartTime(pNode);
        pNode->fEnd = SKABlender_GetEndTime(pNode);
    }
}

// Poses the blender pNode, and everything under it, at fTime on its player's clock. Children that have
// ended are given back on the way, if they may be and another is playing.
void SKABlender_Update(TCharacter* pChar, TSKABlendData* pNode, TSkeleton* pModel, f32 fTime) {
    int nChannel;
    s32 i;
    TSKABlendData* pChild0;
    TSKABlendData* pChild1;
    TSKABlendData* pFirst;
    TSkeletonAnimation* pFirstClip;
    TSkeletonAnimation* pSecondClip;
    TSkeletonAnimation* pSwap;
    TSkeletonState* pPose;
    TSKABlendData* pChild;
    int bPlaying;
    f32 localTime;

    if (pNode == NULL) return;
    pNode->fStart = SKABlender_GetStartTime(pNode);
    pNode->fEnd = SKABlender_GetEndTime(pNode);
    nChannel = SKABlender_GetCurrentChannel(pNode, fTime);
    if (nChannel < 0 && pNode->nFormat == SKABLENDFORMAT_SKELETON) {
        // Between two clips, when the first has the club in the hand and the second has it hang from the
        // model's first bone, give the first one's pose the club's place from that bone too, so that the
        // club does not jump.
        pChild0 = pNode->u.blender.apChild[0];
        if (pChild0 != NULL) {
            pChild1 = pNode->u.blender.apChild[1];
            if (pChild1 != NULL) {
                pFirst = pChild0;
                if (pChild0->nType == SKABLENDTYPE_CHANNEL && pChild1->nType == SKABLENDTYPE_CHANNEL) {
                    pFirstClip = pChild0->u.channel.pAnim;
                    pSecondClip = pChild1->u.channel.pAnim;
                    if (pChild0->fStart > pChild1->fStart) {
                        pSwap = pFirstClip;
                        pFirstClip = pSecondClip;
                        pSecondClip = pSwap;
                        pFirst = pChild1;
                    }
                    if ((pFirstClip->uFlags & SKA_CLUB_IN_HAND) &&
                        !(pSecondClip->uFlags & SKA_CLUB_IN_HAND)) {
                        pPose = pFirst->pPose;
                        LLMath_CopyVec(pChar->qGripFromOrigin, pPose->aBones[pChar->nGripBone].qRot);
                        LLMath_CopyVec(pChar->vGripFromOrigin, pPose->aBones[pChar->nGripBone].vPos);
                    }
                }
            }
        }
    }
    for (i = 0; i < SKABLENDER_NUM_CHILDREN; i++) {
        pChild = pNode->u.blender.apChild[i];
        if (pChild != NULL && pChild->bFreeASAP && pChild->fStart < fTime && pChild->fEnd < fTime &&
            nChannel > -1) {
            SKABlendData_Shutdown(&pNode->u.blender.apChild[i], 0);
        }
        pChild = pNode->u.blender.apChild[i];
        if (pChild != NULL) {
            if (pChild->nType == SKABLENDTYPE_BLENDER) {
                SKABlender_Update(pChar, pChild, pModel, fTime);
            } else {
                bPlaying = 1;
                localTime = fTime - pChild->fStart;
                localTime = localTime * ((pChild->u.channel.fTo - pChild->u.channel.fFrom) /
                                         (pChild->fEnd - pChild->fStart)) +
                            pChild->u.channel.fFrom;
                if (localTime >= pChild->u.channel.fTo) {
                    localTime = pChild->u.channel.fTo;
                    bPlaying = 0;
                } else if (localTime < pChild->u.channel.fFrom) {
                    localTime = pChild->u.channel.fFrom;
                }
                ((TSKAChannel*)pChild)->fUnreadLocalTime = localTime;
                if (pChild->nFormat == SKABLENDFORMAT_SKELETON) {
                    // past its end a clip keeps its last pose
                    if (bPlaying) {
                        SKA_Update(pChar, pChild->u.channel.pAnim, pChild->pPose, NULL, localTime);
                    }
                } else if (pChild->nFormat == SKABLENDFORMAT_MORPHS) {
                    MtaLib_ApplyToPose(pChar, pChild->u.channel.pAnim, (SkelPose1*)pChild->pPose,
                                       localTime);
                }
            }
        }
    }
    pNode->u.blender.pfnBlend(pNode, pModel, fTime);
}

// Which of a blender's children is playing at fTime: 0 or 1 that one, 2 both, -1 neither.
static int SKABlender_GetCurrentChannel(TSKABlendData* pNode, f32 fTime) {
    TSKABlendData* pChild;
    int i = 0;
    int channel = -1;

    if (pNode != NULL) {
        while (i < SKABLENDER_NUM_CHILDREN && channel < 2) {
            pChild = pNode->u.blender.apChild[i];
            if (pChild != NULL && !(pChild->fStart > fTime) && !(pChild->fEnd < fTime)) {
                if (channel == -1) {
                    channel = i;
                } else {
                    channel = 2;
                }
            }
            i++;
        }
    }
    return channel;
}

// When the first of a blender's children starts, 0 without any.
static f32 SKABlender_GetStartTime(TSKABlendData* pNode) {
    f32 startTime = 1073741824.0f;
    int bFound = 0;
    TSKABlendData* pChild;
    int i;

    if (pNode != NULL) {
        for (i = 0; i < SKABLENDER_NUM_CHILDREN; i++) {
            pChild = pNode->u.blender.apChild[i];
            if (pChild != NULL) {
                bFound = 1;
                if (pChild->fStart < startTime) {
                    startTime = pChild->fStart;
                }
            }
        }
    }
    if (!bFound) return 0.0f;
    return startTime;
}

// When the last of a blender's children ends, 0 without any.
f32 SKABlender_GetEndTime(TSKABlendData* pNode) {
    f32 endTime = 0.0f;
    TSKABlendData* pChild;
    int i;

    if (pNode == NULL) return endTime;
    for (i = 0; i < SKABLENDER_NUM_CHILDREN; i++) {
        pChild = pNode->u.blender.apChild[i];
        if (pChild != NULL && pChild->fEnd > endTime) {
            endTime = pChild->fEnd;
        }
    }
    return endTime;
}

// How much of the blend at fTime is pChild0, 0..1; the rest is pChild1. The blend goes evenly from the one
// that starts first to the other, over the time they both play, or with bBetween over the gap between them.
// When one plays within the other, pChild0's share goes from 1 down to 0 and back, whichever is within.
static f32 SKABlender_CalcBlendWeight(TSKABlendData* pChild0, TSKABlendData* pChild1, u8 bBetween,
                                      f32 fTime) {
    f32 fStart;
    f32 fEnd;
    int nLater;
    u8 bWithin;
    f32 fDir;
    f32 fWeight;

    if (pChild0->fStart > pChild1->fStart) {
        fStart = pChild0->fStart;
        nLater = 0;
    } else {
        nLater = 1;
        fStart = pChild1->fStart;
    }
    if (pChild0->fEnd >= pChild1->fEnd) {
        fEnd = pChild1->fEnd;
        bWithin = nLater == 1;
    } else {
        fEnd = pChild0->fEnd;
        bWithin = nLater == 0;
    }
    fDir = 2.0f * ((f32)nLater - 0.5f);
    if (!bBetween) {
        f32 fLen = fEnd - fStart;

        if (fLen < 0.00001f) {
            fWeight = nLater;
        } else {
            fWeight = nLater - fDir * (fTime - fStart) / fLen;
        }
    } else {
        f32 fLen = fStart - fEnd;

        if (fLen < 0.00001f) {
            fWeight = nLater;
        } else {
            fWeight = nLater - fDir * (fTime - fEnd) / fLen;
        }
    }
    if (bWithin) {
        return fabsf(2.0f * fWeight - 1.0f);
    }
    return fWeight;
}

// The blend function every tree uses: poses a blender from its children's poses, going evenly from one to
// the other while both play or in the gap between them. While only one plays its pose is copied.
void SKABlender_BlendLinear(TSKABlendData* pNode, TSkeleton* pModel, f32 fTime) {
    int channel;
    u8 bBetween;
    f32 fWeight;
    int i;

    if (pNode == NULL) return;
    if (pNode->nType != SKABLENDTYPE_BLENDER) return;
    channel = SKABlender_GetCurrentChannel(pNode, fTime);
    if (channel == 2 || (channel == -1 && pNode->u.blender.apChild[0] != NULL &&
                         pNode->u.blender.apChild[1] != NULL)) {
        bBetween = channel == -1;
        if (fTime >= pNode->u.blender.apChild[0]->fEnd && fTime >= pNode->u.blender.apChild[1]->fEnd) {
            return;
        }
        if (fTime <= pNode->u.blender.apChild[0]->fStart && fTime <= pNode->u.blender.apChild[1]->fStart) {
            return;
        }
        fWeight = SKABlender_CalcBlendWeight(pNode->u.blender.apChild[0], pNode->u.blender.apChild[1],
                                             bBetween, fTime);
        pNode->u.blender.apChild[0]->fWeight = fWeight;
        fWeight = 1.0f - fWeight;
        pNode->u.blender.apChild[1]->fWeight = fWeight;
        if (pNode->nFormat == SKABLENDFORMAT_SKELETON) {
            SKEL_BlendPoses(1, pModel->nBones - 1, pNode->u.blender.apChild[0]->pPose,
                            pNode->u.blender.apChild[1]->pPose, pNode->pPose, fWeight);
        } else if (pNode->nFormat == SKABLENDFORMAT_MORPHS) {
            SKN_BlendMorphWeights((SkelPose1*)pNode->u.blender.apChild[0]->pPose,
                                  (SkelPose1*)pNode->u.blender.apChild[1]->pPose, (SkelPose1*)pNode->pPose,
                                  fWeight);
        }
    } else if (channel != -1) {
        if (pNode->u.blender.apChild[channel]->nFormat == SKABLENDFORMAT_SKELETON) {
            memcpy(pNode->pPose, pNode->u.blender.apChild[channel]->pPose, sizeof(TSkeletonState));
        } else if (pNode->u.blender.apChild[channel]->nFormat == SKABLENDFORMAT_MORPHS) {
            memcpy(pNode->pPose, pNode->u.blender.apChild[channel]->pPose, sizeof(SkelPose1));
            for (i = 0; i < SKELPOSE_NUM_BLOCKS; i++) {
                BitArray_ClearArray(((SkelPose1*)pNode->u.blender.apChild[channel]->pPose)->aBlocks[i].aBits,
                                    SKELPOSE_NUM_MORPHS);
            }
        }
    }
}

// The time of the given tag in the first clip under pNode that has it, 0 when none has. It is the
// time in the clip, not on the player's clock.
f32 SKABlender_GetTagTime(TSKABlendData* pNode, u64 tag) {
    f32 time = 0.0f;
    int i = 0;
    TSKABlendData* pChild;

    if (pNode == NULL) return time;
    while (time == 0.0f && i < SKABLENDER_NUM_CHILDREN) {
        pChild = pNode->u.blender.apChild[i];
        if (pChild != NULL) {
            if (pChild->nType == SKABLENDTYPE_BLENDER) {
                time = SKABlender_GetTagTime(pChild, tag);
            } else if (pChild->nType == SKABLENDTYPE_CHANNEL && pChild->nFormat == SKABLENDFORMAT_SKELETON) {
                time = SKA_GetTagTime(pChild->u.channel.pAnim, tag);
            }
        }
        i++;
    }
    return time;
}

// Sets a player to time 0, running at normal speed with no plays left.
void SKATime_Init(TSKATime* pTime) {
    int i;
    AnimPlayerEntry* pPrev;

    pTime->fTime = 0.0f;
    pTime->nPlays = 0;
    pTime->uFlags = 0;
    pTime->nUnread1 = 0;
    pTime->fTimeScale = 1.0f;
    pTime->nTransitionState = 0;
    pTime->fTransitionTime = 0.0f;
    pTime->nUnread2 = 0;
    pTime->nUnread3 = 0;
    pTime->pUnreadFirstEntry = &pTime->aEntries[0];
    pPrev = NULL;
    for (i = 0; i < SKATIME_NUM_ENTRIES; i++) {
        pTime->aEntries[i].pNext = (i < SKATIME_NUM_ENTRIES - 1) ? &pTime->aEntries[i + 1] : NULL;
        pTime->aEntries[i].pPrev = pPrev;
        pPrev = &pTime->aEntries[i];
    }
}

// Moves a player's time on by dt seconds of play, from the start of the tree pBlender to its end, or back
// with SKATIME_BACKWARD. At the end it starts over while it has plays left, and otherwise stops there.
void SKATime_Update(TSKATime* pTime, TSKABlendData* pBlender, f32 dt) {
    f32 fStep;
    f32 fEnd;
    f32 fStart;

    pTime->uFlags &= ~SKATIME_WRAPPED;
    pTime->fStart = SKABlender_GetStartTime(pBlender);
    pTime->fEnd = SKABlender_GetEndTime(pBlender);
    if (pTime->uFlags & SKATIME_HELD_FOR) {
        pTime->fHoldTime -= dt;
        if (pTime->fHoldTime <= 0.0f) {
            pTime->fHoldTime = 0.0f;
            pTime->uFlags &= ~(SKATIME_HELD_FOR | SKATIME_HELD);
        }
    }
    pTime->uFlags &= ~SKATIME_AT_END;
    fStep = SKATime_CalcStep(pTime, dt);
    fStart = pTime->fStart;
    fEnd = pTime->fEnd;
    if (pTime->uFlags & SKATIME_HELD) return;
    if (pTime->uFlags & SKATIME_BACKWARD) {
        pTime->fTime -= fStep;
        if (pTime->fTime < fStart) {
            if (pTime->nPlays != 0 && pTime->nPlays > 0) {
                pTime->nPlays--;
            }
            if (pTime->nPlays == 0) {
                pTime->uFlags |= SKATIME_AT_END;
                pTime->fTime = fStart;
                return;
            }
            if (pTime->uFlags & SKATIME_PINGPONG) {
                pTime->fTime = fStart;
                pTime->uFlags ^= SKATIME_BACKWARD;
                pTime->uFlags |= SKATIME_AT_END;
                return;
            }
            pTime->fTime = fEnd;
            pTime->uFlags |= SKATIME_WRAPPED;
        }
    } else {
        pTime->fTime += fStep;
        if (pTime->fTime > fEnd) {
            if (pTime->nPlays != 0 && pTime->nPlays > 0) {
                pTime->nPlays--;
            }
            if (pTime->nPlays == 0) {
                if (pTime->uFlags & SKATIME_REWIND) {
                    pTime->fTime = 0.0f;
                    pTime->uFlags &= ~(SKATIME_REWIND | SKATIME_AT_END | SKATIME_HELD);
                    pTime->nUnread1 = 0;
                    pTime->nPlays = 1;
                    return;
                }
                pTime->uFlags |= SKATIME_AT_END;
                pTime->fTime = fEnd;
                return;
            }
            if (pTime->uFlags & SKATIME_PINGPONG) {
                pTime->fTime = fEnd;
                pTime->uFlags ^= SKATIME_BACKWARD;
                pTime->uFlags |= SKATIME_AT_END;
                return;
            }
            pTime->fTime = fStart;
            pTime->uFlags |= SKATIME_WRAPPED;
        }
    }
}

// Keeps a golfer who is holding the end of an animation from standing stock still: its time drifts back
// from where it stopped (fIdleCenter) and forward again, in an uneven wave. The putter sways furthest,
// except for a tap-in.
void SKATime_Idle(TCharacter* pChar, int nPlayer, TSKATime* pTime, TSKABlendData* pBlender, f32 dt) {
    f32 smoothRand;
    f32 fDelta;

    pTime->fIdleClock += dt;
    smoothRand = 1.0f - (3.0f + (cosf(pTime->fIdleClock / 5.0f) +
                                 (cosf(5.0f * pTime->fIdleClock) +
                                  cosf(7.0f * pTime->fIdleClock / 3.0f)))) /
                            6.0f;
    if (gPlayers[nPlayer].club == CLUB_PUTTER_e) {
        if (pChar->nGroup == IGSKA_TAP_IN) {
            smoothRand *= 0.033f;
        } else {
            smoothRand *= 0.3f;
        }
    } else {
        smoothRand *= 0.05f;
    }
    fDelta = (pTime->fIdleCenter - smoothRand) - pTime->fTime;
    if (fDelta < 0.0f) {
        fDelta = -fDelta;
        pTime->uFlags |= SKATIME_BACKWARD;
    } else {
        pTime->uFlags &= ~SKATIME_BACKWARD;
    }
    SKATime_Update(pTime, pBlender, fDelta);
}

// Stops a player, once the character has been posed at its time (Character_UpdateAnimation).
void SKATime_Pause(TSKATime* pTime) {
    pTime->uFlags |= SKATIME_PAUSED;
}

void SKATime_UnPause(TSKATime* pTime) {
    pTime->uFlags &= ~(SKATIME_PAUSED | SKATIME_HELD);
}

void SKATime_SetTime(TSKATime* pTime, f32 fTime) {
    pTime->fTime = SKATime_MapTime(fTime, pTime->fTime, pTime->fStart, pTime->fEnd);
}

// The time srcT stands for when it is one of ANIMTIME_END, ANIMTIME_NOW and ANIMTIME_START, else srcT.
static f32 SKATime_MapTime(f32 srcT, f32 currT, f32 startT, f32 endT) {
    if (ANIMTIME_END == srcT) return endT;
    if (ANIMTIME_NOW == srcT) return currT;
    if (ANIMTIME_START == srcT) return startT;
    return srcT;
}

// Makes the tree pNode end at fTime, so that an animation added from then on follows straight away: its
// children that end later are cut short, and all are given back once they have ended. A child that is a
// blender does not stay cut: SKABlender_Update takes its end from its own children again. When nothing in
// the tree is playing now, it is emptied instead and its player pTime set back to 0.
void SKABlender_ClampT1(TSKABlendData* pNode, TSKATime* pTime, f32 fTime) {
    s32 nFormat;
    SKABlendFn pfnBlend;
    TSKABlendData* pChild;
    int i;
    f32 localTime;
    f32 timeScale;

    if (pTime->fTime < pNode->fStart) {
    reset:
        nFormat = pNode->nFormat;
        pfnBlend = pNode->u.blender.pfnBlend;
        pTime->fTime = 0.0f;
        pTime->fEnd = 0.0f;
        pTime->fStart = 0.0f;
        SKABlendData_Shutdown(&pNode, 0);
        SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, nFormat, pfnBlend, 1);
        return;
    }
    if (SKABlender_GetCurrentChannel(pNode, pTime->fTime) == -1) {
        goto reset;     // fake match: back into the block above (one test with || puts the block after both)
    }
    if (pNode->fEnd > fTime) {
        pNode->fEnd = fTime;
        pTime->fEnd = fTime;
        for (i = 0; i < SKABLENDER_NUM_CHILDREN; i++) {
            pChild = pNode->u.blender.apChild[i];
            if (pChild != NULL) {
                if (pChild->fEnd > fTime) {
                    if (pChild->nType == SKABLENDTYPE_CHANNEL) {
                        localTime = fTime - pChild->fStart;
                        timeScale = (pChild->u.channel.fTo - pChild->u.channel.fFrom) /
                                    (pChild->fEnd - pChild->fStart);
                        pChild->u.channel.fTo = pChild->u.channel.fFrom + localTime * timeScale;
                    }
                    pNode->u.blender.apChild[i]->fEnd = fTime;
                }
                pNode->u.blender.apChild[i]->bFreeASAP = 1;
            }
        }
    }
    pNode->bFreeASAP = 1;
}

// Whether the tree pNode plays several animations, or none.
u8 SKABlender_IsNotSingleSKA(TSKABlendData* pNode) {
    return SKABlender_NumSKAsInBlender(pNode) != 1;
}

// How many animations the tree pNode plays.
static int SKABlender_NumSKAsInBlender(TSKABlendData* pNode) {
    int i;
    int numBlends = 0;
    TSKABlendData* pChild;

    for (i = 0; i < SKABLENDER_NUM_CHILDREN; i++) {
        pChild = pNode->u.blender.apChild[i];
        if (pChild != NULL) {
            if (pChild->nType == SKABLENDTYPE_BLENDER) {
                numBlends += SKABlender_NumSKAsInBlender(pChild);
            } else if (pChild->nType == SKABLENDTYPE_CHANNEL) {
                numBlends++;
            }
        }
    }
    return numBlends;
}

// Whether the tree pNode plays the clip pClip. Only the animation stream would ask (AnimStream.c),
// and it is always off.
u8 SKABlender_HasClip(TSKABlendData* pNode, void* pClip) {
    int i;
    TSKABlendData* pChild;

    for (i = 0; i < SKABLENDER_NUM_CHILDREN; i++) {
        pChild = pNode->u.blender.apChild[i];
        if (pChild != NULL) {
            if (pChild->nType == SKABLENDTYPE_BLENDER) {
                if (SKABlender_HasClip(pChild, pClip) == 1) return 1;
            } else if (pChild->nType == SKABLENDTYPE_CHANNEL && pNode->nFormat == SKABLENDFORMAT_SKELETON &&
                       pChild->u.channel.pAnim == pClip) {
                return 1;
            }
        }
    }
    return 0;
}

// Whether the tree pNode plays the morph library pLib; never for NULL.
u8 SKABlender_HasMtaLib(TSKABlendData* pNode, void* pLib) {
    int i;
    TSKABlendData* pChild;

    if (pLib == NULL) return 0;
    for (i = 0; i < SKABLENDER_NUM_CHILDREN; i++) {
        pChild = pNode->u.blender.apChild[i];
        if (pChild != NULL) {
            if (pChild->nType == SKABLENDTYPE_BLENDER) {
                if (SKABlender_HasMtaLib(pChild, pLib) == 1) return 1;
            } else if (pChild->nType == SKABLENDTYPE_CHANNEL && pNode->nFormat == SKABLENDFORMAT_MORPHS &&
                       pChild->u.channel.pAnim == pLib) {
                return 1;
            }
        }
    }
    return 0;
}

// Takes morph nMorph out of the poses of the face's tree pNode, so that its animations do not set it: a
// created golfer's sliders set its weight.
void SKABlender_ClearMorph(TSKABlendData* pNode, s32 nMorph) {
    TSKABlendData* pChild;
    int i;
    int j;

    for (j = 0; j < SKELPOSE_NUM_BLOCKS; j++) {
        BitArray_ClearBit(((SkelPose1*)pNode->pPose)->aBlocks[j].aBits, nMorph);
    }
    for (i = 0; i < SKABLENDER_NUM_CHILDREN; i++) {
        if (pNode->u.blender.apChild[i] != NULL) {
            pChild = pNode->u.blender.apChild[i];
            if (pChild->nType == SKABLENDTYPE_BLENDER) {
                SKABlender_ClearMorph(pChild, nMorph);
            } else if (pChild->nType == SKABLENDTYPE_CHANNEL && pNode->nFormat == SKABLENDFORMAT_MORPHS) {
                for (j = 0; j < SKELPOSE_NUM_BLOCKS; j++) {
                    BitArray_ClearBit(((SkelPose1*)pChild->pPose)->aBlocks[j].aBits, nMorph);
                }
            }
        }
    }
}

// How far dt seconds of play move a player's time on: dt at the player's speed, and less while it eases in
// or out.
static f32 SKATime_CalcStep(TSKATime* pTime, f32 dt) {
    f32 fStep = dt * pTime->fTimeScale;

    if (pTime->uFlags & SKATIME_EASE_IN) {
        pTime->fEase += fStep;
        if (pTime->fEase >= pTime->fEaseTime) {
            pTime->uFlags &= ~SKATIME_EASE_IN;
            pTime->fEase = 0.0f;
            return fStep;
        }
        return fStep * (pTime->fEase / pTime->fEaseTime);
    }
    if (pTime->uFlags & SKATIME_EASE_OUT) {
        pTime->fEase -= fStep;
        if (pTime->fEase < pTime->fEaseFloor) {
            pTime->fEase = pTime->fEaseFloor;
        }
        if (pTime->fEase <= 0.0f) {
            pTime->uFlags &= ~SKATIME_EASE_OUT;
            pTime->uFlags |= SKATIME_HELD;
            pTime->fEase = 0.0f;
            return fStep;
        }
        return fStep * (pTime->fEase / pTime->fEaseTime);
    }
    return fStep;
}
