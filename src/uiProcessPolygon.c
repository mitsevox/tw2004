// uiProcessPolygon.c: the menu UI's polygon element, a four-cornered piece of a screen in a color, a
// texture or a picture; the loading screen with its progress bar; and the start-up movies and the
// full-screen pictures.

#include "game_types.h"
#include "llpict.h"
#include "frontend/fe.h"
#include "game/frontend.h"
#include "llvideo.h"
#include "core/startup.h"
#include "frontend/uisvec.h"
#include "unsorted/cull.h"
#include "game.h"

// Per texture bank of the menus (gFEtmBanks): whether leaving the menus marks it in gUITxf2BankState.
// Nothing sets one.
u32 gUITxf2BankMarkOnExit[FETM_NUM_BANKS];
UITxf2BankState gUITxf2BankState[FETM_NUM_BANKS];
UILoadingScreen gUILoadingScreen;
f32 gUILoadingBarTilePositions[UILOADINGBAR_NUM_TILES][2];  // top left corners, as fractions of the screen

// What the controls around a polygon add to its colors and multiply them by (UIPoly_Draw sets them).
f32* gpUIPolyColorAdd;
f32* gpUIPolyColorMul;
TX_STextureGroupTexture* gpUILoadingBarTexture;
TX_STextureGroup* gpUILoadingBarBank;

u8 gbUIFirstMenuDraw = 1;               // the menus have not been drawn yet
f32 gFEUnreadLockedGolferShade = 0.25f; // 0.2 after the menus ask about a locked golfer, 0 after any other
int gUILoadingBarBankSlot = -1;         // gpUILoadingBarBank's texture group slot

static void LLMath_Add(const f32* src1, const f32* src2, f32* dest);
static void UI_DrawFullScreenPicture(LLPict* pPict, f32 fAlpha);
static void UI_ShowPicture(LLPict* pPict, int nFrames, f32 fStep);
static void UIPoly_Draw(FEQuad* pQuad, int nUnused0, int nUnused1);
static void UI_DrawLoadingBarTile(int nTile);
static void UI_ShowLoadingBarTile(s32 nTile);
static void UI_ShowLoadingPicture(int nFrames);
static void UI_SetCurrentRenderCtxFrameBuffer(FB_SFrameBuffer* spFrameBuffer_p);

static f32 UIPoly_OrderConstants(f32 x) {   // fake match: never called, orders the float constants
    return x + 1.0f;
}

// Copies a corner, with its color changed by the colors of the controls around the polygon. Without
// bKeepColor it is white, and only its alpha is changed.
static void UIPoly_TintVertex(FEVertex* pSrc, FEVertex* pDst, u8 bKeepColor) {
    memcpy(pDst, pSrc, sizeof(FEVertex));
    if (bKeepColor) {
        pDst->vColor[0] = gpUIPolyColorMul[0] * (pSrc->vColor[0] + gpUIPolyColorAdd[0]);
        pDst->vColor[1] = gpUIPolyColorMul[1] * (pSrc->vColor[1] + gpUIPolyColorAdd[1]);
        pDst->vColor[2] = gpUIPolyColorMul[2] * (pSrc->vColor[2] + gpUIPolyColorAdd[2]);
        pDst->vColor[3] = gpUIPolyColorMul[3] * (pSrc->vColor[3] + gpUIPolyColorAdd[3]);
    } else {
        pDst->vColor[0] = 0xFF;
        pDst->vColor[1] = 0xFF;
        pDst->vColor[2] = 0xFF;
        pDst->vColor[3] = gpUIPolyColorMul[3] * (pSrc->vColor[3] + gpUIPolyColorAdd[3]);
    }
}

