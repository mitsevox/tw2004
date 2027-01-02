// AnimStream.c: reading the golfers' pre-shot and reaction clips from disc while they play, rather than
// keeping them all in memory (AnimStream). AnimStream_Init always turns this off, so it never happens. Also
// the packed name codes of skin parts, textures and the like (SKA_PackName).

#include "game.h"
#include "endian.h"

char gAnimStreamRoot[8] = "";          // the folder the stream files' paths start from (empty)

AnimStream* gpAnimStream;

// The groups whose clips the stream reads, and the place each has in its tables.
AnimStreamGroup gAnimStreamGroups[ANIMSTREAM_NUM_GROUPS] = {
    { IGSKA_PRESHOT, 0 },
    { IGSKA_REACTION, 1 },
};

static u8 AnimStream_StartRead(int nSlot, int nPlayer, int nGroupIndex, int nEmotion, int nClub);
static void AnimStream_ReadDoneCallback(int nBytes, int nError);
static void AnimStream_EndRead(u8 bForce);
static void AnimStream_ReadNowDoneCallback(int nBytes, int nError);
static void AnimStream_SizePlayerClips(int nPlayer, TSKALibrary* pOverlay, TSKALibrary* pLib);
static void AnimStream_MarkPlayerClips(int nPlayer, u8 bMark);
static void AnimStream_SizeLibClips(int nPlayer, TSKALibrary* pLib, int nFirstGroup, int nLastGroup,
                                    int nFirstEmotion, int nLastEmotion, int nFirstClub, int nLastClub);
static void AnimStream_ReadPlayerClips(int nPlayer);
static void AnimStream_ReadSharedClips(int nAnimSlot);
static void AnimStream_ReadNow(int hFile, u32 uFileSize, void* pDst, u32 uLen, u32 uOffset);
static void AnimStream_GetFilePath(u8 bShared, int nAnimSlot, int nPlayer, char* szPath);
static int AnimStream_FindSlotPlayer(int nSlot);
static u8 AnimStream_CanReplaceClip(int nPlayer, TSkeletonAnimation* pClip);

// Sets up the stream as a round starts, with no buffers and no player in a slot, and turns it off: the last
// line does so whatever the tests before it find (an online player, a lesson, more than one player).
void AnimStream_Init(void) {
    int i;
    int nPlayer;
    int j;
    int k;
    int m;

    gpAnimStream = Circular_MemAllocFunc(sizeof(AnimStream), MEMTYPE_LOW, 0, "AnimStream.c", 158);
    gpAnimStream->pReadBuf = NULL;
    gpAnimStream->pReadClips = NULL;
    gpAnimStream->pStaging = NULL;
    gpAnimStream->nUnreadBytes = sizeof(AnimStream);
    gpAnimStream->nState = ANIMSTREAM_IDLE;
    for (i = 0; i < ANIMSTREAM_NUM_SLOTS; i++) {
        for (j = 0; j < ANIMSTREAM_NUM_GROUPS; j++) {
            for (k = 0; k < SKAEMOTION_NUM; k++) {
                for (m = 0; m < CLUBCLASS_NUM; m++) {
                    gpAnimStream->aBufs[i][j][k][m].pData = NULL;
                    gpAnimStream->aBufs[i][j][k][m].nSize = -1;
                }
            }
        }
    }
    for (nPlayer = 0; nPlayer < NUM_PLAYER_SLOTS; nPlayer++) {
        gpAnimStream->aPlayers[nPlayer].nSlot = -1;
        for (j = 0; j < ANIMSTREAM_NUM_GROUPS; j++) {
            for (k = 0; k < SKAEMOTION_NUM; k++) {
                for (m = 0; m < CLUBCLASS_NUM; m++) {
                    gpAnimStream->aPlayers[nPlayer].aClips[j][k][m].nCurrent = -1;
                    gpAnimStream->aPlayers[nPlayer].aClips[j][k][m].nMaxSize = -1;
                    gpAnimStream->aPlayers[nPlayer].aClips[j][k][m].bReadNext = 0;
                }
            }
        }
    }
    gpAnimStream->bOn = 1;
    for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
        if (gSession.nController[i] == PLR_CONTROLLER_ONLINE_e) {
            gpAnimStream->bOn = 0;
        }
    }
    if (GM_GetModeType() == GM_Lessons_mode) {
        gpAnimStream->bOn = 0;
    }
    if (gSession.nSplitScreen == 1) {
        gpAnimStream->bOn = 0;
    }
    if (gSession.nNumPlayers > ANIMSTREAM_NUM_SLOTS) {
        gpAnimStream->bOn = 0;
    }
    if (gSession.nNumPlayers > 1) {
        gpAnimStream->bOn = 0;
    }
    gpAnimStream->bOn = 0;
}

void AnimStream_Close(void) {
    int i;
    int j;
    int k;
    int m;

    if (gpAnimStream->pStaging != NULL) {
        Circular_MemFreeFunc(gpAnimStream->pStaging);
    }
    for (i = 0; i < ANIMSTREAM_NUM_SLOTS; i++) {
        for (j = 0; j < ANIMSTREAM_NUM_GROUPS; j++) {
            for (k = 0; k < SKAEMOTION_NUM; k++) {
                for (m = 0; m < CLUBCLASS_NUM; m++) {
                    if (gpAnimStream->aBufs[i][j][k][m].pData != NULL) {
                        Circular_MemFreeFunc(gpAnimStream->aBufs[i][j][k][m].pData);
                    }
                }
            }
        }
    }
    Circular_MemFreeFunc(gpAnimStream);
    gpAnimStream = NULL;
}

