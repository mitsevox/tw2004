// rcmp_mad_codec.c: the frames of EA's MAD movie decoder (MAD_Codec, llpict.h): reads the movie's MAD
// chunks, a frame each, decodes each one into one of six frames, and hands the frame out with a count
// of who still needs it.

#include "llpict.h"

static MadChunk* (*gpfnMadRead)(void* pArg);    // gives the movie's next chunk (MAD_SetReadCallback)
static void* gpMadReadArg;                      // what it is called with

static u32 MAD_GetChunkType(MadChunk* pChunk);
static void MAD_FreeChunk(MadChunk* pChunk);
static void MAD_AddFrameToList(MAD_Frame** apList, MAD_Frame* pFrame);
static MadChunk* MAD_ReadNextChunk(MAD_Codec* pCodec);
static MAD_Frame* MAD_TakeReferenceFrame(MAD_Codec* pCodec);
static MAD_Frame* MAD_TakeFrameFromList(MAD_Frame** apList);
static MAD_Frame* MAD_TakeOutputFrame(MAD_Codec* pCodec);
static void MAD_RemoveFrameFromLists(MAD_Codec* pCodec, MAD_Frame* pFrame);

// Sets the function that gives the decoder the movie's chunks, called with pArg. There is one for all
// decoders.
void MAD_SetReadCallback(MadChunk* (*pfnRead)(void* pArg), void* pArg) {
    gpfnMadRead = pfnRead;
    gpMadReadArg = pArg;
}

// Allocates a frame's pixels: the Y plane, then U and V at a quarter of its size each.
static void MAD_AllocFrame(MAD_Frame* pFrame, u32 nWidth, u32 nHeight) {
    pFrame->nRefs = 0;
    pFrame->pPixels = Circular_MemAllocFunc(nHeight * nWidth * 3 / 2, MEMTYPE_HIGH, 32,
                                            "rcmp_mad_codec.c", 79);
    pFrame->nWidth = nWidth;
    pFrame->nHeight = nHeight;
}

// Frees a frame's pixels. The frame itself is one of the decoder's block of six (pFrames).
static void MAD_FreeFrame(MAD_Frame* pFrame) {
    if (pFrame->pPixels != NULL) {
        Circular_MemFreeFunc(pFrame->pPixels);
        pFrame->pPixels = NULL;
    }
}

// Gets a decoder ready for a new movie. Its frames are allocated with the movie's first chunk, which
// has their size. Always returns 1.
int MAD_InitCodec(MAD_Codec* pCodec) {
    int i;

    pCodec->bFirstChunk = 1;
    pCodec->nUnreadChunks = 0;
    pCodec->pReference = NULL;
    pCodec->pFrames = NULL;
    pCodec->nEndReads = 0;
    for (i = 0; i < MAD_NUM_FRAMES; i++) {
        pCodec->apUsed[i] = NULL;
        pCodec->apFree[i] = NULL;
    }
    return 1;
}

// Frees a decoder's frames, in use or not. The decoder itself is the caller's.
void MAD_ShutdownCodec(MAD_Codec* pCodec) {
    int i;

    for (i = 0; i < MAD_NUM_FRAMES; i++) {
        if (pCodec->apFree[i] != NULL) {
            MAD_FreeFrame(pCodec->apFree[i]);
        }
        if (pCodec->apUsed[i] != NULL) {
            MAD_FreeFrame(pCodec->apUsed[i]);
        }
    }
    if (pCodec->pFrames != NULL) {
        Circular_MemFreeFunc(pCodec->pFrames);
    }
}

