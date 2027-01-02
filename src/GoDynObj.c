// GoDynObj.c: the per-frame update and draw of the course's dynamic objects (UKernel.c's list), and what play
// puts on the course: the balls with their logos, shadows and markers, the tees, divots, divot holes, pitch
// marks and the target games' targets. The models are 'TEO ' objects (TEO_*); the state is gpDynObjState.

#include "dynobj.h"
#include "shadow.h"
#include "character.h"
#include "lighting.h"
#include "terrain.h"
#include "camera.h"
#include "game.h"
#include "unsorted/cull.h"

// The wind's miles an hour as yards a second, for the divots and tees in flight.
#define DYNOBJ_MPH_TO_YARDS_PER_SECOND 0.48888f

// The ball logos' texture names, by logo number (TCharacterStyle.nBallLogo).
char gGolfBallLogoTextureNames[DYNOBJ_NUM_BALL_LOGOS][SKA_NAME_LENGTH + 1] = {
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
// The texture on each player's ball logo models, which DynObj_LoadBallLogos fills with the chosen logo.
char gGolfBallLogoSlotNames[DYNOBJ_NUM_BALLS][SKA_NAME_LENGTH + 1] = {
    "logoea", "logonike", "logotitl", "logostrt"
};

// The scale the ball and its logo models are drawn at.
f32 gGolfBallScale = 1.0f;

DynObj_sDynObjMgr* gpDynObjState;

static void DynObj_LoadPropModelfromStream(TStreamData* pStream);
static void DynObj_LoadBallLogos(TStreamData* pStream);
static void DynObj_FreePropModel(TStreamData* pStream);
static void DynObj_DrawTargetModels(s32 nView);
static void DynObj_DrawTargetOverlays(s32 nView);
static void DynObj_DrawBallShadows(u8* boBallShadowDraw);
static void DynObj_DrawBallMarkers(void);
static void DynObj_DrawGolfBalls(u8* boBallShadowDraw);
static f32  DynObj_GetBallPixels(int player);
static void DynObj_UpdateDivot(int nPlayer);
static void DynObj_UpdateTee(int nPlayer);
static void Object_SetLod(TObject* pObj, s8 nLod);
static void DynObj_CalcLaunchDirection(f32* pOut, f32 fHeading, f32 fTilt);
static void LLMath_Subtract3(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Add(const f32* src1, const f32* src2, f32* dest);
static void LLMath_Add3(const f32* src1, const f32* src2, f32* dest);

// The 'TEO ' stream handler: builds the object's model and lists the object, so that
// Resources_Get finds it, unless it is listed already.
static void DynObj_LoadPropModelfromStream(TStreamData* pStream) {
    if (!Resources_IsAlreadyThere(pStream)) {
        pStream->uHandlerData = (u32)Object_CreateModel(pStream->pData);
        pStream->pfnFree = DynObj_FreePropModel;
        Resources_Add(pStream);
    }
}

// The 'BALL' stream handler: a bank of ball logos. The pixels of a player's chosen logo are copied over
// those of the texture on that player's ball logo models, then the bank is freed.
static void DynObj_LoadBallLogos(TStreamData* pStream) {
    u64 uLogo;
    u64 uSlot;
    TX_STextureGroup* pSlotBank;
    TX_STextureGroupTexture* pSlot;
    TX_STextureGroup* pBank;
    TX_STextureGroupTexture* pLogo;
    int i;
    int nLogo;

    pBank = TX_spDownloadData(pStream, NULL, TX_VRAMOFFSET_IN_PLACE);
    for (i = 0; i < gSession.nNumPlayers; i++) {
        if ((s8)gSession.aCharacterStyles[i].nBallLogo >= 0) {
            SKA_PackName(&uLogo, gGolfBallLogoTextureNames[(s8)gSession.aCharacterStyles[i].nBallLogo]);
            SKA_PackName(&uSlot, gGolfBallLogoSlotNames[i]);
            TG_iFindTextureGroupAndTexture(uSlot, &pSlotBank, &pSlot);
            nLogo = TX_uiFindTextureIndexFromID(pBank, uLogo);
            pLogo = &pBank->pTextures[nLogo];
            while (i < pLogo->nMips) {
                Mem_cpy(pSlotBank->pPixels + pSlot->aMips[0].uPixels,
                        pBank->pPixels + pLogo->aMips[0].uPixels, pLogo->aMips[0].nQuadWords * 16);
                i++;
            }
        }
    }
    Circular_MemFreeFunc(pBank);
    Circular_MemFreeFunc(pStream);
}

// Frees a 'TEO ' object's model, when the object leaves the resource list.
static void DynObj_FreePropModel(TStreamData* pStream) {
    UObjModel* pModel = (UObjModel*)pStream->uHandlerData;

    LLObj_DestroyModel(pModel->pRoot);
    Circular_MemFreeFunc(pModel);
}

void DynObj_RegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('TEO ', DynObj_LoadPropModelfromStream);
    Stream_RegisterLoadChunkCallback('BALL', DynObj_LoadBallLogos);
}

void DynObj_UnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('TEO ');
    Stream_UnregisterLoadChunkCallback('BALL');
}

