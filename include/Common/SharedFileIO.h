#ifndef COMMON_SHAREDFILEIO_H
#define COMMON_SHAREDFILEIO_H

// EA shared file library (memory-card save system).

#include "game_types.h"
#include "platform.h"

typedef u8             BOOL;   // byte-sized: SFIOIsInitialized() is truncated to 8 bits after use
#define TRUE  1
#define FALSE 0

// A save device: a memory card.
typedef enum SFIODeviceE {
    SFIO_DEVICE_INVALID = -1,
    SFIO_DEVICE_FIRST = 0,
    SFIO_DEVICE_LAST = 1
} SFIODeviceE;
#define SFIO_DEVICE_MASK(e) ((u16)(1 << (u16)(e)))

// What the library's functions return, and what its callbacks leave as their error.
typedef enum SFIOErrorE {
    SFIO_ERROR_NONE = 0,
    SFIO_ERROR_INITIALIZED = 1,
    SFIO_ERROR_NOTINITIALIZED = 2,
    SFIO_ERROR_NODEVICE = 3,
    SFIO_ERROR_NOFILE = 4,
    SFIO_ERROR_FILEINUSE = 5,
    SFIO_ERROR_NOTEMPTY = 6,
    SFIO_ERROR_OUTOFMEMORY = 7,
    SFIO_ERROR_FILEALREADYEXISTS = 8,
    SFIO_ERROR_INVALIDDEVICE = 9,
    SFIO_ERROR_RESULTOUTOFRANGE = 10,
    SFIO_ERROR_UNSUPPORTEDDEVICE = 11,
    SFIO_ERROR_INVALIDPARAMETERS = 12,
    SFIO_ERROR_INVALIDCALL = 13,
    SFIO_ERROR_NOTENOUGHSPACE = 14,
    SFIO_ERROR_DIDNOTTERMINATE = 15,
    SFIO_ERROR_UNEXPECTEDERROR = 16,
    SFIO_ERROR_UNKNOWN = 17,
    SFIO_ERROR_INTERNAL = 18
} SFIOErrorE;

// Where an operation has got to.
typedef enum SFIOProcessE {
    SFIO_PROCESS_NONE = 0,
    SFIO_PROCESS_CONTINUE = 1,      // call the update again
    SFIO_PROCESS_COMPLETE = 2
} SFIOProcessE;

// What a seek's offset counts from.
typedef enum SFIOSeekE {
    SFIO_SEEK_SET = 0,              // the start: of the save data in SFIOSeek, of the file in the callback
    SFIO_SEEK_CUR = 1               // the current position
} SFIOSeekE;

// The libraries' asserts, in TibExt.c: the handler does nothing.
void TibExtDebugBreak(const char* strFile, u32 uLine, const char* strValue, const char* strComment);
#define SFIO_ASSERT(cond) { u8 bSkip = 0; if (!((cond) | bSkip)) TibExtDebugBreak(__FILE__, __LINE__, #cond, 0); }

// What the host describes a save with (SFIOSetDescriptor). On the GameCube every save file starts
// with one card block holding the banner, icon and comment, followed by the data.
typedef struct {
    void* pHeader;           // 0x00  the header block's image; 32-byte aligned (fn_80173024)
    u32   uFirstPartSize;    // 0x04  \ the header block's two parts; together exactly one
    u32   uSecondPartSize;   // 0x08  / 8 KiB card block (fn_80173024)
    u32   uDataSize;         // 0x0C  the save data after the header block
} SFIODescriptor;

// An open save, as the caller keeps it between calls (SFIOGetSessionInfo hands it out; SFIOEnd,
// SFIOSeek, SFIORead and SFIOWrite take it back). 0x44 bytes.
typedef struct {
    int   uHandle;           // 0x00  result of the last mount/open; passed to the device layer
    int   eDevice;           // 0x04  current device index (read as a short by SFIONextDeviceFromMask)
    char  szDirName[1];      // 0x08  the save's directory: always empty on the GameCube (fn_80171744)
    char  szFileName[0x20];  // 0x09  the save's file name on the device (fn_80171744)
    char  szName[0x1B];      // 0x29  the name the host asked for
} SFIOSession;
LAYOUT_ASSERT(SFIOSession, 0x44);

// Library state (allocated by SFIOInit).
typedef struct {
    int   eState;            // 0x00  3 or 6 = idle/ready; 0xB/0xC/0xD = operation in progress
    u32   eOperation;        // 0x04  which asynchronous step is running
    int   eLastError;        // 0x08
    SFIOSession Session;     // 0x0C
    int   uSearchDirection;  // 0x50  passed to SFIONextDeviceFromMask
    int   uExpectedResult;   // 0x54  what the running seek, read or write should give: the position or the
                             //       size
} SFIOData;

