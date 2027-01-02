// GoDynObj.c: the course's own dynamic objects (dynobj.h): the 'TEO ' models and the players' ball
// logos as they stream in, each player's ball with its logo, shadow and marker and when they are
// drawn, the pitch marks, divots and divot holes, the tee that flies when struck, and the target
// games' targets. Its state is gpDynObjState.

#include "dynobj.h"
#include "shadow.h"
#include "character.h"
#include "lighting.h"
#include "terrain.h"
#include "camera.h"
#include "game.h"
#include "unsorted/cull.h"

// The 27 ball logos' texture names, by the profile's logo index (DynObj_GetGolfBallLogoIndex).
char gGolfBallLogoTextureNames[27][13] = {
    "LogoBENHapex",
    "LogoCALLhxb",
    "LogoCALLhxr",
    "LogoCALLctr",
    "LogoEApiece",
    "LogoEAspiner",
    "LogoEApboo",
    "LogoEAspow",
    "LogoEAwtc",
    "LogoMAXFnod",
    "LogoMAXFa3r",
    "LogoMAXFm3r",
    "LogoMAXFm3b",
    "LogoNIKEsoft",
    "LogoNIKEfar",
    "LogoNIKEfly",
    "LogoNIKEspn",
    "LogoNIKElng",
    "LogoNIKEtw",
    "LogoPRECed",
    "LogoPRECtp",
    "LogoTITLprov",
    "LogoSTRAace",
    "LogoWILSwils",
    "LogoNIKEone",
    "LogoNIKEoneT",
    "LogoCYBM",
};
// Each player's ball logo texture, which DynObj_LoadBallLogos overwrites with the chosen logo.
char gGolfBallLogoSlotNames[4][13] = {"logoea", "logonike", "logotitl", "logostrt"};

// The ball models' scale (DynObj_DrawGolfBalls) and its radius's (DynObj_GetBallPixels); 1.0.
f32 gGolfBallScale = 1.0f;

// The file's state: allocated by DynObj_InitModule, freed by DynObj_CloseModule.
DynObj_sDynObjMgr* gpDynObjState;

static void DynObj_LoadTeoModel(TStreamData* pStream);
static void DynObj_LoadBallLogos(TStreamData* pObject);
static void DynObj_FreeTeoModel(TStreamData* pStream);
static void DynObj_DrawTargetModels(s32 nView);
static void DynObj_DrawTargetOverlays(s32 nView);
static void DynObj_DrawBallShadows(u8* bShadow);
static void DynObj_DrawBallMarkers(void);
static void DynObj_DrawGolfBalls(u8* bShadow);
static f32  DynObj_GetBallPixels(int nPlayer);
static void DynObj_UpdateDivot(int nPlayer);
static void DynObj_UpdateTee(int nPlayer);
static void Object_SetLod(TObject* pObj, s8 nLod);
static void DynObj_LaunchDirection(f32* pOut, f32 fTurn, f32 fTilt);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Add(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Add3(const f32* src1, const f32* src2, f32* dest);

// The 'TEO ' stream handler: builds the object's model and lists the object, so that
// Resources_Get finds it, unless it is listed already.
static void DynObj_LoadTeoModel(TStreamData* pStream) {
    if (!Resources_IsAlreadyThere(pStream)) {
        pStream->uHandlerData = (u32)Object_CreateModel(pStream->pData);
        pStream->pfnFree = DynObj_FreeTeoModel;
        Resources_Add(pStream);
    }
}

// The 'BALL' stream handler: a bank of ball logos. The pixels of each player's chosen logo are
// copied over those of the texture that player's ball is drawn with, then the bank is freed.
static void DynObj_LoadBallLogos(TStreamData* pObject) {
    u64 uLogo;
    u64 uSlot;
    TX_STextureGroup* pSlotBank;
    TX_STextureGroupTexture* pSlot;
    TX_STextureGroup* pBank;
    TX_STextureGroupTexture* pLogo;
    int i;
    int nLogo;

    pBank = TX_spDownloadData(pObject, NULL, TX_VRAMOFFSET_IN_PLACE);
    for (i = 0; i < gSession.nNumPlayers; i++) {
        if ((s8)gSession.aCharacterStyles[i].nBallLogo >= 0) {
            SKA_PackName(&uLogo, gGolfBallLogoTextureNames[(s8)gSession.aCharacterStyles[i].nBallLogo]);
            SKA_PackName(&uSlot, gGolfBallLogoSlotNames[i]);
            TG_iFindTextureGroupAndTexture(uSlot, &pSlotBank, &pSlot);
            nLogo = TX_uiFindTextureIndexFromID(pBank, uLogo);
            pLogo = &pBank->pTextures[nLogo];
            while (i < pLogo->nMips) {
                Mem_cpy(pSlotBank->pPixels + pSlot->aMips[0].uPixels, pBank->pPixels
                        + pLogo->aMips[0].uPixels,
                        pLogo->aMips[0].nQuadWords * 16);
                i++;
            }
        }
    }
    Circular_MemFreeFunc(pBank);
    Circular_MemFreeFunc(pObject);
}

// Frees a 'TEO ' object's model, when the object leaves the resource list.
static void DynObj_FreeTeoModel(TStreamData* pStream) {
    UObjModel* pModel = (UObjModel*)pStream->uHandlerData;

    LLObj_DestroyModel(pModel->pRoot);
    Circular_MemFreeFunc(pModel);
}

void DynObj_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('TEO ', DynObj_LoadTeoModel);
    Stream_RegisterLoadChunkCallback('BALL', DynObj_LoadBallLogos);
}

void DynObj_UnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('TEO ');
    Stream_UnregisterLoadChunkCallback('BALL');
}

// Allocates the file's state (gpDynObjState); no 'TEO ' models yet. Called once at start-up.
void DynObj_InitModule(void) {
    gpDynObjState = Circular_MemAllocFunc(sizeof(DynObj_sDynObjMgr), MEMTYPE_LOW, 16, "GoDynObj.c", 283);
    gpDynObjState->pBallModel = NULL;
    gpDynObjState->apBallLogoModel[0] = NULL;
    gpDynObjState->apBallLogoModel[1] = NULL;
    gpDynObjState->apBallLogoModel[2] = NULL;
    gpDynObjState->apBallLogoModel[3] = NULL;
    gpDynObjState->apBallLogoSideModel[0] = NULL;
    gpDynObjState->apBallLogoSideModel[1] = NULL;
    gpDynObjState->apBallLogoSideModel[2] = NULL;
    gpDynObjState->apBallLogoSideModel[3] = NULL;
    gpDynObjState->apTargetOverlayModel[0] = NULL;
    gpDynObjState->apTargetOverlayModel[1] = NULL;
    gpDynObjState->apTargetOverlayModel[2] = NULL;
    gpDynObjState->apTargetModel[0] = NULL;
    gpDynObjState->apTargetModel[1] = NULL;
    gpDynObjState->apTargetModel[2] = NULL;
    gpDynObjState->apTargetModel[3] = NULL;
}

