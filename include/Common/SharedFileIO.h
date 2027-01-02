#ifndef COMMON_SHAREDFILEIO_H
#define COMMON_SHAREDFILEIO_H

// EA shared file library (memory-card save system).

#include "game_types.h"
#include "platform.h"

typedef u8             BOOL;
#define TRUE  1
#define FALSE 0

// A save device: a memory card.
typedef enum SFIODeviceE {
    SFIO_DEVICE_INVALID = -1,
    SFIO_DEVICE_FIRST = 0,
    SFIO_DEVICE_LAST = 1,
    SFIO_DEVICE_MAX = 2,
    SFIO_DEVICE_ALL = 3             // both cards, in SFIOInit's list
} SFIODeviceE;
#define SFIO_DEVICE_MASK(e) ((u16)(1 << (u16)(e)))

// Where a device is.
typedef struct SFIODeviceInformation_t {
    u8 uPort;                       // the card slot: 0 is A, 1 is B
} SFIODeviceInformationT;

// The order in which a search goes over the devices.
typedef enum SFIOSortE {
    SFIO_SORT_INVALID = -1,
    SFIO_SORT_ASCENDING = 0,
    SFIO_SORT_DESCENDING = 1
} SFIOSortE;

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
    SFIO_SEEK_SET = 0,              // the start: of the save data (SFIOSeekStart) or the file (the callback)
    SFIO_SEEK_CUR = 1               // the current position
} SFIOSeekE;

// The libraries' asserts, in TibExt.c: the handler does nothing.
void TibExtDebugBreak(const char* strFile, u32 uLine, const char* strValue, const char* strComment);
#define SFIO_ASSERT(cond) { u8 bSkip = 0; if (!((cond) | bSkip)) TibExtDebugBreak(__FILE__, __LINE__, #cond, 0); }

// What an operation does, and on how many devices: it works on one, or goes over the available ones until
// one will do. The RECOVER actions close down after a failure.
typedef enum SFIOActionE {
    SFIO_ACTION_NONE = 0,
    SFIO_ACTION_CREATE_MULTIDEVICE = 1,
    SFIO_ACTION_DELETE_MULTIDEVICE = 2,
    SFIO_ACTION_OPEN_MULTIDEVICE = 3,
    SFIO_ACTION_CREATE_SINGLEDEVICE = 4,
    SFIO_ACTION_DELETE_SINGLEDEVICE = 5,
    SFIO_ACTION_OPEN_SINGLEDEVICE = 6,
    SFIO_ACTION_CLOSE = 7,
    SFIO_ACTION_SEEK = 8,
    SFIO_ACTION_WRITE = 9,
    SFIO_ACTION_READ = 10,
    SFIO_ACTION_RECOVER_FLUSH = 11,
    SFIO_ACTION_RECOVER_CLOSE = 12,
    SFIO_ACTION_RECOVER_UNMOUNT = 13,
    SFIO_ACTION_MAX = 14
} SFIOActionE;

// The steps of the actions, one platform call each. A GameCube save is a single file: the ICON steps write
// its header block and DELETEDATA deletes it.
typedef enum SFIOSubActionE {
    SFIO_SUBACTION_NONE = 0,
    SFIO_SUBACTION_MOUNT = 1,
    SFIO_SUBACTION_FIND = 2,
    SFIO_SUBACTION_GETFREESPACE = 3,
    SFIO_SUBACTION_GETFREEENTRY = 4,
    SFIO_SUBACTION_CREATE = 5,
    SFIO_SUBACTION_OPENICON = 6,
    SFIO_SUBACTION_WRITEICON = 7,
    SFIO_SUBACTION_FLUSHICON = 8,
    SFIO_SUBACTION_CLOSEICON = 9,
    SFIO_SUBACTION_OPENSYSTEM = 10,
    SFIO_SUBACTION_WRITESYSTEM = 11,
    SFIO_SUBACTION_FLUSHSYSTEM = 12,
    SFIO_SUBACTION_CLOSESYSTEM = 13,
    SFIO_SUBACTION_OPENDATA = 14,
    SFIO_SUBACTION_WRITEDATA = 15,
    SFIO_SUBACTION_FLUSHDATA = 16,
    SFIO_SUBACTION_CLOSEDATA = 17,
    SFIO_SUBACTION_DESTROY = 18,
    SFIO_SUBACTION_DELETESYSTEM = 19,
    SFIO_SUBACTION_DELETEICON = 20,
    SFIO_SUBACTION_DELETEDATA = 21,
    SFIO_SUBACTION_OPEN = 22,
    SFIO_SUBACTION_SETATTR = 23,
    SFIO_SUBACTION_FLUSH = 24,
    SFIO_SUBACTION_CLOSE = 25,
    SFIO_SUBACTION_UNMOUNT = 26,
    SFIO_SUBACTION_SEEK = 27,
    SFIO_SUBACTION_WRITE = 28,
    SFIO_SUBACTION_READ = 29,
    SFIO_SUBACTION_MAX = 30
} SFIOSubActionE;