// Draws a polygon, with the texture or picture of its UI file entry if it has one. A color of the front
// end's color table, if it names one, replaces its corners' own colors for good. The corners go through the
// UI's transform and are put in perspective, and the colors take the color scale and the added color of the
// control the polygon is in. Nothing is drawn when all four corners are transparent. That is all the colors
// do for a picture, which is otherwise drawn opaque and in its own colors.
static void UIPoly_Draw(FEQuad* pQuad, int nUnused0, int nUnused1) {
    FEVertex aVerts[4];
    Vec4 aPositions[4];
    Vec4 aScreenPositions[4];
    f32 aTexCoords[4][4];
    f32 aColors[4][4];
    f32 vColorScale[4];
    f32 vColorAdd[4];
    f32 vPictScale[4];  // u and v, then two that are not used
    f32 fViewDistance;
    f32 fDepth;
    f32 fPerspective;
    UIFileEntry* pEntry;
    LLPict* pPict;
    UITransform* pTransform;
    UITransform* pScaleTransform;
    UITransform* pAddTransform;
    TX_STextureGroup* pBank;
    TX_STextureGroupTexture* pTex;
    char* szName;
    int nBank;
    s16 nColor;
    u8 bKeepColors;
    int i;

    fViewDistance = UITransform_GetViewParams()->fDistance;
    fDepth = UI_GetDrawDepth();
    pTransform = UITransform_GetCurrent();
    pScaleTransform = UITransform_GetCurrent();
    pAddTransform = UITransform_GetCurrent();
    gpUIPolyColorMul = &UISGetColorMultipler()->r;
    gpUIPolyColorAdd = &UISGetColorAdditive()->r;
    bKeepColors = 1;
    if (pQuad->nTable != -1) {
        pEntry = gpFrontEnd->pFile->pTables->apTables[pQuad->nTable]->apEntries[pQuad->nEntry];
        szName = pEntry->szName;
        if (pEntry->uFlags & UIFILEENTRY_TEXTURE) {
            if (gSession.nGameType == GAMESTATE_FE_RUN) {
                pBank = gFEtmBanks[pQuad->nEntry];
                pTex = UI_GetTexBankFirstTexture(pBank);
                RenderState_SetBankTexture(pBank, pTex);
            } else {
                nBank = UI_GetTextureBankIndex(szName);
                RenderState_SetBankTexture(gpFrontEnd->pTextureBanks->apTextureBanks[nBank],
                                           pEntry->pResource);
            }
            if (!(pQuad->uFlags & FEQUAD_KEEP_COLORS)) {
                bKeepColors = 0;
            }
        } else if (pEntry->uFlags & UIFILEENTRY_PICTURE) {
            pPict = pEntry->pPict;
            RenderState_SetPicture(pPict);
        }
        RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    } else {
        RenderState_SetDrawFlags(DS_DRAW_BLENDED);
    }
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    vColorScale[0] = (1.0f / 511.0f) * pScaleTransform->colorScale.r;
    vColorScale[1] = (1.0f / 511.0f) * pScaleTransform->colorScale.g;
    vColorScale[2] = (1.0f / 511.0f) * pScaleTransform->colorScale.b;
    vColorScale[3] = (1.0f / 511.0f) * pScaleTransform->colorScale.a;
    vColorAdd[0] = pAddTransform->vColorAdd[0];
    vColorAdd[1] = pAddTransform->vColorAdd[1];
    vColorAdd[2] = pAddTransform->vColorAdd[2];
    vColorAdd[3] = pAddTransform->fAlphaAdd;
    nColor = pQuad->nColor;
    if (gpFrontEnd->pColorTable != NULL && nColor < (s16)gpFrontEnd->pColorTable->nCount && nColor != -1) {
        // alpha, blue, green, red
        pQuad->aVerts[0].vColor[3] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[0];
        pQuad->aVerts[1].vColor[3] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[0];
        pQuad->aVerts[2].vColor[3] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[0];
        pQuad->aVerts[3].vColor[3] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[0];
        pQuad->aVerts[0].vColor[2] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[1];
        pQuad->aVerts[1].vColor[2] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[1];
        pQuad->aVerts[2].vColor[2] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[1];
        pQuad->aVerts[3].vColor[2] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[1];
        pQuad->aVerts[0].vColor[1] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[2];
        pQuad->aVerts[1].vColor[1] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[2];
        pQuad->aVerts[2].vColor[1] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[2];
        pQuad->aVerts[3].vColor[1] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[2];
        pQuad->aVerts[0].vColor[0] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[3];
        pQuad->aVerts[1].vColor[0] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[3];
        pQuad->aVerts[2].vColor[0] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[3];
        pQuad->aVerts[3].vColor[0] = gpFrontEnd->pColorTable->apEntries[nColor]->pColor[3];
    }
    UIPoly_TintVertex(&pQuad->aVerts[0], &aVerts[0], bKeepColors);
    UIPoly_TintVertex(&pQuad->aVerts[1], &aVerts[1], bKeepColors);
    UIPoly_TintVertex(&pQuad->aVerts[2], &aVerts[2], bKeepColors);
    UIPoly_TintVertex(&pQuad->aVerts[3], &aVerts[3], bKeepColors);
    UIPoly_UnpackVertex(&aVerts[0], &aPositions[0].x, aTexCoords[0], aColors[0], vColorScale, vColorAdd);
    UIPoly_UnpackVertex(&aVerts[1], &aPositions[1].x, aTexCoords[1], aColors[1], vColorScale, vColorAdd);
    UIPoly_UnpackVertex(&aVerts[2], &aPositions[2].x, aTexCoords[2], aColors[2], vColorScale, vColorAdd);
    UIPoly_UnpackVertex(&aVerts[3], &aPositions[3].x, aTexCoords[3], aColors[3], vColorScale, vColorAdd);
    if (pQuad->nTable != -1 && (pEntry->uFlags & UIFILEENTRY_PICTURE)) {
        // a picture fills only part of its texture
        UI_GetPictureUVScale(vPictScale, pPict);
        aTexCoords[0][0] *= vPictScale[0];
        aTexCoords[0][1] *= vPictScale[1];
        aTexCoords[1][0] *= vPictScale[0];
        aTexCoords[1][1] *= vPictScale[1];
        aTexCoords[2][0] *= vPictScale[0];
        aTexCoords[2][1] *= vPictScale[1];
        aTexCoords[3][0] *= vPictScale[0];
        aTexCoords[3][1] *= vPictScale[1];
    }
    for (i = 0; i < 4; i++) {
        LLMath_mat44fltMultiply(pTransform->m, &aPositions[i], &aScreenPositions[i]);
        fPerspective = fViewDistance / (fViewDistance + aScreenPositions[i].z);
        aScreenPositions[i].x *= fPerspective;
        aScreenPositions[i].y *= fPerspective;
        aScreenPositions[i].z = fDepth;
    }
    DS_vEnableZBufferUpdate(0);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    RenderState_Flush();
    if (aColors[0][3] != 0.0f || aColors[1][3] != 0.0f || aColors[2][3] != 0.0f
        || aColors[3][3] != 0.0f) {
        if (pQuad->nTable == -1) {
            PR_vAddPrimsToDisplayList(GX_TRIANGLEFAN, &aScreenPositions[0].x, aColors[0], NULL, 4);
        } else {
            PR_vAddPrimsToDisplayList(GX_TRIANGLEFAN, &aScreenPositions[0].x, aColors[0], aTexCoords[0], 4);
        }
    }
}

