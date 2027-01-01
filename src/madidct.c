// madidct.c: the inverse DCT of EA's MAD pictures and movies: turns the 8x8 block of coefficients that
// madvlcdecode (maddeca.c) left in idctinput into pixel values, for maddec.c's macroblock decoder.
// Everything is 16.16 fixed point.

#include "llpict.h"

// The transform's constants, 16.16.
#define MAD_COS_45                  0xB505      // 0.70711
#define MAD_SIN_22_5                0x61F8      // 0.38268
#define MAD_COS_MINUS_SIN_22_5      0x8A8C      // 0.54120
#define MAD_COS_PLUS_SIN_22_5       0x14E7B     // 1.30656

s32 idctinput[64];              // a block's coefficients, dequantized, by columns
s32 gMadIdctColumns[64];        // the block once its columns are transformed, by rows

// Transforms one column of the block: its eight coefficients, lowest frequency first, into eight
// values 8 apart. The coefficients come scaled for this short form of the transform (idctprescale,
// maddec.c, is part of the quantizer). Each output pair (0 and 7, 1 and 6, 2 and 5, 3 and 4) is the
// sum and the difference of a part from the even coefficients and one from the odd.
static void IdctColumn(s32* src, s32* dest) {
    s32 nSum17;                 // coefficients 1 + 7
    s32 nOdd1;
    s32 nOdd2;
    s32 nRotate;                // the product both halves of the 22.5 degree rotation share
    s32 nEvenInner;             // what 2 and 6 add to the even parts 1 and 2
    s32 nOdd3;
    s32 nDiff53;                // coefficients 5 - 3
    s32 nDiff17;                // coefficients 1 - 7
    s32 nOdd0;
    s32 nOddInner;              // what the sums of 1, 7 and 5, 3 add to the odd parts 1 and 2
    s32 nEven1;
    s32 nEven3;
    s32 nEven2;
    s32 nEven0;
    s32 nEvenOuter;             // what 2 and 6 add to the even parts 0 and 3

    if ((src[1] | src[2] | src[3] | src[4] | src[5] | src[6] | src[7]) == 0) {
        // only the lowest frequency: the column is flat
        dest[0] = src[0];
        dest[8] = src[0];
        dest[16] = src[0];
        dest[24] = src[0];
        dest[32] = src[0];
        dest[40] = src[0];
        dest[48] = src[0];
        dest[56] = src[0];
        return;
    }

    // the odd coefficients
    nDiff53 = src[5] - src[3];
    nDiff17 = src[1] - src[7];
    nSum17 = src[1] + src[7];
    nOdd0 = src[5] + src[3];
    nOddInner = nSum17 - nOdd0;
    nOdd0 += nSum17;
    nRotate = MAD_FixedMul(nDiff53 + nDiff17, MAD_SIN_22_5);
    nOdd3 = nRotate + MAD_FixedMul(nDiff53, MAD_COS_MINUS_SIN_22_5);
    nOddInner = MAD_FixedMul(nOddInner, MAD_COS_45);
    nOdd1 = MAD_FixedMul(nDiff17, MAD_COS_PLUS_SIN_22_5) - nRotate;
    nOdd0 += nOdd1;
    nOdd1 += nOddInner;
    nOdd2 = nOddInner + nOdd3;

    // the even coefficients
    nEven0 = src[0] + src[4];
    nEven1 = src[0] - src[4];
    nEvenInner = MAD_FixedMul(src[2] - src[6], MAD_COS_45);
    nEven2 = nEven1 - nEvenInner;
    nEven1 += nEvenInner;
    nEvenOuter = src[2] + src[6] + nEvenInner;
    nEven3 = nEven0 - nEvenOuter;
    nEven0 += nEvenOuter;

    dest[0] = nEven0 + nOdd0;
    dest[8] = nEven1 + nOdd1;
    dest[16] = nEven2 + nOdd2;
    dest[24] = nEven3 + nOdd3;
    dest[32] = nEven3 - nOdd3;
    dest[40] = nEven2 - nOdd2;
    dest[48] = nEven1 - nOdd1;
    dest[56] = nEven0 - nOdd0;
}