// Whether a group's clips for an emotion, a club class and a key come from the stream. With the stream off,
// and outside a round, where there is none, never. It would be the pre-shot routines, and the reactions to
// putts and the best ones to other shots, for no key of their own (nKey -1).
u8 AnimStream_IsStreamed(int nGroup, int nEmotion, int nClub, int nKey) {
    int i;

    if (gpAnimStream == NULL) return 0;
    if (gpAnimStream->bOn == 0) return 0;
    if (nEmotion < 0 || nClub < 0) return 0;
    if (nKey >= 0) return 0;
    if (nGroup == IGSKA_REACTION && nClub != CLUBCLASS_PUTTER && nEmotion != SKAEMOTION_BEST) return 0;
    if (nGroup == IGSKA_PRESHOT) return 1;
    for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
        if (nGroup == gAnimStreamGroups[i].nGroup) return 1;
    }
    return 0;
}

// Never reached. A group's place in the stream's tables, -1 when its clips are never streamed.
static int AnimStream_GetGroupIndex(int nGroup) {
    int i;
    for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
        if (nGroup == gAnimStreamGroups[i].nGroup) {
            return gAnimStreamGroups[i].nIndex;
        }
    }
    return -1;
}

// Never reached. The group at a place in the stream's tables, -1 for none.
static int AnimStream_GetGroup(int nIndex) {
    int i;
    for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
        if (nIndex == gAnimStreamGroups[i].nIndex) {
            return gAnimStreamGroups[i].nGroup;
        }
    }
    return -1;
}

// Called each frame; does nothing with the stream off. It would finish the read under way and start the next
// one marked, the clips of the player who is not up next first.
void AnimStream_Update(void) {
    int nFirstSlot;
    int nSlot;
    int i;
    int nEmotion;
    int nClub;
    int nPlayer;
    int nNextPlayer;

    if (gSession.nGameType != GAMESTATE_IG_PLAY_HOLE) return;
    if (gpAnimStream == NULL) return;
    if (gpAnimStream->bOn == 0) return;
    if (gpAnimStream->nState == ANIMSTREAM_READ) {
        AnimStream_EndRead(0);
    }
    if (gpAnimStream->pReadBuf != NULL) return;
    nNextPlayer = GM_GetHonors();
    if (nNextPlayer == PLAYER_NONE) return;
    if ((nFirstSlot = gpAnimStream->aPlayers[nNextPlayer].nSlot) < 0) {
        nFirstSlot = 0;
    }
    nFirstSlot++;
    nFirstSlot %= ANIMSTREAM_NUM_SLOTS;
    for (nSlot = nFirstSlot; nSlot < ANIMSTREAM_NUM_SLOTS; nSlot++) {
        nPlayer = AnimStream_FindSlotPlayer(nSlot);
        if (nPlayer < 0 || gpAnimStream->pReadBuf != NULL) break;
        for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
            for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
                for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                    if (gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].bReadNext == 1) {
                        gpAnimStream->pReadBuf = &gpAnimStream->aBufs[nSlot][i][nEmotion][nClub];
                        gpAnimStream->pReadClips =
                            &gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub];
                        if (AnimStream_StartRead(nSlot, nPlayer, i, nEmotion, nClub) == 0) {
                            gpAnimStream->pReadBuf = NULL;
                            gpAnimStream->pReadClips = NULL;
                            continue;
                        }
                        return;
                    }
                }
            }
        }
    }
    if (gpAnimStream->pReadBuf != NULL) return;
    for (nSlot = 0; nSlot < nFirstSlot; nSlot++) {
        nPlayer = AnimStream_FindSlotPlayer(nSlot);
        if (nPlayer < 0) return;
        if (gpAnimStream->pReadBuf != NULL) return;
        for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
            for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
                for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                    if (gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].bReadNext == 1) {
                        gpAnimStream->pReadBuf = &gpAnimStream->aBufs[nSlot][i][nEmotion][nClub];
                        gpAnimStream->pReadClips =
                            &gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub];
                        if (AnimStream_StartRead(nSlot, nPlayer, i, nEmotion, nClub) == 0) {
                            gpAnimStream->pReadBuf = NULL;
                            gpAnimStream->pReadClips = NULL;
                            continue;
                        }
                        return;
                    }
                }
            }
        }
    }
}

// Called as a hole closes; does nothing with the stream off. It would finish the read under way.
void AnimStream_WaitForRead(void) {
    if (gSession.nGameType != GAMESTATE_IG_PLAY_HOLE || gpAnimStream == NULL || gpAnimStream->bOn
        == 0) return;
    while (gpAnimStream->nState == ANIMSTREAM_READING) {
        GO_vMinimalMainLoop();
    }
    if (gpAnimStream->nState == ANIMSTREAM_READ) {
        AnimStream_EndRead(1);
    }
}

