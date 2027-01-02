// FE_LogoDesign.c: the Create-A-Player logo editor, where the player draws the five user logos of a
// save profile. A logo is a grid of indexes into one 256-color palette; the one being edited is copied
// into a texture to be shown, and a golfer's clothes get theirs laid out as a texture.

#include "engine.h"
#include "gx.h"
#include "core/startup.h"
#include "frontend/fe.h"

static u8 gLogoTexturePixels[LOGO_NUM_PIXELS];  // the logo FE_LogoDesign_GetLogoAsTexture laid out last
static u8 gbLogoClutLoaded;                     // the palette has been copied from "__LogoSquare"
static s16* gpLogoClut;                         // the palette: a bit of alpha, then 5-5-5 RGB
static FE_LogoDesignMgr_t* gpLogoDesignMgr;

static void FE_LogoDesign_CopyLogoTexturePixels(u8* pDst, u8* pSrc, int bToTexture, int width, int height);
static int  FE_LogoDesign_GetPixelIndex(int x, int y);
static void FE_LogoDesign_LoadClut(void);

// Allocates the palette, all zero until FE_LogoDesign_LoadClut fills it. It is kept until the game is
// left.
void FE_LogoDesign_OpenOnce(void) {
    gpLogoClut = Circular_MemAllocFunc(LOGO_NUM_COLORS * sizeof(s16), MEMTYPE_SYSTEM, 0,
                                       "FE_LogoDesign.c", 47);
    Mem_set(gpLogoClut, 0, LOGO_NUM_COLORS * sizeof(s16));
    gbLogoClutLoaded = 0;
}

void FE_LogoDesign_CloseOnce(void) {
    Circular_MemFreeFunc(gpLogoClut);
    gpLogoClut = NULL;
    gbLogoClutLoaded = 0;
}

// Starts the editor on logo 0, square, for the start-up screens and again for the front end.
void FE_LogoDesign_InitModule(void) {
    gpLogoDesignMgr = Circular_MemAllocFunc(sizeof(FE_LogoDesignMgr_t), MEMTYPE_LOW, 0,
                                            "FE_LogoDesign.c", 67);
    Mem_set(gpLogoDesignMgr, 0, sizeof(FE_LogoDesignMgr_t));
    FE_LogoDesign_LoadClut();
}

// Frees the editor's state; the palette stays.
void FE_LogoDesign_CloseModule(void) {
    Circular_MemFreeFunc(gpLogoDesignMgr);
    gpLogoDesignMgr = NULL;
}

// Picks which of the profile's five logos is edited.
void FE_LogoDesign_SetCurrentLogoNumber(s32 num) {
    gpLogoDesignMgr->nLogo = num;
    gpLogoDesignMgr->bDirty = 1;
}

s32 FE_LogoDesign_GetCurrentLogoNumber(void) {
    return gpLogoDesignMgr->nLogo;
}

// Sets the shape the editor works in, LOGO_SQUARE or LOGO_RECT. The logo keeps its own in
// LogoRecord.nShape, which this leaves alone.
void FE_LogoDesign_SetCurrentLogoMode(s32 mode) {
    gpLogoDesignMgr->nShape = mode;
    gpLogoDesignMgr->bDirty = 1;
}

// Gives a palette color's parts: red, green and blue in steps of 8 up to 248, alpha 0 or 255.
void FE_LogoDesign_GetClutEntry(int clutEntry, u32* red, u32* green, u32* blue, u32* alpha) {
    s16* pCLUT = FE_LogoDesign_GetClut();
    *red = (pCLUT[clutEntry] >> 7) & 0xF8;
    *blue = (pCLUT[clutEntry] << 3) & 0xF8;
    *green = (pCLUT[clutEntry] >> 2) & 0xF8;
    *alpha = (pCLUT[clutEntry] >> 15) & 1;
    if (*alpha) {
        *alpha = 0xFF;
    }
}

// Has the logo being edited copied into its texture again.
void FE_LogoDesign_RefreshLogo(void) {
    gpLogoDesignMgr->bDirty = 1;
}

// Replaces the logo being edited with a ready-made one, a texture of the editor's shape; nothing
// happens when no loaded bank has the texture. The logo is not marked changed.
void FE_LogoDesign_SetLogoToPremadeTexture(char* textureName) {
    u8* pLogoPixels = FE_LogoDesign_GetCurrentLogo()->aPixels;
    u8* pTexturePixels;
    int width;
    int height;
    if (FEtm_GetTexturePixels(textureName, &pTexturePixels)) {
        if (gpLogoDesignMgr->nShape == LOGO_SQUARE) {
            width = LOGO_SQUARE_WIDTH;
            height = LOGO_SQUARE_HEIGHT;
        } else {
            width = LOGO_RECT_WIDTH;
            height = LOGO_RECT_HEIGHT;
        }
        FE_LogoDesign_CopyLogoTexturePixels(pLogoPixels, pTexturePixels, 0, width, height);
    }
}

// Paints one pixel of the logo being edited.
void FE_LogoDesign_SetPixel(int x, int y, int clutEntry) {
    u8* pLogoPixels;
    int nPixel;
    pLogoPixels = FE_LogoDesign_GetCurrentLogo()->aPixels;
    nPixel = FE_LogoDesign_GetPixelIndex(x, y);
    pLogoPixels[nPixel] = clutEntry;
    gpLogoDesignMgr->bDirty = 1;
}

