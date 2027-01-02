// uiProcessPolygon.c: the menu UI's polygon element (the UI studio's plugin 0: UIPoly_ProcessMessage,
// UIPoly_Draw), the pictures its elements load with their screens, the loading screen and its progress
// bar of eight tiles, the start-up movies and the full-screen pictures shown between them.

#include "game_types.h"
#include "llpict.h"
#include "frontend/fe.h"
#include "game/frontend.h"
#include "llvideo.h"
#include "core/startup.h"
#include "frontend/uisvec.h"
#include "unsorted/cull.h"
#include "game.h"

// Per 'txf2' texture bank (gFEtmBanks): nonzero marks the bank's gUITxf2BankState at the menus'
// shutdown (uiProcessInterface.c UI_CloseInterface); nothing writes it.
u32 gUITxf2BankMarkOnExit[FETM_NUM_BANKS];
// Per 'txf2' texture bank: UI_FreeTxf2BankPixels frees a bank's pixels before a movie when its
// nFreeBeforeMovie is positive (nothing sets it positive).
UITxf2BankState gUITxf2BankState[FETM_NUM_BANKS];
UILoadingScreen gUILoadingScreen;       // the loading screen and its progress bar (UI_InitLoadingBar)
f32 gUILoadingBarTilePos[8][2];         // the bar's tiles' x, y (UI_InitLoadingBarTilePos)

f32* gpUIPolyColourAdd;                 // } the UI studio's colour add and multiply, taken by
f32* gpUIPolyColourMul;                 // } UIPoly_Draw for UIPoly_TintVertex
struct TX_STextureGroupTexture* gpUILoadingBarTexture; // } the loading bar's texture and its bank
struct TX_STextureGroup* gpUILoadingBarBank;           // } (UI_LoadLoadingBarTexture)

static void LLMath_Add(f32* pA, f32* pB, f32* pOut);
static void UI_DrawFullScreenPicture(LLPict* pPict, f32 fAlpha);    // draws the picture at that alpha
static void UI_ShowPictureFadingIn(LLPict* pPict, int nFrames, f32 fStep);
static void UIPoly_Draw(FEQuad* pQuad, int nUnused, int nUnused2);
static void UI_DrawLoadingBarTile(int nPoint);
static void UI_ShowLoadingBarTile(s32 nTile);
static void UI_FadeInLoadingScreen(int nFrames);
static void UI_SetCurrentRenderCtxFrameBuffer(FB_SFrameBuffer* spFrameBuffer_p);

u8 gbUIFirstMenuDraw = 1;               // cleared on the first menu draw (UI_ClearFirstMenuDraw)
// 0.2 for a locked golfer, else 0 (FE_MessageTable.c GM_vIsGolferUnlocked and
// GM_vIsGolferUnlockedByDefault write it); no code reads it.
f32 gFELockedGolferShade = 0.25f;
int gUILoadingBarBankSlot = -1;         // the loading bar's texture-bank slot (-1: none)

// fake match: stands in for a function the original linker stripped. The file's pool starts with
// 1.0f, before the unsigned conversion constant UIPoly_TintVertex uses first; its body is
// unknown.
static f32 fe_movies_StrippedFn(f32 x) {
    return x + 1.0f;
}

// Copy pSrc to pDst with its colour tinted to gpUIPolyColourMul * (colour + gpUIPolyColourAdd);
// without bTint the colour is white and only the alpha is tinted.
static void UIPoly_TintVertex(FEVertex* pSrc, FEVertex* pDst, u8 bTint) {
    memcpy(pDst, pSrc, sizeof(FEVertex));
    if (bTint) {
        pDst->vColor[0] = gpUIPolyColourMul[0] * (pSrc->vColor[0] + gpUIPolyColourAdd[0]);
        pDst->vColor[1] = gpUIPolyColourMul[1] * (pSrc->vColor[1] + gpUIPolyColourAdd[1]);
        pDst->vColor[2] = gpUIPolyColourMul[2] * (pSrc->vColor[2] + gpUIPolyColourAdd[2]);
        pDst->vColor[3] = gpUIPolyColourMul[3] * (pSrc->vColor[3] + gpUIPolyColourAdd[3]);
    } else {
        pDst->vColor[0] = 0xFF;
        pDst->vColor[1] = 0xFF;
        pDst->vColor[2] = 0xFF;
        pDst->vColor[3] = gpUIPolyColourMul[3] * (pSrc->vColor[3] + gpUIPolyColourAdd[3]);
    }
}

