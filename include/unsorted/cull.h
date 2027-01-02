#ifndef UNSORTED_CULL_H
#define UNSORTED_CULL_H

// Types shared by the camera and visibility code. The render camera's lens is camera.h's CA_SCamera.

#include "camera.h"

typedef struct {
    float x, y, z;
} Vec3;

typedef struct {
    float x, y, z, w;
} Vec4;

typedef struct {
    float x, y, z;
    float radius;
} Sphere;

// A render context: a lens, a frame buffer and the part of it to draw into, with
// what is worked out from them (RC_UpdateRenderCtxScreen) and from the model being drawn
// (RC_vSetRenderCtxTransformationMatrix).
typedef struct RC_SRenderCtx {
    f32  vClearColor[4];            // 0x000  what RC_ClearRenderCtxScreen fills the screen with
    CA_SCamera* pLens;              // 0x010
    VM_SViewport* pViewport;        // 0x014  the part of the frame buffer it draws into
    FB_SFrameBuffer* pFrameBuffer;  // 0x018
    f32  mModelToWorld[4][4];       // 0x01C
    f32  mViewToScreen[4][4];       // 0x05C  the projection
    f32  mViewToScreenTransposed[4][4];     // 0x09C  the same, as the GameCube library takes it
    f32  mWorldToScreen[4][4];      // 0x0DC
    f32  mModelToView[4][4];        // 0x11C
    f32  mModelToViewTransposed[4][4];      // 0x15C  the same, as the GameCube library takes it
    f32  mModelToScreen[4][4];      // 0x19C
    u8   bIdentityModel;            // 0x1DC  mModelToWorld is the identity: the model is in world space
    u8   unk1DD[0x1E0 - 0x1DD];
    f32  fFocalLength;              // 0x1E0  in frame buffer pixels
    f32  fUnreadCenterX;            // 0x1E4  } the viewport's center, as fractions of the frame buffer
    f32  fUnreadCenterY;            // 0x1E8  } (Y from the bottom)
    f32  fUnread1;                  // 0x1EC  1
    f32  fUnread2;                  // 0x1F0  16773216
    f32  fNearZ;                    // 0x1F4  the lens's near clip distance, farther for a longer lens
    f32  fFarZ;                     // 0x1F8  the lens's far clip distance
    f32  fTanHalfViewX;             // 0x1FC  } the angles from the middle of the view to its sides, across
    f32  fTanHalfViewY;             // 0x200  } and down
    f32  fSinHalfViewX;             // 0x204  }
    f32  fSinHalfViewY;             // 0x208  }
    f32  fCosHalfViewX;             // 0x20C  }
    f32  fCosHalfViewY;             // 0x210  }
    f32  fSinWideViewX;             // 0x214  } the same for a view with twice the tangents, for culling
    f32  fCosWideViewX;             // 0x218  } things that may be a little out of view
    f32  fSinWideViewY;             // 0x21C  }
    f32  fCosWideViewY;             // 0x220  }
    f32  fTanHalfFov;               // 0x224  of the lens's field of view
    f32  fOneOverTanHalfFov;        // 0x228
    s32  nUnread;                   // 0x22C  0
    f32  fUnreadZoomLog2;           // 0x230  how many times wider than a 60-degree view 640 pixels wide, as
                                    //        a power of 2
} RC_SRenderCtx;
LAYOUT_ASSERT(RC_SRenderCtx, 0x234);

// GoRenderCtx_Gc.c
void RC_vSetRenderCtxFrameBuffer(RC_SRenderCtx* spRenderCtx_p, FB_SFrameBuffer* spFrameBuffer_p);
FB_SFrameBuffer* RC_spGetRenderCtxFrameBuffer(RC_SRenderCtx* spRenderCtx_p);
// After its lens, viewport or frame buffer changed.
void RC_UpdateRenderCtxScreen(RC_SRenderCtx* spRenderCtx_p);

// LLMath_Gc.c: dest = A x M, all four floats (A a row vector; dest may be A).
void LLMath_mat44fltMultiply(f32 (*M)[4], Vec4* A, Vec4* dest);

// LLObj_Gc.c: where a sphere is in a camera's view (LLObj_ClipSphere, LLObj_ClipObject).
enum {
    CLIP_IN_VIEW = 1,           // wholly in view
    CLIP_OUT_OF_VIEW = 2,
    CLIP_CROSSES_SIDE = 4,      // crosses the view's left, right, top or bottom
    CLIP_CROSSES_NEAR = 8       // crosses the near clip distance
};

// What it is tested against.
enum {
    CLIP_TO_VIEW = 0,
    CLIP_TO_WIDE_VIEW = 1       // a view with twice the tangents across and down
};

struct UObjMesh;
int  LLObj_ClipSphere(Sphere* pSphere, RC_SRenderCtx* pRenderCtx, int nClipView);  // pSphere in camera space
int  LLObj_ClipObject(struct UObjMesh* pMesh, RC_SRenderCtx* pRenderCtx, int nClipView, f32 fScale);
f32  RC_fGetRenderCtxNearZClip(RC_SRenderCtx* spRenderCtx_p);
f32  RC_fGetRenderCtxFarZClip(RC_SRenderCtx* spRenderCtx_p);
CA_EProjectionMode CA_GetCameraProjectionMode(CA_SCamera* pLens);

#endif
