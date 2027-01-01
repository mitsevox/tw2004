// LLPict_Gc.c: the pictures the menus, the loading screens and the movies show (LLPict, llpict.h):
// makes one from a 'MADk' file in memory, and copies a movie's decoded frames into one for LLVideo.c.
// The GPU draws the Y, U and V planes as three I8 textures, whose bytes go in tiles of 8 x 4.

#include "llpict.h"
#include "gx.h"
#include "core/startup.h"

#define PICT_WORK_BUFFER_SIZE 2048      // four rows of a picture up to 512 wide

static void Pict_TilePlane(u8* pSrc, u8* pDst, int nWidth, int nHeight);
static void Pict_InitTextures(LLPict* pPict);
static void Pict_TilePlaneInPlace(u8* pPlane, void* pWork, int nWidth, int nHeight);

static void* gpPictWorkBuffer;          // holds the four rows Pict_TilePlaneInPlace is rearranging
static void** gppPictWorkBuffer = &gpPictWorkBuffer;    // every use of the work buffer goes through it

// At boot: allocates the work buffer Pict_CreateFromMemory rearranges pictures through.
void Pict_InitModule(void) {
    void* pBuffer;
    PictInt_InitModule();
    pBuffer = Circular_MemAllocFunc(PICT_WORK_BUFFER_SIZE, MEMTYPE_LOW, 32, "LLPict_Gc.c", 68);
    *gppPictWorkBuffer = pBuffer;
}

// At shutdown: frees the work buffer.
void Pict_CloseModule(void) {
    PictInt_CloseModule();
    Circular_MemFreeFunc(*gppPictWorkBuffer);
}

// Rearranges a plane of nWidth x nHeight bytes into I8 tile order where it is, four rows at a time:
// the rows are copied to pWork (nWidth * 4 bytes) and put back from there as a row of tiles. The
// first 8 bytes of each four rows are the same in both orders and stay.
static void Pict_TilePlaneInPlace(u8* pPlane, void* pWork, int nWidth, int nHeight) {
    int i;
    int nY;
    int nOffset;

    for (nY = 0; nY < nHeight; nY += 4) {
        // four rows of nWidth bytes: nWidth words
        memcpy(pWork, pPlane, nWidth * sizeof(u32));
        for (i = 1; i < nWidth / 2; i++) {
            // the next 8 bytes of the tiles: row i % 4 of tile i / 4
            nOffset = (i / 4) * 2 + (nWidth / 4) * (i % 4);
            ((u32*)pPlane)[i * 2] = ((u32*)pWork)[nOffset];
            ((u32*)pPlane)[i * 2 + 1] = ((u32*)pWork)[nOffset + 1];
        }
        pPlane += nWidth * sizeof(u32);
    }
}

// Copies a plane of nWidth x nHeight bytes into I8 tile order: tiles of 8 x 4 bytes, each row of a
// tile being 8 bytes of one source row.
static void Pict_TilePlane(u8* pSrc, u8* pDst, int nWidth, int nHeight) {
    int i;
    int nY;
    int nOffset;

    for (nY = 0; nY < nHeight; nY += 4) {
        for (i = 0; i < nWidth / 2; i++) {
            nOffset = (i / 4) * 2 + (nWidth / 4) * (i % 4);
            ((u32*)pDst)[i * 2] = ((u32*)pSrc)[nOffset];
            ((u32*)pDst)[i * 2 + 1] = ((u32*)pSrc)[nOffset + 1];
        }
        pSrc += nWidth * 4;
        pDst += nWidth * 4;
    }
}