// Allocates gpDynObjState, with none of the models made yet (DynObj_InitForHole makes them).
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
s32 gAltShotPartner[DYNOBJ_NUM_BALLS] = {1, 0, 3, 2};

void DynObj_CloseModule(void) {
    Circular_MemFreeFunc(gpDynObjState);
}

// Sets up a hole once it has loaded: makes the ball's model, the logos' and in the target games the
// targets' from the 'TEO ' objects that are loaded, and puts the flag in the cup. The view that has the
// flag out does not draw it, except in speed golf; the target games never do. No player has a divot,
// divot hole or tee yet, and there are no pitch marks.
void DynObj_InitForHole(void) {
    int i;
    int id;
    TCharacter* pFlag;

    if (gpDynObjState->pBallModel == NULL) {
        gpDynObjState->pBallModel = Object_Create(((DynObjModelRef*)Resources_Get('TEO ', TEO_BALL))->pModel);
        gpDynObjState->pBallModel->uFlags |= TOBJECT_UNREAD_1;
        gpDynObjState->pBallModel->uFlags |= TOBJECT_UNREAD_10;
    }
    for (i = 0; i < DYNOBJ_NUM_BALLS; i++) {
        if (gpDynObjState->apBallLogoModel[i] == NULL) {
            id = i + TEO_BALL_LOGO;
            if (Resources_IsIDRefAlreadyThere('TEO ', id)) {
                gpDynObjState->apBallLogoModel[i] =
                    Object_Create(((DynObjModelRef*)Resources_Get('TEO ', id))->pModel);
            }
        }
    }
    for (i = 0; i < DYNOBJ_NUM_BALLS; i++) {
        if (gpDynObjState->apBallLogoSideModel[i] == NULL) {
            id = i + TEO_BALL_LOGO_SIDE;
            if (Resources_IsIDRefAlreadyThere('TEO ', id)) {
                gpDynObjState->apBallLogoSideModel[i] =
                    Object_Create(((DynObjModelRef*)Resources_Get('TEO ', id))->pModel);
            }
        }
    }
    if (GM_Currently_SkillZoneMode()) {
        for (i = 0; i < DYNOBJ_NUM_TARGET_MODELS; i++) {
            if (gpDynObjState->apTargetModel[i] == NULL) {
                id = i + TEO_TARGET;
                if (Resources_IsIDRefAlreadyThere('TEO ', id)) {
                    gpDynObjState->apTargetModel[i] =
                        Object_Create(((DynObjModelRef*)Resources_Get('TEO ', id))->pModel);
                }
            }
        }
        for (i = 0; i < DYNOBJ_NUM_TARGET_OVERLAYS; i++) {
            if (gpDynObjState->apTargetOverlayModel[i] == NULL) {
                id = i + TEO_TARGET_OVERLAY;
                if (Resources_IsIDRefAlreadyThere('TEO ', id)) {
                    gpDynObjState->apTargetOverlayModel[i] =
                        Object_Create(((DynObjModelRef*)Resources_Get('TEO ', id))->pModel);
                }
            }
        }
    }
    pFlag = SkeletalObject_FindObject(SKELETALOBJECT_FLAG);
    if (pFlag != NULL) {
        Character_SetPosition(pFlag, &Ter_GetTGD()->pin[Game_CurrentPinSet()].x, 1);
        if (GM_GetModeType() != GM_SpeedGolfMatch_mode && GM_GetModeType() != GM_SpeedGolfPoints_mode
            && GM_GetModeType() != GM_SpeedGolf_mode) {
            pFlag->uCharFlags |= CHARACTER_HIDE_WITH_FLAG_OUT;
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

// Frees the models DynObj_InitForHole made.
void DynObj_DeInitForHole(void) {
    int i;

    if (gpDynObjState->pBallModel != NULL) {
        Object_Free(gpDynObjState->pBallModel);
    }
    gpDynObjState->pBallModel = NULL;
    for (i = 0; i < DYNOBJ_NUM_BALLS; i++) {
        if (gpDynObjState->apBallLogoModel[i] != NULL) {
            Object_Free(gpDynObjState->apBallLogoModel[i]);
        }
        gpDynObjState->apBallLogoModel[i] = NULL;
    }
    for (i = 0; i < DYNOBJ_NUM_BALLS; i++) {
        if (gpDynObjState->apBallLogoSideModel[i] != NULL) {
            Object_Free(gpDynObjState->apBallLogoSideModel[i]);
        }
        gpDynObjState->apBallLogoSideModel[i] = NULL;
    }
    for (i = 0; i < DYNOBJ_NUM_TARGET_OVERLAYS; i++) {
        if (gpDynObjState->apTargetOverlayModel[i] != NULL) {
            Object_Free(gpDynObjState->apTargetOverlayModel[i]);
        }
        gpDynObjState->apTargetOverlayModel[i] = NULL;
    }
    for (i = 0; i < DYNOBJ_NUM_TARGET_MODELS; i++) {
        if (gpDynObjState->apTargetModel[i] != NULL) {
            Object_Free(gpDynObjState->apTargetModel[i]);
        }
        gpDynObjState->apTargetModel[i] = NULL;
    }
}

// The per-frame update: every dynamic object's (DYNOBJ_MSG_UPDATE, with the frame time), then each
// player's divot and tee.
void DynObj_UpdateDynamicObjects(void) {
    int i;

    Kernel_BroadcastMessage(DYNOBJ_MSG_UPDATE, *(void**)&gSession.fFrameTime, NULL);
    for (i = 0; i < gSession.nNumPlayers; i++) {
        DynObj_UpdateDivot(i);
        DynObj_UpdateTee(i);
    }
}

// Draws every dynamic object (DYNOBJ_MSG_DRAW) and, in the target games, the targets, as they stand
// for the view's player.
void DynObj_RenderDynamicObjects(int iViewportID) {
    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    LF_vSetCurrentLightFogEnvironment(LF_ENV_OBJECTS);
    LF_UseCurrentFogSettings();
    LF_UpdateFog();
    RenderState_Flush();
    Kernel_BroadcastMessage(DYNOBJ_MSG_DRAW, NULL, NULL);
    if (GM_Currently_SkillZoneMode()) {
        DynObj_DrawTargetModels(iViewportID);
        DynObj_DrawTargetOverlays(iViewportID);
    }
}

// Whether the player's ball may be drawn in alternate shot, where partners share one: not the waiting
// player's while the partner plays.
static u8 DynObj_bAltShotDrawBall(int PlayerID) {
    if (GM_GetModeType() == GM_AlternateShot_mode && GOLFERSTATE_GetCurrentState(PlayerID) == GS_WAIT &&
        GOLFERSTATE_GetCurrentState(gAltShotPartner[PlayerID]) != GS_WAIT) {
        return 0;
    }
    return 1;
}

// fake match: never called, orders the float constants
static f32 DynObj_OrderConstants(f32 x) {
    x += 10.0f;
    x += 0.5f;
    x += 1.0f;
    if (x > 0.0f) {
        return 0.0f;
    }
    return x;
}

// Whether the player's ball is drawn. Out of bounds it is not in water, on SURFCLASS_HIDES_BALL_e, off
// every surface or more than 0.5 above the ground. A waiting player's is not on the tee, on the green
// (where DynObj_DrawBallMarkers marks it, outside split screen) or in the cup. Nor is the ball of a golfer
// who takes it out of the cup while the current view hides that golfer.
static u8 DynObj_bDrawBall(int PlayerID) {
    int nLie = gPlayers[PlayerID].ball.lie;
    u32 lieID;

    if (nLie == LIE_OUT_OF_BOUNDS_e) {
        if (gPlayers[PlayerID].ball.surfaceID < 0 || gPlayers[PlayerID].ball.surfaceID >= NUM_SURFACE_TYPES) {
            return 0;
        }
        lieID = gSurfaceTypes[gPlayers[PlayerID].ball.surfaceID].lieID;
        if (lieID == SURFCLASS_WATER_e || lieID == SURFCLASS_HIDES_BALL_e
            || lieID == SURFCLASS_WATER_OOB_e) {
            return 0;
        }
        if (gPlayers[PlayerID].ball.altitude > 0.5f) {
            return 0;
        }
    }
    if ((nLie == LIE_TEE_e || nLie == LIE_INCUP_e || nLie == LIE_GREEN_e)
        && GOLFERSTATE_GetCurrentState(PlayerID) == GS_WAIT) {
        return 0;
    }
    if (!DynObj_bAltShotDrawBall(PlayerID)) {
        return 0;
    }
    if (GOLFERSTATE_GetCurrentState(PlayerID) == GS_REMOVE_BALL
        && PlayerID == CameraController_GetClippedGolfer()) {
        return 0;
    }
    return 1;
}

// Whether the player's ball has a shadow: not before the shot while the golfer's clip has yet to let go of
// the ball, nor at the cup while the clip still has its SKATAG_BALL_PICKED_UP, which
// STATEFUNC_RemoveBallUpdate resets when the ball is thrown.
static u8 DynObj_bDrawShadow(int PlayerID) {
    if (GOLFERSTATE_GetCurrentState(PlayerID) == GS_PRE_SHOT
        && Character_IsTagValid(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_RELEASED)) {
        return 0;
    }
    if (GOLFERSTATE_GetCurrentState(PlayerID) == GS_REMOVE_BALL
        && Character_IsTagValid(gPlayers[PlayerID].pCharacterAnim, SKATAG_BALL_PICKED_UP)) {
        return 0;
    }
    if (!DynObj_bAltShotDrawBall(PlayerID)) {
        return 0;
    }
    return 1;
}

// Whether the player's ball is shown by its marker: on the green, while the player waits.
static u8 DynObj_bDrawMarker(int PlayerID) {
    if (gPlayers[PlayerID].ball.lie == LIE_GREEN_e && GOLFERSTATE_GetCurrentState(PlayerID) == GS_WAIT &&
        DynObj_bAltShotDrawBall(PlayerID)) {
        return 1;
    }
    return 0;
}

// Draws the players' balls and, outside split screen, the ball markers and the balls' shadows. The
// GS_GREEN_MORPH test always passes: nothing starts that state.
void DynObj_RenderBalls(int iViewportID) {
    u8 boBallShadowDraw[DYNOBJ_NUM_BALLS];

    RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
    DS_vSetAlphaTestMode(1, DS_COMPARE_GEQUAL, 0x80);
    DS_vSetZBufferMode(DS_COMPARE_LEQUAL);
    LF_vSetCurrentLightFogEnvironment(LF_ENV_OBJECTS);
    LF_UseCurrentFogSettings();
    LF_UpdateFog();
    RenderState_Flush();
    DynObj_DrawGolfBalls(boBallShadowDraw);
    RC_vSetCurrentRenderCtxTransformationMatrix(NULL);
    if (gSession.nSplitScreen == 0) {
        DynObj_DrawBallMarkers();
        if (GOLFERSTATE_GetCurrentState(ViewController_GetActivePlayerNumber(iViewportID))
            != GS_GREEN_MORPH) {
            DynObj_DrawBallShadows(boBallShadowDraw);
        }
    }
}

// The player's ball has hit something at pPos: over the green, and moving at 10 or more, it leaves a pitch
// mark there. Once all the marks are used the oldest one moves.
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
        (f32)Math_Sqrt(LLMath_LengthSquared3(gPlayers[nPlayer].ball.linearVelocity)) >= 10.0f) {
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
        gpDynObjState->nNextPitchMark = gpDynObjState->nNextPitchMark % DYNOBJ_NUM_PITCH_MARKS;
    }
}

// Puts the player's divot hole at pPos, turned to the player's aim. A player who has none gets one, just
// above the ground there.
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

// Draws each target of the target games with the model of its type (TargetType).
static void DynObj_DrawTargetModels(s32 nView) {
    f32 vPos[4];
    int i;
    int nType;

    for (i = 0; i < GameModeSkillZoneBase_GetCupCount(); i++) {
        GameModeSkillZoneBase_GetCupPosition(i, vPos);
        nType = gpGame->pfnGreenType(ViewController_GetActivePlayerNumber(nView), i);
        if (gpDynObjState->apTargetModel[nType] != NULL) {
            Object_SetLod(gpDynObjState->apTargetModel[nType], 0);
            LLMath_IdentifyMat(gpDynObjState->apTargetModel[nType]->mObjToWorld);
            LLMath_CopyVec(vPos, gpDynObjState->apTargetModel[nType]->mObjToWorld[3]);
            Object_Draw(gpDynObjState->apTargetModel[nType]);
        }
    }
}

// Draws the overlay of each target that is not closed, without the alpha test or z-buffer writes.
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
        case TARGETTYPE_OPEN:
            nModel = 0;
            break;
        case TARGETTYPE_PLAYER_0:
            nModel = 1;
            break;
        case TARGETTYPE_PLAYER_1:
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

// Draws the shadow of each ball DynObj_DrawGolfBalls set boBallShadowDraw for.
static void DynObj_DrawBallShadows(u8* boBallShadowDraw) {
    int i;

    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (boBallShadowDraw[i]) {
            BS_vRender(&gPlayers[i].ball, i);
        }
    }
}

