// Skin.c (EA's name, from its asserts; Golf\Animation\Skin.c in EA's 2002 source tree, and
// golf/animation/Skin.c in TW07, whose SKN_ prefix the names here take): a character's skinned
// model. SKN_Create makes a skin from its file (headers byte-swapped once in the file, the model
// and description copied, byte-swapped and their offsets made pointers); SKN_AllocRenderData and
// SKN_FreeRenderData give and take back what posing and drawing it needs (single view keeps only
// the viewed golfer's body skin loaded). Each frame SKN_PoseCharacter builds the skin's matrices
// from the character model's and SKN_DrawCharacter lights and draws its parts (all but "shadow",
// or with flag 2 only those, for the shadow pass). Also here: small render wrappers other modules
// use (RC_ viewport, LI_ / LF_ lights, SD_ shader objects) and the animation blend of morph
// weights (SKN_BlendMorphWeights).

#include "game_types.h"
#include "engine.h"
#include "camera.h"
#include "lighting.h"
#include "dynobj.h"
#include "charstate.h"
#include "endian.h"
#include "platform.h"
#include "ball.h"
#include "terrain.h"
#include "game.h"

void  fn_8006E7A4(LightGroup* pGroup);                   // GoLighting.c: load the group's lights
void  fn_8006EADC(TObject* pObj);                        // GoLighting.c: light the object
void  fn_8006ED70(void);                                 // GoLighting.c: lighting off
void  SD_SetShaderTypeParameters(int nRow, void* pData); // GoTerrain.c: calls row nRow's pfn8
HwsMemBlock* fn_801128C8(SkinDesc* pDesc, s32 nSize);         // hwsOverride_Gc.c
HwsOverrideTable* fn_80112A10(SkinDesc* pDesc, s32 nMeshes);  // hwsOverride_Gc.c
void  fn_80112B18(HwsOverrideTable* pTable, int i, void* p);  // hwsOverride_Gc.c
void  SkinPart_SetChangeAllCopies(u8 b);                 // SkinPart.c
void  SkinPart_FixupDesc(SkinDesc* pDesc);               // SkinPart.c: offsets to pointers
void  SkinPart_AllocChoices(Skin* pSkin);                // SkinPart.c
s32   SkinPart_GetMaxOptionsSize(Skin* pSkin);           // SkinPart.c
void  SkinPart_UpdateMarks(Skin* pSkin);                 // SkinPart.c
void  SkinPart_InitSkin(void);                           // SkinPart.c: empty
void  SkinPart_UpdateSkin(void);                         // SkinPart.c: empty
void  SkinMorph_Create(Skin* pSkin);                          // SkinMorph.c
void  SkinMorph_Update(Skin* pSkin, int nView);               // SkinMorph.c
s32   SkinMorph_GetBlendSize(Skin* pSkin);                          // SkinMorph.c
void  SkinMorph_UpdateAllTargets(Skin* pSkin);                          // SkinMorph.c
void  BitArray_CopyArray(u32* pSrc, u32* pDst, u32 nBits);      // Skeleton.c
u8    Character_IsGolfer(Character* pChar);              // char.c

void  SKN_DrawClubParts(Character* pChar);
void  SKN_DrawBoneTri(Character* pChar, int nView);
void  RC_ApplyViewport(void* pCamera);
void  SD_InitShaderObject(ShaderObject* pObj, int nRow, const void* pDesc);
void  SD_FreeShaderObject(ShaderObject* pObj);
void  SD_DrawShaderObject(ShaderObject* pObj);
void  LI_LoadLightGroup(LightGroup* pGroup);
void  SKN_GetCharPosition(Character* pChar, f32* pOut);
int   SKN_GetLightCourse(void);
void  LI_ResetLights(void);
void  LI_SetObjectLights(TObject* pObj);
void  LF_SetCurrentBrightness(f32 f);
void  SKN_BuildMatrices(Skin* pSkin, CharModel* pCharModel, int nSkip, int nFirst, int nView);
void  SKN_SetMeshMatrices(Skin* pSkin, int n);
void  SKN_SwapMeshEntries(SkinMatrixList* pEntries, s32 nEntries);
void  SKN_SwapMeshEntryLists(SkinMatrixList* pEntries, s32 nEntries);
void  SKN_SwapMatrixBlends(SkinMatrixBlend* pEntries, s32 nEntries);
void  SKN_FixupModel(SkinModel* pModel);
void  SKN_SwapModelHeader(SkinModel* pModel);
void  SKN_SwapDescHeader(SkinDesc* pDesc);
void  SKN_SwapDesc(SkinDesc* pDesc);
void  SKN_SwapBonePoses(BonePose* pBones, s32 nBones);

// .bss and .sbss, each in reverse address order (CodeWarrior lays them out last-defined-first)
SkinTris gSkinBoneTris;         // SKN_DrawBoneTri's triangle and mesh object, per view
// A buffer SKN_CloseModule frees; nothing in this build allocates it (SKN_InitModule is empty).
s32 gSkinFrameBufSize;          // only ever cleared (by SKN_CloseModule)
s32 gSkinFrameBufUsed;          // cleared every frame before the characters are posed
void* gSkinFrameBuf;

// Draws the "shadow" part of the character's skin, then that of its club's skin (Character.pClubSet,
// its current club class), with the skins' override table nView.
void SKN_DrawShadowParts(Character* pChar) {
    u64 uShadow;
    s32 nParts;
    int i;
    Skin* pSkin;

    SKA_PackName(&uShadow, "shadow");
    SkinPart_BeginDraw(pChar->pSkin, pChar->nView);
    nParts = SkinPart_GetNumParts(pChar->pSkin);
    for (i = 0; i < nParts; i++) {
        if (SkinPart_GetPartId(pChar->pSkin, i) == uShadow) {
            // port: EA passes an argument SkinPart_DrawPart ignores
            ((void (*)(Skin*, int, int))SkinPart_DrawPart)(pChar->pSkin, i, pChar->nView);
        }
    }
    SkinPart_EndDraw(pChar->pSkin);
    if (pChar->pClubSet != NULL) {
        pSkin = pChar->pClubSet->apSkins[pChar->nClubClass];
        if (pSkin != NULL) {
            SkinPart_BeginDraw(pSkin, pChar->nView);
            // port: EA passes an argument SkinPart_DrawPart ignores
            ((void (*)(Skin*, int, int))SkinPart_DrawPart)(pSkin, SkinPart_FindPart(pSkin, uShadow),
                                                     pChar->nView);
            SkinPart_EndDraw(pSkin);
        }
    }
}

