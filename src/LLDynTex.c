// LLDynTex.c: texture groups whose textures the game adds, drops and rewrites while it runs: the
// golfers' skin and clothes textures and the user logos on them. A loader streams the textures'
// pixels in from a character's texture file, a character (a load request) at a time.

#include "engine.h"
#include "gx.h"
#include "core/startup.h"
#include "lldyntex.h"

// The disc is read in whole sectors.
#define DVD_SECTOR_SIZE 0x800

static void DynTex_RecolorTexture(TX_STextureGroupTexture* pTexture, u8* pBuffer, f32 (*mRecolor)[3],
                                  s32 nRecolorMode);
static s32 DynTex_AddTexture(DynTexGroupT* pDynTex, TX_STextureGroupTexture* spSrcTexture,
                             TX_STextureGroupCLUT* pSrcPalette,
                             u8* pPixels, u8* pColors, void* pRecolor, s32 nRecolorMode);
static s32 DynTex_GetTextureBytes(TX_STextureGroupTexture* pTexture);
static void DynTex_InitLoadRequestQueue(void);
static DynTexLoadRequestT* DynTex_PopLoadRequestFromQueue(void);
static u8 DynTex_IsAsyncLoadingDone(void);
static int DynTex_GetFormatBits(int nFormat);

DynTexState* gpDynTexState;

// Sets up the loader with a read buffer of nReadBufferSize bytes.
void DynTex_InitModule(int nReadBufferSize) {
    gpDynTexState = Circular_MemAllocFunc(sizeof(DynTexState), MEMTYPE_LOW, 16, "LLDynTex.c", 105);
    gpDynTexState->pReadBuffer = Circular_MemAllocFunc(nReadBufferSize, MEMTYPE_LOW, 64, "LLDynTex.c", 108);
    gpDynTexState->pLoadInfo = NULL;
    gpDynTexState->bTextureDone = 1;
    gpDynTexState->bReadDone = 1;
    gpDynTexState->eLoadState = DYNTEX_LOAD_IDLE;
    gpDynTexState->nReadBufferSize = nReadBufferSize;
    DynTex_InitLoadRequestQueue();
}

void DynTex_CloseModule(void) {
    if (gpDynTexState->pReadBuffer != NULL) {
        Circular_MemFreeFunc(gpDynTexState->pReadBuffer);
    }
    Circular_MemFreeFunc(gpDynTexState);
}

// The group's texture bank is registered with the texture group manager, so its textures are found
// by name like any other.
DynTexGroupT* DynTex_Create(int iMaxTextures, int iTextureBufferSize, int nVRAMOffset, int nNumBlocks,
                            int nUnread) {
    s32 nBytes;
    DynTexGroupT* pDynTex;
    TX_STextureGroup* pTextureGroup;

    nBytes = (s32)sizeof(DynTexGroupT) + iMaxTextures * (s32)sizeof(DynTextureT) +
             iMaxTextures * (s32)sizeof(TX_STextureGroupTexture) +
             iMaxTextures * (s32)sizeof(TX_STextureGroupCLUT) +
             iMaxTextures * (s32)sizeof(TX_STextureGroupTextureExtra) +
             iMaxTextures * (s32)sizeof(TX_STextureGroupCLUTExtra);
    pDynTex = Circular_MemAllocFunc(nBytes, MEMTYPE_LOW, 16, "LLDynTex.c", 151);
    memset(pDynTex, 0, nBytes);
    pDynTex->nMaxTextures = iMaxTextures;
    pDynTex->pBuffer = Circular_MemAllocFunc(iTextureBufferSize, MEMTYPE_LOW, 32, "LLDynTex.c", 161);
    pDynTex->nBufferSize = iTextureBufferSize;
    pTextureGroup = &pDynTex->textureGroup;
    pDynTex->pTextureGroup = pTextureGroup;
    pDynTex->pDynTextures = (DynTextureT*)(pTextureGroup + 1);
    pTextureGroup->pTextures = (TX_STextureGroupTexture*)(pDynTex->pDynTextures + iMaxTextures);
    pTextureGroup->pPalettes = (TX_STextureGroupCLUT*)(pTextureGroup->pTextures + iMaxTextures);
    pTextureGroup->pGXObjs = (TX_STextureGroupTextureExtra*)(pTextureGroup->pPalettes + iMaxTextures);
    pTextureGroup->pGXTluts = (TX_STextureGroupCLUTExtra*)(pTextureGroup->pGXObjs + iMaxTextures);
    pTextureGroup->pPixels = pDynTex->pBuffer;
    pTextureGroup->pColors = pDynTex->pBuffer;
    pTextureGroup->bUnread = 0;
    pDynTex->nTextureGroupSlot = TG_iAddTextureGroup(pDynTex->pTextureGroup);
    pDynTex->pTextureGroup->nUnread = nUnread;
    pDynTex->pTextureGroup->nVRAMOffset = nVRAMOffset;
    pDynTex->pTextureGroup->nUnreadNumBlocks = nNumBlocks;
    return pDynTex;
}

void DynTex_Free(DynTexGroupT* pDynTex) {
    TG_vRemoveTextureGroupID(pDynTex->nTextureGroupSlot);
    Circular_MemFreeFunc(pDynTex->pBuffer);
    Circular_MemFreeFunc(pDynTex);
}

