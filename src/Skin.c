// Skin.c: a character's skinned model. SKN_Create makes a skin from its file (headers byte-swapped
// once in the file, the model and description copied, byte-swapped and their offsets made
// pointers); SKN_AllocRenderData and SKN_FreeRenderData give and take back what posing and drawing
// it needs (single view keeps only the viewed golfer's body skin loaded). Each frame
// SKN_PoseCharacter builds the skin's matrices from the character model's and SKN_DrawCharacter
// lights and draws its parts (all but "shadow", or only those, for the shadow pass). Also here:
// small render wrappers other modules use (RC_ viewport, LI_ / LF_ lights, SD_ shader objects) and
// the animation blend of morph weights (SKN_BlendMorphWeights).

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
#include "shaderdata.h"
#include "game.h"
#include "shaderdata.h"
#include "unsorted/cull.h"

static int  SKN_GetLightCourse(void);
static void SKN_GetCharPosition(Character* pChar, f32* pOut);
static void SKN_BuildMatrices(Skin* pSkin, CharModel* pCharModel, int nSkip, int nFirst, int nView);
static void SKN_SetChannelMatrices(Skin* pSkin, int nView);

SkinTris gSkinBoneTris;         // SKN_DrawBoneTri's triangle and mesh object, per view
// A buffer SKN_Shutdown frees; nothing allocates it (SKN_Init_Empty is empty).
s32 gSkinFrameBufferSize;       // only ever cleared (by SKN_Shutdown)
s32 gSkinFrameBufferUsed;       // cleared every frame before the characters are posed
void* gpSkinFrameBuffer;

// Draws the "shadow" part of the character's skin, then that of its club's skin (Character.pClubSet,
// its current club class), with the skins' override table nView.
static void SKN_DrawShadowParts(Character* pChar) {
    u64 uShadow;
    s32 nParts;
    int i;
    Skin* pSkin;

    SKA_PackName(&uShadow, "shadow");
    SkinPart_BeginDraw(pChar->pSkin, pChar->nView);
    nParts = SkinPart_GetNumParts(pChar->pSkin);
    for (i = 0; i < nParts; i++) {
        if (SkinPart_GetPartId(pChar->pSkin, i) == uShadow) {
            SkinPart_DrawPart(pChar->pSkin, i, pChar->nView);
        }
    }
    SkinPart_EndDraw(pChar->pSkin);
    if (pChar->pClubSet != NULL) {
        pSkin = pChar->pClubSet->apSkins[pChar->nClubClass];
        if (pSkin != NULL) {
            SkinPart_BeginDraw(pSkin, pChar->nView);
            SkinPart_DrawPart(pSkin, SkinPart_FindPart(pSkin, uShadow), pChar->nView);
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
            SkinPart_DrawPart(pChar->pSkin, i, pChar->nView);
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
                    SkinPart_DrawPart(pSkin, i, pChar->nView);
                }
            }
            SkinPart_EndDraw(pSkin);
        }
    }
}

// fake match: stands in for an unused function of unknown body: the file's constants start with a
// 0.0f before the 0.5f SKN_DrawCharacter uses first.
static f32 Skin_StrippedFn(f32 x) {
    return (x < 0.0f) ? -x : x;
}

