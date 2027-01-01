#ifndef COMMON_SHAREDFILEIO_H
#define COMMON_SHAREDFILEIO_H

// EA shared file library (memory-card save system). Names with the SFIO prefix and Hungarian
// notation come from assert strings in the binary; everything else is ours.

#include "game_types.h"
#include "platform.h"

typedef u8             BOOL;   // byte-sized: SFIOIsInitialized() is truncated to 8 bits after use
#define TRUE  1
#define FALSE 0

enum {
    SFIO_DEVICE_FIRST = 0,
    SFIO_DEVICE_LAST = 1,
    SFIO_DEVICE_INVALID = -1
};
#define SFIO_DEVICE_MASK(e) ((u16)(1 << (u16)(e)))

// Retail build: the assert handler is a 4-byte stub, but every call site survives.
extern void TibExt_AssertHandler(const char* pFile, int uLine, const char* pExpr, int unused);
#define SFIO_ASSERT(cond) { u8 bSkip = 0; if (!((cond) | bSkip)) TibExt_AssertHandler(__FILE__, __LINE__, #cond, 0); }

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

// Library state (allocated by SFIOInit). Fields are named as they are learned.
typedef struct {
    int   eState;            // 0x00  3 or 6 = idle/ready; 0xB/0xC/0xD = operation in progress
    u32   eOperation;        // 0x04  which asynchronous step is running (unsigned: switch uses cmplwi)
    int   eLastError;        // 0x08
    SFIOSession Session;     // 0x0C
    int   uSearchDirection;  // 0x50  passed to SFIONextDeviceFromMask
    int   uExpectedResult;   // 0x54  what the running seek, read or write should give: the position or the
                             //       size
} SFIOData;

// The 17 platform functions the host passes to SFIOInit (TibExt.c's on GameCube). Each one starts
// an operation and returns nothing; ProcessCallback then gives the operation's error and result.
typedef struct {
    void (*FindCallback)(char* pSearchName, int eDevice);               // 0x04 in SFIODevice
    void (*FreeSpaceCallback)(int eDevice);                             // 0x08  result: free space
    void (*FreeEntryCallback)(int eDevice);                             // 0x0C  result: free entries
    void (*MountCallback)(int eDevice);                                 // 0x10
    void (*UnMountCallback)(int eDevice);                               // 0x14
    void (*OpenCallback)(const char* pDirName, char* pFileName, int eDevice, u32 uFlags); // 0x18
    void (*CloseCallback)(int uHandle);                                 // 0x1C
    void (*CreateCallback)(char* pFileName, u32 uSize, int eDevice);    // 0x20
    void (*DeleteCallback)(char* pDirName, char* pFileName, int eDevice); // 0x24
    void (*DestroyCallback)(char* pDirName, int eDevice);               // 0x28
    void (*ReadCallback)(int uHandle, void* pBuffer, u32 uSize);        // 0x2C
    void (*WriteCallback)(int uHandle, void* pBuffer, u32 uSize);       // 0x30
    void (*SeekCallback)(int uHandle, u32 uOffset, u32 uWhence);        // 0x34
    void (*FlushCallback)(int uHandle);                                 // 0x38
    void (*SetAttrCallback)(int uHandle, u32 uValue);                   // 0x3C
    int  (*ProcessCallback)(int* pProcess, int* pResult);               // 0x40
    void (*GetFileCallback)(char* pFileName);                           // 0x44
} SFIOFuncTable;

// Platform-layer state, 0x6C bytes, allocated by SFIOInit.
typedef struct {
    u16            uAvailableMask;   // 0x00
    u8             unk2[2];
    SFIOFuncTable  fn;               // 0x04 .. 0x47 (17 entries)
    void*          pContinueTable;   // 0x48  -> gSFIOContinueTable
    void*          pValidateTable;   // 0x4C  -> gSFIOValidateTable
    SFIODescriptor desc;             // 0x50  copied in by SFIOSetDescriptor
    u32            uFileSize;        // 0x60  the save file's size on the device (fn_80172D7C)
    u32            uNumFiles;        // 0x64  directory entries a save needs (fn_80172D7C)
    void*          pAllocator;       // 0x68
} SFIODevice;

extern SFIOData*   _SFIO_pData;
extern SFIODevice* _SFIO_pDevice;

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

// ChecksumCRC32.c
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
int  SFIOInit(int* pDevices, const SFIOFuncTable* pFuncs, void* pAllocator);
int  SFIOShutdown(void);
int  SFIOGetSessionInfo(SFIOSession* pOut);
int  fn_8016FBB8_DeleteStart(const char* pName, int eDevice, int uSearchDirection);
int  SFIOCreateStart(const char* pName, int eDevice, int uSearchDirection);
int  fn_8017009C_OpenStart(const char* pName, int eDevice, int uSearchDirection);
int  SFIOEnd(SFIOSession* pSession);
int  SFIOSeek(SFIOSession* pSession, u32 uOffset, u32 uWhence);
int  SFIORead(SFIOSession* pSession, void* pBuffer, u32 uSize);
int  SFIOWrite(SFIOSession* pSession, void* pBuffer, u32 uSize);
int  SFIOUpdate(int* pProcess, int* pResult);
int  SFIOSetDescriptor(SFIODescriptor* pDescriptor);
void SFIOGetSignatureMethod(const ChecksumTypeT** ppInterface);

// SharedFileIO.c: what EASBStorage.c calls.
int  fn_8016CFF8_SetSaveDescriptor(void* pHeader);
void fn_8017124C(SFIODescriptor* pDescriptor, u32* pSize, u32* pEntries);

// SharedFileIO.c: shared with the platform layer.
BOOL SFIOIsInitialized(void);
int  SFIOGetLastError(void);
void SFIOSetLastError(int eError);
BOOL SFIOValidateFilename(const char* pFilename);
int  SFIONextDeviceFromMask(u16 uDeviceMask, int uDirection);
int  fn_8016DA84_StartUnmount(int eDevice, int* pProcess);
int  SFIOStartOp18(int* pHandle, int* pProcess);
int  SFIOStartOp19(int* pHandle, int* pProcess);

// The GameCube platform layer (NGC/SharedFileIO/llSharedFileIO.c), called by SharedFileIO.c.
void fn_80171308(int eDevice, u8* pDeviceInfo);
char* fn_801715B8(char* pSearchName, SFIODescriptor* pSysData, const char* pFilename);
void fn_80171744(char* pDirName, char* pFileName, SFIODescriptor* pSysData, const char* pSharedName);
int  fn_80171E94(int eError, int* pProcess, int* pResult);
int  fn_801727C8(int eError, int* pProcess, int* pResult);
BOOL fn_80172D54(const char* pFilename);
void fn_80172D7C(SFIODescriptor* pData, u32* pSize, u32* pEntries);
void llSFIOGetSignatureMethod(const ChecksumTypeT** ppInterface);
void fn_80172FA4(BOOL bEnable);
u32  fn_80173000(void);
int  fn_80173024(SFIODescriptor* pDescriptor);

// TagFile.c, called by SharedFileIO.c.
int  TagFile_SetDescriptor(SFIODescriptor* pDescriptor);

#endif