// Draws every part but "shadow" of the character's skin (override table nView), then its club's
// (SKN_DrawClubParts).
void SKN_DrawCharacterParts(Character* pChar) {
    u64 uShadow;
    s32 nParts;
    int i;

    SKA_PackName(&uShadow, "shadow");
    SkinPart_BeginDraw(pChar->pSkin, pChar->nView);
    nParts = SkinPart_GetNumParts(pChar->pSkin);
    for (i = 0; i < nParts; i++) {
        if (SkinPart_GetPartId(pChar->pSkin, i) != uShadow) {
            // port: EA passes an argument SkinPart_DrawPart ignores
            ((void (*)(Skin*, int, int))SkinPart_DrawPart)(pChar->pSkin, i, pChar->nView);
        }
    }
    SkinPart_EndDraw(pChar->pSkin);
    SKN_DrawClubParts(pChar);
}

// Draws every part but "shadow" of the skin of the character's current club (Character.pClubSet, per
// club class), with override table nView; nothing without one.
void SKN_DrawClubParts(Character* pChar) {
    u64 uShadow;
    Skin* pSkin;
    s32 nShadow;
    int i;

    SKA_PackName(&uShadow, "shadow");
    if (pChar->pClubSet != NULL) {
        pSkin = pChar->pClubSet->apSkins[pChar->nClubClass];
        if (pSkin != NULL) {
            SkinPart_BeginDraw(pSkin, pChar->nView);
            nShadow = SkinPart_FindPartByName(pSkin, "shadow");
            for (i = 0; i < SkinPart_GetNumParts(pSkin); i++) {
                if (i != nShadow) {
                    // port: EA passes an argument SkinPart_DrawPart ignores
                    ((void (*)(Skin*, int, int))SkinPart_DrawPart)(pSkin, i, pChar->nView);
                }
            }
            SkinPart_EndDraw(pSkin);
        }
    }
}

// fake match: stands in for a function the original linker stripped. The file's pool has 0.0f
// (0x80283018) before the 0.5f SKN_DrawCharacter uses first; its body is unknown.
static f32 Skin_StrippedFn(f32 x) {
    return (x < 0.0f) ? -x : x;
}

// Draws the character's skin and its club's. uFlags bit 2: only their "shadow" parts, with shader
// type 10's parameters set to 128 grey (shadow.c). Otherwise every other part, lit: bit 4 picks
// light set 3; without it light set 0 with the character's lighting entry for this course
// (Character.pCourseLights, SKN_GetLightCourse) and LF_vSetDynamicLightModifiers. The lights' brightness is
// 0.5 plus half the ground's light under the character (Ter_GetAmbientLight). Clip mode 1 either way.
void SKN_DrawCharacter(Character* pChar, u32 uFlags) {
    static f32 aShadowParams[4] = { 128.0f, 128.0f, 128.0f, 128.0f };
    f32 vPos[3];
    f32 aParams[4];
    CharLightParams* pEntry;
    u32 uSet3;
    int nMode;
    u32 uShadow;

    if (pChar->pCourseLights != NULL) {
        pEntry = &pChar->pCourseLights[SKN_GetLightCourse()];
    } else {
        pEntry = NULL;
    }
    uShadow = uFlags & 2;
    if (!uShadow) {
        uSet3 = uFlags & 4;
        if (uSet3) {
            LF_vSetCurrentLightFogEnvironment(3);
        } else {
            LF_vSetCurrentLightFogEnvironment(0);
            if (pEntry != NULL) {
                // port: Character.pCourseLights's entries are what lighting.h calls LightParams
                LF_vSetLightModifiers((LightParams*)pEntry);
            }
        }
        if (!uSet3) {
            LF_vSetDynamicLightModifiers();
        }
        SKN_GetCharPosition(pChar, vPos);
        LF_SetCurrentBrightness(0.5f * Ter_GetAmbientLight(Ter_GetTGD(), vPos) + 0.5f);
        LF_LoadCurrentLights();
        LF_UseCurrentFogSettings();
    }
    LF_UpdateFog();
    LI_SetObjectLights(NULL);
    if (uShadow) {
        nMode = 2;
    } else if (pChar->nClipResult != 1) {
        nMode = 1;
    } else {
        nMode = 2;
    }
    if (uShadow) {
        LLMath_CopyVec(aShadowParams, aParams);
        switch (nMode) {
        case 2:
            RenderState_SetClipMode(GX_CLIP_DISABLE);
            break;
        case 1:
            RenderState_SetClipMode(GX_CLIP_DISABLE);
            break;
        default:
            RenderState_SetClipMode(GX_CLIP_ENABLE);
            break;
        }
        RenderState_Flush();
        SD_SetShaderTypeParameters(10, aParams);
        SKN_DrawShadowParts(pChar);
    } else {
        switch (nMode) {
        case 2:
            RenderState_SetClipMode(GX_CLIP_DISABLE);
            break;
        case 1:
            RenderState_SetClipMode(GX_CLIP_DISABLE);
            break;
        default:
            RenderState_SetClipMode(GX_CLIP_ENABLE);
            break;
        }
        RenderState_Flush();
        SKN_DrawCharacterParts(pChar);
    }
    LI_ResetLights();
}

// The course whose lighting entry (Character.pCourseLights) SKN_DrawCharacter lights a character with: the
// current course, except on course 7 (the target games), where the hole (from 0) picks: 0 itself,
// 1-7 courses 22, 23, 13, 9, 16, 20 and 8, 15-17 course 24, any other 13.
int SKN_GetLightCourse(void) {
    int nCourse;

    nCourse = Game_GetCourse();
    if (nCourse == 7) {
        switch (Game_GetCurHoleNum()) {
        case 0:
            return nCourse;
        case 1:
            return 0x16;
        case 2:
            return 0x17;
        case 3:
            return 0xD;
        case 4:
            return 9;
        case 5:
            return 0x10;
        case 6:
            return 0x14;
        case 7:
            return 8;
        case 15:
        case 16:
        case 17:
            return 0x18;
        default:
            return 0xD;
        }
    }
    return nCourse;
}

