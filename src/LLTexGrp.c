// LLTexGrp.c: the texture group manager, the list of loaded texture banks ("groups"). Each 'txf '
// stream object becomes a bank in a free slot of the list, and a texture is found by its packed
// name in the banks of the list.

#include "engine.h"

static TG_STextureGroupManager gTextureGroupManager;
static TG_STextureGroupManager* gpTextureGroupManager = &gTextureGroupManager;

static void TG_vSetTextureGroupReferenceID(int iTextureGroupDesc_p, int iReferenceID_p);
static void TG_vEnableAssocChkRefTableManagement(u8 boEnableAssocChkRefTableMgt_p);
static int  TG_iFindAssocChkRefTableEntry(u32 uiAssocChkRef_p, int uiLastAssocChkRefTableEntry_p);

// The last free slot, or -1 if the list is full.
static int TG_iGetFreeTextureGroupDesc(void) {
    TG_STextureGroupDesc* spTextureGroupDesc;
    int iTextureGroupIndex;

    spTextureGroupDesc = gpTextureGroupManager->pSlots;
    for (iTextureGroupIndex = gpTextureGroupManager->nNumSlots - 1; iTextureGroupIndex >= 0;
         iTextureGroupIndex--) {
        if (spTextureGroupDesc[iTextureGroupIndex].pBank == NULL) return iTextureGroupIndex;
    }
    return -1;
}

// A 'txf ' object: its bank goes into the list, then the object is freed. The table of associated
// check refs is never turned on. With it, an object whose check ref is TG_FIRST_ASSOC_CHK_REF or more
// would load once for each table entry that has it, less the ones marked used or skipped.
static void TG_vStreamCallback(TStreamData* xpStreamData_p) {
    TG_SAssocChkRefTableEntry* pEntry;
    int iVRAMOffset;
    int iTableEntry;
    u8 bMore;
    u8 bSkip;
    int iTextureGroupDesc;

    iTableEntry = -1;
    do {
        bMore = 0;
        iVRAMOffset = 0;
        bSkip = 0;
        pEntry = NULL;
        if (gpTextureGroupManager->bUseAssocChkRefTable
            && xpStreamData_p->uId % 100000 >= TG_FIRST_ASSOC_CHK_REF) {
            iTableEntry = TG_iFindAssocChkRefTableEntry(xpStreamData_p->uId % 100000, iTableEntry);
            if (iTableEntry != -1) {
                bMore = 1;
                pEntry = &gpTextureGroupManager->pAssocChkRefTable[iTableEntry];
                pEntry->bUsed = 1;
                iVRAMOffset = pEntry->nVRAMOffset;
                bSkip = pEntry->bSkip;
            } else {
                bSkip = 1;
            }
        }
        if (!bSkip) {
            iTextureGroupDesc = TG_iAddTextureGroup(TX_spDownloadData(xpStreamData_p, NULL, iVRAMOffset));
            if (pEntry != NULL) {
                pEntry->nUnreadSlot = iTextureGroupDesc;
                TG_vSetTextureGroupReferenceID(iTextureGroupDesc, pEntry->nReferenceID);
            }
        }
    } while (bMore);
    Circular_MemFreeFunc(xpStreamData_p);
}

// Has the stream loader hand every 'txf ' object (a texture bank) to this file's handler, which
// puts it in the bank list.
void TG_vRegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('txf ', TG_vStreamCallback);
}

// Stops the stream loader handing 'txf ' objects to the bank list.
void TG_vUnregisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('txf ');
}

