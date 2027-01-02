// uiLoadFile.c: loads the UI's files for uiProcessInterface.c (the UI file, texture banks, fonts and the
// picture list) as their objects come in from the disc, and frees them again. The menus' picture list and,
// while a menu golfer loads, the UI file can wait in ARAM.

#include "game.h"
#include "frontend/fe.h"
#include "core/goaram.h"
#include "game/frontend.h"

char* gszUIInterfaceName;       // the UI set: "frontend", "ingame" or "startup"
UIFile* gpUIFileData;           // the 'DATS' data
UIFontTable* gpUIFonts;         // the 'FONS' data
UIPictureList* gpUIPictureList; // the 'GRPS' or 'MPCS' data
u8    gbUIUnreadFileInAram;     // the UI file is parked in ARAM; nothing reads it
u32   gUIFileAramSize;          // the next multiple of 32 above the UI file's size
u32   gUIFileAram;              // the ARAM address the UI file was last parked at, 0 before the first time
u32   gUIPicturesAramSize;      // the same for the size of the menus' picture list
u32   gUIPicturesAram;          // the ARAM address of its copy

UITextureBanks gUITextureBanks; // the 'TXFS' texture banks

static void UI_LoadFileCallback(TStreamData* pObject);
static void UI_LoadTexturesCallback(TStreamData* pObject);
static void UI_LoadPicturesCallback(TStreamData* pObject);
static void UI_RelocatePictureList(UIPictureList* pList);
static void UI_LoadFontsCallback(TStreamData* pObject);
static u8 UI_TestTextureGroupChkRef(int id);

// Starts with nothing loaded. What was loaded before is not freed here, and the ARAM copies are kept.
void UI_ResetLoadedFiles(void) {
    int i;

    gUITextureBanks.nCount = 0;
    gpUIFileData = NULL;
    for (i = 0; i < UI_MAX_TEXTURE_BANKS; i++) {
        gUITextureBanks.apTextureBanks[i] = NULL;
    }
    gpUIFonts = NULL;
    gpUIPictureList = NULL;
}

// Names the UI set being opened.
void UI_SetInterfaceName(char* szSet) {
    gszUIInterfaceName = szSet;
}

// Picks the UI set by what is being set up (a round, start-up or the menus) and registers the handlers of
// the UI's objects.
void UI_RegisterStreamClients(void) {
    if (gSession.nGameType == GAMESTATE_IG_SETUP) {
        gszUIInterfaceName = "ingame";
    } else if (gSession.nGameType == GAMESTATE_BOOT) {
        gszUIInterfaceName = "startup";
    } else {
        gszUIInterfaceName = "frontend";
    }
    Stream_RegisterLoadChunkCallback('DATS', UI_LoadFileCallback);
    Stream_RegisterLoadChunkCallback('TXFS', UI_LoadTexturesCallback);
    Stream_RegisterLoadChunkCallback('FONS', UI_LoadFontsCallback);
    Stream_RegisterLoadChunkCallback('GRPS', UI_LoadPicturesCallback);
    Stream_RegisterLoadChunkCallback('MPCS', UI_LoadPicturesCallback);
}

void UI_UnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('DATS');
    Stream_UnregisterLoadChunkCallback('TXFS');
    Stream_UnregisterLoadChunkCallback('FONS');
    Stream_UnregisterLoadChunkCallback('GRPS');
    Stream_UnregisterLoadChunkCallback('MPCS');
}

// A 'DATS' object, the UI file: keeps a copy of its data. The menus' file also has the size of its ARAM copy
// worked out, until it has been parked there once.
static void UI_LoadFileCallback(TStreamData* pObject) {
    UIFile* pData;

    if (gUIFileAram == 0 && gSession.nGameType == GAMESTATE_FE_SETUP) {
        gUIFileAramSize = ((pObject->uSize >> 5) + 1) << 5;
    }
    pData = Circular_MemAllocFunc(pObject->uSize, MEMTYPE_LOW, 32, "uiLoadFile.c", 165);
    Mem_cpy(pData, pObject->pData, pObject->uSize);
    gpUIFileData = pData;
    Circular_MemFreeFunc(pObject);
}