// Unpacks a corner into the arrays it is drawn from: its position, its texture coordinates and its color,
// scaled and then added to.
void UIPoly_UnpackVertex(FEVertex* pVertex, f32* pPosition, f32* pTexCoords, f32* pColor, f32* pColorScale,
                         f32* pColorAdd) {
    pPosition[0] = pVertex->fX;
    pPosition[1] = pVertex->fY;
    pPosition[2] = pVertex->fZ;
    pPosition[3] = 1.0f;
    pTexCoords[0] = pVertex->fU;
    pTexCoords[1] = pVertex->fV;
    pTexCoords[2] = 0.0f;
    pTexCoords[3] = 1.0f;
    pColor[0] = pVertex->vColor[0];
    pColor[1] = pVertex->vColor[1];
    pColor[2] = pVertex->vColor[2];
    pColor[3] = pVertex->vColor[3];
    LLMath_MultiplyVec(pColor, pColorScale, pColor);
    LLMath_Add(pColor, pColorAdd, pColor);
}

// Decodes the picture of a polygon or an arc as its screen loads, if its UI file entry is one. nTable is
// -1 for an element with no entry.
void UI_LoadEntryPicture(s16 nTable, s16 nEntry, s16 nBankOffset, int nUnused0, int nUnused1) {
    u32 uFlags;

    if (nTable == -1) return;
    uFlags = gpFrontEnd->pFile->pTables->apTables[nTable]->apEntries[nEntry]->uFlags;
    if (!(uFlags & UIFILEENTRY_TEXTURE) && (uFlags & UIFILEENTRY_PICTURE)) {
        UI_DecodeEntryPicture(nEntry);
    }
}

void UI_ClearFirstMenuDraw(void) {
    gbUIFirstMenuDraw = 0;
}

