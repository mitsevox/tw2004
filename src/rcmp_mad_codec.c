// rcmp_mad_codec.c: the MAD movie decoder's frame handling (MadDecoder, llpict.h): reading the
// movie's files, six frames handed out with references, and decoding each file into one (the block
// decoder, MAD_decodemacroblock, is in maddec.c).

#include "engine.h"
#include "dynobj.h"
#include "character.h"
#include "camera.h"
#include "terrain.h"
#include "llpict.h"

PictFile* (*gpfnMadRead)(void* pArg);   // reads the movie's next MAD file (MAD_SetReadCallback)
void* gpMadReadArg;             // what the read function is given

static u32 MAD_GetFileKind(PictFile* pFile);
static void MAD_FreeFile(PictFile* pFile);
static void MAD_AddFrameToList(PictFrame** apList, PictFrame* pFrame);
static PictFile* MAD_ReadNextFile(MadDecoder* p);
static PictFrame* MAD_TakeReferenceFrame(MadDecoder* p);
static PictFrame* MAD_TakeFrameFromList(PictFrame** apList);
static PictFrame* MAD_TakeOutputFrame(MadDecoder* p);
static void MAD_RemoveFrameFromLists(MadDecoder* p, PictFrame* pFrame);

// Sets the function (and the argument it is given) that MAD_ReadNextFile takes the movie's MAD
// files from; LLPict_Gc.c's movie set-up passes it on (Pict_OpenMovie).
void MAD_SetReadCallback(PictFile* (*pfnRead)(void* pArg), void* pArg) {
    gpfnMadRead = pfnRead;
    gpMadReadArg = pArg;
}

// Allocates frame pFrame's pixels for an nWidth x nHeight picture: the Y plane and the quarter-size
// U and V planes after it (3/2 bytes a pixel), with no references yet.
static void MAD_AllocFrame(PictFrame* pFrame, int nWidth, int nHeight) {
    pFrame->nRefs = 0;
    pFrame->pPixels = Circular_MemAllocFunc((u32)(nHeight * nWidth * 3) >> 1, MEMTYPE_HIGH, 32,
                                            "rcmp_mad_codec.c", 79);
    pFrame->nWidth = nWidth;
    pFrame->nHeight = nHeight;
}

// Frees frame pFrame's pixels, when it has any (the frame itself belongs to the decoder's block of
// six).
static void MAD_FreeFrame(PictFrame* pFrame) {
    if (pFrame->pPixels != NULL) {
        Circular_MemFreeFunc(pFrame->pPixels);
        pFrame->pPixels = NULL;
    }
}

// Resets decoder p for a new movie: the frames are allocated with the first file (bFirst), no files
// read, no reference frame, both frame lists empty. Always returns 1.
int MAD_InitDecoder(MadDecoder* p) {
    int i;

    p->bFirst = 1;
    p->nFiles = 0;
    p->pLast = NULL;
    p->pFrames = NULL;
    p->nEnd = 0;
    for (i = 0; i < 6; i++) {
        p->apUsed[i] = NULL;
        p->apFree[i] = NULL;
    }
    return 1;
}

// Frees decoder p's frames: the pixels of every frame in its free and used lists, then the block of
// six frames (the decoder itself is freed by its owner, LLPict_Gc.c).
void MAD_CloseDecoder(MadDecoder* p) {
    int i;

    for (i = 0; i < 6; i++) {
        if (p->apFree[i] != NULL) {
            MAD_FreeFrame(p->apFree[i]);
        }
        if (p->apUsed[i] != NULL) {
            MAD_FreeFrame(p->apUsed[i]);
        }
    }
    if (p->pFrames != NULL) {
        Circular_MemFreeFunc(p->pFrames);
    }
}