// Each player's partner in alternate shot, for DynObj_bAltShotDrawBall.
s32 gAltShotPartner[4] = {1, 0, 3, 2};

void DynObj_CloseModule(void) {
    Circular_MemFreeFunc(gpDynObjState);
}

// Makes the models of the 'TEO ' objects that are loaded, puts the flag (character 100) at the
// pin, and resets the tuning values and the per-player objects.
void DynObj_InitForHole(void) {
    int i;
    int nId;
    Character* pFlag;

    if (gpDynObjState->pBallModel == NULL) {
        gpDynObjState->pBallModel = Object_Create(((DynObjModelRef*)Resources_Get('TEO ', TEO_BALL))->pModel);
        gpDynObjState->pBallModel->uFlags |= TOBJECT_UNREAD_1;
        gpDynObjState->pBallModel->uFlags |= TOBJECT_UNREAD_10;
    }
    for (i = 0; i < 4; i++) {
        if (gpDynObjState->apBallLogoModel[i] == NULL) {
            nId = i + TEO_BALL_LOGO;
            if (Resources_IsIDRefAlreadyThere('TEO ', nId)) {
                gpDynObjState->apBallLogoModel[i] =
                    Object_Create(((DynObjModelRef*)Resources_Get('TEO ', nId))->pModel);
            }
        }
    }
    for (i = 0; i < 4; i++) {
        if (gpDynObjState->apBallLogoSideModel[i] == NULL) {
            nId = i + TEO_BALL_LOGO_SIDE;
            if (Resources_IsIDRefAlreadyThere('TEO ', nId)) {
                gpDynObjState->apBallLogoSideModel[i] =
                    Object_Create(((DynObjModelRef*)Resources_Get('TEO ', nId))->pModel);
            }
        }
    }
    if (GM_Currently_SkillZoneMode()) {
        for (i = 0; i < 4; i++) {
            if (gpDynObjState->apTargetModel[i] == NULL) {
                nId = i + TEO_TARGET;
                if (Resources_IsIDRefAlreadyThere('TEO ', nId)) {
                    gpDynObjState->apTargetModel[i] =
                        Object_Create(((DynObjModelRef*)Resources_Get('TEO ', nId))->pModel);
                }
            }
        }
        for (i = 0; i < 3; i++) {
            if (gpDynObjState->apTargetOverlayModel[i] == NULL) {
                nId = i + TEO_TARGET_OVERLAY;
                if (Resources_IsIDRefAlreadyThere('TEO ', nId)) {
                    gpDynObjState->apTargetOverlayModel[i] =
                        Object_Create(((DynObjModelRef*)Resources_Get('TEO ', nId))->pModel);
                }
            }
        }
    }
    pFlag = SkeletalObject_FindObject(SKELETALOBJECT_FLAG);
    if (pFlag != NULL) {
        Character_SetPosition(pFlag, &Ter_GetTGD()->pin[Game_CurrentPinSet()].x, 1);
        if (GM_GetModeType() != GM_SpeedGolfMatch_mode && GM_GetModeType() != GM_SpeedGolfPoints_mode
            && GM_GetModeType() != GM_SpeedGolf_mode) {
            pFlag->uCharFlags |= 2;
        }
        if (GM_Currently_SkillZoneMode()) {
            pFlag->uCharFlags |= CHARACTER_NOT_DRAWN;
        }
    }
    gpDynObjState->fTeeSpeed = 7.0f;
    gpDynObjState->fDivotSpeed = 10.5f;
    gpDynObjState->fTeeTilt = 0.3f;
    gpDynObjState->fDivotTilt = 0.7f;
    gpDynObjState->fTeeSpin = 1.5f;
    gpDynObjState->fDivotSpin = 0.6f;
    gpDynObjState->fTeeRaise = -0.05169f;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        gpDynObjState->aDivotMgr[i].bCreated = 0;
        gpDynObjState->aTeeMgr[i].bCreated = 0;
        gpDynObjState->apDivotHole[i] = NULL;
    }
    gpDynObjState->apPitchMark[0] = NULL;
    gpDynObjState->apPitchMark[1] = NULL;
    gpDynObjState->apPitchMark[2] = NULL;
    gpDynObjState->apPitchMark[3] = NULL;
    gpDynObjState->apPitchMark[4] = NULL;
    gpDynObjState->apPitchMark[5] = NULL;
    gpDynObjState->apPitchMark[6] = NULL;
    gpDynObjState->apPitchMark[7] = NULL;
    gpDynObjState->apPitchMark[8] = NULL;
    gpDynObjState->apPitchMark[9] = NULL;
    gpDynObjState->nNextPitchMark = 0;
}

// Frees the 'TEO ' models DynObj_InitForHole made.
void DynObj_DeInitForHole(void) {
    int i;

    if (gpDynObjState->pBallModel != NULL) {
        Object_Free(gpDynObjState->pBallModel);
    }
    gpDynObjState->pBallModel = NULL;
    for (i = 0; i < 4; i++) {
        if (gpDynObjState->apBallLogoModel[i] != NULL) {
            Object_Free(gpDynObjState->apBallLogoModel[i]);
        }
        gpDynObjState->apBallLogoModel[i] = NULL;
    }
    for (i = 0; i < 4; i++) {
        if (gpDynObjState->apBallLogoSideModel[i] != NULL) {
            Object_Free(gpDynObjState->apBallLogoSideModel[i]);
        }
        gpDynObjState->apBallLogoSideModel[i] = NULL;
    }
    for (i = 0; i < 3; i++) {
        if (gpDynObjState->apTargetOverlayModel[i] != NULL) {
            Object_Free(gpDynObjState->apTargetOverlayModel[i]);
        }
        gpDynObjState->apTargetOverlayModel[i] = NULL;
    }
    for (i = 0; i < 4; i++) {
        if (gpDynObjState->apTargetModel[i] != NULL) {
            Object_Free(gpDynObjState->apTargetModel[i]);
        }
        gpDynObjState->apTargetModel[i] = NULL;
    }
}

// The per-frame update: DYNOBJ_MSG_UPDATE to every object, with the frame time, then each player's
// flying divot (DynObj_UpdateDivot) and tee (DynObj_UpdateTee).
void DynObj_UpdateDynamicObjects(void) {
    int i;

    Kernel_BroadcastMessage(DYNOBJ_MSG_UPDATE, *(void**)&gSession.fFrameTime, NULL);
    for (i = 0; i < gSession.nNumPlayers; i++) {
        DynObj_UpdateDivot(i);
        DynObj_UpdateTee(i);
    }
}

// Draws every object (DYNOBJ_MSG_DRAW) for view nView, and in the target games
// (GM_Currently_SkillZoneMode) the targets' 'TEO ' models.
void DynObj_RenderDynamicObjects(int nView) {
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    LF_vSetCurrentLightFogEnvironment(LF_ENV_OBJECTS);
    LF_UseCurrentFogSettings();
    LF_UpdateFog();
    RenderState_Flush();
    Kernel_BroadcastMessage(DYNOBJ_MSG_DRAW, NULL, NULL);
    if (GM_Currently_SkillZoneMode()) {
        DynObj_DrawTargetModels(nView);
        DynObj_DrawTargetOverlays(nView);
    }
}