// Draws the character's skin and its club's. SKIN_DRAW_SHADOW: only their "shadow" parts, in mid
// gray (shadow.c). Otherwise every other part, lit: by LF_ENV_DEFAULT with SKIN_DRAW_LIGHT_SET_3, else
// by LF_ENV_CHARACTERS with the character's lighting entry for this course (SKN_GetLightCourse). The
// lights' brightness is 0.5 plus half the ground's light under the character (Ter_GetAmbientLight).
// Clipping is off either way.
void SKN_DrawCharacter(Character* pChar, u32 uFlags) {
    static f32 vShadowColor[4] = { 128.0f, 128.0f, 128.0f, 128.0f };
    f32 vPos[3];
    f32 vColor[4];
    LightParams* pEntry;
    u32 uLightSet3;
    int nClipMode;
    u32 uShadow;

    if (pChar->pCourseLights != NULL) {
        pEntry = &pChar->pCourseLights[SKN_GetLightCourse()];
    } else {
        pEntry = NULL;
    }
    uShadow = uFlags & SKIN_DRAW_SHADOW;
    if (!uShadow) {
        uLightSet3 = uFlags & SKIN_DRAW_LIGHT_SET_3;
        if (uLightSet3) {
            LF_vSetCurrentLightFogEnvironment(LF_ENV_DEFAULT);
        } else {
            LF_vSetCurrentLightFogEnvironment(LF_ENV_CHARACTERS);
            if (pEntry != NULL) {
                LF_vSetLightModifiers(pEntry);
            }
        }
        if (!uLightSet3) {
            LF_vSetDynamicLightModifiers();
        }
        SKN_GetCharPosition(pChar, vPos);
        LF_vSetGeneralColorationColorModifier(0.5f * Ter_GetAmbientLight(Ter_GetTGD(), vPos) + 0.5f);
        LF_vApplyLightingEnvironment();
        LF_UseCurrentFogSettings();
    }
    LF_UpdateFog();
    LI_SetObjectLights(NULL);
    if (uShadow) {
        nClipMode = 2;
    } else if (pChar->nClipResult != CLIP_IN_VIEW) {
        nClipMode = 1;
    } else {
        nClipMode = 2;
    }
    if (uShadow) {
        LLMath_CopyVec(vShadowColor, vColor);
        switch (nClipMode) {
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
        SD_SetShaderTypeParameters(SD_TYPE_SHADOW_MASK, vColor);
        SKN_DrawShadowParts(pChar);
    } else {
        switch (nClipMode) {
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

// The course whose lighting entry SKN_DrawCharacter lights a character with: the current course. On
// COURSE_SKILLZ (the target games) the hole picks it: the first hole keeps Skillz's own entry, the
// others take another course's or one of the entries no course uses (22 to 24).
static int SKN_GetLightCourse(void) {
    int nCourse;

    nCourse = Game_GetCourse();
    if (nCourse == COURSE_SKILLZ) {
        switch (Game_GetCurHoleNum()) {
        case 0:
            return nCourse;
        case 1:
            return 22;
        case 2:
            return 23;
        case 3:
            return COURSE_SCOTTSDALE;
        case 4:
            return COURSE_THE_PREDATOR;
        case 5:
            return COURSE_SAHALEE;
        case 6:
            return COURSE_PINEHURST;
        case 7:
            return COURSE_BAY_HILL;
        case 15:
        case 16:
        case 17:
            return 24;
        default:
            return COURSE_SCOTTSDALE;
        }
    }
    return nCourse;
}

// Poses the character's skin for this frame: blends its changed morph targets (single view or game
// type 3 only), builds its matrices from the model's and points its drawn channels at them (override
// table nView); then the same for its current club's skin, from the club bone (SKEL_BONE_IGDRIVER)
// on. Sets bPosed, except for player 1000. nUnused: every caller passes 0.
void SKN_PoseCharacter(Character* pChar, int nUnused) {
    Skin* pClub;

    if (gSession.nSplitScreen == 0 || gSession.nGameType == GAMESTATE_FE_RUN) {
        SkinMorph_Update(pChar->pSkin, pChar->nView);
    }
    SKN_BuildMatrices(pChar->pSkin, pChar->pModel, 0, 0, pChar->nView);
    SKN_SetChannelMatrices(pChar->pSkin, pChar->nView);
    SkinPart_UpdateSkin_Empty(pChar->pSkin, pChar->nView);
    if (pChar->pClubSet != NULL) {
        pClub = pChar->pClubSet->apSkins[pChar->nClubClass];
        if (pClub != NULL) {
            SKN_BuildMatrices(pClub, pChar->pModel,
                              CharModel_GetBoneIndex(pChar->pModel, SKEL_BONE_IGDRIVER) - SKEL_BONE_IGDRIVER,
                              SKEL_BONE_IGDRIVER, pChar->nView);
            SKN_SetChannelMatrices(pClub, pChar->nView);
        }
    }
    pChar->bPosed = 1;
    if (pChar->nPlayer == 1000) {
        pChar->bPosed = 0;
    }
}

// Sets up SKN_DrawBoneTri's mesh objects, one per view: SD_TYPE_PRELIT_TEXTURED_LINE, with
// room for 3 vertices and 1 draw.
void SKN_InitTris(void) {
    DynRenderSize size;
    int i;

    size.nMaxVerts = 3;
    size.nMaxDraws = 1;
    for (i = 0; i < VIEWCONTROLLER_NUM_COURSE_VIEWS; i++) {
        SD_InitShaderObject(&gSkinBoneTris.aMesh[i], SD_TYPE_PRELIT_TEXTURED_LINE, &size);
    }
}

// Frees SKN_DrawBoneTri's mesh objects.
void SKN_ShutdownTris(void) {
    int i;

    for (i = 0; i < VIEWCONTROLLER_NUM_COURSE_VIEWS; i++) {
        SD_FreeShaderObject(&gSkinBoneTris.aMesh[i]);
    }
}

// Draws a gray triangle for view nView (0 or 1) through the positions of bones 1 and 7 of the
// character's model, bone 7 twice (so it covers no area); nothing when the model has fewer than 8
// bones.
static void SKN_DrawBoneTri(Character* pChar, int nView) {
    f32* apPositions[3];
    DynRenderFill fill;
    CharModel* pModel;
    int i;

    if (nView < 0 || nView >= VIEWCONTROLLER_NUM_COURSE_VIEWS) {
        return;
    }
    pModel = pChar->pModel;
    if (pModel->nBones <= 1 || pModel->nBones <= 7) {
        return;
    }
    apPositions[0] = pModel->pMatrices[1][3];
    apPositions[1] = pModel->pMatrices[7][3];
    apPositions[2] = pModel->pMatrices[7][3];
    for (i = 0; i < 3; i++) {
        gSkinBoneTris.aPositions[nView][i][0] = apPositions[i][0];
        gSkinBoneTris.aPositions[nView][i][1] = apPositions[i][1];
        gSkinBoneTris.aPositions[nView][i][2] = apPositions[i][2];
        gSkinBoneTris.aUVs[nView][i][0] = 0.0f;
        gSkinBoneTris.aUVs[nView][i][1] = 0.0f;
        gSkinBoneTris.aColors[nView][i][0] = 0x80;
        gSkinBoneTris.aColors[nView][i][1] = 0x80;
        gSkinBoneTris.aColors[nView][i][2] = 0x80;
        gSkinBoneTris.aColors[nView][i][3] = 0x80;
        gSkinBoneTris.aIndices[nView][i] = i;
    }
    fill.nCount = 3;
    fill.nVerts = 3;
    fill.pDraws = NULL;
    fill.pIndices = gSkinBoneTris.aIndices[nView];
    fill.pPos = gSkinBoneTris.aPositions[nView];
    fill.pColor = gSkinBoneTris.aColors[nView];
    fill.pTexCoord = gSkinBoneTris.aUVs[nView];
    RenderState_SetDrawFlags(0);
    RenderState_SetClipMode(GX_CLIP_ENABLE);
    RenderState_Flush();
    SD_FillShaderObject(&gSkinBoneTris.aMesh[nView], &fill, 1);
    SD_DrawShaderObject(&gSkinBoneTris.aMesh[nView]);
}

// SKN_DrawBoneTri for view nView on every character made so far that is not a golfer
// (Character_IsGolfer) and is neither CHARACTER_NOT_DRAWN nor CHARACTER_HIDDEN.
void SKN_DrawBoneTris(int nView) {
    int i;

    for (i = 0; i < gNumCharacters; i++) {
        if (!Character_IsGolfer(gCharacters[i]) && !(gCharacters[i]->uCharFlags
                                                     & (CHARACTER_NOT_DRAWN | CHARACTER_HIDDEN))) {
            SKN_DrawBoneTri(gCharacters[i], nView);
        }
    }
}

// Makes the current render context's viewport the one drawn to.
void RC_ApplyCurrentViewport(void) {
    RC_ApplyViewport(RC_spGetCurrentRenderCtx());
}

// Makes the render context's viewport (left, top, width, height) the one drawn to.
void RC_ApplyViewport(struct RC_SRenderCtx* pRenderCtx) {
    VM_SViewport* pRect;

    pRect = RC_spGetRenderCtxViewport(pRenderCtx);
    RenderView_SetViewport(VM_fGetViewportLeft(pRect), VM_fGetViewportTop(pRect), VM_fGetViewportWidth(pRect),
                VM_fGetViewportHeight(pRect));
}

// Lighting off after a lit draw.
void LI_ResetLights(void) {
    LI_ResetGXLights();
}

// Loads the lights for drawing pObj, in its space (NULL: in world space).
void LI_SetObjectLights(TObject* pObj) {
    LI_SetGXObjectLights(pObj);
}

// Loads the current light-fog environment's lights.
void LF_vApplyLightingEnvironment(void) {
    LI_vApplyLightingEnvironment(&LF_spGetCurrentLightFogEnvironment()->group);
}

// Sets the current light-fog environment's brightness: the factor its lights' colors are scaled by
// (1 by default).
void LF_vSetGeneralColorationColorModifier(f32 fColorModifier_p) {
    LF_spGetCurrentLightFogEnvironment()->group.aColorModifiers[0] = fColorModifier_p;
}

// Sets up a shader object of type nType (SD_EShaderObjectType): takes the type's hooks and
// calls its init hook with pDesc (for SD_TYPE_PRELIT_TEXTURED_LINE, a DynRenderSize).
void SD_InitShaderObject(ShaderObject* pObj, int nType, const void* pDesc) {
    pObj->nType = nType;
    pObj->pHooks = &gSDShaderObjectInterfaces[nType].shader;
    pObj->pHooks->pfnInit(pObj, pDesc);
}

// Calls the object's free hook, when its type has one.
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
// type (SD_TYPE_PRELIT_TEXTURED_LINE: a DynRenderFill and 1).
void SD_FillShaderObject(ShaderObject* pObj, const void* pData, int n) {
    pObj->pHooks->pfnFill(pObj, pData, n);
}

// Makes the environment's lights the ones drawn with.
void LI_vApplyLightingEnvironment(LI_SLightingEnvironment* spLightingEnvironment_p) {
    LI_vUseLightingEnvironment(spLightingEnvironment_p);
}

// Copies the character's position (its root bone's) to pOut; nothing without a character.
static void SKN_GetCharPosition(Character* pChar, f32* pOut) {
    if (pChar != NULL) {
        LLMath_CopyVec(pChar->pModel->pBones[0].vLocalPos, pOut);
    }
}

// Blends two SKABLENDFORMAT_MORPHS poses' morph weights into pOut, fWeight of the way from pA to pB
// (an animation blend node): in each of the three blocks, each of the 20 morphs set in either pose
// is blended and set in pOut (one set in only one pose blends with the other's value as it stands);
// then both inputs' bits are cleared.
void SKN_BlendMorphWeights(SkelPose1* pA, SkelPose1* pB, SkelPose1* pOut, f32 fWeight) {
    u32 aBits[4];   // only 20 bits are used; the size is not known
    int i;
    int j;
    SkelPoseBlock* pBlockA;
    SkelPoseBlock* pBlockB;
    SkelPoseBlock* pBlockOut;

    for (i = 0; i < SKELPOSE_NUM_BLOCKS; i++) {
        pBlockA = &pA->aBlocks[i];
        pBlockB = &pB->aBlocks[i];
        pBlockOut = &pOut->aBlocks[i];
        BitArray_MergeArrayWithOr(pBlockA->aBits, pBlockB->aBits, aBits, SKELPOSE_NUM_MORPHS);
        BitArray_CopyArray(aBits, pBlockOut->aBits, SKELPOSE_NUM_MORPHS);
        for (j = 0; j < SKELPOSE_NUM_MORPHS; j++) {
            if (BitArray_TestBit(aBits, j)) {
                pBlockOut->aMorphWeights[j] = fWeight * (pBlockB->aMorphWeights[j] -
                                                         pBlockA->aMorphWeights[j]) +
                                              pBlockA->aMorphWeights[j];
            }
        }
        BitArray_ClearArray(pBlockA->aBits, SKELPOSE_NUM_MORPHS);
        BitArray_ClearArray(pBlockB->aBits, SKELPOSE_NUM_MORPHS);
    }
}

// Byte-swaps nEntries SkinMatrixList entries, in place.
static void SKN_SwapMatrixLists(SkinMatrixList* pEntries, s32 nEntries) {
    SwapField aFields[5] = { { 4, 4 }, { 4, 4 }, { 2, 2 }, { 2, 2 }, { 4, 2 } };
    void* pSrc;
    void* pDst;
    int i;
    SkinMatrixList* pEntry = pEntries;

    for (i = 0; i < nEntries; i++) {
        pSrc = pDst = pEntry;
        ByteSwap_Records(&pSrc, &pDst, aFields, 5, 1);
        pEntry++;
    }
}

// Byte-swaps each of nEntries SkinMatrixList entries' matrix numbers, in place; pMatrixIndexes must
// already be a pointer.
static void SKN_SwapMatrixIndexes(SkinMatrixList* pEntries, s32 nEntries) {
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

// Byte-swaps nEntries SkinMatrixBlend entries, in place.
static void SKN_SwapMatrixBlends(SkinMatrixBlend* pEntries, s32 nEntries) {
    SwapField aFields[3] = { { 2, 2 }, { 6, 2 }, { 12, 4 } };
    void* pSrc;
    void* pDst;
    int i;
    SkinMatrixBlend* pEntry = pEntries;

    for (i = 0; i < nEntries; i++) {
        pSrc = pDst = pEntry;
        ByteSwap_Records(&pSrc, &pDst, aFields, 3, 1);
        pEntry++;
    }
}

// Called when a hole starts, with 1800, or 3600 in split screen.
void SKN_Init_Empty(int n) {
}

// Frees gpSkinFrameBuffer, when set, and clears it and its two counts.
void SKN_Shutdown(void) {
    if (gpSkinFrameBuffer != NULL) {
        Circular_MemFreeFunc(gpSkinFrameBuffer);
    }
    gpSkinFrameBuffer = NULL;
    gSkinFrameBufferSize = 0;
    gSkinFrameBufferUsed = 0;
}

// Clears gSkinFrameBufferUsed; called each frame before the characters are posed.
void SKN_BeginFrame(void) {
    gSkinFrameBufferUsed = 0;
}

// Makes a model copied from its file usable, once (SKINMODEL_FIXED_UP marks it done): its offsets
// become pointers, its matrix lists and matrix blends are byte-swapped. A model that is not version
// 4 is cleared to an empty version 4 one instead.
static void SKN_FixupModel(SkinModel* pModel) {
    int i;

    if (pModel->uFlags & SKINMODEL_FIXED_UP) {
        return;
    }
    if (pModel->nVersion != SKINMODEL_VERSION) {
        memset(pModel, 0, sizeof(SkinModel));
        pModel->nVersion = SKINMODEL_VERSION;
        pModel->nUnread1 = 0;
        pModel->nUnread2 = pModel->nUnread3 = pModel->nUnread4 = pModel->nUnread5 = -1;
        pModel->nUnread6 = pModel->nUnread7 = -1;
        pModel->nUnread8 = pModel->nUnread9 = -1;
        pModel->uFlags = SKINMODEL_FIXED_UP;
        return;
    }
    if (pModel->pPoses != NULL) {
        pModel->pPoses = (BonePose*)((u8*)pModel + (uptr)pModel->pPoses);
    }
    if (pModel->pUnreadRecord != NULL) {
        pModel->pUnreadRecord = (SkinBlock*)((u8*)pModel + (uptr)pModel->pUnreadRecord);
    }
    if (pModel->pUnreadRecords != NULL) {
        pModel->pUnreadRecords = (SkinBlock*)((u8*)pModel + (uptr)pModel->pUnreadRecords);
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
    SKN_SwapMatrixLists(pModel->pMatrixLists, pModel->nMatrixLists);
    SKN_SwapMatrixBlends(pModel->pMatrixBlends, pModel->nMatrices);
    for (i = 0; i < pModel->nMatrixLists; i++) {
        if (pModel->pMatrixLists[i].pMatrixIndexes != NULL) {
            pModel->pMatrixLists[i].pMatrixIndexes = (s32*)((u8*)pModel
                                                            + (uptr)pModel->pMatrixLists[i].pMatrixIndexes);
        }
        SKN_SwapMatrixIndexes(pModel->pMatrixLists, pModel->nMatrixLists);
    }
    pModel->uFlags |= SKINMODEL_FIXED_UP;
}

// Builds the skin's matrices for this frame; nothing without its render data. The first
// SkinModel.nBones, one per bone, are the character model's, from nFirst on, each taken nSkip
// further along there (not copied when the skin uses the model's own). Each later one that the
// chosen channels use (its bit in aMatrixBits, SkinPart_UpdateMarks) is a weighted sum of up to three
// others (SkinModel.pMatrixBlends). nView, the character's, is not used.
static void SKN_BuildMatrices(Skin* pSkin, CharModel* pCharModel, int nSkip, int nFirst, int nView) {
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
    if (pSkin->pSkinMatrices != pCharModel->pSkinMatrices) {
        Mem_cpy(pSkin->pSkinMatrices[nFirst], pCharModel->pSkinMatrices[nFirst + nSkip],
                (pSkin->pModel->nBones - nFirst) * sizeof(*pSkin->pSkinMatrices));
    }
    aMtx = pSkin->pSkinMatrices;
    for (i = pSkin->pModel->nBones; i < nMatrices; i++) {
        if (BitArray_TestBit(pSkin->aMatrixBits, i)) {
            pEntry = &pSkin->pModel->pMatrixBlends[i];
            nBones = pEntry->nBones;
            memset(aMtx[i], 0, sizeof(aMtx[i]));
            for (j = 0; j < nBones; j++) {
                pDst = aMtx[i];
                fWeight = pEntry->aWeights[j];
                for (k = 0, pSrc = aMtx[pEntry->aBones[j]]; k < 4; k++) {
                    LLMath_AddScale(pDst[k], pSrc[k], fWeight, pDst[k]);
                }
            }
        }
    }
}

// Makes each matrix channel the skin draws (its bit in aMatrixListBits) stand for the skin's matrices, in
// its override table nView; nothing without the table or render data.
static void SKN_SetChannelMatrices(Skin* pSkin, int nView) {
    int i;
    s32 nEntries;
    HwsOverrideTable* pTable;

    if (pSkin->apOverride[nView] != NULL && (pSkin->uFlags & SKIN_HAS_RENDER_DATA)) {
        pTable = pSkin->apOverride[nView];
        nEntries = pSkin->pModel->nMatrixLists;
        for (i = 0; i < nEntries; i++) {
            if (BitArray_TestBit(pSkin->aMatrixListBits, i)) {
                HwsOverrideTable_SetChannel(pTable, pSkin->pModel->pMatrixLists[i].nChannel,
                                            pSkin->pSkinMatrices);
            }
        }
    }
}

// Byte-swaps a model file's header (the 0x140-byte SkinModel), in place.
static void SKN_SwapModelHeader(SkinModel* pModel) {
    SwapField aFields[26] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 2, 2 },
                              { 2, 2 }, { 2, 2 }, { 2, 2 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 8, 1 }, { 224, 4 } };
    void* pSrc;
    void* pDst;

    pDst = pSrc = pModel;
    ByteSwap_Records(&pSrc, &pDst, aFields, 26, 1);
}

// Byte-swaps a skin description's header (the 0x120-byte SkinDesc), in place.
static void SKN_SwapDescHeader(SkinDesc* pDesc) {
    SwapField aFields[48] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 100, 4 } };
    void* pSrc;
    void* pDst;

    pDst = pSrc = pDesc;
    ByteSwap_Records(&pSrc, &pDst, aFields, 48, 1);
}

// fake match: written in place, &pDesc->pChannels[nChannel] gives the caller other registers.
static inline SkinChannel* SkinDesc_GetChannel(SkinDesc* pDesc, int nChannel) {
    return &pDesc->pChannels[nChannel];
}

// Byte-swaps a skin description's arrays (its header is SKN_SwapDescHeader's), in place, and turns
// the offsets of its pass lists' and channels' data into pointers. Version 8 descriptions of minor
// version 0 have the old layout of pMaterialEntries (SkinOldMaterialEntry) and are converted to
// minor version 1.
static void SKN_SwapDesc(SkinDesc* pDesc) {
    SwapField aMaterialEntryFields[10] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 2, 2 }, { 2, 2 },
                                           { 4, 4 }, { 4, 4 }, { 8, 4 }, { 8, 4 } };
    SwapField aOldMaterialEntryFields[9] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                                             { 4, 4 }, { 8, 4 }, { 8, 4 } };
    SwapField aMaterialFields[3] = { { 4, 4 }, { 4, 4 }, { 16, 4 } };
    SwapField aPassListFields[5] = { { 4, 4 }, { 4, 4 }, { 8, 1 }, { 4, 4 }, { 4, 4 } };
    SwapField aChannelFields[4] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aGeomFields[12] = { { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 },
                              { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aPartFields[3] = { { 8, -8 }, { 4, 4 }, { 4, 4 } };
    SwapField aVariantFields[5] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aSetFields[5] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aSetVariantFields[4] = { { 8, -8 }, { 4, 4 }, { 4, 4 }, { 4, 4 } };
    SwapField aSetOptionFields[5] = { { 8, -8 }, { 12, 4 }, { 12, 4 }, { 12, 4 }, { 4, 4 } };
    SwapField aLinkFields[2] = { { 8, -8 }, { 4, 4 } };
    SwapField aBlockFields[3] = { { 64, 4 }, { 12, 4 }, { 4, 4 } };
    SwapField aUVFields[2] = { { 8, 4 }, { 8, 4 } };
    SkinOldMaterialEntry old;
    SkinMaterialEntry* pEntry;
    SkinChannel* pChannel;
    u8* pData;
    int i;
    int j;
    u8* p;
    void* pSrc;
    void* pDst;
    s32 n;

    if (pDesc->nVersion > 8 || (pDesc->nVersion == 8 && pDesc->nMinorVersion == 1)) {
        // fake match: this walk alone uses p and j, every other one pData and i.
        p = (u8*)pDesc->pMaterialEntries;
        for (j = 0; j < pDesc->nMaterials; j++) {
            pSrc = pDst = p;
            ByteSwap_Records(&pSrc, &pDst, aMaterialEntryFields, 10, 1);
            p += sizeof(SkinMaterialEntry);
        }
    } else if (pDesc->nVersion == 8 && pDesc->nMinorVersion == 0) {
        pData = (u8*)pDesc->pMaterialEntries;
        if (pData != NULL) {
            for (i = 0; i < pDesc->nMaterials; i++) {
                pSrc = pDst = pData;
                ByteSwap_Records(&pSrc, &pDst, aOldMaterialEntryFields, 9, 1);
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
            ByteSwap_Records(&pSrc, &pDst, aMaterialFields, 3, 1);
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
            ByteSwap_Records(&pSrc, &pDst, aPassListFields, 5, 1);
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
            ByteSwap_Records(&pSrc, &pDst, aChannelFields, 4, 1);
            pData += sizeof(SkinChannel);
        }
    }

    // Each channel's data: its layout depends on the channel's flags.
    for (i = 0; i < pDesc->nChannels; i++) {
        if (pDesc->pChannels[i].pData != NULL) {
            pDesc->pChannels[i].pData = (SkinVert*)((u8*)pDesc + (uptr)pDesc->pChannels[i].pData);
        }
        pChannel = SkinDesc_GetChannel(pDesc, i);
        pData = (u8*)pChannel->pData;
        n = pChannel->nItems;
        if (pData == NULL) {
            pChannel->pData = NULL;
        } else if (pChannel->uFlags & (SKINCHANNEL_POSITIONS | 0x20)) {
            pSrc = pDst = pData;
            // fake match: (n * 4) << 1 is n * 8, the positions' size.
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, (n * 4) << 1, 2);
            pData += (n * 4) << 1;
            pSrc = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 4, 1);
            pData += n * 4;
            if (pChannel->uFlags & SKINCHANNEL_VERTEX_NUMBERS) {
                pSrc = pData;
                BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 2, 2);
            } else if (pChannel->uFlags & SKINCHANNEL_TEXCOORDS) {
                pSrc = pData;
                // fake match: n * sizeof(u32) for n * 4.
                BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * sizeof(u32), 2);
            }
        } else if (pChannel->uFlags & SKINCHANNEL_TEXCOORDS) {
            pSrc = pDst = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 4, 2);
        } else if (pChannel->uFlags & (SKINCHANNEL_VERTEX_NUMBERS | 0x808)) {
            pSrc = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * 2, 2);
        } else if (pChannel->uFlags & (SKINCHANNEL_MATRICES | SKINCHANNEL_OVERRIDE | 4)) {
            pSrc = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, n * sizeof(f32[4][4]), 4);
        } else if (pChannel->uFlags & SKINCHANNEL_INDICES) {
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
        ByteSwap_Records(&pSrc, &pDst, aGeomFields, 12, 1);
        pData += sizeof(SkinGeom);
    }

    pData = (u8*)pDesc->pParts;
    if (pData != NULL && pDesc->nParts != 0) {
        for (i = 0; i < pDesc->nParts; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aPartFields, 3, 1);
            pData += sizeof(SkinPartDef);
        }
    }

    pData = (u8*)pDesc->pVariants;
    if (pData != NULL && pDesc->nVariants != 0) {
        for (i = 0; i < pDesc->nVariants; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aVariantFields, 5, 1);
            pData += sizeof(SkinVariant);
        }
    }

    pData = (u8*)pDesc->pOptions;
    if (pData != NULL) {
        if (pDesc->nOptions != 0 && pData != NULL && pDesc->nOptions != 0) {
            pSrc = pDst = pData;
            BYTESWAP_SWAPDATA((u8**)&pSrc, pData, pDesc->nOptions * sizeof(SkinOption), 4);
        }
    }

    pData = (u8*)pDesc->pLinks;
    if (pData != NULL && pDesc->nLinks != 0) {
        for (i = 0; i < pDesc->nLinks; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aLinkFields, 2, 1);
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
            ByteSwap_Records(&pSrc, &pDst, aSetFields, 5, 1);
            pData += sizeof(SkinSet);
        }
    }

    pData = (u8*)pDesc->pSetVariants;
    if (pData != NULL && pDesc->nSetVariants != 0) {
        for (i = 0; i < pDesc->nSetVariants; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aSetVariantFields, 4, 1);
            pData += sizeof(SkinSetVariant);
        }
    }

    pData = (u8*)pDesc->pSetOptions;
    if (pData != NULL && pDesc->nSetOptions != 0) {
        for (i = 0; i < pDesc->nSetOptions; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aSetOptionFields, 5, 1);
            pData += sizeof(SkinSetOption);
        }
    }

    pData = (u8*)pDesc->pUnreadRecords;
    if (pData != NULL && pDesc->nUnreadRecords != 0) {
        for (i = 0; i < pDesc->nUnreadRecords; i++) {
            pSrc = pDst = pData;
            ByteSwap_Records(&pSrc, &pDst, aBlockFields, 3, 1);
            pData += sizeof(SkinBlock);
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
            ByteSwap_Records(&pSrc, &pDst, aUVFields, 2, 1);
            pData += sizeof(SkinUVTransform);
        }
    }
}