// Empties pDestTex, then adds every texture of pSrcTex to it.
void DynTex_Copy(DynTexGroupT* pSrcTex, DynTexGroupT* pDestTex) {
    int i;
    u8* pPixels;
    u8* pColors;
    TX_STextureGroupTexture* pTexture;
    TX_STextureGroupCLUT* pPalette;

    DynTex_Reset(pDestTex);
    pPixels = pSrcTex->pTextureGroup->pPixels;
    pColors = pSrcTex->pTextureGroup->pColors;
    for (i = 0; i < pSrcTex->nTextures; i++) {
        pTexture = &pSrcTex->pTextureGroup->pTextures[i];
        pPalette = NULL;
        if (pTexture->nPalette != -1) {
            pPalette = &pSrcTex->pTextureGroup->pPalettes[i];
        }
        if (pPalette != NULL) {
            DynTex_AddTexture(pDestTex, pTexture, pPalette, pPixels + pTexture->aMips[0].uPixels,
                              pColors + pPalette->uColors, NULL, DYNTEX_RECOLOR_SCREEN);
        } else {
            DynTex_AddTexture(pDestTex, pTexture, NULL, pPixels + pTexture->aMips[0].uPixels, NULL, NULL,
                              DYNTEX_RECOLOR_SCREEN);
        }
    }
}

TX_STextureGroup* DynTex_GetTextureGroup(DynTexGroupT* pDynTex) {
    return pDynTex->pTextureGroup;
}

// Puts an RGB color (0..1 a channel) through a color matrix, a row per input channel. The result
// is held to 0..1.
static void DynTex_RecolorRGB(f32* pIn, f32* pOut, f32 (*mRecolor)[3], s32 nRecolorMode) {
    if (nRecolorMode == DYNTEX_RECOLOR_SCREEN) {
        pOut[0] = 1.0f - (1.0f - pIn[0] * mRecolor[0][0]) * (1.0f - pIn[1] * mRecolor[1][0]) *
                             (1.0f - pIn[2] * mRecolor[2][0]);
        pOut[1] = 1.0f - (1.0f - pIn[0] * mRecolor[0][1]) * (1.0f - pIn[1] * mRecolor[1][1]) *
                             (1.0f - pIn[2] * mRecolor[2][1]);
        pOut[2] = 1.0f - (1.0f - pIn[0] * mRecolor[0][2]) * (1.0f - pIn[1] * mRecolor[1][2]) *
                             (1.0f - pIn[2] * mRecolor[2][2]);
    } else if (nRecolorMode == DYNTEX_RECOLOR_ADD) {
        pOut[0] = pIn[0] * mRecolor[0][0] + pIn[1] * mRecolor[1][0] + pIn[2] * mRecolor[2][0];
        pOut[1] = pIn[0] * mRecolor[0][1] + pIn[1] * mRecolor[1][1] + pIn[2] * mRecolor[2][1];
        pOut[2] = pIn[0] * mRecolor[0][2] + pIn[1] * mRecolor[1][2] + pIn[2] * mRecolor[2][2];
    }
    pOut[0] = (pOut[0] < 0.0f) ? 0.0f : ((pOut[0] > 1.0f) ? 1.0f : pOut[0]);
    pOut[1] = (pOut[1] < 0.0f) ? 0.0f : ((pOut[1] > 1.0f) ? 1.0f : pOut[1]);
    pOut[2] = (pOut[2] < 0.0f) ? 0.0f : ((pOut[2] > 1.0f) ? 1.0f : pOut[2]);
}

// Puts the colors of a compressed (GX_TF_CMPR) texture's first level through a color matrix; a
// texture of another format is left alone. Each 4x4 block holds two RGB565 key colors and a 2-bit
// index per texel. Which key color is larger picks the block's four- or three-color mode, so when
// the matrix turns that round the two are stored swapped and the indices remapped to suit.
static void DynTex_RecolorTexture(TX_STextureGroupTexture* pTexture, u8* pBuffer, f32 (*mRecolor)[3],
                                  s32 nRecolorMode) {
    int nShift;
    u16 uNew1;
    u16 uOld0;
    u16 uOld1;
    u16* pBlock;
    u8 uIndices;
    u8* pPixels;
    u8 uIndex;
    u8* pIndices;
    u8 bSwap;
    int y;
    int i;
    int x;
    u8 bThreeColors;
    u16 uNew0;
    f32 vIn[3];
    f32 vOut[3];

    pPixels = pBuffer + pTexture->aMips[0].uPixels;
    pBlock = (u16*)pPixels;
    if (pTexture->nFormat != GX_TF_CMPR) {
        return;
    }
    for (y = 0; y < pTexture->nHeight / 4; y++) {
        for (x = 0; x < pTexture->nWidth / 4; pBlock += 4, x++) {
            uOld0 = pBlock[0];
            vIn[0] = (f32)(u32)((uOld0 & 0xF800) >> 8) / 255.0f;
            vIn[1] = (f32)(u32)((uOld0 & 0x7E0) >> 3) / 255.0f;
            vIn[2] = (f32)(u32)((uOld0 & 0x1F) << 3) / 255.0f;
            DynTex_RecolorRGB(vIn, vOut, mRecolor, nRecolorMode);
            // fake match: the (u8) on the blue term, which changes no value.
            uNew0 = (u16)((((u8)(int)(vOut[0] * 255.0f + 0.5f) >> 3) << 11) |
                          (((u8)(int)(vOut[1] * 255.0f + 0.5f) >> 2) << 5) |
                          (u8)((u8)(int)(vOut[2] * 255.0f + 0.5f) >> 3));
            uOld1 = pBlock[1];
            vIn[0] = (f32)(u32)((uOld1 & 0xF800) >> 8) / 255.0f;
            vIn[1] = (f32)(u32)((uOld1 & 0x7E0) >> 3) / 255.0f;
            vIn[2] = (f32)(u32)((uOld1 & 0x1F) << 3) / 255.0f;
            DynTex_RecolorRGB(vIn, vOut, mRecolor, nRecolorMode);
            uNew1 = (u16)((((u8)(int)(vOut[0] * 255.0f + 0.5f) >> 3) << 11) |
                          (((u8)(int)(vOut[1] * 255.0f + 0.5f) >> 2) << 5) |
                          ((u8)(int)(vOut[2] * 255.0f + 0.5f) >> 3));
            if (uOld0 > uOld1) {
                // Four colors: the first key color must stay the larger.
                if (uNew0 > uNew1) {
                    pBlock[0] = uNew0;
                    bSwap = 0;
                    pBlock[1] = uNew1;
                } else {
                    pBlock[0] = uNew1;
                    bSwap = 1;
                    bThreeColors = 0;
                    pBlock[1] = uNew0;
                }
            } else if (uNew0 > uNew1) {
                // Three colors: the first key color must stay the smaller.
                pBlock[0] = uNew1;
                bSwap = 1;
                bThreeColors = 1;
                pBlock[1] = uNew0;
            } else {
                pBlock[0] = uNew0;
                bSwap = 0;
                pBlock[1] = uNew1;
            }
            if (!bSwap) {
                continue;
            }
            // A row of four texels' indices to a byte.
            pIndices = (u8*)&pBlock[2];
            for (i = 0; i < 4; i++) {
                uIndices = 0;
                for (nShift = 0; nShift < 8; nShift += 2) {
                    uIndex = pIndices[i];
                    uIndex = (uIndex & (0xFF << nShift)) >> nShift;
                    if (bThreeColors) {
                        if (uIndex == 0) {
                            uIndices = uIndices | 1 << nShift;
                        } else if (uIndex == 1) {
                            uIndices = uIndices | 0 << nShift;
                        } else if (uIndex == 0x10) {
                            uIndices = uIndices | 0x10 << nShift;
                        } else if (uIndex == 0x11) {
                            uIndices = uIndices | 0x11 << nShift;
                        }
                    } else {
                        if (uIndex == 0) {
                            uIndices = uIndices | 1 << nShift;
                        } else if (uIndex == 1) {
                            uIndices = uIndices | 0 << nShift;
                        } else if (uIndex == 0x10) {
                            uIndices = uIndices | 0x11 << nShift;
                        } else if (uIndex == 0x11) {
                            uIndices = uIndices | 0x10 << nShift;
                        }
                    }
                }
                pIndices[i] = uIndices;
            }
        }
    }
    DCFlushRange(pPixels, DynTex_GetTextureBytes(pTexture));
    GXInvalidateTexAll();
}

