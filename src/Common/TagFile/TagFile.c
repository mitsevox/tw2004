// TagFile.c: the tag file, the save-data container of EA's shared file library: a sequence of records, each
// a 12-byte header (tag, size, CRC32) and its data, enciphered and padded to whole card blocks. A map in
// memory says where each record is.

#include "Common/TagFile.h"
#include "Common/TibExtMem.h"

#define TAG_BUFFERSIZE 12           // a record's header: tag, data size, checksum
#define TAG_ALIGN_ADDR 0x20         // the memory alignment card transfers need
#define TAG_READ_SIZE 0x200         // the card is read in multiples of this

// A record's header, or the header space in front of a buffer's data.
typedef u8 TagBufferT[TAG_BUFFERSIZE];

// The header space in front of a buffer's data holds this while it has no header in it.
static const char TAG_SENTINEL[] = "TAG SENTINEL" "TAG SENTINEL" "TAG SENTINEL";

typedef enum _TagActionE {
    TAG_ACTION_NONE = 0,
    TAG_ACTION_CREATE = 1,
    TAG_ACTION_DELETE = 2,
    TAG_ACTION_CLOSE = 3,
    TAG_ACTION_OPEN = 4,
    TAG_ACTION_REOPEN = 5,
    TAG_ACTION_WRITE = 6,
    TAG_ACTION_SEEK = 7,
    TAG_ACTION_READ = 8,
    TAG_ACTION_MAX = 9
} _TagActionE;

// The step an action is on. An open goes OPEN, PARSEINIT (back to the start of the data), then READTAG and
// SKIPDATA for each record.
typedef enum _TagSubActionE {
    TAG_SUBACTION_NONE = 0,
    TAG_SUBACTION_CREATE = 1,
    TAG_SUBACTION_DELETE = 2,
    TAG_SUBACTION_CLOSE = 3,
    TAG_SUBACTION_OPEN = 4,
    TAG_SUBACTION_SEEK = 5,
    TAG_SUBACTION_WRITEDATA = 6,
    TAG_SUBACTION_READTAG = 7,
    TAG_SUBACTION_SEEKBACK = 8,
    TAG_SUBACTION_PARSEINIT = 9,
    TAG_SUBACTION_READDATA = 10,
    TAG_SUBACTION_SKIPDATA = 11,
    TAG_SUBACTION_MAX = 12
} _TagSubActionE;

// Where a record is in the file.
typedef struct _TagFileMapElement_t {
    TagT           Tag;             // 0x00
    int            iOffset;         // 0x04
    u32            uDataNumBytes;   // 0x08
    SFIOSignatureT Checksum;        // 0x0C
} _TagFileMapElementT;

typedef struct _TagFileMap_t {
    u32                  uMaxTags;   // 0x00
    u32                  uNumTags;   // 0x04
    int                  iEOF;       // 0x08  where the next new record goes
    _TagFileMapElementT* pList;      // 0x0C
} _TagFileMapT;

// The library's state, allocated by TagFileInit.
typedef struct _TagFileData_t {
    SFIOSignatureT       FileID;            // 0x00  the map's checksum after an open
    TagFileDescriptorT   FileDesc;          // 0x04
    void*                pKey;              // 0x4C
    u32                  uKeySize;          // 0x50
    const CryptTypeT*    pCrypt;            // 0x54  NULL: the records are not enciphered
    const ChecksumTypeT* pSignature;        // 0x58
    _TagActionE          eAction;           // 0x5C
    _TagSubActionE       eSubAction;        // 0x60
    void*                pBuffer;           // 0x64  the data of the record being read or written
    void*                pInternalBuffer;   // 0x68  an open reads each record's header into this
    u32                  uNumBytes;         // 0x6C  the record's data size
    SFIOSignatureT       TagChecksum;       // 0x70  the record's checksum
    TagT                 Tag;               // 0x74  the record's tag
    _TagFileMapT         Map;               // 0x78
    u32                  uMemID;            // 0x88
    int                  iLastOffset;       // 0x8C  where the last record read is; not used
    u8                   bJustCreated;      // 0x90  just created: the next open reads no records
} _TagFileDataT;
LAYOUT_ASSERT(_TagFileDataT, 0x94);

static _TagFileDataT* _TagFile_pData;

// The three lower layers' errors as the tag file's own: each has its range of TagErrorE.
static TagErrorE _TagFileConvertSFIOError(SFIOErrorE eErr) {
    if (eErr == SFIO_ERROR_NONE) {
        return TAG_ERROR_NONE;
    } else {
        return eErr + TAG_ERROR_SFIOFIRST;
    }
}

static TagErrorE _TagFileConvertCryptError(CryptErrorE eErr) {
    if (eErr == CRYPT_ERROR_NONE) {
        return TAG_ERROR_NONE;
    } else {
        return eErr + TAG_ERROR_CRYPTFIRST;
    }
}

static TagErrorE _TagFileConvertChecksumError(ChecksumErrorE eErr) {
    if (eErr == CHECKSUM_ERROR_NONE) {
        return TAG_ERROR_NONE;
    } else {
        return eErr + TAG_ERROR_CHECKSUMFIRST;
    }
}

// The address alignment and the block size a buffer needs for what it is used for.
static void _TagFileGetAlignementConstraints(TagModeE eMode, u32* pAlignAddr, u32* pAlignSize) {
    u32 uAlignAddr = TAG_ALIGN_ADDR;
    u32 uAlignSize = SFIO_BLOCK_SIZE;
#line 331 "../../../Source/Common/TagFile/TagFile.c"
    SFIO_ASSERT(NULL != pAlignAddr);
    SFIO_ASSERT(NULL != pAlignSize);
    switch (eMode) {
    case TAG_MODE_ANY:
    case TAG_MODE_READWRITE:
        uAlignAddr = TAG_ALIGN_ADDR;
        uAlignSize = SFIO_BLOCK_SIZE;
        break;
    case TAG_MODE_READ:
        uAlignAddr = TAG_ALIGN_ADDR;
        uAlignSize = TAG_READ_SIZE;
        break;
    case TAG_MODE_WRITE:
        uAlignAddr = TAG_ALIGN_ADDR;
        uAlignSize = SFIO_BLOCK_SIZE;
        break;
    case TAG_MODE_NONEIO:
        uAlignAddr = 4;
        uAlignSize = 1;
        break;
    default:
#line 359
        SFIO_ASSERT(0);
        break;
    }
    *pAlignAddr = uAlignAddr;
    *pAlignSize = uAlignSize;
}