// OpenCallback's uMode, which the GameCube does not use.
#define SFIO_OPEN_NEW 4                 // a file just created
#define SFIO_OPEN_EXISTING 0x80000004   // a save found on the card

#define SFIO_BLOCK_SIZE 0x2000          // a memory card block: a save takes whole ones
#define SFIO_HEADER_SIZE SFIO_BLOCK_SIZE    // the header block at the start of every save
#define SFIO_MAX_DIRECTORY 1            // a save's directory name
#define SFIO_MAX_FILENAME 0x20          // a save's file name or path
#define SFIO_MAX_SHAREDNAME 0x1B        // the host's name for a save

// What the host describes a save with (SFIOSetSystemData). On the GameCube every save file starts
// with one card block holding the icon and comment, followed by the data.
typedef struct SFIOSystemData_t {
    void* pIconBuffer;       // 0x00  the header block's image; 32-byte aligned
    u32   uNumBytesIcon;     // 0x04  \ the header block's two sizes, which must add up to one
    u32   uNumBytesExtra;    // 0x08  / card block; the game passes the whole block and 0
    u32   uNumBytesData;     // 0x0C  the save data after the header block
} SFIOSystemDataT;

// An open save, as the caller keeps it between calls (SFIOGetStorageMediaInfo hands it out;
// SFIOCloseStart, SFIOSeekStart, SFIOReadStart and SFIOWriteStart take it back).
typedef struct SFIOFileDescriptor_t {
    int         iHandle;             // 0x00  the open file, as OpenCallback gave it
    SFIODeviceE eDevice;             // 0x04  the device it is on
    char        aDirectory[SFIO_MAX_DIRECTORY];   // 0x08  the save's directory: always empty on the GameCube
    char        aFilename[SFIO_MAX_FILENAME];     // 0x09  the save's file name on the device
    char        aSharedName[SFIO_MAX_SHAREDNAME]; // 0x29  the name the host asked for
} SFIOFileDescriptorT;
LAYOUT_ASSERT(SFIOFileDescriptorT, 0x44);

// The running operation (allocated by SFIOInit).
typedef struct SFIO_ActionData_t {
    SFIOActionE         eAction;     // 0x00
    SFIOSubActionE      eSubAction;  // 0x04
    SFIOErrorE          eLastError;  // 0x08  the failure a close-down ends with
    SFIOFileDescriptorT FileDesc;    // 0x0C  the save it works on
    SFIOSortE           eSort;       // 0x50  the order a search takes the devices in
    int                 iExpected;   // 0x54  the position or size the running seek, read or write asked for;
                                     //       a read or write that gives another size fails
} SFIOActionDataT;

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

// Runs the next step of an action when one ends, with that step's error and result.
typedef SFIOErrorE (*SFIOProcessFncT)(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult);
// Checks that a step may end with this error.
typedef SFIOErrorE (*SFIOValidateFncT)(SFIOErrorE eError, SFIOProcessE eProcess, int iResult);

// What the library was started with and the save it was told of (allocated by SFIOInit).
typedef struct SFIOLibraryData_t {
    u16               uDeviceMask;       // 0x00  the devices the game uses (SFIO_DEVICE_MASK)
    SFIOCallbacksT    Callbacks;         // 0x04
    SFIOProcessFncT*  pProcessFncs;      // 0x48  SFIO_aProcessFncs
    SFIOValidateFncT* pValidateFncs;     // 0x4C  SFIO_aValidateFncs
    SFIOSystemDataT   SysData;           // 0x50  copied in by SFIOSetSystemData
    u32               uSpaceRequired;    // 0x60  the save file's size on the device
    u32               uEntriesRequired;  // 0x64  the directory entries it takes
    void*             pAllocator;        // 0x68
} SFIOLibraryDataT;
LAYOUT_ASSERT(SFIOLibraryDataT, 0x6C);