s32 DynTex_GetNumTextures(DynTexGroupT* pDynTex) {
    return pDynTex->nTextures;
}

u64 DynTex_GetTexIDByIndex(DynTexGroupT* pDynTex, int iTexture) {
    if (iTexture >= 0 && iTexture < pDynTex->nTextures) {
        return pDynTex->pDynTextures[iTexture].uId;
    }
    return 0;
}

// Only clears the textures' names: DynTex_Compact takes them out.
void DynTex_Remove(DynTexGroupT* pDynTex, u64 TexID) {
    int i;

    for (i = 0; i < pDynTex->nTextures; i++) {
        if (pDynTex->pDynTextures[i].uId == TexID) {
            pDynTex->pDynTextures[i].uId = 0;
        }
    }
}

// Takes out the textures DynTex_Remove dropped: the pixels and palettes of the ones after them move
// down in the buffer, and their rows move up in each table.
void DynTex_Compact(DynTexGroupT* pDynTex) {
    TX_STextureGroup* pTextureGroup = pDynTex->pTextureGroup;
    TX_STextureGroupTexture* pTextureDest = pTextureGroup->pTextures;
    TX_STextureGroupCLUT* pPaletteDest = pTextureGroup->pPalettes;
    TX_STextureGroupTextureExtra* pGXObjDest = pTextureGroup->pGXObjs;
    TX_STextureGroupCLUTExtra* pGXTlutDest = pTextureGroup->pGXTluts;
    DynTextureT* pDynTexture;
    DynTextureT* pDynTextureDest = pDynTex->pDynTextures;
    int iTexture;
    u8 bAnyCompacted;
    s32 nNewPalettes;
    u32 iSizeOffset;
    u32 iSrcSizeOffset;
    s32 nNewTextures;
    int iMipmap;

    iSrcSizeOffset = 0;
    iSizeOffset = 0;
    nNewPalettes = 0;
    bAnyCompacted = 0;
    nNewTextures = 0;
    for (iTexture = 0; iTexture < pDynTex->nTextures; iTexture++) {
        pDynTexture = &pDynTex->pDynTextures[iTexture];
        if (pDynTexture->uId == 0) {
            bAnyCompacted = 1;
            for (iMipmap = 0; pDynTexture->nMips > iMipmap; iMipmap++) {  // fake match: the operands' order
                iSrcSizeOffset += pDynTexture->aMipBytes[iMipmap];
            }
            iSrcSizeOffset += pDynTexture->nPaletteBytes;
            continue;
        }
        for (iMipmap = 0; iMipmap < pDynTexture->nMips; iMipmap++) {
            if (pDynTexture->aMipBytes[iMipmap] != 0 && iSizeOffset != iSrcSizeOffset) {
                memmove(pDynTex->pBuffer + iSizeOffset, pDynTex->pBuffer + iSrcSizeOffset,
                        pDynTexture->aMipBytes[iMipmap]);
                pTextureGroup->pTextures[iTexture].aMips[iMipmap].uPixels = iSizeOffset;
            }
            iSizeOffset += pDynTexture->aMipBytes[iMipmap];
            iSrcSizeOffset += pDynTexture->aMipBytes[iMipmap];
        }
        if (pDynTexture->nPaletteBytes != 0 && iSizeOffset != iSrcSizeOffset) {
            memmove(pDynTex->pBuffer + iSizeOffset, pDynTex->pBuffer + iSrcSizeOffset,
                    pDynTexture->nPaletteBytes);
            pTextureGroup->pPalettes[iTexture].uColors = iSizeOffset;
        }
        iSizeOffset += pDynTexture->nPaletteBytes;
        iSrcSizeOffset += pDynTexture->nPaletteBytes;
        if (bAnyCompacted) {
            memcpy(pTextureDest, &pTextureGroup->pTextures[iTexture], sizeof(TX_STextureGroupTexture));
            memcpy(pPaletteDest, &pTextureGroup->pPalettes[iTexture], sizeof(TX_STextureGroupCLUT));
            memcpy(pGXObjDest, &pTextureGroup->pGXObjs[iTexture], sizeof(TX_STextureGroupTextureExtra));
            memcpy(pGXTlutDest, &pTextureGroup->pGXTluts[iTexture], sizeof(TX_STextureGroupCLUTExtra));
            memcpy(pDynTextureDest, pDynTexture, sizeof(DynTextureT));
            if (pDynTexture->nPaletteBytes != 0) {
                pTextureDest->nPalette = (s8)nNewTextures;
            }
        }
        pDynTextureDest++;
        pTextureDest++;
        pPaletteDest++;
        pGXObjDest++;
        pGXTlutDest++;
        nNewPalettes++;
        nNewTextures++;
    }
    pDynTex->nTextures = nNewTextures;
    pDynTex->pTextureGroup->nTextures = nNewTextures;
    pDynTex->pTextureGroup->nPalettes = nNewPalettes;
    pDynTex->nBufferUsed = iSizeOffset;
}