// The size of a record (header and data) rounded up to whole blocks.
static u32 _TagFileCalculatePaddedBufferSize(u32 uNumBytes, TagModeE eMode) {
    u32 uAlignAddr = TAG_ALIGN_ADDR;
    u32 uAlignSize = SFIO_BLOCK_SIZE;
    u32 uRemainder = 0;
    _TagFileGetAlignementConstraints(eMode, &uAlignAddr, &uAlignSize);
    if (uAlignSize > uNumBytes + TAG_BUFFERSIZE) {
        return uAlignSize;
    } else {
        uRemainder = (uNumBytes + TAG_BUFFERSIZE) % uAlignSize;
        return uNumBytes + TAG_BUFFERSIZE + ((uAlignSize - uRemainder) % uAlignSize);
    }
}

// The header space, the 12 bytes in front of a buffer's data. With bValidate, NULL unless it still holds
// the sentinel.
static TagBufferT* _TagFileGetReservedArea(void* pBuffer, BOOL bValidate) {
    TagBufferT* pCursor = NULL;
#line 448
    SFIO_ASSERT(NULL != pBuffer);
    pCursor = (TagBufferT*)((u8*)pBuffer - TAG_BUFFERSIZE);
    if (bValidate) {
        if (memcmp(pCursor, TAG_SENTINEL, TAG_BUFFERSIZE) != 0) {
            pCursor = NULL;
        }
    }
    return pCursor;
}

// Writes a record's header into the header space.
static void _TagFileCreateTag(TagBufferT* pTagBuffer, TagT Tag, u32 uNumBytes,
                              const SFIOSignatureT* pChecksum) {
    u8* pCursor = (u8*)pTagBuffer;
#line 494
    SFIO_ASSERT(NULL != pTagBuffer);
    SFIO_ASSERT(NULL != pChecksum);
#line 498
    SFIO_ASSERT(0 == memcmp(pTagBuffer, TAG_SENTINEL, TAG_BUFFERSIZE));
    memcpy(pCursor, &Tag, sizeof(TagT));
    pCursor += sizeof(TagT);
    memcpy(pCursor, &uNumBytes, sizeof(u32));
    pCursor += sizeof(u32);
    memcpy(pCursor, pChecksum, sizeof(SFIOSignatureT));
}

// Puts the sentinel back in the header space.
static void _TagFileDestroyTag(TagBufferT* pTagBuffer) {
#line 543
    SFIO_ASSERT(NULL != pTagBuffer);
    memcpy(pTagBuffer, TAG_SENTINEL, TAG_BUFFERSIZE);
#line 548
    SFIO_ASSERT(0 == memcmp(pTagBuffer, TAG_SENTINEL, TAG_BUFFERSIZE));
}

// Reads a record's header; the caller passes NULL for a field it does not want.
static void _TagFileExtractTag(TagBufferT* pTagBuffer, TagT* pTag, u32* pNumBytes,
                               SFIOSignatureT* pChecksum) {
    u8* pCursor = (u8*)pTagBuffer;
#line 582
    SFIO_ASSERT(NULL != pTagBuffer);
    if (pTag != NULL) {
        memcpy(pTag, pCursor, sizeof(TagT));
    }
    pCursor += sizeof(TagT);
    if (pNumBytes != NULL) {
        memcpy(pNumBytes, pCursor, sizeof(u32));
    }
    pCursor += sizeof(u32);
    if (pChecksum != NULL) {
        memcpy(pChecksum, pCursor, sizeof(SFIOSignatureT));
    }
}

// The uOccurence'th record with this tag, or NULL.
static _TagFileMapElementT* _TagFileLocateTag(TagT Tag, u32 uOccurence) {
    _TagFileMapElementT* pCursor;
    _TagFileMapElementT* pFirst;
    _TagFileMapElementT* pLast;
    u32 uFound = 0;
#line 641
    SFIO_ASSERT(NULL != _TagFile_pData->Map.pList);
    pFirst = _TagFile_pData->Map.pList;
    pLast = _TagFile_pData->Map.pList + _TagFile_pData->Map.uNumTags;
    for (pCursor = pFirst; pCursor < pLast; pCursor++) {
        if (Tag == pCursor->Tag) {
            if (uOccurence == uFound) {
                return pCursor;
            }
            uFound++;
        }
    }
    return NULL;
}

// Gives the uOccurence'th record with this tag a new checksum in the map.
static void _TagFileUpdateTag(TagT Tag, u32 uOccurence, const SFIOSignatureT* pChecksum) {
    _TagFileMapElementT* pCursor;
    _TagFileMapElementT* pFirst;
    _TagFileMapElementT* pLast;
    u32 uFound = 0;
#line 692
    SFIO_ASSERT(NULL != _TagFile_pData->Map.pList);
    pFirst = _TagFile_pData->Map.pList;
    pLast = _TagFile_pData->Map.pList + _TagFile_pData->Map.uNumTags;
    for (pCursor = pFirst; pCursor < pLast; pCursor++) {
        if (Tag == pCursor->Tag) {
            if (uOccurence == uFound) {
                memcpy(&pCursor->Checksum, pChecksum, sizeof(SFIOSignatureT));
            }
            uFound++;
        }
    }
}