// Poses the character's skin for this frame: blends its changed morph targets (single view or game
// type 3 only), builds its matrices from the model's and points its drawn meshes at them (override
// table nView); then the same for its current club's skin, from the club bone (SKEL_BONE_IGDRIVER) on. Sets
// bPosed to 1 (posed), except for player 1000. n: every caller passes 0; unused.
void SKN_PoseCharacter(Character* pChar, int n) {
    Skin* pClub;

    if (gSession.nSplitScreen == 0 || gSession.nGameType == GAMESTATE_FE_RUN) {
        SkinMorph_Update(pChar->pSkin, pChar->nView);
    }
    SKN_BuildMatrices(pChar->pSkin, pChar->pModel, 0, 0, pChar->nView);
    SKN_SetMeshMatrices(pChar->pSkin, pChar->nView);
    // port: EA passes arguments SkinPart_UpdateSkin ignores
    ((void (*)(Skin*, int))SkinPart_UpdateSkin)(pChar->pSkin, pChar->nView);
    if (pChar->pClubSet != NULL) {
        pClub = pChar->pClubSet->apSkins[pChar->nClubClass];
        if (pClub != NULL) {
            SKN_BuildMatrices(pClub, pChar->pModel,
                              CharModel_GetBoneIndex(pChar->pModel, SKEL_BONE_IGDRIVER) - SKEL_BONE_IGDRIVER,
                              SKEL_BONE_IGDRIVER, pChar->nView);
            SKN_SetMeshMatrices(pClub, pChar->nView);
        }
    }
    pChar->bPosed = 1;
    if (pChar->nPlayer == 1000) {
        pChar->bPosed = 0;
    }
}

// Sets up SKN_DrawBoneTri's mesh objects, one per view: shader row 0x13, room for 3 vertices and 1
// draw.
void SKN_InitTris(void) {
    DynRenderSize size;
    int i;

    size.nMaxVerts = 3;
    size.nMaxDraws = 1;
    for (i = 0; i < 2; i++) {
        SD_InitShaderObject(&gSkinBoneTris.aMesh[i], 0x13, &size);
    }
}

// Frees SKN_DrawBoneTri's mesh objects.
void SKN_FreeTris(void) {
    int i;

    for (i = 0; i < 2; i++) {
        SD_FreeShaderObject(&gSkinBoneTris.aMesh[i]);
    }
}

// Draws a grey triangle for view nView (0 or 1) through the positions of bones 1 and 7 of the
// character's model, bone 7 twice (so it covers no area); nothing when the model has fewer than 8
// bones.
void SKN_DrawBoneTri(Character* pChar, int nView) {
    f32* apPos[3];
    DynRenderFill fill;
    CharModel* pModel;
    int i;

    if (nView < 0 || nView >= 2) {
        return;
    }
    pModel = pChar->pModel;
    if (pModel->nBones <= 1 || pModel->nBones <= 7) {
        return;
    }
    apPos[0] = pModel->pMatrices[1][3];
    apPos[1] = pModel->pMatrices[7][3];
    apPos[2] = pModel->pMatrices[7][3];
    for (i = 0; i < 3; i++) {
        gSkinBoneTris.aPos[nView][i][0] = apPos[i][0];
        gSkinBoneTris.aPos[nView][i][1] = apPos[i][1];
        gSkinBoneTris.aPos[nView][i][2] = apPos[i][2];
        gSkinBoneTris.aUV[nView][i][0] = 0.0f;
        gSkinBoneTris.aUV[nView][i][1] = 0.0f;
        gSkinBoneTris.aColor[nView][i][0] = 0x80;
        gSkinBoneTris.aColor[nView][i][1] = 0x80;
        gSkinBoneTris.aColor[nView][i][2] = 0x80;
        gSkinBoneTris.aColor[nView][i][3] = 0x80;
        gSkinBoneTris.aIndex[nView][i] = i;
    }
    fill.nCount = 3;
    fill.nVerts = 3;
    fill.pDraws = NULL;
    fill.pIndices = gSkinBoneTris.aIndex[nView];
    fill.pPos = gSkinBoneTris.aPos[nView];
    fill.pColour = gSkinBoneTris.aColor[nView];
    fill.pTexCoord = gSkinBoneTris.aUV[nView];
    RenderState_SetDrawFlags(0);
    RenderState_SetClipMode(GX_CLIP_ENABLE);
    RenderState_Flush();
    SD_FillShaderObject(&gSkinBoneTris.aMesh[nView], &fill, 1);
    SD_DrawShaderObject(&gSkinBoneTris.aMesh[nView]);
}

// SKN_DrawBoneTri for view nView on every character made so far that is not a golfer
// (Character_IsGolfer) and has neither bit 0x40 nor bit 1 of uCharFlags set.
void SKN_DrawBoneTris(int nView) {
    int i;

    for (i = 0; i < gNumCharacters; i++) {
        if (!Character_IsGolfer(gCharacters[i]) && !(gCharacters[i]->uCharFlags & 0x41)) {
            SKN_DrawBoneTri(gCharacters[i], nView);
        }
    }
}

// ---- sweep code (tidied) ----

void RC_ApplyCurrentViewport(void) {
    RC_ApplyViewport(RC_spGetCurrentRenderCtx());
}

// Hands the render context's viewport (left, top, width, height) to RenderView_SetViewport, which
// makes it the current one.
void RC_ApplyViewport(void* pCamera) {
    VM_SViewport* pRect;

    pRect = RC_spGetRenderCtxViewport(pCamera);
    RenderView_SetViewport(VM_fGetViewportLeft(pRect), VM_fGetViewportTop(pRect), VM_fGetViewportWidth(pRect),
                VM_fGetViewportHeight(pRect));
}

// Lighting off after a lit draw: colour channel 4 unlit with a grey ambient colour (fn_8006ED70).
void LI_ResetLights(void) {
    fn_8006ED70();
}

// Loads the lights for drawing pObj, in its space (NULL: in world space; fn_8006EADC).
void LI_SetObjectLights(TObject* pObj) {
    fn_8006EADC(pObj);
}

// Loads the current light set's lights.
void LF_LoadCurrentLights(void) {
    LI_LoadLightGroup(&LF_spGetCurrentLightFogEnvironment()->group);
}

// Sets the current light set's brightness: the factor its lights' colours are scaled by
// (LightGroup.vBrightness[0], 1 by default).
void LF_SetCurrentBrightness(f32 f) {
    LF_spGetCurrentLightFogEnvironment()->group.vBrightness[0] = f;
}

