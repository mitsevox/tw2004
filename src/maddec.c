// maddec.c: the block decoder of EA's MAD pictures and movies: reads a coded picture's bits and decodes it
// 16x16 pixels at a time, each block either on its own or from the last reference frame. maddeca.c decodes
// the coefficients of a block for it, madidct.c turns them into pixels.

#include "llpict.h"

#define MAD_NUM_COEF_CODES      95
#define MAD_NUM_LONG_COEF_CODES 128

// A macroblock's pattern: a bit for each 8x8 block that is copied from the reference frame.
#define MAD_PATTERN_Y_TOP_LEFT      0x01
#define MAD_PATTERN_Y_TOP_RIGHT     0x02
#define MAD_PATTERN_Y_BOTTOM_LEFT   0x04
#define MAD_PATTERN_Y_BOTTOM_RIGHT  0x08
#define MAD_PATTERN_U               0x10
#define MAD_PATTERN_V               0x20
#define MAD_PATTERN_ALL             0x3FF

const u16* maddataptr;          // the next 16 coded bits, little-endian
u32 madshiftreg;                // the bit buffer, next bit at the top
s32 madbitcount;                // bits left in madshiftreg
s32 gMadMotion;                 // 0: the picture is coded on its own, 1: against a reference frame
s32 gbMadTablesBuilt;           // set once madinit has run