// Never reached. Would start reading the next of a player's clips for a group, an emotion and a club class,
// in turn, into the staging buffer; 0 when there is only one clip or the read does not start.
static u8 AnimStream_StartRead(int nSlot, int nPlayer, int nGroupIndex, int nEmotion, int nClub) {
    TCharacter* pChar;
    TSKALibrary* pLib;
    ClipRecord* pRec;
    u32 uOffset;
    u32 uFileSize;
    u32 uLen;
    s32 nCount;
    u32 uFlags;
    s32 nRecord;
    char szPath[256];

    uFlags = 0;
    pLib = gPlayers[nPlayer].pCharacterAnim->pLib;
    SKALIB_FindClips(pLib, AnimStream_GetGroup(nGroupIndex), nEmotion, nClub, CLIPKEY_DRIVE, &nCount, &uFlags,
                     NULL, &nRecord);
    if (nCount < 2) return 0;
    gpAnimStream->aPlayers[nPlayer].aClips[nGroupIndex][nEmotion][nClub].nCurrent++;
    if (gpAnimStream->aPlayers[nPlayer].aClips[nGroupIndex][nEmotion][nClub].nCurrent >= nCount) {
        gpAnimStream->aPlayers[nPlayer].aClips[nGroupIndex][nEmotion][nClub].nCurrent = 0;
    }
    pChar = gPlayers[nPlayer].pCharacterAnim;
    nRecord += gpAnimStream->aPlayers[nPlayer].aClips[nGroupIndex][nEmotion][nClub].nCurrent;
    pRec = &pChar->pRecords[nRecord];
    AnimStream_GetFilePath((pRec->uFlags & CLIPRECORD_FROM_LIBRARY) != 0, pChar->nSlot, nPlayer, szPath);
    uOffset = pRec->nFileOffset;
    gpAnimStream->hFile = File_Open(szPath);
    gpAnimStream->nState = ANIMSTREAM_READING;
    gpAnimStream->nReadPlayer = nPlayer;
    uFileSize = File_GetLength(gpAnimStream->hFile);
    if (uFileSize < uOffset + gpAnimStream->pReadBuf->nSize) {
        uLen = uFileSize - uOffset;
        uLen -= uLen & (DVD_SECTOR_SIZE - 1);
    } else {
        uLen = gpAnimStream->pReadBuf->nSize;
    }
    if (File_ReadAsync(gpAnimStream->hFile, gpAnimStream->pStaging, uLen, uOffset,
                       AnimStream_ReadDoneCallback) < 0) {
        File_Close(gpAnimStream->hFile);
        gpAnimStream->hFile = -1;
        return 0;
    }
    return 1;
}

static void AnimStream_ReadDoneCallback(int nBytes, int nError) {
    gpAnimStream->nState = ANIMSTREAM_READ;
    gpAnimStream->nReadBytes = nBytes;
}

// Never reached. Would put the clip just read in its buffer, in place of the one there; while the golfer is
// using that one it waits for a later call, unless bForce.
static void AnimStream_EndRead(u8 bForce) {
    if (gpAnimStream->hFile >= 0) {
        File_Close(gpAnimStream->hFile);
        gpAnimStream->hFile = -1;
    }
    if (bForce || AnimStream_CanReplaceClip(gpAnimStream->nReadPlayer, gpAnimStream->pReadBuf->pData)) {
        if (gpAnimStream->nReadBytes > 0) {
            Mem_cpy(gpAnimStream->pReadBuf->pData, gpAnimStream->pStaging, gpAnimStream->nReadBytes);
            SKA_LoadFromMem(gpAnimStream->pReadBuf->pData, NULL, 16);
        }
        gpAnimStream->pReadClips->bReadNext = 0;
        gpAnimStream->pReadClips = NULL;
        gpAnimStream->nState = ANIMSTREAM_IDLE;
        gpAnimStream->pReadBuf = NULL;
    }
}

// Called before each hole after the first and as each turn begins; does nothing with the stream off.
// With more than two players it would give the next two to play a slot each, taken from the players who have
// them.
void AnimStream_AssignSlots(void) {
    int nFirst;
    int nSecond;
    int i;
    int nHolder;

    if (gpAnimStream == NULL) {
        return;
    }
    if (gpAnimStream->bOn == 0) {
        return;
    }
    if (gpAnimStream->nState == ANIMSTREAM_READ) {
        AnimStream_EndRead(1);
    }
    while (gpAnimStream->nState == ANIMSTREAM_READING) {
        GO_vMinimalMainLoop();
    }
    if (gpAnimStream->nState == ANIMSTREAM_READ) {
        AnimStream_EndRead(0);
    }
    if (gSession.nNumPlayers > ANIMSTREAM_NUM_SLOTS) {
        nFirst = GM_GetHonors();
        nSecond = GM_GetSecondHonors();
        if (nFirst != PLAYER_NONE) {
            if (gpAnimStream->aPlayers[nFirst].nSlot < 0) {
                for (i = 0; i < ANIMSTREAM_NUM_SLOTS; i++) {
                    nHolder = AnimStream_FindSlotPlayer(i);
                    if (nHolder != nSecond) {
                        AnimStream_MarkPlayerClips(nFirst, 1);
                        gpAnimStream->aPlayers[nFirst].nSlot = i;
                        if (nHolder >= 0) {
                            gpAnimStream->aPlayers[nHolder].nSlot = -1;
                            AnimStream_MarkPlayerClips(nHolder, 1);
                        }
                    }
                }
            }
            AnimStream_ReadPlayerClips(nFirst);
        }
        if (nSecond != PLAYER_NONE) {
            if (gpAnimStream->aPlayers[nSecond].nSlot < 0) {
                for (i = 0; i < ANIMSTREAM_NUM_SLOTS; i++) {
                    nHolder = AnimStream_FindSlotPlayer(i);
                    if (nHolder != nSecond && nHolder != nFirst) {
                        AnimStream_MarkPlayerClips(nSecond, 1);
                        gpAnimStream->aPlayers[nSecond].nSlot = i;
                        if (nHolder >= 0) {
                            gpAnimStream->aPlayers[nHolder].nSlot = -1;
                            AnimStream_MarkPlayerClips(nHolder, 1);
                        }
                    }
                }
            }
        }
    }
}

