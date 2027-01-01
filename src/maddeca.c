// maddeca.c: the coefficient decoder of EA's MAD pictures and movies: reads one 8x8 block's run and
// level codes from the coded data (maddec.c's bit buffer and code tables) and writes the block,
// dequantized, into idctinput for the inverse DCT (madidct.c).

#include "llpict.h"

// The zigzag order a block's coefficients are coded in: scan position -> index in idctinput, which
// holds the block by columns (1 apart: the next vertical frequency, 8 apart: the next horizontal one).
const s32 gMadScanOrder[64] = {
    0,  8,  1,  2,  9,  16, 24, 17, 10, 3,  4,  11, 18, 25, 32, 40,
    33, 26, 19, 12, 5,  6,  13, 20, 27, 34, 41, 48, 56, 49, 42, 35,
    28, 21, 14, 7,  15, 22, 29, 36, 43, 50, 57, 58, 51, 44, 37, 30,
    23, 31, 38, 45, 52, 59, 60, 53, 46, 39, 47, 54, 61, 62, 55, 63,
};

// Drops the bit buffer's first `bits` bits; with under 16 left, adds the next 16 of the coded data.
static void discardbits(int bits) {
    madshiftreg <<= bits;
    madbitcount -= bits;
    if (madbitcount < 16) {
        madshiftreg |= MAD_ReadLittleEndian(maddataptr, 2) << (16 - madbitcount);
        madbitcount += 16;
        maddataptr += 2;
    }
}

// Decodes the next block into idctinput, dequantized (madquant): the DC coefficient as 8 plain bits,
// then the others as codes, each a run of zeros to skip and the level after it, up to the
// end-of-block code. Returns how many coefficients the block has in scan order, counting the skipped
// zeros, through the last one coded: MAD_DC_ONLY when there is only the DC one.
int madvlcdecode(void) {
    u32 uEntry;
    int nLen;
    int nCoefs;
    int i;
    int nDC;
    s32* pCoef;

    nDC = (s32)madshiftreg >> 24;
    idctinput[0] = nDC * madquant[0];
    discardbits(8);
    pCoef = &idctinput[1];
    for (i = 0; i < 21; i++) {
        *pCoef++ = 0;
        *pCoef++ = 0;
        *pCoef++ = 0;
    }
    nCoefs = 1;
    while (1) {
        uEntry = madvlctbl1[madshiftreg >> 23];
        nLen = MAD_ENTRY_LENGTH(uEntry);
        if (nLen > MAD_TABLE1_MAX_LENGTH) {
            if (!(nLen & MAD_PREFIX_NO_TABLE)) {
                if (!(nLen & MAD_PREFIX_SECOND)) {
                    // nine zero bits, then a code in madvlctbl2
                    discardbits(9);
                    uEntry = madvlctbl2[madshiftreg >> 24];
                    nLen = MAD_ENTRY_LENGTH(uEntry);
                } else {
                    // six zero bits, then a code in madvlctbl3
                    discardbits(6);
                    uEntry = madvlctbl3[madshiftreg >> 24];
                    nLen = MAD_ENTRY_LENGTH(uEntry);
                }
            } else if (!(nLen & MAD_PREFIX_SECOND)) {
                // escape: the next 16 bits are the level and run themselves, placed as in an entry
                discardbits(6);
                uEntry = madshiftreg;
                nLen = 16;
            } else {
                // end of block
                discardbits(2);
                return nCoefs;
            }
        }
        discardbits(nLen);
        nCoefs += MAD_ENTRY_RUN(uEntry);
        i = gMadScanOrder[nCoefs++];
        idctinput[i] = MAD_ENTRY_LEVEL(uEntry) * madquant[i];
    }
}