// Adds a record at the end of the map and returns where it is in the file. When the map is full it adds
// nothing and returns iEOF.
static int _TagFileAddTagToMap(TagT Tag, u32 uDataNumBytes, const SFIOSignatureT* pChecksum) {
    _TagFileMapElementT* pCursor;
    _TagFileMapElementT* pFirst;
    _TagFileMapElementT* pLast;
    u32 uPaddedSize = 0;
#line 746
    SFIO_ASSERT(NULL != _TagFile_pData->Map.pList);
    if (_TagFile_pData->Map.uNumTags == _TagFile_pData->Map.uMaxTags) {
        return _TagFile_pData->Map.iEOF;
    }
    pFirst = _TagFile_pData->Map.pList;
    pLast = _TagFile_pData->Map.pList + _TagFile_pData->Map.uNumTags;
    if (_TagFile_pData->Map.uNumTags == 0) {
        pFirst->iOffset = 0;
    }
    pCursor = pLast;
    pCursor->Tag = Tag;
    pCursor->uDataNumBytes = uDataNumBytes;
    memcpy(&pCursor->Checksum, pChecksum, sizeof(SFIOSignatureT));
    _TagFile_pData->Map.uNumTags++;
    uPaddedSize = uDataNumBytes + TAG_BUFFERSIZE;
    if (uPaddedSize < SFIO_BLOCK_SIZE) {
        uPaddedSize = SFIO_BLOCK_SIZE;
    } else if ((uPaddedSize % SFIO_BLOCK_SIZE) == 0) {
    } else {
        uPaddedSize = uPaddedSize + SFIO_BLOCK_SIZE - (uPaddedSize % SFIO_BLOCK_SIZE);
    }
    _TagFile_pData->Map.iEOF = pCursor->iOffset + uPaddedSize;
    if (_TagFile_pData->Map.uNumTags != _TagFile_pData->Map.uMaxTags) {
        pLast++;
        pLast->iOffset = _TagFile_pData->Map.iEOF;
    }
    return pCursor->iOffset;
}

static TagErrorE _TagFileCalculateChecksum(const void* pBuffer, u32 uNumBytes, ChecksumResultT** pResult) {
    const ChecksumTypeT* pChecksum = _TagFile_pData->pSignature;
    ChecksumErrorE eError = CHECKSUM_ERROR_NONE;
    eError = pChecksum->Start();
    if (eError == CHECKSUM_ERROR_NONE) {
        eError = pChecksum->Calculate(pBuffer, uNumBytes);
        if (eError == CHECKSUM_ERROR_NONE) {
            eError = pChecksum->Stop(pResult);
            if (eError == CHECKSUM_ERROR_NONE) {
                return TAG_ERROR_NONE;
            }
        }
    }
    return _TagFileConvertChecksumError(eError);
}

// The checksum of the whole map, which identifies the file's contents; 0 for a file with no records.
static void _TagFileCalculateFileID(SFIOSignatureT* pFileID) {
    ChecksumResultT* pResult;
    TagErrorE eError = TAG_ERROR_NONE;
    u32 uNumBytes = 0;
    uNumBytes = _TagFile_pData->Map.uNumTags * sizeof(_TagFileMapElementT);
    if (uNumBytes == 0) {
        eError = TAG_ERROR_NONE;
        memset(pFileID, 0, sizeof(SFIOSignatureT));
    } else {
        eError = _TagFileCalculateChecksum(_TagFile_pData->Map.pList, uNumBytes, &pResult);
#line 899
        SFIO_ASSERT(TAG_ERROR_NONE == eError);
        memcpy(pFileID, pResult->pChecksum, sizeof(SFIOSignatureT));
    }
}

static TagErrorE _TagFileEncrypt(void* pBuffer, u32 uNumBytes) {
    CryptErrorE eError = CRYPT_ERROR_NONE;
    if (_TagFile_pData->pCrypt == NULL) {
        return TAG_ERROR_NONE;
    }
    eError = _TagFile_pData->pCrypt->Start(_TagFile_pData->pKey, _TagFile_pData->uKeySize);
    if (eError == CRYPT_ERROR_NONE) {
        eError = _TagFile_pData->pCrypt->Encrypt(pBuffer, uNumBytes);
        if (eError == CRYPT_ERROR_NONE) {
            eError = _TagFile_pData->pCrypt->Stop();
            if (eError == CRYPT_ERROR_NONE) {
                return TAG_ERROR_NONE;
            }
        }
    }
    return _TagFileConvertCryptError(eError);
}

static TagErrorE _TagFileDecrypt(void* pBuffer, u32 uNumBytes) {
    CryptErrorE eError = CRYPT_ERROR_NONE;
    if (_TagFile_pData->pCrypt == NULL) {
        return TAG_ERROR_NONE;
    }
    eError = _TagFile_pData->pCrypt->Start(_TagFile_pData->pKey, _TagFile_pData->uKeySize);
    if (eError == CRYPT_ERROR_NONE) {
        eError = _TagFile_pData->pCrypt->Decrypt(pBuffer, uNumBytes);
        if (eError == CRYPT_ERROR_NONE) {
            eError = _TagFile_pData->pCrypt->Stop();
            if (eError == CRYPT_ERROR_NONE) {
                return TAG_ERROR_NONE;
            }
        }
    }
    return _TagFileConvertCryptError(eError);
}

// Starts an open or a reopen, with an empty map.
static TagErrorE _TagFileOpenStart(const char* pFilename, SFIODeviceE eDevice, SFIOSortE eSort,
                                   _TagActionE eAction) {
    SFIOErrorE eError = SFIO_ERROR_NONE;
    eError = SFIOOpenStart(pFilename, eDevice, eSort);
    _TagFile_pData->eAction = eAction;
    _TagFile_pData->eSubAction = TAG_SUBACTION_OPEN;
    _TagFile_pData->Map.uNumTags = 0;
    _TagFile_pData->Map.iEOF = 0;
    memset(&_TagFile_pData->FileID, 0, sizeof(SFIOSignatureT));
    return _TagFileConvertSFIOError(eError);
}

// Goes back to the start of the file's data.
static TagErrorE _TagFileParseInit(void) {
    SFIOErrorE eError = SFIO_ERROR_NONE;
    _TagFile_pData->eSubAction = TAG_SUBACTION_PARSEINIT;
    eError = SFIOSeekStart(&_TagFile_pData->FileDesc.SFIODesc, 0, SFIO_SEEK_SET);
    return _TagFileConvertSFIOError(eError);
}

