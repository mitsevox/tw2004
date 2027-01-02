// ska_shared.c: the skeletal animation clips (TSkeletonAnimation) the golfers play: making one read
// from disc ready to use, and posing a skeleton from one at a given time.

#include "game_types.h"
#include "core/goaram.h"
#include "engine.h"
#include "character.h"
#include "charstate.h"
#include "endian.h"

// Blends rotation qFrom toward qTo by fBlend (0: qFrom, 1: qTo) into qOut.
void SKA_BlendQuat(f32* qFrom, f32* qTo, f32* qOut, f32 fBlend) {
    Quat_Copy(qTo, qOut);
    Quat_Slerp(qFrom, qOut, fBlend);
    if (0.0f != qOut[0] || 0.0f != qOut[1] || 0.0f != qOut[2] || 0.0f != qOut[3]) {
        LLMath_Normalize(qOut, qOut);
    }
}

// Blends point vFrom toward vTo by fBlend (0: vFrom, 1: vTo) into vOut, whose w is set to 0.
void SKA_BlendVec3(f32* vFrom, f32* vTo, f32* vOut, f32 fBlend) {
    f32 fInvBlend = 1.0f - fBlend;

    vOut[0] = vFrom[0] * fInvBlend;
    vOut[1] = vFrom[1] * fInvBlend;
    vOut[2] = vFrom[2] * fInvBlend;
    vOut[0] = vTo[0] * fBlend + vOut[0];
    vOut[1] = vTo[1] * fBlend + vOut[1];
    vOut[2] = vTo[2] * fBlend + vOut[2];
    vOut[3] = 0.0f;
}

// Expands a point packed as three u16s back into the range aRange gives each axis (min, max pairs).
static void SKA_Expand16BitPoint(u16* pPacked, f32* aRange, f32* vOut) {
    vOut[0] = (pPacked[0] / 65535.0f) * (aRange[1] - aRange[0]) + aRange[0];
    vOut[1] = (pPacked[1] / 65535.0f) * (aRange[3] - aRange[2]) + aRange[2];
    vOut[2] = (pPacked[2] / 65535.0f) * (aRange[5] - aRange[4]) + aRange[4];
}

// Starts copying uSize bytes of a clip from ARAM to pDest. SKA_WaitAramRead waits for the transfer.
static ARAMTransfer* SKA_StartAramRead(u32 uAram, void* pDest, u32 uSize) {
    return GoARAM_CopyFromAram(pDest, uAram, uSize);
}

static void SKA_WaitAramRead(ARAMTransfer* pTransfer) {
    GoARAM_WaitTransfer(pTransfer);
}

static void SKAUtil_EulerAnglesToQTs16(u16* pAngles, f32* pDest, s32 nBones, u32* aAxes);
static void SKAUtil_EulerAnglesToQTs8(u8* pDelta, f32* pDest, s32 nBones, u32* aAxes, u16* pBase);
static u8 SKAUtil_ExpandSingleFrameToDest(TSkeletonAnimation* pSKA, int nFrame, f32 (*p8BitRots)[4],
                                          f32 (*p16BitRots)[4], u8* pExtra);
static f32 SKA_GetSwingArcFraction(TSkeletonAnimation* pSKA, f32 fTime);

u8* gpSKAAramKeys;
u8* gpSKAAramRanges;
u8* gpSKAAram16BitFrame;
u8* gpSKAAram8BitFrame;
u8  gbSKALeftHanded;

