// FEObject.c: the ball the Create-A-Player menu golfer holds: its 'TEO ' models and the 'BALF' bank of
// ball logos as they stream in, the logo put on it, and its drawing in his hand (FEgolferanim.c
// calls it). GoDynObj.c does the same for the ball in play.

#include "engine.h"
#include "dynobj.h"
#include "character.h"
#include "camera.h"
#include "terrain.h"
#include "llpict.h"

// The held ball's objects (FEObj_InitForRender).
TObject* gpFEObjBallModel;          // the ball
TObject* gpFEObjBallLogoModel;      // } its logo, drawn only while the ball has one
TObject* gpFEObjBallLogoSideModel;  // }
TexBank* gpFEObjBallTexBank;        // the 'BALF' bank of ball logos (FEObj_LoadBallTexfromStream)
void* gpFEObjUnusedMem;             // FEObj_CloseModule frees it when set; nothing sets it
f32 gFEObjBallOffsetY;             // } where the ball sits from the ball bone; nothing sets these two,
f32 gFEObjBallOffsetX;             // }   so they stay 0

u8 gbFEObjLogoShown = 1;            // the ball has a logo: its two logo models are drawn

f32 gFEObjBallOffsetZ = -2.0f;     // where the ball sits from the ball bone
f32 gFEObjBallScaleX = 1.0f;       // }
f32 gFEObjBallScaleY = 1.0f;       // } the ball's scale on each axis
f32 gFEObjBallScaleZ = 1.0f;       // }
char gszFEObjBallTexName[] = "logoea";   // the logo models' texture, which the chosen logo is copied over

static void FEObj_LoadBallTexfromStream(TStreamData* pStream);
static void FETEO_LoadDatfromStream(TStreamData* pStream);
static void FETEO_FreeDat(TStreamData* pStream);

// Takes the ball's streamed objects while the front end's stream is read: its 'TEO ' models and its
// 'BALF' logos.
void FEObj_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('TEO ', FETEO_LoadDatfromStream);
    Stream_RegisterLoadChunkCallback('BALF', FEObj_LoadBallTexfromStream);
}

void FEObj_UnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('TEO ');
    Stream_UnregisterLoadChunkCallback('BALF');
}

// The 'BALF' stream handler: keeps the bank of ball logos for FEObj_UploadBallLogoTexture.
static void FEObj_LoadBallTexfromStream(TStreamData* pStream) {
    gpFEObjBallTexBank = TX_spDownloadData(pStream, NULL, 0);
    Circular_MemFreeFunc(pStream);
}

// The 'TEO ' stream handler: builds the object's model and lists the object, so that
// FEObj_InitForRender can find it by its id. An object already listed is ignored.
static void FETEO_LoadDatfromStream(TStreamData* pStream) {
    if (Resources_IsAlreadyThere(pStream) == 0) {
        pStream->uHandlerData = (u32)Object_CreateModel(pStream->pData);
        pStream->pfnFree = FETEO_FreeDat;
        Resources_Add(pStream);
    }
}

// Frees a 'TEO ' object's model, when the object leaves the resource list.
static void FETEO_FreeDat(TStreamData* pStream) {
    UObjModel* pModel = (UObjModel*)pStream->uHandlerData;

    LLObj_DestroyModel(pModel->pRoot);
    Circular_MemFreeFunc(pModel);
}

// Clears the ball's state when the front end starts (GO_vInitFE): no objects, no logo bank, the logo
// models shown.
void FEObj_InitModule(void) {
    gpFEObjBallModel = NULL;
    gpFEObjBallLogoModel = NULL;
    gpFEObjBallLogoSideModel = NULL;
    gpFEObjBallTexBank = NULL;
    gpFEObjUnusedMem = NULL;
    gbFEObjLogoShown = 1;
}