// Decodes a chunk into a free frame. A 'MADk' frame is coded on its own; 'MADm' and 'MADe' ones are
// coded as changes to the reference frame. A 'MADk' or 'MADm' frame is the reference for the frames
// after it. NULL when there is no reference to change, or the chunk is of another type.
static MAD_Frame* MAD_DecodeFrame(MAD_Codec* pCodec, MadChunk* pChunk) {
    MAD_Frame* pFrame;
    u8* pRefY;
    u8* pRefU;
    u8* pRefV;
    u8* pY;
    u8* pU;
    u8* pV;
    int nXUV;
    int nY;
    int nX;

    if (MAD_GetChunkType(pChunk) == 'MADk') {
        if (pCodec->pReference != NULL) {
            MAD_ReleaseFrame(pCodec, pCodec->pReference);
            pCodec->pReference = NULL;
        }
        pFrame = MAD_TakeReferenceFrame(pCodec);
        if (pFrame == NULL) {
            return NULL;
        }
        MAD_initdecode(pChunk->aData, 0, pChunk->nQuality);
        // not read for a frame coded on its own
        pRefY = pRefU = pRefV = Pict_GetFramePlaneY(pFrame);
    } else {
        if (pCodec->pReference != NULL) {
            pRefY = Pict_GetFramePlaneY(pCodec->pReference);
            pRefU = Pict_GetFramePlaneU(pCodec->pReference);
            pRefV = Pict_GetFramePlaneV(pCodec->pReference);
        } else {
            return NULL;
        }
        if (MAD_GetChunkType(pChunk) == 'MADm') {
            pFrame = MAD_TakeReferenceFrame(pCodec);
        } else if (MAD_GetChunkType(pChunk) == 'MADe') {
            pFrame = MAD_TakeOutputFrame(pCodec);
        } else {
            return NULL;
        }
        if (pFrame == NULL) {
            return NULL;
        }
        MAD_initdecode(pChunk->aData, 1, pChunk->nQuality);
    }
    pY = Pict_GetFramePlaneY(pFrame);
    pU = Pict_GetFramePlaneU(pFrame);
    pV = Pict_GetFramePlaneV(pFrame);
    for (nY = 0; nY < pCodec->nHeight; nY += 16) {
        // a block is 16x16 Y pixels and 8x8 U and V ones
        for (nX = 0, nXUV = 0; nX < pCodec->nWidth; nXUV += 8, nX += 16) {
            MAD_decodemacroblock(&pRefY[nX + nY * pCodec->nWidth], &pRefU[nXUV + nY * pCodec->nWidth / 4],
                                 &pRefV[nXUV + nY * pCodec->nWidth / 4], &pY[nX + nY * pCodec->nWidth],
                                 &pU[nXUV + nY * pCodec->nWidth / 4], &pV[nXUV + nY * pCodec->nWidth / 4],
                                 pCodec->nWidth);
        }
    }
    if (MAD_GetChunkType(pChunk) == 'MADm') {
        if (pCodec->pReference != NULL) {
            MAD_ReleaseFrame(pCodec, pCodec->pReference);
        }
        pCodec->pReference = pFrame;
    } else if (MAD_GetChunkType(pChunk) == 'MADk') {
        pCodec->pReference = pFrame;
    }
    return pFrame;
}

static u32 MAD_GetChunkType(MadChunk* pChunk) {
    if (pChunk != NULL) {
        return pChunk->uType;
    }
    return 'MADk';
}

// The movie's next frame, decoded from pChunk, or from the next chunk read when pChunk is NULL. The
// movie's first chunk also gives the frame rate and size, and the six frames are allocated. The chunk
// is freed. Give the frame back with MAD_ReleaseFrame. NULL when there is no chunk or it did not decode.
MAD_Frame* MAD_GetNextFrame(MAD_Codec* pCodec, MadChunk* pChunk) {
    MAD_Frame* pFrame;
    MAD_Frame* pDecoded;
    int i;

    if (pChunk == NULL) {
        pChunk = MAD_ReadNextChunk(pCodec);
        if (pChunk == NULL) {
            return NULL;
        }
    }
    if (pCodec->bFirstChunk) {
        pCodec->nRate = pChunk->uRate;
        pCodec->fUnreadFrameTime = 1000.0f / (pCodec->nRate / 65535.0f);
        pCodec->nWidth = pChunk->nWidth;
        pCodec->nHeight = pChunk->nHeight;
        pFrame = Circular_MemAllocFunc(MAD_NUM_FRAMES * sizeof(MAD_Frame), MEMTYPE_HIGH, 32,
                                       "rcmp_mad_codec.c", 473);
        pCodec->pFrames = pFrame;
        for (i = 0; i < MAD_NUM_FRAMES; i++) {
            MAD_AllocFrame(pFrame, pCodec->nWidth, pCodec->nHeight);
            MAD_AddFrameToList(pCodec->apFree, pFrame);
            pFrame++;
        }
        pCodec->bFirstChunk = 0;
    }
    pDecoded = MAD_DecodeFrame(pCodec, pChunk);
    MAD_FreeChunk(pChunk);
    return pDecoded;
}