// The shorter codes for a coefficient (a run and a level): those of up to 9 bits go into madvlctbl1, the
// others, which start with six zero bits, into madvlctbl3. Entry 0, the end of a block, is not used.
const MadCode gMadCoefCodes[MAD_NUM_COEF_CODES] = {
    {2, 0xFE00, 0, 0x8000}, {3, 0x1, 0, 0xC000}, {3, 0x3FF, 0, 0xE000}, {4, 0x401, 0, 0x6000},
    {4, 0x7FF, 0, 0x7000}, {5, 0x2, 0, 0x4000}, {5, 0x3FE, 0, 0x4800}, {5, 0x801, 0, 0x5000},
    {5, 0xBFF, 0, 0x5800}, {6, 0x3, 0, 0x2800}, {6, 0x3FD, 0, 0x2C00}, {6, 0xC01, 0, 0x3800},
    {6, 0xFFF, 0, 0x3C00}, {6, 0x1001, 0, 0x3000}, {6, 0x13FF, 0, 0x3400}, {7, 0x402, 0, 0x1800},
    {7, 0x7FE, 0, 0x1A00}, {7, 0x1401, 0, 0x1C00}, {7, 0x17FF, 0, 0x1E00}, {7, 0x1801, 0, 0x1400},
    {7, 0x1BFF, 0, 0x1600}, {7, 0x1C01, 0, 0x1000}, {7, 0x1FFF, 0, 0x1200}, {8, 0x4, 0, 0xC00},
    {8, 0x3FC, 0, 0xD00}, {8, 0x802, 0, 0x800}, {8, 0xBFE, 0, 0x900}, {8, 0x2001, 0, 0xE00},
    {8, 0x23FF, 0, 0xF00}, {8, 0x2401, 0, 0xA00}, {8, 0x27FF, 0, 0xB00}, {9, 0x5, 0, 0x2600},
    {9, 0x3FB, 0, 0x2680}, {9, 0x6, 0, 0x2100}, {9, 0x3FA, 0, 0x2180}, {9, 0x403, 0, 0x2500},
    {9, 0x7FD, 0, 0x2580}, {9, 0xC02, 0, 0x2400}, {9, 0xFFE, 0, 0x2480}, {9, 0x2801, 0, 0x2700},
    {9, 0x2BFF, 0, 0x2780}, {9, 0x2C01, 0, 0x2300}, {9, 0x2FFF, 0, 0x2380}, {9, 0x3001, 0, 0x2200},
    {9, 0x33FF, 0, 0x2280}, {9, 0x3401, 0, 0x2000}, {9, 0x37FF, 0, 0x2080}, {11, 0x7, 0, 0x280},
    {11, 0x3F9, 0, 0x2A0}, {11, 0x404, 0, 0x300}, {11, 0x7FC, 0, 0x320}, {11, 0x803, 0, 0x2C0},
    {11, 0xBFD, 0, 0x2E0}, {11, 0x1002, 0, 0x3C0}, {11, 0x13FE, 0, 0x3E0}, {11, 0x1402, 0, 0x240},
    {11, 0x17FE, 0, 0x260}, {11, 0x3801, 0, 0x380}, {11, 0x3BFF, 0, 0x3A0}, {11, 0x3C01, 0, 0x340},
    {11, 0x3FFF, 0, 0x360}, {11, 0x4001, 0, 0x200}, {11, 0x43FF, 0, 0x220}, {13, 0x8, 0, 0x1D0},
    {13, 0x3F8, 0, 0x1D8}, {13, 0x9, 0, 0x180}, {13, 0x3F7, 0, 0x188}, {13, 0xA, 0, 0x130},
    {13, 0x3F6, 0, 0x138}, {13, 0xB, 0, 0x100}, {13, 0x3F5, 0, 0x108}, {13, 0x405, 0, 0x1B0},
    {13, 0x7FB, 0, 0x1B8}, {13, 0x804, 0, 0x140}, {13, 0xBFC, 0, 0x148}, {13, 0xC03, 0, 0x1C0},
    {13, 0xFFD, 0, 0x1C8}, {13, 0x1003, 0, 0x120}, {13, 0x13FD, 0, 0x128}, {13, 0x1802, 0, 0x1E0},
    {13, 0x1BFE, 0, 0x1E8}, {13, 0x1C02, 0, 0x150}, {13, 0x1FFE, 0, 0x158}, {13, 0x2002, 0, 0x110},
    {13, 0x23FE, 0, 0x118}, {13, 0x4401, 0, 0x1F0}, {13, 0x47FF, 0, 0x1F8}, {13, 0x4801, 0, 0x1A0},
    {13, 0x4BFF, 0, 0x1A8}, {13, 0x4C01, 0, 0x190}, {13, 0x4FFF, 0, 0x198}, {13, 0x5001, 0, 0x170},
    {13, 0x53FF, 0, 0x178}, {13, 0x5401, 0, 0x160}, {13, 0x57FF, 0, 0x168},
};
// The longer codes, without the eight zero bits they all start with: those whose next bit is 0 too go into
// madvlctbl2, the others into madvlctbl3.
const MadCode gMadCoefCodesLong[MAD_NUM_LONG_COEF_CODES] = {
    {6, 0xC, 0, 0xD000}, {6, 0x3F4, 0, 0xD400}, {6, 0xD, 0, 0xC800}, {6, 0x3F3, 0, 0xCC00},
    {6, 0xE, 0, 0xC000}, {6, 0x3F2, 0, 0xC400}, {6, 0xF, 0, 0xB800}, {6, 0x3F1, 0, 0xBC00},
    {6, 0x406, 0, 0xB000}, {6, 0x7FA, 0, 0xB400}, {6, 0x407, 0, 0xA800}, {6, 0x7F9, 0, 0xAC00},
    {6, 0x805, 0, 0xA000}, {6, 0xBFB, 0, 0xA400}, {6, 0xC04, 0, 0x9800}, {6, 0xFFC, 0, 0x9C00},
    {6, 0x1403, 0, 0x9000}, {6, 0x17FD, 0, 0x9400}, {6, 0x2402, 0, 0x8800}, {6, 0x27FE, 0, 0x8C00},
    {6, 0x2802, 0, 0x8000}, {6, 0x2BFE, 0, 0x8400}, {6, 0x5801, 0, 0xF800}, {6, 0x5BFF, 0, 0xFC00},
    {6, 0x5C01, 0, 0xF000}, {6, 0x5FFF, 0, 0xF400}, {6, 0x6001, 0, 0xE800}, {6, 0x63FF, 0, 0xEC00},
    {6, 0x6401, 0, 0xE000}, {6, 0x67FF, 0, 0xE400}, {6, 0x6801, 0, 0xD800}, {6, 0x6BFF, 0, 0xDC00},
    {7, 0x10, 0, 0x7C00}, {7, 0x3F0, 0, 0x7E00}, {7, 0x11, 0, 0x7800}, {7, 0x3EF, 0, 0x7A00},
    {7, 0x12, 0, 0x7400}, {7, 0x3EE, 0, 0x7600}, {7, 0x13, 0, 0x7000}, {7, 0x3ED, 0, 0x7200},
    {7, 0x14, 0, 0x6C00}, {7, 0x3EC, 0, 0x6E00}, {7, 0x15, 0, 0x6800}, {7, 0x3EB, 0, 0x6A00},
    {7, 0x16, 0, 0x6400}, {7, 0x3EA, 0, 0x6600}, {7, 0x17, 0, 0x6000}, {7, 0x3E9, 0, 0x6200},
    {7, 0x18, 0, 0x5C00}, {7, 0x3E8, 0, 0x5E00}, {7, 0x19, 0, 0x5800}, {7, 0x3E7, 0, 0x5A00},
    {7, 0x1A, 0, 0x5400}, {7, 0x3E6, 0, 0x5600}, {7, 0x1B, 0, 0x5000}, {7, 0x3E5, 0, 0x5200},
    {7, 0x1C, 0, 0x4C00}, {7, 0x3E4, 0, 0x4E00}, {7, 0x1D, 0, 0x4800}, {7, 0x3E3, 0, 0x4A00},
    {7, 0x1E, 0, 0x4400}, {7, 0x3E2, 0, 0x4600}, {7, 0x1F, 0, 0x4000}, {7, 0x3E1, 0, 0x4200},
    {8, 0x20, 0, 0x3000}, {8, 0x3E0, 0, 0x3100}, {8, 0x21, 0, 0x2E00}, {8, 0x3DF, 0, 0x2F00},
    {8, 0x22, 0, 0x2C00}, {8, 0x3DE, 0, 0x2D00}, {8, 0x23, 0, 0x2A00}, {8, 0x3DD, 0, 0x2B00},
    {8, 0x24, 0, 0x2800}, {8, 0x3DC, 0, 0x2900}, {8, 0x25, 0, 0x2600}, {8, 0x3DB, 0, 0x2700},
    {8, 0x26, 0, 0x2400}, {8, 0x3DA, 0, 0x2500}, {8, 0x27, 0, 0x2200}, {8, 0x3D9, 0, 0x2300},
    {8, 0x28, 0, 0x2000}, {8, 0x3D8, 0, 0x2100}, {8, 0x408, 0, 0x3E00}, {8, 0x7F8, 0, 0x3F00},
    {8, 0x409, 0, 0x3C00}, {8, 0x7F7, 0, 0x3D00}, {8, 0x40A, 0, 0x3A00}, {8, 0x7F6, 0, 0x3B00},
    {8, 0x40B, 0, 0x3800}, {8, 0x7F5, 0, 0x3900}, {8, 0x40C, 0, 0x3600}, {8, 0x7F4, 0, 0x3700},
    {8, 0x40D, 0, 0x3400}, {8, 0x7F3, 0, 0x3500}, {8, 0x40E, 0, 0x3200}, {8, 0x7F2, 0, 0x3300},
    {9, 0x40F, 0, 0x1300}, {9, 0x7F1, 0, 0x1380}, {9, 0x410, 0, 0x1200}, {9, 0x7F0, 0, 0x1280},
    {9, 0x411, 0, 0x1100}, {9, 0x7EF, 0, 0x1180}, {9, 0x412, 0, 0x1000}, {9, 0x7EE, 0, 0x1080},
    {9, 0x1803, 0, 0x1400}, {9, 0x1BFD, 0, 0x1480}, {9, 0x2C02, 0, 0x1A00}, {9, 0x2FFE, 0, 0x1A80},
    {9, 0x3002, 0, 0x1900}, {9, 0x33FE, 0, 0x1980}, {9, 0x3402, 0, 0x1800}, {9, 0x37FE, 0, 0x1880},
    {9, 0x3802, 0, 0x1700}, {9, 0x3BFE, 0, 0x1780}, {9, 0x3C02, 0, 0x1600}, {9, 0x3FFE, 0, 0x1680},
    {9, 0x4002, 0, 0x1500}, {9, 0x43FE, 0, 0x1580}, {9, 0x6C01, 0, 0x1F00}, {9, 0x6FFF, 0, 0x1F80},
    {9, 0x7001, 0, 0x1E00}, {9, 0x73FF, 0, 0x1E80}, {9, 0x7401, 0, 0x1D00}, {9, 0x77FF, 0, 0x1D80},
    {9, 0x7801, 0, 0x1C00}, {9, 0x7BFF, 0, 0x1C80}, {9, 0x7C01, 0, 0x1B00}, {9, 0x7FFF, 0, 0x1B80},
};