// Sets up a shader object of row nRow of the shader table (lbl_80188E88): takes the row's hooks and
// calls its init hook with pDesc (for row 0x13, a DynRenderSize).
void SD_InitShaderObject(ShaderObject* pObj, int nRow, const void* pDesc) {
    pObj->nRow = nRow;
    pObj->pHooks = &lbl_80188E88[nRow].shader;
    pObj->pHooks->pfnInit(pObj, pDesc);
}

// Calls the object's free hook, when its row has one.
void SD_FreeShaderObject(ShaderObject* pObj) {
    if (pObj->pHooks->pfnFree != NULL) {
        pObj->pHooks->pfnFree(pObj);
    }
}

// Calls the object's draw hook.
void SD_DrawShaderObject(ShaderObject* pObj) {
    pObj->pHooks->pfnDraw(pObj);
}

// Hands the object what to draw through its row's fill hook; what pData and n are depends on the
// row (row 0x13: a DynRenderFill and 1).
void SD_FillShaderObject(ShaderObject* pObj, const void* pData, int n) {
    pObj->pHooks->pfnFill(pObj, pData, n);
}

// Loads the group's lights (fn_8006E7A4): the directional light becomes the ambient colour, the
// point lights fill the point slots.
void LI_LoadLightGroup(LightGroup* pGroup) {
    fn_8006E7A4(pGroup);
}

// Copies the character's position (its root bone's, Bone.vLocalPos) to pOut; nothing without a character.
void SKN_GetCharPosition(Character* pChar, f32* pOut) {
    if (pChar != NULL) {
        LLMath_CopyVec(pChar->pModel->pBones[0].vLocalPos, pOut);
    }
}

// Blends two format 1 poses' morph weights into pOut, fWeight of the way from pA to pB (an
// animation blend node): in each of the three blocks, each of the 20 morphs set in either pose is
// blended and set in pOut (one set in only one pose blends with the other's value as it stands);
// then both inputs' bits are cleared.
void SKN_BlendMorphWeights(SkelPose1* pA, SkelPose1* pB, SkelPose1* pOut, f32 fWeight) {
    u32 aBits[4];   // only 20 bits are used; the size is not known
    int i;
    int j;
    SkelPoseBlock* pBlockA;
    SkelPoseBlock* pBlockB;
    SkelPoseBlock* pBlockOut;

    for (i = 0; i < 3; i++) {
        pBlockA = &pA->aBlocks[i];
        pBlockB = &pB->aBlocks[i];
        pBlockOut = &pOut->aBlocks[i];
        BitArray_MergeArrayWithOr(pBlockA->aBits, pBlockB->aBits, aBits, SKELPOSE_NUM_MORPHS);
        BitArray_CopyArray(aBits, pBlockOut->aBits, SKELPOSE_NUM_MORPHS);
        for (j = 0; j < SKELPOSE_NUM_MORPHS; j++) {
            if (BitArray_TestBit(aBits, j)) {
                pBlockOut->afMorphWeights[j] = fWeight * (pBlockB->afMorphWeights[j] -
                                                          pBlockA->afMorphWeights[j]) +
                                               pBlockA->afMorphWeights[j];
            }
        }
        BitArray_ClearArray(pBlockA->aBits, SKELPOSE_NUM_MORPHS);
        BitArray_ClearArray(pBlockB->aBits, SKELPOSE_NUM_MORPHS);
    }
}

// Byte-swaps nEntries SkinMatrixList entries (the meshes the model draws), in place.
void SKN_SwapMeshEntries(SkinMatrixList* pEntries, s32 nEntries) {
    SwapField aFormat[5] = { { 4, 4 }, { 4, 4 }, { 2, 2 }, { 2, 2 }, { 4, 2 } };
    void* pSrc;
    void* pDst;
    int i;
    SkinMatrixList* pEntry = pEntries;

    for (i = 0; i < nEntries; i++) {
        pSrc = pDst = pEntry;
        ByteSwap_Records(&pSrc, &pDst, aFormat, 5, 1);
        pEntry++;
    }
}

// Byte-swaps each of nEntries SkinMatrixList entries' pMatrixIndexes array (n8 words), in place;
// pMatrixIndexes must already
// be a pointer.
void SKN_SwapMeshEntryLists(SkinMatrixList* pEntries, s32 nEntries) {
    u8* pData;
    u8* pSrc;
    int i;

    for (i = 0; i < nEntries; i++) {
        pData = (u8*)pEntries->pMatrixIndexes;
        pSrc = pData;
        BYTESWAP_SWAPDATA(&pSrc, pData, pEntries->nMatrices * 4, 4);
        pEntries++;
    }
}

// Byte-swaps nEntries SkinMatrixBlend entries (the blended matrices' recipes), in place.
void SKN_SwapMatrixBlends(SkinMatrixBlend* pEntries, s32 nEntries) {
    SwapField aFormat[3] = { { 2, 2 }, { 6, 2 }, { 12, 4 } };
    void* pSrc;
    void* pDst;
    int i;
    SkinMatrixBlend* pEntry = pEntries;

    for (i = 0; i < nEntries; i++) {
        pSrc = pDst = pEntry;
        ByteSwap_Records(&pSrc, &pDst, aFormat, 3, 1);
        pEntry++;
    }
}

// Empty in this build: gSkinFrameBuf is never allocated. n: 1800, or 3600 in split screen.
void SKN_InitModule(int n) {
}

// Frees gSkinFrameBuf, when set, and clears it and its two counts.
void SKN_CloseModule(void) {
    if (gSkinFrameBuf != NULL) {
        Circular_MemFreeFunc(gSkinFrameBuf);
    }
    gSkinFrameBuf = NULL;
    gSkinFrameBufSize = 0;
    gSkinFrameBufUsed = 0;
}

// Clears gSkinFrameBufUsed; called each frame before the characters are posed.
void SKN_BeginFrame(void) {
    gSkinFrameBufUsed = 0;
}

