// gx.h: the GameCube graphics library (GX) calls the game code makes, declared once for every file.
// GX's on/off switches are a byte, its enumerations an int, sizes and positions in pixels a u16.

#ifndef GX_H
#define GX_H

#include "game_types.h"
#include "platform.h"

// GX's objects, filled in by GX and only passed back to it: their contents are GX's own.
typedef struct GXTexObj {
    u32 unk0[8];
} GXTexObj;                     // a texture (0x20 bytes)
typedef struct GXTlutObj {
    u32 unk0[3];
} GXTlutObj;                    // a texture's palette (0xC bytes)
typedef struct GXColor {
    u8 r, g, b, a;
} GXColor;
typedef struct GXColorS10 {
    s16 r, g, b, a;
} GXColorS10;                   // a signed colour for a TEV register (10 bits a component)
typedef struct GXFifoObj {
    u8 unk0[0x80];
} GXFifoObj;                    // the command FIFO (0x80 bytes)

// The video mode GX and VI render with (the SDK's layout, 0x3C bytes).
typedef struct GXRenderModeObj {
    u32 viTVmode;               // 0x00  the TV format and how it scans (bit 0: VI_NON_INTERLACE)
    u16 fbWidth;                // 0x04  the frame's width in pixels
    u16 efbHeight;              // 0x06  its height
    u16 xfbHeight;              // 0x08
    u16 viXOrigin;              // 0x0A
    u16 viYOrigin;              // 0x0C
    u16 viWidth;                // 0x0E
    u16 viHeight;               // 0x10
    u8  unk12[2];
    u32 xFBmode;                // 0x14
    u8  field_rendering;        // 0x18  one field per frame: the viewport jitters by a line
    u8  aa;                     // 0x19
    u8  sample_pattern[12][2];  // 0x1A
    u8  vfilter[7];             // 0x32
    u8  unk39[3];
} GXRenderModeObj;
#define VI_NON_INTERLACE 1
extern GXRenderModeObj GXNtsc480IntDf;  // the SDK's video modes
extern GXRenderModeObj GXPal528IntDf;
extern GXRenderModeObj GXMpal480IntDf;
void GXAdjustForOverscan(GXRenderModeObj* pIn, GXRenderModeObj* pOut, u16 nHor, u16 nVer);
typedef struct GXTexRegion {
    u32 unk0[4];
} GXTexRegion;                  // a texture cache region (0x10 bytes)

// ---- GX's constants, by the SDK's names (its enumeration in brackets) ----------------------------

// Comparisons (GXCompare), and how GXSetAlphaCompare joins two (GXAlphaOp).
#define GX_ALWAYS  7
#define GX_AOP_AND 0
#define GX_LEQUAL  3

// The frame: its pixels (GXPixelFmt), how 16-bit depths are packed (GXZFmt16), the farthest depth, the
// gamma it is copied out with (GXGamma), and the size of a texture cache region (GXTexCacheSize).
#define GX_PF_RGBA6_Z24  1
#define GX_PF_RGB565_Z16 2
#define GX_ZC_LINEAR     0
#define GX_ZC_NEAR       1
#define GX_MAX_Z24       0xFFFFFF
#define GX_GM_1_0        0
#define GX_GM_1_7        1
#define GX_GM_2_2        2
#define GX_TEXCACHE_32K  0

// Which faces are not drawn (GXCullMode), and whether geometry is clipped against the view
// (GXClipMode).
#define GX_CLIP_ENABLE  0
#define GX_CLIP_DISABLE 1
#define GX_CULL_NONE    0

// GXSetProjection's types (GXProjectionType).
#define GX_ORTHOGRAPHIC 1
#define GX_PERSPECTIVE  0

// Blending: the types (GXBlendMode), factors (GXBlendFactor) and logic operations (GXLogicOp).
#define GX_BL_ZERO        0
#define GX_BL_ONE         1
#define GX_BL_SRCALPHA    4
#define GX_BL_INVSRCALPHA 5
#define GX_BM_NONE        0
#define GX_BM_BLEND       1
#define GX_BM_SUBTRACT    3
#define GX_LO_CLEAR       0
#define GX_LO_SET         15

// The fog's types (GXFogType).
#define GX_FOG_NONE 0
#define GX_FOG_LIN  2

// The position matrices (GXPosNrmMtx).
#define GX_PNMTX0 0
#define GX_PNMTX1 3