// Draw pQuad, a polygon element of the menu UI. With a UI file entry (nTable its table, nEntry its
// entry; nTable -1: none) it is textured: a texture entry binds its texture (in the menus,
// game type 3, the first texture of 'txf2' bank nEntry; else the entry's texture in the bank its
// name picks, UI_GetTextureBankIndex) and keeps its corner colours only with nFlags bit 0 (else
// they are white, alpha kept); a picture entry binds its decoded picture, and the texture
// coordinates are scaled to the part of the texture the picture fills. Colour-table colour nColour
// (not -1) replaces the corners' colours first. The colours are tinted by the UI studio's multiply
// and add, scaled by the transform's colour level and offset; the corners go through the current UI
// transform, a perspective divide by the view distance, and are put at the front end's draw depth.
// Nothing is drawn when all four corners are transparent. The last two parameters are not read.
static void UIPoly_Draw(FEQuad* pQuad, int nUnused, int nUnused2) {
    FEVertex aVtx[4];
    Vec4 aPos[4];
    Vec4 aOut[4];
    f32 aUV[4][4];
    f32 aColour[4][4];
    f32 vScale[4];
    f32 vAdd[4];
    f32 vPictUV[4];     // UI_GetPictureUVScale fills all four, two are used
    f32 fDist;
    f32 fZ;
    f32 fProj;
    UIFileEntry* pEntry;
    LLPict* pPict;
    UITransform* pMtx;
    UITransform* pColour;
    UITransform* pAdd;
    TX_STextureGroup* pBank;
    TX_STextureGroupTexture* pTex;
    char* szName;
    int nBank;
    s16 nColour;
    u8 bTint;
    int i;

    fDist = UITransform_GetViewParams()->fDistance;
    fZ = UI_GetDrawDepth();
    pMtx = UITransform_GetCurrent();
    pColour = UITransform_GetCurrent();
    pAdd = UITransform_GetCurrent();
    gpUIPolyColourMul = &UISGetColorMultipler()->r;
    gpUIPolyColourAdd = &UISGetColorAdditive()->r;
    bTint = 1;
    if (pQuad->nTable != -1) {
        pEntry = gpFrontEnd->pFile->pTables->apTables[pQuad->nTable]->apEntries[pQuad->nEntry];
        szName = pEntry->szName;
        if (pEntry->uFlags & UIFILEENTRY_TEXTURE) {
            if (gSession.nGameType == GAMESTATE_FE_RUN) {
                pBank = gFEtmBanks[pQuad->nEntry];
                pTex = UI_GetTexBankFirstTexture(pBank);
                RenderState_SetBankTexture(pBank, pTex);
            } else {
                // the texture bank by the entry's name (UI_GetTextureBankIndex: -1, 0 or 1)
                nBank = UI_GetTextureBankIndex(szName);
                RenderState_SetBankTexture(gpFrontEnd->pTextureBanks->apTextureBanks[nBank],
                                           pEntry->pResource);
            }
            if (!(pQuad->nFlags & 1)) {
                bTint = 0;
            }
        } else if (pEntry->uFlags & UIFILEENTRY_PICTURE) {
            pPict = (LLPict*)pEntry->pColorOrPict;
            RenderState_SetPicture(pPict);
        }
        RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    } else {
        RenderState_SetDrawFlags(DS_DRAW_BLENDED);
    }
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    vScale[0] = (1.0f / 511.0f) * pColour->colorScale.r;
    vScale[1] = (1.0f / 511.0f) * pColour->colorScale.g;
    vScale[2] = (1.0f / 511.0f) * pColour->colorScale.b;
    vScale[3] = (1.0f / 511.0f) * pColour->colorScale.a;
    vAdd[0] = pAdd->vColorAdd[0];
    vAdd[1] = pAdd->vColorAdd[1];
    vAdd[2] = pAdd->vColorAdd[2];
    vAdd[3] = pAdd->fAlphaAdd;
    nColour = pQuad->nColour;
    if (gpFrontEnd->pColorTable != NULL && nColour < (s16)gpFrontEnd->pColorTable->nCount && nColour != -1) {
        // the table's colours are alpha, blue, green, red
        pQuad->aVtx[0].vColor[3] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[0];
        pQuad->aVtx[1].vColor[3] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[0];
        pQuad->aVtx[2].vColor[3] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[0];
        pQuad->aVtx[3].vColor[3] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[0];
        pQuad->aVtx[0].vColor[2] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[1];
        pQuad->aVtx[1].vColor[2] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[1];
        pQuad->aVtx[2].vColor[2] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[1];
        pQuad->aVtx[3].vColor[2] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[1];
        pQuad->aVtx[0].vColor[1] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[2];
        pQuad->aVtx[1].vColor[1] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[2];
        pQuad->aVtx[2].vColor[1] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[2];
        pQuad->aVtx[3].vColor[1] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[2];
        pQuad->aVtx[0].vColor[0] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[3];
        pQuad->aVtx[1].vColor[0] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[3];
        pQuad->aVtx[2].vColor[0] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[3];
        pQuad->aVtx[3].vColor[0] = gpFrontEnd->pColorTable->apEntries[nColour]->pColorOrPict[3];
    }
    UIPoly_TintVertex(&pQuad->aVtx[0], &aVtx[0], bTint);
    UIPoly_TintVertex(&pQuad->aVtx[1], &aVtx[1], bTint);
    UIPoly_TintVertex(&pQuad->aVtx[2], &aVtx[2], bTint);
    UIPoly_TintVertex(&pQuad->aVtx[3], &aVtx[3], bTint);
    UIPoly_UnpackVertex(&aVtx[0], &aPos[0].x, aUV[0], aColour[0], vScale, vAdd);
    UIPoly_UnpackVertex(&aVtx[1], &aPos[1].x, aUV[1], aColour[1], vScale, vAdd);
    UIPoly_UnpackVertex(&aVtx[2], &aPos[2].x, aUV[2], aColour[2], vScale, vAdd);
    UIPoly_UnpackVertex(&aVtx[3], &aPos[3].x, aUV[3], aColour[3], vScale, vAdd);
    if (pQuad->nTable != -1 && (pEntry->uFlags & UIFILEENTRY_PICTURE)) {
        // a picture fills only part of its texture
        UI_GetPictureUVScale(vPictUV, pPict);
        aUV[0][0] *= vPictUV[0];
        aUV[0][1] *= vPictUV[1];
        aUV[1][0] *= vPictUV[0];
        aUV[1][1] *= vPictUV[1];
        aUV[2][0] *= vPictUV[0];
        aUV[2][1] *= vPictUV[1];
        aUV[3][0] *= vPictUV[0];
        aUV[3][1] *= vPictUV[1];
    }
    for (i = 0; i < 4; i++) {
        LLMath_mat44fltMultiply(pMtx->m, &aPos[i], &aOut[i]);
        fProj = fDist / (fDist + aOut[i].z);
        aOut[i].x *= fProj;
        aOut[i].y *= fProj;
        aOut[i].z = fZ;
    }
    DS_vEnableZBufferUpdate(0);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_Flush();
    if (aColour[0][3] != 0.0f || aColour[1][3] != 0.0f || aColour[2][3] != 0.0f
        || aColour[3][3] != 0.0f) {
        if (pQuad->nTable == -1) {
            PR_vAddPrimsToDisplayList(GX_TRIANGLEFAN, &aOut[0].x, aColour[0], NULL, 4);
        } else {
            PR_vAddPrimsToDisplayList(GX_TRIANGLEFAN, &aOut[0].x, aColour[0], aUV[0], 4);
        }
    }
}