void DynTex_Reset(DynTexGroupT* pDynTex) {
    if (pDynTex != NULL) {
        pDynTex->nTextures = 0;
        pDynTex->pTextureGroup->nTextures = 0;
        pDynTex->pTextureGroup->nPalettes = 0;
        pDynTex->nBufferUsed = 0;
    }
}

// Fills in pDynTexture for a texture and its palette (NULL: none), each level's bytes and the
// palette's rounded up to 16. Returns them all added up.
static s32 DynTex_CalcTextureSizes(TX_STextureGroupTexture* pTexture, TX_STextureGroupCLUT* pPalette,
                                   DynTextureT* pDynTexture) {
    u32 nWidth = pTexture->nWidth;
    u32 nHeight = pTexture->nHeight;
    s32 nTotal = 0;
    int nBits;
    int i;

    memset(pDynTexture, 0, sizeof(DynTextureT));
    pDynTexture->uId = pTexture->uName;
    pDynTexture->nMips = pTexture->nMips;
    nBits = DynTex_GetFormatBits(pTexture->nFormat);
    for (i = 0; i < pDynTexture->nMips; i++) {
        pDynTexture->aMipBytes[i] = (nHeight * (nBits * nWidth) + 7) >> 3;
        nWidth >>= 1;
        nHeight >>= 1;
        pDynTexture->aMipBytes[i] = (pDynTexture->aMipBytes[i] + 15) & ~15;
        nTotal += pDynTexture->aMipBytes[i];
    }
    if (pPalette != NULL) {
        nBits = DynTex_GetFormatBits(pPalette->nFormat);
        pDynTexture->nPaletteBytes = ((u32)nBits * pPalette->nEntries + 7) >> 3;
    } else {
        pDynTexture->nPaletteBytes = 0;
    }
    pDynTexture->nPaletteBytes = (pDynTexture->nPaletteBytes + 15) & ~15;
    nTotal += pDynTexture->nPaletteBytes;
    return nTotal;
}

// Gives a texture new pixels (pPixels holds its levels back to back; NULL: the ones it has), puts
// them through the color matrix pRecolor (NULL: no change) and flushes them out to the GPU.
void DynTex_UpdateTexturePixels(DynTexGroupT* pDynTex, int iTexture, u8* pPixels, void* pRecolor,
                                s32 nRecolorMode) {
    DynTextureT* pDynTexture = &pDynTex->pDynTextures[iTexture];
    TX_STextureGroupTexture* pTexture = &pDynTex->pTextureGroup->pTextures[iTexture];
    u32 nBase = pTexture->aMips[0].uPixels;
    int i;

    for (i = 0; i < pDynTexture->nMips; i++) {
        if (pPixels != NULL) {
            memcpy(pDynTex->pBuffer + pTexture->aMips[i].uPixels,
                   pPixels + (pTexture->aMips[i].uPixels - nBase), pDynTexture->aMipBytes[i]);
        }
        if (pRecolor != NULL) {
            DynTex_RecolorTexture(pTexture, pDynTex->pBuffer, pRecolor, nRecolorMode);
        }
        DCFlushRange(pDynTex->pBuffer + pTexture->aMips[i].uPixels, pDynTexture->aMipBytes[i]);
        GXInvalidateTexAll();
    }
}

// Gives a texture a new palette (NULL: the one it has) and flushes it out to the GPU. pRecolor and
// nRecolorMode are not used.
void DynTex_UpdateTexturePalette(DynTexGroupT* pDynTex, int iTexture, s16* pPalette, void* pRecolor,
                                 s32 nRecolorMode) {
    DynTextureT* pDynTexture = &pDynTex->pDynTextures[iTexture];
    TX_STextureGroupCLUT* pTexPalette = &pDynTex->pTextureGroup->pPalettes[iTexture];

    if (pPalette != NULL) {
        memcpy(pDynTex->pBuffer + pTexPalette->uColors, pPalette, pDynTexture->nPaletteBytes);
    }
    DCFlushRange(pDynTex->pBuffer + pTexPalette->uColors, pDynTexture->nPaletteBytes);
    GXInvalidateTexAll();
}

