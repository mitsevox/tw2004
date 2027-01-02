// lldyntex.h: LLDynTex.c's texture groups whose textures the game adds, drops and rewrites while it
// runs (the golfers' skin and clothes textures), and the loader that streams their pixels in from a
// character's texture file.

#ifndef LLDYNTEX_H
#define LLDYNTEX_H

#include "game_types.h"
#include "platform.h"
#include "engine.h"

struct DynTexGroupT;

// A load request's callback, given the request's pCharacter.
typedef void (*LLDynTex_fnLoadCallbackT)(void* pArg);

// Where a character's textures come from and go to (0x14 bytes): TCharacter's fields from pBank to
// pDynTex.
typedef struct DynTexLoadInfoT {
    TX_STextureGroup* pBank;    // 0x00  the character's own bank: every texture's description, its
                                //       pixels left in the texture file
    s32   hFile;                // 0x04  the texture file, below 0: none
    s32   nTexFileBase;         // 0x08  where the textures' pixels start in it
    s32   nUnreadPaletteBase;   // 0x0C  0 without palettes; not read
    struct DynTexGroupT* pDynTex;   // 0x10  the group they are loaded into
} DynTexLoadInfoT;
LAYOUT_ASSERT(DynTexLoadInfoT, 0x14);

// A request to load a character's textures (0x14 bytes, DYNTEX_NUM_LOAD_REQUESTS in DynTexState):
// char.c's Character_AddTextureLoadRequest fills one in.
typedef struct DynTexLoadRequestT {
    DynTexLoadInfoT* pLoadInfo; // 0x00  the character's (at its pBank)
    LLDynTex_fnLoadCallbackT pfnBegin;  // 0x04  run as the request starts
    void* pCharacter;           // 0x08  the TCharacter
    LLDynTex_fnLoadCallbackT pfnEnd;    // 0x0C  run when its textures are in (or it has no texture file)
    u8    bUsed;                // 0x10  queued or running
    u8    unk11[3];
} DynTexLoadRequestT;
LAYOUT_ASSERT(DynTexLoadRequestT, 0x14);
#define DYNTEX_NUM_LOAD_REQUESTS 10

// A texture on the loader's list (0x10 bytes).
typedef struct DynTexLoadTextureT {
    TX_STextureGroupTexture* pTexture; // 0x0  its description in the load info's bank
    f32   (*pRecolor)[3];       // 0x4  the color matrix to put its colors through, NULL: none
    s32   nRecolorMode;         // 0x8  how (DynTexRecolorMode)
    s32   nDynTexture;          // 0xC  its index in the group it was added to, -1 before
} DynTexLoadTextureT;
LAYOUT_ASSERT(DynTexLoadTextureT, 0x10);
#define DYNTEX_MAX_LOAD_TEXTURES 150

// How a color matrix is applied (DynTex_RecolorRGB).
typedef enum DynTexRecolorMode {
    DYNTEX_RECOLOR_SCREEN = 0,  // the channels' parts are combined like light: one minus the product
                                // of what each leaves
    DYNTEX_RECOLOR_ADD = 1      // the channels' parts are added
} DynTexRecolorMode;

// What the loader is doing (DynTexState.nLoadState).
typedef enum DynTexLoadStateE {
    DYNTEX_LOAD_IDLE = 0,       // nothing: the next request in the queue can start
    DYNTEX_LOAD_RUNNING = 1,    // streaming the textures on the list
    DYNTEX_LOAD_CANCELLED = 3   // given up, waiting for the read in progress to end
} DynTexLoadStateE;

// The loader's state (0xA9C bytes, made by DynTex_InitModule).
typedef struct DynTexState {
    u8*   pReadBuffer;          // 0x000
    u8*   pDest;                // 0x004  where the next piece read is copied to
    DynTexLoadInfoT* pLoadInfo; // 0x008  the character whose file is read (DynTex_SetTexLoadInfo)
    DynTexLoadTextureT aLoadTextures[DYNTEX_MAX_LOAD_TEXTURES];     // 0x00C  the list
    s32   nLoadTextures;        // 0x96C  how many it holds
    s32   nNextTexture;         // 0x970  the next one to load; the one before it is being read
    u8    bReadDone;            // 0x974  no read is in progress
    u8    bTextureDone;         // 0x975  all of the texture being read has arrived
    u8    unk976[2];
    s32   nBytesRead;           // 0x978  how much of it has arrived
    s32   nUnread;              // 0x97C  the last read's length; nothing reads it
    s32   nLoadState;           // 0x980  DynTexLoadStateE
    s32   nBytesToRead;         // 0x984  how much to read for it: whole DVD sectors
    s32   nTextureBytes;        // 0x988  the bytes of its pixels and palette
    u32   nFileOffset;          // 0x98C  where the sector it starts in is in the file
    u8    unk990[4];
    DynTexLoadRequestT aLoadRequests[DYNTEX_NUM_LOAD_REQUESTS];     // 0x994
    DynTexLoadRequestT* apQueue[DYNTEX_NUM_LOAD_REQUESTS];  // 0xA5C  the requests waiting, in order
    s32   nQueued;              // 0xA84  how many wait
    DynTexLoadRequestT* pCurRequest;    // 0xA88  the one started last
    s32   nBytesCopied;         // 0xA8C  how much of the texture is copied to the group
    s32   nCopyBytes;           // 0xA90  how much of it the last read brings
    s32   nCopyOffset;          // 0xA94  and where that starts in pReadBuffer
    s32   nReadBufferSize;      // 0xA98
} DynTexState;
LAYOUT_ASSERT(DynTexState, 0xA9C);

