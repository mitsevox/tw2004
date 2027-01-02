// mtalib.c: the morph animation libraries (MtaLib), which animate a golfer's morph weights. They come
// in 'MAL ' banks from the stream files, in groups to pick one from at random; a clip can also carry
// its own. The file also holds the names of the bones.

#include "charstate.h"

#define MTALIB_NUM_BANKS 2

static MalBank* gMtaLibBanks[MTALIB_NUM_BANKS];     // by the 'MAL ' object's id
static int gMtaLibBytes;                // bytes allocated for the banks and libraries, not the arrays of
                                        // pointers to them; never read
static u8 gMtaLibUnread[200];

char* gSkelBoneNames[SKEL_NUM_BONE_IDS + 1] = {
    "", "root", "ctrgrav", "waist", "s1", "s2", "s3", "s4", "s5", "neck", "head", "tail1", "tail2",
    "tail3", "tail4", "skull", "rcolr", "rshld", "rbictwst", "relb", "r4rm", "rwrst", "rf1", "rf2",
    "rf3", "ri1", "ri2", "ri3", "rt1", "rt2", "rt3", "rslvBjnt", "rslvFjnt", "rslvHjnt", "rshlddef",
    "lcolr", "lshld", "lbictwst", "lelb", "l4rm", "lwrst", "lf1", "lf2", "lf3", "li1", "li2", "li3",
    "lt1", "lt2", "lt3", "lslvBjnt", "lslvFjnt", "lslvHjnt", "lshlddef", "rhip", "rthitwst",
    "rknee", "rankl", "rtoe", "ropnt1", "ropnt2", "ropnt3", "rbpnt1", "rbpnt2", "rbpnt3", "rfpnt1",
    "rfpnt2", "rfpnt3", "lhip", "lthitwst", "lknee", "lankl", "ltoe", "lopnt1", "lopnt2", "lopnt3",
    "lbpnt1", "lbpnt2", "lbpnt3", "lfpnt1", "lfpnt2", "lfpnt3", "IGdriver", "clubhead", "GBall1",
    "tail5", "tail6", "rboob", "lboob", NULL,
};

static void MtaLib_FreeBank(MalBank* pBank);

// The entry's values at the two frames around fTime into *pfValueA and *pfValueB; returns how far
// fTime is from the first frame to the second, 0..1. A time outside the entry gets its first or last
// frame.
static f32 MtaLib_GetEntryFrames(MtaEntry* pEntry, f32* pfValueA, f32* pfValueB, f32 fTime) {
    f32 fFrame;
    int nLastFrame;
    int nFrameA;
    int nFrameB;
    f32 fBlend;
    f32 fRange;

    if (fTime < 0.0f) {
        fTime = 0.0f;
    }
    fFrame = fTime / pEntry->fFrameTime;
    nLastFrame = pEntry->nLastFrame;
    nFrameA = (int)fFrame;
    nFrameB = nFrameA + 1;
    fBlend = fFrame - (f32)nFrameA;
    if (nFrameA > nLastFrame) {
        fBlend = 0.0f;
        nFrameB = nLastFrame;
        nFrameA = nLastFrame;
    } else if (nFrameB > nLastFrame) {
        nFrameB = nLastFrame;
        fBlend = 0.0f;
    }
    fRange = pEntry->fHigh - pEntry->fLow;
    if (fRange != 0.0f) {
        *pfValueA = fRange * (pEntry->pData[nFrameA] / 256.0f) + pEntry->fLow;
        *pfValueB = fRange * (pEntry->pData[nFrameB] / 256.0f) + pEntry->fLow;
    } else {
        *pfValueA = pEntry->fLow;
        *pfValueB = pEntry->fLow;
    }
    return fBlend;
}