// Never reached. Would mark all of a player's streamed clips to be read, or not.
static void AnimStream_MarkPlayerClips(int nPlayer, u8 bMark) {
    int i;
    int nEmotion;
    int nClub;
    int nGroup;

    for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
        nGroup = AnimStream_GetGroup(i);
        for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
            for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                if (AnimStream_IsStreamed(nGroup, nEmotion, nClub, -1) &&
                    gpAnimStream->aBufs[0][i][nEmotion][nClub].nSize > 0) {
                    gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].bReadNext = bMark;
                }
            }
        }
    }
}

// Never reached. Would mark a player's clips for a group, a club class and an emotion to have the next one
// read.
static void AnimStream_MarkClips(int nPlayer, int nSlot, int nGroup, int nClub, int nEmotion) {
    int nGroupIndex = AnimStream_GetGroupIndex(nGroup);
    if (nGroupIndex >= 0) {
        gpAnimStream->aPlayers[nPlayer].aClips[nGroupIndex][nEmotion][nClub].bReadNext = 1;
    }
}

// Never reached. Would mark the clips a player streams (CLIPRECORD_STREAMED) and find the size of the largest
// for each group, emotion and club class: the golfer's own clips (pOverlay), and the shared ones (pLib) where
// the golfer has none or keeps both.
static void AnimStream_SizePlayerClips(int nPlayer, TSKALibrary* pOverlay, TSKALibrary* pLib) {
    int i;
    int nGroup;
    int nEmotion;
    int nClub;
    int nNode;
    TSKALIBStateHeader* pGroupNode;
    TSKALIBEmotion* pEmotionNode;
    s16* pIndex;
    int k;
    AnimLeaf* pLeaf;
    int nSize;
    TSKALIBClub* pClub;
    ClipRecord* pRec;

    if (gpAnimStream->bOn == 0) return;
    for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
        for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
            for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nMaxSize = 0;
            }
        }
    }
    for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
        nGroup = gAnimStreamGroups[i].nGroup;
        nNode = pOverlay->aGroups[nGroup];
        if (nNode < 0) {
            AnimStream_SizeLibClips(nPlayer, pLib, i, i, 0, SKAEMOTION_NUM - 1, 0, CLUBCLASS_NUM - 1);
            continue;
        }
        pGroupNode = (TSKALIBStateHeader*)(pOverlay->pTree + nNode);
        for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
            if (pGroupNode->aEmotions[nEmotion] < 0) {
                AnimStream_SizeLibClips(nPlayer, pLib, i, i, nEmotion, nEmotion, 0, CLUBCLASS_NUM - 1);
                continue;
            }
            pEmotionNode = (TSKALIBEmotion*)(pOverlay->pTree + pGroupNode->aEmotions[nEmotion]);
            for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                if (!AnimStream_IsStreamed(nGroup, nEmotion, nClub, -1)) continue;
                if (pEmotionNode->aClubs[nClub] < 0) {
                    AnimStream_SizeLibClips(nPlayer, pLib, i, i, nEmotion, nEmotion, nClub, nClub);
                    continue;
                }
                pClub = (TSKALIBClub*)(pOverlay->pTree + pEmotionNode->aClubs[nClub]);
                if (pClub->uFlags & SKALIBCLUB_ADD_LIBRARY) {
                    AnimStream_SizeLibClips(nPlayer, pLib, i, i, nEmotion, nEmotion, nClub, nClub);
                }
                if (pClub->nDefault >= 0) {
                    pLeaf = (AnimLeaf*)(pOverlay->pTree + pClub->nDefault);
                    pIndex = &pOverlay->pIndex[pLeaf->nFirst];
                    for (k = 0; k < pLeaf->nCount; k++) {
                        pRec = &pOverlay->pRecords[*pIndex];
                        pRec->uFlags |= CLIPRECORD_STREAMED;
                        nSize = pRec->nFileBytes;
                        if (pRec->nFileBytes
                            > gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nMaxSize) {
                            if (nSize % DVD_SECTOR_SIZE != 0) {
                                nSize += DVD_SECTOR_SIZE - nSize % DVD_SECTOR_SIZE;
                            }
                            gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nMaxSize = nSize;
                        }
                        pIndex++;
                    }
                }
            }
        }
    }
}