// Marks the picture of a polygon or an arc to be freed at the end of the frame, as its screen unloads, once
// the GPU has finished drawing.
void UI_ReleaseEntryPicture(s16 nTable, s16 nEntry, s16 nBankOffset, int nUnused0, int nUnused1) {
    u32 uFlags;

    if (nTable == -1) return;
    uFlags = gpFrontEnd->pFile->pTables->apTables[nTable]->apEntries[nEntry]->uFlags;
    if (!(uFlags & UIFILEENTRY_TEXTURE) && (uFlags & UIFILEENTRY_PICTURE)) {
        DL_vWaitForEndOfDrawing();
        UI_MarkEntryPictureForFree(nEntry);
    }
}

// Handles a polygon's messages: the UI Studio library's own, where its picture is decoded as the screen
// loads and marked to be freed as it unloads, and those a screen's script sends to set up the polygon
// (UIPolyMessage). pArgs holds the values that come with the message.
void UIPoly_ProcessMessage(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn) {
    FEQuad* pQuad = pObjData;
    MsgArg* pArgs = pParam;
    s16 nOldEntry;

    switch (ProcessID) {
    case UISPLUGIN_INITIALIZE:
        UI_LoadEntryPicture(pQuad->nTable, pQuad->nEntry, pQuad->nBankOffset, 0, 0);
        break;
    case UISPLUGIN_DRAW:
        UIPoly_Draw(pQuad, 0, 0);
        break;
    case UISPLUGIN_SHUTDOWN:
        UI_ReleaseEntryPicture(pQuad->nTable, pQuad->nEntry, pQuad->nBankOffset, 0, 0);
        break;
    case UIPOLY_SET_POSITION:
        pQuad->aVerts[pArgs[0].i].fX = pArgs[1].f;
        pQuad->aVerts[pArgs[0].i].fY = pArgs[2].f;
        pQuad->aVerts[pArgs[0].i].fZ = pArgs[3].f;
        break;
    case UIPOLY_SET_TEXTURE_COORDS:
        pQuad->aVerts[pArgs[0].i].fU = pArgs[1].f;
        pQuad->aVerts[pArgs[0].i].fV = pArgs[2].f;
        break;
    case UIPOLY_SET_ALPHA:
        if (pArgs[0].i == UIPOLY_ALL_CORNERS) {
            pQuad->aVerts[0].vColor[3] = pArgs[1].i;
            pQuad->aVerts[1].vColor[3] = pArgs[1].i;
            pQuad->aVerts[2].vColor[3] = pArgs[1].i;
            pQuad->aVerts[3].vColor[3] = pArgs[1].i;
        } else {
            pQuad->aVerts[pArgs[0].i].vColor[3] = pArgs[1].i;
        }
        break;
    case UIPOLY_SET_COLOR:
        if (pArgs[0].i == UIPOLY_ALL_CORNERS) {
            pQuad->aVerts[0].vColor[0] = pArgs[1].i;
            pQuad->aVerts[0].vColor[1] = pArgs[2].i;
            pQuad->aVerts[0].vColor[2] = pArgs[3].i;
            pQuad->aVerts[1].vColor[0] = pArgs[1].i;
            pQuad->aVerts[1].vColor[1] = pArgs[2].i;
            pQuad->aVerts[1].vColor[2] = pArgs[3].i;
            pQuad->aVerts[2].vColor[0] = pArgs[1].i;
            pQuad->aVerts[2].vColor[1] = pArgs[2].i;
            pQuad->aVerts[2].vColor[2] = pArgs[3].i;
            pQuad->aVerts[3].vColor[0] = pArgs[1].i;
            pQuad->aVerts[3].vColor[1] = pArgs[2].i;
            pQuad->aVerts[3].vColor[2] = pArgs[3].i;
        } else {
            pQuad->aVerts[pArgs[0].i].vColor[0] = pArgs[1].i;
            pQuad->aVerts[pArgs[0].i].vColor[1] = pArgs[2].i;
            pQuad->aVerts[pArgs[0].i].vColor[2] = pArgs[3].i;
        }
        break;
    case UIPOLY_SET_ENTRY:
        if (pArgs[0].i != -1) {
            nOldEntry = pQuad->nEntry;
            if (nParam == 1) {
                pQuad->nEntry = pArgs[0].i;
                pQuad->nTable = (u32)pArgs[0].i >> 16;
            } else {
                pQuad->nEntry = pArgs[1].i;
                pQuad->nTable = pArgs[0].i;
            }
            if (nOldEntry == pQuad->nEntry) {
                return;
            }
        }
        break;
    case UIPOLY_IGNORED_6:
        break;
    }
}