// The platform functions the game passes to SFIOInit (SharedFileIOCallbacks.c's). Each one runs an
// operation and returns nothing; ProcessCallback then gives the operation's error and result.
typedef struct SFIOCallbacksT {
    void (*FindCallback)(const char* pSavename, SFIODeviceE eDevice);   // 0x00  result: 1 found, 0 not
    void (*FreeSpaceCallback)(SFIODeviceE eDevice);                     // 0x04  result: free bytes
    void (*FreeEntryCallback)(SFIODeviceE eDevice);                     // 0x08  result: free entries
    void (*MountCallback)(SFIODeviceE eDevice);                         // 0x0C
    void (*UnMountCallback)(SFIODeviceE eDevice);                       // 0x10
    void (*OpenCallback)(const char* pPath, const char* pFilename, SFIODeviceE eDevice,
                         u32 uMode);                                    // 0x14  result: the handle
    void (*CloseCallback)(int iHandle);                                 // 0x18
    void (*CreateCallback)(const char* pSavename, u32 uSize, SFIODeviceE eDevice);          // 0x1C
    void (*DeleteCallback)(const char* pPath, const char* pFilename, SFIODeviceE eDevice);  // 0x20
    void (*DestroyCallback)(const char* pSavename, SFIODeviceE eDevice);                    // 0x24
    void (*ReadCallback)(int iHandle, void* pBuffer, u32 uNumBytes);    // 0x28  result: the bytes asked for
    void (*WriteCallback)(int iHandle, void* pBuffer, u32 uNumBytes);   // 0x2C  result: the same, or 0
    void (*SeekCallback)(int iHandle, int iOffset, SFIOSeekE eSeek);    // 0x30
    void (*FlushCallback)(int iHandle);                                 // 0x34
    void (*SetAttrCallback)(int iHandle, u32 uAttr);                    // 0x38
    SFIOErrorE (*ProcessCallback)(SFIOProcessE* pProcess, int* pResult);// 0x3C
    void (*GetFileCallback)(char* pFilename);                           // 0x40
} SFIOCallbacksT;
LAYOUT_ASSERT(SFIOCallbacksT, 0x44);

// Platform-layer state, 0x6C bytes, allocated by SFIOInit.
typedef struct {
    u16            uAvailableMask;   // 0x00
    u8             unk2[2];
    SFIOCallbacksT fn;               // 0x04
    SFIOErrorE (**pContinueTable)(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult);
                                     // 0x48  -> gSFIOContinueTable
    SFIOErrorE (**pValidateTable)(SFIOErrorE eError, int uProcess, int uResult);
                                     // 0x4C  -> gSFIOValidateTable
    SFIODescriptor desc;             // 0x50  copied in by SFIOSetDescriptor
    u32            uFileSize;        // 0x60  the save file's size on the device (fn_80172D7C)
    u32            uNumFiles;        // 0x64  directory entries a save needs (fn_80172D7C)
    void*          pAllocator;       // 0x68
} SFIODevice;

extern SFIOData*   _SFIO_pData;
extern SFIODevice* _SFIO_pDevice;
// Dispatch tables: the continuation table is indexed by eState, the error-validation
// table by eOperation.
extern SFIOErrorE (*gSFIOContinueTable[14])(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult);
extern SFIOErrorE (*gSFIOValidateTable[30])(SFIOErrorE eError, int uProcess, int uResult);

// A checksum's result: its size in bytes and where its bytes are.
typedef struct ChecksumResult_t {
    u32 uSize;          // 0x00  4 for CRC32
    u8* pChecksum;      // 0x04
} ChecksumResultT;

// What a checksum's functions return.
typedef enum {
    CHECKSUM_ERROR_NONE = 0,
    CHECKSUM_ERROR_OUTOFMEMORY = 1,         // Init could not allocate its table
    CHECKSUM_ERROR_INVALIDPARAMETERS = 2,   // a null buffer or result pointer
    CHECKSUM_ERROR_INITIALIZED = 5,         // Init on a checksum already initialised
    CHECKSUM_ERROR_NOTINITIALIZED = 6       // before Init, or after Shutdown
} ChecksumErrorE;