// The vertex attributes (GXAttr).
#define GX_VA_PNMTXIDX 0          // which matrix moves the vertex, times three
#define GX_VA_POS      9          // the position
#define GX_VA_NRM      10         // the normal
#define GX_VA_CLR0     11         // the color
#define GX_VA_TEX0     13         // the texture coordinates
#define GX_VA_TEX1     14         // the second texture's
#define GX_TEX_MTX_ARRAY 23       // not a vertex's: the array GXLoadTexMtxIndx takes matrices from

// How a vertex gives an attribute (GXAttrType): the value itself, or its index in the array.
#define GX_DIRECT  1
#define GX_INDEX8  2
#define GX_INDEX16 3

// The vertex formats (GXVtxFmt), an attribute's components (GXCompCnt) and their type (GXCompType).
#define GX_CLR_RGBA 1
#define GX_F32      4
#define GX_NRM_XYZ  0
#define GX_POS_XY   0
#define GX_POS_XYZ  1
#define GX_RGBA8    5
#define GX_S8       1
#define GX_S16      3
#define GX_TEX_ST   1
#define GX_VTXFMT0  0
#define GX_VTXFMT1  1
#define GX_VTXFMT2  2
#define GX_VTXFMT3  3
#define GX_VTXFMT4  4
#define GX_VTXFMT7  7

// GXBegin's primitives (GXPrimitive).
#define GX_LINES         0xA8
#define GX_LINESTRIP     0xB0
#define GX_POINTS        0xB8
#define GX_QUADS         0x80
#define GX_TRIANGLEFAN   0xA0
#define GX_TRIANGLES     0x90
#define GX_TRIANGLESTRIP 0x98

// The texture formats (GXTexFmt, GXZTexFmt) and palette formats (GXTlutFmt), and the palette slots
// (GXTlut).
#define GX_TF_I4     0x0
#define GX_TF_I8     0x1
#define GX_TF_RGB565 0x4
#define GX_TF_RGB5A3 0x5
#define GX_TF_RGBA8  0x6
#define GX_TF_C4     0x8
#define GX_TF_C8     0x9
#define GX_TF_CMPR   0xE
#define GX_TF_Z24X8  0x16
#define GX_CTF_A8    0x27       // a screen copy of the alpha alone (GXCopyTex)
#define GX_TL_IA8    0x0
#define GX_TL_RGB5A3 0x2
#define GX_TLUT0     0

// What is drawn outside a texture's 0..1 (GXTexWrapMode).
#define GX_CLAMP  0
#define GX_REPEAT 1

// A texture's filters (GXTexFilter), and how far they follow a slope (GXAnisotropy).
#define GX_ANISO_1     0
#define GX_LINEAR      1
#define GX_LIN_MIP_LIN 5
#define GX_NEAR        0

// The texture coordinates (GXTexCoordID), how each is made (GXTexGenType) and what from
// (GXTexGenSrc).
#define GX_TEXCOORD0     0
#define GX_TEXCOORD1     1
#define GX_TEXCOORD2     2
#define GX_TEXCOORD_NULL 0xFF
#define GX_TG_MTX2x4     1
#define GX_TG_TEX0       4
#define GX_TG_TEX1       5

// The texture matrices (GXTexMtx, GXPTTexMtx) and their type (GXTexMtxType).
#define GX_IDENTITY   0x3C        // no matrix
#define GX_MTX2x4     1           // two rows
#define GX_PTIDENTITY 0x7D        // no second matrix
#define GX_TEXMTX0    30
#define GX_TEXMTX9    0x39

// The texture maps (GXTexMapID).
#define GX_TEXMAP0     0
#define GX_TEXMAP1     1
#define GX_TEXMAP2     2
#define GX_TEXMAP_NULL 0xFF

// The TEV stages (GXTevStageID), and the registers they write (GXTevRegID).
#define GX_TEVPREV   0
#define GX_TEVREG0   1
#define GX_TEVREG1   2
#define GX_TEVREG2   3
#define GX_TEVSTAGE0 0
#define GX_TEVSTAGE1 1
#define GX_TEVSTAGE2 2
#define GX_TEVSTAGE3 3

// A stage's color inputs (GXTevColorArg) and alpha inputs (GXTevAlphaArg).
#define GX_CA_APREV 0
#define GX_CA_A0    1
#define GX_CA_A1    2
#define GX_CA_A2    3
#define GX_CA_TEXA  4
#define GX_CA_RASA  5
#define GX_CA_KONST 6
#define GX_CA_ZERO  7
#define GX_CC_CPREV 0
#define GX_CC_APREV 1
#define GX_CC_C0    2
#define GX_CC_A0    3
#define GX_CC_C1    4
#define GX_CC_A1    5
#define GX_CC_C2    6
#define GX_CC_TEXC  8
#define GX_CC_RASC  10
#define GX_CC_ONE   12
#define GX_CC_KONST 14
#define GX_CC_ZERO  15