// In alternate shot one ball is shared: not drawn for a player who waits while the partner plays.
static u8 DynObj_bAltShotDrawBall(int nPlayer) {
    if (GM_GetModeType() == GM_AlternateShot_mode && GOLFERSTATE_GetCurrentState(nPlayer) == GS_WAIT &&
        GOLFERSTATE_GetCurrentState(gAltShotPartner[nPlayer]) != GS_WAIT) {
        return 0;
    }
    return 1;
}

// fake match: stands in for a function the original linker stripped, whose constants are still in
// the file; its body is unknown.
static f32 GoDynObj_StrippedFn(f32 x) {
    x += 10.0f;
    x += 0.5f;
    x += 1.0f;
    if (x > 0.0f) {
        return 0.0f;
    }
    return x;
}

// Whether nPlayer's ball is drawn. Not when it is out of bounds in water, on a surface that hides it
// or on none, or is still more than 0.5 above the ground; not when the waiting player's ball is on
// the tee, on the green (its marker is drawn) or in the cup; and not while the golfer who picks it
// up is hidden from the camera.
static u8 DynObj_bDrawBall(int nPlayer) {
    int nLie = gPlayers[nPlayer].ball.nLie;
    u32 nClass;

    if (nLie == LIE_OUT_OF_BOUNDS_e) {
        if (gPlayers[nPlayer].ball.nSurface < 0 || gPlayers[nPlayer].ball.nSurface >= NUM_SURFACE_TYPES) {
            return 0;
        }
        nClass = gSurfaceTypes[gPlayers[nPlayer].ball.nSurface].lieID;
        if (nClass == SURFCLASS_WATER_e || nClass == SURFCLASS_HIDES_BALL_e
            || nClass == SURFCLASS_WATER_OOB_e) {
            return 0;
        }
        if (gPlayers[nPlayer].ball.fHeight > 0.5f) {
            return 0;
        }
    }
    if ((nLie == LIE_TEE_e || nLie == LIE_INCUP_e || nLie == LIE_GREEN_e)
        && GOLFERSTATE_GetCurrentState(nPlayer) == GS_WAIT) {
        return 0;
    }
    if (!DynObj_bAltShotDrawBall(nPlayer)) {
        return 0;
    }
    if (GOLFERSTATE_GetCurrentState(nPlayer) == GS_REMOVE_BALL
        && nPlayer == CameraController_GetClippedGolfer()) {
        return 0;
    }
    return 1;
}

// Whether nPlayer's ball shadow is drawn: not while the golfer's hand holds the ball, before the shot
// (animation tag 3) or when picking it up (tag 4).
static u8 DynObj_bDrawShadow(int nPlayer) {
    if (GOLFERSTATE_GetCurrentState(nPlayer) == GS_PRE_SHOT
        && Character_IsTagValid(gPlayers[nPlayer].pCharacterAnim, 3)) {
        return 0;
    }
    if (GOLFERSTATE_GetCurrentState(nPlayer) == GS_REMOVE_BALL
        && Character_IsTagValid(gPlayers[nPlayer].pCharacterAnim, 4)) {
        return 0;
    }
    if (!DynObj_bAltShotDrawBall(nPlayer)) {
        return 0;
    }
    return 1;
}

// Whether nPlayer's ball marker is drawn: on the green, while the player waits.
static u8 DynObj_bDrawMarker(int nPlayer) {
    if (gPlayers[nPlayer].ball.nLie == LIE_GREEN_e && GOLFERSTATE_GetCurrentState(nPlayer) == GS_WAIT &&
        DynObj_bAltShotDrawBall(nPlayer)) {
        return 1;
    }
    return 0;
}

// Draws the players' balls for view nView; outside split screen also the ball markers and, unless
// the view's player is in GS_GREEN_MORPH, the shadows of the balls DynObj_DrawGolfBalls drew.
void DynObj_RenderBalls(int nView) {
    u8 bShadow[8];

    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    LF_vSetCurrentLightFogEnvironment(LF_ENV_OBJECTS);
    LF_UseCurrentFogSettings();
    LF_UpdateFog();
    RenderState_Flush();
    DynObj_DrawGolfBalls(bShadow);
    RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
    if (gSession.nSplitScreen == 0) {
        DynObj_DrawBallMarkers();
        if (GOLFERSTATE_GetCurrentState(ViewController_GetActivePlayerNumber(nView)) != GS_GREEN_MORPH) {
            DynObj_DrawBallShadows(bShadow);
        }
    }
}

// A ball landing on the green at a speed of 10 or more leaves a pitch mark at pPos: ten are used in
// turn.
void DynObj_PitchMarkAdd(f32* pPos, int nPlayer) {
    DynObjDef def;
    DynObjSetup setup;
    DynObjModel model;
    f32 vPos[4];
    f32 vNormal[4];
    const TGD_MaterialInfo* pSurface;
    f32 fGround;
    s32 nId;

    vPos[0] = pPos[0];
    vPos[1] = pPos[1];
    vPos[2] = pPos[2];
    vPos[3] = 1.0f;
    fGround = Ter_GetSupportingGroundData(Ter_GetTGD(), vPos, &pSurface, vNormal);
    if (TER_NO_GROUND != fGround && pSurface->lieID == SURFCLASS_GREEN_e && fGround - pPos[1] < 0.02f &&
        (f32)Math_Sqrt(LLMath_LengthSquared3(gPlayers[nPlayer].ball.vVel)) >= 10.0f) {
        if (gpDynObjState->apPitchMark[gpDynObjState->nNextPitchMark] == NULL) {
            def.nActorId = 0;
            def.nType = DYNOBJ_TYPE_BASE;
            def.aPos[0] = pPos[0];
            def.aPos[1] = pPos[1];
            def.aPos[2] = pPos[2];
            def.uFlags = DYNOBJ_HIDE_WITH_FLAG_OUT;
            def.nGroup = 0;
            setup.pDef = &def;
            setup.pModel = &model;
            model.aEntries[0].uType = 'TEO ';
            setup.pModel->aEntries[0].u.pRef = (DynObjModelRef*)Resources_Get('TEO ', TEO_PITCH_MARK);
            setup.pfnHandler = DynObj_GetTypeHandler(setup.pDef->nType);
            setup.pScripts = NULL;
            nId = Kernel_CreateObjectId(&setup);
            if (nId != KERNEL_NO_OBJECT) {
                gpDynObjState->apPitchMark[gpDynObjState->nNextPitchMark] = Kernel_FindObjectById(nId);
            }
        } else {
            LLMath_CopyVec(vPos,
                           gpDynObjState->apPitchMark[gpDynObjState->nNextPitchMark]->obj.mObjToWorld[3]);
            Object_UpdateO2WComposed33(&gpDynObjState->apPitchMark[gpDynObjState->nNextPitchMark]->obj);
        }
        gpDynObjState->nNextPitchMark = gpDynObjState->nNextPitchMark + 1;
        gpDynObjState->nNextPitchMark = gpDynObjState->nNextPitchMark % 10;
    }
}