// Poses pPose from a clip at fTime, blending the frames before and after it. The bones it sets are
// marked in the pose's bit arrays, and in aBits too when that is not NULL. The character keeps the last
// few frames decoded, so a frame is only decoded when none of them is it. When fTime reaches the tag in
// TCharacter.nClampTag the pose is held at the tag's time, once: that shows the exact moment the club
// meets the ball.
void SKA_Update(TCharacter* pChar, TSkeletonAnimation* pSKA, TSkeletonState* pPose, u32* aBits, f32 fTime) {
    u16* pKeys;
    f32 (*pFixedRot)[4];
    ClipTrack* pTrack;
    f32 (*p8BitFrom)[4];
    int nNext;
    f32 (*p16BitFrom)[4];
    f32 (*p8BitTo)[4];
    int aSlot[2];
    f32 (*p16BitTo)[4];
    int j;
    int i;
    int aFree[2];
    f32 vFrom[4];
    f32* pRange;
    int nFrame;
    f32 fFrame;
    BonePose* pBone;
    f32 vTo[4];
    u32 aFixedAxes[SKEL_MAX_BONES * 2 / 32];
    u32 uFlags;
    f32 fBlend;
    int aFrame[2];

    if (pChar != NULL && pSKA->pTags != NULL && pChar->nClampTag >= 0) {
        if (fTime >= pSKA->pTags[pChar->nClampTag].fTime) {
            fTime = pSKA->pTags[pChar->nClampTag].fTime;
            pChar->nClampTag = -1;
        }
    }
    if (pSKA->pSwingProfile != NULL) {
        pSKA->fSwingArcFraction = SKA_GetSwingArcFraction(pSKA, fTime);
    }
    BitArray_ClearArray(pPose->aRotBits, SKEL_MAX_BONES);
    BitArray_ClearArray(pPose->aPosBits, SKEL_MAX_BONES);
    if (fTime < 0.0f) {
        fTime = 0.0f;
    }
    fFrame = fTime / pSKA->fFrameTime;
    nFrame = (int)fFrame;
    nNext = nFrame + 1;
    fBlend = fFrame - nFrame;
    if (nFrame > pSKA->nLastFrame) {
        fBlend = 0.0f;
        nNext = pSKA->nLastFrame;
        nFrame = pSKA->nLastFrame;
    } else if (nNext > pSKA->nLastFrame) {
        nNext = pSKA->nLastFrame;
        fBlend = 0.0f;
    }

    // Find the buffers that hold the two frames already, and two to decode into: first those of this
    // clip, as its fixed rotations are in them.
    aFrame[0] = nFrame;
    aFrame[1] = nNext;
    aFree[0] = aFree[1] = -1;
    aSlot[0] = aSlot[1] = -1;
    for (i = 0; i < CHARACTER_NUM_EXPANDED_FRAMES; i++) {
        if (i == 1 && nFrame == nNext) {
            aSlot[1] = aSlot[0];
            break;
        }
        if (pChar->aExpandedFrames[i].pClip == pSKA) {
            if (pChar->aExpandedFrames[i].nFrame == nFrame) {
                aSlot[0] = i;
            }
            if (pChar->aExpandedFrames[i].nFrame == nNext) {
                aSlot[1] = i;
            }
            if (pChar->aExpandedFrames[i].nFrame != nFrame && pChar->aExpandedFrames[i].nFrame != nNext) {
                aFree[1] = aFree[0];
                aFree[0] = i;
            }
        } else if (aFree[0] < 0) {
            aFree[0] = i;
        } else if (aFree[1] < 0) {
            aFree[1] = i;
        }
    }

    for (i = 0; i < 2; i++) {
        if (aSlot[i] < 0) {
            aSlot[i] = aFree[0];
            for (j = 0; j < sizeof(aFree) / sizeof(aFree[0]) - 1; j++) {
                aFree[j] = aFree[j + 1];
            }
            pChar->aExpandedFrames[aSlot[i]].nFrame = aFrame[i];
            if (pChar->aExpandedFrames[aSlot[i]].pClip != pSKA) {
                // lay the buffer out for this clip and fill in its fixed rotations
                pChar->aExpandedFrames[aSlot[i]].pClip = pSKA;
                pChar->aExpandedFrames[aSlot[i]].pFixedRots = pChar->aExpandedFrames[aSlot[i]].pRots;
                if (i == 1) {
                    Mem_cpy(pChar->aExpandedFrames[aSlot[1]].pFixedRots,
                            pChar->aExpandedFrames[aSlot[0]].pFixedRots,
                            pSKA->nFixedBones * sizeof(f32[4]));
                    pChar->aExpandedFrames[aSlot[i]].p8BitRots =
                        pChar->aExpandedFrames[aSlot[i]].pRots + pSKA->nFixedBones;
                } else if (pSKA->pFixedRots != NULL) {
                    BitArray_ClearArray(aFixedAxes, SKEL_MAX_BONES);
                    SKAUtil_EulerAnglesToQTs16(pSKA->pFixedRots,
                                               (f32*)pChar->aExpandedFrames[aSlot[i]].pFixedRots,
                                               pSKA->nFixedBones, aFixedAxes);
                    pChar->aExpandedFrames[aSlot[i]].p8BitRots =
                        pChar->aExpandedFrames[aSlot[i]].pRots + pSKA->nFixedBones;
                } else {
                    pChar->aExpandedFrames[aSlot[i]].p8BitRots = pChar->aExpandedFrames[aSlot[i]].pRots;
                }
                pChar->aExpandedFrames[aSlot[i]].p16BitRots =
                    pChar->aExpandedFrames[aSlot[i]].p8BitRots + pSKA->n8BitBones;
                pChar->aExpandedFrames[aSlot[i]].pExtra =
                    (u8*)(pChar->aExpandedFrames[aSlot[i]].p16BitRots + pSKA->n16BitBones);
            }
            if (!SKAUtil_ExpandSingleFrameToDest(pSKA, aFrame[i], pChar->aExpandedFrames[aSlot[i]].p8BitRots,
                                                 pChar->aExpandedFrames[aSlot[i]].p16BitRots,
                                                 pChar->aExpandedFrames[aSlot[i]].pExtra) &&
                aBits != NULL) {
                BitArray_ClearArray(aBits, SKEL_MAX_BONES);
            }
            if (nFrame == nNext) {
                aSlot[1] = aSlot[0];
                break;
            }
        }
    }

    pFixedRot = pChar->aExpandedFrames[aSlot[0]].pFixedRots;
    p8BitFrom = pChar->aExpandedFrames[aSlot[0]].p8BitRots;
    p16BitFrom = pChar->aExpandedFrames[aSlot[0]].p16BitRots;
    p8BitTo = pChar->aExpandedFrames[aSlot[1]].p8BitRots;
    p16BitTo = pChar->aExpandedFrames[aSlot[1]].p16BitRots;

    // Fetch position keys kept in ARAM, and point the tracks at the copies.
    if (pSKA->nKeyBytes != 0 && (pSKA->uFlags & SKA_IN_ARAM)) {
        SKA_WaitAramRead(SKA_StartAramRead((uptr)pSKA->pRanges, gpSKAAramRanges, pSKA->nRangeBytes));
        pRange = (f32*)gpSKAAramRanges;
        SKA_WaitAramRead(SKA_StartAramRead((uptr)pSKA->pKeys, gpSKAAramKeys, pSKA->nKeyBytes));
        pKeys = (u16*)gpSKAAramKeys;
        for (j = 0; j < pSKA->nTracks; j++) {
            pTrack = &pSKA->pTracks[j];
            if (pTrack->uFlags & CLIPTRACK_HAS_KEYS) {
                pTrack->pKeys = pKeys;
                pKeys += pSKA->nFrames * 3;
                pTrack->aRange = pRange;
                pRange += 6;
            } else {
                pTrack->pKeys = NULL;
                pTrack->aRange = NULL;
            }
        }
    }

    for (i = 0; i < pSKA->nTracks; i++) {
        pTrack = &pSKA->pTracks[i];
        pBone = &pPose->aBones[i];
        uFlags = pTrack->uFlags;
        if (uFlags & CLIPTRACK_FIXED_ROT) {
            Quat_Copy(*pFixedRot, pBone->qRot);
            pFixedRot++;
        } else if (uFlags & CLIPTRACK_FRAME_ROT) {
            if (uFlags & CLIPTRACK_8BIT) {
                SKA_BlendQuat(*p8BitFrom, *p8BitTo, pBone->qRot, fBlend);
                p8BitFrom++;
                p8BitTo++;
            } else {
                SKA_BlendQuat(*p16BitFrom, *p16BitTo, pBone->qRot, fBlend);
                p16BitFrom++;
                p16BitTo++;
            }
        } else {
            continue;
        }
        BitArray_SetBit(pPose->aRotBits, i);
        if (pTrack->pKeys != NULL) {
            SKA_Expand16BitPoint(pTrack->pKeys + nFrame * 3, pTrack->aRange, vFrom);
            SKA_Expand16BitPoint(pTrack->pKeys + nNext * 3, pTrack->aRange, vTo);
            SKA_BlendVec3(vFrom, vTo, pBone->vPos, fBlend);
            BitArray_SetBit(pPose->aPosBits, i);
        }
    }
    if (aBits != NULL) {
        BitArray_MergeArrayWithOr(pPose->aRotBits, pPose->aPosBits, aBits, SKEL_MAX_BONES);
    }
}

