// SunFlr_Gc.c: the GameCube's part of the sun flare. Per view, it copies the depth buffer around
// the sun to memory, and from a copy works out how much of the sun is visible.

#include "glows.h"
#include "camera.h"
#include "core/startup.h"
#include "gx.h"
#include "unsorted/cull.h"

static u32  SF_uGetCopiedZ(u8* pImage, int x, int y);
static void SF_vPrimitiveToFrameBufferCoordinate(RC_SRenderCtx* pRenderCtx, f32* pIn, f32* pOut);

f32 gSunFlareCoverageWeights[SUNFLARE_WINDOW_HEIGHT][SUNFLARE_WINDOW_WIDTH] = {
    {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f},
    {1.0f, 2.0f, 2.0f, 3.0f, 3.0f, 2.0f, 2.0f, 1.0f},
    {1.0f, 2.0f, 3.0f, 4.0f, 4.0f, 3.0f, 2.0f, 1.0f},
    {1.0f, 2.0f, 3.0f, 4.0f, 4.0f, 3.0f, 2.0f, 1.0f},
    {1.0f, 2.0f, 2.0f, 3.0f, 3.0f, 2.0f, 2.0f, 1.0f},
    {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f},
};

// Works out the scale that makes all the coverage weights together count as 1.
void SF_vPlatformInit(void) {
    int y;
    int x;
    f32 fSum;

    fSum = 0.0f;
    for (y = 0; y < SUNFLARE_WINDOW_HEIGHT; y++) {
        for (x = 0; x < SUNFLARE_WINDOW_WIDTH; x++) {
            fSum += gSunFlareCoverageWeights[y][x];
        }
    }
    gpSunFlareMgr->fCoverageScale = 1.0f / fSum;
}

void SF_vPlatformClose(void) {
}

// Gives a view its depth copies' memory. Only the first two copies' settings are cleared.
void SF_vPlatformVPInit(s32 iViewport_p, SF_SSunFlareViewportInfo* pViewportInfo) {
    memset(pViewportInfo->aZCopies, 0, 2 * sizeof(pViewportInfo->aZCopies[0]));
    pViewportInfo->nZCopyBytes = SUNFLARE_ZCOPY_BYTES;
    pViewportInfo->pBuffer = Circular_MemAllocFunc(SUNFLARE_NUM_ZCOPIES * SUNFLARE_ZCOPY_BYTES, MEMTYPE_LOW,
                                                   32, "SunFlr_Gc.c", 110);
    pViewportInfo->aZCopies[0].pImage = pViewportInfo->pBuffer;
    pViewportInfo->aZCopies[1].pImage = pViewportInfo->pBuffer + SUNFLARE_ZCOPY_BYTES;
    pViewportInfo->aZCopies[2].pImage = pViewportInfo->pBuffer + 2 * SUNFLARE_ZCOPY_BYTES;
    pViewportInfo->aZCopies[3].pImage = pViewportInfo->pBuffer + 3 * SUNFLARE_ZCOPY_BYTES;
}

void SF_vPlatformVPClose(s32 iViewport_p, SF_SSunFlareViewportInfo* pViewportInfo) {
    Circular_MemFreeFunc(pViewportInfo->pBuffer);
}