// A pixel's index in LogoRecord.aPixels for the editor's shape, or -1 when it is off the logo.
static int FE_LogoDesign_GetPixelIndex(int x, int y) {
    s32 nShape = gpLogoDesignMgr->nShape;
    if (nShape == LOGO_SQUARE) {
        if (x < 0 || x >= LOGO_SQUARE_WIDTH || y < 0 || y >= LOGO_SQUARE_HEIGHT) {
            return -1;
        }
        return x + y * LOGO_SQUARE_WIDTH;
    }
    if (nShape == LOGO_RECT) {
        if (x < 0 || x >= LOGO_RECT_WIDTH || y < 0 || y >= LOGO_RECT_HEIGHT) {
            return -1;
        }
        return x + y * LOGO_RECT_WIDTH;
    }
    return -1;
}

// Each frame of the front end: when the logo being edited has changed, copies it into the texture the
// menus show it with, the one for the editor's shape.
void FE_LogoDesign_UploadCustomLogo(void) {
    u8* pLogoPixels = FE_LogoDesign_GetCurrentLogo()->aPixels;
    char* szTextureName;
    TX_STextureGroup* pBank;
    TX_STextureGroupTexture* pTex;
    u8* pTexturePixels;
    int width;
    int height;
    if (gpLogoDesignMgr->bDirty) {
        gpLogoDesignMgr->bDirty = 0;
        if (gpLogoDesignMgr->nShape == LOGO_SQUARE) {
            szTextureName = "__LogoSquare";
        } else {
            szTextureName = "__LogoRect";
        }
        TG_iFindTextureGroupAndTexture(FEtm_PackName(szTextureName), &pBank, &pTex);
        if (pTex == NULL) {
            FEtm_FindTexture(szTextureName, &pBank, &pTex);
        }
        if (pTex != NULL) {
            pTexturePixels = pBank->pPixels + pTex->aMips[0].uPixels;
            if (gpLogoDesignMgr->nShape == LOGO_SQUARE) {
                width = LOGO_SQUARE_WIDTH;
                height = LOGO_SQUARE_HEIGHT;
            } else {
                width = LOGO_RECT_WIDTH;
                height = LOGO_RECT_HEIGHT;
            }
            FE_LogoDesign_CopyLogoTexturePixels(pTexturePixels, pLogoPixels, 1, width, height);
            RenderState_SetBankTexture(pBank, pTex);
        }
    }
}

// Copies the palette out of the texture "__LogoSquare", once. While no loaded bank has that texture, the
// next FE_LogoDesign_InitModule tries again.
static void FE_LogoDesign_LoadClut(void) {
    TX_STextureGroup* pBank;
    TX_STextureGroupTexture* pTex;
    s16* pCLUT;
    if (gbLogoClutLoaded == 0) {
        FEtm_FindTexture("__LogoSquare", &pBank, &pTex);
        if (pTex != NULL) {
            pCLUT = FE_LogoDesign_GetClut();
            Mem_cpy(pCLUT, pBank->pColors + pBank->pPalettes[pTex->nPalette].uColors, pBank->nColorsSize);
            gbLogoClutLoaded = 1;
        }
    }
}

// The logo being edited: the menus' own copy while one is being created, else the profile's.
LogoRecord* FE_LogoDesign_GetCurrentLogo(void) {
    if (gpFEProfile->bEditingCopy) {
        return &gpFEProfile->logoCopy;
    }
    return &FE_GetCurrentProfile()->choices.aLogo[gpLogoDesignMgr->nLogo];
}

s16* FE_LogoDesign_GetClut(void) {
    return gpLogoClut;
}

// Returns the palette index of one pixel of the logo being edited, and gives its color's parts as
// FE_LogoDesign_GetClutEntry does.
int FE_LogoDesign_GetPixelColor(int x, int y, u32* r, u32* g, u32* b, u32* a) {
    u8* pLogoPixels = FE_LogoDesign_GetCurrentLogo()->aPixels;
    int clutEntry = pLogoPixels[FE_LogoDesign_GetPixelIndex(x, y)];
    FE_LogoDesign_GetClutEntry(clutEntry, r, g, b, a);
    return clutEntry;
}

// Copies a logo's pixels into a texture (bToTexture 1) or a texture's into a logo (0). A logo is stored
// row by row; a texture is stored as tiles of 8 x 4 pixels, 32 bytes each, a row of tiles after another.
static void FE_LogoDesign_CopyLogoTexturePixels(u8* pDst, u8* pSrc, int bToTexture, int width, int height) {
    int nTileRowSize;
    int nLogoPixel;
    int nRowStart;
    int y;
    int x;
    int nTexturePixel;

    nTileRowSize = (width == LOGO_SQUARE_WIDTH) ? LOGO_SQUARE_WIDTH * 4 : LOGO_RECT_WIDTH * 4;
    for (y = 0, nRowStart = 0; y < height; y++, nRowStart += width) {
        nLogoPixel = nRowStart;
        for (x = 0; x < width; x++) {
            nTexturePixel = (x / 8) * 32 + ((y % 4) * 8 + (y / 4) * nTileRowSize) + x % 8;
            if (bToTexture) {
                pDst[nTexturePixel] = pSrc[nLogoPixel];
            } else {
                pDst[nLogoPixel] = pSrc[nTexturePixel];
            }
            nLogoPixel++;
        }
    }
    DCFlushRange(pDst, LOGO_NUM_PIXELS);
    GXInvalidateTexAll();
}

// Lays a logo out as a texture for a golfer's clothes. Every call returns the same buffer, so the last
// logo is overwritten.
u8* FE_LogoDesign_GetLogoAsTexture(u8* pLogoPixels, int width, int height) {
    FE_LogoDesign_CopyLogoTexturePixels(gLogoTexturePixels, pLogoPixels, 1, width, height);
    return gLogoTexturePixels;
}