// Puts the player's divot hole on the ground at pPos, turned to the player's aim. When the player
// has none yet it is made here, just above the ground.
void DynObj_ShotDivotHoleAdd(f32* pPos, int nPlayer) {
    f32 mTurn[4][4];
    f32 mObj[4][4];
    DynObjDef def;
    DynObjSetup setup;
    DynObjModel model;
    f32 vPos[4];
    f32 vNormal[4];
    const TGD_MaterialInfo* pSurface;
    f32 fGround;
    s32 nId;

    vPos[0] = pPos[0];
    vPos[1] = pPos[1];
    vPos[2] = pPos[2];
    vPos[3] = 1.0f;
    fGround = Ter_GetSupportingGroundData(Ter_GetTGD(), vPos, &pSurface, vNormal);
    if (gpDynObjState->apDivotHole[nPlayer] == NULL) {
        vPos[1] = 0.01f + fGround;
        def.nActorId = 0;
        def.nType = DYNOBJ_TYPE_BASE;
        def.aPos[0] = vPos[0];
        def.aPos[1] = vPos[1];
        def.aPos[2] = vPos[2];
        def.uFlags = DYNOBJ_NO_ZWRITE | DYNOBJ_NO_ALPHA_TEST;
        def.nGroup = 0;
        setup.pDef = &def;
        setup.pModel = &model;
        model.aEntries[0].uType = 'TEO ';
        setup.pModel->aEntries[0].u.pRef = (DynObjModelRef*)Resources_Get('TEO ', TEO_DIVOT_HOLE);
        setup.pfnHandler = DynObj_GetTypeHandler(setup.pDef->nType);
        setup.pScripts = NULL;
        nId = Kernel_CreateObjectId(&setup);
        if (nId != KERNEL_NO_OBJECT) {
            gpDynObjState->apDivotHole[nPlayer] = Kernel_FindObjectById(nId);
        }
    }
    LLMath_IdentifyMat(mTurn);
    LLMath_IdentifyMat(gpDynObjState->apDivotHole[nPlayer]->obj.mRotation);
    mat44flt_EulerAngles(-gPlayers[nPlayer].direction, 0.0f, 0.0f, mTurn);
    LLMath_mat44fltMultiplyList(gpDynObjState->apDivotHole[nPlayer]->obj.mRotation, mTurn, mObj, 4);
    LLMath_CopyMat44(mObj, gpDynObjState->apDivotHole[nPlayer]->obj.mRotation);
    LLMath_CopyVec(vPos, gpDynObjState->apDivotHole[nPlayer]->obj.mObjToWorld[3]);
    Object_UpdateO2WComposed33(&gpDynObjState->apDivotHole[nPlayer]->obj);
}

// Draws each target of the target games with the model of its kind.
static void DynObj_DrawTargetModels(s32 nView) {
    f32 vPos[4];
    int i;
    int nKind;

    for (i = 0; i < GameModeSkillZoneBase_GetCupCount(); i++) {
        GameModeSkillZoneBase_GetCupPosition(i, vPos);
        nKind = gpGame->pfnGreenType(ViewController_GetActivePlayerNumber(nView), i);
        if (gpDynObjState->apTargetModel[nKind] != NULL) {
            Object_SetLod(gpDynObjState->apTargetModel[nKind], 0);
            LLMath_IdentifyMat(gpDynObjState->apTargetModel[nKind]->mObjToWorld);
            LLMath_CopyVec(vPos, gpDynObjState->apTargetModel[nKind]->mObjToWorld[3]);
            Object_Draw(gpDynObjState->apTargetModel[nKind]);
        }
    }
}

// Draws the overlays of the targets of kinds 0, 2 and 3 (kind 1 has none), without alpha test or
// z-buffer writes.
static void DynObj_DrawTargetOverlays(s32 nView) {
    f32 vPos[4];
    int i;
    int nModel;

    DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
    DS_vEnableZBufferUpdate(0);
    RenderState_Flush();
    for (i = 0; i < GameModeSkillZoneBase_GetCupCount(); i++) {
        GameModeSkillZoneBase_GetCupPosition(i, vPos);
        switch (gpGame->pfnGreenType(ViewController_GetActivePlayerNumber(nView), i)) {
        case 0:
            nModel = 0;
            break;
        case 2:
            nModel = 1;
            break;
        case 3:
            nModel = 2;
            break;
        default:
            nModel = -1;
            break;
        }
        if (nModel != -1 && gpDynObjState->apTargetOverlayModel[nModel] != NULL) {
            Object_SetLod(gpDynObjState->apTargetOverlayModel[nModel], 0);
            LLMath_IdentifyMat(gpDynObjState->apTargetOverlayModel[nModel]->mObjToWorld);
            LLMath_CopyVec(vPos, gpDynObjState->apTargetOverlayModel[nModel]->mObjToWorld[3]);
            Object_Draw(gpDynObjState->apTargetOverlayModel[nModel]);
        }
    }
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vEnableZBufferUpdate(1);
    RenderState_Flush();
}

// Draws the ball shadow of each player whose flag in bShadow is set (DynObj_DrawGolfBalls sets
// them).
static void DynObj_DrawBallShadows(u8* bShadow) {
    int i;

    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (bShadow[i]) {
            BS_vRender(&gPlayers[i].ball, i);
        }
    }
}

// Draws the marker of each ball lifted from the green.
static void DynObj_DrawBallMarkers(void) {
    int i;

    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (DynObj_bDrawMarker(i)) {
            BFX_vRender(&PLAYER(i)->ball, i);
        }
    }
}