// A stage's operation (GXTevOp), bias (GXTevBias) and scale (GXTevScale).
#define GX_CS_SCALE_1 0
#define GX_CS_SCALE_2 1
#define GX_TB_ZERO    0
#define GX_TEV_ADD    0
#define GX_TEV_SUB    1
#define GX_TEV_COMP_A8_GT 14    // alpha only: d, plus c where a is more than b

// The constant colors (GXTevKColorID), and which one a stage reads (GXTevKColorSel,
// GXTevKAlphaSel).
#define GX_KCOLOR0        0
#define GX_KCOLOR1        1
#define GX_KCOLOR2        2
#define GX_TEV_KCSEL_K0   12
#define GX_TEV_KCSEL_K1   13
#define GX_TEV_KCSEL_K2   14
#define GX_TEV_KASEL_K0_A 28
#define GX_TEV_KASEL_K1_A 29

// The order a stage takes a color's channels in (GXTevSwapSel, GXTevColorChan).
#define GX_CH_RED    0
#define GX_CH_GREEN  1
#define GX_CH_BLUE   2
#define GX_CH_ALPHA  3
#define GX_TEV_SWAP0 0

// The channels lighting makes (GXChannelID), where their colors come from (GXColorSrc), and their
// lighting (GXDiffuseFn, GXAttnFn).
#define GX_AF_NONE    2
#define GX_ALPHA0     2
#define GX_COLOR0     0
#define GX_COLOR0A0   4
#define GX_COLOR_NULL 0xFF
#define GX_DF_CLAMP   2
#define GX_DF_NONE    0
#define GX_LIGHT0     1     // light n's bit is GX_LIGHT0 << n
#define GX_SRC_REG    0
#define GX_SRC_VTX    1

// ---- setting GX up and copying the frame out ------------------------------------------------------

GXFifoObj* GXInit(void* pBase, u32 uSize);
void GXInitTexCacheRegion(GXTexRegion* pRegion, u8 b32Bit, u32 uEvenAddr, int eEvenSize, u32 uOddAddr,
                          int eOddSize);
void GXSetScissor(u32 nLeft, u32 nTop, u32 nWidth, u32 nHeight);
void GXSetDispCopySrc(u16 nLeft, u16 nTop, u16 nWidth, u16 nHeight);
void GXSetDispCopyDst(u16 nWidth, u16 nHeight);
u32  GXSetDispCopyYScale(f32 fScale);
void GXSetCopyFilter(u8 bAA, u8 aSamples[12][2], u8 bVFilter, u8 aVFilter[7]);
void GXSetCopyClear(GXColor cClear, u32 uZ);
void GXSetDither(u8 bDither);
void GXSetPixelFmt(int ePixelFmt, int eZFmt);
void GXSetBreakPtCallback(void (*pCallback)(void));
void GXSetDispCopyGamma(int eGamma);

// ---- the matrix library (MTX), for the matrices GX takes -------------------------------------

void PSMTXIdentity(f32 (*pMtx)[4]);
void PSMTXConcat(f32 (*pA)[4], f32 (*pB)[4], f32 (*pOut)[4]);
void PSMTXScale(f32 (*pMtx)[4], f32 fX, f32 fY, f32 fZ);
void PSMTXTrans(f32 (*pMtx)[4], f32 fX, f32 fY, f32 fZ);
u32  PSMTXInvXpose(f32 (*pSrc)[4], f32 (*pInvX)[4]);   // 0: pSrc has no inverse
void C_MTXOrtho(f32 (*pMtx)[4], f32 fTop, f32 fBottom, f32 fLeft, f32 fRight, f32 fNear, f32 fFar);

// ---- the command FIFO -------------------------------------------------------------------------

GXFifoObj* GXGetCPUFifo(void);
void GXGetFifoPtrs(GXFifoObj* pFifo, void** ppRead, void** ppWrite);
void GXEnableBreakPt(void* pBreak);
void GXDisableBreakPt(void);
void GXSetDrawDone(void);
void GXDrawDone(void);
void GXFlush(void);
void GXCopyDisp(void* pDest, u8 bClear);
void GXSetViewportJitter(f32 fLeft, f32 fTop, f32 fWidth, f32 fHeight, f32 fNear, f32 fFar, u32 uField);
void GXGetFifoStatus(GXFifoObj* pFifo, u8* pbOverHigh, u8* pbUnderLow, u32* puCount, u8* pbCpuWrite,
                     u8* pbGpRead, u8* pbWrapped);