// Makes a model copied from its file usable, once (bit 31 of uFlags marks it done): its offsets become
// pointers, its mesh entries and matrix blends are byte-swapped. A model that is not version 4
// (nVersion) is cleared to an empty version 4 one instead.
void SKN_FixupModel(SkinModel* pModel) {
    int i;

    if (pModel->uFlags & 0x80000000) {
        return;
    }
    if (pModel->nVersion != 4) {
        memset(pModel, 0, sizeof(SkinModel));
        pModel->nVersion = 4;
        pModel->nUnread1 = 0;
        pModel->nUnread2 = pModel->nUnread3 = pModel->nUnread4 = pModel->nUnread5 = -1;
        pModel->nUnread6 = pModel->nUnread7 = -1;
        pModel->nUnread8 = pModel->nUnread9 = -1;
        pModel->uFlags = 0x80000000;
        return;
    }
    if (pModel->pPoses != NULL) {
        pModel->pPoses = (BonePose*)((u8*)pModel + (uptr)pModel->pPoses);
    }
    if (pModel->pUnreadRecord != NULL) {
        pModel->pUnreadRecord = (u8*)pModel + (uptr)pModel->pUnreadRecord;
    }
    if (pModel->pUnreadRecords != NULL) {
        pModel->pUnreadRecords = (u8*)pModel + (uptr)pModel->pUnreadRecords;
    }
    if (pModel->pMatrixLists != NULL) {
        pModel->pMatrixLists = (SkinMatrixList*)((u8*)pModel + (uptr)pModel->pMatrixLists);
    }
    if (pModel->pDesc != NULL) {
        pModel->pDesc = (SkinDesc*)((u8*)pModel + (uptr)pModel->pDesc);
    }
    if (pModel->pMatrixBlends != NULL) {
        pModel->pMatrixBlends = (SkinMatrixBlend*)((u8*)pModel + (uptr)pModel->pMatrixBlends);
    }
    SKN_SwapMeshEntries(pModel->pMatrixLists, pModel->nMatrixLists);
    SKN_SwapMatrixBlends(pModel->pMatrixBlends, pModel->nMatrices);
    for (i = 0; i < pModel->nMatrixLists; i++) {
        if (pModel->pMatrixLists[i].pMatrixIndexes != NULL) {
            pModel->pMatrixLists[i].pMatrixIndexes = (s32*)((u8*)pModel
                                                            + (uptr)pModel->pMatrixLists[i].pMatrixIndexes);
        }
        // EA bug: swaps every entry's array once per entry, and reaches entries whose pMatrixIndexes is
        // still an offset; right only for a single entry.
        SKN_SwapMeshEntryLists(pModel->pMatrixLists, pModel->nMatrixLists);
    }
    pModel->uFlags = pModel->uFlags | 0x80000000;
}

// Builds the skin's matrices (p108C) for this frame; nothing without its render data
// (SKIN_HAS_RENDER_DATA). The first SkinModel.nBones, one per bone, are the character model's
// skinning matrices (pSkinMatrices), from nFirst on, each taken nSkip further along there (not copied when
// p108C is pSkinMatrices). Each later one whose bit is set in aMtxBits (SkinPart_UpdateMarks: those the
// chosen meshes use) is a weighted sum of up to three others (SkinModel.pMatrixBlends). nView: both callers
// pass the character's nView; unused.
void SKN_BuildMatrices(Skin* pSkin, CharModel* pCharModel, int nSkip, int nFirst, int nView) {
    int j;
    SkinMatrixBlend* pEntry;
    s32 nMatrices;
    f32 (*pDst)[4];
    f32 (*pSrc)[4];
    f32 fWeight;
    int nBones;
    int i;
    int k;
    f32 (*aMtx)[4][4];

    if (pSkin->pModel == NULL) {
        return;
    }
    nMatrices = pSkin->pModel->nMatrices;
    if (!(pSkin->uFlags & SKIN_HAS_RENDER_DATA)) {
        return;
    }
    SkinPart_UpdateMarks(pSkin);
    if (pSkin->pSkinMtx != pCharModel->pSkinMatrices) {
        Mem_cpy(pSkin->pSkinMtx[nFirst], pCharModel->pSkinMatrices[nFirst + nSkip],
                (pSkin->pModel->nBones - nFirst) * sizeof(*pSkin->pSkinMtx));
    }
    aMtx = pSkin->pSkinMtx;
    for (i = pSkin->pModel->nBones; i < nMatrices; i++) {
        if (BitArray_TestBit(pSkin->aMtxBits, i)) {
            pEntry = &pSkin->pModel->pMatrixBlends[i];
            nBones = pEntry->nBones;
            memset(aMtx[i], 0, sizeof(aMtx[i]));
            for (j = 0; j < nBones; j++) {
                pDst = aMtx[i];
                fWeight = pEntry->afWeights[j];
                for (k = 0, pSrc = aMtx[pEntry->aBones[j]]; k < 4; k++) {
                    LLMath_AddScale(pDst[k], pSrc[k], fWeight, pDst[k]);
                }
            }
        }
    }
}

// Points the override (in table n, Skin.apOverride[n]) of each mesh the skin draws (bit set in
// aMatrixListBits; the mesh is SkinMatrixList.nChannel) at the skin's matrices, pSkinMtx; nothing without the
// table or render data.
void SKN_SetMeshMatrices(Skin* pSkin, int n) {
    int i;
    s32 nEntries;
    HwsOverrideTable* pTable;

    if (pSkin->apOverride[n] != NULL && (pSkin->uFlags & SKIN_HAS_RENDER_DATA)) {
        pTable = pSkin->apOverride[n];
        nEntries = pSkin->pModel->nMatrixLists;
        for (i = 0; i < nEntries; i++) {
            if (BitArray_TestBit(pSkin->aMatrixListBits, i)) {
                fn_80112B18(pTable, pSkin->pModel->pMatrixLists[i].nChannel, pSkin->pSkinMtx);
            }
        }
    }
}

// Byte-swaps a model file's header (the 0x140-byte SkinModel), in place.
void SKN_SwapModelHeader(SkinModel* pModel) {
    SwapField aFormat[26] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 2, 2 },
                              { 2, 2 }, { 2, 2 }, { 2, 2 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 8, 1 }, { 224, 4 } };
    void* pSrc;
    void* pDst;

    pDst = pSrc = pModel;
    ByteSwap_Records(&pSrc, &pDst, aFormat, 26, 1);
}

// Byte-swaps a skin description's header (the 0x120-byte SkinDesc), in place.
void SKN_SwapDescHeader(SkinDesc* pDesc) {
    SwapField aFormat[48] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 100, 4 } };
    void* pSrc;
    void* pDst;

    pDst = pSrc = pDesc;
    ByteSwap_Records(&pSrc, &pDst, aFormat, 48, 1);
}