// Byte-swaps the model's bone poses.
static void SKN_SwapBonePoses(BonePose* pBones, s32 nBones) {
    u8* pSrc;

    pSrc = (u8*)pBones;
    BYTESWAP_SWAPDATA(&pSrc, (u8*)pBones, nBones * sizeof(BonePose), 4);
}

// Gives a skin what posing and drawing it needs (SKIN_HAS_RENDER_DATA marks a skin that has it); 0
// when it already had it, else 1: its matrices, the aMatrixBits and aMatrixListBits bit arrays, cleared,
// and with a description the first of its morph memories and override tables. Its choices and all
// its morph targets are marked changed. bInitParts: also call SkinPart_InitSkin_Empty.
s32 SKN_AllocRenderData(Skin* pSkin, u8 bInitParts) {
    SkinModel* pModel;
    SkinDesc* pDesc;
    s32 nSize;

    if (pSkin->uFlags & SKIN_HAS_RENDER_DATA) {
        return 0;
    }
    pModel = pSkin->pModel;
    pDesc = pModel->pDesc;
    pSkin->pSkinMatrices = Circular_MemAllocFunc(pModel->nMatrices * sizeof(*pSkin->pSkinMatrices),
                                                 MEMTYPE_LOW, 0x80,
                                            "Skin.c", 0x500);
    pSkin->aMatrixBits = Circular_MemAllocFunc((pModel->nMatrices + 31) / 32 * 4, MEMTYPE_LOW, 0,
                                                "Skin.c", 0x50C);
    pSkin->aMatrixListBits = Circular_MemAllocFunc((pModel->nMatrixLists + 31) / 32 * 4, MEMTYPE_LOW, 0,
                                              "Skin.c", 0x50D);
    BitArray_ClearArray(pSkin->aMatrixBits, pModel->nMatrices);
    BitArray_ClearArray(pSkin->aMatrixListBits, pModel->nMatrixLists);
    if (pDesc != NULL) {
        SkinPart_GetMaxOptionsSize(pSkin);
        nSize = SkinMorph_GetBlendSize(pSkin);
        if (nSize != 0) {
            pSkin->apMemBlock[0] = HwsMemBlock_CreateLow(pModel->pDesc, nSize);
        }
        pSkin->apOverride[0] = HwsOverrideTable_CreateLow(pModel->pDesc, 0);
        pSkin->uFlags = SKIN_CHOICES_CHANGED;
        if (bInitParts) {
            SkinPart_InitSkin_Empty(pSkin);
        }
    }
    SkinMorph_UpdateAllTargets(pSkin);
    pSkin->uFlags |= SKIN_HAS_RENDER_DATA;
    return 1;
}