// Called before each hole, with the set-up of the other systems.
void UI_InitForHole_Empty(void) {
}

static f32 UI_OrderLoadingBarConstants(f32 x) {   // fake match: never called, orders the float constants
    return x + 448.0f + 512.0f;
}

// Lays the loading bar's tiles out side by side across the screen, near its bottom.
void UI_InitLoadingBarTilePositions(void) {
    gUILoadingBarTilePositions[0][0] = 0.0f;
    gUILoadingBarTilePositions[0][1] = 0.839f;
    gUILoadingBarTilePositions[1][0] = 0.125f;
    gUILoadingBarTilePositions[1][1] = 0.839f;
    gUILoadingBarTilePositions[2][0] = 0.25f;
    gUILoadingBarTilePositions[2][1] = 0.839f;
    gUILoadingBarTilePositions[3][0] = 0.375f;
    gUILoadingBarTilePositions[3][1] = 0.839f;
    gUILoadingBarTilePositions[4][0] = 0.5f;
    gUILoadingBarTilePositions[4][1] = 0.839f;
    gUILoadingBarTilePositions[5][0] = 0.625f;
    gUILoadingBarTilePositions[5][1] = 0.839f;
    gUILoadingBarTilePositions[6][0] = 0.75f;
    gUILoadingBarTilePositions[6][1] = 0.839f;
    gUILoadingBarTilePositions[7][0] = 0.875f;
    gUILoadingBarTilePositions[7][1] = 0.839f;
}

// Loads the loading bar's texture, from the copy FETextureMgr.c keeps of its object.
void UI_LoadLoadingBarTexture(void) {
    if (gSession.uFlags & SESSION_NO_LOADING_SCREEN) return;
    gUILoadingBarBankSlot = TG_iAddTextureGroupFromStreamData(gpFEtmLoadingBarObject, NULL, 0);
    gpUILoadingBarBank = TG_spGetTextureGroup(gUILoadingBarBankSlot);
    gpUILoadingBarTexture = UI_GetTexBankFirstTexture(gpUILoadingBarBank);
}

// Decodes the loading screen's picture, if it is not decoded yet.
static void UI_DecodeLoadingPicture(void) {
    if (gUILoadingScreen.pPicture == NULL) {
        gUILoadingScreen.pPicture = Pict_CreateFromMemory(gpFEtmLoadScreenData, gFEtmLoadScreenInfo.uSize);
    }
}

// Frees the picture UI_DecodeLoadingPicture decoded.
void UI_FreeLoadingPicture(void) {
    if (!(gSession.uFlags & SESSION_NO_LOADING_SCREEN) && gUILoadingScreen.pPicture != NULL) {
        Pict_Destroy(gUILoadingScreen.pPicture);
        Pict_AfterDestroy_Empty();
        gUILoadingScreen.pPicture = NULL;
    }
}

// Frees the loading bar's texture with its bank.
void UI_FreeLoadingBarTexture(void) {
    if (gSession.uFlags & SESSION_NO_LOADING_SCREEN) return;
    TG_vFreeTextureGroupID(gUILoadingBarBankSlot);
}

// Starts the loading screen, with no tile of its bar shown yet, unless it is running already. The bar is
// timed, not measured: each tile stands for an eighth of 3.1 seconds, and of 4.83 more for each player when a
// round is being set up.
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
            (4.83f * gUILoadingScreen.nNumPlayers + 3.1f) / UILOADINGBAR_NUM_TILES;
        gUILoadingScreen.fNextRedraw = 0.0f;
        UI_DecodeLoadingPicture();
    }
}

// A step of the loading screen, taken over and over while files stream in. When the next tile of the bar is
// due (the first is at once), the screen is drawn again with the tiles shown so far, and then the new tile in
// a frame of its own; until then the screen is only drawn again every 2 seconds. UI_LOADSCREEN_DONE shows
// all the tiles that are left, a frame each, and ends the loading screen.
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
            if (i >= UILOADINGBAR_NUM_TILES) break;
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
        if (++gUILoadingScreen.nLastTile >= UILOADINGBAR_NUM_TILES) return;
        UI_ShowLoadingBarTile(gUILoadingScreen.nLastTile);
    }
    if (state == UI_LOADSCREEN_DONE) {
        if (gUILoadingScreen.nLastTile < 0) {
            gUILoadingScreen.nLastTile = 0;
        }
        if (gUILoadingScreen.nLastTile > UILOADINGBAR_NUM_TILES - 1) {
            gUILoadingScreen.nLastTile = UILOADINGBAR_NUM_TILES - 1;
        }
        for (i = gUILoadingScreen.nLastTile + 1; i < UILOADINGBAR_NUM_TILES; i++) {
            UI_ShowLoadingBarTile(i);
        }
        gUILoadingScreen.bRunning = 0;
    }
}