// How coarsely each coefficient is stored: MPEG-1's default intra quantizer matrix.
const s32 gMadIntraQuant[64] = {
    8,  16, 19, 22, 26, 27, 29, 34,
    16, 16, 22, 24, 27, 29, 34, 37,
    19, 22, 26, 27, 29, 34, 34, 38,
    22, 22, 26, 27, 29, 34, 37, 40,
    22, 26, 27, 29, 32, 35, 40, 48,
    26, 27, 29, 32, 35, 40, 48, 58,
    26, 27, 29, 34, 38, 46, 56, 69,
    27, 29, 35, 38, 46, 56, 69, 83,
};

// What each coefficient is multiplied by for madidct.c's short form of the inverse DCT (0x2000 is 1.0);
// MAD_initdecode makes it part of the quantizer.
s32 idctprescale[64] = {
    0x2000, 0x1712, 0x187E, 0x1B37, 0x2000, 0x28BA, 0x3B21, 0x73FC,
    0x1712, 0x10A2, 0x11A8, 0x139F, 0x1712, 0x1D5D, 0x2AA1, 0x539F,
    0x187E, 0x11A8, 0x12BF, 0x14D4, 0x187E, 0x1F2C, 0x2D41, 0x58C5,
    0x1B37, 0x139F, 0x14D4, 0x1725, 0x1B37, 0x22A3, 0x3249, 0x62A3,
    0x2000, 0x1712, 0x187E, 0x1B37, 0x2000, 0x28BA, 0x3B21, 0x73FC,
    0x28BA, 0x1D5D, 0x1F2C, 0x22A3, 0x28BA, 0x33D6, 0x4B42, 0x939F,
    0x3B21, 0x2AA1, 0x2D41, 0x3249, 0x3B21, 0x4B42, 0x6D41, 0xD650,
    0x73FC, 0x539F, 0x58C5, 0x62A3, 0x73FC, 0x939F, 0xD650, 0x1A463,
};