// Frees what SKN_AllocRenderData gave the skin, after waiting for the GPU to finish drawing; 0 when
// it had none, else 1. With a description, also the unused memory block and the data the
// description's channels own (SKN_FreeDescChannelData).
s32 SKN_FreeRenderData(Skin* pSkin) {
    SkinModel* pModel;

    if (!(pSkin->uFlags & SKIN_HAS_RENDER_DATA)) {
        return 0;
    }
    DL_vWaitForEndOfDrawing();
    pModel = pSkin->pModel;
    if (pModel != NULL && pModel->pDesc != NULL) {
        HwsMemBlock_Destroy(pSkin->pUnusedMemBlock);
        pSkin->pUnusedMemBlock = NULL;
        HwsMemBlock_Destroy(pSkin->apMemBlock[0]);
        pSkin->apMemBlock[0] = NULL;
        HwsOverrideTable_Destroy(pSkin->apOverride[0]);
        pSkin->apOverride[0] = NULL;
        SKN_FreeDescChannelData(pSkin->pModel->pDesc);
    }
    SkinPart_ShutdownSkin_Empty(pSkin);
    if (pSkin->pSkinMatrices != NULL) {
        Circular_MemFreeFunc(pSkin->pSkinMatrices);
    }
    pSkin->pSkinMatrices = NULL;
    if (pSkin->aMatrixBits != NULL) {
        Circular_MemFreeFunc(pSkin->aMatrixBits);
    }
    pSkin->aMatrixBits = NULL;
    if (pSkin->aMatrixListBits != NULL) {
        Circular_MemFreeFunc(pSkin->aMatrixListBits);
    }
    pSkin->aMatrixListBits = NULL;
    pSkin->uFlags &= ~SKIN_HAS_RENDER_DATA;
    return 1;
}

