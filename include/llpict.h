// llpict.h: EA's low-level pictures (LLPict_Gc.c, LLPictInt.c): a picture in memory (0x74 bytes,
// its pixels as three planes, Y then U then V), and the picture file LLPictInt.c decodes into one
// ("MADk", EA's MAD codec, stored little-endian).

#ifndef LLPICT_H
#define LLPICT_H

#include "engine.h"

typedef struct LLPict {
    GXTexObj aTex[3];           // 0x00  the Y, U and V planes as I8 textures (Pict_InitTextures)
    u8*  pPixels;               // 0x60  Y (nWidth * nHeight), then U and V (a quarter of that each)
    s32  nWidth;                // 0x64
    s32  nHeight;               // 0x68
    f32  fMaxU;                 // 0x6C  } the far corner's texture coordinates: how much of the
    f32  fMaxV;                 // 0x70  } texture the picture covers (1.0; RenderView_MakePictUV)
} LLPict;
LAYOUT_ASSERT(LLPict, 0x74);

// A MAD chunk: one coded picture. A 'MADk' picture file is one, and a movie is a series of them. The
// numbers in its header are little-endian: MAD_ReadNextChunk swaps a movie's, and PictInt_Decode a
// picture file's while it works, then swaps them back.
typedef struct MadChunk {
    u32  uType;                 // 0x00  'MADk': coded on its own; 'MADm', 'MADe': as changes to the
                                //       reference frame (MAD_DecodeFrame)
    u8   unk4[0xC - 0x4];
    u32  uRate;                 // 0x0C  the movie's frames per second, 16.16 (MAD_GetNextFrame)
    s16  nWidth;                // 0x10
    s16  nHeight;               // 0x12
    u8   unk14;
    u8   nQuality;              // 0x15  scales the decoder's quantizer (MAD_initdecode)
    u8   unk16[2];
    u8   aData[4];              // 0x18  the coded picture (any length)
} MadChunk;

// A frame the movie decoder decodes into: the same three planes as an LLPict, but in plain rows.
typedef struct MAD_Frame {
    u32  nWidth;                // 0x00
    u32  nHeight;               // 0x04
    u8*  pPixels;               // 0x08  Y (nWidth * nHeight), then U and V (a quarter of that each)
    u32  nRefs;                 // 0x0C  how many still need it; at 0 it is free (MAD_ReleaseFrame)
} MAD_Frame;
LAYOUT_ASSERT(MAD_Frame, 0x10);

#define MAD_NUM_FRAMES 6

// The MAD movie decoder (rcmp_mad_codec.c). Its frames move between two lists, whose slots are NULL
// when empty.
typedef struct MAD_Codec {
    u8   bFirstChunk;           // 0x00  set until the first chunk: the frames are not allocated yet
    f32  fUnreadFrameTime;      // 0x04  milliseconds per frame
    s32  nRate;                 // 0x08  frames per second, 16.16
    s16  nWidth;                // 0x0C
    s16  nHeight;               // 0x0E
    MAD_Frame* pReference;      // 0x10  the last 'MADk' or 'MADm' frame, which the next may be coded
                                //       against; NULL: none
    u8   nEndReads;             // 0x14  reads past the movie's end, counted to 2; always 0
                                //       (MAD_ReadNextChunk)
    s32  nUnreadChunks;         // 0x18  chunks read
    MAD_Frame* pFrames;         // 0x1C  the frames, one block
    MAD_Frame* apUsed[MAD_NUM_FRAMES];  // 0x20  the frames in use
    MAD_Frame* apFree[MAD_NUM_FRAMES];  // 0x38  the frames free to decode into
} MAD_Codec;
LAYOUT_ASSERT(MAD_Codec, 0x50);

// rcmp_mad_codec.c
void MAD_SetReadCallback(MadChunk* (*pfnRead)(void* pArg), void* pArg);     // what gives the next chunk
int  MAD_InitCodec(MAD_Codec* pCodec);              // gets it ready for a new movie; always 1
void MAD_ShutdownCodec(MAD_Codec* pCodec);          // frees its frames
MAD_Frame* MAD_GetNextFrame(MAD_Codec* pCodec, MadChunk* pChunk);   // or NULL; pChunk is always NULL
void MAD_ReleaseFrame(MAD_Codec* pCodec, MAD_Frame* pFrame);        // gives a frame back
u8   MAD_IsAtEnd(MAD_Codec* pCodec);                // always 0
// maddec.c: start a picture (motion 0: a key frame, 1: coded against the reference), then decode
// one macroblock into dest_y / dest_cb / dest_cr (src_*: the reference, not read for a key frame)
void MAD_initdecode(u8* src, int motion, int quality);
void MAD_decodemacroblock(u8* src_y, u8* src_cb, u8* src_cr, u8* dest_y, u8* dest_cb, u8* dest_cr,
                          int width);
u32  MAD_ReadLittleEndian(u8* pData, int nBytes);
s32  MAD_FixedMul(s32 a, s32 b);

// One coefficient code of the MAD codec (maddec.c's madinit builds its lookup tables from these).
typedef struct MadCode {
    s32  nLen;                  // 0x00  the code's length in bits
    s32  nValue;                // 0x04  the level in bits 0-9 (signed), the run in bits 10-15
    s32  unk8;                  // 0x08
    s32  nCode;                 // 0x0C  the code's bits, from the top of 16
} MadCode;
LAYOUT_ASSERT(MadCode, 0x10);