// Sets morph nMorph's weight in pBlock from the entry at fTime and marks the morph set. pPose and
// fWeight are not read.
static void MtaLib_ApplyEntry(MtaEntry* pEntry, SkelPoseBlock* pBlock, int nMorph, SkelPose1* pPose,
                              f32 fTime, f32 fWeight) {
    f32 fValueA;
    f32 fValueB;
    f32 fBlend;

    fBlend = MtaLib_GetEntryFrames(pEntry, &fValueA, &fValueB, fTime);
    pBlock->aMorphWeights[nMorph] = fBlend * (fValueB - fValueA) + fValueA;
    BitArray_SetBit(pBlock->aBits, nMorph);
}

// Sets every morph weight the library pLib drives to its value at fTime, in pPose. pChar is not read;
// always returns 0.
int MtaLib_ApplyToPose(TCharacter* pChar, MtaLib* pLib, SkelPose1* pPose, f32 fTime) {
    int i;
    int j;
    MtaRecord* pRecord;
    SkelPoseBlock* pBlock;

    for (i = 0; i < pLib->nRecords; i++) {
        pRecord = &pLib->pRecords[i];
        pBlock = &pPose->aBlocks[pRecord->nBlock];
        for (j = 0; j < pRecord->nEntries; j++) {
            if (pRecord->pEntries[j].nMorph >= 0) {
                MtaLib_ApplyEntry(&pRecord->pEntries[j], pBlock, pRecord->pEntries[j].nMorph, pPose, fTime,
                                  1.0f);
            }
        }
    }
    return 0;
}

void MtaLib_Free(MtaLib* pLib) {
    Circular_MemFreeFunc(pLib);
}