// Decodes MAD file pFile into a frame taken from the free list. A 'MADk' key frame drops the old
// reference frame and is coded on its own; 'MADm' and 'MADe' frames are coded against the reference
// (pLast). A 'MADk' or 'MADm' frame becomes the new reference (the old one is released); a 'MADe'
// frame is only handed out. NULL when there is no free frame, no reference for a coded frame, or
// the kind is unknown.
static PictFrame* MAD_DecodeFrame(MadDecoder* p, PictFile* pFile) {
    PictFrame* pFrame;
    u8* pRefY;
    u8* pRefU;
    u8* pRefV;
    u8* pY;
    u8* pU;
    u8* pV;
    int xc;
    int y;
    int x;

    if (MAD_GetFileKind(pFile) == 'MADk') {
        if (p->pLast != NULL) {
            MAD_ReleaseFrame(p, p->pLast);
            p->pLast = NULL;
        }
        pFrame = MAD_TakeReferenceFrame(p);
        if (pFrame == NULL) {
            return NULL;
        }
        MAD_initdecode(pFile->aData, 0, pFile->nQuality);
        // a key frame has no reference: it gets its own Y plane for all three
        pRefY = pRefU = pRefV = PictFrame_GetPlaneY(pFrame);
    } else {
        if (p->pLast != NULL) {
            pRefY = PictFrame_GetPlaneY(p->pLast);
            pRefU = PictFrame_GetPlaneU(p->pLast);
            pRefV = PictFrame_GetPlaneV(p->pLast);
        } else {
            return NULL;
        }
        if (MAD_GetFileKind(pFile) == 'MADm') {
            pFrame = MAD_TakeReferenceFrame(p);
        } else if (MAD_GetFileKind(pFile) == 'MADe') {
            pFrame = MAD_TakeOutputFrame(p);
        } else {
            return NULL;
        }
        if (pFrame == NULL) {
            return NULL;
        }
        MAD_initdecode(pFile->aData, 1, pFile->nQuality);
    }
    pY = PictFrame_GetPlaneY(pFrame);
    pU = PictFrame_GetPlaneU(pFrame);
    pV = PictFrame_GetPlaneV(pFrame);
    for (y = 0; y < p->nHeight; y += 16) {
        // a block is 16x16 Y pixels and 8x8 U and V ones
        for (x = 0, xc = 0; x < p->nWidth; xc += 8, x += 16) {
            MAD_decodemacroblock(&pRefY[x + y * p->nWidth], &pRefU[xc + y * p->nWidth / 4],
                                 &pRefV[xc + y * p->nWidth / 4], &pY[x + y * p->nWidth],
                                 &pU[xc + y * p->nWidth / 4], &pV[xc + y * p->nWidth / 4], p->nWidth);
        }
    }
    if (MAD_GetFileKind(pFile) == 'MADm') {
        if (p->pLast != NULL) {
            MAD_ReleaseFrame(p, p->pLast);
        }
        p->pLast = pFrame;
    } else if (MAD_GetFileKind(pFile) == 'MADk') {
        p->pLast = pFrame;
    }
    return pFrame;
}

// The file's kind ('MADk', 'MADm' or 'MADe'); no file counts as a key frame.
static u32 MAD_GetFileKind(PictFile* pFile) {
    if (pFile != NULL) {
        return pFile->uMagic;
    }
    return 'MADk';
}

// The movie's next frame: decoded from pFile, or from the next file read when pFile is NULL (NULL
// when there is none). The first call takes the frame rate (16.16 frames a second; fFrameTime =
// 1000 / (rate / 65535) milliseconds) and the picture size from the file and allocates the six
// frames. The file is freed after. The frame comes with its references (MAD_ReleaseFrame gives one
// back).
PictFrame* MAD_GetNextFrame(MadDecoder* p, PictFile* pFile) {
    PictFrame* pFrame;
    PictFrame* pOut;
    int i;

    if (pFile == NULL) {
        pFile = MAD_ReadNextFile(p);
        if (pFile == NULL) {
            return NULL;
        }
    }
    if (p->bFirst) {
        p->nRate = pFile->uRate;
        p->fFrameTime = 1000.0f / (p->nRate / 65535.0f);
        p->nWidth = pFile->nWidth;
        p->nHeight = pFile->nHeight;
        pFrame = Circular_MemAllocFunc(6 * sizeof(PictFrame), MEMTYPE_HIGH, 32, "rcmp_mad_codec.c", 473);
        p->pFrames = pFrame;
        for (i = 0; i < 6; i++) {
            MAD_AllocFrame(pFrame, p->nWidth, p->nHeight);
            MAD_AddFrameToList(p->apFree, pFrame);
            pFrame++;
        }
        p->bFirst = 0;
    }
    pOut = MAD_DecodeFrame(p, pFile);
    MAD_FreeFile(pFile);
    return pOut;
}