extern const MadCode gMadCoefCodes[95];       // the codes of the first table (entry 0 is not used)
extern const MadCode gMadCoefCodesLong[128];  // the codes of the second table

// The MAD block decoder's state its three files share: maddec.c's bit reader, code tables and
// quantizer, which madvlcdecode (maddeca.c) reads, and madidct.c's coefficient block, which
// madvlcdecode fills and maddec.c's dcblock reads.
extern u8* maddataptr;         // maddec.c: the next coded byte
extern u32 madshiftreg;        // maddec.c: the bit buffer, next bit at the top
extern s32 madbitcount;        // maddec.c: bits left in madshiftreg
extern u32 madvlctbl1[512];    // maddec.c: the coefficient codes by their first 9 bits,
extern u32 madvlctbl2[256];    // then after nine zero bits
extern u32 madvlctbl3[256];    // and after six

// An entry of the code tables (madinit): the code's length in the low byte (madvlctbl2 and
// madvlctbl3: without the zero bits before it), the run of zero coefficients before this one in bits
// 16-21, and the signed level (madvlctbl4: the delta) in the top 10 bits.
#define MAD_ENTRY_LENGTH(uEntry) ((uEntry) & 0xFF)
#define MAD_ENTRY_RUN(uEntry)    (((uEntry) >> 16) & 0x3F)
#define MAD_ENTRY_LEVEL(uEntry)  ((s32)(uEntry) >> 22)

// The longest whole code in madvlctbl1. An entry with a higher length is one of the four prefixes
// below; the two bits tell them apart.
#define MAD_TABLE1_MAX_LENGTH 9
#define MAD_PREFIX_SECOND     0x10      // the second of its pair: madvlctbl3, or the end of the block
#define MAD_PREFIX_NO_TABLE   0x20      // no code table follows: an escape or the end of the block

#define MAD_PREFIX_TABLE2       0x0F    // nine zero bits: the code continues in madvlctbl2
#define MAD_PREFIX_TABLE3       0x1F    // six zero bits: the code continues in madvlctbl3
#define MAD_PREFIX_ESCAPE       0x2F    // a 10-bit level and a 6-bit run follow, uncoded
#define MAD_PREFIX_END_OF_BLOCK 0x3F

extern s32 madquant[64];       // maddec.c: the quantizer for this picture
extern s32 idctinput[64];      // madidct.c: a block's coefficients, dequantized, by columns

// What a movie's picture is decoded with (LLPict_Gc.c).
typedef struct PictStream {
    MAD_Codec* pCodec;          // 0x00  Pict_OpenMovie allocates it
    MAD_Frame* pFrame;          // 0x04  the frame decoded last, held until the next; NULL: none
} PictStream;
LAYOUT_ASSERT(PictStream, 0x8);

// LLPict_Gc.c
void Pict_InitModule(void);
void Pict_CloseModule(void);
LLPict* Pict_CreateFromMemory(u8* pData, u32 uSize);    // a picture from a 'MADk' file, or NULL
void Pict_Destroy(LLPict* pPict);           // frees the picture and its pixels (NULL: nothing)
void Pict_AfterDestroy_Empty(void);
// The planes of a picture and of a decoded frame.
u8*  Pict_GetPlaneV(LLPict* pPict);
u8*  Pict_GetPlaneU(LLPict* pPict);
u8*  Pict_GetPlaneY(LLPict* pPict);
u8*  Pict_GetFramePlaneV(MAD_Frame* pFrame);
u8*  Pict_GetFramePlaneU(MAD_Frame* pFrame);
u8*  Pict_GetFramePlaneY(MAD_Frame* pFrame);
// A movie's picture and decoder: pfnRead(pArg) hands the decoder its next chunk, or NULL.
void Pict_OpenMovie(LLPict* pPict, PictStream* pStream, MadChunk* (*pfnRead)(void* pArg),
                    void* pArg);
void Pict_CloseMovie(LLPict* pPict, PictStream* pStream);
void Pict_StartMovie_Empty(LLPict* pPict, PictStream* pStream);
void Pict_SizeToMovie(LLPict* pPict, PictStream* pStream);
u8   Pict_IsMovieAtEnd(LLPict* pPict, PictStream* pStream);     // always 0
u8   Pict_DecodeNextMovieFrame(LLPict* pPict, PictStream* pStream);     // 0: no frame
void Pict_FirstMovieFrame_Empty(LLPict* pPict, PictStream* pStream, int nUnused);
void Pict_CopyMovieFrame(LLPict* pPict, PictStream* pStream);

// LLPictInt.c
void    PictInt_InitModule(void);           // nothing to do
void    PictInt_CloseModule(void);          // nothing to do
LLPict* PictInt_Decode(MadChunk* pFile);

// maddeca.c: decodes a block's coefficients into idctinput; the count up to the last one coded
#define MAD_DC_ONLY 1       // madvlcdecode's result for a block with only its DC coefficient
int madvlcdecode(void);

// madidct.c: the inverse DCT of idctinput into an 8x8 block, rows stride values apart
void idctcompute(s32* dest, int stride);

#endif