// fake match: EA takes the mesh through an inline; &pDesc->pChannels[j] in place allocates pMesh r19, not r18
static inline SkinChannel* fn_800368FC_Read(SkinDesc* pDesc, int j) {
    return &pDesc->pChannels[j];
}

// Byte-swaps a skin description's arrays (its header is SKN_SwapDescHeader's), in place, and turns
// the offsets of its pPassLists entries' data and its meshes' bit data into pointers. Version 8
// descriptions with n04 0 have the old pMaterialEntries layout (SkinOldMaterialEntry) and are converted to
// the new one (n04 becomes 1).
void SKN_SwapDesc(SkinDesc* pDesc) {
    SwapField aDesc14[10] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 2, 2 }, { 2, 2 }, { 4, 4 },
                              { 4, 4 }, { 8, 4 }, { 8, 4 } };
    SwapField aOld14[9] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                            { 8, 4 }, { 8, 4 } };
    SwapField aDesc18[3] = { { 4, 4 }, { 4, 4 }, { 16, 4 } };
    SwapField aDesc28[5] = { { 4, 4 }, { 4, 4 }, { 8, 1 }, { 4, 4 }, { 4, 4 } };
    SwapField aMesh[4] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aDesc44[12] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aPart[3] = { { 8, -8 }, { 4, 4 }, { 4, 4 } };
    SwapField aVariant[5] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aDesc74[5] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aDesc7C[4] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aDesc8C[5] = { { 8, -8 }, { 12, 4 }, { 12, 4 }, { 12, 4 }, { 4, 4 } };
    SwapField aLink[2] = { { 8, -8 }, { 4, 4 } };
    SwapField aDesc94[3] = { { 64, 4 }, { 12, 4 }, { 4, 4 } };
    SwapField aDescB8[2] = { { 8, 4 }, { 8, 4 } };
    SkinOldMaterialEntry old;
    SkinMaterialEntry* pEntry;
    SkinChannel* pMesh;
    u8* pData;
    int i;
    int j;
    u8* p;
    void* pSrc;                 // port: BYTESWAP_SWAPDATA takes it as a u8** too (one stack slot in EA's code)
    void* pDst;
    s32 n;

    if (pDesc->nVersion > 8 || (pDesc->nVersion == 8 && pDesc->nMinorVersion == 1)) {
        // fake match: this walk alone uses p and j, every other one pData and i. With pData and i here
        // its registers swap; the mesh-bits loop needs a counter set before it (i) for EA's `mr` start
        p = (u8*)pDesc->pMaterialEntries;
        for (j = 0; j < pDesc->nMaterials; j++) {
            pSrc = pDst = p;
            ByteSwap_Records(&pSrc, &pDst, aDesc14, 10, 1);
            p += sizeof(SkinMaterialEntry);
        }
    } else if (pDesc->nVersion == 8 && pDesc->nMinorVersion == 0) {
        pData = (u8*)pDesc->pMaterialEntries;
        if (pData != NULL) {
            for (i = 0; i < pDesc->nMaterials; i++) {
                pSrc = pDst = pData;
                ByteSwap_Records(&pSrc, &pDst, aOld14, 9, 1);
                pData += sizeof(SkinMaterialEntry);
            }
            for (i = 0; i < pDesc->nMaterials; i++) {
                pEntry = &pDesc->pMaterialEntries[i];
                memcpy(&old, pEntry, sizeof(SkinOldMaterialEntry));
                pEntry->uId = old.uId;
                pEntry->uFlags = old.uFlags;
                pEntry->uUnread1 = old.uUnread1;
                pEntry->uUnread2 = old.uUnread2;
                pEntry->nUnread3 = old.nUnread3;
                pEntry->nUVTransforms = old.nUVTransforms;
                pEntry->nSetOption = -1;
                pEntry->nFirstUVTransform = old.nFirstUVTransform;
                pEntry->uvScaleOffset = old.uvScaleOffset;
            }
            pDesc->nMinorVersion = 1;
        }
    }

    pData = (u8*)pDesc->pMaterials;
    if (pData != NULL) {
        for (i = 0; i < pDesc->nMaterials; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aDesc18, 3, 1);
            pData += sizeof(SkinMaterial);
        }
    }

    pData = (u8*)pDesc->pMaterialIndexes;
    if (pData != NULL && pDesc->nMaterialIndexes != 0) {
        pSrc = pDst = pData;
        BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nMaterialIndexes * 4, 4);
    }

    pData = (u8*)pDesc->pPassLists;
    if (pData != NULL && pDesc->nPassLists != 0) {
        for (i = 0; i < pDesc->nPassLists; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aDesc28, 5, 1);
            pData += sizeof(SkinPassList);
        }
        for (i = 0; i < pDesc->nPassLists; i++) {
            if (pDesc->pPassLists[i].pExtraData != NULL) {
                pDesc->pPassLists[i].pExtraData = (u8*)pDesc + (uptr)pDesc->pPassLists[i].pExtraData;
            }
        }
    }

    pData = (u8*)pDesc->pChannels;
    if (pData != NULL && pDesc->nChannels != 0) {
        for (i = 0; i < pDesc->nChannels; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aMesh, 4, 1);
            pData += sizeof(SkinChannel);
        }
    }

    // Each mesh's bit data: its layout depends on the mesh's flags.
    for (i = 0; i < pDesc->nChannels; i++) {
        if (pDesc->pChannels[i].pData != NULL) {
            pDesc->pChannels[i].pData = (SkinVertPos*)((u8*)pDesc + (uptr)pDesc->pChannels[i].pData);
        }
        pMesh = fn_800368FC_Read(pDesc, i);
        pData = (u8*)pMesh->pData;
        n = pMesh->nItems;
        if (pData == NULL) {
            pMesh->pData = NULL;
        } else if (pMesh->uFlags & 0x30) {
            pSrc = pDst = pData;
            // fake match: n * 8 as (n * 4) << 1 computes n * 4 once, before the first swap, as EA does
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, (n * 4) << 1, 2);
            pData += (n * 4) << 1;
            pSrc = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 4, 1);
            pData += n * 4;
            if (pMesh->uFlags & 0x1000) {
                pSrc = pData;
                BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 2, 2);
            } else if (pMesh->uFlags & 0x40) {
                pSrc = pData;
                // fake match: written n * sizeof(u32), the reused n * 4 is passed after &pSrc, as EA does
                BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * sizeof(u32), 2);
            }
        } else if (pMesh->uFlags & 0x40) {
            pSrc = pDst = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 4, 2);
        } else if (pMesh->uFlags & 0x1808) {
            pSrc = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 2, 2);
        } else if (pMesh->uFlags & 0x300004) {
            pSrc = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 64, 4);
        } else if (pMesh->uFlags & 2) {
            pSrc = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 2, 2);
        }
    }

    pData = (u8*)pDesc->pChannelIndexes;
    if (pData != NULL && pDesc->nChannelIndexes != 0) {
        pSrc = pDst = pData;
        BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nChannelIndexes * 4, 4);
    }

    pData = (u8*)pDesc->pGeoms;
    for (i = 0; i < pDesc->nGeoms; i++) {
        pSrc = pDst = pData;
        ByteSwap_Records(&pSrc, &pDst, aDesc44, 12, 1);
        pData += sizeof(SkinGeom);
    }

    pData = (u8*)pDesc->pParts;
    if (pData != NULL && pDesc->nParts != 0) {
        for (i = 0; i < pDesc->nParts; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aPart, 3, 1);
            pData += sizeof(SkinPartDef);
        }
    }

    pData = (u8*)pDesc->pVariants;
    if (pData != NULL && pDesc->nVariants != 0) {
        for (i = 0; i < pDesc->nVariants; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aVariant, 5, 1);
            pData += sizeof(SkinVariant);
        }
    }

    pData = (u8*)pDesc->pOptions;
    if (pData != NULL) {
        if (pDesc->nOptions != 0 && pData != NULL && pDesc->nOptions != 0) {
            pSrc = pDst = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nOptions * 8, 4);
        }
    }

    pData = (u8*)pDesc->pLinks;
    if (pData != NULL && pDesc->nLinks != 0) {
        for (i = 0; i < pDesc->nLinks; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aLink, 2, 1);
            pData += sizeof(SkinLink);
        }
    }

    pData = (u8*)pDesc->pGeomIndexes;
    if (pData != NULL && pDesc->nGeomIndexes != 0) {
        pSrc = pDst = pData;
        BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nGeomIndexes * 4, 4);
    }

    pData = (u8*)pDesc->pSets;
    if (pData != NULL && pDesc->nSets != 0) {
        for (i = 0; i < pDesc->nSets; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aDesc74, 5, 1);
            pData += sizeof(SkinSet);
        }
    }

    pData = (u8*)pDesc->pSetVariants;
    if (pData != NULL && pDesc->nSetVariants != 0) {
        for (i = 0; i < pDesc->nSetVariants; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aDesc7C, 4, 1);
            pData += sizeof(SkinSetVariant);
        }
    }

    pData = (u8*)pDesc->pSetOptions;
    if (pData != NULL && pDesc->nSetOptions != 0) {
        for (i = 0; i < pDesc->nSetOptions; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aDesc8C, 5, 1);
            pData += sizeof(SkinSetOption);
        }
    }

    pData = pDesc->pUnreadRecords;
    if (pData != NULL && pDesc->nUnreadRecords != 0) {
        for (i = 0; i < pDesc->nUnreadRecords; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aDesc94, 3, 1);
            pData += 0x50;
        }
    }

    pData = (u8*)pDesc->pDrawStarts;
    if (pData != NULL && pDesc->nDrawStarts != 0) {
        pSrc = pDst = pData;
        BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nDrawStarts * 2, 2);
    }

    pData = (u8*)pDesc->pDrawCounts;
    if (pData != NULL && pDesc->nDrawCounts != 0) {
        pSrc = pDst = pData;
        BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nDrawCounts * 2, 2);
    }

    pData = (u8*)pDesc->pUVTransforms;
    if (pData != NULL && pDesc->nUVTransforms != 0) {
        for (i = 0; i < pDesc->nUVTransforms; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aDescB8, 2, 1);
            pData += sizeof(SkinUVTransform);
        }
    }
}

