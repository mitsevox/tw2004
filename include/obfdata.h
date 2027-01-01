// obfdata.h: GoShaderObjectContainer_OBFData_Gc.c, the shader objects' OBFData container: a
// model's vertex arrays, loaded from the chunks of its file.

#ifndef OBFDATA_H
#define OBFDATA_H

#include "engine.h"
#include "gx.h"

#define OBFDATA_NUM_FRAMES 5    // the most position arrays (frames) a container holds
#define OBFDATA_MAX_CHUNKS 15   // how many chunks an SD_SContainerData_OBFData_Init has room for

// What a chunk's array holds (OBFChunk.nKind).
enum {
    OBF_KIND_COLORS = 0,
    OBF_KIND_TEXCOORDS = 1,
    OBF_KIND_POSITIONS = 2,
    OBF_KIND_NORMALS = 3
};

// One chunk: an 8-byte head, then its array.
typedef struct OBFChunk {
    u8   nKind;                 // 0x0  OBF_KIND_*
    u8   nFrame;                // 0x1  which position array (OBF_KIND_POSITIONS)
    u16  nElements;             // 0x2
    u16  nElementSize;          // 0x4  in bytes
    u8   unk6[2];
    u8   aData[1];              // 0x8  nElements * nElementSize bytes
} OBFChunk;

// What a container is made from (SD_vContainer_OBFData_Init's pInitData): its chunks.
typedef struct SD_SContainerData_OBFData_Init {
    s32  nChunks;               // 0x0
    OBFChunk* apChunks[OBFDATA_MAX_CHUNKS]; // 0x4  nChunks of them
} SD_SContainerData_OBFData_Init;

// A container's arrays, each NULL when its file has none, and their lengths.
typedef struct SD_SContainerData_OBFData {
    f32* apPos[OBFDATA_NUM_FRAMES]; // 0x00  the positions (three f32s each), one array a frame
    s16* pTexCoords;            // 0x14  the texture coordinates (two s16s each)
    GXColor* pColors;           // 0x18
    f32* pNormals;              // 0x1C  (three f32s each)
    u16  aPosCounts[OBFDATA_NUM_FRAMES]; // 0x20
    u16  nTexCoords;            // 0x2A
    u16  nColors;               // 0x2C
    u16  nNormals;              // 0x2E
} SD_SContainerData_OBFData;
LAYOUT_ASSERT(SD_SContainerData_OBFData, 0x30);

void SD_vContainer_OBFData_Type_Init(void);
void SD_vContainer_OBFData_Type_Close(void);
void SD_vContainer_OBFData_Init(SD_SContainerData_OBFData* pData, void* pInitData);
void SD_vContainer_OBFData_Close(SD_SContainerData_OBFData* pData);

#endif