// ---- the viewport and projection ----------------------------------------------------------------

void GXSetCullMode(int eMode);
void GXSetProjection(f32 (*pMtx)[4], int eType);
void GXSetCurrentMtx(u32 nId);
void GXSetViewport(f32 fLeft, f32 fTop, f32 fWidth, f32 fHeight, f32 fNear, f32 fFar);
void GXGetViewportv(f32* pViewport);    // 6 values: GXSetViewport's arguments
void GXSetProjectionv(f32* pProj);      // 7 values: the type, then the matrix's terms
void GXGetProjectionv(f32* pProj);

// ---- what drawing writes ----------------------------------------------------------------------

void GXSetAlphaUpdate(u8 bUpdate);
void GXSetColorUpdate(u8 bUpdate);
void GXSetZMode(u8 bCompare, int eCompare, u8 bUpdate);
void GXSetBlendMode(int eType, int eSrcFactor, int eDstFactor, int eLogicOp);
void GXSetFog(int eType, f32 fStartZ, f32 fEndZ, f32 fNearZ, f32 fFarZ, GXColor colour);

// ---- vertex arrays ----------------------------------------------------------------------------

void GXInvalidateVtxCache(void);

// ---- display lists ----------------------------------------------------------------------------

void GXBeginDisplayList(void* pList, u32 uSize);
u32  GXEndDisplayList(void);            // the list's size
void GXCallDisplayList(void* pList, u32 uSize);
void GXResetWriteGatherPipe(void);

// ---- matrices --------------------------------------------------------------------------------

void GXLoadPosMtxImm(f32 (*pMtx)[4], int nId);
void GXLoadNrmMtxImm(f32 (*pMtx)[4], int nId);
void GXSetClipMode(int eMode);
void GXSetArray(int eAttr, void* pBase, u8 nStride);
void GXClearVtxDesc(void);
void GXSetVtxDesc(int eAttr, int eType);
void GXSetVtxAttrFmt(int eFmt, int eAttr, int eCompCnt, int eCompType, u8 nFrac);
void GXBegin(int ePrim, int eFmt, u16 nVerts);

// Where the vertices after a GXBegin are written, whatever their type (the SDK's GXWGFifo).
typedef union PPCWGPipe {
    u8   u8;
    u16  u16;
    u32  u32;
    f32  f32;
} PPCWGPipe;
#define GXWGFifo (*(volatile PPCWGPipe*)0xCC008000)

// LLFont.c: GXBegin and GXEnd as the game calls them, and the check of how full the command FIFO
// has been (raises gGXFifoPeak).
void GxUtil_Begin(u32 nPrim, u32 nFormat, u16 nVerts);
void GxUtil_End(void);
void GxUtil_UpdateFifoPeak(void);

// ---- textures ---------------------------------------------------------------------------------

void GXInitTexObj(GXTexObj* pObj, void* pImage, u16 nWidth, u16 nHeight, int eFormat, int eWrapS,
                  int eWrapT, u8 bMipmap);
void GXInitTexObjCI(GXTexObj* pObj, void* pImage, u16 nWidth, u16 nHeight, int eFormat, int eWrapS,
                    int eWrapT, u8 bMipmap, u32 nTlut);
void GXInitTlutObj(GXTlutObj* pObj, void* pLut, int eFormat, u16 nEntries);
void GXInitTexObjLOD(GXTexObj* pObj, int eMinFilter, int eMagFilter, f32 fMinLod, f32 fMaxLod,
                     f32 fLodBias, u8 bBiasClamp, u8 bEdgeLod, int eMaxAniso);
void GXLoadTexObj(GXTexObj* pObj, int eMap);
void GXLoadTlut(GXTlutObj* pObj, u32 nTlut);
void GXSetNumTexGens(u8 nGens);
void GXLoadTexMtxIndx(u16 nIndex, u32 nId, int eType);
void GXLoadTexMtxImm(f32 (*pMtx)[4], u32 nId, int eType);
void GXSetTexCoordGen2(int nDst, int nFunc, int nSrc, int nMtx, u8 bNormalize, int nPostMtx);
void GXSetAlphaCompare(int eComp0, u8 nRef0, int eOp, int eComp1, u8 nRef1);
void GXSetZCompLoc(u8 bBeforeTex);

// ---- the texture environment (TEV) ------------------------------------------------------------