// Finds a texture by its packed name, in the lowest slot whose bank has it (with reference IDs in
// use, only among the slots with the current one). Returns the slot, or TX_NO_TEXTURE_INDEX with
// both pointers NULL when no bank has it.
int TG_iFindTextureGroupAndTexture(u64 uiTextureID_p, TX_STextureGroup** sppTextureGroup_p,
                                   TX_STextureGroupTexture** sppTextureGroupTexture_p) {
    int uiTextureIndex;
    TG_STextureGroupDesc* spTextureGroupDesc;
    int iTextureGroupIndex;

    uiTextureIndex = TX_NO_TEXTURE_INDEX;
    spTextureGroupDesc = gpTextureGroupManager->pSlots;
    for (iTextureGroupIndex = 0; iTextureGroupIndex < gpTextureGroupManager->nNumSlots;
         iTextureGroupIndex++) {
        if (spTextureGroupDesc[iTextureGroupIndex].pBank == NULL) continue;
        if (gpTextureGroupManager->bUseReferenceIDs && gpTextureGroupManager->nCurrentReferenceID
            != spTextureGroupDesc[iTextureGroupIndex].nReferenceID) continue;
        uiTextureIndex = TX_uiFindTextureIndexFromID(spTextureGroupDesc[iTextureGroupIndex].pBank,
                                                     uiTextureID_p);
        if (uiTextureIndex != TX_NO_TEXTURE_INDEX) break;
    }
    if (uiTextureIndex == TX_NO_TEXTURE_INDEX) {
        *sppTextureGroup_p = NULL;
        *sppTextureGroupTexture_p = NULL;
        return TX_NO_TEXTURE_INDEX;
    }
    *sppTextureGroup_p = spTextureGroupDesc[iTextureGroupIndex].pBank;
    *sppTextureGroupTexture_p = TX_spGetTextureGroupTextureFromIndex(*sppTextureGroup_p, uiTextureIndex);
    return iTextureGroupIndex;
}

// Makes the list, every slot empty.
void TG_vInitModule(void) {
    int i;
    const int MAX_TEX_GROUPS = 100;

    gpTextureGroupManager->nNumSlots = MAX_TEX_GROUPS;
    gpTextureGroupManager->pSlots =
        Circular_MemAllocFunc(gpTextureGroupManager->nNumSlots * sizeof(TG_STextureGroupDesc),
                              MEMTYPE_LOW, 16, "LLTexGrp.c", 859);
    for (i = 0; i < gpTextureGroupManager->nNumSlots; i++) {
        gpTextureGroupManager->pSlots[i].pBank = NULL;
        gpTextureGroupManager->pSlots[i].nReferenceID = -1;
        gpTextureGroupManager->pSlots[i].nClass = gpTextureGroupManager->nCurrentClass;
    }
    gpTextureGroupManager->nCurrentClass = TG_CLASS_DEFAULT;
    gpTextureGroupManager->nCurrentReferenceID = -1;
    TG_vEnableReferenceIDManagement(0);
    TG_vEnableAssocChkRefTableManagement(0);
    gpTextureGroupManager->nNumAssocChkRefTableEntries = 0;
}

// Frees every bank and the list itself.
void TG_vCloseModule(void) {
    int i;

    for (i = 0; i < gpTextureGroupManager->nNumSlots; i++) {
        if (gpTextureGroupManager->pSlots[i].pBank != NULL) {
            TX_vFreeTextureGroup(gpTextureGroupManager->pSlots[i].pBank);
            gpTextureGroupManager->pSlots[i].pBank = NULL;
        }
    }
    Circular_MemFreeFunc(gpTextureGroupManager->pSlots);
    gpTextureGroupManager->pSlots = NULL;
}

// Empties a slot; its bank is not freed.
void TG_vRemoveTextureGroupID(int iTextureGroupDesc_p) {
    gpTextureGroupManager->pSlots[iTextureGroupDesc_p].pBank = NULL;
}

// Frees a slot's bank and empties the slot.
void TG_vFreeTextureGroupID(int iTextureGroupDesc_p) {
    TX_vFreeTextureGroup(gpTextureGroupManager->pSlots[iTextureGroupDesc_p].pBank);
    gpTextureGroupManager->pSlots[iTextureGroupDesc_p].pBank = NULL;
}

// Frees every bank.
void TG_vFreeAllTextureGroups(void) {
    int i;

    for (i = 0; i < gpTextureGroupManager->nNumSlots; i++) {
        if (gpTextureGroupManager->pSlots[i].pBank != NULL) {
            TX_vFreeTextureGroup(gpTextureGroupManager->pSlots[i].pBank);
            gpTextureGroupManager->pSlots[i].pBank = NULL;
        }
    }
}