s32 madvlctbl1[512];            // the coefficient codes, by their first 9 bits;
s32 madvlctbl2[256];            // longer ones by the 8 bits after nine zero bits,
s32 madvlctbl3[256];            // or after six
volatile s32 madvlctbl4[64];    // the delta codes (getdelta), by their first 6 bits
s32 madquant[64];               // the quantizer for this picture
s32 gMadLumaBlock[256];         // a macroblock's 16x16 Y block, 16.16 values
s32 gMadChromaBlocks[2][64];    // a macroblock's U and V blocks, 16.16 values
u8 gMadClamp[512];              // the pixel (0..255) for a value centered on 0, by its low 9 bits

static void madinit(void);

// The table entry of a code of nLen bits: nValue has the level in its low 10 bits and the run in the next 6.
static inline u32 MAD_MakeEntry(int nLen, int nValue) {
    return nLen | (((u32)(nValue & 0x3FF) << 22) | ((nValue & 0xFC00) << 6));
}

// Builds the decoder's tables: the pixel clamp, the coefficient codes and the delta codes.
static void madinit(void) {
    s32 nCode;
    s32 nValue;
    s32 nLongValue;
    u32 uEntry;
    int nIndex;
    int nCount;
    int nLen;
    int nBits;                  // the code's length after the zero bits its table follows
    int i;
    int j;
    int nPixel;

    // the entry for 255 is not filled
    for (i = -256; i < 255; i++) {
        nPixel = i;
        if (nPixel < -128) {
            nPixel = -128;
        } else if (nPixel > 127) {
            nPixel = 127;
        }
        gMadClamp[i & 0x1FF] = nPixel + 128;
    }

    // the prefixes: nine zero bits, six, the escape (000001) and the end of the block (10)
    madvlctbl1[0] = MAD_PREFIX_TABLE2;
    for (i = 1; i < 8; i++) {
        madvlctbl1[i] = MAD_PREFIX_TABLE3;
    }
    for (i = 8; i < 16; i++) {
        madvlctbl1[i] = MAD_PREFIX_ESCAPE;
    }
    for (i = 0; i < 128; i++) {
        madvlctbl1[256 + i] = MAD_PREFIX_END_OF_BLOCK;
    }

    for (i = 1; i < MAD_NUM_COEF_CODES; i++) {
        nCode = gMadCoefCodes[i].nCode;
        nLen = gMadCoefCodes[i].nLen;
        nValue = gMadCoefCodes[i].nValue;
        if (nCode & 0xFC00) {
            // up to 9 bits long: every 9-bit index that starts with the code
            nIndex = nCode >> 7;
            nCount = 1 << (MAD_TABLE1_MAX_LENGTH - nLen);
            uEntry = MAD_MakeEntry(nLen, nValue);
            for (j = 0; j < nCount; j++) {
                madvlctbl1[nIndex + j] = uEntry;
            }
        } else {
            // six zero bits, then the part madvlctbl3 is indexed by
            nIndex = nCode >> 2;
            nBits = nLen - 6;
            nCount = 1 << (8 - nBits);
            uEntry = MAD_MakeEntry(nBits, nValue);
            for (j = 0; j < nCount; j++) {
                madvlctbl3[nIndex + j] = uEntry;
            }
        }
    }

    for (i = 0; i < MAD_NUM_LONG_COEF_CODES; i++) {
        nCode = gMadCoefCodesLong[i].nCode;
        nLen = gMadCoefCodesLong[i].nLen;
        nLongValue = gMadCoefCodesLong[i].nValue;
        if (!(nCode & 0x8000)) {
            // nine zero bits in all, one of them in nLen
            nBits = nLen - 1;
            nIndex = nCode >> 7;
            nCount = 1 << (8 - nBits);
            uEntry = MAD_MakeEntry(nBits, nLongValue);
            for (j = 0; j < nCount; j++) {
                madvlctbl2[nIndex + j] = uEntry;
            }
        } else {
            // after six zero bits, two more are part of the index
            nBits = nLen + 2;
            nIndex = nCode >> 10;
            nCount = 1 << (8 - nBits);
            uEntry = MAD_MakeEntry(nBits, nLongValue);
            for (j = 0; j < nCount; j++) {
                madvlctbl3[nIndex + j] = uEntry;
            }
        }
    }

    // the delta codes: a 0 bit is 0; a 1 bit and five more are 1..16 or -16..-1
    for (i = 0; i < 32; i++) {
        madvlctbl4[i] = 1;
    }
    for (i = 0; i < 16; i++) {
        madvlctbl4[32 + i] = ((u32)(i + 1) << 22) | 6;
        madvlctbl4[48 + i] = ((u32)(i - 16) << 22) | 6;
    }
    gbMadTablesBuilt = 1;
}