static void MAD_FreeFile(PictFile* pFile) {
    if (pFile != NULL) {
        Circular_MemFreeFunc(pFile);
    }
}

// Puts pFrame in the first empty slot of a six-slot frame list (the decoder's apFree or apUsed);
// nothing when the list is full.
static void MAD_AddFrameToList(PictFrame** apList, PictFrame* pFrame) {
    int i;

    for (i = 0; i < 6; i++) {
        if (apList[i] == NULL) {
            apList[i] = pFrame;
            return;
        }
    }
}

// The next MAD file from the read function (MAD_SetReadCallback), NULL when there is none; its rate
// (uRate), width and height are swapped to big-endian and the decoder's file count goes up. The end
// count (nEnd) is never set.
static PictFile* MAD_ReadNextFile(MadDecoder* p) {
    PictFile* pFile = gpfnMadRead(gpMadReadArg);

    if (pFile == NULL) {
        return NULL;
    }
    p->nFiles++;
    // never true: pFile was tested above
    if (pFile == NULL) {
        if (p->nEnd == 0) {
            p->nEnd = 1;
        } else {
            p->nEnd = 2;
        }
    }
    __stwbrx(pFile->uRate, &pFile->uRate, 0);
    pFile->nWidth = ((u16)pFile->nWidth >> 8) | (((u16)pFile->nWidth & 0xFF) << 8);
    // fake match: the height's redundant & 0xFF (the width without it gives other code)
    pFile->nHeight = (((u16)pFile->nHeight >> 8) & 0xFF) | (((u16)pFile->nHeight & 0xFF) << 8);
    return pFile;
}

// A free frame moved to the used list with 2 references: one for whoever the frame is handed to,
// one for its time as the reference frame (MAD_DecodeFrame, for 'MADk' and 'MADm'). NULL when none
// is free.
static PictFrame* MAD_TakeReferenceFrame(MadDecoder* p) {
    PictFrame* pFrame = MAD_TakeFrameFromList(p->apFree);

    if (pFrame == NULL) {
        return NULL;
    }
    MAD_AddFrameToList(p->apUsed, pFrame);
    pFrame->nRefs = 2;
    return pFrame;
}

// Takes the first frame out of a six-slot frame list; NULL when the list is empty.
static PictFrame* MAD_TakeFrameFromList(PictFrame** apList) {
    PictFrame* pFrame;
    int i;

    for (i = 0; i < 6; i++) {
        if (apList[i] != NULL) {
            pFrame = apList[i];
            apList[i] = NULL;
            return pFrame;
        }
    }
    return NULL;
}

// A free frame moved to the used list with 1 reference, for a 'MADe' frame that is handed out and
// never becomes the reference (MAD_DecodeFrame). NULL when none is free.
static PictFrame* MAD_TakeOutputFrame(MadDecoder* p) {
    PictFrame* pFrame = MAD_TakeFrameFromList(p->apFree);

    if (pFrame == NULL) {
        return NULL;
    }
    MAD_AddFrameToList(p->apUsed, pFrame);
    pFrame->nRefs = 1;
    return pFrame;
}

// Gives back one reference to pFrame; at none left it goes back to the free list. The picture code
// gives back the frame it showed (LLPict_Gc.c), MAD_DecodeFrame the old reference.
void MAD_ReleaseFrame(MadDecoder* p, PictFrame* pFrame) {
    pFrame->nRefs--;
    if (pFrame->nRefs == 0) {
        MAD_RemoveFrameFromLists(p, pFrame);
        MAD_AddFrameToList(p->apFree, pFrame);
    }
}

// Take pFrame out of both lists.
static void MAD_RemoveFrameFromLists(MadDecoder* p, PictFrame* pFrame) {
    int i;

    for (i = 0; i < 6; i++) {
        if (p->apUsed[i] == pFrame) {
            p->apUsed[i] = NULL;
        }
        if (p->apFree[i] == pFrame) {
            p->apFree[i] = NULL;
        }
    }
}

// 1 once the decoder's end count (nEnd) reaches 2. It never does: nEnd is never set (see
// MAD_ReadNextFile), so this always answers 0.
u8 MAD_IsAtEnd(MadDecoder* p) {
    return p->nEnd == 2;
}
