#ifndef COMMON_TAGFILE_H
#define COMMON_TAGFILE_H

// EA shared file library: the tag file, the save-data container on top of SharedFileIO (TagFile.c).

#include "Common/SharedFileIO.h"

// What a cipher's functions return. A cipher's status is one of these too: a call made in the
// wrong state fails with the status itself.
typedef enum {
    CRYPT_ERROR_NONE = 0,
    CRYPT_ERROR_INVALIDPARAMETERS = 2,   // a null key or buffer, or a size of 0
    CRYPT_ERROR_INITIALIZED = 3,         // Init on a cipher already initialised
    CRYPT_ERROR_NOTINITIALIZED = 4,      // before Init, or after Shutdown
    CRYPT_ERROR_STARTED = 5,             // a key is set and back at its first byte (Start, Stop)
    CRYPT_ERROR_NOTSTARTED = 6,          // initialised, but no key set
    CRYPT_ERROR_ENCRYPTING = 7,          // the last call encrypted
    CRYPT_ERROR_DECRYPTING = 8           // the last call decrypted
} CryptErrorE;

// A cipher's functions, as CryptXORQueryType hands them out.
typedef struct CryptType_t {
    CryptErrorE (*Init)(u32 uMemID);
    CryptErrorE (*Shutdown)(void);
    u8 (*IsInitialized)(void);
    CryptErrorE (*Start)(const u8* pKey, u32 uKeySize);
    CryptErrorE (*Encrypt)(void* pBuffer, u32 uBufferSize);
    CryptErrorE (*Decrypt)(void* pBuffer, u32 uBufferSize);
    CryptErrorE (*Stop)(void);
} CryptTypeT;

typedef u32 TagT;             // a record's tag, four characters: 'HEAD'
typedef u32 SFIOSignatureT;   // a CRC32 as the file keeps it

// What a buffer is for, which decides its alignment and block size.
typedef enum TagModeE {
    TAG_MODE_ANY = 0,
    TAG_MODE_READ = 1,
    TAG_MODE_WRITE = 2,
    TAG_MODE_READWRITE = 3,
    TAG_MODE_NONEIO = 4       // never read from or written to a file
} TagModeE;

// What the tag file's functions return. The errors of the layers below have a range each: SharedFileIO's
// from 100, the cipher's from 200 and the checksum's from 300.
typedef enum TagErrorE {
    TAG_ERROR_NONE = 0,
    TAG_ERROR_INITIALIZED = 1,          // TagFileInit when the library is already up
    TAG_ERROR_NOTINITIALIZED = 2,
    TAG_ERROR_EOF = 3,
    TAG_ERROR_INVALIDPARAMETERS = 4,
    TAG_ERROR_TOOMANYTAGS = 5,          // the record map is full
    TAG_ERROR_OUTOFMEMORY = 6,
    TAG_ERROR_TAGNOTFOUND = 7,
    TAG_ERROR_DIDNOTTERMINATE = 8,      // the file library is idle but an action is still set
    TAG_ERROR_IDMISMATCH = 9,           // a reopened file's records are not the ones it was closed with
    TAG_ERROR_INVALIDCHECKSUM = 10,
    TAG_ERROR_INTERNAL = 11,

    TAG_ERROR_SFIOFIRST = 100,
    TAG_ERROR_SFIO_INITIALIZED = 101,
    TAG_ERROR_SFIO_NOTINITIALIZED = 102,
    TAG_ERROR_SFIO_NODEVICE = 103,
    TAG_ERROR_SFIO_NOFILE = 104,
    TAG_ERROR_SFIO_FILEINUSE = 105,
    TAG_ERROR_SFIO_NOTEMPTY = 106,
    TAG_ERROR_SFIO_OUTOFMEMORY = 107,
    TAG_ERROR_SFIO_FILEALREADYEXISTS = 108,
    TAG_ERROR_SFIO_INVALIDDEVICE = 109,
    TAG_ERROR_SFIO_RESULTOUTOFRANGE = 110,
    TAG_ERROR_SFIO_UNSUPPORTEDDEVICE = 111,
    TAG_ERROR_SFIO_INVALIDPARAMETERS = 112,
    TAG_ERROR_SFIO_INVALIDCALL = 113,
    TAG_ERROR_SFIO_NOTENOUGHSPACE = 114,
    TAG_ERROR_SFIO_DIDNOTTERMINATE = 115,
    TAG_ERROR_SFIO_UNEXPECTEDERROR = 116,
    TAG_ERROR_SFIO_UNKNOWN = 117,
    TAG_ERROR_SFIO_INTERNAL = 118,

    TAG_ERROR_CRYPTFIRST = 200,         // + a CryptErrorE

    TAG_ERROR_CHECKSUMFIRST = 300       // + a ChecksumErrorE
} TagErrorE;