static void DynObj_DrawBallMarkers(void) {
    int i;

    for (i = 0; i < gSession.nNumPlayers; i++) {
        if (DynObj_bDrawMarker(i)) {
            BFX_vRender(&PLAYER(i)->ball, i);
        }
    }
}

// Draws the players' balls, each with its two logo models when the player has a logo. A moving ball is
// turned by its spin. The level of detail drops past 10 and past 50 from the camera. A ball that
// is not flying sinks into the ground: the more speed its lie takes off a shot, the deeper. One that would
// be under 1.5 pixels high is drawn larger. vViewScale[1] is always 1 here: only the green camera raises
// it, and nothing starts that. boBallShadowDraw is set for each ball drawn that has a shadow.
static void DynObj_DrawGolfBalls(u8* boBallShadowDraw) {
    f32 rotationAxis[4];
    f32 rotQuat[4];
    f32 endRot[4];
    s32 i;
    TObject* pBallBaseModel;
    TObject* pBallLogoModel;
    TObject* pBallLogoModelSide;
    f32 fDistanceSquared;
    f32 offsetPct;
    f32 pixelSize;
    f32 scaleFactor;
    f32 fTurn;
    f32 deltaTime;

    pBallBaseModel = gpDynObjState->pBallModel;
    for (i = 0; i < gSession.nNumPlayers; i++) {
        boBallShadowDraw[i] = 0;
        if (!DynObj_bDrawBall(i)) {
            continue;
        }
        if ((s8)gSession.aCharacterStyles[i].nBallLogo >= 0) {
            pBallLogoModel = gpDynObjState->apBallLogoModel[i];
            pBallLogoModelSide = gpDynObjState->apBallLogoSideModel[i];
        } else {
            pBallLogoModel = NULL;
            pBallLogoModelSide = NULL;
        }
        if (gPlayers[i].ball.state != PHYSICS_BALLSTATE_BallDead_e
            && gPlayers[i].ball.state != PHYSICS_BALLSTATE_BallWaiting_e) {
            deltaTime = FRAME_RATE / 60.0f;
            deltaTime *= FRAME_RATE * gSession.fFrameTime;
            deltaTime *= gRealBallRadiusInchesSquared;
            fTurn = 60.0f;
            fTurn *= deltaTime / 36.0f;
            LLMath_Scale3(fTurn, gPlayers[i].ball.angularVelocity, rotationAxis);
            Quat_BuildFromVector(rotationAxis, rotQuat);
            Quat_Multiply(gPlayers[i].ballRot, rotQuat, endRot);
            Quat_Copy(endRot, gPlayers[i].ballRot);
            Quat_QuatToMatrix(endRot, pBallBaseModel->mRotation);
            if (pBallLogoModel != NULL) {
                Quat_QuatToMatrix(endRot, pBallLogoModel->mRotation);
            }
            if (pBallLogoModelSide != NULL) {
                Quat_QuatToMatrix(endRot, pBallLogoModelSide->mRotation);
            }
        } else {
            Quat_QuatToMatrix(gPlayers[i].ballRot, pBallBaseModel->mRotation);
            if (pBallLogoModel != NULL) {
                Quat_QuatToMatrix(gPlayers[i].ballRot, pBallLogoModel->mRotation);
            }
            if (pBallLogoModelSide != NULL) {
                Quat_QuatToMatrix(gPlayers[i].ballRot, pBallLogoModelSide->mRotation);
            }
        }
        fDistanceSquared = LLMath_SquareDistanceBetween3(RC_spGetCurrentRenderCtxCamera()->mViewToWorld[3],
                                                         gPlayers[i].ball.location);
        if (fDistanceSquared > 2500.0f) {
            Object_SetLod(pBallBaseModel, 2);
            if (pBallLogoModel != NULL) {
                Object_SetLod(pBallLogoModel, 2);
            }
            if (pBallLogoModelSide != NULL) {
                Object_SetLod(pBallLogoModelSide, 2);
            }
        } else if (fDistanceSquared > 100.0f) {
            Object_SetLod(pBallBaseModel, 1);
            if (pBallLogoModel != NULL) {
                Object_SetLod(pBallLogoModel, 1);
            }
            if (pBallLogoModelSide != NULL) {
                Object_SetLod(pBallLogoModelSide, 1);
            }
        } else {
            Object_SetLod(pBallBaseModel, 0);
            if (pBallLogoModel != NULL) {
                Object_SetLod(pBallLogoModel, 0);
            }
            if (pBallLogoModelSide != NULL) {
                Object_SetLod(pBallLogoModelSide, 0);
            }
        }
        LLMath_IdentifyMat(pBallBaseModel->mScale);
        if (pBallLogoModel != NULL) {
            LLMath_IdentifyMat(pBallLogoModel->mScale);
        }
        if (pBallLogoModelSide != NULL) {
            LLMath_IdentifyMat(pBallLogoModelSide->mScale);
        }
        pBallBaseModel->mScale[0][0] = gGolfBallScale;
        pBallBaseModel->mScale[1][1] = gGolfBallScale
                / ViewController_GetCameraControl(gPlayers[i].viewControllerID[0])->vViewScale[1];
        pBallBaseModel->mScale[2][2] = gGolfBallScale;
        if (pBallLogoModel != NULL) {
            pBallLogoModel->mScale[0][0] = gGolfBallScale;
            pBallLogoModel->mScale[1][1] = gGolfBallScale
                    / ViewController_GetCameraControl(gPlayers[i].viewControllerID[0])->vViewScale[1];
            pBallLogoModel->mScale[2][2] = gGolfBallScale;
        }
        if (pBallLogoModelSide != NULL) {
            pBallLogoModelSide->mScale[0][0] = gGolfBallScale;
            pBallLogoModelSide->mScale[1][1] = gGolfBallScale
                    / ViewController_GetCameraControl(gPlayers[i].viewControllerID[0])->vViewScale[1];
            pBallLogoModelSide->mScale[2][2] = gGolfBallScale;
        }
        LLMath_CopyVec(gPlayers[i].ball.location, pBallBaseModel->mObjToWorld[3]);
        pBallBaseModel->mObjToWorld[3][3] = 1.0f;
        if (pBallLogoModel != NULL) {
            LLMath_CopyVec(gPlayers[i].ball.location, pBallLogoModel->mObjToWorld[3]);
            pBallLogoModel->mObjToWorld[3][3] = 1.0f;
        }
        if (pBallLogoModelSide != NULL) {
            LLMath_CopyVec(gPlayers[i].ball.location, pBallLogoModelSide->mObjToWorld[3]);
            pBallLogoModelSide->mObjToWorld[3][3] = 1.0f;
        }
        if (gPlayers[i].ball.state != PHYSICS_BALLSTATE_BallFlying_e && gPlayers[i].ball.surfaceID >= 0) {
            offsetPct = 1.0f
                    - (gPlayers[i].ball.lieModifier + gSurfaceTypes[gPlayers[i].ball.surfaceID].impactV);
            pBallBaseModel->mObjToWorld[3][1] -= 2.0f * (offsetPct * gRealBallRadiusInches / 36.0f);
            if (pBallLogoModel != NULL) {
                pBallLogoModel->mObjToWorld[3][1] -= 2.0f * (offsetPct * gRealBallRadiusInches / 36.0f);
            }
            if (pBallLogoModelSide != NULL) {
                pBallLogoModelSide->mObjToWorld[3][1] -= 2.0f * (offsetPct * gRealBallRadiusInches / 36.0f);
            }
        }
        pixelSize = DynObj_GetBallPixels(i);
        if (pixelSize < 0.01f) {
            pixelSize = 0.01f;
        }
        if (pixelSize < 1.5f) {
            scaleFactor = 1.0f / (pixelSize / 1.5f);
            scaleFactor = 0.7f * (scaleFactor - 1.0f) + 1.0f;
            LLMath_Scale(scaleFactor, pBallBaseModel->mScale[0], pBallBaseModel->mScale[0]);
            LLMath_Scale(scaleFactor, pBallBaseModel->mScale[1], pBallBaseModel->mScale[1]);
            LLMath_Scale(scaleFactor, pBallBaseModel->mScale[2], pBallBaseModel->mScale[2]);
            if (pBallLogoModel != NULL) {
                LLMath_Scale(scaleFactor, pBallLogoModel->mScale[0], pBallLogoModel->mScale[0]);
            }
            if (pBallLogoModel != NULL) {
                LLMath_Scale(scaleFactor, pBallLogoModel->mScale[1], pBallLogoModel->mScale[1]);
            }
            if (pBallLogoModel != NULL) {
                LLMath_Scale(scaleFactor, pBallLogoModel->mScale[2], pBallLogoModel->mScale[2]);
            }
            if (pBallLogoModelSide != NULL) {
                LLMath_Scale(scaleFactor, pBallLogoModelSide->mScale[0], pBallLogoModelSide->mScale[0]);
            }
            if (pBallLogoModelSide != NULL) {
                LLMath_Scale(scaleFactor, pBallLogoModelSide->mScale[1], pBallLogoModelSide->mScale[1]);
            }
            if (pBallLogoModelSide != NULL) {
                LLMath_Scale(scaleFactor, pBallLogoModelSide->mScale[2], pBallLogoModelSide->mScale[2]);
            }
        }
        Object_UpdateO2WComposed33(pBallBaseModel);
        if (pBallLogoModel != NULL) {
            Object_UpdateO2WComposed33(pBallLogoModel);
        }
        if (pBallLogoModelSide != NULL) {
            Object_UpdateO2WComposed33(pBallLogoModelSide);
        }
        if (DynObj_bDrawShadow(i)) {
            boBallShadowDraw[i] = 1;
        }
        Object_Draw(pBallBaseModel);
        if (pBallLogoModel != NULL) {
            Object_Draw(pBallLogoModel);
        }
        if (pBallLogoModelSide != NULL) {
            Object_Draw(pBallLogoModelSide);
        }
    }
}