extern SFIOActionDataT*  SFIO_pActionData;
extern SFIOLibraryDataT* SFIO_pLibData;
extern SFIOProcessFncT  SFIO_aProcessFncs[SFIO_ACTION_MAX];        // by SFIOActionE
extern SFIOValidateFncT SFIO_aValidateFncs[SFIO_SUBACTION_MAX];    // by SFIOSubActionE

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
SFIOErrorE SFIOInit(SFIODeviceE* pDevices, const SFIOCallbacksT* pFuncs, void* pAllocator);
SFIOErrorE SFIOShutdown(void);
SFIOErrorE SFIOGetStorageMediaInfo(SFIOFileDescriptorT* pOut);
SFIOErrorE SFIODeleteStart(const char* pName, SFIODeviceE eDevice, SFIOSortE eSort);
SFIOErrorE SFIOCreateStart(const char* pName, SFIODeviceE eDevice, SFIOSortE eSort);
SFIOErrorE SFIOOpenStart(const char* pName, SFIODeviceE eDevice, SFIOSortE eSort);
SFIOErrorE SFIOCloseStart(SFIOFileDescriptorT* pSession);
SFIOErrorE SFIOSeekStart(SFIOFileDescriptorT* pSession, u32 uOffset, SFIOSeekE eSeek);
SFIOErrorE SFIOReadStart(SFIOFileDescriptorT* pSession, void* pBuffer, u32 uSize);
SFIOErrorE SFIOWriteStart(SFIOFileDescriptorT* pSession, void* pBuffer, u32 uSize);
SFIOErrorE SFIOProcess(SFIOProcessE* pProcess, int* pResult);
SFIOErrorE SFIOSetSystemData(SFIOSystemDataT* pDescriptor);
void SFIOGetSignatureMethod(const ChecksumTypeT** ppInterface);

// SharedFileIO.c: what EASBStorage.c calls.
int  fn_8016CFF8_SetSaveDescriptor(void* pHeader);
void fn_8017124C(SFIOSystemDataT* pDescriptor, u32* pSize, u32* pEntries);

// SharedFileIO.c: shared with the platform layer.
BOOL SFIOIsInitialized(void);
SFIOErrorE SFIOGetLastError(void);
void SFIOSetLastError(SFIOErrorE eError);
BOOL SFIOValidateFilename(const char* pFilename);
SFIODeviceE SFIOGetNextDevice(u16 uDeviceMask, SFIOSortE eSort);
SFIOErrorE SFIORecoverUnMountStart(SFIODeviceE eDevice, SFIOProcessE* pProcess);
SFIOErrorE SFIORecoverFlushStart(SFIOFileDescriptorT* pDescriptor, SFIOProcessE* pProcess);
SFIOErrorE SFIORecoverCloseStart(SFIOFileDescriptorT* pDescriptor, SFIOProcessE* pProcess);

// The GameCube platform layer (NGC/SharedFileIO/llSharedFileIO.c), called by SharedFileIO.c.
void llSFIOGetDeviceInformation(SFIODeviceE eDevice, SFIODeviceInformationT* pDeviceInfo);
char* llSFIOMakeSearchName(char* pSearchName, SFIOSystemDataT* pSysData, const char* pFilename);
void llSFIOMakeNames(char* pDirName, char* pFileName, SFIOSystemDataT* pSysData, const char* pSharedName);
SFIOErrorE llSFIOProcessCreate(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult);
SFIOErrorE llSFIOProcessDelete(SFIOErrorE eError, SFIOProcessE* pProcess, int* pResult);
BOOL llSFIOValidateFilename(const char* pFilename);
void llSFIOCalculateSaveSize(SFIOSystemDataT* pData, u32* pSize, u32* pEntries);
void llSFIOGetSignatureMethod(const ChecksumTypeT** pSignature);
void llSFIOEnableSharing(BOOL bEnable);
u32  llSFIOGetReservedSize(void);
SFIOErrorE llSFIOValidateSystemData(SFIOSystemDataT* pSysData);

// TagFile.c, called by SharedFileIO.c.
int  TagFile_SetDescriptor(SFIOSystemDataT* pDescriptor);

#endif