// Copies the depth buffer around the sun into the one of the view's copies that is read three frames
// later. The window of pixels has the sun in its middle and is cut to the view.
void SF_vCopyZBufferZone(s32 iViewport_p) {
    struct RC_SRenderCtx* pRenderCtx;
    int nSunX;
    f32 vPoint[4];
    int nSunY;
    int iCopy = (gDispFrameCount + 3) % SUNFLARE_NUM_ZCOPIES;
    int nViewLeft;
    int nViewTop;
    SunFlareZCopy* pCopy;
    int nWindowLeft;
    int nWindowTop;
    int nWindowBottom;
    int nWindowRight;
    int nViewRight;
    SF_SSunFlareViewportInfo* pViewportInfo;
    int nViewBottom;
    int nCopyX;
    int nReadX;
    int nReadY;
    int nWindowX;
    int nWindowY;
    int nWidth;
    int nCopyY;
    int nHeight;

    pViewportInfo = &gpSunFlareMgr->viewportInfo[iViewport_p];
    pRenderCtx = ViewController_GetRenderContext(iViewport_p);

    // The sun on the screen in pixels; a coordinate more than 500000 from 0 becomes 500000.
    vPoint[0] = pViewportInfo->fSunX;
    vPoint[1] = pViewportInfo->fSunY;
    vPoint[2] = pViewportInfo->fSunZ;
    vPoint[3] = 1.0f;
    SF_vPrimitiveToFrameBufferCoordinate(pRenderCtx, vPoint, vPoint);
    if (vPoint[0] < -500000.0f || vPoint[0] > 500000.0f) {
        vPoint[0] = 500000.0f;
    }
    if (vPoint[1] < -500000.0f || vPoint[1] > 500000.0f) {
        vPoint[1] = 500000.0f;
    }
    nSunX = vPoint[0];
    nSunY = vPoint[1];

    // The view's edges on the screen.
    vPoint[0] = 0.0f;
    vPoint[1] = 0.0f;
    SF_vPrimitiveToFrameBufferCoordinate(pRenderCtx, vPoint, vPoint);
    nViewLeft = vPoint[0];
    nViewTop = vPoint[1];
    vPoint[0] = 1.0f;
    vPoint[1] = 1.0f;
    SF_vPrimitiveToFrameBufferCoordinate(pRenderCtx, vPoint, vPoint);
    nViewRight = vPoint[0];
    nViewBottom = vPoint[1];

    if (nViewLeft < 0) {
        nViewLeft = 0;
    }
    if (nViewTop < 0) {
        nViewTop = 0;
    }
    if (nViewRight > SCREEN_WIDTH) {
        nViewBottom = SCREEN_WIDTH;
    }
    if (nViewBottom > SCREEN_HEIGHT) {
        nViewBottom = SCREEN_HEIGHT;
    }

    // Columns: the copy starts on a multiple of 4 and stays inside the 512-wide screen.
    nWindowLeft = nSunX - SUNFLARE_WINDOW_WIDTH / 2;
    nWindowTop = nSunY - SUNFLARE_WINDOW_HEIGHT / 2;
    nWindowRight = nWindowLeft + SUNFLARE_WINDOW_WIDTH;
    nWindowBottom = nWindowTop + SUNFLARE_WINDOW_HEIGHT;
    if (nWindowLeft < nViewLeft) {
        nCopyX = nViewLeft & ~3;
        nWindowX = nViewLeft - nWindowLeft;
        nReadX = nViewLeft - nCopyX;
        nWidth = SUNFLARE_WINDOW_WIDTH - nWindowX;
    } else if (nWindowRight >= SCREEN_WIDTH) {
        nReadX = nWindowLeft - (SCREEN_WIDTH - SUNFLARE_ZCOPY_SIZE);
        nCopyX = SCREEN_WIDTH - SUNFLARE_ZCOPY_SIZE;
        nWindowX = 0;
        nWidth = SUNFLARE_WINDOW_WIDTH;
    } else {
        nCopyX = nWindowLeft & ~3;
        nWindowX = 0;
        nReadX = nWindowLeft - nCopyX;
        nWidth = SUNFLARE_WINDOW_WIDTH;
    }
    if (nWindowRight > nViewRight) {
        nWidth -= nWindowRight - nViewRight;
    }

    // Rows, the same within the 448-high screen.
    if (nWindowTop < nViewTop) {
        nCopyY = nViewTop & ~3;
        nWindowY = nViewTop - nWindowTop;
        nReadY = nViewTop - nCopyY;
        nHeight = SUNFLARE_WINDOW_HEIGHT - nWindowY;
    } else if (nWindowBottom >= SCREEN_HEIGHT) {
        nReadY = nWindowTop - (SCREEN_HEIGHT - SUNFLARE_ZCOPY_SIZE);
        nCopyY = SCREEN_HEIGHT - SUNFLARE_ZCOPY_SIZE;
        nWindowY = 0;
        nHeight = SUNFLARE_WINDOW_HEIGHT;
    } else {
        nCopyY = nWindowTop & ~3;
        nWindowY = 0;
        nReadY = nWindowTop - nCopyY;
        nHeight = SUNFLARE_WINDOW_HEIGHT;
    }
    if (nWindowBottom > nViewBottom) {
        nHeight -= nWindowBottom - nViewBottom;
    }

    pCopy = &pViewportInfo->aZCopies[iCopy];
    pCopy->nWindowX = nWindowX;
    pCopy->nWindowY = nWindowY;
    pCopy->nReadX = nReadX;
    pCopy->nReadY = nReadY;
    pCopy->nWidth = nWidth;
    pCopy->nHeight = nHeight;

    // The sun's depth as a 24-bit Z value: 0 if the top bit is set, and past any pixel's depth if it
    // doesn't fit in 24 bits.
    pCopy->uSunZ = 16777216.0f * (1.0f - pViewportInfo->fSunZ);
    if (pCopy->uSunZ & 0x80000000) {
        pCopy->uSunZ = 0;
    }
    if (pCopy->uSunZ & 0x7F000000) {
        pCopy->uSunZ = 0x0FFFFFFF;
    }

    if (nHeight > 0 && nWidth > 0) {
        DCFlushRange(pCopy->pImage, pViewportInfo->nZCopyBytes);
        GXSetTexCopySrc(nCopyX, nCopyY, SUNFLARE_ZCOPY_SIZE, SUNFLARE_ZCOPY_SIZE);
        GXSetTexCopyDst(SUNFLARE_ZCOPY_SIZE, SUNFLARE_ZCOPY_SIZE, GX_TF_Z24X8, 0);
        GXCopyTex(pCopy->pImage, 0);
    }
}