// Adds a texture like spSrcTexture, with a palette like pSrcPalette (NULL: none), at the end of the
// group's buffer. Its pixels and palette are copied from pPixels and pColors; a NULL leaves the room
// for the loader to fill. Copied pixels go through the color matrix pRecolor (NULL: no change).
// Returns the texture's index, or 0 when the buffer has no room for it.
static s32 DynTex_AddTexture(DynTexGroupT* pDynTex, TX_STextureGroupTexture* spSrcTexture,
                             TX_STextureGroupCLUT* pSrcPalette,
                             u8* pPixels, u8* pColors, void* pRecolor, s32 nRecolorMode) {
    char szName[16];
    s32 iDynTexture;
    TX_STextureGroupTexture* pTexture;
    TX_STextureGroupCLUT* pPalette;
    s32 nBytes;
    int i;
    DynTextureT* pDynTexture;
    u32 nSrcBase;

    pPalette = NULL;
    iDynTexture = pDynTex->nTextures;
    memcpy(&pDynTex->pTextureGroup->pTextures[iDynTexture], spSrcTexture, sizeof(TX_STextureGroupTexture));
    pTexture = &pDynTex->pTextureGroup->pTextures[iDynTexture];
    pDynTexture = &pDynTex->pDynTextures[iDynTexture];
    if (pSrcPalette != NULL) {
        pTexture->nPalette = (s8)iDynTexture;
        memcpy(&pDynTex->pTextureGroup->pPalettes[iDynTexture], pSrcPalette, sizeof(TX_STextureGroupCLUT));
        pPalette = &pDynTex->pTextureGroup->pPalettes[iDynTexture];
    } else {
        memset(&pDynTex->pTextureGroup->pPalettes[iDynTexture], 0, sizeof(TX_STextureGroupCLUT));
    }
    if ((u32)(pDynTex->nBufferUsed + DynTex_CalcTextureSizes(pTexture, pPalette, pDynTexture)) >
        (u32)pDynTex->nBufferSize) {
        SKA_UnpackSwappedName(&spSrcTexture->uName, szName);
        return 0;
    }
    nSrcBase = pTexture->aMips[0].uPixels;
    for (i = 0; i < pDynTexture->nMips; i++) {
        nBytes = pDynTexture->aMipBytes[i];
        if (pPixels != NULL) {
            memcpy(pDynTex->pBuffer + pDynTex->nBufferUsed,
                   pPixels + (pTexture->aMips[i].uPixels - nSrcBase), nBytes);
        }
        pTexture->aMips[i].uPixels = pDynTex->nBufferUsed;
        if (pPixels != NULL && pRecolor != NULL) {
            DynTex_RecolorTexture(pTexture, pDynTex->pBuffer, pRecolor, nRecolorMode);
        }
        pDynTex->nBufferUsed += nBytes;
    }
    if (pDynTexture->nPaletteBytes != 0) {
        if (pColors != NULL) {
            memcpy(pDynTex->pBuffer + pDynTex->nBufferUsed, pColors, pDynTexture->nPaletteBytes);
        }
        pPalette->uColors = pDynTex->nBufferUsed;
        pDynTex->nBufferUsed += pDynTexture->nPaletteBytes;
    }
    pDynTex->nTextures++;
    pDynTex->pTextureGroup->nTextures++;
    if (pPalette != NULL) {
        pDynTex->pTextureGroup->nPalettes++;
    }
    return pDynTex->nTextures - 1;
}

// The size of a texture's level iMip in 16-byte blocks, rounded up.
static u32 DynTex_GetMipmapBlocks(TX_STextureGroupTexture* pTexture, int iMip) {
    u32 nHeight = pTexture->nHeight;
    u32 nWidth = pTexture->nWidth;
    int i;
    u32 nSize;

    for (i = 0; i < iMip; i++) {
        nHeight >>= 1;
        nWidth >>= 1;
    }
    nSize = (nHeight * nWidth * DynTex_GetFormatBits(pTexture->nFormat) + 7) >> 3;
    nSize = (nSize + 15) >> 4;
    return nSize;
}

// The size of all of a texture's levels in 16-byte blocks.
static s32 DynTex_GetTextureBlocks(TX_STextureGroupTexture* pTexture) {
    int i;
    s32 nBlocks = 0;

    for (i = 0; i < pTexture->nMips; i++) {
        nBlocks += DynTex_GetMipmapBlocks(pTexture, i);
    }
    return nBlocks;
}

// The size in 16-byte blocks the texture file gives a palette: 256 colors of 16 or 32 bits, or a
// 16-color palette's 64 bytes.
static s32 DynTex_GetPaletteBlocks(TX_STextureGroupCLUT* pPalette) {
    if (pPalette->nEntries > 16) {
        if (DynTex_GetFormatBits(pPalette->nFormat) == 16) {
            return 256 * 2 / 16;
        }
        return 256 * 4 / 16;
    }
    return 16 * 4 / 16;
}

// The size of a texture's level iMip in bytes, rounded up.
static u32 DynTex_GetMipmapBytes(TX_STextureGroupTexture* pTexture, int iMip) {
    u32 nHeight = pTexture->nHeight;
    u32 nWidth = pTexture->nWidth;
    int i;
    u32 nSize;

    for (i = 0; i < iMip; i++) {
        nHeight >>= 1;
        nWidth >>= 1;
    }
    nSize = (nHeight * nWidth * DynTex_GetFormatBits(pTexture->nFormat) + 7) >> 3;
    return nSize;
}

// The size of all of a texture's levels in bytes.
static s32 DynTex_GetTextureBytes(TX_STextureGroupTexture* pTexture) {
    int i;
    s32 nBytes = 0;

    for (i = 0; i < pTexture->nMips; i++) {
        nBytes += DynTex_GetMipmapBytes(pTexture, i);
    }
    return nBytes;
}

static void DynTex_InitLoadRequestQueue(void) {
    int i;

    gpDynTexState->nQueued = 0;
    for (i = 0; i < DYNTEX_NUM_LOAD_REQUESTS; i++) {
        gpDynTexState->aLoadRequests[i].bUsed = 0;
        gpDynTexState->aLoadRequests[i].pfnBegin = NULL;
        gpDynTexState->aLoadRequests[i].pfnEnd = NULL;
        gpDynTexState->apQueue[i] = NULL;
    }
}

DynTexLoadRequestT* DynTex_GetFreeLoadRequest(void) {
    int i;

    for (i = 0; i < DYNTEX_NUM_LOAD_REQUESTS; i++) {
        if (!gpDynTexState->aLoadRequests[i].bUsed) {
            return &gpDynTexState->aLoadRequests[i];
        }
    }
    return NULL;
}