// Places and draws each shown player's ball, plus its two logo models when the player has a logo. A
// flying or rolling ball turns by its spin; the level of detail follows the camera's distance (over
// 50: 2, over 10: 1); the ball is flattened to the view's aspect and sunk into the ground by the
// surface's lie, and grown when it looks small on screen (DynObj_GetBallPixels). bShadow[i] is set
// when player i's ball has a shadow.
static void DynObj_DrawGolfBalls(u8* bShadow) {
    f32 vSpin[4];
    f32 qTurn[4];
    f32 qOrient[4];
    s32 i;
    TObject* pBall;
    TObject* pLogoA;
    TObject* pLogoB;
    f32 fDist;
    f32 fSink;
    f32 fSize;
    f32 fGrow;
    f32 fTurn;
    f32 fT;

    pBall = gpDynObjState->pBallModel;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        bShadow[i] = 0;
        if (!DynObj_bDrawBall(i)) {
            continue;
        }
        if ((s8)gSession.aCharacterStyles[i].nBallLogo >= 0) {
            pLogoA = gpDynObjState->apBallLogoModel[i];
            pLogoB = gpDynObjState->apBallLogoSideModel[i];
        } else {
            pLogoA = NULL;
            pLogoB = NULL;
        }
        if (gPlayers[i].ball.nState != PHYSICS_BALLSTATE_BallDead_e
            && gPlayers[i].ball.nState != PHYSICS_BALLSTATE_BallWaiting_e) {
            // the frame's spin turn, scaled by the ball's radius squared
            fT = 59.94f / 60.0f;
            fT *= 59.94f * gSession.fFrameTime;
            fT *= gRealBallRadiusInchesSquared;
            fTurn = 60.0f;
            fTurn *= fT / 36.0f;
            Vec3_Scale(fTurn, gPlayers[i].ball.vSpin, vSpin);
            Quat_BuildFromVector(vSpin, qTurn);
            Quat_Multiply(gPlayers[i].ballRot, qTurn, qOrient);
            Quat_Copy(qOrient, gPlayers[i].ballRot);
            Quat_QuatToMatrix(qOrient, pBall->mRotation);
            if (pLogoA != NULL) {
                Quat_QuatToMatrix(qOrient, pLogoA->mRotation);
            }
            if (pLogoB != NULL) {
                Quat_QuatToMatrix(qOrient, pLogoB->mRotation);
            }
        } else {
            Quat_QuatToMatrix(gPlayers[i].ballRot, pBall->mRotation);
            if (pLogoA != NULL) {
                Quat_QuatToMatrix(gPlayers[i].ballRot, pLogoA->mRotation);
            }
            if (pLogoB != NULL) {
                Quat_QuatToMatrix(gPlayers[i].ballRot, pLogoB->mRotation);
            }
        }
        fDist = LLMath_SquareDistanceBetween3(Camera_GetCurrentLens()->mViewToWorld[3],
                                              gPlayers[i].ball.vPos);
        if (fDist > 2500.0f) {
            Object_SetLod(pBall, 2);
            if (pLogoA != NULL) {
                Object_SetLod(pLogoA, 2);
            }
            if (pLogoB != NULL) {
                Object_SetLod(pLogoB, 2);
            }
        } else if (fDist > 100.0f) {
            Object_SetLod(pBall, 1);
            if (pLogoA != NULL) {
                Object_SetLod(pLogoA, 1);
            }
            if (pLogoB != NULL) {
                Object_SetLod(pLogoB, 1);
            }
        } else {
            Object_SetLod(pBall, 0);
            if (pLogoA != NULL) {
                Object_SetLod(pLogoA, 0);
            }
            if (pLogoB != NULL) {
                Object_SetLod(pLogoB, 0);
            }
        }
        LLMath_IdentifyMat(pBall->mScale);
        if (pLogoA != NULL) {
            LLMath_IdentifyMat(pLogoA->mScale);
        }
        if (pLogoB != NULL) {
            LLMath_IdentifyMat(pLogoB->mScale);
        }
        pBall->mScale[0][0] = gGolfBallScale;
        pBall->mScale[1][1] = gGolfBallScale
                / ViewController_GetCameraControl(gPlayers[i].viewControllerID[0])->vViewScale[1];
        pBall->mScale[2][2] = gGolfBallScale;
        if (pLogoA != NULL) {
            pLogoA->mScale[0][0] = gGolfBallScale;
            pLogoA->mScale[1][1] = gGolfBallScale
                    / ViewController_GetCameraControl(gPlayers[i].viewControllerID[0])->vViewScale[1];
            pLogoA->mScale[2][2] = gGolfBallScale;
        }
        if (pLogoB != NULL) {
            pLogoB->mScale[0][0] = gGolfBallScale;
            pLogoB->mScale[1][1] = gGolfBallScale
                    / ViewController_GetCameraControl(gPlayers[i].viewControllerID[0])->vViewScale[1];
            pLogoB->mScale[2][2] = gGolfBallScale;
        }
        LLMath_CopyVec(gPlayers[i].ball.vPos, pBall->mObjToWorld[3]);
        pBall->mObjToWorld[3][3] = 1.0f;
        if (pLogoA != NULL) {
            LLMath_CopyVec(gPlayers[i].ball.vPos, pLogoA->mObjToWorld[3]);
            pLogoA->mObjToWorld[3][3] = 1.0f;
        }
        if (pLogoB != NULL) {
            LLMath_CopyVec(gPlayers[i].ball.vPos, pLogoB->mObjToWorld[3]);
            pLogoB->mObjToWorld[3][3] = 1.0f;
        }
        if (gPlayers[i].ball.nState != PHYSICS_BALLSTATE_BallFlying_e && gPlayers[i].ball.nSurface >= 0) {
            fSink = 1.0f - (gPlayers[i].ball.fLieModifier + gSurfaceTypes[gPlayers[i].ball.nSurface].impactV);
            pBall->mObjToWorld[3][1] -= 2.0f * (fSink * gRealBallRadiusInches / 36.0f);
            if (pLogoA != NULL) {
                pLogoA->mObjToWorld[3][1] -= 2.0f * (fSink * gRealBallRadiusInches / 36.0f);
            }
            if (pLogoB != NULL) {
                pLogoB->mObjToWorld[3][1] -= 2.0f * (fSink * gRealBallRadiusInches / 36.0f);
            }
        }
        fSize = DynObj_GetBallPixels(i);
        if (fSize < 0.01f) {
            fSize = 0.01f;
        }
        if (fSize < 1.5f) {
            fGrow = 1.0f / (fSize / 1.5f);
            fGrow = 0.7f * (fGrow - 1.0f) + 1.0f;
            LLMath_Scale(fGrow, pBall->mScale[0], pBall->mScale[0]);
            LLMath_Scale(fGrow, pBall->mScale[1], pBall->mScale[1]);
            LLMath_Scale(fGrow, pBall->mScale[2], pBall->mScale[2]);
            if (pLogoA != NULL) {
                LLMath_Scale(fGrow, pLogoA->mScale[0], pLogoA->mScale[0]);
            }
            if (pLogoA != NULL) {
                LLMath_Scale(fGrow, pLogoA->mScale[1], pLogoA->mScale[1]);
            }
            if (pLogoA != NULL) {
                LLMath_Scale(fGrow, pLogoA->mScale[2], pLogoA->mScale[2]);
            }
            if (pLogoB != NULL) {
                LLMath_Scale(fGrow, pLogoB->mScale[0], pLogoB->mScale[0]);
            }
            if (pLogoB != NULL) {
                LLMath_Scale(fGrow, pLogoB->mScale[1], pLogoB->mScale[1]);
            }
            if (pLogoB != NULL) {
                LLMath_Scale(fGrow, pLogoB->mScale[2], pLogoB->mScale[2]);
            }
        }
        Object_UpdateO2WComposed33(pBall);
        if (pLogoA != NULL) {
            Object_UpdateO2WComposed33(pLogoA);
        }
        if (pLogoB != NULL) {
            Object_UpdateO2WComposed33(pLogoB);
        }
        if (DynObj_bDrawShadow(i)) {
            bShadow[i] = 1;
        }
        Object_Draw(pBall);
        if (pLogoA != NULL) {
            Object_Draw(pLogoA);
        }
        if (pLogoB != NULL) {
            Object_Draw(pLogoB);
        }
    }
}

