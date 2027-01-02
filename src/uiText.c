// uiText.c: the menu UI's text element, a string on a screen. It is drawn in a font, in a color of its own
// or one of the UI file's color table, where the UI's transform puts it, with an optional shadow and
// word-wrap box.

#include "unsorted/cull.h"
#include "game/frontend.h"
#include "frontend/uisvec.h"

// What UIText_Draw adds to a text's colors, then multiplies them by, as the controls around it set.
UISColorVectorT* gpUITextColorAdd;
UISColorVectorT* gpUITextColorMul;

static void UIText_SetFontShadowColor(f32* pColor);
static void UIText_SetFontShadowOffset(f32 fX, f32 fY);
static void UIText_SetFontAlignPoint(f32 fX, f32 fY);
static void UIText_SetFontAngle(f32 fAngle);

static f32 UIText_OrderConstants(f32 fValue) {  // fake match: never called, orders the float constants
    return fValue + 1.0f;
}

// Draws a text. Its place goes through the UI's transform, which also scales it, turns it and sets how
// far apart its characters are. It is word-wrapped from there in the element's box; a side the element
// does not give is as long as the screen's. Centered text is centered across its box, or about its place
// if the box has no width of its own. The shadow's and the text's alpha are both held between 0 and 0.5;
// when the text's is 0 neither is drawn.
static void UIText_Draw(UIText* pText) {
    UITransform transform;
    f32 mTransform[4][4];
    f32 vColor[4];
    Vec4 vPos;
    Vec4 vScreenPos;
    Vec4 vBoxEnd;
    Vec4 vScreenBoxEnd;
    char* szText;
    FO_FTextMode uFlags;
    f32 fInvScreenHeight;
    f32 fX;
    f32 fY;
    f32 fWidth;
    f32 fHeight;
    f32 fRed;
    f32 fGreen;
    f32 fAlpha;
    f32 fBlue;
    UIFileTable* pColorTable;
    s16 nColor;
    u8* pTableColor;

    uFlags = 0;
    szText = ((MsgString*)((u8*)pText + pText->nTextOffset))->pStr;
    transform = *UITransform_GetCurrent();
    gpUITextColorMul = UISGetColorMultipler();
    gpUITextColorAdd = UISGetColorAdditive();
    transform.m[3][0] = SCREEN_WIDTH * (transform.m[3][0] / SCREEN_WIDTH);
    transform.m[3][1] = SCREEN_HEIGHT * (transform.m[3][1] / SCREEN_HEIGHT);
    LLMath_CopyVec(transform.m[0], mTransform[0]);
    LLMath_CopyVec(transform.m[1], mTransform[1]);
    LLMath_CopyVec(transform.m[2], mTransform[2]);
    LLMath_CopyVec(transform.m[3], mTransform[3]);
    vPos.x = SCREEN_WIDTH * (pText->vPosition[0] / SCREEN_WIDTH);
    vPos.y = SCREEN_HEIGHT * (pText->vPosition[1] / SCREEN_HEIGHT);
    vPos.z = 1.0f;
    vPos.w = 1.0f;
    FO_vSetCurrentScaleFactor(transform.fScaleX, transform.fScaleY);
    FO_vSetCurrentSpacingScaleFactor(mTransform[2][2]);
    UIText_SetFontAngle(-transform.fAngle);
    UIText_SetFontAlignPoint(transform.fPivotX / SCREEN_WIDTH, transform.fPivotY / SCREEN_HEIGHT);
    if (transform.fAngle > 0.0f) {
        uFlags |= FO_TEXT_ALIGN_POINT_X;
        uFlags |= FO_TEXT_ALIGN_POINT_Y;
    }
    LLMath_mat44fltMultiply(mTransform, &vPos, &vScreenPos);
    LLMath_mat44fltMultiply(mTransform, &vPos, &vScreenPos);
    FO_SetCurrentFont(pText->nFont);
    fWidth = 1.0f;
    fHeight = fWidth;
    fInvScreenHeight = 1.0f / SCREEN_HEIGHT;
    fX = vScreenPos.x / SCREEN_WIDTH;
    vBoxEnd.x = 0.0f;
    vBoxEnd.y = 0.0f;
    vBoxEnd.z = 0.0f;
    vBoxEnd.w = fWidth;
    fY = vScreenPos.y * fInvScreenHeight;
    if (pText->uFlags & UITEXT_BOX_WIDTH) {
        vBoxEnd.x = SCREEN_WIDTH * (pText->vPosition[0] / SCREEN_WIDTH) +
                    SCREEN_WIDTH * (pText->fBoxWidth / SCREEN_WIDTH);
    }
    if (pText->uFlags & UITEXT_BOX_HEIGHT) {
        vBoxEnd.y = SCREEN_HEIGHT * (pText->vPosition[1] / SCREEN_HEIGHT) +
                    SCREEN_HEIGHT * (pText->fBoxHeight / SCREEN_HEIGHT);
    }
    if ((pText->uFlags & UITEXT_BOX_HEIGHT) || (pText->uFlags & UITEXT_BOX_HEIGHT)) {
        LLMath_mat44fltMultiply(mTransform, &vBoxEnd, &vScreenBoxEnd);
    }
    if (pText->uFlags & UITEXT_BOX_WIDTH) {
        vScreenBoxEnd.x /= SCREEN_WIDTH;
    }
    if (pText->uFlags & UITEXT_BOX_HEIGHT) {
        vScreenBoxEnd.y *= 1.0f / SCREEN_HEIGHT;
    }
    if (pText->uFlags & UITEXT_BOX_WIDTH) {
        fWidth = vScreenBoxEnd.x - fX;
    }
    if (pText->uFlags & UITEXT_BOX_HEIGHT) {
        fHeight = vScreenBoxEnd.y - fY;
    }
    if ((pText->uFlags & UITEXT_CENTERED) && (pText->uFlags & UITEXT_BOX_WIDTH)) {
        fX += (vScreenBoxEnd.x - fX) / 2.0f;
    }
    if (pText->uFlags & UITEXT_SHADOW) {
        vColor[0] = (u8)(gpUITextColorMul->r * (pText->vShadowColor[0] + gpUITextColorAdd->r)) / 255.0f;
        vColor[1] = (u8)(gpUITextColorMul->g * (pText->vShadowColor[1] + gpUITextColorAdd->g)) / 255.0f;
        vColor[2] = (u8)(gpUITextColorMul->b * (pText->vShadowColor[2] + gpUITextColorAdd->b)) / 255.0f;
        vColor[3] = transform.fAlphaAdd +
                    (u8)(gpUITextColorMul->a * (pText->vShadowColor[3] + gpUITextColorAdd->a)) / 255.0f;
        if (vColor[3] < 0.0f) {
            vColor[3] = 0.0f;
        }
        if (vColor[3] > 0.5f) {
            vColor[3] = 0.5f;
        }
        UIText_SetFontShadowOffset(pText->fShadowX / SCREEN_WIDTH, pText->fShadowY / SCREEN_WIDTH);
        uFlags |= FO_TEXT_SHADOW;
        UIText_SetFontShadowColor(vColor);
    }
    nColor = pText->nColor;
    pColorTable = gpFrontEnd->pColorTable;
    if (pColorTable != NULL && nColor < (s16)pColorTable->nCount && nColor != -1) {
        // alpha, blue, green, red
        pTableColor = pColorTable->apEntries[nColor]->pColorOrPict;
        fAlpha = pTableColor[0];
        fBlue = pTableColor[1];
        fGreen = pTableColor[2];
        fRed = pTableColor[3];
    } else {
        fRed = pText->vColor[0];
        fGreen = pText->vColor[1];
        fBlue = pText->vColor[2];
        fAlpha = pText->vColor[3];
    }
    vColor[0] = (u8)(gpUITextColorMul->r * (fRed + gpUITextColorAdd->r)) / 255.0f;
    vColor[1] = (u8)(gpUITextColorMul->g * (fGreen + gpUITextColorAdd->g)) / 255.0f;
    vColor[2] = (u8)(gpUITextColorMul->b * (fBlue + gpUITextColorAdd->b)) / 255.0f;
    vColor[3] = (u8)(gpUITextColorMul->a * (fAlpha + gpUITextColorAdd->a)) / 512.0f + transform.fAlphaAdd;
    if (vColor[3] < 0.0f) {
        vColor[3] = 0.0f;
    }
    if (vColor[3] > 0.5f) {
        vColor[3] = 0.5f;
    }
    RenderState_SetViewport(RC_spGetCurrentRenderCtx());
    FO_vSetCurrentColorRGB(vColor);
    FO_SetWordWrapBox(fX, fY, fWidth, fHeight);
    if (pText->uFlags & UITEXT_CENTERED) {
        uFlags |= FO_TEXT_CENTER_X;
    } else if (pText->uFlags & UITEXT_RIGHT_ALIGNED) {
        uFlags |= FO_TEXT_RIGHT;
    }
    FO_vSetCurrentTextMode(uFlags);
    if (0.0f != vColor[3]) {
        FO_vAddStringToDisplayList(0.0f, 0.0f, szText);
        RenderState_SetScissor(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
        RenderState_Flush();
    }
}

// A screen with the text on it loads.
static void UIText_OnScreenLoad_Empty(UIText* pText) {
}

// Handles a text's messages: the UI Studio library's own, and those a screen's script sends to set up the
// text or read it back (UITextMessage). pArgs holds the values that come with the message, pResult takes
// the answer.
void UIText_ProcessMessage(void* pObjData, s32 ProcessID, u32 nParam, void* pParam, void* pReturn) {
    UIText* pText = pObjData;
    MsgArg* pArgs = pParam;
    MsgArg* pResult = pReturn;
    u32 uValue;

    switch (ProcessID) {
    case UISPLUGIN_INITIALIZE:
        UIText_OnScreenLoad_Empty(pText);
        return;
    case UISPLUGIN_DRAW:
        UIText_Draw(pText);
        return;
    case UITEXT_SET_COLOR:
        pText->vColor[0] = pArgs[0].i;
        pText->vColor[1] = pArgs[1].i;
        pText->vColor[2] = pArgs[2].i;
        pText->vColor[3] = pArgs[3].i;
        return;
    case UITEXT_SET_SHADOW_COLOR:
        pText->vShadowColor[0] = pArgs[0].i;
        pText->vShadowColor[1] = pArgs[1].i;
        pText->vShadowColor[2] = pArgs[2].i;
        pText->vShadowColor[3] = pArgs[3].i;
        return;
    case UITEXT_SET_STRING:
        pText->nTextOffset = (u8*)pArgs[0].p - (u8*)pText;
        return;
    case UITEXT_GET_STRING:
        pResult->p = (u8*)pText + pText->nTextOffset;
        return;
    case UITEXT_SET_ALIGNMENT:
        pText->uFlags &= ~UITEXT_ALIGNMENT_MASK;
        if (pArgs[0].i == UITEXT_ALIGN_CENTER) {
            pText->uFlags |= UITEXT_CENTERED;
        } else if (pArgs[0].i == UITEXT_ALIGN_RIGHT) {
            pText->uFlags |= UITEXT_RIGHT_ALIGNED;
        }
        return;
    case UITEXT_SET_POSITION:
        pText->vPosition[0] = pArgs[0].f;
        pText->vPosition[1] = pArgs[1].f;
        pText->vPosition[2] = pArgs[2].f;
        return;
    case UITEXT_SET_TABLE_COLOR:
        uValue = pArgs[0].i;
        pText->nColor = uValue;
        pText->nUnreadColorHigh = uValue >> 16;
        return;
    case UITEXT_SET_MENU_VALUE:
        pText->nMenuValue = pArgs[0].i;
        return;
    case UITEXT_GET_MENU_VALUE:
        pResult->i = pText->nMenuValue;
        return;
    case UITEXT_SET_BOX_WIDTH:
        pText->fBoxWidth = pArgs[0].i;
        return;
    case UITEXT_SET_BOX_HEIGHT:
        pText->fBoxHeight = pArgs[0].i;
        return;
    case UITEXT_GET_BOX_WIDTH:
        pResult->i = pText->fBoxWidth;
        return;
    case UITEXT_GET_BOX_HEIGHT:
        pResult->i = pText->fBoxHeight;
        return;
    case UISPLUGIN_SHUTDOWN:
        break;
    }
}

// Strings are drawn at once from now on: the UI module starts.
void UIText_SetFontDrawAtOnce(void) {
    FO_vSetCurrentAddMode(FO_ADD_AT_ONCE);
}

// Strings are queued again, to be drawn together (FO_vAddAllToDisplayList): the UI module closes.
void UIText_SetFontDrawQueued(void) {
    FO_vSetCurrentAddMode(FO_ADD_QUEUED);
}

// The color of the next strings' shadows (red, green, blue, alpha).
static void UIText_SetFontShadowColor(f32* pColor) {
    FO_spGetCurrentPacket()->nShadowColor = FO_COLOR_CUSTOM;
    FO_PackColor(pColor, (u8*)&FO_spGetCurrentPacket()->shadowColor);
}

// How far the next strings' shadows are moved from them, right and down.
static void UIText_SetFontShadowOffset(f32 fX, f32 fY) {
    FO_SFontPacket* pPacket;
    pPacket = FO_spGetCurrentPacket();
    pPacket->fShadowOffsetX = fX;
    pPacket->fShadowOffsetY = fY;
}

// The point of the next strings that is put at their place under FO_TEXT_ALIGN_POINT_X and _Y, as
// fractions of a string's width and height.
static void UIText_SetFontAlignPoint(f32 fX, f32 fY) {
    FO_SFontPacket* pPacket;
    pPacket = FO_spGetCurrentPacket();
    pPacket->fAlignPointX = fX;
    pPacket->fAlignPointY = fY;
}

// How far the next strings are turned, in radians, counterclockwise.
static void UIText_SetFontAngle(f32 fAngle) {
    FO_SFontPacket* pPacket;
    pPacket = FO_spGetCurrentPacket();
    pPacket->fAngle = fAngle;
}
