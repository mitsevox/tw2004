// uiTransform.c: the menu UI's transform stack. While the UI Studio library draws a screen it pushes each
// control's move, turn, scale and color change here, so a control inside another follows it; the
// elements (polygons, text, arcs) read the current level to draw themselves.

#include "golfer.h"
#include "game/frontend.h"

UITransform       gUICurTransform;      // a copy of the current level, made by each push and pop
UIViewParams      gUIViewParams;
UITransformStack* gpUITransformStack;

static void UITransform_Translate(UITransform* pLevel, f32 fX, f32 fY, f32 fZ);
static void UITransform_Scale(UITransform* pLevel, f32 fX, f32 fY, f32 fZ);
static void UITransform_RotateX(UITransform* pLevel, f32 fAngle);
static void UITransform_RotateY(UITransform* pLevel, f32 fAngle);
static void UITransform_RotateZ(UITransform* pLevel, f32 fAngle);
static void UITransform_Apply(UISTransformT* pTransform);

static void UITransform_OrderConstants(f32* pOut) {  // fake match: never called, orders the float constants
    pOut[0] = 1.0f;
    pOut[1] = 0.0f;
}

// Puts a move by (fX, fY, fZ) in front of what pLevel's matrix does: points are moved first, then go
// through the matrix as it was.
static void UITransform_Translate(UITransform* pLevel, f32 fX, f32 fY, f32 fZ) {
    f32 mMove[4][4];
    f32 mOut[4][4];
    LLMath_IdentifyMat(mMove);
    mMove[3][0] = fX;
    mMove[3][1] = fY;
    mMove[3][2] = fZ;
    LLMath_mat44fltMultiplyList(pLevel->m, mMove, mOut, 4);
    LLMath_CopyMat44(mOut, pLevel->m);
}

// Puts a scale by (fX, fY, fZ) in front of what pLevel's matrix does. Its translation stays as it is.
static void UITransform_Scale(UITransform* pLevel, f32 fX, f32 fY, f32 fZ) {
    f32 mScale[4][4];
    f32 mOut[4][4];
    LLMath_IdentifyMat(mScale);
    mScale[0][0] = fX;
    mScale[1][1] = fY;
    mScale[2][2] = fZ;
    LLMath_mat44fltMultiplyList33(pLevel->m, mScale, mOut, 3);
    LLMath_CopyMat34(mOut, pLevel->m);
}

// Puts a turn of fAngle radians about the x axis (y toward z) in front of what pLevel's matrix does.
static void UITransform_RotateX(UITransform* pLevel, f32 fAngle) {
    f32 mRotation[4][4];
    f32 mOut[4][4];
    f32 fSin;
    f32 fCos;
    LLMath_IdentifyMat(mRotation);
    fSin = sinf(fAngle);
    fCos = cosf(fAngle);
    mRotation[1][1] = fCos;
    mRotation[1][2] = fSin;
    mRotation[2][1] = -fSin;
    mRotation[2][2] = fCos;
    LLMath_mat44fltMultiplyList33(pLevel->m, mRotation, mOut, 3);
    LLMath_CopyMat34(mOut, pLevel->m);
}

// Puts a turn of fAngle radians about the y axis (z toward x) in front of what pLevel's matrix does.
static void UITransform_RotateY(UITransform* pLevel, f32 fAngle) {
    f32 mRotation[4][4];
    f32 mOut[4][4];
    f32 fSin;
    f32 fCos;
    LLMath_IdentifyMat(mRotation);
    fSin = sinf(fAngle);
    fCos = cosf(fAngle);
    mRotation[0][0] = fCos;
    mRotation[0][2] = -fSin;
    mRotation[2][0] = fSin;
    mRotation[2][2] = fCos;
    LLMath_mat44fltMultiplyList33(pLevel->m, mRotation, mOut, 3);
    LLMath_CopyMat34(mOut, pLevel->m);
}

// Puts a turn of fAngle radians about the z axis (x toward y) in front of what pLevel's matrix does.
static void UITransform_RotateZ(UITransform* pLevel, f32 fAngle) {
    f32 mRotation[4][4];
    f32 mOut[4][4];
    f32 fSin;
    f32 fCos;
    LLMath_IdentifyMat(mRotation);
    fSin = sinf(fAngle);
    fCos = cosf(fAngle);
    mRotation[0][0] = fCos;
    mRotation[0][1] = fSin;
    mRotation[1][0] = -fSin;
    mRotation[1][1] = fCos;
    LLMath_mat44fltMultiplyList33(pLevel->m, mRotation, mOut, 3);
    LLMath_CopyMat34(mOut, pLevel->m);
}