// Decodes frame nFrame of a clip into rotations: the bones in its 8-bit frames into p8BitRots, those in
// its 16-bit frames into p16BitRots. A clip kept in ARAM has the frame fetched first. Always returns 1.
static u8 SKAUtil_ExpandSingleFrameToDest(TSkeletonAnimation* pSKA, int nFrame, f32 (*p8BitRots)[4],
                                          f32 (*p16BitRots)[4], u8* pExtra) {
    ARAMTransfer* pTransfer = NULL;
    u8* p8BitFrame;
    u16* p16BitFrame;
    int nSize;

    if (pSKA->b8BitFrames) {
        if (pSKA->uFlags & SKA_IN_ARAM) {
            SKA_WaitAramRead(SKA_StartAramRead((uptr)pSKA->p8BitFrames + pSKA->n8BitStride * nFrame,
                                               gpSKAAram8BitFrame, pSKA->n8BitStride));
            pTransfer = NULL;
            p8BitFrame = gpSKAAram8BitFrame;
            if (pSKA->b16BitFrames) {
                // the 16-bit frame can arrive while the 8-bit one is decoded
                pTransfer = SKA_StartAramRead((uptr)pSKA->p16BitFrames + pSKA->n16BitStride * nFrame * 2,
                                              gpSKAAram16BitFrame, pSKA->n16BitStride * 2);
            }
        } else {
            p8BitFrame = pSKA->p8BitFrames + pSKA->n8BitStride * nFrame;
        }
        SKAUtil_EulerAnglesToQTs8(p8BitFrame, (f32*)p8BitRots, pSKA->n8BitBones, pSKA->p8BitAxes,
                                  pSKA->pBaseAngles);
    }
    if (pSKA->b16BitFrames) {
        if (pSKA->uFlags & SKA_IN_ARAM) {
            nSize = pSKA->n16BitStride * 2;
            if (pTransfer == NULL) {
                pTransfer = SKA_StartAramRead((uptr)pSKA->p16BitFrames + pSKA->n16BitStride * nFrame * 2,
                                              gpSKAAram16BitFrame, nSize);
            }
            SKA_WaitAramRead(pTransfer);
            p16BitFrame = (u16*)gpSKAAram16BitFrame;
            if (pSKA->pKeys != NULL) {
                Mem_cpy(pExtra, gpSKAAram16BitFrame + pSKA->nExtraOffset, pSKA->nExtraBytes);
            }
        } else {
            p16BitFrame = (u16*)(pSKA->p16BitFrames + pSKA->n16BitStride * nFrame * 2);
        }
        SKAUtil_EulerAnglesToQTs16(p16BitFrame, (f32*)p16BitRots, pSKA->n16BitBones, pSKA->p16BitAxes);
    }
    return 1;
}