// Starts reading the header of the record the file is at.
static TagErrorE _TagFileParseTag(void) {
    SFIOErrorE eError = SFIO_ERROR_NONE;
    _TagFile_pData->eSubAction = TAG_SUBACTION_READTAG;
    eError = SFIOReadStart(&_TagFile_pData->FileDesc.SFIODesc, _TagFile_pData->pInternalBuffer,
                           _TagFileCalculatePaddedBufferSize(0, TAG_MODE_READ));
    return _TagFileConvertSFIOError(eError);
}

// Adds the record whose header was just read to the map, then moves past its data to the next record.
static TagErrorE _TagFileSkipData(void) {
    TagErrorE eError = TAG_ERROR_NONE;
    SFIOErrorE eSFIOError = SFIO_ERROR_NONE;
    TagT DataTag;
    u32 uDataNumBytes = 0;
    int iOffset = 0;
    _TagFile_pData->eSubAction = TAG_SUBACTION_SKIPDATA;
    eError = _TagFileDecrypt(_TagFile_pData->pInternalBuffer, TAG_BUFFERSIZE);
    if (eError != TAG_ERROR_NONE) {
        return eError;
    }
    _TagFileExtractTag(_TagFile_pData->pInternalBuffer, &DataTag, &uDataNumBytes,
                       &_TagFile_pData->TagChecksum);
    iOffset = _TagFileAddTagToMap(DataTag, uDataNumBytes, &_TagFile_pData->TagChecksum);
    if (_TagFile_pData->Map.iEOF == iOffset) {
        return TAG_ERROR_TOOMANYTAGS;
    }
    eSFIOError = SFIOSeekStart(&_TagFile_pData->FileDesc.SFIODesc, _TagFile_pData->Map.iEOF, SFIO_SEEK_SET);
    return _TagFileConvertSFIOError(eSFIOError);
}

// Puts the header in front of the caller's data, enciphers both in place and starts writing them.
static TagErrorE _TagFileWriteData(void) {
    TagErrorE eError = TAG_ERROR_NONE;
    SFIOErrorE eSFIOError = SFIO_ERROR_NONE;
    TagBufferT* pReservedBuffer = NULL;
    _TagFile_pData->eSubAction = TAG_SUBACTION_WRITEDATA;
    pReservedBuffer = _TagFileGetReservedArea(_TagFile_pData->pBuffer, TRUE);
    if (pReservedBuffer == NULL) {
        return TAG_ERROR_INVALIDPARAMETERS;
    }
    _TagFileCreateTag(pReservedBuffer, _TagFile_pData->Tag, _TagFile_pData->uNumBytes,
                      &_TagFile_pData->TagChecksum);
    eError = _TagFileEncrypt(pReservedBuffer, TAG_BUFFERSIZE);
    if (eError != TAG_ERROR_NONE) {
        return eError;
    }
    eError = _TagFileEncrypt(_TagFile_pData->pBuffer, _TagFile_pData->uNumBytes);
    if (eError != TAG_ERROR_NONE) {
        return eError;
    }
    eSFIOError = SFIOWriteStart(&_TagFile_pData->FileDesc.SFIODesc, pReservedBuffer,
                                _TagFileCalculatePaddedBufferSize(_TagFile_pData->uNumBytes, TAG_MODE_WRITE));
    return _TagFileConvertSFIOError(eSFIOError);
}

// Starts reading a record, its header into the header space and its data behind it.
static TagErrorE _TagFileReadData(void) {
    TagBufferT* pReservedBuffer = NULL;
    SFIOErrorE eSFIOError = SFIO_ERROR_NONE;
    _TagFile_pData->eSubAction = TAG_SUBACTION_READDATA;
    pReservedBuffer = _TagFileGetReservedArea(_TagFile_pData->pBuffer, FALSE);
    eSFIOError = SFIOReadStart(&_TagFile_pData->FileDesc.SFIODesc, pReservedBuffer,
                               _TagFileCalculatePaddedBufferSize(_TagFile_pData->uNumBytes, TAG_MODE_READ));
    return _TagFileConvertSFIOError(eSFIOError);
}

// Deciphers the record just read and checks its tag, size and checksum.
static TagErrorE _TagFileValidateData(void) {
    TagErrorE eError = TAG_ERROR_NONE;
    ChecksumResultT* pResult = NULL;
    TagBufferT* pReservedBuffer = NULL;
    u32 uDataNumBytes = 0;
    TagT DataTag;
    _TagFile_pData->eSubAction = TAG_SUBACTION_READDATA;
    pReservedBuffer = _TagFileGetReservedArea(_TagFile_pData->pBuffer, FALSE);
    eError = _TagFileDecrypt(pReservedBuffer, TAG_BUFFERSIZE);
    if (eError != TAG_ERROR_NONE) {
        return eError;
    }
    _TagFileExtractTag(pReservedBuffer, &DataTag, &uDataNumBytes, &_TagFile_pData->TagChecksum);
    if (DataTag != _TagFile_pData->Tag) {
        return TAG_ERROR_INTERNAL;
    }
    if (uDataNumBytes != _TagFile_pData->uNumBytes) {
        return TAG_ERROR_SFIO_RESULTOUTOFRANGE;
    }
    eError = _TagFileDecrypt(_TagFile_pData->pBuffer, _TagFile_pData->uNumBytes);
    if (eError != TAG_ERROR_NONE) {
        return eError;
    }
    eError = _TagFileCalculateChecksum(_TagFile_pData->pBuffer, _TagFile_pData->uNumBytes, &pResult);
    if (eError != TAG_ERROR_NONE) {
        return eError;
    }
    if (pResult->uSize != sizeof(SFIOSignatureT)) {
        return TAG_ERROR_INTERNAL;
    }
    if (memcmp(pResult->pChecksum, &_TagFile_pData->TagChecksum, sizeof(SFIOSignatureT)) != 0) {
        return TAG_ERROR_INVALIDCHECKSUM;
    }
    return TAG_ERROR_NONE;
}

BOOL TagFileIsInitialized(void) {
    return _TagFile_pData != NULL;
}