// Drops the bit buffer's first `bits` bits; with under 16 left, adds the next 16 of the coded data.
static void discardbits(int bits) {
    madshiftreg <<= bits;
    madbitcount -= bits;
    if (madbitcount < 16) {
        madshiftreg |= MAD_ReadLittleEndian(maddataptr, 2) << (16 - madbitcount);
        madbitcount += 16;
        maddataptr++;
    }
}

// Reads a small signed number, -16 to 16: how far a macroblock has moved in the reference frame, or how much
// a copied block's brightness or color changes.
static s32 getdelta(void) {
    s32 nEntry = madvlctbl4[madshiftreg >> 26];
    discardbits(MAD_ENTRY_LENGTH(nEntry));
    return MAD_ENTRY_LEVEL(nEntry);
}

// Fills an 8x8 block (rows stride values apart) with its one coefficient, the DC one: what the inverse DCT
// would give, without running it.
static void dcblock(s32* dest, int stride) {
    int i;

    for (i = 0; i < 8; i++) {
        dest[0] = idctinput[0];
        dest[1] = idctinput[0];
        dest[2] = idctinput[0];
        dest[3] = idctinput[0];
        dest[4] = idctinput[0];
        dest[5] = idctinput[0];
        dest[6] = idctinput[0];
        dest[7] = idctinput[0];
        dest += stride;
    }
}