// Does nothing here: SF_vUpdateSunFlare makes the depth copies with SF_vCopyZBufferZone.
void SF_vStoreZBufferZone(s32 iViewport_p) {
}

// The 24-bit depth at pixel (x, y) of a depth copy. The texture is made of 4 x 4 pixel tiles; each
// holds its pixels' high bytes (two bytes a pixel, the second one used), then their middle and low
// bytes.
static u32 SF_uGetCopiedZ(u8* pImage, int x, int y) {
    SunFlareZTile* pTile;
    u32 uZ;

    pTile = &((SunFlareZTile*)pImage)[x / 4 + y / 4 * (SUNFLARE_ZCOPY_SIZE / 4)];
    uZ = pTile->aHigh[y & 3][x & 3][1] << 16;
    uZ |= pTile->aMidLow[y & 3][x & 3][0] << 8;
    return uZ | pTile->aMidLow[y & 3][x & 3][1];
}

// How much of the sun is visible in the view, from 0 (hidden) to 1, by the depth copy made three
// frames ago: the weights of the window's pixels with nothing in front of the sun.
f32 SF_fComputeZBufferCoverage(s32 iViewport_p, SF_SSunFlareViewportInfo* spSunFlareViewportInfo) {
    int y;
    int x;
    f32 fSum;
    SunFlareZCopy* pCopy;
    u8* pImage;
    u32 uZ;

    fSum = 0.0f;
    pCopy = &spSunFlareViewportInfo->aZCopies[gDispFrameCount % SUNFLARE_NUM_ZCOPIES];
    pImage = pCopy->pImage;
    for (y = 0; y < pCopy->nHeight; y++) {
        for (x = 0; x < pCopy->nWidth; x++) {
            uZ = SF_uGetCopiedZ(pImage, x + pCopy->nReadX, y + pCopy->nReadY);
            if (uZ > pCopy->uSunZ) {
                fSum += gSunFlareCoverageWeights[y + pCopy->nWindowY][x + pCopy->nWindowX];
            }
        }
    }
    fSum *= gpSunFlareMgr->fCoverageScale;
    return fSum;
}

// Turns a point on a render context's screen (0..1 across and down) into frame buffer pixels. pOut
// may be pIn.
static void SF_vPrimitiveToFrameBufferCoordinate(RC_SRenderCtx* pRenderCtx, f32* pIn, f32* pOut) {
    VM_SViewport* pViewport;
    FB_SFrameBuffer* pFrameBuffer;
    f32 fLeft;
    f32 fWidth;
    f32 fTop;
    f32 fHeight;

    pViewport = RC_spGetRenderCtxViewport(pRenderCtx);
    fLeft = VM_fGetViewportLeft(pViewport);
    fWidth = VM_fGetViewportWidth(pViewport);
    pOut[0] = pIn[0] * fWidth + fLeft;
    fTop = VM_fGetViewportTop(pViewport);
    fHeight = VM_fGetViewportHeight(pViewport);
    pOut[1] = pIn[1] * fHeight + fTop;
    pFrameBuffer = RC_spGetRenderCtxFrameBuffer(pRenderCtx);
    fLeft = FB_fGetFrameBufferOffsetX(pFrameBuffer);
    fWidth = FB_fGetFrameBufferWidth(pFrameBuffer);
    pOut[0] = pOut[0] * fWidth + fLeft;
    fTop = FB_fGetFrameBufferOffsetY(pFrameBuffer);
    fHeight = FB_fGetFrameBufferHeight(pFrameBuffer);
    pOut[1] = pOut[1] * fHeight + fTop;
}