TagErrorE TagFileInit(const TagFileParamsT* pParams) {
    TagErrorE eTagError = TAG_ERROR_NONE;
    SFIOErrorE eSFIOError = SFIO_ERROR_NONE;
    ChecksumErrorE eChecksumError = CHECKSUM_ERROR_NONE;
    CryptErrorE eCryptError = CRYPT_ERROR_NONE;
    if (TagFileIsInitialized()) {
        return TAG_ERROR_INITIALIZED;
    }
#line 1633
    SFIO_ASSERT(sizeof(TAG_SENTINEL) >= TAG_BUFFERSIZE);
    eSFIOError = SFIOInit(pParams->pDeviceList, pParams->pCallbacks, pParams->uMemID);
    if (eSFIOError != SFIO_ERROR_NONE) {
        return _TagFileConvertSFIOError(eSFIOError);
    }
#line 1644
    _TagFile_pData = TibExtMemAlloc(pParams->uMemID, sizeof(_TagFileDataT), 4, __FILE__, __LINE__);
    if (_TagFile_pData == NULL) {
        return TAG_ERROR_OUTOFMEMORY;
    }
    SFIOGetSignatureMethod(&_TagFile_pData->pSignature);
    eChecksumError = _TagFile_pData->pSignature->Init(pParams->uMemID);
    if (eChecksumError != CHECKSUM_ERROR_NONE) {
        return _TagFileConvertChecksumError(eChecksumError);
    }
    _TagFile_pData->pCrypt = pParams->pCrypt;
    if (_TagFile_pData->pCrypt != NULL) {
        eCryptError = _TagFile_pData->pCrypt->Init(pParams->uMemID);
        if (eCryptError != CRYPT_ERROR_NONE) {
            return _TagFileConvertCryptError(eCryptError);
        }
        _TagFile_pData->uKeySize = pParams->uKeySize;
#line 1686
        _TagFile_pData->pKey = TibExtMemAlloc(pParams->uMemID, _TagFile_pData->uKeySize, 4,
                                              __FILE__, __LINE__);
        if (_TagFile_pData->pKey == NULL) {
            return TAG_ERROR_OUTOFMEMORY;
        }
        memcpy(_TagFile_pData->pKey, pParams->pKey, _TagFile_pData->uKeySize);
    }
    _TagFile_pData->Map.uMaxTags = pParams->uMaxTags;
    _TagFile_pData->Map.uNumTags = 0;
    _TagFile_pData->Map.iEOF = 0;
#line 1702
    _TagFile_pData->Map.pList = TibExtMemAlloc(pParams->uMemID,
                                               pParams->uMaxTags * sizeof(_TagFileMapElementT), 4,
                                               __FILE__, __LINE__);
    if (_TagFile_pData->Map.pList == NULL) {
        return TAG_ERROR_OUTOFMEMORY;
    }
    eTagError = TagFileAlloc(&_TagFile_pData->pInternalBuffer, _TagFile_pData->uMemID, 0,
                             TAG_MODE_READ);
    if (eTagError != TAG_ERROR_NONE) {
        return eTagError;
    }
    _TagFile_pData->pInternalBuffer = (u8*)_TagFile_pData->pInternalBuffer - TAG_BUFFERSIZE;
    _TagFile_pData->uMemID = pParams->uMemID;
    _TagFile_pData->bJustCreated = FALSE;
    return TAG_ERROR_NONE;
}

TagErrorE TagFileShutdown(void) {
    TagErrorE eTagError = TAG_ERROR_NONE;
    SFIOErrorE eSFIOError = SFIO_ERROR_NONE;
    ChecksumErrorE eChecksumError = CHECKSUM_ERROR_NONE;
    CryptErrorE eCryptError = CRYPT_ERROR_NONE;
    if (!TagFileIsInitialized()) {
        return TAG_ERROR_NOTINITIALIZED;
    }
    _TagFileDestroyTag(_TagFile_pData->pInternalBuffer);
    _TagFile_pData->pInternalBuffer = (u8*)_TagFile_pData->pInternalBuffer + TAG_BUFFERSIZE;
    eTagError = TagFileFree(_TagFile_pData->pInternalBuffer, _TagFile_pData->uMemID, 0, TAG_MODE_READ);
    if (eTagError != TAG_ERROR_NONE) {
        return eTagError;
    }
    TibExtMemFree(_TagFile_pData->uMemID, _TagFile_pData->Map.pList,
                  _TagFile_pData->Map.uMaxTags * sizeof(_TagFileMapElementT), 4);
    _TagFile_pData->Map.pList = NULL;
    if (_TagFile_pData->pCrypt != NULL) {
        eCryptError = _TagFile_pData->pCrypt->Shutdown();
        if (eCryptError != CRYPT_ERROR_NONE) {
            return _TagFileConvertCryptError(eCryptError);
        }
        TibExtMemFree(_TagFile_pData->uMemID, _TagFile_pData->pKey, _TagFile_pData->uKeySize, 4);
        _TagFile_pData->pKey = NULL;
    }
    _TagFile_pData->pCrypt = NULL;
    eChecksumError = _TagFile_pData->pSignature->Shutdown();
    if (eChecksumError != CHECKSUM_ERROR_NONE) {
        return _TagFileConvertChecksumError(eChecksumError);
    }
    _TagFile_pData->pSignature = NULL;
    eSFIOError = SFIOShutdown();
    if (eSFIOError != SFIO_ERROR_NONE) {
        return _TagFileConvertSFIOError(eSFIOError);
    }
    TibExtMemFree(_TagFile_pData->uMemID, _TagFile_pData, sizeof(_TagFileDataT), 4);
    _TagFile_pData = NULL;
    return TAG_ERROR_NONE;
}

TagErrorE TagFileCreateStart(const char* pFilename, SFIODeviceE eDevice, SFIOSortE eSort) {
    SFIOErrorE eError = SFIO_ERROR_NONE;
    _TagFile_pData->eAction = TAG_ACTION_CREATE;
    _TagFile_pData->eSubAction = TAG_SUBACTION_CREATE;
    eError = SFIOCreateStart(pFilename, eDevice, eSort);
    return _TagFileConvertSFIOError(eError);
}