// Frees the ball's objects and its logo bank when the front end closes.
void FEObj_CloseModule(void) {
    if (gpFEObjBallModel != NULL) {
        Object_Free(gpFEObjBallModel);
    }
    gpFEObjBallModel = NULL;
    if (gpFEObjBallLogoModel != NULL) {
        Object_Free(gpFEObjBallLogoModel);
    }
    gpFEObjBallLogoModel = NULL;
    if (gpFEObjBallLogoSideModel != NULL) {
        Object_Free(gpFEObjBallLogoSideModel);
    }
    gpFEObjBallLogoSideModel = NULL;
    if (gpFEObjBallTexBank != NULL) {
        TX_vFreeTextureDataInTextureGroup(gpFEObjBallTexBank);
        Circular_MemFreeFunc(gpFEObjBallTexBank);
        gpFEObjBallTexBank = NULL;
    }
    if (gpFEObjUnusedMem != NULL) {
        Circular_MemFreeFunc(gpFEObjUnusedMem);
        gpFEObjUnusedMem = NULL;
    }
}

// Makes the ball's objects from the 'TEO ' models that have streamed in.
void FEObj_InitForRender(void) {
    TStreamData* pStream;

    if (gpFEObjBallModel == NULL) {
        pStream = Resources_Get('TEO ', TEO_BALL);
        if (pStream != NULL) {
            gpFEObjBallModel = Object_Create((UObjModel*)pStream->uHandlerData);
        }
    }
    if (gpFEObjBallLogoModel == NULL) {
        pStream = Resources_Get('TEO ', TEO_BALL_LOGO);
        if (pStream != NULL) {
            gpFEObjBallLogoModel = Object_Create((UObjModel*)pStream->uHandlerData);
        }
    }
    if (gpFEObjBallLogoSideModel == NULL) {
        pStream = Resources_Get('TEO ', TEO_BALL_LOGO_SIDE);
        if (pStream != NULL) {
            gpFEObjBallLogoSideModel = Object_Create((UObjModel*)pStream->uHandlerData);
        }
    }
}

// Draws one of the ball's objects at objLoc as the Create-A-Player camera sees it, turned by rotMat
// (the golfer's ball bone) and scaled by scaleMat. Its matrices are put back after, so the next frame
// starts from the same ones.
static void FEObj_RotateAndRenderBallPart(TObject* pObj, f32 (*rotMat)[4], f32 (*scaleMat)[4], f32* objLoc) {
    f32 tempMatRot[4][4];
    f32 tempMatScale[4][4];
    f32 tempMatComposed[4][4];

    LLMath_CopyMat44(pObj->mRotation, tempMatRot);
    LLMath_CopyMat44(pObj->mScale, tempMatScale);
    LLMath_CopyMat44(pObj->mObjToWorld, tempMatComposed);
    LLMath_mat44fltMultiplyList33(rotMat, pObj->mRotation, pObj->mRotation, 3);
    LLMath_mat44fltMultiplyList33(scaleMat, pObj->mScale, pObj->mScale, 3);
    Object_UpdateO2WComposed33(pObj);
    LLMath_CopyVec(objLoc, pObj->mObjToWorld[3]);
    pObj->mObjToWorld[3][3] = 1.0f;
    LLMath_mat44fltMultiplyList(gpCrAPState->mModel, pObj->mObjToWorld, pObj->mObjToWorld, 4);
    LLMath_IdentifyMat(pObj->mRotation);
    Object_Draw(pObj);
    LLMath_CopyMat44(tempMatRot, pObj->mRotation);
    LLMath_CopyMat44(tempMatScale, pObj->mScale);
    LLMath_CopyMat44(tempMatComposed, pObj->mObjToWorld);
}

