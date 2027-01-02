// uiArc.c: the menu UI's arc element: a ring, a pie or a piece of one, drawn as a fan of four-cornered
// segments. It can show a texture or a picture of the UI file, and its color can shade from one end of
// the arc to the other.

#include "game_types.h"
#include "llpict.h"
#include "frontend/fe.h"
#include "game/frontend.h"
#include "frontend/uisvec.h"
#include "unsorted/cull.h"
#include "camera.h"

// What the controls around an arc add to colors and multiply them by. UIArc_Draw sets these and nothing
// reads them.
UISColorVectorT* gpUIArcUnreadColorAdd;
UISColorVectorT* gpUIArcUnreadColorMul;

static f32 UIArc_OrderConstants(u32 nValue) {   // fake match: never called, orders the float constants
    return nValue;
}

// The arc's color (red, green, blue, alpha, 0 to 255) at the edge that nSegment segments come before.
static inline void UIArc_GetEdgeColor(UIArc* pArc, GXColor* pStartColor, GXColor* pEndColor, int nSegment,
                                      f32* pColor) {
    pColor[3] = pColor[2] = pColor[1] = pColor[0] = 0.0f;
    if (pArc->uFlags & UIARC_SHADED) {
        pColor[3] = pStartColor->a * ((f32)(pArc->nSegments - nSegment) / pArc->nSegments);
        pColor[3] += pEndColor->a * ((f32)nSegment / pArc->nSegments);
        if (!(pArc->uFlags & UIARC_WHITE) || (pArc->uFlags & UIARC_KEEP_COLORS)) {
            pColor[0] = pStartColor->r * ((f32)(pArc->nSegments - nSegment) / pArc->nSegments);
            pColor[0] += pEndColor->r * ((f32)nSegment / pArc->nSegments);
            pColor[1] = pStartColor->g * ((f32)(pArc->nSegments - nSegment) / pArc->nSegments);
            pColor[1] += pEndColor->g * ((f32)nSegment / pArc->nSegments);
            pColor[2] = pStartColor->b * ((f32)(pArc->nSegments - nSegment) / pArc->nSegments);
            pColor[2] += pEndColor->b * ((f32)nSegment / pArc->nSegments);
        } else {
            pColor[2] = pColor[1] = pColor[0] = 255.0f;
        }
    } else {
        pColor[3] = pStartColor->a;
        if (!(pArc->uFlags & UIARC_WHITE) || (pArc->uFlags & UIARC_KEEP_COLORS)) {
            pColor[0] = pStartColor->r;
            pColor[1] = pStartColor->g;
            pColor[2] = pStartColor->b;
        } else {
            pColor[2] = pColor[1] = pColor[0] = 255.0f;
        }
    }
}