TagErrorE TagFileDeleteStart(const char* pFilename, SFIODeviceE eDevice, SFIOSortE eSort) {
    SFIOErrorE eError = SFIO_ERROR_NONE;
    _TagFile_pData->eAction = TAG_ACTION_DELETE;
    _TagFile_pData->eSubAction = TAG_SUBACTION_DELETE;
    eError = SFIODeleteStart(pFilename, eDevice, eSort);
    return _TagFileConvertSFIOError(eError);
}

// Opens the file a descriptor names again. It fails if the file's records have changed since the close
// that filled in the descriptor.
TagErrorE TagFileReopenStart(TagFileDescriptorT* pDescriptor) {
    memcpy(&_TagFile_pData->FileDesc, pDescriptor, sizeof(TagFileDescriptorT));
    return _TagFileOpenStart(pDescriptor->SFIODesc.aSharedName, pDescriptor->SFIODesc.eDevice,
                             SFIO_SORT_INVALID, TAG_ACTION_REOPEN);
}

TagErrorE TagFileOpenStart(const char* pFilename, SFIODeviceE eDevice, SFIOSortE eSort) {
    return _TagFileOpenStart(pFilename, eDevice, eSort, TAG_ACTION_OPEN);
}

// Starts closing the file and stores its map's checksum in the descriptor, for a later reopen.
TagErrorE TagFileCloseStart(TagFileDescriptorT* pDescriptor) {
    SFIOErrorE eError = SFIO_ERROR_NONE;
    _TagFileCalculateFileID(&pDescriptor->FileID);
    _TagFile_pData->Map.uNumTags = 0;
    _TagFile_pData->Map.iEOF = 0;
    _TagFile_pData->eAction = TAG_ACTION_CLOSE;
    _TagFile_pData->eSubAction = TAG_SUBACTION_CLOSE;
    eError = SFIOCloseStart(&pDescriptor->SFIODesc);
    return _TagFileConvertSFIOError(eError);
}

// Starts writing a record over the uOccurence'th one with this tag, or as a new one at the end of the
// file. pBuffer comes from TagFileAlloc.
TagErrorE TagFileWriteStart(TagFileDescriptorT* pDescriptor, TagT Tag, u32 uOccurence, void* pBuffer,
                            u32 uNumBytes) {
    ChecksumResultT* pChecksum = NULL;
    TagErrorE eError = TAG_ERROR_NONE;
    SFIOErrorE eSFIOError = SFIO_ERROR_NONE;
    _TagFileMapElementT* pTag = NULL;
    int iOffset = 0;
    _TagFile_pData->eAction = TAG_ACTION_WRITE;
    _TagFile_pData->eSubAction = TAG_SUBACTION_SEEK;
    memcpy(&_TagFile_pData->FileDesc, pDescriptor, sizeof(TagFileDescriptorT));
    _TagFile_pData->Tag = Tag;
    _TagFile_pData->pBuffer = pBuffer;
    _TagFile_pData->uNumBytes = uNumBytes;
    pTag = _TagFileLocateTag(Tag, uOccurence);
    eError = _TagFileCalculateChecksum(_TagFile_pData->pBuffer, _TagFile_pData->uNumBytes, &pChecksum);
    if (eError != TAG_ERROR_NONE) {
        return eError;
    }
    memcpy(&_TagFile_pData->TagChecksum, pChecksum->pChecksum, sizeof(SFIOSignatureT));
    if (pTag == NULL) {
        iOffset = _TagFile_pData->Map.iEOF;
        _TagFileAddTagToMap(Tag, _TagFile_pData->uNumBytes, &_TagFile_pData->TagChecksum);
    } else {
        iOffset = pTag->iOffset;
        _TagFileUpdateTag(Tag, uOccurence, &_TagFile_pData->TagChecksum);
    }
    eSFIOError = SFIOSeekStart(&pDescriptor->SFIODesc, iOffset, SFIO_SEEK_SET);
    return _TagFileConvertSFIOError(eSFIOError);
}

// Starts reading the uOccurence'th record with this tag, which must be uNumBytes long.
TagErrorE TagFileReadStart(TagFileDescriptorT* pDescriptor, TagT Tag, u32 uOccurence, void* pBuffer,
                           u32 uNumBytes) {
    SFIOErrorE eSFIOError = SFIO_ERROR_NONE;
    _TagFileMapElementT* pTag = NULL;
    int iOffset = 0;
    _TagFile_pData->eAction = TAG_ACTION_READ;
    _TagFile_pData->eSubAction = TAG_SUBACTION_SEEK;
    memcpy(&_TagFile_pData->FileDesc, pDescriptor, sizeof(TagFileDescriptorT));
    _TagFile_pData->Tag = Tag;
    _TagFile_pData->pBuffer = pBuffer;
    _TagFile_pData->uNumBytes = uNumBytes;
    pTag = _TagFileLocateTag(Tag, uOccurence);
    if (pTag == NULL) {
        return TAG_ERROR_TAGNOTFOUND;
    }
    if (uNumBytes != pTag->uDataNumBytes) {
        return TAG_ERROR_SFIO_RESULTOUTOFRANGE;
    }
    iOffset = pTag->iOffset;
    _TagFile_pData->iLastOffset = iOffset;
    eSFIOError = SFIOSeekStart(&pDescriptor->SFIODesc, iOffset, SFIO_SEEK_SET);
    return _TagFileConvertSFIOError(eSFIOError);
}

// The number of records with this tag.
TagErrorE TagFileGetNumber(TagFileDescriptorT* pDescriptor, TagT Tag, u32* pOccurence) {
    _TagFileMapElementT* pCursor;
    _TagFileMapElementT* pFirst;
    _TagFileMapElementT* pLast;
    if (!TagFileIsInitialized()) {
        return TAG_ERROR_NOTINITIALIZED;
    }
    if (pDescriptor == NULL) {
        return TAG_ERROR_INVALIDPARAMETERS;
    }
    if (pOccurence == NULL) {
        return TAG_ERROR_INVALIDPARAMETERS;
    }
#line 2308
    SFIO_ASSERT(NULL != _TagFile_pData->Map.pList);
    *pOccurence = 0;
    pFirst = _TagFile_pData->Map.pList;
    pLast = _TagFile_pData->Map.pList + _TagFile_pData->Map.uNumTags;
    for (pCursor = pFirst; pCursor < pLast; pCursor++) {
        if (Tag == pCursor->Tag) {
            (*pOccurence)++;
        }
    }
    return TAG_ERROR_NONE;
}

