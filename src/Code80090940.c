// Code80090940.c: the pictures of the UI file's picture table (its kind-2 entries, each a named record
// holding a picture file; uiProcessInterface.c UI_ResolveFileEntries notes the table in
// gUIState.nPictureTable): decode an entry's picture, mark it to be freed, free it, and free the
// marked ones or all of them. The polygon and arc elements load and release them with their screens
// (uiProcessPolygon.c UI_LoadEntryPicture, UI_ReleaseEntryPicture).

#include "game_types.h"
#include "llpict.h"
#include "frontend/fe.h"
#include "game/frontend.h"

static void UI_FreeEntryPicture(int nEntry);

// Make the picture of entry nEntry of the UI file's picture table (the table of kind-2 entries,
// uiProcessInterface.c UI_ResolveFileEntries notes it): bring the menus' data back from ARAM if
// they are out (UI_RestoreMenuPictures), decode the entry's picture file (its UIPictureData record)
// into an LLPict kept in the entry's pColorOrPict. Returns the entry.
UIFileEntry* UI_DecodeEntryPicture(int nEntry) {
    UIFileEntry* pEntry;
    UIPictureData* pData;

    UI_RestoreMenuPictures();
    pEntry = gpFrontEnd->pFile->pTables->apTables[gUIState.nPictureTable]->apEntries[nEntry];
    pData = pEntry->pResource;
    pEntry->pColorOrPict = (u8*)Pict_CreateFromMemory(pData->aData, pData->uSize);
    return pEntry;
}

// Mark entry nEntry of the UI file's picture table (flag 0x10) for UI_FreeMarkedEntryPictures to
// free its picture.
void UI_MarkEntryPictureForFree(int nEntry) {
    gpFrontEnd->pFile->pTables->apTables[gUIState.nPictureTable]->apEntries[nEntry]->uFlags |= 0x10;
}

// Free the picture of entry nEntry of the UI file's picture table, if it has one.
static void UI_FreeEntryPicture(int nEntry) {
    UIFileEntry* pEntry = gpFrontEnd->pFile->pTables->apTables[gUIState.nPictureTable]->apEntries[nEntry];

    if (pEntry->pColorOrPict != NULL) {
        Pict_Free((LLPict*)pEntry->pColorOrPict);
    }
    pEntry->pColorOrPict = NULL;
}

// With a front end, free the pictures of the picture table's entries marked by
// UI_MarkEntryPictureForFree (flag 0x10), waiting for the GPU (DL_vWaitForEndOfDrawing) before the
// first. Each such entry's uFlags is then cleared whole, kind 2 included, so UI_LoadEntryPicture no
// longer takes it for a picture entry and uiProcessInterface.c UI_ResolveFileEntries (which tests
// uFlags == 2) does not resolve it again. gomainloop.c calls it once a frame.
void UI_FreeMarkedEntryPictures(void) {
    u8 bFreed = 0;
    UIColorTable* pTable;
    UIFileEntry* pEntry;
    u32 i;

    if (gpFrontEnd != NULL) {
        pTable = gpFrontEnd->pFile->pTables->apTables[gUIState.nPictureTable];
        for (i = 0; i < pTable->nCount; i++) {
            pEntry = pTable->apEntries[i];
            if (pEntry->uFlags & 0x10) {
                if (!bFreed) {
                    DL_vWaitForEndOfDrawing();
                }
                if (pEntry->pColorOrPict != NULL) {
                    Pict_Free((LLPict*)pEntry->pColorOrPict);
                }
                pEntry->pColorOrPict = NULL;
                bFreed = 1;
                pEntry->uFlags = 0;
            }
        }
    }
}

// Free the pictures of every entry of the UI file's picture table (uiLoadFile.c UI_FreeMenuPictures and the
// UI's shutdown, uiProcessInterface.c UI_CloseInterface, call it).
void UI_FreeAllEntryPictures(void) {
    int nCount;
    int i = 0;

    nCount = gpFrontEnd->pFile->pTables->apTables[gUIState.nPictureTable]->nCount;
    for (; i < nCount; i++) {
        UI_FreeEntryPicture(i);
    }
}
