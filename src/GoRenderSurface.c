// GoRenderSurface.c: the render surfaces (gRenderSurfaces): the screen's, made at start-up, and those
// with a buffer of their own. Selecting one only picks which of the color and alpha channels drawing
// writes, not where the drawing goes.

#include "engine.h"
#include "gx.h"

RS_SRenderSurface gRenderSurfaces[RENDERSURFACE_NUM_SURFACES];

s32 gCurrentRenderSurface;

static s32  RenderSurface_CalcSize(s32 nSurface);

// Clears every slot and makes the screen's surface.
void RenderSurface_InitOnce(void) {
    int i;

    for (i = 0; i < RENDERSURFACE_NUM_SURFACES; i++) {
        Mem_set(&gRenderSurfaces[i], 0, sizeof(RS_SRenderSurface));
        gRenderSurfaces[i].nType = RENDERSURFACE_TYPE_FREE;
    }
    gCurrentRenderSurface = RENDERSURFACE_SCREEN;
    RenderSurface_Create(RENDERSURFACE_TYPE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, RENDERSURFACE_FORMAT_32BIT,
                         8, RENDERSURFACE_SCREEN);
}

// Fills in slot nSurface and, unless it is the screen, gives it a buffer. Returns 0 if there was no
// memory.
int RenderSurface_Create(s32 nType, s32 nWidth, s32 nHeight, s32 nPixelFormat, s32 nUnread,
                         s32 nSurface) {
    gRenderSurfaces[nSurface].nType = nType;
    gRenderSurfaces[nSurface].nWidth = nWidth;
    gRenderSurfaces[nSurface].nHeight = nHeight;
    gRenderSurfaces[nSurface].nUnreadSelectedWidth = nWidth;
    gRenderSurfaces[nSurface].nUnreadSelectedHeight = nHeight;
    gRenderSurfaces[nSurface].nUnreadField = 0;
    gRenderSurfaces[nSurface].nUnreadPixelFormat = nPixelFormat;
    gRenderSurfaces[nSurface].nPixelFormat = nPixelFormat;
    gRenderSurfaces[nSurface].nUnread = nUnread;
    gRenderSurfaces[nSurface].nSize = RenderSurface_CalcSize(nSurface);
    if (nType != RENDERSURFACE_TYPE_SCREEN) {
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
    Mem_set(&gRenderSurfaces[nSurface], 0, sizeof(RS_SRenderSurface));
    gRenderSurfaces[nSurface].nType = RENDERSURFACE_TYPE_FREE;
}

// Selects surface nSurface. The lowest set bit of uWrites (DS_WRITE_*) picks the channels
// drawing writes.
void RenderSurface_Select(s32 nSurface, s32 nWidth, s32 nHeight, s32 nField, u32 uWrites, s32 nPixelFormat) {
    gCurrentRenderSurface = nSurface;
    if (uWrites & DS_WRITE_ALL) {
        GXSetAlphaUpdate(1);
        GXSetColorUpdate(1);
    } else if (uWrites & DS_WRITE_NOTHING) {
        GXSetAlphaUpdate(0);
        GXSetColorUpdate(0);
    } else if (uWrites & DS_WRITE_ALPHA) {
        GXSetAlphaUpdate(1);
        GXSetColorUpdate(0);
    } else if (uWrites & DS_WRITE_COLOR) {
        GXSetAlphaUpdate(0);
        GXSetColorUpdate(1);
    }
    gRenderSurfaces[nSurface].nUnreadSelectedWidth = nWidth;
    gRenderSurfaces[nSurface].nUnreadSelectedHeight = nHeight;
    gRenderSurfaces[nSurface].nUnreadField = nField;
    gRenderSurfaces[nSurface].nUnreadPixelFormat = nPixelFormat;
}

// The size of slot nSurface in bytes, or 0 if the slot is free.
s32 RenderSurface_GetSize(s32 nSurface) {
    if (gRenderSurfaces[nSurface].nType == RENDERSURFACE_TYPE_FREE) {
        return 0;
    }
    return gRenderSurfaces[nSurface].nSize;
}

// Works out slot nSurface's size in bytes from its width, height and pixel format.
static s32 RenderSurface_CalcSize(s32 nSurface) {
    s32 nBytesPerPixel = 0;

    if (gRenderSurfaces[nSurface].nPixelFormat == RENDERSURFACE_FORMAT_32BIT) {
        nBytesPerPixel = 4;
    } else if (gRenderSurfaces[nSurface].nPixelFormat == RENDERSURFACE_FORMAT_32BIT_2) {
        nBytesPerPixel = 4;
    } else if (gRenderSurfaces[nSurface].nPixelFormat == RENDERSURFACE_FORMAT_16BIT) {
        nBytesPerPixel = 2;
    } else if (gRenderSurfaces[nSurface].nPixelFormat == RENDERSURFACE_FORMAT_8BIT ||
               gRenderSurfaces[nSurface].nPixelFormat == RENDERSURFACE_FORMAT_8BIT_2) {
        nBytesPerPixel = 1;
    }
    return nBytesPerPixel * (gRenderSurfaces[nSurface].nWidth * gRenderSurfaces[nSurface].nHeight);
}