// The data size of the uOccurence'th record with this tag.
TagErrorE TagFileGetTagSize(TagFileDescriptorT* pDescriptor, TagT Tag, u32 uOccurence, u32* pNumBytes) {
    TagErrorE eError = TAG_ERROR_NONE;
    _TagFileMapElementT* pTag;
    if (!TagFileIsInitialized()) {
        return TAG_ERROR_NOTINITIALIZED;
    }
    if (pDescriptor == NULL) {
        return TAG_ERROR_INVALIDPARAMETERS;
    }
    if (pNumBytes == NULL) {
        return TAG_ERROR_INVALIDPARAMETERS;
    }
#line 2379
    SFIO_ASSERT(NULL != _TagFile_pData->Map.pList);
    *pNumBytes = 0;
    pTag = _TagFileLocateTag(Tag, uOccurence);
    if (pTag != NULL) {
        *pNumBytes = pTag->uDataNumBytes;
    } else {
        eError = TAG_ERROR_TAGNOTFOUND;
    }
    return eError;
}

// Copies out the descriptor of the open file.
TagErrorE TagFileGetStorageMediaInfo(TagFileDescriptorT* pDescriptor) {
    if (pDescriptor == NULL) {
        return TAG_ERROR_INVALIDPARAMETERS;
    }
    memcpy(pDescriptor, &_TagFile_pData->FileDesc, sizeof(TagFileDescriptorT));
    return TAG_ERROR_NONE;
}

// Moves the running action on: when the file library's step is over, starts the action's next one. *pResult
// is the data's size after a read or a write.
TagErrorE TagFileProcess(SFIOProcessE* pProcess, int* pResult) {
    TagErrorE eError = TAG_ERROR_NONE;
    SFIOErrorE eSFIOError = SFIO_ERROR_NONE;
    CryptErrorE eCryptError = CRYPT_ERROR_NONE;
    TagBufferT* pReservedBuffer;
    if (!TagFileIsInitialized()) {
        return TAG_ERROR_NOTINITIALIZED;
    }
    if (pProcess == NULL) {
        return TAG_ERROR_INVALIDPARAMETERS;
    }
    if (pResult == NULL) {
        return TAG_ERROR_INVALIDPARAMETERS;
    }
    eSFIOError = SFIOProcess(pProcess, pResult);
    if (*pProcess == SFIO_PROCESS_NONE && _TagFile_pData->eAction != TAG_ACTION_NONE) {
        return TAG_ERROR_DIDNOTTERMINATE;
    }
    if (*pProcess == SFIO_PROCESS_COMPLETE) {
        if (eSFIOError != SFIO_ERROR_NONE && _TagFile_pData->eAction != TAG_ACTION_OPEN &&
            _TagFile_pData->eAction != TAG_ACTION_REOPEN) {
            return _TagFileConvertSFIOError(eSFIOError);
        }
        if (_TagFile_pData->eAction == TAG_ACTION_CREATE && eSFIOError == SFIO_ERROR_NONE) {
            _TagFile_pData->bJustCreated = TRUE;
        }
        if (_TagFile_pData->eAction != TAG_ACTION_CREATE && _TagFile_pData->eAction != TAG_ACTION_OPEN) {
            _TagFile_pData->bJustCreated = FALSE;
        }
        if (_TagFile_pData->eAction == TAG_ACTION_WRITE) {
            if (_TagFile_pData->eSubAction == TAG_SUBACTION_SEEK) {
                *pProcess = SFIO_PROCESS_CONTINUE;
                return _TagFileWriteData();
            } else if (_TagFile_pData->eSubAction == TAG_SUBACTION_WRITEDATA) {
                pReservedBuffer = _TagFileGetReservedArea(_TagFile_pData->pBuffer, FALSE);
                _TagFileDestroyTag(pReservedBuffer);
                if (_TagFileCalculatePaddedBufferSize(_TagFile_pData->uNumBytes, TAG_MODE_WRITE) ==
                    *pResult) {
                    *pResult = _TagFile_pData->uNumBytes;
                } else {
                    return TAG_ERROR_SFIO_RESULTOUTOFRANGE;
                }
                eCryptError = _TagFileDecrypt(_TagFile_pData->pBuffer, _TagFile_pData->uNumBytes);
                if (eCryptError != CRYPT_ERROR_NONE) {
                    return _TagFileConvertCryptError(eCryptError);
                }
            } else {
#line 2616
                SFIO_ASSERT(0);
            }
        }
        if (_TagFile_pData->eAction == TAG_ACTION_READ) {
            if (_TagFile_pData->eSubAction == TAG_SUBACTION_SEEK) {
                *pProcess = SFIO_PROCESS_CONTINUE;
                return _TagFileReadData();
            } else if (_TagFile_pData->eSubAction == TAG_SUBACTION_READDATA) {
                pReservedBuffer = _TagFileGetReservedArea(_TagFile_pData->pBuffer, FALSE);
                if (_TagFileCalculatePaddedBufferSize(_TagFile_pData->uNumBytes, TAG_MODE_READ) == *pResult) {
                    *pResult = _TagFile_pData->uNumBytes;
                    eError = _TagFileValidateData();
                } else {
                    eError = TAG_ERROR_SFIO_RESULTOUTOFRANGE;
                }
                _TagFileDestroyTag(pReservedBuffer);
                return eError;
            } else {
#line 2670
                SFIO_ASSERT(0);
            }
        }
        if (_TagFile_pData->eAction == TAG_ACTION_OPEN || _TagFile_pData->eAction == TAG_ACTION_REOPEN) {
            if (_TagFile_pData->eSubAction == TAG_SUBACTION_OPEN) {
                if (eSFIOError != SFIO_ERROR_NONE) {
                    _TagFile_pData->bJustCreated = FALSE;
                    return _TagFileConvertSFIOError(eSFIOError);
                }
                eSFIOError = SFIOGetStorageMediaInfo(&_TagFile_pData->FileDesc.SFIODesc);
#line 2686
                SFIO_ASSERT(SFIO_ERROR_NONE == eSFIOError);
                *pProcess = SFIO_PROCESS_CONTINUE;
                return _TagFileParseInit();
            } else if (_TagFile_pData->eSubAction == TAG_SUBACTION_PARSEINIT) {
                if (eSFIOError != SFIO_ERROR_NONE) {
                    _TagFile_pData->bJustCreated = FALSE;
                    return _TagFileConvertSFIOError(eSFIOError);
                }
                if (_TagFile_pData->bJustCreated) {
                    _TagFile_pData->bJustCreated = FALSE;
                    *pProcess = SFIO_PROCESS_COMPLETE;
                    return TAG_ERROR_NONE;
                } else {
                    _TagFile_pData->bJustCreated = FALSE;
                    *pProcess = SFIO_PROCESS_CONTINUE;
                    return _TagFileParseTag();
                }
            } else if (_TagFile_pData->eSubAction == TAG_SUBACTION_READTAG) {
                if (eSFIOError != SFIO_ERROR_NONE && eSFIOError != SFIO_ERROR_RESULTOUTOFRANGE) {
                    _TagFile_pData->bJustCreated = FALSE;
                    return _TagFileConvertSFIOError(eSFIOError);
                }
                if (eSFIOError == SFIO_ERROR_RESULTOUTOFRANGE ||
                    _TagFile_pData->Map.uNumTags == _TagFile_pData->Map.uMaxTags) {
                    *pProcess = SFIO_PROCESS_COMPLETE;
                    _TagFileDestroyTag(_TagFile_pData->pInternalBuffer);
                    _TagFileCalculateFileID(&_TagFile_pData->FileID);
                    if (_TagFile_pData->eAction == TAG_ACTION_REOPEN) {
                        if (memcmp(&_TagFile_pData->FileID, &_TagFile_pData->FileDesc.FileID,
                                   sizeof(SFIOSignatureT)) == 0) {
                            return TAG_ERROR_NONE;
                        } else {
                            return TAG_ERROR_IDMISMATCH;
                        }
                    }
                    return TAG_ERROR_NONE;
                } else {
                    *pProcess = SFIO_PROCESS_CONTINUE;
                    return _TagFileSkipData();
                }
            } else if (TAG_SUBACTION_SKIPDATA) {
                if (eSFIOError != SFIO_ERROR_NONE) {
                    return _TagFileConvertSFIOError(eSFIOError);
                }
                *pProcess = SFIO_PROCESS_CONTINUE;
                return _TagFileParseTag();
            } else {
#line 2778
                SFIO_ASSERT(0);
            }
        }
        if (*pProcess == SFIO_PROCESS_COMPLETE) {
            _TagFile_pData->eAction = TAG_ACTION_NONE;
            _TagFile_pData->eSubAction = TAG_SUBACTION_NONE;
        }
    }
    return _TagFileConvertSFIOError(eSFIOError);
}