// A 'TXFS' object, a texture group: makes a texture bank of it if it is wanted.
static void UI_LoadTexturesCallback(TStreamData* pObject) {
    if (UI_TestTextureGroupChkRef((int)pObject->uId % 100000)) {
        gUITextureBanks.apTextureBanks[gUITextureBanks.nCount] = TX_spDownloadData(pObject, NULL, 0);
        gUITextureBanks.nCount++;
    }
    Circular_MemFreeFunc(pObject);
}

u8    gbUIPicturesToAram = 1;   // the menus' picture list has not been copied to ARAM yet

// A 'GRPS' or 'MPCS' object, the picture list. Outside the menus it is kept. The first one for the menus is
// copied to ARAM and kept too; later ones are dropped, as UI_RestoreMenuPictures can bring the copy back.
static void UI_LoadPicturesCallback(TStreamData* pObject) {
    UIPictureList* pData;

    if (strcmp(gszUIInterfaceName, "frontend") == 0) {
        if (gUIPicturesAramSize == 0) {
            gUIPicturesAramSize = ((pObject->uSize >> 5) + 1) << 5;
            gUIPicturesAram = GoARAM_Alloc(gUIPicturesAramSize);
        }
        if (gbUIPicturesToAram) {
            GoARAM_WaitTransfer(GoARAM_CopyToAram(pObject->pData, gUIPicturesAram, gUIPicturesAramSize));
            pData = Circular_MemAllocFunc(pObject->uSize, MEMTYPE_HIGH, 32, "uiLoadFile.c", 247);
            gbUIPicturesToAram = 0;
        } else {
            Circular_MemFreeFunc(pObject);
            return;
        }
    } else {
        pData = Circular_MemAllocFunc(pObject->uSize, MEMTYPE_LOW, 32, "uiLoadFile.c", 257);
    }
    Mem_cpy(pData, pObject->pData, pObject->uSize);
    UI_RelocatePictureList(pData);
    Circular_MemFreeFunc(pObject);
}

// Makes pList the picture list and turns its offsets, from its own start, into pointers.
static void UI_RelocatePictureList(UIPictureList* pList) {
    u32 i;
    u32 uPicture;

    gpUIPictureList = pList;
    for (i = 0; i < gpUIPictureList->nCount; i++) {
        uPicture = (u32)gpUIPictureList->apPictures[i];
        uPicture += (u32)pList;
        gpUIPictureList->apPictures[i] = (UIPictureData*)uPicture;
    }
}

// A 'FONS' object, the UI's fonts: keeps a copy of its data, turns the offsets in it into pointers and loads
// each font into a free font slot.
static void UI_LoadFontsCallback(TStreamData* pObject) {
    UIFontTable* pData;
    u32 i;
    int nSlot;
    u32 uFont;

    pData = Circular_MemAllocFunc(pObject->uSize, MEMTYPE_LOW, 32, "uiLoadFile.c", 348);
    Mem_cpy(pData, pObject->pData, pObject->uSize);
    gpUIFonts = pData;
    for (i = 0; i < gpUIFonts->nCount; i++) {
        uFont = (u32)gpUIFonts->apFonts[i];
        uFont += (u32)pData;
        gpUIFonts->apFonts[i] = (UIFont*)uFont;
        nSlot = FO_FindFreeFontSlot();
        FO_LoadFontIntoSlot(nSlot, &gpUIFonts->apFonts[i]->nSlot, 0);
        gpUIFonts->apFonts[i]->nSlot = nSlot;
    }
    Circular_MemFreeFunc(pObject);
}

UIFile* UI_GetFileData(char* szSet) {
    return gpUIFileData;
}