// Unpack pVtx into four-float arrays: its position (w 1), its texture coordinates (then 0, 1) and
// its colour, which is then scaled by pScale and offset by pAdd.
void UIPoly_UnpackVertex(FEVertex* pVtx, f32* pPos, f32* pUV, f32* pColour, f32* pScale, f32* pAdd) {
    pPos[0] = pVtx->fX;
    pPos[1] = pVtx->fY;
    pPos[2] = pVtx->fZ;
    pPos[3] = 1.0f;
    pUV[0] = pVtx->fU;
    pUV[1] = pVtx->fV;
    pUV[2] = 0.0f;
    pUV[3] = 1.0f;
    pColour[0] = pVtx->vColor[0];
    pColour[1] = pVtx->vColor[1];
    pColour[2] = pVtx->vColor[2];
    pColour[3] = pVtx->vColor[3];
    LLMath_MultiplyVec(pColour, pScale, pColour);
    LLMath_Add(pColour, pAdd, pColour);
}

// When a screen loads (UISPLUGIN_INITIALIZE, to the polygon and arc elements): if UI file entry (nTable,
// nEntry) is a picture entry and not a texture, decode its picture (UI_DecodeEntryPicture:
// entry nEntry of the picture table). nTable -1: no entry, nothing to do. The last three arguments
// are not read.
void UI_LoadEntryPicture(s16 nTable, s16 nEntry, s16 nA, int nUnused0, int nUnused1) {
    u32 uFlags;

    if (nTable == -1) return;
    uFlags = gpFrontEnd->pFile->pTables->apTables[nTable]->apEntries[nEntry]->uFlags;
    if (!(uFlags & UIFILEENTRY_TEXTURE) && (uFlags & UIFILEENTRY_PICTURE)) {
        UI_DecodeEntryPicture(nEntry);
    }
}

// Clear gbUIFirstMenuDraw (uiProcessInterface.c calls it on the first menu draw and at the menus'
// shutdown; nothing else happens there).
void UI_ClearFirstMenuDraw(void) {
    gbUIFirstMenuDraw = 0;
}