// Frees the banks that came in while eClass was the current class.
void TG_vFreeClassTextureGroups(TG_ETextureGroupClass eClass) {
    int i;

    for (i = 0; i < gpTextureGroupManager->nNumSlots; i++) {
        if (gpTextureGroupManager->pSlots[i].pBank != NULL
            && eClass == gpTextureGroupManager->pSlots[i].nClass) {
            TX_vFreeTextureGroup(gpTextureGroupManager->pSlots[i].pBank);
            gpTextureGroupManager->pSlots[i].pBank = NULL;
        }
    }
}

// Sets the class given to each bank added from now on.
void TG_vSetCurrentTextureGroupClass(TG_ETextureGroupClass eClass) {
    gpTextureGroupManager->nCurrentClass = eClass;
}

// Sets the reference ID given to each bank added from now on, and the one that texture lookups keep
// to while reference IDs are in use.
void TG_vSetCurrentReferenceID(int iCurrentReferenceID_p) {
    gpTextureGroupManager->nCurrentReferenceID = iCurrentReferenceID_p;
}

// Whether texture lookups keep to the banks with the current reference ID.
void TG_vEnableReferenceIDManagement(u8 boEnableReferenceIDMgt_p) {
    gpTextureGroupManager->bUseReferenceIDs = boEnableReferenceIDMgt_p;
}

TX_STextureGroup* TG_spGetTextureGroup(int iTextureGroupDesc_p) {
    return gpTextureGroupManager->pSlots[iTextureGroupDesc_p].pBank;
}

static void TG_vSetTextureGroupReferenceID(int iTextureGroupDesc_p, int iReferenceID_p) {
    gpTextureGroupManager->pSlots[iTextureGroupDesc_p].nReferenceID = iReferenceID_p;
}

// Puts a bank in the last free slot; returns the slot.
int TG_iAddTextureGroup(TX_STextureGroup* spTextureGroup_p) {
    int iTextureGroupDesc;

    iTextureGroupDesc = TG_iGetFreeTextureGroupDesc();
    gpTextureGroupManager->pSlots[iTextureGroupDesc].pBank = spTextureGroup_p;
    gpTextureGroupManager->pSlots[iTextureGroupDesc].nReferenceID =
        gpTextureGroupManager->nCurrentReferenceID;
    gpTextureGroupManager->pSlots[iTextureGroupDesc].nClass = gpTextureGroupManager->nCurrentClass;
    return iTextureGroupDesc;
}

static void TG_vEnableAssocChkRefTableManagement(u8 boEnableAssocChkRefTableMgt_p) {
    gpTextureGroupManager->bUseAssocChkRefTable = boEnableAssocChkRefTableMgt_p;
}

// The first unused table entry with this check ref after the one given (-1: from the start), or -1.
static int TG_iFindAssocChkRefTableEntry(u32 uiAssocChkRef_p, int uiLastAssocChkRefTableEntry_p) {
    TG_SAssocChkRefTableEntry* spAssocChkRefTableEntries;
    int iTableEntry;

    spAssocChkRefTableEntries = gpTextureGroupManager->pAssocChkRefTable + uiLastAssocChkRefTableEntry_p + 1;
    for (iTableEntry = uiLastAssocChkRefTableEntry_p + 1;
         iTableEntry < gpTextureGroupManager->nNumAssocChkRefTableEntries; iTableEntry++) {
        if (!spAssocChkRefTableEntries->bUsed && spAssocChkRefTableEntries->uAssocChkRef == uiAssocChkRef_p) {
            return iTableEntry;
        }
        spAssocChkRefTableEntries++;
    }
    return -1;
}

// Makes a stream object's data into a texture bank and puts it in a slot; returns the slot.
int TG_iAddTextureGroupFromStreamData(TStreamData* xpStreamData_p, TX_STextureGroup* pTextureGroupSrc,
                                      int iVRAMOffset_p) {
    return TG_iAddTextureGroup(TX_spDownloadData(xpStreamData_p, pTextureGroupSrc, iVRAMOffset_p));
}

TX_STextureGroupTexture* TX_spGetTextureGroupTextureFromIndex(TX_STextureGroup* spTextureGroup_p,
                                                              int uiTextureIndex_p) {
    return &spTextureGroup_p->pTextures[uiTextureIndex_p];
}