void GXSetNumTevStages(u8 nStages);
void GXSetTevOrder(int eStage, int eCoord, int eMap, int eColour);
void GXSetTevColor(int eReg, GXColor colour);
void GXSetTevKColor(int eReg, GXColor colour);
void GXSetTevColorS10(int eReg, GXColorS10 colour);
void GXSetTevKColorSel(int eStage, int eSel);
void GXSetTevKAlphaSel(int eStage, int eSel);
void GXSetTevSwapMode(int eStage, int eRasSel, int eTexSel);
void GXSetTevSwapModeTable(int eTable, int eRed, int eGreen, int eBlue, int eAlpha);
void GXSetTevColorIn(int eStage, int eA, int eB, int eC, int eD);
void GXSetTevAlphaIn(int eStage, int eA, int eB, int eC, int eD);
void GXSetTevColorOp(int eStage, int eOp, int eBias, int eScale, u8 bClamp, int eOutReg);
void GXSetTevAlphaOp(int eStage, int eOp, int eBias, int eScale, u8 bClamp, int eOutReg);

// ---- lighting -----------------------------------------------------------------------------------

typedef struct GXLightObj {
    u32 unk0[16];
} GXLightObj;                   // a light (0x40 bytes)

void GXSetNumChans(u8 nChans);
void GXSetChanAmbColor(int eChan, GXColor colour);
void GXSetChanMatColor(int eChan, GXColor colour);
void GXSetChanCtrl(int eChan, u8 bEnable, int eAmbSrc, int eMatSrc, u32 uLightMask, int eDiffFn,
                   int eAttnFn);
void GXInitLightPos(GXLightObj* pLight, f32 x, f32 y, f32 z);
void GXInitLightColor(GXLightObj* pLight, GXColor colour);
void GXLoadLightObjImm(GXLightObj* pLight, int eLight);

// ---- copying the screen into a texture --------------------------------------------------------

void GXSetTexCopySrc(u16 nLeft, u16 nTop, u16 nWidth, u16 nHeight);
void GXSetTexCopyDst(u16 nWidth, u16 nHeight, int eFormat, u8 bMipmap);
void GXCopyTex(void* pDest, u8 bClear);
void GXPixModeSync(void);
void GXInvalidateTexAll(void);
u32  GXGetTexBufferSize(u16 nWidth, u16 nHeight, int eFormat, u8 bMipmap, u8 nMaxLod);

// ---- the game's own GX helpers (GxUtil.c) ----------------------------------------------------

// A texture ready to draw (0x30 bytes): GX's texture object and, for a palette (color-index)
// texture, its palette object. GxUtil_InitTexture fills one in.
typedef struct GxTexture {
    GXTexObj  tex;              // 0x00
    GXTlutObj tlut;             // 0x20  only for a palette texture
    u8        bPalette;         // 0x2C  1: tex is a palette texture
    u8        unk2D[3];
} GxTexture;
LAYOUT_ASSERT(GxTexture, 0x30);

// Fill in pTexture for an image of nWidth x nHeight; with a palette pLut, a palette texture.
void GxUtil_InitTexture(GxTexture* pTexture, int nWidth, int nHeight, void* pImage, void* pLut, int nFormat,
                        int nLutFormat, int nWrapS, int nWrapT);
void RenderState_SetTexture(GxTexture* pTexture);   // make pTexture the texture of the next draw
void* GxUtil_GetScreenCopyPixels(void);             // the screen copy's buffer (gpScreenCopy->pPixels)
void GxUtil_ClearAlphaRect(u8 bClear, f32 fLeft, f32 fTop, f32 fRight, f32 fBottom);

// The alpha mask: a half-size copy of the screen's alpha that TEV stage 0 reads. The alpha of what is
// drawn is scaled by one minus the mask, which keeps it off the pixels where the mask is set.
void GxUtil_InitAlphaMask(void);
void GxUtil_ShutdownAlphaMask_Empty(void);
void GxUtil_StartAlphaMask(int bInverted);
void GxUtil_StopAlphaMask(void);
u8   GxUtil_IsAlphaMaskOn(void);
void GxUtil_SetAlphaMaskStage(u8 bConstantAlpha);

// DepthField.c's textures: the half-size screen copy, and two of the full-size image buffer (nothing
// draws with these two).
extern GxTexture gDFScreenCopyTex;
extern GxTexture gDFBufferTextures[2];

// GoPostFx.c's textures: of its own screen copy (twice), and of the shared one.
extern GxTexture gPostFxFocusTexture;
extern GxTexture gPostFxScreenTextures[2];

#endif
