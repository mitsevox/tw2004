// CharRend.c: draws the characters. CharacterRender_PreRender poses a character's skin and its club's for
// the frame, CharacterRender_Render lights and draws them (or only their shadow parts).
// CharacterRender_DrawBoneLines draws a line between two bones of each character that is not a golfer. Small
// functions of the lights, shader objects and viewport follow.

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

static int  CharacterRender_GetLightEntry(void);
static void CharacterRender_GetPosition(TCharacter* pChar, f32* pOut);

s32 gCharRendCurrentBuffer;     // written by CharacterRender_SetCurrentBuffer, read nowhere else
CharBoneLines gCharRendBoneLines;       // CharacterRender_DrawBoneLine's line and mesh object, per view

// Notes which of two buffers this frame's characters are for. Nothing reads it. Given this frame's video
// field, as its one caller does, it takes the other buffer to the last frame's.
void CharacterRender_SetCurrentBuffer(s32 iOBFBuffer_p) {
    s32 nBuffer;

    nBuffer = iOBFBuffer_p;
    if (nBuffer == (s32)(gDispFrameCount & 1)) {
        nBuffer = gCharRendCurrentBuffer ^ 1;
    }
    gCharRendCurrentBuffer = nBuffer;
}

// Called before a frame's characters are posed. Does nothing.
void CharacterRender_StartNewFrame(void) {
}

// Sets the renderer up for drawing characters. flags, the SKIN_DRAW_* they are drawn with, is not read.
void CharacterRender_RenderSetup(u32 flags) {
    RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
    RC_vUpdateCurrentRenderCtxTransformationMatrices();
    RenderState_SetCameraMatrices();
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    RenderState_Flush();
}