// How big nPlayer's ball looks on screen, in pixels: the distance between the points its radius
// above and below its centre land on, on a 512 x 448 screen.
static f32 DynObj_GetBallPixels(int nPlayer) {
    Vec4 vPos;
    f32 vDiff[4];
    Vec4 vAbove;
    Vec4 vBelow;
    Vec4 vTop;
    Vec4 vBottom;
    RC_SRenderCtx* pCamera;
    CA_SCamera* pLens;
    f32 fRadius;

    pCamera = RC_spGetCurrentRenderCtx();
    pLens = RC_spGetRenderCtxCamera(pCamera);
    fRadius = gpDynObjState->pBallModel->pModel->apLod[0]->pInfo->fRadius * gGolfBallScale;
    LLMath_CopyVec(gPlayers[nPlayer].ball.vPos, &vPos.x);
    vPos.w = 1.0f;
    LLMath_mat44fltMultiply(pLens->mWorldToView, &vPos, &vAbove);
    LLMath_CopyVec(&vAbove.x, &vBelow.x);
    vAbove.y += fRadius;
    vBelow.y -= fRadius;
    LLMath_mat44fltMultiply(pCamera->mViewToScreen, &vAbove, &vTop);
    LLMath_mat44fltMultiply(pCamera->mViewToScreen, &vBelow, &vBottom);
    if (0.0f != vTop.w) {
        LLMath_Scale(1.0f / vTop.w, &vTop.x, &vTop.x);
    }
    if (0.0f != vBottom.w) {
        LLMath_Scale(1.0f / vBottom.w, &vBottom.x, &vBottom.x);
    }
    vTop.z = 0.0f;
    vTop.x = 256.0f * (1.0f + vTop.x);
    vTop.y = 224.0f * (1.0f + vTop.y);
    vBottom.z = 0.0f;
    vBottom.x = 256.0f * (1.0f + vBottom.x);
    vBottom.y = 224.0f * (1.0f + vBottom.y);
    LLMath_Subtract3(&vTop.x, &vBottom.x, vDiff);
    return (f32)Math_Sqrt(LLMath_LengthSquared3(vDiff));
}

// Puts the player's divot at pPos for DynObj_UpdateDivot to throw, making it when the player has
// none.
void DynObj_DivotAdd(f32* pPos, int nPlayer) {
    DynObjDef def;
    DynObjSetup setup;
    DynObjModel model;
    DynObj_sDivotMgr* pMgr = &gpDynObjState->aDivotMgr[nPlayer];
    s32 nId;

    pMgr->vStart[0] = pPos[0];
    pMgr->vStart[1] = pPos[1];
    pMgr->vStart[2] = pPos[2];
    pMgr->vStart[3] = 1.0f;
    pMgr->fHeading = -gPlayers[nPlayer].direction;
    pMgr->bLaunch = 1;
    pMgr->bActive = 1;
    if (!pMgr->bCreated) {
        def.nActorId = 0;
        def.nType = DYNOBJ_TYPE_BASE;
        def.aPos[0] = pMgr->vStart[0];
        def.aPos[1] = pMgr->vStart[1];
        def.aPos[2] = pMgr->vStart[2];
        def.uFlags = DYNOBJ_HIDE_WITH_FLAG_OUT;
        def.nGroup = 0;
        setup.pDef = &def;
        setup.pModel = &model;
        model.aEntries[0].uType = 'TEO ';
        setup.pModel->aEntries[0].u.pRef = (DynObjModelRef*)Resources_Get('TEO ', TEO_DIVOT);
        setup.pfnHandler = DynObj_GetTypeHandler(setup.pDef->nType);
        setup.pScripts = NULL;
        nId = Kernel_CreateObjectId(&setup);
        if (nId != KERNEL_NO_OBJECT) {
            pMgr->pObj = Kernel_FindObjectById(nId);
        }
        pMgr->bCreated = 1;
    } else {
        LLMath_IdentifyMat(pMgr->pObj->obj.mRotation);
        LLMath_CopyVec(pMgr->vStart, pMgr->pObj->obj.mObjToWorld[3]);
        Object_UpdateO2WComposed33(&pMgr->pObj->obj);
    }
}

// Takes the player's divot hole away. pPos is not read.
void DynObj_ShotDivotHoleHide(f32* pPos, int nPlayer) {
    if (gpDynObjState->apDivotHole[nPlayer] != NULL) {
        Kernel_ReleaseObject(gpDynObjState->apDivotHole[nPlayer]);
        Kernel_SweepDeadObjects();
        gpDynObjState->apDivotHole[nPlayer] = NULL;
    }
}

// Takes the player's divot away. pPos is not read.
void DynObj_DivotHide(f32* pPos, int nPlayer) {
    if (gpDynObjState->aDivotMgr[nPlayer].bCreated) {
        Kernel_ReleaseObject(gpDynObjState->aDivotMgr[nPlayer].pObj);
        Kernel_SweepDeadObjects();
        gpDynObjState->aDivotMgr[nPlayer].pObj = NULL;
        gpDynObjState->aDivotMgr[nPlayer].bCreated = 0;
    }
}