// Byte-swaps the model's bone poses.
void SKN_SwapBonePoses(BonePose* pBones, s32 nBones) {
    u8* pSrc;

    pSrc = (u8*)pBones;
    BYTESWAP_SWAPDATA(&pSrc, (u8*)pBones, nBones * sizeof(BonePose), 4);
}

// Gives a skin what posing and drawing it needs (SKIN_HAS_RENDER_DATA marks a skin that has it); 0
// when it already had it, else 1: its matrices (p108C, SkinModel.nMatrices of them) and the aMtxBits and
// aMatrixListBits
// bit arrays, cleared; with a description, its morph memory (a1098[0]) and mesh override table
// (a10A0[0]), and uFlags bit 1 (choices changed). Every morph target is marked changed. b: also
// calls SkinPart_InitSkin (empty in this build).
s32 SKN_AllocRenderData(Skin* pSkin, u8 b) {
    SkinModel* pModel;
    SkinDesc* pDesc;
    s32 nSize;

    if (pSkin->uFlags & SKIN_HAS_RENDER_DATA) {
        return 0;
    }
    pModel = pSkin->pModel;
    pDesc = pModel->pDesc;
    pSkin->pSkinMtx = Circular_MemAllocFunc(pModel->nMatrices * sizeof(*pSkin->pSkinMtx), MEMTYPE_LOW, 0x80,
                                            "Skin.c", 0x500);
    pSkin->aMtxBits = Circular_MemAllocFunc((pModel->nMatrices + 31) / 32 * 4, MEMTYPE_LOW, 0, "Skin.c",
                                            0x50C);
    pSkin->aMatrixListBits = Circular_MemAllocFunc((pModel->nMatrixLists + 31) / 32 * 4, MEMTYPE_LOW, 0,
                                                   "Skin.c", 0x50D);
    BitArray_ClearArray(pSkin->aMtxBits, pModel->nMatrices);
    BitArray_ClearArray(pSkin->aMatrixListBits, pModel->nMatrixLists);
    if (pDesc != NULL) {
        SkinPart_GetMaxOptionsSize(pSkin);
        nSize = SkinMorph_GetBlendSize(pSkin);
        if (nSize != 0) {
            pSkin->apMemBlock[0] = fn_801128C8(pModel->pDesc, nSize);
        }
        pSkin->apOverride[0] = fn_80112A10(pModel->pDesc, 0);
        pSkin->uFlags = 1;
        if (b) {
            // port: EA passes an argument SkinPart_InitSkin ignores
            ((void (*)(Skin*))SkinPart_InitSkin)(pSkin);
        }
    }
    SkinMorph_UpdateAllTargets(pSkin);
    pSkin->uFlags = pSkin->uFlags | SKIN_HAS_RENDER_DATA;
    return 1;
}