// Draws a tile of the loading bar in a frame of its own.
static void UI_ShowLoadingBarTile(s32 nTile) {
    Displ_FrameStart();
    UI_DrawLoadingBarTile(nTile);
    Displ_FrameEnd();
    Displ_WaitFrameEmpty();
    LLObj_EndFrame_Empty();
    Gaud_Cycle();
}

// Draws a tile of the loading bar. The first four tiles show the top half of its texture, a quarter of the
// width each, and the last four the bottom half.
static void UI_DrawLoadingBarTile(int nTile) {
    f32 vColor[4];
    f32 aCorners[8];
    f32 aTexCoords[8];

    RenderView_SetViewport(0.0f, 0.0f, 1.0f, 1.0f);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    PR_vSetCurrentUsage(PR_USAGE_2D);
    DS_vEnableZBufferUpdate(0);
    RenderState_SetBankTexture(gpUILoadingBarBank, gpUILoadingBarTexture);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    RenderState_Flush();
    vColor[0] = 0.5f;
    vColor[3] = 0.25f;
    vColor[1] = 0.5f;
    vColor[2] = 0.5f;
    vColor[3] = 0.5f;
    PR_vSetCurrentColor(vColor);
    PR_vFillVerticesWith2DRect(aCorners, NULL,
                        gUILoadingBarTilePositions[nTile][0], gUILoadingBarTilePositions[nTile][1],
                        gUILoadingBarTilePositions[nTile][0] + 0.125f,
                        gUILoadingBarTilePositions[nTile][1] + 0.142f);
    if (nTile < UILOADINGBAR_NUM_TILES / 2) {
        aTexCoords[0] = 0.25f * nTile;
        aTexCoords[1] = 0.0f;
        aTexCoords[2] = 0.0f;
        aTexCoords[3] = 0.0f;
        aTexCoords[4] = 0.25f + 0.25f * nTile;
        aTexCoords[5] = 0.5f;
        aTexCoords[6] = 0.0f;
        aTexCoords[7] = 0.0f;
    } else {
        aTexCoords[0] = 0.25f * nTile;
        aTexCoords[1] = 0.5f;
        aTexCoords[2] = 0.0f;
        aTexCoords[3] = 0.0f;
        aTexCoords[4] = 0.25f + 0.25f * nTile;
        aTexCoords[5] = 1.0f;
        aTexCoords[6] = 0.0f;
        aTexCoords[7] = 0.0f;
    }
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aCorners, NULL, aTexCoords, 2);
}

// Shows the loading screen for 30 frames, as the menus hand over to a round and as a hole ends. The demo ends
// its holes with UI_ShowDemoLoadingScreen instead.
void UI_ShowLoadingScreen(void) {
    UI_ShowLoadingPicture(30);
    RenderState_SetBankTexture(NULL, NULL);
    RenderState_Flush();
}

// Shows the loading screen's picture, opaque from the first frame, for nFrames frames.
static void UI_ShowLoadingPicture(int nFrames) {
    LLPict* pPict;

    pPict = Pict_CreateFromMemory(gpFEtmLoadScreenData, gFEtmLoadScreenInfo.uSize);
    UI_ShowPicture(pPict, nFrames, 1.0f / 30.0f);
    DL_vWaitForEndOfDrawing();
    Pict_Destroy(pPict);
    Pict_AfterDestroy_Empty();
}

// Shows the first picture of the UI file's picture table for 30 frames, as a hole of the demo ends. The loop
// of 600 waits after it does nothing and takes no time.
void UI_ShowDemoLoadingScreen(void) {
    int i = 0;
    LLPict* pPict;
    UIFileEntry* pEntry;
    UIPictureData* pData;

    pEntry = gpFrontEnd->pFile->pTables->apTables[gUIState.nPictureTable]->apEntries[0];
    pData = pEntry->pResource;
    pEntry->pPict = Pict_CreateFromMemory(pData->aData, pData->uSize);
    pPict = pEntry->pPict;
    RenderState_SetPicture(pPict);
    UI_ShowPicture(pPict, 30, 1.0f / 30.0f);
    DL_vWaitForEndOfDrawing();
    Pict_Destroy(pEntry->pPict);
    pEntry->pPict = NULL;
    Pict_AfterDestroy_Empty();
    for (; i < 600; i++) {
        Displ_WaitFrameEmpty();
    }
    RenderState_SetBankTexture(NULL, NULL);
    RenderState_Flush();
}