// Flies the player's divot (DynObj_DivotAdd) off its spot: launched once with a random speed and
// spin, then carried by its velocity, the wind and gravity until it lands.
static void DynObj_UpdateDivot(int nPlayer) {
    f32 mTmp[4][4];
    f32 vMove[4];
    f32 vWind[4];
    DynObj_sDivotMgr* pMgr = &gpDynObjState->aDivotMgr[nPlayer];
    f32 fRange;
    f32 fGround;

    if (!pMgr->bActive || 0.0f == gSession.fFrameTime) return;
    if (!pMgr->bCreated) return;
    pMgr->bActive = 0;
    if (pMgr->bLaunch) {
        LLMath_IdentifyMat(pMgr->mRotation);
        mat44flt_EulerAngles(pMgr->fHeading, 0.0f, 0.0f, pMgr->mRotation);
        LLMath_mat44fltMultiplyList(pMgr->pObj->obj.mRotation, pMgr->mRotation, mTmp, 4);
        LLMath_CopyMat44(mTmp, pMgr->pObj->obj.mRotation);
        Object_UpdateO2WComposed33(&pMgr->pObj->obj);
        LLMath_CopyVec(pMgr->vStart, pMgr->vPos);
        DynObj_LaunchDirection(pMgr->vVel, pMgr->fHeading, gpDynObjState->fDivotTilt);
        LLMath_Scale(gpDynObjState->fDivotSpeed * (0.5f * Misc_RandFuncf(RANDOM_PRESENTATION) + 0.5f),
                     pMgr->vVel, pMgr->vVel);
        pMgr->vVel[3] = pMgr->vVel[1];
        pMgr->bLaunch = 0;
        pMgr->bActive = 1;
        pMgr->fFlightTime = 0.0f;
        fRange = gpDynObjState->fDivotSpin;
        pMgr->vSpin[0] = fRange * Misc_RandFuncf(RANDOM_PRESENTATION) - 0.5f * fRange;
        fRange = gpDynObjState->fDivotSpin;
        pMgr->vSpin[1] = fRange * Misc_RandFuncf(RANDOM_PRESENTATION) - 0.5f * fRange;
        fRange = gpDynObjState->fDivotSpin;
        pMgr->vSpin[2] = fRange * Misc_RandFuncf(RANDOM_PRESENTATION) - 0.5f * fRange;
        pMgr->vAngles[0] = 0.0f;
        pMgr->vAngles[1] = 0.0f;
        pMgr->vAngles[2] = 0.0f;
        return;
    }
    pMgr->fFlightTime += gSession.fFrameTime;
    Wind_GetPhysicsWindVelocity(vWind);
    LLMath_Scale(0.48888f * 0.3f, vWind, vWind);
    LLMath_Add3(vWind, pMgr->vVel, vMove);
    Vec3_Scale(pMgr->fFlightTime, vMove, vMove);
    vMove[1] = vMove[1] + -4.9f * pMgr->fFlightTime * pMgr->fFlightTime;
    LLMath_Add3(vMove, pMgr->vStart, pMgr->vPos);
    pMgr->bActive = 1;
    fGround = Ter_GetLowestGroundHeight(Ter_GetTGD(), pMgr->vPos);
    if (pMgr->vPos[1] < fGround) {
        pMgr->vPos[1] = 0.01f + fGround;
        pMgr->bActive = 0;
    }
    LLMath_Add(pMgr->vSpin, pMgr->vAngles, pMgr->vAngles);
    LLMath_IdentifyMat(pMgr->mRotation);
    mat44flt_EulerAngles(pMgr->fHeading + pMgr->vAngles[0], pMgr->vAngles[1], pMgr->vAngles[2],
                         pMgr->mRotation);
    LLMath_CopyMat34(pMgr->mRotation, pMgr->pObj->obj.mRotation);
    Object_UpdateO2WComposed33(&pMgr->pObj->obj);
    LLMath_CopyVec(pMgr->vPos, pMgr->pObj->obj.mObjToWorld[3]);
    pMgr->pObj->obj.mObjToWorld[3][3] = 1.0f;
}

// Puts the player's tee at pPos, lowered into the ground by fTeeRaise, making it when the
// player has none.
// A tee that was turned (in the golfer's hand, or knocked over) turns upright a little each frame,
// or at once with bSnap.
void DynObj_TeeAdd(f32* pPos, int nPlayer, u8 bSnap) {
    DynObjDef def;
    DynObjSetup setup;
    DynObjModel model;
    DynObj_sTeeMgr* pMgr = &gpDynObjState->aTeeMgr[nPlayer];
    s32 nId;
    int i;

    pMgr->vStart[0] = pPos[0];
    pMgr->vStart[1] = pPos[1] + gpDynObjState->fTeeRaise;
    pMgr->vStart[2] = pPos[2];
    pMgr->vStart[3] = 1.0f;
    pMgr->bLaunch = 1;
    pMgr->bActive = 1;
    pMgr->bStruck = 0;
    if (!pMgr->bCreated) {
        def.nActorId = 0;
        def.nType = DYNOBJ_TYPE_BASE;
        def.aPos[0] = pMgr->vStart[0];
        def.aPos[1] = pMgr->vStart[1];
        def.aPos[2] = pMgr->vStart[2];
        def.uFlags = 0;
        def.nGroup = 0;
        setup.pDef = &def;
        setup.pModel = &model;
        model.aEntries[0].uType = 'TEO ';
        setup.pModel->aEntries[0].u.pRef = (DynObjModelRef*)Resources_Get('TEO ', TEO_TEE);
        setup.pfnHandler = DynObj_GetTypeHandler(setup.pDef->nType);
        setup.pScripts = NULL;
        nId = Kernel_CreateObjectId(&setup);
        if (nId != KERNEL_NO_OBJECT) {
            pMgr->pObj = Kernel_FindObjectById(nId);
        }
        pMgr->bCreated = 1;
        LLMath_IdentifyMat(pMgr->mRotation);
        LLMath_CopyVec(pMgr->vStart, pMgr->vPos);
        LLMath_CopyVec(pMgr->vStart, pMgr->pObj->obj.mObjToWorld[3]);
        Object_UpdateO2WComposed33(&pMgr->pObj->obj);
        return;
    }
    if (bSnap) {
        pMgr->vAngles[0] = 0.0f;
        pMgr->vAngles[1] = 0.0f;
        pMgr->vAngles[2] = 0.0f;
    } else {
        for (i = 0; i < 3; i++) {
            if (fabs(pMgr->vAngles[i]) > PI / 4.0f) {
                pMgr->vAngles[i] = 0.0f;
            }
            if (pMgr->vAngles[i] > 0.0f) {
                pMgr->vAngles[i] -= PI / 2.0f * gSession.fFrameTime;
                if (pMgr->vAngles[i] < 0.0f) {
                    pMgr->vAngles[i] = 0.0f;
                }
            }
            if (pMgr->vAngles[i] < 0.0f) {
                pMgr->vAngles[i] += PI / 2.0f * gSession.fFrameTime;
                if (pMgr->vAngles[i] > 0.0f) {
                    pMgr->vAngles[i] = 0.0f;
                }
            }
        }
    }
    LLMath_IdentifyMat(pMgr->mRotation);
    mat44flt_EulerAngles(pMgr->vAngles[0], pMgr->vAngles[1], pMgr->vAngles[2], pMgr->mRotation);
    LLMath_CopyMat34(pMgr->mRotation, pMgr->pObj->obj.mRotation);
    LLMath_CopyVec(pMgr->vStart, pMgr->vPos);
    LLMath_CopyVec(pMgr->vStart, pMgr->pObj->obj.mObjToWorld[3]);
    Object_UpdateO2WComposed33(&pMgr->pObj->obj);
}

// The club hit the player's tee: DynObj_UpdateTee sends it flying.
void DynObj_TeeStruck(int nPlayer) {
    gpDynObjState->aTeeMgr[nPlayer].bStruck = 1;
}