// The same transform for one row of gMadIdctColumns, into eight values next to each other.
static void IdctRow(s32* src, s32* dest) {
    s32 nSum17;                 // the locals are IdctColumn's
    s32 nOdd1;
    s32 nOdd2;
    s32 nRotate;
    s32 nEvenInner;
    s32 nOdd3;
    s32 nDiff53;
    s32 nDiff17;
    s32 nOdd0;
    s32 nOddInner;
    s32 nEven1;
    s32 nEven3;
    s32 nEven2;
    s32 nEven0;
    s32 nEvenOuter;

    // the odd coefficients
    nDiff53 = src[5] - src[3];
    nSum17 = src[1] + src[7];
    nDiff17 = src[1] - src[7];
    nOdd0 = src[5] + src[3];
    nOddInner = nSum17 - nOdd0;
    nOdd0 += nSum17;
    nRotate = MAD_FixedMul(nDiff53 + nDiff17, MAD_SIN_22_5);
    nOdd3 = nRotate + MAD_FixedMul(nDiff53, MAD_COS_MINUS_SIN_22_5);
    nOddInner = MAD_FixedMul(nOddInner, MAD_COS_45);
    nOdd1 = MAD_FixedMul(nDiff17, MAD_COS_PLUS_SIN_22_5) - nRotate;
    nOdd0 += nOdd1;
    nOdd1 += nOddInner;
    nOdd2 = nOddInner + nOdd3;

    // the even coefficients
    nEven0 = src[0] + src[4];
    nEven1 = src[0] - src[4];
    nEvenInner = MAD_FixedMul(src[2] - src[6], MAD_COS_45);
    nEven2 = nEven1 - nEvenInner;
    nEven1 += nEvenInner;
    nEvenOuter = src[2] + src[6] + nEvenInner;
    nEven3 = nEven0 - nEvenOuter;
    nEven0 += nEvenOuter;

    dest[0] = nEven0 + nOdd0;
    dest[1] = nEven1 + nOdd1;
    dest[2] = nEven2 + nOdd2;
    dest[3] = nEven3 + nOdd3;
    dest[4] = nEven3 - nOdd3;
    dest[5] = nEven2 - nOdd2;
    dest[6] = nEven1 - nOdd1;
    dest[7] = nEven0 - nOdd0;
}

// The inverse DCT of the block in idctinput into an 8x8 block of 16.16 pixel values centered on 0
// (rows stride values apart): the columns first, then the rows.
void idctcompute(s32* dest, int stride) {
    IdctColumn(&idctinput[0], &gMadIdctColumns[0]);
    IdctColumn(&idctinput[8], &gMadIdctColumns[1]);
    IdctColumn(&idctinput[16], &gMadIdctColumns[2]);
    IdctColumn(&idctinput[24], &gMadIdctColumns[3]);
    IdctColumn(&idctinput[32], &gMadIdctColumns[4]);
    IdctColumn(&idctinput[40], &gMadIdctColumns[5]);
    IdctColumn(&idctinput[48], &gMadIdctColumns[6]);
    IdctColumn(&idctinput[56], &gMadIdctColumns[7]);
    IdctRow(&gMadIdctColumns[0], dest);
    IdctRow(&gMadIdctColumns[8], dest + stride);
    IdctRow(&gMadIdctColumns[16], dest + stride * 2);
    IdctRow(&gMadIdctColumns[24], dest + stride * 3);
    IdctRow(&gMadIdctColumns[32], dest + stride * 4);
    IdctRow(&gMadIdctColumns[40], dest + stride * 5);
    IdctRow(&gMadIdctColumns[48], dest + stride * 6);
    IdctRow(&gMadIdctColumns[56], dest + stride * 7);
}
