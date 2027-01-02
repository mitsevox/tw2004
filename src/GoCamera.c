// GoCamera.c: a render context's lens (CA_SCamera): its projection (perspective or flat), clip
// distances and field of view, and the matrices between the world and its view, aimed from a position
// and a target, for the green camera with what it sees scaled.

#include "camera.h"

static void CA_vSetCameraViewToWorldMatrix(CA_SCamera* spCamera_p, f32 (*xViewToWorldMatrix_p)[4]);
static void CA_vSetCameraNearFarZ(CA_SCamera* spCamera_p, f32 fNearZ_p, f32 fFarZ_p);
static void CA_vSetCameraNearZ(CA_SCamera* spCamera_p, f32 fNearZ_p);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Invert3(const f32* src, f32* dest);

void CA_vInitOnce(void) {
}

void CA_vCloseOnce(void) {
}

// Works out the lens's fFovScale from its field of view: tan(fov / 2) over tan(30 degrees), so 1 at the
// default 60 degrees.
void CA_vUpdateInternalFieldOfViewData(CA_SCamera* spCamera_p) {
    spCamera_p->fFovScale = Math_Tan(0.5f * spCamera_p->fFov) / 0.57735026f;
}

// A new lens with CA_vSetDefaultCamera's settings.
CA_SCamera* CA_spCreateCamera(void) {
    CA_SCamera* spCamera = Circular_MemAllocFunc(sizeof(CA_SCamera), MEMTYPE_LOW, 16, "GoCamera.c", 152);

    CA_vSetDefaultCamera(spCamera);
    return spCamera;
}

void CA_vReleaseCamera(CA_SCamera* spCamera_p) {
    Circular_MemFreeFunc(spCamera_p);
}

// fake match: never called, orders the float constants
static void CA_OrderConstants(CA_SCamera* spCamera_p) {
    CA_vSetCameraNearFarZ(spCamera_p, 0.1f, 4096.0f);
    CA_vSetCameraFieldOfView(spCamera_p, DEG(60.0f));
    CA_vSetCameraFlatSize(spCamera_p, 20.0f, 20.0f);
}

// Stands the lens at xCameraPosition_p looking at xLookPosition_p, with its side vector level; looking
// almost straight up or down it keeps the side vector it had, and with a target within 0.1 its whole
// old aim. Nothing is scaled.
void Camera_SetCameraPositionAndTarget(CA_SCamera* spCamera_p, f32* xCameraPosition_p, f32* xLookPosition_p) {
    f32 delta[4];

    CA_vSetDefaultScalingVectors(spCamera_p);
    spCamera_p->mViewToWorld[3][0] = xCameraPosition_p[0];
    spCamera_p->mViewToWorld[3][1] = xCameraPosition_p[1];
    spCamera_p->mViewToWorld[3][2] = xCameraPosition_p[2];
    spCamera_p->mViewToWorld[3][3] = 1.0f;
    delta[3] = 0.0f;
    LLMath_Subtract3(xLookPosition_p, xCameraPosition_p, delta);
    if ((f32)Math_Sqrt(LLMath_LengthSquared3(delta)) > 0.1f) {
        LLMath_Normalize3(delta, spCamera_p->mViewToWorld[2]);
        if (fabsf(spCamera_p->mViewToWorld[2][1]) < 0.99f) {
            spCamera_p->mViewToWorld[0][0] = spCamera_p->mViewToWorld[2][2];
            spCamera_p->mViewToWorld[0][1] = 0.0f;
            spCamera_p->mViewToWorld[0][2] = -spCamera_p->mViewToWorld[2][0];
            spCamera_p->mViewToWorld[0][3] = 0.0f;
            LLMath_Normalize3(spCamera_p->mViewToWorld[0], spCamera_p->mViewToWorld[0]);
        }
        LLMath_CrossProduct3W0(spCamera_p->mViewToWorld[2], spCamera_p->mViewToWorld[0],
                               spCamera_p->mViewToWorld[1]);
    }
    LLMath_InvertNormalized(spCamera_p->mViewToWorld, spCamera_p->mWorldToView);
}

