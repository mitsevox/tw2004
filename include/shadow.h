// shadow.h: the shadows of the golfers and of the course's skeletal objects (shadow.c), and of the balls
// (GoBallShadow.c).

#ifndef SHADOW_H
#define SHADOW_H

#include "camera.h"
#include "character.h"
#include "engine.h"
#include "gx.h"

struct PhysicsBall_t;

#define SHADOW_TEXTURE_SIZE 256     // the shadow texture's width and height
#define SHADOW_NUM_COLORS   256     // the palette's entries
#define SHADOW_NUM_STRIPS   0x200   // the most strips in a shadow's ground mesh, and ground strips looked for
#define SHADOW_NUM_VERTS    0x800   // the most vertices in a shadow's ground mesh

// Whose shadow a mesh object draws: a row of SH_SShadowMgr.aMeshes.
enum {
    SHADOW_MESH_GOLFERS = 0,
    SHADOW_MESH_OBJECTS = 1,        // skeletal objects, such as the flag
    SHADOW_NUM_MESHES
};

typedef struct SH_SShadowCLUTEntry {
    u8   aBytes[4];                 // 0x0  all four the shadow's intensity (Shadow_SetPaletteIntensity)
} SH_SShadowCLUTEntry;
LAYOUT_ASSERT(SH_SShadowCLUTEntry, 0x4);

typedef struct SH_SShadowCLUT {
    SH_SShadowCLUTEntry aEntries[SHADOW_NUM_COLORS];    // 0x000  the first clear
} SH_SShadowCLUT;
LAYOUT_ASSERT(SH_SShadowCLUT, 0x400);

// The shadows' state: the texture a shadow is drawn into and the render camera that draws it.
typedef struct SH_SShadowMgr {
    SH_SShadowCLUT palette;     // 0x000  the texture's palette
    void*       pImage;         // 0x400  the texture's pixels: the screen copy's buffer
    CA_SCamera* pLens;          // 0x404  } what the render camera is made from
    VM_SViewport* pRect;        // 0x408  }
    FB_SFrameBuffer* pFrameBuf; // 0x40C  }
    struct RC_SRenderCtx* pCamera;  // 0x410  the render camera
    f32         vCenter[4];     // 0x414  } the rectangle of ground the last shadow drawn covers: its
    f32         fHalfX;         // 0x424  }   center and half its size
    f32         fHalfZ;         // 0x428  }   (Shadow_DrawCharacterIntoTexture)
    u8          unk42C[0x454 - 0x42C];
    s32         nWidth;         // 0x454  } the texture's size in pixels
    s32         nHeight;        // 0x458  }
    GxTexture   tex;            // 0x45C
    ShaderObject aMeshes[SHADOW_NUM_MESHES];    // 0x48C  what draws on the ground (SHADOW_MESH_*)
    f32         fUnread1;       // 0x4DC  } 30, 0, 0, 0 and 1 from Shadow_Init; not read
    f32         fUnread2;       // 0x4E0  }
    s32         nUnread1;       // 0x4E4  }
    f32         fUnread3;       // 0x4E8  }
    s32         nUnread2;       // 0x4EC  }
    s32         nUnread3;       // 0x4F0  set to 0 by Shadow_StartFrame; not read
    u8          unk4F4[0x500 - 0x4F4];
} SH_SShadowMgr;
LAYOUT_ASSERT(SH_SShadowMgr, 0x500);

extern SH_SShadowMgr gShadow;
extern SH_SShadowMgr* gpShadow;
extern f32   gShadowMeshLift;   // how far the shadow's ground mesh is lifted (Shadow_DrawOnGround)
extern f32   gShadowFlatLift;   // how far the flat shadow is lifted (Shadow_DrawFlat)
extern s32   gShadowMostStrips; // the most strips and vertices a shadow mesh has used; only
extern s32   gShadowMostVerts;  //   Shadow_DrawOnGround, which keeps them, reads them
// The ground mesh being built, room for SHADOW_NUM_STRIPS strips and SHADOW_NUM_VERTS vertices:
extern DynRenderDrawIn* gpShadowStrips; // the strips
extern u16*  gpShadowIndices;   // the vertex indices
extern f32*  gpShadowTexCoords; // the texture coordinates, two a vertex
extern u8*   gpShadowColors;    // the colors, four bytes a vertex
extern f32*  gpShadowPositions; // the positions, three a vertex

void Shadow_SetStrength(f32 fStrength); // how dark the shadows are, 0..1
void Shadow_InitTexture(void);
void Shadow_Init(u8 bDark);
void Shadow_StartFrame(void);
void Shadow_Shutdown(void);
void Shadow_DrawCharacterIntoTexture(struct TCharacter* pChar, int nMesh, u8 bFlat);
void Shadow_DrawOnGround(struct TCharacter* pChar, int nMesh, u8 bFlat);

// GoBallShadow.c: the balls' shadows
void BS_vInit(void);
void BS_vRender(struct PhysicsBall_t* pBall, int iPlayer_p); // the shadow of player iPlayer_p's ball
void BS_vClose(void);

#endif