// Never reached. AnimStream_SizePlayerClips's part for the shared clips, over a range of groups (by their
// place in the stream's tables), emotions and club classes.
static void AnimStream_SizeLibClips(int nPlayer, TSKALibrary* pLib, int nFirstGroup, int nLastGroup,
                                    int nFirstEmotion, int nLastEmotion, int nFirstClub, int nLastClub) {
    int nGroup;
    int i;
    int nEmotion;
    int nClub;
    int nNode;
    TSKALIBStateHeader* pGroupNode;
    TSKALIBEmotion* pEmotionNode;
    s16* pIndex;
    int k;
    AnimLeaf* pLeaf;
    int nSize;
    TSKALIBClub* pClub;
    ClipRecord* pRec;

    if (gpAnimStream->bOn == 0) return;
    for (i = nFirstGroup; i <= nLastGroup; i++) {
        nGroup = gAnimStreamGroups[i].nGroup;
        nNode = pLib->aGroups[nGroup];
        if (nNode < 0) continue;
        pGroupNode = (TSKALIBStateHeader*)(pLib->pTree + nNode);
        for (nEmotion = nFirstEmotion; nEmotion <= nLastEmotion; nEmotion++) {
            if (pGroupNode->aEmotions[nEmotion] < 0) continue;
            pEmotionNode = (TSKALIBEmotion*)(pLib->pTree + pGroupNode->aEmotions[nEmotion]);
            for (nClub = nFirstClub; nClub <= nLastClub; nClub++) {
                if (!AnimStream_IsStreamed(nGroup, nEmotion, nClub, -1)) continue;
                if (pEmotionNode->aClubs[nClub] < 0) continue;
                pClub = (TSKALIBClub*)(pLib->pTree + pEmotionNode->aClubs[nClub]);
                if (pClub->nDefault < 0) continue;
                pLeaf = (AnimLeaf*)(pLib->pTree + pClub->nDefault);
                pIndex = &pLib->pIndex[pLeaf->nFirst];
                for (k = 0; k < pLeaf->nCount; k++) {
                    pRec = &pLib->pRecords[*pIndex];
                    pRec->uFlags |= CLIPRECORD_STREAMED;
                    nSize = pRec->nFileBytes;
                    if (pRec->nFileBytes
                        > gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nMaxSize) {
                        if (nSize % DVD_SECTOR_SIZE != 0) {
                            nSize += DVD_SECTOR_SIZE - nSize % DVD_SECTOR_SIZE;
                        }
                        gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nMaxSize = nSize;
                    }
                    pIndex++;
                }
            }
        }
    }
}

// Does nothing with the stream off. It would allocate each slot's buffers, one for each group, emotion and
// club class, big enough for any player's clip there, and the staging buffer.
void AnimStream_AllocBuffers(void) {
    int nLargest = 0;
    int i;
    int nEmotion;
    int nClub;
    int nPlayer;
    int nBufSize;
    int nClipSize;
    int j;

    if (gpAnimStream->bOn == 0) return;
    for (nPlayer = 0; nPlayer < gSession.nNumPlayers; nPlayer++) {
        gpAnimStream->aUnreadPlayerBytes[nPlayer] = 0;
    }
    for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
        for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
            for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                nBufSize = 0;
                for (nPlayer = 0; nPlayer < gSession.nNumPlayers; nPlayer++) {
                    gpAnimStream->aUnreadPlayerBytes[nPlayer] +=
                        gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nMaxSize;
                    nClipSize = gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nMaxSize;
                    if (nClipSize > nLargest) {
                        nLargest = nClipSize;
                    }
                    if (nClipSize > nBufSize) {
                        nBufSize = nClipSize;
                    }
                }
                if (nBufSize > 0) {
                    for (j = 0; j < ANIMSTREAM_NUM_SLOTS; j++) {
                        gpAnimStream->aBufs[j][i][nEmotion][nClub].pData =
                            Circular_MemAllocFunc(nBufSize, MEMTYPE_LOW, 64, "AnimStream.c", 1005);
                        gpAnimStream->aBufs[j][i][nEmotion][nClub].nSize = nBufSize;
                        gpAnimStream->nUnreadBytes += nBufSize;
                    }
                }
            }
        }
    }
    if (nLargest > 0) {
        gpAnimStream->pStaging = Circular_MemAllocFunc(nLargest, MEMTYPE_LOW, 64, "AnimStream.c", 1018);
        gpAnimStream->nUnreadStagingSize = nLargest;
        gpAnimStream->nUnreadBytes += nLargest;
    }
}

// Does nothing with the stream off. It would size the streamed clips of the players whose golfers use an
// animation slot (ANIM_SLOT_; -1 for all).
void AnimStream_SizeSlotClips(int nAnimSlot) {
    int i;

    if (gpAnimStream->bOn == 0) return;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (nAnimSlot == -1 || nAnimSlot == gPlayers[i].pCharacterAnim->nSlot) {
            AnimStream_SizePlayerClips(i, SKALIB_GetCharacterOverlay(gPlayers[i].pCharacterAnim),
                                       SKALIB_GetCharacterSlotLibrary(gPlayers[i].pCharacterAnim));
        }
    }
}

// Never reached: it is only called for a streamed clip (AnimStream_IsStreamed). Would give the clip in the
// player's buffer, or the neutral one where the emotion has none, and mark the next one to be read.
void* AnimStream_GetClip(int nPlayer, int nGroup, int nEmotion, int nClub) {
    int nGroupIndex;
    int nHolder;
    void* pData;
    int i;
    int nUsedEmotion = nEmotion;

    nGroupIndex = AnimStream_GetGroupIndex(nGroup);
    if (gpAnimStream->aPlayers[nPlayer].nSlot == -1) {
        if (nPlayer < ANIMSTREAM_NUM_SLOTS) {
            for (i = nPlayer; i < ANIMSTREAM_NUM_SLOTS; i++) {
                nHolder = AnimStream_FindSlotPlayer(i);
                if (nHolder != nPlayer) {
                    gpAnimStream->aPlayers[nPlayer].nSlot = i;
                    gpAnimStream->aPlayers[nHolder].nSlot = -1;
                    break;
                }
            }
        } else {
            return NULL;
        }
    }
    pData = gpAnimStream->aBufs[gpAnimStream->aPlayers[nPlayer].nSlot][nGroupIndex][nEmotion][nClub].pData;
    if (pData == NULL) {
        pData = gpAnimStream->aBufs[gpAnimStream->aPlayers[nPlayer].nSlot][nGroupIndex]
                                  [SKAEMOTION_NEUTRAL][nClub].pData;
        nUsedEmotion = SKAEMOTION_NEUTRAL;
    }
    AnimStream_MarkClips(nPlayer, gpAnimStream->aPlayers[nPlayer].nSlot, nGroup, nClub, nUsedEmotion);
    Character_ClearKeyFrameBuffers(gPlayers[nPlayer].pCharacterAnim);
    return pData;
}