// How big the player's ball looks, in pixels: the distance on screen between the points its model's radius
// above and below its center.
static f32 DynObj_GetBallPixels(int player) {
    Vec4 topOfBall;
    f32 topToBottom[4];
    Vec4 topOfBallInViewSpace;
    Vec4 bottomOfBallInViewSpace;
    Vec4 topOfBallInScreenSpace;
    Vec4 bottomOfBallInScreenSpace;
    f32 pixels;
    f32 ballModelRadius;
    RC_SRenderCtx* pRenderCtx;
    CA_SCamera* spCamera_p;

    pRenderCtx = RC_spGetCurrentRenderCtx();
    spCamera_p = RC_spGetRenderCtxCamera(pRenderCtx);
    ballModelRadius = gpDynObjState->pBallModel->pModel->apLod[0]->pInfo->fRadius * gGolfBallScale;
    LLMath_CopyVec(gPlayers[player].ball.location, &topOfBall.x);
    topOfBall.w = 1.0f;
    LLMath_mat44fltMultiply(spCamera_p->mWorldToView, &topOfBall, &topOfBallInViewSpace);
    LLMath_CopyVec(&topOfBallInViewSpace.x, &bottomOfBallInViewSpace.x);
    topOfBallInViewSpace.y += ballModelRadius;
    bottomOfBallInViewSpace.y -= ballModelRadius;
    LLMath_mat44fltMultiply(pRenderCtx->mViewToScreen, &topOfBallInViewSpace, &topOfBallInScreenSpace);
    LLMath_mat44fltMultiply(pRenderCtx->mViewToScreen, &bottomOfBallInViewSpace, &bottomOfBallInScreenSpace);
    if (0.0f != topOfBallInScreenSpace.w) {
        LLMath_Scale(1.0f / topOfBallInScreenSpace.w, &topOfBallInScreenSpace.x, &topOfBallInScreenSpace.x);
    }
    if (0.0f != bottomOfBallInScreenSpace.w) {
        LLMath_Scale(1.0f / bottomOfBallInScreenSpace.w, &bottomOfBallInScreenSpace.x,
                     &bottomOfBallInScreenSpace.x);
    }
    topOfBallInScreenSpace.z = 0.0f;
    topOfBallInScreenSpace.x = SCREEN_WIDTH / 2.0f * (1.0f + topOfBallInScreenSpace.x);
    topOfBallInScreenSpace.y = SCREEN_HEIGHT / 2.0f * (1.0f + topOfBallInScreenSpace.y);
    bottomOfBallInScreenSpace.z = 0.0f;
    bottomOfBallInScreenSpace.x = SCREEN_WIDTH / 2.0f * (1.0f + bottomOfBallInScreenSpace.x);
    bottomOfBallInScreenSpace.y = SCREEN_HEIGHT / 2.0f * (1.0f + bottomOfBallInScreenSpace.y);
    LLMath_Subtract3(&topOfBallInScreenSpace.x, &bottomOfBallInScreenSpace.x, topToBottom);
    pixels = Math_Sqrt(LLMath_LengthSquared3(topToBottom));
    return pixels;
}