// Applies a control's transform to the current level. The control's points are scaled and turned about
// its pivot (about z, then y, then x; the angles are in degrees), then moved, and then go through
// the transform of the controls it is in. The color multiplier replaces the level's; the color and alpha
// added are divided by 511, and only the alpha adds to what the outer controls gave.
static void UITransform_Apply(UISTransformT* pTransform) {
    UITransform_Translate(&gpUITransformStack->aLevels[gpUITransformStack->nTop], pTransform->Offset.x,
                          pTransform->Offset.y, pTransform->Offset.z);
    UITransform_Translate(&gpUITransformStack->aLevels[gpUITransformStack->nTop], pTransform->Pivot.x,
                          pTransform->Pivot.y, pTransform->Pivot.z);
    gpUITransformStack->aLevels[gpUITransformStack->nTop].fUnreadMoveX += pTransform->Offset.x;
    gpUITransformStack->aLevels[gpUITransformStack->nTop].fUnreadMoveY += pTransform->Offset.y;
    gpUITransformStack->aLevels[gpUITransformStack->nTop].fPivotX += pTransform->Pivot.x;
    gpUITransformStack->aLevels[gpUITransformStack->nTop].fPivotY += pTransform->Pivot.y;
    UITransform_RotateX(&gpUITransformStack->aLevels[gpUITransformStack->nTop],
                        PI * pTransform->Rotation.x / 180.0f);
    UITransform_RotateY(&gpUITransformStack->aLevels[gpUITransformStack->nTop],
                        PI * pTransform->Rotation.y / 180.0f);
    gpUITransformStack->aLevels[gpUITransformStack->nTop].fAngle += PI * pTransform->Rotation.z / 180.0f;
    UITransform_RotateZ(&gpUITransformStack->aLevels[gpUITransformStack->nTop],
                        PI * pTransform->Rotation.z / 180.0f);
    gpUITransformStack->aLevels[gpUITransformStack->nTop].fScaleX *= pTransform->Scale.x;
    gpUITransformStack->aLevels[gpUITransformStack->nTop].fScaleY *= pTransform->Scale.y;
    UITransform_Scale(&gpUITransformStack->aLevels[gpUITransformStack->nTop], pTransform->Scale.x,
                      pTransform->Scale.y, pTransform->Scale.z);
    UITransform_Translate(&gpUITransformStack->aLevels[gpUITransformStack->nTop], -pTransform->Pivot.x,
                          -pTransform->Pivot.y, -pTransform->Pivot.z);
    gpUITransformStack->aLevels[gpUITransformStack->nTop].colorScale = pTransform->MultiplerFactor;
    gpUITransformStack->aLevels[gpUITransformStack->nTop].vColorAdd[0] =
        pTransform->AdditiveFactor.r / 511.0f;
    gpUITransformStack->aLevels[gpUITransformStack->nTop].vColorAdd[1] =
        pTransform->AdditiveFactor.g / 511.0f;
    gpUITransformStack->aLevels[gpUITransformStack->nTop].vColorAdd[2] =
        pTransform->AdditiveFactor.b / 511.0f;
    gpUITransformStack->aLevels[gpUITransformStack->nTop].fAlphaAdd += pTransform->AdditiveFactor.a / 511.0f;
}

// The view the UI's elements are put in perspective with.
UIViewParams* UITransform_GetViewParams(void) {
    return &gUIViewParams;
}

// The transform to draw with now.
UITransform* UITransform_GetCurrent(void) {
    return &gUICurTransform;
}

// What the UI Studio library calls for a control. As the control's screen loads, the current level's
// running totals go back to none and the view is set up: 50 degrees wide, at the distance where it
// spans the screen's 512 units. Around drawing what is in the control, its transform is pushed and popped.
// As the screen unloads, the control's pGlobalInfo is cleared.
void UITransform_ProcessActionCallback(UISTransformAction action, UISTransformT* pTransform) {
    switch (action) {
    case UISTransformInit:
        gpUITransformStack->aLevels[gpUITransformStack->nTop].fAngle = 0.0f;
        gpUITransformStack->aLevels[gpUITransformStack->nTop].fAlphaAdd = 0.0f;
        gpUITransformStack->aLevels[gpUITransformStack->nTop].fPivotX = 0.0f;
        gpUITransformStack->aLevels[gpUITransformStack->nTop].fPivotY = 0.0f;
        gpUITransformStack->aLevels[gpUITransformStack->nTop].fUnreadMoveX = 0.0f;
        gpUITransformStack->aLevels[gpUITransformStack->nTop].fUnreadMoveY = 0.0f;
        gpUITransformStack->aLevels[gpUITransformStack->nTop].fScaleX = 1.0f;
        gpUITransformStack->aLevels[gpUITransformStack->nTop].fScaleY = 1.0f;
        gUIViewParams.fFieldOfView = DEG(50.0f);
        gUIViewParams.fTanHalfFieldOfView = Math_Tan(0.5f * gUIViewParams.fFieldOfView);
        gUIViewParams.fDistance = 256.0f * (1.0f / gUIViewParams.fTanHalfFieldOfView);
        break;
    case UISTransformPush:
        gpUITransformStack->aLevels[gpUITransformStack->nTop + 1]
                = gpUITransformStack->aLevels[gpUITransformStack->nTop];
        gpUITransformStack->nTop++;
        UITransform_Apply(pTransform);
        gUICurTransform = gpUITransformStack->aLevels[gpUITransformStack->nTop];
        break;
    case UISTransformPop:
        gpUITransformStack->nTop--;
        gUICurTransform = gpUITransformStack->aLevels[gpUITransformStack->nTop];
        break;
    case UISTransformShutdown:
        pTransform->pGlobalInfo = NULL;
        break;
    }
}

// Makes the stack as the UI opens. Only the matrix of its bottom level, the identity, is set here.
void UITransform_Init(void) {
    gpUITransformStack = Circular_MemAllocFunc(sizeof(UITransformStack), MEMTYPE_LOW, 16,
                                               "uiTransform.c", 203);
    gpUITransformStack->nTop = 0;
    LLMath_IdentifyMat(gpUITransformStack->aLevels[gpUITransformStack->nTop].m);
}

void UITransform_Shutdown(void) {
    Circular_MemFreeFunc(gpUITransformStack);
    gpUITransformStack = NULL;
}