// Does nothing with the stream off. It would start each of the players' streamed clips at a random one.
void AnimStream_RandomizeClips(void) {
    int i;
    int nGroupIndex;
    int nEmotion;
    int nClub;
    TCharacter* pChar;
    s32 nCount;
    u32 uFlags;

    if (gpAnimStream->bOn != 0) {
        for (i = 0; i < gSession.nNumPlayers; i++) {
            pChar = gPlayers[i].pCharacterAnim;
            for (nGroupIndex = 0; nGroupIndex < ANIMSTREAM_NUM_GROUPS; nGroupIndex++) {
                for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
                    for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                        if (gpAnimStream->aPlayers[i].aClips[nGroupIndex][nEmotion][nClub].nMaxSize > 0) {
                            SKALIB_FindClips(pChar->pLib, AnimStream_GetGroup(nGroupIndex), nEmotion, nClub,
                                             CLIPKEY_DRIVE, &nCount, &uFlags, NULL, NULL);
                            if (nCount > 0) {
                                gpAnimStream->aPlayers[i].aClips[nGroupIndex][nEmotion][nClub].nCurrent =
                                    Misc_RandFunc(RANDOM_PRESENTATION) % nCount;
                            }
                        }
                    }
                }
            }
        }
    }
}

// Never reached. Would read all of a player's marked clips at once, waiting for each: the golfer's own file
// first, then the one the golfers of the same animation slot share.
static void AnimStream_ReadPlayerClips(int nPlayer) {
    TCharacter* pChar;
    TSKALibrary* pLib;
    ClipRecord* pRecords;
    int nSlot;
    int i;
    int nEmotion;
    int nClub;
    int nAnimSlot;
    u32 uFileSize;
    s32 nCount;
    u32 uFlags;
    s32 nRecord;
    char szPath[256];

    uFlags = 0;
    if (gpAnimStream->bOn == 0) return;
    pChar = gPlayers[nPlayer].pCharacterAnim;
    nAnimSlot = pChar->nSlot;
    pRecords = pChar->pRecords;
    nSlot = gpAnimStream->aPlayers[nPlayer].nSlot;
    pLib = pChar->pLib;
    AnimStream_GetFilePath(0, pChar->nSlot, nPlayer, szPath);
    gpAnimStream->hFile = File_Open(szPath);
    uFileSize = File_GetLength(gpAnimStream->hFile);
    for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
        for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
            for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                if (gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nMaxSize > 0 &&
                    gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].bReadNext != 0) {
                    SKALIB_FindClips(pLib, AnimStream_GetGroup(i), nEmotion, nClub, CLIPKEY_DRIVE, &nCount,
                                     &uFlags, NULL, &nRecord);
                    if (nCount > 0) {
                        nRecord += gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nCurrent;
                        if (!(pRecords[nRecord].uFlags & CLIPRECORD_FROM_LIBRARY)) {
                            AnimStream_ReadNow(gpAnimStream->hFile, uFileSize,
                                               gpAnimStream->aBufs[nSlot][i][nEmotion][nClub].pData,
                                               gpAnimStream->aBufs[nSlot][i][nEmotion][nClub].nSize,
                                               pRecords[nRecord].nFileOffset);
                            gpAnimStream->aBufs[nSlot][i][nEmotion][nClub].pData =
                                SKA_LoadFromMem(gpAnimStream->aBufs[nSlot][i][nEmotion][nClub].pData, NULL,
                                                16);
                            gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].bReadNext = 0;
                        }
                    }
                }
            }
        }
    }
    File_Close(gpAnimStream->hFile);
    gpAnimStream->hFile = -1;

    AnimStream_GetFilePath(1, nAnimSlot, 0, szPath);
    gpAnimStream->hFile = File_Open(szPath);
    uFileSize = File_GetLength(gpAnimStream->hFile);
    for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
        for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
            for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                if (gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nMaxSize > 0 &&
                    gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].bReadNext != 0) {
                    SKALIB_FindClips(pLib, AnimStream_GetGroup(i), nEmotion, nClub, CLIPKEY_DRIVE, &nCount,
                                     &uFlags, NULL, &nRecord);
                    if (nCount > 0) {
                        nRecord += gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nCurrent;
                        if (pRecords[nRecord].uFlags & CLIPRECORD_FROM_LIBRARY) {
                            AnimStream_ReadNow(gpAnimStream->hFile, uFileSize,
                                               gpAnimStream->aBufs[nSlot][i][nEmotion][nClub].pData,
                                               gpAnimStream->aBufs[nSlot][i][nEmotion][nClub].nSize,
                                               pRecords[nRecord].nFileOffset);
                            gpAnimStream->aBufs[nSlot][i][nEmotion][nClub].pData =
                                SKA_LoadFromMem(gpAnimStream->aBufs[nSlot][i][nEmotion][nClub].pData, NULL,
                                                16);
                            gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].bReadNext = 0;
                        }
                    }
                }
            }
        }
    }
    File_Close(gpAnimStream->hFile);
    gpAnimStream->hFile = -1;
}