// Makes a skin from its file (pData: a SkinModel; version 4 carries a SkinDesc at pDesc's offset).
// The file's headers are byte-swapped in place the first time (SKINMODEL_SWAPPED marks it). The
// model and its description are copied into memory of their own (bHighMem: MEMTYPE_HIGH instead of
// MEMTYPE_LOW) and made usable; the pose starts at the model's bone poses; the skin gets its part
// choices, morph state and render data (SKN_AllocRenderData). A choice changes all its copies
// meanwhile (SkinPart_SetChangeAllCopies).
Skin* SKN_Create(u8* pData, u8 bHighMem) {
    SkinModel* pModel;
    Skin* pSkin;
    SkinDesc* pDesc;
    BonePose* pBones;
    s32 nDescSize;
    s32 nSize;
    u8 bSwap;
    int i;
    u8 bOldChangeAll;

    bOldChangeAll = SkinPart_GetChangeAllCopies();
    SkinPart_SetChangeAllCopies(1);
    pSkin = Circular_MemAllocFunc(sizeof(Skin), MEMTYPE_LOW, 0x80, "Skin.c", 0x5C4);
    memset(pSkin, 0, sizeof(Skin));
    pModel = (SkinModel*)pData;     // the file's model, then the copy
    if ((pModel->uFlags & SKINMODEL_SWAPPED) != SKINMODEL_SWAPPED) {
        SKN_SwapModelHeader((SkinModel*)pData);
        bSwap = 1;
        ((SkinModel*)pData)->uFlags |= SKINMODEL_SWAPPED;
    } else {
        bSwap = 0;
    }
    if (pModel->nVersion == SKINMODEL_VERSION) {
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
    if (bHighMem) {
        pSkin->pModel = Circular_MemAllocFunc(nSize, MEMTYPE_HIGH, 0x80, "Skin.c", 0x5EF);
    } else {
        pSkin->pModel = Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 0x80, "Skin.c", 0x5F3);
    }
    memcpy(pSkin->pModel, pModel, nSize);
    pModel = pSkin->pModel;
    SKN_FixupModel(pModel);
    pModel->nSize = nSize;
    if (nDescSize != 0) {
        if (bHighMem) {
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
    BitArray_FillArray(pSkin->pose.aRotBits, SKEL_MAX_BONES);
    BitArray_FillArray(pSkin->pose.aPosBits, SKEL_MAX_BONES);
    BitArray_FillArray(pSkin->pose.aPosBlendBits, SKEL_MAX_BONES);
    BitArray_FillArray(pSkin->pose.aRotBlendBits, SKEL_MAX_BONES);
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
    SkinPart_SetChangeAllCopies(bOldChangeAll);
    SKN_AllocRenderData(pSkin, 0);
    return pSkin;
}
