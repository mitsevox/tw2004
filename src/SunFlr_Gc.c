// SunFlr_Gc.c: the GameCube's part of the sun flare. Per view, it copies the depth buffer around
// the sun to memory, and from a copy works out how much of the sun is visible.

#include "glows.h"
#include "camera.h"
#include "core/startup.h"
#include "gx.h"
#include "unsorted/cull.h"

static u32  SF_uGetCopiedZ(u8* pImage, int x, int y);
static void SF_vPrimitiveToFrameBufferCoordinate(void* pRenderCtx, f32* pIn, f32* pOut);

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

// Copies the depth buffer around the sun into the view's copy for the field three ahead. The window
// of pixels is centred on the sun and cut to the view.
void SF_vCopyZBufferZone(s32 iViewport_p) {
    void* pRenderCtx;
    int nSunX;
    f32 v[4];
    int nSunY;
    int iCopy = (gDispFrameCount + 3) % SUNFLARE_NUM_ZCOPIES;
    int nLeft;
    int nTop;
    SunFlareZCopy* pCopy;
    int nX;
    int nY;
    int nEndY;
    int nEndX;
    int nRight;
    SF_SSunFlareViewportInfo* pViewportInfo;
    int nBottom;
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
    v[0] = pViewportInfo->fSunX;
    v[1] = pViewportInfo->fSunY;
    v[2] = pViewportInfo->fSunZ;
    v[3] = 1.0f;
    SF_vPrimitiveToFrameBufferCoordinate(pRenderCtx, v, v);
    if (v[0] < -500000.0f || v[0] > 500000.0f) {
        v[0] = 500000.0f;
    }
    if (v[1] < -500000.0f || v[1] > 500000.0f) {
        v[1] = 500000.0f;
    }
    nSunX = v[0];
    nSunY = v[1];

    // The view's edges on the screen.
    v[0] = 0.0f;
    v[1] = 0.0f;
    SF_vPrimitiveToFrameBufferCoordinate(pRenderCtx, v, v);
    nLeft = v[0];
    nTop = v[1];
    v[0] = 1.0f;
    v[1] = 1.0f;
    SF_vPrimitiveToFrameBufferCoordinate(pRenderCtx, v, v);
    nRight = v[0];
    nBottom = v[1];

    if (nLeft < 0) {
        nLeft = 0;
    }
    if (nTop < 0) {
        nTop = 0;
    }
    if (nRight > SCREEN_WIDTH) {
        nBottom = SCREEN_WIDTH;
    }
    if (nBottom > SCREEN_HEIGHT) {
        nBottom = SCREEN_HEIGHT;
    }

    // Columns: the copy starts on a multiple of 4 and stays inside the 512-wide screen.
    nX = nSunX - SUNFLARE_WINDOW_WIDTH / 2;
    nY = nSunY - SUNFLARE_WINDOW_HEIGHT / 2;
    nEndX = nX + SUNFLARE_WINDOW_WIDTH;
    nEndY = nY + SUNFLARE_WINDOW_HEIGHT;
    if (nX < nLeft) {
        nCopyX = nLeft & ~3;
        nWindowX = nLeft - nX;
        nReadX = nLeft - nCopyX;
        nWidth = SUNFLARE_WINDOW_WIDTH - nWindowX;
    } else if (nEndX >= SCREEN_WIDTH) {
        nReadX = nX - (SCREEN_WIDTH - SUNFLARE_ZCOPY_SIZE);
        nCopyX = SCREEN_WIDTH - SUNFLARE_ZCOPY_SIZE;
        nWindowX = 0;
        nWidth = SUNFLARE_WINDOW_WIDTH;
    } else {
        nCopyX = nX & ~3;
        nWindowX = 0;
        nReadX = nX - nCopyX;
        nWidth = SUNFLARE_WINDOW_WIDTH;
    }
    if (nEndX > nRight) {
        nWidth -= nEndX - nRight;
    }

    // Rows, the same within the 448-high screen.
    if (nY < nTop) {
        nCopyY = nTop & ~3;
        nWindowY = nTop - nY;
        nReadY = nTop - nCopyY;
        nHeight = SUNFLARE_WINDOW_HEIGHT - nWindowY;
    } else if (nEndY >= SCREEN_HEIGHT) {
        nReadY = nY - (SCREEN_HEIGHT - SUNFLARE_ZCOPY_SIZE);
        nCopyY = SCREEN_HEIGHT - SUNFLARE_ZCOPY_SIZE;
        nWindowY = 0;
        nHeight = SUNFLARE_WINDOW_HEIGHT;
    } else {
        nCopyY = nY & ~3;
        nWindowY = 0;
        nReadY = nY - nCopyY;
        nHeight = SUNFLARE_WINDOW_HEIGHT;
    }
    if (nEndY > nBottom) {
        nHeight -= nEndY - nBottom;
    }

    pCopy = &pViewportInfo->aZCopies[iCopy];
    pCopy->nWindowX = nWindowX;
    pCopy->nWindowY = nWindowY;
    pCopy->nReadX = nReadX;
    pCopy->nReadY = nReadY;
    pCopy->nWidth = nWidth;
    pCopy->nHeight = nHeight;

    // The sun's depth as a 24-bit Z value. Below 0 counts as 0, and a value of 2^24 or more becomes
    // one that no pixel's depth is above.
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

// How much of the sun is visible in the view, from 0 (hidden) to 1, by the depth copy of the field
// being drawn: the weights of the window's pixels with nothing in front of the sun.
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
static void SF_vPrimitiveToFrameBufferCoordinate(void* pRenderCtx, f32* pIn, f32* pOut) {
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