// Gets a swing clip's profile at fTime into pOut, blending the two frames around it; outside the
// backswing, its first or last frame. Returns 0, leaving pOut alone, when the clip has no profile. The
// swing takes it at the top of the backswing, to start the downswing from there.
int SKA_SampleSwingProfile(TSkeletonAnimation* pSKA, TSwingProfileFrame* pOut, f32 fTime) {
    TSwingProfile* pProfile = pSKA->pSwingProfile;
    f32 fFrame;
    f32 fBlend;
    int nFrame;
    int nNext;

    if (pProfile != NULL) {
        if (fTime < pProfile->fStartTime) {
            fTime = pProfile->fStartTime;
        } else if (fTime > pProfile->fEndTime) {
            fTime = pProfile->fEndTime;
        }
        fFrame = (fTime - pProfile->fStartTime) / pProfile->fFrameTime;
        nFrame = (int)fFrame;
        nNext = nFrame + 1;
        fBlend = fFrame - nFrame;
        if (nFrame > SWINGPROFILE_NUM_FRAMES - 1) {
            fBlend = 0.0f;
            nNext = SWINGPROFILE_NUM_FRAMES - 1;
            nFrame = SWINGPROFILE_NUM_FRAMES - 1;
        } else if (nNext > SWINGPROFILE_NUM_FRAMES - 1) {
            nNext = SWINGPROFILE_NUM_FRAMES - 1;
            fBlend = 0.0f;
        }
        pOut->fUnread2 = fBlend * (pSKA->pSwingProfile->aFrames[nNext].fUnread2 -
                                   pSKA->pSwingProfile->aFrames[nFrame].fUnread2) +
                         pSKA->pSwingProfile->aFrames[nFrame].fUnread2;
        pOut->fDownswingTime = fBlend * (pSKA->pSwingProfile->aFrames[nNext].fDownswingTime -
                                         pSKA->pSwingProfile->aFrames[nFrame].fDownswingTime) +
                               pSKA->pSwingProfile->aFrames[nFrame].fDownswingTime;
        pOut->fUnread1 = fBlend * (pSKA->pSwingProfile->aFrames[nNext].fUnread1 -
                                   pSKA->pSwingProfile->aFrames[nFrame].fUnread1) +
                         pSKA->pSwingProfile->aFrames[nFrame].fUnread1;
        pOut->fDownswingLag = fBlend * (pSKA->pSwingProfile->aFrames[nNext].fDownswingLag -
                                        pSKA->pSwingProfile->aFrames[nFrame].fDownswingLag) +
                              pSKA->pSwingProfile->aFrames[nFrame].fDownswingLag;
        pOut->fUnread3 = fBlend * (pSKA->pSwingProfile->aFrames[nNext].fUnread3 -
                                   pSKA->pSwingProfile->aFrames[nFrame].fUnread3) +
                         pSKA->pSwingProfile->aFrames[nFrame].fUnread3;
        pOut->fArcLen = fBlend * (pSKA->pSwingProfile->aFrames[nNext].fArcLen -
                                  pSKA->pSwingProfile->aFrames[nFrame].fArcLen) +
                        pSKA->pSwingProfile->aFrames[nFrame].fArcLen;
        return 1;
    }
    return 0;
}

// How far a swing clip's swing has come at fTime (the profile's fArcLen there), 0 without a profile.
static f32 SKA_SampleSwingProfileArcLen(TSkeletonAnimation* pSKA, f32 fTime) {
    TSwingProfile* pProfile = pSKA->pSwingProfile;
    f32 fFrame;
    f32 fBlend;
    int nFrame;
    int nNext;

    if (pProfile != NULL) {
        if (fTime <= pProfile->fStartTime) {
            return pProfile->aFrames[0].fArcLen;
        }
        if (fTime >= pProfile->fEndTime) {
            return pProfile->aFrames[SWINGPROFILE_NUM_FRAMES - 1].fArcLen;
        }
        fFrame = (fTime - pProfile->fStartTime) / pProfile->fFrameTime;
        nFrame = (int)fFrame;
        nNext = nFrame + 1;
        fBlend = fFrame - nFrame;
        if (nFrame > SWINGPROFILE_NUM_FRAMES - 1) {
            fBlend = 0.0f;
            nNext = SWINGPROFILE_NUM_FRAMES - 1;
            nFrame = SWINGPROFILE_NUM_FRAMES - 1;
        } else if (nNext > SWINGPROFILE_NUM_FRAMES - 1) {
            nNext = SWINGPROFILE_NUM_FRAMES - 1;
            fBlend = 0.0f;
        }
        return fBlend * (pSKA->pSwingProfile->aFrames[nNext].fArcLen -
                         pSKA->pSwingProfile->aFrames[nFrame].fArcLen) +
               pSKA->pSwingProfile->aFrames[nFrame].fArcLen;
    }
    return 0.0f;
}