// Copies 8x8 pixels of the reference frame's Y plane (rows stride bytes apart) into a quarter of the 16x16 Y
// block as 16.16 values, with correction added to each: the change in level, and the -128 that centers a
// pixel on 0.
static void getluma(const u8* src, int stride, s32* dest, int correction) {
    int i;

    for (i = 0; i < 8; i++) {
        dest[0] = (src[0] + correction) << 16;
        dest[1] = (src[1] + correction) << 16;
        dest[2] = (src[2] + correction) << 16;
        dest[3] = (src[3] + correction) << 16;
        dest[4] = (src[4] + correction) << 16;
        dest[5] = (src[5] + correction) << 16;
        dest[6] = (src[6] + correction) << 16;
        dest[7] = (src[7] + correction) << 16;
        src += stride;
        dest += 16;
    }
}

// The same for a U or V block, which is 8 values wide.
static void getchroma(const u8* src, int stride, s32* dest, int correction) {
    int i;

    for (i = 0; i < 8; i++) {
        dest[0] = (src[0] + correction) << 16;
        dest[1] = (src[1] + correction) << 16;
        dest[2] = (src[2] + correction) << 16;
        dest[3] = (src[3] + correction) << 16;
        dest[4] = (src[4] + correction) << 16;
        dest[5] = (src[5] + correction) << 16;
        dest[6] = (src[6] + correction) << 16;
        dest[7] = (src[7] + correction) << 16;
        src += stride;
        dest += 8;
    }
}

// Writes the 16x16 Y block, 16.16 values centered on 0, as pixels (rows stride bytes apart).
static void setluma(const s32* src, u8* dest, int stride) {
    int i;

    for (i = 0; i < 16; i++) {
        dest[0] = gMadClamp[(src[0] >> 16) & 0x1FF];
        dest[1] = gMadClamp[(src[1] >> 16) & 0x1FF];
        dest[2] = gMadClamp[(src[2] >> 16) & 0x1FF];
        dest[3] = gMadClamp[(src[3] >> 16) & 0x1FF];
        dest[4] = gMadClamp[(src[4] >> 16) & 0x1FF];
        dest[5] = gMadClamp[(src[5] >> 16) & 0x1FF];
        dest[6] = gMadClamp[(src[6] >> 16) & 0x1FF];
        dest[7] = gMadClamp[(src[7] >> 16) & 0x1FF];
        dest[8] = gMadClamp[(src[8] >> 16) & 0x1FF];
        dest[9] = gMadClamp[(src[9] >> 16) & 0x1FF];
        dest[10] = gMadClamp[(src[10] >> 16) & 0x1FF];
        dest[11] = gMadClamp[(src[11] >> 16) & 0x1FF];
        dest[12] = gMadClamp[(src[12] >> 16) & 0x1FF];
        dest[13] = gMadClamp[(src[13] >> 16) & 0x1FF];
        dest[14] = gMadClamp[(src[14] >> 16) & 0x1FF];
        dest[15] = gMadClamp[(src[15] >> 16) & 0x1FF];
        src += 16;
        dest += stride;
    }
}