// Draws the ball in the Create-A-Player golfer's hand while he holds one, to the screen (no caller
// sets bTarget, which would draw it into a 384 x 528 picture). The logo models are drawn over it
// while the ball has a logo.
void FEObj_ObjectRender(u8 bTarget) {
    f32 objLoc[4];
    f32 scaleMat[4][4];
    f32 (*rotMat)[4];

    if (Character_IsHoldingBall(gpCrAPState->pShown->pChar)) {
        objLoc[0] = gFEObjBallOffsetX;
        objLoc[1] = gFEObjBallOffsetY;
        objLoc[2] = gFEObjBallOffsetZ;
        objLoc[3] = 1.0f;
        Character_GetBonePos(gpCrAPState->pShown->pChar, SKEL_BONE_GBALL1, objLoc);
        rotMat = Character_GetBoneMatrix(gpCrAPState->pShown->pChar, SKEL_BONE_GBALL1);
        LLMath_IdentifyMat(scaleMat);
        scaleMat[0][0] = gFEObjBallScaleX;
        scaleMat[1][1] = gFEObjBallScaleY;
        scaleMat[2][2] = gFEObjBallScaleZ;
        if (bTarget) {
            RenderState_SetRenderSurface(RENDERSURFACE_OFFSCREEN, 384, 528, 0, DS_WRITE_ALL,
                                         RENDERSURFACE_FORMAT_32BIT);
        } else {
            RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT,
                                         gDispFrameCount & 1, DS_WRITE_ALL, RENDERSURFACE_FORMAT_32BIT);
        }
        RenderState_SetViewport(RC_spGetCurrentRenderCtx());
        RenderState_SetBlendFactors(4, 5);
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        DS_vEnableZBufferUpdate(1);
        RenderState_Flush();
        if (gpFEObjBallModel != NULL) {
            FEObj_RotateAndRenderBallPart(gpFEObjBallModel, rotMat, scaleMat, objLoc);
        }
        if (gbFEObjLogoShown) {
            if (gpFEObjBallLogoModel != NULL) {
                FEObj_RotateAndRenderBallPart(gpFEObjBallLogoModel, rotMat, scaleMat, objLoc);
            }
            if (gpFEObjBallLogoSideModel != NULL) {
                FEObj_RotateAndRenderBallPart(gpFEObjBallLogoSideModel, rotMat, scaleMat, objLoc);
            }
        }
        RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
        RenderState_SetRenderSurface(RENDERSURFACE_SCREEN, SCREEN_WIDTH, SCREEN_HEIGHT, gDispFrameCount & 1,
                                     DS_WRITE_COLOR, RENDERSURFACE_FORMAT_32BIT);
        RenderState_SetViewport(RC_spGetCurrentRenderCtx());
        RenderState_Flush();
    }
}

// Puts the logo texture texName of the 'BALF' bank on the ball: its pixels are copied over the logo
// models' own texture, and those models are shown. NULL takes the logo off. Nothing changes when the
// bank or the logo is not there.
void FEObj_UploadBallLogoTexture(char* texName) {
    u64       uLogo;
    u64       uSlot;
    TexBank*  pSlotBank;
    TexEntry* pSlot;
    TexEntry* pLogo;
    int       nLogo;
    int       i;

    if (gpFEObjBallTexBank == NULL) {
        return;
    }
    if (texName == NULL) {
        gbFEObjLogoShown = 0;
        return;
    }
    SKA_PackName(&uLogo, texName);
    SKA_PackName(&uSlot, gszFEObjBallTexName);
    TG_iFindTextureGroupAndTexture(uSlot, &pSlotBank, &pSlot);
    if (pSlotBank == NULL || pSlot == NULL) {
        return;
    }
    nLogo = TX_uiFindTextureIndexFromID(gpFEObjBallTexBank, uLogo);
    if (nLogo == (int)TX_NO_TEXTURE_INDEX) {
        return;
    }
    gbFEObjLogoShown = 1;
    pLogo = &gpFEObjBallTexBank->pTextures[nLogo];
    for (i = 0; i < pLogo->nMips; i++) {
        Mem_cpy(pSlotBank->pPixels + pSlot->aMips[i].uPixels,
                gpFEObjBallTexBank->pPixels + pLogo->aMips[i].uPixels,
                pLogo->aMips[i].nQuadWords * 16);
    }
}