// When a screen unloads (UISPLUGIN_SHUTDOWN, to the polygon and arc elements): if UI file entry (nTable,
// nEntry) is a picture entry and not a texture, wait for the GPU (DL_vWaitForEndOfDrawing) and mark
// its picture to be freed (UI_MarkEntryPictureForFree; UI_FreeMarkedEntryPictures frees it at the
// end of the frame). The last three arguments are not read.
void UI_ReleaseEntryPicture(s16 nTable, s16 nEntry, s16 nA, int nUnused0, int nUnused1) {
    u32 uFlags;

    if (nTable == -1) return;
    uFlags = gpFrontEnd->pFile->pTables->apTables[nTable]->apEntries[nEntry]->uFlags;
    if (!(uFlags & UIFILEENTRY_TEXTURE) && (uFlags & UIFILEENTRY_PICTURE)) {
        DL_vWaitForEndOfDrawing();
        UI_MarkEntryPictureForFree(nEntry);
    }
}

// The polygon element's messages (the UI studio's plugin 0): UISPLUGIN_INITIALIZE decodes its
// picture, UISPLUGIN_DRAW draws it, UISPLUGIN_SHUTDOWN marks the picture to be freed; 0 sets corner
// pArgs[0]'s position (pArgs[1..3]), 1 its texture coordinates (pArgs[1..2]); 2 sets the colour
// (pArgs[1..3], red, green, blue) and 3 the alpha (pArgs[1]) of corner pArgs[0], or of all four for
// -1; 5 sets the UI file entry, unless pArgs[0] is -1: with bSplit 1 from one number (low 16 bits
// the entry, high 16 the table), else table pArgs[0], entry pArgs[1]; 6 is taken and ignored.
void UIPoly_ProcessMessage(FEQuad* pQuad, int nMsg, u32 bSplit, FEMsgArg* pArgs) {
    s16 nOld;

    switch (nMsg) {
    case UISPLUGIN_INITIALIZE:
        UI_LoadEntryPicture(pQuad->nTable, pQuad->nEntry, pQuad->nBankOffset, 0, 0);
        break;
    case UISPLUGIN_DRAW:
        UIPoly_Draw(pQuad, 0, 0);
        break;
    case UISPLUGIN_SHUTDOWN:
        UI_ReleaseEntryPicture(pQuad->nTable, pQuad->nEntry, pQuad->nBankOffset, 0, 0);
        break;
    case 0:
        pQuad->aVtx[pArgs[0].n].fX = pArgs[1].f;
        pQuad->aVtx[pArgs[0].n].fY = pArgs[2].f;
        pQuad->aVtx[pArgs[0].n].fZ = pArgs[3].f;
        break;
    case 1:
        pQuad->aVtx[pArgs[0].n].fU = pArgs[1].f;
        pQuad->aVtx[pArgs[0].n].fV = pArgs[2].f;
        break;
    case 3:
        if (pArgs[0].n == -1) {
            pQuad->aVtx[0].vColor[3] = pArgs[1].n;
            pQuad->aVtx[1].vColor[3] = pArgs[1].n;
            pQuad->aVtx[2].vColor[3] = pArgs[1].n;
            pQuad->aVtx[3].vColor[3] = pArgs[1].n;
        } else {
            pQuad->aVtx[pArgs[0].n].vColor[3] = pArgs[1].n;
        }
        break;
    case 2:
        if (pArgs[0].n == -1) {
            pQuad->aVtx[0].vColor[0] = pArgs[1].n;
            pQuad->aVtx[0].vColor[1] = pArgs[2].n;
            pQuad->aVtx[0].vColor[2] = pArgs[3].n;
            pQuad->aVtx[1].vColor[0] = pArgs[1].n;
            pQuad->aVtx[1].vColor[1] = pArgs[2].n;
            pQuad->aVtx[1].vColor[2] = pArgs[3].n;
            pQuad->aVtx[2].vColor[0] = pArgs[1].n;
            pQuad->aVtx[2].vColor[1] = pArgs[2].n;
            pQuad->aVtx[2].vColor[2] = pArgs[3].n;
            pQuad->aVtx[3].vColor[0] = pArgs[1].n;
            pQuad->aVtx[3].vColor[1] = pArgs[2].n;
            pQuad->aVtx[3].vColor[2] = pArgs[3].n;
        } else {
            pQuad->aVtx[pArgs[0].n].vColor[0] = pArgs[1].n;
            pQuad->aVtx[pArgs[0].n].vColor[1] = pArgs[2].n;
            pQuad->aVtx[pArgs[0].n].vColor[2] = pArgs[3].n;
        }
        break;
    case 5:
        if (pArgs[0].n != -1) {
            nOld = pQuad->nEntry;
            if (bSplit == 1) {
                pQuad->nEntry = pArgs[0].n;
                pQuad->nTable = (u32)pArgs[0].n >> 16;
            } else {
                pQuad->nEntry = pArgs[1].n;
                pQuad->nTable = pArgs[0].n;
            }
            // fake match: a no-op; the original compares the old nEntry with the new one here
            if (nOld == pQuad->nEntry) {
                return;
            }
        }
        break;
    case 6:
        break;
    }
}

// Run with the other set-ups before each hole (HoleLoader_PostHoleInit); empty.
void UI_InitForHole(void) {
}

