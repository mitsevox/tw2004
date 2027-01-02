// LLTex.c: texture banks: made from a stream object's data ('txf ' and the like), searched and freed;
// and the GPU's texture stages set up to draw with one of a bank's textures.

#include "engine.h"
#include "gx.h"

static void TX_GXSetTexCoordGen(int nCoord, int nFunc, int nSrc, int nMtx);
static TX_STextureGroup* TX_spParseTextureGroupFromStream(u8* vpStreamData_p,
                                                          TX_STextureGroup* spTextureGroupSrc,
                                                          int iVRAMOffset_p);

static u8 gbConstantAlphaActive;
u8* gpConstantAlphaActive = &gbConstantAlphaActive;

// Turns constant alpha off, points the first three stages' constant alpha at constant color 0, and has
// the first three texture coordinates copy the vertices' first.
void TX_vInitModule(void) {
    *gpConstantAlphaActive = 0;
    GXSetTevKAlphaSel(GX_TEVSTAGE0, GX_TEV_KASEL_K0_A);
    GXSetTevKAlphaSel(GX_TEVSTAGE1, GX_TEV_KASEL_K0_A);
    GXSetTevKAlphaSel(GX_TEVSTAGE2, GX_TEV_KASEL_K0_A);
    TX_GXSetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    TX_GXSetTexCoordGen(GX_TEXCOORD1, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    TX_GXSetTexCoordGen(GX_TEXCOORD2, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
}

void TX_vCloseModule(void) {
}

// Sets up the stages that draw with a texture: its color times the vertices', its alpha times theirs or,
// with constant alpha on, the constant color's. The alpha mask, when on, takes the first stage, and its
// alpha goes in place of either. With no bank the vertices' color is drawn untextured. Otherwise:
//   TX_TEXTURE_PAIRED  the next texture gives the alpha and the mask has no effect; with constant alpha
//                      on, the alpha is the constant color's wherever the next texture's is not 0
//   GX_TF_I4, GX_TF_I8 the texture is an alpha alone: the color is the vertices'
//   GX_TF_C8           the constant color's alpha even with constant alpha off
void TX_vSetupTexture(TX_STextureGroup* spTextureGroup, TX_STextureGroupTexture* spTextureGroupTexture) {
    s32 nLastStage;
    TX_STextureGroupTextureExtra* pObj;
    int nStage;

    nStage = 0;
    if (GxUtil_IsAlphaMaskOn()) {
        nStage = 1;
    }
    if (spTextureGroup != NULL) {
        pObj = &spTextureGroup->pGXObjs[spTextureGroupTexture->nGXObj];
        if (spTextureGroupTexture->uFlags & TX_TEXTURE_PAIRED) {
            GXSetNumTexGens(nStage + 1);
            GXSetTevOrder(nStage, nStage, nStage, GX_COLOR0A0);
            nLastStage = nStage + 1;
            GXSetTevOrder(nLastStage, nStage, nLastStage, GX_COLOR0A0);
            if (spTextureGroupTexture->nPalette != -1) {
                GXLoadTlut(&spTextureGroup->pGXTluts[spTextureGroupTexture->nGXObj].tlut, nStage);
            }
            GXLoadTexObj(&pObj[0].tex, nStage);
            GXLoadTexObj(&pObj[1].tex, nLastStage);
            GXSetNumTevStages(nStage + 2);
            if (*gpConstantAlphaActive) {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_APREV, GX_CA_KONST, GX_CA_ZERO);
                    GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                } else {
                    GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_KONST, GX_CA_KONST, GX_CA_ZERO);
                    GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                }
                GXSetTevColorIn(nLastStage, GX_CC_ZERO, GX_CC_CPREV, GX_CC_ONE, GX_CC_ZERO);
                GXSetTevColorOp(nLastStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
                GXSetTevAlphaIn(nLastStage, GX_CA_TEXA, GX_CA_ZERO, GX_CA_KONST, GX_CA_ZERO);
                GXSetTevAlphaOp(nLastStage, GX_TEV_COMP_A8_GT, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
            } else {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_APREV, GX_CA_KONST, GX_CA_ZERO);
                    GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                } else {
                    GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_KONST, GX_CA_KONST, GX_CA_ZERO);
                    GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                }
                GXSetTevColorIn(nLastStage, GX_CC_ZERO, GX_CC_CPREV, GX_CC_ONE, GX_CC_ZERO);
                GXSetTevColorOp(nLastStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
                GXSetTevAlphaIn(nLastStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
                GXSetTevAlphaOp(nLastStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
            }
            return;
        }
        if (spTextureGroupTexture->nFormat == GX_TF_I4 || spTextureGroupTexture->nFormat == GX_TF_I8) {
            GXSetNumTexGens(nStage + 1);
            GXSetTevOrder(nStage, nStage, nStage, GX_COLOR0A0);
            GXLoadTexObj(&pObj->tex, nStage);
            GXSetNumTevStages(nStage + 1);
            if (*gpConstantAlphaActive) {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    return;
                }
                GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_RASC, GX_CC_ONE, GX_CC_ZERO);
                GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_ZERO);
                GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
            } else {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    return;
                }
                GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_RASC, GX_CC_ONE, GX_CC_ZERO);
                GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
                GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
            }
        } else if (spTextureGroupTexture->nFormat == GX_TF_C8) {
            GXSetNumTexGens(nStage + 1);
            nLastStage = nStage;
            GXSetTevOrder(nStage, nStage, nStage, GX_COLOR0A0);
            if (spTextureGroupTexture->nPalette != -1) {
                GXLoadTlut(&spTextureGroup->pGXTluts[spTextureGroupTexture->nGXObj].tlut, nStage);
            }
            GXLoadTexObj(&pObj->tex, nLastStage);
            GXSetNumTevStages(nStage + 1);
            if (*gpConstantAlphaActive) {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevColorIn(nLastStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nLastStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nLastStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_APREV, GX_CA_ZERO);
                    GXSetTevAlphaOp(nLastStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                } else {
                    GXSetTevColorIn(nLastStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nLastStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nLastStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_ZERO);
                    GXSetTevAlphaOp(nLastStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                }
            } else {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevColorIn(nLastStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nLastStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nLastStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_APREV, GX_CA_ZERO);
                    GXSetTevAlphaOp(nLastStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                } else {
                    GXSetTevColorIn(nLastStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nLastStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nLastStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_ZERO);
                    GXSetTevAlphaOp(nLastStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                }
            }
        } else {
            GXSetNumTexGens(nStage + 1);
            GXSetTevOrder(nStage, nStage, nStage, GX_COLOR0A0);
            GXLoadTexObj(&pObj->tex, nStage);
            GXSetNumTevStages(nStage + 1);
            if (*gpConstantAlphaActive) {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_APREV, GX_CA_ZERO);
                    GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                } else {
                    GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_ZERO);
                    GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                }
            } else {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_APREV, GX_CA_ZERO);
                    GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                } else {
                    GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                    GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                    GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
                    GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
                }
            }
        }
        return;
    }
    if (*gpConstantAlphaActive) {
        GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
        GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
        GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_KONST);
        GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
        return;
    }
    GXSetNumTexGens(0);
    GXSetNumTevStages(1);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    GXSetTevColorIn(nStage, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
    GXSetTevColorOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
    GXSetTevAlphaIn(nStage, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA);
    GXSetTevAlphaOp(nStage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
}

TX_STextureGroup* TX_spDownloadData(TStreamData* spStreamData_p, TX_STextureGroup* spTextureGroupSrc,
                                    int iVRAMOffset_p) {
    return TX_spParseTextureGroupFromStream(spStreamData_p->pData, spTextureGroupSrc, iVRAMOffset_p);
}

// Called for a character's dynamic textures once its skins' materials use them; does nothing.
void TX_OnMaterialsSetUp_Empty(TX_STextureGroup* spTextureGroup_p) {
}

// After its 8-byte start the data is a chunk with the bank's own header, then a chunk each of its
// textures, palettes, pixels and palette colors. The bank is made in spTextureGroupSrc or, when it is
// NULL, a new block.
static TX_STextureGroup* TX_spParseTextureGroupFromStream(u8* vpStreamData_p,
                                                          TX_STextureGroup* spTextureGroupSrc,
                                                          int iVRAMOffset_p) {
    int iPalette;
    TX_STextureGroupHeader* spTextureGroupHeader;
    TX_SFileChukHeader* spChunkDesc;
    TX_SFileChukHeader* pPixelsChunk;
    u8* vpGenPtr;
    u8* pColors;
    TX_STextureGroupTexture* spTexture;
    TX_STextureGroupCLUT* pPalette;
    int iTextureGroupSize;
    int iTexture;
    TX_STextureGroup* spTextureGroup;
    int iMipmap;

    // `((T*)p)++` gives the T at p and moves p past it
    vpStreamData_p += sizeof(TX_STextureGroupFileDesc) + sizeof(TX_SFileChukHeader);
    spTextureGroupHeader = ((TX_STextureGroupHeader*)vpStreamData_p)++;
    iTextureGroupSize = sizeof(TX_STextureGroup) +
                        spTextureGroupHeader->nTextures * sizeof(TX_STextureGroupTexture) +
                        spTextureGroupHeader->nPalettes * sizeof(TX_STextureGroupCLUT);
    iTextureGroupSize += spTextureGroupHeader->nTextures * sizeof(TX_STextureGroupTextureExtra) +
                         spTextureGroupHeader->nPalettes * sizeof(TX_STextureGroupCLUTExtra);
    if (spTextureGroupSrc != NULL) {
        spTextureGroup = spTextureGroupSrc;
    } else {
        spTextureGroup = Circular_MemAllocFunc(iTextureGroupSize, MEMTYPE_LOW, 0x10, "LLTex.c", 0x717);
        spTextureGroupSrc = spTextureGroup;
    }
    *(TX_STextureGroupHeader*)spTextureGroup = *spTextureGroupHeader;
    vpGenPtr = (u8*)(spTextureGroupSrc + 1);
    spTextureGroup->pTextures = (TX_STextureGroupTexture*)vpGenPtr;
    vpGenPtr += spTextureGroup->nTextures * sizeof(TX_STextureGroupTexture);
    spTextureGroup->pPalettes = (TX_STextureGroupCLUT*)vpGenPtr;
    vpGenPtr += spTextureGroup->nPalettes * sizeof(TX_STextureGroupCLUT);
    spTextureGroup->pGXObjs = (TX_STextureGroupTextureExtra*)vpGenPtr;
    vpGenPtr += spTextureGroup->nTextures * sizeof(TX_STextureGroupTextureExtra);
    spTextureGroup->pGXTluts = (TX_STextureGroupCLUTExtra*)vpGenPtr;

    spChunkDesc = ((TX_SFileChukHeader*)vpStreamData_p)++;
    Mem_cpy(spTextureGroup->pTextures, vpStreamData_p,
            spTextureGroup->nTextures * sizeof(TX_STextureGroupTexture));
    vpStreamData_p += spChunkDesc->nSize;
    spChunkDesc = ((TX_SFileChukHeader*)vpStreamData_p)++;
    Mem_cpy(spTextureGroup->pPalettes, vpStreamData_p,
            spTextureGroup->nPalettes * sizeof(TX_STextureGroupCLUT));
    vpStreamData_p += spChunkDesc->nSize;
    pPixelsChunk = ((TX_SFileChukHeader*)vpStreamData_p)++;
    if (iVRAMOffset_p != TX_VRAMOFFSET_IN_PLACE) {
        spTextureGroup->pPixels = Circular_MemAllocFunc(pPixelsChunk->nSize, MEMTYPE_LOW, 0x20, "LLTex.c",
                                                        0x77A);
        spTextureGroup->nUnreadPixelSize = pPixelsChunk->nSize;
        Mem_cpy(spTextureGroup->pPixels, vpStreamData_p, pPixelsChunk->nSize);
    } else {
        spTextureGroup->pPixels = vpStreamData_p;
    }
    spTextureGroup->nVRAMOffset = iVRAMOffset_p;
    spTextureGroup->bUnread = 0;
    if (iVRAMOffset_p == TX_VRAMOFFSET_NO_FREE) {
        spTextureGroup->bNoFree = 1;
    } else {
        spTextureGroup->bNoFree = 0;
    }

    for (iTexture = 0; iTexture < spTextureGroup->nTextures; iTexture++) {
        spTexture = &spTextureGroup->pTextures[iTexture];
        for (iMipmap = 0; iMipmap < spTexture->nMips; iMipmap++) {
            spTexture->aMips[iMipmap].nUnreadVRAMAddress += (s16)spTextureGroup->nVRAMOffset;
        }
        if (iVRAMOffset_p != TX_VRAMOFFSET_IN_PLACE) {
            if (spTexture->nPalette == -1) {
                GXInitTexObj(&spTextureGroup->pGXObjs[spTexture->nGXObj].tex,
                             spTextureGroup->pPixels + spTexture->aMips[0].uPixels,
                             spTexture->nWidth, spTexture->nHeight, spTexture->nFormat,
                             (spTexture->uWrapFlags & TX_TEXTURE_CLAMP_S) ? GX_CLAMP : GX_REPEAT,
                             (spTexture->uWrapFlags & TX_TEXTURE_CLAMP_T) ? GX_CLAMP : GX_REPEAT,
                             spTexture->nMips > 1 ? 1 : 0);
            } else {
                GXInitTexObjCI(&spTextureGroup->pGXObjs[spTexture->nGXObj].tex,
                               spTextureGroup->pPixels + spTexture->aMips[0].uPixels,
                               spTexture->nWidth, spTexture->nHeight, spTexture->nFormat,
                               (spTexture->uWrapFlags & TX_TEXTURE_CLAMP_S) ? GX_CLAMP : GX_REPEAT,
                               (spTexture->uWrapFlags & TX_TEXTURE_CLAMP_T) ? GX_CLAMP : GX_REPEAT, 0,
                               GX_TLUT0);
            }
            if (spTexture->nMips > 1) {
                GXInitTexObjLOD(&spTextureGroup->pGXObjs[spTexture->nGXObj].tex, GX_LIN_MIP_LIN, GX_LINEAR,
                                0.0f, spTexture->nMips - 1.0f, -2.0f, 0, 0, GX_ANISO_1);
            }
        }
    }

    vpStreamData_p += pPixelsChunk->nSize;
    spChunkDesc = ((TX_SFileChukHeader*)vpStreamData_p)++;
    if (spChunkDesc->nSize > 0) {
        if (iVRAMOffset_p != TX_VRAMOFFSET_IN_PLACE) {
            spTextureGroup->pColors = Circular_MemAllocFunc(spChunkDesc->nSize, MEMTYPE_LOW, 0x20,
                                                            "LLTex.c", 0x7FB);
            spTextureGroup->nColorsSize = spChunkDesc->nSize;
            Mem_cpy(spTextureGroup->pColors, vpStreamData_p, spChunkDesc->nSize);
        } else {
            spTextureGroup->pColors = vpStreamData_p;
        }
    } else {
        spTextureGroup->pColors = NULL;
    }
    if (spTextureGroup->nColorsSize == TX_ONE_PALETTE_SIZE) {
        pColors = spTextureGroup->pColors;
    } else {
        pColors = vpStreamData_p;
    }

    for (iPalette = 0; iPalette < spTextureGroup->nPalettes; iPalette++) {
        pPalette = &spTextureGroup->pPalettes[iPalette];
        pPalette->nUnreadVRAMAddress += (s16)spTextureGroup->nVRAMOffset;
        if (iVRAMOffset_p != TX_VRAMOFFSET_IN_PLACE) {
            // every palette is set up in the bank's first GX palette object
            GXInitTlutObj(&spTextureGroup->pGXTluts->tlut, pColors + pPalette->uColors, pPalette->nFormat,
                          pPalette->nEntries);
        }
    }
    return spTextureGroup;
}

// Frees a bank's pixel and palette data, unless it was loaded with TX_VRAMOFFSET_NO_FREE.
void TX_vFreeTextureDataInTextureGroup(TX_STextureGroup* spTextureGroup_p) {
    if (spTextureGroup_p->pPixels != NULL && spTextureGroup_p->bNoFree != 1) {
        Circular_MemFreeFunc(spTextureGroup_p->pPixels);
        spTextureGroup_p->pPixels = NULL;
    }
    if (spTextureGroup_p->pColors != NULL && spTextureGroup_p->pColors != spTextureGroup_p->pPixels &&
        spTextureGroup_p->bNoFree != 1) {
        Circular_MemFreeFunc(spTextureGroup_p->pColors);
        spTextureGroup_p->pColors = NULL;
    }
}

// Frees a texture bank: its pixel and palette data, then the bank itself.
void TX_vFreeTextureGroup(TX_STextureGroup* spTextureGroup_p) {
    TX_vFreeTextureDataInTextureGroup(spTextureGroup_p);
    Circular_MemFreeFunc(spTextureGroup_p);
}

// The index of the bank's texture with this packed name, or TX_NO_TEXTURE_INDEX.
u32 TX_uiFindTextureIndexFromID(TX_STextureGroup* spTextureGroup_p, u64 uiTextureID_p) {
    u32 ui;
    u64 uTextureID;

    for (ui = 0; ui < spTextureGroup_p->nTextures; ui++) {
        uTextureID = spTextureGroup_p->pTextures[ui].uName;
        if (uTextureID == uiTextureID_p) return ui;
    }
    return TX_NO_TEXTURE_INDEX;
}

// Makes a bank without pixels or palette colors from tables the caller has.
void TX_vInitEmptyDataTextureGroup(TX_STextureGroup* spTextureGroup_p,
                                   TX_STextureGroupTexture* spTextureDesc_p, TX_STextureGroupCLUT* pPalettes,
                                   TX_STextureGroupTextureExtra* spTextureExtraInfo_p,
                                   TX_STextureGroupCLUTExtra* pGXTluts, int iNumTextures, int nNumPalettes) {
    Mem_set(spTextureGroup_p, 0, sizeof(TX_STextureGroup));
    spTextureGroup_p->pTextures = spTextureDesc_p;
    spTextureGroup_p->pPalettes = pPalettes;
    spTextureGroup_p->pGXObjs = spTextureExtraInfo_p;
    spTextureGroup_p->pGXTluts = pGXTluts;
    spTextureGroup_p->nTextures = iNumTextures;
    spTextureGroup_p->nPalettes = nNumPalettes;
}

// As the SDK's GXSetTexCoordGen: texture coordinate nCoord comes from nSrc through function nFunc
// and matrix nMtx.
static void TX_GXSetTexCoordGen(int nCoord, int nFunc, int nSrc, int nMtx) {
    GXSetTexCoordGen2(nCoord, nFunc, nSrc, nMtx, 0, GX_PTIDENTITY);
}