static void MAD_FreeChunk(MadChunk* pChunk) {
    if (pChunk != NULL) {
        Circular_MemFreeFunc(pChunk);
    }
}

// Puts a frame in the first empty slot of one of the decoder's two lists (apFree, apUsed).
static void MAD_AddFrameToList(MAD_Frame** apList, MAD_Frame* pFrame) {
    int i;

    for (i = 0; i < MAD_NUM_FRAMES; i++) {
        if (apList[i] == NULL) {
            apList[i] = pFrame;
            return;
        }
    }
}

// Reads the movie's next chunk, NULL when there is none. Its rate, width and height are little-endian
// and are swapped.
static MadChunk* MAD_ReadNextChunk(MAD_Codec* pCodec) {
    MadChunk* pChunk = gpfnMadRead(gpMadReadArg);

    if (pChunk == NULL) {
        return NULL;
    }
    pCodec->nUnreadChunks++;
    // never true: pChunk was tested above
    if (pChunk == NULL) {
        if (pCodec->nEndReads == 0) {
            pCodec->nEndReads = 1;
        } else {
            pCodec->nEndReads = 2;
        }
    }
    pChunk->uRate = ((pChunk->uRate & 0xFF000000) >> 24) | ((pChunk->uRate & 0xFF0000) >> 8) |
                    ((pChunk->uRate & 0xFF00) << 8) | ((pChunk->uRate & 0xFF) << 24);
    pChunk->nWidth = ((u16)pChunk->nWidth >> 8) | (((u16)pChunk->nWidth & 0xFF) << 8);
    pChunk->nHeight = (((u16)pChunk->nHeight >> 8) & 0xFF) | (((u16)pChunk->nHeight & 0xFF) << 8);
    return pChunk;
}

// Takes a free frame for a picture that will be the reference: it has two references, one for whoever
// it is handed to and one until the next reference replaces it.
static MAD_Frame* MAD_TakeReferenceFrame(MAD_Codec* pCodec) {
    MAD_Frame* pFrame = MAD_TakeFrameFromList(pCodec->apFree);

    if (pFrame == NULL) {
        return NULL;
    }
    MAD_AddFrameToList(pCodec->apUsed, pFrame);
    pFrame->nRefs = 2;
    return pFrame;
}

// Takes the first frame out of one of the decoder's two lists; NULL when it is empty.
static MAD_Frame* MAD_TakeFrameFromList(MAD_Frame** apList) {
    MAD_Frame* pFrame;
    int i;

    for (i = 0; i < MAD_NUM_FRAMES; i++) {
        if (apList[i] != NULL) {
            pFrame = apList[i];
            apList[i] = NULL;
            return pFrame;
        }
    }
    return NULL;
}

// Takes a free frame for a picture that is only handed out, never the reference: one reference.
static MAD_Frame* MAD_TakeOutputFrame(MAD_Codec* pCodec) {
    MAD_Frame* pFrame = MAD_TakeFrameFromList(pCodec->apFree);

    if (pFrame == NULL) {
        return NULL;
    }
    MAD_AddFrameToList(pCodec->apUsed, pFrame);
    pFrame->nRefs = 1;
    return pFrame;
}

// Gives back one reference to a frame; with none left it is free to be decoded into again.
void MAD_ReleaseFrame(MAD_Codec* pCodec, MAD_Frame* pFrame) {
    pFrame->nRefs--;
    if (pFrame->nRefs == 0) {
        MAD_RemoveFrameFromLists(pCodec, pFrame);
        MAD_AddFrameToList(pCodec->apFree, pFrame);
    }
}

static void MAD_RemoveFrameFromLists(MAD_Codec* pCodec, MAD_Frame* pFrame) {
    int i;

    for (i = 0; i < MAD_NUM_FRAMES; i++) {
        if (pCodec->apUsed[i] == pFrame) {
            pCodec->apUsed[i] = NULL;
        }
        if (pCodec->apFree[i] == pFrame) {
            pCodec->apFree[i] = NULL;
        }
    }
}

// Whether the movie has ended: two reads past its end. Always 0, as MAD_ReadNextChunk never counts one.
u8 MAD_IsAtEnd(MAD_Codec* pCodec) {
    return pCodec->nEndReads == 2;
}
