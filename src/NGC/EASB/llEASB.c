// llEASB.c: the GameCube part of the EA Sports Bio library: describes the Bio's save file to the shared file
// library, and holds the file header of a game's picture.

#include "core/easb.h"

EASBErrorE fn_8012C8D0(u32* puSize, u8 bCard);
EASBErrorE EASB_ErrorFromTagError(TagErrorE eTagError);

// A Windows BMP's file and info headers for a picture of EASBImage_t's form, little-endian.
static const u8 gEASBBitMapFileHeader[EASB_IMAGE_HEADER_SIZE] = {
    'B', 'M',
    0x36, 0x44, 0x00, 0x00,     // the file's size: 0x4436
    0x00, 0x00, 0x00, 0x00,
    0x36, 0x04, 0x00, 0x00,     // where the pixels start: 0x436
    0x28, 0x00, 0x00, 0x00,     // the info header's size
    0x80, 0x00, 0x00, 0x00,     // 128 pixels wide
    0x80, 0x00, 0x00, 0x00,     // and high
    0x01, 0x00,                 // one plane
    0x08, 0x00,                 // 8 bits a pixel
    0x00, 0x00, 0x00, 0x00,     // not compressed
    0x00, 0x40, 0x00, 0x00,     // the pixels' size: 0x4000
    0x22, 0x0B, 0x00, 0x00,     // 2850 pixels a meter across
    0x22, 0x0B, 0x00, 0x00,     // and down
    0x00, 0x01, 0x00, 0x00,     // 256 colors
    0x00, 0x01, 0x00, 0x00,     // all of them needed
};

// Describes the Bio's save file before it is created: pHeader, the card block with the save's comment and
// icon, and the size of the records after it.
EASBErrorE EASB_SetSystemData(void* pHeader) {
    SFIOSystemDataT SysData;
    TagErrorE eTagError = TAG_ERROR_NONE;
    EASBErrorE eError = EASB_ERROR_NONE;
    if (pHeader == NULL) return EASB_ERROR_NULL_PARAMETERS;
    SysData.pIconBuffer = pHeader;
    SysData.uNumBytesIcon = SFIO_HEADER_SIZE;
    SysData.uNumBytesExtra = 0;
    fn_8012C8D0(&SysData.uNumBytesData, FALSE);
    eTagError = TagFileSetSystemData(&SysData);
    eError = EASB_ErrorFromTagError(eTagError);
    return eError;
}

// The first EASB_IMAGE_HEADER_SIZE bytes of every picture's BMP. Nothing calls this.
const u8* EASB_GetBitMapFileHeader(void) {
    return gEASBBitMapFileHeader;
}