extern DynTexState* gpDynTexState;

// A texture of a group (0x20 bytes): its name and the room its levels and palette take in the
// group's buffer, one after the other in that order.
typedef struct DynTextureT {
    u64   uId;                  // 0x00  its name, a SKA_PackName code; 0: dropped (DynTex_Remove)
    s32   nMips;                // 0x08  how many levels it has
    u32   aMipBytes[TX_TEXTURE_MAX_MIPS];  // 0x0C  each level's bytes
    u32   nPaletteBytes;        // 0x1C  0: no palette
} DynTextureT;
LAYOUT_ASSERT(DynTextureT, 0x20);

// A dynamic texture group. Its tables follow it in the same block, nMaxTextures rows of each:
// DynTextureT, then the texture bank's TX_STextureGroupTexture, TX_STextureGroupCLUT,
// TX_STextureGroupTextureExtra and TX_STextureGroupCLUTExtra.
typedef struct DynTexGroupT {
    DynTextureT* pDynTextures;  // 0x00
    TX_STextureGroup* pTextureGroup; // 0x04  textureGroup below; its pixel and palette offsets are into
                                //       pBuffer
    s32   nTextures;            // 0x08  how many textures it holds
    s32   nMaxTextures;         // 0x0C
    s32   nBufferSize;          // 0x10
    s32   nBufferUsed;          // 0x14
    u8*   pBuffer;              // 0x18  the textures' pixels and palettes
    s16   nTextureGroupSlot;    // 0x1C  its slot in the texture group manager (LLTexGrp.c)
    u8    unk1E[2];
    TX_STextureGroup textureGroup; // 0x20
} DynTexGroupT;
LAYOUT_ASSERT(DynTexGroupT, 0x50);

// The read buffer: the most one read brings in, 48 disc sectors in the front end and 12 in a round.
#define DYNTEX_FE_READ_BUFFER_SIZE 0x18000
#define DYNTEX_IG_READ_BUFFER_SIZE 0x6000

void DynTex_InitModule(int nReadBufferSize);
void DynTex_CloseModule(void);

// Makes an empty group with room for iMaxTextures textures and iTextureBufferSize bytes of pixels and
// palettes. iVramBase, iVramSize and nUnread go into its TX_STextureGroup.
DynTexGroupT* DynTex_Create(int iMaxTextures, int iTextureBufferSize, int iVramBase, int iVramSize,
                            int nUnread);
void DynTex_Free(DynTexGroupT* pDynTex);
void DynTex_Copy(DynTexGroupT* pDynSrcTex, DynTexGroupT* pDynDestTex);  // pDynDestTex becomes a copy
TX_STextureGroup* DynTex_GetTextureGroup(DynTexGroupT* pDynTex);
s32  DynTex_GetNumTextures(DynTexGroupT* pDynTex);
u64  DynTex_GetTexIDByIndex(DynTexGroupT* pDynTex, int iTexture);   // a texture's name (0: out of range)
void DynTex_Remove(DynTexGroupT* pDynTex, u64 TexID);   // drop the textures with this name
void DynTex_Compact(DynTexGroupT* pDynTex);             // close the gaps the dropped ones leave
void DynTex_Reset(DynTexGroupT* pDynTex);               // drop every texture
void DynTex_UpdateTexturePixels(DynTexGroupT* pDynTex, int iTexture, u8* pPixels,
                                f32 (*pRecolor)[3], s32 nRecolorMode);
void DynTex_UpdateTexturePalette(DynTexGroupT* pDynTex, int iTexture, s16* pPalette,
                                 f32 (*pRecolor)[3], s32 nRecolorMode);
s32  DynTex_InitGXTextures(DynTexGroupT* pDynTex);      // once its textures are in
void DynTex_OnMaterialsSetUp(DynTexGroupT* pDynTex);    // once the skins' materials use it: empty

DynTexLoadRequestT* DynTex_GetFreeLoadRequest(void);    // NULL: none free
void DynTex_AddLoadRequestToQueue(DynTexLoadRequestT* pRequest);
void DynTex_RemoveAllLoadRequests(void);                // also cancels the load in progress
void DynTex_SetTexLoadInfo(DynTexLoadInfoT* pTexLoadInfo);
void DynTex_AddTextureToAsyncLoadList(u64 TexID, f32 (*pRecolor)[3], s32 nRecolorMode);
void DynTex_ResetAsyncLoader();                         // empties the list; char.c passes the group,
                                                        // which it does not use
void DynTex_BeginAsyncLoading(DynTexGroupT* pDynTex);
void DynTex_WaitEndOfTextureLoad(void);                 // runs the loader until it is done
u8   DynTex_ProgressAsyncLoading(void);                 // one step of the loader; 0: a request ended, or
                                                        // none is queued

#endif