// Draws an arc, a segment at a time from its start angle to its end angle. Every segment shows the whole
// texture or picture. The corners go through the UI's transform and are put in perspective, and the colors
// take the color scale and the added color of the control the arc is in. Drawing stops at the first
// segment that is wholly transparent. That is all the colors do for a picture, which is otherwise drawn
// opaque and in its own colors.
static void UIArc_Draw(UIArc* pArc, s32 nUnused0, s32 nUnused1) {
    FEVertex aVerts[4];     // near inner, near outer, far outer, far inner
    Vec4 aPositions[4];
    Vec4 aScreenPositions[4];
    f32 aTexCoords[4][4];
    f32 aColors[4][4];
    f32 vColorScale[4];
    f32 vColorAdd[4];
    f32 vPictScale[4];      // u and v, then two that are not used
    GXColor startColor;
    GXColor endColor;
    f32 fStep;
    f32 fStartAngle;
    f32 fEndAngle;
    f32 fInnerX;
    f32 fOuterX;
    f32 fNearCos;
    f32 fOffsetU;
    f32 fInnerY;
    f32 fOuterY;
    f32 fViewDistance;
    f32 fPerspective;
    f32 fAngle;
    f32 fDepth;
    f32 fOffsetV;
    f32 vColor[4];
    f32 aSinCos[2];         // of the edge being drawn
    f64 aCornersU[4];
    f64 aCornersV[4];
    UIFileEntry* pEntry;
    LLPict* pPict;
    char* szName;
    UITransform* pTransform;
    UITransform* pScaleTransform;
    UITransform* pAddTransform;
    TX_STextureGroup* pBank;
    int nBank;
    u32 nCorner0U;
    int nCorner1U;
    int i;
    int j;

    fViewDistance = UITransform_GetViewParams()->fDistance;
    fDepth = UI_GetDrawDepth();
    pTransform = UITransform_GetCurrent();
    pScaleTransform = UITransform_GetCurrent();
    pAddTransform = UITransform_GetCurrent();
    gpUIArcUnreadColorMul = UISGetColorMultipler();
    gpUIArcUnreadColorAdd = UISGetColorAdditive();
    if (pArc->nTable != -1) {
        pEntry = gpFrontEnd->pFile->pTables->apTables[pArc->nTable]->apEntries[pArc->nEntry];
        szName = pEntry->szName;
        if (pEntry->uFlags & UIFILEENTRY_TEXTURE) {
            if (gSession.nGameType == GAMESTATE_FE_RUN) {
                pBank = gFEtmBanks[pArc->nEntry + pArc->nBankOffset];
                RenderState_SetBankTexture(pBank, UI_GetTexBankFirstTexture(pBank));
            } else {
                nBank = UI_GetTextureBankIndex(szName);
                RenderState_SetBankTexture(gpFrontEnd->pTextureBanks->apTextureBanks[nBank],
                                           pEntry->pResource);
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
    fInnerX = fInnerY = 0.0f;

    // the corner of the texture each corner of a segment shows, turned by nQuarterTurns
    nCorner0U = (pArc->nQuarterTurns >> 1) & 1;
    nCorner1U = (pArc->nQuarterTurns & 1) ^ nCorner0U;
    fOffsetU = pArc->vTexOffset[0];
    fOffsetV = pArc->vTexOffset[1];
    aCornersU[0] = nCorner0U + fOffsetU;
    aCornersV[0] = fOffsetV + !nCorner1U;
    aCornersU[1] = fOffsetU + nCorner1U;
    aCornersV[1] = nCorner0U + fOffsetV;
    aCornersU[3] = fOffsetU + !nCorner1U;
    aCornersV[3] = !nCorner0U + fOffsetV;
    aCornersU[2] = !nCorner0U + fOffsetU;
    aCornersV[2] = fOffsetV + nCorner1U;

    // fake match: uFlags through a 64-bit round trip that changes nothing
    fStartAngle = PI * (((s32)(s64)(s32)pArc->uFlags & UIARC_FULL_CIRCLE) ? 0.0f : pArc->fStartAngle)
                  / 180.0f;
    fEndAngle = PI * (((s32)(s64)(s32)pArc->uFlags & UIARC_FULL_CIRCLE) ? 360.0f : pArc->fEndAngle)
                / 180.0f;
    startColor = pArc->startColor;
    endColor = pArc->endColor;
    if (fStartAngle > fEndAngle) {
        fStartAngle -= 2.0f * PI;
    }
    fOuterX = pArc->vOuterRadii[0];
    fOuterY = pArc->vOuterRadii[1];
    if (pArc->uFlags & UIARC_RING) {
        fInnerX = pArc->vInnerRadii[0] * fOuterX;
        fInnerY = pArc->vInnerRadii[1] * fOuterY;
    }
    fStep = (fEndAngle - fStartAngle) / pArc->nSegments;
    for (i = 0; i < pArc->nSegments;) {
        // the near edge: the start of the arc, or the last segment's far edge
        if (i == 0) {
            UIArc_GetEdgeColor(pArc, &startColor, &endColor, i, vColor);
        }
        if (i == 0) {
            aSinCos[1] = 0.0f;      // fake match: a dead store
            aSinCos[0] = sinf(fStartAngle);
            fNearCos = cosf(fStartAngle);
        } else {
            fNearCos = aSinCos[1];
        }
        i++;
        aVerts[0].fU = aCornersU[0];
        aVerts[0].fV = aCornersV[0];
        aVerts[0].fX = fInnerX * fNearCos;
        aVerts[0].fY = fInnerY * aSinCos[0];
        aVerts[0].fZ = 0.0f;
        aVerts[0].vColor[0] = vColor[0];
        aVerts[0].vColor[1] = vColor[1];
        aVerts[0].vColor[2] = vColor[2];
        aVerts[0].vColor[3] = vColor[3];
        aVerts[1].fU = aCornersU[1];
        aVerts[1].fV = aCornersV[1];
        aVerts[1].fX = fOuterX * fNearCos;
        aVerts[1].fY = fOuterY * aSinCos[0];
        aVerts[1].fZ = 0.0f;
        aVerts[1].vColor[0] = vColor[0];
        aVerts[1].vColor[1] = vColor[1];
        aVerts[1].vColor[2] = vColor[2];
        aVerts[1].vColor[3] = vColor[3];

        // the far edge
        UIArc_GetEdgeColor(pArc, &startColor, &endColor, i, vColor);
        if (i == pArc->nSegments) {
            fAngle = fEndAngle;
        } else {
            fAngle = fStep * i + fStartAngle;
        }
        aSinCos[0] = sinf(fAngle);
        aSinCos[1] = cosf(fAngle);
        aVerts[2].fU = aCornersU[2];
        aVerts[2].fV = aCornersV[2];
        aVerts[2].fX = fOuterX * aSinCos[1];
        aVerts[2].fY = fOuterY * aSinCos[0];
        aVerts[2].fZ = 0.0f;
        aVerts[2].vColor[0] = vColor[0];
        aVerts[2].vColor[1] = vColor[1];
        aVerts[2].vColor[2] = vColor[2];
        aVerts[2].vColor[3] = vColor[3];
        aVerts[3].fU = aCornersU[3];
        aVerts[3].fV = aCornersV[3];
        aVerts[3].fX = fInnerX * aSinCos[1];
        aVerts[3].fY = fInnerY * aSinCos[0];
        aVerts[3].fZ = 0.0f;
        aVerts[3].vColor[0] = vColor[0];
        aVerts[3].vColor[1] = vColor[1];
        aVerts[3].vColor[2] = vColor[2];
        aVerts[3].vColor[3] = vColor[3];

        UIPoly_UnpackVertex(&aVerts[0], &aPositions[0].x, aTexCoords[0], aColors[0], vColorScale, vColorAdd);
        UIPoly_UnpackVertex(&aVerts[1], &aPositions[1].x, aTexCoords[1], aColors[1], vColorScale, vColorAdd);
        UIPoly_UnpackVertex(&aVerts[2], &aPositions[2].x, aTexCoords[2], aColors[2], vColorScale, vColorAdd);
        UIPoly_UnpackVertex(&aVerts[3], &aPositions[3].x, aTexCoords[3], aColors[3], vColorScale, vColorAdd);
        if (pArc->nTable != -1 && (pEntry->uFlags & UIFILEENTRY_PICTURE)) {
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
        for (j = 0; j < 4; j++) {
            LLMath_mat44fltMultiply(pTransform->m, &aPositions[j], &aScreenPositions[j]);
            fPerspective = fViewDistance / (fViewDistance + aScreenPositions[j].z);
            aScreenPositions[j].x *= fPerspective;
            aScreenPositions[j].y *= fPerspective;
            aScreenPositions[j].z = fDepth;
        }
        DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
        RenderState_Flush();
        if (aColors[0][3] != 0.0f || aColors[1][3] != 0.0f || aColors[2][3] != 0.0f
            || aColors[3][3] != 0.0f) {
            if (pArc->nTable == -1) {
                PR_vAddPrimsToDisplayList(GX_TRIANGLEFAN, &aScreenPositions[0].x, aColors[0], NULL, 4);
            } else {
                PR_vAddPrimsToDisplayList(GX_TRIANGLEFAN, &aScreenPositions[0].x, aColors[0], aTexCoords[0],
                                          4);
            }
        } else {
            break;
        }
    }
}

// Handles an arc's messages: the UI Studio library's own, where its picture is decoded as the screen loads
// and marked to be freed as it unloads, and those a screen's script sends to set up the arc
// (UIArcMessage). pArgs holds the values that come with the message.
void UIArc_ProcessMessage(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn) {
    UIArc* pArc = pObjData;
    MsgArg* pArgs = pParam;

    switch (ProcessID) {
    case UISPLUGIN_INITIALIZE:
        UI_LoadEntryPicture(pArc->nTable, pArc->nEntry, pArc->nBankOffset, 0, 0);
        return;
    case UISPLUGIN_DRAW:
        UIArc_Draw(pArc, 0, 0);
        return;
    case UISPLUGIN_SHUTDOWN:
        UI_ReleaseEntryPicture(pArc->nTable, pArc->nEntry, pArc->nBankOffset, 0, 0);
        return;
    case UIARC_SET_INNER_RADII:
        pArc->vInnerRadii[0] = pArgs[0].f;
        pArc->vInnerRadii[1] = pArgs[1].f;
        return;
    case UIARC_SET_OUTER_RADII:
        pArc->vOuterRadii[0] = pArgs[0].f;
        pArc->vOuterRadii[1] = pArgs[1].f;
        return;
    case UIARC_SET_START_ANGLE:
        pArc->fStartAngle = pArgs[0].f;
        return;
    case UIARC_SET_END_ANGLE:
        pArc->fEndAngle = pArgs[0].f;
        return;
    case UIARC_SET_TEXTURE_OFFSET:
        pArc->vTexOffset[0] = pArgs[0].f;
        pArc->vTexOffset[1] = pArgs[1].f;
        return;
    case UIARC_SET_START_COLOR:
        pArc->startColor.r = pArgs[0].i;
        pArc->startColor.g = pArgs[1].i;
        pArc->startColor.b = pArgs[2].i;
        pArc->startColor.a = pArgs[3].i;
        return;
    case UIARC_SET_END_COLOR:
        pArc->endColor.r = pArgs[0].i;
        pArc->endColor.g = pArgs[1].i;
        pArc->endColor.b = pArgs[2].i;
        pArc->endColor.a = pArgs[3].i;
        return;
    case UIARC_SET_NUM_SEGMENTS:
        pArc->nSegments = pArgs[0].i;
        return;
    case UIARC_SET_TEXTURE_TURN:
        pArc->nQuarterTurns = (pArgs[0].i / 90) % 4;
        return;
    case UIARC_IGNORED_12:
    case UIARC_IGNORED_13:
    case UIARC_IGNORED_14:
        return;
    }
}
