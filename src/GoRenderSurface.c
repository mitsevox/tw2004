// GoRenderSurface.c: the render surfaces, five slots of off-screen buffers (RenderSurface,
// gRenderSurfaces). Surface 0 is made at start-up for the 512 x 448 screen; the others get a buffer of
// their own. The renderer selects one, with which of the colour and alpha channels are written,
// through RenderSurface_Select.

#include "engine.h"
#include "gx.h"

RenderSurface gRenderSurfaces[5];

s32 gCurrentRenderSurface;

static s32  fn_8002F480(s32 nSurface);

// Clears every slot and makes surface 0, the screen.
void RenderSurface_InitOnce(void) {
    int i;

    for (i = 0; i < 5; i++) {
        Mem_set(&gRenderSurfaces[i], 0, sizeof(RenderSurface));
        gRenderSurfaces[i].nType = 0;
    }
    gCurrentRenderSurface = 0;
    RenderSurface_Create(1, SCREEN_WIDTH, SCREEN_HEIGHT, 1, 8, 0);
}

// Fills in slot nSurface and, unless n0 is 1, gives it a buffer. Returns 0 if there was no memory.
int RenderSurface_Create(s32 n0, s32 nWidth, s32 nHeight, s32 nKind, s32 n20, s32 nSurface) {
    gRenderSurfaces[nSurface].nType = n0;
    gRenderSurfaces[nSurface].nWidth = nWidth;
    gRenderSurfaces[nSurface].nHeight = nHeight;
    gRenderSurfaces[nSurface].nUnreadSelectedWidth = nWidth;
    gRenderSurfaces[nSurface].nUnreadSelectedHeight = nHeight;
    gRenderSurfaces[nSurface].nUnreadField = 0;
    gRenderSurfaces[nSurface].nUnreadPixelFormat = nKind;
    gRenderSurfaces[nSurface].nPixelFormat = nKind;
    gRenderSurfaces[nSurface].nUnread = n20;
    gRenderSurfaces[nSurface].nSize = fn_8002F480(nSurface);
    if (n0 != 1) {
        gRenderSurfaces[nSurface].pBuffer =
            Circular_MemAllocFunc(gRenderSurfaces[nSurface].nSize, MEMTYPE_LOW, 32, "GoRenderSurface.c", 198);
        if ((s32)gRenderSurfaces[nSurface].pBuffer == 0) {
            return 0;
        }
    }
    return 1;
}

// Frees slot nSurface's buffer and clears the slot.
void RenderSurface_Destroy(s32 nSurface) {
    Circular_MemFreeFunc(gRenderSurfaces[nSurface].pBuffer);
    Mem_set(&gRenderSurfaces[nSurface], 0, sizeof(RenderSurface));
    gRenderSurfaces[nSurface].nType = 0;
}

// Selects surface nSurface. The lowest set bit of uFlags (DS_WRITE_*) picks the channels
// drawing writes.
void RenderSurface_Select(s32 nSurface, s32 nC, s32 n10, s32 n14, u32 uFlags, s32 n18) {
    gCurrentRenderSurface = nSurface;
    if (uFlags & DS_WRITE_ALL) {
        GXSetAlphaUpdate(1);
        GXSetColorUpdate(1);
    } else if (uFlags & DS_WRITE_NOTHING) {
        GXSetAlphaUpdate(0);
        GXSetColorUpdate(0);
    } else if (uFlags & DS_WRITE_ALPHA) {
        GXSetAlphaUpdate(1);
        GXSetColorUpdate(0);
    } else if (uFlags & DS_WRITE_COLOR) {
        GXSetAlphaUpdate(0);
        GXSetColorUpdate(1);
    }
    gRenderSurfaces[nSurface].nUnreadSelectedWidth = nC;
    gRenderSurfaces[nSurface].nUnreadSelectedHeight = n10;
    gRenderSurfaces[nSurface].nUnreadField = n14;
    gRenderSurfaces[nSurface].nUnreadPixelFormat = n18;
}

s32 RenderSurface_GetSize(s32 nSurface) {
    if (gRenderSurfaces[nSurface].nType == 0) {
        return 0;
    }
    return gRenderSurfaces[nSurface].nSize;
}

// The size of slot nSurface's buffer in bytes, from its size and pixel kind.
static s32 fn_8002F480(s32 nSurface) {
    s32 nBytes = 0;

    if (gRenderSurfaces[nSurface].nPixelFormat == 1) {
        nBytes = 4;
    } else if (gRenderSurfaces[nSurface].nPixelFormat == 2) {
        nBytes = 4;
    } else if (gRenderSurfaces[nSurface].nPixelFormat == 4) {
        nBytes = 2;
    } else if (gRenderSurfaces[nSurface].nPixelFormat == 8 || gRenderSurfaces[nSurface].nPixelFormat == 16) {
        nBytes = 1;
    }
    return nBytes * (gRenderSurfaces[nSurface].nWidth * gRenderSurfaces[nSurface].nHeight);
}