// fake match: stands in for a function the original linker stripped. The pool has 512.0f and
// 448.0f (the screen size UI_DrawFullScreenPicture uses) before UI_InitLoadingBarTilePos's
// constants; its body is unknown.
static f32 fe_movies_StrippedFn2(f32 x) {
    return x + 448.0f + 512.0f;
}

// The loading bar's eight tile positions (gUILoadingBarTilePos): across the screen an eighth apart,
// all at height 0.839 (UI_DrawLoadingBarTile draws at them).
void UI_InitLoadingBarTilePos(void) {
    gUILoadingBarTilePos[0][0] = 0.0f;
    gUILoadingBarTilePos[0][1] = 0.839f;
    gUILoadingBarTilePos[1][0] = 0.125f;
    gUILoadingBarTilePos[1][1] = 0.839f;
    gUILoadingBarTilePos[2][0] = 0.25f;
    gUILoadingBarTilePos[2][1] = 0.839f;
    gUILoadingBarTilePos[3][0] = 0.375f;
    gUILoadingBarTilePos[3][1] = 0.839f;
    gUILoadingBarTilePos[4][0] = 0.5f;
    gUILoadingBarTilePos[4][1] = 0.839f;
    gUILoadingBarTilePos[5][0] = 0.625f;
    gUILoadingBarTilePos[5][1] = 0.839f;
    gUILoadingBarTilePos[6][0] = 0.75f;
    gUILoadingBarTilePos[6][1] = 0.839f;
    gUILoadingBarTilePos[7][0] = 0.875f;
    gUILoadingBarTilePos[7][1] = 0.839f;
}

// Load the loading bar's texture bank from FETextureMgr.c's copy of its 'txf2' object and
// take its first texture, unless SESSION_NO_LOADING_SCREEN is set.
void UI_LoadLoadingBarTexture(void) {
    if (gSession.uFlags & SESSION_NO_LOADING_SCREEN) return;
    gUILoadingBarBankSlot = TG_iAddTextureGroupFromStreamData(gpFEtmLoadingBarObject, NULL, 0);
    gpUILoadingBarBank = TG_spGetTextureGroup(gUILoadingBarBankSlot);
    gpUILoadingBarTexture = UI_GetTexBankFirstTexture(gpUILoadingBarBank);
}

// Decode the loading screen's picture from the 'load' object's data into gUILoadingScreen.pPicture,
// unless one is there.
static void UI_DecodeLoadingPicture(void) {
    if (gUILoadingScreen.pPicture == NULL) {
        gUILoadingScreen.pPicture = Pict_CreateFromMemory(gpFEtmLoadScreenData, gFEtmLoadScreenInfo.uSize);
    }
}

// Free the loading screen's picture UI_DecodeLoadingPicture decoded, unless
// SESSION_NO_LOADING_SCREEN is set.
void UI_FreeLoadingPicture(void) {
    if (!(gSession.uFlags & SESSION_NO_LOADING_SCREEN) && gUILoadingScreen.pPicture != NULL) {
        Pict_Destroy(gUILoadingScreen.pPicture);
        Pict_AfterDestroy_Empty();
        gUILoadingScreen.pPicture = NULL;
    }
}

// Free the loading bar's texture bank UI_LoadLoadingBarTexture loaded, unless
// SESSION_NO_LOADING_SCREEN is set.
void UI_FreeLoadingBarTexture(void) {
    if (gSession.uFlags & SESSION_NO_LOADING_SCREEN) return;
    TG_vFreeTextureGroupID(gUILoadingBarBankSlot);
}

// Set the loading screen up (gUILoadingScreen), unless SESSION_NO_LOADING_SCREEN is set or it is
// running already (bRunning): the clock now (TI_sRead), no bar tile shown yet (nLastTile -1), no
// time passed; nNumPlayers the number of players when a round is being set up (game type 4), else
// 0; the seconds per bar tile (fTileSecs, and the first tile's time fNextTile) (4.83 * nNumPlayers
// + 3.1) / 8. Then decode the loading picture (UI_DecodeLoadingPicture).
void UI_InitLoadingBar(void) {
    if (!(gSession.uFlags & SESSION_NO_LOADING_SCREEN) && !gUILoadingScreen.bRunning) {
        gUILoadingScreen.bRunning = 1;
        gUILoadingScreen.nLastTile = -1;
        gUILoadingScreen.fElapsed = 0.0f;
        gUILoadingScreen.uLastTime = TI_sRead();
        gUILoadingScreen.nUnread = 0;
        if (gSession.nGameType == GAMESTATE_IG_SETUP) {
            gUILoadingScreen.nNumPlayers = gSession.nNumPlayers;
        } else {
            gUILoadingScreen.nNumPlayers = 0;
        }
        gUILoadingScreen.fTileSecs = gUILoadingScreen.fNextTile =
            (4.83f * gUILoadingScreen.nNumPlayers + 3.1f) / 8.0f;
        gUILoadingScreen.fNextRedraw = 0.0f;
        UI_DecodeLoadingPicture();
    }
}