// A checksum's functions, as ChecksumCRC32QueryType hands them out. Start begins a new checksum,
// Calculate adds a buffer to it and Stop gives the result.
typedef struct ChecksumType_t {
    ChecksumErrorE (*Init)(void* pAllocator);
    ChecksumErrorE (*Shutdown)(void);
    BOOL (*IsInitialized)(void);
    ChecksumErrorE (*Start)(void);
    ChecksumErrorE (*Calculate)(const u8* pBuffer, u32 uLength);
    ChecksumErrorE (*Stop)(ChecksumResultT** ppResult);
    ChecksumErrorE (*GetSize)(u32* pSize);
} ChecksumTypeT;

#define CHECKSUMCRC32_NUM_ENTRIES 256   // the lookup table: one entry per byte value
#define CHECKSUMCRC32_SIZE 4            // a CRC32's size in bytes

// The CRC32's state: its lookup table and the checksum being worked out.
typedef struct CheckSumCRC32Info_t {
    u32*            pLookupTable;   // 0x00  allocated by Init, freed by Shutdown; NULL when not initialised
    ChecksumResultT Result;         // 0x04  what Stop hands back
    u32             uCRC;           // 0x0C  the running CRC: 0xFFFFFFFF at Start; Stop hands back its inverse
    void*           pAllocator;     // 0x10  the allocator the table came from
} CheckSumCRC32InfoT;
LAYOUT_ASSERT(CheckSumCRC32InfoT, 0x14);

const ChecksumTypeT* ChecksumCRC32QueryType(void);

// SharedFileIO.c: what TagFile.c calls.
SFIOErrorE SFIOInit(int* pDevices, const SFIOCallbacksT* pFuncs, void* pAllocator);
SFIOErrorE SFIOShutdown(void);
SFIOErrorE SFIOGetSessionInfo(SFIOSession* pOut);
SFIOErrorE fn_8016FBB8_DeleteStart(const char* pName, int eDevice, int uSearchDirection);
SFIOErrorE SFIOCreateStart(const char* pName, int eDevice, int uSearchDirection);
SFIOErrorE fn_8017009C_OpenStart(const char* pName, int eDevice, int uSearchDirection);
SFIOErrorE SFIOEnd(SFIOSession* pSession);
SFIOErrorE SFIOSeek(SFIOSession* pSession, u32 uOffset, SFIOSeekE eSeek);
SFIOErrorE SFIORead(SFIOSession* pSession, void* pBuffer, u32 uSize);
SFIOErrorE SFIOWrite(SFIOSession* pSession, void* pBuffer, u32 uSize);
SFIOErrorE SFIOUpdate(SFIOProcessE* pProcess, int* pResult);
SFIOErrorE SFIOSetDescriptor(SFIODescriptor* pDescriptor);
void SFIOGetSignatureMethod(const ChecksumTypeT** ppInterface);

// SharedFileIO.c: what EASBStorage.c calls.
int  fn_8016CFF8_SetSaveDescriptor(void* pHeader);
void fn_8017124C(SFIODescriptor* pDescriptor, u32* pSize, u32* pEntries);

// SharedFileIO.c: shared with the platform layer.
BOOL SFIOIsInitialized(void);
SFIOErrorE SFIOGetLastError(void);
void SFIOSetLastError(SFIOErrorE eError);
BOOL SFIOValidateFilename(const char* pFilename);
int  SFIONextDeviceFromMask(u16 uDeviceMask, int uDirection);
SFIOErrorE fn_8016DA84_StartUnmount(int eDevice, SFIOProcessE* pProcess);
SFIOErrorE SFIOStartOp18(int* pHandle, SFIOProcessE* pProcess);
SFIOErrorE SFIOStartOp19(int* pHandle, SFIOProcessE* pProcess);

// The GameCube platform layer (NGC/SharedFileIO/llSharedFileIO.c), called by SharedFileIO.c.
void fn_80171308(int eDevice, u8* pDeviceInfo);
char* fn_801715B8(char* pSearchName, SFIODescriptor* pSysData, const char* pFilename);
void fn_80171744(char* pDirName, char* pFileName, SFIODescriptor* pSysData, const char* pSharedName);
SFIOErrorE fn_80171E94(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult);
SFIOErrorE fn_801727C8(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult);
BOOL fn_80172D54(const char* pFilename);
void fn_80172D7C(SFIODescriptor* pData, u32* pSize, u32* pEntries);
void llSFIOGetSignatureMethod(const ChecksumTypeT** ppInterface);
void fn_80172FA4(BOOL bEnable);
u32  fn_80173000(void);
SFIOErrorE fn_80173024(SFIODescriptor* pDescriptor);

// TagFile.c, called by SharedFileIO.c.
int  TagFile_SetDescriptor(SFIODescriptor* pDescriptor);

#endif