// The same as Camera_SetCameraPositionAndTarget with the lens's side vector given, of any length.
void Camera_SetCameraPositionAndTargetWithSideVector(CA_SCamera* spCamera_p, f32* xCameraPosition_p,
                                                     f32* xLookPosition_p, f32* xSideVector_p) {
    f32 delta[4];

    CA_vSetDefaultScalingVectors(spCamera_p);
    spCamera_p->mViewToWorld[3][0] = xCameraPosition_p[0];
    spCamera_p->mViewToWorld[3][1] = xCameraPosition_p[1];
    spCamera_p->mViewToWorld[3][2] = xCameraPosition_p[2];
    spCamera_p->mViewToWorld[3][3] = 1.0f;
    delta[3] = 0.0f;
    LLMath_Subtract3(xLookPosition_p, xCameraPosition_p, delta);
    if ((f32)Math_Sqrt(LLMath_LengthSquared3(delta)) > 0.1f) {
        LLMath_Normalize3(delta, spCamera_p->mViewToWorld[2]);
        spCamera_p->mViewToWorld[0][0] = xSideVector_p[0];
        spCamera_p->mViewToWorld[0][1] = xSideVector_p[1];
        spCamera_p->mViewToWorld[0][2] = xSideVector_p[2];
        spCamera_p->mViewToWorld[0][3] = 0.0f;
        LLMath_Normalize3(spCamera_p->mViewToWorld[0], spCamera_p->mViewToWorld[0]);
        LLMath_CrossProduct3W0(spCamera_p->mViewToWorld[2], spCamera_p->mViewToWorld[0],
                               spCamera_p->mViewToWorld[1]);
    }
    LLMath_InvertNormalized(spCamera_p->mViewToWorld, spCamera_p->mWorldToView);
}

// Aims the lens like Camera_SetCameraPositionAndTarget, then scales what it sees by xScale_p along the
// lens's own axes, around the point -xOffset_p in its view. Both matrices take the scale in.
void Camera_SetCameraPositionAndTargetWithOffsetAndScale(CA_SCamera* spCamera_p, f32* xCameraPosition_p,
                                                         f32* xLookPosition_p, f32* xOffset_p,
                                                         f32* xScale_p) {
    f32 delta[4];
    f32 xTmp1[4][4];
    f32 xTmp2[4][4];
    f32 xTransform[4][4];

    LLMath_CopyVec(xScale_p, spCamera_p->vScale);
    LLMath_Invert3(spCamera_p->vScale, spCamera_p->vInverseScale);
    spCamera_p->mViewToWorld[3][0] = xCameraPosition_p[0];
    spCamera_p->mViewToWorld[3][1] = xCameraPosition_p[1];
    spCamera_p->mViewToWorld[3][2] = xCameraPosition_p[2];
    spCamera_p->mViewToWorld[3][3] = 1.0f;
    delta[3] = 0.0f;
    LLMath_Subtract3(xLookPosition_p, xCameraPosition_p, delta);
    if ((f32)Math_Sqrt(LLMath_LengthSquared3(delta)) > 0.1f) {
        LLMath_Normalize3(delta, spCamera_p->mViewToWorld[2]);
        if (fabsf(spCamera_p->mViewToWorld[2][1]) < 0.99f) {
            spCamera_p->mViewToWorld[0][0] = spCamera_p->mViewToWorld[2][2];
            spCamera_p->mViewToWorld[0][1] = 0.0f;
            spCamera_p->mViewToWorld[0][2] = -spCamera_p->mViewToWorld[2][0];
            spCamera_p->mViewToWorld[0][3] = 0.0f;
            LLMath_Normalize3(spCamera_p->mViewToWorld[0], spCamera_p->mViewToWorld[0]);
        }
        LLMath_CrossProduct3W0(spCamera_p->mViewToWorld[2], spCamera_p->mViewToWorld[0],
                               spCamera_p->mViewToWorld[1]);
    }
    LLMath_InvertNormalized(spCamera_p->mViewToWorld, spCamera_p->mWorldToView);

    // World to view: after the lens's own matrix, move by the offset, scale and move back.
    LLMath_IdentifyMat(xTransform);
    xTransform[3][0] = xOffset_p[0];
    xTransform[3][1] = xOffset_p[1];
    xTransform[3][2] = xOffset_p[2];
    LLMath_mat44fltMultiplyList(xTransform, spCamera_p->mWorldToView, xTmp1, 4);
    LLMath_IdentifyMat(xTransform);
    xTransform[0][0] = xScale_p[0];
    xTransform[1][1] = xScale_p[1];
    xTransform[2][2] = xScale_p[2];
    LLMath_mat44fltMultiplyList(xTransform, xTmp1, xTmp2, 4);
    LLMath_IdentifyMat(xTransform);
    xTransform[3][0] = -xOffset_p[0];
    xTransform[3][1] = -xOffset_p[1];
    xTransform[3][2] = -xOffset_p[2];
    LLMath_mat44fltMultiplyList(xTransform, xTmp2, spCamera_p->mWorldToView, 4);

    // View to world: the same steps undone, before the lens's own matrix.
    LLMath_IdentifyMat(xTransform);
    xTransform[3][0] = xOffset_p[0];
    xTransform[3][1] = xOffset_p[1];
    xTransform[3][2] = xOffset_p[2];
    LLMath_IdentifyMat(xTmp1);
    xTmp1[0][0] = spCamera_p->vInverseScale[0];
    xTmp1[1][1] = spCamera_p->vInverseScale[1];
    xTmp1[2][2] = spCamera_p->vInverseScale[2];
    LLMath_mat44fltMultiplyList(xTmp1, xTransform, xTmp2, 4);
    LLMath_IdentifyMat(xTransform);
    xTransform[3][0] = -xOffset_p[0];
    xTransform[3][1] = -xOffset_p[1];
    xTransform[3][2] = -xOffset_p[2];
    LLMath_mat44fltMultiplyList(xTransform, xTmp2, xTmp1, 4);
    LLMath_mat44fltMultiplyList(spCamera_p->mViewToWorld, xTmp1, xTmp2, 4);
    LLMath_CopyMat44(xTmp2, spCamera_p->mViewToWorld);
    // The two matrices' product, which nothing uses.
    LLMath_mat44fltMultiplyList(spCamera_p->mViewToWorld, spCamera_p->mWorldToView, xTmp1, 4);
}

