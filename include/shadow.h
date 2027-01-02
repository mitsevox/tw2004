// shadow.h: shadow.c's state, the golfer's shadow (gShadow, 0x500 bytes, reached through
// gpShadow): the render camera the golfer's shadow is drawn with and the 256x256 palette
// texture it is drawn into.

#ifndef SHADOW_H
#define SHADOW_H

#include "camera.h"
#include "character.h"
#include "engine.h"
#include "gx.h"

struct Ball;

typedef struct Shadow {
    u8          aLut[256][4];   // 0x000  the texture's palette: entry 0 clear, the rest the shadow's
                                //        intensity (fn_800B2360)
    void*       pImage;         // 0x400  the texture's pixels: the screen copy's buffer
    CA_SCamera* pLens;          // 0x404  } the render camera the shadow is drawn with,
    VM_SViewport* pRect;        // 0x408  }   made from these three
    FB_SFrameBuffer* pFrameBuf; // 0x40C  }
    struct RC_SRenderCtx* pCamera;  // 0x410  }
    f32         vCenter[4];     // 0x414  } the square of ground it covers: its centre and half its
    f32         fHalfX;         // 0x424  }   size (Shadow_DrawGolferIntoTexture, each time it is drawn)
    f32         fHalfZ;         // 0x428  }
    u8          unk42C[0x454 - 0x42C];
    s32         nWidth;         // 0x454  } the texture's size in pixels (256 x 256)
    s32         nHeight;        // 0x458  }
    GxTexture   tex;            // 0x45C
    ShaderObject aMesh[2];      // 0x48C  a mesh object per view (Skin.c's SD_InitShaderObject sets it up,
                                //        SD_FreeShaderObject frees it)
    f32         fUnread1;       // 0x4DC  } 30, 0, 0, 0 and 1 from Shadow_Init; not read
    f32         fUnread2;       // 0x4E0  }
    s32         nUnread1;       // 0x4E4  }
    f32         fUnread3;       // 0x4E8  }
    s32         nUnread2;       // 0x4EC  }
    s32         nUnread3;       // 0x4F0  set to 0 by Shadow_StartFrame; not read
    u8          unk4F4[0x500 - 0x4F4];
} Shadow;
LAYOUT_ASSERT(Shadow, 0x500);

extern Shadow* gpShadow;
extern f32   gShadowMeshLift;   // how far the shadow's ground mesh is lifted (Shadow_DrawOnGround)
extern f32   gShadowFlatLift;   // how far the flat shadow is lifted (fn_800B2DB0)
extern s32   gShadowMostStrips; // the most strips and vertices a shadow mesh has used
extern s32   gShadowMostVerts;  //   (Shadow_DrawOnGround)
#define SHADOW_NUM_STRIPS 0x200 // strips in the shadow's ground mesh: the ground strips it asks for
#define SHADOW_NUM_VERTS  0x800 // vertices in the shadow's ground mesh
// The shadow's ground mesh, made by Shadow_Init (SHADOW_NUM_STRIPS strips,
// SHADOW_NUM_VERTS vertices):
extern DynRenderDrawIn* gpShadowStrips; // the strips
extern u16*  gpShadowIndices;   // the vertex indices
extern f32*  gpShadowTexCoords; // the texture coordinates, two a vertex
extern u8*   gpShadowColors;    // the colours, four bytes a vertex
extern f32*  gpShadowPositions; // the positions, three a vertex

void Shadow_SetStrength(f32 f); // how dark the shadows are, 0..1
void Shadow_InitTexture(void);
void Shadow_Init(u8 bHigh);
void Shadow_StartFrame(void);
void Shadow_Shutdown(void);
void Shadow_DrawGolferIntoTexture(struct Character* pChar, int nView, u8 bFlat);
void Shadow_DrawOnGround(struct Character* pChar, int nView, u8 bFlat);

// GoBallShadow.c: the balls' shadows
void BS_vInit(void);
void BS_vRender(struct Ball* pBall, int iPlayer_p); // the shadow of player iPlayer_p's ball
void BS_vClose(void);

#endif