// Makes the picture's three planes into textures, U and V at half the width and height.
static void Pict_InitTextures(LLPict* pPict) {
    GXInitTexObj(&pPict->aTex[0], Pict_GetPlaneY(pPict), pPict->nWidth, pPict->nHeight, GX_TF_I8, GX_CLAMP,
                 GX_CLAMP, 0);
    GXInitTexObjLOD(&pPict->aTex[0], GX_NEAR, GX_NEAR, 0.0f, 0.0f, 0.0f, 0, 0, GX_ANISO_1);
    GXInitTexObj(&pPict->aTex[1], Pict_GetPlaneU(pPict), pPict->nWidth / 2, pPict->nHeight / 2, GX_TF_I8,
                 GX_CLAMP, GX_CLAMP, 0);
    GXInitTexObjLOD(&pPict->aTex[1], GX_NEAR, GX_NEAR, 0.0f, 0.0f, 0.0f, 0, 0, GX_ANISO_1);
    GXInitTexObj(&pPict->aTex[2], Pict_GetPlaneV(pPict), pPict->nWidth / 2, pPict->nHeight / 2, GX_TF_I8,
                 GX_CLAMP, GX_CLAMP, 0);
    GXInitTexObjLOD(&pPict->aTex[2], GX_NEAR, GX_NEAR, 0.0f, 0.0f, 0.0f, 0, 0, GX_ANISO_1);
}

// Decodes the 'MADk' picture file at pData into a new picture, ready to draw; Pict_Destroy frees it.
// NULL when there is no file, it is not a 'MADk' one, or there is no memory for the LLPict. uSize, the
// file's size, is not read.
LLPict* Pict_CreateFromMemory(u8* pData, u32 uSize) {
    LLPict* pPict;

    if (pData == NULL) {
        return NULL;
    }
    pPict = PictInt_Decode((PictFile*)pData);
    if (pPict == NULL) {
        return NULL;
    }
    // the planes are 1.5 bytes a pixel together
    DCFlushRange(Pict_GetPlaneY(pPict), 1.5f * (pPict->nWidth * pPict->nHeight));
    Pict_TilePlaneInPlace(Pict_GetPlaneY(pPict), *gppPictWorkBuffer, pPict->nWidth, pPict->nHeight);
    Pict_TilePlaneInPlace(Pict_GetPlaneU(pPict), *gppPictWorkBuffer, pPict->nWidth / 2, pPict->nHeight / 2);
    Pict_TilePlaneInPlace(Pict_GetPlaneV(pPict), *gppPictWorkBuffer, pPict->nWidth / 2, pPict->nHeight / 2);
    DCFlushRange(Pict_GetPlaneY(pPict), 1.5f * (pPict->nWidth * pPict->nHeight));
    Pict_InitTextures(pPict);
    return pPict;
}

// Frees a picture Pict_CreateFromMemory made, and its pixels.
void Pict_Destroy(LLPict* pPict) {
    if (pPict != NULL) {
        Circular_MemFreeFunc(pPict->pPixels);
        Circular_MemFreeFunc(pPict);
    }
}

// Called after a loading screen's picture is freed, and each frame after the menus' pictures marked for
// it are; empty.
void Pict_AfterDestroy_Empty(void) {
}

// Sets up a movie's picture, with no pixels yet, and a new decoder for it that reads the movie's MAD
// files from pfnRead(pArg). All decoders share one read function: the last movie opened sets it.
void Pict_OpenMovie(LLPict* pPict, PictStream* pStream, PictFile* (*pfnRead)(void* pArg),
                    void* pArg) {
    pPict->pPixels = NULL;
    pStream->pDecoder = Circular_MemAllocFunc(sizeof(MadDecoder), MEMTYPE_HIGH, 32, "LLPict_Gc.c", 278);
    pStream->pFrame = NULL;
    MAD_SetReadCallback(pfnRead, pArg);
    MAD_InitDecoder(pStream->pDecoder);
}

// Frees what a movie's picture and decoder hold, and the decoder. The LLPict is the caller's.
void Pict_CloseMovie(LLPict* pPict, PictStream* pStream) {
    if (pPict->pPixels != NULL) {
        Circular_MemFreeFunc(pPict->pPixels);
    }
    if (pStream->pFrame != NULL) {
        MAD_ReleaseFrame(pStream->pDecoder, pStream->pFrame);
    }
    MAD_CloseDecoder(pStream->pDecoder);
    Circular_MemFreeFunc(pStream->pDecoder);
}