// Sets the icon and comment a new file is created with.
TagErrorE TagFileSetSystemData(SFIOSystemDataT* pData) {
    SFIOErrorE eError = SFIO_ERROR_NONE;
    if (!TagFileIsInitialized()) {
        return TAG_ERROR_NOTINITIALIZED;
    }
    eError = SFIOSetSystemData(pData);
    return _TagFileConvertSFIOError(eError);
}

// Allocates a buffer for a record's data, with the header space in front of it and whole blocks in all.
TagErrorE TagFileAlloc(void** pMem, u32 uID, u32 uSize, TagModeE eMode) {
    u32 uAlignAddr = TAG_ALIGN_ADDR;
    u32 uAlignSize = SFIO_BLOCK_SIZE;
    u32 uTotal;
    _TagFileGetAlignementConstraints(eMode, &uAlignAddr, &uAlignSize);
    uTotal = _TagFileCalculatePaddedBufferSize(uSize, eMode);
    if (pMem == NULL) {
        return TAG_ERROR_INVALIDPARAMETERS;
    }
#line 2917
    *pMem = TibExtMemAlloc(uID, uTotal, uAlignAddr, __FILE__, __LINE__);
    if (*pMem != NULL) {
        memset(*pMem, 0, uTotal);
        memcpy(*pMem, TAG_SENTINEL, TAG_BUFFERSIZE);
        *pMem = (u8*)*pMem + TAG_BUFFERSIZE;
        return TAG_ERROR_NONE;
    } else {
        return TAG_ERROR_OUTOFMEMORY;
    }
    return TAG_ERROR_INTERNAL;
}

TagErrorE TagFileFree(void* pMem, u32 uID, u32 uSize, TagModeE eMode) {
    u32 uAlignAddr = TAG_ALIGN_ADDR;
    u32 uAlignSize = SFIO_BLOCK_SIZE;
    u32 uTotal;
    _TagFileGetAlignementConstraints(eMode, &uAlignAddr, &uAlignSize);
    uTotal = _TagFileCalculatePaddedBufferSize(uSize, eMode);
    if (pMem == NULL) {
        return TAG_ERROR_INVALIDPARAMETERS;
    }
    if (uTotal >= 0) {
        pMem = (u8*)pMem - TAG_BUFFERSIZE;
        TibExtMemFree(uID, pMem, uTotal, uAlignAddr);
        pMem = NULL;
        return TAG_ERROR_NONE;
    } else {
        return TAG_ERROR_INVALIDPARAMETERS;
    }
    return TAG_ERROR_INTERNAL;
}

// The size a record with this much data takes in the file.
TagErrorE TagFileCalculateDataSize(u32 uDataSize, u32* pFinalSize) {
    if (pFinalSize == NULL) {
        return TAG_ERROR_INVALIDPARAMETERS;
    }
    *pFinalSize = _TagFileCalculatePaddedBufferSize(uDataSize, TAG_MODE_WRITE);
    return TAG_ERROR_NONE;
}