// Sets the pointers inside a library that is already in the GameCube's byte order: the records
// follow the header, every record's entries follow those, and then comes each entry's data, padded
// to 4 bytes.
void MtaLib_Link(MtaLib* pLib) {
    int i;
    int nPad;
    MtaRecord* pRecord;
    MtaEntry* pEntry;
    int nOffset;
    int j;
    MtaRecord* pLinkedRecord;

    pLib->pRecords = (MtaRecord*)(pLib + 1);
    nOffset = sizeof(MtaLib) + pLib->nRecords * sizeof(MtaRecord);
    for (i = 0; i < pLib->nRecords; i++) {
        pRecord = &pLib->pRecords[i];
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
}

void MtaLib_InitModule(void) {
    gMtaLibBanks[0] = NULL;
    gMtaLibBanks[1] = NULL;
    gMtaLibUnread[0] = 0;
    gMtaLibBytes = 0;
}

void MtaLib_CloseModule(void) {
    int i;

    for (i = 0; i < MTALIB_NUM_BANKS; i++) {
        if (gMtaLibBanks[i] != NULL) {
            MtaLib_FreeBank(gMtaLibBanks[i]);
            gMtaLibBanks[i] = NULL;
        }
    }
    gMtaLibBytes = 0;
}

// Frees a bank with all its libraries.
static void MtaLib_FreeBank(MalBank* pBank) {
    int i;
    int j;

    for (i = 0; i < MALBANK_NUM_GROUPS; i++) {
        if (pBank->aGroups[i].nLibs != 0) {
            for (j = 0; j < pBank->aGroups[i].nLibs; j++) {
                MtaLib_Free(pBank->aGroups[i].apLibs[j]);
            }
            Circular_MemFreeFunc(pBank->aGroups[i].apLibs);
        }
    }
    Circular_MemFreeFunc(pBank);
}

// Bank 0, whichever of the banks nBank asks for; NULL for a number that is no bank's.
MalBank* MtaLib_GetBank(int nBank) {
    if (nBank < 0 || nBank >= MTALIB_NUM_BANKS) return NULL;
    return gMtaLibBanks[0];
}

// The libraries of the bank's group nGroup; *pnLibs gets how many.
static MtaLib** MtaLib_GetGroup(MalBank* pBank, int nGroup, int* pnLibs, int* pnUnused) {
    MalGroup* pGroup;

    pGroup = &pBank->aGroups[nGroup];
    *pnLibs = pGroup->nLibs;
    return pGroup->apLibs;
}

// A random library of the bank's group nGroup, or NULL when the group is empty.
MtaLib* MtaLib_GetRandom(MalBank* pBank, int nGroup, int* pnUnused, int nUnused) {
    int nLibs;
    MtaLib** apLibs;

    apLibs = MtaLib_GetGroup(pBank, nGroup, &nLibs, pnUnused);
    if (nLibs != 0) {
        return apLibs[Misc_RandFunc(RANDOM_PRESENTATION) % nLibs];
    }
    return NULL;
}

// Builds a bank from a 'MAL ' object's data (little-endian): the number of groups, then for each its
// index, how many libraries it has and the libraries, each starting on a 16-byte boundary.
static MalBank* MtaLib_LoadBank(u8* pData) {
    SwapField aHeader[10] = {
        { 16, 1 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 2, 2 }, { 6, -1 },
        { 4, 4 },
    };
    s32 nSize;
    s32 nGroup;
    void* pSrc;
    void* pDst;
    int i;
    int j;
    MalGroup* pGroup;
    MalBank* pBank;
    MtaLib* pLib;

    pBank = Circular_MemAllocFunc(sizeof(MalBank), MEMTYPE_LOW, 0x40, "mtalib.c", 474);
    gMtaLibBytes += sizeof(MalBank);
    BYTESWAP_SWAPDATA(&pData, (u8*)&pBank->nGroups, 4, 4);
    if ((uptr)pData & 0xF) {
        pData = (u8*)(((uptr)pData & ~0xF) + 0x10);
    }
    for (i = 0; i < pBank->nGroups; i++) {
        BYTESWAP_SWAPDATA(&pData, (u8*)&nGroup, 4, 4);
        pGroup = &pBank->aGroups[nGroup];
        BYTESWAP_SWAPDATA(&pData, (u8*)&pGroup->nLibs, 4, 4);
        if (pGroup->nLibs != 0) {
            pGroup->apLibs = Circular_MemAllocFunc(pGroup->nLibs * sizeof(MtaLib*), MEMTYPE_LOW, 0x40,
                                                   "mtalib.c", 490);
            for (j = 0; j < pGroup->nLibs; j++) {
                if ((uptr)pData & 0xF) {
                    pData = (u8*)(((uptr)pData & ~0xF) + 0x10);
                }
                // swap the header in place to read the library's size, then swap it back
                pDst = pSrc = pData;
                ByteSwap_Records(&pSrc, &pDst, aHeader, 10, 1);
                pLib = (MtaLib*)pData;
                pGroup->apLibs[j] = Circular_MemAllocFunc(pLib->nBytes, MEMTYPE_LOW, 0x40, "mtalib.c", 501);
                gMtaLibBytes += pLib->nBytes;
                nSize = pLib->nBytes;
                pDst = pSrc = pData;
                ByteSwap_Records(&pSrc, &pDst, aHeader, 10, 1);
                memcpy(pGroup->apLibs[j], pData, nSize);
                pGroup->apLibs[j] = MtaLib_SwapAndLink(pGroup->apLibs[j], &nSize);
                pData += nSize;
            }
        } else {
            pGroup->apLibs = NULL;
        }
    }
    return pBank;
}

// A 'MAL ' object has been streamed in: loads the bank its id names, unless there is one already.
static void MtaLib_LoadBankCallback(TStreamData* pObject) {
    u32 uBank;

    uBank = pObject->uId;
    if (uBank < MTALIB_NUM_BANKS && gMtaLibBanks[uBank] == NULL) {
        gMtaLibBanks[uBank] = MtaLib_LoadBank(pObject->pData);
    }
    Circular_MemFreeFunc(pObject);
}

void MtaLib_Register(void) {
    Stream_RegisterLoadChunkCallback('MAL ', MtaLib_LoadBankCallback);
}

void MtaLib_Unregister(void) {
    Stream_UnregisterLoadChunkCallback('MAL ');
}