// Puts the player's divot at location for DynObj_UpdateDivot to throw, making it when the player has none.
void DynObj_DivotAdd(f32* location, int PlayerID) {
    DynObjDef def;
    DynObjSetup setup;
    DynObjModel model;
    DynObj_sDivotMgr* pMgr = &gpDynObjState->aDivotMgr[PlayerID];
    s32 nId;

    pMgr->vStart[0] = location[0];
    pMgr->vStart[1] = location[1];
    pMgr->vStart[2] = location[2];
    pMgr->vStart[3] = 1.0f;
    pMgr->fHeading = -gPlayers[PlayerID].direction;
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

// Takes the player's divot hole away. location is not read.
void DynObj_ShotDivotHoleHide(f32* location, int PlayerID) {
    if (gpDynObjState->apDivotHole[PlayerID] != NULL) {
        Kernel_ReleaseObject(gpDynObjState->apDivotHole[PlayerID]);
        Kernel_SweepDeadObjects();
        gpDynObjState->apDivotHole[PlayerID] = NULL;
    }
}

// Takes the player's divot away. location is not read.
void DynObj_DivotHide(f32* location, int PlayerID) {
    if (gpDynObjState->aDivotMgr[PlayerID].bCreated) {
        Kernel_ReleaseObject(gpDynObjState->aDivotMgr[PlayerID].pObj);
        Kernel_SweepDeadObjects();
        gpDynObjState->aDivotMgr[PlayerID].pObj = NULL;
        gpDynObjState->aDivotMgr[PlayerID].bCreated = 0;
    }
}

// Flies the player's divot off the spot DynObj_DivotAdd put it at: launched along the player's aim at a
// random speed and spin, then carried by its velocity, the wind and gravity until it is below the lowest
// ground there. The wind carries a divot at 0.3 of its own speed.
static void DynObj_UpdateDivot(int nPlayer) {
    f32 mObj[4][4];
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
        LLMath_mat44fltMultiplyList(pMgr->pObj->obj.mRotation, pMgr->mRotation, mObj, 4);
        LLMath_CopyMat44(mObj, pMgr->pObj->obj.mRotation);
        Object_UpdateO2WComposed33(&pMgr->pObj->obj);
        LLMath_CopyVec(pMgr->vStart, pMgr->vPos);
        DynObj_CalcLaunchDirection(pMgr->vVel, pMgr->fHeading, gpDynObjState->fDivotTilt);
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
    LLMath_Scale(DYNOBJ_MPH_TO_YARDS_PER_SECOND * 0.3f, vWind, vWind);
    LLMath_Add3(vWind, pMgr->vVel, vMove);
    LLMath_Scale3(pMgr->fFlightTime, vMove, vMove);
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

// Puts the player's tee under the ball at location, making it when the player has none: a new tee keeps the
// angles in vAngles, whatever bSnap is. A tee that exists already is turned towards upright (the golfer's
// hand tilts it), at a quarter turn a second; an angle over an eighth of a turn goes at once, and with bSnap
// they all do.
void DynObj_TeeAdd(f32* location, int PlayerID, u8 bSnap) {
    DynObjDef def;
    DynObjSetup setup;
    DynObjModel model;
    DynObj_sTeeMgr* pMgr = &gpDynObjState->aTeeMgr[PlayerID];
    const f32 fRadPerSec = PI / 2.0f;
    s32 nId;
    int i;

    pMgr->vStart[0] = location[0];
    pMgr->vStart[1] = location[1] + gpDynObjState->fTeeRaise;
    pMgr->vStart[2] = location[2];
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
                pMgr->vAngles[i] -= fRadPerSec * gSession.fFrameTime;
                if (pMgr->vAngles[i] < 0.0f) {
                    pMgr->vAngles[i] = 0.0f;
                }
            }
            if (pMgr->vAngles[i] < 0.0f) {
                pMgr->vAngles[i] += fRadPerSec * gSession.fFrameTime;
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

// The player has hit the ball off the tee: DynObj_UpdateTee sends the tee flying.
void DynObj_TeeStruck(int PlayerID) {
    gpDynObjState->aTeeMgr[PlayerID].bStruck = 1;
}

// Once DynObj_TeeStruck has marked the player's tee, flies it: launched within 0.5 radians of the player's
// aim at a random speed and spin, then carried by its velocity, the wind and gravity until it is below the
// lowest ground there. Before and after, the tee stands at vPos turned by vAngles: where DynObj_TeeAdd put
// it, in the golfer's hand (STATEFUNC_PreShotUpdate) or where it landed.
static void DynObj_UpdateTee(int nPlayer) {
    f32 mObj[4][4];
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
            LLMath_mat44fltMultiplyList(pMgr->pObj->obj.mRotation, pMgr->mRotation, mObj, 4);
            LLMath_CopyMat44(mObj, pMgr->pObj->obj.mRotation);
            Object_UpdateO2WComposed33(&pMgr->pObj->obj);
            LLMath_CopyVec(pMgr->vStart, pMgr->vPos);
            DynObj_CalcLaunchDirection(pMgr->vVel, pMgr->fHeading, gpDynObjState->fTeeTilt);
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
        LLMath_Scale(DYNOBJ_MPH_TO_YARDS_PER_SECOND, vWind, vWind);
        LLMath_Add3(vWind, pMgr->vVel, vMove);
        LLMath_Scale3(pMgr->fFlightTime, vMove, vMove);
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

// The name of a ball logo's texture.
const char* DynObj_GetGolfBallLogoTextureName(int index) {
    return gGolfBallLogoTextureNames[index];
}

// The index of name in gGolfBallLogoTextureNames (case ignored), or -1 (also for NULL).
int DynObj_GetGolfBallLogoIndex(const char* name) {
    int i;

    if (name == NULL) {
        return -1;
    }
    for (i = 0; i < DYNOBJ_NUM_BALL_LOGOS; i++) {
        if (stricmp(name, gGolfBallLogoTextureNames[i]) == 0) {
            return i;
        }
    }
    return -1;
}

// Whether the tag of the character's clip is set.
int Character_IsTagValid(const TCharacter* pCharacter, u64 tag) {
    return pCharacter->aTags[tag].bSet;
}

// Sets the level of detail the object is drawn with.
static void Object_SetLod(TObject* pObj, s8 nLod) {
    pObj->nLod = nLod;
}

// The direction a divot or a tee is launched in (x, y, z, 0): straight up, tilted by fTilt towards
// fHeading.
static void DynObj_CalcLaunchDirection(f32* pOut, f32 fHeading, f32 fTilt) {
    f32 fSinTilt;
    f32 fCosTilt;
    f32 fSinHeading;
    f32 fCosHeading;

    if (0.0f == fTilt) {
        pOut[1] = 1.0f;
        pOut[2] = 0.0f;
        pOut[0] = 0.0f;
    } else {
        fSinTilt = sinf(fTilt);
        fCosTilt = cosf(fTilt);
        if (0.0f == fHeading) {
            pOut[0] = 0.0f;
            pOut[1] = fCosTilt;
            pOut[2] = fSinTilt;
        } else {
            fSinHeading = sinf(fHeading);
            fCosHeading = cosf(fHeading);
            pOut[1] = fCosTilt;
            pOut[0] = fSinTilt * fSinHeading;
            pOut[2] = fSinTilt * fCosHeading;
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

// Does nothing. GO_vInitModules calls it.
void DynObj_InitModule_Empty(void) {
}

// Does nothing. GO_vCloseModules calls it.
void DynObj_CloseModule_Empty(void) {
}