// One step of the loading screen while something streams in (StreamManager.c calls it between
// stream updates), unless SESSION_NO_LOADING_SCREEN is set. The seconds since the last step are
// added to fElapsed. Until fElapsed passes fNextTile the screen is redrawn only every 2 seconds
// (fNextRedraw); a redraw draws the loading picture over the whole screen and the bar tiles shown
// so far (0 to nLastTile, at most 8) in one frame. When fElapsed passes fNextTile (or no tile is
// shown yet) the next tile is shown (UI_ShowLoadingBarTile) and fNextTile moves on by fTileSecs.
// UI_LOADSCREEN_DONE ends it: every tile not yet shown is shown, a frame each, and bRunning is
// cleared.
void UI_DrawLoadingScreenAndProgressBar(UI_LoadScreen_state state) {
    f32 fSecs;
    int i;

    if (gSession.uFlags & SESSION_NO_LOADING_SCREEN) return;
    if (state == UI_LOADSCREEN_DONE) {
        gUILoadingScreen.bRunning = 0;
    }
    gUILoadingScreen.uTime = TI_sRead();
    fSecs = TI_fConvertTimeDifToSeconds(gUILoadingScreen.uTime, gUILoadingScreen.uLastTime);
    gUILoadingScreen.uLastTime = gUILoadingScreen.uTime;
    gUILoadingScreen.fElapsed += fabsf(fSecs);
    if (state != UI_LOADSCREEN_DONE && gUILoadingScreen.fElapsed <= gUILoadingScreen.fNextTile) {
        if (gUILoadingScreen.fElapsed > gUILoadingScreen.fNextRedraw) {
            gUILoadingScreen.fNextRedraw += 2.0f;
        } else {
            return;
        }
    }
    Displ_FrameStart();
    UI_DrawFullScreenPicture(gUILoadingScreen.pPicture, 1.0f);
    if (gUILoadingScreen.nLastTile >= 0) {
        for (i = 0; i <= gUILoadingScreen.nLastTile; i++) {
            if (i >= 8) break;
            UI_DrawLoadingBarTile(i);
        }
    }
    Displ_FrameEnd();
    LLObj_EndFrame_Empty();
    Displ_WaitFrameEmpty();
    Gaud_Cycle();
    DL_vWaitForEndOfDrawing();
    if (gUILoadingScreen.fElapsed > gUILoadingScreen.fNextTile || gUILoadingScreen.nLastTile == -1) {
        if (gUILoadingScreen.fElapsed > gUILoadingScreen.fNextTile) {
            gUILoadingScreen.fNextTile += gUILoadingScreen.fTileSecs;
        }
        if (++gUILoadingScreen.nLastTile >= 8) return;
        UI_ShowLoadingBarTile(gUILoadingScreen.nLastTile);
    }
    if (state == UI_LOADSCREEN_DONE) {
        if (gUILoadingScreen.nLastTile < 0) {
            gUILoadingScreen.nLastTile = 0;
        }
        if (gUILoadingScreen.nLastTile > 7) {
            gUILoadingScreen.nLastTile = 7;
        }
        for (i = gUILoadingScreen.nLastTile + 1; i < 8; i++) {
            UI_ShowLoadingBarTile(i);
        }
        gUILoadingScreen.bRunning = 0;
    }
}

// Draw loading-bar tile nTile in a frame of its own (start the frame, draw the tile, end the frame,
// step the audio).
static void UI_ShowLoadingBarTile(s32 nTile) {
    Displ_FrameStart();
    UI_DrawLoadingBarTile(nTile);
    Displ_FrameEnd();
    Displ_WaitFrameEmpty();
    LLObj_EndFrame_Empty();
    Gaud_Cycle();
}