// Does nothing with the stream off. It would give the first two players a slot each and read the first clip
// of each group, emotion and club class they stream, waiting for each.
void AnimStream_ReadFirstClips(void) {
    TCharacter* pChar;
    int nPlayer;
    TSKALibrary* pLib;
    ClipRecord* pRecords;
    int i;
    int nEmotion;
    int nClub;
    u32 uFileSize;
    s32 nCount;
    u32 uFlags;
    s32 nRecord;
    char szPath[256];

    uFlags = 0;
    if (gpAnimStream->bOn == 0) return;
    for (nPlayer = 0; nPlayer < gSession.nNumPlayers && nPlayer < ANIMSTREAM_NUM_SLOTS; nPlayer++) {
        gpAnimStream->aPlayers[nPlayer].nSlot = nPlayer;
        pChar = gPlayers[nPlayer].pCharacterAnim;
        pLib = pChar->pLib;
        pRecords = pChar->pRecords;
        AnimStream_GetFilePath(0, pChar->nSlot, nPlayer, szPath);
        gpAnimStream->hFile = File_Open(szPath);
        uFileSize = File_GetLength(gpAnimStream->hFile);
        for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
            for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
                for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                    if (gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nMaxSize > 0) {
                        SKALIB_FindClips(pLib, AnimStream_GetGroup(i), nEmotion, nClub, CLIPKEY_DRIVE,
                                         &nCount, &uFlags, NULL, &nRecord);
                        if (nCount > 0) {
                            nRecord += gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nCurrent;
                            if (!(pRecords[nRecord].uFlags & CLIPRECORD_FROM_LIBRARY)) {
                                AnimStream_ReadNow(gpAnimStream->hFile, uFileSize,
                                                   gpAnimStream->aBufs[nPlayer][i][nEmotion][nClub].pData,
                                                   gpAnimStream->aBufs[nPlayer][i][nEmotion][nClub].nSize,
                                                   pRecords[nRecord].nFileOffset);
                                gpAnimStream->aBufs[nPlayer][i][nEmotion][nClub].pData =
                                    SKA_LoadFromMem(gpAnimStream->aBufs[nPlayer][i][nEmotion][nClub].pData,
                                                    NULL, 16);
                                gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].bReadNext = 0;
                            }
                        }
                    }
                }
            }
        }
        File_Close(gpAnimStream->hFile);
        gpAnimStream->hFile = -1;
    }
    AnimStream_ReadSharedClips(ANIM_SLOT_MALE);
    AnimStream_ReadSharedClips(ANIM_SLOT_FEMALE);
}

// Never reached. AnimStream_ReadFirstClips's part for the clips in the file that the golfers of an animation
// slot share.
static void AnimStream_ReadSharedClips(int nAnimSlot) {
    TCharacter* pChar;
    int nPlayer;
    TSKALibrary* pLib;
    ClipRecord* pRecords;
    ClipRecord* pRec;
    int i;
    int nEmotion;
    int nClub;
    s32 nCount;
    u32 uFlags;
    s32 nRecord;
    char szPath[256];
    u32 uFileSize;

    uFlags = 0;
    if (gpAnimStream->bOn == 0) return;
    AnimStream_GetFilePath(1, nAnimSlot, 0, szPath);
    gpAnimStream->hFile = File_Open(szPath);
    uFileSize = File_GetLength(gpAnimStream->hFile);
    for (nPlayer = 0; nPlayer < gSession.nNumPlayers && nPlayer < ANIMSTREAM_NUM_SLOTS; nPlayer++) {
        pChar = gPlayers[nPlayer].pCharacterAnim;
        if (nAnimSlot != pChar->nSlot) continue;
        pLib = pChar->pLib;
        pRecords = pChar->pRecords;
        for (i = 0; i < ANIMSTREAM_NUM_GROUPS; i++) {
            for (nEmotion = 0; nEmotion < SKAEMOTION_NUM; nEmotion++) {
                for (nClub = 0; nClub < CLUBCLASS_NUM; nClub++) {
                    if (gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nMaxSize > 0) {
                        SKALIB_FindClips(pLib, AnimStream_GetGroup(i), nEmotion, nClub, CLIPKEY_DRIVE,
                                         &nCount, &uFlags, NULL, &nRecord);
                        if (nCount > 0) {
                            nRecord += gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].nCurrent;
                            pRec = &pRecords[nRecord];
                            if (pRec->uFlags & CLIPRECORD_FROM_LIBRARY) {
                                AnimStream_ReadNow(gpAnimStream->hFile, uFileSize,
                                                   gpAnimStream->aBufs[nPlayer][i][nEmotion][nClub].pData,
                                                   gpAnimStream->aBufs[nPlayer][i][nEmotion][nClub].nSize,
                                                   pRec->nFileOffset);
                                gpAnimStream->aBufs[nPlayer][i][nEmotion][nClub].pData =
                                    SKA_LoadFromMem(gpAnimStream->aBufs[nPlayer][i][nEmotion][nClub].pData,
                                                    NULL, 16);
                                gpAnimStream->aPlayers[nPlayer].aClips[i][nEmotion][nClub].bReadNext = 0;
                            }
                        }
                    }
                }
            }
        }
    }
    File_Close(gpAnimStream->hFile);
    gpAnimStream->hFile = -1;
}