// The same for an 8x8 U or V block.
static void setchroma(const s32* src, u8* dest, int stride) {
    int i;

    for (i = 0; i < 8; i++) {
        dest[0] = gMadClamp[(src[0] >> 16) & 0x1FF];
        dest[1] = gMadClamp[(src[1] >> 16) & 0x1FF];
        dest[2] = gMadClamp[(src[2] >> 16) & 0x1FF];
        dest[3] = gMadClamp[(src[3] >> 16) & 0x1FF];
        dest[4] = gMadClamp[(src[4] >> 16) & 0x1FF];
        dest[5] = gMadClamp[(src[5] >> 16) & 0x1FF];
        dest[6] = gMadClamp[(src[6] >> 16) & 0x1FF];
        dest[7] = gMadClamp[(src[7] >> 16) & 0x1FF];
        src += 8;
        dest += stride;
    }
}

// Starts decoding the picture coded at src: motion is 0 when it is coded on its own, 1 when it is coded
// against a reference frame. quality scales the quantizer, in eighths, for all coefficients but the DC one:
// the higher it is, the coarser the picture.
void MAD_initdecode(const u16* src, int motion, int quality) {
    int i;

    if (gbMadTablesBuilt == 0) {
        madinit();
    }
    madshiftreg = (MAD_ReadLittleEndian(src, 2) << 16) | MAD_ReadLittleEndian(src + 1, 2);
    madbitcount = 32;
    maddataptr = src + 2;
    gMadMotion = motion;
    madquant[0] = MAD_FixedMul(gMadIntraQuant[0] << 16, idctprescale[0]);
    for (i = 1; i < 64; i++) {
        madquant[i] = MAD_FixedMul((quality * gMadIntraQuant[i]) << 13, idctprescale[i]);
    }
}