// Called as a movie starts, before its first frame is read; empty.
void Pict_StartMovie_Empty(LLPict* pPict, PictStream* pStream) {
}

// Once a movie's first frame is decoded: makes the picture that frame's size and allocates its planes.
void Pict_SizeToMovie(LLPict* pPict, PictStream* pStream) {
    pPict->nWidth = pStream->pFrame->nWidth;
    pPict->nHeight = pStream->pFrame->nHeight;
    pPict->pPixels =
        Circular_MemAllocFunc(pPict->nWidth * pPict->nHeight * 3 / 2, MEMTYPE_HIGH, 32, "LLPict_Gc.c", 346);
    pPict->fMaxU = 1.0f;
    pPict->fMaxV = 1.0f;
}

// Whether the decoder has reached the movie's end. Always 0: the decoder never notices the end
// (MAD_IsAtEnd).
u8 Pict_IsMovieAtEnd(LLPict* pPict, PictStream* pStream) {
    return MAD_IsAtEnd(pStream->pDecoder);
}

// Decodes the movie's next frame, in place of the one held before. 0 when there is none: no file was
// ready, or it did not decode.
u8 Pict_DecodeNextMovieFrame(LLPict* pPict, PictStream* pStream) {
    if (pStream->pFrame != NULL) {
        MAD_ReleaseFrame(pStream->pDecoder, pStream->pFrame);
    }
    pStream->pFrame = MAD_GetNextFrame(pStream->pDecoder, NULL);
    return pStream->pFrame != NULL;
}

// Called on a movie's first frame, between Pict_SizeToMovie and Pict_CopyMovieFrame; empty.
void Pict_FirstMovieFrame_Empty(LLPict* pPict, PictStream* pStream, int nUnused) {
}

// Copies the decoded frame into the picture, ready to draw.
void Pict_CopyMovieFrame(LLPict* pPict, PictStream* pStream) {
    DCFlushRange(PictFrame_GetPlaneY(pStream->pFrame), pPict->nWidth * pPict->nHeight * 3 / 2);
    Pict_TilePlane(PictFrame_GetPlaneY(pStream->pFrame), Pict_GetPlaneY(pPict), pPict->nWidth,
                   pPict->nHeight);
    Pict_TilePlane(PictFrame_GetPlaneU(pStream->pFrame), Pict_GetPlaneU(pPict), pPict->nWidth / 2,
                   pPict->nHeight / 2);
    Pict_TilePlane(PictFrame_GetPlaneV(pStream->pFrame), Pict_GetPlaneV(pPict), pPict->nWidth / 2,
                   pPict->nHeight / 2);
    DCFlushRange(Pict_GetPlaneY(pPict), pPict->nWidth * pPict->nHeight * 3 / 2);
    Pict_InitTextures(pPict);
}

// The picture's V plane: after Y and U, a quarter of Y's size.
u8* Pict_GetPlaneV(LLPict* pPict) {
    return pPict->pPixels + pPict->nWidth * pPict->nHeight * 5 / 4;
}

// The picture's U plane: right after Y, a quarter of its size.
u8* Pict_GetPlaneU(LLPict* pPict) {
    return pPict->pPixels + pPict->nWidth * pPict->nHeight;
}

u8* Pict_GetPlaneY(LLPict* pPict) {
    return pPict->pPixels;
}

// The same three planes of a decoded frame.
u8* PictFrame_GetPlaneV(PictFrame* pFrame) {
    return pFrame->pPixels + pFrame->nWidth * pFrame->nHeight * 5 / 4;
}

u8* PictFrame_GetPlaneU(PictFrame* pFrame) {
    return pFrame->pPixels + pFrame->nWidth * pFrame->nHeight;
}

u8* PictFrame_GetPlaneY(PictFrame* pFrame) {
    return pFrame->pPixels;
}