// Points a clip at its rotations and position keys, which follow its tracks. The fixed rotations and
// the base angles are always in main memory; the rest follows them, or is at ARAM address uAram when
// that is not 0, and then SKA_Update fetches what it needs and points the tracks at their keys.
static void SKA_DistributePointers(TSkeletonAnimation* pSKA, u32 uAram) {
    u8* pData = pSKA->pFrameData;
    ClipTrack* pTrack;
    int i;
    u16* pKeys;
    f32* pRange;

    if ((uptr)pData & 15) {
        pData = (u8*)(((uptr)pData & ~15) + 16);
    }
    if (pSKA->nFixedRotBytes != 0) {
        pSKA->pFixedRots = (u16*)pData;
        pData += pSKA->nFixedRotBytes;
    } else {
        pSKA->pFixedRots = NULL;
    }
    if (pSKA->nBaseAngleBytes != 0) {
        pSKA->pBaseAngles = (u16*)pData;
        pData += pSKA->nBaseAngleBytes;
    } else {
        pSKA->pBaseAngles = NULL;
    }
    if (uAram != 0) {
        pData = (u8*)uAram;
        pSKA->uFlags |= SKA_IN_ARAM;
    } else {
        pSKA->uFlags &= ~SKA_IN_ARAM;
    }
    pSKA->p16BitFrames = pData;
    pData += pSKA->n16BitBytes;
    if (pSKA->n8BitBytes != 0) {
        pSKA->p8BitFrames = pData;
        pData += pSKA->n8BitBytes;
    } else {
        pSKA->p8BitFrames = NULL;
    }
    if (pSKA->nKeyBytes != 0) {
        pSKA->pRanges = (f32*)pData;
        pData += pSKA->nRangeBytes;
        pSKA->pKeys = (u16*)pData;
    } else {
        pSKA->pKeys = NULL;
        pSKA->pRanges = NULL;
    }
    if (uAram == 0) {
        pKeys = pSKA->pKeys;
        pRange = pSKA->pRanges;
        for (i = 0; i < pSKA->nTracks; i++) {
            pTrack = &pSKA->pTracks[i];
            if (pTrack->uFlags & CLIPTRACK_HAS_KEYS) {
                pTrack->pKeys = pKeys;
                pKeys += pSKA->nFrames * 3;
                pTrack->aRange = pRange;
                pRange += 6;
            } else {
                pTrack->pKeys = NULL;
                pTrack->aRange = NULL;
            }
        }
    } else {
        for (i = 0; i < pSKA->nTracks; i++) {
            pTrack = &pSKA->pTracks[i];
            pTrack->pKeys = NULL;
            pTrack->aRange = NULL;
        }
    }
}

// Byte-swaps a clip's rotations and position keys in place, once the clip points at them. The 8-bit
// frames are single bytes, so they need none.
static void SKA_SwapFrameData(TSkeletonAnimation* pSKA) {
    u8* pSrc;

    pSrc = pSKA->p16BitFrames;
    BYTESWAP_SWAPDATA(&pSrc, pSrc, pSKA->n16BitBytes, 2);
    if (pSKA->n8BitBytes != 0) {
        pSrc = (u8*)pSKA->pBaseAngles;
        BYTESWAP_SWAPDATA(&pSrc, pSrc, pSKA->nBaseAngleBytes, 2);
    }
    if (pSKA->nFixedRotBytes != 0) {
        pSrc = (u8*)pSKA->pFixedRots;
        BYTESWAP_SWAPDATA(&pSrc, pSrc, pSKA->nFixedRotBytes, 2);
    }
    if (pSKA->nKeyBytes != 0) {
        pSrc = (u8*)pSKA->pRanges;
        BYTESWAP_SWAPDATA(&pSrc, pSrc, pSKA->nRangeBytes, 4);
        pSrc = (u8*)pSKA->pKeys;
        BYTESWAP_SWAPDATA(&pSrc, pSrc, pSKA->nKeyBytes, 2);
    }
}