// Never reached. Would read from a file and wait until it is done. A read that would pass the end of the file
// is cut to the whole sectors left.
static void AnimStream_ReadNow(int hFile, u32 uFileSize, void* pDst, u32 uLen, u32 uOffset) {
    if (uFileSize < uOffset + uLen) {
        uLen = uFileSize - uOffset;
        uLen -= uLen & (DVD_SECTOR_SIZE - 1);
    }
    gpAnimStream->bReadDone = 0;
    File_ReadAsync(hFile, pDst, uLen, uOffset, AnimStream_ReadNowDoneCallback);
    do {
        GO_vMinimalMainLoop();
    } while (gpAnimStream->bReadDone == 0);
}

static void AnimStream_ReadNowDoneCallback(int nBytes, int nError) {
    gpAnimStream->bReadDone = 1;
    gpAnimStream->nReadBytes = nBytes;
}

// Never reached. The player who has a stream slot, -1 for none.
static int AnimStream_FindSlotPlayer(int nSlot) {
    int i;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (gpAnimStream->aPlayers[i].nSlot == nSlot) {
            return i;
        }
    }
    return -1;
}

// Never reached. Whether a player's clip can give up its buffer: always when it is not the player's turn, and
// else when the golfer is not playing the clip or its face morphs and does not keep it for a reaction or a
// tap-in.
static u8 AnimStream_CanReplaceClip(int nPlayer, TSkeletonAnimation* pClip) {
    if (gCurrentPlayer != nPlayer) return 1;
    if (SKABlender_HasClip(&gPlayers[nPlayer].pCharacterAnim->blend, pClip)) return 0;
    if (SKABlender_HasMtaLib(&gPlayers[nPlayer].pCharacterAnim->morphBlend, pClip->pMtaLib)) return 0;
    if (gPlayers[nPlayer].pCharacterAnim->pReactionClip == pClip
        || gPlayers[nPlayer].pCharacterAnim->pTapInClip == pClip) return 0;
    return 1;
}

// Never reached. The path of a file of clips: the one that the male or the female golfers share, or the
// player's golfer's own.
static void AnimStream_GetFilePath(u8 bShared, int nAnimSlot, int nPlayer, char* szPath) {
    if (bShared) {
        if (nAnimSlot == ANIM_SLOT_MALE) {
            sprintf(szPath, "%sdata\\CharStrm\\AnimGlob\\male.sac", gAnimStreamRoot);
            return;
        }
        sprintf(szPath, "%sdata\\CharStrm\\AnimGlob\\female.sac", gAnimStreamRoot);
        return;
    }
    sprintf(szPath, "%sdata\\CharStrm\\AnimChar\\%02dchr.sac", gAnimStreamRoot,
            Character_GetGolferModelID(nPlayer) + 1);
}

// Each character's digit in a name code, -1 for one that no code can hold. A capital has its small letter's.
s32 gSKANameCodes[SKA_NAME_NUM_CODES] = {
    0,  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 1,  -1, 2,  -1, -1,
    3,  4,  5,  6,  7,  8,  9,  10, 11, 12, -1, -1, -1, -1, -1, -1,
    -1, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27,
    28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, -1, -1, -1, -1, 39,
    -1, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27,
    28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, -1, -1, -1, -1, -1,
};

// The character of each digit in a name code.
char gSKANameChars[SKA_NAME_NUM_CHARS] = "\0+-0123456789abcdefghijklmnopqrstuvwxyz_";

// Packs a name of up to 12 characters into a name code: a number with a base-40 digit for each, its bytes
// then reversed. A character with no digit becomes '_'. Returns 0, 1 when the name is too long and its end is
// dropped, else 2 when a character was replaced; no caller looks.
int SKA_PackName(u64* pId, const char* szName) {
    int nResult = 0;
    int i;
    char nChar;
    int bValid;
    u8 aBytes[8];

    *pId = 0;
    for (i = 0; i < SKA_NAME_LENGTH; i++) {
        if (*szName != '\0') {
            nChar = *szName;
            bValid = 0;
            if (nChar < SKA_NAME_NUM_CODES && gSKANameCodes[nChar] != -1) {
                bValid = 1;
            }
            if (!bValid) {
                nChar = '_';
                nResult = 2;
            }
            szName++;
            *pId *= SKA_NAME_NUM_CHARS;
            *pId += gSKANameCodes[nChar];
        } else {
            *pId *= SKA_NAME_NUM_CHARS;
        }
    }
    if (*szName != '\0') {
        nResult = 1;
    }
    for (i = 0; i < 8; i++) {
        aBytes[7 - i] = ((u8*)pId)[i];
    }
    memcpy(pId, aBytes, sizeof(u64));
    return nResult;
}

// The name in a code whose bytes are not reversed, in small letters. szName takes SKA_NAME_LENGTH + 1 bytes.
void SKA_UnpackName(u64* pId, char* szName) {
    int i;
    u64 uId = *pId;

    szName[SKA_NAME_LENGTH] = '\0';
    for (i = SKA_NAME_LENGTH - 1; i >= 0; i--) {
        szName[i] = gSKANameChars[uId % SKA_NAME_NUM_CHARS];
        uId /= SKA_NAME_NUM_CHARS;
    }
}

// The name in a code as SKA_PackName makes it.
void SKA_UnpackSwappedName(u64* pId, char* szName) {
    u64 uId = *pId;
    u8* pSrc = (u8*)&uId;

    BYTESWAP_SWAPDATA(&pSrc, (u8*)&uId, sizeof(u64), sizeof(u64));
    SKA_UnpackName(&uId, szName);
}