void UI_FreeFileData(UIFile* pFile) {
    if (pFile != NULL) {
        Circular_MemFreeFunc(pFile);
    }
}

UITextureBanks* UI_GetTextureBanks(char* szSet) {
    return &gUITextureBanks;
}

// Frees the texture banks and empties their slots. The count stays until UI_ResetLoadedFiles.
void UI_FreeTextureBanks(UITextureBanks* pBanks) {
    int i;

    for (i = 0; i < UI_MAX_TEXTURE_BANKS; i++) {
        if (pBanks->apTextureBanks[i] != NULL) {
            TX_vFreeTextureGroup(pBanks->apTextureBanks[i]);
        }
        pBanks->apTextureBanks[i] = NULL;
    }
}

// The picture list; NULL when none was kept: the menus' is kept only the first time it loads.
UIPictureList* UI_GetPictureList(char* szSet) {
    return gpUIPictureList;
}

void UI_FreePictureList(UIPictureList* pList) {
    if (pList != NULL) {
        Circular_MemFreeFunc(pList);
    }
}

UIFontTable* UI_GetFonts(char* szSet) {
    return gpUIFonts;
}

// Frees the fonts' slots, then the fonts' data.
void UI_FreeFonts(UIFontTable* pFonts) {
    u32 i;

    if (pFonts != NULL) {
        for (i = 0; i < pFonts->nCount; i++) {
            FO_FreeFontInSlot(pFonts->apFonts[i]->nSlot);
        }
        Circular_MemFreeFunc(pFonts);
    }
}

// Whether the UI wants the texture group id: the lessons' only during a lesson, any other always.
static u8 UI_TestTextureGroupChkRef(int id) {
    if (id == 0 || id == 1) return 1;
    if (id == UI_TEXTURE_GROUP_LESSONS) return Lessons_IsRunning();
    return 1;
}

// Frees the front end's pictures: the decoded ones and the picture list. UI_RestoreMenuPictures brings the
// list back.
void UI_FreeMenuPictures(void) {
    if (gpFrontEnd->pPictureList != NULL) {
        UI_FreeAllEntryPictures();
        UI_FreePictureList(gpFrontEnd->pPictureList);
        gpFrontEnd->pPictureList = NULL;
    }
}

// If the front end has no picture list, brings the menus' back from ARAM and points the UI file's picture
// entries at it again. Needed before a picture is decoded.
void UI_RestoreMenuPictures(void) {
    UIPictureList* pData;

    if (gpFrontEnd->pPictureList == NULL) {
        pData = Circular_MemAllocFunc(gUIPicturesAramSize, MEMTYPE_HIGH, 32, "uiLoadFile.c", 585);
        GoARAM_WaitTransfer(GoARAM_CopyFromAram(pData, gUIPicturesAram, gUIPicturesAramSize));
        UI_RelocatePictureList(pData);
        gpFrontEnd->pPictureList = gpUIPictureList;
        UI_RefreshFileEntries();
    }
}

// Copies the UI file to ARAM, so that a menu golfer can be loaded into its buffer (UI_GetFileBuffer) until
// UI_RestoreFileFromAram.
void UI_ParkFileInAram(void) {
    gUIFileAram = GoARAM_Alloc(gUIFileAramSize);
    GoARAM_WaitTransfer(GoARAM_CopyToAram(gpUIFileData, gUIFileAram, gUIFileAramSize));
    gbUIUnreadFileInAram = 1;
}

// The UI file's buffer, free to use while the file is parked in ARAM.
void* UI_GetFileBuffer(void) {
    return gpUIFileData;
}

// Brings the UI file back into its buffer and frees the ARAM it was parked in.
void UI_RestoreFileFromAram(void) {
    gbUIUnreadFileInAram = 0;
    GoARAM_WaitTransfer(GoARAM_CopyFromAram(gpUIFileData, gUIFileAram, gUIFileAramSize));
    GoARAM_Free(gUIFileAram);
}