// An open tag file, or the one to reopen.
typedef struct TagFileDescriptor_t {
    SFIOFileDescriptorT SFIODesc;       // 0x00
    SFIOSignatureT      FileID;         // 0x44  the map's checksum, written by TagFileCloseStart
} TagFileDescriptorT;
LAYOUT_ASSERT(TagFileDescriptorT, 0x48);

// What TagFileInit needs.
typedef struct TagFileParams_t {
    u32                      uMaxTags;      // 0x00  the most records a file can have
    SFIODeviceE*             pDeviceList;   // 0x04  the devices to use, ended by SFIO_DEVICE_INVALID
    const SFIOCallbacksT*    pCallbacks;    // 0x08
    const void*              pKey;          // 0x0C  the cipher's key
    u32                      uKeySize;      // 0x10
    const CryptTypeT*        pCrypt;        // 0x14  NULL: no cipher
    u32                      uMemID;        // 0x18  the heap to allocate from
} TagFileParamsT;

// CryptXOR.c
const CryptTypeT* CryptXORQueryType(void);

BOOL TagFileIsInitialized(void);
TagErrorE TagFileInit(const TagFileParamsT* pParams);
TagErrorE TagFileShutdown(void);
TagErrorE TagFileCreateStart(const char* pFilename, SFIODeviceE eDevice, SFIOSortE eSort);
TagErrorE TagFileDeleteStart(const char* pFilename, SFIODeviceE eDevice, SFIOSortE eSort);
TagErrorE TagFileReopenStart(TagFileDescriptorT* pDescriptor);
TagErrorE TagFileOpenStart(const char* pFilename, SFIODeviceE eDevice, SFIOSortE eSort);
TagErrorE TagFileCloseStart(TagFileDescriptorT* pDescriptor);
TagErrorE TagFileWriteStart(TagFileDescriptorT* pDescriptor, TagT Tag, u32 uOccurence, void* pBuffer,
                            u32 uNumBytes);
TagErrorE TagFileReadStart(TagFileDescriptorT* pDescriptor, TagT Tag, u32 uOccurence, void* pBuffer,
                           u32 uNumBytes);
TagErrorE TagFileGetNumber(TagFileDescriptorT* pDescriptor, TagT Tag, u32* pOccurence);
TagErrorE TagFileGetTagSize(TagFileDescriptorT* pDescriptor, TagT Tag, u32 uOccurence, u32* pNumBytes);
TagErrorE TagFileGetStorageMediaInfo(TagFileDescriptorT* pDescriptor);
TagErrorE TagFileProcess(SFIOProcessE* pProcess, int* pResult);
TagErrorE TagFileSetSystemData(SFIOSystemDataT* pData);
TagErrorE TagFileAlloc(void** pMem, u32 uID, u32 uSize, TagModeE eMode);
TagErrorE TagFileFree(void* pMem, u32 uID, u32 uSize, TagModeE eMode);
TagErrorE TagFileCalculateDataSize(u32 uDataSize, u32* pFinalSize);

#endif