// Decodes the next macroblock (16x16 Y pixels, 8x8 U and V) into dest_y, dest_cb and dest_cr. width is the Y
// plane's; the U and V planes are half as wide. With a reference frame, the macroblock starts with its
// pattern and how far it has moved from src_y, src_cb and src_cr: the blocks in the pattern are copied from
// there with a change in level, the others are coded in full.
void MAD_decodemacroblock(const u8* src_y, const u8* src_cb, const u8* src_cr, u8* dest_y, u8* dest_cb,
                          u8* dest_cr, int width) {
    int nWidthUV;
    u32 uPattern;
    int nCorrection;
    int nMoveX;
    int nMoveY;
    int nMoveUV;

    nWidthUV = width >> 1;
    if (gMadMotion == 0) {
        uPattern = 0;
    } else if (!(madshiftreg & 0xC0000000)) {
        // 00: no block is copied
        uPattern = 0;
        discardbits(2);
    } else {
        if (madshiftreg & 0x80000000) {
            // 1: all of them are
            uPattern = MAD_PATTERN_ALL;
            discardbits(1);
        } else {
            // 01, then a bit for each block
            uPattern = madshiftreg >> 24;
            discardbits(8);
        }
        nMoveX = getdelta();
        nMoveY = getdelta();
        src_y += nMoveX + nMoveY * width;
        nMoveUV = (nMoveX >> 1) + (nMoveY >> 1) * nWidthUV;
        src_cb += nMoveUV;
        src_cr += nMoveUV;
    }
    if (!(uPattern & MAD_PATTERN_Y_TOP_LEFT)) {
        if (madvlcdecode() == MAD_DC_ONLY) {
            dcblock(&gMadLumaBlock[0], 16);
        } else {
            idctcompute(&gMadLumaBlock[0], 16);
        }
    } else {
        nCorrection = getdelta() * 2 - 128;
        getluma(src_y, width, &gMadLumaBlock[0], nCorrection);
    }
    if (!(uPattern & MAD_PATTERN_Y_TOP_RIGHT)) {
        if (madvlcdecode() == MAD_DC_ONLY) {
            dcblock(&gMadLumaBlock[8], 16);
        } else {
            idctcompute(&gMadLumaBlock[8], 16);
        }
    } else {
        nCorrection = getdelta() * 2 - 128;
        getluma(src_y + 8, width, &gMadLumaBlock[8], nCorrection);
    }
    if (!(uPattern & MAD_PATTERN_Y_BOTTOM_LEFT)) {
        if (madvlcdecode() == MAD_DC_ONLY) {
            dcblock(&gMadLumaBlock[128], 16);
        } else {
            idctcompute(&gMadLumaBlock[128], 16);
        }
    } else {
        nCorrection = getdelta() * 2 - 128;
        getluma(src_y + width * 8, width, &gMadLumaBlock[128], nCorrection);
    }
    if (!(uPattern & MAD_PATTERN_Y_BOTTOM_RIGHT)) {
        if (madvlcdecode() == MAD_DC_ONLY) {
            dcblock(&gMadLumaBlock[136], 16);
        } else {
            idctcompute(&gMadLumaBlock[136], 16);
        }
    } else {
        nCorrection = getdelta() * 2 - 128;
        getluma(src_y + width * 8 + 8, width, &gMadLumaBlock[136], nCorrection);
    }
    if (!(uPattern & MAD_PATTERN_U)) {
        if (madvlcdecode() == MAD_DC_ONLY) {
            dcblock(gMadChromaBlocks[0], 8);
        } else {
            idctcompute(gMadChromaBlocks[0], 8);
        }
    } else {
        nCorrection = getdelta() * 2 - 128;
        getchroma(src_cb, nWidthUV, gMadChromaBlocks[0], nCorrection);
    }
    if (!(uPattern & MAD_PATTERN_V)) {
        if (madvlcdecode() == MAD_DC_ONLY) {
            dcblock(gMadChromaBlocks[1], 8);
        } else {
            idctcompute(gMadChromaBlocks[1], 8);
        }
    } else {
        nCorrection = getdelta() * 2 - 128;
        getchroma(src_cr, nWidthUV, gMadChromaBlocks[1], nCorrection);
    }
    setluma(gMadLumaBlock, dest_y, width);
    setchroma(gMadChromaBlocks[0], dest_cb, nWidthUV);
    setchroma(gMadChromaBlocks[1], dest_cr, nWidthUV);
}

// Reads the nBytes bytes (1 to 4) at pData as a little-endian number; 0 for any other count.
u32 MAD_ReadLittleEndian(const void* pData, int nBytes) {
    const u8* pBytes = pData;

    if (nBytes == 1) {
        return pBytes[0];
    }
    if (nBytes == 2) {
        return (pBytes[1] << 8) | pBytes[0];
    }
    if (nBytes == 3) {
        return pBytes[0] | ((pBytes[2] << 16) | (pBytes[1] << 8));
    }
    if (nBytes == 4) {
        return pBytes[0] | ((pBytes[1] << 8) | ((pBytes[3] << 24) | (pBytes[2] << 16)));
    }
    return 0;
}

// Multiplies two 16.16 numbers, rounding the result.
s32 MAD_FixedMul(s32 nValue, s32 nFactor) {
    return ((s64)nValue * nFactor + 0x8000) >> 16;
}