// Called each time the menus start.
void UI_OnFrontEndStart_Empty(void) {
}

// Plays the start-up movies, as start-up ends: "eas", then one of two cameo movies at random, which any
// button skips and the demo leaves out. Then the legal screen is shown for 180 frames.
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
    UI_ShowPicture(pPict, 180, 1.0f / 30.0f);
    DL_vWaitForEndOfDrawing();
    Pict_Destroy(pPict);
    Circular_MemFreeFunc(gpLegalPicture);
    gpLegalPicture = NULL;
}

// Shows a picture over the whole screen for nFrames frames. Its alpha rises by fStep a frame up to 1, but a
// picture is drawn opaque whatever its alpha, so nothing fades in. It waits while the disc drive has a
// problem.
static void UI_ShowPicture(LLPict* pPict, int nFrames, f32 fStep) {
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

// Draws a picture over the whole screen, through a frame buffer of its own. fAlpha goes into the color it is
// drawn with, which has no effect on a picture.
static void UI_DrawFullScreenPicture(LLPict* pPict, f32 fAlpha) {
    f32 vColor[4];
    f32 aCorners[8];
    f32 aTexCoords[8];
    FB_SFrameBuffer frameBuffer;
    FB_SFrameBuffer* pOldFrameBuffer;

    RenderState_SetPicture(pPict);
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
    pOldFrameBuffer = RC_spGetCurrentRenderCtxFrameBuffer();
    FB_vSetFrameBuffer(&frameBuffer, 0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, 1.0f, 1.0f);
    UI_SetCurrentRenderCtxFrameBuffer(&frameBuffer);
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    RenderState_Flush();
    vColor[0] = 0.5f;
    vColor[1] = 0.5f;
    vColor[2] = 0.5f;
    vColor[3] = 0.5f * fAlpha;
    PR_vFillVerticesWith2DRect(NULL, aCorners, 0.0f, 0.0f, 1.0f, 1.0f);
    RenderView_MakePictUV(aTexCoords, pPict);
    PR_vSetCurrentColor(vColor);
    PR_vAddPrimsToDisplayList(PR_RECTANGLES, aCorners, NULL, aTexCoords, 2);
    UI_SetCurrentRenderCtxFrameBuffer(pOldFrameBuffer);
}

// Frees the pixels of the menus' texture banks that are marked for it, to make room for a movie. Nothing
// marks any.
void UI_FreeTxf2BankPixels(void) {
    int i;

    for (i = 0; i < FETM_NUM_BANKS; i++) {
        if (gUITxf2BankState[i].nFreeBeforeMovie > 0) {
            DL_vWaitForEndOfDrawing();
            TX_vFreeTextureDataInTextureGroup(gFEtmBanks[i]);
        }
    }
}

// Called after each movie of the menus.
void UI_AfterMovie_Empty(void) {
}

// The depth polygons and arcs are drawn at.
f32 UI_GetDrawDepth(void) {
    if (gpFrontEnd != NULL) {
        return gpFrontEnd->fDrawDepth;
    }
    return 0.0f;
}

// How much of its texture a picture fills, as a scale for texture coordinates (u, v, 0, 1).
void UI_GetPictureUVScale(f32* pScale, LLPict* pPict) {
    pScale[0] = pPict->fMaxU;
    pScale[1] = pPict->fMaxV;
    pScale[2] = 0.0f;
    pScale[3] = 1.0f;
}

// dest becomes src2 + src1 (x, y, z and w).
static asm void LLMath_Add(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 0, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 0, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 0, 0
    blr
}

static void UI_SetCurrentRenderCtxFrameBuffer(FB_SFrameBuffer* spFrameBuffer_p) {
    RC_vSetRenderCtxFrameBuffer(*gppCurrentRenderCtx, spFrameBuffer_p);
}

TX_STextureGroupTexture* UI_GetTexBankFirstTexture(TX_STextureGroup* pBank) {
    return pBank->pTextures;
}