void DynTex_AddLoadRequestToQueue(DynTexLoadRequestT* pRequest) {
    gpDynTexState->apQueue[gpDynTexState->nQueued] = pRequest;
    pRequest->bUsed = 1;
    gpDynTexState->nQueued++;
}

// Takes the first request off the queue.
static DynTexLoadRequestT* DynTex_PopLoadRequestFromQueue(void) {
    int i;
    DynTexLoadRequestT* pRequest = gpDynTexState->apQueue[0];

    for (i = 0; i < gpDynTexState->nQueued; i++) {
        if (i == DYNTEX_NUM_LOAD_REQUESTS - 1) {
            gpDynTexState->apQueue[i] = NULL;
        } else {
            gpDynTexState->apQueue[i] = gpDynTexState->apQueue[i + 1];
        }
    }
    gpDynTexState->nQueued--;
    return pRequest;
}

void DynTex_RemoveAllLoadRequests(void) {
    if (gpDynTexState->pCurRequest != NULL) {
        gpDynTexState->pCurRequest->bUsed = 0;
    }
    while (gpDynTexState->nQueued != 0) {
        DynTex_PopLoadRequestFromQueue()->bUsed = 0;
    }
    if (gpDynTexState->eLoadState != DYNTEX_LOAD_IDLE) {
        gpDynTexState->eLoadState = DYNTEX_LOAD_CANCELLED;
    }
}

// Sets up the GX texture and palette objects of each texture in the group. Always 1.
s32 DynTex_InitGXTextures(DynTexGroupT* pDynTex) {
    int i;
    TX_STextureGroupTexture* pTexture;
    TX_STextureGroupCLUT* pPalette;
    TX_STextureGroupTextureExtra* pGXObj;
    TX_STextureGroupCLUTExtra* pGXTlut;
    int iMip;

    if (pDynTex == NULL) {
        return 1;
    }
    for (i = 0; i < pDynTex->nTextures; i++) {
        DynTextureT* pDynTexture = &pDynTex->pDynTextures[i];

        pTexture = &pDynTex->pTextureGroup->pTextures[i];
        pPalette = &pDynTex->pTextureGroup->pPalettes[i];
        pGXObj = &pDynTex->pTextureGroup->pGXObjs[i];
        pGXTlut = &pDynTex->pTextureGroup->pGXTluts[i];
        if (pDynTexture->uId == 0) {
            continue;
        }
        for (iMip = 0; iMip < pTexture->nMips; iMip++) {
            pTexture->aMips[iMip].nUnreadVRAMAddress += (s16)pDynTex->pTextureGroup->nVRAMOffset;
        }
        if (pTexture->nPalette == -1) {
            GXInitTexObj(&pGXObj->tex, pDynTex->pTextureGroup->pPixels + pTexture->aMips[0].uPixels,
                         pTexture->nWidth, pTexture->nHeight, pTexture->nFormat,
                         (pTexture->uWrapFlags & TX_TEXTURE_CLAMP_S) ? GX_CLAMP : GX_REPEAT,
                         (pTexture->uWrapFlags & TX_TEXTURE_CLAMP_T) ? GX_CLAMP : GX_REPEAT,
                         pTexture->nMips > 1 ? 1 : 0);
        } else {
            GXInitTexObjCI(&pGXObj->tex, pDynTex->pTextureGroup->pPixels + pTexture->aMips[0].uPixels,
                           pTexture->nWidth, pTexture->nHeight, pTexture->nFormat,
                           (pTexture->uWrapFlags & TX_TEXTURE_CLAMP_S) ? GX_CLAMP : GX_REPEAT,
                           (pTexture->uWrapFlags & TX_TEXTURE_CLAMP_T) ? GX_CLAMP : GX_REPEAT, 0, GX_TLUT0);
            if (pPalette != NULL) {
                GXInitTlutObj(&pGXTlut->tlut, pDynTex->pTextureGroup->pColors + pPalette->uColors,
                              pPalette->nFormat, pPalette->nEntries);
            }
        }
        if (pTexture->nMips > 1) {
            GXInitTexObjLOD(&pGXObj->tex, GX_LIN_MIP_LIN, GX_LINEAR, 0.0f, pTexture->nMips - 1.0f, -2.0f, 0,
                            0, GX_ANISO_1);
        }
        pTexture->nGXObj = i;
    }
    return 1;
}

// Called once the skins' materials are set up with the group's textures; nothing is done with it.
void DynTex_OnMaterialsSetUp(DynTexGroupT* pDynTex) {
    TX_OnMaterialsSetUp_Empty(pDynTex->pTextureGroup);
}

// Says whose textures the next ones put on the load list are, and which file they are read from.
void DynTex_SetTexLoadInfo(DynTexLoadInfoT* pTexLoadInfo) {
    gpDynTexState->pLoadInfo = pTexLoadInfo;
}

// qsort's comparison for the load list: textures in the order their pixels lie in the file.
static s32 DynTex_CompareLoadOrder(const void* pA, const void* pB) {
    f32 fA = (s32)((DynTexLoadTextureT*)pA)->pTexture->aMips[0].uPixels;
    f32 fB = (s32)((DynTexLoadTextureT*)pB)->pTexture->aMips[0].uPixels;

    return (fA < fB) ? -1 : (fA >= fB);
}