// Draw tile nPoint of the loading bar at point nPoint of gUILoadingBarTilePos, an eighth of the
// screen wide and 0.142 high, from the loading bar's texture: tiles 0-3 come from its top half, 4-7
// from its bottom half (their u runs past 1 and wraps).
static void UI_DrawLoadingBarTile(int nPoint) {
    f32 afColour[4];
    f32 afXY[8];
    f32 afUV[8];

    RenderView_SetViewport(0.0f, 0.0f, 1.0f, 1.0f);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    PR_vSetCurrentUsage(PR_USAGE_2D);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetBankTexture(gpUILoadingBarBank, gpUILoadingBarTexture);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    RenderState_Flush();
    afColour[0] = 0.5f;
    afColour[3] = 0.25f;        // overwritten at once
    afColour[1] = 0.5f;
    afColour[2] = 0.5f;
    afColour[3] = 0.5f;
    PR_vSetCurrentColor(afColour);
    PR_vFillVerticesWith2DRect(afXY, NULL, gUILoadingBarTilePos[nPoint][0], gUILoadingBarTilePos[nPoint][1],
                gUILoadingBarTilePos[nPoint][0] + 0.125f, gUILoadingBarTilePos[nPoint][1] + 0.142f);
    if (nPoint < 4) {
        afUV[0] = 0.25f * nPoint;
        afUV[1] = 0.0f;
        afUV[2] = 0.0f;
        afUV[3] = 0.0f;
        afUV[4] = 0.25f + 0.25f * nPoint;
        afUV[5] = 0.5f;
        afUV[6] = 0.0f;
        afUV[7] = 0.0f;
    } else {
        afUV[0] = 0.25f * nPoint;
        afUV[1] = 0.5f;
        afUV[2] = 0.0f;
        afUV[3] = 0.0f;
        afUV[4] = 0.25f + 0.25f * nPoint;
        afUV[5] = 1.0f;
        afUV[6] = 0.0f;
        afUV[7] = 0.0f;
    }
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, afXY, NULL, afUV, 2);
}

// Show the loading screen's picture for 30 frames, fading in (UI_FadeInLoadingScreen), then unbind
// the texture. GoEntry.c calls it as the menus hand over to a round and after each hole (not in the
// demo).
void UI_ShowLoadingScreen(void) {
    UI_FadeInLoadingScreen(30);
    RenderState_SetBankTexture(0, 0);
    RenderState_Flush();
}

// Decode the loading screen's picture from the 'load' object's data, show it for nFrames frames
// fading in over 30 (UI_ShowPictureFadingIn), wait for the GPU (DL_vWaitForEndOfDrawing), then free it.
static void UI_FadeInLoadingScreen(int nFrames) {
    LLPict* pPict;

    pPict = Pict_CreateFromMemory(gpFEtmLoadScreenData, gFEtmLoadScreenInfo.uSize);
    UI_ShowPictureFadingIn(pPict, nFrames, 1.0f / 30.0f);
    DL_vWaitForEndOfDrawing();
    Pict_Destroy(pPict);
    Pict_AfterDestroy_Empty();
}

// The demo's screen between holes (GoEntry.c calls it in the demo where it otherwise calls
// UI_ShowLoadingScreen): the picture of entry 0 of the UI file's picture table, shown for 30 frames
// fading in, then freed. The 600 calls to Displ_WaitFrameEmpty after it do nothing (it is
// empty). Then the texture is unbound.
void UI_ShowDemoLoadingScreen(void) {
    int i = 0;
    LLPict* pPict;
    UIFileEntry* pEntry;
    UIPictureData* pData;

    pEntry = gpFrontEnd->pFile->pTables->apTables[gUIState.nPictureTable]->apEntries[0];
    pData = pEntry->pResource;
    pEntry->pColorOrPict = (u8*)Pict_CreateFromMemory(pData->aData, pData->uSize);
    pPict = (LLPict*)pEntry->pColorOrPict;
    RenderState_SetPicture(pPict);
    UI_ShowPictureFadingIn(pPict, 30, 1.0f / 30.0f);
    DL_vWaitForEndOfDrawing();
    Pict_Destroy((LLPict*)pEntry->pColorOrPict);
    pEntry->pColorOrPict = NULL;
    Pict_AfterDestroy_Empty();
    for (; i < 600; i++) {
        Displ_WaitFrameEmpty();
    }
    RenderState_SetBankTexture(0, 0);
    RenderState_Flush();
}

// Called by GoEntry.c each time the menus start (game type 3), before the intro movie; empty.
void UI_OnFrontEndStart(void) {
}

// The start-up movies, as the start-up UI (game type 1, EXITMODE_NORMAL) shuts down (uiProcessInterface.c
// UI_CloseInterface): "eas", then, except in the demo set-up (SESSION_DEMO_SETUP), one of the two
// cameo movies "tigcam01" / "tigcam02" at random (any button skips it); then the first 'LEGL'
// picture startUp.c kept, shown for 180 frames (fading in over 30) and freed.
void UI_PlayStartUpMovies(void) {
    char szPath[0x40];
    char szName[0x40];
    LLPict* pPict;

    FE_MakeMoviePath("eas", szPath);
    LLVideo_PlayFile(szPath, NULL, 0, 0);
    if (!(gSession.uFlags & SESSION_DEMO_SETUP)) {
        sprintf(szName, "tigcam%02d", (s16)((Misc_RandFunc(RANDOM_GAME) & 1) + 1));
        FE_MakeCameoMoviePath(szName, szPath);
        LLVideo_PlayFile(szPath, FE_IsMovieSkipPressed, 0, 0);
    }
    pPict = Pict_CreateFromMemory(gpLegalPicture, gLegalPictureSize);
    UI_ShowPictureFadingIn(pPict, 180, 1.0f / 30.0f);
    DL_vWaitForEndOfDrawing();
    Pict_Destroy(pPict);
    Circular_MemFreeFunc(gpLegalPicture);
    gpLegalPicture = NULL;
}

