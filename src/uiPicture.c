// uiPicture.c: the pictures the UI's polygon and arc elements show. Each is an entry of the UI file's
// picture table (gUIState.nPictureTable): decoded when a screen that shows it loads, marked when that
// screen unloads, and freed at the end of the frame.

#include "game_types.h"
#include "llpict.h"
#include "frontend/fe.h"
#include "game/frontend.h"

static void UI_FreeEntryPicture(int nEntry);

// Decode the picture of entry nEntry of the picture table, ready to draw, and keep it in the entry,
// which is returned. The picture files are first brought back from ARAM if the front end has none.
UIFileEntry* UI_DecodeEntryPicture(int nEntry) {
    UIFileEntry* pEntry;
    UIPictureData* pData;

    UI_RestoreMenuPictures();
    pEntry = gpFrontEnd->pFile->pTables->apTables[gUIState.nPictureTable]->apEntries[nEntry];
    pData = pEntry->pResource;
    pEntry->pColorOrPict = (u8*)Pict_CreateFromMemory(pData->aData, pData->uSize);
    return pEntry;
}

// Ask for the picture of entry nEntry of the picture table to be freed at the end of the frame
// (UI_FreeMarkedEntryPictures).
void UI_MarkEntryPictureForFree(int nEntry) {
    gpFrontEnd->pFile->pTables->apTables[gUIState.nPictureTable]->apEntries[nEntry]->uFlags |=
        UIFILEENTRY_FREE_PICTURE;
}

// Free the picture of entry nEntry of the picture table, if it is decoded.
static void UI_FreeEntryPicture(int nEntry) {
    UIFileEntry* pEntry = gpFrontEnd->pFile->pTables->apTables[gUIState.nPictureTable]->apEntries[nEntry];

    if (pEntry->pColorOrPict != NULL) {
        Pict_Destroy((LLPict*)pEntry->pColorOrPict);
    }
    pEntry->pColorOrPict = NULL;
}

// At the end of each main-loop frame, while the UI is open: free the pictures marked by
// UI_MarkEntryPictureForFree, once the GPU has finished drawing. A freed entry loses all its flags, so
// it no longer counts as a picture: a screen loaded later in the same UI does not decode it again
// (UI_LoadEntryPicture).
void UI_FreeMarkedEntryPictures(void) {
    u8 bFreed = 0;
    UIFileTable* pTable;
    UIFileEntry* pEntry;
    u32 i;

    if (gpFrontEnd != NULL) {
        pTable = gpFrontEnd->pFile->pTables->apTables[gUIState.nPictureTable];
        for (i = 0; i < pTable->nCount; i++) {
            pEntry = pTable->apEntries[i];
            if (pEntry->uFlags & UIFILEENTRY_FREE_PICTURE) {
                if (!bFreed) {
                    DL_vWaitForEndOfDrawing();
                }
                if (pEntry->pColorOrPict != NULL) {
                    Pict_Destroy((LLPict*)pEntry->pColorOrPict);
                }
                pEntry->pColorOrPict = NULL;
                bFreed = 1;
                pEntry->uFlags = 0;
            }
        }
    }
}

// Free every decoded picture of the picture table: when the picture files themselves are freed
// (UI_FreeMenuPictures) and when the UI closes (UI_CloseInterface).
void UI_FreeAllEntryPictures(void) {
    int nCount;
    int i = 0;

    nCount = gpFrontEnd->pFile->pTables->apTables[gUIState.nPictureTable]->nCount;
    for (; i < nCount; i++) {
        UI_FreeEntryPicture(i);
    }
}