// Flies the player's tee (DynObj_TeeAdd) once DynObj_TeeStruck knocked it: a random heading, speed
// and spin, then its velocity, the wind and gravity until it lands. Until then it stays where it
// was put.
static void DynObj_UpdateTee(int nPlayer) {
    f32 mTmp[4][4];
    f32 vMove[4];
    f32 vWind[4];
    DynObj_sTeeMgr* pMgr = &gpDynObjState->aTeeMgr[nPlayer];
    f32 fRange;
    f32 fGround;

    if (0.0f == gSession.fFrameTime) return;
    if (!pMgr->bCreated) return;
    if (pMgr->bStruck && pMgr->bActive) {
        pMgr->bActive = 0;
        if (pMgr->bLaunch) {
            pMgr->fHeading = -gPlayers[nPlayer].direction + Misc_RandFuncf(RANDOM_PRESENTATION) - 0.5f;
            LLMath_IdentifyMat(pMgr->mRotation);
            mat44flt_EulerAngles(pMgr->fHeading, 0.0f, 0.0f, pMgr->mRotation);
            LLMath_mat44fltMultiplyList(pMgr->pObj->obj.mRotation, pMgr->mRotation, mTmp, 4);
            LLMath_CopyMat44(mTmp, pMgr->pObj->obj.mRotation);
            Object_UpdateO2WComposed33(&pMgr->pObj->obj);
            LLMath_CopyVec(pMgr->vStart, pMgr->vPos);
            DynObj_LaunchDirection(pMgr->vVel, pMgr->fHeading, gpDynObjState->fTeeTilt);
            LLMath_Scale(gpDynObjState->fTeeSpeed * Misc_RandFuncf(RANDOM_PRESENTATION),
                         pMgr->vVel, pMgr->vVel);
            pMgr->vVel[3] = pMgr->vVel[1];
            pMgr->bLaunch = 0;
            pMgr->bActive = 1;
            pMgr->fFlightTime = 0.0f;
            fRange = gpDynObjState->fTeeSpin;
            pMgr->vSpin[0] = fRange * Misc_RandFuncf(RANDOM_PRESENTATION) - 0.5f * fRange;
            fRange = gpDynObjState->fTeeSpin;
            pMgr->vSpin[1] = fRange * Misc_RandFuncf(RANDOM_PRESENTATION) - 0.5f * fRange;
            fRange = gpDynObjState->fTeeSpin;
            pMgr->vSpin[2] = fRange * Misc_RandFuncf(RANDOM_PRESENTATION) - 0.5f * fRange;
            pMgr->vAngles[0] = 0.0f;
            pMgr->vAngles[1] = 0.0f;
            pMgr->vAngles[2] = 0.0f;
            return;
        }
        pMgr->fFlightTime += gSession.fFrameTime;
        Wind_GetPhysicsWindVelocity(vWind);
        LLMath_Scale(0.48888f, vWind, vWind);
        LLMath_Add3(vWind, pMgr->vVel, vMove);
        Vec3_Scale(pMgr->fFlightTime, vMove, vMove);
        vMove[1] = vMove[1] + -4.9f * pMgr->fFlightTime * pMgr->fFlightTime;
        LLMath_Add3(vMove, pMgr->vStart, pMgr->vPos);
        pMgr->bActive = 1;
        fGround = Ter_GetLowestGroundHeight(Ter_GetTGD(), pMgr->vPos);
        if (pMgr->vPos[1] < fGround) {
            pMgr->vPos[1] = 0.01f + fGround;
            pMgr->bActive = 0;
        }
        LLMath_Add(pMgr->vSpin, pMgr->vAngles, pMgr->vAngles);
        LLMath_IdentifyMat(pMgr->mRotation);
        mat44flt_EulerAngles(pMgr->fHeading + pMgr->vAngles[0], pMgr->vAngles[1], pMgr->vAngles[2],
                             pMgr->mRotation);
        LLMath_CopyMat34(pMgr->mRotation, pMgr->pObj->obj.mRotation);
        Object_UpdateO2WComposed33(&pMgr->pObj->obj);
        LLMath_CopyVec(pMgr->vPos, pMgr->pObj->obj.mObjToWorld[3]);
        pMgr->pObj->obj.mObjToWorld[3][3] = 1.0f;
    } else {
        LLMath_IdentifyMat(pMgr->mRotation);
        mat44flt_EulerAngles(pMgr->vAngles[0], pMgr->vAngles[1], pMgr->vAngles[2], pMgr->mRotation);
        LLMath_CopyMat34(pMgr->mRotation, pMgr->pObj->obj.mRotation);
        Object_UpdateO2WComposed33(&pMgr->pObj->obj);
        LLMath_CopyVec(pMgr->vPos, pMgr->pObj->obj.mObjToWorld[3]);
        pMgr->pObj->obj.mObjToWorld[3][3] = 1.0f;
    }
}

// The texture of ball logo i.
char* DynObj_GetGolfBallLogoTextureName(int i) {
    return gGolfBallLogoTextureNames[i];
}

// The index of the name in gGolfBallLogoTextureNames (case ignored), or -1 (also for NULL).
int DynObj_GetGolfBallLogoIndex(const char* szName) {
    int i;

    if (szName == NULL) {
        return -1;
    }
    for (i = 0; i < 27; i++) {
        if (stricmp(szName, gGolfBallLogoTextureNames[i]) == 0) {
            return i;
        }
    }
    return -1;
}

// Whether the character's animation has the given tag set.
int Character_IsTagValid(Character* pChar, u64 tag) {
    return pChar->aTags[tag].bSet;
}

// Sets the level of detail the object is drawn with.
static void Object_SetLod(TObject* pObj, s8 nLod) {
    pObj->nLod = nLod;
}

// A direction (x, y, z, 0): straight up tilted by fTilt, towards the heading fTurn. The launch
// direction of DynObj_UpdateDivot and DynObj_UpdateTee.
static void DynObj_LaunchDirection(f32* pOut, f32 fTurn, f32 fTilt) {
    f32 fSinTilt;
    f32 fCosTilt;
    f32 fSinTurn;
    f32 fCosTurn;

    if (0.0f == fTilt) {
        pOut[1] = 1.0f;
        pOut[2] = 0.0f;
        pOut[0] = 0.0f;
    } else {
        fSinTilt = sinf(fTilt);
        fCosTilt = cosf(fTilt);
        if (0.0f == fTurn) {
            pOut[0] = 0.0f;
            pOut[1] = fCosTilt;
            pOut[2] = fSinTilt;
        } else {
            fSinTurn = sinf(fTurn);
            fCosTurn = cosf(fTurn);
            pOut[1] = fCosTilt;
            pOut[0] = fSinTilt * fSinTurn;
            pOut[2] = fSinTilt * fCosTurn;
        }
    }
    pOut[3] = 0.0f;
}

// dest = src1 - src2 (x, y and z; dest's w as it was).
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

// dest = src2 + src1 (x, y and z; dest's w as it was).
static asm void LLMath_Add3(register const f32* src1, register const f32* src2, register f32* dest) {
    nofralloc
    psq_l  f0, 0(src1), 0, 0
    psq_l  f1, 8(src1), 1, 0
    psq_l  f2, 0(src2), 0, 0
    psq_l  f3, 8(src2), 1, 0
    ps_add f2, f2, f0
    ps_add f3, f3, f1
    psq_st f2, 0(dest), 0, 0
    psq_st f3, 8(dest), 1, 0
    blr
}

// Does nothing; the game's start-up calls it.
void DynObj_InitModule_Empty(void) {
}

// Does nothing; the game's shut-down calls it.
void DynObj_CloseModule_Empty(void) {
}