// Draws the "shadow" part of the character's skin and of its current club's skin.
static void CharacterRender_DrawShadowParts(TCharacter* pChar) {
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

// Draws every part but "shadow" of the character's skin and of its current club's skin.
void CharacterRender_DrawParts(TCharacter* pChar) {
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
    CharacterRender_DrawClubParts(pChar);
}

// Draws every part but "shadow" of the character's current club's skin, when it has one.
void CharacterRender_DrawClubParts(TCharacter* pChar) {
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

// Draws the character and its club: only their "shadow" parts with SKIN_DRAW_SHADOW (the color handed over is
// not used), else the other parts, lit by LF_ENV_DEFAULT (SKIN_DRAW_LIGHT_SET_3) or by LF_ENV_CHARACTERS with
// its own settings for the course. The darker the ground under it, the dimmer it is lit, down to half.
void CharacterRender_Render(TCharacter* pCharacter, u32 flags) {
    static f32 vShadowColor[4] = { 128.0f, 128.0f, 128.0f, 128.0f };
    f32 vPos[3];
    f32 vColor[4];
    LightParams* pLights;
    DC_EClippingMethod eClipMethod;
    u32 uShadow;

    if (pCharacter->pCourseLights != NULL) {
        pLights = &pCharacter->pCourseLights[CharacterRender_GetLightEntry()];
    } else {
        pLights = NULL;
    }
    uShadow = flags & SKIN_DRAW_SHADOW;
    if (!uShadow) {
        if (flags & SKIN_DRAW_LIGHT_SET_3) {
            LF_vSetCurrentLightFogEnvironment(LF_ENV_DEFAULT);
        } else {
            LF_vSetCurrentLightFogEnvironment(LF_ENV_CHARACTERS);
            if (pLights != NULL) {
                LF_vSetLightModifiers(pLights);
            }
        }
        if (!(flags & SKIN_DRAW_LIGHT_SET_3)) {
            LF_vSetDynamicLightModifiers();
        }
        CharacterRender_GetPosition(pCharacter, vPos);
        LF_vSetGeneralColorationColorModifier(0.5f * Ter_GetAmbientLight(Ter_GetTGD(), vPos) + 0.5f);
        LF_vApplyLightingEnvironment();
        LF_UseCurrentFogSettings();
    }
    LF_UpdateFog();
    LI_SetObjectLights(NULL);
    if (uShadow) {
        eClipMethod = DC_CLIP_IN_VIEW;
    } else if (pCharacter->nClipResult != CLIP_IN_VIEW) {
        eClipMethod = DC_CLIP_UNTESTED;
    } else {
        eClipMethod = DC_CLIP_IN_VIEW;
    }
    if (uShadow) {
        LLMath_CopyVec(vShadowColor, vColor);
        switch (eClipMethod) {
        case DC_CLIP_IN_VIEW:
            RenderState_SetClipMode(GX_CLIP_DISABLE);
            break;
        case DC_CLIP_UNTESTED:
            RenderState_SetClipMode(GX_CLIP_DISABLE);
            break;
        default:
            RenderState_SetClipMode(GX_CLIP_ENABLE);
            break;
        }
        RenderState_Flush();
        SD_SetShaderTypeParameters(SD_TYPE_SHADOW_MASK, vColor);
        CharacterRender_DrawShadowParts(pCharacter);
    } else {
        switch (eClipMethod) {
        case DC_CLIP_IN_VIEW:
            RenderState_SetClipMode(GX_CLIP_DISABLE);
            break;
        case DC_CLIP_UNTESTED:
            RenderState_SetClipMode(GX_CLIP_DISABLE);
            break;
        default:
            RenderState_SetClipMode(GX_CLIP_ENABLE);
            break;
        }
        RenderState_Flush();
        CharacterRender_DrawParts(pCharacter);
    }
    LI_ResetLights();
}

// The entry of TCharacter.pCourseLights that fits the current hole: the course's, but the target games
// (COURSE_SKILLZ) have entries of their own for some holes and borrow other courses' for the rest.
static int CharacterRender_GetLightEntry(void) {
    int nCourse;

    nCourse = Game_GetCourse();
    if (nCourse == COURSE_SKILLZ) {
        switch (Game_GetCurHoleNum()) {
        case 0:
            return nCourse;
        case 1:
            return LIGHTPARAMS_SKILLZ_HOLE_2;
        case 2:
            return LIGHTPARAMS_SKILLZ_HOLE_3;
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
            return LIGHTPARAMS_SKILLZ_HOLES_16_18;
        default:
            return COURSE_SCOTTSDALE;
        }
    }
    return nCourse;
}

// Poses the character's skin and its current club's on its model, ready to draw. The skin's morph targets are
// blended too, but not in a split-screen round. bPosed stays 0 for a character with no player. flags is not
// read.
void CharacterRender_PreRender(TCharacter* pCharacter, u32 flags) {
    Skin* pClub;

    if (gSession.nSplitScreen == 0 || gSession.nGameType == GAMESTATE_FE_RUN) {
        SkinMorph_Update(pCharacter->pSkin, pCharacter->nView);
    }
    SKN_BuildMatrices(pCharacter->pSkin, pCharacter->pSkeleton, 0, 0, pCharacter->nView);
    SKN_SetChannelMatrices(pCharacter->pSkin, pCharacter->nView);
    SkinPart_UpdateSkin_Empty(pCharacter->pSkin, pCharacter->nView);
    if (pCharacter->pClubSet != NULL) {
        pClub = pCharacter->pClubSet->apSkins[pCharacter->nClubClass];
        if (pClub != NULL) {
            SKN_BuildMatrices(pClub, pCharacter->pSkeleton,
                              SKEL_GetBoneIDIndex(pCharacter->pSkeleton, SKEL_BONE_IGDRIVER)
                                  - SKEL_BONE_IGDRIVER,
                              SKEL_BONE_IGDRIVER, pCharacter->nView);
            SKN_SetChannelMatrices(pClub, pCharacter->nView);
        }
    }
    pCharacter->bPosed = 1;
    if (pCharacter->nPlayer == CHARACTER_NO_PLAYER) {
        pCharacter->bPosed = 0;
    }
}

// Makes the mesh object of CharacterRender_DrawBoneLine for each view.
void CharacterRender_InitModule(void) {
    DynRenderSize size;
    int i;

    size.nMaxVerts = 3;
    size.nMaxDraws = 1;
    for (i = 0; i < VIEWCONTROLLER_NUM_COURSE_VIEWS; i++) {
        SD_InitShaderObject(&gCharRendBoneLines.aMesh[i], SD_TYPE_PRELIT_TEXTURED_LINE, &size);
    }
}

// Frees what CharacterRender_InitModule made.
void CharacterRender_CloseModule(void) {
    int i;

    for (i = 0; i < VIEWCONTROLLER_NUM_COURSE_VIEWS; i++) {
        SD_FreeShaderObject(&gCharRendBoneLines.aMesh[i]);
    }
}

// Draws a gray, untextured line from bone 1 of the character's model to bone 7, in view nView. Nothing for
// a model without a bone 7, or for a view that is not one of the course's.
static void CharacterRender_DrawBoneLine(TCharacter* pChar, int nView) {
    f32* apPositions[3];
    DynRenderFill fill;
    TSkeleton* pModel;
    int i;

    if (nView < 0 || nView >= VIEWCONTROLLER_NUM_COURSE_VIEWS) {
        return;
    }
    pModel = pChar->pSkeleton;
    if (pModel->nBones <= 1 || pModel->nBones <= 7) {
        return;
    }
    apPositions[0] = pModel->pMatrices[1][3];
    apPositions[1] = pModel->pMatrices[7][3];
    apPositions[2] = pModel->pMatrices[7][3];
    for (i = 0; i < 3; i++) {
        gCharRendBoneLines.aPositions[nView][i][0] = apPositions[i][0];
        gCharRendBoneLines.aPositions[nView][i][1] = apPositions[i][1];
        gCharRendBoneLines.aPositions[nView][i][2] = apPositions[i][2];
        gCharRendBoneLines.aUVs[nView][i][0] = 0.0f;
        gCharRendBoneLines.aUVs[nView][i][1] = 0.0f;
        gCharRendBoneLines.aColors[nView][i][0] = 0x80;
        gCharRendBoneLines.aColors[nView][i][1] = 0x80;
        gCharRendBoneLines.aColors[nView][i][2] = 0x80;
        gCharRendBoneLines.aColors[nView][i][3] = 0x80;
        gCharRendBoneLines.aIndices[nView][i] = i;
    }
    fill.nCount = 3;
    fill.nVerts = 3;
    fill.pDraws = NULL;
    fill.pIndices = gCharRendBoneLines.aIndices[nView];
    fill.pPos = gCharRendBoneLines.aPositions[nView];
    fill.pColor = gCharRendBoneLines.aColors[nView];
    fill.pTexCoord = gCharRendBoneLines.aUVs[nView];
    RenderState_SetDrawFlags(0);
    RenderState_SetClipMode(GX_CLIP_ENABLE);
    RenderState_Flush();
    SD_FillShaderObject(&gCharRendBoneLines.aMesh[nView], &fill, 1);
    SD_DrawShaderObject(&gCharRendBoneLines.aMesh[nView]);
}

// Draws the bone line (CharacterRender_DrawBoneLine) of every character that is not a golfer and is
// neither hidden nor switched off (CHARACTER_HIDDEN, CHARACTER_NOT_DRAWN).
void CharacterRender_DrawBoneLines(int nView) {
    int i;

    for (i = 0; i < gNumCharacters; i++) {
        if (!Character_IsHuman(gCharacters[i]) && !(gCharacters[i]->uCharFlags
                                                     & (CHARACTER_NOT_DRAWN | CHARACTER_HIDDEN))) {
            CharacterRender_DrawBoneLine(gCharacters[i], nView);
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
    RenderView_SetViewport(VM_fGetViewportLeft(pRect), VM_fGetViewportTop(pRect),
                           VM_fGetViewportWidth(pRect), VM_fGetViewportHeight(pRect));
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
static void CharacterRender_GetPosition(TCharacter* pChar, f32* pOut) {
    if (pChar != NULL) {
        LLMath_CopyVec(pChar->pSkeleton->pBones[0].vLocalPos, pOut);
    }
}