// A perspective lens with a 60-degree field of view, at the origin with no turn.
void CA_vSetDefaultCamera(CA_SCamera* spCamera_p) {
    CA_vSetCameraProjectionMode(spCamera_p, CA_PROJECTION_PERSPECTIVE);
    CA_vSetCameraNearFarZ(spCamera_p, 0.1f, 4096.0f);
    CA_vSetCameraFieldOfView(spCamera_p, DEG(60.0f));
    CA_vSetCameraViewToWorldMatrix(spCamera_p, NULL);
    CA_vSetCameraFlatSize(spCamera_p, 20.0f, 20.0f);
}

void CA_vSetCameraFlatSize(CA_SCamera* spCamera_p, f32 fFlatWidth_p, f32 fFlatHeight_p) {
    spCamera_p->fFlatWidth = fFlatWidth_p;
    spCamera_p->fFlatHeight = fFlatHeight_p;
}

// Sets the lens's view-to-world matrix and its inverse, unscaled. Its one call passes NULL, for the
// identity.
static void CA_vSetCameraViewToWorldMatrix(CA_SCamera* spCamera_p, f32 (*xViewToWorldMatrix_p)[4]) {
    if (xViewToWorldMatrix_p == NULL) {
        LLMath_IdentifyMat(spCamera_p->mViewToWorld);
        LLMath_IdentifyMat(spCamera_p->mWorldToView);
    } else {
        LLMath_CopyMat44(xViewToWorldMatrix_p, spCamera_p->mViewToWorld);
        LLMath_InvertNormalized(xViewToWorldMatrix_p, spCamera_p->mWorldToView);
    }
    CA_vSetDefaultScalingVectors(spCamera_p);
}

static void CA_vSetCameraNearFarZ(CA_SCamera* spCamera_p, f32 fNearZ_p, f32 fFarZ_p) {
    CA_vSetCameraNearZ(spCamera_p, fNearZ_p);
    CA_vSetCameraFarZ(spCamera_p, fFarZ_p);
}

static void CA_vSetCameraNearZ(CA_SCamera* spCamera_p, f32 fNearZ_p) {
    spCamera_p->fNearZ = fNearZ_p;
}

void CA_vSetCameraProjectionMode(CA_SCamera* spCamera_p, CA_EProjectionMode nProjectionMode) {
    spCamera_p->nProjectionMode = nProjectionMode;
}

// src1 minus src2 into dest (x, y and z)
static asm void LLMath_Subtract3(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_sub f2, f0, f2
    ps_sub f3, f1, f3
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}

// One over each of src's x, y and z into dest, by the hardware's reciprocal estimate
static asm void LLMath_Invert3(register const f32* src, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src), 0, 0
    psq_l  f1, 8(src), 1, 0
    ps_res f0, f0
    ps_res f1, f1
    psq_st f0, 0(dest), 0, 0
    psq_st f1, 8(dest), 1, 0
    blr
}