// Puts the texture named TexID, and the one paired with it, on the list of textures to load, with
// the color matrix their colors go through (NULL: none). A name the character's bank does not have
// is left out.
void DynTex_AddTextureToAsyncLoadList(u64 TexID, void* pRecolor, s32 nRecolorMode) {
    char szName[16];
    int iTexture = TX_uiFindTextureIndexFromID(gpDynTexState->pLoadInfo->pBank, TexID);

    if (iTexture != (int)TX_NO_TEXTURE_INDEX) {
        gpDynTexState->aLoadTextures[gpDynTexState->nLoadTextures].pTexture =
            TX_spGetTextureGroupTextureFromIndex(gpDynTexState->pLoadInfo->pBank, iTexture);
    } else {
        SKA_UnpackName(&TexID, szName);
        return;
    }
    gpDynTexState->aLoadTextures[gpDynTexState->nLoadTextures].pRecolor = pRecolor;
    gpDynTexState->aLoadTextures[gpDynTexState->nLoadTextures].nRecolorMode = nRecolorMode;
    gpDynTexState->aLoadTextures[gpDynTexState->nLoadTextures].nDynTexture = -1;
    gpDynTexState->nLoadTextures++;
    if (gpDynTexState->aLoadTextures[gpDynTexState->nLoadTextures - 1].pTexture->uFlags & TX_TEXTURE_PAIRED) {
        gpDynTexState->aLoadTextures[gpDynTexState->nLoadTextures].pTexture =
            TX_spGetTextureGroupTextureFromIndex(gpDynTexState->pLoadInfo->pBank, iTexture + 1);
        gpDynTexState->aLoadTextures[gpDynTexState->nLoadTextures].pRecolor = pRecolor;
        gpDynTexState->aLoadTextures[gpDynTexState->nLoadTextures].nRecolorMode = nRecolorMode;
        gpDynTexState->aLoadTextures[gpDynTexState->nLoadTextures].nDynTexture = -1;
        // The pair stays on the list only when it has the same name.
        if ((gpDynTexState->aLoadTextures[gpDynTexState->nLoadTextures - 1].pTexture->uFlags &
             TX_TEXTURE_PAIRED) &&
            gpDynTexState->aLoadTextures[gpDynTexState->nLoadTextures - 1].pTexture->uName ==
                gpDynTexState->aLoadTextures[gpDynTexState->nLoadTextures].pTexture->uName) {
            gpDynTexState->nLoadTextures++;
        }
    }
}

void DynTex_ResetAsyncLoader() {
    gpDynTexState->nLoadTextures = 0;
}

// Starts loading the textures on the list, in the order they lie in the file. They go into the
// running request's group; pDynTex is not used.
void DynTex_BeginAsyncLoading(DynTexGroupT* pDynTex) {
    gpDynTexState->bTextureDone = 1;
    gpDynTexState->bReadDone = 1;
    gpDynTexState->nBytesRead = 0;
    gpDynTexState->nNextTexture = 0;
    gpDynTexState->eLoadState = DYNTEX_LOAD_RUNNING;
    qsort(gpDynTexState->aLoadTextures, gpDynTexState->nLoadTextures, sizeof(DynTexLoadTextureT),
          DynTex_CompareLoadOrder);
}

static u8 DynTex_IsAsyncLoadingDone(void) {
    int bDone = 0;

    if (gpDynTexState->nQueued == 0 && gpDynTexState->eLoadState == DYNTEX_LOAD_IDLE) {
        bDone = 1;
    }
    return bDone;
}

void DynTex_WaitEndOfTextureLoad(void) {
    while (!DynTex_IsAsyncLoadingDone()) {
        DiscError_WaitForDrive();
        DynTex_ProgressAsyncLoading();
        Displ_WaitFrameEmpty();
    }
}

// File_ReadAsync's callback: nBytes more of the texture have arrived.
static void DynTex_LoadCallback(int nBytes, int nError) {
    gpDynTexState->nUnread = nBytes;
    gpDynTexState->nBytesRead = gpDynTexState->nBytesRead + nBytes;
    gpDynTexState->bReadDone = 1;
    if (gpDynTexState->nBytesRead >= gpDynTexState->nBytesToRead) {
        gpDynTexState->bTextureDone = 1;
    }
}