// Frees what SKN_AllocRenderData gave the skin, after waiting for the GPU to finish drawing; 0 when
// it had none, else 1. With a description, also pUnusedMemBlock and the description's own mesh bit data
// (SKN_FreeDescMeshBits).
s32 SKN_FreeRenderData(Skin* pSkin) {
    SkinModel* pModel;

    if (!(pSkin->uFlags & SKIN_HAS_RENDER_DATA)) {
        return 0;
    }
    DL_vWaitForEndOfDrawing();
    pModel = pSkin->pModel;
    if (pModel != NULL && pModel->pDesc != NULL) {
        fn_80112910(pSkin->pUnusedMemBlock);
        pSkin->pUnusedMemBlock = NULL;
        fn_80112910(pSkin->apMemBlock[0]);
        pSkin->apMemBlock[0] = NULL;
        fn_80112A58(pSkin->apOverride[0]);
        pSkin->apOverride[0] = NULL;
        SKN_FreeDescMeshBits(pSkin->pModel->pDesc);
    }
    // port: EA passes an argument SkinPart_ShutdownSkin ignores
    ((void (*)(Skin*))SkinPart_ShutdownSkin)(pSkin);
    if (pSkin->pSkinMtx != NULL) {
        Circular_MemFreeFunc(pSkin->pSkinMtx);
    }
    pSkin->pSkinMtx = NULL;
    if (pSkin->aMtxBits != NULL) {
        Circular_MemFreeFunc(pSkin->aMtxBits);
    }
    pSkin->aMtxBits = NULL;
    if (pSkin->aMatrixListBits != NULL) {
        Circular_MemFreeFunc(pSkin->aMatrixListBits);
    }
    pSkin->aMatrixListBits = NULL;
    pSkin->uFlags = pSkin->uFlags & ~SKIN_HAS_RENDER_DATA;
    return 1;
}

// ---- end of sweep code ----

// Makes a skin from its file (pData: a SkinModel; version 4 carries a SkinDesc at pDesc's offset).
// The file's headers are byte-swapped in place the first time (uFlags 0x40000002 mark it). The
// model and its description are copied into memory of their own (b: MEMTYPE_HIGH instead of
// MEMTYPE_LOW) and made usable; the pose starts at the model's bone poses; the
// skin gets its part choices, morph state and render data (SKN_AllocRenderData). SkinPart's
// change-all-copies is on meanwhile.
Skin* SKN_Create(u8* pData, u8 b) {
    SkinModel* pModel;
    Skin* pSkin;
    SkinDesc* pDesc;
    BonePose* pBones;
    s32 nDescSize;
    s32 nSize;
    u8 bSwap;
    int i;
    u8 bOld;

    bOld = SkinPart_GetChangeAllCopies();
    SkinPart_SetChangeAllCopies(1);
    pSkin = Circular_MemAllocFunc(sizeof(Skin), MEMTYPE_LOW, 0x80, "Skin.c", 0x5C4);
    memset(pSkin, 0, sizeof(Skin));
    pModel = (SkinModel*)pData;     // the file's model, then the copy
    if ((pModel->uFlags & 0x40000002) != 0x40000002) {
        SKN_SwapModelHeader((SkinModel*)pData);
        bSwap = 1;
        ((SkinModel*)pData)->uFlags = ((SkinModel*)pData)->uFlags | 0x40000000 | 2;
    } else {
        bSwap = 0;
    }
    if (pModel->nVersion == 4) {
        pDesc = pModel->pDesc;
        if (pDesc != NULL) {
            pDesc = (SkinDesc*)((u8*)pModel + (uptr)pDesc);
        }
        if (bSwap) {
            SKN_SwapDescHeader(pDesc);
        }
        nDescSize = (pDesc != NULL) ? pDesc->nSize : 0;
        nSize = pModel->nSize - nDescSize;
    } else {
        nSize = sizeof(SkinModel);
        nDescSize = 0;
    }
    if (b) {
        pSkin->pModel = Circular_MemAllocFunc(nSize, MEMTYPE_HIGH, 0x80, "Skin.c", 0x5EF);
    } else {
        pSkin->pModel = Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 0x80, "Skin.c", 0x5F3);
    }
    memcpy(pSkin->pModel, pModel, nSize);
    pModel = pSkin->pModel;
    SKN_FixupModel(pModel);
    pModel->nSize = nSize;
    if (nDescSize != 0) {
        if (b) {
            pModel->pDesc = Circular_MemAllocFunc(nDescSize, MEMTYPE_HIGH, 0x80, "Skin.c", 0x604);
        } else {
            pModel->pDesc = Circular_MemAllocFunc(nDescSize, MEMTYPE_LOW, 0x80, "Skin.c", 0x608);
        }
        memcpy(pModel->pDesc, pDesc, nDescSize);
        SkinPart_FixupDesc(pModel->pDesc);
        SKN_SwapDesc(pModel->pDesc);
    } else {
        pModel->pDesc = NULL;
    }
    pDesc = pModel->pDesc;
    pSkin->bFootPoints = 0;
    pBones = pModel->pPoses;
    SKN_SwapBonePoses(pBones, pModel->nBones);
    BitArray_FillArray(pSkin->pose.aRotBits, 0x80);
    BitArray_FillArray(pSkin->pose.aPosBits, 0x80);
    BitArray_FillArray(pSkin->pose.aPosBlendBits, 0x80);
    BitArray_FillArray(pSkin->pose.aRotBlendBits, 0x80);
    for (i = 0; i < pModel->nBones; i++) {
        Quat_Copy(pBones[i].qRot, pSkin->pose.aBones[i].qRot);
        Quat_Copy(pBones[i].vPos, pSkin->pose.aBones[i].vPos);
    }
    pSkin->pWorld2Bone = Circular_MemAllocFunc(pModel->nBones * sizeof(*pSkin->pWorld2Bone), MEMTYPE_LOW,
                                               0x80, "Skin.c", 0x62A);
    if (pDesc != NULL) {
        HwsMaterial_Create(pDesc);
    }
    SkinPart_AllocChoices(pSkin);
    SkinMorph_Create(pSkin);
    SkinPart_SetChangeAllCopies(bOld);
    SKN_AllocRenderData(pSkin, 0);
    return pSkin;
}