// Byte-swaps a clip's header (the TSkeletonAnimation itself) in place.
static void SKA_SwapHeader(TSkeletonAnimation* pSKA) {
    void* pSrc = pSKA;
    void* pDest = pSKA;
    SwapField aHeader[57] = {
        { 4, 4 }, { 4, 4 }, { 2, 2 }, { 2, 2 }, { 2, 2 }, { 2, 2 }, { 4, 4 }, { 4, 4 },
        { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 2, 2 }, { 2, 2 }, { 4, 4 }, { 4, 4 },
        { 2, 2 }, { 2, 2 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 2, 2 }, { 2, 2 },
        { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
        { 4, 4 }, { 16, 4 }, { 12, 4 }, { 2, 2 }, { 2, 2 }, { 8, -8 }, { 8, 4 }, { 16, 1 },
        { 16, 1 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
        { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
    };

    ByteSwap_Records(&pSrc, &pDest, aHeader, 57, 1);
}

// Byte-swaps nTags of a clip's tags in place.
static void SKA_SwapTags(TSKATag* pTags, int nTags) {
    SwapField aTag[4] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    void* pSrc;
    void* pDest;

    pSrc = pTags;
    pDest = pTags;
    ByteSwap_Records(&pSrc, &pDest, aTag, 4, nTags);
}

// Byte-swaps a clip's swing profile in place: its header, then its frames.
static void SKA_SwapSwingProfile(TSwingProfile* pProfile) {
    SwapField aHeader[4] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aFrame[6] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    void* pSrc;
    void* pDest;

    pSrc = pProfile;
    pDest = pProfile;
    ByteSwap_Records(&pSrc, &pDest, aHeader, 4, 1);
    ByteSwap_Records(&pSrc, &pDest, aFrame, 6, SWINGPROFILE_NUM_FRAMES);
}

// Byte-swaps nTracks of a clip's tracks in place.
static void SKA_SwapTracks(ClipTrack* pTracks, int nTracks) {
    SwapField aTrack[4] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    void* pSrc;
    void* pDest;

    pSrc = pTracks;
    pDest = pTracks;
    ByteSwap_Records(&pSrc, &pDest, aTrack, 4, nTracks);
}

// Byte-swaps the clip at pData and everything after it in place. AnimLib_MergeOverlay then copies the
// clip out piece by piece, part of it to ARAM, so this points the clip only at the pieces that needs, and
// SKA_PatchMemory finishes the copy.
void SKA_SwapClip(u8* pData) {
    TSkeletonAnimation* pSKA = (TSkeletonAnimation*)pData;
    u8* pSrc;
    int nAxisBytes;

    SKA_SwapHeader(pSKA);
    pData += sizeof(TSkeletonAnimation);
    if (pSKA->nTags != 0) {
        SKA_SwapTags((TSKATag*)pData, pSKA->nTags);
        pData += pSKA->nTags * sizeof(TSKATag);
    }
    if (pSKA->uFlags & SKA_HAS_SWING_PROFILE) {
        SKA_SwapSwingProfile((TSwingProfile*)pData);
        pData += sizeof(TSwingProfile);
    }
    SKA_SwapTracks((ClipTrack*)pData, pSKA->nTracks);
    pSKA->pTracks = (ClipTrack*)pData;
    pData += pSKA->nTrackBytes;
    pSKA->pTracksEnd = pData;
    pSKA->pFrameData = pData;
    if ((uptr)pData & 15) {
        pData = (u8*)(((uptr)pData & ~15) + 16);
    }
    if (pSKA->nFixedRotBytes != 0) {
        pSrc = pData;
        pData += pSKA->nFixedRotBytes;
        BYTESWAP_SWAPDATA(&pSrc, pSrc, pSKA->nFixedRotBytes, 2);
    }
    if (pSKA->nBaseAngleBytes != 0) {
        pSrc = pData;
        pData += pSKA->nBaseAngleBytes;
        BYTESWAP_SWAPDATA(&pSrc, pSrc, pSKA->nBaseAngleBytes, 2);
    }
    pSrc = pData;
    pSKA->p16BitFrames = pData;
    pData += pSKA->n16BitBytes;
    BYTESWAP_SWAPDATA(&pSrc, pSrc, pSKA->n16BitBytes, 2);
    if (pSKA->n8BitBytes != 0) {
        pSKA->p8BitFrames = pData;
        pData += pSKA->n8BitBytes;
    }
    if (pSKA->nKeyBytes != 0) {
        pSrc = pData;
        pSKA->pRanges = (f32*)pData;
        BYTESWAP_SWAPDATA(&pSrc, pSrc, pSKA->nRangeBytes, 4);
        pData += pSKA->nRangeBytes;
        pSKA->pKeys = (u16*)pData;
        pSrc = pData;
        BYTESWAP_SWAPDATA(&pSrc, pData, pSKA->nKeyBytes, 2);
        pData += pSKA->nKeyBytes;
    }
    if (pSKA->nMtaLibBytes != 0) {
        pSKA->pMtaLib = (MtaLib*)pData;
        MtaLib_SwapAndLink(pSKA->pMtaLib, NULL);
        pData += pSKA->nMtaLibBytes;
    } else {
        pSKA->pMtaLib = NULL;
    }
    nAxisBytes = (pSKA->nTracks * 2 + 31) / 32 * 4;
    pSKA->p8BitAxes = (u32*)pData;
    pSrc = pData;
    BYTESWAP_SWAPDATA(&pSrc, pData, nAxisBytes, 4);
    pData += nAxisBytes;
    pSKA->p16BitAxes = (u32*)pData;
    pSrc = pData;
    BYTESWAP_SWAPDATA(&pSrc, pData, nAxisBytes, 4);
}

// Makes the clip just read from disc into pData ready to play, all of it in main memory: byte-swaps it in
// place and points it at its data. The clip starts at the first multiple of align bytes in pData; SKA_Free
// frees pData itself. *iSize gets the clip's size when iSize is not NULL.
TSkeletonAnimation* SKA_LoadFromMem(u8* pData, u32* iSize, u32 align) {
    TSkeletonAnimation* pSKA;
    u8* pSrc;
    u32 iOffset;
    int nAxisBytes;

    iOffset = align - ((uptr)pData & (align - 1));
    if (iOffset == align) {
        iOffset = 0;
    }
    pSKA = (TSkeletonAnimation*)(pData + iOffset);
    SKA_SwapHeader((TSkeletonAnimation*)(pData + iOffset));
    pSKA->pMemory = pData;
    pData = (u8*)pSKA + sizeof(TSkeletonAnimation);
    if (pSKA->nTags != 0) {
        pSKA->pTags = (TSKATag*)pData;
        SKA_SwapTags((TSKATag*)pData, pSKA->nTags);
        pData += pSKA->nTags * sizeof(TSKATag);
    }
    if (pSKA->uFlags & SKA_HAS_SWING_PROFILE) {
        pSKA->pSwingProfile = (TSwingProfile*)pData;
        SKA_SwapSwingProfile((TSwingProfile*)pData);
        pData += sizeof(TSwingProfile);
    }
    pSKA->pTracks = (ClipTrack*)pData;
    SKA_SwapTracks((ClipTrack*)pData, pSKA->nTracks);
    pData += pSKA->nTrackBytes;
    pSKA->pTracksEnd = pData;
    pData += pSKA->nFrameDataBytes;
    pSKA->pFrameData = pSKA->pTracksEnd;
    SKA_DistributePointers(pSKA, 0);
    SKA_SwapFrameData(pSKA);
    if (pSKA->nMtaLibBytes != 0) {
        pSKA->pMtaLib = (MtaLib*)pData;
        MtaLib_SwapAndLink(pSKA->pMtaLib, NULL);
        pData += pSKA->nMtaLibBytes;
    } else {
        pSKA->pMtaLib = NULL;
    }
    nAxisBytes = (pSKA->nTracks * 2 + 31) / 32 * 4;
    pSKA->p8BitAxes = (u32*)pData;
    pSrc = pData;
    BYTESWAP_SWAPDATA(&pSrc, pData, nAxisBytes, 4);
    pData += nAxisBytes;
    pSKA->p16BitAxes = (u32*)pData;
    pSrc = pData;
    BYTESWAP_SWAPDATA(&pSrc, pData, nAxisBytes, 4);
    if (iSize != NULL) {
        *iSize = pSKA->nBytes;
    }
    return pSKA;
}

// Makes a clip already byte-swapped (SKA_SwapClip) and copied to its own memory ready to play: points it
// at its data, which follows it, apart from the part at ARAM address uAram (SKA_DistributePointers).
// pMtaLib, p8BitAxes and p16BitAxes are the caller's to set.
TSkeletonAnimation* SKA_PatchMemory(TSkeletonAnimation* pSKA, u32 uAram) {
    u8* pData = (u8*)pSKA + sizeof(TSkeletonAnimation);

    pSKA->pMemory = pSKA;
    if (pSKA->nTags != 0) {
        pSKA->pTags = (TSKATag*)pData;
        pData += pSKA->nTags * sizeof(TSKATag);
    }
    if (pSKA->uFlags & SKA_HAS_SWING_PROFILE) {
        pSKA->pSwingProfile = (TSwingProfile*)pData;
        pData += sizeof(TSwingProfile);
    }
    pSKA->pTracks = (ClipTrack*)pData;
    pData += pSKA->nTrackBytes;
    pSKA->pTracksEnd = pData;
    pSKA->pFrameData = pSKA->pTracksEnd;
    SKA_DistributePointers(pSKA, uAram);
    if (pSKA->nMtaLibBytes != 0) {
        MtaLib_Link(pSKA->pMtaLib);
    }
    return pSKA;
}

// Builds into qOut the rotation of the angles fRoll (about x), fPitch (about y) and fYaw (about z), in
// radians.
static void SKAUtil_EulerAnglesRPY(f32* qOut, f32 fRoll, f32 fPitch, f32 fYaw) {
    f32 fHalfRoll;
    f32 fHalfYaw;
    f32 fHalfPitch;
    f32 fSinRoll;
    f32 fCosRoll;
    f32 fSinPitch;
    f32 fCosPitch;
    f32 fSinYaw;
    f32 fCosYaw;
    f32 fCosRollPitch;

    fHalfRoll = 0.5f * fRoll;
    fSinRoll = sinf(fHalfRoll);
    fCosRoll = cosf(fHalfRoll);
    fHalfYaw = 0.5f * fYaw;
    fSinYaw = sinf(fHalfYaw);
    fCosYaw = cosf(fHalfYaw);
    fHalfPitch = 0.5f * fPitch;
    fSinPitch = sinf(fHalfPitch);
    fCosPitch = cosf(fHalfPitch);
    fCosRollPitch = fCosRoll * fCosPitch;
    qOut[3] = fCosYaw * fCosRollPitch - fSinYaw * (fSinRoll * fSinPitch);
    qOut[0] = fSinYaw * (fCosRoll * fSinPitch) + fSinRoll * (fCosYaw * fCosPitch);
    qOut[1] = fSinYaw * (-fCosPitch * fSinRoll) + fSinPitch * (fCosYaw * fCosRoll);
    qOut[2] = fSinYaw * fCosRollPitch + fSinPitch * (fCosYaw * fSinRoll);
}

// Turns nBones bones' angles (65536 to a turn) into a quaternion each at pDest. A bone has the angles
// its SKAAXIS_* in aAxes says, yaw first. The clips are of a right-handed golfer; for a left-handed
// one (gbSKALeftHanded) yaw and pitch turn the other way, which mirrors the pose.
static void SKAUtil_EulerAnglesToQTs16(u16* pAngles, f32* pDest, s32 nBones, u32* aAxes) {
    int i;
    u64 axis;

    for (i = 0; i < nBones; pDest += 4, i++) {
        axis = SKAAXIS_ALL;
        if (BitArray_TestBit(aAxes, (u32)i * 2)) {
            axis = 1;
        }
        if (BitArray_TestBit(aAxes, (u32)(i * 2) + 1)) {
            axis |= 2;
        }
        switch (axis) {
        case SKAAXIS_YAW:
            if (gbSKALeftHanded) {
                Legacy_Quat_BuildFromYaw(TWOPI * pAngles[0] / 65536.0f, pDest);
            } else {
                Legacy_Quat_BuildFromYaw(-(TWOPI * pAngles[0]) / 65536.0f, pDest);
            }
            pAngles += 1;
            break;
        case SKAAXIS_PITCH:
            if (gbSKALeftHanded) {
                Legacy_Quat_BuildFromPitch(TWOPI * pAngles[0] / 65536.0f, pDest);
            } else {
                Legacy_Quat_BuildFromPitch(-(TWOPI * pAngles[0]) / 65536.0f, pDest);
            }
            pAngles += 1;
            break;
        case SKAAXIS_ROLL:
            Legacy_Quat_BuildFromRoll(-(TWOPI * pAngles[0]) / 65536.0f, pDest);
            pAngles += 1;
            break;
        case SKAAXIS_ALL:
        default:
            if (gbSKALeftHanded) {
                SKAUtil_EulerAnglesRPY(pDest, TWOPI * pAngles[2] / 65536.0f,
                                       -(TWOPI * pAngles[1]) / 65536.0f,
                                       -(TWOPI * pAngles[0]) / 65536.0f);
            } else {
                SKAUtil_EulerAnglesRPY(pDest, TWOPI * pAngles[2] / 65536.0f,
                                       TWOPI * pAngles[1] / 65536.0f,
                                       TWOPI * pAngles[0] / 65536.0f);
            }
            pAngles += 3;
            break;
        }
    }
}

// An 8-bit frame's byte, as radians.
#define DELTA_ANGLE(nDelta)  (TWOPI * (u32)((u16)(nDelta) * 16) / 65536.0f)

// SKAUtil_EulerAnglesToQTs16 for angles stored in a byte each: an angle is the bone's base angle in
// pBase (yaw, pitch and roll for every bone) less 16 times the byte.
static void SKAUtil_EulerAnglesToQTs8(u8* pDelta, f32* pDest, s32 nBones, u32* aAxes, u16* pBase) {
    int i;
    u64 axis;

    for (i = 0; i < nBones; pBase += 3, pDest += 4, i++) {
        axis = SKAAXIS_ALL;
        if (BitArray_TestBit(aAxes, (u32)i * 2)) {
            axis = 1;
        }
        if (BitArray_TestBit(aAxes, (u32)(i * 2) + 1)) {
            axis |= 2;
        }
        switch (axis) {
        case SKAAXIS_YAW:
            if (gbSKALeftHanded) {
                Legacy_Quat_BuildFromYaw(TWOPI * pBase[0] / 65536.0f - DELTA_ANGLE(pDelta[0]), pDest);
            } else {
                Legacy_Quat_BuildFromYaw(-(TWOPI * pBase[0] / 65536.0f - DELTA_ANGLE(pDelta[0])), pDest);
            }
            pDelta += 1;
            break;
        case SKAAXIS_PITCH:
            if (gbSKALeftHanded) {
                Legacy_Quat_BuildFromPitch(TWOPI * pBase[1] / 65536.0f - DELTA_ANGLE(pDelta[0]), pDest);
            } else {
                Legacy_Quat_BuildFromPitch(-(TWOPI * pBase[1] / 65536.0f - DELTA_ANGLE(pDelta[0])), pDest);
            }
            pDelta += 1;
            break;
        case SKAAXIS_ROLL:
            Legacy_Quat_BuildFromRoll(-(TWOPI * pBase[2] / 65536.0f - DELTA_ANGLE(pDelta[0])), pDest);
            pDelta += 1;
            break;
        case SKAAXIS_ALL:
        default:
            if (gbSKALeftHanded) {
                SKAUtil_EulerAnglesRPY(pDest, TWOPI * pBase[2] / 65536.0f - DELTA_ANGLE(pDelta[2]),
                                       -(TWOPI * pBase[1] / 65536.0f - DELTA_ANGLE(pDelta[1])),
                                       -(TWOPI * pBase[0] / 65536.0f - DELTA_ANGLE(pDelta[0])));
            } else {
                SKAUtil_EulerAnglesRPY(pDest, TWOPI * pBase[2] / 65536.0f - DELTA_ANGLE(pDelta[2]),
                                       TWOPI * pBase[1] / 65536.0f - DELTA_ANGLE(pDelta[1]),
                                       TWOPI * pBase[0] / 65536.0f - DELTA_ANGLE(pDelta[0]));
            }
            pDelta += 3;
            break;
        }
    }
}

// Sets whether the clips posed from now on are mirrored, for a left-handed golfer.
void SKA_SetLeftHanded(u8 bLeftHanded) {
    gbSKALeftHanded = bLeftHanded;
}

// Sets each of destArray's numBits bits that sourceArray1 or sourceArray2 has, and clears the others.
void BitArray_MergeArrayWithOr(u32* sourceArray1, u32* sourceArray2, u32* destArray, u32 numBits) {
    u32 i;

    for (i = 0; i < (numBits + 31) >> 5; i++) {
        destArray[i] = sourceArray1[i] | sourceArray2[i];
    }
}

// How far along its backswing a swing clip is at fTime, 0..1; 0 for a clip without a swing profile.
static f32 SKA_GetSwingArcFraction(TSkeletonAnimation* pSKA, f32 fTime) {
    TSwingProfile* pProfile = pSKA->pSwingProfile;

    if (pProfile != NULL) {
        return SKA_SampleSwingProfileArcLen(pSKA, fTime) /
               pProfile->aFrames[SWINGPROFILE_NUM_FRAMES - 1].fArcLen;
    }
    return 0.0f;
}