// One step of the loader, run each frame while textures load. With nothing running it starts the
// next request in the queue, whose begin callback puts the character's textures on the list. Then,
// each time a read ends, it copies what arrived into the request's group and starts the next read,
// of at most a read buffer; a texture's first read also adds the texture to the group. After the
// last texture it runs the request's end callback. Returns 0 when a request has ended or been
// cancelled, or none is queued; else 1.
u8 DynTex_ProgressAsyncLoading(void) {
    TX_STextureGroupTexture* spSrcTexture;
    TX_STextureGroupTexture* pTexture;
    TX_STextureGroupCLUT* pPalette;
    DynTexGroupT* pDynTex;
    u32 bReady;
    s32 nLen;

    if (gpDynTexState->eLoadState == DYNTEX_LOAD_CANCELLED) {
        if (gpDynTexState->bReadDone != 0) {
            gpDynTexState->eLoadState = DYNTEX_LOAD_IDLE;
            return 0;
        }
        return 1;
    }
    if (gpDynTexState->eLoadState == DYNTEX_LOAD_IDLE) {
        if (gpDynTexState->nQueued != 0) {
            gpDynTexState->pCurRequest = DynTex_PopLoadRequestFromQueue();
            gpDynTexState->pCurRequest->pfnBegin(gpDynTexState->pCurRequest->pChar);
            if (gpDynTexState->pLoadInfo->hFile < 0) {
                gpDynTexState->pCurRequest->pfnEnd(gpDynTexState->pCurRequest->pChar);
                gpDynTexState->eLoadState = DYNTEX_LOAD_IDLE;
                gpDynTexState->pCurRequest->bUsed = 0;
                return 0;
            }
        } else {
            return 0;
        }
    }
    Displ_DisableInterrupts();
    bReady = gpDynTexState->bReadDone != 0;
    Displ_RestoreInterrupts();
    if (bReady) {
        pDynTex = gpDynTexState->pCurRequest->pLoadInfo->pDynTex;
        // Copy what the last read brought.
        if (gpDynTexState->nBytesRead != 0) {
            Mem_cpy(gpDynTexState->pDest, gpDynTexState->pReadBuffer + gpDynTexState->nCopyOffset,
                    gpDynTexState->nCopyBytes);
            gpDynTexState->pDest += gpDynTexState->nCopyBytes;
            gpDynTexState->nBytesCopied += gpDynTexState->nCopyBytes;
            gpDynTexState->nCopyOffset = 0;
        }
        if (gpDynTexState->bTextureDone) {
            if (gpDynTexState->eLoadState == DYNTEX_LOAD_RUNNING) {
                // The texture being read is all in: recolor it and flush it out to the GPU.
                if (gpDynTexState->nBytesRead != 0 && gpDynTexState->nNextTexture > 0) {
                    DynTex_UpdateTexturePixels(
                        pDynTex, gpDynTexState->aLoadTextures[gpDynTexState->nNextTexture - 1].nDynTexture,
                        NULL, gpDynTexState->aLoadTextures[gpDynTexState->nNextTexture - 1].pRecolor,
                        gpDynTexState->aLoadTextures[gpDynTexState->nNextTexture - 1].nRecolorMode);
                    if (pDynTex
                            ->pDynTextures[gpDynTexState->aLoadTextures[gpDynTexState->nNextTexture - 1]
                                               .nDynTexture]
                            .nPaletteBytes != 0) {
                        DynTex_UpdateTexturePalette(
                            pDynTex,
                            gpDynTexState->aLoadTextures[gpDynTexState->nNextTexture - 1].nDynTexture, NULL,
                            gpDynTexState->aLoadTextures[gpDynTexState->nNextTexture - 1].pRecolor,
                            gpDynTexState->aLoadTextures[gpDynTexState->nNextTexture - 1].nRecolorMode);
                    }
                }
                if (gpDynTexState->nNextTexture == gpDynTexState->nLoadTextures) {
                    gpDynTexState->pCurRequest->pfnEnd(gpDynTexState->pCurRequest->pChar);
                    gpDynTexState->pCurRequest->bUsed = 0;
                    gpDynTexState->eLoadState = DYNTEX_LOAD_IDLE;
                    return 0;
                }
                // The next texture: add it to the group and work out the sectors it lies in.
                spSrcTexture = gpDynTexState->aLoadTextures[gpDynTexState->nNextTexture].pTexture;
                gpDynTexState->nBytesToRead = 0;
                pPalette = NULL;
                if (spSrcTexture->nPalette != -1) {
                    pPalette = &gpDynTexState->pLoadInfo->pBank->pPalettes[spSrcTexture->nPalette];
                }
                gpDynTexState->aLoadTextures[gpDynTexState->nNextTexture].nDynTexture =
                    DynTex_AddTexture(gpDynTexState->pCurRequest->pLoadInfo->pDynTex, spSrcTexture, pPalette,
                                      NULL, NULL,
                                      gpDynTexState->aLoadTextures[gpDynTexState->nNextTexture].pRecolor,
                                      gpDynTexState->aLoadTextures[gpDynTexState->nNextTexture].nRecolorMode);
                pTexture = &pDynTex->pTextureGroup
                                ->pTextures[gpDynTexState->aLoadTextures[gpDynTexState->nNextTexture]
                                                .nDynTexture];
                gpDynTexState->pDest = pDynTex->pBuffer + pTexture->aMips[0].uPixels;
                gpDynTexState->nFileOffset =
                    gpDynTexState->pLoadInfo->nTexFileBase + spSrcTexture->aMips[0].uPixels;
                gpDynTexState->nFileOffset &= ~(DVD_SECTOR_SIZE - 1);
                gpDynTexState->nCopyOffset = gpDynTexState->pLoadInfo->nTexFileBase +
                                             spSrcTexture->aMips[0].uPixels - gpDynTexState->nFileOffset;
                gpDynTexState->nTextureBytes = DynTex_GetTextureBlocks(spSrcTexture) << 4;
                if (pPalette != NULL) {
                    gpDynTexState->nTextureBytes += DynTex_GetPaletteBlocks(pPalette) << 4;
                }
                gpDynTexState->nBytesToRead = gpDynTexState->nTextureBytes + gpDynTexState->nCopyOffset;
                gpDynTexState->nBytesToRead =
                    (gpDynTexState->nBytesToRead + (DVD_SECTOR_SIZE - 1)) & ~(DVD_SECTOR_SIZE - 1);
                gpDynTexState->nNextTexture++;
            }
            gpDynTexState->nBytesRead = 0;
            gpDynTexState->nBytesCopied = 0;
            gpDynTexState->bTextureDone = 0;
        }
        nLen = gpDynTexState->nBytesToRead - gpDynTexState->nBytesRead;
        if (nLen > gpDynTexState->nReadBufferSize) {
            nLen = gpDynTexState->nReadBufferSize;
        }
        gpDynTexState->nCopyBytes = nLen - gpDynTexState->nCopyOffset;
        if (gpDynTexState->nBytesCopied + gpDynTexState->nCopyBytes > gpDynTexState->nTextureBytes) {
            gpDynTexState->nCopyBytes = gpDynTexState->nTextureBytes - gpDynTexState->nBytesCopied;
        }
        gpDynTexState->bReadDone = 0;
        File_ReadAsync(gpDynTexState->pLoadInfo->hFile, gpDynTexState->pReadBuffer, nLen,
                       gpDynTexState->nFileOffset + gpDynTexState->nBytesRead, DynTex_LoadCallback);
        return 1;
    }
    return 1;
}

// Bits per pixel of a texture format, 0 for one not listed. Of the palette formats only
// GX_TL_RGB5A3 gets its own 16 bits: GX_TL_IA8 and GX_TL_RGB565 have the values of GX_TF_I4 and
// GX_TF_I8 and get theirs.
static int DynTex_GetFormatBits(int nFormat) {
    int nBits = 0;

    switch (nFormat) {
    case GX_TF_I4:
    case GX_TF_C4:
    case GX_TF_CMPR:
        nBits = 4;
        break;
    case GX_TF_I8:
    case GX_TF_C8:
        nBits = 8;
        break;
    case GX_TL_RGB5A3:
    case GX_TF_RGB565:
    case GX_TF_RGB5A3:
        nBits = 16;
        break;
    case GX_TF_RGBA8:
        nBits = 32;
        break;
    }
    return nBits;
}