// Show pPict over the whole screen for nFrames frames, a frame each (with the audio stepped and the
// disc checked, DiscError_WaitForDrive), its alpha rising by fStep a frame from 0 up to 1.
static void UI_ShowPictureFadingIn(LLPict* pPict, int nFrames, f32 fStep) {
    f32 fAlpha = 0.0f;
    int i;

    for (i = 0; i < nFrames; i++) {
        Displ_FrameStart();
        fAlpha += fStep;
        if (fAlpha > 1.0f) {
            fAlpha = 1.0f;
        }
        UI_DrawFullScreenPicture(pPict, fAlpha);
        Displ_FrameEnd();
        Displ_WaitFrameEmpty();
        LLObj_EndFrame_Empty();
        Gaud_Cycle();
        DiscError_WaitForDrive();
    }
}

// Draw pPict over the whole 512 x 448 screen at alpha fAlpha (colour 0.5, the renderer's full
// strength, alpha 0.5 * fAlpha), through a frame buffer of its own, then put the previous frame
// buffer back.
static void UI_DrawFullScreenPicture(LLPict* pPict, f32 fAlpha) {
    f32 afColour[4];
    f32 afXY[8];
    f32 afUV[8];
    FB_SFrameBuffer frameBuf;
    FB_SFrameBuffer* pOldFrameBuffer;

    RenderState_SetPicture(pPict);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    pOldFrameBuffer = RC_spGetCurrentRenderCtxFrameBuffer();
    FB_vSetFrameBuffer(&frameBuf, 0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, 1.0f, 1.0f);
    UI_SetCurrentRenderCtxFrameBuffer(&frameBuf);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_Flush();
    afColour[0] = 0.5f;
    afColour[1] = 0.5f;
    afColour[2] = 0.5f;
    afColour[3] = 0.5f * fAlpha;
    PR_vFillVerticesWith2DRect(NULL, afXY, 0.0f, 0.0f, 1.0f, 1.0f);
    RenderView_MakePictUV(afUV, pPict);
    PR_vSetCurrentColor(afColour);
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, afXY, NULL, afUV, 2);
    UI_SetCurrentRenderCtxFrameBuffer(pOldFrameBuffer);
}

// Before a movie (FE_Manager.c FE_PreMovieSetup): free the pixel data
// (TX_vFreeTextureDataInTextureGroup) of each 'txf2' texture bank whose gUITxf2BankState
// nFreeBeforeMovie is positive, waiting for the GPU first. Nothing makes it positive
// (FE_Manager.c only clears it), so nothing is freed.
void UI_FreeTxf2BankPixels(void) {
    int i;

    for (i = 0; i < FETM_NUM_BANKS; i++) {
        if (gUITxf2BankState[i].nFreeBeforeMovie > 0) {
            DL_vWaitForEndOfDrawing();
            TX_vFreeTextureDataInTextureGroup(gFEtmBanks[i]);
        }
    }
}

// Called after a movie (FE_Manager.c FE_PostMovieSetup); empty.
void UI_RestoreAfterMovie(void) {
}

// The depth the menu UI's polygons and arcs are drawn at: 1 in a round, else 0.
f32 UI_GetDrawDepth(void) {
    if (gpFrontEnd != NULL) {
        return gpFrontEnd->fDrawDepth;
    }
    return 0.0f;
}

// The texture coordinates of pPict's far corner (fMaxU, fMaxV: how much of its texture the picture
// fills), then 0 and 1.
void UI_GetPictureUVScale(f32* pOut, LLPict* pPict) {
    pOut[0] = pPict->fMaxU;
    pOut[1] = pPict->fMaxV;
    pOut[2] = 0.0f;
    pOut[3] = 1.0f;
}

// b + a into out (four floats)
static asm void LLMath_Add(register f32* pA, register f32* pB, register f32* pOut) {
    nofralloc
    psq_l  f0, 0(pA), 0, 0
    psq_l  f1, 8(pA), 0, 0
    psq_l  f2, 0(pB), 0, 0
    psq_l  f3, 8(pB), 0, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(pOut), 0, 0
    psq_st f3, 8(pOut), 0, 0
    blr
}

// Makes spFrameBuffer_p the current render context's frame buffer (GoRenderCtx_Gc.c
// RC_vSetRenderCtxFrameBuffer).
static void UI_SetCurrentRenderCtxFrameBuffer(FB_SFrameBuffer* spFrameBuffer_p) {
    RC_vSetRenderCtxFrameBuffer(*gppCurrentRenderCtx, spFrameBuffer_p);
}

TX_STextureGroupTexture* UI_GetTexBankFirstTexture(TX_STextureGroup* pBank) {
    return pBank->pTextures;
}
