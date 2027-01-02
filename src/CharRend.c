// CharRend.c: draws the characters. SKN_PoseCharacter builds a character's skin and its club's for the
// frame, SKN_DrawCharacter lights and draws them (or only their shadow parts). Small functions of the
// lights, shader objects and viewport follow.

#include "game_types.h"
#include "engine.h"
#include "camera.h"
#include "lighting.h"
#include "dynobj.h"
#include "charstate.h"
#include "ball.h"
#include "terrain.h"
#include "shaderdata.h"
#include "game.h"
#include "unsorted/cull.h"

static int  SKN_GetLightCourse(void);
static void SKN_GetCharPosition(Character* pChar, f32* pOut);

s32 gCharRendCurrentBuffer;     // written by CharacterRender_SetCurrentBuffer, read nowhere else
SkinTris gSkinBoneTris;         // SKN_DrawBoneTri's triangle and mesh object, per view

// Records which buffer this frame draws to for the characters (gCharRendCurrentBuffer):
// gomainloop.c passes the video field's parity (gDispFrameCount & 1) each frame outside start-up; when
// the value equals that parity, which with that one caller is always, the stored value flips
// instead. Nothing reads it.
void CharacterRender_SetCurrentBuffer(s32 iBuffer) {
    s32 iNew;

    iNew = iBuffer;
    if (iNew == (s32)(gDispFrameCount & 1)) {
        iNew = gCharRendCurrentBuffer ^ 1;
    }
    gCharRendCurrentBuffer = iNew;
}

// Starts a frame of character drawing: empty. Character_PreRenderAll
// and FEgolferanim.c call it first.
void CharacterRender_StartNewFrame(void) {
}

// Sets the renderer up for drawing the characters: the identity model matrix, the render context's
// matrices and the camera's, blend source alpha over inverse source alpha. Character_RenderAll and
// shadow.c call it first, with the flags they draw with, which it does not read.
void CharacterRender_RenderSetup(u32 uFlags) {
    RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
    RC_vUpdateCurrentRenderCtxTransformationMatrices();
    RenderState_SetCameraMatrices();
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_Flush();
}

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

static f32 CharRend_OrderConstants(f32 x) {     // fake match: never called, puts 0.0 first in the constants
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

// The course whose lighting entry SKN_DrawCharacter lights a character with: the
// current course, except on course 7 (the target games), where the hole (from 0) picks: 0 itself,
// 1-7 courses 22, 23, 13, 9, 16, 20 and 8, 15-17 course 24, any other 13.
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
            return 13;
        case 4:
            return 9;
        case 5:
            return 16;
        case 6:
            return 20;
        case 7:
            return 8;
        case 15:
        case 16:
        case 17:
            return 24;
        default:
            return 13;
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
